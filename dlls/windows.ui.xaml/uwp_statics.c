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

struct uwp_class_factory *uwp_cf_from_any( void *iface )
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

__x_ABI_CWindows_CUI_CComposition_CICompositor *ecp_get_compositor( void )
{
    InitOnceExecuteOnce( &g_ecp_compositor_once, ecp_init_compositor_cb, NULL, NULL );
    return g_ecp_compositor;
}

static const void *ecp_statics_obj;
static const void *ecp_statics_winui_obj;
static const void *ecp_statics2_obj;
static const void *layout_info_statics_obj;

/* Phase A4b: standalone statics helpers run through winrt_object.h flat
 * cores.  The fixed objects keep their historical raw vtbl-pointer slot
 * variables (one flat slot at offset 0); the core base is the slot address,
 * so canonical identity and flat faces return the exact pointers the old
 * hand-written QI chains returned. */
static HRESULT WINAPI statics_decline_tracker( struct winrt_obj *obj, REFIID iid, void **out )
{
    (void)obj; (void)iid; (void)out;
    return E_NOINTERFACE;
}

static struct winrt_obj ecp_statics_core;
static struct winrt_obj ecp_statics_winui_core;
static struct winrt_obj ecp_statics2_core;
static struct winrt_obj layout_info_statics_core;

static const struct winrt_flat_face_entry ecp_statics_faces[] =
{
    { &IID_IActivationFactory, 0 },
    { &IID_IElementCompositionPreviewStatics_UWP, 0 },
};
static const GUID *const ecp_statics_reject_iids[] =
{
    &IID_IElementCompositionPreviewStatics2_UWP,
    &IID_IElementCompositionPreviewStatics_WinUI3,
    &IID_IElementCompositionPreviewStatics_WinUI3_v2,
};
static const struct winrt_type ecp_statics_type =
{
    "Windows.UI.Xaml.Hosting.ElementCompositionPreview",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    ecp_statics_reject_iids,
    ARRAY_SIZE( ecp_statics_reject_iids ),
    ecp_statics_faces,
    ARRAY_SIZE( ecp_statics_faces ),
};

static const struct winrt_flat_face_entry ecp_statics_winui_faces[] =
{
    { &IID_IActivationFactory, 0 },
    { &IID_IElementCompositionPreviewStatics_WinUI3, 0 },
    { &IID_IElementCompositionPreviewStatics_WinUI3_v2, 0 },
};
static const GUID *const ecp_statics_winui_reject_iids[] =
{
    &IID_IElementCompositionPreviewStatics_UWP,
    &IID_IElementCompositionPreviewStatics2_UWP,
};
static const struct winrt_type ecp_statics_winui_type =
{
    "Microsoft.UI.Xaml.Hosting.ElementCompositionPreview",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    ecp_statics_winui_reject_iids,
    ARRAY_SIZE( ecp_statics_winui_reject_iids ),
    ecp_statics_winui_faces,
    ARRAY_SIZE( ecp_statics_winui_faces ),
};

static const struct winrt_flat_face_entry ecp_statics2_faces[] =
{
    { &IID_IActivationFactory, 0 },
    { &IID_IElementCompositionPreviewStatics2_UWP, 0 },
};
static const GUID *const ecp_statics2_reject_iids[] =
{
    &IID_IElementCompositionPreviewStatics_UWP,
    &IID_IElementCompositionPreviewStatics_WinUI3,
    &IID_IElementCompositionPreviewStatics_WinUI3_v2,
};
static const struct winrt_type ecp_statics2_type =
{
    "Windows.UI.Xaml.Hosting.ElementCompositionPreview statics2",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    ecp_statics2_reject_iids,
    ARRAY_SIZE( ecp_statics2_reject_iids ),
    ecp_statics2_faces,
    ARRAY_SIZE( ecp_statics2_faces ),
};

static const struct winrt_flat_face_entry layout_info_faces[] =
{
    { &IID_IActivationFactory, 0 },
};
static const GUID *const layout_info_reject_iids[] =
{
    &IID_IElementCompositionPreviewStatics_UWP,
    &IID_IElementCompositionPreviewStatics2_UWP,
    &IID_IElementCompositionPreviewStatics_WinUI3,
    &IID_IElementCompositionPreviewStatics_WinUI3_v2,
};
static const struct winrt_type layout_info_type =
{
    "Windows.UI.Xaml.Controls.Primitives.LayoutInformation",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    layout_info_reject_iids,
    ARRAY_SIZE( layout_info_reject_iids ),
    layout_info_faces,
    ARRAY_SIZE( layout_info_faces ),
};

static struct winrt_obj *ecp_core_from_iface( void *iface )
{
    if (iface == (void *)&ecp_statics_obj) return &ecp_statics_core;
    if (iface == (void *)&ecp_statics_winui_obj) return &ecp_statics_winui_core;
    if (iface == (void *)&ecp_statics2_obj) return &ecp_statics2_core;
    if (iface == (void *)&layout_info_statics_obj) return &layout_info_statics_core;
    return NULL;
}

static HRESULT WINAPI ecp_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winrt_obj *core = ecp_core_from_iface( iface );
    HRESULT hr;

    if (!out) return E_POINTER;
    if (core)
    {
        hr = winrt_obj_qi( core, iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
        /* Legacy cross-object statics arms: the shared ecp_QueryInterface
         * returned the fixed ECP statics/statics2/WinUI objects from any ecp
         * face.  The descriptors reject those IIDs before the tracker arm;
         * map them back to the shared objects here. */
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
    {
        hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }
    TRACE( "ecp_QueryInterface unknown iid %s\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}
ULONG WINAPI ecp_AddRef( void *iface )
{
    struct winrt_obj *core = ecp_core_from_iface( iface );
    if (core) return winrt_obj_addref( core );
    return 2;
}
ULONG WINAPI ecp_Release( void *iface )
{
    struct winrt_obj *core = ecp_core_from_iface( iface );
    if (core) return winrt_obj_release( core );
    return 1;
}
HRESULT WINAPI ecp_GetIids( void *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}
HRESULT WINAPI ecp_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Hosting.ElementCompositionPreview", 49, n );
}
HRESULT WINAPI ecp_GetTrustLevel( void *iface, TrustLevel *l )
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

static struct winrt_obj cas_core;
static struct winrt_obj cas_statics_core;
static const struct winrt_flat_face_entry cas_faces[] =
{
    { &IID_IConnectedAnimationService_UWP, 0 },
};
static const struct winrt_type cas_type =
{
    "Windows.UI.Xaml.Media.Animation.ConnectedAnimationService",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    NULL,
    0,
    cas_faces,
    ARRAY_SIZE( cas_faces ),
};
static const struct winrt_flat_face_entry cas_statics_faces[] =
{
    { &IID_IConnectedAnimationServiceStatics_UWP, 0 },
};
static const struct winrt_type cas_statics_type =
{
    "Windows.UI.Xaml.Media.Animation.ConnectedAnimationService statics",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    NULL,
    0,
    cas_statics_faces,
    ARRAY_SIZE( cas_statics_faces ),
};

static HRESULT WINAPI cas_QI( void *iface, REFIID iid, void **out )
{
    return winrt_obj_qi( &cas_core, iface, iid, out );
}
static ULONG WINAPI cas_AddRef( void *iface )
{
    (void)iface;
    return winrt_obj_addref( &cas_core );
}
static ULONG WINAPI cas_Release( void *iface )
{
    (void)iface;
    return winrt_obj_release( &cas_core );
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
    cas_QI, cas_AddRef, cas_Release, ecp_GetIids, cas_GetRuntimeClassName, ecp_GetTrustLevel,
    cas_get_DefaultDuration, cas_put_DefaultDuration,
    cas_get_DefaultEasingFunction, cas_put_DefaultEasingFunction,
    cas_PrepareToAnimate, cas_GetAnimation,
};
static const void *cas_obj = cas_vtbl;

static HRESULT WINAPI cas_statics_QI( void *iface, REFIID iid, void **out )
{
    return winrt_obj_qi( &cas_statics_core, iface, iid, out );
}
static ULONG WINAPI cas_statics_AddRef( void *iface )
{
    (void)iface;
    return winrt_obj_addref( &cas_statics_core );
}
static ULONG WINAPI cas_statics_Release( void *iface )
{
    (void)iface;
    return winrt_obj_release( &cas_statics_core );
}
static HRESULT WINAPI cas_statics_GetForCurrentView( void *iface, void **out )
{
    if (!out) return E_POINTER;
    *out = (void *)&cas_obj;
    return S_OK;
}
static const void *cas_statics_vtbl[] =
{
    cas_statics_QI, cas_statics_AddRef, cas_statics_Release, ecp_GetIids, cas_GetRuntimeClassName, ecp_GetTrustLevel,
    cas_statics_GetForCurrentView,
};
static const void *cas_statics_obj = cas_statics_vtbl;

static struct winrt_obj uwp_lis_statics_core;
static const struct winrt_flat_face_entry uwp_lis_statics_faces[] =
{
    { &IID_ILoadedImageSurfaceStatics_UWP, 0 },
};
static const struct winrt_type uwp_lis_statics_type =
{
    "Windows.UI.Xaml.Media.LoadedImageSurface",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    NULL,
    0,
    uwp_lis_statics_faces,
    ARRAY_SIZE( uwp_lis_statics_faces ),
};
static HRESULT WINAPI uwp_lis_statics_QI( void *iface, REFIID iid, void **out )
{
    return winrt_obj_qi( &uwp_lis_statics_core, iface, iid, out );
}
static ULONG WINAPI uwp_lis_statics_AddRef( void *iface )
{
    (void)iface;
    return winrt_obj_addref( &uwp_lis_statics_core );
}
static ULONG WINAPI uwp_lis_statics_Release( void *iface )
{
    (void)iface;
    return winrt_obj_release( &uwp_lis_statics_core );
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
    uwp_lis_statics_QI, uwp_lis_statics_AddRef, uwp_lis_statics_Release, ecp_GetIids, uwp_lis_statics_GetRuntimeClassName, ecp_GetTrustLevel,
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
static const GUID IID_IWindowsXamlManagerStatics_WinUI3 =
    { 0x56cb591d, 0xde97, 0x539f, { 0x88, 0x1d, 0x8c, 0xcd, 0xc4, 0x4f, 0xa6, 0xc4 } };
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
    { 0x7ccd13e6, 0x5301, 0x407f, { 0x87, 0x4e, 0xdc, 0x91, 0x60, 0xaa, 0x07, 0xaf } };
static const GUID IID_IAppBarToggleButtonStatics_UWP =
    { 0xfe5aaf96, 0x7929, 0x4da1, { 0xaa, 0x67, 0xcd, 0xdf, 0x73, 0xa3, 0xe4, 0xb5 } };
static const GUID IID_IBitmapIconStatics_UWP =
    { 0xe072d117, 0xe4e7, 0x4e0c, { 0x94, 0x70, 0x53, 0xff, 0x1c, 0xe8, 0x4f, 0x67 } };
static const GUID IID_IBitmapIconStatics2_UWP =
    { 0x9745026b, 0xb742, 0x4a89, { 0xa5, 0xd7, 0xa0, 0xe5, 0xfb, 0x80, 0x9a, 0xf1 } };

struct uwp_xaml_duration
{
    INT64 time_span;
    INT32 type;
    INT32 pad;
};

static struct winrt_obj uwp_duration_helper_core;
static const struct winrt_flat_face_entry uwp_duration_helper_faces[] =
{
    { &IID_IDurationHelperStatics_UWP, 0 },
};
static const struct winrt_type uwp_duration_helper_type =
{
    "Windows.UI.Xaml.DurationHelper",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    NULL,
    0,
    uwp_duration_helper_faces,
    ARRAY_SIZE( uwp_duration_helper_faces ),
};
static HRESULT WINAPI uwp_duration_helper_QI( void *iface, REFIID iid, void **out )
{
    return winrt_obj_qi( &uwp_duration_helper_core, iface, iid, out );
}
static ULONG WINAPI uwp_duration_helper_AddRef( void *iface )
{
    (void)iface;
    return winrt_obj_addref( &uwp_duration_helper_core );
}
static ULONG WINAPI uwp_duration_helper_Release( void *iface )
{
    (void)iface;
    return winrt_obj_release( &uwp_duration_helper_core );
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
    uwp_duration_helper_QI, uwp_duration_helper_AddRef, uwp_duration_helper_Release, ecp_GetIids, uwp_duration_helper_GetRuntimeClassName, ecp_GetTrustLevel,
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

static struct winrt_obj uwp_gl_helper_core;
static const struct winrt_flat_face_entry uwp_gl_helper_faces[] =
{
    { &IID_IGridLengthHelperStatics_UWP, 0 },
    { &IID_IGridLengthHelperStatics_WinUI, 0 },
};
static const struct winrt_type uwp_gl_helper_type =
{
    "Windows.UI.Xaml.GridLengthHelper",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    NULL,
    0,
    uwp_gl_helper_faces,
    ARRAY_SIZE( uwp_gl_helper_faces ),
};
static HRESULT WINAPI uwp_gl_helper_QI( void *iface, REFIID iid, void **out )
{
    return winrt_obj_qi( &uwp_gl_helper_core, iface, iid, out );
}
static ULONG WINAPI uwp_gl_helper_AddRef( void *iface )
{
    (void)iface;
    return winrt_obj_addref( &uwp_gl_helper_core );
}
static ULONG WINAPI uwp_gl_helper_Release( void *iface )
{
    (void)iface;
    return winrt_obj_release( &uwp_gl_helper_core );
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
    uwp_gl_helper_QI, uwp_gl_helper_AddRef, uwp_gl_helper_Release, ecp_GetIids, uwp_gl_helper_GetRuntimeClassName, ecp_GetTrustLevel,
    uwp_gl_helper_get_Auto,
    uwp_gl_helper_FromPixels,
    uwp_gl_helper_FromValueAndType,
    uwp_gl_helper_GetIsAbsolute,
    uwp_gl_helper_GetIsAuto,
    uwp_gl_helper_GetIsStar,
    uwp_gl_helper_Equals,
};
static const void *uwp_gl_helper_statics_obj = uwp_gl_helper_statics_vtbl;

static struct winrt_obj uwp_flyout_base_core;
static const GUID *const uwp_flyout_base_reject_iids[] =
{
    &IID_IUnknown,
    &IID_IInspectable,
    &IID_IAgileObject,
    &IID_IActivationFactory,
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_type uwp_flyout_base_type =
{
    "Windows.UI.Xaml.Controls.Primitives.FlyoutBase statics",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    uwp_flyout_base_reject_iids,
    ARRAY_SIZE( uwp_flyout_base_reject_iids ),
    NULL,
    0,
};
/* Historical FlyoutBase statics object ran through uwp_cf_QI with no
 * matching factory pointer range, so every QI arm answered E_NOINTERFACE
 * (including canonical); the flat core keeps that contract while the
 * remaining vtbl slots keep the old uwp_cf_dp_prop/getter helpers. */
static HRESULT WINAPI uwp_flyout_base_QI( void *iface, REFIID iid, void **out )
{
    return winrt_obj_qi( &uwp_flyout_base_core, iface, iid, out );
}
static ULONG WINAPI uwp_flyout_base_AddRef( void *iface )
{
    (void)iface;
    return winrt_obj_addref( &uwp_flyout_base_core );
}
static ULONG WINAPI uwp_flyout_base_Release( void *iface )
{
    (void)iface;
    return winrt_obj_release( &uwp_flyout_base_core );
}
static const void *uwp_flyout_base_statics_vtbl[16] =
{
    [0] = uwp_flyout_base_QI,
    [1] = uwp_flyout_base_AddRef,
    [2] = uwp_flyout_base_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_cf_dp_prop,
    [7 ... 15] = uwp_generic_noop,
};
static const void *uwp_flyout_base_statics_obj = uwp_flyout_base_statics_vtbl;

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

/* Phase D5: the statics/factory fixed singletons dispatch through
 * winrt_object.h descriptors, and the dynamic aggregation object runs its
 * shared refcount and outer-pin destruction through a trailing flat core +
 * destroy hook.  The cxrl_obj QI chains stay hand-written: canonical QI
 * answers differ per face (IInspectable/IAgileObject return vt_loader while
 * IUnknown returns vt_nd) and loader/ovr forward every query to the
 * aggregation outer; the core destroy hook releases the outer hold exactly
 * once on the last release, preserving the frozen inner/outer balance. */
static struct winrt_obj cxrl_stat_core;
static struct winrt_obj cxrl_fac_core;

struct cxrl_obj
{
    const void *vt_nd;
    const void *vt_loader;
    const void *vt_ovr;
    IInspectable *outer;
    struct winrt_obj core;
};

static void WINAPI cxrl_obj_destroy( struct winrt_obj *core )
{
    struct cxrl_obj *obj = CONTAINING_RECORD( core, struct cxrl_obj, core );

    /* drop the hold taken on the aggregation outer in cxrl_fac_CreateInstance */
    if (obj->outer) IInspectable_Release( obj->outer );
    free( obj );
}
static const struct winrt_flat_face_entry cxrl_obj_faces[] =
{
    { &IID_IUnknown, 0 },
    { &IID_ICustomXamlResourceLoader_UWP, sizeof(void *) },
    { &IID_ICustomXamlResourceLoaderOverrides_UWP, 2 * sizeof(void *) },
};
static const struct winrt_type cxrl_obj_type =
{
    "Windows.UI.Xaml.Resources.CustomXamlResourceLoader instance",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,
    cxrl_obj_destroy,
    NULL,
    0,
    cxrl_obj_faces,
    ARRAY_SIZE( cxrl_obj_faces ),
};

static const struct winrt_face_entry cxrl_stat_faces[] =
{
    { &IID_ICustomXamlResourceLoaderStatics_UWP, (void *)&cxrl_stat_obj },
    { &IID_ICustomXamlResourceLoaderFactory_UWP, (void *)&cxrl_fac_obj },
};
static const struct winrt_type cxrl_stat_type =
{
    "Windows.UI.Xaml.Resources.CustomXamlResourceLoader statics",
    cxrl_stat_faces,
    ARRAY_SIZE( cxrl_stat_faces ),
    WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    NULL,
    0,
    NULL,
    0,
};
static const struct winrt_face_entry cxrl_fac_faces[] =
{
    { &IID_ICustomXamlResourceLoaderFactory_UWP, (void *)&cxrl_fac_obj },
    { &IID_ICustomXamlResourceLoaderStatics_UWP, (void *)&cxrl_stat_obj },
};
static const struct winrt_type cxrl_fac_type =
{
    "Windows.UI.Xaml.Resources.CustomXamlResourceLoader factory",
    cxrl_fac_faces,
    ARRAY_SIZE( cxrl_fac_faces ),
    WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    NULL,
    0,
    NULL,
    0,
};

static struct winrt_obj *cxrl_fixed_core_from_iface( void *iface )
{
    if (iface == (void *)&cxrl_stat_obj) return &cxrl_stat_core;
    if (iface == (void *)&cxrl_fac_obj) return &cxrl_fac_core;
    return NULL;
}

static HRESULT WINAPI cxrl_stat_QI( void *iface, REFIID riid, void **p )
{
    if (!p) return E_POINTER;
    return winrt_obj_qi( &cxrl_stat_core, iface, riid, p );
}
static ULONG WINAPI cxrl_stat_AddRef( void *iface )
{
    struct winrt_obj *core = cxrl_fixed_core_from_iface( iface );
    return core ? winrt_obj_addref( core ) : 2;
}
static ULONG WINAPI cxrl_stat_Release( void *iface )
{
    struct winrt_obj *core = cxrl_fixed_core_from_iface( iface );
    return core ? winrt_obj_release( core ) : 1;
}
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
    winrt_obj_addref( &obj->core );
    return S_OK;
}
static ULONG WINAPI cxrl_nd_AddRef( void *iface )
{
    struct cxrl_obj *obj = CONTAINING_RECORD( iface, struct cxrl_obj, vt_nd );
    return winrt_obj_addref( &obj->core );
}
static ULONG WINAPI cxrl_nd_Release( void *iface )
{
    struct cxrl_obj *obj = CONTAINING_RECORD( iface, struct cxrl_obj, vt_nd );
    ULONG r = winrt_obj_release( &obj->core );
    TRACE( "cxrl_nd_Release obj=%p ref=%lu\n", obj, r );
    return r;
}
static HRESULT WINAPI cxrl_loader_QI( void *iface, REFIID riid, void **p )
{
    struct cxrl_obj *obj = CONTAINING_RECORD( iface, struct cxrl_obj, vt_loader );
    if (obj->outer) return IInspectable_QueryInterface( obj->outer, riid, p );
    return cxrl_nd_QI( &obj->vt_nd, riid, p );
}
/* Lifetime is governed by the shared per-object refcount on every face: the
 * app releases the non-delegating inner as soon as it has grabbed the faces
 * it wants (.NET Native aggregation pattern), while put_Current/get_Current
 * AddRef the delegating loader face long after that.  Delegating AddRef to
 * the outer here would leave the object freed while the loader face is
 * outstanding (cxrl_loader_AddRef UAF on obj->outer), so all three faces
 * share obj->ref; only QueryInterface forwards to the outer. */
static ULONG WINAPI cxrl_loader_AddRef( void *iface )
{
    return cxrl_nd_AddRef( &CONTAINING_RECORD( iface, struct cxrl_obj, vt_loader )->vt_nd );
}
static ULONG WINAPI cxrl_loader_Release( void *iface )
{
    return cxrl_nd_Release( &CONTAINING_RECORD( iface, struct cxrl_obj, vt_loader )->vt_nd );
}
static HRESULT WINAPI cxrl_ovr_QI( void *iface, REFIID riid, void **p )
{
    struct cxrl_obj *obj = CONTAINING_RECORD( iface, struct cxrl_obj, vt_ovr );
    if (obj->outer) return IInspectable_QueryInterface( obj->outer, riid, p );
    return cxrl_nd_QI( &obj->vt_nd, riid, p );
}
static ULONG WINAPI cxrl_ovr_AddRef( void *iface )
{
    return cxrl_nd_AddRef( &CONTAINING_RECORD( iface, struct cxrl_obj, vt_ovr )->vt_nd );
}
static ULONG WINAPI cxrl_ovr_Release( void *iface )
{
    return cxrl_nd_Release( &CONTAINING_RECORD( iface, struct cxrl_obj, vt_ovr )->vt_nd );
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
    return winrt_obj_qi( &cxrl_fac_core, iface, riid, p );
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
    /* one ref for each face handed out: the delegating instance and (when
     * aggregating) the non-delegating inner the caller keeps.  Previously the
     * outer path gave the instance no ref of its own, so the caller's release
     * of the inner freed the object while the instance face was outstanding.
     * The shared refcount and outer-pin release on the last Release run
     * through the trailing winrt_obj core destroy hook. */
    winrt_obj_init_flat_refs( &obj->core, &cxrl_obj_type, (void *)&obj->vt_nd, 1 );
    if (inner) { *inner = (IInspectable *)&obj->vt_nd; winrt_obj_addref( &obj->core ); }
    *inst = (IInspectable *)&obj->vt_loader;
    if (outer) IInspectable_AddRef( outer );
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
static struct winrt_obj pse_fac_core;
static const struct winrt_flat_face_entry pse_fac_faces[] =
{
    { &IID_IPageStackEntryFactory_UWP, 0 },
};
static const struct winrt_type pse_fac_type =
{
    "Windows.UI.Xaml.Navigation.PageStackEntry",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    NULL,
    0,
    pse_fac_faces,
    ARRAY_SIZE( pse_fac_faces ),
};
static HRESULT WINAPI pse_fac_QI( void *iface, REFIID riid, void **p )
{
    return winrt_obj_qi( &pse_fac_core, iface, riid, p );
}
static ULONG WINAPI pse_fac_AddRef( void *iface )
{
    (void)iface;
    return winrt_obj_addref( &pse_fac_core );
}
static ULONG WINAPI pse_fac_Release( void *iface )
{
    (void)iface;
    return winrt_obj_release( &pse_fac_core );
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
    pse_fac_QI, pse_fac_AddRef, pse_fac_Release,
    cxrl_GetIids, pse_fac_GetRCN, cxrl_GetTL,
    pse_fac_CreateInstance,
};
static const void *pse_fac_obj = pse_fac_vtbl;

/* Probe for a packaged native WinUI3 XAML runtime (the WindowsApp SDK
 * Microsoft.ui.xaml.dll).  Resolved through the normal loader search, which
 * covers the registered framework-dependency graph of packaged apps.  The
 * module is left loaded on success: the caller's fallback path uses it next,
 * so an extra load ref is harmless.  Fail-open: if the probe cannot resolve,
 * the builtin face is served as before. */
static BOOL native_winui3_xaml_present( void )
{
    static BOOL probed, present;
    if (!probed)
    {
        probed = TRUE;
        present = LoadLibraryW( L"Microsoft.ui.xaml.dll" ) != NULL;
        TRACE( "native WinUI3 runtime Microsoft.ui.xaml.dll %s.\n", present ? "present" : "absent" );
    }
    return present;
}

/* Phase E4 close-out: per-class pointer-range selection, fixed 2/1 refs,
 * tracker arm ordering and non-constructible semantics remain custom and
 * untouched; Phase E3 only tabulated DllGetActivationFactory token dispatch. */
HRESULT WINAPI uwp_cf_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    struct uwp_class_factory *f = uwp_cf_from_any( iface );
    TRACE( "uwp_cf_QI enter: cls=%s, iid=%s\n", f ? debugstr_w(f->class_name) : "?", debugstr_guid(iid) );
    if (!out) return E_POINTER;
    /* WinRT objects are agile: serve the free-threaded marshaler so cross-
       thread factory calls (e.g. a worker thread constructing a BitmapImage)
       bypass the apartment proxy and its RPC_E_WRONG_THREAD channel check. */
    if (IsEqualGUID( iid, &IID_IMarshal ))
    {
        IUnknown *ftm = f->ftm_marshal;
        if (!ftm)
        {
            IUnknown *created = NULL;
            if (SUCCEEDED( CoCreateFreeThreadedMarshaler( (IUnknown *)&f->IActivationFactory_iface, &created ) ))
            {
                if (InterlockedCompareExchangePointer( (void **)&f->ftm_marshal, created, NULL ))
                    IUnknown_Release( created ); /* lost the race */
                ftm = f->ftm_marshal;
            }
        }
        if (!ftm) return E_OUTOFMEMORY;
        return IUnknown_QueryInterface( ftm, &IID_IMarshal, out );
    }
    if (f)
    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }
    if (!f ||
        IsEqualGUID( iid, &IID_IReferenceTracker_wine ) ||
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
            { 0x2b1af03d, 0x1ed2, 0x4b59, { 0xbd, 0x00, 0x75, 0x94, 0xee, 0x92, 0x83, 0x2b } };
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
        {
            /* App-generated XamlTypeInfo ActivateInstance() materialises a
             * user control by asking the base class's composable factory
             * (ISliderFactory / IToggleSwitchFactory / IItemsControlFactory /
             * IContentPresenterFactory: CreateInstance(outer, inner, instance)
             * at slot 6).  Camera's NarratableSlider / ArcControl / ModePivot
             * all ride this path; without these faces the ActivateInstance
             * call fails E_NOINTERFACE and the app-side fallback RoGets the
             * app-local class name, which cannot resolve. */
            static const GUID IID_ISliderFactory_UWP =
                { 0x03a67b37, 0xc7bf, 0x437c, { 0x84, 0x8f, 0x8c, 0xb5, 0xb7, 0x53, 0xea, 0xb4 } };
            static const GUID IID_IToggleSwitchFactory_UWP =
                { 0x1d37147f, 0x97df, 0x4226, { 0x92, 0xca, 0xdd, 0xf4, 0x53, 0xd7, 0xfd, 0x5a } };
            static const GUID IID_IItemsControlFactory_UWP =
                { 0xf7bbc359, 0xf8fd, 0x471c, { 0xbc, 0xb2, 0x2c, 0x74, 0xbe, 0x8e, 0xbf, 0x8c } };
            /* Legacy client metadata IID {18c2893b}: keep it keyed on the
             * Act-derived face so it does not hijack the canonical SDK
             * IContentPresenterFactory {3339d4f7}, which falls through to the
             * shared IComposableFactory_iface face below (slot 6 =
             * CreateInstance(outer, inner, instance), the 3-arg call shape
             * modern XAML activation uses). */
            static const GUID IID_IContentPresenterFactory_Legacy =
                { 0x18c2893b, 0xda2e, 0x4426, { 0xb8, 0x5a, 0x2c, 0x7e, 0x21, 0x71, 0xbe, 0xdf } };
            static const GUID IID_IPathFactory_UWP =
                { 0x2340a4e3, 0x5a86, 0x4fc6, { 0x9a, 0x50, 0xcb, 0xb9, 0x3b, 0x82, 0x87, 0x66 } };
            /* SplitView's composable factory, as requested by app-generated
             * XamlTypeInfo helpers: ZuneMusic's SwipeToOpenSplitView (a
             * SplitView subclass) activation does
             * GetActivationFactoryByPCWSTR(L"Windows.UI.Xaml.Controls.SplitView",
             * {f101773a-084e-4fb9-8442-63221b44533f}) and then calls slot 6
             * with CreateInstance(outer, inner, instance) semantics (IDA on
             * Music.UI.exe sub_140112488/sub_14010BFB4).  Slot 6 =
             * CreateInstance, so it rides IComposableFactory_iface like
             * ISliderFactory. */
            static const GUID IID_ISplitViewFactory_UWP =
                { 0xf101773a, 0x084e, 0x4fb9, { 0x84, 0x42, 0x63, 0x22, 0x1b, 0x44, 0x53, 0x3f } };
            if (IsEqualGUID( iid, &IID_IToggleSwitchFactory_UWP ) ||
                IsEqualGUID( iid, &IID_IContentPresenterFactory_Legacy ))
            {
                /* These factory IIDs derive from IActivationFactory:
                 * slot 6 = inherited ActivateInstance, slot 7 = CreateInstance.
                 * Camera's ModePivot ctor rides IContentPresenterFactory slot 6
                 * with plain ActivateInstance semantics (outer/inner/inst all
                 * read the single out-slot in the trace); serving the 3-arg
                 * CreateInstance there AddRef()ed caller stack garbage and
                 * corrupted the app frame (execute-AV on uwp_fe_vtbl). */
                *out = f->IComposableFactoryAct_iface.lpVtbl
                    ? (void *)&f->IComposableFactoryAct_iface
                    : (void *)&f->IComposableFactory_iface;
                return S_OK;
            }
            if (IsEqualGUID( iid, &IID_ISliderFactory_UWP ) ||
                IsEqualGUID( iid, &IID_IItemsControlFactory_UWP ) ||
                IsEqualGUID( iid, &IID_ISplitViewFactory_UWP ) ||
                IsEqualGUID( iid, &IID_IPathFactory_UWP ))
            {
                *out = (void *)&f->IComposableFactory_iface;
                return S_OK;
            }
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
            { 0x5ae3bf1a, 0x6e34, 0x40d6, { 0x8a, 0x7f, 0xca, 0x82, 0x2a, 0xaf, 0x59, 0xe3 } };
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
            { 0x29276e9c, 0x1c6c, 0x414a, { 0xba, 0x1c, 0x96, 0xef, 0xd5, 0x96, 0x2b, 0xcd } };
        static const GUID IID_IFocusManagerStatics6_UWP =
            { 0x3546a1b6, 0x20bf, 0x5007, { 0x92, 0x9d, 0xe6, 0xd3, 0x2e, 0x16, 0xaf, 0xe4 } };
        static const GUID IID_IFocusManagerStatics7_UWP =
            { 0x95d6fa97, 0xf0fc, 0x5c32, { 0xb2, 0x9d, 0x07, 0xc0, 0x4e, 0xc9, 0x66, 0xb0 } };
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
        static const GUID IID_IBitmapSourceFactory_UWP =
            { 0xe240420e, 0xd4a7, 0x49a4, { 0xa0, 0xb4, 0xa5, 0x9f, 0xdd, 0x77, 0xe5, 0x08 } };
        if ((IsEqualGUID( iid, &IID_IBitmapImageFactory_UWP ) ||
             IsEqualGUID( iid, &IID_IBitmapImageFactory_WinUI )) && f->IBitmapImageFactory_iface.lpVtbl)
        {
            *out = (void *)&f->IBitmapImageFactory_iface;
            return S_OK;
        }
        /* Abstract BitmapSource: WinStore's ThemeAwareBitmapSource ctor asks for
         * IBitmapSourceFactory (composable CreateInstance at slot 6) before
         * its base-class construction. Served only for the BitmapSource class. */
        if (IsEqualGUID( iid, &IID_IBitmapSourceFactory_UWP ) && f->class_name &&
            !wcscmp( f->class_name, L"Windows.UI.Xaml.Media.Imaging.BitmapSource" ) &&
            f->IComposableFactory_iface.lpVtbl)
        {
            *out = (void *)&f->IComposableFactory_iface;
            return S_OK;
        }
        if ((IsEqualGUID( iid, &IID_IFontFamilyFactory_UWP ) ||
              /* WinUI3 IFontFamilyFactory, hit by Camera's FontFamily("...")
               * setters through the app's generated XamlTypeInfo */
              IsEqualGUID( iid, &IID_IFontFamilyFactory_WinUI3 )) &&
            f->IFontFamilyFactory_iface.lpVtbl)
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
        { 0xb9363945, 0xc86a, 0x4b1e, { 0x94, 0x40, 0x18, 0x79, 0x37, 0x8d, 0x53, 0x13 } };
    static const GUID IID_IThemeShadowFactory_UWP =
        { 0x2e71465d, 0x0f67, 0x590e, { 0x83, 0x1b, 0x7e, 0x5e, 0x2a, 0x32, 0xb7, 0x78 } };
    static const GUID IID_IBitmapIconFactory_UWP =
        { 0x46d64b1d, 0x7a49, 0x4f66, { 0x97, 0x29, 0x28, 0x48, 0xc7, 0x88, 0xe4, 0x02 } };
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
            { 0x962bb594, 0x2ab3, 0x47c5, { 0x95, 0x4b, 0x70, 0x92, 0xf3, 0x55, 0xf7, 0x97 } };
        static const GUID IID_ITabViewStatics_WinUI =
            { 0xe7e83685, 0xeedf, 0x5106, { 0x94, 0x29, 0x88, 0x44, 0x35, 0xab, 0x16, 0x6b } };
        static const GUID IID_ITeachingTipStatics_WinUI =
            { 0xa3ecd47d, 0x2972, 0x5d19, { 0xa6, 0x2e, 0xdd, 0xfb, 0xc5, 0xe1, 0xad, 0x57 } };
        static const GUID IID_ITabViewItemStatics_WinUI =
            { 0xb64c2423, 0x7e56, 0x5d41, { 0x8a, 0x84, 0x1e, 0xe2, 0x8f, 0x98, 0x26, 0xa4 } };
        static const GUID IID_IInfoBar_WinUI =
            { 0xaadfe3ce, 0x1411, 0x6c05, { 0x50, 0x08, 0x85, 0x9d, 0xf3, 0x66, 0xdf, 0x48 } };
        static const GUID IID_IToggleMenuFlyoutItemFactory_UWP =
            { 0xa151966f, 0x3bf7, 0x46b6, { 0xb6, 0x1c, 0x9b, 0x2c, 0x1b, 0xa6, 0x88, 0x43 } };
        static const GUID IID_IPathIconFactory_UWP =
            { 0xaf9d9652, 0x9c5d, 0x4a37, { 0x9e, 0x1a, 0x04, 0x4a, 0xbe, 0xef, 0x79, 0x2b } };
        static const GUID IID_IFontIconStatics_UWP =
            { 0xb3be7bf6, 0x1467, 0x4086, { 0xbb, 0xcb, 0x4e, 0x21, 0xd9, 0x7a, 0x7b, 0x4d } };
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
            IsEqualGUID( iid, &IID_IInfoBar_WinUI ) ||
            IsEqualGUID( iid, &IID_IIconElementStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IFontIconStatics_UWP ) ||
            IsEqualGUID( iid, &IID_IDataTemplateStatics_UWP ))
        {
            *out = (void *)&f->IStatics_iface;
            return S_OK;
        }
    }
    if (f->class_name && (!wcscmp( f->class_name, L"Windows.UI.Xaml.Hosting.WindowsXamlManager" ) ||
                          !wcscmp( f->class_name, L"Microsoft.UI.Xaml.Hosting.WindowsXamlManager" )))
    {
        if (IsEqualGUID( iid, &IID_IWindowsXamlManagerStatics_WinUI3 ))
        {
            /* Never shadow a present native WinUI3 runtime for this class: a
             * WinUI3 projection binds the statics at startup, and on refusal
             * it falls back to the native runtime, which serves the app
             * further (PRI/XBF catalog, window creation) than this dll's
             * semi-stub manager.  Generic package-graph probe, no app names. */
            if (native_winui3_xaml_present())
            {
                TRACE( "wxm WinUI3 statics: native Microsoft.ui.xaml.dll present, refusing %s.\n", debugstr_guid( iid ) );
                return E_NOINTERFACE;
            }
            *out = (void *)&uwp_wxm_statics_winui3_obj;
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

/* Phase A4b: initialize the standalone statics helper flat cores.  Cores
 * whose historical QI never consulted the combase tracker face install the
 * decline hook so winrt_obj_qi preserves that behavior; the ECP/layout
 * helpers keep the default tracker resolver (historical winrt_tracker_face_qi
 * arm after the per-object statics arms). */
void uwp_statics_objects_init( void )
{
    winrt_obj_init_flat_refs( &ecp_statics_core, &ecp_statics_type,
                              (void *)&ecp_statics_obj, 1 );
    winrt_obj_init_flat_refs( &ecp_statics_winui_core, &ecp_statics_winui_type,
                              (void *)&ecp_statics_winui_obj, 1 );
    winrt_obj_init_flat_refs( &ecp_statics2_core, &ecp_statics2_type,
                              (void *)&ecp_statics2_obj, 1 );
    winrt_obj_init_flat_refs( &layout_info_statics_core, &layout_info_type,
                              (void *)&layout_info_statics_obj, 1 );

    winrt_obj_init_flat_refs( &cas_core, &cas_type, (void *)&cas_obj, 1 );
    cas_core.tracker_face = statics_decline_tracker;
    winrt_obj_init_flat_refs( &cas_statics_core, &cas_statics_type,
                              (void *)&cas_statics_obj, 1 );
    cas_statics_core.tracker_face = statics_decline_tracker;

    winrt_obj_init_flat_refs( &uwp_lis_statics_core, &uwp_lis_statics_type,
                              (void *)&uwp_lis_statics_obj, 1 );
    uwp_lis_statics_core.tracker_face = statics_decline_tracker;

    winrt_obj_init_flat_refs( &uwp_duration_helper_core, &uwp_duration_helper_type,
                              (void *)&uwp_duration_helper_statics_obj, 1 );
    uwp_duration_helper_core.tracker_face = statics_decline_tracker;

    winrt_obj_init_flat_refs( &uwp_gl_helper_core, &uwp_gl_helper_type,
                              (void *)&uwp_gl_helper_statics_obj, 1 );
    uwp_gl_helper_core.tracker_face = statics_decline_tracker;

    winrt_obj_init_flat_refs( &uwp_flyout_base_core, &uwp_flyout_base_type,
                              (void *)&uwp_flyout_base_statics_obj, 1 );
    uwp_flyout_base_core.tracker_face = statics_decline_tracker;

    winrt_obj_init_flat_refs( &pse_fac_core, &pse_fac_type,
                              (void *)&pse_fac_obj, 1 );
    pse_fac_core.tracker_face = statics_decline_tracker;

    /* Phase D5: cxrl statics/factory fixed singletons; the historical QI
     * chains never consulted the combase tracker face, so decline it. */
    winrt_obj_init_refs( &cxrl_stat_core, &cxrl_stat_type, 1 );
    cxrl_stat_core.tracker_face = statics_decline_tracker;
    winrt_obj_init_refs( &cxrl_fac_core, &cxrl_fac_type, 1 );
    cxrl_fac_core.tracker_face = statics_decline_tracker;
}

void * WINAPI uwp_test_statics_object( UINT32 kind )
{
    switch (kind)
    {
    case 0: return (void *)&ecp_statics_obj;
    case 1: return (void *)&ecp_statics_winui_obj;
    case 2: return (void *)&ecp_statics2_obj;
    case 3: return (void *)&layout_info_statics_obj;
    case 4: return (void *)&cas_obj;
    case 5: return (void *)&cas_statics_obj;
    case 6: return (void *)&uwp_lis_statics_obj;
    case 7: return (void *)&uwp_duration_helper_statics_obj;
    case 8: return (void *)&uwp_gl_helper_statics_obj;
    case 9: return (void *)&uwp_flyout_base_statics_obj;
    case 10: return (void *)&pse_fac_obj;
    default: return NULL;
    }
}

void * WINAPI uwp_test_xaml_cxrl_helper( UINT32 kind )
{
    IInspectable *inst = NULL;
    HRESULT hr;

    switch (kind)
    {
    case 0: return (void *)&cxrl_stat_obj;
    case 1: return (void *)&cxrl_fac_obj;
    case 2:
        hr = cxrl_fac_CreateInstance( NULL, NULL, NULL, &inst );
        return SUCCEEDED( hr ) ? (void *)inst : NULL;
    default: return NULL;
    }
}

/* Phase D6 class-factory family test hooks: expose the pointer-range identity
 * probe, per-object flags/state and the class-name flag descriptor without
 * altering uwp_cf_QI / uwp_cf_from_any semantics. */
void * WINAPI uwp_test_class_factory_from_any( void *iface )
{
    return uwp_cf_from_any( iface );
}

/* out slots: [0] factory base pointer, [1] factory_flags, [2] class_name,
 * [3] ftm_marshal, [4] canonical IActivationFactory_iface address.  Returns
 * TRUE when iface resolves to a class factory, else FALSE (out zeroed). */
BOOL WINAPI uwp_test_class_factory_state( void *iface, UINT64 *out )
{
    struct uwp_class_factory *f = uwp_cf_from_any( iface );

    if (!out) return FALSE;
    memset( out, 0, 5 * sizeof(*out) );
    if (!f) return FALSE;
    out[0] = (UINT64)(ULONG_PTR)f;
    out[1] = f->factory_flags;
    out[2] = (UINT64)(ULONG_PTR)f->class_name;
    out[3] = (UINT64)(ULONG_PTR)f->ftm_marshal;
    out[4] = (UINT64)(ULONG_PTR)&f->IActivationFactory_iface;
    return TRUE;
}

BOOL WINAPI uwp_test_class_factory_flags( const WCHAR *cls, UINT64 *out )
{
    if (!out) return FALSE;
    *out = uwp_cf_compute_flags( cls );
    return TRUE;
}
