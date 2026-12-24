/* WinRT Windows.Storage Implementation
 *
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

#include <string.h>
#include <wchar.h>

#include "private.h"
#include "objbase.h"

WINE_DEFAULT_DEBUG_CHANNEL(storage);

/* -------------------------------------------------------------------------- */
/* FileIO & PathIO implementation                                             */
/* -------------------------------------------------------------------------- */

struct file_io_statics
{
    IActivationFactory IActivationFactory_iface;
    IFileIOStatics IFileIOStatics_iface;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry file_io_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct file_io_statics, IActivationFactory_iface ) },
    { &IID_IFileIOStatics, offsetof( struct file_io_statics, IFileIOStatics_iface ) },
};
static const GUID *const file_io_statics_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type file_io_statics_type =
{
    "Windows.Storage.FileIO", NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, file_io_statics_reject_iids, ARRAY_SIZE( file_io_statics_reject_iids ),
    file_io_statics_faces, ARRAY_SIZE( file_io_statics_faces ),
};

static inline struct file_io_statics *impl_from_IActivationFactory_FileIO( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct file_io_statics, IActivationFactory_iface );
}

static HRESULT WINAPI file_io_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct file_io_statics *impl = impl_from_IActivationFactory_FileIO( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI file_io_factory_AddRef( IActivationFactory *iface )
{
    struct file_io_statics *impl = impl_from_IActivationFactory_FileIO( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI file_io_factory_Release( IActivationFactory *iface )
{
    struct file_io_statics *impl = impl_from_IActivationFactory_FileIO( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI file_io_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &file_io_statics_type, iid_count, iids );
}

static HRESULT WINAPI file_io_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.FileIO", 22, class_name );
}

static HRESULT WINAPI file_io_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI file_io_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl file_io_factory_vtbl =
{
    file_io_factory_QueryInterface,
    file_io_factory_AddRef,
    file_io_factory_Release,
    file_io_factory_GetIids,
    file_io_factory_GetRuntimeClassName,
    file_io_factory_GetTrustLevel,
    file_io_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( file_io_statics, IFileIOStatics, struct file_io_statics, IActivationFactory_iface )

static HRESULT file_get_path( IStorageFile *file, WCHAR *path, DWORD max_len )
{
    IStorageItem *item = NULL;
    HSTRING path_str = NULL;
    const WCHAR *raw;
    HRESULT hr;

    if (FAILED(hr = IStorageFile_QueryInterface( file, &IID_IStorageItem, (void **)&item )))
        return hr;

    hr = IStorageItem_get_Path( item, &path_str );
    IStorageItem_Release( item );
    if (FAILED(hr)) return hr;

    raw = WindowsGetStringRawBuffer( path_str, NULL );
    lstrcpynW( path, raw, max_len );
    WindowsDeleteString( path_str );
    return S_OK;
}

static HRESULT file_io_read_text( const WCHAR *path, HSTRING *out_str )
{
    BYTE *bytes = NULL;
    DWORD size = 0;
    int len;
    WCHAR *wbuf;
    HRESULT hr;

    if (FAILED(hr = read_file_bytes( path, &bytes, &size )))
        return hr;

    if (!size)
    {
        free( bytes );
        return WindowsCreateString( L"", 0, out_str );
    }

    /* Convert UTF-8 to WCHAR */
    len = MultiByteToWideChar( CP_UTF8, 0, (char *)bytes, size, NULL, 0 );
    wbuf = malloc( (len + 1) * sizeof(WCHAR) );
    if (!wbuf)
    {
        free( bytes );
        return E_OUTOFMEMORY;
    }
    MultiByteToWideChar( CP_UTF8, 0, (char *)bytes, size, wbuf, len );
    wbuf[len] = 0;
    free( bytes );

    hr = WindowsCreateString( wbuf, len, out_str );
    free( wbuf );
    return hr;
}

static HRESULT file_io_write_text( const WCHAR *path, HSTRING contents, BOOL append )
{
    const WCHAR *raw = WindowsGetStringRawBuffer( contents, NULL );
    int len;
    char *utf8;
    HRESULT hr;

    len = WideCharToMultiByte( CP_UTF8, 0, raw, -1, NULL, 0, NULL, NULL );
    utf8 = malloc( len );
    if (!utf8) return E_OUTOFMEMORY;
    WideCharToMultiByte( CP_UTF8, 0, raw, -1, utf8, len, NULL, NULL );

    hr = write_file_bytes( path, (const BYTE *)utf8, len > 0 ? len - 1 : 0, append );
    free( utf8 );
    return hr;
}

static HRESULT WINAPI file_io_statics_ReadTextAsync( IFileIOStatics *iface, IStorageFile *file,
                                                    IAsyncOperation_HSTRING **operation )
{
    WCHAR path[STORAGE_MAX_PATH];
    HSTRING str;
    HRESULT hr;

    if (!file || !operation) return E_POINTER;
    if (FAILED(hr = file_get_path( file, path, STORAGE_MAX_PATH ))) return hr;
    if (FAILED(hr = file_io_read_text( path, &str ))) return hr;

    hr = async_operation_hstring_create( L"Windows.Foundation.IAsyncOperation`1<String>", str, operation );
    if (FAILED(hr)) WindowsDeleteString( str );
    return hr;
}

static HRESULT WINAPI file_io_statics_ReadTextWithEncodingAsync( IFileIOStatics *iface, IStorageFile *file,
                                                                UnicodeEncoding encoding,
                                                                IAsyncOperation_HSTRING **operation )
{
    return IFileIOStatics_ReadTextAsync( iface, file, operation );
}

static HRESULT WINAPI file_io_statics_WriteTextAsync( IFileIOStatics *iface, IStorageFile *file,
                                                     HSTRING contents, IAsyncAction **operation )
{
    WCHAR path[STORAGE_MAX_PATH];
    HRESULT hr;

    if (!file || !operation) return E_POINTER;
    if (FAILED(hr = file_get_path( file, path, STORAGE_MAX_PATH ))) return hr;
    if (FAILED(hr = file_io_write_text( path, contents, FALSE ))) return hr;

    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

static HRESULT WINAPI file_io_statics_WriteTextWithEncodingAsync( IFileIOStatics *iface, IStorageFile *file,
                                                                 HSTRING contents, UnicodeEncoding encoding,
                                                                 IAsyncAction **operation )
{
    return IFileIOStatics_WriteTextAsync( iface, file, contents, operation );
}

static HRESULT WINAPI file_io_statics_AppendTextAsync( IFileIOStatics *iface, IStorageFile *file,
                                                      HSTRING contents, IAsyncAction **operation )
{
    WCHAR path[STORAGE_MAX_PATH];
    HRESULT hr;

    if (!file || !operation) return E_POINTER;
    if (FAILED(hr = file_get_path( file, path, STORAGE_MAX_PATH ))) return hr;
    if (FAILED(hr = file_io_write_text( path, contents, TRUE ))) return hr;

    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

static HRESULT WINAPI file_io_statics_AppendTextWithEncodingAsync( IFileIOStatics *iface, IStorageFile *file,
                                                                  HSTRING contents, UnicodeEncoding encoding,
                                                                  IAsyncAction **operation )
{
    return IFileIOStatics_AppendTextAsync( iface, file, contents, operation );
}

static HRESULT WINAPI file_io_statics_ReadLinesAsync( IFileIOStatics *iface, IStorageFile *file,
                                                     IAsyncOperation_IVector_HSTRING **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI file_io_statics_ReadLinesWithEncodingAsync( IFileIOStatics *iface, IStorageFile *file,
                                                                 UnicodeEncoding encoding,
                                                                 IAsyncOperation_IVector_HSTRING **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI file_io_statics_WriteLinesAsync( IFileIOStatics *iface, IStorageFile *file,
                                                      IIterable_HSTRING *lines, IAsyncAction **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI file_io_statics_WriteLinesWithEncodingAsync( IFileIOStatics *iface, IStorageFile *file,
                                                                  IIterable_HSTRING *lines, UnicodeEncoding encoding,
                                                                  IAsyncAction **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI file_io_statics_AppendLinesAsync( IFileIOStatics *iface, IStorageFile *file,
                                                       IIterable_HSTRING *lines, IAsyncAction **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI file_io_statics_AppendLinesWithEncodingAsync( IFileIOStatics *iface, IStorageFile *file,
                                                                   IIterable_HSTRING *lines, UnicodeEncoding encoding,
                                                                   IAsyncAction **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI file_io_statics_ReadBufferAsync( IFileIOStatics *iface, IStorageFile *file,
                                                      IAsyncOperation_IBuffer **operation )
{
    WCHAR path[STORAGE_MAX_PATH];
    BYTE *bytes = NULL;
    DWORD size = 0;
    IBuffer *buf = NULL;
    IBufferByteAccess *access = NULL;
    BYTE *dest = NULL;
    HRESULT hr;

    if (!file || !operation) return E_POINTER;
    if (FAILED(hr = file_get_path( file, path, STORAGE_MAX_PATH ))) return hr;
    if (FAILED(hr = read_file_bytes( path, &bytes, &size ))) return hr;

    if (FAILED(hr = buffer_create( size, &buf )))
    {
        free( bytes );
        return hr;
    }

    if (SUCCEEDED(IBuffer_QueryInterface( buf, &IID_IBufferByteAccess, (void **)&access )))
    {
        if (SUCCEEDED(IBufferByteAccess_Buffer( access, &dest )) && dest && size)
            memcpy( dest, bytes, size );
        IBufferByteAccess_Release( access );
    }
    IBuffer_put_Length( buf, size );
    free( bytes );

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_IBuffer,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.Streams.IBuffer>",
                                            (IInspectable *)buf, (void **)operation );
    IBuffer_Release( buf );
    return hr;
}

static HRESULT WINAPI file_io_statics_WriteBufferAsync( IFileIOStatics *iface, IStorageFile *file,
                                                       IBuffer *buffer, IAsyncAction **operation )
{
    WCHAR path[STORAGE_MAX_PATH];
    IBufferByteAccess *access = NULL;
    BYTE *data = NULL;
    UINT32 len = 0;
    HRESULT hr;

    if (!file || !buffer || !operation) return E_POINTER;
    if (FAILED(hr = file_get_path( file, path, STORAGE_MAX_PATH ))) return hr;

    IBuffer_get_Length( buffer, &len );
    if (FAILED(hr = IBuffer_QueryInterface( buffer, &IID_IBufferByteAccess, (void **)&access )))
        return hr;

    hr = IBufferByteAccess_Buffer( access, &data );
    IBufferByteAccess_Release( access );
    if (FAILED(hr)) return hr;

    if (FAILED(hr = write_file_bytes( path, data, len, FALSE )))
        return hr;

    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

static HRESULT WINAPI file_io_statics_WriteBytesAsync( IFileIOStatics *iface, IStorageFile *file,
                                                      UINT32 count, BYTE *values, IAsyncAction **operation )
{
    WCHAR path[STORAGE_MAX_PATH];
    HRESULT hr;

    if (!file || !operation) return E_POINTER;
    if (FAILED(hr = file_get_path( file, path, STORAGE_MAX_PATH ))) return hr;
    if (FAILED(hr = write_file_bytes( path, values, count, FALSE ))) return hr;

    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

static const struct IFileIOStaticsVtbl file_io_statics_vtbl =
{
    file_io_statics_QueryInterface,
    file_io_statics_AddRef,
    file_io_statics_Release,
    file_io_statics_GetIids,
    file_io_statics_GetRuntimeClassName,
    file_io_statics_GetTrustLevel,
    file_io_statics_ReadTextAsync,
    file_io_statics_ReadTextWithEncodingAsync,
    file_io_statics_WriteTextAsync,
    file_io_statics_WriteTextWithEncodingAsync,
    file_io_statics_AppendTextAsync,
    file_io_statics_AppendTextWithEncodingAsync,
    file_io_statics_ReadLinesAsync,
    file_io_statics_ReadLinesWithEncodingAsync,
    file_io_statics_WriteLinesAsync,
    file_io_statics_WriteLinesWithEncodingAsync,
    file_io_statics_AppendLinesAsync,
    file_io_statics_AppendLinesWithEncodingAsync,
    file_io_statics_ReadBufferAsync,
    file_io_statics_WriteBufferAsync,
    file_io_statics_WriteBytesAsync,
};

static struct file_io_statics file_io_statics_obj =
{
    {&file_io_factory_vtbl},
    {&file_io_statics_vtbl},
};

IActivationFactory *file_io_factory = &file_io_statics_obj.IActivationFactory_iface;

/* -------------------------------------------------------------------------- */
/* PathIO Statics                                                             */
/* -------------------------------------------------------------------------- */

struct path_io_statics
{
    IActivationFactory IActivationFactory_iface;
    IPathIOStatics IPathIOStatics_iface;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry path_io_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct path_io_statics, IActivationFactory_iface ) },
    { &IID_IPathIOStatics, offsetof( struct path_io_statics, IPathIOStatics_iface ) },
};
static const GUID *const path_io_statics_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type path_io_statics_type =
{
    "Windows.Storage.PathIO", NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, path_io_statics_reject_iids, ARRAY_SIZE( path_io_statics_reject_iids ),
    path_io_statics_faces, ARRAY_SIZE( path_io_statics_faces ),
};

static inline struct path_io_statics *impl_from_IActivationFactory_PathIO( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct path_io_statics, IActivationFactory_iface );
}

static HRESULT WINAPI path_io_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct path_io_statics *impl = impl_from_IActivationFactory_PathIO( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI path_io_factory_AddRef( IActivationFactory *iface )
{
    struct path_io_statics *impl = impl_from_IActivationFactory_PathIO( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI path_io_factory_Release( IActivationFactory *iface )
{
    struct path_io_statics *impl = impl_from_IActivationFactory_PathIO( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI path_io_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &path_io_statics_type, iid_count, iids );
}

static HRESULT WINAPI path_io_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.PathIO", 22, class_name );
}

static HRESULT WINAPI path_io_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI path_io_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl path_io_factory_vtbl =
{
    path_io_factory_QueryInterface,
    path_io_factory_AddRef,
    path_io_factory_Release,
    path_io_factory_GetIids,
    path_io_factory_GetRuntimeClassName,
    path_io_factory_GetTrustLevel,
    path_io_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( path_io_statics, IPathIOStatics, struct path_io_statics, IActivationFactory_iface )

static HRESULT WINAPI path_io_statics_ReadTextAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                    IAsyncOperation_HSTRING **operation )
{
    const WCHAR *path;
    HSTRING str;
    HRESULT hr;

    if (!absolute_path || !operation) return E_POINTER;
    path = WindowsGetStringRawBuffer( absolute_path, NULL );
    if (FAILED(hr = file_io_read_text( path, &str ))) return hr;

    hr = async_operation_hstring_create( L"Windows.Foundation.IAsyncOperation`1<String>", str, operation );
    if (FAILED(hr)) WindowsDeleteString( str );
    return hr;
}

static HRESULT WINAPI path_io_statics_ReadTextWithEncodingAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                                UnicodeEncoding encoding,
                                                                IAsyncOperation_HSTRING **operation )
{
    return IPathIOStatics_ReadTextAsync( iface, absolute_path, operation );
}

static HRESULT WINAPI path_io_statics_WriteTextAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                     HSTRING contents, IAsyncAction **operation )
{
    const WCHAR *path;
    HRESULT hr;

    if (!absolute_path || !operation) return E_POINTER;
    path = WindowsGetStringRawBuffer( absolute_path, NULL );
    if (FAILED(hr = file_io_write_text( path, contents, FALSE ))) return hr;

    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

static HRESULT WINAPI path_io_statics_WriteTextWithEncodingAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                                 HSTRING contents, UnicodeEncoding encoding,
                                                                 IAsyncAction **operation )
{
    return IPathIOStatics_WriteTextAsync( iface, absolute_path, contents, operation );
}

static HRESULT WINAPI path_io_statics_AppendTextAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                      HSTRING contents, IAsyncAction **operation )
{
    const WCHAR *path;
    HRESULT hr;

    if (!absolute_path || !operation) return E_POINTER;
    path = WindowsGetStringRawBuffer( absolute_path, NULL );
    if (FAILED(hr = file_io_write_text( path, contents, TRUE ))) return hr;

    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

static HRESULT WINAPI path_io_statics_AppendTextWithEncodingAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                                  HSTRING contents, UnicodeEncoding encoding,
                                                                  IAsyncAction **operation )
{
    return IPathIOStatics_AppendTextAsync( iface, absolute_path, contents, operation );
}

static HRESULT WINAPI path_io_statics_ReadLinesAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                     IAsyncOperation_IVector_HSTRING **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI path_io_statics_ReadLinesWithEncodingAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                                 UnicodeEncoding encoding,
                                                                 IAsyncOperation_IVector_HSTRING **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI path_io_statics_WriteLinesAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                      IIterable_HSTRING *lines, IAsyncAction **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI path_io_statics_WriteLinesWithEncodingAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                                  IIterable_HSTRING *lines, UnicodeEncoding encoding,
                                                                  IAsyncAction **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI path_io_statics_AppendLinesAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                       IIterable_HSTRING *lines, IAsyncAction **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI path_io_statics_AppendLinesWithEncodingAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                                   IIterable_HSTRING *lines, UnicodeEncoding encoding,
                                                                   IAsyncAction **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI path_io_statics_ReadBufferAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                      IAsyncOperation_IBuffer **operation )
{
    const WCHAR *path;
    BYTE *bytes = NULL;
    DWORD size = 0;
    IBuffer *buf = NULL;
    IBufferByteAccess *access = NULL;
    BYTE *dest = NULL;
    HRESULT hr;

    if (!absolute_path || !operation) return E_POINTER;
    path = WindowsGetStringRawBuffer( absolute_path, NULL );
    if (FAILED(hr = read_file_bytes( path, &bytes, &size ))) return hr;

    if (FAILED(hr = buffer_create( size, &buf )))
    {
        free( bytes );
        return hr;
    }

    if (SUCCEEDED(IBuffer_QueryInterface( buf, &IID_IBufferByteAccess, (void **)&access )))
    {
        if (SUCCEEDED(IBufferByteAccess_Buffer( access, &dest )) && dest && size)
            memcpy( dest, bytes, size );
        IBufferByteAccess_Release( access );
    }
    IBuffer_put_Length( buf, size );
    free( bytes );

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_IBuffer,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.Streams.IBuffer>",
                                            (IInspectable *)buf, (void **)operation );
    IBuffer_Release( buf );
    return hr;
}

static HRESULT WINAPI path_io_statics_WriteBufferAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                       IBuffer *buffer, IAsyncAction **operation )
{
    const WCHAR *path;
    IBufferByteAccess *access = NULL;
    BYTE *data = NULL;
    UINT32 len = 0;
    HRESULT hr;

    if (!absolute_path || !buffer || !operation) return E_POINTER;
    path = WindowsGetStringRawBuffer( absolute_path, NULL );

    IBuffer_get_Length( buffer, &len );
    if (FAILED(hr = IBuffer_QueryInterface( buffer, &IID_IBufferByteAccess, (void **)&access )))
        return hr;

    hr = IBufferByteAccess_Buffer( access, &data );
    IBufferByteAccess_Release( access );
    if (FAILED(hr)) return hr;

    if (FAILED(hr = write_file_bytes( path, data, len, FALSE )))
        return hr;

    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

static HRESULT WINAPI path_io_statics_WriteBytesAsync( IPathIOStatics *iface, HSTRING absolute_path,
                                                      UINT32 count, BYTE *values, IAsyncAction **operation )
{
    const WCHAR *path;
    HRESULT hr;

    if (!absolute_path || !operation) return E_POINTER;
    path = WindowsGetStringRawBuffer( absolute_path, NULL );
    if (FAILED(hr = write_file_bytes( path, values, count, FALSE ))) return hr;

    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

static const struct IPathIOStaticsVtbl path_io_statics_vtbl =
{
    path_io_statics_QueryInterface,
    path_io_statics_AddRef,
    path_io_statics_Release,
    path_io_statics_GetIids,
    path_io_statics_GetRuntimeClassName,
    path_io_statics_GetTrustLevel,
    path_io_statics_ReadTextAsync,
    path_io_statics_ReadTextWithEncodingAsync,
    path_io_statics_WriteTextAsync,
    path_io_statics_WriteTextWithEncodingAsync,
    path_io_statics_AppendTextAsync,
    path_io_statics_AppendTextWithEncodingAsync,
    path_io_statics_ReadLinesAsync,
    path_io_statics_ReadLinesWithEncodingAsync,
    path_io_statics_WriteLinesAsync,
    path_io_statics_WriteLinesWithEncodingAsync,
    path_io_statics_AppendLinesAsync,
    path_io_statics_AppendLinesWithEncodingAsync,
    path_io_statics_ReadBufferAsync,
    path_io_statics_WriteBufferAsync,
    path_io_statics_WriteBytesAsync,
};

static struct path_io_statics path_io_statics_obj =
{
    {&path_io_factory_vtbl},
    {&path_io_statics_vtbl},
};

IActivationFactory *path_io_factory = &path_io_statics_obj.IActivationFactory_iface;

void storage_io_object_init( void )
{
    winrt_obj_init_flat_refs( &file_io_statics_obj.core, &file_io_statics_type,
                              &file_io_statics_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &path_io_statics_obj.core, &path_io_statics_type,
                              &path_io_statics_obj.IActivationFactory_iface, 1 );
}

