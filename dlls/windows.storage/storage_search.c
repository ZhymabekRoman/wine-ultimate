/* WinRT Windows.Storage Implementation
 *
 * Copyright (C) 2026 Wine Ultimate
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
#include <wchar.h>

#include "private.h"
#include "objbase.h"

/* StorageFileQueryResult & IStorageFolderQueryOperations */
static const GUID IID_IStorageFileQueryResult_local =
    { 0x52fda447, 0x2baa, 0x412c, { 0xb2, 0x9f, 0xd4, 0xb1, 0x77, 0x8e, 0xfa, 0x1e } };
static const GUID IID_IStorageQueryResultBase_local =
    { 0xc297d70d, 0x7353, 0x47ab, { 0xba, 0x58, 0x8c, 0x61, 0x42, 0x5d, 0xc5, 0x4b } };

struct storage_file_query_result
{
    const void * const *vtbl_res;
    const void * const *vtbl_base;
    struct winrt_obj core;
    IStorageFolder *folder;
};

static const void * const sfqr_res_vtbl[];
static const void * const sfqr_base_vtbl[];

static void WINAPI sfqr_destroy( struct winrt_obj *obj )
{
    struct storage_file_query_result *impl = CONTAINING_RECORD( obj, struct storage_file_query_result, core );
    IStorageFolder_Release( impl->folder );
    free( impl );
}

static const struct winrt_flat_face_entry sfqr_faces[] =
{
    { &IID_IStorageFileQueryResult_local, offsetof( struct storage_file_query_result, vtbl_res ) },
    { &IID_IStorageQueryResultBase_local, offsetof( struct storage_file_query_result, vtbl_base ) },
};
static const GUID *const sfqr_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type sfqr_type =
{
    "Windows.Storage.Search.StorageFileQueryResult",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, sfqr_destroy, sfqr_reject_iids, ARRAY_SIZE( sfqr_reject_iids ),
    sfqr_faces, ARRAY_SIZE( sfqr_faces ),
};

static struct storage_file_query_result *sfqr_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == sfqr_res_vtbl) return CONTAINING_RECORD( iface, struct storage_file_query_result, vtbl_res );
    return CONTAINING_RECORD( iface, struct storage_file_query_result, vtbl_base );
}

static HRESULT WINAPI sfqr_QI( void *iface, REFIID iid, void **out )
{
    struct storage_file_query_result *impl = sfqr_from_iface( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI sfqr_AddRef( void *iface ) { return winrt_obj_addref( &sfqr_from_iface( iface )->core ); }
static ULONG WINAPI sfqr_Release( void *iface ) { return winrt_obj_release( &sfqr_from_iface( iface )->core ); }
static HRESULT WINAPI sfqr_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &sfqr_type, c, i ); }
static HRESULT WINAPI sfqr_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Storage.Search.StorageFileQueryResult", 45, n ); }
static HRESULT WINAPI sfqr_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI sfqr_GetFilesAsync( void *iface, UINT32 start, UINT32 max_items, IAsyncOperation_IVectorView_StorageFile **op )
{
    struct storage_file_query_result *impl = sfqr_from_iface( iface );
    return IStorageFolder_GetFilesAsyncOverloadDefaultOptionsStartAndCount( impl->folder, op );
}
static HRESULT WINAPI sfqr_GetFilesAsyncDefault( void *iface, IAsyncOperation_IVectorView_StorageFile **op )
{
    struct storage_file_query_result *impl = sfqr_from_iface( iface );
    return IStorageFolder_GetFilesAsyncOverloadDefaultOptionsStartAndCount( impl->folder, op );
}
static HRESULT WINAPI sfqr_GetMatchingPropertiesWithRanges( void *iface, void *file, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI sfqr_GetItemCountAsync( void *iface, IAsyncOperation_UINT32 **op )
{
    return async_operation_uint32_create( L"Windows.Foundation.IAsyncOperation`1<UInt32>", 0, op );
}
static HRESULT WINAPI sfqr_get_Folder( void *iface, IStorageFolder **out )
{
    struct storage_file_query_result *impl = sfqr_from_iface( iface );
    if (!out) return E_POINTER;
    *out = impl->folder;
    IStorageFolder_AddRef( *out );
    return S_OK;
}
static HRESULT WINAPI sfqr_add_ev( void *iface, void *h, EventRegistrationToken *t ) { if (t) t->value = 1; return S_OK; }
static HRESULT WINAPI sfqr_rem_ev( void *iface, EventRegistrationToken t ) { return S_OK; }
static HRESULT WINAPI sfqr_FindStartIndexAsync( void *iface, IInspectable *v, IAsyncOperation_UINT32 **op )
{
    return async_operation_uint32_create( L"Windows.Foundation.IAsyncOperation`1<UInt32>", 0, op );
}
static HRESULT WINAPI sfqr_GetCurrentQueryOptions( void *iface, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI sfqr_ApplyNewQueryOptions( void *iface, void *opts ) { return S_OK; }

static const void * const sfqr_res_vtbl[] =
{
    sfqr_QI, sfqr_AddRef, sfqr_Release, sfqr_GetIids, sfqr_GetRCN, sfqr_GetTL,
    sfqr_GetFilesAsync, sfqr_GetFilesAsyncDefault, sfqr_GetMatchingPropertiesWithRanges,
};
static const void * const sfqr_base_vtbl[] =
{
    sfqr_QI, sfqr_AddRef, sfqr_Release, sfqr_GetIids, sfqr_GetRCN, sfqr_GetTL,
    sfqr_GetItemCountAsync, sfqr_get_Folder, sfqr_add_ev, sfqr_rem_ev, sfqr_add_ev, sfqr_rem_ev,
    sfqr_FindStartIndexAsync, sfqr_GetCurrentQueryOptions, sfqr_ApplyNewQueryOptions,
};

HRESULT storage_file_query_result_create( IStorageFolder *folder, void **out )
{
    struct storage_file_query_result *res;
    if (!out) return E_POINTER;
    if (!(res = calloc( 1, sizeof(*res) ))) return E_OUTOFMEMORY;
    res->vtbl_res = sfqr_res_vtbl;
    res->vtbl_base = sfqr_base_vtbl;
    winrt_obj_init_flat( &res->core, &sfqr_type, &res->vtbl_res );
    res->folder = folder;
    IStorageFolder_AddRef( folder );
    *out = &res->vtbl_res;
    return S_OK;
}

/* -------------------------------------------------------------------------- */
/* Windows.Storage.Search.QueryOptions                                        */
/* -------------------------------------------------------------------------- */

static const GUID IID_IQueryOptions =
    { 0x1e5e46ee, 0x0f45, 0x4838, { 0xa8, 0xe9, 0xd0, 0x47, 0x9d, 0x44, 0x6c, 0x30 } };
static const GUID IID_IQueryOptionsFactory =
    { 0x032e1f8c, 0xa9c1, 0x4e71, { 0x80, 0x11, 0x0d, 0xee, 0x9d, 0x48, 0x11, 0xa3 } };
static const GUID IID_IQueryOptionsWithProviderFilter =
    { 0x5b9d1026, 0x15c4, 0x44dd, { 0xb8, 0x9a, 0x47, 0xa5, 0x9b, 0x7d, 0x7c, 0x4f } };
static const GUID IID_IVector_HSTRING_local =
    { 0x98b9acc1, 0x4b56, 0x532e, { 0xac, 0x73, 0x03, 0xd5, 0x29, 0x1c, 0xa9, 0x07 } };
static const GUID IID_IIterable_HSTRING_local =
    { 0xe2fcc7c1, 0x3bfc, 0x5a0b, { 0xb2, 0xb0, 0x72, 0xe7, 0x69, 0xd1, 0xcb, 0x7e } };

struct hstring_vec
{
    const void * const *vtbl_v;
    const void * const *vtbl_it;
    struct winrt_obj core;
    HSTRING *items;
    UINT32 count;
    UINT32 cap;
};

static const void * const hvec_v_vtbl[];
static const void * const hvec_it_vtbl[];

static void WINAPI hvec_destroy( struct winrt_obj *obj )
{
    struct hstring_vec *impl = CONTAINING_RECORD( obj, struct hstring_vec, core );
    UINT32 i;
    for (i = 0; i < impl->count; i++) WindowsDeleteString( impl->items[i] );
    free( impl->items );
    free( impl );
}

static const struct winrt_flat_face_entry hvec_faces[] =
{
    { &IID_IVector_HSTRING_local, offsetof( struct hstring_vec, vtbl_v ) },
    { &IID_IIterable_HSTRING_local, offsetof( struct hstring_vec, vtbl_it ) },
};
static const GUID *const hvec_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type hvec_type =
{
    "Windows.Foundation.Collections.IVector`1<String>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, hvec_destroy, hvec_reject_iids, ARRAY_SIZE( hvec_reject_iids ),
    hvec_faces, ARRAY_SIZE( hvec_faces ),
};

static struct hstring_vec *hvec_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == hvec_v_vtbl) return CONTAINING_RECORD( iface, struct hstring_vec, vtbl_v );
    return CONTAINING_RECORD( iface, struct hstring_vec, vtbl_it );
}

static HRESULT WINAPI hvec_QI( void *iface, REFIID iid, void **out )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI hvec_AddRef( void *iface ) { return winrt_obj_addref( &hvec_from_iface( iface )->core ); }
static ULONG WINAPI hvec_Release( void *iface ) { return winrt_obj_release( &hvec_from_iface( iface )->core ); }
static HRESULT WINAPI hvec_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &hvec_type, c, i ); }
static HRESULT WINAPI hvec_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Foundation.Collections.IVector`1<String>", 48, n ); }
static HRESULT WINAPI hvec_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI hvec_GetAt( void *iface, UINT32 idx, HSTRING *out )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    if (!out) return E_POINTER;
    if (idx >= impl->count) { *out = NULL; return E_BOUNDS; }
    return WindowsDuplicateString( impl->items[idx], out );
}
static HRESULT WINAPI hvec_get_Size( void *iface, UINT32 *sz )
{
    if (!sz) return E_POINTER;
    *sz = hvec_from_iface( iface )->count;
    return S_OK;
}
static HRESULT WINAPI hvec_GetView( void *iface, void **view ) { if (view) *view = NULL; return E_NOTIMPL; }
static HRESULT WINAPI hvec_IndexOf( void *iface, HSTRING val, UINT32 *idx, boolean *found )
{
    if (idx) *idx = 0;
    if (found) *found = FALSE;
    return S_OK;
}
static HRESULT WINAPI hvec_SetAt( void *iface, UINT32 idx, HSTRING val )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    if (idx >= impl->count) return E_BOUNDS;
    WindowsDeleteString( impl->items[idx] );
    return WindowsDuplicateString( val, &impl->items[idx] );
}
static HRESULT WINAPI hvec_InsertAt( void *iface, UINT32 idx, HSTRING val ) { return S_OK; }
static HRESULT WINAPI hvec_RemoveAt( void *iface, UINT32 idx ) { return S_OK; }
static HRESULT WINAPI hvec_Append( void *iface, HSTRING val )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    if (impl->count >= impl->cap)
    {
        UINT32 ncap = impl->cap ? impl->cap * 2 : 8;
        HSTRING *p = realloc( impl->items, ncap * sizeof(*p) );
        if (!p) return E_OUTOFMEMORY;
        impl->items = p;
        impl->cap = ncap;
    }
    return WindowsDuplicateString( val, &impl->items[impl->count++] );
}
static HRESULT WINAPI hvec_RemoveAtEnd( void *iface )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    if (!impl->count) return E_BOUNDS;
    WindowsDeleteString( impl->items[--impl->count] );
    return S_OK;
}
static HRESULT WINAPI hvec_Clear( void *iface )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    UINT32 i;
    for (i = 0; i < impl->count; i++) WindowsDeleteString( impl->items[i] );
    impl->count = 0;
    return S_OK;
}
static HRESULT WINAPI hvec_GetMany( void *iface, UINT32 start, UINT32 cap, HSTRING *items, UINT32 *actual )
{
    struct hstring_vec *impl = hvec_from_iface( iface );
    UINT32 i = 0;
    if (!actual || (!items && cap)) return E_POINTER;
    while (i < cap && start + i < impl->count)
    {
        WindowsDuplicateString( impl->items[start + i], &items[i] );
        i++;
    }
    *actual = i;
    return S_OK;
}
static HRESULT WINAPI hvec_ReplaceAll( void *iface, UINT32 count, HSTRING *items )
{
    UINT32 i;
    if (!items && count) return E_POINTER;
    hvec_Clear( iface );
    for (i = 0; i < count; i++) hvec_Append( iface, items[i] );
    return S_OK;
}
static HRESULT WINAPI hvec_First( void *iface, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }

static const void * const hvec_v_vtbl[] =
{
    hvec_QI, hvec_AddRef, hvec_Release, hvec_GetIids, hvec_GetRCN, hvec_GetTL,
    hvec_GetAt, hvec_get_Size, hvec_GetView, hvec_IndexOf, hvec_SetAt, hvec_InsertAt,
    hvec_RemoveAt, hvec_Append, hvec_RemoveAtEnd, hvec_Clear, hvec_GetMany, hvec_ReplaceAll,
};
static const void * const hvec_it_vtbl[] =
{
    hvec_QI, hvec_AddRef, hvec_Release, hvec_GetIids, hvec_GetRCN, hvec_GetTL,
    hvec_First,
};

static struct hstring_vec *hvec_create( void )
{
    struct hstring_vec *v = calloc( 1, sizeof(*v) );
    if (!v) return NULL;
    v->vtbl_v = hvec_v_vtbl;
    v->vtbl_it = hvec_it_vtbl;
    winrt_obj_init_flat( &v->core, &hvec_type, &v->vtbl_v );
    return v;
}

struct query_options
{
    const void * const *vtbl_qo;
    const void * const *vtbl_pf;
    struct winrt_obj core;
    struct hstring_vec *file_types;
    struct hstring_vec *provider_ids;
    INT32 folder_depth;
    INT32 indexer_option;
    HSTRING app_filter;
    HSTRING user_filter;
    HSTRING language;
};

static const void * const qo_vtbl[];
static const void * const qo_pf_vtbl[];

static void WINAPI query_options_destroy( struct winrt_obj *obj )
{
    struct query_options *impl = CONTAINING_RECORD( obj, struct query_options, core );
    if (impl->file_types) hvec_Release( &impl->file_types->vtbl_v );
    if (impl->provider_ids) hvec_Release( &impl->provider_ids->vtbl_v );
    WindowsDeleteString( impl->app_filter );
    WindowsDeleteString( impl->user_filter );
    WindowsDeleteString( impl->language );
    free( impl );
}

static const struct winrt_flat_face_entry query_options_faces[] =
{
    { &IID_IQueryOptions, offsetof( struct query_options, vtbl_qo ) },
    { &IID_IQueryOptionsWithProviderFilter, offsetof( struct query_options, vtbl_pf ) },
};
static const GUID *const query_options_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type query_options_type =
{
    "Windows.Storage.Search.QueryOptions",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, query_options_destroy,
    query_options_reject_iids, ARRAY_SIZE( query_options_reject_iids ),
    query_options_faces, ARRAY_SIZE( query_options_faces ),
};

static struct query_options *qo_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == qo_vtbl) return CONTAINING_RECORD( iface, struct query_options, vtbl_qo );
    return CONTAINING_RECORD( iface, struct query_options, vtbl_pf );
}

static HRESULT WINAPI qo_QI( void *iface, REFIID iid, void **out )
{
    struct query_options *impl = qo_from_iface( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI qo_AddRef( void *iface ) { return winrt_obj_addref( &qo_from_iface( iface )->core ); }
static ULONG WINAPI qo_Release( void *iface ) { return winrt_obj_release( &qo_from_iface( iface )->core ); }
static HRESULT WINAPI qo_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &query_options_type, c, i ); }
static HRESULT WINAPI qo_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Storage.Search.QueryOptions", 35, n ); }
static HRESULT WINAPI qo_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI qo_get_FileTypeFilter( void *iface, void **out )
{
    struct query_options *impl = qo_from_iface( iface );
    if (!out) return E_POINTER;
    *out = &impl->file_types->vtbl_v;
    winrt_obj_addref( &impl->file_types->core );
    return S_OK;
}
static HRESULT WINAPI qo_get_FolderDepth( void *iface, INT32 *v ) { if (v) *v = qo_from_iface( iface )->folder_depth; return S_OK; }
static HRESULT WINAPI qo_put_FolderDepth( void *iface, INT32 v ) { qo_from_iface( iface )->folder_depth = v; return S_OK; }
static HRESULT WINAPI qo_get_AppFilter( void *iface, HSTRING *v ) { return WindowsDuplicateString( qo_from_iface( iface )->app_filter, v ); }
static HRESULT WINAPI qo_put_AppFilter( void *iface, HSTRING v )
{
    struct query_options *impl = qo_from_iface( iface );
    WindowsDeleteString( impl->app_filter );
    return WindowsDuplicateString( v, &impl->app_filter );
}
static HRESULT WINAPI qo_get_UserFilter( void *iface, HSTRING *v ) { return WindowsDuplicateString( qo_from_iface( iface )->user_filter, v ); }
static HRESULT WINAPI qo_put_UserFilter( void *iface, HSTRING v )
{
    struct query_options *impl = qo_from_iface( iface );
    WindowsDeleteString( impl->user_filter );
    return WindowsDuplicateString( v, &impl->user_filter );
}
static HRESULT WINAPI qo_get_Language( void *iface, HSTRING *v ) { return WindowsDuplicateString( qo_from_iface( iface )->language, v ); }
static HRESULT WINAPI qo_put_Language( void *iface, HSTRING v )
{
    struct query_options *impl = qo_from_iface( iface );
    WindowsDeleteString( impl->language );
    return WindowsDuplicateString( v, &impl->language );
}
static HRESULT WINAPI qo_get_IndexerOption( void *iface, INT32 *v ) { if (v) *v = qo_from_iface( iface )->indexer_option; return S_OK; }
static HRESULT WINAPI qo_put_IndexerOption( void *iface, INT32 v ) { qo_from_iface( iface )->indexer_option = v; return S_OK; }
static HRESULT WINAPI qo_get_SortOrder( void *iface, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI qo_get_GroupPropName( void *iface, HSTRING *v ) { if (v) *v = NULL; return S_OK; }
static HRESULT WINAPI qo_get_DateStackOption( void *iface, INT32 *v ) { if (v) *v = 0; return S_OK; }
static HRESULT WINAPI qo_SaveToString( void *iface, HSTRING *v ) { return WindowsCreateString( L"", 0, v ); }
static HRESULT WINAPI qo_LoadFromString( void *iface, HSTRING v ) { return S_OK; }
static HRESULT WINAPI qo_SetThumbnailPrefetch( void *iface, INT32 m, UINT32 sz, INT32 opts ) { return S_OK; }
static HRESULT WINAPI qo_SetPropertyPrefetch( void *iface, INT32 props, void *extra ) { return S_OK; }
static HRESULT WINAPI qo_pf_get_ProviderIds( void *iface, void **out )
{
    struct query_options *impl = qo_from_iface( iface );
    if (!out) return E_POINTER;
    *out = &impl->provider_ids->vtbl_v;
    winrt_obj_addref( &impl->provider_ids->core );
    return S_OK;
}

static const void * const qo_vtbl[] =
{
    qo_QI, qo_AddRef, qo_Release, qo_GetIids, qo_GetRCN, qo_GetTL,
    qo_get_FileTypeFilter, qo_get_FolderDepth, qo_put_FolderDepth,
    qo_get_AppFilter, qo_put_AppFilter, qo_get_UserFilter, qo_put_UserFilter,
    qo_get_Language, qo_put_Language, qo_get_IndexerOption, qo_put_IndexerOption,
    qo_get_SortOrder, qo_get_GroupPropName, qo_get_DateStackOption,
    qo_SaveToString, qo_LoadFromString, qo_SetThumbnailPrefetch, qo_SetPropertyPrefetch,
};
static const void * const qo_pf_vtbl[] =
{
    qo_QI, qo_AddRef, qo_Release, qo_GetIids, qo_GetRCN, qo_GetTL,
    qo_pf_get_ProviderIds,
};

static struct query_options *qo_create( void )
{
    struct query_options *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->file_types = hvec_create();
    impl->provider_ids = hvec_create();
    if (!impl->file_types || !impl->provider_ids)
    {
        if (impl->file_types) hvec_Release( &impl->file_types->vtbl_v );
        if (impl->provider_ids) hvec_Release( &impl->provider_ids->vtbl_v );
        free( impl );
        return NULL;
    }
    impl->vtbl_qo = qo_vtbl;
    impl->vtbl_pf = qo_pf_vtbl;
    winrt_obj_init_flat( &impl->core, &query_options_type, &impl->vtbl_qo );
    return impl;
}

struct qo_factory_s { const void * const *vtbl_act; const void * const *vtbl_fac; struct winrt_obj core; };
static struct qo_factory_s qo_factory_obj;
static const struct winrt_flat_face_entry qo_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct qo_factory_s, vtbl_act ) },
    { &IID_IQueryOptionsFactory, offsetof( struct qo_factory_s, vtbl_fac ) },
};
static const GUID *const qo_factory_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type qo_factory_type =
{
    "Windows.Storage.Search.QueryOptions",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL,
    qo_factory_reject_iids, ARRAY_SIZE( qo_factory_reject_iids ),
    qo_factory_faces, ARRAY_SIZE( qo_factory_faces ),
};
static HRESULT WINAPI qo_fac_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    return winrt_obj_qi( &qo_factory_obj.core, qo_factory_obj.core.base, iid, out );
}
static ULONG WINAPI qo_fac_AddRef( void *iface ) { return winrt_obj_addref( &qo_factory_obj.core ); }
static ULONG WINAPI qo_fac_Release( void *iface ) { return winrt_obj_release( &qo_factory_obj.core ); }
static HRESULT WINAPI qo_fac_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &qo_factory_type, c, i );
}
static HRESULT WINAPI qo_fac_GetRCN( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Storage.Search.QueryOptions", 35, n );
}
static HRESULT WINAPI qo_fac_GetTL( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI qo_fac_ActivateInstance( void *iface, IInspectable **out )
{
    struct query_options *impl;
    if (!out) return E_POINTER;
    if (!(impl = qo_create())) return E_OUTOFMEMORY;
    *out = (IInspectable *)&impl->vtbl_qo;
    return S_OK;
}
static HRESULT WINAPI qo_fac_CreateCommonFileQuery( void *iface, INT32 q, void *filter, void **out )
{
    struct query_options *impl;
    if (!out) return E_POINTER;
    if (!(impl = qo_create())) return E_OUTOFMEMORY;
    *out = &impl->vtbl_qo;
    return S_OK;
}
static HRESULT WINAPI qo_fac_CreateCommonFolderQuery( void *iface, INT32 q, void **out )
{
    struct query_options *impl;
    if (!out) return E_POINTER;
    if (!(impl = qo_create())) return E_OUTOFMEMORY;
    *out = &impl->vtbl_qo;
    return S_OK;
}
static const void * const qo_fac_act_vtbl[] =
{
    qo_fac_QI, qo_fac_AddRef, qo_fac_Release, qo_fac_GetIids, qo_fac_GetRCN, qo_fac_GetTL,
    qo_fac_ActivateInstance,
};
static const void * const qo_fac_fac_vtbl[] =
{
    qo_fac_QI, qo_fac_AddRef, qo_fac_Release, qo_fac_GetIids, qo_fac_GetRCN, qo_fac_GetTL,
    qo_fac_CreateCommonFileQuery, qo_fac_CreateCommonFolderQuery,
};
static struct qo_factory_s qo_factory_obj = { qo_fac_act_vtbl, qo_fac_fac_vtbl };
IActivationFactory *query_options_factory = (IActivationFactory *)&qo_factory_obj.vtbl_act;

void storage_search_object_init( void )
{
    winrt_obj_init_flat_refs( &qo_factory_obj.core, &qo_factory_type,
                              &qo_factory_obj.vtbl_act, 1 );
}

