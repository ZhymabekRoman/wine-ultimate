/* WinRT Windows.ApplicationModel Implementation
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

#include "initguid.h"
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

/* StartupTask implementation */
static const void *startup_task_vtbl[];
static const void *startup_task_factory_vtbl[];
static const void *startup_task_async_vtbl[];

struct startup_task_async
{
    const void *vtbl;
    const void *vtbl_async_info;
    struct winrt_obj core;
    void *pending_handler;   /* queued by put_Completed, fired at the first getter */
};

static const struct winrt_flat_face_entry startup_task_async_faces[] =
{
    { NULL, offsetof( struct startup_task_async, vtbl ) },
    { &IID_IAsyncInfo, offsetof( struct startup_task_async, vtbl_async_info ) },
};
static const GUID *const startup_task_async_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerManager_local,
    &IID_IReferenceTrackerTarget_local,
    &IID_IMarshal,
    &IID_IWeakReferenceSource_local,
};
static const struct winrt_type startup_task_async_type =
{
    "Windows.Foundation.IAsyncOperation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_FIXED,
    NULL, NULL, startup_task_async_reject_iids, ARRAY_SIZE( startup_task_async_reject_iids ),
    startup_task_async_faces, ARRAY_SIZE( startup_task_async_faces ),
};

static HRESULT WINAPI startup_task_async_any_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct startup_task_async *async = CONTAINING_RECORD( obj, struct startup_task_async, core );
    if (out) *out = (void *)&async->vtbl;
    winrt_obj_addref( obj );
    return S_OK;
}

static inline struct startup_task_async *startup_task_async_from_info( void *iface )
{
    return (struct startup_task_async *)((char *)iface - offsetof(struct startup_task_async, vtbl_async_info));
}

static inline struct startup_task_async *startup_task_async_from_op( void *iface )
{
    return (struct startup_task_async *)((char *)iface - offsetof(struct startup_task_async, vtbl));
}

struct startup_task_obj
{
    const void *vtbl;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry startup_task_faces[] =
{
    { NULL, offsetof( struct startup_task_obj, vtbl ) },
};
static const struct winrt_type startup_task_type =
{
    "Windows.ApplicationModel.StartupTask",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    startup_task_faces, ARRAY_SIZE( startup_task_faces ),
};

static HRESULT WINAPI startup_task_any_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct startup_task_obj *impl = CONTAINING_RECORD( obj, struct startup_task_obj, core );
    if (out) *out = (void *)&impl->vtbl;
    winrt_obj_addref( obj );
    return S_OK;
}

static struct startup_task_obj startup_task_obj;

/* Born-completed IAsyncOperations on Windows never invoke the handler inside
 * put_Completed (SchedulerXxx/TP defer it): CoreRT's await glue attaches state
 * after that call returns, and an inline fire races it.  Queue the handler and
 * fire it at the first getter call, when the await is fully attached. */
static void startup_task_async_fire( struct startup_task_async *async )
{
    void *handler = async->pending_handler;
    void **vtbl;
    HRESULT (STDMETHODCALLTYPE *invoke)( void *, void *, UINT32 );

    if (!handler) return;
    async->pending_handler = NULL;
    vtbl = *(void ***)handler;
    invoke = (void *)vtbl[3];
    if (invoke) invoke( handler, &async->vtbl, 1 /* Completed */ );
}

static HRESULT WINAPI startup_task_async_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct startup_task_async *impl = startup_task_async_from_op( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI startup_task_async_AddRef( void *iface )
{
    return winrt_obj_addref( &startup_task_async_from_op( iface )->core );
}
static ULONG WINAPI startup_task_async_Release( void *iface )
{
    return winrt_obj_release( &startup_task_async_from_op( iface )->core );
}
static HRESULT WINAPI startup_task_async_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &startup_task_async_type, c, i );
}
static HRESULT WINAPI startup_task_async_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.IAsyncOperation";
    return WindowsCreateString( cls, ARRAYSIZE(cls) - 1, n );
}
static HRESULT WINAPI startup_task_async_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI startup_task_async_put_Completed( void *iface, void *handler )
{
    /* born-completed: queue the handler, fire it at the first getter */
    startup_task_async_from_op( iface )->pending_handler = handler;
    return S_OK;
}
static HRESULT WINAPI startup_task_async_get_Completed( void *iface, void **handler )
{
    startup_task_async_fire( startup_task_async_from_op( iface ) );
    if (handler) *handler = NULL;
    return S_OK;
}
static HRESULT WINAPI startup_task_async_GetResults( void *iface, void **results )
{
    startup_task_async_fire( startup_task_async_from_op( iface ) );
    if (results) *results = (void *)&startup_task_obj;
    return S_OK;
}
static HRESULT WINAPI startup_task_async_get_Id( void *iface, UINT32 *id )
{
    startup_task_async_fire( startup_task_async_from_info( iface ) );
    if (id) *id = 1;
    return S_OK;
}
static HRESULT WINAPI startup_task_async_get_Status( void *iface, UINT32 *status )
{
    startup_task_async_fire( startup_task_async_from_info( iface ) );
    if (status) *status = 1 /* Completed */;
    return S_OK;
}
static HRESULT WINAPI startup_task_async_get_ErrorCode( void *iface, HRESULT *code )
{
    startup_task_async_fire( startup_task_async_from_info( iface ) );
    if (code) *code = S_OK;
    return S_OK;
}
static HRESULT WINAPI startup_task_async_Cancel( void *iface )
{
    startup_task_async_fire( startup_task_async_from_info( iface ) );
    return S_OK;
}
static HRESULT WINAPI startup_task_async_Close( void *iface )
{
    startup_task_async_fire( startup_task_async_from_info( iface ) );
    return S_OK;
}

static HRESULT WINAPI startup_task_async_info_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct startup_task_async *impl = startup_task_async_from_info( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI startup_task_async_info_AddRef( void *iface )
{
    return winrt_obj_addref( &startup_task_async_from_info( iface )->core );
}
static ULONG WINAPI startup_task_async_info_Release( void *iface )
{
    return winrt_obj_release( &startup_task_async_from_info( iface )->core );
}
static HRESULT WINAPI startup_task_async_info_GetIids( void *iface, ULONG *c, IID **i )
{
    return startup_task_async_GetIids( startup_task_async_from_info( iface ), c, i );
}
static HRESULT WINAPI startup_task_async_info_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return startup_task_async_GetRuntimeClassName( startup_task_async_from_info( iface ), n );
}
static HRESULT WINAPI startup_task_async_info_GetTrustLevel( void *iface, TrustLevel *l )
{
    return startup_task_async_GetTrustLevel( startup_task_async_from_info( iface ), l );
}

static const void *startup_task_async_vtbl[] =
{
    startup_task_async_QueryInterface,
    startup_task_async_AddRef,
    startup_task_async_Release,
    startup_task_async_GetIids,
    startup_task_async_GetRuntimeClassName,
    startup_task_async_GetTrustLevel,
    startup_task_async_put_Completed,
    startup_task_async_get_Completed,
    startup_task_async_GetResults,
};

static const void *startup_task_async_info_vtbl[] =
{
    startup_task_async_info_QueryInterface,
    startup_task_async_info_AddRef,
    startup_task_async_info_Release,
    startup_task_async_info_GetIids,
    startup_task_async_info_GetRuntimeClassName,
    startup_task_async_info_GetTrustLevel,
    startup_task_async_get_Id,
    startup_task_async_get_Status,
    startup_task_async_get_ErrorCode,
    startup_task_async_Cancel,
    startup_task_async_Close,
};

static struct startup_task_async startup_task_async_inst = { startup_task_async_vtbl, startup_task_async_info_vtbl };

static HRESULT WINAPI startup_task_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct startup_task_obj *impl = CONTAINING_RECORD( iface, struct startup_task_obj, vtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI startup_task_AddRef( void *iface )
{
    struct startup_task_obj *impl = CONTAINING_RECORD( iface, struct startup_task_obj, vtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI startup_task_Release( void *iface )
{
    struct startup_task_obj *impl = CONTAINING_RECORD( iface, struct startup_task_obj, vtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI startup_task_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &startup_task_type, c, i );
}
static HRESULT WINAPI startup_task_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.ApplicationModel.StartupTask";
    return WindowsCreateString( cls, ARRAYSIZE(cls) - 1, n );
}
static HRESULT WINAPI startup_task_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI startup_task_RequestEnableAsync( void *iface, void **op )
{
    if (!op) return E_POINTER;
    *op = &startup_task_async_inst;
    startup_task_async_AddRef( *op );
    return S_OK;
}
static HRESULT WINAPI startup_task_Disable( void *iface ) { return S_OK; }
static HRESULT WINAPI startup_task_get_State( void *iface, DWORD *state )
{
    if (state) *state = 2 /* StartupTaskState_Enabled */;
    return S_OK;
}
static HRESULT WINAPI startup_task_get_TaskId( void *iface, HSTRING *id )
{
    WCHAR exe_buf[MAX_PATH], *dot;
    const WCHAR *base;
    DWORD len;

    if (!id) return E_POINTER;
    len = GetModuleFileNameW( NULL, exe_buf, ARRAY_SIZE(exe_buf) );
    if (len && len < ARRAY_SIZE(exe_buf))
    {
        base = wcsrchr( exe_buf, '\\' );
        base = base ? base + 1 : exe_buf;
        if ((dot = wcsrchr( (WCHAR *)base, '.' ))) *dot = 0;
        if (base[0]) return WindowsCreateString( base, wcslen( base ), id );
    }
    return WindowsCreateString( L"StartupTask", 11, id );
}

static const void *startup_task_vtbl[] =
{
    startup_task_QueryInterface,
    startup_task_AddRef,
    startup_task_Release,
    startup_task_GetIids,
    startup_task_GetRuntimeClassName,
    startup_task_GetTrustLevel,
    startup_task_RequestEnableAsync,
    startup_task_Disable,
    startup_task_get_State,
    startup_task_get_TaskId,
};

struct startup_task_factory_obj
{
    const void *vtbl;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry startup_task_factory_faces[] =
{
    { NULL, offsetof( struct startup_task_factory_obj, vtbl ) },
};
static const struct winrt_type startup_task_factory_type =
{
    "Windows.ApplicationModel.StartupTask",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    startup_task_factory_faces, ARRAY_SIZE( startup_task_factory_faces ),
};

static HRESULT WINAPI startup_task_factory_any_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct startup_task_factory_obj *impl = CONTAINING_RECORD( obj, struct startup_task_factory_obj, core );
    if (out) *out = (void *)&impl->vtbl;
    winrt_obj_addref( obj );
    return S_OK;
}

static struct startup_task_factory_obj startup_task_factory;

static HRESULT WINAPI startup_task_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct startup_task_factory_obj *impl = CONTAINING_RECORD( iface, struct startup_task_factory_obj, vtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI startup_task_factory_AddRef( void *iface )
{
    struct startup_task_factory_obj *impl = CONTAINING_RECORD( iface, struct startup_task_factory_obj, vtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI startup_task_factory_Release( void *iface )
{
    struct startup_task_factory_obj *impl = CONTAINING_RECORD( iface, struct startup_task_factory_obj, vtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI startup_task_factory_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &startup_task_factory_type, c, i );
}
static HRESULT WINAPI startup_task_factory_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.ApplicationModel.StartupTask";
    return WindowsCreateString( cls, ARRAYSIZE(cls) - 1, n );
}
static HRESULT WINAPI startup_task_factory_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI startup_task_factory_GetForCurrentPackageAsync( void *iface, void **op )
{
    if (op) *op = &startup_task_async_inst;
    return S_OK;
}
static HRESULT WINAPI startup_task_factory_GetAsync( void *iface, HSTRING taskId, void **op )
{
    TRACE( "iface %p, taskId %s, op %p\n", iface, debugstr_hstring(taskId), op );
    if (op) *op = &startup_task_async_inst;
    return S_OK;
}

static const void *startup_task_factory_vtbl[] =
{
    startup_task_factory_QueryInterface,
    startup_task_factory_AddRef,
    startup_task_factory_Release,
    startup_task_factory_GetIids,
    startup_task_factory_GetRuntimeClassName,
    startup_task_factory_GetTrustLevel,
    startup_task_factory_GetForCurrentPackageAsync,
    startup_task_factory_GetAsync,
};

HRESULT WINAPI DllGetClassObject( REFCLSID clsid, REFIID riid, void **out )
{
    HRESULT hr = appmodel_DllGetClassObject( clsid, riid, out );
    if (hr != CLASS_E_CLASSNOTAVAILABLE) return hr;
    FIXME( "clsid %s, riid %s, out %p stub!\n", debugstr_guid(clsid), debugstr_guid(riid), out );
    return CLASS_E_CLASSNOTAVAILABLE;
}

/* WindowsAppSDK static-class surface ------------------------------------------
 * Microsoft.Windows.ApplicationModel.WindowsAppRuntime.* (DeploymentManager,
 * DeploymentInitializeOptions, DeploymentResult) and Microsoft.Windows.ApplicationModel.
 * DynamicDependency.* (PackageDependency, its context and options classes) are the
 * Windows App SDK bootstrap and framework-package classes; Windows hosts them in
 * Microsoft.WindowsAppRuntime.dll, which has no builtin.  combase routes both
 * namespaces here (roapi.c) and the packaged prefix's ActivatableClassId seeds carry
 * this module as their DllPath, so the apprepository answer and the code route agree.
 * Each class is a static: its factory hands out one QI-everything singleton that
 * reports its own class name; every method slot past IInspectable answers S_OK with a
 * zeroed out-param, the same tolerated shape as the StartupTask object above (the
 * .NET projection reads the defaults and continues; E_NOTIMPL slots are what turn
 * into RaiseFailFastException pairs). */

static const struct winrt_flat_face_entry winappsdk_class_faces[] =
{
    { NULL, offsetof( struct winappsdk_class, vtbl ) },
};
static const GUID *const winappsdk_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerManager_local,
};
static const struct winrt_type winappsdk_class_type =
{
    "Microsoft.Windows.ApplicationModel",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_FIXED,
    NULL, NULL, winappsdk_reject_iids, ARRAY_SIZE( winappsdk_reject_iids ),
    winappsdk_class_faces, ARRAY_SIZE( winappsdk_class_faces ),
};
static const struct winrt_type winappsdk_factory_type =
{
    "Microsoft.Windows.ApplicationModel",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_FIXED,
    NULL, NULL, winappsdk_reject_iids, ARRAY_SIZE( winappsdk_reject_iids ),
    winappsdk_class_faces, ARRAY_SIZE( winappsdk_class_faces ),
};

HRESULT WINAPI winappsdk_class_any_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct winappsdk_class *cls = CONTAINING_RECORD( obj, struct winappsdk_class, core );
    if (out) *out = (void *)&cls->vtbl;
    winrt_obj_addref( obj );
    return S_OK;
}

void winappsdk_class_flat_init( struct winappsdk_class *cls, const struct winrt_type *type, LONG refs )
{
    winrt_obj_init_flat_refs( &cls->core, type, &cls->vtbl, refs );
    cls->core.tracker_face = winappsdk_class_any_face;
}

void winappsdk_class_object_init( struct winappsdk_class *cls )
{
    winappsdk_class_flat_init( cls, &winappsdk_class_type, 1 );
}

void winappsdk_factory_object_init( struct winappsdk_factory *factory )
{
    winrt_obj_init_flat_refs( &factory->core, &winappsdk_factory_type, &factory->vtbl, 1 );
    factory->core.tracker_face = winappsdk_class_any_face;
}

HRESULT WINAPI winappsdk_class_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winappsdk_class *cls = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &cls->core, cls->core.base, iid, out );
}

HRESULT WINAPI winappsdk_QueryInterface( void *iface, REFIID iid, void **out )
{
    return winappsdk_class_QueryInterface( iface, iid, out );
}

/* The shared wrappers serve both winappsdk_class and winappsdk_factory
 * custom vtbls: the two layouts agree up to core (vtbl, pointer, core). */
static inline struct winrt_obj *winappsdk_core_of( void *iface )
{
    return (struct winrt_obj *)((char *)iface + offsetof( struct winappsdk_class, core ));
}

ULONG WINAPI winappsdk_AddRef( void *iface ) { return winrt_obj_addref( winappsdk_core_of( iface ) ); }
ULONG WINAPI winappsdk_Release( void *iface ) { return winrt_obj_release( winappsdk_core_of( iface ) ); }
HRESULT WINAPI winappsdk_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &winappsdk_class_type, c, i );
}
HRESULT WINAPI winappsdk_GetRuntimeClassName( void *iface, HSTRING *n )
{
    struct winappsdk_class *cls = iface;
    return WindowsCreateString( cls->name, lstrlenW( cls->name ), n );
}
HRESULT WINAPI winappsdk_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
HRESULT WINAPI winappsdk_zero_out( void *iface, void *out )
{
    if (out) *(void **)out = NULL;
    return S_OK;
}
const void *winappsdk_class_vtbl[] =
{
    winappsdk_class_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
};

HRESULT WINAPI winappsdk_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winappsdk_factory *factory = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &factory->core, factory->core.base, iid, out );
}

HRESULT WINAPI winappsdk_factory_ActivateInstance( void *iface, IInspectable **instance )
{
    struct winappsdk_factory *f = iface;
    if (!instance) return E_POINTER;
    *instance = (IInspectable *)f->obj;
    return S_OK;
}
HRESULT WINAPI winappsdk_factory_GetRuntimeClassName( void *iface, HSTRING *n )
{
    struct winappsdk_factory *f = iface;
    return WindowsCreateString( f->obj->name, lstrlenW( f->obj->name ), n );
}

const void *winappsdk_factory_vtbl[] =
{
    winappsdk_factory_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_factory_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    winappsdk_factory_ActivateInstance,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
    winappsdk_zero_out,
};
static const struct
{
    const WCHAR *name;
    IActivationFactory *factory;
}
winappsdk_classes[] =
{
    { L"Microsoft.Windows.ApplicationModel.WindowsAppRuntime.DeploymentManager",
      (IActivationFactory *)&deployment_manager_factory },
    { L"Microsoft.Windows.ApplicationModel.WindowsAppRuntime.DeploymentInitializeOptions",
      (IActivationFactory *)&deployment_init_options_factory },
    { L"Microsoft.Windows.ApplicationModel.WindowsAppRuntime.DeploymentResult",
      (IActivationFactory *)&deployment_result_factory },
    { L"Microsoft.Windows.ApplicationModel.DynamicDependency.PackageDependency",
      (IActivationFactory *)&package_dependency_factory },
    { L"Microsoft.Windows.ApplicationModel.DynamicDependency.PackageDependencyContext",
      (IActivationFactory *)&package_dependency_context_factory },
    { L"Microsoft.Windows.ApplicationModel.DynamicDependency.AddPackageDependencyOptions",
      (IActivationFactory *)&add_package_dependency_options_factory },
    { L"Microsoft.Windows.ApplicationModel.DynamicDependency.CreatePackageDependencyOptions",
      (IActivationFactory *)&create_package_dependency_options_factory },
    { L"Microsoft.Windows.ApplicationModel.DynamicDependency.PackageDependencyRank",
      (IActivationFactory *)&package_dependency_rank_factory },
    { L"Microsoft.Windows.System.EnvironmentManager",
      (IActivationFactory *)&environment_manager_factory },
    { L"Windows.ApplicationModel.Store.Preview.InstallControl.AppInstallManager",
      (IActivationFactory *)&app_install_manager_custom_factory },
    { L"Windows.ApplicationModel.Store.Preview.InstallControl.AppInstallOptions",
      (IActivationFactory *)&app_install_options_factory },
    { L"Windows.ApplicationModel.Store.Preview.InstallControl.AppUpdateOptions",
      (IActivationFactory *)&app_update_options_factory },
    { L"Windows.ApplicationModel.Store.Preview.StoreConfiguration",
      (IActivationFactory *)&store_cfg_factory_instance.vtbl1 },
    { L"Windows.ApplicationModel.Store.Preview.StoreSystemFeature",
      (IActivationFactory *)&store_system_feature_factory },
    { L"Windows.ApplicationModel.Store.Preview.WebAuthenticationCoreManagerHelper",
      (IActivationFactory *)&web_auth_core_helper_factory },
    { L"Windows.ApplicationModel.Store.LicenseManagement.LicenseManager",
      (IActivationFactory *)&license_manager_factory },
    { L"Windows.Services.Store.StoreContext",
      (IActivationFactory *)&store_context_custom_factory },
};
/* Windows.ApplicationModel.UserActivities.UserActivityRequestManager */
struct user_activity_manager_impl
{
    const void *vtbl;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry user_activity_manager_faces[] =
{
    { NULL, offsetof( struct user_activity_manager_impl, vtbl ) },
};
static const GUID *const user_activity_manager_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type user_activity_manager_type =
{
    "Windows.ApplicationModel.UserActivities.UserActivityRequestManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_FIXED,
    NULL, NULL, user_activity_manager_reject_iids, ARRAY_SIZE( user_activity_manager_reject_iids ),
    user_activity_manager_faces, ARRAY_SIZE( user_activity_manager_faces ),
};

static HRESULT WINAPI user_activity_manager_any_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct user_activity_manager_impl *impl = CONTAINING_RECORD( obj, struct user_activity_manager_impl, core );
    if (out) *out = (void *)&impl->vtbl;
    winrt_obj_addref( obj );
    return S_OK;
}

static HRESULT WINAPI user_activity_manager_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct user_activity_manager_impl *impl = CONTAINING_RECORD( iface, struct user_activity_manager_impl, vtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI user_activity_manager_AddRef( void *iface )
{
    struct user_activity_manager_impl *impl = CONTAINING_RECORD( iface, struct user_activity_manager_impl, vtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI user_activity_manager_Release( void *iface )
{
    struct user_activity_manager_impl *impl = CONTAINING_RECORD( iface, struct user_activity_manager_impl, vtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI user_activity_manager_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &user_activity_manager_type, c, i );
}
static HRESULT WINAPI user_activity_manager_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.ApplicationModel.UserActivities.UserActivityRequestManager";
    return WindowsCreateString( cls, ARRAYSIZE(cls) - 1, n );
}
static HRESULT WINAPI user_activity_manager_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI user_activity_manager_add_Requested( void *iface, void *h, EventRegistrationToken *t )
{ if (t) t->value = 1; return S_OK; }
static HRESULT WINAPI user_activity_manager_remove_Requested( void *iface, EventRegistrationToken t ) { return S_OK; }

static const void *user_activity_manager_vtbl[] =
{
    user_activity_manager_QueryInterface,
    user_activity_manager_AddRef,
    user_activity_manager_Release,
    user_activity_manager_GetIids,
    user_activity_manager_GetRuntimeClassName,
    user_activity_manager_GetTrustLevel,
    user_activity_manager_add_Requested,    /* slot 6 */
    user_activity_manager_remove_Requested, /* slot 7 */
    user_activity_manager_add_Requested,
    user_activity_manager_remove_Requested,
};
static struct user_activity_manager_impl user_activity_manager_obj = { user_activity_manager_vtbl };

struct user_activity_statics_impl
{
    const void *vtbl;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry user_activity_statics_faces[] =
{
    { NULL, offsetof( struct user_activity_statics_impl, vtbl ) },
};
static const GUID *const user_activity_statics_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type user_activity_statics_type =
{
    "Windows.ApplicationModel.UserActivities.UserActivityRequestManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_FIXED,
    NULL, NULL, user_activity_statics_reject_iids, ARRAY_SIZE( user_activity_statics_reject_iids ),
    user_activity_statics_faces, ARRAY_SIZE( user_activity_statics_faces ),
};

static HRESULT WINAPI user_activity_statics_any_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct user_activity_statics_impl *impl = CONTAINING_RECORD( obj, struct user_activity_statics_impl, core );
    if (out) *out = (void *)&impl->vtbl;
    winrt_obj_addref( obj );
    return S_OK;
}

static HRESULT WINAPI user_activity_statics_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct user_activity_statics_impl *impl = CONTAINING_RECORD( iface, struct user_activity_statics_impl, vtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI user_activity_statics_AddRef( void *iface )
{
    struct user_activity_statics_impl *impl = CONTAINING_RECORD( iface, struct user_activity_statics_impl, vtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI user_activity_statics_Release( void *iface )
{
    struct user_activity_statics_impl *impl = CONTAINING_RECORD( iface, struct user_activity_statics_impl, vtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI user_activity_statics_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &user_activity_statics_type, c, i );
}
static HRESULT WINAPI user_activity_statics_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.ApplicationModel.UserActivities.UserActivityRequestManager";
    return WindowsCreateString( cls, ARRAYSIZE(cls) - 1, n );
}
static HRESULT WINAPI user_activity_statics_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI user_activity_statics_GetForCurrentView( void *iface, void **out )
{
    TRACE( "iface %p, out %p\n", iface, out );
    if (!out) return E_POINTER;
    *out = &user_activity_manager_obj;
    return S_OK;
}

static const void *user_activity_statics_vtbl[] =
{
    user_activity_statics_QueryInterface,
    user_activity_statics_AddRef,
    user_activity_statics_Release,
    user_activity_statics_GetIids,
    user_activity_statics_GetRuntimeClassName,
    user_activity_statics_GetTrustLevel,
    user_activity_statics_GetForCurrentView, /* slot 6 */
};
static struct user_activity_statics_impl user_activity_statics_obj = { user_activity_statics_vtbl };
static IActivationFactory *user_activity_factory = (IActivationFactory *)&user_activity_statics_obj;

/* Windows.ApplicationModel.LimitedAccessFeatures */
static const GUID IID_ILimitedAccessFeatureRequestResult_local =
    { 0xd45156a6, 0x1e24, 0x5ddd, { 0xab, 0xb4, 0x61, 0x88, 0xab, 0xa4, 0xd5, 0xbf } };
static const GUID IID_ILimitedAccessFeaturesStatics_local =
    { 0x8be612d4, 0x302b, 0x5fbf, { 0xa6, 0x32, 0x1a, 0x99, 0xe4, 0x3e, 0x89, 0x25 } };

struct limited_access_result
{
    const void *vtbl;
    struct winrt_obj core;
    HSTRING feature_id;
};

static void WINAPI laf_result_destroy( struct winrt_obj *obj )
{
    struct limited_access_result *r = CONTAINING_RECORD( obj, struct limited_access_result, core );
    if (r->feature_id) WindowsDeleteString( r->feature_id );
    free( r );
}

static const struct winrt_flat_face_entry laf_result_faces[] =
{
    { &IID_ILimitedAccessFeatureRequestResult_local, offsetof( struct limited_access_result, vtbl ) },
};
static const GUID *const laf_result_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type laf_result_type =
{
    "Windows.ApplicationModel.LimitedAccessFeatureRequestResult",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, laf_result_destroy,
    laf_result_reject_iids, ARRAY_SIZE( laf_result_reject_iids ),
    laf_result_faces, ARRAY_SIZE( laf_result_faces ),
};

static HRESULT WINAPI laf_result_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct limited_access_result *r = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &r->core, r->core.base, iid, out );
}
static ULONG WINAPI laf_result_AddRef( void *iface )
{
    struct limited_access_result *r = iface;
    return winrt_obj_addref( &r->core );
}
static ULONG WINAPI laf_result_Release( void *iface )
{
    struct limited_access_result *r = iface;
    return winrt_obj_release( &r->core );
}
static HRESULT WINAPI laf_result_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &laf_result_type, c, i );
}
static HRESULT WINAPI laf_result_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.ApplicationModel.LimitedAccessFeatureRequestResult", 58, n );
}
static HRESULT WINAPI laf_result_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI laf_result_get_FeatureId( void *iface, HSTRING *value )
{
    struct limited_access_result *r = iface;
    if (!value) return E_POINTER;
    return WindowsDuplicateString( r->feature_id, value );
}
static HRESULT WINAPI laf_result_get_Status( void *iface, INT32 *value )
{
    if (!value) return E_POINTER;
    *value = 1; /* LimitedAccessFeatureStatus_Available */
    return S_OK;
}
static HRESULT WINAPI laf_result_get_EstimatedRemovalDate( void *iface, void **value )
{
    if (!value) return E_POINTER;
    *value = NULL;
    return S_OK;
}
static const void *laf_result_vtbl[] =
{
    laf_result_QueryInterface,
    laf_result_AddRef,
    laf_result_Release,
    laf_result_GetIids,
    laf_result_GetRuntimeClassName,
    laf_result_GetTrustLevel,
    laf_result_get_FeatureId,
    laf_result_get_Status,
    laf_result_get_EstimatedRemovalDate,
};

struct laf_statics_impl
{
    const void *vtbl;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry laf_statics_faces[] =
{
    { &IID_ILimitedAccessFeaturesStatics_local, offsetof( struct laf_statics_impl, vtbl ) },
    { &IID_IActivationFactory, offsetof( struct laf_statics_impl, vtbl ) },
};
static const GUID *const laf_statics_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type laf_statics_type =
{
    "Windows.ApplicationModel.LimitedAccessFeatures",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, laf_statics_reject_iids, ARRAY_SIZE( laf_statics_reject_iids ),
    laf_statics_faces, ARRAY_SIZE( laf_statics_faces ),
};

static HRESULT WINAPI laf_statics_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct laf_statics_impl *impl = CONTAINING_RECORD( iface, struct laf_statics_impl, vtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI laf_statics_AddRef( void *iface )
{
    struct laf_statics_impl *impl = CONTAINING_RECORD( iface, struct laf_statics_impl, vtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI laf_statics_Release( void *iface )
{
    struct laf_statics_impl *impl = CONTAINING_RECORD( iface, struct laf_statics_impl, vtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI laf_statics_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &laf_statics_type, c, i );
}
static HRESULT WINAPI laf_statics_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.ApplicationModel.LimitedAccessFeatures", 46, n );
}
static HRESULT WINAPI laf_statics_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI laf_statics_TryUnlockFeature( void *iface, HSTRING feature_id, HSTRING token,
                                                    HSTRING attestation, void **result )
{
    struct limited_access_result *r;
    TRACE( "feature %s\n", debugstr_hstring(feature_id) );
    if (!result) return E_POINTER;
    *result = NULL;
    r = calloc( 1, sizeof(*r) );
    if (!r) return E_OUTOFMEMORY;
    r->vtbl = laf_result_vtbl;
    winrt_obj_init_flat( &r->core, &laf_result_type, &r->vtbl );
    if (feature_id) WindowsDuplicateString( feature_id, &r->feature_id );
    *result = r;
    return S_OK;
}
static const void *laf_statics_vtbl[] =
{
    laf_statics_QueryInterface,
    laf_statics_AddRef,
    laf_statics_Release,
    laf_statics_GetIids,
    laf_statics_GetRuntimeClassName,
    laf_statics_GetTrustLevel,
    laf_statics_TryUnlockFeature,
};
static struct laf_statics_impl laf_statics_obj = { laf_statics_vtbl };
static IActivationFactory *laf_factory = (IActivationFactory *)&laf_statics_obj;

void main_object_init( void )
{
    winrt_obj_init_flat_refs( &startup_task_async_inst.core, &startup_task_async_type,
                              &startup_task_async_inst.vtbl, 1 );
    startup_task_async_inst.core.tracker_face = startup_task_async_any_face;
    startup_task_obj.vtbl = startup_task_vtbl;
    startup_task_factory.vtbl = startup_task_factory_vtbl;
    winrt_obj_init_flat_refs( &startup_task_obj.core, &startup_task_type, &startup_task_obj.vtbl, 1 );
    startup_task_obj.core.tracker_face = startup_task_any_face;
    winrt_obj_init_flat_refs( &startup_task_factory.core, &startup_task_factory_type,
                              &startup_task_factory.vtbl, 1 );
    startup_task_factory.core.tracker_face = startup_task_factory_any_face;
    winrt_obj_init_flat_refs( &user_activity_manager_obj.core, &user_activity_manager_type,
                              &user_activity_manager_obj.vtbl, 1 );
    user_activity_manager_obj.core.tracker_face = user_activity_manager_any_face;
    winrt_obj_init_flat_refs( &user_activity_statics_obj.core, &user_activity_statics_type,
                              &user_activity_statics_obj.vtbl, 1 );
    user_activity_statics_obj.core.tracker_face = user_activity_statics_any_face;
    winrt_obj_init_flat_refs( &laf_statics_obj.core, &laf_statics_type, &laf_statics_obj.vtbl, 1 );
}

HRESULT WINAPI DllGetActivationFactory( HSTRING classid, IActivationFactory **factory )
{
    const WCHAR *buffer = WindowsGetStringRawBuffer( classid, NULL );

    TRACE( "class %s, factory %p.\n", debugstr_hstring(classid), factory );

    if (!factory) return E_POINTER;
    *factory = NULL;
    if (!buffer) return E_INVALIDARG;

    if (!wcscmp( buffer, RuntimeClass_Windows_ApplicationModel_Package ))
        IActivationFactory_QueryInterface( package_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_ApplicationModel_AppInfo ))
        IActivationFactory_QueryInterface( appinfo_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_ApplicationModel_DesignMode ))
        IActivationFactory_QueryInterface( design_mode_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, L"Windows.ApplicationModel.StartupTask" ))
        *factory = (IActivationFactory *)&startup_task_factory;
    else if (!wcscmp( buffer, L"Windows.ApplicationModel.UserActivities.UserActivityRequestManager" ))
        *factory = user_activity_factory;
    else if (!wcscmp( buffer, L"Windows.ApplicationModel.LimitedAccessFeatures" ))
        *factory = laf_factory;
    else if (!wcsncmp( buffer, L"Windows.ApplicationModel.AppService.",
                       (sizeof( L"Windows.ApplicationModel.AppService." ) / sizeof( WCHAR )) - 1 ))
    {
        HRESULT hr = appservice_get_activation_factory( buffer, factory );
        if (SUCCEEDED( hr )) return S_OK;
    }
    else if (!wcscmp( buffer, L"Windows.ApplicationModel.Preview.Notes.NotesWindowManagerPreview" ))
        IActivationFactory_QueryInterface( notes_preview_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, L"Windows.ApplicationModel.Preview.Notes.NotesWindowManagerPreviewShowNoteOptions" ))
        IActivationFactory_QueryInterface( notes_show_options_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, L"Windows.ApplicationModel.Preview.Holographic.HolographicApplicationPreview" ))
        IActivationFactory_QueryInterface( holographic_preview_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, L"Windows.ApplicationModel.AppExtensions.AppExtensionCatalog" ))
        IActivationFactory_QueryInterface( app_extension_catalog_factory,
                                           &IID_IActivationFactory, (void **)factory );
    else if (!wcsncmp( buffer, L"Windows.ApplicationModel.Calls.",
                       (sizeof( L"Windows.ApplicationModel.Calls." ) / sizeof( WCHAR )) - 1 ))
    {
        HMODULE mod = LoadLibraryW( L"windows.applicationmodel.calls.dll" );
        if (mod)
        {
            HRESULT (WINAPI *pfn)(HSTRING, void **) = (void *)GetProcAddress( mod, "DllGetActivationFactory" );
            if (pfn) return pfn( classid, (void **)factory );
        }
    }
    else
    {
        SIZE_T i;
        for (i = 0; i < ARRAYSIZE( winappsdk_classes ); i++)
            if (!wcscmp( buffer, winappsdk_classes[i].name ))
            {
                IActivationFactory_QueryInterface( winappsdk_classes[i].factory,
                                                   &IID_IActivationFactory, (void **)factory );
                break;
            }
        if (!*factory && (!wcsncmp( buffer, L"Windows.ApplicationModel.Store.",
                                    (sizeof( L"Windows.ApplicationModel.Store." ) / sizeof( WCHAR )) - 1 ) ||
                          !wcsncmp( buffer, L"Windows.Services.Store.",
                                    (sizeof( L"Windows.Services.Store." ) / sizeof( WCHAR )) - 1 )))
        {
            IActivationFactory_QueryInterface( (IActivationFactory *)&app_install_manager_custom_factory,
                                               &IID_IActivationFactory, (void **)factory );
        }
    }

    if (*factory) return S_OK;
    return E_NOINTERFACE;
}

BOOL WINAPI DllMain( HINSTANCE instance, DWORD reason, void *reserved )
{
    TRACE( "instance %p, reason %lu, reserved %p.\n", instance, reason, reserved );

    switch (reason)
    {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls( instance );
        designmode_object_init();
        holographic_object_init();
        notes_preview_object_init();
        appxactivation_object_init();
        appservice_object_init();
        main_object_init();
        appinfo_object_init();
        appextensions_object_init();
        package_object_init();
        store_collections_object_init();
        store_context_object_init();
        store_fe3_object_init();
        store_install_object_init();
        winappsdk_dd_object_init();
        break;
    }
    return TRUE;
}
