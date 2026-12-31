/* WinRT Windows.Storage.Streams DataReader Implementation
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
            struct in_memory_stream *stream = in_memory_stream_from_input( impl->input_stream );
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

void data_reader_statics_init( void )
{
    winrt_obj_init_flat_refs( &data_reader_statics_obj.core, &data_reader_statics_type,
                              &data_reader_statics_obj.IActivationFactory_iface, 1 );
}
