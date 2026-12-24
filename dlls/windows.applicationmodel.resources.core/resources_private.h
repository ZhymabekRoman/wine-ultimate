/*
 * Internal definitions for Windows.ApplicationModel.Resources.Core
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

#ifndef __WINE_RESOURCES_PRIVATE_H
#define __WINE_RESOURCES_PRIVATE_H

#include <stdarg.h>
#include <ctype.h>
#define COBJMACROS
#include "windef.h"
#include "winbase.h"
#include "winstring.h"
#include "winnls.h"
#include "winreg.h"
#include "activation.h"
#include "roparameterizediid.h"
#include "wine/exception.h"
#include "wine/debug.h"
#include "wine/winrt_tracker_face.h"
#include "wine/winrt_object.h"

#define WINRT_PRI_DECLS_ONLY
#include "wine/winrt_pri.h"

/* implemented in dlls/combase/roapi.c, exported by combase; not declared by
 * the generated roparameterizediid.h */
HRESULT WINAPI RoGetParameterizedTypeInstanceIID( UINT32 name_element_count, const WCHAR **name_elements,
                                                  const IRoMetaDataLocator *locator, GUID *iid,
                                                  ROPARAMIIDHANDLE *handle );

/* GUIDs defined in main.c */
extern const GUID IID_IResourceContext_g;
extern const GUID IID_IResourceContextStatics_g;
extern const GUID IID_IResourceContextStatics2_g;
extern const GUID IID_IResourceContextStatics3_g;
extern const GUID IID_IResourceContextStatics4_g;
extern const GUID IID_IResourceManager_g;
extern const GUID IID_IResourceManager2_g;
extern const GUID IID_IResourceManagerStatics_g;
extern const GUID IID_IResourceMap_g;
extern const GUID IID_IResourceMap2_g;
extern const GUID IID_IResourceContext2_g;
extern const GUID IID_IResourceCandidate_g;
extern const GUID IID_IResourceCandidate2_g;
extern const GUID IID_IResourceCandidate3_g;
extern const GUID IID_INamedResource_g;
extern const GUID IID_IMapView_String_NamedRes_g;
extern const GUID IID_IIterable_KVP_String_NR_g;
extern const GUID IID_IIterator_KVP_String_NR_g;
extern const GUID IID_IKVP_String_NamedRes_g;
extern const GUID IID_IResourceLoader_g;
extern const GUID IID_IResourceLoader2_g;
extern const GUID IID_IResourceQualifier_g;
extern const GUID IID_IActivationFactory_g_;
extern const GUID IID_IReferenceTrackerManager_g;
extern const GUID IID_IResourceContextNamed_g;
extern const GUID IID_IStringable_g;
extern const GUID IID_INotifyCollectionChanged_g;
extern const GUID IID_INotifyPropertyChanged_g;
extern const GUID IID_IMemoryManagerStatics_g;
extern const GUID IID_IMemoryManagerStatics_Real;
extern const GUID IID_IMemoryManagerStatics2_g;
extern const GUID IID_IMemoryManagerStatics3_g;
extern const GUID IID_IMemoryAppReport_g;
extern const GUID IID_IMemoryAppEntry_g;

#define ELEMENT_NOT_FOUND_E HRESULT_FROM_WIN32(0x490L)

#define RTCLASS_RESOURCECONTEXT   L"Windows.ApplicationModel.Resources.Core.ResourceContext"
#define RTCLASS_RESOURCEMANAGER   L"Windows.ApplicationModel.Resources.Core.ResourceManager"
#define RTCLASS_RESOURCEMAP       L"Windows.ApplicationModel.Resources.Core.ResourceMap"
#define RTCLASS_RESOURCECANDIDATE L"Windows.ApplicationModel.Resources.Core.ResourceCandidate"
#define RTCLASS_NAMEDRESOURCE     L"Windows.ApplicationModel.Resources.Core.NamedResource"
#define RTCLASS_RESOURCEQUALIFIER L"Windows.ApplicationModel.Resources.Core.ResourceQualifier"
#define RTCLASS_MEMORYMANAGER     L"Windows.System.MemoryManager"

#define ELEM_STRING               L"Windows.Foundation.String"
#define ELEM_KEYVALUEPAIR         L"Windows.Foundation.Collections.IKeyValuePair"
#define ELEM_MAPVIEW              L"Windows.Foundation.Collections.IMapView"
#define ELEM_MAP                  L"Windows.Foundation.Collections.IMap"
#define ELEM_OBSERVABLEMAP        L"Windows.Foundation.Collections.IObservableMap"
#define ELEM_MAPCHANGEDHANDLER    L"Windows.Foundation.Collections.MapChangedEventHandler"
#define ELEM_VECTORVIEW           L"Windows.Foundation.Collections.IVectorView"
#define ELEM_VECTOR               L"Windows.Foundation.Collections.IVector"
#define ELEM_OBSERVABLEVECTOR     L"Windows.Foundation.Collections.IObservableVector"
#define ELEM_VECTORCHANGEDHANDLER L"Windows.Foundation.Collections.VectorChangedEventHandler"
#define ELEM_ITERABLE             L"Windows.Foundation.Collections.IIterable"
#define ELEM_ITERATOR             L"Windows.Foundation.Collections.IIterator"
#define ELEM_RESOURCEMAP          L"Windows.ApplicationModel.Resources.Core.ResourceMap"
#define ELEM_RESCANDIDATE         L"Windows.ApplicationModel.Resources.Core.ResourceCandidate"
#define ELEM_RESQUALIFIER         L"Windows.ApplicationModel.Resources.Core.ResourceQualifier"
#define ELEM_NAMEDRES             L"Windows.ApplicationModel.Resources.Core.NamedResource"
#define ELEM_CLASS_STRING         L"System.String"
#define ELEM_IREFERENCE           L"Windows.Foundation.IReference"

typedef HRESULT (STDMETHODCALLTYPE *ccw_qi_t)( void *iface, REFIID iid, void **out );
typedef HRESULT (STDMETHODCALLTYPE *ccw_release_t)( void *iface );
typedef ULONG (STDMETHODCALLTYPE *ccw_addref_t)( void *iface );
typedef HRESULT (STDMETHODCALLTYPE *ccw_out_hstring_t)( void *iface, HSTRING *out );

static inline const void **ccw_vtable( const void *obj ) { return (const void **)((const void **)obj)[0]; }

#define CCW_SLOT0( o )  ((ccw_qi_t)ccw_vtable( o )[0])
#define CCW_SLOT1( o )  ((ccw_addref_t)ccw_vtable( o )[1])
#define CCW_SLOT2( o )  ((ccw_release_t)ccw_vtable( o )[2])
#define CCW_SLOT6( o )  ((ccw_out_hstring_t)ccw_vtable( o )[6])

static inline LONG incr( LONG *ref ) { return InterlockedIncrement( ref ); }
static inline LONG decr( LONG *ref ) { return InterlockedDecrement( ref ); }

/* Two ABIs share one object.  Standard COM callers read [obj] as the vtbl
 * pointer; CoreRT's MCG glue reads the leading slots FLAT ([obj + 8k]) --
 * SharedLibrary's RCWWalker.AfterJupiterRCWCreated invokes [obj+0x18] as
 * IReferenceTracker::Connect(face, arg) with an uninitialized second
 * register (never write through it), RCWWalker.Initialize invokes [obj+0x30]
 * as GetGCManager(face, &manager) and then unconditionally ComReleases the
 * result, and McgMarshal.ComRelease_StdCall invokes [obj+0x10] directly as
 * Release.  The flat slots must carry real method pointers -- a bare
 * {vtbl, ...} layout puts unrelated members under those call sites (clock's
 * failfast 0x1007 came from exactly this class).  rc_tracker_init_flat()
 * fills them; every face handed out for {11d3b13a} must run it first. */
struct ref_tracker
{
    const void *vt_tracker;       /* [obj] -> rc_tracker_vtbl */
    const void *flat_addref;      /* [obj+0x08] */
    const void *flat_release;     /* [obj+0x10] */
    const void *flat_connect;     /* [obj+0x18] k3 */
    const void *flat_disconnect;  /* [obj+0x20] k4 */
    const void *flat_find;        /* [obj+0x28] k5 */
    const void *flat_get_manager; /* [obj+0x30] k6 */
    const void *flat_addref_src;  /* [obj+0x38] k7 */
    const void *flat_release_src; /* [obj+0x40] k8 */
    const void *flat_peg;         /* [obj+0x48] k9 */
    SIZE_T primary_off;           /* byte offset of the owning object's primary slot */
    LONG sources;                 /* tracker sources connected */
    LONG ext_refs;                /* external (GC-held) references bookkept for a source */
    LONG pegs;                    /* PegFromTrackerSource count */
};

void rc_tracker_init_flat( struct ref_tracker *impl );

struct vec_event_reg;

struct str_vector
{
    const void *vt_ov;   /* IObservableVector<HSTRING> */
    const void *vt_vv;   /* IVectorView<HSTRING> */
    struct winrt_obj core;
    HSTRING *items;
    UINT32 count;
    struct vec_event_reg *regs;
};

struct iface_vector
{
    const void *vt_vv;
    struct winrt_obj core;
    void **items;
    UINT32 count;
    const WCHAR *elem;
};

struct kv_pair
{
    const WCHAR *key;
    const WCHAR *value;
};

struct map_event_reg;

struct map_view
{
    const void *vt_mv;   /* IMapView<HSTRING,HSTRING> */
    const void *vt_om;   /* IObservableMap<HSTRING,HSTRING> */
    const void *vt_map;  /* IMap<HSTRING,HSTRING> */
    const void *vt_iter; /* IIterable<IKeyValuePair<HSTRING,HSTRING>> */
    struct winrt_obj core;
    const struct kv_pair *pairs;
    UINT32 count;
    struct map_event_reg *regs;
};

struct rm_map_entry { WCHAR *key; void *map; };
struct rm_map_view
{
    const void *vt_mv;
    struct winrt_obj core;
    struct rm_map_entry *entries;
    UINT32 count;
};

struct res_candidate
{
    const void *vt_cand;
    const void *vt_cand2;
    const void *vt_cand3;
    struct winrt_obj core;
    WCHAR *full_name;
    WCHAR *value;
    struct kv_pair *qpairs;
    UINT32 qcount;
    BOOL is_default;
    BOOL not_found;
};

struct res_map
{
    const void *vt_map;
    const void *vt_map2;
    const void *vt_mapview;
    const void *vt_mapiter;
    struct winrt_obj core;
    WCHAR *prefix;
    pri_index *pri;
};

struct res_context
{
    const void *vt_ctx;
    const void *vt_named;
    const void *vt_ctx2;
    struct ref_tracker rt;
    struct winrt_obj core;
    struct kv_pair *qpairs;
    UINT32 qcount;
    struct map_view qualifiers;
    struct str_vector languages;
    HSTRING lang_items[2];
};

struct builtin_value
{
    const WCHAR *lang;
    const WCHAR *value;
    BOOL is_default;
};

struct builtin_entry
{
    const WCHAR *key;
    const WCHAR *tail;
    const WCHAR *scope;
    const struct builtin_value *values;
    UINT32 count;
};

struct rc_factory
{
    const void *vt_primary;
    const void *vt_statics;
    const void *vt_statics2;
    const void *vt_statics3;
    const void *vt_statics4;
    struct ref_tracker rt;
    struct winrt_obj core;
};

/* pri_core.c exports */
extern pri_index *the_index;
extern struct kv_pair default_qualifiers[12];
extern const void *rc_tracker_vtbl[];
extern const void *str_vector_observable_vtbl[];
extern const void *str_vector_vtbl[];
extern const void *iface_vector_vtbl[];
extern const void *map_view_vtbl[];
extern const void *map_view_observable_vtbl[];
extern const void *map_iface_vtbl[];
extern const void *map_iterable_vtbl[];
extern const void *rm_map_view_vtbl[];

void init_pri(void);
WCHAR *lstrdupW( const WCHAR *str );
HRESULT simple_get_iids( void *iface, ULONG *count, IID **iids );
HRESULT fill_iids( const IID *const *table, ULONG count, ULONG *out_count, IID **out_iids );
HRESULT fill_param_iids( ULONG *out_count, IID **out_iids, ULONG n, ... );
HRESULT fill_iids_plus_param( const IID *const *table, ULONG count,
                              ULONG *out_count, IID **out_iids, UINT32 argc, ... );
HRESULT WINAPI get_trust_base( void *iface, INT32 *trust );
HRESULT className( const WCHAR *name, HSTRING *out );
BOOL param_iid_eq( REFIID iid, UINT32 count, ... );
BOOL hstring_decode( HSTRING h, const WCHAR **buf, UINT32 *len );
BOOL key_decode( HSTRING key, const WCHAR **raw, HSTRING *tmp, BOOL *owned );
void key_release( HSTRING tmp, BOOL owned );
void map_event_reg_free_list( struct map_view *map );
void get_device_family( WCHAR *buf, DWORD cch );
const pri_qual *default_pri_ctx( UINT32 *count );
const struct builtin_entry *builtin_find( const WCHAR *key );
const WCHAR *builtin_ctx_lang( const pri_qual *ctx, UINT32 ctxcount );
const struct builtin_value *builtin_pick( const struct builtin_entry *entry, const WCHAR *lang );
const struct builtin_entry *builtin_at( const WCHAR *prefix, UINT32 index, WCHAR *name_buf, DWORD name_len );
UINT32 builtin_map_count( const WCHAR *prefix );

/* resource_map.c exports */
extern struct res_map main_map;
extern const void *res_map_vtbl[];
extern const void *res_map2_vtbl[];
extern const void *res_mapview_vtbl[];
extern const void *res_mapiter_vtbl[];

HRESULT map_lookup_ctx( struct res_map *map, const WCHAR *key, const pri_qual *ctx, UINT32 ctxcount,
                        struct res_candidate **out );
HRESULT map_lookup( struct res_map *map, const WCHAR *key, struct res_candidate **out );
HRESULT WINAPI map_GetValueForContext( void *iface, HSTRING key, void *context, void **out );
HRESULT WINAPI map_QualifierValues( void *iface, void **out );

/* resource_context.c exports */
extern struct rc_factory rc_factory_inst;

HRESULT get_current_context( void **out );
void resource_context_factory_init( void );

/* resource_map.c flat init helpers */
void resource_map_main_init( void );
void res_map_flat_init( struct res_map *map, LONG refs );

/* pri_core.c object init helpers (flat slot cores for shared structures) */
void pri_core_object_init( void );
void str_vector_init( struct str_vector *vector );
void map_view_init( struct map_view *view );
void iface_vector_init( struct iface_vector *vec );
void rm_map_view_init( struct rm_map_view *view );

#endif /* __WINE_RESOURCES_PRIVATE_H */
