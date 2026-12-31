/*
 * WinRT Windows.Storage.Streams Buffer Implementation
 *
 * Copyright (C) 2025 Mohamad Al-Jaf
 * Copyright (C) 2026 Wine Ultimate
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

#include <stdint.h>
#include <string.h>
#include <stdio.h>

#include "private.h"
#include "streams_private.h"
#include "objbase.h"

WINE_DEFAULT_DEBUG_CHANNEL(storage);

/* -------------------------------------------------------------------------- */
/* Buffer Implementation                                                      */
/* -------------------------------------------------------------------------- */

static void WINAPI buffer_destroy( struct winrt_obj *obj )
{
    struct buffer *impl = CONTAINING_RECORD( obj, struct buffer, core );
    free( impl->data );
    free( impl );
}
static const struct winrt_flat_face_entry buffer_faces[] =
{
    { &IID_IBuffer, offsetof( struct buffer, IBuffer_iface ) },
    { &IID_IBufferByteAccess, offsetof( struct buffer, IBufferByteAccess_iface ) },
};
static const GUID *const buffer_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type buffer_type =
{
    "Windows.Storage.Streams.Buffer",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, buffer_destroy, buffer_reject_iids, ARRAY_SIZE( buffer_reject_iids ),
    buffer_faces, ARRAY_SIZE( buffer_faces ),
};

static inline struct buffer *impl_from_IBuffer( IBuffer *iface )
{
    return CONTAINING_RECORD( iface, struct buffer, IBuffer_iface );
}

static inline struct buffer *impl_from_IBufferByteAccess( IBufferByteAccess *iface )
{
    return CONTAINING_RECORD( iface, struct buffer, IBufferByteAccess_iface );
}

static HRESULT WINAPI buffer_QueryInterface( IBuffer *iface, REFIID iid, void **out )
{
    struct buffer *impl = impl_from_IBuffer( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI buffer_AddRef( IBuffer *iface )
{
    struct buffer *impl = impl_from_IBuffer( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI buffer_Release( IBuffer *iface )
{
    struct buffer *impl = impl_from_IBuffer( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI buffer_GetIids( IBuffer *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &buffer_type, iid_count, iids );
}

static HRESULT WINAPI buffer_GetRuntimeClassName( IBuffer *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.Streams.Buffer", 30, class_name );
}

static HRESULT WINAPI buffer_GetTrustLevel( IBuffer *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI buffer_get_Capacity( IBuffer *iface, UINT32 *value )
{
    struct buffer *impl = impl_from_IBuffer( iface );
    if (!value) return E_POINTER;
    TRACE( "iface %p, capacity %u\n", iface, impl->capacity );
    *value = impl->capacity;
    return S_OK;
}

static HRESULT WINAPI buffer_get_Length( IBuffer *iface, UINT32 *value )
{
    struct buffer *impl = impl_from_IBuffer( iface );
    if (!value) return E_POINTER;
    TRACE( "iface %p, length %u\n", iface, impl->length );
    *value = impl->length;
    return S_OK;
}

static HRESULT WINAPI buffer_put_Length( IBuffer *iface, UINT32 value )
{
    struct buffer *impl = impl_from_IBuffer( iface );
    if (value > impl->capacity) return E_INVALIDARG;

    TRACE( "iface %p, value %u (capacity %u)\n", iface, value, impl->capacity );
    impl->length = value;
    return S_OK;
}

static const struct IBufferVtbl buffer_vtbl =
{
    buffer_QueryInterface,
    buffer_AddRef,
    buffer_Release,
    buffer_GetIids,
    buffer_GetRuntimeClassName,
    buffer_GetTrustLevel,
    buffer_get_Capacity,
    buffer_get_Length,
    buffer_put_Length,
};

static HRESULT WINAPI buffer_byte_access_QueryInterface( IBufferByteAccess *iface, REFIID iid, void **out )
{
    struct buffer *impl = impl_from_IBufferByteAccess( iface );
    return IBuffer_QueryInterface( &impl->IBuffer_iface, iid, out );
}

static ULONG WINAPI buffer_byte_access_AddRef( IBufferByteAccess *iface )
{
    struct buffer *impl = impl_from_IBufferByteAccess( iface );
    return IBuffer_AddRef( &impl->IBuffer_iface );
}

static ULONG WINAPI buffer_byte_access_Release( IBufferByteAccess *iface )
{
    struct buffer *impl = impl_from_IBufferByteAccess( iface );
    return IBuffer_Release( &impl->IBuffer_iface );
}

static HRESULT WINAPI buffer_byte_access_Buffer( IBufferByteAccess *iface, byte **value )
{
    struct buffer *impl = impl_from_IBufferByteAccess( iface );
    if (!value) return E_POINTER;
    TRACE( "iface %p, data %p (length %u, capacity %u)\n", iface, impl->data, impl->length, impl->capacity );
    *value = impl->data;
    return S_OK;
}

static const struct IBufferByteAccessVtbl buffer_byte_access_vtbl =
{
    buffer_byte_access_QueryInterface,
    buffer_byte_access_AddRef,
    buffer_byte_access_Release,
    buffer_byte_access_Buffer,
};

HRESULT buffer_create_raw( UINT32 capacity, BOOL zero_init, struct buffer **out )
{
    struct buffer *impl;

    if (!out) return E_POINTER;
    *out = NULL;

    if (!(impl = calloc( 1, sizeof(*impl) )))
        return E_OUTOFMEMORY;

    impl->IBuffer_iface.lpVtbl = &buffer_vtbl;
    impl->IBufferByteAccess_iface.lpVtbl = &buffer_byte_access_vtbl;
    winrt_obj_init_flat( &impl->core, &buffer_type, &impl->IBuffer_iface );
    impl->capacity = capacity;
    impl->length = 0;

    impl->data = zero_init ? calloc( 1, capacity ? capacity : 1 ) : malloc( capacity ? capacity : 1 );
    if (!impl->data)
    {
        free( impl );
        return E_OUTOFMEMORY;
    }

    *out = impl;
    return S_OK;
}

HRESULT buffer_ensure_capacity( struct buffer *impl, UINT32 needed )
{
    BYTE *new_data;

    if (needed <= impl->capacity) return S_OK;
    if (!(new_data = realloc( impl->data, needed ))) return E_OUTOFMEMORY;
    impl->data = new_data;
    impl->capacity = needed;
    return S_OK;
}

HRESULT buffer_create( UINT32 capacity, IBuffer **out )
{
    struct buffer *impl;
    HRESULT hr;

    if (!out) return E_POINTER;
    *out = NULL;

    if (FAILED(hr = buffer_create_raw( capacity, TRUE, &impl )))
        return hr;

    *out = &impl->IBuffer_iface;
    TRACE( "created IBuffer %p (impl %p, data %p, capacity %u).\n", *out, impl, impl->data, capacity );
    return S_OK;
}

/* Buffer Factory & Statics */
struct buffer_statics
{
    IActivationFactory IActivationFactory_iface;
    IBufferFactory IBufferFactory_iface;
    IBufferStatics IBufferStatics_iface;
    IBuffer IBuffer_iface;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry buffer_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct buffer_statics, IActivationFactory_iface ) },
    { &IID_IBufferFactory, offsetof( struct buffer_statics, IBufferFactory_iface ) },
    { &IID_IBufferStatics, offsetof( struct buffer_statics, IBufferStatics_iface ) },
    { &IID_IBuffer, offsetof( struct buffer_statics, IBuffer_iface ) },
};
static const GUID *const buffer_statics_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type buffer_statics_type =
{
    "Windows.Storage.Streams.Buffer",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL,
    buffer_statics_reject_iids, ARRAY_SIZE( buffer_statics_reject_iids ),
    buffer_statics_faces, ARRAY_SIZE( buffer_statics_faces ),
};

static inline struct buffer_statics *impl_from_IActivationFactory_Buffer( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct buffer_statics, IActivationFactory_iface );
}

static HRESULT WINAPI buffer_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct buffer_statics *impl = impl_from_IActivationFactory_Buffer( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI buffer_factory_AddRef( IActivationFactory *iface )
{
    struct buffer_statics *impl = impl_from_IActivationFactory_Buffer( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI buffer_factory_Release( IActivationFactory *iface )
{
    struct buffer_statics *impl = impl_from_IActivationFactory_Buffer( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI buffer_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &buffer_statics_type, iid_count, iids );
}

static HRESULT WINAPI buffer_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.Streams.Buffer", 30, class_name );
}

static HRESULT WINAPI buffer_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI buffer_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl buffer_factory_vtbl =
{
    buffer_factory_QueryInterface,
    buffer_factory_AddRef,
    buffer_factory_Release,
    buffer_factory_GetIids,
    buffer_factory_GetRuntimeClassName,
    buffer_factory_GetTrustLevel,
    buffer_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( buffer_factory_methods, IBufferFactory, struct buffer_statics, IActivationFactory_iface )

static HRESULT WINAPI buffer_factory_methods_Create( IBufferFactory *iface, UINT32 capacity, IBuffer **value )
{
    return buffer_create( capacity, value );
}

static const struct IBufferFactoryVtbl buffer_factory_methods_vtbl =
{
    buffer_factory_methods_QueryInterface,
    buffer_factory_methods_AddRef,
    buffer_factory_methods_Release,
    buffer_factory_methods_GetIids,
    buffer_factory_methods_GetRuntimeClassName,
    buffer_factory_methods_GetTrustLevel,
    buffer_factory_methods_Create,
};

DEFINE_IINSPECTABLE( buffer_statics_methods, IBufferStatics, struct buffer_statics, IActivationFactory_iface )

static HRESULT WINAPI buffer_statics_methods_CreateCopyFromMemoryBuffer( IBufferStatics *iface, IMemoryBuffer *input,
                                                                        IBuffer **value )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI buffer_statics_methods_CreateMemoryBufferOverIBuffer( IBufferStatics *iface, IBuffer *input,
                                                                          IMemoryBuffer **value )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static const struct IBufferStaticsVtbl buffer_statics_methods_vtbl =
{
    buffer_statics_methods_QueryInterface,
    buffer_statics_methods_AddRef,
    buffer_statics_methods_Release,
    buffer_statics_methods_GetIids,
    buffer_statics_methods_GetRuntimeClassName,
    buffer_statics_methods_GetTrustLevel,
    buffer_statics_methods_CreateCopyFromMemoryBuffer,
    buffer_statics_methods_CreateMemoryBufferOverIBuffer,
};


/* Windows aggregates the class default interface (IBuffer) on the factory object;
 * the factory is not an instance: method calls fail. */
DEFINE_IINSPECTABLE_( buffer_def, IBuffer, struct buffer_statics, impl_from_IBuffer_buffer_def,
                      IBuffer_iface, &impl->IActivationFactory_iface )

static HRESULT WINAPI buffer_def_get_Capacity( IBuffer *iface, UINT32 *value ) { return E_FAIL; }
static HRESULT WINAPI buffer_def_get_Length( IBuffer *iface, UINT32 *value ) { return E_FAIL; }
static HRESULT WINAPI buffer_def_put_Length( IBuffer *iface, UINT32 value ) { return E_FAIL; }

static const struct IBufferVtbl buffer_def_v =
{
    buffer_def_QueryInterface,
    buffer_def_AddRef,
    buffer_def_Release,
    buffer_def_GetIids,
    buffer_def_GetRuntimeClassName,
    buffer_def_GetTrustLevel,
    buffer_def_get_Capacity,
    buffer_def_get_Length,
    buffer_def_put_Length,
};

static struct buffer_statics buffer_statics_obj =
{
    {&buffer_factory_vtbl},
    {&buffer_factory_methods_vtbl},
    {&buffer_statics_methods_vtbl},
    {&buffer_def_v},
};

IActivationFactory *buffer_factory = &buffer_statics_obj.IActivationFactory_iface;

void buffer_statics_init( void )
{
    winrt_obj_init_flat_refs( &buffer_statics_obj.core, &buffer_statics_type,
                              &buffer_statics_obj.IActivationFactory_iface, 1 );
}
