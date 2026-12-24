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
/* StorageFile implementation                                                 */
/* -------------------------------------------------------------------------- */

static const GUID IID_IStorageItemProperties_loc = {0x86664478, 0x8029, 0x46fe, {0xa7, 0x89, 0x1c, 0x2f, 0x3e, 0x2f, 0xfb, 0x5c}};
static const GUID IID_IStorageItemProperties_alt = {0x86664478, 0x8029, 0x464b, {0xac, 0x98, 0x22, 0xe2, 0x59, 0x09, 0x14, 0x72}};
static const GUID IID_IStorageItemProperties2_loc = {0x8e86374e, 0x4e00, 0x4ba4, {0xb4, 0x23, 0x25, 0xd0, 0xf7, 0x50, 0x9d, 0x3c}};
static const GUID IID_IStorageItemPropertiesWithProvider_loc = {0x861bf39b, 0x6368, 0x4dee, {0xb4, 0x0e, 0x74, 0x68, 0x4a, 0x5c, 0xe7, 0x14}};
static const GUID IID_IStorageItemPropertiesWithProvider_alt = {0x86141e14, 0x4e09, 0x4ba4, {0xb4, 0x23, 0x25, 0xd0, 0xf7, 0x50, 0x9d, 0x3c}};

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
    struct winrt_obj core;

    WCHAR path[STORAGE_MAX_PATH];
    WCHAR name[STORAGE_MAX_PATH];
    WCHAR file_type[32];
};

static void WINAPI storage_file_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct storage_file, core ) );
}

static const struct winrt_flat_face_entry storage_file_faces[] =
{
    { &IID_IStorageFile, offsetof( struct storage_file, IStorageFile_iface ) },
    { &IID_IStorageFile2, offsetof( struct storage_file, IStorageFile2_iface ) },
    { &IID_IStorageItem, offsetof( struct storage_file, IStorageItem_iface ) },
    { &IID_IStorageItem2, offsetof( struct storage_file, IStorageItem2_iface ) },
    { &IID_IRandomAccessStreamReference, offsetof( struct storage_file, IRandomAccessStreamReference_iface ) },
    { &IID_IInputStreamReference, offsetof( struct storage_file, IInputStreamReference_iface ) },
    { &IID_IStorageItemProperties_loc, offsetof( struct storage_file, IStorageItemProperties_iface ) },
    { &IID_IStorageItemProperties_alt, offsetof( struct storage_file, IStorageItemProperties_iface ) },
    { &IID_IStorageItemProperties2_loc, offsetof( struct storage_file, IStorageItemProperties2_iface ) },
    { &IID_IStorageItemPropertiesWithProvider_loc, offsetof( struct storage_file, IStorageItemPropertiesWithProvider_iface ) },
    { &IID_IStorageItemPropertiesWithProvider_alt, offsetof( struct storage_file, IStorageItemPropertiesWithProvider_iface ) },
};
static const GUID *const storage_file_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type storage_file_type =
{
    "Windows.Storage.StorageFile",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, storage_file_destroy,
    storage_file_reject_iids, ARRAY_SIZE( storage_file_reject_iids ),
    storage_file_faces, ARRAY_SIZE( storage_file_faces ),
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
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI storage_file_AddRef( IStorageFile *iface )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI storage_file_Release( IStorageFile *iface )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI storage_file_GetIids( IStorageFile *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &storage_file_type, iid_count, iids );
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

static const GUID IID_IBasicProperties_loc = {0xd05d55db, 0x785e, 0x4a66, {0xbe, 0x02, 0x9b, 0xee, 0xc5, 0x8a, 0xea, 0x81}};

struct basic_properties
{
    IInspectable IInspectable_iface;
    struct winrt_obj core;
    UINT64 size;
    DateTime date_modified;
};

static const struct winrt_flat_face_entry basic_properties_faces[] =
{
    { &IID_IBasicProperties_loc, offsetof( struct basic_properties, IInspectable_iface ) },
};
static void WINAPI basic_properties_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct basic_properties, core ) );
}
static const GUID *const basic_properties_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type basic_properties_type =
{
    "Windows.Storage.FileProperties.BasicProperties",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, basic_properties_destroy,
    basic_properties_reject_iids, ARRAY_SIZE( basic_properties_reject_iids ),
    basic_properties_faces, ARRAY_SIZE( basic_properties_faces ),
};

static inline struct basic_properties *impl_from_IBasicProperties( void *iface )
{
    return CONTAINING_RECORD( iface, struct basic_properties, IInspectable_iface );
}

static HRESULT WINAPI basic_props_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct basic_properties *impl = impl_from_IBasicProperties( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI basic_props_AddRef( IInspectable *iface )
{
    return winrt_obj_addref( &impl_from_IBasicProperties( iface )->core );
}
static ULONG WINAPI basic_props_Release( IInspectable *iface )
{
    struct basic_properties *impl = impl_from_IBasicProperties( iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI basic_props_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &basic_properties_type, count, iids );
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
    winrt_obj_init_flat( &props->core, &basic_properties_type, &props->IInspectable_iface );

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
/* file_attributes_from_win32 defined in storage.c */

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
    struct winrt_obj core;
    IRandomAccessStream *inner;
    UINT32 width;
    UINT32 height;
};

static const void *thumb_stream_vtbl[];
static const void *thumb_in_vtbl[];
static const void *thumb_out_vtbl[];
static const void *thumb_closable_vtbl[];

static void WINAPI thumbnail_destroy( struct winrt_obj *obj )
{
    struct storage_thumbnail *impl = CONTAINING_RECORD( obj, struct storage_thumbnail, core );
    if (impl->inner) IRandomAccessStream_Release( impl->inner );
    free( impl );
}
static const struct winrt_flat_face_entry thumbnail_faces[] =
{
    { &IID_IThumbnailProperties_loc, offsetof( struct storage_thumbnail, vt_thumb_props ) },
    { &IID_IRandomAccessStream, offsetof( struct storage_thumbnail, vt_stream ) },
    { &IID_IInputStream, offsetof( struct storage_thumbnail, vt_in ) },
    { &IID_IOutputStream, offsetof( struct storage_thumbnail, vt_out ) },
    { &IID_IClosable, offsetof( struct storage_thumbnail, vt_closable ) },
};
static const GUID *const thumbnail_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type thumbnail_type =
{
    "Windows.Storage.FileProperties.StorageItemThumbnail",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, thumbnail_destroy,
    thumbnail_reject_iids, ARRAY_SIZE( thumbnail_reject_iids ),
    thumbnail_faces, ARRAY_SIZE( thumbnail_faces ),
};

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
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI thumb_AddRef( void *iface ) { return winrt_obj_addref( &thumb_from_iface( iface )->core ); }
static ULONG WINAPI thumb_Release( void *iface ) { return winrt_obj_release( &thumb_from_iface( iface )->core ); }
static HRESULT WINAPI thumb_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &thumbnail_type, c, i ); }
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
    struct winrt_obj core;
    UINT32 width;
    UINT32 height;
    HSTRING title;
};

static void WINAPI image_props_destroy( struct winrt_obj *obj )
{
    struct storage_image_props *impl = CONTAINING_RECORD( obj, struct storage_image_props, core );
    if (impl->title) WindowsDeleteString( impl->title );
    free( impl );
}
static const struct winrt_flat_face_entry image_props_faces[] =
{
    { &IID_IImageProperties_loc, offsetof( struct storage_image_props, vtbl ) },
    { &IID_IStorageItemExtraProperties_loc, offsetof( struct storage_image_props, vt_extra ) },
};
static const GUID *const image_props_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type image_props_type =
{
    "Windows.Storage.FileProperties.ImageProperties",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, image_props_destroy,
    image_props_reject_iids, ARRAY_SIZE( image_props_reject_iids ),
    image_props_faces, ARRAY_SIZE( image_props_faces ),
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
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI iprops_AddRef( void *iface ) { return winrt_obj_addref( &img_props_from_vt( iface )->core ); }
static ULONG WINAPI iprops_Release( void *iface ) { return winrt_obj_release( &img_props_from_vt( iface )->core ); }
static HRESULT WINAPI iprops_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &image_props_type, c, i ); }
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
    struct winrt_obj core;
};

static void WINAPI hstring_empty_iter_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct hstring_empty_iter, core ) );
}
static const struct winrt_flat_face_entry hstring_empty_iter_faces[] =
{
    { &IID___FIIterator_1_HSTRING, offsetof( struct hstring_empty_iter, IIterator_HSTRING_iface ) },
};
static const GUID *const hstring_empty_iter_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type hstring_empty_iter_type =
{
    "Windows.Foundation.Collections.IIterator`1<String>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, hstring_empty_iter_destroy,
    hstring_empty_iter_reject_iids, ARRAY_SIZE( hstring_empty_iter_reject_iids ),
    hstring_empty_iter_faces, ARRAY_SIZE( hstring_empty_iter_faces ),
};

static inline struct hstring_empty_iter *hstring_empty_iter_from_iface( __FIIterator_1_HSTRING *iface )
{
    return CONTAINING_RECORD( iface, struct hstring_empty_iter, IIterator_HSTRING_iface );
}

static HRESULT WINAPI hstring_empty_iter_QueryInterface( __FIIterator_1_HSTRING *iface, REFIID iid, void **out )
{
    struct hstring_empty_iter *impl = hstring_empty_iter_from_iface( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI hstring_empty_iter_AddRef( __FIIterator_1_HSTRING *iface )
{
    return winrt_obj_addref( &hstring_empty_iter_from_iface( iface )->core );
}

static ULONG WINAPI hstring_empty_iter_Release( __FIIterator_1_HSTRING *iface )
{
    return winrt_obj_release( &hstring_empty_iter_from_iface( iface )->core );
}

static HRESULT WINAPI hstring_empty_iter_GetIids( __FIIterator_1_HSTRING *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &hstring_empty_iter_type, c, i );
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
    winrt_obj_init_flat( &impl->core, &hstring_empty_iter_type, &impl->IIterator_HSTRING_iface );
    *out = &impl->IIterator_HSTRING_iface;
    return S_OK;
}

struct hstring_empty_view
{
    __FIVectorView_1_HSTRING IVectorView_HSTRING_iface;
    IIterable_HSTRING IIterable_HSTRING_iface;
    struct winrt_obj core;
};

static void WINAPI hstring_empty_view_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct hstring_empty_view, core ) );
}
static const struct winrt_flat_face_entry hstring_empty_view_faces[] =
{
    { &IID___FIVectorView_1_HSTRING, offsetof( struct hstring_empty_view, IVectorView_HSTRING_iface ) },
    { &IID_IIterable_HSTRING, offsetof( struct hstring_empty_view, IIterable_HSTRING_iface ) },
};
static const GUID *const hstring_empty_view_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type hstring_empty_view_type =
{
    "Windows.Foundation.Collections.IVectorView`1<String>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, hstring_empty_view_destroy,
    hstring_empty_view_reject_iids, ARRAY_SIZE( hstring_empty_view_reject_iids ),
    hstring_empty_view_faces, ARRAY_SIZE( hstring_empty_view_faces ),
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
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI hstring_empty_view_AddRef( __FIVectorView_1_HSTRING *iface )
{
    return winrt_obj_addref( &hstring_empty_view_from_iface( iface )->core );
}

static ULONG WINAPI hstring_empty_view_Release( __FIVectorView_1_HSTRING *iface )
{
    return winrt_obj_release( &hstring_empty_view_from_iface( iface )->core );
}

static HRESULT WINAPI hstring_empty_view_GetIids( __FIVectorView_1_HSTRING *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &hstring_empty_view_type, c, i );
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
    winrt_obj_init_flat( &impl->core, &hstring_empty_view_type, &impl->IVectorView_HSTRING_iface );
    *out = &impl->IVectorView_HSTRING_iface;
    return S_OK;
}

struct hstring_empty_vec
{
    IVector_HSTRING IVector_HSTRING_iface;
    IIterable_HSTRING IIterable_HSTRING_iface;
    struct winrt_obj core;
};

static void WINAPI hstring_empty_vec_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct hstring_empty_vec, core ) );
}
static const struct winrt_flat_face_entry hstring_empty_vec_faces[] =
{
    { &IID_IVector_HSTRING, offsetof( struct hstring_empty_vec, IVector_HSTRING_iface ) },
    { &IID_IIterable_HSTRING, offsetof( struct hstring_empty_vec, IIterable_HSTRING_iface ) },
};
static const GUID *const hstring_empty_vec_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type hstring_empty_vec_type =
{
    "Windows.Foundation.Collections.IVector`1<String>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, hstring_empty_vec_destroy,
    hstring_empty_vec_reject_iids, ARRAY_SIZE( hstring_empty_vec_reject_iids ),
    hstring_empty_vec_faces, ARRAY_SIZE( hstring_empty_vec_faces ),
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
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI hstring_empty_vec_AddRef( IVector_HSTRING *iface )
{
    return winrt_obj_addref( &hstring_empty_vec_from_iface( iface )->core );
}

static ULONG WINAPI hstring_empty_vec_Release( IVector_HSTRING *iface )
{
    return winrt_obj_release( &hstring_empty_vec_from_iface( iface )->core );
}

static HRESULT WINAPI hstring_empty_vec_GetIids( IVector_HSTRING *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &hstring_empty_vec_type, c, i );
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
    winrt_obj_init_flat( &impl->core, &hstring_empty_vec_type, &impl->IVector_HSTRING_iface );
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
    struct winrt_obj core;
    WCHAR path[STORAGE_MAX_PATH];
};

static void WINAPI content_props_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct storage_content_props, core ) );
}
static const struct winrt_flat_face_entry content_props_faces[] =
{
    { &IID_IStorageItemContentProperties_loc, offsetof( struct storage_content_props, vtbl ) },
    { &IID_IStorageItemExtraProperties_loc, offsetof( struct storage_content_props, vt_extra ) },
};
static const GUID *const content_props_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type content_props_type =
{
    "Windows.Storage.FileProperties.StorageItemContentProperties",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, content_props_destroy,
    content_props_reject_iids, ARRAY_SIZE( content_props_reject_iids ),
    content_props_faces, ARRAY_SIZE( content_props_faces ),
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
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI cprops_AddRef( void *iface ) { return winrt_obj_addref( &cprops_from_vt( iface )->core ); }
static ULONG WINAPI cprops_Release( void *iface ) { return winrt_obj_release( &cprops_from_vt( iface )->core ); }
static HRESULT WINAPI cprops_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &content_props_type, c, i ); }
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
    winrt_obj_init_flat( &ip->core, &image_props_type, &ip->vtbl );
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
    winrt_obj_init_flat( &thumb->core, &thumbnail_type, &thumb->vt_thumb_props );
    thumb->inner = stream;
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
    winrt_obj_init_flat( &cp->core, &content_props_type, &cp->vtbl );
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

struct storage_provider_obj_s
{
    const void *lpVtbl;
    struct winrt_obj core;
};
static struct storage_provider_obj_s storage_provider_obj;

static const struct winrt_flat_face_entry storage_provider_faces[] =
{
    { &IID_IStorageProvider_loc, offsetof( struct storage_provider_obj_s, lpVtbl ) },
};
static const GUID *const storage_provider_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type storage_provider_type =
{
    "Windows.Storage.StorageProvider",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL,
    storage_provider_reject_iids, ARRAY_SIZE( storage_provider_reject_iids ),
    storage_provider_faces, ARRAY_SIZE( storage_provider_faces ),
};

static HRESULT WINAPI storage_provider_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct storage_provider_obj_s *impl = CONTAINING_RECORD( iface, struct storage_provider_obj_s, lpVtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI storage_provider_AddRef( void *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct storage_provider_obj_s, lpVtbl )->core );
}
static ULONG WINAPI storage_provider_Release( void *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct storage_provider_obj_s, lpVtbl )->core );
}
static HRESULT WINAPI storage_provider_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &storage_provider_type, count, iids );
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
static struct storage_provider_obj_s storage_provider_obj = { storage_provider_vtbl };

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
    winrt_obj_init_flat( &impl->core, &storage_file_type, &impl->IStorageFile_iface );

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
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry storage_file_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct storage_file_statics, IActivationFactory_iface ) },
    { &IID_IStorageFileStatics, offsetof( struct storage_file_statics, IStorageFileStatics_iface ) },
    { &IID_IStorageFile, offsetof( struct storage_file_statics, IStorageFile_iface ) },
};
static const GUID *const storage_file_statics_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type storage_file_statics_type =
{
    "Windows.Storage.StorageFile", NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL,
    storage_file_statics_reject_iids, ARRAY_SIZE( storage_file_statics_reject_iids ),
    storage_file_statics_faces, ARRAY_SIZE( storage_file_statics_faces ),
};

static inline struct storage_file_statics *impl_from_IActivationFactory_StorageFile( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct storage_file_statics, IActivationFactory_iface );
}

static HRESULT WINAPI storage_file_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct storage_file_statics *impl = impl_from_IActivationFactory_StorageFile( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI storage_file_factory_AddRef( IActivationFactory *iface )
{
    struct storage_file_statics *impl = impl_from_IActivationFactory_StorageFile( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI storage_file_factory_Release( IActivationFactory *iface )
{
    struct storage_file_statics *impl = impl_from_IActivationFactory_StorageFile( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI storage_file_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &storage_file_statics_type, iid_count, iids );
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

/* STORAGE_FACTORY_STUB defined in private.h */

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
};

IActivationFactory *storage_file_factory = &storage_file_statics_obj.IActivationFactory_iface;

void storage_file_object_init( void )
{
    winrt_obj_init_flat_refs( &storage_file_statics_obj.core, &storage_file_statics_type,
                              &storage_file_statics_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &storage_provider_obj.core, &storage_provider_type,
                              &storage_provider_obj.lpVtbl, 1 );
}

