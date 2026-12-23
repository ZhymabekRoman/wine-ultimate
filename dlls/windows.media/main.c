/* WinRT Windows.Media Implementation
 *
 * Copyright (C) 2022 Mohamad Al-Jaf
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
#include "private.h"
#include "wine/winrt_tracker_face.h"
#include "roapi.h"
#include <stdint.h>

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(media);

struct media_raw_factory
{
    const void *lpVtbl;
    struct winrt_obj core;
};

static const struct winrt_type reference_tracker_type;
static const struct winrt_type reference_tracker_mpi_type;
static const struct winrt_type appdata_map_type;
static const struct winrt_type appdata_container_type;
static const struct winrt_type codec_info_type;
static const struct winrt_type codec_iter_type;
static const struct winrt_type codec_vec_view_type;
static const struct winrt_type codec_async_op_type;
static const struct winrt_type codec_query_type;
static const struct winrt_type codec_query_factory_type;
static const struct winrt_type codec_subtypes_factory_type;
static const struct winrt_type media_source_type;
static const struct winrt_type media_async_action_type;
static const struct winrt_type media_streaming_info_type;
static const struct winrt_type media_resource_type;
static const struct winrt_type media_source_factory_type;
static const struct winrt_type mpl_items_vec_type;
static const struct winrt_type mpl_iterator_type;
static const struct winrt_type media_playback_list_type;
static const struct winrt_type mpl_timespan_type;
static const struct winrt_type media_playback_item_type;
static const struct winrt_type mpi_stub_type;
static const struct winrt_type media_protection_manager_type;
static const struct winrt_type mpi_factory_type;
static const struct winrt_type mpl_factory_type;
static const struct winrt_type mpm_factory_type;

/* Windows.Foundation.IReferenceTracker - CoreRT's RCW queries it on every projected
 * object it wraps and drives GC-external refcounts through it; a stateless singleton
 * serves the projection objects. */

struct reference_tracker
{
    const void *vtbl;
    void *container;                  /* cached GetContainer result (ref-owned) */
    struct winrt_obj core;
};
static const void * const reference_tracker_vtbl[];

static HRESULT WINAPI tracker_QI( void *iface, REFIID iid, void **out )
{
    struct reference_tracker *impl = iface;

    TRACE( "tracker QI %s\n", debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI tracker_AddRef( void *iface )
{
    struct reference_tracker *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI tracker_Release( void *iface )
{
    struct reference_tracker *impl = iface;
    return winrt_obj_release( &impl->core );
}

/* Windows.Storage.ApplicationDataContainer + its IObservableMap faces. CoreRT's RCW
 * reaches the container through the {11d3b13a} projection (IApplicationDataContainerMethods
 * on Windows) and walks get_Values/get_Containers to read app settings; empty maps and a
 * single "Local" root container satisfy the shape the app enumerates. */
struct appdata_map
{
    const void *vtbl;
    const void *vtbl_view;
    struct winrt_obj core;
};
static const void * const appdata_map_vtbl[];
static const void * const appdata_mapview_vtbl[];
static const void * const appdata_container_vtbl[];

static HRESULT appdata_map_create( void **out );
static HRESULT appdata_container_create( void **out );

static void WINAPI appdata_map_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct appdata_map, core ) );
}

static HRESULT WINAPI appdata_map_QI( void *iface, REFIID iid, void **out )
{
    struct appdata_map *impl = CONTAINING_RECORD( iface, struct appdata_map, vtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI appdata_map_AddRef( void *iface )
{
    struct appdata_map *impl = CONTAINING_RECORD( iface, struct appdata_map, vtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI appdata_map_Release( void *iface )
{
    struct appdata_map *impl = CONTAINING_RECORD( iface, struct appdata_map, vtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI appdata_map_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &appdata_map_type, c, i );
}
static HRESULT WINAPI appdata_map_GetRCN( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.Collections.IObservableMap`1<System.__wchar,java.lang.Object>";
    return WindowsCreateString( cls, (UINT32)wcslen( cls ), n );
}
static HRESULT WINAPI appdata_map_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
/* The container maps Windows serves are empty: every GetAt/Lookup misses, and
 * the .NET Native classlib expects the Windows HRESULTs for a miss (E_BOUNDS →
 * KeyNotFoundException) — S_OK with a NULL out makes the JIT'd RCW stub deref
 * NULL and failfast the process. */
static HRESULT WINAPI appdata_map_GetAt( void *iface, void *k, void **out ) { return E_BOUNDS; }
static HRESULT WINAPI appdata_map_get_Size( void *iface, UINT32 *size ) { if (size) *size = 0; return S_OK; }
static HRESULT WINAPI appdata_map_GetView( void *iface, void **out )
{
    struct appdata_map *impl = CONTAINING_RECORD( iface, struct appdata_map, vtbl );
    if (!out) return E_POINTER;
    *out = &impl->vtbl_view;
    winrt_obj_addref( &impl->core );
    return S_OK;
}
static HRESULT WINAPI appdata_map_IndexOf( void *iface, void *k, void *v, UINT32 *idx, boolean *found )
{
    if (idx) *idx = 0;
    if (found) *found = FALSE;
    return S_OK;
}
static HRESULT WINAPI appdata_map_KeyFound( void *iface, boolean *found ) { if (found) *found = FALSE; return S_OK; }
static HRESULT WINAPI appdata_map_add_ev( void *iface, void *h, EventRegistrationToken *t ) { if (t) t->value = 1; return S_OK; }
static HRESULT WINAPI appdata_map_rem_ev( void *iface, EventRegistrationToken t ) { return S_OK; }
static HRESULT WINAPI appdata_map_Lookup( void *iface, void *k, void **out ) { return E_BOUNDS; }
static HRESULT WINAPI appdata_map_Contains( void *iface, void *k, boolean *found ) { if (found) *found = FALSE; return S_OK; }
static HRESULT WINAPI appdata_map_GetMany( void *iface, UINT32 start, UINT32 cap, void *items, UINT32 *actual )
{
    if (actual) *actual = 0;
    return S_OK;
}
static HRESULT WINAPI appdata_map_Insert( void *iface, void *k, void *v ) { return S_OK; }
static HRESULT WINAPI appdata_map_Remove( void *iface, void *v ) { return S_OK; }
static HRESULT WINAPI appdata_map_RemoveAt( void *iface, void *k ) { return S_OK; }
static HRESULT WINAPI appdata_map_Clear( void *iface ) { return S_OK; }

static HRESULT WINAPI appdata_mapview_QI( void *iface, REFIID iid, void **out )
{
    struct appdata_map *impl = CONTAINING_RECORD( iface, struct appdata_map, vtbl_view );
    return appdata_map_QI( &impl->vtbl, iid, out );
}
static ULONG WINAPI appdata_mapview_AddRef( void *iface )
{
    struct appdata_map *impl = CONTAINING_RECORD( iface, struct appdata_map, vtbl_view );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI appdata_mapview_Release( void *iface )
{
    struct appdata_map *impl = CONTAINING_RECORD( iface, struct appdata_map, vtbl_view );
    return winrt_obj_release( &impl->core );
}
static const void * const appdata_map_vtbl[] =
{
    appdata_map_QI, appdata_map_AddRef, appdata_map_Release,
    appdata_map_GetIids, appdata_map_GetRCN, appdata_map_GetTL,
    appdata_map_GetAt, appdata_map_get_Size, appdata_map_GetView, appdata_map_IndexOf,
    appdata_map_KeyFound, appdata_map_add_ev, appdata_map_rem_ev,
    appdata_map_Lookup, appdata_map_Contains, appdata_map_GetMany,
    appdata_map_Insert, appdata_map_Remove, appdata_map_RemoveAt, appdata_map_Clear,
};
static const void * const appdata_mapview_vtbl[] =
{
    appdata_mapview_QI, appdata_mapview_AddRef, appdata_mapview_Release,
    appdata_map_GetIids, appdata_map_GetRCN, appdata_map_GetTL,
    appdata_map_GetAt, appdata_map_get_Size, appdata_map_IndexOf, appdata_map_GetView,
    appdata_map_Lookup, appdata_map_KeyFound, appdata_map_GetMany,
};

static HRESULT appdata_map_create( void **out )
{
    struct appdata_map *impl;
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl = appdata_map_vtbl;
    impl->vtbl_view = appdata_mapview_vtbl;
    winrt_obj_init_flat( &impl->core, &appdata_map_type, &impl->vtbl );
    *out = &impl->vtbl;
    return S_OK;
}

struct appdata_container
{
    const void *vtbl;
    struct winrt_obj core;
};

static void WINAPI appdata_container_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct appdata_container, core ) );
}

static HRESULT WINAPI appdata_container_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct appdata_container *impl = CONTAINING_RECORD( obj, struct appdata_container, core );

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        *out = (void *)&impl->vtbl;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI appdata_container_QI( void *iface, REFIID iid, void **out )
{
    struct appdata_container *impl = CONTAINING_RECORD( iface, struct appdata_container, vtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI appdata_container_AddRef( void *iface )
{
    struct appdata_container *impl = CONTAINING_RECORD( iface, struct appdata_container, vtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI appdata_container_Release( void *iface )
{
    struct appdata_container *impl = CONTAINING_RECORD( iface, struct appdata_container, vtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI appdata_container_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &appdata_container_type, c, i );
}
static HRESULT WINAPI appdata_container_GetRCN( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Storage.ApplicationDataContainer";
    return WindowsCreateString( cls, (UINT32)wcslen( cls ), n );
}
static HRESULT WINAPI appdata_container_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI appdata_container_get_Containers( void *iface, void **out )
{
    return appdata_map_create( out );
}
static HRESULT WINAPI appdata_container_get_Item( void *iface, void **out )
{
    return appdata_map_create( out );
}
static HRESULT WINAPI appdata_container_get_Name( void *iface, HSTRING *n )
{
    static const WCHAR name[] = L"Local";
    if (!n) return E_POINTER;
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, n );
}
static HRESULT WINAPI appdata_container_get_Values( void *iface, void **out )
{
    return appdata_map_create( out );
}
static HRESULT WINAPI appdata_container_CreateContainer( void *iface, void *name, UINT32 composite, void **out )
{
    return appdata_container_create( out );
}
static HRESULT WINAPI appdata_container_CreateComposite( void *iface, void *name, void **out )
{
    return appdata_map_create( out );
}
static HRESULT WINAPI appdata_container_get_PassThru( void *iface, void **out )
{
    return appdata_map_create( out );
}
static const void * const appdata_container_vtbl[] =
{
    appdata_container_QI, appdata_container_AddRef, appdata_container_Release,
    appdata_container_GetIids, appdata_container_GetRCN, appdata_container_GetTL,
    appdata_container_get_Containers, appdata_container_get_Item, appdata_container_get_Name,
    appdata_container_get_Values, appdata_container_CreateContainer, appdata_container_CreateComposite,
    appdata_container_get_PassThru,
};
static HRESULT appdata_container_create( void **out )
{
    struct appdata_container *impl;
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl = appdata_container_vtbl;
    winrt_obj_init_flat( &impl->core, &appdata_container_type, &impl->vtbl );
    impl->core.tracker_face = appdata_container_tracker_face;
    *out = &impl->vtbl;
    return S_OK;
}
static HRESULT mpi_stub_create( const void * const *vtbl, const WCHAR *rcn, void **out );


/* The .NET Native RCW answers IReferenceTracker and the projection interface from one
 * vtable: slot 3 is IInspectable::GetIids on the tracker and, on the interface
 * {11d3b13a} names for Windows.Storage, IApplicationDataContainerMethods::GetContainer
 * (HSTRING name, out ApplicationDataContainer). Serve both from the same slot. */
static HRESULT WINAPI tracker_GetIids( void *iface, ULONG *c, IID **i )
{
    struct reference_tracker *impl = iface;

    if (c && i && (UINT_PTR)c < 0x100000000000u) /* GetContainer( name, out ): HSTRING handle */
    {
        TRACE( "tracker GetContainer\n" );
        if (!impl->container)
        {
            void *cont;
            if (FAILED( appdata_container_create( &cont ) ))
                return E_OUTOFMEMORY;
            impl->container = cont;
        }
        *(void **)i = impl->container;
        IUnknown_AddRef( (IUnknown *)impl->container );
        return S_OK;
    }
    TRACE( "tracker GetIids c %p i %p\n", c, i );
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}
static HRESULT WINAPI tracker_GetRCN( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.IReferenceTracker";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI tracker_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI tracker_SetExternalCount( void *iface, UINT32 v ) {
    TRACE( "tracker SetExternalCount %u\n", v ); return S_OK; }
/* Slot 7 doubles as IApplicationDataContainerMethods::CreateContainer(name, composite,
 * out ApplicationDataContainer). */
static HRESULT WINAPI tracker_IncrementExternalCount( void *iface, LONG *v, ... )
{
    va_list args;
    void **out;

    va_start( args, v );
    va_arg( args, void * );        /* composite parameter, unused */
    out = va_arg( args, void ** );
    va_end( args );
    TRACE( "tracker IncrementExternalCount / CreateContainer\n" );
    if (out)
    {
        struct reference_tracker *impl = iface;
        if (!impl->container)
        {
            void *cont;
            if (FAILED( appdata_container_create( &cont ) )) return E_OUTOFMEMORY;
            impl->container = cont;
        }
        *out = impl->container;
        IUnknown_AddRef( (IUnknown *)impl->container );
    }
    return S_OK;
}
static HRESULT WINAPI tracker_DecrementExternalCount( void *iface, LONG *v ) {
    TRACE( "tracker DecrementExternalCount\n" ); if (v) (*v)--; return S_OK; }
static HRESULT WINAPI tracker_GetWeakReferenceCount( void *iface, int32_t *strong, int32_t *weak )
{
    TRACE( "tracker GetWeakReferenceCount\n" );
    return S_OK;
}
static HRESULT WINAPI tracker_IsObjectStatic( void *iface, boolean *v ) {
    TRACE( "tracker IsObjectStatic\n" ); if (v) *v = FALSE; return S_OK; }
static HRESULT WINAPI tracker_IsSameContext( void *iface, boolean *v ) {
    TRACE( "tracker IsSameContext\n" ); if (v) *v = TRUE; return S_OK; }
static HRESULT WINAPI tracker_UpdatePointer( void *iface, void **v ) {
    TRACE( "tracker UpdatePointer\n" ); return S_OK; }

static struct reference_tracker reference_tracker;
static struct reference_tracker reference_tracker_mpi;

static HRESULT WINAPI media_ref_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        *out = (void *)&reference_tracker;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI media_mpi_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        *out = (void *)&reference_tracker_mpi;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static inline BOOL winrt_tracker_QI( REFIID iid, void **out, struct reference_tracker *self )
{
    if (!IsEqualGUID( iid, &IID_IReferenceTracker_wine )) return FALSE;
    *out = (void *)self;
    return TRUE;
}

/* ============================================================================
 * Windows.Media.Core.CodecQuery
 * ============================================================================ */

static const GUID IID_ICodecQuery_local =
    { 0x222a953a, 0xaf61, 0x4e04, {0x80, 0x8a, 0xa4, 0x63, 0x4e, 0x2f, 0x3a, 0xc4} };
static const GUID IID_IVectorView_CodecInfo =
    { 0x1fd24a93, 0xc3da, 0x513d, {0xb2, 0x16, 0x0c, 0x4c, 0x7f, 0x41, 0x2b, 0x88} };
static const GUID IID_IIterable_CodecInfo =
    { 0x552f7709, 0x3bc3, 0x59fb, {0x93, 0xe6, 0x1e, 0xbd, 0x28, 0xd3, 0xc0, 0x08} };
static const GUID IID_IIterator_CodecInfo =
    { 0xd4141d5b, 0x23f6, 0x564b, {0xb8, 0x5c, 0x5d, 0x46, 0x09, 0xf8, 0x18, 0x63} };
static const GUID IID_IAsyncOperation_IVectorView_CodecInfo =
    { 0xc1c59efc, 0x71df, 0x5534, {0xb0, 0x3f, 0xe1, 0x8a, 0x8f, 0xbe, 0x78, 0xbb} };
static const GUID IID_IAsyncInfo_local =
    { 0x00000036, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46} };

static const GUID IID_ICodecInfo_local =
    { 0x51e89f85, 0xea97, 0x499c, {0x86, 0xac, 0x4c, 0xe5, 0xe7, 0x3f, 0x3a, 0x42} };

struct codec_info { const void *lpVtbl; struct winrt_obj core; };
static void WINAPI codec_info_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct codec_info, core ) );
}
static HRESULT WINAPI cinfo_QI( void *iface, REFIID iid, void **out )
{
    struct codec_info *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI cinfo_AddRef( void *iface )
{
    struct codec_info *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI cinfo_Release( void *iface )
{
    struct codec_info *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI cinfo_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &codec_info_type, c, i );
}
static HRESULT WINAPI cinfo_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Media.Core.CodecInfo";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI cinfo_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI cinfo_get_Kind( void *iface, UINT32 *v ) { if (v) *v = 0; return S_OK; }
static HRESULT WINAPI cinfo_get_Category( void *iface, UINT32 *v ) { if (v) *v = 0; return S_OK; }
static HRESULT WINAPI cinfo_get_Subtypes( void *iface, void **v ) { if (v) *v = NULL; return S_OK; }
static HRESULT WINAPI cinfo_get_DisplayName( void *iface, HSTRING *n )
{
    static const WCHAR name[] = L"H.264 Video Decoder";
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, n );
}
static HRESULT WINAPI cinfo_get_IsTrusted( void *iface, boolean *v ) { if (v) *v = TRUE; return S_OK; }
static const void * const cinfo_vtbl[] =
{
    cinfo_QI, cinfo_AddRef, cinfo_Release, cinfo_GetIids, cinfo_GetRuntimeClassName, cinfo_GetTrustLevel,
    cinfo_get_Kind, cinfo_get_Category, cinfo_get_Subtypes, cinfo_get_DisplayName, cinfo_get_IsTrusted,
};
static HRESULT codec_info_create( void **out )
{
    struct codec_info *ci;
    if (!out) return E_POINTER;
    if (!(ci = calloc( 1, sizeof(*ci) ))) return E_OUTOFMEMORY;
    ci->lpVtbl = cinfo_vtbl;
    winrt_obj_init_flat( &ci->core, &codec_info_type, &ci->lpVtbl );
    ci->core.tracker_face = media_ref_tracker_face;
    *out = ci;
    return S_OK;
}

struct codec_iter { const void *lpVtbl; struct winrt_obj core; UINT32 idx; };
static void WINAPI codec_iter_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct codec_iter, core ) );
}
static HRESULT WINAPI ci_iter_QI( void *iface, REFIID iid, void **out )
{
    struct codec_iter *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI ci_iter_AddRef( void *iface )
{
    struct codec_iter *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI ci_iter_Release( void *iface )
{
    struct codec_iter *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI ci_iter_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &codec_iter_type, c, i );
}
static HRESULT WINAPI ci_iter_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.Collections.IIterator`1<Windows.Media.Core.CodecInfo>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI ci_iter_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI ci_iter_get_Current( void *iface, void **cur )
{
    struct codec_iter *impl = (struct codec_iter *)iface;
    if (!cur) return E_POINTER;
    if (impl->idx >= 1) { *cur = NULL; return E_BOUNDS; }
    return codec_info_create( cur );
}
static HRESULT WINAPI ci_iter_get_HasCurrent( void *iface, boolean *has )
{
    if (has) *has = (((struct codec_iter *)iface)->idx < 1);
    return S_OK;
}
static HRESULT WINAPI ci_iter_MoveNext( void *iface, boolean *has )
{
    struct codec_iter *impl = (struct codec_iter *)iface;
    if (impl->idx < 1) impl->idx++;
    if (has) *has = (impl->idx < 1);
    return S_OK;
}
static HRESULT WINAPI ci_iter_GetMany( void *iface, UINT32 cap, void **items, UINT32 *actual )
{
    struct codec_iter *impl = (struct codec_iter *)iface;
    if (!actual) return E_POINTER;
    *actual = 0;
    if (cap >= 1 && impl->idx == 0)
    {
        HRESULT hr = codec_info_create( &items[0] );
        if (FAILED(hr)) return hr;
        impl->idx = 1;
        *actual = 1;
    }
    return S_OK;
}
static const void * const ci_iter_vtbl[] =
{
    ci_iter_QI, ci_iter_AddRef, ci_iter_Release, ci_iter_GetIids, ci_iter_GetRuntimeClassName, ci_iter_GetTrustLevel,
    ci_iter_get_Current, ci_iter_get_HasCurrent, ci_iter_MoveNext, ci_iter_GetMany,
};

struct codec_vec_view
{
    const void *lpVtbl_view;
    const void *lpVtbl_iterable;
    struct winrt_obj core;
};
static void WINAPI codec_vec_view_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct codec_vec_view, core ) );
}
static HRESULT WINAPI cvv_QI( void *iface, REFIID iid, void **out )
{
    struct codec_vec_view *impl = CONTAINING_RECORD( iface, struct codec_vec_view, lpVtbl_view );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI cvv_AddRef( void *iface )
{
    struct codec_vec_view *impl = CONTAINING_RECORD( iface, struct codec_vec_view, lpVtbl_view );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI cvv_Release( void *iface )
{
    struct codec_vec_view *impl = CONTAINING_RECORD( iface, struct codec_vec_view, lpVtbl_view );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI cvv_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &codec_vec_view_type, c, i );
}
static HRESULT WINAPI cvv_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.Collections.IVectorView`1<Windows.Media.Core.CodecInfo>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI cvv_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI cvv_GetAt( void *iface, UINT32 idx, void **out )
{
    if (!out) return E_POINTER;
    if (idx != 0) { *out = NULL; return E_BOUNDS; }
    return codec_info_create( out );
}
static HRESULT WINAPI cvv_get_Size( void *iface, UINT32 *size ) { if (size) *size = 1; return S_OK; }
static HRESULT WINAPI cvv_IndexOf( void *iface, void *val, UINT32 *idx, boolean *found ) { if (idx) *idx = 0; if (found) *found = FALSE; return S_OK; }
static HRESULT WINAPI cvv_GetMany( void *iface, UINT32 start, UINT32 cap, void **items, UINT32 *actual ) { if (actual) *actual = 0; return S_OK; }

static HRESULT WINAPI cvv_it_QI( void *iface, REFIID iid, void **out )
{
    struct codec_vec_view *impl = CONTAINING_RECORD( iface, struct codec_vec_view, lpVtbl_iterable );
    return cvv_QI( &impl->lpVtbl_view, iid, out );
    if (winrt_tracker_QI( iid, out, &reference_tracker )) return S_OK;
}
static ULONG WINAPI cvv_it_AddRef( void *iface )
{
    struct codec_vec_view *impl = CONTAINING_RECORD( iface, struct codec_vec_view, lpVtbl_iterable );
    return cvv_AddRef( &impl->lpVtbl_view );
}
static ULONG WINAPI cvv_it_Release( void *iface )
{
    struct codec_vec_view *impl = CONTAINING_RECORD( iface, struct codec_vec_view, lpVtbl_iterable );
    return cvv_Release( &impl->lpVtbl_view );
}
static HRESULT WINAPI cvv_it_First( void *iface, void **out )
{
    struct codec_iter *it;
    if (!out) return E_POINTER;
    if (!(it = calloc( 1, sizeof(*it) ))) return E_OUTOFMEMORY;
    it->lpVtbl = ci_iter_vtbl;
    winrt_obj_init_flat( &it->core, &codec_iter_type, &it->lpVtbl );
    it->core.tracker_face = media_ref_tracker_face;
    *out = it;
    return S_OK;
}
static const void * const cvv_view_vtbl[] =
{
    cvv_QI, cvv_AddRef, cvv_Release, cvv_GetIids, cvv_GetRuntimeClassName, cvv_GetTrustLevel,
    cvv_GetAt, cvv_get_Size, cvv_IndexOf, cvv_GetMany,
};
static const void * const cvv_iter_vtbl[] =
{
    cvv_it_QI, cvv_it_AddRef, cvv_it_Release, cvv_GetIids, cvv_GetRuntimeClassName, cvv_GetTrustLevel,
    cvv_it_First,
};

struct codec_async_op
{
    const void *lpVtbl_op;
    const void *lpVtbl_info;
    struct winrt_obj core;
    void *completed_handler;
};
static void WINAPI codec_async_op_destroy( struct winrt_obj *obj )
{
    struct codec_async_op *impl = CONTAINING_RECORD( obj, struct codec_async_op, core );

    if (impl->completed_handler) IUnknown_Release( (IUnknown *)impl->completed_handler );
    free( impl );
}
static HRESULT WINAPI cao_QI( void *iface, REFIID iid, void **out )
{
    struct codec_async_op *impl = CONTAINING_RECORD( iface, struct codec_async_op, lpVtbl_op );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI cao_AddRef( void *iface )
{
    struct codec_async_op *impl = CONTAINING_RECORD( iface, struct codec_async_op, lpVtbl_op );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI cao_Release( void *iface )
{
    struct codec_async_op *impl = CONTAINING_RECORD( iface, struct codec_async_op, lpVtbl_op );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI cao_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &codec_async_op_type, c, i );
}
static HRESULT WINAPI cao_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.IAsyncOperation`1<Windows.Foundation.Collections.IVectorView`1<Windows.Media.Core.CodecInfo>>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI cao_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI cao_put_Completed( void *iface, void *handler )
{
    struct codec_async_op *impl = CONTAINING_RECORD( iface, struct codec_async_op, lpVtbl_op );
    if (impl->completed_handler) IUnknown_Release( (IUnknown *)impl->completed_handler );
    impl->completed_handler = handler;
    if (handler)
    {
        HRESULT (WINAPI *invoke)(void *, void *, UINT32);
        IUnknown_AddRef( (IUnknown *)handler );
        invoke = (void *)(*(void ***)handler)[3];
        if (invoke) invoke( handler, &impl->lpVtbl_op, 1 /* Completed */ );
    }
    return S_OK;
}
static HRESULT WINAPI cao_get_Completed( void *iface, void **handler )
{
    struct codec_async_op *impl = CONTAINING_RECORD( iface, struct codec_async_op, lpVtbl_op );
    if (!handler) return E_POINTER;
    *handler = impl->completed_handler;
    if (*handler) IUnknown_AddRef( (IUnknown *)*handler );
    return S_OK;
}
static HRESULT WINAPI cao_GetResults( void *iface, void **out )
{
    struct codec_vec_view *v;
    if (!out) return E_POINTER;
    if (!(v = calloc( 1, sizeof(*v) ))) return E_OUTOFMEMORY;
    v->lpVtbl_view = cvv_view_vtbl;
    v->lpVtbl_iterable = cvv_iter_vtbl;
    winrt_obj_init_flat( &v->core, &codec_vec_view_type, &v->lpVtbl_view );
    v->core.tracker_face = media_ref_tracker_face;
    *out = &v->lpVtbl_view;
    return S_OK;
}
static HRESULT WINAPI cao_info_QI( void *iface, REFIID iid, void **out )
{
    struct codec_async_op *impl = CONTAINING_RECORD( iface, struct codec_async_op, lpVtbl_info );
    return cao_QI( &impl->lpVtbl_op, iid, out );
}
static ULONG WINAPI cao_info_AddRef( void *iface )
{
    struct codec_async_op *impl = CONTAINING_RECORD( iface, struct codec_async_op, lpVtbl_info );
    return cao_AddRef( &impl->lpVtbl_op );
}
static ULONG WINAPI cao_info_Release( void *iface )
{
    struct codec_async_op *impl = CONTAINING_RECORD( iface, struct codec_async_op, lpVtbl_info );
    return cao_Release( &impl->lpVtbl_op );
}
static HRESULT WINAPI cao_info_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI cao_info_get_Status( void *iface, UINT32 *st ) { if (st) *st = 1; /* Completed */ return S_OK; }
static HRESULT WINAPI cao_info_get_ErrorCode( void *iface, HRESULT *hr ) { if (hr) *hr = S_OK; return S_OK; }
static HRESULT WINAPI cao_info_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI cao_info_Close( void *iface ) { return S_OK; }

static const void * const cao_op_vtbl[] =
{
    cao_QI, cao_AddRef, cao_Release, cao_GetIids, cao_GetRuntimeClassName, cao_GetTrustLevel,
    cao_put_Completed, cao_get_Completed, cao_GetResults,
};
static const void * const cao_info_vtbl[] =
{
    cao_info_QI, cao_info_AddRef, cao_info_Release, cao_GetIids, cao_GetRuntimeClassName, cao_GetTrustLevel,
    cao_info_get_Id, cao_info_get_Status, cao_info_get_ErrorCode, cao_info_Cancel, cao_info_Close,
};

struct codec_query { const void *lpVtbl; struct winrt_obj core; };
static void WINAPI codec_query_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct codec_query, core ) );
}
static HRESULT WINAPI cq_QI( void *iface, REFIID iid, void **out )
{
    struct codec_query *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI cq_AddRef( void *iface )
{
    struct codec_query *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI cq_Release( void *iface )
{
    struct codec_query *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI cq_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &codec_query_type, c, i );
}
static HRESULT WINAPI cq_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Media.Core.CodecQuery";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI cq_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI cq_FindAllAsync( void *iface, UINT32 kind, UINT32 category, HSTRING sub_type, void **op )
{
    struct codec_async_op *impl;
    if (!op) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->lpVtbl_op = cao_op_vtbl;
    impl->lpVtbl_info = cao_info_vtbl;
    winrt_obj_init_flat( &impl->core, &codec_async_op_type, &impl->lpVtbl_op );
    impl->core.tracker_face = media_ref_tracker_face;
    *op = &impl->lpVtbl_op;
    return S_OK;
}
static const void * const cq_vtbl[] =
{
    cq_QI, cq_AddRef, cq_Release, cq_GetIids, cq_GetRuntimeClassName, cq_GetTrustLevel,
    cq_FindAllAsync,
};

static HRESULT WINAPI cq_fac_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    struct media_raw_factory *impl = (struct media_raw_factory *)iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI cq_fac_AddRef( IActivationFactory *iface )
{
    struct media_raw_factory *impl = (struct media_raw_factory *)iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI cq_fac_Release( IActivationFactory *iface )
{
    struct media_raw_factory *impl = (struct media_raw_factory *)iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI cq_fac_GetIids( IActivationFactory *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &codec_query_factory_type, c, i );
}
static HRESULT WINAPI cq_fac_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Media.Core.CodecQuery";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI cq_fac_GetTrustLevel( IActivationFactory *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI cq_fac_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    struct codec_query *impl;
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->lpVtbl = cq_vtbl;
    winrt_obj_init_flat( &impl->core, &codec_query_type, &impl->lpVtbl );
    impl->core.tracker_face = media_ref_tracker_face;
    *out = (IInspectable *)impl;
    return S_OK;
}
static const IActivationFactoryVtbl cq_fac_vtbl =
{
    cq_fac_QI, cq_fac_AddRef, cq_fac_Release,
    cq_fac_GetIids, cq_fac_GetRuntimeClassName, cq_fac_GetTrustLevel,
    cq_fac_ActivateInstance,
};
static struct media_raw_factory codec_query_factory_obj;

/* ============================================================================
 * Windows.Media.Core.CodecSubtypes (ICodecSubtypesStatics)
 * ============================================================================ */

static const GUID IID_ICodecSubtypesStatics_local =
    { 0xa66ac4f2, 0x888b, 0x4224, {0x8c, 0xf6, 0x2a, 0x8d, 0x4e, 0xb0, 0x23, 0x82} };

struct codec_subtypes_factory
{
    const void *lpVtbl_factory;
    const void *lpVtbl_statics;
    struct winrt_obj core;
};
static struct codec_subtypes_factory codec_subtypes_factory_obj;

static HRESULT WINAPI cs_fac_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    return winrt_obj_qi( &codec_subtypes_factory_obj.core, iface, iid, out );
}
static ULONG WINAPI cs_fac_AddRef( void *iface ) { return winrt_obj_addref( &codec_subtypes_factory_obj.core ); }
static ULONG WINAPI cs_fac_Release( void *iface ) { return winrt_obj_release( &codec_subtypes_factory_obj.core ); }
static HRESULT WINAPI cs_fac_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &codec_subtypes_factory_type, c, i );
}
static HRESULT WINAPI cs_fac_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Media.Core.CodecSubtypes";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI cs_fac_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI cs_fac_ActivateInstance( void *iface, IInspectable **out ) { if (out) *out = NULL; return E_NOTIMPL; }

static HRESULT WINAPI cs_get_generic( void *iface, HSTRING *out )
{
    static const WCHAR s[] = L"H264";
    if (!out) return E_POINTER;
    return WindowsCreateString( s, ARRAY_SIZE(s) - 1, out );
}

static const void * const cs_fac_vtbl[] =
{
    cs_fac_QI, cs_fac_AddRef, cs_fac_Release,
    cs_fac_GetIids, cs_fac_GetRuntimeClassName, cs_fac_GetTrustLevel,
    cs_fac_ActivateInstance,
};
static const void * const cs_st_vtbl[56] =
{
    [0] = cs_fac_QI,
    [1] = cs_fac_AddRef,
    [2] = cs_fac_Release,
    [3] = cs_fac_GetIids,
    [4] = cs_fac_GetRuntimeClassName,
    [5] = cs_fac_GetTrustLevel,
    [6 ... 55] = cs_get_generic,
};
static struct codec_subtypes_factory codec_subtypes_factory_obj = { cs_fac_vtbl, cs_st_vtbl };

/* ============================================================================
 * Windows.Media.Core.MediaSource (IMediaSourceStatics, IMediaSource2/3/4,
 *                                 IMediaPlaybackSource, IClosable)
 * ============================================================================ */

static const GUID IID_IMediaSourceStatics_local =
    { 0xf77d6fa4, 0x4652, 0x410e, {0xb1, 0xd8, 0xe9, 0xa5, 0xe2, 0x45, 0xa4, 0x5c} };
static const GUID IID_IMediaSourceStatics2_local =
    { 0xeee161a4, 0x7f13, 0x4896, {0xb8, 0xcb, 0xdf, 0x0d, 0xe5, 0xbc, 0xb9, 0xf1} };
static const GUID IID_IMediaSource2_local =
    { 0x2eb61048, 0x655f, 0x4c37, {0xb8, 0x13, 0xb4, 0xe4, 0x5d, 0xfa, 0x0a, 0xbe} };
static const GUID IID_IMediaSource3_local =
    { 0xb59f0d9b, 0x4b6e, 0x41ed, {0xbb, 0xb4, 0x7c, 0x75, 0x09, 0xa9, 0x94, 0xad} };
static const GUID IID_IMediaSource4_local =
    { 0xbdafad57, 0x8eff, 0x4c63, {0x85, 0xa6, 0x84, 0xde, 0x0a, 0xe3, 0xe4, 0xf2} };
static const GUID IID_IMediaPlaybackSource_local =
    { 0xef9dc2bc, 0x9317, 0x4696, {0xb0, 0x51, 0x2b, 0xad, 0x64, 0x31, 0x77, 0xb5} };
static const GUID IID_IClosable_local =
    { 0x30d5a829, 0x7fa4, 0x4026, {0x83, 0xbb, 0xd7, 0x5b, 0xae, 0x4e, 0xa9, 0x9e} };

struct media_source
{
    const void *lpVtbl_ms2;
    const void *lpVtbl_ms3;
    const void *lpVtbl_ms4;
    const void *lpVtbl_pb;
    const void *lpVtbl_close;
    struct winrt_obj core;
    IInspectable *uri;
    INT32 state;
};

static void WINAPI media_source_destroy( struct winrt_obj *obj )
{
    struct media_source *impl = CONTAINING_RECORD( obj, struct media_source, core );

    if (impl->uri) IInspectable_Release( impl->uri );
    free( impl );
}

static HRESULT WINAPI ms_QI_impl( struct media_source *impl, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, &impl->lpVtbl_ms2, iid, out );
}

static ULONG WINAPI ms_AddRef_impl( struct media_source *impl )
{
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI ms_Release_impl( struct media_source *impl )
{
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI ms_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &media_source_type, c, i );
}
static HRESULT WINAPI ms_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Media.Core.MediaSource";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI ms_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

#define DEFINE_MS_FACE_IUNKNOWN( prefix, field ) \
static HRESULT WINAPI prefix##_QI( void *iface, REFIID iid, void **out ) \
{ \
    return ms_QI_impl( CONTAINING_RECORD( iface, struct media_source, field ), iid, out ); \
} \
static ULONG WINAPI prefix##_AddRef( void *iface ) \
{ \
    return ms_AddRef_impl( CONTAINING_RECORD( iface, struct media_source, field ) ); \
} \
static ULONG WINAPI prefix##_Release( void *iface ) \
{ \
    return ms_Release_impl( CONTAINING_RECORD( iface, struct media_source, field ) ); \
}

DEFINE_MS_FACE_IUNKNOWN( ms2, lpVtbl_ms2 )
DEFINE_MS_FACE_IUNKNOWN( ms3, lpVtbl_ms3 )
DEFINE_MS_FACE_IUNKNOWN( ms4, lpVtbl_ms4 )
DEFINE_MS_FACE_IUNKNOWN( mspb, lpVtbl_pb )
DEFINE_MS_FACE_IUNKNOWN( mscl, lpVtbl_close )

static HRESULT WINAPI ms2_add_OpenOperationCompleted( void *iface, void *handler, EventRegistrationToken *tok )
{
    if (tok) tok->value = 1;
    return S_OK;
}
static HRESULT WINAPI ms2_remove_OpenOperationCompleted( void *iface, EventRegistrationToken tok ) { return S_OK; }
static HRESULT WINAPI ms2_get_CustomProperties( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI ms2_get_Duration( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI ms2_get_IsOpen( void *iface, boolean *out ) { if (out) *out = TRUE; return S_OK; }
static HRESULT WINAPI ms2_get_ExternalTimedTextSources( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI ms2_get_ExternalTimedMetadataTracks( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }

static HRESULT WINAPI ms3_add_StateChanged( void *iface, void *handler, EventRegistrationToken *tok )
{
    if (tok) tok->value = 1;
    return S_OK;
}
static HRESULT WINAPI ms3_remove_StateChanged( void *iface, EventRegistrationToken tok ) { return S_OK; }
static HRESULT WINAPI ms3_get_State( void *iface, INT32 *out )
{
    struct media_source *impl = CONTAINING_RECORD( iface, struct media_source, lpVtbl_ms3 );
    if (out) *out = impl->state;
    return S_OK;
}
static HRESULT WINAPI ms3_Reset( void *iface ) { return S_OK; }

/* Windows.Foundation.IAsyncAction completed-stub, returned by the async MediaSource APIs. */
static const GUID IID_IMediaResource_local =
    { 0x691484fc, 0x1c7f, 0x5fae, {0x9c, 0x8b, 0x9f, 0x6a, 0x3d, 0xa8, 0x97, 0xe1} };
static const GUID IID_IMediaResource2_local =
    { 0x9ba9d1c3, 0xa9a9, 0x4d4c, {0xb3, 0xb9, 0x6a, 0x07, 0xb9, 0xb1, 0xd3, 0x3d} };
static const GUID IID_IMediaStreamingInfo_local =
    { 0x504faa9d, 0xb2f4, 0x44c2, {0xa7, 0x71, 0x1c, 0x7a, 0x00, 0x6c, 0x08, 0x39} };
static const GUID IID_IMediaStreamingInfo2_local =
    { 0x275bb8cb, 0xb723, 0x4f8b, {0x9f, 0x5a, 0x10, 0x70, 0x6c, 0x68, 0x09, 0x98} };

struct media_async_action
{
    const void *lpVtbl_aa;
    struct winrt_obj core;
};
static const void * const aa_vtbl[];

static void WINAPI media_async_action_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct media_async_action, core ) );
}

static HRESULT media_async_action_create( void **out )
{
    struct media_async_action *impl;
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->lpVtbl_aa = aa_vtbl;
    winrt_obj_init_flat( &impl->core, &media_async_action_type, &impl->lpVtbl_aa );
    impl->core.tracker_face = media_ref_tracker_face;
    *out = (void **)&impl->lpVtbl_aa;
    return S_OK;
}

static HRESULT WINAPI aa_QI( void *iface, REFIID iid, void **out )
{
    struct media_async_action *impl = CONTAINING_RECORD( iface, struct media_async_action, lpVtbl_aa );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI aa_AddRef( void *iface )
{
    struct media_async_action *impl = CONTAINING_RECORD( iface, struct media_async_action, lpVtbl_aa );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI aa_Release( void *iface )
{
    struct media_async_action *impl = CONTAINING_RECORD( iface, struct media_async_action, lpVtbl_aa );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI aa_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &media_async_action_type, c, i );
}
static HRESULT WINAPI aa_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Foundation.IAsyncAction", 31, n ); }
static HRESULT WINAPI aa_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI aa_get_Id( void *iface, GUID *id ) { if (id) memset( id, 0, sizeof(*id) ); return S_OK; }
static HRESULT WINAPI aa_get_Status( void *iface, INT32 *s ) { if (s) *s = 1 /*AsyncStatus_Completed*/; return S_OK; }
static HRESULT WINAPI aa_get_ErrorCode( void *iface, HRESULT *hr ) { if (hr) *hr = S_OK; return S_OK; }
static HRESULT WINAPI aa_GetResults( void *iface ) { return S_OK; }
static HRESULT WINAPI aa_put_Completed( void *iface, void *handler )
{
    if (handler)
    {
        const void * const *vt = *(const void * const **)handler;
        HRESULT (WINAPI *invoke)( void *, void *, INT32 ) = (void *)vt[6];
        invoke( handler, iface, 1 );
    }
    return S_OK;
}
static HRESULT WINAPI aa_get_Completed( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI aa_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI aa_Close( void *iface ) { return S_OK; }
static const void * const aa_vtbl[] =
{
    aa_QI, aa_AddRef, aa_Release, aa_GetIids, aa_GetRCN, aa_GetTL,
    aa_get_Id, aa_get_Status, aa_get_ErrorCode, aa_GetResults,
    aa_put_Completed, aa_get_Completed, aa_Cancel, aa_Close,
};

/* Windows.Media.Core IMediaStreamingInfo / IMediaStreamingInfo2 face of a media resource. */
struct media_streaming_info
{
    const void *lpVtbl_si;
    const void *lpVtbl_si2;
    struct winrt_obj core;
    IInspectable *uri;
};
static const void * const si_vtbl[];
static const void * const si2_vtbl[];

static void WINAPI media_streaming_info_destroy( struct winrt_obj *obj )
{
    struct media_streaming_info *impl = CONTAINING_RECORD( obj, struct media_streaming_info, core );

    if (impl->uri) IInspectable_Release( impl->uri );
    free( impl );
}

static struct media_streaming_info *si_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == si_vtbl) return CONTAINING_RECORD( iface, struct media_streaming_info, lpVtbl_si );
    return CONTAINING_RECORD( iface, struct media_streaming_info, lpVtbl_si2 );
}
static HRESULT WINAPI si_QI( void *iface, REFIID iid, void **out )
{
    struct media_streaming_info *impl = si_from_iface( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI si_AddRef( void *iface )
{
    struct media_streaming_info *impl = si_from_iface( iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI si_Release( void *iface )
{
    struct media_streaming_info *impl = si_from_iface( iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI si_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &media_streaming_info_type, c, i );
}
static HRESULT WINAPI si_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Media.Core.MediaStreamingInfo", 39, n ); }
static HRESULT WINAPI si_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI si_get_Uri( void *iface, void **out )
{
    struct media_streaming_info *impl = si_from_iface( iface );
    if (!out) return E_POINTER;
    *out = impl->uri;
    if (impl->uri) IInspectable_AddRef( impl->uri );
    return S_OK;
}
static HRESULT WINAPI si_get_DownloadRange( void *iface, INT64 *start, INT64 *end )
{
    if (start) *start = 0;
    if (end) *end = INT64_MAX;
    return S_OK;
}
static HRESULT WINAPI si2_get_MediaId( void *iface, void **out )
{
    if (!out) return E_POINTER;
    return WindowsCreateString( L"", 0, (HSTRING *)out );
}
static const void * const si_vtbl[] =
{
    si_QI, si_AddRef, si_Release, si_GetIids, si_GetRCN, si_GetTL,
    si_get_Uri, si_get_DownloadRange,
};
static const void * const si2_vtbl[] =
{
    si_QI, si_AddRef, si_Release, si_GetIids, si_GetRCN, si_GetTL,
    si2_get_MediaId,
};

/* Windows.Media.Core IMediaResource / IMediaResource2. */
struct media_resource
{
    const void *lpVtbl_mr;
    const void *lpVtbl_mr2;
    struct winrt_obj core;
    IInspectable *uri;
    struct media_streaming_info *si;
};
static const void * const mr_vtbl[];
static const void * const mr2_vtbl[];

static void WINAPI media_resource_destroy( struct winrt_obj *obj )
{
    struct media_resource *impl = CONTAINING_RECORD( obj, struct media_resource, core );

    if (impl->uri) IInspectable_Release( impl->uri );
    if (impl->si) winrt_obj_release( &impl->si->core );
    free( impl );
}

static struct media_resource *mr_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == mr_vtbl) return CONTAINING_RECORD( iface, struct media_resource, lpVtbl_mr );
    return CONTAINING_RECORD( iface, struct media_resource, lpVtbl_mr2 );
}
static HRESULT media_resource_create( IInspectable *uri, void **out )
{
    struct media_resource *impl;
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    if (!(impl->si = calloc( 1, sizeof(*impl->si) ))) { free( impl ); return E_OUTOFMEMORY; }
    impl->lpVtbl_mr = mr_vtbl;
    impl->lpVtbl_mr2 = mr2_vtbl;
    winrt_obj_init_flat( &impl->core, &media_resource_type, &impl->lpVtbl_mr );
    impl->core.tracker_face = media_ref_tracker_face;
    impl->uri = uri;
    if (uri) IInspectable_AddRef( uri );
    impl->si->lpVtbl_si = si_vtbl;
    impl->si->lpVtbl_si2 = si2_vtbl;
    winrt_obj_init_flat( &impl->si->core, &media_streaming_info_type, &impl->si->lpVtbl_si );
    impl->si->core.tracker_face = media_ref_tracker_face;
    impl->si->uri = uri;
    if (uri) IInspectable_AddRef( uri );
    *out = (void **)&impl->lpVtbl_mr;
    return S_OK;
}
static HRESULT WINAPI mr_QI( void *iface, REFIID iid, void **out )
{
    struct media_resource *impl = mr_from_iface( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI mr_AddRef( void *iface )
{
    struct media_resource *impl = mr_from_iface( iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI mr_Release( void *iface )
{
    struct media_resource *impl = mr_from_iface( iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI mr_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &media_resource_type, c, i );
}
static HRESULT WINAPI mr_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Media.Core.MediaResource", 32, n ); }
static HRESULT WINAPI mr_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI mr_get_Name( void *iface, void **out )
{
    if (!out) return E_POINTER;
    return WindowsCreateString( L"", 0, (HSTRING *)out );
}
static HRESULT WINAPI mr_get_Uri( void *iface, void **out )
{
    struct media_resource *impl = mr_from_iface( iface );
    if (!out) return E_POINTER;
    *out = impl->uri;
    if (impl->uri) IInspectable_AddRef( impl->uri );
    return S_OK;
}
static HRESULT WINAPI mr_get_ReferenceProperties( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI mr2_get_CreateStreamingInfo( void *iface, void **out )
{
    struct media_resource *impl = mr_from_iface( iface );
    if (!out) return E_POINTER;
    winrt_obj_addref( &impl->si->core );
    *out = (void **)&impl->si->lpVtbl_si;
    return S_OK;
}
static HRESULT WINAPI mr2_CreateStreamingInfoFromDownloadRange( void *iface, INT64 start, INT64 end, void **out )
{
    return mr2_get_CreateStreamingInfo( iface, out );
}
static const void * const mr_vtbl[] =
{
    mr_QI, mr_AddRef, mr_Release, mr_GetIids, mr_GetRCN, mr_GetTL,
    mr_get_Name, mr_get_Uri, mr_get_ReferenceProperties,
};
static const void * const mr2_vtbl[] =
{
    mr_QI, mr_AddRef, mr_Release, mr_GetIids, mr_GetRCN, mr_GetTL,
    mr2_get_CreateStreamingInfo, mr2_CreateStreamingInfoFromDownloadRange,
};

struct media_download_range { INT64 start; INT64 end; };

static HRESULT WINAPI ms2_CreateMediaResource( void *iface, void *source, void *uri, void **out )
{
    struct media_source *impl = CONTAINING_RECORD( iface, struct media_source, lpVtbl_ms2 );
    return media_resource_create( uri ? uri : impl->uri, out );
}
static HRESULT WINAPI ms2_CreateMediaResourceFromDownloadRange( void *iface, void *source, void *stream,
        struct media_download_range range, void **out )
{
    struct media_source *impl = CONTAINING_RECORD( iface, struct media_source, lpVtbl_ms2 );
    return media_resource_create( impl->uri, out );
}
static HRESULT WINAPI ms2_add_OpenComplete( void *iface, void *handler, EventRegistrationToken *tok )
{
    if (tok) tok->value = 1;
    return S_OK;
}
static HRESULT WINAPI ms2_remove_OpenComplete( void *iface, EventRegistrationToken tok ) { return S_OK; }

static HRESULT WINAPI ms4_get_AdaptiveMediaSource( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI ms4_get_MediaStreamSource( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI ms4_get_MseStreamSource( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI ms4_get_Uri( void *iface, void **out )
{
    struct media_source *impl = CONTAINING_RECORD( iface, struct media_source, lpVtbl_ms4 );
    if (!out) return E_POINTER;
    *out = impl->uri;
    if (impl->uri) IInspectable_AddRef( impl->uri );
    return S_OK;
}
static HRESULT WINAPI ms4_OpenAsync( void *iface, void **out )
{
    return media_async_action_create( out );
}

static HRESULT WINAPI mspb_SwitchToAsync( void *iface, void *source, void **out )
{
    return media_async_action_create( out );
}
static HRESULT WINAPI mspb_GetSwitchPresentationMode( void *iface, INT32 *out )
{
    if (out) *out = 0; /* VideoPresentationMode_Immersive */
    return S_OK;
}

static HRESULT WINAPI mscl_Close( void *iface )
{
    struct media_source *impl = CONTAINING_RECORD( iface, struct media_source, lpVtbl_close );
    impl->state = 4; /* Closed */
    return S_OK;
}

static const void * const ms2_vtbl[] =
{
    ms2_QI, ms2_AddRef, ms2_Release, ms_GetIids, ms_GetRuntimeClassName, ms_GetTrustLevel,
    ms2_add_OpenOperationCompleted, ms2_remove_OpenOperationCompleted,   /* add/remove_Opened */
    ms2_get_CustomProperties, ms2_get_Duration, ms2_get_IsOpen,
    ms2_CreateMediaResource, ms2_CreateMediaResourceFromDownloadRange,
    ms2_add_OpenComplete, ms2_remove_OpenComplete,
    ms2_get_ExternalTimedTextSources, ms2_get_ExternalTimedMetadataTracks,
};
static const void * const ms3_vtbl[] =
{
    ms3_QI, ms3_AddRef, ms3_Release, ms_GetIids, ms_GetRuntimeClassName, ms_GetTrustLevel,
    ms3_add_StateChanged, ms3_remove_StateChanged, ms3_get_State, ms3_Reset,
};
static const void * const ms4_vtbl[] =
{
    ms4_QI, ms4_AddRef, ms4_Release, ms_GetIids, ms_GetRuntimeClassName, ms_GetTrustLevel,
    ms4_get_AdaptiveMediaSource, ms4_get_MediaStreamSource, ms4_get_MseStreamSource,
    ms4_get_Uri, ms4_OpenAsync,
};
static const void * const mspb_vtbl[] =
{
    mspb_QI, mspb_AddRef, mspb_Release, ms_GetIids, ms_GetRuntimeClassName, ms_GetTrustLevel,
    mspb_SwitchToAsync, mspb_GetSwitchPresentationMode,
};
static const void * const mscl_vtbl[] =
{
    mscl_QI, mscl_AddRef, mscl_Release, ms_GetIids, ms_GetRuntimeClassName, ms_GetTrustLevel,
    mscl_Close,
};

static HRESULT media_source_create( IInspectable *uri, void **out )
{
    struct media_source *impl;
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->lpVtbl_ms2 = ms2_vtbl;
    impl->lpVtbl_ms3 = ms3_vtbl;
    impl->lpVtbl_ms4 = ms4_vtbl;
    impl->lpVtbl_pb = mspb_vtbl;
    impl->lpVtbl_close = mscl_vtbl;
    winrt_obj_init_flat( &impl->core, &media_source_type, &impl->lpVtbl_ms2 );
    impl->core.tracker_face = media_ref_tracker_face;
    impl->state = 2; /* Opened */
    impl->uri = uri;
    if (impl->uri) IInspectable_AddRef( impl->uri );
    *out = &impl->lpVtbl_ms2;
    return S_OK;
}

struct media_source_factory
{
    const void *lpVtbl_factory;
    const void *lpVtbl_statics;
    const void *lpVtbl_statics2;
    struct winrt_obj core;
};
static struct media_source_factory media_source_factory_obj;

static HRESULT WINAPI ms_fac_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    return winrt_obj_qi( &media_source_factory_obj.core, iface, iid, out );
}
static ULONG WINAPI ms_fac_AddRef( void *iface ) { return winrt_obj_addref( &media_source_factory_obj.core ); }
static ULONG WINAPI ms_fac_Release( void *iface ) { return winrt_obj_release( &media_source_factory_obj.core ); }
static HRESULT WINAPI ms_fac_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &media_source_factory_type, c, i );
}
static HRESULT WINAPI ms_fac_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Media.Core.MediaSource";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI ms_fac_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI ms_fac_ActivateInstance( void *iface, IInspectable **out ) { if (out) *out = NULL; return E_NOTIMPL; }

static HRESULT WINAPI ms_st_CreateFromOne( void *iface, void *arg, void **out )
{
    return media_source_create( NULL, out );
}
static HRESULT WINAPI ms_st_CreateFromStream( void *iface, void *stream, HSTRING content_type, void **out )
{
    return media_source_create( NULL, out );
}
static HRESULT WINAPI ms_st_CreateFromUri( void *iface, IInspectable *uri, void **out )
{
    return media_source_create( uri, out );
}

static const void * const ms_fac_vtbl[] =
{
    ms_fac_QI, ms_fac_AddRef, ms_fac_Release,
    ms_fac_GetIids, ms_fac_GetRuntimeClassName, ms_fac_GetTrustLevel,
    ms_fac_ActivateInstance,
};
static const void * const ms_st_vtbl[] =
{
    ms_fac_QI, ms_fac_AddRef, ms_fac_Release,
    ms_fac_GetIids, ms_fac_GetRuntimeClassName, ms_fac_GetTrustLevel,
    ms_st_CreateFromOne,    /* 6: CreateFromAdaptiveMediaSource */
    ms_st_CreateFromOne,    /* 7: CreateFromMediaStreamSource */
    ms_st_CreateFromOne,    /* 8: CreateFromMseStreamSource */
    ms_st_CreateFromOne,    /* 9: CreateFromIMediaSource */
    ms_st_CreateFromOne,    /* 10: CreateFromStorageFile */
    ms_st_CreateFromStream, /* 11: CreateFromStream */
    ms_st_CreateFromStream, /* 12: CreateFromStreamReference */
    ms_st_CreateFromUri,    /* 13: CreateFromUri */
};
static const void * const ms_st2_vtbl[] =
{
    ms_fac_QI, ms_fac_AddRef, ms_fac_Release,
    ms_fac_GetIids, ms_fac_GetRuntimeClassName, ms_fac_GetTrustLevel,
    ms_st_CreateFromOne,    /* 6: CreateFromMediaBinder */
};
static struct media_source_factory media_source_factory_obj = { ms_fac_vtbl, ms_st_vtbl, ms_st2_vtbl };

/* Windows.Media.Playback.MediaPlaybackList */
static const GUID IID_IMediaPlaybackSource = {0xef9dc2bc, 0x9317, 0x4696, {0xb0, 0x51, 0x2b, 0xad, 0x64, 0x31, 0x77, 0xb5}};
static HRESULT media_playback_item_create( void **out );
static const GUID IID_IMediaPlaybackList = {0x7f77ee9c, 0xdc42, 0x4e26, {0xa9, 0x8d, 0x78, 0x50, 0xdf, 0x8e, 0xc9, 0x25}};
static const GUID IID_IMediaPlaybackList2 = {0x7703134a, 0xe9a7, 0x47c3, {0x86, 0x2c, 0xc6, 0x56, 0xd3, 0x06, 0x83, 0xd4}};
static const GUID IID_IMediaPlaybackList3 = {0x3f79221d, 0x8854, 0x4a56, {0x9a, 0x3f, 0xfb, 0x57, 0x57, 0x77, 0x44, 0x27}};
static const GUID IID_IObservableVector_MediaPlaybackItem = {0xfabf4843, 0x39eb, 0x5c3d, {0xa1, 0x2b, 0xfc, 0xa1, 0x89, 0xb4, 0x6e, 0x8e}};
static const GUID IID_IVector_MediaPlaybackItem = {0xe1504f46, 0xc4a6, 0x5a29, {0x8f, 0xc9, 0xa9, 0x34, 0xd1, 0x2d, 0x72, 0x42}};
static const GUID IID_IVectorView_MediaPlaybackItem = {0xb6a4c9fe, 0xc73d, 0x5eba, {0xb5, 0xab, 0x6f, 0x8d, 0xea, 0xca, 0x30, 0xb9}};
static const GUID IID_IIterable_MediaPlaybackItem = {0x8b8ab4a4, 0x0253, 0x56e9, {0xa2, 0x32, 0x94, 0xe3, 0x35, 0xae, 0xfa, 0x8f}};

struct mpl_items_vec
{
    const void * const *vtbl_ov;
    const void * const *vtbl_v;
    const void * const *vtbl_it;
    const void * const *vtbl_vv;
    struct winrt_obj core;
    void **items;
    UINT32 count;
    UINT32 cap;
};

static const void * const mpl_ov_vtbl[];
static const void * const mpl_v_vtbl[];
static const void * const mpl_it_vtbl[];
static const void * const mpl_vv_vtbl[];

static void WINAPI mpl_items_vec_destroy( struct winrt_obj *obj )
{
    struct mpl_items_vec *impl = CONTAINING_RECORD( obj, struct mpl_items_vec, core );
    UINT32 i;

    for (i = 0; i < impl->count; i++)
        if (impl->items[i]) IUnknown_Release( (IUnknown *)impl->items[i] );
    free( impl->items );
    free( impl );
}

static struct mpl_items_vec *mpl_vec_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == mpl_ov_vtbl) return CONTAINING_RECORD( iface, struct mpl_items_vec, vtbl_ov );
    if (vt == mpl_v_vtbl) return CONTAINING_RECORD( iface, struct mpl_items_vec, vtbl_v );
    if (vt == mpl_vv_vtbl) return CONTAINING_RECORD( iface, struct mpl_items_vec, vtbl_vv );
    return CONTAINING_RECORD( iface, struct mpl_items_vec, vtbl_it );
}

static HRESULT WINAPI mpl_vec_QI( void *iface, REFIID iid, void **out )
{
    struct mpl_items_vec *impl = mpl_vec_from_iface( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI mpl_vec_AddRef( void *iface )
{
    struct mpl_items_vec *impl = mpl_vec_from_iface( iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI mpl_vec_Release( void *iface )
{
    struct mpl_items_vec *impl = mpl_vec_from_iface( iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI mpl_vec_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &mpl_items_vec_type, c, i );
}
static HRESULT WINAPI mpl_vec_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Foundation.Collections.IObservableVector`1<Windows.Media.Playback.MediaPlaybackItem>", 92, n ); }
static HRESULT WINAPI mpl_vec_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI mpl_ov_add_VectorChanged( void *iface, void *h, EventRegistrationToken *tok ) { if (tok) tok->value = 1; return S_OK; }
static HRESULT WINAPI mpl_ov_remove_VectorChanged( void *iface, EventRegistrationToken tok ) { return S_OK; }
static HRESULT WINAPI mpl_v_GetAt( void *iface, UINT32 idx, void **out )
{
    struct mpl_items_vec *impl = mpl_vec_from_iface( iface );
    TRACE( "enter\n" );
    if (!out) return E_POINTER;
    if (idx >= impl->count) { *out = NULL; return E_BOUNDS; }
    *out = impl->items[idx];
    if (*out) IUnknown_AddRef( (IUnknown *)*out );
    return S_OK;
}
static HRESULT WINAPI mpl_v_get_Size( void *iface, UINT32 *sz )
{ TRACE( "enter\n" );
    if (!sz) return E_POINTER;
    *sz = mpl_vec_from_iface( iface )->count;
    return S_OK;
}
static HRESULT WINAPI mpl_v_GetView( void *iface, void **view ) { TRACE( "enter\n" ); return mpl_vec_QI( iface, &IID_IVectorView_MediaPlaybackItem, view ); }
static HRESULT WINAPI mpl_v_IndexOf( void *iface, void *val, UINT32 *idx, boolean *found )
{
    struct mpl_items_vec *impl = mpl_vec_from_iface( iface );
    UINT32 i;
    TRACE( "enter\n" );
    if (idx) *idx = 0;
    if (found) *found = FALSE;
    for (i = 0; i < impl->count; i++)
        if (impl->items[i] == val) { if (idx) *idx = i; if (found) *found = TRUE; break; }
    return S_OK;
}
static HRESULT WINAPI mpl_v_SetAt( void *iface, UINT32 idx, void *val )
{
    struct mpl_items_vec *impl = mpl_vec_from_iface( iface );
    if (idx >= impl->count) return E_BOUNDS;
    if (impl->items[idx]) IUnknown_Release( (IUnknown *)impl->items[idx] );
    impl->items[idx] = val;
    if (val) IUnknown_AddRef( (IUnknown *)val );
    return S_OK;
}
static HRESULT WINAPI mpl_v_InsertAt( void *iface, UINT32 idx, void *val ) { return S_OK; }
static HRESULT WINAPI mpl_v_RemoveAt( void *iface, UINT32 idx ) { return S_OK; }
static HRESULT WINAPI mpl_v_Append( void *iface, void *val )
{
    struct mpl_items_vec *impl = mpl_vec_from_iface( iface );
    if (impl->count >= impl->cap)
    {
        UINT32 ncap = impl->cap ? impl->cap * 2 : 8;
        void **p = realloc( impl->items, ncap * sizeof(*p) );
        if (!p) return E_OUTOFMEMORY;
        impl->items = p;
        impl->cap = ncap;
    }
    impl->items[impl->count++] = val;
    if (val) IUnknown_AddRef( (IUnknown *)val );
    return S_OK;
}
static HRESULT WINAPI mpl_v_RemoveAtEnd( void *iface )
{
    struct mpl_items_vec *impl = mpl_vec_from_iface( iface );
    if (!impl->count) return E_BOUNDS;
    impl->count--;
    if (impl->items[impl->count]) IUnknown_Release( (IUnknown *)impl->items[impl->count] );
    return S_OK;
}
static HRESULT WINAPI mpl_v_Clear( void *iface )
{
    struct mpl_items_vec *impl = mpl_vec_from_iface( iface );
    UINT32 i;
    for (i = 0; i < impl->count; i++)
        if (impl->items[i]) IUnknown_Release( (IUnknown *)impl->items[i] );
    impl->count = 0;
    return S_OK;
}
static HRESULT WINAPI mpl_v_GetMany( void *iface, UINT32 start, UINT32 cap, void **items, UINT32 *actual )
{
    struct mpl_items_vec *impl = mpl_vec_from_iface( iface );
    UINT32 i = 0;
    if (!actual) return E_POINTER;
    while (i < cap && start + i < impl->count)
    {
        items[i] = impl->items[start + i];
        if (items[i]) IUnknown_AddRef( (IUnknown *)items[i] );
        i++;
    }
    *actual = i;
    return S_OK;
}
static HRESULT WINAPI mpl_v_ReplaceAll( void *iface, UINT32 count, void **items )
{
    UINT32 i;
    mpl_v_Clear( iface );
    for (i = 0; i < count; i++) mpl_v_Append( iface, items[i] );
    return S_OK;
}
/* IIterator<MediaPlaybackItem> walking an mpl_items_vec. CoreRT's MoveNext state
 * machine calls First() and then walks get_HasCurrent/get_Current/MoveNext; a
 * NotImplemented First() surfaces as an unhandled NotImplementedException (failfast
 * 0x1001 in SharedLibrary.dll's IEnumerator.MoveNext). */
struct mpl_iterator
{
    const void *const *vtbl;
    struct mpl_items_vec *vec;        /* ref-owned */
    UINT32 pos;
    struct winrt_obj core;
};
static const void * const mpl_iter_vtbl[];
static const void * const mpl_it_vtbl[];

static void WINAPI mpl_iterator_destroy( struct winrt_obj *obj )
{
    struct mpl_iterator *impl = CONTAINING_RECORD( obj, struct mpl_iterator, core );

    winrt_obj_release( &impl->vec->core );
    free( impl );
}

static struct mpl_iterator *mpl_iter_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == mpl_iter_vtbl) return CONTAINING_RECORD( iface, struct mpl_iterator, vtbl );
    return NULL;
}

static const GUID IID_IIterator_MediaPlaybackItem =
    { 0xab074059, 0x8c08, 0x53e7, {0x96, 0x54, 0x02, 0xd2, 0x59, 0x8f, 0xff, 0x55} };

static HRESULT WINAPI mpl_iter_QI( void *iface, REFIID iid, void **out )
{
    struct mpl_iterator *impl = mpl_iter_from_iface( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI mpl_iter_AddRef( void *iface )
{
    struct mpl_iterator *impl = mpl_iter_from_iface( iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI mpl_iter_Release( void *iface )
{
    struct mpl_iterator *impl = mpl_iter_from_iface( iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI mpl_iter_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &mpl_iterator_type, c, i );
}
static HRESULT WINAPI mpl_iter_GetRCN( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IIterator`1<Windows.Media.Playback.MediaPlaybackItem>", 89, n );
}
static HRESULT WINAPI mpl_iter_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI mpl_iter_get_Current( void *iface, void **out )
{
    struct mpl_iterator *impl = mpl_iter_from_iface( iface );
    TRACE( "iface %p, pos %u/%u.\n", iface, impl->pos, impl->vec->count );
    if (!out) return E_POINTER;
    if (impl->pos >= impl->vec->count) return E_BOUNDS;
    *out = impl->vec->items[impl->pos];
    if (*out) IUnknown_AddRef( (IUnknown *)*out );
    return S_OK;
}
static HRESULT WINAPI mpl_iter_get_HasCurrent( void *iface, boolean *out )
{
    struct mpl_iterator *impl = mpl_iter_from_iface( iface );
    TRACE( "iface %p, pos %u/%u.\n", iface, impl->pos, impl->vec->count );
    if (!out) return E_POINTER;
    *out = impl->pos < impl->vec->count ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI mpl_iter_MoveNext( void *iface, boolean *out )
{
    struct mpl_iterator *impl = mpl_iter_from_iface( iface );
    TRACE( "iface %p, pos %u/%u.\n", iface, impl->pos, impl->vec->count );
    if (!out) return E_POINTER;
    if (impl->pos < impl->vec->count) impl->pos++;
    *out = impl->pos < impl->vec->count ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI mpl_iter_GetMany( void *iface, UINT32 cap, void **items, UINT32 *actual )
{
    struct mpl_iterator *impl = mpl_iter_from_iface( iface );
    UINT32 i = 0;
    TRACE( "iface %p, cap %u, pos %u/%u.\n", iface, cap, impl->pos, impl->vec->count );
    if (!actual) return E_POINTER;
    while (i < cap && impl->pos < impl->vec->count)
    {
        items[i] = impl->vec->items[impl->pos++];
        if (items[i]) IUnknown_AddRef( (IUnknown *)items[i] );
        i++;
    }
    *actual = i;
    return S_OK;
}
static const void * const mpl_iter_vtbl[] =
{
    mpl_iter_QI, mpl_iter_AddRef, mpl_iter_Release,
    mpl_iter_GetIids, mpl_iter_GetRCN, mpl_iter_GetTL,
    mpl_iter_get_Current, mpl_iter_get_HasCurrent, mpl_iter_MoveNext, mpl_iter_GetMany,
};

static HRESULT WINAPI mpl_it_First( void *iface, void **out )
{
    struct mpl_items_vec *vec = mpl_vec_from_iface( iface );
    struct mpl_iterator *iter;
    TRACE( "iface %p, count %u.\n", iface, vec->count );
    if (!out) return E_POINTER;
    if (!(iter = calloc( 1, sizeof(*iter) ))) return E_OUTOFMEMORY;
    iter->vtbl = mpl_iter_vtbl;
    iter->vec = vec;
    winrt_obj_addref( &vec->core );
    iter->pos = 0;
    winrt_obj_init_flat( &iter->core, &mpl_iterator_type, &iter->vtbl );
    iter->core.tracker_face = media_ref_tracker_face;
    *out = &iter->vtbl;
    return S_OK;
}

static const void * const mpl_ov_vtbl[] =
{
    mpl_vec_QI, mpl_vec_AddRef, mpl_vec_Release, mpl_vec_GetIids, mpl_vec_GetRCN, mpl_vec_GetTL,
    mpl_ov_add_VectorChanged, mpl_ov_remove_VectorChanged,
};
static const void * const mpl_v_vtbl[] =
{
    mpl_vec_QI, mpl_vec_AddRef, mpl_vec_Release, mpl_vec_GetIids, mpl_vec_GetRCN, mpl_vec_GetTL,
    mpl_v_GetAt, mpl_v_get_Size, mpl_v_GetView, mpl_v_IndexOf, mpl_v_SetAt, mpl_v_InsertAt,
    mpl_v_RemoveAt, mpl_v_Append, mpl_v_RemoveAtEnd, mpl_v_Clear, mpl_v_GetMany, mpl_v_ReplaceAll,
};
static const void * const mpl_it_vtbl[] =
{
    mpl_vec_QI, mpl_vec_AddRef, mpl_vec_Release, mpl_vec_GetIids, mpl_vec_GetRCN, mpl_vec_GetTL,
    mpl_it_First,
};
static const void * const mpl_vv_vtbl[] =
{
    mpl_vec_QI, mpl_vec_AddRef, mpl_vec_Release, mpl_vec_GetIids, mpl_vec_GetRCN, mpl_vec_GetTL,
    mpl_v_GetAt, mpl_v_get_Size, mpl_v_IndexOf, mpl_v_GetMany,
};

struct media_playback_list
{
    const void * const *vtbl1;
    const void * const *vtbl2;
    const void * const *vtbl3;
    const void * const *vtbl_src;
    struct winrt_obj core;
    struct mpl_items_vec *items;
    boolean auto_repeat;
    boolean shuffle;
    boolean auto_play;
    UINT32 max_keep_open;
    INT64 max_prefetch;
    void *starting_item;
    UINT32 current_index;
};

static const void * const mpl1_vtbl[];
static const void * const mpl2_vtbl[];
static const void * const mpl3_vtbl[];
static const void * const mpl_src_vtbl[];

static struct media_playback_list *mpl_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == mpl1_vtbl) return CONTAINING_RECORD( iface, struct media_playback_list, vtbl1 );
    if (vt == mpl2_vtbl) return CONTAINING_RECORD( iface, struct media_playback_list, vtbl2 );
    if (vt == mpl3_vtbl) return CONTAINING_RECORD( iface, struct media_playback_list, vtbl3 );
    return CONTAINING_RECORD( iface, struct media_playback_list, vtbl_src );
}

static void WINAPI media_playback_list_destroy( struct winrt_obj *obj )
{
    struct media_playback_list *impl = CONTAINING_RECORD( obj, struct media_playback_list, core );

    if (impl->items) winrt_obj_release( &impl->items->core );
    if (impl->starting_item) IUnknown_Release( (IUnknown *)impl->starting_item );
    free( impl );
}

static HRESULT WINAPI mpl_QI( void *iface, REFIID iid, void **out )
{
    struct media_playback_list *impl = mpl_from_iface( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI mpl_AddRef( void *iface )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI mpl_Release( void *iface )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI mpl_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &media_playback_list_type, c, i );
}
static HRESULT WINAPI mpl_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Media.Playback.MediaPlaybackList", 40, n ); }
static HRESULT WINAPI mpl_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI mpl_add_ev( void *iface, void *h, EventRegistrationToken *t ) {if (t) t->value = 1; return S_OK; }
static HRESULT WINAPI mpl_rem_ev( void *iface, EventRegistrationToken t ) {return S_OK; }
static HRESULT WINAPI mpl_get_Items( void *iface, void **out )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    TRACE( "iface %p, out %p.\n", iface, out );
    if (!out) return E_POINTER;
    *out = &impl->items->vtbl_ov;
    winrt_obj_addref( &impl->items->core );
    return S_OK;
}
static HRESULT WINAPI mpl_get_AutoRepeat( void *iface, boolean *v ) { TRACE( "enter\n" );if (v) *v = mpl_from_iface( iface )->auto_repeat; return S_OK; }
static HRESULT WINAPI mpl_put_AutoRepeat( void *iface, boolean v ) {mpl_from_iface( iface )->auto_repeat = v; return S_OK; }
static HRESULT WINAPI mpl_get_Shuffle( void *iface, boolean *v ) {if (v) *v = mpl_from_iface( iface )->shuffle; return S_OK; }
static HRESULT WINAPI mpl_put_Shuffle( void *iface, boolean v ) {mpl_from_iface( iface )->shuffle = v; return S_OK; }
static void *mpl_item_at( struct media_playback_list *impl, UINT32 idx )
{
    if (!impl->items || idx >= impl->items->count) return NULL;
    if (impl->items->items[idx]) IUnknown_AddRef( (IUnknown *)impl->items->items[idx] );
    return impl->items->items[idx];
}

static HRESULT WINAPI mpl_get_CurrentItem( void *iface, void **v )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    TRACE( "enter\n" );
    if (!v) return E_POINTER;
    if (impl->items && !impl->items->count)
    {
        /* On Windows a fresh list carries a synthesised empty item. */
        void *item;
        if (FAILED( media_playback_item_create( &item ) )) return E_OUTOFMEMORY;
        mpl_v_Append( &impl->items->vtbl_v, item );
        IUnknown_Release( (IUnknown *)item );
    }
    *v = mpl_item_at( impl, impl->current_index );
    TRACE( "returning item %p\n", *v );
    return S_OK;
}
static HRESULT WINAPI mpl_get_CurrentItemIndex( void *iface, UINT32 *v )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    if (v) *v = impl->items && impl->items->count ? impl->current_index : 0xffffffff;
    return S_OK;
}
static HRESULT WINAPI mpl_MoveNext( void *iface, void **v )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    if (impl->items && impl->current_index + 1 < impl->items->count) impl->current_index++;
    if (v) *v = mpl_item_at( impl, impl->current_index );
    return S_OK;
}
static HRESULT WINAPI mpl_MovePrevious( void *iface, void **v )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    if (impl->current_index) impl->current_index--;
    if (v) *v = mpl_item_at( impl, impl->current_index );
    return S_OK;
}
static HRESULT WINAPI mpl_MoveTo( void *iface, UINT32 idx, void **v )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    if (impl->items && idx < impl->items->count) impl->current_index = idx;
    if (v) *v = mpl_item_at( impl, impl->current_index );
    return S_OK;
}
static HRESULT WINAPI mpl_put_CurrentItem( void *iface, void *val )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    if (impl->items)
    {
        UINT32 i;
        for (i = 0; i < impl->items->count; i++)
            if (impl->items->items[i] == val) { impl->current_index = i; return S_OK; }
        mpl_v_Append( &impl->items->vtbl_v, val );
        impl->current_index = impl->items->count - 1;
    }
    return S_OK;
}
static HRESULT WINAPI mpl_put_CurrentItemIndex( void *iface, UINT32 v )
{
    mpl_from_iface( iface )->current_index = v;
    return S_OK;
}

/* IMediaPlaybackList derives from IVector<MediaPlaybackItem*>: forward the
 * IVector slots (GetAt..ReplaceAll, after MoveTo) to the backing items vector. */
static HRESULT WINAPI mpl_GetAt( void *iface, UINT32 idx, void **out )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    return mpl_v_GetAt( &impl->items->vtbl_v, idx, out );
}
static HRESULT WINAPI mpl_GetView( void *iface, void **view )
{
    void *ov;
    HRESULT hr;
    if (FAILED( hr = mpl_get_Items( iface, &ov ) )) return hr;
    hr = mpl_vec_QI( ov, &IID_IVectorView_MediaPlaybackItem, view );
    mpl_vec_Release( ov );
    return hr;
}
static HRESULT WINAPI mpl_GetSize( void *iface, UINT32 *sz )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    return mpl_v_get_Size( &impl->items->vtbl_v, sz );
}
static HRESULT WINAPI mpl_IndexOf( void *iface, void *val, UINT32 *idx, boolean *found )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    return mpl_v_IndexOf( &impl->items->vtbl_v, val, idx, found );
}
static HRESULT WINAPI mpl_SetAt( void *iface, UINT32 idx, void *val )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    return mpl_v_SetAt( &impl->items->vtbl_v, idx, val );
}
static HRESULT WINAPI mpl_InsertAt( void *iface, UINT32 idx, void *val )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    return mpl_v_InsertAt( &impl->items->vtbl_v, idx, val );
}
static HRESULT WINAPI mpl_RemoveAt( void *iface, UINT32 idx )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    return mpl_v_RemoveAt( &impl->items->vtbl_v, idx );
}
static HRESULT WINAPI mpl_Append( void *iface, void *val )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    return mpl_v_Append( &impl->items->vtbl_v, val );
}
static HRESULT WINAPI mpl_RemoveAtEnd( void *iface )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    return mpl_v_RemoveAtEnd( &impl->items->vtbl_v );
}
static HRESULT WINAPI mpl_Clear( void *iface )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    return mpl_v_Clear( &impl->items->vtbl_v );
}
static HRESULT WINAPI mpl_GetMany( void *iface, UINT32 start, UINT32 cap, void **items, UINT32 *actual )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    return mpl_v_GetMany( &impl->items->vtbl_v, start, cap, items, actual );
}
static HRESULT WINAPI mpl_ReplaceAll( void *iface, UINT32 count, void **items )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    return mpl_v_ReplaceAll( &impl->items->vtbl_v, count, items );
}

/* Windows.Foundation.TimeSpan boxed face (MaxKeepOpen / MaxPrefetch). */
static const GUID IID_ITimeSpan =
    { 0x604d0c4c, 0x91de, 0x5c2a, {0x93, 0x5f, 0x36, 0x2f, 0x13, 0xea, 0xf8, 0x00} };
struct mpl_timespan
{
    const void *const *vtbl;
    struct winrt_obj core;
    INT64 duration;
};
static void WINAPI mpl_timespan_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct mpl_timespan, core ) );
}
static HRESULT WINAPI ts_QI( void *iface, REFIID iid, void **out )
{
    struct mpl_timespan *impl = CONTAINING_RECORD( iface, struct mpl_timespan, vtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI ts_AddRef( void *iface )
{
    struct mpl_timespan *impl = CONTAINING_RECORD( iface, struct mpl_timespan, vtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI ts_Release( void *iface )
{
    struct mpl_timespan *impl = CONTAINING_RECORD( iface, struct mpl_timespan, vtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI ts_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &mpl_timespan_type, c, i );
}
static HRESULT WINAPI ts_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Foundation.TimeSpan", 28, n ); }
static HRESULT WINAPI ts_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI ts_get_Duration( void *iface, INT64 *v ) { if (v) *v = CONTAINING_RECORD( iface, struct mpl_timespan, vtbl )->duration; return S_OK; }
static const void * const ts_vtbl[] =
{
    ts_QI, ts_AddRef, ts_Release, ts_GetIids, ts_GetRCN, ts_GetTL, ts_get_Duration,
};
static HRESULT mpl_timespan_create( INT64 duration, void **out )
{
    struct mpl_timespan *impl;
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl = ts_vtbl;
    winrt_obj_init_flat( &impl->core, &mpl_timespan_type, &impl->vtbl );
    impl->core.tracker_face = media_ref_tracker_face;
    impl->duration = duration;
    *out = (void **)&impl->vtbl;
    return S_OK;
}

static HRESULT WINAPI mpl2_get_MaxKeepOpen( void *iface, void **v ) {return mpl_timespan_create( 0, v ); }
static HRESULT WINAPI mpl2_put_MaxKeepOpen( void *iface, void *v ) {return S_OK; }
static HRESULT WINAPI mpl2_get_MaxPrefetch( void *iface, void **v ) {return mpl_timespan_create( 0, v ); }
static HRESULT WINAPI mpl2_put_MaxPrefetch( void *iface, void *v ) {return S_OK; }
static HRESULT WINAPI mpl2_get_StartingItem( void *iface, void **v )
{
    struct media_playback_list *impl = mpl_from_iface( iface );
    if (!v) return E_POINTER;
    *v = impl->starting_item ? impl->starting_item : mpl_item_at( impl, impl->current_index );
    if (*v) IUnknown_AddRef( (IUnknown *)*v );
    return S_OK;
}
static HRESULT WINAPI mpl2_put_StartingItem( void *iface, void *v ) {return S_OK; }
static HRESULT WINAPI mpl2_get_ShuffledItems( void *iface, void **v ) {return mpl_get_Items( iface, v ); }
static HRESULT WINAPI mpl2_SetShuffledItems( void *iface, void *v ) {return S_OK; }

static HRESULT WINAPI mpl3_get_AutoPlay( void *iface, boolean *v ) {if (v) *v = mpl_from_iface( iface )->auto_play; return S_OK; }
static HRESULT WINAPI mpl3_put_AutoPlay( void *iface, boolean v ) {mpl_from_iface( iface )->auto_play = v; return S_OK; }

static HRESULT WINAPI mpl_src_SwitchToAsync( void *iface, void *source, void **out )
{
    return media_async_action_create( out );
}
static HRESULT WINAPI mpl_src_GetSwitchPresentationMode( void *iface, INT32 *out )
{
    if (out) *out = 0;
    return S_OK;
}

/* IMediaPlaybackList (windows.media.playback.idl):
 * add/remove ItemFailed, CurrentItemChanged, ItemOpened, then get_Items,
 * AutoRepeatEnabled, ShuffleEnabled, CurrentItem, CurrentItemIndex,
 * MoveNext, MovePrevious, MoveTo. */
static const void * const mpl1_vtbl[] =
{
    mpl_QI, mpl_AddRef, mpl_Release, mpl_GetIids, mpl_GetRCN, mpl_GetTL,
    mpl_add_ev, mpl_rem_ev,             /* ItemFailed */
    mpl_add_ev, mpl_rem_ev,             /* CurrentItemChanged */
    mpl_add_ev, mpl_rem_ev,             /* ItemOpened */
    mpl_get_Items,
    mpl_get_AutoRepeat, mpl_put_AutoRepeat,
    mpl_get_Shuffle, mpl_put_Shuffle,
    mpl_get_CurrentItem, mpl_get_CurrentItemIndex,
    mpl_MoveNext, mpl_MovePrevious, mpl_MoveTo,
};

/* CoreRT projects {11d3b13a} (IReferenceTracker on its runtime, IApplicationDataContainerMethods
 * by name) with an IUnknown-only prologue: slot 3 = GetContainer, slot 4 = CreateContainer;
 * the remaining slots are read past their args, so keep them arg-tolerant. */
static const void * const reference_tracker_vtbl[] =
{
    tracker_QI, tracker_AddRef, tracker_Release,
    tracker_GetIids, tracker_IncrementExternalCount,
    tracker_DecrementExternalCount, tracker_SetExternalCount,
    tracker_GetWeakReferenceCount, tracker_IsObjectStatic, tracker_IsSameContext,
    tracker_UpdatePointer, tracker_GetRCN, tracker_GetTL,
    mpl_get_AutoRepeat, mpl_put_AutoRepeat, mpl_get_Shuffle, mpl_put_Shuffle,
    mpl_get_CurrentItem, mpl_put_CurrentItem, mpl_get_CurrentItemIndex, mpl_put_CurrentItemIndex,
    mpl_MoveNext, mpl_MovePrevious, mpl_MoveTo, mpl_GetAt, mpl_GetView, mpl_GetSize,
    mpl_IndexOf, mpl_SetAt, mpl_InsertAt, mpl_RemoveAt, mpl_Append, mpl_RemoveAtEnd,
    mpl_Clear, mpl_GetMany, mpl_ReplaceAll,
};
static struct reference_tracker reference_tracker = { (const void **)reference_tracker_vtbl };
static const void * const mpl2_vtbl[] =
{
    mpl_QI, mpl_AddRef, mpl_Release, mpl_GetIids, mpl_GetRCN, mpl_GetTL,
    mpl2_get_MaxPrefetch, mpl2_put_MaxPrefetch,
    mpl2_get_StartingItem, mpl2_put_StartingItem,
    mpl2_get_ShuffledItems, mpl2_SetShuffledItems,
};
static const void * const mpl3_vtbl[] =
{
    mpl_QI, mpl_AddRef, mpl_Release, mpl_GetIids, mpl_GetRCN, mpl_GetTL,
    mpl2_get_MaxKeepOpen, mpl2_put_MaxKeepOpen,
    mpl3_get_AutoPlay, mpl3_put_AutoPlay,
};
static const void * const mpl_src_vtbl[] =
{
    mpl_QI, mpl_AddRef, mpl_Release, mpl_GetIids, mpl_GetRCN, mpl_GetTL,
    mpl_src_SwitchToAsync, mpl_src_GetSwitchPresentationMode,
};

/* Windows.Media.Playback.MediaPlaybackItem. A fresh MediaPlaybackList has a
 * synthesised empty CurrentItem on Windows; apps gate on CurrentItem != NULL. */
static const GUID IID_IMediaPlaybackItem = {0x047097d2, 0xe4af, 0x48ab, {0xb2, 0x83, 0x69, 0x29, 0xe6, 0x74, 0xec, 0xe2}};
static const GUID IID_IMediaPlaybackItem2 = {0x77206f1f, 0xc34f, 0x494f, {0x80, 0x77, 0x2b, 0xad, 0x9f, 0xf4, 0xec, 0xf1}};

struct media_playback_item
{
    const void * const *vtbl1;
    const void * const *vtbl2;
    struct winrt_obj core;
    void *source;
};

static const void * const mpi1_vtbl[];
static const void * const mpi2_vtbl[];

static void WINAPI media_playback_item_destroy( struct winrt_obj *obj )
{
    struct media_playback_item *impl = CONTAINING_RECORD( obj, struct media_playback_item, core );

    if (impl->source) IUnknown_Release( (IUnknown *)impl->source );
    free( impl );
}

static struct media_playback_item *mpi_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == mpi1_vtbl) return CONTAINING_RECORD( iface, struct media_playback_item, vtbl1 );
    return CONTAINING_RECORD( iface, struct media_playback_item, vtbl2 );
}

static HRESULT WINAPI mpi_QI( void *iface, REFIID iid, void **out )
{
    struct media_playback_item *impl = mpi_from_iface( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI mpi_AddRef( void *iface )
{
    struct media_playback_item *impl = mpi_from_iface( iface );

    TRACE( "iface %p\n", iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI mpi_Release( void *iface )
{
    struct media_playback_item *impl = mpi_from_iface( iface );

    TRACE( "iface %p\n", iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI mpi_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &media_playback_item_type, c, i );
}
static HRESULT WINAPI mpi_GetRCN( void *iface, HSTRING *n ) {return WindowsCreateString( L"Windows.Media.Playback.MediaPlaybackItem", 40, n ); }
static HRESULT WINAPI mpi_GetTL( void *iface, TrustLevel *l ) {if (l) *l = BaseTrust; return S_OK; }

static HRESULT mpi_vector_create( const WCHAR *rcn, void **out );

static HRESULT WINAPI mpi_get_AudioSourceList( void *iface, void **out )
{ TRACE( "enter\n" );
    return mpi_vector_create( L"Windows.Foundation.Collections.IObservableVector`1<Windows.Media.Playback.AudioPlaybackItem>", out );
}
static HRESULT WINAPI mpi_get_MediaSource( void *iface, void **out )
{ TRACE( "enter\n" );
    return media_source_create( NULL, out );
}
/* Generic single-vtable IInspectable stub for the satellite playback classes. */
struct mpi_stub
{
    const void * const *vtbl;
    struct winrt_obj core;
    const WCHAR *rcn;
};
static void WINAPI mpi_stub_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct mpi_stub, core ) );
}
static HRESULT WINAPI stub_QI( void *iface, REFIID iid, void **out )
{
    struct mpi_stub *impl = CONTAINING_RECORD( iface, struct mpi_stub, vtbl );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI stub_AddRef( void *iface )
{
    struct mpi_stub *impl = CONTAINING_RECORD( iface, struct mpi_stub, vtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI stub_Release( void *iface )
{
    struct mpi_stub *impl = CONTAINING_RECORD( iface, struct mpi_stub, vtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI stub_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &mpi_stub_type, c, i );
}
static HRESULT WINAPI stub_GetRCN( void *iface, HSTRING *n )
{
    struct mpi_stub *impl = CONTAINING_RECORD( iface, struct mpi_stub, vtbl );
    return WindowsCreateString( impl->rcn, (UINT32)wcslen( impl->rcn ), n );
}
static HRESULT WINAPI stub_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI stub_get_HSTRING( void *iface, HSTRING *v ) {if (v) return WindowsCreateString( L"", 0, v ); return S_OK; }
static HRESULT WINAPI stub_put_HSTRING( void *iface, HSTRING v ) {if (v) WindowsDeleteString( v ); return S_OK; }
static HRESULT WINAPI stub_nop( void *iface, void *v ) {(void)v; return S_OK; }
static const void * const stub_display_vtbl[] =
{
    stub_QI, stub_AddRef, stub_Release, stub_GetIids, stub_GetRCN, stub_GetTL,
    stub_get_HSTRING, stub_put_HSTRING,  /* Rating */
    stub_get_HSTRING, stub_put_HSTRING,  /* Title */
    stub_nop,                            /* AddProperty */
};
static const void * const stub_display_vtbl[];
static HRESULT mpi_stub_create( const void * const *vtbl, const WCHAR *rcn, void **out );
static HRESULT WINAPI stub_src_get_AppMediaProperties( void *iface, void **out )
{
    return mpi_stub_create( stub_display_vtbl, L"Windows.Media.Playback.AppMediaProperties", out );
}
static const void * const stub_source_vtbl[] =
{
    stub_QI, stub_AddRef, stub_Release, stub_GetIids, stub_GetRCN, stub_GetTL,
    stub_nop, stub_nop,                            /* SwitchToAsync, GetSwitchPresentationMode */
    stub_src_get_AppMediaProperties,               /* get_AppMediaProperties */
    stub_nop, stub_nop,                            /* add/remove_AppMediaPropertiesChanged */
};
static HRESULT mpi_stub_create( const void * const *vtbl, const WCHAR *rcn, void **out )
{
    struct mpi_stub *impl;
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl = vtbl;
    winrt_obj_init_flat( &impl->core, &mpi_stub_type, &impl->vtbl );
    impl->core.tracker_face = media_ref_tracker_face;
    impl->rcn = rcn;
    *out = &impl->vtbl;
    return S_OK;
}

static HRESULT WINAPI mpi_GetDisplayProperties( void *iface, void **out )
{
    struct media_playback_item *impl = mpi_from_iface( iface );
    TRACE( "enter\n" );
    (void)impl;
    return mpi_stub_create( stub_display_vtbl, L"Windows.Media.Playback.DisplayDataProperties", out );
}
static HRESULT WINAPI mpi_get_Source( void *iface, void **out )
{
    struct media_playback_item *impl = mpi_from_iface( iface );
    TRACE( "enter\n" );
    if (!out) return E_POINTER;
    if (!impl->source)
    {
        HRESULT hr = mpi_stub_create( stub_source_vtbl, L"Windows.Media.Playback.MediaPlaybackSource", &impl->source );
        if (FAILED( hr )) return hr;
    }
    *out = impl->source;
    IUnknown_AddRef( (IUnknown *)*out );
    return S_OK;
}
static HRESULT WINAPI mpi_put_Source( void *iface, void *val )
{
    struct media_playback_item *impl = mpi_from_iface( iface );
    if (val) IUnknown_AddRef( (IUnknown *)val );
    if (impl->source) IUnknown_Release( (IUnknown *)impl->source );
    impl->source = val;
    return S_OK;
}

static HRESULT mpi_vector_create( const WCHAR *rcn, void **out )
{
    struct mpl_items_vec *vec;
    (void)rcn;
    if (!out) return E_POINTER;
    if (!(vec = calloc( 1, sizeof(*vec) ))) return E_OUTOFMEMORY;
    vec->vtbl_ov = mpl_ov_vtbl;
    vec->vtbl_v = mpl_v_vtbl;
    vec->vtbl_it = mpl_it_vtbl;
    vec->vtbl_vv = mpl_vv_vtbl;
    winrt_obj_init_flat( &vec->core, &mpl_items_vec_type, &vec->vtbl_ov );
    vec->core.tracker_face = media_ref_tracker_face;
    *out = &vec->vtbl_ov;
    return S_OK;
}

static HRESULT WINAPI mpi2_add_ActiveCuesChanged( void *iface, void *h, EventRegistrationToken *t ) {if (t) t->value = 1; return S_OK; }
static HRESULT WINAPI mpi2_remove_ActiveCuesChanged( void *iface, EventRegistrationToken t ) {return S_OK; }

static HRESULT WINAPI mpi_get_AudioPlaylist( void *iface, void **out )
{
    return mpi_vector_create( L"Windows.Foundation.Collections.IObservableVector`1<Windows.Media.Playback.AudioPlaybackItem>", out );
}
static HRESULT WINAPI mpi_get_AVDS( void *iface, boolean *v ) { if (v) *v = TRUE; return S_OK; }
static HRESULT WINAPI mpi_put_AVDS( void *iface, boolean v ) { return S_OK; }
static HRESULT WINAPI mpi_get_Timeline( void *iface, void **out )
{
    return mpi_stub_create( stub_display_vtbl, L"Windows.Media.Playback.MediaPlaybackListTimeline", out );
}
static HRESULT WINAPI mpi_get_PlaybackSession( void *iface, void **out )
{
    return mpi_stub_create( stub_display_vtbl, L"Windows.Media.Playback.MediaPlaybackSession", out );
}
static HRESULT WINAPI mpi_get_AppMediaProperties( void *iface, void **out )
{
    TRACE( "iface %p\n", iface );
    return mpi_stub_create( stub_display_vtbl, L"Windows.Media.Playback.AppMediaProperties", out );
}
static HRESULT WINAPI mpi_AddToTimeline( void *iface, void *list ) { return S_OK; }
static HRESULT WINAPI mpi_RemoveFromTimeline( void *iface, void *list ) { return S_OK; }
static HRESULT WINAPI mpi_SetCurrentTime( void *iface, INT64 t ) { return S_OK; }

/* Full IMediaPlaybackItem layout: the .NET Native projection indexes the interface's
 * methods by IDL order, so the satellite getters (AudioPlaylist, AudioVisualDelayedStart-
 * Enabled, Timeline, PlaybackSession, AppMediaProperties) must occupy their slots. */
static const void * const mpi1_vtbl[] =
{
    mpi_QI, mpi_AddRef, mpi_Release, mpi_GetIids, mpi_GetRCN, mpi_GetTL,
    mpi_get_AudioPlaylist, mpi_get_AudioSourceList,
    mpi_get_AVDS, mpi_put_AVDS,
    mpi_get_Timeline, mpi_get_PlaybackSession, mpi_get_AppMediaProperties,
    mpi_GetDisplayProperties, mpi_get_MediaSource,
    mpi_put_Source, mpi_get_Source,
    mpi_AddToTimeline, mpi_RemoveFromTimeline, mpi_SetCurrentTime,
    stub_nop, stub_nop, stub_nop, stub_nop, stub_nop, stub_nop,
};
static const void * const mpi2_vtbl[] =
{
    mpi_QI, mpi_AddRef, mpi_Release, mpi_GetIids, mpi_GetRCN, mpi_GetTL,
    mpi2_add_ActiveCuesChanged, mpi2_remove_ActiveCuesChanged,
};

/* The {11d3b13a} projection face of MediaPlaybackItem: the IReferenceTracker prefix
 * shared with the generic tracker, continued by the class's own IMediaPlaybackItem
 * methods in IDL slot order.  CoreRT projects an activated object by calling this
 * vtable directly, so the slots past the tracker prefix must be the class's methods,
 * not the generic stub's. */
static const void * const mpi_tracker_vtbl[] =
{
    tracker_QI, tracker_AddRef, tracker_Release,
    tracker_GetIids, tracker_IncrementExternalCount,
    tracker_DecrementExternalCount, tracker_SetExternalCount,
    tracker_GetWeakReferenceCount, tracker_IsObjectStatic, tracker_IsSameContext,
    tracker_UpdatePointer, tracker_GetRCN, tracker_GetTL,
    mpi_get_AudioPlaylist, mpi_get_AudioSourceList,
    mpi_get_AVDS, mpi_put_AVDS,
    mpi_get_Timeline, mpi_get_PlaybackSession, mpi_get_AppMediaProperties,
    mpi_GetDisplayProperties, mpi_get_MediaSource,
    mpi_put_Source, mpi_get_Source,
    mpi_AddToTimeline, mpi_RemoveFromTimeline, mpi_SetCurrentTime,
    stub_nop, stub_nop, stub_nop, stub_nop, stub_nop, stub_nop,
};
static struct reference_tracker reference_tracker_mpi = { (const void **)mpi_tracker_vtbl };

static HRESULT media_playback_item_create_builtin( void **out )
{
    struct media_playback_item *impl;
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl1 = mpi1_vtbl;
    impl->vtbl2 = mpi2_vtbl;
    winrt_obj_init_flat( &impl->core, &media_playback_item_type, &impl->vtbl1 );
    impl->core.tracker_face = media_mpi_tracker_face;
    *out = &impl->vtbl1;
    return S_OK;
}

static HRESULT media_playback_item_create( void **out )
{
    IActivationFactory *factory;
    HSTRING class_str;
    if (!out) return E_POINTER;
    /* A CoreRT app image carries the class's real projection vtable (the Mda
     * class-info instantiated form); hand the app its own projection object so
     * calls past the shared stub's vtable length land on real thunks.  Apps
     * without a seeded binder projection fall back to the builtin face. */
    if (SUCCEEDED( WindowsCreateString( L"Windows.Media.Playback.MediaPlaybackItem", 40, &class_str ) ))
    {
        if (SUCCEEDED( RoGetActivationFactory( class_str, &IID_IActivationFactory, (void **)&factory ) ) && factory)
        {
            IInspectable *obj = NULL;
            if (SUCCEEDED( IActivationFactory_ActivateInstance( factory, &obj ) ) && obj)
            {
                IActivationFactory_Release( factory );
                WindowsDeleteString( class_str );
                *out = obj;
                return S_OK;
            }
            IActivationFactory_Release( factory );
        }
        WindowsDeleteString( class_str );
    }
    return media_playback_item_create_builtin( out );
}

static HRESULT WINAPI mpi_fac_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    struct media_raw_factory *impl = (struct media_raw_factory *)iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI mpi_fac_AddRef( IActivationFactory *iface )
{
    struct media_raw_factory *impl = (struct media_raw_factory *)iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI mpi_fac_Release( IActivationFactory *iface )
{
    struct media_raw_factory *impl = (struct media_raw_factory *)iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI mpi_fac_GetIids( IActivationFactory *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &mpi_factory_type, c, i );
}
static HRESULT WINAPI mpi_fac_GetRCN( IActivationFactory *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Media.Playback.MediaPlaybackItem", 40, n ); }
static HRESULT WINAPI mpi_fac_GetTL( IActivationFactory *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI mpi_fac_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    void *item;
    HRESULT hr;
    (void)iface;
    if (FAILED( hr = media_playback_item_create_builtin( &item ) )) return hr;
    *out = (IInspectable *)item;
    return S_OK;
}
static const IActivationFactoryVtbl mpi_fac_vtbl =
{
    mpi_fac_QI, mpi_fac_AddRef, mpi_fac_Release,
    mpi_fac_GetIids, mpi_fac_GetRCN, mpi_fac_GetTL,
    mpi_fac_ActivateInstance,
};
static struct media_raw_factory mpi_factory_obj;

static HRESULT WINAPI mpl_fac_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    struct media_raw_factory *impl = (struct media_raw_factory *)iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI mpl_fac_AddRef( IActivationFactory *iface )
{
    struct media_raw_factory *impl = (struct media_raw_factory *)iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI mpl_fac_Release( IActivationFactory *iface )
{
    struct media_raw_factory *impl = (struct media_raw_factory *)iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI mpl_fac_GetIids( IActivationFactory *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &mpl_factory_type, c, i );
}
static HRESULT WINAPI mpl_fac_GetRCN( IActivationFactory *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Media.Playback.MediaPlaybackList", 40, n ); }
static HRESULT WINAPI mpl_fac_GetTL( IActivationFactory *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI mpl_fac_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    struct media_playback_list *impl;
    struct mpl_items_vec *vec;
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    if (!(vec = calloc( 1, sizeof(*vec) ))) { free( impl ); return E_OUTOFMEMORY; }
    vec->vtbl_ov = mpl_ov_vtbl;
    vec->vtbl_v = mpl_v_vtbl;
    vec->vtbl_it = mpl_it_vtbl;
    vec->vtbl_vv = mpl_vv_vtbl;
    winrt_obj_init_flat( &vec->core, &mpl_items_vec_type, &vec->vtbl_ov );
    vec->core.tracker_face = media_ref_tracker_face;
    impl->vtbl1 = mpl1_vtbl;
    impl->vtbl2 = mpl2_vtbl;
    impl->vtbl3 = mpl3_vtbl;
    impl->vtbl_src = mpl_src_vtbl;
    winrt_obj_init_flat( &impl->core, &media_playback_list_type, &impl->vtbl1 );
    impl->core.tracker_face = media_ref_tracker_face;
    impl->items = vec;
    impl->auto_play = TRUE;
    *out = (IInspectable *)&impl->vtbl1;
    return S_OK;
}
static const IActivationFactoryVtbl mpl_fac_vtbl =
{
    mpl_fac_QI, mpl_fac_AddRef, mpl_fac_Release,
    mpl_fac_GetIids, mpl_fac_GetRCN, mpl_fac_GetTL,
    mpl_fac_ActivateInstance,
};
static struct media_raw_factory mpl_factory_obj;

/* Windows.Media.Protection.MediaProtectionManager (cycle 121): the ZuneMusic
 * bootstrap (C++/CX via vccorlib140_app) activates the manager during OnLaunched;
 * the E_NOINTERFACE abort was caught into a faulted Platform::Exception task and
 * the app never reached Window.Current.Activate.  The stub serves the default
 * interface shape: three never-firing event pairs plus a live Properties set. */
static const GUID IID_IMediaProtectionManager_local =
    { 0x45694947, 0xc741, 0x434b, {0xa7, 0x9e, 0x47, 0x4c, 0x12, 0x93, 0xd2, 0xf} };

struct media_protection_manager
{
    const void **vtbl;
    struct winrt_obj core;
};

static void WINAPI media_protection_manager_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct media_protection_manager, core ) );
}

static HRESULT WINAPI mpm_QI( void *iface, REFIID iid, void **out )
{
    struct media_protection_manager *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI mpm_AddRef( void *iface )
{
    struct media_protection_manager *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI mpm_Release( void *iface )
{
    struct media_protection_manager *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI mpm_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &media_protection_manager_type, c, i );
}
static HRESULT WINAPI mpm_GetRCN( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Media.Protection.MediaProtectionManager";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI mpm_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT WINAPI mpm_add( void *iface, void *handler, EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p\n", iface, handler );
    if (token) { token->value = 1; }
    return S_OK;
}
static HRESULT WINAPI mpm_remove( void *iface, EventRegistrationToken token ) { return S_OK; }

static HRESULT WINAPI mpm_get_Properties( void *iface, IInspectable **value )
{
    static const WCHAR propset[] = L"Windows.Foundation.Collections.PropertySet";
    IActivationFactory *factory;
    IInspectable *obj = NULL;
    HSTRING class_str;
    HRESULT hr;

    TRACE( "iface %p, out %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = NULL;
    if (FAILED( hr = WindowsCreateString( propset, ARRAY_SIZE(propset) - 1, &class_str ) )) return hr;
    hr = E_NOINTERFACE;
    if (SUCCEEDED( RoGetActivationFactory( class_str, &IID_IActivationFactory, (void **)&factory ) ))
    {
        if (SUCCEEDED( IActivationFactory_ActivateInstance( factory, &obj ) ))
        {
            *value = obj;
            hr = S_OK;
        }
        IActivationFactory_Release( factory );
    }
    WindowsDeleteString( class_str );
    return hr;
}

static const void * const mpm_vtbl[] =
{
    mpm_QI, mpm_AddRef, mpm_Release,
    mpm_GetIids, mpm_GetRCN, mpm_GetTL,
    mpm_add, mpm_remove,   /* ServiceRequested */
    mpm_add, mpm_remove,   /* RebootNeeded */
    mpm_add, mpm_remove,   /* ComponentLoadFailed */
    mpm_get_Properties,
};

static HRESULT WINAPI mpm_fac_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    struct media_raw_factory *impl = (struct media_raw_factory *)iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI mpm_fac_AddRef( IActivationFactory *iface )
{
    struct media_raw_factory *impl = (struct media_raw_factory *)iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI mpm_fac_Release( IActivationFactory *iface )
{
    struct media_raw_factory *impl = (struct media_raw_factory *)iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI mpm_fac_GetIids( IActivationFactory *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &mpm_factory_type, c, i );
}
static HRESULT WINAPI mpm_fac_GetRCN( IActivationFactory *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Media.Protection.MediaProtectionManager";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI mpm_fac_GetTL( IActivationFactory *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI mpm_fac_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    struct media_protection_manager *impl;
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl = mpm_vtbl;
    winrt_obj_init_flat( &impl->core, &media_protection_manager_type, &impl->vtbl );
    impl->core.tracker_face = media_ref_tracker_face;
    *out = (IInspectable *)&impl->vtbl;
    return S_OK;
}
static const IActivationFactoryVtbl mpm_fac_vtbl =
{
    mpm_fac_QI, mpm_fac_AddRef, mpm_fac_Release,
    mpm_fac_GetIids, mpm_fac_GetRCN, mpm_fac_GetTL,
    mpm_fac_ActivateInstance,
};
static struct media_raw_factory mpm_factory_obj;

HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID riid, void **out)
{
    FIXME( "clsid %s, riid %s, out %p stub!\n", debugstr_guid(clsid), debugstr_guid(riid), out );
    return CLASS_E_CLASSNOTAVAILABLE;
}

HRESULT WINAPI DllGetActivationFactory(HSTRING classid, IActivationFactory **factory)
{
    const WCHAR *buffer = WindowsGetStringRawBuffer( classid, NULL );

    TRACE( "class %s, factory %p.\n", debugstr_hstring(classid), factory );

    *factory = NULL;

    if (!wcscmp( buffer, RuntimeClass_Windows_Media_ClosedCaptioning_ClosedCaptionProperties ))
        IActivationFactory_QueryInterface( captions_factory, &IID_IActivationFactory, (void **)factory );
    if (!wcscmp( buffer, RuntimeClass_Windows_Media_Transcoding_MediaTranscoder ))
        IActivationFactory_QueryInterface( media_transcoder_factory, &IID_IActivationFactory, (void **)factory );
    if (!wcscmp( buffer, L"Windows.Media.Editing.MediaComposition" ))
        IActivationFactory_QueryInterface( media_composition_factory, &IID_IActivationFactory, (void **)factory );
    if (!wcscmp( buffer, L"Windows.Media.Editing.MediaClip" ))
        IActivationFactory_QueryInterface( media_clip_factory, &IID_IActivationFactory, (void **)factory );
    if (!wcscmp( buffer, L"Windows.Media.Audio.AudioGraph" ))
        IActivationFactory_QueryInterface( audio_graph_factory, &IID_IActivationFactory, (void **)factory );
    if (!wcscmp( buffer, L"Windows.Media.Audio.AudioGraphSettings" ))
        IActivationFactory_QueryInterface( audio_graph_settings_factory, &IID_IActivationFactory, (void **)factory );
    if (!wcscmp( buffer, L"Windows.Media.Core.CodecQuery" ))
        IActivationFactory_QueryInterface( (IActivationFactory *)&codec_query_factory_obj.lpVtbl, &IID_IActivationFactory, (void **)factory );
    if (!wcscmp( buffer, L"Windows.Media.Core.CodecSubtypes" ))
        IActivationFactory_QueryInterface( (IActivationFactory *)&codec_subtypes_factory_obj.lpVtbl_factory, &IID_IActivationFactory, (void **)factory );
    if (!wcscmp( buffer, L"Windows.Media.Core.MediaSource" ))
        IActivationFactory_QueryInterface( (IActivationFactory *)&media_source_factory_obj.lpVtbl_factory, &IID_IActivationFactory, (void **)factory );
    if (!wcscmp( buffer, L"Windows.Media.Playback.MediaPlaybackList" ))
        IActivationFactory_QueryInterface( (IActivationFactory *)&mpl_factory_obj.lpVtbl, &IID_IActivationFactory, (void **)factory );
    if (!wcscmp( buffer, L"Windows.Media.Playback.MediaPlaybackItem" ))
        IActivationFactory_QueryInterface( (IActivationFactory *)&mpi_factory_obj.lpVtbl, &IID_IActivationFactory, (void **)factory );
    if (!wcscmp( buffer, L"Windows.Media.Protection.MediaProtectionManager" ))
        IActivationFactory_QueryInterface( (IActivationFactory *)&mpm_factory_obj.lpVtbl, &IID_IActivationFactory, (void **)factory );

    if (*factory) return S_OK;
    return E_NOINTERFACE;
}

extern void editing_object_init( void );
extern void transcoder_object_init( void );
extern void captions_object_init( void );
extern void audiograph_object_init( void );

static const struct winrt_flat_face_entry reference_tracker_faces[] =
{
    { &IID_IReferenceTracker_wine, offsetof( struct reference_tracker, vtbl ) },
};
static const struct winrt_type reference_tracker_type =
{
    "Windows.Foundation.IReferenceTracker",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    reference_tracker_faces, ARRAY_SIZE( reference_tracker_faces ),
};
static const struct winrt_type reference_tracker_mpi_type =
{
    "Windows.Foundation.IReferenceTracker",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    reference_tracker_faces, ARRAY_SIZE( reference_tracker_faces ),
};

static const struct winrt_flat_face_entry appdata_map_faces[] =
{
    { NULL, offsetof( struct appdata_map, vtbl ) },
};
static const struct winrt_type appdata_map_type =
{
    "Windows.Foundation.Collections.IObservableMap`1<System.__wchar,java.lang.Object>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, appdata_map_destroy, NULL, 0,
    appdata_map_faces, ARRAY_SIZE( appdata_map_faces ),
};

static const struct winrt_flat_face_entry appdata_container_faces[] =
{
    { NULL, offsetof( struct appdata_container, vtbl ) },
};
static const struct winrt_type appdata_container_type =
{
    "Windows.Storage.ApplicationDataContainer",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, appdata_container_destroy, NULL, 0,
    appdata_container_faces, ARRAY_SIZE( appdata_container_faces ),
};

static const struct winrt_flat_face_entry codec_info_faces[] =
{
    { &IID_ICodecInfo_local, offsetof( struct codec_info, lpVtbl ) },
};
static const struct winrt_type codec_info_type =
{
    "Windows.Media.Core.CodecInfo",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, codec_info_destroy, NULL, 0,
    codec_info_faces, ARRAY_SIZE( codec_info_faces ),
};

static const struct winrt_flat_face_entry codec_iter_faces[] =
{
    { &IID_IIterator_CodecInfo, offsetof( struct codec_iter, lpVtbl ) },
};
static const struct winrt_type codec_iter_type =
{
    "Windows.Foundation.Collections.IIterator`1<Windows.Media.Core.CodecInfo>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, codec_iter_destroy, NULL, 0,
    codec_iter_faces, ARRAY_SIZE( codec_iter_faces ),
};

static const struct winrt_flat_face_entry codec_vec_view_faces[] =
{
    { &IID_IVectorView_CodecInfo, offsetof( struct codec_vec_view, lpVtbl_view ) },
    { &IID_IIterable_CodecInfo, offsetof( struct codec_vec_view, lpVtbl_iterable ) },
};
static const struct winrt_type codec_vec_view_type =
{
    "Windows.Foundation.Collections.IVectorView`1<Windows.Media.Core.CodecInfo>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, codec_vec_view_destroy, NULL, 0,
    codec_vec_view_faces, ARRAY_SIZE( codec_vec_view_faces ),
};

static const struct winrt_flat_face_entry codec_async_op_faces[] =
{
    { &IID_IAsyncOperation_IVectorView_CodecInfo, offsetof( struct codec_async_op, lpVtbl_op ) },
    { &IID_IAsyncInfo_local, offsetof( struct codec_async_op, lpVtbl_info ) },
};
static const struct winrt_type codec_async_op_type =
{
    "Windows.Foundation.IAsyncOperation`1<Windows.Foundation.Collections.IVectorView`1<Windows.Media.Core.CodecInfo>>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, codec_async_op_destroy, NULL, 0,
    codec_async_op_faces, ARRAY_SIZE( codec_async_op_faces ),
};

static const struct winrt_flat_face_entry codec_query_faces[] =
{
    { &IID_ICodecQuery_local, offsetof( struct codec_query, lpVtbl ) },
};
static const struct winrt_type codec_query_type =
{
    "Windows.Media.Core.CodecQuery",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, codec_query_destroy, NULL, 0,
    codec_query_faces, ARRAY_SIZE( codec_query_faces ),
};

static const struct winrt_flat_face_entry codec_query_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct media_raw_factory, lpVtbl ) },
};
static const struct winrt_type codec_query_factory_type =
{
    "Windows.Media.Core.CodecQuery",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    codec_query_factory_faces, ARRAY_SIZE( codec_query_factory_faces ),
};

static const struct winrt_flat_face_entry codec_subtypes_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct codec_subtypes_factory, lpVtbl_factory ) },
    { &IID_ICodecSubtypesStatics_local, offsetof( struct codec_subtypes_factory, lpVtbl_statics ) },
};
static const struct winrt_type codec_subtypes_factory_type =
{
    "Windows.Media.Core.CodecSubtypes",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    codec_subtypes_factory_faces, ARRAY_SIZE( codec_subtypes_factory_faces ),
};

static const struct winrt_flat_face_entry media_source_faces[] =
{
    { &IID_IMediaSource2_local, offsetof( struct media_source, lpVtbl_ms2 ) },
    { &IID_IMediaSource3_local, offsetof( struct media_source, lpVtbl_ms3 ) },
    { &IID_IMediaSource4_local, offsetof( struct media_source, lpVtbl_ms4 ) },
    { &IID_IMediaPlaybackSource_local, offsetof( struct media_source, lpVtbl_pb ) },
    { &IID_IClosable_local, offsetof( struct media_source, lpVtbl_close ) },
};
static const struct winrt_type media_source_type =
{
    "Windows.Media.Core.MediaSource",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, media_source_destroy, NULL, 0,
    media_source_faces, ARRAY_SIZE( media_source_faces ),
};

static const struct winrt_flat_face_entry media_async_action_faces[] =
{
    { &IID_IAsyncAction, offsetof( struct media_async_action, lpVtbl_aa ) },
    { &IID_IAsyncInfo_local, offsetof( struct media_async_action, lpVtbl_aa ) },
};
static const struct winrt_type media_async_action_type =
{
    "Windows.Foundation.IAsyncAction",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, media_async_action_destroy, NULL, 0,
    media_async_action_faces, ARRAY_SIZE( media_async_action_faces ),
};

static const struct winrt_flat_face_entry media_streaming_info_faces[] =
{
    { &IID_IMediaStreamingInfo_local, offsetof( struct media_streaming_info, lpVtbl_si ) },
    { &IID_IMediaStreamingInfo2_local, offsetof( struct media_streaming_info, lpVtbl_si2 ) },
};
static const struct winrt_type media_streaming_info_type =
{
    "Windows.Media.Core.MediaStreamingInfo",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, media_streaming_info_destroy, NULL, 0,
    media_streaming_info_faces, ARRAY_SIZE( media_streaming_info_faces ),
};

static const struct winrt_flat_face_entry media_resource_faces[] =
{
    { &IID_IMediaResource_local, offsetof( struct media_resource, lpVtbl_mr ) },
    { &IID_IMediaResource2_local, offsetof( struct media_resource, lpVtbl_mr2 ) },
};
static const struct winrt_type media_resource_type =
{
    "Windows.Media.Core.MediaResource",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, media_resource_destroy, NULL, 0,
    media_resource_faces, ARRAY_SIZE( media_resource_faces ),
};

static const struct winrt_flat_face_entry media_source_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct media_source_factory, lpVtbl_factory ) },
    { &IID_IMediaSourceStatics_local, offsetof( struct media_source_factory, lpVtbl_statics ) },
    { &IID_IMediaSourceStatics2_local, offsetof( struct media_source_factory, lpVtbl_statics2 ) },
};
static const struct winrt_type media_source_factory_type =
{
    "Windows.Media.Core.MediaSource",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    media_source_factory_faces, ARRAY_SIZE( media_source_factory_faces ),
};

static const struct winrt_flat_face_entry mpl_items_vec_faces[] =
{
    { &IID_IObservableVector_MediaPlaybackItem, offsetof( struct mpl_items_vec, vtbl_ov ) },
    { &IID_IVector_MediaPlaybackItem, offsetof( struct mpl_items_vec, vtbl_v ) },
    { &IID_IIterable_MediaPlaybackItem, offsetof( struct mpl_items_vec, vtbl_it ) },
    { &IID_IVectorView_MediaPlaybackItem, offsetof( struct mpl_items_vec, vtbl_vv ) },
};
static const struct winrt_type mpl_items_vec_type =
{
    "Windows.Foundation.Collections.IObservableVector`1<Windows.Media.Playback.MediaPlaybackItem>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, mpl_items_vec_destroy, NULL, 0,
    mpl_items_vec_faces, ARRAY_SIZE( mpl_items_vec_faces ),
};

static const struct winrt_flat_face_entry mpl_iterator_faces[] =
{
    { &IID_IIterator_MediaPlaybackItem, offsetof( struct mpl_iterator, vtbl ) },
};
static const struct winrt_type mpl_iterator_type =
{
    "Windows.Foundation.Collections.IIterator`1<Windows.Media.Playback.MediaPlaybackItem>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, mpl_iterator_destroy, NULL, 0,
    mpl_iterator_faces, ARRAY_SIZE( mpl_iterator_faces ),
};

static const struct winrt_flat_face_entry media_playback_list_faces[] =
{
    { &IID_IMediaPlaybackList, offsetof( struct media_playback_list, vtbl1 ) },
    { &IID_IMediaPlaybackList2, offsetof( struct media_playback_list, vtbl2 ) },
    { &IID_IMediaPlaybackList3, offsetof( struct media_playback_list, vtbl3 ) },
    { &IID_IMediaPlaybackSource, offsetof( struct media_playback_list, vtbl_src ) },
};
static const struct winrt_type media_playback_list_type =
{
    "Windows.Media.Playback.MediaPlaybackList",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, media_playback_list_destroy, NULL, 0,
    media_playback_list_faces, ARRAY_SIZE( media_playback_list_faces ),
};

static const struct winrt_flat_face_entry mpl_timespan_faces[] =
{
    { &IID_ITimeSpan, offsetof( struct mpl_timespan, vtbl ) },
};
static const struct winrt_type mpl_timespan_type =
{
    "Windows.Foundation.TimeSpan",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, mpl_timespan_destroy, NULL, 0,
    mpl_timespan_faces, ARRAY_SIZE( mpl_timespan_faces ),
};

static const struct winrt_flat_face_entry media_playback_item_faces[] =
{
    { &IID_IMediaPlaybackItem, offsetof( struct media_playback_item, vtbl1 ) },
    { &IID_IMediaPlaybackItem2, offsetof( struct media_playback_item, vtbl2 ) },
};
static const struct winrt_type media_playback_item_type =
{
    "Windows.Media.Playback.MediaPlaybackItem",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, media_playback_item_destroy, NULL, 0,
    media_playback_item_faces, ARRAY_SIZE( media_playback_item_faces ),
};

static const struct winrt_flat_face_entry mpi_stub_faces[] =
{
    { NULL, offsetof( struct mpi_stub, vtbl ) },
};
static const struct winrt_type mpi_stub_type =
{
    "Windows.Media.Playback.MediaPlaybackStub",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, mpi_stub_destroy, NULL, 0,
    mpi_stub_faces, ARRAY_SIZE( mpi_stub_faces ),
};

static const struct winrt_flat_face_entry media_protection_manager_faces[] =
{
    { &IID_IMediaProtectionManager_local, offsetof( struct media_protection_manager, vtbl ) },
};
static const struct winrt_type media_protection_manager_type =
{
    "Windows.Media.Protection.MediaProtectionManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, media_protection_manager_destroy, NULL, 0,
    media_protection_manager_faces, ARRAY_SIZE( media_protection_manager_faces ),
};

static const struct winrt_flat_face_entry mpi_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct media_raw_factory, lpVtbl ) },
};
static const struct winrt_type mpi_factory_type =
{
    "Windows.Media.Playback.MediaPlaybackItem",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    mpi_factory_faces, ARRAY_SIZE( mpi_factory_faces ),
};
static const struct winrt_type mpl_factory_type =
{
    "Windows.Media.Playback.MediaPlaybackList",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    mpi_factory_faces, ARRAY_SIZE( mpi_factory_faces ),
};
static const struct winrt_type mpm_factory_type =
{
    "Windows.Media.Protection.MediaProtectionManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    mpi_factory_faces, ARRAY_SIZE( mpi_factory_faces ),
};

void windows_media_main_object_init( void )
{
    winrt_obj_init_flat( &reference_tracker.core, &reference_tracker_type, &reference_tracker.vtbl );
    winrt_obj_init_flat( &reference_tracker_mpi.core, &reference_tracker_mpi_type, &reference_tracker_mpi.vtbl );

    codec_query_factory_obj.lpVtbl = &cq_fac_vtbl;
    winrt_obj_init_flat( &codec_query_factory_obj.core, &codec_query_factory_type,
                         &codec_query_factory_obj.lpVtbl );
    codec_query_factory_obj.core.tracker_face = media_ref_tracker_face;

    winrt_obj_init_flat( &codec_subtypes_factory_obj.core, &codec_subtypes_factory_type,
                         &codec_subtypes_factory_obj.lpVtbl_factory );
    codec_subtypes_factory_obj.core.tracker_face = media_ref_tracker_face;

    winrt_obj_init_flat( &media_source_factory_obj.core, &media_source_factory_type,
                         &media_source_factory_obj.lpVtbl_factory );
    media_source_factory_obj.core.tracker_face = media_ref_tracker_face;

    mpi_factory_obj.lpVtbl = &mpi_fac_vtbl;
    winrt_obj_init_flat( &mpi_factory_obj.core, &mpi_factory_type, &mpi_factory_obj.lpVtbl );
    mpi_factory_obj.core.tracker_face = media_ref_tracker_face;

    mpl_factory_obj.lpVtbl = &mpl_fac_vtbl;
    winrt_obj_init_flat( &mpl_factory_obj.core, &mpl_factory_type, &mpl_factory_obj.lpVtbl );
    mpl_factory_obj.core.tracker_face = media_ref_tracker_face;

    mpm_factory_obj.lpVtbl = &mpm_fac_vtbl;
    winrt_obj_init_flat( &mpm_factory_obj.core, &mpm_factory_type, &mpm_factory_obj.lpVtbl );
    mpm_factory_obj.core.tracker_face = media_ref_tracker_face;
}

BOOL WINAPI DllMain( HINSTANCE instance, DWORD reason, void *reserved )
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        windows_media_main_object_init();
        editing_object_init();
        transcoder_object_init();
        captions_object_init();
        audiograph_object_init();
    }
    return TRUE;
}
