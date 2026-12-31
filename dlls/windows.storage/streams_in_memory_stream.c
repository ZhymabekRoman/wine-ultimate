/* WinRT Windows.Storage.Streams InMemoryRandomAccessStream Implementation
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

#define PTRACE(...) fprintf( stderr, "ST8 " __VA_ARGS__ )

/* -------------------------------------------------------------------------- */
/* InMemoryRandomAccessStream Implementation                                  */
/* -------------------------------------------------------------------------- */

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

const struct IInputStreamVtbl in_memory_stream_input_vtbl =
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

HRESULT in_memory_stream_write_raw( struct in_memory_stream *impl, const BYTE *src, UINT32 len )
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

const struct IOutputStreamVtbl in_memory_stream_output_vtbl =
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

void in_memory_stream_factory_init( void )
{
    winrt_obj_init_flat_refs( &in_memory_stream_factory_obj.core, &in_memory_stream_factory_type,
                              &in_memory_stream_factory_obj.IActivationFactory_iface, 1 );
}
