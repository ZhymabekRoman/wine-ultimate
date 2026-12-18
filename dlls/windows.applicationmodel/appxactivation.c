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
    const void **vtbl;
    LONG ref;
};

static const void *aam_vtbl[];

static HRESULT WINAPI aam_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct aam_object *impl = (struct aam_object *)iface;

    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IApplicationActivationManager_local ))
    {
        *out = iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI aam_AddRef( void *iface )
{
    struct aam_object *impl = (struct aam_object *)iface;
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI aam_Release( void *iface )
{
    struct aam_object *impl = (struct aam_object *)iface;
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI aam_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (!count || !iids) return E_POINTER;
    *count = 0;
    *iids = NULL;
    return S_OK;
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

static struct aam_object aam_instance = { aam_vtbl, 1 };

static HRESULT WINAPI aam_class_factory_QueryInterface( IClassFactory *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IClassFactory ))
    {
        *out = iface;
        InterlockedIncrement( (LONG *)iface + 1 );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI aam_class_factory_AddRef( IClassFactory *iface ) { return 2; }
static ULONG WINAPI aam_class_factory_Release( IClassFactory *iface ) { return 1; }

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

static IClassFactory aam_class_factory = { &aam_class_factory_vtbl };

HRESULT WINAPI appmodel_DllGetClassObject( REFCLSID clsid, REFIID riid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( clsid, &CLSID_ApplicationActivationManager_local ))
        return aam_class_factory.lpVtbl->QueryInterface( &aam_class_factory, riid, out );
    return CLASS_E_CLASSNOTAVAILABLE;
}
