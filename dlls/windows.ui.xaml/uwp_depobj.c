/* WinRT Windows.UI.Xaml Global Element Registry & IDependencyObject
 *
 * Copyright (C) 2026 Wine project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>
#include <math.h>
#include <excpt.h>
#include "wine/exception.h"
#include "private.h"
#include "weakreference.h"
#include "uwp_private.h"
#include "dp_vsm_private.h"
#include "xbf_known_types.h"
WINE_DEFAULT_DEBUG_CHANNEL(xaml);

/* ============================================================================
 * 4. UWP Visual Element & Distinct Per-Interface Sub-Objects
 * ============================================================================ */

/* Global registry of live uwp_elements so we can resolve from any interface or outer.
 * Linked list (newest first): static-array registry overflowed at 2048 entries with
 * App.xbf style/setter/visualstate churn, silently dropping the Page root. */
struct uwp_element *g_all_uwp_elems_head = NULL;
int g_all_uwp_elem_cnt = 0;
SRWLOCK g_all_uwp_elems_lock = SRWLOCK_INIT;
BOOL g_layout_dirty = TRUE;
BOOL g_paint_dirty = TRUE;
UINT32 g_layout_gen = 1;
struct uwp_element *g_open_overlay_nav = NULL;
struct uwp_element *g_captured_elem = NULL;
struct uwp_element *g_hovered_elem = NULL;
/* Last PAGE-kind element created (set by uwp_element_create). Navigate uses it
 * as fallback when the RCW page pointer cannot be resolved to an element. */
struct uwp_element *g_last_created_page = NULL;
/* Page element adopted by the last Frame.Navigate; rendered directly because
 * Frame.content often holds an unresolvable MCG RCW pointer. */
__thread struct uwp_element *g_navigated_page_el = NULL;

HWND g_popup_hwnd = NULL;
HWND g_sub_popup_hwnd = NULL;
struct uwp_element *g_popup_owner_el = NULL;
struct uwp_element *g_last_closed_flyout = NULL;
DWORD g_last_closed_tick = 0;

struct uwp_accel_entry *g_accel_entries = NULL;
int g_accel_cnt = 0;
static int g_accel_cap = 0;

static inline BOOL uwp_prop_name_equal( const WCHAR *a, const WCHAR *b )
{
    for (; *a && *a == *b; a++, b++) ;
    return *a == *b;
}

int uwp_dp_name_id( const WCHAR *name );

struct uwp_element *uwp_find_owning_page( struct uwp_element *el )
{
    struct uwp_element *cur = el;
    int depth = 0;
    while (cur && depth < 64)
    {
        if (cur->kind == UWP_KIND_PAGE || cur->kind == UWP_KIND_USER_CONTROL)
            return cur;
        if (cur->parent)
            cur = cur->parent;
        else if (cur->owner_component && cur->owner_component != cur)
            cur = cur->owner_component;
        else
            break;
        depth++;
    }
    if (el && el->owner_component) return el->owner_component;
    return g_navigated_page_el ? g_navigated_page_el : __atomic_load_n( &g_last_created_page, __ATOMIC_ACQUIRE );
}

void uwp_accel_register( struct uwp_element *accel_el, struct uwp_element *target_el,
                                UINT vk, UINT mods, BOOL enabled )
{
    struct uwp_element *page_el;
    int i;

    if (!vk) return;
    if (!target_el && accel_el) target_el = accel_el->accel_target;
    page_el = target_el ? uwp_find_owning_page( target_el ) : (accel_el ? uwp_find_owning_page( accel_el ) : g_navigated_page_el);

    AcquireSRWLockExclusive( &g_all_uwp_elems_lock );
    if (accel_el)
    {
        for (i = 0; i < g_accel_cnt; i++)
        {
            if (g_accel_entries[i].accel_el == accel_el)
            {
                if (target_el) g_accel_entries[i].target_el = target_el;
                if (page_el) g_accel_entries[i].page_el = page_el;
                g_accel_entries[i].vk = vk;
                g_accel_entries[i].mods = mods;
                g_accel_entries[i].enabled = enabled;
                TRACE( "accel_reg(update): vk=%#x mods=%#x enabled=%d target=%s (%s) page=%s (%s)\n",
                       vk, mods, enabled,
                       g_accel_entries[i].target_el ? debugstr_w(g_accel_entries[i].target_el->class_name) : "?",
                       g_accel_entries[i].target_el ? debugstr_w(g_accel_entries[i].target_el->name) : "",
                       g_accel_entries[i].page_el ? debugstr_w(g_accel_entries[i].page_el->class_name) : "?",
                       g_accel_entries[i].page_el ? debugstr_w(g_accel_entries[i].page_el->name) : "" );
                ReleaseSRWLockExclusive( &g_all_uwp_elems_lock );
                return;
            }
        }
    }
    else if (target_el)
    {
        for (i = 0; i < g_accel_cnt; i++)
        {
            if (!g_accel_entries[i].accel_el && g_accel_entries[i].target_el == target_el &&
                g_accel_entries[i].vk == vk && g_accel_entries[i].mods == mods)
            {
                g_accel_entries[i].enabled = enabled;
                if (page_el) g_accel_entries[i].page_el = page_el;
                ReleaseSRWLockExclusive( &g_all_uwp_elems_lock );
                return;
            }
        }
    }
    if (xaml_vec_grow( (void **)&g_accel_entries, &g_accel_cap, g_accel_cnt + 1, sizeof(*g_accel_entries), 32 ))
    {
        struct uwp_accel_entry *e = &g_accel_entries[g_accel_cnt++];
        e->accel_el = accel_el;
        e->target_el = target_el;
        e->page_el = page_el;
        e->vk = vk;
        e->mods = mods;
        e->enabled = enabled;
        TRACE( "accel_reg: vk=%#x mods=%#x enabled=%d target=%s (%s) page=%s (%s) total=%d\n",
               vk, mods, enabled,
               target_el ? debugstr_w(target_el->class_name) : "?",
               target_el ? debugstr_w(target_el->name) : "",
               page_el ? debugstr_w(page_el->class_name) : "?",
               page_el ? debugstr_w(page_el->name) : "",
               g_accel_cnt );
    }
    ReleaseSRWLockExclusive( &g_all_uwp_elems_lock );
}

void uwp_clear_global_elem_refs( struct uwp_element *el )
{
    int i;
    if (!el) return;
    uwp_open_popups_remove( el );
    uwp_http_img_remove_waiter( el );
    xaml_clear_active_swapchain_panel_elem( el );
    AcquireSRWLockExclusive( &g_all_uwp_elems_lock );
    if (g_open_overlay_nav == el) g_open_overlay_nav = NULL;
    if (g_captured_elem == el) g_captured_elem = NULL;
    if (g_hovered_elem == el) g_hovered_elem = NULL;
    if (g_focused_textbox == el) g_focused_textbox = NULL;
    if (__atomic_load_n( &g_last_created_page, __ATOMIC_RELAXED ) == el)
        __atomic_store_n( &g_last_created_page, NULL, __ATOMIC_RELEASE );
    if (g_navigated_page_el == el) g_navigated_page_el = NULL;
    if (g_popup_owner_el == el) g_popup_owner_el = NULL;
    if (g_last_closed_flyout == el) g_last_closed_flyout = NULL;
    if (g_open_combobox == el) g_open_combobox = NULL;
    if (g_open_cdp == el) g_open_cdp = NULL;
    if (g_routed_args_el == el) g_routed_args_el = NULL;
    for (i = 0; i < g_accel_cnt; )
    {
        if (g_accel_entries[i].accel_el == el || g_accel_entries[i].target_el == el || g_accel_entries[i].page_el == el)
            g_accel_entries[i] = g_accel_entries[--g_accel_cnt];
        else
            i++;
    }
    ReleaseSRWLockExclusive( &g_all_uwp_elems_lock );
}

UINT uwp_parse_vk_string( const WCHAR *s )
{
    if (!s || !s[0]) return 0;
    if (!s[1])
    {
        WCHAR ch = towupper( s[0] );
        if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) return (UINT)ch;
        if (ch == '+') return VK_OEM_PLUS;
        if (ch == '-') return VK_OEM_MINUS;
        if (ch == '.') return VK_OEM_PERIOD;
        if (ch == ',') return VK_OEM_COMMA;
    }
    if (!wcsicmp( s, L"Insert" )) return VK_INSERT;
    if (!wcsicmp( s, L"Delete" )) return VK_DELETE;
    if (!wcsicmp( s, L"Escape" ) || !wcsicmp( s, L"Esc" )) return VK_ESCAPE;
    if (!wcsicmp( s, L"Back" ) || !wcsicmp( s, L"Backspace" )) return VK_BACK;
    if (!wcsicmp( s, L"Enter" ) || !wcsicmp( s, L"Return" )) return VK_RETURN;
    if (!wcsicmp( s, L"Tab" )) return VK_TAB;
    if (!wcsicmp( s, L"Space" )) return VK_SPACE;
    if (!wcsicmp( s, L"Up" )) return VK_UP;
    if (!wcsicmp( s, L"Down" )) return VK_DOWN;
    if (!wcsicmp( s, L"Left" )) return VK_LEFT;
    if (!wcsicmp( s, L"Right" )) return VK_RIGHT;
    if ((s[0] == 'F' || s[0] == 'f') && s[1] >= '1' && s[1] <= '9')
    {
        int fn = _wtoi( s + 1 );
        if (fn >= 1 && fn <= 24) return (UINT)(VK_F1 + fn - 1);
    }
    return 0;
}

struct uwp_rd_bucket *uwp_rd_bucket_for_el( struct uwp_element *el, BOOL create )
{
    struct uwp_rd_bucket *b;
    if (!el) return NULL;
    if (el->rd_bucket) return el->rd_bucket;
    if (el->resources_rd)
    {
        b = get_rd_bucket( el->resources_rd, create );
        if (b) { b->owner_el = el; el->rd_bucket = b; }
        return b;
    }
    if (el->kind == UWP_KIND_RESOURCE_DICT)
    {
        b = get_rd_bucket( &el->IInspectable_iface, create );
        if (b) { b->owner_el = el; el->rd_bucket = b; }
        return b;
    }
    if (!create) return NULL;
    xaml_resource_dictionary_create_for_uwp( (void **)&el->resources_rd );
    if (!el->resources_rd) return NULL;
    b = get_rd_bucket( el->resources_rd, TRUE );
    if (b) { b->owner_el = el; el->rd_bucket = b; }
    return b;
}

const GUID IID_INotifyPropertyChanged_UWP =
    { 0xcf75d69c, 0xf2f4, 0x486b, { 0xb3, 0x02, 0xbb, 0x4c, 0x09, 0xba, 0xeb, 0xfa } };
const GUID IID_INotifyPropertyChanged_WinUI =
    { 0x90b17601, 0xb065, 0x586e, { 0x83, 0xd9, 0x9a, 0xdc, 0x3a, 0x69, 0x52, 0x84 } };
const GUID IID_IPropertyChangedEventHandler_UWP =
    { 0x50f19c16, 0x0a22, 0x4d8e, { 0xa0, 0x89, 0x1e, 0xa9, 0x95, 0x16, 0x57, 0xd2 } };
const GUID IID_IPropertyChangedEventHandler_WinUI =
    { 0xe3de52f6, 0x1e32, 0x5da6, { 0xbb, 0x2d, 0xb5, 0xb6, 0x09, 0x6c, 0x96, 0x2d } };
const GUID IID_IPropertyChangedEventArgs_UWP =
    { 0x4f33a9a0, 0x5cf4, 0x47a4, { 0xb1, 0x6f, 0xd7, 0xfa, 0xaf, 0x17, 0x45, 0x7e } };
const GUID IID_IPropertyChangedEventArgs_WinUI =
    { 0x63d0c952, 0x396b, 0x54f4, { 0xaf, 0x8c, 0xba, 0x87, 0x24, 0xa4, 0x27, 0xbf } };
const GUID IID_IDependencyPropertyChangedCallback_UWP =
    { 0x49c85e2a, 0xf407, 0x48e8, { 0x84, 0x54, 0x3e, 0x3f, 0x98, 0x31, 0xe9, 0xb9 } };


HRESULT xaml_dp_get_default_value( void *dp, IInspectable **out )
{
    IPropertyMetadata *meta = xaml_dp_get_metadata( dp );
    if (!out) return E_POINTER;
    *out = NULL;
    if (meta)
        return IPropertyMetadata_get_DefaultValue( meta, out );
    return S_OK;
}

/* --- IDependencyObject (slots 6=GetValue, 7=SetValue, 8=ClearValue, 9=ReadLocalValue, 10=GetAnimationBaseValue, 11=get_Dispatcher) --- */
HRESULT WINAPI uwp_do_GetValue( void *iface, void *dp, IInspectable **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    int i;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl || !dp) return S_OK;
    if (g_in_tap_diag)
        WARN( "TAP GetValue on %s (%s) dp=%p\n", debugstr_w(impl->class_name), debugstr_w(impl->name), dp );

    {
        int dp_id = uwp_dp_name_id( xaml_dp_get_name( dp ) );
        if (dp_id == UWP_DPID_DataContext)
        {
            struct uwp_element *cur;
            for (cur = impl; cur; cur = cur->parent)
            {
                if (cur->data_context)
                {
                    *out = cur->data_context;
                    IInspectable_AddRef( *out );
                    return S_OK;
                }
            }
        }
        if (dp_id == UWP_DPID_Text && uwp_has_text( impl ) &&
            uwp_is_text_input( impl ))
        {
            *out = box_string_value( uwp_elem_text( impl ) );
            if (*out) return S_OK;
        }
        if (dp_id == UWP_DPID_Flyout && impl->flyout)
        {
            *out = impl->flyout;
            IInspectable_AddRef( *out );
            return S_OK;
        }
        if (dp_id == UWP_DPID_IsChecked || dp_id == UWP_DPID_IsSelected)
        {
            *out = box_bool_value( impl->is_checked == 1 ? TRUE : FALSE );
            if (*out) return S_OK;
        }
        if (dp_id == UWP_DPID_IsEnabled)
        {
            *out = box_bool_value( impl->is_enabled ? TRUE : FALSE );
            if (*out) return S_OK;
        }
        if (dp_id == UWP_DPID_IsActive)
        {
            *out = box_bool_value( impl->is_active ? TRUE : FALSE );
            if (*out) return S_OK;
        }
        if (dp_id == UWP_DPID_Visibility)
        {
            *out = box_int32_value( impl->visibility );
            if (*out) return S_OK;
        }
    }

    AcquireSRWLockShared( &impl->dp_lock );
    for (i = 0; i < impl->dp_cnt; i++)
    {
        if (impl->dp_store[i].dp == dp)
        {
            *out = impl->dp_store[i].value;
            if (*out) IInspectable_AddRef( *out );
            ReleaseSRWLockShared( &impl->dp_lock );
            return S_OK;
        }
    }
    ReleaseSRWLockShared( &impl->dp_lock );

    /* Fall back to IPropertyMetadata::get_DefaultValue if DP has metadata */
    {
        IPropertyMetadata *meta = xaml_dp_get_metadata( dp );
        if (meta)
            IPropertyMetadata_get_DefaultValue( meta, out );
    }
    return S_OK;
}

static struct uwp_element *uwp_find_named_descendant( struct uwp_element *el, const WCHAR *name, int depth )
{
    if (!el || !name || !name[0] || depth > 8) return NULL;
    if (el->name[0] && uwp_prop_name_equal( el->name, name )) return el;
    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        struct uwp_element *r = (ch && ch != el) ? uwp_find_named_descendant( ch, name, depth + 1 ) : NULL;
        if (r) return r;
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < v->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
            struct uwp_element *r = (ch && ch != el) ? uwp_find_named_descendant( ch, name, depth + 1 ) : NULL;
            if (r) return r;
        }
    }
    return NULL;
}

BOOL uwp_replace_iface( IInspectable **slot, IInspectable *val )
{
    if (*slot == val) return FALSE;
    if (*slot) IInspectable_Release( *slot );
    *slot = val;
    if (*slot) IInspectable_AddRef( *slot );
    return TRUE;
}

IInspectable *uwp_dp_get_value_by_name( struct uwp_element *el, const WCHAR *name )
{
    IInspectable *val = NULL;
    int i;

    if (!el || !name || !name[0]) return NULL;
    AcquireSRWLockShared( &el->dp_lock );
    for (i = 0; i < el->dp_cnt; i++)
    {
        if (el->dp_store[i].dp &&
            uwp_prop_name_equal( xaml_dp_get_name( el->dp_store[i].dp ), name ))
        {
            val = el->dp_store[i].value;
            if (val) IInspectable_AddRef( val );
            break;
        }
    }
    ReleaseSRWLockShared( &el->dp_lock );
    return val;
}

void uwp_nav_adopt_menu_selector( struct uwp_element *host )
{
    struct uwp_element *nav;
    IInspectable *sel, *tmpl;
    int depth = 0;

    if (!host) return;
    nav = host->parent;
    while (nav && !uwp_is_nav_view( nav ) && depth++ < 12)
        nav = nav->parent;
    if (!nav || !uwp_is_nav_view( nav )) return;

    sel = uwp_dp_get_value_by_name( nav, L"MenuItemTemplateSelector" );
    tmpl = uwp_dp_get_value_by_name( nav, L"MenuItemTemplate" );
    uwp_replace_iface( &host->item_template_selector, sel );
    if (tmpl) uwp_replace_iface( &host->item_template, tmpl );
    if (sel) IInspectable_Release( sel );
    if (tmpl) IInspectable_Release( tmpl );
}

static struct uwp_element *uwp_nav_find_host( struct uwp_element *nav, UINT32 want_flag )
{
    int i;

    if (!nav) return NULL;
    if (nav->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( nav->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < v->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
            if (ch && (ch->name_flags & want_flag)) return ch;
        }
    }
    for (i = nav->named_cnt - 1; i >= 0; i--)
        if (nav->named_elems[i] && (nav->named_elems[i]->name_flags & want_flag))
            return nav->named_elems[i];
    return NULL;
}

void uwp_nav_view_materialize_host( struct uwp_element *nav, struct uwp_element *host )
{
    IInspectable *src;
    BOOL footer;

    if (!nav || !host) return;
    footer = (host->name_flags & UWP_NF_FOOTER_MENU_ITEMS_HOST) != 0;
    src = uwp_dp_get_value_by_name( nav, footer ? L"FooterMenuItemsSource" : L"MenuItemsSource" );
    if (!src)
        src = uwp_dp_get_value_by_name( nav, footer ? L"FooterMenuItems" : L"MenuItems" );
    uwp_nav_adopt_menu_selector( host );
    if (!src)
    {
        uwp_replace_iface( &host->items_source, NULL );
        if (host->children_coll) uwp_vec_Clear( host->children_coll );
        g_layout_dirty = TRUE;
        uwp_invalidate_window();
        return;
    }
    uwp_replace_iface( &host->items_source, src );
    uwp_items_ctrl_hook_source( host, src );
    uwp_items_ctrl_materialize_source( host, src );
    IInspectable_Release( src );
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
}

static void uwp_nav_view_refresh( struct uwp_element *nav, const WCHAR *dpn )
{
    struct uwp_element *host;
    BOOL menu = uwp_prop_name_equal( dpn, L"MenuItemsSource" ) ||
                uwp_prop_name_equal( dpn, L"MenuItems" ) ||
                uwp_prop_name_equal( dpn, L"MenuItemTemplateSelector" ) ||
                uwp_prop_name_equal( dpn, L"MenuItemTemplate" );
    BOOL footer = uwp_prop_name_equal( dpn, L"FooterMenuItemsSource" ) ||
                  uwp_prop_name_equal( dpn, L"FooterMenuItems" ) ||
                  uwp_prop_name_equal( dpn, L"MenuItemTemplateSelector" ) ||
                  uwp_prop_name_equal( dpn, L"MenuItemTemplate" );

    if (!menu && !footer) return;
    if (menu)
    {
        host = uwp_nav_find_host( nav, UWP_NF_MENU_ITEMS_HOST );
        if (host) uwp_nav_view_materialize_host( nav, host );
    }
    if (footer)
    {
        host = uwp_nav_find_host( nav, UWP_NF_FOOTER_MENU_ITEMS_HOST );
        if (host) uwp_nav_view_materialize_host( nav, host );
    }
}

/* Property-name dispatch: the SetValue/sync paths compare the current property
 * name against dozens of literals with wcscmp.  Map every name handled by the
 * dependency-object dispatchers to a stable small id once (FNV-64 open-addressed
 * table built at DLL attach), then compare ids (O(1)) instead of walking
 * literal chains.  Names are case-sensitive and unknown names resolve to
 * UWP_DPID_NONE, so matches are exactly the old wcscmp==0 set. */
static const WCHAR *const g_dp_names[] =
{
#define UWP_DP_NAME(n) L"" #n,
    UWP_DP_NAME_LIST(UWP_DP_NAME)
#undef UWP_DP_NAME
};

#define UWP_DP_SLOTS 1024
struct uwp_dp_slot
{
    ULONGLONG hash;
    int id;
};
static struct uwp_dp_slot g_dp_slots[UWP_DP_SLOTS];
static SRWLOCK g_dp_dispatch_lock = SRWLOCK_INIT;
static BOOL g_dp_slots_ready = FALSE;

static inline ULONGLONG uwp_dp_hash64( const WCHAR *s )
{
    ULONGLONG h = 14695981039346656037ULL;
    for (; *s; s++)
    {
        h ^= (ULONGLONG)(UINT16)*s;
        h *= 1099511628211ULL;
    }
    return h;
}

void uwp_dp_dispatch_init( void )
{
    unsigned int i;
    AcquireSRWLockExclusive( &g_dp_dispatch_lock );
    if (!g_dp_slots_ready)
    {
        for (i = 0; i < ARRAY_SIZE(g_dp_names); i++)
        {
            ULONGLONG h = uwp_dp_hash64( g_dp_names[i] );
            UINT32 idx = (UINT32)(h & (UWP_DP_SLOTS - 1));
            while (g_dp_slots[idx].id) idx = (idx + 1) & (UWP_DP_SLOTS - 1);
            g_dp_slots[idx].hash = h;
            g_dp_slots[idx].id = (int)i + 1;
        }
        g_dp_slots_ready = TRUE;
    }
    ReleaseSRWLockExclusive( &g_dp_dispatch_lock );
}

int uwp_dp_name_id( const WCHAR *name )
{
    ULONGLONG h;
    UINT32 idx;

    if (!name || !name[0]) return UWP_DPID_NONE;
    if (!g_dp_slots_ready) uwp_dp_dispatch_init();
    h = uwp_dp_hash64( name );
    xaml_dispatch_stats.dp_name_calls++;
    idx = (UINT32)(h & (UWP_DP_SLOTS - 1));
    while (g_dp_slots[idx].id)
    {
        if (g_dp_slots[idx].hash == h &&
            uwp_prop_name_equal( name, g_dp_names[g_dp_slots[idx].id - 1] ))
        {
            xaml_dispatch_stats.dp_name_hits++;
            return g_dp_slots[idx].id;
        }
        idx = (idx + 1) & (UWP_DP_SLOTS - 1);
    }
    xaml_dispatch_stats.dp_name_misses++;
    return UWP_DPID_NONE;
}

/* Test hooks: expose the property-name interning map and counters. */
int uwp_test_dp_name_id( const WCHAR *name )
{
    return uwp_dp_name_id( name );
}

void uwp_test_dp_name_stats( UINT64 *out )
{
    if (!out) return;
    out[0] = xaml_dispatch_stats.dp_name_calls;
    out[1] = xaml_dispatch_stats.dp_name_hits;
    out[2] = xaml_dispatch_stats.dp_name_misses;
}

void uwp_sa_add_tpl_binding( struct uwp_element *target_el, WORD pid, const WCHAR *src_prop, const WCHAR *target_prop )
{
    struct uwp_style_anim_ext *tsa;
    int sid, i;
    if (!target_el || !src_prop || !src_prop[0]) return;
    tsa = uwp_elem_ensure_style_anim( target_el );
    if (!tsa) return;
    sid = uwp_dp_name_id( src_prop );
    for (i = 0; i < tsa->tpl_bind_cnt; i++)
    {
        if (tsa->tpl_bindings[i].target_pid == pid &&
            (tsa->tpl_bindings[i].src_id ? tsa->tpl_bindings[i].src_id == sid
                                         : uwp_prop_name_equal( tsa->tpl_bindings[i].src_prop, src_prop )))
        {
            if (target_prop && target_prop[0] && !tsa->tpl_bindings[i].target_prop[0])
            {
                lstrcpynW( tsa->tpl_bindings[i].target_prop, target_prop, ARRAY_SIZE(tsa->tpl_bindings[i].target_prop) );
                tsa->tpl_bindings[i].target_id = uwp_dp_name_id( target_prop );
            }
            return;
        }
    }
    if (!xaml_vec_grow( (void **)&tsa->tpl_bindings, &tsa->tpl_bind_cap,
                        tsa->tpl_bind_cnt + 1, sizeof(*tsa->tpl_bindings), 4 ))
        return;
    tsa->tpl_bindings[tsa->tpl_bind_cnt].target_pid = pid;
    tsa->tpl_bindings[tsa->tpl_bind_cnt].src_id = sid;
    tsa->tpl_bindings[tsa->tpl_bind_cnt].target_id = target_prop ? uwp_dp_name_id( target_prop ) : UWP_DPID_NONE;
    lstrcpynW( tsa->tpl_bindings[tsa->tpl_bind_cnt].src_prop, src_prop,
               ARRAY_SIZE(tsa->tpl_bindings[tsa->tpl_bind_cnt].src_prop) );
    lstrcpynW( tsa->tpl_bindings[tsa->tpl_bind_cnt].target_prop, target_prop ? target_prop : L"",
               ARRAY_SIZE(tsa->tpl_bindings[tsa->tpl_bind_cnt].target_prop) );
    tsa->tpl_bind_cnt++;
}

static BOOL uwp_is_effectively_visible( const struct uwp_element *el )
{
    int depth = 0;
    const struct uwp_element *cur = el;
    while (cur && depth++ < 32)
    {
        if (cur->visibility != 0) return FALSE;
        cur = cur->parent;
    }
    return el != NULL;
}

static void uwp_apply_one_tpl_binding( struct uwp_element *owner, struct uwp_element *node,
                                       const struct uwp_tpl_binding_entry *tb, IInspectable *val )
{
    WORD tpid = tb->target_pid;
    const WCHAR *tprop = tb->target_prop;
    int tprop_id = tb->target_id;
    BOOL is_header = (tprop_id == UWP_DPID_Header);
    BOOL node_vis = uwp_is_effectively_visible( node );
    BOOL node_cp = (node->class_flags2 & UWP_CF2_CONTENT_PRESENTER) != 0;
    if (uwp_is_expander( node ) && is_header)
    {
        struct uwp_element *ve = val ? uwp_elem_from_any( val ) : NULL;
        if (ve && ve != node && ve != owner)
        {
            if (node_vis || !ve->parent || !uwp_is_effectively_visible( ve->parent ))
            {
                BOOL changed = uwp_replace_iface( &node->pane, val );
                if (node_vis && (!ve->parent || !uwp_is_effectively_visible( ve->parent )))
                    ve->parent = node;
                ve->in_visual_tree = TRUE;
                if (!ve->template_inflated || !ve->loaded_fired)
                    uwp_fire_loaded_tree( ve );
                if (changed)
                {
                    g_layout_dirty = TRUE;
                    uwp_invalidate_window();
                }
            }
        }
        else if (val)
        {
            WCHAR sbuf[256] = {0};
            if (uwp_unbox_string( val, sbuf, ARRAY_SIZE(sbuf) ))
            {
                uwp_elem_set_text( node, sbuf );
                uwp_invalidate_window();
            }
        }
        return;
    }
    if (tpid == XBF_PROP_TEXTBLOCK_TEXT ||
        tpid == XBF_PROP_CONTENT ||
        tpid == XBF_PROP_FONTICON_GLYPH ||
        tprop_id == UWP_DPID_Content || tprop_id == UWP_DPID_Text ||
        (node_cp && !tprop[0]))
    {
        struct uwp_element *ve = ((tpid == XBF_PROP_CONTENT || tprop_id == UWP_DPID_Content ||
                                   node_cp) && val)
                                 ? uwp_elem_from_any( val ) : NULL;
        if (ve && ve != node && ve != owner && ve != owner->template_root)
        {
            struct uwp_element *anc;
            BOOL is_cycle = FALSE;
            for (anc = node; anc; anc = anc->parent)
                if (anc == ve) { is_cycle = TRUE; break; }
            if (!is_cycle && (node_vis || !ve->parent || !uwp_is_effectively_visible( ve->parent )))
            {
                BOOL changed = uwp_replace_iface( &node->content, val );
                if (node_vis && (!ve->parent || !uwp_is_effectively_visible( ve->parent )))
                    ve->parent = node;
                ve->in_visual_tree = TRUE;
                if (!ve->template_inflated || !ve->loaded_fired)
                    uwp_fire_loaded_tree( ve );
                if (changed)
                {
                    g_layout_dirty = TRUE;
                    uwp_invalidate_window();
                }
            }
        }
        else if (tpid == XBF_PROP_TEXTBLOCK_TEXT || tpid == XBF_PROP_CONTENT || tpid == XBF_PROP_FONTICON_GLYPH ||
                 tprop_id == UWP_DPID_Text || tprop_id == UWP_DPID_Content)
        {
            WCHAR sbuf[256] = {0};
            if (val && uwp_unbox_string( val, sbuf, ARRAY_SIZE(sbuf) ))
            {
                uwp_elem_set_text( node, sbuf );
                g_layout_dirty = TRUE;
                uwp_invalidate_window();
            }
        }
        return;
    }
    if (tpid == XBF_PROP_UIELEMENT_VISIBILITY || tpid == XBF_PROP_UIELEMENT_VISIBILITY_V2 ||
        tprop_id == UWP_DPID_Visibility)
    {
        INT32 ev = 0;
        if (val && uwp_unbox_enum_int32( val, &ev, TRUE ))
        {
            BYTE nv = (ev != 0) ? 1 : 0;
            if (node->visibility != nv)
            {
                node->visibility = nv;
                g_layout_dirty = TRUE;
                uwp_invalidate_window();
            }
        }
        return;
    }
    if (tpid == XBF_PROP_CONTROL_FONTSIZE || tpid == XBF_PROP_TEXTBLOCK_FONTSIZE ||
        tpid == XBF_PROP_TEXTELEMENT_FONTSIZE || tpid == XBF_PROP_FONTICON_FONTSIZE ||
        tprop_id == UWP_DPID_FontSize)
    {
        double dv = 0.0;
        if (val && uwp_unbox_double( val, &dv ) && !isnan( dv ) && dv > 0.0)
        {
            node->font_size = dv;
            node->has_font_size = TRUE;
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
        }
        return;
    }
    if (node->kind == UWP_KIND_GRID && (tpid == XBF_PROP_GRID_COLUMN_SPACING || tpid == XBF_PROP_GRID_ROW_SPACING ||
                                        tprop_id == UWP_DPID_ColumnSpacing || tprop_id == UWP_DPID_RowSpacing))
    {
        double dv = 0.0;
        if (val && uwp_unbox_double( val, &dv ) && !isnan( dv ) && dv >= 0.0)
        {
            struct uwp_style_anim_ext *nsa = uwp_elem_ensure_style_anim( node );
            if (nsa)
            {
                if (tpid == XBF_PROP_GRID_COLUMN_SPACING || tprop_id == UWP_DPID_ColumnSpacing)
                    nsa->grid_col_spacing = dv;
                else
                    nsa->grid_row_spacing = dv;
                g_layout_dirty = TRUE;
                uwp_invalidate_window();
            }
        }
        return;
    }
    if (tpid == XBF_PROP_WIDTH || tprop_id == UWP_DPID_Width)
    {
        double dv = 0.0;
        if (val && uwp_unbox_double( val, &dv ) && !isnan( dv ) && dv >= 0.0)
        {
            node->width = (dv > 0.1) ? dv : 0.1;
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
        }
        return;
    }
    if (tpid == XBF_PROP_FRAMEWORKELEMENT_HEIGHT || tprop_id == UWP_DPID_Height)
    {
        double dv = 0.0;
        if (val && uwp_unbox_double( val, &dv ) && !isnan( dv ) && dv >= 0.0)
        {
            node->height = (dv > 0.1) ? dv : 0.1;
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
        }
        return;
    }
    if (tpid == XBF_PROP_HORIZONTAL_ALIGNMENT || tprop_id == UWP_DPID_HorizontalAlignment)
    {
        INT32 ev = 0;
        if (val && uwp_unbox_enum_int32( val, &ev, TRUE ))
        {
            node->h_align = (BYTE)ev;
            g_layout_dirty = TRUE;
        }
        return;
    }
    if (tpid == XBF_PROP_VERTICAL_ALIGNMENT || tprop_id == UWP_DPID_VerticalAlignment)
    {
        INT32 ev = 0;
        if (val && uwp_unbox_enum_int32( val, &ev, TRUE ))
        {
            node->v_align = (BYTE)ev;
            g_layout_dirty = TRUE;
        }
        return;
    }
    if (tpid == XBF_PROP_PANEL_BACKGROUND || tpid == XBF_PROP_BORDER_BACKGROUND ||
        tpid == XBF_PROP_CONTROL_BACKGROUND || tprop_id == UWP_DPID_Background)
    {
        struct uwp_element *be = val ? uwp_elem_from_any( val ) : NULL;
        if (be && uwp_elem_has_brush_argb( be ))
        {
            uwp_el_set_bg_argb( node, apply_opacity_to_argb( uwp_elem_brush_argb( be ), uwp_elem_brush_opacity( be ) ) );
            uwp_invalidate_window();
        }
        return;
    }
    if (tpid == XBF_PROP_BORDER_BRUSH || tpid == XBF_PROP_CONTROL_BORDER_BRUSH ||
        tpid == XBF_PROP_GRID_BORDER_BRUSH || tprop_id == UWP_DPID_BorderBrush)
    {
        struct uwp_element *be = val ? uwp_elem_from_any( val ) : NULL;
        if (be && uwp_elem_has_brush_argb( be ))
        {
            uwp_el_set_border_argb( node, apply_opacity_to_argb( uwp_elem_brush_argb( be ), uwp_elem_brush_opacity( be ) ) );
            uwp_invalidate_window();
        }
    }
}

static void uwp_sync_template_binding_tree( struct uwp_element *owner, struct uwp_element *node,
                                             const WCHAR *dpname, int dp_id, IInspectable *val, int depth )
{
    if (!owner || !node || !dpname || !dpname[0] || depth > 16) return;
    if (node->templated_parent == owner && node->style_anim && node->style_anim->tpl_bind_cnt > 0)
    {
        int bi;
        for (bi = 0; bi < node->style_anim->tpl_bind_cnt; bi++)
        {
            const struct uwp_tpl_binding_entry *tb = &node->style_anim->tpl_bindings[bi];
            if (tb->src_id ? tb->src_id == dp_id : uwp_prop_name_equal( tb->src_prop, dpname ))
                uwp_apply_one_tpl_binding( owner, node, tb, val );
        }
    }
    if (node->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( node->content );
        if (ch && ch != node) uwp_sync_template_binding_tree( owner, ch, dpname, dp_id, val, depth + 1 );
    }
    if (node->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( node->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < v->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
            if (ch && ch != node) uwp_sync_template_binding_tree( owner, ch, dpname, dp_id, val, depth + 1 );
        }
    }
}

void uwp_sync_template_presenter( struct uwp_element *impl, const WCHAR *dpname, IInspectable *val )
{
    static const struct { int dpid; const WCHAR *dp; const WCHAR *target; int target_id; } repeater_forwards[] = {
        { UWP_DPID_ItemsSource,          L"ItemsSource",          L"ItemsSource",  UWP_DPID_ItemsSource  },
        { UWP_DPID_ItemTemplate,         L"ItemTemplate",         L"ItemTemplate", UWP_DPID_ItemTemplate },
        { UWP_DPID_ItemTemplateSelector, L"ItemTemplateSelector", L"ItemTemplate", UWP_DPID_ItemTemplate },
    };
    static const struct { int dpid; const WCHAR *dp; const WCHAR *part; } presenter_forwards[] = {
        { UWP_DPID_Header,              L"Header",              L"HeaderPresenter"       },
        { UWP_DPID_IslandHeaderContent, L"IslandHeaderContent", L"IslandHeaderPresenter" },
        { UWP_DPID_IslandContent,       L"IslandContent",       L"IslandPresenter"       },
    };
    struct uwp_element *pres;
    int dp_id;
    size_t k;

    if (!impl || !dpname || !dpname[0]) return;
    dp_id = uwp_dp_name_id( dpname );
    if (impl->template_root)
        uwp_sync_template_binding_tree( impl, impl->template_root, dpname, dp_id, val, 0 );
    for (k = 0; k < ARRAY_SIZE(repeater_forwards); k++)
    {
        struct uwp_element *rep;
        int j;
        if (dp_id != repeater_forwards[k].dpid) continue;
        if (!val || (impl->class_flags & UWP_CF_RESP_ITEMS_REPEATER_LIST)) return;
        rep = uwp_find_named_descendant( impl, L"Repeater", 0 );
        if (!rep || rep == impl || !uwp_is_items_repeater( rep )) return;
        {
            void *target_dp = NULL;
            AcquireSRWLockShared( &rep->dp_lock );
            for (j = 0; j < rep->dp_cnt; j++)
            {
                const WCHAR *rdpn = xaml_dp_get_name( rep->dp_store[j].dp );
                int rdp_id = rdpn[0] ? uwp_dp_name_id( rdpn ) : UWP_DPID_NONE;
                if (rdpn[0] && (rdp_id ? rdp_id == repeater_forwards[k].target_id
                                       : uwp_prop_name_equal( rdpn, repeater_forwards[k].target )))
                {
                    if (rep->dp_store[j].value != val)
                    {
                        target_dp = rep->dp_store[j].dp;
                        IUnknown_AddRef( (IUnknown *)target_dp );
                    }
                    break;
                }
            }
            ReleaseSRWLockShared( &rep->dp_lock );
            if (target_dp)
            {
                WARN( "uwp_sync_template_presenter: forwarding %s -> Repeater.%s val=%p\n",
                      debugstr_w(dpname), debugstr_w(repeater_forwards[k].target), val );
                uwp_do_SetValue( &rep->IDependencyObject_iface, target_dp, val );
                IUnknown_Release( (IUnknown *)target_dp );
            }
        }
        return;
    }
    for (k = 0; k < ARRAY_SIZE(presenter_forwards); k++)
    {
        if (dp_id != presenter_forwards[k].dpid) continue;
        pres = uwp_find_named_descendant( impl, presenter_forwards[k].part, 0 );
        if (pres && uwp_replace_iface( &pres->content, val ))
            uwp_invalidate_window();
        return;
    }
}

static BOOL uwp_should_sync_display_text( const struct uwp_element *impl, int dp_id )
{
    if (dp_id == UWP_DPID_AutomationId || dp_id == UWP_DPID_Name ||
        dp_id == UWP_DPID_HelpText || dp_id == UWP_DPID_ItemStatus ||
        dp_id == UWP_DPID_LocalizedControlType || dp_id == UWP_DPID_FullDescription)
        return FALSE;
    if (uwp_is_tooltip( impl ) || uwp_is_nav_settings_item( impl ))
        return FALSE;
    return (impl->class_flags2 & UWP_CF2_DISPLAY_TEXT_CLASS) ||
           (impl->kind == UWP_KIND_TEXT_BLOCK && dp_id == UWP_DPID_Text);
}

static void uwp_tabview_handle_dp( struct uwp_element *impl, const WCHAR *dpname, int dp_id, IInspectable *val )
{
    static const struct { int dpid; const WCHAR *dp; size_t off; BOOL invalidate; } tab_dps[] = {
        { UWP_DPID_TabItemsSource,       L"TabItemsSource",              offsetof(struct uwp_nav_ext, tab_items_source),  TRUE  },
        { UWP_DPID_AddTabButtonCommand,  L"AddTabButtonCommand",         offsetof(struct uwp_nav_ext, tab_add_cmd),       FALSE },
        { UWP_DPID_AddTabButtonCommandParameter, L"AddTabButtonCommandParameter",offsetof(struct uwp_nav_ext, tab_add_cmd_param), FALSE },
    };
    struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
    INT32 ev = 0;
    size_t k;

    if (!nav) return;
    TRACE( "TabView SetValue dp=%s val=%p\n", debugstr_w(dpname), val );
    if (dp_id == UWP_DPID_CloseButtonOverlayMode && val && uwp_unbox_enum_int32( val, &ev, TRUE ))
    {
        nav->tab_close_overlay_mode = ev;
        uwp_invalidate_window();
        return;
    }
    if (dp_id == UWP_DPID_TabItemTemplate)
    {
        uwp_replace_iface( &impl->item_template, val );
        uwp_tabview_sync_containers( impl );
        uwp_invalidate_window();
        return;
    }
    if (dp_id == UWP_DPID_TabItems)
    {
        uwp_tabview_set_items( impl, val );
        return;
    }
    for (k = 0; k < ARRAY_SIZE(tab_dps); k++)
    {
        if (dp_id == tab_dps[k].dpid)
        {
            IInspectable **slot = (IInspectable **)((char *)nav + tab_dps[k].off);
            BOOL changed = uwp_replace_iface( slot, val );
            if (dp_id == UWP_DPID_TabItemsSource)
                uwp_tabview_sync_containers( impl );
            if (changed && tab_dps[k].invalidate)
                uwp_invalidate_window();
            return;
        }
    }
    if (val)
    {
        void *vm = NULL;
        if (SUCCEEDED(IInspectable_QueryInterface( val, &IID_ITabItemViewModel, &vm )) && vm)
        {
            IUnknown_Release( (IUnknown *)vm );
            if (uwp_replace_iface( &nav->selected_item, val ))
                uwp_invalidate_window();
        }
    }
}

static void uwp_sync_struct_tpl_props( struct uwp_element *owner, struct uwp_element *node, int depth )
{
    if (!owner || !node || depth > 16) return;
    if (node->templated_parent == owner && node->style_anim && node->style_anim->tpl_bind_cnt > 0)
    {
        int bi;
        BOOL node_cp = (node->class_flags2 & UWP_CF2_CONTENT_PRESENTER) != 0;
        for (bi = 0; bi < node->style_anim->tpl_bind_cnt; bi++)
        {
            const struct uwp_tpl_binding_entry *tb = &node->style_anim->tpl_bindings[bi];
            int sid = tb->src_id, tid = tb->target_id;
            if (sid == UWP_DPID_Content &&
                (tid == UWP_DPID_Content || tid == UWP_DPID_Text ||
                 tb->target_pid == XBF_PROP_CONTENT ||
                 tb->target_pid == XBF_PROP_TEXTBLOCK_TEXT ||
                 tb->target_pid == XBF_PROP_CONTENTPRESENTER_CONTENT || node_cp))
            {
                if (owner->content)
                    uwp_apply_one_tpl_binding( owner, node, tb, owner->content );
                else if (uwp_has_text( owner ))
                    uwp_elem_set_text( node, uwp_elem_text( owner ) );
            }
            else if (sid == UWP_DPID_Tag && owner->tag)
                uwp_apply_one_tpl_binding( owner, node, tb, owner->tag );
            else if (sid == UWP_DPID_Foreground && owner->has_fg)
                uwp_el_set_fg_argb( node, owner->fg_argb );
            else if (sid == UWP_DPID_FontFamily && uwp_elem_font_family( owner )[0])
                uwp_elem_set_font_family( node, uwp_elem_font_family( owner ) );
            else if (sid == UWP_DPID_Header && owner->pane)
                uwp_apply_one_tpl_binding( owner, node, tb, owner->pane );
            else if (sid == UWP_DPID_Padding &&
                     (tid == UWP_DPID_Padding || tb->target_pid == XBF_PROP_CONTROL_PADDING ||
                      tb->target_pid == XBF_PROP_BORDER_PADDING))
            {
                node->padding_l = owner->padding_l; node->padding_t = owner->padding_t;
                node->padding_r = owner->padding_r; node->padding_b = owner->padding_b;
            }
            else if (sid == UWP_DPID_Background && owner->has_bg)
                uwp_el_set_bg_argb( node, owner->bg_argb );
            else if (sid == UWP_DPID_BorderBrush && owner->has_border)
                uwp_el_set_border_argb( node, owner->border_argb );
            else if (sid == UWP_DPID_BorderThickness)
            {
                node->border_thick_l = owner->border_thick_l; node->border_thick_t = owner->border_thick_t;
                node->border_thick_r = owner->border_thick_r; node->border_thick_b = owner->border_thick_b;
            }
            else if (sid == UWP_DPID_CornerRadius && owner->corner_radius > 0.0)
                node->corner_radius = owner->corner_radius;
            else if (sid == UWP_DPID_FontSize && owner->has_font_size && owner->font_size > 0.0)
            {
                node->font_size = owner->font_size; node->has_font_size = TRUE;
            }
            else if (sid == UWP_DPID_HorizontalAlignment)
                node->h_align = owner->h_align;
            else if (sid == UWP_DPID_VerticalAlignment)
                node->v_align = owner->v_align;
            else if (sid == UWP_DPID_HorizontalContentAlignment && owner->has_h_content_align)
                node->h_align = owner->h_content_align;
            else if (sid == UWP_DPID_VerticalContentAlignment && owner->has_v_content_align)
                node->v_align = owner->v_content_align;
            else if (tb->src_prop[0])
            {
                IInspectable *srcv = NULL;
                int di;
                if (owner->dp_store)
                {
                    for (di = 0; di < owner->dp_cnt; di++)
                    {
                        const WCHAR *sdn = xaml_dp_get_name( owner->dp_store[di].dp );
                        int sdid;
                        if (!sdn || !sdn[0]) continue;
                        sdid = uwp_dp_name_id( sdn );
                        if ((sid != UWP_DPID_NONE && sid == sdid) ||
                            uwp_prop_name_equal( tb->src_prop, sdn ))
                        {
                            srcv = owner->dp_store[di].value;
                            break;
                        }
                    }
                }
                if (srcv)
                    uwp_apply_one_tpl_binding( owner, node, tb, srcv );
            }
        }
    }
    if (node->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( node->content );
        if (ch && ch != node) uwp_sync_struct_tpl_props( owner, ch, depth + 1 );
    }
    if (node->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( node->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < v->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
            if (ch && ch != node) uwp_sync_struct_tpl_props( owner, ch, depth + 1 );
        }
    }
}

void uwp_sync_all_template_presenters( struct uwp_element *impl )
{
    int i;
    if (!impl) return;
    if (impl->template_root)
        uwp_sync_struct_tpl_props( impl, impl->template_root, 0 );
    for (i = 0; i < impl->dp_cnt; i++)
    {
        const WCHAR *dpn = xaml_dp_get_name( impl->dp_store[i].dp );
        if (dpn[0])
            uwp_sync_template_presenter( impl, dpn, impl->dp_store[i].value );
    }
}

static BOOL uwp_dp_values_equal( IInspectable *a, IInspectable *b )
{
    boolean ba = FALSE, bb = FALSE;
    INT32 ia = 0, ib = 0;
    if (a == b) return TRUE;
    if (!a || !b) return FALSE;
    if (uwp_unbox_bool( a, &ba ) && uwp_unbox_bool( b, &bb ))
        return (ba != 0) == (bb != 0);
    if (uwp_unbox_int32( a, &ia ) && uwp_unbox_int32( b, &ib ))
        return ia == ib;
    return FALSE;
}

static void uwp_nav_sync_selection_tree( struct uwp_element *el, struct uwp_element *selected_nvi,
                                         IInspectable *selected_val, int depth )
{
    if (!el || depth > 6) return;
    if (uwp_is_nav_item( el ))
    {
        if (selected_nvi)
        {
            el->is_checked = (el == selected_nvi) ? 1 : 0;
        }
        else if (selected_val)
        {
            BOOL match = ((el->content && el->content == selected_val) ||
                          (el->data_context && el->data_context == selected_val) ||
                          (el->outer && el->outer == selected_val) ||
                          &el->IInspectable_iface == selected_val);
            el->is_checked = match ? 1 : 0;
        }
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < v->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
            if (ch && ch != el && !uwp_is_nav_view( ch ))
                uwp_nav_sync_selection_tree( ch, selected_nvi, selected_val, depth + 1 );
        }
    }
}

void uwp_nav_select_item( struct uwp_element *nav, struct uwp_element *nvi )
{
    IInspectable *item_val;
    if (!nvi) return;
    if (!nav)
    {
        struct uwp_element *cur;
        for (cur = nvi->parent; cur; cur = cur->parent)
        {
            if (uwp_is_nav_view( cur )) { nav = cur; break; }
        }
    }
    nvi->is_checked = 1;
    item_val = nvi->outer ? nvi->outer : &nvi->IInspectable_iface;
    if (nav)
    {
        struct uwp_nav_ext *ne = uwp_elem_ensure_nav( nav );
        IInspectable *selected_dp = NULL;
        int si;
        if (ne) uwp_replace_iface( &ne->selected_item, item_val );
        uwp_nav_sync_selection_tree( nav, nvi, NULL, 0 );
        AcquireSRWLockShared( &nav->dp_lock );
        for (si = 0; si < nav->dp_cnt; si++)
        {
            if (uwp_dp_name_id( xaml_dp_get_name( nav->dp_store[si].dp )) == UWP_DPID_SelectedItem )
            {
                selected_dp = (IInspectable *)nav->dp_store[si].dp;
                IInspectable_AddRef( selected_dp );
                break;
            }
        }
        ReleaseSRWLockShared( &nav->dp_lock );
        if (selected_dp)
        {
            uwp_do_SetValue( &nav->IDependencyObject_iface, selected_dp, item_val );
            IInspectable_Release( selected_dp );
        }
    }
    uwp_invalidate_window();
}

static void uwp_setval_sync_display_text( struct uwp_element *impl, const WCHAR *dpn, int dp_id, IInspectable *val )
{
    WCHAR str_val[2048];
    if (!val || !uwp_should_sync_display_text( impl, dp_id )) return;
    str_val[0] = 0;
    if (uwp_unbox_string( val, str_val, ARRAY_SIZE(str_val) ) && str_val[0])
    {
        uwp_elem_set_text( impl, str_val );
        TRACE( "SetValue updated display text on %s (%s) -> %s\n",
               debugstr_w(impl->class_name), debugstr_w(impl->name), debugstr_w(str_val) );
        uwp_invalidate_window();
    }
}

static void uwp_setval_apply_nav_dp( struct uwp_element *impl, const WCHAR *dpname, int dp_id, IInspectable *val )
{
    if (uwp_is_nav_view( impl ))
    {
        struct uwp_nav_ext *ne = uwp_elem_ensure_nav( impl );
        INT32 ev = 0;
        boolean bv = FALSE;
        double dv = 0.0;
        if (!ne) return;
        if (dp_id == UWP_DPID_PaneDisplayMode && val && uwp_unbox_enum_int32( val, &ev, TRUE ))
        {
            ne->nav_pane_display_mode = ev;
            ne->nav_pane_display_mode_set = TRUE;
            TRACE( "NavView(%s) SetValue PaneDisplayMode=%d\n", debugstr_w(impl->name), ev );
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
        }
        else if (dp_id == UWP_DPID_DisplayMode && val && uwp_unbox_enum_int32( val, &ev, TRUE ))
        {
            ne->nav_display_mode = ev;
            ne->nav_display_mode_set = TRUE;
            TRACE( "NavView(%s) SetValue DisplayMode=%d\n", debugstr_w(impl->name), ev );
        }
        else if (dp_id == UWP_DPID_IsPaneOpen && val && uwp_unbox_bool( val, &bv ))
        {
            int ni;
            ne->nav_is_pane_open = (bv != 0);
            for (ni = 0; ni < impl->named_cnt; ni++)
            {
                if (impl->named_elems[ni] && uwp_prop_name_equal( impl->named_elems[ni]->name, L"RootSplitView" ))
                {
                    uwp_sv_set_pane_open( impl->named_elems[ni], ne->nav_is_pane_open );
                    break;
                }
            }
            uwp_nav_track_open_state( impl );
            if (!ne->nav_is_pane_open) ne->nav_scroll_y = 0;
            TRACE( "NavView(%s) SetValue IsPaneOpen=%d\n", debugstr_w(impl->name), (int)ne->nav_is_pane_open );
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
        }
        else if (dp_id == UWP_DPID_OpenPaneLength && val && uwp_unbox_double( val, &dv ) && dv > 0.0)
        {
            ne->nav_open_pane_length = dv;
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
        }
        else if (dp_id == UWP_DPID_CompactPaneLength && val && uwp_unbox_double( val, &dv ) && dv > 0.0)
        {
            ne->nav_compact_pane_length = dv;
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
        }
        else if (dp_id == UWP_DPID_CompactModeThresholdWidth && val && uwp_unbox_double( val, &dv ) && dv > 0.0)
            ne->nav_compact_threshold = dv;
        else if (dp_id == UWP_DPID_ExpandedModeThresholdWidth && val && uwp_unbox_double( val, &dv ) && dv > 0.0)
            ne->nav_expanded_threshold = dv;
        else if (dp_id == UWP_DPID_IsSettingsVisible && val && uwp_unbox_bool( val, &bv ))
        {
            ne->nav_is_settings_visible = (bv != 0);
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
        }
        else if (dp_id == UWP_DPID_IsPaneToggleButtonVisible && val && uwp_unbox_bool( val, &bv ))
        {
            ne->nav_is_pane_toggle_visible = (bv != 0);
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
        }
        else if (dp_id == UWP_DPID_SelectedItem)
        {
            uwp_replace_iface( &ne->selected_item, val );
            if (val) uwp_nav_sync_selection_tree( impl, NULL, val, 0 );
            uwp_invalidate_window();
        }
        return;
    }
    if (uwp_is_nav_item( impl ))
    {
        boolean bv = FALSE;
        if (dp_id == UWP_DPID_Icon)
        {
            struct uwp_nav_ext *ne = uwp_elem_ensure_nav( impl );
            if (ne && uwp_replace_iface( &ne->nav_icon, val ))
                uwp_invalidate_window();
        }
        else if (dp_id == UWP_DPID_IsSelected && val && uwp_unbox_bool( val, &bv ))
        {
            if (bv) uwp_nav_select_item( NULL, impl );
            else { impl->is_checked = 0; uwp_invalidate_window(); }
        }
    }
    (void)dpname;
}

static void uwp_setval_apply_control_dp( struct uwp_element *impl, const WCHAR *dpname, int dp_id, IInspectable *val )
{
    double dv = 0.0;
    INT32 ev = 0;

    if (!dpname[0]) return;
    if (impl->class_flags2 & UWP_CF2_CONTENT_DIALOG)
    {
        WCHAR sbuf[128] = {0};
        struct uwp_dialog_ext *d = uwp_elem_ensure_dialog( impl );
        if (d)
        {
            if (dp_id == UWP_DPID_Title)
            {
                if (val) IInspectable_AddRef( val );
                if (d->dialog_title_obj) IInspectable_Release( d->dialog_title_obj );
                d->dialog_title_obj = val;
                d->dialog_title[0] = 0;
                if (val && !uwp_unbox_string( val, d->dialog_title, ARRAY_SIZE(d->dialog_title) ))
                {
                    struct uwp_element *tel = uwp_elem_from_any( val );
                    if (tel) uwp_paint_first_subtree_text( tel, d->dialog_title, ARRAY_SIZE(d->dialog_title), 0 );
                }
            }
            else if (dp_id == UWP_DPID_PrimaryButtonText)
            {
                if (val && uwp_unbox_string( val, sbuf, ARRAY_SIZE(sbuf) ))
                    lstrcpynW( d->dialog_primary_text, sbuf, ARRAY_SIZE(d->dialog_primary_text) );
                else
                    d->dialog_primary_text[0] = 0;
            }
            else if (dp_id == UWP_DPID_SecondaryButtonText)
            {
                if (val && uwp_unbox_string( val, sbuf, ARRAY_SIZE(sbuf) ))
                    lstrcpynW( d->dialog_secondary_text, sbuf, ARRAY_SIZE(d->dialog_secondary_text) );
                else
                    d->dialog_secondary_text[0] = 0;
            }
            else if (dp_id == UWP_DPID_CloseButtonText)
            {
                if (val && uwp_unbox_string( val, sbuf, ARRAY_SIZE(sbuf) ))
                    lstrcpynW( d->dialog_close_text, sbuf, ARRAY_SIZE(d->dialog_close_text) );
                else
                    d->dialog_close_text[0] = 0;
            }
            else if (dp_id == UWP_DPID_DefaultButton && val && uwp_unbox_enum_int32( val, &ev, TRUE ))
            {
                d->dialog_default_btn = ev;
            }
            else if (dp_id == UWP_DPID_Content && impl->content != val)
            {
                uwp_cc_put_Content( &impl->IContentControl_iface, val );
            }
        }
    }
    if (uwp_is_nav_view( impl ) || uwp_is_nav_item( impl ))
        uwp_setval_apply_nav_dp( impl, dpname, dp_id, val );
    else if (impl->class_flags & UWP_CF_RADIO_BUTTON)
    {
        INT32 iv = -1;
        if (dp_id == UWP_DPID_SelectedIndex && val && uwp_unbox_int32( val, &iv ))
            uwp_selector_set_selection( impl, iv, NULL, TRUE, FALSE );
        else if (dp_id == UWP_DPID_SelectedItem)
            uwp_selector_set_selection( impl, -1, val, FALSE, FALSE );
    }
    else if (uwp_is_combobox( impl ))
    {
        INT32 iv = -1;
        boolean bv = FALSE;
        WCHAR sbuf[64] = {0};
        if (dp_id == UWP_DPID_SelectedIndex && val && uwp_unbox_int32( val, &iv ))
            uwp_selector_set_selection( impl, iv, NULL, TRUE, FALSE );
        else if (dp_id == UWP_DPID_SelectedItem)
            uwp_selector_set_selection( impl, -1, val, FALSE, FALSE );
        else if (dp_id == UWP_DPID_IsDropDownOpen && val && uwp_unbox_bool( val, &bv ))
            uwp_combobox_set_open( impl, bv != 0 );
        else if (dp_id == UWP_DPID_DisplayMemberPath && val && uwp_unbox_string( val, sbuf, ARRAY_SIZE(sbuf) ))
        {
            struct uwp_nav_ext *ne = uwp_elem_ensure_nav( impl );
            if (ne) lstrcpynW( ne->display_member_path, sbuf, ARRAY_SIZE(ne->display_member_path) );
        }
    }

    else if (uwp_is_calendar_date_picker( impl ))
    {
        boolean bv = FALSE;
        WCHAR sbuf[128] = {0};
        if (dp_id == UWP_DPID_IsCalendarOpen && val && uwp_unbox_bool( val, &bv ))
            uwp_cdp_set_open( impl, bv != 0 );
        else if (dp_id == UWP_DPID_Header && val && uwp_unbox_string( val, sbuf, ARRAY_SIZE(sbuf) ))
        {
            struct uwp_nav_ext *ne = uwp_elem_ensure_nav( impl );
            if (ne) { lstrcpynW( ne->cdp_header, sbuf, ARRAY_SIZE(ne->cdp_header) ); g_layout_dirty = TRUE; uwp_invalidate_window(); }
        }
        else if (dp_id == UWP_DPID_PlaceholderText && val && uwp_unbox_string( val, sbuf, ARRAY_SIZE(sbuf) ))
        {
            struct uwp_nav_ext *ne = uwp_elem_ensure_nav( impl );
            if (ne)
            {
                lstrcpynW( ne->cdp_placeholder, sbuf, ARRAY_SIZE(ne->cdp_placeholder) );
                if (!ne->cdp_has_date && sbuf[0]) uwp_elem_set_text( impl, sbuf );
                uwp_invalidate_window();
            }
        }
        else if (dp_id == UWP_DPID_Date)
        {
            if (!val)
                uwp_cdp_set_date( impl, 0, FALSE, FALSE );
            else
            {
                void *iref = NULL;
                if (SUCCEEDED(IInspectable_QueryInterface( val, &IID_IReference_DateTime_UWP, &iref )) && iref)
                {
                    const struct abi_iref_int64 *ir = (const struct abi_iref_int64 *)iref;
                    INT64 ticks = 0;
                    if (ir->lpVtbl->get_Value && SUCCEEDED(ir->lpVtbl->get_Value( iref, &ticks )))
                        uwp_cdp_set_date( impl, ticks, TRUE, FALSE );
                    IUnknown_Release( (IUnknown *)iref );
                }
            }
        }
    }
    else if (dp_id == UWP_DPID_Header && !uwp_is_calendar_date_picker( impl ))
    {
        uwp_replace_iface( &impl->header, val );
        if (val)
        {
            struct uwp_element *ch = uwp_elem_from_any( val );
            if (ch && ch != impl)
            {
                if (uwp_is_expander( impl ) || impl->kind == UWP_KIND_CONTENT_CONTROL)
                    uwp_replace_iface( &impl->pane, val );
                ch->parent = impl;
                if (impl->in_visual_tree) ch->in_visual_tree = impl->in_visual_tree;
                if (impl->data_context && !ch->data_context)
                    uwp_propagate_data_context( ch, impl->data_context );
                g_layout_dirty = TRUE;
                uwp_invalidate_window();
            }
            else
            {
                WCHAR sbuf[256] = {0};
                if (uwp_unbox_string( val, sbuf, ARRAY_SIZE(sbuf) ) && sbuf[0])
                {
                    uwp_elem_set_text( impl, sbuf );
                    uwp_invalidate_window();
                }
            }
        }
    }
    if (uwp_is_expander( impl ))
    {
        boolean bv = FALSE;
        if (dp_id == UWP_DPID_IsExpanded && val && uwp_unbox_bool( val, &bv ))
        {
            impl->is_open = (bv != 0);
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
        }
    }
    else if (uwp_is_pivot( impl ))
    {
        INT32 iv = -1;
        if (dp_id == UWP_DPID_SelectedIndex && val && uwp_unbox_int32( val, &iv ))
        {
            uwp_selector_set_selection( impl, iv, NULL, TRUE, FALSE );
            g_layout_dirty = TRUE;
        }
        else if (dp_id == UWP_DPID_SelectedItem)
        {
            uwp_selector_set_selection( impl, -1, val, FALSE, FALSE );
            g_layout_dirty = TRUE;
        }
    }
    else if (impl->class_flags2 & UWP_CF2_SPLITVIEW)
    {
        boolean bv = FALSE;
        if (dp_id == UWP_DPID_IsPaneOpen && val && uwp_unbox_bool( val, &bv ))
            impl->is_open = (bv != 0);
        else if (dp_id == UWP_DPID_DisplayMode && val && uwp_unbox_enum_int32( val, &ev, TRUE ))
            impl->orientation = ev;
    }
    else if (uwp_is_toggle_switch( impl ))
    {
        boolean bv = FALSE;
        if (dp_id == UWP_DPID_IsOn && val && uwp_unbox_bool( val, &bv ))
        {
            impl->is_checked = bv ? 1 : 0;
            uwp_invalidate_window();
        }
    }
    else if (impl->kind == UWP_KIND_GRID && (dp_id == UWP_DPID_ColumnSpacing || dp_id == UWP_DPID_RowSpacing))
    {
        if (val && uwp_unbox_double( val, &dv ) && !isnan( dv ) && dv >= 0.0)
        {
            struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
            if (sa)
            {
                if (dp_id == UWP_DPID_ColumnSpacing) sa->grid_col_spacing = dv;
                else sa->grid_row_spacing = dv;
                g_layout_dirty = TRUE;
                uwp_invalidate_window();
            }
        }
    }

    if (dp_id == UWP_DPID_Command)
    {
        uwp_replace_iface( &impl->command, val );
        uwp_sync_command_can_execute( impl );
    }
    else if (dp_id == UWP_DPID_CommandParameter)
    {
        uwp_replace_iface( &impl->command_param, val );
        uwp_sync_command_can_execute( impl );
    }
    else if (dp_id == UWP_DPID_Visibility)
    {
        INT32 ev_vis = 0;
        if (val && uwp_unbox_enum_int32( val, &ev_vis, TRUE ))
        {
            int nv = (ev_vis != 0) ? 1 : 0;
            if (impl->visibility != nv)
            {
                impl->visibility = nv;
                g_layout_dirty = TRUE;
                uwp_invalidate_window();
            }
        }
    }
    else if (dp_id == UWP_DPID_IsEnabled)
    {
        boolean bv = TRUE;
        if (val && uwp_unbox_bool( val, &bv ))
        {
            boolean ne = bv ? TRUE : FALSE;
            if (impl->is_enabled != ne)
            {
                impl->is_enabled = ne;
                uwp_invalidate_window();
            }
        }
    }
    else if (dp_id == UWP_DPID_IsActive)
    {
        boolean bv = FALSE;
        impl->local_prop_mask |= UWP_LP_IS_ACTIVE;
        if (val && uwp_unbox_bool( val, &bv ))
        {
            BYTE na = bv ? 1 : 0;
            if (impl->is_active != na)
            {
                impl->is_active = na;
                uwp_invalidate_window();
            }
        }
    }
    else if (dp_id == UWP_DPID_Value && val && uwp_unbox_double( val, &dv ) && !isnan( dv ))
    {
        impl->range_val = dv;
        uwp_invalidate_window();
    }
    else if (dp_id == UWP_DPID_Minimum && val && uwp_unbox_double( val, &dv ) && !isnan( dv ))
    {
        impl->range_min = dv;
        uwp_invalidate_window();
    }
    else if (dp_id == UWP_DPID_Maximum && val && uwp_unbox_double( val, &dv ) && !isnan( dv ))
    {
        impl->range_max = dv;
        uwp_invalidate_window();
    }
    else if (dp_id == UWP_DPID_HorizontalContentAlignment && val && uwp_unbox_enum_int32( val, &ev, TRUE ))
    {
        impl->h_content_align = ev;
        impl->has_h_content_align = TRUE;
        uwp_invalidate_window();
    }
    else if (dp_id == UWP_DPID_VerticalContentAlignment && val && uwp_unbox_enum_int32( val, &ev, TRUE ))
    {
        impl->v_content_align = ev;
        impl->has_v_content_align = TRUE;
        uwp_invalidate_window();
    }
    else if (dp_id == UWP_DPID_Flyout)
    {
        uwp_replace_iface( &impl->flyout, val );
        uwp_invalidate_window();
    }
    else if (dp_id == UWP_DPID_Glyph && val)
    {
        WCHAR gbuf[32] = {0};
        if (uwp_unbox_string( val, gbuf, ARRAY_SIZE(gbuf) ) && gbuf[0])
        {
            uwp_elem_set_text( impl, gbuf );
            uwp_invalidate_window();
        }
    }
    else if (dp_id == UWP_DPID_Symbol && val && uwp_unbox_enum_int32( val, &ev, TRUE ))
    {
        WCHAR gbuf[2] = { (WCHAR)ev, 0 };
        if (ev > 0)
        {
            uwp_elem_set_text( impl, gbuf );
            if (!uwp_elem_font_family( impl )[0])
                uwp_elem_set_font_family( impl, L"Segoe MDL2 Assets" );
            uwp_invalidate_window();
        }
    }
    else if (dp_id == UWP_DPID_FontSize && val && uwp_unbox_double( val, &dv ) && dv > 0.0)
    {
        impl->font_size = dv;
        impl->has_font_size = TRUE;
        uwp_invalidate_window();
    }
    else if (dp_id == UWP_DPID_FontFamily && val)
    {
        struct uwp_element *ff = uwp_elem_from_any( val );
        const WCHAR *ffs = uwp_elem_font_family( ff );
        if (ffs && ffs[0])
            uwp_elem_set_font_family( impl, ffs );
        else
        {
            WCHAR sbuf[128] = {0};
            if (uwp_unbox_string( val, sbuf, ARRAY_SIZE(sbuf) ) && sbuf[0])
                uwp_elem_set_font_family( impl, sbuf );
        }
        uwp_invalidate_window();
    }
    else if (dp_id == UWP_DPID_Foreground)
    {
        if (!val)
        {
            impl->has_fg = FALSE;
            impl->fg_alpha = 0;
        }
        else
        {
            struct uwp_element *be = uwp_elem_from_any( val );
            if (be && uwp_elem_has_brush_argb( be ))
                uwp_el_set_fg_argb( impl, uwp_elem_brush_argb( be ) );
            else
            {
                void *scb = NULL;
                if (SUCCEEDED(IInspectable_QueryInterface( val, &IID_ISolidColorBrush_UWP, &scb )) && scb)
                {
                    const struct abi_solid_color_brush *sb = (const struct abi_solid_color_brush *)scb;
                    Color c = {0};
                    if (sb->lpVtbl->get_Color && SUCCEEDED(sb->lpVtbl->get_Color( scb, &c )))
                        uwp_el_set_fg_argb( impl, ((UINT32)c.A << 24) | ((UINT32)c.R << 16) | ((UINT32)c.G << 8) | c.B );
                    IUnknown_Release( (IUnknown *)scb );
                }
            }
        }
        uwp_invalidate_window();
    }
    else if (dp_id == UWP_DPID_IsChecked || dp_id == UWP_DPID_IsSelected)
    {
        boolean bv = FALSE;
        if (!val) impl->is_checked = 0;
        else if (uwp_unbox_bool( val, &bv )) impl->is_checked = bv ? 1 : 0;
        uwp_vsm_sync_control_state( impl );
        uwp_invalidate_window();
    }
    else if (impl->kind == UWP_KIND_POPUP)
    {
        boolean bv = FALSE;
        if (dp_id == UWP_DPID_IsOpen && val && uwp_unbox_bool( val, &bv ))
            uwp_popup_set_open( impl, bv != 0 );
        else if (dp_id == UWP_DPID_HorizontalOffset && val && uwp_unbox_double( val, &dv ) && !isnan( dv ))
        {
            impl->popup_h_offset = dv;
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
        }
        else if (dp_id == UWP_DPID_VerticalOffset && val && uwp_unbox_double( val, &dv ) && !isnan( dv ))
        {
            impl->popup_v_offset = dv;
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
        }
        else if (dp_id == UWP_DPID_IsLightDismissEnabled && val && uwp_unbox_bool( val, &bv ))
            impl->popup_light_dismiss = (bv != 0);
    }
    (void)dpname;
}

static void uwp_setval_apply_media_source_dp( struct uwp_element *impl, IInspectable *val )
{
    struct uwp_media_ext *m = uwp_elem_ensure_media( impl );
    impl->probe_flags &= ~UWP_PF_NO_IMG;
    if (m && m->img_source != val)
    {
        if (m->img_source) IInspectable_Release( m->img_source );
        m->img_source = val;
        if (m->img_source) IInspectable_AddRef( m->img_source );
    }
    if (val && m)
    {
        WCHAR resolved_src[512] = {0};
        struct uwp_element *src_el = uwp_elem_from_any( val );
        const WCHAR *src_str = uwp_elem_image_src( src_el );
        if (src_str[0])
            lstrcpynW( resolved_src, src_str, ARRAY_SIZE(resolved_src) );
        else if (!uwp_unbox_string( val, resolved_src, ARRAY_SIZE(resolved_src) ))
            uwp_extract_uri_string( val, resolved_src, ARRAY_SIZE(resolved_src) );
        if (resolved_src[0])
        {
            lstrcpynW( m->image_src, resolved_src, ARRAY_SIZE(m->image_src) );
            m->img_loaded = FALSE;
            InterlockedExchange( &m->img_loading, 0 );
            if (impl->parent && impl->parent->kind == UWP_KIND_IMAGE)
            {
                struct uwp_media_ext *pm = uwp_elem_ensure_media( impl->parent );
                impl->parent->probe_flags &= ~UWP_PF_NO_IMG;
                if (pm)
                {
                    lstrcpynW( pm->image_src, resolved_src, ARRAY_SIZE(pm->image_src) );
                    pm->img_loaded = FALSE;
                    InterlockedExchange( &pm->img_loading, 0 );
                }
            }
            uwp_invalidate_window();
        }
    }
    else if (impl->kind == UWP_KIND_IMAGE && m)
    {
        m->image_src[0] = 0;
        m->img_loaded = FALSE;
        InterlockedExchange( &m->img_loading, 0 );
        uwp_invalidate_window();
    }
}

static void uwp_setval_fire_metadata_cb( struct uwp_element *impl, void *dp,
                                         IPropertyMetadata *meta,
                                         IInspectable **old_val, IInspectable *val )
{
    IInspectable *def_val = xaml_pm_get_default_value( meta );
    IPropertyChangedCallback *cb = xaml_pm_get_callback( meta );
    struct uwp_dp_changed_args *args;
    IInspectable *sender;
    HRESULT cb_hr = S_OK;
    IInspectable *nv = NULL;

    if (!*old_val && def_val)
    {
        *old_val = def_val;
        IInspectable_AddRef( *old_val );
    }
    if (!cb || (!*old_val && !val)) return;

    args = uwp_dp_changed_args_create();
    if (!args) return;
    sender = impl->outer ? impl->outer : &impl->IInspectable_iface;
    args->dp = dp;
    xaml_dp_addref( dp );
    args->old_val = *old_val;
    if (*old_val) IInspectable_AddRef( *old_val );
    args->new_val = val;
    if (val) IInspectable_AddRef( val );
    TRACE( "uwp_do_SetValue invoking PropertyChangedCallback=%p sender=%p (%s) dp=%p (%s) old=%p new=%p\n",
           cb, sender, debugstr_w(impl->class_name), dp, debugstr_w(xaml_dp_get_name( dp )), *old_val, val );
    __TRY
    {
        cb_hr = IPropertyChangedCallback_Invoke( cb, (IDependencyObject *)sender,
                                                 (IDependencyPropertyChangedEventArgs *)args );
    }
    __EXCEPT_ALL { cb_hr = E_FAIL; }
    __ENDTRY;
    if (FAILED(cb_hr))
        WARN( "uwp_do_SetValue PropertyChangedCallback=%p sender=%p (%s) dp=%p -> FAILED hr %#lx\n",
              cb, sender, debugstr_w(impl->class_name), dp, cb_hr );
    IDependencyPropertyChangedEventArgs_get_NewValue( (IDependencyPropertyChangedEventArgs *)args, &nv );
    TRACE( "uwp_do_SetValue callback read NewValue -> %p (val %p)\n", (void *)nv, (void *)val );
    if (nv) IInspectable_Release( nv );
    dp_args_Release( args );
}

static void uwp_setval_fire_dp_callbacks( struct uwp_element *impl, void *dp )
{
    struct xaml_event_handler *cbs_snap[32];
    int snap_cnt = 0, i;

    AcquireSRWLockShared( &impl->dp_lock );
    for (i = 0; i < impl->dp_cb_cnt && snap_cnt < (int)ARRAY_SIZE(cbs_snap); i++)
    {
        if (impl->dp_cbs[i].dp == dp && impl->dp_cbs[i].callback)
        {
            cbs_snap[snap_cnt] = (struct xaml_event_handler *)impl->dp_cbs[i].callback;
            IUnknown_AddRef( (IUnknown *)cbs_snap[snap_cnt] );
            snap_cnt++;
        }
    }
    ReleaseSRWLockShared( &impl->dp_lock );

    for (i = 0; i < snap_cnt; i++)
    {
        void *sender = impl->outer ? (void *)impl->outer : (void *)&impl->IDependencyObject_iface;
        struct xaml_event_handler *h = cbs_snap[i];
        HRESULT cb_hr = S_OK;
        __TRY { cb_hr = h->lpVtbl->Invoke( h, sender, dp ); }
        __EXCEPT_ALL { cb_hr = E_FAIL; }
        __ENDTRY;
        TRACE( "uwp_do_SetValue dp_cb[%d] h=%p sender=%p (%s) dp=%p -> hr %#lx\n",
               i, h, sender, debugstr_w(impl->class_name), dp, cb_hr );
        IUnknown_Release( (IUnknown *)h );
    }
}

static void uwp_setval_post_commit( struct uwp_element *impl, const WCHAR *dpn, int dp_id, IInspectable *val )
{
    BOOL is_rep = uwp_is_items_repeater( impl );

    if (is_rep && impl->in_measure_arrange) return;
    if (is_rep)
    {
        struct uwp_element *rep;
        impl->last_measured_w = 0.0f;
        impl->last_measured_h = 0.0f;
        impl->probe_flags = 0;
        rep = uwp_find_named_descendant( impl, L"Repeater", 0 );
        if (rep && rep != impl && !rep->in_measure_arrange)
        {
            rep->last_measured_w = 0.0f;
            rep->last_measured_h = 0.0f;
            rep->probe_flags = 0;
        }
    }
    if (uwp_is_nav_view( impl ))
        uwp_nav_view_refresh( impl, dpn );
    if (dp_id && (dp_id == UWP_DPID_ItemsSource || dp_id == UWP_DPID_Content ||
        dp_id == UWP_DPID_Header || dp_id == UWP_DPID_DataContext || dp_id == UWP_DPID_Text ||
        dp_id == UWP_DPID_Visibility || dp_id == UWP_DPID_IsEnabled || dp_id == UWP_DPID_IsActive))
    {
        if (dp_id == UWP_DPID_Header && val && !uwp_is_calendar_date_picker( impl ) && impl->loaded_fired)
        {
            struct uwp_element *ch = uwp_elem_from_any( val );
            if (ch && ch != impl && !ch->loaded_fired)
                uwp_fire_loaded_tree( ch );
        }
        if (dp_id == UWP_DPID_Content || dp_id == UWP_DPID_DataContext)
        {
            impl->probe_flags = 0;
            if (!uwp_is_text_input( impl )) uwp_elem_set_placeholder( impl, NULL );
        }
        if (dp_id == UWP_DPID_ItemsSource)
        {
            uwp_replace_iface( &impl->items_source, val );
            if (val && !uwp_is_combobox( impl ))
            {
                uwp_nav_adopt_menu_selector( impl );
                uwp_items_ctrl_hook_source( impl, val );
                uwp_items_ctrl_materialize_source( impl, val );
            }
            else if (uwp_is_combobox( impl ) && uwp_elem_selected_item( impl ))
                uwp_selector_set_selection( impl, -1, uwp_elem_selected_item( impl ), FALSE, FALSE );
        }
        uwp_invalidate_window();
    }
    else if (is_rep)
        uwp_invalidate_window();
    (void)dpn;
}

HRESULT WINAPI uwp_do_SetValue( void *iface, void *dp, IInspectable *val )
{
    static __thread struct { struct uwp_element *el; void *dp; IInspectable *val; } setval_stack[64];
    static __thread int setval_depth = 0;
    struct uwp_element *impl = uwp_elem_from_any( iface );
    IInspectable *old_val = NULL;
    const WCHAR *dpn;
    IPropertyMetadata *meta;
    BOOL found_existing = FALSE, same_val = FALSE, pushed_setval = FALSE;
    int dp_id, i, si;

    if (!impl || !dp) return S_OK;
    for (si = 0; si < setval_depth; si++)
    {
        if (setval_stack[si].el == impl &&
            setval_stack[si].dp == dp && uwp_dp_values_equal( setval_stack[si].val, val ))
            return S_OK;
    }
    if (setval_depth >= (int)ARRAY_SIZE(setval_stack))
        return S_OK;

    xaml_dp_addref( dp );
    dpn = xaml_dp_get_name( dp );
    dp_id = uwp_dp_name_id( dpn );

    uwp_setval_sync_display_text( impl, dpn, dp_id, val );
    if (dp_id == UWP_DPID_DataContext)
        uwp_propagate_data_context( impl, val );
    if (uwp_is_tabview( impl ))
        uwp_tabview_handle_dp( impl, dpn, dp_id, val );
    else
        uwp_setval_apply_control_dp( impl, dpn, dp_id, val );

    AcquireSRWLockExclusive( &impl->dp_lock );
    for (i = 0; i < impl->dp_cnt; i++)
    {
        if (impl->dp_store[i].dp == dp)
        {
            found_existing = TRUE;
            old_val = impl->dp_store[i].value;
            if (old_val == val) { same_val = TRUE; break; }
            impl->dp_store[i].value = val;
            if (val) IInspectable_AddRef( val );
            break;
        }
    }
    if (!found_existing)
    {
        if (!xaml_vec_grow( (void **)&impl->dp_store, &impl->dp_cap, impl->dp_cnt + 1, sizeof(*impl->dp_store), 24 ))
        {
            ReleaseSRWLockExclusive( &impl->dp_lock );
            xaml_dp_release( dp );
            return E_OUTOFMEMORY;
        }
        impl->dp_store[impl->dp_cnt].dp = dp;
        xaml_dp_addref( dp );
        impl->dp_store[impl->dp_cnt].value = val;
        if (val) IInspectable_AddRef( val );
        impl->dp_cnt++;
    }
    ReleaseSRWLockExclusive( &impl->dp_lock );

    if (same_val)
    {
        xaml_dp_release( dp );
        return S_OK;
    }

    if (setval_depth < (int)ARRAY_SIZE(setval_stack))
    {
        setval_stack[setval_depth].el = impl;
        setval_stack[setval_depth].dp = dp;
        setval_stack[setval_depth].val = val;
        setval_depth++;
        pushed_setval = TRUE;
    }

    meta = xaml_dp_get_metadata( dp );
    if (dpn[0])
        uwp_sync_template_presenter( impl, dpn, val );
    if (dp_id == UWP_DPID_Style)
        uwp_fe_put_Style( &impl->IInspectable_iface, val );
    if (dp_id == UWP_DPID_Source || dp_id == UWP_DPID_UriSource || dp_id == UWP_DPID_ImageSource)
        uwp_setval_apply_media_source_dp( impl, val );
    if (meta)
        uwp_setval_fire_metadata_cb( impl, dp, meta, &old_val, val );

    uwp_setval_fire_dp_callbacks( impl, dp );
    if (dpn[0]) uwp_binding_notify_dp( impl, dpn );

    if (pushed_setval)
    {
        for (si = setval_depth - 1; si >= 0; si--)
        {
            if (setval_stack[si].el == impl && setval_stack[si].dp == dp)
            {
                setval_stack[si] = setval_stack[--setval_depth];
                break;
            }
        }
    }

    uwp_setval_post_commit( impl, dpn, dp_id, val );

    if (old_val) IInspectable_Release( old_val );
    xaml_dp_release( dp );
    return S_OK;
}

HRESULT WINAPI uwp_do_ClearValue( void *iface, void *dp )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *dpn = xaml_dp_get_name( dp );
    IInspectable *old_val = NULL;
    void *old_dp = NULL;
    int dp_id, i;
    if (!impl || !dp) return S_OK;
    dp_id = dpn[0] ? uwp_dp_name_id( dpn ) : UWP_DPID_NONE;
    if (dp_id)
    {
        if (dp_id == UWP_DPID_IsSelected || dp_id == UWP_DPID_IsChecked)
        {
            impl->is_checked = 0;
            uwp_invalidate_window();
        }
        else if (dp_id == UWP_DPID_SelectedItem && uwp_is_nav_view( impl ))
        {
            if (impl->nav) uwp_replace_iface( &impl->nav->selected_item, NULL );
            uwp_invalidate_window();
        }
    }
    AcquireSRWLockExclusive( &impl->dp_lock );
    for (i = 0; i < impl->dp_cnt; i++)
    {
        if (impl->dp_store[i].dp == dp)
        {
            old_val = impl->dp_store[i].value;
            old_dp = impl->dp_store[i].dp;
            impl->dp_store[i] = impl->dp_store[--impl->dp_cnt];
            break;
        }
    }
    ReleaseSRWLockExclusive( &impl->dp_lock );
    if (old_val) IInspectable_Release( old_val );
    xaml_dp_release( old_dp );
    return S_OK;
}

#define WM_XAML_DISP_RUN (WM_APP + 101)

/* Phase C4: fallback CoreDispatcher auxiliary on the winrt_object kernel.
 * Flat slot 0 is the historical ICoreDispatcher face; the type serves the
 * same IUnknown/IInspectable/IAgileObject/ICoreDispatcher/ICoreDispatcher2/
 * WithTaskPriority set, declines the combase tracker face, and keeps the
 * legacy Release-always-1 quirk while AddRef still increments from refs=1. */
struct uwp_fallback_dispatcher
{
    ICoreDispatcher ICoreDispatcher_iface;
    ICoreAcceleratorKeys ICoreAcceleratorKeys_iface;
    struct winrt_obj core;
    DWORD ui_tid;
    HWND msg_hwnd;
    ICoreDispatcher *inner;
    void *accel_handlers[16];
    EventRegistrationToken accel_tokens[16];
    int accel_cnt;
    LONG accel_token_next;
};
static const GUID IID_ICoreDispatcher2_loc =
    { 0x6f5e63c7, 0xe3aa, 0x4eae, { 0xb0, 0xe0, 0xdc, 0xf3, 0x21, 0xca, 0x4b, 0x2f } };
static const GUID IID_ICoreDispatcherWithTaskPriority_loc =
    { 0xbaafa942, 0x054c, 0x4c3c, { 0xa2, 0xc3, 0xa9, 0xb8, 0x0c, 0x0d, 0x68, 0xc7 } };
static const struct winrt_flat_face_entry uwp_core_disp_faces[] =
{
    { &IID_ICoreDispatcher, offsetof( struct uwp_fallback_dispatcher, ICoreDispatcher_iface ) },
    { &IID_ICoreAcceleratorKeys, offsetof( struct uwp_fallback_dispatcher, ICoreAcceleratorKeys_iface ) },
    { &IID_ICoreDispatcher2_loc, offsetof( struct uwp_fallback_dispatcher, ICoreDispatcher_iface ) },
    { &IID_ICoreDispatcherWithTaskPriority_loc, offsetof( struct uwp_fallback_dispatcher, ICoreDispatcher_iface ) },
};
static const GUID *const uwp_core_disp_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
};
static const struct winrt_type uwp_core_disp_type =
{
    "Windows.UI.Core.CoreDispatcher",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,   /* activate */
    NULL,   /* destroy: window-owned singleton lives for process lifetime */
    uwp_core_disp_reject_iids,
    ARRAY_SIZE( uwp_core_disp_reject_iids ),
    uwp_core_disp_faces,
    ARRAY_SIZE( uwp_core_disp_faces ),
};

static LRESULT CALLBACK uwp_core_disp_wndproc( HWND hwnd, UINT msg, WPARAM wp, LPARAM lp )
{
    if (msg == WM_XAML_DISP_RUN && lp)
    {
        IDispatchedHandler *cb = (IDispatchedHandler *)lp;
        __TRY
        {
            IDispatchedHandler_Invoke( cb );
        }
        __EXCEPT_ALL
        {
            WARN( "fallback CoreDispatcher callback %p faulted\n", cb );
        }
        __ENDTRY;
        IDispatchedHandler_Release( cb );
        return 0;
    }
    return DefWindowProcW( hwnd, msg, wp, lp );
}

static HRESULT WINAPI uwp_core_disp_QueryInterface( ICoreDispatcher *iface, REFIID iid, void **out )
{
    struct uwp_fallback_dispatcher *impl =
        CONTAINING_RECORD( iface, struct uwp_fallback_dispatcher, ICoreDispatcher_iface );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI uwp_core_disp_AddRef( ICoreDispatcher *iface )
{
    struct uwp_fallback_dispatcher *impl =
        CONTAINING_RECORD( iface, struct uwp_fallback_dispatcher, ICoreDispatcher_iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI uwp_core_disp_Release( ICoreDispatcher *iface )
{
    /* Historical quirk preserved: Release answers 1 without decrementing the
     * dynamically incrementing refs counter (fixed helper would answer 2 on
     * AddRef). */
    return 1;
}

static HRESULT WINAPI uwp_core_disp_GetIids( ICoreDispatcher *iface, ULONG *count, IID **iids )
{
    if (!count || !iids) return E_POINTER;
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI uwp_core_disp_GetRuntimeClassName( ICoreDispatcher *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Core.CoreDispatcher", 30, name );
}

static HRESULT WINAPI uwp_core_disp_GetTrustLevel( ICoreDispatcher *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI uwp_core_disp_get_HasThreadAccess( ICoreDispatcher *iface, boolean *value )
{
    struct uwp_fallback_dispatcher *impl = CONTAINING_RECORD( iface, struct uwp_fallback_dispatcher, ICoreDispatcher_iface );
    if (impl->inner) return ICoreDispatcher_get_HasThreadAccess( impl->inner, value );
    if (!value) return E_POINTER;
    *value = (GetCurrentThreadId() == impl->ui_tid) ? TRUE : FALSE;
    return S_OK;
}

static HRESULT WINAPI uwp_core_disp_ProcessEvents( ICoreDispatcher *iface, CoreProcessEventsOption options )
{
    struct uwp_fallback_dispatcher *impl = CONTAINING_RECORD( iface, struct uwp_fallback_dispatcher, ICoreDispatcher_iface );
    MSG msg;
    if (impl->inner) return ICoreDispatcher_ProcessEvents( impl->inner, options );
    while (PeekMessageW( &msg, NULL, 0, 0, PM_REMOVE ))
    {
        TranslateMessage( &msg );
        DispatchMessageW( &msg );
        if (options == CoreProcessEventsOption_ProcessOneAndAllPending) break;
    }
    return S_OK;
}

static HRESULT WINAPI uwp_core_disp_RunAsync( ICoreDispatcher *iface, CoreDispatcherPriority priority,
                                              IDispatchedHandler *callback, IAsyncAction **action )
{
    struct uwp_fallback_dispatcher *impl = CONTAINING_RECORD( iface, struct uwp_fallback_dispatcher, ICoreDispatcher_iface );
    if (impl->inner) return ICoreDispatcher_RunAsync( impl->inner, priority, callback, action );
    if (action) *action = NULL;
    if (!callback) return E_INVALIDARG;
    if (impl->msg_hwnd)
    {
        IDispatchedHandler_AddRef( callback );
        if (!PostMessageW( impl->msg_hwnd, WM_XAML_DISP_RUN, 0, (LPARAM)callback ))
        {
            IDispatchedHandler_Release( callback );
            return HRESULT_FROM_WIN32( GetLastError() );
        }
    }
    else
    {
        IDispatchedHandler_Invoke( callback );
    }
    return action ? xaml_async_action_create( action ) : S_OK;
}

static HRESULT WINAPI uwp_core_disp_RunIdleAsync( ICoreDispatcher *iface, IIdleDispatchedHandler *callback,
                                                  IAsyncAction **action )
{
    struct uwp_fallback_dispatcher *impl = CONTAINING_RECORD( iface, struct uwp_fallback_dispatcher, ICoreDispatcher_iface );
    if (impl->inner) return ICoreDispatcher_RunIdleAsync( impl->inner, callback, action );
    if (action) *action = NULL;
    if (!callback) return E_INVALIDARG;
    return action ? xaml_async_action_create( action ) : S_OK;
}

static SRWLOCK g_core_disp_accel_lock = SRWLOCK_INIT;

static HRESULT WINAPI uwp_core_accel_QueryInterface( ICoreAcceleratorKeys *iface, REFIID iid, void **out )
{
    struct uwp_fallback_dispatcher *impl =
        CONTAINING_RECORD( iface, struct uwp_fallback_dispatcher, ICoreAcceleratorKeys_iface );
    return ICoreDispatcher_QueryInterface( &impl->ICoreDispatcher_iface, iid, out );
}
static ULONG WINAPI uwp_core_accel_AddRef( ICoreAcceleratorKeys *iface )
{
    struct uwp_fallback_dispatcher *impl =
        CONTAINING_RECORD( iface, struct uwp_fallback_dispatcher, ICoreAcceleratorKeys_iface );
    return ICoreDispatcher_AddRef( &impl->ICoreDispatcher_iface );
}
static ULONG WINAPI uwp_core_accel_Release( ICoreAcceleratorKeys *iface )
{
    struct uwp_fallback_dispatcher *impl =
        CONTAINING_RECORD( iface, struct uwp_fallback_dispatcher, ICoreAcceleratorKeys_iface );
    return ICoreDispatcher_Release( &impl->ICoreDispatcher_iface );
}
static HRESULT WINAPI uwp_core_accel_GetIids( ICoreAcceleratorKeys *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_core_accel_GetRuntimeClassName( ICoreAcceleratorKeys *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Core.CoreDispatcher", 30, name );
}
static HRESULT WINAPI uwp_core_accel_GetTrustLevel( ICoreAcceleratorKeys *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI uwp_core_accel_add_AcceleratorKeyActivated( ICoreAcceleratorKeys *iface,
        __FITypedEventHandler_2_Windows__CUI__CCore__CCoreDispatcher_Windows__CUI__CCore__CAcceleratorKeyEventArgs *handler,
        EventRegistrationToken *cookie )
{
    struct uwp_fallback_dispatcher *impl =
        CONTAINING_RECORD( iface, struct uwp_fallback_dispatcher, ICoreAcceleratorKeys_iface );
    int i, slot = -1;

    if (cookie) cookie->value = 0;
    if (!handler) return E_INVALIDARG;
    AcquireSRWLockExclusive( &g_core_disp_accel_lock );
    for (i = 0; i < ARRAY_SIZE(impl->accel_handlers); i++)
        if (!impl->accel_handlers[i]) { slot = i; break; }
    if (slot >= 0)
    {
        IUnknown_AddRef( (IUnknown *)handler );
        impl->accel_handlers[slot] = handler;
        impl->accel_tokens[slot].value = ++impl->accel_token_next;
        impl->accel_cnt++;
        if (cookie) *cookie = impl->accel_tokens[slot];
    }
    ReleaseSRWLockExclusive( &g_core_disp_accel_lock );
    return slot >= 0 ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI uwp_core_accel_remove_AcceleratorKeyActivated( ICoreAcceleratorKeys *iface,
        EventRegistrationToken cookie )
{
    struct uwp_fallback_dispatcher *impl =
        CONTAINING_RECORD( iface, struct uwp_fallback_dispatcher, ICoreAcceleratorKeys_iface );
    void *handler = NULL;
    int i;

    AcquireSRWLockExclusive( &g_core_disp_accel_lock );
    for (i = 0; i < ARRAY_SIZE(impl->accel_handlers); i++)
        if (impl->accel_handlers[i] && impl->accel_tokens[i].value == cookie.value)
        {
            handler = impl->accel_handlers[i];
            impl->accel_handlers[i] = NULL;
            impl->accel_cnt--;
            break;
        }
    ReleaseSRWLockExclusive( &g_core_disp_accel_lock );
    if (handler) IUnknown_Release( (IUnknown *)handler );
    return S_OK;
}
static const ICoreAcceleratorKeysVtbl uwp_core_accel_vtbl =
{
    uwp_core_accel_QueryInterface,
    uwp_core_accel_AddRef,
    uwp_core_accel_Release,
    uwp_core_accel_GetIids,
    uwp_core_accel_GetRuntimeClassName,
    uwp_core_accel_GetTrustLevel,
    uwp_core_accel_add_AcceleratorKeyActivated,
    uwp_core_accel_remove_AcceleratorKeyActivated,
};

static const ICoreDispatcherVtbl uwp_core_disp_vtbl =
{
    uwp_core_disp_QueryInterface,
    uwp_core_disp_AddRef,
    uwp_core_disp_Release,
    uwp_core_disp_GetIids,
    uwp_core_disp_GetRuntimeClassName,
    uwp_core_disp_GetTrustLevel,
    uwp_core_disp_get_HasThreadAccess,
    uwp_core_disp_ProcessEvents,
    uwp_core_disp_RunAsync,
    uwp_core_disp_RunIdleAsync,
};

static struct uwp_fallback_dispatcher g_fallback_disp =
{
    { &uwp_core_disp_vtbl },
    { &uwp_core_accel_vtbl },
};
static CRITICAL_SECTION g_fallback_disp_cs = { NULL, -1, 0, 0, 0, 0 };

void uwp_depobj_objects_init( void )
{
    winrt_obj_init_flat_refs( &g_fallback_disp.core, &uwp_core_disp_type,
                              (void *)&g_fallback_disp.ICoreDispatcher_iface, 1 );
}

void * WINAPI uwp_test_fallback_dispatcher( void )
{
    return &g_fallback_disp.ICoreDispatcher_iface;
}

HRESULT uwp_get_fallback_dispatcher( ICoreDispatcher **value )
{
    if (!value) return E_POINTER;
    EnterCriticalSection( &g_fallback_disp_cs );
    if (!g_fallback_disp.msg_hwnd)
    {
        WNDCLASSEXW wc = { sizeof(wc) };
        wc.lpfnWndProc = uwp_core_disp_wndproc;
        wc.hInstance = GetModuleHandleW( NULL );
        wc.lpszClassName = L"WineXamlFallbackDispatcher";
        RegisterClassExW( &wc );
        g_fallback_disp.ui_tid = GetCurrentThreadId();
        g_fallback_disp.msg_hwnd = CreateWindowExW( 0, wc.lpszClassName, L"", 0,
                                                    0, 0, 0, 0, HWND_MESSAGE, NULL, wc.hInstance, NULL );
    }
    LeaveCriticalSection( &g_fallback_disp_cs );
    *value = &g_fallback_disp.ICoreDispatcher_iface;
    ICoreDispatcher_AddRef( *value );
    return S_OK;
}

static SRWLOCK g_core_disp_inner_lock = SRWLOCK_INIT;

HRESULT uwp_wrap_core_dispatcher( ICoreDispatcher *inner, ICoreDispatcher **value )
{
    HRESULT hr;
    ICoreDispatcher *old = NULL;

    if (!value) return E_POINTER;
    hr = uwp_get_fallback_dispatcher( value );
    if (FAILED(hr)) return hr;
    AcquireSRWLockExclusive( &g_core_disp_inner_lock );
    if (inner) ICoreDispatcher_AddRef( inner );
    old = g_fallback_disp.inner;
    g_fallback_disp.inner = inner;
    ReleaseSRWLockExclusive( &g_core_disp_inner_lock );
    if (old) ICoreDispatcher_Release( old );
    return S_OK;
}

struct uwp_accel_args
{
    __x_ABI_CWindows_CUI_CCore_CIAcceleratorKeyEventArgs IAcceleratorKeyEventArgs_iface;
    LONG ref;
    __x_ABI_CWindows_CUI_CCore_CCoreAcceleratorKeyEventType event_type;
    __x_ABI_CWindows_CSystem_CVirtualKey virtual_key;
    __x_ABI_CWindows_CUI_CCore_CCorePhysicalKeyStatus status;
};

static ULONG WINAPI uwp_accel_args_AddRef( __x_ABI_CWindows_CUI_CCore_CIAcceleratorKeyEventArgs *iface );
static ULONG WINAPI uwp_accel_args_Release( __x_ABI_CWindows_CUI_CCore_CIAcceleratorKeyEventArgs *iface );

static HRESULT WINAPI uwp_accel_args_QueryInterface( __x_ABI_CWindows_CUI_CCore_CIAcceleratorKeyEventArgs *iface,
                                                     REFIID iid, void **out )
{
    struct uwp_accel_args *impl = CONTAINING_RECORD( iface, struct uwp_accel_args, IAcceleratorKeyEventArgs_iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IAcceleratorKeyEventArgs ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IUnknown ))
    {
        *out = iface;
        uwp_accel_args_AddRef( iface );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI uwp_accel_args_AddRef( __x_ABI_CWindows_CUI_CCore_CIAcceleratorKeyEventArgs *iface )
{
    struct uwp_accel_args *impl = CONTAINING_RECORD( iface, struct uwp_accel_args, IAcceleratorKeyEventArgs_iface );
    return ++impl->ref;
}
static ULONG WINAPI uwp_accel_args_Release( __x_ABI_CWindows_CUI_CCore_CIAcceleratorKeyEventArgs *iface )
{
    struct uwp_accel_args *impl = CONTAINING_RECORD( iface, struct uwp_accel_args, IAcceleratorKeyEventArgs_iface );
    ULONG r = --impl->ref;
    if (!r) free( impl );
    return r;
}
static HRESULT WINAPI uwp_accel_args_GetIids( __x_ABI_CWindows_CUI_CCore_CIAcceleratorKeyEventArgs *iface,
                                              ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_accel_args_GetRuntimeClassName( __x_ABI_CWindows_CUI_CCore_CIAcceleratorKeyEventArgs *iface,
                                                          HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.UI.Core.AcceleratorKeyEventArgs";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}
static HRESULT WINAPI uwp_accel_args_GetTrustLevel( __x_ABI_CWindows_CUI_CCore_CIAcceleratorKeyEventArgs *iface,
                                                    TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI uwp_accel_args_get_EventType( __x_ABI_CWindows_CUI_CCore_CIAcceleratorKeyEventArgs *iface,
                                                    __x_ABI_CWindows_CUI_CCore_CCoreAcceleratorKeyEventType *value )
{
    struct uwp_accel_args *impl = CONTAINING_RECORD( iface, struct uwp_accel_args, IAcceleratorKeyEventArgs_iface );
    if (!value) return E_POINTER;
    *value = impl->event_type;
    return S_OK;
}
static HRESULT WINAPI uwp_accel_args_get_VirtualKey( __x_ABI_CWindows_CUI_CCore_CIAcceleratorKeyEventArgs *iface,
                                                     __x_ABI_CWindows_CSystem_CVirtualKey *value )
{
    struct uwp_accel_args *impl = CONTAINING_RECORD( iface, struct uwp_accel_args, IAcceleratorKeyEventArgs_iface );
    if (!value) return E_POINTER;
    *value = impl->virtual_key;
    return S_OK;
}
static HRESULT WINAPI uwp_accel_args_get_KeyStatus( __x_ABI_CWindows_CUI_CCore_CIAcceleratorKeyEventArgs *iface,
                                                    __x_ABI_CWindows_CUI_CCore_CCorePhysicalKeyStatus *value )
{
    struct uwp_accel_args *impl = CONTAINING_RECORD( iface, struct uwp_accel_args, IAcceleratorKeyEventArgs_iface );
    if (!value) return E_POINTER;
    *value = impl->status;
    return S_OK;
}
static const __x_ABI_CWindows_CUI_CCore_CIAcceleratorKeyEventArgsVtbl uwp_accel_args_vtbl =
{
    uwp_accel_args_QueryInterface,
    uwp_accel_args_AddRef,
    uwp_accel_args_Release,
    uwp_accel_args_GetIids,
    uwp_accel_args_GetRuntimeClassName,
    uwp_accel_args_GetTrustLevel,
    uwp_accel_args_get_EventType,
    uwp_accel_args_get_VirtualKey,
    uwp_accel_args_get_KeyStatus,
};

static struct uwp_accel_args *uwp_accel_args_create( UINT msg, WPARAM wparam, LPARAM lparam )
{
    struct uwp_accel_args *args = calloc( 1, sizeof(*args) );
    if (!args) return NULL;
    args->IAcceleratorKeyEventArgs_iface.lpVtbl = &uwp_accel_args_vtbl;
    args->ref = 1;
    args->virtual_key = (__x_ABI_CWindows_CSystem_CVirtualKey)wparam;
    switch (msg)
    {
    case WM_SYSKEYDOWN: args->event_type = CoreAcceleratorKeyEventType_SystemKeyDown; break;
    case WM_SYSKEYUP:   args->event_type = CoreAcceleratorKeyEventType_SystemKeyUp; break;
    case WM_KEYUP:      args->event_type = CoreAcceleratorKeyEventType_KeyUp; break;
    default:            args->event_type = CoreAcceleratorKeyEventType_KeyDown; break;
    }
    args->status.RepeatCount = LOWORD( lparam );
    args->status.ScanCode = (UINT)((lparam >> 16) & 0xFF);
    args->status.IsExtendedKey = ((lparam >> 24) & 1) ? TRUE : FALSE;
    args->status.IsMenuKeyDown = ((msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP) ||
                                  ((lparam >> 29) & 1) || (GetKeyState( VK_MENU ) & 0x8000)) ? TRUE : FALSE;
    args->status.WasKeyDown = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) ? TRUE : FALSE;
    args->status.IsKeyReleased = (msg == WM_KEYUP || msg == WM_SYSKEYUP) ? TRUE : FALSE;
    return args;
}

void uwp_core_disp_fire_accel_key( UINT msg, WPARAM wparam, LPARAM lparam )
{
    void *handlers[16];
    unsigned int count = 0, i;
    struct uwp_accel_args *args;

    if (msg != WM_KEYDOWN && msg != WM_KEYUP && msg != WM_SYSKEYDOWN && msg != WM_SYSKEYUP) return;
    AcquireSRWLockShared( &g_core_disp_accel_lock );
    for (i = 0; i < ARRAY_SIZE(g_fallback_disp.accel_handlers); i++)
        if (g_fallback_disp.accel_handlers[i])
        {
            handlers[count] = g_fallback_disp.accel_handlers[i];
            IUnknown_AddRef( (IUnknown *)handlers[count] );
            count++;
        }
    ReleaseSRWLockShared( &g_core_disp_accel_lock );
    if (!count) return;

    args = uwp_accel_args_create( msg, wparam, lparam );
    if (args)
    {
        ICoreDispatcher *sender = &g_fallback_disp.ICoreDispatcher_iface;
        for (i = 0; i < count; i++)
        {
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreDispatcher_Windows__CUI__CCore__CAcceleratorKeyEventArgs *h = handlers[i];
            __TRY
            {
                __FITypedEventHandler_2_Windows__CUI__CCore__CCoreDispatcher_Windows__CUI__CCore__CAcceleratorKeyEventArgs_Invoke(
                    h, sender, &args->IAcceleratorKeyEventArgs_iface );
            }
            __EXCEPT_ALL
            {
            }
            __ENDTRY;
        }
        uwp_accel_args_Release( &args->IAcceleratorKeyEventArgs_iface );
    }
    for (i = 0; i < count; i++)
        IUnknown_Release( (IUnknown *)handlers[i] );
}

HRESULT WINAPI uwp_do_get_Dispatcher( void *iface, void **value )
{
    ICoreWindow *cw;
    if (!value) return E_POINTER;
    *value = NULL;
    cw = get_current_core_window();
    if (cw)
    {
        HRESULT hr = ICoreWindow_get_Dispatcher( cw, (ICoreDispatcher **)value );
        ICoreWindow_Release( cw );
        if (SUCCEEDED(hr) && *value) return hr;
    }
    return uwp_get_fallback_dispatcher( (ICoreDispatcher **)value );
}

/* DispatcherQueue is thread-affine; cache per-thread so another UI thread
 * never receives the first thread's queue.  The cache holds one reference
 * (the caller receives the GetForCurrentThread reference). */
static __thread IInspectable *g_cached_ui_dispatcher_queue;

HRESULT WINAPI uwp_do_get_DispatcherQueue( void *iface, void **value )
{
    const WCHAR *name = NULL;
    const GUID *statics_iid = NULL;
    HSTRING hstr;
    IInspectable *statics = NULL;
    IInspectable *dq = NULL;
    HRESULT hr;

    xaml_dialect_dispatcher_queue_info( &name, &statics_iid );

    if (!value) return E_POINTER;
    *value = NULL;
    if (g_cached_ui_dispatcher_queue)
    {
        IInspectable_AddRef( g_cached_ui_dispatcher_queue );
        *value = g_cached_ui_dispatcher_queue;
        return S_OK;
    }
    hr = WindowsCreateString( name, lstrlenW(name), &hstr );
    if (FAILED(hr)) return hr;
    hr = RoGetActivationFactory( hstr, statics_iid, (void **)&statics );
    WindowsDeleteString( hstr );
    if (SUCCEEDED(hr) && statics)
    {
        const struct abi_dispatcher_queue_statics *dqs = (const struct abi_dispatcher_queue_statics *)statics;
        if (dqs->lpVtbl->GetForCurrentThread) hr = dqs->lpVtbl->GetForCurrentThread( statics, (void **)&dq );
        IInspectable_Release( statics );
    }
    if (dq)
    {
        /* GetForCurrentThread returns one reference for the caller; take a
         * second reference for the per-thread cache. */
        IInspectable_AddRef( dq );
        g_cached_ui_dispatcher_queue = dq;
        *value = dq;
        return S_OK;
    }
    return hr;
}
