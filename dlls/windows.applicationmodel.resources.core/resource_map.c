/*
 * ResourceMap, ResourceCandidate, ResourceQualifier, and NamedResource
 * implementation for Windows.ApplicationModel.Resources.Core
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

static const struct winrt_type qualifier_type;
static const struct winrt_type res_candidate_type;
static const struct winrt_type res_map_type;
static const struct winrt_type named_resource_type;
static const struct winrt_type map_nr_iter_type;
static const struct winrt_type map_nr_kvp_type;
static HRESULT WINAPI named_resource_tracker_face( struct winrt_obj *obj, REFIID iid, void **out );

/* CoreRT's RCW probes IReferenceTracker {11d3b13a} on every projected object,
 * including the flat ResourceCandidate / NamedResource faces; the shared
 * combase tracker face answers it (same shape the factory faces serve). */
extern HRESULT WINAPI RoapiGetTrackerFace( void *owner, INT32 type, UINT32 count, void **out );

/* ------------------------------------------------------------------ */
/* ResourceQualifier: [II 5][QualifierName 6][QualifierValue 7][IsDefault 8][IsMatch 9][Score 10] */
/* ------------------------------------------------------------------ */

struct qualifier
{
    const void *vt_q;
    struct winrt_obj core;
    const WCHAR *name;
    const WCHAR *value;
};
static inline struct qualifier *q_from( void *iface ) { return (struct qualifier *)iface; }
static HRESULT WINAPI q_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct qualifier *impl = q_from( iface );

    TRACE( "q_QueryInterface enter\n" );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI q_AddRef( void *iface ) { return winrt_obj_addref( &q_from( iface )->core ); }
static ULONG WINAPI q_Release( void *iface ) { return winrt_obj_release( &q_from( iface )->core ); }
static HRESULT WINAPI q_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &qualifier_type, c, i ); }
static HRESULT WINAPI q_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCEQUALIFIER, n ); }
static HRESULT WINAPI q_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI q_Name( void *iface, HSTRING *n )
{
    TRACE( "q get_QualifierName %s\n", debugstr_w( q_from( iface )->name ));
    return WindowsCreateString( q_from( iface )->name, (UINT32)lstrlenW( q_from( iface )->name ), n );
}
static HRESULT WINAPI q_Value( void *iface, HSTRING *v )
{
    TRACE( "q get_QualifierValue %s=%s\n", debugstr_w( q_from( iface )->name ), debugstr_w( q_from( iface )->value ));
    return WindowsCreateString( q_from( iface )->value, (UINT32)lstrlenW( q_from( iface )->value ), v );
}
static HRESULT WINAPI q_IsDefault( void *iface, INT32 *v ) { TRACE( "q get_IsDefault\n" ); *v = TRUE; return S_OK; }
static HRESULT WINAPI q_IsMatch( void *iface, INT32 *v ) { TRACE( "q get_IsMatch\n" ); *v = TRUE; return S_OK; }
static HRESULT WINAPI q_Score( void *iface, DOUBLE *v ) { TRACE( "q get_Score\n" ); *v = 1.0; return S_OK; }
static const void *qualifier_vtbl[] =
{
    q_QueryInterface, q_AddRef, q_Release, q_GetIids, q_GetRuntimeClassName, q_GetTrustLevel,
    q_Name, q_Value, q_IsDefault, q_IsMatch, q_Score,
};

static const struct winrt_flat_face_entry qualifier_faces[] =
{
    { &IID_IResourceQualifier_g, offsetof( struct qualifier, vt_q ) },
};
static const struct winrt_type qualifier_type =
{
    "Windows.ApplicationModel.Resources.Core.ResourceQualifier",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    qualifier_faces, ARRAY_SIZE( qualifier_faces ),
};

/* ------------------------------------------------------------------ */
/* ResourceCandidate: [II 5][Qualifiers 6][IsMatch 7][IsMatchAsDefault 8][IsDefault 9]
 *                    [ValueAsString 10][GetValueAsFileAsync 11][GetQualifierValue 12]
 * IResourceCandidate2: [II 5][GetValueAsStreamAsync 6]
 * IResourceCandidate3: [II 5][Kind 6]                                                       */
/* ------------------------------------------------------------------ */

static inline struct res_candidate *cand_from( void *iface ) { return (struct res_candidate *)iface; }
static inline struct res_candidate *cand2_from( void *iface ) { return (struct res_candidate *)((BYTE *)iface - sizeof(void *)); }
static inline struct res_candidate *cand3_from( void *iface ) { return (struct res_candidate *)((BYTE *)iface - 2 * sizeof(void *)); }

static HRESULT WINAPI res_candidate_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct res_candidate *impl = CONTAINING_RECORD( obj, struct res_candidate, core );

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
        return winrt_tracker_face_qi( impl, iid, out );
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI cand_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct res_candidate *impl = cand_from( iface );

    TRACE( "iid %s\n", debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI cand_AddRef( void *iface ) { return winrt_obj_addref( &cand_from( iface )->core ); }
static ULONG WINAPI cand_Release( void *iface ) { return winrt_obj_release( &cand_from( iface )->core ); }
static HRESULT WINAPI cand_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &res_candidate_type, c, i ); }
static HRESULT WINAPI cand_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCECANDIDATE, n ); }
static HRESULT WINAPI cand_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI cand_Qualifiers( void *iface, void **out )
{
    struct res_candidate *impl = cand_from( iface );
    struct iface_vector *vec;
    void **items;
    UINT32 i;

    TRACE( "cand_Qualifiers enter\n" );

    *out = NULL;
    items = impl->qcount ? HeapAlloc( GetProcessHeap(), 0, impl->qcount * sizeof(*items) ) : NULL;
    if (impl->qcount && !items) return E_OUTOFMEMORY;
    for (i = 0; i < impl->qcount; i++)
    {
        struct qualifier *q = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*q) );
        if (!q) break;
        q->vt_q = qualifier_vtbl;
        winrt_obj_init_flat( &q->core, &qualifier_type, &q->vt_q );
        q->name = impl->qpairs[i].key;
        q->value = impl->qpairs[i].value;
        items[i] = &q->vt_q;
    }
    vec = HeapAlloc( GetProcessHeap(), 0, sizeof(*vec) );
    if (!vec) { HeapFree( GetProcessHeap(), 0, items ); return E_OUTOFMEMORY; }
    iface_vector_init( vec );
    vec->items = items;
    vec->count = impl->qcount;
    vec->elem = ELEM_RESQUALIFIER;
    *out = &vec->vt_vv;
    return S_OK;
}
static HRESULT WINAPI cand_IsMatch( void *iface, INT32 *v ) { TRACE( "cand get_IsMatch\n" ); *v = TRUE; return S_OK; }
static HRESULT WINAPI cand_IsMatchAsDefault( void *iface, INT32 *v ) { TRACE( "cand get_IsMatchAsDefault\n" ); *v = TRUE; return S_OK; }
static HRESULT WINAPI cand_IsDefault( void *iface, INT32 *v )
{
    TRACE( "cand get_IsDefault\n" );
    *v = cand_from( iface )->is_default;
    return S_OK;
}
static HRESULT WINAPI cand_ValueAsString( void *iface, HSTRING *v )
{
    struct res_candidate *impl = cand_from( iface );
    TRACE( "cand get_ValueAsString\n" );
    return WindowsCreateString( impl->value, (UINT32)lstrlenW( impl->value ), v );
}
static HRESULT WINAPI cand_GetValueAsFileAsync( void *iface, void **op )
{
    if (!op) return E_POINTER;
    FIXME( "stub\n" );
    *op = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI cand_GetQualifierValue( void *iface, HSTRING name, HSTRING *value )
{
    struct res_candidate *impl = cand_from( iface );
    const WCHAR *raw;
    HSTRING tmp;
    BOOL owned;
    HRESULT hr = ELEMENT_NOT_FOUND_E;
    UINT32 i;

    TRACE( "cand_GetQualifierValue enter\n" );

    if (!key_decode( name, &raw, &tmp, &owned )) return ELEMENT_NOT_FOUND_E;
    for (i = 0; raw && i < impl->qcount; i++)
    {
        if (!lstrcmpiW( raw, impl->qpairs[i].key ))
        {
            hr = WindowsCreateString( impl->qpairs[i].value, (UINT32)lstrlenW( impl->qpairs[i].value ), value );
            break;
        }
    }
    key_release( tmp, owned );
    return hr;
}
static const void *res_candidate_vtbl[] =
{
    cand_QueryInterface, cand_AddRef, cand_Release, cand_GetIids, cand_GetRuntimeClassName, cand_GetTrustLevel,
    cand_Qualifiers, cand_IsMatch, cand_IsMatchAsDefault, cand_IsDefault,
    cand_ValueAsString, cand_GetValueAsFileAsync, cand_GetQualifierValue,
};
static HRESULT WINAPI cand2_QueryInterface( void *iface, REFIID iid, void **out ) { return cand_QueryInterface( cand2_from( iface ), iid, out ); }
static ULONG WINAPI cand2_AddRef( void *iface ) { return winrt_obj_addref( &cand2_from( iface )->core ); }
static ULONG WINAPI cand2_Release( void *iface ) { return winrt_obj_release( &cand2_from( iface )->core ); }
static HRESULT WINAPI cand2_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &res_candidate_type, c, i ); }
static HRESULT WINAPI cand2_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCECANDIDATE, n ); }
static HRESULT WINAPI cand2_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI cand2_GetValueAsStreamAsync( void *iface, void **op ) { FIXME( "stub\n" ); *op = NULL; return E_NOTIMPL; }
static const void *res_candidate2_vtbl[] =
{
    cand2_QueryInterface, cand2_AddRef, cand2_Release, cand2_GetIids, cand2_GetRuntimeClassName, cand2_GetTrustLevel,
    cand2_GetValueAsStreamAsync, cand_IsDefault,
};
static HRESULT WINAPI cand3_QueryInterface( void *iface, REFIID iid, void **out ) { return cand_QueryInterface( cand3_from( iface ), iid, out ); }
static ULONG WINAPI cand3_AddRef( void *iface ) { return winrt_obj_addref( &cand3_from( iface )->core ); }
static ULONG WINAPI cand3_Release( void *iface ) { return winrt_obj_release( &cand3_from( iface )->core ); }
static HRESULT WINAPI cand3_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &res_candidate_type, c, i ); }
static HRESULT WINAPI cand3_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCECANDIDATE, n ); }
static HRESULT WINAPI cand3_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI cand3_Kind( void *iface, INT32 *kind ) { TRACE( "cand3 get_Kind\n" ); *kind = 1 /* String */; return S_OK; }
static const void *res_candidate3_vtbl[] =
{
    cand3_QueryInterface, cand3_AddRef, cand3_Release, cand3_GetIids, cand3_GetRuntimeClassName, cand3_GetTrustLevel,
    cand3_Kind,
};

static const struct winrt_flat_face_entry res_candidate_faces[] =
{
    { &IID_IResourceCandidate_g, offsetof( struct res_candidate, vt_cand ) },
    { &IID_IResourceCandidate2_g, offsetof( struct res_candidate, vt_cand2 ) },
    { &IID_IResourceCandidate3_g, offsetof( struct res_candidate, vt_cand3 ) },
};
static const struct winrt_type res_candidate_type =
{
    "Windows.ApplicationModel.Resources.Core.ResourceCandidate",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    res_candidate_faces, ARRAY_SIZE( res_candidate_faces ),
};

/* ------------------------------------------------------------------ */
/* ResourceMap: [II 5][Uri 6][GetValue 7][GetValueForContext 8][GetSubtree 9] */
/* ------------------------------------------------------------------ */

#define MAX_SUBTREES 64
static struct res_map *subtree_maps[MAX_SUBTREES];
static UINT32 subtree_count;
static CRITICAL_SECTION subtree_cs;
static volatile LONG cs_done;

struct res_map main_map;

static inline pri_index *map_pri( struct res_map *m )
{
    if (m && m->pri) return m->pri;
    init_pri();
    return the_index;
}

static inline struct res_map *map_from( void *iface ) { return (struct res_map *)iface; }
static inline struct res_map *map2_from( void *iface ) { return (struct res_map *)((BYTE *)iface - sizeof(void *)); }
static inline struct res_map *mapview_from( void *iface ) { return (struct res_map *)((BYTE *)iface - 2 * sizeof(void *)); }
static inline struct res_map *mapiter_from( void *iface ) { return (struct res_map *)((BYTE *)iface - 3 * sizeof(void *)); }

static void ensure_cs(void)
{
    if (InterlockedCompareExchange(&cs_done, 1, 0)) return;
    InitializeCriticalSection( &subtree_cs );
    InterlockedExchange(&cs_done, 2);
}

static HRESULT create_candidate( const WCHAR *full, WCHAR *value, const pri_qual *quals, UINT32 qcount,
                                 struct res_candidate **out )
{
    struct res_candidate *cand;

    if (!out) return E_POINTER;
    cand = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*cand) );
    if (!cand) return E_OUTOFMEMORY;
    cand->vt_cand = res_candidate_vtbl;
    cand->vt_cand2 = res_candidate2_vtbl;
    cand->vt_cand3 = res_candidate3_vtbl;
    winrt_obj_init_flat( &cand->core, &res_candidate_type, &cand->vt_cand );
    cand->core.tracker_face = res_candidate_tracker_face;
    cand->is_default = TRUE;
    cand->full_name = full ? lstrdupW( full ) : NULL;
    cand->value = value;
    if (quals && qcount)
    {
        cand->qpairs = HeapAlloc( GetProcessHeap(), 0, qcount * sizeof(*cand->qpairs) );
        if (cand->qpairs)
        {
            memcpy( cand->qpairs, quals, qcount * sizeof(*cand->qpairs) );
            cand->qcount = qcount;
        }
    }
    if (!cand->qpairs)
    {
        cand->qpairs = default_qualifiers;
        cand->qcount = ARRAYSIZE( default_qualifiers );
    }
    *out = cand;
    return S_OK;
}

static HRESULT create_builtin_candidate( const WCHAR *full, const struct builtin_entry *entry,
                                         const WCHAR *lang, struct res_candidate **out )
{
    const struct builtin_value *v = builtin_pick( entry, lang );
    struct kv_pair *quals;
    HRESULT hr;

    if (!v) return E_FAIL;
    if (!(quals = HeapAlloc( GetProcessHeap(), 0, ARRAYSIZE( default_qualifiers ) * sizeof(*quals) )))
        return E_OUTOFMEMORY;
    memcpy( quals, default_qualifiers, ARRAYSIZE( default_qualifiers ) * sizeof(*quals) );
    quals[0].value = v->lang;
    hr = create_candidate( full, lstrdupW( v->value ), (const pri_qual *)quals,
                           ARRAYSIZE( default_qualifiers ), out );
    HeapFree( GetProcessHeap(), 0, quals );
    if (SUCCEEDED( hr ) && *out) (*out)->is_default = v->is_default;
    return hr;
}

HRESULT map_lookup_ctx( struct res_map *map, const WCHAR *key, const pri_qual *ctx, UINT32 ctxcount,
                        struct res_candidate **out )
{
    WCHAR full[2048], namebuf[2048], stripped[2048];
    WCHAR *value = NULL;
    pri_qual *quals = NULL;
    UINT32 qcount = 0;
    pri_index *idx = map_pri( map );

    if (!wcsnicmp( key, L"ms-resource:", 12 ))
    {
        const WCHAR *p = key + 12;
        if (p[0] == L'/' && p[1] == L'/' && p[2] == L'/')
            p += 3;
        else if (p[0] == L'/' && p[1] == L'/')
        {
            p += 2;
            while (*p && *p != L'/') p++;
            if (*p == L'/') p++;
        }
        while (*p == L'/' || *p == L'\\') p++;
        key = p;
    }
    lstrcpynW( stripped, key, ARRAYSIZE( stripped ) );
    {
        WCHAR *q;
        for (q = stripped; *q; q++) if (*q == L'/') *q = L'\\';
    }
    key = stripped;

    full[0] = 0;
    if (map->prefix)
        swprintf( full, ARRAY_SIZE( full ), L"%ls%ls", map->prefix, key );
    else
        lstrcpynW( full, key, ARRAY_SIZE( full ) );

    if (idx && pri_lookup( idx, full, ctx, ctxcount, namebuf, ARRAYSIZE( namebuf ),
                           &value, &quals, &qcount ))
    {
        HRESULT hr = create_candidate( full, value, quals, qcount, out );
        pri_free_result( NULL, quals );
        return hr;
    }
    if (idx && map->prefix && map->prefix[0])
    {
        size_t plen = wcslen( map->prefix );
        if ((plen < 10 || wcsicmp( map->prefix + plen - 10, L"Resources\\" )) && wcsnicmp( key, L"Resources\\", 10 ))
        {
            swprintf( full, ARRAY_SIZE( full ), L"%lsResources\\%ls", map->prefix, key );
            if (pri_lookup( idx, full, ctx, ctxcount, namebuf, ARRAYSIZE( namebuf ),
                            &value, &quals, &qcount ))
            {
                HRESULT hr = create_candidate( full, value, quals, qcount, out );
                pri_free_result( NULL, quals );
                return hr;
            }
        }
        if (pri_lookup( idx, key, ctx, ctxcount, namebuf, ARRAYSIZE( namebuf ),
                        &value, &quals, &qcount ))
        {
            HRESULT hr = create_candidate( key, value, quals, qcount, out );
            pri_free_result( NULL, quals );
            return hr;
        }
    }
    if (idx && wcsnicmp( key, L"Resources\\", 10 ))
    {
        swprintf( full, ARRAY_SIZE( full ), L"Resources\\%ls", key );
        if (pri_lookup( idx, full, ctx, ctxcount, namebuf, ARRAYSIZE( namebuf ),
                        &value, &quals, &qcount ))
        {
            HRESULT hr = create_candidate( full, value, quals, qcount, out );
            pri_free_result( NULL, quals );
            return hr;
        }
        lstrcpynW( full, key, ARRAYSIZE( full ) );
    }
    {
        const struct builtin_entry *e = builtin_find( full[0] ? full : key );
        if (e)
            return create_builtin_candidate( full, e, builtin_ctx_lang( ctx, ctxcount ), out );
    }
    WARN( "resources.pri lookup failed for %s, using key as value\n", debugstr_w( full ) );
    {
        WCHAR *v = HeapAlloc( GetProcessHeap(), 0, (wcslen( key ) + 1) * sizeof(WCHAR) );
        HRESULT hr;
        if (!v) return E_OUTOFMEMORY;
        wcscpy( v, key );
        hr = create_candidate( full, v, NULL, 0, out );
        if (SUCCEEDED( hr ) && *out) (*out)->not_found = TRUE;
        return hr;
    }
}

HRESULT map_lookup( struct res_map *map, const WCHAR *key, struct res_candidate **out )
{
    UINT32 ctxcount;
    const pri_qual *ctx = default_pri_ctx( &ctxcount );
    return map_lookup_ctx( map, key, ctx, ctxcount, out );
}

static const void *named_resource_vtbl[];

static HRESULT WINAPI map_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct res_map *impl = map_from( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI map_AddRef( void *iface ) { return winrt_obj_addref( &map_from( iface )->core ); }
static ULONG WINAPI map_Release( void *iface ) { return winrt_obj_release( &map_from( iface )->core ); }
static HRESULT WINAPI map_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &res_map_type, c, i ); }
static HRESULT WINAPI map_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCEMAP, n ); }
static HRESULT WINAPI map_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI map_Uri( void *iface, HSTRING *uri )
{
    WCHAR buf[2200];

    if (!uri) return E_POINTER;
    TRACE( "map get_TopLevelResourceKey\n" );
    lstrcpyW( buf, L"Resources" );
    if (map_from( iface )->prefix) lstrcatW( buf, map_from( iface )->prefix );
    return WindowsCreateString( buf, (UINT32)lstrlenW( buf ), uri );
}

HRESULT WINAPI map_QualifierValues( void *iface, void **out )
{
    struct res_context *ctx;
    HRESULT hr;

    TRACE( "map get_QualifierValues\n" );
    if ((hr = get_current_context( (void **)&ctx ))) return hr;
    *out = &ctx->qualifiers.vt_mv;
    winrt_obj_addref( &ctx->qualifiers.core );
    winrt_obj_release( &ctx->core );
    return S_OK;
}

static HRESULT WINAPI map_ResourceCount( void *iface, UINT32 *count )
{
    struct res_map *impl = map_from( iface );
    pri_index *idx = map_pri( impl );

    TRACE( "map get_ResourceCount\n" );
    if (!count) return E_POINTER;
    *count = idx ? pri_map_count( idx, impl->prefix ) : 0;
    if (!*count) *count = builtin_map_count( impl->prefix );
    if (!*count) *count = 1;
    TRACE( "map get_ResourceCount -> %u\n", *count );
    return S_OK;
}
static HRESULT WINAPI map_GetValue( void *iface, HSTRING key, void **out )
{
    struct res_map *impl = map_from( iface );
    struct res_candidate *cand;
    const WCHAR *raw;
    HSTRING tmp;
    BOOL owned;
    HRESULT hr;

    if (!out) return E_POINTER;
    if (!key_decode( key, &raw, &tmp, &owned ))
    {
        TRACE( "key (undecodable hstring %p) -> ELEMENT_NOT_FOUND\n", key );
        *out = NULL;
        return ELEMENT_NOT_FOUND_E;
    }
    hr = map_lookup( impl, raw, &cand );
    TRACE( "key %s hr=%08lx\n", debugstr_w( raw ), hr );
    if (SUCCEEDED( hr )) *out = &cand->vt_cand;
    else *out = NULL;
    key_release( tmp, owned );
    return hr;
}
HRESULT WINAPI map_GetValueForContext( void *iface, HSTRING key, void *context, void **out )
{
    struct res_map *impl = map_from( iface );
    struct res_candidate *cand = NULL;
    struct res_context *ctx = context ? (struct res_context *)context : NULL;
    HRESULT hr;

    {
        const WCHAR *raw;
        HSTRING tmp;
        BOOL owned;
        if (!key_decode( key, &raw, &tmp, &owned ))
        {
            TRACE( "key (undecodable hstring %p) ctx %p -> ELEMENT_NOT_FOUND\n", key, context );
            *out = NULL;
            return ELEMENT_NOT_FOUND_E;
        }
        if (ctx && ctx->qcount)
            hr = map_lookup_ctx( impl, raw, (const pri_qual *)ctx->qpairs, ctx->qcount, &cand );
        else hr = map_lookup( impl, raw, &cand );
        TRACE( "key %s ctx %p hr=%08lx\n", debugstr_w( raw ), context, hr );
        key_release( tmp, owned );
    }
    if (SUCCEEDED( hr )) *out = &cand->vt_cand;
    else *out = NULL;
    return hr;
}
static HRESULT WINAPI map_GetSubtree( void *iface, HSTRING name, void **out )
{
    struct res_map *impl = map_from( iface );
    const WCHAR *raw;
    WCHAR prefix[1024];
    UINT32 i;

    if (!out) return E_POINTER;
    if (!hstring_decode( name, &raw, NULL )) return E_INVALIDARG;
    TRACE( "name %s\n", debugstr_w( raw ) );
    lstrcpyW( prefix, raw );
    if (prefix[lstrlenW( prefix ) - 1] != L'\\') lstrcatW( prefix, L"\\" );
    if (impl->prefix) lstrcatW( prefix, impl->prefix );
    {
        WCHAR tmp[1024];
        lstrcpyW( tmp, impl->prefix ? impl->prefix : L"" );
        lstrcatW( tmp, raw );
        if (tmp[lstrlenW( tmp ) - 1] != L'\\') lstrcatW( tmp, L"\\" );
        lstrcpyW( prefix, tmp );
    }

    ensure_cs();
    EnterCriticalSection( &subtree_cs );
    for (i = 0; i < subtree_count; i++)
    {
        if (subtree_maps[i]->pri == impl->pri && !lstrcmpiW( subtree_maps[i]->prefix, prefix ))
        {
            *out = &subtree_maps[i]->vt_map;
            winrt_obj_addref( &subtree_maps[i]->core );
            LeaveCriticalSection( &subtree_cs );
            return S_OK;
        }
    }
    if (subtree_count < MAX_SUBTREES)
    {
        struct res_map *sub = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*sub) );
        if (sub)
        {
            res_map_flat_init( sub, 2 );
            sub->prefix = lstrdupW( prefix );
            sub->pri = impl->pri;
            subtree_maps[subtree_count++] = sub;
            *out = &sub->vt_map;
            LeaveCriticalSection( &subtree_cs );
            return S_OK;
        }
    }
    LeaveCriticalSection( &subtree_cs );
    *out = NULL;
    return E_FAIL;
}
const void *res_map_vtbl[] =
{
    map_QueryInterface, map_AddRef, map_Release, map_GetIids, map_GetRuntimeClassName, map_GetTrustLevel,
    map_Uri, map_GetValue, map_GetValueForContext, map_GetSubtree,
};

static const struct winrt_flat_face_entry res_map_faces[] =
{
    { &IID_IResourceMap_g, offsetof( struct res_map, vt_map ) },
    { &IID_IResourceMap2_g, offsetof( struct res_map, vt_map2 ) },
    { &IID_IMapView_String_NamedRes_g, offsetof( struct res_map, vt_mapview ) },
    { &IID_IIterable_KVP_String_NR_g, offsetof( struct res_map, vt_mapiter ) },
};
static const struct winrt_type res_map_type =
{
    "Windows.ApplicationModel.Resources.Core.ResourceMap",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    res_map_faces, ARRAY_SIZE( res_map_faces ),
};

void res_map_flat_init( struct res_map *map, LONG refs )
{
    map->vt_map = res_map_vtbl;
    map->vt_map2 = res_map2_vtbl;
    map->vt_mapview = res_mapview_vtbl;
    map->vt_mapiter = res_mapiter_vtbl;
    winrt_obj_init_flat_refs( &map->core, &res_map_type, &map->vt_map, refs );
}

void resource_map_main_init( void )
{
    res_map_flat_init( &main_map, 1 );
}

/* IResourceMap2: [II 5][GetByIndex 6][GetCount 7][GetFullCount 8][FullGetByIndex 9] */
static HRESULT WINAPI map2_QueryInterface( void *iface, REFIID iid, void **out )
{
    TRACE( "map2_QueryInterface enter\n" );
    return map_QueryInterface( map2_from( iface ), iid, out );
}
static ULONG WINAPI map2_AddRef( void *iface ) { return winrt_obj_addref( &map2_from( iface )->core ); }
static ULONG WINAPI map2_Release( void *iface ) { return winrt_obj_release( &map2_from( iface )->core ); }
static HRESULT WINAPI map2_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &res_map_type, c, i ); }
static HRESULT WINAPI map2_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCEMAP, n ); }
static HRESULT WINAPI map2_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI map2_GetByIndex( void *iface, UINT32 index, void **out )
{
    struct res_map *impl = map2_from( iface );
    WCHAR namebuf[2048];
    WCHAR *value = NULL;
    pri_qual *quals = NULL;
    UINT32 qcount = 0;
    struct res_candidate *cand;
    UINT32 ctxcount;
    pri_index *idx;

    TRACE( "map2 GetByIndex %u\n", index );
    if (!out) return E_POINTER;
    *out = NULL;
    idx = map_pri( impl );
    if (idx && pri_map_get( idx, impl->prefix, index, default_pri_ctx( &ctxcount ), ctxcount,
                            namebuf, ARRAYSIZE( namebuf ), &value, &quals, &qcount ))
    {
        HRESULT hr = create_candidate( namebuf, value, quals, qcount, &cand );
        pri_free_result( NULL, quals );
        if (SUCCEEDED( hr )) *out = &cand->vt_cand;
        return hr;
    }
    if (idx && index < pri_map_count( idx, impl->prefix )) return E_FAIL;
    {
        const struct builtin_entry *e = builtin_at( impl->prefix, index, namebuf, ARRAYSIZE( namebuf ));
        if (e)
        {
            UINT32 n;
            HRESULT hr = create_builtin_candidate( e->key, e, builtin_ctx_lang( default_pri_ctx( &n ), n ), &cand );
            if (SUCCEEDED( hr )) *out = &cand->vt_cand;
            return hr;
        }
    }
    return E_BOUNDS;
}
static HRESULT WINAPI map2_GetCount( void *iface, UINT32 *count )
{
    struct res_map *impl = map2_from( iface );
    pri_index *idx = map_pri( impl );
    TRACE( "map2 GetCount\n" );
    if (!count) return E_POINTER;
    *count = idx ? pri_map_count( idx, impl->prefix ) : 0;
    if (!*count) *count = builtin_map_count( impl->prefix );
    TRACE( "map2 GetCount -> %u\n", *count );
    return S_OK;
}
static HRESULT WINAPI map2_GetFullCount( void *iface, UINT32 *count )
{
    FIXME( "GetFullCount reported as GetCount\n" );
    return map2_GetCount( iface, count );
}
static HRESULT WINAPI map2_FullGetByIndex( void *iface, UINT32 index, void **out )
{
    FIXME( "FullGetByIndex handled as GetByIndex\n" );
    return map2_GetByIndex( iface, index, out );
}
const void *res_map2_vtbl[] =
{
    map2_QueryInterface, map2_AddRef, map2_Release, map2_GetIids, map2_GetRuntimeClassName, map2_GetTrustLevel,
    map2_GetByIndex, map2_GetCount, map2_GetFullCount, map2_FullGetByIndex,
};

struct named_resource
{
    const void *vt_named;
    struct winrt_obj core;
    struct res_candidate *cand;
};

static HRESULT WINAPI mapview_QueryInterface( void *iface, REFIID iid, void **out ) { return map_QueryInterface( mapview_from( iface ), iid, out ); }
static ULONG WINAPI mapview_AddRef( void *iface ) { return winrt_obj_addref( &mapview_from( iface )->core ); }
static ULONG WINAPI mapview_Release( void *iface ) { return winrt_obj_release( &mapview_from( iface )->core ); }
static HRESULT WINAPI mapview_Lookup( void *iface, HSTRING key, void **out )
{
    struct res_map *impl = mapview_from( iface );
    struct res_candidate *cand = NULL;
    struct named_resource *nr;
    const WCHAR *raw;
    HSTRING tmp;
    BOOL owned;
    HRESULT hr;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!key_decode( key, &raw, &tmp, &owned )) return E_BOUNDS;
    hr = map_lookup( impl, raw, &cand );
    key_release( tmp, owned );
    if (FAILED( hr ) || !cand) return E_BOUNDS;
    nr = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*nr) );
    if (!nr) { winrt_obj_release( &cand->core ); return E_OUTOFMEMORY; }
    nr->vt_named = named_resource_vtbl;
    winrt_obj_init_flat( &nr->core, &named_resource_type, &nr->vt_named );
    nr->core.tracker_face = named_resource_tracker_face;
    nr->cand = cand;
    *out = &nr->vt_named;
    return S_OK;
}
static HRESULT WINAPI mapview_get_Size( void *iface, UINT32 *size ) { return map_ResourceCount( mapview_from( iface ), size ); }
static HRESULT WINAPI mapview_HasKey( void *iface, HSTRING key, boolean *found )
{
    struct res_map *impl = mapview_from( iface );
    const WCHAR *raw;
    HSTRING tmp;
    BOOL owned;
    WCHAR full[2048], namebuf[2048];
    WCHAR *value = NULL;
    pri_qual *quals = NULL;
    UINT32 qcount = 0, ctxcount;
    pri_index *idx;
    if (!found) return E_POINTER;
    *found = FALSE;
    if (!key_decode( key, &raw, &tmp, &owned )) return S_OK;
    idx = map_pri( impl );
    full[0] = 0;
    if (impl->prefix) lstrcpynW( full, impl->prefix, ARRAYSIZE( full ) );
    lstrcatW( full, raw );
    if (idx && pri_lookup( idx, full, default_pri_ctx( &ctxcount ), ctxcount,
                           namebuf, ARRAYSIZE( namebuf ), &value, &quals, &qcount ))
    {
        *found = TRUE;
        pri_free_result( value, quals );
    }
    else if (builtin_find( full[0] ? full : raw ))
        *found = TRUE;
    TRACE( "mapview_HasKey: full=%s found=%d (idx=%p)\n", debugstr_w(full), *found, idx );
    key_release( tmp, owned );
    return S_OK;
}
static HRESULT WINAPI mapview_Split( void *iface, void **first, void **second )
{
    if (first) *first = NULL;
    if (second) *second = NULL;
    return S_OK;
}
const void *res_mapview_vtbl[] =
{
    mapview_QueryInterface, mapview_AddRef, mapview_Release, map2_GetIids, map2_GetRuntimeClassName, map2_GetTrustLevel,
    mapview_Lookup, mapview_get_Size, mapview_HasKey, mapview_Split,
};

struct map_nr_iter
{
    const void *vt;
    struct winrt_obj core;
    struct res_map *map;
    UINT32 idx;
    UINT32 count;
};
static void WINAPI map_nr_iter_destroy( struct winrt_obj *obj )
{
    struct map_nr_iter *it = CONTAINING_RECORD( obj, struct map_nr_iter, core );

    if (it->map) winrt_obj_release( &it->map->core );
    HeapFree( GetProcessHeap(), 0, it );
}
static HRESULT WINAPI mapnriter_QI( void *iface, REFIID iid, void **out )
{
    struct map_nr_iter *it = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &it->core, iface, iid, out );
}
static ULONG WINAPI mapnriter_AddRef( void *iface ) { return winrt_obj_addref( &((struct map_nr_iter *)iface)->core ); }
static ULONG WINAPI mapnriter_Release( void *iface ) { return winrt_obj_release( &((struct map_nr_iter *)iface)->core ); }
static HRESULT WINAPI mapnriter_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &map_nr_iter_type, c, i ); }
static HRESULT WINAPI mapnriter_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Foundation.Collections.IIterator`1<Windows.Foundation.Collections.IKeyValuePair`2<String, Windows.ApplicationModel.Resources.Core.NamedResource>>", 149, n ); }
static HRESULT WINAPI mapnriter_GetTL( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI mapnriter_get_HasCurrent( void *iface, boolean *has )
{
    struct map_nr_iter *it = iface;
    if (has) *has = (it->idx < it->count) ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI mapnriter_MoveNext( void *iface, boolean *has )
{
    struct map_nr_iter *it = iface;
    if (it->idx < it->count) it->idx++;
    if (has) *has = (it->idx < it->count) ? TRUE : FALSE;
    return S_OK;
}
struct map_nr_kvp { const void *vt; struct winrt_obj core; HSTRING k; void *v; };
static void WINAPI map_nr_kvp_destroy( struct winrt_obj *obj )
{
    struct map_nr_kvp *p = CONTAINING_RECORD( obj, struct map_nr_kvp, core );

    WindowsDeleteString( p->k );
    if (p->v) IUnknown_Release( (IUnknown *)p->v );
    HeapFree( GetProcessHeap(), 0, p );
}
static HRESULT WINAPI mapnrkvp_QI( void *iface, REFIID iid, void **out )
{
    struct map_nr_kvp *p = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &p->core, iface, iid, out );
}
static ULONG WINAPI mapnrkvp_AddRef( void *iface ) { return winrt_obj_addref( &((struct map_nr_kvp *)iface)->core ); }
static ULONG WINAPI mapnrkvp_Release( void *iface ) { return winrt_obj_release( &((struct map_nr_kvp *)iface)->core ); }
static HRESULT WINAPI mapnrkvp_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &map_nr_kvp_type, c, i ); }
static HRESULT WINAPI mapnrkvp_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Foundation.Collections.IKeyValuePair`2<String, Windows.ApplicationModel.Resources.Core.NamedResource>", 109, n ); }
static HRESULT WINAPI mapnrkvp_get_Key( void *iface, HSTRING *k ) { return WindowsDuplicateString( ((struct map_nr_kvp *)iface)->k, k ); }
static HRESULT WINAPI mapnrkvp_get_Value( void *iface, void **v ) { struct map_nr_kvp *p = iface; *v = p->v; if (p->v) IUnknown_AddRef( (IUnknown *)p->v ); return S_OK; }
static const void *mapnrkvp_vtbl[] = { mapnrkvp_QI, mapnrkvp_AddRef, mapnrkvp_Release, mapnrkvp_GetIids, mapnrkvp_GetRCN, mapnriter_GetTL, mapnrkvp_get_Key, mapnrkvp_get_Value };

static const struct winrt_flat_face_entry map_nr_kvp_faces[] =
{
    { &IID_IKVP_String_NamedRes_g, offsetof( struct map_nr_kvp, vt ) },
};
static const struct winrt_type map_nr_kvp_type =
{
    "Windows.Foundation.Collections.IKeyValuePair`2<System.String,Windows.ApplicationModel.Resources.Core.NamedResource>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, map_nr_kvp_destroy, NULL, 0,
    map_nr_kvp_faces, ARRAY_SIZE( map_nr_kvp_faces ),
};
static HRESULT WINAPI mapnriter_get_Current( void *iface, void **out )
{
    struct map_nr_iter *it = iface;
    WCHAR namebuf[2048];
    WCHAR *value = NULL;
    pri_qual *quals = NULL;
    UINT32 qcount = 0, ctxcount;
    struct res_candidate *cand = NULL;
    struct named_resource *nr;
    struct map_nr_kvp *kv;
    const pri_qual *ctx;
    if (!out) return E_POINTER;
    *out = NULL;
    if (it->idx >= it->count) return E_BOUNDS;
    ctx = default_pri_ctx( &ctxcount );
    {
        pri_index *idx = map_pri( it->map );
        if (!idx || !pri_map_get( idx, it->map->prefix, it->idx, ctx, ctxcount,
                                  namebuf, ARRAYSIZE( namebuf ), &value, &quals, &qcount ))
            return E_BOUNDS;
    }
    if (FAILED( create_candidate( namebuf, value, quals, qcount, &cand ) )) { pri_free_result( value, quals ); return E_OUTOFMEMORY; }
    pri_free_result( NULL, quals );
    nr = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*nr) );
    kv = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*kv) );
    if (!nr || !kv) { if (nr) HeapFree( GetProcessHeap(), 0, nr ); if (kv) HeapFree( GetProcessHeap(), 0, kv ); winrt_obj_release( &cand->core ); return E_OUTOFMEMORY; }
    nr->vt_named = named_resource_vtbl;
    winrt_obj_init_flat( &nr->core, &named_resource_type, &nr->vt_named );
    nr->core.tracker_face = named_resource_tracker_face;
    nr->cand = cand;
    kv->vt = mapnrkvp_vtbl;
    winrt_obj_init_flat( &kv->core, &map_nr_kvp_type, &kv->vt );
    WindowsCreateString( namebuf, (UINT32)lstrlenW( namebuf ), &kv->k );
    kv->v = &nr->vt_named;
    *out = kv;
    return S_OK;
}
static HRESULT WINAPI mapnriter_GetMany( void *iface, UINT32 cap, void **items, UINT32 *actual )
{
    struct map_nr_iter *it = iface;
    UINT32 i = 0;
    while (i < cap && it->idx < it->count)
    {
        if (FAILED( mapnriter_get_Current( iface, &items[i] ) )) break;
        it->idx++; i++;
    }
    if (actual) *actual = i;
    return S_OK;
}
static const void *mapnriter_vtbl[] = { mapnriter_QI, mapnriter_AddRef, mapnriter_Release, mapnriter_GetIids, mapnriter_GetRCN, mapnriter_GetTL, mapnriter_get_Current, mapnriter_get_HasCurrent, mapnriter_MoveNext, mapnriter_GetMany };

static const struct winrt_flat_face_entry map_nr_iter_faces[] =
{
    { &IID_IIterator_KVP_String_NR_g, offsetof( struct map_nr_iter, vt ) },
};
static const struct winrt_type map_nr_iter_type =
{
    "Windows.Foundation.Collections.IIterator`1<Windows.Foundation.Collections.IKeyValuePair`2<System.String,Windows.ApplicationModel.Resources.Core.NamedResource>>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, map_nr_iter_destroy, NULL, 0,
    map_nr_iter_faces, ARRAY_SIZE( map_nr_iter_faces ),
};

static HRESULT WINAPI mapiter_QueryInterface( void *iface, REFIID iid, void **out ) { return map_QueryInterface( mapiter_from( iface ), iid, out ); }
static ULONG WINAPI mapiter_AddRef( void *iface ) { return winrt_obj_addref( &mapiter_from( iface )->core ); }
static ULONG WINAPI mapiter_Release( void *iface ) { return winrt_obj_release( &mapiter_from( iface )->core ); }
static HRESULT WINAPI mapiter_First( void *iface, void **out )
{
    struct res_map *m = mapiter_from( iface );
    struct map_nr_iter *it;
    UINT32 cnt = 0;
    pri_index *idx;
    if (!out) return E_POINTER;
    idx = map_pri( m );
    cnt = idx ? pri_map_count( idx, m->prefix ) : 0;
    it = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*it) );
    if (!it) return E_OUTOFMEMORY;
    it->vt = mapnriter_vtbl;
    winrt_obj_init_flat( &it->core, &map_nr_iter_type, &it->vt );
    it->map = m; it->idx = 0; it->count = cnt;
    winrt_obj_addref( &m->core );
    *out = it;
    return S_OK;
}
const void *res_mapiter_vtbl[] =
{
    mapiter_QueryInterface, mapiter_AddRef, mapiter_Release, map2_GetIids, map2_GetRuntimeClassName, map2_GetTrustLevel,
    mapiter_First,
};
static inline struct named_resource *named_from( void *iface ) { return (struct named_resource *)iface; }
static void WINAPI named_resource_destroy( struct winrt_obj *obj )
{
    struct named_resource *impl = CONTAINING_RECORD( obj, struct named_resource, core );

    if (impl->cand) winrt_obj_release( &impl->cand->core );
    HeapFree( GetProcessHeap(), 0, impl );
}

static HRESULT WINAPI named_resource_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct named_resource *impl = CONTAINING_RECORD( obj, struct named_resource, core );

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
        return winrt_tracker_face_qi( impl, iid, out );
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI named_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct named_resource *impl = named_from( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI named_AddRef( void *iface ) { return winrt_obj_addref( &named_from( iface )->core ); }
static ULONG WINAPI named_Release( void *iface ) { return winrt_obj_release( &named_from( iface )->core ); }
static HRESULT WINAPI named_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &named_resource_type, c, i ); }
static HRESULT WINAPI named_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_NAMEDRESOURCE, n ); }
static HRESULT WINAPI named_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI named_Uri( void *iface, HSTRING *uri )
{
    WCHAR buf[2200];

    TRACE( "named_Uri enter\n" );
    lstrcpyW( buf, L"ms-appx:///" );
    if (named_from( iface )->cand && named_from( iface )->cand->full_name) lstrcatW( buf, named_from( iface )->cand->full_name );
    return WindowsCreateString( buf, (UINT32)lstrlenW( buf ), uri );
}
static HRESULT WINAPI named_Candidates( void *iface, void **out )
{
    struct named_resource *impl = named_from( iface );
    struct iface_vector *vec;
    void **items;

    TRACE( "named_Candidates enter\n" );

    *out = NULL;
    items = HeapAlloc( GetProcessHeap(), 0, sizeof(*items) );
    vec = HeapAlloc( GetProcessHeap(), 0, sizeof(*vec) );
    if (!items || !vec) { HeapFree( GetProcessHeap(), 0, items ); HeapFree( GetProcessHeap(), 0, vec ); return E_OUTOFMEMORY; }
    winrt_obj_addref( &impl->cand->core );
    items[0] = &impl->cand->vt_cand;
    iface_vector_init( vec );
    vec->items = items;
    vec->count = 1;
    vec->elem = ELEM_RESCANDIDATE;
    *out = &vec->vt_vv;
    return S_OK;
}
static HRESULT WINAPI named_Resolve( void *iface, void **out )
{
    struct named_resource *impl = named_from( iface );

    TRACE( "named_Resolve enter\n" );
    *out = &impl->cand->vt_cand;
    winrt_obj_addref( &impl->cand->core );
    return S_OK;
}
static HRESULT WINAPI named_ResolveForContext( void *iface, void *context, void **out )
{
    TRACE( "named_ResolveForContext enter\n" );
    return named_Resolve( iface, out );
}
static HRESULT WINAPI named_ResolveAll( void *iface, void **out )
{
    TRACE( "named_ResolveAll enter\n" );
    return named_Candidates( iface, out );
}
static HRESULT WINAPI named_ResolveAllForContext( void *iface, void *context, void **out )
{
    TRACE( "named_ResolveAllForContext enter\n" );
    return named_Candidates( iface, out );
}
static const void *named_resource_vtbl[] =
{
    named_QueryInterface, named_AddRef, named_Release, named_GetIids, named_GetRuntimeClassName, named_GetTrustLevel,
    named_Uri, named_Candidates, named_Resolve, named_ResolveForContext, named_ResolveAll, named_ResolveAllForContext,
};

static const struct winrt_flat_face_entry named_resource_faces[] =
{
    { &IID_INamedResource_g, offsetof( struct named_resource, vt_named ) },
};
static const struct winrt_type named_resource_type =
{
    "Windows.ApplicationModel.Resources.Core.NamedResource",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, named_resource_destroy, NULL, 0,
    named_resource_faces, ARRAY_SIZE( named_resource_faces ),
};
