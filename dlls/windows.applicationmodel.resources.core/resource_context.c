/*
 * ResourceContext and ResourceContext factory/statics implementation for
 * Windows.ApplicationModel.Resources.Core
 *
 * Copyright (C) 2026 Wine Developers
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

#include "resources_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(resources);

/* Interface set of the ResourceContext class object (the class's own
 * interfaces; IUnknown/IInspectable are implied and are not listed). */
static const IID *const rc_class_iids[] =
{
    &IID_IActivationFactory_g_,
    &IID_IResourceContext_g,
    &IID_IResourceContext2_g,
    &IID_IResourceContextNamed_g,
    &IID_IResourceContextStatics_g,
    &IID_IResourceContextStatics2_g,
    &IID_IResourceContextStatics3_g,
    &IID_IResourceContextStatics4_g,
    &IID_IReferenceTracker_wine,
    &IID_IAgileObject,
};
/* Interface set of an activated ResourceContext instance. */
static const IID *const ctx_class_iids[] =
{
    &IID_IResourceContext_g,
    &IID_IResourceContext2_g,
    &IID_IResourceContextNamed_g,
    &IID_IReferenceTracker_wine,
    &IID_IAgileObject,
};

/* ------------------------------------------------------------------ */
/* ResourceContext: [II 5][QualifierValues 6][Reset 7][ResetQualifierValues 8]
 *                  [OverrideToMatch 9][Clone 10][Languages 11][SetLanguages 12]  */
/* ------------------------------------------------------------------ */

static inline struct res_context *ctx_from( void *iface ) { return (struct res_context *)iface; }
static inline struct res_context *ctx_named_from( void *iface ) { return (struct res_context *)((BYTE *)iface - sizeof(void *)); }
static inline struct res_context *ctx2_from( void *iface ) { return (struct res_context *)((BYTE *)iface - 2 * sizeof(void *)); }

static const void *res_context2_vtbl[];

static HRESULT WINAPI ctx_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct res_context *impl = ctx_from( iface );
    TRACE( "iid %s\n", debugstr_guid( iid ) );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IResourceContext_g ) ||
        param_iid_eq( iid, 4, ELEM_ITERABLE L"`1", ELEM_KEYVALUEPAIR L"`2", ELEM_STRING, ELEM_STRING ))
    {
        *out = &impl->vt_ctx;
        incr( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IResourceContextNamed_g ))
    {
        *out = &impl->vt_named;
        incr( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IResourceContext2_g ))
    {
        *out = &impl->vt_ctx2;
        incr( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        rc_tracker_init_flat( &impl->rt );
        *out = &impl->rt;
        incr( &impl->ref );
        return S_OK;
    }
    FIXME( "%s not implemented\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI ctx_AddRef( void *iface ) { return incr( &ctx_from( iface )->ref ); }
static ULONG WINAPI ctx_Release( void *iface )
{
    struct res_context *impl = ctx_from( iface );
    LONG ref = decr( &impl->ref );
    if (!ref && impl->qualifiers.regs) map_event_reg_free_list( &impl->qualifiers );
    if (!ref && impl->qpairs)
    {
        UINT32 i;
        for (i = 0; i < impl->qcount; i++)
        {
            HeapFree( GetProcessHeap(), 0, (void *)impl->qpairs[i].key );
            HeapFree( GetProcessHeap(), 0, (void *)impl->qpairs[i].value );
        }
        HeapFree( GetProcessHeap(), 0, impl->qpairs );
        impl->qpairs = NULL;
    }
    return ref;
}
static HRESULT WINAPI ctx_GetIids( void *iface, ULONG *c, IID **i )
{
    HRESULT hr = fill_iids_plus_param( ctx_class_iids, ARRAYSIZE( ctx_class_iids ), c, i,
                                       4, ELEM_ITERABLE L"`1", ELEM_KEYVALUEPAIR L"`2", ELEM_STRING, ELEM_STRING );
    TRACE( "seed ctx(ResourceContext) GetIids n=%lu\n", c ? *c : 0 );
    return hr;
}
static HRESULT WINAPI ctx_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCECONTEXT, n ); }
static HRESULT WINAPI ctx_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI ctx_QualifierValues( void *iface, void **out )
{
    struct res_context *impl = ctx_from( iface );
    TRACE( "get_QualifierValues\n" );
    *out = &impl->qualifiers.vt_mv;
    incr( &impl->qualifiers.ref );
    return S_OK;
}
static HRESULT WINAPI ctx_Reset( void *iface ) { TRACE( "stub\n" ); return S_OK; }
static HRESULT WINAPI ctx_ResetQualifierValues( void *iface, void *names ) { TRACE( "stub\n" ); return S_OK; }
static HRESULT WINAPI ctx_OverrideToMatch( void *iface, void *qualifiers ) { TRACE( "stub\n" ); return S_OK; }
static HRESULT WINAPI ctx_Clone( void *iface, void **out );
static HRESULT WINAPI ctx_Languages( void *iface, void **out )
{
    struct res_context *impl = ctx_from( iface );
    TRACE( "get_Languages\n" );
    *out = &impl->languages.vt_vv;
    incr( &impl->languages.ref );
    return S_OK;
}
static HRESULT WINAPI ctx_SetLanguages( void *iface, void *languages )
{
    TRACE( "stub\n" );
    return S_OK;
}
static const void *res_context_vtbl[] =
{
    ctx_QueryInterface, ctx_AddRef, ctx_Release, ctx_GetIids, ctx_GetRuntimeClassName, ctx_GetTrustLevel,
    ctx_QualifierValues, ctx_Reset, ctx_ResetQualifierValues, ctx_OverrideToMatch,
    ctx_Clone, ctx_Languages, ctx_SetLanguages,
};
/* IResourceContextNamed (unverified): [II 5][get_PackageResourceContext 6][put_PackageResourceContext 7] */
static HRESULT WINAPI ctxn_QueryInterface( void *iface, REFIID iid, void **out ) { return ctx_QueryInterface( ctx_named_from( iface ), iid, out ); }
static ULONG WINAPI ctxn_AddRef( void *iface ) { return incr( &ctx_named_from( iface )->ref ); }
static ULONG WINAPI ctxn_Release( void *iface ) { return decr( &ctx_named_from( iface )->ref ); }
static HRESULT WINAPI ctxn_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI ctxn_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCECONTEXT, n ); }
static HRESULT WINAPI ctxn_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI ctxn_GetPackageResourceContext( void *iface, void **out ) { return ctx_Clone( iface, out ); }
static HRESULT WINAPI ctxn_SetPackageResourceContext( void *iface, void *context ) { return S_OK; }
static const void *res_context_named_vtbl[] =
{
    ctxn_QueryInterface, ctxn_AddRef, ctxn_Release, ctxn_GetIids, ctxn_GetRuntimeClassName, ctxn_GetTrustLevel,
    ctxn_GetPackageResourceContext, ctxn_SetPackageResourceContext,
};

static HRESULT create_context( struct res_context **out )
{
    struct res_context *ctx = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*ctx) );
    UINT32 i;
    if (!ctx) return E_OUTOFMEMORY;
    ctx->vt_ctx = res_context_vtbl;
    ctx->vt_named = res_context_named_vtbl;
    ctx->vt_ctx2 = res_context2_vtbl;
    ctx->rt.vt_tracker = rc_tracker_vtbl;
    rc_tracker_init_flat( &ctx->rt );
    ctx->rt.primary_off = offsetof( struct res_context, rt );
    ctx->ref = 1;
    ctx->qcount = ARRAYSIZE( default_qualifiers );
    ctx->qpairs = HeapAlloc( GetProcessHeap(), 0, ctx->qcount * sizeof(*ctx->qpairs) );
    if (!ctx->qpairs) { HeapFree( GetProcessHeap(), 0, ctx ); return E_OUTOFMEMORY; }
    for (i = 0; i < ctx->qcount; i++)
    {
        ctx->qpairs[i].key = lstrdupW( default_qualifiers[i].key );
        ctx->qpairs[i].value = lstrdupW( default_qualifiers[i].value );
    }
    {
        WCHAR localeName[LOCALE_NAME_MAX_LENGTH], family[64];
        if (GetUserDefaultLocaleName( localeName, ARRAYSIZE( localeName ) ) > 0)
        {
            static const WCHAR *locale_keys[] = { L"UserLanguage", L"UserLocaleName" };
            UINT32 k;
            for (k = 0; k < ARRAYSIZE( locale_keys ); k++)
            {
                UINT32 j;
                for (j = 0; j < ctx->qcount; j++)
                    if (!lstrcmpiW( ctx->qpairs[j].key, locale_keys[k] ))
                    {
                        WCHAR *v = lstrdupW( localeName );
                        if (v)
                        {
                            HeapFree( GetProcessHeap(), 0, (void *)ctx->qpairs[j].value );
                            ctx->qpairs[j].value = v;
                        }
                        break;
                    }
            }
        }
        get_device_family( family, ARRAYSIZE( family ) );
        for (i = 0; i < ctx->qcount; i++)
            if (!lstrcmpiW( ctx->qpairs[i].key, L"DeviceFamily" ))
            {
                WCHAR *v = lstrdupW( family );
                if (v)
                {
                    HeapFree( GetProcessHeap(), 0, (void *)ctx->qpairs[i].value );
                    ctx->qpairs[i].value = v;
                }
                break;
            }
    }
    ctx->qualifiers.vt_mv = map_view_vtbl;
    ctx->qualifiers.vt_om = map_view_observable_vtbl;
    ctx->qualifiers.vt_map = map_iface_vtbl;
    ctx->qualifiers.vt_iter = map_iterable_vtbl;
    ctx->qualifiers.ref = 1;
    ctx->qualifiers.pairs = ctx->qpairs;
    ctx->qualifiers.count = ctx->qcount;
    ctx->languages.vt_ov = str_vector_observable_vtbl;
    ctx->languages.vt_vv = str_vector_vtbl;
    ctx->languages.regs = NULL;
    ctx->languages.ref = 1;
    ctx->languages.items = ctx->lang_items;
    ctx->languages.count = 2;
    {
        static const WCHAR lang_enUS[] = L"en-US";
        static const WCHAR lang_en[] = { 'e', 'n', 0 };
        static HSTRING_HEADER lang_header;
        static HSTRING_HEADER lang_header2;
        HSTRING ref;
        WindowsCreateStringReference( lang_enUS, 5, &lang_header, &ref );
        WindowsDuplicateString( ref, &ctx->lang_items[0] );
        WindowsCreateStringReference( lang_en, 2, &lang_header2, &ref );
        WindowsDuplicateString( ref, &ctx->lang_items[1] );
    }
    *out = ctx;
    return S_OK;
}

static HRESULT context_set_qualifier( struct res_context *ctx, const WCHAR *name, const WCHAR *value )
{
    UINT32 i;
    for (i = 0; i < ctx->qcount; i++)
    {
        if (!lstrcmpiW( ctx->qpairs[i].key, name ))
        {
            WCHAR *dup = lstrdupW( value );
            if (!dup) return E_OUTOFMEMORY;
            HeapFree( GetProcessHeap(), 0, (void *)ctx->qpairs[i].value );
            ctx->qpairs[i].value = dup;
            return S_OK;
        }
    }
    {
        struct kv_pair *grown = HeapReAlloc( GetProcessHeap(), 0, ctx->qpairs,
                                             (ctx->qcount + 1) * sizeof(*ctx->qpairs) );
        if (!grown) return E_OUTOFMEMORY;
        ctx->qpairs = grown;
        ctx->qpairs[ctx->qcount].key = lstrdupW( name );
        ctx->qpairs[ctx->qcount].value = lstrdupW( value );
        if (!ctx->qpairs[ctx->qcount].key || !ctx->qpairs[ctx->qcount].value) return E_OUTOFMEMORY;
        ctx->qcount++;
        ctx->qualifiers.pairs = ctx->qpairs;
        ctx->qualifiers.count = ctx->qcount;
        return S_OK;
    }
}

static HRESULT WINAPI ctx_Clone( void *iface, void **out )
{
    struct res_context *src = ctx_from( iface );
    struct res_context *ctx;
    HRESULT hr;

    TRACE( "ctx Clone\n" );
    hr = create_context( &ctx );
    if (SUCCEEDED( hr ))
    {
        UINT32 i;
        for (i = 0; i < ctx->qcount && i < src->qcount; i++)
            context_set_qualifier( ctx, src->qpairs[i].key, src->qpairs[i].value );
        *out = &ctx->vt_ctx;
    }
    return hr;
}

/* IResourceContext2 */
static HRESULT WINAPI ctx2_QueryInterface( void *iface, REFIID iid, void **out )
{
    TRACE( "ctx2_QueryInterface enter\n" );
    return ctx_QueryInterface( ctx2_from( iface ), iid, out );
}
static ULONG WINAPI ctx2_AddRef( void *iface ) { return incr( &ctx2_from( iface )->ref ); }
static ULONG WINAPI ctx2_Release( void *iface ) { return ctx_Release( &ctx2_from( iface )->vt_ctx ); }
static HRESULT WINAPI ctx2_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI ctx2_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCECONTEXT, n ); }
static HRESULT WINAPI ctx2_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI ctx2_SetQualifierValue( void *iface, HSTRING value, HSTRING name )
{
    struct res_context *impl = ctx2_from( iface );
    const WCHAR *v, *n;
    HSTRING vtmp, ntmp;
    BOOL vown, nown;
    HRESULT hr;

    if (!key_decode( value, &v, &vtmp, &vown )) v = NULL;
    if (!key_decode( name, &n, &ntmp, &nown )) n = NULL;
    TRACE( "%s = %s\n", debugstr_w( n ), debugstr_w( v ) );
    if (!n || !v)
    {
        key_release( vtmp, vown );
        key_release( ntmp, nown );
        return E_INVALIDARG;
    }
    hr = context_set_qualifier( impl, n, v );
    key_release( vtmp, vown );
    key_release( ntmp, nown );
    return hr;
}
static HRESULT WINAPI ctx2_TrySetName( void *iface, HSTRING name, INT32 *ok )
{
    FIXME( "stub\n" );
    *ok = FALSE;
    return S_OK;
}
static HRESULT WINAPI ctx2_TrySetPackage( void *iface, HSTRING package, INT32 *ok )
{
    FIXME( "stub\n" );
    *ok = FALSE;
    return S_OK;
}
static HRESULT WINAPI ctx2_SetAllQualifiers( void *iface, void *qualifiers )
{
    FIXME( "stub (IResourceContext2::SetAllQualifiers: IMapView<HSTRING,HSTRING> iteration)\n" );
    return S_OK;
}
static const void *res_context2_vtbl[] =
{
    ctx2_QueryInterface, ctx2_AddRef, ctx2_Release, ctx2_GetIids, ctx2_GetRuntimeClassName, ctx2_GetTrustLevel,
    ctx2_SetQualifierValue, ctx2_TrySetName, ctx2_TrySetPackage, ctx2_SetAllQualifiers,
};

/* ------------------------------------------------------------------ */
/* ResourceContext factory & statics                                   */
/* ------------------------------------------------------------------ */

static struct rc_factory *rcf_from( void *iface ) { return (struct rc_factory *)iface; }
static struct rc_factory *rcf_from_s( void *iface, size_t off ) { return (struct rc_factory *)((BYTE *)iface - off); }

static struct res_context *the_current_context;

HRESULT get_current_context( void **out )
{
    if (!out) return E_POINTER;
    if (!the_current_context)
    {
        HRESULT hr = create_context( &the_current_context );
        if (FAILED( hr )) return hr;
    }
    *out = &the_current_context->vt_ctx;
    incr( &the_current_context->ref );
    return S_OK;
}

static HRESULT WINAPI rcf_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct rc_factory *impl = rcf_from( iface );
    TRACE( "iid %s\n", debugstr_guid( iid ) );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IActivationFactory_g_ ))
    {
        *out = &impl->vt_primary;
        return S_OK;
    }
    if (param_iid_eq( iid, 4, ELEM_ITERABLE L"`1", ELEM_KEYVALUEPAIR L"`2", ELEM_STRING, ELEM_STRING ))
    {
        void *ctx = NULL;
        HRESULT hr = get_current_context( &ctx );
        struct res_context *impl_ctx = ctx_from( ctx );
        if (FAILED( hr )) return hr;
        *out = &impl_ctx->qualifiers.vt_mv;
        TRACE( "statics2 QI IIterable<KVP<string,string>> -> stable QualifierValues view %p\n", *out );
        incr( &impl_ctx->qualifiers.ref );
        decr( &impl_ctx->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAgileObject ))
    {
        *out = &impl->vt_primary;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IResourceContextStatics_g ))
    {
        *out = &impl->vt_statics;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IResourceContextStatics2_g ))
    {
        *out = &impl->vt_statics2;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IResourceContextStatics3_g ))
    {
        *out = &impl->vt_statics3;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IResourceContextStatics4_g ))
    {
        *out = &impl->vt_statics4;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        rc_tracker_init_flat( &impl->rt );
        *out = &impl->rt;
        return S_OK;
    }
    FIXME( "%s not implemented\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI rcf_AddRef( void *iface ) { return 2; }
static ULONG WINAPI rcf_Release( void *iface ) { return 1; }
static HRESULT WINAPI rcf_GetIids( void *iface, ULONG *c, IID **i )
{
    HRESULT hr = fill_iids( rc_class_iids, ARRAYSIZE( rc_class_iids ), c, i );
    TRACE( "seed rcf(ActivationFactory) GetIids n=%lu\n", c ? *c : 0 );
    return hr;
}
static HRESULT WINAPI rcf_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCECONTEXT, n ); }
static HRESULT WINAPI rcf_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI rcf_ActivateInstance( void *iface, void **instance )
{
    struct res_context *ctx;
    HRESULT hr;

    if (!instance) return E_POINTER;
    hr = create_context( &ctx );
    TRACE( "ResourceContext::ActivateInstance\n" );
    if (SUCCEEDED( hr )) *instance = &ctx->vt_ctx;
    return hr;
}
static const void *rc_factory_vtbl[] =
{
    rcf_QueryInterface, rcf_AddRef, rcf_Release, rcf_GetIids, rcf_GetRuntimeClassName, rcf_GetTrustLevel,
    rcf_ActivateInstance,
};
/* IResourceContextStatics: [II 5][CreateMatchingContext 6] */
static HRESULT WINAPI rcs_QueryInterface( void *iface, REFIID iid, void **out ) { return rcf_QueryInterface( rcf_from_s( iface, offsetof(struct rc_factory, vt_statics) ), iid, out ); }
static ULONG WINAPI rcs_AddRef( void *iface ) { return 2; }
static ULONG WINAPI rcs_Release( void *iface ) { return 1; }
static HRESULT WINAPI rcs_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI rcs_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCECONTEXT, n ); }
static HRESULT WINAPI rcs_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI rcs_CreateMatchingContext( void *iface, void *qualifiers, void **out )
{
    TRACE( "CreateMatchingContext\n" );
    return get_current_context( out );
}
static const void *rc_statics_vtbl[] =
{
    rcs_QueryInterface, rcs_AddRef, rcs_Release, rcs_GetIids, rcs_GetRuntimeClassName, rcs_GetTrustLevel,
    rcs_CreateMatchingContext,
};
/* IResourceContextStatics2: [II 5][GetForCurrentView 6][SetGlobalQualifierValue 7]
 *   [ResetGlobalQualifierValues 8][ResetGlobalQualifierValuesForSpecifiedQualifiers 9][GetForViewIndependentUse 10] */
static HRESULT WINAPI rc2_QueryInterface( void *iface, REFIID iid, void **out ) { return rcf_QueryInterface( rcf_from_s( iface, offsetof(struct rc_factory, vt_statics2) ), iid, out ); }
static ULONG WINAPI rc2_AddRef( void *iface ) { return 2; }
static ULONG WINAPI rc2_Release( void *iface ) { return 1; }
static HRESULT WINAPI rc2_GetIids( void *iface, ULONG *c, IID **i )
{
    HRESULT hr = fill_iids_plus_param( rc_class_iids, ARRAYSIZE( rc_class_iids ), c, i,
                                       4, ELEM_ITERABLE L"`1", ELEM_KEYVALUEPAIR L"`2", ELEM_STRING, ELEM_STRING );
    TRACE( "seed statics2(GetForViewIndependentUse) GetIids n=%lu\n", c ? *c : 0 );
    return hr;
}
static HRESULT WINAPI rc2_GetRuntimeClassName( void *iface, HSTRING *n )
{
    TRACE( "rc2_GetRuntimeClassName enter\n" );
    return className( L"Windows.ApplicationModel.Resources.Core.ResourceContext", n );
}
static HRESULT WINAPI rc2_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI rc2_GetForCurrentView( void *iface, void **out )
{
    TRACE( "GetForCurrentView\n" );
    return get_current_context( out );
}
static HRESULT WINAPI rc2_SetGlobalQualifierValue( void *iface, HSTRING value, HSTRING name ) { TRACE( "stub\n" ); return S_OK; }
static HRESULT WINAPI rc2_ResetGlobalQualifierValues( void *iface ) { return S_OK; }
static HRESULT WINAPI rc2_ResetGlobalQualifierValuesForSpecifiedQualifiers( void *iface, void *names ) { return S_OK; }
static HRESULT WINAPI rc2_GetForViewIndependentUse( void *iface, void **out )
{
    TRACE( "GetForViewIndependentUse\n" );
    return get_current_context( out );
}
static const void *rc_statics2_vtbl[] =
{
    rc2_QueryInterface, rc2_AddRef, rc2_Release, rc2_GetIids, rc2_GetRuntimeClassName, rc2_GetTrustLevel,
    rc2_GetForCurrentView, rc2_SetGlobalQualifierValue, rc2_ResetGlobalQualifierValues,
    rc2_ResetGlobalQualifierValuesForSpecifiedQualifiers, rc2_GetForViewIndependentUse,
};
static HRESULT WINAPI rc3_QueryInterface( void *iface, REFIID iid, void **out ) { return rcf_QueryInterface( rcf_from_s( iface, offsetof(struct rc_factory, vt_statics3) ), iid, out ); }
static ULONG WINAPI rc3_AddRef( void *iface ) { return 2; }
static ULONG WINAPI rc3_Release( void *iface ) { return 1; }
static HRESULT WINAPI rc3_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI rc3_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCECONTEXT, n ); }
static HRESULT WINAPI rc3_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI rc3_SetGlobalQualifierValueWithPersistence( void *iface, HSTRING value, HSTRING name, INT32 persist )
{
    TRACE( "stub\n" );
    return S_OK;
}
static const void *rc_statics3_vtbl[] =
{
    rc3_QueryInterface, rc3_AddRef, rc3_Release, rc3_GetIids, rc3_GetRuntimeClassName, rc3_GetTrustLevel,
    rc3_SetGlobalQualifierValueWithPersistence,
};
static HRESULT WINAPI rc4_QueryInterface( void *iface, REFIID iid, void **out ) { return rcf_QueryInterface( rcf_from_s( iface, offsetof(struct rc_factory, vt_statics4) ), iid, out ); }
static ULONG WINAPI rc4_AddRef( void *iface ) { return 2; }
static ULONG WINAPI rc4_Release( void *iface ) { return 1; }
static HRESULT WINAPI rc4_GetIids( void *iface, ULONG *c, IID **i ) { return fill_iids( rc_class_iids, ARRAYSIZE( rc_class_iids ), c, i ); }
static HRESULT WINAPI rc4_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCECONTEXT, n ); }
static HRESULT WINAPI rc4_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI rc4_GetForUIContext( void *iface, void *context, void **out )
{
    TRACE( "GetForUIContext\n" );
    return get_current_context( out );
}
static const void *rc_statics4_vtbl[] =
{
    rc4_QueryInterface, rc4_AddRef, rc4_Release, rc4_GetIids, rc4_GetRuntimeClassName, rc4_GetTrustLevel,
    rc4_GetForUIContext,
};
struct rc_factory rc_factory_inst =
{
    rc_factory_vtbl, rc_statics_vtbl, rc_statics2_vtbl, rc_statics3_vtbl, rc_statics4_vtbl,
    { rc_tracker_vtbl, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
      offsetof( struct rc_factory, rt ), 0, 0, 0 },
};
