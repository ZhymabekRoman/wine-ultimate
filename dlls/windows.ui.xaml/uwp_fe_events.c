/* WinRT Windows.UI.Xaml DependencyObject2, UIElement, FrameworkElement & Control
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
#include <math.h>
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

HRESULT WINAPI uwp_ctrl_prot_GetTemplateChild( void *iface, HSTRING child_name, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *nm = WindowsGetStringRawBuffer( child_name, NULL );
    struct uwp_element *child = NULL;
    UINT32 want_id = 0;
    UINT64 nm_flags = 0;

    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl || !nm) return S_OK;
    want_id = uwp_name_lookup_id( nm );
    nm_flags = uwp_name_flags_for( nm );

    TRACE( "GetTemplateChild(%s) on %s (%s)\n",
           debugstr_w(nm), debugstr_w(impl->class_name), debugstr_w(impl->name) );

    /* Prefer real elements instantiated from the control's inflated XBF ControlTemplate
     * before falling back to synthetic template parts. */
    if (impl->template_root && impl->named_cnt > 0)
    {
        int i;
        for (i = 0; i < impl->named_cnt; i++)
        {
            if (impl->named_elems[i] && uwp_elem_name_matches( impl->named_elems[i], nm, want_id ))
            {
                child = impl->named_elems[i];
                break;
            }
        }
    }

    if (child)
    {
        /* Found in inflated ControlTemplate */
    }
    else if (nm_flags & (UWP_NF_CONTENT_ROOT_GRID | UWP_NF_ROOT_GRID |
                         UWP_NF_DIALOG_SPACE | UWP_NF_COMMAND_SPACE))
    {
        IInspectable *raw = NULL;
        if (SUCCEEDED(uwp_element_create( L"Windows.UI.Xaml.Controls.Grid", NULL, NULL, (void **)&raw )) && raw)
        {
            child = uwp_elem_from_any( raw );
            if (child)
            {
                child->parent = impl;
                child->in_visual_tree = TRUE;
                child->actual_w = 360.0;
                child->actual_h = 180.0;
                uwp_elem_set_name( child, nm );
            }
            IInspectable_Release( raw );
        }
    }
    else if (nm_flags & (UWP_NF_PRIMARY_BUTTON | UWP_NF_SECONDARY_BUTTON | UWP_NF_CLOSE_BTN))
    {
        int i;
        for (i = 0; i < impl->named_cnt; i++)
            if (impl->named_elems[i] && uwp_elem_name_matches( impl->named_elems[i], nm, want_id ))
                { child = impl->named_elems[i]; break; }
        if (!child)
        {
            IInspectable *raw = NULL;
            if (SUCCEEDED(uwp_element_create( L"Windows.UI.Xaml.Controls.Button", NULL, NULL, (void **)&raw )) && raw)
            {
                child = uwp_elem_from_any( raw );
                if (child)
                {
                    child->parent = impl;
                    child->in_visual_tree = TRUE;
                    uwp_elem_set_name( child, nm );
                    uwp_element_add_named( impl, child );
                }
                IInspectable_Release( raw );
            }
        }
    }
    else if (nm_flags & UWP_NF_TAB_LIST_VIEW)
    {
        int i;
        for (i = 0; i < impl->named_cnt; i++)
            if (impl->named_elems[i] && uwp_elem_name_matches( impl->named_elems[i], nm, want_id ))
                { child = impl->named_elems[i]; break; }
        if (!child)
        {
            IInspectable *raw = NULL;
            if (SUCCEEDED(uwp_element_create( L"Windows.UI.Xaml.Controls.ListView", NULL, NULL, (void **)&raw )) && raw)
            {
                child = uwp_elem_from_any( raw );
                if (child)
                {
                    child->parent = impl;
                    child->in_visual_tree = TRUE;
                    uwp_elem_set_name( child, nm );
                    if (impl->item_template)
                    {
                        child->item_template = impl->item_template;
                        IInspectable_AddRef( child->item_template );
                    }
                    if (impl->nav && impl->nav->tab_items_source)
                    {
                        child->items_source = impl->nav->tab_items_source;
                        IInspectable_AddRef( child->items_source );
                    }
                    uwp_element_add_named( impl, child );
                    if (child->items_source)
                        uwp_items_ctrl_materialize_source( child, child->items_source );
                }
                IInspectable_Release( raw );
            }
        }
    }
    else if (uwp_tpl_part_class( nm ))
    {
        /* WinUI templated controls (NavigationView, ...) call GetTemplateChild for
         * their named template parts.  The generic builtin template is minimal, so
         * synthesise the part with the class the control casts it to and cache it on
         * impl->named_elems so repeated lookups return the same element. */
        int i;
        for (i = 0; i < impl->named_cnt; i++)
        {
            if (impl->named_elems[i] && uwp_elem_name_matches( impl->named_elems[i], nm, want_id ))
            {
                child = impl->named_elems[i];
                break;
            }
        }
        if (!child)
        {
            const WCHAR *part_cls = uwp_tpl_part_class( nm );
            IInspectable *raw = NULL;
            IInspectable *hold_raw = NULL;
            if (uwp_wstr_equal( part_cls, L"Microsoft.UI.Xaml.Controls.ItemsRepeater" ) &&
                (nm_flags & (UWP_NF_MENU_ITEMS_HOST | UWP_NF_FOOTER_MENU_ITEMS_HOST)))
            {
                if (SUCCEEDED(uwp_create_instance_from_provider( part_cls, (void **)&raw )) && raw)
                {
                    child = uwp_elem_from_any( raw );
                    if (child)
                    {
                        lstrcpynW( child->class_name, part_cls, ARRAY_SIZE(child->class_name) );
                        uwp_elem_sync_class_flags( child );
                        hold_raw = raw;
                    }
                    else
                        IInspectable_Release( raw );
                }
            }
            if (!child && SUCCEEDED(uwp_element_create( part_cls, NULL, NULL, (void **)&raw )) && raw)
            {
                child = uwp_elem_from_any( raw );
                if (child) hold_raw = raw;
                else IInspectable_Release( raw );
            }
            if (child)
            {
                child->parent = impl;
                child->in_visual_tree = TRUE;
                child->visibility = uwp_tpl_part_collapsed( nm ) ? 1 : 0;
                uwp_elem_set_name( child, nm );
                uwp_element_add_named( impl, child );
                if (child->outer && !child->template_applied &&
                    uwp_wstr_equal( part_cls, L"Microsoft.UI.Xaml.Controls.ItemsRepeater" ))
                    uwp_apply_template_force( child );
            }
            if (hold_raw) IInspectable_Release( hold_raw );
        }
    }
    else
    {
        HRESULT hr_fn = uwp_fe_FindName( iface, child_name, out );
        if (!*out)
            WARN( "GetTemplateChild(%s) on %s (%s) -> NULL\n",
                  debugstr_w(nm), debugstr_w(impl->class_name), debugstr_w(impl->name) );
        return hr_fn;
    }

    if (child && (impl->class_flags & UWP_CF_NAV_VIEW_ANY) &&
        (nm_flags & (UWP_NF_TOGGLE_PANE_BTN | UWP_NF_MENU_ITEMS_HOST | UWP_NF_FOOTER_MENU_ITEMS_HOST)))
    {
        BOOL already_attached = FALSE;
        child->parent = impl;
        if (nm_flags & UWP_NF_TOGGLE_PANE_BTN)
        {
            child->width = 40.0;
            child->height = 36.0;
            if (!uwp_has_text( child ))
                uwp_elem_set_text( child, L"\x2630" );
        }
        if (!impl->children_coll) uwp_vec_create( impl, &impl->children_coll );
        if (impl->children_coll)
        {
            struct uwp_vec_view *v = CONTAINING_RECORD( impl->children_coll, struct uwp_vec_view, IInspectable_iface );
            unsigned int vi;
            for (vi = 0; vi < v->count; vi++)
            {
                if (uwp_elem_from_any( v->items[vi] ) == child)
                {
                    already_attached = TRUE;
                    break;
                }
            }
            if (!already_attached)
            {
                uwp_vec_Append( impl->children_coll, child->outer ? child->outer : &child->IInspectable_iface );
                impl->in_visual_tree = TRUE;
                child->in_visual_tree = TRUE;
            }
        }
    }

    if (child && uwp_is_nav_view( impl ) &&
        (nm_flags & (UWP_NF_MENU_ITEMS_HOST | UWP_NF_FOOTER_MENU_ITEMS_HOST)))
        uwp_nav_view_materialize_host( impl, child );

    if (child)
    {
        *out = &child->IDependencyObject_iface;
        uwp_sub_AddRef( (IInspectable *)*out );
    }
    return S_OK;
}

const void *uwp_do_vtbl[16] =
{
    uwp_sub_QueryInterface,
    uwp_sub_AddRef,
    uwp_sub_Release,
    uwp_sub_GetIids,
    uwp_sub_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    uwp_do_GetValue,              /* 6: GetValue */
    uwp_do_SetValue,              /* 7: SetValue */
    uwp_do_ClearValue,            /* 8: ClearValue */
    uwp_do_GetValue,              /* 9: ReadLocalValue */
    uwp_do_GetValue,              /* 10: GetAnimationBaseValue */
    uwp_do_get_Dispatcher,       /* 11: get_Dispatcher */
    uwp_do_get_DispatcherQueue,  /* 12: get_DispatcherQueue */
    [13 ... 15] = uwp_generic_noop,
};

const void *uwp_do_winui_vtbl[16] =
{
    uwp_sub_QueryInterface,
    uwp_sub_AddRef,
    uwp_sub_Release,
    uwp_sub_GetIids,
    uwp_sub_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    uwp_do_GetValue,                           /* 6: GetValue */
    uwp_do_SetValue,                           /* 7: SetValue */
    uwp_do_ClearValue,                         /* 8: ClearValue */
    uwp_do_GetValue,                           /* 9: ReadLocalValue */
    uwp_do_GetValue,                           /* 10: GetAnimationBaseValue */
    uwp_do2_RegisterPropertyChangedCallback,   /* 11: RegisterPropertyChangedCallback */
    uwp_do2_UnregisterPropertyChangedCallback, /* 12: UnregisterPropertyChangedCallback */
    uwp_do_get_Dispatcher,                     /* 13: get_Dispatcher */
    uwp_do_get_DispatcherQueue,                /* 14: get_DispatcherQueue */
    [15] = uwp_generic_noop,
};

const void *uwp_do2_vtbl[16] =
{
    uwp_sub_QueryInterface,
    uwp_sub_AddRef,
    uwp_sub_Release,
    uwp_sub_GetIids,
    uwp_sub_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    uwp_do2_RegisterPropertyChangedCallback,   /* 6 */
    uwp_do2_UnregisterPropertyChangedCallback, /* 7 */
    [8 ... 15] = uwp_generic_noop,
};

IDependencyProperty *g_routed_event_ptr_pressed = NULL;
IDependencyProperty *g_routed_event_ptr_released = NULL;
IDependencyProperty *g_routed_event_tapped = NULL;
IDependencyProperty *g_routed_event_other = NULL;

static HRESULT WINAPI uwp_ui_AddHandler( void *iface, void *routed_event, void *handler, boolean handled_too )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct xaml_event_registry *target_reg = NULL;
    BOOL is_tapped = FALSE;
    (void)handled_too;
    if (!impl || !handler) return S_OK;
    WARN( "uwp_ui_AddHandler on %s (%s) ev=%p ptr_ev=%p handler=%p handled_too=%d\n",
          debugstr_w(impl->class_name), debugstr_w(impl->name), routed_event, g_routed_event_ptr_pressed, handler, handled_too );
    if (g_routed_event_ptr_pressed && routed_event == (void *)g_routed_event_ptr_pressed)
    {
        struct uwp_event_bag *ev = uwp_elem_ensure_events( impl );
        target_reg = ev ? &ev->ptr_pressed_reg : NULL;
    }
    else if (g_routed_event_ptr_released && routed_event == (void *)g_routed_event_ptr_released)
    {
        struct uwp_event_bag *ev = uwp_elem_ensure_events( impl );
        target_reg = ev ? &ev->ptr_released_reg : NULL;
    }
    else if (g_routed_event_tapped && routed_event == (void *)g_routed_event_tapped)
    {
        struct uwp_event_bag *ev = uwp_elem_ensure_events( impl );
        target_reg = ev ? &ev->tapped_reg : NULL;
        is_tapped = TRUE;
    }

    if (target_reg && !is_tapped)
    {
        static const GUID IID_IPointerEventHandler_UWP =
            { 0xe4385929, 0xc004, 0x4bcf, { 0x89, 0x70, 0x35, 0x94, 0x86, 0xe3, 0x9f, 0x88 } };
        static const GUID IID_IReference_PointerEventHandler =
            { 0x34de1275, 0x0aa0, 0x54ef, { 0xb5, 0x5a, 0xa2, 0xb5, 0x98, 0x68, 0x5f, 0xcb } };
        void *peh = NULL;
        void *iref = NULL;
        void *del = NULL;
        if (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)handler, &IID_IPointerEventHandler_UWP, &peh )) && peh)
        {
            del = peh;
            xaml_event_registry_add( target_reg, del, NULL );
            IUnknown_Release( (IUnknown *)peh );
        }
        else if (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)handler, &IID_IReference_PointerEventHandler, &iref )) && iref)
        {
            const struct abi_iref_ptr *air = (const struct abi_iref_ptr *)iref;
            void *unwrapped = NULL;
            if (air->lpVtbl->get_Value && SUCCEEDED(air->lpVtbl->get_Value( iref, &unwrapped )) && unwrapped)
            {
                if (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)unwrapped, &IID_IPointerEventHandler_UWP, &peh )) && peh)
                {
                    del = peh;
                    xaml_event_registry_add( target_reg, del, NULL );
                    IUnknown_Release( (IUnknown *)peh );
                }
                IUnknown_Release( (IUnknown *)unwrapped );
            }
            IUnknown_Release( (IUnknown *)iref );
        }
        TRACE( "IUIElement::AddHandler(Pointer) on %s (%s) -> del %p\n",
               debugstr_w(impl->class_name), debugstr_w(impl->name), del );
    }
    else if (target_reg && is_tapped)
    {
        static const GUID IID_ITappedEventHandler_UWP =
            { 0x68d940cc, 0x9ff0, 0x49ce, { 0xb1, 0x41, 0x3f, 0x07, 0xec, 0x47, 0x7b, 0x97 } };
        void *teh = NULL;
        if (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)handler, &IID_ITappedEventHandler_UWP, &teh )) && teh)
        {
            xaml_event_registry_add( target_reg, teh, NULL );
            IUnknown_Release( (IUnknown *)teh );
        }
        else
        {
            HSTRING hcls = NULL;
            const WCHAR *cls = NULL;
            if (SUCCEEDED(IInspectable_GetRuntimeClassName( (IInspectable *)handler, &hcls )) && hcls)
                cls = WindowsGetStringRawBuffer( hcls, NULL );
            if (cls && uwp_wstr_substr( cls, L"IReference" ))
            {
                const struct abi_iref_ptr *air = (const struct abi_iref_ptr *)handler;
                void *unwrapped = NULL;
                if (air->lpVtbl->get_Value && SUCCEEDED(air->lpVtbl->get_Value( handler, &unwrapped )) && unwrapped)
                {
                    if (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)unwrapped, &IID_ITappedEventHandler_UWP, &teh )) && teh)
                    {
                        xaml_event_registry_add( target_reg, teh, NULL );
                        IUnknown_Release( (IUnknown *)teh );
                    }
                    IUnknown_Release( (IUnknown *)unwrapped );
                }
            }
            if (hcls) WindowsDeleteString( hcls );
        }
    }
    return S_OK;
}

struct uwp_general_transform
{
    IInspectable IGeneralTransform_iface;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    float dx, dy;
    struct winrt_obj core;
};
static const GUID IID_IGeneralTransform_UWP =
    { 0xa06798b7, 0xa2ec, 0x415f, { 0xad, 0xe2, 0xea, 0xde, 0x93, 0x33, 0xf2, 0xc7 } };
static const GUID *const uwp_fe_args_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static void WINAPI uwp_gt_destroy( struct winrt_obj *obj )
{
    struct uwp_general_transform *gt = CONTAINING_RECORD( obj, struct uwp_general_transform, core );
    free( gt );
}
static const struct winrt_flat_face_entry uwp_gt_faces[] =
{
    { &IID_IGeneralTransform_UWP, offsetof( struct uwp_general_transform, IGeneralTransform_iface ) },
};
static const struct winrt_type uwp_gt_type =
{
    "Windows.UI.Xaml.Media.GeneralTransform",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_gt_destroy,
    uwp_fe_args_reject_iids, ARRAY_SIZE( uwp_fe_args_reject_iids ),
    uwp_gt_faces, ARRAY_SIZE( uwp_gt_faces ),
};
static HRESULT WINAPI uwp_gt_QI( IInspectable *iface, REFIID iid, void **out )
{
    struct uwp_general_transform *gt = CONTAINING_RECORD( iface, struct uwp_general_transform, IGeneralTransform_iface );
    return winrt_obj_qi( &gt->core, iface, iid, out );
}
static ULONG WINAPI uwp_gt_AddRef( IInspectable *iface )
{
    struct uwp_general_transform *gt = CONTAINING_RECORD( iface, struct uwp_general_transform, IGeneralTransform_iface );
    return winrt_obj_addref( &gt->core );
}
static ULONG WINAPI uwp_gt_Release( IInspectable *iface )
{
    struct uwp_general_transform *gt = CONTAINING_RECORD( iface, struct uwp_general_transform, IGeneralTransform_iface );
    return winrt_obj_release( &gt->core );
}
static HRESULT WINAPI uwp_gt_GetIids( IInspectable *iface, ULONG *cnt, IID **iids )
{
    if (cnt) *cnt = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_gt_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Media.GeneralTransform", 38, name );
}
static HRESULT WINAPI uwp_gt_GetTrustLevel( IInspectable *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}
static const void *uwp_gt_vtbl[];
static HRESULT WINAPI uwp_gt_get_Inverse( void *iface, void **out )
{
    struct uwp_general_transform *gt = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_general_transform, IGeneralTransform_iface );
    struct uwp_general_transform *inv;
    if (!out) return E_POINTER;
    inv = calloc( 1, sizeof(*inv) );
    if (!inv) return E_OUTOFMEMORY;
    inv->IGeneralTransform_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_gt_vtbl;
    winrt_obj_init_flat_refs( &inv->core, &uwp_gt_type, &inv->IGeneralTransform_iface, 1 );
    inv->dx = -gt->dx;
    inv->dy = -gt->dy;
    *out = &inv->IGeneralTransform_iface;
    return S_OK;
}
static HRESULT WINAPI uwp_gt_TransformPoint( void *iface, UINT64 pt_bits, float *out_pt )
{
    struct uwp_general_transform *gt = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_general_transform, IGeneralTransform_iface );
    float px, py;
    if (!out_pt) return E_POINTER;
    memcpy( &px, (const char *)&pt_bits, 4 );
    memcpy( &py, (const char *)&pt_bits + 4, 4 );
    out_pt[0] = px + gt->dx;
    out_pt[1] = py + gt->dy;
    return S_OK;
}
static HRESULT WINAPI uwp_gt_TryTransform( void *iface, UINT64 pt_bits, float *out_pt, boolean *res )
{
    uwp_gt_TransformPoint( iface, pt_bits, out_pt );
    if (res) *res = TRUE;
    return S_OK;
}
static HRESULT WINAPI uwp_gt_TransformBounds( void *iface, const float *in_rc, float *out_rc )
{
    struct uwp_general_transform *gt = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_general_transform, IGeneralTransform_iface );
    if (!out_rc) return E_POINTER;
    if (in_rc)
    {
        out_rc[0] = in_rc[0] + gt->dx;
        out_rc[1] = in_rc[1] + gt->dy;
        out_rc[2] = in_rc[2];
        out_rc[3] = in_rc[3];
    }
    return S_OK;
}
static const void *uwp_gt_vtbl[] =
{
    uwp_gt_QI,
    uwp_gt_AddRef,
    uwp_gt_Release,
    uwp_gt_GetIids,
    uwp_gt_GetRuntimeClassName,
    uwp_gt_GetTrustLevel,
    uwp_gt_get_Inverse,
    uwp_gt_TransformPoint,
    uwp_gt_TryTransform,
    uwp_gt_TransformBounds,
};
void * WINAPI uwp_test_general_transform_args( long dx, long dy )
{
    struct uwp_general_transform *gt = calloc( 1, sizeof(*gt) );
    if (!gt) return NULL;
    gt->IGeneralTransform_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_gt_vtbl;
    winrt_obj_init_flat_refs( &gt->core, &uwp_gt_type, &gt->IGeneralTransform_iface, 1 );
    gt->dx = (float)dx;
    gt->dy = (float)dy;
    return &gt->IGeneralTransform_iface;
}
static HRESULT WINAPI uwp_ui_TransformToVisual( void *iface, void *visual, void **out )
{
    struct uwp_element *src = uwp_elem_from_any( iface );
    struct uwp_element *dst = visual ? uwp_elem_from_any( visual ) : NULL;
    struct uwp_general_transform *gt;
    if (!out) return E_POINTER;
    gt = calloc( 1, sizeof(*gt) );
    if (!gt) return E_OUTOFMEMORY;
    gt->IGeneralTransform_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_gt_vtbl;
    winrt_obj_init_flat_refs( &gt->core, &uwp_gt_type, &gt->IGeneralTransform_iface, 1 );
    if (src && dst)
    {
        gt->dx = (float)(src->bounds.left - dst->bounds.left);
        gt->dy = (float)(src->bounds.top - dst->bounds.top);
    }
    else if (src)
    {
        gt->dx = (float)src->bounds.left;
        gt->dy = (float)src->bounds.top;
    }
    *out = &gt->IGeneralTransform_iface;
    return S_OK;
}

static HRESULT WINAPI uwp_ui_InvalidateLayout( void *iface )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl)
    {
        impl->last_measured_w = 0.0f;
        impl->last_measured_h = 0.0f;
    }
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}

static HRESULT WINAPI uwp_ui_UpdateLayout( void *iface )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    uwp_ui_InvalidateLayout( iface );
    if (impl && UWP_EV_CNT( impl, layout_updated_reg ) > 0 && !impl->in_measure_arrange)
    {
        unsigned int realized = impl->children_coll
            ? CONTAINING_RECORD( impl->children_coll, struct uwp_vec_view, IInspectable_iface )->count : 0;
        if (realized < 24)
        {
            impl->in_measure_arrange = TRUE;
            uwp_fire_event_registry( &impl->events->layout_updated_reg, NULL, NULL, "UpdateLayout" );
            impl->in_measure_arrange = FALSE;
        }
    }
    return S_OK;
}

static HRESULT WINAPI uwp_ui_get_Opacity( void *iface, double *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = impl ? impl->opacity : 1.0;
    return S_OK;
}
static HRESULT WINAPI uwp_ui_put_Opacity( void *iface, double val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl)
    {
        if (val < 0.0) val = 0.0;
        if (val > 1.0) val = 1.0;
        if (impl->opacity != val)
        {
            impl->opacity = val;
            uwp_invalidate_window();
        }
    }
    return S_OK;
}

static HRESULT WINAPI uwp_ui_add_GotFocus( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->got_focus_reg, handler, tok );
}
static HRESULT WINAPI uwp_ui_remove_GotFocus( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->got_focus_reg, tok );
}
static HRESULT WINAPI uwp_ui_add_LostFocus( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->lost_focus_reg, handler, tok );
}
static HRESULT WINAPI uwp_ui_remove_LostFocus( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->lost_focus_reg, tok );
}

void uwp_ui_fire_got_focus( struct uwp_element *el )
{
    struct uwp_element *cur;
    for (cur = el; cur; cur = cur->parent)
    {
        void **handlers = NULL;
        unsigned int cnt = cur->events ? xaml_event_registry_snapshot_alloc( &cur->events->got_focus_reg, &handlers ) : 0;
        unsigned int i;
        if (!cnt) continue;
        for (i = 0; i < cnt; i++)
        {
            struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[i];
            IInspectable *sender = cur->outer ? cur->outer : &cur->IInspectable_iface;
            IInspectable *args = (IInspectable *)g_routed_args();
            __TRY { h->lpVtbl->Invoke( h, sender, args ); }
            __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
            __ENDTRY;
            if (args) IInspectable_Release( args );
            IUnknown_Release( (IUnknown *)h );
        }
        free( handlers );
    }
}

void uwp_ui_fire_lost_focus( struct uwp_element *el )
{
    struct uwp_element *cur;
    for (cur = el; cur; cur = cur->parent)
    {
        void **handlers = NULL;
        unsigned int cnt = cur->events ? xaml_event_registry_snapshot_alloc( &cur->events->lost_focus_reg, &handlers ) : 0;
        unsigned int i;
        if (!cnt) continue;
        for (i = 0; i < cnt; i++)
        {
            struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[i];
            IInspectable *sender = cur->outer ? cur->outer : &cur->IInspectable_iface;
            IInspectable *args = (IInspectable *)g_routed_args();
            __TRY { h->lpVtbl->Invoke( h, sender, args ); }
            __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
            __ENDTRY;
            if (args) IInspectable_Release( args );
            IUnknown_Release( (IUnknown *)h );
        }
        free( handlers );
    }
}

static HRESULT WINAPI uwp_ui_add_KeyUp( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) { if (tok) tok->value = 0; return E_NOINTERFACE; }
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->keyup_reg, handler, tok );
}
static HRESULT WINAPI uwp_ui_remove_KeyUp( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->keyup_reg, tok );
}
static HRESULT WINAPI uwp_ui_add_KeyDown( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) { if (tok) tok->value = 0; return E_NOINTERFACE; }
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->keydown_reg, handler, tok );
}
static HRESULT WINAPI uwp_ui_remove_KeyDown( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->keydown_reg, tok );
}

static HRESULT WINAPI uwp_ui_Focus_WinUI( void *iface, INT32 state, boolean *ok )
{
    if (ok) *ok = TRUE;
    return S_OK;
}

const void *uwp_ui_vtbl[256] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_ui_get_DesiredSize,
    [7 ... 8] = uwp_generic_noop,
    [9] = uwp_ui_get_Opacity,
    [10] = uwp_ui_put_Opacity,
    [11 ... 18] = uwp_generic_noop,
    [19] = uwp_ui_get_IsHitTestVisible,
    [20] = uwp_ui_put_IsHitTestVisible,
    [21] = uwp_ui_get_Visibility,
    [22] = uwp_ui_put_Visibility,
    [23] = uwp_ui_get_RenderSize,
    [24 ... 40] = uwp_generic_noop,
    [41] = uwp_ui_add_KeyUp,
    [42] = uwp_ui_remove_KeyUp,
    [43] = uwp_ui_add_KeyDown,
    [44] = uwp_ui_remove_KeyDown,
    [45] = uwp_ui_add_GotFocus,
    [46] = uwp_ui_remove_GotFocus,
    [47] = uwp_ui_add_LostFocus,
    [48] = uwp_ui_remove_LostFocus,
    [49] = uwp_ui_event_add,
    [50] = uwp_ui_event_remove,
    [51] = uwp_ui_event_add,
    [52] = uwp_ui_event_remove,
    [53] = uwp_ui_event_add,
    [54] = uwp_ui_event_remove,
    [55] = uwp_ui_event_add,
    [56] = uwp_ui_event_remove,
    [57] = uwp_ui_add_PointerPressed,
    [58] = uwp_ui_remove_PointerPressed,
    [59] = uwp_ui_add_PointerMoved,
    [60] = uwp_ui_remove_PointerMoved,
    [61] = uwp_ui_add_PointerReleased,
    [62] = uwp_ui_remove_PointerReleased,
    [63] = uwp_ui_add_PointerEntered,
    [64] = uwp_ui_remove_PointerEntered,
    [65] = uwp_ui_add_PointerExited,
    [66] = uwp_ui_remove_PointerExited,
    [67] = uwp_ui_add_PointerCaptureLost,
    [68] = uwp_ui_remove_PointerCaptureLost,
    [69] = uwp_ui_add_PointerCanceled,
    [70] = uwp_ui_remove_PointerCanceled,
    [71] = uwp_ui_add_PointerWheelChanged,
    [72] = uwp_ui_remove_PointerWheelChanged,
    [73] = uwp_ui_add_Tapped,
    [74] = uwp_ui_remove_Tapped,
    [75] = uwp_ui_event_add,
    [76] = uwp_ui_event_remove,
    [77] = uwp_ui_event_add,
    [78] = uwp_ui_event_remove,
    [79] = uwp_ui_event_add,
    [80] = uwp_ui_event_remove,
    [81] = uwp_ui_event_add,
    [82] = uwp_ui_event_remove,
    [83] = uwp_ui_event_add,
    [84] = uwp_ui_event_remove,
    [85] = uwp_ui_event_add,
    [86 ... 92] = uwp_generic_noop,
    [93] = uwp_ui_CapturePointer,
    [94] = uwp_ui_ReleasePointerCapture,
    [95] = uwp_ui_ReleasePointerCaptures,
    [96] = uwp_ui_AddHandler,
    [97] = uwp_generic_noop,
    [98] = uwp_ui_TransformToVisual,
    [99] = uwp_ui_InvalidateLayout,  /* InvalidateMeasure */
    [100] = uwp_ui_InvalidateLayout, /* InvalidateArrange */
    [101] = uwp_ui_UpdateLayout,     /* UpdateLayout */
    [102 ... 225] = uwp_generic_noop,
    [226] = uwp_ui_Focus_WinUI,      /* WinUI 3 IUIElement::Focus */
    [227 ... 255] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_ui_winui_get_RasterizationScale( void *iface, double *scale )
{
    (void)iface;
    if (scale) *scale = 1.0;
    return S_OK;
}

static HRESULT WINAPI uwp_ui_winui_get_Translation( void *iface, float *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    if (impl && impl->style_anim) memcpy( out, impl->style_anim->vec_translation, sizeof(float) * 3 );
    else memset( out, 0, sizeof(float) * 3 );
    return S_OK;
}

static HRESULT WINAPI uwp_ui_winui_put_Translation( void *iface, const float *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa && val) memcpy( sa->vec_translation, val, sizeof(float) * 3 );
    return S_OK;
}

static HRESULT WINAPI uwp_ui_winui_get_Rotation( void *iface, float *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = (impl && impl->style_anim) ? impl->style_anim->vec_rotation : 0.0f;
    return S_OK;
}

static HRESULT WINAPI uwp_ui_winui_put_Rotation( void *iface, float val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) sa->vec_rotation = val;
    return S_OK;
}

static HRESULT WINAPI uwp_ui_winui_get_Scale( void *iface, float *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    if (impl && impl->style_anim && impl->style_anim->has_vec_scale)
        memcpy( out, impl->style_anim->vec_scale, sizeof(float) * 3 );
    else
    {
        out[0] = 1.0f; out[1] = 1.0f; out[2] = 1.0f;
    }
    return S_OK;
}

static HRESULT WINAPI uwp_ui_winui_put_Scale( void *iface, const float *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa && val)
    {
        memcpy( sa->vec_scale, val, sizeof(float) * 3 );
        sa->has_vec_scale = TRUE;
    }
    return S_OK;
}

static HRESULT WINAPI uwp_ui_winui_get_TransformMatrix( void *iface, float *out )
{
    static const float ident[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    if (impl && impl->style_anim && impl->style_anim->has_transform_matrix)
        memcpy( out, impl->style_anim->transform_matrix, sizeof(ident) );
    else
        memcpy( out, ident, sizeof(ident) );
    return S_OK;
}

static HRESULT WINAPI uwp_ui_winui_put_TransformMatrix( void *iface, const float *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa && val)
    {
        memcpy( sa->transform_matrix, val, sizeof(float) * 16 );
        sa->has_transform_matrix = TRUE;
    }
    return S_OK;
}

static HRESULT WINAPI uwp_ui_winui_get_CenterPoint( void *iface, float *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    if (impl && impl->style_anim) memcpy( out, impl->style_anim->vec_center, sizeof(float) * 3 );
    else memset( out, 0, sizeof(float) * 3 );
    return S_OK;
}

static HRESULT WINAPI uwp_ui_winui_put_CenterPoint( void *iface, const float *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa && val) memcpy( sa->vec_center, val, sizeof(float) * 3 );
    return S_OK;
}

static HRESULT WINAPI uwp_ui_winui_get_RotationAxis( void *iface, float *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    if (impl && impl->style_anim && impl->style_anim->has_vec_rot_axis)
        memcpy( out, impl->style_anim->vec_rot_axis, sizeof(float) * 3 );
    else
    {
        out[0] = 0.0f; out[1] = 0.0f; out[2] = 1.0f;
    }
    return S_OK;
}

static HRESULT WINAPI uwp_ui_winui_put_RotationAxis( void *iface, const float *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa && val)
    {
        memcpy( sa->vec_rot_axis, val, sizeof(float) * 3 );
        sa->has_vec_rot_axis = TRUE;
    }
    return S_OK;
}

const void *uwp_ui_winui_vtbl[256] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_ui_get_DesiredSize,
    [7 ... 8] = uwp_generic_noop,
    [9] = uwp_ui_get_Opacity,
    [10] = uwp_ui_put_Opacity,
    [11 ... 20] = uwp_generic_noop,
    [21] = uwp_ui_get_IsHitTestVisible,
    [22] = uwp_ui_put_IsHitTestVisible,
    [23] = uwp_ui_get_Visibility,
    [24] = uwp_ui_put_Visibility,
    [25] = uwp_ui_get_RenderSize,
    [26 ... 77] = uwp_generic_noop,
    [78] = uwp_ui7_get_KeyboardAccelerators,
    [79 ... 94] = uwp_generic_noop,
    [95] = uwp_ui_winui_get_Translation,
    [96] = uwp_ui_winui_put_Translation,
    [97] = uwp_ui_winui_get_Rotation,
    [98] = uwp_ui_winui_put_Rotation,
    [99] = uwp_ui_winui_get_Scale,
    [100] = uwp_ui_winui_put_Scale,
    [101] = uwp_ui_winui_get_TransformMatrix,
    [102] = uwp_ui_winui_put_TransformMatrix,
    [103] = uwp_ui_winui_get_CenterPoint,
    [104] = uwp_ui_winui_put_CenterPoint,
    [105] = uwp_ui_winui_get_RotationAxis,
    [106] = uwp_ui_winui_put_RotationAxis,
    [107] = uwp_uie10_get_ActualOffset,
    [108] = uwp_uie10_get_ActualSize,
    [109] = uwp_uie10_get_XamlRoot,
    [110] = uwp_uie10_put_XamlRoot,
    [111] = uwp_uie10_get_Shadow,
    [112] = uwp_uie10_put_Shadow,
    [113] = uwp_ui_winui_get_RasterizationScale,
    [114 ... 129] = uwp_generic_noop,
    [130] = uwp_ui_add_KeyUp,
    [131] = uwp_ui_remove_KeyUp,
    [132] = uwp_ui_add_KeyDown,
    [133] = uwp_ui_remove_KeyDown,
    [134] = uwp_ui_add_GotFocus,
    [135] = uwp_ui_remove_GotFocus,
    [136] = uwp_ui_add_LostFocus,
    [137] = uwp_ui_remove_LostFocus,
    [138] = uwp_ui_event_add,    [139] = uwp_ui_event_remove,
    [140] = uwp_ui_event_add,    [141] = uwp_ui_event_remove,
    [142] = uwp_ui_event_add,    [143] = uwp_ui_event_remove,
    [144] = uwp_ui_event_add,    [145] = uwp_ui_event_remove,
    [146] = uwp_ui_event_add,    [147] = uwp_ui_event_remove,
    [148] = uwp_ui_event_add,    [149] = uwp_ui_event_remove,
    [150] = uwp_ui_event_add,    [151] = uwp_ui_event_remove,
    [152] = uwp_ui_add_PointerPressed,
    [153] = uwp_ui_remove_PointerPressed,
    [154] = uwp_ui_add_PointerMoved,
    [155] = uwp_ui_remove_PointerMoved,
    [156] = uwp_ui_add_PointerReleased,
    [157] = uwp_ui_remove_PointerReleased,
    [158] = uwp_ui_add_PointerEntered,
    [159] = uwp_ui_remove_PointerEntered,
    [160] = uwp_ui_add_PointerExited,
    [161] = uwp_ui_remove_PointerExited,
    [162] = uwp_ui_add_PointerCaptureLost,
    [163] = uwp_ui_remove_PointerCaptureLost,
    [164] = uwp_ui_add_PointerCanceled,
    [165] = uwp_ui_remove_PointerCanceled,
    [166] = uwp_ui_add_PointerWheelChanged,
    [167] = uwp_ui_remove_PointerWheelChanged,
    [168] = uwp_ui_add_Tapped,
    [169] = uwp_ui_remove_Tapped,
    [170] = uwp_ui_event_add,    [171] = uwp_ui_event_remove,
    [172] = uwp_ui_event_add,    [173] = uwp_ui_event_remove,
    [174] = uwp_ui_event_add,    [175] = uwp_ui_event_remove,
    [176] = uwp_ui_event_add,    [177] = uwp_ui_event_remove,
    [178] = uwp_ui_event_add,    [179] = uwp_ui_event_remove,
    [180] = uwp_ui_event_add,    [181] = uwp_ui_event_remove,
    [182] = uwp_ui_event_add,    [183] = uwp_ui_event_remove,
    [184] = uwp_ui_event_add,    [185] = uwp_ui_event_remove,
    [186] = uwp_ui_event_add,    [187] = uwp_ui_event_remove,
    [188] = uwp_ui_event_add,    [189] = uwp_ui_event_remove,
    [190] = uwp_ui_event_add,    [191] = uwp_ui_event_remove,
    [192] = uwp_ui_event_add,    [193] = uwp_ui_event_remove,
    [194] = uwp_ui_event_add,    [195] = uwp_ui_event_remove,
    [196] = uwp_ui_event_add,    [197] = uwp_ui_event_remove,
    [198] = uwp_ui_event_add,    [199] = uwp_ui_event_remove,
    [200] = uwp_ui_event_add,    [201] = uwp_ui_event_remove,
    [202] = uwp_ui_event_add,    [203] = uwp_ui_event_remove,
    [204] = uwp_ui_event_add,    [205] = uwp_ui_event_remove,
    [206] = uwp_ui_event_add,    [207] = uwp_ui_event_remove,
    [208] = uwp_ui_event_add,    [209] = uwp_ui_event_remove,
    [210 ... 211] = uwp_generic_noop,
    [212] = uwp_ui_CapturePointer,
    [213] = uwp_ui_ReleasePointerCapture,
    [214] = uwp_ui_ReleasePointerCaptures,
    [215] = uwp_ui_AddHandler,
    [216] = uwp_generic_noop,
    [217] = uwp_ui_TransformToVisual,
    [218] = uwp_ui_InvalidateLayout,
    [219] = uwp_ui_InvalidateLayout,
    [220] = uwp_ui_UpdateLayout,
    [221 ... 225] = uwp_generic_noop,
    [226] = uwp_ui_Focus_WinUI,
    [227 ... 255] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_fe_get_FlowDirection( void *iface, int *dir )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (dir) *dir = (impl && impl->flow_direction == 2) ? 1 : 0;
    return S_OK;
}
static HRESULT WINAPI uwp_fe_put_FlowDirection( void *iface, int dir )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) { impl->flow_direction = (dir == 1) ? 2 : 1; uwp_invalidate_window(); }
    return S_OK;
}
static HRESULT WINAPI uwp_fe_get_BaseUri( void *iface, void **uri )
{
    if (uri) *uri = NULL;
    return S_OK;
}

/* INavigationView own-method getters, ABI slots 56/62 on the FE face
 * (INavigationView : IFrameworkElement, 3 + 53 IFE = base 56):
 * own[0] = get_IsPaneOpen, own[6] = get_FooterMenuItems. */
#define DEFINE_FE_PROBE(n) \
static HRESULT WINAPI uwp_fe_probe##n( void *iface, ... ) \
{ \
    struct uwp_element *impl = uwp_elem_from_any( iface ); \
    if (impl && (impl->class_flags & UWP_CF_NAV_VIEW_ANY)) \
        TRACE( "fe-vtbl slot " #n " hit on NavView\n" ); \
    return S_OK; \
}

DEFINE_FE_PROBE(6)   DEFINE_FE_PROBE(11)  DEFINE_FE_PROBE(12)

static HRESULT WINAPI uwp_fe_get_HorizontalAlignment( void *iface, INT32 *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = impl ? impl->h_align : 3;
    return S_OK;
}
static HRESULT WINAPI uwp_fe_put_HorizontalAlignment( void *iface, INT32 val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) { impl->h_align = val; impl->local_prop_mask |= UWP_LP_H_ALIGN; g_layout_dirty = TRUE; }
    return S_OK;
}
static HRESULT WINAPI uwp_fe_get_VerticalAlignment( void *iface, INT32 *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = impl ? impl->v_align : 3;
    return S_OK;
}
static HRESULT WINAPI uwp_fe_put_VerticalAlignment( void *iface, INT32 val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) { impl->v_align = val; impl->local_prop_mask |= UWP_LP_V_ALIGN; g_layout_dirty = TRUE; }
    return S_OK;
}
DEFINE_FE_PROBE(53)  DEFINE_FE_PROBE(54)  DEFINE_FE_PROBE(55)
DEFINE_FE_PROBE(58)  DEFINE_FE_PROBE(59)  DEFINE_FE_PROBE(60)  DEFINE_FE_PROBE(61)
DEFINE_FE_PROBE(63)  DEFINE_FE_PROBE(64)  DEFINE_FE_PROBE(65)  DEFINE_FE_PROBE(66)
DEFINE_FE_PROBE(67)  DEFINE_FE_PROBE(68)  DEFINE_FE_PROBE(69)  DEFINE_FE_PROBE(70)
DEFINE_FE_PROBE(71)  DEFINE_FE_PROBE(72)  DEFINE_FE_PROBE(73)  DEFINE_FE_PROBE(74)
DEFINE_FE_PROBE(75)  DEFINE_FE_PROBE(76)  DEFINE_FE_PROBE(77)  DEFINE_FE_PROBE(78)
DEFINE_FE_PROBE(79)  DEFINE_FE_PROBE(80)  DEFINE_FE_PROBE(81)  DEFINE_FE_PROBE(82)
DEFINE_FE_PROBE(83)  DEFINE_FE_PROBE(84)  DEFINE_FE_PROBE(85)  DEFINE_FE_PROBE(86)
DEFINE_FE_PROBE(87)  DEFINE_FE_PROBE(88)  DEFINE_FE_PROBE(89)  DEFINE_FE_PROBE(90)
DEFINE_FE_PROBE(91)  DEFINE_FE_PROBE(92)  DEFINE_FE_PROBE(93)  DEFINE_FE_PROBE(94)
DEFINE_FE_PROBE(95)  DEFINE_FE_PROBE(96)  DEFINE_FE_PROBE(97)  DEFINE_FE_PROBE(98)
DEFINE_FE_PROBE(99)  DEFINE_FE_PROBE(100) DEFINE_FE_PROBE(101) DEFINE_FE_PROBE(106)
DEFINE_FE_PROBE(107) DEFINE_FE_PROBE(108) DEFINE_FE_PROBE(109) DEFINE_FE_PROBE(110)
DEFINE_FE_PROBE(111)

#undef DEFINE_FE_PROBE

HRESULT WINAPI uwp_fe_SetBinding( void *iface, void *dp, void *binding );

const void *uwp_fe_vtbl[112] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_fe_probe6,
    [11] = uwp_fe_probe11,
    [12] = uwp_fe_probe12,
    [27] = uwp_fe_get_HorizontalAlignment,
    [28] = uwp_fe_put_HorizontalAlignment,
    [29] = uwp_fe_get_VerticalAlignment,
    [30] = uwp_fe_put_VerticalAlignment,
    [38] = uwp_fe_get_Style,
    [39] = uwp_fe_put_Style,
    [44] = uwp_fe_remove_Loaded,
    [48] = uwp_fe_remove_SizeChanged,
    [53] = uwp_fe_probe53,
    [54] = uwp_fe_probe54,
    [55] = uwp_fe_probe55,
    [58] = uwp_fe_probe58,
    [59] = uwp_fe_probe59,
    [60] = uwp_fe_probe60,
    [61] = uwp_fe_probe61,
    [63] = uwp_fe_probe63,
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
    [19] = uwp_fe_get_MinWidth,
    [20] = uwp_fe_put_MinWidth,
    [21] = uwp_fe_get_MaxWidth,
    [22] = uwp_fe_put_MaxWidth,
    [23] = uwp_fe_get_MinHeight,
    [24] = uwp_fe_put_MinHeight,
    [25] = uwp_fe_get_MaxHeight,
    [26] = uwp_fe_put_MaxHeight,
    [31] = uwp_fe_get_Margin,
    [32] = uwp_fe_put_Margin,
    [33] = uwp_fe_get_Name,
    [34] = uwp_fe_put_Name,
    [35] = uwp_fe_get_BaseUri,
    [36] = uwp_fe_get_DataContext,
    [37] = uwp_fe_put_DataContext,
    [40] = uwp_fe_get_Parent,
    [41] = uwp_fe_get_FlowDirection,
    [42] = uwp_fe_put_FlowDirection,
    [43] = uwp_fe_add_Loaded,
    [45] = uwp_ui_event_add,
    [46] = uwp_fe_remove_Unloaded,
    [47] = uwp_fe_add_SizeChanged,
    [49] = uwp_fe_add_LayoutUpdated,
    [50] = uwp_fe_remove_LayoutUpdated,
    [51] = uwp_fe_FindName,
    [52] = uwp_fe_SetBinding,
    /* INavigationView ABI slots when this face is cast to NavigationView.
     * Chain: IInspectable(3) + IFrameworkElement(53) = base 56, own-method
     * order from Microsoft.UI.Xaml.winmd 2.8: own[0]=IsPaneOpen(56),
     * own[6]=FooterMenuItems(62), own[46]=SelectionChanged(102),
     * own[48]=ItemInvoked(104) — Time.dll calls *0x1c0,*0x1f0,*0x340,*0x348. */
    [56] = uwp_nav_get_IsPaneOpen,
    [57] = uwp_nav_put_IsPaneOpen,
    [62] = uwp_nav_get_FooterMenuItems,
    [102] = uwp_ui_add_SelectionChanged,
    [103] = uwp_ui_remove_SelectionChanged,
    [104] = uwp_ui_add_ItemInvoked,
    [105] = uwp_ui_remove_ItemInvoked,
    [64] = uwp_fe_probe64, [65] = uwp_fe_probe65, [66] = uwp_fe_probe66, [67] = uwp_fe_probe67, [68] = uwp_fe_probe68, [69] = uwp_fe_probe69, [70] = uwp_fe_probe70, [71] = uwp_fe_probe71, [72] = uwp_fe_probe72, [73] = uwp_fe_probe73, [74] = uwp_fe_probe74, [75] = uwp_fe_probe75, [76] = uwp_fe_probe76, [77] = uwp_fe_probe77, [78] = uwp_fe_probe78, [79] = uwp_fe_probe79, [80] = uwp_fe_probe80, [81] = uwp_fe_probe81, [82] = uwp_fe_probe82, [83] = uwp_fe_probe83, [84] = uwp_fe_probe84, [85] = uwp_fe_probe85, [86] = uwp_fe_probe86, [87] = uwp_fe_probe87, [88] = uwp_fe_probe88, [89] = uwp_fe_probe89, [90] = uwp_fe_probe90, [91] = uwp_fe_probe91, [92] = uwp_fe_probe92, [93] = uwp_fe_probe93, [94] = uwp_fe_probe94, [95] = uwp_fe_probe95, [96] = uwp_fe_probe96, [97] = uwp_fe_probe97, [98] = uwp_fe_probe98, [99] = uwp_fe_probe99, [100] = uwp_fe_probe100, [101] = uwp_fe_probe101, [106] = uwp_fe_probe106, [107] = uwp_fe_probe107, [108] = uwp_fe_probe108, [109] = uwp_fe_probe109, [110] = uwp_fe_probe110, [111] = uwp_fe_probe111
};

static HRESULT WINAPI uwp_fe_winui_zero_ptr( void *iface, void **out )
{
    (void)iface;
    if (out) *out = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_fe_winui_false( void *iface, boolean *out )
{
    (void)iface;
    if (out) *out = FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_fe_winui_zero_thickness( void *iface, double *out )
{
    (void)iface;
    if (out) memset( out, 0, 4 * sizeof(double) );
    return S_OK;
}
static HRESULT WINAPI uwp_fe_winui_get_BindingExpr( void *iface, void *dp, void **out )
{
    (void)iface;
    (void)dp;
    if (out) *out = NULL;
    return S_OK;
}

const void *uwp_fe_winui_vtbl[80] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_fe_winui_zero_ptr,         /* get_Triggers */
    [7] = uwp_fe_get_Resources,
    [8] = uwp_fe_put_Resources,
    [9] = uwp_fe_get_Tag,
    [10] = uwp_fe_put_Tag,
    [11] = uwp_fe_winui_zero_ptr,        /* get_Language */
    [12] = uwp_generic_noop,             /* put_Language */
    [13] = uwp_fe_get_ActualWidth,
    [14] = uwp_fe_get_ActualHeight,
    [15] = uwp_fe_get_Width,
    [16] = uwp_fe_put_Width,
    [17] = uwp_fe_get_Height,
    [18] = uwp_fe_put_Height,
    [19] = uwp_fe_get_MinWidth,
    [20] = uwp_fe_put_MinWidth,
    [21] = uwp_fe_get_MaxWidth,
    [22] = uwp_fe_put_MaxWidth,
    [23] = uwp_fe_get_MinHeight,
    [24] = uwp_fe_put_MinHeight,
    [25] = uwp_fe_get_MaxHeight,
    [26] = uwp_fe_put_MaxHeight,
    [27] = uwp_fe_get_HorizontalAlignment,
    [28] = uwp_fe_put_HorizontalAlignment,
    [29] = uwp_fe_get_VerticalAlignment,
    [30] = uwp_fe_put_VerticalAlignment,
    [31] = uwp_fe_get_Margin,
    [32] = uwp_fe_put_Margin,
    [33] = uwp_fe_get_Name,
    [34] = uwp_fe_put_Name,
    [35] = uwp_fe_get_BaseUri,
    [36] = uwp_fe_get_DataContext,
    [37] = uwp_fe_put_DataContext,
    [38] = uwp_fe_winui_false,           /* get_AllowFocusOnInteraction */
    [39] = uwp_generic_noop,             /* put_AllowFocusOnInteraction */
    [40] = uwp_fe_winui_zero_thickness,  /* get_FocusVisualMargin */
    [41] = uwp_generic_noop,             /* put_FocusVisualMargin */
    [42] = uwp_fe_winui_zero_thickness,  /* get_FocusVisualSecondaryThickness */
    [43] = uwp_generic_noop,             /* put_FocusVisualSecondaryThickness */
    [44] = uwp_fe_winui_zero_thickness,  /* get_FocusVisualPrimaryThickness */
    [45] = uwp_generic_noop,             /* put_FocusVisualPrimaryThickness */
    [46] = uwp_fe_winui_zero_ptr,        /* get_FocusVisualSecondaryBrush */
    [47] = uwp_generic_noop,             /* put_FocusVisualSecondaryBrush */
    [48] = uwp_fe_winui_zero_ptr,        /* get_FocusVisualPrimaryBrush */
    [49] = uwp_generic_noop,             /* put_FocusVisualPrimaryBrush */
    [50] = uwp_fe_winui_false,           /* get_AllowFocusWhenDisabled */
    [51] = uwp_generic_noop,             /* put_AllowFocusWhenDisabled */
    [52] = uwp_fe_get_Style,
    [53] = uwp_fe_put_Style,
    [54] = uwp_fe_get_Parent,
    [55] = uwp_fe_get_FlowDirection,
    [56] = uwp_fe_put_FlowDirection,
    [57] = uwp_fe2_get_RequestedTheme,
    [58] = uwp_fe2_put_RequestedTheme,
    [59] = uwp_fe7_get_IsLoaded,
    [60] = uwp_fe6_get_ActualTheme,
    [61] = uwp_fe_add_Loaded,
    [62] = uwp_fe_remove_Loaded,
    [63] = uwp_ui_event_add,             /* add_Unloaded */
    [64] = uwp_fe_remove_Unloaded,
    [65] = uwp_fe3_add_DataContextChanged,
    [66] = uwp_fe3_remove_DataContextChanged,
    [67] = uwp_fe_add_SizeChanged,
    [68] = uwp_fe_remove_SizeChanged,
    [69] = uwp_fe_add_LayoutUpdated,
    [70] = uwp_fe_remove_LayoutUpdated,
    [71] = uwp_fe3_add_Loading,
    [72] = uwp_fe3_remove_Loading,
    [73] = uwp_fe6_add_ActualThemeChanged,
    [74] = uwp_fe6_remove_ActualThemeChanged,
    [75] = uwp_fe7_add_EffectiveViewportChanged,
    [76] = uwp_fe7_remove_EffectiveViewportChanged,
    [77] = uwp_fe_FindName,
    [78] = uwp_fe_SetBinding,
    [79] = uwp_fe_winui_get_BindingExpr,
};

/* Default face for Microsoft.UI.Xaml.Controls.NavigationView: CoreRT
 * projections call INavigationView members straight through the instance
 * vtable, so the INavigationView ABI slots (41/42 ItemInvoked, 53/54
 * SelectionChanged per alphabetical winmd metadata over Control's 24 slots)
 * must live in the face the element hands out at creation.  All other slots
 * mirror the FrameworkElement face. */
static HRESULT WINAPI uwp_vs_get_Name( void *iface, HSTRING *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl || !impl->name[0]) return S_OK;
    return WindowsCreateString( impl->name, lstrlenW( impl->name ), out );
}

const void *uwp_visual_state_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_vs_get_Name,
    [7 ... 31] = uwp_generic_noop,
};

const void *uwp_noop_vtbl[128] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    /* INavigationView ABI events (disasm-confirmed slots over Control's 24):
     * 56/57 = ItemInvoked, 62/63 = SelectionChanged. */
    [6 ... 55] = uwp_generic_noop,
    [56] = uwp_ui_add_ItemInvoked,
    [57] = uwp_ui_remove_ItemInvoked,
    [58 ... 61] = uwp_generic_noop,
    [62] = uwp_ui_add_SelectionChanged,
    [63] = uwp_ui_remove_SelectionChanged,
    [64 ... 127] = uwp_generic_noop,
};

/* Microsoft.UI.Xaml.Controls.INavigationView (WinUI 2.8 winmd MethodDef order):
 * IInspectable(6) + own[0]=IsPaneOpen(6), own[6]=FooterMenuItems(12),
 * own[46]=SelectionChanged(52), own[48]=ItemInvoked(54). */
const void *uwp_winui_navview_vtbl[128] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_nav_get_IsPaneOpen,
    [7] = uwp_nav_put_IsPaneOpen,
    [8 ... 11] = uwp_generic_noop,
    [12] = uwp_nav_get_FooterMenuItems,
    [13 ... 35] = uwp_generic_noop,
    [36] = uwp_nav_get_FooterMenuItems,
    [37 ... 51] = uwp_generic_noop,
    [52] = uwp_ui_add_SelectionChanged,
    [53] = uwp_ui_remove_SelectionChanged,
    [54] = uwp_ui_add_ItemInvoked,
    [55] = uwp_ui_remove_ItemInvoked,
    [56 ... 127] = uwp_generic_noop,
};

/* Microsoft.UI.Xaml.IUIElementProtected {8f69b9e9-1f00-5834-9bf1-a9257bed39f0}
 * (WinUI3 winmd): IInspectable(6) + get_ProtectedCursor(6) + put_ProtectedCursor(7).
 * The WinUI3 WebView2 control consumes it on its content element; a missing
 * answer made the control deref a null and failfast Application.Start. */
static HRESULT WINAPI uwp_uiep_get_ProtectedCursor( IInspectable *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->protected_cursor : NULL;
    if (*out) IUnknown_AddRef( (IUnknown *)*out );
    return S_OK;
}

static HRESULT WINAPI uwp_uiep_put_ProtectedCursor( IInspectable *iface, void *cursor )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_POINTER;
    if (cursor) IUnknown_AddRef( (IUnknown *)cursor );
    if (impl->protected_cursor)
    {
        IUnknown *old = (IUnknown *)impl->protected_cursor;
        impl->protected_cursor = NULL;
        IUnknown_Release( old );
    }
    impl->protected_cursor = cursor;
    return S_OK;
}

const void *uwp_uiep_protected_vtbl[8] =
{
    uwp_sub_QueryInterface,
    uwp_sub_AddRef,
    uwp_sub_Release,
    uwp_sub_GetIids,
    uwp_sub_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    uwp_uiep_get_ProtectedCursor,   /* 6: get_ProtectedCursor */
    uwp_uiep_put_ProtectedCursor,   /* 7: put_ProtectedCursor */
};
