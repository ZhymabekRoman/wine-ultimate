/* WinRT WinUI 3 Generic XAML Element & Control Factory Implementation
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

#include "private.h"
#include "weakreference.h"

#include "wine/exception.h"
#include "uwp_private.h"
#include "winui_private.h"
#include "frame_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static const GUID IID_ICanvasFactory =
    { 0x005ac3d1, 0xb031, 0x58ab, { 0x91, 0x8d, 0x03, 0x0f, 0xab, 0xae, 0xaf, 0x87 } };

/* Phase B6: WinUI legacy frame_factory sibling class factories run through
 * trailing flat winrt cores in frame_factory.  Face GUIDs mirror frame.c's
 * local WinUI table (the UWP arms come from uwp_guids.h). */
static const GUID IID_IGridFactory =
    { 0xb16bf561, 0xfc6c, 0x57c6, { 0x8e, 0xbc, 0x0b, 0x06, 0xce, 0x45, 0x13, 0xaa } };
static const GUID IID_IContentControlFactory =
    { 0x3dea958e, 0x5acd, 0x5f80, { 0x89, 0x38, 0x38, 0x63, 0x4f, 0x51, 0x49, 0x3a } };
static const GUID IID_IGridStatics =
    { 0xef9cf81d, 0xa431, 0x50f4, { 0xab, 0xf5, 0x30, 0x23, 0xfe, 0x44, 0x77, 0x04 } };
static const GUID IID_IStackPanelFactory_UWP =
    { 0x63d8248a, 0x8b34, 0x445a, { 0x80, 0x8f, 0xb6, 0xec, 0xd6, 0x2a, 0x27, 0xd9 } };
static const GUID IID_IStackPanelFactory_WinUI =
    { 0x64c1d388, 0x47a2, 0x5a74, { 0xa7, 0x5b, 0x55, 0x9d, 0x15, 0x1e, 0xe5, 0xac } };
static const GUID IID_IRowDefinitionStatics =
    { 0x7317c7c5, 0xfd6f, 0x58d9, { 0x9b, 0x53, 0x49, 0x78, 0xdb, 0xac, 0xde, 0x23 } };
static const GUID IID_IColumnDefinitionStatics =
    { 0xaba4b755, 0xca63, 0x5ed7, { 0xae, 0x31, 0x45, 0xf9, 0xf9, 0x19, 0x20, 0xb0 } };
static const GUID IID_IWebView2Factory =
    { 0xfb4ec2ce, 0x3074, 0x5c42, { 0xb6, 0x55, 0x64, 0xfa, 0x72, 0x45, 0xb1, 0xc6 } };
static const GUID IID_IWebView2Factory2 =
    { 0xfb4ec2ce, 0x3074, 0x5c42, { 0xb6, 0x55, 0x64, 0xfb, 0x81, 0xfb, 0xd0, 0x40 } };
static const GUID IID_IWebView2Statics =
    { 0x7f3226d0, 0xf6d5, 0x5aa7, { 0xb1, 0x75, 0x64, 0x54, 0x51, 0xca, 0x3c, 0x85 } };
static const GUID IID_IPanelFactory_WinUI3 =
    { 0xf5e7e21c, 0x4c97, 0x5d20, { 0xbe, 0xe6, 0x3e, 0x4f, 0xc6, 0xab, 0x14, 0xe9 } };
static const GUID IID_IUserControlFactory =
    { 0x61ac9074, 0xaab3, 0x50b8, { 0x8b, 0x18, 0xd4, 0xd2, 0x57, 0x3a, 0x52, 0x35 } };
static const GUID IID_IUserControlStatics =
    { 0x575e8fa1, 0x2e2d, 0x5857, { 0x9a, 0x93, 0x6b, 0x11, 0xe5, 0x43, 0x16, 0xba } };
static const GUID IID_IButtonFactory =
    { 0xfe393422, 0xd91c, 0x57b1, { 0x9a, 0x9c, 0x2c, 0x7e, 0x3f, 0x41, 0xf7, 0x7c } };
static const GUID IID_ITextBlockStatics_WinUI =
    { 0x3187104b, 0x65c2, 0x5e53, { 0xb8, 0x89, 0xc8, 0x27, 0x2b, 0x13, 0x14, 0xcd } };
static const GUID IID_IControlFactory_WinUI =
    { 0x25159233, 0x9438, 0x5534, { 0xae, 0xb9, 0x00, 0xeb, 0x05, 0x9c, 0xf7, 0x3f } };
static const GUID IID_IFrameworkElementFactory_WinUI =
    { 0x894e2704, 0x14e7, 0x569a, { 0xb2, 0x1e, 0xaf, 0xc7, 0xdf, 0x71, 0x45, 0xa1 } };

static const GUID *const frame_ext_reject_iids[] =
{
    &IID_IReferenceTrackerTarget,
    &IID_IWeakReferenceSource_local,
    &IID_IMarshal,
};
static const struct winrt_flat_face_entry frame_ext_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IGridStatics, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IRowDefinitionStatics, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IColumnDefinitionStatics, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IWebView2Statics, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IUserControlStatics, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_ITextBlockStatics_WinUI, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IFrameFactory_UWP, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IPageFactory_UWP, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IGridFactory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IStackPanelFactory_UWP, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IStackPanelFactory_WinUI, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IPanelFactory_UWP, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IPanelFactory_UWP2, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IPanelFactory_WinUI3, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IRoutedEventArgsFactory_WinUI3, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IContentControlFactory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IWebView2Factory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IWebView2Factory2, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IUserControlFactory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IButtonFactory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IControlFactory_WinUI, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IFrameworkElementFactory_WinUI, offsetof( struct frame_factory, IComposableFactory_iface ) },
};
static const struct winrt_flat_face_entry frame_ext_webview2_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IGridStatics, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IRowDefinitionStatics, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IColumnDefinitionStatics, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IWebView2Statics, offsetof( struct frame_factory, IStatics_iface ) },
    { &IID_IUserControlStatics, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_ITextBlockStatics_WinUI, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IFrameFactory_UWP, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IPageFactory_UWP, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IGridFactory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IStackPanelFactory_UWP, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IStackPanelFactory_WinUI, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IPanelFactory_UWP, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IPanelFactory_UWP2, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IPanelFactory_WinUI3, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IRoutedEventArgsFactory_WinUI3, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IContentControlFactory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IWebView2Factory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IWebView2Factory2, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IUserControlFactory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IButtonFactory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IControlFactory_WinUI, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IFrameworkElementFactory_WinUI, offsetof( struct frame_factory, IComposableFactory_iface ) },
};
static const struct winrt_type frame_ext_factory_type =
{
    "Windows.UI.Xaml.Controls.Frame",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    frame_ext_reject_iids,
    ARRAY_SIZE( frame_ext_reject_iids ),
    frame_ext_faces,
    ARRAY_SIZE( frame_ext_faces ),
};
static const struct winrt_type frame_ext_webview2_factory_type =
{
    "Microsoft.UI.Xaml.Controls.WebView2",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    frame_ext_reject_iids,
    ARRAY_SIZE( frame_ext_reject_iids ),
    frame_ext_webview2_faces,
    ARRAY_SIZE( frame_ext_webview2_faces ),
};




void xaml_wv2_on_window_ready( HWND hwnd, UINT width, UINT height )
{
    TRACE( "xaml_wv2_on_window_ready hwnd=%p %ux%u active=%p queued=%d\n",
           hwnd, width, height, g_active_wv2_impl, g_active_wv2_impl ? g_active_wv2_impl->browser_queued : -1 );
    g_wv2_core_hwnd = hwnd;
    if (g_active_wv2_impl) g_active_wv2_impl->parent_hwnd = hwnd;
    wv2_ensure_host_subclass( hwnd );
    wv2_arm_shared_graft();
    if (hwnd && IsWindow( hwnd ))
    {
        HANDLE ev = get_xaml_window_ready_event();
        if (ev) SetEvent( ev );
    }
    if (g_active_wv2_impl && g_active_wv2_impl->visual && !g_active_wv2_impl->visual_attached)
    {
        IDCompositionVisual *root = xaml_get_dcomp_root_visual();
        if (root && g_active_wv2_impl->visual != root)
        {
            HRESULT hr_add = IDCompositionVisual_AddVisual( root, g_active_wv2_impl->visual, TRUE, NULL );
            if (SUCCEEDED( hr_add ))
            {
                g_active_wv2_impl->visual_attached = TRUE;
                xaml_dcomp_commit();
            }
            TRACE( "xaml_wv2_on_window_ready: AddVisual root=%p vis=%p hr=%#lx\n",
                   root, g_active_wv2_impl->visual, hr_add );
        }
    }
    if (g_wv2_host_hwnd && IsWindow( g_wv2_host_hwnd ) && width > 0 && height > 0)
    {
        SetWindowPos( g_wv2_host_hwnd, HWND_TOP, 0, 0, width, height, SWP_SHOWWINDOW | SWP_NOACTIVATE );
    }
    wv2_sync_child_hwnds( hwnd, width, height );
}

void xaml_wv2_on_window_resize( HWND hwnd, UINT width, UINT height )
{
    static BOOL in_resize;
    if (in_resize) return;
    in_resize = TRUE;
    if (g_wv2_host_hwnd && IsWindow( g_wv2_host_hwnd ) && width > 0 && height > 0)
        SetWindowPos( g_wv2_host_hwnd, HWND_TOP, 0, 0, width, height, SWP_SHOWWINDOW | SWP_NOACTIVATE );
    if (g_active_wv2_impl && g_active_wv2_impl->loader_controller && g_active_wv2_impl->real_loader &&
        width > 0 && height > 0)
    {
        ICoreWebView2Controller *ctrl = g_active_wv2_impl->loader_controller;
        RECT rc = { 0, 0, (LONG)width, (LONG)height };
        ctrl->lpVtbl->put_Bounds( ctrl, rc );
        ctrl->lpVtbl->NotifyParentWindowPositionChanged( ctrl );
        wv2_sync_child_hwnds( wv2_get_controller_parent(), width, height );
    }
    in_resize = FALSE;
}

void xaml_wv2_handle_start_msg( LPARAM lparam )
{
    struct xaml_element *impl = (struct xaml_element *)lparam;
    if (!impl) impl = g_active_wv2_impl;
    if (impl) wv2_start_browser( impl );
}

static HRESULT WINAPI uie_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct xaml_element *impl = impl_from_IUIElement( iface );
    return element_QueryInterface( &impl->IInspectable_iface, iid, out );
}
static ULONG WINAPI uie_AddRef( IInspectable *iface )
{
    struct xaml_element *impl = impl_from_IUIElement( iface );
    return element_AddRef( &impl->IInspectable_iface );
}
static ULONG WINAPI uie_Release( IInspectable *iface )
{
    struct xaml_element *impl = impl_from_IUIElement( iface );
    return element_Release( &impl->IInspectable_iface );
}
static HRESULT WINAPI uie_set_visibility( void *iface, int vis )
{
    struct xaml_element *impl = impl_from_IUIElement( iface );
    impl->visibility = vis;
    return S_OK;
}
static HRESULT WINAPI uie_get_visibility( void *iface, int *out )
{
    struct xaml_element *impl = impl_from_IUIElement( iface );
    if (out) *out = impl->visibility;
    return S_OK;
}
static HRESULT WINAPI uie_get_ptr( void *iface, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}

static const GUID IID_IXamlRoot_WinUI3 =
    { 0x60cb215a, 0xad15, 0x520a, { 0x8b, 0x01, 0x44, 0x16, 0x82, 0x4f, 0x04, 0x41 } };
static const GUID IID_IXamlRoot2_WinUI3 =
    { 0xbdee0f42, 0x71cb, 0x50c5, { 0x82, 0x9b, 0x46, 0x14, 0xd9, 0x8c, 0x57, 0x94 } };
static const GUID IID_IXamlRootNative =
    { 0xf88a52af, 0x87d6, 0x4f58, { 0x87, 0x58, 0x55, 0xed, 0x42, 0xbd, 0xcc, 0xf3 } };

struct xaml_root_slots_s
{
    const void *lpVtbl_root;
    const void *lpVtbl_root2;
    const void *lpVtbl_native;
    const void *lpVtbl_weak_src;
    const void *lpVtbl_weak_ref;
    struct winrt_obj core;
    struct winrt_obj weak_ref_core;   /* Phase D10b: weak-ref QI/refs descriptor */
};
static struct xaml_root_slots_s xaml_root_slots;

static const GUID *const xaml_root_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry xaml_root_faces[] =
{
    { &IID_IXamlRoot_UWP, offsetof( struct xaml_root_slots_s, lpVtbl_root ) },
    { &IID_IXamlRoot_WinUI3, offsetof( struct xaml_root_slots_s, lpVtbl_root ) },
    { &IID_IXamlRoot2_WinUI3, offsetof( struct xaml_root_slots_s, lpVtbl_root2 ) },
    { &IID_IXamlRootNative, offsetof( struct xaml_root_slots_s, lpVtbl_native ) },
    { &IID_IWeakReferenceSource_local, offsetof( struct xaml_root_slots_s, lpVtbl_weak_src ) },
};
static const struct winrt_type xaml_root_type =
{
    "Microsoft.UI.Xaml.XamlRoot",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    xaml_root_reject_iids,
    ARRAY_SIZE( xaml_root_reject_iids ),
    xaml_root_faces,
    ARRAY_SIZE( xaml_root_faces ),
};

/* Phase D10b: the XamlRoot weak-reference helper runs its QI/refcount arms
 * through a trailing flat winrt_object.h core.  The historical weak-ref QI
 * serves IUnknown/IWeakReference/IAgileObject on the shared weak-ref slot and
 * declines IInspectable plus the tracker/Marshal arms; it never tracks a
 * mutable refcount (fixed AddRef 2 / Release 1). */
static const GUID *const xaml_root_weak_ref_reject_iids[] =
{
    &IID_IInspectable,
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry xaml_root_weak_ref_faces[] =
{
    { &IID_IUnknown, offsetof( struct xaml_root_slots_s, lpVtbl_weak_ref ) },
    { &IID_IWeakReference_local, offsetof( struct xaml_root_slots_s, lpVtbl_weak_ref ) },
};
static const struct winrt_type xaml_root_weak_ref_type =
{
    "Windows.UI.Xaml.IWeakReference",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    xaml_root_weak_ref_reject_iids,
    ARRAY_SIZE( xaml_root_weak_ref_reject_iids ),
    xaml_root_weak_ref_faces,
    ARRAY_SIZE( xaml_root_weak_ref_faces ),
};

static HRESULT WINAPI xaml_root_QueryInterface( void *iface, REFIID iid, void **out )
{
    HRESULT hr = winrt_obj_qi( &xaml_root_slots.core, iface, iid, out );
    if (hr == E_NOINTERFACE) TRACE( "xaml_root_QueryInterface unsupported iid %s\n", debugstr_guid( iid ) );
    return hr;
}
static ULONG WINAPI xaml_root_AddRef( void *iface )
{
    return winrt_obj_addref( &xaml_root_slots.core );
}
static ULONG WINAPI xaml_root_Release( void *iface )
{
    return winrt_obj_release( &xaml_root_slots.core );
}
static HRESULT WINAPI xaml_root_weak_ref_QI( void *iface, REFIID iid, void **out )
{
    return winrt_obj_qi( &xaml_root_slots.weak_ref_core, iface, iid, out );
}
static ULONG WINAPI xaml_root_weak_ref_AddRef( void *iface )
{
    return winrt_obj_addref( &xaml_root_slots.weak_ref_core );
}
static ULONG WINAPI xaml_root_weak_ref_Release( void *iface )
{
    return winrt_obj_release( &xaml_root_slots.weak_ref_core );
}
static HRESULT WINAPI xaml_root_weak_Resolve( void *iface, REFIID iid, IInspectable **out )
{
    return xaml_root_QueryInterface( (void *)&xaml_root_slots.lpVtbl_root, iid, (void **)out );
}
static const void *xaml_root_weak_ref_vtbl[4] =
{
    [0] = xaml_root_weak_ref_QI,
    [1] = xaml_root_weak_ref_AddRef,
    [2] = xaml_root_weak_ref_Release,
    [3] = xaml_root_weak_Resolve,
};
static HRESULT WINAPI xaml_root_GetWeakReference( void *iface, void **out )
{
    if (!out) return E_POINTER;
    *out = (void *)&xaml_root_slots.lpVtbl_weak_ref;
    return S_OK;
}
static const void *xaml_root_weak_src_vtbl[4] =
{
    [0] = xaml_root_QueryInterface,
    [1] = xaml_root_AddRef,
    [2] = xaml_root_Release,
    [3] = xaml_root_GetWeakReference,
};
static HRESULT WINAPI xaml_root_native_get_HostWindow( void *iface, HWND *out )
{
    if (!out) return E_POINTER;
    *out = xaml_get_window_hwnd();
    TRACE( "xaml_root_native_get_HostWindow -> %p\n", *out );
    return S_OK;
}
static const void *xaml_root_native_vtbl[4] =
{
    [0] = xaml_root_QueryInterface,
    [1] = xaml_root_AddRef,
    [2] = xaml_root_Release,
    [3] = xaml_root_native_get_HostWindow,
};
HRESULT WINAPI xaml_root_GetIids( void *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}
HRESULT WINAPI xaml_root_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Microsoft.UI.Xaml.XamlRoot", 26, name );
}
HRESULT WINAPI xaml_root_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI xaml_root_get_Content( void *iface, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}
static HRESULT WINAPI xaml_root_get_Size( void *iface, Size *out )
{
    SIZE sz = { 1272, 990 };
    if (out)
    {
        if (g_winui_actual_w > 0.0f && g_winui_actual_h > 0.0f)
        {
            out->Width = g_winui_actual_w;
            out->Height = g_winui_actual_h;
        }
        else
        {
            xaml_get_layout_metrics( xaml_get_window_hwnd(), &sz, NULL );
            out->Width = (float)(sz.cx > 0 ? sz.cx : 1272);
            out->Height = (float)(sz.cy > 0 ? sz.cy : 990);
        }
    }
    return S_OK;
}
static HRESULT WINAPI xaml_root_get_RasterizationScale( void *iface, double *out )
{
    if (out) *out = 1.0;
    return S_OK;
}
static HRESULT WINAPI xaml_root_get_IsHostVisible( void *iface, boolean *out )
{
    if (out) *out = TRUE;
    return S_OK;
}
static const void *xaml_root_vtbl[16] =
{
    [0] = xaml_root_QueryInterface,
    [1] = xaml_root_AddRef,
    [2] = xaml_root_Release,
    [3] = xaml_root_GetIids,
    [4] = xaml_root_GetRuntimeClassName,
    [5] = xaml_root_GetTrustLevel,
    [6] = xaml_root_get_Content,
    [7] = xaml_root_get_Size,
    [8] = xaml_root_get_RasterizationScale,
    [9] = xaml_root_get_IsHostVisible,
    [10] = element_add_event_generic,
    [11] = element_remove_event_generic,
    [12 ... 15] = element_generic_slot,
};

static HRESULT WINAPI xaml_root2_get_ContentIslandEnvironment( void *iface, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}
static const void *xaml_root2_vtbl[8] =
{
    [0] = xaml_root_QueryInterface,
    [1] = xaml_root_AddRef,
    [2] = xaml_root_Release,
    [3] = xaml_root_GetIids,
    [4] = xaml_root_GetRuntimeClassName,
    [5] = xaml_root_GetTrustLevel,
    [6] = xaml_root2_get_ContentIslandEnvironment,
    [7] = element_generic_slot,
};
static struct xaml_root_slots_s xaml_root_slots =
{
    xaml_root_vtbl,
    xaml_root2_vtbl,
    xaml_root_native_vtbl,
    xaml_root_weak_src_vtbl,
    xaml_root_weak_ref_vtbl,
};

struct uie_vec2 { float x, y; };
struct uie_vec3 { float x, y, z; };

static HRESULT WINAPI uie_get_ActualOffset( void *iface, struct uie_vec3 *out )
{
    if (out) { out->x = 0.0f; out->y = 0.0f; out->z = 0.0f; }
    return S_OK;
}
static HRESULT WINAPI uie_get_ActualSize( void *iface, struct uie_vec2 *out )
{
    SIZE sz = { 1272, 990 };
    if (out)
    {
        if (g_winui_actual_w > 0.0f && g_winui_actual_h > 0.0f)
        {
            out->x = g_winui_actual_w;
            out->y = g_winui_actual_h;
        }
        else
        {
            xaml_get_layout_metrics( xaml_get_window_hwnd(), &sz, NULL );
            out->x = (float)(sz.cx > 0 ? sz.cx : 1272);
            out->y = (float)(sz.cy > 0 ? sz.cy : 990);
        }
    }
    return S_OK;
}
static HRESULT WINAPI uie_get_XamlRoot( void *iface, void **out )
{
    if (!out) return E_POINTER;
    *out = (void *)&xaml_root_slots.lpVtbl_root;
    return S_OK;
}
static HRESULT WINAPI uie_get_RasterizationScale( void *iface, double *out )
{
    if (out) *out = 1.0;
    return S_OK;
}
struct general_transform_s
{
    const void *lpVtbl;
    struct winrt_obj core;
};
static struct general_transform_s general_transform_slot;
static const GUID *const general_transform_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry general_transform_faces[] =
{
    { &IID_IUnknown, offsetof( struct general_transform_s, lpVtbl ) },
};
static const struct winrt_type general_transform_type =
{
    "Microsoft.UI.Xaml.Media.GeneralTransform",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    general_transform_reject_iids,
    ARRAY_SIZE( general_transform_reject_iids ),
    general_transform_faces,
    ARRAY_SIZE( general_transform_faces ),
};
static ULONG WINAPI general_transform_AddRef( void *iface )
{
    return winrt_obj_addref( &general_transform_slot.core );
}
static ULONG WINAPI general_transform_Release( void *iface )
{
    return winrt_obj_release( &general_transform_slot.core );
}
static HRESULT WINAPI general_transform_QI( void *iface, REFIID iid, void **out )
{
    HRESULT hr;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IMarshal )) { *out = NULL; return E_NOINTERFACE; }
    hr = winrt_obj_qi( &general_transform_slot.core, iface, iid, out );
    if (hr == E_NOINTERFACE)
    {
        /* Preserved historical catch-all: every non-marshal IID echoed the
         * transform slot itself (including the tracker arm). */
        *out = (void *)&general_transform_slot;
        return S_OK;
    }
    return hr;
}
static HRESULT WINAPI general_transform_TransformPoint( void *iface, Point pt, Point *out )
{
    if (out) *out = pt;
    return S_OK;
}
static HRESULT WINAPI general_transform_TryTransform( void *iface, Point in_pt, Point *out_pt, boolean *ret )
{
    if (out_pt) *out_pt = in_pt;
    if (ret) *ret = TRUE;
    return S_OK;
}
static const void *general_transform_vtbl[12] =
{
    [0] = general_transform_QI,
    [1] = general_transform_AddRef,
    [2] = general_transform_Release,
    [3] = xaml_root_GetIids,
    [4] = xaml_root_GetRuntimeClassName,
    [5] = xaml_root_GetTrustLevel,
    [6] = general_transform_QI, /* get_Inverse */
    [7] = general_transform_TransformPoint,
    [8] = general_transform_TryTransform,
    [9 ... 11] = element_generic_slot,
};
static struct general_transform_s general_transform_slot = { general_transform_vtbl };

static HRESULT WINAPI uie_TransformToVisual( void *iface, void *visual, void **out )
{
    if (!out) return E_POINTER;
    *out = (void *)&general_transform_slot;
    return S_OK;
}

static HRESULT WINAPI uie_Focus( void *iface, int state, boolean *out )
{
    if (out) *out = TRUE;
    return S_OK;
}

#define DEFINE_UIE_EV_ADD( name, kind ) \
static HRESULT WINAPI uie_add_##name( void *iface, void *handler, EventRegistrationToken *token ) \
{ \
    return winui_ev_add( kind, impl_from_IUIElement( iface ), handler, token ); \
}

DEFINE_UIE_EV_ADD( KeyUp, WINUI_EV_KEY_UP )
DEFINE_UIE_EV_ADD( KeyDown, WINUI_EV_KEY_DOWN )
DEFINE_UIE_EV_ADD( GotFocus, WINUI_EV_GOT_FOCUS )
DEFINE_UIE_EV_ADD( LostFocus, WINUI_EV_LOST_FOCUS )
DEFINE_UIE_EV_ADD( PointerPressed, WINUI_EV_POINTER_PRESSED )
DEFINE_UIE_EV_ADD( PointerMoved, WINUI_EV_POINTER_MOVED )
DEFINE_UIE_EV_ADD( PointerReleased, WINUI_EV_POINTER_RELEASED )
DEFINE_UIE_EV_ADD( PointerEntered, WINUI_EV_POINTER_ENTERED )
DEFINE_UIE_EV_ADD( PointerExited, WINUI_EV_POINTER_EXITED )
DEFINE_UIE_EV_ADD( PointerCaptureLost, WINUI_EV_POINTER_CAPTURE_LOST )
DEFINE_UIE_EV_ADD( PointerWheelChanged, WINUI_EV_POINTER_WHEEL )

/* Face-safe slot 4: the raw base mapper reads class_name past the struct
 * end when called through the IUIElement face (WA ucrtbase+0x48cd8 AV). */
static HRESULT WINAPI uie_GetRuntimeClassName( void *iface, HSTRING *name )
{
    struct xaml_element *impl = impl_from_IUIElement( iface );
    return element_GetRuntimeClassName( &impl->IInspectable_iface, name );
}

static const void *uielement_vtbl[256] =
{
    [0] = uie_QueryInterface,
    [1] = uie_AddRef,
    [2] = uie_Release,
    [3] = element_GetIids,
    [4] = uie_GetRuntimeClassName,
    [5] = element_GetTrustLevel,
    [6 ... 7] = element_generic_slot,
    [8] = uie_get_ptr,   /* GetValue */
    [9] = element_generic_slot,
    [10] = uie_set_visibility,
    [11] = uie_get_visibility,
    [12] = uie_get_ptr,  /* ReadLocalValue */
    [13] = uie_get_ptr,  /* GetAnimationBaseValue */
    [14 ... 22] = element_generic_slot,
    [23] = uie_get_visibility,
    [24] = uie_set_visibility,
    [25 ... 106] = element_generic_slot,
    [107] = uie_get_ActualOffset,
    [108] = uie_get_ActualSize,
    [109] = uie_get_XamlRoot,
    [110 ... 112] = element_generic_slot,
    [113] = uie_get_RasterizationScale,
    [114 ... 129] = element_generic_slot,
    [130] = uie_add_KeyUp, [131] = winui_ev_remove,
    [132] = uie_add_KeyDown, [133] = winui_ev_remove,
    [134] = uie_add_GotFocus, [135] = winui_ev_remove,
    [136] = uie_add_LostFocus, [137] = winui_ev_remove,
    [138 ... 143] = element_generic_slot,
    [144] = element_add_event_generic, [145] = element_remove_event_generic, /* DragEnter */
    [146] = element_add_event_generic, [147] = element_remove_event_generic, /* DragLeave */
    [148] = element_add_event_generic, [149] = element_remove_event_generic, /* DragOver */
    [150] = element_add_event_generic, [151] = element_remove_event_generic, /* Drop */
    [152] = uie_add_PointerPressed, [153] = winui_ev_remove,
    [154] = uie_add_PointerMoved, [155] = winui_ev_remove,
    [156] = uie_add_PointerReleased, [157] = winui_ev_remove,
    [158] = uie_add_PointerEntered, [159] = winui_ev_remove,
    [160] = uie_add_PointerExited, [161] = winui_ev_remove,
    [162] = uie_add_PointerCaptureLost, [163] = winui_ev_remove,
    [164] = element_add_event_generic, [165] = element_remove_event_generic, /* PointerCanceled */
    [166] = uie_add_PointerWheelChanged, [167] = winui_ev_remove,
    [168 ... 203] = element_generic_slot,
    [204] = element_add_event_generic, [205] = element_remove_event_generic, /* PreviewKeyDown */
    [206] = element_add_event_generic, [207] = element_remove_event_generic, /* PreviewKeyUp */
    [208 ... 216] = element_generic_slot,
    [217] = uie_TransformToVisual,
    [218 ... 225] = element_generic_slot,
    [226] = uie_Focus,
    [227 ... 255] = element_generic_slot,
};

static inline struct xaml_element *impl_from_IFrameworkElement( void *iface )
{
    return CONTAINING_RECORD( (IInspectable *)iface, struct xaml_element, IFrameworkElement_iface );
}
static HRESULT WINAPI fe_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct xaml_element *impl = impl_from_IFrameworkElement( iface );
    return element_QueryInterface( &impl->IInspectable_iface, iid, out );
}
static ULONG WINAPI fe_AddRef( void *iface )
{
    struct xaml_element *impl = impl_from_IFrameworkElement( iface );
    return element_AddRef( &impl->IInspectable_iface );
}
static ULONG WINAPI fe_Release( void *iface )
{
    struct xaml_element *impl = impl_from_IFrameworkElement( iface );
    return element_Release( &impl->IInspectable_iface );
}
static HRESULT WINAPI fe_GetIids( void *iface, ULONG *count, IID **iids )
{
    struct xaml_element *impl = impl_from_IFrameworkElement( iface );
    return element_GetIids( &impl->IInspectable_iface, count, iids );
}
static HRESULT WINAPI fe_GetRuntimeClassName( void *iface, HSTRING *name )
{
    struct xaml_element *impl = impl_from_IFrameworkElement( iface );
    return element_GetRuntimeClassName( &impl->IInspectable_iface, name );
}
static HRESULT WINAPI fe_GetTrustLevel( void *iface, TrustLevel *level )
{
    struct xaml_element *impl = impl_from_IFrameworkElement( iface );
    return element_GetTrustLevel( &impl->IInspectable_iface, level );
}
static HRESULT WINAPI fe_get_Resources( void *iface, void **out )
{
    static IInspectable *g_empty_fe_rd = NULL;
    if (!out) return E_POINTER;
    if (!g_empty_fe_rd && resource_dictionary_factory)
        IActivationFactory_ActivateInstance( resource_dictionary_factory, &g_empty_fe_rd );
    *out = g_empty_fe_rd;
    if (g_empty_fe_rd) IInspectable_AddRef( g_empty_fe_rd );
    return S_OK;
}
static HRESULT WINAPI fe_add_Loaded( void *iface, void *handler, EventRegistrationToken *token )
{
    struct xaml_element *impl = impl_from_IFrameworkElement( iface );
    return element_add_Loaded( &impl->IInspectable_iface, handler, token );
}
static HRESULT WINAPI fe_remove_Loaded( void *iface, EventRegistrationToken token )
{
    struct xaml_element *impl = impl_from_IFrameworkElement( iface );
    return element_remove_Loaded( &impl->IInspectable_iface, token );
}
static HRESULT WINAPI fe_add_SizeChanged( void *iface, void *handler, EventRegistrationToken *token )
{
    return winui_ev_add( WINUI_EV_SIZE_CHANGED, impl_from_IFrameworkElement( iface ), handler, token );
}
static HRESULT WINAPI fe_add_EffectiveViewportChanged( void *iface, void *handler, EventRegistrationToken *token )
{
    return winui_ev_add( WINUI_EV_EFFECTIVE_VIEWPORT, impl_from_IFrameworkElement( iface ), handler, token );
}

static const void *framework_element_vtbl[96] =
{
    [0] = fe_QueryInterface,
    [1] = fe_AddRef,
    [2] = fe_Release,
    [3] = fe_GetIids,
    [4] = fe_GetRuntimeClassName,
    [5] = fe_GetTrustLevel,
    [6] = element_generic_slot,
    [7] = fe_get_Resources,
    [8 ... 12] = element_generic_slot,
    [13] = element_get_ActualWidth,
    [14] = element_get_ActualHeight,
    [15 ... 56] = element_generic_slot,
    [57] = element_get_RequestedTheme,
    [58] = element_put_RequestedTheme,
    [59] = element_get_IsLoaded,
    [60] = element_generic_slot,
    [61] = fe_add_Loaded,
    [62] = fe_remove_Loaded,
    [63] = element_add_event_generic, [64] = element_remove_event_generic,
    [65] = element_add_event_generic, [66] = element_remove_event_generic,
    [67] = fe_add_SizeChanged, [68] = winui_ev_remove,
    [69] = element_add_event_generic, [70] = element_remove_event_generic,
    [71] = element_add_event_generic,
    [72] = fe_add_Loaded,
    [73] = element_add_event_generic, [74] = element_remove_event_generic,
    [75] = fe_add_EffectiveViewportChanged, [76] = winui_ev_remove,
    [77 ... 95] = element_generic_slot,
};

static inline struct xaml_element *impl_from_ITextBlock( void *iface )
{
    return CONTAINING_RECORD( (IInspectable *)iface, struct xaml_element, ITextBlock_iface );
}
static HRESULT WINAPI tb_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct xaml_element *impl = impl_from_ITextBlock( iface );
    return element_QueryInterface( &impl->IInspectable_iface, iid, out );
}
static ULONG WINAPI tb_AddRef( void *iface )
{
    struct xaml_element *impl = impl_from_ITextBlock( iface );
    return element_AddRef( &impl->IInspectable_iface );
}
static ULONG WINAPI tb_Release( void *iface )
{
    struct xaml_element *impl = impl_from_ITextBlock( iface );
    return element_Release( &impl->IInspectable_iface );
}
static HRESULT WINAPI tb_GetIids( void *iface, ULONG *count, IID **iids )
{
    struct xaml_element *impl = impl_from_ITextBlock( iface );
    return element_GetIids( &impl->IInspectable_iface, count, iids );
}
static HRESULT WINAPI tb_GetRuntimeClassName( void *iface, HSTRING *name )
{
    struct xaml_element *impl = impl_from_ITextBlock( iface );
    return element_GetRuntimeClassName( &impl->IInspectable_iface, name );
}
static HRESULT WINAPI tb_GetTrustLevel( void *iface, TrustLevel *level )
{
    struct xaml_element *impl = impl_from_ITextBlock( iface );
    return element_GetTrustLevel( &impl->IInspectable_iface, level );
}

static const void *textblock_vtbl[128] =
{
    [0] = tb_QueryInterface,
    [1] = tb_AddRef,
    [2] = tb_Release,
    [3] = tb_GetIids,
    [4] = tb_GetRuntimeClassName,
    [5] = tb_GetTrustLevel,
    [6 ... 62] = element_generic_slot,
    [63] = element_add_event_generic,
    [64] = element_remove_event_generic,
    [65] = element_add_event_generic,
    [66] = element_remove_event_generic,
    [67 ... 127] = element_generic_slot,
};

static HRESULT element_create( IInspectable *outer, IInspectable **inner, void **instance )
{
    struct xaml_element *impl;
    if (!instance) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)vtbl_dup( grid_vtbl );
    impl->IGrid_iface.lpVtbl = (const struct IInspectableVtbl *)vtbl_dup( grid_vtbl );
    impl->IPanel_iface.lpVtbl = (const struct IInspectableVtbl *)vtbl_dup( panel_vtbl );
    impl->IContentControl_iface.lpVtbl = (const struct IInspectableVtbl *)vtbl_dup( content_control_vtbl );
    impl->IRowDefinition_iface.lpVtbl = (const struct IInspectableVtbl *)vtbl_dup( row_def_vtbl );
    impl->IColumnDefinition_iface.lpVtbl = (const struct IInspectableVtbl *)vtbl_dup( col_def_vtbl );
    impl->IWebView2_iface.lpVtbl = (const struct IInspectableVtbl *)vtbl_dup( wv2_vtbl );
    impl->IWebView22_iface.lpVtbl = (const struct IInspectableVtbl *)vtbl_dup( wv22_vtbl );
    impl->IUIElement_iface.lpVtbl = (const struct IInspectableVtbl *)vtbl_dup_n( uielement_vtbl, 256 );
    impl->IFrameworkElement_iface.lpVtbl = (const struct IInspectableVtbl *)vtbl_dup_n( framework_element_vtbl, 96 );
    impl->ITextBlock_iface.lpVtbl = (const struct IInspectableVtbl *)textblock_vtbl;
    impl->IDependencyObject_iface.lpVtbl = (const struct IInspectableVtbl *)vtbl_dup_n( wv2_do_vtbl, 64 );
    impl->IWeakReferenceSource_iface.lpVtbl = (const IUnknownVtbl *)weak_src_vtbl;
    impl->class_name = L"Windows.UI.Xaml.Controls.Grid";
    impl->ref = 1;
    impl->outer = outer;
    xaml_create_dcomp_visual( &impl->visual );
    if (inner)
    {
        *inner = &impl->IInspectable_iface;
        IInspectable_AddRef( *inner );
    }
    *instance = &impl->IInspectable_iface;
    return S_OK;
}

HRESULT element_create_typed( const WCHAR *class_name, void **instance )
{
    struct xaml_element *impl = NULL;
    HRESULT hr = element_create( NULL, NULL, (void **)&impl );
    if (SUCCEEDED(hr) && impl)
    {
        impl->class_name = class_name;
        if (class_name && (uwp_wstr_substr(class_name, L"Grid") || uwp_wstr_substr(class_name, L"Panel") || uwp_wstr_substr(class_name, L"Canvas")))
            impl->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)grid_vtbl;
        else if (class_name && (uwp_wstr_substr(class_name, L"ContentControl") || uwp_wstr_substr(class_name, L"Border") || uwp_wstr_substr(class_name, L"Button") || uwp_wstr_substr(class_name, L"UserControl")))
            impl->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)content_control_vtbl;
        else if (class_name && uwp_wstr_substr(class_name, L"RowDefinition"))
            impl->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)row_def_vtbl;
        else if (class_name && uwp_wstr_substr(class_name, L"ColumnDefinition"))
            impl->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)col_def_vtbl;
        else if (class_name && uwp_wstr_substr(class_name, L"WebView"))
        {
            impl->is_webview = TRUE;
            impl->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)element_vtbl;
        }
        else
            impl->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)element_vtbl;

        *instance = &impl->IInspectable_iface;
    }
    return hr;
}

static HRESULT WINAPI grid_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    return element_create( NULL, NULL, (void **)instance );
}

static HRESULT WINAPI grid_factory_CreateInstance( void *iface, void *outer, void **inner, void **instance )
{
    TRACE( "iface %p, outer %p, inner %p, instance %p\n", iface, outer, inner, instance );
    return element_create( (IInspectable *)outer, (IInspectable **)inner, instance );
}

/* RowDefinition/ColumnDefinition need their own vtbl: the app's WindowEx ctor calls
 * `new RowDefinition()` then rd.MinHeight = 48. On the shared grid vtbl, slot 12 is
 * get_ColumnDefinitions(iface, out) and the double 48.0 lands as `out` -> store to
 * 0x4048000000000000 -> AccessViolationException (AV bt[9] get_ColumnDefinitions+0x26). */
static HRESULT WINAPI rowdef_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    HRESULT hr = element_create_typed( L"Microsoft.UI.Xaml.Controls.RowDefinition", (void **)instance );
    TRACE( "rowdef_factory_ActivateInstance -> %p hr %08lx\n", (void *)*instance, hr );
    return hr;
}

static HRESULT WINAPI rowdef_factory_CreateInstance( void *iface, void *outer, void **inner, void **instance )
{
    struct xaml_element *impl = NULL;
    HRESULT hr = element_create_typed( L"Microsoft.UI.Xaml.Controls.RowDefinition", (void **)&impl );
    if (SUCCEEDED(hr) && impl)
    {
        if (inner) { *inner = (void *)impl; IInspectable_AddRef( (IInspectable *)*inner ); }
        *instance = (void *)impl;
    }
    TRACE( "rowdef_factory_CreateInstance outer %p -> %p hr %08lx\n", outer, (void *)impl, hr );
    return hr;
}

static HRESULT WINAPI coldef_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    HRESULT hr = element_create_typed( L"Microsoft.UI.Xaml.Controls.ColumnDefinition", (void **)instance );
    TRACE( "coldef_factory_ActivateInstance -> %p hr %08lx\n", (void *)*instance, hr );
    return hr;
}

static HRESULT WINAPI coldef_factory_CreateInstance( void *iface, void *outer, void **inner, void **instance )
{
    struct xaml_element *impl = NULL;
    HRESULT hr = element_create_typed( L"Microsoft.UI.Xaml.Controls.ColumnDefinition", (void **)&impl );
    if (SUCCEEDED(hr) && impl)
    {
        if (inner) { *inner = (void *)impl; IInspectable_AddRef( (IInspectable *)*inner ); }
        *instance = (void *)impl;
    }
    TRACE( "coldef_factory_CreateInstance outer %p -> %p hr %08lx\n", outer, (void *)impl, hr );
    return hr;
}

static HRESULT WINAPI coll_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    return collection_create( (void **)instance );
}

static HRESULT WINAPI coll_factory_CreateInstance( void *iface, void *outer, void **inner, void **instance )
{
    return collection_create( instance );
}

static const void *grid_factory_vtbl[] =
{
    frame_factory_QueryInterface,
    frame_factory_AddRef,
    frame_factory_Release,
    frame_factory_GetIids,
    frame_factory_GetRuntimeClassName,
    frame_factory_GetTrustLevel,
    grid_factory_ActivateInstance,  /* slot 6: ActivateInstance */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot,
};

static const void *grid_composable_vtbl[] =
{
    composable_factory_QueryInterface,     /* 0: QI */
    composable_factory_AddRef,             /* 1: AddRef */
    composable_factory_Release,            /* 2: Release */
    frame_factory_GetIids,                 /* 3: GetIids */
    frame_factory_GetRuntimeClassName,     /* 4: GetRuntimeClassName */
    frame_factory_GetTrustLevel,           /* 5: GetTrustLevel */
    grid_factory_CreateInstance,           /* 6: CreateInstance(outer, inner, instance) */
    grid_factory_CreateInstance,           /* 7 */
    grid_factory_CreateInstance,           /* 8 */
    grid_factory_CreateInstance,           /* 9 */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot,
};

static struct frame_factory grid_factory_obj =
{
    {(const struct IActivationFactoryVtbl *)grid_factory_vtbl},
    {(const struct IInspectableVtbl *)grid_composable_vtbl},
    1,
    { NULL },
    { 0 }, /* Phase B6: trailing flat core filled by init */
};
IActivationFactory *grid_factory = &grid_factory_obj.IActivationFactory_iface;

static const void *row_def_factory_vtbl[64] =
{
    [0] = frame_factory_QueryInterface,
    [1] = frame_factory_AddRef,
    [2] = frame_factory_Release,
    [3] = frame_factory_GetIids,
    [4] = frame_factory_GetRuntimeClassName,
    [5] = frame_factory_GetTrustLevel,
    [6] = rowdef_factory_ActivateInstance,
    [7 ... 63] = frame_generic_slot,
};

static const void *row_def_composable_vtbl[64] =
{
    [0] = composable_factory_QueryInterface,
    [1] = composable_factory_AddRef,
    [2] = composable_factory_Release,
    [3] = frame_factory_GetIids,
    [4] = frame_factory_GetRuntimeClassName,
    [5] = frame_factory_GetTrustLevel,
    [6 ... 9] = rowdef_factory_CreateInstance,
    [10 ... 63] = frame_generic_slot,
};

static const void *col_def_factory_vtbl[64] =
{
    [0] = frame_factory_QueryInterface,
    [1] = frame_factory_AddRef,
    [2] = frame_factory_Release,
    [3] = frame_factory_GetIids,
    [4] = frame_factory_GetRuntimeClassName,
    [5] = frame_factory_GetTrustLevel,
    [6] = coldef_factory_ActivateInstance,
    [7 ... 63] = frame_generic_slot,
};

static const void *col_def_composable_vtbl[64] =
{
    [0] = composable_factory_QueryInterface,
    [1] = composable_factory_AddRef,
    [2] = composable_factory_Release,
    [3] = frame_factory_GetIids,
    [4] = frame_factory_GetRuntimeClassName,
    [5] = frame_factory_GetTrustLevel,
    [6 ... 9] = coldef_factory_CreateInstance,
    [10 ... 63] = frame_generic_slot,
};

static struct frame_factory row_def_factory_obj =
{
    {(const struct IActivationFactoryVtbl *)row_def_factory_vtbl},
    {(const struct IInspectableVtbl *)row_def_composable_vtbl},
    1,
    { NULL },
    { 0 }, /* Phase B6: trailing flat core filled by init */
};
IActivationFactory *row_def_factory = &row_def_factory_obj.IActivationFactory_iface;

static struct frame_factory col_def_factory_obj =
{
    {(const struct IActivationFactoryVtbl *)col_def_factory_vtbl},
    {(const struct IInspectableVtbl *)col_def_composable_vtbl},
    1,
    { NULL },
    { 0 }, /* Phase B6: trailing flat core filled by init */
};
IActivationFactory *col_def_factory = &col_def_factory_obj.IActivationFactory_iface;

/* Canvas factory */
static HRESULT WINAPI canvas_get_property( void *iface, void **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    return dependency_property_create( NULL, (IDependencyProperty **)value );
}
static HRESULT WINAPI canvas_stub_f64( void *iface, void *elem, double *val )
{
    if (val) *val = 0.0;
    return S_OK;
}
static HRESULT WINAPI canvas_stub_i32( void *iface, void *elem, int *val )
{
    if (val) *val = 0;
    return S_OK;
}
static HRESULT WINAPI canvas_stub_ok( void *iface, ... )
{
    return S_OK;
}

struct canvas_factory_s
{
    IActivationFactory IActivationFactory_iface;
    IInspectable IComposableFactory_iface;
    IInspectable ICanvasStatics_iface;
    struct winrt_obj core;
};

static struct canvas_factory_s canvas_factory_obj;

/* Table-driven IID dispatch (wine/winrt_object.h).  The fixed singleton
 * Canvas factory keeps AddRef 2 / Release 1, slot-0 IActivationFactory
 * identity, the ICanvasStatics/ICanvasFactory faces, its 1-IID GetIids stub
 * and its historical combase tracker arm (default resolver). */
static const struct winrt_flat_face_entry canvas_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct canvas_factory_s, IActivationFactory_iface ) },
    { &IID_ICanvasStatics_UWP, offsetof( struct canvas_factory_s, ICanvasStatics_iface ) },
    { &IID_ICanvasFactory, offsetof( struct canvas_factory_s, IComposableFactory_iface ) },
};
static const struct winrt_type canvas_factory_type =
{
    "Windows.UI.Xaml.Controls.Canvas",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,   /* activate: ActivateInstance stays element_create_typed */
    NULL,   /* destroy: static singleton stays allocated */
    NULL,   /* reject_iids: historical tracker arm preserved */
    0,
    canvas_factory_faces,
    ARRAY_SIZE( canvas_factory_faces ),
};

static ULONG WINAPI canvas_factory_AddRef( void *iface )
{
    return winrt_obj_addref( &canvas_factory_obj.core );
}
static ULONG WINAPI canvas_factory_Release( void *iface )
{
    return winrt_obj_release( &canvas_factory_obj.core );
}

static HRESULT WINAPI canvas_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    TRACE( "iface %p, iid %s, out %p\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &canvas_factory_obj.core, iface, iid, out );
}

static HRESULT WINAPI canvas_factory_GetIids( void *iface, ULONG *count, IID **iids )
{
    IID *array;
    if (!count || !iids) return E_POINTER;
    array = CoTaskMemAlloc( sizeof(IID) );
    if (!array) return E_OUTOFMEMORY;
    array[0] = IID_ICanvasStatics_UWP;
    *count = 1;
    *iids = array;
    return S_OK;
}
static HRESULT WINAPI canvas_factory_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Controls.Canvas", 31, name );
}
static HRESULT WINAPI canvas_factory_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI canvas_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    return element_create_typed( L"Microsoft.UI.Xaml.Controls.Canvas", (void **)instance );
}
static HRESULT WINAPI canvas_factory_CreateInstance( void *iface, void *outer, void **inner, void **instance )
{
    struct xaml_element *impl = NULL;
    HRESULT hr = element_create_typed( L"Microsoft.UI.Xaml.Controls.Canvas", (void **)&impl );
    if (SUCCEEDED(hr) && impl)
    {
        impl->outer = (IInspectable *)outer;
        if (inner) { *inner = &impl->IInspectable_iface; IInspectable_AddRef(*inner); }
        *instance = &impl->IInspectable_iface;
    }
    return hr;
}

static const void *canvas_activation_vtbl[] =
{
    canvas_factory_QueryInterface,           /* 0: QI */
    canvas_factory_AddRef,                   /* 1: AddRef */
    canvas_factory_Release,                  /* 2: Release */
    canvas_factory_GetIids,                  /* 3: GetIids */
    canvas_factory_GetRuntimeClassName,      /* 4: GetRuntimeClassName */
    canvas_factory_GetTrustLevel,            /* 5: GetTrustLevel */
    canvas_factory_ActivateInstance,         /* 6: ActivateInstance */
};

static const void *canvas_composable_vtbl[] =
{
    canvas_factory_QueryInterface,           /* 0: QI */
    canvas_factory_AddRef,                   /* 1: AddRef */
    canvas_factory_Release,                  /* 2: Release */
    canvas_factory_GetIids,                  /* 3: GetIids */
    canvas_factory_GetRuntimeClassName,      /* 4: GetRuntimeClassName */
    canvas_factory_GetTrustLevel,            /* 5: GetTrustLevel */
    canvas_factory_CreateInstance,           /* 6: CreateInstance(outer, inner, instance) */
    canvas_factory_CreateInstance,           /* 7 */
    canvas_factory_CreateInstance,           /* 8 */
    canvas_factory_CreateInstance,           /* 9 */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot,
};

static const void *canvas_statics_vtbl[] =
{
    canvas_factory_QueryInterface,           /* 0: QI */
    canvas_factory_AddRef,                   /* 1: AddRef */
    canvas_factory_Release,                  /* 2: Release */
    canvas_factory_GetIids,                  /* 3: GetIids */
    canvas_factory_GetRuntimeClassName,      /* 4: GetRuntimeClassName */
    canvas_factory_GetTrustLevel,            /* 5: GetTrustLevel */
    canvas_get_property,                     /* 6: get_LeftProperty */
    canvas_stub_ok,                          /* 7: SetLeft */
    canvas_stub_f64,                         /* 8: GetLeft */
    canvas_get_property,                     /* 9: get_TopProperty */
    canvas_stub_ok,                          /* 10: SetTop */
    canvas_stub_f64,                         /* 11: GetTop */
    canvas_get_property,                     /* 12: get_ZIndexProperty */
    canvas_stub_ok,                          /* 13: SetZIndex */
    canvas_stub_i32,                         /* 14: GetZIndex */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
};

static struct canvas_factory_s canvas_factory_obj =
{
    {(const struct IActivationFactoryVtbl *)canvas_activation_vtbl},
    {(const struct IInspectableVtbl *)canvas_composable_vtbl},
    {(const struct IInspectableVtbl *)canvas_statics_vtbl},
};
IActivationFactory *canvas_factory = &canvas_factory_obj.IActivationFactory_iface;

void * WINAPI uwp_test_canvas_factory( void )
{
    return canvas_factory;
}

static HRESULT WINAPI content_control_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    return element_create_typed( L"Microsoft.UI.Xaml.Controls.ContentControl", (void **)instance );
}
static HRESULT WINAPI content_control_factory_CreateInstance( void *iface, void *outer, void **inner, void **instance )
{
    struct xaml_element *impl = NULL;
    HRESULT hr = element_create_typed( L"Microsoft.UI.Xaml.Controls.ContentControl", (void **)&impl );
    if (SUCCEEDED(hr) && impl)
    {
        impl->outer = (IInspectable *)outer;
        if (inner) { *inner = &impl->IInspectable_iface; IInspectable_AddRef(*inner); }
        *instance = &impl->IInspectable_iface;
    }
    return hr;
}

static const void *content_control_factory_vtbl[] =
{
    frame_factory_QueryInterface,
    frame_factory_AddRef,
    frame_factory_Release,
    frame_factory_GetIids,
    frame_factory_GetRuntimeClassName,
    frame_factory_GetTrustLevel,
    content_control_factory_ActivateInstance,
};

static const void *content_control_composable_vtbl[] =
{
    composable_factory_QueryInterface,     /* 0: QI */
    composable_factory_AddRef,             /* 1: AddRef */
    composable_factory_Release,            /* 2: Release */
    frame_generic_slot, frame_generic_slot, frame_generic_slot,
    content_control_factory_CreateInstance,/* 6: CreateInstance */
    content_control_factory_CreateInstance,/* 7 */
    content_control_factory_CreateInstance,/* 8 */
    content_control_factory_CreateInstance,/* 9 */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot,
};

static struct frame_factory content_control_factory_obj =
{
    {(const struct IActivationFactoryVtbl *)content_control_factory_vtbl},
    {(const struct IInspectableVtbl *)content_control_composable_vtbl},
    1,
    { NULL },
    { 0 }, /* Phase B6: trailing flat core filled by init */
};
IActivationFactory *content_control_factory = &content_control_factory_obj.IActivationFactory_iface;

static HRESULT WINAPI element_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    return element_create_typed( L"Microsoft.UI.Xaml.FrameworkElement", (void **)instance );
}
static HRESULT WINAPI element_factory_CreateInstance( void *iface, void *outer, void **inner, void **instance )
{
    struct xaml_element *impl = NULL;
    HRESULT hr = element_create_typed( L"Microsoft.UI.Xaml.FrameworkElement", (void **)&impl );
    if (SUCCEEDED(hr) && impl)
    {
        impl->outer = (IInspectable *)outer;
        if (inner) { *inner = &impl->IInspectable_iface; IInspectable_AddRef(*inner); }
        *instance = &impl->IInspectable_iface;
    }
    return hr;
}

static const void *element_factory_vtbl[] =
{
    frame_factory_QueryInterface,
    frame_factory_AddRef,
    frame_factory_Release,
    frame_factory_GetIids,
    frame_factory_GetRuntimeClassName,
    frame_factory_GetTrustLevel,
    element_factory_ActivateInstance,
};

static const void *element_composable_vtbl[] =
{
    composable_factory_QueryInterface,     /* 0: QI */
    composable_factory_AddRef,             /* 1: AddRef */
    composable_factory_Release,            /* 2: Release */
    frame_generic_slot, frame_generic_slot, frame_generic_slot,
    element_factory_CreateInstance,        /* 6: CreateInstance */
    element_factory_CreateInstance,        /* 7 */
    element_factory_CreateInstance,        /* 8 */
    element_factory_CreateInstance,        /* 9 */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot,
};

static struct frame_factory element_factory_obj =
{
    {(const struct IActivationFactoryVtbl *)element_factory_vtbl},
    {(const struct IInspectableVtbl *)element_composable_vtbl},
    1,
    { NULL },
    { 0 }, /* Phase B6: trailing flat core filled by init */
};
IActivationFactory *element_factory = &element_factory_obj.IActivationFactory_iface;

static HRESULT WINAPI webview2_factory_CreateInstance( void *iface, void *outer, void **inner, void **instance )
{
    struct xaml_element *impl = NULL;
    HRESULT hr = element_create( (IInspectable *)outer, (IInspectable **)inner, (void **)&impl );
    if (SUCCEEDED(hr) && impl)
    {
        impl->is_webview = TRUE;
        impl->class_name = L"Microsoft.UI.Xaml.Controls.WebView2";
        *instance = &impl->IInspectable_iface;
    }
    return hr;
}

static HRESULT WINAPI webview2_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    return webview2_factory_CreateInstance( iface, NULL, NULL, (void **)instance );
}

static const void *webview2_factory_vtbl[] =
{
    frame_factory_QueryInterface,
    frame_factory_AddRef,
    frame_factory_Release,
    frame_factory_GetIids,
    frame_factory_GetRuntimeClassName,
    frame_factory_GetTrustLevel,
    webview2_factory_ActivateInstance,  /* slot 6: ActivateInstance */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot,
};

static const void *webview2_composable_vtbl[] =
{
    composable_factory_QueryInterface,     /* 0: QI */
    composable_factory_AddRef,             /* 1: AddRef */
    composable_factory_Release,            /* 2: Release */
    frame_factory_GetIids,                 /* 3: GetIids */
    frame_factory_GetRuntimeClassName,     /* 4: GetRuntimeClassName */
    frame_factory_GetTrustLevel,           /* 5: GetTrustLevel */
    webview2_factory_CreateInstance,       /* 6: CreateInstance(outer, inner, instance) */
    webview2_factory_CreateInstance,       /* 7 */
    webview2_factory_CreateInstance,       /* 8 */
    webview2_factory_CreateInstance,       /* 9 */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot,
};

static const void *webview2_statics_vtbl[] =
{
    statics_factory_QueryInterface,
    statics_factory_AddRef,
    statics_factory_Release,
    frame_factory_GetIids,
    frame_factory_GetRuntimeClassName,
    frame_factory_GetTrustLevel,
    wv2_statics_get_SourceProperty,        /* 6: get_SourceProperty */
    wv2_statics_get_prop,                  /* 7: get_CanGoForwardProperty */
    wv2_statics_get_prop,                  /* 8: get_CanGoBackProperty */
    wv2_statics_get_prop,                  /* 9: get_DefaultBackgroundColorProperty */
};

static struct frame_factory webview2_factory_obj =
{
    {(const struct IActivationFactoryVtbl *)webview2_factory_vtbl},
    {(const struct IInspectableVtbl *)webview2_composable_vtbl},
    1,
    {(const struct IInspectableVtbl *)webview2_statics_vtbl},
    { 0 }, /* Phase B6: trailing flat core filled by init */
};
IActivationFactory *webview2_factory = &webview2_factory_obj.IActivationFactory_iface;

static HRESULT WINAPI user_control_factory_CreateInstance( void *iface, void *outer, void **inner, void **instance )
{
    return uwp_element_create( L"Microsoft.UI.Xaml.Controls.UserControl",
                               (IInspectable *)outer, (IInspectable **)inner, instance );
}

static HRESULT WINAPI user_control_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    return user_control_factory_CreateInstance( iface, NULL, NULL, (void **)instance );
}

static HRESULT WINAPI user_control_factory_QI( void *iface, REFIID iid, void **out )
{
    struct frame_factory *impl = CONTAINING_RECORD( iface, struct frame_factory, IActivationFactory_iface );
    HRESULT hr;

    /* Phase D10b: primary/composable/stats arms run through the trailing flat
     * descriptor core initialized by winui_controls_objects_init(); any
     * E_NOINTERFACE falls through to frame_factory_QueryInterface so the
     * frame-family extra arms (WinUI statics aliases, composable factories)
     * keep their historical fallback order. */
    hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr != E_NOINTERFACE) return hr;
    return frame_factory_QueryInterface( iface, iid, out );
}

static HRESULT WINAPI user_control_composable_QI( void *iface, REFIID iid, void **out )
{
    struct frame_factory *impl = CONTAINING_RECORD( iface, struct frame_factory, IComposableFactory_iface );
    return user_control_factory_QI( &impl->IActivationFactory_iface, iid, out );
}

static const void *user_control_factory_vtbl[] =
{
    user_control_factory_QI,
    frame_factory_AddRef,
    frame_factory_Release,
    frame_factory_GetIids,
    frame_factory_GetRuntimeClassName,
    frame_factory_GetTrustLevel,
    user_control_factory_ActivateInstance,  /* slot 6: ActivateInstance */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot,
};

static const void *user_control_composable_vtbl[] =
{
    user_control_composable_QI,            /* 0: QI */
    composable_factory_AddRef,             /* 1: AddRef */
    composable_factory_Release,            /* 2: Release */
    frame_factory_GetIids,                 /* 3: GetIids */
    frame_factory_GetRuntimeClassName,     /* 4: GetRuntimeClassName */
    frame_factory_GetTrustLevel,           /* 5: GetTrustLevel */
    user_control_factory_CreateInstance,   /* 6: CreateInstance(outer, inner, instance) */
    user_control_factory_CreateInstance,   /* 7 */
    user_control_factory_CreateInstance,   /* 8 */
    user_control_factory_CreateInstance,   /* 9 */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot,
};

static struct frame_factory user_control_factory_obj =
{
    {(const struct IActivationFactoryVtbl *)user_control_factory_vtbl},
    {(const struct IInspectableVtbl *)user_control_composable_vtbl},
    1,
    { NULL },
    { 0 }, /* Phase B6: trailing flat core filled by init */
};
IActivationFactory *user_control_factory = &user_control_factory_obj.IActivationFactory_iface;

static const void *coll_factory_vtbl[] =
{
    frame_factory_QueryInterface,
    frame_factory_AddRef,
    frame_factory_Release,
    frame_factory_GetIids,
    frame_factory_GetRuntimeClassName,
    frame_factory_GetTrustLevel,
    coll_factory_ActivateInstance,  /* slot 6: ActivateInstance */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot,
};

static const void *coll_composable_vtbl[] =
{
    composable_factory_QueryInterface,     /* 0: QI */
    composable_factory_AddRef,             /* 1: AddRef */
    composable_factory_Release,            /* 2: Release */
    frame_factory_GetIids,                 /* 3: GetIids */
    frame_factory_GetRuntimeClassName,     /* 4: GetRuntimeClassName */
    frame_factory_GetTrustLevel,           /* 5: GetTrustLevel */
    coll_factory_CreateInstance,           /* 6: CreateInstance(outer, inner, instance) */
    coll_factory_CreateInstance,           /* 7 */
    coll_factory_CreateInstance,           /* 8 */
    coll_factory_CreateInstance,           /* 9 */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot,
};

static struct frame_factory coll_factory_obj =
{
    {(const struct IActivationFactoryVtbl *)coll_factory_vtbl},
    {(const struct IInspectableVtbl *)coll_composable_vtbl},
    1,
    { NULL },
    { 0 }, /* Phase B6: trailing flat core filled by init */
};
IActivationFactory *coll_factory = &coll_factory_obj.IActivationFactory_iface;

/* Phase B6: initialize the trailing flat cores for the legacy frame_factory
 * sibling class factories, the flat root slots and the transform slot. */
void winui_controls_objects_init( void )
{
    winrt_obj_init_flat_refs( &canvas_factory_obj.core, &canvas_factory_type,
                              (void *)&canvas_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &grid_factory_obj.core, &frame_ext_factory_type,
                              (void *)&grid_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &row_def_factory_obj.core, &frame_ext_factory_type,
                              (void *)&row_def_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &col_def_factory_obj.core, &frame_ext_factory_type,
                              (void *)&col_def_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &content_control_factory_obj.core, &frame_ext_factory_type,
                              (void *)&content_control_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &element_factory_obj.core, &frame_ext_factory_type,
                              (void *)&element_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &webview2_factory_obj.core, &frame_ext_webview2_factory_type,
                              (void *)&webview2_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &user_control_factory_obj.core, &frame_ext_factory_type,
                              (void *)&user_control_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &coll_factory_obj.core, &frame_ext_factory_type,
                              (void *)&coll_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &xaml_root_slots.core, &xaml_root_type,
                              (void *)&xaml_root_slots.lpVtbl_root, 1 );
    winrt_obj_init_flat_refs( &xaml_root_slots.weak_ref_core, &xaml_root_weak_ref_type,
                              (void *)&xaml_root_slots, 1 );
    winrt_obj_init_flat_refs( &general_transform_slot.core, &general_transform_type,
                              (void *)&general_transform_slot.lpVtbl, 1 );
}

/* Phase B6 test hook: expose legacy factory/root helper objects. */
void * WINAPI uwp_test_legacy_ext_object( long kind )
{
    switch (kind)
    {
    case 0: return &grid_factory_obj.IActivationFactory_iface;
    case 1: return &row_def_factory_obj.IActivationFactory_iface;
    case 2: return &col_def_factory_obj.IActivationFactory_iface;
    case 3: return &content_control_factory_obj.IActivationFactory_iface;
    case 4: return &element_factory_obj.IActivationFactory_iface;
    case 5: return &webview2_factory_obj.IActivationFactory_iface;
    case 6: return &user_control_factory_obj.IActivationFactory_iface;
    case 7: return &coll_factory_obj.IActivationFactory_iface;
    case 8: return (void *)&xaml_root_slots.lpVtbl_root;
    case 9: return (void *)&xaml_root_slots.lpVtbl_root2;
    case 10: return (void *)&xaml_root_slots.lpVtbl_native;
    case 11: return (void *)&xaml_root_slots.lpVtbl_weak_src;
    case 12: return (void *)&xaml_root_slots.lpVtbl_weak_ref;
    case 13: return (void *)&general_transform_slot;
    default: return NULL;
    }
}

/* Phase D10b test hook: expose legacy controls-ext factory/XamlRoot weak
 * helpers and direct legacy element_create results (heap-dup vtbl probes). */
void * WINAPI uwp_test_xaml_controls_ext_helper( long kind )
{
    switch (kind)
    {
    case 0: return &user_control_factory_obj.IActivationFactory_iface;
    case 1: return &user_control_factory_obj.IComposableFactory_iface;
    case 2: return (void *)&xaml_root_slots.lpVtbl_weak_ref;
    case 3: return (void *)&xaml_root_slots.lpVtbl_weak_src;
    case 4:
    {
        void *instance = NULL;
        if (FAILED( element_create( NULL, NULL, &instance ) )) return NULL;
        return instance;
    }
    default: return NULL;
    }
}
