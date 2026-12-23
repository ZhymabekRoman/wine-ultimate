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
#include "winerror.h"
#include "winstring.h"
#include "objbase.h"

#include "roapi.h"

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#include "windows.foundation.h"
#define WIDL_using_Windows_Storage
#define WIDL_using_Windows_Storage_Streams
#include "windows.storage.streams.h"
#include "windows.storage.h"

#include "wine/test.h"
#include "wine/winrt_tracker_face.h"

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
            void *tracker = NULL;
            hr = IUnknown_QueryInterface( (IUnknown *)containers, &IID_IReferenceTracker_wine, (void **)&tracker );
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
    static const IID IID_IApplicationDataContainerMethods_expected =
        {0x8dd8fcc5, 0xcabb, 0x4ce9, {0xa9, 0x57, 0xc0, 0x5f, 0x9b, 0xec, 0xd0, 0x5d}};

    ok( !IsEqualGUID( &IID_IApplicationDataContainerMethods, &IID_IReferenceTracker_wine ),
        "IApplicationDataContainerMethods collides with IReferenceTracker\n" );
    ok( IsEqualGUID( &IID_IApplicationDataContainerMethods, &IID_IApplicationDataContainerMethods_expected ),
        "IApplicationDataContainerMethods uuid drifted from 8dd8fcc5-cabb-4ce9-a957-c05f9becd05d\n" );
}

/* The applicationdata objects moved onto the flat-leading-slot kernel
 * (wine/winrt_object.h LAW 9): canonical slot-0 identity, face tables, GetIids
 * contracts (pair arrays / fresh Guid** blocks), tracker hooks and agile /
 * non-agile parity across the reachable object graph. */
struct appdata_pair_entry
{
    void **vtable;
    IID *iid;
};

static HRESULT vt_qi( void *obj, const GUID *iid, void **out )
{
    void *vtbl = *(void **)obj;
    HRESULT (WINAPI *fn)( void *, const GUID *, void ** ) = ((void **)vtbl)[0];
    return fn( obj, iid, out );
}
static HRESULT vt_get_iids( void *obj, ULONG *count, void **iids )
{
    void *vtbl = *(void **)obj;
    HRESULT (WINAPI *fn)( void *, ULONG *, void ** ) = ((void **)vtbl)[3];
    return fn( obj, count, iids );
}
static HRESULT vt_get_rcn( void *obj, HSTRING *name )
{
    void *vtbl = *(void **)obj;
    HRESULT (WINAPI *fn)( void *, HSTRING * ) = ((void **)vtbl)[4];
    return fn( obj, name );
}
static HRESULT vt_get_tl( void *obj, TrustLevel *level )
{
    void *vtbl = *(void **)obj;
    HRESULT (WINAPI *fn)( void *, TrustLevel * ) = ((void **)vtbl)[5];
    return fn( obj, level );
}
static ULONG vt_release( void *obj )
{
    void *vtbl = *(void **)obj;
    ULONG (WINAPI *fn)( void * ) = ((void **)vtbl)[2];
    return fn( obj );
}
static void check_qi_identity( void *arriving_face, void *expected_primary, BOOL agile, const char *tag )
{
    void *same = (void *)0x1;
    HRESULT hr;

    hr = vt_qi( arriving_face, &IID_IUnknown, &same );
    ok( hr == S_OK && same == expected_primary, "flat: %s QI(IUnknown) hr %#lx out %p want %p\n",
        tag, hr, same, expected_primary );
    if (SUCCEEDED( hr ) && same == expected_primary) vt_release( same );

    same = (void *)0x1;
    hr = vt_qi( arriving_face, &IID_IAgileObject, &same );
    if (agile) ok( hr == S_OK && same == expected_primary, "flat: %s QI(IAgileObject) hr %#lx out %p\n",
                tag, hr, same );
    else       ok( hr == E_NOINTERFACE && !same, "flat: %s QI(IAgileObject) hr %#lx out %p\n",
                tag, hr, same );
    if (SUCCEEDED( hr ) && same == expected_primary) vt_release( same );
}

static void test_flat_objects(void)
{
    static const WCHAR appdata_cls[] = L"Windows.Storage.ApplicationData";
    static const WCHAR child_name[] = L"FlatChild";
    static const WCHAR sub_name[] = L"FlatSub";
    static const WCHAR file_name[] = L"FlatFile.txt";
    static const GUID IID_IApplicationDataGetForApplication =
        {0x5c13e51c, 0x4f32, 0x4726, {0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0}};
    static const GUID IID_mapview_container_local =
        {0x5b6c5a37, 0x9f03, 0x5183, {0x9e, 0x41, 0x3b, 0x26, 0x49, 0x1c, 0x77, 0x9a}};
    static const GUID IID_iterable_kvp_container_local =
        {0xa785be1d, 0x159e, 0x5026, {0x95, 0x57, 0xaf, 0x43, 0x3a, 0x22, 0x59, 0x22}};
    static const GUID IID_asyncop_storagefile_local =
        {0x5e52f8ce, 0xaced, 0x5a42, {0x95, 0xb4, 0xf6, 0x74, 0xdd, 0x84, 0x88, 0x5e}};
    static const GUID IID_asyncop_storagefolder_local =
        {0x6be9e7d7, 0xe83a, 0x5cbc, {0x80, 0x2c, 0x17, 0x68, 0x96, 0x0b, 0x52, 0xc3}};
    static const GUID IID_iterable_storagefile_local =
        {0x9ac00304, 0x83ea, 0x5688, {0x87, 0xb6, 0xae, 0x38, 0xaa, 0xb6, 0x5d, 0x0b}};
    static const GUID IID_bogus =
        {0x9a41c3d2, 0x5e17, 0x4b88, {0x8a, 0x0c, 0x3d, 0x4e, 0x5f, 0x60, 0x71, 0x82}};
    static const GUID IID_IStorageFolder2 =
        {0xe827e8b9, 0x08d9, 0x4a8e, {0xa0, 0xac, 0xfe, 0x5e, 0xd3, 0xcb, 0xbb, 0xd3}};
    IActivationFactory *factory = NULL;
    IApplicationDataStatics *statics = NULL;
    IApplicationData *app_data = NULL;
    IApplicationDataContainer *local = NULL, *child = NULL;
    IPropertySet *values = NULL;
    IStorageFolder *folder = NULL, *subfolder = NULL;
    IStorageFile *file = NULL;
    IAsyncAction *action = NULL;
    IAsyncOperation_StorageFolder *fop = NULL;
    IAsyncOperation_StorageFile *fop_file = NULL;
    IAsyncOperation_IRandomAccessStream *ras_op = NULL;
    IAsyncOperation_IVectorView_StorageFile *vec_op = NULL;
    IRandomAccessStream *ras = NULL;
    IVectorView_StorageFile *vec = NULL;
    IMapView_HSTRING_ApplicationDataContainer *containers = NULL;
    HSTRING cls = NULL, hs = NULL, name = NULL;
    IID *iids = NULL;
    ULONG count = 0;
    TrustLevel tl;
    boolean has_cur = FALSE;
    void *obj, *iface, *tracker, *iter, *kvp;
    const WCHAR *raw;
    HRESULT hr;

    WindowsCreateString( appdata_cls, ARRAY_SIZE(appdata_cls) - 1, &cls );
    hr = RoGetActivationFactory( cls, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( cls );
    ok( hr == S_OK && factory, "flat: RoGetActivationFactory(ApplicationData) hr %#lx\n", hr );
    if (!factory) return;

    check_qi_identity( factory, factory, TRUE, "factory" );
    obj = (void *)0x1;
    hr = vt_qi( factory, &IID_bogus, &obj );
    ok( hr == E_NOINTERFACE && !obj, "flat: factory QI(bogus) hr %#lx out %p\n", hr, obj );
    iface = NULL;
    hr = vt_qi( factory, &IID_IApplicationDataStatics, &iface );
    ok( hr == S_OK && iface && iface != factory, "flat: factory QI(statics) hr %#lx\n", hr );
    statics = iface;
    if (statics) check_qi_identity( statics, factory, TRUE, "statics" );

    tracker = NULL;
    hr = vt_qi( factory, &IID_IReferenceTracker_wine, &tracker );
    ok( hr == S_OK && tracker, "flat: factory QI(tracker) hr %#lx\n", hr );
    if (SUCCEEDED( hr ) && tracker) vt_release( tracker );

    iids = NULL; count = 0;
    hr = vt_get_iids( factory, &count, (void **)&iids );
    ok( hr == S_OK && count == 3 && iids, "flat: factory GetIids hr %#lx count %lu\n", hr, count );
    if (hr == S_OK && iids)
    {
        struct appdata_pair_entry *pairs = (struct appdata_pair_entry *)iids;
        ok( pairs[0].iid && IsEqualGUID( pairs[0].iid, &IID_IActivationFactory ) &&
            pairs[1].iid && IsEqualGUID( pairs[1].iid, &IID_IApplicationDataStatics ) &&
            pairs[2].iid && IsEqualGUID( pairs[2].iid, &IID_IReferenceTracker_wine ),
            "flat: factory GetIids pairs mismatch\n" );
    }

    hr = IApplicationDataStatics_get_Current( statics, &app_data );
    ok( hr == S_OK && app_data, "flat: get_Current hr %#lx\n", hr );
    if (app_data)
    {
        check_qi_identity( app_data, app_data, TRUE, "appdata" );
        obj = (void *)0x1;
        hr = vt_qi( app_data, &IID_IApplicationDataGetForApplication, &obj );
        ok( hr == E_NOINTERFACE && !obj, "flat: appdata QI(tagged) hr %#lx out %p\n", hr, obj );
        tracker = NULL;
        hr = vt_qi( app_data, &IID_IReferenceTracker_wine, &tracker );
        ok( hr == S_OK && tracker, "flat: appdata QI(tracker) hr %#lx\n", hr );
        if (SUCCEEDED( hr ) && tracker) vt_release( tracker );

        iids = NULL; count = 0;
        hr = vt_get_iids( app_data, &count, (void **)&iids );
        ok( hr == S_OK && count == 3 && iids, "flat: appdata GetIids hr %#lx count %lu\n", hr, count );
        if (hr == S_OK && iids)
        {
            struct appdata_pair_entry *pairs = (struct appdata_pair_entry *)iids;
            ok( pairs[0].iid && IsEqualGUID( pairs[0].iid, &IID_IApplicationData ) &&
                pairs[1].iid && IsEqualGUID( pairs[1].iid, &IID_IApplicationData2 ) &&
                pairs[2].iid && IsEqualGUID( pairs[2].iid, &IID_IApplicationDataMethods ),
                "flat: appdata GetIids pairs mismatch\n" );
        }

        name = NULL;
        hr = vt_get_rcn( app_data, &name );
        ok( hr == S_OK && name, "flat: appdata RCN hr %#lx\n", hr );
        if (name)
        {
            raw = WindowsGetStringRawBuffer( name, NULL );
            ok( raw && !wcscmp( raw, L"Windows.Storage.ApplicationData" ),
                "flat: appdata RCN %s\n", wine_dbgstr_w( raw ) );
            WindowsDeleteString( name );
            name = NULL;
        }
        tl = PartialTrust;
        hr = vt_get_tl( app_data, &tl );
        ok( hr == S_OK && tl == BaseTrust, "flat: appdata TL hr %#lx\n", hr );

        hr = IApplicationData_SetVersionAsync( app_data, 1, NULL, &action );
        ok( hr == S_OK && action, "flat: SetVersionAsync hr %#lx\n", hr );
        if (action)
        {
            check_qi_identity( action, action, TRUE, "sva" );
            iface = NULL;
            hr = vt_qi( action, &IID_IAsyncInfo, &iface );
            ok( hr == S_OK && iface && iface != action, "flat: sva QI(IAsyncInfo) hr %#lx\n", hr );
            if (iface) { vt_release( iface ); iface = NULL; }
            obj = (void *)0x1;
            hr = vt_qi( action, &IID_IReferenceTracker_wine, &obj );
            ok( hr == E_NOINTERFACE && !obj, "flat: sva QI(tracker) hr %#lx out %p\n", hr, obj );
            iids = NULL; count = 0;
            hr = vt_get_iids( action, &count, (void **)&iids );
            ok( hr == S_OK && count == 0 && !iids, "flat: sva GetIids hr %#lx count %lu\n", hr, count );
            vt_release( action );
            action = NULL;
        }

        hr = IApplicationData_get_LocalFolder( app_data, &folder );
        ok( hr == S_OK && folder, "flat: get_LocalFolder hr %#lx\n", hr );
        if (folder)
        {
            check_qi_identity( folder, folder, TRUE, "folder" );
            iface = NULL;
            hr = vt_qi( folder, &IID_IStorageItem, &iface );
            ok( hr == S_OK && iface && iface != folder, "flat: folder QI(IStorageItem) hr %#lx\n", hr );
            if (iface)
            {
                check_qi_identity( iface, folder, TRUE, "folder item" );
                vt_release( iface ); iface = NULL;
            }
            iface = NULL;
            hr = vt_qi( folder, &IID_IStorageFolder2, &iface );
            ok( hr == S_OK && iface && iface != folder, "flat: folder QI(IStorageFolder2) hr %#lx\n", hr );
            if (iface) { vt_release( iface ); iface = NULL; }
            iface = NULL;
            hr = vt_qi( folder, &IID_IStorageItem2, &iface );
            ok( hr == S_OK && iface && iface != folder, "flat: folder QI(IStorageItem2) hr %#lx\n", hr );
            if (iface) { vt_release( iface ); iface = NULL; }
            tracker = NULL;
            hr = vt_qi( folder, &IID_IReferenceTracker_wine, &tracker );
            ok( hr == S_OK && tracker, "flat: folder QI(tracker) hr %#lx\n", hr );
            if (SUCCEEDED( hr ) && tracker) vt_release( tracker );
            iids = NULL; count = 0;
            hr = vt_get_iids( folder, &count, (void **)&iids );
            ok( hr == S_OK && count == 4 && iids &&
                IsEqualGUID( &iids[0], &IID_IStorageFolder ) &&
                IsEqualGUID( &iids[1], &IID_IStorageItem ) &&
                IsEqualGUID( &iids[2], &IID_IStorageItem2 ) &&
                IsEqualGUID( &iids[3], &IID_IStorageFolder2 ),
                "flat: folder GetIids hr %#lx count %lu\n", hr, count );
            if (iids) { CoTaskMemFree( iids ); iids = NULL; }
            name = NULL;
            hr = vt_get_rcn( folder, &name );
            ok( hr == S_OK && name, "flat: folder RCN hr %#lx\n", hr );
            if (name) { WindowsDeleteString( name ); name = NULL; }

            WindowsCreateString( sub_name, ARRAY_SIZE(sub_name) - 1, &hs );
            hr = IStorageFolder_CreateFolderAsync( folder, hs, CreationCollisionOption_ReplaceExisting, &fop );
            WindowsDeleteString( hs ); hs = NULL;
            ok( hr == S_OK && fop, "flat: CreateFolderAsync hr %#lx\n", hr );
            if (fop)
            {
                obj = (void *)0x1;
                hr = vt_qi( fop, &IID_asyncop_storagefolder_local, &obj );
                ok( hr == S_OK && obj == (void *)fop, "flat: folder op QI(local iid) hr %#lx out %p\n", hr, obj );
                if (SUCCEEDED( hr ) && obj == (void *)fop) vt_release( obj );
                check_qi_identity( fop, fop, TRUE, "folder op" );
                iface = NULL;
                hr = vt_qi( fop, &IID_IAsyncInfo, &iface );
                ok( hr == S_OK && iface && iface != fop, "flat: folder op QI(IAsyncInfo) hr %#lx\n", hr );
                if (iface)
                {
                    check_qi_identity( iface, fop, TRUE, "folder info" );
                    vt_release( iface ); iface = NULL;
                }
                tracker = NULL;
                hr = vt_qi( fop, &IID_IReferenceTracker_wine, &tracker );
                ok( hr == S_OK && tracker, "flat: folder op QI(tracker) hr %#lx\n", hr );
                if (SUCCEEDED( hr ) && tracker) vt_release( tracker );
                iids = NULL; count = 0;
                hr = vt_get_iids( fop, &count, (void **)&iids );
                ok( hr == S_OK && count == 0 && !iids, "flat: folder op GetIids hr %#lx count %lu\n", hr, count );
                hr = IAsyncOperation_StorageFolder_GetResults( fop, &subfolder );
                ok( hr == S_OK && subfolder, "flat: folder op GetResults hr %#lx\n", hr );
                if (subfolder)
                {
                    check_qi_identity( subfolder, subfolder, TRUE, "subfolder" );
                    vt_release( subfolder ); subfolder = NULL;
                }
                vt_release( fop ); fop = NULL;
            }

            WindowsCreateString( file_name, ARRAY_SIZE(file_name) - 1, &hs );
            hr = IStorageFolder_CreateFileAsync( folder, hs, CreationCollisionOption_ReplaceExisting, &fop_file );
            WindowsDeleteString( hs ); hs = NULL;
            ok( hr == S_OK && fop_file, "flat: CreateFileAsync hr %#lx\n", hr );
            if (fop_file)
            {
                obj = (void *)0x1;
                hr = vt_qi( fop_file, &IID_asyncop_storagefile_local, &obj );
                ok( hr == S_OK && obj == (void *)fop_file, "flat: file op QI(local iid) hr %#lx out %p\n", hr, obj );
                if (SUCCEEDED( hr ) && obj == (void *)fop_file) vt_release( obj );
                check_qi_identity( fop_file, fop_file, TRUE, "file op" );
                iface = NULL;
                hr = vt_qi( fop_file, &IID_IAsyncInfo, &iface );
                ok( hr == S_OK && iface && iface != fop_file, "flat: file op QI(IAsyncInfo) hr %#lx\n", hr );
                if (iface) { vt_release( iface ); iface = NULL; }
                tracker = NULL;
                hr = vt_qi( fop_file, &IID_IReferenceTracker_wine, &tracker );
                ok( hr == S_OK && tracker, "flat: file op QI(tracker) hr %#lx\n", hr );
                if (SUCCEEDED( hr ) && tracker) vt_release( tracker );
                hr = IAsyncOperation_StorageFile_GetResults( fop_file, &file );
                ok( hr == S_OK && file, "flat: file op GetResults hr %#lx\n", hr );
                if (file)
                {
                    check_qi_identity( file, file, TRUE, "file" );
                    iface = NULL;
                    hr = vt_qi( file, &IID_IStorageItem, &iface );
                    ok( hr == S_OK && iface && iface != file, "flat: file QI(IStorageItem) hr %#lx\n", hr );
                    if (iface) { vt_release( iface ); iface = NULL; }
                    tracker = NULL;
                    hr = vt_qi( file, &IID_IReferenceTracker_wine, &tracker );
                    ok( hr == S_OK && tracker, "flat: file QI(tracker) hr %#lx\n", hr );
                    if (SUCCEEDED( hr ) && tracker) vt_release( tracker );
                    iids = NULL; count = 0;
                    hr = vt_get_iids( file, &count, (void **)&iids );
                    ok( hr == S_OK && count == 2 && iids &&
                        IsEqualGUID( &iids[0], &IID_IStorageFile ) &&
                        IsEqualGUID( &iids[1], &IID_IStorageItem ),
                        "flat: file GetIids hr %#lx count %lu\n", hr, count );
                    if (iids) { CoTaskMemFree( iids ); iids = NULL; }

                    hr = IStorageFile_OpenAsync( file, FileAccessMode_ReadWrite, &ras_op );
                    ok( hr == S_OK && ras_op, "flat: OpenAsync hr %#lx\n", hr );
                    if (ras_op)
                    {
                        check_qi_identity( ras_op, ras_op, TRUE, "fras op" );
                        iface = NULL;
                        hr = vt_qi( ras_op, &IID_IAsyncInfo, &iface );
                        ok( hr == S_OK && iface && iface != ras_op, "flat: fras op QI(IAsyncInfo) hr %#lx\n", hr );
                        if (iface) { vt_release( iface ); iface = NULL; }
                        iface = NULL;
                        hr = vt_qi( ras_op, &IID_IAsyncAction, &iface );
                        ok( hr == S_OK && iface == (void *)ras_op, "flat: fras op QI(IAsyncAction) hr %#lx out %p\n", hr, iface );
                        if (SUCCEEDED( hr ) && iface == (void *)ras_op) vt_release( iface );
                        tracker = NULL;
                        hr = vt_qi( ras_op, &IID_IReferenceTracker_wine, &tracker );
                        ok( hr == S_OK && tracker, "flat: fras op QI(tracker) hr %#lx\n", hr );
                        if (SUCCEEDED( hr ) && tracker) vt_release( tracker );
                        iids = NULL; count = 0;
                        hr = vt_get_iids( ras_op, &count, (void **)&iids );
                        ok( hr == S_OK && count == 0 && !iids, "flat: fras op GetIids hr %#lx count %lu\n", hr, count );
                        ras = NULL;
                        hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)ras_op)[8])( ras_op, (void **)&ras );
                        ok( hr == S_OK && ras, "flat: fras op GetResults hr %#lx\n", hr );
                        if (ras)
                        {
                            check_qi_identity( ras, ras, TRUE, "file_ras" );
                            iface = NULL;
                            hr = vt_qi( ras, &IID_IInputStream, &iface );
                            ok( hr == S_OK && iface && iface != (void *)ras, "flat: ras QI(IInputStream) hr %#lx\n", hr );
                            if (iface) { vt_release( iface ); iface = NULL; }
                            iface = NULL;
                            hr = vt_qi( ras, &IID_IOutputStream, &iface );
                            ok( hr == S_OK && iface && iface != (void *)ras, "flat: ras QI(IOutputStream) hr %#lx\n", hr );
                            if (iface) { vt_release( iface ); iface = NULL; }
                            iface = NULL;
                            hr = vt_qi( ras, &IID_IClosable, &iface );
                            ok( hr == S_OK && iface && iface != (void *)ras, "flat: ras QI(IClosable) hr %#lx\n", hr );
                            if (iface) { vt_release( iface ); iface = NULL; }
                            tracker = NULL;
                            hr = vt_qi( ras, &IID_IReferenceTracker_wine, &tracker );
                            ok( hr == S_OK && tracker, "flat: ras QI(tracker) hr %#lx\n", hr );
                            if (SUCCEEDED( hr ) && tracker) vt_release( tracker );
                            iids = NULL; count = 0;
                            hr = vt_get_iids( ras, &count, (void **)&iids );
                            ok( hr == S_OK && count == 0 && !iids, "flat: ras GetIids hr %#lx count %lu\n", hr, count );
                            name = NULL;
                            hr = vt_get_rcn( ras, &name );
                            ok( hr == S_OK && name, "flat: ras RCN hr %#lx\n", hr );
                            if (name) { WindowsDeleteString( name ); name = NULL; }
                            vt_release( ras ); ras = NULL;
                        }
                        vt_release( ras_op ); ras_op = NULL;
                    }

                    hr = IStorageFolder_GetFilesAsyncOverloadDefaultOptionsStartAndCount( folder, &vec_op );
                    ok( hr == S_OK && vec_op, "flat: GetFilesAsync hr %#lx\n", hr );
                    if (vec_op)
                    {
                        vec = NULL;
                        hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)vec_op)[8])( vec_op, (void **)&vec );
                        ok( hr == S_OK && vec, "flat: vec op GetResults hr %#lx\n", hr );
                        if (vec)
                        {
                            check_qi_identity( vec, vec, TRUE, "file_vec" );
                            iface = NULL;
                            hr = vt_qi( vec, &IID_iterable_storagefile_local, &iface );
                            ok( hr == S_OK && iface && iface != (void *)vec, "flat: vec QI(iterable local) hr %#lx\n", hr );
                            if (iface)
                            {
                                check_qi_identity( iface, vec, TRUE, "vec iterable" );
                                iter = NULL;
                                hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)iface)[6])( iface, &iter );
                                ok( hr == S_OK && iter, "flat: vec First hr %#lx\n", hr );
                                if (iter)
                                {
                                    check_qi_identity( iter, iter, TRUE, "file_iter" );
                                    tracker = NULL;
                                    hr = vt_qi( iter, &IID_IReferenceTracker_wine, &tracker );
                                    ok( hr == S_OK && tracker, "flat: file_iter QI(tracker) hr %#lx\n", hr );
                                    if (SUCCEEDED( hr ) && tracker) vt_release( tracker );
                                    vt_release( iter ); iter = NULL;
                                }
                                vt_release( iface ); iface = NULL;
                            }
                            vt_release( vec ); vec = NULL;
                        }
                        vt_release( vec_op ); vec_op = NULL;
                    }
                    vt_release( file ); file = NULL;
                }
                vt_release( fop_file ); fop_file = NULL;
            }
            vt_release( folder ); folder = NULL;
        }

        hr = IApplicationData_get_LocalSettings( app_data, &local );
        ok( hr == S_OK && local, "flat: get_LocalSettings hr %#lx\n", hr );
        if (local)
        {
            check_qi_identity( local, local, TRUE, "container" );
            tracker = NULL;
            hr = vt_qi( local, &IID_IReferenceTracker_wine, &tracker );
            ok( hr == S_OK && tracker, "flat: container QI(tracker) hr %#lx\n", hr );
            if (SUCCEEDED( hr ) && tracker) vt_release( tracker );
            iids = NULL; count = 0;
            hr = vt_get_iids( local, &count, (void **)&iids );
            ok( hr == S_OK && count == 1 && iids &&
                IsEqualGUID( ((const GUID * const *)iids)[0], &IID_IApplicationDataContainer ),
                "flat: container GetIids hr %#lx count %lu\n", hr, count );
            if (iids) { CoTaskMemFree( iids ); iids = NULL; }
            name = NULL;
            hr = vt_get_rcn( local, &name );
            ok( hr == S_OK && name, "flat: container RCN hr %#lx\n", hr );
            if (name)
            {
                raw = WindowsGetStringRawBuffer( name, NULL );
                ok( raw && !wcscmp( raw, L"Windows.Storage.ApplicationDataContainer" ),
                    "flat: container RCN %s\n", wine_dbgstr_w( raw ) );
                WindowsDeleteString( name ); name = NULL;
            }

            hr = IApplicationDataContainer_get_Values( local, &values );
            ok( hr == S_OK && values, "flat: get_Values hr %#lx\n", hr );
            if (values)
            {
                check_qi_identity( values, values, TRUE, "settings_values" );
                iface = NULL;
                hr = vt_qi( values, &IID_IMap_HSTRING_IInspectable, &iface );
                ok( hr == S_OK && iface && iface != (void *)values, "flat: values QI(IMap) hr %#lx\n", hr );
                if (iface) { vt_release( iface ); iface = NULL; }
                iface = NULL;
                hr = vt_qi( values, &IID_IMapView_HSTRING_IInspectable, &iface );
                ok( hr == S_OK && iface && iface != (void *)values, "flat: values QI(IMapView) hr %#lx\n", hr );
                if (iface) { vt_release( iface ); iface = NULL; }
                iface = NULL;
                hr = vt_qi( values, &IID_IIterable_IKeyValuePair_HSTRING_IInspectable, &iface );
                ok( hr == S_OK && iface && iface != (void *)values, "flat: values QI(IIterable) hr %#lx\n", hr );
                if (iface) { vt_release( iface ); iface = NULL; }
                iface = NULL;
                hr = vt_qi( values, &IID_IObservableMap_HSTRING_IInspectable, &iface );
                ok( hr == S_OK && iface && iface != (void *)values, "flat: values QI(IObservableMap) hr %#lx\n", hr );
                if (iface) { vt_release( iface ); iface = NULL; }
                obj = (void *)0x1;
                hr = vt_qi( values, &IID_IApplicationDataGetForApplication, &obj );
                ok( hr == E_NOINTERFACE && !obj, "flat: values QI(tagged) hr %#lx out %p\n", hr, obj );
                tracker = NULL;
                hr = vt_qi( values, &IID_IReferenceTracker_wine, &tracker );
                ok( hr == S_OK && tracker, "flat: values QI(tracker) hr %#lx\n", hr );
                if (SUCCEEDED( hr ) && tracker) vt_release( tracker );
                iids = NULL; count = 0;
                hr = vt_get_iids( values, &count, (void **)&iids );
                ok( hr == S_OK && count == 1 && iids &&
                    IsEqualGUID( ((const GUID * const *)iids)[0], &IID_IPropertySet ),
                    "flat: values GetIids hr %#lx count %lu\n", hr, count );
                if (iids) { CoTaskMemFree( iids ); iids = NULL; }
                name = NULL;
                hr = vt_get_rcn( values, &name );
                ok( hr == S_OK && name, "flat: values RCN hr %#lx\n", hr );
                if (name)
                {
                    raw = WindowsGetStringRawBuffer( name, NULL );
                    ok( raw && !wcscmp( raw, L"Windows.Foundation.Collections.PropertySet" ),
                        "flat: values RCN %s\n", wine_dbgstr_w( raw ) );
                    WindowsDeleteString( name ); name = NULL;
                }
                vt_release( values ); values = NULL;
            }

            WindowsCreateString( child_name, ARRAY_SIZE(child_name) - 1, &hs );
            hr = IApplicationDataContainer_CreateContainer( local, hs, ApplicationDataCreateDisposition_Always, &child );
            WindowsDeleteString( hs ); hs = NULL;
            ok( hr == S_OK && child, "flat: CreateContainer hr %#lx\n", hr );
            if (child)
            {
                check_qi_identity( child, child, TRUE, "child container" );
                vt_release( child ); child = NULL;
            }

            hr = IApplicationDataContainer_get_Containers( local, &containers );
            ok( hr == S_OK && containers, "flat: get_Containers hr %#lx\n", hr );
            if (containers)
            {
                check_qi_identity( containers, containers, TRUE, "cmv" );
                iface = NULL;
                hr = vt_qi( containers, &IID_mapview_container_local, &iface );
                ok( hr == S_OK && iface == (void *)containers, "flat: cmv QI(local mapview) hr %#lx out %p\n", hr, iface );
                if (SUCCEEDED( hr ) && iface == (void *)containers) vt_release( iface );
                iface = NULL;
                hr = vt_qi( containers, &IID_IObservableMap_HSTRING_IInspectable, &iface );
                ok( hr == S_OK && iface == (void *)containers, "flat: cmv QI(IObservableMap) hr %#lx out %p\n", hr, iface );
                if (SUCCEEDED( hr ) && iface == (void *)containers) vt_release( iface );
                iface = NULL;
                hr = vt_qi( containers, &IID_iterable_kvp_container_local, &iface );
                ok( hr == S_OK && iface && iface != (void *)containers, "flat: cmv QI(iterable local) hr %#lx\n", hr );
                if (iface)
                {
                    check_qi_identity( iface, containers, TRUE, "cmv iterable" );
                    tracker = NULL;
                    hr = vt_qi( iface, &IID_IReferenceTracker_wine, &tracker );
                    ok( hr == S_OK && tracker, "flat: cmv iterable QI(tracker) hr %#lx\n", hr );
                    if (SUCCEEDED( hr ) && tracker) vt_release( tracker );
                    vt_release( iface ); iface = NULL;
                }
                tracker = NULL;
                hr = vt_qi( containers, &IID_IReferenceTracker_wine, &tracker );
                ok( hr == S_OK && tracker, "flat: cmv QI(tracker) hr %#lx\n", hr );
                if (SUCCEEDED( hr ) && tracker) vt_release( tracker );
                obj = (void *)0x1;
                hr = vt_qi( containers, &IID_bogus, &obj );
                ok( hr == E_NOINTERFACE && !obj, "flat: cmv QI(bogus) hr %#lx out %p\n", hr, obj );
                iids = NULL; count = 0;
                hr = vt_get_iids( containers, &count, (void **)&iids );
                ok( hr == S_OK && count == 0 && !iids, "flat: cmv GetIids hr %#lx count %lu\n", hr, count );

                iter = NULL;
                hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)containers)[10])( containers, &iter );
                ok( hr == S_OK && iter, "flat: cmv First hr %#lx\n", hr );
                if (iter)
                {
                    check_qi_identity( iter, iter, TRUE, "cmv_iter" );
                    iids = NULL; count = 0;
                    hr = vt_get_iids( iter, &count, (void **)&iids );
                    ok( hr == S_OK && count == 0 && !iids, "flat: cmv_iter GetIids hr %#lx count %lu\n", hr, count );
                    while (SUCCEEDED( ((HRESULT (WINAPI *)(void *, boolean *))(*(void ***)iter)[7])( iter, &has_cur ) ) && has_cur)
                    {
                        kvp = NULL;
                        if (SUCCEEDED( ((HRESULT (WINAPI *)(void *, void **))(*(void ***)iter)[6])( iter, &kvp ) ) && kvp)
                        {
                            check_qi_identity( kvp, kvp, TRUE, "cmv_kvp" );
                            iids = NULL; count = 0;
                            hr = vt_get_iids( kvp, &count, (void **)&iids );
                            ok( hr == S_OK && count == 0 && !iids, "flat: cmv_kvp GetIids hr %#lx count %lu\n", hr, count );
                            vt_release( kvp ); kvp = NULL;
                        }
                        ((HRESULT (WINAPI *)(void *, boolean *))(*(void ***)iter)[8])( iter, &has_cur );
                    }
                    vt_release( iter ); iter = NULL;
                }
                vt_release( containers ); containers = NULL;
            }
            vt_release( local ); local = NULL;
        }
    }
    if (statics) vt_release( statics );
    vt_release( factory );
}

START_TEST(data)
{
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    test_interface_uuid_no_collision();
    test_ApplicationDataStatics();
    test_ApplicationDataContainer();
    test_flat_objects();

    RoUninitialize();
}
