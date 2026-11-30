/*
 * Copyright 2022-2025 Zhiyi Zhang for CodeWeavers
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

#include "private.h"
#include "ntstatus.h"
#include "weakreference.h"
#include "winternl.h"
#include "pathcch.h"

WINE_DEFAULT_DEBUG_CHANNEL(wintypes);

/* Windows.Foundation.Diagnostics.LoggingFields */
static const GUID IID_ILoggingFields = {0xd7f6b7af, 0x762d, 0x4579, {0x83, 0xbd, 0x52, 0xc2, 0x3b, 0xc3, 0x33, 0xbc}};

struct logging_fields
{
    const void **vtbl;
    LONG ref;
};

static const GUID IID_ILoggingFields2 =
    { 0xd7f6b7af, 0x762d, 0x4579, { 0x83, 0xbd, 0x52, 0xc2, 0x3b, 0xc3, 0x33, 0xbc } };

static HRESULT WINAPI logging_fields_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct logging_fields *impl = CONTAINING_RECORD( iface, struct logging_fields, vtbl );
    TRACE( "iface %p, iid %s.\n", iface, debugstr_guid( iid ) );
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_ILoggingFields ) ||
        IsEqualGUID( iid, &IID_ILoggingFields2 ))
    {
        *out = &impl->vtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI logging_fields_AddRef( void *iface )
{
    struct logging_fields *impl = CONTAINING_RECORD( iface, struct logging_fields, vtbl );
    return InterlockedIncrement( &impl->ref );
}
static ULONG WINAPI logging_fields_Release( void *iface )
{
    struct logging_fields *impl = CONTAINING_RECORD( iface, struct logging_fields, vtbl );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}
static HRESULT WINAPI logging_fields_GetIids( void *iface, ULONG *count, IID **iids ) { *count = 0; *iids = NULL; return S_OK; }
static HRESULT WINAPI logging_fields_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.Diagnostics.LoggingFields", 43, name );
}
static HRESULT WINAPI logging_fields_GetTrustLevel( void *iface, TrustLevel *level ) { *level = BaseTrust; return S_OK; }
static HRESULT WINAPI logging_fields_stub( void *iface, ... ) { return S_OK; }

static void *logging_fields_vtbl[150] =
{
    logging_fields_QueryInterface, logging_fields_AddRef, logging_fields_Release,
    logging_fields_GetIids, logging_fields_GetRuntimeClassName, logging_fields_GetTrustLevel,
};

static HRESULT WINAPI logging_fields_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    static BOOL initialized = FALSE;
    struct logging_fields *obj;
    int i;
    if (!initialized)
    {
        for (i = 6; i < ARRAY_SIZE(logging_fields_vtbl); i++)
            logging_fields_vtbl[i] = (void *)logging_fields_stub;
        initialized = TRUE;
    }
    if (!instance) return E_POINTER;
    if (!(obj = calloc( 1, sizeof(*obj) ))) return E_OUTOFMEMORY;
    obj->vtbl = (const void **)logging_fields_vtbl;
    obj->ref = 1;
    *instance = (IInspectable *)&obj->vtbl;
    return S_OK;
}

static HRESULT WINAPI logging_fields_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI logging_fields_factory_AddRef( IActivationFactory *iface ) { return 2; }
static ULONG WINAPI logging_fields_factory_Release( IActivationFactory *iface ) { return 1; }

static const struct IActivationFactoryVtbl logging_fields_factory_vtbl =
{
    logging_fields_factory_QueryInterface,
    logging_fields_factory_AddRef,
    logging_fields_factory_Release,
    (void *)logging_fields_GetIids,
    (void *)logging_fields_GetRuntimeClassName,
    (void *)logging_fields_GetTrustLevel,
    logging_fields_factory_ActivateInstance,
};
static struct { IActivationFactory iface; } logging_fields_factory_obj = { {&logging_fields_factory_vtbl} };
static IActivationFactory *logging_fields_activation_factory = &logging_fields_factory_obj.iface;

/* Windows.Foundation.Diagnostics.AsyncCausalityTracer */
static const GUID IID_IAsyncCausalityTracerStatics =
    { 0x50850b26, 0x267e, 0x451b, { 0xa8, 0x90, 0xab, 0x6a, 0x37, 0x02, 0x45, 0xee } };

static HRESULT WINAPI async_causality_tracer_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ) ||
        IsEqualGUID( iid, &IID_IAsyncCausalityTracerStatics ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI async_causality_tracer_AddRef( IActivationFactory *iface ) { return 2; }
static ULONG WINAPI async_causality_tracer_Release( IActivationFactory *iface ) { return 1; }
static HRESULT WINAPI async_causality_tracer_GetIids( IActivationFactory *iface, ULONG *count, IID **iids )
{ if (count) *count = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI async_causality_tracer_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.Foundation.Diagnostics.AsyncCausalityTracer", 50, name ); }
static HRESULT WINAPI async_causality_tracer_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }
static HRESULT WINAPI async_causality_tracer_stub_ok( void *iface, ... ) { return S_OK; }

static const void *async_causality_tracer_factory_vtbl[] =
{
    async_causality_tracer_QueryInterface,
    async_causality_tracer_AddRef,
    async_causality_tracer_Release,
    async_causality_tracer_GetIids,
    async_causality_tracer_GetRuntimeClassName,
    async_causality_tracer_GetTrustLevel,
    async_causality_tracer_stub_ok, /* ActivateInstance */
    async_causality_tracer_stub_ok, /* TraceOperationCreation */
    async_causality_tracer_stub_ok, /* TraceOperationCompletion */
    async_causality_tracer_stub_ok, /* TraceOperationRelation */
    async_causality_tracer_stub_ok, /* TraceSynchronousWorkStart */
    async_causality_tracer_stub_ok, /* TraceSynchronousWorkCompletion */
    async_causality_tracer_stub_ok, /* add_TracingStatusChanged */
    async_causality_tracer_stub_ok, /* remove_TracingStatusChanged */
    async_causality_tracer_stub_ok, async_causality_tracer_stub_ok,
    async_causality_tracer_stub_ok, async_causality_tracer_stub_ok,
};
static struct { const void **vtbl; } async_causality_tracer_factory_obj = { async_causality_tracer_factory_vtbl };

/* Windows.Foundation.Diagnostics.LoggingChannelOptions */
static const GUID IID_ILoggingChannelOptionsFactory =
    { 0xa93151da, 0x7faf, 0x4191, { 0x87, 0x55, 0x5e, 0x86, 0xdc, 0x65, 0xd8, 0x96 } };
static const GUID IID_ILoggingChannelOptions =
    { 0xc3e847ff, 0x0ebb, 0x4a53, { 0x8c, 0x54, 0xde, 0xc2, 0x49, 0x26, 0xcb, 0x2c } };

static HRESULT WINAPI logging_channel_options_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_ILoggingChannelOptions ))
    {
        *out = iface;
        return S_OK;
    }
    FIXME( "logging_channel_options: unknown iid %s\n", debugstr_guid(iid) );
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI logging_channel_options_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.Diagnostics.LoggingChannelOptions", 52, name );
}

static HRESULT WINAPI logging_channel_options_stub_ok( void *iface, ... ) { return S_OK; }
static const void *logging_channel_options_vtbl[] =
{
    logging_channel_options_QueryInterface,
    async_causality_tracer_AddRef,
    async_causality_tracer_Release,
    async_causality_tracer_GetIids,
    logging_channel_options_GetRuntimeClassName,
    async_causality_tracer_GetTrustLevel,
    logging_channel_options_stub_ok, logging_channel_options_stub_ok,
    logging_channel_options_stub_ok, logging_channel_options_stub_ok,
};
static struct { const void **vtbl; } logging_channel_options_obj = { logging_channel_options_vtbl };

struct logging_channel_options_factory
{
    const void **vtbl_factory;
    const void **vtbl_options_factory;
};
static struct logging_channel_options_factory logging_channel_options_factory_obj;

static HRESULT WINAPI logging_channel_options_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &logging_channel_options_factory_obj.vtbl_factory;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ILoggingChannelOptionsFactory ))
    {
        *out = &logging_channel_options_factory_obj.vtbl_options_factory;
        return S_OK;
    }
    FIXME( "logging_channel_options_factory: unknown iid %s\n", debugstr_guid(iid) );
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI logging_channel_options_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    if (!instance) return E_POINTER;
    *instance = (IInspectable *)&logging_channel_options_obj;
    return S_OK;
}

static HRESULT WINAPI logging_channel_options_factory_CreateWithGroup( void *iface, GUID group, IInspectable **instance )
{
    if (!instance) return E_POINTER;
    *instance = (IInspectable *)&logging_channel_options_obj;
    return S_OK;
}

static const void *logging_channel_options_factory_vtbl[] =
{
    logging_channel_options_factory_QueryInterface,
    async_causality_tracer_AddRef,
    async_causality_tracer_Release,
    async_causality_tracer_GetIids,
    logging_channel_options_GetRuntimeClassName,
    async_causality_tracer_GetTrustLevel,
    logging_channel_options_factory_ActivateInstance,
};
static const void *logging_channel_options_options_factory_vtbl[] =
{
    logging_channel_options_factory_QueryInterface,
    async_causality_tracer_AddRef,
    async_causality_tracer_Release,
    async_causality_tracer_GetIids,
    logging_channel_options_GetRuntimeClassName,
    async_causality_tracer_GetTrustLevel,
    logging_channel_options_factory_CreateWithGroup,
};
static struct logging_channel_options_factory logging_channel_options_factory_obj =
{
    logging_channel_options_factory_vtbl,
    logging_channel_options_options_factory_vtbl,
};

/* Windows.Foundation.Diagnostics.LoggingChannel */
static const GUID IID_ILoggingChannelFactory =
    { 0x4f50731a, 0x89cf, 0x4782, { 0xb3, 0xe0, 0xdc, 0xe8, 0xc9, 0x04, 0x76, 0xba } };
static const GUID IID_ILoggingChannelFactory2 =
    { 0x4c6ef5dd, 0x3b27, 0x4dc9, { 0x99, 0xf0, 0x29, 0x9c, 0x6e, 0x46, 0x03, 0xa1 } };
static const GUID IID_ILoggingTarget =
    { 0xe9a50343, 0x11d7, 0x4f01, { 0xb5, 0xca, 0xcf, 0x49, 0x52, 0x78, 0xc0, 0xa8 } };

static const GUID IID_ILoggingChannel2 =
    { 0xd7f6b7af, 0x762d, 0x4579, { 0x83, 0xbd, 0x52, 0xc2, 0x3b, 0xc3, 0x33, 0xbc } };
static const GUID IID_ILoggingChannel3 =
    { 0x65f16c35, 0xe388, 0x4e26, { 0xb1, 0x7a, 0xf5, 0x1c, 0xd3, 0xa8, 0x39, 0x16 } };

static HRESULT WINAPI logging_channel_QueryInterface( void *iface, REFIID iid, void **out )
{
    TRACE( "iface %p, iid %s.\n", iface, debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IClosable ) ||
        IsEqualGUID( iid, &IID_ILoggingTarget ) ||
        IsEqualGUID( iid, &IID_ILoggingChannel2 ) ||
        IsEqualGUID( iid, &IID_ILoggingChannel3 ))
    {
        *out = iface;
        IInspectable_AddRef( (IInspectable *)iface );
        return S_OK;
    }
    FIXME( "logging_channel: unknown iid %s\n", debugstr_guid(iid) );
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI logging_channel_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.Diagnostics.LoggingChannel", 45, name );
}

struct logging_channel
{
    const void **vtbl;
    LONG ref;
    HSTRING name;
};

static ULONG WINAPI logging_channel_AddRef( IInspectable *iface )
{
    struct logging_channel *ch = (struct logging_channel *)iface;
    return InterlockedIncrement( &ch->ref );
}

static ULONG WINAPI logging_channel_Release( IInspectable *iface )
{
    struct logging_channel *ch = (struct logging_channel *)iface;
    ULONG ref = InterlockedDecrement( &ch->ref );
    if (!ref)
    {
        if (ch->name) WindowsDeleteString( ch->name );
        free( ch );
    }
    return ref;
}

static HRESULT WINAPI logging_channel_get_Name( void *iface, HSTRING *value )
{
    struct logging_channel *ch = iface;
    if (!value) return E_POINTER;
    if (ch->name) return WindowsDuplicateString( ch->name, value );
    return WindowsCreateString( L"", 0, value );
}

static HRESULT WINAPI logging_channel_get_Enabled( void *iface, BOOLEAN *value )
{
    if (!value) return E_POINTER;
    *value = TRUE;
    return S_OK;
}

static HRESULT logging_channel_create( HSTRING name, IInspectable **instance );

static HRESULT WINAPI logging_channel_StartActivity( void *iface, HSTRING name, IInspectable **activity )
{
    return logging_channel_create( name, activity );
}

static HRESULT WINAPI logging_channel_StartActivityWithFields( void *iface, HSTRING name, void *fields, IInspectable **activity )
{
    return logging_channel_create( name, activity );
}

static HRESULT WINAPI logging_channel_StartActivityWithLevel( void *iface, HSTRING name, void *fields, UINT32 level, IInspectable **activity )
{
    return logging_channel_create( name, activity );
}

static HRESULT WINAPI logging_channel_StartActivityWithOptions( void *iface, HSTRING name, void *fields, UINT32 level, void *options, IInspectable **activity )
{
    return logging_channel_create( name, activity );
}

static HRESULT WINAPI logging_channel_stub_ok( void *iface, ... ) { return S_OK; }
static const void *logging_channel_vtbl[] =
{
    logging_channel_QueryInterface,
    logging_channel_AddRef,
    logging_channel_Release,
    async_causality_tracer_GetIids,
    logging_channel_GetRuntimeClassName,
    async_causality_tracer_GetTrustLevel,
    logging_channel_get_Name,
    logging_channel_get_Enabled,
    logging_channel_stub_ok, logging_channel_stub_ok,
    logging_channel_stub_ok, logging_channel_stub_ok,
    logging_channel_stub_ok,
    logging_channel_StartActivity,
    logging_channel_StartActivityWithFields,
    logging_channel_StartActivityWithLevel,
    logging_channel_StartActivityWithOptions,
    logging_channel_stub_ok,
    logging_channel_stub_ok, logging_channel_stub_ok,
    logging_channel_stub_ok, logging_channel_stub_ok,
    logging_channel_stub_ok, logging_channel_stub_ok,
    logging_channel_stub_ok, logging_channel_stub_ok,
};

static HRESULT logging_channel_create( HSTRING name, IInspectable **instance )
{
    struct logging_channel *ch;
    if (!instance) return E_POINTER;
    ch = calloc( 1, sizeof(*ch) );
    if (!ch) return E_OUTOFMEMORY;
    ch->vtbl = logging_channel_vtbl;
    ch->ref = 1;
    if (name) WindowsDuplicateString( name, &ch->name );
    *instance = (IInspectable *)ch;
    return S_OK;
}

struct logging_channel_factory
{
    const void **vtbl_factory;
    const void **vtbl_factory1;
    const void **vtbl_factory2;
};
static struct logging_channel_factory logging_channel_factory_obj;

static HRESULT WINAPI logging_channel_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &logging_channel_factory_obj.vtbl_factory;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ILoggingChannelFactory ))
    {
        *out = &logging_channel_factory_obj.vtbl_factory1;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ILoggingChannelFactory2 ))
    {
        *out = &logging_channel_factory_obj.vtbl_factory2;
        return S_OK;
    }
    FIXME( "logging_channel_factory: unknown iid %s\n", debugstr_guid(iid) );
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI logging_channel_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    return logging_channel_create( NULL, instance );
}

static HRESULT WINAPI logging_channel_factory1_Create( void *iface, HSTRING name, IInspectable **instance )
{
    return logging_channel_create( name, instance );
}

static HRESULT WINAPI logging_channel_factory2_CreateWithOptions( void *iface, HSTRING name, void *options, IInspectable **instance )
{
    return logging_channel_create( name, instance );
}

static HRESULT WINAPI logging_channel_factory2_CreateWithOptionsAndId( void *iface, HSTRING name, void *options, GUID id, IInspectable **instance )
{
    return logging_channel_create( name, instance );
}

static const void *logging_channel_factory_vtbl[] =
{
    logging_channel_factory_QueryInterface,
    async_causality_tracer_AddRef,
    async_causality_tracer_Release,
    async_causality_tracer_GetIids,
    logging_channel_GetRuntimeClassName,
    async_causality_tracer_GetTrustLevel,
    logging_channel_factory_ActivateInstance,
};
static const void *logging_channel_factory1_vtbl[] =
{
    logging_channel_factory_QueryInterface,
    async_causality_tracer_AddRef,
    async_causality_tracer_Release,
    async_causality_tracer_GetIids,
    logging_channel_GetRuntimeClassName,
    async_causality_tracer_GetTrustLevel,
    logging_channel_factory1_Create,
    logging_channel_factory2_CreateWithOptions,
};
static const void *logging_channel_factory2_vtbl[] =
{
    logging_channel_factory_QueryInterface,
    async_causality_tracer_AddRef,
    async_causality_tracer_Release,
    async_causality_tracer_GetIids,
    logging_channel_GetRuntimeClassName,
    async_causality_tracer_GetTrustLevel,
    logging_channel_factory2_CreateWithOptions,
    logging_channel_factory2_CreateWithOptionsAndId,
};
static struct logging_channel_factory logging_channel_factory_obj =
{
    logging_channel_factory_vtbl,
    logging_channel_factory1_vtbl,
    logging_channel_factory2_vtbl,
};

/* Windows.Foundation.Diagnostics.LoggingOptions
 *
 * Value-bag options object for LoggingChannel creation.  ILoggingOptions
 * {3dc7f4c9-27b7-4874-8b27-79e3e5d7b89c} carries seven get/put property pairs
 * (Keywords INT64, Tags UINT32, Task HSTRING, Opcode BYTE, ActivityId GUID,
 * RelatedActivityId GUID, CorrelationVector HSTRING) at slots 6..19.  The
 * class factory serves both IActivationFactory (ActivateInstance) and
 * ILoggingOptionsFactory {d713c6cb-98ab-464b-9f22-a3268478368a}
 * (CreateLoggingOptions slot 6, CreateWithKeywords(INT64,...) slot 7);
 * mspaint resolves the class with the factory IID directly. */
static const GUID IID_ILoggingOptionsFactory =
    { 0xd713c6cb, 0x98ab, 0x464b, { 0x9f, 0x22, 0xa3, 0x26, 0x84, 0x78, 0x36, 0x8a } };
static const GUID IID_ILoggingOptions =
    { 0x3dc7f4c9, 0x27b7, 0x4874, { 0x8b, 0x27, 0x79, 0xe3, 0xe5, 0xd7, 0xb8, 0x9c } };

struct logging_options
{
    const void **vtbl;
    LONG ref;
    INT64 keywords;
    UINT32 tags;
    HSTRING task;
    BYTE opcode;
    GUID activity_id;
    GUID related_activity_id;
    HSTRING correlation_vector;
};

static inline struct logging_options *impl_from_logging_options( void *iface )
{
    return CONTAINING_RECORD( iface, struct logging_options, vtbl );
}

static HRESULT WINAPI logging_options_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct logging_options *impl = impl_from_logging_options( iface );

    TRACE( "iface %p, iid %s.\n", iface, debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    {
        static const GUID IID_ILoggingOptions_Real =
            { 0x90bc7850, 0x0192, 0x4f5d, { 0xac, 0x26, 0x00, 0x6a, 0xda, 0xca, 0x12, 0xd8 } };
        if (IsEqualGUID( iid, &IID_IUnknown ) ||
            IsEqualGUID( iid, &IID_IInspectable ) ||
            IsEqualGUID( iid, &IID_IAgileObject ) ||
            IsEqualGUID( iid, &IID_ILoggingOptions ) ||
            IsEqualGUID( iid, &IID_ILoggingOptions_Real ))
        {
            *out = iface;
            InterlockedIncrement( &impl->ref );
            return S_OK;
        }
    }
    FIXME( "logging_options: unknown iid %s\n", debugstr_guid(iid) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI logging_options_AddRef( void *iface )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI logging_options_Release( void *iface )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        WindowsDeleteString( impl->task );
        WindowsDeleteString( impl->correlation_vector );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI logging_options_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI logging_options_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.Diagnostics.LoggingOptions", 45, name );
}

static HRESULT WINAPI logging_options_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI logging_options_get_Keywords( void *iface, INT64 *value )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    if (!value) return E_POINTER;
    *value = impl->keywords;
    return S_OK;
}

static HRESULT WINAPI logging_options_put_Keywords( void *iface, INT64 value )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    impl->keywords = value;
    return S_OK;
}

static HRESULT WINAPI logging_options_get_Tags( void *iface, UINT32 *value )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    if (!value) return E_POINTER;
    *value = impl->tags;
    return S_OK;
}

static HRESULT WINAPI logging_options_put_Tags( void *iface, UINT32 value )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    impl->tags = value;
    return S_OK;
}

static HRESULT WINAPI logging_options_get_Task( void *iface, HSTRING *value )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->task, value );
}

static HRESULT WINAPI logging_options_put_Task( void *iface, HSTRING value )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    WindowsDeleteString( impl->task );
    return WindowsDuplicateString( value, &impl->task );
}

static HRESULT WINAPI logging_options_get_Opcode( void *iface, BYTE *value )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    if (!value) return E_POINTER;
    *value = impl->opcode;
    return S_OK;
}

static HRESULT WINAPI logging_options_put_Opcode( void *iface, BYTE value )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    impl->opcode = value;
    return S_OK;
}

static HRESULT WINAPI logging_options_get_ActivityId( void *iface, GUID *value )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    if (!value) return E_POINTER;
    *value = impl->activity_id;
    return S_OK;
}

static HRESULT WINAPI logging_options_put_ActivityId( void *iface, const GUID *value )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    if (value) impl->activity_id = *value;
    return S_OK;
}

static HRESULT WINAPI logging_options_get_RelatedActivityId( void *iface, GUID *value )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    if (!value) return E_POINTER;
    *value = impl->related_activity_id;
    return S_OK;
}

static HRESULT WINAPI logging_options_put_RelatedActivityId( void *iface, const GUID *value )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    if (value) impl->related_activity_id = *value;
    return S_OK;
}

static HRESULT WINAPI logging_options_get_CorrelationVector( void *iface, HSTRING *value )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->correlation_vector, value );
}

static HRESULT WINAPI logging_options_put_CorrelationVector( void *iface, HSTRING value )
{
    struct logging_options *impl = impl_from_logging_options( iface );
    WindowsDeleteString( impl->correlation_vector );
    return WindowsDuplicateString( value, &impl->correlation_vector );
}

static const void *logging_options_vtbl[] =
{
    logging_options_QueryInterface,
    logging_options_AddRef,
    logging_options_Release,
    logging_options_GetIids,
    logging_options_GetRuntimeClassName,
    logging_options_GetTrustLevel,
    logging_options_get_Keywords,          /* 6 */
    logging_options_put_Keywords,
    logging_options_get_Tags,
    logging_options_put_Tags,
    logging_options_get_Task,
    logging_options_put_Task,
    logging_options_get_Opcode,
    logging_options_put_Opcode,
    logging_options_get_ActivityId,
    logging_options_put_ActivityId,
    logging_options_get_RelatedActivityId,
    logging_options_put_RelatedActivityId,
    logging_options_get_CorrelationVector,
    logging_options_put_CorrelationVector, /* 19 */
};

static struct logging_options *create_logging_options( INT64 keywords )
{
    struct logging_options *obj;

    if (!(obj = calloc( 1, sizeof(*obj) ))) return NULL;
    obj->vtbl = logging_options_vtbl;
    obj->ref = 1;
    obj->keywords = keywords;
    WindowsCreateString( L"", 0, &obj->task );
    WindowsCreateString( L"", 0, &obj->correlation_vector );
    return obj;
}

struct logging_options_factory
{
    const void **vtbl_factory;
    const void **vtbl_options_factory;
};
static struct logging_options_factory logging_options_factory_obj;

static HRESULT WINAPI logging_options_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &logging_options_factory_obj.vtbl_factory;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ILoggingOptionsFactory ))
    {
        *out = &logging_options_factory_obj.vtbl_options_factory;
        return S_OK;
    }
    FIXME( "logging_options_factory: unknown iid %s\n", debugstr_guid(iid) );
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI logging_options_factory_ActivateInstance( IActivationFactory *iface,
                                                                IInspectable **instance )
{
    struct logging_options *obj;

    if (!instance) return E_POINTER;
    if (!(obj = create_logging_options( 0 ))) return E_OUTOFMEMORY;
    *instance = (IInspectable *)&obj->vtbl;
    return S_OK;
}

static HRESULT WINAPI logging_options_factory_CreateLoggingOptions( void *iface,
                                                                    IInspectable **instance )
{
    struct logging_options *obj;

    if (!instance) return E_POINTER;
    if (!(obj = create_logging_options( 0 ))) return E_OUTOFMEMORY;
    *instance = (IInspectable *)&obj->vtbl;
    return S_OK;
}

static HRESULT WINAPI logging_options_factory_CreateWithKeywords( void *iface, INT64 keywords,
                                                                  IInspectable **instance )
{
    struct logging_options *obj;

    if (!instance) return E_POINTER;
    if (!(obj = create_logging_options( keywords ))) return E_OUTOFMEMORY;
    *instance = (IInspectable *)&obj->vtbl;
    return S_OK;
}

static const void *logging_options_factory_vtbl[] =
{
    logging_options_factory_QueryInterface,
    async_causality_tracer_AddRef,
    async_causality_tracer_Release,
    async_causality_tracer_GetIids,
    logging_options_GetRuntimeClassName,
    async_causality_tracer_GetTrustLevel,
    logging_options_factory_ActivateInstance,
};

static const void *logging_options_options_factory_vtbl[] =
{
    logging_options_factory_QueryInterface,
    async_causality_tracer_AddRef,
    async_causality_tracer_Release,
    async_causality_tracer_GetIids,
    logging_options_GetRuntimeClassName,
    async_causality_tracer_GetTrustLevel,
    logging_options_factory_CreateWithKeywords, /* 6 — ILoggingOptionsFactory::CreateWithKeywords */
    logging_options_factory_CreateLoggingOptions, /* 7 — ILoggingOptionsFactory::CreateLoggingOptions */
};

static struct logging_options_factory logging_options_factory_obj =
{
    logging_options_factory_vtbl,
    logging_options_options_factory_vtbl,
};

/* Windows.Foundation.GuidHelper (IGuidHelperStatics {59c7966b-ae52-5283-ad7f-a1b9e9678add}) */
static const GUID IID_IGuidHelperStatics =
    { 0x59c7966b, 0xae52, 0x5283, { 0xad, 0x7f, 0xa1, 0xb9, 0xe9, 0x67, 0x8a, 0xdd } };

struct guid_helper_factory
{
    const void **vtbl_factory;
    const void **vtbl_statics;
};
static struct guid_helper_factory guid_helper_factory_obj;

static HRESULT WINAPI guid_helper_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &guid_helper_factory_obj.vtbl_factory;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IGuidHelperStatics ))
    {
        *out = &guid_helper_factory_obj.vtbl_statics;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI guid_helper_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.GuidHelper", 29, name );
}

static HRESULT WINAPI guid_helper_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    if (instance) *instance = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI guid_helper_CreateNewGuid( void *iface, GUID *value )
{
    static LONG seq;
    FILETIME ft = { 0 };
    LARGE_INTEGER qpc = { 0 };
    ULONG s;

    if (!value) return E_POINTER;
    GetSystemTimeAsFileTime( &ft );
    QueryPerformanceCounter( &qpc );
    s = (ULONG)InterlockedIncrement( &seq );
    value->Data1 = ft.dwLowDateTime ^ (ULONG)qpc.LowPart ^ (s * 0x9e3779b9u);
    value->Data2 = (USHORT)(ft.dwHighDateTime ^ (qpc.HighPart & 0xffff));
    value->Data3 = (USHORT)(((qpc.LowPart >> 16) & 0x0fff) | 0x4000);
    value->Data4[0] = (BYTE)(((s >> 8) & 0x3f) | 0x80);
    value->Data4[1] = (BYTE)(s & 0xff);
    value->Data4[2] = (BYTE)(GetCurrentProcessId() & 0xff);
    value->Data4[3] = (BYTE)((GetCurrentProcessId() >> 8) & 0xff);
    value->Data4[4] = (BYTE)(GetCurrentThreadId() & 0xff);
    value->Data4[5] = (BYTE)((GetCurrentThreadId() >> 8) & 0xff);
    value->Data4[6] = (BYTE)((ft.dwLowDateTime >> 8) & 0xff);
    value->Data4[7] = (BYTE)((qpc.LowPart >> 24) ^ (s & 0xff));
    return S_OK;
}

static HRESULT WINAPI guid_helper_get_Empty( void *iface, GUID *value )
{
    if (!value) return E_POINTER;
    memset( value, 0, sizeof(*value) );
    return S_OK;
}

static HRESULT WINAPI guid_helper_Equals( void *iface, const GUID *target, const GUID *value, BYTE *result )
{
    if (!target || !value || !result) return E_POINTER;
    *result = IsEqualGUID( target, value ) ? 1 : 0;
    return S_OK;
}

static const void *guid_helper_factory_vtbl[] =
{
    guid_helper_QueryInterface,
    async_causality_tracer_AddRef,
    async_causality_tracer_Release,
    async_causality_tracer_GetIids,
    guid_helper_GetRuntimeClassName,
    async_causality_tracer_GetTrustLevel,
    guid_helper_ActivateInstance,
};

static const void *guid_helper_statics_vtbl[] =
{
    guid_helper_QueryInterface,
    async_causality_tracer_AddRef,
    async_causality_tracer_Release,
    async_causality_tracer_GetIids,
    guid_helper_GetRuntimeClassName,
    async_causality_tracer_GetTrustLevel,
    guid_helper_CreateNewGuid,
    guid_helper_get_Empty,
    guid_helper_Equals,
};

static struct guid_helper_factory guid_helper_factory_obj =
{
    guid_helper_factory_vtbl,
    guid_helper_statics_vtbl,
};

/* =========================================================================
 * Windows.Foundation.Deferral
 * ========================================================================= */
static const GUID IID_IDeferral_local =
    { 0xd6269732, 0x3b7f, 0x46a7, { 0xb4, 0x0b, 0x4f, 0xdc, 0xa2, 0xa2, 0xc6, 0x93 } };
static const GUID IID_IDeferralFactory_local =
    { 0x65a1ecc5, 0x3fb5, 0x4832, { 0x8c, 0xa9, 0xf0, 0x61, 0xb2, 0x81, 0xd1, 0x3a } };
static const GUID IID_IClosable_local =
    { 0x30d5a829, 0x7fa4, 0x4026, { 0x83, 0xbb, 0xd7, 0x5b, 0xae, 0x4e, 0xa9, 0x9e } };

struct deferral_handler_vtbl
{
    HRESULT (WINAPI *QueryInterface)(void *iface, REFIID iid, void **out);
    ULONG (WINAPI *AddRef)(void *iface);
    ULONG (WINAPI *Release)(void *iface);
    HRESULT (WINAPI *Invoke)(void *iface);
};

struct deferral_obj
{
    const void **vtbl;
    const void **vtbl_closable;
    LONG ref;
    LONG completed;
    IUnknown *handler;
};

static inline struct deferral_obj *deferral_from_closable(void *iface)
{
    return CONTAINING_RECORD(iface, struct deferral_obj, vtbl_closable);
}

static HRESULT WINAPI deferral_QueryInterface(void *iface, REFIID iid, void **out)
{
    struct deferral_obj *impl = iface;
    if (!out) return E_POINTER;
    *out = NULL;
    if (IsEqualGUID(iid, &IID_IUnknown) ||
        IsEqualGUID(iid, &IID_IInspectable) ||
        IsEqualGUID(iid, &IID_IAgileObject) ||
        IsEqualGUID(iid, &IID_IDeferral_local))
        *out = &impl->vtbl;
    else if (IsEqualGUID(iid, &IID_IClosable_local))
        *out = &impl->vtbl_closable;
    else
        return E_NOINTERFACE;
    InterlockedIncrement(&impl->ref);
    return S_OK;
}

static ULONG WINAPI deferral_AddRef(void *iface)
{
    struct deferral_obj *impl = iface;
    return InterlockedIncrement(&impl->ref);
}

static ULONG WINAPI deferral_Release(void *iface)
{
    struct deferral_obj *impl = iface;
    ULONG ref = InterlockedDecrement(&impl->ref);
    if (!ref)
    {
        if (impl->handler) IUnknown_Release(impl->handler);
        free(impl);
    }
    return ref;
}

static HRESULT WINAPI deferral_GetIids(void *iface, ULONG *count, IID **iids)
{
    if (!count || !iids) return E_POINTER;
    *count = 2;
    *iids = CoTaskMemAlloc(2 * sizeof(IID));
    if (!*iids) return E_OUTOFMEMORY;
    (*iids)[0] = IID_IDeferral_local;
    (*iids)[1] = IID_IClosable_local;
    return S_OK;
}

static HRESULT WINAPI deferral_GetRuntimeClassName(void *iface, HSTRING *name)
{
    return WindowsCreateString(L"Windows.Foundation.Deferral", 27, name);
}

static HRESULT WINAPI deferral_GetTrustLevel(void *iface, TrustLevel *level)
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI deferral_Complete(void *iface)
{
    struct deferral_obj *impl = iface;
    IUnknown *handler;
    if (InterlockedExchange(&impl->completed, 1)) return S_OK;
    handler = impl->handler;
    impl->handler = NULL;
    if (handler)
    {
        const struct deferral_handler_vtbl *vtbl = *(const struct deferral_handler_vtbl **)handler;
        HRESULT hr = vtbl->Invoke(handler);
        IUnknown_Release(handler);
        return hr;
    }
    return S_OK;
}

static HRESULT WINAPI deferral_closable_QueryInterface(void *iface, REFIID iid, void **out)
{
    return deferral_QueryInterface(deferral_from_closable(iface), iid, out);
}

static ULONG WINAPI deferral_closable_AddRef(void *iface)
{
    return deferral_AddRef(deferral_from_closable(iface));
}

static ULONG WINAPI deferral_closable_Release(void *iface)
{
    return deferral_Release(deferral_from_closable(iface));
}

static HRESULT WINAPI deferral_closable_Close(void *iface)
{
    return deferral_Complete(deferral_from_closable(iface));
}

static const void *deferral_vtbl[] =
{
    deferral_QueryInterface,
    deferral_AddRef,
    deferral_Release,
    deferral_GetIids,
    deferral_GetRuntimeClassName,
    deferral_GetTrustLevel,
    deferral_Complete,
};

static const void *deferral_closable_vtbl[] =
{
    deferral_closable_QueryInterface,
    deferral_closable_AddRef,
    deferral_closable_Release,
    deferral_GetIids,
    deferral_GetRuntimeClassName,
    deferral_GetTrustLevel,
    deferral_closable_Close,
};

static HRESULT WINAPI deferral_factory_QueryInterface(void *iface, REFIID iid, void **out)
{
    if (!out) return E_POINTER;
    *out = NULL;
    if (IsEqualGUID(iid, &IID_IUnknown) ||
        IsEqualGUID(iid, &IID_IInspectable) ||
        IsEqualGUID(iid, &IID_IAgileObject) ||
        IsEqualGUID(iid, &IID_IActivationFactory) ||
        IsEqualGUID(iid, &IID_IDeferralFactory_local))
    {
        *out = iface;
        return S_OK;
    }
    return E_NOINTERFACE;
}

static HRESULT WINAPI deferral_factory_Create(void *iface, IUnknown *handler, void **out)
{
    struct deferral_obj *impl;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!handler) return E_POINTER;
    impl = calloc(1, sizeof(*impl));
    if (!impl) return E_OUTOFMEMORY;
    impl->vtbl = deferral_vtbl;
    impl->vtbl_closable = deferral_closable_vtbl;
    impl->ref = 1;
    impl->handler = handler;
    IUnknown_AddRef(handler);
    *out = &impl->vtbl;
    return S_OK;
}

static const void *deferral_factory_vtbl[] =
{
    deferral_factory_QueryInterface,
    async_causality_tracer_AddRef,
    async_causality_tracer_Release,
    async_causality_tracer_GetIids,
    deferral_GetRuntimeClassName,
    async_causality_tracer_GetTrustLevel,
    deferral_factory_Create,
};

static struct { const void **vtbl; } deferral_factory_obj = { deferral_factory_vtbl };

HRESULT diagnostics_get_activation_factory( const WCHAR *buffer, IActivationFactory **factory )
{
    if (!wcscmp(buffer, L"Windows.Foundation.Diagnostics.LoggingFields"))
    {
        IActivationFactory_AddRef((*factory = logging_fields_activation_factory));
        return S_OK;
    }
    if (!wcscmp(buffer, L"Windows.Foundation.Diagnostics.AsyncCausalityTracer"))
    {
        *factory = (IActivationFactory *)&async_causality_tracer_factory_obj;
        return S_OK;
    }
    if (!wcscmp(buffer, L"Windows.Foundation.Diagnostics.LoggingChannelOptions"))
    {
        *factory = (IActivationFactory *)&logging_channel_options_factory_obj;
        return S_OK;
    }
    if (!wcscmp(buffer, L"Windows.Foundation.Diagnostics.LoggingChannel"))
    {
        *factory = (IActivationFactory *)&logging_channel_factory_obj;
        return S_OK;
    }
    if (!wcscmp(buffer, L"Windows.Foundation.Diagnostics.LoggingOptions"))
    {
        *factory = (IActivationFactory *)&logging_options_factory_obj.vtbl_factory;
        return S_OK;
    }
    if (!wcscmp(buffer, L"Windows.Foundation.GuidHelper"))
    {
        *factory = (IActivationFactory *)&guid_helper_factory_obj.vtbl_factory;
        return S_OK;
    }
    if (!wcscmp(buffer, L"Windows.Foundation.Deferral"))
    {
        *factory = (IActivationFactory *)&deferral_factory_obj;
        return S_OK;
    }
    return E_NOINTERFACE;
}

