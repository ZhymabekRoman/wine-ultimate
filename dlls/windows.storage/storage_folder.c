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
#include "wine/winrt_tracker_face.h"
#include "objbase.h"

WINE_DEFAULT_DEBUG_CHANNEL(storage);

/* CoreRT's RCW queries {11d3b13a} (Windows.Foundation.IReferenceTracker) on every
 * object it wraps; failing the query makes the projection glue store the raw
 * pointer as a managed reference and the GC then walks into the Wine vtable.
 * Answer it through combase's shared per-object tracker face. */
extern HRESULT WINAPI RoapiGetTrackerFace( void *owner, INT32 type, UINT32 count, void **out );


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
    struct winrt_obj core;

    WCHAR path[STORAGE_MAX_PATH];
    WCHAR name[STORAGE_MAX_PATH];
};

static void WINAPI storage_folder_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct storage_folder, core ) );
}

static const struct winrt_flat_face_entry storage_folder_faces[] =
{
    { &IID_IStorageFolder, offsetof( struct storage_folder, IStorageFolder_iface ) },
    { &IID_IStorageItem, offsetof( struct storage_folder, IStorageItem_iface ) },
    { &IID_IStorageItem2, offsetof( struct storage_folder, IStorageItem2_iface ) },
    { &IID_IStorageFolderQueryOperations_local, offsetof( struct storage_folder, IStorageFolderQueryOperations_iface ) },
};
static const struct winrt_type storage_folder_type =
{
    "Windows.Storage.StorageFolder",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, storage_folder_destroy, NULL, 0,
    storage_folder_faces, ARRAY_SIZE( storage_folder_faces ),
};

/* CoreRT's RCW queries {11d3b13a} on every StorageFolder face; answer it
 * through combase's shared per-object tracker face keyed on the flat base. */
static HRESULT WINAPI storage_folder_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
        return RoapiGetTrackerFace( obj->base, 20, 0, out );
    if (out) *out = NULL;
    return E_NOINTERFACE;
}

static inline struct storage_folder *impl_from_IStorageFolder( IStorageFolder *iface )
{
    return CONTAINING_RECORD( iface, struct storage_folder, IStorageFolder_iface );
}

static inline struct storage_folder *impl_from_IStorageItem2_Folder( IStorageItem2 *iface )
{
    return CONTAINING_RECORD( iface, struct storage_folder, IStorageItem2_iface );
}

static HRESULT WINAPI storage_folder_GetIids( IStorageFolder *iface, ULONG *iid_count, IID **iids );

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
static HRESULT WINAPI storage_item2_folder_GetIids( IStorageItem2 *iface, ULONG *c, IID **i )
{
    struct storage_folder *impl = impl_from_IStorageItem2_Folder( iface );
    return storage_folder_GetIids( &impl->IStorageFolder_iface, c, i );
}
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
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI storage_folder_AddRef( IStorageFolder *iface )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI storage_folder_Release( IStorageFolder *iface )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI storage_folder_GetIids( IStorageFolder *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &storage_folder_type, iid_count, iids );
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
/* IVectorView<StorageFolder> over an owned array of folders. */
struct folder_vector_view
{
    IVectorView_StorageFolder IVectorView_StorageFolder_iface;
    struct winrt_obj core;
    IStorageFolder **items;
    UINT32 count;
};

static void WINAPI folder_view_destroy( struct winrt_obj *obj )
{
    struct folder_vector_view *impl = CONTAINING_RECORD( obj, struct folder_vector_view, core );
    UINT32 i;

    for (i = 0; i < impl->count; ++i) IStorageFolder_Release( impl->items[i] );
    free( impl->items );
    free( impl );
}

static const struct winrt_flat_face_entry folder_view_faces[] =
{
    { &IID_IVectorView_StorageFolder, offsetof( struct folder_vector_view, IVectorView_StorageFolder_iface ) },
};
static const GUID *const folder_view_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type folder_view_type =
{
    "Windows.Foundation.Collections.IVectorView`1<Windows.Storage.StorageFolder>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, folder_view_destroy,
    folder_view_reject_iids, ARRAY_SIZE( folder_view_reject_iids ),
    folder_view_faces, ARRAY_SIZE( folder_view_faces ),
};

static inline struct folder_vector_view *impl_from( IVectorView_StorageFolder *iface )
{
    return CONTAINING_RECORD( iface, struct folder_vector_view, IVectorView_StorageFolder_iface );
}

static HRESULT WINAPI folder_view_QueryInterface( IVectorView_StorageFolder *iface, REFIID iid, void **out )
{
    struct folder_vector_view *impl = impl_from( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI folder_view_AddRef( IVectorView_StorageFolder *iface )
{
    return winrt_obj_addref( &impl_from( iface )->core );
}
static ULONG WINAPI folder_view_Release( IVectorView_StorageFolder *iface )
{
    return winrt_obj_release( &impl_from( iface )->core );
}
static HRESULT WINAPI folder_view_GetIids( IVectorView_StorageFolder *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &folder_view_type, iid_count, iids );
}
static HRESULT WINAPI folder_view_GetRuntimeClassName( IVectorView_StorageFolder *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.Foundation.Collections.IVectorView`1<Windows.Storage.StorageFolder>";
    if (!class_name) return E_POINTER;
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, class_name );
}
static HRESULT WINAPI folder_view_GetTrustLevel( IVectorView_StorageFolder *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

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
    winrt_obj_init_flat( &impl->core, &folder_view_type, &impl->IVectorView_StorageFolder_iface );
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
    return storage_file_query_result_create( &folder->IStorageFolder_iface, out );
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
    winrt_obj_init_flat( &impl->core, &storage_folder_type, &impl->IStorageFolder_iface );
    impl->core.tracker_face = storage_folder_tracker_face;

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
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry storage_folder_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct storage_folder_statics, IActivationFactory_iface ) },
    { &IID_IStorageFolderStatics, offsetof( struct storage_folder_statics, IStorageFolderStatics_iface ) },
    { &IID_IStorageFolder, offsetof( struct storage_folder_statics, IStorageFolder_iface ) },
};
static const GUID *const storage_folder_statics_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type storage_folder_statics_type =
{
    "Windows.Storage.StorageFolder", NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL,
    storage_folder_statics_reject_iids, ARRAY_SIZE( storage_folder_statics_reject_iids ),
    storage_folder_statics_faces, ARRAY_SIZE( storage_folder_statics_faces ),
};

static inline struct storage_folder_statics *impl_from_IActivationFactory_StorageFolder( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct storage_folder_statics, IActivationFactory_iface );
}

static HRESULT WINAPI storage_folder_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct storage_folder_statics *impl = impl_from_IActivationFactory_StorageFolder( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI storage_folder_factory_AddRef( IActivationFactory *iface )
{
    struct storage_folder_statics *impl = impl_from_IActivationFactory_StorageFolder( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI storage_folder_factory_Release( IActivationFactory *iface )
{
    struct storage_folder_statics *impl = impl_from_IActivationFactory_StorageFolder( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI storage_folder_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &storage_folder_statics_type, iid_count, iids );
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
};

IActivationFactory *storage_folder_factory = &storage_folder_statics_obj.IActivationFactory_iface;

void storage_folder_object_init( void )
{
    winrt_obj_init_flat_refs( &storage_folder_statics_obj.core, &storage_folder_statics_type,
                              &storage_folder_statics_obj.IActivationFactory_iface, 1 );
}

