/* WinRT Windows.ApplicationModel activation manager host
 *
 * The Windows App SDK bootstrap (MddBootstrapInitialize) activates its
 * lifetime-manager app through IApplicationActivationManager::
 * ActivateApplication("<ddlm family>!DDLM", eventName).  Under wine the
 * lifetime manager's purpose — keeping the framework package from OS
 * servicing — is vacuous (we never service packages), so activating the
 * virtual DDLM app only has to succeed and hand back a process id; the
 * readiness event lives in the wineserver namespace and the bootstrap
 * signals it at MddBootstrapShutdown (cycle-72/73 decode).
 *
 * Copyright (C) 2026 Zhymabek Roman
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
 * Foundation, Inc., 51 Franklin St, Boston, MA 02110-1301, USA.
 */

#include <stdarg.h>
#include <wchar.h>

#include "windef.h"
#include "winbase.h"
#include "winreg.h"
#include "shobjidl.h"
#include "objbase.h"
#include "winstring.h"
#include "private.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(model);

/* shobjidl.idl coclass ApplicationActivationManager */
static const GUID CLSID_ApplicationActivationManager_local =
    { 0x45ba127d, 0x10a8, 0x46ea, { 0x8a, 0xb7, 0x56, 0xea, 0x90, 0x78, 0x94, 0x3c } };
/* shobjidl.idl interface IApplicationActivationManager */
static const GUID IID_IApplicationActivationManager_local =
    { 0x2e941141, 0x7f97, 0x4756, { 0xba, 0x1d, 0x9d, 0xec, 0xde, 0x89, 0x4a, 0x3d } };

struct aam_object
{
    const void *vtbl;
    struct winrt_obj core;
};

static const void *aam_vtbl[];

static const struct winrt_flat_face_entry aam_faces[] =
{
    { &IID_IApplicationActivationManager_local, offsetof( struct aam_object, vtbl ) },
};
static const GUID *const aam_reject_iids[] =
{
    &IID_IInspectable,
    &IID_IReferenceTracker_wine,
};
static const struct winrt_type aam_type =
{
    "Windows.ApplicationModel.AppActivationManager",
    NULL, 0, WINRT_FLAG_FLAT,
    NULL, NULL, aam_reject_iids, ARRAY_SIZE( aam_reject_iids ),
    aam_faces, ARRAY_SIZE( aam_faces ),
};

static HRESULT WINAPI aam_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct aam_object *impl = CONTAINING_RECORD( iface, struct aam_object, vtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI aam_AddRef( void *iface )
{
    struct aam_object *impl = CONTAINING_RECORD( iface, struct aam_object, vtbl );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI aam_Release( void *iface )
{
    struct aam_object *impl = CONTAINING_RECORD( iface, struct aam_object, vtbl );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI aam_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &aam_type, count, iids );
}

static HRESULT WINAPI aam_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.ApplicationModel.AppActivationManager";
    if (!name) return E_POINTER;
    return WindowsCreateString( cls, ARRAY_SIZE( cls ) - 1, name );
}

static HRESULT WINAPI aam_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (!level) return E_POINTER;
    *level = BaseTrust;
    return S_OK;
}

/* The virtual DDLM package family: the appxdeploymentclient enumeration
 * registers a manifest-only package per installed WindowsAppRuntime
 * framework (name microsoft.winappruntime.ddlm.<minor>.<arch>); the AAM
 * recognizes the activation request by the same family prefix. */
static BOOL aamid_is_ddlm( const WCHAR *aumid )
{
    static const WCHAR prefix[] = L"microsoft.winappruntime.ddlm.";
    return aumid && !wcsnicmp( aumid, prefix, ARRAY_SIZE( prefix ) - 1 );
}

static HRESULT WINAPI aam_ActivateApplication( void *iface, const WCHAR *appusermodelid,
                                               const WCHAR *arguments, ACTIVATEOPTIONS options,
                                               DWORD *process_id )
{
    TRACE( "aumid %s, arguments %s.\n", wine_dbgstr_w( appusermodelid ), wine_dbgstr_w( arguments ) );
    if (!appusermodelid || !process_id) return E_INVALIDARG;
    if (!aamid_is_ddlm( appusermodelid ))
    {
        FIXME( "activation of %s is not supported.\n", wine_dbgstr_w( appusermodelid ) );
        return E_NOTIMPL;
    }
    /* The lifetime-manager app never has to really run: its job (holding
     * the framework package against servicing) is vacuous here, and the
     * readiness event already lives in the wineserver — the bootstrap
     * holds the only handle it needs. */
    *process_id = GetCurrentProcessId();
    return S_OK;
}

static HRESULT WINAPI aam_ActivateForFile( void *iface, const WCHAR *aumid, void *items,
                                           const WCHAR *verb, DWORD *process_id )
{
    FIXME( "aumid %s stub.\n", wine_dbgstr_w( aumid ) );
    return E_NOTIMPL;
}

static HRESULT WINAPI aam_ActivateForProtocol( void *iface, const WCHAR *aumid, void *item,
                                               DWORD *process_id )
{
    FIXME( "aumid %s stub.\n", wine_dbgstr_w( aumid ) );
    return E_NOTIMPL;
}

static const void *aam_vtbl[] =
{
    aam_QueryInterface,
    aam_AddRef,
    aam_Release,
    aam_GetIids,
    aam_GetRuntimeClassName,
    aam_GetTrustLevel,
    aam_ActivateApplication,
    aam_ActivateForFile,
    aam_ActivateForProtocol,
};

static struct aam_object aam_instance = { aam_vtbl };

static void aam_object_init( void )
{
    winrt_obj_init_flat_refs( &aam_instance.core, &aam_type, &aam_instance.vtbl, 1 );
}

struct aam_class_factory_obj
{
    IClassFactory IClassFactory_iface;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry aam_class_factory_faces[] =
{
    { &IID_IClassFactory, offsetof( struct aam_class_factory_obj, IClassFactory_iface ) },
};
static const GUID *const aam_class_factory_reject_iids[] =
{
    &IID_IInspectable,
    &IID_IReferenceTracker_wine,
};
static const struct winrt_type aam_class_factory_type =
{
    "Windows.ApplicationModel.AppActivationManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_FIXED,
    NULL, NULL, aam_class_factory_reject_iids, ARRAY_SIZE( aam_class_factory_reject_iids ),
    aam_class_factory_faces, ARRAY_SIZE( aam_class_factory_faces ),
};

static HRESULT WINAPI aam_class_factory_QueryInterface( IClassFactory *iface, REFIID iid, void **out )
{
    struct aam_class_factory_obj *impl = CONTAINING_RECORD( iface, struct aam_class_factory_obj,
                                                            IClassFactory_iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI aam_class_factory_AddRef( IClassFactory *iface )
{
    struct aam_class_factory_obj *impl = CONTAINING_RECORD( iface, struct aam_class_factory_obj,
                                                            IClassFactory_iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI aam_class_factory_Release( IClassFactory *iface )
{
    struct aam_class_factory_obj *impl = CONTAINING_RECORD( iface, struct aam_class_factory_obj,
                                                            IClassFactory_iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI aam_class_factory_CreateInstance( IClassFactory *iface, IUnknown *outer,
                                                        REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (outer) return CLASS_E_NOAGGREGATION;
    return aam_QueryInterface( &aam_instance, iid, out );
}

static HRESULT WINAPI aam_class_factory_LockServer( IClassFactory *iface, BOOL lock ) { return S_OK; }

static const IClassFactoryVtbl aam_class_factory_vtbl =
{
    aam_class_factory_QueryInterface,
    aam_class_factory_AddRef,
    aam_class_factory_Release,
    aam_class_factory_CreateInstance,
    aam_class_factory_LockServer,
};

static struct aam_class_factory_obj aam_class_factory = { { &aam_class_factory_vtbl } };

void appxactivation_object_init( void )
{
    aam_object_init();
    winrt_obj_init_flat_refs( &aam_class_factory.core, &aam_class_factory_type,
                              &aam_class_factory.IClassFactory_iface, 1 );
}

HRESULT WINAPI appmodel_DllGetClassObject( REFCLSID clsid, REFIID riid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( clsid, &CLSID_ApplicationActivationManager_local ))
        return aam_class_factory_QueryInterface( &aam_class_factory.IClassFactory_iface, riid, out );
    return CLASS_E_CLASSNOTAVAILABLE;
}
