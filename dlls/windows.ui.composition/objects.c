/* WinRT Windows.UI.Composition composition objects implementation: animations,
 * easing functions, clips, brushes, targets, surfaces, graphics devices and batches
 *
 * Copyright 2026 wine-ultimate contributors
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

#include "private.h"

WINE_DEFAULT_DEBUG_CHANNEL(composition);


/*
 * CompositionTarget: wraps an IDCompositionTarget created for an HWND, and
 * exposes the COM interop IDesktopWindowTargetInterop for WinAppSDK.
 */

static inline struct composition_target *impl_from_ICompositionTarget( struct ICompositionTarget *iface )
{
    return CONTAINING_RECORD( iface, struct composition_target, ICompositionTarget_iface );
}

static HRESULT WINAPI target_QueryInterface( struct ICompositionTarget *iface, REFIID iid, void **out )
{
    struct composition_target *impl = impl_from_ICompositionTarget( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown )
        || IsEqualGUID( iid, &IID_IInspectable )
        || IsEqualGUID( iid, &IID_IAgileObject )
        || IsEqualGUID( iid, &IID_ICompositionTarget ))
    {
        *out = &impl->ICompositionTarget_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ICompositionObject ))
    {
        *out = &impl->ICompositionObject_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IClosable ))
    {
        *out = &impl->IClosable_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IDesktopWindowTargetInterop ))
    {
        *out = &impl->IDesktopWindowTargetInterop_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IDCompositionTarget ))
    {
        if (!impl->dcomp_target)
        {
            *out = NULL;
            return E_NOINTERFACE;
        }
        *out = impl->dcomp_target;
        IDCompositionTarget_AddRef( impl->dcomp_target );
        return S_OK;
    }

    if (is_reference_tracker_target( iid ))
        TRACE( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    else
        FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI target_AddRef( struct ICompositionTarget *iface )
{
    struct composition_target *impl = impl_from_ICompositionTarget( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI target_Release( struct ICompositionTarget *iface )
{
    struct composition_target *impl = impl_from_ICompositionTarget( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        if (impl->dcomp_target)
        {
            IDCompositionTarget_SetRoot( impl->dcomp_target, NULL );
            IDCompositionTarget_Release( impl->dcomp_target );
        }
        if (impl->root)
            IInspectable_Release( (IInspectable *)&impl->root->IVisual_iface );
        comp_release_refs( impl->compositor, impl->properties );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI target_GetIids( struct ICompositionTarget *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI target_GetRuntimeClassName( struct ICompositionTarget *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_UI_Composition_CompositionTarget,
            ARRAYSIZE( RuntimeClass_Windows_UI_Composition_CompositionTarget ) - 1, class_name );
}

static HRESULT WINAPI target_GetTrustLevel( struct ICompositionTarget *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI target_get_Root( struct ICompositionTarget *iface, struct IVisual **value );
static HRESULT WINAPI target_put_Root( struct ICompositionTarget *iface, struct IVisual *value );

static const struct ICompositionTargetVtbl target_vtbl =
{
    target_QueryInterface,
    target_AddRef,
    target_Release,
    target_GetIids,
    target_GetRuntimeClassName,
    target_GetTrustLevel,
    target_get_Root,
    target_put_Root,
};

static HRESULT WINAPI target_get_Root( struct ICompositionTarget *iface, struct IVisual **value )
{
    struct composition_target *impl = impl_from_ICompositionTarget( iface );

    TRACE( "iface %p, value %p.\n", iface, value );

    if (!value) return E_POINTER;
    *value = NULL;
    if (!impl->root) return S_OK;
    *value = &impl->root->IVisual_iface;
    IInspectable_AddRef( (IInspectable *)*value );
    return S_OK;
}

static HRESULT WINAPI target_put_Root( struct ICompositionTarget *iface, struct IVisual *value )
{
    struct composition_target *impl = impl_from_ICompositionTarget( iface );
    struct visual *root = NULL;

    TRACE( "iface %p, value %p.\n", iface, value );

    if (value)
    {
        if (FAILED( IInspectable_QueryInterface( (IInspectable *)value, &IID_IUnknown,
                (void **)&root ) ))
            return E_NOINTERFACE;
    }
    if (impl->root == (value ? visual_from_IVisual( &root->IVisual_iface ) : NULL))
    {
        if (root) IInspectable_Release( (IInspectable *)&root->IVisual_iface );
        return S_OK;
    }
    if (impl->dcomp_target && impl->root && impl->root->dcomp_visual)
    {
        IDCompositionTarget_SetRoot( impl->dcomp_target, NULL );
    }
    if (impl->root) IInspectable_Release( (IInspectable *)&impl->root->IVisual_iface );
    impl->root = value ? visual_from_IVisual( &root->IVisual_iface ) : NULL;
    if (impl->root)
    {
        IInspectable_AddRef( (IInspectable *)&impl->root->IVisual_iface );
        IInspectable_Release( (IInspectable *)&root->IVisual_iface );

        if (impl->dcomp_target)
        {
            if (!impl->root->dcomp_visual && impl->compositor)
            {
                compositor_ensure_device( impl->compositor );
                if (impl->compositor->device)
                    IDCompositionDevice_CreateVisual( impl->compositor->device, &impl->root->dcomp_visual );
                else if (impl->compositor->desktop_device)
                    IDCompositionDesktopDevice_CreateVisual( impl->compositor->desktop_device,
                            (IDCompositionVisual2 **)&impl->root->dcomp_visual );
                else if (impl->compositor->device2)
                    IDCompositionDevice2_CreateVisual( impl->compositor->device2,
                            (IDCompositionVisual2 **)&impl->root->dcomp_visual );
            }
            if (impl->root->dcomp_visual)
            {
                IDCompositionVisual_SetOffsetX( impl->root->dcomp_visual, impl->root->offset.X );
                IDCompositionVisual_SetOffsetY( impl->root->dcomp_visual, impl->root->offset.Y );
                IDCompositionTarget_SetRoot( impl->dcomp_target, impl->root->dcomp_visual );
            }
        }
    }
    else if (impl->dcomp_target)
    {
        IDCompositionTarget_SetRoot( impl->dcomp_target, NULL );
    }
    return S_OK;
}

/* IDesktopWindowTargetInterop is a COM interop interface: plain IUnknown prologue. */
static inline struct composition_target *impl_from_target_dwt( struct IDesktopWindowTargetInterop *iface )
{
    return CONTAINING_RECORD( iface, struct composition_target, IDesktopWindowTargetInterop_iface );
}

static HRESULT WINAPI target_dwt_QueryInterface( struct IDesktopWindowTargetInterop *iface, REFIID iid,
        void **out )
{
    struct composition_target *impl = impl_from_target_dwt( iface );
    return IInspectable_QueryInterface( (IInspectable *)&impl->ICompositionTarget_iface, iid, out );
}

static ULONG WINAPI target_dwt_AddRef( struct IDesktopWindowTargetInterop *iface )
{
    struct composition_target *impl = impl_from_target_dwt( iface );
    return IInspectable_AddRef( (IInspectable *)&impl->ICompositionTarget_iface );
}

static ULONG WINAPI target_dwt_Release( struct IDesktopWindowTargetInterop *iface )
{
    struct composition_target *impl = impl_from_target_dwt( iface );
    return IInspectable_Release( (IInspectable *)&impl->ICompositionTarget_iface );
}

static HRESULT WINAPI target_dwt_Hwnd( struct IDesktopWindowTargetInterop *iface, HWND *hwnd )
{
    struct composition_target *impl = impl_from_target_dwt( iface );

    TRACE( "iface %p, hwnd %p.\n", iface, hwnd );

    if (!hwnd) return E_POINTER;
    *hwnd = impl->hwnd;
    return S_OK;
}

static const struct IDesktopWindowTargetInteropVtbl target_dwt_vtbl =
{
    target_dwt_QueryInterface,
    target_dwt_AddRef,
    target_dwt_Release,
    target_dwt_Hwnd,
};

DEFINE_INHERITED_PROLOGUE( target_object, ICompositionObject, struct composition_target,
        ICompositionTarget_iface )
COMP_OBJECT_IMPL( target_object, struct composition_target )

static const struct ICompositionObjectVtbl target_object_vtbl =
{
    target_object_QueryInterface,
    target_object_AddRef,
    target_object_Release,
    target_object_GetIids,
    target_object_GetRuntimeClassName,
    target_object_GetTrustLevel,
    target_object_get_Compositor,
    target_object_get_Dispatcher,
    target_object_get_Properties,
    target_object_StartAnimation,
    target_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( target_closable, IClosable, struct composition_target,
        ICompositionTarget_iface )
COMP_CLOSABLE_IMPL( target_closable, struct composition_target )

static const struct IClosableVtbl target_closable_vtbl =
{
    target_closable_QueryInterface,
    target_closable_AddRef,
    target_closable_Release,
    target_closable_GetIids,
    target_closable_GetRuntimeClassName,
    target_closable_GetTrustLevel,
    target_closable_Close,
};

struct composition_target *composition_target_create( struct compositor *compositor,
        struct IDCompositionTarget *dcomp_target, HWND hwnd )
{
    struct composition_target *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionTarget_iface.lpVtbl = &target_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &target_object_vtbl;
    impl->IClosable_iface.lpVtbl = &target_closable_vtbl;
    impl->IDesktopWindowTargetInterop_iface.lpVtbl = &target_dwt_vtbl;
    impl->ref = 1;
    impl->compositor = compositor;
    impl->dcomp_target = dcomp_target;
    impl->hwnd = hwnd;
    if (dcomp_target) IDCompositionTarget_AddRef( dcomp_target );
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}

/*
 * CompositionGraphicsDevice.
 */

static inline struct graphics_device *impl_from_ICompositionGraphicsDevice(
        struct ICompositionGraphicsDevice *iface )
{
    return CONTAINING_RECORD( iface, struct graphics_device, ICompositionGraphicsDevice_iface );
}

static HRESULT WINAPI graphics_device_QueryInterface( struct ICompositionGraphicsDevice *iface,
        REFIID iid, void **out )
{
    struct graphics_device *impl = impl_from_ICompositionGraphicsDevice( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown )
        || IsEqualGUID( iid, &IID_IInspectable )
        || IsEqualGUID( iid, &IID_IAgileObject )
        || IsEqualGUID( iid, &IID_ICompositionGraphicsDevice ))
    {
        *out = &impl->ICompositionGraphicsDevice_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ICompositionObject ))
    {
        *out = &impl->ICompositionObject_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IClosable ))
    {
        *out = &impl->IClosable_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    if (is_reference_tracker_target( iid ))
        TRACE( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    else
        FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI graphics_device_AddRef( struct ICompositionGraphicsDevice *iface )
{
    struct graphics_device *impl = impl_from_ICompositionGraphicsDevice( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI graphics_device_Release( struct ICompositionGraphicsDevice *iface )
{
    struct graphics_device *impl = impl_from_ICompositionGraphicsDevice( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        if (impl->dcomp_device) IDCompositionDevice2_Release( impl->dcomp_device );
        comp_release_refs( impl->compositor, impl->properties );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI graphics_device_GetIids( struct ICompositionGraphicsDevice *iface,
        ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI graphics_device_GetRuntimeClassName( struct ICompositionGraphicsDevice *iface,
        HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_UI_Composition_CompositionGraphicsDevice,
            ARRAYSIZE( RuntimeClass_Windows_UI_Composition_CompositionGraphicsDevice ) - 1, class_name );
}

static HRESULT WINAPI graphics_device_GetTrustLevel( struct ICompositionGraphicsDevice *iface,
        TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI graphics_device_CreateDrawingSurface( struct ICompositionGraphicsDevice *iface,
        Size pixels, enum DirectXPixelFormat format, enum DirectXAlphaMode mode,
        struct ICompositionDrawingSurface **result )
{
    FIXME( "iface %p, pixels %gx%g, format %u, mode %u, result %p stub!\n", iface,
            pixels.Width, pixels.Height, format, mode, result );
    if (result) *result = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI graphics_device_add_RenderingDeviceReplaced( struct ICompositionGraphicsDevice *iface,
        __FITypedEventHandler_2_Windows__CUI__CComposition__CCompositionGraphicsDevice_Windows__CUI__CComposition__CRenderingDeviceReplacedEventArgs *handler,
        EventRegistrationToken *token )
{
    FIXME( "iface %p, handler %p, token %p stub!\n", iface, handler, token );
    if (token) token->value = 1;
    return S_OK;
}

static HRESULT WINAPI graphics_device_remove_RenderingDeviceReplaced( struct ICompositionGraphicsDevice *iface,
        EventRegistrationToken token )
{
    TRACE( "iface %p, token %s stub!\n", iface, wine_dbgstr_longlong( token.value ) );
    return S_OK;
}

static const struct ICompositionGraphicsDeviceVtbl graphics_device_vtbl =
{
    graphics_device_QueryInterface,
    graphics_device_AddRef,
    graphics_device_Release,
    graphics_device_GetIids,
    graphics_device_GetRuntimeClassName,
    graphics_device_GetTrustLevel,
    graphics_device_CreateDrawingSurface,
    graphics_device_add_RenderingDeviceReplaced,
    graphics_device_remove_RenderingDeviceReplaced,
};

DEFINE_INHERITED_PROLOGUE( graphics_device_object, ICompositionObject, struct graphics_device,
        ICompositionGraphicsDevice_iface )
COMP_OBJECT_IMPL( graphics_device_object, struct graphics_device )

static const struct ICompositionObjectVtbl graphics_device_object_vtbl =
{
    graphics_device_object_QueryInterface,
    graphics_device_object_AddRef,
    graphics_device_object_Release,
    graphics_device_object_GetIids,
    graphics_device_object_GetRuntimeClassName,
    graphics_device_object_GetTrustLevel,
    graphics_device_object_get_Compositor,
    graphics_device_object_get_Dispatcher,
    graphics_device_object_get_Properties,
    graphics_device_object_StartAnimation,
    graphics_device_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( graphics_device_closable, IClosable, struct graphics_device,
        ICompositionGraphicsDevice_iface )
COMP_CLOSABLE_IMPL( graphics_device_closable, struct graphics_device )

static const struct IClosableVtbl graphics_device_closable_vtbl =
{
    graphics_device_closable_QueryInterface,
    graphics_device_closable_AddRef,
    graphics_device_closable_Release,
    graphics_device_closable_GetIids,
    graphics_device_closable_GetRuntimeClassName,
    graphics_device_closable_GetTrustLevel,
    graphics_device_closable_Close,
};

struct graphics_device *graphics_device_create( struct compositor *compositor,
        struct IDCompositionDevice2 *dcomp_device )
{
    struct graphics_device *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionGraphicsDevice_iface.lpVtbl = &graphics_device_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &graphics_device_object_vtbl;
    impl->IClosable_iface.lpVtbl = &graphics_device_closable_vtbl;
    impl->ref = 1;
    impl->compositor = compositor;
    impl->dcomp_device = dcomp_device;
    if (impl->dcomp_device) IDCompositionDevice2_AddRef( impl->dcomp_device );
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}

/*
 * CompositionSurface: a WinRT wrapper over a DirectComposition surface (created
 * from an HWND, a shared handle or the compositor device) or over a DXGI swap chain.
 */

static inline struct composition_surface *impl_from_ICompositionSurface( struct ICompositionSurface *iface )
{
    return CONTAINING_RECORD( iface, struct composition_surface, ICompositionSurface_iface );
}

static HRESULT WINAPI surface_QueryInterface( struct ICompositionSurface *iface, REFIID iid, void **out )
{
    struct composition_surface *impl = impl_from_ICompositionSurface( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown )
        || IsEqualGUID( iid, &IID_IInspectable )
        || IsEqualGUID( iid, &IID_IAgileObject )
        || IsEqualGUID( iid, &IID_ICompositionSurface ))
    {
        *out = &impl->ICompositionSurface_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ICompositionObject ))
    {
        *out = &impl->ICompositionObject_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IClosable ))
    {
        *out = &impl->IClosable_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    /* Interop: expose the wrapped DirectComposition object through this interface. */
    if (impl->dcomp_surface)
    {
        HRESULT hr = IUnknown_QueryInterface( impl->dcomp_surface, iid, out );
        if (SUCCEEDED( hr )) return S_OK;
    }
    if (impl->swap_chain)
    {
        HRESULT hr = IDXGISwapChain_QueryInterface( impl->swap_chain, iid, out );
        if (SUCCEEDED( hr )) return S_OK;
    }

    if (is_reference_tracker_target( iid ))
        TRACE( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    else
        FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI surface_AddRef( struct ICompositionSurface *iface )
{
    struct composition_surface *impl = impl_from_ICompositionSurface( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI surface_Release( struct ICompositionSurface *iface )
{
    struct composition_surface *impl = impl_from_ICompositionSurface( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        if (impl->dcomp_surface) IUnknown_Release( impl->dcomp_surface );
        if (impl->swap_chain) IDXGISwapChain_Release( impl->swap_chain );
        comp_release_refs( impl->compositor, impl->properties );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI surface_GetIids( struct ICompositionSurface *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static const WCHAR composition_surface_class_name[] = L"Windows.UI.Composition.CompositionSurface";

static HRESULT WINAPI surface_GetRuntimeClassName( struct ICompositionSurface *iface, HSTRING *class_name )
{
    return WindowsCreateString( composition_surface_class_name,
            lstrlenW( composition_surface_class_name ), class_name );
}

static HRESULT WINAPI surface_GetTrustLevel( struct ICompositionSurface *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static const struct ICompositionSurfaceVtbl surface_vtbl =
{
    surface_QueryInterface,
    surface_AddRef,
    surface_Release,
    surface_GetIids,
    surface_GetRuntimeClassName,
    surface_GetTrustLevel,
};

DEFINE_INHERITED_PROLOGUE( surface_object, ICompositionObject, struct composition_surface,
        ICompositionSurface_iface )
COMP_OBJECT_IMPL( surface_object, struct composition_surface )

static const struct ICompositionObjectVtbl surface_object_vtbl =
{
    surface_object_QueryInterface,
    surface_object_AddRef,
    surface_object_Release,
    surface_object_GetIids,
    surface_object_GetRuntimeClassName,
    surface_object_GetTrustLevel,
    surface_object_get_Compositor,
    surface_object_get_Dispatcher,
    surface_object_get_Properties,
    surface_object_StartAnimation,
    surface_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( surface_closable, IClosable, struct composition_surface,
        ICompositionSurface_iface )
COMP_CLOSABLE_IMPL( surface_closable, struct composition_surface )

static const struct IClosableVtbl surface_closable_vtbl =
{
    surface_closable_QueryInterface,
    surface_closable_AddRef,
    surface_closable_Release,
    surface_closable_GetIids,
    surface_closable_GetRuntimeClassName,
    surface_closable_GetTrustLevel,
    surface_closable_Close,
};

struct composition_surface *composition_surface_create( struct compositor *compositor,
        struct IUnknown *dcomp_surface, struct IDXGISwapChain *swap_chain )
{
    struct composition_surface *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionSurface_iface.lpVtbl = &surface_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &surface_object_vtbl;
    impl->IClosable_iface.lpVtbl = &surface_closable_vtbl;
    impl->ref = 1;
    impl->compositor = compositor;
    impl->dcomp_surface = dcomp_surface;
    impl->swap_chain = swap_chain;
    if (impl->dcomp_surface) IUnknown_AddRef( impl->dcomp_surface );
    if (impl->swap_chain) IDXGISwapChain_AddRef( impl->swap_chain );
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}

/*
 * Batches.
 */

static inline struct scoped_batch *impl_from_ICompositionScopedBatch( struct ICompositionScopedBatch *iface )
{
    return CONTAINING_RECORD( iface, struct scoped_batch, ICompositionScopedBatch_iface );
}

static HRESULT WINAPI scoped_batch_QueryInterface( struct ICompositionScopedBatch *iface, REFIID iid, void **out )
{
    struct scoped_batch *impl = impl_from_ICompositionScopedBatch( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown )
        || IsEqualGUID( iid, &IID_IInspectable )
        || IsEqualGUID( iid, &IID_IAgileObject )
        || IsEqualGUID( iid, &IID_ICompositionScopedBatch ))
    {
        *out = &impl->ICompositionScopedBatch_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ICompositionObject ))
    {
        *out = &impl->ICompositionObject_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IClosable ))
    {
        *out = &impl->IClosable_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    if (is_reference_tracker_target( iid ))
        TRACE( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    else
        FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI scoped_batch_AddRef( struct ICompositionScopedBatch *iface )
{
    struct scoped_batch *impl = impl_from_ICompositionScopedBatch( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI scoped_batch_Release( struct ICompositionScopedBatch *iface )
{
    struct scoped_batch *impl = impl_from_ICompositionScopedBatch( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        comp_release_refs( impl->compositor, impl->properties );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI scoped_batch_GetIids( struct ICompositionScopedBatch *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI scoped_batch_GetRuntimeClassName( struct ICompositionScopedBatch *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_UI_Composition_CompositionScopedBatch,
            ARRAYSIZE( RuntimeClass_Windows_UI_Composition_CompositionScopedBatch ) - 1, class_name );
}

static HRESULT WINAPI scoped_batch_GetTrustLevel( struct ICompositionScopedBatch *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI scoped_batch_get_IsActive( struct ICompositionScopedBatch *iface, boolean *value )
{
    struct scoped_batch *impl = impl_from_ICompositionScopedBatch( iface );
    if (!value) return E_POINTER;
    *value = impl->active;
    return S_OK;
}

static HRESULT WINAPI scoped_batch_get_IsEnded( struct ICompositionScopedBatch *iface, boolean *value )
{
    struct scoped_batch *impl = impl_from_ICompositionScopedBatch( iface );
    if (!value) return E_POINTER;
    *value = impl->ended;
    return S_OK;
}

static const GUID IID_ICompositionBatchCompletedEventArgs_local =
    { 0x0d00dad0, 0x9464, 0x450a, { 0xa5, 0x62, 0x2e, 0x26, 0x98, 0xb0, 0xa8, 0x12 } };

static HRESULT WINAPI batch_completed_args_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_ICompositionObject ) ||
        IsEqualGUID( iid, &IID_ICompositionBatchCompletedEventArgs_local ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI batch_completed_args_AddRef( void *iface ) { return 2; }
static ULONG WINAPI batch_completed_args_Release( void *iface ) { return 1; }
static HRESULT WINAPI batch_completed_args_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI batch_completed_args_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.UI.Composition.CompositionBatchCompletedEventArgs";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI batch_completed_args_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static const void *const batch_completed_args_vtbl[] =
{
    batch_completed_args_QI, batch_completed_args_AddRef, batch_completed_args_Release,
    batch_completed_args_GetIids, batch_completed_args_GetRuntimeClassName, batch_completed_args_GetTrustLevel,
};
static struct { const void *const *vtbl; } batch_completed_args_obj = { batch_completed_args_vtbl };

static void scoped_batch_fire_completed( struct scoped_batch *impl )
{
    __FITypedEventHandler_2_IInspectable_Windows__CUI__CComposition__CCompositionBatchCompletedEventArgs *h;
    if (!impl || !impl->completed_handler) return;
    h = impl->completed_handler;
    impl->completed_handler = NULL;
    h->lpVtbl->Invoke( h, (IInspectable *)&impl->ICompositionScopedBatch_iface,
                       (struct ICompositionBatchCompletedEventArgs *)&batch_completed_args_obj );
    h->lpVtbl->Release( h );
}

static HRESULT WINAPI scoped_batch_End( struct ICompositionScopedBatch *iface )
{
    struct scoped_batch *impl = impl_from_ICompositionScopedBatch( iface );

    TRACE( "iface %p.\n", iface );
    impl->active = FALSE;
    impl->ended = TRUE;
    scoped_batch_fire_completed( impl );
    return S_OK;
}

static HRESULT WINAPI scoped_batch_Resume( struct ICompositionScopedBatch *iface )
{
    struct scoped_batch *impl = impl_from_ICompositionScopedBatch( iface );

    TRACE( "iface %p.\n", iface );
    impl->active = TRUE;
    return S_OK;
}

static HRESULT WINAPI scoped_batch_Suspend( struct ICompositionScopedBatch *iface )
{
    struct scoped_batch *impl = impl_from_ICompositionScopedBatch( iface );

    TRACE( "iface %p.\n", iface );
    impl->active = FALSE;
    return S_OK;
}

static HRESULT WINAPI scoped_batch_add_Completed( struct ICompositionScopedBatch *iface,
        __FITypedEventHandler_2_IInspectable_Windows__CUI__CComposition__CCompositionBatchCompletedEventArgs *handler,
        EventRegistrationToken *token )
{
    struct scoped_batch *impl = impl_from_ICompositionScopedBatch( iface );
    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );
    if (token) token->value = 1;
    if (!handler) return S_OK;
    if (impl->completed_handler)
        IUnknown_Release( (IUnknown *)impl->completed_handler );
    impl->completed_handler = handler;
    IUnknown_AddRef( (IUnknown *)handler );
    if (impl->ended)
        scoped_batch_fire_completed( impl );
    return S_OK;
}

static HRESULT WINAPI scoped_batch_remove_Completed( struct ICompositionScopedBatch *iface,
        EventRegistrationToken token )
{
    struct scoped_batch *impl = impl_from_ICompositionScopedBatch( iface );
    TRACE( "iface %p, token %s.\n", iface, wine_dbgstr_longlong( token.value ) );
    if (impl->completed_handler)
    {
        IUnknown_Release( (IUnknown *)impl->completed_handler );
        impl->completed_handler = NULL;
    }
    return S_OK;
}

static const struct ICompositionScopedBatchVtbl scoped_batch_vtbl =
{
    scoped_batch_QueryInterface,
    scoped_batch_AddRef,
    scoped_batch_Release,
    scoped_batch_GetIids,
    scoped_batch_GetRuntimeClassName,
    scoped_batch_GetTrustLevel,
    scoped_batch_get_IsActive,
    scoped_batch_get_IsEnded,
    scoped_batch_End,
    scoped_batch_Resume,
    scoped_batch_Suspend,
    scoped_batch_add_Completed,
    scoped_batch_remove_Completed,
};

DEFINE_INHERITED_PROLOGUE( scoped_batch_object, ICompositionObject, struct scoped_batch,
        ICompositionScopedBatch_iface )
COMP_OBJECT_IMPL( scoped_batch_object, struct scoped_batch )

static const struct ICompositionObjectVtbl scoped_batch_object_vtbl =
{
    scoped_batch_object_QueryInterface,
    scoped_batch_object_AddRef,
    scoped_batch_object_Release,
    scoped_batch_object_GetIids,
    scoped_batch_object_GetRuntimeClassName,
    scoped_batch_object_GetTrustLevel,
    scoped_batch_object_get_Compositor,
    scoped_batch_object_get_Dispatcher,
    scoped_batch_object_get_Properties,
    scoped_batch_object_StartAnimation,
    scoped_batch_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( scoped_batch_closable, IClosable, struct scoped_batch,
        ICompositionScopedBatch_iface )
COMP_CLOSABLE_IMPL( scoped_batch_closable, struct scoped_batch )

static const struct IClosableVtbl scoped_batch_closable_vtbl =
{
    scoped_batch_closable_QueryInterface,
    scoped_batch_closable_AddRef,
    scoped_batch_closable_Release,
    scoped_batch_closable_GetIids,
    scoped_batch_closable_GetRuntimeClassName,
    scoped_batch_closable_GetTrustLevel,
    scoped_batch_closable_Close,
};

struct scoped_batch *scoped_batch_create( struct compositor *compositor )
{
    struct scoped_batch *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionScopedBatch_iface.lpVtbl = &scoped_batch_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &scoped_batch_object_vtbl;
    impl->IClosable_iface.lpVtbl = &scoped_batch_closable_vtbl;
    impl->ref = 1;
    impl->compositor = compositor;
    impl->active = TRUE;
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}

static inline struct commit_batch *impl_from_ICompositionCommitBatch( struct ICompositionCommitBatch *iface )
{
    return CONTAINING_RECORD( iface, struct commit_batch, ICompositionCommitBatch_iface );
}

static HRESULT WINAPI commit_batch_QueryInterface( struct ICompositionCommitBatch *iface, REFIID iid, void **out )
{
    struct commit_batch *impl = impl_from_ICompositionCommitBatch( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown )
        || IsEqualGUID( iid, &IID_IInspectable )
        || IsEqualGUID( iid, &IID_IAgileObject )
        || IsEqualGUID( iid, &IID_ICompositionCommitBatch ))
    {
        *out = &impl->ICompositionCommitBatch_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ICompositionObject ))
    {
        *out = &impl->ICompositionObject_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IClosable ))
    {
        *out = &impl->IClosable_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    if (is_reference_tracker_target( iid ))
        TRACE( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    else
        FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI commit_batch_AddRef( struct ICompositionCommitBatch *iface )
{
    struct commit_batch *impl = impl_from_ICompositionCommitBatch( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI commit_batch_Release( struct ICompositionCommitBatch *iface )
{
    struct commit_batch *impl = impl_from_ICompositionCommitBatch( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        comp_release_refs( impl->compositor, impl->properties );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI commit_batch_GetIids( struct ICompositionCommitBatch *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI commit_batch_GetRuntimeClassName( struct ICompositionCommitBatch *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_UI_Composition_CompositionCommitBatch,
            ARRAYSIZE( RuntimeClass_Windows_UI_Composition_CompositionCommitBatch ) - 1, class_name );
}

static HRESULT WINAPI commit_batch_GetTrustLevel( struct ICompositionCommitBatch *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI commit_batch_get_IsActive( struct ICompositionCommitBatch *iface, boolean *value )
{
    struct commit_batch *impl = impl_from_ICompositionCommitBatch( iface );
    if (!value) return E_POINTER;
    *value = impl->active;
    return S_OK;
}

static HRESULT WINAPI commit_batch_get_IsEnded( struct ICompositionCommitBatch *iface, boolean *value )
{
    struct commit_batch *impl = impl_from_ICompositionCommitBatch( iface );
    if (!value) return E_POINTER;
    *value = impl->ended;
    return S_OK;
}

static HRESULT WINAPI commit_batch_add_Completed( struct ICompositionCommitBatch *iface,
        __FITypedEventHandler_2_IInspectable_Windows__CUI__CComposition__CCompositionBatchCompletedEventArgs *handler,
        EventRegistrationToken *token )
{
    FIXME( "iface %p, handler %p, token %p stub!\n", iface, handler, token );
    if (token) token->value = 1;
    return S_OK;
}

static HRESULT WINAPI commit_batch_remove_Completed( struct ICompositionCommitBatch *iface,
        EventRegistrationToken token )
{
    TRACE( "iface %p, token %s stub!\n", iface, wine_dbgstr_longlong( token.value ) );
    return S_OK;
}

static const struct ICompositionCommitBatchVtbl commit_batch_vtbl =
{
    commit_batch_QueryInterface,
    commit_batch_AddRef,
    commit_batch_Release,
    commit_batch_GetIids,
    commit_batch_GetRuntimeClassName,
    commit_batch_GetTrustLevel,
    commit_batch_get_IsActive,
    commit_batch_get_IsEnded,
    commit_batch_add_Completed,
    commit_batch_remove_Completed,
};

DEFINE_INHERITED_PROLOGUE( commit_batch_object, ICompositionObject, struct commit_batch,
        ICompositionCommitBatch_iface )
COMP_OBJECT_IMPL( commit_batch_object, struct commit_batch )

static const struct ICompositionObjectVtbl commit_batch_object_vtbl =
{
    commit_batch_object_QueryInterface,
    commit_batch_object_AddRef,
    commit_batch_object_Release,
    commit_batch_object_GetIids,
    commit_batch_object_GetRuntimeClassName,
    commit_batch_object_GetTrustLevel,
    commit_batch_object_get_Compositor,
    commit_batch_object_get_Dispatcher,
    commit_batch_object_get_Properties,
    commit_batch_object_StartAnimation,
    commit_batch_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( commit_batch_closable, IClosable, struct commit_batch,
        ICompositionCommitBatch_iface )
COMP_CLOSABLE_IMPL( commit_batch_closable, struct commit_batch )

static const struct IClosableVtbl commit_batch_closable_vtbl =
{
    commit_batch_closable_QueryInterface,
    commit_batch_closable_AddRef,
    commit_batch_closable_Release,
    commit_batch_closable_GetIids,
    commit_batch_closable_GetRuntimeClassName,
    commit_batch_closable_GetTrustLevel,
    commit_batch_closable_Close,
};

struct commit_batch *commit_batch_create( struct compositor *compositor )
{
    struct commit_batch *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionCommitBatch_iface.lpVtbl = &commit_batch_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &commit_batch_object_vtbl;
    impl->IClosable_iface.lpVtbl = &commit_batch_closable_vtbl;
    impl->ref = 1;
    impl->compositor = compositor;
    impl->active = TRUE;
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}
