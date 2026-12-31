/* WinRT Windows.Storage.Streams DataWriter Implementation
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
            struct in_memory_stream *stream = in_memory_stream_from_output( impl->output_stream );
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

void data_writer_factory_init( void )
{
    winrt_obj_init_flat_refs( &data_writer_factory_obj.core, &data_writer_factory_type,
                              &data_writer_factory_obj.IActivationFactory_iface, 1 );
}
