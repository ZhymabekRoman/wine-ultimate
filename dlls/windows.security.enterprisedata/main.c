/* WinRT Windows.Security.EnterpriseData: ProtectionPolicyManager statics.
 *
 * Copyright 2026 Wine project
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
#include <stdint.h>
#include <string.h>

#define COBJMACROS
#define INITGUID
#include "initguid.h"
#include "windef.h"
#include "winbase.h"
#include "winstring.h"
#include "inspectable.h"
#include "activation.h"

#include "roapi.h"

#include "wine/debug.h"
#include "wine/winrt_object.h"

WINE_DEFAULT_DEBUG_CHANNEL(enterprisedata);

/* RuntimeClass names served by this dll. */
static const WCHAR RuntimeClass_ProtectionPolicyManager[] =
    L"Windows.Security.EnterpriseData.ProtectionPolicyManager";
static const WCHAR RuntimeClass_FileProtectionManager[] =
    L"Windows.Security.EnterpriseData.FileProtectionManager";

/* Projected statics interfaces the app's generated binder requests:
 * {b68f9a8c-39e0-4649-b2e4-070ab8a579b3} (slot 14 = get_IsProtectionEnabled)
 * {c0bffc66-8c3d-4d56-8804-c68f0ad32ec5} (slot 17 = CheckAccess-like, out
 * ProtectionPolicyEvaluationResult).  Reverse-engineered from Paint's
 * RoGetActivationFactory call sites; the unprotected-environment semantics
 * are IsProtectionEnabled = FALSE and CheckAccess = Allowed (0). */
static const GUID IID_IProtectionPolicyManagerStatics_A =
    { 0xb68f9a8c, 0x39e0, 0x4649, { 0xb2, 0xe4, 0x07, 0x0a, 0xb8, 0xa5, 0x79, 0xb3 } };
static const GUID IID_IProtectionPolicyManagerStatics_B =
    { 0xc0bffc66, 0x8c3d, 0x4d56, { 0x88, 0x04, 0xc6, 0x8f, 0x0a, 0xd3, 0x2e, 0xc5 } };

struct ppm_statics
{
    struct winrt_obj core;
    IActivationFactory IActivationFactory_iface;
};

static struct ppm_statics ppm_statics = { { NULL }, { NULL } };

/* Table-driven IID dispatch (wine/winrt_object.h): every face this factory
 * serves is the same statics pointer. */
static const struct winrt_face_entry ppm_faces[] =
{
    { &IID_IActivationFactory, &ppm_statics.IActivationFactory_iface },
    { &IID_IProtectionPolicyManagerStatics_A, &ppm_statics.IActivationFactory_iface },
    { &IID_IProtectionPolicyManagerStatics_B, &ppm_statics.IActivationFactory_iface },
};

static const struct winrt_type ppm_type =
{
    "Windows.Security.EnterpriseData.ProtectionPolicyManager",
    ppm_faces,
    ARRAY_SIZE( ppm_faces ),
    WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,   /* activate */
    NULL,   /* destroy */
};

static const IActivationFactoryVtbl *ppm_statics_vtbl[64];

static inline struct ppm_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct ppm_statics, IActivationFactory_iface );
}

static HRESULT WINAPI ppm_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    struct ppm_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI ppm_AddRef( IActivationFactory *iface )
{
    struct ppm_statics *impl = impl_from_IActivationFactory( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI ppm_Release( IActivationFactory *iface )
{
    struct ppm_statics *impl = impl_from_IActivationFactory( iface );
    return winrt_obj_release( &impl->core ); /* static object, never freed */
}

static HRESULT WINAPI ppm_GetIids( IActivationFactory *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI ppm_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    return WindowsCreateString( RuntimeClass_ProtectionPolicyManager,
                                ARRAY_SIZE( RuntimeClass_ProtectionPolicyManager ) - 1, name );
}

static HRESULT WINAPI ppm_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI ppm_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    TRACE( "iface %p, instance %p.\n", iface, instance );
    if (!instance) return E_POINTER;
    *instance = NULL;
    /* The environment is unprotected: no per-file policy object to hand out.
     * Windows still returns a live manager; answer with the statics face,
     * whose methods all report the unprotected state. */
    IActivationFactory_AddRef( iface );
    *instance = (IInspectable *)iface;
    return S_OK;
}

/* slot 14: get_IsProtectionEnabled(boolean *value) -> FALSE */
static HRESULT WINAPI ppm_get_IsProtectionEnabled( void *iface, boolean *value )
{
    TRACE( "value %p.\n", value );
    if (value) *value = FALSE;
    return S_OK;
}

/* slot 17: CheckAccess-like (arg2 ignored, out ProtectionPolicyEvaluationResult) -> Allowed */
static HRESULT WINAPI ppm_check_access( void *iface, void *arg, INT32 *result )
{
    TRACE( "arg %p, result %p.\n", arg, result );
    if (result) *result = 0 /* Allowed */;
    return S_OK;
}

static HRESULT WINAPI ppm_noop_zero( void *iface, void *arg, void *out )
{
    if (out && (ULONG_PTR)out >= 0x10000) *(UINT32 *)out = 0;
    return S_OK;
}

static void init_ppm_statics( void )
{
    unsigned int i;
    if (ppm_statics.IActivationFactory_iface.lpVtbl) return;
    winrt_obj_init( &ppm_statics.core, &ppm_type );
    for (i = 0; i < 64; i++) ppm_statics_vtbl[i] = (void *)ppm_noop_zero;
    ppm_statics_vtbl[0] = (void *)ppm_QI;
    ppm_statics_vtbl[1] = (void *)ppm_AddRef;
    ppm_statics_vtbl[2] = (void *)ppm_Release;
    ppm_statics_vtbl[3] = (void *)ppm_GetIids;
    ppm_statics_vtbl[4] = (void *)ppm_GetRuntimeClassName;
    ppm_statics_vtbl[5] = (void *)ppm_GetTrustLevel;
    ppm_statics_vtbl[6] = (void *)ppm_ActivateInstance;
    ppm_statics_vtbl[14] = (void *)ppm_get_IsProtectionEnabled;
    ppm_statics_vtbl[17] = (void *)ppm_check_access;
    ppm_statics.IActivationFactory_iface.lpVtbl = (const IActivationFactoryVtbl *)ppm_statics_vtbl;
}

HRESULT WINAPI DllGetActivationFactory( HSTRING classid, IActivationFactory **factory )
{
    const WCHAR *name = WindowsGetStringRawBuffer( classid, NULL );

    TRACE( "classid %s, factory %p.\n", debugstr_hstring( classid ), factory );

    if (!factory) return E_POINTER;
    *factory = NULL;
    init_ppm_statics();

    if (!wcscmp( name, RuntimeClass_ProtectionPolicyManager ) ||
        !wcscmp( name, RuntimeClass_FileProtectionManager ))
    {
        IActivationFactory_AddRef( &ppm_statics.IActivationFactory_iface );
        *factory = &ppm_statics.IActivationFactory_iface;
        return S_OK;
    }
    return CLASS_E_CLASSNOTAVAILABLE;
}

BOOL WINAPI DllMain( HINSTANCE instance, DWORD reason, void *reserved )
{
    if (reason == DLL_PROCESS_ATTACH) init_ppm_statics();
    return TRUE;
}
