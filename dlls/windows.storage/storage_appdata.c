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
    struct winrt_obj core;
};

static void WINAPI app_data_paths_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct app_data_paths, core ) );
}

static const struct winrt_flat_face_entry app_data_paths_faces[] =
{
    { &IID_IAppDataPaths, offsetof( struct app_data_paths, IAppDataPaths_iface ) },
    { &IID_IAppDataPaths_Real, offsetof( struct app_data_paths, IAppDataPaths_Real_iface ) },
};
static const GUID *const app_data_paths_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type app_data_paths_type =
{
    "Windows.Storage.AppDataPaths", NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, app_data_paths_destroy,
    app_data_paths_reject_iids, ARRAY_SIZE( app_data_paths_reject_iids ),
    app_data_paths_faces, ARRAY_SIZE( app_data_paths_faces ),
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
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI app_data_paths_AddRef( IAppDataPaths *iface )
{
    struct app_data_paths *impl = impl_from_IAppDataPaths( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI app_data_paths_Release( IAppDataPaths *iface )
{
    struct app_data_paths *impl = impl_from_IAppDataPaths( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI app_data_paths_GetIids( IAppDataPaths *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &app_data_paths_type, iid_count, iids );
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
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry app_data_paths_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct app_data_paths_statics, IActivationFactory_iface ) },
    { &IID_IAppDataPathsStatics, offsetof( struct app_data_paths_statics, IAppDataPathsStatics_iface ) },
    { &IID_IAppDataPathsStatics_Real, offsetof( struct app_data_paths_statics, IAppDataPathsStatics_Real_iface ) },
};
static const GUID *const app_data_paths_statics_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type app_data_paths_statics_type =
{
    "Windows.Storage.AppDataPaths", NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL,
    app_data_paths_statics_reject_iids, ARRAY_SIZE( app_data_paths_statics_reject_iids ),
    app_data_paths_statics_faces, ARRAY_SIZE( app_data_paths_statics_faces ),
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

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI app_data_paths_factory_AddRef( IActivationFactory *iface )
{
    struct app_data_paths_statics *impl = impl_from_IActivationFactory_AppDataPaths( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI app_data_paths_factory_Release( IActivationFactory *iface )
{
    struct app_data_paths_statics *impl = impl_from_IActivationFactory_AppDataPaths( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI app_data_paths_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &app_data_paths_statics_type, iid_count, iids );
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
    winrt_obj_init_flat( &impl->core, &app_data_paths_type, &impl->IAppDataPaths_iface );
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
    winrt_obj_init_flat( &impl->core, &app_data_paths_type, &impl->IAppDataPaths_iface );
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
};

IActivationFactory *app_data_paths_factory = &app_data_paths_statics_obj.IActivationFactory_iface;

void storage_appdata_object_init( void )
{
    winrt_obj_init_flat_refs( &app_data_paths_statics_obj.core, &app_data_paths_statics_type,
                              &app_data_paths_statics_obj.IActivationFactory_iface, 1 );
}

