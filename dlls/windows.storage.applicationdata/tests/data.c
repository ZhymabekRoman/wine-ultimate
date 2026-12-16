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

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#include "windows.foundation.h"
#define WIDL_using_Windows_Storage
#include "windows.storage.h"

#include "wine/test.h"

#define check_interface( obj, iid ) check_interface_( __LINE__, obj, iid )
static void check_interface_( unsigned int line, void *obj, const IID *iid )
{
    IUnknown *iface = obj;
    IUnknown *unk;
    HRESULT hr;

    hr = IUnknown_QueryInterface( iface, iid, (void **)&unk );
    ok_(__FILE__, line)( hr == S_OK, "got hr %#lx.\n", hr );
    IUnknown_Release( unk );
}

static void test_ApplicationDataStatics(void)
{
    static const WCHAR *application_data_statics_name = L"Windows.Storage.ApplicationData";
    IApplicationDataStatics *application_data_statics;
    IApplicationData *application_data = NULL;
    IActivationFactory *factory;
    HSTRING str;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( application_data_statics_name, wcslen( application_data_statics_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    if (hr == REGDB_E_CLASSNOTREG)
    {
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( application_data_statics_name ) );
        return;
    }

    check_interface( factory, &IID_IUnknown );
    check_interface( factory, &IID_IInspectable );
    check_interface( factory, &IID_IAgileObject );

    hr = IActivationFactory_QueryInterface( factory, &IID_IApplicationDataStatics, (void **)&application_data_statics );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IApplicationDataStatics_get_Current( application_data_statics, NULL );
    ok( hr == E_INVALIDARG, "got hr %#lx.\n", hr );
    hr = IApplicationDataStatics_get_Current( application_data_statics, &application_data );
    todo_wine ok( hr == 0x80073d54, "got hr %#lx.\n", hr );
    todo_wine ok( !application_data, "got application_data %p.\n", application_data );
    if (application_data) IApplicationData_Release( application_data );

    ref = IApplicationDataStatics_Release( application_data_statics );
    ok( ref == 2, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "got ref %ld.\n", ref );
}

static void test_ApplicationDataContainer(void)
{
    static const WCHAR *application_data_statics_name = L"Windows.Storage.ApplicationData";
    IApplicationDataStatics *statics = NULL;
    IApplicationData *app_data = NULL;
    IApplicationDataContainer *local = NULL, *child = NULL, *looked = NULL;
    IMapView_HSTRING_ApplicationDataContainer *containers = NULL;
    IActivationFactory *factory = NULL;
    HSTRING cls = NULL, cname = NULL, bad_name = NULL, got_name = NULL;
    const WCHAR *raw;
    UINT32 sz = 0;
    boolean has = FALSE;
    HRESULT hr;

    WindowsCreateString( application_data_statics_name, wcslen( application_data_statics_name ), &cls );
    hr = RoGetActivationFactory( cls, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( cls );
    if (hr == REGDB_E_CLASSNOTREG) return;
    ok( hr == S_OK, "got hr %#lx\n", hr );

    hr = IActivationFactory_QueryInterface( factory, &IID_IApplicationDataStatics, (void **)&statics );
    ok( hr == S_OK, "got hr %#lx\n", hr );
    hr = IApplicationDataStatics_get_Current( statics, &app_data );
    ok( hr == S_OK && app_data, "get_Current hr %#lx app_data %p\n", hr, app_data );

    hr = IApplicationData_get_LocalSettings( app_data, &local );
    ok( hr == S_OK && local, "get_LocalSettings hr %#lx\n", hr );

    WindowsCreateString( L"bad\\name", 8, &bad_name );
    hr = IApplicationDataContainer_CreateContainer( local, bad_name, ApplicationDataCreateDisposition_Always, &child );
    ok( hr == E_INVALIDARG && !child, "CreateContainer with backslash got hr %#lx\n", hr );
    WindowsDeleteString( bad_name );

    WindowsCreateString( L"WineTestChild", 13, &cname );
    hr = IApplicationDataContainer_CreateContainer( local, cname, ApplicationDataCreateDisposition_Always, &child );
    ok( hr == S_OK && child, "CreateContainer got hr %#lx\n", hr );
    if (child)
    {
        hr = IApplicationDataContainer_get_Name( child, &got_name );
        ok( hr == S_OK && got_name, "get_Name hr %#lx\n", hr );
        raw = WindowsGetStringRawBuffer( got_name, NULL );
        ok( raw && !wcscmp( raw, L"WineTestChild" ), "got child Name %s\n", wine_dbgstr_w( raw ) );
        WindowsDeleteString( got_name );
        IApplicationDataContainer_Release( child );
    }

    hr = IApplicationDataContainer_get_Containers( local, &containers );
    ok( hr == S_OK && containers, "get_Containers hr %#lx\n", hr );
    if (containers)
    {
        IUnknown *iter = NULL;
        /* CoreRT's RCW probes IReferenceTracker {11d3b13a} on every projected
         * object, including the containers map-view face; it must serve the
         * shared combase tracker face, not E_NOINTERFACE. */
        {
            static const IID IID_IReferenceTracker_cmv =
                {0x11d3b13a, 0x180e, 0x4789, {0xa8, 0xbe, 0x77, 0x12, 0x88, 0x28, 0x93, 0xe6}};
            void *tracker = NULL;
            hr = IUnknown_QueryInterface( (IUnknown *)containers, &IID_IReferenceTracker_cmv, (void **)&tracker );
            ok( hr == S_OK && tracker, "QI IReferenceTracker on containers map view hr %#lx\n", hr );
            if (hr == S_OK && tracker) IUnknown_Release( (IUnknown *)tracker );
        }
        hr = IMapView_HSTRING_ApplicationDataContainer_get_Size( containers, &sz );
        ok( hr == S_OK && sz >= 1, "get_Size hr %#lx sz %u\n", hr, sz );
        hr = IMapView_HSTRING_ApplicationDataContainer_HasKey( containers, cname, &has );
        ok( hr == S_OK && has, "HasKey hr %#lx has %d\n", hr, has );
        hr = IMapView_HSTRING_ApplicationDataContainer_Lookup( containers, cname, &looked );
        ok( hr == S_OK && looked, "Lookup hr %#lx\n", hr );
        if (looked) IApplicationDataContainer_Release( looked );

        /* First is slot 10 on empty_observable_map_view_vtbl */
        hr = ((HRESULT (WINAPI *)(void *, IUnknown **))(*(void ***)containers)[10])( containers, &iter );
        ok( hr == S_OK && iter, "First hr %#lx\n", hr );
        if (iter)
        {
            boolean found_test = FALSE, has_cur = FALSE;
            while (SUCCEEDED( ((HRESULT (WINAPI *)(void *, boolean *))(*(void ***)iter)[7])( iter, &has_cur ) ) && has_cur)
            {
                void *kvp = NULL;
                if (SUCCEEDED( ((HRESULT (WINAPI *)(void *, void **))(*(void ***)iter)[6])( iter, &kvp ) ) && kvp)
                {
                    HSTRING k = NULL;
                    IApplicationDataContainer *v = NULL;
                    ((HRESULT (WINAPI *)(void *, HSTRING *))(*(void ***)kvp)[6])( kvp, &k );
                    ((HRESULT (WINAPI *)(void *, IApplicationDataContainer **))(*(void ***)kvp)[7])( kvp, &v );
                    if (k && !wcscmp( WindowsGetStringRawBuffer( k, NULL ), L"WineTestChild" )) found_test = TRUE;
                    if (k) WindowsDeleteString( k );
                    if (v) IApplicationDataContainer_Release( v );
                    ((ULONG (WINAPI *)(void *))(*(void ***)kvp)[2])( kvp );
                }
                ((HRESULT (WINAPI *)(void *, boolean *))(*(void ***)iter)[8])( iter, &has_cur );
            }
            ok( found_test, "WineTestChild not yielded by First() iterator\n" );
            IUnknown_Release( iter );
        }
        IMapView_HSTRING_ApplicationDataContainer_Release( containers );
    }

    hr = IApplicationDataContainer_DeleteContainer( local, cname );
    ok( hr == S_OK, "DeleteContainer hr %#lx\n", hr );
    WindowsDeleteString( cname );

    IApplicationDataContainer_Release( local );
    IApplicationData_Release( app_data );
    IApplicationDataStatics_Release( statics );
    IActivationFactory_Release( factory );
}

/* uuid-collision guard: IApplicationDataContainerMethods previously reused
 * IReferenceTracker's uuid {11d3b13a-180e-4789-a8be-7712882893e6}, so combase's
 * shared tracker-face QI routing (RoapiGetTrackerFace on {11d3b13a}) was
 * ambiguous with the methods face. The two IIDs must differ, and the methods
 * uuid must stay pinned so a future edit cannot silently re-collide. */
static void test_interface_uuid_no_collision(void)
{
    static const IID IID_IReferenceTracker_g =
        {0x11d3b13a, 0x180e, 0x4789, {0xa8, 0xbe, 0x77, 0x12, 0x88, 0x28, 0x93, 0xe6}};
    static const IID IID_IApplicationDataContainerMethods_expected =
        {0x8dd8fcc5, 0xcabb, 0x4ce9, {0xa9, 0x57, 0xc0, 0x5f, 0x9b, 0xec, 0xd0, 0x5d}};

    ok( !IsEqualGUID( &IID_IApplicationDataContainerMethods, &IID_IReferenceTracker_g ),
        "IApplicationDataContainerMethods collides with IReferenceTracker\n" );
    ok( IsEqualGUID( &IID_IApplicationDataContainerMethods, &IID_IApplicationDataContainerMethods_expected ),
        "IApplicationDataContainerMethods uuid drifted from 8dd8fcc5-cabb-4ce9-a957-c05f9becd05d\n" );
}

START_TEST(data)
{
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    test_interface_uuid_no_collision();
    test_ApplicationDataStatics();
    test_ApplicationDataContainer();

    RoUninitialize();
}
