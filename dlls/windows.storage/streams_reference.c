/* WinRT Windows.Storage.Streams RandomAccessStreamReference Implementation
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
/* RandomAccessStreamReference Implementation                                 */
/* -------------------------------------------------------------------------- */

struct random_access_stream_reference
{
    IRandomAccessStreamReference IRandomAccessStreamReference_iface;
    struct winrt_obj core;
    IRandomAccessStream *stream;
};

static void WINAPI ras_reference_destroy( struct winrt_obj *obj )
{
    struct random_access_stream_reference *impl =
        CONTAINING_RECORD( obj, struct random_access_stream_reference, core );
    if (impl->stream) IRandomAccessStream_Release( impl->stream );
    free( impl );
}
static const struct winrt_flat_face_entry ras_reference_faces[] =
{
    { &IID_IRandomAccessStreamReference, offsetof( struct random_access_stream_reference, IRandomAccessStreamReference_iface ) },
};
static const GUID *const ras_reference_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type ras_reference_type =
{
    "Windows.Storage.Streams.RandomAccessStreamReference",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, ras_reference_destroy,
    ras_reference_reject_iids, ARRAY_SIZE( ras_reference_reject_iids ),
    ras_reference_faces, ARRAY_SIZE( ras_reference_faces ),
};

static inline struct random_access_stream_reference *impl_from_IRandomAccessStreamReference( IRandomAccessStreamReference *iface )
{
    return CONTAINING_RECORD( iface, struct random_access_stream_reference, IRandomAccessStreamReference_iface );
}

static HRESULT WINAPI random_access_stream_reference_QueryInterface( IRandomAccessStreamReference *iface, REFIID iid, void **out )
{
    struct random_access_stream_reference *impl = impl_from_IRandomAccessStreamReference( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI random_access_stream_reference_AddRef( IRandomAccessStreamReference *iface )
{
    return winrt_obj_addref( &impl_from_IRandomAccessStreamReference( iface )->core );
}

static ULONG WINAPI random_access_stream_reference_Release( IRandomAccessStreamReference *iface )
{
    return winrt_obj_release( &impl_from_IRandomAccessStreamReference( iface )->core );
}

static HRESULT WINAPI random_access_stream_reference_GetIids( IRandomAccessStreamReference *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &ras_reference_type, iid_count, iids );
}

static HRESULT WINAPI random_access_stream_reference_GetRuntimeClassName( IRandomAccessStreamReference *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.Streams.RandomAccessStreamReference", 51, class_name );
}

static HRESULT WINAPI random_access_stream_reference_GetTrustLevel( IRandomAccessStreamReference *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI random_access_stream_reference_OpenReadAsync( IRandomAccessStreamReference *iface,
                                                                   IAsyncOperation_IRandomAccessStreamWithContentType **operation )
{
    struct random_access_stream_reference *impl = impl_from_IRandomAccessStreamReference( iface );
    IRandomAccessStream *cloned = NULL;
    IRandomAccessStreamWithContentType *wct = NULL;
    IInspectable *result;
    HRESULT hr;

    if (!operation) return E_POINTER;

    if (impl->stream)
    {
        if (FAILED(hr = IRandomAccessStream_CloneStream( impl->stream, &cloned )))
            return hr;
    }
    else
    {
        if (FAILED(hr = in_memory_stream_create( &cloned )))
            return hr;
    }

    if (SUCCEEDED(IRandomAccessStream_QueryInterface( cloned, &IID_IRandomAccessStreamWithContentType, (void **)&wct )))
        result = (IInspectable *)wct;
    else
        result = (IInspectable *)cloned;

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_IRandomAccessStreamWithContentType,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.Streams.IRandomAccessStreamWithContentType>",
                                            result, (void **)operation );
    if (wct) IRandomAccessStreamWithContentType_Release( wct );
    IRandomAccessStream_Release( cloned );
    return hr;
}

static const struct IRandomAccessStreamReferenceVtbl random_access_stream_reference_vtbl =
{
    random_access_stream_reference_QueryInterface,
    random_access_stream_reference_AddRef,
    random_access_stream_reference_Release,
    random_access_stream_reference_GetIids,
    random_access_stream_reference_GetRuntimeClassName,
    random_access_stream_reference_GetTrustLevel,
    random_access_stream_reference_OpenReadAsync,
};

HRESULT random_access_stream_reference_create( IRandomAccessStream *stream, IRandomAccessStreamReference **out )
{
    struct random_access_stream_reference *impl;

    if (!out) return E_POINTER;
    *out = NULL;

    if (!(impl = calloc( 1, sizeof(*impl) )))
        return E_OUTOFMEMORY;

    impl->IRandomAccessStreamReference_iface.lpVtbl = &random_access_stream_reference_vtbl;
    winrt_obj_init_flat( &impl->core, &ras_reference_type, &impl->IRandomAccessStreamReference_iface );
    if (stream)
    {
        impl->stream = stream;
        IRandomAccessStream_AddRef( stream );
    }

    *out = &impl->IRandomAccessStreamReference_iface;
    return S_OK;
}

/* RandomAccessStreamReference Factory */
struct random_access_stream_reference_statics
{
    IActivationFactory IActivationFactory_iface;
    IRandomAccessStreamReferenceStatics IRandomAccessStreamReferenceStatics_iface;
    IRandomAccessStreamReference IRandomAccessStreamReference_iface;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry stream_ref_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct random_access_stream_reference_statics, IActivationFactory_iface ) },
    { &IID_IRandomAccessStreamReferenceStatics, offsetof( struct random_access_stream_reference_statics, IRandomAccessStreamReferenceStatics_iface ) },
    { &IID_IRandomAccessStreamReference, offsetof( struct random_access_stream_reference_statics, IRandomAccessStreamReference_iface ) },
};
static const GUID *const stream_ref_factory_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type stream_ref_factory_type =
{
    "Windows.Storage.Streams.RandomAccessStreamReference",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL,
    stream_ref_factory_reject_iids, ARRAY_SIZE( stream_ref_factory_reject_iids ),
    stream_ref_factory_faces, ARRAY_SIZE( stream_ref_factory_faces ),
};

static inline struct random_access_stream_reference_statics *impl_from_IActivationFactory_StreamRef( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct random_access_stream_reference_statics, IActivationFactory_iface );
}

static HRESULT WINAPI stream_ref_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct random_access_stream_reference_statics *impl = impl_from_IActivationFactory_StreamRef( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI stream_ref_factory_AddRef( IActivationFactory *iface )
{
    struct random_access_stream_reference_statics *impl = impl_from_IActivationFactory_StreamRef( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI stream_ref_factory_Release( IActivationFactory *iface )
{
    struct random_access_stream_reference_statics *impl = impl_from_IActivationFactory_StreamRef( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI stream_ref_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &stream_ref_factory_type, iid_count, iids );
}

static HRESULT WINAPI stream_ref_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.Streams.RandomAccessStreamReference", 51, class_name );
}

static HRESULT WINAPI stream_ref_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI stream_ref_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl stream_ref_factory_vtbl =
{
    stream_ref_factory_QueryInterface,
    stream_ref_factory_AddRef,
    stream_ref_factory_Release,
    stream_ref_factory_GetIids,
    stream_ref_factory_GetRuntimeClassName,
    stream_ref_factory_GetTrustLevel,
    stream_ref_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( stream_ref_statics, IRandomAccessStreamReferenceStatics, struct random_access_stream_reference_statics, IActivationFactory_iface )

static HRESULT WINAPI stream_ref_statics_CreateFromFile( IRandomAccessStreamReferenceStatics *iface, IStorageFile *file,
                                                         IRandomAccessStreamReference **stream_reference )
{
    IStorageItem *item = NULL;
    HSTRING path_str = NULL;
    const WCHAR *raw_path;
    IRandomAccessStream *stream = NULL;
    HRESULT hr;

    if (!file || !stream_reference) return E_POINTER;

    if (FAILED(hr = IStorageFile_QueryInterface( file, &IID_IStorageItem, (void **)&item )))
        return hr;

    IStorageItem_get_Path( item, &path_str );
    IStorageItem_Release( item );

    raw_path = WindowsGetStringRawBuffer( path_str, NULL );
    hr = in_memory_stream_create_from_file( raw_path, TRUE, &stream );
    WindowsDeleteString( path_str );
    if (FAILED(hr)) return hr;

    hr = random_access_stream_reference_create( stream, stream_reference );
    IRandomAccessStream_Release( stream );
    return hr;
}

static HRESULT WINAPI stream_ref_statics_CreateFromUri( IRandomAccessStreamReferenceStatics *iface, IUriRuntimeClass *uri,
                                                        IRandomAccessStreamReference **stream_reference )
{
    FIXME( "stub!\n" );
    return random_access_stream_reference_create( NULL, stream_reference );
}

static HRESULT WINAPI stream_ref_statics_CreateFromStream( IRandomAccessStreamReferenceStatics *iface, IRandomAccessStream *stream,
                                                           IRandomAccessStreamReference **stream_reference )
{
    if (!stream_reference) return E_POINTER;
    *stream_reference = NULL;
    if (!stream) return E_POINTER;

    return random_access_stream_reference_create( stream, stream_reference );
}

static const struct IRandomAccessStreamReferenceStaticsVtbl stream_ref_statics_vtbl =
{
    stream_ref_statics_QueryInterface,
    stream_ref_statics_AddRef,
    stream_ref_statics_Release,
    stream_ref_statics_GetIids,
    stream_ref_statics_GetRuntimeClassName,
    stream_ref_statics_GetTrustLevel,
    stream_ref_statics_CreateFromFile,
    stream_ref_statics_CreateFromUri,
    stream_ref_statics_CreateFromStream,
};


/* Windows aggregates the class default interface (IRandomAccessStreamReference) on the factory object;
 * the factory is not an instance: method calls fail. */
DEFINE_IINSPECTABLE_( sr_def, IRandomAccessStreamReference, struct random_access_stream_reference_statics, impl_from_IRandomAccessStreamReference_sr_def,
                      IRandomAccessStreamReference_iface, &impl->IActivationFactory_iface )

static HRESULT WINAPI sr_def_OpenReadAsync( IRandomAccessStreamReference *iface, __FIAsyncOperation_1_Windows__CStorage__CStreams__CIRandomAccessStreamWithContentType **operation ) { return E_FAIL; }

static const struct IRandomAccessStreamReferenceVtbl sr_def_v =
{
    sr_def_QueryInterface,
    sr_def_AddRef,
    sr_def_Release,
    sr_def_GetIids,
    sr_def_GetRuntimeClassName,
    sr_def_GetTrustLevel,
    sr_def_OpenReadAsync,
};

static struct random_access_stream_reference_statics stream_ref_statics_obj =
{
    {&stream_ref_factory_vtbl},
    {&stream_ref_statics_vtbl},
    {&sr_def_v},
};

IActivationFactory *random_access_stream_reference_factory = &stream_ref_statics_obj.IActivationFactory_iface;

/* Windows.Storage.Streams.RandomAccessStream */
static const GUID IID_IRandomAccessStreamStatics_loc =
    { 0x524cedcf, 0x6e29, 0x4ce5, { 0x95, 0x73, 0x6b, 0x75, 0x3d, 0xb6, 0x6c, 0x3a } };

struct random_access_stream_statics
{
    IActivationFactory IActivationFactory_iface;
    IInspectable IRandomAccessStreamStatics_iface;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry ras_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct random_access_stream_statics, IActivationFactory_iface ) },
    { &IID_IRandomAccessStreamStatics_loc, offsetof( struct random_access_stream_statics, IRandomAccessStreamStatics_iface ) },
};
static const GUID *const ras_statics_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type ras_statics_type =
{
    "Windows.Storage.Streams.RandomAccessStream",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL,
    ras_statics_reject_iids, ARRAY_SIZE( ras_statics_reject_iids ),
    ras_statics_faces, ARRAY_SIZE( ras_statics_faces ),
};

static inline struct random_access_stream_statics *impl_from_IActivationFactory_ras( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct random_access_stream_statics, IActivationFactory_iface );
}

static inline struct random_access_stream_statics *impl_from_IRandomAccessStreamStatics( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct random_access_stream_statics, IRandomAccessStreamStatics_iface );
}

static HRESULT WINAPI ras_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct random_access_stream_statics *impl = impl_from_IActivationFactory_ras( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI ras_factory_AddRef( IActivationFactory *iface )
{
    return winrt_obj_addref( &impl_from_IActivationFactory_ras( iface )->core );
}

static ULONG WINAPI ras_factory_Release( IActivationFactory *iface )
{
    return winrt_obj_release( &impl_from_IActivationFactory_ras( iface )->core );
}

static HRESULT WINAPI ras_factory_GetIids( IActivationFactory *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &ras_statics_type, count, iids );
}

static HRESULT WINAPI ras_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Storage.Streams.RandomAccessStream", 42, name );
}

static HRESULT WINAPI ras_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI ras_factory_ActivateInstance( IActivationFactory *iface, IInspectable **inst )
{
    if (inst) *inst = NULL;
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl ras_factory_vtbl =
{
    ras_factory_QueryInterface,
    ras_factory_AddRef,
    ras_factory_Release,
    ras_factory_GetIids,
    ras_factory_GetRuntimeClassName,
    ras_factory_GetTrustLevel,
    ras_factory_ActivateInstance,
};

static HRESULT WINAPI ras_statics_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct random_access_stream_statics *impl = impl_from_IRandomAccessStreamStatics( iface );
    return ras_factory_QueryInterface( &impl->IActivationFactory_iface, iid, out );
}

static ULONG WINAPI ras_statics_AddRef( IInspectable *iface )
{
    return ras_factory_AddRef( &impl_from_IRandomAccessStreamStatics( iface )->IActivationFactory_iface );
}

static ULONG WINAPI ras_statics_Release( IInspectable *iface )
{
    return ras_factory_Release( &impl_from_IRandomAccessStreamStatics( iface )->IActivationFactory_iface );
}

static HRESULT WINAPI ras_statics_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &ras_statics_type, count, iids );
}

static HRESULT WINAPI ras_statics_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Storage.Streams.RandomAccessStream", 42, name );
}

static HRESULT WINAPI ras_statics_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT ras_copy_sync( IInputStream *src, IOutputStream *dst, UINT64 max_bytes, UINT64 *copied )
{
    IBuffer *buf = NULL;
    UINT64 total = 0;
    HRESULT hr = S_OK;

    *copied = 0;
    if (!src || !dst) return E_POINTER;
    if (FAILED(hr = buffer_create( 65536, &buf ))) return hr;

    while (total < max_bytes)
    {
        UINT32 chunk = (UINT32)min( (UINT64)65536, max_bytes - total );
        IAsyncOperationWithProgress_IBuffer_UINT32 *rop = NULL;
        IAsyncOperationWithProgress_UINT32_UINT32 *wop = NULL;
        IBuffer *out_buf = NULL;
        UINT32 got = 0, written = 0;

        hr = IInputStream_ReadAsync( src, buf, chunk, InputStreamOptions_None, &rop );
        if (FAILED(hr) || !rop) break;
        hr = __FIAsyncOperationWithProgress_2_Windows__CStorage__CStreams__CIBuffer_UINT32_GetResults( rop, &out_buf );
        __FIAsyncOperationWithProgress_2_Windows__CStorage__CStreams__CIBuffer_UINT32_Release( rop );
        if (FAILED(hr) || !out_buf) break;
        IBuffer_get_Length( out_buf, &got );
        if (!got)
        {
            IBuffer_Release( out_buf );
            break;
        }
        hr = IOutputStream_WriteAsync( dst, out_buf, &wop );
        IBuffer_Release( out_buf );
        if (FAILED(hr) || !wop) break;
        hr = __FIAsyncOperationWithProgress_2_UINT32_UINT32_GetResults( wop, &written );
        __FIAsyncOperationWithProgress_2_UINT32_UINT32_Release( wop );
        if (FAILED(hr)) break;
        total += got;
    }

    if (SUCCEEDED(hr))
    {
        IAsyncOperation_boolean *fop = NULL;
        boolean flushed = FALSE;
        if (SUCCEEDED(IOutputStream_FlushAsync( dst, &fop )) && fop)
        {
            __FIAsyncOperation_1_boolean_GetResults( fop, &flushed );
            __FIAsyncOperation_1_boolean_Release( fop );
        }
    }

    IBuffer_Release( buf );
    *copied = total;
    return hr;
}

static HRESULT WINAPI ras_statics_CopySizeAsync( IInspectable *iface, IInputStream *src, IOutputStream *dst,
                                                 UINT64 bytes_to_copy, void **operation )
{
    UINT64 copied = 0;
    HRESULT hr;

    if (!operation) return E_POINTER;
    hr = ras_copy_sync( src, dst, bytes_to_copy, &copied );
    if (FAILED(hr)) return hr;
    return async_operation_progress_uint64_create( copied, operation );
}

static HRESULT WINAPI ras_statics_CopyAsync( IInspectable *iface, IInputStream *src, IOutputStream *dst, void **operation )
{
    return ras_statics_CopySizeAsync( iface, src, dst, ~(UINT64)0, operation );
}

static HRESULT WINAPI ras_statics_CopyAndCloseAsync( IInspectable *iface, IInputStream *src, IOutputStream *dst, void **operation )
{
    IClosable *c;
    HRESULT hr = ras_statics_CopyAsync( iface, src, dst, operation );
    if (src && SUCCEEDED(IInputStream_QueryInterface( src, &IID_IClosable, (void **)&c )))
    {
        IClosable_Close( c );
        IClosable_Release( c );
    }
    if (dst && SUCCEEDED(IOutputStream_QueryInterface( dst, &IID_IClosable, (void **)&c )))
    {
        IClosable_Close( c );
        IClosable_Release( c );
    }
    return hr;
}

static const void *ras_statics_vtbl[] =
{
    ras_statics_QueryInterface,
    ras_statics_AddRef,
    ras_statics_Release,
    ras_statics_GetIids,
    ras_statics_GetRuntimeClassName,
    ras_statics_GetTrustLevel,
    ras_statics_CopyAsync,
    ras_statics_CopySizeAsync,
    ras_statics_CopyAndCloseAsync,
};

static struct random_access_stream_statics ras_statics_obj =
{
    {&ras_factory_vtbl},
    {(const IInspectableVtbl *)ras_statics_vtbl},
};

IActivationFactory *random_access_stream_factory = &ras_statics_obj.IActivationFactory_iface;

void stream_ref_statics_init( void )
{
    /* RandomAccessStreamReference factory starts at visible refcount 0. */
    winrt_obj_init_flat_refs( &stream_ref_statics_obj.core, &stream_ref_factory_type,
                              &stream_ref_statics_obj.IActivationFactory_iface, 0 );
}

void ras_statics_init( void )
{
    winrt_obj_init_flat_refs( &ras_statics_obj.core, &ras_statics_type,
                              &ras_statics_obj.IActivationFactory_iface, 1 );
}
