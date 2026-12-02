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
 * InsetClip.
 */

static const GUID IID_ICompositionGeometricClip_local =
    { 0xc840b581, 0x81c9, 0x4444, { 0xa2, 0xc1, 0xcc, 0xae, 0xce, 0x3a, 0x50, 0xe5 } };

static inline BOOL is_composition_clip_subclass_iid( REFIID iid )
{
    return IsEqualGUID( iid, &IID_IInsetClip )
        || IsEqualGUID( iid, &IID_ICompositionGeometricClip_local );
}

static inline struct inset_clip *impl_from_ICompositionClip( struct ICompositionClip *iface )
{
    return CONTAINING_RECORD( iface, struct inset_clip, ICompositionClip_iface );
}

static HRESULT WINAPI inset_clip_QueryInterface( struct ICompositionClip *iface, REFIID iid, void **out )
{
    struct inset_clip *impl = impl_from_ICompositionClip( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;

    if (IsEqualGUID( iid, &IID_IUnknown )
        || IsEqualGUID( iid, &IID_IInspectable )
        || IsEqualGUID( iid, &IID_IAgileObject )
        || IsEqualGUID( iid, &IID_ICompositionClip ))
    {
        *out = &impl->ICompositionClip_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IInsetClip ))
    {
        *out = &impl->IInsetClip_iface;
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

    if (is_reference_tracker_target( iid ) || is_composition_clip_subclass_iid( iid ))
        TRACE( "%s not supported on InsetClip, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    else
        FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI inset_clip_AddRef( struct ICompositionClip *iface )
{
    struct inset_clip *impl = impl_from_ICompositionClip( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI inset_clip_Release( struct ICompositionClip *iface )
{
    struct inset_clip *impl = impl_from_ICompositionClip( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        comp_release_refs( impl->compositor, impl->properties );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI inset_clip_GetIids( struct ICompositionClip *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI inset_clip_GetRuntimeClassName( struct ICompositionClip *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_UI_Composition_InsetClip,
            ARRAYSIZE( RuntimeClass_Windows_UI_Composition_InsetClip ) - 1, class_name );
}

static HRESULT WINAPI inset_clip_GetTrustLevel( struct ICompositionClip *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static const struct ICompositionClipVtbl inset_clip_vtbl =
{
    inset_clip_QueryInterface,
    inset_clip_AddRef,
    inset_clip_Release,
    inset_clip_GetIids,
    inset_clip_GetRuntimeClassName,
    inset_clip_GetTrustLevel,
};

DEFINE_INHERITED_PROLOGUE( inset_iface, IInsetClip, struct inset_clip, ICompositionClip_iface )

static HRESULT WINAPI inset_iface_get_BottomInset( struct IInsetClip *iface, FLOAT *value )
{
    struct inset_clip *impl = impl_from_inset_iface( iface );
    if (!value) return E_POINTER;
    *value = impl->bottom;
    return S_OK;
}

static HRESULT WINAPI inset_iface_put_BottomInset( struct IInsetClip *iface, FLOAT value )
{
    struct inset_clip *impl = impl_from_inset_iface( iface );
    impl->bottom = value;
    return S_OK;
}

static HRESULT WINAPI inset_iface_get_LeftInset( struct IInsetClip *iface, FLOAT *value )
{
    struct inset_clip *impl = impl_from_inset_iface( iface );
    if (!value) return E_POINTER;
    *value = impl->left;
    return S_OK;
}

static HRESULT WINAPI inset_iface_put_LeftInset( struct IInsetClip *iface, FLOAT value )
{
    struct inset_clip *impl = impl_from_inset_iface( iface );
    impl->left = value;
    return S_OK;
}

static HRESULT WINAPI inset_iface_get_RightInset( struct IInsetClip *iface, FLOAT *value )
{
    struct inset_clip *impl = impl_from_inset_iface( iface );
    if (!value) return E_POINTER;
    *value = impl->right;
    return S_OK;
}

static HRESULT WINAPI inset_iface_put_RightInset( struct IInsetClip *iface, FLOAT value )
{
    struct inset_clip *impl = impl_from_inset_iface( iface );
    impl->right = value;
    return S_OK;
}

static HRESULT WINAPI inset_iface_get_TopInset( struct IInsetClip *iface, FLOAT *value )
{
    struct inset_clip *impl = impl_from_inset_iface( iface );
    if (!value) return E_POINTER;
    *value = impl->top;
    return S_OK;
}

static HRESULT WINAPI inset_iface_put_TopInset( struct IInsetClip *iface, FLOAT value )
{
    struct inset_clip *impl = impl_from_inset_iface( iface );
    impl->top = value;
    return S_OK;
}

static const struct IInsetClipVtbl inset_iface_vtbl =
{
    inset_iface_QueryInterface,
    inset_iface_AddRef,
    inset_iface_Release,
    inset_iface_GetIids,
    inset_iface_GetRuntimeClassName,
    inset_iface_GetTrustLevel,
    inset_iface_get_BottomInset,
    inset_iface_put_BottomInset,
    inset_iface_get_LeftInset,
    inset_iface_put_LeftInset,
    inset_iface_get_RightInset,
    inset_iface_put_RightInset,
    inset_iface_get_TopInset,
    inset_iface_put_TopInset,
};

DEFINE_INHERITED_PROLOGUE( inset_object, ICompositionObject, struct inset_clip, ICompositionClip_iface )
COMP_OBJECT_IMPL( inset_object, struct inset_clip )

static const struct ICompositionObjectVtbl inset_object_vtbl =
{
    inset_object_QueryInterface,
    inset_object_AddRef,
    inset_object_Release,
    inset_object_GetIids,
    inset_object_GetRuntimeClassName,
    inset_object_GetTrustLevel,
    inset_object_get_Compositor,
    inset_object_get_Dispatcher,
    inset_object_get_Properties,
    inset_object_StartAnimation,
    inset_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( inset_closable, IClosable, struct inset_clip, ICompositionClip_iface )
COMP_CLOSABLE_IMPL( inset_closable, struct inset_clip )

static const struct IClosableVtbl inset_closable_vtbl =
{
    inset_closable_QueryInterface,
    inset_closable_AddRef,
    inset_closable_Release,
    inset_closable_GetIids,
    inset_closable_GetRuntimeClassName,
    inset_closable_GetTrustLevel,
    inset_closable_Close,
};

struct inset_clip *inset_clip_create( struct compositor *compositor, FLOAT left, FLOAT top, FLOAT right,
        FLOAT bottom )
{
    struct inset_clip *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionClip_iface.lpVtbl = &inset_clip_vtbl;
    impl->IInsetClip_iface.lpVtbl = &inset_iface_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &inset_object_vtbl;
    impl->IClosable_iface.lpVtbl = &inset_closable_vtbl;
    impl->ref = 1;
    impl->compositor = compositor;
    impl->left = left;
    impl->top = top;
    impl->right = right;
    impl->bottom = bottom;
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}

/*
 * CompositionGeometricClip.
 *
 * Compositor::CreateGeometricClip (ICompositor6, UniversalApiContract 7.0)
 * returns this object, and Compositor::CreateGeometricClipWithGeometry seeds
 * its Geometry. The app-visible default interface is
 * ICompositionGeometricClip {c840b581-81c9-4444-a2c1-ccaece3a50e5}, which is
 * not in include/windows.ui.composition.idl; like ICompositor5 it is answered
 * through a struct IInspectable plus a function-pointer vtable. Slots after
 * the IInspectable prologue are Geometry/get, Geometry/put, ViewBox/get,
 * ViewBox/put. The clip shape is not rendered (the DirectComposition bridge has
 * no geometry path), so Geometry and ViewBox round-trip the values the app
 * stores on them and stay empty otherwise.
 */

static inline struct geometric_clip *impl_from_geometric_clip( struct ICompositionClip *iface )
{
    return CONTAINING_RECORD( iface, struct geometric_clip, ICompositionClip_iface );
}

static HRESULT WINAPI geometric_clip_QueryInterface( struct ICompositionClip *iface, REFIID iid, void **out )
{
    struct geometric_clip *impl = impl_from_geometric_clip( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;

    if (IsEqualGUID( iid, &IID_IUnknown )
        || IsEqualGUID( iid, &IID_IInspectable )
        || IsEqualGUID( iid, &IID_IAgileObject )
        || IsEqualGUID( iid, &IID_ICompositionClip ))
    {
        *out = &impl->ICompositionClip_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ICompositionGeometricClip_local ))
    {
        *out = &impl->ICompositionGeometricClip_iface;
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

    if (is_reference_tracker_target( iid ) || is_composition_clip_subclass_iid( iid ))
        TRACE( "%s not supported on CompositionGeometricClip, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    else
        FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI geometric_clip_AddRef( struct ICompositionClip *iface )
{
    struct geometric_clip *impl = impl_from_geometric_clip( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI geometric_clip_Release( struct ICompositionClip *iface )
{
    struct geometric_clip *impl = impl_from_geometric_clip( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        if (impl->geometry) IInspectable_Release( (IInspectable *)impl->geometry );
        if (impl->view_box) IInspectable_Release( (IInspectable *)impl->view_box );
        comp_release_refs( impl->compositor, impl->properties );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI geometric_clip_GetIids( struct ICompositionClip *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI geometric_clip_GetRuntimeClassName( struct ICompositionClip *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.UI.Composition.CompositionGeometricClip",
            ARRAYSIZE( L"Windows.UI.Composition.CompositionGeometricClip" ) - 1, class_name );
}

static HRESULT WINAPI geometric_clip_GetTrustLevel( struct ICompositionClip *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static const struct ICompositionClipVtbl geometric_clip_vtbl =
{
    geometric_clip_QueryInterface,
    geometric_clip_AddRef,
    geometric_clip_Release,
    geometric_clip_GetIids,
    geometric_clip_GetRuntimeClassName,
    geometric_clip_GetTrustLevel,
};

static inline struct geometric_clip *impl_from_geometric_iface( void *iface )
{
    return CONTAINING_RECORD( iface, struct geometric_clip, ICompositionGeometricClip_iface );
}

static HRESULT WINAPI geometric_iface_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct geometric_clip *impl = impl_from_geometric_iface( iface );
    return geometric_clip_QueryInterface( &impl->ICompositionClip_iface, iid, out );
}
static ULONG WINAPI geometric_iface_AddRef( void *iface )
{
    struct geometric_clip *impl = impl_from_geometric_iface( iface );
    return geometric_clip_AddRef( &impl->ICompositionClip_iface );
}
static ULONG WINAPI geometric_iface_Release( void *iface )
{
    struct geometric_clip *impl = impl_from_geometric_iface( iface );
    return geometric_clip_Release( &impl->ICompositionClip_iface );
}
static HRESULT WINAPI geometric_iface_GetIids( void *iface, ULONG *c, IID **i )
{
    struct geometric_clip *impl = impl_from_geometric_iface( iface );
    return geometric_clip_GetIids( &impl->ICompositionClip_iface, c, i );
}
static HRESULT WINAPI geometric_iface_GetRuntimeClassName( void *iface, HSTRING *n )
{
    struct geometric_clip *impl = impl_from_geometric_iface( iface );
    return geometric_clip_GetRuntimeClassName( &impl->ICompositionClip_iface, n );
}
static HRESULT WINAPI geometric_iface_GetTrustLevel( void *iface, TrustLevel *l )
{
    struct geometric_clip *impl = impl_from_geometric_iface( iface );
    return geometric_clip_GetTrustLevel( &impl->ICompositionClip_iface, l );
}

static HRESULT WINAPI geometric_iface_get_Geometry( void *iface, void **value )
{
    struct geometric_clip *impl = impl_from_geometric_iface( iface );

    TRACE( "iface %p, value %p.\n", iface, value );

    if (!value) return E_POINTER;
    *value = impl->geometry;
    if (*value) IInspectable_AddRef( (IInspectable *)*value );
    return S_OK;
}

static HRESULT WINAPI geometric_iface_put_Geometry( void *iface, void *value )
{
    struct geometric_clip *impl = impl_from_geometric_iface( iface );

    TRACE( "iface %p, value %p.\n", iface, value );

    if (value) IInspectable_AddRef( (IInspectable *)value );
    if (impl->geometry) IInspectable_Release( (IInspectable *)impl->geometry );
    impl->geometry = value;
    return S_OK;
}

static HRESULT WINAPI geometric_iface_get_ViewBox( void *iface, void **value )
{
    struct geometric_clip *impl = impl_from_geometric_iface( iface );

    TRACE( "iface %p, value %p.\n", iface, value );

    if (!value) return E_POINTER;
    *value = impl->view_box;
    if (*value) IInspectable_AddRef( (IInspectable *)*value );
    return S_OK;
}

static HRESULT WINAPI geometric_iface_put_ViewBox( void *iface, void *value )
{
    struct geometric_clip *impl = impl_from_geometric_iface( iface );

    TRACE( "iface %p, value %p.\n", iface, value );

    if (value) IInspectable_AddRef( (IInspectable *)value );
    if (impl->view_box) IInspectable_Release( (IInspectable *)impl->view_box );
    impl->view_box = value;
    return S_OK;
}

/* IInspectable prologue + Geometry get/put + ViewBox get/put. */
static const void *geometric_iface_vtbl[] =
{
    geometric_iface_QueryInterface,
    geometric_iface_AddRef,
    geometric_iface_Release,
    geometric_iface_GetIids,
    geometric_iface_GetRuntimeClassName,
    geometric_iface_GetTrustLevel,
    geometric_iface_get_Geometry,
    geometric_iface_put_Geometry,
    geometric_iface_get_ViewBox,
    geometric_iface_put_ViewBox,
};

DEFINE_INHERITED_PROLOGUE( geometric_object, ICompositionObject, struct geometric_clip, ICompositionClip_iface )
COMP_OBJECT_IMPL( geometric_object, struct geometric_clip )

static const struct ICompositionObjectVtbl geometric_object_vtbl =
{
    geometric_object_QueryInterface,
    geometric_object_AddRef,
    geometric_object_Release,
    geometric_object_GetIids,
    geometric_object_GetRuntimeClassName,
    geometric_object_GetTrustLevel,
    geometric_object_get_Compositor,
    geometric_object_get_Dispatcher,
    geometric_object_get_Properties,
    geometric_object_StartAnimation,
    geometric_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( geometric_closable, IClosable, struct geometric_clip, ICompositionClip_iface )
COMP_CLOSABLE_IMPL( geometric_closable, struct geometric_clip )

static const struct IClosableVtbl geometric_closable_vtbl =
{
    geometric_closable_QueryInterface,
    geometric_closable_AddRef,
    geometric_closable_Release,
    geometric_closable_GetIids,
    geometric_closable_GetRuntimeClassName,
    geometric_closable_GetTrustLevel,
    geometric_closable_Close,
};

struct geometric_clip *geometric_clip_create( struct compositor *compositor, void *geometry )
{
    struct geometric_clip *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionClip_iface.lpVtbl = &geometric_clip_vtbl;
    impl->ICompositionGeometricClip_iface.lpVtbl = (const struct IInspectableVtbl *)geometric_iface_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &geometric_object_vtbl;
    impl->IClosable_iface.lpVtbl = &geometric_closable_vtbl;
    impl->ref = 1;
    impl->compositor = compositor;
    if (geometry)
    {
        IInspectable_AddRef( (IInspectable *)geometry );
        impl->geometry = geometry;
    }
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}

/*
 * ColorBrush.
 */

static const GUID IID_ICompositionMaskBrush_local =
    { 0x522cf09e, 0xbe6b, 0x4f41, { 0xbe, 0x49, 0xf9, 0x22, 0x6d, 0x47, 0x1b, 0x4a } };

static inline BOOL is_composition_brush_subclass_iid( REFIID iid )
{
    return IsEqualGUID( iid, &IID_ICompositionSurfaceBrush )
        || IsEqualGUID( iid, &IID_ICompositionColorBrush )
        || IsEqualGUID( iid, &IID_ICompositionEffectBrush )
        || IsEqualGUID( iid, &IID_ICompositionMaskBrush_local );
}

static const GUID IID_ICompositionBrush_WinUI =
    { 0x483924e7, 0x99a5, 0x5377, { 0x96, 0x8b, 0xde, 0xc6, 0xd4, 0x0b, 0xbc, 0xcd } };

static inline struct color_brush *impl_from_ICompositionBrush_color( struct ICompositionBrush *iface )
{
    return CONTAINING_RECORD( iface, struct color_brush, ICompositionBrush_iface );
}

static HRESULT WINAPI color_brush_QueryInterface( struct ICompositionBrush *iface, REFIID iid, void **out )
{
    struct color_brush *impl = impl_from_ICompositionBrush_color( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown )
        || IsEqualGUID( iid, &IID_IInspectable )
        || IsEqualGUID( iid, &IID_IAgileObject )
        || IsEqualGUID( iid, &IID_ICompositionBrush )
        || IsEqualGUID( iid, &IID_ICompositionBrush_WinUI ))
    {
        *out = &impl->ICompositionBrush_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ICompositionColorBrush ))
    {
        *out = &impl->ICompositionColorBrush_iface;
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

    if (is_reference_tracker_target( iid ) || is_composition_brush_subclass_iid( iid ))
        TRACE( "%s not supported on CompositionColorBrush, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    else
        FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI color_brush_AddRef( struct ICompositionBrush *iface )
{
    struct color_brush *impl = impl_from_ICompositionBrush_color( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI color_brush_Release( struct ICompositionBrush *iface )
{
    struct color_brush *impl = impl_from_ICompositionBrush_color( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        comp_release_refs( impl->compositor, impl->properties );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI color_brush_GetIids( struct ICompositionBrush *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI color_brush_GetRuntimeClassName( struct ICompositionBrush *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_UI_Composition_CompositionColorBrush,
            ARRAYSIZE( RuntimeClass_Windows_UI_Composition_CompositionColorBrush ) - 1, class_name );
}

static HRESULT WINAPI color_brush_GetTrustLevel( struct ICompositionBrush *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static const struct ICompositionBrushVtbl color_brush_vtbl =
{
    color_brush_QueryInterface,
    color_brush_AddRef,
    color_brush_Release,
    color_brush_GetIids,
    color_brush_GetRuntimeClassName,
    color_brush_GetTrustLevel,
};

DEFINE_INHERITED_PROLOGUE( cb_iface, ICompositionColorBrush, struct color_brush, ICompositionBrush_iface )

static HRESULT WINAPI cb_iface_get_Color( struct ICompositionColorBrush *iface, Color *value )
{
    struct color_brush *impl = impl_from_cb_iface( iface );
    if (!value) return E_POINTER;
    *value = impl->color;
    return S_OK;
}

static HRESULT WINAPI cb_iface_put_Color( struct ICompositionColorBrush *iface, Color value )
{
    struct color_brush *impl = impl_from_cb_iface( iface );
    impl->color = value;
    return S_OK;
}

static const struct ICompositionColorBrushVtbl cb_iface_vtbl =
{
    cb_iface_QueryInterface,
    cb_iface_AddRef,
    cb_iface_Release,
    cb_iface_GetIids,
    cb_iface_GetRuntimeClassName,
    cb_iface_GetTrustLevel,
    cb_iface_get_Color,
    cb_iface_put_Color,
};

DEFINE_INHERITED_PROLOGUE( cb_object, ICompositionObject, struct color_brush, ICompositionBrush_iface )
COMP_OBJECT_IMPL( cb_object, struct color_brush )

static const struct ICompositionObjectVtbl cb_object_vtbl =
{
    cb_object_QueryInterface,
    cb_object_AddRef,
    cb_object_Release,
    cb_object_GetIids,
    cb_object_GetRuntimeClassName,
    cb_object_GetTrustLevel,
    cb_object_get_Compositor,
    cb_object_get_Dispatcher,
    cb_object_get_Properties,
    cb_object_StartAnimation,
    cb_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( cb_closable, IClosable, struct color_brush, ICompositionBrush_iface )
COMP_CLOSABLE_IMPL( cb_closable, struct color_brush )

static const struct IClosableVtbl cb_closable_vtbl =
{
    cb_closable_QueryInterface,
    cb_closable_AddRef,
    cb_closable_Release,
    cb_closable_GetIids,
    cb_closable_GetRuntimeClassName,
    cb_closable_GetTrustLevel,
    cb_closable_Close,
};

struct color_brush *color_brush_create( struct compositor *compositor, Color color )
{
    struct color_brush *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionBrush_iface.lpVtbl = &color_brush_vtbl;
    impl->ICompositionColorBrush_iface.lpVtbl = &cb_iface_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &cb_object_vtbl;
    impl->IClosable_iface.lpVtbl = &cb_closable_vtbl;
    impl->ref = 1;
    impl->compositor = compositor;
    impl->color = color;
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}

/*
 * CompositionMaskBrush.
 */

static inline struct mask_brush *impl_from_ICompositionBrush_mask( struct ICompositionBrush *iface )
{
    return CONTAINING_RECORD( iface, struct mask_brush, ICompositionBrush_iface );
}

static HRESULT WINAPI mask_brush_QueryInterface( struct ICompositionBrush *iface, REFIID iid, void **out )
{
    struct mask_brush *impl = impl_from_ICompositionBrush_mask( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;

    if (IsEqualGUID( iid, &IID_IUnknown )
        || IsEqualGUID( iid, &IID_IInspectable )
        || IsEqualGUID( iid, &IID_IAgileObject )
        || IsEqualGUID( iid, &IID_ICompositionBrush )
        || IsEqualGUID( iid, &IID_ICompositionBrush_WinUI ))
    {
        *out = &impl->ICompositionBrush_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ICompositionMaskBrush_local ))
    {
        *out = &impl->ICompositionMaskBrush_iface;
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

    if (is_reference_tracker_target( iid ) || is_composition_brush_subclass_iid( iid ))
        TRACE( "%s not supported on CompositionMaskBrush, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    else
        FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI mask_brush_AddRef( struct ICompositionBrush *iface )
{
    struct mask_brush *impl = impl_from_ICompositionBrush_mask( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI mask_brush_Release( struct ICompositionBrush *iface )
{
    struct mask_brush *impl = impl_from_ICompositionBrush_mask( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        if (impl->mask) IInspectable_Release( (IInspectable *)impl->mask );
        if (impl->source) IInspectable_Release( (IInspectable *)impl->source );
        comp_release_refs( impl->compositor, impl->properties );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI mask_brush_GetIids( struct ICompositionBrush *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI mask_brush_GetRuntimeClassName( struct ICompositionBrush *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.UI.Composition.CompositionMaskBrush";
    return WindowsCreateString( name, ARRAYSIZE( name ) - 1, class_name );
}

static HRESULT WINAPI mask_brush_GetTrustLevel( struct ICompositionBrush *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static const struct ICompositionBrushVtbl mask_brush_vtbl =
{
    mask_brush_QueryInterface,
    mask_brush_AddRef,
    mask_brush_Release,
    mask_brush_GetIids,
    mask_brush_GetRuntimeClassName,
    mask_brush_GetTrustLevel,
};

static inline struct mask_brush *impl_from_mb_iface( void *iface )
{
    return CONTAINING_RECORD( iface, struct mask_brush, ICompositionMaskBrush_iface );
}

static HRESULT WINAPI mb_iface_QueryInterface( void *iface, REFIID iid, void **out )
{
    return mask_brush_QueryInterface( &impl_from_mb_iface( iface )->ICompositionBrush_iface, iid, out );
}

static ULONG WINAPI mb_iface_AddRef( void *iface )
{
    return mask_brush_AddRef( &impl_from_mb_iface( iface )->ICompositionBrush_iface );
}

static ULONG WINAPI mb_iface_Release( void *iface )
{
    return mask_brush_Release( &impl_from_mb_iface( iface )->ICompositionBrush_iface );
}

static HRESULT WINAPI mb_iface_GetIids( void *iface, ULONG *iid_count, IID **iids )
{
    return mask_brush_GetIids( &impl_from_mb_iface( iface )->ICompositionBrush_iface, iid_count, iids );
}

static HRESULT WINAPI mb_iface_GetRuntimeClassName( void *iface, HSTRING *class_name )
{
    return mask_brush_GetRuntimeClassName( &impl_from_mb_iface( iface )->ICompositionBrush_iface, class_name );
}

static HRESULT WINAPI mb_iface_GetTrustLevel( void *iface, TrustLevel *trust_level )
{
    return mask_brush_GetTrustLevel( &impl_from_mb_iface( iface )->ICompositionBrush_iface, trust_level );
}

static HRESULT WINAPI mb_iface_get_Mask( void *iface, struct ICompositionBrush **value )
{
    struct mask_brush *impl = impl_from_mb_iface( iface );

    TRACE( "iface %p, value %p.\n", iface, value );

    if (!value) return E_POINTER;
    *value = impl->mask;
    if (*value) IInspectable_AddRef( (IInspectable *)*value );
    return S_OK;
}

static HRESULT WINAPI mb_iface_put_Mask( void *iface, struct ICompositionBrush *value )
{
    struct mask_brush *impl = impl_from_mb_iface( iface );

    TRACE( "iface %p, value %p.\n", iface, value );

    if (value) IInspectable_AddRef( (IInspectable *)value );
    if (impl->mask) IInspectable_Release( (IInspectable *)impl->mask );
    impl->mask = value;
    return S_OK;
}

static HRESULT WINAPI mb_iface_get_Source( void *iface, struct ICompositionBrush **value )
{
    struct mask_brush *impl = impl_from_mb_iface( iface );

    TRACE( "iface %p, value %p.\n", iface, value );

    if (!value) return E_POINTER;
    *value = impl->source;
    if (*value) IInspectable_AddRef( (IInspectable *)*value );
    return S_OK;
}

static HRESULT WINAPI mb_iface_put_Source( void *iface, struct ICompositionBrush *value )
{
    struct mask_brush *impl = impl_from_mb_iface( iface );

    TRACE( "iface %p, value %p.\n", iface, value );

    if (value) IInspectable_AddRef( (IInspectable *)value );
    if (impl->source) IInspectable_Release( (IInspectable *)impl->source );
    impl->source = value;
    return S_OK;
}

static const void *mb_iface_vtbl[] =
{
    mb_iface_QueryInterface,
    mb_iface_AddRef,
    mb_iface_Release,
    mb_iface_GetIids,
    mb_iface_GetRuntimeClassName,
    mb_iface_GetTrustLevel,
    mb_iface_get_Mask,
    mb_iface_put_Mask,
    mb_iface_get_Source,
    mb_iface_put_Source,
};

DEFINE_INHERITED_PROLOGUE( mb_object, ICompositionObject, struct mask_brush, ICompositionBrush_iface )
COMP_OBJECT_IMPL( mb_object, struct mask_brush )

static const struct ICompositionObjectVtbl mb_object_vtbl =
{
    mb_object_QueryInterface,
    mb_object_AddRef,
    mb_object_Release,
    mb_object_GetIids,
    mb_object_GetRuntimeClassName,
    mb_object_GetTrustLevel,
    mb_object_get_Compositor,
    mb_object_get_Dispatcher,
    mb_object_get_Properties,
    mb_object_StartAnimation,
    mb_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( mb_closable, IClosable, struct mask_brush, ICompositionBrush_iface )
COMP_CLOSABLE_IMPL( mb_closable, struct mask_brush )

static const struct IClosableVtbl mb_closable_vtbl =
{
    mb_closable_QueryInterface,
    mb_closable_AddRef,
    mb_closable_Release,
    mb_closable_GetIids,
    mb_closable_GetRuntimeClassName,
    mb_closable_GetTrustLevel,
    mb_closable_Close,
};

struct mask_brush *mask_brush_create( struct compositor *compositor )
{
    struct mask_brush *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionBrush_iface.lpVtbl = &mask_brush_vtbl;
    impl->ICompositionMaskBrush_iface.lpVtbl = (const IInspectableVtbl *)mb_iface_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &mb_object_vtbl;
    impl->IClosable_iface.lpVtbl = &mb_closable_vtbl;
    impl->ref = 1;
    impl->compositor = compositor;
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}

/*
 * EffectFactory + EffectBrush.
 *
 * The WinAppSDK titlebar code compiles its caption-button glyph effect and
 * creates a CompositionEffectFactory from it, then takes an effect brush and
 * binds source parameters on it.  There is no GPU effect graph on the
 * DirectComposition compositor, so the factory reports a successful load and
 * hands out a functional brush object that records its source parameters; the
 * brush is accepted by visuals like any other composition brush (same
 * accept-and-discard policy as the animation objects in this file).
 */

static inline struct effect_brush *impl_from_ICompositionBrush_effect( struct ICompositionBrush *iface )
{
    return CONTAINING_RECORD( iface, struct effect_brush, ICompositionBrush_iface );
}

static HRESULT WINAPI effect_brush_QueryInterface( struct ICompositionBrush *iface, REFIID iid, void **out )
{
    struct effect_brush *impl = impl_from_ICompositionBrush_effect( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown )
        || IsEqualGUID( iid, &IID_IInspectable )
        || IsEqualGUID( iid, &IID_IAgileObject )
        || IsEqualGUID( iid, &IID_ICompositionBrush )
        || IsEqualGUID( iid, &IID_ICompositionBrush_WinUI ))
    {
        *out = &impl->ICompositionBrush_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ICompositionEffectBrush ))
    {
        *out = &impl->ICompositionEffectBrush_iface;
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

    if (is_reference_tracker_target( iid ) || is_composition_brush_subclass_iid( iid ))
        TRACE( "%s not supported on CompositionEffectBrush, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    else
        FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI effect_brush_AddRef( struct ICompositionBrush *iface )
{
    struct effect_brush *impl = impl_from_ICompositionBrush_effect( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI effect_brush_Release( struct ICompositionBrush *iface )
{
    struct effect_brush *impl = impl_from_ICompositionBrush_effect( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        unsigned int i;
        for (i = 0; i < impl->source_count; i++)
        {
            if (impl->sources[i].brush)
                IInspectable_Release( (IInspectable *)impl->sources[i].brush );
            free( impl->sources[i].name );
        }
        free( impl->sources );
        comp_release_refs( impl->compositor, impl->properties );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI effect_brush_GetIids( struct ICompositionBrush *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_brush_GetRuntimeClassName( struct ICompositionBrush *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_UI_Composition_CompositionEffectBrush,
            ARRAYSIZE( RuntimeClass_Windows_UI_Composition_CompositionEffectBrush ) - 1, class_name );
}

static HRESULT WINAPI effect_brush_GetTrustLevel( struct ICompositionBrush *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static const struct ICompositionBrushVtbl effect_brush_vtbl =
{
    effect_brush_QueryInterface,
    effect_brush_AddRef,
    effect_brush_Release,
    effect_brush_GetIids,
    effect_brush_GetRuntimeClassName,
    effect_brush_GetTrustLevel,
};

DEFINE_INHERITED_PROLOGUE( eb_iface, ICompositionEffectBrush, struct effect_brush, ICompositionBrush_iface )

static HRESULT WINAPI eb_iface_GetSourceParameter( struct ICompositionEffectBrush *iface,
        HSTRING name, struct ICompositionBrush **result )
{
    struct effect_brush *impl = impl_from_eb_iface( iface );
    const WCHAR *buffer = WindowsGetStringRawBuffer( name, NULL );
    unsigned int i;

    TRACE( "iface %p, name %s, result %p.\n", iface, debugstr_hstring( name ), result );

    if (!result) return E_POINTER;
    *result = NULL;
    if (!buffer) return E_INVALIDARG;

    for (i = 0; i < impl->source_count; i++)
    {
        if (!wcscmp( impl->sources[i].name, buffer ))
        {
            *result = impl->sources[i].brush;
            if (*result) IInspectable_AddRef( (IInspectable *)*result );
            return S_OK;
        }
    }
    return E_INVALIDARG;
}

static HRESULT WINAPI eb_iface_SetSourceParameter( struct ICompositionEffectBrush *iface,
        HSTRING name, struct ICompositionBrush *source )
{
    struct effect_brush *impl = impl_from_eb_iface( iface );
    const WCHAR *buffer = WindowsGetStringRawBuffer( name, NULL );
    struct effect_source *slot = NULL;
    unsigned int i;

    TRACE( "iface %p, name %s, source %p.\n", iface, debugstr_hstring( name ), source );

    if (!source) return E_POINTER;
    if (!buffer) return E_INVALIDARG;

    for (i = 0; i < impl->source_count; i++)
    {
        if (!wcscmp( impl->sources[i].name, buffer ))
        {
            slot = &impl->sources[i];
            break;
        }
    }

    if (!slot)
    {
        if (impl->source_count == impl->source_capacity)
        {
            unsigned int capacity = impl->source_capacity ? impl->source_capacity * 2 : 8;
            struct effect_source *sources = realloc( impl->sources, capacity * sizeof(*sources) );
            if (!sources) return E_OUTOFMEMORY;
            impl->sources = sources;
            impl->source_capacity = capacity;
        }
        slot = &impl->sources[impl->source_count++];
        slot->name = wcsdup( buffer );
        if (!slot->name)
        {
            impl->source_count--;
            return E_OUTOFMEMORY;
        }
        slot->brush = NULL;
    }

    if (slot->brush) IInspectable_Release( (IInspectable *)slot->brush );
    slot->brush = source;
    IInspectable_AddRef( (IInspectable *)source );
    return S_OK;
}

static const struct ICompositionEffectBrushVtbl eb_iface_vtbl =
{
    eb_iface_QueryInterface,
    eb_iface_AddRef,
    eb_iface_Release,
    eb_iface_GetIids,
    eb_iface_GetRuntimeClassName,
    eb_iface_GetTrustLevel,
    eb_iface_GetSourceParameter,
    eb_iface_SetSourceParameter,
};

DEFINE_INHERITED_PROLOGUE( eb_object, ICompositionObject, struct effect_brush, ICompositionBrush_iface )
COMP_OBJECT_IMPL( eb_object, struct effect_brush )

static const struct ICompositionObjectVtbl eb_object_vtbl =
{
    eb_object_QueryInterface,
    eb_object_AddRef,
    eb_object_Release,
    eb_object_GetIids,
    eb_object_GetRuntimeClassName,
    eb_object_GetTrustLevel,
    eb_object_get_Compositor,
    eb_object_get_Dispatcher,
    eb_object_get_Properties,
    eb_object_StartAnimation,
    eb_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( eb_closable, IClosable, struct effect_brush, ICompositionBrush_iface )
COMP_CLOSABLE_IMPL( eb_closable, struct effect_brush )

static const struct IClosableVtbl eb_closable_vtbl =
{
    eb_closable_QueryInterface,
    eb_closable_AddRef,
    eb_closable_Release,
    eb_closable_GetIids,
    eb_closable_GetRuntimeClassName,
    eb_closable_GetTrustLevel,
    eb_closable_Close,
};

static struct effect_brush *effect_brush_create( struct compositor *compositor )
{
    struct effect_brush *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionBrush_iface.lpVtbl = &effect_brush_vtbl;
    impl->ICompositionEffectBrush_iface.lpVtbl = &eb_iface_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &eb_object_vtbl;
    impl->IClosable_iface.lpVtbl = &eb_closable_vtbl;
    impl->ref = 1;
    impl->compositor = compositor;
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}

static inline struct effect_factory *impl_from_ICompositionEffectFactory( struct ICompositionEffectFactory *iface )
{
    return CONTAINING_RECORD( iface, struct effect_factory, ICompositionEffectFactory_iface );
}

static HRESULT WINAPI effect_factory_QueryInterface( struct ICompositionEffectFactory *iface, REFIID iid, void **out )
{
    struct effect_factory *impl = impl_from_ICompositionEffectFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown )
        || IsEqualGUID( iid, &IID_IInspectable )
        || IsEqualGUID( iid, &IID_IAgileObject )
        || IsEqualGUID( iid, &IID_ICompositionEffectFactory ))
    {
        *out = &impl->ICompositionEffectFactory_iface;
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

static ULONG WINAPI effect_factory_AddRef( struct ICompositionEffectFactory *iface )
{
    struct effect_factory *impl = impl_from_ICompositionEffectFactory( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI effect_factory_Release( struct ICompositionEffectFactory *iface )
{
    struct effect_factory *impl = impl_from_ICompositionEffectFactory( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        if (impl->effect) IInspectable_Release( impl->effect );
        if (impl->string_parameters)
            IInspectable_Release( (IInspectable *)impl->string_parameters );
        comp_release_refs( impl->compositor, impl->properties );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI effect_factory_GetIids( struct ICompositionEffectFactory *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI effect_factory_GetRuntimeClassName( struct ICompositionEffectFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_UI_Composition_CompositionEffectFactory,
            ARRAYSIZE( RuntimeClass_Windows_UI_Composition_CompositionEffectFactory ) - 1, class_name );
}

static HRESULT WINAPI effect_factory_GetTrustLevel( struct ICompositionEffectFactory *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI ef_iface_CreateBrush( struct ICompositionEffectFactory *iface,
        struct ICompositionEffectBrush **result )
{
    struct effect_factory *impl = impl_from_ICompositionEffectFactory( iface );
    struct effect_brush *brush;

    TRACE( "iface %p, result %p.\n", iface, result );

    if (!result) return E_POINTER;
    if (!(brush = effect_brush_create( impl->compositor ))) return E_OUTOFMEMORY;
    *result = &brush->ICompositionEffectBrush_iface;
    return S_OK;
}

static HRESULT WINAPI ef_iface_get_ExtendedError( struct ICompositionEffectFactory *iface, HRESULT *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = S_OK;
    return S_OK;
}

static HRESULT WINAPI ef_iface_get_LoadStatus( struct ICompositionEffectFactory *iface,
        enum CompositionEffectFactoryLoadStatus *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = CompositionEffectFactoryLoadStatus_Success;
    return S_OK;
}

static const struct ICompositionEffectFactoryVtbl ef_iface_vtbl =
{
    effect_factory_QueryInterface,
    effect_factory_AddRef,
    effect_factory_Release,
    effect_factory_GetIids,
    effect_factory_GetRuntimeClassName,
    effect_factory_GetTrustLevel,
    ef_iface_CreateBrush,
    ef_iface_get_ExtendedError,
    ef_iface_get_LoadStatus,
};

DEFINE_INHERITED_PROLOGUE( ef_object, ICompositionObject, struct effect_factory, ICompositionEffectFactory_iface )
COMP_OBJECT_IMPL( ef_object, struct effect_factory )

static const struct ICompositionObjectVtbl ef_object_vtbl =
{
    ef_object_QueryInterface,
    ef_object_AddRef,
    ef_object_Release,
    ef_object_GetIids,
    ef_object_GetRuntimeClassName,
    ef_object_GetTrustLevel,
    ef_object_get_Compositor,
    ef_object_get_Dispatcher,
    ef_object_get_Properties,
    ef_object_StartAnimation,
    ef_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( ef_closable, IClosable, struct effect_factory, ICompositionEffectFactory_iface )
COMP_CLOSABLE_IMPL( ef_closable, struct effect_factory )

static const struct IClosableVtbl ef_closable_vtbl =
{
    ef_closable_QueryInterface,
    ef_closable_AddRef,
    ef_closable_Release,
    ef_closable_GetIids,
    ef_closable_GetRuntimeClassName,
    ef_closable_GetTrustLevel,
    ef_closable_Close,
};

struct effect_factory *effect_factory_create( struct compositor *compositor,
        IInspectable *effect, struct __FIIterable_1_HSTRING *string_parameters )
{
    struct effect_factory *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionEffectFactory_iface.lpVtbl = &ef_iface_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &ef_object_vtbl;
    impl->IClosable_iface.lpVtbl = &ef_closable_vtbl;
    impl->ref = 1;
    impl->compositor = compositor;
    impl->effect = effect;
    impl->string_parameters = string_parameters;
    if (effect) IInspectable_AddRef( effect );
    if (string_parameters) IInspectable_AddRef( (IInspectable *)string_parameters );
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}

/*
 * SurfaceBrush.
 */

static inline struct surface_brush *impl_from_sb_root( struct ICompositionBrush *iface )
{
    return CONTAINING_RECORD( iface, struct surface_brush, ICompositionBrush_iface );
}

static HRESULT WINAPI surface_brush_QueryInterface( struct ICompositionBrush *iface, REFIID iid, void **out )
{
    struct surface_brush *impl = impl_from_sb_root( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown )
        || IsEqualGUID( iid, &IID_IInspectable )
        || IsEqualGUID( iid, &IID_IAgileObject )
        || IsEqualGUID( iid, &IID_ICompositionBrush )
        || IsEqualGUID( iid, &IID_ICompositionBrush_WinUI ))
    {
        *out = &impl->ICompositionBrush_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ICompositionSurfaceBrush ))
    {
        *out = &impl->ICompositionSurfaceBrush_iface;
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

    if (is_reference_tracker_target( iid ) || is_composition_brush_subclass_iid( iid ))
        TRACE( "%s not supported on CompositionSurfaceBrush, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    else
        FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI surface_brush_AddRef( struct ICompositionBrush *iface )
{
    struct surface_brush *impl = impl_from_sb_root( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI surface_brush_Release( struct ICompositionBrush *iface )
{
    struct surface_brush *impl = impl_from_sb_root( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        if (impl->surface) IInspectable_Release( (IInspectable *)impl->surface );
        comp_release_refs( impl->compositor, impl->properties );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI surface_brush_GetIids( struct ICompositionBrush *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI surface_brush_GetRuntimeClassName( struct ICompositionBrush *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_UI_Composition_CompositionSurfaceBrush,
            ARRAYSIZE( RuntimeClass_Windows_UI_Composition_CompositionSurfaceBrush ) - 1, class_name );
}

static HRESULT WINAPI surface_brush_GetTrustLevel( struct ICompositionBrush *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static const struct ICompositionBrushVtbl surface_brush_vtbl =
{
    surface_brush_QueryInterface,
    surface_brush_AddRef,
    surface_brush_Release,
    surface_brush_GetIids,
    surface_brush_GetRuntimeClassName,
    surface_brush_GetTrustLevel,
};

DEFINE_INHERITED_PROLOGUE( sb_iface, ICompositionSurfaceBrush, struct surface_brush, ICompositionBrush_iface )

static HRESULT WINAPI sb_iface_get_BitmapInterpolationMode( struct ICompositionSurfaceBrush *iface,
        enum CompositionBitmapInterpolationMode *value )
{
    struct surface_brush *impl = impl_from_sb_iface( iface );
    if (!value) return E_POINTER;
    *value = impl->interpolation;
    return S_OK;
}

static HRESULT WINAPI sb_iface_put_BitmapInterpolationMode( struct ICompositionSurfaceBrush *iface,
        enum CompositionBitmapInterpolationMode value )
{
    struct surface_brush *impl = impl_from_sb_iface( iface );
    impl->interpolation = value;
    return S_OK;
}

static HRESULT WINAPI sb_iface_get_HorizontalAlignmentRatio( struct ICompositionSurfaceBrush *iface, FLOAT *value )
{
    struct surface_brush *impl = impl_from_sb_iface( iface );
    if (!value) return E_POINTER;
    *value = impl->horizontal_alignment_ratio;
    return S_OK;
}

static HRESULT WINAPI sb_iface_put_HorizontalAlignmentRatio( struct ICompositionSurfaceBrush *iface, FLOAT value )
{
    struct surface_brush *impl = impl_from_sb_iface( iface );
    impl->horizontal_alignment_ratio = value;
    return S_OK;
}

static HRESULT WINAPI sb_iface_get_Stretch( struct ICompositionSurfaceBrush *iface, enum CompositionStretch *value )
{
    struct surface_brush *impl = impl_from_sb_iface( iface );
    if (!value) return E_POINTER;
    *value = impl->stretch;
    return S_OK;
}

static HRESULT WINAPI sb_iface_put_Stretch( struct ICompositionSurfaceBrush *iface, enum CompositionStretch value )
{
    struct surface_brush *impl = impl_from_sb_iface( iface );
    impl->stretch = value;
    return S_OK;
}

static HRESULT WINAPI sb_iface_get_Surface( struct ICompositionSurfaceBrush *iface,
        struct ICompositionSurface **value )
{
    struct surface_brush *impl = impl_from_sb_iface( iface );

    TRACE( "iface %p, value %p.\n", iface, value );

    if (!value) return E_POINTER;
    *value = NULL;
    if (!impl->surface) return S_OK;
    *value = impl->surface;
    IInspectable_AddRef( (IInspectable *)*value );
    return S_OK;
}

static HRESULT WINAPI sb_iface_put_Surface( struct ICompositionSurfaceBrush *iface,
        struct ICompositionSurface *value )
{
    struct surface_brush *impl = impl_from_sb_iface( iface );
    struct ICompositionSurface *s = NULL;

    TRACE( "iface %p, value %p.\n", iface, value );

    if (value)
    {
        if (FAILED( IInspectable_QueryInterface( (IInspectable *)value, &IID_IUnknown, (void **)&s ) ))
            return E_NOINTERFACE;
    }
    if (impl->surface) IInspectable_Release( (IInspectable *)impl->surface );
    impl->surface = value ? (struct ICompositionSurface *)s : NULL;
    return S_OK;
}

static HRESULT WINAPI sb_iface_get_VerticalAlignmentRatio( struct ICompositionSurfaceBrush *iface, FLOAT *value )
{
    struct surface_brush *impl = impl_from_sb_iface( iface );
    if (!value) return E_POINTER;
    *value = impl->vertical_alignment_ratio;
    return S_OK;
}

static HRESULT WINAPI sb_iface_put_VerticalAlignmentRatio( struct ICompositionSurfaceBrush *iface, FLOAT value )
{
    struct surface_brush *impl = impl_from_sb_iface( iface );
    impl->vertical_alignment_ratio = value;
    return S_OK;
}

static const struct ICompositionSurfaceBrushVtbl sb_iface_vtbl =
{
    sb_iface_QueryInterface,
    sb_iface_AddRef,
    sb_iface_Release,
    sb_iface_GetIids,
    sb_iface_GetRuntimeClassName,
    sb_iface_GetTrustLevel,
    sb_iface_get_BitmapInterpolationMode,
    sb_iface_put_BitmapInterpolationMode,
    sb_iface_get_HorizontalAlignmentRatio,
    sb_iface_put_HorizontalAlignmentRatio,
    sb_iface_get_Stretch,
    sb_iface_put_Stretch,
    sb_iface_get_Surface,
    sb_iface_put_Surface,
    sb_iface_get_VerticalAlignmentRatio,
    sb_iface_put_VerticalAlignmentRatio,
};

DEFINE_INHERITED_PROLOGUE( sb_object, ICompositionObject, struct surface_brush, ICompositionBrush_iface )
COMP_OBJECT_IMPL( sb_object, struct surface_brush )

static const struct ICompositionObjectVtbl sb_object_vtbl =
{
    sb_object_QueryInterface,
    sb_object_AddRef,
    sb_object_Release,
    sb_object_GetIids,
    sb_object_GetRuntimeClassName,
    sb_object_GetTrustLevel,
    sb_object_get_Compositor,
    sb_object_get_Dispatcher,
    sb_object_get_Properties,
    sb_object_StartAnimation,
    sb_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( sb_closable, IClosable, struct surface_brush, ICompositionBrush_iface )
COMP_CLOSABLE_IMPL( sb_closable, struct surface_brush )

static const struct IClosableVtbl sb_closable_vtbl =
{
    sb_closable_QueryInterface,
    sb_closable_AddRef,
    sb_closable_Release,
    sb_closable_GetIids,
    sb_closable_GetRuntimeClassName,
    sb_closable_GetTrustLevel,
    sb_closable_Close,
};

struct surface_brush *surface_brush_create( struct compositor *compositor, struct ICompositionSurface *surface )
{
    struct surface_brush *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionBrush_iface.lpVtbl = &surface_brush_vtbl;
    impl->ICompositionSurfaceBrush_iface.lpVtbl = &sb_iface_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &sb_object_vtbl;
    impl->IClosable_iface.lpVtbl = &sb_closable_vtbl;
    impl->ref = 1;
    impl->compositor = compositor;
    if (surface)
    {
        impl->surface = surface;
        IInspectable_AddRef( (IInspectable *)surface );
    }
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}

IUnknown *surface_brush_get_dcomp_content( struct ICompositionBrush *iface )
{
    struct ICompositionSurfaceBrush *sb_iface = NULL;
    struct surface_brush *sb;
    struct composition_surface *cs;

    if (!iface) return NULL;
    if (FAILED( IInspectable_QueryInterface( (IInspectable *)iface, &IID_ICompositionSurfaceBrush, (void **)&sb_iface ) ) || !sb_iface)
        return NULL;
    sb = impl_from_sb_iface( sb_iface );
    if (!sb->surface)
    {
        IInspectable_Release( (IInspectable *)sb_iface );
        return NULL;
    }
    cs = CONTAINING_RECORD( sb->surface, struct composition_surface, ICompositionSurface_iface );
    IInspectable_Release( (IInspectable *)sb_iface );
    if (cs->dcomp_surface) return cs->dcomp_surface;
    if (cs->swap_chain) return (IUnknown *)cs->swap_chain;
    return NULL;
}

