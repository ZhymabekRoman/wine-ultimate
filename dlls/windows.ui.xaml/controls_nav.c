/* WinRT Windows.UI.Xaml UWP Visual Tree, PRI/XBF Loader, Layout & Input Host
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
#include <excpt.h>
#include "wine/exception.h"
#include "private.h"
#include "uwp_private.h"
#include "controls_nav_private.h"
WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static const GUID *const uwp_nav_args_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};

struct uwp_nav_args
{
    const void **vtbl;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    IInspectable *item;
};

/* Hidden tail wrapper: the catch-all projected face (uwp_nav_args_QI in
 * uwp_framework_element.c) keeps its historical S_OK-for-anything behavior;
 * only the refcount/destroy move to the winrt_object control block. */
struct uwp_nav_args_wrap
{
    struct uwp_nav_args args;
    struct winrt_obj core;
};
static struct winrt_obj *nav_args_core( struct uwp_nav_args *a )
{
    return &CONTAINING_RECORD( a, struct uwp_nav_args_wrap, args )->core;
}
static void WINAPI uwp_nav_args_destroy( struct winrt_obj *obj )
{
    struct uwp_nav_args_wrap *w = CONTAINING_RECORD( obj, struct uwp_nav_args_wrap, core );
    if (w->args.item) IInspectable_Release( w->args.item );
    free( w );
}
static const struct winrt_type uwp_nav_args_type =
{
    "Windows.UI.Xaml.Controls.NavigationViewItemInvokedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_nav_args_destroy,
    NULL, 0,
    NULL, 0,
};

ULONG WINAPI uwp_nav_args_AddRef( void *iface )
{
    struct uwp_nav_args *a = (struct uwp_nav_args *)iface;
    return winrt_obj_addref( nav_args_core( a ) );
}
static ULONG WINAPI uwp_nav_args_Release( void *iface )
{
    struct uwp_nav_args *a = (struct uwp_nav_args *)iface;
    return winrt_obj_release( nav_args_core( a ) );
}
static HRESULT WINAPI uwp_nav_args_get_IsSettingsSelected( void *iface, boolean *val )
{
    if (val) *val = FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_nav_args_get_Item( void *iface, IInspectable **val )
{
    struct uwp_nav_args *a = iface;
    if (val)
    {
        *val = a ? a->item : NULL;
        if (*val) IInspectable_AddRef( *val );
    }
    return S_OK;
}
static HRESULT WINAPI uwp_nav_args_GetRuntimeClassName( void *iface, HSTRING *name )
{
    /* The app's handler casts the args to their typed interface and the RCW
     * rejects on the runtime class name; the generic uwp_sub fallback served
     * "Windows.UI.Xaml.FrameworkElement" here and the clock's HomePage cast
     * threw InvalidCastException (cycle-69). */
    static const WCHAR winui[] = L"Microsoft.UI.Xaml.Controls.NavigationViewItemInvokedEventArgs";
    static const WCHAR uwp[] = L"Windows.UI.Xaml.Controls.NavigationViewItemInvokedEventArgs";
    const WCHAR *cls = xaml_is_winui3() ? winui : uwp;
    return WindowsCreateString( cls, wcslen( cls ), name );
}
static const void *uwp_nav_args_vtbl[16] =
{
    [0] = uwp_nav_args_QI,
    [1] = uwp_nav_args_AddRef,
    [2] = uwp_nav_args_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_nav_args_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_nav_args_get_Item,
    [7] = uwp_nav_args_get_IsSettingsSelected,
    [8] = uwp_nav_args_get_Item,
    [9] = uwp_nav_args_get_Item,
    [10 ... 15] = uwp_generic_noop,
};

static struct uwp_nav_args *uwp_nav_args_create( IInspectable *item )
{
    struct uwp_nav_args_wrap *w = calloc( 1, sizeof(*w) );
    if (!w) return NULL;
    w->args.vtbl = uwp_nav_args_vtbl;
    w->args.ref = 1;
    winrt_obj_init_flat_refs( &w->core, &uwp_nav_args_type, (void *)&w->args.vtbl, 1 );
    w->args.item = item;
    if (item) IInspectable_AddRef( item );
    return &w->args;
}

struct uwp_element *uwp_nav_find_item( struct uwp_element *el, int depth );

void uwp_nav_fire( struct uwp_element *el, struct xaml_event_registry *reg,
                          IInspectable *item )
{
    void **handlers = NULL;
    unsigned int n, i;
    IInspectable *sender = el->outer ? el->outer : &el->IInspectable_iface;
    struct uwp_nav_args *args;

    n = xaml_event_registry_snapshot_alloc( reg, &handlers );
    if (!n) return;
    args = uwp_nav_args_create( item );
    if (!args) { free( handlers ); return; }
    for (i = 0; i < n; i++)
    {
        struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[i];
        TRACE( "Firing NavigationView event on %s (%s) handler=%p item=%p\n",
               debugstr_w( el->class_name ), debugstr_w( el->name ), handlers[i], item );
        __TRY
        {
            h->lpVtbl->Invoke( h, sender, (IInspectable *)args );
        }
        __EXCEPT_ALL
        {
            WARN( "NavigationView handler on %s (%s) threw\n",
                  debugstr_w( el->class_name ), debugstr_w( el->name ) );
        }
        __ENDTRY;
    }
    free( handlers );
    uwp_nav_args_Release( args );
}

struct uwp_element *g_open_combobox = NULL;
struct uwp_element *g_open_cdp = NULL;

void uwp_nav_track_open_state( struct uwp_element *nav )
{
    if (!nav) return;
    if (uwp_elem_nav_is_pane_open( nav ) && uwp_is_nav_view( nav ))
        g_open_overlay_nav = nav;
    else if (g_open_overlay_nav == nav)
        g_open_overlay_nav = NULL;
}

void uwp_nav_set_pane_open( struct uwp_element *nav, BOOL open )
{
    void *is_open_dp = NULL;
    struct uwp_nav_ext *ne;
    int i;
    if (!nav) return;
    ne = uwp_elem_ensure_nav( nav );
    if (!ne) return;
    if (ne->nav_is_pane_open == open) return;
    ne->nav_is_pane_open = open;
    uwp_nav_track_open_state( nav );
    if (!open) ne->nav_scroll_y = 0;
    TRACE( "uwp_nav_set_pane_open(%s) -> %d\n", debugstr_w(nav->name), (int)open );

    /* Sync IsPaneOpen DP if registered on this NavigationView so WinUI stays aligned */
    AcquireSRWLockShared( &nav->dp_lock );
    for (i = 0; i < nav->dp_cnt; i++)
    {
        if (xaml_dp_get_id( nav->dp_store[i].dp ) == UWP_DPID_IsPaneOpen)
        {
            is_open_dp = nav->dp_store[i].dp;
            IUnknown_AddRef( (IUnknown *)is_open_dp );
            break;
        }
    }
    ReleaseSRWLockShared( &nav->dp_lock );
    if (is_open_dp)
    {
        IInspectable *boxed = box_bool_value( open ? TRUE : FALSE );
        if (boxed)
        {
            uwp_do_SetValue( &nav->IDependencyObject_iface, is_open_dp, boxed );
            IInspectable_Release( boxed );
        }
        IUnknown_Release( (IUnknown *)is_open_dp );
    }
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
}

HRESULT WINAPI uwp_nav_get_IsPaneOpen( void *iface, boolean *open )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (open) *open = (boolean)uwp_elem_nav_is_pane_open( impl );
    return S_OK;
}
HRESULT WINAPI uwp_nav_put_IsPaneOpen( void *iface, boolean open )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) uwp_nav_set_pane_open( impl, open != 0 );
    return S_OK;
}
HRESULT WINAPI uwp_nav_get_FooterMenuItems( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !out) return E_INVALIDARG;
    if (!impl->children_coll) uwp_vec_create( impl, &impl->children_coll );
    *out = impl->children_coll;
    if (*out) IInspectable_AddRef( *out );
    return S_OK;
}

const void *uwp_navview_vtbl[112] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_generic_noop,
    [11 ... 12] = uwp_generic_noop,
    [19 ... 30] = uwp_generic_noop,
    [35] = uwp_generic_noop,
    [38 ... 39] = uwp_generic_noop,
    [41 ... 42] = uwp_generic_noop,
    [45 ... 50] = uwp_generic_noop,
    [52 ... 55] = uwp_generic_noop,
    [58 ... 61] = uwp_generic_noop,

    [7] = uwp_fe_get_Resources,
    [8] = uwp_fe_put_Resources,
    [9] = uwp_fe_get_Tag,
    [10] = uwp_fe_put_Tag,
    [13] = uwp_fe_get_ActualWidth,
    [14] = uwp_fe_get_ActualHeight,
    [15] = uwp_fe_get_Width,
    [16] = uwp_fe_put_Width,
    [17] = uwp_fe_get_Height,
    [18] = uwp_fe_put_Height,
    [31] = uwp_fe_get_Margin,
    [32] = uwp_fe_put_Margin,
    [33] = uwp_fe_get_Name,
    [34] = uwp_fe_put_Name,
    [36] = uwp_fe_get_DataContext,
    [37] = uwp_fe_put_DataContext,
    [40] = uwp_fe_get_Parent,
    [43] = uwp_fe_add_Loaded,
    [44] = uwp_fe_remove_Loaded,
    [51] = uwp_fe_FindName,
    /* INavigationView ABI (winmd 2.8 metadata order, base = 3 + 53 IFE):
     * own[0]=IsPaneOpen(56), own[6]=FooterMenuItems(62),
     * own[46]=SelectionChanged(102), own[48]=ItemInvoked(104). */
    [56] = uwp_nav_get_IsPaneOpen,
    [57] = uwp_nav_put_IsPaneOpen,
    [62] = uwp_nav_get_FooterMenuItems,
    [63 ... 101] = uwp_generic_noop,
    [102] = uwp_ui_add_SelectionChanged,
    [103] = uwp_ui_remove_SelectionChanged,
    [104] = uwp_ui_add_ItemInvoked,
    [105] = uwp_ui_remove_ItemInvoked,
    [106 ... 111] = uwp_generic_noop,
};

const void *uwp_fe2_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_fe2_get_RequestedTheme,      /* get_RequestedTheme */
    [7] = uwp_fe2_put_RequestedTheme,      /* put_RequestedTheme */
    [8] = uwp_fe3_add_DataContextChanged,  /* add_DataContextChanged */
    [9] = uwp_fe3_remove_DataContextChanged, /* remove_DataContextChanged */
    [10 ... 15] = uwp_generic_noop,
};

const void *uwp_fe3_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_fe3_add_Loading,
    [7] = uwp_fe3_remove_Loading,
    [8 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_ctrl_get_HorizontalContentAlignment( void *iface, int *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->has_h_content_align) ? impl->h_content_align : 1; /* Center */
    return S_OK;
}
static HRESULT WINAPI uwp_ctrl_put_HorizontalContentAlignment( void *iface, int val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) { impl->h_content_align = val; impl->has_h_content_align = TRUE; uwp_invalidate_window(); }
    return S_OK;
}
static HRESULT WINAPI uwp_ctrl_get_VerticalContentAlignment( void *iface, int *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->has_v_content_align) ? impl->v_content_align : 1; /* Center */
    return S_OK;
}
static HRESULT WINAPI uwp_ctrl_put_VerticalContentAlignment( void *iface, int val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) { impl->v_content_align = val; impl->has_v_content_align = TRUE; uwp_invalidate_window(); }
    return S_OK;
}

const void *uwp_ctrl_vtbl[64] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_ctrl_get_FontSize,     /* get_FontSize */
    [7] = uwp_ctrl_put_FontSize,     /* put_FontSize */
    [8] = uwp_ctrl_get_FontFamily,   /* get_FontFamily */
    [9] = uwp_ctrl_put_FontFamily,   /* put_FontFamily */
    [10 ... 21] = uwp_generic_noop,
    [22] = uwp_ctrl_get_IsEnabled,
    [23] = uwp_ctrl_put_IsEnabled,
    [24 ... 31] = uwp_generic_noop,
    [32] = uwp_ctrl_get_HorizontalContentAlignment,
    [33] = uwp_ctrl_put_HorizontalContentAlignment,
    [34] = uwp_ctrl_get_VerticalContentAlignment,
    [35] = uwp_ctrl_put_VerticalContentAlignment,
    [36 ... 43] = uwp_generic_noop,
    [44] = uwp_ctrl_ApplyTemplate,
    [45] = uwp_generic_noop,
    [46] = uwp_ctrl_Focus,
    [47 ... 63] = uwp_generic_noop,
};

const void *uwp_ctrl_prot_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_ctrl_prot_get_DefaultStyleKey,
    [7] = uwp_ctrl_prot_put_DefaultStyleKey,
    [8] = uwp_ctrl_prot_GetTemplateChild,
    [9 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_flyout_get_Items( void *iface, void **out )
{
    if (!out) return E_POINTER;
    if (!uwp_elem_from_any( iface )) { *out = NULL; return E_NOINTERFACE; }
    return uwp_panel_get_Children( iface, out );
}

static HRESULT WINAPI uwp_flyout_get_Text( void *iface, HSTRING *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *txt = uwp_elem_text( impl );
    if (!out) return E_POINTER;
    return WindowsCreateString( txt, wcslen( txt ), out );
}

static HRESULT WINAPI uwp_flyout_put_Text( void *iface, HSTRING val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *raw = val ? WindowsGetStringRawBuffer( val, NULL ) : L"";
    if (impl && raw)
        uwp_elem_set_text( impl, raw );
    return S_OK;
}

static HRESULT WINAPI uwp_flyout_base_ShowAt( void *iface, void *placement_target )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_element *target_el;
    if (!impl) return E_NOINTERFACE;
    target_el = placement_target ? uwp_elem_lookup_no_deref( placement_target ) : NULL;
    if (target_el)
    {
        if (!target_el->flyout)
        {
            target_el->flyout = &impl->IInspectable_iface;
            IInspectable_AddRef( target_el->flyout );
        }
        if (!impl->parent) impl->parent = target_el;
        if (UWP_EV_CNT( impl, flyout_opening_reg ) > 0)
        {
            IInspectable *sender = impl->outer ? impl->outer : &impl->IFlyout_iface;
            uwp_fire_event_registry( &impl->events->flyout_opening_reg, sender, NULL, "Flyout::Opening" );
        }
        impl->is_open = TRUE;
        impl->is_dropdown_open = TRUE;
        g_popup_owner_el = target_el;
        g_layout_dirty = TRUE;
        uwp_invalidate_window();
    }
    return S_OK;
}

static HRESULT WINAPI uwp_flyout_base_Hide( void *iface )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    if (g_popup_owner_el &&
        (g_popup_owner_el == impl ||
         (g_popup_owner_el->flyout && uwp_elem_from_any( g_popup_owner_el->flyout ) == impl)))
        uwp_close_flyout_popup( TRUE );
    impl->is_open = FALSE;
    impl->is_dropdown_open = FALSE;
    return S_OK;
}

static HRESULT WINAPI uwp_flyout_base_add_Opened( void *iface, void *handler, EventRegistrationToken *tok )
{
    if (tok) tok->value = 1;
    return S_OK;
}

static HRESULT WINAPI uwp_tabview_put_SelectedItem( void *iface, void *item );

static HRESULT WINAPI uwp_tabview_get_SelectedIndex( void *iface, INT32 *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    IInspectable *items[64];
    int n, i, idx = 0;
    if (!out) return E_POINTER;
    if (impl && uwp_elem_selected_item( impl ))
    {
        IInspectable *sel = uwp_elem_selected_item( impl );
        n = uwp_tabview_get_items( impl, items, ARRAY_SIZE(items) );
        for (i = 0; i < n; i++)
        {
            if (items[i] == sel) idx = i;
            IInspectable_Release( items[i] );
        }
    }
    *out = idx;
    return S_OK;
}

static HRESULT WINAPI uwp_tabview_put_SelectedIndex( void *iface, INT32 idx )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    IInspectable *items[64];
    int n, i;
    if (!impl) return S_OK;
    n = uwp_tabview_get_items( impl, items, ARRAY_SIZE(items) );
    if (idx >= 0 && idx < n)
        uwp_tabview_select_item( impl, items[idx] );
    for (i = 0; i < n; i++)
        IInspectable_Release( items[i] );
    return S_OK;
}

static HRESULT WINAPI uwp_tabview_get_AddTabButtonCommand( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    if (!out) return E_POINTER;
    *out = (impl && impl->nav) ? impl->nav->tab_add_cmd : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

static HRESULT WINAPI uwp_tabview_put_AddTabButtonCommand( void *iface, void *cmd )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
    if (!nav) return S_OK;
    if (nav->tab_add_cmd) IInspectable_Release( nav->tab_add_cmd );
    nav->tab_add_cmd = (IInspectable *)cmd;
    if (nav->tab_add_cmd) IInspectable_AddRef( nav->tab_add_cmd );
    TRACE( "ITabView::put_AddTabButtonCommand -> %p\n", cmd );
    return S_OK;
}

static HRESULT WINAPI uwp_tabview_get_AddTabButtonCommandParameter( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    if (!out) return E_POINTER;
    *out = (impl && impl->nav) ? impl->nav->tab_add_cmd_param : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

static HRESULT WINAPI uwp_tabview_put_AddTabButtonCommandParameter( void *iface, void *param )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
    if (!nav) return S_OK;
    if (nav->tab_add_cmd_param) IInspectable_Release( nav->tab_add_cmd_param );
    nav->tab_add_cmd_param = (IInspectable *)param;
    if (nav->tab_add_cmd_param) IInspectable_AddRef( nav->tab_add_cmd_param );
    return S_OK;
}

static HRESULT WINAPI uwp_tabview_add_TabCloseRequested( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    struct uwp_event_bag *ev;
    HRESULT hr;
    if (tok) tok->value = 0;
    if (!impl || !handler) return S_OK;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    hr = xaml_event_registry_add( &ev->tab_close_reg, handler, tok );
    TRACE( "ITabView::add_TabCloseRequested -> %p (cnt=%u)\n", handler, ev->tab_close_reg.count );
    return hr;
}

static HRESULT WINAPI uwp_tabview_remove_TabCloseRequested( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->tab_close_reg, tok );
}

static HRESULT WINAPI uwp_tabview_add_AddTabButtonClick( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    struct uwp_event_bag *ev;
    HRESULT hr;
    if (tok) tok->value = 0;
    if (!impl || !handler) return S_OK;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    hr = xaml_event_registry_add( &ev->tab_add_reg, handler, tok );
    TRACE( "ITabView::add_AddTabButtonClick -> %p (cnt=%u)\n", handler, ev->tab_add_reg.count );
    return hr;
}

static HRESULT WINAPI uwp_tabview_remove_AddTabButtonClick( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->tab_add_reg, tok );
}

/* WinUI 2.x ITabView on an app-derived control (App : TabView) lives on the
 * app-side peer; forward collection traffic there so the face and the peer
 * share one TabItems / TabItemsSource vector. */
static const GUID IID_ITabView_uwp2 =
    { 0x800716d7, 0x0e0b, 0x5e56, { 0xad, 0x6b, 0x9c, 0x0b, 0x17, 0xb1, 0x6d, 0xfb } };

struct abi_tab_view2_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *This, REFIID iid, void **out );
    ULONG (WINAPI *AddRef)( void *This );
    ULONG (WINAPI *Release)( void *This );
    void *pad3_5[3];
    HRESULT (WINAPI *get_ItemsSource)( void *This, void **out );                /* slot 6  */
    HRESULT (WINAPI *put_ItemsSource)( void *This, void *src );                 /* slot 7  */
    HRESULT (WINAPI *get_Items)( void *This, void **out );                      /* slot 8  */
    void *pad9_49[41];
    HRESULT (WINAPI *get_TabItemsSource)( void *This, void **out );             /* slot 50 */
    HRESULT (WINAPI *put_TabItemsSource)( void *This, void *src );              /* slot 51 */
};

static const struct abi_tab_view2_vtbl *uwp_tabview2_peer( struct uwp_element *el, void **peer )
{
    void *p = NULL;
    *peer = NULL;
    if (!el || !el->outer) return NULL;
    if (FAILED(IInspectable_QueryInterface( el->outer, &IID_ITabView_uwp2, &p )) || !p) return NULL;
    return (const struct abi_tab_view2_vtbl *)((IInspectable *)p)->lpVtbl;
}

static HRESULT WINAPI uwp_tabview_get_TabItemsSource( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    if (!out) return E_POINTER;
    *out = (impl && impl->nav) ? impl->nav->tab_items_source : NULL;
    if (*out)
    {
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (impl && impl->outer)
    {
        void *peer = NULL;
        const struct abi_tab_view2_vtbl *vtbl = uwp_tabview2_peer( impl, &peer );
        if (vtbl && vtbl->get_TabItemsSource)
        {
            void *src = NULL;
            HRESULT hr = vtbl->get_TabItemsSource( peer, &src );
            if (SUCCEEDED(hr) && src)
            {
                struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
                *out = src;
                if (nav && !nav->tab_items_source)
                {
                    nav->tab_items_source = (IInspectable *)src;
                    uwp_tabview_sync_containers( impl );
                    uwp_invalidate_window();
                }
                IUnknown_Release( (IUnknown *)peer );
                return S_OK;
            }
        }
        if (peer) IUnknown_Release( (IUnknown *)peer );
    }
    return S_OK;
}

static HRESULT WINAPI uwp_tabview_put_TabItemsSource( void *iface, void *src )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
    if (!nav) return S_OK;
    if (nav->tab_items_source) IInspectable_Release( nav->tab_items_source );
    nav->tab_items_source = (IInspectable *)src;
    if (nav->tab_items_source) IInspectable_AddRef( nav->tab_items_source );
    if (impl->outer && src)
    {
        void *peer = NULL;
        const struct abi_tab_view2_vtbl *vtbl = uwp_tabview2_peer( impl, &peer );
        if (vtbl && vtbl->put_TabItemsSource)
        {
            __TRY
            {
                vtbl->put_TabItemsSource( peer, src );
            }
            __EXCEPT_ALL {}
            __ENDTRY;
        }
        if (peer) IUnknown_Release( (IUnknown *)peer );
    }
    uwp_tabview_sync_containers( impl );
    TRACE( "ITabView::put_TabItemsSource -> %p\n", src );
    uwp_invalidate_window();
    return S_OK;
}

static const GUID IID_ITabViewTabCloseRequestedEventArgs =
    { 0xba8ef6c1, 0x2084, 0x5c36, { 0x89, 0x2d, 0x3b, 0x05, 0x2e, 0x26, 0xeb, 0x38 } };

struct uwp_tab_close_args
{
    IInspectable IInspectable_iface;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    IInspectable *item;
    IInspectable *tab;
    struct winrt_obj core;
};

static void WINAPI uwp_tab_close_args_destroy( struct winrt_obj *obj )
{
    struct uwp_tab_close_args *a = CONTAINING_RECORD( obj, struct uwp_tab_close_args, core );
    if (a->item) IInspectable_Release( a->item );
    if (a->tab) IInspectable_Release( a->tab );
    free( a );
}
static const struct winrt_flat_face_entry uwp_tab_close_args_faces[] =
{
    { &IID_ITabViewTabCloseRequestedEventArgs, offsetof( struct uwp_tab_close_args, IInspectable_iface ) },
};
static const struct winrt_type uwp_tab_close_args_type =
{
    "Microsoft.UI.Xaml.Controls.TabViewTabCloseRequestedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_tab_close_args_destroy,
    uwp_nav_args_reject_iids, ARRAY_SIZE( uwp_nav_args_reject_iids ),
    uwp_tab_close_args_faces, ARRAY_SIZE( uwp_tab_close_args_faces ),
};
static HRESULT WINAPI uwp_tab_close_args_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_tab_close_args *a = CONTAINING_RECORD( iface, struct uwp_tab_close_args, IInspectable_iface );
    return winrt_obj_qi( &a->core, iface, iid, out );
}
static ULONG WINAPI uwp_tab_close_args_AddRef( void *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct uwp_tab_close_args, IInspectable_iface )->core );
}
static ULONG WINAPI uwp_tab_close_args_Release( void *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct uwp_tab_close_args, IInspectable_iface )->core );
}
static HRESULT WINAPI uwp_tab_close_args_get_Item( void *iface, void **out )
{
    struct uwp_tab_close_args *a = iface;
    if (!out) return E_POINTER;
    *out = a->item;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static HRESULT WINAPI uwp_tab_close_args_get_Tab( void *iface, void **out )
{
    struct uwp_tab_close_args *a = iface;
    if (!out) return E_POINTER;
    *out = a->tab ? a->tab : a->item;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static const void *uwp_tab_close_args_vtbl[12] =
{
    [0] = uwp_tab_close_args_QI,
    [1] = uwp_tab_close_args_AddRef,
    [2] = uwp_tab_close_args_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_tab_close_args_get_Item,
    [7] = uwp_tab_close_args_get_Tab,
    [8 ... 11] = uwp_generic_noop,
};
static void uwp_tab_close_args_init( struct uwp_tab_close_args *args )
{
    args->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_tab_close_args_vtbl;
    winrt_obj_init_flat_refs( &args->core, &uwp_tab_close_args_type, &args->IInspectable_iface, 1 );
}

static HRESULT WINAPI uwp_tabview2_get_Items( void *iface, void **out );

int uwp_tabview_get_items( struct uwp_element *tv, IInspectable **out_items, int max_items )
{
    int count = 0;

    if (!tv || !out_items || max_items <= 0) return 0;

    if (tv->nav && tv->nav->tab_items_source)
        count = (int)uwp_winrt_vec_snapshot( tv->nav->tab_items_source, out_items, (unsigned int)max_items );

    /* TabItems collection: the native control's IObservableVector<TabViewItem>,
     * handed to us through the TabItems dependency property at control
     * construction. The app appends containers to this same vector. */
    if (count == 0 && tv->nav && tv->nav->tab_items)
        count = (int)uwp_winrt_vec_snapshot( tv->nav->tab_items, out_items, (unsigned int)max_items );

    /* Nothing cached yet: ask the app-side ITabView peer for its TabItems
     * vector (slot 8 serves it and adopts it into nav->tab_items, so the
     * VectorChanged hook keeps our mirror in sync from then on). */
    if (count == 0 && tv->outer)
    {
        void *vec = NULL;
        if (SUCCEEDED(uwp_tabview2_get_Items( &tv->IFlyout_iface, &vec )) && vec)
        {
            count = (int)uwp_winrt_vec_snapshot( (IInspectable *)vec, out_items, (unsigned int)max_items );
            IInspectable_Release( (IInspectable *)vec );
        }
    }

    if (count == 0 && tv->children_coll)
        count = (int)uwp_winrt_vec_snapshot( tv->children_coll, out_items, (unsigned int)max_items );

    if (count == 0 && tv->items_source)
        count = (int)uwp_winrt_vec_snapshot( tv->items_source, out_items, (unsigned int)max_items );

    if (count == 0 && tv->nav && tv->nav->selected_item)
    {
        out_items[0] = tv->nav->selected_item;
        IInspectable_AddRef( out_items[0] );
        count = 1;
    }

    TRACE( "tabitems: count=%d src=%p tabitems=%p children=%p items_source=%p\n",
           count, (void *)tv->nav ? (void *)tv->nav->tab_items_source : NULL,
           tv->nav ? (void *)tv->nav->tab_items : NULL,
           (void *)tv->children_coll, (void *)tv->items_source );
    return count;
}

static void tab_header_extract_text( IInspectable *hdr, WCHAR *buf, int buf_len )
{
    struct uwp_element *hel;
    if (!hdr || !buf || buf_len <= 0 || buf[0]) return;
    if (uwp_unbox_string( hdr, buf, buf_len ) && buf[0]) return;
    hel = uwp_elem_from_any( hdr );
    if (hel) uwp_paint_first_subtree_text( hel, buf, (size_t)buf_len, 0 );
}

/* Windows Terminal drives tab titles by setting TabViewItem.Header (either as
 * a boxed string or a UIElement subtree such as TabHeaderControl).  Read it
 * from our element's stored header (populated by SetValue/put_Header) or via
 * the item's IContentControl::Header (slot 8) and extract text or first subtree
 * text so the strip shows the real profile / terminal title. */
static void tab_item_read_header( IInspectable *item, WCHAR *buf, int buf_len )
{
    static const GUID IID_IContentControl_WinUI_tab =
        { 0x07e81761, 0x11b2, 0x52ae, { 0x8f, 0x8b, 0x4d, 0x53, 0xd2, 0xb5, 0x90, 0x0a } };
    struct uwp_element *el = uwp_elem_from_any( item );
    void *cc = NULL;

    if (el && el->header)
    {
        tab_header_extract_text( el->header, buf, buf_len );
        if (buf[0]) return;
    }

    if (FAILED( IInspectable_QueryInterface( item, &IID_IContentControl_WinUI_tab, &cc ) ) || !cc)
    {
        cc = NULL;
        if (FAILED( IInspectable_QueryInterface( item, &IID_IContentControl_UWP, &cc ) ) || !cc) return;
    }
    __TRY
    {
        HRESULT (STDMETHODCALLTYPE *get_Header)( void *, void ** ) =
            (void *)((void ***)cc)[0][8];
        void *box = NULL;
        if (SUCCEEDED( get_Header( cc, &box ) ) && box)
        {
            tab_header_extract_text( (IInspectable *)box, buf, buf_len );
            IInspectable_Release( (IInspectable *)box );
        }
    }
    __EXCEPT_ALL
    {
        TRACE( "tabtitle: header read threw %#lx\n", (unsigned long)GetExceptionCode() );
    }
    __ENDTRY;
    IUnknown_Release( (IUnknown *)cc );
}

void uwp_tabview_get_item_title( IInspectable *item, WCHAR *buf, int buf_len )
{
    if (!buf || buf_len <= 0) return;
    buf[0] = 0;
    if (item)
    {
        void *vm = NULL;
        HSTRING rcn = NULL;
        if (SUCCEEDED(IInspectable_GetRuntimeClassName( item, &rcn )) && rcn)
        {
            TRACE( "tabtitle: item=%p cls=%s\n", item, debugstr_w( WindowsGetStringRawBuffer( rcn, NULL ) ));
            WindowsDeleteString( rcn );
        }
        else TRACE( "tabtitle: item=%p cls=(none)\n", item );
        if (SUCCEEDED(IInspectable_QueryInterface( item, &IID_ITabItemViewModel, &vm )) && vm)
        {
            const struct abi_tab_item_vm *tvm = (const struct abi_tab_item_vm *)vm;
            HSTRING hname = NULL;
            if (tvm->lpVtbl->get_Name && SUCCEEDED(tvm->lpVtbl->get_Name( vm, &hname )) && hname)
            {
                const WCHAR *s = WindowsGetStringRawBuffer( hname, NULL );
                if (s && s[0]) lstrcpynW( buf, s, buf_len );
                WindowsDeleteString( hname );
            }
            IUnknown_Release( (IUnknown *)vm );
        }
        if (!buf[0])
            tab_item_read_header( item, buf, buf_len );
        if (!buf[0])
        {
            struct uwp_element *el = uwp_elem_from_any( item );
            if (uwp_has_text( el ))
                lstrcpynW( buf, uwp_elem_text( el ), buf_len );
        }
    }
    if (!buf[0])
        lstrcpynW( buf, L"Untitled", buf_len );
}

void uwp_tabview_compute_rects( const RECT *trc, int count, int idx, RECT *pill_rc, RECT *close_rc, RECT *add_rc )
{
    int avail_w = max( 80, (int)(trc->right - trc->left) - 44 );
    int n = max( 1, count );
    int tw = min( 220, max( 72, avail_w / n ) );
    int x0 = trc->left + 4 + idx * tw;
    int cy;
    if (pill_rc) SetRect( pill_rc, x0, trc->top + 4, min( trc->right - 36, x0 + tw ), trc->bottom );
    if (close_rc && pill_rc)
    {
        cy = (pill_rc->top + pill_rc->bottom) / 2;
        SetRect( close_rc, pill_rc->right - 26, cy - 11, pill_rc->right - 4, cy + 11 );
    }
    if (add_rc)
    {
        int ax = trc->left + 4 + n * tw + 6;
        int scy = (trc->top + trc->bottom) / 2;
        SetRect( add_rc, ax, max( trc->top + 3, scy - 13 ), min( trc->right - 2, ax + 30 ), min( trc->bottom - 2, scy + 13 ) );
    }
}

static struct uwp_element *uwp_find_named_child( struct uwp_element *owner, const WCHAR *name )
{
    UINT32 want_id;
    int i;
    if (!owner || !name) return NULL;
    want_id = uwp_name_lookup_id( name );
    for (i = 0; i < owner->named_cnt; i++)
    {
        if (owner->named_elems[i] && uwp_elem_name_matches( owner->named_elems[i], name, want_id ))
            return owner->named_elems[i];
    }
    return NULL;
}

void uwp_tabview_sync_containers( struct uwp_element *tv )
{
    struct uwp_element *tlv;
    IInspectable *items[64];
    int count, i;
    BOOL match = FALSE;

    if (!tv) return;
    tlv = uwp_find_named_child( tv, L"TabListView" );
    if (!tlv) return;

    if (tv->nav)
    {
        /* ItemsSource (view-model list) wins when set; otherwise mirror the
         * TabItems vector so the template's TabListView lays out the same
         * containers the app appends. */
        IInspectable *want = tv->nav->tab_items_source ? tv->nav->tab_items_source : tv->nav->tab_items;
        if (tlv->items_source != want)
        {
            if (tlv->items_source) IInspectable_Release( tlv->items_source );
            tlv->items_source = want;
            if (tlv->items_source) IInspectable_AddRef( tlv->items_source );
        }
    }
    if (tv->item_template && tlv->item_template != tv->item_template)
    {
        if (tlv->item_template) IInspectable_Release( tlv->item_template );
        tlv->item_template = tv->item_template;
        IInspectable_AddRef( tlv->item_template );
    }
    if (!tlv->items_source) return;

    count = (int)uwp_winrt_vec_snapshot( tlv->items_source, items, ARRAY_SIZE(items) );
    if (tlv->children_coll)
    {
        struct uwp_vec_view *cv = CONTAINING_RECORD( tlv->children_coll, struct uwp_vec_view, IInspectable_iface );
        if ((int)cv->count == count)
        {
            match = TRUE;
            for (i = 0; i < count; i++)
            {
                struct uwp_element *cel = uwp_elem_from_any( cv->items[i] );
                if (!cel || (cel->data_context != items[i] && &cel->IInspectable_iface != items[i] &&
                             (!cel->outer || cel->outer != items[i])))
                {
                    match = FALSE;
                    break;
                }
            }
        }
    }
    if (!match)
    {
        uwp_items_ctrl_materialize_source( tlv, tlv->items_source );
    }
    /* Re-materialize + repaint when the app appends/removes an item. */
    uwp_items_ctrl_hook_source( tlv, tlv->items_source );
    if (tlv->children_coll && count > 0)
    {
        /* Bound the container list: every items-source refresh appends a fresh
         * generation of DeferredElement mirrors; keep the newest ones. */
        struct uwp_vec_view *cv = CONTAINING_RECORD( tlv->children_coll, struct uwp_vec_view, IInspectable_iface );
        while ((int)cv->count > count)
            uwp_vec_RemoveAt( tlv->children_coll, 0 );
    }
    if (tlv->children_coll)
    {
        struct uwp_vec_view *cv = CONTAINING_RECORD( tlv->children_coll, struct uwp_vec_view, IInspectable_iface );
        for (i = 0; (unsigned int)i < cv->count; i++)
        {
            struct uwp_element *cel = uwp_elem_from_any( cv->items[i] );
            if (cel)
            {
                cel->parent = tlv;
                uwp_apply_template_force( cel );
                if (tlv->loaded_fired && !cel->loaded_fired)
                    uwp_fire_loaded_tree( cel );
            }
        }
    }
    for (i = 0; i < count; i++)
        IInspectable_Release( items[i] );
}

void uwp_tabview_set_items( struct uwp_element *tv, IInspectable *items )
{
    struct uwp_nav_ext *nav;

    if (!tv) return;
    nav = uwp_elem_ensure_nav( tv );
    if (!nav) return;
    if (uwp_replace_iface( &nav->tab_items, items ))
    {
        TRACE( "uwp_tabview_set_items on %s -> %p\n", debugstr_w( tv->class_name ), items );
        if (items) uwp_items_ctrl_hook_source( tv, items );
        uwp_tabview_sync_containers( tv );
        uwp_invalidate_window();
    }
}

void uwp_tabview_fire_add_tab( struct uwp_element *tv )
{
    struct uwp_element *add_btn;
    if (!tv) return;
    add_btn = uwp_find_named_child( tv, L"AddButton" );
    TRACE( "uwp_tabview_fire_add_tab: cnt=%u cmd=%p add_btn=%p(clicks=%u)\n",
           UWP_EV_CNT( tv, tab_add_reg ), tv->nav ? tv->nav->tab_add_cmd : NULL,
           add_btn, add_btn ? UWP_EV_CNT( add_btn, click_reg ) : 0 );
    if (add_btn && (UWP_EV_CNT( add_btn, click_reg ) > 0 || add_btn->command))
    {
        uwp_invoke_button( add_btn );
        return;
    }
    if (UWP_EV_CNT( tv, tab_add_reg ) > 0)
    {
        IInspectable *sender = tv->outer ? tv->outer : &tv->IInspectable_iface;
        uwp_fire_event_registry( &tv->events->tab_add_reg, sender, NULL, "TabView::AddTabButtonClick" );
    }
    if (tv->nav && tv->nav->tab_add_cmd)
    {
        __TRY
        {
            void *cmd_iface = NULL;
            if ((SUCCEEDED(IInspectable_QueryInterface( tv->nav->tab_add_cmd, &IID_ICommand_UWP, &cmd_iface )) ||
                 SUCCEEDED(IInspectable_QueryInterface( tv->nav->tab_add_cmd, &IID_ICommand_UWP2, &cmd_iface ))) && cmd_iface)
            {
                struct command_iface *cmd = (struct command_iface *)cmd_iface;
                if (cmd->lpVtbl->Execute) cmd->lpVtbl->Execute( cmd, tv->nav->tab_add_cmd_param );
                IUnknown_Release( (IUnknown *)cmd_iface );
            }
        }
        __EXCEPT_ALL
        {
            TRACE( "uwp_tabview_fire_add_tab: ICommand::Execute faulted\n" );
        }
        __ENDTRY;
    }
    uwp_invalidate_window();
}

void uwp_tabview_fire_close_tab( struct uwp_element *tv, IInspectable *item )
{
    struct uwp_tab_close_args *args;
    struct uwp_element *item_el, *tlv;
    if (!tv || !item) return;
    item_el = uwp_elem_from_any( item );
    if (item_el)
    {
        struct uwp_element *close_btn;
        uwp_apply_template_force( item_el );
        close_btn = uwp_find_named_child( item_el, L"CloseButton" );
        if (close_btn && (UWP_EV_CNT( close_btn, click_reg ) > 0 || close_btn->command))
        {
            uwp_invoke_button( close_btn );
            return;
        }
    }
    uwp_tabview_sync_containers( tv );
    tlv = uwp_find_named_child( tv, L"TabListView" );
    if (tlv && tlv->children_coll)
    {
        struct uwp_vec_view *cv = CONTAINING_RECORD( tlv->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < cv->count; k++)
        {
            struct uwp_element *cel = uwp_elem_from_any( cv->items[k] );
            if (cel && (cel->data_context == item || &cel->IInspectable_iface == item ||
                        (cel->outer && cel->outer == item)))
            {
                struct uwp_element *close_btn;
                uwp_apply_template_force( cel );
                close_btn = uwp_find_named_child( cel, L"CloseButton" );
                TRACE( "uwp_tabview_fire_close_tab: container=%p close_btn=%p clicks=%u\n",
                       cel, close_btn, close_btn ? UWP_EV_CNT( close_btn, click_reg ) : 0 );
                if (close_btn && (UWP_EV_CNT( close_btn, click_reg ) > 0 || close_btn->command))
                {
                    uwp_invoke_button( close_btn );
                    return;
                }
                item_el = cel;
                break;
            }
        }
    }
    TRACE( "uwp_tabview_fire_close_tab: cnt=%u item=%p\n", UWP_EV_CNT( tv, tab_close_reg ), item );
    if (UWP_EV_CNT( tv, tab_close_reg ) > 0)
    {
        args = calloc( 1, sizeof(*args) );
        if (!args) return;
        uwp_tab_close_args_init( args );
        args->item = item;
        IInspectable_AddRef( item );
        if (item_el)
        {
            args->tab = item_el->outer ? item_el->outer : &item_el->IInspectable_iface;
            IInspectable_AddRef( args->tab );
        }
        uwp_fire_event_registry( &tv->events->tab_close_reg,
                                 tv->outer ? tv->outer : &tv->IInspectable_iface,
                                 &args->IInspectable_iface, "TabView::TabCloseRequested" );
        IInspectable_Release( &args->IInspectable_iface );
    }
    uwp_invalidate_window();
}

void uwp_tabview_select_item( struct uwp_element *tv, IInspectable *item )
{
    struct uwp_element *tlv;
    if (!tv || !item) return;
    uwp_tabview_put_SelectedItem( &tv->IFlyout_iface, item );
    tlv = uwp_find_named_child( tv, L"TabListView" );
    if (tlv)
        uwp_selector_set_selection( tlv, -1, item, FALSE, TRUE );
}

static const GUID IID_ISelectionChangedEventArgs_local =
    { 0xc972d2dc, 0xb609, 0x4758, { 0x85, 0x1e, 0xa7, 0x99, 0xc2, 0x1d, 0xe9, 0x7d } };

static void WINAPI uwp_sel_args_destroy( struct winrt_obj *obj )
{
    struct uwp_sel_changed_args *a = CONTAINING_RECORD( obj, struct uwp_sel_changed_args, core );
    if (a->removed_items) IInspectable_Release( a->removed_items );
    if (a->added_items) IInspectable_Release( a->added_items );
    free( a );
}
static const struct winrt_flat_face_entry uwp_sel_args_faces[] =
{
    { &IID_IRoutedEventArgs_QI_UWP, offsetof( struct uwp_sel_changed_args, IInspectable_iface ) },
    { &IID_ISelectionChangedEventArgs_local, offsetof( struct uwp_sel_changed_args, IInspectable_iface ) },
};
static const struct winrt_type uwp_sel_args_type =
{
    "Windows.UI.Xaml.Controls.SelectionChangedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_sel_args_destroy,
    uwp_nav_args_reject_iids, ARRAY_SIZE( uwp_nav_args_reject_iids ),
    uwp_sel_args_faces, ARRAY_SIZE( uwp_sel_args_faces ),
};
static HRESULT WINAPI uwp_sel_args_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_sel_changed_args *a = CONTAINING_RECORD( iface, struct uwp_sel_changed_args, IInspectable_iface );
    return winrt_obj_qi( &a->core, iface, iid, out );
}
static ULONG WINAPI uwp_sel_args_AddRef( void *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct uwp_sel_changed_args, IInspectable_iface )->core );
}
ULONG WINAPI uwp_sel_args_Release( void *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct uwp_sel_changed_args, IInspectable_iface )->core );
}
static HRESULT WINAPI uwp_sel_args_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR winui[] = L"Microsoft.UI.Xaml.Controls.SelectionChangedEventArgs";
    static const WCHAR uwp[] = L"Windows.UI.Xaml.Controls.SelectionChangedEventArgs";
    const WCHAR *cls = xaml_is_winui3() ? winui : uwp;
    return WindowsCreateString( cls, wcslen( cls ), name );
}
static HRESULT WINAPI uwp_sel_args_get_RemovedItems( void *iface, void **out )
{
    struct uwp_sel_changed_args *a = iface;
    if (!out) return E_POINTER;
    if (a && a->removed_items)
    {
        *out = a->removed_items;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (SUCCEEDED(uwp_vec_create( NULL, (IInspectable **)out )) && *out)
        CONTAINING_RECORD( (IInspectable *)*out, struct uwp_vec_view, IInspectable_iface )->runtime_class =
            L"Windows.Foundation.Collections.IVector`1<Object>";
    return S_OK;
}
static HRESULT WINAPI uwp_sel_args_get_AddedItems( void *iface, void **out )
{
    struct uwp_sel_changed_args *a = iface;
    if (!out) return E_POINTER;
    if (a && a->added_items)
    {
        *out = a->added_items;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (SUCCEEDED(uwp_vec_create( NULL, (IInspectable **)out )) && *out)
        CONTAINING_RECORD( (IInspectable *)*out, struct uwp_vec_view, IInspectable_iface )->runtime_class =
            L"Windows.Foundation.Collections.IVector`1<Object>";
    return S_OK;
}
static const void *uwp_sel_args_vtbl[16] =
{
    [0] = uwp_sel_args_QI,
    [1] = uwp_sel_args_AddRef,
    [2] = uwp_sel_args_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sel_args_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_sel_args_get_RemovedItems,
    [7] = uwp_sel_args_get_AddedItems,
    [8 ... 15] = uwp_generic_noop,
};
static void uwp_sel_args_init( struct uwp_sel_changed_args *args )
{
    args->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_sel_args_vtbl;
    winrt_obj_init_flat_refs( &args->core, &uwp_sel_args_type, &args->IInspectable_iface, 1 );
}

struct uwp_sel_changed_args *uwp_sel_args_create( IInspectable *old_item, IInspectable *new_item )
{
    struct uwp_sel_changed_args *a = calloc( 1, sizeof(*a) );
    if (!a) return NULL;
    uwp_sel_args_init( a );
    uwp_vec_create( NULL, &a->removed_items );
    uwp_vec_create( NULL, &a->added_items );
    if (a->removed_items)
        CONTAINING_RECORD( a->removed_items, struct uwp_vec_view, IInspectable_iface )->runtime_class =
            L"Windows.Foundation.Collections.IVector`1<Object>";
    if (a->added_items)
        CONTAINING_RECORD( a->added_items, struct uwp_vec_view, IInspectable_iface )->runtime_class =
            L"Windows.Foundation.Collections.IVector`1<Object>";
    if (old_item && a->removed_items) uwp_vec_Append( a->removed_items, old_item );
    if (new_item && a->added_items) uwp_vec_Append( a->added_items, new_item );
    return a;
}

static HRESULT WINAPI uwp_tabview_get_SelectedItem( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    if (!out) return E_POINTER;
    *out = uwp_elem_selected_item( impl );
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

static HRESULT WINAPI uwp_tabview_put_SelectedItem( void *iface, void *item )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
    if (!nav) return S_OK;
    if (nav->selected_item) IInspectable_Release( nav->selected_item );
    nav->selected_item = (IInspectable *)item;
    if (nav->selected_item) IInspectable_AddRef( nav->selected_item );
    TRACE( "ITabView::put_SelectedItem on %s (%s) -> %p (handler=%p)\n",
           debugstr_w(impl->class_name), debugstr_w(impl->name), item, nav->sel_changed_handler );
    if (nav->sel_changed_handler)
    {
        struct uwp_sel_changed_args *args = uwp_sel_args_create( NULL, nav->selected_item );
        IInspectable *sender = impl->outer ? impl->outer : &impl->IInspectable_iface;
        struct xaml_event_handler *h = (struct xaml_event_handler *)nav->sel_changed_handler;
        if (args)
        {
            __TRY { h->lpVtbl->Invoke( h, sender, &args->IInspectable_iface ); }
            __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
            __ENDTRY;
            uwp_sel_args_Release( &args->IInspectable_iface );
        }
    }
    uwp_invalidate_window();
    return S_OK;
}

static HRESULT WINAPI uwp_tabview_add_SelectionChanged( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    struct uwp_nav_ext *nav;
    if (tok) tok->value = 1;
    if (!impl || !handler) return S_OK;
    nav = uwp_elem_ensure_nav( impl );
    if (!nav) return E_OUTOFMEMORY;
    if (nav->sel_changed_handler) IInspectable_Release( nav->sel_changed_handler );
    nav->sel_changed_handler = (IInspectable *)handler;
    IInspectable_AddRef( nav->sel_changed_handler );
    TRACE( "ITabView::add_SelectionChanged on %s (%s) -> %p\n",
           debugstr_w(impl->class_name), debugstr_w(impl->name), handler );
    return S_OK;
}

static HRESULT WINAPI uwp_tabview_remove_SelectionChanged( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    if (impl && impl->nav && impl->nav->sel_changed_handler)
    {
        IInspectable_Release( impl->nav->sel_changed_handler );
        impl->nav->sel_changed_handler = NULL;
    }
    return S_OK;
}

HRESULT WINAPI uwp_flyout_add_Closed( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (tok) tok->value = 0;
    if (!impl || !handler) return S_OK;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->flyout_closed_reg, handler, tok );
}

HRESULT WINAPI uwp_flyout_remove_Closed( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->flyout_closed_reg, tok );
}

static HRESULT WINAPI uwp_flyout_add_Opening( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (tok) tok->value = 0;
    if (!impl || !handler) return S_OK;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->flyout_opening_reg, handler, tok );
}

static HRESULT WINAPI uwp_flyout_remove_Opening( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->flyout_opening_reg, tok );
}

static HRESULT WINAPI uwp_flyout5_get_ShowMode( void *iface, INT32 *val )
{
    if (val) *val = 0;
    return S_OK;
}

static HRESULT WINAPI uwp_flyout5_put_ShowMode( void *iface, INT32 val )
{
    return S_OK;
}

static HRESULT WINAPI uwp_flyout5_get_InputDevicePrefersPrimaryCommands( void *iface, boolean *val )
{
    if (val) *val = FALSE;
    return S_OK;
}

static HRESULT WINAPI uwp_flyout5_get_ShouldConstrainToRootBounds( void *iface, boolean *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = impl ? impl->flyout_constrain_to_root : TRUE;
    return S_OK;
}

static HRESULT WINAPI uwp_flyout5_put_ShouldConstrainToRootBounds( void *iface, boolean val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) impl->flyout_constrain_to_root = !!val;
    return S_OK;
}

static HRESULT WINAPI uwp_flyout5_get_AreOpenCloseAnimationsEnabled( void *iface, boolean *val )
{
    if (val) *val = TRUE;
    return S_OK;
}

static HRESULT WINAPI uwp_flyout5_put_AreOpenCloseAnimationsEnabled( void *iface, boolean val )
{
    return S_OK;
}

static HRESULT WINAPI uwp_flyout5_get_IsOpen( void *iface, boolean *val )
{
    if (val) *val = FALSE;
    return S_OK;
}

const void *uwp_flyout5_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_flyout5_get_ShowMode,
    [7] = uwp_flyout5_put_ShowMode,
    [8] = uwp_flyout5_get_InputDevicePrefersPrimaryCommands,
    [9] = uwp_flyout5_get_ShouldConstrainToRootBounds,
    [10] = uwp_flyout5_put_ShouldConstrainToRootBounds,
    [11] = uwp_flyout5_get_AreOpenCloseAnimationsEnabled,
    [12] = uwp_flyout5_put_AreOpenCloseAnimationsEnabled,
    [13] = uwp_flyout5_get_IsOpen,
    [14 ... 15] = uwp_generic_noop,
};

const void *uwp_menu_flyout_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_flyout_get_Items,
    [7] = uwp_mf2_ShowAt,
    [8 ... 15] = uwp_generic_noop,
};

const void *uwp_menubar_item_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_flyout_get_Text,
    [7] = uwp_flyout_put_Text,
    [8] = uwp_flyout_get_Items,
    [9 ... 15] = uwp_generic_noop,
};

const void *uwp_flyout_vtbl[128] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_flyout_base_ShowAt,
    [7] = uwp_flyout_base_Hide,
    [8] = uwp_flyout_base_add_Opened,
    [9] = uwp_generic_noop,
    [10] = uwp_flyout_add_Closed,
    [11] = uwp_flyout_remove_Closed,
    [12] = uwp_flyout_add_Opening,
    [13] = uwp_flyout_remove_Opening,
    [14 ... 127] = uwp_generic_noop,
};

const void *uwp_tabview_vtbl[128] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_flyout_base_ShowAt,
    [7] = uwp_flyout_base_Hide,
    [8] = uwp_flyout_base_add_Opened,
    [9] = uwp_generic_noop,
    [10] = uwp_flyout_add_Closed,
    [11] = uwp_flyout_remove_Closed,
    [12] = uwp_flyout_add_Opening,
    [13] = uwp_flyout_remove_Opening,
    [14 ... 19] = uwp_generic_noop,
    [20] = uwp_tabview_get_AddTabButtonCommand,
    [21] = uwp_tabview_put_AddTabButtonCommand,
    [22] = uwp_tabview_get_AddTabButtonCommandParameter,
    [23] = uwp_tabview_put_AddTabButtonCommandParameter,
    [24] = uwp_tabview_add_TabCloseRequested,
    [25] = uwp_tabview_remove_TabCloseRequested,
    [26 ... 27] = uwp_generic_noop,
    [28] = uwp_tabview_add_AddTabButtonClick,
    [29] = uwp_tabview_remove_AddTabButtonClick,
    [30 ... 31] = uwp_generic_noop,
    [32] = uwp_tabview_get_TabItemsSource,
    [33] = uwp_tabview_put_TabItemsSource,
    [34] = uwp_flyout_get_Items,
    [35 ... 44] = uwp_generic_noop,
    [45] = uwp_tabview_get_SelectedIndex,
    [46] = uwp_tabview_put_SelectedIndex,
    [47] = uwp_tabview_get_SelectedItem,
    [48] = uwp_tabview_put_SelectedItem,
    [49 ... 50] = uwp_generic_noop,
    [51] = uwp_tabview_add_SelectionChanged,
    [52] = uwp_tabview_remove_SelectionChanged,
    [53 ... 127] = uwp_generic_noop,
};


/* ---- Windows.UI.Xaml 2.x (XAML Islands) ITabView ABI -------------------
 * WinUI 2.x's Microsoft.UI.Xaml.Controls.ITabView derives from the UWP
 * Windows.UI.Xaml.Controls.IItemsControl face (ItemsSource 6/7, Items 8,
 * ItemTemplate 9/10, ItemTemplateSelector 11/12, DisplayMemberPath 15/16),
 * followed by TabView's own members in Microsoft.UI.Xaml.winmd order:
 * TabWidthMode 24/25, CloseButtonOverlayMode 26/27, TabStripHeader 28/29,
 * TabStripHeaderTemplate 30/31, TabStripFooter 32/33, TabStripFooterTemplate
 * 34/35, IsAddTabButtonVisible 36/37, AddTabButtonStyle 38/39,
 * AddTabButtonCommandParameter 40/41, AddTabButtonCommand 42/43,
 * TabCloseRequested 44/45, AddTabButtonClick 46/47, SelectedContent 48/49,
 * TabItemsSource 50/51, SelectedContentTemplate 52/53,
 * SelectedContentTemplateSelector 54/55, LoadTabItemsForScrollingOffset
 * 56/57, CanDragTabs 58/59, CanReorderTabs 60/61, AllowDropTabs 62/63,
 * SelectedIndex 64/65, SelectedItem 66/67, SelectionMode 68/69,
 * SelectionChanged 70/71.
 */
static HRESULT WINAPI tabview_probe( void *iface, void *arg )
{
    int i;
    (void)arg;
    for (i = 0; i < 128; i++)
        if (uwp_tabview_vtbl_uwp2[i] == (const void *)tabview_probe) { TRACE( "ITabView(uwp2)::slot%d\n", i ); break; }
    return S_OK;
}

static HRESULT WINAPI uwp_tabview2_get_CloseButtonOverlayMode( void *iface, INT32 *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    if (!out) return E_POINTER;
    *out = (impl && impl->nav) ? impl->nav->tab_close_overlay_mode : 0;
    return S_OK;
}

static HRESULT WINAPI uwp_tabview2_put_CloseButtonOverlayMode( void *iface, INT32 mode )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
    if (!nav) return S_OK;
    nav->tab_close_overlay_mode = mode;
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}

static HRESULT WINAPI uwp_tabview2_get_IsAddTabButtonVisible( void *iface, boolean *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    if (!out) return E_POINTER;
    *out = (impl && impl->nav) ? impl->nav->tab_add_visible : TRUE;
    return S_OK;
}

static HRESULT WINAPI uwp_tabview2_put_IsAddTabButtonVisible( void *iface, boolean v )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
    if (!nav) return S_OK;
    nav->tab_add_visible = v;
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}

static HRESULT WINAPI uwp_tabview2_get_SelectedContent( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (impl->nav && impl->nav->tab_selected_content)
    {
        *out = impl->nav->tab_selected_content;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    /* Fall back to the selected container's content (TabViewItem.Content). */
    {
        IInspectable *sel = impl->nav ? impl->nav->selected_item : NULL;
        struct uwp_element *sel_el = sel ? uwp_elem_from_any( sel ) : NULL;
        if (sel_el && sel_el->content)
        {
            *out = sel_el->content;
            IInspectable_AddRef( (IInspectable *)*out );
        }
    }
    return S_OK;
}

static HRESULT WINAPI uwp_tabview2_put_SelectedContent( void *iface, void *content )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
    if (!nav) return S_OK;
    if (nav->tab_selected_content) IInspectable_Release( nav->tab_selected_content );
    nav->tab_selected_content = (IInspectable *)content;
    if (nav->tab_selected_content) IInspectable_AddRef( nav->tab_selected_content );
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}

/* WinUI 2.x ITabView::Items is the TabItems collection (IObservableVector of
 * TabViewItem), not the ItemsControl children; serve the vector the control
 * publishes through the TabItems dependency property. */
static HRESULT WINAPI uwp_tabview2_get_Items( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFlyout_iface );
    if (!out) return E_POINTER;
    if (impl && impl->nav && impl->nav->tab_items)
    {
        *out = impl->nav->tab_items;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (impl && impl->outer)
    {
        /* App-side peer owns the TabItems vector: adopt it so app inserts and
         * our mirror paints hit the same collection. */
        void *peer = NULL;
        const struct abi_tab_view2_vtbl *vtbl = uwp_tabview2_peer( impl, &peer );
        if (vtbl && vtbl->get_Items)
        {
            void *vec = NULL;
            HRESULT hr = vtbl->get_Items( peer, &vec );
            if (SUCCEEDED(hr) && vec)
            {
                struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
                *out = vec;
                if (nav && !nav->tab_items)
                {
                    nav->tab_items = (IInspectable *)vec;
                    uwp_items_ctrl_hook_source( impl, vec );
                }
                IUnknown_Release( (IUnknown *)peer );
                return S_OK;
            }
        }
        if (peer) IUnknown_Release( (IUnknown *)peer );
    }
    return uwp_flyout_get_Items( iface, out );
}

const void *uwp_tabview_vtbl_uwp2[128] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_items_ctrl_get_ItemsSource,
    [7] = uwp_items_ctrl_put_ItemsSource,
    [8] = uwp_tabview2_get_Items,
    [9 ... 23] = tabview_probe,         /* IItemsControl base: ItemTemplate/Selector, DisplayMemberPath, ... */
    [24 ... 25] = tabview_probe,        /* TabWidthMode */
    [26] = uwp_tabview2_get_CloseButtonOverlayMode,
    [27] = uwp_tabview2_put_CloseButtonOverlayMode,
    [28 ... 35] = tabview_probe,        /* TabStripHeader/Footer templates */
    [36] = uwp_tabview2_get_IsAddTabButtonVisible,
    [37] = uwp_tabview2_put_IsAddTabButtonVisible,
    [38 ... 39] = tabview_probe,        /* AddTabButtonStyle */
    [40] = uwp_tabview_get_AddTabButtonCommandParameter,
    [41] = uwp_tabview_put_AddTabButtonCommandParameter,
    [42] = uwp_tabview_get_AddTabButtonCommand,
    [43] = uwp_tabview_put_AddTabButtonCommand,
    [44] = uwp_tabview_add_TabCloseRequested,
    [45] = uwp_tabview_remove_TabCloseRequested,
    [46] = uwp_tabview_add_AddTabButtonClick,
    [47] = uwp_tabview_remove_AddTabButtonClick,
    [48] = uwp_tabview2_get_SelectedContent,
    [49] = uwp_tabview2_put_SelectedContent,
    [50] = uwp_tabview_get_TabItemsSource,
    [51] = uwp_tabview_put_TabItemsSource,
    [52 ... 57] = tabview_probe,        /* SCTemplate, SCTemplateSelector, LoadTabItems */
    [58 ... 63] = tabview_probe,        /* CanDrag/CanReorder/AllowDrop */
    [64] = uwp_tabview_get_SelectedIndex,
    [65] = uwp_tabview_put_SelectedIndex,
    [66] = uwp_tabview_get_SelectedItem,
    [67] = uwp_tabview_put_SelectedItem,
    [68 ... 71] = tabview_probe,        /* SelectionMode, SelectionChanged */
    [72 ... 127] = tabview_probe,
};

/* Test hook (Phase B2a): allocate one of the migrated dialog/nav argument
 * objects and return its canonical slot-0 face with refs 1.  kind 0 =
 * TabViewTabCloseRequestedEventArgs (owned1=item, owned2=tab), 1 =
 * SelectionChangedEventArgs via uwp_sel_args_create(owned1=old, owned2=new). */
void * WINAPI uwp_test_nav_args( long kind, void *owned1, void *owned2 )
{
    switch (kind)
    {
    case 0:
    {
        struct uwp_tab_close_args *a = calloc( 1, sizeof(*a) );
        if (!a) return NULL;
        uwp_tab_close_args_init( a );
        a->item = (IInspectable *)owned1;
        if (a->item) IInspectable_AddRef( a->item );
        a->tab = (IInspectable *)owned2;
        if (a->tab) IInspectable_AddRef( a->tab );
        return &a->IInspectable_iface;
    }
    case 1:
    {
        struct uwp_sel_changed_args *a = uwp_sel_args_create( (IInspectable *)owned1,
                                                              (IInspectable *)owned2 );
        return a ? &a->IInspectable_iface : NULL;
    }
    case 2:
    {
        struct uwp_nav_args *a = uwp_nav_args_create( (IInspectable *)owned1 );
        return a ? (void *)a : NULL;
    }
    default:
        return NULL;
    }
}
