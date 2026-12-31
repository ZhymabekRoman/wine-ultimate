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
#include "xbf_known_types.h"
#include "weakreference.h"
#define WIDL_using_Windows_ApplicationModel
#define WIDL_using_Windows_Management_Deployment
#include "windows.management.deployment.h"
#define WIDL_using_Windows_UI_Composition
#include "windows.ui.composition.h"
#include "uwp_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);



/* Control-specific WinRT interfaces: Button/TextBox/Selector/TabView/ScrollViewer/ListView/Navigation/ContentDialog/Flyout. */

static HRESULT WINAPI uwp_cc_get_Content( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (impl && impl->content)
    {
        if (iface == &impl->IContentControl_iface)
        {
            struct uwp_element *ch = uwp_elem_from_any( impl->content );
            if (ch && ch->outer)
            {
                *out = ch->outer;
                IInspectable_AddRef( (IInspectable *)*out );
                if (g_in_tap_diag) WARN( "TAP uwp_cc_get_Content(%s) -> outer %p\n", debugstr_w(uwp_elem_text( impl )), *out );
                return S_OK;
            }
        }
        *out = impl->content;
        IInspectable_AddRef( (IInspectable *)*out );
    }
    else if (uwp_has_text( impl ))
    {
        *out = box_string_value( uwp_elem_text( impl ) );
        if (g_in_tap_diag) WARN( "TAP uwp_cc_get_Content(%s) -> boxed %p\n", debugstr_w(uwp_elem_text( impl )), *out );
    }
    else if (impl && impl->data_context && uwp_is_nav_item( impl ))
    {
        static const WCHAR *const nav_key_props[] = { L"Name", L"Id", L"Key", L"Tag" };
        WCHAR kbuf[128] = {0};
        if (uwp_vm_query_string_prop( impl->data_context, nav_key_props, ARRAY_SIZE(nav_key_props), kbuf, ARRAY_SIZE(kbuf) ) && kbuf[0])
            *out = box_string_value( kbuf );
        else
        {
            *out = impl->data_context;
            IInspectable_AddRef( (IInspectable *)*out );
        }
    }
    return S_OK;
}

HRESULT WINAPI uwp_cc_put_Content( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    WCHAR str_buf[256] = {0};
    struct uwp_element *child_el;

    if (!impl) return S_OK;
    if (val && uwp_is_tooltip( uwp_elem_from_any( val ) ) && !uwp_is_tooltip( impl ))
        return S_OK;
    if (val) IInspectable_AddRef( (IInspectable *)val );
    if (impl->content)
    {
        struct uwp_element *old_ch = uwp_elem_from_any( impl->content );
        if (old_ch && old_ch->parent == impl) old_ch->parent = NULL;
        IInspectable_Release( impl->content );
    }
    impl->content = (IInspectable *)val;
    impl->probe_flags = 0;
    if (!uwp_is_text_input( impl )) uwp_elem_set_placeholder( impl, NULL );

    if (!val)
    {
        impl->content_kind = UWP_CONTENT_NONE;
    }
    else if (uwp_unbox_string( val, str_buf, ARRAY_SIZE(str_buf) ))
    {
        if (uwp_is_tooltip( impl ))
            return S_OK;
        if (uwp_is_nav_settings_item( impl ))
        {
            uwp_elem_clear_text( impl );
            if (impl->name_flags & UWP_NF_SETTINGS_ITEM)
                impl->visibility = 1;
            return S_OK;
        }
        impl->content_kind = UWP_CONTENT_TEXT;
        if (str_buf[0])
        {
            uwp_elem_set_text( impl, str_buf );
            TRACE( "uwp_cc_put_Content string on %s (%s) -> %s\n",
                   debugstr_w(impl->class_name), debugstr_w(impl->name), debugstr_w(str_buf) );
        }
    }
    else if ((child_el = uwp_elem_from_any( val )) != NULL)
    {
        impl->content_kind = UWP_CONTENT_ELEMENT;
        impl->in_visual_tree = TRUE;
        child_el->parent = impl;
        child_el->in_visual_tree = TRUE;
        if (child_el->outer && !child_el->delegating && !child_el->outer_pinned)
        {
            child_el->outer_pinned = TRUE;
            IInspectable_AddRef( child_el->outer );
        }
        g_layout_dirty = TRUE;
        TRACE( "uwp_cc_put_Content element on %s (%s) -> %s (%s)\n",
               debugstr_w(impl->class_name), debugstr_w(impl->name),
               debugstr_w(child_el->class_name), debugstr_w(child_el->name) );
        if (!child_el->data_context)
        {
            struct uwp_element *dp_anc;
            for (dp_anc = impl; dp_anc; dp_anc = dp_anc->parent)
                if (dp_anc->data_context) { uwp_propagate_data_context( child_el, dp_anc->data_context ); break; }
        }
        if (impl->has_bounds && impl->bounds.right > impl->bounds.left && impl->bounds.bottom > impl->bounds.top)
            uwp_arrange_element( child_el, impl->bounds );
        {
            BOOL tree_loaded = FALSE;
            struct uwp_element *p;
            for (p = impl; p; p = p->parent)
                if (p->loaded_fired) { tree_loaded = TRUE; break; }
            if (tree_loaded)
                uwp_fire_loaded_tree( child_el );
        }
    }
    else
    {
        static const WCHAR *const cc_props[] =
            { L"DisplayName", L"Label", L"Title", L"Text", L"Content", L"Header", L"Name" };
        if (uwp_vm_query_string_prop_depth( (IInspectable *)val, cc_props, ARRAY_SIZE(cc_props),
                                            str_buf, ARRAY_SIZE(str_buf), 2 ) && str_buf[0])
        {
            impl->content_kind = UWP_CONTENT_TEXT;
            uwp_elem_set_text( impl, str_buf );
            TRACE( "uwp_cc_put_Content vm-string on %s (%s) -> %s\n",
                   debugstr_w(impl->class_name), debugstr_w(impl->name), debugstr_w(str_buf) );
        }
        else if (val)
        {
            HSTRING hcls = NULL;
            IInspectable_GetRuntimeClassName( (IInspectable *)val, &hcls );
            TRACE( "uwp_cc_put_Content unhandled val=%p cls=%s on %s (%s)\n",
                   val, hcls ? debugstr_w(WindowsGetStringRawBuffer( hcls, NULL )) : "(null)",
                   debugstr_w(impl->class_name), debugstr_w(impl->name) );
            if (hcls) WindowsDeleteString( hcls );
        }
    }
    if (impl->template_root)
    {
        if (impl->data_context && !impl->template_root->data_context)
            uwp_propagate_data_context( impl->template_root, impl->data_context );
        uwp_sync_template_presenter( impl, L"Content", (IInspectable *)val );
    }
    uwp_vsm_invalidate_eval_chain( impl );
    if (impl->island_hwnd)
    {
        if (IsWindowVisible( impl->island_hwnd ))
            InvalidateRect( impl->island_hwnd, NULL, FALSE );
        else
            PostMessageW( impl->island_hwnd, WM_APP + 10, 0, 0 );
    }
    uwp_invalidate_window();
    return S_OK;
}

/* --- IContentControl.Header --- */
/* Windows Terminal sets TabViewItem.Header (IContentControl slots 8/9) to the
 * tab title box (first "Untitled", then the profile / terminal title through
 * Enroll + TitleChanged).  Our tab-strip painter resolves item text through
 * uwp_tabview_get_item_title(), which reads the element text, so mirror a
 * boxed-string header into the element text and invalidate. */
static HRESULT WINAPI uwp_cc_get_Header( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (impl && impl->header)
    {
        *out = impl->header;
        IInspectable_AddRef( (IInspectable *)*out );
    }
    return S_OK;
}

static HRESULT WINAPI uwp_cc_put_Header( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    WCHAR str_buf[256] = {0};

    if (!impl) return S_OK;
    if (val) IInspectable_AddRef( (IInspectable *)val );
    if (impl->header) IInspectable_Release( impl->header );
    impl->header = (IInspectable *)val;

    if (val)
    {
        struct uwp_element *ch = uwp_elem_from_any( val );
        if (ch && ch != impl)
        {
            ch->parent = impl;
            if (impl->in_visual_tree) ch->in_visual_tree = impl->in_visual_tree;
            if (impl->data_context && !ch->data_context)
                uwp_propagate_data_context( ch, impl->data_context );
            if (impl->loaded_fired && !ch->loaded_fired)
                uwp_fire_loaded_tree( ch );
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
            if (impl->island_hwnd && IsWindowVisible( impl->island_hwnd ))
                InvalidateRect( impl->island_hwnd, NULL, FALSE );
        }
        else if (uwp_unbox_string( val, str_buf, ARRAY_SIZE(str_buf) ) && str_buf[0])
        {
            uwp_elem_set_text( impl, str_buf );
            TRACE( "uwp_cc_put_Header on %s (%s) -> %s\n",
                   debugstr_w(impl->class_name), debugstr_w(impl->name), debugstr_w(str_buf) );
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
            if (impl->island_hwnd && IsWindowVisible( impl->island_hwnd ))
                InvalidateRect( impl->island_hwnd, NULL, FALSE );
        }
    }
    return S_OK;
}

/* --- IButtonBase & IToggleButton --- */
HRESULT WINAPI uwp_btn_get_Command( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->command : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
HRESULT WINAPI uwp_btn_put_Command( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    if (impl->command) IInspectable_Release( impl->command );
    impl->command = (IInspectable *)val;
    if (impl->command) IInspectable_AddRef( impl->command );
    uwp_sync_command_can_execute( impl );
    return S_OK;
}
HRESULT WINAPI uwp_btn_get_CommandParameter( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->command_param : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
HRESULT WINAPI uwp_btn_put_CommandParameter( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    if (impl->command_param) IInspectable_Release( impl->command_param );
    impl->command_param = (IInspectable *)val;
    if (impl->command_param) IInspectable_AddRef( impl->command_param );
    uwp_sync_command_can_execute( impl );
    return S_OK;
}
HRESULT WINAPI uwp_btn_add_Click( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (tok) tok->value = 0;
    if (!impl || !handler) return S_OK;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->click_reg, handler, tok );
}
HRESULT WINAPI uwp_btn_remove_Click( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->click_reg, tok );
}

void uwp_toggle_button_set_checked( struct uwp_element *btn, int checked, BOOL fire_events )
{
    int prev, i;
    IInspectable *boxed = NULL;

    if (!btn) return;
    prev = btn->is_checked;
    btn->is_checked = checked ? 1 : 0;
    btn->is_selected = (BYTE)btn->is_checked;

    if (fire_events)
    {
        boxed = box_bool_value( btn->is_checked == 1 ? TRUE : FALSE );
        /* 1. Update any TwoWay binding on IsChecked / IsSelected */
        for (i = 0; i < btn->dc_bound_dp_cnt; i++)
        {
            const WCHAR *dpn = xaml_dp_get_name( btn->dc_bound_dps[i].dp );
            int dp_id = xaml_dp_get_id( btn->dc_bound_dps[i].dp );
            struct uwp_element *bel = btn->dc_bound_dps[i].binding;
            if (dp_id == UWP_DPID_IsChecked || dp_id == UWP_DPID_IsSelected)
            {
                IInspectable *src = (bel && bel->data_context) ? bel->data_context : btn->data_context;
                HSTRING h_path = NULL;
                const WCHAR *path_str = NULL;
                if (!src)
                {
                    struct uwp_element *anc;
                    for (anc = btn->parent; anc; anc = anc->parent)
                        if (anc->data_context) { src = anc->data_context; break; }
                }
                if (bel && bel->tag)
                {
                    void *pp = NULL;
                    if (SUCCEEDED(IInspectable_QueryInterface( bel->tag, &IID_IPropertyPath_UWP, &pp )) && pp)
                    {
                        const struct abi_property_path *app = (const struct abi_property_path *)pp;
                        if (app->lpVtbl->get_Path && SUCCEEDED(app->lpVtbl->get_Path( pp, &h_path )) && h_path)
                            path_str = WindowsGetStringRawBuffer( h_path, NULL );
                        IUnknown_Release( (IUnknown *)pp );
                    }
                }
                if ((!path_str || !path_str[0]) && uwp_has_text( bel ))
                    path_str = uwp_elem_text( bel );
                if (src && path_str && path_str[0] && boxed)
                {
                    IInspectable *conv_back = (bel && bel->style_anim && bel->style_anim->converter)
                        ? uwp_invoke_value_converter( bel, boxed, dpn, TRUE ) : NULL;
                    uwp_update_binding_source( src, path_str, conv_back ? conv_back : boxed );
                    if (conv_back) IInspectable_Release( conv_back );
                }
                if (h_path) WindowsDeleteString( h_path );
            }
        }
        /* 2. Fire any DependencyPropertyChangedCallbacks registered for IsChecked / IsSelected */
        {
            struct xaml_event_handler *cbs[16];
            void *cb_dps[16];
            int cb_cnt = 0;
            AcquireSRWLockShared( &btn->dp_lock );
            for (i = 0; i < btn->dp_cb_cnt && cb_cnt < (int)ARRAY_SIZE(cbs); i++)
            {
                int dp_id = xaml_dp_get_id( btn->dp_cbs[i].dp );
                if (btn->dp_cbs[i].callback &&
                    (dp_id == UWP_DPID_IsChecked || dp_id == UWP_DPID_IsSelected))
                {
                    cbs[cb_cnt] = (struct xaml_event_handler *)btn->dp_cbs[i].callback;
                    cb_dps[cb_cnt] = btn->dp_cbs[i].dp;
                    IUnknown_AddRef( (IUnknown *)cbs[cb_cnt] );
                    cb_cnt++;
                }
            }
            ReleaseSRWLockShared( &btn->dp_lock );
            for (i = 0; i < cb_cnt; i++)
            {
                void *sender = btn->outer ? (void *)btn->outer : (void *)&btn->IDependencyObject_iface;
                __TRY { cbs[i]->lpVtbl->Invoke( cbs[i], sender, cb_dps[i] ); }
                __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
                __ENDTRY;
                IUnknown_Release( (IUnknown *)cbs[i] );
            }
        }
        /* 3. Fire Checked / Unchecked routed events if state changed */
        if (prev != btn->is_checked && btn->events)
        {
            struct xaml_event_registry *reg = (btn->is_checked == 1) ? &btn->events->tbtn_checked_reg : &btn->events->tbtn_unchecked_reg;
            void **handlers = NULL;
            unsigned int count = xaml_event_registry_snapshot_alloc( reg, &handlers ), k;
            IInspectable *sender = btn->outer ? btn->outer : &btn->IInspectable_iface;
            for (k = 0; k < count; k++)
            {
                struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[k];
                IInspectable *args = (IInspectable *)g_routed_args_for( btn );
                __TRY { h->lpVtbl->Invoke( h, sender, args ); }
                __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
                __ENDTRY;
                if (args) IInspectable_Release( args );
                IUnknown_Release( (IUnknown *)handlers[k] );
            }
            free( handlers );
        }
        if (boxed) IInspectable_Release( boxed );
    }
    uwp_vsm_sync_control_state( btn );
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
}

static HRESULT WINAPI uwp_tbtn_get_IsChecked( void *iface, void **out )
{
    static const GUID IID_IReference_Boolean =
        { 0x3c00fd60, 0x2950, 0x5939, { 0xa2, 0x1a, 0x2d, 0x12, 0xc5, 0xa0, 0x1b, 0x8a } };
    struct uwp_element *impl = uwp_elem_from_any( iface );
    IInspectable *boxed;
    if (!out) return E_POINTER;
    *out = NULL;
    boxed = box_bool_value( (impl && impl->is_checked == 1) ? TRUE : FALSE );
    if (boxed)
    {
        if (FAILED(IInspectable_QueryInterface( boxed, &IID_IReference_Boolean, out )) || !*out)
        {
            *out = boxed;
            return S_OK;
        }
        IInspectable_Release( boxed );
    }
    return S_OK;
}
static HRESULT WINAPI uwp_tbtn_put_IsChecked( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl)
    {
        boolean bv = FALSE;
        int new_chk = 0;
        if (!val) new_chk = 0;
        else if (uwp_unbox_bool( (IInspectable *)val, &bv )) new_chk = bv ? 1 : 0;
        else new_chk = 1;
        uwp_toggle_button_set_checked( impl, new_chk, FALSE );
    }
    return S_OK;
}
static HRESULT WINAPI uwp_tbtn_add_Checked( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->tbtn_checked_reg, handler, tok );
}
static HRESULT WINAPI uwp_tbtn_remove_Checked( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->tbtn_checked_reg, tok );
}
static HRESULT WINAPI uwp_tbtn_add_Unchecked( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->tbtn_unchecked_reg, handler, tok );
}
static HRESULT WINAPI uwp_tbtn_remove_Unchecked( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->tbtn_unchecked_reg, tok );
}

/* --- ITextBlock (slot 26=get_Text, slot 27=put_Text) --- */
HRESULT WINAPI uwp_tb_get_Inlines( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl) return S_OK;
    if (!impl->inlines_coll)
    {
        uwp_vec_create( impl, &impl->inlines_coll );
        if (impl->inlines_coll)
        {
            struct uwp_vec_view *v = CONTAINING_RECORD( impl->inlines_coll, struct uwp_vec_view, IInspectable_iface );
            v->runtime_class = uwp_is_rich_text_block( impl )
                ? L"Windows.UI.Xaml.Documents.BlockCollection"
                : L"Windows.UI.Xaml.Documents.InlineCollection";
        }
    }
    *out = impl->inlines_coll;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

HRESULT WINAPI uwp_tb_get_Text( void *iface, HSTRING *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *s = uwp_elem_text( impl );
    return WindowsCreateString( s, wcslen(s), out );
}
HRESULT WINAPI uwp_tb_put_Text( void *iface, HSTRING val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *s = WindowsGetStringRawBuffer( val, NULL );
    if (impl)
    {
        uwp_elem_set_text( impl, s );
        TRACE( "ITextBlock::put_Text on %s (%s) -> %s\n",
               debugstr_w(impl->class_name), debugstr_w(impl->name), debugstr_w(uwp_elem_text( impl )) );
        {
            struct uwp_element *p;
            int hop;
            for (p = impl, hop = 0; p && hop < 4; p = p->parent, hop++)
            {
                p->last_sc_w = 0.0f;
                p->last_sc_h = 0.0f;
            }
        }
        g_layout_dirty = TRUE;
        uwp_invalidate_window();
    }
    return S_OK;
}

/* --- IPanel / IGrid / IRowDefinition / IColumnDefinition --- */

HRESULT WINAPI uwp_panel_get_Children( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl) return S_OK;
    if (!impl->children_coll) uwp_vec_create( impl, &impl->children_coll );
    *out = impl->children_coll;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

HRESULT WINAPI uwp_grid_get_RowDefinitions( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl) return S_OK;
    if (!impl->row_defs_coll) uwp_vec_create( impl, &impl->row_defs_coll );
    *out = impl->row_defs_coll;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

HRESULT WINAPI uwp_grid_get_ColumnDefinitions( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl) return S_OK;
    if (!impl->col_defs_coll) uwp_vec_create( impl, &impl->col_defs_coll );
    *out = impl->col_defs_coll;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}


HRESULT WINAPI uwp_rowcol_get_Length( void *iface, struct uwp_grid_length *gl )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (gl)
    {
        gl->Value = impl ? impl->grid_len_val : 1.0;
        gl->GridUnitType = impl ? impl->grid_len_type : 2;
    }
    return S_OK;
}

HRESULT WINAPI uwp_rowcol_put_Length( void *iface, struct uwp_grid_length *gl )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl && gl)
    {
        impl->grid_len_val = gl->Value;
        impl->grid_len_type = gl->GridUnitType;
    }
    return S_OK;
}

/* --- Sub-interface Vtables --- */
const void *uwp_cc_vtbl[128] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_cc_get_Content,
    [7] = uwp_cc_put_Content,
    [8] = uwp_cc_get_Header,
    [9] = uwp_cc_put_Header,
    [10 ... 127] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_bg_get_Background( void *iface, IInspectable **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->bg_brush : NULL;
    if (*out) IInspectable_AddRef( *out );
    return S_OK;
}
static HRESULT WINAPI uwp_bg_put_Background( void *iface, IInspectable *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    if (impl->bg_brush != val)
    {
        if (impl->bg_brush) IInspectable_Release( impl->bg_brush );
        impl->bg_brush = val;
        if (val) IInspectable_AddRef( val );
    }
    if (val)
    {
        struct uwp_element *b_el = uwp_elem_from_any( val );
        if (b_el)
        {
            const WCHAR *b_src = uwp_elem_image_src( b_el );
            if (uwp_elem_has_brush_argb( b_el ))
                uwp_el_set_bg_argb( impl, apply_opacity_to_argb( uwp_elem_brush_argb( b_el ), uwp_elem_brush_opacity( b_el ) ) );
            if (b_src[0])
            {
                struct uwp_media_ext *m = uwp_elem_ensure_media( impl );
                if (m)
                {
                    lstrcpynW( m->image_src, b_src, ARRAY_SIZE(m->image_src) );
                    m->img_loaded = FALSE;
                    InterlockedExchange( &m->img_loading, 0 );
                }
            }
        }
    }
    else
    {
        impl->has_bg = FALSE;
    }
    uwp_invalidate_window();
    return S_OK;
}
static HRESULT WINAPI uwp_border_put_BorderBrush( void *iface, IInspectable *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    if (val)
    {
        struct uwp_element *b_el = uwp_elem_from_any( val );
        if (b_el && uwp_elem_has_brush_argb( b_el ))
            uwp_el_set_border_argb( impl, apply_opacity_to_argb( uwp_elem_brush_argb( b_el ), uwp_elem_brush_opacity( b_el ) ) );
    }
    else
    {
        impl->has_border = FALSE;
    }
    uwp_invalidate_window();
    return S_OK;
}
static HRESULT WINAPI uwp_border_get_BorderThickness( void *iface, struct uwp_thickness *t )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (t && impl)
    {
        t->Left = impl->border_thick_l; t->Top = impl->border_thick_t;
        t->Right = impl->border_thick_r; t->Bottom = impl->border_thick_b;
    }
    return S_OK;
}
static HRESULT WINAPI uwp_border_put_BorderThickness( void *iface, struct uwp_thickness *t )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl && t)
    {
        impl->border_thick_l = t->Left; impl->border_thick_t = t->Top;
        impl->border_thick_r = t->Right; impl->border_thick_b = t->Bottom;
        uwp_invalidate_window();
    }
    return S_OK;
}

const void *uwp_border_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_generic_noop,
    [7] = uwp_border_put_BorderBrush,
    [8] = uwp_border_get_BorderThickness,
    [9] = uwp_border_put_BorderThickness,
    [10] = uwp_bg_get_Background,
    [11] = uwp_bg_put_Background,
    [12 ... 15] = uwp_generic_noop,
    [16] = uwp_cc_get_Content,
    [17] = uwp_cc_put_Content,
    [18 ... 31] = uwp_generic_noop,
};

const void *uwp_ctrl_bg23_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6 ... 21] = uwp_generic_noop,
    [22] = uwp_bg_get_Background,
    [23] = uwp_bg_put_Background,
    [24 ... 31] = uwp_generic_noop,
};

const void *uwp_bis_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_symbol_icon_get_Symbol( void *iface, UINT32 *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = (impl && uwp_elem_text( impl )[0]) ? (UINT32)uwp_elem_text( impl )[0] : 0;
    return S_OK;
}
static HRESULT WINAPI uwp_symbol_icon_put_Symbol( void *iface, UINT32 sym )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl)
    {
        WCHAR buf[2] = { (WCHAR)sym, 0 };
        uwp_elem_set_text_n( impl, buf, 1 );
        uwp_invalidate_window();
    }
    return S_OK;
}
const void *uwp_symbol_icon_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_symbol_icon_get_Symbol,
    [7] = uwp_symbol_icon_put_Symbol,
    [8 ... 15] = uwp_generic_noop,
};

const void *uwp_btn_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6 ... 9] = uwp_generic_noop,
    [10] = uwp_btn_get_Command,
    [11] = uwp_btn_put_Command,
    [12] = uwp_btn_get_CommandParameter,
    [13] = uwp_btn_put_CommandParameter,
    [14] = uwp_btn_add_Click,
    [15] = uwp_btn_remove_Click,
    [16 ... 31] = uwp_generic_noop,
};

const void *uwp_tbtn_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_tbtn_get_IsChecked,
    [7] = uwp_tbtn_put_IsChecked,
    [8 ... 9] = uwp_generic_noop,
    [10] = uwp_tbtn_add_Checked,
    [11] = uwp_tbtn_remove_Checked,
    [12] = uwp_tbtn_add_Unchecked,
    [13] = uwp_tbtn_remove_Unchecked,
    [14] = uwp_ui_event_add,
    [15 ... 31] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_ts_get_IsOn( void *iface, boolean *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = (impl && impl->is_checked == 1) ? TRUE : FALSE;
    return S_OK;
}

static HRESULT WINAPI uwp_ts_put_IsOn( void *iface, boolean val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    int nv = val ? 1 : 0;
    if (!impl) return S_OK;
    if (impl->is_checked != nv)
    {
        impl->is_checked = nv;
        if (UWP_EV_CNT( impl, click_reg ) > 0)
            uwp_fire_event_registry( &impl->events->click_reg,
                                     impl->outer ? impl->outer : &impl->IInspectable_iface,
                                     NULL, "ToggleSwitch::Toggled" );
        uwp_invalidate_window();
    }
    return S_OK;
}

const void *uwp_toggle_switch_vtbl[24] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_ts_get_IsOn,
    [7] = uwp_ts_put_IsOn,
    [8] = uwp_btn_add_Click,
    [9] = uwp_btn_remove_Click,
    [10 ... 23] = uwp_generic_noop,
};

static SRWLOCK g_open_popups_lock = SRWLOCK_INIT;
static struct uwp_element **g_open_popups = NULL;
static int g_open_popup_cap = 0;
static int g_open_popup_cnt = 0;

static void uwp_open_popups_track( struct uwp_element *impl, BOOL open )
{
    int i;
    AcquireSRWLockExclusive( &g_open_popups_lock );
    if (open)
    {
        for (i = 0; i < g_open_popup_cnt; i++)
            if (g_open_popups[i] == impl) { ReleaseSRWLockExclusive( &g_open_popups_lock ); return; }
        if (xaml_vec_grow( (void **)&g_open_popups, &g_open_popup_cap, g_open_popup_cnt + 1, sizeof(*g_open_popups), 16 ))
        {
            g_open_popups[g_open_popup_cnt] = impl;
            __atomic_store_n( &g_open_popup_cnt, g_open_popup_cnt + 1, __ATOMIC_RELEASE );
        }
    }
    else
    {
        for (i = 0; i < g_open_popup_cnt; i++)
        {
            if (g_open_popups[i] == impl)
            {
                if (i + 1 < g_open_popup_cnt)
                    memmove( &g_open_popups[i], &g_open_popups[i + 1],
                             (size_t)(g_open_popup_cnt - i - 1) * sizeof(g_open_popups[0]) );
                g_open_popups[g_open_popup_cnt - 1] = NULL;
                __atomic_store_n( &g_open_popup_cnt, g_open_popup_cnt - 1, __ATOMIC_RELEASE );
                break;
            }
        }
    }
    ReleaseSRWLockExclusive( &g_open_popups_lock );
}

void uwp_open_popups_remove( struct uwp_element *impl )
{
    if (impl) uwp_open_popups_track( impl, FALSE );
}

void uwp_popup_set_open( struct uwp_element *impl, BOOL open )
{
    BOOL prev;
    if (!impl) return;
    prev = impl->is_dropdown_open;
    impl->is_dropdown_open = (open != 0);
    if (impl->kind == UWP_KIND_POPUP)
        uwp_open_popups_track( impl, impl->is_dropdown_open );
    if (impl->is_dropdown_open && impl->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( impl->content );
        if (ch)
        {
            ch->parent = impl;
            if (!ch->data_context)
            {
                struct uwp_element *anc;
                for (anc = impl; anc; anc = anc->parent)
                    if (anc->data_context) { uwp_propagate_data_context( ch, anc->data_context ); break; }
            }
            uwp_fire_loaded_tree( ch );
        }
    }
    if (prev != impl->is_dropdown_open && impl->events)
    {
        struct xaml_event_registry *reg = impl->is_dropdown_open ? &impl->events->popup_opened_reg : &impl->events->popup_closed_reg;
        void **handlers = NULL;
        unsigned int count = xaml_event_registry_snapshot_alloc( reg, &handlers ), i;
        IInspectable *sender = impl->outer ? impl->outer : &impl->IInspectable_iface;
        for (i = 0; i < count; i++)
        {
            struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[i];
            IInspectable *args = (IInspectable *)g_routed_args();
            __TRY { h->lpVtbl->Invoke( h, sender, args ); }
            __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
            __ENDTRY;
            if (args) IInspectable_Release( args );
            IUnknown_Release( (IUnknown *)handlers[i] );
        }
        free( handlers );
    }
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
}

int uwp_get_open_popups( struct uwp_element **out_list, int max_cnt )
{
    int i, cnt = 0;
    if (__atomic_load_n( &g_open_popup_cnt, __ATOMIC_ACQUIRE ) == 0)
        return 0;
    AcquireSRWLockShared( &g_open_popups_lock );
    for (i = 0; i < g_open_popup_cnt; i++)
    {
        struct uwp_element *el = g_open_popups[i];
        if (el && el->kind == UWP_KIND_POPUP && el->is_dropdown_open && el->content && el->visibility == 0)
        {
            if (out_list && cnt < max_cnt)
                out_list[cnt] = el;
            cnt++;
        }
    }
    ReleaseSRWLockShared( &g_open_popups_lock );
    return out_list ? min( cnt, max_cnt ) : cnt;
}

static HRESULT WINAPI uwp_popup_get_Child( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (impl && impl->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( impl->content );
        *out = (ch && ch->outer) ? (void *)ch->outer : (void *)impl->content;
        IInspectable_AddRef( (IInspectable *)*out );
    }
    return S_OK;
}
static HRESULT WINAPI uwp_popup_put_Child( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_element *ch;
    if (!impl) return S_OK;
    if (impl->content)
    {
        struct uwp_element *old_ch = uwp_elem_from_any( impl->content );
        if (old_ch && old_ch->parent == impl) old_ch->parent = NULL;
        IInspectable_Release( impl->content );
    }
    impl->content = (IInspectable *)val;
    if (impl->content) IInspectable_AddRef( impl->content );
    impl->probe_flags = 0;
    if (!uwp_is_text_input( impl )) uwp_elem_set_placeholder( impl, NULL );
    ch = uwp_elem_from_any( val );
    if (ch)
    {
        ch->parent = impl;
        impl->content_kind = UWP_CONTENT_ELEMENT;
        if (impl->is_dropdown_open)
            uwp_fire_loaded_tree( ch );
    }
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}
static HRESULT WINAPI uwp_popup_get_IsOpen( void *iface, boolean *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = (impl && impl->is_dropdown_open) ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_popup_put_IsOpen( void *iface, boolean val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) uwp_popup_set_open( impl, val != 0 );
    return S_OK;
}
static HRESULT WINAPI uwp_popup_get_HorizontalOffset( void *iface, double *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = impl ? impl->popup_h_offset : 0.0;
    return S_OK;
}
static HRESULT WINAPI uwp_popup_put_HorizontalOffset( void *iface, double val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) { impl->popup_h_offset = val; g_layout_dirty = TRUE; uwp_invalidate_window(); }
    return S_OK;
}
static HRESULT WINAPI uwp_popup_get_VerticalOffset( void *iface, double *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = impl ? impl->popup_v_offset : 0.0;
    return S_OK;
}
static HRESULT WINAPI uwp_popup_put_VerticalOffset( void *iface, double val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) { impl->popup_v_offset = val; g_layout_dirty = TRUE; uwp_invalidate_window(); }
    return S_OK;
}
static HRESULT WINAPI uwp_popup_get_IsLightDismissEnabled( void *iface, boolean *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->popup_light_dismiss) ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_popup_put_IsLightDismissEnabled( void *iface, boolean val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) impl->popup_light_dismiss = (val != 0);
    return S_OK;
}
static HRESULT WINAPI uwp_popup_add_Opened( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->popup_opened_reg, handler, tok );
}
static HRESULT WINAPI uwp_popup_remove_Opened( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->popup_opened_reg, tok );
}
static HRESULT WINAPI uwp_popup_add_Closed( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->popup_closed_reg, handler, tok );
}
static HRESULT WINAPI uwp_popup_remove_Closed( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->popup_closed_reg, tok );
}

const void *uwp_popup_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_popup_get_Child,
    [7] = uwp_popup_put_Child,
    [8] = uwp_popup_get_IsOpen,
    [9] = uwp_popup_put_IsOpen,
    [10] = uwp_popup_get_HorizontalOffset,
    [11] = uwp_popup_put_HorizontalOffset,
    [12] = uwp_popup_get_VerticalOffset,
    [13] = uwp_popup_put_VerticalOffset,
    [14 ... 15] = uwp_generic_noop,
    [16] = uwp_popup_get_IsLightDismissEnabled,
    [17] = uwp_popup_put_IsLightDismissEnabled,
    [18] = uwp_popup_add_Opened,
    [19] = uwp_popup_remove_Opened,
    [20] = uwp_popup_add_Closed,
    [21] = uwp_popup_remove_Closed,
    [22 ... 31] = uwp_generic_noop,
};

const void *uwp_popup2_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6 ... 15] = uwp_generic_noop,
};

const void *uwp_popup3_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6 ... 15] = uwp_generic_noop,
};

const void *uwp_panel_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_panel_get_Children,
    [7] = uwp_bg_get_Background,
    [8] = uwp_bg_put_Background,
    [9 ... 31] = uwp_generic_noop,
};

/* --- IUIElement7, IKeyboardAccelerator, IXamlUICommand, ICommand, IMenuFlyoutItem, ITeachingTip --- */
HRESULT WINAPI uwp_ui7_get_KeyboardAccelerators( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl) return S_OK;
    if (!impl->accelerators_coll) uwp_vec_create( impl, &impl->accelerators_coll );
    *out = impl->accelerators_coll;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
HRESULT WINAPI uwp_ui7_add_PreviewKeyDown( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) { if (tok) tok->value = 0; return E_INVALIDARG; }
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->preview_keydown_reg, handler, tok );
}
HRESULT WINAPI uwp_ui7_remove_PreviewKeyDown( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_INVALIDARG;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->preview_keydown_reg, tok );
}
static HRESULT WINAPI uwp_ui7_add_CharacterReceived( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) { if (tok) tok->value = 0; return E_NOINTERFACE; }
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->char_received_reg, handler, tok );
}
static HRESULT WINAPI uwp_ui7_remove_CharacterReceived( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_INVALIDARG;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->char_received_reg, tok );
}
const void *uwp_ui7_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_ui7_get_KeyboardAccelerators,
    [7] = uwp_ui7_add_CharacterReceived,
    [8] = uwp_ui7_remove_CharacterReceived,
    [9 ... 10] = uwp_generic_noop,
    [11] = uwp_ui7_add_PreviewKeyDown,
    [12] = uwp_ui7_remove_PreviewKeyDown,
    [13 ... 31] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_ui4_get_ContextFlyout( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->context_flyout : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static HRESULT WINAPI uwp_ui4_put_ContextFlyout( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    if (impl->context_flyout) IInspectable_Release( impl->context_flyout );
    impl->context_flyout = (IInspectable *)val;
    if (impl->context_flyout) IInspectable_AddRef( impl->context_flyout );
    return S_OK;
}
static HRESULT WINAPI uwp_ui4_add_event( void *iface, void *handler, EventRegistrationToken *tok )
{
    if (tok) tok->value = 1;
    return S_OK;
}
const void *uwp_ui4_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_ui4_get_ContextFlyout,
    [7] = uwp_ui4_put_ContextFlyout,
    [8 ... 23] = uwp_generic_noop,
    [24] = uwp_ui4_add_event,
    [25 ... 31] = uwp_generic_noop,
};

const void *uwp_ui5_vtbl[36] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6 ... 26] = uwp_generic_noop,
    [27] = uwp_ui4_add_event, /* add_GettingFocus */
    [28] = uwp_generic_noop,  /* remove_GettingFocus */
    [29] = uwp_ui4_add_event, /* add_LosingFocus */
    [30] = uwp_generic_noop,  /* remove_LosingFocus */
    [31] = uwp_ui4_add_event, /* add_NoFocusCandidateFound */
    [32 ... 35] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_btn_get_Flyout( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (impl && impl->flyout)
    {
        if (FAILED(IInspectable_QueryInterface( impl->flyout, &IID_IFlyoutBase_UWP, out )) || !*out)
        {
            *out = impl->flyout;
            IInspectable_AddRef( (IInspectable *)*out );
        }
    }
    TRACE( "btn %p (%s) get_Flyout -> %p\n", impl, impl ? debugstr_w(impl->class_name) : "", *out );
    return S_OK;
}
static HRESULT WINAPI uwp_btn_put_Flyout( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    TRACE( "btn %p (%s) put_Flyout <- %p\n", impl, impl ? debugstr_w(impl->class_name) : "", val );
    if (!impl) return S_OK;
    if (impl->flyout) IInspectable_Release( impl->flyout );
    impl->flyout = (IInspectable *)val;
    if (impl->flyout) IInspectable_AddRef( impl->flyout );
    return S_OK;
}
const void *uwp_button_flyout_vtbl[8] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_btn_get_Flyout,
    [7] = uwp_btn_put_Flyout,
};

HRESULT WINAPI uwp_cd2_get_CloseButtonText( void *iface, HSTRING *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *txt = (impl && impl->dialog) ? impl->dialog->dialog_close_text : L"";
    if (!out) return E_POINTER;
    return WindowsCreateString( txt, wcslen( txt ), out );
}
HRESULT WINAPI uwp_cd2_put_CloseButtonText( void *iface, HSTRING val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *raw = val ? WindowsGetStringRawBuffer( val, NULL ) : L"";
    struct uwp_dialog_ext *d = uwp_elem_ensure_dialog( impl );
    if (d) lstrcpynW( d->dialog_close_text, raw ? raw : L"", ARRAY_SIZE(d->dialog_close_text) );
    return S_OK;
}
HRESULT WINAPI uwp_cd2_get_DefaultButton( void *iface, int *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->dialog) ? impl->dialog->dialog_default_btn : 0;
    return S_OK;
}
HRESULT WINAPI uwp_cd2_put_DefaultButton( void *iface, int val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_dialog_ext *d = uwp_elem_ensure_dialog( impl );
    if (d) d->dialog_default_btn = val;
    return S_OK;
}
