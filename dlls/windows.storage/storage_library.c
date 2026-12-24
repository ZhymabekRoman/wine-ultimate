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
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry known_folders_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct known_folders_statics, IActivationFactory_iface ) },
    { &IID_IKnownFoldersStatics, offsetof( struct known_folders_statics, IKnownFoldersStatics_iface ) },
    { &IID_IKnownFoldersStatics2, offsetof( struct known_folders_statics, IKnownFoldersStatics2_iface ) },
    { &IID_IKnownFoldersStatics3, offsetof( struct known_folders_statics, IKnownFoldersStatics3_iface ) },
    { &IID_IKnownFoldersStatics4, offsetof( struct known_folders_statics, IKnownFoldersStatics4_iface ) },
    { &IID_IKnownFoldersCameraRollStatics, offsetof( struct known_folders_statics, IKnownFoldersCameraRollStatics_iface ) },
    { &IID_IKnownFoldersPlaylistsStatics, offsetof( struct known_folders_statics, IKnownFoldersPlaylistsStatics_iface ) },
    { &IID_IKnownFoldersSavedPicturesStatics, offsetof( struct known_folders_statics, IKnownFoldersSavedPicturesStatics_iface ) },
};
static const GUID *const known_folders_statics_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type known_folders_statics_type =
{
    "Windows.Storage.KnownFolders", NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL,
    known_folders_statics_reject_iids, ARRAY_SIZE( known_folders_statics_reject_iids ),
    known_folders_statics_faces, ARRAY_SIZE( known_folders_statics_faces ),
};

static inline struct known_folders_statics *impl_from_IActivationFactory_kf( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct known_folders_statics, IActivationFactory_iface );
}

static HRESULT WINAPI kf_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct known_folders_statics *impl = impl_from_IActivationFactory_kf( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI kf_factory_AddRef( IActivationFactory *iface ) { return winrt_obj_addref( &impl_from_IActivationFactory_kf( iface )->core ); }
static ULONG WINAPI kf_factory_Release( IActivationFactory *iface ) { return winrt_obj_release( &impl_from_IActivationFactory_kf( iface )->core ); }
static HRESULT WINAPI kf_factory_GetIids( IActivationFactory *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &known_folders_statics_type, c, i ); }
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
    struct winrt_obj core;
    IStorageFolder *folder;
};

static const void * const sf_ov_vtbl[];
static const void * const sf_v_vtbl[];
static const void * const sf_it_vtbl[];

static void WINAPI sf_vec_destroy( struct winrt_obj *obj )
{
    struct sf_obs_vec *impl = CONTAINING_RECORD( obj, struct sf_obs_vec, core );
    if (impl->folder) IStorageFolder_Release( impl->folder );
    free( impl );
}

static const struct winrt_flat_face_entry sf_vec_faces[] =
{
    { &IID_IObservableVector_StorageFolder, offsetof( struct sf_obs_vec, vtbl_ov ) },
    { &IID_IVector_StorageFolder_local, offsetof( struct sf_obs_vec, vtbl_v ) },
    { &IID_IIterable_StorageFolder_local, offsetof( struct sf_obs_vec, vtbl_it ) },
};
static const GUID *const sf_vec_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type sf_vec_type =
{
    "Windows.Foundation.Collections.IObservableVector`1<Windows.Storage.StorageFolder>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, sf_vec_destroy, sf_vec_reject_iids, ARRAY_SIZE( sf_vec_reject_iids ),
    sf_vec_faces, ARRAY_SIZE( sf_vec_faces ),
};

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
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI sf_vec_AddRef( void *iface ) { return winrt_obj_addref( &sf_vec_from_iface( iface )->core ); }
static ULONG WINAPI sf_vec_Release( void *iface ) { return winrt_obj_release( &sf_vec_from_iface( iface )->core ); }
static HRESULT WINAPI sf_vec_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &sf_vec_type, c, i ); }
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
    struct winrt_obj core;
    IStorageFolder *folder;
    struct sf_obs_vec *folders;
};

static const void * const sl1_vtbl[];
static const void * const sl2_vtbl[];
static const void * const sl3_vtbl[];

static void WINAPI storage_library_destroy( struct winrt_obj *obj )
{
    struct storage_library *impl = CONTAINING_RECORD( obj, struct storage_library, core );
    if (impl->folders) sf_vec_Release( &impl->folders->vtbl_ov );
    if (impl->folder) IStorageFolder_Release( impl->folder );
    free( impl );
}

static const struct winrt_flat_face_entry storage_library_faces[] =
{
    { &IID_IStorageLibrary_local, offsetof( struct storage_library, vtbl1 ) },
    { &IID_IStorageLibrary2_local, offsetof( struct storage_library, vtbl2 ) },
    { &IID_IStorageLibrary3_local, offsetof( struct storage_library, vtbl3 ) },
};
static const GUID *const storage_library_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type storage_library_type =
{
    "Windows.Storage.StorageLibrary",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, storage_library_destroy,
    storage_library_reject_iids, ARRAY_SIZE( storage_library_reject_iids ),
    storage_library_faces, ARRAY_SIZE( storage_library_faces ),
};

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
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI sl_AddRef( void *iface ) { return winrt_obj_addref( &sl_from_iface( iface )->core ); }
static ULONG WINAPI sl_Release( void *iface ) { return winrt_obj_release( &sl_from_iface( iface )->core ); }
static HRESULT WINAPI sl_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &storage_library_type, c, i ); }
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
    winrt_obj_addref( &impl->folders->core );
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
    struct winrt_obj core;
};
static struct sl_factory_s sl_factory_obj;

static const struct winrt_flat_face_entry sl_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct sl_factory_s, vtbl_act ) },
    { &IID_IStorageLibraryStatics_local, offsetof( struct sl_factory_s, vtbl_st1 ) },
    { &IID_IStorageLibraryStatics2_local, offsetof( struct sl_factory_s, vtbl_st2 ) },
};
static const GUID *const sl_factory_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type sl_factory_type =
{
    "Windows.Storage.StorageLibrary",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL,
    sl_factory_reject_iids, ARRAY_SIZE( sl_factory_reject_iids ),
    sl_factory_faces, ARRAY_SIZE( sl_factory_faces ),
};

static HRESULT WINAPI sl_fac_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    return winrt_obj_qi( &sl_factory_obj.core, sl_factory_obj.core.base, iid, out );
}
static ULONG WINAPI sl_fac_AddRef( void *iface ) { return winrt_obj_addref( &sl_factory_obj.core ); }
static ULONG WINAPI sl_fac_Release( void *iface ) { return winrt_obj_release( &sl_factory_obj.core ); }
static HRESULT WINAPI sl_fac_GetIids( void *iface, ULONG *c, IID **iids )
{
    return winrt_obj_get_iids( &sl_factory_type, c, iids );
}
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
    winrt_obj_init_flat( &vec->core, &sf_vec_type, &vec->vtbl_ov );
    vec->folder = folder;
    IStorageFolder_AddRef( folder );
    impl->vtbl1 = sl1_vtbl;
    impl->vtbl2 = sl2_vtbl;
    impl->vtbl3 = sl3_vtbl;
    winrt_obj_init_flat( &impl->core, &storage_library_type, &impl->vtbl1 );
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
    sl_fac_QI, sl_fac_AddRef, sl_fac_Release, sl_fac_GetIids, sl_GetRCN, sl_GetTL,
    sl_fac_ActivateInstance,
};
static const void * const sl_fac_st1_vtbl[] =
{
    sl_fac_QI, sl_fac_AddRef, sl_fac_Release, sl_fac_GetIids, sl_GetRCN, sl_GetTL,
    sl_st_GetLibraryAsync,
};
static const void * const sl_fac_st2_vtbl[] =
{
    sl_fac_QI, sl_fac_AddRef, sl_fac_Release, sl_fac_GetIids, sl_GetRCN, sl_GetTL,
    sl_st2_GetLibraryForUserAsync,
};
static struct sl_factory_s sl_factory_obj = { sl_fac_act_vtbl, sl_fac_st1_vtbl, sl_fac_st2_vtbl };
IActivationFactory *storage_library_factory = (IActivationFactory *)&sl_factory_obj.vtbl_act;

void storage_library_object_init( void )
{
    winrt_obj_init_flat_refs( &known_folders_statics_obj.core, &known_folders_statics_type,
                              &known_folders_statics_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &sl_factory_obj.core, &sl_factory_type, &sl_factory_obj.vtbl_act, 1 );
}
