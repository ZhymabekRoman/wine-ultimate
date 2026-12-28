/* WinRT Windows.UI.Xaml Static Factories & Composition Preview Bridges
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <excpt.h>
#include "wine/exception.h"
#include "private.h"
#include "wine/winrt_tracker_face.h"
#include "weakreference.h"
#define WIDL_using_Windows_ApplicationModel
#define WIDL_using_Windows_Management_Deployment
#include "windows.management.deployment.h"
#define WIDL_using_Windows_UI_Composition
#include "windows.ui.composition.h"
#include "uwp_private.h"
#include "uwp_layout_render.h"
WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static HRESULT WINAPI controls_decline_tracker( struct winrt_obj *obj, REFIID iid, void **out )
{
    (void)obj; (void)iid; (void)out;
    return E_NOINTERFACE;
}

/* Exported: shared by the IFontFamilyFactory comp-act face in uwp_fonts.c
 * (slot 6 = inherited ActivateInstance, slot 7 = named CreateInstance). */
HRESULT WINAPI uwp_cf_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    struct uwp_class_factory *f = uwp_cf_from_any( iface );
    const WCHAR *cls = f ? f->class_name : L"Windows.UI.Xaml.FrameworkElement";
    TRACE( "uwp_cf_ActivateInstance(%s, %p)\n", debugstr_w(cls), instance );
    return uwp_element_create( cls, NULL, NULL, (void **)instance );
}

static HRESULT WINAPI uwp_cf_CreateInstance( void *iface, IInspectable *outer, IInspectable **inner, void **instance )
{
    struct uwp_class_factory *f = uwp_cf_from_any( iface );
    const WCHAR *cls = f ? f->class_name : L"Windows.UI.Xaml.FrameworkElement";
    /* IPropertyPathFactory::CreateInstance(HSTRING path, IPropertyPath **out)
     * and ISymbolIconFactory::CreateInstanceWithIcon(Symbol sym, ISymbolIcon **out)
     * take 2 args after iface, so the output pointer arrives in `inner`. */
    if (f && (f->factory_flags & (UWP_FF_PROP_PATH | UWP_FF_SYMBOL_ICON)))
    {
        HRESULT hr;
        TRACE( "uwp_cf_CreateInstance(%s, arg1=%p, out=%p)\n", debugstr_w(cls), outer, inner );
        hr = uwp_element_create( cls, NULL, NULL, (void **)inner );
        if (SUCCEEDED(hr) && inner && *(void **)inner && (f->factory_flags & UWP_FF_PROP_PATH) &&
            (ULONG_PTR)outer >= 0x10000)
        {
            struct uwp_element *pp_el = uwp_elem_from_any( *(void **)inner );
            UINT32 len = 0;
            const WCHAR *raw = WindowsGetStringRawBuffer( (HSTRING)outer, &len );
            if (pp_el && raw && len > 0)
                uwp_elem_set_text_n( pp_el, raw, len );
        }
        if (SUCCEEDED(hr) && inner && *(void **)inner && (f->factory_flags & UWP_FF_SYMBOL_ICON))
        {
            struct uwp_element *sym_el = uwp_elem_from_any( *(void **)inner );
            UINT_PTR code = (UINT_PTR)outer;
            if (sym_el && code >= 0xE000 && code <= 0xFFFF)
            {
                WCHAR sym = (WCHAR)code;
                uwp_elem_set_text_n( sym_el, &sym, 1 );
                uwp_elem_set_font_family( sym_el, L"Segoe MDL2 Assets" );
            }
        }
        return hr;
    }
    if ((ULONG_PTR)outer < 0x10000) outer = NULL;
    TRACE( "uwp_cf_CreateInstance(%s, outer=%p, inner=%p, inst=%p) caller=%p\n", debugstr_w(cls), outer, inner, instance, __builtin_return_address(0) );
    return uwp_element_create( cls, outer, inner, instance );
}

HRESULT WINAPI uwp_cf_dp_prop( void *iface, void **out )
{
    if (!out || (ULONG_PTR)out < 0x10000)
    {
        if (out) WARN( "uwp_cf_dp_prop: non-pointer out=%p (possible vtable slot mismatch)\n", out );
        return S_OK;
    }
    return dependency_property_create( NULL, (IDependencyProperty **)out );
}

static HRESULT uwp_cf_routed_event_slot( IDependencyProperty **slot, void **out )
{
    if (!out || (ULONG_PTR)out < 0x10000)
    {
        if (out) WARN( "uwp_cf_routed_event_slot: non-pointer out=%p (possible vtable slot mismatch)\n", out );
        return S_OK;
    }
    if (!*slot)
        uwp_element_create( L"Windows.UI.Xaml.RoutedEvent", NULL, NULL, (void **)slot );
    *out = *slot;
    if (*out) IUnknown_AddRef( (IUnknown *)*out );
    return S_OK;
}

static HRESULT WINAPI uwp_cf_scp_SetSwapChain( void *iface, void *sc )
{
    (void)iface; (void)sc;
    return S_OK;
}
static HRESULT WINAPI uwp_cf_scp_SetSwapChainHandle( void *iface, HANDLE h )
{
    (void)iface; (void)h;
    return S_OK;
}
const void *uwp_cf_scp_native_vtbl[8] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_scp_SetSwapChain,
    [4] = uwp_cf_scp_SetSwapChainHandle,
    [5 ... 7] = uwp_cf_dp_prop,
};

static IDependencyProperty *g_sel_dp_index = NULL;
static IDependencyProperty *g_sel_dp_item = NULL;
static IDependencyProperty *g_sel_dp_value = NULL;
static IDependencyProperty *g_sel_dp_value_path = NULL;
static IDependencyProperty *g_sel_dp_sync_cur = NULL;

static HRESULT uwp_get_named_singleton_dp( IDependencyProperty **slot, const WCHAR *name, void **out )
{
    if (!out || (ULONG_PTR)out < 0x10000) return S_OK;
    if (!*slot)
    {
        IDependencyProperty *dp = NULL;
        HRESULT hr = dependency_property_create( NULL, &dp );
        if (FAILED(hr) || !dp) return hr;
        xaml_dp_set_name( dp, name );
        if (InterlockedCompareExchangePointer( (void **)slot, dp, NULL ) != NULL)
            IDependencyProperty_Release( dp );
    }
    *out = *slot;
    IDependencyProperty_AddRef( *slot );
    return S_OK;
}

static HRESULT WINAPI uwp_sel_statics_SelectedIndex( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_sel_dp_index, L"SelectedIndex", out );
}
static HRESULT WINAPI uwp_sel_statics_SelectedItem( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_sel_dp_item, L"SelectedItem", out );
}
static HRESULT WINAPI uwp_sel_statics_SelectedValue( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_sel_dp_value, L"SelectedValue", out );
}
static HRESULT WINAPI uwp_sel_statics_SelectedValuePath( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_sel_dp_value_path, L"SelectedValuePath", out );
}
static HRESULT WINAPI uwp_sel_statics_IsSyncCur( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_sel_dp_sync_cur, L"IsSynchronizedWithCurrentItem", out );
}
const void *uwp_selector_statics_vtbl[16] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_sel_statics_SelectedIndex,
    [7] = uwp_sel_statics_SelectedItem,
    [8] = uwp_sel_statics_SelectedValue,
    [9] = uwp_sel_statics_SelectedValuePath,
    [10] = uwp_sel_statics_IsSyncCur,
    [11 ... 15] = uwp_cf_dp_prop,
};

static IDependencyProperty *g_bb_dp_click_mode = NULL;
static IDependencyProperty *g_bb_dp_is_ptr_over = NULL;
static IDependencyProperty *g_bb_dp_is_pressed = NULL;
static IDependencyProperty *g_bb_dp_command = NULL;
static IDependencyProperty *g_bb_dp_command_param = NULL;

static HRESULT WINAPI uwp_bb_statics_ClickMode( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_bb_dp_click_mode, L"ClickMode", out );
}
static HRESULT WINAPI uwp_bb_statics_IsPointerOver( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_bb_dp_is_ptr_over, L"IsPointerOver", out );
}
static HRESULT WINAPI uwp_bb_statics_IsPressed( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_bb_dp_is_pressed, L"IsPressed", out );
}
static HRESULT WINAPI uwp_bb_statics_Command( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_bb_dp_command, L"Command", out );
}
static HRESULT WINAPI uwp_bb_statics_CommandParameter( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_bb_dp_command_param, L"CommandParameter", out );
}
const void *uwp_buttonbase_statics_vtbl[16] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_bb_statics_ClickMode,
    [7] = uwp_bb_statics_IsPointerOver,
    [8] = uwp_bb_statics_IsPressed,
    [9] = uwp_bb_statics_Command,
    [10] = uwp_bb_statics_CommandParameter,
    [11 ... 15] = uwp_cf_dp_prop,
};

static IDependencyProperty *g_pr_dp_isactive = NULL;

static HRESULT WINAPI uwp_cf_dp_prop_slot6( void *iface, void **out )
{
    struct uwp_class_factory *f = uwp_cf_from_any( iface );
    const WCHAR *dp_name = NULL;
    HRESULT hr;
    if (!out || (ULONG_PTR)out < 0x10000)
    {
        if (out) WARN( "uwp_cf_dp_prop_slot6: non-pointer out=%p (possible vtable slot mismatch)\n", out );
        return S_OK;
    }
    if (f)
    {
        if (f->factory_flags & UWP_FF_UIELEMENT)
            return uwp_cf_routed_event_slot( &g_routed_event_other, out );
        if (f->factory_flags & UWP_FF_BUTTON)
            dp_name = L"Flyout";
        else if (f->factory_flags & UWP_FF_TOGGLE_BTN_OR_MENU)
            dp_name = L"IsChecked";
        else if (f->class_name && !wcscmp( f->class_name, L"Windows.UI.Xaml.Controls.ProgressRing" ))
            return uwp_get_named_singleton_dp( &g_pr_dp_isactive, L"IsActive", out );
    }
    hr = dependency_property_create( NULL, (IDependencyProperty **)out );
    if (SUCCEEDED(hr) && *out && dp_name)
        xaml_dp_set_name( *out, dp_name );
    return hr;
}

static HRESULT WINAPI uwp_cf_routed_event_other( void *iface, void **out )
{
    return uwp_cf_routed_event_slot( &g_routed_event_other, out );
}

static HRESULT WINAPI uwp_cf_routed_event_ptr_pressed( void *iface, void **out )
{
    return uwp_cf_routed_event_slot( &g_routed_event_ptr_pressed, out );
}

static HRESULT WINAPI uwp_cf_routed_event_ptr_released( void *iface, void **out )
{
    return uwp_cf_routed_event_slot( &g_routed_event_ptr_released, out );
}

static HRESULT WINAPI uwp_cf_routed_event_tapped( void *iface, void **out )
{
    return uwp_cf_routed_event_slot( &g_routed_event_tapped, out );
}

const void *uwp_uielement_routed_statics_vtbl[32] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6 ... 31] = uwp_cf_routed_event_other,
};

static IDependencyProperty *g_grid_dp_row = NULL;
static IDependencyProperty *g_grid_dp_col = NULL;
static IDependencyProperty *g_grid_dp_row_span = NULL;
static IDependencyProperty *g_grid_dp_col_span = NULL;

static HRESULT WINAPI uwp_grid_statics_get_RowProperty( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_grid_dp_row, L"Row", out );
}
static HRESULT WINAPI uwp_grid_statics_get_ColumnProperty( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_grid_dp_col, L"Column", out );
}
static HRESULT WINAPI uwp_grid_statics_get_RowSpanProperty( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_grid_dp_row_span, L"RowSpan", out );
}
static HRESULT WINAPI uwp_grid_statics_get_ColumnSpanProperty( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_grid_dp_col_span, L"ColumnSpan", out );
}

static HRESULT WINAPI uwp_grid_statics_GetRow( void *iface, void *elem, INT32 *out )
{
    struct uwp_element *el = uwp_elem_from_any( elem );
    if (!out) return E_POINTER;
    *out = el ? el->grid_row : 0;
    return S_OK;
}
static HRESULT WINAPI uwp_grid_statics_SetRow( void *iface, void *elem, INT32 val )
{
    struct uwp_element *el = uwp_elem_from_any( elem );
    INT32 nv = max( 0, val );
    if (el && el->grid_row != nv)
    {
        el->grid_row = nv;
        g_layout_dirty = TRUE;
        uwp_invalidate_window();
    }
    return S_OK;
}
static HRESULT WINAPI uwp_grid_statics_GetColumn( void *iface, void *elem, INT32 *out )
{
    struct uwp_element *el = uwp_elem_from_any( elem );
    if (!out) return E_POINTER;
    *out = el ? el->grid_col : 0;
    return S_OK;
}
static HRESULT WINAPI uwp_grid_statics_SetColumn( void *iface, void *elem, INT32 val )
{
    struct uwp_element *el = uwp_elem_from_any( elem );
    INT32 nv = max( 0, val );
    if (el && el->grid_col != nv)
    {
        el->grid_col = nv;
        g_layout_dirty = TRUE;
        uwp_invalidate_window();
    }
    return S_OK;
}
static HRESULT WINAPI uwp_grid_statics_GetRowSpan( void *iface, void *elem, INT32 *out )
{
    struct uwp_element *el = uwp_elem_from_any( elem );
    if (!out) return E_POINTER;
    *out = (el && el->grid_row_span > 0) ? el->grid_row_span : 1;
    return S_OK;
}
static HRESULT WINAPI uwp_grid_statics_SetRowSpan( void *iface, void *elem, INT32 val )
{
    struct uwp_element *el = uwp_elem_from_any( elem );
    INT32 nv = max( 1, val );
    if (el && el->grid_row_span != nv)
    {
        el->grid_row_span = nv;
        g_layout_dirty = TRUE;
        uwp_invalidate_window();
    }
    return S_OK;
}
static HRESULT WINAPI uwp_grid_statics_GetColumnSpan( void *iface, void *elem, INT32 *out )
{
    struct uwp_element *el = uwp_elem_from_any( elem );
    if (!out) return E_POINTER;
    *out = (el && el->grid_col_span > 0) ? el->grid_col_span : 1;
    return S_OK;
}
static HRESULT WINAPI uwp_grid_statics_SetColumnSpan( void *iface, void *elem, INT32 val )
{
    struct uwp_element *el = uwp_elem_from_any( elem );
    INT32 nv = max( 1, val );
    if (el && el->grid_col_span != nv)
    {
        el->grid_col_span = nv;
        g_layout_dirty = TRUE;
        uwp_invalidate_window();
    }
    return S_OK;
}
const void *uwp_grid_statics_vtbl[24] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_grid_statics_get_RowProperty,        /* RowProperty */
    [7] = uwp_grid_statics_GetRow,                 /* GetRow */
    [8] = uwp_grid_statics_SetRow,                 /* SetRow */
    [9] = uwp_grid_statics_get_ColumnProperty,     /* ColumnProperty */
    [10] = uwp_grid_statics_GetColumn,             /* GetColumn */
    [11] = uwp_grid_statics_SetColumn,             /* SetColumn */
    [12] = uwp_grid_statics_get_RowSpanProperty,   /* RowSpanProperty */
    [13] = uwp_grid_statics_GetRowSpan,            /* GetRowSpan */
    [14] = uwp_grid_statics_SetRowSpan,            /* SetRowSpan */
    [15] = uwp_grid_statics_get_ColumnSpanProperty,/* ColumnSpanProperty */
    [16] = uwp_grid_statics_GetColumnSpan,         /* GetColumnSpan */
    [17] = uwp_grid_statics_SetColumnSpan,         /* SetColumnSpan */
    [18 ... 23] = uwp_generic_noop,
};

const void *winui_grid_statics_vtbl[24] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_grid_statics_get_ColumnProperty,     /* ColumnProperty */
    [7] = uwp_grid_statics_get_ColumnSpanProperty, /* ColumnSpanProperty */
    [8] = uwp_grid_statics_get_RowProperty,        /* RowProperty */
    [9] = uwp_grid_statics_get_RowSpanProperty,    /* RowSpanProperty */
    [10] = uwp_grid_statics_GetColumn,     /* GetColumn */
    [11] = uwp_grid_statics_SetColumn,     /* SetColumn */
    [12] = uwp_grid_statics_GetColumnSpan, /* GetColumnSpan */
    [13] = uwp_grid_statics_SetColumnSpan, /* SetColumnSpan */
    [14] = uwp_grid_statics_GetRow,        /* GetRow */
    [15] = uwp_grid_statics_SetRow,        /* SetRow */
    [16] = uwp_grid_statics_GetRowSpan,    /* GetRowSpan */
    [17] = uwp_grid_statics_SetRowSpan,    /* SetRowSpan */
    [18 ... 23] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_fm_GetFocusedElement( void *iface, void **out )
{
    if (!out) return E_POINTER;
    *out = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_fm_TryMoveFocus( void *iface, int dir, boolean *res )
{
    if (res) *res = FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_fm_FindNextFocusableElement( void *iface, int dir, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_fm_FindNextFocusableElementWithHint( void *iface, int dir, RECT hint, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}
const void *uwp_focus_manager_statics_vtbl[16] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_fm_GetFocusedElement,
    [7] = uwp_fm_TryMoveFocus,
    [8] = uwp_fm_FindNextFocusableElement,
    [9] = uwp_fm_FindNextFocusableElementWithHint,
    [10 ... 15] = uwp_generic_noop,
};

/* IFocusManagerStatics4 ({280edc61-207a-4d7b-b98f-ce165e1b2015}) */
/* Phase D6: FocusMovementResult / IAsyncOperation<FocusMovementResult>
 * instances run their QI/refcount/destroy through winrt_object.h flat cores
 * (leading raw vtbl slots, one core trailing).  The historical QI chains did
 * not consult the combase tracker face, so the decline hook keeps that
 * contract; canonical identity maps to the leading slot 0 for both faces. */
static const GUID IID_IFocusMovementResult =
    { 0x3d6f5f61, 0x754c, 0x4399, { 0x98, 0x43, 0x7a, 0x50, 0x85, 0x31, 0xb5, 0xe0 } };
static const GUID IID_IAsyncOp_FocusMovementResult =
    { 0xc5798ff6, 0x6406, 0x5781, { 0x86, 0x41, 0x5a, 0x02, 0x80, 0x47, 0x23, 0xd8 } };
static const GUID IID_IAsyncInfo_local =
    { 0x00000036, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

struct fm_focus_result
{
    const void *lpVtbl;
    LONG ref;
    boolean succeeded;
    struct winrt_obj core;
};

static void WINAPI fm_res_destroy( struct winrt_obj *obj )
{
    struct fm_focus_result *r = CONTAINING_RECORD( obj, struct fm_focus_result, core );
    free( r );
}
static const struct winrt_flat_face_entry fm_res_faces[] =
{
    { &IID_IFocusMovementResult, offsetof( struct fm_focus_result, lpVtbl ) },
};
static const struct winrt_type fm_res_type =
{
    "Windows.UI.Xaml.Input.FocusMovementResult",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,
    fm_res_destroy,
    NULL,
    0,
    fm_res_faces,
    ARRAY_SIZE( fm_res_faces ),
};
static HRESULT WINAPI fm_res_QI( void *iface, REFIID iid, void **out )
{
    struct fm_focus_result *r = CONTAINING_RECORD( iface, struct fm_focus_result, lpVtbl );
    return winrt_obj_qi( &r->core, iface, iid, out );
}
static ULONG WINAPI fm_res_AddRef( void *iface )
{
    struct fm_focus_result *r = CONTAINING_RECORD( iface, struct fm_focus_result, lpVtbl );
    return winrt_obj_addref( &r->core );
}
static ULONG WINAPI fm_res_Release( void *iface )
{
    struct fm_focus_result *r = CONTAINING_RECORD( iface, struct fm_focus_result, lpVtbl );
    return winrt_obj_release( &r->core );
}
static HRESULT WINAPI fm_res_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI fm_res_GetRuntimeClassName( void *iface, HSTRING *n )
{ return WindowsCreateString( L"Windows.UI.Xaml.Input.FocusMovementResult", 41, n ); }
static HRESULT WINAPI fm_res_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI fm_res_get_Succeeded( void *iface, boolean *val )
{
    struct fm_focus_result *r = CONTAINING_RECORD( iface, struct fm_focus_result, lpVtbl );
    if (val) *val = r->succeeded;
    return S_OK;
}
static const void * const fm_res_vtbl[] =
{
    fm_res_QI, fm_res_AddRef, fm_res_Release, fm_res_GetIids, fm_res_GetRuntimeClassName, fm_res_GetTrustLevel,
    fm_res_get_Succeeded,
};

struct fm_async_op
{
    const void *lpVtbl_op;
    const void *lpVtbl_info;
    LONG ref;
    void *handler;
    boolean succeeded;
    struct winrt_obj core;
};

static void WINAPI fm_op_destroy( struct winrt_obj *obj )
{
    struct fm_async_op *impl = CONTAINING_RECORD( obj, struct fm_async_op, core );
    if (impl->handler) IUnknown_Release( (IUnknown *)impl->handler );
    free( impl );
}
static const struct winrt_flat_face_entry fm_op_faces[] =
{
    { &IID_IAsyncOp_FocusMovementResult, offsetof( struct fm_async_op, lpVtbl_op ) },
    { &IID_IAsyncInfo_local, offsetof( struct fm_async_op, lpVtbl_info ) },
};
static const struct winrt_type fm_op_type =
{
    "Windows.Foundation.IAsyncOperation`1<Windows.UI.Xaml.Input.FocusMovementResult>",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,
    fm_op_destroy,
    NULL,
    0,
    fm_op_faces,
    ARRAY_SIZE( fm_op_faces ),
};
static HRESULT WINAPI fm_op_QI( void *iface, REFIID iid, void **out )
{
    struct fm_async_op *impl = CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_op );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI fm_op_AddRef( void *iface )
{
    struct fm_async_op *impl = CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_op );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI fm_op_Release( void *iface )
{
    struct fm_async_op *impl = CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_op );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI fm_op_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI fm_op_GetRuntimeClassName( void *iface, HSTRING *n )
{ return WindowsCreateString( L"Windows.Foundation.IAsyncOperation`1<Windows.UI.Xaml.Input.FocusMovementResult>", 79, n ); }
static HRESULT WINAPI fm_op_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI fm_op_put_Completed( void *iface, void *handler )
{
    struct fm_async_op *impl = CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_op );
    if (impl->handler) IUnknown_Release( (IUnknown *)impl->handler );
    impl->handler = handler;
    if (handler)
    {
        const struct abi_async_op_completed_handler *ah = (const struct abi_async_op_completed_handler *)handler;
        IUnknown_AddRef( (IUnknown *)handler );
        ah->lpVtbl->Invoke( handler, &impl->lpVtbl_op, 1 );
    }
    return S_OK;
}
static HRESULT WINAPI fm_op_get_Completed( void *iface, void **out )
{
    struct fm_async_op *impl = CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_op );
    if (!out) return E_POINTER;
    *out = impl->handler;
    if (*out) IUnknown_AddRef( (IUnknown *)*out );
    return S_OK;
}
static HRESULT WINAPI fm_op_GetResults( void *iface, void **out )
{
    struct fm_async_op *impl = CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_op );
    struct fm_focus_result *res;
    if (!out) return E_POINTER;
    *out = NULL;
    res = calloc( 1, sizeof(*res) );
    if (!res) return E_OUTOFMEMORY;
    res->lpVtbl = fm_res_vtbl;
    res->ref = 1;
    res->succeeded = impl->succeeded;
    winrt_obj_init_flat_refs( &res->core, &fm_res_type, (void *)&res->lpVtbl, 1 );
    res->core.tracker_face = controls_decline_tracker;
    *out = res;
    return S_OK;
}
static HRESULT WINAPI fm_info_QI( void *iface, REFIID iid, void **out )
{
    struct fm_async_op *impl = CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_info );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI fm_info_AddRef( void *iface )
{
    struct fm_async_op *impl = CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_info );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI fm_info_Release( void *iface )
{
    struct fm_async_op *impl = CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_info );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI fm_info_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI fm_info_get_Status( void *iface, UINT32 *st ) { if (st) *st = 1; return S_OK; }
static HRESULT WINAPI fm_info_get_ErrorCode( void *iface, HRESULT *hr ) { if (hr) *hr = S_OK; return S_OK; }
static HRESULT WINAPI fm_info_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI fm_info_Close( void *iface ) { return S_OK; }
static const void * const fm_op_vtbl[] =
{
    fm_op_QI, fm_op_AddRef, fm_op_Release, fm_op_GetIids, fm_op_GetRuntimeClassName, fm_op_GetTrustLevel,
    fm_op_put_Completed, fm_op_get_Completed, fm_op_GetResults,
};
static const void * const fm_info_vtbl[] =
{
    fm_info_QI, fm_info_AddRef, fm_info_Release, fm_op_GetIids, fm_op_GetRuntimeClassName, fm_op_GetTrustLevel,
    fm_info_get_Id, fm_info_get_Status, fm_info_get_ErrorCode, fm_info_Cancel, fm_info_Close,
};
static HRESULT fm_create_async_op( boolean succeeded, void **out )
{
    struct fm_async_op *op;
    if (!out) return E_POINTER;
    *out = NULL;
    op = calloc( 1, sizeof(*op) );
    if (!op) return E_OUTOFMEMORY;
    op->lpVtbl_op = fm_op_vtbl;
    op->lpVtbl_info = fm_info_vtbl;
    op->ref = 1;
    op->succeeded = succeeded;
    winrt_obj_init_flat_refs( &op->core, &fm_op_type, (void *)&op->lpVtbl_op, 1 );
    op->core.tracker_face = controls_decline_tracker;
    *out = &op->lpVtbl_op;
    return S_OK;
}
static HRESULT WINAPI uwp_fm4_TryFocusAsync( void *iface, void *el, int focus_state, void **out )
{ return fm_create_async_op( TRUE, out ); }
static HRESULT WINAPI uwp_fm4_TryMoveFocusAsync( void *iface, int dir, void **out )
{ return fm_create_async_op( FALSE, out ); }
static HRESULT WINAPI uwp_fm4_TryMoveFocusWithOptionsAsync( void *iface, int dir, void *opts, void **out )
{ return fm_create_async_op( FALSE, out ); }
static HRESULT WINAPI uwp_fm4_FindNextElement( void *iface, int dir, void **out )
{ if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI uwp_fm4_FindNextElementWithOptions( void *iface, int dir, void *opts, void **out )
{ if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI uwp_fm4_FindFirstLast( void *iface, void *scope, void **out )
{ if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI uwp_fm4_GetFocusedElementWithRoot( void *iface, void *root, void **out )
{
    return uwp_fm_GetFocusedElement( iface, out );
}
static const void *uwp_fm4_statics_vtbl[16];
struct uwp_fm4_statics_s uwp_fm4_statics_obj = { uwp_fm4_statics_vtbl };
static const void *uwp_fm6_statics_vtbl[16];
struct uwp_fm4_statics_s uwp_fm6_statics_obj = { uwp_fm6_statics_vtbl };

static const GUID IID_IFocusManagerStatics4_UWP =
    { 0x29276e9c, 0x1c6c, 0x414a, { 0xba, 0x1c, 0x96, 0xef, 0xd5, 0x96, 0x2b, 0xcd } };
static const GUID IID_IFocusManagerStatics6_UWP =
    { 0x3546a1b6, 0x20bf, 0x5007, { 0x92, 0x9d, 0xe6, 0xd3, 0x2e, 0x16, 0xaf, 0xe4 } };
static const GUID IID_IFocusManagerStatics7_UWP =
    { 0x95d6fa97, 0xf0fc, 0x5c32, { 0xb2, 0x9d, 0x07, 0xc0, 0x4e, 0xc9, 0x66, 0xb0 } };

static struct winrt_obj uwp_fm4_core;
static struct winrt_obj uwp_fm6_core;
static const GUID *const uwp_fm4_reject_iids[] =
{
    &IID_IFocusManagerStatics6_UWP,
    &IID_IFocusManagerStatics7_UWP,
};
static const struct winrt_flat_face_entry uwp_fm4_faces[] =
{
    { &IID_IActivationFactory, 0 },
    { &IID_IFocusManagerStatics4_UWP, 0 },
};
static const struct winrt_type uwp_fm4_type =
{
    "Windows.UI.Xaml.Input.FocusManager",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    uwp_fm4_reject_iids,
    ARRAY_SIZE( uwp_fm4_reject_iids ),
    uwp_fm4_faces,
    ARRAY_SIZE( uwp_fm4_faces ),
};
static const struct winrt_flat_face_entry uwp_fm6_faces[] =
{
    { &IID_IFocusManagerStatics6_UWP, 0 },
    { &IID_IFocusManagerStatics7_UWP, 0 },
};
static const struct winrt_type uwp_fm6_type =
{
    "Windows.UI.Xaml.Input.FocusManager statics6",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    NULL,
    0,
    uwp_fm6_faces,
    ARRAY_SIZE( uwp_fm6_faces ),
};

static HRESULT WINAPI uwp_fm4_QI( void *iface, REFIID iid, void **out )
{
    HRESULT hr;

    if (!out) return E_POINTER;
    hr = winrt_obj_qi( &uwp_fm4_core, iface, iid, out );
    if (hr == E_NOINTERFACE &&
        (IsEqualGUID( iid, &IID_IFocusManagerStatics6_UWP ) ||
         IsEqualGUID( iid, &IID_IFocusManagerStatics7_UWP )))
    {
        *out = (void *)&uwp_fm6_statics_obj;
        return S_OK;
    }
    return hr;
}
static HRESULT WINAPI uwp_fm6_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IFocusManagerStatics6_UWP ) ||
        IsEqualGUID( iid, &IID_IFocusManagerStatics7_UWP ))
        return winrt_obj_qi( &uwp_fm6_core, iface, iid, out );
    /* Canonical/statics4 arms historically resolved to the fm4 object from
     * both FocusManager statics vtbls. */
    return winrt_obj_qi( &uwp_fm4_core, (void *)&uwp_fm4_statics_obj, iid, out );
}
static ULONG WINAPI uwp_fm4_AddRef( void *iface )
{
    (void)iface;
    return winrt_obj_addref( &uwp_fm4_core );
}
static ULONG WINAPI uwp_fm4_Release( void *iface )
{
    (void)iface;
    return winrt_obj_release( &uwp_fm4_core );
}
static ULONG WINAPI uwp_fm6_AddRef( void *iface )
{
    (void)iface;
    return winrt_obj_addref( &uwp_fm6_core );
}
static ULONG WINAPI uwp_fm6_Release( void *iface )
{
    (void)iface;
    return winrt_obj_release( &uwp_fm6_core );
}
static HRESULT WINAPI uwp_fm4_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI uwp_fm4_GetRuntimeClassName( void *iface, HSTRING *n )
{ return WindowsCreateString( L"Windows.UI.Xaml.Input.FocusManager", 34, n ); }
static HRESULT WINAPI uwp_fm4_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static const void *uwp_fm4_statics_vtbl[16] =
{
    [0] = uwp_fm4_QI,
    [1] = uwp_fm4_AddRef,
    [2] = uwp_fm4_Release,
    [3] = uwp_fm4_GetIids,
    [4] = uwp_fm4_GetRuntimeClassName,
    [5] = uwp_fm4_GetTrustLevel,
    [6] = uwp_fm4_TryFocusAsync,
    [7] = uwp_fm4_TryMoveFocusAsync,
    [8] = uwp_fm4_TryMoveFocusWithOptionsAsync,
    [9] = uwp_fm4_FindNextElement,
    [10] = uwp_fm4_FindNextElementWithOptions,
    [11] = uwp_fm4_FindFirstLast,
    [12] = uwp_fm4_FindFirstLast,
    [13] = uwp_fm4_GetFocusedElementWithRoot,
    [14 ... 15] = uwp_generic_noop,
};

static const void *uwp_fm6_statics_vtbl[16] =
{
    [0] = uwp_fm6_QI,
    [1] = uwp_fm6_AddRef,
    [2] = uwp_fm6_Release,
    [3] = uwp_fm4_GetIids,
    [4] = uwp_fm4_GetRuntimeClassName,
    [5] = uwp_fm4_GetTrustLevel,
    [6] = uwp_fm4_GetFocusedElementWithRoot,
    [7 ... 15] = uwp_generic_noop,
};

static IDependencyProperty *g_ui_dp_visibility = NULL;

static HRESULT WINAPI uwp_uielement_statics_Visibility( void *iface, void **out )
{
    return uwp_get_named_singleton_dp( &g_ui_dp_visibility, L"Visibility", out );
}

const void *uwp_uielement_statics_vtbl[128] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6 ... 8] = uwp_cf_routed_event_other,
    [9] = uwp_cf_routed_event_ptr_pressed,
    [10] = uwp_cf_routed_event_other,
    [11] = uwp_cf_routed_event_ptr_released,
    [12 ... 15] = uwp_cf_routed_event_other,
    [16] = uwp_cf_routed_event_tapped,
    [17 ... 24] = uwp_cf_routed_event_other,
    [25 ... 34] = uwp_cf_dp_prop,
    [35] = uwp_uielement_statics_Visibility,
    [36 ... 63] = uwp_cf_dp_prop,
    [64 ... 127] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_cf_dp_prop_slot9( void *iface, void **out )
{
    struct uwp_class_factory *f = uwp_cf_from_any( iface );
    if (f && (f->factory_flags & UWP_FF_UIELEMENT))
    {
        if (!out) return E_POINTER;
        if (!g_routed_event_ptr_pressed)
            uwp_element_create( L"Windows.UI.Xaml.RoutedEvent", NULL, NULL, (void **)&g_routed_event_ptr_pressed );
        *out = g_routed_event_ptr_pressed;
        if (*out) IUnknown_AddRef( (IUnknown *)*out );
        return S_OK;
    }
    if (!out || (ULONG_PTR)out < 0x10000)
    {
        if (out) WARN( "uwp_cf_dp_prop_slot16: non-pointer out=%p (possible vtable slot mismatch)\n", out );
        return S_OK;
    }
    return dependency_property_create( NULL, (IDependencyProperty **)out );
}

const void *uwp_cf_act_vtbl[16] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_cf_ActivateInstance,
    [7 ... 15] = uwp_cf_dp_prop,
};

/* Per-slot tracers: distinguish which vtbl slot the caller used
 * (IActivationFactory-derived factory faces put ActivateInstance at 6 and
 * CreateInstance at 7; IFactory<X>-style faces put CreateInstance at 6). */
static HRESULT WINAPI uwp_cf_CreateInstance_s6( void *iface, IInspectable *outer, IInspectable **inner, void **instance )
{
    TRACE( "uwp_cf_CreateInstance slot6 cls=%s outer=%p inner=%p inst=%p\n",
           debugstr_w( uwp_cf_from_any( iface ) ? uwp_cf_from_any( iface )->class_name : L"?" ), outer, inner, instance );
    return uwp_cf_CreateInstance( iface, outer, inner, instance );
}
static HRESULT WINAPI uwp_cf_CreateInstance_s7( void *iface, IInspectable *outer, IInspectable **inner, void **instance )
{
    TRACE( "uwp_cf_CreateInstance slot7 cls=%s outer=%p inner=%p inst=%p\n",
           debugstr_w( uwp_cf_from_any( iface ) ? uwp_cf_from_any( iface )->class_name : L"?" ), outer, inner, instance );
    return uwp_cf_CreateInstance( iface, outer, inner, instance );
}
static HRESULT WINAPI uwp_cf_CreateInstance_s8( void *iface, IInspectable *outer, IInspectable **inner, void **instance )
{
    TRACE( "uwp_cf_CreateInstance slot8 cls=%s outer=%p inner=%p inst=%p\n",
           debugstr_w( uwp_cf_from_any( iface ) ? uwp_cf_from_any( iface )->class_name : L"?" ), outer, inner, instance );
    return uwp_cf_CreateInstance( iface, outer, inner, instance );
}
static HRESULT WINAPI uwp_cf_CreateInstance_s9( void *iface, IInspectable *outer, IInspectable **inner, void **instance )
{
    TRACE( "uwp_cf_CreateInstance slot9 cls=%s outer=%p inner=%p inst=%p\n",
           debugstr_w( uwp_cf_from_any( iface ) ? uwp_cf_from_any( iface )->class_name : L"?" ), outer, inner, instance );
    return uwp_cf_CreateInstance( iface, outer, inner, instance );
}

const void *uwp_cf_comp_vtbl[64] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_cf_CreateInstance_s6,
    [7] = uwp_cf_CreateInstance_s7,
    [8] = uwp_cf_CreateInstance_s8,
    [9] = uwp_cf_CreateInstance_s9,
    [10 ... 63] = uwp_generic_noop,
};

/* Composable factory faces whose WinRT interface derives from
 * IActivationFactory (e.g. IToggleSwitchFactory {1d37147f}): the inherited
 * ActivateInstance(out instance) occupies slot 6 and CreateInstance(outer,
 * inner, instance) shifts to slot 7.  Serving CreateInstance at slot 6 for
 * these faces makes plain-instance ActivateInstance calls read the out-slot
 * as `outer` and the stale r8/r9 as inner/instance, then AddRef() through
 * caller stack garbage (camera failfast 0x1007 @4s). */
const void *uwp_cf_comp_act_vtbl[64] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_cf_ActivateInstance,
    [7] = uwp_cf_CreateInstance,
    [8 ... 63] = uwp_generic_noop,
};

static const GUID IID_ICompositor_WinUI_internal =
    { 0x51c6f7e2, 0x3a8d, 0x4e9b, { 0x9c, 0x2f, 0x7d, 0x4b, 0x1e, 0x8a, 0x6f, 0x01 } };

static HRESULT WINAPI comp_target_GetCompositorForCurrentThread( void *iface, void **out )
{
    __x_ABI_CWindows_CUI_CComposition_CICompositor *comp;
    if (!out) return E_POINTER;
    *out = NULL;
    comp = ecp_get_compositor();
    TRACE( "comp_target_GetCompositorForCurrentThread -> %p\n", comp );
    if (!comp) return E_FAIL;
    if (xaml_is_winui3() &&
        SUCCEEDED(__x_ABI_CWindows_CUI_CComposition_CICompositor_QueryInterface( comp, &IID_ICompositor_WinUI_internal, out )) &&
        *out)
        return S_OK;
    __x_ABI_CWindows_CUI_CComposition_CICompositor_AddRef( comp );
    *out = comp;
    return S_OK;
}

static struct winrt_obj comp_target_statics_core;
static const GUID *const comp_target_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry comp_target_faces[] =
{
    { &IID_IActivationFactory, 0 },
};
static const struct winrt_type comp_target_type =
{
    "Windows.UI.Xaml.Media.CompositionTarget",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    comp_target_reject_iids,
    ARRAY_SIZE( comp_target_reject_iids ),
    comp_target_faces,
    ARRAY_SIZE( comp_target_faces ),
};
static BOOL comp_target_rejects_iid( REFIID iid )
{
    return IsEqualGUID( iid, &IID_IMarshal ) ||
           IsEqualGUID( iid, &IID_IReferenceTracker_wine ) ||
           IsEqualGUID( iid, &IID_IReferenceTrackerTarget_UWP ) ||
           IsEqualGUID( iid, &IID_IReferenceTrackerTarget_UWP2 );
}
static HRESULT WINAPI comp_target_QI( void *iface, REFIID iid, void **out )
{
    HRESULT hr;

    if (!out) return E_POINTER;
    if (comp_target_rejects_iid( iid ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    TRACE( "comp_target_QI iid=%s\n", debugstr_guid( iid ) );
    hr = winrt_obj_qi( &comp_target_statics_core, iface, iid, out );
    if (hr == E_NOINTERFACE)
    {
        /* Historical catch-all: every non-rejected IID echoed the statics
         * object pointer without consulting the tracker face. */
        *out = (void *)&comp_target_statics_obj;
        return S_OK;
    }
    return hr;
}
static ULONG WINAPI comp_target_AddRef( void *iface )
{
    (void)iface;
    return winrt_obj_addref( &comp_target_statics_core );
}
static ULONG WINAPI comp_target_Release( void *iface )
{
    (void)iface;
    return winrt_obj_release( &comp_target_statics_core );
}

static const GUID IID_IRenderingEventArgs_UWP =
    { 0x5bf7d30d, 0x9748, 0x4aed, { 0x83, 0x80, 0xd7, 0x89, 0x0e, 0xb7, 0x76, 0xa0 } };

static struct winrt_obj rendering_args_core;
static const struct winrt_flat_face_entry rendering_args_faces[] =
{
    { &IID_IRenderingEventArgs_UWP, 0 },
};
static const struct winrt_type rendering_args_type =
{
    "Windows.UI.Xaml.RenderingEventArgs",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    NULL,
    0,
    rendering_args_faces,
    ARRAY_SIZE( rendering_args_faces ),
};
static HRESULT WINAPI rendering_args_QI( void *iface, REFIID iid, void **out )
{
    return winrt_obj_qi( &rendering_args_core, iface, iid, out );
}
static ULONG WINAPI rendering_args_AddRef( void *iface )
{
    (void)iface;
    return winrt_obj_addref( &rendering_args_core );
}
static ULONG WINAPI rendering_args_Release( void *iface )
{
    (void)iface;
    return winrt_obj_release( &rendering_args_core );
}
static HRESULT WINAPI rendering_args_get_RenderingTime( void *iface, INT64 *val )
{
    if (val) *val = (INT64)GetTickCount64() * 10000;
    return S_OK;
}
static const void *rendering_args_vtbl[] =
{
    rendering_args_QI, rendering_args_AddRef, rendering_args_Release, ecp_GetIids, ecp_GetRuntimeClassName, ecp_GetTrustLevel,
    rendering_args_get_RenderingTime,
};
static const void *rendering_args_obj = rendering_args_vtbl;

struct ct_rendering_entry { IInspectable *handler; INT64 token; };
static struct ct_rendering_entry *g_ct_rendering = NULL;
static int g_ct_rendering_cnt = 0;
static int g_ct_rendering_cap = 0;
static LONG g_ct_rendering_next_tok = 1;
static BOOL g_ct_in_rendering = FALSE;
static SRWLOCK g_ct_rendering_lock = SRWLOCK_INIT;

static HRESULT WINAPI comp_target_add_Rendering( void *iface, void *handler, EventRegistrationToken *tok )
{
    INT64 t = InterlockedIncrement( &g_ct_rendering_next_tok );
    if (tok) tok->value = t;
    if (handler)
    {
        AcquireSRWLockExclusive( &g_ct_rendering_lock );
        if (xaml_vec_grow( (void **)&g_ct_rendering, &g_ct_rendering_cap,
                           g_ct_rendering_cnt + 1, sizeof(*g_ct_rendering), 16 ))
        {
            TRACE( "CompositionTarget::add_Rendering handler=%p cnt=%d\n", handler, g_ct_rendering_cnt + 1 );
            g_ct_rendering[g_ct_rendering_cnt].handler = (IInspectable *)handler;
            g_ct_rendering[g_ct_rendering_cnt].token = t;
            g_ct_rendering_cnt++;
            IInspectable_AddRef( (IInspectable *)handler );
            ReleaseSRWLockExclusive( &g_ct_rendering_lock );
            uwp_invalidate_window();
            return S_OK;
        }
        ReleaseSRWLockExclusive( &g_ct_rendering_lock );
    }
    return S_OK;
}

static HRESULT WINAPI comp_target_remove_Rendering( void *iface, EventRegistrationToken tok )
{
    int i;
    IInspectable *h = NULL;
    AcquireSRWLockExclusive( &g_ct_rendering_lock );
    for (i = 0; i < g_ct_rendering_cnt; i++)
    {
        if (g_ct_rendering[i].token == tok.value)
        {
            h = g_ct_rendering[i].handler;
            g_ct_rendering[i] = g_ct_rendering[--g_ct_rendering_cnt];
            break;
        }
    }
    ReleaseSRWLockExclusive( &g_ct_rendering_lock );
    if (h) IInspectable_Release( h );
    return S_OK;
}

BOOL uwp_has_composition_target_rendering( void )
{
    int cnt;
    AcquireSRWLockShared( &g_ct_rendering_lock );
    cnt = g_ct_rendering_cnt;
    ReleaseSRWLockShared( &g_ct_rendering_lock );
    return cnt > 0;
}

void uwp_fire_composition_target_rendering( void )
{
    IInspectable **snap = NULL;
    int n = 0, i;
    if (g_ct_in_rendering) return;
    AcquireSRWLockShared( &g_ct_rendering_lock );
    if (g_ct_rendering_cnt <= 0)
    {
        ReleaseSRWLockShared( &g_ct_rendering_lock );
        return;
    }
    snap = malloc( (size_t)g_ct_rendering_cnt * sizeof(*snap) );
    if (!snap)
    {
        ReleaseSRWLockShared( &g_ct_rendering_lock );
        return;
    }
    for (i = 0; i < g_ct_rendering_cnt; i++)
    {
        if (g_ct_rendering[i].handler)
        {
            snap[n++] = g_ct_rendering[i].handler;
            IInspectable_AddRef( g_ct_rendering[i].handler );
        }
    }
    ReleaseSRWLockShared( &g_ct_rendering_lock );
    g_ct_in_rendering = TRUE;
    for (i = 0; i < n; i++)
    {
        struct xaml_event_handler *h = (struct xaml_event_handler *)snap[i];
        __TRY
        {
            HRESULT hr_r;
            TRACE( "uwp_fire_composition_target_rendering: invoking [%d/%d] h=%p\n", i, n, h );
            hr_r = h->lpVtbl->Invoke( h, NULL, (IInspectable *)&rendering_args_obj );
            TRACE( "uwp_fire_composition_target_rendering: [%d/%d] -> hr %#lx\n", i, n, hr_r );
        }
        __EXCEPT_ALL
        {
            WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() );
        }
        __ENDTRY;
        IInspectable_Release( snap[i] );
    }
    free( snap );
    g_ct_in_rendering = FALSE;
}

static const void *comp_target_statics_vtbl[16] =
{
    [0] = comp_target_QI,
    [1] = comp_target_AddRef,
    [2] = comp_target_Release,
    [3] = ecp_GetIids,
    [4] = ecp_GetRuntimeClassName,
    [5] = ecp_GetTrustLevel,
    [6] = comp_target_add_Rendering,
    [7] = comp_target_remove_Rendering,
    [8] = uwp_ui_event_add,
    [9] = uwp_generic_noop,
    [10] = uwp_ui_event_add,
    [11] = uwp_generic_noop,
    [12] = comp_target_GetCompositorForCurrentThread,
    [13 ... 15] = uwp_generic_noop,
};
const void *comp_target_statics_obj = comp_target_statics_vtbl;

IActivationFactory *xaml_get_comp_target_factory( void )
{
    return (IActivationFactory *)&comp_target_statics_obj;
}

/* Microsoft.UI.Content.ContentExternalOutputLink bridge -> PlacementVisual + IDCompositionTarget */
struct xaml_ceol
{
    const void *link_vtbl;
    const void *target_vtbl;
    struct winrt_obj core;
    __x_ABI_CWindows_CUI_CComposition_CIContainerVisual *placement_visual;
    IDCompositionVisual *placement_dcomp_vis;
};

static inline struct xaml_ceol *ceol_from_link( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_ceol, link_vtbl );
}
static inline struct xaml_ceol *ceol_from_target( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_ceol, target_vtbl );
}

static const GUID IID_IDCompositionVisual_local =
    { 0x4d93059d, 0x097b, 0x4651, { 0x9a, 0x60, 0xf0, 0xf2, 0x51, 0x16, 0xe2, 0xf3 } };
static const GUID IID_IDCompositionTarget_local =
    { 0xeacdd04c, 0x117e, 0x4e17, { 0x88, 0xf4, 0xd1, 0xb1, 0x2b, 0x0e, 0x3d, 0x89 } };
static const GUID IID_IDCompositionVisual2_local =
    { 0xe8de1639, 0x4331, 0x4b26, { 0xbc, 0x5f, 0x6a, 0x32, 0x1d, 0x34, 0x7a, 0x85 } };
static const GUID IID_IContentExternalOutputLink_WinUI3 =
    { 0x1054bf83, 0xb35b, 0x5fde, { 0x8d, 0xd7, 0xac, 0x3b, 0xb3, 0xe6, 0xce, 0x27 } };

static void ceol_destroy( struct winrt_obj *core )
{
    struct xaml_ceol *impl = CONTAINING_RECORD( core, struct xaml_ceol, core );
    if (impl->placement_dcomp_vis) IDCompositionVisual_Release( impl->placement_dcomp_vis );
    if (impl->placement_visual) __x_ABI_CWindows_CUI_CComposition_CIContainerVisual_Release( impl->placement_visual );
    free( impl );
}

static const struct winrt_flat_face_entry ceol_faces[] =
{
    { &IID_IContentExternalOutputLink_WinUI3, offsetof( struct xaml_ceol, link_vtbl ) },
    { &IID_IDCompositionTarget_local, offsetof( struct xaml_ceol, target_vtbl ) },
};
static const struct winrt_type ceol_type =
{
    "Microsoft.UI.Content.ContentExternalOutputLink",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,
    ceol_destroy,
    NULL,
    0,
    ceol_faces,
    ARRAY_SIZE( ceol_faces ),
};

static HRESULT WINAPI ceol_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct xaml_ceol *impl = ceol_from_link( iface );
    HRESULT hr;

    if (!out) return E_POINTER;
    hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr != E_NOINTERFACE) return hr;
    if ((IsEqualGUID( iid, &IID_IDCompositionVisual_local ) ||
         IsEqualGUID( iid, &IID_IDCompositionVisual2_local )) && impl->placement_dcomp_vis)
    {
        hr = IDCompositionVisual_QueryInterface( impl->placement_dcomp_vis, iid, out );
        TRACE( "ceol_QueryInterface -> IDCompositionVisual %p hr=%#lx\n", *out, hr );
        return hr;
    }
    TRACE( "ceol_QueryInterface unsupported iid %s\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI ceol_AddRef( void *iface )
{
    return winrt_obj_addref( &ceol_from_link( iface )->core );
}
static ULONG WINAPI ceol_Release( void *iface )
{
    struct xaml_ceol *impl = ceol_from_link( iface );
    ULONG r = winrt_obj_release( &impl->core );
    TRACE( "ceol_nd_Release obj=%p ref=%lu\n", impl, r );
    return r;
}
static HRESULT WINAPI ceol_get_PlacementVisual( void *iface, void **out )
{
    struct xaml_ceol *impl = ceol_from_link( iface );
    if (!out) return E_POINTER;
    *out = impl->placement_visual;
    if (impl->placement_visual)
        __x_ABI_CWindows_CUI_CComposition_CIContainerVisual_AddRef( impl->placement_visual );
    TRACE( "ceol_get_PlacementVisual -> %p\n", *out );
    return S_OK;
}
static HRESULT WINAPI ceol_target_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct xaml_ceol *impl = ceol_from_target( iface );
    return ceol_QueryInterface( &impl->link_vtbl, iid, out );
}
static ULONG WINAPI ceol_target_AddRef( void *iface )
{
    return winrt_obj_addref( &ceol_from_target( iface )->core );
}
static ULONG WINAPI ceol_target_Release( void *iface )
{
    return winrt_obj_release( &ceol_from_target( iface )->core );
}
static HRESULT WINAPI ceol_target_SetRoot( void *iface, IDCompositionVisual *visual )
{
    struct xaml_ceol *impl = ceol_from_target( iface );
    HRESULT hr = S_OK;
    TRACE( "ceol_target_SetRoot(impl=%p, visual=%p, placement_dcomp_vis=%p)\n", impl, visual, impl->placement_dcomp_vis );
    if (impl->placement_dcomp_vis)
    {
        IDCompositionVisual_RemoveAllVisuals( impl->placement_dcomp_vis );
        if (visual)
            hr = IDCompositionVisual_AddVisual( impl->placement_dcomp_vis, visual, TRUE, NULL );
        xaml_dcomp_commit();
    }
    return hr;
}

static const void *ceol_link_vtbl[24] =
{
    [0] = ceol_QueryInterface,
    [1] = ceol_AddRef,
    [2] = ceol_Release,
    [3] = ecp_GetIids,
    [4] = ecp_GetRuntimeClassName,
    [5] = ecp_GetTrustLevel,
    [6 ... 12] = uwp_generic_noop,
    [13] = ceol_get_PlacementVisual,
    [14 ... 23] = uwp_generic_noop,
};
static const void *ceol_target_vtbl[4] =
{
    [0] = ceol_target_QueryInterface,
    [1] = ceol_target_AddRef,
    [2] = ceol_target_Release,
    [3] = ceol_target_SetRoot,
};

static HRESULT WINAPI ceol_statics_Create( void *iface, void *compositor_arg, void **out )
{
    __x_ABI_CWindows_CUI_CComposition_CICompositor *comp = ecp_get_compositor();
    struct xaml_ceol *impl;
    HRESULT hr;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!comp) return E_FAIL;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->link_vtbl = ceol_link_vtbl;
    impl->target_vtbl = ceol_target_vtbl;
    winrt_obj_init_flat( &impl->core, &ceol_type, (void *)&impl->link_vtbl );
    impl->core.tracker_face = controls_decline_tracker;
    hr = __x_ABI_CWindows_CUI_CComposition_CICompositor_CreateContainerVisual( comp, &impl->placement_visual );
    if (FAILED(hr) || !impl->placement_visual)
    {
        free( impl );
        return FAILED(hr) ? hr : E_FAIL;
    }
    __x_ABI_CWindows_CUI_CComposition_CIContainerVisual_QueryInterface(
        impl->placement_visual, &IID_IDCompositionVisual_local, (void **)&impl->placement_dcomp_vis );
    TRACE( "ceol_statics_Create -> %p (placement_visual=%p, dcomp_vis=%p)\n",
         impl, impl->placement_visual, impl->placement_dcomp_vis );
    *out = &impl->link_vtbl;
    return S_OK;
}

static struct winrt_obj ceol_statics_core;
static const GUID *const ceol_statics_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry ceol_statics_faces[] =
{
    { &IID_IActivationFactory, 0 },
};
static const struct winrt_type ceol_statics_type =
{
    "Microsoft.UI.Content.ContentExternalOutputLink statics",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    ceol_statics_reject_iids,
    ARRAY_SIZE( ceol_statics_reject_iids ),
    ceol_statics_faces,
    ARRAY_SIZE( ceol_statics_faces ),
};
static BOOL ceol_statics_rejects_iid( REFIID iid )
{
    return IsEqualGUID( iid, &IID_IMarshal ) ||
           IsEqualGUID( iid, &IID_IReferenceTracker_wine ) ||
           IsEqualGUID( iid, &IID_IReferenceTrackerTarget_UWP ) ||
           IsEqualGUID( iid, &IID_IReferenceTrackerTarget_UWP2 );
}
static const void *ceol_statics_obj;
static HRESULT WINAPI ceol_statics_QI( void *iface, REFIID iid, void **out )
{
    HRESULT hr;

    if (!out) return E_POINTER;
    if (ceol_statics_rejects_iid( iid ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    hr = winrt_obj_qi( &ceol_statics_core, iface, iid, out );
    if (hr == E_NOINTERFACE)
    {
        *out = (void *)&ceol_statics_obj;
        return S_OK;
    }
    return hr;
}
static ULONG WINAPI ceol_statics_AddRef( void *iface )
{
    (void)iface;
    return winrt_obj_addref( &ceol_statics_core );
}
static ULONG WINAPI ceol_statics_Release( void *iface )
{
    (void)iface;
    return winrt_obj_release( &ceol_statics_core );
}
static const void *ceol_statics_vtbl[8] =
{
    [0] = ceol_statics_QI,
    [1] = ceol_statics_AddRef,
    [2] = ceol_statics_Release,
    [3] = ecp_GetIids,
    [4] = ecp_GetRuntimeClassName,
    [5] = ecp_GetTrustLevel,
    [6] = ceol_statics_Create,
    [7] = uwp_generic_noop,
};
static const void *ceol_statics_obj = ceol_statics_vtbl;

IActivationFactory *xaml_get_ceol_factory( void )
{
    return (IActivationFactory *)&ceol_statics_obj;
}

static HRESULT WINAPI binding_ops_SetBinding( void *iface, void *target, void *dp, void *binding )
{
    struct uwp_element *tel = uwp_elem_from_any( target );
    struct uwp_element *bel = uwp_elem_from_any( binding );
    TRACE( "binding_ops_SetBinding(target=%p, dp=%p, binding=%p)\n", target, dp, binding );
    uwp_apply_binding( tel, dp, bel );
    return S_OK;
}
const void *binding_ops_statics_vtbl[8] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = binding_ops_SetBinding,
    [7] = uwp_generic_noop,
};

static HRESULT WINAPI thickness_helper_FromLengths( void *iface, double left, double top, double right, double bottom, double *out )
{
    if (!out) return E_POINTER;
    out[0] = left;
    out[1] = top;
    out[2] = right;
    out[3] = bottom;
    return S_OK;
}
static HRESULT WINAPI thickness_helper_FromUniformLength( void *iface, double uniform, double *out )
{
    if (!out) return E_POINTER;
    out[0] = out[1] = out[2] = out[3] = uniform;
    return S_OK;
}
const void *thickness_helper_statics_vtbl[8] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = thickness_helper_FromLengths,
    [7] = thickness_helper_FromUniformLength,
};

static HRESULT WINAPI xaml_markup_helper_UnloadObject( void *iface, void *element )
{
    struct uwp_element *el = uwp_elem_from_any( element );
    if (el)
    {
        el->visibility = 1; /* Collapsed */
        el->has_bounds = FALSE;
        g_layout_dirty = TRUE;
        uwp_invalidate_window();
    }
    return S_OK;
}
const void *xaml_markup_helper_statics_vtbl[16] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = xaml_markup_helper_UnloadObject,
    [7 ... 15] = uwp_generic_noop,
};

const void *uwp_cf_statics_vtbl[64] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_cf_dp_prop_slot6,
    [7 ... 8] = uwp_generic_noop,
    [9] = uwp_cf_dp_prop_slot9,
    [10 ... 11] = uwp_generic_noop,
    [12] = uwp_cf_dp_prop,
    [13 ... 14] = uwp_generic_noop,
    [15] = uwp_cf_dp_prop,
    [16 ... 17] = uwp_generic_noop,
    [18] = uwp_cf_dp_prop,
    [19 ... 20] = uwp_generic_noop,
    [21] = uwp_cf_dp_prop,
    [22 ... 23] = uwp_generic_noop,
    [24] = uwp_cf_dp_prop,
    [25 ... 26] = uwp_generic_noop,
    [27] = uwp_cf_dp_prop,
    [28 ... 29] = uwp_generic_noop,
    [30] = uwp_cf_dp_prop,
    [31 ... 32] = uwp_generic_noop,
    [33] = uwp_cf_dp_prop,
    [34 ... 35] = uwp_generic_noop,
    [36] = uwp_cf_dp_prop,
    [37 ... 38] = uwp_generic_noop,
    [39] = uwp_cf_dp_prop,
    [40 ... 41] = uwp_generic_noop,
    [42] = uwp_cf_dp_prop,
    [43 ... 44] = uwp_generic_noop,
    [45] = uwp_cf_dp_prop,
    [46 ... 63] = uwp_generic_noop,
};

static IDependencyProperty *g_ctrl_dp_isenabled = NULL;

static HRESULT WINAPI uwp_dp_statics_slot14( void *iface, void **out )
{
    struct uwp_class_factory *f = uwp_cf_from_any( iface );
    if (f && f->class_name && !wcscmp( f->class_name, L"Windows.UI.Xaml.Controls.Control" ))
        return uwp_get_named_singleton_dp( &g_ctrl_dp_isenabled, L"IsEnabled", out );
    return uwp_cf_dp_prop( iface, out );
}

const void *uwp_dp_statics_vtbl[32] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_cf_dp_prop_slot6,
    [7 ... 13] = uwp_cf_dp_prop,
    [14] = uwp_dp_statics_slot14,
    [15 ... 31] = uwp_cf_dp_prop,
};

/* VisualStateManagerStatics (slot 6 = GoToState(Control, HSTRING, bool, bool*), slot 7 = GetVisualStateGroups) */
static HRESULT WINAPI scb_factory_CreateInstanceWithColor( void *iface, Color color, void **out )
{
    HRESULT hr;
    if (!out) return E_POINTER;
    hr = uwp_element_create( L"Windows.UI.Xaml.Media.SolidColorBrush", NULL, NULL, out );
    if (SUCCEEDED(hr) && *out)
    {
        struct uwp_element *el = uwp_elem_from_any( *out );
        if (el)
        {
            struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( el );
            if (sa)
            {
                sa->brush_argb = ((UINT32)color.A << 24) | ((UINT32)color.R << 16) | ((UINT32)color.G << 8) | color.B;
                sa->has_brush_argb = TRUE;
                sa->brush_opacity = 1.0;
            }
        }
    }
    return hr;
}
/* Phase A4b: scb_factory_obj runs its class factory faces through a
 * winrt_object.h flat core, mirroring the Phase-A4a dp_cf_* wrappers.  The
 * copied act/compose/statics vtbls keep the historical per-class callback
 * slots; the core serves canonical/IActivationFactory/IAgileObject and falls
 * back to the central uwp_cf_QI for class-specific faces, tracker arms,
 * IMarshal FTM and unknown IIDs. */
static struct winrt_obj scb_factory_core;
static const GUID *const sc_cf_factory_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry sc_cf_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct uwp_class_factory, IActivationFactory_iface ) },
};
static const struct winrt_type sc_cf_factory_type =
{
    "Windows.UI.Xaml.Media.SolidColorBrush",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    sc_cf_factory_reject_iids,
    ARRAY_SIZE( sc_cf_factory_reject_iids ),
    sc_cf_factory_faces,
    ARRAY_SIZE( sc_cf_factory_faces ),
};

static HRESULT WINAPI sc_cf_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    HRESULT hr;

    if (!out) return E_POINTER;
    if (uwp_cf_from_any( iface ) != &scb_factory_obj)
        return uwp_cf_QI( iface, iid, out );
    hr = winrt_obj_qi( &scb_factory_core, iface, iid, out );
    if (hr != E_NOINTERFACE) return hr;
    return uwp_cf_QI( iface, iid, out );
}
static ULONG WINAPI sc_cf_AddRef( IActivationFactory *iface )
{
    if (uwp_cf_from_any( iface ) != &scb_factory_obj) return uwp_cf_AddRef( iface );
    return winrt_obj_addref( &scb_factory_core );
}
static ULONG WINAPI sc_cf_Release( IActivationFactory *iface )
{
    if (uwp_cf_from_any( iface ) != &scb_factory_obj) return uwp_cf_Release( iface );
    return winrt_obj_release( &scb_factory_core );
}
static HRESULT WINAPI sc_cf_GetIids( IActivationFactory *iface, ULONG *cnt, IID **iids )
{
    if (cnt) *cnt = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI sc_cf_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    struct uwp_class_factory *f = uwp_cf_from_any( iface );
    const WCHAR *cls = f ? f->class_name : L"Windows.UI.Xaml.FrameworkElement";
    return WindowsCreateString( cls, wcslen(cls), name );
}
static HRESULT WINAPI sc_cf_GetTrustLevel( IActivationFactory *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}

static const void *sc_cf_act_vtbl[16];
static const void *sc_cf_comp_vtbl[64];
static const void *sc_cf_statics_vtbl[64];

struct uwp_class_factory scb_factory_obj =
    { {(const struct IActivationFactoryVtbl *)sc_cf_act_vtbl}, {(const struct IInspectableVtbl *)sc_cf_comp_vtbl}, { NULL }, {(const struct IInspectableVtbl *)sc_cf_statics_vtbl}, L"Windows.UI.Xaml.Media.SolidColorBrush", { NULL } };

static HRESULT WINAPI uwp_input_scope_get_Names( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    if (!impl) { *out = NULL; return E_NOINTERFACE; }
    *out = &impl->IVector_iface;
    uwp_sub_AddRef( (IInspectable *)*out );
    return S_OK;
}

const void *uwp_input_scope_vtbl[12] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_input_scope_get_Names,
    [7 ... 11] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_input_scope_name_get_NameValue( void *iface, INT32 *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = impl ? impl->input_scope_name_value : 0;
    return S_OK;
}

static HRESULT WINAPI uwp_input_scope_name_put_NameValue( void *iface, INT32 val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) impl->input_scope_name_value = val;
    return S_OK;
}

const void *uwp_input_scope_name_vtbl[12] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_input_scope_name_get_NameValue,
    [7] = uwp_input_scope_name_put_NameValue,
    [8 ... 11] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_isn_factory_CreateInstance( void *iface, INT32 name_value, void **out )
{
    HRESULT hr;
    if (!out) return E_POINTER;
    *out = NULL;
    hr = uwp_element_create( L"Windows.UI.Xaml.Input.InputScopeName", NULL, NULL, out );
    if (SUCCEEDED(hr) && *out)
    {
        struct uwp_element *el = uwp_elem_from_any( *out );
        if (el) el->input_scope_name_value = name_value;
    }
    return hr;
}

const void *uwp_input_scope_name_factory_vtbl[16] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_isn_factory_CreateInstance,
    [7 ... 15] = uwp_generic_noop,
};

/* Phase A4b: initialize the controls statics helper cores and the copied
 * class factory act/compose/statics vtbls for scb_factory_obj. */
void uwp_statics_controls_objects_init( void )
{
    size_t i;

    memcpy( sc_cf_act_vtbl, uwp_cf_act_vtbl, sizeof(sc_cf_act_vtbl) );
    sc_cf_act_vtbl[0] = sc_cf_QI;
    sc_cf_act_vtbl[1] = sc_cf_AddRef;
    sc_cf_act_vtbl[2] = sc_cf_Release;
    sc_cf_act_vtbl[3] = sc_cf_GetIids;
    sc_cf_act_vtbl[4] = sc_cf_GetRuntimeClassName;
    sc_cf_act_vtbl[5] = sc_cf_GetTrustLevel;

    memcpy( sc_cf_comp_vtbl, uwp_cf_comp_vtbl, sizeof(sc_cf_comp_vtbl) );
    sc_cf_comp_vtbl[0] = sc_cf_QI;
    sc_cf_comp_vtbl[1] = sc_cf_AddRef;
    sc_cf_comp_vtbl[2] = sc_cf_Release;
    sc_cf_comp_vtbl[3] = sc_cf_GetIids;
    sc_cf_comp_vtbl[4] = sc_cf_GetRuntimeClassName;
    sc_cf_comp_vtbl[5] = sc_cf_GetTrustLevel;
    for (i = 7; i < ARRAY_SIZE(sc_cf_comp_vtbl); i++)
        sc_cf_comp_vtbl[i] = uwp_generic_noop;
    sc_cf_comp_vtbl[6] = scb_factory_CreateInstanceWithColor;

    memcpy( sc_cf_statics_vtbl, uwp_cf_statics_vtbl, sizeof(sc_cf_statics_vtbl) );
    sc_cf_statics_vtbl[0] = sc_cf_QI;
    sc_cf_statics_vtbl[1] = sc_cf_AddRef;
    sc_cf_statics_vtbl[2] = sc_cf_Release;
    sc_cf_statics_vtbl[3] = sc_cf_GetIids;
    sc_cf_statics_vtbl[4] = sc_cf_GetRuntimeClassName;
    sc_cf_statics_vtbl[5] = sc_cf_GetTrustLevel;

    winrt_obj_init_flat_refs( &uwp_fm4_core, &uwp_fm4_type,
                              (void *)&uwp_fm4_statics_obj, 1 );
    uwp_fm4_core.tracker_face = controls_decline_tracker;
    winrt_obj_init_flat_refs( &uwp_fm6_core, &uwp_fm6_type,
                              (void *)&uwp_fm6_statics_obj, 1 );
    uwp_fm6_core.tracker_face = controls_decline_tracker;

    winrt_obj_init_flat_refs( &rendering_args_core, &rendering_args_type,
                              (void *)&rendering_args_obj, 1 );
    rendering_args_core.tracker_face = controls_decline_tracker;

    winrt_obj_init_flat_refs( &comp_target_statics_core, &comp_target_type,
                              (void *)&comp_target_statics_obj, 1 );
    comp_target_statics_core.tracker_face = controls_decline_tracker;

    winrt_obj_init_flat_refs( &ceol_statics_core, &ceol_statics_type,
                              (void *)&ceol_statics_obj, 1 );
    ceol_statics_core.tracker_face = controls_decline_tracker;

    winrt_obj_init_flat_refs( &scb_factory_core, &sc_cf_factory_type,
                              (void *)&scb_factory_obj.IActivationFactory_iface, 1 );
}

void * WINAPI uwp_test_statics_controls_object( UINT32 kind )
{
    switch (kind)
    {
    case 0: return (void *)&uwp_fm4_statics_obj;
    case 1: return (void *)&uwp_fm6_statics_obj;
    case 2: return (void *)&rendering_args_obj;
    case 3: return (void *)&comp_target_statics_obj;
    case 4: return (void *)&ceol_statics_obj;
    case 5: return (void *)&scb_factory_obj.IActivationFactory_iface;
    default: return NULL;
    }
}

HRESULT WINAPI uwp_test_ceol_instance( void **out )
{
    return ceol_statics_Create( NULL, NULL, out );
}

void * WINAPI uwp_test_fm_op( long succeeded )
{
    void *out = NULL;
    HRESULT hr = fm_create_async_op( succeeded ? TRUE : FALSE, &out );
    return SUCCEEDED( hr ) ? out : NULL;
}
