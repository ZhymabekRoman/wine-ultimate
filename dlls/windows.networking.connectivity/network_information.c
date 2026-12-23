/* WinRT Windows.Networking.Connectivity.NetworkInformation Implementation
 *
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

#include <string.h>
#include <stdio.h>

#include "private.h"
#include "initguid.h"
#include "netlistmgr.h"
#include "objbase.h"
#include "iphlpapi.h"

WINE_DEFAULT_DEBUG_CHANNEL(connectivity);

DEFINE_GUID( IID_IConnectionCost2, 0x8e113a05, 0xe109, 0x4549, 0xbb, 0x25, 0x5e, 0x0d, 0xb6, 0x91, 0xcb, 0x05 );
DEFINE_GUID( IID_IConnectionProfile3, 0x57da83ad, 0xb584, 0x4252, 0x82, 0xab, 0x26, 0xe7, 0x65, 0x80, 0x75, 0xd6 );
DEFINE_GUID( IID_IConnectionProfile4, 0x7a2d42cd, 0x81e0, 0x4ae3, 0xab, 0x32, 0xef, 0xf4, 0xb3, 0x9e, 0x32, 0x24 );

static const GUID dummy_adapter_id = {0x11111111, 0x2222, 0x3333, {0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb}};

/* Wine's ipifcons.h stops at the classic MIB_IF_TYPE_* list. */
#ifndef IF_TYPE_IEEE802_11
#define IF_TYPE_IEEE802_11 71
#endif
#ifndef IF_TYPE_GSM
#define IF_TYPE_GSM 23
#endif

/* How often the NetworkStatusChanged worker re-reads the interface table. */
static const ULONG network_status_poll_interval = 2000;

/*
 * Adapter snapshot: the iphlpapi view of the interface that carries traffic.
 *
 * GetAdaptersInfo enumerates the interfaces and gives the adapter GUID
 * (AdapterName), the driver description and the IPv4 binding; it does not
 * fill in link state, so GetIfEntry turns the interface index into the
 * operational status, IANA type and link speed. The snapshot backs the
 * ConnectionProfile, NetworkAdapter and Wlan/Wwan details objects, and is
 * the state the NetworkStatusChanged worker polls for changes.
 */
struct adapter_snapshot
{
    GUID guid;            /* adapter GUID from IP_ADAPTER_INFO.AdapterName */
    ULONG index;          /* interface index fed back into GetIfEntry */
    ULONG iana_type;      /* MIB_IFROW.dwType, falls back to IP_ADAPTER_INFO.Type */
    ULONG64 speed;        /* link speed in bits per second, 0 when unknown */
    BOOL connected;       /* GetIfEntry reports the interface as operational */
    BOOL wlan;            /* IF_TYPE_IEEE802_11 */
    BOOL wwan;            /* IF_TYPE_GSM */
    WCHAR *name;          /* adapter description, used as profile name and SSID */
};

static void adapter_snapshot_reset( struct adapter_snapshot *snapshot )
{
    free( snapshot->name );
    memset( snapshot, 0, sizeof(*snapshot) );
}

static void adapter_snapshot_copy( const struct adapter_snapshot *src, struct adapter_snapshot *dst )
{
    *dst = *src;
    dst->name = src->name ? wcsdup( src->name ) : NULL;
}

static BOOL ip_addr_string_is_set( const IP_ADDR_STRING *s )
{
    return s && s->IpAddress.String[0] && strcmp( s->IpAddress.String, "0.0.0.0" );
}

static void guid_from_adapter_name( const char *name, GUID *guid )
{
    unsigned int low, mid, high, a, b, bytes[6];

    memset( guid, 0, sizeof(*guid) );
    if (sscanf( name, "%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                &low, &mid, &high, &a, &b,
                &bytes[0], &bytes[1], &bytes[2], &bytes[3], &bytes[4], &bytes[5] ) != 11 )
        return;

    guid->Data1 = low;
    guid->Data2 = mid;
    guid->Data3 = high;
    guid->Data4[0] = a;
    guid->Data4[1] = b;
    guid->Data4[2] = bytes[0];
    guid->Data4[3] = bytes[1];
    guid->Data4[4] = bytes[2];
    guid->Data4[5] = bytes[3];
    guid->Data4[6] = bytes[4];
    guid->Data4[7] = bytes[5];
}

static WCHAR *strdup_ansi_as_wchar( const char *str )
{
    WCHAR *ret;
    int len;

    if (!str || !str[0]) return NULL;
    if (!(len = MultiByteToWideChar( CP_ACP, 0, str, -1, NULL, 0 ))) return NULL;
    if (!(ret = calloc( len, sizeof(*ret) ))) return NULL;
    MultiByteToWideChar( CP_ACP, 0, str, -1, ret, len );
    return ret;
}

static IP_ADAPTER_INFO *get_adapters_info( void )
{
    ULONG size = 2048;
    IP_ADAPTER_INFO *info;
    unsigned int i;

    for (i = 0; i < 3; i++)
    {
        /* The ERROR_BUFFER_OVERFLOW pass is how the caller learns the size. */
        if (!(info = calloc( 1, size ))) return NULL;
        if (GetAdaptersInfo( info, &size ) == ERROR_SUCCESS) return info;
        free( info );
        if (!size) size = 2048;
    }
    return NULL;
}

static BOOL adapter_is_connected( const IP_ADAPTER_INFO *adapter, const MIB_IFROW *row )
{
    if (row->dwOperStatus)
        return row->dwOperStatus == MIB_IF_OPER_STATUS_OPERATIONAL || row->dwOperStatus == MIB_IF_OPER_STATUS_CONNECTED;

    /* Some interfaces report no operational status; an address means it is up. */
    return ip_addr_string_is_set( &adapter->IpAddressList );
}

static unsigned int adapter_score( const IP_ADAPTER_INFO *adapter, const MIB_IFROW *row )
{
    unsigned int score = 0;

    if (adapter_is_connected( adapter, row )) score += 8;
    if (ip_addr_string_is_set( &adapter->GatewayList )) score += 4; /* has a default route */
    if (ip_addr_string_is_set( &adapter->IpAddressList )) score += 2;
    switch (adapter->Type)
    {
        case MIB_IF_TYPE_ETHERNET:
        case IF_TYPE_IEEE802_11:
        case IF_TYPE_GSM:
            score += 3;
            break;
        default:
            score += 1;
            break;
    }
    return score;
}

static BOOL get_adapter_snapshot( struct adapter_snapshot *snapshot )
{
    IP_ADAPTER_INFO *first, *adapter;
    unsigned int best_score = 0;
    BOOL found = FALSE;

    adapter_snapshot_reset( snapshot );
    if (!(first = get_adapters_info() )) return FALSE;

    for (adapter = first; adapter; adapter = adapter->Next)
    {
        struct adapter_snapshot candidate;
        MIB_IFROW row;

        memset( &row, 0, sizeof(row) );
        row.dwIndex = adapter->Index;
        if (GetIfEntry( &row ) != NO_ERROR) continue;

        memset( &candidate, 0, sizeof(candidate) );
        guid_from_adapter_name( adapter->AdapterName, &candidate.guid );
        candidate.index = adapter->Index;
        candidate.iana_type = row.dwType ? row.dwType : adapter->Type;
        candidate.speed = row.dwSpeed;
        candidate.connected = adapter_is_connected( adapter, &row );
        candidate.wlan = candidate.iana_type == IF_TYPE_IEEE802_11;
        candidate.wwan = candidate.iana_type == IF_TYPE_GSM;
        candidate.name = strdup_ansi_as_wchar( adapter->Description );

        if (found && adapter_score( adapter, &row ) < best_score)
        {
            free( candidate.name );
            continue;
        }

        adapter_snapshot_reset( snapshot );
        *snapshot = candidate;
        best_score = adapter_score( adapter, &row );
        found = TRUE;
    }

    free( first );
    return found;
}

/*
 * NetworkStatusChanged registry, modelled on the package_catalog event
 * registry in dlls/appxdeploymentclient/package.c: every add_ records
 * (handler, token), keeps the handler alive and hands back the token the
 * caller passes to remove_; remove_ of an unknown token is E_INVALIDARG.
 * A worker thread polls the adapter snapshot every 2 s and invokes the
 * handlers with the NetworkInformation statics face as sender when the
 * connectivity state flips.
 */
struct network_status_event
{
    INetworkStatusChangedEventHandler *handler;
    LONG64 token;
};

#define NETWORK_STATUS_EVENT_MAX 32

static struct network_status_event network_status_events[NETWORK_STATUS_EVENT_MAX];
static ULONG network_status_event_count;
static LONG64 network_status_token;
static HANDLE network_status_thread;
static DWORD network_status_tid;
static HANDLE network_status_stop_event;
static ULONG64 network_status_last_key = ~(ULONG64)0;

static CRITICAL_SECTION network_status_cs;
static CRITICAL_SECTION_DEBUG network_status_cs_debug =
{
    0, 0, &network_status_cs,
    { &network_status_cs_debug.ProcessLocksList, &network_status_cs_debug.ProcessLocksList },
      0, 0, { (DWORD_PTR)(__FILE__ ": network_status_cs") }
};
static CRITICAL_SECTION network_status_cs = { &network_status_cs_debug, -1, 0, 0, 0, 0 };

static ULONG64 adapter_snapshot_key( const struct adapter_snapshot *snapshot )
{
    ULONG64 key = 1;

    if (!snapshot->connected) return 0;
    key = ((ULONG64)snapshot->iana_type << 24) ^ ((ULONG64)snapshot->index << 4) ^ 1;
    if (snapshot->wlan) key |= 2;
    if (snapshot->wwan) key |= 4;
    return key;
}

static void network_status_fire( void )
{
    INetworkStatusChangedEventHandler **handlers;
    ULONG i, count;

    EnterCriticalSection( &network_status_cs );
    count = network_status_event_count;
    if (!count || !(handlers = calloc( count, sizeof(*handlers) )))
    {
        LeaveCriticalSection( &network_status_cs );
        return;
    }
    for (i = 0; i < count; i++)
    {
        handlers[i] = network_status_events[i].handler;
        IUnknown_AddRef( handlers[i] );
    }
    LeaveCriticalSection( &network_status_cs );

    for (i = 0; i < count; i++)
    {
        TRACE( "signalling handler %p.\n", handlers[i] );
        /* WinRT NetworkStatusChanged delivers sender as NULL to avoid ComWrappers RCW faults */
        INetworkStatusChangedEventHandler_Invoke( handlers[i], NULL );
        IUnknown_Release( handlers[i] );
    }
    free( handlers );
}

static void WINAPI network_status_worker( void *arg )
{
    struct adapter_snapshot snapshot;

    CoInitializeEx( NULL, COINIT_MULTITHREADED );
    memset( &snapshot, 0, sizeof(snapshot) );
    while (WaitForSingleObject( network_status_stop_event, network_status_poll_interval ) == WAIT_TIMEOUT)
    {
        ULONG64 key;

        if (get_adapter_snapshot( &snapshot )) key = adapter_snapshot_key( &snapshot );
        else key = 0;

        if (key != network_status_last_key)
        {
            TRACE( "connectivity state %#I64x -> %#I64x\n", network_status_last_key, key );
            network_status_last_key = key;
            network_status_fire();
        }
        adapter_snapshot_reset( &snapshot );
    }
    CoUninitialize();
}

void network_status_init( void )
{
    EnterCriticalSection( &network_status_cs );
    if (!network_status_stop_event)
        network_status_stop_event = CreateEventW( NULL, TRUE, FALSE, NULL );
    LeaveCriticalSection( &network_status_cs );
}

void network_status_shutdown( BOOL process_termination )
{
    HANDLE thread = NULL, stop_event = NULL;
    DWORD tid = 0;

    if (process_termination)
    {
        if (network_status_stop_event) SetEvent( network_status_stop_event );
        return;
    }

    EnterCriticalSection( &network_status_cs );
    if (network_status_stop_event) SetEvent( network_status_stop_event );
    thread = network_status_thread;
    tid = network_status_tid;
    network_status_thread = NULL;
    network_status_tid = 0;
    stop_event = network_status_stop_event;
    network_status_stop_event = NULL;
    LeaveCriticalSection( &network_status_cs );

    if (thread)
    {
        if (GetCurrentThreadId() != tid)
            WaitForSingleObject( thread, 5000 );
        CloseHandle( thread );
    }
    if (stop_event) CloseHandle( stop_event );
}

static HRESULT network_status_add_event( INetworkStatusChangedEventHandler *handler, EventRegistrationToken *token )
{
    HRESULT hr = S_OK;

    EnterCriticalSection( &network_status_cs );
    if (network_status_event_count == ARRAY_SIZE( network_status_events )) hr = E_OUTOFMEMORY;
    else
    {
        IUnknown_AddRef( handler );
        network_status_events[network_status_event_count].handler = handler;
        network_status_events[network_status_event_count].token = InterlockedIncrement64( &network_status_token );
        token->value = network_status_events[network_status_event_count].token;
        network_status_event_count++;

        if (!network_status_thread)
        {
            struct adapter_snapshot snapshot;
            memset( &snapshot, 0, sizeof(snapshot) );
            if (get_adapter_snapshot( &snapshot ))
                network_status_last_key = adapter_snapshot_key( &snapshot );
            else
                network_status_last_key = 0;
            adapter_snapshot_reset( &snapshot );

            if (!network_status_stop_event)
                network_status_stop_event = CreateEventW( NULL, TRUE, FALSE, NULL );
            else
                ResetEvent( network_status_stop_event );

            if (!network_status_stop_event ||
                !(network_status_thread = CreateThread( NULL, 0, (LPTHREAD_START_ROUTINE)network_status_worker,
                                                        NULL, 0, &network_status_tid )))
                hr = E_FAIL;
        }
    }
    LeaveCriticalSection( &network_status_cs );
    return hr;
}

static HRESULT network_status_remove_event( EventRegistrationToken token )
{
    HRESULT hr = E_INVALIDARG;
    HANDLE thread = NULL;
    DWORD tid = 0;
    ULONG i;

    EnterCriticalSection( &network_status_cs );
    for (i = 0; i < network_status_event_count; i++)
    {
        if (network_status_events[i].token != token.value) continue;
        IUnknown_Release( network_status_events[i].handler );
        network_status_events[i] = network_status_events[network_status_event_count - 1];
        network_status_event_count--;
        if (!network_status_event_count && network_status_thread)
        {
            if (network_status_stop_event) SetEvent( network_status_stop_event );
            thread = network_status_thread;
            tid = network_status_tid;
            network_status_thread = NULL;
            network_status_tid = 0;
        }
        hr = S_OK;
        break;
    }
    LeaveCriticalSection( &network_status_cs );

    if (thread)
    {
        if (GetCurrentThreadId() != tid)
            WaitForSingleObject( thread, 5000 );
        CloseHandle( thread );
    }
    return hr;
}

static const struct winrt_type reference_byte_type;

struct reference_byte
{
    IReference_BYTE IReference_BYTE_iface;
    struct winrt_obj core;
    BYTE value;
};

static void WINAPI reference_byte_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct reference_byte, core ) );
}

static inline struct reference_byte *impl_from_IReference_BYTE( IReference_BYTE *iface )
{
    return CONTAINING_RECORD( iface, struct reference_byte, IReference_BYTE_iface );
}

static HRESULT WINAPI reference_byte_QueryInterface( IReference_BYTE *iface, REFIID iid, void **out )
{
    struct reference_byte *impl = impl_from_IReference_BYTE( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI reference_byte_AddRef( IReference_BYTE *iface )
{
    struct reference_byte *impl = impl_from_IReference_BYTE( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI reference_byte_Release( IReference_BYTE *iface )
{
    struct reference_byte *impl = impl_from_IReference_BYTE( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI reference_byte_GetIids( IReference_BYTE *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &reference_byte_type, iid_count, iids );
}

static HRESULT WINAPI reference_byte_GetRuntimeClassName( IReference_BYTE *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.Foundation.IReference`1<UInt8>";
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, class_name );
}

static HRESULT WINAPI reference_byte_GetTrustLevel( IReference_BYTE *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI reference_byte_get_Value( IReference_BYTE *iface, BYTE *value )
{
    struct reference_byte *impl = impl_from_IReference_BYTE( iface );
    if (!value) return E_POINTER;
    *value = impl->value;
    return S_OK;
}

static const struct IReference_BYTEVtbl reference_byte_vtbl =
{
    reference_byte_QueryInterface,
    reference_byte_AddRef,
    reference_byte_Release,
    reference_byte_GetIids,
    reference_byte_GetRuntimeClassName,
    reference_byte_GetTrustLevel,
    reference_byte_get_Value,
};

static const struct winrt_flat_face_entry reference_byte_faces[] =
{
    { &IID_IReference_BYTE, offsetof( struct reference_byte, IReference_BYTE_iface ) },
};
static const struct winrt_type reference_byte_type =
{
    "Windows.Foundation.IReference`1<UInt8>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, reference_byte_destroy, NULL, 0,
    reference_byte_faces, ARRAY_SIZE( reference_byte_faces ),
};

static HRESULT reference_byte_create( BYTE value, IReference_BYTE **out )
{
    struct reference_byte *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IReference_BYTE_iface.lpVtbl = &reference_byte_vtbl;
    winrt_obj_init_flat( &impl->core, &reference_byte_type, &impl->IReference_BYTE_iface );
    impl->value = value;
    *out = &impl->IReference_BYTE_iface;
    return S_OK;
}

static const struct winrt_type reference_uint32_type;

struct reference_uint32
{
    IReference_UINT32 IReference_UINT32_iface;
    struct winrt_obj core;
    UINT32 value;
};

static void WINAPI reference_uint32_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct reference_uint32, core ) );
}

static inline struct reference_uint32 *impl_from_IReference_UINT32( IReference_UINT32 *iface )
{
    return CONTAINING_RECORD( iface, struct reference_uint32, IReference_UINT32_iface );
}

static HRESULT WINAPI reference_uint32_QueryInterface( IReference_UINT32 *iface, REFIID iid, void **out )
{
    struct reference_uint32 *impl = impl_from_IReference_UINT32( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI reference_uint32_AddRef( IReference_UINT32 *iface )
{
    struct reference_uint32 *impl = impl_from_IReference_UINT32( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI reference_uint32_Release( IReference_UINT32 *iface )
{
    struct reference_uint32 *impl = impl_from_IReference_UINT32( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI reference_uint32_GetIids( IReference_UINT32 *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &reference_uint32_type, iid_count, iids );
}

static HRESULT WINAPI reference_uint32_GetRuntimeClassName( IReference_UINT32 *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.Foundation.IReference`1<UInt32>";
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, class_name );
}

static HRESULT WINAPI reference_uint32_GetTrustLevel( IReference_UINT32 *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI reference_uint32_get_Value( IReference_UINT32 *iface, UINT32 *value )
{
    struct reference_uint32 *impl = impl_from_IReference_UINT32( iface );
    if (!value) return E_POINTER;
    *value = impl->value;
    return S_OK;
}

static const struct IReference_UINT32Vtbl reference_uint32_vtbl =
{
    reference_uint32_QueryInterface,
    reference_uint32_AddRef,
    reference_uint32_Release,
    reference_uint32_GetIids,
    reference_uint32_GetRuntimeClassName,
    reference_uint32_GetTrustLevel,
    reference_uint32_get_Value,
};

static const struct winrt_flat_face_entry reference_uint32_faces[] =
{
    { &IID_IReference_UINT32, offsetof( struct reference_uint32, IReference_UINT32_iface ) },
};
static const struct winrt_type reference_uint32_type =
{
    "Windows.Foundation.IReference`1<UInt32>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, reference_uint32_destroy, NULL, 0,
    reference_uint32_faces, ARRAY_SIZE( reference_uint32_faces ),
};

static HRESULT reference_uint32_create( UINT32 value, IReference_UINT32 **out )
{
    struct reference_uint32 *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IReference_UINT32_iface.lpVtbl = &reference_uint32_vtbl;
    winrt_obj_init_flat( &impl->core, &reference_uint32_type, &impl->IReference_UINT32_iface );
    impl->value = value;
    *out = &impl->IReference_UINT32_iface;
    return S_OK;
}

static const struct winrt_type reference_uint64_type;

struct reference_uint64
{
    IReference_UINT64 IReference_UINT64_iface;
    struct winrt_obj core;
    UINT64 value;
};

static void WINAPI reference_uint64_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct reference_uint64, core ) );
}

static inline struct reference_uint64 *impl_from_IReference_UINT64( IReference_UINT64 *iface )
{
    return CONTAINING_RECORD( iface, struct reference_uint64, IReference_UINT64_iface );
}

static HRESULT WINAPI reference_uint64_QueryInterface( IReference_UINT64 *iface, REFIID iid, void **out )
{
    struct reference_uint64 *impl = impl_from_IReference_UINT64( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI reference_uint64_AddRef( IReference_UINT64 *iface )
{
    struct reference_uint64 *impl = impl_from_IReference_UINT64( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI reference_uint64_Release( IReference_UINT64 *iface )
{
    struct reference_uint64 *impl = impl_from_IReference_UINT64( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI reference_uint64_GetIids( IReference_UINT64 *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &reference_uint64_type, iid_count, iids );
}

static HRESULT WINAPI reference_uint64_GetRuntimeClassName( IReference_UINT64 *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.Foundation.IReference`1<UInt64>";
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, class_name );
}

static HRESULT WINAPI reference_uint64_GetTrustLevel( IReference_UINT64 *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI reference_uint64_get_Value( IReference_UINT64 *iface, UINT64 *value )
{
    struct reference_uint64 *impl = impl_from_IReference_UINT64( iface );
    if (!value) return E_POINTER;
    *value = impl->value;
    return S_OK;
}

static const struct IReference_UINT64Vtbl reference_uint64_vtbl =
{
    reference_uint64_QueryInterface,
    reference_uint64_AddRef,
    reference_uint64_Release,
    reference_uint64_GetIids,
    reference_uint64_GetRuntimeClassName,
    reference_uint64_GetTrustLevel,
    reference_uint64_get_Value,
};

static const struct winrt_flat_face_entry reference_uint64_faces[] =
{
    { &IID_IReference_UINT64, offsetof( struct reference_uint64, IReference_UINT64_iface ) },
};
static const struct winrt_type reference_uint64_type =
{
    "Windows.Foundation.IReference`1<UInt64>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, reference_uint64_destroy, NULL, 0,
    reference_uint64_faces, ARRAY_SIZE( reference_uint64_faces ),
};

static HRESULT reference_uint64_create( UINT64 value, IReference_UINT64 **out )
{
    struct reference_uint64 *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IReference_UINT64_iface.lpVtbl = &reference_uint64_vtbl;
    winrt_obj_init_flat( &impl->core, &reference_uint64_type, &impl->IReference_UINT64_iface );
    impl->value = value;
    *out = &impl->IReference_UINT64_iface;
    return S_OK;
}

static const struct winrt_type reference_datetime_type;

struct reference_datetime
{
    IReference_DateTime IReference_DateTime_iface;
    struct winrt_obj core;
    DateTime value;
};

static void WINAPI reference_datetime_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct reference_datetime, core ) );
}

static inline struct reference_datetime *impl_from_IReference_DateTime( IReference_DateTime *iface )
{
    return CONTAINING_RECORD( iface, struct reference_datetime, IReference_DateTime_iface );
}

static HRESULT WINAPI reference_datetime_QueryInterface( IReference_DateTime *iface, REFIID iid, void **out )
{
    struct reference_datetime *impl = impl_from_IReference_DateTime( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI reference_datetime_AddRef( IReference_DateTime *iface )
{
    struct reference_datetime *impl = impl_from_IReference_DateTime( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI reference_datetime_Release( IReference_DateTime *iface )
{
    struct reference_datetime *impl = impl_from_IReference_DateTime( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI reference_datetime_GetIids( IReference_DateTime *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &reference_datetime_type, iid_count, iids );
}

static HRESULT WINAPI reference_datetime_GetRuntimeClassName( IReference_DateTime *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.Foundation.IReference`1<Windows.Foundation.DateTime>";
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, class_name );
}

static HRESULT WINAPI reference_datetime_GetTrustLevel( IReference_DateTime *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI reference_datetime_get_Value( IReference_DateTime *iface, DateTime *value )
{
    struct reference_datetime *impl = impl_from_IReference_DateTime( iface );
    if (!value) return E_POINTER;
    *value = impl->value;
    return S_OK;
}

static const struct IReference_DateTimeVtbl reference_datetime_vtbl =
{
    reference_datetime_QueryInterface,
    reference_datetime_AddRef,
    reference_datetime_Release,
    reference_datetime_GetIids,
    reference_datetime_GetRuntimeClassName,
    reference_datetime_GetTrustLevel,
    reference_datetime_get_Value,
};

static const struct winrt_flat_face_entry reference_datetime_faces[] =
{
    { &IID_IReference_DateTime, offsetof( struct reference_datetime, IReference_DateTime_iface ) },
};
static const struct winrt_type reference_datetime_type =
{
    "Windows.Foundation.IReference`1<Windows.Foundation.DateTime>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, reference_datetime_destroy, NULL, 0,
    reference_datetime_faces, ARRAY_SIZE( reference_datetime_faces ),
};

static HRESULT reference_datetime_create( DateTime value, IReference_DateTime **out )
{
    struct reference_datetime *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IReference_DateTime_iface.lpVtbl = &reference_datetime_vtbl;
    winrt_obj_init_flat( &impl->core, &reference_datetime_type, &impl->IReference_DateTime_iface );
    impl->value = value;
    *out = &impl->IReference_DateTime_iface;
    return S_OK;
}

static const struct winrt_type network_item_type;

struct network_item
{
    INetworkItem INetworkItem_iface;
    struct winrt_obj core;
    GUID guid;
};

static void WINAPI network_item_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct network_item, core ) );
}

static inline struct network_item *impl_from_INetworkItem( INetworkItem *iface )
{
    return CONTAINING_RECORD( iface, struct network_item, INetworkItem_iface );
}

static HRESULT WINAPI network_item_QueryInterface( INetworkItem *iface, REFIID iid, void **out )
{
    struct network_item *impl = impl_from_INetworkItem( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI network_item_AddRef( INetworkItem *iface )
{
    struct network_item *impl = impl_from_INetworkItem( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI network_item_Release( INetworkItem *iface )
{
    struct network_item *impl = impl_from_INetworkItem( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI network_item_GetIids( INetworkItem *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &network_item_type, iid_count, iids );
}

static HRESULT WINAPI network_item_GetRuntimeClassName( INetworkItem *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_NetworkItem,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_NetworkItem ),
                                class_name );
}

static HRESULT WINAPI network_item_GetTrustLevel( INetworkItem *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI network_item_get_NetworkId( INetworkItem *iface, GUID *value )
{
    struct network_item *impl = impl_from_INetworkItem( iface );
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->guid;
    return S_OK;
}

static HRESULT WINAPI network_item_GetNetworkTypes( INetworkItem *iface, NetworkTypes *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = NetworkTypes_Internet | NetworkTypes_PrivateNetwork;
    return S_OK;
}

static const struct INetworkItemVtbl network_item_vtbl =
{
    network_item_QueryInterface,
    network_item_AddRef,
    network_item_Release,
    network_item_GetIids,
    network_item_GetRuntimeClassName,
    network_item_GetTrustLevel,
    network_item_get_NetworkId,
    network_item_GetNetworkTypes,
};

static const struct winrt_flat_face_entry network_item_faces[] =
{
    { &IID_INetworkItem, offsetof( struct network_item, INetworkItem_iface ) },
};
static const struct winrt_type network_item_type =
{
    "Windows.Networking.Connectivity.NetworkItem",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, network_item_destroy, NULL, 0,
    network_item_faces, ARRAY_SIZE( network_item_faces ),
};

static HRESULT network_item_create( const struct adapter_snapshot *snapshot, INetworkItem **item )
{
    struct network_item *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->INetworkItem_iface.lpVtbl = &network_item_vtbl;
    winrt_obj_init_flat( &impl->core, &network_item_type, &impl->INetworkItem_iface );
    impl->guid = snapshot && snapshot->index ? snapshot->guid : dummy_adapter_id;
    *item = &impl->INetworkItem_iface;
    return S_OK;
}

static const struct winrt_type network_adapter_type;

struct network_adapter
{
    INetworkAdapter INetworkAdapter_iface;
    struct winrt_obj core;

    struct adapter_snapshot snapshot;
};

static void WINAPI network_adapter_destroy( struct winrt_obj *obj )
{
    struct network_adapter *impl = CONTAINING_RECORD( obj, struct network_adapter, core );

    adapter_snapshot_reset( &impl->snapshot );
    free( impl );
}

static inline struct network_adapter *impl_from_INetworkAdapter( INetworkAdapter *iface )
{
    return CONTAINING_RECORD( iface, struct network_adapter, INetworkAdapter_iface );
}

static HRESULT WINAPI network_adapter_QueryInterface( INetworkAdapter *iface, REFIID iid, void **out )
{
    struct network_adapter *impl = impl_from_INetworkAdapter( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI network_adapter_AddRef( INetworkAdapter *iface )
{
    struct network_adapter *impl = impl_from_INetworkAdapter( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI network_adapter_Release( INetworkAdapter *iface )
{
    struct network_adapter *impl = impl_from_INetworkAdapter( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI network_adapter_GetIids( INetworkAdapter *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &network_adapter_type, iid_count, iids );
}

static HRESULT WINAPI network_adapter_GetRuntimeClassName( INetworkAdapter *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_NetworkAdapter,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_NetworkAdapter ),
                                class_name );
}

static HRESULT WINAPI network_adapter_GetTrustLevel( INetworkAdapter *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI network_adapter_get_OutboundMaxBitsPerSecond( INetworkAdapter *iface, UINT64 *value )
{
    struct network_adapter *impl = impl_from_INetworkAdapter( iface );

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->snapshot.speed ? impl->snapshot.speed : 1000000000ULL;
    return S_OK;
}

static HRESULT WINAPI network_adapter_get_InboundMaxBitsPerSecond( INetworkAdapter *iface, UINT64 *value )
{
    struct network_adapter *impl = impl_from_INetworkAdapter( iface );

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->snapshot.speed ? impl->snapshot.speed : 1000000000ULL;
    return S_OK;
}

static HRESULT WINAPI network_adapter_get_IanaInterfaceType( INetworkAdapter *iface, UINT32 *value )
{
    struct network_adapter *impl = impl_from_INetworkAdapter( iface );

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->snapshot.iana_type ? impl->snapshot.iana_type : MIB_IF_TYPE_ETHERNET;
    return S_OK;
}

static HRESULT WINAPI network_adapter_get_NetworkItem( INetworkAdapter *iface, INetworkItem **value )
{
    struct network_adapter *impl = impl_from_INetworkAdapter( iface );

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return network_item_create( &impl->snapshot, value );
}

static HRESULT WINAPI network_adapter_get_NetworkAdapterId( INetworkAdapter *iface, GUID *value )
{
    struct network_adapter *impl = impl_from_INetworkAdapter( iface );

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->snapshot.index ? impl->snapshot.guid : dummy_adapter_id;
    return S_OK;
}

static HRESULT WINAPI network_adapter_GetConnectedProfileAsync( INetworkAdapter *iface,
    IAsyncOperation_ConnectionProfile **value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    if (!value) return E_POINTER;
    *value = NULL;
    return E_NOTIMPL;
}

static const struct INetworkAdapterVtbl network_adapter_vtbl =
{
    network_adapter_QueryInterface,
    network_adapter_AddRef,
    network_adapter_Release,
    network_adapter_GetIids,
    network_adapter_GetRuntimeClassName,
    network_adapter_GetTrustLevel,
    network_adapter_get_OutboundMaxBitsPerSecond,
    network_adapter_get_InboundMaxBitsPerSecond,
    network_adapter_get_IanaInterfaceType,
    network_adapter_get_NetworkItem,
    network_adapter_get_NetworkAdapterId,
    network_adapter_GetConnectedProfileAsync,
};

static const struct winrt_flat_face_entry network_adapter_faces[] =
{
    { &IID_INetworkAdapter, offsetof( struct network_adapter, INetworkAdapter_iface ) },
};
static const struct winrt_type network_adapter_type =
{
    "Windows.Networking.Connectivity.NetworkAdapter",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, network_adapter_destroy, NULL, 0,
    network_adapter_faces, ARRAY_SIZE( network_adapter_faces ),
};

static HRESULT network_adapter_create_snapshot( const struct adapter_snapshot *snapshot, INetworkAdapter **adapter )
{
    struct network_adapter *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->INetworkAdapter_iface.lpVtbl = &network_adapter_vtbl;
    winrt_obj_init_flat( &impl->core, &network_adapter_type, &impl->INetworkAdapter_iface );
    adapter_snapshot_copy( snapshot, &impl->snapshot );
    *adapter = &impl->INetworkAdapter_iface;
    return S_OK;
}

static HRESULT network_adapter_create( INetworkAdapter **adapter )
{
    struct adapter_snapshot snapshot;
    HRESULT hr;

    memset( &snapshot, 0, sizeof(snapshot) );
    get_adapter_snapshot( &snapshot );
    hr = network_adapter_create_snapshot( &snapshot, adapter );
    adapter_snapshot_reset( &snapshot );
    return hr;
}

static const struct winrt_type ip_information_type;

struct ip_information
{
    IIPInformation IIPInformation_iface;
    struct winrt_obj core;
};

static void WINAPI ip_information_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct ip_information, core ) );
}

static inline struct ip_information *impl_from_IIPInformation( IIPInformation *iface )
{
    return CONTAINING_RECORD( iface, struct ip_information, IIPInformation_iface );
}

static HRESULT WINAPI ip_information_QueryInterface( IIPInformation *iface, REFIID iid, void **out )
{
    struct ip_information *impl = impl_from_IIPInformation( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI ip_information_AddRef( IIPInformation *iface )
{
    struct ip_information *impl = impl_from_IIPInformation( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI ip_information_Release( IIPInformation *iface )
{
    struct ip_information *impl = impl_from_IIPInformation( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI ip_information_GetIids( IIPInformation *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &ip_information_type, iid_count, iids );
}

static HRESULT WINAPI ip_information_GetRuntimeClassName( IIPInformation *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_IPInformation,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_IPInformation ),
                                class_name );
}

static HRESULT WINAPI ip_information_GetTrustLevel( IIPInformation *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI ip_information_get_NetworkAdapter( IIPInformation *iface, INetworkAdapter **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return network_adapter_create( value );
}

static HRESULT WINAPI ip_information_get_PrefixLength( IIPInformation *iface, IReference_BYTE **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return reference_byte_create( 24, value );
}

static const struct IIPInformationVtbl ip_information_vtbl =
{
    ip_information_QueryInterface,
    ip_information_AddRef,
    ip_information_Release,
    ip_information_GetIids,
    ip_information_GetRuntimeClassName,
    ip_information_GetTrustLevel,
    ip_information_get_NetworkAdapter,
    ip_information_get_PrefixLength,
};

static const struct winrt_flat_face_entry ip_information_faces[] =
{
    { &IID_IIPInformation, offsetof( struct ip_information, IIPInformation_iface ) },
};
static const struct winrt_type ip_information_type =
{
    "Windows.Networking.Connectivity.IPInformation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, ip_information_destroy, NULL, 0,
    ip_information_faces, ARRAY_SIZE( ip_information_faces ),
};

static HRESULT ip_information_create( IIPInformation **ip_info )
{
    struct ip_information *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IIPInformation_iface.lpVtbl = &ip_information_vtbl;
    winrt_obj_init_flat( &impl->core, &ip_information_type, &impl->IIPInformation_iface );
    *ip_info = &impl->IIPInformation_iface;
    return S_OK;
}

static const struct winrt_type dummy_hostname_type;

struct dummy_hostname
{
    IHostName IHostName_iface;
    IStringable IStringable_iface;
    struct winrt_obj core;
    const WCHAR *name;
    HostNameType type;
};

static void WINAPI dummy_hostname_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct dummy_hostname, core ) );
}

static inline struct dummy_hostname *impl_from_IHostName( IHostName *iface )
{
    return CONTAINING_RECORD( iface, struct dummy_hostname, IHostName_iface );
}

static inline struct dummy_hostname *impl_from_IStringable( IStringable *iface )
{
    return CONTAINING_RECORD( iface, struct dummy_hostname, IStringable_iface );
}

static HRESULT WINAPI dummy_hostname_QueryInterface( IHostName *iface, REFIID iid, void **out )
{
    struct dummy_hostname *impl = impl_from_IHostName( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI dummy_hostname_AddRef( IHostName *iface )
{
    struct dummy_hostname *impl = impl_from_IHostName( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI dummy_hostname_Release( IHostName *iface )
{
    struct dummy_hostname *impl = impl_from_IHostName( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI dummy_hostname_GetIids( IHostName *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &dummy_hostname_type, iid_count, iids );
}

static HRESULT WINAPI dummy_hostname_GetRuntimeClassName( IHostName *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_HostName,
                                wcslen( RuntimeClass_Windows_Networking_HostName ),
                                class_name );
}

static HRESULT WINAPI dummy_hostname_GetTrustLevel( IHostName *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI dummy_hostname_get_IPInformation( IHostName *iface, IIPInformation **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return ip_information_create( value );
}

static HRESULT WINAPI dummy_hostname_get_RawName( IHostName *iface, HSTRING *value )
{
    struct dummy_hostname *impl = impl_from_IHostName( iface );
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return WindowsCreateString( impl->name, wcslen( impl->name ), value );
}

static HRESULT WINAPI dummy_hostname_get_DisplayName( IHostName *iface, HSTRING *value )
{
    struct dummy_hostname *impl = impl_from_IHostName( iface );
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return WindowsCreateString( impl->name, wcslen( impl->name ), value );
}

static HRESULT WINAPI dummy_hostname_get_CanonicalName( IHostName *iface, HSTRING *value )
{
    struct dummy_hostname *impl = impl_from_IHostName( iface );
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return WindowsCreateString( impl->name, wcslen( impl->name ), value );
}

static HRESULT WINAPI dummy_hostname_get_Type( IHostName *iface, HostNameType *value )
{
    struct dummy_hostname *impl = impl_from_IHostName( iface );
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->type;
    return S_OK;
}

static HRESULT WINAPI dummy_hostname_IsEqual( IHostName *iface, IHostName *name, boolean *equal )
{
    FIXME( "iface %p, name %p, equal %p stub!\n", iface, name, equal );
    if (equal) *equal = FALSE;
    return S_OK;
}

static const struct IHostNameVtbl dummy_hostname_vtbl =
{
    dummy_hostname_QueryInterface,
    dummy_hostname_AddRef,
    dummy_hostname_Release,
    dummy_hostname_GetIids,
    dummy_hostname_GetRuntimeClassName,
    dummy_hostname_GetTrustLevel,
    dummy_hostname_get_IPInformation,
    dummy_hostname_get_RawName,
    dummy_hostname_get_DisplayName,
    dummy_hostname_get_CanonicalName,
    dummy_hostname_get_Type,
    dummy_hostname_IsEqual,
};

static const struct winrt_flat_face_entry dummy_hostname_faces[] =
{
    { &IID_IHostName, offsetof( struct dummy_hostname, IHostName_iface ) },
    { &IID_IStringable, offsetof( struct dummy_hostname, IStringable_iface ) },
};
static const struct winrt_type dummy_hostname_type =
{
    "Windows.Networking.HostName",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, dummy_hostname_destroy, NULL, 0,
    dummy_hostname_faces, ARRAY_SIZE( dummy_hostname_faces ),
};

static HRESULT WINAPI dummy_hostname_stringable_QueryInterface( IStringable *iface, REFIID iid, void **out )
{
    struct dummy_hostname *impl = impl_from_IStringable( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI dummy_hostname_stringable_AddRef( IStringable *iface )
{
    struct dummy_hostname *impl = impl_from_IStringable( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI dummy_hostname_stringable_Release( IStringable *iface )
{
    struct dummy_hostname *impl = impl_from_IStringable( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI dummy_hostname_stringable_GetIids( IStringable *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &dummy_hostname_type, iid_count, iids );
}

static HRESULT WINAPI dummy_hostname_stringable_GetRuntimeClassName( IStringable *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_HostName,
                                wcslen( RuntimeClass_Windows_Networking_HostName ),
                                class_name );
}

static HRESULT WINAPI dummy_hostname_stringable_GetTrustLevel( IStringable *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI dummy_hostname_stringable_ToString( IStringable *iface, HSTRING *value )
{
    struct dummy_hostname *impl = impl_from_IStringable( iface );
    if (!value) return E_POINTER;
    return WindowsCreateString( impl->name, wcslen( impl->name ), value );
}

static const struct IStringableVtbl dummy_hostname_stringable_vtbl =
{
    dummy_hostname_stringable_QueryInterface,
    dummy_hostname_stringable_AddRef,
    dummy_hostname_stringable_Release,
    dummy_hostname_stringable_GetIids,
    dummy_hostname_stringable_GetRuntimeClassName,
    dummy_hostname_stringable_GetTrustLevel,
    dummy_hostname_stringable_ToString,
};

static HRESULT dummy_hostname_create( const WCHAR *name, HostNameType type, IHostName **hostname )
{
    struct dummy_hostname *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IHostName_iface.lpVtbl = &dummy_hostname_vtbl;
    impl->IStringable_iface.lpVtbl = &dummy_hostname_stringable_vtbl;
    winrt_obj_init_flat( &impl->core, &dummy_hostname_type, &impl->IHostName_iface );
    impl->name = name;
    impl->type = type;
    *hostname = &impl->IHostName_iface;
    return S_OK;
}

static const struct winrt_type hostnames_view_type;

struct hostnames_view
{
    IVectorView_HostName IVectorView_HostName_iface;
    struct winrt_obj core;
};

static void WINAPI hostnames_view_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct hostnames_view, core ) );
}

static inline struct hostnames_view *impl_from_IVectorView_HostName( IVectorView_HostName *iface )
{
    return CONTAINING_RECORD( iface, struct hostnames_view, IVectorView_HostName_iface );
}

static HRESULT WINAPI hostnames_view_QueryInterface( IVectorView_HostName *iface, REFIID iid, void **out )
{
    struct hostnames_view *impl = impl_from_IVectorView_HostName( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI hostnames_view_AddRef( IVectorView_HostName *iface )
{
    struct hostnames_view *impl = impl_from_IVectorView_HostName( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI hostnames_view_Release( IVectorView_HostName *iface )
{
    struct hostnames_view *impl = impl_from_IVectorView_HostName( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI hostnames_view_GetIids( IVectorView_HostName *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &hostnames_view_type, iid_count, iids );
}

static HRESULT WINAPI hostnames_view_GetRuntimeClassName( IVectorView_HostName *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IVectorView`1<Windows.Networking.HostName>",
                                67, class_name );
}

static HRESULT WINAPI hostnames_view_GetTrustLevel( IVectorView_HostName *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI hostnames_view_GetAt( IVectorView_HostName *iface, unsigned int index, IHostName **item )
{
    TRACE( "iface %p, index %u, item %p\n", iface, index, item );
    if (!item) return E_POINTER;
    if (index == 0)
        return dummy_hostname_create( L"127.0.0.1", HostNameType_Ipv4, item );
    if (index == 1)
        return dummy_hostname_create( L"::1", HostNameType_Ipv6, item );
    *item = NULL;
    return 0x8000000b; /* E_BOUNDS */
}

static HRESULT WINAPI hostnames_view_get_Size( IVectorView_HostName *iface, unsigned int *size )
{
    TRACE( "iface %p, size %p\n", iface, size );
    if (!size) return E_POINTER;
    *size = 2;
    return S_OK;
}

static HRESULT WINAPI hostnames_view_IndexOf( IVectorView_HostName *iface, IHostName *item, unsigned int *index, boolean *found )
{
    TRACE( "iface %p, item %p, index %p, found %p\n", iface, item, index, found );
    if (found) *found = FALSE;
    if (index) *index = 0;
    return S_OK;
}

static HRESULT WINAPI hostnames_view_GetMany( IVectorView_HostName *iface, unsigned int start,
                                              unsigned int count, IHostName **items, unsigned int *actual )
{
    unsigned int fetched = 0;
    TRACE( "iface %p, start %u, count %u, items %p, actual %p\n", iface, start, count, items, actual );
    if (!actual) return E_POINTER;
    while (start + fetched < 2 && fetched < count)
    {
        if (FAILED(hostnames_view_GetAt( iface, start + fetched, &items[fetched] )))
            break;
        fetched++;
    }
    *actual = fetched;
    return S_OK;
}

static const struct IVectorView_HostNameVtbl hostnames_view_vtbl =
{
    hostnames_view_QueryInterface,
    hostnames_view_AddRef,
    hostnames_view_Release,
    hostnames_view_GetIids,
    hostnames_view_GetRuntimeClassName,
    hostnames_view_GetTrustLevel,
    hostnames_view_GetAt,
    hostnames_view_get_Size,
    hostnames_view_IndexOf,
    hostnames_view_GetMany,
};

static const struct winrt_flat_face_entry hostnames_view_faces[] =
{
    { &IID_IVectorView_HostName, offsetof( struct hostnames_view, IVectorView_HostName_iface ) },
};
static const struct winrt_type hostnames_view_type =
{
    "Windows.Foundation.Collections.IVectorView`1<Windows.Networking.HostName>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, hostnames_view_destroy, NULL, 0,
    hostnames_view_faces, ARRAY_SIZE( hostnames_view_faces ),
};

static HRESULT hostnames_view_create( IVectorView_HostName **view )
{
    struct hostnames_view *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IVectorView_HostName_iface.lpVtbl = &hostnames_view_vtbl;
    winrt_obj_init_flat( &impl->core, &hostnames_view_type, &impl->IVectorView_HostName_iface );
    *view = &impl->IVectorView_HostName_iface;
    return S_OK;
}

static const struct winrt_type connection_cost_type;

struct connection_cost
{
    IConnectionCost IConnectionCost_iface;
    IConnectionCost2 IConnectionCost2_iface;
    struct winrt_obj core;
};

static void WINAPI connection_cost_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct connection_cost, core ) );
}

static inline struct connection_cost *impl_from_IConnectionCost( IConnectionCost *iface )
{
    return CONTAINING_RECORD( iface, struct connection_cost, IConnectionCost_iface );
}

static inline struct connection_cost *impl_from_IConnectionCost2( IConnectionCost2 *iface )
{
    return CONTAINING_RECORD( iface, struct connection_cost, IConnectionCost2_iface );
}

static HRESULT WINAPI connection_cost_QueryInterface( IConnectionCost *iface, REFIID iid, void **out )
{
    struct connection_cost *impl = impl_from_IConnectionCost( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI connection_cost_AddRef( IConnectionCost *iface )
{
    struct connection_cost *impl = impl_from_IConnectionCost( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI connection_cost_Release( IConnectionCost *iface )
{
    struct connection_cost *impl = impl_from_IConnectionCost( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI connection_cost_GetIids( IConnectionCost *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &connection_cost_type, iid_count, iids );
}

static HRESULT WINAPI connection_cost_GetRuntimeClassName( IConnectionCost *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_ConnectionCost,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_ConnectionCost ),
                                class_name );
}

static HRESULT WINAPI connection_cost_GetTrustLevel( IConnectionCost *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI connection_cost_get_NetworkCostType( IConnectionCost *iface, NetworkCostType *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = NetworkCostType_Unrestricted;
    return S_OK;
}

static HRESULT WINAPI connection_cost_get_Roaming( IConnectionCost *iface, boolean *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI connection_cost_get_OverDataLimit( IConnectionCost *iface, boolean *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI connection_cost_get_ApproachingDataLimit( IConnectionCost *iface, boolean *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static const struct IConnectionCostVtbl connection_cost_vtbl =
{
    connection_cost_QueryInterface,
    connection_cost_AddRef,
    connection_cost_Release,
    connection_cost_GetIids,
    connection_cost_GetRuntimeClassName,
    connection_cost_GetTrustLevel,
    connection_cost_get_NetworkCostType,
    connection_cost_get_Roaming,
    connection_cost_get_OverDataLimit,
    connection_cost_get_ApproachingDataLimit,
};

static const struct winrt_flat_face_entry connection_cost_faces[] =
{
    { &IID_IConnectionCost, offsetof( struct connection_cost, IConnectionCost_iface ) },
    { &IID_IConnectionCost2, offsetof( struct connection_cost, IConnectionCost2_iface ) },
};
static const struct winrt_type connection_cost_type =
{
    "Windows.Networking.Connectivity.ConnectionCost",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, connection_cost_destroy, NULL, 0,
    connection_cost_faces, ARRAY_SIZE( connection_cost_faces ),
};

static HRESULT WINAPI connection_cost2_QueryInterface( IConnectionCost2 *iface, REFIID iid, void **out )
{
    struct connection_cost *impl = impl_from_IConnectionCost2( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI connection_cost2_AddRef( IConnectionCost2 *iface )
{
    struct connection_cost *impl = impl_from_IConnectionCost2( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI connection_cost2_Release( IConnectionCost2 *iface )
{
    struct connection_cost *impl = impl_from_IConnectionCost2( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI connection_cost2_GetIids( IConnectionCost2 *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &connection_cost_type, iid_count, iids );
}

static HRESULT WINAPI connection_cost2_GetRuntimeClassName( IConnectionCost2 *iface, HSTRING *class_name )
{
    struct connection_cost *impl = impl_from_IConnectionCost2( iface );
    return IConnectionCost_GetRuntimeClassName( &impl->IConnectionCost_iface, class_name );
}

static HRESULT WINAPI connection_cost2_GetTrustLevel( IConnectionCost2 *iface, TrustLevel *trust_level )
{
    struct connection_cost *impl = impl_from_IConnectionCost2( iface );
    return IConnectionCost_GetTrustLevel( &impl->IConnectionCost_iface, trust_level );
}

static HRESULT WINAPI connection_cost2_get_BackgroundDataUsageRestricted( IConnectionCost2 *iface, boolean *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static const struct IConnectionCost2Vtbl connection_cost2_vtbl =
{
    connection_cost2_QueryInterface,
    connection_cost2_AddRef,
    connection_cost2_Release,
    connection_cost2_GetIids,
    connection_cost2_GetRuntimeClassName,
    connection_cost2_GetTrustLevel,
    connection_cost2_get_BackgroundDataUsageRestricted,
};

static HRESULT connection_cost_create( IConnectionCost **cost )
{
    struct connection_cost *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IConnectionCost_iface.lpVtbl = &connection_cost_vtbl;
    impl->IConnectionCost2_iface.lpVtbl = &connection_cost2_vtbl;
    winrt_obj_init_flat( &impl->core, &connection_cost_type, &impl->IConnectionCost_iface );
    *cost = &impl->IConnectionCost_iface;
    return S_OK;
}

static const struct winrt_type data_plan_usage_type;

struct data_plan_usage
{
    IDataPlanUsage IDataPlanUsage_iface;
    struct winrt_obj core;
};

static void WINAPI data_plan_usage_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct data_plan_usage, core ) );
}

static inline struct data_plan_usage *impl_from_IDataPlanUsage( IDataPlanUsage *iface )
{
    return CONTAINING_RECORD( iface, struct data_plan_usage, IDataPlanUsage_iface );
}

static HRESULT WINAPI data_plan_usage_QueryInterface( IDataPlanUsage *iface, REFIID iid, void **out )
{
    struct data_plan_usage *impl = impl_from_IDataPlanUsage( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI data_plan_usage_AddRef( IDataPlanUsage *iface )
{
    struct data_plan_usage *impl = impl_from_IDataPlanUsage( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI data_plan_usage_Release( IDataPlanUsage *iface )
{
    struct data_plan_usage *impl = impl_from_IDataPlanUsage( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI data_plan_usage_GetIids( IDataPlanUsage *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &data_plan_usage_type, iid_count, iids );
}

static HRESULT WINAPI data_plan_usage_GetRuntimeClassName( IDataPlanUsage *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_DataPlanUsage,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_DataPlanUsage ),
                                class_name );
}

static HRESULT WINAPI data_plan_usage_GetTrustLevel( IDataPlanUsage *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI data_plan_usage_get_MegabytesUsed( IDataPlanUsage *iface, UINT32 *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = 0;
    return S_OK;
}

static HRESULT WINAPI data_plan_usage_get_LastSyncTime( IDataPlanUsage *iface, DateTime *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    value->UniversalTime = 0;
    return S_OK;
}

static const struct IDataPlanUsageVtbl data_plan_usage_vtbl =
{
    data_plan_usage_QueryInterface,
    data_plan_usage_AddRef,
    data_plan_usage_Release,
    data_plan_usage_GetIids,
    data_plan_usage_GetRuntimeClassName,
    data_plan_usage_GetTrustLevel,
    data_plan_usage_get_MegabytesUsed,
    data_plan_usage_get_LastSyncTime,
};

static const struct winrt_flat_face_entry data_plan_usage_faces[] =
{
    { &IID_IDataPlanUsage, offsetof( struct data_plan_usage, IDataPlanUsage_iface ) },
};
static const struct winrt_type data_plan_usage_type =
{
    "Windows.Networking.Connectivity.DataPlanUsage",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, data_plan_usage_destroy, NULL, 0,
    data_plan_usage_faces, ARRAY_SIZE( data_plan_usage_faces ),
};

static HRESULT data_plan_usage_create( IDataPlanUsage **usage )
{
    struct data_plan_usage *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IDataPlanUsage_iface.lpVtbl = &data_plan_usage_vtbl;
    winrt_obj_init_flat( &impl->core, &data_plan_usage_type, &impl->IDataPlanUsage_iface );
    *usage = &impl->IDataPlanUsage_iface;
    return S_OK;
}

static const struct winrt_type data_plan_status_type;

struct data_plan_status
{
    IDataPlanStatus IDataPlanStatus_iface;
    struct winrt_obj core;
    UINT64 speed;
};

static void WINAPI data_plan_status_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct data_plan_status, core ) );
}

static inline struct data_plan_status *impl_from_IDataPlanStatus( IDataPlanStatus *iface )
{
    return CONTAINING_RECORD( iface, struct data_plan_status, IDataPlanStatus_iface );
}

static HRESULT WINAPI data_plan_status_QueryInterface( IDataPlanStatus *iface, REFIID iid, void **out )
{
    struct data_plan_status *impl = impl_from_IDataPlanStatus( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI data_plan_status_AddRef( IDataPlanStatus *iface )
{
    struct data_plan_status *impl = impl_from_IDataPlanStatus( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI data_plan_status_Release( IDataPlanStatus *iface )
{
    struct data_plan_status *impl = impl_from_IDataPlanStatus( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI data_plan_status_GetIids( IDataPlanStatus *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &data_plan_status_type, iid_count, iids );
}

static HRESULT WINAPI data_plan_status_GetRuntimeClassName( IDataPlanStatus *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_DataPlanStatus,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_DataPlanStatus ),
                                class_name );
}

static HRESULT WINAPI data_plan_status_GetTrustLevel( IDataPlanStatus *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI data_plan_status_get_DataPlanUsage( IDataPlanStatus *iface, IDataPlanUsage **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return data_plan_usage_create( value );
}

static HRESULT WINAPI data_plan_status_get_DataLimitInMegabytes( IDataPlanStatus *iface, IReference_UINT32 **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return reference_uint32_create( 0, value );
}

static HRESULT WINAPI data_plan_status_get_InboundBitsPerSecond( IDataPlanStatus *iface, IReference_UINT64 **value )
{
    struct data_plan_status *impl = impl_from_IDataPlanStatus( iface );
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return reference_uint64_create( impl->speed ? impl->speed : 1000000000ULL, value );
}

static HRESULT WINAPI data_plan_status_get_OutboundBitsPerSecond( IDataPlanStatus *iface, IReference_UINT64 **value )
{
    struct data_plan_status *impl = impl_from_IDataPlanStatus( iface );
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return reference_uint64_create( impl->speed ? impl->speed : 1000000000ULL, value );
}

static HRESULT WINAPI data_plan_status_get_NextBillingCycle( IDataPlanStatus *iface, IReference_DateTime **value )
{
    DateTime dt = { 0 };
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return reference_datetime_create( dt, value );
}

static HRESULT WINAPI data_plan_status_get_MaxTransferSizeInMegabytes( IDataPlanStatus *iface, IReference_UINT32 **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return reference_uint32_create( 0, value );
}

static const struct IDataPlanStatusVtbl data_plan_status_vtbl =
{
    data_plan_status_QueryInterface,
    data_plan_status_AddRef,
    data_plan_status_Release,
    data_plan_status_GetIids,
    data_plan_status_GetRuntimeClassName,
    data_plan_status_GetTrustLevel,
    data_plan_status_get_DataPlanUsage,
    data_plan_status_get_DataLimitInMegabytes,
    data_plan_status_get_InboundBitsPerSecond,
    data_plan_status_get_OutboundBitsPerSecond,
    data_plan_status_get_NextBillingCycle,
    data_plan_status_get_MaxTransferSizeInMegabytes,
};

static const struct winrt_flat_face_entry data_plan_status_faces[] =
{
    { &IID_IDataPlanStatus, offsetof( struct data_plan_status, IDataPlanStatus_iface ) },
};
static const struct winrt_type data_plan_status_type =
{
    "Windows.Networking.Connectivity.DataPlanStatus",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, data_plan_status_destroy, NULL, 0,
    data_plan_status_faces, ARRAY_SIZE( data_plan_status_faces ),
};

static HRESULT data_plan_status_create( const struct adapter_snapshot *snapshot, IDataPlanStatus **status )
{
    struct data_plan_status *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IDataPlanStatus_iface.lpVtbl = &data_plan_status_vtbl;
    winrt_obj_init_flat( &impl->core, &data_plan_status_type, &impl->IDataPlanStatus_iface );
    impl->speed = snapshot && snapshot->speed ? snapshot->speed : 1000000000ULL;
    *status = &impl->IDataPlanStatus_iface;
    return S_OK;
}

static const struct winrt_type data_usage_type;

struct data_usage
{
    IDataUsage IDataUsage_iface;
    struct winrt_obj core;
};

static void WINAPI data_usage_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct data_usage, core ) );
}

static inline struct data_usage *impl_from_IDataUsage( IDataUsage *iface )
{
    return CONTAINING_RECORD( iface, struct data_usage, IDataUsage_iface );
}

static HRESULT WINAPI data_usage_QueryInterface( IDataUsage *iface, REFIID iid, void **out )
{
    struct data_usage *impl = impl_from_IDataUsage( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI data_usage_AddRef( IDataUsage *iface )
{
    struct data_usage *impl = impl_from_IDataUsage( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI data_usage_Release( IDataUsage *iface )
{
    struct data_usage *impl = impl_from_IDataUsage( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI data_usage_GetIids( IDataUsage *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &data_usage_type, iid_count, iids );
}

static HRESULT WINAPI data_usage_GetRuntimeClassName( IDataUsage *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_DataUsage,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_DataUsage ),
                                class_name );
}

static HRESULT WINAPI data_usage_GetTrustLevel( IDataUsage *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI data_usage_get_BytesSent( IDataUsage *iface, UINT64 *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = 0;
    return S_OK;
}

static HRESULT WINAPI data_usage_get_BytesReceived( IDataUsage *iface, UINT64 *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = 0;
    return S_OK;
}

static const struct IDataUsageVtbl data_usage_vtbl =
{
    data_usage_QueryInterface,
    data_usage_AddRef,
    data_usage_Release,
    data_usage_GetIids,
    data_usage_GetRuntimeClassName,
    data_usage_GetTrustLevel,
    data_usage_get_BytesSent,
    data_usage_get_BytesReceived,
};

static const struct winrt_flat_face_entry data_usage_faces[] =
{
    { &IID_IDataUsage, offsetof( struct data_usage, IDataUsage_iface ) },
};
static const struct winrt_type data_usage_type =
{
    "Windows.Networking.Connectivity.DataUsage",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, data_usage_destroy, NULL, 0,
    data_usage_faces, ARRAY_SIZE( data_usage_faces ),
};

static HRESULT data_usage_create( IDataUsage **usage )
{
    struct data_usage *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IDataUsage_iface.lpVtbl = &data_usage_vtbl;
    winrt_obj_init_flat( &impl->core, &data_usage_type, &impl->IDataUsage_iface );
    *usage = &impl->IDataUsage_iface;
    return S_OK;
}

static const struct winrt_type wlan_details_type;

struct wlan_details
{
    IWlanConnectionProfileDetails IWlanConnectionProfileDetails_iface;
    struct winrt_obj core;

    WCHAR *ssid;
};

static void WINAPI wlan_details_destroy( struct winrt_obj *obj )
{
    struct wlan_details *impl = CONTAINING_RECORD( obj, struct wlan_details, core );

    free( impl->ssid );
    free( impl );
}

static inline struct wlan_details *impl_from_IWlanConnectionProfileDetails( IWlanConnectionProfileDetails *iface )
{
    return CONTAINING_RECORD( iface, struct wlan_details, IWlanConnectionProfileDetails_iface );
}

static HRESULT WINAPI wlan_details_QueryInterface( IWlanConnectionProfileDetails *iface, REFIID iid, void **out )
{
    struct wlan_details *impl = impl_from_IWlanConnectionProfileDetails( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI wlan_details_AddRef( IWlanConnectionProfileDetails *iface )
{
    struct wlan_details *impl = impl_from_IWlanConnectionProfileDetails( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI wlan_details_Release( IWlanConnectionProfileDetails *iface )
{
    struct wlan_details *impl = impl_from_IWlanConnectionProfileDetails( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI wlan_details_GetIids( IWlanConnectionProfileDetails *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &wlan_details_type, iid_count, iids );
}

static HRESULT WINAPI wlan_details_GetRuntimeClassName( IWlanConnectionProfileDetails *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_WlanConnectionProfileDetails,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_WlanConnectionProfileDetails ),
                                class_name );
}

static HRESULT WINAPI wlan_details_GetTrustLevel( IWlanConnectionProfileDetails *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI wlan_details_GetConnectedSsid( IWlanConnectionProfileDetails *iface, HSTRING *value )
{
    struct wlan_details *impl = impl_from_IWlanConnectionProfileDetails( iface );
    const WCHAR *ssid = impl->ssid ? impl->ssid : L"Wine Network";

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return WindowsCreateString( ssid, wcslen( ssid ), value );
}

static const struct IWlanConnectionProfileDetailsVtbl wlan_details_vtbl =
{
    wlan_details_QueryInterface,
    wlan_details_AddRef,
    wlan_details_Release,
    wlan_details_GetIids,
    wlan_details_GetRuntimeClassName,
    wlan_details_GetTrustLevel,
    wlan_details_GetConnectedSsid,
};

static const struct winrt_flat_face_entry wlan_details_faces[] =
{
    { &IID_IWlanConnectionProfileDetails, offsetof( struct wlan_details, IWlanConnectionProfileDetails_iface ) },
};
static const struct winrt_type wlan_details_type =
{
    "Windows.Networking.Connectivity.WlanConnectionProfileDetails",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, wlan_details_destroy, NULL, 0,
    wlan_details_faces, ARRAY_SIZE( wlan_details_faces ),
};

static HRESULT wlan_details_create_snapshot( const struct adapter_snapshot *snapshot,
                                             IWlanConnectionProfileDetails **details )
{
    struct wlan_details *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IWlanConnectionProfileDetails_iface.lpVtbl = &wlan_details_vtbl;
    winrt_obj_init_flat( &impl->core, &wlan_details_type, &impl->IWlanConnectionProfileDetails_iface );
    /* iphlpapi has no SSID field; the adapter description is the closest
       human readable name Windows-style consumers expect here. */
    if (snapshot->name && !(impl->ssid = wcsdup( snapshot->name )))
    {
        free( impl );
        return E_OUTOFMEMORY;
    }
    *details = &impl->IWlanConnectionProfileDetails_iface;
    return S_OK;
}

/* Backs the GsmConnectionProfileDetails runtime class returned for WWAN adapters. */
static const struct winrt_type gsm_details_type;

struct gsm_details
{
    IWwanConnectionProfileDetails IWwanConnectionProfileDetails_iface;
    struct winrt_obj core;
};

static void WINAPI gsm_details_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct gsm_details, core ) );
}

static inline struct gsm_details *impl_from_IWwanConnectionProfileDetails( IWwanConnectionProfileDetails *iface )
{
    return CONTAINING_RECORD( iface, struct gsm_details, IWwanConnectionProfileDetails_iface );
}

static HRESULT WINAPI gsm_details_QueryInterface( IWwanConnectionProfileDetails *iface, REFIID iid, void **out )
{
    struct gsm_details *impl = impl_from_IWwanConnectionProfileDetails( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI gsm_details_AddRef( IWwanConnectionProfileDetails *iface )
{
    struct gsm_details *impl = impl_from_IWwanConnectionProfileDetails( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI gsm_details_Release( IWwanConnectionProfileDetails *iface )
{
    struct gsm_details *impl = impl_from_IWwanConnectionProfileDetails( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI gsm_details_GetIids( IWwanConnectionProfileDetails *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &gsm_details_type, iid_count, iids );
}

static HRESULT WINAPI gsm_details_GetRuntimeClassName( IWwanConnectionProfileDetails *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_WwanConnectionProfileDetails,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_WwanConnectionProfileDetails ),
                                class_name );
}

static HRESULT WINAPI gsm_details_GetTrustLevel( IWwanConnectionProfileDetails *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI gsm_details_get_HomeProviderId( IWwanConnectionProfileDetails *iface, HSTRING *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return WindowsCreateString( L"", 0, value );
}

static HRESULT WINAPI gsm_details_get_AccessPointName( IWwanConnectionProfileDetails *iface, HSTRING *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return WindowsCreateString( L"", 0, value );
}

static HRESULT WINAPI gsm_details_GetNetworkRegistrationState( IWwanConnectionProfileDetails *iface,
                                                               WwanNetworkRegistrationState *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = WwanNetworkRegistrationState_Home;
    return S_OK;
}

static HRESULT WINAPI gsm_details_GetCurrentDataClass( IWwanConnectionProfileDetails *iface, WwanDataClass *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = WwanDataClass_LteAdvanced;
    return S_OK;
}

static const struct IWwanConnectionProfileDetailsVtbl gsm_details_vtbl =
{
    gsm_details_QueryInterface,
    gsm_details_AddRef,
    gsm_details_Release,
    gsm_details_GetIids,
    gsm_details_GetRuntimeClassName,
    gsm_details_GetTrustLevel,
    gsm_details_get_HomeProviderId,
    gsm_details_get_AccessPointName,
    gsm_details_GetNetworkRegistrationState,
    gsm_details_GetCurrentDataClass,
};

static const struct winrt_flat_face_entry gsm_details_faces[] =
{
    { &IID_IWwanConnectionProfileDetails, offsetof( struct gsm_details, IWwanConnectionProfileDetails_iface ) },
};
static const struct winrt_type gsm_details_type =
{
    "Windows.Networking.Connectivity.WwanConnectionProfileDetails",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, gsm_details_destroy, NULL, 0,
    gsm_details_faces, ARRAY_SIZE( gsm_details_faces ),
};

static HRESULT gsm_details_create( IWwanConnectionProfileDetails **details )
{
    struct gsm_details *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IWwanConnectionProfileDetails_iface.lpVtbl = &gsm_details_vtbl;
    winrt_obj_init_flat( &impl->core, &gsm_details_type, &impl->IWwanConnectionProfileDetails_iface );
    *details = &impl->IWwanConnectionProfileDetails_iface;
    return S_OK;
}

static const struct winrt_type network_names_view_type;

struct network_names_view
{
    IVectorView_HSTRING IVectorView_HSTRING_iface;
    struct winrt_obj core;
    WCHAR *name;
};

static void WINAPI network_names_view_destroy( struct winrt_obj *obj )
{
    struct network_names_view *impl = CONTAINING_RECORD( obj, struct network_names_view, core );

    free( impl->name );
    free( impl );
}

static inline struct network_names_view *impl_from_IVectorView_HSTRING( IVectorView_HSTRING *iface )
{
    return CONTAINING_RECORD( iface, struct network_names_view, IVectorView_HSTRING_iface );
}

static HRESULT WINAPI network_names_view_QueryInterface( IVectorView_HSTRING *iface, REFIID iid, void **out )
{
    struct network_names_view *impl = impl_from_IVectorView_HSTRING( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI network_names_view_AddRef( IVectorView_HSTRING *iface )
{
    struct network_names_view *impl = impl_from_IVectorView_HSTRING( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI network_names_view_Release( IVectorView_HSTRING *iface )
{
    struct network_names_view *impl = impl_from_IVectorView_HSTRING( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI network_names_view_GetIids( IVectorView_HSTRING *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &network_names_view_type, c, i );
}

static HRESULT WINAPI network_names_view_GetTrustLevel( IVectorView_HSTRING *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI network_names_view_GetAt( IVectorView_HSTRING *iface, unsigned int index, HSTRING *item )
{
    struct network_names_view *impl = impl_from_IVectorView_HSTRING( iface );
    const WCHAR *name = impl->name ? impl->name : L"Wine Network";

    if (!item) return E_POINTER;
    if (index == 0)
        return WindowsCreateString( name, wcslen( name ), item );
    *item = NULL;
    return 0x8000000b; /* E_BOUNDS */
}

static HRESULT WINAPI network_names_view_get_Size( IVectorView_HSTRING *iface, unsigned int *size )
{
    if (!size) return E_POINTER;
    *size = 1;
    return S_OK;
}

static HRESULT WINAPI network_names_view_IndexOf( IVectorView_HSTRING *iface, HSTRING item, unsigned int *index, boolean *found )
{
    struct network_names_view *impl = impl_from_IVectorView_HSTRING( iface );
    const WCHAR *name = impl->name ? impl->name : L"Wine Network";
    const WCHAR *buf = item ? WindowsGetStringRawBuffer( item, NULL ) : L"";

    if (!found) return E_POINTER;
    *found = !wcscmp( buf, name );
    if (index) *index = 0;
    return S_OK;
}

static HRESULT WINAPI network_names_view_GetMany( IVectorView_HSTRING *iface, unsigned int start, unsigned int count, HSTRING *items, unsigned int *actual )
{
    if (!actual) return E_POINTER;
    if (start == 0 && count > 0 && items && SUCCEEDED(network_names_view_GetAt( iface, 0, &items[0] )))
    {
        *actual = 1;
        return S_OK;
    }
    *actual = 0;
    return S_OK;
}

static HRESULT WINAPI network_names_view_GetRuntimeClassName( IVectorView_HSTRING *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IVectorView`1<String>", 49, n );
}

static const struct IVectorView_HSTRINGVtbl network_names_view_vtbl =
{
    network_names_view_QueryInterface,
    network_names_view_AddRef,
    network_names_view_Release,
    network_names_view_GetIids,
    network_names_view_GetRuntimeClassName,
    network_names_view_GetTrustLevel,
    network_names_view_GetAt,
    network_names_view_get_Size,
    network_names_view_IndexOf,
    network_names_view_GetMany,
};

static const struct winrt_flat_face_entry network_names_view_faces[] =
{
    { &IID_IVectorView_HSTRING, offsetof( struct network_names_view, IVectorView_HSTRING_iface ) },
};
static const struct winrt_type network_names_view_type =
{
    "Windows.Foundation.Collections.IVectorView`1<String>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, network_names_view_destroy, NULL, 0,
    network_names_view_faces, ARRAY_SIZE( network_names_view_faces ),
};

static HRESULT network_names_view_create( const struct adapter_snapshot *snapshot, IVectorView_HSTRING **view )
{
    struct network_names_view *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IVectorView_HSTRING_iface.lpVtbl = &network_names_view_vtbl;
    winrt_obj_init_flat( &impl->core, &network_names_view_type, &impl->IVectorView_HSTRING_iface );
    if (snapshot && snapshot->name && !(impl->name = wcsdup( snapshot->name )))
    {
        free( impl );
        return E_OUTOFMEMORY;
    }
    *view = &impl->IVectorView_HSTRING_iface;
    return S_OK;
}

static const struct winrt_type empty_lan_identifiers_type;

struct empty_lan_identifiers_view
{
    IVectorView_LanIdentifier IVectorView_LanIdentifier_iface;
    struct winrt_obj core;
};

static HRESULT WINAPI empty_lan_identifiers_QueryInterface( IVectorView_LanIdentifier *iface, REFIID iid, void **out )
{
    struct empty_lan_identifiers_view *impl =
        CONTAINING_RECORD( iface, struct empty_lan_identifiers_view, IVectorView_LanIdentifier_iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI empty_lan_identifiers_AddRef( IVectorView_LanIdentifier *iface )
{
    struct empty_lan_identifiers_view *impl =
        CONTAINING_RECORD( iface, struct empty_lan_identifiers_view, IVectorView_LanIdentifier_iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI empty_lan_identifiers_Release( IVectorView_LanIdentifier *iface )
{
    struct empty_lan_identifiers_view *impl =
        CONTAINING_RECORD( iface, struct empty_lan_identifiers_view, IVectorView_LanIdentifier_iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI empty_lan_identifiers_GetIids( IVectorView_LanIdentifier *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &empty_lan_identifiers_type, c, i );
}

static HRESULT WINAPI empty_lan_identifiers_GetTrustLevel( IVectorView_LanIdentifier *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust; return S_OK;
}
static HRESULT WINAPI empty_lan_identifiers_GetAt( IVectorView_LanIdentifier *iface, unsigned int index, ILanIdentifier **item )
{
    if (item) *item = NULL;
    return 0x8000000b; /* E_BOUNDS */
}
static HRESULT WINAPI empty_lan_identifiers_get_Size( IVectorView_LanIdentifier *iface, unsigned int *size )
{
    if (size) *size = 0;
    return S_OK;
}
static HRESULT WINAPI empty_lan_identifiers_IndexOf( IVectorView_LanIdentifier *iface, ILanIdentifier *item, unsigned int *index, boolean *found )
{
    if (found) *found = FALSE;
    if (index) *index = 0;
    return S_OK;
}
static HRESULT WINAPI empty_lan_identifiers_GetMany( IVectorView_LanIdentifier *iface, unsigned int start, unsigned int count, ILanIdentifier **items, unsigned int *actual )
{
    if (actual) *actual = 0;
    return S_OK;
}

static HRESULT WINAPI empty_lan_identifiers_GetRuntimeClassName( IVectorView_LanIdentifier *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IVectorView`1<Windows.Networking.Connectivity.LanIdentifier>", 80, n );
}

static const struct IVectorView_LanIdentifierVtbl empty_lan_identifiers_vtbl =
{
    empty_lan_identifiers_QueryInterface,
    empty_lan_identifiers_AddRef,
    empty_lan_identifiers_Release,
    empty_lan_identifiers_GetIids,
    empty_lan_identifiers_GetRuntimeClassName,
    empty_lan_identifiers_GetTrustLevel,
    empty_lan_identifiers_GetAt,
    empty_lan_identifiers_get_Size,
    empty_lan_identifiers_IndexOf,
    empty_lan_identifiers_GetMany,
};
static const struct winrt_flat_face_entry empty_lan_identifiers_faces[] =
{
    { &IID_IVectorView_LanIdentifier, offsetof( struct empty_lan_identifiers_view, IVectorView_LanIdentifier_iface ) },
};
static const struct winrt_type empty_lan_identifiers_type =
{
    "Windows.Foundation.Collections.IVectorView`1<Windows.Networking.Connectivity.LanIdentifier>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    empty_lan_identifiers_faces, ARRAY_SIZE( empty_lan_identifiers_faces ),
};
static struct empty_lan_identifiers_view empty_lan_identifiers_obj = { { &empty_lan_identifiers_vtbl } };

static const struct winrt_type network_security_settings_type;

struct network_security_settings
{
    INetworkSecuritySettings INetworkSecuritySettings_iface;
    struct winrt_obj core;
};

static void WINAPI network_security_settings_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct network_security_settings, core ) );
}

static inline struct network_security_settings *impl_from_INetworkSecuritySettings( INetworkSecuritySettings *iface )
{
    return CONTAINING_RECORD( iface, struct network_security_settings, INetworkSecuritySettings_iface );
}

static HRESULT WINAPI network_security_settings_QueryInterface( INetworkSecuritySettings *iface, REFIID iid, void **out )
{
    struct network_security_settings *impl = impl_from_INetworkSecuritySettings( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI network_security_settings_AddRef( INetworkSecuritySettings *iface )
{
    struct network_security_settings *impl = impl_from_INetworkSecuritySettings( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI network_security_settings_Release( INetworkSecuritySettings *iface )
{
    struct network_security_settings *impl = impl_from_INetworkSecuritySettings( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI network_security_settings_GetIids( INetworkSecuritySettings *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &network_security_settings_type, iid_count, iids );
}

static HRESULT WINAPI network_security_settings_GetRuntimeClassName( INetworkSecuritySettings *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_NetworkSecuritySettings,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_NetworkSecuritySettings ),
                                class_name );
}

static HRESULT WINAPI network_security_settings_GetTrustLevel( INetworkSecuritySettings *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI network_security_settings_get_NetworkAuthenticationType( INetworkSecuritySettings *iface, NetworkAuthenticationType *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = NetworkAuthenticationType_None;
    return S_OK;
}

static HRESULT WINAPI network_security_settings_get_NetworkEncryptionType( INetworkSecuritySettings *iface, NetworkEncryptionType *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = NetworkEncryptionType_None;
    return S_OK;
}

static const struct INetworkSecuritySettingsVtbl network_security_settings_vtbl =
{
    network_security_settings_QueryInterface,
    network_security_settings_AddRef,
    network_security_settings_Release,
    network_security_settings_GetIids,
    network_security_settings_GetRuntimeClassName,
    network_security_settings_GetTrustLevel,
    network_security_settings_get_NetworkAuthenticationType,
    network_security_settings_get_NetworkEncryptionType,
};

static const struct winrt_flat_face_entry network_security_settings_faces[] =
{
    { &IID_INetworkSecuritySettings, offsetof( struct network_security_settings, INetworkSecuritySettings_iface ) },
};
static const struct winrt_type network_security_settings_type =
{
    "Windows.Networking.Connectivity.NetworkSecuritySettings",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, network_security_settings_destroy, NULL, 0,
    network_security_settings_faces, ARRAY_SIZE( network_security_settings_faces ),
};

static HRESULT network_security_settings_create( INetworkSecuritySettings **settings )
{
    struct network_security_settings *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->INetworkSecuritySettings_iface.lpVtbl = &network_security_settings_vtbl;
    winrt_obj_init_flat( &impl->core, &network_security_settings_type, &impl->INetworkSecuritySettings_iface );
    *settings = &impl->INetworkSecuritySettings_iface;
    return S_OK;
}

static const struct winrt_type connection_profile_type;

struct connection_profile
{
    IConnectionProfile IConnectionProfile_iface;
    IConnectionProfile2 IConnectionProfile2_iface;
    IConnectionProfile3 IConnectionProfile3_iface;
    IConnectionProfile4 IConnectionProfile4_iface;
    struct winrt_obj core;

    INetworkListManager *network_list_manager;
    struct adapter_snapshot snapshot;
};

static void WINAPI connection_profile_destroy( struct winrt_obj *obj )
{
    struct connection_profile *impl = CONTAINING_RECORD( obj, struct connection_profile, core );

    if (impl->network_list_manager)
        INetworkListManager_Release( impl->network_list_manager );
    adapter_snapshot_reset( &impl->snapshot );
    free( impl );
}

static inline struct connection_profile *impl_from_IConnectionProfile( IConnectionProfile *iface )
{
    return CONTAINING_RECORD( iface, struct connection_profile, IConnectionProfile_iface );
}

static HRESULT WINAPI connection_profile_QueryInterface( IConnectionProfile *iface, REFIID iid, void **out )
{
    struct connection_profile *impl = impl_from_IConnectionProfile( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI connection_profile_AddRef( IConnectionProfile *iface )
{
    struct connection_profile *impl = impl_from_IConnectionProfile( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI connection_profile_Release( IConnectionProfile *iface )
{
    struct connection_profile *impl = impl_from_IConnectionProfile( iface );
    ULONG ref = winrt_obj_release( &impl->core );

    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );

    return ref;
}

static HRESULT WINAPI connection_profile_GetIids( IConnectionProfile *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &connection_profile_type, iid_count, iids );
}

static HRESULT WINAPI connection_profile_GetRuntimeClassName( IConnectionProfile *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_ConnectionProfile,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_ConnectionProfile ),
                                class_name );
}

static HRESULT WINAPI connection_profile_GetTrustLevel( IConnectionProfile *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI connection_profile_get_ProfileName( IConnectionProfile *iface, HSTRING *value )
{
    struct connection_profile *impl = impl_from_IConnectionProfile( iface );
    const WCHAR *name = impl->snapshot.name ? impl->snapshot.name : L"Wine Network";

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return WindowsCreateString( name, wcslen( name ), value );
}

static HRESULT WINAPI connection_profile_GetNetworkConnectivityLevel( IConnectionProfile *iface, NetworkConnectivityLevel *value )
{
    struct connection_profile *impl = impl_from_IConnectionProfile( iface );
    NetworkConnectivityLevel network_connectivity_level = NetworkConnectivityLevel_InternetAccess;
    NLM_CONNECTIVITY connectivity = 0xdeadbeef;

    TRACE( "iface %p, value %p\n", iface, value );

    if (!value) return E_POINTER;
    if (impl->network_list_manager && SUCCEEDED(INetworkListManager_GetConnectivity( impl->network_list_manager, &connectivity )))
    {
        if (connectivity == NLM_CONNECTIVITY_DISCONNECTED)
            network_connectivity_level = NetworkConnectivityLevel_InternetAccess;
        else if (connectivity & ( NLM_CONNECTIVITY_IPV4_INTERNET | NLM_CONNECTIVITY_IPV6_INTERNET ))
            network_connectivity_level = NetworkConnectivityLevel_InternetAccess;
        else if (connectivity & ( NLM_CONNECTIVITY_IPV4_LOCALNETWORK | NLM_CONNECTIVITY_IPV6_LOCALNETWORK | NLM_CONNECTIVITY_IPV4_NOTRAFFIC | NLM_CONNECTIVITY_IPV6_NOTRAFFIC ))
            network_connectivity_level = NetworkConnectivityLevel_LocalAccess;
        else
            network_connectivity_level = NetworkConnectivityLevel_ConstrainedInternetAccess;
    }

    *value = network_connectivity_level;
    return S_OK;
}

static HRESULT WINAPI connection_profile_GetNetworkNames( IConnectionProfile *iface, IVectorView_HSTRING **value )
{
    struct connection_profile *impl = impl_from_IConnectionProfile( iface );

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return network_names_view_create( &impl->snapshot, value );
}

static HRESULT WINAPI connection_profile_GetConnectionCost( IConnectionProfile *iface, IConnectionCost **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return connection_cost_create( value );
}

static HRESULT WINAPI connection_profile_GetDataPlanStatus( IConnectionProfile *iface, IDataPlanStatus **value )
{
    struct connection_profile *impl = impl_from_IConnectionProfile( iface );

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return data_plan_status_create( &impl->snapshot, value );
}

static HRESULT WINAPI connection_profile_get_NetworkAdapter( IConnectionProfile *iface, INetworkAdapter **value )
{
    struct connection_profile *impl = impl_from_IConnectionProfile( iface );

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return network_adapter_create_snapshot( &impl->snapshot, value );
}

static HRESULT WINAPI connection_profile_GetLocalUsage( IConnectionProfile *iface, DateTime start, DateTime end, IDataUsage **value )
{
    TRACE( "iface %p, start %I64d, end %I64d, value %p\n", iface, start.UniversalTime, end.UniversalTime, value );
    if (!value) return E_POINTER;
    return data_usage_create( value );
}

static HRESULT WINAPI connection_profile_GetLocalUsagePerRoamingStates( IConnectionProfile *iface, DateTime start, DateTime end, RoamingStates states, IDataUsage **value )
{
    TRACE( "iface %p, start %I64d, end %I64d, states %u, value %p\n", iface, start.UniversalTime, end.UniversalTime, states, value );
    if (!value) return E_POINTER;
    return data_usage_create( value );
}

static HRESULT WINAPI connection_profile_get_NetworkSecuritySettings( IConnectionProfile *iface, INetworkSecuritySettings **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return network_security_settings_create( value );
}

static const struct IConnectionProfileVtbl connection_profile_vtbl =
{
    connection_profile_QueryInterface,
    connection_profile_AddRef,
    connection_profile_Release,
    /* IInspectable methods */
    connection_profile_GetIids,
    connection_profile_GetRuntimeClassName,
    connection_profile_GetTrustLevel,
    /* IConnectionProfile methods */
    connection_profile_get_ProfileName,
    connection_profile_GetNetworkConnectivityLevel,
    connection_profile_GetNetworkNames,
    connection_profile_GetConnectionCost,
    connection_profile_GetDataPlanStatus,
    connection_profile_get_NetworkAdapter,
    connection_profile_GetLocalUsage,
    connection_profile_GetLocalUsagePerRoamingStates,
    connection_profile_get_NetworkSecuritySettings,
};

static const struct winrt_flat_face_entry connection_profile_faces[] =
{
    { &IID_IConnectionProfile, offsetof( struct connection_profile, IConnectionProfile_iface ) },
    { &IID_IConnectionProfile2, offsetof( struct connection_profile, IConnectionProfile2_iface ) },
    { &IID_IConnectionProfile3, offsetof( struct connection_profile, IConnectionProfile3_iface ) },
    { &IID_IConnectionProfile4, offsetof( struct connection_profile, IConnectionProfile4_iface ) },
};
static const struct winrt_type connection_profile_type =
{
    "Windows.Networking.Connectivity.ConnectionProfile",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, connection_profile_destroy, NULL, 0,
    connection_profile_faces, ARRAY_SIZE( connection_profile_faces ),
};

static inline struct connection_profile *impl_from_IConnectionProfile2( IConnectionProfile2 *iface )
{
    return CONTAINING_RECORD( iface, struct connection_profile, IConnectionProfile2_iface );
}

static HRESULT WINAPI connection_profile2_QueryInterface( IConnectionProfile2 *iface, REFIID iid, void **out )
{
    struct connection_profile *impl = impl_from_IConnectionProfile2( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI connection_profile2_AddRef( IConnectionProfile2 *iface )
{
    struct connection_profile *impl = impl_from_IConnectionProfile2( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI connection_profile2_Release( IConnectionProfile2 *iface )
{
    struct connection_profile *impl = impl_from_IConnectionProfile2( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI connection_profile2_GetIids( IConnectionProfile2 *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &connection_profile_type, iid_count, iids );
}

static HRESULT WINAPI connection_profile2_GetRuntimeClassName( IConnectionProfile2 *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_ConnectionProfile,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_ConnectionProfile ),
                                class_name );
}

static HRESULT WINAPI connection_profile2_GetTrustLevel( IConnectionProfile2 *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

HRESULT WINAPI connection_profile2_get_IsWwanConnectionProfile( IConnectionProfile2 *iface, boolean *value )
{
    struct connection_profile *impl = impl_from_IConnectionProfile2( iface );

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->snapshot.wwan;
    return S_OK;
}

HRESULT WINAPI connection_profile2_get_IsWlanConnectionProfile( IConnectionProfile2 *iface, boolean *value )
{
    struct connection_profile *impl = impl_from_IConnectionProfile2( iface );

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->snapshot.wlan;
    return S_OK;
}

HRESULT WINAPI connection_profile2_get_WwanConnectionProfileDetails( IConnectionProfile2 *iface, IWwanConnectionProfileDetails **value )
{
    struct connection_profile *impl = impl_from_IConnectionProfile2( iface );

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = NULL;
    /* Windows returns GsmConnectionProfileDetails only for a WWAN profile. */
    return impl->snapshot.wwan ? gsm_details_create( value ) : S_OK;
}

HRESULT WINAPI connection_profile2_get_WlanConnectionProfileDetails( IConnectionProfile2 *iface, IWlanConnectionProfileDetails **value )
{
    struct connection_profile *impl = impl_from_IConnectionProfile2( iface );

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = NULL;
    return impl->snapshot.wlan ? wlan_details_create_snapshot( &impl->snapshot, value ) : S_OK;
}

HRESULT WINAPI connection_profile2_get_ServiceProviderGuid( IConnectionProfile2 *iface, IReference_GUID **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = NULL;
    return S_OK;
}

HRESULT WINAPI connection_profile2_GetSignalBars( IConnectionProfile2 *iface, IReference_BYTE **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return reference_byte_create( 5, value );
}

HRESULT WINAPI connection_profile2_GetDomainConnectivityLevel( IConnectionProfile2 *iface, DomainConnectivityLevel *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = DomainConnectivityLevel_None;
    return S_OK;
}

HRESULT WINAPI connection_profile2_GetNetworkUsageAsync( IConnectionProfile2 *iface, DateTime time_start, DateTime time_end,
        DataUsageGranularity granularity, NetworkUsageStates states, IAsyncOperation_IVectorView_NetworkUsage **value )
{
    FIXME( "iface %p, time_start %I64d, time_end %I64d, granularity %d, states %d-%d, value %p stub!\n",
            iface, time_start.UniversalTime, time_end.UniversalTime, granularity, states.Roaming, states.Shared, value );
    if (!value) return E_POINTER;
    *value = NULL;
    return E_NOTIMPL;
}

HRESULT WINAPI connection_profile2_GetConnectivityIntervalsAsync( IConnectionProfile2 *iface, DateTime time_start, DateTime time_end,
        NetworkUsageStates states, IAsyncOperation_IVectorView_ConnectivityInterval **value )
{
    FIXME( "iface %p, time_start %I64d, time_end %I64d, states %d-%d, value %p stub!\n",
            iface, time_start.UniversalTime, time_end.UniversalTime, states.Roaming, states.Shared, value );
    if (!value) return E_POINTER;
    *value = NULL;
    return E_NOTIMPL;
}

static const struct IConnectionProfile2Vtbl connection_profile2_vtbl =
{
    connection_profile2_QueryInterface,
    connection_profile2_AddRef,
    connection_profile2_Release,
    /* IInspectable methods */
    connection_profile2_GetIids,
    connection_profile2_GetRuntimeClassName,
    connection_profile2_GetTrustLevel,
    /* IConnectionProfile2 methods */
    connection_profile2_get_IsWwanConnectionProfile,
    connection_profile2_get_IsWlanConnectionProfile,
    connection_profile2_get_WwanConnectionProfileDetails,
    connection_profile2_get_WlanConnectionProfileDetails,
    connection_profile2_get_ServiceProviderGuid,
    connection_profile2_GetSignalBars,
    connection_profile2_GetDomainConnectivityLevel,
    connection_profile2_GetNetworkUsageAsync,
    connection_profile2_GetConnectivityIntervalsAsync,
};

static inline struct connection_profile *impl_from_IConnectionProfile3( IConnectionProfile3 *iface )
{
    return CONTAINING_RECORD( iface, struct connection_profile, IConnectionProfile3_iface );
}

static HRESULT WINAPI connection_profile3_QueryInterface( IConnectionProfile3 *iface, REFIID iid, void **out )
{
    struct connection_profile *impl = impl_from_IConnectionProfile3( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI connection_profile3_AddRef( IConnectionProfile3 *iface )
{
    struct connection_profile *impl = impl_from_IConnectionProfile3( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI connection_profile3_Release( IConnectionProfile3 *iface )
{
    struct connection_profile *impl = impl_from_IConnectionProfile3( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI connection_profile3_GetIids( IConnectionProfile3 *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &connection_profile_type, iid_count, iids );
}

static HRESULT WINAPI connection_profile3_GetRuntimeClassName( IConnectionProfile3 *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_ConnectionProfile,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_ConnectionProfile ),
                                class_name );
}

static HRESULT WINAPI connection_profile3_GetTrustLevel( IConnectionProfile3 *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI connection_profile3_GetSignalBars( IConnectionProfile3 *iface, BYTE *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = 5;
    return S_OK;
}

static const struct IConnectionProfile3Vtbl connection_profile3_vtbl =
{
    connection_profile3_QueryInterface,
    connection_profile3_AddRef,
    connection_profile3_Release,
    /* IInspectable methods */
    connection_profile3_GetIids,
    connection_profile3_GetRuntimeClassName,
    connection_profile3_GetTrustLevel,
    /* IConnectionProfile3 methods */
    connection_profile3_GetSignalBars,
};

static inline struct connection_profile *impl_from_IConnectionProfile4( IConnectionProfile4 *iface )
{
    return CONTAINING_RECORD( iface, struct connection_profile, IConnectionProfile4_iface );
}

static HRESULT WINAPI connection_profile4_QueryInterface( IConnectionProfile4 *iface, REFIID iid, void **out )
{
    struct connection_profile *impl = impl_from_IConnectionProfile4( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI connection_profile4_AddRef( IConnectionProfile4 *iface )
{
    struct connection_profile *impl = impl_from_IConnectionProfile4( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI connection_profile4_Release( IConnectionProfile4 *iface )
{
    struct connection_profile *impl = impl_from_IConnectionProfile4( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI connection_profile4_GetIids( IConnectionProfile4 *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &connection_profile_type, iid_count, iids );
}

static HRESULT WINAPI connection_profile4_GetRuntimeClassName( IConnectionProfile4 *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_ConnectionProfile,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_ConnectionProfile ),
                                class_name );
}

static HRESULT WINAPI connection_profile4_GetTrustLevel( IConnectionProfile4 *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI connection_profile4_get_NetworkSecuritySettings( IConnectionProfile4 *iface, INetworkSecuritySettings **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return network_security_settings_create( value );
}

static const struct IConnectionProfile4Vtbl connection_profile4_vtbl =
{
    connection_profile4_QueryInterface,
    connection_profile4_AddRef,
    connection_profile4_Release,
    /* IInspectable methods */
    connection_profile4_GetIids,
    connection_profile4_GetRuntimeClassName,
    connection_profile4_GetTrustLevel,
    /* IConnectionProfile4 methods */
    connection_profile4_get_NetworkSecuritySettings,
};

static HRESULT connection_profile_create( INetworkListManager *network_list_manager, IConnectionProfile **profile )
{
    struct connection_profile *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IConnectionProfile_iface.lpVtbl = &connection_profile_vtbl;
    impl->IConnectionProfile2_iface.lpVtbl = &connection_profile2_vtbl;
    impl->IConnectionProfile3_iface.lpVtbl = &connection_profile3_vtbl;
    impl->IConnectionProfile4_iface.lpVtbl = &connection_profile4_vtbl;
    winrt_obj_init_flat( &impl->core, &connection_profile_type, &impl->IConnectionProfile_iface );
    impl->network_list_manager = network_list_manager;
    if (impl->network_list_manager)
        INetworkListManager_AddRef( impl->network_list_manager );
    get_adapter_snapshot( &impl->snapshot );
    TRACE( "profile bound to interface %lu, type %lu, connected %d.\n",
           impl->snapshot.index, impl->snapshot.iana_type, impl->snapshot.connected );

    *profile = &impl->IConnectionProfile_iface;
    return S_OK;
}

static const struct winrt_type connection_profiles_view_type;

struct connection_profiles_view
{
    IVectorView_ConnectionProfile IVectorView_ConnectionProfile_iface;
    struct winrt_obj core;
};

static void WINAPI connection_profiles_view_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct connection_profiles_view, core ) );
}

static inline struct connection_profiles_view *impl_from_IVectorView_ConnectionProfile( IVectorView_ConnectionProfile *iface )
{
    return CONTAINING_RECORD( iface, struct connection_profiles_view, IVectorView_ConnectionProfile_iface );
}

static HRESULT WINAPI connection_profiles_view_QueryInterface( IVectorView_ConnectionProfile *iface, REFIID iid, void **out )
{
    struct connection_profiles_view *impl = impl_from_IVectorView_ConnectionProfile( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI connection_profiles_view_AddRef( IVectorView_ConnectionProfile *iface )
{
    struct connection_profiles_view *impl = impl_from_IVectorView_ConnectionProfile( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI connection_profiles_view_Release( IVectorView_ConnectionProfile *iface )
{
    struct connection_profiles_view *impl = impl_from_IVectorView_ConnectionProfile( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI connection_profiles_view_GetIids( IVectorView_ConnectionProfile *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &connection_profiles_view_type, iid_count, iids );
}

static HRESULT WINAPI connection_profiles_view_GetRuntimeClassName( IVectorView_ConnectionProfile *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IVectorView`1<Windows.Networking.Connectivity.ConnectionProfile>",
                                80, class_name );
}

static HRESULT WINAPI connection_profiles_view_GetTrustLevel( IVectorView_ConnectionProfile *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI connection_profiles_view_GetAt( IVectorView_ConnectionProfile *iface, unsigned int index, IConnectionProfile **item )
{
    TRACE( "iface %p, index %u, item %p\n", iface, index, item );
    if (!item) return E_POINTER;
    if (index == 0)
        return connection_profile_create( NULL, item );
    *item = NULL;
    return 0x8000000b; /* E_BOUNDS */
}

static HRESULT WINAPI connection_profiles_view_get_Size( IVectorView_ConnectionProfile *iface, unsigned int *size )
{
    TRACE( "iface %p, size %p\n", iface, size );
    if (!size) return E_POINTER;
    *size = 1;
    return S_OK;
}

static HRESULT WINAPI connection_profiles_view_IndexOf( IVectorView_ConnectionProfile *iface, IConnectionProfile *item,
                                                       unsigned int *index, boolean *found )
{
    TRACE( "iface %p, item %p, index %p, found %p\n", iface, item, index, found );
    if (found) *found = FALSE;
    if (index) *index = 0;
    return S_OK;
}

static HRESULT WINAPI connection_profiles_view_GetMany( IVectorView_ConnectionProfile *iface, unsigned int start,
                                                       unsigned int count, IConnectionProfile **items, unsigned int *actual )
{
    TRACE( "iface %p, start %u, count %u, items %p, actual %p\n", iface, start, count, items, actual );
    if (!actual) return E_POINTER;
    if (start == 0 && count > 0)
    {
        if (SUCCEEDED(connection_profile_create( NULL, &items[0] )))
        {
            *actual = 1;
            return S_OK;
        }
    }
    *actual = 0;
    return S_OK;
}

static const struct IVectorView_ConnectionProfileVtbl connection_profiles_view_vtbl =
{
    connection_profiles_view_QueryInterface,
    connection_profiles_view_AddRef,
    connection_profiles_view_Release,
    connection_profiles_view_GetIids,
    connection_profiles_view_GetRuntimeClassName,
    connection_profiles_view_GetTrustLevel,
    connection_profiles_view_GetAt,
    connection_profiles_view_get_Size,
    connection_profiles_view_IndexOf,
    connection_profiles_view_GetMany,
};

static const struct winrt_flat_face_entry connection_profiles_view_faces[] =
{
    { &IID_IVectorView_ConnectionProfile, offsetof( struct connection_profiles_view, IVectorView_ConnectionProfile_iface ) },
};
static const struct winrt_type connection_profiles_view_type =
{
    "Windows.Foundation.Collections.IVectorView`1<Windows.Networking.Connectivity.ConnectionProfile>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, connection_profiles_view_destroy, NULL, 0,
    connection_profiles_view_faces, ARRAY_SIZE( connection_profiles_view_faces ),
};

static HRESULT connection_profiles_view_create( IVectorView_ConnectionProfile **view )
{
    struct connection_profiles_view *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IVectorView_ConnectionProfile_iface.lpVtbl = &connection_profiles_view_vtbl;
    winrt_obj_init_flat( &impl->core, &connection_profiles_view_type, &impl->IVectorView_ConnectionProfile_iface );
    *view = &impl->IVectorView_ConnectionProfile_iface;
    return S_OK;
}

static const struct winrt_type network_information_statics_type;

struct network_information_statics
{
    IActivationFactory IActivationFactory_iface;
    INetworkInformationStatics INetworkInformationStatics_iface;
    struct winrt_obj core;
};

static inline struct network_information_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct network_information_statics, IActivationFactory_iface );
}

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct network_information_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct network_information_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct network_information_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &network_information_statics_type, iid_count, iids );
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_Connectivity_NetworkInformation,
                                wcslen( RuntimeClass_Windows_Networking_Connectivity_NetworkInformation ),
                                class_name );
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "iface %p, instance %p stub!\n", iface, instance );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl factory_vtbl =
{
    factory_QueryInterface,
    factory_AddRef,
    factory_Release,
    /* IInspectable methods */
    factory_GetIids,
    factory_GetRuntimeClassName,
    factory_GetTrustLevel,
    /* IActivationFactory methods */
    factory_ActivateInstance,
};

static inline struct network_information_statics *impl_from_INetworkInformationStatics( INetworkInformationStatics *iface )
{
    return CONTAINING_RECORD( iface, struct network_information_statics, INetworkInformationStatics_iface );
}

static HRESULT WINAPI network_information_statics_QueryInterface( INetworkInformationStatics *iface, REFIID iid, void **out )
{
    struct network_information_statics *impl = impl_from_INetworkInformationStatics( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI network_information_statics_AddRef( INetworkInformationStatics *iface )
{
    struct network_information_statics *impl = impl_from_INetworkInformationStatics( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI network_information_statics_Release( INetworkInformationStatics *iface )
{
    struct network_information_statics *impl = impl_from_INetworkInformationStatics( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI network_information_statics_GetIids( INetworkInformationStatics *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &network_information_statics_type, iid_count, iids );
}

static HRESULT WINAPI network_information_statics_GetRuntimeClassName( INetworkInformationStatics *iface, HSTRING *class_name )
{
    return factory_GetRuntimeClassName( &impl_from_INetworkInformationStatics( iface )->IActivationFactory_iface, class_name );
}

static HRESULT WINAPI network_information_statics_GetTrustLevel( INetworkInformationStatics *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI network_information_statics_GetConnectionProfiles( INetworkInformationStatics *iface, IVectorView_ConnectionProfile **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return connection_profiles_view_create( value );
}

static HRESULT WINAPI network_information_statics_GetInternetConnectionProfile( INetworkInformationStatics *iface, IConnectionProfile **value )
{
    INetworkListManager *network_list_manager = NULL;
    HRESULT hr;

    TRACE( "iface %p, value %p\n", iface, value );

    if (!value) return E_POINTER;
    *value = NULL;

    CoCreateInstance( &CLSID_NetworkListManager, NULL, CLSCTX_INPROC_SERVER, &IID_INetworkListManager, (void **)&network_list_manager );

    hr = connection_profile_create( network_list_manager, value );
    if (network_list_manager) INetworkListManager_Release( network_list_manager );

    TRACE( "created IConnectionProfile %p, hr %#lx.\n", *value, hr );
    return hr;
}

static HRESULT WINAPI network_information_statics_GetLanIdentifiers( INetworkInformationStatics *iface, IVectorView_LanIdentifier **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = &empty_lan_identifiers_obj.IVectorView_LanIdentifier_iface;
    return S_OK;
}

static HRESULT WINAPI network_information_statics_GetHostNames( INetworkInformationStatics *iface, IVectorView_HostName **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return hostnames_view_create( value );
}

static HRESULT WINAPI network_information_statics_GetProxyConfigurationAsync( INetworkInformationStatics *iface, IUriRuntimeClass *uri, IAsyncOperation_ProxyConfiguration **value )
{
    FIXME( "iface %p, uri %p, value %p stub!\n", iface, uri, value );
    if (!value) return E_POINTER;
    *value = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI network_information_statics_GetSortedEndpointPairs( INetworkInformationStatics *iface, IIterable_EndpointPair *endpoint,
                                                                          HostNameSortOptions options, IVectorView_EndpointPair **value )
{
    FIXME( "iface %p, endpoint %p, options %d, value %p stub!\n", iface, endpoint, options, value );
    if (!value) return E_POINTER;
    *value = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI network_information_statics_add_NetworkStatusChanged( INetworkInformationStatics *iface, INetworkStatusChangedEventHandler *handler,
                                                                            EventRegistrationToken *cookie )
{
    TRACE( "iface %p, handler %p, cookie %p\n", iface, handler, cookie );
    if (!handler) return E_INVALIDARG;
    if (!cookie) return E_POINTER;
    return network_status_add_event( handler, cookie );
}

static HRESULT WINAPI network_information_statics_remove_NetworkStatusChanged( INetworkInformationStatics *iface, EventRegistrationToken cookie )
{
    TRACE( "iface %p, cookie %#I64x\n", iface, cookie.value );
    return network_status_remove_event( cookie );
}

static const struct INetworkInformationStaticsVtbl network_information_statics_vtbl =
{
    network_information_statics_QueryInterface,
    network_information_statics_AddRef,
    network_information_statics_Release,
    /* IInspectable methods */
    network_information_statics_GetIids,
    network_information_statics_GetRuntimeClassName,
    network_information_statics_GetTrustLevel,
    /* INetworkInformationStatics methods */
    network_information_statics_GetConnectionProfiles,
    network_information_statics_GetInternetConnectionProfile,
    network_information_statics_GetLanIdentifiers,
    network_information_statics_GetHostNames,
    network_information_statics_GetProxyConfigurationAsync,
    network_information_statics_GetSortedEndpointPairs,
    network_information_statics_add_NetworkStatusChanged,
    network_information_statics_remove_NetworkStatusChanged,
};

static const struct winrt_flat_face_entry network_information_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct network_information_statics, IActivationFactory_iface ) },
    { &IID_INetworkInformationStatics, offsetof( struct network_information_statics, INetworkInformationStatics_iface ) },
};
static const struct winrt_type network_information_statics_type =
{
    "Windows.Networking.Connectivity.NetworkInformation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    network_information_statics_faces, ARRAY_SIZE( network_information_statics_faces ),
};

static struct network_information_statics network_information_statics =
{
    {&factory_vtbl},
    {&network_information_statics_vtbl},
};

void network_information_object_init( void )
{
    winrt_obj_init_flat( &network_information_statics.core, &network_information_statics_type,
                         &network_information_statics.IActivationFactory_iface );
    winrt_obj_init_flat( &empty_lan_identifiers_obj.core, &empty_lan_identifiers_type,
                         &empty_lan_identifiers_obj.IVectorView_LanIdentifier_iface );
}

IActivationFactory *network_information_factory = &network_information_statics.IActivationFactory_iface;
