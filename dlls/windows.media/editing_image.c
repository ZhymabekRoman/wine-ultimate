/* WinRT Windows.Media.Editing Implementation
 *
 * Copyright (C) 2026 Wine Developers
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

#include "editing_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(media);

static const struct winrt_type image_stream_type;
static const struct winrt_type read_buffer_async_op_type;
static const struct winrt_type thumbnail_async_op_type;

static const GUID guid_IAsyncOperation_ImageStream = {0xde31c9e8, 0xa5ae, 0x39fb, {0x97, 0x50, 0x05, 0xe5, 0x4d, 0x9d, 0x26, 0x66}};
static const GUID guid_IBufferByteAccess        = {0x905a0fef, 0xbc53, 0x11df, {0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda}};

#pragma pack(push, 1)
struct bmp_image
{
    BITMAPFILEHEADER bfh;
    BITMAPINFOHEADER bih;
    BYTE pixels[16 * 16 * 4];
};
#pragma pack(pop)

static void init_bmp_image( struct bmp_image *bmp )
{
    memset( bmp, 0, sizeof(*bmp) );
    bmp->bfh.bfType = 0x4D42; /* 'BM' */
    bmp->bfh.bfSize = sizeof(*bmp);
    bmp->bfh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    bmp->bih.biSize = sizeof(BITMAPINFOHEADER);
    bmp->bih.biWidth = 16;
    bmp->bih.biHeight = 16;
    bmp->bih.biPlanes = 1;
    bmp->bih.biBitCount = 32;
    bmp->bih.biCompression = BI_RGB;
    bmp->bih.biSizeImage = sizeof(bmp->pixels);
    /* Fill with opaque neutral gray so decoding doesn't produce an empty transparent buffer */
    memset( bmp->pixels, 0x80, sizeof(bmp->pixels) );
}

/* --- image_stream --- */

struct image_stream
{
    const void *vtbl_ras;
    const void *vtbl_stream;
    const void *vtbl_async_info;
    struct winrt_obj core;
    struct bmp_image bmp;
    UINT64 pos;
};

/* --- read_buffer_async_op --- */

struct read_buffer_async_op
{
    const void *vtbl_op;
    const void *vtbl_info;
    struct winrt_obj core;
    void *buffer;
    void *completed_handler;
};

static HRESULT WINAPI read_buffer_op_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct read_buffer_async_op *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI read_buffer_op_AddRef( void *iface )
{
    struct read_buffer_async_op *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI read_buffer_op_Release( void *iface )
{
    struct read_buffer_async_op *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI read_buffer_op_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &read_buffer_async_op_type, c, i );
}
static HRESULT WINAPI read_buffer_op_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.IAsyncOperationWithProgress`2<Windows.Storage.Streams.IBuffer, UInt32>", 87, n );
}
static HRESULT WINAPI read_buffer_op_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI read_buffer_op_put_Progress( void *iface, void *h ) { return S_OK; }
static HRESULT WINAPI read_buffer_op_get_Progress( void *iface, void **h ) { if (h) *h = NULL; return S_OK; }
static HRESULT WINAPI read_buffer_op_put_Completed( void *iface, void *handler )
{
    if (handler)
    {
        void **vtbl = *(void ***)handler;
        HRESULT (STDMETHODCALLTYPE *invoke)(void *, void *, UINT32) = (void *)vtbl[3];
        if (invoke) invoke( handler, iface, AsyncStatus_Completed );
    }
    return S_OK;
}
static HRESULT WINAPI read_buffer_op_get_Completed( void *iface, void **handler ) { if (handler) *handler = NULL; return S_OK; }
static HRESULT WINAPI read_buffer_op_GetResults( void *iface, void **results )
{
    struct read_buffer_async_op *impl = iface;
    if (results) *results = impl->buffer;
    return S_OK;
}

static const void *read_buffer_op_vtbl[] =
{
    read_buffer_op_QueryInterface,
    read_buffer_op_AddRef,
    read_buffer_op_Release,
    read_buffer_op_GetIids,
    read_buffer_op_GetRuntimeClassName,
    read_buffer_op_GetTrustLevel,
    read_buffer_op_put_Progress,
    read_buffer_op_get_Progress,
    read_buffer_op_put_Completed,
    read_buffer_op_get_Completed,
    read_buffer_op_GetResults,
};

static HRESULT WINAPI read_buffer_info_QueryInterface( void *iface, REFIID iid, void **out )
{
    void *op = (void *)((BYTE *)iface - sizeof(void *));
    return read_buffer_op_QueryInterface( op, iid, out );
}
static ULONG WINAPI read_buffer_info_AddRef( void *iface )
{
    struct read_buffer_async_op *impl = (struct read_buffer_async_op *)((BYTE *)iface - sizeof(void *));
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI read_buffer_info_Release( void *iface )
{
    struct read_buffer_async_op *impl = (struct read_buffer_async_op *)((BYTE *)iface - sizeof(void *));
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI read_buffer_info_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &read_buffer_async_op_type, c, i );
}
static HRESULT WINAPI read_buffer_info_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.IAsyncInfo", 29, n );
}
static HRESULT WINAPI read_buffer_info_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI read_buffer_info_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI read_buffer_info_get_Status( void *iface, UINT32 *st ) { if (st) *st = AsyncStatus_Completed; return S_OK; }
static HRESULT WINAPI read_buffer_info_get_ErrorCode( void *iface, HRESULT *ec ) { if (ec) *ec = S_OK; return S_OK; }
static HRESULT WINAPI read_buffer_info_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI read_buffer_info_Close( void *iface ) { return S_OK; }

static const void *read_buffer_info_vtbl[] =
{
    read_buffer_info_QueryInterface,
    read_buffer_info_AddRef,
    read_buffer_info_Release,
    read_buffer_info_GetIids,
    read_buffer_info_GetRuntimeClassName,
    read_buffer_info_GetTrustLevel,
    read_buffer_info_get_Id,
    read_buffer_info_get_Status,
    read_buffer_info_get_ErrorCode,
    read_buffer_info_Cancel,
    read_buffer_info_Close,
};

static HRESULT create_read_buffer_async_op( void *buffer, void **out )
{
    struct read_buffer_async_op *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->vtbl_op = read_buffer_op_vtbl;
    impl->vtbl_info = read_buffer_info_vtbl;
    winrt_obj_init_flat( &impl->core, &read_buffer_async_op_type, &impl->vtbl_op );
    impl->buffer = buffer;
    *out = impl;
    return S_OK;
}

static void WINAPI image_stream_destroy( struct winrt_obj *obj )
{
    struct image_stream *impl = CONTAINING_RECORD( obj, struct image_stream, core );
    free( impl );
}

static HRESULT WINAPI image_stream_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct image_stream *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI image_stream_AddRef( void *iface )
{
    struct image_stream *impl = iface;
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI image_stream_Release( void *iface )
{
    struct image_stream *impl = iface;
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI image_stream_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &image_stream_type, c, i );
}
static HRESULT WINAPI image_stream_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Graphics.Imaging.ImageStream", 35, n );
}
static HRESULT WINAPI image_stream_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT WINAPI image_stream_get_Size( void *iface, UINT64 *value )
{
    if (value) *value = sizeof(struct bmp_image);
    return S_OK;
}
static HRESULT WINAPI image_stream_put_Size( void *iface, UINT64 value ) { return S_OK; }

static HRESULT WINAPI image_stream_GetInputStreamAt( void *iface, UINT64 position, void **stream )
{
    if (stream)
    {
        *stream = iface;
        image_stream_AddRef( iface );
    }
    return S_OK;
}

static HRESULT WINAPI image_stream_GetOutputStreamAt( void *iface, UINT64 position, void **stream )
{
    if (stream)
    {
        *stream = iface;
        image_stream_AddRef( iface );
    }
    return S_OK;
}

static HRESULT WINAPI image_stream_get_Position( void *iface, UINT64 *value )
{
    struct image_stream *impl = iface;
    if (value) *value = impl->pos;
    return S_OK;
}

static HRESULT WINAPI image_stream_Seek( void *iface, UINT64 position )
{
    struct image_stream *impl = iface;
    impl->pos = min( position, sizeof(struct bmp_image) );
    return S_OK;
}

static HRESULT create_image_stream( void **out );

static HRESULT WINAPI image_stream_CloneStream( void *iface, void **stream )
{
    return create_image_stream( stream );
}

static HRESULT WINAPI image_stream_get_CanRead( void *iface, boolean *value )
{
    if (value) *value = TRUE;
    return S_OK;
}

static HRESULT WINAPI image_stream_get_CanWrite( void *iface, boolean *value )
{
    if (value) *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI image_stream_Close( void *iface ) { return S_OK; }

static HRESULT WINAPI image_stream_ReadAsync( void *iface, void *buffer, UINT32 count, UINT32 options, void **op )
{
    struct image_stream *impl = iface;
    IBufferByteAccess *byte_access;
    BYTE *dst = NULL;
    UINT32 to_read;

    TRACE( "iface %p, buffer %p, count %u, options %u, op %p\n", iface, buffer, count, options, op );

    to_read = min( count, (UINT32)(sizeof(struct bmp_image) - impl->pos) );
    if (buffer && SUCCEEDED( IUnknown_QueryInterface( (IUnknown *)buffer, &guid_IBufferByteAccess, (void **)&byte_access ) ))
    {
        if (SUCCEEDED( IBufferByteAccess_Buffer( byte_access, &dst ) ) && dst && to_read)
        {
            memcpy( dst, (BYTE *)&impl->bmp + impl->pos, to_read );
            impl->pos += to_read;
        }
        IBufferByteAccess_Release( byte_access );
        IBuffer_put_Length( (IBuffer *)buffer, to_read );
    }

    return create_read_buffer_async_op( buffer, op );
}

static HRESULT WINAPI image_stream_WriteAsync( void *iface, void *buffer, void **op ) { return E_NOTIMPL; }
static HRESULT WINAPI image_stream_FlushAsync( void *iface, void **op ) { return S_OK; }

static HRESULT WINAPI image_stream_get_ContentType( void *iface, HSTRING *value )
{
    return WindowsCreateString( L"image/bmp", 9, value );
}

static const void *image_stream_ras_vtbl[] =
{
    image_stream_QueryInterface,
    image_stream_AddRef,
    image_stream_Release,
    image_stream_GetIids,
    image_stream_GetRuntimeClassName,
    image_stream_GetTrustLevel,
    image_stream_Close,
    image_stream_ReadAsync,
    image_stream_WriteAsync,
    image_stream_FlushAsync,
    image_stream_get_ContentType,
    image_stream_get_Size,
    image_stream_put_Size,
    image_stream_GetInputStreamAt,
    image_stream_GetOutputStreamAt,
    image_stream_get_Position,
    image_stream_Seek,
    image_stream_CloneStream,
    image_stream_get_CanRead,
    image_stream_get_CanWrite,
};

static inline struct image_stream *impl_from_IStream( void *iface )
{
    return (struct image_stream *)((BYTE *)iface - sizeof(void *));
}

static HRESULT WINAPI stream_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct image_stream *impl = impl_from_IStream( iface );
    return image_stream_QueryInterface( impl, iid, out );
}
static ULONG WINAPI stream_AddRef( void *iface )
{
    struct image_stream *impl = impl_from_IStream( iface );
    return image_stream_AddRef( impl );
}
static ULONG WINAPI stream_Release( void *iface )
{
    struct image_stream *impl = impl_from_IStream( iface );
    return image_stream_Release( impl );
}

static HRESULT WINAPI stream_Read( void *iface, void *pv, ULONG cb, ULONG *read_bytes )
{
    struct image_stream *impl = impl_from_IStream( iface );
    ULONG to_read = min( cb, (ULONG)(sizeof(struct bmp_image) - impl->pos) );
    if (to_read && pv)
    {
        memcpy( pv, (BYTE *)&impl->bmp + impl->pos, to_read );
        impl->pos += to_read;
    }
    if (read_bytes) *read_bytes = to_read;
    return S_OK;
}

static HRESULT WINAPI stream_Write( void *iface, const void *pv, ULONG cb, ULONG *written )
{
    if (written) *written = 0;
    return E_NOTIMPL;
}

static HRESULT WINAPI stream_Seek( void *iface, LARGE_INTEGER dlibMove, DWORD dwOrigin, ULARGE_INTEGER *plibNewPosition )
{
    struct image_stream *impl = impl_from_IStream( iface );
    LONGLONG new_pos = 0;

    switch (dwOrigin)
    {
    case STREAM_SEEK_SET: new_pos = dlibMove.QuadPart; break;
    case STREAM_SEEK_CUR: new_pos = impl->pos + dlibMove.QuadPart; break;
    case STREAM_SEEK_END: new_pos = sizeof(struct bmp_image) + dlibMove.QuadPart; break;
    }
    if (new_pos < 0) new_pos = 0;
    impl->pos = min( (UINT64)new_pos, sizeof(struct bmp_image) );
    if (plibNewPosition) plibNewPosition->QuadPart = impl->pos;
    return S_OK;
}

static HRESULT WINAPI stream_SetSize( void *iface, ULARGE_INTEGER libNewSize ) { return S_OK; }
static HRESULT WINAPI stream_CopyTo( void *iface, IStream *pstm, ULARGE_INTEGER cb, ULARGE_INTEGER *pcbRead, ULARGE_INTEGER *pcbWritten ) { return E_NOTIMPL; }
static HRESULT WINAPI stream_Commit( void *iface, DWORD grfCommitFlags ) { return S_OK; }
static HRESULT WINAPI stream_Revert( void *iface ) { return S_OK; }
static HRESULT WINAPI stream_LockRegion( void *iface, ULARGE_INTEGER libOffset, ULARGE_INTEGER cb, DWORD dwLockType ) { return S_OK; }
static HRESULT WINAPI stream_UnlockRegion( void *iface, ULARGE_INTEGER libOffset, ULARGE_INTEGER cb, DWORD dwLockType ) { return S_OK; }
static HRESULT WINAPI stream_Stat( void *iface, STATSTG *pstatstg, DWORD grfStatFlag )
{
    if (!pstatstg) return E_POINTER;
    memset( pstatstg, 0, sizeof(*pstatstg) );
    pstatstg->type = STGTY_STREAM;
    pstatstg->cbSize.QuadPart = sizeof(struct bmp_image);
    return S_OK;
}
static HRESULT WINAPI stream_Clone( void *iface, IStream **ppstm )
{
    return create_image_stream( (void **)ppstm );
}

static const void *image_stream_stream_vtbl[] =
{
    stream_QueryInterface,
    stream_AddRef,
    stream_Release,
    stream_Read,
    stream_Write,
    stream_Seek,
    stream_SetSize,
    stream_CopyTo,
    stream_Commit,
    stream_Revert,
    stream_LockRegion,
    stream_UnlockRegion,
    stream_Stat,
    stream_Clone,
};

static HRESULT create_image_stream( void **out )
{
    struct image_stream *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->vtbl_ras = image_stream_ras_vtbl;
    impl->vtbl_stream = image_stream_stream_vtbl;
    winrt_obj_init_flat( &impl->core, &image_stream_type, &impl->vtbl_ras );
    init_bmp_image( &impl->bmp );
    *out = impl;
    return S_OK;
}

/* --- thumbnail_async_op (IAsyncOperation<ImageStream*>) --- */

struct thumbnail_async_op
{
    const void *vtbl_op;
    const void *vtbl_info;
    struct winrt_obj core;
    void *stream;
};

static HRESULT WINAPI thumb_op_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct thumbnail_async_op *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI thumb_op_AddRef( void *iface )
{
    struct thumbnail_async_op *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI thumb_op_Release( void *iface )
{
    struct thumbnail_async_op *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI thumb_op_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &thumbnail_async_op_type, c, i );
}
static HRESULT WINAPI thumb_op_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.IAsyncOperation`1<Windows.Graphics.Imaging.ImageStream>", 69, n );
}
static HRESULT WINAPI thumb_op_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI thumb_op_put_Completed( void *iface, void *handler )
{
    if (handler)
    {
        void **vtbl = *(void ***)handler;
        HRESULT (STDMETHODCALLTYPE *invoke)(void *, void *, UINT32) = (void *)vtbl[3];
        if (invoke) invoke( handler, iface, AsyncStatus_Completed );
    }
    return S_OK;
}
static HRESULT WINAPI thumb_op_get_Completed( void *iface, void **handler ) { if (handler) *handler = NULL; return S_OK; }
static HRESULT WINAPI thumb_op_GetResults( void *iface, void **results )
{
    struct thumbnail_async_op *impl = iface;
    if (results) *results = impl->stream;
    return S_OK;
}

static const void *thumb_op_vtbl[] =
{
    thumb_op_QueryInterface,
    thumb_op_AddRef,
    thumb_op_Release,
    thumb_op_GetIids,
    thumb_op_GetRuntimeClassName,
    thumb_op_GetTrustLevel,
    thumb_op_put_Completed,
    thumb_op_get_Completed,
    thumb_op_GetResults,
};

static HRESULT WINAPI thumb_info_QueryInterface( void *iface, REFIID iid, void **out )
{
    void *op = (void *)((BYTE *)iface - sizeof(void *));
    return thumb_op_QueryInterface( op, iid, out );
}
static ULONG WINAPI thumb_info_AddRef( void *iface )
{
    struct thumbnail_async_op *impl = (struct thumbnail_async_op *)((BYTE *)iface - sizeof(void *));
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI thumb_info_Release( void *iface )
{
    struct thumbnail_async_op *impl = (struct thumbnail_async_op *)((BYTE *)iface - sizeof(void *));
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI thumb_info_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &thumbnail_async_op_type, c, i );
}
static HRESULT WINAPI thumb_info_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.IAsyncInfo", 29, n );
}
static HRESULT WINAPI thumb_info_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI thumb_info_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI thumb_info_get_Status( void *iface, UINT32 *st ) { if (st) *st = AsyncStatus_Completed; return S_OK; }
static HRESULT WINAPI thumb_info_get_ErrorCode( void *iface, HRESULT *ec ) { if (ec) *ec = S_OK; return S_OK; }
static HRESULT WINAPI thumb_info_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI thumb_info_Close( void *iface ) { return S_OK; }

static const void *thumb_info_vtbl[] =
{
    thumb_info_QueryInterface,
    thumb_info_AddRef,
    thumb_info_Release,
    thumb_info_GetIids,
    thumb_info_GetRuntimeClassName,
    thumb_info_GetTrustLevel,
    thumb_info_get_Id,
    thumb_info_get_Status,
    thumb_info_get_ErrorCode,
    thumb_info_Cancel,
    thumb_info_Close,
};

HRESULT create_thumbnail_async_op( void **out )
{
    struct thumbnail_async_op *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->vtbl_op = thumb_op_vtbl;
    impl->vtbl_info = thumb_info_vtbl;
    winrt_obj_init_flat( &impl->core, &thumbnail_async_op_type, &impl->vtbl_op );
    create_image_stream( &impl->stream );
    *out = impl;
    return S_OK;
}

static const struct winrt_flat_face_entry image_stream_faces[] =
{
    { &IID_IRandomAccessStreamWithContentType, offsetof( struct image_stream, vtbl_ras ) },
    { &IID_IRandomAccessStream, offsetof( struct image_stream, vtbl_ras ) },
    { &IID_IInputStream, offsetof( struct image_stream, vtbl_ras ) },
    { &IID_IOutputStream, offsetof( struct image_stream, vtbl_ras ) },
    { &IID_IContentTypeProvider, offsetof( struct image_stream, vtbl_ras ) },
    { &IID_IClosable, offsetof( struct image_stream, vtbl_ras ) },
    { &IID_IStream, offsetof( struct image_stream, vtbl_stream ) },
    { &IID_ISequentialStream, offsetof( struct image_stream, vtbl_stream ) },
};
static const struct winrt_type image_stream_type =
{
    "Windows.Graphics.Imaging.ImageStream",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, image_stream_destroy, NULL, 0,
    image_stream_faces, ARRAY_SIZE( image_stream_faces ),
};

static const struct winrt_flat_face_entry read_buffer_async_op_faces[] =
{
    { &IID_IAsyncOperationWithProgress_IBuffer_UINT32, offsetof( struct read_buffer_async_op, vtbl_op ) },
    { &IID_IAsyncInfo, offsetof( struct read_buffer_async_op, vtbl_info ) },
};
static const struct winrt_type read_buffer_async_op_type =
{
    "Windows.Foundation.IAsyncOperationWithProgress`2<Windows.Storage.Streams.IBuffer, UInt32>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    read_buffer_async_op_faces, ARRAY_SIZE( read_buffer_async_op_faces ),
};

static const struct winrt_flat_face_entry thumbnail_async_op_faces[] =
{
    { &guid_IAsyncOperation_ImageStream, offsetof( struct thumbnail_async_op, vtbl_op ) },
    { &IID_IAsyncInfo, offsetof( struct thumbnail_async_op, vtbl_info ) },
};
static const struct winrt_type thumbnail_async_op_type =
{
    "Windows.Foundation.IAsyncOperation`1<Windows.Graphics.Imaging.ImageStream>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    thumbnail_async_op_faces, ARRAY_SIZE( thumbnail_async_op_faces ),
};
