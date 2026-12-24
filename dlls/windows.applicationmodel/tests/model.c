/*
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

#define COBJMACROS
#include "initguid.h"
#include <stdarg.h>

#include "windef.h"
#include "winbase.h"
#include "winstring.h"

#include "roapi.h"
#include "objbase.h"

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#include "windows.foundation.h"
#define WIDL_using_Windows_ApplicationModel
#define WIDL_using_Windows_ApplicationModel_Core
#define WIDL_using_Windows_Management_Deployment
#define WIDL_using_Windows_Storage
#include "windows.applicationmodel.h"
#include "windows.management.deployment.h"

#include "wine/test.h"
#include <shobjidl.h>
#include "wine/winrt_tracker_face.h"
#include "winrt_test.h"

#define DEFINE_ASYNC_COMPLETED_HANDLER( name, iface_type, async_type )                              \
    struct name                                                                                     \
    {                                                                                               \
        iface_type iface_type##_iface;                                                              \
        LONG refcount;                                                                              \
        BOOL invoked;                                                                               \
        HANDLE event;                                                                               \
    };                                                                                              \
                                                                                                    \
    static HRESULT WINAPI name##_QueryInterface( iface_type *iface, REFIID iid, void **out )        \
    {                                                                                               \
        if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAgileObject ) ||           \
            IsEqualGUID( iid, &IID_##iface_type ))                                                  \
        {                                                                                           \
            IUnknown_AddRef( iface );                                                               \
            *out = iface;                                                                           \
            return S_OK;                                                                            \
        }                                                                                           \
                                                                                                    \
        trace( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );            \
        *out = NULL;                                                                                \
        return E_NOINTERFACE;                                                                       \
    }                                                                                               \
                                                                                                    \
    static ULONG WINAPI name##_AddRef( iface_type *iface )                                          \
    {                                                                                               \
        struct name *impl = CONTAINING_RECORD( iface, struct name, iface_type##_iface );            \
        return InterlockedIncrement( &impl->refcount );                                             \
    }                                                                                               \
                                                                                                    \
    static ULONG WINAPI name##_Release( iface_type *iface )                                         \
    {                                                                                               \
        struct name *impl = CONTAINING_RECORD( iface, struct name, iface_type##_iface );            \
        ULONG ref = InterlockedDecrement( &impl->refcount );                                        \
        if (!ref) free( impl );                                                                     \
        return ref;                                                                                 \
    }                                                                                               \
                                                                                                    \
    static HRESULT WINAPI name##_Invoke( iface_type *iface, async_type *async, AsyncStatus status ) \
    {                                                                                               \
        struct name *impl = CONTAINING_RECORD( iface, struct name, iface_type##_iface );            \
        ok( !impl->invoked, "invoked twice\n" );                                                    \
        impl->invoked = TRUE;                                                                       \
        if (impl->event) SetEvent( impl->event );                                                   \
        return S_OK;                                                                                \
    }                                                                                               \
                                                                                                    \
    static iface_type##Vtbl name##_vtbl =                                                           \
    {                                                                                               \
        name##_QueryInterface,                                                                      \
        name##_AddRef,                                                                              \
        name##_Release,                                                                             \
        name##_Invoke,                                                                              \
    };                                                                                              \
                                                                                                    \
    static iface_type *name##_create( HANDLE event )                                                \
    {                                                                                               \
        struct name *impl;                                                                          \
                                                                                                    \
        if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;                                      \
        impl->iface_type##_iface.lpVtbl = &name##_vtbl;                                             \
        impl->event = event;                                                                        \
        impl->refcount = 1;                                                                         \
                                                                                                    \
        return &impl->iface_type##_iface;                                                           \
    }                                                                                               \
                                                                                                    \
    static DWORD await_##async_type( async_type *async, DWORD timeout )                             \
    {                                                                                               \
        iface_type *handler;                                                                        \
        HANDLE event;                                                                               \
        HRESULT hr;                                                                                 \
        DWORD ret;                                                                                  \
                                                                                                    \
        event = CreateEventW( NULL, FALSE, FALSE, NULL );                                           \
        ok( !!event, "CreateEventW failed, error %lu\n", GetLastError() );                          \
        handler = name##_create( event );                                                           \
        ok( !!handler, "Failed to create completion handler\n" );                                   \
        hr = async_type##_put_Completed( async, handler );                                          \
        ok( hr == S_OK, "put_Completed returned %#lx\n", hr );                                      \
        ret = WaitForSingleObject( event, timeout );                                                \
        ok( !ret, "WaitForSingleObject returned %#lx\n", ret );                                     \
        CloseHandle( event );                                                                       \
        iface_type##_Release( handler );                                                            \
                                                                                                    \
        return ret;                                                                                 \
    }

#define check_interface( a, b, c, d ) check_interface_( __LINE__, a, b, c, d )
static HRESULT check_interface_( unsigned int line, void *iface, REFIID iid, BOOL supported, BOOL is_broken )
{
    HRESULT hr, expected_hr, broken_hr;
    IUnknown *unknown = iface, *out;

    if (supported)
    {
        expected_hr = S_OK;
        broken_hr = E_NOINTERFACE;
    }
    else
    {
        expected_hr = E_NOINTERFACE;
        broken_hr = S_OK;
    }

    hr = IUnknown_QueryInterface( unknown, iid, (void **)&out );
    ok_(__FILE__, line)( hr == expected_hr || broken( is_broken && hr == broken_hr ),
                         "Got unexpected hr %#lx, expected %#lx.\n", hr, expected_hr );
    if (SUCCEEDED( hr ))
        IUnknown_Release( out );
    return hr;
}

/* Flat table-driven object coverage helpers: GetIids table, canonical identity
 * (every face's QI(IUnknown/IAgileObject) returns the primary face), and the
 * IReferenceTracker arm / explicit decline. */
static void check_flat_iids_( int line, void *iface, UINT count, const GUID *const *expected )
{
    IID *iids = NULL;
    ULONG n = 0xdeadbeef;
    UINT i;
    HRESULT hr;

    hr = IInspectable_GetIids( (IInspectable *)iface, &n, &iids );
    ok_(__FILE__, line)( hr == S_OK, "GetIids got hr %#lx.\n", hr );
    if (FAILED(hr)) return;
    ok_(__FILE__, line)( n == count, "got %lu GetIids entries, expected %u.\n", n, count );
    for (i = 0; i < count && i < n; i++)
        ok_(__FILE__, line)( IsEqualGUID( &iids[i], expected[i] ),
                             "GetIids[%u] is %s, expected %s.\n", i, debugstr_guid(&iids[i]),
                             debugstr_guid(expected[i]) );
    if (iids) CoTaskMemFree( iids );
}

static void check_identity_( int line, void *iface, REFIID iid, void *expected )
{
    IUnknown *out = NULL;
    HRESULT hr;

    hr = IUnknown_QueryInterface( (IUnknown *)iface, iid, (void **)&out );
    ok_(__FILE__, line)( hr == S_OK && out == expected, "QI %s got hr %#lx ptr %p expected %p.\n",
                         debugstr_guid(iid), hr, out, expected );
    if (SUCCEEDED(hr) && out) IUnknown_Release( out );
}

static void check_tracker_arm_( int line, void *iface, BOOL supported )
{
    IUnknown *tracker = NULL;
    HRESULT hr;

    hr = IUnknown_QueryInterface( (IUnknown *)iface, &IID_IReferenceTracker_wine, (void **)&tracker );
    if (supported)
    {
        ok_(__FILE__, line)( hr == S_OK && tracker, "tracker QI got hr %#lx tracker %p.\n", hr, tracker );
        if (SUCCEEDED(hr) && tracker) IUnknown_Release( tracker );
    }
    else
        ok_(__FILE__, line)( hr == E_NOINTERFACE && !tracker, "tracker QI got hr %#lx tracker %p, expected decline.\n", hr, tracker );
}

static void load_resource( const WCHAR *name, const WCHAR *type, const WCHAR *filename )
{
    DWORD written;
    HANDLE file;
    HRSRC res;
    void *ptr;

    file = CreateFileW( filename, GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, 0 );
    ok( file != INVALID_HANDLE_VALUE, "failed to create %s, error %lu\n", debugstr_w(filename), GetLastError() );

    res = FindResourceW( NULL, name, type );
    ok( res != 0, "couldn't find resource\n" );
    ptr = LockResource( LoadResource( GetModuleHandleW( NULL ), res ) );
    WriteFile( file, ptr, SizeofResource( GetModuleHandleW( NULL ), res ), &written, NULL );
    ok( written == SizeofResource( GetModuleHandleW( NULL ), res ), "couldn't write resource\n" );
    CloseHandle( file );
}

#define check_async_info( a, b, c ) check_async_info_( __LINE__, a, b, c )
static void check_async_info_( int line, void *async, AsyncStatus expect_status, HRESULT expect_hr )
{
    AsyncStatus async_status;
    IAsyncInfo *async_info;
    HRESULT hr, async_hr;
    UINT32 async_id;

    hr = IInspectable_QueryInterface( async, &IID_IAsyncInfo, (void **)&async_info );
    ok_(__FILE__, line)( hr == S_OK, "QueryInterface returned %#lx\n", hr );

    async_id = 0xdeadbeef;
    hr = IAsyncInfo_get_Id( async_info, &async_id );
    if (expect_status < 4) ok_(__FILE__, line)( hr == S_OK, "get_Id returned %#lx\n", hr );
    else ok_(__FILE__, line)( hr == E_ILLEGAL_METHOD_CALL, "get_Id returned %#lx\n", hr );
    ok_(__FILE__, line)( !!async_id, "got id %u\n", async_id );

    async_status = 0xdeadbeef;
    hr = IAsyncInfo_get_Status( async_info, &async_status );
    if (expect_status < 4) ok_(__FILE__, line)( hr == S_OK, "get_Status returned %#lx\n", hr );
    else ok_(__FILE__, line)( hr == E_ILLEGAL_METHOD_CALL, "get_Status returned %#lx\n", hr );
    ok_(__FILE__, line)( async_status == expect_status, "got status %u\n", async_status );

    async_hr = 0xdeadbeef;
    hr = IAsyncInfo_get_ErrorCode( async_info, &async_hr );
    if (expect_status < 4) ok_(__FILE__, line)( hr == S_OK, "get_ErrorCode returned %#lx\n", hr );
    else ok_(__FILE__, line)( hr == E_ILLEGAL_METHOD_CALL, "get_ErrorCode returned %#lx\n", hr );
    if (expect_status < 4) todo_wine_if(FAILED(expect_hr)) ok_(__FILE__, line)( async_hr == expect_hr, "got error %#lx\n", async_hr );
    else ok_(__FILE__, line)( async_hr == E_ILLEGAL_METHOD_CALL, "got error %#lx\n", async_hr );

    IAsyncInfo_Release( async_info );
}

DEFINE_ASYNC_COMPLETED_HANDLER( async_deployment_result_handler, IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress,
                                IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress )
DEFINE_ASYNC_COMPLETED_HANDLER( async_applist_handler, IAsyncOperationCompletedHandler_IVectorView_AppListEntry,
                                IAsyncOperation_IVectorView_AppListEntry )
DEFINE_ASYNC_COMPLETED_HANDLER( async_boolean_handler, IAsyncOperationCompletedHandler_boolean, IAsyncOperation_boolean )

static HRESULT uri_create( const WCHAR *uri, IUriRuntimeClass **out )
{
    static const WCHAR *statics_name = RuntimeClass_Windows_Foundation_Uri;
    IUriRuntimeClassFactory *uri_factory;
    IActivationFactory *activation;
    HSTRING str;
    HRESULT hr;

    hr = WindowsCreateString( statics_name, wcslen( statics_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&activation );
    WindowsDeleteString( str );

    hr = IActivationFactory_QueryInterface( activation, &IID_IUriRuntimeClassFactory, (void **)&uri_factory );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IActivationFactory_Release( activation );

    hr = WindowsCreateString( uri, wcslen( uri ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IUriRuntimeClassFactory_CreateUri( uri_factory, str, out );
    WindowsDeleteString( str );

    IUriRuntimeClassFactory_Release( uri_factory );
    return hr;
}

static HRESULT test_register_package( IPackageManager *manager, IPackage **out )
{
    static const WCHAR app_model_unlock[] = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\AppModelUnlock";
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *operation;
    DWORD size, old_value = 0, new_value = 1;
    WCHAR temp[MAX_PATH], path[MAX_PATH + 7];
    IStorageFolder *storage_folder;
    HSTRING str, name, publisher;
    IIterable_Package *packages;
    IStorageItem *storage_item;
    IDeploymentResult *result;
    IIterator_Package *iter;
    IUriRuntimeClass *uri;
    HRESULT hr, async_hr;
    IPackage *package;
    const WCHAR *buf;
    UINT res, len;
    HKEY hkey;

    GetTempPathW( ARRAY_SIZE(temp), temp );
    GetTempFileNameW( temp, L"winetest-winrt", 0, temp );
    DeleteFileW( temp );
    CreateDirectoryW( temp, NULL );

    swprintf( path, MAX_PATH, L"%s\\%s", temp, L"application.exe" );
    load_resource( L"application.exe", L"TESTDLL", path );
    swprintf( path, MAX_PATH, L"%s\\%s", temp, L"appxmanifest.xml" );
    load_resource( L"appxmanifest.xml", (const WCHAR *)RT_RCDATA, path );

    swprintf( path, MAX_PATH, L"file://%s\\%s", temp, L"appxmanifest.xml" );
    hr = uri_create( path, &uri );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    res = RegGetValueW( HKEY_LOCAL_MACHINE, app_model_unlock, L"AllowDevelopmentWithoutDevLicense", RRF_RT_DWORD, NULL,
                        (BYTE *)&old_value, &size );
    if (res) old_value = 0xdeadbeef;

    res = RegCreateKeyExW( HKEY_LOCAL_MACHINE, app_model_unlock, 0, NULL, 0, KEY_ALL_ACCESS, NULL, &hkey, NULL );
    ok( !res, "RegCreateKeyExW failed, res %#x\n", res );
    res = RegSetValueExW( hkey, L"AllowDevelopmentWithoutDevLicense", 0, REG_DWORD, (const BYTE *)&new_value, sizeof(new_value) );
    ok( !res, "RegCreateKeyExW failed, res %#x\n", res );

    /* DeploymentOptions_DevelopmentMode is invalid for AddPackageAsync */
    hr = IPackageManager_AddPackageAsync( manager, uri, NULL, DeploymentOptions_DevelopmentMode, &operation );
    ok( hr == E_INVALIDARG, "got hr %#lx.\n", hr );

    hr = IPackageManager_RegisterPackageAsync( manager, uri, NULL, DeploymentOptions_DevelopmentMode, &operation );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( operation != NULL, "got operation %p\n", operation );
    IUriRuntimeClass_Release( uri );

    res = await_IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress( operation, 5000 );
    ok( res == 0, "await_IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress returned %#x\n", res );

    hr = IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_GetResults( operation, &result );
    ok( hr == S_OK, "GetResults returned %#lx\n", hr );
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_Release( operation );

    if (old_value != 0xdeadbeef)
    {
        res = RegSetValueExW( hkey, L"AllowDevelopmentWithoutDevLicense", 0, REG_DWORD, (const BYTE *)&old_value, sizeof(old_value) );
        ok( !res, "RegCreateKeyExW failed, res %#x\n", res );
    }

    RegCloseKey( hkey );

    hr = IDeploymentResult_get_ExtendedErrorCode( result, &async_hr );
    ok( hr == S_OK, "get_ExtendedErrorCode returned %#lx\n", hr );
    ok( async_hr == S_OK || broken( async_hr == 0x80073cff ) /* 32-bit missing license */ ||
        broken( async_hr == 0x80080204 ) /* W8 */ || broken( async_hr == 0x8004264b ) /* w1064v1507 */,
        "got error %#lx\n", async_hr );

    if (FAILED(async_hr))
    {
        win_skip("Failed to register package, skipping tests\n");
        hr = IDeploymentResult_get_ErrorText( result, &str );
        ok( hr == S_OK, "get_ExtendedErrorCode returned %#lx\n", hr );
        trace( "got error %s\n", debugstr_hstring(str) );
        IDeploymentResult_Release( result );
        return async_hr;
    }

    IDeploymentResult_Release( result );

    hr = WindowsCreateString( L"WineTest", wcslen( L"WineTest" ), &name );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = WindowsCreateString( L"CN=Wine, O=The Wine Project, C=US", wcslen( L"CN=Wine, O=The Wine Project, C=US" ), &publisher );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IPackageManager_FindPackagesByNamePublisher( manager, name, publisher, &packages );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    WindowsDeleteString( name );
    WindowsDeleteString( publisher );

    hr = IIterable_Package_First( packages, &iter );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IIterable_Package_Release( packages );

    hr = IIterator_Package_get_Current( iter, &package );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IIterator_Package_Release( iter );

    hr = IPackage_get_InstalledLocation( package, &storage_folder );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IStorageFolder_QueryInterface( storage_folder, &IID_IStorageItem, (void **)&storage_item );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IStorageFolder_Release( storage_folder );

    hr = IStorageItem_get_Path( storage_item, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IStorageItem_Release( storage_item );

    buf = WindowsGetStringRawBuffer( str, &len );
    ok( !wcscmp( temp, buf ), "got path %s.\n", debugstr_hstring( str ) );
    WindowsDeleteString( str );

    *out = package;
    return S_OK;
}

static void test_remove_package( IPackageManager *manager, IPackage *package )
{
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *operation;
    IDeploymentResult *result;
    HRESULT hr, async_hr;
    IPackageId *id;
    HSTRING name;
    UINT res;

    hr = IPackage_get_Id( package, &id );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IPackageId_get_FullName( id, &name );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IPackageId_Release( id );

    hr = IPackageManager_RemovePackageAsync( manager, name, &operation );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( operation != NULL, "got operation %p\n", operation );

    res = await_IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress( operation, 5000 );
    ok( res == 0, "await_IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress returned %#x\n", res );
    check_async_info( operation, Completed, S_OK );

    hr = IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_GetResults( operation, &result );
    ok( hr == S_OK, "GetResults returned %#lx\n", hr );
    hr = IDeploymentResult_get_ExtendedErrorCode( result, &async_hr );
    ok( hr == S_OK, "get_ExtendedErrorCode returned %#lx\n", hr );
    ok( async_hr == S_OK, "got error %#lx\n", async_hr );
    IDeploymentResult_Release( result );

    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_Release( operation );
}

static void test_execute_package( IPackage *package )
{
    IAsyncOperation_IVectorView_AppListEntry *async_list;
    IAsyncOperation_boolean *async_launch;
    IVectorView_AppListEntry *list;
    IAppListEntry *app_entry;
    IPackage3 *package3;
    boolean launched;
    HRESULT hr;
    UINT res;

    if (!winrt_test_init()) return;

    hr = IPackage_QueryInterface( package, &IID_IPackage3, (void **)&package3 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IPackage3_GetAppListEntriesAsync( package3, &async_list );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    res = await_IAsyncOperation_IVectorView_AppListEntry( async_list, 5000 );
    ok( res == 0, "await_IAsyncOperation_IVectorView_AppListEntry returned %#x.\n", res );
    check_async_info( async_list, Completed, S_OK );
    hr = IAsyncOperation_IVectorView_AppListEntry_GetResults( async_list, &list );
    ok( hr == S_OK, "GetResults returned %#lx\n", hr );
    IAsyncOperation_IVectorView_AppListEntry_Release( async_list );

    hr = IVectorView_AppListEntry_GetAt( list, 0, &app_entry );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IVectorView_AppListEntry_Release( list );

    IPackage3_Release( package3 );


    hr = IAppListEntry_LaunchAsync( app_entry, &async_launch );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    res = await_IAsyncOperation_boolean( async_launch, 5000 );
    ok( res == 0, "await_IAsyncOperation_boolean returned %#x.\n", res );
    check_async_info( async_launch, Completed, S_OK );

    hr = IAsyncOperation_boolean_GetResults( async_launch, &launched );
    ok( hr == S_OK, "GetResults returned %#lx\n", hr );
    ok( launched == TRUE, "got launched %u.\n", launched );

    IAppListEntry_Release( app_entry );

    winrt_test_exit();
}

static void test_PackageManager(void)
{
    static const WCHAR *statics_name = RuntimeClass_Windows_Management_Deployment_PackageManager;
    IStorageFolder *storage_folder;
    IStorageItem *storage_item;
    IActivationFactory *factory;
    IIterable_Package *packages;
    IInspectable *inspectable;
    IPackageManager2 *manager2;
    IPackageManager *manager;
    IIterator_Package *iter;
    IPackage *package;
    HSTRING str, str2;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( statics_name, wcslen( statics_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    if (hr == REGDB_E_CLASSNOTREG)
    {
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( statics_name ) );
        return;
    }

    check_interface( factory, &IID_IUnknown, TRUE, FALSE );
    check_interface( factory, &IID_IInspectable, TRUE, FALSE );

    hr = IActivationFactory_ActivateInstance( factory, &inspectable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    check_interface( inspectable, &IID_IUnknown, TRUE, FALSE );
    check_interface( inspectable, &IID_IInspectable, TRUE, FALSE );
    check_interface( inspectable, &IID_IAgileObject, TRUE, FALSE );

    hr = IInspectable_QueryInterface( inspectable, &IID_IPackageManager, (void **)&manager );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IPackageManager_FindPackagesByNamePublisher( manager, NULL, NULL, &packages );
    ok( hr == E_INVALIDARG, "got hr %#lx.\n", hr );
    hr = WindowsCreateString( L"Wine", wcslen( L"Wine" ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IPackageManager_FindPackagesByNamePublisher( manager, str, NULL, &packages );
    ok( hr == E_INVALIDARG, "got hr %#lx.\n", hr );
    hr = WindowsCreateString( L"The Wine Project", wcslen( L"The Wine Project" ), &str2 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IPackageManager_FindPackagesByNamePublisher( manager, NULL, str2, &packages );
    ok( hr == E_INVALIDARG, "got hr %#lx.\n", hr );
    hr = IPackageManager_FindPackagesByNamePublisher( manager, str, str2, &packages );
    ok( hr == S_OK || broken(hr == E_ACCESSDENIED) /* Requires admin privileges */, "got hr %#lx.\n", hr );
    if (hr == S_OK) IIterable_Package_Release( packages );
    WindowsDeleteString( str );
    WindowsDeleteString( str2 );

    hr = IPackageManager_QueryInterface( manager, &IID_IPackageManager2, (void **)&manager2 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IPackageManager2_FindPackagesWithPackageTypes( manager2, 1, &packages );
    ok( hr == S_OK || broken(hr == E_ACCESSDENIED) /* Requires admin privileges */, "got hr %#lx.\n", hr );
    if (hr == S_OK) IIterable_Package_Release( packages );

    ref = IPackageManager2_Release( manager2 );
    ok( ref == 2, "got ref %ld.\n", ref );

    hr = IPackageManager_FindPackages( manager, &packages );
    ok( hr == S_OK || broken(hr == E_ACCESSDENIED) /* w8adm */, "got hr %#lx.\n", hr );
    if (hr != S_OK)
    {
        todo_wine
        win_skip("Unable to list packages, skipping package manager tests\n");
        goto skip_tests;
    }

    hr = IIterable_Package_First( packages, &iter );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IIterator_Package_get_Current( iter, &package );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IPackage_get_InstalledLocation( package, &storage_folder );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IStorageFolder_QueryInterface( storage_folder, &IID_IStorageItem, (void **)&storage_item );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IStorageItem_get_Path( storage_item, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    WindowsDeleteString( str );
    ref = IStorageItem_Release( storage_item );
    ok( ref == 1, "got ref %ld.\n", ref );
    ref = IStorageFolder_Release( storage_folder );
    ok( !ref, "got ref %ld.\n", ref );
    IPackage_Release( package );
    ref = IIterator_Package_Release( iter );
    ok( !ref, "got ref %ld.\n", ref );
    ref = IIterable_Package_Release( packages );
    ok( !ref, "got ref %ld.\n", ref );

    if (SUCCEEDED(test_register_package( manager, &package )))
    {
        test_execute_package( package );
        test_remove_package( manager, package );
        IPackage_Release( package );
    }

skip_tests:
    ref = IPackageManager_Release( manager );
    ok( ref == 1, "got ref %ld.\n", ref );
    ref = IInspectable_Release( inspectable );
    ok( !ref, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "got ref %ld.\n", ref );
}

static void test_PackageStatics(void)
{
    static const WCHAR *package_statics_name = L"Windows.ApplicationModel.Package";
    IPackageStatics *package_statics;
    IActivationFactory *factory;
    IPackage *package;
    HSTRING str;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( package_statics_name, wcslen( package_statics_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    if (hr == REGDB_E_CLASSNOTREG)
    {
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( package_statics_name ) );
        return;
    }

    check_interface( factory, &IID_IUnknown, TRUE, FALSE );
    check_interface( factory, &IID_IInspectable, TRUE, FALSE );

    hr = IActivationFactory_QueryInterface( factory, &IID_IPackageStatics, (void **)&package_statics );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IPackageStatics_get_Current( package_statics, NULL );
    ok( hr == E_INVALIDARG, "got hr %#lx.\n", hr );
    hr = IPackageStatics_get_Current( package_statics, &package );
    todo_wine ok( hr == 0x80073d54, "got hr %#lx.\n", hr );
    todo_wine ok( !package, "got package %p.\n", package );
    if (package) IPackage_Release( package );

    ref = IPackageStatics_Release( package_statics );
    ok( ref == 2, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "got ref %ld.\n", ref );
}

/* Refcount ledger for the paint sequence: activate the Package factory, QI every
 * face, read Current.Id.Version / FamilyName, then release everything and assert
 * each Release's returned count.  The factory must land back on its resting ref
 * (the agile wrapper's inner count), the instance and id freed at 0. */
static void test_Package_ref_ledger(void)
{
    static const WCHAR *package_statics_name = L"Windows.ApplicationModel.Package";
    IPackageStatics *package_statics;
    IActivationFactory *factory;
    IAgileObject *factory_agile, *pkg_agile;
    IInspectable *inspectable;
    IPackageId *package_id;
    IPackage2 *package2;
    IPackage *package, *factory_def;
    struct PackageVersion version;
    HSTRING str, family;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( package_statics_name, wcslen( package_statics_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    if (hr == REGDB_E_CLASSNOTREG)
    {
        win_skip( "%s runtimeclass not registered, skipping ledger.\n", wine_dbgstr_w( package_statics_name ) );
        return;
    }

    hr = IActivationFactory_QueryInterface( factory, &IID_IAgileObject, (void **)&factory_agile );
    ok( hr == S_OK, "QI IAgileObject got hr %#lx.\n", hr );
    hr = IActivationFactory_QueryInterface( factory, &IID_IInspectable, (void **)&inspectable );
    ok( hr == S_OK, "QI IInspectable got hr %#lx.\n", hr );
    hr = IActivationFactory_QueryInterface( factory, &IID_IPackageStatics, (void **)&package_statics );
    ok( hr == S_OK, "QI IPackageStatics got hr %#lx.\n", hr );
    hr = IActivationFactory_QueryInterface( factory, &IID_IPackage, (void **)&factory_def );
    ok( hr == S_OK, "QI IPackage got hr %#lx.\n", hr );

    hr = IPackageStatics_get_Current( package_statics, &package );
    ok( hr == S_OK, "get_Current got hr %#lx.\n", hr );
    if (hr != S_OK || !package) goto done;

    hr = IPackage_QueryInterface( package, &IID_IAgileObject, (void **)&pkg_agile );
    ok( hr == S_OK, "package QI IAgileObject got hr %#lx.\n", hr );
    hr = IPackage_QueryInterface( package, &IID_IPackage2, (void **)&package2 );
    ok( hr == S_OK, "package QI IPackage2 got hr %#lx.\n", hr );

    hr = IPackage_get_Id( package, &package_id );
    ok( hr == S_OK, "get_Id got hr %#lx.\n", hr );
    hr = IPackageId_get_Version( package_id, &version );
    ok( hr == S_OK, "get_Version got hr %#lx.\n", hr );
    hr = IPackageId_get_FamilyName( package_id, &family );
    ok( hr == S_OK, "get_FamilyName got hr %#lx.\n", hr );
    if (SUCCEEDED(hr)) WindowsDeleteString( family );

    /* Teardown: every Release's returned ref asserts the ledger. */
    ref = IPackageId_Release( package_id );
    ok( ref == 0, "package_id ref %ld, expected 0.\n", ref );
    ref = IPackage2_Release( package2 );
    ok( ref == 2, "package IPackage2 ref %ld, expected 2.\n", ref );
    ref = IAgileObject_Release( pkg_agile );
    ok( ref == 1, "package IAgileObject ref %ld, expected 1.\n", ref );
    ref = IPackage_Release( package );
    ok( ref == 0, "package ref %ld, expected 0.\n", ref );

    ref = IPackage_Release( factory_def );
    ok( ref == 5, "factory IPackage ref %ld, expected 5.\n", ref );
    ref = IPackageStatics_Release( package_statics );
    ok( ref == 4, "factory IPackageStatics ref %ld, expected 4.\n", ref );
    ref = IInspectable_Release( inspectable );
    ok( ref == 3, "factory IInspectable ref %ld, expected 3.\n", ref );
    ref = IAgileObject_Release( factory_agile );
    ok( ref == 2, "factory IAgileObject ref %ld, expected 2.\n", ref );
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "factory ref %ld, expected resting 1.\n", ref );
    return;

done:
    IActivationFactory_Release( factory );
}

static void test_DesignMode(void)
{
    static const WCHAR *class_name = RuntimeClass_Windows_ApplicationModel_DesignMode;
    IActivationFactory *factory;
    HSTRING str;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    if (FAILED( hr ))
    {
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( class_name ) );
        return;
    }

    check_interface( factory, &IID_IUnknown, TRUE, FALSE );
    check_interface( factory, &IID_IInspectable, TRUE, FALSE );
    check_interface( factory, &IID_IAgileObject, TRUE, FALSE );
    check_interface( factory, &IID_IActivationFactory, TRUE, FALSE );
    check_interface( factory, &IID_IDesignModeStatics, TRUE, FALSE );
    check_interface( factory, &IID_IDesignModeStatics2, TRUE, TRUE );

    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "got ref %ld.\n", ref );
}

/* The WindowsAppSDK classes are singletons whose every interface face is one
 * vtbl (the projection QIs any IID and gets the object), so the faces below are
 * walked by slot. */
static HRESULT vtbl_get_hstring( void *obj, UINT slot, HSTRING *out )
{
    HRESULT (WINAPI *fn)( void *, HSTRING * ) = (void *)(*(void ***)obj)[slot];
    return fn( obj, out );
}
static HRESULT vtbl_get_iface( void *obj, UINT slot, void **out )
{
    HRESULT (WINAPI *fn)( void *, void ** ) = (void *)(*(void ***)obj)[slot];
    return fn( obj, out );
}
static HRESULT vtbl_get_bool( void *obj, UINT slot, BOOL *out )
{
    HRESULT (WINAPI *fn)( void *, BOOL * ) = (void *)(*(void ***)obj)[slot];
    return fn( obj, out );
}

/* Activate a WindowsAppSDK runtime class and return its singleton instance. */
static HRESULT activate_winappsdk( const WCHAR *class_name, void **obj )
{
    IActivationFactory *factory;
    HRESULT (WINAPI *activate)( void *, void ** ) ;
    HSTRING str;
    HRESULT hr;

    *obj = NULL;
    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    if (hr != S_OK) return hr;
    hr = RoGetActivationFactory( str, &IID_IInspectable, (void **)&factory );
    WindowsDeleteString( str );
    if (FAILED( hr )) return hr;
    activate = (void *)(*(void ***)factory)[6]; /* IActivationFactory::ActivateInstance */
    hr = activate( factory, obj );
    IActivationFactory_Release( factory );
    return hr;
}

/* DependencyGraph <-> package identity consistency. The PackageDependencyContext
 * graph enumerates the framework packages of the AppModel registration (the same
 * plane kernelbase answers package identity from), and the DeploymentManager's
 * DeploymentPackage is one of them: its Id is that package's full name, its
 * version the full name's version. */
#define REG_APPMODEL L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel"
#define FW_RUNTIME_NAME  L"Microsoft.WindowsAppRuntime.1.6"
#define FW_RUNTIME_FULL  L"Microsoft.WindowsAppRuntime.1.6_6000.318.2304.0_x64__8wekyb3d8bbwe"
#define FW_RUNTIME_FAMILY L"Microsoft.WindowsAppRuntime.1.6_8wekyb3d8bbwe"
#define FW_VCLIBS_FULL   L"Microsoft.VCLibs.140.00_14.0.33519.0_x64__8wekyb3d8bbwe"
#define FW_VCLIBS_FAMILY L"Microsoft.VCLibs.140.00_8wekyb3d8bbwe"

static void seed_framework( const WCHAR *full, const WCHAR *path )
{
    WCHAR subkey[512];
    DWORD framework = 1;
    HKEY hkey;

    lstrcpyW( subkey, REG_APPMODEL L"\\Packages\\" );
    lstrcatW( subkey, full );
    if (RegCreateKeyExW( HKEY_CURRENT_USER, subkey, 0, NULL, 0, KEY_WRITE, NULL, &hkey, NULL ) != ERROR_SUCCESS)
    {
        win_skip( "cannot seed %s\n", debugstr_w( full ) );
        return;
    }
    RegSetValueExW( hkey, L"PackagePath", 0, REG_SZ, (const BYTE *)path, (lstrlenW( path ) + 1) * sizeof(WCHAR) );
    RegSetValueExW( hkey, L"Framework", 0, REG_DWORD, (const BYTE *)&framework, sizeof(framework) );
    RegCloseKey( hkey );
}

static void test_winappsdk_dependency_graph( void )
{
    static const WCHAR ctx_class[] = L"Microsoft.Windows.ApplicationModel.DynamicDependency.PackageDependencyContext";
    static const WCHAR mgr_class[] = L"Microsoft.Windows.ApplicationModel.WindowsAppRuntime.DeploymentManager";
    WCHAR seen[2][128] = { L"", L"" };
    struct { UINT16 Major, Minor, Build, Revision; } version;
    void *context, *graph, *iterator, *manager, *result, *package;
    HRESULT (WINAPI *get_version)( void *, void ** );
    const WCHAR *text;
    UINT32 i, found = 0;
    HSTRING name;
    BOOL more;
    HRESULT hr;

    seed_framework( FW_RUNTIME_FULL, L"C:\\packages\\winappruntime" );
    seed_framework( FW_VCLIBS_FULL, L"C:\\packages\\vclibs" );

    hr = activate_winappsdk( ctx_class, &context );
    ok( hr == S_OK && context, "activate %s hr %#lx obj %p\n", debugstr_w( ctx_class ), hr, context );
    if (FAILED( hr ) || !context) return;

    /* PackageDependencyContext.PackageGraph (slot 8) -> First (slot 6) */
    hr = vtbl_get_iface( context, 8, &graph );
    ok( hr == S_OK && graph, "PackageGraph hr %#lx graph %p\n", hr, graph );
    hr = vtbl_get_iface( graph, 6, &iterator );
    ok( hr == S_OK && iterator, "First hr %#lx iterator %p\n", hr, iterator );

    /* walk the graph; each PackageDependency (Name at slot 7) is a family */
    for (i = 0; i < 8; i++)
    {
        hr = vtbl_get_bool( iterator, 7, &more ); /* HasCurrent */
        if (hr != S_OK || !more) break;
        hr = vtbl_get_iface( iterator, 6, &package ); /* Current */
        if (hr == S_OK && package)
        {
            if (vtbl_get_hstring( package, 7, &name ) == S_OK)
            {
                const WCHAR *text = WindowsGetStringRawBuffer( name, NULL );
                if (i < 2) lstrcpynW( seen[i], text, ARRAY_SIZE(seen[i]) );
                if (!wcscmp( text, FW_RUNTIME_FAMILY )) found |= 1;
                if (!wcscmp( text, FW_VCLIBS_FAMILY )) found |= 2;
                WindowsDeleteString( name );
            }
        }
        if (vtbl_get_bool( iterator, 8, &more ) != S_OK || !more) break; /* MoveNext */
    }
    ok( found == 3, "graph enumerated the seeded frameworks, mask %#x (seen %s, %s)\n",
        found, debugstr_w( seen[0] ), debugstr_w( seen[1] ) );

    /* DeploymentManager.GetCurrent -> DeploymentResult.DeploymentPackage -> Id */
    {
        HSTRING mstr;
        manager = NULL;
        hr = WindowsCreateString( mgr_class, wcslen( mgr_class ), &mstr );
        if (hr == S_OK)
        {
            hr = RoGetActivationFactory( mstr, &IID_IInspectable, &manager );
            WindowsDeleteString( mstr );
        }
    }
    ok( hr == S_OK && manager, "RoGetActivationFactory %s hr %#lx\n", debugstr_w( mgr_class ), hr );
    if (SUCCEEDED( hr ) && manager)
    {
        hr = vtbl_get_iface( manager, 7, &result ); /* DeploymentManagerStatics::GetCurrent */
        ok( hr == S_OK && result, "GetCurrent hr %#lx result %p\n", hr, result );
        hr = vtbl_get_iface( result, 6, &package ); /* DeploymentResult.DeploymentPackage */
        ok( hr == S_OK && package, "DeploymentPackage hr %#lx package %p\n", hr, package );
        if (SUCCEEDED( hr ) && package)
        {
            name = NULL;
            hr = vtbl_get_hstring( package, 6, &name ); /* Id */
            text = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
            ok( hr == S_OK && text && !wcscmp( text, FW_RUNTIME_FULL ),
                "DeploymentPackage.Id hr %#lx id %s\n", hr, debugstr_w( text ) );
            if (name) WindowsDeleteString( name );

            /* the installed path is the registered PackagePath */
            name = NULL;
            hr = vtbl_get_hstring( package, 7, &name ); /* InstalledPath */
            text = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
            ok( hr == S_OK && text && !wcscmp( text, L"C:\\packages\\winappruntime" ),
                "InstalledPath hr %#lx path %s\n", hr, debugstr_w( text ) );
            if (name) WindowsDeleteString( name );

            /* the version is the full name's version, and the Id names a package
             * the graph enumerated: one deployment view */
            memset( &version, 0, sizeof(version) );
            get_version = (void *)(*(void ***)package)[9];
            hr = get_version( package, (void **)&version );
            ok( hr == S_OK && version.Major == 6000 && version.Minor == 318 && version.Build == 2304,
                "DeploymentPackage.Version hr %#lx %u.%u.%u.%u\n", hr, version.Major, version.Minor,
                version.Build, version.Revision );
            ok( found & 1, "the DeploymentPackage family is not in the graph\n" );
        }
    }
}

/* Minimal IAsyncOperationCompletedHandler<AppServiceConnectionStatus> for the
 * born-completed deferral check. */
struct test_appsvc_handler
{
    const void **vtbl;
    int invoked;
};

static HRESULT WINAPI test_appsvc_handler_qi( void *t, const GUID *iid, void **out )
{
    *out = t;
    return S_OK;
}
static ULONG WINAPI test_appsvc_handler_addref( void *t ) { return 2; }
static ULONG WINAPI test_appsvc_handler_release( void *t ) { return 1; }
static HRESULT WINAPI test_appsvc_handler_invoke( void *t, void *async, UINT32 status )
{
    ((struct test_appsvc_handler *)t)->invoked++;
    return S_OK;
}
static const void *test_appsvc_handler_vtbl[] =
{
    test_appsvc_handler_qi,
    test_appsvc_handler_addref,
    test_appsvc_handler_release,
    test_appsvc_handler_invoke,
};

static void test_AppServiceConnection(void)
{
    static const WCHAR class_name[] = L"Windows.ApplicationModel.AppService.AppServiceConnection";
    static const GUID IID_IAppServiceConnection_local =
        { 0x9dd474a2, 0x871f, 0x4d52, { 0x89, 0xa9, 0x9e, 0x09, 0x05, 0x31, 0xbd, 0x27 } };
    static const GUID IID_IClosable_test =
        { 0x30d5a829, 0x7fa4, 0x4026, { 0x83, 0xbb, 0xd7, 0x5b, 0xae, 0x4e, 0xa9, 0x9e } };
    /* CoreRT's projection glue treats a pointer whose {11d3b13a} query fails as
     * a managed object reference; every face handed to the app must answer it
     * (see RoapiGetTrackerFace). */
    IActivationFactory *factory;
    IInspectable *instance = NULL;
    void *connection = NULL, *closable = NULL;
    HSTRING str, name = NULL;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory AppServiceConnection got hr %#lx.\n", hr );
    if (FAILED( hr )) return;

    hr = IActivationFactory_QueryInterface( factory, &IID_IReferenceTracker_wine, (void **)&connection );
    ok( hr == S_OK && connection, "factory QI IReferenceTracker got hr %#lx.\n", hr );
    if (SUCCEEDED( hr )) IInspectable_Release( connection );

    hr = IActivationFactory_ActivateInstance( factory, &instance );
    ok( hr == S_OK && instance, "ActivateInstance got hr %#lx.\n", hr );

    hr = IInspectable_QueryInterface( instance, &IID_IReferenceTracker_wine, (void **)&connection );
    ok( hr == S_OK && connection, "instance QI IReferenceTracker got hr %#lx.\n", hr );
    if (SUCCEEDED( hr )) IInspectable_Release( connection );

    hr = IInspectable_QueryInterface( instance, &IID_IAppServiceConnection_local, &connection );
    ok( hr == S_OK && connection, "QI IAppServiceConnection got hr %#lx.\n", hr );

    if (SUCCEEDED( hr ))
    {
        /* IInspectable = slots 0..5; IAppServiceConnection slots 6..15 =
         * get/put AppServiceName, get/put PackageFamilyName, OpenAsync,
         * SendMessageAsync, add/remove RequestReceived, add/remove ServiceClosed */
        HRESULT (WINAPI *get_name)( void *, HSTRING * ) = (void *)(*(void ***)connection)[6];
        HRESULT (WINAPI *put_name)( void *, HSTRING ) = (void *)(*(void ***)connection)[7];
        HRESULT (WINAPI *open_async)( void *, void ** ) = (void *)(*(void ***)connection)[10];
        HRESULT (WINAPI *add_req)( void *, void *, EventRegistrationToken * ) = (void *)(*(void ***)connection)[12];
        HRESULT (WINAPI *remove_req)( void *, EventRegistrationToken ) = (void *)(*(void ***)connection)[13];
        void *op = NULL;
        EventRegistrationToken token = { 0 };
        LONG results = 0xdeadbeef;

        hr = get_name( connection, &name );
        ok( hr == S_OK, "get_AppServiceName got hr %#lx.\n", hr );

        hr = WindowsCreateString( L"Test", 4, &str );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        hr = put_name( connection, str );
        ok( hr == S_OK, "put_AppServiceName got hr %#lx.\n", hr );
        hr = get_name( connection, &name );
        ok( hr == S_OK, "get_AppServiceName got hr %#lx.\n", hr );
        ok( name && !wcscmp( WindowsGetStringRawBuffer( name, NULL ), L"Test" ),
            "AppServiceName roundtrip failed\n" );
        WindowsDeleteString( str );
        WindowsDeleteString( name );

        hr = open_async( connection, &op );
        ok( hr == S_OK && op, "OpenAsync got hr %#lx.\n", hr );
        if (SUCCEEDED( hr ))
        {
            HRESULT (WINAPI *get_results)( void *, LONG * ) = (void *)(*(void ***)op)[8];
            HRESULT (WINAPI *op_qi)( void *, const GUID *, void ** ) = (void *)(*(void ***)op)[0];
            HRESULT (WINAPI *put_completed)( void *, void * ) = (void *)(*(void ***)op)[6];
            struct test_appsvc_handler handler = { test_appsvc_handler_vtbl, 0 };
            IInspectable *tracker = NULL;

            /* Born-completed ops must NOT fire the handler inside
             * put_Completed: Windows defers the completion (SchedulerXxx/TP),
             * and an inline fire races the await glue's attachment. */
            hr = put_completed( op, &handler );
            ok( hr == S_OK, "put_Completed got hr %#lx.\n", hr );
            ok( handler.invoked == 0, "handler fired inside put_Completed (%d times).\n", handler.invoked );

            hr = op_qi( op, &IID_IReferenceTracker_wine, (void **)&tracker );
            ok( hr == S_OK && tracker, "operation QI IReferenceTracker got hr %#lx.\n", hr );
            if (SUCCEEDED( hr )) IInspectable_Release( tracker );

            IAsyncInfo *async_info = NULL;
            UINT32 status = 0;

            /* IAsyncInfo is a separate face (no-injectable COM): the op's
             * primary IAsyncOperation vtbl holds 9 slots only, so indexing
             * [10] walks past its end into the adjacent static
             * (__wine_dbch_model = "\x03model") and executes the string. */
            hr = op_qi( op, &IID_IAsyncInfo, (void **)&async_info );
            ok( hr == S_OK && async_info, "operation QI IAsyncInfo got hr %#lx.\n", hr );
            hr = IAsyncInfo_get_Status( async_info, &status );
            ok( hr == S_OK && status == 1 /* Completed */, "IAsyncInfo.Status got hr %#lx status %u.\n", hr, status );
            ok( handler.invoked == 1, "handler not fired at the first getter (%d times).\n", handler.invoked );
            hr = get_results( op, &results );
            ok( hr == S_OK && results == 0 /* AppServiceConnectionStatus::Success */,
                "GetResults got hr %#lx value %ld.\n", hr, results );
        }

        hr = add_req( connection, NULL, &token );
        ok( hr == S_OK, "add_RequestReceived got hr %#lx.\n", hr );
        hr = remove_req( connection, token );
        ok( hr == S_OK, "remove_RequestReceived got hr %#lx.\n", hr );

        hr = IInspectable_QueryInterface( instance, &IID_IClosable_test, &closable );
        ok( hr == S_OK && closable, "QI IClosable got hr %#lx.\n", hr );
        if (SUCCEEDED( hr ))
        {
            HRESULT (WINAPI *close)( void * ) = (void *)(*(void ***)closable)[4];
            hr = close( closable );
            ok( hr == S_OK, "IClosable::Close got hr %#lx.\n", hr );
            IInspectable_Release( closable );
        }

        ref = IInspectable_Release( (IInspectable *)op );

        /* connection QI AddRefs per face: instance still holds one ref after
         * the connection face is released */
        ref = IInspectable_Release( connection );
        ok( ref == 1, "connection ref %ld.\n", ref );
    }

    ref = IInspectable_Release( instance );
    ok( ref == 0, "instance ref %ld.\n", ref );
    IActivationFactory_Release( factory );
}

static void test_ddlm_virtual_package(void)
{
    static const GUID CLSID_ApplicationActivationManager_local = { 0x45ba127d, 0x10a8, 0x46ea,
        { 0x8a, 0xb7, 0x56, 0xea, 0x90, 0x78, 0x94, 0x3c } };
    IPackageManager *manager = NULL;
    IIterable_Package *packages = NULL;
    HSTRING family = NULL;
    HRESULT hr;
    IApplicationActivationManager *aam = NULL;
    DWORD pid;
    HSTRING aumid = NULL;

    /* The virtual DDLM package only materializes when a WindowsAppRuntime
     * framework is installed in the test prefix; without it there is
     * nothing to derive from. */
    hr = CoCreateInstance( &CLSID_ApplicationActivationManager_local, NULL, CLSCTX_INPROC_SERVER,
                           &IID_IApplicationActivationManager, (void **)&aam );
    if (FAILED(hr))
    {
        skip( "ApplicationActivationManager coclass not registered (no framework installed).\n" );
        return;
    }
    ok( aam != NULL, "AAM CoCreateInstance failed\n" );

    /* The clock/notepad DDLM activation: the bootstrap activates
     * "<ddlm family>!DDLM" — our AAM answers S_OK with a synthetic pid. */
    WindowsCreateString( L"microsoft.winappruntime.ddlm.7.x64_2.7.2.0_x64__8wekyb3d8bbwe!DDLM", 79, &aumid );
    hr = aam->lpVtbl->ActivateApplication( aam, WindowsGetStringRawBuffer( aumid, NULL ),
                                           L"", AO_NONE, &pid );
    ok( hr == S_OK, "ActivateApplication DDLM hr %#lx\n", hr );
    WindowsDeleteString( aumid );
    IApplicationActivationManager_Release( aam );

    if (packages) IIterable_Package_Release( packages );
    if (manager) IPackageManager_Release( manager );
}

/* ZuneMusic (Media Player) probes
 * HolographicApplicationPreview.IsCurrentViewPresentedOnHolographicDisplay()
 * via ApiInformation (present) then the statics face
 * {FE038691-45A9-4A3A-A2ED-08A2F3191969}; the app RoFailFast's (c0000602) if
 * the factory cannot be activated.  Desktop Windows semantics: activatable
 * class, method returns FALSE. */
static void test_HolographicApplicationPreview(void)
{
    static const GUID IID_IHolographicApplicationPreviewStatics_local =
        { 0xfe038691, 0x45a9, 0x4a3a, { 0xa2, 0xed, 0x08, 0xa2, 0xf3, 0x19, 0x19, 0x69 } };
    struct test_statics_vtbl
    {
        void *pad[6];
        HRESULT (WINAPI *IsCurrentViewPresentedOnHolographicDisplay)( void *, boolean * );
    };
    static const WCHAR *class_name =
        L"Windows.ApplicationModel.Preview.Holographic.HolographicApplicationPreview";
    const struct test_statics_vtbl *vtbl;
    IActivationFactory *factory = (void *)0xdeadbeef;
    void *face = (void *)0xdeadbeef;
    boolean presented = TRUE;
    HSTRING str;
    HRESULT hr;

    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IHolographicApplicationPreviewStatics_local, (void **)&face );
    WindowsDeleteString( str );
    ok( hr == S_OK, "statics factory QI got hr %#lx.\n", hr );
    if (hr != S_OK) return;

    vtbl = *(const struct test_statics_vtbl **)face;
    hr = vtbl->IsCurrentViewPresentedOnHolographicDisplay( face, &presented );
    ok( hr == S_OK, "IsCurrentViewPresentedOnHolographicDisplay got hr %#lx.\n", hr );
    ok( presented == FALSE, "IsCurrentViewPresentedOnHolographicDisplay returned %d.\n", presented );
    {
        const GUID *hol_iids[] = { &IID_IActivationFactory, &IID_IHolographicApplicationPreviewStatics_local };
        check_flat_iids_( __LINE__, face, 2, hol_iids );
        check_tracker_arm_( __LINE__, face, FALSE );
    }
    IUnknown_Release( (IUnknown *)face );
}

static void test_Package_flat(void)
{
    static const GUID IID_IPackage8_t =
        { 0x2c584f7b, 0xce2a, 0x4be6, { 0xa0, 0x93, 0x77, 0xcf, 0xbb, 0x2a, 0x7e, 0xa1 } };
    const GUID *factory_iids[] = { &IID_IActivationFactory, &IID_IPackageStatics, &IID_IPackage };
    const GUID *package_iids[] = { &IID_IPackage, &IID_IPackage2, &IID_IPackage8_t };
    const GUID *package_id_iids[] = { &IID_IPackageId };
    IActivationFactory *factory;
    IPackageStatics *statics;
    IPackage *package;
    IPackageId *id;
    IUnknown *unknown;
    IPackage2 *package2;
    HSTRING str;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( L"Windows.ApplicationModel.Package", wcslen(L"Windows.ApplicationModel.Package"), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory, "RoGetActivationFactory Package got hr %#lx.\n", hr );
    if (FAILED( hr )) return;

    check_flat_iids_( __LINE__, factory, 3, factory_iids );
    check_identity_( __LINE__, factory, &IID_IUnknown, factory );
    check_identity_( __LINE__, factory, &IID_IAgileObject, factory );
    check_tracker_arm_( __LINE__, factory, TRUE );

    hr = IActivationFactory_QueryInterface( factory, &IID_IPackageStatics, (void **)&statics );
    ok( hr == S_OK && statics, "QI IPackageStatics got hr %#lx.\n", hr );
    if (SUCCEEDED( hr ))
    {
        check_identity_( __LINE__, statics, &IID_IUnknown, factory );

        hr = IPackageStatics_get_Current( statics, &package );
        ok( hr == S_OK && package, "get_Current got hr %#lx.\n", hr );
        if (SUCCEEDED( hr ) && package )
        {
            check_flat_iids_( __LINE__, package, 3, package_iids );
            check_identity_( __LINE__, package, &IID_IUnknown, package );
            check_identity_( __LINE__, package, &IID_IAgileObject, package );
            check_tracker_arm_( __LINE__, package, TRUE );

            hr = IPackage_QueryInterface( package, &IID_IPackage2, (void **)&package2 );
            ok( hr == S_OK && package2, "QI IPackage2 got hr %#lx.\n", hr );
            if (SUCCEEDED( hr ))
            {
                check_identity_( __LINE__, package2, &IID_IUnknown, package );
                IPackage2_Release( package2 );
            }

            hr = IPackage_get_Id( package, &id );
            ok( hr == S_OK && id, "get_Id got hr %#lx.\n", hr );
            if (SUCCEEDED( hr ))
            {
                check_flat_iids_( __LINE__, id, 1, package_id_iids );
                check_identity_( __LINE__, id, &IID_IUnknown, id );
                check_tracker_arm_( __LINE__, id, FALSE );
                unknown = NULL;
                hr = IUnknown_QueryInterface( (IUnknown *)id, &IID_IAgileObject, (void **)&unknown );
                ok( hr == E_NOINTERFACE && !unknown, "PackageId IAgileObject got hr %#lx.\n", hr );
                ref = IPackageId_Release( id );
                ok( ref == 0, "package_id ref %ld, expected 0.\n", ref );
            }
            ref = IPackage_Release( package );
            ok( ref == 0, "package ref %ld, expected 0.\n", ref );
        }
        IUnknown_Release( (IUnknown *)statics );
    }
    IActivationFactory_Release( factory );
}

static void test_DesignMode_flat(void)
{
    const GUID *factory_iids[] = { &IID_IActivationFactory, &IID_IDesignModeStatics, &IID_IDesignModeStatics2 };
    IActivationFactory *factory;
    void *dm1 = NULL, *dm2 = NULL;
    HSTRING str;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( RuntimeClass_Windows_ApplicationModel_DesignMode,
                              wcslen( RuntimeClass_Windows_ApplicationModel_DesignMode ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory, "RoGetActivationFactory DesignMode got hr %#lx.\n", hr );
    if (FAILED( hr )) return;

    check_flat_iids_( __LINE__, factory, 3, factory_iids );
    check_identity_( __LINE__, factory, &IID_IUnknown, factory );
    check_identity_( __LINE__, factory, &IID_IAgileObject, factory );
    check_tracker_arm_( __LINE__, factory, TRUE );

    hr = IUnknown_QueryInterface( (IUnknown *)factory, &IID_IDesignModeStatics, &dm1 );
    ok( hr == S_OK && dm1, "QI IDesignModeStatics got hr %#lx.\n", hr );
    if (dm1)
    {
        check_identity_( __LINE__, dm1, &IID_IUnknown, factory );
        check_flat_iids_( __LINE__, dm1, 3, factory_iids );
        ref = IUnknown_Release( (IUnknown *)dm1 );
        ok( ref == 2, "statics1 release ref %ld, expected 2.\n", ref );
    }
    dm2 = NULL;
    hr = IUnknown_QueryInterface( (IUnknown *)factory, &IID_IDesignModeStatics2, &dm2 );
    ok( hr == S_OK && dm2, "QI IDesignModeStatics2 got hr %#lx.\n", hr );
    if (dm2)
    {
        ref = IUnknown_Release( (IUnknown *)dm2 );
        ok( ref == 2, "statics2 release ref %ld, expected 2.\n", ref );
    }
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "factory ref %ld, expected resting 1.\n", ref );
}

static void test_AppInfo_flat(void)
{
    const GUID *factory_iids[] = { &IID_IActivationFactory, &IID_IAppInfoStatics, &IID_IAppInfo };
    const GUID *instance_iids[] = { &IID_IAppInfo, &IID_IAppInfo2, &IID_IAppInfo3, &IID_IAppInfo4 };
    IActivationFactory *factory;
    IAppInfoStatics *statics = NULL;
    IAppInfo *appinfo = NULL, *agg = NULL;
    void *af2 = NULL;
    HSTRING str;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( RuntimeClass_Windows_ApplicationModel_AppInfo,
                              wcslen( RuntimeClass_Windows_ApplicationModel_AppInfo ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory, "RoGetActivationFactory AppInfo got hr %#lx.\n", hr );
    if (FAILED( hr )) return;

    check_flat_iids_( __LINE__, factory, 3, factory_iids );
    check_identity_( __LINE__, factory, &IID_IUnknown, factory );
    check_identity_( __LINE__, factory, &IID_IAgileObject, factory );
    check_tracker_arm_( __LINE__, factory, TRUE );

    hr = IActivationFactory_QueryInterface( factory, &IID_IAppInfo, (void **)&agg );
    ok( hr == S_OK && agg, "factory QI aggregated IAppInfo got hr %#lx.\n", hr );
    if (SUCCEEDED( hr ))
    {
        check_identity_( __LINE__, agg, &IID_IUnknown, factory );
        check_flat_iids_( __LINE__, agg, 3, factory_iids );
        IAppInfo_Release( agg );
    }

    hr = IActivationFactory_QueryInterface( factory, &IID_IAppInfoStatics, (void **)&statics );
    ok( hr == S_OK && statics, "QI IAppInfoStatics got hr %#lx.\n", hr );
    if (SUCCEEDED( hr ))
    {
        check_identity_( __LINE__, statics, &IID_IUnknown, factory );
        hr = IAppInfoStatics_get_Current( statics, &appinfo );
        ok( hr == S_OK && appinfo, "get_Current got hr %#lx.\n", hr );
        if (SUCCEEDED( hr ) && appinfo )
        {
            check_flat_iids_( __LINE__, appinfo, 4, instance_iids );
            check_identity_( __LINE__, appinfo, &IID_IUnknown, appinfo );
            check_identity_( __LINE__, appinfo, &IID_IAgileObject, appinfo );
            check_tracker_arm_( __LINE__, appinfo, TRUE );

            hr = IUnknown_QueryInterface( (IUnknown *)appinfo, &IID_IAppInfo2, &af2 );
            ok( hr == S_OK && af2, "QI IAppInfo2 got hr %#lx.\n", hr );
            if (SUCCEEDED( hr ))
            {
                check_identity_( __LINE__, af2, &IID_IUnknown, appinfo );
                IUnknown_Release( (IUnknown *)af2 );
            }
            ref = IAppInfo_Release( appinfo );
            ok( ref == 0, "appinfo ref %ld, expected 0.\n", ref );
        }
        IAppInfoStatics_Release( statics );
    }
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "factory ref %ld, expected resting 1.\n", ref );
}

static void test_LimitedAccessFeatures_flat(void)
{
    static const GUID IID_ILimitedAccessFeaturesStatics_t =
        { 0x8be612d4, 0x302b, 0x5fbf, { 0xa6, 0x32, 0x1a, 0x99, 0xe4, 0x3e, 0x89, 0x25 } };
    static const GUID IID_ILimitedAccessFeatureRequestResult_t =
        { 0xd45156a6, 0x1e24, 0x5ddd, { 0xab, 0xb4, 0x61, 0x88, 0xab, 0xa4, 0xd5, 0xbf } };
    const GUID *statics_iids[] = { &IID_ILimitedAccessFeaturesStatics_t, &IID_IActivationFactory };
    const GUID *result_iids[] = { &IID_ILimitedAccessFeatureRequestResult_t };
    IActivationFactory *factory = NULL;
    void *statics = NULL, *result = NULL;
    HSTRING str, feat, tok, att, name = NULL;
    HRESULT hr, hr2;
    LONG ref;

    hr = WindowsCreateString( L"Windows.ApplicationModel.LimitedAccessFeatures", wcslen(L"Windows.ApplicationModel.LimitedAccessFeatures"), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory, "RoGetActivationFactory LimitedAccessFeatures got hr %#lx.\n", hr );
    if (FAILED( hr )) return;

    check_flat_iids_( __LINE__, factory, 2, statics_iids );
    hr = IUnknown_QueryInterface( (IUnknown *)factory, &IID_ILimitedAccessFeaturesStatics_t, &statics );
    ok( hr == S_OK && statics, "QI statics got hr %#lx.\n", hr );
    if (!statics) { IActivationFactory_Release( factory ); return; }
    ok( statics == (void *)factory, "statics face %p != factory primary %p.\n", statics, factory );
    check_identity_( __LINE__, statics, &IID_IUnknown, factory );
    check_identity_( __LINE__, statics, &IID_IAgileObject, factory );
    check_tracker_arm_( __LINE__, statics, FALSE );

    WindowsCreateString( L"Wine.Test.Feature", wcslen(L"Wine.Test.Feature"), &feat );
    WindowsCreateString( L"token", wcslen(L"token"), &tok );
    WindowsCreateString( L"attestation", wcslen(L"attestation"), &att );
    {
        HRESULT (WINAPI *unlock)( void *, HSTRING, HSTRING, HSTRING, void ** ) =
            (void *)(*(void ***)statics)[6];
        hr = unlock( statics, feat, tok, att, &result );
    }
    ok( hr == S_OK && result, "TryUnlockFeature got hr %#lx result %p.\n", hr, result );
    if (result)
    {
        check_flat_iids_( __LINE__, result, 1, result_iids );
        check_identity_( __LINE__, result, &IID_IUnknown, result );
        check_identity_( __LINE__, result, &IID_IAgileObject, result );
        check_identity_( __LINE__, result, &IID_ILimitedAccessFeatureRequestResult_t, result );
        check_tracker_arm_( __LINE__, result, FALSE );

        hr2 = vtbl_get_hstring( result, 6, &name );
        ok( hr2 == S_OK && name && !wcscmp( WindowsGetStringRawBuffer( name, NULL ), L"Wine.Test.Feature" ),
            "FeatureId hr %#lx name %p.\n", hr2, name );
        if (name) WindowsDeleteString( name );
        {
            HRESULT (WINAPI *get_status)( void *, INT32 * ) = (void *)(*(void ***)result)[7];
            INT32 status = -1;
            hr2 = get_status( result, &status );
            ok( hr2 == S_OK && status == 1, "Status got hr %#lx value %d.\n", hr2, status );
        }
        ref = IUnknown_Release( (IUnknown *)result );
        ok( ref == 0, "result ref %ld, expected 0.\n", ref );
    }
    WindowsDeleteString( feat );
    WindowsDeleteString( tok );
    WindowsDeleteString( att );
    IUnknown_Release( (IUnknown *)statics );
    IActivationFactory_Release( factory );
}

static void test_AppExtensionCatalog_flat(void)
{
    static const GUID IID_IAppExtensionCatalogStatics_t =
        { 0x3c36668a, 0x5f18, 0x4f0b, { 0x9c, 0xe5, 0xca, 0xb6, 0x1d, 0x19, 0x6f, 0x11 } };
    static const GUID IID_IAppExtensionCatalog_t =
        { 0x97872032, 0x8426, 0x4ad1, { 0x93, 0x12, 0xb5, 0x64, 0x64, 0x49, 0xb9, 0x49 } };
    const GUID *factory_iids[] = { &IID_IActivationFactory, &IID_IAppExtensionCatalogStatics_t };
    const GUID *catalog_iids[] = { &IID_IAppExtensionCatalog_t };
    IActivationFactory *factory = NULL;
    void *statics = NULL, *catalog = NULL;
    HSTRING str, ext = NULL, name = NULL;
    HRESULT hr, hr2;

    hr = WindowsCreateString( L"Windows.ApplicationModel.AppExtensions.AppExtensionCatalog", wcslen(L"Windows.ApplicationModel.AppExtensions.AppExtensionCatalog"), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory, "RoGetActivationFactory AppExtensionCatalog got hr %#lx.\n", hr );
    if (FAILED( hr )) return;

    check_flat_iids_( __LINE__, factory, 2, factory_iids );
    hr = IUnknown_QueryInterface( (IUnknown *)factory, &IID_IAppExtensionCatalogStatics_t, &statics );
    ok( hr == S_OK && statics, "QI statics got hr %#lx.\n", hr );
    if (!statics) { IActivationFactory_Release( factory ); return; }
    check_identity_( __LINE__, statics, &IID_IUnknown, factory );
    check_flat_iids_( __LINE__, statics, 2, factory_iids );

    WindowsCreateString( L"Wine.Test.Extension", wcslen(L"Wine.Test.Extension"), &ext );
    {
        HRESULT (WINAPI *open)( void *, HSTRING, void ** ) = (void *)(*(void ***)statics)[6];
        hr = open( statics, ext, &catalog );
    }
    WindowsDeleteString( ext );
    ok( hr == S_OK && catalog, "Open got hr %#lx catalog %p.\n", hr, catalog );
    if (catalog)
    {
        check_flat_iids_( __LINE__, catalog, 1, catalog_iids );
        check_identity_( __LINE__, catalog, &IID_IUnknown, catalog );
        check_identity_( __LINE__, catalog, &IID_IAppExtensionCatalog_t, catalog );
        check_identity_( __LINE__, catalog, &IID_IAgileObject, catalog );
        check_tracker_arm_( __LINE__, catalog, FALSE );
        hr2 = vtbl_get_hstring( catalog, 4, &name );
        ok( hr2 == S_OK && name && !wcscmp( WindowsGetStringRawBuffer( name, NULL ),
            L"Windows.ApplicationModel.AppExtensions.AppExtensionCatalog" ),
            "catalog RCN hr %#lx name %p.\n", hr2, name );
        if (name) WindowsDeleteString( name );
        IUnknown_Release( (IUnknown *)catalog );
    }
    IUnknown_Release( (IUnknown *)statics );
    IActivationFactory_Release( factory );
}

static void test_StoreContext_flat(void)
{
    static const GUID IID_IStoreContextStatics_t =
        { 0x9c06ee5f, 0x15c0, 0x4e72, { 0x93, 0x30, 0xd6, 0x19, 0x1c, 0xeb, 0xd1, 0x9c } };
    static const GUID IID_IStoreContext_t =
        { 0xac98b6be, 0xf4fd, 0x4912, { 0xba, 0xbd, 0x50, 0x35, 0xe5, 0xe8, 0xbc, 0xab } };
    static const GUID IID_IStoreContext2_t =
        { 0x18bc54da, 0x7bd9, 0x452c, { 0x91, 0x16, 0x3b, 0xbd, 0x06, 0xff, 0xc6, 0x3a } };
    static const GUID IID_IReferenceTrackerManager_t =
        { 0x3cf184b4, 0x7ccb, 0x4dda, { 0x84, 0x55, 0x7e, 0x39, 0x35, 0xe2, 0x37, 0xf3 } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    IActivationFactory *factory = NULL;
    void *ctx = NULL, *out = NULL;
    HSTRING str;
    HRESULT hr, hr2;

    hr = WindowsCreateString( L"Windows.Services.Store.StoreContext", wcslen(L"Windows.Services.Store.StoreContext"), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory, "RoGetActivationFactory StoreContext got hr %#lx.\n", hr );
    if (FAILED( hr )) return;

    check_flat_iids_( __LINE__, factory, 0, NULL );
    check_identity_( __LINE__, factory, &IID_IUnknown, factory );
    check_identity_( __LINE__, factory, &IID_IStoreContextStatics_t, factory );
    check_tracker_arm_( __LINE__, factory, FALSE );
    hr2 = IUnknown_QueryInterface( (IUnknown *)factory, &IID_IReferenceTrackerManager_t, &out );
    ok( hr2 == E_NOINTERFACE && !out, "factory tracker manager QI got hr %#lx.\n", hr2 );

    hr = vtbl_get_iface( factory, 6, &ctx );
    ok( hr == S_OK && ctx, "StoreContext.GetDefault got hr %#lx.\n", hr );
    if (ctx)
    {
        check_flat_iids_( __LINE__, ctx, 0, NULL );
        check_identity_( __LINE__, ctx, &IID_IUnknown, ctx );
        check_identity_( __LINE__, ctx, &IID_IStoreContext_t, ctx );
        check_identity_( __LINE__, ctx, &IID_IStoreContext2_t, ctx );
        check_identity_( __LINE__, ctx, &IID_IAgileObject, ctx );
        check_tracker_arm_( __LINE__, ctx, FALSE );
        hr2 = IUnknown_QueryInterface( (IUnknown *)ctx, &IID_IReferenceTrackerManager_t,
                                       &out );
        ok( hr2 == E_NOINTERFACE && !out, "StoreContext tracker manager QI got hr %#lx.\n", hr2 );
        out = NULL;
        hr2 = IUnknown_QueryInterface( (IUnknown *)ctx, &IID_IReferenceTrackerTarget_t, &out );
        ok( hr2 == E_NOINTERFACE && !out, "StoreContext tracker target QI got hr %#lx.\n", hr2 );
        IUnknown_Release( (IUnknown *)ctx );
    }
    IActivationFactory_Release( factory );
}

static void test_Winappsdk_flat(void)
{
    static const GUID IID_IReferenceTrackerManager_t =
        { 0x3cf184b4, 0x7ccb, 0x4dda, { 0x84, 0x55, 0x7e, 0x39, 0x35, 0xe2, 0x37, 0xf3 } };
    IActivationFactory *factory = NULL;
    void *manager = NULL, *out = NULL;
    HSTRING str;
    HRESULT hr, hr2;

    hr = WindowsCreateString( L"Microsoft.Windows.ApplicationModel.WindowsAppRuntime.DeploymentManager", wcslen(L"Microsoft.Windows.ApplicationModel.WindowsAppRuntime.DeploymentManager"), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory, "RoGetActivationFactory DeploymentManager got hr %#lx.\n", hr );
    if (FAILED( hr )) return;

    check_flat_iids_( __LINE__, factory, 0, NULL );
    check_identity_( __LINE__, factory, &IID_IUnknown, factory );
    check_identity_( __LINE__, factory, &IID_IActivationFactory, factory );
    check_identity_( __LINE__, factory, &IID_IAgileObject, factory );
    check_tracker_arm_( __LINE__, factory, FALSE );
    hr2 = IUnknown_QueryInterface( (IUnknown *)factory, &IID_IReferenceTrackerManager_t, &out );
    ok( hr2 == E_NOINTERFACE && !out, "factory tracker manager QI got hr %#lx.\n", hr2 );

    hr = vtbl_get_iface( factory, 6, &manager );
    ok( hr == S_OK && manager, "ActivateInstance got hr %#lx.\n", hr );
    if (manager)
    {
        check_flat_iids_( __LINE__, manager, 0, NULL );
        check_identity_( __LINE__, manager, &IID_IUnknown, manager );
        check_identity_( __LINE__, manager, &IID_IAgileObject, manager );
        check_tracker_arm_( __LINE__, manager, FALSE );
        out = NULL;
        hr2 = IUnknown_QueryInterface( (IUnknown *)manager, &IID_IReferenceTrackerManager_t, &out );
        ok( hr2 == E_NOINTERFACE && !out, "manager tracker manager QI got hr %#lx.\n", hr2 );
    }
    IActivationFactory_Release( factory );
}

START_TEST(model)
{
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    test_ddlm_virtual_package();

    test_PackageManager();
    test_PackageStatics();
    test_Package_ref_ledger();
    test_DesignMode();
    test_winappsdk_dependency_graph();
    test_AppServiceConnection();
    test_HolographicApplicationPreview();
    test_Package_flat();
    test_DesignMode_flat();
    test_AppInfo_flat();
    test_LimitedAccessFeatures_flat();
    test_AppExtensionCatalog_flat();
    test_StoreContext_flat();
    test_Winappsdk_flat();

    RoUninitialize();
}
