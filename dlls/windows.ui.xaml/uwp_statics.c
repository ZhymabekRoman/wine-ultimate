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
#include "weakreference.h"
#define WIDL_using_Windows_ApplicationModel
#define WIDL_using_Windows_Management_Deployment
#include "windows.management.deployment.h"
#define WIDL_using_Windows_UI_Composition
#include "windows.ui.composition.h"
#include "uwp_private.h"
#include "uwp_layout_render.h"
WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static inline struct uwp_class_factory *uwp_cf_from_any( void *iface )
{
    int i;
    if ((char *)iface >= (char *)&vsm_factory_obj && (char *)iface < (char *)(&vsm_factory_obj + 1))
        return &vsm_factory_obj;
    if ((char *)iface >= (char *)&auto_props_factory_obj && (char *)iface < (char *)(&auto_props_factory_obj + 1))
        return &auto_props_factory_obj;
    if ((char *)iface >= (char *)&vth_factory_obj && (char *)iface < (char *)(&vth_factory_obj + 1))
        return &vth_factory_obj;
    if ((char *)iface >= (char *)&ap_factory_obj && (char *)iface < (char *)(&ap_factory_obj + 1))
        return &ap_factory_obj;
    if ((char *)iface >= (char *)&feap_factory_obj && (char *)iface < (char *)(&feap_factory_obj + 1))
        return &feap_factory_obj;
    if ((char *)iface >= (char *)&scb_factory_obj && (char *)iface < (char *)(&scb_factory_obj + 1))
        return &scb_factory_obj;
    if ((char *)iface >= (char *)&sb_factory_obj && (char *)iface < (char *)(&sb_factory_obj + 1))
        return &sb_factory_obj;
    if ((char *)iface >= (char *)&sb_factory_winui3_obj && (char *)iface < (char *)(&sb_factory_winui3_obj + 1))
        return &sb_factory_winui3_obj;
    if ((char *)iface >= (char *)&th_factory_obj && (char *)iface < (char *)(&th_factory_obj + 1))
        return &th_factory_obj;
    if ((char *)iface >= (char *)&akm_factory_obj && (char *)iface < (char *)(&akm_factory_obj + 1))
        return &akm_factory_obj;
    if ((char *)iface >= (char *)&dt_factory_obj && (char *)iface < (char *)(&dt_factory_obj + 1))
        return &dt_factory_obj;
    AcquireSRWLockShared( &g_dyn_factories_lock );
    for (i = 0; i < g_dyn_factory_cnt; i++)
    {
        if (g_dyn_factories[i] &&
            (char *)iface >= (char *)g_dyn_factories[i] &&
            (char *)iface < (char *)(g_dyn_factories[i] + 1))
        {
            struct uwp_class_factory *cf = g_dyn_factories[i];
            ReleaseSRWLockShared( &g_dyn_factories_lock );
            return cf;
        }
    }
    ReleaseSRWLockShared( &g_dyn_factories_lock );
    return NULL;
}

static const GUID IID_IScrollViewerStatics_local =
    { 0x33d1299d, 0x8d6e, 0x4290, { 0xbf, 0x22, 0x90, 0x5c, 0xcc, 0xd0, 0x4d, 0x31 } };
static const GUID IID_IComboBoxFactory_local =
    { 0xac0d0444, 0xa65b, 0x4abd, { 0x86, 0xdf, 0x30, 0x16, 0x04, 0x9e, 0xfe, 0xdc } };
static const GUID IID_ISolidColorBrushFactory_local =
    { 0xd935ce0c, 0x86f5, 0x4da6, { 0x8a, 0x27, 0xb1, 0x61, 0x9e, 0xf7, 0xf9, 0x2b } };
static const GUID IID_ISolidColorBrushFactory_WinUI3 =
    { 0x7b559384, 0x4daa, 0x54f4, { 0x91, 0xef, 0x33, 0xa2, 0x3f, 0xd8, 0x16, 0xca } };
static const GUID IID_IGridFactory_WinUI =
    { 0xb16bf561, 0xfc6c, 0x57c6, { 0x8e, 0xbc, 0x0b, 0x06, 0xce, 0x45, 0x13, 0xaa } };
static const GUID IID_IPanelFactory_WinUI3 =
    { 0xf5e7e21c, 0x4c97, 0x5d20, { 0xbe, 0xe6, 0x3e, 0x4f, 0xc6, 0xab, 0x14, 0xe9 } };
static const GUID IID_IButtonBaseStatics_UWP_Alt =
    { 0x67ef17e1, 0xfe37, 0x474f, { 0x9e, 0x97, 0x3b, 0x5e, 0x0b, 0x30, 0xf2, 0xdf } };

static const GUID IID_IElementCompositionPreviewStatics_UWP =
    { 0x08c92b38, 0xec99, 0x4c55, { 0xbc, 0x85, 0xa1, 0xc1, 0x80, 0xb2, 0x76, 0x46 } };
static const GUID IID_IElementCompositionPreviewStatics2_UWP =
    { 0x24148fbb, 0x23d6, 0x4f37, { 0xba, 0x0c, 0x07, 0x33, 0xe7, 0x99, 0x72, 0x2d } };
static const GUID IID_IElementCompositionPreviewStatics_WinUI3 =
    { 0x585a3a99, 0x9d25, 0x5673, { 0xa1, 0x0d, 0xd1, 0xf2, 0x92, 0xb8, 0x50, 0x53 } };
static const GUID IID_IElementCompositionPreviewStatics_WinUI3_v2 =
    { 0x84da5a6c, 0x0cfa, 0x532b, { 0x9b, 0x15, 0xcc, 0xd9, 0x86, 0x37, 0x43, 0x42 } };

static __x_ABI_CWindows_CUI_CComposition_CICompositor *g_ecp_compositor = NULL;
static INIT_ONCE g_ecp_compositor_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK ecp_init_compositor_cb( INIT_ONCE *once, void *param, void **ctx )
{
    HSTRING cls = NULL;
    IActivationFactory *af = NULL;
    if (SUCCEEDED(WindowsCreateString( L"Windows.UI.Composition.Compositor", 33, &cls )) && cls)
    {
        if (SUCCEEDED(RoGetActivationFactory( cls, &IID_IActivationFactory, (void **)&af )) && af)
        {
            IInspectable *inst = NULL;
            if (SUCCEEDED(IActivationFactory_ActivateInstance( af, &inst )) && inst)
            {
                IInspectable_QueryInterface( inst, &IID___x_ABI_CWindows_CUI_CComposition_CICompositor, (void **)&g_ecp_compositor );
                IInspectable_Release( inst );
            }
            IActivationFactory_Release( af );
        }
        WindowsDeleteString( cls );
    }
    return TRUE;
}

static __x_ABI_CWindows_CUI_CComposition_CICompositor *ecp_get_compositor( void )
{
    InitOnceExecuteOnce( &g_ecp_compositor_once, ecp_init_compositor_cb, NULL, NULL );
    return g_ecp_compositor;
}

static const void *ecp_statics_obj;
static const void *ecp_statics_winui_obj;
static const void *ecp_statics2_obj;

static HRESULT WINAPI ecp_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = iface;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IElementCompositionPreviewStatics_UWP ))
    {
        *out = (void *)&ecp_statics_obj;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IElementCompositionPreviewStatics_WinUI3 ) ||
        IsEqualGUID( iid, &IID_IElementCompositionPreviewStatics_WinUI3_v2 ))
    {
        *out = (void *)&ecp_statics_winui_obj;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IElementCompositionPreviewStatics2_UWP ))
    {
        *out = (void *)&ecp_statics2_obj;
        return S_OK;
    }
    TRACE( "ecp_QueryInterface unknown iid %s\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI ecp_AddRef( void *iface ) { return 2; }
static ULONG WINAPI ecp_Release( void *iface ) { return 1; }
static HRESULT WINAPI ecp_GetIids( void *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}
static HRESULT WINAPI ecp_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Hosting.ElementCompositionPreview", 49, n );
}
static HRESULT WINAPI ecp_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI ecp_GetElementVisual( void *iface, void *elem, void **out )
{
    __x_ABI_CWindows_CUI_CComposition_CICompositor *comp;
    __x_ABI_CWindows_CUI_CComposition_CIContainerVisual *cv = NULL;
    HRESULT hr;
    if (!out) return E_POINTER;
    *out = NULL;
    comp = ecp_get_compositor();
    if (!comp) return E_FAIL;
    hr = __x_ABI_CWindows_CUI_CComposition_CICompositor_CreateContainerVisual( comp, &cv );
    if (SUCCEEDED(hr) && cv)
    {
        hr = __x_ABI_CWindows_CUI_CComposition_CIContainerVisual_QueryInterface( cv, &IID___x_ABI_CWindows_CUI_CComposition_CIVisual, out );
        __x_ABI_CWindows_CUI_CComposition_CIContainerVisual_Release( cv );
    }
    TRACE( "ecp_GetElementVisual(%p) -> hr %#lx, visual %p\n", elem, hr, *out );
    return hr;
}
static HRESULT WINAPI ecp_GetElementChildVisual( void *iface, void *elem, void **out )
{
    if (!out) return E_POINTER;
    *out = NULL;
    return S_OK;
}
static HRESULT WINAPI ecp_SetElementChildVisual( void *iface, void *elem, void *visual )
{
    IDCompositionVisual *root = xaml_get_dcomp_root_visual();
    IDCompositionVisual *old_vis = NULL;
    IDCompositionVisual *dcomp_vis = NULL;
    struct uwp_element *el = uwp_elem_from_any( elem );
    if (el)
    {
        if (el->ecp_visual && el->ecp_visual != (IInspectable *)visual)
            IInspectable_QueryInterface( el->ecp_visual, &IID_IDCompositionVisual, (void **)&old_vis );
        if (el->ecp_visual != (IInspectable *)visual)
        {
            if (el->ecp_visual) IInspectable_Release( el->ecp_visual );
            el->ecp_visual = (IInspectable *)visual;
            if (el->ecp_visual) IInspectable_AddRef( el->ecp_visual );
        }
        if (visual)
        {
            WCHAR tmp_uri[512] = {0};
            if (uwp_extract_visual_image_src( (IInspectable *)visual, tmp_uri, ARRAY_SIZE(tmp_uri) ))
            {
                struct uwp_media_ext *m = uwp_elem_ensure_media( el );
                if (m)
                {
                    lstrcpynW( m->image_src, tmp_uri, ARRAY_SIZE(m->image_src) );
                    TRACE( "ecp_SetElementChildVisual(%s): extracted uri=%s\n",
                           debugstr_w(el->name), debugstr_w(m->image_src) );
                    m->img_loaded = FALSE;
                    InterlockedExchange( &m->img_loading, 0 );
                    uwp_load_image_asset( el );
                    uwp_invalidate_window();
                }
            }
        }
    }
    if (visual)
        IUnknown_QueryInterface( (IUnknown *)visual, &IID_IDCompositionVisual, (void **)&dcomp_vis );
    if (root)
    {
        if (el)
        {
            if (old_vis && old_vis != dcomp_vis)
            {
                if (el->ecp_host_visual) IDCompositionVisual_RemoveVisual( el->ecp_host_visual, old_vis );
                IDCompositionVisual_RemoveVisual( root, old_vis );
            }
            if (dcomp_vis && dcomp_vis != root && dcomp_vis != old_vis)
            {
                HRESULT hr_add;
                if (!el->ecp_host_visual && SUCCEEDED(xaml_create_dcomp_visual( &el->ecp_host_visual )) && el->ecp_host_visual)
                {
                    if (el->has_bounds)
                    {
                        IDCompositionVisual_SetOffsetX( el->ecp_host_visual, (float)el->bounds.left );
                        IDCompositionVisual_SetOffsetY( el->ecp_host_visual, (float)el->bounds.top );
                    }
                    IDCompositionVisual_AddVisual( root, el->ecp_host_visual, TRUE, NULL );
                }
                if (el->ecp_host_visual)
                    hr_add = IDCompositionVisual_AddVisual( el->ecp_host_visual, dcomp_vis, TRUE, NULL );
                else
                    hr_add = IDCompositionVisual_AddVisual( root, dcomp_vis, TRUE, NULL );
                TRACE( "ecp_SetElementChildVisual elem=%p vis=%p dcomp=%p host=%p root=%p hr=%#lx\n",
                     elem, visual, dcomp_vis, el->ecp_host_visual, root, hr_add );
            }
        }
        else
        {
            if (old_vis && old_vis != dcomp_vis)
                IDCompositionVisual_RemoveVisual( root, old_vis );
            if (dcomp_vis && dcomp_vis != root && dcomp_vis != old_vis)
            {
                HRESULT hr_add = IDCompositionVisual_AddVisual( root, dcomp_vis, TRUE, NULL );
                TRACE( "ecp_SetElementChildVisual elem=%p vis=%p dcomp=%p root=%p hr=%#lx\n",
                     elem, visual, dcomp_vis, root, hr_add );
            }
        }
        xaml_dcomp_commit();
    }
    if (old_vis) IDCompositionVisual_Release( old_vis );
    if (dcomp_vis) IDCompositionVisual_Release( dcomp_vis );
    return S_OK;
}
static HRESULT WINAPI ecp_GetScrollViewerManipulationPropertySet( void *iface, void *sv, void **out )
{
    __x_ABI_CWindows_CUI_CComposition_CICompositor *comp;
    __x_ABI_CWindows_CUI_CComposition_CICompositionPropertySet *ps = NULL;
    HRESULT hr;
    if (!out) return E_POINTER;
    *out = NULL;
    comp = ecp_get_compositor();
    if (!comp) return E_FAIL;
    hr = __x_ABI_CWindows_CUI_CComposition_CICompositor_CreatePropertySet( comp, &ps );
    if (SUCCEEDED(hr) && ps) *out = ps;
    return hr;
}
static HRESULT WINAPI ecp_SetImplicitShowAnimation( void *iface, void *elem, void *anim ) { return S_OK; }
static HRESULT WINAPI ecp_SetImplicitHideAnimation( void *iface, void *elem, void *anim ) { return S_OK; }
static HRESULT WINAPI ecp_SetIsTranslationEnabled( void *iface, void *elem, boolean val ) { return S_OK; }
static HRESULT WINAPI ecp_GetPointerPositionPropertySet( void *iface, void *elem, void **out )
{
    return ecp_GetScrollViewerManipulationPropertySet( iface, elem, out );
}

static const void *ecp_statics_vtbl[] =
{
    ecp_QueryInterface,
    ecp_AddRef,
    ecp_Release,
    ecp_GetIids,
    ecp_GetRuntimeClassName,
    ecp_GetTrustLevel,
    ecp_GetElementVisual,
    ecp_GetElementChildVisual,
    ecp_SetElementChildVisual,
    ecp_GetScrollViewerManipulationPropertySet,
};
static const void *ecp_statics_obj = ecp_statics_vtbl;

static const void *ecp_statics_winui_vtbl[16] =
{
    ecp_QueryInterface,
    ecp_AddRef,
    ecp_Release,
    ecp_GetIids,
    ecp_GetRuntimeClassName,
    ecp_GetTrustLevel,
    ecp_GetElementVisual,
    ecp_GetElementChildVisual,
    ecp_SetElementChildVisual,
    ecp_GetScrollViewerManipulationPropertySet,
    ecp_SetImplicitShowAnimation,
    ecp_SetImplicitHideAnimation,
    ecp_SetIsTranslationEnabled,
    ecp_GetPointerPositionPropertySet,
    uwp_generic_noop,
    uwp_generic_noop,
};
static const void *ecp_statics_winui_obj = ecp_statics_winui_vtbl;

static const void *ecp_statics2_vtbl[] =
{
    ecp_QueryInterface,
    ecp_AddRef,
    ecp_Release,
    ecp_GetIids,
    ecp_GetRuntimeClassName,
    ecp_GetTrustLevel,
    ecp_SetImplicitShowAnimation,
    ecp_SetImplicitHideAnimation,
    ecp_SetIsTranslationEnabled,
    ecp_GetPointerPositionPropertySet,
};
static const void *ecp_statics2_obj = ecp_statics2_vtbl;

IActivationFactory *xaml_get_ecp_factory( void )
{
    return (IActivationFactory *)&ecp_statics_obj;
}

struct uwp_size_f_gpu { float width; float height; };
struct uwp_rect_f_gpu { float x; float y; float width; float height; };

static HRESULT WINAPI layout_info_GetAvailableSize( void *iface, void *el_ptr, struct uwp_size_f_gpu *out )
{
    struct uwp_element *el = uwp_elem_from_any( el_ptr );
    if (!out) return E_POINTER;
    out->width = el ? (float)el->actual_w : 0.0f;
    out->height = el ? (float)el->actual_h : 0.0f;
    return S_OK;
}
static HRESULT WINAPI layout_info_GetLayoutExceptionElement( void *iface, void *dispatcher, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}
static HRESULT WINAPI layout_info_GetLayoutSlot( void *iface, void *el_ptr, struct uwp_rect_f_gpu *out )
{
    struct uwp_element *el = uwp_elem_from_any( el_ptr );
    if (!out) return E_POINTER;
    if (el && el->has_bounds)
    {
        out->x = (float)el->bounds.left;
        out->y = (float)el->bounds.top;
        out->width = (float)(el->bounds.right - el->bounds.left);
        out->height = (float)(el->bounds.bottom - el->bounds.top);
    }
    else
    {
        out->x = out->y = out->width = out->height = 0.0f;
    }
    return S_OK;
}
static const void *layout_info_statics_vtbl[] =
{
    ecp_QueryInterface,
    ecp_AddRef,
    ecp_Release,
    ecp_GetIids,
    ecp_GetRuntimeClassName,
    ecp_GetTrustLevel,
    layout_info_GetAvailableSize,
    layout_info_GetLayoutExceptionElement,
    layout_info_GetLayoutSlot,
};
static const void *layout_info_statics_obj = layout_info_statics_vtbl;

static const GUID IID_IConnectedAnimationService_UWP =
    { 0x1c6875c9, 0x19bb, 0x4d47, { 0xb9, 0xaa, 0x66, 0xc8, 0x02, 0xdc, 0xb9, 0xff } };
static const GUID IID_IConnectedAnimationServiceStatics_UWP =
    { 0xc7078ea5, 0xd688, 0x40e8, { 0x8f, 0x90, 0x96, 0xa6, 0x27, 0x92, 0x73, 0xd2 } };

static HRESULT WINAPI cas_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IConnectedAnimationService_UWP ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI cas_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.UI.Xaml.Media.Animation.ConnectedAnimationService";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}
static HRESULT WINAPI cas_get_DefaultDuration( void *iface, INT64 *val )
{
    if (val) *val = 3000000; /* 300 ms */
    return S_OK;
}
static HRESULT WINAPI cas_put_DefaultDuration( void *iface, INT64 val ) { return S_OK; }
static HRESULT WINAPI cas_get_DefaultEasingFunction( void *iface, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}
static HRESULT WINAPI cas_put_DefaultEasingFunction( void *iface, void *val ) { return S_OK; }
static HRESULT WINAPI cas_PrepareToAnimate( void *iface, HSTRING key, void *src, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}
static HRESULT WINAPI cas_GetAnimation( void *iface, HSTRING key, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}
static const void *cas_vtbl[] =
{
    cas_QI, ecp_AddRef, ecp_Release, ecp_GetIids, cas_GetRuntimeClassName, ecp_GetTrustLevel,
    cas_get_DefaultDuration, cas_put_DefaultDuration,
    cas_get_DefaultEasingFunction, cas_put_DefaultEasingFunction,
    cas_PrepareToAnimate, cas_GetAnimation,
};
static const void *cas_obj = cas_vtbl;

static HRESULT WINAPI cas_statics_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IConnectedAnimationServiceStatics_UWP ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI cas_statics_GetForCurrentView( void *iface, void **out )
{
    if (!out) return E_POINTER;
    *out = (void *)&cas_obj;
    return S_OK;
}
static const void *cas_statics_vtbl[] =
{
    cas_statics_QI, ecp_AddRef, ecp_Release, ecp_GetIids, cas_GetRuntimeClassName, ecp_GetTrustLevel,
    cas_statics_GetForCurrentView,
};
static const void *cas_statics_obj = cas_statics_vtbl;

static HRESULT WINAPI uwp_lis_statics_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_ILoadedImageSurfaceStatics_UWP ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI uwp_lis_statics_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Media.LoadedImageSurface", 40, n );
}
static HRESULT WINAPI uwp_lis_StartLoadFromUriWithSize( void *iface, IInspectable *uri,
                                                        struct __x_ABI_CWindows_CFoundation_CSize desired_max_size, IInspectable **out )
{
    void *inst = NULL;
    struct uwp_element *el;
    HRESULT hr;
    if (!out) return E_POINTER;
    *out = NULL;
    hr = uwp_element_create( L"Windows.UI.Xaml.Media.LoadedImageSurface", NULL, NULL, &inst );
    if (FAILED(hr) || !inst) return FAILED(hr) ? hr : E_OUTOFMEMORY;
    el = uwp_elem_from_any( inst );
    if (el)
    {
        struct uwp_media_ext *m = uri ? uwp_elem_ensure_media( el ) : NULL;
        if (uri && m) uwp_extract_uri_string( uri, m->image_src, ARRAY_SIZE(m->image_src) );
        TRACE( "LoadedImageSurface.StartLoadFromUriWithSize uri=%s\n", debugstr_w(uwp_elem_image_src( el )) );
        if (m && m->image_src[0]) uwp_load_image_asset( el );
        *out = &el->ILoadedImageSurface_iface;
    }
    else
        *out = (IInspectable *)inst;
    return S_OK;
}
static HRESULT WINAPI uwp_lis_StartLoadFromUri( void *iface, IInspectable *uri, IInspectable **out )
{
    struct __x_ABI_CWindows_CFoundation_CSize sz = { 0.0f, 0.0f };
    return uwp_lis_StartLoadFromUriWithSize( iface, uri, sz, out );
}
static HRESULT WINAPI uwp_lis_StartLoadFromStreamWithSize( void *iface, IInspectable *stream,
                                                           struct __x_ABI_CWindows_CFoundation_CSize desired_max_size, IInspectable **out )
{
    void *inst = NULL;
    struct uwp_element *el;
    HRESULT hr;
    if (!out) return E_POINTER;
    *out = NULL;
    hr = uwp_element_create( L"Windows.UI.Xaml.Media.LoadedImageSurface", NULL, NULL, &inst );
    if (FAILED(hr) || !inst) return FAILED(hr) ? hr : E_OUTOFMEMORY;
    el = uwp_elem_from_any( inst );
    *out = el ? &el->ILoadedImageSurface_iface : (IInspectable *)inst;
    return S_OK;
}
static HRESULT WINAPI uwp_lis_StartLoadFromStream( void *iface, IInspectable *stream, IInspectable **out )
{
    struct __x_ABI_CWindows_CFoundation_CSize sz = { 0.0f, 0.0f };
    return uwp_lis_StartLoadFromStreamWithSize( iface, stream, sz, out );
}
static const void *uwp_lis_statics_vtbl[] =
{
    uwp_lis_statics_QI, ecp_AddRef, ecp_Release, ecp_GetIids, uwp_lis_statics_GetRuntimeClassName, ecp_GetTrustLevel,
    uwp_lis_StartLoadFromUriWithSize,
    uwp_lis_StartLoadFromUri,
    uwp_lis_StartLoadFromStreamWithSize,
    uwp_lis_StartLoadFromStream,
};
static const void *uwp_lis_statics_obj = uwp_lis_statics_vtbl;

static const GUID IID_IDurationHelperStatics_UWP =
    { 0xbc88093e, 0x3547, 0x4ec0, { 0xb5, 0x19, 0xff, 0xa8, 0xf9, 0xc4, 0x83, 0x8c } };
static const GUID IID_IWindowsXamlManagerStatics_UWP =
    { 0x28258a12, 0x7d82, 0x505b, { 0xb2, 0x10, 0x71, 0x2b, 0x04, 0xa5, 0x88, 0x82 } };
static const GUID IID_IGridLengthHelperStatics_UWP =
    { 0x9d457b9b, 0x019f, 0x4266, { 0x88, 0x72, 0x21, 0x5f, 0x19, 0x8f, 0x6a, 0x9d } };
static const GUID IID_IGridLengthHelperStatics_WinUI =
    { 0xcea8881b, 0x4e64, 0x535d, { 0x9f, 0xcd, 0xb4, 0x82, 0x8d, 0x39, 0x79, 0xb0 } };
static const GUID IID_IStackPanelFactory_UWP =
    { 0x63d8248a, 0x8b34, 0x445a, { 0x80, 0x8f, 0xb6, 0xec, 0xd6, 0x2a, 0x27, 0xd9 } };
static const GUID IID_IStackPanelFactory_WinUI =
    { 0x64c1d388, 0x47a2, 0x5a74, { 0xa7, 0x5b, 0x55, 0x9d, 0x15, 0x1e, 0xe5, 0xac } };
static const GUID IID_IPanelStatics_UWP =
    { 0xf23d6b5d, 0x8330, 0x47a6, { 0xa0, 0x46, 0x25, 0xf5, 0x09, 0xb2, 0x52, 0x32 } };
static const GUID IID_IMenuFlyoutFactory_UWP =
    { 0x644533ab, 0xbbb9, 0x499b, { 0x9f, 0xf3, 0x30, 0xd4, 0x0e, 0x2c, 0x56, 0xd8 } };
static const GUID IID_IBitmapIconSourceFactory_UWP =
    { 0x6509e5c6, 0x44b6, 0x4cd1, { 0x86, 0xcd, 0xc3, 0x18, 0x9b, 0x12, 0xc4, 0x3c } };
static const GUID IID_IIconSourceElementFactory_UWP =
    { 0x26b59fab, 0x2092, 0x5b95, { 0xb5, 0x9e, 0xf2, 0x7f, 0x21, 0x06, 0x89, 0xe7 } };
static const GUID IID_ITimelineStatics_UWP =
    { 0xa902ed4e, 0xef10, 0x4d6f, { 0x9a, 0x40, 0x93, 0xcb, 0x88, 0x95, 0xf4, 0xe5 } };
static const GUID IID_IListViewBaseStatics_UWP =
    { 0x8532b8f7, 0x3e16, 0x455b, { 0x89, 0xa8, 0xc1, 0x34, 0x62, 0x23, 0xf6, 0xd3 } };
static const GUID IID_IAppBarButtonStatics_UWP =
    { 0x1c0ae26a, 0xc755, 0x4fe6, { 0xa3, 0xb6, 0x0e, 0x33, 0x94, 0xe9, 0x52, 0xc0 } };
static const GUID IID_IAppBarToggleButtonStatics_UWP =
    { 0xa478b984, 0xe916, 0x4137, { 0xbd, 0xbd, 0x95, 0xbd, 0x46, 0xff, 0x3c, 0xe6 } };
static const GUID IID_IBitmapIconStatics_UWP =
    { 0xe072d117, 0xe4e7, 0x4e0c, { 0x94, 0x70, 0x53, 0xff, 0x1c, 0xe8, 0x4f, 0x67 } };
static const GUID IID_IBitmapIconStatics2_UWP =
    { 0x46d64b1d, 0x7a49, 0x4f66, { 0x97, 0x29, 0x28, 0x48, 0xc7, 0x88, 0xe4, 0x02 } };

struct uwp_xaml_duration
{
    INT64 time_span;
    INT32 type;
    INT32 pad;
};

static HRESULT WINAPI uwp_duration_helper_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IDurationHelperStatics_UWP ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI uwp_duration_helper_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.DurationHelper", 30, name );
}
static HRESULT WINAPI uwp_duration_helper_get_Automatic( void *iface, struct uwp_xaml_duration *out )
{
    if (!out) return E_POINTER;
    out->time_span = 0; out->type = 0; out->pad = 0;
    return S_OK;
}
static HRESULT WINAPI uwp_duration_helper_get_Forever( void *iface, struct uwp_xaml_duration *out )
{
    if (!out) return E_POINTER;
    out->time_span = 0; out->type = 2; out->pad = 0;
    return S_OK;
}
static HRESULT WINAPI uwp_duration_helper_Compare( void *iface, struct uwp_xaml_duration d1, struct uwp_xaml_duration d2, INT32 *res )
{
    if (!res) return E_POINTER;
    if (d1.type != d2.type) *res = (d1.type < d2.type) ? -1 : 1;
    else if (d1.type == 1) *res = (d1.time_span < d2.time_span) ? -1 : (d1.time_span > d2.time_span ? 1 : 0);
    else *res = 0;
    return S_OK;
}
static HRESULT WINAPI uwp_duration_helper_FromTimeSpan( void *iface, INT64 ts, struct uwp_xaml_duration *out )
{
    if (!out) return E_POINTER;
    out->time_span = ts; out->type = 1; out->pad = 0;
    return S_OK;
}
static HRESULT WINAPI uwp_duration_helper_GetHasTimeSpan( void *iface, struct uwp_xaml_duration d, boolean *out )
{
    if (!out) return E_POINTER;
    *out = (d.type == 1);
    return S_OK;
}
static HRESULT WINAPI uwp_duration_helper_Add( void *iface, struct uwp_xaml_duration d1, struct uwp_xaml_duration d2, struct uwp_xaml_duration *out )
{
    if (!out) return E_POINTER;
    out->time_span = (d1.type == 1 && d2.type == 1) ? (d1.time_span + d2.time_span) : 0;
    out->type = (d1.type == 1 && d2.type == 1) ? 1 : max( d1.type, d2.type );
    out->pad = 0;
    return S_OK;
}
static HRESULT WINAPI uwp_duration_helper_Equals( void *iface, struct uwp_xaml_duration d1, struct uwp_xaml_duration d2, boolean *out )
{
    if (!out) return E_POINTER;
    *out = (d1.type == d2.type && (d1.type != 1 || d1.time_span == d2.time_span));
    return S_OK;
}
static HRESULT WINAPI uwp_duration_helper_Subtract( void *iface, struct uwp_xaml_duration d1, struct uwp_xaml_duration d2, struct uwp_xaml_duration *out )
{
    if (!out) return E_POINTER;
    out->time_span = (d1.type == 1 && d2.type == 1) ? (d1.time_span - d2.time_span) : 0;
    out->type = (d1.type == 1 && d2.type == 1) ? 1 : d1.type;
    out->pad = 0;
    return S_OK;
}
static const void *uwp_duration_helper_statics_vtbl[] =
{
    uwp_duration_helper_QI, ecp_AddRef, ecp_Release, ecp_GetIids, uwp_duration_helper_GetRuntimeClassName, ecp_GetTrustLevel,
    uwp_duration_helper_get_Automatic,
    uwp_duration_helper_get_Forever,
    uwp_duration_helper_Compare,
    uwp_duration_helper_FromTimeSpan,
    uwp_duration_helper_GetHasTimeSpan,
    uwp_duration_helper_Add,
    uwp_duration_helper_Equals,
    uwp_duration_helper_Subtract,
};
static const void *uwp_duration_helper_statics_obj = uwp_duration_helper_statics_vtbl;

struct uwp_xaml_grid_length
{
    double value;
    INT32 type;
    INT32 pad;
};

static HRESULT WINAPI uwp_gl_helper_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IGridLengthHelperStatics_UWP ) ||
        IsEqualGUID( iid, &IID_IGridLengthHelperStatics_WinUI ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI uwp_gl_helper_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.GridLengthHelper", 32, name );
}
static HRESULT WINAPI uwp_gl_helper_get_Auto( void *iface, struct uwp_xaml_grid_length *out )
{
    if (!out) return E_POINTER;
    out->value = 1.0; out->type = 0; out->pad = 0;
    return S_OK;
}
static HRESULT WINAPI uwp_gl_helper_FromPixels( void *iface, double px, struct uwp_xaml_grid_length *out )
{
    if (!out) return E_POINTER;
    out->value = px; out->type = 1; out->pad = 0;
    return S_OK;
}
static HRESULT WINAPI uwp_gl_helper_FromValueAndType( void *iface, double val, INT32 type, struct uwp_xaml_grid_length *out )
{
    if (!out) return E_POINTER;
    out->value = val; out->type = type; out->pad = 0;
    return S_OK;
}
static HRESULT WINAPI uwp_gl_helper_GetIsAbsolute( void *iface, struct uwp_xaml_grid_length gl, boolean *out )
{
    if (!out) return E_POINTER;
    *out = (gl.type == 1);
    return S_OK;
}
static HRESULT WINAPI uwp_gl_helper_GetIsAuto( void *iface, struct uwp_xaml_grid_length gl, boolean *out )
{
    if (!out) return E_POINTER;
    *out = (gl.type == 0);
    return S_OK;
}
static HRESULT WINAPI uwp_gl_helper_GetIsStar( void *iface, struct uwp_xaml_grid_length gl, boolean *out )
{
    if (!out) return E_POINTER;
    *out = (gl.type == 2);
    return S_OK;
}
static HRESULT WINAPI uwp_gl_helper_Equals( void *iface, struct uwp_xaml_grid_length a, struct uwp_xaml_grid_length b, boolean *out )
{
    if (!out) return E_POINTER;
    *out = (a.type == b.type && a.value == b.value);
    return S_OK;
}
static const void *uwp_gl_helper_statics_vtbl[] =
{
    uwp_gl_helper_QI, ecp_AddRef, ecp_Release, ecp_GetIids, uwp_gl_helper_GetRuntimeClassName, ecp_GetTrustLevel,
    uwp_gl_helper_get_Auto,
    uwp_gl_helper_FromPixels,
    uwp_gl_helper_FromValueAndType,
    uwp_gl_helper_GetIsAbsolute,
    uwp_gl_helper_GetIsAuto,
    uwp_gl_helper_GetIsStar,
    uwp_gl_helper_Equals,
};
static const void *uwp_gl_helper_statics_obj = uwp_gl_helper_statics_vtbl;

static HRESULT WINAPI uwp_cf_dp_prop( void *iface, void **out );
static const void *uwp_flyout_base_statics_vtbl[16] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_cf_dp_prop,
    [7 ... 15] = uwp_generic_noop,
};
static const void *uwp_flyout_base_statics_obj = uwp_flyout_base_statics_vtbl;

static const void *comp_target_statics_obj;
struct uwp_fm4_statics_s { const void **vtbl; };
static struct uwp_fm4_statics_s uwp_fm4_statics_obj;
static struct uwp_fm4_statics_s uwp_fm6_statics_obj;
static const GUID IID_IUIElementStatics4_UWP;
static const GUID IID_IUIElementStatics6_UWP;
static const GUID IID_IUIElementStatics7_UWP;
static const GUID IID_IUIElementStatics8_UWP;

static const GUID IID_ICustomXamlResourceLoaderStatics_UWP =
    { 0x224ff617, 0xe4dc, 0x4c27, { 0xad, 0x32, 0xdb, 0x93, 0xd5, 0xd0, 0xe5, 0xda } };
static const GUID IID_ICustomXamlResourceLoaderFactory_UWP =
    { 0x5bfd7e49, 0x7886, 0x44f3, { 0x8e, 0xd3, 0x6f, 0xec, 0x04, 0x63, 0xed, 0x69 } };
static const GUID IID_ICustomXamlResourceLoader_UWP =
    { 0x511a84ab, 0x4a88, 0x419f, { 0x85, 0x2e, 0x54, 0x08, 0x3b, 0x90, 0xb0, 0x78 } };
static const GUID IID_ICustomXamlResourceLoaderOverrides_UWP =
    { 0xf851e991, 0xaf02, 0x46e8, { 0x9a, 0xf8, 0x42, 0x7b, 0x7e, 0xbf, 0xe9, 0xf8 } };

static IInspectable *g_custom_xaml_res_loader = NULL;
static SRWLOCK g_cxrl_lock = SRWLOCK_INIT;
static const void *cxrl_stat_obj;
static const void *cxrl_fac_obj;

struct cxrl_obj
{
    const void *vt_nd;
    const void *vt_loader;
    const void *vt_ovr;
    IInspectable *outer;
    LONG ref;
};

static HRESULT WINAPI cxrl_stat_QI( void *iface, REFIID riid, void **p )
{
    if (!p) return E_POINTER;
    if (IsEqualGUID( riid, &IID_IUnknown ) || IsEqualGUID( riid, &IID_IInspectable ) ||
        IsEqualGUID( riid, &IID_IAgileObject ) || IsEqualGUID( riid, &IID_ICustomXamlResourceLoaderStatics_UWP ))
    {
        *p = &cxrl_stat_obj;
        return S_OK;
    }
    if (IsEqualGUID( riid, &IID_ICustomXamlResourceLoaderFactory_UWP ))
    {
        *p = &cxrl_fac_obj;
        return S_OK;
    }
    *p = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI cxrl_stat_AddRef( void *iface ) { return 2; }
static ULONG WINAPI cxrl_stat_Release( void *iface ) { return 1; }
static HRESULT WINAPI cxrl_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI cxrl_GetRCN( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Resources.CustomXamlResourceLoader", 50, n );
}
static HRESULT WINAPI cxrl_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI cxrl_stat_get_Current( void *iface, IInspectable **val )
{
    if (!val) return E_POINTER;
    AcquireSRWLockShared( &g_cxrl_lock );
    *val = g_custom_xaml_res_loader;
    if (*val) IInspectable_AddRef( *val );
    ReleaseSRWLockShared( &g_cxrl_lock );
    return S_OK;
}
static HRESULT WINAPI cxrl_stat_put_Current( void *iface, IInspectable *val )
{
    IInspectable *old;
    if (val) IInspectable_AddRef( val );
    AcquireSRWLockExclusive( &g_cxrl_lock );
    old = g_custom_xaml_res_loader;
    g_custom_xaml_res_loader = val;
    ReleaseSRWLockExclusive( &g_cxrl_lock );
    if (old) IInspectable_Release( old );
    return S_OK;
}
static const void *cxrl_stat_vtbl[] =
{
    cxrl_stat_QI, cxrl_stat_AddRef, cxrl_stat_Release,
    cxrl_GetIids, cxrl_GetRCN, cxrl_GetTL,
    cxrl_stat_get_Current, cxrl_stat_put_Current,
};
static const void *cxrl_stat_obj = cxrl_stat_vtbl;

static const void *cxrl_nd_vtbl[];
static const void *cxrl_loader_vtbl[];
static const void *cxrl_ovr_vtbl[];

static HRESULT WINAPI cxrl_nd_QI( void *iface, REFIID riid, void **p )
{
    struct cxrl_obj *obj = CONTAINING_RECORD( iface, struct cxrl_obj, vt_nd );
    if (!p) return E_POINTER;
    TRACE( "cxrl_nd_QI obj=%p riid=%s\n", obj, debugstr_guid(riid) );
    if (IsEqualGUID( riid, &IID_IUnknown ))
        *p = &obj->vt_nd;
    else if (IsEqualGUID( riid, &IID_IInspectable ) || IsEqualGUID( riid, &IID_IAgileObject ) ||
             IsEqualGUID( riid, &IID_ICustomXamlResourceLoader_UWP ))
        *p = &obj->vt_loader;
    else if (IsEqualGUID( riid, &IID_ICustomXamlResourceLoaderOverrides_UWP ))
        *p = &obj->vt_ovr;
    else
    {
        *p = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement( &obj->ref );
    return S_OK;
}
static ULONG WINAPI cxrl_nd_AddRef( void *iface )
{
    return InterlockedIncrement( &CONTAINING_RECORD( iface, struct cxrl_obj, vt_nd )->ref );
}
static ULONG WINAPI cxrl_nd_Release( void *iface )
{
    struct cxrl_obj *obj = CONTAINING_RECORD( iface, struct cxrl_obj, vt_nd );
    ULONG r = InterlockedDecrement( &obj->ref );
    TRACE( "cxrl_nd_Release obj=%p ref=%lu\n", obj, r );
    if (!r) free( obj );
    return r;
}
static HRESULT WINAPI cxrl_loader_QI( void *iface, REFIID riid, void **p )
{
    struct cxrl_obj *obj = CONTAINING_RECORD( iface, struct cxrl_obj, vt_loader );
    if (obj->outer) return IInspectable_QueryInterface( obj->outer, riid, p );
    return cxrl_nd_QI( &obj->vt_nd, riid, p );
}
static ULONG WINAPI cxrl_loader_AddRef( void *iface )
{
    struct cxrl_obj *obj = CONTAINING_RECORD( iface, struct cxrl_obj, vt_loader );
    return obj->outer ? IInspectable_AddRef( obj->outer ) : cxrl_nd_AddRef( &obj->vt_nd );
}
static ULONG WINAPI cxrl_loader_Release( void *iface )
{
    struct cxrl_obj *obj = CONTAINING_RECORD( iface, struct cxrl_obj, vt_loader );
    return obj->outer ? IInspectable_Release( obj->outer ) : cxrl_nd_Release( &obj->vt_nd );
}
static HRESULT WINAPI cxrl_ovr_QI( void *iface, REFIID riid, void **p )
{
    struct cxrl_obj *obj = CONTAINING_RECORD( iface, struct cxrl_obj, vt_ovr );
    if (obj->outer) return IInspectable_QueryInterface( obj->outer, riid, p );
    return cxrl_nd_QI( &obj->vt_nd, riid, p );
}
static ULONG WINAPI cxrl_ovr_AddRef( void *iface )
{
    struct cxrl_obj *obj = CONTAINING_RECORD( iface, struct cxrl_obj, vt_ovr );
    return obj->outer ? IInspectable_AddRef( obj->outer ) : cxrl_nd_AddRef( &obj->vt_nd );
}
static ULONG WINAPI cxrl_ovr_Release( void *iface )
{
    struct cxrl_obj *obj = CONTAINING_RECORD( iface, struct cxrl_obj, vt_ovr );
    return obj->outer ? IInspectable_Release( obj->outer ) : cxrl_nd_Release( &obj->vt_nd );
}
static HRESULT WINAPI cxrl_GetResource( void *iface, HSTRING res_id, HSTRING obj_type,
                                        HSTRING prop_name, HSTRING prop_type, IInspectable **res )
{
    if (res) *res = NULL;
    return S_OK;
}
static const void *cxrl_nd_vtbl[] = { cxrl_nd_QI, cxrl_nd_AddRef, cxrl_nd_Release, cxrl_GetIids, cxrl_GetRCN, cxrl_GetTL };
static const void *cxrl_loader_vtbl[] = { cxrl_loader_QI, cxrl_loader_AddRef, cxrl_loader_Release, cxrl_GetIids, cxrl_GetRCN, cxrl_GetTL };
static const void *cxrl_ovr_vtbl[] = { cxrl_ovr_QI, cxrl_ovr_AddRef, cxrl_ovr_Release, cxrl_GetIids, cxrl_GetRCN, cxrl_GetTL, cxrl_GetResource };
static HRESULT WINAPI cxrl_fac_QI( void *iface, REFIID riid, void **p )
{
    if (!p) return E_POINTER;
    if (IsEqualGUID( riid, &IID_IUnknown ) || IsEqualGUID( riid, &IID_IInspectable ) ||
        IsEqualGUID( riid, &IID_IAgileObject ) || IsEqualGUID( riid, &IID_ICustomXamlResourceLoaderFactory_UWP ))
    {
        *p = &cxrl_fac_obj;
        return S_OK;
    }
    if (IsEqualGUID( riid, &IID_ICustomXamlResourceLoaderStatics_UWP ))
    {
        *p = &cxrl_stat_obj;
        return S_OK;
    }
    *p = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI cxrl_fac_CreateInstance( void *iface, IInspectable *outer,
                                               IInspectable **inner, IInspectable **inst )
{
    struct cxrl_obj *obj;
    if (!inst) return E_POINTER;
    *inst = NULL;
    if (inner) *inner = NULL;
    if (outer && !inner) return E_INVALIDARG;
    if (!(obj = calloc( 1, sizeof(*obj) ))) return E_OUTOFMEMORY;
    obj->vt_nd = cxrl_nd_vtbl;
    obj->vt_loader = cxrl_loader_vtbl;
    obj->vt_ovr = cxrl_ovr_vtbl;
    obj->outer = outer;
    obj->ref = 1;
    if (inner) *inner = (IInspectable *)&obj->vt_nd;
    *inst = (IInspectable *)&obj->vt_loader;
    if (outer) IInspectable_AddRef( outer );
    else if (inner) InterlockedIncrement( &obj->ref );
    TRACE( "cxrl_fac_CreateInstance outer=%p inner=%p inst=%p obj=%p\n", outer, inner ? *inner : NULL, *inst, obj );
    return S_OK;
}
static const void *cxrl_fac_vtbl[] =
{
    cxrl_fac_QI, cxrl_stat_AddRef, cxrl_stat_Release,
    cxrl_GetIids, cxrl_GetRCN, cxrl_GetTL,
    cxrl_fac_CreateInstance,
};
static const void *cxrl_fac_obj = cxrl_fac_vtbl;

static const GUID IID_IPageStackEntryFactory_UWP =
    { 0x4454048a, 0xa8b9, 0x4f78, { 0x9b, 0x84, 0x1f, 0x51, 0xf5, 0x88, 0x51, 0xff } };
static const void *pse_fac_obj;
static HRESULT WINAPI pse_fac_QI( void *iface, REFIID riid, void **p )
{
    if (!p) return E_POINTER;
    if (IsEqualGUID( riid, &IID_IUnknown ) || IsEqualGUID( riid, &IID_IInspectable ) ||
        IsEqualGUID( riid, &IID_IAgileObject ) || IsEqualGUID( riid, &IID_IPageStackEntryFactory_UWP ))
    {
        *p = &pse_fac_obj;
        return S_OK;
    }
    *p = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI pse_fac_GetRCN( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.UI.Xaml.Navigation.PageStackEntry";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI pse_fac_CreateInstance( void *iface, TypeName source_page_type, IInspectable *param,
                                              IInspectable *transition_info, IInspectable **out )
{
    struct uwp_nav_event_args *pse;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!(pse = uwp_page_stack_entry_create( NULL, param, &source_page_type, transition_info )))
        return E_OUTOFMEMORY;
    *out = &pse->INavigationEventArgs_iface;
    return S_OK;
}
static const void *pse_fac_vtbl[] =
{
    pse_fac_QI, cxrl_stat_AddRef, cxrl_stat_Release,
    cxrl_GetIids, pse_fac_GetRCN, cxrl_GetTL,
    pse_fac_CreateInstance,
};
static const void *pse_fac_obj = pse_fac_vtbl;

HRESULT WINAPI uwp_cf_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    struct uwp_class_factory *f = uwp_cf_from_any( iface );
    TRACE( "uwp_cf_QI enter: cls=%s, iid=%s\n", f ? debugstr_w(f->class_name) : "?", debugstr_guid(iid) );
    if (!out) return E_POINTER;
    if (!f ||
        IsEqualGUID( iid, &IID_IMarshal ) ||
        IsEqualGUID( iid, &IID_IReferenceTracker_UWP ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget_UWP ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget_UWP2 ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = (void *)&f->IActivationFactory_iface;
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IElementCompositionPreviewStatics_UWP ))
    {
        *out = (void *)&ecp_statics_obj;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IElementCompositionPreviewStatics2_UWP ))
    {
        *out = (void *)&ecp_statics2_obj;
        return S_OK;
    }
    if (f->factory_flags & UWP_FF_COMP_TARGET)
    {
        static const GUID IID_ICompositionTargetStatics_UWP =
            { 0xa12437be, 0xa9d3, 0x4136, { 0xb0, 0x22, 0x8f, 0x68, 0xf8, 0x45, 0x9e, 0x1b } };
        static const GUID IID_ICompositionTargetStatics2_UWP =
            { 0x2b1af03d, 0x1ed2, 0x4b59, { 0xbd, 0x00, 0x75, 0x94, 0xee, 0x92, 0x83, 0x2b } };
        static const GUID IID_ICompositionTargetStatics_WinUI3 =
            { 0x796f3a81, 0x6b8b, 0x5a77, { 0x94, 0xf2, 0x28, 0x6a, 0x31, 0xb4, 0xd8, 0xe2 } };
        if (IsEqualGUID( iid, &IID_ICompositionTargetStatics_UWP ) ||
            IsEqualGUID( iid, &IID_ICompositionTargetStatics2_UWP ) ||
            IsEqualGUID( iid, &IID_ICompositionTargetStatics_WinUI3 ))
        {
            *out = (void *)&comp_target_statics_obj;
            return S_OK;
        }
        *out = NULL;
        return E_NOINTERFACE;
    }

    {
        static const GUID IID_IControlStatics_UWP =
            { 0x473b305b, 0x877d, 0x4c35, { 0x8f, 0xca, 0x46, 0xa0, 0x5f, 0x96, 0x60, 0x7a } };
        static const GUID IID_IRangeBaseStatics_UWP =
            { 0x67ef17e1, 0xfe37, 0x474f, { 0x9e, 0x97, 0x3b, 0x5e, 0x0b, 0x30, 0xf2, 0xe0 } };
        static const GUID IID_IAutoSuggestBoxStatics_UWP =
            { 0xee22c7f4, 0xc15d, 0x4ff3, { 0x8a, 0x94, 0xf5, 0x0d, 0xfd, 0xfb, 0xe8, 0x9a } };
        static const GUID IID_ISplitViewStatics_UWP =
            { 0x859b4f6f, 0x44ab, 0x4e4b, { 0x91, 0xc1, 0x17, 0xb7, 0x05, 0x6d, 0x9b, 0x5f } };
        static const GUID IID_IContentControlStatics_UWP =
            { 0x116982a4, 0x5cf5, 0x4c05, { 0xa5, 0x3f, 0x15, 0xe4, 0x87, 0x6c, 0x85, 0xec } };
        static const GUID IID_ISymbolIconStatics_UWP =
            { 0x8624fbdf, 0x952c, 0x4f76, { 0xb0, 0x3f, 0x30, 0x83, 0x3b, 0xe9, 0x95, 0x72 } };
        static const GUID IID_IBindingOperationsStatics_UWP =
            { 0xe155ef73, 0x95a0, 0x4aab, { 0x8c, 0x7d, 0x2a, 0x47, 0xda, 0x07, 0x3c, 0x79 } };
        static const GUID IID_IThicknessHelperStatics_UWP =
            { 0xc0991a7c, 0x070c, 0x4da6, { 0x87, 0x84, 0x01, 0xca, 0x80, 0x0e, 0xb7, 0x3a } };
        static const GUID IID_IThicknessHelperStatics_WinUI =
            { 0x0e3b81ce, 0xd278, 0x577f, { 0x98, 0xea, 0x1b, 0x60, 0x10, 0xf8, 0x6d, 0x7f } };
        static const GUID IID_ILayoutInformationStatics_UWP =
            { 0xcf06cf99, 0x58e9, 0x4682, { 0x83, 0x26, 0x50, 0xca, 0xab, 0x65, 0xed, 0x7c } };
        static const GUID IID_IStoryboardStatics_UWP =
            { 0xd82f07d8, 0x73d5, 0x4379, { 0xbd, 0x48, 0x7e, 0x05, 0x18, 0x4a, 0x8b, 0xad } };
        static const GUID IID_ISelectorStatics_UWP_Real =
            { 0x13300b06, 0xc2ef, 0x4b08, { 0xb5, 0x14, 0xdd, 0x8f, 0xe8, 0xfa, 0x37, 0xbe } };
        static const GUID IID_IButtonBaseStatics_UWP_Real =
            { 0x77b0fb6e, 0x2950, 0x4b42, { 0xbf, 0xae, 0xf1, 0x05, 0xaa, 0x5a, 0xa1, 0x16 } };
        static const GUID IID_IVisualStateManagerStatics_UWP =
            { 0x01d0e9e0, 0xd713, 0x414e, { 0xa7, 0x4e, 0xe6, 0x3e, 0xc7, 0xac, 0x8c, 0x3d } };
        static const GUID IID_IToolTipFactory_UWP =
            { 0x89839403, 0xb538, 0x49e3, { 0xa4, 0x30, 0x3a, 0xc0, 0x37, 0xdc, 0x6f, 0xe0 } };
        static const GUID IID_IFrameNavigationOptionsFactory_WinUI =
            { 0xddf3f748, 0x7127, 0x5cee, { 0x9f, 0x79, 0xac, 0x28, 0x1a, 0x23, 0x46, 0x32 } };
        if (IsEqualGUID( iid, &IID_IVisualStateManagerStatics_UWP ))
        {
            *out = (void *)&vsm_factory_obj.IStatics_iface;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IToolTipFactory_UWP ) ||
            IsEqualGUID( iid, &IID_IFrameNavigationOptionsFactory_WinUI ))
        {
            *out = (void *)&f->IComposableFactory_iface;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IStoryboardStatics_UWP ))
        {
            *out = (void *)&sb_factory_obj.IStatics_iface;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_ILayoutInformationStatics_UWP ))
        {
            *out = (void *)&layout_info_statics_obj;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IConnectedAnimationServiceStatics_UWP ))
        {
            *out = (void *)&cas_statics_obj;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IBindingOperationsStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IXamlBindingHelperStatics_UWP ))
        {
            *out = f->IBindingOpsStatics_iface.lpVtbl ? (void *)&f->IBindingOpsStatics_iface : (void *)&f->IStatics_iface;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IThicknessHelperStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IThicknessHelperStatics_WinUI ))
        {
            *out = f->IThicknessHelperStatics_iface.lpVtbl ? (void *)&f->IThicknessHelperStatics_iface : (void *)&f->IStatics_iface;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IDurationHelperStatics_UWP ))
        {
            *out = (void *)&uwp_duration_helper_statics_obj;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IWindowsXamlManagerStatics_UWP ))
        {
            *out = (void *)&uwp_wxm_statics_obj;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IGridLengthHelperStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IGridLengthHelperStatics_WinUI ))
        {
            *out = (void *)&uwp_gl_helper_statics_obj;
            return S_OK;
        }
        {
            static const GUID IID_IAppBarButtonStatics2_UWP =
                { 0x7ccd13e6, 0x5301, 0x407f, { 0x87, 0x4e, 0xdc, 0x91, 0x60, 0xaa, 0x07, 0xaf } };
            static const GUID IID_IAppBarToggleButtonStatics2_UWP =
                { 0xfe5aaf96, 0x7929, 0x4da1, { 0xaa, 0x67, 0xcd, 0xdf, 0x73, 0xa3, 0xe4, 0xb5 } };
            if (IsEqualGUID( iid, &IID_IPanelStatics_UWP ) ||
                IsEqualGUID( iid, &IID_ITimelineStatics_UWP ) ||
                IsEqualGUID( iid, &IID_IListViewBaseStatics_UWP ) ||
                IsEqualGUID( iid, &IID_IAppBarButtonStatics_UWP ) ||
                IsEqualGUID( iid, &IID_IAppBarButtonStatics2_UWP ) ||
                IsEqualGUID( iid, &IID_IAppBarToggleButtonStatics_UWP ) ||
                IsEqualGUID( iid, &IID_IAppBarToggleButtonStatics2_UWP ) ||
                IsEqualGUID( iid, &IID_IBitmapIconStatics_UWP ) ||
                IsEqualGUID( iid, &IID_IBitmapIconStatics2_UWP ))
            {
                *out = (void *)&f->IStatics_iface;
                return S_OK;
            }
        }
        if (IsEqualGUID( iid, &IID_IToggleButtonFactory2_UWP ) || /* ISelectorStatics {13300b06-...} */
            IsEqualGUID( iid, &IID_ISelectorStatics_UWP_Real ))
        {
            *out = f->ISelectorStatics_iface.lpVtbl ? (void *)&f->ISelectorStatics_iface : (void *)&f->IStatics_iface;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IButtonBaseStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IButtonBaseStatics_UWP_Alt ) ||
            IsEqualGUID( iid, &IID_IButtonBaseStatics_UWP_Real ))
        {
            *out = f->IButtonBaseStatics_iface.lpVtbl ? (void *)&f->IButtonBaseStatics_iface : (void *)&f->IStatics_iface;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IButtonFactory_UWP ) && wcsstr( f->class_name, L"FlyoutBase" ))
        {
            *out = (void *)&uwp_flyout_base_statics_obj;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IToggleButtonStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IControlStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IRangeBaseStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IAutoSuggestBoxStatics_UWP ) ||
            IsEqualGUID( iid, &IID_ISplitViewStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IContentControlStatics_UWP ) ||
            IsEqualGUID( iid, &IID_ISymbolIconStatics_UWP ))
        {
            *out = f->IDpStatics_iface.lpVtbl ? (void *)&f->IDpStatics_iface : (void *)&f->IStatics_iface;
            return S_OK;
        }
    }
    {
        static const GUID IID_IFontIconSourceStatics_WinUI =
            { 0xc309c231, 0xf7bf, 0x5c06, { 0xa2, 0xd2, 0x56, 0x50, 0x2c, 0xfd, 0x33, 0xe5 } };
        static const GUID IID_IIconSourceStatics_WinUI =
            { 0xeed55973, 0x7e15, 0x575f, { 0xaf, 0x8e, 0xae, 0x2b, 0x9b, 0x97, 0x5d, 0xd7 } };
        static const GUID IID_ISymbolIconSourceStatics_WinUI =
            { 0xfdb6b1c7, 0x33d9, 0x56d0, { 0x98, 0xe5, 0x87, 0x76, 0xaa, 0x1b, 0xb7, 0x9a } };
        static const GUID IID_IBitmapIconSourceStatics_WinUI =
            { 0xf4ba77bd, 0xe13f, 0x583b, { 0xb9, 0xf6, 0x86, 0x2e, 0x73, 0x75, 0x35, 0x17 } };
        static const GUID IID_IImageIconSourceStatics_WinUI =
            { 0x3aae805c, 0xc128, 0x5f0d, { 0xae, 0x43, 0x1b, 0x15, 0x88, 0x91, 0xa1, 0xdd } };
        static const GUID IID_IPathIconSourceStatics_WinUI =
            { 0x95df636b, 0x0dc3, 0x5c94, { 0xba, 0x43, 0x89, 0x80, 0xfd, 0x03, 0x08, 0x40 } };
        static const GUID IID_IAnimatedIconSourceStatics_WinUI =
            { 0x8e4919fc, 0xe8aa, 0x5428, { 0x97, 0x79, 0x6f, 0xe7, 0x16, 0x8a, 0xfa, 0x1c } };
        static const GUID IID_IIconSourceElementStatics_WinUI =
            { 0x2cc2539f, 0x69fc, 0x5160, { 0xab, 0x84, 0x37, 0xe7, 0xe0, 0x4e, 0x26, 0x91 } };
        if (IsEqualGUID( iid, &IID_IFontIconSourceStatics_WinUI ) ||
            IsEqualGUID( iid, &IID_IIconSourceStatics_WinUI ) ||
            IsEqualGUID( iid, &IID_ISymbolIconSourceStatics_WinUI ) ||
            IsEqualGUID( iid, &IID_IBitmapIconSourceStatics_WinUI ) ||
            IsEqualGUID( iid, &IID_IImageIconSourceStatics_WinUI ) ||
            IsEqualGUID( iid, &IID_IPathIconSourceStatics_WinUI ) ||
            IsEqualGUID( iid, &IID_IAnimatedIconSourceStatics_WinUI ) ||
            IsEqualGUID( iid, &IID_IIconSourceElementStatics_WinUI ))
        {
            *out = f->IDpStatics_iface.lpVtbl ? (void *)&f->IDpStatics_iface : (void *)&f->IStatics_iface;
            return S_OK;
        }
    }
    {
        static const GUID IID_IPopupStatics_UWP =
            { 0xaa119f27, 0x2055, 0x483e, { 0xa4, 0xe0, 0x6f, 0x25, 0x58, 0x73, 0x2d, 0x9b } };
        if (IsEqualGUID( iid, &IID_IPopupStatics_UWP ))
        {
            *out = (void *)&f->IStatics_iface;
            return S_OK;
        }
    }
    {
        static const GUID IID_IFrameworkElementAutomationPeerFactory_UWP =
            { 0x0db9b8bc, 0xb812, 0x48e3, { 0xaf, 0x1f, 0xdb, 0xc5, 0x76, 0x00, 0xc3, 0x25 } };
        static const GUID IID_IAutomationPeerStatics_UWP =
            { 0x562f7fb0, 0xa331, 0x4a9c, { 0x9d, 0xec, 0xbf, 0xb7, 0x58, 0x6f, 0xff, 0xff } };
        if (IsEqualGUID( iid, &IID_IFrameworkElementAutomationPeerFactory_UWP ))
        {
            *out = (void *)&f->IComposableFactory_iface;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IAutomationPeerStatics_UWP ))
        {
            *out = (void *)&f->IStatics_iface;
            return S_OK;
        }
    }
    {
        static const GUID IID_IRichEditBoxFactory_UWP =
            { 0x61a1df62, 0x2806, 0x41ed, { 0x88, 0xed, 0xae, 0x21, 0xf4, 0x7a, 0xb4, 0x22 } };
        if (IsEqualGUID( iid, &IID_IRichEditBoxFactory_UWP ))
        {
            *out = (void *)&f->IComposableFactory_iface;
            return S_OK;
        }
    }
    if (IsEqualGUID( iid, &IID_IUIElementStatics_UWP ))
    {
        *out = f->IUIElementStatics_iface.lpVtbl ? (void *)&f->IUIElementStatics_iface : (void *)&f->IStatics_iface;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IUIElementStatics4_UWP ) ||
        IsEqualGUID( iid, &IID_IUIElementStatics6_UWP ) ||
        IsEqualGUID( iid, &IID_IUIElementStatics7_UWP ) ||
        IsEqualGUID( iid, &IID_IUIElementStatics8_UWP ))
    {
        *out = f->IUIElementRoutedStatics_iface.lpVtbl ? (void *)&f->IUIElementRoutedStatics_iface : (void *)&f->IStatics_iface;
        return S_OK;
    }
    {
        static const GUID IID_IGridStatics_UWP3 =
            { 0x64fe2e9f, 0xf951, 0x42b6, { 0xa9, 0xce, 0xbb, 0x17, 0x9a, 0xf1, 0x15, 0x95 } };
        static const GUID IID_IGridStatics_UWP_Real =
            { 0x1e661634, 0x7856, 0x44f4, { 0x89, 0x2e, 0x14, 0xd1, 0x15, 0x5c, 0xa2, 0x10 } };
        static const GUID IID_IGridStatics_WinUI =
            { 0xef9cf81d, 0xa431, 0x50f4, { 0xab, 0xf5, 0x30, 0x23, 0xfe, 0x44, 0x77, 0x04 } };
        if (IsEqualGUID( iid, &IID_IGridStatics_WinUI ))
        {
            *out = f->IGridStatics_WinUI_iface.lpVtbl ? (void *)&f->IGridStatics_WinUI_iface :
                   (f->IGridStatics_iface.lpVtbl ? (void *)&f->IGridStatics_iface : (void *)&f->IStatics_iface);
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IGridStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IGridStatics_UWP2 ) ||
            IsEqualGUID( iid, &IID_IGridStatics_UWP3 ) ||
            IsEqualGUID( iid, &IID_IGridStatics_UWP_Real ))
        {
            *out = f->IGridStatics_iface.lpVtbl ? (void *)&f->IGridStatics_iface : (void *)&f->IStatics_iface;
            return S_OK;
        }
    }
    {
        static const GUID IID_IFocusManagerStatics_UWP =
            { 0x1eccd326, 0x8182, 0x4482, { 0x82, 0x6a, 0x09, 0x18, 0xe9, 0xed, 0x9a, 0xf7 } };
        static const GUID IID_IFocusManagerStatics4_UWP =
            { 0x280edc61, 0x207a, 0x4d7b, { 0xb9, 0x8f, 0xce, 0x16, 0x5e, 0x1b, 0x20, 0x15 } };
        static const GUID IID_IFocusManagerStatics6_UWP =
            { 0x95d6fa97, 0xf0fc, 0x5c32, { 0xb2, 0x9d, 0x07, 0xc0, 0x4e, 0xc9, 0x66, 0xb0 } };
        static const GUID IID_IFocusManagerStatics7_UWP =
            { 0x3546a1b6, 0x20bf, 0x5007, { 0x92, 0x9d, 0xe6, 0xd3, 0x2e, 0x16, 0xaf, 0xe4 } };
        if (IsEqualGUID( iid, &IID_IFocusManagerStatics_UWP ))
        {
            *out = f->IFocusManagerStatics_iface.lpVtbl ? (void *)&f->IFocusManagerStatics_iface : (void *)&f->IStatics_iface;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IFocusManagerStatics4_UWP ))
        {
            *out = (void *)&uwp_fm4_statics_obj;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IFocusManagerStatics6_UWP ) ||
            IsEqualGUID( iid, &IID_IFocusManagerStatics7_UWP ))
        {
            *out = (void *)&uwp_fm6_statics_obj;
            return S_OK;
        }
    }
    {
        static const GUID IID_IButtonStaticsWithFlyout_UWP =
            { 0x90143898, 0xa16c, 0x4759, { 0xb2, 0xf0, 0xa5, 0xf7, 0xe6, 0x25, 0x16, 0x9e } };
        static const GUID IID_IToggleMenuFlyoutItemStatics_UWP =
            { 0x16c724fb, 0x6c1a, 0x4852, { 0x92, 0x58, 0x08, 0xc0, 0x38, 0x36, 0x79, 0x07 } };
        static const GUID IID_IFontIconStatics2_UWP =
            { 0xe6080672, 0x08f8, 0x43d3, { 0x87, 0x90, 0x46, 0x04, 0x29, 0x0c, 0xbe, 0xbd } };
        if (f == &auto_props_factory_obj ||
            f == &feap_factory_obj ||
            IsEqualGUID( iid, &IID_ICanvasStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IScrollViewerStatics_local ) ||
            IsEqualGUID( iid, &IID_IVisualTreeHelperStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IFrameworkElementStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IToggleButtonStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IButtonStaticsWithFlyout_UWP ) ||
            IsEqualGUID( iid, &IID_IToggleMenuFlyoutItemStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IFontIconStatics2_UWP ))
        {
            *out = (void *)&f->IStatics_iface;
            return S_OK;
        }
    }
    {
        static const GUID IID_IRangeBaseFactory_UWP =
            { 0x389b7c71, 0x5220, 0x42b2, { 0x99, 0x92, 0x26, 0x90, 0xc1, 0xa6, 0x70, 0x30 } };
        static const GUID IID_IRangeBaseFactory_WinUI =
            { 0x41c205e2, 0x4422, 0x5dca, { 0x9b, 0x49, 0xe3, 0x12, 0x10, 0xea, 0x39, 0x6c } };
        static const GUID IID_IProgressBarFactory_WinUI =
            { 0x189826ad, 0xf6f2, 0x533e, { 0x9d, 0xdb, 0xb6, 0x60, 0x0e, 0x88, 0x67, 0x5b } };
        static const GUID IID_IProgressRingFactory_WinUI =
            { 0x092fa98c, 0x62a7, 0x5dbc, { 0x9a, 0x85, 0x3e, 0x55, 0x6b, 0xa8, 0x1f, 0x79 } };
        static const GUID IID_IMediaPlayerElementFactory_UWP =
            { 0x77e525c3, 0xeb17, 0x4b8d, { 0x88, 0x9d, 0x1e, 0xa8, 0xab, 0xdb, 0xd4, 0xef } };
        static const GUID IID_ISwapChainPanelFactory_UWP =
            { 0xf38f8d7f, 0x1a48, 0x49cb, { 0x86, 0xd2, 0x10, 0xea, 0xaa, 0xf6, 0xfd, 0x70 } };
        static const GUID IID_ISwapChainPanelFactory_WinUI =
            { 0x38d00b69, 0x5759, 0x5f37, { 0x9e, 0x1c, 0x3a, 0xe0, 0xd4, 0x28, 0x8b, 0x26 } };
        static const GUID IID_IFontIconFactory_UWP =
            { 0x1c781b6b, 0x37bf, 0x4ddc, { 0xa1, 0xa8, 0x1b, 0x77, 0xdb, 0x3c, 0xf0, 0xea } };
        if (IsEqualGUID( iid, &IID_IRangeBaseFactory_UWP ) ||
            IsEqualGUID( iid, &IID_IRangeBaseFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IProgressBarFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IProgressRingFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IMediaPlayerElementFactory_UWP ) ||
            IsEqualGUID( iid, &IID_ISwapChainPanelFactory_UWP ) ||
            IsEqualGUID( iid, &IID_ISwapChainPanelFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IFontIconFactory_UWP ))
        {
            *out = (void *)&f->IComposableFactory_iface;
            return S_OK;
        }
    }
    {
        static const GUID IID_IBitmapImageFactory_UWP =
            { 0xc9132978, 0x4810, 0x4e5e, { 0x80, 0x87, 0x03, 0x67, 0x1e, 0xe6, 0x0d, 0x85 } };
        static const GUID IID_IBitmapImageFactory_WinUI =
            { 0xf037e0e9, 0xf229, 0x522e, { 0x95, 0xc9, 0xda, 0x22, 0x11, 0xa1, 0x4b, 0x05 } };
        if ((IsEqualGUID( iid, &IID_IBitmapImageFactory_UWP ) ||
             IsEqualGUID( iid, &IID_IBitmapImageFactory_WinUI )) && f->IBitmapImageFactory_iface.lpVtbl)
        {
            *out = (void *)&f->IBitmapImageFactory_iface;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IFontFamilyFactory_UWP ) && f->IFontFamilyFactory_iface.lpVtbl)
        {
            *out = (void *)&f->IFontFamilyFactory_iface;
            return S_OK;
        }
        {
            static const GUID IID_IInputScopeNameFactory_UWP =
                { 0x4a40bb52, 0x4bd7, 0x4e54, { 0x86, 0x17, 0x1c, 0xda, 0x8a, 0x1e, 0xda, 0x7f } };
            if (IsEqualGUID( iid, &IID_IInputScopeNameFactory_UWP ) && f->IInputScopeNameFactory_iface.lpVtbl)
            {
                *out = (void *)&f->IInputScopeNameFactory_iface;
                return S_OK;
            }
        }
    }
{
    static const GUID IID_IFlyoutBaseFactory_UWP_Real =
        { 0x1c3363d7, 0xfca7, 0x407e, { 0x92, 0x0e, 0x70, 0xe1, 0x5e, 0x9f, 0x0b, 0xf1 } };
    static const GUID IID_IVisualStateManagerFactory_UWP_Real =
        { 0x85e598fd, 0xa575, 0x47b6, { 0x9e, 0x30, 0x38, 0x3c, 0xd0, 0x85, 0x85, 0xf2 } };
    static const GUID IID_IListViewItemFactory_UWP =
        { 0xf431073d, 0x9cac, 0x42a2, { 0x82, 0xdf, 0x0f, 0x44, 0x90, 0xbc, 0x4e, 0x2e } };
    static const GUID IID_ISelectorItemFactory_UWP =
        { 0x2a353ab8, 0xcbe9, 0x4303, { 0x92, 0xe7, 0xc8, 0x90, 0x6e, 0x21, 0x83, 0x92 } };
    static const GUID IID_IThemeShadowFactory_UWP =
        { 0x2e71465d, 0x0f67, 0x590e, { 0x83, 0x1b, 0x7e, 0x5e, 0x2a, 0x32, 0xb7, 0x78 } };
    static const GUID IID_IBitmapIconFactory_UWP =
        { 0x9745026b, 0xb742, 0x4a89, { 0xa5, 0xd7, 0xa0, 0xe5, 0xfb, 0x80, 0x9a, 0xf1 } };
    static const GUID IID_IToggleButtonFactory_UWP_Real =
        { 0xd56aa2fc, 0xfc7f, 0x449c, { 0x98, 0x55, 0x7a, 0x10, 0x55, 0xd6, 0x68, 0xa8 } };
    if (IsEqualGUID( iid, &IID_IFrameFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IPageFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IUserControlFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IContentControlFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IContentControlFactory_UWP2 ) ||
        IsEqualGUID( iid, &IID_IControlFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IUIElementFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IFrameworkElementFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IDependencyObjectFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IButtonFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IButtonBaseFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IToggleButtonFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IToggleButtonFactory_UWP_Real ) ||
        IsEqualGUID( iid, &IID_IPanelFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IPanelFactory_UWP2 ) ||
        IsEqualGUID( iid, &IID_IPanelFactory_WinUI3 ) ||
        IsEqualGUID( iid, &IID_IGridFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IGridFactory_WinUI ) ||
        IsEqualGUID( iid, &IID_IStackPanelFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IStackPanelFactory_WinUI ) ||
        IsEqualGUID( iid, &IID_IListViewFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IComboBoxFactory_local ) ||
        IsEqualGUID( iid, &IID_ISolidColorBrushFactory_local ) ||
        IsEqualGUID( iid, &IID_ISolidColorBrushFactory_WinUI3 ) ||
        IsEqualGUID( iid, &IID_IXamlLightFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IContentPresenterFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IXamlCompositionBrushBaseFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IFlyoutBaseFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IFlyoutBaseFactory_UWP_Real ) ||
        IsEqualGUID( iid, &IID_IMenuFlyoutFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IBitmapIconSourceFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IIconSourceElementFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IStateTriggerBaseFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IMenuFlyoutItemBaseFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IMenuFlyoutItemFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IMenuFlyoutSeparatorFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IMarkupExtensionFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IRoutedEventArgsFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IRoutedEventArgsFactory_WinUI3 ) ||
        IsEqualGUID( iid, &IID_IBindingFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IRelativeSourceFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IRadioButtonFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IPropertyPathFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IDependencyObjectCollectionFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IVisualStateManagerFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IVisualStateManagerFactory_UWP_Real ) ||
        IsEqualGUID( iid, &IID_IListViewItemFactory_UWP ) ||
        IsEqualGUID( iid, &IID_ISelectorItemFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IThemeShadowFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IBitmapIconFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IDataTemplateSelectorFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IStyleSelectorFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IStyleSelectorFactory_UWP2 ) ||
        IsEqualGUID( iid, &IID_IStateTriggerBaseFactory2_UWP ) ||
        IsEqualGUID( iid, &IID_IDesktopWindowXamlSourceFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IDispatcherTimerFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IKeyboardAcceleratorFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IContentDialogFactory_UWP ))
    {
        *out = (void *)&f->IComposableFactory_iface;
        return S_OK;
    }
    {
        static const GUID IID_IDependencyObjectFactory_WinUI =
            { 0x936b614c, 0x475f, 0x5d7d, { 0xb3, 0xf7, 0xbf, 0x1f, 0xbe, 0xa2, 0x81, 0x26 } };
        static const GUID IID_IDataTemplateFactory_WinUI =
            { 0xd8e8249d, 0x305b, 0x5ca5, { 0xac, 0xf8, 0x3e, 0x1b, 0xef, 0xfd, 0x02, 0x19 } };
        static const GUID IID_ICommandBarFactory_WinUI =
            { 0x8d4079c3, 0xfa0a, 0x5bb1, { 0xb4, 0x5d, 0x49, 0x9c, 0x37, 0x87, 0x61, 0xb4 } };
        static const GUID IID_IKeyboardAcceleratorFactory_WinUI =
            { 0xca1d410a, 0xaf2a, 0x51b9, { 0xa1, 0xde, 0x6c, 0x0a, 0xf9, 0xf3, 0xb5, 0x98 } };
        static const GUID IID_IAppBarFactory_WinUI =
            { 0x66b96b53, 0x755b, 0x5472, { 0xb2, 0xc4, 0x86, 0x24, 0xe9, 0x77, 0xd6, 0x5b } };
        static const GUID IID_IAppBarStatics_WinUI =
            { 0x0dc7172c, 0xa03d, 0x5ae4, { 0x95, 0x38, 0xff, 0xd8, 0x04, 0x82, 0x3b, 0xce } };
        if (IsEqualGUID( iid, &IID_IDependencyObjectFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IDataTemplateFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_ICommandBarFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IKeyboardAcceleratorFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IAppBarFactory_WinUI ))
        {
            *out = (void *)&f->IComposableFactory_iface;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IAppBarStatics_WinUI ))
        {
            *out = (void *)&f->IStatics_iface;
            return S_OK;
        }
    }
    {
        static const GUID IID_IContentDialogFactory_WinUI =
            { 0xa05b3ad7, 0xc60e, 0x545a, { 0x9e, 0xe4, 0xf0, 0x98, 0x22, 0x0e, 0xd8, 0x16 } };
        static const GUID IID_IDispatcherTimerFactory_WinUI =
            { 0x1bcb3166, 0x22e4, 0x50bf, { 0xa5, 0xa2, 0xb7, 0x8c, 0xa4, 0x37, 0x7b, 0xd0 } };
        static const GUID IID_IBindingFactory_WinUI =
            { 0xcb2de749, 0xb115, 0x5f67, { 0xb6, 0x4a, 0x79, 0x7d, 0x54, 0x88, 0x5d, 0x5c } };
        static const GUID IID_IDataTemplateSelectorFactory_WinUI =
            { 0x43217eda, 0x6f7f, 0x5b80, { 0xa7, 0x0b, 0x94, 0x45, 0x11, 0xb3, 0x54, 0xab } };
        static const GUID IID_IPageFactory_WinUI_loc =
            { 0xff4357d5, 0xddcd, 0x5129, { 0x9d, 0x0f, 0xd8, 0xae, 0xd2, 0xad, 0xc1, 0xa9 } };
        static const GUID IID_IFontIconSourceFactory_WinUI =
            { 0xbb40eeee, 0x64d1, 0x5133, { 0xb1, 0xd6, 0xae, 0x13, 0xc2, 0x1b, 0x66, 0x78 } };
        static const GUID IID_IBitmapIconSourceFactory_WinUI =
            { 0x7d484c14, 0xf5f6, 0x5e39, { 0xb4, 0xe4, 0xb6, 0x10, 0x8d, 0x2e, 0xe0, 0x95 } };
        static const GUID IID_ISymbolIconSourceFactory_WinUI =
            { 0xafbf55fa, 0xff79, 0x552a, { 0xa3, 0xa1, 0x48, 0xe2, 0xef, 0x17, 0x15, 0x2a } };
        static const GUID IID_IImageIconSourceFactory_WinUI =
            { 0x24f76321, 0x71bd, 0x530a, { 0x8c, 0xc8, 0x3f, 0x61, 0x5c, 0xd1, 0x43, 0x7a } };
        static const GUID IID_IPathIconSourceFactory_WinUI =
            { 0x9fefe31e, 0x5ab6, 0x5394, { 0xa6, 0xef, 0x67, 0x2f, 0x17, 0x4d, 0x33, 0x3b } };
        static const GUID IID_IAnimatedIconSourceFactory_WinUI =
            { 0xae8fb7de, 0x7ec2, 0x5ae2, { 0xb4, 0x61, 0xbe, 0xad, 0x57, 0x04, 0x20, 0xfa } };
        static const GUID IID_IIconSourceFactory_WinUI =
            { 0xe8bc19c6, 0x9a64, 0x5c54, { 0x93, 0x38, 0xe1, 0x8e, 0x07, 0x68, 0x75, 0xbf } };
        static const GUID IID_IIconSourceElementFactory_WinUI =
            { 0x13e1a240, 0xad47, 0x51ae, { 0x96, 0x32, 0x71, 0x5f, 0x4b, 0x7e, 0xa5, 0x2e } };
        static const GUID IID_IMenuFlyoutFactory_WinUI =
            { 0xa3d225de, 0x6b35, 0x5442, { 0xb6, 0xc9, 0x06, 0xfd, 0x24, 0x13, 0x9a, 0x63 } };
        static const GUID IID_IMenuFlyoutItemFactory_WinUI =
            { 0x9c3c9a1f, 0x89af, 0x521a, { 0x81, 0xa5, 0x8a, 0x01, 0xdb, 0x7a, 0x79, 0xaf } };
        static const GUID IID_IMenuFlyoutItemBaseFactory_WinUI =
            { 0x33f4ead3, 0xab54, 0x505d, { 0xbc, 0x5f, 0x45, 0xe7, 0xc3, 0x5f, 0x20, 0xf8 } };
        static const GUID IID_IMenuFlyoutSeparatorFactory_WinUI =
            { 0x26156c9c, 0x95ef, 0x5e55, { 0x83, 0x42, 0x77, 0x3f, 0xc4, 0x3b, 0xaa, 0xc3 } };
        if (IsEqualGUID( iid, &IID_IDispatcherTimerFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IContentDialogFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IBindingFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IDataTemplateSelectorFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IPageFactory_WinUI_loc ) ||
            IsEqualGUID( iid, &IID_IFontIconSourceFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IBitmapIconSourceFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_ISymbolIconSourceFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IImageIconSourceFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IPathIconSourceFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IAnimatedIconSourceFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IIconSourceFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IIconSourceElementFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IMenuFlyoutFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IMenuFlyoutItemFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IMenuFlyoutItemBaseFactory_WinUI ) ||
            IsEqualGUID( iid, &IID_IMenuFlyoutSeparatorFactory_WinUI ))
        {
            *out = (void *)&f->IComposableFactory_iface;
            return S_OK;
        }
    }
    }
    if (IsEqualGUID( iid, &IID_ISwapChainPanelNative_UWP ) ||
        IsEqualGUID( iid, &IID_ISwapChainPanelNative2_UWP ))
    {
        *out = f->ISwapChainPanelNative2_iface.lpVtbl ? (void *)&f->ISwapChainPanelNative2_iface : (void *)&f->IStatics_iface;
        return S_OK;
    }
    {
        static const GUID IID_ISwapChainPanelStatics_WinUI =
            { 0xd83b0621, 0xaaca, 0x534b, { 0xaf, 0xde, 0x53, 0x70, 0x16, 0x71, 0x76, 0xb5 } };
        static const GUID IID_ISwapChainPanelNative_WinUI =
            { 0x63aad0b8, 0x7c24, 0x40ff, { 0x85, 0xa8, 0x64, 0x0d, 0x94, 0x4c, 0xc3, 0x25 } };
        static const GUID IID_ISwapChainPanelNative2_IDL =
            { 0xd2521730, 0x6d90, 0x4ae7, { 0xaf, 0x63, 0x40, 0x09, 0x49, 0xbf, 0x6b, 0x9d } };
        if (IsEqualGUID( iid, &IID_ISwapChainPanelStatics_WinUI ))
        {
            *out = (void *)&f->IStatics_iface;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_ISwapChainPanelNative_WinUI ) ||
            IsEqualGUID( iid, &IID_ISwapChainPanelNative2_IDL ))
        {
            *out = f->ISwapChainPanelNative2_iface.lpVtbl ? (void *)&f->ISwapChainPanelNative2_iface : (void *)&f->IStatics_iface;
            return S_OK;
        }
    }
    {
        static const GUID IID_IXamlMarkupHelperStatics_UWP =
            { 0xc9bc3725, 0xf34f, 0x445c, { 0x81, 0xa2, 0x6b, 0x72, 0xa5, 0xe8, 0xf0, 0x72 } };
        if (IsEqualGUID( iid, &IID_IXamlMarkupHelperStatics_UWP ))
        {
            *out = f->IXamlMarkupHelperStatics_iface.lpVtbl ? (void *)&f->IXamlMarkupHelperStatics_iface : (void *)&f->IStatics_iface;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_ILoadedImageSurfaceStatics_UWP ))
        {
            *out = (void *)&uwp_lis_statics_obj;
            return S_OK;
        }
    }
    {
        static const GUID IID_IAccessKeyManagerStatics_UWP =
            { 0x4ca0efe6, 0xd9c8, 0x4ebc, { 0xb4, 0xc7, 0x30, 0xd1, 0x83, 0x8a, 0x81, 0xf1 } };
        static const GUID IID_IAccessKeyManagerStatics2_UWP =
            { 0x9b9f1b90, 0x3f2d, 0x45d2, { 0x91, 0x3d, 0x47, 0x88, 0x76, 0xa2, 0xe8, 0x95 } };
        static const GUID IID_ITabViewStatics_WinUI =
            { 0xe7e83685, 0xeedf, 0x5106, { 0x94, 0x29, 0x88, 0x44, 0x35, 0xab, 0x16, 0x6b } };
        static const GUID IID_ITeachingTipStatics_WinUI =
            { 0xa3ecd47d, 0x2972, 0x5d19, { 0xa6, 0x2e, 0xdd, 0xfb, 0xc5, 0xe1, 0xad, 0x57 } };
        static const GUID IID_ITabViewItemStatics_WinUI =
            { 0xb64c2423, 0x7e56, 0x5d41, { 0x8a, 0x84, 0x1e, 0xe2, 0x8f, 0x98, 0x26, 0xa4 } };
        static const GUID IID_IToggleMenuFlyoutItemFactory_UWP =
            { 0xa151966f, 0x3bf7, 0x46b6, { 0xb6, 0x1c, 0x9b, 0x2c, 0x1b, 0xa6, 0x88, 0x43 } };
        static const GUID IID_IPathIconFactory_UWP =
            { 0xaf9d9652, 0x9c5d, 0x4a37, { 0x9e, 0x1a, 0x04, 0x4a, 0xbe, 0xef, 0x79, 0x2b } };
        static const GUID IID_IFontIconStatics_UWP =
            { 0xa4528b17, 0xb084, 0x4bd5, { 0xaa, 0xb4, 0xfe, 0xae, 0x9d, 0x3b, 0x5d, 0x26 } };
        static const GUID IID_IDataTemplateStatics_UWP =
            { 0x8af77d73, 0xaa01, 0x471e, { 0xbe, 0xdd, 0x8b, 0xad, 0x86, 0x21, 0x9b, 0x77 } };
        static const GUID IID_IIconElementStatics_UWP =
            { 0xbe19a623, 0x77cf, 0x472f, { 0x82, 0xea, 0x04, 0x78, 0x01, 0xd1, 0x20, 0x12 } };
        if (IsEqualGUID( iid, &IID_IToggleMenuFlyoutItemFactory_UWP ) ||
            IsEqualGUID( iid, &IID_IPathIconFactory_UWP ))
        {
            *out = (void *)&f->IComposableFactory_iface;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IAccessKeyManagerStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IAccessKeyManagerStatics2_UWP ) ||
            IsEqualGUID( iid, &IID_ITabViewStatics_WinUI ) ||
            IsEqualGUID( iid, &IID_ITeachingTipStatics_WinUI ) ||
            IsEqualGUID( iid, &IID_ITabViewItemStatics_WinUI ) ||
            IsEqualGUID( iid, &IID_IIconElementStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IFontIconStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IDataTemplateStatics_UWP ))
        {
            *out = (void *)&f->IStatics_iface;
            return S_OK;
        }
    }
    if (f->class_name && !wcscmp( f->class_name, L"Windows.UI.Xaml.Resources.CustomXamlResourceLoader" ))
    {
        if (IsEqualGUID( iid, &IID_ICustomXamlResourceLoaderStatics_UWP ))
        {
            *out = &cxrl_stat_obj;
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_ICustomXamlResourceLoaderFactory_UWP ))
        {
            *out = &cxrl_fac_obj;
            return S_OK;
        }
    }
    if (f->class_name && !wcscmp( f->class_name, L"Windows.UI.Xaml.Navigation.PageStackEntry" ))
    {
        if (IsEqualGUID( iid, &IID_IPageStackEntryFactory_UWP ))
        {
            *out = &pse_fac_obj;
            return S_OK;
        }
    }
    TRACE( "uwp_cf_QI(%s) unknown iid %s -> E_NOINTERFACE\n",
           debugstr_w(f->class_name), debugstr_guid(iid) );
    *out = NULL;
    return E_NOINTERFACE;
}
ULONG WINAPI uwp_cf_AddRef( IActivationFactory *iface ) { return 2; }
ULONG WINAPI uwp_cf_Release( IActivationFactory *iface ) { return 1; }
HRESULT WINAPI uwp_cf_GetIids( IActivationFactory *iface, ULONG *cnt, IID **iids )
{
    if (cnt) *cnt = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
HRESULT WINAPI uwp_cf_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    struct uwp_class_factory *f = uwp_cf_from_any( iface );
    const WCHAR *cls = f ? f->class_name : L"Windows.UI.Xaml.FrameworkElement";
    return WindowsCreateString( cls, wcslen(cls), name );
}
HRESULT WINAPI uwp_cf_GetTrustLevel( IActivationFactory *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI uwp_cf_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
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
    TRACE( "uwp_cf_CreateInstance(%s, outer=%p, inner=%p, inst=%p)\n", debugstr_w(cls), outer, inner, instance );
    return uwp_element_create( cls, outer, inner, instance );
}

static HRESULT WINAPI uwp_cf_dp_prop( void *iface, void **out )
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

static const GUID IID_IUIElementStatics4_UWP =
    { 0x5d1157a0, 0x0588, 0x4b15, { 0x89, 0x5c, 0x76, 0x99, 0x5c, 0x45, 0x8d, 0x83 } };
static const GUID IID_IUIElementStatics6_UWP =
    { 0x62809849, 0x2689, 0x4266, { 0xba, 0x3b, 0x3c, 0x5e, 0x86, 0xc3, 0xa8, 0x26 } };
static const GUID IID_IUIElementStatics7_UWP =
    { 0x933e9348, 0xb1e5, 0x4005, { 0x8d, 0x3a, 0x29, 0xba, 0xb9, 0xe7, 0xb9, 0x73 } };
static const GUID IID_IUIElementStatics8_UWP =
    { 0xa6890878, 0x664e, 0x4679, { 0x9c, 0x6b, 0x96, 0x67, 0x25, 0x16, 0x2f, 0x59 } };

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
struct fm_focus_result
{
    const void *lpVtbl;
    LONG ref;
    boolean succeeded;
};
static HRESULT WINAPI fm_res_QI( void *iface, REFIID iid, void **out )
{
    static const GUID IID_IFocusMovementResult =
        { 0x3d6f5f61, 0x754c, 0x4399, { 0x98, 0x43, 0x7a, 0x50, 0x85, 0x31, 0xb5, 0xe0 } };
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IFocusMovementResult ))
    {
        *out = iface;
        InterlockedIncrement( &((struct fm_focus_result *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI fm_res_AddRef( void *iface ) { return InterlockedIncrement( &((struct fm_focus_result *)iface)->ref ); }
static ULONG WINAPI fm_res_Release( void *iface )
{
    struct fm_focus_result *r = iface;
    ULONG ref = InterlockedDecrement( &r->ref );
    if (!ref) free( r );
    return ref;
}
static HRESULT WINAPI fm_res_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI fm_res_GetRuntimeClassName( void *iface, HSTRING *n )
{ return WindowsCreateString( L"Windows.UI.Xaml.Input.FocusMovementResult", 41, n ); }
static HRESULT WINAPI fm_res_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI fm_res_get_Succeeded( void *iface, boolean *val )
{
    struct fm_focus_result *r = iface;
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
};
static HRESULT WINAPI fm_op_QI( void *iface, REFIID iid, void **out )
{
    struct fm_async_op *impl = CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_op );
    static const GUID IID_IAsyncOp_FocusMovementResult =
        { 0xc5798ff6, 0x6406, 0x5781, { 0x86, 0x41, 0x5a, 0x02, 0x80, 0x47, 0x23, 0xd8 } };
    static const GUID IID_IAsyncInfo_local =
        { 0x00000036, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IAsyncOp_FocusMovementResult ))
    {
        *out = &impl->lpVtbl_op;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAsyncInfo_local ))
    {
        *out = &impl->lpVtbl_info;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI fm_op_AddRef( void *iface )
{ return InterlockedIncrement( &CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_op )->ref ); }
static ULONG WINAPI fm_op_Release( void *iface )
{
    struct fm_async_op *impl = CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_op );
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r) { if (impl->handler) IUnknown_Release( (IUnknown *)impl->handler ); free( impl ); }
    return r;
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
    *out = res;
    return S_OK;
}
static HRESULT WINAPI fm_info_QI( void *iface, REFIID iid, void **out )
{ return fm_op_QI( &CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_info )->lpVtbl_op, iid, out ); }
static ULONG WINAPI fm_info_AddRef( void *iface )
{ return fm_op_AddRef( &CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_info )->lpVtbl_op ); }
static ULONG WINAPI fm_info_Release( void *iface )
{ return fm_op_Release( &CONTAINING_RECORD( iface, struct fm_async_op, lpVtbl_info )->lpVtbl_op ); }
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
static struct uwp_fm4_statics_s uwp_fm4_statics_obj = { uwp_fm4_statics_vtbl };
static const void *uwp_fm6_statics_vtbl[16];
static struct uwp_fm4_statics_s uwp_fm6_statics_obj = { uwp_fm6_statics_vtbl };

static HRESULT WINAPI uwp_fm4_QI( void *iface, REFIID iid, void **out )
{
    static const GUID IID_IFocusManagerStatics4_UWP =
        { 0x280edc61, 0x207a, 0x4d7b, { 0xb9, 0x8f, 0xce, 0x16, 0x5e, 0x1b, 0x20, 0x15 } };
    static const GUID IID_IFocusManagerStatics6_UWP =
        { 0x95d6fa97, 0xf0fc, 0x5c32, { 0xb2, 0x9d, 0x07, 0xc0, 0x4e, 0xc9, 0x66, 0xb0 } };
    static const GUID IID_IFocusManagerStatics7_UWP =
        { 0x3546a1b6, 0x20bf, 0x5007, { 0x92, 0x9d, 0xe6, 0xd3, 0x2e, 0x16, 0xaf, 0xe4 } };
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IActivationFactory ) ||
        IsEqualGUID( iid, &IID_IFocusManagerStatics4_UWP ))
    {
        *out = &uwp_fm4_statics_obj;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IFocusManagerStatics6_UWP ) ||
        IsEqualGUID( iid, &IID_IFocusManagerStatics7_UWP ))
    {
        *out = &uwp_fm6_statics_obj;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI uwp_fm4_AddRef( void *iface ) { return 2; }
static ULONG WINAPI uwp_fm4_Release( void *iface ) { return 1; }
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
    [0] = uwp_fm4_QI,
    [1] = uwp_fm4_AddRef,
    [2] = uwp_fm4_Release,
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

const void *uwp_cf_comp_vtbl[64] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_cf_CreateInstance,
    [7] = uwp_cf_CreateInstance,
    [8] = uwp_cf_CreateInstance,
    [9] = uwp_cf_CreateInstance,
    [10 ... 63] = uwp_generic_noop,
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

static HRESULT WINAPI comp_target_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IMarshal ) ||
        IsEqualGUID( iid, &IID_IReferenceTracker_UWP ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget_UWP ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget_UWP2 ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    TRACE( "comp_target_QI iid=%s\n", debugstr_guid( iid ) );
    *out = (void *)&comp_target_statics_obj;
    return S_OK;
}

static const GUID IID_IRenderingEventArgs_UWP =
    { 0x58b55d6d, 0x50a6, 0x435e, { 0x96, 0x9c, 0xf0, 0xe8, 0x18, 0xa9, 0x6e, 0x35 } };

static HRESULT WINAPI rendering_args_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IRenderingEventArgs_UWP ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI rendering_args_get_RenderingTime( void *iface, INT64 *val )
{
    if (val) *val = (INT64)GetTickCount64() * 10000;
    return S_OK;
}
static const void *rendering_args_vtbl[] =
{
    rendering_args_QI, ecp_AddRef, ecp_Release, ecp_GetIids, ecp_GetRuntimeClassName, ecp_GetTrustLevel,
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
    [1] = ecp_AddRef,
    [2] = ecp_Release,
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
static const void *comp_target_statics_obj = comp_target_statics_vtbl;

IActivationFactory *xaml_get_comp_target_factory( void )
{
    return (IActivationFactory *)&comp_target_statics_obj;
}

/* Microsoft.UI.Content.ContentExternalOutputLink bridge -> PlacementVisual + IDCompositionTarget */
struct xaml_ceol
{
    const void *link_vtbl;
    const void *target_vtbl;
    LONG ref;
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

static HRESULT WINAPI ceol_QueryInterface( void *iface, REFIID iid, void **out )
{
    static const GUID IID_IDCompositionTarget_local =
        { 0xeacdd04c, 0x117e, 0x4e17, { 0x88, 0xf4, 0xd1, 0xb1, 0x2b, 0x0e, 0x3d, 0x89 } };
    static const GUID IID_IDCompositionVisual2_local =
        { 0xe8de1639, 0x4331, 0x4b26, { 0xbc, 0x5f, 0x6a, 0x32, 0x1d, 0x34, 0x7a, 0x85 } };
    static const GUID IID_IContentExternalOutputLink_WinUI3 =
        { 0x1054bf83, 0xb35b, 0x5fde, { 0x8d, 0xd7, 0xac, 0x3b, 0xb3, 0xe6, 0xce, 0x27 } };
    struct xaml_ceol *impl = ceol_from_link( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IContentExternalOutputLink_WinUI3 ))
    {
        InterlockedIncrement( &impl->ref );
        *out = &impl->link_vtbl;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IDCompositionTarget_local ))
    {
        InterlockedIncrement( &impl->ref );
        *out = &impl->target_vtbl;
        TRACE( "ceol_QueryInterface -> IDCompositionTarget %p (dcomp_vis=%p)\n", *out, impl->placement_dcomp_vis );
        return S_OK;
    }
    if ((IsEqualGUID( iid, &IID_IDCompositionVisual_local ) ||
         IsEqualGUID( iid, &IID_IDCompositionVisual2_local )) && impl->placement_dcomp_vis)
    {
        HRESULT hr = IDCompositionVisual_QueryInterface( impl->placement_dcomp_vis, iid, out );
        TRACE( "ceol_QueryInterface -> IDCompositionVisual %p hr=%#lx\n", *out, hr );
        return hr;
    }
    TRACE( "ceol_QueryInterface unsupported iid %s\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI ceol_AddRef( void *iface )
{
    return InterlockedIncrement( &ceol_from_link( iface )->ref );
}
static ULONG WINAPI ceol_Release( void *iface )
{
    struct xaml_ceol *impl = ceol_from_link( iface );
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r)
    {
        if (impl->placement_dcomp_vis) IDCompositionVisual_Release( impl->placement_dcomp_vis );
        if (impl->placement_visual) __x_ABI_CWindows_CUI_CComposition_CIContainerVisual_Release( impl->placement_visual );
        free( impl );
    }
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
    return InterlockedIncrement( &ceol_from_target( iface )->ref );
}
static ULONG WINAPI ceol_target_Release( void *iface )
{
    struct xaml_ceol *impl = ceol_from_target( iface );
    return ceol_Release( &impl->link_vtbl );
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
    impl->ref = 1;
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

static const void *ceol_statics_obj;
static HRESULT WINAPI ceol_statics_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IMarshal ) ||
        IsEqualGUID( iid, &IID_IReferenceTracker_UWP ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget_UWP ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget_UWP2 ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    *out = (void *)&ceol_statics_obj;
    return S_OK;
}
static const void *ceol_statics_vtbl[8] =
{
    [0] = ceol_statics_QI,
    [1] = ecp_AddRef,
    [2] = ecp_Release,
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
const void *scb_factory_vtbl[16] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = scb_factory_CreateInstanceWithColor,
    [7 ... 15] = uwp_generic_noop,
};
struct uwp_class_factory scb_factory_obj =
    { {(const struct IActivationFactoryVtbl *)uwp_cf_act_vtbl}, {(const struct IInspectableVtbl *)scb_factory_vtbl}, {(const struct IInspectableVtbl *)uwp_cf_statics_vtbl}, L"Windows.UI.Xaml.Media.SolidColorBrush", { NULL } };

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
