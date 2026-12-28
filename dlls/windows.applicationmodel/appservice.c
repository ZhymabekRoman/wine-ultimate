/* Windows.ApplicationModel.AppService.AppServiceConnection
 *
 * The Windows Store (WinStore.App) constructs an AppServiceConnection during
 * startup and casts the instance to its default IAppServiceConnection face;
 * with no builtin answering the class, RoGetActivationFactory answered
 * REGDB_E_CLASSNOTREG and CoreRT's castclass wrapper turned that into an
 * unhandled InvalidCastException (failfast c0000409, exit 9 at t=0).
 *
 * The connection object answers IAppServiceConnection
 * {9dd474a2-871f-4d52-89a9-9e090531bd27} (windows-rs metadata, UniversalApiContract
 * 1.0) and IClosable {30d5a829-7fa4-4026-83bb-d75bae4ea99e}
 * (include/windows.foundation.idl).  OpenAsync is a born-completed
 * IAsyncOperation<AppServiceConnectionStatus> returning Success (0), the same
 * tolerated shape as the StartupTask / WindowsAppSDK async objects; the app's
 * OpenAsync consumer reads the status and continues.
 *
 * Copyright 2026 Zhymabek Roman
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
 */

#include <stdarg.h>
#include <stdlib.h>
#include "private.h"
#include "wine/winrt_tracker_face.h"
#include "appmodel.h"
#include "winbase.h"
#include "winstring.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(model);

/* Audit (Phase 4): AppService async-op probes are plain WINEDEBUG TRACE()
 * on the model channel; TRACE arguments evaluate only when the channel is
 * on, there is no inline file IO and no probe work when off.  Retained as
 * the sanctioned diagnostic surface for the Store NRE decode. */

#define CLASS_NAME L"Windows.ApplicationModel.AppService.AppServiceConnection"

static const GUID IID_IAppServiceConnection =
    { 0x9dd474a2, 0x871f, 0x4d52, { 0x89, 0xa9, 0x9e, 0x09, 0x05, 0x31, 0xbd, 0x27 } };

/* CoreRT's projection glue treats a pointer whose {11d3b13a} (IReferenceTracker)
 * query fails as a managed object reference; the GC mark loop and the castclass
 * wrapper then deref Wine vtables as MethodTables and the app failfasts.  Every
 * face handed to managed code must answer the query through the shared combase
 * face (RoapiGetTrackerFace), like the Package factory/instance and the
 * StorageFolder faces do. */
extern HRESULT WINAPI RoapiGetTrackerFace( void *owner, INT32 type, UINT32 count, void **out );

/* ------------------------------------------------------------------ async op */

struct appsvc_async
{
    const void *vtbl;          /* IAsyncOperation<AppServiceConnectionStatus> */
    const void *vtbl_info;     /* IAsyncInfo */
    struct winrt_obj core;
    void *pending_handler;     /* queued by put_Completed, fired at the first getter */
};

static const struct winrt_flat_face_entry appsvc_async_faces[] =
{
    { NULL, offsetof( struct appsvc_async, vtbl ) },
    { &IID_IAsyncInfo, offsetof( struct appsvc_async, vtbl_info ) },
};
static void WINAPI appsvc_async_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct appsvc_async, core ) );
}

static const struct winrt_type appsvc_async_type =
{
    "Windows.Foundation.IAsyncOperation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, appsvc_async_destroy, NULL, 0,
    appsvc_async_faces, ARRAY_SIZE( appsvc_async_faces ),
};

static const GUID IID_IReferenceTrackerTarget_local =
    { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };

static HRESULT WINAPI appsvc_async_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    static const GUID IID_IMarshal_local =
        { 0x00000003, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    struct appsvc_async *impl = CONTAINING_RECORD( obj, struct appsvc_async, core );

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget_local ))
        return RoapiGetTrackerFace( obj->base, 20, 0, out );
    if (IsEqualGUID( iid, &IID_IMarshal_local ))
    {
        if (out) *out = NULL;
        return E_NOINTERFACE;
    }
    if (out) *out = (void *)&impl->vtbl;
    winrt_obj_addref( obj );
    return S_OK;
}

static inline struct appsvc_async *appsvc_async_from_info( void *iface )
{
    return (struct appsvc_async *)((char *)iface - offsetof( struct appsvc_async, vtbl_info ));
}

static HRESULT WINAPI appsvc_async_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct appsvc_async *impl = iface;

    if (!out) return E_POINTER;
    TRACE( "op QI: iid %s\n", debugstr_guid( iid ) );
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI appsvc_async_AddRef( void *iface )
{
    struct appsvc_async *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI appsvc_async_Release( void *iface )
{
    struct appsvc_async *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI appsvc_async_GetIids( void *iface, ULONG *c, IID **iids )
{
    return winrt_obj_get_iids( &appsvc_async_type, c, iids );
}
static HRESULT WINAPI appsvc_async_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.Foundation.IAsyncOperation`1<Windows.ApplicationModel.AppService.AppServiceConnectionStatus>";
    return WindowsCreateString( cls, ARRAYSIZE( cls ) - 1, name );
}
static HRESULT WINAPI appsvc_async_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
/* Born-completed IAsyncOperations on Windows never invoke the handler inside
 * put_Completed: CoreRT's await glue still attaches state after that call
 * returns, and an inline fire races it (WinStore.App+0x1c69560 NRE).  Queue
 * the handler and fire it at the first getter call, when the await is fully
 * attached — matching the SchedulerXxx/TP-deferred Windows semantics. */
static void appsvc_async_fire( struct appsvc_async *impl )
{
    void *handler = impl->pending_handler;
    void **vtbl;
    HRESULT (STDMETHODCALLTYPE *invoke)( void *, void *, UINT32 );

    if (!handler)
    {
        TRACE( "fire: no queued handler\n" );
        return;
    }
    impl->pending_handler = NULL;
    vtbl = *(void ***)handler;
    invoke = (void *)vtbl[3];
    TRACE( "fire: handler %p vtbl %p invoke %p op %p\n", handler, vtbl, invoke, &impl->vtbl );
    if (invoke) invoke( handler, &impl->vtbl, 1 /* AsyncStatus_Completed */ );
    TRACE( "fire: handler invoke returned\n" );
    ((ULONG (STDMETHODCALLTYPE *)( void * ))vtbl[2])( handler ); /* Release queued ref */
}
static HRESULT WINAPI appsvc_async_put_Completed( void *iface, void *handler )
{
    struct appsvc_async *impl = iface;
    /* born-completed: queue the handler, fire it at the first getter */
    TRACE( "put_Completed: op %p handler %p\n", iface, handler );
    if (handler)
    {
        impl->pending_handler = handler;
        ((ULONG (STDMETHODCALLTYPE *)( void * ))(*(void ***)handler)[1])( handler ); /* AddRef */
    }
    return S_OK;
}
static HRESULT WINAPI appsvc_async_get_Completed( void *iface, void **handler )
{
    TRACE( "get_Completed: op %p\n", iface );
    appsvc_async_fire( iface );
    if (handler) *handler = NULL;
    return S_OK;
}
static HRESULT WINAPI appsvc_async_GetResults( void *iface, LONG *value )
{
    TRACE( "GetResults: op %p\n", iface );
    appsvc_async_fire( iface );
    /* AppServiceConnectionStatus::Success = 0 */
    if (value) *value = 0;
    return S_OK;
}

/* IAsyncInfo face */
static HRESULT WINAPI appsvc_async_info_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct appsvc_async *impl = appsvc_async_from_info( iface );

    if (!out) return E_POINTER;
    TRACE( "op QI: iid %s\n", debugstr_guid( iid ) );
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI appsvc_async_info_AddRef( void *iface )
{
    return winrt_obj_addref( &appsvc_async_from_info( iface )->core );
}
static ULONG WINAPI appsvc_async_info_Release( void *iface )
{
    return winrt_obj_release( &appsvc_async_from_info( iface )->core );
}
static HRESULT WINAPI appsvc_async_info_GetIids( void *iface, ULONG *c, IID **iids )
{
    return appsvc_async_GetIids( appsvc_async_from_info( iface ), c, iids );
}
static HRESULT WINAPI appsvc_async_info_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return appsvc_async_GetRuntimeClassName( appsvc_async_from_info( iface ), name );
}
static HRESULT WINAPI appsvc_async_info_GetTrustLevel( void *iface, TrustLevel *level )
{
    return appsvc_async_GetTrustLevel( appsvc_async_from_info( iface ), level );
}
static HRESULT WINAPI appsvc_async_get_Id( void *iface, UINT32 *id )
{
    appsvc_async_fire( appsvc_async_from_info( iface ) );
    if (id) *id = 1;
    return S_OK;
}
static HRESULT WINAPI appsvc_async_get_Status( void *iface, UINT32 *status )
{
    TRACE( "get_Status: op %p\n", iface );
    appsvc_async_fire( appsvc_async_from_info( iface ) );
    if (status) *status = 1; /* AsyncStatus::Completed */
    return S_OK;
}
static HRESULT WINAPI appsvc_async_get_ErrorCode( void *iface, HRESULT *code )
{
    appsvc_async_fire( appsvc_async_from_info( iface ) );
    if (code) *code = S_OK;
    return S_OK;
}
static HRESULT WINAPI appsvc_async_Cancel( void *iface )
{
    appsvc_async_fire( appsvc_async_from_info( iface ) );
    return S_OK;
}
static HRESULT WINAPI appsvc_async_Close( void *iface )
{
    appsvc_async_fire( appsvc_async_from_info( iface ) );
    return S_OK;
}

static const void *appsvc_async_vtbl[] =
{
    appsvc_async_QueryInterface,
    appsvc_async_AddRef,
    appsvc_async_Release,
    appsvc_async_GetIids,
    appsvc_async_GetRuntimeClassName,
    appsvc_async_GetTrustLevel,
    appsvc_async_put_Completed,
    appsvc_async_get_Completed,
    appsvc_async_GetResults,
};
static const void *appsvc_async_info_vtbl[] =
{
    appsvc_async_info_QueryInterface,
    appsvc_async_info_AddRef,
    appsvc_async_info_Release,
    appsvc_async_info_GetIids,
    appsvc_async_info_GetRuntimeClassName,
    appsvc_async_info_GetTrustLevel,
    appsvc_async_get_Id,
    appsvc_async_get_Status,
    appsvc_async_get_ErrorCode,
    appsvc_async_Cancel,
    appsvc_async_Close,
};

/* ------------------------------------------------------- connection object */

struct app_service_connection
{
    const void *vtbl;          /* IAppServiceConnection */
    const void *vtbl_closable; /* IClosable */
    struct winrt_obj core;
    HSTRING app_service_name;
    HSTRING package_family_name;
};

static void WINAPI app_service_connection_destroy( struct winrt_obj *obj )
{
    struct app_service_connection *impl = CONTAINING_RECORD( obj, struct app_service_connection, core );
    if (impl->app_service_name) WindowsDeleteString( impl->app_service_name );
    if (impl->package_family_name) WindowsDeleteString( impl->package_family_name );
    free( impl );
}

static const struct winrt_flat_face_entry app_service_connection_faces[] =
{
    { &IID_IAppServiceConnection, offsetof( struct app_service_connection, vtbl ) },
    { &IID___x_ABI_CWindows_CFoundation_CIClosable, offsetof( struct app_service_connection, vtbl_closable ) },
};
static const struct winrt_type app_service_connection_type =
{
    "Windows.ApplicationModel.AppService.AppServiceConnection",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, app_service_connection_destroy, NULL, 0,
    app_service_connection_faces, ARRAY_SIZE( app_service_connection_faces ),
};

static HRESULT WINAPI app_service_connection_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget_local ))
        return RoapiGetTrackerFace( obj->base, 20, 0, out );
    if (out) *out = NULL;
    return E_NOINTERFACE;
}

static inline struct app_service_connection *appsvc_closable_from_iface( void *iface )
{
    return (struct app_service_connection *)((char *)iface - offsetof( struct app_service_connection, vtbl_closable ));
}

static HRESULT WINAPI appsvc_connection_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct app_service_connection *impl = CONTAINING_RECORD( iface, struct app_service_connection, vtbl );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

struct appsvc_factory_obj
{
    IActivationFactory IActivationFactory_iface;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry appsvc_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct appsvc_factory_obj, IActivationFactory_iface ) },
};
static const struct winrt_type appsvc_factory_type =
{
    "Windows.ApplicationModel.AppService.AppServiceConnection",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    appsvc_factory_faces, ARRAY_SIZE( appsvc_factory_faces ),
};

static HRESULT WINAPI appsvc_factory_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget_local ))
        return RoapiGetTrackerFace( NULL, 20, 0, out );
    if (out) *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI appsvc_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct appsvc_factory_obj *impl = CONTAINING_RECORD( iface, struct appsvc_factory_obj, IActivationFactory_iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI appsvc_factory_AddRef( void *iface )
{
    struct appsvc_factory_obj *impl = CONTAINING_RECORD( iface, struct appsvc_factory_obj, IActivationFactory_iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI appsvc_factory_Release( void *iface )
{
    struct appsvc_factory_obj *impl = CONTAINING_RECORD( iface, struct appsvc_factory_obj, IActivationFactory_iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI appsvc_factory_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &appsvc_factory_type, count, iids );
}
static ULONG WINAPI appsvc_connection_AddRef( void *iface )
{
    struct app_service_connection *impl = CONTAINING_RECORD( iface, struct app_service_connection, vtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI appsvc_connection_Release( void *iface )
{
    struct app_service_connection *impl = CONTAINING_RECORD( iface, struct app_service_connection, vtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI appsvc_connection_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &app_service_connection_type, count, iids );
}
static HRESULT WINAPI appsvc_connection_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( CLASS_NAME, ARRAYSIZE( CLASS_NAME ) - 1, name );
}
static HRESULT WINAPI appsvc_connection_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI appsvc_connection_get_AppServiceName( void *iface, HSTRING *value )
{
    struct app_service_connection *impl = iface;
    TRACE( "iface %p, value %p -> %s.\n", iface, value,
           impl->app_service_name ? debugstr_hstring( impl->app_service_name ) : "(null)" );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->app_service_name, value );
}
static HRESULT appsvc_store_string( HSTRING value, HSTRING *field )
{
    HSTRING copy = NULL;
    HRESULT hr = S_OK;
    if (value && FAILED( (hr = WindowsDuplicateString( value, &copy )) )) return hr;
    if (*field) WindowsDeleteString( *field );
    *field = copy;
    return S_OK;
}
static HRESULT WINAPI appsvc_connection_put_AppServiceName( void *iface, HSTRING value )
{
    struct app_service_connection *impl = iface;
    TRACE( "iface %p, value %s.\n", iface, debugstr_hstring( value ) );
    return appsvc_store_string( value, &impl->app_service_name );
}
static HRESULT WINAPI appsvc_connection_get_PackageFamilyName( void *iface, HSTRING *value )
{
    struct app_service_connection *impl = iface;
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->package_family_name, value );
}
static HRESULT WINAPI appsvc_connection_put_PackageFamilyName( void *iface, HSTRING value )
{
    struct app_service_connection *impl = iface;
    return appsvc_store_string( value, &impl->package_family_name );
}
static HRESULT WINAPI appsvc_connection_OpenAsync( void *iface, void **operation )
{
    struct appsvc_async *impl;
    TRACE( "iface %p, operation %p\n", iface, operation );
    if (!operation) return E_POINTER;
    if (!(impl = calloc( 1, sizeof( *impl ) ))) return E_OUTOFMEMORY;
    impl->vtbl = appsvc_async_vtbl;
    impl->vtbl_info = appsvc_async_info_vtbl;
    winrt_obj_init_flat( &impl->core, &appsvc_async_type, &impl->vtbl );
    impl->core.tracker_face = appsvc_async_tracker_face;
    *operation = impl;
    return S_OK;
}
/* The AppServiceResponse face the store's SendMessageAsync await reads:
 * Status = Success, Message = an empty PropertySet (the store's handler
 * walks the message keys and takes its no-data path on the empty set).
 * The shared LONG-typed operation's GetResults wrote 0 into the
 * AppServiceResponse* pointer slot and the store's deref NRE'd
 * (WinStore.App+0x1c6aa40, cycle-90). */
/* The Windows contract GUID (the ExclusiveTo IAppServiceResponse,
 * UniversalApiContract 1.0): the store's projected cast QIs THIS IID —
 * our former local GUID rejected the cast and the store's deref NRE'd. */
static const GUID IID_IAppServiceResponse_local =
    { 0x8d503cec, 0x9aa3, 0x4e68, { 0x95, 0x59, 0x9d, 0xe6, 0x3e, 0x37, 0x2c, 0xe4 } };

struct appsvc_response
{
    const void *vtbl;
    struct winrt_obj core;
};
static const void *appsvc_response_vtbl[];

static const struct winrt_flat_face_entry appsvc_response_faces[] =
{
    { &IID_IAppServiceResponse_local, offsetof( struct appsvc_response, vtbl ) },
};
static const GUID *const appsvc_response_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type appsvc_response_type =
{
    "Windows.ApplicationModel.AppService.AppServiceResponse",
    NULL, 0, WINRT_FLAG_FLAT,
    NULL, NULL, appsvc_response_reject_iids, ARRAY_SIZE( appsvc_response_reject_iids ),
    appsvc_response_faces, ARRAY_SIZE( appsvc_response_faces ),
};

static HRESULT WINAPI appsvc_response_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct appsvc_response *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI appsvc_response_AddRef( void *iface )
{ return winrt_obj_addref( &((struct appsvc_response *)iface)->core ); }
static ULONG WINAPI appsvc_response_Release( void *iface )
{ return winrt_obj_release( &((struct appsvc_response *)iface)->core ); }
static HRESULT WINAPI appsvc_response_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &appsvc_response_type, c, i );
}
static HRESULT WINAPI appsvc_response_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.ApplicationModel.AppService.AppServiceResponse";
    return WindowsCreateString( cls, ARRAYSIZE( cls ) - 1, n );
}
static HRESULT WINAPI appsvc_response_GetTrustLevel( void *iface, TrustLevel *l )
{ if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI appsvc_response_get_Status( void *iface, LONG *status )
{
    /* AppServiceResponseStatus::Success = 0 */
    if (status) *status = 0;
    return S_OK;
}
static HRESULT WINAPI appsvc_response_get_Message( void *iface, void **valueset )
{
    static const WCHAR propset_cls[] = L"Windows.Foundation.Collections.PropertySet";
    HSTRING cls;
    IInspectable *propset = NULL;
    HRESULT hr;
    if (!valueset) return E_POINTER;
    *valueset = NULL;
    if (FAILED((hr = WindowsCreateString( propset_cls, ARRAY_SIZE( propset_cls ) - 1, &cls ))))
        return hr;
    hr = RoActivateInstance( cls, &propset );
    WindowsDeleteString( cls );
    if (SUCCEEDED(hr)) *valueset = propset;
    return hr;
}
static HRESULT WINAPI appsvc_response_Close( void *iface ) { return S_OK; }

static const void *appsvc_response_vtbl[] =
{
    appsvc_response_QueryInterface,
    appsvc_response_AddRef,
    appsvc_response_Release,
    appsvc_response_GetIids,
    appsvc_response_GetRuntimeClassName,
    appsvc_response_GetTrustLevel,
    appsvc_response_get_Message,   /* the contract order: Message then Status */
    appsvc_response_get_Status,
    appsvc_response_Close,
};

static struct appsvc_response appsvc_response_instance = { appsvc_response_vtbl };

/* The SendMessageAsync operation: IAsyncOperation<AppServiceResponse*>
 * (the GetResults returns the response OBJECT, not the status long). */
struct appsvc_send_async
{
    const void *vtbl;
    struct winrt_obj core;
    void *pending_handler;
};
static const void *appsvc_send_async_vtbl[];

static const struct winrt_flat_face_entry appsvc_send_async_faces[] =
{
    { NULL, offsetof( struct appsvc_send_async, vtbl ) },
};
static const GUID *const appsvc_send_async_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type appsvc_send_async_type =
{
    "Windows.Foundation.IAsyncOperation",
    NULL, 0, WINRT_FLAG_FLAT,
    NULL, NULL,
    appsvc_send_async_reject_iids, ARRAY_SIZE( appsvc_send_async_reject_iids ),
    appsvc_send_async_faces, ARRAY_SIZE( appsvc_send_async_faces ),
};

static HRESULT WINAPI appsvc_send_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct appsvc_send_async *impl = iface;
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI appsvc_send_AddRef( void *iface )
{ return winrt_obj_addref( &((struct appsvc_send_async *)iface)->core ); }
static ULONG WINAPI appsvc_send_Release( void *iface )
{ return winrt_obj_release( &((struct appsvc_send_async *)iface)->core ); }
static HRESULT WINAPI appsvc_send_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &appsvc_send_async_type, c, i );
}
static HRESULT WINAPI appsvc_send_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.IAsyncOperation`1<Windows.ApplicationModel.AppService.AppServiceResponse>";
    return WindowsCreateString( cls, ARRAYSIZE( cls ) - 1, n );
}
static HRESULT WINAPI appsvc_send_GetTrustLevel( void *iface, TrustLevel *l )
{ if (l) *l = BaseTrust; return S_OK; }
static void appsvc_send_fire( struct appsvc_send_async *impl )
{
    void *handler = impl->pending_handler;
    void **vtbl;
    HRESULT (STDMETHODCALLTYPE *invoke)( void *, void *, UINT32 );

    if (!handler) return;
    impl->pending_handler = NULL;
    vtbl = *(void ***)handler;
    invoke = (void *)vtbl[3];
    if (invoke) invoke( handler, &appsvc_response_instance.vtbl, 1 /* AsyncStatus_Completed */ );
    ((ULONG (STDMETHODCALLTYPE *)( void * ))vtbl[2])( handler );
}
static HRESULT WINAPI appsvc_send_put_Completed( void *iface, void *handler )
{
    struct appsvc_send_async *impl = iface;
    if (handler)
    {
        impl->pending_handler = handler;
        ((ULONG (STDMETHODCALLTYPE *)( void * ))(*(void ***)handler)[1])( handler );
    }
    return S_OK;
}
static HRESULT WINAPI appsvc_send_get_Completed( void *iface, void **handler )
{
    struct appsvc_send_async *impl = iface;
    appsvc_send_fire( impl );
    if (handler) *handler = NULL;
    return S_OK;
}
static HRESULT WINAPI appsvc_send_GetResults( void *iface, void **response )
{
    struct appsvc_send_async *impl = iface;
    appsvc_send_fire( impl );
    if (response) *response = &appsvc_response_instance;
    return S_OK;
}
static HRESULT WINAPI appsvc_send_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI appsvc_send_Close( void *iface ) { return S_OK; }

static const void *appsvc_send_async_vtbl[] =
{
    appsvc_send_QueryInterface,
    appsvc_send_AddRef,
    appsvc_send_Release,
    appsvc_send_GetIids,
    appsvc_send_GetRuntimeClassName,
    appsvc_send_GetTrustLevel,
    appsvc_send_put_Completed,
    appsvc_send_get_Completed,
    appsvc_send_GetResults,
    appsvc_send_Cancel,
    appsvc_send_Close,
};

static struct appsvc_send_async appsvc_send_instance = { appsvc_send_async_vtbl };

static HRESULT WINAPI appsvc_connection_SendMessageAsync( void *iface, void *message, void **operation )
{
    TRACE( "iface %p, message %p, operation %p\n", iface, message, operation );
    if (!operation) return E_POINTER;
    /* The store's await reads the RESPONSE object from this operation's
     * GetResults; the shared LONG-typed operation wrote 0 into the
     * AppServiceResponse* slot and the store's deref NRE'd (cycle-90). */
    *operation = &appsvc_send_instance;
    return S_OK;
}
static HRESULT WINAPI appsvc_connection_add_RequestReceived( void *iface, void *handler, EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p\n", iface, handler, token );
    if (token) { token->value = 1; }
    return S_OK;
}
static HRESULT WINAPI appsvc_connection_remove_RequestReceived( void *iface, EventRegistrationToken token )
{
    return S_OK;
}
static HRESULT WINAPI appsvc_connection_add_ServiceClosed( void *iface, void *handler, EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p\n", iface, handler, token );
    if (token) { token->value = 2; }
    return S_OK;
}
static HRESULT WINAPI appsvc_connection_remove_ServiceClosed( void *iface, EventRegistrationToken token )
{
    return S_OK;
}

static const void *appsvc_connection_vtbl[] =
{
    appsvc_connection_QueryInterface,
    appsvc_connection_AddRef,
    appsvc_connection_Release,
    appsvc_connection_GetIids,
    appsvc_connection_GetRuntimeClassName,
    appsvc_connection_GetTrustLevel,
    appsvc_connection_get_AppServiceName,
    appsvc_connection_put_AppServiceName,
    appsvc_connection_get_PackageFamilyName,
    appsvc_connection_put_PackageFamilyName,
    appsvc_connection_OpenAsync,
    appsvc_connection_SendMessageAsync,
    appsvc_connection_add_RequestReceived,
    appsvc_connection_remove_RequestReceived,
    appsvc_connection_add_ServiceClosed,
    appsvc_connection_remove_ServiceClosed,
};

/* IClosable face: IInspectable(0-3) + Close(4) */
static HRESULT WINAPI appsvc_closable_QueryInterface( void *iface, REFIID iid, void **out )
{
    return appsvc_connection_QueryInterface( appsvc_closable_from_iface( iface ), iid, out );
}
static ULONG WINAPI appsvc_closable_AddRef( void *iface )
{
    return appsvc_connection_AddRef( appsvc_closable_from_iface( iface ) );
}
static ULONG WINAPI appsvc_closable_Release( void *iface )
{
    return appsvc_connection_Release( appsvc_closable_from_iface( iface ) );
}
static HRESULT WINAPI appsvc_closable_GetIids( void *iface, ULONG *count, IID **iids )
{
    return appsvc_connection_GetIids( appsvc_closable_from_iface( iface ), count, iids );
}
static HRESULT WINAPI appsvc_closable_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.Foundation.IClosable";
    return WindowsCreateString( cls, ARRAYSIZE( cls ) - 1, name );
}
static HRESULT WINAPI appsvc_closable_GetTrustLevel( void *iface, TrustLevel *level )
{
    return appsvc_connection_GetTrustLevel( appsvc_closable_from_iface( iface ), level );
}
static HRESULT WINAPI appsvc_closable_Close( void *iface )
{
    TRACE( "iface %p\n", iface );
    return S_OK;
}

static const void *appsvc_closable_vtbl[] =
{
    appsvc_closable_QueryInterface,
    appsvc_closable_AddRef,
    appsvc_closable_Release,
    appsvc_closable_GetIids,
    appsvc_closable_GetRuntimeClassName,
    appsvc_closable_GetTrustLevel,
    appsvc_closable_Close,
};

/* -------------------------------------------------------------- the factory */

static HRESULT WINAPI appsvc_factory_ActivateInstance( void *iface, IInspectable **instance )
{
    struct app_service_connection *impl;
    TRACE( "iface %p, instance %p\n", iface, instance );
    if (!instance) return E_POINTER;
    if (!(impl = calloc( 1, sizeof( *impl ) ))) return E_OUTOFMEMORY;
    impl->vtbl = appsvc_connection_vtbl;
    impl->vtbl_closable = appsvc_closable_vtbl;
    winrt_obj_init_flat( &impl->core, &app_service_connection_type, &impl->vtbl );
    impl->core.tracker_face = app_service_connection_tracker_face;
    *instance = (IInspectable *)impl;
    return S_OK;
}

static const void *appsvc_factory_vtbl[] =
{
    appsvc_factory_QueryInterface,
    appsvc_factory_AddRef,
    appsvc_factory_Release,
    appsvc_factory_GetIids,
    appsvc_connection_GetRuntimeClassName,
    appsvc_connection_GetTrustLevel,
    appsvc_factory_ActivateInstance,
};

static struct appsvc_factory_obj app_service_connection_factory =
{
    { (const IActivationFactoryVtbl *)appsvc_factory_vtbl }
};

void appservice_object_init( void )
{
    winrt_obj_init_flat_refs( &appsvc_response_instance.core, &appsvc_response_type,
                              &appsvc_response_instance.vtbl, 1 );
    winrt_obj_init_flat_refs( &appsvc_send_instance.core, &appsvc_send_async_type,
                              &appsvc_send_instance.vtbl, 1 );
    winrt_obj_init_flat_refs( &app_service_connection_factory.core, &appsvc_factory_type,
                              &app_service_connection_factory.IActivationFactory_iface, 1 );
    app_service_connection_factory.core.tracker_face = appsvc_factory_tracker_face;
}

HRESULT WINAPI appservice_get_activation_factory( const WCHAR *class_name, IActivationFactory **factory )
{
    if (!wcscmp( class_name, CLASS_NAME ))
    {
        IActivationFactory_QueryInterface( &app_service_connection_factory.IActivationFactory_iface,
                                           &IID_IActivationFactory, (void **)factory );
        return S_OK;
    }
    return E_NOINTERFACE;
}
