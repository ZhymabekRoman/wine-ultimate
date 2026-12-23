/*
 * windows.system.dll: activation factories for the Windows.System namespace root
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

#include <stdlib.h>

#include "initguid.h"
#include "private.h"

WINE_DEFAULT_DEBUG_CHANNEL(winsystem);

/* Windows.System.Diagnostics.Telemetry.PlatformTelemetryClient (OfficeHub
 * telemetry probe): a single heap object serving both the server-side
 * IActivationFactory face (ActivateInstance at slot 3) and the
 * IPlatformTelemetryClient WinRT face (prologue 0-5, ~40 methods after),
 * answered by a generic S_OK stub that zeroes its first argument so
 * single-out callers (GetTelemetryGuid, get_AppId, ReportCriticalIssue,
 * event-registration tokens) see empty values instead of stack garbage.
 * The heap vtbl with per-slot stores matches the webview2loader pattern
 * (relocated shared .rdata pages go stale across app/child image bases). */
struct telemetry_client
{
    const void **vtbl;
    struct winrt_obj core;
};

static const GUID IID_IPlatformTelemetryClientStatics_local =
    { 0x9bf3f25d, 0xd5c3, 0x4eea, { 0x8d, 0xbe, 0x9c, 0x8d, 0xbb, 0x0d, 0x9d, 0x8f } };
static const GUID IID_IPlatformTelemetryRegistrationResult_local =
    { 0x4d8518ab, 0x2292, 0x49bd, { 0xa1, 0x5a, 0x3d, 0x71, 0xd2, 0x14, 0x51, 0x12 } };

static const struct winrt_flat_face_entry telemetry_client_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct telemetry_client, vtbl ) },
    { &IID_IPlatformTelemetryClientStatics_local, offsetof( struct telemetry_client, vtbl ) },
};
static const struct winrt_type telemetry_client_type =
{
    "Windows.System.Diagnostics.Telemetry.PlatformTelemetryClient",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    telemetry_client_faces, ARRAY_SIZE( telemetry_client_faces ),
};

static const struct winrt_flat_face_entry telemetry_map_faces[] =
{
    { &IID_IPlatformTelemetryRegistrationResult_local, offsetof( struct telemetry_client, vtbl ) },
};
static const struct winrt_type telemetry_map_type =
{
    "Windows.System.Diagnostics.Telemetry.PlatformTelemetryRegistrationResult",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    telemetry_map_faces, ARRAY_SIZE( telemetry_map_faces ),
};

static ULONG WINAPI telemetry_AddRef( void *t )
{
    struct telemetry_client *c = t;
    return winrt_obj_addref( &c->core );
}

static ULONG WINAPI telemetry_Release( void *t )
{
    struct telemetry_client *c = t;
    return winrt_obj_release( &c->core );
}

static HRESULT WINAPI telemetry_QueryInterface( void *t, REFIID riid, void **obj )
{
    struct telemetry_client *c = t;

    if (!obj) return E_POINTER;
    return winrt_obj_qi( &c->core, t, riid, obj );
}

static HRESULT WINAPI telemetry_stub( void *t )
{
    return E_NOTIMPL;
}

static HRESULT WINAPI telemetry_GetIids( void *t, ULONG *count, IID **iids )
{
    struct telemetry_client *c = t;

    return winrt_obj_get_iids( c->core.type, count, iids );
}

static HRESULT WINAPI telemetry_GetRuntimeClassName( void *t, HSTRING *name )
{
    return WindowsCreateString( L"Windows.System.Diagnostics.Telemetry.PlatformTelemetryClient", 60, name );
}

static HRESULT WINAPI telemetry_GetTrustLevel( void *t, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

/* IPlatformTelemetryRegistrationResult face:
 *   slot 6: get_Status([out, retval] PlatformTelemetryRegistrationStatus *value) -> 4-byte UINT32 (0 = Success)
 */
static HRESULT WINAPI telemetry_result_get_Status( void *t, UINT32 *status )
{
    if (status) *status = 0;
    return S_OK;
}

static const void **telemetry_map_vtbl;

static HRESULT WINAPI telemetry_map_QI( void *t, REFIID riid, void **obj )
{
    struct telemetry_client *c = t;

    if (!obj) return E_POINTER;
    return winrt_obj_qi( &c->core, t, riid, obj );
}

static HRESULT WINAPI telemetry_map_GetRuntimeClassName( void *t, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.System.Diagnostics.Telemetry.PlatformTelemetryRegistrationResult";

    return WindowsCreateString( cls, ARRAY_SIZE( cls ) - 1, name );
}

static struct telemetry_client *create_telemetry_map( void )
{
    static struct telemetry_client map_obj;
    const void **vt;
    unsigned int i;

    if (telemetry_map_vtbl)
    {
        telemetry_AddRef( &map_obj );
        return &map_obj;
    }
    if (!(vt = HeapAlloc( GetProcessHeap(), 0, 32 * sizeof(*vt) ))) return NULL;
    for (i = 0; i < 32; i++) vt[i] = telemetry_stub;
    vt[0] = telemetry_map_QI;
    vt[1] = telemetry_AddRef;
    vt[2] = telemetry_Release;
    vt[3] = telemetry_GetIids;
    vt[4] = telemetry_map_GetRuntimeClassName;
    vt[5] = telemetry_GetTrustLevel;
    vt[6] = telemetry_result_get_Status;
    telemetry_map_vtbl = vt;
    map_obj.vtbl = vt;
    winrt_obj_init_flat( &map_obj.core, &telemetry_map_type, &map_obj.vtbl );
    telemetry_AddRef( &map_obj );
    return &map_obj;
}

/* IPlatformTelemetryClientStatics:
 *   slot 6: Register(HSTRING id, IPlatformTelemetryRegistrationResult **result)
 *   slot 7: RegisterWithSettings(HSTRING id, IPlatformTelemetryRegistrationSettings *settings,
 *                                IPlatformTelemetryRegistrationResult **result)
 */
static HRESULT WINAPI telemetry_register( void *t, HSTRING id, void **result )
{
    struct telemetry_client *m;
    if (!result) return E_POINTER;
    *result = NULL;
    if ((m = create_telemetry_map())) *result = m;
    return S_OK;
}

static HRESULT WINAPI telemetry_register_with_settings( void *t, HSTRING id, void *settings, void **result )
{
    struct telemetry_client *m;
    if (!result) return E_POINTER;
    *result = NULL;
    if ((m = create_telemetry_map())) *result = m;
    return S_OK;
}

static struct telemetry_client *create_telemetry_client( void )
{
    static struct telemetry_client *client;
    struct telemetry_client *c;
    const void **vt;
    unsigned int i;

    if (client) return client;
    if (!(c = HeapAlloc( GetProcessHeap(), 0, sizeof(*c) ))) return NULL;
    if (!(vt = HeapAlloc( GetProcessHeap(), 0, 48 * sizeof(*vt) )))
    {
        HeapFree( GetProcessHeap(), 0, c );
        return NULL;
    }
    for (i = 0; i < 48; i++) vt[i] = telemetry_stub;
    vt[0] = telemetry_QueryInterface;
    vt[1] = telemetry_AddRef;
    vt[2] = telemetry_Release;
    vt[3] = telemetry_GetIids;
    vt[4] = telemetry_GetRuntimeClassName;
    vt[5] = telemetry_GetTrustLevel;
    vt[6] = telemetry_register;
    vt[7] = telemetry_register_with_settings;
    c->vtbl = vt;
    winrt_obj_init_flat( &c->core, &telemetry_client_type, &c->vtbl );
    client = c;
    return client;
}

/***********************************************************************
 * Windows.Management.Policies.NamedPolicy
 *
 * Policy store face mspaint probes at startup.  The class is routed here by
 * dlls/combase/roapi.c static_exact_routes; INamedPolicyStatics
 * {7f793be7-76c4-4058-8cad-67662cd05f0d} (GetPolicyFromPath slot 6,
 * GetPolicyFromPathForUser slot 7) hands out INamedPolicy
 * {38dcb198-95ac-4077-a643-8078cae26400} objects reporting an unmanaged,
 * non-user policy with Kind=Unknown(1) and empty values, which is the
 * documented answer on a machine with no policy service.  The object also
 * answers IWeakReferenceSource with a strong-reference weak ref.
 */
static const GUID IID_INamedPolicyStatics =
    { 0x7f793be7, 0x76c4, 0x4058, { 0x8c, 0xad, 0x67, 0x66, 0x2c, 0xd0, 0x5f, 0x0d } };
static const GUID IID_INamedPolicy =
    { 0x38dcb198, 0x95ac, 0x4077, { 0xa6, 0x43, 0x80, 0x78, 0xca, 0xe2, 0x64, 0x00 } };
static const GUID IID_INamedPolicy_IWeakReferenceSource =
    { 0x0000003c, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const GUID IID_INamedPolicy_IWeakReference =
    { 0x00000037, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

struct named_policy
{
    const void **vtbl;              /* INamedPolicy / IInspectable face */
    const void **vtbl_weak_source;  /* IWeakReferenceSource face */
    struct winrt_obj core;
    HSTRING area;
    HSTRING name;
};

static void WINAPI named_policy_destroy( struct winrt_obj *obj )
{
    struct named_policy *impl = CONTAINING_RECORD( obj, struct named_policy, core );

    WindowsDeleteString( impl->area );
    WindowsDeleteString( impl->name );
    free( impl );
}

static const struct winrt_flat_face_entry named_policy_faces[] =
{
    { &IID_INamedPolicy, offsetof( struct named_policy, vtbl ) },
    { &IID_INamedPolicy_IWeakReferenceSource,
      offsetof( struct named_policy, vtbl_weak_source ) },
};
static const struct winrt_type named_policy_type =
{
    "Windows.Management.Policies.NamedPolicy",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, named_policy_destroy, NULL, 0,
    named_policy_faces, ARRAY_SIZE( named_policy_faces ),
};

struct named_policy_statics
{
    const void **vtbl_factory;      /* IActivationFactory face */
    const void **vtbl_statics;      /* INamedPolicyStatics face */
    struct winrt_obj core;
};
static struct named_policy_statics named_policy_statics_obj;

static const struct winrt_flat_face_entry named_policy_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct named_policy_statics, vtbl_factory ) },
    { &IID_INamedPolicyStatics, offsetof( struct named_policy_statics, vtbl_statics ) },
};
static const struct winrt_type named_policy_statics_type =
{
    "Windows.Management.Policies.NamedPolicy",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    named_policy_statics_faces, ARRAY_SIZE( named_policy_statics_faces ),
};

static HRESULT WINAPI named_policy_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct named_policy *impl = CONTAINING_RECORD( iface, struct named_policy, vtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI named_policy_AddRef( void *iface )
{
    struct named_policy *impl = CONTAINING_RECORD( iface, struct named_policy, vtbl );

    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI named_policy_Release( void *iface )
{
    struct named_policy *impl = CONTAINING_RECORD( iface, struct named_policy, vtbl );

    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI named_policy_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &named_policy_type, count, iids );
}

static HRESULT WINAPI named_policy_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Management.Policies.NamedPolicy";
    return WindowsCreateString( class_name, ARRAY_SIZE( class_name ) - 1, name );
}

static HRESULT WINAPI named_policy_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI named_policy_get_Area( void *iface, HSTRING *value )
{
    struct named_policy *impl = CONTAINING_RECORD( iface, struct named_policy, vtbl );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->area, value );
}

static HRESULT WINAPI named_policy_get_Name( void *iface, HSTRING *value )
{
    struct named_policy *impl = CONTAINING_RECORD( iface, struct named_policy, vtbl );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->name, value );
}

static HRESULT WINAPI named_policy_get_Kind( void *iface, UINT32 *value )
{
    if (!value) return E_POINTER;
    *value = 1; /* NamedPolicyKind_Unknown: no policy service in a prefix */
    return S_OK;
}

static HRESULT WINAPI named_policy_get_IsManaged( void *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI named_policy_get_IsUserPolicy( void *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI named_policy_get_User( void *iface, IInspectable **value )
{
    if (!value) return E_POINTER;
    *value = NULL;
    return S_OK;
}

static HRESULT WINAPI named_policy_GetBoolean( void *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI named_policy_GetBinary( void *iface, IInspectable **value )
{
    if (!value) return E_POINTER;
    *value = NULL;
    return S_OK;
}

static HRESULT WINAPI named_policy_GetInt32( void *iface, INT32 *value )
{
    if (!value) return E_POINTER;
    *value = 0;
    return S_OK;
}

static HRESULT WINAPI named_policy_GetInt64( void *iface, INT64 *value )
{
    if (!value) return E_POINTER;
    *value = 0;
    return S_OK;
}

static HRESULT WINAPI named_policy_GetString( void *iface, HSTRING *value )
{
    if (!value) return E_POINTER;
    return WindowsCreateString( L"", 0, value );
}

static HRESULT WINAPI named_policy_add_Changed( void *iface, IInspectable *handler,
                                                EventRegistrationToken *token )
{
    (void)handler;
    if (!token) return E_POINTER;
    token->value = 0;
    return S_OK;
}

static HRESULT WINAPI named_policy_remove_Changed( void *iface, EventRegistrationToken token,
                                                   IInspectable **handler )
{
    (void)token;
    if (handler) *handler = NULL;
    return S_OK;
}

static const void *named_policy_vtbl[] =
{
    named_policy_QueryInterface,
    named_policy_AddRef,
    named_policy_Release,
    named_policy_GetIids,
    named_policy_GetRuntimeClassName,
    named_policy_GetTrustLevel,
    named_policy_get_Area,        /* 6 */
    named_policy_get_Name,
    named_policy_get_Kind,
    named_policy_get_IsManaged,
    named_policy_get_IsUserPolicy,
    named_policy_get_User,
    named_policy_GetBoolean,
    named_policy_GetBinary,
    named_policy_GetInt32,
    named_policy_GetInt64,
    named_policy_GetString,
    named_policy_add_Changed,     /* 17 */
    named_policy_remove_Changed,  /* 18 */
};

/* IWeakReferenceSource face */
static HRESULT WINAPI named_policy_weak_source_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct named_policy *impl = CONTAINING_RECORD( iface, struct named_policy, vtbl_weak_source );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI named_policy_weak_source_AddRef( void *iface )
{
    struct named_policy *impl = CONTAINING_RECORD( iface, struct named_policy, vtbl_weak_source );

    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI named_policy_weak_source_Release( void *iface )
{
    struct named_policy *impl = CONTAINING_RECORD( iface, struct named_policy, vtbl_weak_source );

    return winrt_obj_release( &impl->core );
}

struct named_policy_weak_reference
{
    const void **vtbl;
    struct winrt_obj core;
    struct named_policy *owner;
};

static void WINAPI named_policy_weakref_destroy( struct winrt_obj *obj )
{
    struct named_policy_weak_reference *impl =
        CONTAINING_RECORD( obj, struct named_policy_weak_reference, core );
    struct named_policy *owner = impl->owner;

    free( impl );
    winrt_obj_release( &owner->core );
}

static const struct winrt_flat_face_entry named_policy_weakref_faces[] =
{
    { &IID_INamedPolicy_IWeakReference, offsetof( struct named_policy_weak_reference, vtbl ) },
};
static const struct winrt_type named_policy_weakref_type =
{
    "Windows.Foundation.IWeakReference`1",
    NULL, 0, WINRT_FLAG_FLAT,
    NULL, named_policy_weakref_destroy, NULL, 0,
    named_policy_weakref_faces, ARRAY_SIZE( named_policy_weakref_faces ),
};

static HRESULT WINAPI named_policy_weakref_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct named_policy_weak_reference *impl =
        CONTAINING_RECORD( iface, struct named_policy_weak_reference, vtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI named_policy_weakref_AddRef( void *iface )
{
    struct named_policy_weak_reference *impl =
        CONTAINING_RECORD( iface, struct named_policy_weak_reference, vtbl );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI named_policy_weakref_Release( void *iface )
{
    struct named_policy_weak_reference *impl =
        CONTAINING_RECORD( iface, struct named_policy_weak_reference, vtbl );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI named_policy_weakref_Resolve( void *iface, REFIID iid, void **obj )
{
    struct named_policy_weak_reference *impl =
        CONTAINING_RECORD( iface, struct named_policy_weak_reference, vtbl );

    return winrt_obj_qi( &impl->owner->core, &impl->owner->vtbl, iid, obj );
}

static const void *named_policy_weakref_vtbl[] =
{
    named_policy_weakref_QueryInterface,
    named_policy_weakref_AddRef,
    named_policy_weakref_Release,
    named_policy_weakref_Resolve,
};

static HRESULT WINAPI named_policy_weak_source_GetWeakReference( void *iface, void **out )
{
    struct named_policy *impl = CONTAINING_RECORD( iface, struct named_policy, vtbl_weak_source );
    struct named_policy_weak_reference *weak;

    if (!out) return E_POINTER;
    if (!(weak = calloc( 1, sizeof(*weak) ))) return E_OUTOFMEMORY;
    weak->vtbl = named_policy_weakref_vtbl;
    winrt_obj_init_flat( &weak->core, &named_policy_weakref_type, &weak->vtbl );
    weak->owner = impl;
    winrt_obj_addref( &impl->core );
    *out = &weak->vtbl;
    return S_OK;
}

static const void *named_policy_weak_source_vtbl[] =
{
    named_policy_weak_source_QueryInterface,
    named_policy_weak_source_AddRef,
    named_policy_weak_source_Release,
    named_policy_GetIids,
    named_policy_GetRuntimeClassName,
    named_policy_GetTrustLevel,
    named_policy_weak_source_GetWeakReference, /* 6 */
};

static HRESULT create_named_policy( HSTRING area, HSTRING name, void **out )
{
    struct named_policy *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl = named_policy_vtbl;
    impl->vtbl_weak_source = named_policy_weak_source_vtbl;
    winrt_obj_init_flat( &impl->core, &named_policy_type, &impl->vtbl );
    WindowsDuplicateString( area, &impl->area );
    WindowsDuplicateString( name, &impl->name );
    *out = &impl->vtbl;
    return S_OK;
}

/* IActivationFactory face */
static HRESULT WINAPI named_policy_statics_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    return winrt_obj_qi( &named_policy_statics_obj.core, iface, iid, out );
}

static ULONG WINAPI named_policy_statics_AddRef( void *iface )
{
    return winrt_obj_addref( &named_policy_statics_obj.core );
}
static ULONG WINAPI named_policy_statics_Release( void *iface )
{
    return winrt_obj_release( &named_policy_statics_obj.core );
}

static HRESULT WINAPI named_policy_statics_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &named_policy_statics_type, count, iids );
}

static HRESULT WINAPI named_policy_statics_ActivateInstance( void *iface, IInspectable **instance )
{
    HRESULT hr;

    if (!instance) return E_POINTER;
    hr = create_named_policy( NULL, NULL, (void **)instance );
    return hr;
}

static HRESULT WINAPI named_policy_statics_GetPolicyFromPath( void *iface, HSTRING area,
                                                              HSTRING name, void **result )
{
    if (!result) return E_POINTER;
    return create_named_policy( area, name, result );
}

static HRESULT WINAPI named_policy_statics_GetPolicyFromPathForUser( void *iface,
                                                                     IInspectable *user,
                                                                     HSTRING area, HSTRING name,
                                                                     void **result )
{
    (void)user;
    if (!result) return E_POINTER;
    return create_named_policy( area, name, result );
}

static const void *named_policy_factory_vtbl[] =
{
    named_policy_statics_QueryInterface,
    named_policy_statics_AddRef,
    named_policy_statics_Release,
    named_policy_statics_GetIids,
    named_policy_GetRuntimeClassName,
    named_policy_GetTrustLevel,
    named_policy_statics_ActivateInstance,
};

static const void *named_policy_statics_vtbl[] =
{
    named_policy_statics_QueryInterface,
    named_policy_statics_AddRef,
    named_policy_statics_Release,
    named_policy_statics_GetIids,
    named_policy_GetRuntimeClassName,
    named_policy_GetTrustLevel,
    named_policy_statics_GetPolicyFromPath,
    named_policy_statics_GetPolicyFromPathForUser,
};

static struct named_policy_statics named_policy_statics_obj =
{
    named_policy_factory_vtbl,
    named_policy_statics_vtbl,
};

/* Windows.System.UserPicker */
static const GUID IID_IUserPicker =
    { 0x7d548008, 0xf1e3, 0x4a6c, { 0x8d, 0xdc, 0xa9, 0xbb, 0x0f, 0x48, 0x8a, 0xed } };
static const GUID IID_IUserPickerStatics =
    { 0xde3290dc, 0x7e73, 0x4df6, { 0xa1, 0xae, 0x4d, 0x7e, 0xca, 0x82, 0xb4, 0x0d } };
static const GUID IID_IAsyncOperation_User_picker =
    { 0x7f131288, 0x5c96, 0x58e4, { 0x93, 0x3b, 0x62, 0x20, 0x1e, 0x6f, 0x49, 0x3f } };

struct user_picker
{
    const void **vtbl;
    struct winrt_obj core;
    boolean allow_guest;
    IUser *suggested_user;
};

static void WINAPI user_picker_destroy( struct winrt_obj *obj )
{
    struct user_picker *impl = CONTAINING_RECORD( obj, struct user_picker, core );

    if (impl->suggested_user) user_release( impl->suggested_user );
    free( impl );
}

static const struct winrt_flat_face_entry user_picker_faces[] =
{
    { &IID_IUserPicker, offsetof( struct user_picker, vtbl ) },
};
static const struct winrt_type user_picker_type =
{
    "Windows.System.UserPicker",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, user_picker_destroy, NULL, 0,
    user_picker_faces, ARRAY_SIZE( user_picker_faces ),
};

static HRESULT WINAPI user_picker_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct user_picker *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI user_picker_AddRef( void *iface )
{
    struct user_picker *impl = iface;
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI user_picker_Release( void *iface )
{
    struct user_picker *impl = iface;
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI user_picker_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &user_picker_type, count, iids );
}

static HRESULT WINAPI user_picker_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.System.UserPicker";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}

static HRESULT WINAPI user_picker_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI user_picker_get_AllowGuestAccounts( void *iface, boolean *value )
{
    struct user_picker *impl = iface;
    if (!value) return E_POINTER;
    *value = impl->allow_guest;
    return S_OK;
}

static HRESULT WINAPI user_picker_put_AllowGuestAccounts( void *iface, boolean value )
{
    struct user_picker *impl = iface;
    impl->allow_guest = value;
    return S_OK;
}

static HRESULT WINAPI user_picker_get_SuggestedSelectedUser( void *iface, IUser **value )
{
    struct user_picker *impl = iface;
    if (!value) return E_POINTER;
    *value = impl->suggested_user;
    if (*value) user_add_ref( *value );
    return S_OK;
}

static HRESULT WINAPI user_picker_put_SuggestedSelectedUser( void *iface, IUser *value )
{
    struct user_picker *impl = iface;
    if (value) user_add_ref( value );
    if (impl->suggested_user) user_release( impl->suggested_user );
    impl->suggested_user = value;
    return S_OK;
}

static HRESULT WINAPI user_picker_PickSingleUserAsync( void *iface, void **operation )
{
    struct async_op *op;
    void *user = NULL;

    if (!operation) return E_POINTER;
    *operation = NULL;
    create_user( &user );
    op = create_async_op( &IID_IAsyncOperation_User_picker,
                          L"Windows.Foundation.IAsyncOperation`1<Windows.System.User>",
                          (IInspectable *)user );
    if (user) IInspectable_Release( (IInspectable *)user );
    if (!op) return E_OUTOFMEMORY;
    *operation = async_op_iface( op );
    return S_OK;
}

static const void *user_picker_vtbl[] =
{
    user_picker_QueryInterface,
    user_picker_AddRef,
    user_picker_Release,
    user_picker_GetIids,
    user_picker_GetRuntimeClassName,
    user_picker_GetTrustLevel,
    user_picker_get_AllowGuestAccounts,
    user_picker_put_AllowGuestAccounts,
    user_picker_get_SuggestedSelectedUser,
    user_picker_put_SuggestedSelectedUser,
    user_picker_PickSingleUserAsync,
};

struct user_picker_statics
{
    const void **vtbl_factory;
    const void **vtbl_statics;
    struct winrt_obj core;
};

static struct user_picker_statics user_picker_statics_obj;

static const struct winrt_flat_face_entry user_picker_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct user_picker_statics, vtbl_factory ) },
    { &IID_IUserPickerStatics, offsetof( struct user_picker_statics, vtbl_statics ) },
};
static const struct winrt_type user_picker_statics_type =
{
    "Windows.System.UserPicker",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    user_picker_statics_faces, ARRAY_SIZE( user_picker_statics_faces ),
};

static HRESULT WINAPI user_picker_statics_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    return winrt_obj_qi( &user_picker_statics_obj.core, iface, iid, out );
}

static ULONG WINAPI user_picker_statics_AddRef( void *iface )
{
    return winrt_obj_addref( &user_picker_statics_obj.core );
}
static ULONG WINAPI user_picker_statics_Release( void *iface )
{
    return winrt_obj_release( &user_picker_statics_obj.core );
}

static HRESULT WINAPI user_picker_statics_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &user_picker_statics_type, count, iids );
}

static HRESULT WINAPI user_picker_statics_ActivateInstance( void *iface, IInspectable **instance )
{
    struct user_picker *impl;
    if (!instance) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl = user_picker_vtbl;
    winrt_obj_init_flat( &impl->core, &user_picker_type, &impl->vtbl );
    *instance = (IInspectable *)impl;
    return S_OK;
}

static HRESULT WINAPI user_picker_statics_IsSupported( void *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static const void *user_picker_factory_vtbl[] =
{
    user_picker_statics_QueryInterface,
    user_picker_statics_AddRef,
    user_picker_statics_Release,
    user_picker_statics_GetIids,
    user_picker_GetRuntimeClassName,
    user_picker_GetTrustLevel,
    user_picker_statics_ActivateInstance,
};

static const void *user_picker_statics_vtbl[] =
{
    user_picker_statics_QueryInterface,
    user_picker_statics_AddRef,
    user_picker_statics_Release,
    user_picker_statics_GetIids,
    user_picker_GetRuntimeClassName,
    user_picker_GetTrustLevel,
    user_picker_statics_IsSupported,
};

static struct user_picker_statics user_picker_statics_obj =
{
    user_picker_factory_vtbl,
    user_picker_statics_vtbl,
};

/* ============================================================================
 * Windows.System.Diagnostics.SystemDiagnosticInfo
 * ============================================================================ */

static const GUID IID_ISystemDiagnosticInfoStatics =
    { 0xd404ac21, 0xfc7d, 0x45f0, {0x9a, 0x3f, 0x39, 0x20, 0x3a, 0xed, 0x9f, 0x7e} };
static const GUID IID_ISystemDiagnosticInfoStatics2 =
    { 0x79ded189, 0x6af9, 0x4da9, {0xa4, 0x22, 0x15, 0xf7, 0x32, 0x55, 0xb3, 0xeb} };
static const GUID IID_ISystemDiagnosticInfo =
    { 0xa290fe05, 0xdff3, 0x407f, {0x9a, 0x1b, 0x0b, 0x2b, 0x31, 0x7c, 0xa8, 0x00} };
static const GUID IID_ISystemMemoryUsage =
    { 0x17ffc595, 0x1702, 0x49cf, {0xaa, 0x27, 0x2f, 0x0a, 0x32, 0x59, 0x14, 0x04} };
static const GUID IID_ISystemMemoryUsageReport =
    { 0x38663c87, 0x2a9f, 0x403a, {0xbd, 0x19, 0x2c, 0xf3, 0xe8, 0x16, 0x95, 0x00} };
static const GUID IID_ISystemCpuUsage =
    { 0x6037b3ac, 0x02d6, 0x4234, {0x83, 0x62, 0x7f, 0xe3, 0xad, 0xc8, 0x1f, 0x5f} };
static const GUID IID_ISystemCpuUsageReport =
    { 0x2c26d0b2, 0x9483, 0x4f62, {0xab, 0x57, 0x82, 0xb2, 0x9d, 0x97, 0x19, 0xb8} };

struct sys_mem_report
{
    const void *lpVtbl;
    struct winrt_obj core;
    UINT64 total_phys;
    UINT64 avail_phys;
    UINT64 committed;
};

static void WINAPI sys_mem_report_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct sys_mem_report, core ) );
}

static const struct winrt_flat_face_entry sys_mem_report_faces[] =
{
    { &IID_ISystemMemoryUsageReport, offsetof( struct sys_mem_report, lpVtbl ) },
};
static const struct winrt_type sys_mem_report_type =
{
    "Windows.System.Diagnostics.SystemMemoryUsageReport",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, sys_mem_report_destroy, NULL, 0,
    sys_mem_report_faces, ARRAY_SIZE( sys_mem_report_faces ),
};

static HRESULT WINAPI smr_QI( void *iface, REFIID iid, void **out )
{
    struct sys_mem_report *impl = (struct sys_mem_report *)iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI smr_AddRef( void *iface ) { return winrt_obj_addref( &((struct sys_mem_report *)iface)->core ); }
static ULONG WINAPI smr_Release( void *iface )
{
    return winrt_obj_release( &((struct sys_mem_report *)iface)->core );
}
static HRESULT WINAPI smr_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &sys_mem_report_type, c, i );
}
static HRESULT WINAPI smr_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.System.Diagnostics.SystemMemoryUsageReport";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI smr_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI smr_get_TotalPhysical( void *iface, UINT64 *val )
{
    if (!val) return E_POINTER;
    *val = ((struct sys_mem_report *)iface)->total_phys;
    return S_OK;
}
static HRESULT WINAPI smr_get_Available( void *iface, UINT64 *val )
{
    if (!val) return E_POINTER;
    *val = ((struct sys_mem_report *)iface)->avail_phys;
    return S_OK;
}
static HRESULT WINAPI smr_get_Committed( void *iface, UINT64 *val )
{
    if (!val) return E_POINTER;
    *val = ((struct sys_mem_report *)iface)->committed;
    return S_OK;
}

static const void * const smr_vtbl[] =
{
    smr_QI, smr_AddRef, smr_Release, smr_GetIids, smr_GetRuntimeClassName, smr_GetTrustLevel,
    smr_get_TotalPhysical, smr_get_Available, smr_get_Committed,
};

struct sys_mem_usage
{
    const void *lpVtbl;
    struct winrt_obj core;
};

static void WINAPI sys_mem_usage_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct sys_mem_usage, core ) );
}

static const struct winrt_flat_face_entry sys_mem_usage_faces[] =
{
    { &IID_ISystemMemoryUsage, offsetof( struct sys_mem_usage, lpVtbl ) },
};
static const struct winrt_type sys_mem_usage_type =
{
    "Windows.System.Diagnostics.SystemMemoryUsage",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, sys_mem_usage_destroy, NULL, 0,
    sys_mem_usage_faces, ARRAY_SIZE( sys_mem_usage_faces ),
};

static HRESULT WINAPI smu_QI( void *iface, REFIID iid, void **out )
{
    struct sys_mem_usage *impl = (struct sys_mem_usage *)iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI smu_AddRef( void *iface ) { return winrt_obj_addref( &((struct sys_mem_usage *)iface)->core ); }
static ULONG WINAPI smu_Release( void *iface )
{
    return winrt_obj_release( &((struct sys_mem_usage *)iface)->core );
}
static HRESULT WINAPI smu_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &sys_mem_usage_type, c, i );
}
static HRESULT WINAPI smu_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.System.Diagnostics.SystemMemoryUsage";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI smu_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI smu_GetReport( void *iface, void **out )
{
    struct sys_mem_report *r;
    MEMORYSTATUSEX ms;
    if (!out) return E_POINTER;
    if (!(r = calloc( 1, sizeof(*r) ))) return E_OUTOFMEMORY;
    r->lpVtbl = smr_vtbl;
    winrt_obj_init_flat( &r->core, &sys_mem_report_type, &r->lpVtbl );
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx( &ms ))
    {
        r->total_phys = ms.ullTotalPhys;
        r->avail_phys = ms.ullAvailPhys;
        r->committed = ms.ullTotalPageFile > ms.ullAvailPageFile ? ms.ullTotalPageFile - ms.ullAvailPageFile : 0;
    }
    *out = r;
    return S_OK;
}
static const void * const smu_vtbl[] =
{
    smu_QI, smu_AddRef, smu_Release, smu_GetIids, smu_GetRuntimeClassName, smu_GetTrustLevel,
    smu_GetReport,
};

struct sys_cpu_report
{
    const void *lpVtbl;
    struct winrt_obj core;
    INT64 kernel_time;
    INT64 user_time;
    INT64 idle_time;
};

static void WINAPI sys_cpu_report_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct sys_cpu_report, core ) );
}

static const struct winrt_flat_face_entry sys_cpu_report_faces[] =
{
    { &IID_ISystemCpuUsageReport, offsetof( struct sys_cpu_report, lpVtbl ) },
};
static const struct winrt_type sys_cpu_report_type =
{
    "Windows.System.Diagnostics.SystemCpuUsageReport",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, sys_cpu_report_destroy, NULL, 0,
    sys_cpu_report_faces, ARRAY_SIZE( sys_cpu_report_faces ),
};

static HRESULT WINAPI scr_QI( void *iface, REFIID iid, void **out )
{
    struct sys_cpu_report *impl = (struct sys_cpu_report *)iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI scr_AddRef( void *iface ) { return winrt_obj_addref( &((struct sys_cpu_report *)iface)->core ); }
static ULONG WINAPI scr_Release( void *iface )
{
    return winrt_obj_release( &((struct sys_cpu_report *)iface)->core );
}
static HRESULT WINAPI scr_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &sys_cpu_report_type, c, i );
}
static HRESULT WINAPI scr_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.System.Diagnostics.SystemCpuUsageReport";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI scr_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI scr_get_KernelTime( void *iface, INT64 *val )
{
    if (!val) return E_POINTER;
    *val = ((struct sys_cpu_report *)iface)->kernel_time;
    return S_OK;
}
static HRESULT WINAPI scr_get_UserTime( void *iface, INT64 *val )
{
    if (!val) return E_POINTER;
    *val = ((struct sys_cpu_report *)iface)->user_time;
    return S_OK;
}
static HRESULT WINAPI scr_get_IdleTime( void *iface, INT64 *val )
{
    if (!val) return E_POINTER;
    *val = ((struct sys_cpu_report *)iface)->idle_time;
    return S_OK;
}
static const void * const scr_vtbl[] =
{
    scr_QI, scr_AddRef, scr_Release, scr_GetIids, scr_GetRuntimeClassName, scr_GetTrustLevel,
    scr_get_KernelTime, scr_get_UserTime, scr_get_IdleTime,
};

struct sys_cpu_usage
{
    const void *lpVtbl;
    struct winrt_obj core;
};

static void WINAPI sys_cpu_usage_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct sys_cpu_usage, core ) );
}

static const struct winrt_flat_face_entry sys_cpu_usage_faces[] =
{
    { &IID_ISystemCpuUsage, offsetof( struct sys_cpu_usage, lpVtbl ) },
};
static const struct winrt_type sys_cpu_usage_type =
{
    "Windows.System.Diagnostics.SystemCpuUsage",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, sys_cpu_usage_destroy, NULL, 0,
    sys_cpu_usage_faces, ARRAY_SIZE( sys_cpu_usage_faces ),
};

static HRESULT WINAPI scu_QI( void *iface, REFIID iid, void **out )
{
    struct sys_cpu_usage *impl = (struct sys_cpu_usage *)iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI scu_AddRef( void *iface ) { return winrt_obj_addref( &((struct sys_cpu_usage *)iface)->core ); }
static ULONG WINAPI scu_Release( void *iface )
{
    return winrt_obj_release( &((struct sys_cpu_usage *)iface)->core );
}
static HRESULT WINAPI scu_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &sys_cpu_usage_type, c, i );
}
static HRESULT WINAPI scu_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.System.Diagnostics.SystemCpuUsage";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI scu_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI scu_GetReport( void *iface, void **out )
{
    struct sys_cpu_report *r;
    FILETIME create, exit_t, kernel, user;
    if (!out) return E_POINTER;
    if (!(r = calloc( 1, sizeof(*r) ))) return E_OUTOFMEMORY;
    r->lpVtbl = scr_vtbl;
    winrt_obj_init_flat( &r->core, &sys_cpu_report_type, &r->lpVtbl );
    if (GetProcessTimes( GetCurrentProcess(), &create, &exit_t, &kernel, &user ))
    {
        r->kernel_time = ((INT64)kernel.dwHighDateTime << 32) | kernel.dwLowDateTime;
        r->user_time = ((INT64)user.dwHighDateTime << 32) | user.dwLowDateTime;
    }
    r->idle_time = (INT64)GetTickCount64() * 10000;
    *out = r;
    return S_OK;
}
static const void * const scu_vtbl[] =
{
    scu_QI, scu_AddRef, scu_Release, scu_GetIids, scu_GetRuntimeClassName, scu_GetTrustLevel,
    scu_GetReport,
};

struct sys_diag_info
{
    const void *lpVtbl;
    struct winrt_obj core;
};

static void WINAPI sys_diag_info_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct sys_diag_info, core ) );
}

static const struct winrt_flat_face_entry sys_diag_info_faces[] =
{
    { &IID_ISystemDiagnosticInfo, offsetof( struct sys_diag_info, lpVtbl ) },
};
static const struct winrt_type sys_diag_info_type =
{
    "Windows.System.Diagnostics.SystemDiagnosticInfo",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, sys_diag_info_destroy, NULL, 0,
    sys_diag_info_faces, ARRAY_SIZE( sys_diag_info_faces ),
};

static HRESULT WINAPI sdi_QI( void *iface, REFIID iid, void **out )
{
    struct sys_diag_info *impl = (struct sys_diag_info *)iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI sdi_AddRef( void *iface ) { return winrt_obj_addref( &((struct sys_diag_info *)iface)->core ); }
static ULONG WINAPI sdi_Release( void *iface )
{
    return winrt_obj_release( &((struct sys_diag_info *)iface)->core );
}
static HRESULT WINAPI sdi_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &sys_diag_info_type, c, i );
}
static HRESULT WINAPI sdi_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.System.Diagnostics.SystemDiagnosticInfo";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI sdi_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI sdi_get_MemoryUsage( void *iface, void **out )
{
    struct sys_mem_usage *u;
    if (!out) return E_POINTER;
    if (!(u = calloc( 1, sizeof(*u) ))) return E_OUTOFMEMORY;
    u->lpVtbl = smu_vtbl;
    winrt_obj_init_flat( &u->core, &sys_mem_usage_type, &u->lpVtbl );
    *out = u;
    return S_OK;
}
static HRESULT WINAPI sdi_get_CpuUsage( void *iface, void **out )
{
    struct sys_cpu_usage *u;
    if (!out) return E_POINTER;
    if (!(u = calloc( 1, sizeof(*u) ))) return E_OUTOFMEMORY;
    u->lpVtbl = scu_vtbl;
    winrt_obj_init_flat( &u->core, &sys_cpu_usage_type, &u->lpVtbl );
    *out = u;
    return S_OK;
}
static const void * const sdi_vtbl[] =
{
    sdi_QI, sdi_AddRef, sdi_Release, sdi_GetIids, sdi_GetRuntimeClassName, sdi_GetTrustLevel,
    sdi_get_MemoryUsage, sdi_get_CpuUsage,
};

struct sys_diag_factory
{
    const void *lpVtbl_factory;
    const void *lpVtbl_statics;
    const void *lpVtbl_statics2;
    struct winrt_obj core;
};
static struct sys_diag_factory sys_diag_factory_obj;

static const struct winrt_flat_face_entry sys_diag_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct sys_diag_factory, lpVtbl_factory ) },
    { &IID_ISystemDiagnosticInfoStatics, offsetof( struct sys_diag_factory, lpVtbl_statics ) },
    { &IID_ISystemDiagnosticInfoStatics2, offsetof( struct sys_diag_factory, lpVtbl_statics2 ) },
};
static const struct winrt_type sys_diag_factory_type =
{
    "Windows.System.Diagnostics.SystemDiagnosticInfo",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    sys_diag_factory_faces, ARRAY_SIZE( sys_diag_factory_faces ),
};

static HRESULT WINAPI sdi_fac_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    return winrt_obj_qi( &sys_diag_factory_obj.core, iface, iid, out );
}
static ULONG WINAPI sdi_fac_AddRef( void *iface )
{
    return winrt_obj_addref( &sys_diag_factory_obj.core );
}
static ULONG WINAPI sdi_fac_Release( void *iface )
{
    return winrt_obj_release( &sys_diag_factory_obj.core );
}
static HRESULT WINAPI sdi_fac_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &sys_diag_factory_type, c, i );
}
static HRESULT WINAPI sdi_fac_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.System.Diagnostics.SystemDiagnosticInfo";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI sdi_fac_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI sdi_fac_ActivateInstance( void *iface, IInspectable **out )
{
    if (out) *out = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI sdi_statics_GetForCurrentSystem( void *iface, void **out )
{
    struct sys_diag_info *impl;
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->lpVtbl = sdi_vtbl;
    winrt_obj_init_flat( &impl->core, &sys_diag_info_type, &impl->lpVtbl );
    *out = impl;
    return S_OK;
}
static HRESULT WINAPI sdi_statics2_IsArchitectureSupported( void *iface, INT32 arch, boolean *out )
{
    if (!out) return E_POINTER;
    /* ProcessorArchitecture_X64 = 9, X86 = 0 */
    *out = (arch == 9 || arch == 0);
    return S_OK;
}
static HRESULT WINAPI sdi_statics2_get_PreferredArchitecture( void *iface, INT32 *out )
{
    if (!out) return E_POINTER;
    *out = 9; /* ProcessorArchitecture_X64 */
    return S_OK;
}

static const void * const sdi_factory_vtbl[] =
{
    sdi_fac_QI, sdi_fac_AddRef, sdi_fac_Release,
    sdi_fac_GetIids, sdi_fac_GetRuntimeClassName, sdi_fac_GetTrustLevel,
    sdi_fac_ActivateInstance,
};
static const void * const sdi_statics_vtbl[] =
{
    sdi_fac_QI, sdi_fac_AddRef, sdi_fac_Release,
    sdi_fac_GetIids, sdi_fac_GetRuntimeClassName, sdi_fac_GetTrustLevel,
    sdi_statics_GetForCurrentSystem,
};
static const void * const sdi_statics2_vtbl[] =
{
    sdi_fac_QI, sdi_fac_AddRef, sdi_fac_Release,
    sdi_fac_GetIids, sdi_fac_GetRuntimeClassName, sdi_fac_GetTrustLevel,
    sdi_statics2_IsArchitectureSupported, sdi_statics2_get_PreferredArchitecture,
};
static struct sys_diag_factory sys_diag_factory_obj =
{
    sdi_factory_vtbl,
    sdi_statics_vtbl,
    sdi_statics2_vtbl,
};

/* Windows.System.Diagnostics.ProcessDiagnosticInfo */
static const GUID IID_IProcessDiagnosticInfoStatics =
    { 0x2f41b260, 0xb49f, 0x428c, { 0xaa, 0x0e, 0x84, 0x74, 0x4f, 0x49, 0xca, 0x95 } };
static const GUID IID_IProcessDiagnosticInfo =
    { 0xe830b04b, 0x300e, 0x4ee6, { 0xa0, 0xab, 0x5b, 0x5f, 0x52, 0x31, 0xb4, 0x34 } };

struct proc_diag_info
{
    const void *vtbl;
    struct winrt_obj core;
    UINT32 pid;
};

static void WINAPI proc_diag_info_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct proc_diag_info, core ) );
}

static const struct winrt_flat_face_entry proc_diag_info_faces[] =
{
    { &IID_IProcessDiagnosticInfo, offsetof( struct proc_diag_info, vtbl ) },
};
static const struct winrt_type proc_diag_info_type =
{
    "Windows.System.Diagnostics.ProcessDiagnosticInfo",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, proc_diag_info_destroy, NULL, 0,
    proc_diag_info_faces, ARRAY_SIZE( proc_diag_info_faces ),
};

static HRESULT WINAPI pdi_QI( void *iface, REFIID iid, void **out )
{
    struct proc_diag_info *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI pdi_AddRef( void *iface ) { return winrt_obj_addref( &((struct proc_diag_info *)iface)->core ); }
static ULONG WINAPI pdi_Release( void *iface )
{
    return winrt_obj_release( &((struct proc_diag_info *)iface)->core );
}
static HRESULT WINAPI pdi_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &proc_diag_info_type, c, i );
}
static HRESULT WINAPI pdi_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.System.Diagnostics.ProcessDiagnosticInfo", 48, n );
}
static HRESULT WINAPI pdi_get_ProcessId( void *iface, UINT32 *pid )
{
    if (pid) *pid = ((struct proc_diag_info *)iface)->pid;
    return S_OK;
}
static HRESULT WINAPI pdi_get_ExecutableFileName( void *iface, HSTRING *name )
{
    WCHAR path[MAX_PATH], *base;
    DWORD len = GetModuleFileNameW( NULL, path, ARRAY_SIZE( path ) );
    if (!name) return E_POINTER;
    if (!len) return WindowsCreateString( L"", 0, name );
    base = wcsrchr( path, '\\' );
    base = base ? base + 1 : path;
    return WindowsCreateString( base, wcslen( base ), name );
}
static HRESULT WINAPI pdi_get_Parent( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI pdi_get_ProcessStartTime( void *iface, INT64 *t ) { if (t) *t = 0; return S_OK; }
static HRESULT WINAPI pdi_get_Report( void *iface, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static const void * const pdi_vtbl[] =
{
    pdi_QI, pdi_AddRef, pdi_Release,
    pdi_GetIids, pdi_GetRuntimeClassName, sdi_fac_GetTrustLevel,
    pdi_get_ProcessId,
    pdi_get_ExecutableFileName,
    pdi_get_Parent,
    pdi_get_ProcessStartTime,
    pdi_get_Report, /* DiskUsage */
    pdi_get_Report, /* MemoryUsage */
    pdi_get_Report, /* CpuUsage */
};

struct proc_diag_factory
{
    const void *const *lpVtbl_factory;
    const void *const *lpVtbl_statics;
    struct winrt_obj core;
};
static struct proc_diag_factory proc_diag_factory_obj;

static const struct winrt_flat_face_entry proc_diag_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct proc_diag_factory, lpVtbl_factory ) },
    { &IID_IProcessDiagnosticInfoStatics, offsetof( struct proc_diag_factory, lpVtbl_statics ) },
};
static const struct winrt_type proc_diag_factory_type =
{
    "Windows.System.Diagnostics.ProcessDiagnosticInfo",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    proc_diag_factory_faces, ARRAY_SIZE( proc_diag_factory_faces ),
};

static HRESULT WINAPI pdi_fac_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    return winrt_obj_qi( &proc_diag_factory_obj.core, iface, iid, out );
}
static ULONG WINAPI pdi_fac_AddRef( void *iface )
{
    return winrt_obj_addref( &proc_diag_factory_obj.core );
}
static ULONG WINAPI pdi_fac_Release( void *iface )
{
    return winrt_obj_release( &proc_diag_factory_obj.core );
}
static HRESULT WINAPI pdi_fac_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &proc_diag_factory_type, c, i );
}
static HRESULT WINAPI pdi_statics_GetForProcesses( void *iface, void **out )
{
    if (out) *out = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI pdi_statics_GetForCurrentProcess( void *iface, void **out )
{
    struct proc_diag_info *impl;
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl = pdi_vtbl;
    winrt_obj_init_flat( &impl->core, &proc_diag_info_type, &impl->vtbl );
    impl->pid = GetCurrentProcessId();
    *out = impl;
    return S_OK;
}
static const void * const pdi_factory_vtbl[] =
{
    pdi_fac_QI, pdi_fac_AddRef, pdi_fac_Release,
    pdi_fac_GetIids, pdi_GetRuntimeClassName, sdi_fac_GetTrustLevel,
    sdi_fac_ActivateInstance,
};
static const void * const pdi_statics_vtbl[] =
{
    pdi_fac_QI, pdi_fac_AddRef, pdi_fac_Release,
    pdi_fac_GetIids, pdi_GetRuntimeClassName, sdi_fac_GetTrustLevel,
    pdi_statics_GetForProcesses,
    pdi_statics_GetForCurrentProcess,
};
static struct proc_diag_factory proc_diag_factory_obj =
{
    pdi_factory_vtbl,
    pdi_statics_vtbl,
};

/* Windows.System.Diagnostics.Telemetry.PlatformTelemetryRegistrationSettings */
static const GUID IID_IPlatformTelemetryRegistrationSettings_local =
    { 0x819a8582, 0xca19, 0x415e, { 0xbb, 0x79, 0x9c, 0x22, 0x4b, 0xfa, 0x3a, 0x73 } };

struct pt_reg_settings
{
    const void *vtbl;
    struct winrt_obj core;
    UINT32 storage_size;
    UINT32 upload_quota;
};

static void WINAPI pt_reg_settings_destroy( struct winrt_obj *obj )
{
    HeapFree( GetProcessHeap(), 0, CONTAINING_RECORD( obj, struct pt_reg_settings, core ) );
}

static const struct winrt_flat_face_entry pt_reg_settings_faces[] =
{
    { &IID_IPlatformTelemetryRegistrationSettings_local, offsetof( struct pt_reg_settings, vtbl ) },
};
static const struct winrt_type pt_reg_settings_type =
{
    "Windows.System.Diagnostics.Telemetry.PlatformTelemetryRegistrationSettings",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, pt_reg_settings_destroy, NULL, 0,
    pt_reg_settings_faces, ARRAY_SIZE( pt_reg_settings_faces ),
};

static inline struct pt_reg_settings *ptrs_from_vt( void *iface )
{
    return CONTAINING_RECORD( iface, struct pt_reg_settings, vtbl );
}

static HRESULT WINAPI ptrs_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct pt_reg_settings *impl = ptrs_from_vt( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI ptrs_AddRef( void *iface ) { return winrt_obj_addref( &ptrs_from_vt( iface )->core ); }
static ULONG WINAPI ptrs_Release( void *iface )
{
    return winrt_obj_release( &ptrs_from_vt( iface )->core );
}
static HRESULT WINAPI ptrs_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &pt_reg_settings_type, c, i );
}
static HRESULT WINAPI ptrs_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.System.Diagnostics.Telemetry.PlatformTelemetryRegistrationSettings", 74, n );
}
static HRESULT WINAPI ptrs_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI ptrs_get_StorageSize( void *iface, UINT32 *val ) { if (val) *val = ptrs_from_vt( iface )->storage_size; return S_OK; }
static HRESULT WINAPI ptrs_put_StorageSize( void *iface, UINT32 val ) { ptrs_from_vt( iface )->storage_size = val; return S_OK; }
static HRESULT WINAPI ptrs_get_UploadQuotaSize( void *iface, UINT32 *val ) { if (val) *val = ptrs_from_vt( iface )->upload_quota; return S_OK; }
static HRESULT WINAPI ptrs_put_UploadQuotaSize( void *iface, UINT32 val ) { ptrs_from_vt( iface )->upload_quota = val; return S_OK; }

static const void *ptrs_vtbl[] =
{
    ptrs_QueryInterface, ptrs_AddRef, ptrs_Release,
    ptrs_GetIids, ptrs_GetRuntimeClassName, ptrs_GetTrustLevel,
    ptrs_get_StorageSize, ptrs_put_StorageSize,
    ptrs_get_UploadQuotaSize, ptrs_put_UploadQuotaSize,
};

struct ptrs_factory_object
{
    const struct IActivationFactoryVtbl *vtbl;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry ptrs_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct ptrs_factory_object, vtbl ) },
};
static const struct winrt_type ptrs_factory_type =
{
    "Windows.System.Diagnostics.Telemetry.PlatformTelemetryRegistrationSettings",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    ptrs_factory_faces, ARRAY_SIZE( ptrs_factory_faces ),
};

static HRESULT WINAPI ptrsf_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct ptrs_factory_object *impl =
        CONTAINING_RECORD( iface, struct ptrs_factory_object, vtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI ptrsf_AddRef( IActivationFactory *iface )
{
    struct ptrs_factory_object *impl =
        CONTAINING_RECORD( iface, struct ptrs_factory_object, vtbl );

    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI ptrsf_Release( IActivationFactory *iface )
{
    struct ptrs_factory_object *impl =
        CONTAINING_RECORD( iface, struct ptrs_factory_object, vtbl );

    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI ptrsf_GetIids( IActivationFactory *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &ptrs_factory_type, c, i );
}
static HRESULT WINAPI ptrsf_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.System.Diagnostics.Telemetry.PlatformTelemetryRegistrationSettings", 74, n );
}
static HRESULT WINAPI ptrsf_GetTrustLevel( IActivationFactory *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI ptrsf_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    struct pt_reg_settings *impl;
    if (!out) return E_POINTER;
    *out = NULL;
    impl = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->vtbl = ptrs_vtbl;
    winrt_obj_init_flat( &impl->core, &pt_reg_settings_type, &impl->vtbl );
    *out = (IInspectable *)&impl->vtbl;
    return S_OK;
}

static const struct IActivationFactoryVtbl ptrsf_vtbl =
{
    ptrsf_QueryInterface, ptrsf_AddRef, ptrsf_Release,
    ptrsf_GetIids, ptrsf_GetRuntimeClassName, ptrsf_GetTrustLevel,
    ptrsf_ActivateInstance,
};
static struct ptrs_factory_object ptrs_factory_wrapper = { &ptrsf_vtbl };

HRESULT WINAPI DllGetActivationFactory( HSTRING classid, IActivationFactory **factory )
{
    const WCHAR *name = WindowsGetStringRawBuffer( classid, NULL );

    TRACE( "classid %s, factory %p.\n", debugstr_hstring( classid ), factory );

    if (!factory) return E_POINTER;
    *factory = NULL;

    if (!wcscmp( name, RuntimeClass_Windows_System_User ))
        IActivationFactory_QueryInterface( user_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( name, L"Windows.System.Launcher" ))
        IActivationFactory_QueryInterface( launcher_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( name, L"Windows.System.UserPicker" ))
        IActivationFactory_QueryInterface( (IActivationFactory *)&user_picker_statics_obj.vtbl_factory,
                                           &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( name, RuntimeClass_Windows_System_Diagnostics_Telemetry_PlatformTelemetryClient ))
    {
        struct telemetry_client *c = create_telemetry_client();
        if (c) IActivationFactory_QueryInterface( (IActivationFactory *)c, &IID_IActivationFactory,
                                                  (void **)factory );
    }
    else if (!wcscmp( name, L"Windows.System.Diagnostics.Telemetry.PlatformTelemetryRegistrationSettings" ))
        *factory = (IActivationFactory *)&ptrs_factory_wrapper.vtbl;
    else if (!wcscmp( name, L"Windows.System.Diagnostics.SystemDiagnosticInfo" ))
        IActivationFactory_QueryInterface( (IActivationFactory *)&sys_diag_factory_obj.lpVtbl_factory,
                                           &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( name, L"Windows.System.Diagnostics.ProcessDiagnosticInfo" ))
        IActivationFactory_QueryInterface( (IActivationFactory *)&proc_diag_factory_obj.lpVtbl_factory,
                                           &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( name, L"Windows.Management.Policies.NamedPolicy" ))
        IActivationFactory_QueryInterface( (IActivationFactory *)&named_policy_statics_obj.vtbl_factory,
                                           &IID_IActivationFactory, (void **)factory );

    if (*factory) return S_OK;
    return E_NOINTERFACE;
}

void windows_system_main_object_init( void )
{
    winrt_obj_init_flat_refs( &named_policy_statics_obj.core, &named_policy_statics_type,
                              &named_policy_statics_obj.vtbl_factory, 1 );
    winrt_obj_init_flat_refs( &user_picker_statics_obj.core, &user_picker_statics_type,
                              &user_picker_statics_obj.vtbl_factory, 1 );
    winrt_obj_init_flat_refs( &sys_diag_factory_obj.core, &sys_diag_factory_type,
                              &sys_diag_factory_obj.lpVtbl_factory, 1 );
    winrt_obj_init_flat_refs( &proc_diag_factory_obj.core, &proc_diag_factory_type,
                              &proc_diag_factory_obj.lpVtbl_factory, 1 );
    winrt_obj_init_flat_refs( &ptrs_factory_wrapper.core, &ptrs_factory_type,
                              &ptrs_factory_wrapper.vtbl, 1 );
}

BOOL WINAPI DllMain( HINSTANCE instance, DWORD reason, void *reserved )
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        windows_system_main_object_init();
        user_object_init();
        launcher_object_init();
    }
    return TRUE;
}

HRESULT WINAPI DllCanUnloadNow( void )
{
    return S_FALSE;
}

HRESULT WINAPI DllGetClassObject( REFCLSID clsid, REFIID riid, void **out )
{
    FIXME( "clsid %s, riid %s, out %p stub!\n", debugstr_guid( clsid ), debugstr_guid( riid ), out );
    return CLASS_E_CLASSNOTAVAILABLE;
}
