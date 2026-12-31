/* WinRT Windows.Storage.Streams Implementation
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
#include "objbase.h"

WINE_DEFAULT_DEBUG_CHANNEL(storage);

#define PTRACE(...) fprintf( stderr, "ST8 " __VA_ARGS__ )

/* -------------------------------------------------------------------------- */
/* Buffer Implementation                                                      */
/* -------------------------------------------------------------------------- */

struct buffer
{
    IBuffer IBuffer_iface;
    IBufferByteAccess IBufferByteAccess_iface;
    struct winrt_obj core;

    UINT32 capacity;
    UINT32 length;
    BYTE *data;
};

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

static HRESULT buffer_create_raw( UINT32 capacity, BOOL zero_init, struct buffer **out )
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

static HRESULT buffer_ensure_capacity( struct buffer *impl, UINT32 needed )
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

/* -------------------------------------------------------------------------- */
/* InMemoryRandomAccessStream Implementation                                  */
/* -------------------------------------------------------------------------- */

struct in_memory_content
{
    LONG ref;
    CRITICAL_SECTION cs;
    BYTE *buffer;
    UINT64 size;
    UINT64 capacity;

    /* Backing file for streams opened from a StorageFile. Writes are buffered in
     * memory and flushed back to the file on FlushAsync()/Close() (Windows semantics). */
    WCHAR backing_path[STORAGE_MAX_PATH];
    WCHAR content_type[64];
    BOOL dirty;
};

static struct in_memory_content *content_create( void )
{
    struct in_memory_content *content = calloc( 1, sizeof(*content) );

    if (!content) return NULL;
    content->ref = 1;
    lstrcpyW( content->content_type, L"application/octet-stream" );
    InitializeCriticalSection( &content->cs );
    return content;
}

/* Write the buffered content back to the backing file. Caller holds content->cs.
 * Write in bounded chunks to a temporary sibling file and atomically replace the
 * backing file on success so failures never leave truncated backing storage. */
static HRESULT content_flush_to_file( struct in_memory_content *content )
{
    static LONG temp_seq;
    WCHAR suffix[40];
    WCHAR *tmp_path = NULL;
    HANDLE hFile = INVALID_HANDLE_VALUE;
    SIZE_T path_len, suffix_len, total;
    UINT64 offset = 0;
    HRESULT hr = S_OK;
    BOOL tmp_created = FALSE;

    if (!content->dirty || !content->backing_path[0]) return S_OK;

    {
        int printed = swprintf( suffix, ARRAY_SIZE(suffix), L".%lu.%lu.tmp",
                                (unsigned long)GetCurrentProcessId(),
                                (unsigned long)InterlockedIncrement( &temp_seq ) );
        if (printed < 0) return E_FAIL;
        suffix_len = (SIZE_T)printed;
    }
    path_len = wcslen( content->backing_path );
    if (path_len > SIZE_MAX - suffix_len - 1) return E_OUTOFMEMORY;
    total = path_len + suffix_len + 1;
    if (total > SIZE_MAX / sizeof(WCHAR)) return E_OUTOFMEMORY;
    if (!(tmp_path = malloc( total * sizeof(WCHAR) ))) return E_OUTOFMEMORY;

    memcpy( tmp_path, content->backing_path, path_len * sizeof(WCHAR) );
    memcpy( tmp_path + path_len, suffix, (suffix_len + 1) * sizeof(WCHAR) );

    hFile = CreateFileW( tmp_path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL );
    if (hFile == INVALID_HANDLE_VALUE)
    {
        hr = HRESULT_FROM_WIN32( GetLastError() );
        goto done;
    }
    tmp_created = TRUE;

    while (offset < content->size)
    {
        UINT64 remaining = content->size - offset;
        DWORD chunk = (remaining > (1 << 20)) ? (1 << 20) : (DWORD)remaining;
        DWORD written = 0;

        if (!WriteFile( hFile, content->buffer + offset, chunk, &written, NULL ))
        {
            hr = HRESULT_FROM_WIN32( GetLastError() );
            goto done;
        }
        if (written != chunk)
        {
            hr = E_FAIL;
            goto done;
        }
        offset += written;
    }
    if (!FlushFileBuffers( hFile ))
    {
        hr = HRESULT_FROM_WIN32( GetLastError() );
        goto done;
    }
    CloseHandle( hFile );
    hFile = INVALID_HANDLE_VALUE;

    if (!MoveFileExW( tmp_path, content->backing_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH ))
    {
        hr = HRESULT_FROM_WIN32( GetLastError() );
        goto done;
    }
    content->dirty = FALSE;

done:
    if (hFile != INVALID_HANDLE_VALUE) CloseHandle( hFile );
    if (tmp_created && FAILED(hr)) DeleteFileW( tmp_path );
    free( tmp_path );
    return hr;
}

static struct in_memory_content *content_addref( struct in_memory_content *content )
{
    InterlockedIncrement( &content->ref );
    return content;
}

static void content_release( struct in_memory_content *content )
{
    EnterCriticalSection( &content->cs );
    (void)content_flush_to_file( content );
    LeaveCriticalSection( &content->cs );

    if (!InterlockedDecrement( &content->ref ))
    {
        DeleteCriticalSection( &content->cs );
        free( content->buffer );
        free( content );
    }
}

/* Real WinRT layout: IRandomAccessStreamWithContentType extends IRandomAccessStream
 * and appends get_ContentType() as slot 15. Wine's IDL models it as an empty interface,
 * so use an extended vtable with the content type accessor appended; the per-slot
 * thunks below translate the interface pointer to the shared impl. */
struct in_memory_stream_wct_vtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)( IRandomAccessStreamWithContentType *iface, REFIID iid, void **out );
    ULONG (STDMETHODCALLTYPE *AddRef)( IRandomAccessStreamWithContentType *iface );
    ULONG (STDMETHODCALLTYPE *Release)( IRandomAccessStreamWithContentType *iface );
    HRESULT (STDMETHODCALLTYPE *GetIids)( IRandomAccessStreamWithContentType *iface, ULONG *count, IID **iids );
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)( IRandomAccessStreamWithContentType *iface, HSTRING *name );
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)( IRandomAccessStreamWithContentType *iface, TrustLevel *level );
    HRESULT (STDMETHODCALLTYPE *get_Size)( IRandomAccessStreamWithContentType *iface, UINT64 *value );
    HRESULT (STDMETHODCALLTYPE *put_Size)( IRandomAccessStreamWithContentType *iface, UINT64 value );
    HRESULT (STDMETHODCALLTYPE *GetInputStreamAt)( IRandomAccessStreamWithContentType *iface, UINT64 position,
                                                   IInputStream **stream );
    HRESULT (STDMETHODCALLTYPE *GetOutputStreamAt)( IRandomAccessStreamWithContentType *iface, UINT64 position,
                                                    IOutputStream **stream );
    HRESULT (STDMETHODCALLTYPE *get_Position)( IRandomAccessStreamWithContentType *iface, UINT64 *value );
    HRESULT (STDMETHODCALLTYPE *Seek)( IRandomAccessStreamWithContentType *iface, UINT64 position );
    HRESULT (STDMETHODCALLTYPE *CloneStream)( IRandomAccessStreamWithContentType *iface, IRandomAccessStream **stream );
    HRESULT (STDMETHODCALLTYPE *get_CanRead)( IRandomAccessStreamWithContentType *iface, boolean *value );
    HRESULT (STDMETHODCALLTYPE *get_CanWrite)( IRandomAccessStreamWithContentType *iface, boolean *value );
    HRESULT (STDMETHODCALLTYPE *get_ContentType)( IRandomAccessStreamWithContentType *iface, HSTRING *value );
};

struct in_memory_stream
{
    IRandomAccessStream IRandomAccessStream_iface;
    IRandomAccessStreamWithContentType IRandomAccessStreamWithContentType_iface;
    IInputStream IInputStream_iface;
    IOutputStream IOutputStream_iface;
    IContentTypeProvider IContentTypeProvider_iface;
    IClosable IClosable_iface;
    struct winrt_obj core;

    /* Windows InMemoryRandomAccessStream.Clone()/GetInputStreamAt() semantics: the
     * clone shares the underlying content (writes are visible to both) and carries its
     * own independent position. The content block is reference counted, the position and
     * closed flags are per-stream. */
    struct in_memory_content *content;
    UINT64 position;
    BOOL closed;
    BOOL read_only;
};

static void WINAPI in_memory_stream_destroy( struct winrt_obj *obj )
{
    struct in_memory_stream *impl = CONTAINING_RECORD( obj, struct in_memory_stream, core );
    content_release( impl->content );
    free( impl );
}
static const struct winrt_flat_face_entry in_memory_stream_faces[] =
{
    { &IID_IRandomAccessStream, offsetof( struct in_memory_stream, IRandomAccessStream_iface ) },
    { &IID_IRandomAccessStreamWithContentType, offsetof( struct in_memory_stream, IRandomAccessStreamWithContentType_iface ) },
    { &IID_IInputStream, offsetof( struct in_memory_stream, IInputStream_iface ) },
    { &IID_IOutputStream, offsetof( struct in_memory_stream, IOutputStream_iface ) },
    { &IID_IContentTypeProvider, offsetof( struct in_memory_stream, IContentTypeProvider_iface ) },
    { &IID_IClosable, offsetof( struct in_memory_stream, IClosable_iface ) },
};
static const GUID *const in_memory_stream_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type in_memory_stream_type =
{
    "Windows.Storage.Streams.InMemoryRandomAccessStream",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, in_memory_stream_destroy,
    in_memory_stream_reject_iids, ARRAY_SIZE( in_memory_stream_reject_iids ),
    in_memory_stream_faces, ARRAY_SIZE( in_memory_stream_faces ),
};

static inline struct in_memory_stream *impl_from_IRandomAccessStream( IRandomAccessStream *iface )
{
    return CONTAINING_RECORD( iface, struct in_memory_stream, IRandomAccessStream_iface );
}

/* Win11 (26100) C++/WinRT projection streams the IRandomAccessStream face itself:
 * slot 21 ReadAsync(buffer, position, count, &op), slot 30 ReadAsync(buffer, &op),
 * slot 32 GetResults(&result). WPM's HTTP body pump calls these directly. */
static HRESULT in_memory_stream_read_at( struct in_memory_stream *impl, IBuffer *buffer,
                                         UINT64 pos, UINT32 count,
                                         IAsyncOperationWithProgress_IBuffer_UINT32 **operation )
{
    IBufferByteAccess *access = NULL;
    BYTE *dest = NULL;
    UINT32 cap = 0, to_read = 0;
    HRESULT hr;

    if (!buffer || !operation) return E_POINTER;
    *operation = NULL;
    if (impl->closed) return RO_E_CLOSED;
    IBuffer_get_Capacity( buffer, &cap );

    EnterCriticalSection( &impl->content->cs );
    if (pos < impl->content->size)
    {
        UINT64 avail = impl->content->size - pos;
        to_read = (avail < count) ? (UINT32)avail : count;
        if (to_read > cap) to_read = cap;
        if (to_read && SUCCEEDED(hr = IBuffer_QueryInterface( buffer, &IID_IBufferByteAccess, (void **)&access )))
        {
            if (SUCCEEDED( IBufferByteAccess_Buffer( access, &dest )) && dest)
                memcpy( dest, impl->content->buffer + pos, to_read );
            IBufferByteAccess_Release( access );
        }
        impl->position = pos + to_read;
    }
    IBuffer_put_Length( buffer, to_read );
    LeaveCriticalSection( &impl->content->cs );

    return async_operation_progress_buffer_create( buffer, operation );
}

static HRESULT WINAPI in_memory_stream_ReadAsync( IRandomAccessStream *iface, IBuffer *buffer,
                                                  IAsyncOperationWithProgress_IBuffer_UINT32 **operation )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStream( iface );
    UINT32 cap = 0;

    if (buffer) IBuffer_get_Capacity( buffer, &cap );
    PTRACE( "stream_ReadAsync impl %p cap %u pos %llu size %llu\n", impl, cap,
            impl->position, impl->content->size );
    return in_memory_stream_read_at( impl, buffer, impl->position, cap, operation );
}

/* Win11 projection slot 21: ReadAsync(op**, IBuffer* dest, UINT32 count) —
 * sequential continuation of slot 30 from the stream position. */
static HRESULT WINAPI in_memory_stream_ReadAsyncAt( IRandomAccessStream *iface,
                                                    IAsyncOperationWithProgress_IBuffer_UINT32 **operation,
                                                    IBuffer *buffer, UINT32 count )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStream( iface );

    PTRACE( "stream_ReadAsyncAt impl %p count %u pos %llu size %llu\n", impl, count,
            impl->position, impl->content->size );
    return in_memory_stream_read_at( impl, buffer, impl->position, count, operation );
}

static HRESULT WINAPI in_memory_stream_StreamGetResults( IRandomAccessStream *iface, void **result )
{
    if (result) *result = NULL;
    return S_OK;
}

static HRESULT WINAPI in_memory_stream_QueryInterface( IRandomAccessStream *iface, REFIID iid, void **out )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStream( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI in_memory_stream_AddRef( IRandomAccessStream *iface )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStream( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI in_memory_stream_Release( IRandomAccessStream *iface )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStream( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI in_memory_stream_GetIids( IRandomAccessStream *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &in_memory_stream_type, iid_count, iids );
}

static HRESULT WINAPI in_memory_stream_GetRuntimeClassName( IRandomAccessStream *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.Streams.InMemoryRandomAccessStream", 50, class_name );
}

static HRESULT WINAPI in_memory_stream_GetTrustLevel( IRandomAccessStream *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT in_memory_stream_clone_at( struct in_memory_stream *impl, UINT64 position,
                                          struct in_memory_stream **out )
{
    IRandomAccessStream *stream;
    struct in_memory_stream *clone;
    HRESULT hr;

    if (FAILED(hr = in_memory_stream_create( &stream )))
        return hr;

    clone = impl_from_IRandomAccessStream( stream );
    EnterCriticalSection( &impl->content->cs );
    content_release( clone->content );
    clone->content = content_addref( impl->content );
    clone->position = position;
    clone->read_only = impl->read_only;
    LeaveCriticalSection( &impl->content->cs );
    *out = clone;
    return S_OK;
}

static HRESULT WINAPI in_memory_stream_get_Size( IRandomAccessStream *iface, UINT64 *value )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStream( iface );
    if (!value) return E_POINTER;
    if (impl->closed) return RO_E_CLOSED;
    EnterCriticalSection( &impl->content->cs );
    *value = impl->content->size;
    LeaveCriticalSection( &impl->content->cs );
    PTRACE( "get_Size impl %p size %llu\n", impl, *value );
    return S_OK;
}

static HRESULT WINAPI in_memory_stream_put_Size( IRandomAccessStream *iface, UINT64 value )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStream( iface );

    if (impl->closed) return RO_E_CLOSED;
    if (impl->read_only) return E_ACCESSDENIED;

    EnterCriticalSection( &impl->content->cs );
    if (value > impl->content->capacity)
    {
        BYTE *new_buf = realloc( impl->content->buffer, value );
        if (!new_buf)
        {
            LeaveCriticalSection( &impl->content->cs );
            return E_OUTOFMEMORY;
        }
        memset( new_buf + impl->content->capacity, 0, value - impl->content->capacity );
        impl->content->buffer = new_buf;
        impl->content->capacity = value;
    }
    if (value > impl->content->size)
        memset( impl->content->buffer + impl->content->size, 0, value - impl->content->size );
    impl->content->size = value;
    impl->content->dirty = TRUE;
    if (impl->position > impl->content->size)
        impl->position = impl->content->size;
    LeaveCriticalSection( &impl->content->cs );
    return S_OK;
}

static HRESULT WINAPI in_memory_stream_GetInputStreamAt( IRandomAccessStream *iface, UINT64 position,
                                                         IInputStream **stream )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStream( iface );
    struct in_memory_stream *clone;
    HRESULT hr;

    if (!stream) return E_POINTER;
    *stream = NULL;
    if (impl->closed) return RO_E_CLOSED;

    PTRACE( "GetInputStreamAt impl %p pos %llu size %llu\n", impl, position, impl->content->size );
    if (FAILED(hr = in_memory_stream_clone_at( impl, position, &clone )))
        return hr;

    *stream = &clone->IInputStream_iface;
    return S_OK;
}

static HRESULT WINAPI in_memory_stream_GetOutputStreamAt( IRandomAccessStream *iface, UINT64 position,
                                                          IOutputStream **stream )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStream( iface );
    struct in_memory_stream *clone;
    HRESULT hr;

    if (!stream) return E_POINTER;
    *stream = NULL;
    if (impl->closed) return RO_E_CLOSED;
    if (impl->read_only) return E_ACCESSDENIED;

    if (FAILED(hr = in_memory_stream_clone_at( impl, position, &clone )))
        return hr;

    *stream = &clone->IOutputStream_iface;
    return S_OK;
}

static HRESULT WINAPI in_memory_stream_get_Position( IRandomAccessStream *iface, UINT64 *value )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStream( iface );
    if (!value) return E_POINTER;
    if (impl->closed) return RO_E_CLOSED;
    EnterCriticalSection( &impl->content->cs );
    *value = impl->position;
    LeaveCriticalSection( &impl->content->cs );
    return S_OK;
}

static HRESULT WINAPI in_memory_stream_Seek( IRandomAccessStream *iface, UINT64 position )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStream( iface );
    if (impl->closed) return RO_E_CLOSED;
    PTRACE( "Seek impl %p pos %llu size %llu\n", impl, position, impl->content->size );
    EnterCriticalSection( &impl->content->cs );
    impl->position = position;
    LeaveCriticalSection( &impl->content->cs );
    return S_OK;
}

static HRESULT WINAPI in_memory_stream_CloneStream( IRandomAccessStream *iface, IRandomAccessStream **stream )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStream( iface );
    struct in_memory_stream *clone;
    HRESULT hr;

    if (!stream) return E_POINTER;
    *stream = NULL;
    if (impl->closed) return RO_E_CLOSED;

    /* Windows semantics: the clone shares the source content (writes to one are visible
     * to the other) and starts with its own independent position at the start. */
    if (FAILED(hr = in_memory_stream_clone_at( impl, 0, &clone )))
        return hr;

    *stream = &clone->IRandomAccessStream_iface;
    return S_OK;
}

static HRESULT WINAPI in_memory_stream_get_CanRead( IRandomAccessStream *iface, boolean *value )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStream( iface );
    if (!value) return E_POINTER;
    *value = !impl->closed;
    return S_OK;
}

static HRESULT WINAPI in_memory_stream_get_CanWrite( IRandomAccessStream *iface, boolean *value )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStream( iface );
    if (!value) return E_POINTER;
    *value = !impl->closed && !impl->read_only;
    return S_OK;
}

static const void *in_memory_stream_vtbl[] =
{
    in_memory_stream_QueryInterface,      /* 0 */
    in_memory_stream_AddRef,
    in_memory_stream_Release,
    in_memory_stream_GetIids,
    in_memory_stream_GetRuntimeClassName,
    in_memory_stream_GetTrustLevel,
    in_memory_stream_get_Size,            /* 6 */
    in_memory_stream_put_Size,
    in_memory_stream_GetInputStreamAt,
    in_memory_stream_GetOutputStreamAt,
    in_memory_stream_get_Position,        /* 10 */
    in_memory_stream_Seek,
    in_memory_stream_CloneStream,
    in_memory_stream_get_CanRead,
    in_memory_stream_get_CanWrite,        /* 14 */
    in_memory_stream_QueryInterface,      /* 15-20 projection fillers */
    in_memory_stream_QueryInterface,
    in_memory_stream_QueryInterface,
    in_memory_stream_QueryInterface,
    in_memory_stream_QueryInterface,
    in_memory_stream_QueryInterface,
    in_memory_stream_QueryInterface,      /* 21-29 projection fillers */
    in_memory_stream_QueryInterface,
    in_memory_stream_QueryInterface,
    in_memory_stream_QueryInterface,
    in_memory_stream_QueryInterface,
    in_memory_stream_QueryInterface,
    in_memory_stream_QueryInterface,
    in_memory_stream_QueryInterface,
    in_memory_stream_ReadAsync,           /* 30 ReadAsync(buffer) */
    in_memory_stream_ReadAsyncAt,         /* 31 ReadAsyncAt(op**, buffer, count) */
    in_memory_stream_StreamGetResults,    /* 32 GetResults */
    in_memory_stream_StreamGetResults,    /* 33 */
    in_memory_stream_StreamGetResults,    /* 34 */
    in_memory_stream_StreamGetResults,    /* 35 */
    in_memory_stream_StreamGetResults,    /* 36 */
    in_memory_stream_QueryInterface,      /* 37-39 */
    in_memory_stream_QueryInterface,
    in_memory_stream_QueryInterface,
};

/* IInputStream for InMemoryRandomAccessStream */
DEFINE_IINSPECTABLE( in_memory_stream_input, IInputStream, struct in_memory_stream, IRandomAccessStream_iface )

static HRESULT WINAPI in_memory_stream_input_ReadAsync( IInputStream *iface, IBuffer *buffer, UINT32 count,
                                                        InputStreamOptions options,
                                                        IAsyncOperationWithProgress_IBuffer_UINT32 **operation )
{
    struct in_memory_stream *impl = impl_from_IInputStream( iface );
    IBufferByteAccess *access = NULL;
    BYTE *dest = NULL;
    UINT32 cap = 0, to_read = 0;
    HRESULT hr;

    if (!buffer || !operation) return E_POINTER;
    *operation = NULL;
    if (impl->closed) return RO_E_CLOSED;

    PTRACE( "input_ReadAsync impl %p count %u pos %llu size %llu\n", impl, count,
            impl->position, impl->content->size );

    IBuffer_get_Capacity( buffer, &cap );

    EnterCriticalSection( &impl->content->cs );
    if (impl->position < impl->content->size)
    {
        UINT64 avail = impl->content->size - impl->position;
        to_read = (avail < count) ? (UINT32)avail : count;
        if (to_read > cap) to_read = cap;
        if (to_read && SUCCEEDED(hr = IBuffer_QueryInterface( buffer, &IID_IBufferByteAccess, (void **)&access )))
        {
            if (SUCCEEDED(IBufferByteAccess_Buffer( access, &dest )) && dest)
                memcpy( dest, impl->content->buffer + impl->position, to_read );
            IBufferByteAccess_Release( access );
        }
        impl->position += to_read;
    }
    IBuffer_put_Length( buffer, to_read );
    LeaveCriticalSection( &impl->content->cs );

    return async_operation_progress_buffer_create( buffer, operation );
}

static const struct IInputStreamVtbl in_memory_stream_input_vtbl =
{
    in_memory_stream_input_QueryInterface,
    in_memory_stream_input_AddRef,
    in_memory_stream_input_Release,
    in_memory_stream_input_GetIids,
    in_memory_stream_input_GetRuntimeClassName,
    in_memory_stream_input_GetTrustLevel,
    in_memory_stream_input_ReadAsync,
};

/* IOutputStream for InMemoryRandomAccessStream */
DEFINE_IINSPECTABLE( in_memory_stream_output, IOutputStream, struct in_memory_stream, IRandomAccessStream_iface )

static HRESULT in_memory_stream_write_raw( struct in_memory_stream *impl, const BYTE *src, UINT32 len )
{
    if (impl->closed) return RO_E_CLOSED;
    if (impl->read_only) return E_ACCESSDENIED;

    EnterCriticalSection( &impl->content->cs );
    if (len)
    {
        UINT64 needed;

        if (len > UINT64_MAX - impl->position)
        {
            LeaveCriticalSection( &impl->content->cs );
            return E_OUTOFMEMORY;
        }
        needed = impl->position + len;
        if (needed > impl->content->capacity)
        {
            UINT64 new_cap = max( impl->content->capacity * 2, needed + 1024 );
            BYTE *new_buf;

            if (new_cap < needed) new_cap = needed;
            if (!(new_buf = realloc( impl->content->buffer, new_cap )))
            {
                LeaveCriticalSection( &impl->content->cs );
                return E_OUTOFMEMORY;
            }
            impl->content->buffer = new_buf;
            impl->content->capacity = new_cap;
        }
        if (impl->position > impl->content->size)
            memset( impl->content->buffer + impl->content->size, 0, impl->position - impl->content->size );
        memcpy( impl->content->buffer + impl->position, src, len );
        impl->position += len;
        if (impl->position > impl->content->size)
            impl->content->size = impl->position;
        impl->content->dirty = TRUE;
    }
    LeaveCriticalSection( &impl->content->cs );
    return S_OK;
}

static HRESULT WINAPI in_memory_stream_output_WriteAsync( IOutputStream *iface, IBuffer *buffer,
                                                          IAsyncOperationWithProgress_UINT32_UINT32 **operation )
{
    struct in_memory_stream *impl = impl_from_IOutputStream( iface );
    IBufferByteAccess *access = NULL;
    BYTE *src = NULL;
    UINT32 len = 0;
    HRESULT hr;

    if (!buffer || !operation) return E_POINTER;
    *operation = NULL;
    if (impl->closed) return RO_E_CLOSED;
    if (impl->read_only) return E_ACCESSDENIED;

    IBuffer_get_Length( buffer, &len );
    PTRACE( "output_WriteAsync impl %p len %u pos %llu\n", impl, len, impl->position );

    if (len)
    {
        if (FAILED(hr = IBuffer_QueryInterface( buffer, &IID_IBufferByteAccess, (void **)&access )))
            return hr;
        hr = IBufferByteAccess_Buffer( access, &src );
        IBufferByteAccess_Release( access );
        if (FAILED(hr)) return hr;
        if (FAILED(hr = in_memory_stream_write_raw( impl, src, len )))
            return hr;
    }

    return async_operation_progress_uint32_create( len, operation );
}

static HRESULT WINAPI in_memory_stream_output_FlushAsync( IOutputStream *iface, IAsyncOperation_boolean **operation )
{
    struct in_memory_stream *impl = impl_from_IOutputStream( iface );

    HRESULT hr;

    if (!operation) return E_POINTER;
    *operation = NULL;
    if (impl->closed) return RO_E_CLOSED;

    EnterCriticalSection( &impl->content->cs );
    hr = content_flush_to_file( impl->content );
    LeaveCriticalSection( &impl->content->cs );
    if (FAILED(hr)) return hr;

    return async_operation_boolean_create( L"Windows.Foundation.IAsyncOperation`1<Boolean>", TRUE, operation );
}

static const struct IOutputStreamVtbl in_memory_stream_output_vtbl =
{
    in_memory_stream_output_QueryInterface,
    in_memory_stream_output_AddRef,
    in_memory_stream_output_Release,
    in_memory_stream_output_GetIids,
    in_memory_stream_output_GetRuntimeClassName,
    in_memory_stream_output_GetTrustLevel,
    in_memory_stream_output_WriteAsync,
    in_memory_stream_output_FlushAsync,
};

/* IContentTypeProvider for InMemoryRandomAccessStream */
DEFINE_IINSPECTABLE( in_memory_stream_content_type, IContentTypeProvider, struct in_memory_stream, IRandomAccessStream_iface )

static HRESULT WINAPI in_memory_stream_content_type_get_ContentType( IContentTypeProvider *iface, HSTRING *value )
{
    struct in_memory_stream *impl = impl_from_IContentTypeProvider( iface );
    if (!value) return E_POINTER;
    return WindowsCreateString( impl->content->content_type, wcslen( impl->content->content_type ), value );
}

static const struct IContentTypeProviderVtbl in_memory_stream_content_type_vtbl =
{
    in_memory_stream_content_type_QueryInterface,
    in_memory_stream_content_type_AddRef,
    in_memory_stream_content_type_Release,
    in_memory_stream_content_type_GetIids,
    in_memory_stream_content_type_GetRuntimeClassName,
    in_memory_stream_content_type_GetTrustLevel,
    in_memory_stream_content_type_get_ContentType,
};

/* IClosable for InMemoryRandomAccessStream */
DEFINE_IINSPECTABLE_( in_memory_stream_closable, IClosable, struct in_memory_stream, impl_from_IClosable_Stream, IClosable_iface, &impl->IRandomAccessStream_iface )

static HRESULT WINAPI in_memory_stream_closable_Close( IClosable *iface )
{
    struct in_memory_stream *impl = impl_from_IClosable_Stream( iface );
    HRESULT hr;

    EnterCriticalSection( &impl->content->cs );
    hr = content_flush_to_file( impl->content );
    impl->closed = TRUE;
    impl->position = 0;
    LeaveCriticalSection( &impl->content->cs );
    return hr;
}

/* IRandomAccessStreamWithContentType for InMemoryRandomAccessStream. Shares the
 * IRandomAccessStream vtable slots 0..14 (see struct in_memory_stream_wct_vtbl);
 * only get_ContentType is interface specific. */
static inline struct in_memory_stream *impl_from_IRandomAccessStreamWithContentType(
        IRandomAccessStreamWithContentType *iface )
{
    return CONTAINING_RECORD( iface, struct in_memory_stream, IRandomAccessStreamWithContentType_iface );
}

static HRESULT WINAPI in_memory_stream_wct_get_ContentType( IRandomAccessStreamWithContentType *iface, HSTRING *value )
{
    struct in_memory_stream *impl = impl_from_IRandomAccessStreamWithContentType( iface );
    if (!value) return E_POINTER;
    return WindowsCreateString( impl->content->content_type, wcslen( impl->content->content_type ), value );
}

#define WCT_IMPL struct in_memory_stream *impl = impl_from_IRandomAccessStreamWithContentType( iface )
#define WCT_RAS( fn, ... ) (fn)( &impl->IRandomAccessStream_iface, ##__VA_ARGS__ )

static HRESULT WINAPI in_memory_stream_wct_QueryInterface( IRandomAccessStreamWithContentType *iface, REFIID iid, void **out )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_QueryInterface, iid, out );
}
static ULONG WINAPI in_memory_stream_wct_AddRef( IRandomAccessStreamWithContentType *iface )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_AddRef );
}
static ULONG WINAPI in_memory_stream_wct_Release( IRandomAccessStreamWithContentType *iface )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_Release );
}
static HRESULT WINAPI in_memory_stream_wct_GetIids( IRandomAccessStreamWithContentType *iface, ULONG *count, IID **iids )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_GetIids, count, iids );
}
static HRESULT WINAPI in_memory_stream_wct_GetRuntimeClassName( IRandomAccessStreamWithContentType *iface, HSTRING *name )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_GetRuntimeClassName, name );
}
static HRESULT WINAPI in_memory_stream_wct_GetTrustLevel( IRandomAccessStreamWithContentType *iface, TrustLevel *level )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_GetTrustLevel, level );
}
static HRESULT WINAPI in_memory_stream_wct_get_Size( IRandomAccessStreamWithContentType *iface, UINT64 *value )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_get_Size, value );
}
static HRESULT WINAPI in_memory_stream_wct_put_Size( IRandomAccessStreamWithContentType *iface, UINT64 value )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_put_Size, value );
}
static HRESULT WINAPI in_memory_stream_wct_GetInputStreamAt( IRandomAccessStreamWithContentType *iface,
                                                             UINT64 position, IInputStream **stream )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_GetInputStreamAt, position, stream );
}
static HRESULT WINAPI in_memory_stream_wct_GetOutputStreamAt( IRandomAccessStreamWithContentType *iface,
                                                              UINT64 position, IOutputStream **stream )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_GetOutputStreamAt, position, stream );
}
static HRESULT WINAPI in_memory_stream_wct_get_Position( IRandomAccessStreamWithContentType *iface, UINT64 *value )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_get_Position, value );
}
static HRESULT WINAPI in_memory_stream_wct_Seek( IRandomAccessStreamWithContentType *iface, UINT64 position )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_Seek, position );
}
static HRESULT WINAPI in_memory_stream_wct_CloneStream( IRandomAccessStreamWithContentType *iface,
                                                        IRandomAccessStream **stream )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_CloneStream, stream );
}
static HRESULT WINAPI in_memory_stream_wct_get_CanRead( IRandomAccessStreamWithContentType *iface, boolean *value )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_get_CanRead, value );
}
static HRESULT WINAPI in_memory_stream_wct_get_CanWrite( IRandomAccessStreamWithContentType *iface, boolean *value )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_get_CanWrite, value );
}
static HRESULT WINAPI in_memory_stream_wct_ReadAsync( IRandomAccessStreamWithContentType *iface, IBuffer *buffer,
                                                      IAsyncOperationWithProgress_IBuffer_UINT32 **operation )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_ReadAsync, buffer, operation );
}
static HRESULT WINAPI in_memory_stream_wct_ReadAsyncAt( IRandomAccessStreamWithContentType *iface,
                                                        IAsyncOperationWithProgress_IBuffer_UINT32 **operation,
                                                        IBuffer *buffer, UINT32 count )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_ReadAsyncAt, operation, buffer, count );
}
static HRESULT WINAPI in_memory_stream_wct_GetResults( IRandomAccessStreamWithContentType *iface, void **result )
{
    WCT_IMPL; return WCT_RAS( in_memory_stream_StreamGetResults, result );
}

static const void *in_memory_stream_wct_vtbl[] =
{
    in_memory_stream_wct_QueryInterface,  /* 0 */
    in_memory_stream_wct_AddRef,
    in_memory_stream_wct_Release,
    in_memory_stream_wct_GetIids,
    in_memory_stream_wct_GetRuntimeClassName,
    in_memory_stream_wct_GetTrustLevel,
    in_memory_stream_wct_get_Size,        /* 6 */
    in_memory_stream_wct_put_Size,
    in_memory_stream_wct_GetInputStreamAt,
    in_memory_stream_wct_GetOutputStreamAt,
    in_memory_stream_wct_get_Position,    /* 10 */
    in_memory_stream_wct_Seek,
    in_memory_stream_wct_CloneStream,
    in_memory_stream_wct_get_CanRead,
    in_memory_stream_wct_get_CanWrite,
    in_memory_stream_wct_get_ContentType, /* 15 */
    in_memory_stream_wct_QueryInterface,  /* 16-20 projection fillers */
    in_memory_stream_wct_QueryInterface,
    in_memory_stream_wct_QueryInterface,
    in_memory_stream_wct_QueryInterface,
    in_memory_stream_wct_QueryInterface,
    in_memory_stream_wct_QueryInterface,  /* 21-29 projection fillers */
    in_memory_stream_wct_QueryInterface,
    in_memory_stream_wct_QueryInterface,
    in_memory_stream_wct_QueryInterface,
    in_memory_stream_wct_QueryInterface,
    in_memory_stream_wct_QueryInterface,
    in_memory_stream_wct_QueryInterface,
    in_memory_stream_wct_QueryInterface,
    in_memory_stream_wct_ReadAsync,       /* 30 ReadAsync(buffer) */
    in_memory_stream_wct_ReadAsyncAt,     /* 31 ReadAsyncAt(op**, buffer, count) */
    in_memory_stream_wct_GetResults,      /* 32 GetResults */
    in_memory_stream_wct_GetResults,      /* 33 */
    in_memory_stream_wct_GetResults,      /* 34 */
    in_memory_stream_wct_GetResults,      /* 35 */
    in_memory_stream_wct_GetResults,      /* 36 */
    in_memory_stream_wct_QueryInterface,  /* 37-39 */
    in_memory_stream_wct_QueryInterface,
    in_memory_stream_wct_QueryInterface,
};

static const struct IClosableVtbl in_memory_stream_closable_vtbl =
{
    in_memory_stream_closable_QueryInterface,
    in_memory_stream_closable_AddRef,
    in_memory_stream_closable_Release,
    in_memory_stream_closable_GetIids,
    in_memory_stream_closable_GetRuntimeClassName,
    in_memory_stream_closable_GetTrustLevel,
    in_memory_stream_closable_Close,
};

HRESULT in_memory_stream_create( IRandomAccessStream **out )
{
    struct in_memory_stream *impl;

    if (!out) return E_POINTER;
    *out = NULL;

    if (!(impl = calloc( 1, sizeof(*impl) )))
        return E_OUTOFMEMORY;

    impl->IRandomAccessStream_iface.lpVtbl =
            (CONST_VTBL struct IRandomAccessStreamVtbl *)in_memory_stream_vtbl;
    impl->IRandomAccessStreamWithContentType_iface.lpVtbl =
            (CONST_VTBL struct IRandomAccessStreamWithContentTypeVtbl *)in_memory_stream_wct_vtbl;
    impl->IInputStream_iface.lpVtbl = &in_memory_stream_input_vtbl;
    impl->IOutputStream_iface.lpVtbl = &in_memory_stream_output_vtbl;
    impl->IContentTypeProvider_iface.lpVtbl = &in_memory_stream_content_type_vtbl;
    impl->IClosable_iface.lpVtbl = &in_memory_stream_closable_vtbl;
    winrt_obj_init_flat( &impl->core, &in_memory_stream_type, &impl->IRandomAccessStream_iface );
    if (!(impl->content = content_create()))
    {
        free( impl );
        return E_OUTOFMEMORY;
    }

    *out = &impl->IRandomAccessStream_iface;
    return S_OK;
}

static const WCHAR *content_type_for_path( const WCHAR *path )
{
    static const struct
    {
        const WCHAR *ext;
        const WCHAR *mime;
    } map[] =
    {
        { L".txt",  L"text/plain" },
        { L".json", L"application/json" },
        { L".xml",  L"application/xml" },
        { L".html", L"text/html" },
        { L".htm",  L"text/html" },
        { L".js",   L"application/javascript" },
        { L".css",  L"text/css" },
        { L".png",  L"image/png" },
        { L".jpg",  L"image/jpeg" },
        { L".jpeg", L"image/jpeg" },
        { L".gif",  L"image/gif" },
        { L".webp", L"image/webp" },
        { L".svg",  L"image/svg+xml" },
        { L".pdf",  L"application/pdf" },
    };
    const WCHAR *dot;
    size_t i;

    if (!path || !(dot = wcsrchr( path, '.' ))) return L"application/octet-stream";

    for (i = 0; i < ARRAY_SIZE(map); i++)
        if (!wcsicmp( dot, map[i].ext )) return map[i].mime;

    return L"application/octet-stream";
}

HRESULT in_memory_stream_create_from_file( const WCHAR *path, BOOL read_only, IRandomAccessStream **out )
{
    struct in_memory_stream *impl;
    BYTE *bytes = NULL;
    DWORD size = 0;
    HRESULT hr;

    if (FAILED(hr = in_memory_stream_create( out )))
        return hr;

    impl = impl_from_IRandomAccessStream( *out );
    if (FAILED(hr = read_file_bytes( path, &bytes, &size )))
    {
        IRandomAccessStream_Release( *out );
        *out = NULL;
        return hr;
    }

    impl->content->buffer = bytes;
    impl->content->size = size;
    impl->content->capacity = size;
    impl->position = 0;
    impl->read_only = read_only;
    if (path)
    {
        lstrcpynW( impl->content->backing_path, path, ARRAY_SIZE(impl->content->backing_path) );
        lstrcpynW( impl->content->content_type, content_type_for_path( path ), ARRAY_SIZE(impl->content->content_type) );
    }

    return S_OK;
}

/* InMemoryRandomAccessStream Factory */
struct in_memory_stream_factory_statics
{
    IActivationFactory IActivationFactory_iface;
    IRandomAccessStream IRandomAccessStream_iface;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry in_memory_stream_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct in_memory_stream_factory_statics, IActivationFactory_iface ) },
    { &IID_IRandomAccessStream, offsetof( struct in_memory_stream_factory_statics, IRandomAccessStream_iface ) },
};
static const GUID *const in_memory_stream_factory_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type in_memory_stream_factory_type =
{
    "Windows.Storage.Streams.InMemoryRandomAccessStream",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL,
    in_memory_stream_factory_reject_iids, ARRAY_SIZE( in_memory_stream_factory_reject_iids ),
    in_memory_stream_factory_faces, ARRAY_SIZE( in_memory_stream_factory_faces ),
};

static inline struct in_memory_stream_factory_statics *impl_from_IActivationFactory_InMemoryStream( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct in_memory_stream_factory_statics, IActivationFactory_iface );
}

static HRESULT WINAPI in_memory_stream_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct in_memory_stream_factory_statics *impl = impl_from_IActivationFactory_InMemoryStream( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI in_memory_stream_factory_AddRef( IActivationFactory *iface )
{
    struct in_memory_stream_factory_statics *impl = impl_from_IActivationFactory_InMemoryStream( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI in_memory_stream_factory_Release( IActivationFactory *iface )
{
    struct in_memory_stream_factory_statics *impl = impl_from_IActivationFactory_InMemoryStream( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI in_memory_stream_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &in_memory_stream_factory_type, iid_count, iids );
}

static HRESULT WINAPI in_memory_stream_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.Streams.InMemoryRandomAccessStream", 50, class_name );
}

static HRESULT WINAPI in_memory_stream_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI in_memory_stream_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    IRandomAccessStream *stream = NULL;
    HRESULT hr;

    if (!instance) return E_POINTER;
    if (FAILED(hr = in_memory_stream_create( &stream )))
        return hr;

    *instance = (IInspectable *)stream;
    return S_OK;
}

static const struct IActivationFactoryVtbl in_memory_stream_factory_vtbl =
{
    in_memory_stream_factory_QueryInterface,
    in_memory_stream_factory_AddRef,
    in_memory_stream_factory_Release,
    in_memory_stream_factory_GetIids,
    in_memory_stream_factory_GetRuntimeClassName,
    in_memory_stream_factory_GetTrustLevel,
    in_memory_stream_factory_ActivateInstance,
};


/* Windows aggregates the class default interface (IRandomAccessStream) on the factory object;
 * the factory is not an instance: method calls fail. */
DEFINE_IINSPECTABLE_( ims_def, IRandomAccessStream, struct in_memory_stream_factory_statics, impl_from_IRandomAccessStream_ims_def,
                      IRandomAccessStream_iface, &impl->IActivationFactory_iface )

static HRESULT WINAPI ims_def_get_Size( IRandomAccessStream *iface, UINT64 *value ) { return E_FAIL; }
static HRESULT WINAPI ims_def_put_Size( IRandomAccessStream *iface, UINT64 value ) { return E_FAIL; }
static HRESULT WINAPI ims_def_GetInputStreamAt( IRandomAccessStream *iface, UINT64 position, IInputStream **stream ) { return E_FAIL; }
static HRESULT WINAPI ims_def_GetOutputStreamAt( IRandomAccessStream *iface, UINT64 position, IOutputStream **stream ) { return E_FAIL; }
static HRESULT WINAPI ims_def_get_Position( IRandomAccessStream *iface, UINT64 *value ) { return E_FAIL; }
static HRESULT WINAPI ims_def_Seek( IRandomAccessStream *iface, UINT64 position ) { return E_FAIL; }
static HRESULT WINAPI ims_def_CloneStream( IRandomAccessStream *iface, IRandomAccessStream **stream ) { return E_FAIL; }
static HRESULT WINAPI ims_def_get_CanRead( IRandomAccessStream *iface, boolean *value ) { return E_FAIL; }
static HRESULT WINAPI ims_def_get_CanWrite( IRandomAccessStream *iface, boolean *value ) { return E_FAIL; }

static const struct IRandomAccessStreamVtbl ims_def_v =
{
    ims_def_QueryInterface,
    ims_def_AddRef,
    ims_def_Release,
    ims_def_GetIids,
    ims_def_GetRuntimeClassName,
    ims_def_GetTrustLevel,
    ims_def_get_Size,
    ims_def_put_Size,
    ims_def_GetInputStreamAt,
    ims_def_GetOutputStreamAt,
    ims_def_get_Position,
    ims_def_Seek,
    ims_def_CloneStream,
    ims_def_get_CanRead,
    ims_def_get_CanWrite,
};

static struct in_memory_stream_factory_statics in_memory_stream_factory_obj =
{
    {&in_memory_stream_factory_vtbl},
    {&ims_def_v},
};

IActivationFactory *in_memory_random_access_stream_factory = &in_memory_stream_factory_obj.IActivationFactory_iface;

/* -------------------------------------------------------------------------- */
/* DataReader Implementation                                                  */
/* -------------------------------------------------------------------------- */

struct data_reader
{
    IDataReader IDataReader_iface;
    IClosable IClosable_iface;
    struct winrt_obj core;

    CRITICAL_SECTION cs;
    IInputStream *input_stream;
    struct buffer *scratch_buf;
    BYTE *buffer;
    UINT32 capacity;
    UINT32 length;
    UINT32 position;
    UnicodeEncoding encoding;
    ByteOrder byte_order;
    InputStreamOptions options;
    BOOL closed;
};

static void WINAPI data_reader_destroy( struct winrt_obj *obj )
{
    struct data_reader *impl = CONTAINING_RECORD( obj, struct data_reader, core );

    if (impl->input_stream)
        IInputStream_Release( impl->input_stream );
    if (impl->scratch_buf)
        IBuffer_Release( &impl->scratch_buf->IBuffer_iface );
    DeleteCriticalSection( &impl->cs );
    free( impl->buffer );
    free( impl );
}
static const struct winrt_flat_face_entry data_reader_faces[] =
{
    { &IID_IDataReader, offsetof( struct data_reader, IDataReader_iface ) },
    { &IID_IClosable, offsetof( struct data_reader, IClosable_iface ) },
};
static const GUID *const data_reader_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type data_reader_type =
{
    "Windows.Storage.Streams.DataReader",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, data_reader_destroy,
    data_reader_reject_iids, ARRAY_SIZE( data_reader_reject_iids ),
    data_reader_faces, ARRAY_SIZE( data_reader_faces ),
};

static inline struct data_reader *impl_from_IDataReader( IDataReader *iface )
{
    return CONTAINING_RECORD( iface, struct data_reader, IDataReader_iface );
}

static HRESULT WINAPI data_reader_QueryInterface( IDataReader *iface, REFIID iid, void **out )
{
    struct data_reader *impl = impl_from_IDataReader( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI data_reader_AddRef( IDataReader *iface )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI data_reader_Release( IDataReader *iface )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI data_reader_GetIids( IDataReader *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &data_reader_type, iid_count, iids );
}

static HRESULT WINAPI data_reader_GetRuntimeClassName( IDataReader *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.Streams.DataReader", 34, class_name );
}

static HRESULT WINAPI data_reader_GetTrustLevel( IDataReader *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI data_reader_get_UnconsumedBufferLength( IDataReader *iface, UINT32 *value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    if (!value) return E_POINTER;
    EnterCriticalSection( &impl->cs );
    *value = (impl->position < impl->length) ? (impl->length - impl->position) : 0;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT WINAPI data_reader_get_UnicodeEncoding( IDataReader *iface, UnicodeEncoding *value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    if (!value) return E_POINTER;
    *value = impl->encoding;
    return S_OK;
}

static HRESULT WINAPI data_reader_put_UnicodeEncoding( IDataReader *iface, UnicodeEncoding value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    impl->encoding = value;
    return S_OK;
}

static HRESULT WINAPI data_reader_get_ByteOrder( IDataReader *iface, ByteOrder *value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    if (!value) return E_POINTER;
    *value = impl->byte_order;
    return S_OK;
}

static HRESULT WINAPI data_reader_put_ByteOrder( IDataReader *iface, ByteOrder value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    impl->byte_order = value;
    return S_OK;
}

static HRESULT WINAPI data_reader_get_InputStreamOptions( IDataReader *iface, InputStreamOptions *value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    if (!value) return E_POINTER;
    *value = impl->options;
    return S_OK;
}

static HRESULT WINAPI data_reader_put_InputStreamOptions( IDataReader *iface, InputStreamOptions value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    impl->options = value;
    return S_OK;
}

static HRESULT data_reader_read_raw( struct data_reader *impl, void *dest, UINT32 count )
{
    HRESULT hr = S_OK;
    EnterCriticalSection( &impl->cs );
    if (impl->closed)
    {
        hr = RO_E_CLOSED;
    }
    else if (count > impl->length - impl->position)
    {
        hr = E_BOUNDS;
    }
    else
    {
        if (count) memcpy( dest, impl->buffer + impl->position, count );
        impl->position += count;
        if (impl->position == impl->length)
        {
            impl->position = 0;
            impl->length = 0;
        }
    }
    LeaveCriticalSection( &impl->cs );
    return hr;
}

static HRESULT WINAPI data_reader_ReadByte( IDataReader *iface, BYTE *value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    if (!value) return E_POINTER;
    return data_reader_read_raw( impl, value, 1 );
}

static HRESULT WINAPI data_reader_ReadBytes( IDataReader *iface, UINT32 value_size, BYTE *value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    if (!value && value_size) return E_POINTER;
    return data_reader_read_raw( impl, value, value_size );
}

static HRESULT WINAPI data_reader_ReadBuffer( IDataReader *iface, UINT32 length, IBuffer **buffer )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    IBuffer *buf = NULL;
    IBufferByteAccess *access = NULL;
    BYTE *dest = NULL;
    HRESULT hr;

    if (!buffer) return E_POINTER;

    if (FAILED(hr = buffer_create( length, &buf )))
        return hr;

    if (length)
    {
        if (FAILED(hr = IBuffer_QueryInterface( buf, &IID_IBufferByteAccess, (void **)&access )))
        {
            IBuffer_Release( buf );
            return hr;
        }
        IBufferByteAccess_Buffer( access, &dest );
        IBufferByteAccess_Release( access );

        if (FAILED(hr = data_reader_read_raw( impl, dest, length )))
        {
            IBuffer_Release( buf );
            return hr;
        }
    }
    IBuffer_put_Length( buf, length );
    *buffer = buf;
    return S_OK;
}

static HRESULT WINAPI data_reader_ReadBoolean( IDataReader *iface, boolean *value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    BYTE b = 0;
    HRESULT hr;

    if (!value) return E_POINTER;
    if (SUCCEEDED(hr = data_reader_read_raw( impl, &b, 1 )))
        *value = (b != 0);
    return hr;
}

static HRESULT WINAPI data_reader_ReadGuid( IDataReader *iface, GUID *value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    if (!value) return E_POINTER;
    return data_reader_read_raw( impl, value, sizeof(GUID) );
}

static HRESULT WINAPI data_reader_ReadInt16( IDataReader *iface, INT16 *value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    HRESULT hr;
    if (!value) return E_POINTER;
    hr = data_reader_read_raw( impl, value, sizeof(INT16) );
    if (SUCCEEDED(hr) && impl->byte_order == ByteOrder_BigEndian)
        *value = __builtin_bswap16( *value );
    return hr;
}

static HRESULT WINAPI data_reader_ReadInt32( IDataReader *iface, INT32 *value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    HRESULT hr;
    if (!value) return E_POINTER;
    hr = data_reader_read_raw( impl, value, sizeof(INT32) );
    if (SUCCEEDED(hr) && impl->byte_order == ByteOrder_BigEndian)
        *value = __builtin_bswap32( *value );
    return hr;
}

static HRESULT WINAPI data_reader_ReadInt64( IDataReader *iface, INT64 *value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    HRESULT hr;
    if (!value) return E_POINTER;
    hr = data_reader_read_raw( impl, value, sizeof(INT64) );
    if (SUCCEEDED(hr) && impl->byte_order == ByteOrder_BigEndian)
        *value = __builtin_bswap64( *value );
    return hr;
}

static HRESULT WINAPI data_reader_ReadUInt16( IDataReader *iface, UINT16 *value )
{
    return data_reader_ReadInt16( iface, (INT16 *)value );
}

static HRESULT WINAPI data_reader_ReadUInt32( IDataReader *iface, UINT32 *value )
{
    return data_reader_ReadInt32( iface, (INT32 *)value );
}

static HRESULT WINAPI data_reader_ReadUInt64( IDataReader *iface, UINT64 *value )
{
    return data_reader_ReadInt64( iface, (INT64 *)value );
}

static HRESULT WINAPI data_reader_ReadSingle( IDataReader *iface, FLOAT *value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    if (!value) return E_POINTER;
    return data_reader_read_raw( impl, value, sizeof(FLOAT) );
}

static HRESULT WINAPI data_reader_ReadDouble( IDataReader *iface, DOUBLE *value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    if (!value) return E_POINTER;
    return data_reader_read_raw( impl, value, sizeof(DOUBLE) );
}

static HRESULT WINAPI data_reader_ReadString( IDataReader *iface, UINT32 code_unit_count, HSTRING *value )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    HRESULT hr;

    if (!value) return E_POINTER;

    if (impl->encoding == UnicodeEncoding_Utf8)
    {
        char stack_utf8[256];
        WCHAR stack_wbuf[256];
        SIZE_T utf8_alloc = (SIZE_T)code_unit_count;
        char *utf8;
        int wlen;
        WCHAR *wbuf;
        SIZE_T wbuf_alloc;

        if (utf8_alloc > SIZE_MAX - 1) return E_BOUNDS;
        utf8_alloc += 1;
        utf8 = (code_unit_count < sizeof(stack_utf8)) ? stack_utf8 : malloc( utf8_alloc );
        if (!utf8) return E_OUTOFMEMORY;
        if (FAILED(hr = data_reader_read_raw( impl, utf8, code_unit_count )))
        {
            if (utf8 != stack_utf8) free( utf8 );
            return hr;
        }
        utf8[code_unit_count] = 0;
        wlen = MultiByteToWideChar( CP_UTF8, 0, utf8, code_unit_count, NULL, 0 );
        if (wlen < 0)
        {
            if (utf8 != stack_utf8) free( utf8 );
            return E_BOUNDS;
        }
        if ((SIZE_T)wlen > SIZE_MAX / sizeof(WCHAR) - 1)
        {
            if (utf8 != stack_utf8) free( utf8 );
            return E_OUTOFMEMORY;
        }
        wbuf_alloc = ((SIZE_T)wlen + 1) * sizeof(WCHAR);
        wbuf = (wlen < (int)ARRAY_SIZE(stack_wbuf)) ? stack_wbuf : malloc( wbuf_alloc );
        if (!wbuf)
        {
            if (utf8 != stack_utf8) free( utf8 );
            return E_OUTOFMEMORY;
        }
        MultiByteToWideChar( CP_UTF8, 0, utf8, code_unit_count, wbuf, wlen );
        wbuf[wlen] = 0;
        hr = WindowsCreateString( wbuf, wlen, value );
        if (wbuf != stack_wbuf) free( wbuf );
        if (utf8 != stack_utf8) free( utf8 );
        return hr;
    }
    else
    {
        WCHAR stack_wbuf[128];
        SIZE_T bytes;
        WCHAR *wbuf;

        /* Reject counts whose byte length or NUL-terminated allocation cannot be
         * represented by UINT32/SIZE_T; such a read cannot succeed anyway. */
        if (code_unit_count > (UINT32_MAX - sizeof(WCHAR)) / sizeof(WCHAR))
            return E_BOUNDS;
        bytes = (SIZE_T)code_unit_count * sizeof(WCHAR);
        if (bytes > SIZE_MAX - sizeof(WCHAR)) return E_OUTOFMEMORY;
        wbuf = (code_unit_count < ARRAY_SIZE(stack_wbuf)) ? stack_wbuf
                                                         : malloc( bytes + sizeof(WCHAR) );
        if (!wbuf) return E_OUTOFMEMORY;
        if (FAILED(hr = data_reader_read_raw( impl, wbuf, (UINT32)bytes )))
        {
            if (wbuf != stack_wbuf) free( wbuf );
            return hr;
        }
        wbuf[code_unit_count] = 0;
        hr = WindowsCreateString( wbuf, code_unit_count, value );
        if (wbuf != stack_wbuf) free( wbuf );
        return hr;
    }
}

static HRESULT WINAPI data_reader_ReadDateTime( IDataReader *iface, DateTime *value )
{
    if (!value) return E_POINTER;
    return data_reader_ReadInt64( iface, &value->UniversalTime );
}

static HRESULT WINAPI data_reader_ReadTimeSpan( IDataReader *iface, TimeSpan *value )
{
    if (!value) return E_POINTER;
    return data_reader_ReadInt64( iface, &value->Duration );
}

struct sync_wait_handler
{
    const void *lpVtbl;
    struct winrt_obj core;
    HANDLE event;
};

static void WINAPI sync_wait_handler_destroy( struct winrt_obj *obj )
{
    struct sync_wait_handler *impl = CONTAINING_RECORD( obj, struct sync_wait_handler, core );
    if (impl->event) CloseHandle( impl->event );
    free( impl );
}
static const struct winrt_flat_face_entry sync_wait_handler_faces[] =
{
    { NULL, offsetof( struct sync_wait_handler, lpVtbl ) },
};
/* Completed-handler delegates are IUnknown-derived (QueryInterface/AddRef/
 * Release/Invoke), so keep IInspectable and tracker explicitly refused. */
static const GUID *const sync_wait_handler_reject_iids[] =
{
    &IID_IInspectable,
    &IID_IReferenceTracker_wine,
};
static const struct winrt_type sync_wait_handler_type =
{
    "Windows.Foundation.IAsyncOperationCompletedHandler",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, sync_wait_handler_destroy,
    sync_wait_handler_reject_iids, ARRAY_SIZE( sync_wait_handler_reject_iids ),
    sync_wait_handler_faces, ARRAY_SIZE( sync_wait_handler_faces ),
};

static HRESULT WINAPI sync_wait_handler_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct sync_wait_handler *impl = CONTAINING_RECORD( iface, struct sync_wait_handler, lpVtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI sync_wait_handler_AddRef( void *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct sync_wait_handler, lpVtbl )->core );
}

static ULONG WINAPI sync_wait_handler_Release( void *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct sync_wait_handler, lpVtbl )->core );
}

static HRESULT WINAPI sync_wait_handler_Invoke( void *iface, void *sender, AsyncStatus status )
{
    struct sync_wait_handler *impl = iface;
    if (impl->event) SetEvent( impl->event );
    return S_OK;
}

static const void *sync_wait_handler_vtbl[] =
{
    sync_wait_handler_QueryInterface,
    sync_wait_handler_AddRef,
    sync_wait_handler_Release,
    sync_wait_handler_Invoke,
};

static HRESULT async_op_get_status( IUnknown *op, AsyncStatus *status )
{
    IAsyncInfo *info = NULL;
    HRESULT hr;

    if (!status) return E_POINTER;
    *status = Completed;
    if (FAILED(hr = IUnknown_QueryInterface( op, &IID_IAsyncInfo, (void **)&info )))
        return hr;
    hr = IAsyncInfo_get_Status( info, status );
    IAsyncInfo_Release( info );
    return hr;
}

#define DATA_READER_READ_WAIT_MS 30000

static HRESULT data_reader_ensure_space( struct data_reader *impl, UINT32 extra )
{
    if (impl->position == impl->length)
    {
        impl->position = 0;
        impl->length = 0;
    }
    else if (impl->position > 0 && extra > impl->capacity - impl->length)
    {
        UINT32 unconsumed = impl->length - impl->position;
        memmove( impl->buffer, impl->buffer + impl->position, unconsumed );
        impl->length = unconsumed;
        impl->position = 0;
    }

    if (extra > impl->capacity - impl->length)
    {
        UINT64 needed = (UINT64)impl->length + extra;
        UINT64 new_cap = max( (UINT64)impl->capacity * 2, needed );
        BYTE *new_buf;

        if (needed > UINT32_MAX) return E_OUTOFMEMORY;
        if (new_cap > UINT32_MAX) new_cap = UINT32_MAX;
        if (!(new_buf = realloc( impl->buffer, (SIZE_T)new_cap ))) return E_OUTOFMEMORY;
        impl->buffer = new_buf;
        impl->capacity = (UINT32)new_cap;
    }

    return S_OK;
}

/* Deferred IAsyncOperation<UINT32> for DataReaderLoadOperation when the
 * foreign input stream's ReadAsync is still pending. The caller gets a
 * Pending operation immediately; a waiter thread completes it after a
 * bounded event wait without holding impl->cs or blocking the caller. */
struct data_reader_load_op
{
    IInspectable IInspectable_iface;
    IAsyncInfo IAsyncInfo_iface;
    struct winrt_obj core;
    IID iid;
    const WCHAR *class_name;
    CRITICAL_SECTION cs;
    AsyncStatus status;
    HRESULT hr;
    UINT32 result;
    void *completed_handler;
    BOOL cancel_requested;
    unsigned int id;
};

static inline struct data_reader_load_op *impl_from_IInspectable_LoadOp( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct data_reader_load_op, IInspectable_iface );
}

static inline struct data_reader_load_op *impl_from_IAsyncInfo_LoadOp( IAsyncInfo *iface )
{
    return CONTAINING_RECORD( iface, struct data_reader_load_op, IAsyncInfo_iface );
}

static void WINAPI data_reader_load_op_destroy( struct winrt_obj *obj )
{
    struct data_reader_load_op *impl = CONTAINING_RECORD( obj, struct data_reader_load_op, core );
    if (impl->completed_handler) IUnknown_Release( (IUnknown *)impl->completed_handler );
    DeleteCriticalSection( &impl->cs );
    free( impl );
}
static const struct winrt_flat_face_entry data_reader_load_op_faces[] =
{
    { NULL, offsetof( struct data_reader_load_op, IInspectable_iface ) },
    { &IID_IAsyncInfo, offsetof( struct data_reader_load_op, IAsyncInfo_iface ) },
};
static const struct winrt_type data_reader_load_op_type =
{
    "Windows.Storage.Streams.DataReaderLoadOperation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, data_reader_load_op_destroy, NULL, 0,
    data_reader_load_op_faces, ARRAY_SIZE( data_reader_load_op_faces ),
};
static HRESULT WINAPI data_reader_load_op_dynamic_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct data_reader_load_op *impl = CONTAINING_RECORD( obj, struct data_reader_load_op, core );
    if (IsEqualGUID( iid, &impl->iid ))
    {
        *out = &impl->IInspectable_iface;
        winrt_obj_addref( obj );
        return S_OK;
    }
    if (out) *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI data_reader_load_op_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct data_reader_load_op *impl = impl_from_IInspectable_LoadOp( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI data_reader_load_op_AddRef( IInspectable *iface )
{
    return winrt_obj_addref( &impl_from_IInspectable_LoadOp( iface )->core );
}
static ULONG WINAPI data_reader_load_op_Release( IInspectable *iface )
{
    return winrt_obj_release( &impl_from_IInspectable_LoadOp( iface )->core );
}
static HRESULT WINAPI data_reader_load_op_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    struct data_reader_load_op *impl = impl_from_IInspectable_LoadOp( iface );
    IID *array;
    if (!count || !iids) return E_INVALIDARG;
    if (!(array = CoTaskMemAlloc( 2 * sizeof(*array) ))) return E_OUTOFMEMORY;
    array[0] = impl->iid;
    array[1] = IID_IAsyncInfo;
    *count = 2;
    *iids = array;
    return S_OK;
}
static HRESULT WINAPI data_reader_load_op_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    struct data_reader_load_op *impl = impl_from_IInspectable_LoadOp( iface );
    return WindowsCreateString( impl->class_name, wcslen( impl->class_name ), name );
}
static HRESULT WINAPI data_reader_load_op_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    if (!level) return E_POINTER;
    *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI data_reader_load_op_put_Completed( IInspectable *iface, void *handler )
{
    struct data_reader_load_op *impl = impl_from_IInspectable_LoadOp( iface );
    IUnknown *h = (IUnknown *)handler;
    AsyncStatus status;
    BOOL invoke;

    EnterCriticalSection( &impl->cs );
    if (impl->completed_handler)
    {
        IUnknown_Release( (IUnknown *)impl->completed_handler );
        impl->completed_handler = NULL;
    }
    if (h)
    {
        impl->completed_handler = h;
        IUnknown_AddRef( h );
    }
    status = impl->status;
    invoke = h && status != Started;
    if (invoke)
    {
        IUnknown_AddRef( h );
        winrt_obj_addref( &impl->core );
    }
    LeaveCriticalSection( &impl->cs );

    if (invoke)
    {
        IAsyncActionCompletedHandler_Invoke( (IAsyncActionCompletedHandler *)h,
                                             (IAsyncAction *)&impl->IInspectable_iface, status );
        winrt_obj_release( &impl->core );
        IUnknown_Release( h );
    }
    return S_OK;
}
static HRESULT WINAPI data_reader_load_op_get_Completed( IInspectable *iface, void **handler )
{
    struct data_reader_load_op *impl = impl_from_IInspectable_LoadOp( iface );
    if (!handler) return E_POINTER;
    EnterCriticalSection( &impl->cs );
    *handler = impl->completed_handler;
    if (*handler) IUnknown_AddRef( (IUnknown *)*handler );
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}
static HRESULT WINAPI data_reader_load_op_GetResults_UInt32( IInspectable *iface, UINT32 *results )
{
    struct data_reader_load_op *impl = impl_from_IInspectable_LoadOp( iface );
    HRESULT hr;

    if (!results) return E_POINTER;
    *results = 0;
    EnterCriticalSection( &impl->cs );
    if (impl->status == Started)
    {
        hr = E_PENDING;
    }
    else
    {
        hr = impl->hr;
        if (SUCCEEDED(hr)) *results = impl->result;
    }
    LeaveCriticalSection( &impl->cs );
    return hr;
}
static const void *data_reader_load_op_vtbl[] =
{
    data_reader_load_op_QueryInterface,
    data_reader_load_op_AddRef,
    data_reader_load_op_Release,
    data_reader_load_op_GetIids,
    data_reader_load_op_GetRuntimeClassName,
    data_reader_load_op_GetTrustLevel,
    data_reader_load_op_put_Completed,
    data_reader_load_op_get_Completed,
    data_reader_load_op_GetResults_UInt32,
};

static HRESULT WINAPI data_reader_load_info_QueryInterface( IAsyncInfo *iface, REFIID iid, void **out )
{
    return data_reader_load_op_QueryInterface( &impl_from_IAsyncInfo_LoadOp( iface )->IInspectable_iface,
                                               iid, out );
}
static ULONG WINAPI data_reader_load_info_AddRef( IAsyncInfo *iface )
{
    return data_reader_load_op_AddRef( &impl_from_IAsyncInfo_LoadOp( iface )->IInspectable_iface );
}
static ULONG WINAPI data_reader_load_info_Release( IAsyncInfo *iface )
{
    return data_reader_load_op_Release( &impl_from_IAsyncInfo_LoadOp( iface )->IInspectable_iface );
}
static HRESULT WINAPI data_reader_load_info_GetIids( IAsyncInfo *iface, ULONG *count, IID **iids )
{
    return data_reader_load_op_GetIids( &impl_from_IAsyncInfo_LoadOp( iface )->IInspectable_iface,
                                        count, iids );
}
static HRESULT WINAPI data_reader_load_info_GetRuntimeClassName( IAsyncInfo *iface, HSTRING *name )
{
    return data_reader_load_op_GetRuntimeClassName( &impl_from_IAsyncInfo_LoadOp( iface )->IInspectable_iface,
                                                    name );
}
static HRESULT WINAPI data_reader_load_info_GetTrustLevel( IAsyncInfo *iface, TrustLevel *level )
{
    return data_reader_load_op_GetTrustLevel( &impl_from_IAsyncInfo_LoadOp( iface )->IInspectable_iface,
                                              level );
}
static HRESULT WINAPI data_reader_load_info_get_Id( IAsyncInfo *iface, unsigned int *id )
{
    struct data_reader_load_op *impl = impl_from_IAsyncInfo_LoadOp( iface );
    if (!id) return E_POINTER;
    *id = impl->id;
    return S_OK;
}
static HRESULT WINAPI data_reader_load_info_get_Status( IAsyncInfo *iface, AsyncStatus *status )
{
    struct data_reader_load_op *impl = impl_from_IAsyncInfo_LoadOp( iface );
    if (!status) return E_POINTER;
    EnterCriticalSection( &impl->cs );
    *status = impl->status;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}
static HRESULT WINAPI data_reader_load_info_get_ErrorCode( IAsyncInfo *iface, HRESULT *error_code )
{
    struct data_reader_load_op *impl = impl_from_IAsyncInfo_LoadOp( iface );
    if (!error_code) return E_POINTER;
    EnterCriticalSection( &impl->cs );
    *error_code = impl->hr;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}
static HRESULT WINAPI data_reader_load_info_Cancel( IAsyncInfo *iface )
{
    struct data_reader_load_op *impl = impl_from_IAsyncInfo_LoadOp( iface );
    EnterCriticalSection( &impl->cs );
    if (impl->status == Started) impl->cancel_requested = TRUE;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}
static HRESULT WINAPI data_reader_load_info_Close( IAsyncInfo *iface )
{
    return S_OK;
}
static const struct IAsyncInfoVtbl data_reader_load_info_vtbl =
{
    data_reader_load_info_QueryInterface,
    data_reader_load_info_AddRef,
    data_reader_load_info_Release,
    data_reader_load_info_GetIids,
    data_reader_load_info_GetRuntimeClassName,
    data_reader_load_info_GetTrustLevel,
    data_reader_load_info_get_Id,
    data_reader_load_info_get_Status,
    data_reader_load_info_get_ErrorCode,
    data_reader_load_info_Cancel,
    data_reader_load_info_Close,
};

static unsigned int data_reader_load_op_next_id( void )
{
    static LONG seq;
    return (unsigned int)InterlockedIncrement( &seq );
}

static HRESULT data_reader_load_op_create( const GUID *iid, const WCHAR *class_name,
                                           struct data_reader_load_op **out )
{
    struct data_reader_load_op *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IInspectable_iface.lpVtbl = (const IInspectableVtbl *)data_reader_load_op_vtbl;
    impl->IAsyncInfo_iface.lpVtbl = &data_reader_load_info_vtbl;
    winrt_obj_init_flat( &impl->core, &data_reader_load_op_type, &impl->IInspectable_iface );
    impl->core.tracker_face = data_reader_load_op_dynamic_face;
    impl->iid = *iid;
    impl->class_name = class_name;
    impl->status = Started;
    impl->hr = S_OK;
    impl->id = data_reader_load_op_next_id();
    InitializeCriticalSection( &impl->cs );
    *out = impl;
    return S_OK;
}

static BOOL data_reader_load_op_is_canceled( struct data_reader_load_op *op )
{
    BOOL canceled;
    EnterCriticalSection( &op->cs );
    canceled = op->cancel_requested;
    LeaveCriticalSection( &op->cs );
    return canceled;
}

static void data_reader_load_op_complete( struct data_reader_load_op *op, HRESULT hr, UINT32 result )
{
    void *handler = NULL;
    AsyncStatus status;
    BOOL invoke = FALSE;
    BOOL canceled = FALSE;

    EnterCriticalSection( &op->cs );
    if (op->status != Started)
    {
        LeaveCriticalSection( &op->cs );
        return;
    }
    if (op->cancel_requested)
    {
        canceled = TRUE;
        hr = HRESULT_FROM_WIN32( ERROR_CANCELLED );
    }
    op->hr = FAILED(hr) ? hr : S_OK;
    op->result = SUCCEEDED(op->hr) ? result : 0;
    if (canceled || hr == HRESULT_FROM_WIN32( ERROR_CANCELLED )) op->status = Canceled;
    else if (FAILED(op->hr)) op->status = Error;
    else op->status = Completed;

    status = op->status;
    if (op->completed_handler)
    {
        handler = op->completed_handler;
        IUnknown_AddRef( (IUnknown *)handler );
        winrt_obj_addref( &op->core );
        invoke = TRUE;
    }
    LeaveCriticalSection( &op->cs );

    if (invoke)
    {
        IAsyncActionCompletedHandler_Invoke( (IAsyncActionCompletedHandler *)handler,
                                             (IAsyncAction *)&op->IInspectable_iface, status );
        winrt_obj_release( &op->core );
        IUnknown_Release( (IUnknown *)handler );
    }
}

static void async_op_cancel( IUnknown *op )
{
    IAsyncInfo *info = NULL;
    if (SUCCEEDED(IUnknown_QueryInterface( op, &IID_IAsyncInfo, (void **)&info )))
    {
        IAsyncInfo_Cancel( info );
        IAsyncInfo_Release( info );
    }
}

struct data_reader_load_task
{
    struct data_reader_load_op *op;
    struct data_reader *reader;
    IInputStream *input_stream;
    struct buffer *scratch;
    IAsyncOperationWithProgress_IBuffer_UINT32 *read_op;
    struct sync_wait_handler *handler;
};

static void data_reader_load_task_release( struct data_reader_load_task *task )
{
    if (task->read_op) IAsyncOperationWithProgress_IBuffer_UINT32_Release( task->read_op );
    if (task->handler) sync_wait_handler_Release( task->handler );
    if (task->input_stream) IInputStream_Release( task->input_stream );
    if (task->scratch) IBuffer_Release( &task->scratch->IBuffer_iface );
    if (task->reader) winrt_obj_release( &task->reader->core );
    if (task->op) data_reader_load_op_Release( &task->op->IInspectable_iface );
    free( task );
}

static DWORD WINAPI data_reader_load_thread_proc( LPVOID arg )
{
    struct data_reader_load_task *task = arg;
    struct data_reader_load_op *op = task->op;
    struct data_reader *impl = task->reader;
    IAsyncOperationWithProgress_IBuffer_UINT32 *read_op = task->read_op;
    AsyncStatus status = Completed;
    UINT32 loaded = 0;
    HRESULT hr = S_OK, init_hr;
    BOOL can_get_results = TRUE;
    DWORD wait;

    init_hr = CoInitializeEx( NULL, COINIT_MULTITHREADED );
    wait = WaitForSingleObject( task->handler->event, DATA_READER_READ_WAIT_MS );

    if (wait == WAIT_OBJECT_0)
    {
        if (SUCCEEDED(async_op_get_status( (IUnknown *)read_op, &status )) && status == Started)
        {
            hr = E_PENDING;
            can_get_results = FALSE;
        }
    }
    else
    {
        HRESULT status_hr = async_op_get_status( (IUnknown *)read_op, &status );
        if (!(SUCCEEDED(status_hr) && status != Started && wait == WAIT_TIMEOUT))
        {
            if (SUCCEEDED(status_hr) && status == Started) async_op_cancel( (IUnknown *)read_op );
            hr = (wait == WAIT_TIMEOUT) ? HRESULT_FROM_WIN32( ERROR_TIMEOUT )
                                        : HRESULT_FROM_WIN32( GetLastError() );
            can_get_results = FALSE;
        }
    }

    if (SUCCEEDED(hr) && can_get_results && !data_reader_load_op_is_canceled( op ))
    {
        IBuffer *res_buf = NULL;
        IBufferByteAccess *access = NULL;
        BYTE *data = NULL;
        UINT32 rlen = 0;

        if (FAILED(hr = IAsyncOperationWithProgress_IBuffer_UINT32_GetResults( read_op, &res_buf ))
            || !res_buf)
        {
            if (SUCCEEDED(hr)) hr = E_POINTER;
            if (res_buf) IBuffer_Release( res_buf );
        }
        else
        {
            IBuffer_get_Length( res_buf, &rlen );
            if (rlen && SUCCEEDED(hr = IBuffer_QueryInterface( res_buf, &IID_IBufferByteAccess, (void **)&access )))
            {
                if (SUCCEEDED(IBufferByteAccess_Buffer( access, &data )) && data)
                {
                    EnterCriticalSection( &impl->cs );
                    if (impl->closed)
                    {
                        hr = RO_E_CLOSED;
                    }
                    else if (SUCCEEDED(hr = data_reader_ensure_space( impl, rlen )))
                    {
                        memcpy( impl->buffer + impl->length, data, rlen );
                        impl->length += rlen;
                        loaded = rlen;
                    }
                    LeaveCriticalSection( &impl->cs );
                }
                IBufferByteAccess_Release( access );
            }
            IBuffer_Release( res_buf );
        }
    }
    if (data_reader_load_op_is_canceled( op )) hr = HRESULT_FROM_WIN32( ERROR_CANCELLED );

    data_reader_load_op_complete( op, hr, loaded );
    data_reader_load_task_release( task );
    if (SUCCEEDED(init_hr)) CoUninitialize();
    return 0;
}

/* Takes ownership of the local scratch extra reference, input_stream reference and
 * read_op reference. Returns a pending operation on success. */
static HRESULT data_reader_start_deferred( struct data_reader *impl, struct buffer *scratch,
                                           IInputStream *input_stream,
                                           IAsyncOperationWithProgress_IBuffer_UINT32 *read_op,
                                           IAsyncOperation_UINT32 **operation )
{
    struct data_reader_load_op *op = NULL;
    struct data_reader_load_task *task = NULL;
    struct sync_wait_handler *handler = NULL;
    HANDLE thread = NULL;
    BOOL transferred = FALSE;
    HRESULT hr;

    if (!(handler = calloc( 1, sizeof(*handler) ))) { hr = E_OUTOFMEMORY; goto fail; }
    handler->lpVtbl = sync_wait_handler_vtbl;
    winrt_obj_init_flat( &handler->core, &sync_wait_handler_type, &handler->lpVtbl );
    handler->event = CreateEventW( NULL, TRUE, FALSE, NULL );
    if (!handler->event) { hr = HRESULT_FROM_WIN32( GetLastError() ); goto fail; }
    if (FAILED(hr = IAsyncOperationWithProgress_IBuffer_UINT32_put_Completed(
            read_op, (__FIAsyncOperationWithProgressCompletedHandler_2_Windows__CStorage__CStreams__CIBuffer_UINT32 *)handler )))
        goto fail;
    if (FAILED(hr = data_reader_load_op_create( &IID_IAsyncOperation_UINT32,
                        L"Windows.Storage.Streams.DataReaderLoadOperation", &op )))
        goto fail;
    if (!(task = calloc( 1, sizeof(*task) ))) { hr = E_OUTOFMEMORY; goto fail; }

    task->op = op;
    task->reader = impl;
    task->input_stream = input_stream;
    task->scratch = scratch;
    task->read_op = read_op;
    task->handler = handler;
    transferred = TRUE;

    data_reader_load_op_AddRef( &op->IInspectable_iface );
    winrt_obj_addref( &impl->core );
    thread = CreateThread( NULL, 0, data_reader_load_thread_proc, task, 0, NULL );
    if (!thread)
    {
        hr = HRESULT_FROM_WIN32( GetLastError() );
        async_op_cancel( (IUnknown *)read_op );
        data_reader_load_task_release( task );
    }
    else
    {
        CloseHandle( thread );
        *operation = (IAsyncOperation_UINT32 *)&op->IInspectable_iface;
        return S_OK;
    }

fail:
    if (!transferred)
    {
        if (read_op)
        {
            async_op_cancel( (IUnknown *)read_op );
            IAsyncOperationWithProgress_IBuffer_UINT32_Release( read_op );
        }
        if (input_stream) IInputStream_Release( input_stream );
        if (scratch) IBuffer_Release( &scratch->IBuffer_iface );
        if (handler) sync_wait_handler_Release( handler );
    }
    if (op) data_reader_load_op_Release( &op->IInspectable_iface );
    return hr;
}

static HRESULT WINAPI data_reader_LoadAsync( IDataReader *iface, UINT32 count,
                                            IAsyncOperation_UINT32 **operation )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    UINT32 loaded = 0;
    HRESULT hr = S_OK;
    BOOL cs_held = FALSE;
    BOOL deferred = FALSE;

    TRACE( "iface %p, count %u, operation %p.\n", iface, count, operation );

    if (!operation) return E_POINTER;
    *operation = NULL;

    EnterCriticalSection( &impl->cs );
    cs_held = TRUE;
    if (impl->closed) { hr = RO_E_CLOSED; goto done; }

    if (impl->input_stream && count)
    {
        if (impl->input_stream->lpVtbl == &in_memory_stream_input_vtbl)
        {
            struct in_memory_stream *stream = impl_from_IInputStream( impl->input_stream );
            if (stream->closed) { hr = RO_E_CLOSED; goto done; }
            EnterCriticalSection( &stream->content->cs );
            if (stream->position < stream->content->size)
            {
                UINT64 avail = stream->content->size - stream->position;
                UINT32 to_read = (avail < count) ? (UINT32)avail : count;
                if (SUCCEEDED(hr = data_reader_ensure_space( impl, to_read )))
                {
                    memcpy( impl->buffer + impl->length, stream->content->buffer + stream->position, to_read );
                    stream->position += to_read;
                    impl->length += to_read;
                    loaded = to_read;
                }
            }
            LeaveCriticalSection( &stream->content->cs );
            if (FAILED(hr)) goto done;
        }
        else
        {
            struct buffer *scratch = impl->scratch_buf;
            IInputStream *input_stream;
            IAsyncOperationWithProgress_IBuffer_UINT32 *read_op = NULL;
            AsyncStatus status = Completed;
            BOOL scratch_transferred = FALSE;

            if (!scratch || scratch->core.refs > 1)
            {
                if (scratch) IBuffer_Release( &scratch->IBuffer_iface );
                impl->scratch_buf = NULL;
                if (FAILED(hr = buffer_create_raw( count, FALSE, &scratch ))) goto done;
                impl->scratch_buf = scratch;
            }
            else if (FAILED(hr = buffer_ensure_capacity( scratch, count ))) goto done;
            scratch->length = 0;

            /* Keep local references and drop impl->cs while the foreign stream
             * operation runs so completion callbacks can safely re-enter. */
            IBuffer_AddRef( &scratch->IBuffer_iface );
            input_stream = impl->input_stream;
            IInputStream_AddRef( input_stream );
            LeaveCriticalSection( &impl->cs );
            cs_held = FALSE;

            if (SUCCEEDED(hr = IInputStream_ReadAsync( input_stream, &scratch->IBuffer_iface, count,
                                                       impl->options, &read_op )) && read_op)
            {
                if (SUCCEEDED(async_op_get_status( (IUnknown *)read_op, &status )) && status == Started)
                {
                    scratch_transferred = TRUE;
                    hr = data_reader_start_deferred( impl, scratch, input_stream, read_op, operation );
                    deferred = SUCCEEDED(hr);
                    read_op = NULL;
                    input_stream = NULL;
                }
                else
                {
                    IBuffer *res_buf = NULL;
                    IBufferByteAccess *access = NULL;
                    BYTE *data = NULL;
                    UINT32 rlen = 0;

                    if (FAILED(hr = IAsyncOperationWithProgress_IBuffer_UINT32_GetResults( read_op, &res_buf ))
                        || !res_buf)
                    {
                        if (SUCCEEDED(hr)) hr = E_POINTER;
                        if (res_buf) IBuffer_Release( res_buf );
                    }
                    else
                    {
                        IBuffer_get_Length( res_buf, &rlen );
                        if (rlen && SUCCEEDED(hr = IBuffer_QueryInterface( res_buf, &IID_IBufferByteAccess, (void **)&access )))
                        {
                            if (SUCCEEDED(IBufferByteAccess_Buffer( access, &data )) && data)
                            {
                                EnterCriticalSection( &impl->cs );
                                cs_held = TRUE;
                                if (impl->closed)
                                {
                                    hr = RO_E_CLOSED;
                                }
                                else if (SUCCEEDED(hr = data_reader_ensure_space( impl, rlen )))
                                {
                                    memcpy( impl->buffer + impl->length, data, rlen );
                                    impl->length += rlen;
                                    loaded = rlen;
                                }
                                LeaveCriticalSection( &impl->cs );
                                cs_held = FALSE;
                            }
                            IBufferByteAccess_Release( access );
                        }
                        IBuffer_Release( res_buf );
                    }
                }
            }
            if (read_op) IAsyncOperationWithProgress_IBuffer_UINT32_Release( read_op );
            if (input_stream) IInputStream_Release( input_stream );
            if (!scratch_transferred) IBuffer_Release( &scratch->IBuffer_iface );
        }
    }

done:
    if (cs_held) LeaveCriticalSection( &impl->cs );
    if (deferred)
    {
        return S_OK;
    }
    if (FAILED(hr)) return hr;
    return async_operation_uint32_create( L"Windows.Storage.Streams.DataReaderLoadOperation", loaded,
                                          (IAsyncOperation_UINT32 **)operation );
}

static HRESULT WINAPI data_reader_DetachBuffer( IDataReader *iface, IBuffer **buffer )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    IBuffer *buf = NULL;
    IBufferByteAccess *access = NULL;
    BYTE *dest = NULL;
    UINT32 unconsumed;
    HRESULT hr;

    if (!buffer) return E_POINTER;
    *buffer = NULL;

    EnterCriticalSection( &impl->cs );
    if (impl->closed)
    {
        LeaveCriticalSection( &impl->cs );
        return RO_E_CLOSED;
    }
    unconsumed = (impl->position < impl->length) ? (impl->length - impl->position) : 0;
    if (FAILED(hr = buffer_create( unconsumed, &buf )))
    {
        LeaveCriticalSection( &impl->cs );
        return hr;
    }

    if (unconsumed)
    {
        if (SUCCEEDED(IBuffer_QueryInterface( buf, &IID_IBufferByteAccess, (void **)&access )))
        {
            if (SUCCEEDED(IBufferByteAccess_Buffer( access, &dest )) && dest)
                memcpy( dest, impl->buffer + impl->position, unconsumed );
            IBufferByteAccess_Release( access );
        }
        IBuffer_put_Length( buf, unconsumed );
    }
    impl->position = 0;
    impl->length = 0;
    LeaveCriticalSection( &impl->cs );

    *buffer = buf;
    return S_OK;
}

static HRESULT WINAPI data_reader_DetachStream( IDataReader *iface, IInputStream **stream )
{
    struct data_reader *impl = impl_from_IDataReader( iface );
    if (!stream) return E_POINTER;
    *stream = NULL;
    EnterCriticalSection( &impl->cs );
    if (impl->closed)
    {
        LeaveCriticalSection( &impl->cs );
        return RO_E_CLOSED;
    }
    *stream = impl->input_stream;
    impl->input_stream = NULL;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static const struct IDataReaderVtbl data_reader_vtbl =
{
    data_reader_QueryInterface,
    data_reader_AddRef,
    data_reader_Release,
    data_reader_GetIids,
    data_reader_GetRuntimeClassName,
    data_reader_GetTrustLevel,
    data_reader_get_UnconsumedBufferLength,
    data_reader_get_UnicodeEncoding,
    data_reader_put_UnicodeEncoding,
    data_reader_get_ByteOrder,
    data_reader_put_ByteOrder,
    data_reader_get_InputStreamOptions,
    data_reader_put_InputStreamOptions,
    data_reader_ReadByte,
    data_reader_ReadBytes,
    data_reader_ReadBuffer,
    data_reader_ReadBoolean,
    data_reader_ReadGuid,
    data_reader_ReadInt16,
    data_reader_ReadInt32,
    data_reader_ReadInt64,
    data_reader_ReadUInt16,
    data_reader_ReadUInt32,
    data_reader_ReadUInt64,
    data_reader_ReadSingle,
    data_reader_ReadDouble,
    data_reader_ReadString,
    data_reader_ReadDateTime,
    data_reader_ReadTimeSpan,
    data_reader_LoadAsync,
    data_reader_DetachBuffer,
    data_reader_DetachStream,
};

/* IClosable for DataReader */
DEFINE_IINSPECTABLE_( data_reader_closable, IClosable, struct data_reader, impl_from_IClosable_DataReader, IClosable_iface, &impl->IDataReader_iface )

static HRESULT WINAPI data_reader_closable_Close( IClosable *iface )
{
    struct data_reader *impl = impl_from_IClosable_DataReader( iface );

    EnterCriticalSection( &impl->cs );
    impl->closed = TRUE;
    if (impl->input_stream)
    {
        IClosable *closable = NULL;
        if (SUCCEEDED(IInputStream_QueryInterface( impl->input_stream, &IID_IClosable, (void **)&closable )))
        {
            IClosable_Close( closable );
            IClosable_Release( closable );
        }
        IInputStream_Release( impl->input_stream );
        impl->input_stream = NULL;
    }
    if (impl->scratch_buf)
    {
        IBuffer_Release( &impl->scratch_buf->IBuffer_iface );
        impl->scratch_buf = NULL;
    }
    free( impl->buffer );
    impl->buffer = NULL;
    impl->length = impl->capacity = impl->position = 0;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static const struct IClosableVtbl data_reader_closable_vtbl =
{
    data_reader_closable_QueryInterface,
    data_reader_closable_AddRef,
    data_reader_closable_Release,
    data_reader_closable_GetIids,
    data_reader_closable_GetRuntimeClassName,
    data_reader_closable_GetTrustLevel,
    data_reader_closable_Close,
};

HRESULT data_reader_create( IInputStream *stream, IDataReader **out )
{
    struct data_reader *impl;

    if (!out) return E_POINTER;
    *out = NULL;

    if (!(impl = calloc( 1, sizeof(*impl) )))
        return E_OUTOFMEMORY;

    impl->IDataReader_iface.lpVtbl = &data_reader_vtbl;
    impl->IClosable_iface.lpVtbl = &data_reader_closable_vtbl;
    winrt_obj_init_flat( &impl->core, &data_reader_type, &impl->IDataReader_iface );
    impl->encoding = UnicodeEncoding_Utf8;
    impl->byte_order = ByteOrder_LittleEndian;
    impl->options = InputStreamOptions_None;
    InitializeCriticalSection( &impl->cs );

    if (stream)
    {
        impl->input_stream = stream;
        IInputStream_AddRef( stream );
    }

    *out = &impl->IDataReader_iface;
    return S_OK;
}

/* DataReader Factory & Statics */
struct data_reader_statics
{
    IActivationFactory IActivationFactory_iface;
    IDataReaderFactory IDataReaderFactory_iface;
    IDataReaderStatics IDataReaderStatics_iface;
    IDataReader IDataReader_iface;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry data_reader_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct data_reader_statics, IActivationFactory_iface ) },
    { &IID_IDataReaderFactory, offsetof( struct data_reader_statics, IDataReaderFactory_iface ) },
    { &IID_IDataReaderStatics, offsetof( struct data_reader_statics, IDataReaderStatics_iface ) },
    { &IID_IDataReader, offsetof( struct data_reader_statics, IDataReader_iface ) },
};
static const GUID *const data_reader_statics_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type data_reader_statics_type =
{
    "Windows.Storage.Streams.DataReader",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL,
    data_reader_statics_reject_iids, ARRAY_SIZE( data_reader_statics_reject_iids ),
    data_reader_statics_faces, ARRAY_SIZE( data_reader_statics_faces ),
};

static inline struct data_reader_statics *impl_from_IActivationFactory_DataReader( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct data_reader_statics, IActivationFactory_iface );
}

static HRESULT WINAPI data_reader_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct data_reader_statics *impl = impl_from_IActivationFactory_DataReader( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI data_reader_factory_AddRef( IActivationFactory *iface )
{
    struct data_reader_statics *impl = impl_from_IActivationFactory_DataReader( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI data_reader_factory_Release( IActivationFactory *iface )
{
    struct data_reader_statics *impl = impl_from_IActivationFactory_DataReader( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI data_reader_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &data_reader_statics_type, iid_count, iids );
}

static HRESULT WINAPI data_reader_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.Streams.DataReader", 34, class_name );
}

static HRESULT WINAPI data_reader_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI data_reader_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl data_reader_factory_vtbl =
{
    data_reader_factory_QueryInterface,
    data_reader_factory_AddRef,
    data_reader_factory_Release,
    data_reader_factory_GetIids,
    data_reader_factory_GetRuntimeClassName,
    data_reader_factory_GetTrustLevel,
    data_reader_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( data_reader_factory_methods, IDataReaderFactory, struct data_reader_statics, IActivationFactory_iface )

static HRESULT WINAPI data_reader_factory_methods_CreateDataReader( IDataReaderFactory *iface,
                                                                   IInputStream *input_stream,
                                                                   IDataReader **data_reader )
{
    return data_reader_create( input_stream, data_reader );
}

static const struct IDataReaderFactoryVtbl data_reader_factory_methods_vtbl =
{
    data_reader_factory_methods_QueryInterface,
    data_reader_factory_methods_AddRef,
    data_reader_factory_methods_Release,
    data_reader_factory_methods_GetIids,
    data_reader_factory_methods_GetRuntimeClassName,
    data_reader_factory_methods_GetTrustLevel,
    data_reader_factory_methods_CreateDataReader,
};

DEFINE_IINSPECTABLE( data_reader_statics_methods, IDataReaderStatics, struct data_reader_statics, IActivationFactory_iface )

static HRESULT WINAPI data_reader_statics_methods_FromBuffer( IDataReaderStatics *iface, IBuffer *buffer,
                                                             IDataReader **data_reader )
{
    struct data_reader *reader_impl;
    IBufferByteAccess *access = NULL;
    BYTE *data = NULL;
    UINT32 len = 0;
    HRESULT hr;

    if (!buffer || !data_reader) return E_POINTER;

    if (FAILED(hr = data_reader_create( NULL, data_reader )))
        return hr;

    reader_impl = impl_from_IDataReader( *data_reader );
    IBuffer_get_Length( buffer, &len );

    if (len && SUCCEEDED(IBuffer_QueryInterface( buffer, &IID_IBufferByteAccess, (void **)&access )))
    {
        if (SUCCEEDED(IBufferByteAccess_Buffer( access, &data )) && data)
        {
            reader_impl->buffer = malloc( len );
            if (reader_impl->buffer)
            {
                memcpy( reader_impl->buffer, data, len );
                reader_impl->length = reader_impl->capacity = len;
            }
        }
        IBufferByteAccess_Release( access );
    }

    return S_OK;
}

static const struct IDataReaderStaticsVtbl data_reader_statics_methods_vtbl =
{
    data_reader_statics_methods_QueryInterface,
    data_reader_statics_methods_AddRef,
    data_reader_statics_methods_Release,
    data_reader_statics_methods_GetIids,
    data_reader_statics_methods_GetRuntimeClassName,
    data_reader_statics_methods_GetTrustLevel,
    data_reader_statics_methods_FromBuffer,
};


/* Windows aggregates the class default interface (IDataReader) on the factory object;
 * the factory is not an instance: method calls fail. */
DEFINE_IINSPECTABLE_( dr_def, IDataReader, struct data_reader_statics, impl_from_IDataReader_dr_def,
                      IDataReader_iface, &impl->IActivationFactory_iface )

static HRESULT WINAPI dr_def_get_UnconsumedBufferLength( IDataReader *iface, UINT32 *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_get_UnicodeEncoding( IDataReader *iface, UnicodeEncoding *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_put_UnicodeEncoding( IDataReader *iface, UnicodeEncoding value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_get_ByteOrder( IDataReader *iface, ByteOrder *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_put_ByteOrder( IDataReader *iface, ByteOrder value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_get_InputStreamOptions( IDataReader *iface, InputStreamOptions *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_put_InputStreamOptions( IDataReader *iface, InputStreamOptions value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadByte( IDataReader *iface, BYTE *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadBytes( IDataReader *iface, UINT32 value_size, BYTE *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadBuffer( IDataReader *iface, UINT32 length, IBuffer **buffer ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadBoolean( IDataReader *iface, boolean *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadGuid( IDataReader *iface, GUID *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadInt16( IDataReader *iface, INT16 *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadInt32( IDataReader *iface, INT32 *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadInt64( IDataReader *iface, INT64 *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadUInt16( IDataReader *iface, UINT16 *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadUInt32( IDataReader *iface, UINT32 *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadUInt64( IDataReader *iface, UINT64 *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadSingle( IDataReader *iface, FLOAT *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadDouble( IDataReader *iface, DOUBLE *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadString( IDataReader *iface, UINT32 code_unit_count, HSTRING *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadDateTime( IDataReader *iface, DateTime *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_ReadTimeSpan( IDataReader *iface, TimeSpan *value ) { return E_FAIL; }
static HRESULT WINAPI dr_def_LoadAsync( IDataReader *iface, UINT32 count, __FIAsyncOperation_1_UINT32 **operation ) { return E_FAIL; }
static HRESULT WINAPI dr_def_DetachBuffer( IDataReader *iface, IBuffer **buffer ) { return E_FAIL; }
static HRESULT WINAPI dr_def_DetachStream( IDataReader *iface, IInputStream **stream ) { return E_FAIL; }

static const struct IDataReaderVtbl dr_def_v =
{
    dr_def_QueryInterface,
    dr_def_AddRef,
    dr_def_Release,
    dr_def_GetIids,
    dr_def_GetRuntimeClassName,
    dr_def_GetTrustLevel,
    dr_def_get_UnconsumedBufferLength,
    dr_def_get_UnicodeEncoding,
    dr_def_put_UnicodeEncoding,
    dr_def_get_ByteOrder,
    dr_def_put_ByteOrder,
    dr_def_get_InputStreamOptions,
    dr_def_put_InputStreamOptions,
    dr_def_ReadByte,
    dr_def_ReadBytes,
    dr_def_ReadBuffer,
    dr_def_ReadBoolean,
    dr_def_ReadGuid,
    dr_def_ReadInt16,
    dr_def_ReadInt32,
    dr_def_ReadInt64,
    dr_def_ReadUInt16,
    dr_def_ReadUInt32,
    dr_def_ReadUInt64,
    dr_def_ReadSingle,
    dr_def_ReadDouble,
    dr_def_ReadString,
    dr_def_ReadDateTime,
    dr_def_ReadTimeSpan,
    dr_def_LoadAsync,
    dr_def_DetachBuffer,
    dr_def_DetachStream,
};

static struct data_reader_statics data_reader_statics_obj =
{
    {&data_reader_factory_vtbl},
    {&data_reader_factory_methods_vtbl},
    {&data_reader_statics_methods_vtbl},
    {&dr_def_v},
};

IActivationFactory *data_reader_factory = &data_reader_statics_obj.IActivationFactory_iface;

/* -------------------------------------------------------------------------- */
/* DataWriter Implementation                                                  */
/* -------------------------------------------------------------------------- */

struct data_writer
{
    IDataWriter IDataWriter_iface;
    IClosable IClosable_iface;
    struct winrt_obj core;

    CRITICAL_SECTION cs;
    IOutputStream *output_stream;
    struct buffer *scratch_buf;
    BYTE *buffer;
    UINT32 capacity;
    UINT32 length;
    UnicodeEncoding encoding;
    ByteOrder byte_order;
    BOOL closed;
};

static void WINAPI data_writer_destroy( struct winrt_obj *obj )
{
    struct data_writer *impl = CONTAINING_RECORD( obj, struct data_writer, core );

    if (impl->output_stream)
    {
        IClosable *closable = NULL;
        if (SUCCEEDED(IOutputStream_QueryInterface( impl->output_stream, &IID_IClosable, (void **)&closable )))
        {
            IClosable_Close( closable );
            IClosable_Release( closable );
        }
        IOutputStream_Release( impl->output_stream );
    }
    if (impl->scratch_buf)
        IBuffer_Release( &impl->scratch_buf->IBuffer_iface );
    DeleteCriticalSection( &impl->cs );
    free( impl->buffer );
    free( impl );
}
static const struct winrt_flat_face_entry data_writer_faces[] =
{
    { &IID_IDataWriter, offsetof( struct data_writer, IDataWriter_iface ) },
    { &IID_IClosable, offsetof( struct data_writer, IClosable_iface ) },
};
static const GUID *const data_writer_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type data_writer_type =
{
    "Windows.Storage.Streams.DataWriter",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, data_writer_destroy,
    data_writer_reject_iids, ARRAY_SIZE( data_writer_reject_iids ),
    data_writer_faces, ARRAY_SIZE( data_writer_faces ),
};

static inline struct data_writer *impl_from_IDataWriter( IDataWriter *iface )
{
    return CONTAINING_RECORD( iface, struct data_writer, IDataWriter_iface );
}

static HRESULT WINAPI data_writer_QueryInterface( IDataWriter *iface, REFIID iid, void **out )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI data_writer_AddRef( IDataWriter *iface )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI data_writer_Release( IDataWriter *iface )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI data_writer_GetIids( IDataWriter *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &data_writer_type, iid_count, iids );
}

static HRESULT WINAPI data_writer_GetRuntimeClassName( IDataWriter *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.Streams.DataWriter", 34, class_name );
}

static HRESULT WINAPI data_writer_GetTrustLevel( IDataWriter *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI data_writer_get_UnstoredBufferLength( IDataWriter *iface, UINT32 *value )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    if (!value) return E_POINTER;
    EnterCriticalSection( &impl->cs );
    *value = impl->length;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT WINAPI data_writer_get_UnicodeEncoding( IDataWriter *iface, UnicodeEncoding *value )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    if (!value) return E_POINTER;
    *value = impl->encoding;
    return S_OK;
}

static HRESULT WINAPI data_writer_put_UnicodeEncoding( IDataWriter *iface, UnicodeEncoding value )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    impl->encoding = value;
    return S_OK;
}

static HRESULT WINAPI data_writer_get_ByteOrder( IDataWriter *iface, ByteOrder *value )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    if (!value) return E_POINTER;
    *value = impl->byte_order;
    return S_OK;
}

static HRESULT WINAPI data_writer_put_ByteOrder( IDataWriter *iface, ByteOrder value )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    impl->byte_order = value;
    return S_OK;
}

static HRESULT data_writer_write_raw( struct data_writer *impl, const void *src, UINT32 count )
{
    EnterCriticalSection( &impl->cs );
    if (impl->closed)
    {
        LeaveCriticalSection( &impl->cs );
        return RO_E_CLOSED;
    }
    if (count > UINT32_MAX - impl->length)
    {
        LeaveCriticalSection( &impl->cs );
        return E_OUTOFMEMORY;
    }
    if (impl->length + count > impl->capacity)
    {
        UINT64 needed = (UINT64)impl->length + count;
        UINT64 new_cap = max( (UINT64)impl->capacity * 2, needed + 64 );
        BYTE *new_buf;

        if (new_cap > UINT32_MAX) new_cap = UINT32_MAX;
        new_buf = realloc( impl->buffer, (SIZE_T)new_cap );
        if (!new_buf)
        {
            LeaveCriticalSection( &impl->cs );
            return E_OUTOFMEMORY;
        }
        impl->buffer = new_buf;
        impl->capacity = (UINT32)new_cap;
    }
    if (count) memcpy( impl->buffer + impl->length, src, count );
    impl->length += count;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT WINAPI data_writer_WriteByte( IDataWriter *iface, BYTE value )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    return data_writer_write_raw( impl, &value, 1 );
}

static HRESULT WINAPI data_writer_WriteBytes( IDataWriter *iface, UINT32 value_size, BYTE *value )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    return data_writer_write_raw( impl, value, value_size );
}

static HRESULT WINAPI data_writer_WriteBuffer( IDataWriter *iface, IBuffer *buffer )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    IBufferByteAccess *access = NULL;
    BYTE *data = NULL;
    UINT32 len = 0;
    HRESULT hr;

    if (!buffer) return E_POINTER;

    IBuffer_get_Length( buffer, &len );
    if (FAILED(hr = IBuffer_QueryInterface( buffer, &IID_IBufferByteAccess, (void **)&access )))
        return hr;

    hr = IBufferByteAccess_Buffer( access, &data );
    IBufferByteAccess_Release( access );
    if (FAILED(hr)) return hr;

    return data_writer_write_raw( impl, data, len );
}

static HRESULT WINAPI data_writer_WriteBufferRange( IDataWriter *iface, IBuffer *buffer, UINT32 start, UINT32 count )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    IBufferByteAccess *access = NULL;
    BYTE *data = NULL;
    UINT32 len = 0;
    HRESULT hr;

    if (!buffer) return E_POINTER;

    IBuffer_get_Length( buffer, &len );
    if (start + count > len) return E_INVALIDARG;

    if (FAILED(hr = IBuffer_QueryInterface( buffer, &IID_IBufferByteAccess, (void **)&access )))
        return hr;

    hr = IBufferByteAccess_Buffer( access, &data );
    IBufferByteAccess_Release( access );
    if (FAILED(hr)) return hr;

    return data_writer_write_raw( impl, data + start, count );
}

static HRESULT WINAPI data_writer_WriteBoolean( IDataWriter *iface, boolean value )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    BYTE b = value ? 1 : 0;
    return data_writer_write_raw( impl, &b, 1 );
}

static HRESULT WINAPI data_writer_WriteGuid( IDataWriter *iface, GUID value )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    return data_writer_write_raw( impl, &value, sizeof(GUID) );
}

static HRESULT WINAPI data_writer_WriteInt16( IDataWriter *iface, INT16 value )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    if (impl->byte_order == ByteOrder_BigEndian)
        value = __builtin_bswap16( value );
    return data_writer_write_raw( impl, &value, sizeof(INT16) );
}

static HRESULT WINAPI data_writer_WriteInt32( IDataWriter *iface, INT32 value )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    if (impl->byte_order == ByteOrder_BigEndian)
        value = __builtin_bswap32( value );
    return data_writer_write_raw( impl, &value, sizeof(INT32) );
}

static HRESULT WINAPI data_writer_WriteInt64( IDataWriter *iface, INT64 value )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    if (impl->byte_order == ByteOrder_BigEndian)
        value = __builtin_bswap64( value );
    return data_writer_write_raw( impl, &value, sizeof(INT64) );
}

static HRESULT WINAPI data_writer_WriteUInt16( IDataWriter *iface, UINT16 value )
{
    return data_writer_WriteInt16( iface, (INT16)value );
}

static HRESULT WINAPI data_writer_WriteUInt32( IDataWriter *iface, UINT32 value )
{
    return data_writer_WriteInt32( iface, (INT32)value );
}

static HRESULT WINAPI data_writer_WriteUInt64( IDataWriter *iface, UINT64 value )
{
    return data_writer_WriteInt64( iface, (INT64)value );
}

static HRESULT WINAPI data_writer_WriteSingle( IDataWriter *iface, FLOAT value )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    return data_writer_write_raw( impl, &value, sizeof(FLOAT) );
}

static HRESULT WINAPI data_writer_WriteDouble( IDataWriter *iface, DOUBLE value )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    return data_writer_write_raw( impl, &value, sizeof(DOUBLE) );
}

static HRESULT WINAPI data_writer_WriteDateTime( IDataWriter *iface, DateTime value )
{
    return data_writer_WriteInt64( iface, value.UniversalTime );
}

static HRESULT WINAPI data_writer_WriteTimeSpan( IDataWriter *iface, TimeSpan value )
{
    return data_writer_WriteInt64( iface, value.Duration );
}

static HRESULT WINAPI data_writer_WriteString( IDataWriter *iface, HSTRING value, UINT32 *code_unit_count )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    const WCHAR *raw;
    UINT32 len;
    HRESULT hr;

    raw = WindowsGetStringRawBuffer( value, &len );

    if (impl->encoding == UnicodeEncoding_Utf8)
    {
        char stack_utf8[256];
        int utf8_len = WideCharToMultiByte( CP_UTF8, 0, raw, len, NULL, 0, NULL, NULL );
        char *utf8 = (utf8_len <= (int)sizeof(stack_utf8)) ? stack_utf8 : malloc( utf8_len );
        if (!utf8) return E_OUTOFMEMORY;
        WideCharToMultiByte( CP_UTF8, 0, raw, len, utf8, utf8_len, NULL, NULL );
        hr = data_writer_write_raw( impl, utf8, utf8_len );
        if (utf8 != stack_utf8) free( utf8 );
        if (code_unit_count) *code_unit_count = utf8_len;
        return hr;
    }
    else
    {
        hr = data_writer_write_raw( impl, raw, len * sizeof(WCHAR) );
        if (code_unit_count) *code_unit_count = len;
        return hr;
    }
}

static HRESULT WINAPI data_writer_MeasureString( IDataWriter *iface, HSTRING value, UINT32 *code_unit_count )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    const WCHAR *raw;
    UINT32 len;

    if (!code_unit_count) return E_POINTER;
    raw = WindowsGetStringRawBuffer( value, &len );

    if (impl->encoding == UnicodeEncoding_Utf8)
        *code_unit_count = WideCharToMultiByte( CP_UTF8, 0, raw, len, NULL, 0, NULL, NULL );
    else
        *code_unit_count = len;

    return S_OK;
}

static HRESULT WINAPI data_writer_StoreAsync( IDataWriter *iface, IAsyncOperation_UINT32 **operation )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    UINT32 stored = 0;
    HRESULT hr = S_OK;

    TRACE( "iface %p, operation %p.\n", iface, operation );

    if (!operation) return E_POINTER;
    *operation = NULL;

    EnterCriticalSection( &impl->cs );
    if (impl->closed)
    {
        LeaveCriticalSection( &impl->cs );
        return RO_E_CLOSED;
    }
    if (!impl->output_stream)
    {
        LeaveCriticalSection( &impl->cs );
        return HRESULT_FROM_WIN32( ERROR_INVALID_OPERATION );
    }
    stored = impl->length;
    if (impl->output_stream && impl->length)
    {
        if (impl->output_stream->lpVtbl == &in_memory_stream_output_vtbl)
        {
            struct in_memory_stream *stream = impl_from_IOutputStream( impl->output_stream );
            hr = in_memory_stream_write_raw( stream, impl->buffer, impl->length );
            if (FAILED(hr))
            {
                LeaveCriticalSection( &impl->cs );
                return hr;
            }
            impl->length = 0;
        }
        else
        {
            struct buffer *scratch = impl->scratch_buf;
            IAsyncOperationWithProgress_UINT32_UINT32 *write_op = NULL;

            if (!scratch || scratch->core.refs > 1)
            {
                if (scratch) IBuffer_Release( &scratch->IBuffer_iface );
                impl->scratch_buf = NULL;
                if (FAILED(hr = buffer_create_raw( impl->length, FALSE, &scratch )))
                {
                    LeaveCriticalSection( &impl->cs );
                    return hr;
                }
                impl->scratch_buf = scratch;
            }
            else if (FAILED(hr = buffer_ensure_capacity( scratch, impl->length )))
            {
                LeaveCriticalSection( &impl->cs );
                return hr;
            }

            memcpy( scratch->data, impl->buffer, impl->length );
            scratch->length = impl->length;

            if (SUCCEEDED(hr = IOutputStream_WriteAsync( impl->output_stream, &scratch->IBuffer_iface, &write_op )) && write_op)
                IAsyncOperationWithProgress_UINT32_UINT32_Release( write_op );
            if (FAILED(hr))
            {
                LeaveCriticalSection( &impl->cs );
                return hr;
            }
            impl->length = 0;
        }
    }
    LeaveCriticalSection( &impl->cs );

    return async_operation_uint32_create( L"Windows.Storage.Streams.DataWriterStoreOperation", stored,
                                          (IAsyncOperation_UINT32 **)operation );
}

static HRESULT WINAPI data_writer_FlushAsync( IDataWriter *iface, IAsyncOperation_boolean **operation )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );

    if (!operation) return E_POINTER;
    *operation = NULL;
    if (impl->closed) return RO_E_CLOSED;

    if (impl->output_stream)
        return IOutputStream_FlushAsync( impl->output_stream, operation );

    return HRESULT_FROM_WIN32( ERROR_INVALID_OPERATION );
}

static HRESULT WINAPI data_writer_DetachBuffer( IDataWriter *iface, IBuffer **buffer )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    IBuffer *buf = NULL;
    IBufferByteAccess *access = NULL;
    BYTE *dest = NULL;
    HRESULT hr;

    if (!buffer) return E_POINTER;
    *buffer = NULL;

    EnterCriticalSection( &impl->cs );
    if (impl->closed)
    {
        LeaveCriticalSection( &impl->cs );
        return RO_E_CLOSED;
    }
    if (FAILED(hr = buffer_create( impl->length > 512 ? impl->length : 512, &buf )))
    {
        LeaveCriticalSection( &impl->cs );
        return hr;
    }

    if (impl->length)
    {
        if (SUCCEEDED(IBuffer_QueryInterface( buf, &IID_IBufferByteAccess, (void **)&access )))
        {
            if (SUCCEEDED(IBufferByteAccess_Buffer( access, &dest )) && dest)
                memcpy( dest, impl->buffer, impl->length );
            IBufferByteAccess_Release( access );
        }
        IBuffer_put_Length( buf, impl->length );
    }
    impl->length = 0;
    LeaveCriticalSection( &impl->cs );

    *buffer = buf;
    return S_OK;
}

static HRESULT WINAPI data_writer_DetachStream( IDataWriter *iface, IOutputStream **output_stream )
{
    struct data_writer *impl = impl_from_IDataWriter( iface );
    if (!output_stream) return E_POINTER;
    *output_stream = NULL;
    EnterCriticalSection( &impl->cs );
    if (impl->closed)
    {
        LeaveCriticalSection( &impl->cs );
        return RO_E_CLOSED;
    }
    *output_stream = impl->output_stream;
    impl->output_stream = NULL;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static const struct IDataWriterVtbl data_writer_vtbl =
{
    data_writer_QueryInterface,
    data_writer_AddRef,
    data_writer_Release,
    data_writer_GetIids,
    data_writer_GetRuntimeClassName,
    data_writer_GetTrustLevel,
    data_writer_get_UnstoredBufferLength,
    data_writer_get_UnicodeEncoding,
    data_writer_put_UnicodeEncoding,
    data_writer_get_ByteOrder,
    data_writer_put_ByteOrder,
    data_writer_WriteByte,
    data_writer_WriteBytes,
    data_writer_WriteBuffer,
    data_writer_WriteBufferRange,
    data_writer_WriteBoolean,
    data_writer_WriteGuid,
    data_writer_WriteInt16,
    data_writer_WriteInt32,
    data_writer_WriteInt64,
    data_writer_WriteUInt16,
    data_writer_WriteUInt32,
    data_writer_WriteUInt64,
    data_writer_WriteSingle,
    data_writer_WriteDouble,
    data_writer_WriteDateTime,
    data_writer_WriteTimeSpan,
    data_writer_WriteString,
    data_writer_MeasureString,
    data_writer_StoreAsync,
    data_writer_FlushAsync,
    data_writer_DetachBuffer,
    data_writer_DetachStream,
};

/* IClosable for DataWriter */
DEFINE_IINSPECTABLE_( data_writer_closable, IClosable, struct data_writer, impl_from_IClosable_DataWriter, IClosable_iface, &impl->IDataWriter_iface )

static HRESULT WINAPI data_writer_closable_Close( IClosable *iface )
{
    struct data_writer *impl = impl_from_IClosable_DataWriter( iface );

    EnterCriticalSection( &impl->cs );
    impl->closed = TRUE;
    if (impl->output_stream)
    {
        IClosable *closable = NULL;
        if (SUCCEEDED(IOutputStream_QueryInterface( impl->output_stream, &IID_IClosable, (void **)&closable )))
        {
            IClosable_Close( closable );
            IClosable_Release( closable );
        }
        IOutputStream_Release( impl->output_stream );
        impl->output_stream = NULL;
    }
    if (impl->scratch_buf)
    {
        IBuffer_Release( &impl->scratch_buf->IBuffer_iface );
        impl->scratch_buf = NULL;
    }
    free( impl->buffer );
    impl->buffer = NULL;
    impl->length = impl->capacity = 0;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static const struct IClosableVtbl data_writer_closable_vtbl =
{
    data_writer_closable_QueryInterface,
    data_writer_closable_AddRef,
    data_writer_closable_Release,
    data_writer_closable_GetIids,
    data_writer_closable_GetRuntimeClassName,
    data_writer_closable_GetTrustLevel,
    data_writer_closable_Close,
};

HRESULT data_writer_create( IOutputStream *stream, IDataWriter **out )
{
    struct data_writer *impl;

    if (!out) return E_POINTER;
    *out = NULL;

    if (!(impl = calloc( 1, sizeof(*impl) )))
        return E_OUTOFMEMORY;

    impl->IDataWriter_iface.lpVtbl = &data_writer_vtbl;
    impl->IClosable_iface.lpVtbl = &data_writer_closable_vtbl;
    winrt_obj_init_flat( &impl->core, &data_writer_type, &impl->IDataWriter_iface );
    impl->encoding = UnicodeEncoding_Utf8;
    impl->byte_order = ByteOrder_LittleEndian;
    InitializeCriticalSection( &impl->cs );

    if (stream)
    {
        impl->output_stream = stream;
        IOutputStream_AddRef( stream );
    }

    *out = &impl->IDataWriter_iface;
    return S_OK;
}

/* DataWriter Factory */
struct data_writer_factory_statics
{
    IActivationFactory IActivationFactory_iface;
    IDataWriterFactory IDataWriterFactory_iface;
    IDataWriter IDataWriter_iface;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry data_writer_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct data_writer_factory_statics, IActivationFactory_iface ) },
    { &IID_IDataWriterFactory, offsetof( struct data_writer_factory_statics, IDataWriterFactory_iface ) },
    { &IID_IDataWriter, offsetof( struct data_writer_factory_statics, IDataWriter_iface ) },
};
static const GUID *const data_writer_factory_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type data_writer_factory_type =
{
    "Windows.Storage.Streams.DataWriter",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL,
    data_writer_factory_reject_iids, ARRAY_SIZE( data_writer_factory_reject_iids ),
    data_writer_factory_faces, ARRAY_SIZE( data_writer_factory_faces ),
};

static inline struct data_writer_factory_statics *impl_from_IActivationFactory_DataWriter( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct data_writer_factory_statics, IActivationFactory_iface );
}

static HRESULT WINAPI data_writer_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct data_writer_factory_statics *impl = impl_from_IActivationFactory_DataWriter( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI data_writer_factory_AddRef( IActivationFactory *iface )
{
    struct data_writer_factory_statics *impl = impl_from_IActivationFactory_DataWriter( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI data_writer_factory_Release( IActivationFactory *iface )
{
    struct data_writer_factory_statics *impl = impl_from_IActivationFactory_DataWriter( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI data_writer_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &data_writer_factory_type, iid_count, iids );
}

static HRESULT WINAPI data_writer_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.Streams.DataWriter", 34, class_name );
}

static HRESULT WINAPI data_writer_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI data_writer_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    IDataWriter *writer = NULL;
    HRESULT hr;

    if (!instance) return E_POINTER;
    if (FAILED(hr = data_writer_create( NULL, &writer )))
        return hr;

    *instance = (IInspectable *)writer;
    return S_OK;
}

static const struct IActivationFactoryVtbl data_writer_factory_vtbl =
{
    data_writer_factory_QueryInterface,
    data_writer_factory_AddRef,
    data_writer_factory_Release,
    data_writer_factory_GetIids,
    data_writer_factory_GetRuntimeClassName,
    data_writer_factory_GetTrustLevel,
    data_writer_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( data_writer_factory_methods, IDataWriterFactory, struct data_writer_factory_statics, IActivationFactory_iface )

static HRESULT WINAPI data_writer_factory_methods_CreateDataWriter( IDataWriterFactory *iface,
                                                                   IOutputStream *output_stream,
                                                                   IDataWriter **data_writer )
{
    return data_writer_create( output_stream, data_writer );
}

static const struct IDataWriterFactoryVtbl data_writer_factory_methods_vtbl =
{
    data_writer_factory_methods_QueryInterface,
    data_writer_factory_methods_AddRef,
    data_writer_factory_methods_Release,
    data_writer_factory_methods_GetIids,
    data_writer_factory_methods_GetRuntimeClassName,
    data_writer_factory_methods_GetTrustLevel,
    data_writer_factory_methods_CreateDataWriter,
};


/* Windows aggregates the class default interface (IDataWriter) on the factory object;
 * the factory is not an instance: method calls fail. */
DEFINE_IINSPECTABLE_( dw_def, IDataWriter, struct data_writer_factory_statics, impl_from_IDataWriter_dw_def,
                      IDataWriter_iface, &impl->IActivationFactory_iface )

static HRESULT WINAPI dw_def_get_UnstoredBufferLength( IDataWriter *iface, UINT32 *value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_get_UnicodeEncoding( IDataWriter *iface, UnicodeEncoding *value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_put_UnicodeEncoding( IDataWriter *iface, UnicodeEncoding value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_get_ByteOrder( IDataWriter *iface, ByteOrder *value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_put_ByteOrder( IDataWriter *iface, ByteOrder value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteByte( IDataWriter *iface, BYTE value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteBytes( IDataWriter *iface, UINT32 value_size, BYTE *value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteBuffer( IDataWriter *iface, IBuffer *buffer ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteBufferRange( IDataWriter *iface, IBuffer *buffer, UINT32 start, UINT32 count ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteBoolean( IDataWriter *iface, boolean value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteGuid( IDataWriter *iface, GUID value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteInt16( IDataWriter *iface, INT16 value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteInt32( IDataWriter *iface, INT32 value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteInt64( IDataWriter *iface, INT64 value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteUInt16( IDataWriter *iface, UINT16 value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteUInt32( IDataWriter *iface, UINT32 value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteUInt64( IDataWriter *iface, UINT64 value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteSingle( IDataWriter *iface, FLOAT value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteDouble( IDataWriter *iface, DOUBLE value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteDateTime( IDataWriter *iface, DateTime value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteTimeSpan( IDataWriter *iface, TimeSpan value ) { return E_FAIL; }
static HRESULT WINAPI dw_def_WriteString( IDataWriter *iface, HSTRING value, UINT32 *code_unit_count ) { return E_FAIL; }
static HRESULT WINAPI dw_def_MeasureString( IDataWriter *iface, HSTRING value, UINT32 *code_unit_count ) { return E_FAIL; }
static HRESULT WINAPI dw_def_StoreAsync( IDataWriter *iface, __FIAsyncOperation_1_UINT32 **operation ) { return E_FAIL; }
static HRESULT WINAPI dw_def_FlushAsync( IDataWriter *iface, __FIAsyncOperation_1_boolean **operation ) { return E_FAIL; }
static HRESULT WINAPI dw_def_DetachBuffer( IDataWriter *iface, IBuffer **buffer ) { return E_FAIL; }
static HRESULT WINAPI dw_def_DetachStream( IDataWriter *iface, IOutputStream **output_stream ) { return E_FAIL; }

static const struct IDataWriterVtbl dw_def_v =
{
    dw_def_QueryInterface,
    dw_def_AddRef,
    dw_def_Release,
    dw_def_GetIids,
    dw_def_GetRuntimeClassName,
    dw_def_GetTrustLevel,
    dw_def_get_UnstoredBufferLength,
    dw_def_get_UnicodeEncoding,
    dw_def_put_UnicodeEncoding,
    dw_def_get_ByteOrder,
    dw_def_put_ByteOrder,
    dw_def_WriteByte,
    dw_def_WriteBytes,
    dw_def_WriteBuffer,
    dw_def_WriteBufferRange,
    dw_def_WriteBoolean,
    dw_def_WriteGuid,
    dw_def_WriteInt16,
    dw_def_WriteInt32,
    dw_def_WriteInt64,
    dw_def_WriteUInt16,
    dw_def_WriteUInt32,
    dw_def_WriteUInt64,
    dw_def_WriteSingle,
    dw_def_WriteDouble,
    dw_def_WriteDateTime,
    dw_def_WriteTimeSpan,
    dw_def_WriteString,
    dw_def_MeasureString,
    dw_def_StoreAsync,
    dw_def_FlushAsync,
    dw_def_DetachBuffer,
    dw_def_DetachStream,
};

static struct data_writer_factory_statics data_writer_factory_obj =
{
    {&data_writer_factory_vtbl},
    {&data_writer_factory_methods_vtbl},
    {&dw_def_v},
};

IActivationFactory *data_writer_factory = &data_writer_factory_obj.IActivationFactory_iface;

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

void streams_object_init( void )
{
    winrt_obj_init_flat_refs( &buffer_statics_obj.core, &buffer_statics_type,
                              &buffer_statics_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &in_memory_stream_factory_obj.core, &in_memory_stream_factory_type,
                              &in_memory_stream_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &data_reader_statics_obj.core, &data_reader_statics_type,
                              &data_reader_statics_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &data_writer_factory_obj.core, &data_writer_factory_type,
                              &data_writer_factory_obj.IActivationFactory_iface, 1 );
    /* RandomAccessStreamReference factory starts at visible refcount 0. */
    winrt_obj_init_flat_refs( &stream_ref_statics_obj.core, &stream_ref_factory_type,
                              &stream_ref_statics_obj.IActivationFactory_iface, 0 );
    winrt_obj_init_flat_refs( &ras_statics_obj.core, &ras_statics_type,
                              &ras_statics_obj.IActivationFactory_iface, 1 );
}
