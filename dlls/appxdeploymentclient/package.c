/* WinRT Windows.Management.Deployment.PackageManager Implementation
 *
 * Copyright (C) 2023 Mohamad Al-Jaf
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


#include "appx_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(appx);

static const GUID IID_IPackage4_local =
    { 0x65aed1ae, 0xb95b, 0x450c, {0x88,0x2b,0x62,0x55,0x18,0x7f,0x39,0x7e} };

static inline struct package *impl_from_IPackage( IPackage *iface )
{
    return CONTAINING_RECORD( iface, struct package, IPackage_iface );
}

static inline struct package *impl_from_IPackageId( IPackageId *iface )
{
    return CONTAINING_RECORD( iface, struct package, IPackageId_iface );
}

static HRESULT WINAPI package_QueryInterface( IPackage *iface, REFIID iid, void **out )
{
    struct package *impl = impl_from_IPackage( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IPackage ))
    {
        *out = &impl->IPackage_iface;
    }
    else if (IsEqualGUID( iid, &IID_IPackage2 ))
    {
        *out = &impl->IPackage2_iface;
    }
    else if (IsEqualGUID( iid, &IID_IPackage3 ))
    {
        *out = &impl->IPackage3_iface;
    }
    else if (IsEqualGUID( iid, &IID_IPackage4_local ))
    {
        *out = &impl->IPackage4_vtbl;
    }
    else if (IsEqualGUID( iid, &IID_IPackageId ))
    {
        *out = &impl->IPackageId_iface;
    }
    else if (IsEqualGUID( iid, &IID_IStorageFolder ))
    {
        *out = &impl->IStorageFolder_iface;
    }
    else if (IsEqualGUID( iid, &IID_IStorageItem ))
    {
        *out = &impl->IStorageItem_iface;
    }
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    IInspectable_AddRef( *out );
    return S_OK;
}

static ULONG WINAPI package_AddRef( IPackage *iface )
{
    struct package *impl = impl_from_IPackage( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI package_Release( IPackage *iface )
{
    struct package *impl = impl_from_IPackage( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI package_GetIids( IPackage *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_GetRuntimeClassName( IPackage *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.ApplicationModel.Package";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI package_GetTrustLevel( IPackage *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_get_Id( IPackage *iface, IPackageId **value )
{
    struct package *impl = impl_from_IPackage( iface );

    *value = &impl->IPackageId_iface;
    IPackageId_AddRef( *value );
    return S_OK;
}

static const struct IStorageFolderVtbl package_folder_vtbl;
static const struct IStorageItemVtbl package_item_vtbl;

struct package_folder
{
    IStorageFolder IStorageFolder_iface;
    IStorageItem IStorageItem_iface;
    LONG ref;
    WCHAR full_name[PACKAGE_FULL_NAME_MAX_LENGTH + 1];
    WCHAR path[MAX_PATH];
};

static inline struct package_folder *folder_from_IStorageFolder( IStorageFolder *iface )
{
    return CONTAINING_RECORD( iface, struct package_folder, IStorageFolder_iface );
}

static inline struct package_folder *folder_from_IStorageItem( IStorageItem *iface )
{
    return CONTAINING_RECORD( iface, struct package_folder, IStorageItem_iface );
}

static HRESULT WINAPI package_get_InstalledLocation( IPackage *iface, IStorageFolder **value )
{
    struct package *impl = impl_from_IPackage( iface );
    struct package_folder *folder;

    if (!value) return E_INVALIDARG;
    if (!(folder = calloc( 1, sizeof(*folder) ))) return E_OUTOFMEMORY;
    folder->IStorageFolder_iface.lpVtbl = &package_folder_vtbl;
    folder->IStorageItem_iface.lpVtbl = &package_item_vtbl;
    folder->ref = 1;
    lstrcpynW( folder->full_name, impl->rec.full_name, ARRAY_SIZE(folder->full_name) );
    lstrcpynW( folder->path, impl->rec.path, ARRAY_SIZE(folder->path) );
    *value = &folder->IStorageFolder_iface;
    return S_OK;
}

static HRESULT WINAPI package_get_IsFramework( IPackage *iface, boolean *value )
{
    struct package *impl = impl_from_IPackage( iface );

    *value = impl->rec.framework;
    return S_OK;
}


static HRESULT WINAPI package_get_Dependencies( IPackage *iface, IVectorView_Package **value )
{
    struct package *impl = impl_from_IPackage( iface );
    struct package *items[MAX_RECORDS];
    ULONG count;
    HRESULT hr;

    if (!value) return E_INVALIDARG;

    count = depgraph_read_dependencies( impl->rec.full_name, items, MAX_RECORDS );
    hr = create_package_vectorview( items, count, value );
    for (ULONG i = 0; i < count; i++) IPackage_Release( &items[i]->IPackage_iface );
    return hr;
}

static const struct IPackageVtbl package_vtbl =
{
    package_QueryInterface,
    package_AddRef,
    package_Release,
    /* IInspectable methods */
    package_GetIids,
    package_GetRuntimeClassName,
    package_GetTrustLevel,
    /* IPackage methods */
    package_get_Id,
    package_get_InstalledLocation,
    package_get_IsFramework,
    package_get_Dependencies,
};

/* IPackageId: every field is a read of the record the row was created from. */

static HRESULT WINAPI packageid_QueryInterface( IPackageId *iface, REFIID iid, void **out )
{
    struct package *impl = impl_from_IPackageId( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IPackageId ))
    {
        *out = &impl->IPackageId_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI packageid_AddRef( IPackageId *iface )
{
    struct package *impl = impl_from_IPackageId( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI packageid_Release( IPackageId *iface )
{
    struct package *impl = impl_from_IPackageId( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI packageid_GetIids( IPackageId *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI packageid_GetRuntimeClassName( IPackageId *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.ApplicationModel.PackageId";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI packageid_GetTrustLevel( IPackageId *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT packageid_str( struct package *impl, const WCHAR *value, HSTRING *str )
{
    if (!value || !value[0])
    {
        *str = NULL;
        return S_OK;
    }
    return WindowsCreateString( value, lstrlenW( value ), str );
}

static HRESULT WINAPI packageid_get_Name( IPackageId *iface, HSTRING *value )
{
    struct package *impl = impl_from_IPackageId( iface );
    WCHAR name[256];

    split_full_name( impl->rec.full_name, name, ARRAY_SIZE(name), NULL, NULL, NULL, 0 );
    return packageid_str( impl, name, value );
}

static HRESULT WINAPI packageid_get_Version( IPackageId *iface, PackageVersion *value )
{
    struct package *impl = impl_from_IPackageId( iface );

    split_full_name( impl->rec.full_name, NULL, 0, value, NULL, NULL, 0 );
    return S_OK;
}

static HRESULT WINAPI packageid_get_Architecture( IPackageId *iface, ProcessorArchitecture *value )
{
    struct package *impl = impl_from_IPackageId( iface );

    split_full_name( impl->rec.full_name, NULL, 0, NULL, value, NULL, 0 );
    return S_OK;
}

static HRESULT WINAPI packageid_get_ResourceId( IPackageId *iface, HSTRING *value )
{
    *value = NULL;
    return S_OK;
}

static HRESULT WINAPI packageid_get_Publisher( IPackageId *iface, HSTRING *value )
{
    struct package *impl = impl_from_IPackageId( iface );
    WCHAR publisher[256];

    split_full_name( impl->rec.full_name, NULL, 0, NULL, NULL, publisher, ARRAY_SIZE(publisher) );
    return packageid_str( impl, publisher, value );
}

static HRESULT WINAPI packageid_get_PublisherId( IPackageId *iface, HSTRING *value )
{
    /* the registration plane knows the full name's publisher token, which is
     * what PublisherId reports for these packages */
    return packageid_get_Publisher( iface, value );
}

static HRESULT WINAPI packageid_get_FullName( IPackageId *iface, HSTRING *value )
{
    struct package *impl = impl_from_IPackageId( iface );

    return packageid_str( impl, impl->rec.full_name, value );
}

static HRESULT WINAPI packageid_get_FamilyName( IPackageId *iface, HSTRING *value )
{
    struct package *impl = impl_from_IPackageId( iface );

    return packageid_str( impl, impl->rec.family_name, value );
}

static const struct IPackageIdVtbl packageid_vtbl =
{
    packageid_QueryInterface,
    packageid_AddRef,
    packageid_Release,
    /* IInspectable methods */
    packageid_GetIids,
    packageid_GetRuntimeClassName,
    packageid_GetTrustLevel,
    /* IPackageId methods */
    packageid_get_Name,
    packageid_get_Version,
    packageid_get_Architecture,
    packageid_get_ResourceId,
    packageid_get_Publisher,
    packageid_get_PublisherId,
    packageid_get_FullName,
    packageid_get_FamilyName,
};

/* InstalledLocation's folder: the item face carries the path, the folder face
 * is the handle a caller digs into with the async methods (unimplemented). */

#define DEFINE_PACKAGE_QI( name, iface_type, member )                                                 \
    static HRESULT WINAPI name##_QueryInterface( iface_type *iface, REFIID iid, void **out )          \
    {                                                                                                 \
        struct package *impl = CONTAINING_RECORD( iface, struct package, member );                    \
        return package_QueryInterface( &impl->IPackage_iface, iid, out );                             \
    }                                                                                                 \
    static ULONG WINAPI name##_AddRef( iface_type *iface )                                            \
    {                                                                                                 \
        struct package *impl = CONTAINING_RECORD( iface, struct package, member );                    \
        return InterlockedIncrement( &impl->ref );                                                    \
    }                                                                                                 \
    static ULONG WINAPI name##_Release( iface_type *iface )                                           \
    {                                                                                                 \
        struct package *impl = CONTAINING_RECORD( iface, struct package, member );                    \
        ULONG ref = InterlockedDecrement( &impl->ref );                                               \
        if (!ref) free( impl );                                                                       \
        return ref;                                                                                   \
    }

static HRESULT WINAPI package_folder_QueryInterface( IStorageFolder *iface, REFIID iid, void **out )
{
    struct package_folder *impl = folder_from_IStorageFolder( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IStorageFolder ))
    {
        *out = &impl->IStorageFolder_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IStorageItem ))
    {
        *out = &impl->IStorageItem_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_folder_AddRef( IStorageFolder *iface )
{
    struct package_folder *impl = folder_from_IStorageFolder( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI package_folder_Release( IStorageFolder *iface )
{
    struct package_folder *impl = folder_from_IStorageFolder( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI package_item_QueryInterface( IStorageItem *iface, REFIID iid, void **out )
{
    struct package_folder *impl = folder_from_IStorageItem( iface );
    return package_folder_QueryInterface( &impl->IStorageFolder_iface, iid, out );
}

static ULONG WINAPI package_item_AddRef( IStorageItem *iface )
{
    struct package_folder *impl = folder_from_IStorageItem( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI package_item_Release( IStorageItem *iface )
{
    struct package_folder *impl = folder_from_IStorageItem( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI package_folder_GetIids( IStorageFolder *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_folder_GetRuntimeClassName( IStorageFolder *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Storage.StorageFolder";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI package_folder_GetTrustLevel( IStorageFolder *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

#define FOLDER_METHODS( pfx ) \
    static HRESULT WINAPI pfx##_CreateFileAsyncOverloadDefaultOptions( IStorageFolder *iface, HSTRING name, \
            IAsyncOperation_StorageFile **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_CreateFileAsync( IStorageFolder *iface, HSTRING name, \
            CreationCollisionOption option, IAsyncOperation_StorageFile **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_CreateFolderAsyncOverloadDefaultOptions( IStorageFolder *iface, HSTRING name, \
            IAsyncOperation_StorageFolder **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_CreateFolderAsync( IStorageFolder *iface, HSTRING name, \
            CreationCollisionOption option, IAsyncOperation_StorageFolder **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_GetFileAsync( IStorageFolder *iface, HSTRING name, \
            IAsyncOperation_StorageFile **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_GetFolderAsync( IStorageFolder *iface, HSTRING name, \
            IAsyncOperation_StorageFolder **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_GetItemAsync( IStorageFolder *iface, HSTRING name, \
            IAsyncOperation_IStorageItem **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_GetFilesAsyncOverloadDefaultOptionsStartAndCount( IStorageFolder *iface, \
            IAsyncOperation_IVectorView_StorageFile **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_GetFoldersAsyncOverloadDefaultOptionsStartAndCount( IStorageFolder *iface, \
            IAsyncOperation_IVectorView_StorageFolder **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_GetItemsAsyncOverloadDefaultStartAndCount( IStorageFolder *iface, \
            IAsyncOperation_IVectorView_IStorageItem **operation ) { return E_NOTIMPL; }

FOLDER_METHODS( package_folder )

static const struct IStorageFolderVtbl package_folder_vtbl =
{
    package_folder_QueryInterface,
    package_folder_AddRef,
    package_folder_Release,
    package_folder_GetIids,
    package_folder_GetRuntimeClassName,
    package_folder_GetTrustLevel,
    package_folder_CreateFileAsyncOverloadDefaultOptions,
    package_folder_CreateFileAsync,
    package_folder_CreateFolderAsyncOverloadDefaultOptions,
    package_folder_CreateFolderAsync,
    package_folder_GetFileAsync,
    package_folder_GetFolderAsync,
    package_folder_GetItemAsync,
    package_folder_GetFilesAsyncOverloadDefaultOptionsStartAndCount,
    package_folder_GetFoldersAsyncOverloadDefaultOptionsStartAndCount,
    package_folder_GetItemsAsyncOverloadDefaultStartAndCount,
};

static HRESULT WINAPI package_item_GetIids( IStorageItem *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_item_GetRuntimeClassName( IStorageItem *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Storage.StorageFolder";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI package_item_GetTrustLevel( IStorageItem *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_item_RenameAsyncOverloadDefaultOptions( IStorageItem *iface, HSTRING name,
        IAsyncAction **operation ) { return E_NOTIMPL; }
static HRESULT WINAPI package_item_RenameAsync( IStorageItem *iface, HSTRING name, NameCollisionOption option,
        IAsyncAction **operation ) { return E_NOTIMPL; }
static HRESULT WINAPI package_item_DeleteAsyncOverloadDefaultOptions( IStorageItem *iface,
        IAsyncAction **operation ) { return E_NOTIMPL; }
static HRESULT WINAPI package_item_DeleteAsync( IStorageItem *iface, StorageDeleteOption option,
        IAsyncAction **operation ) { return E_NOTIMPL; }
static HRESULT WINAPI package_item_GetBasicPropertiesAsync( IStorageItem *iface,
        IAsyncOperation_BasicProperties **operation ) { return E_NOTIMPL; }

static HRESULT WINAPI package_item_get_Name( IStorageItem *iface, HSTRING *value )
{
    struct package_folder *impl = folder_from_IStorageItem( iface );
    WCHAR name[256];

    split_full_name( impl->full_name, name, ARRAY_SIZE(name), NULL, NULL, NULL, 0 );
    return WindowsCreateString( name, lstrlenW( name ), value );
}

static HRESULT WINAPI package_item_get_Path( IStorageItem *iface, HSTRING *value )
{
    struct package_folder *impl = folder_from_IStorageItem( iface );

    if (!impl->path[0])
    {
        *value = NULL;
        return S_OK;
    }
    return WindowsCreateString( impl->path, lstrlenW( impl->path ), value );
}

static HRESULT WINAPI package_item_get_Attributes( IStorageItem *iface, FileAttributes *value )
{
    *value = FileAttributes_Normal;
    return S_OK;
}

static HRESULT WINAPI package_item_get_DateCreated( IStorageItem *iface, DateTime *value )
{
    memset( value, 0, sizeof(*value) );
    return S_OK;
}

static HRESULT WINAPI package_item_IsOfType( IStorageItem *iface, StorageItemTypes type, boolean *value )
{
    *value = type == StorageItemTypes_Folder;
    return S_OK;
}

static const struct IStorageItemVtbl package_item_vtbl =
{
    package_item_QueryInterface,
    package_item_AddRef,
    package_item_Release,
    package_item_GetIids,
    package_item_GetRuntimeClassName,
    package_item_GetTrustLevel,
    package_item_RenameAsyncOverloadDefaultOptions,
    package_item_RenameAsync,
    package_item_DeleteAsyncOverloadDefaultOptions,
    package_item_DeleteAsync,
    package_item_GetBasicPropertiesAsync,
    package_item_get_Name,
    package_item_get_Path,
    package_item_get_Attributes,
    package_item_get_DateCreated,
    package_item_IsOfType,
};

/* --- AppDisplayInfo, AppListEntry, IVectorView<AppListEntry>, IAsyncOperation<boolean> --- */

static const GUID IID_IAppDisplayInfo_local =
    { 0x1aeb1103, 0xe4d4, 0x41aa, { 0xa4, 0xf6, 0xc4, 0xa2, 0x76, 0xe7, 0x9e, 0xac } };
static const GUID IID_IAppListEntry_local =
    { 0xef00f07f, 0x2108, 0x490a, { 0x87, 0x7a, 0x8a, 0x9f, 0x17, 0xc2, 0x5f, 0xad } };
static const GUID IID_IAppListEntry2_local =
    { 0xd0a618ad, 0xbf35, 0x42ac, { 0xac, 0x06, 0x86, 0xee, 0xeb, 0x41, 0xd0, 0x4b } };
static const GUID IID_IAppListEntry3_local =
    { 0x6099f28d, 0xfc32, 0x470a, { 0xbc, 0x69, 0x4b, 0x06, 0x1a, 0x76, 0xef, 0x2e } };
static const GUID IID_IVectorView_AppListEntry_local =
    { 0x920c8b92, 0xd5ef, 0x5899, { 0x87, 0x76, 0x2a, 0xd9, 0x7a, 0xca, 0x6e, 0x1d } };
static const GUID IID_IIterable_AppListEntry_local =
    { 0x86f4d4ef, 0xd8fd, 0x5fb5, { 0x80, 0x7c, 0x72, 0xda, 0x8f, 0xc9, 0xe5, 0x44 } };
static const GUID IID_IIterator_AppListEntry_local =
    { 0xb93e2028, 0x50bc, 0x599e, { 0xb3, 0xd9, 0x42, 0x7b, 0x61, 0xd2, 0x6c, 0x01 } };
static const GUID IID_IAsyncOperation_AppListEntry_local =
    { 0xd3bcf8a0, 0x3538, 0x5dae, { 0x98, 0xd7, 0x1f, 0x2a, 0xb8, 0x8c, 0x3f, 0x01 } };
static const GUID IID_IAsyncOperation_boolean_local =
    { 0xcdb5efb3, 0x5788, 0x509d, { 0x9b, 0xe1, 0x71, 0xcc, 0xb8, 0xa3, 0x36, 0x2a } };

struct bool_async_op
{
    const void *vtbl_op;
    const void *vtbl_info;
    LONG ref;
    IUnknown *handler;
    boolean result;
};

static HRESULT WINAPI bool_op_QI( void *iface, REFIID iid, void **out )
{
    struct bool_async_op *impl = CONTAINING_RECORD( iface, struct bool_async_op, vtbl_op );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IAsyncOperation_boolean_local ))
    {
        *out = &impl->vtbl_op;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAsyncInfo ))
    {
        *out = &impl->vtbl_info;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI bool_op_AddRef( void *iface )
{
    return InterlockedIncrement( &CONTAINING_RECORD( iface, struct bool_async_op, vtbl_op )->ref );
}
static ULONG WINAPI bool_op_Release( void *iface )
{
    struct bool_async_op *impl = CONTAINING_RECORD( iface, struct bool_async_op, vtbl_op );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        if (impl->handler) IUnknown_Release( impl->handler );
        free( impl );
    }
    return ref;
}
static HRESULT WINAPI bool_op_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI bool_op_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.IAsyncOperation`1<Boolean>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI bool_op_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI bool_op_put_Completed( void *iface, void *handler )
{
    struct bool_async_op *impl = CONTAINING_RECORD( iface, struct bool_async_op, vtbl_op );
    if (impl->handler) IUnknown_Release( impl->handler );
    impl->handler = (IUnknown *)handler;
    if (handler)
    {
        void **vtbl = *(void ***)handler;
        HRESULT (STDMETHODCALLTYPE *invoke)( void *, void *, AsyncStatus ) = (void *)vtbl[3];
        IUnknown_AddRef( impl->handler );
        if (invoke) invoke( handler, iface, Completed );
    }
    return S_OK;
}
static HRESULT WINAPI bool_op_get_Completed( void *iface, void **handler )
{
    struct bool_async_op *impl = CONTAINING_RECORD( iface, struct bool_async_op, vtbl_op );
    if (!handler) return E_POINTER;
    *handler = impl->handler;
    if (*handler) IUnknown_AddRef( impl->handler );
    return S_OK;
}
static HRESULT WINAPI bool_op_GetResults( void *iface, boolean *res )
{
    struct bool_async_op *impl = CONTAINING_RECORD( iface, struct bool_async_op, vtbl_op );
    if (!res) return E_INVALIDARG;
    *res = impl->result;
    return S_OK;
}
static HRESULT WINAPI bool_info_QI( void *iface, REFIID iid, void **out )
{
    return bool_op_QI( &CONTAINING_RECORD( iface, struct bool_async_op, vtbl_info )->vtbl_op, iid, out );
}
static ULONG WINAPI bool_info_AddRef( void *iface )
{
    return bool_op_AddRef( &CONTAINING_RECORD( iface, struct bool_async_op, vtbl_info )->vtbl_op );
}
static ULONG WINAPI bool_info_Release( void *iface )
{
    return bool_op_Release( &CONTAINING_RECORD( iface, struct bool_async_op, vtbl_info )->vtbl_op );
}
static HRESULT WINAPI bool_info_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI bool_info_get_Status( void *iface, AsyncStatus *st ) { if (st) *st = Completed; return S_OK; }
static HRESULT WINAPI bool_info_get_ErrorCode( void *iface, HRESULT *code ) { if (code) *code = S_OK; return S_OK; }
static HRESULT WINAPI bool_info_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI bool_info_Close( void *iface ) { return S_OK; }
static const void *bool_op_vtbl[] =
{
    bool_op_QI, bool_op_AddRef, bool_op_Release,
    bool_op_GetIids, bool_op_GetRuntimeClassName, bool_op_GetTrustLevel,
    bool_op_put_Completed, bool_op_get_Completed, bool_op_GetResults,
};
static const void *bool_info_vtbl[] =
{
    bool_info_QI, bool_info_AddRef, bool_info_Release,
    bool_op_GetIids, bool_op_GetRuntimeClassName, bool_op_GetTrustLevel,
    bool_info_get_Id, bool_info_get_Status, bool_info_get_ErrorCode,
    bool_info_Cancel, bool_info_Close,
};

struct app_display_info
{
    const void *vtbl;
    LONG ref;
    WCHAR display_name[256];
    WCHAR description[512];
};

static HRESULT WINAPI display_info_QI( void *iface, REFIID iid, void **out )
{
    struct app_display_info *impl = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IAppDisplayInfo_local ))
    {
        *out = &impl->vtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI display_info_AddRef( void *iface )
{
    return InterlockedIncrement( &((struct app_display_info *)iface)->ref );
}
static ULONG WINAPI display_info_Release( void *iface )
{
    struct app_display_info *impl = iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}
static HRESULT WINAPI display_info_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI display_info_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.ApplicationModel.AppDisplayInfo";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI display_info_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI display_info_get_DisplayName( void *iface, HSTRING *value )
{
    struct app_display_info *impl = iface;
    if (!value) return E_INVALIDARG;
    return WindowsCreateString( impl->display_name, lstrlenW( impl->display_name ), value );
}
static HRESULT WINAPI display_info_get_Description( void *iface, HSTRING *value )
{
    struct app_display_info *impl = iface;
    if (!value) return E_INVALIDARG;
    return WindowsCreateString( impl->description, lstrlenW( impl->description ), value );
}
static HRESULT WINAPI display_info_GetLogo( void *iface, double w, double h, void **value )
{
    if (value) *value = NULL;
    return S_OK;
}
static const void *app_display_info_vtbl[] =
{
    display_info_QI, display_info_AddRef, display_info_Release,
    display_info_GetIids, display_info_GetRuntimeClassName, display_info_GetTrustLevel,
    display_info_get_DisplayName, display_info_get_Description, display_info_GetLogo,
};

struct app_list_entry
{
    const void *vtbl1;
    const void *vtbl2;
    const void *vtbl3;
    LONG ref;
    BOOL hidden;
    WCHAR install_path[MAX_PATH];
    WCHAR executable[MAX_PATH];
    WCHAR app_id[128];
    WCHAR aumid[256];
    WCHAR display_name[256];
    WCHAR description[512];
};

static inline struct app_list_entry *entry_from_vtbl1( void *iface )
{
    return (struct app_list_entry *)iface;
}

static HRESULT WINAPI entry_QI( void *iface, REFIID iid, void **out )
{
    struct app_list_entry *impl = entry_from_vtbl1( iface );
    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IAppListEntry_local ))
    {
        *out = &impl->vtbl1;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAppListEntry2_local ))
    {
        *out = &impl->vtbl2;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAppListEntry3_local ))
    {
        *out = &impl->vtbl3;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI entry_AddRef( void *iface )
{
    return InterlockedIncrement( &entry_from_vtbl1( iface )->ref );
}
static ULONG WINAPI entry_Release( void *iface )
{
    struct app_list_entry *impl = entry_from_vtbl1( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}
static HRESULT WINAPI entry_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI entry_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.ApplicationModel.Core.AppListEntry";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI entry_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI entry_get_DisplayInfo( void *iface, void **value )
{
    struct app_list_entry *impl = entry_from_vtbl1( iface );
    struct app_display_info *info;
    if (!value) return E_INVALIDARG;
    if (!(info = calloc( 1, sizeof(*info) ))) return E_OUTOFMEMORY;
    info->vtbl = app_display_info_vtbl;
    info->ref = 1;
    lstrcpynW( info->display_name, impl->display_name, ARRAY_SIZE(info->display_name) );
    lstrcpynW( info->description, impl->description, ARRAY_SIZE(info->description) );
    *value = &info->vtbl;
    return S_OK;
}
static HRESULT WINAPI entry_LaunchAsync( void *iface, void **operation )
{
    struct app_list_entry *impl = entry_from_vtbl1( iface );
    struct bool_async_op *op;
    WCHAR exe_path[MAX_PATH * 2];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    BOOL ok = FALSE;

    TRACE( "iface %p, install=%s, exe=%s\n", iface, debugstr_w(impl->install_path), debugstr_w(impl->executable) );
    if (!operation) return E_INVALIDARG;
    if (!(op = calloc( 1, sizeof(*op) ))) return E_OUTOFMEMORY;
    op->vtbl_op = bool_op_vtbl;
    op->vtbl_info = bool_info_vtbl;
    op->ref = 1;

    if (impl->install_path[0] && impl->executable[0])
    {
        if (impl->executable[0] && impl->executable[1] == L':')
            lstrcpynW( exe_path, impl->executable, ARRAY_SIZE(exe_path) );
        else
            swprintf( exe_path, ARRAY_SIZE(exe_path), L"%s\\%s", impl->install_path, impl->executable );
        memset( &si, 0, sizeof(si) );
        si.cb = sizeof(si);
        memset( &pi, 0, sizeof(pi) );
        if (CreateProcessW( exe_path, NULL, NULL, NULL, FALSE, 0, NULL, impl->install_path, &si, &pi ))
        {
            TRACE( "Launched pid=%lu exe=%s\n", pi.dwProcessId, debugstr_w(exe_path) );
            CloseHandle( pi.hThread );
            CloseHandle( pi.hProcess );
            ok = TRUE;
        }
        else
        {
            WARN( "CreateProcessW(%s) failed err=%lu\n", debugstr_w(exe_path), GetLastError() );
        }
    }
    op->result = ok;
    *operation = &op->vtbl_op;
    return S_OK;
}
static HRESULT WINAPI entry2_QI( void *iface, REFIID iid, void **out )
{
    struct app_list_entry *impl = CONTAINING_RECORD( iface, struct app_list_entry, vtbl2 );
    return entry_QI( &impl->vtbl1, iid, out );
}
static ULONG WINAPI entry2_AddRef( void *iface )
{
    return entry_AddRef( &CONTAINING_RECORD( iface, struct app_list_entry, vtbl2 )->vtbl1 );
}
static ULONG WINAPI entry2_Release( void *iface )
{
    return entry_Release( &CONTAINING_RECORD( iface, struct app_list_entry, vtbl2 )->vtbl1 );
}
static HRESULT WINAPI entry2_get_AppUserModelId( void *iface, HSTRING *value )
{
    struct app_list_entry *impl = CONTAINING_RECORD( iface, struct app_list_entry, vtbl2 );
    if (!value) return E_INVALIDARG;
    return WindowsCreateString( impl->aumid, lstrlenW( impl->aumid ), value );
}
static HRESULT WINAPI entry3_QI( void *iface, REFIID iid, void **out )
{
    struct app_list_entry *impl = CONTAINING_RECORD( iface, struct app_list_entry, vtbl3 );
    return entry_QI( &impl->vtbl1, iid, out );
}
static ULONG WINAPI entry3_AddRef( void *iface )
{
    return entry_AddRef( &CONTAINING_RECORD( iface, struct app_list_entry, vtbl3 )->vtbl1 );
}
static ULONG WINAPI entry3_Release( void *iface )
{
    return entry_Release( &CONTAINING_RECORD( iface, struct app_list_entry, vtbl3 )->vtbl1 );
}
static HRESULT WINAPI entry3_LaunchForUserAsync( void *iface, void *user, void **operation )
{
    struct app_list_entry *impl = CONTAINING_RECORD( iface, struct app_list_entry, vtbl3 );
    (void)user;
    return entry_LaunchAsync( &impl->vtbl1, operation );
}
static const void *app_list_entry_vtbl1[] =
{
    entry_QI, entry_AddRef, entry_Release,
    entry_GetIids, entry_GetRuntimeClassName, entry_GetTrustLevel,
    entry_get_DisplayInfo, entry_LaunchAsync,
};
static const void *app_list_entry_vtbl2[] =
{
    entry2_QI, entry2_AddRef, entry2_Release,
    entry_GetIids, entry_GetRuntimeClassName, entry_GetTrustLevel,
    entry2_get_AppUserModelId,
};
static const void *app_list_entry_vtbl3[] =
{
    entry3_QI, entry3_AddRef, entry3_Release,
    entry_GetIids, entry_GetRuntimeClassName, entry_GetTrustLevel,
    entry3_LaunchForUserAsync,
};

struct applist_vector_view
{
    const void *vtbl_vv;
    const void *vtbl_it;
    LONG ref;
    ULONG count;
    struct app_list_entry *items[16];
};
struct applist_iterator
{
    const void *vtbl;
    LONG ref;
    struct applist_vector_view *coll;
    ULONG pos;
};

static HRESULT WINAPI applist_vv_QI( void *iface, REFIID iid, void **out )
{
    struct applist_vector_view *impl = iface;
    TRACE( "iface %p, iid %s, count=%lu, out %p.\n", iface, debugstr_guid( iid ), impl->count, out );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IVectorView_AppListEntry_local ))
    {
        *out = &impl->vtbl_vv;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IIterable_AppListEntry_local ))
    {
        *out = &impl->vtbl_it;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI applist_vv_AddRef( void *iface )
{
    return InterlockedIncrement( &((struct applist_vector_view *)iface)->ref );
}
static ULONG WINAPI applist_vv_Release( void *iface )
{
    struct applist_vector_view *impl = iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        for (ULONG i = 0; i < impl->count; i++) entry_Release( &impl->items[i]->vtbl1 );
        free( impl );
    }
    return ref;
}
static HRESULT WINAPI applist_vv_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI applist_vv_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.Collections.IVectorView`1<Windows.ApplicationModel.Core.AppListEntry>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI applist_vv_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI applist_vv_GetAt( void *iface, ULONG idx, void **item )
{
    struct applist_vector_view *impl = iface;
    if (!item) return E_INVALIDARG;
    if (idx >= impl->count) { *item = NULL; return E_BOUNDS; }
    *item = &impl->items[idx]->vtbl1;
    entry_AddRef( *item );
    return S_OK;
}
static HRESULT WINAPI applist_vv_get_Size( void *iface, ULONG *size )
{
    struct applist_vector_view *impl = iface;
    if (!size) return E_INVALIDARG;
    *size = impl->count;
    return S_OK;
}
static HRESULT WINAPI applist_vv_IndexOf( void *iface, void *val, ULONG *idx, boolean *found )
{
    struct applist_vector_view *impl = iface;
    if (idx) *idx = 0;
    if (found) *found = FALSE;
    for (ULONG i = 0; i < impl->count; i++)
    {
        if (&impl->items[i]->vtbl1 == val)
        {
            if (idx) *idx = i;
            if (found) *found = TRUE;
            return S_OK;
        }
    }
    return S_OK;
}
static HRESULT WINAPI applist_vv_GetMany( void *iface, ULONG start, ULONG cap, void **items, ULONG *actual )
{
    struct applist_vector_view *impl = iface;
    ULONG n = 0;
    if (!actual) return E_INVALIDARG;
    while (start + n < impl->count && n < cap)
    {
        items[n] = &impl->items[start + n]->vtbl1;
        entry_AddRef( items[n] );
        n++;
    }
    *actual = n;
    return S_OK;
}
static HRESULT WINAPI applist_it_QI( void *iface, REFIID iid, void **out )
{
    struct applist_vector_view *impl = CONTAINING_RECORD( iface, struct applist_vector_view, vtbl_it );
    return applist_vv_QI( &impl->vtbl_vv, iid, out );
}
static ULONG WINAPI applist_it_AddRef( void *iface )
{
    return applist_vv_AddRef( &CONTAINING_RECORD( iface, struct applist_vector_view, vtbl_it )->vtbl_vv );
}
static ULONG WINAPI applist_it_Release( void *iface )
{
    return applist_vv_Release( &CONTAINING_RECORD( iface, struct applist_vector_view, vtbl_it )->vtbl_vv );
}
static const void *applist_iter_vtbl[];
static HRESULT WINAPI applist_it_First( void *iface, void **iter )
{
    struct applist_vector_view *impl = CONTAINING_RECORD( iface, struct applist_vector_view, vtbl_it );
    struct applist_iterator *it;
    if (!iter) return E_INVALIDARG;
    if (!(it = calloc( 1, sizeof(*it) ))) return E_OUTOFMEMORY;
    it->vtbl = applist_iter_vtbl;
    it->ref = 1;
    it->coll = impl;
    applist_vv_AddRef( &impl->vtbl_vv );
    *iter = &it->vtbl;
    return S_OK;
}
static HRESULT WINAPI applist_iter_QI( void *iface, REFIID iid, void **out )
{
    struct applist_iterator *it = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IIterator_AppListEntry_local ))
    {
        *out = &it->vtbl;
        InterlockedIncrement( &it->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI applist_iter_AddRef( void *iface ) { return InterlockedIncrement( &((struct applist_iterator *)iface)->ref ); }
static ULONG WINAPI applist_iter_Release( void *iface )
{
    struct applist_iterator *it = iface;
    ULONG ref = InterlockedDecrement( &it->ref );
    if (!ref) { applist_vv_Release( &it->coll->vtbl_vv ); free( it ); }
    return ref;
}
static HRESULT WINAPI applist_iter_get_Current( void *iface, void **item )
{
    struct applist_iterator *it = iface;
    return applist_vv_GetAt( &it->coll->vtbl_vv, it->pos, item );
}
static HRESULT WINAPI applist_iter_get_HasCurrent( void *iface, boolean *has )
{
    struct applist_iterator *it = iface;
    if (!has) return E_INVALIDARG;
    *has = it->pos < it->coll->count;
    return S_OK;
}
static HRESULT WINAPI applist_iter_MoveNext( void *iface, boolean *has )
{
    struct applist_iterator *it = iface;
    if (it->pos < it->coll->count) it->pos++;
    if (has) *has = it->pos < it->coll->count;
    return S_OK;
}
static HRESULT WINAPI applist_iter_GetMany( void *iface, ULONG cap, void **items, ULONG *actual )
{
    struct applist_iterator *it = iface;
    HRESULT hr = applist_vv_GetMany( &it->coll->vtbl_vv, it->pos, cap, items, actual );
    if (SUCCEEDED(hr) && actual) it->pos += *actual;
    return hr;
}
static const void *applist_vv_vtbl[] =
{
    applist_vv_QI, applist_vv_AddRef, applist_vv_Release,
    applist_vv_GetIids, applist_vv_GetRuntimeClassName, applist_vv_GetTrustLevel,
    applist_vv_GetAt, applist_vv_get_Size, applist_vv_IndexOf, applist_vv_GetMany,
};
static const void *applist_it_vtbl[] =
{
    applist_it_QI, applist_it_AddRef, applist_it_Release,
    applist_vv_GetIids, applist_vv_GetRuntimeClassName, applist_vv_GetTrustLevel,
    applist_it_First,
};
static const void *applist_iter_vtbl[] =
{
    applist_iter_QI, applist_iter_AddRef, applist_iter_Release,
    applist_vv_GetIids, applist_vv_GetRuntimeClassName, applist_vv_GetTrustLevel,
    applist_iter_get_Current, applist_iter_get_HasCurrent, applist_iter_MoveNext, applist_iter_GetMany,
};

struct applist_async_op
{
    const void *vtbl_op;
    const void *vtbl_info;
    LONG ref;
    IUnknown *handler;
    struct applist_vector_view *results;
};

static inline struct applist_async_op *applist_from_op( void *iface )
{
    return (struct applist_async_op *)iface;
}

static inline struct applist_async_op *applist_from_info( void *iface )
{
    return CONTAINING_RECORD( iface, struct applist_async_op, vtbl_info );
}

static HRESULT WINAPI applist_op_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct applist_async_op *impl = applist_from_op( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IAsyncOperation_AppListEntry_local ))
    {
        *out = &impl->vtbl_op;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAsyncInfo ))
    {
        *out = &impl->vtbl_info;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI applist_op_AddRef( void *iface )
{
    struct applist_async_op *impl = applist_from_op( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI applist_op_Release( void *iface )
{
    struct applist_async_op *impl = applist_from_op( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        if (impl->handler) IUnknown_Release( impl->handler );
        if (impl->results) applist_vv_Release( &impl->results->vtbl_vv );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI applist_op_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI applist_op_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Foundation.IAsyncOperation`1<Windows.Foundation.Collections.IVectorView`1<Windows.ApplicationModel.Core.AppListEntry>>";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI applist_op_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI applist_op_put_Completed( void *iface, void *handler )
{
    struct applist_async_op *impl = applist_from_op( iface );
    TRACE( "iface %p, handler %p, count=%lu.\n", iface, handler, impl->results ? impl->results->count : 0 );
    if (impl->handler) IUnknown_Release( impl->handler );
    impl->handler = (IUnknown *)handler;
    if (handler)
    {
        void **vtbl = *(void ***)handler;
        HRESULT (STDMETHODCALLTYPE *invoke)( void *, void *, AsyncStatus ) = (void *)vtbl[3];
        IUnknown_AddRef( impl->handler );
        if (invoke) invoke( handler, iface, Completed );
    }
    return S_OK;
}

static HRESULT WINAPI applist_op_get_Completed( void *iface, void **handler )
{
    struct applist_async_op *impl = applist_from_op( iface );
    if (!handler) return E_POINTER;
    *handler = impl->handler;
    if (*handler) IUnknown_AddRef( (IUnknown *)*handler );
    return S_OK;
}

static HRESULT WINAPI applist_op_GetResults( void *iface, void **results )
{
    struct applist_async_op *impl = applist_from_op( iface );
    if (!results) return E_INVALIDARG;
    if (!impl->results) return E_FAIL;
    *results = &impl->results->vtbl_vv;
    applist_vv_AddRef( *results );
    return S_OK;
}

static const void *applist_op_vtbl[] =
{
    applist_op_QueryInterface,
    applist_op_AddRef,
    applist_op_Release,
    applist_op_GetIids,
    applist_op_GetRuntimeClassName,
    applist_op_GetTrustLevel,
    applist_op_put_Completed,
    applist_op_get_Completed,
    applist_op_GetResults,
};

static HRESULT WINAPI applist_info_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct applist_async_op *impl = applist_from_info( iface );
    return applist_op_QueryInterface( &impl->vtbl_op, iid, out );
}

static ULONG WINAPI applist_info_AddRef( void *iface )
{
    struct applist_async_op *impl = applist_from_info( iface );
    return applist_op_AddRef( &impl->vtbl_op );
}

static ULONG WINAPI applist_info_Release( void *iface )
{
    struct applist_async_op *impl = applist_from_info( iface );
    return applist_op_Release( &impl->vtbl_op );
}

static HRESULT WINAPI applist_info_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI applist_info_get_Status( void *iface, AsyncStatus *status ) { if (status) *status = Completed; return S_OK; }
static HRESULT WINAPI applist_info_get_ErrorCode( void *iface, HRESULT *code ) { if (code) *code = S_OK; return S_OK; }
static HRESULT WINAPI applist_info_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI applist_info_Close( void *iface ) { return S_OK; }

static const void *applist_info_vtbl[] =
{
    applist_info_QueryInterface,
    applist_info_AddRef,
    applist_info_Release,
    applist_op_GetIids,
    applist_op_GetRuntimeClassName,
    applist_op_GetTrustLevel,
    applist_info_get_Id,
    applist_info_get_Status,
    applist_info_get_ErrorCode,
    applist_info_Cancel,
    applist_info_Close,
};

static void applist_populate_from_manifest( struct applist_vector_view *vv, const struct package_record *rec )
{
    WCHAR mpath[MAX_PATH + 32], pkg_display[256] = {0};
    HANDLE hFile;
    DWORD fsize, rbytes;
    char *raw = NULL;
    HGLOBAL hMem = NULL;
    IStream *stream = NULL;
    IXmlReader *reader = NULL;
    XmlNodeType node_type;
    struct app_list_entry *cur = NULL;
    BOOL in_props = FALSE, in_display_name = FALSE;

    if (!rec || !rec->path[0]) return;
    swprintf( mpath, ARRAY_SIZE(mpath), L"%s\\AppxManifest.xml", rec->path );
    hFile = CreateFileW( mpath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
    if (hFile == INVALID_HANDLE_VALUE)
        swprintf( mpath, ARRAY_SIZE(mpath), L"%s\\appxmanifest.xml", rec->path ),
        hFile = CreateFileW( mpath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
    if (hFile == INVALID_HANDLE_VALUE) return;

    fsize = GetFileSize( hFile, NULL );
    if (!fsize || fsize == INVALID_FILE_SIZE || !(raw = malloc( fsize )) ||
        !ReadFile( hFile, raw, fsize, &rbytes, NULL ) || !rbytes)
    {
        CloseHandle( hFile );
        free( raw );
        return;
    }
    CloseHandle( hFile );

    if ((hMem = GlobalAlloc( GMEM_MOVEABLE, rbytes )))
    {
        memcpy( GlobalLock( hMem ), raw, rbytes );
        GlobalUnlock( hMem );
    }
    free( raw );
    if (!hMem) return;
    if (FAILED(CreateStreamOnHGlobal( hMem, TRUE, &stream ))) { GlobalFree( hMem ); return; }
    if (FAILED(CreateXmlReader( &IID_IXmlReader, (void **)&reader, NULL ))) { IStream_Release( stream ); return; }
    if (FAILED(IXmlReader_SetInput( reader, (IUnknown *)stream ))) goto done;

    while (IXmlReader_Read( reader, &node_type ) == S_OK)
    {
        const WCHAR *local = NULL, *text = NULL;
        if (node_type == XmlNodeType_EndElement)
        {
            IXmlReader_GetLocalName( reader, &local, NULL );
            if (local && !wcscmp( local, L"Properties" )) in_props = FALSE;
            if (local && !wcscmp( local, L"DisplayName" )) in_display_name = FALSE;
            if (local && !wcscmp( local, L"Application" ) && cur)
            {
                if (!cur->hidden && cur->executable[0] && vv->count < ARRAY_SIZE(vv->items))
                {
                    if (!cur->display_name[0])
                    {
                        if (pkg_display[0]) lstrcpynW( cur->display_name, pkg_display, ARRAY_SIZE(cur->display_name) );
                        else split_full_name( rec->full_name, cur->display_name, ARRAY_SIZE(cur->display_name), NULL, NULL, NULL, 0 );
                    }
                    vv->items[vv->count++] = cur;
                }
                else
                    entry_Release( &cur->vtbl1 );
                cur = NULL;
            }
            continue;
        }
        if (node_type == XmlNodeType_Text && in_props && in_display_name)
        {
            IXmlReader_GetValue( reader, &text, NULL );
            if (text) lstrcpynW( pkg_display, text, ARRAY_SIZE(pkg_display) );
            continue;
        }
        if (node_type != XmlNodeType_Element) continue;
        IXmlReader_GetLocalName( reader, &local, NULL );
        if (!local) continue;
        if (!wcscmp( local, L"Properties" )) { in_props = TRUE; continue; }
        if (in_props && !wcscmp( local, L"DisplayName" )) { in_display_name = TRUE; continue; }

        if (!wcscmp( local, L"Application" ))
        {
            if (cur) { entry_Release( &cur->vtbl1 ); cur = NULL; }
            cur = calloc( 1, sizeof(*cur) );
            if (!cur) continue;
            cur->vtbl1 = app_list_entry_vtbl1;
            cur->vtbl2 = app_list_entry_vtbl2;
            cur->vtbl3 = app_list_entry_vtbl3;
            cur->ref = 1;
            lstrcpynW( cur->install_path, rec->path, ARRAY_SIZE(cur->install_path) );
            if (IXmlReader_MoveToFirstAttribute( reader ) == S_OK)
            {
                do
                {
                    const WCHAR *an = NULL, *av = NULL;
                    IXmlReader_GetLocalName( reader, &an, NULL );
                    IXmlReader_GetValue( reader, &av, NULL );
                    if (an && av)
                    {
                        if (!wcscmp( an, L"Executable" )) lstrcpynW( cur->executable, av, ARRAY_SIZE(cur->executable) );
                        else if (!wcscmp( an, L"Id" )) lstrcpynW( cur->app_id, av, ARRAY_SIZE(cur->app_id) );
                    }
                } while (IXmlReader_MoveToNextAttribute( reader ) == S_OK);
                IXmlReader_MoveToElement( reader );
            }
            swprintf( cur->aumid, ARRAY_SIZE(cur->aumid), L"%s!%s", rec->family_name, cur->app_id[0] ? cur->app_id : L"App" );
            if (IXmlReader_IsEmptyElement( reader ))
            {
                if (pkg_display[0]) lstrcpynW( cur->display_name, pkg_display, ARRAY_SIZE(cur->display_name) );
                else split_full_name( rec->full_name, cur->display_name, ARRAY_SIZE(cur->display_name), NULL, NULL, NULL, 0 );
                if (vv->count < ARRAY_SIZE(vv->items))
                    vv->items[vv->count++] = cur;
                else
                    entry_Release( &cur->vtbl1 );
                cur = NULL;
            }
        }
        else if (cur && !wcscmp( local, L"VisualElements" ))
        {
            if (IXmlReader_MoveToFirstAttribute( reader ) == S_OK)
            {
                do
                {
                    const WCHAR *an = NULL, *av = NULL;
                    IXmlReader_GetLocalName( reader, &an, NULL );
                    IXmlReader_GetValue( reader, &av, NULL );
                    if (an && av)
                    {
                        if (!wcscmp( an, L"DisplayName" ) && wcsncmp( av, L"ms-resource:", 12 ))
                            lstrcpynW( cur->display_name, av, ARRAY_SIZE(cur->display_name) );
                        else if (!wcscmp( an, L"Description" ) && wcsncmp( av, L"ms-resource:", 12 ))
                            lstrcpynW( cur->description, av, ARRAY_SIZE(cur->description) );
                        else if (!wcscmp( an, L"AppListEntry" ) && !wcsicmp( av, L"none" ))
                            cur->hidden = TRUE;
                    }
                } while (IXmlReader_MoveToNextAttribute( reader ) == S_OK);
                IXmlReader_MoveToElement( reader );
            }
        }
    }

done:
    if (cur) entry_Release( &cur->vtbl1 );
    IXmlReader_Release( reader );
    IStream_Release( stream );
}

static HRESULT create_package_applist_async( const struct package_record *rec, void **operation )
{
    struct applist_async_op *impl;
    struct applist_vector_view *vv;

    if (!operation) return E_INVALIDARG;
    if (!(vv = calloc( 1, sizeof(*vv) ))) return E_OUTOFMEMORY;
    vv->vtbl_vv = applist_vv_vtbl;
    vv->vtbl_it = applist_it_vtbl;
    vv->ref = 1;
    if (rec && !rec->framework)
        applist_populate_from_manifest( vv, rec );

    if (!(impl = calloc( 1, sizeof(*impl) )))
    {
        applist_vv_Release( &vv->vtbl_vv );
        return E_OUTOFMEMORY;
    }
    impl->vtbl_op = applist_op_vtbl;
    impl->vtbl_info = applist_info_vtbl;
    impl->ref = 1;
    impl->results = vv;
    TRACE( "returning op=%p count=%lu\n", &impl->vtbl_op, vv->count );
    *operation = &impl->vtbl_op;
    return S_OK;
}

HRESULT create_empty_vectorview_async( void **operation )
{
    return create_package_applist_async( NULL, operation );
}

DEFINE_PACKAGE_QI( package2, IPackage2, IPackage2_iface )

static HRESULT WINAPI package2_GetIids( IPackage2 *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package2_GetRuntimeClassName( IPackage2 *iface, HSTRING *name )
{
    return package_GetRuntimeClassName( &CONTAINING_RECORD( iface, struct package, IPackage2_iface )->IPackage_iface, name );
}

static HRESULT WINAPI package2_GetTrustLevel( IPackage2 *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package2_get_DisplayName( IPackage2 *iface, HSTRING *value )
{
    struct package *impl = CONTAINING_RECORD( iface, struct package, IPackage2_iface );
    WCHAR name[256];

    TRACE( "iface %p, value %p.\n", iface, value );
    split_full_name( impl->rec.full_name, name, ARRAY_SIZE(name), NULL, NULL, NULL, 0 );
    return packageid_str( impl, name, value );
}

static HRESULT WINAPI package2_get_PublisherDisplayName( IPackage2 *iface, HSTRING *value )
{
    struct package *impl = CONTAINING_RECORD( iface, struct package, IPackage2_iface );
    WCHAR publisher[256];

    split_full_name( impl->rec.full_name, NULL, 0, NULL, NULL, publisher, ARRAY_SIZE(publisher) );
    return packageid_str( impl, publisher, value );
}

static HRESULT WINAPI package2_get_Description( IPackage2 *iface, HSTRING *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    return WindowsCreateString( L"", 0, value );
}

static HRESULT WINAPI package2_get_Logo( IPackage2 *iface, IUriRuntimeClass **value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = NULL;
    return S_OK;
}

static HRESULT WINAPI package2_get_IsResourcePackage( IPackage2 *iface, boolean *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI package2_get_IsBundle( IPackage2 *iface, boolean *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI package2_get_IsDevelopmentMode( IPackage2 *iface, boolean *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static const struct IPackage2Vtbl package2_vtbl =
{
    package2_QueryInterface,
    package2_AddRef,
    package2_Release,
    package2_GetIids,
    package2_GetRuntimeClassName,
    package2_GetTrustLevel,
    package2_get_DisplayName,
    package2_get_PublisherDisplayName,
    package2_get_Description,
    package2_get_Logo,
    package2_get_IsResourcePackage,
    package2_get_IsBundle,
    package2_get_IsDevelopmentMode,
};

DEFINE_PACKAGE_QI( package3, IPackage3, IPackage3_iface )

static HRESULT WINAPI package3_GetIids( IPackage3 *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package3_GetRuntimeClassName( IPackage3 *iface, HSTRING *name )
{
    return package_GetRuntimeClassName( &CONTAINING_RECORD( iface, struct package, IPackage3_iface )->IPackage_iface, name );
}

static HRESULT WINAPI package3_GetTrustLevel( IPackage3 *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static const GUID IID_IPackageStatus2_local =
    { 0xf428fa93, 0x7c56, 0x4862, { 0xac, 0xfa, 0xab, 0xae, 0xdc, 0xc0, 0x69, 0x4d } };

struct package_status
{
    IPackageStatus IPackageStatus_iface;
    const void **IPackageStatus2_vtbl;
    LONG ref;
};

static inline struct package_status *impl_from_IPackageStatus( IPackageStatus *iface )
{
    return CONTAINING_RECORD( iface, struct package_status, IPackageStatus_iface );
}

static HRESULT WINAPI package_status_QueryInterface( IPackageStatus *iface, REFIID iid, void **out )
{
    struct package_status *impl = impl_from_IPackageStatus( iface );
    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IPackageStatus ))
    {
        *out = &impl->IPackageStatus_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IPackageStatus2_local ))
    {
        *out = &impl->IPackageStatus2_vtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_status_AddRef( IPackageStatus *iface )
{
    return InterlockedIncrement( &impl_from_IPackageStatus( iface )->ref );
}

static ULONG WINAPI package_status_Release( IPackageStatus *iface )
{
    struct package_status *impl = impl_from_IPackageStatus( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI package_status_GetIids( IPackageStatus *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_status_GetRuntimeClassName( IPackageStatus *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.ApplicationModel.PackageStatus", 38, name );
}

static HRESULT WINAPI package_status_GetTrustLevel( IPackageStatus *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_status_VerifyIsOK( IPackageStatus *iface, boolean *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = TRUE;
    return S_OK;
}

static HRESULT WINAPI package_status_get_false( IPackageStatus *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static const struct IPackageStatusVtbl package_status_vtbl =
{
    package_status_QueryInterface,
    package_status_AddRef,
    package_status_Release,
    package_status_GetIids,
    package_status_GetRuntimeClassName,
    package_status_GetTrustLevel,
    package_status_VerifyIsOK,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
};

static HRESULT WINAPI package_status2_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct package_status *impl = CONTAINING_RECORD( iface, struct package_status, IPackageStatus2_vtbl );
    return package_status_QueryInterface( &impl->IPackageStatus_iface, iid, out );
}
static ULONG WINAPI package_status2_AddRef( void *iface )
{
    struct package_status *impl = CONTAINING_RECORD( iface, struct package_status, IPackageStatus2_vtbl );
    return package_status_AddRef( &impl->IPackageStatus_iface );
}
static ULONG WINAPI package_status2_Release( void *iface )
{
    struct package_status *impl = CONTAINING_RECORD( iface, struct package_status, IPackageStatus2_vtbl );
    return package_status_Release( &impl->IPackageStatus_iface );
}
static HRESULT WINAPI package_status2_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI package_status2_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.ApplicationModel.PackageStatus", 38, name );
}
static HRESULT WINAPI package_status2_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI package_status2_get_IsPartiallyStaged( void *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static const void *package_status2_vtbl[] =
{
    package_status2_QueryInterface,
    package_status2_AddRef,
    package_status2_Release,
    package_status2_GetIids,
    package_status2_GetRuntimeClassName,
    package_status2_GetTrustLevel,
    package_status2_get_IsPartiallyStaged,
};

static HRESULT WINAPI package_get_Status( IPackage3 *iface, IPackageStatus **value )
{
    struct package_status *st;
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_INVALIDARG;
    if (!(st = calloc( 1, sizeof(*st) ))) return E_OUTOFMEMORY;
    st->IPackageStatus_iface.lpVtbl = &package_status_vtbl;
    st->IPackageStatus2_vtbl = package_status2_vtbl;
    st->ref = 1;
    *value = &st->IPackageStatus_iface;
    return S_OK;
}

static HRESULT WINAPI package_get_InstalledDate( IPackage3 *iface, DateTime *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_INVALIDARG;
    memset( value, 0, sizeof(*value) );
    return S_OK;
}

static HRESULT WINAPI package_GetAppListEntriesAsync( IPackage3 *iface,
        __FIAsyncOperation_1___FIVectorView_1_Windows__CApplicationModel__CCore__CAppListEntry **operation )
{
    struct package *impl = CONTAINING_RECORD( iface, struct package, IPackage3_iface );
    TRACE( "iface %p, operation %p.\n", iface, operation );
    return create_package_applist_async( impl ? &impl->rec : NULL, (void **)operation );
}

static const struct IPackage3Vtbl package3_vtbl =
{
    package3_QueryInterface,
    package3_AddRef,
    package3_Release,
    package3_GetIids,
    package3_GetRuntimeClassName,
    package3_GetTrustLevel,
    package_get_Status,
    package_get_InstalledDate,
    package_GetAppListEntriesAsync,
};

static HRESULT WINAPI package4_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct package *impl = CONTAINING_RECORD( iface, struct package, IPackage4_vtbl );
    return package_QueryInterface( &impl->IPackage_iface, iid, out );
}
static ULONG WINAPI package4_AddRef( void *iface )
{
    struct package *impl = CONTAINING_RECORD( iface, struct package, IPackage4_vtbl );
    return package_AddRef( &impl->IPackage_iface );
}
static ULONG WINAPI package4_Release( void *iface )
{
    struct package *impl = CONTAINING_RECORD( iface, struct package, IPackage4_vtbl );
    return package_Release( &impl->IPackage_iface );
}
static HRESULT WINAPI package4_GetIids( void *iface, ULONG *c, IID **i ) { *c = 0; *i = NULL; return S_OK; }
static HRESULT WINAPI package4_GetRCN( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.ApplicationModel.Package", 32, n );
}
static HRESULT WINAPI package4_GetTL( void *iface, TrustLevel *l ) { *l = BaseTrust; return S_OK; }
static HRESULT WINAPI package4_get_SignatureKind( void *iface, INT32 *value ) { *value = 3; /* Store */ return S_OK; }
static HRESULT WINAPI package4_get_IsOptional( void *iface, boolean *value ) { *value = FALSE; return S_OK; }
static HRESULT WINAPI package4_VerifyContentIntegrityAsync( void *iface, void **op ) { return E_NOTIMPL; }

static const void *package4_vtbl[] =
{
    package4_QueryInterface,
    package4_AddRef,
    package4_Release,
    package4_GetIids,
    package4_GetRCN,
    package4_GetTL,
    package4_get_SignatureKind,
    package4_get_IsOptional,
    package4_VerifyContentIntegrityAsync,
};

HRESULT package_create( const struct package_record *rec, struct package **ret )
{
    struct package *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IPackage_iface.lpVtbl = &package_vtbl;
    impl->IPackage2_iface.lpVtbl = &package2_vtbl;
    impl->IPackage3_iface.lpVtbl = &package3_vtbl;
    impl->IPackage4_vtbl = package4_vtbl;
    impl->IPackageId_iface.lpVtbl = &packageid_vtbl;
    impl->IStorageFolder_iface.lpVtbl = &package_folder_vtbl;
    impl->IStorageItem_iface.lpVtbl = &package_item_vtbl;
    impl->ref = 1;
    impl->rec = *rec;
    *ret = impl;
    return S_OK;
}

/*
 * The package collection: an IIterable built once per Find call, its rows the
 * records the registration held at that moment. The iterator walks the rows;
 * a caller holding the iterable after its iterator dies sees a stable set.
 */

struct package_collection
{
    IIterable_Package IIterable_Package_iface;
    IVectorView_Package IVectorView_Package_iface;
    LONG ref;
    ULONG count;
    struct package *items[1];
};

static inline struct package_collection *impl_from_IIterable_Package( IIterable_Package *iface )
{
    return CONTAINING_RECORD( iface, struct package_collection, IIterable_Package_iface );
}

static inline struct package_collection *impl_from_IVectorView_Package( IVectorView_Package *iface )
{
    return CONTAINING_RECORD( iface, struct package_collection, IVectorView_Package_iface );
}

struct package_iterator
{
    IIterator_Package IIterator_Package_iface;
    LONG ref;
    struct package_collection *coll;
    ULONG pos;
};

static inline struct package_iterator *impl_from_IIterator_Package( IIterator_Package *iface )
{
    return CONTAINING_RECORD( iface, struct package_iterator, IIterator_Package_iface );
}

static HRESULT WINAPI package_iterator_QueryInterface( IIterator_Package *iface, REFIID iid, void **out )
{
    struct package_iterator *impl = impl_from_IIterator_Package( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IIterator_Package ))
    {
        *out = &impl->IIterator_Package_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_iterator_AddRef( IIterator_Package *iface )
{
    struct package_iterator *impl = impl_from_IIterator_Package( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI package_iterator_Release( IIterator_Package *iface )
{
    struct package_iterator *impl = impl_from_IIterator_Package( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        IIterable_Package_Release( &impl->coll->IIterable_Package_iface );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI package_iterator_GetIids( IIterator_Package *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_iterator_GetRuntimeClassName( IIterator_Package *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Foundation.Collections.IIterator`1<Windows.ApplicationModel.Package>";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI package_iterator_GetTrustLevel( IIterator_Package *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_iterator_get_HasCurrent( IIterator_Package *iface, boolean *value )
{
    struct package_iterator *impl = impl_from_IIterator_Package( iface );

    *value = impl->pos < impl->coll->count;
    return S_OK;
}

static HRESULT WINAPI package_iterator_get_Current( IIterator_Package *iface, IPackage **item )
{
    struct package_iterator *impl = impl_from_IIterator_Package( iface );

    if (impl->pos >= impl->coll->count) return E_BOUNDS;
    *item = &impl->coll->items[impl->pos]->IPackage_iface;
    IPackage_AddRef( *item );
    return S_OK;
}

static HRESULT WINAPI package_iterator_MoveNext( IIterator_Package *iface, boolean *value )
{
    struct package_iterator *impl = impl_from_IIterator_Package( iface );

    if (impl->pos < impl->coll->count) impl->pos++;
    *value = impl->pos < impl->coll->count;
    TRACE( "iface %p, pos %lu/%lu, has_next %d.\n", iface, impl->pos, impl->coll->count, *value );
    return S_OK;
}

static HRESULT WINAPI package_iterator_GetMany( IIterator_Package *iface, UINT32 capacity,
        IPackage **items, UINT32 *written )
{
    struct package_iterator *impl = impl_from_IIterator_Package( iface );
    ULONG n;

    if (!items || !written) return E_INVALIDARG;
    n = min( capacity, impl->coll->count - impl->pos );
    for (ULONG i = 0; i < n; i++)
    {
        items[i] = &impl->coll->items[impl->pos + i]->IPackage_iface;
        IPackage_AddRef( items[i] );
    }
    *written = n;
    return S_OK;
}

static const struct IIterator_PackageVtbl package_iterator_vtbl =
{
    package_iterator_QueryInterface,
    package_iterator_AddRef,
    package_iterator_Release,
    package_iterator_GetIids,
    package_iterator_GetRuntimeClassName,
    package_iterator_GetTrustLevel,
    package_iterator_get_Current,
    package_iterator_get_HasCurrent,
    package_iterator_MoveNext,
    package_iterator_GetMany,
};

static const struct IVectorView_PackageVtbl package_vectorview_vtbl;

static HRESULT WINAPI package_collection_QueryInterface( IIterable_Package *iface, REFIID iid, void **out )
{
    struct package_collection *impl = impl_from_IIterable_Package( iface );
    static const GUID IID_IVectorView_AppListEntry =
        { 0x6f73e9e4, 0x7065, 0x5c2e, { 0x86, 0x26, 0x60, 0x61, 0x05, 0x74, 0x9b, 0x05 } };

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IIterable_Package ))
    {
        *out = &impl->IIterable_Package_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IVectorView_Package ) ||
        IsEqualGUID( iid, &IID_IVectorView_AppListEntry ))
    {
        *out = &impl->IVectorView_Package_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_collection_AddRef( IIterable_Package *iface )
{
    struct package_collection *impl = impl_from_IIterable_Package( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI package_collection_Release( IIterable_Package *iface )
{
    struct package_collection *impl = impl_from_IIterable_Package( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        for (ULONG i = 0; i < impl->count; i++) IPackage_Release( &impl->items[i]->IPackage_iface );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI package_collection_GetIids( IIterable_Package *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_collection_GetRuntimeClassName( IIterable_Package *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Foundation.Collections.IIterable`1<Windows.ApplicationModel.Package>";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI package_collection_GetTrustLevel( IIterable_Package *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_collection_First( IIterable_Package *iface, IIterator_Package **iterator )
{
    struct package_collection *impl = impl_from_IIterable_Package( iface );
    struct package_iterator *it;

    TRACE( "iface %p, count %lu, iterator %p.\n", iface, impl->count, iterator );

    if (!iterator) return E_INVALIDARG;
    if (!(it = calloc( 1, sizeof(*it) ))) return E_OUTOFMEMORY;
    it->IIterator_Package_iface.lpVtbl = &package_iterator_vtbl;
    it->ref = 1;
    it->coll = impl;
    IIterable_Package_AddRef( iface );
    *iterator = &it->IIterator_Package_iface;
    return S_OK;
}

static const struct IIterable_PackageVtbl package_collection_vtbl =
{
    package_collection_QueryInterface,
    package_collection_AddRef,
    package_collection_Release,
    package_collection_GetIids,
    package_collection_GetRuntimeClassName,
    package_collection_GetTrustLevel,
    package_collection_First,
};

HRESULT package_collection_create( struct package **items, ULONG count, IIterable_Package **ret )
{
    struct package_collection *impl;
    SIZE_T size = offsetof( struct package_collection, items[count ? count : 1] );

    if (!(impl = calloc( 1, size ))) return E_OUTOFMEMORY;
    impl->IIterable_Package_iface.lpVtbl = &package_collection_vtbl;
    impl->IVectorView_Package_iface.lpVtbl = &package_vectorview_vtbl;
    impl->ref = 1;
    impl->count = count;
    for (ULONG i = 0; i < count; i++)
    {
        impl->items[i] = items[i];
        IPackage_AddRef( &items[i]->IPackage_iface );
    }
    *ret = &impl->IIterable_Package_iface;
    return S_OK;
}

static HRESULT WINAPI package_vectorview_QueryInterface( IVectorView_Package *iface, REFIID iid, void **out )
{
    struct package_collection *impl = impl_from_IVectorView_Package( iface );
    return package_collection_QueryInterface( &impl->IIterable_Package_iface, iid, out );
}

static ULONG WINAPI package_vectorview_AddRef( IVectorView_Package *iface )
{
    struct package_collection *impl = impl_from_IVectorView_Package( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI package_vectorview_Release( IVectorView_Package *iface )
{
    struct package_collection *impl = impl_from_IVectorView_Package( iface );
    return package_collection_Release( &impl->IIterable_Package_iface );
}

static HRESULT WINAPI package_vectorview_GetIids( IVectorView_Package *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_vectorview_GetRuntimeClassName( IVectorView_Package *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Foundation.Collections.IVectorView`1<Windows.ApplicationModel.Package>";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI package_vectorview_GetTrustLevel( IVectorView_Package *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_vectorview_GetAt( IVectorView_Package *iface, UINT32 index, IPackage **item )
{
    struct package_collection *impl = impl_from_IVectorView_Package( iface );

    if (!item) return E_INVALIDARG;
    if (index >= impl->count)
    {
        *item = NULL;
        return E_BOUNDS;
    }

    *item = &impl->items[index]->IPackage_iface;
    IPackage_AddRef( *item );
    return S_OK;
}

static HRESULT WINAPI package_vectorview_get_Size( IVectorView_Package *iface, UINT32 *size )
{
    struct package_collection *impl = impl_from_IVectorView_Package( iface );

    if (!size) return E_INVALIDARG;
    *size = impl->count;
    return S_OK;
}

static HRESULT WINAPI package_vectorview_IndexOf( IVectorView_Package *iface, IPackage *item, UINT32 *index,
        boolean *found )
{
    struct package_collection *impl = impl_from_IVectorView_Package( iface );
    ULONG i;

    if (!index || !found) return E_INVALIDARG;

    for (i = 0; i < impl->count; i++)
        if (&impl->items[i]->IPackage_iface == item) break;

    *index = i < impl->count ? i : 0;
    *found = i < impl->count;
    return S_OK;
}

static HRESULT WINAPI package_vectorview_GetMany( IVectorView_Package *iface, UINT32 start, UINT32 capacity,
        IPackage **items, UINT32 *written )
{
    struct package_collection *impl = impl_from_IVectorView_Package( iface );
    ULONG n;

    if (!items || !written) return E_INVALIDARG;
    if (start > impl->count) return E_BOUNDS;

    n = min( capacity, impl->count - start );
    for (ULONG i = 0; i < n; i++)
    {
        items[i] = &impl->items[start + i]->IPackage_iface;
        IPackage_AddRef( items[i] );
    }
    *written = n;
    return S_OK;
}

static const struct IVectorView_PackageVtbl package_vectorview_vtbl =
{
    package_vectorview_QueryInterface,
    package_vectorview_AddRef,
    package_vectorview_Release,
    package_vectorview_GetIids,
    package_vectorview_GetRuntimeClassName,
    package_vectorview_GetTrustLevel,
    package_vectorview_GetAt,
    package_vectorview_get_Size,
    package_vectorview_IndexOf,
    package_vectorview_GetMany,
};

HRESULT create_package_vectorview( struct package **items, ULONG count, IVectorView_Package **value )
{
    IIterable_Package *iterable = NULL;
    HRESULT hr;

    if (!value) return E_INVALIDARG;
    hr = package_collection_create( items, count, &iterable );
    if (SUCCEEDED(hr))
    {
        struct package_collection *impl = impl_from_IIterable_Package( iterable );
        *value = &impl->IVectorView_Package_iface;
    }
    return hr;
}

/* count 0 is the empty view: what a package with no recorded graph answers. */
