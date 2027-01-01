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

static const GUID *const uwp_selector_args_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};

int uwp_selector_get_items( struct uwp_element *el, IInspectable **out_items, int max_items )
{
    int count = 0;

    if (!el || !out_items || max_items <= 0) return 0;

    if (el->items_source)
        count = (int)uwp_winrt_vec_snapshot( el->items_source, out_items, (unsigned int)max_items );

    if (count == 0 && el->children_coll)
        count = (int)uwp_winrt_vec_snapshot( el->children_coll, out_items, (unsigned int)max_items );
    return count;
}

static BOOL uwp_items_equal( IInspectable *a, IInspectable *b )
{
    WCHAR sa[128] = {0}, sb[128] = {0};
    INT32 ia = 0, ib = 0;
    double da = 0.0, db = 0.0;
    boolean ba = FALSE, bb = FALSE;
    if (a == b) return TRUE;
    if (!a || !b) return FALSE;
    {
        struct uwp_element *ea = uwp_elem_from_any( a );
        struct uwp_element *eb = uwp_elem_from_any( b );
        if (ea && eb && ea == eb) return TRUE;
    }
    {
        IUnknown *ua = NULL, *ub = NULL;
        BOOL same_unk = FALSE;
        if (SUCCEEDED(IInspectable_QueryInterface( a, &IID_IUnknown, (void **)&ua )) && ua &&
            SUCCEEDED(IInspectable_QueryInterface( b, &IID_IUnknown, (void **)&ub )) && ub)
            same_unk = (ua == ub);
        if (ua) IUnknown_Release( ua );
        if (ub) IUnknown_Release( ub );
        if (same_unk) return TRUE;
    }
    if (uwp_unbox_string( a, sa, ARRAY_SIZE(sa) ) && uwp_unbox_string( b, sb, ARRAY_SIZE(sb) ))
        return uwp_wstr_equal( sa, sb );
    if (uwp_unbox_int32( a, &ia ) && uwp_unbox_int32( b, &ib ))
        return ia == ib;
    if (uwp_unbox_bool( a, &ba ) && uwp_unbox_bool( b, &bb ))
        return (ba != 0) == (bb != 0);
    if (uwp_unbox_double( a, &da ) && uwp_unbox_double( b, &db ))
        return da == db;
    return FALSE;
}

void uwp_combobox_get_item_label( struct uwp_element *cb, IInspectable *item, WCHAR *buf, int buf_len )
{
    if (!buf || buf_len <= 0) return;
    buf[0] = 0;
    if (!item) return;

    if (uwp_elem_display_member_path( cb )[0])
    {
        const WCHAR *dmp = uwp_elem_display_member_path( cb );
        if (uwp_vm_query_string_prop( item, &dmp, 1, buf, buf_len ) && buf[0])
            return;
    }
    {
        struct uwp_element *iel = uwp_elem_from_any( item );
        if (iel)
        {
            if (uwp_has_text( iel ))
            {
                lstrcpynW( buf, uwp_elem_text( iel ), buf_len );
                return;
            }
            if (iel->content)
            {
                struct uwp_element *cel = uwp_elem_from_any( iel->content );
                if (uwp_has_text( cel ))
                {
                    lstrcpynW( buf, uwp_elem_text( cel ), buf_len );
                    return;
                }
                if (uwp_unbox_string( iel->content, buf, buf_len ) && buf[0])
                    return;
            }
            uwp_paint_first_subtree_text( iel, buf, (size_t)buf_len, 0 );
            if (buf[0]) return;
            if (iel->dp_cnt > 0 && iel->dp_store)
            {
                int di;
                AcquireSRWLockShared( &iel->dp_lock );
                for (di = 0; di < iel->dp_cnt && !buf[0]; di++)
                {
                    int dp_id = xaml_dp_get_id( iel->dp_store[di].dp );
                    if (iel->dp_store[di].value &&
                        (dp_id == UWP_DPID_Content || dp_id == UWP_DPID_Text))
                    {
                        if (!uwp_unbox_string( iel->dp_store[di].value, buf, buf_len ))
                        {
                            struct uwp_element *vel = uwp_elem_from_any( iel->dp_store[di].value );
                            if (vel) uwp_paint_first_subtree_text( vel, buf, (size_t)buf_len, 0 );
                        }
                    }
                }
                ReleaseSRWLockShared( &iel->dp_lock );
                if (buf[0]) return;
            }
            if (iel->data_context)
            {
                uwp_combobox_get_item_label( cb, iel->data_context, buf, buf_len );
                if (buf[0]) return;
            }
        }
    }
    if (cb && cb->children_coll)
    {
        struct uwp_vec_view *cv = CONTAINING_RECORD( cb->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < cv->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( cv->items[k] );
            if (ch && ch->data_context && uwp_items_equal( ch->data_context, item ))
            {
                uwp_paint_first_subtree_text( ch, buf, (size_t)buf_len, 0 );
                if (buf[0]) return;
            }
        }
    }
    if (uwp_unbox_string( item, buf, buf_len ) && buf[0])
        return;
    {
        static const WCHAR *const cb_props[] = { L"DisplayName", L"Title", L"Label", L"Header", L"Text", L"Content", L"Name", L"Value" };
        if (uwp_vm_query_string_prop( item, cb_props, ARRAY_SIZE(cb_props), buf, buf_len ) && buf[0])
            return;
    }
    uwp_inspectable_to_string( item, buf, buf_len );
}

BOOL uwp_combobox_compute_popup_rect( struct uwp_element *cb, int item_cnt, int win_w, int win_h,
                                      RECT *out_rc, int *out_item_h, int *out_vis_cnt, int *out_pad_y )
{
    int item_h, pad_y, max_vis, popup_h, popup_w;
    int space_below, space_above, left, top, right, bottom;
    if (!cb || !cb->has_bounds || item_cnt <= 0 || win_w <= 0 || win_h <= 0) return FALSE;

    item_h = max( 28, (int)(32 * g_layout_scale + 0.5f) );
    pad_y = max( 4, (int)(4 * g_layout_scale + 0.5f) );
    max_vis = min( item_cnt, 9 );
    popup_h = max_vis * item_h + pad_y * 2;
    popup_w = max( (int)(cb->bounds.right - cb->bounds.left), (int)(160 * g_layout_scale + 0.5f) );
    if (popup_w > win_w - 8) popup_w = max( 80, win_w - 8 );

    space_below = win_h - cb->bounds.bottom - 6;
    space_above = cb->bounds.top - 6;
    if (space_below >= popup_h || space_below >= space_above)
    {
        top = cb->bounds.bottom + 2;
        if (space_below < popup_h)
        {
            max_vis = max( 1, (space_below - pad_y * 2) / item_h );
            popup_h = max_vis * item_h + pad_y * 2;
        }
        bottom = min( win_h - 4, top + popup_h );
    }
    else
    {
        bottom = cb->bounds.top - 2;
        if (space_above < popup_h)
        {
            max_vis = max( 1, (space_above - pad_y * 2) / item_h );
            popup_h = max_vis * item_h + pad_y * 2;
        }
        top = max( 4, bottom - popup_h );
    }
    left = max( 4, min( (int)cb->bounds.left, win_w - popup_w - 4 ) );
    right = min( win_w - 4, left + popup_w );

    if (cb->dropdown_scroll_offset > max( 0, item_cnt - max_vis ))
        cb->dropdown_scroll_offset = max( 0, item_cnt - max_vis );
    if (cb->dropdown_scroll_offset < 0)
        cb->dropdown_scroll_offset = 0;

    if (out_rc) SetRect( out_rc, left, top, right, bottom );
    if (out_item_h) *out_item_h = item_h;
    if (out_vis_cnt) *out_vis_cnt = max_vis;
    if (out_pad_y) *out_pad_y = pad_y;
    return TRUE;
}

static void uwp_fire_cb_event( struct uwp_element *cb, struct xaml_event_registry *reg )
{
    void **handlers = NULL;
    unsigned int n, i;
    IInspectable *sender;
    if (!cb || !reg) return;
    n = xaml_event_registry_snapshot_alloc( reg, &handlers );
    if (!n) return;
    sender = cb->outer ? cb->outer : &cb->IInspectable_iface;
    for (i = 0; i < n; i++)
    {
        struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[i];
        __TRY { h->lpVtbl->Invoke( h, sender, NULL ); }
        __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
        __ENDTRY;
        IUnknown_Release( (IUnknown *)handlers[i] );
    }
    free( handlers );
}

void uwp_combobox_set_open( struct uwp_element *cb, BOOL open )
{
    if (!cb) return;
    if (open && g_open_combobox && g_open_combobox != cb)
    {
        struct uwp_element *prev = g_open_combobox;
        prev->is_dropdown_open = FALSE;
        prev->hovered_dropdown_idx = -1;
        g_open_combobox = NULL;
        uwp_fire_cb_event( prev, UWP_EV_REG( prev, cb_closed_reg ) );
    }
    if (cb->is_dropdown_open == open) return;
    cb->is_dropdown_open = open;
    cb->hovered_dropdown_idx = -1;
    if (open)
    {
        g_open_combobox = cb;
        cb->dropdown_scroll_offset = 0;
        uwp_fire_cb_event( cb, UWP_EV_REG( cb, cb_opened_reg ) );
    }
    else
    {
        if (g_open_combobox == cb) g_open_combobox = NULL;
        uwp_fire_cb_event( cb, UWP_EV_REG( cb, cb_closed_reg ) );
    }
    TRACE( "uwp_combobox_set_open(%s) -> %d\n", debugstr_w(cb->name), (int)open );
    if (open && cb->items_source && (cb->item_template || cb->item_template_selector) &&
        (!cb->children_coll || CONTAINING_RECORD( cb->children_coll, struct uwp_vec_view, IInspectable_iface )->count == 0))
    {
        uwp_items_ctrl_materialize_source( cb, cb->items_source );
    }
    uwp_invalidate_window();
}

void uwp_selector_set_selection( struct uwp_element *impl, INT32 new_idx, IInspectable *new_item, BOOL by_index, BOOL fire_event )
{
    static __thread struct uwp_element *sel_sync_stack[16];
    static __thread int sel_sync_depth = 0;
    IInspectable *items[256];
    int count, i, si;
    INT32 resolved_idx = -1;
    IInspectable *resolved_item = NULL;
    IInspectable *old_item = NULL;
    BOOL changed;
    struct uwp_nav_ext *nav;

    if (!impl) return;
    for (si = 0; si < sel_sync_depth; si++)
        if (sel_sync_stack[si] == impl) return;
    nav = uwp_elem_ensure_nav( impl );
    if (!nav) return;
    if (sel_sync_depth < (int)ARRAY_SIZE(sel_sync_stack))
        sel_sync_stack[sel_sync_depth++] = impl;
    count = uwp_selector_get_items( impl, items, ARRAY_SIZE(items) );

    if (by_index)
    {
        if (new_idx >= 0 && new_idx < count)
        {
            struct uwp_element *iel = uwp_elem_from_any( items[new_idx] );
            resolved_idx = new_idx;
            resolved_item = (new_item && iel && iel->data_context == new_item) ? new_item : items[new_idx];
        }
        else
        {
            resolved_idx = -1;
            resolved_item = NULL;
        }
    }
    else
    {
        resolved_item = new_item;
        if (new_item)
        {
            for (i = 0; i < count; i++)
            {
                struct uwp_element *iel = uwp_elem_from_any( items[i] );
                if (uwp_items_equal( items[i], new_item ) ||
                    (iel && iel->data_context && uwp_items_equal( iel->data_context, new_item )))
                {
                    resolved_idx = i;
                    break;
                }
            }
        }
    }

    changed = (resolved_idx != nav->selected_index) || !uwp_items_equal( resolved_item, nav->selected_item );
    old_item = nav->selected_item;
    if (old_item) IInspectable_AddRef( old_item );

    nav->selected_index = resolved_idx;
    if (nav->selected_item != resolved_item)
    {
        if (nav->selected_item) IInspectable_Release( nav->selected_item );
        nav->selected_item = resolved_item;
        if (nav->selected_item) IInspectable_AddRef( nav->selected_item );
    }
    if (uwp_is_combobox( impl ))
    {
        struct uwp_vec_view *cv = impl->children_coll
            ? CONTAINING_RECORD( impl->children_coll, struct uwp_vec_view, IInspectable_iface ) : NULL;
        struct uwp_element *ce = (cv && cv->count > 0) ? uwp_elem_from_any( cv->items[0] ) : NULL;
        if (changed && ce && ce->dt_binding_connector && resolved_item)
            uwp_fe_put_DataContext( &ce->IInspectable_iface, resolved_item );
    }
    if (impl->class_flags & UWP_CF_RADIO_BUTTON)
    {
        for (i = 0; i < count; i++)
        {
            struct uwp_element *ri = uwp_elem_from_any( items[i] );
            if (ri) uwp_toggle_button_set_checked( ri, (i == resolved_idx) ? 1 : 0, FALSE );
        }
    }

    /* Synchronize SelectedItem / SelectedIndex DPs through SetValue when changed
     * so PropertyChangedCallback (e.g. WinUI RadioButtons) and x:Bind TwoWay
     * RegisterPropertyChangedCallback fire; also push TwoWay classic bindings. */
    if (changed)
    {
        void *item_dps[8], *idx_dps[8];
        int item_dp_cnt = 0, idx_dp_cnt = 0, k;

        AcquireSRWLockShared( &impl->dp_lock );
        for (i = 0; i < impl->dp_cnt; i++)
        {
            int dp_id = xaml_dp_get_id( impl->dp_store[i].dp );
            if (!dp_id) continue;
            if (dp_id == UWP_DPID_SelectedItem && item_dp_cnt < (int)ARRAY_SIZE(item_dps))
            {
                for (k = 0; k < item_dp_cnt; k++) if (item_dps[k] == impl->dp_store[i].dp) break;
                if (k == item_dp_cnt) item_dps[item_dp_cnt++] = impl->dp_store[i].dp;
            }
            else if (dp_id == UWP_DPID_SelectedIndex && idx_dp_cnt < (int)ARRAY_SIZE(idx_dps))
            {
                for (k = 0; k < idx_dp_cnt; k++) if (idx_dps[k] == impl->dp_store[i].dp) break;
                if (k == idx_dp_cnt) idx_dps[idx_dp_cnt++] = impl->dp_store[i].dp;
            }
        }
        for (i = 0; i < impl->dp_cb_cnt; i++)
        {
            int dp_id = xaml_dp_get_id( impl->dp_cbs[i].dp );
            if (!dp_id) continue;
            if (dp_id == UWP_DPID_SelectedItem && item_dp_cnt < (int)ARRAY_SIZE(item_dps))
            {
                for (k = 0; k < item_dp_cnt; k++) if (item_dps[k] == impl->dp_cbs[i].dp) break;
                if (k == item_dp_cnt) item_dps[item_dp_cnt++] = impl->dp_cbs[i].dp;
            }
            else if (dp_id == UWP_DPID_SelectedIndex && idx_dp_cnt < (int)ARRAY_SIZE(idx_dps))
            {
                for (k = 0; k < idx_dp_cnt; k++) if (idx_dps[k] == impl->dp_cbs[i].dp) break;
                if (k == idx_dp_cnt) idx_dps[idx_dp_cnt++] = impl->dp_cbs[i].dp;
            }
        }
        for (i = 0; i < item_dp_cnt; i++)
            if ((ULONG_PTR)item_dps[i] >= 0x10000) IUnknown_AddRef( (IUnknown *)item_dps[i] );
        for (i = 0; i < idx_dp_cnt; i++)
            if ((ULONG_PTR)idx_dps[i] >= 0x10000) IUnknown_AddRef( (IUnknown *)idx_dps[i] );
        ReleaseSRWLockShared( &impl->dp_lock );

        if (fire_event)
        {
            for (i = 0; i < idx_dp_cnt; i++)
            {
                IInspectable *bi = box_int32_value( nav->selected_index );
                if (bi)
                {
                    uwp_do_SetValue( &impl->IDependencyObject_iface, idx_dps[i], bi );
                    IInspectable_Release( bi );
                }
            }
            for (i = 0; i < item_dp_cnt; i++)
                uwp_do_SetValue( &impl->IDependencyObject_iface, item_dps[i], nav->selected_item );

            /* Update any TwoWay classic binding on SelectedItem / SelectedIndex */
            for (i = 0; i < impl->dc_bound_dp_cnt; i++)
            {
                int dp_id = xaml_dp_get_id( impl->dc_bound_dps[i].dp );
                struct uwp_element *bel = impl->dc_bound_dps[i].binding;
                if (dp_id == UWP_DPID_SelectedItem || dp_id == UWP_DPID_SelectedIndex)
                {
                    IInspectable *src = (bel && bel->data_context) ? bel->data_context : impl->data_context;
                    HSTRING h_path = NULL;
                    const WCHAR *path_str = NULL;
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
                    if (src && path_str && path_str[0])
                    {
                        if (dp_id == UWP_DPID_SelectedItem)
                            uwp_update_binding_source( src, path_str, nav->selected_item );
                        else
                        {
                            IInspectable *bi = box_int32_value( nav->selected_index );
                            if (bi)
                            {
                                uwp_update_binding_source( src, path_str, bi );
                                IInspectable_Release( bi );
                            }
                        }
                    }
                    if (h_path) WindowsDeleteString( h_path );
                }
            }
        }
        else if (impl->dp_cnt > 0 && impl->dp_store)
        {
            AcquireSRWLockExclusive( &impl->dp_lock );
            for (i = 0; i < impl->dp_cnt; i++)
            {
                int dp_id = xaml_dp_get_id( impl->dp_store[i].dp );
                if (!dp_id) continue;
                if (dp_id == UWP_DPID_SelectedItem)
                {
                    if (impl->dp_store[i].value != nav->selected_item)
                    {
                        if (impl->dp_store[i].value) IInspectable_Release( impl->dp_store[i].value );
                        impl->dp_store[i].value = nav->selected_item;
                        if (impl->dp_store[i].value) IInspectable_AddRef( impl->dp_store[i].value );
                    }
                }
                else if (dp_id == UWP_DPID_SelectedIndex)
                {
                    IInspectable *bi = box_int32_value( nav->selected_index );
                    if (bi)
                    {
                        if (impl->dp_store[i].value) IInspectable_Release( impl->dp_store[i].value );
                        impl->dp_store[i].value = bi;
                    }
                }
            }
            ReleaseSRWLockExclusive( &impl->dp_lock );
        }

        for (i = 0; i < item_dp_cnt; i++)
            if ((ULONG_PTR)item_dps[i] >= 0x10000) IUnknown_Release( (IUnknown *)item_dps[i] );
        for (i = 0; i < idx_dp_cnt; i++)
            if ((ULONG_PTR)idx_dps[i] >= 0x10000) IUnknown_Release( (IUnknown *)idx_dps[i] );
    }

    TRACE( "uwp_selector_set_selection(%s): idx=%d item=%p changed=%d fire=%d count=%d\n",
           debugstr_w(impl->name), resolved_idx, resolved_item, (int)changed, (int)fire_event, count );

    if (fire_event && changed && impl->events)
    {
        void **handlers = NULL;
        unsigned int n = xaml_event_registry_snapshot_alloc( &impl->events->sel_changed_reg, &handlers );
        if (n > 0)
        {
            struct uwp_sel_changed_args *args = uwp_sel_args_create( old_item, nav->selected_item );
            IInspectable *sender = impl->outer ? impl->outer : &impl->IInspectable_iface;
            unsigned int hi;
            for (hi = 0; hi < n; hi++)
            {
                struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[hi];
                if (h && args)
                {
                    __TRY { h->lpVtbl->Invoke( h, sender, &args->IInspectable_iface ); }
                    __EXCEPT_ALL { WARN( "SelectionChanged handler[%u] on %s threw\n", hi, debugstr_w(impl->name) ); }
                    __ENDTRY;
                }
                IUnknown_Release( (IUnknown *)handlers[hi] );
            }
            if (args) uwp_sel_args_Release( &args->IInspectable_iface );
            free( handlers );
        }
    }

    for (si = sel_sync_depth - 1; si >= 0; si--)
    {
        if (sel_sync_stack[si] == impl)
        {
            sel_sync_stack[si] = sel_sync_stack[--sel_sync_depth];
            break;
        }
    }

    if (old_item) IInspectable_Release( old_item );
    for (i = 0; i < count; i++) IInspectable_Release( items[i] );
    uwp_invalidate_window();
}

static HRESULT WINAPI uwp_selector_get_SelectedIndex( void *iface, INT32 *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, ISelector_iface );
    if (!out) return E_POINTER;
    if (impl && impl->nav && impl->nav->selected_index < 0 && impl->nav->selected_item)
        uwp_selector_set_selection( impl, -1, impl->nav->selected_item, FALSE, FALSE );
    *out = uwp_elem_selected_index( impl );
    TRACE( "ISelector::get_SelectedIndex -> %d\n", *out );
    return S_OK;
}
static HRESULT WINAPI uwp_selector_put_SelectedIndex( void *iface, INT32 idx )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, ISelector_iface );
    TRACE( "ISelector::put_SelectedIndex(%d)\n", idx );
    if (impl) uwp_selector_set_selection( impl, idx, NULL, TRUE, TRUE );
    return S_OK;
}
static HRESULT WINAPI uwp_selector_get_SelectedItem( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, ISelector_iface );
    if (!out) return E_POINTER;
    if (impl && impl->nav && !impl->nav->selected_item && impl->nav->selected_index >= 0)
        uwp_selector_set_selection( impl, impl->nav->selected_index, NULL, TRUE, FALSE );
    *out = uwp_elem_selected_item( impl );
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    TRACE( "ISelector::get_SelectedItem -> %p\n", *out );
    return S_OK;
}
static HRESULT WINAPI uwp_selector_put_SelectedItem( void *iface, void *item )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, ISelector_iface );
    TRACE( "ISelector::put_SelectedItem(%p)\n", item );
    if (impl) uwp_selector_set_selection( impl, -1, (IInspectable *)item, FALSE, TRUE );
    return S_OK;
}
static HRESULT WINAPI uwp_selector_add_SelectionChanged( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, ISelector_iface );
    struct uwp_event_bag *ev;
    if (!impl || !handler) { if (tok) tok->value = 1; return S_OK; }
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    TRACE( "ISelector::add_SelectionChanged(%p) on %s\n", handler, debugstr_w(impl->name) );
    return xaml_event_registry_add( &ev->sel_changed_reg, handler, tok );
}
static HRESULT WINAPI uwp_selector_remove_SelectionChanged( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, ISelector_iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->sel_changed_reg, tok );
}
const void *uwp_selector_vtbl[20] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_selector_get_SelectedIndex,
    [7] = uwp_selector_put_SelectedIndex,
    [8] = uwp_selector_get_SelectedItem,
    [9] = uwp_selector_put_SelectedItem,
    [10 ... 15] = uwp_generic_noop,
    [16] = uwp_selector_add_SelectionChanged,
    [17] = uwp_selector_remove_SelectionChanged,
    [18 ... 19] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_cb_get_IsDropDownOpen( void *iface, boolean *val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (val) *val = impl ? (boolean)impl->is_dropdown_open : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_cb_put_IsDropDownOpen( void *iface, boolean val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (impl) uwp_combobox_set_open( impl, val != 0 );
    return S_OK;
}
static HRESULT WINAPI uwp_cb_get_IsSelectionBoxHighlighted( void *iface, boolean *val )
{
    if (val) *val = FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_cb_get_MaxDropDownHeight( void *iface, double *val )
{
    if (val) *val = 300.0;
    return S_OK;
}
static HRESULT WINAPI uwp_cb_get_SelectionBoxItem( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (!out) return E_POINTER;
    *out = uwp_elem_selected_item( impl );
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static HRESULT WINAPI uwp_cb_add_DropDownClosed( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    struct uwp_event_bag *ev;
    if (!impl || !handler) { if (tok) tok->value = 1; return S_OK; }
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->cb_closed_reg, handler, tok );
}
static HRESULT WINAPI uwp_cb_remove_DropDownClosed( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->cb_closed_reg, tok );
}
static HRESULT WINAPI uwp_cb_add_DropDownOpened( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    struct uwp_event_bag *ev;
    if (!impl || !handler) { if (tok) tok->value = 1; return S_OK; }
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->cb_opened_reg, handler, tok );
}
static HRESULT WINAPI uwp_cb_remove_DropDownOpened( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->cb_opened_reg, tok );
}
const void *uwp_combobox_vtbl[24] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_cb_get_IsDropDownOpen,
    [7] = uwp_cb_put_IsDropDownOpen,
    [8] = uwp_cb_get_IsSelectionBoxHighlighted,
    [9] = uwp_cb_get_MaxDropDownHeight,
    [10] = uwp_generic_noop,
    [11] = uwp_cb_get_SelectionBoxItem,
    [12 ... 13] = uwp_generic_noop,
    [14] = uwp_cb_add_DropDownClosed,
    [15] = uwp_cb_remove_DropDownClosed,
    [16] = uwp_cb_add_DropDownOpened,
    [17] = uwp_cb_remove_DropDownOpened,
    [18 ... 23] = uwp_generic_noop,
};

/* Windows.UI.Xaml.Controls.IComboBox6 ({61aad6a5-81fb-5f87-bae3-369fbe2ea1f3}) */
static HRESULT WINAPI uwp_cb6_get_bool_false( void *iface, boolean *val )
{
    if (val) *val = FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_cb6_get_Text( void *iface, HSTRING *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, ISplitView2_iface );
    WCHAR buf[256] = {0};
    const WCHAR *txt = L"";
    if (!out) return E_POINTER;
    if (impl)
    {
        if (uwp_has_text( impl ))
            txt = uwp_elem_text( impl );
        else if (uwp_elem_selected_item( impl ))
        {
            uwp_combobox_get_item_label( impl, uwp_elem_selected_item( impl ), buf, ARRAY_SIZE(buf) );
            txt = buf;
        }
    }
    return WindowsCreateString( txt, wcslen(txt), out );
}
static HRESULT WINAPI uwp_cb6_put_Text( void *iface, HSTRING val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, ISplitView2_iface );
    const WCHAR *s = val ? WindowsGetStringRawBuffer( val, NULL ) : L"";
    if (impl && s)
    {
        uwp_elem_set_text( impl, s );
        uwp_invalidate_window();
    }
    return S_OK;
}
static HRESULT WINAPI uwp_cb6_get_NullOut( void *iface, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_cb6_add_event( void *iface, void *handler, EventRegistrationToken *tok )
{
    if (tok) tok->value = 1;
    return S_OK;
}
const void *uwp_combobox6_vtbl[24] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_cb6_get_bool_false,
    [7] = uwp_cb6_get_Text,
    [8] = uwp_cb6_put_Text,
    [9] = uwp_cb6_get_NullOut,
    [10] = uwp_generic_noop,
    [11] = uwp_cb6_get_NullOut,
    [12] = uwp_generic_noop,
    [13] = uwp_cb6_add_event,
    [14] = uwp_generic_noop,
    [15 ... 23] = uwp_generic_noop,
};

/* Windows.UI.Xaml.Controls.IPivot ({103e9b13-3400-4a16-90b9-6912bf06974e}) */
static HRESULT WINAPI uwp_pivot_get_NullOut( void *iface, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_pivot_get_SelectedIndex( void *iface, INT32 *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    INT32 idx = uwp_elem_selected_index( impl );
    if (idx < 0 && impl && impl->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( impl->children_coll, struct uwp_vec_view, IInspectable_iface );
        if (v && v->count > 0) idx = 0;
    }
    if (out) *out = idx;
    return S_OK;
}
static HRESULT WINAPI uwp_pivot_put_SelectedIndex( void *iface, INT32 idx )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (impl)
    {
        uwp_selector_set_selection( impl, idx, NULL, TRUE, TRUE );
        g_layout_dirty = TRUE;
        uwp_invalidate_window();
    }
    return S_OK;
}
static HRESULT WINAPI uwp_pivot_get_SelectedItem( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    IInspectable *item;
    if (!out) return E_POINTER;
    item = uwp_elem_selected_item( impl );
    if (!item && impl && impl->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( impl->children_coll, struct uwp_vec_view, IInspectable_iface );
        INT32 idx = uwp_elem_selected_index( impl );
        if (idx < 0) idx = 0;
        if (v && (unsigned int)idx < v->count) item = v->items[idx];
    }
    *out = item;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static HRESULT WINAPI uwp_pivot_put_SelectedItem( void *iface, void *item )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (impl)
    {
        uwp_selector_set_selection( impl, -1, (IInspectable *)item, FALSE, TRUE );
        g_layout_dirty = TRUE;
        uwp_invalidate_window();
    }
    return S_OK;
}
static HRESULT WINAPI uwp_pivot_get_IsLocked( void *iface, boolean *out )
{
    if (out) *out = FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_pivot_add_SelectionChanged( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    struct uwp_event_bag *ev;
    if (!impl || !handler) { if (tok) tok->value = 1; return S_OK; }
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    TRACE( "IPivot::add_SelectionChanged(%p) on %s\n", handler, debugstr_w(impl->name) );
    return xaml_event_registry_add( &ev->sel_changed_reg, handler, tok );
}
static HRESULT WINAPI uwp_pivot_remove_SelectionChanged( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->sel_changed_reg, tok );
}
static HRESULT WINAPI uwp_pivot_add_PivotItemLoading( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    struct uwp_event_bag *ev;
    if (!impl || !handler) { if (tok) tok->value = 1; return S_OK; }
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->pivot_item_loading_reg, handler, tok );
}
static HRESULT WINAPI uwp_pivot_remove_PivotItemLoading( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->pivot_item_loading_reg, tok );
}
static HRESULT WINAPI uwp_pivot_add_PivotItemLoaded( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    struct uwp_event_bag *ev;
    if (!impl || !handler) { if (tok) tok->value = 1; return S_OK; }
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->pivot_item_loaded_reg, handler, tok );
}
static HRESULT WINAPI uwp_pivot_remove_PivotItemLoaded( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->pivot_item_loaded_reg, tok );
}
const void *uwp_pivot_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_pivot_get_NullOut,             /* get_Title */
    [7] = uwp_generic_noop,                  /* put_Title */
    [8] = uwp_pivot_get_NullOut,             /* get_TitleTemplate */
    [9] = uwp_generic_noop,                  /* put_TitleTemplate */
    [10] = uwp_pivot_get_NullOut,            /* get_HeaderTemplate */
    [11] = uwp_generic_noop,                 /* put_HeaderTemplate */
    [12] = uwp_pivot_get_SelectedIndex,      /* get_SelectedIndex */
    [13] = uwp_pivot_put_SelectedIndex,      /* put_SelectedIndex */
    [14] = uwp_pivot_get_SelectedItem,       /* get_SelectedItem */
    [15] = uwp_pivot_put_SelectedItem,       /* put_SelectedItem */
    [16] = uwp_pivot_get_IsLocked,           /* get_IsLocked */
    [17] = uwp_generic_noop,                 /* put_IsLocked */
    [18] = uwp_pivot_add_SelectionChanged,   /* add_SelectionChanged */
    [19] = uwp_pivot_remove_SelectionChanged,/* remove_SelectionChanged */
    [20] = uwp_pivot_add_PivotItemLoading,   /* add_PivotItemLoading */
    [21] = uwp_pivot_remove_PivotItemLoading,/* remove_PivotItemLoading */
    [22] = uwp_pivot_add_PivotItemLoaded,    /* add_PivotItemLoaded */
    [23] = uwp_pivot_remove_PivotItemLoaded, /* remove_PivotItemLoaded */
    [24] = uwp_cb6_add_event,                /* add_PivotItemUnloading */
    [25] = uwp_generic_noop,                 /* remove_PivotItemUnloading */
    [26] = uwp_cb6_add_event,                /* add_PivotItemUnloaded */
    [27] = uwp_generic_noop,                 /* remove_PivotItemUnloaded */
    [28 ... 31] = uwp_generic_noop,
};

/* Windows.UI.Xaml.Controls.IPivotItem ({2543d0bc-2620-4361-8272-d06443d89362}) */
static HRESULT WINAPI uwp_pivot_item_get_Header( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (!out) return E_POINTER;
    if (impl && uwp_has_text( impl ))
    {
        *out = box_string_value( uwp_elem_text( impl ) );
        return S_OK;
    }
    *out = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_pivot_item_put_Header( void *iface, void *val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    WCHAR buf[256] = {0};
    if (impl && val && uwp_unbox_string( (IInspectable *)val, buf, ARRAY_SIZE(buf) ))
    {
        uwp_elem_set_text( impl, buf );
        uwp_invalidate_window();
    }
    return S_OK;
}
const void *uwp_pivot_item_vtbl[12] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_pivot_item_get_Header,
    [7] = uwp_pivot_item_put_Header,
    [8 ... 11] = uwp_generic_noop,
};

/* ============================================================================
 * Windows.UI.Xaml.Controls.CalendarDatePicker ({63c9c16f-668c-4491-9444-d45d8bf4fa29})
 * ============================================================================ */

static IInspectable *uwp_box_datetime_ref( INT64 ticks )
{
    static const GUID IID_IPropertyValueStatics_local =
        { 0x629bdbc8, 0xd932, 0x4ff4, { 0x96, 0xb9, 0x8d, 0x96, 0xc5, 0xc1, 0xe8, 0x58 } };
    HSTRING h_cls = NULL;
    void *pvs = NULL;
    IInspectable *res = NULL;

    if (SUCCEEDED(WindowsCreateString( L"Windows.Foundation.PropertyValue", 32, &h_cls )) && h_cls)
    {
        if (SUCCEEDED(RoGetActivationFactory( h_cls, &IID_IPropertyValueStatics_local, &pvs )) && pvs)
        {
            const struct abi_property_value_statics *pv_statics = (const struct abi_property_value_statics *)pvs;
            if (pv_statics->lpVtbl->CreateDateTime)
                pv_statics->lpVtbl->CreateDateTime( pvs, ticks, &res );
            IUnknown_Release( (IUnknown *)pvs );
        }
        WindowsDeleteString( h_cls );
    }
    return res;
}

static BOOL uwp_unbox_datetime_ref( IInspectable *val, INT64 *out_ticks )
{
    void *iref = NULL;
    if (!val || !out_ticks) return FALSE;
    if (SUCCEEDED(IInspectable_QueryInterface( val, &IID_IReference_DateTime_UWP, &iref )) && iref)
    {
        const struct abi_iref_int64 *ir = (const struct abi_iref_int64 *)iref;
        HRESULT hr = ir->lpVtbl->get_Value ? ir->lpVtbl->get_Value( iref, out_ticks ) : E_FAIL;
        IUnknown_Release( (IUnknown *)iref );
        return SUCCEEDED(hr);
    }
    {
        static const GUID IID_IPropertyValue_local =
            { 0x4bd682dd, 0x7554, 0x40e9, { 0x9a, 0x9b, 0x82, 0x65, 0x4e, 0xde, 0x7e, 0x62 } };
        void *pv = NULL;
        if (SUCCEEDED(IInspectable_QueryInterface( val, &IID_IPropertyValue_local, &pv )) && pv)
        {
            const struct abi_property_value *apv = (const struct abi_property_value *)pv;
            HRESULT hr = apv->lpVtbl->GetDateTime ? apv->lpVtbl->GetDateTime( pv, out_ticks ) : E_FAIL;
            IUnknown_Release( (IUnknown *)pv );
            return SUCCEEDED(hr);
        }
    }
    return FALSE;
}

static INT64 uwp_cdp_today_ticks( void )
{
    SYSTEMTIME st;
    FILETIME ft;
    GetLocalTime( &st );
    st.wHour = 12; st.wMinute = 0; st.wSecond = 0; st.wMilliseconds = 0;
    if (SystemTimeToFileTime( &st, &ft ))
        return ((INT64)ft.dwHighDateTime << 32) | (INT64)ft.dwLowDateTime;
    return 134139168000000000LL; /* 2026-11-26 12:00 UTC fallback */
}

void uwp_cdp_ticks_to_ymd( INT64 ticks, int *y, int *m, int *d )
{
    FILETIME ft;
    SYSTEMTIME st;
    if (ticks <= 0) ticks = uwp_cdp_today_ticks();
    ft.dwLowDateTime = (DWORD)(ticks & 0xffffffff);
    ft.dwHighDateTime = (DWORD)((UINT64)ticks >> 32);
    if (FileTimeToSystemTime( &ft, &st ))
    {
        if (y) *y = st.wYear;
        if (m) *m = st.wMonth;
        if (d) *d = st.wDay;
        return;
    }
    if (y) *y = 2026;
    if (m) *m = 11;
    if (d) *d = 26;
}

INT64 uwp_cdp_ymd_to_ticks( int y, int m, int d )
{
    SYSTEMTIME st = {0};
    FILETIME ft = {0};
    if (y < 1601) y = 1601;
    if (y > 9999) y = 9999;
    if (m < 1) m = 1;
    if (m > 12) m = 12;
    if (d < 1) d = 1;
    if (d > uwp_cdp_days_in_month( y, m )) d = uwp_cdp_days_in_month( y, m );
    st.wYear = (WORD)y;
    st.wMonth = (WORD)m;
    st.wDay = (WORD)d;
    st.wHour = 12;
    if (SystemTimeToFileTime( &st, &ft ))
        return ((INT64)ft.dwHighDateTime << 32) | (INT64)ft.dwLowDateTime;
    return uwp_cdp_today_ticks();
}

int uwp_cdp_days_in_month( int y, int m )
{
    static const int days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m < 1 || m > 12) return 30;
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0))) return 29;
    return days[m - 1];
}

int uwp_cdp_first_dow( int y, int m )
{
    SYSTEMTIME st = {0};
    FILETIME ft = {0};
    st.wYear = (WORD)max( 1601, y );
    st.wMonth = (WORD)max( 1, min( 12, m ) );
    st.wDay = 1;
    st.wHour = 12;
    if (SystemTimeToFileTime( &st, &ft ) && FileTimeToSystemTime( &ft, &st ))
        return st.wDayOfWeek; /* 0=Sun..6=Sat */
    return 0;
}

void uwp_cdp_format_date( struct uwp_element *cdp, WCHAR *buf, int buf_len )
{
    static const WCHAR * const months[12] = {
        L"January", L"February", L"March", L"April", L"May", L"June",
        L"July", L"August", L"September", L"October", L"November", L"December"
    };
    struct uwp_nav_ext *ne = cdp ? cdp->nav : NULL;
    int y, m, d;
    if (!buf || buf_len <= 0) return;
    buf[0] = 0;
    if (!ne || !ne->cdp_has_date)
    {
        if (ne && ne->cdp_placeholder[0])
            lstrcpynW( buf, ne->cdp_placeholder, buf_len );
        else if (uwp_has_text( cdp ))
            lstrcpynW( buf, uwp_elem_text( cdp ), buf_len );
        else
            lstrcpynW( buf, L"Select a date", buf_len );
        return;
    }
    uwp_cdp_ticks_to_ymd( ne->cdp_date_ticks, &y, &m, &d );
    if (m >= 1 && m <= 12)
        swprintf( buf, buf_len, L"%s %d, %d", months[m - 1], d, y );
    else
        swprintf( buf, buf_len, L"%d/%d/%d", m, d, y );
}

BOOL uwp_cdp_compute_popup_rect( struct uwp_element *cdp, int win_w, int win_h, RECT *out_rc )
{
    float sc = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0f;
    int pw = (int)(280 * sc + 0.5f);
    int ph = (int)(284 * sc + 0.5f);
    int left, top;
    if (!cdp || !cdp->has_bounds || !out_rc) return FALSE;
    left = cdp->bounds.left;
    if (left + pw > win_w - 8) left = max( 8, win_w - 8 - pw );
    top = cdp->bounds.bottom + 4;
    if (top + ph > win_h - 8) top = max( 8, cdp->bounds.top - ph - 4 );
    SetRect( out_rc, left, top, left + pw, top + ph );
    return TRUE;
}

struct uwp_cdp_args
{
    IInspectable IInspectable_iface;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    IInspectable *new_date;
    IInspectable *old_date;
    struct winrt_obj core;
};

static void WINAPI uwp_cdp_args_destroy( struct winrt_obj *obj )
{
    struct uwp_cdp_args *a = CONTAINING_RECORD( obj, struct uwp_cdp_args, core );
    if (a->new_date) IInspectable_Release( a->new_date );
    if (a->old_date) IInspectable_Release( a->old_date );
    free( a );
}
static const struct winrt_flat_face_entry uwp_cdp_args_faces[] =
{
    { &IID_ICalendarDatePickerDateChangedEventArgs_UWP, offsetof( struct uwp_cdp_args, IInspectable_iface ) },
};
static const struct winrt_type uwp_cdp_args_type =
{
    "Windows.UI.Xaml.Controls.CalendarDatePickerDateChangedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_cdp_args_destroy,
    uwp_selector_args_reject_iids, ARRAY_SIZE( uwp_selector_args_reject_iids ),
    uwp_cdp_args_faces, ARRAY_SIZE( uwp_cdp_args_faces ),
};
static HRESULT WINAPI uwp_cdp_args_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_cdp_args *a = CONTAINING_RECORD( iface, struct uwp_cdp_args, IInspectable_iface );
    HRESULT hr;
    if (!out) return E_POINTER;
    hr = winrt_obj_qi( &a->core, iface, iid, out );
    if (hr != S_OK) TRACE( "uwp_cdp_args_QI: unmatched iid %s -> E_NOINTERFACE\n", debugstr_guid(iid) );
    return hr;
}
static ULONG WINAPI uwp_cdp_args_AddRef( void *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct uwp_cdp_args, IInspectable_iface )->core );
}
static ULONG WINAPI uwp_cdp_args_Release( void *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct uwp_cdp_args, IInspectable_iface )->core );
}
static HRESULT WINAPI uwp_cdp_args_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.UI.Xaml.Controls.CalendarDatePickerDateChangedEventArgs";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}
static HRESULT WINAPI uwp_cdp_args_get_NewDate( void *iface, void **out )
{
    struct uwp_cdp_args *a = iface;
    if (!out) return E_POINTER;
    *out = a->new_date;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_args_get_OldDate( void *iface, void **out )
{
    struct uwp_cdp_args *a = iface;
    if (!out) return E_POINTER;
    *out = a->old_date;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static const void *uwp_cdp_args_vtbl[12] =
{
    [0] = uwp_cdp_args_QI,
    [1] = uwp_cdp_args_AddRef,
    [2] = uwp_cdp_args_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_cdp_args_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_cdp_args_get_NewDate,
    [7] = uwp_cdp_args_get_OldDate,
    [8 ... 11] = uwp_generic_noop,
};
static void uwp_cdp_args_init( struct uwp_cdp_args *args )
{
    args->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_cdp_args_vtbl;
    winrt_obj_init_flat_refs( &args->core, &uwp_cdp_args_type, &args->IInspectable_iface, 1 );
}

void uwp_cdp_set_open( struct uwp_element *cdp, BOOL open )
{
    struct uwp_nav_ext *ne;
    if (!cdp) return;
    if (open && g_open_cdp && g_open_cdp != cdp)
    {
        struct uwp_element *prev = g_open_cdp;
        prev->is_dropdown_open = FALSE;
        g_open_cdp = NULL;
        uwp_fire_cb_event( prev, UWP_EV_REG( prev, cb_closed_reg ) );
    }
    if (cdp->is_dropdown_open == open) return;
    cdp->is_dropdown_open = open;
    ne = uwp_elem_ensure_nav( cdp );
    if (open)
    {
        if (ne)
        {
            INT64 ref_ticks = ne->cdp_has_date ? ne->cdp_date_ticks : uwp_cdp_today_ticks();
            int y, m, d;
            uwp_cdp_ticks_to_ymd( ref_ticks, &y, &m, &d );
            if (ne->cdp_view_year <= 0 || ne->cdp_view_month <= 0)
            {
                ne->cdp_view_year = y;
                ne->cdp_view_month = m;
            }
        }
        g_open_cdp = cdp;
        uwp_fire_cb_event( cdp, UWP_EV_REG( cdp, cb_opened_reg ) );
    }
    else
    {
        if (g_open_cdp == cdp) g_open_cdp = NULL;
        uwp_fire_cb_event( cdp, UWP_EV_REG( cdp, cb_closed_reg ) );
    }
    TRACE( "uwp_cdp_set_open(%s) -> %d\n", debugstr_w(cdp->name), (int)open );
    uwp_invalidate_window();
}

void uwp_cdp_set_date( struct uwp_element *cdp, INT64 ticks, BOOL has_date, BOOL fire_event )
{
    struct uwp_nav_ext *ne;
    BOOL old_has;
    INT64 old_ticks;
    WCHAR fmt[96] = {0};

    if (!cdp) return;
    ne = uwp_elem_ensure_nav( cdp );
    if (!ne) return;
    old_has = ne->cdp_has_date;
    old_ticks = ne->cdp_date_ticks;
    ne->cdp_has_date = has_date;
    ne->cdp_date_ticks = has_date ? ticks : 0;
    if (has_date)
    {
        int y, m, d;
        uwp_cdp_ticks_to_ymd( ticks, &y, &m, &d );
        ne->cdp_view_year = y;
        ne->cdp_view_month = m;
    }
    uwp_cdp_format_date( cdp, fmt, ARRAY_SIZE(fmt) );
    uwp_elem_set_text( cdp, fmt );
    TRACE( "uwp_cdp_set_date(%s): has=%d ticks=%I64d -> %s (fire=%d)\n",
           debugstr_w(cdp->name), (int)has_date, ticks, debugstr_w(fmt), (int)fire_event );

    if (fire_event && (old_has != has_date || old_ticks != ne->cdp_date_ticks) &&
        UWP_EV_CNT( cdp, cdp_date_changed_reg ) > 0)
    {
        struct uwp_cdp_args *args = calloc( 1, sizeof(*args) );
        if (args)
        {
            IInspectable *sender = cdp->outer ? cdp->outer : &cdp->IInspectable_iface;
            uwp_cdp_args_init( args );
            args->new_date = has_date ? uwp_box_datetime_ref( ticks ) : NULL;
            args->old_date = old_has ? uwp_box_datetime_ref( old_ticks ) : NULL;
            uwp_fire_event_registry( &cdp->events->cdp_date_changed_reg, sender,
                                     &args->IInspectable_iface, "CalendarDatePicker::DateChanged" );
            IInspectable_Release( &args->IInspectable_iface );
        }
    }
    uwp_invalidate_window();
}

static HRESULT WINAPI uwp_cdp_get_Date( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (!out) return E_POINTER;
    if (impl && impl->nav && impl->nav->cdp_has_date)
        *out = uwp_box_datetime_ref( impl->nav->cdp_date_ticks );
    else
        *out = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_put_Date( void *iface, void *val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    INT64 ticks = 0;
    if (!impl) return S_OK;
    if (!val)
        uwp_cdp_set_date( impl, 0, FALSE, TRUE );
    else if (uwp_unbox_datetime_ref( (IInspectable *)val, &ticks ))
        uwp_cdp_set_date( impl, ticks, TRUE, TRUE );
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_get_IsCalendarOpen( void *iface, boolean *val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (val) *val = impl ? (boolean)impl->is_dropdown_open : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_put_IsCalendarOpen( void *iface, boolean val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (impl) uwp_cdp_set_open( impl, val != 0 );
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_get_DateFormat( void *iface, HSTRING *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    const WCHAR *s = (impl && impl->nav) ? impl->nav->cdp_date_format : L"";
    return out ? WindowsCreateString( s, wcslen(s), out ) : E_POINTER;
}
static HRESULT WINAPI uwp_cdp_put_DateFormat( void *iface, HSTRING val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    struct uwp_nav_ext *ne = uwp_elem_ensure_nav( impl );
    const WCHAR *s = val ? WindowsGetStringRawBuffer( val, NULL ) : L"";
    if (ne && s) lstrcpynW( ne->cdp_date_format, s, ARRAY_SIZE(ne->cdp_date_format) );
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_get_PlaceholderText( void *iface, HSTRING *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    const WCHAR *s = (impl && impl->nav) ? impl->nav->cdp_placeholder : L"";
    return out ? WindowsCreateString( s, wcslen(s), out ) : E_POINTER;
}
static HRESULT WINAPI uwp_cdp_put_PlaceholderText( void *iface, HSTRING val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    struct uwp_nav_ext *ne = uwp_elem_ensure_nav( impl );
    const WCHAR *s = val ? WindowsGetStringRawBuffer( val, NULL ) : L"";
    if (ne && s)
    {
        lstrcpynW( ne->cdp_placeholder, s, ARRAY_SIZE(ne->cdp_placeholder) );
        if (!ne->cdp_has_date && s[0]) uwp_elem_set_text( impl, s );
        uwp_invalidate_window();
    }
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_get_Header( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (!out) return E_POINTER;
    if (impl && impl->nav && impl->nav->cdp_header[0])
        *out = box_string_value( impl->nav->cdp_header );
    else
        *out = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_put_Header( void *iface, void *val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    struct uwp_nav_ext *ne = uwp_elem_ensure_nav( impl );
    WCHAR buf[128] = {0};
    if (ne && val && uwp_unbox_string( (IInspectable *)val, buf, ARRAY_SIZE(buf) ))
    {
        lstrcpynW( ne->cdp_header, buf, ARRAY_SIZE(ne->cdp_header) );
        g_layout_dirty = TRUE;
        uwp_invalidate_window();
    }
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_get_MinDate( void *iface, INT64 *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (out) *out = (impl && impl->nav && impl->nav->cdp_min_ticks) ? impl->nav->cdp_min_ticks : 0;
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_put_MinDate( void *iface, INT64 val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    struct uwp_nav_ext *ne = uwp_elem_ensure_nav( impl );
    if (ne) ne->cdp_min_ticks = val;
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_get_MaxDate( void *iface, INT64 *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (out) *out = (impl && impl->nav && impl->nav->cdp_max_ticks) ? impl->nav->cdp_max_ticks : 2650467743990000000LL;
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_put_MaxDate( void *iface, INT64 val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    struct uwp_nav_ext *ne = uwp_elem_ensure_nav( impl );
    if (ne) ne->cdp_max_ticks = val;
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_get_BoolTrue( void *iface, boolean *val )
{
    if (val) *val = TRUE;
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_get_IntZero( void *iface, INT32 *val )
{
    if (val) *val = 0;
    return S_OK;
}
static HRESULT WINAPI uwp_cdp_get_CalendarId( void *iface, HSTRING *out )
{
    return out ? WindowsCreateString( L"GregorianCalendar", 17, out ) : E_POINTER;
}
static HRESULT WINAPI uwp_cdp_get_EmptyStr( void *iface, HSTRING *out )
{
    return out ? WindowsCreateString( L"", 0, out ) : E_POINTER;
}
static HRESULT WINAPI uwp_cdp_add_DateChanged( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    struct uwp_event_bag *ev;
    if (!impl || !handler) { if (tok) tok->value = 1; return S_OK; }
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    TRACE( "ICalendarDatePicker::add_DateChanged(%p) on %s\n", handler, debugstr_w(impl->name) );
    return xaml_event_registry_add( &ev->cdp_date_changed_reg, handler, tok );
}
static HRESULT WINAPI uwp_cdp_remove_DateChanged( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->cdp_date_changed_reg, tok );
}
static HRESULT WINAPI uwp_cdp_SetDisplayDate( void *iface, INT64 ticks )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface );
    struct uwp_nav_ext *ne = uwp_elem_ensure_nav( impl );
    if (ne && ticks > 0)
    {
        int y, m, d;
        uwp_cdp_ticks_to_ymd( ticks, &y, &m, &d );
        ne->cdp_view_year = y;
        ne->cdp_view_month = m;
    }
    return S_OK;
}
#define CDP_SLOT_PROBE(N) \
static HRESULT WINAPI uwp_cdp_slot_##N( void *iface, void *a1, void *a2 ) \
{ \
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IComboBox_iface ); \
    TRACE( "ICalendarDatePicker::slot[%d] on %s a1=%p a2=%p\n", N, impl ? debugstr_w(impl->name) : "?", a1, a2 ); \
    if ((N) == 48 && impl && a1) \
    { \
        struct uwp_event_bag *ev = uwp_elem_ensure_events( impl ); \
        if (ev) return xaml_event_registry_add( &ev->cdp_date_changed_reg, a1, (EventRegistrationToken *)a2 ); \
    } \
    return S_OK; \
}
CDP_SLOT_PROBE(48)
CDP_SLOT_PROBE(49)
CDP_SLOT_PROBE(50)
CDP_SLOT_PROBE(51)
CDP_SLOT_PROBE(52)
CDP_SLOT_PROBE(53)
CDP_SLOT_PROBE(54)
CDP_SLOT_PROBE(55)
CDP_SLOT_PROBE(56)
CDP_SLOT_PROBE(57)
CDP_SLOT_PROBE(58)
CDP_SLOT_PROBE(59)
CDP_SLOT_PROBE(60)
CDP_SLOT_PROBE(61)
CDP_SLOT_PROBE(62)
CDP_SLOT_PROBE(63)

const void *uwp_cdp_vtbl[64] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_cdp_get_Date,
    [7] = uwp_cdp_put_Date,
    [8] = uwp_cdp_get_IsCalendarOpen,
    [9] = uwp_cdp_put_IsCalendarOpen,
    [10] = uwp_cdp_get_DateFormat,
    [11] = uwp_cdp_put_DateFormat,
    [12] = uwp_cdp_get_PlaceholderText,
    [13] = uwp_cdp_put_PlaceholderText,
    [14] = uwp_cdp_get_Header,
    [15] = uwp_cdp_put_Header,
    [16] = uwp_pivot_get_NullOut,        /* get_HeaderTemplate */
    [17] = uwp_generic_noop,             /* put_HeaderTemplate */
    [18] = uwp_pivot_get_NullOut,        /* get_CalendarViewStyle */
    [19] = uwp_generic_noop,             /* put_CalendarViewStyle */
    [20] = uwp_cdp_get_MinDate,
    [21] = uwp_cdp_put_MinDate,
    [22] = uwp_cdp_get_MaxDate,
    [23] = uwp_cdp_put_MaxDate,
    [24] = uwp_cdp_get_BoolTrue,         /* get_IsTodayHighlighted */
    [25] = uwp_generic_noop,             /* put_IsTodayHighlighted */
    [26] = uwp_cdp_get_IntZero,          /* get_DisplayMode */
    [27] = uwp_generic_noop,             /* put_DisplayMode */
    [28] = uwp_cdp_get_IntZero,          /* get_FirstDayOfWeek */
    [29] = uwp_generic_noop,             /* put_FirstDayOfWeek */
    [30] = uwp_cdp_get_EmptyStr,         /* get_DayOfWeekFormat */
    [31] = uwp_generic_noop,             /* put_DayOfWeekFormat */
    [32] = uwp_cdp_get_CalendarId,       /* get_CalendarIdentifier */
    [33] = uwp_generic_noop,             /* put_CalendarIdentifier */
    [34] = uwp_cdp_get_BoolTrue,         /* get_IsOutOfScopeEnabled */
    [35] = uwp_generic_noop,             /* put_IsOutOfScopeEnabled */
    [36] = uwp_cdp_get_BoolTrue,         /* get_IsGroupLabelVisible */
    [37] = uwp_generic_noop,             /* put_IsGroupLabelVisible */
    [38] = uwp_cb6_add_event,            /* add_CalendarViewDayItemChanging */
    [39] = uwp_generic_noop,             /* remove_CalendarViewDayItemChanging */
    [40] = uwp_cdp_add_DateChanged,
    [41] = uwp_cdp_remove_DateChanged,
    [42] = uwp_cb_add_DropDownOpened,    /* add_Opened */
    [43] = uwp_cb_remove_DropDownOpened, /* remove_Opened */
    [44] = uwp_cb_add_DropDownClosed,    /* add_Closed */
    [45] = uwp_cb_remove_DropDownClosed, /* remove_Closed */
    [46] = uwp_cdp_SetDisplayDate,
    [47] = uwp_generic_noop,             /* SetYearDecadeDisplayDimensions */
    [48] = uwp_cdp_slot_48,
    [49] = uwp_cdp_slot_49,
    [50] = uwp_cdp_slot_50,
    [51] = uwp_cdp_slot_51,
    [52] = uwp_cdp_slot_52,
    [53] = uwp_cdp_slot_53,
    [54] = uwp_cdp_slot_54,
    [55] = uwp_cdp_slot_55,
    [56] = uwp_cdp_slot_56,
    [57] = uwp_cdp_slot_57,
    [58] = uwp_cdp_slot_58,
    [59] = uwp_cdp_slot_59,
    [60] = uwp_cdp_slot_60,
    [61] = uwp_cdp_slot_61,
    [62] = uwp_cdp_slot_62,
    [63] = uwp_cdp_slot_63,
};

HRESULT WINAPI uwp_items_ctrl_get_ItemsSource( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IItemsControl_iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->items_source : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

static void uwp_items_ctrl_append_item( struct uwp_element *impl, void *item )
{
    struct uwp_element *item_el = uwp_elem_from_any( item );
    if (item_el)
    {
        uwp_vec_Append( impl->children_coll, item );
    }
    else
    {
        IInspectable *btn_inner = NULL;
        IInspectable *tmpl = NULL;
        IInspectable *sel = impl->item_template_selector ? impl->item_template_selector : impl->item_template;
        if (sel)
        {
            void *dts = NULL;
            if (SUCCEEDED(IInspectable_QueryInterface( sel, &IID_IDataTemplateSelector_UWP, &dts )) && dts)
            {
                const struct abi_data_template_selector *sdts = (const struct abi_data_template_selector *)dts;
                __TRY { if (sdts->lpVtbl->SelectTemplate) sdts->lpVtbl->SelectTemplate( dts, item, &impl->IDependencyObject_iface, &tmpl ); }
                __EXCEPT_ALL { tmpl = NULL; }
                __ENDTRY;
                IUnknown_Release( (IUnknown *)dts );
            }
            if (!tmpl && SUCCEEDED(IInspectable_QueryInterface( sel, &IID_IDataTemplateSelector2_UWP, &dts )) && dts)
            {
                const struct abi_data_template_selector2 *sdts2 = (const struct abi_data_template_selector2 *)dts;
                __TRY { if (sdts2->lpVtbl->SelectTemplateForItem) sdts2->lpVtbl->SelectTemplateForItem( dts, item, &tmpl ); }
                __EXCEPT_ALL { tmpl = NULL; }
                __ENDTRY;
                IUnknown_Release( (IUnknown *)dts );
            }
        }
        if (!tmpl && impl->item_template)
        {
            tmpl = impl->item_template;
            IInspectable_AddRef( tmpl );
        }
        if (tmpl)
        {
            void *dt = NULL;
            if (SUCCEEDED(IInspectable_QueryInterface( tmpl, &IID_IDataTemplate_UWP, &dt )) && dt)
            {
                const struct abi_data_template *adt = (const struct abi_data_template *)dt;
                void *content = NULL;
                if (adt->lpVtbl->LoadContent && SUCCEEDED(adt->lpVtbl->LoadContent( dt, &content )) && content)
                {
                    struct uwp_element *cel = uwp_elem_from_any( content );
                    if (cel)
                    {
                        int d;
                        cel->parent = impl;
                        uwp_vec_Append( impl->children_coll, &cel->IInspectable_iface );
                        uwp_fe_put_DataContext( &cel->IInspectable_iface, item );
                        if (cel->outer && !cel->template_applied)
                            uwp_apply_template_force( cel );
                        for (d = 0; d < cel->defer_cnt; d++)
                            uwp_realize_deferred_entry( &cel->defer_entries[d] );
                        IUnknown_Release( (IUnknown *)content );
                        IUnknown_Release( (IUnknown *)dt );
                        IInspectable_Release( tmpl );
                        return;
                    }
                    IUnknown_Release( (IUnknown *)content );
                }
                IUnknown_Release( (IUnknown *)dt );
            }
            IInspectable_Release( tmpl );
        }
        if (SUCCEEDED(uwp_element_create( (impl->class_flags & UWP_CF_RADIO_BUTTON)
                                              ? L"Windows.UI.Xaml.Controls.ToggleButton"
                                              : L"Windows.UI.Xaml.Controls.Button",
                                          NULL, NULL, (void **)&btn_inner )) && btn_inner)
        {
            struct uwp_element *bel = uwp_elem_from_any( btn_inner );
            if (bel)
            {
                static const WCHAR *const act_props[] =
                    { L"BuyBoxProductActionText", L"ActionText", L"ButtonText", L"DisplayText",
                      L"Label", L"Title", L"Text", L"Content", L"Header", L"Name" };
                bel->parent = impl;
                bel->data_context = (IInspectable *)item;
                IInspectable_AddRef( bel->data_context );
                bel->probe_flags = 0;
                if (!(impl->class_flags & (UWP_CF_LISTVIEW | UWP_CF_GRIDVIEW)))
                {
                    bel->width = (impl->min_width > 44.0) ? impl->min_width : 44.0;
                    bel->height = (impl->min_width > 44.0) ? 40.0 : 36.0;
                }
                if (impl->min_width >= 120.0)
                {
                    bel->is_accent_style = TRUE;
                }
                else if (!(impl->class_flags & UWP_CF_RADIO_BUTTON))
                {
                    bel->has_bg = TRUE;
                    bel->bg_argb = 0xE02A2A2A;
                    bel->bg_alpha = 224;
                }
                {
                    WCHAR tmp_txt[512] = {0};
                    if (!uwp_vm_query_string_prop_depth( (IInspectable *)item, act_props, ARRAY_SIZE(act_props),
                                                         tmp_txt, ARRAY_SIZE(tmp_txt), 2 ))
                    {
                        uwp_inspectable_to_string( (IInspectable *)item, tmp_txt, ARRAY_SIZE(tmp_txt) );
                    }
                    if ((!tmp_txt[0] || uwp_wstr_chr( tmp_txt, L'.' )) && impl->min_width >= 120.0)
                        lstrcpynW( tmp_txt, L"Get", ARRAY_SIZE(tmp_txt) );
                    uwp_elem_set_text( bel, tmp_txt );
                }
                if (uwp_has_text( bel ) && impl->min_width <= 44.0 &&
                    !(impl->class_flags & (UWP_CF_LISTVIEW | UWP_CF_GRIDVIEW)))
                {
                    double tw = (double)wcslen( uwp_elem_text( bel ) ) * 8.5 + 28.0;
                    if (tw > bel->width) bel->width = tw;
                }
                uwp_vec_Append( impl->children_coll, &bel->IInspectable_iface );
            }
            IInspectable_Release( btn_inner );
        }
    }
}

static const GUID IID_BindableVectorChangedHandler_UWP =
    { 0x624cd4e1, 0xd007, 0x43b1, { 0x9c, 0x03, 0xaf, 0x4d, 0x3e, 0x62, 0x58, 0xc4 } };
static const GUID IID_NotifyCollectionChangedHandler_UWP =
    { 0xca10b37c, 0xf382, 0x4591, { 0x85, 0x57, 0x5e, 0x24, 0x96, 0x52, 0x79, 0xb0 } };
static const GUID IID_VectorChangedHandler_Obj =
    { 0xb423a801, 0xd35e, 0x56b9, { 0x81, 0x3b, 0x00, 0x88, 0x95, 0x36, 0xcb, 0x98 } };

struct uwp_obsvec_cb
{
    const void *vtbl;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    IWeakReference *weak_ctrl;
    struct winrt_obj core;
};

static const GUID *const obsvec_cb_reject_iids[] =
{
    &IID_IInspectable,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static void WINAPI obsvec_cb_destroy( struct winrt_obj *obj )
{
    struct uwp_obsvec_cb *c = CONTAINING_RECORD( obj, struct uwp_obsvec_cb, core );
    if (c->weak_ctrl) IWeakReference_Release( c->weak_ctrl );
    free( c );
}
static const struct winrt_flat_face_entry obsvec_cb_faces[] =
{
    { &IID_BindableVectorChangedHandler_UWP, offsetof( struct uwp_obsvec_cb, vtbl ) },
    { &IID_NotifyCollectionChangedHandler_UWP, offsetof( struct uwp_obsvec_cb, vtbl ) },
    { &IID_VectorChangedHandler_Obj, offsetof( struct uwp_obsvec_cb, vtbl ) },
};
static const struct winrt_type obsvec_cb_type =
{
    "Windows.UI.Xaml.Data.NotificationHandler",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, obsvec_cb_destroy,
    obsvec_cb_reject_iids, ARRAY_SIZE( obsvec_cb_reject_iids ),
    obsvec_cb_faces, ARRAY_SIZE( obsvec_cb_faces ),
};
static HRESULT WINAPI obsvec_cb_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_obsvec_cb *c = CONTAINING_RECORD( iface, struct uwp_obsvec_cb, vtbl );
    return winrt_obj_qi( &c->core, iface, iid, out );
}
static ULONG WINAPI obsvec_cb_AddRef( void *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct uwp_obsvec_cb, vtbl )->core );
}
static ULONG WINAPI obsvec_cb_Release( void *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct uwp_obsvec_cb, vtbl )->core );
}
static HRESULT WINAPI obsvec_cb_Invoke( void *iface, void *sender, void *args )
{
    struct uwp_obsvec_cb *c = iface;
    IInspectable *obj = NULL;
    if (c && c->weak_ctrl && SUCCEEDED(IWeakReference_Resolve( c->weak_ctrl, &IID_IInspectable, &obj )) && obj)
    {
        struct uwp_element *ctrl = uwp_elem_from_any( obj );
        if (ctrl && ctrl->items_source && !uwp_is_combobox( ctrl ))
        {
            uwp_items_ctrl_materialize_source( ctrl, ctrl->items_source );
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
        }
        IInspectable_Release( obj );
    }
    return S_OK;
}
static const void *g_obsvec_cb_vtbl[] = { obsvec_cb_QI, obsvec_cb_AddRef, obsvec_cb_Release, obsvec_cb_Invoke };
static void obsvec_cb_init( struct uwp_obsvec_cb *cb )
{
    cb->vtbl = g_obsvec_cb_vtbl;
    winrt_obj_init_flat_refs( &cb->core, &obsvec_cb_type, &cb->vtbl, 1 );
}

void uwp_items_ctrl_hook_source( struct uwp_element *impl, IInspectable *src )
{
    static const GUID IID_IObservableVector_Obj =
        { 0x7fd418c2, 0xe84d, 0x5217, { 0xba, 0x05, 0xcf, 0xd8, 0xb8, 0x05, 0xc3, 0xa2 } };
    struct uwp_style_anim_ext *sa;
    void *obs = NULL;
    IWeakReference *wr = NULL;
    struct uwp_obsvec_cb *cb;
    if (!impl || !src) return;
    sa = uwp_elem_ensure_style_anim( impl );
    if (!sa) return;
    if (impl->obsvec_hooked && sa->obsvec_source_obj == src) return;

    if (FAILED(IInspectable_QueryInterface( src, &IID_IBindableObservableVector_UWP, &obs )) || !obs)
        if (FAILED(IInspectable_QueryInterface( src, &IID_INotifyCollectionChanged_UWP, &obs )) || !obs)
            IInspectable_QueryInterface( src, &IID_IObservableVector_Obj, &obs );
    if (!obs) return;

    if (SUCCEEDED(impl->IWeakReferenceSource_iface.lpVtbl->GetWeakReference( &impl->IWeakReferenceSource_iface, &wr )) && wr)
    {
        cb = calloc( 1, sizeof(*cb) );
        if (cb)
        {
            const struct abi_observable_vector *ov = (const struct abi_observable_vector *)obs;
            obsvec_cb_init( cb );
            cb->weak_ctrl = wr;
            if (ov->lpVtbl->add_VectorChanged)
            {
                EventRegistrationToken tok = {0};
                __TRY
                {
                    if (SUCCEEDED(ov->lpVtbl->add_VectorChanged( obs, cb, &tok )))
                    {
                        uwp_replace_iface( &sa->obsvec_handler_obj, (IInspectable *)cb );
                        uwp_replace_iface( &sa->obsvec_source_obj, src );
                        sa->obsvec_tok = tok;
                        impl->obsvec_hooked = 1;
                    }
                }
                __EXCEPT_ALL {}
                __ENDTRY;
            }
            obsvec_cb_Release( cb );
        }
        else
            IWeakReference_Release( wr );
    }
    IUnknown_Release( (IUnknown *)obs );
}

void uwp_items_ctrl_materialize_source( struct uwp_element *impl, IInspectable *src )
{
    IInspectable *items[64];
    unsigned int count, i;

    if (!impl || !src) return;
    count = uwp_winrt_vec_snapshot( src, items, ARRAY_SIZE(items) );
    if (!count)
    {
        if (impl->children_coll) uwp_vec_Clear( impl->children_coll );
        return;
    }
    if (!impl->children_coll) uwp_vec_create( impl, &impl->children_coll );
    else uwp_vec_Clear( impl->children_coll );
    for (i = 0; i < count; i++)
    {
        uwp_items_ctrl_append_item( impl, items[i] );
        IInspectable_Release( items[i] );
    }
}

HRESULT WINAPI uwp_items_ctrl_put_ItemsSource( void *iface, void *src )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IItemsControl_iface );
    if (!impl) return S_OK;
    if (impl->items_source != (IInspectable *)src)
    {
        if (impl->items_source) IInspectable_Release( impl->items_source );
        impl->items_source = (IInspectable *)src;
        if (impl->items_source) IInspectable_AddRef( impl->items_source );
    }
    TRACE( "IItemsControl::put_ItemsSource on %s (%s) -> %p\n",
           debugstr_w(impl->class_name), debugstr_w(impl->name), src );
    if (impl->items_source && !uwp_is_combobox( impl ))
    {
        uwp_items_ctrl_hook_source( impl, impl->items_source );
        uwp_items_ctrl_materialize_source( impl, impl->items_source );
    }
    if (uwp_is_autosuggest( impl ))
    {
        unsigned int cnt = impl->items_source ? uwp_winrt_vec_count( impl->items_source ) : 0;
        impl->is_open = (cnt > 0 && impl == g_focused_textbox && uwp_has_text( impl ));
        impl->is_dropdown_open = impl->is_open;
        impl->hovered_dropdown_idx = -1;
        impl->dropdown_scroll_offset = 0;
    }
    if (uwp_is_combobox( impl ) && uwp_elem_selected_item( impl ))
        uwp_selector_set_selection( impl, -1, uwp_elem_selected_item( impl ), FALSE, FALSE );
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}

static HRESULT WINAPI uwp_items_ctrl_get_Items( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IItemsControl_iface );
    if (!out) return E_POINTER;
    if (!impl) { *out = NULL; return E_NOINTERFACE; }
    *out = &impl->IVector_iface;
    uwp_sub_AddRef( &impl->IVector_iface );
    return S_OK;
}

static HRESULT WINAPI uwp_items_ctrl_get_ItemTemplate( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IItemsControl_iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->item_template : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

static HRESULT WINAPI uwp_items_ctrl_put_ItemTemplate( void *iface, void *val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IItemsControl_iface );
    if (!impl) return S_OK;
    if (impl->item_template == (IInspectable *)val) return S_OK;
    if (impl->item_template) IInspectable_Release( impl->item_template );
    impl->item_template = (IInspectable *)val;
    if (impl->item_template) IInspectable_AddRef( impl->item_template );
    if (impl->items_source && !uwp_is_combobox( impl ))
        uwp_items_ctrl_materialize_source( impl, impl->items_source );
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}

static HRESULT WINAPI uwp_items_ctrl_get_ItemTemplateSelector( void *iface, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IItemsControl_iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->item_template_selector : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

static HRESULT WINAPI uwp_items_ctrl_put_ItemTemplateSelector( void *iface, void *val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IItemsControl_iface );
    if (!impl) return S_OK;
    if (impl->item_template_selector == (IInspectable *)val) return S_OK;
    if (impl->item_template_selector) IInspectable_Release( impl->item_template_selector );
    impl->item_template_selector = (IInspectable *)val;
    if (impl->item_template_selector) IInspectable_AddRef( impl->item_template_selector );
    TRACE( "IItemsControl::put_ItemTemplateSelector on %s (%s) -> %p\n",
           debugstr_w(impl->class_name), debugstr_w(impl->name), val );
    if (impl->items_source && !uwp_is_combobox( impl ))
        uwp_items_ctrl_materialize_source( impl, impl->items_source );
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}

static HRESULT WINAPI uwp_items_ctrl_get_DisplayMemberPath( void *iface, HSTRING *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IItemsControl_iface );
    const WCHAR *dmp = uwp_elem_display_member_path( impl );
    if (!out) return E_POINTER;
    if (dmp[0])
        return WindowsCreateString( dmp, wcslen( dmp ), out );
    *out = NULL;
    return S_OK;
}

static HRESULT WINAPI uwp_items_ctrl_put_DisplayMemberPath( void *iface, HSTRING val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IItemsControl_iface );
    const WCHAR *raw = val ? WindowsGetStringRawBuffer( val, NULL ) : NULL;
    struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
    if (nav)
        lstrcpynW( nav->display_member_path, raw ? raw : L"", ARRAY_SIZE(nav->display_member_path) );
    return S_OK;
}

const void *uwp_items_ctrl_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_items_ctrl_get_ItemsSource,
    [7] = uwp_items_ctrl_put_ItemsSource,
    [8] = uwp_items_ctrl_get_Items,
    [9] = uwp_items_ctrl_get_ItemTemplate,
    [10] = uwp_items_ctrl_put_ItemTemplate,
    [11] = uwp_items_ctrl_get_ItemTemplateSelector,
    [12] = uwp_items_ctrl_put_ItemTemplateSelector,
    [13 ... 14] = uwp_generic_noop,
    [15] = uwp_items_ctrl_get_DisplayMemberPath,
    [16] = uwp_items_ctrl_put_DisplayMemberPath,
    [17 ... 31] = uwp_generic_noop,
};

/* WinUI ItemsRepeater (IItemsRepeater {0bd894f2-edfc-5ddf-a166-2db14bbfdf35}).
 * Native WinUI NavigationView queries this face on its template parts and calls
 * put_ItemsSource (slot 7); mapping it to IPanel_iface sent slot 7 to
 * get_Background(out) and raised E_POINTER, aborting NavigationView's menu
 * source update before MenuItemsHost received any items. */
static HRESULT WINAPI uwp_ir_get_ItemsSource( void *iface, IInspectable **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (impl && impl->items_source)
    {
        *out = impl->items_source;
        IInspectable_AddRef( *out );
    }
    return S_OK;
}

static HRESULT WINAPI uwp_ir_put_ItemsSource( void *iface, IInspectable *src )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    uwp_nav_adopt_menu_selector( impl );
    uwp_replace_iface( &impl->items_source, src );
    if (src)
    {
        if (!uwp_is_combobox( impl ))
        {
            uwp_items_ctrl_hook_source( impl, src );
            uwp_items_ctrl_materialize_source( impl, src );
        }
    }
    else if (impl->children_coll)
        uwp_vec_Clear( impl->children_coll );
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}

static HRESULT WINAPI uwp_ir_get_ItemsSourceView( void *iface, IInspectable **out )
{
    if (!out) return E_POINTER;
    *out = NULL;
    return S_OK;
}

static HRESULT WINAPI uwp_ir_get_ItemTemplate( void *iface, IInspectable **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (impl && impl->item_template)
    {
        *out = impl->item_template;
        IInspectable_AddRef( *out );
    }
    return S_OK;
}

static HRESULT WINAPI uwp_ir_put_ItemTemplate( void *iface, IInspectable *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    uwp_replace_iface( &impl->item_template, val );
    if (impl->items_source && !uwp_is_combobox( impl ))
        uwp_items_ctrl_materialize_source( impl, impl->items_source );
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}

static HRESULT WINAPI uwp_ir_get_Layout( void *iface, IInspectable **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = impl ? uwp_dp_get_value_by_name( impl, L"Layout" ) : NULL;
    return S_OK;
}

static HRESULT WINAPI uwp_ir_put_Layout( void *iface, IInspectable *val )
{
    (void)iface; (void)val;
    return S_OK;
}

static HRESULT WINAPI uwp_ir_get_HorizontalCacheLength( void *iface, double *out )
{
    (void)iface;
    if (!out) return E_POINTER;
    *out = 4.0;
    return S_OK;
}
static HRESULT WINAPI uwp_ir_put_HorizontalCacheLength( void *iface, double val )
{
    (void)iface; (void)val;
    return S_OK;
}
static HRESULT WINAPI uwp_ir_get_VerticalCacheLength( void *iface, double *out )
{
    (void)iface;
    if (!out) return E_POINTER;
    *out = 4.0;
    return S_OK;
}
static HRESULT WINAPI uwp_ir_put_VerticalCacheLength( void *iface, double val )
{
    (void)iface; (void)val;
    return S_OK;
}

static HRESULT WINAPI uwp_ir_get_Background( void *iface, IInspectable **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (impl && impl->bg_brush)
    {
        *out = impl->bg_brush;
        IInspectable_AddRef( *out );
    }
    return S_OK;
}
static HRESULT WINAPI uwp_ir_put_Background( void *iface, IInspectable *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) uwp_replace_iface( &impl->bg_brush, val );
    return S_OK;
}

static HRESULT WINAPI uwp_ir_GetElementIndex( void *iface, IInspectable *item, INT32 *index )
{
    (void)iface; (void)item;
    if (index) *index = -1;
    return S_OK;
}
static HRESULT WINAPI uwp_ir_TryGetElement( void *iface, INT32 index, IInspectable **out )
{
    (void)iface; (void)index;
    if (!out) return E_POINTER;
    *out = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_ir_GetOrCreateElement( void *iface, INT32 index, IInspectable **out )
{
    (void)iface; (void)index;
    if (!out) return E_POINTER;
    *out = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_ir_add_ElementEvent( void *iface, IInspectable *handler, EventRegistrationToken *tok )
{
    (void)iface; (void)handler;
    if (tok) tok->value = 0;
    return S_OK;
}
static HRESULT WINAPI uwp_ir_remove_ElementEvent( void *iface, EventRegistrationToken tok )
{
    (void)iface; (void)tok;
    return S_OK;
}

const void *uwp_items_repeater_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_ir_get_ItemsSource,
    [7] = uwp_ir_put_ItemsSource,
    [8] = uwp_ir_get_ItemsSourceView,
    [9] = uwp_ir_get_ItemTemplate,
    [10] = uwp_ir_put_ItemTemplate,
    [11] = uwp_ir_get_Layout,
    [12] = uwp_ir_put_Layout,
    [13] = uwp_ir_get_HorizontalCacheLength,
    [14] = uwp_ir_put_HorizontalCacheLength,
    [15] = uwp_ir_get_VerticalCacheLength,
    [16] = uwp_ir_put_VerticalCacheLength,
    [17] = uwp_ir_get_Background,
    [18] = uwp_ir_put_Background,
    [19] = uwp_ir_GetElementIndex,
    [20] = uwp_ir_TryGetElement,
    [21] = uwp_ir_GetOrCreateElement,
    [22] = uwp_ir_add_ElementEvent,
    [23] = uwp_ir_remove_ElementEvent,
    [24] = uwp_ir_add_ElementEvent,
    [25] = uwp_ir_remove_ElementEvent,
    [26] = uwp_ir_add_ElementEvent,
    [27] = uwp_ir_remove_ElementEvent,
    [28 ... 31] = uwp_generic_noop,
};


static HRESULT WINAPI uwp_icm_ItemFromContainer( void *iface, void *container, void **out )
{
    struct uwp_element *cel = uwp_elem_from_any( container );
    if (!out) return E_POINTER;
    *out = NULL;
    if (cel)
    {
        *out = cel->data_context ? cel->data_context : (cel->outer ? cel->outer : &cel->IInspectable_iface);
        if (*out) IInspectable_AddRef( (IInspectable *)*out );
    }
    return S_OK;
}
static HRESULT WINAPI uwp_icm_ContainerFromItem( void *iface, void *item, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFrame2_iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (impl && item && impl->children_coll)
    {
        struct uwp_vec_view *cv = CONTAINING_RECORD( impl->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < cv->count; k++)
        {
            struct uwp_element *cel = uwp_elem_from_any( cv->items[k] );
            if (cel && (cel->data_context == (IInspectable *)item || &cel->IInspectable_iface == item ||
                        (cel->outer && cel->outer == item)))
            {
                *out = cel->outer ? cel->outer : &cel->IInspectable_iface;
                IInspectable_AddRef( (IInspectable *)*out );
                break;
            }
        }
    }
    return S_OK;
}
static HRESULT WINAPI uwp_icm_IndexFromContainer( void *iface, void *container, INT32 *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFrame2_iface );
    struct uwp_element *target = uwp_elem_from_any( container );
    if (!out) return E_POINTER;
    *out = -1;
    if (impl && target && impl->children_coll)
    {
        struct uwp_vec_view *cv = CONTAINING_RECORD( impl->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < cv->count; k++)
        {
            if (uwp_elem_from_any( cv->items[k] ) == target)
            {
                *out = (INT32)k;
                break;
            }
        }
    }
    return S_OK;
}
static HRESULT WINAPI uwp_icm_ContainerFromIndex( void *iface, INT32 index, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFrame2_iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (impl && index >= 0 && impl->children_coll)
    {
        struct uwp_vec_view *cv = CONTAINING_RECORD( impl->children_coll, struct uwp_vec_view, IInspectable_iface );
        if ((unsigned int)index < cv->count)
        {
            struct uwp_element *cel = uwp_elem_from_any( cv->items[index] );
            *out = (cel && cel->outer) ? cel->outer : cv->items[index];
            if (*out) IInspectable_AddRef( (IInspectable *)*out );
        }
    }
    return S_OK;
}
const void *uwp_icm_vtbl[12] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_icm_ItemFromContainer,
    [7] = uwp_icm_ContainerFromItem,
    [8] = uwp_icm_IndexFromContainer,
    [9] = uwp_icm_ContainerFromIndex,
    [10 ... 11] = uwp_generic_noop,
};

static const GUID IID_ICharacterReceivedRoutedEventArgs_UWP =
    { 0x7849fd82, 0x48e4, 0x444d, { 0x94, 0x19, 0x93, 0xab, 0x88, 0x92, 0xc1, 0x07 } };

struct uwp_key_args_wrap
{
    struct uwp_key_routed_args args;
    struct winrt_obj core;
};
static struct winrt_obj *uwp_key_args_core( struct uwp_key_routed_args *a )
{
    return &CONTAINING_RECORD( a, struct uwp_key_args_wrap, args )->core;
}
static void WINAPI uwp_key_args_destroy( struct winrt_obj *obj )
{
    struct uwp_key_args_wrap *w = CONTAINING_RECORD( obj, struct uwp_key_args_wrap, core );
    free( w );
}
static const struct winrt_flat_face_entry uwp_key_args_faces[] =
{
    { &IID_IKeyRoutedEventArgs_UWP, offsetof( struct uwp_key_routed_args, IInspectable_iface ) },
    { &IID_ICharacterReceivedRoutedEventArgs_UWP, offsetof( struct uwp_key_routed_args, IInspectable_iface ) },
};
static const struct winrt_type uwp_key_args_type =
{
    "Windows.UI.Xaml.Input.KeyRoutedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_key_args_destroy,
    uwp_selector_args_reject_iids, ARRAY_SIZE( uwp_selector_args_reject_iids ),
    uwp_key_args_faces, ARRAY_SIZE( uwp_key_args_faces ),
};
static HRESULT WINAPI uwp_key_args_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_key_routed_args *a = CONTAINING_RECORD( iface, struct uwp_key_routed_args, IInspectable_iface );
    HRESULT hr;
    if (!out) return E_POINTER;
    hr = winrt_obj_qi( uwp_key_args_core( a ), iface, iid, out );
    if (hr != S_OK) TRACE( "uwp_key_args_QI miss %s\n", debugstr_guid(iid) );
    return hr;
}
static ULONG WINAPI uwp_key_args_AddRef( void *iface )
{
    struct uwp_key_routed_args *a = CONTAINING_RECORD( iface, struct uwp_key_routed_args, IInspectable_iface );
    return winrt_obj_addref( uwp_key_args_core( a ) );
}
ULONG WINAPI uwp_key_args_Release( void *iface )
{
    struct uwp_key_routed_args *a = CONTAINING_RECORD( iface, struct uwp_key_routed_args, IInspectable_iface );
    return winrt_obj_release( uwp_key_args_core( a ) );
}
static HRESULT WINAPI uwp_key_args_get_Key( void *iface, UINT *out )
{
    struct uwp_key_routed_args *a = (struct uwp_key_routed_args *)iface;
    if (out) *out = a->vk;
    return S_OK;
}
static HRESULT WINAPI uwp_key_args_get_KeyStatus( void *iface, void *out )
{
    struct uwp_key_routed_args *a = (struct uwp_key_routed_args *)iface;
    if (out) memcpy( out, &a->status, sizeof(a->status) );
    return S_OK;
}
static HRESULT WINAPI uwp_key_args_get_Handled( void *iface, boolean *out )
{
    struct uwp_key_routed_args *a = (struct uwp_key_routed_args *)iface;
    if (out) *out = a->handled;
    return S_OK;
}
static HRESULT WINAPI uwp_key_args_put_Handled( void *iface, boolean val )
{
    struct uwp_key_routed_args *a = (struct uwp_key_routed_args *)iface;
    a->handled = val ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_key_args_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_key_args_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Input.KeyRoutedEventArgs", 40, name );
}
static HRESULT WINAPI uwp_key_args_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
const void *uwp_key_args_vtbl[16] =
{
    [0] = uwp_key_args_QI,
    [1] = uwp_key_args_AddRef,
    [2] = uwp_key_args_Release,
    [3] = uwp_key_args_GetIids,
    [4] = uwp_key_args_GetRuntimeClassName,
    [5] = uwp_key_args_GetTrustLevel,
    [6] = uwp_key_args_get_Key,
    [7] = uwp_key_args_get_KeyStatus,
    [8] = uwp_key_args_get_Handled,
    [9] = uwp_key_args_put_Handled,
    [10 ... 15] = uwp_generic_noop,
};
struct uwp_key_routed_args *uwp_key_args_create( void )
{
    struct uwp_key_args_wrap *w = calloc( 1, sizeof(*w) );
    if (!w) return NULL;
    w->args.IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_key_args_vtbl;
    winrt_obj_init_flat_refs( &w->core, &uwp_key_args_type, &w->args.IInspectable_iface, 1 );
    return &w->args;
}

/* Test hook (Phase B2a): allocate one of the migrated selector argument
 * objects and return its canonical slot-0 face with refs 1.  kind 0 =
 * CalendarDatePickerDateChangedEventArgs (owned1=new_date, owned2=old_date,
 * ownership transferred like the event path), 1 = observable-vector observer
 * callback (owned1=weak_ctrl owned IWeakReference ref), 2 = KeyRoutedEventArgs. */
void * WINAPI uwp_test_selector_args( long kind, void *owned1, void *owned2 )
{
    switch (kind)
    {
    case 0:
    {
        struct uwp_cdp_args *a = calloc( 1, sizeof(*a) );
        if (!a) return NULL;
        uwp_cdp_args_init( a );
        a->new_date = (IInspectable *)owned1;
        a->old_date = (IInspectable *)owned2;
        return &a->IInspectable_iface;
    }
    case 1:
    {
        struct uwp_obsvec_cb *cb = calloc( 1, sizeof(*cb) );
        if (!cb) return NULL;
        obsvec_cb_init( cb );
        cb->weak_ctrl = (IWeakReference *)owned1;
        return &cb->vtbl;
    }
    case 2:
    {
        struct uwp_key_routed_args *k = uwp_key_args_create();
        if (!k) return NULL;
        return &k->IInspectable_iface;
    }
    default:
        return NULL;
    }
}

/* Test hooks (Phase D9): observable-vector weak-callback lifetime.
 * hook_source drives uwp_items_ctrl_hook_source() on a live element; it
 * returns the borrowed callback object stored in the style-anim sidecar and
 * writes the EventRegistrationToken to *out_tok.  weak_state reports the
 * observable core fields: [0] weak_ctrl refs, [1] handler ptr, [2] source ptr,
 * [3] token value, [4] obsvec_hooked flag, [5] element ref. */
void * WINAPI uwp_test_selector_obsvec_hook( void *iface, void *src, void *out_tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa;

    if (!impl || !src) return NULL;
    uwp_items_ctrl_hook_source( impl, (IInspectable *)src );
    sa = impl->style_anim;
    if (!sa) return NULL;
    if (out_tok) *(EventRegistrationToken *)out_tok = sa->obsvec_tok;
    return sa->obsvec_handler_obj;
}
long WINAPI uwp_test_selector_weak_state( void *iface, UINT64 *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa;

    if (!out) return 0;
    memset( out, 0, 6 * sizeof(*out) );
    if (!impl) return 0;
    sa = impl->style_anim;
    out[0] = impl->weak_ctrl ? (UINT64)impl->weak_ctrl->ref : 0;
    out[1] = sa ? (UINT64)(ULONG_PTR)sa->obsvec_handler_obj : 0;
    out[2] = sa ? (UINT64)(ULONG_PTR)sa->obsvec_source_obj : 0;
    out[3] = sa ? (UINT64)sa->obsvec_tok.value : ~(UINT64)0;
    out[4] = impl->obsvec_hooked;
    out[5] = (UINT64)impl->ref;
    return 6;
}
