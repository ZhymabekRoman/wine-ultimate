/* WinRT Windows.ApplicationModel Implementation - WinAppSDK Dynamic Dependencies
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

#include <string.h>

#include "private.h"
#include "wine/winrt_tracker_face.h"
#include "winreg.h"
#include "objbase.h"
#include "winhttp.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(model);

static const GUID IID_IReferenceTrackerManager_local =
    { 0x3cf184b4, 0x7ccb, 0x4dda, { 0x84, 0x55, 0x7e, 0x39, 0x35, 0xe2, 0x37, 0xf3 } };
static const GUID IID_IReferenceTrackerTarget_local =
    { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
static const GUID IID_IWeakReferenceSource_local =
    { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

/* Info faces for the classes the combase roapi suite and the WA bootstrap walk.
 *
 * The roapi suite row asserts RoGetActivationFactory + ActivateInstance +
 * GetRuntimeClassName round-trip; beyond that row the WindowsAppSDK bootstrap
 * (Microsoft.WindowsAppRuntime.dll DeploymentManager::GetCurrent) and the
 * DynamicDependency framework-package surface walk one level deeper: the
 * DeploymentResult with its DeploymentPackage/PackageVersion, the
 * PackageDependencyContext with its Name, ContextToken and (mirroring the UWP
 * package's DependencyContext.PackageGraph) an empty IIterable<PackageDependency>.
 * These vtbls give the three classes exactly that surface, methods in the
 * alphabetical per-interface order the projection lays out, with stub-store
 * defaults; slots past these keep the shared winappsdk_zero_out answer and a
 * QI of any IID answers the same singleton, as above. */
struct winappsdk_class deployment_result_obj;
struct winappsdk_class package_dependency_context_obj;

#define PACKAGE_DEPENDENCY_CLASS L"Microsoft.Windows.ApplicationModel.DynamicDependency.PackageDependency"

/* A PackageDependency is a winappsdk class plus the framework family it names;
 * the graph hands out one per registered framework package, the class singletons
 * (GetDefault, GetAdjacent, the context's own dependency) are statics of it. */
struct package_dependency
{
    struct winappsdk_class cls;
    WCHAR family[128];
};

static struct package_dependency package_dependency_obj;

static void WINAPI package_dependency_destroy( struct winrt_obj *obj )
{
    struct winappsdk_class *cls = CONTAINING_RECORD( obj, struct winappsdk_class, core );
    struct package_dependency *dep = CONTAINING_RECORD( cls, struct package_dependency, cls );

    if (dep != &package_dependency_obj) HeapFree( GetProcessHeap(), 0, dep );
}

static const struct winrt_flat_face_entry package_dependency_faces[] =
{
    { NULL, offsetof( struct package_dependency, cls ) + offsetof( struct winappsdk_class, vtbl ) },
};
static const struct winrt_type package_dependency_type =
{
    "Microsoft.Windows.ApplicationModel.DynamicDependency.PackageDependency",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, package_dependency_destroy, NULL, 0,
    package_dependency_faces, ARRAY_SIZE( package_dependency_faces ),
};

static HRESULT WINAPI package_dependency_any_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct winappsdk_class *cls = CONTAINING_RECORD( obj, struct winappsdk_class, core );
    if (out) *out = (void *)&cls->vtbl;
    winrt_obj_addref( obj );
    return S_OK;
}

static void init_package_dependency( struct package_dependency *dep )
{
    winrt_obj_init_flat_refs( &dep->cls.core, &package_dependency_type, &dep->cls.vtbl, 1 );
    dep->cls.core.tracker_face = package_dependency_any_face;
}

static const void *package_dependency_vtbl[];
static struct package_dependency package_dependency_obj;

/* The AppModel registration plane kernelbase answers package identity from
 * (dlls/kernelbase/version.c): HKCU over HKLM, Packages\<FullName> with a
 * PackagePath and Framework=1 for a framework package. The WindowsAppSDK
 * DependencyManager face below reads the same plane, so the DeploymentPackage
 * and the PackageDependencyContext.PackageGraph name packages the identity APIs
 * also know -- one deployment view, not two. */
#define APPMODEL_REG_PATH L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages"

struct framework_entry
{
    WCHAR full_name[256];
    WCHAR path[MAX_PATH];
};

static UINT32 enum_framework_packages( struct framework_entry **entries_out )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    WCHAR key[600], name[256];
    struct framework_entry *entries;
    SIZE_T r, j;
    UINT32 cap = 8, n = 0, i;

    /* The registry plane is unbounded -- a fixed cap silently dropped the
     * enumeration tail (packages enumerate in key order, so a freshly seeded
     * one sorted after the cap was never reached).  Grow on demand instead. */
    if (!(entries = HeapAlloc( GetProcessHeap(), 0, cap * sizeof(*entries) )))
    {
        *entries_out = NULL;
        return 0;
    }

    for (r = 0; r < ARRAY_SIZE( roots ); r++)
    {
        HKEY hkey;

        if (RegOpenKeyExW( roots[r], APPMODEL_REG_PATH, 0, KEY_READ, &hkey )) continue;
        for (i = 0; ; i++)
        {
            DWORD len = ARRAY_SIZE( name ), framework = 0, size = sizeof(framework), type = 0;
            HKEY pkg;

            if (RegEnumKeyExW( hkey, i, name, &len, NULL, NULL, NULL, NULL )) break;
            lstrcpyW( key, APPMODEL_REG_PATH );
            lstrcatW( key, L"\\" );
            lstrcatW( key, name );
            if (RegOpenKeyExW( roots[r], key, 0, KEY_READ, &pkg ) != ERROR_SUCCESS) continue;
            RegQueryValueExW( pkg, L"Framework", NULL, &type, (BYTE *)&framework, &size );
            RegCloseKey( pkg );
            if (framework != 1) continue;
            for (j = 0; j < n; j++)
                if (!wcsicmp( entries[j].full_name, name )) break;
            if (j < n) continue;  /* HKCU wins over HKLM for the same package */
            if (n == cap)
            {
                struct framework_entry *grown;

                if (!(grown = HeapReAlloc( GetProcessHeap(), 0, entries, cap * 2 * sizeof(*entries) ))) break;
                entries = grown;
                cap *= 2;
            }
            /* Grow BEFORE writing the row: writing entries[n] at n == cap ran
             * past the allocation and the realloc copy dropped the path. */
            if (RegOpenKeyExW( roots[r], key, 0, KEY_READ, &pkg ) != ERROR_SUCCESS) continue;
            size = sizeof( entries[n].path );
            type = 0;
            entries[n].path[0] = 0;
            RegQueryValueExW( pkg, L"PackagePath", NULL, &type, (BYTE *)&entries[n].path, &size );
            RegCloseKey( pkg );
            lstrcpyW( entries[n].full_name, name );
            n++;
        }
        RegCloseKey( hkey );
    }
    if (!n)
    {
        HeapFree( GetProcessHeap(), 0, entries );
        entries = NULL;
    }
    *entries_out = entries;
    return n;
}

/* The family name (Name_PublisherId) of a package full name. */
static void family_from_full_name( const WCHAR *full, WCHAR *family, DWORD cch )
{
    const WCHAR *version, *publisher;

    if (!(version = wcschr( full, L'_' )) || !(publisher = wcsrchr( version, L'_' )) || publisher == version)
    {
        lstrcpynW( family, full, cch );
        return;
    }
    lstrcpynW( family, full, (version - full) + 1 );
    lstrcatW( family, L"_" );
    lstrcatW( family, publisher + 1 );
}

/* The registered framework the app pins: the WindowsAppRuntime framework of the
 * AppModel registration, the first framework registered if there is no
 * WindowsAppRuntime package, and nothing when the plane is empty. The
 * DeploymentPackage and the PackageGraph enumerate the same entry, so
 * DeploymentPackage.Id is a name the graph also reports. */
static const WCHAR winappsdk_family_prefix[] = L"Microsoft.WindowsAppRuntime.";

static BOOL winappsdk_framework( struct framework_entry *out )
{
    struct framework_entry *entries;
    UINT32 n = enum_framework_packages( &entries ), i;

    if (!n) return FALSE;
    for (i = 0; i < n; i++)
        if (!wcsncmp( entries[i].full_name, winappsdk_family_prefix, lstrlenW( winappsdk_family_prefix ) )) break;
    *out = entries[i < n ? i : 0];
    HeapFree( GetProcessHeap(), 0, entries );
    return TRUE;
}

/* DeploymentPackage.Id is the framework's package full name as registered. */
static HRESULT WINAPI deployment_package_get_Id( void *iface, HSTRING *id )
{
    struct framework_entry fw;

    if (!id) return S_OK;
    if (winappsdk_framework( &fw ))
        return WindowsCreateString( fw.full_name, lstrlenW( fw.full_name ), id );
    return WindowsCreateString( L"Microsoft.WindowsAppRuntime.1.6", 31, id );
}
static HRESULT WINAPI deployment_package_get_InstalledPath( void *iface, HSTRING *path )
{
    struct framework_entry fw;

    if (!path) return S_OK;
    if (winappsdk_framework( &fw ) && fw.path[0])
        return WindowsCreateString( fw.path, lstrlenW( fw.path ), path );
    return WindowsCreateString( L"C:\\Program Files\\WindowsApps\\Stub_1.0.0.0_x64__8wekyb3d8bbwe", 57, path );
}
static HRESULT WINAPI deployment_package_get_IsFramework( void *iface, BOOL *ret ) { if (ret) *ret = TRUE; return S_OK; }
/* The version field of a registered package full name (Name_V.V.V.V_arch_pub). */
static void fill_package_version( const WCHAR *full_name, struct PackageVersion *version )
{
    const UINT16 *fields[4] = { &version->Major, &version->Minor, &version->Build, &version->Revision };
    SIZE_T i;
    WCHAR *end;
    const WCHAR *v;

    version->Major = 1, version->Minor = 0, version->Build = 0, version->Revision = 0;
    if (!(v = wcschr( full_name, L'_' ))) return;
    v++;
    for (i = 0; i < 4; i++)
    {
        *(UINT16 *)fields[i] = (UINT16)wcstol( v, &end, 10 );
        if (*end != L'.') break;
        v = end + 1;
    }
}

static HRESULT WINAPI deployment_package_get_Version( void *iface, struct PackageVersion *version )
{
    struct framework_entry fw;

    if (!version) return S_OK;
    version->Major = 1, version->Minor = 0, version->Build = 0, version->Revision = 0;
    if (winappsdk_framework( &fw )) fill_package_version( fw.full_name, version );
    return S_OK;
}

static const void *deployment_package_vtbl[] =
{
    winappsdk_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    deployment_package_get_Id,
    deployment_package_get_InstalledPath,
    deployment_package_get_IsFramework,
    deployment_package_get_Version,
};

static struct winappsdk_class deployment_package_obj =
    { deployment_package_vtbl, L"Microsoft.Windows.ApplicationModel.WindowsAppRuntime.DeploymentPackage" };

/* DeploymentResult: Status (stub answers IdenticalPackageAvailable) + package. */
static HRESULT WINAPI deployment_result_get_DeploymentPackage( void *iface, void **package )
{
    if (package) *package = &deployment_package_obj;
    return S_OK;
}
static HRESULT WINAPI deployment_result_get_Status( void *iface, UINT32 *status ) { if (status) *status = 1 /* IdenticalPackageAvailable */; return S_OK; }

static const void *deployment_result_vtbl[] =
{
    winappsdk_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    deployment_result_get_DeploymentPackage,
    deployment_result_get_Status,
};

/* Completed IAsyncOperationWithProgress<DeploymentResult, DeploymentProgress>
 * the DeploymentManager Ensure* methods answer; fires the handler on
 * put_Completed like the StartupTask async above. */
struct winappsdk_async
{
    const void *vtbl;
    const void *vtbl_async_info;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry winappsdk_async_faces[] =
{
    { NULL, offsetof( struct winappsdk_async, vtbl ) },
    { &IID_IAsyncInfo, offsetof( struct winappsdk_async, vtbl_async_info ) },
};
static const GUID *const winappsdk_async_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerManager_local,
    &IID_IReferenceTrackerTarget_local,
    &IID_IMarshal,
    &IID_IWeakReferenceSource_local,
};
static const struct winrt_type winappsdk_async_type =
{
    "Windows.Foundation.IAsyncOperationWithProgress",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_FIXED,
    NULL, NULL,
    winappsdk_async_reject_iids, ARRAY_SIZE( winappsdk_async_reject_iids ),
    winappsdk_async_faces, ARRAY_SIZE( winappsdk_async_faces ),
};

static HRESULT WINAPI winappsdk_async_any_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct winappsdk_async *async = CONTAINING_RECORD( obj, struct winappsdk_async, core );
    if (out) *out = (void *)&async->vtbl;
    winrt_obj_addref( obj );
    return S_OK;
}

static inline struct winappsdk_async *winappsdk_async_from_info( void *iface )
{
    return (struct winappsdk_async *)((char *)iface - offsetof(struct winappsdk_async, vtbl_async_info));
}

static HRESULT WINAPI winappsdk_async_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winappsdk_async *async = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &async->core, async->core.base, iid, out );
}
static HRESULT WINAPI winappsdk_async_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.IAsyncOperationWithProgress";
    return WindowsCreateString( cls, ARRAYSIZE(cls) - 1, n );
}
static HRESULT WINAPI winappsdk_async_put_Completed( void *iface, void *handler )
{
    if (handler)
    {
        void **vtbl = *(void ***)handler;
        HRESULT (STDMETHODCALLTYPE *invoke)(void *, void *, UINT32) = (void *)vtbl[3];
        if (invoke) invoke( handler, iface, 1 /* AsyncStatus_Completed */ );
    }
    return S_OK;
}
static HRESULT WINAPI winappsdk_async_get_Completed( void *iface, void **handler ) { if (handler) *handler = NULL; return S_OK; }
static HRESULT WINAPI winappsdk_async_GetResults( void *iface, void **results ) { if (results) *results = &deployment_result_obj; return S_OK; }
static HRESULT WINAPI winappsdk_async_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI winappsdk_async_get_Status( void *iface, UINT32 *status ) { if (status) *status = 1 /* Completed */; return S_OK; }
static HRESULT WINAPI winappsdk_async_get_ErrorCode( void *iface, HRESULT *code ) { if (code) *code = S_OK; return S_OK; }
static HRESULT WINAPI winappsdk_async_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI winappsdk_async_Close( void *iface ) { return S_OK; }

static HRESULT WINAPI winappsdk_async_info_QueryInterface( void *iface, REFIID iid, void **out )
{
    return winappsdk_async_QueryInterface( winappsdk_async_from_info( iface ), iid, out );
}
static ULONG WINAPI winappsdk_async_info_AddRef( void *iface )
{
    return winappsdk_AddRef( winappsdk_async_from_info( iface ) );
}
static ULONG WINAPI winappsdk_async_info_Release( void *iface )
{
    return winappsdk_Release( winappsdk_async_from_info( iface ) );
}
static HRESULT WINAPI winappsdk_async_info_GetIids( void *iface, ULONG *c, IID **i )
{
    return winappsdk_GetIids( winappsdk_async_from_info( iface ), c, i );
}
static HRESULT WINAPI winappsdk_async_info_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return winappsdk_async_GetRuntimeClassName( winappsdk_async_from_info( iface ), n );
}
static HRESULT WINAPI winappsdk_async_info_GetTrustLevel( void *iface, TrustLevel *l )
{
    return winappsdk_GetTrustLevel( winappsdk_async_from_info( iface ), l );
}

static const void *winappsdk_async_vtbl[] =
{
    winappsdk_async_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_async_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    winappsdk_async_put_Completed,
    winappsdk_async_get_Completed,
    winappsdk_async_GetResults,
};

static const void *winappsdk_async_info_vtbl[] =
{
    winappsdk_async_info_QueryInterface,
    winappsdk_async_info_AddRef,
    winappsdk_async_info_Release,
    winappsdk_async_info_GetIids,
    winappsdk_async_info_GetRuntimeClassName,
    winappsdk_async_info_GetTrustLevel,
    winappsdk_async_get_Id,
    winappsdk_async_get_Status,
    winappsdk_async_get_ErrorCode,
    winappsdk_async_Cancel,
    winappsdk_async_Close,
};

static struct winappsdk_async deployment_async_inst = { winappsdk_async_vtbl, winappsdk_async_info_vtbl };

static HRESULT WINAPI deployment_manager_Ensure( void *iface, void **op ) { if (op) *op = &deployment_async_inst; return S_OK; }
static HRESULT WINAPI deployment_manager_get_CurrentPackages( void *iface, void **op );
static HRESULT WINAPI deployment_manager_factory_get_Current( void *iface, void **manager );

static const void *deployment_manager_vtbl[] =
{
    winappsdk_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    deployment_manager_Ensure,     /* EnsureCurrentApplicationDeployedAsync */
    deployment_manager_Ensure,     /* EnsureLatestAsync */
    deployment_manager_get_CurrentPackages, /* CurrentPackages (1.7) */
    winappsdk_zero_out,
};

static HRESULT WINAPI deployment_manager_factory_GetCurrent( void *iface, void **result )
{
    if (result) *result = &deployment_result_obj;
    return S_OK;
}

static const void *deployment_manager_factory_vtbl[] =
{
    winappsdk_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_factory_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    winappsdk_factory_ActivateInstance,
    deployment_manager_factory_GetCurrent,
    deployment_manager_factory_get_Current,  /* IDeploymentManagerStatics2::get_Current (1.4) */
};

static struct winappsdk_class deployment_manager_obj =
{
    deployment_manager_vtbl, L"Microsoft.Windows.ApplicationModel.WindowsAppRuntime.DeploymentManager"
};
struct winappsdk_factory deployment_manager_factory =
{
    deployment_manager_factory_vtbl, &deployment_manager_obj
};

/* DeploymentManager.Current / CurrentPackages --------------------------------
 *
 * Current is the 1.4 statics property the projection reaches first; the instance's
 * CurrentPackages (1.7) is a born-completed IAsyncOperation over an
 * IVectorView<PackageDependencyPackageInfo>, one row per registered framework
 * package on the AppModel plane above -- the same enumeration the PackageGraph
 * iterable and DeploymentPackage.Id answer, so Package.Current dependents read one
 * deployment view, not two. A row is a PackageDependencyPackageInfo: its
 * DependencyPackageInfo names the family (Dependency), the package full name
 * (PackageId) and path straight from the registry; its Package is a
 * Windows.ApplicationModel.Package face carrying the same identity -- Id.FullName,
 * Id.Version parsed from it, InstalledLocation as a file:/// URI, IsFramework.
 *
 * The rows are per-snapshot heap objects (unlike the class singletons above): the
 * enumeration is a picture of the registry taken at the call, and the last
 * reference to a row frees it. Slots follow the WinAppSDK metadata order:
 * IPackageDependencyPackageInfo { DependencyPackageInfo, Package },
 * IDependencyPackageInfo { Dependency, PackageId, PackagePath, Version },
 * IPackage { Id, InstalledLocation, IsFramework, IsResourcePackage, ... },
 * IPackageId { FullName, FamilyName, PublisherId, Version, Architecture, ... },
 * IVectorView { GetAt, Size, IndexOf, GetMany }. */

struct fw_face
{
    const void *vtbl;
    const WCHAR *name;
    struct winrt_obj core;
    struct framework_entry fw;
};

static void WINAPI fw_face_destroy( struct winrt_obj *obj )
{
    HeapFree( GetProcessHeap(), 0, CONTAINING_RECORD( obj, struct fw_face, core ) );
}

static const struct winrt_flat_face_entry fw_face_faces[] =
{
    { NULL, offsetof( struct fw_face, vtbl ) },
};
static const struct winrt_type fw_face_type =
{
    "Windows.ApplicationModel.Package",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, fw_face_destroy, NULL, 0,
    fw_face_faces, ARRAY_SIZE( fw_face_faces ),
};

static HRESULT WINAPI fw_face_any_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct fw_face *face = CONTAINING_RECORD( obj, struct fw_face, core );
    if (out) *out = (void *)&face->vtbl;
    winrt_obj_addref( obj );
    return S_OK;
}

static const void *package_dependency_package_info_vtbl[];
static const void *dependency_package_info_vtbl[];
static const void *fw_package_vtbl[];
static const void *fw_package_id_vtbl[];
static const void *fw_uri_vtbl[];
static const void *packages_async_vtbl[];

static const WCHAR package_dependency_package_info_class[] =
    L"Microsoft.Windows.ApplicationModel.WindowsAppRuntime.PackageDependencyPackageInfo";
static const WCHAR dependency_package_info_class[] =
    L"Microsoft.Windows.ApplicationModel.PackageGraph.DependencyPackageInfo";
static const WCHAR fw_package_class[] = L"Windows.ApplicationModel.Package";
static const WCHAR fw_package_id_class[] = L"Windows.ApplicationModel.PackageId";
static const WCHAR fw_uri_class[] = L"Windows.Foundation.Uri";
static const WCHAR packages_view_class[] =
    L"Windows.Foundation.Collections.IVectorView`1<Microsoft.Windows.ApplicationModel.WindowsAppRuntime.PackageDependencyPackageInfo>";
static const WCHAR packages_async_class[] =
    L"Windows.Foundation.IAsyncOperation`1<Windows.Foundation.Collections.IVectorView`1<"
    L"Microsoft.Windows.ApplicationModel.WindowsAppRuntime.PackageDependencyPackageInfo>>";

static HRESULT WINAPI fw_face_QueryInterface( struct fw_face *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    return winrt_obj_qi( &iface->core, iface->core.base, iid, out );
}
static ULONG WINAPI fw_face_AddRef( struct fw_face *iface ) { return winrt_obj_addref( &iface->core ); }
static ULONG WINAPI fw_face_Release( struct fw_face *iface ) { return winrt_obj_release( &iface->core ); }
static HRESULT WINAPI fw_face_GetRuntimeClassName( struct fw_face *iface, HSTRING *name )
{
    return WindowsCreateString( iface->name, lstrlenW( iface->name ), name );
}

static struct fw_face *fw_face_create( const void *vtbl, const WCHAR *name, const struct framework_entry *fw )
{
    struct fw_face *face = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*face) );

    if (!face) return NULL;
    face->vtbl = vtbl;
    face->name = name;
    winrt_obj_init_flat( &face->core, &fw_face_type, &face->vtbl );
    face->core.tracker_face = fw_face_any_face;
    if (fw) face->fw = *fw;
    return face;
}

static HRESULT WINAPI fw_hstring( const WCHAR *value, HSTRING *out )
{
    if (!out) return S_OK;
    *out = NULL;
    if (!value[0]) return S_OK;
    return WindowsCreateString( value, lstrlenW( value ), out );
}

/* IDependencyPackageInfo (Microsoft.Windows.ApplicationModel.PackageGraph). */
static HRESULT WINAPI dep_package_info_get_Dependency( struct fw_face *iface, void **dep )
{
    struct package_dependency *d;

    if (!dep) return S_OK;
    *dep = NULL;
    if (!(d = HeapAlloc( GetProcessHeap(), 0, sizeof(*d) ))) return E_OUTOFMEMORY;
    d->cls.vtbl = package_dependency_vtbl;
    d->cls.name = PACKAGE_DEPENDENCY_CLASS;
    init_package_dependency( d );  /* the caller's reference; the row owns none */
    family_from_full_name( iface->fw.full_name, d->family, ARRAY_SIZE(d->family) );
    *dep = d;
    return S_OK;
}
static HRESULT WINAPI dep_package_info_get_PackageId( struct fw_face *iface, HSTRING *id )
{
    return fw_hstring( iface->fw.full_name, id );
}
static HRESULT WINAPI dep_package_info_get_PackagePath( struct fw_face *iface, HSTRING *path )
{
    return fw_hstring( iface->fw.path, path );
}
static HRESULT WINAPI dep_package_info_get_Version( struct fw_face *iface, struct PackageVersion *version )
{
    if (version) fill_package_version( iface->fw.full_name, version );
    return S_OK;
}

/* IPackageId: the registry identity, Name_PublisherId split out of the full name. */
static HRESULT WINAPI fw_package_id_get_FullName( struct fw_face *iface, HSTRING *value )
{
    return fw_hstring( iface->fw.full_name, value );
}
static HRESULT WINAPI fw_package_id_get_FamilyName( struct fw_face *iface, HSTRING *value )
{
    WCHAR family[128];

    family_from_full_name( iface->fw.full_name, family, ARRAY_SIZE(family) );
    return fw_hstring( family, value );
}
static HRESULT WINAPI fw_package_id_get_PublisherId( struct fw_face *iface, HSTRING *value )
{
    const WCHAR *publisher = wcsrchr( iface->fw.full_name, L'_' );

    return fw_hstring( publisher ? publisher + 1 : L"", value );
}
static HRESULT WINAPI fw_package_id_get_Version( struct fw_face *iface, struct PackageVersion *version )
{
    if (version) fill_package_version( iface->fw.full_name, version );
    return S_OK;
}
static HRESULT WINAPI fw_package_id_get_Architecture( struct fw_face *iface, UINT32 *value )
{
    if (value) *value = 5; /* PackageArchitecture_X64: the prefix is x64 */
    return S_OK;
}

/* Windows.Foundation.Uri face for InstalledLocation: file:///<PackagePath>. */
static HRESULT WINAPI fw_uri_get_AbsoluteUri( struct fw_face *iface, HSTRING *value )
{
    WCHAR uri[MAX_PATH + 16];

    if (!value) return S_OK;
    *value = NULL;
    if (!iface->fw.path[0]) return S_OK;
    lstrcpyW( uri, L"file:///" );
    lstrcatW( uri, iface->fw.path );
    return WindowsCreateString( uri, lstrlenW( uri ), value );
}

/* IPackage: the framework package as Package.Current dependents see it. */
static HRESULT WINAPI fw_package_get_Id( struct fw_face *iface, void **id )
{
    struct fw_face *face;

    if (!id) return S_OK;
    *id = NULL;
    if (!(face = fw_face_create( fw_package_id_vtbl, fw_package_id_class, &iface->fw ))) return E_OUTOFMEMORY;
    *id = face;
    return S_OK;
}
static HRESULT WINAPI fw_package_get_InstalledLocation( struct fw_face *iface, void **uri )
{
    struct fw_face *face;

    if (!uri) return S_OK;
    *uri = NULL;
    if (!(face = fw_face_create( fw_uri_vtbl, fw_uri_class, &iface->fw ))) return E_OUTOFMEMORY;
    *uri = face;
    return S_OK;
}
static HRESULT WINAPI fw_package_get_IsFramework( struct fw_face *iface, BOOL *ret ) { if (ret) *ret = TRUE; return S_OK; }

/* IPackageDependencyPackageInfo: the graph row + the deployment row. */
static HRESULT WINAPI package_info_get_DependencyPackageInfo( struct fw_face *iface, void **info )
{
    struct fw_face *face;

    if (!info) return S_OK;
    *info = NULL;
    if (!(face = fw_face_create( dependency_package_info_vtbl, dependency_package_info_class, &iface->fw )))
        return E_OUTOFMEMORY;
    *info = face;
    return S_OK;
}
static HRESULT WINAPI package_info_get_Package( struct fw_face *iface, void **package )
{
    struct fw_face *face;

    if (!package) return S_OK;
    *package = NULL;
    if (!(face = fw_face_create( fw_package_vtbl, fw_package_class, &iface->fw ))) return E_OUTOFMEMORY;
    *package = face;
    return S_OK;
}

/* IVectorView<PackageDependencyPackageInfo>: the snapshot. */
struct packages_view
{
    const void *vtbl;
    struct winrt_obj core;
    struct fw_face **items;
    UINT32 count;
};

static HRESULT packages_view_create( void **out );

static void WINAPI packages_view_destroy( struct winrt_obj *obj )
{
    struct packages_view *view = CONTAINING_RECORD( obj, struct packages_view, core );
    UINT32 i;

    for (i = 0; i < view->count; i++) fw_face_Release( view->items[i] );
    HeapFree( GetProcessHeap(), 0, view->items );
    HeapFree( GetProcessHeap(), 0, view );
}

static const struct winrt_flat_face_entry packages_view_faces[] =
{
    { NULL, offsetof( struct packages_view, vtbl ) },
};
static const struct winrt_type packages_view_type =
{
    "Windows.Foundation.Collections.IVectorView`1<Microsoft.Windows.ApplicationModel.WindowsAppRuntime.PackageDependencyPackageInfo>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, packages_view_destroy, NULL, 0,
    packages_view_faces, ARRAY_SIZE( packages_view_faces ),
};

static HRESULT WINAPI packages_view_any_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct packages_view *view = CONTAINING_RECORD( obj, struct packages_view, core );
    if (out) *out = (void *)&view->vtbl;
    winrt_obj_addref( obj );
    return S_OK;
}

/* The async face is born completed; the view is the snapshot taken at GetResults. */
static HRESULT WINAPI packages_async_put_Completed( struct fw_face *iface, void *handler )
{
    if (handler)
    {
        void **vtbl = *(void ***)handler;
        HRESULT (STDMETHODCALLTYPE *invoke)(void *, void *, UINT32) = (void *)vtbl[3];
        if (invoke) invoke( handler, iface, 1 /* AsyncStatus_Completed */ );
    }
    return S_OK;
}
static HRESULT WINAPI packages_async_get_Completed( struct fw_face *iface, void **handler ) { if (handler) *handler = NULL; return S_OK; }
static HRESULT WINAPI packages_async_GetResults( struct fw_face *iface, void **results )
{
    if (!results) return E_INVALIDARG;
    *results = NULL;
    return packages_view_create( results );
}
static HRESULT WINAPI packages_async_get_Id( struct fw_face *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI packages_async_get_Status( struct fw_face *iface, UINT32 *status ) { if (status) *status = 1; return S_OK; }
static HRESULT WINAPI packages_async_get_ErrorCode( struct fw_face *iface, HRESULT *code ) { if (code) *code = S_OK; return S_OK; }

static HRESULT WINAPI packages_view_GetAt( struct packages_view *iface, UINT32 index, void **item )
{
    if (!item) return E_INVALIDARG;
    if (index >= iface->count) return E_BOUNDS;
    *item = iface->items[index];
    winrt_obj_addref( &((struct fw_face *)*item)->core );
    return S_OK;
}
static HRESULT WINAPI packages_view_get_Size( struct packages_view *iface, UINT32 *size )
{
    if (size) *size = iface->count;
    return S_OK;
}
static HRESULT WINAPI packages_view_IndexOf( struct packages_view *iface, void *item, UINT32 *index, BOOL *found )
{
    UINT32 i;

    if (index) *index = 0;
    if (!found) return S_OK;
    *found = FALSE;
    for (i = 0; i < iface->count; i++)
        if (iface->items[i] == item) { *index = i; *found = TRUE; break; }
    return S_OK;
}
static HRESULT WINAPI packages_view_GetMany( struct packages_view *iface, UINT32 start, UINT32 capacity, void **items,
                                             UINT32 *written )
{
    UINT32 n = 0;

    if (!written) return E_INVALIDARG;
    *written = 0;
    while (start + n < iface->count && n < capacity)
    {
        if (items)
        {
            items[n] = iface->items[start + n];
            winrt_obj_addref( &((struct fw_face *)items[n])->core );
        }
        n++;
    }
    *written = n;
    return S_OK;
}
static ULONG WINAPI packages_view_AddRef( struct packages_view *iface ) { return winrt_obj_addref( &iface->core ); }
static ULONG WINAPI packages_view_Release( struct packages_view *iface ) { return winrt_obj_release( &iface->core ); }
static HRESULT WINAPI packages_view_QueryInterface( struct packages_view *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    return winrt_obj_qi( &iface->core, iface->core.base, iid, out );
}
static HRESULT WINAPI packages_view_GetRuntimeClassName( struct packages_view *iface, HSTRING *name )
{
    return WindowsCreateString( packages_view_class, lstrlenW( packages_view_class ), name );
}

static const void *packages_view_vtbl[] =
{
    packages_view_QueryInterface,
    packages_view_AddRef,
    packages_view_Release,
    winappsdk_GetIids,
    packages_view_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    packages_view_GetAt,
    packages_view_get_Size,
    packages_view_IndexOf,
    packages_view_GetMany,
};

static HRESULT packages_view_create( void **out )
{
    struct framework_entry *entries;
    struct packages_view *view;
    UINT32 n, i;

    if (!(view = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*view) ))) return E_OUTOFMEMORY;
    view->vtbl = packages_view_vtbl;
    winrt_obj_init_flat( &view->core, &packages_view_type, &view->vtbl );
    view->core.tracker_face = packages_view_any_face;

    n = enum_framework_packages( &entries );
    if (n && !(view->items = HeapAlloc( GetProcessHeap(), 0, n * sizeof(*view->items) )))
    {
        HeapFree( GetProcessHeap(), 0, entries );
        HeapFree( GetProcessHeap(), 0, view );
        return E_OUTOFMEMORY;
    }
    for (i = 0; i < n; i++)
    {
        if (!(view->items[i] = fw_face_create( package_dependency_package_info_vtbl,
                                               package_dependency_package_info_class, &entries[i] )))
        {
            packages_view_Release( view );
            return E_OUTOFMEMORY;
        }
        view->count++;
    }
    HeapFree( GetProcessHeap(), 0, entries );
    *out = view;
    return S_OK;
}

static HRESULT deployment_manager_get_CurrentPackages_impl( void **op );

static const void *dependency_package_info_vtbl[] =
{
    fw_face_QueryInterface,
    fw_face_AddRef,
    fw_face_Release,
    winappsdk_GetIids,
    fw_face_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    dep_package_info_get_Dependency,
    dep_package_info_get_PackageId,
    dep_package_info_get_PackagePath,
    dep_package_info_get_Version,
};

static const void *fw_package_vtbl[] =
{
    fw_face_QueryInterface,
    fw_face_AddRef,
    fw_face_Release,
    winappsdk_GetIids,
    fw_face_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    fw_package_get_Id,
    fw_package_get_InstalledLocation,
    fw_package_get_IsFramework,
    winappsdk_zero_out,          /* IsResourcePackage */
};

static const void *fw_package_id_vtbl[] =
{
    fw_face_QueryInterface,
    fw_face_AddRef,
    fw_face_Release,
    winappsdk_GetIids,
    fw_face_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    fw_package_id_get_FullName,
    fw_package_id_get_FamilyName,
    fw_package_id_get_PublisherId,
    fw_package_id_get_Version,
    fw_package_id_get_Architecture,
    winappsdk_zero_out,          /* ResourceId */
    winappsdk_zero_out,          /* RelativeId */
};

static const void *fw_uri_vtbl[] =
{
    fw_face_QueryInterface,
    fw_face_AddRef,
    fw_face_Release,
    winappsdk_GetIids,
    fw_face_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    fw_uri_get_AbsoluteUri,
    winappsdk_zero_out,          /* RelativeUri */
    winappsdk_zero_out,          /* AbsoluteCanonicalUri */
    winappsdk_zero_out,          /* DisplayUri */
    winappsdk_zero_out,          /* DisplaySpecifiedUri */
};

static const void *package_dependency_package_info_vtbl[] =
{
    fw_face_QueryInterface,
    fw_face_AddRef,
    fw_face_Release,
    winappsdk_GetIids,
    fw_face_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    package_info_get_DependencyPackageInfo,
    package_info_get_Package,
};

/* IAsyncOperation<IVectorView<PackageDependencyPackageInfo>>: born completed;
 * one per CurrentPackages call, GetResults takes a fresh snapshot. */
static const void *packages_async_vtbl[] =
{
    fw_face_QueryInterface,
    fw_face_AddRef,
    fw_face_Release,
    winappsdk_GetIids,
    fw_face_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    packages_async_put_Completed,
    packages_async_get_Completed,
    packages_async_GetResults,
    packages_async_get_Id,
    packages_async_get_Status,
    packages_async_get_ErrorCode,
    winappsdk_zero_out,          /* Cancel (one-arg shape answers fine) */
    winappsdk_zero_out,          /* Close */
};

static HRESULT deployment_manager_get_CurrentPackages_impl( void **op )
{
    struct fw_face *face;

    if (!(face = fw_face_create( packages_async_vtbl, packages_async_class, NULL ))) return E_OUTOFMEMORY;
    *op = face;
    return S_OK;
}

static HRESULT WINAPI deployment_manager_get_CurrentPackages( void *iface, void **op )
{
    if (!op) return E_INVALIDARG;
    *op = NULL;
    return deployment_manager_get_CurrentPackages_impl( op );
}

static HRESULT WINAPI deployment_manager_factory_get_Current( void *iface, void **manager )
{
    if (manager) *manager = &deployment_manager_obj;
    return S_OK;
}

/* The context's PackageGraph face: IIterable<PackageDependency> over the
 * registered framework packages (the AppModel plane above), so the dependency
 * graph enumerates the same packages the identity APIs answer -- the
 * DeploymentPackage.Id is one of the names it reports. First() takes a fresh
 * snapshot; the iterator owns one PackageDependency element per framework. */
struct package_graph_iterator
{
    struct winappsdk_class cls;
    struct package_dependency **items;
    UINT32 count, index;
};

static const WCHAR package_graph_iterator_class[] =
    L"Windows.Foundation.Collections.IIterator`1<Microsoft.Windows.ApplicationModel.DynamicDependency.PackageDependency>";

static HRESULT WINAPI package_graph_iterator_get_Current( void *iface, void **item )
{
    struct package_graph_iterator *iter = iface;

    struct package_dependency *dep;

    if (!item) return E_INVALIDARG;
    dep = iter->index < iter->count ? iter->items[iter->index] : NULL;
    if (dep) winrt_obj_addref( &dep->cls.core );
    *item = dep;
    return S_OK;
}
static HRESULT WINAPI package_graph_iterator_get_HasCurrent( void *iface, BOOL *ret )
{
    struct package_graph_iterator *iter = iface;

    if (ret) *ret = iter->index < iter->count;
    return S_OK;
}
static HRESULT WINAPI package_graph_iterator_MoveNext( void *iface, BOOL *ret )
{
    struct package_graph_iterator *iter = iface;

    if (iter->index < iter->count) iter->index++;
    if (ret) *ret = iter->index < iter->count;
    return S_OK;
}
static HRESULT WINAPI package_graph_iterator_GetMany( void *iface, UINT32 size, void *items, UINT32 *count )
{
    struct package_graph_iterator *iter = iface;
    UINT32 n = 0;

    if (!count) return E_INVALIDARG;
    while (n < size && iter->index < iter->count)
    {
        if (items)
        {
            struct package_dependency **out = items;
            out[n] = iter->items[iter->index];
            winrt_obj_addref( &out[n]->cls.core );
        }
        n++, iter->index++;
    }
    *count = n;
    return S_OK;
}

static ULONG WINAPI package_graph_iterator_AddRef( void *iface )
{
    struct package_graph_iterator *iter = iface;

    return winrt_obj_addref( &iter->cls.core );
}
static ULONG WINAPI package_graph_iterator_Release( void *iface )
{
    struct package_graph_iterator *iter = iface;
    LONG ref = InterlockedDecrement( &iter->cls.core.refs );

    if (!ref)
    {
        UINT32 i;
        for (i = 0; i < iter->count; i++) winrt_obj_release( &iter->items[i]->cls.core );
        HeapFree( GetProcessHeap(), 0, iter->items );
        HeapFree( GetProcessHeap(), 0, iter );
    }
    return ref;
}

static const void *package_graph_iterator_vtbl[] =
{
    winappsdk_QueryInterface,
    package_graph_iterator_AddRef,
    package_graph_iterator_Release,
    winappsdk_GetIids,
    winappsdk_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    package_graph_iterator_get_Current,
    package_graph_iterator_get_HasCurrent,
    package_graph_iterator_MoveNext,
    package_graph_iterator_GetMany,
};

static HRESULT WINAPI package_graph_First( void *iface, void **iterator )
{
    struct framework_entry *entries;
    struct package_graph_iterator *iter;
    UINT32 n, i;

    TRACE( "iface %p, iterator %p.\n", iface, iterator );

    if (!iterator) return E_INVALIDARG;
    *iterator = NULL;
    if (!(iter = HeapAlloc( GetProcessHeap(), 0, sizeof(*iter) ))) return E_OUTOFMEMORY;
    iter->cls.vtbl = package_graph_iterator_vtbl;
    iter->cls.name = package_graph_iterator_class;
    winappsdk_class_object_init( &iter->cls );
    iter->items = NULL;
    iter->count = iter->index = 0;

    n = enum_framework_packages( &entries );
    if (n && !(iter->items = HeapAlloc( GetProcessHeap(), 0, n * sizeof(*iter->items) )))
    {
        HeapFree( GetProcessHeap(), 0, entries );
        HeapFree( GetProcessHeap(), 0, iter );
        return E_OUTOFMEMORY;
    }
    for (i = 0; i < n; i++)
    {
        struct package_dependency *dep = HeapAlloc( GetProcessHeap(), 0, sizeof(*dep) );

        if (!dep)
        {
            package_graph_iterator_Release( iter );
            return E_OUTOFMEMORY;
        }
        dep->cls.vtbl = package_dependency_vtbl;
        dep->cls.name = PACKAGE_DEPENDENCY_CLASS;
        init_package_dependency( dep );  /* the iterator's reference; the face hands out its own */
        family_from_full_name( entries[i].full_name, dep->family, ARRAY_SIZE(dep->family) );
        iter->items[iter->count++] = dep;
    }
    HeapFree( GetProcessHeap(), 0, entries );
    *iterator = iter;
    return S_OK;
}

static const void *package_graph_vtbl[] =
{
    winappsdk_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    package_graph_First,
};

static struct winappsdk_class package_graph_obj =
    { package_graph_vtbl, L"Windows.Foundation.Collections.IIterable`1<Microsoft.Windows.ApplicationModel.DynamicDependency.PackageDependency>" };

/* PackageDependencyContext: ContextToken (one installed dependency = token 1),
 * the PackageDependency it points at, and the PackageGraph iterable. */
static HRESULT WINAPI package_dependency_context_get_ContextToken( void *iface, INT32 *token ) { if (token) *token = 1; return S_OK; }
static HRESULT WINAPI package_dependency_context_get_PackageDependency( void *iface, void **dep )
{
    if (dep) *dep = &package_dependency_obj;
    return S_OK;
}
static HRESULT WINAPI package_dependency_context_get_PackageGraph( void *iface, void **graph )
{
    if (graph) *graph = &package_graph_obj;
    return S_OK;
}

static const void *package_dependency_context_vtbl[] =
{
    winappsdk_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    package_dependency_context_get_ContextToken,
    package_dependency_context_get_PackageDependency,
    package_dependency_context_get_PackageGraph,
    winappsdk_zero_out,
};

/* PackageDependency: the framework family it names. GetDefault/GetAdjacent
 * answer the WinAppSDK EmojiData framework the projection pins (the static
 * singleton below); the PackageGraph hands out one of these per registered
 * framework package, its Name that package's family. The singleton is static,
 * the graph's elements are heap blocks the last reference releases. */
static HRESULT WINAPI package_dependency_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct package_dependency *dep = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &dep->cls.core, dep->cls.core.base, iid, out );
}
static ULONG WINAPI package_dependency_AddRef( void *iface )
{
    struct package_dependency *dep = iface;

    return winrt_obj_addref( &dep->cls.core );
}
static ULONG WINAPI package_dependency_Release( void *iface )
{
    struct package_dependency *dep = iface;
    return winrt_obj_release( &dep->cls.core );
}
static HRESULT WINAPI package_dependency_get_Context( void *iface, void **context )
{
    if (context) *context = &package_dependency_context_obj;
    return S_OK;
}
static HRESULT WINAPI package_dependency_get_Name( void *iface, HSTRING *name )
{
    const struct package_dependency *dep = iface;

    if (name) return WindowsCreateString( dep->family, lstrlenW( dep->family ), name );
    return S_OK;
}

static const void *package_dependency_vtbl[] =
{
    package_dependency_QueryInterface,
    package_dependency_AddRef,
    package_dependency_Release,
    winappsdk_GetIids,
    winappsdk_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    package_dependency_get_Context,
    package_dependency_get_Name,
};

static HRESULT WINAPI package_dependency_factory_AddPackageDependency( void *iface, HSTRING family_name, void **context )
{
    if (context) *context = &package_dependency_context_obj;
    return S_OK;
}
static HRESULT WINAPI package_dependency_factory_AddPackageDependencyWithApplicabilityFilters( void *iface, void *args, void **context )
{
    if (context) *context = &package_dependency_context_obj;
    return S_OK;
}
static HRESULT WINAPI package_dependency_factory_CreatePackageDependency( void *iface, void *args, void **context )
{
    if (context) *context = &package_dependency_context_obj;
    return S_OK;
}
static HRESULT WINAPI package_dependency_factory_GetAdjacent( void *iface, HSTRING family_name, void **dep )
{
    if (dep) *dep = &package_dependency_obj;
    return S_OK;
}
static HRESULT WINAPI package_dependency_factory_GetDefault( void *iface, void **dep )
{
    if (dep) *dep = &package_dependency_obj;
    return S_OK;
}

static const void *package_dependency_factory_vtbl[] =
{
    winappsdk_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_factory_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    winappsdk_factory_ActivateInstance,
    package_dependency_factory_AddPackageDependency,
    package_dependency_factory_AddPackageDependencyWithApplicabilityFilters,
    package_dependency_factory_CreatePackageDependency,
    package_dependency_factory_GetAdjacent,
    package_dependency_factory_GetDefault,
};

/* AddPackageDependencyOptions: DependencyKinds, PackageDependencyRank, Rank. */
static HRESULT WINAPI add_options_get_DependencyKinds( void *iface, UINT32 *kinds ) { if (kinds) *kinds = 0; return S_OK; }
static HRESULT WINAPI add_options_put_DependencyKinds( void *iface, UINT32 kinds ) { return S_OK; }
static HRESULT WINAPI add_options_get_PackageDependencyRank( void *iface, void *rank ) { if (rank) *(UINT64 *)rank = 0; return S_OK; }
static HRESULT WINAPI add_options_put_PackageDependencyRank( void *iface, void *rank ) { return S_OK; }
static HRESULT WINAPI add_options_get_Rank( void *iface, INT32 *rank ) { if (rank) *rank = 0; return S_OK; }
static HRESULT WINAPI add_options_put_Rank( void *iface, INT32 rank ) { return S_OK; }

static const void *add_package_dependency_options_vtbl[] =
{
    winappsdk_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    add_options_get_DependencyKinds,
    add_options_put_DependencyKinds,
    add_options_get_PackageDependencyRank,
    add_options_put_PackageDependencyRank,
    add_options_get_Rank,
    add_options_put_Rank,
};

WINAPPSDK_CLASS( deployment_init_options, "Microsoft.Windows.ApplicationModel.WindowsAppRuntime.DeploymentInitializeOptions" );
WINAPPSDK_CLASS( create_package_dependency_options, "Microsoft.Windows.ApplicationModel.DynamicDependency.CreatePackageDependencyOptions" );
WINAPPSDK_CLASS( package_dependency_rank, "Microsoft.Windows.ApplicationModel.DynamicDependency.PackageDependencyRank" );
WINAPPSDK_CLASS( environment_manager, "Microsoft.Windows.System.EnvironmentManager" );
WINAPPSDK_CLASS_V( deployment_result, deployment_result_vtbl, "Microsoft.Windows.ApplicationModel.WindowsAppRuntime.DeploymentResult" );
WINAPPSDK_CLASS_V( package_dependency_context, package_dependency_context_vtbl, "Microsoft.Windows.ApplicationModel.DynamicDependency.PackageDependencyContext" );
WINAPPSDK_CLASS_V( add_package_dependency_options, add_package_dependency_options_vtbl, "Microsoft.Windows.ApplicationModel.DynamicDependency.AddPackageDependencyOptions" );

static struct package_dependency package_dependency_obj =
{
    { package_dependency_vtbl, PACKAGE_DEPENDENCY_CLASS }, L"Microsoft.WinAppSDK.EmojiData"
};
struct winappsdk_factory package_dependency_factory =
{
    package_dependency_factory_vtbl, &package_dependency_obj.cls
};

void winappsdk_dd_object_init( void )
{
    winappsdk_class_object_init( &deployment_package_obj );
    winappsdk_class_object_init( &deployment_manager_obj );
    winappsdk_factory_object_init( &deployment_manager_factory );
    winappsdk_class_object_init( &package_graph_obj );
    init_package_dependency( &package_dependency_obj );
    winappsdk_factory_object_init( &package_dependency_factory );
    deployment_init_options_object_init();
    create_package_dependency_options_object_init();
    package_dependency_rank_object_init();
    environment_manager_object_init();
    deployment_result_object_init();
    package_dependency_context_object_init();
    add_package_dependency_options_object_init();
    winrt_obj_init_flat_refs( &deployment_async_inst.core, &winappsdk_async_type,
                              &deployment_async_inst.vtbl, 1 );
    deployment_async_inst.core.tracker_face = winappsdk_async_any_face;
}
