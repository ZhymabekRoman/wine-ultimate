/*
 * WinRT Windows.Management.Deployment Implementation tests
 *
 * Copyright (C) 2026 the Wine project authors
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

#include <stdarg.h>

#define COBJMACROS

#include "windef.h"
#include "winbase.h"
#include "winerror.h"
#include "winstring.h"
#include "winreg.h"
#include "asyncinfo.h"
#include "weakreference.h"
#include "activation.h"

#include "wine/test.h"

#ifndef E_NOT_FOUND
#define E_NOT_FOUND MAKE_HRESULT( SEVERITY_ERROR, 0x87, 0x490 ) /* 0x80070490 */
#endif

#define COBJMACROS
#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#include "windows.foundation.h"
#include "windows.foundation.collections.h"
#define WIDL_using_Windows_System
#define WIDL_using_Windows_Storage
#define WIDL_using_Windows_Management_Deployment
#define WIDL_using_Windows_ApplicationModel
#include "windows.management.deployment.h"
#include "windows.storage.h"

static const WCHAR full_name[] = L"WineTest.Deploy_4.5.6.7_x64__t7q2w3e4r5y6";
static const WCHAR staged_path[] = L"C:\\WineTestStage\\WineTest.Deploy_4.5.6.7_x64__t7q2w3e4r5y6";
static const WCHAR appmodel_key[] =
    L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\WineTest.Deploy_4.5.6.7_x64__t7q2w3e4r5y6";

/* the interfaces data the mingw import libraries do not carry */
static const IID IID_iinspectable = {0xaf86e2e0, 0xb12d, 0x4c6a, {0x9c, 0x5a, 0xd7, 0xaa, 0x65, 0x10, 0x1e, 0x90}};
static const IID IID_iuri = {0x9e92e132, 0x23be, 0x4f41, {0xba, 0x42, 0x32, 0xe3, 0x94, 0x6f, 0x7b, 0x4f}};
static const IID IID_iasyncinfo = {0x00000036, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const IID IID_ipm = {0x9a7d4b65, 0x5e8f, 0x4fc7, {0xa2, 0xe5, 0x7f, 0x69, 0x25, 0xcb, 0x8b, 0x53}};
static const IID IID_ipm2 = {0xf7aad08d, 0x0840, 0x46f2, {0xb5, 0xd8, 0xca, 0xd4, 0x76, 0x93, 0xa0, 0x95}};
static const IID IID_istorageitem = {0x4207a996, 0xca2f, 0x42f7, {0xbd, 0xe8, 0x8b, 0x10, 0x45, 0x7a, 0x7f, 0x30}};

/* Real catalog event handler: the catalog AddRefs on add and Releases on
 * remove, so the handler must be a live IUnknown, not a bare sentinel. */
static LONG catalog_handler_refs;

static HRESULT WINAPI catalog_handler_QueryInterface( IUnknown *This, REFIID riid, void **obj )
{
    *obj = This;
    return S_OK;
}
static ULONG WINAPI catalog_handler_AddRef( IUnknown *This )
{
    return InterlockedIncrement( &catalog_handler_refs ) + 1;
}
static ULONG WINAPI catalog_handler_Release( IUnknown *This )
{
    return InterlockedDecrement( &catalog_handler_refs ) + 1;
}
static const IUnknownVtbl catalog_handler_vtbl =
{
    catalog_handler_QueryInterface, catalog_handler_AddRef, catalog_handler_Release
};
static IUnknown catalog_handler = { &catalog_handler_vtbl };

typedef interface IPackageCatalog IPackageCatalog;
typedef interface IPackageCatalog2 IPackageCatalog2;
typedef interface IPackageCatalog3 IPackageCatalog3;
typedef interface IPackageCatalogStatics IPackageCatalogStatics;
typedef interface IPackageCatalogStatics2 IPackageCatalogStatics2;

static const IID IID_ipackagecatalog = {0x230a3751, 0x9de3, 0x4445, {0xbe, 0x74, 0x91, 0xfb, 0x32, 0x5a, 0xbe, 0xfe}};
static const IID IID_ipackagecatalog2 = {0x96a60c36, 0x8ff7, 0x4344, {0xb6, 0xbf, 0xee, 0x64, 0xc2, 0x20, 0x7e, 0xd2}};
static const IID IID_ipackagecatalog3 = {0x96dd5c88, 0x8837, 0x43f9, {0x90, 0x15, 0x03, 0x34, 0x34, 0xba, 0x14, 0xf3}};
static const IID IID_ipackagecatalogstatics = {0xa18c9696, 0xe65b, 0x4634, {0xba, 0x21, 0x5e, 0x63, 0xeb, 0x72, 0x44, 0xa7}};
static const IID IID_ipackagecatalogstatics2 = {0x4c11b159, 0x9a28, 0x598c, {0xb1, 0x85, 0x55, 0xe1, 0x89, 0x9b, 0x2b, 0xe4}};

struct IPackageCatalogStaticsVtbl
{
    HRESULT (WINAPI *QueryInterface)(IPackageCatalogStatics *This, REFIID riid, void **ppvObject);
    ULONG (WINAPI *AddRef)(IPackageCatalogStatics *This);
    ULONG (WINAPI *Release)(IPackageCatalogStatics *This);
    HRESULT (WINAPI *GetIids)(IPackageCatalogStatics *This, ULONG *iidCount, IID **iids);
    HRESULT (WINAPI *GetRuntimeClassName)(IPackageCatalogStatics *This, HSTRING *className);
    HRESULT (WINAPI *GetTrustLevel)(IPackageCatalogStatics *This, TrustLevel *trustLevel);
    HRESULT (WINAPI *OpenForCurrentPackage)(IPackageCatalogStatics *This, IPackageCatalog **catalog);
    HRESULT (WINAPI *OpenForCurrentUser)(IPackageCatalogStatics *This, IPackageCatalog **catalog);
    HRESULT (WINAPI *OpenForPackage)(IPackageCatalogStatics *This, IPackage *package, IPackageCatalog **catalog);
};
struct IPackageCatalogStatics
{
    const struct IPackageCatalogStaticsVtbl *lpVtbl;
};

struct IPackageCatalogStatics2Vtbl
{
    HRESULT (WINAPI *QueryInterface)(IPackageCatalogStatics2 *This, REFIID riid, void **ppvObject);
    ULONG (WINAPI *AddRef)(IPackageCatalogStatics2 *This);
    ULONG (WINAPI *Release)(IPackageCatalogStatics2 *This);
    HRESULT (WINAPI *GetIids)(IPackageCatalogStatics2 *This, ULONG *iidCount, IID **iids);
    HRESULT (WINAPI *GetRuntimeClassName)(IPackageCatalogStatics2 *This, HSTRING *className);
    HRESULT (WINAPI *GetTrustLevel)(IPackageCatalogStatics2 *This, TrustLevel *trustLevel);
    HRESULT (WINAPI *OpenForPackage)(IPackageCatalogStatics2 *This, IPackage *package, IPackageCatalog **catalog);
};
struct IPackageCatalogStatics2
{
    const struct IPackageCatalogStatics2Vtbl *lpVtbl;
};

struct IPackageCatalogVtbl
{
    HRESULT (WINAPI *QueryInterface)(IPackageCatalog *This, REFIID riid, void **ppvObject);
    ULONG (WINAPI *AddRef)(IPackageCatalog *This);
    ULONG (WINAPI *Release)(IPackageCatalog *This);
    HRESULT (WINAPI *GetIids)(IPackageCatalog *This, ULONG *iidCount, IID **iids);
    HRESULT (WINAPI *GetRuntimeClassName)(IPackageCatalog *This, HSTRING *className);
    HRESULT (WINAPI *GetTrustLevel)(IPackageCatalog *This, TrustLevel *trustLevel);
    HRESULT (WINAPI *add_PackageStaging)(IPackageCatalog *This, void *handler, EventRegistrationToken *token);
    HRESULT (WINAPI *remove_PackageStaging)(IPackageCatalog *This, EventRegistrationToken token);
    HRESULT (WINAPI *add_PackageInstalling)(IPackageCatalog *This, void *handler, EventRegistrationToken *token);
    HRESULT (WINAPI *remove_PackageInstalling)(IPackageCatalog *This, EventRegistrationToken token);
    HRESULT (WINAPI *add_PackageUpdating)(IPackageCatalog *This, void *handler, EventRegistrationToken *token);
    HRESULT (WINAPI *remove_PackageUpdating)(IPackageCatalog *This, EventRegistrationToken token);
    HRESULT (WINAPI *add_PackageUninstalling)(IPackageCatalog *This, void *handler, EventRegistrationToken *token);
    HRESULT (WINAPI *remove_PackageUninstalling)(IPackageCatalog *This, EventRegistrationToken token);
    HRESULT (WINAPI *add_PackageStatusChanged)(IPackageCatalog *This, void *handler, EventRegistrationToken *token);
    HRESULT (WINAPI *remove_PackageStatusChanged)(IPackageCatalog *This, EventRegistrationToken token);
};
struct IPackageCatalog
{
    const struct IPackageCatalogVtbl *lpVtbl;
};

struct IPackageCatalog2Vtbl
{
    HRESULT (WINAPI *QueryInterface)(IPackageCatalog2 *This, REFIID riid, void **ppvObject);
    ULONG (WINAPI *AddRef)(IPackageCatalog2 *This);
    ULONG (WINAPI *Release)(IPackageCatalog2 *This);
    HRESULT (WINAPI *GetIids)(IPackageCatalog2 *This, ULONG *iidCount, IID **iids);
    HRESULT (WINAPI *GetRuntimeClassName)(IPackageCatalog2 *This, HSTRING *className);
    HRESULT (WINAPI *GetTrustLevel)(IPackageCatalog2 *This, TrustLevel *trustLevel);
    HRESULT (WINAPI *add_PackageContentGroupStaging)(IPackageCatalog2 *This, void *handler, EventRegistrationToken *token);
    HRESULT (WINAPI *remove_PackageContentGroupStaging)(IPackageCatalog2 *This, EventRegistrationToken token);
    HRESULT (WINAPI *AddOptionalPackageAsync)(IPackageCatalog2 *This, HSTRING name, void **operation);
};
struct IPackageCatalog2
{
    const struct IPackageCatalog2Vtbl *lpVtbl;
};

struct IPackageCatalog3Vtbl
{
    HRESULT (WINAPI *QueryInterface)(IPackageCatalog3 *This, REFIID riid, void **ppvObject);
    ULONG (WINAPI *AddRef)(IPackageCatalog3 *This);
    ULONG (WINAPI *Release)(IPackageCatalog3 *This);
    HRESULT (WINAPI *GetIids)(IPackageCatalog3 *This, ULONG *iidCount, IID **iids);
    HRESULT (WINAPI *GetRuntimeClassName)(IPackageCatalog3 *This, HSTRING *className);
    HRESULT (WINAPI *GetTrustLevel)(IPackageCatalog3 *This, TrustLevel *trustLevel);
    HRESULT (WINAPI *RemoveOptionalPackagesAsync)(IPackageCatalog3 *This, void *names, void **operation);
};
struct IPackageCatalog3
{
    const struct IPackageCatalog3Vtbl *lpVtbl;
};

/* the URI the deployment is asked for: only Path is read (the staged directory) */

struct uri
{
    IUriRuntimeClass IUriRuntimeClass_iface;
    LONG ref;
};

static inline struct uri *impl_from_IUriRuntimeClass( IUriRuntimeClass *iface )
{
    return CONTAINING_RECORD( iface, struct uri, IUriRuntimeClass_iface );
}

static HRESULT WINAPI uri_QueryInterface( IUriRuntimeClass *iface, REFIID iid, void **out )
{
    struct uri *impl = impl_from_IUriRuntimeClass( iface );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_iinspectable ) ||
        IsEqualGUID( iid, &IID_iuri ))
    {
        *out = &impl->IUriRuntimeClass_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI uri_AddRef( IUriRuntimeClass *iface )
{
    struct uri *impl = impl_from_IUriRuntimeClass( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI uri_Release( IUriRuntimeClass *iface )
{
    struct uri *impl = impl_from_IUriRuntimeClass( iface );
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI uri_GetIids( IUriRuntimeClass *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI uri_GetRuntimeClassName( IUriRuntimeClass *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Foundation.Uri";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI uri_GetTrustLevel( IUriRuntimeClass *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI uri_string( IUriRuntimeClass *iface, HSTRING *value )
{
    *value = NULL;
    return S_OK;
}

static HRESULT WINAPI uri_get_Path( IUriRuntimeClass *iface, HSTRING *value )
{
    return WindowsCreateString( staged_path, ARRAY_SIZE(staged_path) - 1, value );
}

static HRESULT WINAPI uri_decoder( IUriRuntimeClass *iface, IWwwFormUrlDecoderRuntimeClass **decoder )
{
    *decoder = NULL;
    return S_OK;
}

static HRESULT WINAPI uri_int( IUriRuntimeClass *iface, INT32 *value )
{
    *value = 0;
    return S_OK;
}

static HRESULT WINAPI uri_bool( IUriRuntimeClass *iface, boolean *value )
{
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI uri_equals( IUriRuntimeClass *iface, IUriRuntimeClass *uri, boolean *value )
{
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI uri_combine( IUriRuntimeClass *iface, HSTRING relative, IUriRuntimeClass **instance )
{
    *instance = NULL;
    return S_OK;
}

static const struct IUriRuntimeClassVtbl uri_vtbl =
{
    uri_QueryInterface,
    uri_AddRef,
    uri_Release,
    uri_GetIids,
    uri_GetRuntimeClassName,
    uri_GetTrustLevel,
    uri_string, /* AbsoluteUri */
    uri_string, /* DisplayUri */
    uri_string, /* Domain */
    uri_string, /* Extension */
    uri_string, /* Fragment */
    uri_string, /* Host */
    uri_string, /* Password */
    uri_get_Path,
    uri_string, /* Query */
    uri_decoder,
    uri_string, /* RawUri */
    uri_string, /* SchemeName */
    uri_string, /* UserName */
    uri_int,    /* Port */
    uri_bool,   /* Suspicious */
    uri_equals,
    uri_combine,
};

static struct uri test_uri = { { &uri_vtbl }, 1 };

/* the completed handler: fired synchronously by a born-completed operation */

static LONG handler_invoked;

/* the delegate's pinterface IID is computed from its projection name; the test
 * only round-trips the one it passes in, so a fixed value serves */
static const IID iid_is_handler = {0x26be573a, 0x04b0, 0x5a1d, {0x9c, 0x51, 0x34, 0x46, 0xa6, 0x27, 0x9a, 0x74}};

struct completed_handler
{
    IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress iface;
    LONG ref;
};

static inline struct completed_handler *impl_from_handler(
        IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress *iface )
{
    return CONTAINING_RECORD( iface, struct completed_handler, iface );
}

static HRESULT WINAPI handler_QueryInterface(
        IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress *iface, REFIID iid, void **out )
{
    struct completed_handler *impl = impl_from_handler( iface );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_iinspectable ) ||
        IsEqualGUID( iid, &iid_is_handler ))
    {
        *out = iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI handler_AddRef(
        IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress *iface )
{
    struct completed_handler *impl = impl_from_handler( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI handler_Release(
        IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress *iface )
{
    struct completed_handler *impl = impl_from_handler( iface );
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI handler_Invoke(
        IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress *iface,
        IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *op, AsyncStatus status )
{
    InterlockedIncrement( &handler_invoked );
    ok( status == Completed, "completed status %d\n", status );
    ok( op != NULL, "completed op %p\n", op );
    return S_OK;
}

/* the delegate is IUnknown-based: no IInspectable slots in the table */
static const struct IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgressVtbl handler_vtbl =
{
    handler_QueryInterface,
    handler_AddRef,
    handler_Release,
    handler_Invoke,
};

static struct completed_handler test_handler = { { &handler_vtbl }, 1 };

/* the registration the deployment left behind must come back through the
 * collection faces: FindPackages walks every record, the family lookup finds
 * exactly this one, the full-name lookup answers its identity and path, and
 * an unregistered name is E_NOT_FOUND */
static void test_find_packages( IPackageManager *pm )
{
    static const WCHAR family[] = L"WineTest.Deploy_t7q2w3e4r5y6";
    static const WCHAR absent[] = L"WineTest.Absent_9.9.9.9_x64__zzzzzzzzzzzz";
    IIterable_Package *iterable;
    IIterator_Package *iter;
    IPackageManager2 *pm2;
    IPackage *pkg, *found;
    IPackage *items[4];
    IPackageId *id;
    HSTRING str;
    HRESULT hr;
    boolean has, framework = TRUE;
    ULONG total = 0;

    str = NULL;
    WindowsCreateString( full_name, ARRAY_SIZE(full_name) - 1, &str );
    iterable = NULL;
    hr = IPackageManager_FindPackages( pm, &iterable );
    ok( hr == S_OK && iterable, "FindPackages hr %#lx iterable %p\n", hr, iterable );
    if (!iterable)
    {
        WindowsDeleteString( str );
        return;
    }

    /* the collection contains the registered package, and its id reads back */
    found = NULL;
    if (SUCCEEDED( (hr = IIterable_Package_First( iterable, &iter ) ) ))
    {
        has = TRUE;
        IIterator_Package_get_HasCurrent( iter, &has );
        while (has)
        {
            total++;
            pkg = NULL;
            if (SUCCEEDED( IIterator_Package_get_Current( iter, &pkg ) ) && pkg)
            {
                HSTRING name = NULL;
                if (SUCCEEDED( IPackage_get_Id( pkg, &id ) ) )
                {
                    IPackageId_get_FullName( id, &name );
                    IPackageId_Release( id );
                }
                if (name && !wcscmp( WindowsGetStringRawBuffer( name, NULL ),
                                     WindowsGetStringRawBuffer( str, NULL ) ))
                {
                    found = pkg;
                    WindowsDeleteString( name );
                    break;
                }
                WindowsDeleteString( name );
            }
            IIterator_Package_MoveNext( iter, &has );
        }
        IIterator_Package_Release( iter );
    }
    WindowsDeleteString( str );
    ok( !!found, "FindPackages did not enumerate %s (total %lu)\n", debugstr_w( full_name ), total );
    if (found)
    {
        HSTRING fam = NULL;
        IStorageFolder *folder;
        IStorageItem *item;
        HSTRING path = NULL;

        if (SUCCEEDED( IPackage_get_Id( found, &id ) ) )
        {
            IPackageId_get_FamilyName( id, &fam );
            IPackageId_Release( id );
        }
        WindowsCreateString( family, ARRAY_SIZE(family) - 1, &str );
        ok( fam && !wcscmp( WindowsGetStringRawBuffer( fam, NULL ), WindowsGetStringRawBuffer( str, NULL ) ),
                "FamilyName %s, expected %s\n", debugstr_hstring( fam ), debugstr_w( family ) );
        WindowsDeleteString( str );
        WindowsDeleteString( fam );

        IPackage_get_IsFramework( found, &framework );
        ok( !framework, "IsFramework %d\n", framework );

        /* InstalledLocation is the registered path */
        if (SUCCEEDED( IPackage_get_InstalledLocation( found, &folder ) ) )
        {
            if (SUCCEEDED( IStorageFolder_QueryInterface( folder, (void *)&IID_istorageitem, (void **)&item ) ) )
            {
                IStorageItem_get_Path( item, &path );
                IStorageItem_Release( item );
            }
            IStorageFolder_Release( folder );
        }
        ok( path && !wcscmp( WindowsGetStringRawBuffer( path, NULL ), staged_path ),
                "InstalledLocation path %s, expected %s\n", debugstr_hstring( path ), debugstr_w( staged_path ) );
        WindowsDeleteString( path );
    }
    IIterable_Package_Release( iterable );

    /* the family filter answers exactly this deployment */
    WindowsCreateString( family, ARRAY_SIZE(family) - 1, &str );
    iterable = NULL;
    hr = IPackageManager_FindPackagesByPackageFamilyName( pm, str, &iterable );
    WindowsDeleteString( str );
    ok( hr == S_OK && iterable, "FindPackagesByPackageFamilyName hr %#lx\n", hr );
    if (iterable)
    {
        UINT32 written = 0;
        if (SUCCEEDED( IIterable_Package_First( iterable, &iter ) ) )
        {
            hr = IIterator_Package_GetMany( iter, ARRAY_SIZE(items), items, &written );
            ok( hr == S_OK && written == 1, "family collection size %u hr %#lx\n", (unsigned int)written, hr );
            for (UINT32 i = 0; i < written; i++) IPackage_Release( items[i] );
            IIterator_Package_Release( iter );
        }
        IIterable_Package_Release( iterable );
    }

    /* full-name lookup: registered answers, absent is E_NOT_FOUND */
    pkg = NULL;
    WindowsCreateString( full_name, ARRAY_SIZE(full_name) - 1, &str );
    hr = IPackageManager_FindPackageByPackageFullName( pm, str, &pkg );
    WindowsDeleteString( str );
    ok( hr == S_OK && pkg, "FindPackageByPackageFullName hr %#lx pkg %p\n", hr, pkg );
    if (pkg) IPackage_Release( pkg );

    pkg = (void *)0xdead;
    WindowsCreateString( absent, ARRAY_SIZE(absent) - 1, &str );
    hr = IPackageManager_FindPackageByPackageFullName( pm, str, &pkg );
    WindowsDeleteString( str );
    ok( hr == E_NOT_FOUND, "absent package hr %#lx, expected E_NOT_FOUND\n", hr );

    /* the same face through the WithPackageTypes overload (App|Framework) */
    if (SUCCEEDED( (hr = IPackageManager_QueryInterface( pm, (void *)&IID_ipm2, (void **)&pm2 ) ) ) )
    {
        iterable = NULL;
        WindowsCreateString( family, ARRAY_SIZE(family) - 1, &str );
        hr = IPackageManager2_FindPackagesByPackageFamilyNameWithPackageTypes( pm2,
                str, PackageTypes_All, &iterable );
        WindowsDeleteString( str );
        ok( hr == S_OK && iterable, "WithPackageTypes hr %#lx iterable %p\n", hr, iterable );
        if (iterable) IIterable_Package_Release( iterable );
        IPackageManager2_Release( pm2 );
    }
    else skip( "IPackageManager2 QI hr %#lx\n", hr );
}

/* CoCreateInstance(CLSID_PackageManager) reaches the same object the
 * activation factory activates */
static void test_class_factory( void )
{
    static const IID clsid_pm = {0x4df1538a, 0x1819, 0x4822, {0x81, 0xa4, 0x4d, 0xf6, 0x79, 0x5e, 0xa7, 0x89}};
    static const IID clsid_other = {0x11111111, 0x2222, 0x3333, {0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb}};
    static const IID iid_icf = {0x00000001, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
    HRESULT (WINAPI *p_DllGetClassObject)( const IID *, const IID *, void ** );
    IClassFactory *cf;
    IPackageManager *pm;
    IIterable_Package *iterable;
    HMODULE mod;
    void *obj;
    HRESULT hr;

    mod = LoadLibraryA( "appxdeploymentclient.dll" );
    if (!mod) return;
    p_DllGetClassObject = (void *)GetProcAddress( mod, "DllGetClassObject" );
    ok( p_DllGetClassObject != NULL, "DllGetClassObject not exported\n" );
    if (!p_DllGetClassObject)
    {
        FreeLibrary( mod );
        return;
    }

    obj = NULL;
    hr = p_DllGetClassObject( &clsid_pm, &iid_icf, &obj );
    ok( hr == S_OK && obj, "class object hr %#lx cf %p\n", hr, obj );
    if (hr != S_OK || !obj)
    {
        FreeLibrary( mod );
        return;
    }
    cf = (IClassFactory *)obj;

    pm = NULL;
    hr = IClassFactory_CreateInstance( cf, NULL, (void *)&IID_ipm, (void **)&pm );
    ok( hr == S_OK && pm, "CreateInstance hr %#lx pm %p\n", hr, pm );
    if (pm)
    {
        iterable = NULL;
        hr = IPackageManager_FindPackages( pm, &iterable );
        ok( hr == S_OK && iterable, "FindPackages through class factory hr %#lx\n", hr );
        if (iterable) IIterable_Package_Release( iterable );
        IPackageManager_Release( pm );
    }

    /* the default (IPackageManager) interface answers too */
    obj = NULL;
    hr = IClassFactory_CreateInstance( cf, NULL, (void *)&IID_ipm, &obj );
    ok( hr == S_OK && obj, "CreateInstance(IPackageManager) hr %#lx\n", hr );
    if (obj) IPackageManager_Release( (IPackageManager *)obj );

    hr = IClassFactory_LockServer( cf, TRUE );
    ok( hr == S_OK, "LockServer hr %#lx\n", hr );
    IClassFactory_Release( cf );

    obj = (void *)0xdead;
    hr = p_DllGetClassObject( &clsid_other, &iid_icf, &obj );
    ok( hr == CLASS_E_CLASSNOTAVAILABLE && !obj, "foreign clsid hr %#lx obj %p\n", hr, obj );

    FreeLibrary( mod );
}

static void test_register_package( void )
{
    static const WCHAR class_name[] = L"Windows.Management.Deployment.PackageManager";
    HRESULT (WINAPI *p_DllGetActivationFactory)( HSTRING, IActivationFactory ** );
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *op;
    IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress *handler;
    HMODULE mod;
    HSTRING str;
    IActivationFactory *factory;
    IPackageManager *pm;
    IDeploymentResult *result;
    IAsyncInfo *info;
    AsyncStatus status;
    IInspectable *inspectable;
    HRESULT hr;
    HKEY hkey;
    WCHAR buf[512];
    DWORD size, type, vtype;

    mod = LoadLibraryA( "appxdeploymentclient.dll" );
    ok( mod != NULL, "failed to load appxdeploymentclient.dll, err %lu\n", GetLastError() );
    if (!mod) return;

    p_DllGetActivationFactory = (void *)GetProcAddress( mod, "DllGetActivationFactory" );
    ok( p_DllGetActivationFactory != NULL, "DllGetActivationFactory not exported\n" );
    if (!p_DllGetActivationFactory)
    {
        FreeLibrary( mod );
        return;
    }

    WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, &str );
    factory = NULL;
    hr = p_DllGetActivationFactory( str, &factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory, "factory hr %#lx factory %p\n", hr, factory );
    if (!factory)
    {
        FreeLibrary( mod );
        return;
    }

    hr = IActivationFactory_ActivateInstance( factory, &inspectable );
    ok( hr == S_OK && inspectable, "ActivateInstance hr %#lx\n", hr );
    IActivationFactory_Release( factory );
    if (hr != S_OK)
    {
        FreeLibrary( mod );
        return;
    }
    hr = IInspectable_QueryInterface( inspectable, &IID_ipm, (void **)&pm );
    IInspectable_Release( inspectable );
    ok( hr == S_OK && pm, "PackageManager QI hr %#lx\n", hr );
    if (!pm)
    {
        FreeLibrary( mod );
        return;
    }

    RegDeleteTreeW( HKEY_CURRENT_USER, appmodel_key );

    op = NULL;
    hr = IPackageManager_RegisterPackageAsync( pm, &test_uri.IUriRuntimeClass_iface, NULL, DeploymentOptions_None, &op );
    ok( hr == S_OK && op, "RegisterPackageAsync hr %#lx op %p\n", hr, op );
    if (!op)
    {
        IPackageManager_Release( pm );
        FreeLibrary( mod );
        return;
    }

    /* born completed: results answer, status is completed */
    result = NULL;
    hr = IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_GetResults( op, &result );
    ok( hr == S_OK && result, "GetResults hr %#lx result %p\n", hr, result );

    hr = IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_QueryInterface( op, &IID_iasyncinfo,
            (void **)&info );
    ok( hr == S_OK && info, "IAsyncInfo QI hr %#lx\n", hr );
    if (info)
    {
        status = (AsyncStatus)0xdead;
        hr = IAsyncInfo_get_Status( info, &status );
        ok( hr == S_OK && status == Completed, "status %d hr %#lx\n", status, hr );
        IAsyncInfo_Release( info );
    }

    /* the handler of a completed operation fires at once */
    handler_invoked = 0;
    handler = &test_handler.iface;
    hr = IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_put_Completed( op, handler );
    ok( hr == S_OK, "put_Completed hr %#lx\n", hr );
    ok( handler_invoked == 1, "handler invoked %ld\n", handler_invoked );
    handler = NULL;
    hr = IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_get_Completed( op, &handler );
    ok( hr == S_OK && handler == &test_handler.iface, "get_Completed hr %#lx handler %p\n", hr, handler );

    /* the deployment recorded the package registration (kernelbase's plane) */
    if (!RegOpenKeyExW( HKEY_CURRENT_USER, appmodel_key, 0, KEY_READ, &hkey ))
    {
        size = sizeof(buf);
        type = 0;
        hr = RegQueryValueExW( hkey, L"PackagePath", NULL, &type, (BYTE *)buf, &size ) == ERROR_SUCCESS && type == REG_SZ
                 && !wcscmp( buf, staged_path ) ? S_OK : E_FAIL;
        ok( hr == S_OK, "registered PackagePath %s\n", debugstr_w( buf ) );
        size = sizeof(type);
        type = 0xffffffff;
        hr = RegQueryValueExW( hkey, L"Framework", NULL, &vtype, (BYTE *)&type, &size );
        ok( hr == ERROR_SUCCESS && vtype == REG_DWORD && type == 0, "Framework value %lu type %lu hr %ld\n", type, vtype, hr );
        RegCloseKey( hkey );
    }
    else ok( FALSE, "no Packages\\%s registration\n", debugstr_w( full_name ) );

    /* the deployment is visible through the Find faces before it is cleaned up */
    test_find_packages( pm );

    RegDeleteTreeW( HKEY_CURRENT_USER, appmodel_key );

    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_Release( op );
    IPackageManager_Release( pm );
    FreeLibrary( mod );
}

static void test_package_catalog( void )
{
    static const WCHAR class_name[] = L"Windows.ApplicationModel.PackageCatalog";
    HRESULT (WINAPI *p_DllGetActivationFactory)( HSTRING, IActivationFactory ** );
    HMODULE mod;
    HSTRING str;
    IActivationFactory *factory = NULL;
    IInspectable *inspectable = NULL;
    IPackageCatalogStatics *statics = NULL;
    IPackageCatalogStatics2 *statics2 = NULL;
    IPackageCatalog *catalog = NULL;
    IPackageCatalog *catalog2 = NULL;
    IPackageCatalog2 *cat2 = NULL;
    IPackageCatalog3 *cat3 = NULL;
    EventRegistrationToken token;
    HRESULT hr;

    mod = LoadLibraryA( "appxdeploymentclient.dll" );
    ok( mod != NULL, "failed to load appxdeploymentclient.dll\n" );
    if (!mod) return;

    p_DllGetActivationFactory = (void *)GetProcAddress( mod, "DllGetActivationFactory" );
    ok( p_DllGetActivationFactory != NULL, "DllGetActivationFactory not exported\n" );
    if (!p_DllGetActivationFactory)
    {
        FreeLibrary( mod );
        return;
    }

    hr = WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, &str );
    ok( hr == S_OK, "WindowsCreateString hr %#lx\n", hr );

    hr = p_DllGetActivationFactory( str, &factory );
    ok( hr == S_OK && factory != NULL, "DllGetActivationFactory hr %#lx factory %p\n", hr, factory );
    WindowsDeleteString( str );
    if (FAILED( hr ) || !factory)
    {
        FreeLibrary( mod );
        return;
    }

    /* 1. Test IActivationFactory::ActivateInstance */
    hr = IActivationFactory_ActivateInstance( factory, &inspectable );
    ok( hr == S_OK && inspectable != NULL, "ActivateInstance hr %#lx inspectable %p\n", hr, inspectable );
    if (SUCCEEDED( hr ) && inspectable)
    {
        catalog = NULL;
        hr = IInspectable_QueryInterface( inspectable, &IID_ipackagecatalog, (void **)&catalog );
        ok( hr == S_OK && catalog != NULL, "QueryInterface(IPackageCatalog) hr %#lx\n", hr );
        if (catalog) catalog->lpVtbl->Release( catalog );
        IInspectable_Release( inspectable );
    }

    /* 2. Test IPackageCatalogStatics */
    hr = IActivationFactory_QueryInterface( factory, &IID_ipackagecatalogstatics, (void **)&statics );
    ok( hr == S_OK && statics != NULL, "QI(IPackageCatalogStatics) hr %#lx\n", hr );
    if (SUCCEEDED( hr ) && statics)
    {
        /* OpenForCurrentUser */
        catalog = NULL;
        hr = statics->lpVtbl->OpenForCurrentUser( statics, &catalog );
        ok( hr == S_OK && catalog != NULL, "OpenForCurrentUser hr %#lx catalog %p\n", hr, catalog );

        /* OpenForCurrentPackage */
        catalog2 = NULL;
        hr = statics->lpVtbl->OpenForCurrentPackage( statics, &catalog2 );
        ok( hr == S_OK && catalog2 != NULL, "OpenForCurrentPackage hr %#lx catalog2 %p\n", hr, catalog2 );
        if (catalog2) catalog2->lpVtbl->Release( catalog2 );

        /* OpenForPackage on statics */
        catalog2 = NULL;
        hr = statics->lpVtbl->OpenForPackage( statics, NULL, &catalog2 );
        ok( hr == S_OK && catalog2 != NULL, "OpenForPackage hr %#lx catalog2 %p\n", hr, catalog2 );
        if (catalog2) catalog2->lpVtbl->Release( catalog2 );

        statics->lpVtbl->Release( statics );
    }

    /* 3. Test IPackageCatalogStatics2 */
    hr = IActivationFactory_QueryInterface( factory, &IID_ipackagecatalogstatics2, (void **)&statics2 );
    ok( hr == S_OK && statics2 != NULL, "QI(IPackageCatalogStatics2) hr %#lx\n", hr );
    if (SUCCEEDED( hr ) && statics2)
    {
        catalog2 = NULL;
        hr = statics2->lpVtbl->OpenForPackage( statics2, NULL, &catalog2 );
        ok( hr == S_OK && catalog2 != NULL, "statics2 OpenForPackage hr %#lx\n", hr );
        if (catalog2) catalog2->lpVtbl->Release( catalog2 );

        statics2->lpVtbl->Release( statics2 );
    }

    /* 4. Test IPackageCatalog event add/remove methods */
    ok( catalog != NULL, "catalog should be valid\n" );
    if (catalog)
    {
        /* PackageInstalling */
        token.value = 0;
        hr = catalog->lpVtbl->add_PackageInstalling( catalog, (void *)&catalog_handler, &token );
        ok( hr == S_OK && token.value != 0, "add_PackageInstalling hr %#lx token %I64d\n", hr, token.value );
        hr = catalog->lpVtbl->remove_PackageInstalling( catalog, token );
        ok( hr == S_OK, "remove_PackageInstalling hr %#lx\n", hr );

        /* PackageUpdating */
        token.value = 0;
        hr = catalog->lpVtbl->add_PackageUpdating( catalog, (void *)&catalog_handler, &token );
        ok( hr == S_OK && token.value != 0, "add_PackageUpdating hr %#lx token %I64d\n", hr, token.value );
        hr = catalog->lpVtbl->remove_PackageUpdating( catalog, token );
        ok( hr == S_OK, "remove_PackageUpdating hr %#lx\n", hr );

        /* PackageUninstalling */
        token.value = 0;
        hr = catalog->lpVtbl->add_PackageUninstalling( catalog, (void *)&catalog_handler, &token );
        ok( hr == S_OK && token.value != 0, "add_PackageUninstalling hr %#lx token %I64d\n", hr, token.value );
        hr = catalog->lpVtbl->remove_PackageUninstalling( catalog, token );
        ok( hr == S_OK, "remove_PackageUninstalling hr %#lx\n", hr );

        /* PackageStatusChanged */
        token.value = 0;
        hr = catalog->lpVtbl->add_PackageStatusChanged( catalog, (void *)&catalog_handler, &token );
        ok( hr == S_OK && token.value != 0, "add_PackageStatusChanged hr %#lx token %I64d\n", hr, token.value );
        hr = catalog->lpVtbl->remove_PackageStatusChanged( catalog, token );
        ok( hr == S_OK, "remove_PackageStatusChanged hr %#lx\n", hr );

        /* PackageStaging */
        token.value = 0;
        hr = catalog->lpVtbl->add_PackageStaging( catalog, (void *)&catalog_handler, &token );
        ok( hr == S_OK && token.value != 0, "add_PackageStaging hr %#lx token %I64d\n", hr, token.value );
        hr = catalog->lpVtbl->remove_PackageStaging( catalog, token );
        ok( hr == S_OK, "remove_PackageStaging hr %#lx\n", hr );

        /* 5. Test IPackageCatalog2 stub */
        cat2 = NULL;
        hr = catalog->lpVtbl->QueryInterface( catalog, &IID_ipackagecatalog2, (void **)&cat2 );
        ok( hr == S_OK && cat2 != NULL, "QI(IPackageCatalog2) hr %#lx\n", hr );
        if (SUCCEEDED( hr ) && cat2)
        {
            token.value = 0;
            hr = cat2->lpVtbl->add_PackageContentGroupStaging( cat2, (void *)&catalog_handler, &token );
            ok( hr == S_OK && token.value != 0, "add_PackageContentGroupStaging hr %#lx\n", hr );
            hr = cat2->lpVtbl->remove_PackageContentGroupStaging( cat2, token );
            ok( hr == S_OK, "remove_PackageContentGroupStaging hr %#lx\n", hr );

            hr = cat2->lpVtbl->AddOptionalPackageAsync( cat2, NULL, NULL );
            ok( hr == E_NOTIMPL, "AddOptionalPackageAsync hr %#lx\n", hr );

            cat2->lpVtbl->Release( cat2 );
        }

        /* 6. Test IPackageCatalog3 stub */
        cat3 = NULL;
        hr = catalog->lpVtbl->QueryInterface( catalog, &IID_ipackagecatalog3, (void **)&cat3 );
        ok( hr == S_OK && cat3 != NULL, "QI(IPackageCatalog3) hr %#lx\n", hr );
        if (SUCCEEDED( hr ) && cat3)
        {
            hr = cat3->lpVtbl->RemoveOptionalPackagesAsync( cat3, NULL, NULL );
            ok( hr == E_NOTIMPL, "RemoveOptionalPackagesAsync hr %#lx\n", hr );

            cat3->lpVtbl->Release( cat3 );
        }

        /* 7. Test IWeakReferenceSource -> IWeakReference::Resolve refcounting */
        {
            static const GUID IID_wrs_test = { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
            static const GUID IID_insp_test = { 0xaf86e2e0, 0xb12d, 0x4c6a, { 0x9c, 0x5a, 0xd7, 0xaa, 0x65, 0x10, 0x1e, 0x90 } };
            IWeakReferenceSource *wrs = NULL;
            IWeakReference *wr = NULL;
            IInspectable *resolved = NULL;
            ULONG ref_after_resolve, ref_after_rel;

            hr = catalog->lpVtbl->QueryInterface( catalog, &IID_wrs_test, (void **)&wrs );
            ok( hr == S_OK && wrs != NULL, "QI(IWeakReferenceSource) hr %#lx\n", hr );
            if (SUCCEEDED( hr ) && wrs)
            {
                hr = IWeakReferenceSource_GetWeakReference( wrs, &wr );
                ok( hr == S_OK && wr != NULL, "GetWeakReference hr %#lx\n", hr );
                if (SUCCEEDED( hr ) && wr)
                {
                    hr = wr->lpVtbl->Resolve( wr, &IID_insp_test, &resolved );
                    ok( hr == S_OK && resolved != NULL, "Resolve hr %#lx resolved %p\n", hr, resolved );
                    if (resolved)
                    {
                        ref_after_resolve = IInspectable_AddRef( resolved );
                        ok( ref_after_resolve >= 3, "expected ref >= 3 after Resolve, got %lu\n", ref_after_resolve );
                        IInspectable_Release( resolved );
                        ref_after_rel = IInspectable_Release( resolved );
                        ok( ref_after_rel >= 1, "expected catalog alive after releasing resolved, got %lu\n", ref_after_rel );
                    }
                    IWeakReference_Release( wr );
                }
                IWeakReferenceSource_Release( wrs );
            }
        }

        catalog->lpVtbl->Release( catalog );
    }

    IActivationFactory_Release( factory );
    FreeLibrary( mod );
}

/* Seed one AppModel\Packages\<full> registration the dependency face reads. */
static void seed_package_key( const WCHAR *full, const WCHAR *path, DWORD framework )
{
    static const WCHAR appmodel_root[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages";
    WCHAR subkey[640];
    HKEY hkey;

    swprintf( subkey, ARRAY_SIZE(subkey), L"%ls\\%ls", appmodel_root, full );
    if (RegCreateKeyExW( HKEY_CURRENT_USER, subkey, 0, NULL, 0, KEY_WRITE, NULL, &hkey, NULL )) return;
    RegSetValueExW( hkey, L"PackagePath", 0, REG_SZ, (const BYTE *)path, (lstrlenW( path ) + 1) * sizeof(WCHAR) );
    RegSetValueExW( hkey, L"Framework", 0, REG_DWORD, (const BYTE *)&framework, sizeof(framework) );
    RegCloseKey( hkey );
}

static void check_package_full_name( IPackage *pkg, const WCHAR *expected )
{
    IPackageId *id;
    HSTRING name = NULL;

    if (SUCCEEDED( IPackage_get_Id( pkg, &id ) ))
    {
        IPackageId_get_FullName( id, &name );
        IPackageId_Release( id );
    }
    ok( name && !wcscmp( WindowsGetStringRawBuffer( name, NULL ), expected ),
            "dependency full name %s, expected %s\n", debugstr_hstring( name ), debugstr_w( expected ) );
    WindowsDeleteString( name );
}

/* The dependency graph the manifest parser writes on the package key comes
 * back as the IPackage::Dependencies rows: an entry naming the exact full
 * name is answered from its own key, an entry naming only the family
 * resolves to the staged package prefixed by it, and a name with no staged
 * package is skipped. */
static void test_package_dependencies( void )
{
    static const DWORD zero = 0;
    static const WCHAR class_name[] = L"Windows.Management.Deployment.PackageManager";
    static const WCHAR fw1_full[] = L"Microsoft.VCLibs.140.00_14.0.30704.0_x64__8wekyb3d8bbwe";
    static const WCHAR fw1_path[] = L"C:\\WineTestFw\\Microsoft.VCLibs.140.00_14.0.30704.0_x64__8wekyb3d8bbwe";
    static const WCHAR fw2_full[] = L"Microsoft.NET.Native.Framework.2.2_2.2.29512.0_x64__8wekyb3d8bbwe";
    static const WCHAR fw2_family[] = L"Microsoft.NET.Native.Framework.2.2_8wekyb3d8bbwe";
    static const WCHAR fw2_path[] = L"C:\\WineTestFw\\Microsoft.NET.Native.Framework.2.2_2.2.29512.0_x64__8wekyb3d8bbwe";
    static const WCHAR deps[] =
        L"Microsoft.VCLibs.140.00_14.0.30704.0_x64__8wekyb3d8bbwe\0"
        L"Microsoft.NET.Native.Framework.2.2\0"
        L"WineTest.Absent_1.0.0.0_x64__t7q2w3e4r5y6\0";
    HRESULT (WINAPI *p_DllGetActivationFactory)( HSTRING, IActivationFactory ** );
    IVectorView_Package *view;
    HMODULE mod;
    HSTRING str;
    IActivationFactory *factory;
    IInspectable *inspectable;
    IPackageManager *pm;
    IPackage *pkg, *row;
    IPackageId *id;
    HKEY hkey;
    UINT32 size = 0, index = 0, written = 0;
    IPackage *items[4];
    boolean framework;
    HRESULT hr;

    mod = LoadLibraryA( "appxdeploymentclient.dll" );
    if (!mod) return;
    p_DllGetActivationFactory = (void *)GetProcAddress( mod, "DllGetActivationFactory" );
    if (!p_DllGetActivationFactory)
    {
        FreeLibrary( mod );
        return;
    }

    WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, &str );
    factory = NULL;
    hr = p_DllGetActivationFactory( str, &factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory, "dependency test factory hr %#lx\n", hr );
    if (hr != S_OK || !factory)
    {
        FreeLibrary( mod );
        return;
    }
    inspectable = NULL;
    hr = IActivationFactory_ActivateInstance( factory, &inspectable );
    IActivationFactory_Release( factory );
    if (FAILED( hr ))
    {
        FreeLibrary( mod );
        return;
    }
    pm = NULL;
    hr = IInspectable_QueryInterface( inspectable, &IID_ipm, (void **)&pm );
    IInspectable_Release( inspectable );
    ok( hr == S_OK && pm, "dependency test PackageManager QI hr %#lx\n", hr );
    if (!pm)
    {
        FreeLibrary( mod );
        return;
    }

    seed_package_key( fw1_full, fw1_path, 1 );
    seed_package_key( fw2_full, fw2_path, 1 );
    if (!RegCreateKeyExW( HKEY_CURRENT_USER, appmodel_key, 0, NULL, 0, KEY_WRITE, NULL, &hkey, NULL ))
    {
        RegSetValueExW( hkey, L"PackagePath", 0, REG_SZ, (const BYTE *)staged_path,
                        (lstrlenW( staged_path ) + 1) * sizeof(WCHAR) );
        RegSetValueExW( hkey, L"Framework", 0, REG_DWORD, (const BYTE *)&zero, sizeof(zero) );
        RegSetValueExW( hkey, L"Dependencies", 0, REG_MULTI_SZ, (const BYTE *)deps, sizeof(deps) );
        RegCloseKey( hkey );
    }

    pkg = NULL;
    WindowsCreateString( full_name, ARRAY_SIZE(full_name) - 1, &str );
    hr = IPackageManager_FindPackageByPackageFullName( pm, str, &pkg );
    WindowsDeleteString( str );
    ok( hr == S_OK && pkg, "dependency test FindPackageByPackageFullName hr %#lx\n", hr );

    view = NULL;
    if (pkg) hr = IPackage_get_Dependencies( pkg, &view );
    ok( hr == S_OK && view, "get_Dependencies hr %#lx view %p\n", hr, view );
    if (view)
    {
        IVectorView_Package_get_Size( view, &size );
        ok( size == 2, "dependencies size %u, expected 2\n", size );

        row = NULL;
        hr = IVectorView_Package_GetAt( view, 0, &row );
        ok( hr == S_OK && row, "GetAt(0) hr %#lx\n", hr );
        if (row)
        {
            check_package_full_name( row, fw1_full );
            framework = FALSE;
            IPackage_get_IsFramework( row, &framework );
            ok( framework, "first dependency IsFramework %d\n", framework );
            IPackage_Release( row );
        }

        row = NULL;
        hr = IVectorView_Package_GetAt( view, 1, &row );
        ok( hr == S_OK && row, "GetAt(1) hr %#lx\n", hr );
        if (row)
        {
            /* the bare-family entry resolved to the staged package prefixed by it */
            check_package_full_name( row, fw2_full );
            if (SUCCEEDED( IPackage_get_Id( row, &id ) ))
            {
                HSTRING fam = NULL;
                IPackageId_get_FamilyName( id, &fam );
                IPackageId_Release( id );
                ok( fam && !wcscmp( WindowsGetStringRawBuffer( fam, NULL ), fw2_family ),
                        "family %s, expected %s\n", debugstr_hstring( fam ), debugstr_w( fw2_family ) );
                WindowsDeleteString( fam );
            }
            framework = FALSE;
            IPackage_get_IsFramework( row, &framework );
            ok( framework, "second dependency IsFramework %d\n", framework );
            IPackage_Release( row );
        }

        /* the view is bounded: the index past the last row answers E_BOUNDS */
        row = (void *)0xdead;
        hr = IVectorView_Package_GetAt( view, size, &row );
        ok( hr == E_BOUNDS && !row, "GetAt(%u) hr %#lx row %p\n", size, hr, row );

        /* the row the view handed out is found at its own index */
        row = NULL;
        if (SUCCEEDED( IVectorView_Package_GetAt( view, 0, &row ) ) && row)
        {
            BOOLEAN found = FALSE;
            index = 0xdead;
            hr = IVectorView_Package_IndexOf( view, row, &index, &found );
            ok( hr == S_OK && found && index == 0, "IndexOf hr %#lx found %d index %u\n", hr, found, index );
            IPackage_Release( row );
        }

        /* GetMany fills the whole view in order */
        written = 0;
        hr = IVectorView_Package_GetMany( view, 0, ARRAY_SIZE(items), items, &written );
        ok( hr == S_OK && written == size, "GetMany hr %#lx written %u\n", hr, written );
        for (UINT32 i = 0; i < written; i++)
        {
            IPackage_Release( items[i] );
        }

        IVectorView_Package_Release( view );
    }

    if (pkg) IPackage_Release( pkg );
    IPackageManager_Release( pm );

    RegDeleteTreeW( HKEY_CURRENT_USER, appmodel_key );
    RegDeleteTreeW( HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\Microsoft.VCLibs.140.00_14.0.30704.0_x64__8wekyb3d8bbwe" );
    RegDeleteTreeW( HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\Microsoft.NET.Native.Framework.2.2_2.2.29512.0_x64__8wekyb3d8bbwe" );
    FreeLibrary( mod );
}

/* Shared plumbing for the dependency tests: a PackageManager from the
 * activation factory, module kept loaded by the caller. */
static IPackageManager *create_package_manager( HMODULE *mod_out )
{
    static const WCHAR class_name[] = L"Windows.Management.Deployment.PackageManager";
    HRESULT (WINAPI *p_DllGetActivationFactory)( HSTRING, IActivationFactory ** );
    IActivationFactory *factory;
    IInspectable *inspectable;
    IPackageManager *pm = NULL;
    HMODULE mod;
    HSTRING str;
    HRESULT hr;

    mod = LoadLibraryA( "appxdeploymentclient.dll" );
    if (!mod) return NULL;
    p_DllGetActivationFactory = (void *)GetProcAddress( mod, "DllGetActivationFactory" );
    if (!p_DllGetActivationFactory)
    {
        FreeLibrary( mod );
        return NULL;
    }
    WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, &str );
    factory = NULL;
    hr = p_DllGetActivationFactory( str, &factory );
    WindowsDeleteString( str );
    if (hr != S_OK || !factory)
    {
        FreeLibrary( mod );
        return NULL;
    }
    inspectable = NULL;
    hr = IActivationFactory_ActivateInstance( factory, &inspectable );
    IActivationFactory_Release( factory );
    if (SUCCEEDED( hr ))
    {
        hr = IInspectable_QueryInterface( inspectable, &IID_ipm, (void **)&pm );
        IInspectable_Release( inspectable );
    }
    *mod_out = mod;
    return pm;
}

static void seed_dependency_subkey( const WCHAR *index, const WCHAR *full_name,
                                    const WCHAR *name, const WCHAR *min_version )
{
    WCHAR subkey[768];
    HKEY hkey;

    swprintf( subkey, ARRAY_SIZE(subkey), L"%ls\\Dependencies\\%ls", appmodel_key, index );
    if (RegCreateKeyExW( HKEY_CURRENT_USER, subkey, 0, NULL, 0, KEY_WRITE, NULL, &hkey, NULL )) return;
    if (full_name && full_name[0])
        RegSetValueExW( hkey, L"FullName", 0, REG_SZ, (const BYTE *)full_name,
                        (lstrlenW( full_name ) + 1) * sizeof(WCHAR) );
    if (name && name[0])
        RegSetValueExW( hkey, L"Name", 0, REG_SZ, (const BYTE *)name,
                        (lstrlenW( name ) + 1) * sizeof(WCHAR) );
    if (min_version && min_version[0])
        RegSetValueExW( hkey, L"MinVersion", 0, REG_SZ, (const BYTE *)min_version,
                        (lstrlenW( min_version ) + 1) * sizeof(WCHAR) );
    RegCloseKey( hkey );
}

/* The numbered-subkey graph resolves each entry against the staged set with
 * the MinVersion floor: of the satisfying versions the lowest one wins, a bare
 * FullName entry answers directly, and a family with no satisfying staged
 * package is skipped. */
static void test_package_dependencies_subkey( void )
{
    static const WCHAR fw_a1_full[] = L"WineTest.Framework.App_1.2.3.4_x64__t7q2w3e4r5y6";
    static const WCHAR fw_a2_full[] = L"WineTest.Framework.App_2.5.0.0_x64__t7q2w3e4r5y6";
    static const WCHAR fw_b_full[] = L"WineTest.Framework.Low_1.0.0.0_x64__t7q2w3e4r5y6";
    static const WCHAR fw_a1_path[] = L"C:\\WineTestFw\\WineTest.Framework.App_1.2.3.4_x64__t7q2w3e4r5y6";
    static const WCHAR fw_a2_path[] = L"C:\\WineTestFw\\WineTest.Framework.App_2.5.0.0_x64__t7q2w3e4r5y6";
    static const WCHAR fw_b_path[] = L"C:\\WineTestFw\\WineTest.Framework.Low_1.0.0.0_x64__t7q2w3e4r5y6";
    HMODULE mod;
    IPackageManager *pm;
    IPackage *pkg;
    IVectorView_Package *view;
    HSTRING str;
    HRESULT hr;
    UINT32 size = 0;

    pm = create_package_manager( &mod );
    if (!pm)
    {
        ok( FALSE, "no PackageManager for subkey test\n" );
        return;
    }

    seed_package_key( fw_a1_full, fw_a1_path, 1 );
    seed_package_key( fw_a2_full, fw_a2_path, 1 );
    seed_package_key( fw_b_full, fw_b_path, 1 );
    seed_package_key( full_name, staged_path, 0 );
    seed_dependency_subkey( L"0", NULL, L"WineTest.Framework.App", L"1.0.0.0" );
    seed_dependency_subkey( L"1", NULL, L"WineTest.Framework.App", L"2.0.0.0" );
    seed_dependency_subkey( L"2", fw_b_full, NULL, NULL );
    seed_dependency_subkey( L"3", NULL, L"WineTest.Framework.Gone", L"1.0.0.0" );

    pkg = NULL;
    WindowsCreateString( full_name, ARRAY_SIZE(full_name) - 1, &str );
    hr = IPackageManager_FindPackageByPackageFullName( pm, str, &pkg );
    WindowsDeleteString( str );
    ok( hr == S_OK && pkg, "subkey test FindPackage hr %#lx\n", hr );
    if (!pkg) goto done;

    view = NULL;
    hr = IPackage_get_Dependencies( pkg, &view );
    ok( hr == S_OK && view, "get_Dependencies subkey graph hr %#lx\n", hr );
    if (view)
    {
        IPackage *row;

        IVectorView_Package_get_Size( view, &size );
        ok( size == 3, "subkey graph size %u, expected 3\n", size );

        row = NULL;
        if (SUCCEEDED( IVectorView_Package_GetAt( view, 0, &row ) ) && row)
        {
            check_package_full_name( row, fw_a1_full );   /* lowest satisfying 1.0.0.0 */
            IPackage_Release( row );
        }
        row = NULL;
        if (SUCCEEDED( IVectorView_Package_GetAt( view, 1, &row ) ) && row)
        {
            check_package_full_name( row, fw_a2_full );   /* floor 2.0.0.0 skips 1.2.3.4 */
            IPackage_Release( row );
        }
        row = NULL;
        if (SUCCEEDED( IVectorView_Package_GetAt( view, 2, &row ) ) && row)
        {
            check_package_full_name( row, fw_b_full );    /* exact FullName entry */
            IPackage_Release( row );
        }
        IVectorView_Package_Release( view );
    }

done:
    if (pkg) IPackage_Release( pkg );
    IPackageManager_Release( pm );
    RegDeleteTreeW( HKEY_CURRENT_USER, appmodel_key );
    RegDeleteTreeW( HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\WineTest.Framework.App_1.2.3.4_x64__t7q2w3e4r5y6" );
    RegDeleteTreeW( HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\WineTest.Framework.App_2.5.0.0_x64__t7q2w3e4r5y6" );
    RegDeleteTreeW( HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\WineTest.Framework.Low_1.0.0.0_x64__t7q2w3e4r5y6" );
    FreeLibrary( mod );
}

static void write_manifest_file( const WCHAR *path, const char *text )
{
    HANDLE h = CreateFileW( path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL );
    DWORD written;

    if (h == INVALID_HANDLE_VALUE) return;
    WriteFile( h, text, lstrlenA( text ), &written, NULL );
    CloseHandle( h );
}

/* No recorded graph: the package's own AppxManifest.xml answers
 * get_Dependencies, its <PackageDependency> entries resolved against the
 * staged set with their MinVersion floors. */
static void test_package_dependencies_manifest( void )
{
    static const WCHAR fw_a1_full[] = L"WineTest.Framework.App_1.2.3.4_x64__t7q2w3e4r5y6";
    static const WCHAR fw_a2_full[] = L"WineTest.Framework.App_2.5.0.0_x64__t7q2w3e4r5y6";
    static const WCHAR fw_a1_path[] = L"C:\\WineTestFw\\WineTest.Framework.App_1.2.3.4_x64__t7q2w3e4r5y6";
    static const WCHAR fw_a2_path[] = L"C:\\WineTestFw\\WineTest.Framework.App_2.5.0.0_x64__t7q2w3e4r5y6";
    static const char manifest_text[] =
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<Package xmlns=\"http://schemas.microsoft.com/appx/manifest/foundation/windows10\">\n"
        "  <Identity Name=\"WineTest.Deploy\" Version=\"4.5.6.7\" ProcessorArchitecture=\"x64\""
        " Publisher=\"CN=WineTest\" />\n"
        "  <Dependencies>\n"
        "    <PackageDependency Name=\"WineTest.Framework.App\" MinVersion=\"1.2.0.0\" Publisher=\"CN=WineTest\"/>\n"
        "  </Dependencies>\n"
        "</Package>\n";
    WCHAR manifest_path[MAX_PATH];
    HMODULE mod;
    IPackageManager *pm;
    IPackage *pkg, *row;
    IVectorView_Package *view;
    HSTRING str;
    HRESULT hr;
    UINT32 size = 0;

    CreateDirectoryW( L"C:\\WineTestStage", NULL );
    CreateDirectoryW( staged_path, NULL );
    swprintf( manifest_path, ARRAY_SIZE(manifest_path), L"%ls\\AppxManifest.xml", staged_path );
    write_manifest_file( manifest_path, manifest_text );

    pm = create_package_manager( &mod );
    if (!pm)
    {
        ok( FALSE, "no PackageManager for manifest test\n" );
        return;
    }

    seed_package_key( fw_a1_full, fw_a1_path, 1 );
    seed_package_key( fw_a2_full, fw_a2_path, 1 );
    seed_package_key( full_name, staged_path, 0 );

    pkg = NULL;
    WindowsCreateString( full_name, ARRAY_SIZE(full_name) - 1, &str );
    hr = IPackageManager_FindPackageByPackageFullName( pm, str, &pkg );
    WindowsDeleteString( str );
    ok( hr == S_OK && pkg, "manifest test FindPackage hr %#lx\n", hr );
    if (pkg)
    {
        view = NULL;
        hr = IPackage_get_Dependencies( pkg, &view );
        ok( hr == S_OK && view, "get_Dependencies manifest graph hr %#lx\n", hr );
        if (view)
        {
            IVectorView_Package_get_Size( view, &size );
            ok( size == 1, "manifest graph size %u, expected 1\n", size );
            row = NULL;
            if (SUCCEEDED( IVectorView_Package_GetAt( view, 0, &row ) ) && row)
            {
                check_package_full_name( row, fw_a1_full );
                IPackage_Release( row );
            }
            IVectorView_Package_Release( view );
        }
        IPackage_Release( pkg );
    }

    IPackageManager_Release( pm );
    RegDeleteTreeW( HKEY_CURRENT_USER, appmodel_key );
    RegDeleteTreeW( HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\WineTest.Framework.App_1.2.3.4_x64__t7q2w3e4r5y6" );
    RegDeleteTreeW( HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\WineTest.Framework.App_2.5.0.0_x64__t7q2w3e4r5y6" );
    FreeLibrary( mod );
}

/* AppxRegisterPackageManifest parses <PackageDependency Name MinVersion>,
 * resolves each against the staged frameworks honoring the floor, and persists
 * the resolved FullName (plus the requested Name and MinVersion) under
 * Packages\<FullName>\Dependencies\<index>. */
static void test_register_manifest_dependencies( void )
{
    static const WCHAR fw_full[] = L"WineTest.Framework.App_1.2.3.4_x64__t7q2w3e4r5y6";
    static const WCHAR fw_path[] = L"C:\\WineTestDep\\WineTest.Framework.App_1.2.3.4_x64__t7q2w3e4r5y6";
    static const WCHAR app_dir[] = L"C:\\WineTestDep\\WineTest.DepApp_4.5.6.7_x64__t7q2w3e4r5y6";
    static const WCHAR app_full[] = L"WineTest.DepApp_4.5.6.7_x64__t7q2w3e4r5y6";
    static const char manifest_text[] =
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<Package xmlns=\"http://schemas.microsoft.com/appx/manifest/foundation/windows10\">\n"
        "  <Identity Name=\"WineTest.DepApp\" Version=\"4.5.6.7\" ProcessorArchitecture=\"x64\""
        " Publisher=\"CN=WineTest\" />\n"
        "  <Dependencies>\n"
        "    <PackageDependency Name=\"WineTest.Framework.App\" MinVersion=\"1.2.3.0\" Publisher=\"CN=WineTest\"/>\n"
        "    <PackageDependency Name=\"WineTest.Framework.App\" MinVersion=\"9.9.9.9\" Publisher=\"CN=WineTest\"/>\n"
        "    <PackageDependency Name=\"WineTest.Framework.Gone\" MinVersion=\"1.0.0.0\"/>\n"
        "  </Dependencies>\n"
        "</Package>\n";
    WCHAR manifest_path[MAX_PATH], subkey[768];
    HRESULT (WINAPI *p_AppxRegisterPackageManifest)( const WCHAR * );
    HMODULE mod;
    IPackageManager *pm;
    IPackage *pkg, *row;
    IVectorView_Package *view;
    HKEY hkey;
    HSTRING str;
    HRESULT hr;
    WCHAR buf[512];
    DWORD size, type;
    UINT32 vsize = 0;

    mod = LoadLibraryA( "appxdeploymentclient.dll" );
    if (!mod) return;
    p_AppxRegisterPackageManifest = (void *)GetProcAddress( mod, "AppxRegisterPackageManifest" );
    ok( p_AppxRegisterPackageManifest != NULL, "AppxRegisterPackageManifest not exported\n" );
    if (!p_AppxRegisterPackageManifest)
    {
        FreeLibrary( mod );
        return;
    }

    CreateDirectoryW( L"C:\\WineTestDep", NULL );
    CreateDirectoryW( app_dir, NULL );
    seed_package_key( fw_full, fw_path, 1 );

    swprintf( manifest_path, ARRAY_SIZE(manifest_path), L"%ls\\AppxManifest.xml", app_dir );
    write_manifest_file( manifest_path, manifest_text );

    hr = p_AppxRegisterPackageManifest( manifest_path );
    ok( hr == S_OK, "AppxRegisterPackageManifest hr %#lx\n", hr );

    /* the resolved graph persisted: index 0 carries the fw the floor accepts */
    swprintf( subkey, ARRAY_SIZE(subkey),
              L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\%ls\\Dependencies\\0",
              app_full );
    hkey = 0;
    hr = RegOpenKeyExW( HKEY_CURRENT_USER, subkey, 0, KEY_READ, &hkey );
    ok( hr == ERROR_SUCCESS, "Dependencies\\0 subkey hr %#lx\n", hr );
    if (hr == ERROR_SUCCESS)
    {
        size = sizeof(buf);
        type = 0;
        buf[0] = 0;
        hr = RegQueryValueExW( hkey, L"FullName", NULL, &type, (BYTE *)buf, &size );
        ok( hr == ERROR_SUCCESS && type == REG_SZ && !wcscmp( buf, fw_full ),
                "persisted FullName %s\n", debugstr_w( buf ) );
        size = sizeof(buf);
        type = 0;
        buf[0] = 0;
        if (RegQueryValueExW( hkey, L"MinVersion", NULL, &type, (BYTE *)buf, &size ) == ERROR_SUCCESS)
            ok( !wcscmp( buf, L"1.2.3.0" ), "persisted MinVersion %s\n", debugstr_w( buf ) );
        RegCloseKey( hkey );
    }

    /* and it reads back through the COM face: one row, the floor picked it */
    pm = create_package_manager( &mod );
    if (pm)
    {
        pkg = NULL;
        WindowsCreateString( app_full, ARRAY_SIZE(app_full) - 1, &str );
        hr = IPackageManager_FindPackageByPackageFullName( pm, str, &pkg );
        WindowsDeleteString( str );
        ok( hr == S_OK && pkg, "register test FindPackage hr %#lx\n", hr );
        if (pkg)
        {
            view = NULL;
            hr = IPackage_get_Dependencies( pkg, &view );
            ok( hr == S_OK && view, "register test get_Dependencies hr %#lx\n", hr );
            if (view)
            {
                IVectorView_Package_get_Size( view, &vsize );
                ok( vsize == 1, "register graph size %u, expected 1\n", vsize );
                row = NULL;
                if (SUCCEEDED( IVectorView_Package_GetAt( view, 0, &row ) ) && row)
                {
                    check_package_full_name( row, fw_full );
                    IPackage_Release( row );
                }
                IVectorView_Package_Release( view );
            }
            IPackage_Release( pkg );
        }
        IPackageManager_Release( pm );
    }

    swprintf( subkey, ARRAY_SIZE(subkey),
              L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\%ls", app_full );
    RegDeleteTreeW( HKEY_CURRENT_USER, subkey );
    RegDeleteTreeW( HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\WineTest.Framework.App_1.2.3.4_x64__t7q2w3e4r5y6" );
    FreeLibrary( mod );
}

static const IID IID_iiterable_uri = {0xb0d63b78, 0x78ad, 0x5e31, {0xb6, 0xd8, 0xe3, 0x2a, 0x0e, 0x16, 0xc4, 0x47}};
static const IID IID_iiterator_uri = {0x1c157d0f, 0x5efe, 0x5cec, {0xbb, 0xd6, 0x0c, 0x6c, 0xe9, 0xaf, 0x07, 0xa5}};

struct path_uri
{
    IUriRuntimeClass IUriRuntimeClass_iface;
    LONG ref;
    WCHAR path[MAX_PATH];
};

static inline struct path_uri *path_uri_from_iface( IUriRuntimeClass *iface )
{
    return CONTAINING_RECORD( iface, struct path_uri, IUriRuntimeClass_iface );
}

static HRESULT WINAPI path_uri_QueryInterface( IUriRuntimeClass *iface, REFIID iid, void **out )
{
    struct path_uri *impl = path_uri_from_iface( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_iinspectable ) ||
        IsEqualGUID( iid, &IID_iuri ))
    {
        *out = &impl->IUriRuntimeClass_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI path_uri_AddRef( IUriRuntimeClass *iface )
{
    return InterlockedIncrement( &path_uri_from_iface( iface )->ref );
}
static ULONG WINAPI path_uri_Release( IUriRuntimeClass *iface )
{
    return InterlockedDecrement( &path_uri_from_iface( iface )->ref );
}
static HRESULT WINAPI path_uri_get_Path( IUriRuntimeClass *iface, HSTRING *value )
{
    const WCHAR *p = path_uri_from_iface( iface )->path;
    return WindowsCreateString( p, lstrlenW( p ), value );
}

static const struct IUriRuntimeClassVtbl path_uri_vtbl =
{
    path_uri_QueryInterface,
    path_uri_AddRef,
    path_uri_Release,
    uri_GetIids,
    uri_GetRuntimeClassName,
    uri_GetTrustLevel,
    uri_string,
    uri_string,
    uri_string,
    uri_string,
    uri_string,
    uri_string,
    uri_string,
    path_uri_get_Path,
    uri_string,
    uri_decoder,
    uri_string,
    uri_string,
    uri_string,
    uri_int,
    uri_bool,
    uri_equals,
    uri_combine,
};

struct test_uri_list
{
    IIterable_Uri IIterable_Uri_iface;
    IIterator_Uri IIterator_Uri_iface;
    LONG ref;
    IUriRuntimeClass *item;
    UINT32 pos;
};

static inline struct test_uri_list *test_uri_list_from_iterable( IIterable_Uri *iface )
{
    return CONTAINING_RECORD( iface, struct test_uri_list, IIterable_Uri_iface );
}
static inline struct test_uri_list *test_uri_list_from_iterator( IIterator_Uri *iface )
{
    return CONTAINING_RECORD( iface, struct test_uri_list, IIterator_Uri_iface );
}

static HRESULT WINAPI test_uri_list_QI( IIterable_Uri *iface, REFIID iid, void **out )
{
    struct test_uri_list *impl = test_uri_list_from_iterable( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_iinspectable ) ||
        IsEqualGUID( iid, &IID_iiterable_uri ))
    {
        *out = &impl->IIterable_Uri_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI test_uri_list_AddRef( IIterable_Uri *iface )
{
    return InterlockedIncrement( &test_uri_list_from_iterable( iface )->ref );
}
static ULONG WINAPI test_uri_list_Release( IIterable_Uri *iface )
{
    return InterlockedDecrement( &test_uri_list_from_iterable( iface )->ref );
}
static HRESULT WINAPI test_uri_list_GetIids( IIterable_Uri *iface, ULONG *c, IID **i )
{
    *c = 0; *i = NULL; return S_OK;
}
static HRESULT WINAPI test_uri_list_GetRuntimeClassName( IIterable_Uri *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IIterable`1<Windows.Foundation.Uri>", 65, n );
}
static HRESULT WINAPI test_uri_list_GetTrustLevel( IIterable_Uri *iface, TrustLevel *tl )
{
    *tl = BaseTrust; return S_OK;
}
static HRESULT WINAPI test_uri_list_First( IIterable_Uri *iface, IIterator_Uri **iter )
{
    struct test_uri_list *impl = test_uri_list_from_iterable( iface );
    impl->pos = 0;
    *iter = &impl->IIterator_Uri_iface;
    InterlockedIncrement( &impl->ref );
    return S_OK;
}
static const struct IIterable_UriVtbl test_uri_list_vtbl =
{
    test_uri_list_QI,
    test_uri_list_AddRef,
    test_uri_list_Release,
    test_uri_list_GetIids,
    test_uri_list_GetRuntimeClassName,
    test_uri_list_GetTrustLevel,
    test_uri_list_First,
};

static HRESULT WINAPI test_uri_iter_QI( IIterator_Uri *iface, REFIID iid, void **out )
{
    struct test_uri_list *impl = test_uri_list_from_iterator( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_iinspectable ) ||
        IsEqualGUID( iid, &IID_iiterator_uri ))
    {
        *out = &impl->IIterator_Uri_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI test_uri_iter_AddRef( IIterator_Uri *iface )
{
    return InterlockedIncrement( &test_uri_list_from_iterator( iface )->ref );
}
static ULONG WINAPI test_uri_iter_Release( IIterator_Uri *iface )
{
    return InterlockedDecrement( &test_uri_list_from_iterator( iface )->ref );
}
static HRESULT WINAPI test_uri_iter_GetIids( IIterator_Uri *iface, ULONG *c, IID **i )
{
    *c = 0; *i = NULL; return S_OK;
}
static HRESULT WINAPI test_uri_iter_GetRuntimeClassName( IIterator_Uri *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IIterator`1<Windows.Foundation.Uri>", 65, n );
}
static HRESULT WINAPI test_uri_iter_GetTrustLevel( IIterator_Uri *iface, TrustLevel *tl )
{
    *tl = BaseTrust; return S_OK;
}
static HRESULT WINAPI test_uri_iter_get_Current( IIterator_Uri *iface, IUriRuntimeClass **val )
{
    struct test_uri_list *impl = test_uri_list_from_iterator( iface );
    if (impl->pos != 0) return E_BOUNDS;
    *val = impl->item;
    IUriRuntimeClass_AddRef( *val );
    return S_OK;
}
static HRESULT WINAPI test_uri_iter_get_HasCurrent( IIterator_Uri *iface, boolean *val )
{
    struct test_uri_list *impl = test_uri_list_from_iterator( iface );
    *val = (impl->pos == 0);
    return S_OK;
}
static HRESULT WINAPI test_uri_iter_MoveNext( IIterator_Uri *iface, boolean *val )
{
    struct test_uri_list *impl = test_uri_list_from_iterator( iface );
    impl->pos++;
    *val = FALSE;
    return S_OK;
}
static HRESULT WINAPI test_uri_iter_GetMany( IIterator_Uri *iface, UINT32 cap, IUriRuntimeClass **items, UINT32 *actual )
{
    *actual = 0;
    return S_OK;
}
static const struct IIterator_UriVtbl test_uri_iter_vtbl =
{
    test_uri_iter_QI,
    test_uri_iter_AddRef,
    test_uri_iter_Release,
    test_uri_iter_GetIids,
    test_uri_iter_GetRuntimeClassName,
    test_uri_iter_GetTrustLevel,
    test_uri_iter_get_Current,
    test_uri_iter_get_HasCurrent,
    test_uri_iter_MoveNext,
    test_uri_iter_GetMany,
};

static void write_stored_appx_zip( const WCHAR *zip_path, const char *manifest_xml )
{
    static const char fname[] = "AppxManifest.xml";
    DWORD xml_len = lstrlenA( manifest_xml );
    DWORD fn_len = sizeof(fname) - 1;
    DWORD lfh_len = 30 + fn_len;
    DWORD cd_off = lfh_len + xml_len;
    DWORD cd_len = 46 + fn_len;
    BYTE hdr[64];
    HANDLE h = CreateFileW( zip_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL );
    DWORD wr;

    if (h == INVALID_HANDLE_VALUE) return;

    /* Local file header */
    memset( hdr, 0, sizeof(hdr) );
    hdr[0] = 0x50; hdr[1] = 0x4b; hdr[2] = 0x03; hdr[3] = 0x04;
    hdr[4] = 20;
    hdr[18] = (BYTE)xml_len; hdr[19] = (BYTE)(xml_len >> 8);
    hdr[22] = (BYTE)xml_len; hdr[23] = (BYTE)(xml_len >> 8);
    hdr[26] = (BYTE)fn_len;
    WriteFile( h, hdr, 30, &wr, NULL );
    WriteFile( h, fname, fn_len, &wr, NULL );
    WriteFile( h, manifest_xml, xml_len, &wr, NULL );

    /* Central directory header */
    memset( hdr, 0, sizeof(hdr) );
    hdr[0] = 0x50; hdr[1] = 0x4b; hdr[2] = 0x01; hdr[3] = 0x02;
    hdr[4] = 20; hdr[6] = 20;
    hdr[20] = (BYTE)xml_len; hdr[21] = (BYTE)(xml_len >> 8);
    hdr[24] = (BYTE)xml_len; hdr[25] = (BYTE)(xml_len >> 8);
    hdr[28] = (BYTE)fn_len;
    WriteFile( h, hdr, 46, &wr, NULL );
    WriteFile( h, fname, fn_len, &wr, NULL );

    /* EOCD */
    memset( hdr, 0, sizeof(hdr) );
    hdr[0] = 0x50; hdr[1] = 0x4b; hdr[2] = 0x05; hdr[3] = 0x06;
    hdr[8] = 1; hdr[10] = 1;
    hdr[12] = (BYTE)cd_len; hdr[13] = (BYTE)(cd_len >> 8);
    hdr[16] = (BYTE)cd_off; hdr[17] = (BYTE)(cd_off >> 8);
    WriteFile( h, hdr, 22, &wr, NULL );
    CloseHandle( h );
}

/* Staging/registering a framework .appx/.msix (<Framework>true</Framework>)
 * sets IPackage::IsFramework == TRUE and Framework == 1 in registry. */
static void test_register_framework_package( void )
{
    static const WCHAR appx_path[] = L"C:\\WineTestFwZip\\WineTest.ZipFw.appx";
    static const char fw_manifest[] =
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<Package xmlns=\"http://schemas.microsoft.com/appx/manifest/foundation/windows10\">\n"
        "  <Identity Name=\"WineTest.ZipFw\" Version=\"2.1.0.0\" ProcessorArchitecture=\"x64\""
        " Publisher=\"CN=Microsoft Corporation, O=Microsoft Corporation, L=Redmond, S=Washington, C=US\" />\n"
        "  <Properties><Framework>true</Framework></Properties>\n"
        "</Package>\n";
    static const WCHAR fw_full[] = L"WineTest.ZipFw_2.1.0.0_x64__8wekyb3d8bbwe";
    static const WCHAR fw_reg[] =
        L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\WineTest.ZipFw_2.1.0.0_x64__8wekyb3d8bbwe";
    static const WCHAR winapps_dir[] = L"C:\\Program Files\\WindowsApps\\WineTest.ZipFw_2.1.0.0_x64__8wekyb3d8bbwe";
    static const WCHAR winapps_man[] =
        L"C:\\Program Files\\WindowsApps\\WineTest.ZipFw_2.1.0.0_x64__8wekyb3d8bbwe\\AppxManifest.xml";
    struct path_uri fw_uri = { { &path_uri_vtbl }, 1 };
    HMODULE mod;
    IPackageManager *pm;
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *op = NULL;
    IPackage *pkg = NULL;
    HSTRING str;
    HRESULT hr;
    boolean is_fw = FALSE;
    HKEY hkey;
    DWORD val = 0, type = 0, size = sizeof(val);

    CreateDirectoryW( L"C:\\WineTestFwZip", NULL );
    write_stored_appx_zip( appx_path, fw_manifest );
    lstrcpyW( fw_uri.path, appx_path );

    pm = create_package_manager( &mod );
    if (!pm)
    {
        ok( FALSE, "no PackageManager for framework test\n" );
        return;
    }

    hr = IPackageManager_AddPackageAsync( pm, &fw_uri.IUriRuntimeClass_iface, NULL, DeploymentOptions_None, &op );
    ok( hr == S_OK && op != NULL, "AddPackageAsync(framework .appx) hr %#lx op %p\n", hr, op );
    if (op) IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_Release( op );

    WindowsCreateString( fw_full, ARRAY_SIZE(fw_full) - 1, &str );
    hr = IPackageManager_FindPackageByPackageFullName( pm, str, &pkg );
    WindowsDeleteString( str );
    ok( hr == S_OK && pkg != NULL, "FindPackageByPackageFullName(ZipFw) hr %#lx pkg %p\n", hr, pkg );
    if (pkg)
    {
        hr = IPackage_get_IsFramework( pkg, &is_fw );
        ok( hr == S_OK && is_fw == TRUE, "ZipFw IsFramework %d hr %#lx\n", is_fw, hr );
        IPackage_Release( pkg );
    }

    ok( !RegOpenKeyExW( HKEY_CURRENT_USER, fw_reg, 0, KEY_READ, &hkey ), "HKCU ZipFw key missing\n" );
    if (RegOpenKeyExW( HKEY_CURRENT_USER, fw_reg, 0, KEY_READ, &hkey ) == ERROR_SUCCESS)
    {
        hr = RegQueryValueExW( hkey, L"Framework", NULL, &type, (BYTE *)&val, &size );
        ok( hr == ERROR_SUCCESS && type == REG_DWORD && val == 1,
            "ZipFw Framework=%lu type=%lu hr=%ld\n", val, type, hr );
        RegCloseKey( hkey );
    }

    IPackageManager_Release( pm );
    RegDeleteTreeW( HKEY_CURRENT_USER, fw_reg );
    RegDeleteTreeW( HKEY_LOCAL_MACHINE, fw_reg );
    DeleteFileW( winapps_man );
    RemoveDirectoryW( winapps_dir );
    DeleteFileW( appx_path );
    RemoveDirectoryW( L"C:\\WineTestFwZip" );
    FreeLibrary( mod );
}

/* AddPackageAsync with dependencyPackageUris registers dependencies before
 * the main package and populates IPackage::Dependencies. */
static void test_add_package_with_dependencies( void )
{
    static const WCHAR fw_dir[] = L"C:\\WineTestAddDep\\WineTest.DepFw_1.4.0.0_x64__8wekyb3d8bbwe";
    static const WCHAR app_dir[] = L"C:\\WineTestAddDep\\WineTest.MainApp_3.0.0.0_x64__8wekyb3d8bbwe";
    static const WCHAR fw_full[] = L"WineTest.DepFw_1.4.0.0_x64__8wekyb3d8bbwe";
    static const WCHAR app_full[] = L"WineTest.MainApp_3.0.0.0_x64__8wekyb3d8bbwe";
    static const char fw_manifest[] =
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<Package xmlns=\"http://schemas.microsoft.com/appx/manifest/foundation/windows10\">\n"
        "  <Identity Name=\"WineTest.DepFw\" Version=\"1.4.0.0\" ProcessorArchitecture=\"x64\""
        " Publisher=\"CN=Microsoft Corporation, O=Microsoft Corporation, L=Redmond, S=Washington, C=US\" />\n"
        "  <Properties><Framework>True</Framework></Properties>\n"
        "</Package>\n";
    static const char app_manifest[] =
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<Package xmlns=\"http://schemas.microsoft.com/appx/manifest/foundation/windows10\">\n"
        "  <Identity Name=\"WineTest.MainApp\" Version=\"3.0.0.0\" ProcessorArchitecture=\"x64\""
        " Publisher=\"CN=Microsoft Corporation, O=Microsoft Corporation, L=Redmond, S=Washington, C=US\" />\n"
        "  <Dependencies>\n"
        "    <PackageDependency Name=\"WineTest.DepFw\" MinVersion=\"1.0.0.0\" />\n"
        "  </Dependencies>\n"
        "</Package>\n";
    struct path_uri fw_uri = { { &path_uri_vtbl }, 1 };
    struct path_uri app_uri = { { &path_uri_vtbl }, 1 };
    struct test_uri_list dep_list = { { &test_uri_list_vtbl }, { &test_uri_iter_vtbl }, 1, &fw_uri.IUriRuntimeClass_iface, 0 };
    WCHAR man_path[MAX_PATH], fw_reg[512], app_reg[512];
    HMODULE mod;
    IPackageManager *pm;
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *op = NULL;
    IPackage *pkg = NULL, *row = NULL;
    IVectorView_Package *view = NULL;
    HSTRING str;
    HRESULT hr;
    UINT32 size = 0;

    CreateDirectoryW( L"C:\\WineTestAddDep", NULL );
    CreateDirectoryW( fw_dir, NULL );
    CreateDirectoryW( app_dir, NULL );
    swprintf( man_path, ARRAY_SIZE(man_path), L"%ls\\AppxManifest.xml", fw_dir );
    write_manifest_file( man_path, fw_manifest );
    swprintf( man_path, ARRAY_SIZE(man_path), L"%ls\\AppxManifest.xml", app_dir );
    write_manifest_file( man_path, app_manifest );

    lstrcpyW( fw_uri.path, fw_dir );
    lstrcpyW( app_uri.path, app_dir );

    pm = create_package_manager( &mod );
    if (!pm)
    {
        ok( FALSE, "no PackageManager for dependencyPackageUris test\n" );
        return;
    }

    hr = IPackageManager_AddPackageAsync( pm, &app_uri.IUriRuntimeClass_iface,
                                          &dep_list.IIterable_Uri_iface, DeploymentOptions_None, &op );
    ok( hr == S_OK && op != NULL, "AddPackageAsync(with dependencyPackageUris) hr %#lx op %p\n", hr, op );
    if (op) IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_Release( op );

    WindowsCreateString( app_full, ARRAY_SIZE(app_full) - 1, &str );
    hr = IPackageManager_FindPackageByPackageFullName( pm, str, &pkg );
    WindowsDeleteString( str );
    ok( hr == S_OK && pkg != NULL, "FindPackage(MainApp) hr %#lx pkg %p\n", hr, pkg );
    if (pkg)
    {
        hr = IPackage_get_Dependencies( pkg, &view );
        ok( hr == S_OK && view != NULL, "get_Dependencies hr %#lx view %p\n", hr, view );
        if (view)
        {
            IVectorView_Package_get_Size( view, &size );
            ok( size == 1, "Dependencies size %u, expected 1\n", size );
            if (SUCCEEDED( IVectorView_Package_GetAt( view, 0, &row ) ) && row)
            {
                boolean is_fw = FALSE;
                check_package_full_name( row, fw_full );
                IPackage_get_IsFramework( row, &is_fw );
                ok( is_fw == TRUE, "dependency IsFramework %d, expected TRUE\n", is_fw );
                IPackage_Release( row );
            }
            IVectorView_Package_Release( view );
        }
        IPackage_Release( pkg );
    }

    IPackageManager_Release( pm );
    swprintf( fw_reg, ARRAY_SIZE(fw_reg),
              L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\%ls", fw_full );
    swprintf( app_reg, ARRAY_SIZE(app_reg),
              L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\%ls", app_full );
    RegDeleteTreeW( HKEY_CURRENT_USER, fw_reg );
    RegDeleteTreeW( HKEY_LOCAL_MACHINE, fw_reg );
    RegDeleteTreeW( HKEY_CURRENT_USER, app_reg );
    RegDeleteTreeW( HKEY_LOCAL_MACHINE, app_reg );
    swprintf( man_path, ARRAY_SIZE(man_path), L"%ls\\AppxManifest.xml", fw_dir );
    DeleteFileW( man_path );
    swprintf( man_path, ARRAY_SIZE(man_path), L"%ls\\AppxManifest.xml", app_dir );
    DeleteFileW( man_path );
    RemoveDirectoryW( fw_dir );
    RemoveDirectoryW( app_dir );
    RemoveDirectoryW( L"C:\\WineTestAddDep" );
    FreeLibrary( mod );
}

struct test_cat_handler
{
    HRESULT (WINAPI *QueryInterface)( void *iface, REFIID iid, void **out );
    ULONG (WINAPI *AddRef)( void *iface );
    ULONG (WINAPI *Release)( void *iface );
    HRESULT (WINAPI *Invoke)( void *iface, IPackageCatalog *sender, IInspectable *args );
};

struct test_cat_sink
{
    const struct test_cat_handler *lpVtbl;
    LONG ref;
    LONG count;
    WCHAR last_full_name[256];
};

static HRESULT WINAPI test_cat_sink_QI( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ))
    {
        *out = iface;
        InterlockedIncrement( &((struct test_cat_sink *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI test_cat_sink_AddRef( void *iface )
{
    return InterlockedIncrement( &((struct test_cat_sink *)iface)->ref );
}

static ULONG WINAPI test_cat_sink_Release( void *iface )
{
    return InterlockedDecrement( &((struct test_cat_sink *)iface)->ref );
}

static HRESULT WINAPI test_cat_sink_Invoke( void *iface, IPackageCatalog *sender, IInspectable *args )
{
    struct test_cat_sink *sink = iface;
    InterlockedIncrement( &sink->count );
    return S_OK;
}

static const struct test_cat_handler test_cat_sink_vtbl =
{
    test_cat_sink_QI,
    test_cat_sink_AddRef,
    test_cat_sink_Release,
    test_cat_sink_Invoke,
};

static void test_store_lifecycle( void )
{
    static const WCHAR repo_key[] = L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages\\WineTest.Life_1.0.0.0_x64__t7q2w3e4r5y6";
    static const WCHAR fam_key[] = L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Families\\WineTest.Life_t7q2w3e4r5y6\\WineTest.Life_1.0.0.0_x64__t7q2w3e4r5y6";
    static const WCHAR state_key[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\StateRepository\\Package\\WineTest.Life_1.0.0.0_x64__t7q2w3e4r5y6";
    static const WCHAR full_v1[] = L"WineTest.Life_1.0.0.0_x64__t7q2w3e4r5y6";
    static const WCHAR full_v2[] = L"WineTest.Life_2.0.0.0_x64__t7q2w3e4r5y6";
    static const WCHAR fam_name[] = L"WineTest.Life_t7q2w3e4r5y6";
    static const WCHAR cat_class[] = L"Windows.ApplicationModel.PackageCatalog";
    HRESULT (WINAPI *p_DllGetActivationFactory)( HSTRING, IActivationFactory ** );
    HMODULE mod;
    IActivationFactory *pm_factory = NULL, *cat_factory = NULL;
    IInspectable *insp = NULL;
    IPackageManager *pm = NULL;
    IPackageCatalogStatics *statics = NULL;
    IPackageCatalog *catalog = NULL;
    IIterable_Package *iterable = NULL;
    IIterator_Package *iter = NULL;
    struct path_uri uri_v2 = { { &path_uri_vtbl }, 1, {0} };
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *op = NULL;
    struct test_cat_sink uninstall_sink = { &test_cat_sink_vtbl, 1, 0, {0} };
    struct test_cat_sink status_sink = { &test_cat_sink_vtbl, 1, 0, {0} };
    struct test_cat_sink update_sink = { &test_cat_sink_vtbl, 1, 0, {0} };
    EventRegistrationToken tok_uninst = {0}, tok_status = {0}, tok_update = {0};
    HSTRING hstr, cls;
    HKEY hkey;
    HRESULT hr;
    boolean has = FALSE;
    BOOL found_v1 = FALSE, found_v2 = FALSE;

    mod = LoadLibraryA( "appxdeploymentclient.dll" );
    ok( mod != NULL, "failed to load appxdeploymentclient.dll\n" );
    if (!mod) return;
    p_DllGetActivationFactory = (void *)GetProcAddress( mod, "DllGetActivationFactory" );
    ok( p_DllGetActivationFactory != NULL, "DllGetActivationFactory missing\n" );
    if (!p_DllGetActivationFactory) { FreeLibrary( mod ); return; }

    WindowsCreateString( RuntimeClass_Windows_Management_Deployment_PackageManager,
                         ARRAY_SIZE(RuntimeClass_Windows_Management_Deployment_PackageManager) - 1, &cls );
    hr = p_DllGetActivationFactory( cls, &pm_factory );
    WindowsDeleteString( cls );
    ok( hr == S_OK && pm_factory != NULL, "DllGetActivationFactory PackageManager hr %#lx\n", hr );
    hr = IActivationFactory_ActivateInstance( pm_factory, &insp );
    IActivationFactory_Release( pm_factory );
    ok( hr == S_OK && insp != NULL, "ActivateInstance PackageManager hr %#lx\n", hr );
    pm = (IPackageManager *)insp;

    if (!RegCreateKeyExW( HKEY_CURRENT_USER, repo_key, 0, NULL, 0, KEY_WRITE, NULL, &hkey, NULL ))
    {
        static const WCHAR path[] = L"C:\\WineTestLifeV1";
        RegSetValueExW( hkey, L"PackageRootFolder", 0, REG_SZ, (const BYTE *)path, sizeof(path) );
        RegCloseKey( hkey );
    }
    if (!RegCreateKeyExW( HKEY_CURRENT_USER, fam_key, 0, NULL, 0, KEY_WRITE, NULL, &hkey, NULL ))
        RegCloseKey( hkey );
    if (!RegCreateKeyExW( HKEY_CURRENT_USER, state_key, 0, NULL, 0, KEY_WRITE, NULL, &hkey, NULL ))
    {
        static const WCHAR path[] = L"C:\\WineTestLifeV1";
        RegSetValueExW( hkey, L"PackageFullName", 0, REG_SZ, (const BYTE *)full_v1, sizeof(full_v1) );
        RegSetValueExW( hkey, L"InstalledLocation", 0, REG_SZ, (const BYTE *)path, sizeof(path) );
        RegCloseKey( hkey );
    }

    hr = IPackageManager_FindPackagesByUserSecurityId( pm, NULL, &iterable );
    ok( hr == S_OK && iterable != NULL, "FindPackagesByUserSecurityId hr %#lx\n", hr );
    if (SUCCEEDED( hr ) && iterable)
    {
        hr = IIterable_Package_First( iterable, &iter );
        ok( hr == S_OK && iter != NULL, "First hr %#lx\n", hr );
        hr = IIterator_Package_get_HasCurrent( iter, &has );
        while (SUCCEEDED( hr ) && has)
        {
            IPackage *pkg = NULL;
            IPackageId *pid = NULL;
            if (SUCCEEDED( IIterator_Package_get_Current( iter, &pkg ) ) && pkg)
            {
                if (SUCCEEDED( IPackage_get_Id( pkg, &pid ) ) && pid)
                {
                    HSTRING fn = NULL;
                    if (SUCCEEDED( IPackageId_get_FullName( pid, &fn ) ) && fn)
                    {
                        const WCHAR *s = WindowsGetStringRawBuffer( fn, NULL );
                        if (s && !wcsicmp( s, full_v1 )) found_v1 = TRUE;
                        WindowsDeleteString( fn );
                    }
                    IPackageId_Release( pid );
                }
                IPackage_Release( pkg );
            }
            has = FALSE;
            hr = IIterator_Package_MoveNext( iter, &has );
        }
        IIterator_Package_Release( iter );
        IIterable_Package_Release( iterable );
    }
    ok( found_v1, "FindPackagesByUserSecurityId did not enumerate Repository/StateRepository package\n" );

    WindowsCreateString( cat_class, ARRAY_SIZE(cat_class) - 1, &cls );
    hr = p_DllGetActivationFactory( cls, &cat_factory );
    WindowsDeleteString( cls );
    ok( hr == S_OK && cat_factory != NULL, "DllGetActivationFactory PackageCatalog hr %#lx\n", hr );
    hr = IActivationFactory_QueryInterface( cat_factory, &IID_ipackagecatalogstatics, (void **)&statics );
    IActivationFactory_Release( cat_factory );
    ok( hr == S_OK && statics != NULL, "QI IPackageCatalogStatics hr %#lx\n", hr );

    hr = statics->lpVtbl->OpenForCurrentUser( statics, &catalog );
    ok( hr == S_OK && catalog != NULL, "OpenForCurrentUser hr %#lx\n", hr );

    hr = catalog->lpVtbl->add_PackageUninstalling( catalog, &uninstall_sink, &tok_uninst );
    ok( hr == S_OK, "add_PackageUninstalling hr %#lx\n", hr );
    hr = catalog->lpVtbl->add_PackageStatusChanged( catalog, &status_sink, &tok_status );
    ok( hr == S_OK, "add_PackageStatusChanged hr %#lx\n", hr );
    hr = catalog->lpVtbl->add_PackageUpdating( catalog, &update_sink, &tok_update );
    ok( hr == S_OK, "add_PackageUpdating hr %#lx\n", hr );

    swprintf( uri_v2.path, ARRAY_SIZE(uri_v2.path), L"/C:/%ls", full_v2 );
    hr = IPackageManager_UpdatePackageAsync( pm, &uri_v2.IUriRuntimeClass_iface, NULL, 0, &op );
    ok( hr == S_OK && op != NULL, "UpdatePackageAsync hr %#lx\n", hr );
    if (op) IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_Release( op );
    op = NULL;

    ok( update_sink.count >= 1, "expected PackageUpdating notification, got %ld\n", update_sink.count );
    ok( status_sink.count >= 1, "expected PackageStatusChanged notification on update, got %ld\n", status_sink.count );
    ok( RegOpenKeyExW( HKEY_CURRENT_USER, repo_key, 0, KEY_READ, &hkey ) != ERROR_SUCCESS,
        "stale v1 Repository\\Packages key still exists after update\n" );
    ok( RegOpenKeyExW( HKEY_CURRENT_USER, state_key, 0, KEY_READ, &hkey ) != ERROR_SUCCESS,
        "stale v1 StateRepository key still exists after update\n" );

    WindowsCreateString( fam_name, ARRAY_SIZE(fam_name) - 1, &hstr );
    hr = IPackageManager_FindPackagesByPackageFamilyName( pm, hstr, &iterable );
    WindowsDeleteString( hstr );
    ok( hr == S_OK && iterable != NULL, "FindPackagesByPackageFamilyName hr %#lx\n", hr );
    found_v1 = FALSE;
    found_v2 = FALSE;
    if (SUCCEEDED( hr ) && iterable)
    {
        hr = IIterable_Package_First( iterable, &iter );
        has = FALSE;
        hr = IIterator_Package_get_HasCurrent( iter, &has );
        while (SUCCEEDED( hr ) && has)
        {
            IPackage *pkg = NULL;
            IPackageId *pid = NULL;
            if (SUCCEEDED( IIterator_Package_get_Current( iter, &pkg ) ) && pkg)
            {
                if (SUCCEEDED( IPackage_get_Id( pkg, &pid ) ) && pid)
                {
                    HSTRING fn = NULL;
                    if (SUCCEEDED( IPackageId_get_FullName( pid, &fn ) ) && fn)
                    {
                        const WCHAR *s = WindowsGetStringRawBuffer( fn, NULL );
                        if (s && !wcsicmp( s, full_v1 )) found_v1 = TRUE;
                        if (s && !wcsicmp( s, full_v2 )) found_v2 = TRUE;
                        WindowsDeleteString( fn );
                    }
                    IPackageId_Release( pid );
                }
                IPackage_Release( pkg );
            }
            has = FALSE;
            hr = IIterator_Package_MoveNext( iter, &has );
        }
        IIterator_Package_Release( iter );
        IIterable_Package_Release( iterable );
    }
    ok( !found_v1 && found_v2, "expected only v2 after update (found_v1=%d found_v2=%d)\n", found_v1, found_v2 );

    WindowsCreateString( full_v2, ARRAY_SIZE(full_v2) - 1, &hstr );
    hr = IPackageManager_RemovePackageAsync( pm, hstr, &op );
    WindowsDeleteString( hstr );
    ok( hr == S_OK && op != NULL, "RemovePackageAsync hr %#lx\n", hr );
    if (op) IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_Release( op );

    ok( uninstall_sink.count >= 1, "expected PackageUninstalling notification, got %ld\n", uninstall_sink.count );
    ok( status_sink.count >= 2, "expected PackageStatusChanged notification on remove, got %ld\n", status_sink.count );

    catalog->lpVtbl->remove_PackageUninstalling( catalog, tok_uninst );
    catalog->lpVtbl->remove_PackageStatusChanged( catalog, tok_status );
    catalog->lpVtbl->remove_PackageUpdating( catalog, tok_update );
    catalog->lpVtbl->Release( catalog );
    statics->lpVtbl->Release( statics );
    IPackageManager_Release( pm );
    FreeLibrary( mod );
}

static void test_protocol_registration( void )
{
    static const char manifest_xml[] =
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<Package xmlns=\"http://schemas.microsoft.com/appx/manifest/foundation/windows10\" "
        "xmlns:uap=\"http://schemas.microsoft.com/appx/manifest/uap/windows10\">\n"
        "  <Identity Name=\"WineTest.ProtocolApp\" Publisher=\"CN=WineTest\" Version=\"1.0.0.0\" ProcessorArchitecture=\"x64\" />\n"
        "  <Applications>\n"
        "    <Application Id=\"App\" Executable=\"ProtoApp.exe\" EntryPoint=\"ProtoApp.App\">\n"
        "      <Extensions>\n"
        "        <uap:Extension Category=\"windows.protocol\">\n"
        "          <uap:Protocol Name=\"winetestproto\">\n"
        "            <uap:DisplayName>WineTest Protocol</uap:DisplayName>\n"
        "          </uap:Protocol>\n"
        "        </uap:Extension>\n"
        "      </Extensions>\n"
        "    </Application>\n"
        "  </Applications>\n"
        "</Package>\n";
    WCHAR tmp_dir[MAX_PATH], pkg_dir[MAX_PATH], manifest_path[MAX_PATH], cmd[MAX_PATH * 2];
    HANDLE hfile;
    DWORD written = 0, sz = sizeof(cmd), type = 0;
    HRESULT (WINAPI *pRegisterByPath)( const WCHAR * );
    HRESULT (WINAPI *pPopulate)( void );
    HMODULE mod;
    HKEY hkey;
    LONG ret;
    HRESULT hr;

    mod = LoadLibraryW( L"appxdeploymentclient.dll" );
    ok( mod != NULL, "LoadLibrary failed\n" );
    pRegisterByPath = (void *)GetProcAddress( mod, "AppxRegisterPackageManifest" );
    pPopulate = (void *)GetProcAddress( mod, "PopulateProtocolAndFTA" );
    ok( pRegisterByPath != NULL && pPopulate != NULL, "missing exports\n" );

    GetTempPathW( ARRAY_SIZE(tmp_dir), tmp_dir );
    swprintf( pkg_dir, ARRAY_SIZE(pkg_dir), L"%lsWineTest.ProtocolApp_1.0.0.0_x64__test", tmp_dir );
    CreateDirectoryW( pkg_dir, NULL );
    swprintf( manifest_path, ARRAY_SIZE(manifest_path), L"%ls\\AppxManifest.xml", pkg_dir );

    hfile = CreateFileW( manifest_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
    ok( hfile != INVALID_HANDLE_VALUE, "CreateFileW failed %lu\n", GetLastError() );
    WriteFile( hfile, manifest_xml, sizeof(manifest_xml) - 1, &written, NULL );
    CloseHandle( hfile );

    hr = pRegisterByPath( manifest_path );
    ok( hr == S_OK, "AppxRegisterPackageByManifestPath hr %#lx\n", hr );

    ret = RegOpenKeyExW( HKEY_CURRENT_USER, L"Software\\Classes\\winetestproto\\shell\\open\\command", 0, KEY_READ, &hkey );
    ok( ret == ERROR_SUCCESS, "RegOpenKeyExW command failed %ld\n", ret );
    if (ret == ERROR_SUCCESS)
    {
        cmd[0] = 0;
        ret = RegQueryValueExW( hkey, NULL, NULL, &type, (BYTE *)cmd, &sz );
        ok( ret == ERROR_SUCCESS && type == REG_SZ, "RegQueryValueExW failed %ld\n", ret );
        ok( wcsstr( cmd, L"ProtoApp.exe\" \"%1\"" ) != NULL, "unexpected command %s\n", wine_dbgstr_w(cmd) );
        RegCloseKey( hkey );
    }

    RegDeleteTreeW( HKEY_CURRENT_USER, L"Software\\Classes\\winetestproto" );
    hr = pPopulate();
    ok( hr == S_OK, "PopulateProtocolAndFTA hr %#lx\n", hr );
    ret = RegOpenKeyExW( HKEY_CURRENT_USER, L"Software\\Classes\\winetestproto\\shell\\open\\command", 0, KEY_READ, &hkey );
    ok( ret == ERROR_SUCCESS, "PopulateProtocolAndFTA did not restore key (%ld)\n", ret );
    if (ret == ERROR_SUCCESS) RegCloseKey( hkey );

    RegDeleteTreeW( HKEY_CURRENT_USER, L"Software\\Classes\\winetestproto" );
    RegDeleteTreeW( HKEY_LOCAL_MACHINE, L"Software\\Classes\\winetestproto" );
    RegDeleteTreeW( HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Exes\\ProtoApp.exe" );
    RegDeleteTreeW( HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Exes\\ProtoApp.exe" );
    DeleteFileW( manifest_path );
    RemoveDirectoryW( pkg_dir );
    FreeLibrary( mod );
}

/* Manifest registration derives identity from the folder/manifest, writes
 * both Exes key shapes, and reconciles stale versions of the same family. */
static void test_manifest_identity_reconcile( void )
{
    static const char manifest_v1[] =
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<Package xmlns=\"http://schemas.microsoft.com/appx/manifest/foundation/windows10\">\n"
        "  <Identity Name=\"WineTest.Reconcile\" Publisher=\"CN=WineTest\" Version=\"1.0.0.0\" ProcessorArchitecture=\"x64\" />\n"
        "  <Applications><Application Id=\"App\" Executable=\"sub\\Reconcile.exe\"/></Applications>\n"
        "</Package>\n";
    static const char manifest_v2[] =
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<Package xmlns=\"http://schemas.microsoft.com/appx/manifest/foundation/windows10\">\n"
        "  <Identity Name=\"WineTest.Reconcile\" Publisher=\"CN=WineTest\" Version=\"2.0.0.0\" ProcessorArchitecture=\"x64\" />\n"
        "  <Applications><Application Id=\"App\" Executable=\"sub\\Reconcile.exe\"/></Applications>\n"
        "</Package>\n";
    static const WCHAR full_v1[] = L"WineTest.Reconcile_1.0.0.0_x64__pub";
    static const WCHAR full_v2[] = L"WineTest.Reconcile_2.0.0.0_x64__pub";
    static const WCHAR family[] = L"WineTest.Reconcile_pub";
    static const WCHAR exes_key[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Exes\\Reconcile.exe";
    static const WCHAR exes_rel_key[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Exes\\sub\\Reconcile.exe";
    WCHAR tmp_dir[MAX_PATH], dir_v1[MAX_PATH], dir_v2[MAX_PATH];
    WCHAR man_v1[MAX_PATH], man_v2[MAX_PATH], pkg_v1[MAX_PATH], pkg_v2[MAX_PATH];
    WCHAR full[512], fam[512], buf[512];
    DWORD size, type;
    HRESULT (WINAPI *pRegister)( const WCHAR * );
    HRESULT (WINAPI *pIdentity)( const WCHAR *, WCHAR *, DWORD, WCHAR *, DWORD );
    HMODULE mod;
    HKEY hkey;
    ULONG ret;
    HRESULT hr;

    mod = LoadLibraryW( L"appxdeploymentclient.dll" );
    ok( mod != NULL, "LoadLibrary failed\n" );
    if (!mod) return;
    pRegister = (void *)GetProcAddress( mod, "AppxRegisterPackageManifest" );
    pIdentity = (void *)GetProcAddress( mod, "AppxGetPackageIdentityFromManifest" );
    ok( pRegister != NULL && pIdentity != NULL, "missing manifest exports\n" );
    if (!pRegister || !pIdentity) { FreeLibrary( mod ); return; }

    GetTempPathW( ARRAY_SIZE(tmp_dir), tmp_dir );
    swprintf( dir_v1, ARRAY_SIZE(dir_v1), L"%ls%ls", tmp_dir, full_v1 );
    swprintf( dir_v2, ARRAY_SIZE(dir_v2), L"%ls%ls", tmp_dir, full_v2 );
    swprintf( man_v1, ARRAY_SIZE(man_v1), L"%ls\\AppxManifest.xml", dir_v1 );
    swprintf( man_v2, ARRAY_SIZE(man_v2), L"%ls\\AppxManifest.xml", dir_v2 );

    RegDeleteTreeW( HKEY_CURRENT_USER, exes_key );
    RegDeleteTreeW( HKEY_LOCAL_MACHINE, exes_key );
    RegDeleteTreeW( HKEY_CURRENT_USER, exes_rel_key );
    RegDeleteTreeW( HKEY_LOCAL_MACHINE, exes_rel_key );
    swprintf( pkg_v1, ARRAY_SIZE(pkg_v1),
              L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\%ls", full_v1 );
    swprintf( pkg_v2, ARRAY_SIZE(pkg_v2),
              L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\%ls", full_v2 );
    RegDeleteTreeW( HKEY_CURRENT_USER, pkg_v1 );
    RegDeleteTreeW( HKEY_LOCAL_MACHINE, pkg_v1 );
    RegDeleteTreeW( HKEY_CURRENT_USER, pkg_v2 );
    RegDeleteTreeW( HKEY_LOCAL_MACHINE, pkg_v2 );

    CreateDirectoryW( dir_v1, NULL );
    CreateDirectoryW( dir_v2, NULL );
    write_manifest_file( man_v1, manifest_v1 );
    write_manifest_file( man_v2, manifest_v2 );

    full[0] = fam[0] = 0;
    hr = pIdentity( man_v1, full, ARRAY_SIZE(full), fam, ARRAY_SIZE(fam) );
    ok( hr == S_OK, "identity query hr %#lx\n", hr );
    ok( !wcscmp( full, full_v1 ), "derived full name %s\n", debugstr_w( full ) );
    ok( !wcscmp( fam, family ), "derived family %s\n", debugstr_w( fam ) );

    hr = pRegister( man_v1 );
    ok( hr == S_OK, "register v1 hr %#lx\n", hr );
    ret = RegOpenKeyExW( HKEY_CURRENT_USER, exes_key, 0, KEY_READ, &hkey );
    ok( !ret, "v1 Exes key hr %lu\n", ret );
    if (!ret)
    {
        size = sizeof(buf); type = 0; buf[0] = 0;
        ok( !RegQueryValueExW( hkey, L"PackageFullName", NULL, &type, (BYTE *)buf, &size ) &&
            type == REG_SZ && !wcscmp( buf, full_v1 ), "v1 Exes full %s\n", debugstr_w( buf ) );
        RegCloseKey( hkey );
    }
    ret = RegOpenKeyExW( HKEY_CURRENT_USER, exes_rel_key, 0, KEY_READ, &hkey );
    ok( !ret, "v1 relative Exes key hr %lu\n", ret );
    if (!ret) RegCloseKey( hkey );

    hr = pRegister( man_v2 );
    ok( hr == S_OK, "register v2 hr %#lx\n", hr );

    ret = RegOpenKeyExW( HKEY_CURRENT_USER, pkg_v1, 0, KEY_READ, &hkey );
    ok( ret != ERROR_SUCCESS, "stale v1 Packages key survived (hr %lu)\n", ret );
    if (!ret) RegCloseKey( hkey );
    ret = RegOpenKeyExW( HKEY_LOCAL_MACHINE, pkg_v1, 0, KEY_READ, &hkey );
    ok( ret != ERROR_SUCCESS, "stale v1 HKLM Packages key survived (hr %lu)\n", ret );
    if (!ret) RegCloseKey( hkey );

    ret = RegOpenKeyExW( HKEY_CURRENT_USER, exes_key, 0, KEY_READ, &hkey );
    ok( !ret, "v2 Exes key hr %lu\n", ret );
    if (!ret)
    {
        size = sizeof(buf); type = 0; buf[0] = 0;
        ok( !RegQueryValueExW( hkey, L"PackageFullName", NULL, &type, (BYTE *)buf, &size ) &&
            type == REG_SZ && !wcscmp( buf, full_v2 ), "v2 Exes full %s\n", debugstr_w( buf ) );
        RegCloseKey( hkey );
    }
    ret = RegOpenKeyExW( HKEY_CURRENT_USER, exes_rel_key, 0, KEY_READ, &hkey );
    ok( !ret, "v2 relative Exes key hr %lu\n", ret );
    if (!ret)
    {
        size = sizeof(buf); type = 0; buf[0] = 0;
        ok( !RegQueryValueExW( hkey, L"ApplicationUserModelId", NULL, &type, (BYTE *)buf, &size ) &&
            type == REG_SZ && !wcscmp( buf, L"WineTest.Reconcile_pub!App" ),
            "relative Exes AUMID %s\n", debugstr_w( buf ) );
        RegCloseKey( hkey );
    }

    RegDeleteTreeW( HKEY_CURRENT_USER, pkg_v1 );
    RegDeleteTreeW( HKEY_LOCAL_MACHINE, pkg_v1 );
    RegDeleteTreeW( HKEY_CURRENT_USER, pkg_v2 );
    RegDeleteTreeW( HKEY_LOCAL_MACHINE, pkg_v2 );
    RegDeleteTreeW( HKEY_CURRENT_USER, exes_key );
    RegDeleteTreeW( HKEY_LOCAL_MACHINE, exes_key );
    RegDeleteTreeW( HKEY_CURRENT_USER, exes_rel_key );
    RegDeleteTreeW( HKEY_LOCAL_MACHINE, exes_rel_key );
    DeleteFileW( man_v1 );
    DeleteFileW( man_v2 );
    RemoveDirectoryW( dir_v1 );
    RemoveDirectoryW( dir_v2 );
    FreeLibrary( mod );
}

START_TEST( deployment )
{
    test_register_package();
    test_package_dependencies();
    test_package_dependencies_subkey();
    test_package_dependencies_manifest();
    test_register_manifest_dependencies();
    test_register_framework_package();
    test_add_package_with_dependencies();
    test_class_factory();
    test_package_catalog();
    test_store_lifecycle();
    test_protocol_registration();
    test_manifest_identity_reconcile();
}
