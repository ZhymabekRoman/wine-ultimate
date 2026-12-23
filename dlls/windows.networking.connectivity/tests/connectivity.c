/*
 * Copyright (C) 2024 Mohamad Al-Jaf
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
#include "objbase.h"

#include "roapi.h"

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#include "windows.foundation.h"
#define WIDL_using_Windows_Networking
#define WIDL_using_Windows_Networking_Connectivity
#include "windows.networking.h"
#include "windows.networking.connectivity.h"

#include "netlistmgr.h"

#include "wine/test.h"

DEFINE_GUID( IID_IConnectionProfile3, 0x57da83ad, 0xb584, 0x4252, 0x82, 0xab, 0x26, 0xe7, 0x65, 0x80, 0x75, 0xd6 );
DEFINE_GUID( IID_IConnectionProfile4, 0x7a2d42cd, 0x81e0, 0x4ae3, 0xab, 0x32, 0xef, 0xf4, 0xb3, 0x9e, 0x32, 0x24 );
DEFINE_GUID( IID_IConnectionCost2, 0x8e113a05, 0xe109, 0x4549, 0xbb, 0x25, 0x5e, 0x0d, 0xb6, 0x91, 0xcb, 0x05 );

#ifndef ____x_ABI_CWindows_CNetworking_CConnectivity_CIConnectionProfile3_INTERFACE_DEFINED__
#define ____x_ABI_CWindows_CNetworking_CConnectivity_CIConnectionProfile3_INTERFACE_DEFINED__

typedef interface IConnectionProfile3 IConnectionProfile3;

typedef struct IConnectionProfile3Vtbl
{
    BEGIN_INTERFACE

    /*** IUnknown methods ***/
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(
        IConnectionProfile3 *This,
        REFIID riid,
        void **ppvObject);

    ULONG (STDMETHODCALLTYPE *AddRef)(
        IConnectionProfile3 *This);

    ULONG (STDMETHODCALLTYPE *Release)(
        IConnectionProfile3 *This);

    /*** IInspectable methods ***/
    HRESULT (STDMETHODCALLTYPE *GetIids)(
        IConnectionProfile3 *This,
        ULONG *iidCount,
        IID **iids);

    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(
        IConnectionProfile3 *This,
        HSTRING *className);

    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(
        IConnectionProfile3 *This,
        TrustLevel *trustLevel);

    /*** IConnectionProfile3 methods ***/
    HRESULT (STDMETHODCALLTYPE *GetSignalBars)(
        IConnectionProfile3 *This,
        BYTE *value);

    END_INTERFACE
} IConnectionProfile3Vtbl;

interface IConnectionProfile3
{
    CONST_VTBL struct IConnectionProfile3Vtbl *lpVtbl;
};

#ifdef COBJMACROS
#define IConnectionProfile3_QueryInterface(This,riid,ppvObject) (This)->lpVtbl->QueryInterface(This,riid,ppvObject)
#define IConnectionProfile3_AddRef(This) (This)->lpVtbl->AddRef(This)
#define IConnectionProfile3_Release(This) (This)->lpVtbl->Release(This)
#define IConnectionProfile3_GetIids(This,iidCount,iids) (This)->lpVtbl->GetIids(This,iidCount,iids)
#define IConnectionProfile3_GetRuntimeClassName(This,className) (This)->lpVtbl->GetRuntimeClassName(This,className)
#define IConnectionProfile3_GetTrustLevel(This,trustLevel) (This)->lpVtbl->GetTrustLevel(This,trustLevel)
#define IConnectionProfile3_GetSignalBars(This,value) (This)->lpVtbl->GetSignalBars(This,value)
#endif

#endif

#ifndef ____x_ABI_CWindows_CNetworking_CConnectivity_CIConnectionProfile4_INTERFACE_DEFINED__
#define ____x_ABI_CWindows_CNetworking_CConnectivity_CIConnectionProfile4_INTERFACE_DEFINED__

typedef interface IConnectionProfile4 IConnectionProfile4;

typedef struct IConnectionProfile4Vtbl
{
    BEGIN_INTERFACE

    /*** IUnknown methods ***/
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(
        IConnectionProfile4 *This,
        REFIID riid,
        void **ppvObject);

    ULONG (STDMETHODCALLTYPE *AddRef)(
        IConnectionProfile4 *This);

    ULONG (STDMETHODCALLTYPE *Release)(
        IConnectionProfile4 *This);

    /*** IInspectable methods ***/
    HRESULT (STDMETHODCALLTYPE *GetIids)(
        IConnectionProfile4 *This,
        ULONG *iidCount,
        IID **iids);

    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(
        IConnectionProfile4 *This,
        HSTRING *className);

    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(
        IConnectionProfile4 *This,
        TrustLevel *trustLevel);

    /*** IConnectionProfile4 methods ***/
    HRESULT (STDMETHODCALLTYPE *get_NetworkSecuritySettings)(
        IConnectionProfile4 *This,
        INetworkSecuritySettings **value);

    END_INTERFACE
} IConnectionProfile4Vtbl;

interface IConnectionProfile4
{
    CONST_VTBL struct IConnectionProfile4Vtbl *lpVtbl;
};

#ifdef COBJMACROS
#define IConnectionProfile4_QueryInterface(This,riid,ppvObject) (This)->lpVtbl->QueryInterface(This,riid,ppvObject)
#define IConnectionProfile4_AddRef(This) (This)->lpVtbl->AddRef(This)
#define IConnectionProfile4_Release(This) (This)->lpVtbl->Release(This)
#define IConnectionProfile4_GetIids(This,iidCount,iids) (This)->lpVtbl->GetIids(This,iidCount,iids)
#define IConnectionProfile4_GetRuntimeClassName(This,className) (This)->lpVtbl->GetRuntimeClassName(This,className)
#define IConnectionProfile4_GetTrustLevel(This,trustLevel) (This)->lpVtbl->GetTrustLevel(This,trustLevel)
#define IConnectionProfile4_get_NetworkSecuritySettings(This,value) (This)->lpVtbl->get_NetworkSecuritySettings(This,value)
#endif

#endif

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

static void test_NetworkInformationStatics(void)
{
    static const WCHAR *network_information_statics_name = L"Windows.Networking.Connectivity.NetworkInformation";
    INetworkInformationStatics *network_information_statics = (void *)0xdeadbeef;
    INetworkListManager *network_list_manager = (void *)0xdeadbeef;
    IConnectionProfile *connection_profile = (void *)0xdeadbeef;
    IConnectionProfile2 *connection_profile2;
    IConnectionProfile3 *connection_profile3;
    IConnectionProfile4 *connection_profile4;
    IConnectionCost *connection_cost;
    IVectorView_ConnectionProfile *profiles;
    NetworkConnectivityLevel network_connectivity_level;
    IActivationFactory *factory = (void *)0xdeadbeef;
    NLM_CONNECTIVITY connectivity;
    HSTRING str;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( network_information_statics_name, wcslen( network_information_statics_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    if (hr == REGDB_E_CLASSNOTREG)
    {
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( network_information_statics_name ) );
        return;
    }

    check_interface( factory, &IID_IUnknown );
    check_interface( factory, &IID_IInspectable );
    check_interface( factory, &IID_IAgileObject );

    hr = IActivationFactory_QueryInterface( factory, &IID_INetworkInformationStatics, (void **)&network_information_statics );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = CoCreateInstance( &CLSID_NetworkListManager, NULL, CLSCTX_INPROC_SERVER, &IID_INetworkListManager, (void **)&network_list_manager );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    if (FAILED(hr))
    {
        skip( "couldn't create an instance of NetworkListManager\n" );
        goto error;
    }

    hr = INetworkInformationStatics_GetInternetConnectionProfile( network_information_statics, &connection_profile );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    connectivity = 0xdeadbeef;
    hr = INetworkListManager_GetConnectivity( network_list_manager, &connectivity );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( connectivity != 0xdeadbeef, "failed to get connectivity information\n" );
    trace( "GetConnectivity: %08x\n", connectivity );
    if (connectivity == NLM_CONNECTIVITY_DISCONNECTED && !connection_profile)
    {
        skip( "Internet connection unavailable, skipping tests.\n" );
        goto cleanup;
    }
    ok( connection_profile != NULL, "expected non-NULL connection_profile\n" );

    hr = IConnectionProfile_QueryInterface( connection_profile, &IID_IConnectionProfile2, (void **)&connection_profile2 );

    if (hr == E_NOINTERFACE)
    {
        skip ( "IConnectionProfile2 not available, skipping those tests\n" );
    }
    else
    {
        IUnknown *unknown1 = 0, *unknown2 = 0;
        IInspectable *inspectable1 = 0, *inspectable2 = 0;
        IAgileObject *agile1 = 0, *agile2 = 0;
        IConnectionProfile *profile1 = 0;
        IConnectionProfile2 *profile2 = 0;

        hr = IUnknown_QueryInterface( connection_profile, &IID_IUnknown, (void **)&unknown1 );
        ok( hr == S_OK, "got hr %#lx.\n", hr );

        hr = IUnknown_QueryInterface( connection_profile, &IID_IInspectable, (void **)&inspectable1 );
        ok( hr == S_OK, "got hr %#lx.\n", hr );

        hr = IUnknown_QueryInterface( connection_profile, &IID_IAgileObject, (void **)&agile1 );
        ok( hr == S_OK, "got hr %#lx.\n", hr );

        hr = IUnknown_QueryInterface( connection_profile2, &IID_IUnknown, (void **)&unknown2 );
        ok( hr == S_OK, "got hr %#lx.\n", hr );

        hr = IUnknown_QueryInterface( connection_profile2, &IID_IInspectable, (void **)&inspectable2 );
        ok( hr == S_OK, "got hr %#lx.\n", hr );

        hr = IUnknown_QueryInterface( connection_profile2, &IID_IAgileObject, (void **)&agile2 );
        ok( hr == S_OK, "got hr %#lx.\n", hr );

        hr = IUnknown_QueryInterface( connection_profile2, &IID_IConnectionProfile, (void **)&profile1 );
        ok( hr == S_OK, "got hr %#lx.\n", hr );

        hr = IUnknown_QueryInterface( connection_profile2, &IID_IConnectionProfile2, (void **)&profile2 );
        ok( hr == S_OK, "got hr %#lx.\n", hr );

        ok( (void*)connection_profile != (void*)connection_profile2, "Interfaces should not be equal\n");

        ok( (void*)connection_profile == (void*)unknown1, "Interfaces not equal\n");
        ok( (void*)connection_profile == (void*)inspectable1, "Interfaces not equal\n");
        todo_wine ok( (void*)connection_profile != (void*)agile1, "Interfaces should not be equal\n");

        ok( (void*)unknown1 == (void*)unknown2, "Interfaces not equal\n");
        ok( (void*)inspectable1 == (void*)inspectable2, "Interfaces not equal\n");
        ok( (void*)agile1 == (void*)agile2, "Interfaces not equal\n");

        ok( (void*)connection_profile2 == (void*)profile2, "Interfaces not equal\n");
        ok( (void*)connection_profile == (void*)profile1, "Interfaces not equal\n");

        if (unknown1) IUnknown_Release( unknown1 );
        if (unknown2) IUnknown_Release( unknown2 );
        if (inspectable1) IInspectable_Release( inspectable1 );
        if (inspectable2) IInspectable_Release( inspectable2 );
        if (agile1) IAgileObject_Release( agile1 );
        if (agile2) IAgileObject_Release( agile2 );
        if (profile1) IConnectionProfile_Release( profile1 );
        if (profile2) IConnectionProfile2_Release( profile2 );
        IConnectionProfile2_Release( connection_profile2 );
    }

    hr = IConnectionProfile_QueryInterface( connection_profile, &IID_IConnectionProfile3, (void **)&connection_profile3 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    if (SUCCEEDED(hr))
    {
        BYTE signal_bars = 0;

        hr = IConnectionProfile3_GetSignalBars( connection_profile3, NULL );
        ok( hr == E_POINTER, "got hr %#lx.\n", hr );

        hr = IConnectionProfile3_GetSignalBars( connection_profile3, &signal_bars );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( signal_bars == 5, "got signal_bars %u.\n", signal_bars );

        IConnectionProfile3_Release( connection_profile3 );
    }

    hr = IConnectionProfile_QueryInterface( connection_profile, &IID_IConnectionProfile4, (void **)&connection_profile4 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    if (SUCCEEDED(hr))
    {
        INetworkSecuritySettings *security_settings = (void *)0xdeadbeef;

        hr = IConnectionProfile4_get_NetworkSecuritySettings( connection_profile4, NULL );
        ok( hr == E_POINTER, "got hr %#lx.\n", hr );

        hr = IConnectionProfile4_get_NetworkSecuritySettings( connection_profile4, &security_settings );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( security_settings != NULL && security_settings != (void *)0xdeadbeef, "expected valid security_settings pointer.\n" );
        if (security_settings && security_settings != (void *)0xdeadbeef)
        {
            NetworkAuthenticationType auth_type = 0xdeadbeef;
            NetworkEncryptionType enc_type = 0xdeadbeef;

            hr = INetworkSecuritySettings_get_NetworkAuthenticationType( security_settings, &auth_type );
            ok( hr == S_OK, "got hr %#lx.\n", hr );
            ok( auth_type == NetworkAuthenticationType_None, "got auth_type %d.\n", auth_type );

            hr = INetworkSecuritySettings_get_NetworkEncryptionType( security_settings, &enc_type );
            ok( hr == S_OK, "got hr %#lx.\n", hr );
            ok( enc_type == NetworkEncryptionType_None, "got enc_type %d.\n", enc_type );

            INetworkSecuritySettings_Release( security_settings );
        }

        IConnectionProfile4_Release( connection_profile4 );
    }

    hr = IConnectionProfile_GetConnectionCost( connection_profile, NULL );
    ok( hr == E_POINTER, "got hr %#lx.\n", hr );

    connection_cost = NULL;
    hr = IConnectionProfile_GetConnectionCost( connection_profile, &connection_cost );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( connection_cost != NULL, "expected non-NULL connection_cost.\n" );
    if (connection_cost)
    {
        NetworkCostType cost_type = 0xdeadbeef;
        boolean roaming = 0x42, over_limit = 0x42, approaching_limit = 0x42;

        hr = IConnectionCost_get_NetworkCostType( connection_cost, NULL );
        ok( hr == E_POINTER, "got hr %#lx.\n", hr );
        hr = IConnectionCost_get_NetworkCostType( connection_cost, &cost_type );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( cost_type == NetworkCostType_Unrestricted, "got cost_type %d.\n", cost_type );

        hr = IConnectionCost_get_Roaming( connection_cost, NULL );
        ok( hr == E_POINTER, "got hr %#lx.\n", hr );
        hr = IConnectionCost_get_Roaming( connection_cost, &roaming );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( roaming == FALSE, "got roaming %d.\n", roaming );

        hr = IConnectionCost_get_OverDataLimit( connection_cost, NULL );
        ok( hr == E_POINTER, "got hr %#lx.\n", hr );
        hr = IConnectionCost_get_OverDataLimit( connection_cost, &over_limit );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( over_limit == FALSE, "got over_limit %d.\n", over_limit );

        hr = IConnectionCost_get_ApproachingDataLimit( connection_cost, NULL );
        ok( hr == E_POINTER, "got hr %#lx.\n", hr );
        hr = IConnectionCost_get_ApproachingDataLimit( connection_cost, &approaching_limit );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( approaching_limit == FALSE, "got approaching_limit %d.\n", approaching_limit );

        IConnectionCost_Release( connection_cost );
    }

    {
        HSTRING profile_name = NULL, net_name = NULL;
        IVectorView_HSTRING *names = NULL;
        IDataPlanStatus *plan_status = NULL;
        INetworkAdapter *adapter = NULL;
        INetworkSecuritySettings *sec_settings = NULL;
        IDataUsage *local_usage = NULL;
        DateTime dt_start = { 0 }, dt_end = { 0 };
        unsigned int count = 0;

        hr = IConnectionProfile_get_ProfileName( connection_profile, &profile_name );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( profile_name != NULL, "expected non-NULL profile_name.\n" );

        hr = IConnectionProfile_GetNetworkNames( connection_profile, &names );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( names != NULL, "expected non-NULL names.\n" );
        if (names)
        {
            hr = IVectorView_HSTRING_get_Size( names, &count );
            ok( hr == S_OK, "got hr %#lx.\n", hr );
            ok( count >= 1, "got count %u.\n", count );
            if (count >= 1)
            {
                hr = IVectorView_HSTRING_GetAt( names, 0, &net_name );
                ok( hr == S_OK, "got hr %#lx.\n", hr );
                ok( net_name != NULL, "expected non-NULL net_name.\n" );
                WindowsDeleteString( net_name );
            }
            IVectorView_HSTRING_Release( names );
        }
        WindowsDeleteString( profile_name );

        hr = IConnectionProfile_GetDataPlanStatus( connection_profile, &plan_status );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( plan_status != NULL, "expected non-NULL plan_status.\n" );
        if (plan_status)
        {
            IDataPlanUsage *plan_usage = NULL;
            IReference_UINT64 *bps = NULL;
            UINT64 speed = 0;

            hr = IDataPlanStatus_get_DataPlanUsage( plan_status, &plan_usage );
            ok( hr == S_OK, "got hr %#lx.\n", hr );
            ok( plan_usage != NULL, "expected non-NULL plan_usage.\n" );
            if (plan_usage) IDataPlanUsage_Release( plan_usage );

            hr = IDataPlanStatus_get_InboundBitsPerSecond( plan_status, &bps );
            ok( hr == S_OK, "got hr %#lx.\n", hr );
            ok( bps != NULL, "expected non-NULL bps.\n" );
            if (bps)
            {
                hr = IReference_UINT64_get_Value( bps, &speed );
                ok( hr == S_OK, "got hr %#lx.\n", hr );
                ok( speed > 0, "got speed %I64u.\n", speed );
                IReference_UINT64_Release( bps );
            }
            IDataPlanStatus_Release( plan_status );
        }

        hr = IConnectionProfile_get_NetworkAdapter( connection_profile, &adapter );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( adapter != NULL, "expected non-NULL adapter.\n" );
        if (adapter)
        {
            UINT32 iana_type = 0;
            UINT64 in_bps = 0, out_bps = 0;
            INetworkItem *net_item = NULL;

            hr = INetworkAdapter_get_IanaInterfaceType( adapter, &iana_type );
            ok( hr == S_OK, "got hr %#lx.\n", hr );
            ok( iana_type != 0, "got iana_type %u.\n", iana_type );

            hr = INetworkAdapter_get_InboundMaxBitsPerSecond( adapter, &in_bps );
            ok( hr == S_OK, "got hr %#lx.\n", hr );
            ok( in_bps > 0, "got in_bps %I64u.\n", in_bps );

            hr = INetworkAdapter_get_OutboundMaxBitsPerSecond( adapter, &out_bps );
            ok( hr == S_OK, "got hr %#lx.\n", hr );
            ok( out_bps > 0, "got out_bps %I64u.\n", out_bps );

            hr = INetworkAdapter_get_NetworkItem( adapter, &net_item );
            ok( hr == S_OK, "got hr %#lx.\n", hr );
            ok( net_item != NULL, "expected non-NULL net_item.\n" );
            if (net_item) INetworkItem_Release( net_item );

            INetworkAdapter_Release( adapter );
        }

        hr = IConnectionProfile_get_NetworkSecuritySettings( connection_profile, &sec_settings );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( sec_settings != NULL, "expected non-NULL sec_settings.\n" );
        if (sec_settings) INetworkSecuritySettings_Release( sec_settings );

        hr = IConnectionProfile_GetLocalUsage( connection_profile, dt_start, dt_end, &local_usage );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( local_usage != NULL, "expected non-NULL local_usage.\n" );
        if (local_usage) IDataUsage_Release( local_usage );
    }

    hr = INetworkInformationStatics_GetConnectionProfiles( network_information_statics, &profiles );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    if (profiles)
    {
        IConnectionProfile *profile = NULL;
        hr = IVectorView_ConnectionProfile_GetAt( profiles, 0, &profile );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        if (profile)
        {
            NetworkConnectivityLevel level = 0xdeadbeef;
            hr = IConnectionProfile_GetNetworkConnectivityLevel( profile, &level );
            ok( hr == S_OK, "got hr %#lx.\n", hr );
            ok( level == NetworkConnectivityLevel_InternetAccess, "got level %d.\n", level );
            IConnectionProfile_Release( profile );
        }
        IVectorView_ConnectionProfile_Release( profiles );
    }

    hr = IConnectionProfile_GetNetworkConnectivityLevel( connection_profile, NULL );
    ok( hr == E_POINTER, "got hr %#lx.\n", hr );
    network_connectivity_level = 0xdeadbeef;
    hr = IConnectionProfile_GetNetworkConnectivityLevel( connection_profile, &network_connectivity_level );
    ok( hr == S_OK || hr == 0x8007023e /* Internet disconnect after GetInternetConnectionProfile */, "got hr %#lx.\n", hr );
    ok( network_connectivity_level != 0xdeadbeef, "failed to get network_connectivity_level\n" );

    connectivity = 0xdeadbeef;
    hr = INetworkListManager_GetConnectivity( network_list_manager, &connectivity );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( connectivity != 0xdeadbeef, "failed to get connectivity information\n" );
    trace( "GetConnectivity: %08x\n", connectivity );

    if (connectivity == NLM_CONNECTIVITY_DISCONNECTED)
        ok( network_connectivity_level == NetworkConnectivityLevel_None ||
            network_connectivity_level == NetworkConnectivityLevel_InternetAccess, "got network_connectivity_level %d.\n", network_connectivity_level );
    else if (connectivity & ( NLM_CONNECTIVITY_IPV4_INTERNET | NLM_CONNECTIVITY_IPV6_INTERNET ))
        ok( network_connectivity_level == NetworkConnectivityLevel_InternetAccess, "got network_connectivity_level %d.\n", network_connectivity_level );
    else if (connectivity & ( NLM_CONNECTIVITY_IPV4_LOCALNETWORK | NLM_CONNECTIVITY_IPV6_LOCALNETWORK | NLM_CONNECTIVITY_IPV4_NOTRAFFIC | NLM_CONNECTIVITY_IPV6_NOTRAFFIC ))
        ok( network_connectivity_level == NetworkConnectivityLevel_LocalAccess, "got network_connectivity_level %d.\n", network_connectivity_level );
    else
        ok( network_connectivity_level == NetworkConnectivityLevel_ConstrainedInternetAccess, "got network_connectivity_level %d.\n", network_connectivity_level );

    ref = IConnectionProfile_Release( connection_profile );
    ok( ref == 0, "got ref %ld.\n", ref );
cleanup:
    INetworkListManager_Release( network_list_manager );
error:
    ref = INetworkInformationStatics_Release( network_information_statics );
    ok( ref == 2, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "got ref %ld.\n", ref );
}

/* Raw GetIids call (slot 3) for faces whose interface type is not in the
 * generated header (IConnectionCost2). */
static HRESULT flat_get_iids( void *iface, ULONG *count, IID **iids )
{
    void *vtbl = ((void ***)iface)[0];
    HRESULT (STDMETHODCALLTYPE *fn)(void *, ULONG *, IID **) = vtbl ? ((void **)vtbl)[3] : NULL;

    if (!fn) return E_NOINTERFACE;
    return fn( iface, count, iids );
}

/* The connectivity objects moved onto the flat-leading-slot kernel
 * (wine/winrt_object.h LAW 9): canonical slot-0 identity, multi-face slot
 * offsets, GetIids order and unknown-IID decline. */
static void test_flat_faces(void)
{
    static const GUID IID_IBogus =
        {0x7a91b3c2, 0x5d1e, 0x4f88, {0x9a, 0x0b, 0x3c, 0x4d, 0x5e, 0x6f, 0x70, 0x81}};
    static const WCHAR cls[] = L"Windows.Networking.Connectivity.NetworkInformation";
    IActivationFactory *factory = (void *)0xdeadbeef;
    INetworkInformationStatics *statics = NULL;
    IVectorView_HostName *hosts = NULL;
    IHostName *hostname = NULL;
    IStringable *stringable = NULL;
    IConnectionProfile *profile = NULL, *profile_from2 = NULL;
    IConnectionProfile2 *profile2 = NULL;
    IConnectionProfile3 *profile3 = NULL;
    IConnectionProfile4 *profile4 = NULL;
    IConnectionCost *cost = NULL;
    void *cost2 = NULL;
    IDataPlanStatus *plan = NULL;
    IReference_UINT64 *bps = NULL;
    UINT64 speed = 0;
    IID *iids = NULL;
    ULONG count = 0;
    HSTRING hs = NULL, name = NULL;
    const WCHAR *raw;
    void *obj;
    HRESULT hr;

    hr = WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, &hs );
    ok( hr == S_OK, "WindowsCreateString hr %#lx\n", hr );
    hr = RoGetActivationFactory( hs, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( hs );
    ok( hr == S_OK && factory && factory != (void *)0xdeadbeef,
        "RoGetActivationFactory hr %#lx factory %p\n", hr, factory );
    if (hr != S_OK || !factory) return;

    obj = (void *)0x1;
    hr = IActivationFactory_QueryInterface( factory, &IID_IUnknown, &obj );
    ok( hr == S_OK && obj == factory, "factory QI(IUnknown) hr %#lx out %p\n", hr, obj );
    if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)obj );

    obj = (void *)0x1;
    hr = IActivationFactory_QueryInterface( factory, &IID_IBogus, &obj );
    ok( hr == E_NOINTERFACE && !obj, "factory QI(bogus) hr %#lx out %p\n", hr, obj );

    hr = IActivationFactory_GetIids( factory, &count, &iids );
    ok( hr == S_OK && count == 2 && iids, "factory GetIids hr %#lx count %lu iids %p\n", hr, count, iids );
    if (hr == S_OK && iids)
    {
        ok( IsEqualGUID( &iids[0], &IID_IActivationFactory ), "factory GetIids[0] %s\n", wine_dbgstr_guid( &iids[0] ) );
        ok( IsEqualGUID( &iids[1], &IID_INetworkInformationStatics ), "factory GetIids[1] %s\n", wine_dbgstr_guid( &iids[1] ) );
        CoTaskMemFree( iids );
        iids = NULL;
    }

    hr = IActivationFactory_GetRuntimeClassName( factory, &name );
    ok( hr == S_OK && name, "factory GetRuntimeClassName hr %#lx\n", hr );
    if (name)
    {
        raw = WindowsGetStringRawBuffer( name, NULL );
        ok( raw && !lstrcmpW( raw, cls ), "factory RCN %s\n", wine_dbgstr_w( raw ) );
        WindowsDeleteString( name );
        name = NULL;
    }

    hr = IActivationFactory_QueryInterface( factory, &IID_INetworkInformationStatics, (void **)&statics );
    ok( hr == S_OK && statics, "QI(INetworkInformationStatics) hr %#lx statics %p\n", hr, statics );
    if (hr != S_OK || !statics) goto done;

    obj = (void *)0x1;
    hr = INetworkInformationStatics_QueryInterface( statics, &IID_IUnknown, &obj );
    ok( hr == S_OK && obj == factory, "statics QI(IUnknown) hr %#lx out %p factory %p\n", hr, obj, factory );
    if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)obj );

    hr = INetworkInformationStatics_GetIids( statics, &count, &iids );
    ok( hr == S_OK && count == 2 && iids, "statics GetIids hr %#lx count %lu\n", hr, count );
    if (hr == S_OK && iids)
    {
        ok( IsEqualGUID( &iids[0], &IID_IActivationFactory ) &&
            IsEqualGUID( &iids[1], &IID_INetworkInformationStatics ), "statics GetIids mismatch\n" );
        CoTaskMemFree( iids );
        iids = NULL;
    }

    /* Hostnames view + HostName multi-face slots */
    hr = INetworkInformationStatics_GetHostNames( statics, &hosts );
    ok( hr == S_OK && hosts, "GetHostNames hr %#lx hosts %p\n", hr, hosts );
    if (hr == S_OK && hosts)
    {
        obj = (void *)0x1;
        hr = IVectorView_HostName_QueryInterface( hosts, &IID_IUnknown, &obj );
        ok( hr == S_OK && obj == hosts, "hosts QI(IUnknown) hr %#lx out %p\n", hr, obj );
        if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)obj );
        obj = (void *)0x1;
        hr = IVectorView_HostName_QueryInterface( hosts, &IID_IBogus, &obj );
        ok( hr == E_NOINTERFACE && !obj, "hosts QI(bogus) hr %#lx out %p\n", hr, obj );
        hr = IVectorView_HostName_GetIids( hosts, &count, &iids );
        ok( hr == S_OK && count == 1 && iids &&
            IsEqualGUID( &iids[0], &IID_IVectorView_HostName ), "hosts GetIids hr %#lx count %lu\n", hr, count );
        if (iids) { CoTaskMemFree( iids ); iids = NULL; }

        hr = IVectorView_HostName_GetAt( hosts, 0, &hostname );
        ok( hr == S_OK && hostname, "GetAt(0) hr %#lx hostname %p\n", hr, hostname );
        if (hr == S_OK && hostname)
        {
            obj = (void *)0x1;
            hr = IHostName_QueryInterface( hostname, &IID_IUnknown, &obj );
            ok( hr == S_OK && obj == hostname, "hostname QI(IUnknown) hr %#lx out %p\n", hr, obj );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)obj );

            hr = IHostName_QueryInterface( hostname, &IID_IStringable, (void **)&stringable );
            ok( hr == S_OK && stringable && (void *)stringable != (void *)hostname,
                "hostname QI(IStringable) hr %#lx stringable %p\n", hr, stringable );
            if (hr == S_OK && stringable)
            {
                obj = (void *)0x1;
                hr = IStringable_QueryInterface( stringable, &IID_IUnknown, &obj );
                ok( hr == S_OK && obj == hostname, "stringable QI(IUnknown) hr %#lx out %p want %p\n",
                    hr, obj, hostname );
                if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)obj );

                hr = IStringable_GetIids( stringable, &count, &iids );
                ok( hr == S_OK && count == 2 && iids &&
                    IsEqualGUID( &iids[0], &IID_IHostName ) &&
                    IsEqualGUID( &iids[1], &IID_IStringable ),
                    "stringable GetIids hr %#lx count %lu\n", hr, count );
                if (iids) { CoTaskMemFree( iids ); iids = NULL; }
                IStringable_Release( stringable );
                stringable = NULL;
            }

            hr = IHostName_QueryInterface( hostname, &IID_IBogus, &obj );
            ok( hr == E_NOINTERFACE && !obj, "hostname QI(bogus) hr %#lx out %p\n", hr, obj );

            hr = IHostName_GetRuntimeClassName( hostname, &name );
            ok( hr == S_OK && name, "hostname GetRuntimeClassName hr %#lx\n", hr );
            if (name)
            {
                raw = WindowsGetStringRawBuffer( name, NULL );
                ok( raw && !lstrcmpW( raw, L"Windows.Networking.HostName" ),
                    "hostname RCN %s\n", wine_dbgstr_w( raw ) );
                WindowsDeleteString( name );
                name = NULL;
            }
            IHostName_Release( hostname );
            hostname = NULL;
        }
        IVectorView_HostName_Release( hosts );
        hosts = NULL;
    }

    /* ConnectionProfile four-face slot table and canonical identity */
    hr = INetworkInformationStatics_GetInternetConnectionProfile( statics, &profile );
    ok( hr == S_OK || broken( hr == 0x8007023e ), "GetInternetConnectionProfile hr %#lx profile %p\n",
        hr, profile );
    if (profile)
    {
        obj = (void *)0x1;
        hr = IConnectionProfile_QueryInterface( profile, &IID_IUnknown, &obj );
        ok( hr == S_OK && obj == profile, "profile QI(IUnknown) hr %#lx out %p\n", hr, obj );
        if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)obj );

        hr = IConnectionProfile_QueryInterface( profile, &IID_IConnectionProfile2, (void **)&profile2 );
        ok( hr == S_OK && profile2 && (void *)profile2 != (void *)profile,
            "profile QI2 hr %#lx profile2 %p\n", hr, profile2 );
        if (profile2)
        {
            obj = (void *)0x1;
            hr = IConnectionProfile2_QueryInterface( profile2, &IID_IUnknown, &obj );
            ok( hr == S_OK && obj == profile, "profile2 QI(IUnknown) hr %#lx out %p want %p\n",
                hr, obj, profile );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)obj );

            hr = IConnectionProfile2_QueryInterface( profile2, &IID_IConnectionProfile, (void **)&profile_from2 );
            ok( hr == S_OK && profile_from2 == profile, "profile2 QI(profile) hr %#lx out %p\n",
                hr, profile_from2 );
            if (profile_from2) IConnectionProfile_Release( profile_from2 );
            profile_from2 = NULL;

            hr = IConnectionProfile2_GetIids( profile2, &count, &iids );
            ok( hr == S_OK && count == 4 && iids &&
                IsEqualGUID( &iids[0], &IID_IConnectionProfile ) &&
                IsEqualGUID( &iids[1], &IID_IConnectionProfile2 ) &&
                IsEqualGUID( &iids[2], &IID_IConnectionProfile3 ) &&
                IsEqualGUID( &iids[3], &IID_IConnectionProfile4 ),
                "profile2 GetIids hr %#lx count %lu\n", hr, count );
            if (iids) { CoTaskMemFree( iids ); iids = NULL; }
            IConnectionProfile2_Release( profile2 );
            profile2 = NULL;
        }

        hr = IConnectionProfile_QueryInterface( profile, &IID_IConnectionProfile3, (void **)&profile3 );
        ok( hr == S_OK && profile3 && (void *)profile3 != (void *)profile,
            "profile QI3 hr %#lx profile3 %p\n", hr, profile3 );
        if (profile3) IConnectionProfile3_Release( profile3 );
        profile3 = NULL;

        hr = IConnectionProfile_QueryInterface( profile, &IID_IConnectionProfile4, (void **)&profile4 );
        ok( hr == S_OK && profile4, "profile QI4 hr %#lx profile4 %p\n", hr, profile4 );
        if (profile4) IConnectionProfile4_Release( profile4 );
        profile4 = NULL;

        hr = IConnectionProfile_GetIids( profile, &count, &iids );
        ok( hr == S_OK && count == 4 && iids, "profile GetIids hr %#lx count %lu\n", hr, count );
        if (iids) { CoTaskMemFree( iids ); iids = NULL; }

        hr = IConnectionProfile_GetRuntimeClassName( profile, &name );
        ok( hr == S_OK && name, "profile GetRuntimeClassName hr %#lx\n", hr );
        if (name)
        {
            raw = WindowsGetStringRawBuffer( name, NULL );
            ok( raw && !lstrcmpW( raw, L"Windows.Networking.Connectivity.ConnectionProfile" ),
                "profile RCN %s\n", wine_dbgstr_w( raw ) );
            WindowsDeleteString( name );
            name = NULL;
        }

        /* ConnectionCost two-face slots */
        hr = IConnectionProfile_GetConnectionCost( profile, &cost );
        ok( hr == S_OK && cost, "GetConnectionCost hr %#lx cost %p\n", hr, cost );
        if (hr == S_OK && cost)
        {
            hr = IConnectionCost_QueryInterface( cost, &IID_IConnectionCost2, &cost2 );
            ok( hr == S_OK && cost2 && cost2 != (void *)cost,
                "cost QI2 hr %#lx cost2 %p\n", hr, cost2 );
            if (hr == S_OK && cost2)
            {
                obj = (void *)0x1;
                hr = IUnknown_QueryInterface( (IUnknown *)cost2, &IID_IUnknown, &obj );
                ok( hr == S_OK && obj == cost, "cost2 QI(IUnknown) hr %#lx out %p\n", hr, obj );
                if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)obj );

                hr = flat_get_iids( cost2, &count, &iids );
                ok( hr == S_OK && count == 2 && iids &&
                    IsEqualGUID( &iids[0], &IID_IConnectionCost ) &&
                    IsEqualGUID( &iids[1], &IID_IConnectionCost2 ),
                    "cost2 GetIids hr %#lx count %lu\n", hr, count );
                if (iids) { CoTaskMemFree( iids ); iids = NULL; }
                IUnknown_Release( (IUnknown *)cost2 );
                cost2 = NULL;
            }
            IConnectionCost_Release( cost );
            cost = NULL;
        }

        /* IReference_UINT64 single-face flat slot */
        hr = IConnectionProfile_GetDataPlanStatus( profile, &plan );
        ok( hr == S_OK && plan, "GetDataPlanStatus hr %#lx plan %p\n", hr, plan );
        if (hr == S_OK && plan)
        {
            hr = IDataPlanStatus_get_InboundBitsPerSecond( plan, &bps );
            ok( hr == S_OK && bps, "InboundBitsPerSecond hr %#lx bps %p\n", hr, bps );
            if (hr == S_OK && bps)
            {
                obj = (void *)0x1;
                hr = IReference_UINT64_QueryInterface( bps, &IID_IUnknown, &obj );
                ok( hr == S_OK && obj == bps, "bps QI(IUnknown) hr %#lx out %p\n", hr, obj );
                if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)obj );

                hr = IReference_UINT64_GetIids( bps, &count, &iids );
                ok( hr == S_OK && count == 1 && iids &&
                    IsEqualGUID( &iids[0], &IID_IReference_UINT64 ),
                    "bps GetIids hr %#lx count %lu\n", hr, count );
                if (iids) { CoTaskMemFree( iids ); iids = NULL; }

                hr = IReference_UINT64_get_Value( bps, &speed );
                ok( hr == S_OK && speed > 0, "bps get_Value hr %#lx speed %I64u\n", hr, speed );
                IReference_UINT64_Release( bps );
                bps = NULL;
            }
            IDataPlanStatus_Release( plan );
            plan = NULL;
        }
        IConnectionProfile_Release( profile );
        profile = NULL;
    }

    INetworkInformationStatics_Release( statics );
    statics = NULL;
done:
    IActivationFactory_Release( factory );
}

START_TEST(connectivity)
{
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    test_NetworkInformationStatics();
    test_flat_faces();

    RoUninitialize();
}
