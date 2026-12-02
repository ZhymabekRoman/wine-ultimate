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

/* Helper to read entire file content into allocated buffer */
HRESULT read_file_bytes( const WCHAR *path, BYTE **out_bytes, DWORD *out_size )
{
    HANDLE hFile;
    LARGE_INTEGER size;
    BYTE *buf;
    DWORD read = 0;

    *out_bytes = NULL;
    *out_size = 0;

    hFile = CreateFileW( path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL );
    if (hFile == INVALID_HANDLE_VALUE)
        return HRESULT_FROM_WIN32( GetLastError() );

    if (!GetFileSizeEx( hFile, &size ) || size.QuadPart > 0x7fffffff)
    {
        CloseHandle( hFile );
        return E_FAIL;
    }

    if (!size.LowPart)
    {
        CloseHandle( hFile );
        *out_bytes = calloc( 1, 1 );
        *out_size = 0;
        return S_OK;
    }

    if (!(buf = malloc( size.LowPart )))
    {
        CloseHandle( hFile );
        return E_OUTOFMEMORY;
    }

    {
        DWORD total = 0;

        while (total < size.LowPart)
        {
            if (!ReadFile( hFile, buf + total, size.LowPart - total, &read, NULL ))
            {
                free( buf );
                CloseHandle( hFile );
                return HRESULT_FROM_WIN32( GetLastError() );
            }
            if (!read) break;
            total += read;
        }
        read = total;
    }

    CloseHandle( hFile );
    *out_bytes = buf;
    *out_size = read;
    return S_OK;
}

/* Helper to write entire buffer to file */
static HRESULT write_file_bytes( const WCHAR *path, const BYTE *bytes, DWORD size, BOOL append )
{
    HANDLE hFile;
    DWORD written = 0;

    hFile = CreateFileW( path, append ? FILE_APPEND_DATA : GENERIC_WRITE, FILE_SHARE_READ, NULL,
                         append ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
    if (hFile == INVALID_HANDLE_VALUE)
        return HRESULT_FROM_WIN32( GetLastError() );

    if (append)
        SetFilePointer( hFile, 0, NULL, FILE_END );

    if (size && !WriteFile( hFile, bytes, size, &written, NULL ))
    {
        CloseHandle( hFile );
        return HRESULT_FROM_WIN32( GetLastError() );
    }

    CloseHandle( hFile );
    return S_OK;
}

/* -------------------------------------------------------------------------- */
/* StorageFile implementation                                                 */
/* -------------------------------------------------------------------------- */

struct storage_file
{
    IStorageFile IStorageFile_iface;
    IStorageFile2 IStorageFile2_iface;
    IStorageItem IStorageItem_iface;
    IStorageItem2 IStorageItem2_iface;
    IRandomAccessStreamReference IRandomAccessStreamReference_iface;
    IInputStreamReference IInputStreamReference_iface;
    const void *IStorageItemProperties_iface;
    const void *IStorageItemProperties2_iface;
    const void *IStorageItemPropertiesWithProvider_iface;
    LONG ref;

    WCHAR path[STORAGE_MAX_PATH];
    WCHAR name[STORAGE_MAX_PATH];
    WCHAR file_type[32];
};

static inline struct storage_file *impl_from_IStorageFile( IStorageFile *iface )
{
    return CONTAINING_RECORD( iface, struct storage_file, IStorageFile_iface );
}

static HRESULT WINAPI storage_file_QueryInterface( IStorageFile *iface, REFIID iid, void **out )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IStorageFile ))
    {
        *out = &impl->IStorageFile_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IStorageFile2 ))
    {
        *out = &impl->IStorageFile2_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IStorageItem ))
    {
        *out = &impl->IStorageItem_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IStorageItem2 ))
    {
        *out = &impl->IStorageItem2_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IRandomAccessStreamReference ))
    {
        *out = &impl->IRandomAccessStreamReference_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IInputStreamReference ))
    {
        *out = &impl->IInputStreamReference_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    {
        static const GUID IID_IStorageItemProperties_loc = {0x86664478, 0x8029, 0x46fe, {0xa7, 0x89, 0x1c, 0x2f, 0x3e, 0x2f, 0xfb, 0x5c}};
        static const GUID IID_IStorageItemProperties_alt = {0x86664478, 0x8029, 0x464b, {0xac, 0x98, 0x22, 0xe2, 0x59, 0x09, 0x14, 0x72}};
        static const GUID IID_IStorageItemProperties2_loc = {0x8e86374e, 0x4e00, 0x4ba4, {0xb4, 0x23, 0x25, 0xd0, 0xf7, 0x50, 0x9d, 0x3c}};
        static const GUID IID_IStorageItemPropertiesWithProvider_loc = {0x861bf39b, 0x6368, 0x4dee, {0xb4, 0x0e, 0x74, 0x68, 0x4a, 0x5c, 0xe7, 0x14}};
        static const GUID IID_IStorageItemPropertiesWithProvider_alt = {0x86141e14, 0x4e09, 0x4ba4, {0xb4, 0x23, 0x25, 0xd0, 0xf7, 0x50, 0x9d, 0x3c}};
        if (IsEqualGUID( iid, &IID_IStorageItemProperties_loc ) ||
            IsEqualGUID( iid, &IID_IStorageItemProperties_alt ))
        {
            *out = &impl->IStorageItemProperties_iface;
            IStorageFile_AddRef( &impl->IStorageFile_iface );
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IStorageItemProperties2_loc ))
        {
            *out = &impl->IStorageItemProperties2_iface;
            IStorageFile_AddRef( &impl->IStorageFile_iface );
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IStorageItemPropertiesWithProvider_loc ) ||
            IsEqualGUID( iid, &IID_IStorageItemPropertiesWithProvider_alt ))
        {
            *out = &impl->IStorageItemPropertiesWithProvider_iface;
            IStorageFile_AddRef( &impl->IStorageFile_iface );
            return S_OK;
        }
    }

    WARN( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI storage_file_AddRef( IStorageFile *iface )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI storage_file_Release( IStorageFile *iface )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );

    if (!ref)
        free( impl );

    return ref;
}

static HRESULT WINAPI storage_file_GetIids( IStorageFile *iface, ULONG *iid_count, IID **iids )
{
    IID instance_iids[] =
    {
        IID_IStorageFile,
        IID_IStorageFile2,
        IID_IStorageItem,
        IID_IRandomAccessStreamReference,
        IID_IInputStreamReference,
    };
    IID *array;

    if (!iid_count || !iids) return E_INVALIDARG;
    if (!(array = CoTaskMemAlloc( sizeof(instance_iids) ))) return E_OUTOFMEMORY;
    memcpy( array, instance_iids, sizeof(instance_iids) );
    *iid_count = ARRAY_SIZE(instance_iids);
    *iids = array;
    return S_OK;
}

static HRESULT WINAPI storage_file_GetRuntimeClassName( IStorageFile *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.StorageFile", 27, class_name );
}

static HRESULT WINAPI storage_file_GetTrustLevel( IStorageFile *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI storage_file_get_FileType( IStorageFile *iface, HSTRING *value )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    if (!value) return E_POINTER;
    return WindowsCreateString( impl->file_type, wcslen( impl->file_type ), value );
}

static HRESULT WINAPI storage_file_get_ContentType( IStorageFile *iface, HSTRING *value )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    const WCHAR *mime = L"application/octet-stream";

    if (!value) return E_POINTER;

    if (!wcsicmp( impl->file_type, L".txt" )) mime = L"text/plain";
    else if (!wcsicmp( impl->file_type, L".json" )) mime = L"application/json";
    else if (!wcsicmp( impl->file_type, L".xml" )) mime = L"application/xml";
    else if (!wcsicmp( impl->file_type, L".png" )) mime = L"image/png";
    else if (!wcsicmp( impl->file_type, L".jpg" ) || !wcsicmp( impl->file_type, L".jpeg" )) mime = L"image/jpeg";
    else if (!wcsicmp( impl->file_type, L".html" ) || !wcsicmp( impl->file_type, L".htm" )) mime = L"text/html";

    return WindowsCreateString( mime, wcslen( mime ), value );
}

static HRESULT WINAPI storage_file_OpenAsync( IStorageFile *iface, FileAccessMode mode,
                                              IAsyncOperation_IRandomAccessStream **operation )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    IRandomAccessStream *stream = NULL;
    HRESULT hr;

    TRACE( "iface %p, mode %d, operation %p.\n", iface, mode, operation );

    if (!operation) return E_POINTER;

    if (FAILED(hr = in_memory_stream_create_from_file( impl->path, mode == FileAccessMode_Read, &stream )))
        return hr;

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_IRandomAccessStream,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.Streams.IRandomAccessStream>",
                                            (IInspectable *)stream, (void **)operation );
    IRandomAccessStream_Release( stream );
    return hr;
}

static HRESULT WINAPI storage_file_OpenTransactedWriteAsync( IStorageFile *iface,
                                                            IAsyncOperation_StorageStreamTransaction **operation )
{
    FIXME( "iface %p, operation %p stub!\n", iface, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_file_CopyOverloadDefaultNameAndOptions( IStorageFile *iface, IStorageFolder *folder,
                                                                      IAsyncOperation_StorageFile **operation )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    HSTRING name;
    HRESULT hr;

    WindowsCreateString( impl->name, wcslen( impl->name ), &name );
    hr = IStorageFile_CopyOverload( iface, folder, name, NameCollisionOption_FailIfExists, operation );
    WindowsDeleteString( name );
    return hr;
}

static HRESULT WINAPI storage_file_CopyOverloadDefaultOptions( IStorageFile *iface, IStorageFolder *folder,
                                                               HSTRING name, IAsyncOperation_StorageFile **operation )
{
    return IStorageFile_CopyOverload( iface, folder, name, NameCollisionOption_FailIfExists, operation );
}

static HRESULT WINAPI storage_file_CopyOverload( IStorageFile *iface, IStorageFolder *folder, HSTRING name,
                                                NameCollisionOption option, IAsyncOperation_StorageFile **operation )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    IStorageItem *item = NULL;
    HSTRING folder_path_str = NULL;
    const WCHAR *dest_dir;
    const WCHAR *dest_name;
    WCHAR dest_path[STORAGE_MAX_PATH];
    IStorageFile *new_file = NULL;
    BOOL fail_if_exists = (option == NameCollisionOption_FailIfExists);
    HRESULT hr;

    TRACE( "iface %p, folder %p, name %p, option %d, operation %p.\n", iface, folder, name, option, operation );

    if (!folder || !operation) return E_POINTER;

    if (FAILED(hr = IStorageFolder_QueryInterface( folder, &IID_IStorageItem, (void **)&item )))
        return hr;

    IStorageItem_get_Path( item, &folder_path_str );
    IStorageItem_Release( item );

    dest_dir = WindowsGetStringRawBuffer( folder_path_str, NULL );
    dest_name = name ? WindowsGetStringRawBuffer( name, NULL ) : impl->name;

    swprintf( dest_path, ARRAY_SIZE(dest_path), L"%ls%ls%ls", dest_dir,
              (dest_dir[0] && dest_dir[wcslen( dest_dir ) - 1] != '\\') ? L"\\" : L"", dest_name );
    WindowsDeleteString( folder_path_str );

    if (!CopyFileW( impl->path, dest_path, fail_if_exists ))
        return HRESULT_FROM_WIN32( GetLastError() );

    if (FAILED(hr = storage_file_create( dest_path, &new_file )))
        return hr;

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_StorageFile,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFile>",
                                            (IInspectable *)new_file, (void **)operation );
    IStorageFile_Release( new_file );
    return hr;
}

static HRESULT WINAPI storage_file_CopyAndReplaceAsync( IStorageFile *iface, IStorageFile *file,
                                                       IAsyncAction **operation )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    IStorageItem *item = NULL;
    HSTRING dest_path_str = NULL;
    const WCHAR *dest_path;
    HRESULT hr;

    if (!file || !operation) return E_POINTER;

    if (FAILED(hr = IStorageFile_QueryInterface( file, &IID_IStorageItem, (void **)&item )))
        return hr;

    IStorageItem_get_Path( item, &dest_path_str );
    IStorageItem_Release( item );

    dest_path = WindowsGetStringRawBuffer( dest_path_str, NULL );
    if (!CopyFileW( impl->path, dest_path, FALSE ))
    {
        WindowsDeleteString( dest_path_str );
        return HRESULT_FROM_WIN32( GetLastError() );
    }

    WindowsDeleteString( dest_path_str );
    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

static HRESULT WINAPI storage_file_MoveOverloadDefaultNameAndOptions( IStorageFile *iface, IStorageFolder *folder,
                                                                      IAsyncAction **operation )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    HSTRING name;
    HRESULT hr;

    WindowsCreateString( impl->name, wcslen( impl->name ), &name );
    hr = IStorageFile_MoveOverload( iface, folder, name, NameCollisionOption_FailIfExists, operation );
    WindowsDeleteString( name );
    return hr;
}

static HRESULT WINAPI storage_file_MoveOverloadDefaultOptions( IStorageFile *iface, IStorageFolder *folder,
                                                               HSTRING name, IAsyncAction **operation )
{
    return IStorageFile_MoveOverload( iface, folder, name, NameCollisionOption_FailIfExists, operation );
}

static HRESULT WINAPI storage_file_MoveOverload( IStorageFile *iface, IStorageFolder *folder, HSTRING name,
                                                NameCollisionOption option, IAsyncAction **operation )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    IStorageItem *item = NULL;
    HSTRING folder_path_str = NULL;
    const WCHAR *dest_dir;
    const WCHAR *dest_name;
    WCHAR dest_path[STORAGE_MAX_PATH];
    DWORD flags = (option == NameCollisionOption_ReplaceExisting) ? MOVEFILE_REPLACE_EXISTING : 0;
    HRESULT hr;

    if (!folder || !operation) return E_POINTER;

    if (FAILED(hr = IStorageFolder_QueryInterface( folder, &IID_IStorageItem, (void **)&item )))
        return hr;

    IStorageItem_get_Path( item, &folder_path_str );
    IStorageItem_Release( item );

    dest_dir = WindowsGetStringRawBuffer( folder_path_str, NULL );
    dest_name = name ? WindowsGetStringRawBuffer( name, NULL ) : impl->name;

    swprintf( dest_path, ARRAY_SIZE(dest_path), L"%ls%ls%ls", dest_dir,
              (dest_dir[0] && dest_dir[wcslen( dest_dir ) - 1] != '\\') ? L"\\" : L"", dest_name );
    WindowsDeleteString( folder_path_str );

    if (!MoveFileExW( impl->path, dest_path, flags ))
        return HRESULT_FROM_WIN32( GetLastError() );

    lstrcpynW( impl->path, dest_path, ARRAY_SIZE(impl->path) );
    lstrcpynW( impl->name, dest_name, ARRAY_SIZE(impl->name) );
    {
        const WCHAR *dot = wcsrchr( impl->name, '.' );
        lstrcpynW( impl->file_type, dot ? dot : L"", ARRAY_SIZE(impl->file_type) );
    }
    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

static HRESULT WINAPI storage_file_MoveAndReplaceAsync( IStorageFile *iface, IStorageFile *file,
                                                       IAsyncAction **operation )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    IStorageItem *item = NULL;
    HSTRING dest_path_str = NULL;
    const WCHAR *dest_path;
    HRESULT hr;

    if (!file || !operation) return E_POINTER;

    if (FAILED(hr = IStorageFile_QueryInterface( file, &IID_IStorageItem, (void **)&item )))
        return hr;

    IStorageItem_get_Path( item, &dest_path_str );
    IStorageItem_Release( item );

    dest_path = WindowsGetStringRawBuffer( dest_path_str, NULL );
    if (!MoveFileExW( impl->path, dest_path, MOVEFILE_REPLACE_EXISTING ))
    {
        WindowsDeleteString( dest_path_str );
        return HRESULT_FROM_WIN32( GetLastError() );
    }

    lstrcpynW( impl->path, dest_path, ARRAY_SIZE(impl->path) );
    {
        const WCHAR *slash = wcsrchr( impl->path, '\\' ), *dot;
        lstrcpynW( impl->name, slash ? slash + 1 : impl->path, ARRAY_SIZE(impl->name) );
        dot = wcsrchr( impl->name, '.' );
        lstrcpynW( impl->file_type, dot ? dot : L"", ARRAY_SIZE(impl->file_type) );
    }
    WindowsDeleteString( dest_path_str );
    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

static const struct IStorageFileVtbl storage_file_vtbl =
{
    storage_file_QueryInterface,
    storage_file_AddRef,
    storage_file_Release,
    storage_file_GetIids,
    storage_file_GetRuntimeClassName,
    storage_file_GetTrustLevel,
    storage_file_get_FileType,
    storage_file_get_ContentType,
    storage_file_OpenAsync,
    storage_file_OpenTransactedWriteAsync,
    storage_file_CopyOverloadDefaultNameAndOptions,
    storage_file_CopyOverloadDefaultOptions,
    storage_file_CopyOverload,
    storage_file_CopyAndReplaceAsync,
    storage_file_MoveOverloadDefaultNameAndOptions,
    storage_file_MoveOverloadDefaultOptions,
    storage_file_MoveOverload,
    storage_file_MoveAndReplaceAsync,
};

/* IStorageFile2 */
DEFINE_IINSPECTABLE( storage_file2, IStorageFile2, struct storage_file, IStorageFile_iface )

static HRESULT WINAPI storage_file2_OpenWithOptionsAsync( IStorageFile2 *iface, FileAccessMode access_mode,
                                                         StorageOpenOptions options,
                                                         IAsyncOperation_IRandomAccessStream **operation )
{
    struct storage_file *impl = impl_from_IStorageFile2( iface );
    return IStorageFile_OpenAsync( &impl->IStorageFile_iface, access_mode, operation );
}

static HRESULT WINAPI storage_file2_OpenTransactedWriteWithOptionsAsync( IStorageFile2 *iface, StorageOpenOptions options,
                                                                        IAsyncOperation_StorageStreamTransaction **operation )
{
    FIXME( "iface %p, options %d, operation %p stub!\n", iface, options, operation );
    return E_NOTIMPL;
}

static const struct IStorageFile2Vtbl storage_file2_vtbl =
{
    storage_file2_QueryInterface,
    storage_file2_AddRef,
    storage_file2_Release,
    storage_file2_GetIids,
    storage_file2_GetRuntimeClassName,
    storage_file2_GetTrustLevel,
    storage_file2_OpenWithOptionsAsync,
    storage_file2_OpenTransactedWriteWithOptionsAsync,
};

/* IStorageItem for StorageFile */
DEFINE_IINSPECTABLE_( storage_item_file, IStorageItem, struct storage_file, impl_from_IStorageItem_File, IStorageItem_iface, &impl->IStorageFile_iface )

static HRESULT WINAPI storage_item_file_RenameAsyncOverloadDefaultOptions( IStorageItem *iface, HSTRING name,
                                                                           IAsyncAction **operation )
{
    return IStorageItem_RenameAsync( iface, name, NameCollisionOption_FailIfExists, operation );
}

static HRESULT WINAPI storage_item_file_RenameAsync( IStorageItem *iface, HSTRING name,
                                                    NameCollisionOption option, IAsyncAction **operation )
{
    struct storage_file *impl = impl_from_IStorageItem_File( iface );
    const WCHAR *new_name = WindowsGetStringRawBuffer( name, NULL );
    WCHAR new_path[STORAGE_MAX_PATH];
    WCHAR *last_slash;

    lstrcpynW( new_path, impl->path, ARRAY_SIZE(new_path) );
    if ((last_slash = wcsrchr( new_path, '\\' )))
        lstrcpynW( last_slash + 1, new_name, ARRAY_SIZE(new_path) - (last_slash + 1 - new_path) );
    else
        lstrcpynW( new_path, new_name, ARRAY_SIZE(new_path) );

    if (!MoveFileExW( impl->path, new_path, (option == NameCollisionOption_ReplaceExisting) ? MOVEFILE_REPLACE_EXISTING : 0 ))
        return HRESULT_FROM_WIN32( GetLastError() );

    lstrcpynW( impl->path, new_path, ARRAY_SIZE(impl->path) );
    lstrcpynW( impl->name, new_name, ARRAY_SIZE(impl->name) );
    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

static HRESULT WINAPI storage_item_file_DeleteAsyncOverloadDefaultOptions( IStorageItem *iface, IAsyncAction **operation )
{
    return IStorageItem_DeleteAsync( iface, StorageDeleteOption_Default, operation );
}

static HRESULT WINAPI storage_item_file_DeleteAsync( IStorageItem *iface, StorageDeleteOption option,
                                                    IAsyncAction **operation )
{
    struct storage_file *impl = impl_from_IStorageItem_File( iface );

    if (!DeleteFileW( impl->path ))
        return HRESULT_FROM_WIN32( GetLastError() );

    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

struct basic_properties
{
    IInspectable IInspectable_iface;
    LONG ref;
    UINT64 size;
    DateTime date_modified;
};

static inline struct basic_properties *impl_from_IBasicProperties( void *iface )
{
    return CONTAINING_RECORD( iface, struct basic_properties, IInspectable_iface );
}

static HRESULT WINAPI basic_props_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    static const GUID IID_IBasicProperties_loc = {0xd05d55db, 0x785e, 0x4a66, {0xbe, 0x02, 0x9b, 0xee, 0xc5, 0x8a, 0xea, 0x81}};
    struct basic_properties *impl = impl_from_IBasicProperties( iface );

    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IBasicProperties_loc ))
    {
        *out = &impl->IInspectable_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI basic_props_AddRef( IInspectable *iface )
{
    return InterlockedIncrement( &impl_from_IBasicProperties( iface )->ref );
}
static ULONG WINAPI basic_props_Release( IInspectable *iface )
{
    struct basic_properties *impl = impl_from_IBasicProperties( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}
static HRESULT WINAPI basic_props_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI basic_props_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Storage.FileProperties.BasicProperties", 44, name );
}
static HRESULT WINAPI basic_props_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI basic_props_get_Size( void *iface, UINT64 *value )
{
    struct basic_properties *impl = impl_from_IBasicProperties( iface );
    if (!value) return E_POINTER;
    *value = impl->size;
    return S_OK;
}
static HRESULT WINAPI basic_props_get_DateModified( void *iface, DateTime *value )
{
    struct basic_properties *impl = impl_from_IBasicProperties( iface );
    if (!value) return E_POINTER;
    *value = impl->date_modified;
    return S_OK;
}
static HRESULT WINAPI basic_props_get_ItemDate( void *iface, DateTime *value )
{
    return basic_props_get_DateModified( iface, value );
}

static const void *basic_properties_vtbl[] =
{
    basic_props_QueryInterface,
    basic_props_AddRef,
    basic_props_Release,
    basic_props_GetIids,
    basic_props_GetRuntimeClassName,
    basic_props_GetTrustLevel,
    basic_props_get_Size,
    basic_props_get_DateModified,
    basic_props_get_ItemDate,
};

static HRESULT WINAPI storage_item_file_GetBasicPropertiesAsync( IStorageItem *iface,
                                                                IAsyncOperation_BasicProperties **operation )
{
    static const GUID IID_IAsyncOperation_BasicProperties_loc = {0x025e1a74, 0xb8fb, 0x5156, {0x85, 0x18, 0x61, 0x82, 0xd0, 0x5b, 0x93, 0x22}};
    struct storage_file *impl = impl_from_IStorageItem_File( iface );
    struct basic_properties *props;
    WIN32_FILE_ATTRIBUTE_DATA data;
    ULARGE_INTEGER uli;
    HRESULT hr;

    if (!operation) return E_POINTER;
    *operation = NULL;

    if (!(props = calloc( 1, sizeof(*props) ))) return E_OUTOFMEMORY;
    props->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)basic_properties_vtbl;
    props->ref = 1;

    if (GetFileAttributesExW( impl->path, GetFileExInfoStandard, &data ))
    {
        uli.LowPart = data.nFileSizeLow;
        uli.HighPart = data.nFileSizeHigh;
        props->size = uli.QuadPart;
        uli.LowPart = data.ftLastWriteTime.dwLowDateTime;
        uli.HighPart = data.ftLastWriteTime.dwHighDateTime;
        props->date_modified.UniversalTime = uli.QuadPart;
    }

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_BasicProperties_loc,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.FileProperties.BasicProperties>",
                                            &props->IInspectable_iface, (void **)operation );
    IInspectable_Release( &props->IInspectable_iface );
    return hr;
}

static HRESULT WINAPI storage_item_file_get_Name( IStorageItem *iface, HSTRING *value )
{
    struct storage_file *impl = impl_from_IStorageItem_File( iface );
    TRACE( "iface %p, name %s.\n", iface, debugstr_w( impl->name ) );
    if (!value) return E_POINTER;
    return WindowsCreateString( impl->name, wcslen( impl->name ), value );
}

static HRESULT WINAPI storage_item_file_get_Path( IStorageItem *iface, HSTRING *value )
{
    struct storage_file *impl = impl_from_IStorageItem_File( iface );
    TRACE( "iface %p, path %s.\n", iface, debugstr_w( impl->path ) );
    if (!value) return E_POINTER;
    return WindowsCreateString( impl->path, wcslen( impl->path ), value );
}

/*
 * Translate Win32 FILE_ATTRIBUTE_* bits into the WinRT FileAttributes projection.
 * ReadOnly/Directory/Archive/Temporary share values between the two enums; Hidden
 * and System have no WinRT counterpart and are dropped. Offline and
 * NotContentIndexed are passed through as extended bits.
 */
static FileAttributes file_attributes_from_win32( DWORD attr )
{
    if (attr == INVALID_FILE_ATTRIBUTES) return FileAttributes_Normal;

    return (FileAttributes)(attr & (FileAttributes_ReadOnly | FileAttributes_Directory | FileAttributes_Archive
                                    | FileAttributes_Temporary | FILE_ATTRIBUTE_OFFLINE
                                    | FILE_ATTRIBUTE_NOT_CONTENT_INDEXED));
}

static HRESULT WINAPI storage_item_file_get_Attributes( IStorageItem *iface, FileAttributes *value )
{
    struct storage_file *impl = impl_from_IStorageItem_File( iface );

    if (!value) return E_POINTER;
    *value = file_attributes_from_win32( GetFileAttributesW( impl->path ) );
    return S_OK;
}

static HRESULT WINAPI storage_item_file_get_DateCreated( IStorageItem *iface, DateTime *value )
{
    struct storage_file *impl = impl_from_IStorageItem_File( iface );
    WIN32_FILE_ATTRIBUTE_DATA data;
    ULARGE_INTEGER uli;

    if (!value) return E_POINTER;
    value->UniversalTime = 0;
    if (GetFileAttributesExW( impl->path, GetFileExInfoStandard, &data ))
    {
        uli.LowPart = data.ftCreationTime.dwLowDateTime;
        uli.HighPart = data.ftCreationTime.dwHighDateTime;
        value->UniversalTime = uli.QuadPart;
    }
    return S_OK;
}

static HRESULT WINAPI storage_item_file_IsOfType( IStorageItem *iface, StorageItemTypes type, boolean *value )
{
    TRACE( "iface %p, type %u.\n", iface, type );
    if (!value) return E_POINTER;
    *value = (type == StorageItemTypes_File);
    return S_OK;
}

static const struct IStorageItemVtbl storage_item_file_vtbl =
{
    storage_item_file_QueryInterface,
    storage_item_file_AddRef,
    storage_item_file_Release,
    storage_item_file_GetIids,
    storage_item_file_GetRuntimeClassName,
    storage_item_file_GetTrustLevel,
    storage_item_file_RenameAsyncOverloadDefaultOptions,
    storage_item_file_RenameAsync,
    storage_item_file_DeleteAsyncOverloadDefaultOptions,
    storage_item_file_DeleteAsync,
    storage_item_file_GetBasicPropertiesAsync,
    storage_item_file_get_Name,
    storage_item_file_get_Path,
    storage_item_file_get_Attributes,
    storage_item_file_get_DateCreated,
    storage_item_file_IsOfType,
};

/* IStorageItem2 */
DEFINE_IINSPECTABLE( storage_item2_file, IStorageItem2, struct storage_file, IStorageFile_iface )

static HRESULT WINAPI storage_item2_file_GetParentAsync( IStorageItem2 *iface, IAsyncOperation_IStorageItem **result )
{
    struct storage_file *impl = impl_from_IStorageItem2( iface );
    WCHAR parent[STORAGE_MAX_PATH], *slash;
    IStorageFolder *folder = NULL;
    HRESULT hr;

    if (!result) return E_POINTER;

    lstrcpyW( parent, impl->path );
    if (!(slash = wcsrchr( parent, '\\' )) && !(slash = wcsrchr( parent, '/' ))) return E_FAIL;
    *slash = 0;
    if (!*parent) lstrcpyW( parent, L"\\" );

    if (FAILED(hr = storage_folder_create( parent, &folder )))
        return hr;

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_IStorageItem,
            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.IStorageItem>",
            (IInspectable *)folder, (void **)result );
    IStorageFolder_Release( folder );
    return hr;
}

static HRESULT WINAPI storage_item2_file_IsEqual( IStorageItem2 *iface, IStorageItem *item, boolean *result )
{
    struct storage_file *impl = impl_from_IStorageItem2( iface );
    const WCHAR *path;
    HSTRING str = NULL;
    HRESULT hr;

    if (!result) return E_POINTER;
    *result = FALSE;
    if (!item) return S_OK;

    if (FAILED(hr = IStorageItem_get_Path( item, &str )))
        return hr;

    path = WindowsGetStringRawBuffer( str, NULL );
    *result = path && !lstrcmpiW( path, impl->path );
    WindowsDeleteString( str );
    return S_OK;
}

static HRESULT WINAPI storage_item2_file_GetAttributesAsync( IStorageItem2 *iface, IAsyncOperation_FileAttributes **result )
{
    struct storage_file *impl = impl_from_IStorageItem2( iface );
    FileAttributes attr;

    if (!result) return E_POINTER;

    attr = file_attributes_from_win32( GetFileAttributesW( impl->path ) );
    return async_operation_fileattributes_create( attr, result );
}

static const struct IStorageItem2Vtbl storage_item2_file_vtbl =
{
    storage_item2_file_QueryInterface,
    storage_item2_file_AddRef,
    storage_item2_file_Release,
    storage_item2_file_GetIids,
    storage_item2_file_GetRuntimeClassName,
    storage_item2_file_GetTrustLevel,
    storage_item2_file_GetParentAsync,
    storage_item2_file_IsEqual,
    storage_item2_file_GetAttributesAsync,
};

/* IRandomAccessStreamReference for StorageFile */
DEFINE_IINSPECTABLE_( storage_file_stream_ref, IRandomAccessStreamReference, struct storage_file, impl_from_IRandomAccessStreamReference_File, IRandomAccessStreamReference_iface, &impl->IStorageFile_iface )

static HRESULT WINAPI storage_file_stream_ref_OpenReadAsync( IRandomAccessStreamReference *iface,
                                                            IAsyncOperation_IRandomAccessStreamWithContentType **operation )
{
    struct storage_file *impl = impl_from_IRandomAccessStreamReference_File( iface );
    IRandomAccessStream *stream = NULL;
    IRandomAccessStreamWithContentType *wct = NULL;
    HRESULT hr;

    if (!operation) return E_POINTER;

    if (FAILED(hr = in_memory_stream_create_from_file( impl->path, TRUE, &stream )))
        return hr;

    if (FAILED(hr = IRandomAccessStream_QueryInterface( stream, &IID_IRandomAccessStreamWithContentType, (void **)&wct )))
    {
        IRandomAccessStream_Release( stream );
        return hr;
    }
    IRandomAccessStream_Release( stream );

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_IRandomAccessStreamWithContentType,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.Streams.IRandomAccessStreamWithContentType>",
                                            (IInspectable *)wct, (void **)operation );
    IRandomAccessStreamWithContentType_Release( wct );
    return hr;
}

static const struct IRandomAccessStreamReferenceVtbl storage_file_stream_ref_vtbl =
{
    storage_file_stream_ref_QueryInterface,
    storage_file_stream_ref_AddRef,
    storage_file_stream_ref_Release,
    storage_file_stream_ref_GetIids,
    storage_file_stream_ref_GetRuntimeClassName,
    storage_file_stream_ref_GetTrustLevel,
    storage_file_stream_ref_OpenReadAsync,
};

/* IInputStreamReference for StorageFile */
DEFINE_IINSPECTABLE_( storage_file_input_ref, IInputStreamReference, struct storage_file, impl_from_IInputStreamReference_File, IInputStreamReference_iface, &impl->IStorageFile_iface )

static HRESULT WINAPI storage_file_input_ref_OpenSequentialReadAsync( IInputStreamReference *iface,
                                                                      IAsyncOperation_IInputStream **operation )
{
    struct storage_file *impl = impl_from_IInputStreamReference_File( iface );
    IRandomAccessStream *stream = NULL;
    IInputStream *input_stream = NULL;
    HRESULT hr;

    if (!operation) return E_POINTER;

    if (FAILED(hr = in_memory_stream_create_from_file( impl->path, TRUE, &stream )))
        return hr;

    if (FAILED(hr = IRandomAccessStream_QueryInterface( stream, &IID_IInputStream, (void **)&input_stream )))
    {
        IRandomAccessStream_Release( stream );
        return hr;
    }
    IRandomAccessStream_Release( stream );

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_IInputStream,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.Streams.IInputStream>",
                                            (IInspectable *)input_stream, (void **)operation );
    IInputStream_Release( input_stream );
    return hr;
}

static const struct IInputStreamReferenceVtbl storage_file_input_ref_vtbl =
{
    storage_file_input_ref_QueryInterface,
    storage_file_input_ref_AddRef,
    storage_file_input_ref_Release,
    storage_file_input_ref_GetIids,
    storage_file_input_ref_GetRuntimeClassName,
    storage_file_input_ref_GetTrustLevel,
    storage_file_input_ref_OpenSequentialReadAsync,
};

/* StorageItemThumbnail + StorageItemContentProperties + ImageProperties + IStorageItemProperties */
static const GUID IID_IThumbnailProperties_loc =
    { 0x693dd42f, 0xdbe7, 0x49b5, { 0xb3, 0xb3, 0x28, 0x93, 0xac, 0x5d, 0x34, 0x23 } };
static const GUID IID_IAsyncOperation_StorageItemThumbnail_loc =
    { 0x06b98e40, 0xa2a0, 0x5ff1, { 0x96, 0xc5, 0xd2, 0x8e, 0x39, 0xdc, 0x1d, 0x96 } };
static const GUID IID_IStorageItemContentProperties_loc =
    { 0x05294bad, 0xbc38, 0x48bf, { 0x85, 0xd7, 0x77, 0x0e, 0x0e, 0x2a, 0xe0, 0xba } };
static const GUID IID_IStorageItemExtraProperties_loc =
    { 0xc54361b2, 0x54cd, 0x432b, { 0xbd, 0xbc, 0x4b, 0x19, 0xc4, 0xb4, 0x70, 0xd7 } };
static const GUID IID_IImageProperties_loc =
    { 0x523c9424, 0xfcff, 0x4275, { 0xaf, 0xee, 0xec, 0xdb, 0x9a, 0xb4, 0x79, 0x73 } };
static const GUID IID_IAsyncOperation_ImageProperties_loc =
    { 0xfcd07511, 0xe7f8, 0x5bda, { 0x8c, 0x04, 0x79, 0x5a, 0x63, 0x9d, 0xae, 0x8f } };

struct storage_thumbnail
{
    const void *vt_thumb_props;
    const void *vt_stream;
    const void *vt_in;
    const void *vt_out;
    const void *vt_closable;
    IRandomAccessStream *inner;
    LONG ref;
    UINT32 width;
    UINT32 height;
};

static const void *thumb_stream_vtbl[];
static const void *thumb_in_vtbl[];
static const void *thumb_out_vtbl[];
static const void *thumb_closable_vtbl[];

static inline struct storage_thumbnail *thumb_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == thumb_stream_vtbl) return CONTAINING_RECORD( iface, struct storage_thumbnail, vt_stream );
    if (vt == thumb_in_vtbl) return CONTAINING_RECORD( iface, struct storage_thumbnail, vt_in );
    if (vt == thumb_out_vtbl) return CONTAINING_RECORD( iface, struct storage_thumbnail, vt_out );
    if (vt == thumb_closable_vtbl) return CONTAINING_RECORD( iface, struct storage_thumbnail, vt_closable );
    return CONTAINING_RECORD( iface, struct storage_thumbnail, vt_thumb_props );
}

static HRESULT WINAPI thumb_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct storage_thumbnail *impl = thumb_from_iface( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IThumbnailProperties_loc ))
        *out = &impl->vt_thumb_props;
    else if (IsEqualGUID( iid, &IID_IRandomAccessStream ) && impl->inner)
        *out = &impl->vt_stream;
    else if (IsEqualGUID( iid, &IID_IInputStream ) && impl->inner)
        *out = &impl->vt_in;
    else if (IsEqualGUID( iid, &IID_IOutputStream ) && impl->inner)
        *out = &impl->vt_out;
    else if (IsEqualGUID( iid, &IID_IClosable ) && impl->inner)
        *out = &impl->vt_closable;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement( &impl->ref );
    return S_OK;
}
static ULONG WINAPI thumb_AddRef( void *iface ) { return InterlockedIncrement( &thumb_from_iface( iface )->ref ); }
static ULONG WINAPI thumb_Release( void *iface )
{
    struct storage_thumbnail *impl = thumb_from_iface( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        if (impl->inner) IRandomAccessStream_Release( impl->inner );
        free( impl );
    }
    return ref;
}
static HRESULT WINAPI thumb_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI thumb_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Storage.FileProperties.StorageItemThumbnail", 51, n );
}
static HRESULT WINAPI thumb_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI thumb_get_OriginalWidth( void *iface, UINT32 *val )
{
    if (val) *val = thumb_from_iface( iface )->width;
    return S_OK;
}
static HRESULT WINAPI thumb_get_OriginalHeight( void *iface, UINT32 *val )
{
    if (val) *val = thumb_from_iface( iface )->height;
    return S_OK;
}
static HRESULT WINAPI thumb_get_ReturnedSmallerCachedSize( void *iface, boolean *val )
{
    if (val) *val = FALSE;
    return S_OK;
}
static HRESULT WINAPI thumb_get_Type( void *iface, UINT32 *val )
{
    if (val) *val = 0; /* ThumbnailType_Image */
    return S_OK;
}
static const void *thumb_props_vtbl[] =
{
    thumb_QueryInterface, thumb_AddRef, thumb_Release,
    thumb_GetIids, thumb_GetRuntimeClassName, thumb_GetTrustLevel,
    thumb_get_OriginalWidth, thumb_get_OriginalHeight,
    thumb_get_ReturnedSmallerCachedSize, thumb_get_Type,
};

static HRESULT WINAPI thumb_ras_get_Size( void *iface, UINT64 *s )
{
    return IRandomAccessStream_get_Size( thumb_from_iface( iface )->inner, s );
}
static HRESULT WINAPI thumb_ras_put_Size( void *iface, UINT64 s )
{
    return IRandomAccessStream_put_Size( thumb_from_iface( iface )->inner, s );
}
static HRESULT WINAPI thumb_ras_GetInputStreamAt( void *iface, UINT64 pos, IInputStream **s )
{
    return IRandomAccessStream_GetInputStreamAt( thumb_from_iface( iface )->inner, pos, s );
}
static HRESULT WINAPI thumb_ras_GetOutputStreamAt( void *iface, UINT64 pos, IOutputStream **s )
{
    return IRandomAccessStream_GetOutputStreamAt( thumb_from_iface( iface )->inner, pos, s );
}
static HRESULT WINAPI thumb_ras_get_Position( void *iface, UINT64 *pos )
{
    return IRandomAccessStream_get_Position( thumb_from_iface( iface )->inner, pos );
}
static HRESULT WINAPI thumb_ras_Seek( void *iface, UINT64 pos )
{
    return IRandomAccessStream_Seek( thumb_from_iface( iface )->inner, pos );
}
static HRESULT WINAPI thumb_ras_CloneStream( void *iface, IRandomAccessStream **s )
{
    return IRandomAccessStream_CloneStream( thumb_from_iface( iface )->inner, s );
}
static HRESULT WINAPI thumb_ras_get_CanRead( void *iface, boolean *v )
{
    return IRandomAccessStream_get_CanRead( thumb_from_iface( iface )->inner, v );
}
static HRESULT WINAPI thumb_ras_get_CanWrite( void *iface, boolean *v )
{
    return IRandomAccessStream_get_CanWrite( thumb_from_iface( iface )->inner, v );
}
static const void *thumb_stream_vtbl[] =
{
    thumb_QueryInterface, thumb_AddRef, thumb_Release,
    thumb_GetIids, thumb_GetRuntimeClassName, thumb_GetTrustLevel,
    thumb_ras_get_Size, thumb_ras_put_Size, thumb_ras_GetInputStreamAt, thumb_ras_GetOutputStreamAt,
    thumb_ras_get_Position, thumb_ras_Seek, thumb_ras_CloneStream, thumb_ras_get_CanRead, thumb_ras_get_CanWrite,
};

static HRESULT WINAPI thumb_in_ReadAsync( void *iface, IBuffer *buf, UINT32 count, InputStreamOptions opts,
                                          IAsyncOperationWithProgress_IBuffer_UINT32 **op )
{
    IInputStream *in = NULL;
    HRESULT hr = IRandomAccessStream_QueryInterface( thumb_from_iface( iface )->inner, &IID_IInputStream, (void **)&in );
    if (FAILED( hr )) return hr;
    hr = IInputStream_ReadAsync( in, buf, count, opts, op );
    IInputStream_Release( in );
    return hr;
}
static const void *thumb_in_vtbl[] =
{
    thumb_QueryInterface, thumb_AddRef, thumb_Release,
    thumb_GetIids, thumb_GetRuntimeClassName, thumb_GetTrustLevel,
    thumb_in_ReadAsync,
};

static HRESULT WINAPI thumb_out_WriteAsync( void *iface, IBuffer *buf, IAsyncOperationWithProgress_UINT32_UINT32 **op )
{
    IOutputStream *out = NULL;
    HRESULT hr = IRandomAccessStream_QueryInterface( thumb_from_iface( iface )->inner, &IID_IOutputStream, (void **)&out );
    if (FAILED( hr )) return hr;
    hr = IOutputStream_WriteAsync( out, buf, op );
    IOutputStream_Release( out );
    return hr;
}
static HRESULT WINAPI thumb_out_FlushAsync( void *iface, IAsyncOperation_boolean **op )
{
    IOutputStream *out = NULL;
    HRESULT hr = IRandomAccessStream_QueryInterface( thumb_from_iface( iface )->inner, &IID_IOutputStream, (void **)&out );
    if (FAILED( hr )) return hr;
    hr = IOutputStream_FlushAsync( out, op );
    IOutputStream_Release( out );
    return hr;
}
static const void *thumb_out_vtbl[] =
{
    thumb_QueryInterface, thumb_AddRef, thumb_Release,
    thumb_GetIids, thumb_GetRuntimeClassName, thumb_GetTrustLevel,
    thumb_out_WriteAsync, thumb_out_FlushAsync,
};

static HRESULT WINAPI thumb_closable_Close( void *iface )
{
    IClosable *c = NULL;
    HRESULT hr = IRandomAccessStream_QueryInterface( thumb_from_iface( iface )->inner, &IID_IClosable, (void **)&c );
    if (FAILED( hr )) return hr;
    hr = IClosable_Close( c );
    IClosable_Release( c );
    return hr;
}
static const void *thumb_closable_vtbl[] =
{
    thumb_QueryInterface, thumb_AddRef, thumb_Release,
    thumb_GetIids, thumb_GetRuntimeClassName, thumb_GetTrustLevel,
    thumb_closable_Close,
};

struct storage_image_props
{
    const void *vtbl;
    const void *vt_extra;
    LONG ref;
    UINT32 width;
    UINT32 height;
    HSTRING title;
};

static inline struct storage_image_props *img_props_from_vt( void *iface )
{
    return CONTAINING_RECORD( iface, struct storage_image_props, vtbl );
}
static inline struct storage_image_props *img_props_from_extra( void *iface )
{
    return CONTAINING_RECORD( iface, struct storage_image_props, vt_extra );
}
static HRESULT WINAPI iprops_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct storage_image_props *impl = img_props_from_vt( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IImageProperties_loc ))
    {
        *out = &impl->vtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IStorageItemExtraProperties_loc ))
    {
        *out = &impl->vt_extra;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI iprops_AddRef( void *iface ) { return InterlockedIncrement( &img_props_from_vt( iface )->ref ); }
static ULONG WINAPI iprops_Release( void *iface )
{
    struct storage_image_props *impl = img_props_from_vt( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        if (impl->title) WindowsDeleteString( impl->title );
        free( impl );
    }
    return ref;
}
static HRESULT WINAPI iprops_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI iprops_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Storage.FileProperties.ImageProperties", 46, n );
}
static HRESULT WINAPI iprops_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI iprops_get_Rating( void *iface, UINT32 *val ) { if (val) *val = 0; return S_OK; }
static HRESULT WINAPI iprops_put_Rating( void *iface, UINT32 val ) { return S_OK; }
struct hstring_empty_iter
{
    __FIIterator_1_HSTRING IIterator_HSTRING_iface;
    LONG ref;
};

static inline struct hstring_empty_iter *hstring_empty_iter_from_iface( __FIIterator_1_HSTRING *iface )
{
    return CONTAINING_RECORD( iface, struct hstring_empty_iter, IIterator_HSTRING_iface );
}

static HRESULT WINAPI hstring_empty_iter_QueryInterface( __FIIterator_1_HSTRING *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID___FIIterator_1_HSTRING ))
    {
        *out = iface;
        __FIIterator_1_HSTRING_AddRef( iface );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI hstring_empty_iter_AddRef( __FIIterator_1_HSTRING *iface )
{
    return InterlockedIncrement( &hstring_empty_iter_from_iface( iface )->ref );
}

static ULONG WINAPI hstring_empty_iter_Release( __FIIterator_1_HSTRING *iface )
{
    struct hstring_empty_iter *impl = hstring_empty_iter_from_iface( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI hstring_empty_iter_GetIids( __FIIterator_1_HSTRING *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}

static HRESULT WINAPI hstring_empty_iter_GetRuntimeClassName( __FIIterator_1_HSTRING *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IIterator`1<String>", 50, n );
}

static HRESULT WINAPI hstring_empty_iter_GetTrustLevel( __FIIterator_1_HSTRING *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI hstring_empty_iter_get_Current( __FIIterator_1_HSTRING *iface, HSTRING *val )
{
    if (val) *val = NULL;
    return E_BOUNDS;
}

static HRESULT WINAPI hstring_empty_iter_get_HasCurrent( __FIIterator_1_HSTRING *iface, boolean *val )
{
    if (!val) return E_POINTER;
    *val = FALSE;
    return S_OK;
}

static HRESULT WINAPI hstring_empty_iter_MoveNext( __FIIterator_1_HSTRING *iface, boolean *val )
{
    if (!val) return E_POINTER;
    *val = FALSE;
    return S_OK;
}

static HRESULT WINAPI hstring_empty_iter_GetMany( __FIIterator_1_HSTRING *iface, UINT32 size, HSTRING *items, UINT32 *val )
{
    if (!val) return E_POINTER;
    *val = 0;
    return S_OK;
}

static const __FIIterator_1_HSTRINGVtbl hstring_empty_iter_vtbl =
{
    hstring_empty_iter_QueryInterface,
    hstring_empty_iter_AddRef,
    hstring_empty_iter_Release,
    hstring_empty_iter_GetIids,
    hstring_empty_iter_GetRuntimeClassName,
    hstring_empty_iter_GetTrustLevel,
    hstring_empty_iter_get_Current,
    hstring_empty_iter_get_HasCurrent,
    hstring_empty_iter_MoveNext,
    hstring_empty_iter_GetMany,
};

static HRESULT hstring_empty_iter_create( __FIIterator_1_HSTRING **out )
{
    struct hstring_empty_iter *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->IIterator_HSTRING_iface.lpVtbl = &hstring_empty_iter_vtbl;
    impl->ref = 1;
    *out = &impl->IIterator_HSTRING_iface;
    return S_OK;
}

struct hstring_empty_view
{
    __FIVectorView_1_HSTRING IVectorView_HSTRING_iface;
    IIterable_HSTRING IIterable_HSTRING_iface;
    LONG ref;
};

static inline struct hstring_empty_view *hstring_empty_view_from_iface( __FIVectorView_1_HSTRING *iface )
{
    return CONTAINING_RECORD( iface, struct hstring_empty_view, IVectorView_HSTRING_iface );
}

static inline struct hstring_empty_view *hstring_empty_view_from_iterable( IIterable_HSTRING *iface )
{
    return CONTAINING_RECORD( iface, struct hstring_empty_view, IIterable_HSTRING_iface );
}

static HRESULT WINAPI hstring_empty_view_QueryInterface( __FIVectorView_1_HSTRING *iface, REFIID iid, void **out )
{
    struct hstring_empty_view *impl = hstring_empty_view_from_iface( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID___FIVectorView_1_HSTRING ))
    {
        *out = &impl->IVectorView_HSTRING_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IIterable_HSTRING ))
    {
        *out = &impl->IIterable_HSTRING_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI hstring_empty_view_AddRef( __FIVectorView_1_HSTRING *iface )
{
    return InterlockedIncrement( &hstring_empty_view_from_iface( iface )->ref );
}

static ULONG WINAPI hstring_empty_view_Release( __FIVectorView_1_HSTRING *iface )
{
    struct hstring_empty_view *impl = hstring_empty_view_from_iface( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI hstring_empty_view_GetIids( __FIVectorView_1_HSTRING *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}

static HRESULT WINAPI hstring_empty_view_GetRuntimeClassName( __FIVectorView_1_HSTRING *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IVectorView`1<String>", 52, n );
}

static HRESULT WINAPI hstring_empty_view_GetTrustLevel( __FIVectorView_1_HSTRING *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI hstring_empty_view_GetAt( __FIVectorView_1_HSTRING *iface, UINT32 index, HSTRING *val )
{
    if (val) *val = NULL;
    return E_BOUNDS;
}

static HRESULT WINAPI hstring_empty_view_get_Size( __FIVectorView_1_HSTRING *iface, UINT32 *val )
{
    if (!val) return E_POINTER;
    *val = 0;
    return S_OK;
}

static HRESULT WINAPI hstring_empty_view_IndexOf( __FIVectorView_1_HSTRING *iface, HSTRING elem, UINT32 *index, BOOLEAN *found )
{
    if (index) *index = 0;
    if (!found) return E_POINTER;
    *found = FALSE;
    return S_OK;
}

static HRESULT WINAPI hstring_empty_view_GetMany( __FIVectorView_1_HSTRING *iface, UINT32 start, UINT32 size, HSTRING *items, UINT32 *val )
{
    if (!val) return E_POINTER;
    *val = 0;
    return S_OK;
}

static const __FIVectorView_1_HSTRINGVtbl hstring_empty_view_vtbl =
{
    hstring_empty_view_QueryInterface,
    hstring_empty_view_AddRef,
    hstring_empty_view_Release,
    hstring_empty_view_GetIids,
    hstring_empty_view_GetRuntimeClassName,
    hstring_empty_view_GetTrustLevel,
    hstring_empty_view_GetAt,
    hstring_empty_view_get_Size,
    hstring_empty_view_IndexOf,
    hstring_empty_view_GetMany,
};

static HRESULT WINAPI hstring_empty_view_iter_QueryInterface( IIterable_HSTRING *iface, REFIID iid, void **out )
{
    return hstring_empty_view_QueryInterface( &hstring_empty_view_from_iterable( iface )->IVectorView_HSTRING_iface, iid, out );
}
static ULONG WINAPI hstring_empty_view_iter_AddRef( IIterable_HSTRING *iface )
{
    return hstring_empty_view_AddRef( &hstring_empty_view_from_iterable( iface )->IVectorView_HSTRING_iface );
}
static ULONG WINAPI hstring_empty_view_iter_Release( IIterable_HSTRING *iface )
{
    return hstring_empty_view_Release( &hstring_empty_view_from_iterable( iface )->IVectorView_HSTRING_iface );
}
static HRESULT WINAPI hstring_empty_view_iter_GetIids( IIterable_HSTRING *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}
static HRESULT WINAPI hstring_empty_view_iter_GetRuntimeClassName( IIterable_HSTRING *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IIterable`1<String>", 50, n );
}
static HRESULT WINAPI hstring_empty_view_iter_GetTrustLevel( IIterable_HSTRING *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI hstring_empty_view_iter_First( IIterable_HSTRING *iface, __FIIterator_1_HSTRING **first )
{
    if (!first) return E_POINTER;
    return hstring_empty_iter_create( first );
}

static const IIterable_HSTRINGVtbl hstring_empty_view_iter_vtbl =
{
    hstring_empty_view_iter_QueryInterface,
    hstring_empty_view_iter_AddRef,
    hstring_empty_view_iter_Release,
    hstring_empty_view_iter_GetIids,
    hstring_empty_view_iter_GetRuntimeClassName,
    hstring_empty_view_iter_GetTrustLevel,
    hstring_empty_view_iter_First,
};

static HRESULT hstring_empty_view_create( __FIVectorView_1_HSTRING **out )
{
    struct hstring_empty_view *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->IVectorView_HSTRING_iface.lpVtbl = &hstring_empty_view_vtbl;
    impl->IIterable_HSTRING_iface.lpVtbl = &hstring_empty_view_iter_vtbl;
    impl->ref = 1;
    *out = &impl->IVectorView_HSTRING_iface;
    return S_OK;
}

struct hstring_empty_vec
{
    IVector_HSTRING IVector_HSTRING_iface;
    IIterable_HSTRING IIterable_HSTRING_iface;
    LONG ref;
};

static inline struct hstring_empty_vec *hstring_empty_vec_from_iface( IVector_HSTRING *iface )
{
    return CONTAINING_RECORD( iface, struct hstring_empty_vec, IVector_HSTRING_iface );
}

static inline struct hstring_empty_vec *hstring_empty_vec_from_iterable( IIterable_HSTRING *iface )
{
    return CONTAINING_RECORD( iface, struct hstring_empty_vec, IIterable_HSTRING_iface );
}

static HRESULT WINAPI hstring_empty_vec_QueryInterface( IVector_HSTRING *iface, REFIID iid, void **out )
{
    struct hstring_empty_vec *impl = hstring_empty_vec_from_iface( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IVector_HSTRING ))
    {
        *out = &impl->IVector_HSTRING_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IIterable_HSTRING ))
    {
        *out = &impl->IIterable_HSTRING_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI hstring_empty_vec_AddRef( IVector_HSTRING *iface )
{
    return InterlockedIncrement( &hstring_empty_vec_from_iface( iface )->ref );
}

static ULONG WINAPI hstring_empty_vec_Release( IVector_HSTRING *iface )
{
    struct hstring_empty_vec *impl = hstring_empty_vec_from_iface( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI hstring_empty_vec_GetIids( IVector_HSTRING *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}

static HRESULT WINAPI hstring_empty_vec_GetRuntimeClassName( IVector_HSTRING *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IVector`1<String>", 48, n );
}

static HRESULT WINAPI hstring_empty_vec_GetTrustLevel( IVector_HSTRING *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI hstring_empty_vec_GetAt( IVector_HSTRING *iface, UINT32 index, HSTRING *val )
{
    if (val) *val = NULL;
    return E_BOUNDS;
}

static HRESULT WINAPI hstring_empty_vec_get_Size( IVector_HSTRING *iface, UINT32 *val )
{
    if (!val) return E_POINTER;
    *val = 0;
    return S_OK;
}

static HRESULT WINAPI hstring_empty_vec_GetView( IVector_HSTRING *iface, __FIVectorView_1_HSTRING **view )
{
    if (!view) return E_POINTER;
    return hstring_empty_view_create( view );
}

static HRESULT WINAPI hstring_empty_vec_IndexOf( IVector_HSTRING *iface, HSTRING elem, UINT32 *index, BOOLEAN *found )
{
    if (index) *index = 0;
    if (!found) return E_POINTER;
    *found = FALSE;
    return S_OK;
}

static HRESULT WINAPI hstring_empty_vec_SetAt( IVector_HSTRING *iface, UINT32 index, HSTRING val ) { return E_BOUNDS; }
static HRESULT WINAPI hstring_empty_vec_InsertAt( IVector_HSTRING *iface, UINT32 index, HSTRING val ) { return E_NOTIMPL; }
static HRESULT WINAPI hstring_empty_vec_RemoveAt( IVector_HSTRING *iface, UINT32 index ) { return E_BOUNDS; }
static HRESULT WINAPI hstring_empty_vec_Append( IVector_HSTRING *iface, HSTRING val ) { return E_NOTIMPL; }
static HRESULT WINAPI hstring_empty_vec_RemoveAtEnd( IVector_HSTRING *iface ) { return E_BOUNDS; }
static HRESULT WINAPI hstring_empty_vec_Clear( IVector_HSTRING *iface ) { return S_OK; }

static HRESULT WINAPI hstring_empty_vec_GetMany( IVector_HSTRING *iface, UINT32 start, UINT32 size, HSTRING *items, UINT32 *val )
{
    if (!val) return E_POINTER;
    *val = 0;
    return S_OK;
}

static HRESULT WINAPI hstring_empty_vec_ReplaceAll( IVector_HSTRING *iface, UINT32 count, HSTRING *items ) { return E_NOTIMPL; }

static const IVector_HSTRINGVtbl hstring_empty_vec_vtbl =
{
    hstring_empty_vec_QueryInterface,
    hstring_empty_vec_AddRef,
    hstring_empty_vec_Release,
    hstring_empty_vec_GetIids,
    hstring_empty_vec_GetRuntimeClassName,
    hstring_empty_vec_GetTrustLevel,
    hstring_empty_vec_GetAt,
    hstring_empty_vec_get_Size,
    hstring_empty_vec_GetView,
    hstring_empty_vec_IndexOf,
    hstring_empty_vec_SetAt,
    hstring_empty_vec_InsertAt,
    hstring_empty_vec_RemoveAt,
    hstring_empty_vec_Append,
    hstring_empty_vec_RemoveAtEnd,
    hstring_empty_vec_Clear,
    hstring_empty_vec_GetMany,
    hstring_empty_vec_ReplaceAll,
};

static HRESULT WINAPI hstring_empty_vec_iter_QueryInterface( IIterable_HSTRING *iface, REFIID iid, void **out )
{
    return hstring_empty_vec_QueryInterface( &hstring_empty_vec_from_iterable( iface )->IVector_HSTRING_iface, iid, out );
}
static ULONG WINAPI hstring_empty_vec_iter_AddRef( IIterable_HSTRING *iface )
{
    return hstring_empty_vec_AddRef( &hstring_empty_vec_from_iterable( iface )->IVector_HSTRING_iface );
}
static ULONG WINAPI hstring_empty_vec_iter_Release( IIterable_HSTRING *iface )
{
    return hstring_empty_vec_Release( &hstring_empty_vec_from_iterable( iface )->IVector_HSTRING_iface );
}
static HRESULT WINAPI hstring_empty_vec_iter_GetIids( IIterable_HSTRING *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}
static HRESULT WINAPI hstring_empty_vec_iter_GetRuntimeClassName( IIterable_HSTRING *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IIterable`1<String>", 50, n );
}
static HRESULT WINAPI hstring_empty_vec_iter_GetTrustLevel( IIterable_HSTRING *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI hstring_empty_vec_iter_First( IIterable_HSTRING *iface, __FIIterator_1_HSTRING **first )
{
    if (!first) return E_POINTER;
    return hstring_empty_iter_create( first );
}

static const IIterable_HSTRINGVtbl hstring_empty_vec_iter_vtbl =
{
    hstring_empty_vec_iter_QueryInterface,
    hstring_empty_vec_iter_AddRef,
    hstring_empty_vec_iter_Release,
    hstring_empty_vec_iter_GetIids,
    hstring_empty_vec_iter_GetRuntimeClassName,
    hstring_empty_vec_iter_GetTrustLevel,
    hstring_empty_vec_iter_First,
};

static HRESULT hstring_empty_vec_create( IVector_HSTRING **out )
{
    struct hstring_empty_vec *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->IVector_HSTRING_iface.lpVtbl = &hstring_empty_vec_vtbl;
    impl->IIterable_HSTRING_iface.lpVtbl = &hstring_empty_vec_iter_vtbl;
    impl->ref = 1;
    *out = &impl->IVector_HSTRING_iface;
    return S_OK;
}

static HRESULT WINAPI iprops_get_Keywords( void *iface, void **out )
{
    if (!out) return E_POINTER;
    return hstring_empty_vec_create( (IVector_HSTRING **)out );
}
static HRESULT WINAPI iprops_get_DateTaken( void *iface, INT64 *val ) { if (val) *val = 0; return S_OK; }
static HRESULT WINAPI iprops_put_DateTaken( void *iface, INT64 val ) { return S_OK; }
static HRESULT WINAPI iprops_get_Width( void *iface, UINT32 *val )
{
    if (val) *val = img_props_from_vt( iface )->width;
    return S_OK;
}
static HRESULT WINAPI iprops_get_Height( void *iface, UINT32 *val )
{
    if (val) *val = img_props_from_vt( iface )->height;
    return S_OK;
}
static HRESULT WINAPI iprops_get_Title( void *iface, HSTRING *out )
{
    return WindowsDuplicateString( img_props_from_vt( iface )->title, out );
}
static HRESULT WINAPI iprops_put_Title( void *iface, HSTRING val )
{
    struct storage_image_props *impl = img_props_from_vt( iface );
    if (impl->title) WindowsDeleteString( impl->title );
    impl->title = NULL;
    return WindowsDuplicateString( val, &impl->title );
}
static HRESULT WINAPI iprops_get_Null( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI iprops_get_Str( void *iface, HSTRING *out ) { return WindowsCreateString( L"", 0, out ); }
static HRESULT WINAPI iprops_put_Str( void *iface, HSTRING val ) { return S_OK; }
static HRESULT WINAPI iprops_get_Orientation( void *iface, UINT32 *val ) { if (val) *val = 1; return S_OK; }
static HRESULT WINAPI iprops_get_PeopleNames( void *iface, void **out )
{
    if (!out) return E_POINTER;
    return hstring_empty_view_create( (__FIVectorView_1_HSTRING **)out );
}

static const void *img_props_vtbl[] =
{
    iprops_QueryInterface, iprops_AddRef, iprops_Release,
    iprops_GetIids, iprops_GetRuntimeClassName, iprops_GetTrustLevel,
    iprops_get_Rating, iprops_put_Rating, iprops_get_Keywords,
    iprops_get_DateTaken, iprops_put_DateTaken,
    iprops_get_Width, iprops_get_Height,
    iprops_get_Title, iprops_put_Title,
    iprops_get_Null, iprops_get_Null,
    iprops_get_Str, iprops_put_Str, iprops_get_Str, iprops_put_Str,
    iprops_get_Orientation, iprops_get_PeopleNames,
};

struct storage_content_props
{
    const void *vtbl;
    const void *vt_extra;
    LONG ref;
    WCHAR path[STORAGE_MAX_PATH];
};

static inline struct storage_content_props *cprops_from_vt( void *iface )
{
    return CONTAINING_RECORD( iface, struct storage_content_props, vtbl );
}
static inline struct storage_content_props *cprops_from_extra( void *iface )
{
    return CONTAINING_RECORD( iface, struct storage_content_props, vt_extra );
}
static HRESULT WINAPI cprops_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct storage_content_props *impl = cprops_from_vt( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IStorageItemContentProperties_loc ))
    {
        *out = &impl->vtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IStorageItemExtraProperties_loc ))
    {
        *out = &impl->vt_extra;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI cprops_AddRef( void *iface ) { return InterlockedIncrement( &cprops_from_vt( iface )->ref ); }
static ULONG WINAPI cprops_Release( void *iface )
{
    struct storage_content_props *impl = cprops_from_vt( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}
static HRESULT WINAPI cprops_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI cprops_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Storage.FileProperties.StorageItemContentProperties", 59, n );
}
static HRESULT WINAPI cprops_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI iprops_extra_QueryInterface( void *iface, REFIID iid, void **out )
{
    return iprops_QueryInterface( &img_props_from_extra( iface )->vtbl, iid, out );
}
static ULONG WINAPI iprops_extra_AddRef( void *iface ) { return iprops_AddRef( &img_props_from_extra( iface )->vtbl ); }
static ULONG WINAPI iprops_extra_Release( void *iface ) { return iprops_Release( &img_props_from_extra( iface )->vtbl ); }
static HRESULT WINAPI iprops_extra_Retrieve( void *iface, void *props, void **op ) { if (op) *op = NULL; return E_NOTIMPL; }
static HRESULT WINAPI iprops_extra_Save( void *iface, void *props, void **op ) { if (op) *op = NULL; return E_NOTIMPL; }
static HRESULT WINAPI iprops_extra_SaveAll( void *iface, void **op ) { if (op) *op = NULL; return E_NOTIMPL; }
static const void *iprops_extra_vtbl[] =
{
    iprops_extra_QueryInterface, iprops_extra_AddRef, iprops_extra_Release,
    iprops_GetIids, iprops_GetRuntimeClassName, iprops_GetTrustLevel,
    iprops_extra_Retrieve, iprops_extra_Save, iprops_extra_SaveAll,
};

static HRESULT WINAPI cprops_GetImagePropertiesAsync( void *iface, void **op )
{
    struct storage_image_props *ip;
    HRESULT hr;
    if (!op) return E_POINTER;
    *op = NULL;
    if (!(ip = calloc( 1, sizeof(*ip) ))) return E_OUTOFMEMORY;
    ip->vtbl = img_props_vtbl;
    ip->vt_extra = iprops_extra_vtbl;
    ip->ref = 1;
    ip->width = 400;
    ip->height = 300;
    hr = async_operation_inspectable_create( &IID_IAsyncOperation_ImageProperties_loc,
                                             L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.FileProperties.ImageProperties>",
                                             (IInspectable *)&ip->vtbl, op );
    iprops_Release( &ip->vtbl );
    return hr;
}
static HRESULT WINAPI cprops_GetNotImpl( void *iface, void **op ) { if (op) *op = NULL; return E_NOTIMPL; }
static const void *cprops_vtbl[] =
{
    cprops_QueryInterface, cprops_AddRef, cprops_Release,
    cprops_GetIids, cprops_GetRuntimeClassName, cprops_GetTrustLevel,
    cprops_GetNotImpl, cprops_GetNotImpl, cprops_GetImagePropertiesAsync, cprops_GetNotImpl,
};
static HRESULT WINAPI cprops_extra_QueryInterface( void *iface, REFIID iid, void **out )
{
    return cprops_QueryInterface( &cprops_from_extra( iface )->vtbl, iid, out );
}
static ULONG WINAPI cprops_extra_AddRef( void *iface ) { return cprops_AddRef( &cprops_from_extra( iface )->vtbl ); }
static ULONG WINAPI cprops_extra_Release( void *iface ) { return cprops_Release( &cprops_from_extra( iface )->vtbl ); }
static HRESULT WINAPI cprops_extra_Retrieve( void *iface, void *props, void **op ) { if (op) *op = NULL; return E_NOTIMPL; }
static HRESULT WINAPI cprops_extra_Save( void *iface, void *props, void **op ) { if (op) *op = NULL; return E_NOTIMPL; }
static HRESULT WINAPI cprops_extra_SaveAll( void *iface, void **op ) { if (op) *op = NULL; return E_NOTIMPL; }
static const void *cprops_extra_vtbl[] =
{
    cprops_extra_QueryInterface, cprops_extra_AddRef, cprops_extra_Release,
    cprops_GetIids, cprops_GetRuntimeClassName, cprops_GetTrustLevel,
    cprops_extra_Retrieve, cprops_extra_Save, cprops_extra_SaveAll,
};

static inline struct storage_file *impl_from_IStorageItemProperties( void *iface )
{
    return CONTAINING_RECORD( iface, struct storage_file, IStorageItemProperties_iface );
}
static inline struct storage_file *impl_from_IStorageItemProperties2( void *iface )
{
    return CONTAINING_RECORD( iface, struct storage_file, IStorageItemProperties2_iface );
}
static HRESULT WINAPI sf_props_QueryInterface( void *iface, REFIID iid, void **out )
{
    return storage_file_QueryInterface( &impl_from_IStorageItemProperties( iface )->IStorageFile_iface, iid, out );
}
static ULONG WINAPI sf_props_AddRef( void *iface ) { return storage_file_AddRef( &impl_from_IStorageItemProperties( iface )->IStorageFile_iface ); }
static ULONG WINAPI sf_props_Release( void *iface ) { return storage_file_Release( &impl_from_IStorageItemProperties( iface )->IStorageFile_iface ); }
static HRESULT WINAPI sf_props_GetIids( void *iface, ULONG *c, IID **i )
{
    return storage_file_GetIids( &impl_from_IStorageItemProperties( iface )->IStorageFile_iface, c, i );
}
static HRESULT WINAPI sf_props_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return storage_file_GetRuntimeClassName( &impl_from_IStorageItemProperties( iface )->IStorageFile_iface, n );
}
static HRESULT WINAPI sf_props_GetTrustLevel( void *iface, TrustLevel *l )
{
    return storage_file_GetTrustLevel( &impl_from_IStorageItemProperties( iface )->IStorageFile_iface, l );
}
static HRESULT WINAPI sf_props_GetThumbnailAsync( void *iface, UINT32 mode, UINT32 req_size, UINT32 opts, void **op )
{
    struct storage_file *impl = impl_from_IStorageItemProperties( iface );
    IRandomAccessStream *stream = NULL;
    struct storage_thumbnail *thumb;
    HRESULT hr;
    if (!op) return E_POINTER;
    *op = NULL;
    if (FAILED(hr = in_memory_stream_create_from_file( impl->path, TRUE, &stream ))) return hr;
    if (!(thumb = calloc( 1, sizeof(*thumb) )))
    {
        IRandomAccessStream_Release( stream );
        return E_OUTOFMEMORY;
    }
    thumb->vt_thumb_props = thumb_props_vtbl;
    thumb->vt_stream = thumb_stream_vtbl;
    thumb->vt_in = thumb_in_vtbl;
    thumb->vt_out = thumb_out_vtbl;
    thumb->vt_closable = thumb_closable_vtbl;
    thumb->inner = stream;
    thumb->ref = 1;
    thumb->width = req_size ? req_size : 400;
    thumb->height = req_size ? req_size : 300;
    hr = async_operation_inspectable_create( &IID_IAsyncOperation_StorageItemThumbnail_loc,
                                             L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.FileProperties.StorageItemThumbnail>",
                                             (IInspectable *)&thumb->vt_thumb_props, op );
    thumb_Release( &thumb->vt_thumb_props );
    return hr;
}
static HRESULT WINAPI sf_props_GetThumbnailDefSizeOpts( void *iface, UINT32 mode, void **op )
{
    return sf_props_GetThumbnailAsync( iface, mode, 256, 0, op );
}
static HRESULT WINAPI sf_props_GetThumbnailDefOpts( void *iface, UINT32 mode, UINT32 req_size, void **op )
{
    return sf_props_GetThumbnailAsync( iface, mode, req_size, 0, op );
}
static HRESULT WINAPI sf_props_get_DisplayName( void *iface, HSTRING *out )
{
    struct storage_file *impl = impl_from_IStorageItemProperties( iface );
    return WindowsCreateString( impl->name, lstrlenW( impl->name ), out );
}
static HRESULT WINAPI sf_props_get_DisplayType( void *iface, HSTRING *out )
{
    return WindowsCreateString( L"File", 4, out );
}
static HRESULT WINAPI sf_props_get_FolderRelativeId( void *iface, HSTRING *out )
{
    struct storage_file *impl = impl_from_IStorageItemProperties( iface );
    return WindowsCreateString( impl->name, lstrlenW( impl->name ), out );
}
static HRESULT WINAPI sf_props_get_Properties( void *iface, void **out )
{
    struct storage_file *impl = impl_from_IStorageItemProperties( iface );
    struct storage_content_props *cp;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!(cp = calloc( 1, sizeof(*cp) ))) return E_OUTOFMEMORY;
    cp->vtbl = cprops_vtbl;
    cp->vt_extra = cprops_extra_vtbl;
    cp->ref = 1;
    lstrcpynW( cp->path, impl->path, ARRAY_SIZE(cp->path) );
    *out = &cp->vtbl;
    return S_OK;
}
static const void *sf_props_vtbl[] =
{
    sf_props_QueryInterface, sf_props_AddRef, sf_props_Release,
    sf_props_GetIids, sf_props_GetRuntimeClassName, sf_props_GetTrustLevel,
    sf_props_GetThumbnailDefSizeOpts, sf_props_GetThumbnailDefOpts, sf_props_GetThumbnailAsync,
    sf_props_get_DisplayName, sf_props_get_DisplayType, sf_props_get_FolderRelativeId,
    sf_props_get_Properties,
};
static HRESULT WINAPI sf_props2_QueryInterface( void *iface, REFIID iid, void **out )
{
    return storage_file_QueryInterface( &impl_from_IStorageItemProperties2( iface )->IStorageFile_iface, iid, out );
}
static ULONG WINAPI sf_props2_AddRef( void *iface ) { return storage_file_AddRef( &impl_from_IStorageItemProperties2( iface )->IStorageFile_iface ); }
static ULONG WINAPI sf_props2_Release( void *iface ) { return storage_file_Release( &impl_from_IStorageItemProperties2( iface )->IStorageFile_iface ); }
static HRESULT WINAPI sf_props2_GetIids( void *iface, ULONG *c, IID **i )
{
    return storage_file_GetIids( &impl_from_IStorageItemProperties2( iface )->IStorageFile_iface, c, i );
}
static HRESULT WINAPI sf_props2_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return storage_file_GetRuntimeClassName( &impl_from_IStorageItemProperties2( iface )->IStorageFile_iface, n );
}
static HRESULT WINAPI sf_props2_GetTrustLevel( void *iface, TrustLevel *l )
{
    return storage_file_GetTrustLevel( &impl_from_IStorageItemProperties2( iface )->IStorageFile_iface, l );
}
static HRESULT WINAPI sf_props2_GetScaledDefSizeOpts( void *iface, UINT32 mode, void **op )
{
    return sf_props_GetThumbnailAsync( &impl_from_IStorageItemProperties2( iface )->IStorageItemProperties_iface, mode, 256, 0, op );
}
static HRESULT WINAPI sf_props2_GetScaledDefOpts( void *iface, UINT32 mode, UINT32 req_size, void **op )
{
    return sf_props_GetThumbnailAsync( &impl_from_IStorageItemProperties2( iface )->IStorageItemProperties_iface, mode, req_size, 0, op );
}
static HRESULT WINAPI sf_props2_GetScaled( void *iface, UINT32 mode, UINT32 req_size, UINT32 opts, void **op )
{
    return sf_props_GetThumbnailAsync( &impl_from_IStorageItemProperties2( iface )->IStorageItemProperties_iface, mode, req_size, opts, op );
}
static const void *sf_props2_vtbl[] =
{
    sf_props2_QueryInterface, sf_props2_AddRef, sf_props2_Release,
    sf_props2_GetIids, sf_props2_GetRuntimeClassName, sf_props2_GetTrustLevel,
    sf_props2_GetScaledDefSizeOpts, sf_props2_GetScaledDefOpts, sf_props2_GetScaled,
};

static const GUID IID_IStorageProvider_loc = {0xe705eed4, 0xd478, 0x47d6, {0xba, 0x46, 0x1a, 0x8e, 0xbe, 0x11, 0x4a, 0x20}};

static HRESULT WINAPI storage_provider_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IStorageProvider_loc ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI storage_provider_AddRef( void *iface ) { return 2; }
static ULONG WINAPI storage_provider_Release( void *iface ) { return 1; }
static HRESULT WINAPI storage_provider_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (!count || !iids) return E_POINTER;
    *count = 0;
    *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI storage_provider_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Storage.StorageProvider", 31, name );
}
static HRESULT WINAPI storage_provider_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI storage_provider_get_Id( void *iface, HSTRING *value )
{
    if (!value) return E_POINTER;
    return WindowsCreateString( L"computer", 8, value );
}
static HRESULT WINAPI storage_provider_get_DisplayName( void *iface, HSTRING *value )
{
    if (!value) return E_POINTER;
    return WindowsCreateString( L"This PC", 7, value );
}
static const void *storage_provider_vtbl[] =
{
    storage_provider_QueryInterface, storage_provider_AddRef, storage_provider_Release,
    storage_provider_GetIids, storage_provider_GetRuntimeClassName, storage_provider_GetTrustLevel,
    storage_provider_get_Id, storage_provider_get_DisplayName,
};
static struct { const void *lpVtbl; } storage_provider_obj = { storage_provider_vtbl };

static inline struct storage_file *impl_from_IStorageItemPropertiesWithProvider( void *iface )
{
    return CONTAINING_RECORD( iface, struct storage_file, IStorageItemPropertiesWithProvider_iface );
}
static HRESULT WINAPI sf_provider_QueryInterface( void *iface, REFIID iid, void **out )
{
    return storage_file_QueryInterface( &impl_from_IStorageItemPropertiesWithProvider( iface )->IStorageFile_iface, iid, out );
}
static ULONG WINAPI sf_provider_AddRef( void *iface )
{
    return storage_file_AddRef( &impl_from_IStorageItemPropertiesWithProvider( iface )->IStorageFile_iface );
}
static ULONG WINAPI sf_provider_Release( void *iface )
{
    return storage_file_Release( &impl_from_IStorageItemPropertiesWithProvider( iface )->IStorageFile_iface );
}
static HRESULT WINAPI sf_provider_GetIids( void *iface, ULONG *c, IID **i )
{
    return storage_file_GetIids( &impl_from_IStorageItemPropertiesWithProvider( iface )->IStorageFile_iface, c, i );
}
static HRESULT WINAPI sf_provider_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return storage_file_GetRuntimeClassName( &impl_from_IStorageItemPropertiesWithProvider( iface )->IStorageFile_iface, n );
}
static HRESULT WINAPI sf_provider_GetTrustLevel( void *iface, TrustLevel *l )
{
    return storage_file_GetTrustLevel( &impl_from_IStorageItemPropertiesWithProvider( iface )->IStorageFile_iface, l );
}
static HRESULT WINAPI sf_provider_get_Provider( void *iface, void **value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = &storage_provider_obj;
    return S_OK;
}
static const void *sf_provider_vtbl[] =
{
    sf_provider_QueryInterface, sf_provider_AddRef, sf_provider_Release,
    sf_provider_GetIids, sf_provider_GetRuntimeClassName, sf_provider_GetTrustLevel,
    sf_provider_get_Provider,
};

HRESULT storage_file_create( const WCHAR *path, IStorageFile **out )
{
    struct storage_file *impl;
    const WCHAR *last_slash;
    const WCHAR *last_dot;

    if (!out) return E_POINTER;
    *out = NULL;

    if (!(impl = calloc( 1, sizeof(*impl) )))
        return E_OUTOFMEMORY;

    impl->IStorageFile_iface.lpVtbl = &storage_file_vtbl;
    impl->IStorageFile2_iface.lpVtbl = &storage_file2_vtbl;
    impl->IStorageItem_iface.lpVtbl = &storage_item_file_vtbl;
    impl->IStorageItem2_iface.lpVtbl = &storage_item2_file_vtbl;
    impl->IRandomAccessStreamReference_iface.lpVtbl = &storage_file_stream_ref_vtbl;
    impl->IInputStreamReference_iface.lpVtbl = &storage_file_input_ref_vtbl;
    impl->IStorageItemProperties_iface = sf_props_vtbl;
    impl->IStorageItemProperties2_iface = sf_props2_vtbl;
    impl->IStorageItemPropertiesWithProvider_iface = sf_provider_vtbl;
    impl->ref = 1;

    lstrcpynW( impl->path, path, ARRAY_SIZE(impl->path) );

    last_slash = wcsrchr( impl->path, '\\' );
    if (!last_slash) last_slash = wcsrchr( impl->path, '/' );
    lstrcpyW( impl->name, last_slash ? last_slash + 1 : impl->path );

    last_dot = wcsrchr( impl->name, '.' );
    if (last_dot)
        lstrcpynW( impl->file_type, last_dot, ARRAY_SIZE(impl->file_type) );
    else
        impl->file_type[0] = 0;

    *out = &impl->IStorageFile_iface;
    TRACE( "created StorageFile %p for path %s\n", *out, debugstr_w( impl->path ) );
    return S_OK;
}

/* -------------------------------------------------------------------------- */
/* StorageFile Factory & Statics                                              */
/* -------------------------------------------------------------------------- */

struct storage_file_statics
{
    IActivationFactory IActivationFactory_iface;
    IStorageFileStatics IStorageFileStatics_iface;
    IStorageFile IStorageFile_iface;
    LONG ref;
};

static inline struct storage_file_statics *impl_from_IActivationFactory_StorageFile( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct storage_file_statics, IActivationFactory_iface );
}

static HRESULT WINAPI storage_file_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct storage_file_statics *impl = impl_from_IActivationFactory_StorageFile( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &impl->IActivationFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IStorageFileStatics ))
    {
        *out = &impl->IStorageFileStatics_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    /* Windows aggregates the class default interface (IStorageFile) on the factory
     * object: QI for IID_IStorageFile on the factory succeeds (CsWinRT probes the
     * factory for the class interfaces). The factory is not an instance; instance
     * method calls fail. */
    if (IsEqualGUID( iid, &IID_IStorageFile ))
    {
        *out = &impl->IStorageFile_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    WARN( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI storage_file_factory_AddRef( IActivationFactory *iface )
{
    struct storage_file_statics *impl = impl_from_IActivationFactory_StorageFile( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI storage_file_factory_Release( IActivationFactory *iface )
{
    struct storage_file_statics *impl = impl_from_IActivationFactory_StorageFile( iface );
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI storage_file_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    IID factory_iids[] =
    {
        IID_IActivationFactory,
        IID_IStorageFileStatics,
        IID_IStorageFile,
    };
    IID *array;

    if (!iid_count || !iids) return E_INVALIDARG;
    if (!(array = CoTaskMemAlloc( sizeof(factory_iids) ))) return E_OUTOFMEMORY;
    memcpy( array, factory_iids, sizeof(factory_iids) );
    *iid_count = ARRAY_SIZE(factory_iids);
    *iids = array;
    return S_OK;
}

static HRESULT WINAPI storage_file_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.StorageFile", 27, class_name );
}

static HRESULT WINAPI storage_file_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI storage_file_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "iface %p, instance %p stub!\n", iface, instance );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl storage_file_factory_vtbl =
{
    storage_file_factory_QueryInterface,
    storage_file_factory_AddRef,
    storage_file_factory_Release,
    storage_file_factory_GetIids,
    storage_file_factory_GetRuntimeClassName,
    storage_file_factory_GetTrustLevel,
    storage_file_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( storage_file_statics, IStorageFileStatics, struct storage_file_statics, IActivationFactory_iface )

static HRESULT WINAPI storage_file_statics_GetFileFromPathAsync( IStorageFileStatics *iface, HSTRING path,
                                                                IAsyncOperation_StorageFile **operation )
{
    const WCHAR *raw_path;
    IStorageFile *file;
    HRESULT hr;

    TRACE( "iface %p, path %s, operation %p.\n", iface, debugstr_hstring( path ), operation );

    if (!path || !operation) return E_POINTER;

    raw_path = WindowsGetStringRawBuffer( path, NULL );
    if (FAILED(hr = storage_file_create( raw_path, &file )))
        return hr;

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_StorageFile,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFile>",
                                            (IInspectable *)file, (void **)operation );
    IStorageFile_Release( file );
    return hr;
}

static HRESULT WINAPI storage_file_statics_GetFileFromApplicationUriAsync( IStorageFileStatics *iface, IUriRuntimeClass *uri,
                                                                          IAsyncOperation_StorageFile **operation )
{
    HSTRING raw_uri_str;
    const WCHAR *raw_uri;
    WCHAR path[STORAGE_MAX_PATH];
    IStorageFile *file;
    HRESULT hr;

    if (!uri || !operation) return E_POINTER;

    if (FAILED(hr = IUriRuntimeClass_get_RawUri( uri, &raw_uri_str )))
        return hr;

    raw_uri = WindowsGetStringRawBuffer( raw_uri_str, NULL );
    if (!wcsncmp( raw_uri, L"ms-appx:///", 11 ))
    {
        WCHAR *slash;
        GetModuleFileNameW( NULL, path, STORAGE_MAX_PATH );
        if ((slash = wcsrchr( path, '\\' ))) *slash = 0;
        swprintf( path + wcslen( path ), STORAGE_MAX_PATH - wcslen( path ), L"\\%ls", raw_uri + 11 );
    }
    else
    {
        lstrcpynW( path, raw_uri, STORAGE_MAX_PATH );
    }
    WindowsDeleteString( raw_uri_str );

    if (FAILED(hr = storage_file_create( path, &file )))
        return hr;

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_StorageFile,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFile>",
                                            (IInspectable *)file, (void **)operation );
    IStorageFile_Release( file );
    return hr;
}

static HRESULT WINAPI storage_file_statics_CreateStreamedFileAsync( IStorageFileStatics *iface, HSTRING name,
                                                                   IStreamedFileDataRequestedHandler *handler,
                                                                   IRandomAccessStreamReference *thumb,
                                                                   IAsyncOperation_StorageFile **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_file_statics_ReplaceWithStreamedFileAsync( IStorageFileStatics *iface, IStorageFile *replace,
                                                                        IStreamedFileDataRequestedHandler *handler,
                                                                        IRandomAccessStreamReference *thumb,
                                                                        IAsyncOperation_StorageFile **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_file_statics_CreateStreamedFileFromUriAsync( IStorageFileStatics *iface, HSTRING name,
                                                                          IUriRuntimeClass *uri,
                                                                          IRandomAccessStreamReference *thumb,
                                                                          IAsyncOperation_StorageFile **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_file_statics_ReplaceWithStreamedFileFromUriAsync( IStorageFileStatics *iface, IStorageFile *replace,
                                                                              IUriRuntimeClass *uri,
                                                                              IRandomAccessStreamReference *thumb,
                                                                              IAsyncOperation_StorageFile **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static const struct IStorageFileStaticsVtbl storage_file_statics_vtbl =
{
    storage_file_statics_QueryInterface,
    storage_file_statics_AddRef,
    storage_file_statics_Release,
    storage_file_statics_GetIids,
    storage_file_statics_GetRuntimeClassName,
    storage_file_statics_GetTrustLevel,
    storage_file_statics_GetFileFromPathAsync,
    storage_file_statics_GetFileFromApplicationUriAsync,
    storage_file_statics_CreateStreamedFileAsync,
    storage_file_statics_ReplaceWithStreamedFileAsync,
    storage_file_statics_CreateStreamedFileFromUriAsync,
    storage_file_statics_ReplaceWithStreamedFileFromUriAsync,
};

DEFINE_IINSPECTABLE_( storage_file_def, IStorageFile, struct storage_file_statics, impl_from_IStorageFile_factory,
                      IStorageFile_iface, &impl->IActivationFactory_iface )

#define STORAGE_FACTORY_STUB( name, proto ) \
    static HRESULT WINAPI name proto { return E_FAIL; }

STORAGE_FACTORY_STUB( storage_file_def_get_FileType, ( IStorageFile *iface, HSTRING *value ) )
STORAGE_FACTORY_STUB( storage_file_def_get_ContentType, ( IStorageFile *iface, HSTRING *value ) )
STORAGE_FACTORY_STUB( storage_file_def_OpenAsync, ( IStorageFile *iface, FileAccessMode mode,
    __FIAsyncOperation_1_Windows__CStorage__CStreams__CIRandomAccessStream **operation ) )
STORAGE_FACTORY_STUB( storage_file_def_OpenTransactedWriteAsync, ( IStorageFile *iface,
    __FIAsyncOperation_1_Windows__CStorage__CStorageStreamTransaction **operation ) )
STORAGE_FACTORY_STUB( storage_file_def_CopyOverloadDefaultNameAndOptions, ( IStorageFile *iface, IStorageFolder *folder,
    __FIAsyncOperation_1_Windows__CStorage__CStorageFile **operation ) )
STORAGE_FACTORY_STUB( storage_file_def_CopyOverloadDefaultOptions, ( IStorageFile *iface, IStorageFolder *folder,
    HSTRING name, __FIAsyncOperation_1_Windows__CStorage__CStorageFile **operation ) )
STORAGE_FACTORY_STUB( storage_file_def_CopyOverload, ( IStorageFile *iface, IStorageFolder *folder, HSTRING name,
    NameCollisionOption option, __FIAsyncOperation_1_Windows__CStorage__CStorageFile **operation ) )
STORAGE_FACTORY_STUB( storage_file_def_CopyAndReplaceAsync, ( IStorageFile *iface, IStorageFile *file,
    IAsyncAction **operation ) )
STORAGE_FACTORY_STUB( storage_file_def_MoveOverloadDefaultNameAndOptions, ( IStorageFile *iface, IStorageFolder *folder,
    IAsyncAction **operation ) )
STORAGE_FACTORY_STUB( storage_file_def_MoveOverloadDefaultOptions, ( IStorageFile *iface, IStorageFolder *folder,
    HSTRING name, IAsyncAction **operation ) )
STORAGE_FACTORY_STUB( storage_file_def_MoveOverload, ( IStorageFile *iface, IStorageFolder *folder, HSTRING name,
    NameCollisionOption option, IAsyncAction **operation ) )
STORAGE_FACTORY_STUB( storage_file_def_MoveAndReplaceAsync, ( IStorageFile *iface, IStorageFile *file,
    IAsyncAction **operation ) )

static const struct IStorageFileVtbl storage_file_def_vtbl =
{
    storage_file_def_QueryInterface,
    storage_file_def_AddRef,
    storage_file_def_Release,
    storage_file_def_GetIids,
    storage_file_def_GetRuntimeClassName,
    storage_file_def_GetTrustLevel,
    storage_file_def_get_FileType,
    storage_file_def_get_ContentType,
    storage_file_def_OpenAsync,
    storage_file_def_OpenTransactedWriteAsync,
    storage_file_def_CopyOverloadDefaultNameAndOptions,
    storage_file_def_CopyOverloadDefaultOptions,
    storage_file_def_CopyOverload,
    storage_file_def_CopyAndReplaceAsync,
    storage_file_def_MoveOverloadDefaultNameAndOptions,
    storage_file_def_MoveOverloadDefaultOptions,
    storage_file_def_MoveOverload,
    storage_file_def_MoveAndReplaceAsync,
};

static struct storage_file_statics storage_file_statics_obj =
{
    {&storage_file_factory_vtbl},
    {&storage_file_statics_vtbl},
    {&storage_file_def_vtbl},
    1,
};

IActivationFactory *storage_file_factory = &storage_file_statics_obj.IActivationFactory_iface;

/* -------------------------------------------------------------------------- */
/* StorageFolder implementation                                               */
/* -------------------------------------------------------------------------- */

static const GUID IID_IStorageFolderQueryOperations_local =
    { 0xcb43ccc9, 0x446b, 0x4a4f, { 0xbe, 0x97, 0x75, 0x77, 0x71, 0xbe, 0x52, 0x03 } };

struct storage_folder
{
    IStorageFolder IStorageFolder_iface;
    IStorageItem IStorageItem_iface;
    IStorageItem2 IStorageItem2_iface;
    IInspectable IStorageFolderQueryOperations_iface;
    LONG ref;

    WCHAR path[STORAGE_MAX_PATH];
    WCHAR name[STORAGE_MAX_PATH];
};

static inline struct storage_folder *impl_from_IStorageFolder( IStorageFolder *iface )
{
    return CONTAINING_RECORD( iface, struct storage_folder, IStorageFolder_iface );
}

static inline struct storage_folder *impl_from_IStorageItem2_Folder( IStorageItem2 *iface )
{
    return CONTAINING_RECORD( iface, struct storage_folder, IStorageItem2_iface );
}

static HRESULT WINAPI storage_item2_folder_QueryInterface( IStorageItem2 *iface, REFIID iid, void **out )
{
    struct storage_folder *impl = impl_from_IStorageItem2_Folder( iface );
    return IStorageFolder_QueryInterface( &impl->IStorageFolder_iface, iid, out );
}
static ULONG WINAPI storage_item2_folder_AddRef( IStorageItem2 *iface )
{
    struct storage_folder *impl = impl_from_IStorageItem2_Folder( iface );
    return IStorageFolder_AddRef( &impl->IStorageFolder_iface );
}
static ULONG WINAPI storage_item2_folder_Release( IStorageItem2 *iface )
{
    struct storage_folder *impl = impl_from_IStorageItem2_Folder( iface );
    return IStorageFolder_Release( &impl->IStorageFolder_iface );
}
static HRESULT WINAPI storage_item2_folder_GetIids( IStorageItem2 *iface, ULONG *c, IID **i ) { return E_NOTIMPL; }
static HRESULT WINAPI storage_item2_folder_GetRuntimeClassName( IStorageItem2 *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Storage.StorageFolder", 29, n );
}
static HRESULT WINAPI storage_item2_folder_GetTrustLevel( IStorageItem2 *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT storage_folder_get_parent_async( struct storage_folder *impl, REFIID iid, const WCHAR *rcn, void **result )
{
    WCHAR parent[STORAGE_MAX_PATH], *slash;
    IStorageFolder *folder = NULL;
    HRESULT hr;

    if (!result) return E_POINTER;

    lstrcpynW( parent, impl->path, ARRAY_SIZE(parent) );
    if (!(slash = wcsrchr( parent, '\\' )) && !(slash = wcsrchr( parent, '/' ))) return E_FAIL;
    *slash = 0;
    if (!*parent) lstrcpynW( parent, L"\\", ARRAY_SIZE(parent) );

    if (FAILED(hr = storage_folder_create( parent, &folder )))
        return hr;

    hr = async_operation_inspectable_create( iid, rcn, (IInspectable *)folder, result );
    IStorageFolder_Release( folder );
    return hr;
}

static HRESULT WINAPI storage_item2_folder_GetParentAsync( IStorageItem2 *iface, IAsyncOperation_IStorageItem **result )
{
    struct storage_folder *impl = impl_from_IStorageItem2_Folder( iface );
    return storage_folder_get_parent_async( impl, &IID_IAsyncOperation_IStorageItem,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.IStorageItem>",
                                            (void **)result );
}
static HRESULT WINAPI storage_item2_folder_IsEqual( IStorageItem2 *iface, IStorageItem *item, boolean *result )
{
    struct storage_folder *impl = impl_from_IStorageItem2_Folder( iface );
    HSTRING str = NULL;
    if (!result) return E_POINTER;
    *result = FALSE;
    if (!item) return S_OK;
    if (SUCCEEDED( IStorageItem_get_Path( item, &str ) ) && str)
    {
        const WCHAR *p = WindowsGetStringRawBuffer( str, NULL );
        if (p && !wcsicmp( p, impl->path )) *result = TRUE;
        WindowsDeleteString( str );
    }
    return S_OK;
}
static HRESULT WINAPI storage_item2_folder_GetAttributesAsync( IStorageItem2 *iface, IAsyncOperation_FileAttributes **result )
{
    struct storage_folder *impl = impl_from_IStorageItem2_Folder( iface );
    FileAttributes attr = file_attributes_from_win32( GetFileAttributesW( impl->path ) );
    return async_operation_fileattributes_create( attr, result );
}
static const struct IStorageItem2Vtbl storage_item2_folder_vtbl =
{
    storage_item2_folder_QueryInterface,
    storage_item2_folder_AddRef,
    storage_item2_folder_Release,
    storage_item2_folder_GetIids,
    storage_item2_folder_GetRuntimeClassName,
    storage_item2_folder_GetTrustLevel,
    storage_item2_folder_GetParentAsync,
    storage_item2_folder_IsEqual,
    storage_item2_folder_GetAttributesAsync,
};

static HRESULT WINAPI storage_folder_QueryInterface( IStorageFolder *iface, REFIID iid, void **out )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IStorageFolder ))
    {
        *out = &impl->IStorageFolder_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IStorageItem ))
    {
        *out = &impl->IStorageItem_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IStorageItem2 ))
    {
        *out = &impl->IStorageItem2_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IStorageFolderQueryOperations_local ))
    {
        *out = &impl->IStorageFolderQueryOperations_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    WARN( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI storage_folder_AddRef( IStorageFolder *iface )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI storage_folder_Release( IStorageFolder *iface )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI storage_folder_GetIids( IStorageFolder *iface, ULONG *iid_count, IID **iids )
{
    IID instance_iids[] =
    {
        IID_IStorageFolder,
        IID_IStorageItem,
    };
    IID *array;

    if (!iid_count || !iids) return E_INVALIDARG;
    if (!(array = CoTaskMemAlloc( sizeof(instance_iids) ))) return E_OUTOFMEMORY;
    memcpy( array, instance_iids, sizeof(instance_iids) );
    *iid_count = ARRAY_SIZE(instance_iids);
    *iids = array;
    return S_OK;
}

static HRESULT WINAPI storage_folder_GetRuntimeClassName( IStorageFolder *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.StorageFolder", 29, class_name );
}

static HRESULT WINAPI storage_folder_GetTrustLevel( IStorageFolder *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static void folder_join_path( const WCHAR *dir, const WCHAR *name, WCHAR *out, SIZE_T cch )
{
    swprintf( out, cch, L"%ls%ls%ls", dir,
              (dir[0] && dir[wcslen( dir ) - 1] != '\\') ? L"\\" : L"", name );
}

/* Windows GenerateUniqueName: "name.ext" becomes "name (1).ext", "name (2).ext", ...
 * until a free slot is found. Writes the resulting full path into out. */
static void folder_build_unique_path( const WCHAR *dir, const WCHAR *name, WCHAR *out, SIZE_T cch )
{
    WCHAR stem[STORAGE_MAX_PATH], ext[STORAGE_MAX_PATH], candidate[STORAGE_MAX_PATH];
    const WCHAR *dot, *slash;
    unsigned int i = 1;

    slash = wcsrchr( name, '\\' );
    slash = slash ? slash + 1 : name;
    dot = wcsrchr( slash, '.' );
    if (dot && dot > slash)
    {
        SIZE_T stem_len = min( (SIZE_T)(dot - name), ARRAY_SIZE(stem) - 1 );
        lstrcpynW( stem, name, stem_len + 1 );
        lstrcpynW( ext, dot, ARRAY_SIZE(ext) );
    }
    else
    {
        lstrcpynW( stem, name, ARRAY_SIZE(stem) );
        ext[0] = 0;
    }

    for (;;)
    {
        if (i == 1)
        {
            WCHAR joined[STORAGE_MAX_PATH];
            swprintf( joined, ARRAY_SIZE(joined), L"%ls%ls", stem, ext );
            folder_join_path( dir, joined, candidate, ARRAY_SIZE(candidate) );
        }
        else
        {
            WCHAR numbered[STORAGE_MAX_PATH];
            swprintf( numbered, ARRAY_SIZE(numbered), L"%s (%u)%s", stem, i, ext );
            folder_join_path( dir, numbered, candidate, ARRAY_SIZE(candidate) );
        }

        if (GetFileAttributesW( candidate ) == INVALID_FILE_ATTRIBUTES)
        {
            lstrcpynW( out, candidate, cch );
            return;
        }
        if (++i > 9999)
        {
            folder_join_path( dir, name, out, cch );
            return;
        }
    }
}

static HRESULT WINAPI storage_folder_CreateFileAsyncOverloadDefaultOptions( IStorageFolder *iface, HSTRING name,
                                                                           IAsyncOperation_StorageFile **operation )
{
    return IStorageFolder_CreateFileAsync( iface, name, CreationCollisionOption_FailIfExists, operation );
}

static HRESULT WINAPI storage_folder_CreateFileAsync( IStorageFolder *iface, HSTRING name,
                                                     CreationCollisionOption options,
                                                     IAsyncOperation_StorageFile **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    const WCHAR *file_name;
    WCHAR file_path[STORAGE_MAX_PATH];
    HANDLE hFile;
    DWORD disposition;
    IStorageFile *file;
    HRESULT hr;

    if (!name || !operation) return E_POINTER;

    file_name = WindowsGetStringRawBuffer( name, NULL );

    if (options == CreationCollisionOption_GenerateUniqueName)
        folder_build_unique_path( impl->path, file_name, file_path, ARRAY_SIZE(file_path) );
    else
        folder_join_path( impl->path, file_name, file_path, ARRAY_SIZE(file_path) );

    disposition = (options == CreationCollisionOption_ReplaceExisting) ? CREATE_ALWAYS :
                  (options == CreationCollisionOption_OpenIfExists) ? OPEN_ALWAYS : CREATE_NEW;

    hFile = CreateFileW( file_path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                         NULL, disposition, FILE_ATTRIBUTE_NORMAL, NULL );
    if (hFile == INVALID_HANDLE_VALUE)
        return HRESULT_FROM_WIN32( GetLastError() );
    CloseHandle( hFile );

    if (FAILED(hr = storage_file_create( file_path, &file )))
        return hr;

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_StorageFile,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFile>",
                                            (IInspectable *)file, (void **)operation );
    IStorageFile_Release( file );
    return hr;
}

static HRESULT WINAPI storage_folder_CreateFolderAsyncOverloadDefaultOptions( IStorageFolder *iface, HSTRING name,
                                                                             IAsyncOperation_StorageFolder **operation )
{
    return IStorageFolder_CreateFolderAsync( iface, name, CreationCollisionOption_FailIfExists, operation );
}

static HRESULT WINAPI storage_folder_CreateFolderAsync( IStorageFolder *iface, HSTRING name,
                                                       CreationCollisionOption options,
                                                       IAsyncOperation_StorageFolder **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    const WCHAR *folder_name;
    WCHAR folder_path[STORAGE_MAX_PATH];
    IStorageFolder *folder;
    DWORD attr;
    HRESULT hr;

    if (!name || !operation) return E_POINTER;

    folder_name = WindowsGetStringRawBuffer( name, NULL );

    if (options == CreationCollisionOption_GenerateUniqueName)
        folder_build_unique_path( impl->path, folder_name, folder_path, ARRAY_SIZE(folder_path) );
    else
        folder_join_path( impl->path, folder_name, folder_path, ARRAY_SIZE(folder_path) );

    attr = GetFileAttributesW( folder_path );

    if (options == CreationCollisionOption_ReplaceExisting &&
        attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY))
        RemoveDirectoryW( folder_path );

    if (!CreateDirectoryW( folder_path, NULL ))
    {
        DWORD err = GetLastError();
        if (err != ERROR_ALREADY_EXISTS || options != CreationCollisionOption_OpenIfExists)
            return HRESULT_FROM_WIN32( err );
    }

    if (FAILED(hr = storage_folder_create( folder_path, &folder )))
        return hr;

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_StorageFolder,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFolder>",
                                            (IInspectable *)folder, (void **)operation );
    IStorageFolder_Release( folder );
    return hr;
}

static HRESULT WINAPI storage_folder_GetFileAsync( IStorageFolder *iface, HSTRING name,
                                                  IAsyncOperation_StorageFile **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    const WCHAR *file_name;
    WCHAR file_path[STORAGE_MAX_PATH];
    DWORD attr;
    IStorageFile *file;
    HRESULT hr;

    if (!name || !operation) return E_POINTER;

    file_name = WindowsGetStringRawBuffer( name, NULL );
    folder_join_path( impl->path, file_name, file_path, ARRAY_SIZE(file_path) );

    attr = GetFileAttributesW( file_path );
    if (attr == INVALID_FILE_ATTRIBUTES)
        return HRESULT_FROM_WIN32( ERROR_FILE_NOT_FOUND );
    if (attr & FILE_ATTRIBUTE_DIRECTORY)
        return HRESULT_FROM_WIN32( ERROR_FILE_NOT_FOUND );

    if (FAILED(hr = storage_file_create( file_path, &file )))
        return hr;

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_StorageFile,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFile>",
                                            (IInspectable *)file, (void **)operation );
    IStorageFile_Release( file );
    return hr;
}

static HRESULT WINAPI storage_folder_GetFolderAsync( IStorageFolder *iface, HSTRING name,
                                                    IAsyncOperation_StorageFolder **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    const WCHAR *folder_name;
    WCHAR folder_path[STORAGE_MAX_PATH];
    DWORD attr;
    IStorageFolder *folder;
    HRESULT hr;

    if (!name || !operation) return E_POINTER;

    folder_name = WindowsGetStringRawBuffer( name, NULL );
    folder_join_path( impl->path, folder_name, folder_path, ARRAY_SIZE(folder_path) );

    attr = GetFileAttributesW( folder_path );
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY))
        return HRESULT_FROM_WIN32( ERROR_PATH_NOT_FOUND );

    if (FAILED(hr = storage_folder_create( folder_path, &folder )))
        return hr;

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_StorageFolder,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFolder>",
                                            (IInspectable *)folder, (void **)operation );
    IStorageFolder_Release( folder );
    return hr;
}

static HRESULT WINAPI storage_folder_GetItemAsync( IStorageFolder *iface, HSTRING name,
                                                  IAsyncOperation_IStorageItem **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    const WCHAR *item_name;
    WCHAR item_path[STORAGE_MAX_PATH];
    DWORD attr;
    HRESULT hr;

    if (!name || !operation) return E_POINTER;

    item_name = WindowsGetStringRawBuffer( name, NULL );
    folder_join_path( impl->path, item_name, item_path, ARRAY_SIZE(item_path) );

    attr = GetFileAttributesW( item_path );
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY))
    {
        IStorageFolder *folder;
        if (FAILED(hr = storage_folder_create( item_path, &folder ))) return hr;
        hr = async_operation_inspectable_create( &IID_IAsyncOperation_IStorageItem,
                                                L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.IStorageItem>",
                                                (IInspectable *)folder, (void **)operation );
        IStorageFolder_Release( folder );
        return hr;
    }
    else
    {
        IStorageFile *file;
        if (FAILED(hr = storage_file_create( item_path, &file ))) return hr;
        hr = async_operation_inspectable_create( &IID_IAsyncOperation_IStorageItem,
                                                L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.IStorageItem>",
                                                (IInspectable *)file, (void **)operation );
        IStorageFile_Release( file );
        return hr;
    }
}

static HRESULT WINAPI storage_folder_GetFilesAsyncOverloadDefaultOptionsStartAndCount( IStorageFolder *iface,
                                                                                      IAsyncOperation_IVectorView_StorageFile **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    WCHAR pattern[STORAGE_MAX_PATH];
    IStorageFile **files = NULL;
    IVectorView_StorageFile *view = NULL;
    HANDLE find;
    WIN32_FIND_DATAW data;
    UINT32 count = 0, cap = 0;
    HRESULT hr;

    folder_join_path( impl->path, L"*", pattern, ARRAY_SIZE(pattern) );
    if ((find = FindFirstFileW( pattern, &data )) == INVALID_HANDLE_VALUE)
    {
        if (GetLastError() != ERROR_NO_MORE_FILES)
            return HRESULT_FROM_WIN32( GetLastError() );
    }
    else
    {
        do
        {
            WCHAR path[STORAGE_MAX_PATH];
            IStorageFile *file = NULL;

            if (!wcscmp( data.cFileName, L"." ) || !wcscmp( data.cFileName, L".." )) continue;
            if (count == cap)
            {
                IStorageFile **grown;
                cap = cap ? cap * 2 : 16;
                if (!(grown = realloc( files, cap * sizeof(*files) )))
                {
                    UINT32 i;
                    FindClose( find );
                    for (i = 0; i < count; ++i) IStorageFile_Release( files[i] );
                    free( files );
                    return E_OUTOFMEMORY;
                }
                files = grown;
            }
            folder_join_path( impl->path, data.cFileName, path, ARRAY_SIZE(path) );
            if (SUCCEEDED(storage_file_create( path, &file )))
            {
                files[count++] = file;
            }
        }
        while (FindNextFileW( find, &data ));
        FindClose( find );
    }

    {   /* keep directories in the view too; GetFiles filters by type on Windows */
        IStorageFile **items = files;
        UINT32 i;
        if (!items)
        {
            if (!(items = calloc( 1, sizeof(*items) ))) return E_OUTOFMEMORY;
        }
        (void)i;
        hr = file_vector_view_create( items, count, &view );
        if (FAILED(hr)) return hr;
    }

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_IVectorView_StorageFile,
            L"Windows.Foundation.IAsyncOperation`1<Windows.Foundation.Collections.IVectorView`1<Windows.Storage.StorageFile>>",
            (IInspectable *)view, (void **)operation );
    IVectorView_StorageFile_Release( view );
    return hr;
}

/* IVectorView<StorageFolder> over an owned array of folders. */
struct folder_vector_view
{
    IVectorView_StorageFolder IVectorView_StorageFolder_iface;
    LONG ref;
    IStorageFolder **items;
    UINT32 count;
};

DEFINE_IINSPECTABLE_( folder_view, IVectorView_StorageFolder, struct folder_vector_view, impl_from,
                      IVectorView_StorageFolder_iface, &impl->IVectorView_StorageFolder_iface )

static HRESULT WINAPI folder_view_GetAt( IVectorView_StorageFolder *iface, UINT32 index, IStorageFolder **item )
{
    struct folder_vector_view *impl = impl_from( iface );

    if (index >= impl->count) return E_BOUNDS;
    if (!item) return E_POINTER;
    *item = impl->items[index];
    IStorageFolder_AddRef( *item );
    return S_OK;
}

static HRESULT WINAPI folder_view_get_Size( IVectorView_StorageFolder *iface, UINT32 *size )
{
    struct folder_vector_view *impl = impl_from( iface );
    if (!size) return E_POINTER;
    *size = impl->count;
    return S_OK;
}

static HRESULT WINAPI folder_view_IndexOf( IVectorView_StorageFolder *iface, IStorageFolder *item,
                                           UINT32 *index, boolean *found )
{
    struct folder_vector_view *impl = impl_from( iface );
    UINT32 i;

    if (!index || !found) return E_POINTER;
    for (i = 0; i < impl->count; ++i)
    {
        if (impl->items[i] == item)
        {
            *index = i;
            *found = TRUE;
            return S_OK;
        }
    }
    *index = 0;
    *found = FALSE;
    return S_OK;
}

static HRESULT WINAPI folder_view_GetMany( IVectorView_StorageFolder *iface, UINT32 start, UINT32 size,
                                           IStorageFolder **items, UINT32 *count )
{
    struct folder_vector_view *impl = impl_from( iface );
    UINT32 n = 0;

    if (!count) return E_POINTER;
    while (n < size && start + n < impl->count)
    {
        if (!items) return E_POINTER;
        items[n] = impl->items[start + n];
        IStorageFolder_AddRef( items[n] );
        ++n;
    }
    *count = n;
    return S_OK;
}

static const struct IVectorView_StorageFolderVtbl folder_view_vtbl =
{
    folder_view_QueryInterface,
    folder_view_AddRef,
    folder_view_Release,
    folder_view_GetIids,
    folder_view_GetRuntimeClassName,
    folder_view_GetTrustLevel,
    folder_view_GetAt,
    folder_view_get_Size,
    folder_view_IndexOf,
    folder_view_GetMany,
};

static HRESULT folder_vector_view_create( IStorageFolder **items, UINT32 count, IVectorView_StorageFolder **out )
{
    struct folder_vector_view *impl = calloc( 1, sizeof(*impl) );

    if (!impl)
    {
        UINT32 i;
        for (i = 0; i < count; ++i) IStorageFolder_Release( items[i] );
        free( items );
        return E_OUTOFMEMORY;
    }
    impl->IVectorView_StorageFolder_iface.lpVtbl = &folder_view_vtbl;
    impl->ref = 1;
    impl->items = items;
    impl->count = count;
    *out = &impl->IVectorView_StorageFolder_iface;
    return S_OK;
}

static HRESULT WINAPI storage_folder_GetFoldersAsyncOverloadDefaultOptionsStartAndCount( IStorageFolder *iface,
                                                                                        IAsyncOperation_IVectorView_StorageFolder **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    WCHAR pattern[STORAGE_MAX_PATH];
    IStorageFolder **folders = NULL;
    IVectorView_StorageFolder *view = NULL;
    HANDLE find;
    WIN32_FIND_DATAW data;
    UINT32 count = 0, cap = 0;
    HRESULT hr;

    folder_join_path( impl->path, L"*", pattern, ARRAY_SIZE(pattern) );
    if ((find = FindFirstFileW( pattern, &data )) != INVALID_HANDLE_VALUE)
    {
        do
        {
            WCHAR path[STORAGE_MAX_PATH];
            IStorageFolder *folder = NULL;

            if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            if (!wcscmp( data.cFileName, L"." ) || !wcscmp( data.cFileName, L".." )) continue;
            if (count == cap)
            {
                IStorageFolder **grown;
                cap = cap ? cap * 2 : 16;
                if (!(grown = realloc( folders, cap * sizeof(*folders) )))
                {
                    UINT32 i;
                    FindClose( find );
                    for (i = 0; i < count; ++i) IStorageFolder_Release( folders[i] );
                    free( folders );
                    return E_OUTOFMEMORY;
                }
                folders = grown;
            }
            folder_join_path( impl->path, data.cFileName, path, ARRAY_SIZE(path) );
            if (SUCCEEDED(storage_folder_create( path, &folder )))
                folders[count++] = folder;
        }
        while (FindNextFileW( find, &data ));
        FindClose( find );
    }

    {
        IStorageFolder **tmp = realloc( folders, (count ? count : 1) * sizeof(*folders) );
        if (!tmp)
        {
            UINT32 i;
            for (i = 0; i < count; ++i) IStorageFolder_Release( folders[i] );
            free( folders );
            return E_OUTOFMEMORY;
        }
        folders = tmp;
    }

    hr = folder_vector_view_create( folders, count, &view );
    if (FAILED(hr)) return hr;

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_IVectorView_StorageFolder,
            L"Windows.Foundation.IAsyncOperation`1<Windows.Foundation.Collections.IVectorView`1<Windows.Storage.StorageFolder>>",
            (IInspectable *)view, (void **)operation );
    IVectorView_StorageFolder_Release( view );
    return hr;
}

static HRESULT WINAPI storage_folder_GetItemsAsyncOverloadDefaultStartAndCount( IStorageFolder *iface,
                                                                               IAsyncOperation_IVectorView_IStorageItem **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static const struct IStorageFolderVtbl storage_folder_vtbl =
{
    storage_folder_QueryInterface,
    storage_folder_AddRef,
    storage_folder_Release,
    storage_folder_GetIids,
    storage_folder_GetRuntimeClassName,
    storage_folder_GetTrustLevel,
    storage_folder_CreateFileAsyncOverloadDefaultOptions,
    storage_folder_CreateFileAsync,
    storage_folder_CreateFolderAsyncOverloadDefaultOptions,
    storage_folder_CreateFolderAsync,
    storage_folder_GetFileAsync,
    storage_folder_GetFolderAsync,
    storage_folder_GetItemAsync,
    storage_folder_GetFilesAsyncOverloadDefaultOptionsStartAndCount,
    storage_folder_GetFoldersAsyncOverloadDefaultOptionsStartAndCount,
    storage_folder_GetItemsAsyncOverloadDefaultStartAndCount,
};

/* IStorageItem for StorageFolder */
DEFINE_IINSPECTABLE_( storage_item_folder, IStorageItem, struct storage_folder, impl_from_IStorageItem_Folder, IStorageItem_iface, &impl->IStorageFolder_iface )

static HRESULT WINAPI storage_item_folder_RenameAsyncOverloadDefaultOptions( IStorageItem *iface, HSTRING name,
                                                                             IAsyncAction **operation )
{
    return IStorageItem_RenameAsync( iface, name, NameCollisionOption_FailIfExists, operation );
}

static HRESULT WINAPI storage_item_folder_RenameAsync( IStorageItem *iface, HSTRING name,
                                                      NameCollisionOption option, IAsyncAction **operation )
{
    struct storage_folder *impl = impl_from_IStorageItem_Folder( iface );
    const WCHAR *new_name = WindowsGetStringRawBuffer( name, NULL );
    WCHAR new_path[STORAGE_MAX_PATH];
    WCHAR *last_slash;

    lstrcpynW( new_path, impl->path, ARRAY_SIZE(new_path) );
    if ((last_slash = wcsrchr( new_path, '\\' )))
        lstrcpynW( last_slash + 1, new_name, ARRAY_SIZE(new_path) - (last_slash + 1 - new_path) );
    else
        lstrcpynW( new_path, new_name, ARRAY_SIZE(new_path) );

    if (!MoveFileExW( impl->path, new_path, (option == NameCollisionOption_ReplaceExisting) ? MOVEFILE_REPLACE_EXISTING : 0 ))
        return HRESULT_FROM_WIN32( GetLastError() );

    lstrcpynW( impl->path, new_path, ARRAY_SIZE(impl->path) );
    lstrcpynW( impl->name, new_name, ARRAY_SIZE(impl->name) );
    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

static HRESULT WINAPI storage_item_folder_DeleteAsyncOverloadDefaultOptions( IStorageItem *iface, IAsyncAction **operation )
{
    return IStorageItem_DeleteAsync( iface, StorageDeleteOption_Default, operation );
}

static HRESULT WINAPI storage_item_folder_DeleteAsync( IStorageItem *iface, StorageDeleteOption option,
                                                      IAsyncAction **operation )
{
    struct storage_folder *impl = impl_from_IStorageItem_Folder( iface );

    if (!RemoveDirectoryW( impl->path ))
        return HRESULT_FROM_WIN32( GetLastError() );

    return async_action_create( L"Windows.Foundation.IAsyncAction", S_OK, operation );
}

static HRESULT WINAPI storage_item_folder_GetBasicPropertiesAsync( IStorageItem *iface,
                                                                  IAsyncOperation_BasicProperties **operation )
{
    FIXME( "iface %p, operation %p stub!\n", iface, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_folder_get_Name( IStorageItem *iface, HSTRING *value )
{
    struct storage_folder *impl = impl_from_IStorageItem_Folder( iface );
    if (!value) return E_POINTER;
    return WindowsCreateString( impl->name, wcslen( impl->name ), value );
}

static HRESULT WINAPI storage_item_folder_get_Path( IStorageItem *iface, HSTRING *value )
{
    struct storage_folder *impl = impl_from_IStorageItem_Folder( iface );
    if (!value) return E_POINTER;
    return WindowsCreateString( impl->path, wcslen( impl->path ), value );
}

static HRESULT WINAPI storage_item_folder_get_Attributes( IStorageItem *iface, FileAttributes *value )
{
    struct storage_folder *impl = impl_from_IStorageItem_Folder( iface );

    if (!value) return E_POINTER;
    *value = file_attributes_from_win32( GetFileAttributesW( impl->path ) );
    if (*value == FileAttributes_Normal) *value = FileAttributes_Directory;
    return S_OK;
}

static HRESULT WINAPI storage_item_folder_get_DateCreated( IStorageItem *iface, DateTime *value )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_folder_IsOfType( IStorageItem *iface, StorageItemTypes type, boolean *value )
{
    if (!value) return E_POINTER;
    *value = (type == StorageItemTypes_Folder);
    return S_OK;
}

static const struct IStorageItemVtbl storage_item_folder_vtbl =
{
    storage_item_folder_QueryInterface,
    storage_item_folder_AddRef,
    storage_item_folder_Release,
    storage_item_folder_GetIids,
    storage_item_folder_GetRuntimeClassName,
    storage_item_folder_GetTrustLevel,
    storage_item_folder_RenameAsyncOverloadDefaultOptions,
    storage_item_folder_RenameAsync,
    storage_item_folder_DeleteAsyncOverloadDefaultOptions,
    storage_item_folder_DeleteAsync,
    storage_item_folder_GetBasicPropertiesAsync,
    storage_item_folder_get_Name,
    storage_item_folder_get_Path,
    storage_item_folder_get_Attributes,
    storage_item_folder_get_DateCreated,
    storage_item_folder_IsOfType,
};

/* StorageFileQueryResult & IStorageFolderQueryOperations */
static const GUID IID_IStorageFileQueryResult_local =
    { 0x52fda447, 0x2baa, 0x412c, { 0xb2, 0x9f, 0xd4, 0xb1, 0x77, 0x8e, 0xfa, 0x1e } };
static const GUID IID_IStorageQueryResultBase_local =
    { 0xc297d70d, 0x7353, 0x47ab, { 0xba, 0x58, 0x8c, 0x61, 0x42, 0x5d, 0xc5, 0x4b } };

struct storage_file_query_result
{
    const void * const *vtbl_res;
    const void * const *vtbl_base;
    LONG ref;
    struct storage_folder *folder;
};

static const void * const sfqr_res_vtbl[];
static const void * const sfqr_base_vtbl[];

static struct storage_file_query_result *sfqr_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == sfqr_res_vtbl) return CONTAINING_RECORD( iface, struct storage_file_query_result, vtbl_res );
    return CONTAINING_RECORD( iface, struct storage_file_query_result, vtbl_base );
}

static HRESULT WINAPI sfqr_QI( void *iface, REFIID iid, void **out )
{
    struct storage_file_query_result *impl = sfqr_from_iface( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IStorageFileQueryResult_local ))
        *out = &impl->vtbl_res;
    else if (IsEqualGUID( iid, &IID_IStorageQueryResultBase_local ))
        *out = &impl->vtbl_base;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement( &impl->ref );
    return S_OK;
}
static ULONG WINAPI sfqr_AddRef( void *iface ) { return InterlockedIncrement( &sfqr_from_iface( iface )->ref ); }
static ULONG WINAPI sfqr_Release( void *iface )
{
    struct storage_file_query_result *impl = sfqr_from_iface( iface );
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r)
    {
        IStorageFolder_Release( &impl->folder->IStorageFolder_iface );
        free( impl );
    }
    return r;
}
static HRESULT WINAPI sfqr_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI sfqr_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Storage.Search.StorageFileQueryResult", 45, n ); }
static HRESULT WINAPI sfqr_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI sfqr_GetFilesAsync( void *iface, UINT32 start, UINT32 max_items, IAsyncOperation_IVectorView_StorageFile **op )
{
    struct storage_file_query_result *impl = sfqr_from_iface( iface );
    return storage_folder_GetFilesAsyncOverloadDefaultOptionsStartAndCount( &impl->folder->IStorageFolder_iface, op );
}
static HRESULT WINAPI sfqr_GetFilesAsyncDefault( void *iface, IAsyncOperation_IVectorView_StorageFile **op )
{
    struct storage_file_query_result *impl = sfqr_from_iface( iface );
    return storage_folder_GetFilesAsyncOverloadDefaultOptionsStartAndCount( &impl->folder->IStorageFolder_iface, op );
}
static HRESULT WINAPI sfqr_GetMatchingPropertiesWithRanges( void *iface, void *file, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI sfqr_GetItemCountAsync( void *iface, IAsyncOperation_UINT32 **op )
{
    return async_operation_uint32_create( L"Windows.Foundation.IAsyncOperation`1<UInt32>", 0, op );
}
static HRESULT WINAPI sfqr_get_Folder( void *iface, IStorageFolder **out )
{
    struct storage_file_query_result *impl = sfqr_from_iface( iface );
    if (!out) return E_POINTER;
    *out = &impl->folder->IStorageFolder_iface;
    IStorageFolder_AddRef( *out );
    return S_OK;
}
static HRESULT WINAPI sfqr_add_ev( void *iface, void *h, EventRegistrationToken *t ) { if (t) t->value = 1; return S_OK; }
static HRESULT WINAPI sfqr_rem_ev( void *iface, EventRegistrationToken t ) { return S_OK; }
static HRESULT WINAPI sfqr_FindStartIndexAsync( void *iface, IInspectable *v, IAsyncOperation_UINT32 **op )
{
    return async_operation_uint32_create( L"Windows.Foundation.IAsyncOperation`1<UInt32>", 0, op );
}
static HRESULT WINAPI sfqr_GetCurrentQueryOptions( void *iface, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI sfqr_ApplyNewQueryOptions( void *iface, void *opts ) { return S_OK; }

static const void * const sfqr_res_vtbl[] =
{
    sfqr_QI, sfqr_AddRef, sfqr_Release, sfqr_GetIids, sfqr_GetRCN, sfqr_GetTL,
    sfqr_GetFilesAsync, sfqr_GetFilesAsyncDefault, sfqr_GetMatchingPropertiesWithRanges,
};
static const void * const sfqr_base_vtbl[] =
{
    sfqr_QI, sfqr_AddRef, sfqr_Release, sfqr_GetIids, sfqr_GetRCN, sfqr_GetTL,
    sfqr_GetItemCountAsync, sfqr_get_Folder, sfqr_add_ev, sfqr_rem_ev, sfqr_add_ev, sfqr_rem_ev,
    sfqr_FindStartIndexAsync, sfqr_GetCurrentQueryOptions, sfqr_ApplyNewQueryOptions,
};

static inline struct storage_folder *impl_from_IStorageFolderQueryOperations( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct storage_folder, IStorageFolderQueryOperations_iface );
}
static HRESULT WINAPI sfqo_QI( IInspectable *iface, REFIID iid, void **out )
{
    return storage_folder_QueryInterface( &impl_from_IStorageFolderQueryOperations( iface )->IStorageFolder_iface, iid, out );
}
static ULONG WINAPI sfqo_AddRef( IInspectable *iface )
{
    return storage_folder_AddRef( &impl_from_IStorageFolderQueryOperations( iface )->IStorageFolder_iface );
}
static ULONG WINAPI sfqo_Release( IInspectable *iface )
{
    return storage_folder_Release( &impl_from_IStorageFolderQueryOperations( iface )->IStorageFolder_iface );
}
static HRESULT WINAPI sfqo_GetIids( IInspectable *iface, ULONG *c, IID **i )
{
    return storage_folder_GetIids( &impl_from_IStorageFolderQueryOperations( iface )->IStorageFolder_iface, c, i );
}
static HRESULT WINAPI sfqo_GetRCN( IInspectable *iface, HSTRING *n )
{
    return storage_folder_GetRuntimeClassName( &impl_from_IStorageFolderQueryOperations( iface )->IStorageFolder_iface, n );
}
static HRESULT WINAPI sfqo_GetTL( IInspectable *iface, TrustLevel *l )
{
    return storage_folder_GetTrustLevel( &impl_from_IStorageFolderQueryOperations( iface )->IStorageFolder_iface, l );
}
static const GUID IID_IAsyncOperation_IndexedState =
    { 0x88694b1f, 0xf380, 0x574d, { 0x8a, 0x05, 0x4f, 0x67, 0xbd, 0x52, 0xcd, 0x11 } };

static HRESULT WINAPI sfqo_GetIndexedStateAsync( IInspectable *iface, IAsyncOperation_UINT32 **op )
{
    return async_operation_uint32_iid_create( &IID_IAsyncOperation_IndexedState,
            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.Search.IndexedState>", 3, (void **)op );
}
static HRESULT WINAPI sfqo_CreateFileQueryWithOptions( IInspectable *iface, void *opts, void **out )
{
    struct storage_folder *folder = impl_from_IStorageFolderQueryOperations( iface );
    struct storage_file_query_result *res;
    if (!out) return E_POINTER;
    if (!(res = calloc( 1, sizeof(*res) ))) return E_OUTOFMEMORY;
    res->vtbl_res = sfqr_res_vtbl;
    res->vtbl_base = sfqr_base_vtbl;
    res->ref = 1;
    res->folder = folder;
    IStorageFolder_AddRef( &folder->IStorageFolder_iface );
    *out = &res->vtbl_res;
    return S_OK;
}
static HRESULT WINAPI sfqo_CreateFileQueryDefault( IInspectable *iface, void **out )
{
    return sfqo_CreateFileQueryWithOptions( iface, NULL, out );
}
static HRESULT WINAPI sfqo_CreateFileQuery( IInspectable *iface, UINT32 q, void **out )
{
    return sfqo_CreateFileQueryWithOptions( iface, NULL, out );
}
static HRESULT WINAPI sfqo_CreateFolderQueryDefault( IInspectable *iface, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI sfqo_CreateFolderQuery( IInspectable *iface, UINT32 q, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI sfqo_CreateFolderQueryWithOptions( IInspectable *iface, void *opts, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI sfqo_CreateItemQueryDefault( IInspectable *iface, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI sfqo_CreateItemQueryWithOptions( IInspectable *iface, void *opts, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI sfqo_GetFilesAsync( IInspectable *iface, UINT32 q, UINT32 start, UINT32 max_items, IAsyncOperation_IVectorView_StorageFile **op )
{
    return storage_folder_GetFilesAsyncOverloadDefaultOptionsStartAndCount( &impl_from_IStorageFolderQueryOperations( iface )->IStorageFolder_iface, op );
}
static HRESULT WINAPI sfqo_GetFilesAsyncDefault( IInspectable *iface, UINT32 q, IAsyncOperation_IVectorView_StorageFile **op )
{
    return storage_folder_GetFilesAsyncOverloadDefaultOptionsStartAndCount( &impl_from_IStorageFolderQueryOperations( iface )->IStorageFolder_iface, op );
}
static HRESULT WINAPI sfqo_GetFoldersAsync( IInspectable *iface, UINT32 q, UINT32 start, UINT32 max_items, IAsyncOperation_IVectorView_StorageFolder **op )
{
    return storage_folder_GetFoldersAsyncOverloadDefaultOptionsStartAndCount( &impl_from_IStorageFolderQueryOperations( iface )->IStorageFolder_iface, op );
}
static HRESULT WINAPI sfqo_GetFoldersAsyncDefault( IInspectable *iface, UINT32 q, IAsyncOperation_IVectorView_StorageFolder **op )
{
    return storage_folder_GetFoldersAsyncOverloadDefaultOptionsStartAndCount( &impl_from_IStorageFolderQueryOperations( iface )->IStorageFolder_iface, op );
}
static HRESULT WINAPI sfqo_GetItemsAsync( IInspectable *iface, UINT32 start, UINT32 max_items, void **op )
{
    return storage_folder_GetItemsAsyncOverloadDefaultStartAndCount( &impl_from_IStorageFolderQueryOperations( iface )->IStorageFolder_iface, (void *)op );
}
static HRESULT WINAPI sfqo_AreQueryOptionsSupported( IInspectable *iface, void *opts, boolean *v ) { if (v) *v = TRUE; return S_OK; }
static HRESULT WINAPI sfqo_IsCommonFolderQuerySupported( IInspectable *iface, UINT32 q, boolean *v ) { if (v) *v = TRUE; return S_OK; }
static HRESULT WINAPI sfqo_IsCommonFileQuerySupported( IInspectable *iface, UINT32 q, boolean *v ) { if (v) *v = TRUE; return S_OK; }

static const void * const sfqo_vtbl[] =
{
    sfqo_QI, sfqo_AddRef, sfqo_Release, sfqo_GetIids, sfqo_GetRCN, sfqo_GetTL,
    sfqo_GetIndexedStateAsync,
    sfqo_CreateFileQueryDefault, sfqo_CreateFileQuery, sfqo_CreateFileQueryWithOptions,
    sfqo_CreateFolderQueryDefault, sfqo_CreateFolderQuery, sfqo_CreateFolderQueryWithOptions,
    sfqo_CreateItemQueryDefault, sfqo_CreateItemQueryWithOptions,
    sfqo_GetFilesAsync, sfqo_GetFilesAsyncDefault,
    sfqo_GetFoldersAsync, sfqo_GetFoldersAsyncDefault,
    sfqo_GetItemsAsync,
    sfqo_AreQueryOptionsSupported, sfqo_IsCommonFolderQuerySupported, sfqo_IsCommonFileQuerySupported,
};

HRESULT storage_folder_create( const WCHAR *path, IStorageFolder **out )
{
    struct storage_folder *impl;
    const WCHAR *last_slash;

    if (!out) return E_POINTER;
    *out = NULL;

    if (!(impl = calloc( 1, sizeof(*impl) )))
        return E_OUTOFMEMORY;

    impl->IStorageFolder_iface.lpVtbl = &storage_folder_vtbl;
    impl->IStorageItem_iface.lpVtbl = &storage_item_folder_vtbl;
    impl->IStorageItem2_iface.lpVtbl = &storage_item2_folder_vtbl;
    impl->IStorageFolderQueryOperations_iface.lpVtbl = (const IInspectableVtbl *)sfqo_vtbl;
    impl->ref = 1;

    lstrcpynW( impl->path, path, ARRAY_SIZE(impl->path) );
    CreateDirectoryW( impl->path, NULL );

    last_slash = wcsrchr( impl->path, '\\' );
    if (!last_slash) last_slash = wcsrchr( impl->path, '/' );
    lstrcpyW( impl->name, last_slash ? last_slash + 1 : impl->path );

    *out = &impl->IStorageFolder_iface;
    TRACE( "created StorageFolder %p for path %s\n", *out, debugstr_w( impl->path ) );
    return S_OK;
}

/* -------------------------------------------------------------------------- */
/* StorageFolder Factory & Statics                                            */
/* -------------------------------------------------------------------------- */

struct storage_folder_statics
{
    IActivationFactory IActivationFactory_iface;
    IStorageFolderStatics IStorageFolderStatics_iface;
    IStorageFolder IStorageFolder_iface;
    LONG ref;
};

static inline struct storage_folder_statics *impl_from_IActivationFactory_StorageFolder( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct storage_folder_statics, IActivationFactory_iface );
}

static HRESULT WINAPI storage_folder_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct storage_folder_statics *impl = impl_from_IActivationFactory_StorageFolder( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &impl->IActivationFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IStorageFolderStatics ))
    {
        *out = &impl->IStorageFolderStatics_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    /* Windows aggregates the class default interface (IStorageFolder) on the factory object. */
    if (IsEqualGUID( iid, &IID_IStorageFolder ))
    {
        *out = &impl->IStorageFolder_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    WARN( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI storage_folder_factory_AddRef( IActivationFactory *iface )
{
    struct storage_folder_statics *impl = impl_from_IActivationFactory_StorageFolder( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI storage_folder_factory_Release( IActivationFactory *iface )
{
    struct storage_folder_statics *impl = impl_from_IActivationFactory_StorageFolder( iface );
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI storage_folder_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    IID factory_iids[] =
    {
        IID_IActivationFactory,
        IID_IStorageFolderStatics,
        IID_IStorageFolder,
    };
    IID *array;

    if (!iid_count || !iids) return E_INVALIDARG;
    if (!(array = CoTaskMemAlloc( sizeof(factory_iids) ))) return E_OUTOFMEMORY;
    memcpy( array, factory_iids, sizeof(factory_iids) );
    *iid_count = ARRAY_SIZE(factory_iids);
    *iids = array;
    return S_OK;
}

static HRESULT WINAPI storage_folder_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.StorageFolder", 29, class_name );
}

static HRESULT WINAPI storage_folder_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI storage_folder_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl storage_folder_factory_vtbl =
{
    storage_folder_factory_QueryInterface,
    storage_folder_factory_AddRef,
    storage_folder_factory_Release,
    storage_folder_factory_GetIids,
    storage_folder_factory_GetRuntimeClassName,
    storage_folder_factory_GetTrustLevel,
    storage_folder_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( storage_folder_statics, IStorageFolderStatics, struct storage_folder_statics, IActivationFactory_iface )

static HRESULT WINAPI storage_folder_statics_GetFolderFromPathAsync( IStorageFolderStatics *iface, HSTRING path,
                                                                    IAsyncOperation_StorageFolder **operation )
{
    const WCHAR *raw_path;
    IStorageFolder *folder;
    HRESULT hr;

    TRACE( "iface %p, path %s, operation %p.\n", iface, debugstr_hstring( path ), operation );

    if (!path || !operation) return E_POINTER;

    raw_path = WindowsGetStringRawBuffer( path, NULL );
    if (FAILED(hr = storage_folder_create( raw_path, &folder )))
        return hr;

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_StorageFolder,
                                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFolder>",
                                            (IInspectable *)folder, (void **)operation );
    IStorageFolder_Release( folder );
    return hr;
}

static const struct IStorageFolderStaticsVtbl storage_folder_statics_vtbl =
{
    storage_folder_statics_QueryInterface,
    storage_folder_statics_AddRef,
    storage_folder_statics_Release,
    storage_folder_statics_GetIids,
    storage_folder_statics_GetRuntimeClassName,
    storage_folder_statics_GetTrustLevel,
    storage_folder_statics_GetFolderFromPathAsync,
};

DEFINE_IINSPECTABLE_( storage_folder_def, IStorageFolder, struct storage_folder_statics,
                      impl_from_IStorageFolder_factory, IStorageFolder_iface, &impl->IActivationFactory_iface )

STORAGE_FACTORY_STUB( storage_folder_def_CreateFileAsyncOverloadDefaultOptions, ( IStorageFolder *iface, HSTRING name,
    __FIAsyncOperation_1_Windows__CStorage__CStorageFile **operation ) )
STORAGE_FACTORY_STUB( storage_folder_def_CreateFileAsync, ( IStorageFolder *iface, HSTRING name,
    CreationCollisionOption options, __FIAsyncOperation_1_Windows__CStorage__CStorageFile **operation ) )
STORAGE_FACTORY_STUB( storage_folder_def_CreateFolderAsyncOverloadDefaultOptions, ( IStorageFolder *iface, HSTRING name,
    __FIAsyncOperation_1_Windows__CStorage__CStorageFolder **operation ) )
STORAGE_FACTORY_STUB( storage_folder_def_CreateFolderAsync, ( IStorageFolder *iface, HSTRING name,
    CreationCollisionOption options, __FIAsyncOperation_1_Windows__CStorage__CStorageFolder **operation ) )
STORAGE_FACTORY_STUB( storage_folder_def_GetFileAsync, ( IStorageFolder *iface, HSTRING name,
    __FIAsyncOperation_1_Windows__CStorage__CStorageFile **operation ) )
STORAGE_FACTORY_STUB( storage_folder_def_GetFolderAsync, ( IStorageFolder *iface, HSTRING name,
    __FIAsyncOperation_1_Windows__CStorage__CStorageFolder **operation ) )
STORAGE_FACTORY_STUB( storage_folder_def_GetItemAsync, ( IStorageFolder *iface, HSTRING name,
    __FIAsyncOperation_1_Windows__CStorage__CIStorageItem **operation ) )
STORAGE_FACTORY_STUB( storage_folder_def_GetFilesAsyncOverloadDefaultOptionsStartAndCount, ( IStorageFolder *iface,
    __FIAsyncOperation_1___FIVectorView_1_Windows__CStorage__CStorageFile **operation ) )
STORAGE_FACTORY_STUB( storage_folder_def_GetFoldersAsyncOverloadDefaultOptionsStartAndCount, ( IStorageFolder *iface,
    __FIAsyncOperation_1___FIVectorView_1_Windows__CStorage__CStorageFolder **operation ) )
STORAGE_FACTORY_STUB( storage_folder_def_GetItemsAsyncOverloadDefaultStartAndCount, ( IStorageFolder *iface,
    __FIAsyncOperation_1___FIVectorView_1_Windows__CStorage__CIStorageItem **operation ) )

static const struct IStorageFolderVtbl storage_folder_def_vtbl =
{
    storage_folder_def_QueryInterface,
    storage_folder_def_AddRef,
    storage_folder_def_Release,
    storage_folder_def_GetIids,
    storage_folder_def_GetRuntimeClassName,
    storage_folder_def_GetTrustLevel,
    storage_folder_def_CreateFileAsyncOverloadDefaultOptions,
    storage_folder_def_CreateFileAsync,
    storage_folder_def_CreateFolderAsyncOverloadDefaultOptions,
    storage_folder_def_CreateFolderAsync,
    storage_folder_def_GetFileAsync,
    storage_folder_def_GetFolderAsync,
    storage_folder_def_GetItemAsync,
    storage_folder_def_GetFilesAsyncOverloadDefaultOptionsStartAndCount,
    storage_folder_def_GetFoldersAsyncOverloadDefaultOptionsStartAndCount,
    storage_folder_def_GetItemsAsyncOverloadDefaultStartAndCount,
};

static struct storage_folder_statics storage_folder_statics_obj =
{
    {&storage_folder_factory_vtbl},
    {&storage_folder_statics_vtbl},
    {&storage_folder_def_vtbl},
    1,
};

IActivationFactory *storage_folder_factory = &storage_folder_statics_obj.IActivationFactory_iface;

/* -------------------------------------------------------------------------- */
/* FileIO & PathIO implementation                                             */
/* -------------------------------------------------------------------------- */

struct file_io_statics
{
    IActivationFactory IActivationFactory_iface;
    IFileIOStatics IFileIOStatics_iface;
    LONG ref;
};

static inline struct file_io_statics *impl_from_IActivationFactory_FileIO( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct file_io_statics, IActivationFactory_iface );
}

static HRESULT WINAPI file_io_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct file_io_statics *impl = impl_from_IActivationFactory_FileIO( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &impl->IActivationFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IFileIOStatics ))
    {
        *out = &impl->IFileIOStatics_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    WARN( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI file_io_factory_AddRef( IActivationFactory *iface )
{
    struct file_io_statics *impl = impl_from_IActivationFactory_FileIO( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI file_io_factory_Release( IActivationFactory *iface )
{
    struct file_io_statics *impl = impl_from_IActivationFactory_FileIO( iface );
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI file_io_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    IID factory_iids[] =
    {
        IID_IActivationFactory,
        IID_IFileIOStatics,
    };
    IID *array;

    if (!iid_count || !iids) return E_INVALIDARG;
    if (!(array = CoTaskMemAlloc( sizeof(factory_iids) ))) return E_OUTOFMEMORY;
    memcpy( array, factory_iids, sizeof(factory_iids) );
    *iid_count = ARRAY_SIZE(factory_iids);
    *iids = array;
    return S_OK;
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
    1,
};

IActivationFactory *file_io_factory = &file_io_statics_obj.IActivationFactory_iface;

/* -------------------------------------------------------------------------- */
/* PathIO Statics                                                             */
/* -------------------------------------------------------------------------- */

struct path_io_statics
{
    IActivationFactory IActivationFactory_iface;
    IPathIOStatics IPathIOStatics_iface;
    LONG ref;
};

static inline struct path_io_statics *impl_from_IActivationFactory_PathIO( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct path_io_statics, IActivationFactory_iface );
}

static HRESULT WINAPI path_io_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct path_io_statics *impl = impl_from_IActivationFactory_PathIO( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &impl->IActivationFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPathIOStatics ))
    {
        *out = &impl->IPathIOStatics_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    WARN( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI path_io_factory_AddRef( IActivationFactory *iface )
{
    struct path_io_statics *impl = impl_from_IActivationFactory_PathIO( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI path_io_factory_Release( IActivationFactory *iface )
{
    struct path_io_statics *impl = impl_from_IActivationFactory_PathIO( iface );
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI path_io_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    if (!iid_count || !iids) return E_INVALIDARG;
    *iid_count = 0;
    *iids = NULL;
    return S_OK;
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
    1,
};

IActivationFactory *path_io_factory = &path_io_statics_obj.IActivationFactory_iface;

/* -------------------------------------------------------------------------- */
/* AppDataPaths                                                               */
/* -------------------------------------------------------------------------- */

static const GUID IID_IAppDataPaths_Real =
    { 0x7301d60a, 0x79a2, 0x48c9, { 0x9e, 0xc0, 0x3f, 0xda, 0x09, 0x2f, 0x79, 0xe1 } };
static const GUID IID_IAppDataPathsStatics_Real =
    { 0xd8eb2afe, 0xa9d9, 0x4b14, { 0xb9, 0x99, 0xe3, 0x92, 0x13, 0x79, 0xd9, 0x03 } };

struct app_data_paths
{
    IAppDataPaths IAppDataPaths_iface;
    IInspectable IAppDataPaths_Real_iface;
    LONG ref;
};

static inline struct app_data_paths *impl_from_IAppDataPaths( IAppDataPaths *iface )
{
    return CONTAINING_RECORD( iface, struct app_data_paths, IAppDataPaths_iface );
}

static inline struct app_data_paths *impl_from_IAppDataPaths_Real( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct app_data_paths, IAppDataPaths_Real_iface );
}

static HRESULT app_data_paths_create_item( const WCHAR *env_var, const WCHAR *fallback,
                                           const WCHAR *subdir, BOOL use_temp, IStorageItem **value )
{
    WCHAR path[STORAGE_MAX_PATH];
    IStorageFolder *folder = NULL;
    DWORD len = 0;
    HRESULT hr;

    if (!value) return E_POINTER;
    *value = NULL;

    if (use_temp)
    {
        len = GetTempPathW( STORAGE_MAX_PATH, path );
        while (len > 3 && path[len - 1] == '\\') path[--len] = 0;
    }
    else if (env_var)
    {
        len = GetEnvironmentVariableW( env_var, path, STORAGE_MAX_PATH );
    }

    if (!len || len >= STORAGE_MAX_PATH)
        lstrcpynW( path, fallback, ARRAY_SIZE(path) );

    if (subdir)
    {
        size_t cur_len = wcslen( path );
        if (cur_len + wcslen( subdir ) + 1 < ARRAY_SIZE(path))
            lstrcpynW( path + cur_len, subdir, ARRAY_SIZE(path) - cur_len );
    }

    CreateDirectoryW( path, NULL );

    if (FAILED(hr = storage_folder_create( path, &folder )))
        return hr;

    hr = IStorageFolder_QueryInterface( folder, &IID_IStorageItem, (void **)value );
    IStorageFolder_Release( folder );
    return hr;
}

static HRESULT WINAPI app_data_paths_QueryInterface( IAppDataPaths *iface, REFIID iid, void **out )
{
    struct app_data_paths *impl = impl_from_IAppDataPaths( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IAppDataPaths ))
    {
        *out = &impl->IAppDataPaths_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IAppDataPaths_Real ))
    {
        *out = &impl->IAppDataPaths_Real_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    WARN( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI app_data_paths_AddRef( IAppDataPaths *iface )
{
    struct app_data_paths *impl = impl_from_IAppDataPaths( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI app_data_paths_Release( IAppDataPaths *iface )
{
    struct app_data_paths *impl = impl_from_IAppDataPaths( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI app_data_paths_GetIids( IAppDataPaths *iface, ULONG *iid_count, IID **iids )
{
    if (!iid_count || !iids) return E_INVALIDARG;
    *iid_count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI app_data_paths_GetRuntimeClassName( IAppDataPaths *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.AppDataPaths", 28, class_name );
}

static HRESULT WINAPI app_data_paths_GetTrustLevel( IAppDataPaths *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI app_data_paths_get_Local( IAppDataPaths *iface, IStorageItem **value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    return app_data_paths_create_item( L"LOCALAPPDATA", L"C:\\users\\Public\\AppData\\Local", NULL, FALSE, value );
}

static HRESULT WINAPI app_data_paths_get_Roaming( IAppDataPaths *iface, IStorageItem **value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    return app_data_paths_create_item( L"APPDATA", L"C:\\users\\Public\\AppData\\Roaming", NULL, FALSE, value );
}

static HRESULT WINAPI app_data_paths_get_Temp( IAppDataPaths *iface, IStorageItem **value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    return app_data_paths_create_item( NULL, L"C:\\windows\\temp", NULL, TRUE, value );
}

static HRESULT WINAPI app_data_paths_get_LocalCache( IAppDataPaths *iface, IStorageItem **value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    return app_data_paths_create_item( L"LOCALAPPDATA", L"C:\\users\\Public\\AppData\\Local", L"\\Temp", FALSE, value );
}

static HRESULT WINAPI app_data_paths_get_RoamingCertificateStores( IAppDataPaths *iface, IStorageItem **value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    return app_data_paths_create_item( L"APPDATA", L"C:\\users\\Public\\AppData\\Roaming", NULL, FALSE, value );
}

static HRESULT WINAPI app_data_paths_get_RoamingApplicationData( IAppDataPaths *iface, IStorageItem **value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    return app_data_paths_create_item( L"APPDATA", L"C:\\users\\Public\\AppData\\Roaming", NULL, FALSE, value );
}

static const struct IAppDataPathsVtbl app_data_paths_vtbl =
{
    app_data_paths_QueryInterface,
    app_data_paths_AddRef,
    app_data_paths_Release,
    app_data_paths_GetIids,
    app_data_paths_GetRuntimeClassName,
    app_data_paths_GetTrustLevel,
    app_data_paths_get_Local,
    app_data_paths_get_Roaming,
    app_data_paths_get_Temp,
    app_data_paths_get_LocalCache,
    app_data_paths_get_RoamingCertificateStores,
    app_data_paths_get_RoamingApplicationData,
};

static HRESULT app_data_paths_hstring( const WCHAR *env_var, const WCHAR *fallback,
                                       const WCHAR *subdir, HSTRING *value )
{
    WCHAR path[STORAGE_MAX_PATH];
    DWORD len = 0;

    if (!value) return E_POINTER;
    *value = NULL;
    if (env_var) len = GetEnvironmentVariableW( env_var, path, STORAGE_MAX_PATH );
    if (!len || len >= STORAGE_MAX_PATH) lstrcpynW( path, fallback, ARRAY_SIZE(path) );
    if (subdir)
    {
        size_t cur_len = wcslen( path );
        if (cur_len + wcslen( subdir ) + 1 < ARRAY_SIZE(path))
            lstrcpynW( path + cur_len, subdir, ARRAY_SIZE(path) - cur_len );
    }
    CreateDirectoryW( path, NULL );
    return WindowsCreateString( path, wcslen( path ), value );
}

static HRESULT WINAPI app_data_paths_real_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    return app_data_paths_QueryInterface( &impl_from_IAppDataPaths_Real( iface )->IAppDataPaths_iface, iid, out );
}
static ULONG WINAPI app_data_paths_real_AddRef( IInspectable *iface )
{
    return app_data_paths_AddRef( &impl_from_IAppDataPaths_Real( iface )->IAppDataPaths_iface );
}
static ULONG WINAPI app_data_paths_real_Release( IInspectable *iface )
{
    return app_data_paths_Release( &impl_from_IAppDataPaths_Real( iface )->IAppDataPaths_iface );
}
static HRESULT WINAPI app_data_paths_real_GetIids( IInspectable *iface, ULONG *c, IID **i )
{
    return app_data_paths_GetIids( &impl_from_IAppDataPaths_Real( iface )->IAppDataPaths_iface, c, i );
}
static HRESULT WINAPI app_data_paths_real_GetRCN( IInspectable *iface, HSTRING *n )
{
    return app_data_paths_GetRuntimeClassName( &impl_from_IAppDataPaths_Real( iface )->IAppDataPaths_iface, n );
}
static HRESULT WINAPI app_data_paths_real_GetTL( IInspectable *iface, TrustLevel *l )
{
    return app_data_paths_GetTrustLevel( &impl_from_IAppDataPaths_Real( iface )->IAppDataPaths_iface, l );
}
static HRESULT WINAPI app_data_paths_real_get_Cookies( IInspectable *iface, HSTRING *v )
{
    return app_data_paths_hstring( L"APPDATA", L"C:\\users\\Public\\AppData\\Roaming", L"\\Microsoft\\Windows\\Cookies", v );
}
static HRESULT WINAPI app_data_paths_real_get_Desktop( IInspectable *iface, HSTRING *v )
{
    return app_data_paths_hstring( L"USERPROFILE", L"C:\\users\\Public", L"\\Desktop", v );
}
static HRESULT WINAPI app_data_paths_real_get_Documents( IInspectable *iface, HSTRING *v )
{
    return app_data_paths_hstring( L"USERPROFILE", L"C:\\users\\Public", L"\\Documents", v );
}
static HRESULT WINAPI app_data_paths_real_get_Favorites( IInspectable *iface, HSTRING *v )
{
    return app_data_paths_hstring( L"USERPROFILE", L"C:\\users\\Public", L"\\Favorites", v );
}
static HRESULT WINAPI app_data_paths_real_get_History( IInspectable *iface, HSTRING *v )
{
    return app_data_paths_hstring( L"LOCALAPPDATA", L"C:\\users\\Public\\AppData\\Local", L"\\Microsoft\\Windows\\History", v );
}
static HRESULT WINAPI app_data_paths_real_get_InternetCache( IInspectable *iface, HSTRING *v )
{
    return app_data_paths_hstring( L"LOCALAPPDATA", L"C:\\users\\Public\\AppData\\Local", L"\\Microsoft\\Windows\\INetCache", v );
}
static HRESULT WINAPI app_data_paths_real_get_LocalAppData( IInspectable *iface, HSTRING *v )
{
    return app_data_paths_hstring( L"LOCALAPPDATA", L"C:\\users\\Public\\AppData\\Local", NULL, v );
}
static HRESULT WINAPI app_data_paths_real_get_ProgramData( IInspectable *iface, HSTRING *v )
{
    return app_data_paths_hstring( L"ProgramData", L"C:\\ProgramData", NULL, v );
}
static HRESULT WINAPI app_data_paths_real_get_RoamingAppData( IInspectable *iface, HSTRING *v )
{
    return app_data_paths_hstring( L"APPDATA", L"C:\\users\\Public\\AppData\\Roaming", NULL, v );
}

static const void *app_data_paths_real_vtbl[] =
{
    app_data_paths_real_QueryInterface,
    app_data_paths_real_AddRef,
    app_data_paths_real_Release,
    app_data_paths_real_GetIids,
    app_data_paths_real_GetRCN,
    app_data_paths_real_GetTL,
    app_data_paths_real_get_Cookies,
    app_data_paths_real_get_Desktop,
    app_data_paths_real_get_Documents,
    app_data_paths_real_get_Favorites,
    app_data_paths_real_get_History,
    app_data_paths_real_get_InternetCache,
    app_data_paths_real_get_LocalAppData,
    app_data_paths_real_get_ProgramData,
    app_data_paths_real_get_RoamingAppData,
};

struct app_data_paths_statics
{
    IActivationFactory IActivationFactory_iface;
    IAppDataPathsStatics IAppDataPathsStatics_iface;
    IInspectable IAppDataPathsStatics_Real_iface;
    LONG ref;
};

static inline struct app_data_paths_statics *impl_from_IActivationFactory_AppDataPaths( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct app_data_paths_statics, IActivationFactory_iface );
}

static inline struct app_data_paths_statics *impl_from_IAppDataPathsStatics_Real( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct app_data_paths_statics, IAppDataPathsStatics_Real_iface );
}

static HRESULT WINAPI app_data_paths_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct app_data_paths_statics *impl = impl_from_IActivationFactory_AppDataPaths( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &impl->IActivationFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IAppDataPathsStatics ))
    {
        *out = &impl->IAppDataPathsStatics_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IAppDataPathsStatics_Real ))
    {
        *out = &impl->IAppDataPathsStatics_Real_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    WARN( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI app_data_paths_factory_AddRef( IActivationFactory *iface )
{
    struct app_data_paths_statics *impl = impl_from_IActivationFactory_AppDataPaths( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI app_data_paths_factory_Release( IActivationFactory *iface )
{
    struct app_data_paths_statics *impl = impl_from_IActivationFactory_AppDataPaths( iface );
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI app_data_paths_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    if (!iid_count || !iids) return E_INVALIDARG;
    *iid_count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI app_data_paths_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.AppDataPaths", 28, class_name );
}

static HRESULT WINAPI app_data_paths_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI app_data_paths_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl app_data_paths_factory_vtbl =
{
    app_data_paths_factory_QueryInterface,
    app_data_paths_factory_AddRef,
    app_data_paths_factory_Release,
    app_data_paths_factory_GetIids,
    app_data_paths_factory_GetRuntimeClassName,
    app_data_paths_factory_GetTrustLevel,
    app_data_paths_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( app_data_paths_statics, IAppDataPathsStatics, struct app_data_paths_statics, IActivationFactory_iface )

static HRESULT WINAPI app_data_paths_statics_GetCurrent( IAppDataPathsStatics *iface, IAppDataPaths **value )
{
    struct app_data_paths *impl;

    TRACE( "iface %p, value %p.\n", iface, value );

    if (!value) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;

    impl->IAppDataPaths_iface.lpVtbl = &app_data_paths_vtbl;
    impl->IAppDataPaths_Real_iface.lpVtbl = (const IInspectableVtbl *)app_data_paths_real_vtbl;
    impl->ref = 1;
    *value = &impl->IAppDataPaths_iface;
    return S_OK;
}

static HRESULT WINAPI app_data_paths_statics_real_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    return app_data_paths_factory_QueryInterface( &impl_from_IAppDataPathsStatics_Real( iface )->IActivationFactory_iface, iid, out );
}
static ULONG WINAPI app_data_paths_statics_real_AddRef( IInspectable *iface )
{
    return app_data_paths_factory_AddRef( &impl_from_IAppDataPathsStatics_Real( iface )->IActivationFactory_iface );
}
static ULONG WINAPI app_data_paths_statics_real_Release( IInspectable *iface )
{
    return app_data_paths_factory_Release( &impl_from_IAppDataPathsStatics_Real( iface )->IActivationFactory_iface );
}
static HRESULT WINAPI app_data_paths_statics_real_GetIids( IInspectable *iface, ULONG *c, IID **i )
{
    return app_data_paths_factory_GetIids( &impl_from_IAppDataPathsStatics_Real( iface )->IActivationFactory_iface, c, i );
}
static HRESULT WINAPI app_data_paths_statics_real_GetRCN( IInspectable *iface, HSTRING *n )
{
    return app_data_paths_factory_GetRuntimeClassName( &impl_from_IAppDataPathsStatics_Real( iface )->IActivationFactory_iface, n );
}
static HRESULT WINAPI app_data_paths_statics_real_GetTL( IInspectable *iface, TrustLevel *l )
{
    return app_data_paths_factory_GetTrustLevel( &impl_from_IAppDataPathsStatics_Real( iface )->IActivationFactory_iface, l );
}
static HRESULT WINAPI app_data_paths_statics_real_GetDefault( IInspectable *iface, IInspectable **value )
{
    struct app_data_paths *impl;

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;

    impl->IAppDataPaths_iface.lpVtbl = &app_data_paths_vtbl;
    impl->IAppDataPaths_Real_iface.lpVtbl = (const IInspectableVtbl *)app_data_paths_real_vtbl;
    impl->ref = 1;
    *value = &impl->IAppDataPaths_Real_iface;
    return S_OK;
}
static HRESULT WINAPI app_data_paths_statics_real_GetForUser( IInspectable *iface, IInspectable *user, IInspectable **value )
{
    return app_data_paths_statics_real_GetDefault( iface, value );
}

static const void *app_data_paths_statics_real_vtbl[] =
{
    app_data_paths_statics_real_QueryInterface,
    app_data_paths_statics_real_AddRef,
    app_data_paths_statics_real_Release,
    app_data_paths_statics_real_GetIids,
    app_data_paths_statics_real_GetRCN,
    app_data_paths_statics_real_GetTL,
    app_data_paths_statics_real_GetForUser,
    app_data_paths_statics_real_GetDefault,
};

static const struct IAppDataPathsStaticsVtbl app_data_paths_statics_vtbl =
{
    app_data_paths_statics_QueryInterface,
    app_data_paths_statics_AddRef,
    app_data_paths_statics_Release,
    app_data_paths_statics_GetIids,
    app_data_paths_statics_GetRuntimeClassName,
    app_data_paths_statics_GetTrustLevel,
    app_data_paths_statics_GetCurrent,
};

static struct app_data_paths_statics app_data_paths_statics_obj =
{
    {&app_data_paths_factory_vtbl},
    {&app_data_paths_statics_vtbl},
    {(const IInspectableVtbl *)app_data_paths_statics_real_vtbl},
    1,
};

IActivationFactory *app_data_paths_factory = &app_data_paths_statics_obj.IActivationFactory_iface;

/* -------------------------------------------------------------------------- */
/* Windows.Storage.Search.QueryOptions                                        */
/* -------------------------------------------------------------------------- */

static const GUID IID_IQueryOptions =
    { 0x1e5e46ee, 0x0f45, 0x4838, { 0xa8, 0xe9, 0xd0, 0x47, 0x9d, 0x44, 0x6c, 0x30 } };
static const GUID IID_IQueryOptionsFactory =
    { 0x032e1f8c, 0xa9c1, 0x4e71, { 0x80, 0x11, 0x0d, 0xee, 0x9d, 0x48, 0x11, 0xa3 } };
static const GUID IID_IQueryOptionsWithProviderFilter =
    { 0x5b9d1026, 0x15c4, 0x44dd, { 0xb8, 0x9a, 0x47, 0xa5, 0x9b, 0x7d, 0x7c, 0x4f } };
static const GUID IID_IVector_HSTRING_local =
    { 0x98b9acc1, 0x4b56, 0x532e, { 0xac, 0x73, 0x03, 0xd5, 0x29, 0x1c, 0xa9, 0x07 } };
static const GUID IID_IIterable_HSTRING_local =
    { 0xe2fcc7c1, 0x3bfc, 0x5a0b, { 0xb2, 0xb0, 0x72, 0xe7, 0x69, 0xd1, 0xcb, 0x7e } };

struct hstring_vec
{
    const void * const *vtbl_v;
    const void * const *vtbl_it;
    LONG ref;
    HSTRING *items;
    UINT32 count;
    UINT32 cap;
};

static const void * const hvec_v_vtbl[];
static const void * const hvec_it_vtbl[];

static struct hstring_vec *hvec_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == hvec_v_vtbl) return CONTAINING_RECORD( iface, struct hstring_vec, vtbl_v );
    return CONTAINING_RECORD( iface, struct hstring_vec, vtbl_it );
}

static HRESULT WINAPI hvec_QI( void *iface, REFIID iid, void **out )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IVector_HSTRING_local ))
        *out = &impl->vtbl_v;
    else if (IsEqualGUID( iid, &IID_IIterable_HSTRING_local ))
        *out = &impl->vtbl_it;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement( &impl->ref );
    return S_OK;
}
static ULONG WINAPI hvec_AddRef( void *iface ) { return InterlockedIncrement( &hvec_from_iface( iface )->ref ); }
static ULONG WINAPI hvec_Release( void *iface )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r)
    {
        UINT32 i;
        for (i = 0; i < impl->count; i++) WindowsDeleteString( impl->items[i] );
        free( impl->items );
        free( impl );
    }
    return r;
}
static HRESULT WINAPI hvec_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI hvec_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Foundation.Collections.IVector`1<String>", 48, n ); }
static HRESULT WINAPI hvec_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI hvec_GetAt( void *iface, UINT32 idx, HSTRING *out )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    if (!out) return E_POINTER;
    if (idx >= impl->count) { *out = NULL; return E_BOUNDS; }
    return WindowsDuplicateString( impl->items[idx], out );
}
static HRESULT WINAPI hvec_get_Size( void *iface, UINT32 *sz )
{
    if (!sz) return E_POINTER;
    *sz = hvec_from_iface( iface )->count;
    return S_OK;
}
static HRESULT WINAPI hvec_GetView( void *iface, void **view ) { if (view) *view = NULL; return E_NOTIMPL; }
static HRESULT WINAPI hvec_IndexOf( void *iface, HSTRING val, UINT32 *idx, boolean *found )
{
    if (idx) *idx = 0;
    if (found) *found = FALSE;
    return S_OK;
}
static HRESULT WINAPI hvec_SetAt( void *iface, UINT32 idx, HSTRING val )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    if (idx >= impl->count) return E_BOUNDS;
    WindowsDeleteString( impl->items[idx] );
    return WindowsDuplicateString( val, &impl->items[idx] );
}
static HRESULT WINAPI hvec_InsertAt( void *iface, UINT32 idx, HSTRING val ) { return S_OK; }
static HRESULT WINAPI hvec_RemoveAt( void *iface, UINT32 idx ) { return S_OK; }
static HRESULT WINAPI hvec_Append( void *iface, HSTRING val )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    if (impl->count >= impl->cap)
    {
        UINT32 ncap = impl->cap ? impl->cap * 2 : 8;
        HSTRING *p = realloc( impl->items, ncap * sizeof(*p) );
        if (!p) return E_OUTOFMEMORY;
        impl->items = p;
        impl->cap = ncap;
    }
    return WindowsDuplicateString( val, &impl->items[impl->count++] );
}
static HRESULT WINAPI hvec_RemoveAtEnd( void *iface )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    if (!impl->count) return E_BOUNDS;
    WindowsDeleteString( impl->items[--impl->count] );
    return S_OK;
}
static HRESULT WINAPI hvec_Clear( void *iface )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    UINT32 i;
    for (i = 0; i < impl->count; i++) WindowsDeleteString( impl->items[i] );
    impl->count = 0;
    return S_OK;
}
static HRESULT WINAPI hvec_GetMany( void *iface, UINT32 start, UINT32 cap, HSTRING *items, UINT32 *actual )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    UINT32 i = 0;
    if (!actual || (!items && cap)) return E_POINTER;
    while (i < cap && start + i < impl->count)
    {
        WindowsDuplicateString( impl->items[start + i], &items[i] );
        i++;
    }
    *actual = i;
    return S_OK;
}
static HRESULT WINAPI hvec_ReplaceAll( void *iface, UINT32 count, HSTRING *items )
{
    UINT32 i;
    if (!items && count) return E_POINTER;
    hvec_Clear( iface );
    for (i = 0; i < count; i++) hvec_Append( iface, items[i] );
    return S_OK;
}
static HRESULT WINAPI hvec_First( void *iface, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }

static const void * const hvec_v_vtbl[] =
{
    hvec_QI, hvec_AddRef, hvec_Release, hvec_GetIids, hvec_GetRCN, hvec_GetTL,
    hvec_GetAt, hvec_get_Size, hvec_GetView, hvec_IndexOf, hvec_SetAt, hvec_InsertAt,
    hvec_RemoveAt, hvec_Append, hvec_RemoveAtEnd, hvec_Clear, hvec_GetMany, hvec_ReplaceAll,
};
static const void * const hvec_it_vtbl[] =
{
    hvec_QI, hvec_AddRef, hvec_Release, hvec_GetIids, hvec_GetRCN, hvec_GetTL,
    hvec_First,
};

static struct hstring_vec *hvec_create( void )
{
    struct hstring_vec *v = calloc( 1, sizeof(*v) );
    if (!v) return NULL;
    v->vtbl_v = hvec_v_vtbl;
    v->vtbl_it = hvec_it_vtbl;
    v->ref = 1;
    return v;
}

struct query_options
{
    const void * const *vtbl_qo;
    const void * const *vtbl_pf;
    LONG ref;
    struct hstring_vec *file_types;
    struct hstring_vec *provider_ids;
    INT32 folder_depth;
    INT32 indexer_option;
    HSTRING app_filter;
    HSTRING user_filter;
    HSTRING language;
};

static const void * const qo_vtbl[];
static const void * const qo_pf_vtbl[];

static struct query_options *qo_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == qo_vtbl) return CONTAINING_RECORD( iface, struct query_options, vtbl_qo );
    return CONTAINING_RECORD( iface, struct query_options, vtbl_pf );
}

static HRESULT WINAPI qo_QI( void *iface, REFIID iid, void **out )
{
    struct query_options *impl = qo_from_iface( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IQueryOptions ))
        *out = &impl->vtbl_qo;
    else if (IsEqualGUID( iid, &IID_IQueryOptionsWithProviderFilter ))
        *out = &impl->vtbl_pf;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement( &impl->ref );
    return S_OK;
}
static ULONG WINAPI qo_AddRef( void *iface ) { return InterlockedIncrement( &qo_from_iface( iface )->ref ); }
static ULONG WINAPI qo_Release( void *iface )
{
    struct query_options *impl = qo_from_iface( iface );
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r)
    {
        if (impl->file_types) hvec_Release( &impl->file_types->vtbl_v );
        if (impl->provider_ids) hvec_Release( &impl->provider_ids->vtbl_v );
        WindowsDeleteString( impl->app_filter );
        WindowsDeleteString( impl->user_filter );
        WindowsDeleteString( impl->language );
        free( impl );
    }
    return r;
}
static HRESULT WINAPI qo_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI qo_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Storage.Search.QueryOptions", 35, n ); }
static HRESULT WINAPI qo_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI qo_get_FileTypeFilter( void *iface, void **out )
{
    struct query_options *impl = qo_from_iface( iface );
    if (!out) return E_POINTER;
    *out = &impl->file_types->vtbl_v;
    InterlockedIncrement( &impl->file_types->ref );
    return S_OK;
}
static HRESULT WINAPI qo_get_FolderDepth( void *iface, INT32 *v ) { if (v) *v = qo_from_iface( iface )->folder_depth; return S_OK; }
static HRESULT WINAPI qo_put_FolderDepth( void *iface, INT32 v ) { qo_from_iface( iface )->folder_depth = v; return S_OK; }
static HRESULT WINAPI qo_get_AppFilter( void *iface, HSTRING *v ) { return WindowsDuplicateString( qo_from_iface( iface )->app_filter, v ); }
static HRESULT WINAPI qo_put_AppFilter( void *iface, HSTRING v )
{
    struct query_options *impl = qo_from_iface( iface );
    WindowsDeleteString( impl->app_filter );
    return WindowsDuplicateString( v, &impl->app_filter );
}
static HRESULT WINAPI qo_get_UserFilter( void *iface, HSTRING *v ) { return WindowsDuplicateString( qo_from_iface( iface )->user_filter, v ); }
static HRESULT WINAPI qo_put_UserFilter( void *iface, HSTRING v )
{
    struct query_options *impl = qo_from_iface( iface );
    WindowsDeleteString( impl->user_filter );
    return WindowsDuplicateString( v, &impl->user_filter );
}
static HRESULT WINAPI qo_get_Language( void *iface, HSTRING *v ) { return WindowsDuplicateString( qo_from_iface( iface )->language, v ); }
static HRESULT WINAPI qo_put_Language( void *iface, HSTRING v )
{
    struct query_options *impl = qo_from_iface( iface );
    WindowsDeleteString( impl->language );
    return WindowsDuplicateString( v, &impl->language );
}
static HRESULT WINAPI qo_get_IndexerOption( void *iface, INT32 *v ) { if (v) *v = qo_from_iface( iface )->indexer_option; return S_OK; }
static HRESULT WINAPI qo_put_IndexerOption( void *iface, INT32 v ) { qo_from_iface( iface )->indexer_option = v; return S_OK; }
static HRESULT WINAPI qo_get_SortOrder( void *iface, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI qo_get_GroupPropName( void *iface, HSTRING *v ) { if (v) *v = NULL; return S_OK; }
static HRESULT WINAPI qo_get_DateStackOption( void *iface, INT32 *v ) { if (v) *v = 0; return S_OK; }
static HRESULT WINAPI qo_SaveToString( void *iface, HSTRING *v ) { return WindowsCreateString( L"", 0, v ); }
static HRESULT WINAPI qo_LoadFromString( void *iface, HSTRING v ) { return S_OK; }
static HRESULT WINAPI qo_SetThumbnailPrefetch( void *iface, INT32 m, UINT32 sz, INT32 opts ) { return S_OK; }
static HRESULT WINAPI qo_SetPropertyPrefetch( void *iface, INT32 props, void *extra ) { return S_OK; }
static HRESULT WINAPI qo_pf_get_ProviderIds( void *iface, void **out )
{
    struct query_options *impl = qo_from_iface( iface );
    if (!out) return E_POINTER;
    *out = &impl->provider_ids->vtbl_v;
    InterlockedIncrement( &impl->provider_ids->ref );
    return S_OK;
}

static const void * const qo_vtbl[] =
{
    qo_QI, qo_AddRef, qo_Release, qo_GetIids, qo_GetRCN, qo_GetTL,
    qo_get_FileTypeFilter, qo_get_FolderDepth, qo_put_FolderDepth,
    qo_get_AppFilter, qo_put_AppFilter, qo_get_UserFilter, qo_put_UserFilter,
    qo_get_Language, qo_put_Language, qo_get_IndexerOption, qo_put_IndexerOption,
    qo_get_SortOrder, qo_get_GroupPropName, qo_get_DateStackOption,
    qo_SaveToString, qo_LoadFromString, qo_SetThumbnailPrefetch, qo_SetPropertyPrefetch,
};
static const void * const qo_pf_vtbl[] =
{
    qo_QI, qo_AddRef, qo_Release, qo_GetIids, qo_GetRCN, qo_GetTL,
    qo_pf_get_ProviderIds,
};

static struct query_options *qo_create( void )
{
    struct query_options *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->file_types = hvec_create();
    impl->provider_ids = hvec_create();
    if (!impl->file_types || !impl->provider_ids)
    {
        if (impl->file_types) hvec_Release( &impl->file_types->vtbl_v );
        if (impl->provider_ids) hvec_Release( &impl->provider_ids->vtbl_v );
        free( impl );
        return NULL;
    }
    impl->vtbl_qo = qo_vtbl;
    impl->vtbl_pf = qo_pf_vtbl;
    impl->ref = 1;
    return impl;
}

struct qo_factory_s { const void * const *vtbl_act; const void * const *vtbl_fac; };
static struct qo_factory_s qo_factory_obj;
static HRESULT WINAPI qo_fac_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IActivationFactory ))
        *out = &qo_factory_obj.vtbl_act;
    else if (IsEqualGUID( iid, &IID_IQueryOptionsFactory ))
        *out = &qo_factory_obj.vtbl_fac;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    return S_OK;
}
static ULONG WINAPI qo_fac_AddRef( void *iface ) { return 2; }
static ULONG WINAPI qo_fac_Release( void *iface ) { return 1; }
static HRESULT WINAPI qo_fac_ActivateInstance( void *iface, IInspectable **out )
{
    struct query_options *impl;
    if (!out) return E_POINTER;
    if (!(impl = qo_create())) return E_OUTOFMEMORY;
    *out = (IInspectable *)&impl->vtbl_qo;
    return S_OK;
}
static HRESULT WINAPI qo_fac_CreateCommonFileQuery( void *iface, INT32 q, void *filter, void **out )
{
    struct query_options *impl;
    if (!out) return E_POINTER;
    if (!(impl = qo_create())) return E_OUTOFMEMORY;
    *out = &impl->vtbl_qo;
    return S_OK;
}
static HRESULT WINAPI qo_fac_CreateCommonFolderQuery( void *iface, INT32 q, void **out )
{
    struct query_options *impl;
    if (!out) return E_POINTER;
    if (!(impl = qo_create())) return E_OUTOFMEMORY;
    *out = &impl->vtbl_qo;
    return S_OK;
}
static const void * const qo_fac_act_vtbl[] =
{
    qo_fac_QI, qo_fac_AddRef, qo_fac_Release, qo_GetIids, qo_GetRCN, qo_GetTL,
    qo_fac_ActivateInstance,
};
static const void * const qo_fac_fac_vtbl[] =
{
    qo_fac_QI, qo_fac_AddRef, qo_fac_Release, qo_GetIids, qo_GetRCN, qo_GetTL,
    qo_fac_CreateCommonFileQuery, qo_fac_CreateCommonFolderQuery,
};
static struct qo_factory_s qo_factory_obj = { qo_fac_act_vtbl, qo_fac_fac_vtbl };
IActivationFactory *query_options_factory = (IActivationFactory *)&qo_factory_obj.vtbl_act;

/* -------------------------------------------------------------------------- */
/* Windows.Storage.KnownFolders                                               */
/* -------------------------------------------------------------------------- */

static HRESULT known_folder_create( const WCHAR *subdir, IStorageFolder **out )
{
    WCHAR path[STORAGE_MAX_PATH];
    DWORD len = GetEnvironmentVariableW( L"USERPROFILE", path, STORAGE_MAX_PATH );
    if (!len || len >= STORAGE_MAX_PATH) lstrcpynW( path, L"C:\\users\\Public", ARRAY_SIZE(path) );
    if (subdir && wcslen( path ) + wcslen( subdir ) + 1 < ARRAY_SIZE(path))
        lstrcatW( path, subdir );
    return storage_folder_create( path, out );
}

struct known_folders_statics
{
    IActivationFactory IActivationFactory_iface;
    IKnownFoldersStatics IKnownFoldersStatics_iface;
    IKnownFoldersStatics2 IKnownFoldersStatics2_iface;
    IKnownFoldersStatics3 IKnownFoldersStatics3_iface;
    IKnownFoldersStatics4 IKnownFoldersStatics4_iface;
    IKnownFoldersCameraRollStatics IKnownFoldersCameraRollStatics_iface;
    IKnownFoldersPlaylistsStatics IKnownFoldersPlaylistsStatics_iface;
    IKnownFoldersSavedPicturesStatics IKnownFoldersSavedPicturesStatics_iface;
    LONG ref;
};

static inline struct known_folders_statics *impl_from_IActivationFactory_kf( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct known_folders_statics, IActivationFactory_iface );
}

static HRESULT WINAPI kf_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct known_folders_statics *impl = impl_from_IActivationFactory_kf( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IActivationFactory ))
        *out = &impl->IActivationFactory_iface;
    else if (IsEqualGUID( iid, &IID_IKnownFoldersStatics ))
        *out = &impl->IKnownFoldersStatics_iface;
    else if (IsEqualGUID( iid, &IID_IKnownFoldersStatics2 ))
        *out = &impl->IKnownFoldersStatics2_iface;
    else if (IsEqualGUID( iid, &IID_IKnownFoldersStatics3 ))
        *out = &impl->IKnownFoldersStatics3_iface;
    else if (IsEqualGUID( iid, &IID_IKnownFoldersStatics4 ))
        *out = &impl->IKnownFoldersStatics4_iface;
    else if (IsEqualGUID( iid, &IID_IKnownFoldersCameraRollStatics ))
        *out = &impl->IKnownFoldersCameraRollStatics_iface;
    else if (IsEqualGUID( iid, &IID_IKnownFoldersPlaylistsStatics ))
        *out = &impl->IKnownFoldersPlaylistsStatics_iface;
    else if (IsEqualGUID( iid, &IID_IKnownFoldersSavedPicturesStatics ))
        *out = &impl->IKnownFoldersSavedPicturesStatics_iface;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement( &impl->ref );
    return S_OK;
}
static ULONG WINAPI kf_factory_AddRef( IActivationFactory *iface ) { return InterlockedIncrement( &impl_from_IActivationFactory_kf( iface )->ref ); }
static ULONG WINAPI kf_factory_Release( IActivationFactory *iface ) { return InterlockedDecrement( &impl_from_IActivationFactory_kf( iface )->ref ); }
static HRESULT WINAPI kf_factory_GetIids( IActivationFactory *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI kf_factory_GetRCN( IActivationFactory *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Storage.KnownFolders", 28, n ); }
static HRESULT WINAPI kf_factory_GetTL( IActivationFactory *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI kf_factory_ActivateInstance( IActivationFactory *iface, IInspectable **out ) { if (out) *out = NULL; return E_NOTIMPL; }

static const IActivationFactoryVtbl kf_factory_vtbl =
{
    kf_factory_QueryInterface, kf_factory_AddRef, kf_factory_Release,
    kf_factory_GetIids, kf_factory_GetRCN, kf_factory_GetTL, kf_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( kf_statics, IKnownFoldersStatics, struct known_folders_statics, IActivationFactory_iface )
static HRESULT WINAPI kf_get_MusicLibrary( IKnownFoldersStatics *iface, IStorageFolder **v ) { return known_folder_create( L"\\Music", v ); }
static HRESULT WINAPI kf_get_PicturesLibrary( IKnownFoldersStatics *iface, IStorageFolder **v ) { return known_folder_create( L"\\Pictures", v ); }
static HRESULT WINAPI kf_get_VideosLibrary( IKnownFoldersStatics *iface, IStorageFolder **v ) { return known_folder_create( L"\\Videos", v ); }
static HRESULT WINAPI kf_get_DocumentsLibrary( IKnownFoldersStatics *iface, IStorageFolder **v ) { return known_folder_create( L"\\Documents", v ); }
static HRESULT WINAPI kf_get_HomeGroup( IKnownFoldersStatics *iface, IStorageFolder **v ) { return known_folder_create( L"\\HomeGroup", v ); }
static HRESULT WINAPI kf_get_RemovableDevices( IKnownFoldersStatics *iface, IStorageFolder **v ) { return known_folder_create( L"\\RemovableDevices", v ); }
static HRESULT WINAPI kf_get_MediaServerDevices( IKnownFoldersStatics *iface, IStorageFolder **v ) { return known_folder_create( L"\\MediaServerDevices", v ); }
static const IKnownFoldersStaticsVtbl kf_statics_vtbl =
{
    kf_statics_QueryInterface, kf_statics_AddRef, kf_statics_Release,
    kf_statics_GetIids, kf_statics_GetRuntimeClassName, kf_statics_GetTrustLevel,
    kf_get_MusicLibrary, kf_get_PicturesLibrary, kf_get_VideosLibrary, kf_get_DocumentsLibrary,
    kf_get_HomeGroup, kf_get_RemovableDevices, kf_get_MediaServerDevices,
};

DEFINE_IINSPECTABLE( kf_statics2, IKnownFoldersStatics2, struct known_folders_statics, IActivationFactory_iface )
static HRESULT WINAPI kf2_get_Objects3D( IKnownFoldersStatics2 *iface, IStorageFolder **v ) { return known_folder_create( L"\\3D Objects", v ); }
static HRESULT WINAPI kf2_get_AppCaptures( IKnownFoldersStatics2 *iface, IStorageFolder **v ) { return known_folder_create( L"\\Videos\\Captures", v ); }
static HRESULT WINAPI kf2_get_RecordedCalls( IKnownFoldersStatics2 *iface, IStorageFolder **v ) { return known_folder_create( L"\\RecordedCalls", v ); }
static const IKnownFoldersStatics2Vtbl kf_statics2_vtbl =
{
    kf_statics2_QueryInterface, kf_statics2_AddRef, kf_statics2_Release,
    kf_statics2_GetIids, kf_statics2_GetRuntimeClassName, kf_statics2_GetTrustLevel,
    kf2_get_Objects3D, kf2_get_AppCaptures, kf2_get_RecordedCalls,
};

DEFINE_IINSPECTABLE( kf_statics3, IKnownFoldersStatics3, struct known_folders_statics, IActivationFactory_iface )
static HRESULT WINAPI kf3_GetFolderForUserAsync( IKnownFoldersStatics3 *iface, __x_ABI_CWindows_CSystem_CIUser *user,
                                                   KnownFolderId id, IAsyncOperation_StorageFolder **op )
{
    IStorageFolder *f = NULL;
    HRESULT hr = known_folder_create( L"\\Music", &f );
    if (FAILED(hr)) return hr;
    hr = async_operation_inspectable_create( &IID_IAsyncOperation_StorageFolder,
            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFolder>", (IInspectable *)f, (void **)op );
    IStorageFolder_Release( f );
    return hr;
}
static const IKnownFoldersStatics3Vtbl kf_statics3_vtbl =
{
    kf_statics3_QueryInterface, kf_statics3_AddRef, kf_statics3_Release,
    kf_statics3_GetIids, kf_statics3_GetRuntimeClassName, kf_statics3_GetTrustLevel,
    kf3_GetFolderForUserAsync,
};

DEFINE_IINSPECTABLE( kf_statics4, IKnownFoldersStatics4, struct known_folders_statics, IActivationFactory_iface )
static HRESULT WINAPI kf4_RequestAccessAsync( IKnownFoldersStatics4 *iface, KnownFolderId id,
                                              IAsyncOperation_KnownFoldersAccessStatus **op )
{
    return async_operation_uint32_iid_create( &IID_IAsyncOperation_KnownFoldersAccessStatus,
            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.KnownFoldersAccessStatus>",
            KnownFoldersAccessStatus_Allowed, (void **)op );
}
static HRESULT WINAPI kf4_RequestAccessForUserAsync( IKnownFoldersStatics4 *iface, __x_ABI_CWindows_CSystem_CIUser *user,
                                                     KnownFolderId id, IAsyncOperation_KnownFoldersAccessStatus **op )
{
    return kf4_RequestAccessAsync( iface, id, op );
}
static HRESULT WINAPI kf4_GetFolderAsync( IKnownFoldersStatics4 *iface, KnownFolderId id,
                                          IAsyncOperation_StorageFolder **op )
{
    return kf3_GetFolderForUserAsync( NULL, NULL, id, op );
}
static const IKnownFoldersStatics4Vtbl kf_statics4_vtbl =
{
    kf_statics4_QueryInterface, kf_statics4_AddRef, kf_statics4_Release,
    kf_statics4_GetIids, kf_statics4_GetRuntimeClassName, kf_statics4_GetTrustLevel,
    kf4_RequestAccessAsync, kf4_RequestAccessForUserAsync, kf4_GetFolderAsync,
};

DEFINE_IINSPECTABLE( kf_cam, IKnownFoldersCameraRollStatics, struct known_folders_statics, IActivationFactory_iface )
static HRESULT WINAPI kf_cam_get_CameraRoll( IKnownFoldersCameraRollStatics *iface, IStorageFolder **v ) { return known_folder_create( L"\\Pictures\\Camera Roll", v ); }
static const IKnownFoldersCameraRollStaticsVtbl kf_cam_vtbl =
{
    kf_cam_QueryInterface, kf_cam_AddRef, kf_cam_Release,
    kf_cam_GetIids, kf_cam_GetRuntimeClassName, kf_cam_GetTrustLevel,
    kf_cam_get_CameraRoll,
};

DEFINE_IINSPECTABLE( kf_pl, IKnownFoldersPlaylistsStatics, struct known_folders_statics, IActivationFactory_iface )
static HRESULT WINAPI kf_pl_get_Playlists( IKnownFoldersPlaylistsStatics *iface, IStorageFolder **v ) { return known_folder_create( L"\\Music\\Playlists", v ); }
static const IKnownFoldersPlaylistsStaticsVtbl kf_pl_vtbl =
{
    kf_pl_QueryInterface, kf_pl_AddRef, kf_pl_Release,
    kf_pl_GetIids, kf_pl_GetRuntimeClassName, kf_pl_GetTrustLevel,
    kf_pl_get_Playlists,
};

DEFINE_IINSPECTABLE( kf_sp, IKnownFoldersSavedPicturesStatics, struct known_folders_statics, IActivationFactory_iface )
static HRESULT WINAPI kf_sp_get_SavedPictures( IKnownFoldersSavedPicturesStatics *iface, IStorageFolder **v ) { return known_folder_create( L"\\Pictures\\Saved Pictures", v ); }
static const IKnownFoldersSavedPicturesStaticsVtbl kf_sp_vtbl =
{
    kf_sp_QueryInterface, kf_sp_AddRef, kf_sp_Release,
    kf_sp_GetIids, kf_sp_GetRuntimeClassName, kf_sp_GetTrustLevel,
    kf_sp_get_SavedPictures,
};

static struct known_folders_statics known_folders_statics_obj =
{
    {&kf_factory_vtbl},
    {&kf_statics_vtbl},
    {&kf_statics2_vtbl},
    {&kf_statics3_vtbl},
    {&kf_statics4_vtbl},
    {&kf_cam_vtbl},
    {&kf_pl_vtbl},
    {&kf_sp_vtbl},
    1,
};
IActivationFactory *known_folders_factory = &known_folders_statics_obj.IActivationFactory_iface;

/* -------------------------------------------------------------------------- */
/* Windows.Storage.StorageLibrary                                             */
/* -------------------------------------------------------------------------- */

static const GUID IID_IStorageLibrary_local =
    { 0x1edd7103, 0x0e5e, 0x4d6c, { 0xb5, 0xe8, 0x93, 0x18, 0x98, 0x3d, 0x6a, 0x03 } };
static const GUID IID_IStorageLibrary2_local =
    { 0x5b0ce348, 0xfcb3, 0x4031, { 0xaf, 0xb0, 0xa6, 0x8d, 0x7b, 0xd4, 0x45, 0x34 } };
static const GUID IID_IStorageLibrary3_local =
    { 0x8a281291, 0x2154, 0x4201, { 0x81, 0x13, 0xd2, 0xc0, 0x5c, 0xe1, 0xad, 0x23 } };
static const GUID IID_IStorageLibraryStatics_local =
    { 0x4208a6db, 0x684a, 0x49c6, { 0x9e, 0x59, 0x90, 0x12, 0x1e, 0xe0, 0x50, 0xd6 } };
static const GUID IID_IStorageLibraryStatics2_local =
    { 0xffb08ddc, 0xfa75, 0x4695, { 0xb9, 0xd1, 0x7f, 0x81, 0xf9, 0x78, 0x32, 0xe3 } };
static const GUID IID_IAsyncOperation_StorageLibrary =
    { 0x2f160a19, 0x99c1, 0x52b9, { 0x8d, 0xca, 0x14, 0xe4, 0xab, 0x79, 0xf2, 0x87 } };
static const GUID IID_IObservableVector_StorageFolder =
    { 0x11b95efd, 0x0765, 0x5906, { 0xb0, 0x4c, 0xca, 0x02, 0xa5, 0x30, 0x0b, 0x42 } };
static const GUID IID_IVector_StorageFolder_local =
    { 0x6c26b7be, 0x5f01, 0x5a60, { 0x9d, 0xd7, 0xfd, 0x17, 0xbe, 0x3a, 0x9d, 0xd6 } };
static const GUID IID_IIterable_StorageFolder_local =
    { 0x4669befc, 0xae5c, 0x52b1, { 0x8a, 0x97, 0x54, 0x66, 0xce, 0x61, 0xe9, 0x4e } };

struct sf_obs_vec
{
    const void * const *vtbl_ov;
    const void * const *vtbl_v;
    const void * const *vtbl_it;
    LONG ref;
    IStorageFolder *folder;
};

static const void * const sf_ov_vtbl[];
static const void * const sf_v_vtbl[];
static const void * const sf_it_vtbl[];

static struct sf_obs_vec *sf_vec_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == sf_ov_vtbl) return CONTAINING_RECORD( iface, struct sf_obs_vec, vtbl_ov );
    if (vt == sf_v_vtbl) return CONTAINING_RECORD( iface, struct sf_obs_vec, vtbl_v );
    return CONTAINING_RECORD( iface, struct sf_obs_vec, vtbl_it );
}

static HRESULT WINAPI sf_vec_QI( void *iface, REFIID iid, void **out )
{
    struct sf_obs_vec *impl = sf_vec_from_iface( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IObservableVector_StorageFolder ))
        *out = &impl->vtbl_ov;
    else if (IsEqualGUID( iid, &IID_IVector_StorageFolder_local ))
        *out = &impl->vtbl_v;
    else if (IsEqualGUID( iid, &IID_IIterable_StorageFolder_local ))
        *out = &impl->vtbl_it;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement( &impl->ref );
    return S_OK;
}
static ULONG WINAPI sf_vec_AddRef( void *iface ) { return InterlockedIncrement( &sf_vec_from_iface( iface )->ref ); }
static ULONG WINAPI sf_vec_Release( void *iface )
{
    struct sf_obs_vec *impl = sf_vec_from_iface( iface );
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r)
    {
        if (impl->folder) IStorageFolder_Release( impl->folder );
        free( impl );
    }
    return r;
}
static HRESULT WINAPI sf_vec_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI sf_vec_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Foundation.Collections.IObservableVector`1<Windows.Storage.StorageFolder>", 81, n ); }
static HRESULT WINAPI sf_vec_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI sf_ov_add_VC( void *iface, void *h, EventRegistrationToken *t ) { if (t) t->value = 1; return S_OK; }
static HRESULT WINAPI sf_ov_rem_VC( void *iface, EventRegistrationToken t ) { return S_OK; }
static HRESULT WINAPI sf_v_GetAt( void *iface, UINT32 idx, IStorageFolder **out )
{
    struct sf_obs_vec *impl = sf_vec_from_iface( iface );
    if (!out) return E_POINTER;
    if (idx != 0 || !impl->folder) { *out = NULL; return E_BOUNDS; }
    *out = impl->folder;
    IStorageFolder_AddRef( *out );
    return S_OK;
}
static HRESULT WINAPI sf_v_get_Size( void *iface, UINT32 *sz )
{
    if (!sz) return E_POINTER;
    *sz = sf_vec_from_iface( iface )->folder ? 1 : 0;
    return S_OK;
}
static HRESULT WINAPI sf_v_GetView( void *iface, void **view ) { if (view) *view = NULL; return E_NOTIMPL; }
static HRESULT WINAPI sf_v_IndexOf( void *iface, void *val, UINT32 *idx, boolean *found )
{
    if (idx) *idx = 0;
    if (found) *found = (val == sf_vec_from_iface( iface )->folder);
    return S_OK;
}
static HRESULT WINAPI sf_v_SetAt( void *iface, UINT32 idx, void *val ) { return S_OK; }
static HRESULT WINAPI sf_v_InsertAt( void *iface, UINT32 idx, void *val ) { return S_OK; }
static HRESULT WINAPI sf_v_RemoveAt( void *iface, UINT32 idx ) { return S_OK; }
static HRESULT WINAPI sf_v_Append( void *iface, void *val ) { return S_OK; }
static HRESULT WINAPI sf_v_RemoveAtEnd( void *iface ) { return S_OK; }
static HRESULT WINAPI sf_v_Clear( void *iface ) { return S_OK; }
static HRESULT WINAPI sf_v_GetMany( void *iface, UINT32 start, UINT32 cap, IStorageFolder **items, UINT32 *actual )
{
    struct sf_obs_vec *impl = sf_vec_from_iface( iface );
    if (!actual || (!items && cap)) return E_POINTER;
    if (start == 0 && cap >= 1 && impl->folder)
    {
        items[0] = impl->folder;
        IStorageFolder_AddRef( items[0] );
        *actual = 1;
    }
    else *actual = 0;
    return S_OK;
}
static HRESULT WINAPI sf_v_ReplaceAll( void *iface, UINT32 count, void **items ) { return S_OK; }
static HRESULT WINAPI sf_it_First( void *iface, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }

static const void * const sf_ov_vtbl[] =
{
    sf_vec_QI, sf_vec_AddRef, sf_vec_Release, sf_vec_GetIids, sf_vec_GetRCN, sf_vec_GetTL,
    sf_ov_add_VC, sf_ov_rem_VC,
};
static const void * const sf_v_vtbl[] =
{
    sf_vec_QI, sf_vec_AddRef, sf_vec_Release, sf_vec_GetIids, sf_vec_GetRCN, sf_vec_GetTL,
    sf_v_GetAt, sf_v_get_Size, sf_v_GetView, sf_v_IndexOf, sf_v_SetAt, sf_v_InsertAt,
    sf_v_RemoveAt, sf_v_Append, sf_v_RemoveAtEnd, sf_v_Clear, sf_v_GetMany, sf_v_ReplaceAll,
};
static const void * const sf_it_vtbl[] =
{
    sf_vec_QI, sf_vec_AddRef, sf_vec_Release, sf_vec_GetIids, sf_vec_GetRCN, sf_vec_GetTL,
    sf_it_First,
};

struct storage_library
{
    const void * const *vtbl1;
    const void * const *vtbl2;
    const void * const *vtbl3;
    LONG ref;
    IStorageFolder *folder;
    struct sf_obs_vec *folders;
};

static const void * const sl1_vtbl[];
static const void * const sl2_vtbl[];
static const void * const sl3_vtbl[];

static struct storage_library *sl_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == sl1_vtbl) return CONTAINING_RECORD( iface, struct storage_library, vtbl1 );
    if (vt == sl2_vtbl) return CONTAINING_RECORD( iface, struct storage_library, vtbl2 );
    return CONTAINING_RECORD( iface, struct storage_library, vtbl3 );
}

static HRESULT WINAPI sl_QI( void *iface, REFIID iid, void **out )
{
    struct storage_library *impl = sl_from_iface( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IStorageLibrary_local ))
        *out = &impl->vtbl1;
    else if (IsEqualGUID( iid, &IID_IStorageLibrary2_local ))
        *out = &impl->vtbl2;
    else if (IsEqualGUID( iid, &IID_IStorageLibrary3_local ))
        *out = &impl->vtbl3;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement( &impl->ref );
    return S_OK;
}
static ULONG WINAPI sl_AddRef( void *iface ) { return InterlockedIncrement( &sl_from_iface( iface )->ref ); }
static ULONG WINAPI sl_Release( void *iface )
{
    struct storage_library *impl = sl_from_iface( iface );
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r)
    {
        if (impl->folders) sf_vec_Release( &impl->folders->vtbl_ov );
        if (impl->folder) IStorageFolder_Release( impl->folder );
        free( impl );
    }
    return r;
}
static HRESULT WINAPI sl_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI sl_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Storage.StorageLibrary", 30, n ); }
static HRESULT WINAPI sl_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI sl_RequestAddFolderAsync( void *iface, void **op )
{
    return async_operation_inspectable_create( &IID_IAsyncOperation_StorageFolder,
            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFolder>", NULL, op );
}
static HRESULT WINAPI sl_RequestRemoveFolderAsync( void *iface, IStorageFolder *f, IAsyncOperation_boolean **op )
{
    return async_operation_boolean_create( L"Windows.Foundation.IAsyncOperation`1<Boolean>", FALSE, op );
}
static HRESULT WINAPI sl_get_Folders( void *iface, void **out )
{
    struct storage_library *impl = sl_from_iface( iface );
    if (!out) return E_POINTER;
    *out = &impl->folders->vtbl_ov;
    InterlockedIncrement( &impl->folders->ref );
    return S_OK;
}
static HRESULT WINAPI sl_get_SaveFolder( void *iface, IStorageFolder **out )
{
    struct storage_library *impl = sl_from_iface( iface );
    if (!out) return E_POINTER;
    *out = impl->folder;
    if (*out) IStorageFolder_AddRef( *out );
    return S_OK;
}
static HRESULT WINAPI sl_add_DefChanged( void *iface, void *h, EventRegistrationToken *t ) { if (t) t->value = 1; return S_OK; }
static HRESULT WINAPI sl_rem_DefChanged( void *iface, EventRegistrationToken t ) { return S_OK; }
static HRESULT WINAPI sl2_get_ChangeTracker( void *iface, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI sl3_AreSuggestionsAvailableAsync( void *iface, IAsyncOperation_boolean **op )
{
    return async_operation_boolean_create( L"Windows.Foundation.IAsyncOperation`1<Boolean>", FALSE, op );
}

static const void * const sl1_vtbl[] =
{
    sl_QI, sl_AddRef, sl_Release, sl_GetIids, sl_GetRCN, sl_GetTL,
    sl_RequestAddFolderAsync, sl_RequestRemoveFolderAsync,
    sl_get_Folders, sl_get_SaveFolder, sl_add_DefChanged, sl_rem_DefChanged,
};
static const void * const sl2_vtbl[] =
{
    sl_QI, sl_AddRef, sl_Release, sl_GetIids, sl_GetRCN, sl_GetTL,
    sl2_get_ChangeTracker,
};
static const void * const sl3_vtbl[] =
{
    sl_QI, sl_AddRef, sl_Release, sl_GetIids, sl_GetRCN, sl_GetTL,
    sl3_AreSuggestionsAvailableAsync,
};

struct sl_factory_s
{
    const void * const *vtbl_act;
    const void * const *vtbl_st1;
    const void * const *vtbl_st2;
};
static struct sl_factory_s sl_factory_obj;

static HRESULT WINAPI sl_fac_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IActivationFactory ))
        *out = &sl_factory_obj.vtbl_act;
    else if (IsEqualGUID( iid, &IID_IStorageLibraryStatics_local ))
        *out = &sl_factory_obj.vtbl_st1;
    else if (IsEqualGUID( iid, &IID_IStorageLibraryStatics2_local ))
        *out = &sl_factory_obj.vtbl_st2;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    return S_OK;
}
static ULONG WINAPI sl_fac_AddRef( void *iface ) { return 2; }
static ULONG WINAPI sl_fac_Release( void *iface ) { return 1; }
static HRESULT WINAPI sl_fac_ActivateInstance( void *iface, IInspectable **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI sl_st_GetLibraryAsync( void *iface, UINT32 lib_id, void **op )
{
    static const WCHAR *const subdirs[] = { L"\\Music", L"\\Pictures", L"\\Videos", L"\\Documents" };
    struct storage_library *impl;
    struct sf_obs_vec *vec;
    IStorageFolder *folder = NULL;
    HRESULT hr;

    if (FAILED(hr = known_folder_create( subdirs[lib_id < 4 ? lib_id : 0], &folder ))) return hr;
    if (!(impl = calloc( 1, sizeof(*impl) )) || !(vec = calloc( 1, sizeof(*vec) )))
    {
        free( impl );
        IStorageFolder_Release( folder );
        return E_OUTOFMEMORY;
    }
    vec->vtbl_ov = sf_ov_vtbl;
    vec->vtbl_v = sf_v_vtbl;
    vec->vtbl_it = sf_it_vtbl;
    vec->ref = 1;
    vec->folder = folder;
    IStorageFolder_AddRef( folder );
    impl->vtbl1 = sl1_vtbl;
    impl->vtbl2 = sl2_vtbl;
    impl->vtbl3 = sl3_vtbl;
    impl->ref = 1;
    impl->folder = folder;
    impl->folders = vec;
    hr = async_operation_inspectable_create( &IID_IAsyncOperation_StorageLibrary,
            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageLibrary>", (IInspectable *)&impl->vtbl1, op );
    sl_Release( &impl->vtbl1 );
    return hr;
}
static HRESULT WINAPI sl_st2_GetLibraryForUserAsync( void *iface, void *user, UINT32 lib_id, void **op )
{
    return sl_st_GetLibraryAsync( iface, lib_id, op );
}

static const void * const sl_fac_act_vtbl[] =
{
    sl_fac_QI, sl_fac_AddRef, sl_fac_Release, sl_GetIids, sl_GetRCN, sl_GetTL,
    sl_fac_ActivateInstance,
};
static const void * const sl_fac_st1_vtbl[] =
{
    sl_fac_QI, sl_fac_AddRef, sl_fac_Release, sl_GetIids, sl_GetRCN, sl_GetTL,
    sl_st_GetLibraryAsync,
};
static const void * const sl_fac_st2_vtbl[] =
{
    sl_fac_QI, sl_fac_AddRef, sl_fac_Release, sl_GetIids, sl_GetRCN, sl_GetTL,
    sl_st2_GetLibraryForUserAsync,
};
static struct sl_factory_s sl_factory_obj = { sl_fac_act_vtbl, sl_fac_st1_vtbl, sl_fac_st2_vtbl };
IActivationFactory *storage_library_factory = (IActivationFactory *)&sl_factory_obj.vtbl_act;
