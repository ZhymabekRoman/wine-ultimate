/* WinRT Windows.Storage.ApplicationData ApplicationData Implementation
 *
 * Copyright (C) 2023 Mohamad Al-Jaf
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

#include "private.h"
#include "wine/winrt_tracker_face.h"
#include "appmodel.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(data);

/* Arm-3 probe 8 (s239): shared head-block writer probe. Dumps the composite
 * tracker fields at the pinned heap-head base; called per-QI (probe 7, n<=8),
 * at the n=50 cascade end, and from IReferenceTracker slot 8
 * (ReleaseFromTrackerSource, the tracker cycle's per-wrapper tail call).
 * Writer-runs (fields nonzero at relfs/n50) vs write-faults (zero at fatal)
 * bisects in one census. */
static inline BOOL is_readable_ptr( const void *p, size_t size )
{
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualQuery( p, &mbi, sizeof(mbi) ) != sizeof(mbi)) return FALSE;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & PAGE_NOACCESS)) return FALSE;
    return TRUE;
}

static void wrdump( const char *tag )
{
    static const char *const head = (const char *)0x6fff00000000;
    if (!is_readable_ptr( head, 0x50 )) return;
    TRACE( "tag=%s w30=%016lx w38=%016lx w40=%016lx w48=%016lx\n", tag,
           (unsigned long)*(const ULONGLONG *)(head + 0x30),
           (unsigned long)*(const ULONGLONG *)(head + 0x38),
           (unsigned long)*(const ULONGLONG *)(head + 0x40),
           (unsigned long)*(const ULONGLONG *)(head + 0x48) );
}

/* Arm-3 probe 2 (s229): real XAML IReferenceTracker face on the
 * ApplicationData/ApplicationDataContainer objects, mirroring the singleton
 * in dlls/wintypes/propertyset.c. The 0x80131506
 * TryGetOrCreateObjectForComInstanceInternal fatal survives the projection
 * face (s227d) and the heap-reserve grow (s228): CoreCLR's
 * TrackerObjectManager::AfterWrapperCreated reads the composite slot 0 as a
 * packed ComVirtualMethodData header and refetches chunk+0x38 (slot 7
 * AddRefFromTrackerSource) from the shader heap region (base
 * 0x6fff00000000, first page unmapped under wine: FIRST_CHANCE_AV
 * rax=0x6fff00000002, rip load 0x6fff0000003b, 35 fatal cycles per gate).
 * With a real face the QI lands on this image-resident vtable and the
 * heap-chunk refetch is never taken. Slot order per
 * windows.ui.xaml.hosting.referencetracker.h: 0-2 IUnknown, 3 Connect,
 * 4 Disconnect, 5 FindTrackerTargets, 6 GetReferenceTrackerManager,
 * 7 AddRefFromTrackerSource, 8 ReleaseFromTrackerSource, 9 Peg. */

/* CoreRT (.NET Native) RCW: failing the {11d3b13a} query makes the projection glue
 * store the raw pointer as a managed reference and the GC then walks into the Wine
 * vtable (failfast c0000005 at mrt100_app+0x727d0).  Answer it through combase's
 * shared per-object tracker face (CoreCLR ComWrappers tolerates the face, so the
 * WhatsApp lane keeps gating). */
extern HRESULT WINAPI RoapiGetTrackerFace( void *owner, INT32 type, UINT32 count, void **out );
extern HRESULT WINAPI RoapiGetTrackerManager( void **out );

struct appdata_tracker;

struct appdata_tracker_vtbl
{
    HRESULT (WINAPI *QueryInterface)( struct appdata_tracker *iface, REFIID iid, void **out );
    ULONG (WINAPI *AddRef)( struct appdata_tracker *iface );
    ULONG (WINAPI *Release)( struct appdata_tracker *iface );
    HRESULT (WINAPI *ConnectFromTrackerSource)( struct appdata_tracker *iface );
    HRESULT (WINAPI *DisconnectFromTrackerSource)( struct appdata_tracker *iface, int disconnect_type );
    HRESULT (WINAPI *FindTrackerTargets)( struct appdata_tracker *iface, void *callback );
    HRESULT (WINAPI *GetReferenceTrackerManager)( struct appdata_tracker *iface, void **manager );
    HRESULT (WINAPI *AddRefFromTrackerSource)( struct appdata_tracker *iface );
    HRESULT (WINAPI *ReleaseFromTrackerSource)( struct appdata_tracker *iface );
    HRESULT (WINAPI *PegFromTrackerSource)( struct appdata_tracker *iface );
};

/* Two ABIs share one object (RoapiGetTrackerFace precedent): standard COM
 * callers read [obj] -> vtbl; CoreRT's MCG glue reads the tracker slots FLAT
 * ([obj+8k], k = IReferenceTracker method index incl. IUnknown).  Shared-
 * Library's RCWWalker.Initialize reads [obj+0x30] and calls it as
 * (iface, &gcManager), then InitializeImpl + an unconditional McgMarshal
 * .ComRelease the result — flat slot 6 must write a valid manager object or
 * the runtime ComReleases stack garbage (SharedLibrary+0x82828b AV ->
 * failfast 0x1007).  [obj+0x38] (AddRefFromTrackerSource) is also called
 * flat directly.  A tiny {vtbl, ref} pair leaves [obj+0x30] pointing at
 * unrelated .data bytes. */
struct appdata_tracker
{
    const struct appdata_tracker_vtbl *vtbl;                              /* [obj+0x00] k0 */
    ULONG (WINAPI *flat_addref)( struct appdata_tracker * );              /* [obj+0x08] k1 */
    ULONG (WINAPI *flat_release)( struct appdata_tracker * );             /* [obj+0x10] k2 */
    HRESULT (WINAPI *flat_connect)( struct appdata_tracker * );           /* [obj+0x18] k3 */
    HRESULT (WINAPI *flat_disconnect)( struct appdata_tracker *, int );   /* [obj+0x20] */
    HRESULT (WINAPI *flat_find)( struct appdata_tracker *, void * );      /* [obj+0x28] */
    HRESULT (WINAPI *flat_get_manager)( struct appdata_tracker *, void ** ); /* [obj+0x30] */
    HRESULT (WINAPI *flat_addref_src)( struct appdata_tracker * );        /* [obj+0x38] */
    HRESULT (WINAPI *flat_release_src)( struct appdata_tracker * );       /* [obj+0x40] */
    HRESULT (WINAPI *flat_peg)( struct appdata_tracker * );               /* [obj+0x48] */
    void *manager;
    LONG ref;
};

static HRESULT WINAPI tracker_QueryInterface( struct appdata_tracker *iface, REFIID iid, void **out )
{
    *out = NULL;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        *out = iface;
        InterlockedIncrement( &iface->ref );
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG WINAPI tracker_AddRef( struct appdata_tracker *iface )
{
    return InterlockedIncrement( &iface->ref );
}

static ULONG WINAPI tracker_Release( struct appdata_tracker *iface )
{
    return InterlockedDecrement( &iface->ref );
}

static HRESULT WINAPI tracker_ConnectFromTrackerSource( struct appdata_tracker *iface )
{
    TRACE( "tracker %p connect\n", iface );
    return S_OK;
}

static HRESULT WINAPI tracker_DisconnectFromTrackerSource( struct appdata_tracker *iface, int disconnect_type )
{
    TRACE( "tracker %p disconnect type %d\n", iface, disconnect_type );
    return S_OK;
}

static HRESULT WINAPI tracker_FindTrackerTargets( struct appdata_tracker *iface, void *callback )
{
    TRACE( "tracker %p find targets\n", iface );
    return S_OK; /* no tracked targets from a builtin data object */
}

static HRESULT WINAPI tracker_GetReferenceTrackerManager( struct appdata_tracker *iface, void **manager )
{
    static void *shared_manager;

    TRACE( "tracker %p get manager\n", iface );
    if (!manager) return E_POINTER;
    if (!iface->manager)
    {
        HRESULT hr = RoapiGetTrackerManager( &iface->manager );
        if (FAILED( hr )) return hr;
        if (InterlockedCompareExchangePointer( &shared_manager, iface->manager, NULL ))
            iface->manager = shared_manager; /* lost the race, share one */
    }
    *manager = iface->manager;
    return S_OK;
}

static HRESULT WINAPI tracker_AddRefFromTrackerSource( struct appdata_tracker *iface )
{
    InterlockedIncrement( &iface->ref );
    return S_OK;
}

static HRESULT WINAPI tracker_ReleaseFromTrackerSource( struct appdata_tracker *iface )
{
    wrdump( "relfs" );
    InterlockedDecrement( &iface->ref );
    return S_OK;
}

static HRESULT WINAPI tracker_PegFromTrackerSource( struct appdata_tracker *iface )
{
    TRACE( "tracker %p peg\n", iface );
    return S_OK;
}

static const struct appdata_tracker_vtbl appdata_tracker_vtbl =
{
    tracker_QueryInterface,
    tracker_AddRef,
    tracker_Release,
    tracker_ConnectFromTrackerSource,
    tracker_DisconnectFromTrackerSource,
    tracker_FindTrackerTargets,
    tracker_GetReferenceTrackerManager,
    tracker_AddRefFromTrackerSource,
    tracker_ReleaseFromTrackerSource,
    tracker_PegFromTrackerSource,
};

/* Process-wide singleton: the XAML tracker contract for builtin data objects
 * is satisfied by no-op connect/disconnect/refcount hooks, per-object state
 * is not needed. Shared by the ApplicationData and ApplicationDataContainer
 * faces (propertyset precedent).  The flat slots mirror vtbl[3..9] so the
 * MCG's flat reads land on the same handlers, with flat slot 6 handing back
 * the shared combase IReferenceTrackerManager. */
static struct appdata_tracker appdata_tracker = {
    &appdata_tracker_vtbl,
    tracker_AddRef,
    tracker_Release,
    tracker_ConnectFromTrackerSource,
    tracker_DisconnectFromTrackerSource,
    tracker_FindTrackerTargets,
    tracker_GetReferenceTrackerManager,
    tracker_AddRefFromTrackerSource,
    tracker_ReleaseFromTrackerSource,
    tracker_PegFromTrackerSource,
    NULL,
    1,
};


/* Arm-3 probe 4 (s232): bounded per-cycle QI(iid) census on the appdata
 * chain (first 50, object-tagged). s232: the single E_NOINTERFACE was
 * {5c13e51c-4f32-4726-a3fd-f3edd63da3a0} = IApplicationDataGetForApplication
 * (GetForApp) on the appdata object; probe 5 answers it. */
static LONG qi_log_count;

static void qi_log_record( REFIID iid, HRESULT hr, const char *obj )
{
    LONG n = InterlockedIncrement( &qi_log_count );

    if (n <= 50)
        TRACE( "obj=%s iid=%s hr=%08lx\n", obj, wine_dbgstr_guid( iid ), (unsigned long)hr );

    /* Arm-3 probe 7 (s237): writer trace of the composite wrapper block at
     * the pinned heap-head base. Dump base+0x30..0x48 on the first 8 QIs,
     * tagged by the obj stage (entry/post-face/pre-AV). Census separates:
     * (a) all-zero never-written, (b) 0x6fff.. head-page pointers,
     * (c) value changes across tags = written-then-raced. */
    if (n <= 8)
    {
        static const char *const head = (const char *)0x6fff00000000;
        if (is_readable_ptr( head, 0x50 ))
        {
            TRACE( "n=%ld tag=%s w30=%016lx w38=%016lx w40=%016lx w48=%016lx\n",
                   n, obj, (unsigned long)*(const ULONGLONG *)(head + 0x30),
                   (unsigned long)*(const ULONGLONG *)(head + 0x38),
                   (unsigned long)*(const ULONGLONG *)(head + 0x40),
                   (unsigned long)*(const ULONGLONG *)(head + 0x48) );
        }
    }
    if (n == 50)
        wrdump( "n50" );
}

/* Arm-3 probe 5 (s233): Windows.Storage.IApplicationDataGetForApplication
 * (GetForApp) face. No SDK header in-tree defines the IID; projection
 * contract = IUnknown 3 + IInspectable 3 + GetForApp. */
static const GUID IID_IApplicationDataGetForApplication =
{ 0x5c13e51c, 0x4f32, 0x4726, {0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0} };

/* Computed-GUID family identifiers these projections answer with (kept as
 * file-scope constants so the winrt_type face tables can point at them). */
static const GUID IID_asyncop_storagefolder_local =
    { 0x6be9e7d7, 0xe83a, 0x5cbc, { 0x80, 0x2c, 0x17, 0x68, 0x96, 0x0b, 0x52, 0xc3 } };
static const GUID IID_asyncop_storagefile_local =
    { 0x5e52f8ce, 0xaced, 0x5a42, { 0x95, 0xb4, 0xf6, 0x74, 0xdd, 0x84, 0x88, 0x5e } };
static const GUID IID_mapview_container_local =
    { 0x5b6c5a37, 0x9f03, 0x5183, { 0x9e, 0x41, 0x3b, 0x26, 0x49, 0x1c, 0x77, 0x9a } };
static const GUID IID_iterable_kvp_container =
    { 0xa785be1d, 0x159e, 0x5026, { 0x95, 0x57, 0xaf, 0x43, 0x3a, 0x22, 0x59, 0x22 } };
static const GUID IID_iterable_kvp_container_appsdk =
    { 0xa785be1d, 0x159e, 0x53ad, { 0x95, 0x53, 0x59, 0x8b, 0x03, 0xdc, 0xa0, 0x48 } };
static const GUID IID_iterable_storagefile_local =
    { 0x9ac00304, 0x83ea, 0x5688, { 0x87, 0xb6, 0xae, 0x38, 0xaa, 0xb6, 0x5d, 0x0b } };
static const GUID IID_iterator_storagefile_real =
    { 0x43e29f53, 0x0298, 0x55aa, { 0xa6, 0xc8, 0x4e, 0xdd, 0x32, 0x3d, 0x95, 0x98 } };
static const GUID IID_asyncop_prog_u32_u32 =
    { 0xeccb574a, 0xc684, 0x5572, { 0xa6, 0x79, 0x6b, 0x08, 0x42, 0xcf, 0xb5, 0x7f } };
static const GUID IID_asyncop_prog_ibuffer_u32 =
    { 0xd26b2819, 0x897f, 0x5c7d, { 0x84, 0xd6, 0x56, 0xd7, 0x96, 0x56, 0x14, 0x31 } };
static const GUID IID_asyncop_boolean =
    { 0xcdb5efb3, 0x5788, 0x509d, { 0x9b, 0xe1, 0x71, 0xcc, 0xb8, 0xa3, 0x36, 0x2a } };
static const GUID IID_asyncop_ras =
    { 0x430ecece, 0x1418, 0x5d19, { 0x81, 0xb2, 0x5d, 0xdb, 0x38, 0x16, 0x03, 0xcc } };
static const GUID IID_asyncop_storageitem =
    { 0x5fc9c137, 0xebb7, 0x5e6c, { 0x9c, 0xba, 0x68, 0x6f, 0x2e, 0xc2, 0xb0, 0xbb } };

/* Shared tracker-face hook: RoapiGetTrackerFace keyed on the flat base slot
 * (object address), matching the per-object owner the old QIs passed. */
static HRESULT WINAPI applicationdata_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
        return RoapiGetTrackerFace( obj->base, 20, 0, out );
    if (out) *out = NULL;
    return E_NOINTERFACE;
}

struct IApplicationDataGetForApplication;

struct IApplicationDataGetForApplicationVtbl
{
    HRESULT (WINAPI *QueryInterface)( struct IApplicationDataGetForApplication *iface, REFIID iid, void **out );
    ULONG (WINAPI *AddRef)( struct IApplicationDataGetForApplication *iface );
    ULONG (WINAPI *Release)( struct IApplicationDataGetForApplication *iface );
    HRESULT (WINAPI *GetIids)( struct IApplicationDataGetForApplication *iface, ULONG *count, IID **iids );
    HRESULT (WINAPI *GetRuntimeClassName)( struct IApplicationDataGetForApplication *iface, HSTRING *name );
    HRESULT (WINAPI *GetTrustLevel)( struct IApplicationDataGetForApplication *iface, TrustLevel *level );
    HRESULT (WINAPI *GetForApp)( struct IApplicationDataGetForApplication *iface, HSTRING app_name, struct IApplicationData **value );
};

struct IApplicationDataGetForApplication
{
    const struct IApplicationDataGetForApplicationVtbl *lpVtbl;
};

static HRESULT WINAPI application_data_QueryInterface( IApplicationData *iface, REFIID iid, void **out );
static HRESULT WINAPI container_QueryInterface( IApplicationDataContainer *iface, REFIID iid, void **out );
static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out );

/* CoreCLR's ComWrappers shader reads IInspectable::GetIids output as an array of
 * ComInterfaceEntry pairs (vtable-first layout, matching the runtime's
 * sequential struct { void** Vtable; Guid* IID; }). */
struct com_interface_entry
{
    void **vtable;
    IID   *iid;
};

static const struct winrt_type application_data_statics_type;

struct application_data_statics
{
    IActivationFactory IActivationFactory_iface;
    IApplicationDataStatics IApplicationDataStatics_iface;
    struct winrt_obj core;
    struct com_interface_entry *iids_cache; /* stable GetIids pair array, see factory_GetIids */
    ULONG iids_count;
};

static HRESULT WINAPI application_data_factory_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        *out = &appdata_tracker;
        InterlockedIncrement( &appdata_tracker.ref );
        return S_OK;
    }
    if (out) *out = NULL;
    return E_NOINTERFACE;
}

static inline struct application_data_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct application_data_statics, IActivationFactory_iface );
}

static HRESULT WINAPI factory_qi_impl( IActivationFactory *iface, REFIID iid, void **out )
{
    struct application_data_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct application_data_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct application_data_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static const struct IActivationFactoryVtbl factory_vtbl;
static const struct IApplicationDataStaticsVtbl application_data_statics_vtbl;

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    /* CoreCLR's ComWrappers shader reads the output as ComInterfaceEntry pairs
     * (vtable-first); with E_NOTIMPL it falls back and the first RCW built in
     * the process (this activation factory face) seeds the shader's per-IID-set
     * cache with a bare layout, flowing into get_Values slot decode. Hand back
     * one stable pair array per singleton: {factory vtbl, IActivationFactory} +
     * {statics vtbl, IApplicationDataStatics}. */
    struct application_data_statics *impl = impl_from_IActivationFactory( iface );
    TRACE( "iface %p, iid_count %p, iids %p.\n", iface, iid_count, iids );

    if (iid_count) *iid_count = 3; /* filled on the (NULL, NULL) probe itself */
    if (!impl->iids_cache)
    {
        struct com_interface_entry entries[] =
        {
            { (void **)&factory_vtbl, (IID *)&IID_IActivationFactory },
            { (void **)&application_data_statics_vtbl, (IID *)&IID_IApplicationDataStatics },
            { (void **)&appdata_tracker_vtbl, (IID *)&IID_IReferenceTracker_wine },
        };
        struct com_interface_entry *array = CoTaskMemAlloc( sizeof( entries ) );
        if (!array) return E_OUTOFMEMORY;
        memcpy( array, entries, sizeof( entries ) );
        impl->iids_cache = array;
        impl->iids_count = ARRAY_SIZE( entries );
    }

    if (iid_count) *iid_count = impl->iids_count;
    if (iids) *iids = (IID *)impl->iids_cache;
    return S_OK;
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "iface %p, instance %p stub!\n", iface, instance );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl factory_vtbl =
{
    factory_QueryInterface,
    factory_AddRef,
    factory_Release,
    /* IInspectable methods */
    factory_GetIids,
    factory_GetRuntimeClassName,
    factory_GetTrustLevel,
    /* IActivationFactory methods */
    factory_ActivateInstance,
};

static const struct winrt_flat_face_entry application_data_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct application_data_statics, IActivationFactory_iface ) },
    { &IID_IApplicationDataStatics, offsetof( struct application_data_statics, IApplicationDataStatics_iface ) },
};
static const struct winrt_type application_data_statics_type =
{
    "Windows.Storage.ApplicationData",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    application_data_statics_faces, ARRAY_SIZE( application_data_statics_faces ),
};

struct data_changed_entry;

static const struct winrt_type application_data_type;

struct application_data
{
    IApplicationData IApplicationData_iface;
    IApplicationData2 IApplicationData2_iface;
    IApplicationData3 IApplicationData3_iface;
    IApplicationDataMethods IApplicationDataMethods_iface;
    struct IApplicationDataGetForApplication IApplicationDataGetForApplication_iface;
    struct winrt_obj core;
    struct com_interface_entry *iids_cache; /* stable GetIids pair array, see factory_GetIids */
    ULONG iids_count;
    struct data_changed_entry *handlers;    /* DataChanged registrations, see application_data_fire_data_changed */
    LONG next_data_changed_token;
    UINT32 version;
};

static inline struct application_data *impl_from_IApplicationData( IApplicationData *iface )
{
    return CONTAINING_RECORD( iface, struct application_data, IApplicationData_iface );
}

static inline struct application_data *impl_from_IApplicationData2( IApplicationData2 *iface )
{
    return CONTAINING_RECORD( iface, struct application_data, IApplicationData2_iface );
}

static inline struct application_data *impl_from_IApplicationData3( IApplicationData3 *iface )
{
    return CONTAINING_RECORD( iface, struct application_data, IApplicationData3_iface );
}

static inline struct application_data *impl_from_IApplicationDataMethods( IApplicationDataMethods *iface )
{
    return CONTAINING_RECORD( iface, struct application_data, IApplicationDataMethods_iface );
}

static const struct IApplicationDataVtbl application_data_vtbl;
static const struct IApplicationData2Vtbl application_data2_vtbl;
static const struct IApplicationData3Vtbl application_data3_vtbl;
static const struct IApplicationDataMethodsVtbl application_data_methods_vtbl;
static const struct IApplicationDataGetForApplicationVtbl application_data_getforapp_vtbl;

static void WINAPI application_data_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct application_data, core ) );
}

static const GUID * const application_data_rejects[] =
{
    &IID_IApplicationDataGetForApplication,
};
static const struct winrt_flat_face_entry application_data_faces[] =
{
    { &IID_IApplicationData, offsetof( struct application_data, IApplicationData_iface ) },
    { &IID_IApplicationData2, offsetof( struct application_data, IApplicationData2_iface ) },
    { &IID_IApplicationData3, offsetof( struct application_data, IApplicationData3_iface ) },
    { &IID_IApplicationDataMethods, offsetof( struct application_data, IApplicationDataMethods_iface ) },
};
static const struct winrt_type application_data_type =
{
    "Windows.Storage.ApplicationData",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, application_data_destroy, application_data_rejects, ARRAY_SIZE( application_data_rejects ),
    application_data_faces, ARRAY_SIZE( application_data_faces ),
};

static HRESULT WINAPI application_data_qi_impl( IApplicationData *iface, REFIID iid, void **out )
{
    struct application_data *impl = impl_from_IApplicationData( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI application_data_AddRef( IApplicationData *iface )
{
    struct application_data *impl = impl_from_IApplicationData( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI application_data_Release( IApplicationData *iface )
{
    struct application_data *impl = impl_from_IApplicationData( iface );
    ULONG ref = winrt_obj_release( &impl->core );

    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI application_data_GetIids( IApplicationData *iface, ULONG *iid_count, IID **iids )
{
    /* Shader pair-array contract, see container_GetIids: with E_NOTIMPL the
     * CoreCLR ComWrappers shader decodes get_LocalSettings off the property
     * face ComVirtualMethodData and the ApplicationDataContainer RCW chain
     * from LocalSettings faults (0x80131506 failfast). */
    struct application_data *impl = impl_from_IApplicationData( iface );

    /* xamlwave9 contract: CoreCLR probes the count with (NULL, NULL), frees
     * that array, then consumes the array returned by the following call -
     * so every call must hand back ONE stable block (factory iids_cache /
     * propertyset precedent), allocated on the count probe. */
    TRACE( "iface %p, iid_count %p, iids %p.\n", iface, iid_count, iids );

    if (!impl->iids_cache)
    {
        static const struct com_interface_entry entries[] =
        {
            { (void **)&application_data_vtbl, (IID *)&IID_IApplicationData },
            { (void **)&application_data2_vtbl, (IID *)&IID_IApplicationData2 },
            { (void **)&application_data_methods_vtbl, (IID *)&IID_IApplicationDataMethods },
        };
        struct com_interface_entry *array = CoTaskMemAlloc( sizeof( entries ) );
        if (!array) return E_OUTOFMEMORY;
        memcpy( array, entries, sizeof( entries ) );
        impl->iids_cache = array;
        impl->iids_count = ARRAY_SIZE( entries );
    }
    if (iid_count) *iid_count = impl->iids_count;
    if (iids) *iids = (IID *)impl->iids_cache;
    return S_OK;
}

static HRESULT WINAPI application_data_GetRuntimeClassName( IApplicationData *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.ApplicationData", 31, class_name );
}

static HRESULT WINAPI application_data_GetTrustLevel( IApplicationData *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI application_data_get_Version( IApplicationData *iface, UINT32 *value )
{
    struct application_data *impl = impl_from_IApplicationData( iface );
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->version;
    return S_OK;
}

static const struct winrt_type set_version_action_type;

struct set_version_action
{
    IAsyncAction IAsyncAction_iface;
    IAsyncInfo IAsyncInfo_iface;
    struct winrt_obj core;
    IAsyncActionCompletedHandler *handler;
};

static void WINAPI set_version_action_destroy( struct winrt_obj *obj )
{
    struct set_version_action *impl = CONTAINING_RECORD( obj, struct set_version_action, core );

    if (impl->handler) IAsyncActionCompletedHandler_Release( impl->handler );
    free( impl );
}

static const GUID * const set_version_action_rejects[] =
{
    &IID_IReferenceTracker_wine,
};
static const struct winrt_flat_face_entry set_version_action_faces[] =
{
    { &IID_IAsyncAction, offsetof( struct set_version_action, IAsyncAction_iface ) },
    { &IID_IAsyncInfo, offsetof( struct set_version_action, IAsyncInfo_iface ) },
};
static const struct winrt_type set_version_action_type =
{
    "Windows.Foundation.IAsyncAction",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, set_version_action_destroy, set_version_action_rejects, ARRAY_SIZE( set_version_action_rejects ),
    set_version_action_faces, ARRAY_SIZE( set_version_action_faces ),
};

static inline struct set_version_action *sva_from_IAsyncAction( IAsyncAction *iface )
{
    return CONTAINING_RECORD( iface, struct set_version_action, IAsyncAction_iface );
}
static inline struct set_version_action *sva_from_IAsyncInfo( IAsyncInfo *iface )
{
    return CONTAINING_RECORD( iface, struct set_version_action, IAsyncInfo_iface );
}

static HRESULT WINAPI sva_QueryInterface( IAsyncAction *iface, REFIID iid, void **out )
{
    struct set_version_action *impl = sva_from_IAsyncAction( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI sva_AddRef( IAsyncAction *iface )
{
    struct set_version_action *impl = sva_from_IAsyncAction( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI sva_Release( IAsyncAction *iface )
{
    struct set_version_action *impl = sva_from_IAsyncAction( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI sva_GetIids( IAsyncAction *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI sva_GetRuntimeClassName( IAsyncAction *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.IAsyncAction", 31, name );
}

static HRESULT WINAPI sva_GetTrustLevel( IAsyncAction *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI sva_put_Completed( IAsyncAction *iface, IAsyncActionCompletedHandler *handler )
{
    struct set_version_action *impl = sva_from_IAsyncAction( iface );
    if (impl->handler) IAsyncActionCompletedHandler_Release( impl->handler );
    impl->handler = handler;
    if (handler)
    {
        IAsyncActionCompletedHandler_AddRef( handler );
        IAsyncActionCompletedHandler_Invoke( handler, iface, Completed );
    }
    return S_OK;
}

static HRESULT WINAPI sva_get_Completed( IAsyncAction *iface, IAsyncActionCompletedHandler **handler )
{
    struct set_version_action *impl = sva_from_IAsyncAction( iface );
    if (!handler) return E_POINTER;
    *handler = impl->handler;
    if (*handler) IAsyncActionCompletedHandler_AddRef( *handler );
    return S_OK;
}

static HRESULT WINAPI sva_GetResults( IAsyncAction *iface ) { return S_OK; }

static const struct IAsyncActionVtbl sva_vtbl =
{
    sva_QueryInterface,
    sva_AddRef,
    sva_Release,
    sva_GetIids,
    sva_GetRuntimeClassName,
    sva_GetTrustLevel,
    sva_put_Completed,
    sva_get_Completed,
    sva_GetResults,
};

static HRESULT WINAPI sva_info_QueryInterface( IAsyncInfo *iface, REFIID iid, void **out )
{
    return sva_QueryInterface( &sva_from_IAsyncInfo( iface )->IAsyncAction_iface, iid, out );
}
static ULONG WINAPI sva_info_AddRef( IAsyncInfo *iface )
{
    return sva_AddRef( &sva_from_IAsyncInfo( iface )->IAsyncAction_iface );
}
static ULONG WINAPI sva_info_Release( IAsyncInfo *iface )
{
    return sva_Release( &sva_from_IAsyncInfo( iface )->IAsyncAction_iface );
}
static HRESULT WINAPI sva_info_GetIids( IAsyncInfo *iface, ULONG *count, IID **iids )
{
    return sva_GetIids( &sva_from_IAsyncInfo( iface )->IAsyncAction_iface, count, iids );
}
static HRESULT WINAPI sva_info_GetRuntimeClassName( IAsyncInfo *iface, HSTRING *name )
{
    return sva_GetRuntimeClassName( &sva_from_IAsyncInfo( iface )->IAsyncAction_iface, name );
}
static HRESULT WINAPI sva_info_GetTrustLevel( IAsyncInfo *iface, TrustLevel *level )
{
    return sva_GetTrustLevel( &sva_from_IAsyncInfo( iface )->IAsyncAction_iface, level );
}
static HRESULT WINAPI sva_info_get_Id( IAsyncInfo *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI sva_info_get_Status( IAsyncInfo *iface, AsyncStatus *status ) { if (status) *status = Completed; return S_OK; }
static HRESULT WINAPI sva_info_get_ErrorCode( IAsyncInfo *iface, HRESULT *err ) { if (err) *err = S_OK; return S_OK; }
static HRESULT WINAPI sva_info_Cancel( IAsyncInfo *iface ) { return S_OK; }
static HRESULT WINAPI sva_info_Close( IAsyncInfo *iface ) { return S_OK; }

static const struct IAsyncInfoVtbl sva_info_vtbl =
{
    sva_info_QueryInterface,
    sva_info_AddRef,
    sva_info_Release,
    sva_info_GetIids,
    sva_info_GetRuntimeClassName,
    sva_info_GetTrustLevel,
    sva_info_get_Id,
    sva_info_get_Status,
    sva_info_get_ErrorCode,
    sva_info_Cancel,
    sva_info_Close,
};

static HRESULT WINAPI application_data_SetVersionAsync( IApplicationData *iface, UINT32 version, IApplicationDataSetVersionHandler *handler,
                                                        IAsyncAction **operation )
{
    struct application_data *impl = impl_from_IApplicationData( iface );
    struct set_version_action *act;

    TRACE( "iface %p, version %u, handler %p, operation %p.\n", iface, version, handler, operation );
    if (!operation) return E_POINTER;
    if (!(act = calloc( 1, sizeof(*act) ))) return E_OUTOFMEMORY;
    act->IAsyncAction_iface.lpVtbl = &sva_vtbl;
    act->IAsyncInfo_iface.lpVtbl = &sva_info_vtbl;
    winrt_obj_init_flat( &act->core, &set_version_action_type, &act->IAsyncAction_iface );
    impl->version = version;
    *operation = &act->IAsyncAction_iface;
    return S_OK;
}

static HRESULT WINAPI application_data_ClearAllAsync( IApplicationData *iface, IAsyncAction **operation )
{
    FIXME( "iface %p, operation %p stub!\n", iface, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI application_data_ClearAsync( IApplicationData *iface, ApplicationDataLocality locality, IAsyncAction **operation )
{
    FIXME( "iface %p, %d locality, operation %p stub!\n", iface, locality, operation );
    return E_NOTIMPL;
}

/* DataChanged registrations on the Current singleton. Single-process scope:
 * handlers added via add_DataChanged fire in-process when this process writes
 * through LocalSettings/RoamingSettings Values::Insert (and on explicit
 * SignalDataChanged). Real UWP fires across processes on the settings
 * container change; here the registry is the shared store and the fan-out is
 * process-local (documented limitation). Push list, walk under no lock: the
 * appdata chain is exercised from the UI thread. */
struct data_changed_entry
{
    ITypedEventHandler_ApplicationData_IInspectable *handler;
    EventRegistrationToken token;
    struct data_changed_entry *next;
};

static void application_data_fire_data_changed( struct application_data *impl )
{
    struct data_changed_entry *entry;

    for (entry = impl->handlers; entry; entry = entry->next)
        ITypedEventHandler_ApplicationData_IInspectable_Invoke( entry->handler,
                                                                &impl->IApplicationData_iface, NULL );
}

/* ---- per-package identity + settings persistence -----------------------
 *
 * Package key = GetCurrentPackageFamilyName (resolved from AppxManifest
 * auto-identity and AppModel registry). Unpackaged fallback = exe base name
 * without extension, mirroring the %LOCALAPPDATA%\<exe> convention.
 *
 * Settings containers persist to HKCU\Software\<key>\Settings (Local) and
 * ...\RoamingSettings (Roaming) as
 *   String -> REG_SZ
 *   Boolean/UInt8/Int16/UInt16/Int32/UInt32 -> REG_DWORD
 *   Int64/UInt64/DateTime/TimeSpan -> REG_QWORD (decoded back as Int64)
 *   Single/Double/Char16/Guid -> REG_BINARY (decoded back by size)
 * Composite (Inspectable) values stay in-memory only. Load-on-first-touch:
 * every fresh Values map (one per get_Values call, see container_get_Values)
 * reads the whole key; every Insert writes through immediately. */

static void get_package_name( WCHAR *buf, DWORD size )
{
    WCHAR path[MAX_PATH], *p;
    UINT32 pkg_len = size;
    DWORD len;

    if (GetCurrentPackageFamilyName( &pkg_len, buf ) == ERROR_SUCCESS && buf[0])
    {
        TRACE( "get_package_name family %s\n", debugstr_w(buf) );
        return;
    }
    TRACE( "get_package_name family lookup failed, falling back to exe name\n" );

    len = GetModuleFileNameW( NULL, path, ARRAY_SIZE(path) );
    if (!len || len >= ARRAY_SIZE(path))
    {
        lstrcpynW( buf, L"Windows", size );
        return;
    }
    if ((p = wcsrchr( path, L'\\' ))) p++;
    else p = path;
    lstrcpynW( buf, p, size );
    if ((p = wcsrchr( buf, L'.' )) && p > buf) *p = 0; /* strip .exe */
}

static void settings_subkey( ApplicationDataLocality locality, WCHAR *buf, DWORD size )
{
    WCHAR name[MAX_PATH];

    get_package_name( name, ARRAY_SIZE(name) );
    lstrcpynW( buf, L"Software\\", size );
    lstrcatW( buf, name );
    lstrcatW( buf, locality == ApplicationDataLocality_Roaming ? L"\\RoamingSettings" : L"\\Settings" );
}

static HRESULT property_value_statics( IPropertyValueStatics **out )
{
    static IPropertyValueStatics *cache;
    HSTRING class_id;
    HRESULT hr;

    if (cache)
    {
        *out = cache;
        return S_OK;
    }
    if (FAILED(hr = WindowsCreateString( RuntimeClass_Windows_Foundation_PropertyValue,
                                         ARRAY_SIZE(RuntimeClass_Windows_Foundation_PropertyValue) - 1,
                                         &class_id ))) return hr;
    hr = RoGetActivationFactory( class_id, &IID_IPropertyValueStatics, (void **)&cache );
    WindowsDeleteString( class_id );
    if (FAILED(hr)) return hr;
    *out = cache;
    return S_OK;
}

/* Box a registry value into the WinRT type the map contract expects. */
static HRESULT reg_value_box( IPropertyValueStatics *statics, DWORD type, const BYTE *data, DWORD len,
                              IInspectable **out )
{
    switch (type)
    {
    case REG_SZ:
    {
        HSTRING str = NULL;
        HRESULT hr2;
        if (FAILED(hr2 = WindowsCreateString( (const WCHAR *)data, wcslen((const WCHAR *)data), &str )))
            return hr2;
        hr2 = IPropertyValueStatics_CreateString( statics, str, out );
        WindowsDeleteString( str );
        return hr2;
    }
    case REG_DWORD:
    {
        DWORD v;
        if (len < sizeof(v)) return E_FAIL;
        memcpy( &v, data, sizeof(v) );
        return IPropertyValueStatics_CreateInt32( statics, (INT32)v, out );
    }
    case REG_QWORD:
    {
        INT64 v;
        if (len < sizeof(v)) return E_FAIL;
        memcpy( &v, data, sizeof(v) );
        return IPropertyValueStatics_CreateInt64( statics, v, out );
    }
    case REG_BINARY:
    {
        if (len == 1)
        {
            if (!data[0]) return IPropertyValueStatics_CreateBoolean( statics, FALSE, out );
            return IPropertyValueStatics_CreateBoolean( statics, TRUE, out );
        }
        if (len == sizeof(WCHAR))
        {
            WCHAR c;
            memcpy( &c, data, sizeof(c) );
            return IPropertyValueStatics_CreateChar16( statics, c, out );
        }
        if (len == sizeof(FLOAT))
        {
            FLOAT f;
            memcpy( &f, data, sizeof(f) );
            return IPropertyValueStatics_CreateSingle( statics, f, out );
        }
        if (len == sizeof(DOUBLE))
        {
            DOUBLE d;
            memcpy( &d, data, sizeof(d) );
            return IPropertyValueStatics_CreateDouble( statics, d, out );
        }
        if (len == sizeof(GUID))
        {
            GUID g;
            memcpy( &g, data, sizeof(g) );
            return IPropertyValueStatics_CreateGuid( statics, g, out );
        }
        break;
    }
    }
    return E_FAIL;
}

/* The IPropertySet C face exposes only the six IInspectable slots; the map
 * methods live in slots 6-12 of the merged face (IMap<HSTRING,IInspectable>
 * layout, wintypes propertyset precedent). Cast to the map face to reach them. */
#define IMAPFACE(p) ((IMap_HSTRING_IInspectable *)(p))

static void reg_load_values( HKEY hkey, IPropertySet *map )
{
    IPropertyValueStatics *statics = NULL;
    WCHAR name[256];
    BYTE data[512];
    DWORD i, namelen, dlen, type;
    LONG status;

    if (FAILED(property_value_statics(&statics))) return;

    for (i = 0; ; i++)
    {
        IInspectable *box = NULL;
        HSTRING key = NULL;

        namelen = ARRAY_SIZE(name);
        dlen = sizeof(data);
        type = 0;
        if ((status = RegEnumValueW( hkey, i, name, &namelen, NULL, &type, data, &dlen )) != ERROR_SUCCESS)
        {
            TRACE( "load: enum %lu status %ld\n", i, status );
            break;
        }
        if (type == REG_SZ)
        {
            /* RegEnumValueW reports the byte count without the terminating
             * NUL; ensure termination within the buffer before boxing. */
            WCHAR *s = (WCHAR *)data;
            DWORD chars = dlen / sizeof(WCHAR);
            if (chars && s[chars - 1])
            {
                if (chars < ARRAY_SIZE(data) / sizeof(WCHAR)) s[chars] = 0;
                else s[ARRAY_SIZE(data) / sizeof(WCHAR) - 1] = 0;
            }
        }
        if (FAILED(reg_value_box( statics, type, data, dlen, &box )))
        {
            TRACE( "load: box value %s type %ld len %ld failed\n", debugstr_w(name), type, dlen );
            continue;
        }
        if (SUCCEEDED(WindowsCreateString( name, wcslen(name), &key )))
        {
            boolean replaced;
            HRESULT hr2 = IMap_HSTRING_IInspectable_Insert( IMAPFACE(map), key, box, &replaced );
            TRACE( "load: inserted %s type %ld hr %#lx\n", debugstr_w(name), type, hr2 );
            WindowsDeleteString( key );
        }
        IInspectable_Release( box );
    }
}

static void reg_store_value( HKEY hkey, HSTRING key, IInspectable *value )
{
    IPropertyValue *pv = NULL;
    PropertyType type;
    LONG status;

    if (FAILED(IInspectable_QueryInterface( value, &IID_IPropertyValue, (void **)&pv )))
        return; /* composite Inspectable value: in-memory only */

    if (FAILED(IPropertyValue_get_Type( pv, &type )))
    {
        IPropertyValue_Release( pv );
        return;
    }

    switch (type)
    {
    case PropertyType_String:
    {
        HSTRING s = NULL;
        if (SUCCEEDED(IPropertyValue_GetString( pv, &s )))
        {
            const WCHAR *w = WindowsGetStringRawBuffer( s, NULL );
            status = RegSetValueExW( hkey, WindowsGetStringRawBuffer( key, NULL ), 0, REG_SZ,
                                     (const BYTE *)w, (DWORD)((wcslen(w) + 1) * sizeof(WCHAR)) );
            WindowsDeleteString( s );
        }
        break;
    }
    case PropertyType_Boolean:
    {
        boolean b = FALSE;
        BYTE v;
        if (SUCCEEDED(IPropertyValue_GetBoolean( pv, &b )))
        {
            /* REG_BINARY keeps Boolean distinguishable from the integer types
             * on decode (REG_DWORD round-trips as Int32). */
            v = b ? 1 : 0;
            status = RegSetValueExW( hkey, WindowsGetStringRawBuffer(key, NULL), 0, REG_BINARY,
                                     &v, sizeof(v) );
        }
        break;
    }
    case PropertyType_UInt8:
    case PropertyType_Int16:
    case PropertyType_UInt16:
    case PropertyType_Int32:
    case PropertyType_UInt32:
    {
        INT32 v = 0;
        if (type == PropertyType_UInt8)
        {
            BYTE b;
            if (SUCCEEDED(IPropertyValue_GetUInt8( pv, &b ))) v = b;
            else break;
        }
        else if (type == PropertyType_Int16)
        {
            INT16 s;
            if (SUCCEEDED(IPropertyValue_GetInt16( pv, &s ))) v = s;
            else break;
        }
        else if (type == PropertyType_UInt16)
        {
            UINT16 u;
            if (SUCCEEDED(IPropertyValue_GetUInt16( pv, &u ))) v = u;
            else break;
        }
        else if (type == PropertyType_Int32)
        {
            if (FAILED(IPropertyValue_GetInt32( pv, &v ))) break;
        }
        else
        {
            UINT32 u = 0;
            if (SUCCEEDED(IPropertyValue_GetUInt32( pv, &u ))) v = (INT32)u;
            else break;
        }
        status = RegSetValueExW( hkey, WindowsGetStringRawBuffer(key, NULL), 0, REG_DWORD,
                                 (const BYTE *)&v, sizeof(v) );
        break;
    }
    case PropertyType_Int64:
    case PropertyType_UInt64:
    case PropertyType_DateTime:
    case PropertyType_TimeSpan:
    {
        INT64 v = 0;
        if (type == PropertyType_Int64)
        {
            if (FAILED(IPropertyValue_GetInt64( pv, &v ))) break;
        }
        else if (type == PropertyType_UInt64)
        {
            UINT64 u = 0;
            if (SUCCEEDED(IPropertyValue_GetUInt64( pv, &u ))) v = (INT64)u;
            else break;
        }
        else if (type == PropertyType_DateTime)
        {
            DateTime dt;
            if (SUCCEEDED(IPropertyValue_GetDateTime( pv, &dt ))) v = dt.UniversalTime;
            else break;
        }
        else
        {
            TimeSpan ts;
            if (SUCCEEDED(IPropertyValue_GetTimeSpan( pv, &ts ))) v = ts.Duration;
            else break;
        }
        status = RegSetValueExW( hkey, WindowsGetStringRawBuffer(key, NULL), 0, REG_QWORD,
                                 (const BYTE *)&v, sizeof(v) );
        break;
    }
    case PropertyType_Single:
    {
        FLOAT f = 0;
        if (SUCCEEDED(IPropertyValue_GetSingle( pv, &f )))
            status = RegSetValueExW( hkey, WindowsGetStringRawBuffer(key, NULL), 0, REG_BINARY,
                                     (const BYTE *)&f, sizeof(f) );
        break;
    }
    case PropertyType_Double:
    {
        DOUBLE d = 0;
        if (SUCCEEDED(IPropertyValue_GetDouble( pv, &d )))
            status = RegSetValueExW( hkey, WindowsGetStringRawBuffer(key, NULL), 0, REG_BINARY,
                                     (const BYTE *)&d, sizeof(d) );
        break;
    }
    case PropertyType_Char16:
    {
        WCHAR c = 0;
        if (SUCCEEDED(IPropertyValue_GetChar16( pv, &c )))
            status = RegSetValueExW( hkey, WindowsGetStringRawBuffer(key, NULL), 0, REG_BINARY,
                                     (const BYTE *)&c, sizeof(c) );
        break;
    }
    case PropertyType_Guid:
    {
        GUID g = {0};
        if (SUCCEEDED(IPropertyValue_GetGuid( pv, &g )))
            status = RegSetValueExW( hkey, WindowsGetStringRawBuffer(key, NULL), 0, REG_BINARY,
                                     (const BYTE *)&g, sizeof(g) );
        break;
    }
    default:
        break;
    }
    TRACE( "stored %s status %ld\n", debugstr_w( WindowsGetStringRawBuffer(key, NULL) ), status );
    (void)status;
    IPropertyValue_Release( pv );
}

/* Registry-backed IPropertySet. The live map is the wintypes PropertySet
 * (in-memory map, probe-hardened CoreCLR face); this object delegates every
 * slot to it and adds registry load-on-create + write-through on Insert /
 * Remove / Clear, plus a DataChanged poke on the owning ApplicationData.
 * Single merged face (0-14 slots, wintypes propertyset layout: IMap 6-12,
 * IObservableMap add/remove_MapChanged 13-14, IIterable consumers call slot 6
 * as First): QI of IPropertySet/IMap/IMapView/IIterable/IObservableMap all
 * return this face, matching the provider the CoreCLR shader already
 * consumed via the bare PropertySet. */
struct settings_values
{
    IPropertySet IPropertySet_iface;
    IMap_HSTRING_IInspectable IMap_iface;
    IMapView_HSTRING_IInspectable IMapView_iface;
    IIterable_IKeyValuePair_HSTRING_IInspectable IIterable_iface;
    IObservableMap_HSTRING_IInspectable IObservableMap_iface;
    IApplicationDataContainerMethods IApplicationDataContainerMethods_iface;
    struct winrt_obj core;
    ApplicationDataLocality locality;
    IPropertySet *inner;
    HKEY hkey;
    struct application_data *owner;
    struct com_interface_entry *iids_cache; /* stable GetIids pair array, see factory_GetIids */
    ULONG iids_count;
};

static inline struct settings_values *impl_from_IPropertySet( IPropertySet *iface )
{
    return CONTAINING_RECORD( iface, struct settings_values, IPropertySet_iface );
}

static inline struct settings_values *impl_from_IMap( IMap_HSTRING_IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct settings_values, IMap_iface );
}

static inline struct settings_values *impl_from_IMapView( IMapView_HSTRING_IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct settings_values, IMapView_iface );
}

static inline struct settings_values *impl_from_IIterable( IIterable_IKeyValuePair_HSTRING_IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct settings_values, IIterable_iface );
}

static inline struct settings_values *impl_from_IObservableMap( IObservableMap_HSTRING_IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct settings_values, IObservableMap_iface );
}

struct settings_vtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)( IPropertySet *iface, REFIID iid, void **out );
    ULONG (STDMETHODCALLTYPE *AddRef)( IPropertySet *iface );
    ULONG (STDMETHODCALLTYPE *Release)( IPropertySet *iface );
    HRESULT (STDMETHODCALLTYPE *GetIids)( IPropertySet *iface, ULONG *count, IID **iids );
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)( IPropertySet *iface, HSTRING *name );
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)( IPropertySet *iface, TrustLevel *level );
    HRESULT (STDMETHODCALLTYPE *Lookup)( IPropertySet *iface, HSTRING key, IInspectable **value );
    HRESULT (STDMETHODCALLTYPE *get_Size)( IPropertySet *iface, unsigned int *size );
    HRESULT (STDMETHODCALLTYPE *HasKey)( IPropertySet *iface, HSTRING key, boolean *found );
    HRESULT (STDMETHODCALLTYPE *GetView)( IPropertySet *iface, IMapView_HSTRING_IInspectable **view );
    HRESULT (STDMETHODCALLTYPE *Insert)( IPropertySet *iface, HSTRING key, IInspectable *value, boolean *replaced );
    HRESULT (STDMETHODCALLTYPE *Remove)( IPropertySet *iface, HSTRING key );
    HRESULT (STDMETHODCALLTYPE *Clear)( IPropertySet *iface );
    HRESULT (STDMETHODCALLTYPE *add_MapChanged)( IPropertySet *iface, IMapChangedEventHandler_HSTRING_IInspectable *handler,
                                                EventRegistrationToken *token );
    HRESULT (STDMETHODCALLTYPE *remove_MapChanged)( IPropertySet *iface, EventRegistrationToken token );
};

static const struct settings_vtbl *settings_inner_vt( struct settings_values *impl )
{
    return (const struct settings_vtbl *)impl->inner->lpVtbl;
}

static const struct winrt_type settings_values_type;

static void WINAPI settings_values_destroy( struct winrt_obj *obj )
{
    struct settings_values *impl = CONTAINING_RECORD( obj, struct settings_values, core );

    if (impl->hkey) RegCloseKey( impl->hkey );
    IPropertySet_Release( impl->inner );
    CoTaskMemFree( impl->iids_cache );
    free( impl );
}

static const GUID * const settings_values_rejects[] =
{
    &IID_IApplicationDataGetForApplication,
};
static const struct winrt_flat_face_entry settings_values_faces[] =
{
    { &IID_IPropertySet, offsetof( struct settings_values, IPropertySet_iface ) },
    { &IID_IMap_HSTRING_IInspectable, offsetof( struct settings_values, IMap_iface ) },
    { &IID_IMapView_HSTRING_IInspectable, offsetof( struct settings_values, IMapView_iface ) },
    { &IID_IIterable_IKeyValuePair_HSTRING_IInspectable, offsetof( struct settings_values, IIterable_iface ) },
    { &IID_IObservableMap_HSTRING_IInspectable, offsetof( struct settings_values, IObservableMap_iface ) },
};
static const struct winrt_type settings_values_type =
{
    "Windows.Foundation.Collections.PropertySet",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, settings_values_destroy, settings_values_rejects, ARRAY_SIZE( settings_values_rejects ),
    settings_values_faces, ARRAY_SIZE( settings_values_faces ),
};

static HRESULT WINAPI settings_values_QueryInterface( IPropertySet *iface, REFIID iid, void **out )
{
    TRACE( "%s\n", debugstr_a(__func__) );
    struct settings_values *impl = impl_from_IPropertySet( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI settings_values_AddRef( IPropertySet *iface )
{
    struct settings_values *impl = impl_from_IPropertySet( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI settings_values_Release( IPropertySet *iface )
{
    struct settings_values *impl = impl_from_IPropertySet( iface );
    return winrt_obj_release( &impl->core );
}

static const struct settings_vtbl settings_values_vtbl;
static const struct IApplicationDataContainerMethodsVtbl settings_methods_vtbl;

static HRESULT WINAPI settings_values_GetIids( IPropertySet *iface, ULONG *count, IID **iids )
{
    struct settings_values *impl = impl_from_IPropertySet( iface );

    TRACE( "iface %p, count %p, iids %p.\n", iface, count, iids );

    /* Fresh Guid** array per call (empty_map_view precedent): the CoreCLR
     * shader frees the probe array before consuming the next, so a cached
     * block goes dangling — the dangling read produced a zero-length
     * ComVirtualMethodData and the methods-face get_Values consumer crashed
     * in CreateVirtualMethodData (failfast 0x1007, Store SplashPage). */
    {
        static const IID *entries[] =
        {
            &IID_IPropertySet,
        };
        const IID **array = CoTaskMemAlloc( sizeof( entries ) );
        if (!array) return E_OUTOFMEMORY;
        memcpy( array, entries, sizeof( entries ) );
        /* Small count pointers (null-page scratch, see container_GetIids). */
        if (count && (uintptr_t)count >= 0x10000) *count = ARRAY_SIZE( entries );
        if (iids) *iids = (IID *)array;
    }
    return S_OK;
}

static HRESULT WINAPI settings_values_GetRuntimeClassName( IPropertySet *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Foundation.Collections.PropertySet";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI settings_values_GetTrustLevel( IPropertySet *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI settings_values_Lookup( IPropertySet *iface, HSTRING key, IInspectable **value )
{
    TRACE( "%s\n", debugstr_a(__func__) );
    struct settings_values *impl = impl_from_IPropertySet( iface );
    HRESULT hr = settings_inner_vt( impl )->Lookup( impl->inner, key, value );
    if (hr == E_BOUNDS && value)
    {
        *value = NULL;
        return S_OK;
    }
    return hr;
}

static HRESULT WINAPI settings_values_get_Size( IPropertySet *iface, unsigned int *size )
{
    TRACE( "%s\n", debugstr_a(__func__) );
    struct settings_values *impl = impl_from_IPropertySet( iface );
    HRESULT hr = settings_inner_vt( impl )->get_Size( impl->inner, size );
    TRACE( "map %p get_Size hr %#lx size %u\n", impl, hr, size ? *size : 0 );
    return hr;
}

static HRESULT WINAPI settings_values_HasKey( IPropertySet *iface, HSTRING key, boolean *found )
{
    TRACE( "%s\n", debugstr_a(__func__) );
    struct settings_values *impl = impl_from_IPropertySet( iface );
    return settings_inner_vt( impl )->HasKey( impl->inner, key, found );
}

static HRESULT WINAPI settings_values_GetView( IPropertySet *iface, IMapView_HSTRING_IInspectable **view )
{
    TRACE( "%s\n", debugstr_a(__func__) );
    struct settings_values *impl = impl_from_IPropertySet( iface );
    return settings_inner_vt( impl )->GetView( impl->inner, view );
}

static HRESULT WINAPI settings_values_Insert( IPropertySet *iface, HSTRING key, IInspectable *value, boolean *replaced )
{
    TRACE( "%s\n", debugstr_a(__func__) );
    struct settings_values *impl = impl_from_IPropertySet( iface );
    HRESULT hr;

    if (!value)
    {
        boolean has = FALSE;
        settings_inner_vt( impl )->HasKey( impl->inner, key, &has );
        if (has) settings_inner_vt( impl )->Remove( impl->inner, key );
        if (impl->hkey) RegDeleteValueW( impl->hkey, WindowsGetStringRawBuffer( key, NULL ) );
        if (replaced) *replaced = has;
        if (impl->owner) application_data_fire_data_changed( impl->owner );
        return S_OK;
    }

    if (!(hr = settings_inner_vt( impl )->Insert( impl->inner, key, value, replaced )))
    {
        if (impl->hkey) reg_store_value( impl->hkey, key, value );
        if (impl->owner) application_data_fire_data_changed( impl->owner );
    }
    return hr;
}

static HRESULT WINAPI settings_values_Remove( IPropertySet *iface, HSTRING key )
{
    TRACE( "%s\n", debugstr_a(__func__) );
    struct settings_values *impl = impl_from_IPropertySet( iface );
    HRESULT hr;

    hr = settings_inner_vt( impl )->Remove( impl->inner, key );
    if (SUCCEEDED(hr) || hr == E_BOUNDS)
    {
        if (impl->hkey) RegDeleteValueW( impl->hkey, WindowsGetStringRawBuffer( key, NULL ) );
        return S_OK;
    }
    return hr;
}

static HRESULT WINAPI settings_values_Clear( IPropertySet *iface )
{
    struct settings_values *impl = impl_from_IPropertySet( iface );
    HRESULT hr;

    if (!(hr = settings_inner_vt( impl )->Clear( impl->inner )))
    {
        if (impl->hkey) RegDeleteTreeW( impl->hkey, NULL );
    }
    return hr;
}

static HRESULT WINAPI settings_values_add_MapChanged( IPropertySet *iface, IMapChangedEventHandler_HSTRING_IInspectable *handler,
                                                      EventRegistrationToken *token )
{
    struct settings_values *impl = impl_from_IPropertySet( iface );
    return settings_inner_vt( impl )->add_MapChanged( impl->inner, handler, token );
}

static HRESULT WINAPI settings_values_remove_MapChanged( IPropertySet *iface, EventRegistrationToken token )
{
    struct settings_values *impl = impl_from_IPropertySet( iface );
    return settings_inner_vt( impl )->remove_MapChanged( impl->inner, token );
}

static const struct settings_vtbl settings_values_vtbl =
{
    settings_values_QueryInterface,
    settings_values_AddRef,
    settings_values_Release,
    settings_values_GetIids,
    settings_values_GetRuntimeClassName,
    settings_values_GetTrustLevel,
    settings_values_Lookup,
    settings_values_get_Size,
    settings_values_HasKey,
    settings_values_GetView,
    settings_values_Insert,
    settings_values_Remove,
    settings_values_Clear,
    settings_values_add_MapChanged,
    settings_values_remove_MapChanged,
};

static HRESULT WINAPI settings_map_QueryInterface( IMap_HSTRING_IInspectable *iface, REFIID iid, void **out )
{
    return settings_values_QueryInterface( &impl_from_IMap( iface )->IPropertySet_iface, iid, out );
}

static ULONG WINAPI settings_map_AddRef( IMap_HSTRING_IInspectable *iface )
{
    return settings_values_AddRef( &impl_from_IMap( iface )->IPropertySet_iface );
}

static ULONG WINAPI settings_map_Release( IMap_HSTRING_IInspectable *iface )
{
    return settings_values_Release( &impl_from_IMap( iface )->IPropertySet_iface );
}

static HRESULT WINAPI settings_map_GetIids( IMap_HSTRING_IInspectable *iface, ULONG *count, IID **iids )
{
    return settings_values_GetIids( &impl_from_IMap( iface )->IPropertySet_iface, count, iids );
}

static HRESULT WINAPI settings_map_GetRuntimeClassName( IMap_HSTRING_IInspectable *iface, HSTRING *name )
{
    return settings_values_GetRuntimeClassName( &impl_from_IMap( iface )->IPropertySet_iface, name );
}

static HRESULT WINAPI settings_map_GetTrustLevel( IMap_HSTRING_IInspectable *iface, TrustLevel *level )
{
    return settings_values_GetTrustLevel( &impl_from_IMap( iface )->IPropertySet_iface, level );
}

static HRESULT WINAPI settings_map_Lookup( IMap_HSTRING_IInspectable *iface, HSTRING key, IInspectable **value )
{
    return settings_values_Lookup( &impl_from_IMap( iface )->IPropertySet_iface, key, value );
}

static HRESULT WINAPI settings_map_get_Size( IMap_HSTRING_IInspectable *iface, unsigned int *size )
{
    return settings_values_get_Size( &impl_from_IMap( iface )->IPropertySet_iface, size );
}

static HRESULT WINAPI settings_map_HasKey( IMap_HSTRING_IInspectable *iface, HSTRING key, boolean *found )
{
    return settings_values_HasKey( &impl_from_IMap( iface )->IPropertySet_iface, key, found );
}

static HRESULT WINAPI settings_map_GetView( IMap_HSTRING_IInspectable *iface, IMapView_HSTRING_IInspectable **view )
{
    return settings_values_GetView( &impl_from_IMap( iface )->IPropertySet_iface, view );
}

static HRESULT WINAPI settings_map_Insert( IMap_HSTRING_IInspectable *iface, HSTRING key, IInspectable *value, boolean *replaced )
{
    return settings_values_Insert( &impl_from_IMap( iface )->IPropertySet_iface, key, value, replaced );
}

static HRESULT WINAPI settings_map_Remove( IMap_HSTRING_IInspectable *iface, HSTRING key )
{
    return settings_values_Remove( &impl_from_IMap( iface )->IPropertySet_iface, key );
}

static HRESULT WINAPI settings_map_Clear( IMap_HSTRING_IInspectable *iface )
{
    return settings_values_Clear( &impl_from_IMap( iface )->IPropertySet_iface );
}

static const struct IMap_HSTRING_IInspectableVtbl settings_map_vtbl =
{
    settings_map_QueryInterface,
    settings_map_AddRef,
    settings_map_Release,
    settings_map_GetIids,
    settings_map_GetRuntimeClassName,
    settings_map_GetTrustLevel,
    settings_map_Lookup,
    settings_map_get_Size,
    settings_map_HasKey,
    settings_map_GetView,
    settings_map_Insert,
    settings_map_Remove,
    settings_map_Clear,
};

static HRESULT WINAPI settings_iterable_QueryInterface( IIterable_IKeyValuePair_HSTRING_IInspectable *iface, REFIID iid, void **out )
{
    return settings_values_QueryInterface( &impl_from_IIterable( iface )->IPropertySet_iface, iid, out );
}

static ULONG WINAPI settings_iterable_AddRef( IIterable_IKeyValuePair_HSTRING_IInspectable *iface )
{
    return settings_values_AddRef( &impl_from_IIterable( iface )->IPropertySet_iface );
}

static ULONG WINAPI settings_iterable_Release( IIterable_IKeyValuePair_HSTRING_IInspectable *iface )
{
    return settings_values_Release( &impl_from_IIterable( iface )->IPropertySet_iface );
}

static HRESULT WINAPI settings_iterable_GetIids( IIterable_IKeyValuePair_HSTRING_IInspectable *iface, ULONG *count, IID **iids )
{
    return settings_values_GetIids( &impl_from_IIterable( iface )->IPropertySet_iface, count, iids );
}

static HRESULT WINAPI settings_iterable_GetRuntimeClassName( IIterable_IKeyValuePair_HSTRING_IInspectable *iface, HSTRING *name )
{
    return settings_values_GetRuntimeClassName( &impl_from_IIterable( iface )->IPropertySet_iface, name );
}

static HRESULT WINAPI settings_iterable_GetTrustLevel( IIterable_IKeyValuePair_HSTRING_IInspectable *iface, TrustLevel *level )
{
    return settings_values_GetTrustLevel( &impl_from_IIterable( iface )->IPropertySet_iface, level );
}

static HRESULT WINAPI settings_iterable_First( IIterable_IKeyValuePair_HSTRING_IInspectable *iface,
                                               IIterator_IKeyValuePair_HSTRING_IInspectable **first )
{
    struct settings_values *impl = impl_from_IIterable( iface );
    IIterable_IKeyValuePair_HSTRING_IInspectable *inner_iter;
    HRESULT hr;

    if (FAILED(hr = IPropertySet_QueryInterface( impl->inner, &IID_IIterable_IKeyValuePair_HSTRING_IInspectable, (void **)&inner_iter )))
        return hr;
    hr = IIterable_IKeyValuePair_HSTRING_IInspectable_First( inner_iter, first );
    IIterable_IKeyValuePair_HSTRING_IInspectable_Release( inner_iter );
    return hr;
}

static const struct IIterable_IKeyValuePair_HSTRING_IInspectableVtbl settings_iterable_vtbl =
{
    settings_iterable_QueryInterface,
    settings_iterable_AddRef,
    settings_iterable_Release,
    settings_iterable_GetIids,
    settings_iterable_GetRuntimeClassName,
    settings_iterable_GetTrustLevel,
    settings_iterable_First,
};

static HRESULT WINAPI settings_mapview_QueryInterface( IMapView_HSTRING_IInspectable *iface, REFIID iid, void **out )
{
    return settings_values_QueryInterface( &impl_from_IMapView( iface )->IPropertySet_iface, iid, out );
}
static ULONG WINAPI settings_mapview_AddRef( IMapView_HSTRING_IInspectable *iface )
{
    return settings_values_AddRef( &impl_from_IMapView( iface )->IPropertySet_iface );
}
static ULONG WINAPI settings_mapview_Release( IMapView_HSTRING_IInspectable *iface )
{
    return settings_values_Release( &impl_from_IMapView( iface )->IPropertySet_iface );
}
static HRESULT WINAPI settings_mapview_GetIids( IMapView_HSTRING_IInspectable *iface, ULONG *count, IID **iids )
{
    return settings_values_GetIids( &impl_from_IMapView( iface )->IPropertySet_iface, count, iids );
}
static HRESULT WINAPI settings_mapview_GetRuntimeClassName( IMapView_HSTRING_IInspectable *iface, HSTRING *name )
{
    return settings_values_GetRuntimeClassName( &impl_from_IMapView( iface )->IPropertySet_iface, name );
}
static HRESULT WINAPI settings_mapview_GetTrustLevel( IMapView_HSTRING_IInspectable *iface, TrustLevel *level )
{
    return settings_values_GetTrustLevel( &impl_from_IMapView( iface )->IPropertySet_iface, level );
}
static HRESULT WINAPI settings_mapview_Lookup( IMapView_HSTRING_IInspectable *iface, HSTRING key, IInspectable **value )
{
    return settings_values_Lookup( &impl_from_IMapView( iface )->IPropertySet_iface, key, value );
}
static HRESULT WINAPI settings_mapview_get_Size( IMapView_HSTRING_IInspectable *iface, UINT32 *size )
{
    return settings_values_get_Size( &impl_from_IMapView( iface )->IPropertySet_iface, size );
}
static HRESULT WINAPI settings_mapview_HasKey( IMapView_HSTRING_IInspectable *iface, HSTRING key, boolean *found )
{
    return settings_values_HasKey( &impl_from_IMapView( iface )->IPropertySet_iface, key, found );
}
static HRESULT WINAPI settings_mapview_Split( IMapView_HSTRING_IInspectable *iface,
        IMapView_HSTRING_IInspectable **first, IMapView_HSTRING_IInspectable **second )
{
    if (first) *first = NULL;
    if (second) *second = NULL;
    return S_OK;
}
static const struct IMapView_HSTRING_IInspectableVtbl settings_mapview_vtbl =
{
    settings_mapview_QueryInterface,
    settings_mapview_AddRef,
    settings_mapview_Release,
    settings_mapview_GetIids,
    settings_mapview_GetRuntimeClassName,
    settings_mapview_GetTrustLevel,
    settings_mapview_Lookup,
    settings_mapview_get_Size,
    settings_mapview_HasKey,
    settings_mapview_Split,
};

static HRESULT WINAPI settings_observable_QueryInterface( IObservableMap_HSTRING_IInspectable *iface, REFIID iid, void **out )
{
    return settings_values_QueryInterface( &impl_from_IObservableMap( iface )->IPropertySet_iface, iid, out );
}

static ULONG WINAPI settings_observable_AddRef( IObservableMap_HSTRING_IInspectable *iface )
{
    return settings_values_AddRef( &impl_from_IObservableMap( iface )->IPropertySet_iface );
}

static ULONG WINAPI settings_observable_Release( IObservableMap_HSTRING_IInspectable *iface )
{
    return settings_values_Release( &impl_from_IObservableMap( iface )->IPropertySet_iface );
}

static HRESULT WINAPI settings_observable_GetIids( IObservableMap_HSTRING_IInspectable *iface, ULONG *count, IID **iids )
{
    return settings_values_GetIids( &impl_from_IObservableMap( iface )->IPropertySet_iface, count, iids );
}

static HRESULT WINAPI settings_observable_GetRuntimeClassName( IObservableMap_HSTRING_IInspectable *iface, HSTRING *name )
{
    return settings_values_GetRuntimeClassName( &impl_from_IObservableMap( iface )->IPropertySet_iface, name );
}

static HRESULT WINAPI settings_observable_GetTrustLevel( IObservableMap_HSTRING_IInspectable *iface, TrustLevel *level )
{
    return settings_values_GetTrustLevel( &impl_from_IObservableMap( iface )->IPropertySet_iface, level );
}

static HRESULT WINAPI settings_observable_add_MapChanged( IObservableMap_HSTRING_IInspectable *iface,
                                                          IMapChangedEventHandler_HSTRING_IInspectable *handler,
                                                          EventRegistrationToken *token )
{
    return settings_values_add_MapChanged( &impl_from_IObservableMap( iface )->IPropertySet_iface, handler, token );
}

static HRESULT WINAPI settings_observable_remove_MapChanged( IObservableMap_HSTRING_IInspectable *iface,
                                                             EventRegistrationToken token )
{
    return settings_values_remove_MapChanged( &impl_from_IObservableMap( iface )->IPropertySet_iface, token );
}

static const struct IObservableMap_HSTRING_IInspectableVtbl settings_observable_vtbl =
{
    settings_observable_QueryInterface,
    settings_observable_AddRef,
    settings_observable_Release,
    settings_observable_GetIids,
    settings_observable_GetRuntimeClassName,
    settings_observable_GetTrustLevel,
    settings_observable_add_MapChanged,
    settings_observable_remove_MapChanged,
};

static HRESULT container_create( ApplicationDataLocality locality, struct application_data *owner,
                                 IApplicationDataContainer **out );
static HRESULT WINAPI container_get_Values( IApplicationDataContainer *iface, IPropertySet **value );
static HRESULT WINAPI container_get_Containers( IApplicationDataContainer *iface,
                                                IMapView_HSTRING_ApplicationDataContainer **value );
static HRESULT WINAPI container_CreateContainer( IApplicationDataContainer *iface, HSTRING name,
                                                 ApplicationDataCreateDisposition disposition,
                                                 IApplicationDataContainer **container );
static HRESULT WINAPI container_DeleteContainer( IApplicationDataContainer *iface, HSTRING name );

/* Windows projects IApplicationDataContainerMethods (fresh uuid 8dd8fcc5-...,
 * slot 6 = GetAllContains) onto the PropertySet class too: the Store app QIs the
 * LocalSettings.Values object for it and calls GetAllContains. Without the
 * face the CsWinRT/CoreRT caller sees E_NOINTERFACE and the splash page
 * awaits a data-bound collection that never fills. */
static inline struct settings_values *impl_from_IApplicationDataContainerMethods(
        IApplicationDataContainerMethods *iface )
{
    return CONTAINING_RECORD( iface, struct settings_values, IApplicationDataContainerMethods_iface );
}

static HRESULT WINAPI settings_methods_QueryInterface( IApplicationDataContainerMethods *iface, REFIID iid, void **out )
{
    return settings_values_QueryInterface( &impl_from_IApplicationDataContainerMethods( iface )->IPropertySet_iface, iid, out );
}

static ULONG WINAPI settings_methods_AddRef( IApplicationDataContainerMethods *iface )
{
    return settings_values_AddRef( &impl_from_IApplicationDataContainerMethods( iface )->IPropertySet_iface );
}

static ULONG WINAPI settings_methods_Release( IApplicationDataContainerMethods *iface )
{
    return settings_values_Release( &impl_from_IApplicationDataContainerMethods( iface )->IPropertySet_iface );
}

static HRESULT WINAPI settings_methods_GetIids( IApplicationDataContainerMethods *iface, ULONG *count, IID **iids )
{
    return settings_values_GetIids( &impl_from_IApplicationDataContainerMethods( iface )->IPropertySet_iface, count, iids );
}

static HRESULT WINAPI settings_methods_GetRuntimeClassName( IApplicationDataContainerMethods *iface, HSTRING *name )
{
    return settings_values_GetRuntimeClassName( &impl_from_IApplicationDataContainerMethods( iface )->IPropertySet_iface, name );
}

static HRESULT WINAPI settings_methods_GetTrustLevel( IApplicationDataContainerMethods *iface, TrustLevel *level )
{
    return settings_values_GetTrustLevel( &impl_from_IApplicationDataContainerMethods( iface )->IPropertySet_iface, level );
}

static HRESULT WINAPI settings_methods_GetAllContains( IApplicationDataContainerMethods *iface,
                                                      IApplicationDataContainer **container )
{
    struct settings_values *impl = impl_from_IApplicationDataContainerMethods( iface );
    TRACE( "%s\n", debugstr_a(__func__) );
    return container_create( ApplicationDataLocality_Local, impl->owner, container );
}

static HRESULT WINAPI settings_methods_get_Values( IApplicationDataContainerMethods *iface, IPropertySet **value )
{
    struct settings_values *impl = impl_from_IApplicationDataContainerMethods( iface );
    TRACE( "%s\n", debugstr_a(__func__) );
    IPropertySet *self = &impl->IPropertySet_iface;
    IPropertySet_AddRef( self );
    *value = self;
    return S_OK;
}

static HRESULT WINAPI settings_methods_get_Containers( IApplicationDataContainerMethods *iface,
                                                      IMapView_HSTRING_ApplicationDataContainer **value )
{
    struct settings_values *impl = impl_from_IApplicationDataContainerMethods( iface );
    TRACE( "%s\n", debugstr_a(__func__) );
    IApplicationDataContainer *snap;
    HRESULT hr = container_create( impl->locality, impl->owner, &snap );
    if (FAILED( hr )) return hr;
    hr = container_get_Containers( snap, value );
    IApplicationDataContainer_Release( snap );
    return hr;
}

static HRESULT WINAPI settings_methods_CreateContainer( IApplicationDataContainerMethods *iface, HSTRING name,
                                                       ApplicationDataCreateDisposition disposition,
                                                       IApplicationDataContainer **container )
{
    struct settings_values *impl = impl_from_IApplicationDataContainerMethods( iface );
    TRACE( "%s\n", debugstr_a(__func__) );
    IApplicationDataContainer *snap;
    HRESULT hr = container_create( impl->locality, impl->owner, &snap );
    if (FAILED( hr )) return hr;
    hr = container_CreateContainer( snap, name, disposition, container );
    IApplicationDataContainer_Release( snap );
    return hr;
}

static HRESULT WINAPI settings_methods_DeleteContainer( IApplicationDataContainerMethods *iface, HSTRING name )
{
    struct settings_values *impl = impl_from_IApplicationDataContainerMethods( iface );
    TRACE( "%s\n", debugstr_a(__func__) );
    IApplicationDataContainer *snap;
    HRESULT hr = container_create( impl->locality, impl->owner, &snap );
    if (FAILED( hr )) return hr;
    hr = container_DeleteContainer( snap, name );
    IApplicationDataContainer_Release( snap );
    return hr;
}

static const struct IApplicationDataContainerMethodsVtbl settings_methods_vtbl =
{
    settings_methods_QueryInterface,
    settings_methods_AddRef,
    settings_methods_Release,
    settings_methods_GetIids,
    settings_methods_GetRuntimeClassName,
    settings_methods_GetTrustLevel,
        settings_methods_get_Values,
    settings_methods_get_Containers,
    settings_methods_CreateContainer,
    settings_methods_DeleteContainer,
settings_methods_GetAllContains,
};

static HRESULT settings_values_create( struct application_data *owner, const WCHAR *subkey,
                                       ApplicationDataLocality locality, IPropertySet **out )
{
    static const WCHAR class_name[] = L"Windows.Foundation.Collections.PropertySet";
    struct settings_values *impl;
    HSTRING class_id;
    HRESULT hr;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IPropertySet_iface.lpVtbl = (const struct IPropertySetVtbl *)&settings_values_vtbl;
    impl->IMap_iface.lpVtbl = &settings_map_vtbl;
    impl->IMapView_iface.lpVtbl = &settings_mapview_vtbl;
    impl->IIterable_iface.lpVtbl = &settings_iterable_vtbl;
    impl->IObservableMap_iface.lpVtbl = &settings_observable_vtbl;
    impl->IApplicationDataContainerMethods_iface.lpVtbl = &settings_methods_vtbl;
    winrt_obj_init_flat( &impl->core, &settings_values_type, &impl->IPropertySet_iface );
    impl->core.tracker_face = applicationdata_tracker_face;
    impl->locality = locality;
    impl->owner = owner;

    if (FAILED(hr = WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, &class_id )))
    {
        free( impl );
        return hr;
    }
    hr = RoActivateInstance( class_id, (IInspectable **)&impl->inner );
    WindowsDeleteString( class_id );
    if (FAILED(hr))
    {
        free( impl );
        return hr;
    }

    {
        LSTATUS status = RegCreateKeyExW( HKEY_CURRENT_USER, subkey, 0, NULL, 0, KEY_READ | KEY_WRITE, NULL,
                                          &impl->hkey, NULL );
        TRACE( "settings map %p open subkey %s status %ld\n", impl, debugstr_w(subkey), status );
        if (status == ERROR_SUCCESS) reg_load_values( impl->hkey, impl->inner );
    }

    *out = &impl->IPropertySet_iface;
    return S_OK;
}

static const struct winrt_type application_data_container_type;

struct application_data_container
{
    IApplicationDataContainer IApplicationDataContainer_iface;
    IApplicationDataContainerMethods IApplicationDataContainerMethods_iface;
    struct winrt_obj core;
    ApplicationDataLocality locality;
    WCHAR subkey[512];
    struct application_data *owner;
    struct com_interface_entry *iids_cache; /* stable GetIids pair array, see factory_GetIids */
    ULONG iids_count;
    IPropertySet *values;
};

static inline struct application_data_container *impl_from_IApplicationDataContainer( IApplicationDataContainer *iface )
{
    return CONTAINING_RECORD( iface, struct application_data_container, IApplicationDataContainer_iface );
}

static inline struct application_data_container *impl_from_container_methods( IApplicationDataContainerMethods *iface )
{
    return CONTAINING_RECORD( iface, struct application_data_container, IApplicationDataContainerMethods_iface );
}

static void WINAPI application_data_container_destroy( struct winrt_obj *obj )
{
    struct application_data_container *impl =
        CONTAINING_RECORD( obj, struct application_data_container, core );

    if (impl->values) IPropertySet_Release( impl->values );
    free( impl );
}

static const struct winrt_flat_face_entry application_data_container_faces[] =
{
    { &IID_IApplicationDataContainer, offsetof( struct application_data_container, IApplicationDataContainer_iface ) },
};
static const struct winrt_type application_data_container_type =
{
    "Windows.Storage.ApplicationDataContainer",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, application_data_container_destroy, NULL, 0,
    application_data_container_faces, ARRAY_SIZE( application_data_container_faces ),
};

static HRESULT WINAPI container_qi_impl( IApplicationDataContainer *iface, REFIID iid, void **out )
{
    struct application_data_container *impl = impl_from_IApplicationDataContainer( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI container_AddRef( IApplicationDataContainer *iface )
{
    struct application_data_container *impl = impl_from_IApplicationDataContainer( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI container_Release( IApplicationDataContainer *iface )
{
    struct application_data_container *impl = impl_from_IApplicationDataContainer( iface );
    return winrt_obj_release( &impl->core );
}

/* Shader pair-array contract: see struct com_interface_entry at the top.
 * With E_NOTIMPL the shader falls back to a single-entry IInspectable vtable
 * and the IApplicationDataContainer projection reads its method slots
 * (get_Values = 8) off the wrong ComVirtualMethodData, AVing the Values RCW
 * chain. */
static const struct IApplicationDataContainerVtbl container_vtbl;
static const struct IApplicationDataContainerMethodsVtbl container_methods_vtbl;
struct empty_observable_map_view_vtbl;
static const struct empty_observable_map_view_vtbl empty_map_view_vtbl;

static HRESULT WINAPI container_GetIids( IApplicationDataContainer *iface, ULONG *count, IID **iids )
{
    struct application_data_container *impl = impl_from_IApplicationDataContainer( iface );

    TRACE( "iface %p, count %p, iids %p.\n", iface, count, iids );

    /* Fresh Guid** array per call: the shader frees the probe array before
     * consuming the next, so a cached block goes dangling (zero-length
     * ComVirtualMethodData, Store failfast 0x1007). */
    {
        static const IID *entries[] =
        {
            &IID_IApplicationDataContainer,
        };
        const IID **array = CoTaskMemAlloc( sizeof( entries ) );
        if (!array) return E_OUTOFMEMORY;
        memcpy( array, entries, sizeof( entries ) );
        /* Store's XAML shader passes its count out-slot as a low null-page
         * scratch value (0x14C/0x150 across runs); writing through it faults
         * the RCW call wrapper into a failfast. Tolerate it — the iids array
         * is what the shader consumes. */
        if (count && (uintptr_t)count >= 0x10000) *count = ARRAY_SIZE( entries );
        if (iids) *iids = (IID *)array;
    }
    return S_OK;
}
static HRESULT WINAPI container_GetRuntimeClassName( IApplicationDataContainer *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.Storage.ApplicationDataContainer", 40, name ); }
static HRESULT WINAPI container_GetTrustLevel( IApplicationDataContainer *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }

static HRESULT WINAPI container_get_Name( IApplicationDataContainer *iface, HSTRING *value )
{
    struct application_data_container *impl = impl_from_IApplicationDataContainer( iface );
    static const WCHAR local[] = L"LocalSettings";
    static const WCHAR roaming[] = L"RoamingSettings";
    WCHAR root_subkey[512];
    const WCHAR *name;
    if (!value) return E_POINTER;
    settings_subkey( impl->locality, root_subkey, ARRAY_SIZE(root_subkey) );
    if (wcscmp( impl->subkey, root_subkey ))
    {
        const WCHAR *slash = wcsrchr( impl->subkey, L'\\' );
        name = slash ? slash + 1 : impl->subkey;
    }
    else
        name = impl->locality == ApplicationDataLocality_Roaming ? roaming : local;
    return WindowsCreateString( name, wcslen( name ), value );
}

static HRESULT WINAPI container_get_Locality( IApplicationDataContainer *iface, ApplicationDataLocality *value )
{
    struct application_data_container *impl = impl_from_IApplicationDataContainer( iface );
    if (!value) return E_POINTER;
    *value = impl->locality;
    return S_OK;
}

static HRESULT WINAPI container_get_Values( IApplicationDataContainer *iface, IPropertySet **value )
{
    struct application_data_container *impl = impl_from_IApplicationDataContainer( iface );
    IPropertySet *values = NULL;
    HRESULT hr;

    if (!value) return E_POINTER;

    /* Values is a live view; hand out a fresh registry-backed map per call so
     * that the CLR RCW cache (keyed by ABI pointer) cannot alias a collected
     * wrapper onto a new marshal, and so writes made through other views (or
     * a previous process run) are visible. The container keeps one ref on the
     * last instance it handed out, mirroring the cached-map shape callers
     * expect. */
    if (FAILED(hr = settings_values_create( impl->owner, impl->subkey, impl->locality, &values ))) return hr;

    if (impl->values) IPropertySet_Release( impl->values );
    impl->values = values;
    IPropertySet_AddRef( values );
    *value = values;

    TRACE( "get_Values: settings map iface %p\n", values );
    return S_OK;
}

/* Instantiated GUIDs computed by CsWinRT (SHA1 of the projection signature);
 * the Store's NativeAOT shader resolves GetIids entries against these, not the
 * widl-computed IID___FIMapView_2_... values. */
static const IID IID_IMapView_String_ApplicationDataContainer =
    { 0x25d7260e, 0x3699, 0x7def, { 0x3f, 0x32, 0x3e, 0xc9, 0x10, 0x89, 0x5f, 0x6d } };
static const IID IID_IObservableMap_String_ApplicationDataContainer =
    { 0x47109dbf, 0x1ceb, 0xd4a8, { 0xb1, 0xd5, 0x21, 0xb3, 0x2f, 0xf7, 0x0c, 0xda } };
static const IID IID_IJupiterObject_g =
    { 0xdcb0a76f, 0x0d26, 0x5108, { 0x8a, 0x7b, 0x8f, 0xc8, 0xb6, 0x41, 0xba, 0x7f } };
static const IID IID_IIterable_HSTRING_IInspectable_g =
    { 0xd675fa43, 0x4ae1, 0x5164, { 0x87, 0x13, 0x40, 0x37, 0x9c, 0x47, 0x0e, 0xe0 } };
static const IID IID_IIterable_String_ApplicationDataContainer =
    { 0xc3ea4300, 0xf00c, 0x7f69, { 0x0f, 0xbd, 0x8e, 0xa0, 0xba, 0xe1, 0xb3, 0xd7 } };


static const struct winrt_type empty_map_view_type;

static struct empty_map_view_obj
{
    const IMapView_HSTRING_ApplicationDataContainerVtbl *vtbl;
    struct winrt_obj core;
};

static void WINAPI empty_map_view_destroy( struct winrt_obj *obj )
{
    CoTaskMemFree( CONTAINING_RECORD( obj, struct empty_map_view_obj, core ) );
}

static const GUID * const empty_map_view_rejects[] =
{
    &IID_IReferenceTracker_wine,
};
static const struct winrt_flat_face_entry empty_map_view_faces[] =
{
    { &IID_IMapView_HSTRING_ApplicationDataContainer, offsetof( struct empty_map_view_obj, vtbl ) },
};
static const struct winrt_type empty_map_view_type =
{
    "Windows.Foundation.Collections.IObservableMap`2<System.String,Windows.Storage.ApplicationDataContainer>",
    NULL, 0, WINRT_FLAG_FLAT,
    NULL, empty_map_view_destroy, empty_map_view_rejects, ARRAY_SIZE( empty_map_view_rejects ),
    empty_map_view_faces, ARRAY_SIZE( empty_map_view_faces ),
};

static HRESULT WINAPI empty_map_view_QueryInterface( IMapView_HSTRING_ApplicationDataContainer *iface, REFIID iid, void **out )
{
    struct empty_map_view_obj *obj = (struct empty_map_view_obj *)iface;

    TRACE( "iface %p, iid %s, out %p\n", iface, debugstr_guid(iid), out );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &obj->core, iface, iid, out );
}
static ULONG WINAPI empty_map_view_AddRef( IMapView_HSTRING_ApplicationDataContainer *iface )
{
    return winrt_obj_addref( &((struct empty_map_view_obj *)iface)->core );
}
static ULONG WINAPI empty_map_view_Release( IMapView_HSTRING_ApplicationDataContainer *iface )
{
    return winrt_obj_release( &((struct empty_map_view_obj *)iface)->core );
}
static HRESULT WINAPI empty_map_view_GetIids( IMapView_HSTRING_ApplicationDataContainer *iface, ULONG *c, IID **i )
{
    TRACE( "%s\n", debugstr_a(__func__) );
static const IID entries[] =
    {
        {0xd675fa43, 0x4ae1, 0x5164, {0x87, 0x13, 0x40, 0x37, 0x9c, 0x47, 0x0e, 0xe0}},
        {0x25d7260e, 0x3699, 0x7def, {0x3f, 0x32, 0x3e, 0xc9, 0x10, 0x89, 0x5f, 0x6d}},
        {0x47109dbf, 0x1ceb, 0xd4a8, {0xb1, 0xd5, 0x21, 0xb3, 0x2f, 0xf7, 0x0c, 0xda}},
        {0xd675fa43, 0x4ae1, 0x5164, {0x87, 0x13, 0x40, 0x37, 0x9c, 0x47, 0x0e, 0xe0}},
        {0x25d7260e, 0x3699, 0x7def, {0x3f, 0x32, 0x3e, 0xc9, 0x10, 0x89, 0x5f, 0x6d}},
        {0x47109dbf, 0x1ceb, 0xd4a8, {0xb1, 0xd5, 0x21, 0xb3, 0x2f, 0xf7, 0x0c, 0xda}},
    };
    if (c) *c = ARRAY_SIZE( entries );
    if (i)
    {
        IID *array = CoTaskMemAlloc( sizeof( entries ) );
        if (!array) return E_OUTOFMEMORY;
        memcpy( array, entries, sizeof( entries ) );
        *i = array;
    }
    return S_OK;
}

static struct empty_map_view_obj *create_empty_map_view(void)
{
    struct empty_map_view_obj *obj = CoTaskMemAlloc( sizeof(*obj) );
    if (!obj) return NULL;
    obj->vtbl = (const IMapView_HSTRING_ApplicationDataContainerVtbl *)&empty_map_view_vtbl;
    winrt_obj_init_flat( &obj->core, &empty_map_view_type, &obj->vtbl );
    return obj;
}
static HRESULT WINAPI empty_map_view_GetRuntimeClassName( IMapView_HSTRING_ApplicationDataContainer *iface, HSTRING *n )
{
    /* CoreRT registers the generic instantiation from this name; the bare
     * "IMapView`2" (no type args) fails ComImport registration (failfast
     * 0x1007) when Store wraps the get_Containers view. */
    static const WCHAR cls[] =
        L"Windows.Foundation.Collections.IObservableMap`2<System.String,Windows.Storage.ApplicationDataContainer>";
    return WindowsCreateString( cls, ARRAY_SIZE( cls ) - 1, n );
}
static HRESULT WINAPI empty_map_view_GetTrustLevel( IMapView_HSTRING_ApplicationDataContainer *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust; return S_OK;
}
/* Real Windows IMapView<HSTRING,V> slot layout: GetMatch, GetCount,
 * GetLookup, GetKeyAtIndex, GetValueAtIndex (6-10). Wine's idl shape
 * (Lookup/Size/HasKey/GetView/Split) mismatched the Store projection:
 * GetLookup@8 hit HasKey, the boolean was consumed as a container
 * pointer (failfast 0x1007 on the XAML resource container walk). */
static HRESULT WINAPI empty_iter_QueryInterface( IUnknown *iface, REFIID iid, void **out )
{
    (void)iid;
    *out = iface;
    return S_OK;
}
static ULONG WINAPI empty_iter_AddRef( IUnknown *iface ) { return 2; }
static ULONG WINAPI empty_iter_Release( IUnknown *iface ) { return 1; }
static HRESULT WINAPI empty_iter_GetCurrent( IUnknown *iface, HSTRING *current )
{
    if (current) *current = NULL;
    return 0x8000000b; /* E_BOUNDS */
}
static HRESULT WINAPI empty_iter_HasCurrent( IUnknown *iface, BOOLEAN *has )
{
    if (has) *has = FALSE;
    return S_OK;
}
static HRESULT WINAPI empty_iter_MoveNext( IUnknown *iface, BOOLEAN *has )
{
    if (has) *has = FALSE;
    return S_OK;
}
static HRESULT WINAPI empty_iter_GetMany( IUnknown *iface, UINT32 cap, HSTRING *items, UINT32 *count )
{
    (void)cap; (void)items;
    if (count) *count = 0;
    return S_OK;
}
struct empty_string_iterator_vtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)( IUnknown *iface, REFIID iid, void **out );
    ULONG (STDMETHODCALLTYPE *AddRef)( IUnknown *iface );
    ULONG (STDMETHODCALLTYPE *Release)( IUnknown *iface );
    HRESULT (STDMETHODCALLTYPE *GetIids)( IUnknown *iface, ULONG *count, IID **iids );
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)( IUnknown *iface, HSTRING *name );
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)( IUnknown *iface, TrustLevel *level );
    HRESULT (STDMETHODCALLTYPE *get_Current)( IUnknown *iface, HSTRING *current );
    HRESULT (STDMETHODCALLTYPE *get_HasCurrent)( IUnknown *iface, BOOLEAN *has );
    HRESULT (STDMETHODCALLTYPE *MoveNext)( IUnknown *iface, BOOLEAN *has );
    HRESULT (STDMETHODCALLTYPE *GetMany)( IUnknown *iface, UINT32 cap, HSTRING *items, UINT32 *count );
};
static HRESULT WINAPI empty_iter_GetIids( IUnknown *iface, ULONG *c, IID **i ) { if (c) *c=0; return S_OK; }
static HRESULT WINAPI empty_iter_GetRuntimeClassName( IUnknown *iface, HSTRING *n ) { return WindowsCreateString(L"Windows.Foundation.Collections.IIterator`1<System.String>", 57, n); }
static HRESULT WINAPI empty_iter_GetTrustLevel( IUnknown *iface, TrustLevel *l ) { if (l) *l=BaseTrust; return S_OK; }

static const struct empty_string_iterator_vtbl empty_iter_vtbl =
{
    empty_iter_QueryInterface,
    empty_iter_AddRef,
    empty_iter_Release,
    empty_iter_GetIids,
    empty_iter_GetRuntimeClassName,
    empty_iter_GetTrustLevel,
    empty_iter_GetCurrent,
    empty_iter_HasCurrent,
    empty_iter_MoveNext,
    empty_iter_GetMany,
};
static IUnknown empty_string_iterator = { (void *)&empty_iter_vtbl };

static HRESULT WINAPI empty_map_view_First( IMapView_HSTRING_ApplicationDataContainer *iface, IUnknown **current )
{
    TRACE( "%s\n", debugstr_a(__func__) );
    if (current) *current = &empty_string_iterator;
    return S_OK;
}
static HRESULT WINAPI empty_map_view_Lookup( IMapView_HSTRING_ApplicationDataContainer *iface,
                                             HSTRING key, IApplicationDataContainer **value )
{
    if (value) *value = NULL;
    return 0x8000000b; /* E_BOUNDS */
}
static HRESULT WINAPI empty_map_view_get_Size( IMapView_HSTRING_ApplicationDataContainer *iface, UINT32 *size )
{
    if (size) *size = 0;
    return S_OK;
}
static HRESULT WINAPI empty_map_view_HasKey( IMapView_HSTRING_ApplicationDataContainer *iface,
                                             HSTRING key, boolean *found )
{
    if (found) *found = FALSE;
    return S_OK;
}
static HRESULT WINAPI empty_map_view_Split( IMapView_HSTRING_ApplicationDataContainer *iface,
                                            IMapView_HSTRING_ApplicationDataContainer **first,
                                            IMapView_HSTRING_ApplicationDataContainer **second )
{
    if (first) *first = NULL;
    if (second) *second = NULL;
    return S_OK;
}

static HRESULT WINAPI empty_map_view_add_MapChanged( IMapView_HSTRING_ApplicationDataContainer *iface,
                                                     IUnknown *handler,
                                                     EventRegistrationToken *token )
{
    if (token) token->value = 0;
    return S_OK;
}

static HRESULT WINAPI empty_map_view_remove_MapChanged( IMapView_HSTRING_ApplicationDataContainer *iface,
                                                        EventRegistrationToken token )
{
    return S_OK;
}

/* Standard WinRT IMapView<HSTRING,V> layout: Lookup (6), get_Size (7),
 * HasKey (8), Split (9). */
struct empty_observable_map_view_vtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)( IMapView_HSTRING_ApplicationDataContainer *iface, REFIID iid, void **out );
    ULONG (STDMETHODCALLTYPE *AddRef)( IMapView_HSTRING_ApplicationDataContainer *iface );
    ULONG (STDMETHODCALLTYPE *Release)( IMapView_HSTRING_ApplicationDataContainer *iface );
    HRESULT (STDMETHODCALLTYPE *GetIids)( IMapView_HSTRING_ApplicationDataContainer *iface, ULONG *count, IID **iids );
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)( IMapView_HSTRING_ApplicationDataContainer *iface, HSTRING *name );
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)( IMapView_HSTRING_ApplicationDataContainer *iface, TrustLevel *level );
    HRESULT (STDMETHODCALLTYPE *Lookup)( IMapView_HSTRING_ApplicationDataContainer *iface, HSTRING key, IApplicationDataContainer **value );
    HRESULT (STDMETHODCALLTYPE *get_Size)( IMapView_HSTRING_ApplicationDataContainer *iface, UINT32 *size );
    HRESULT (STDMETHODCALLTYPE *HasKey)( IMapView_HSTRING_ApplicationDataContainer *iface, HSTRING key, boolean *found );
    HRESULT (STDMETHODCALLTYPE *Split)( IMapView_HSTRING_ApplicationDataContainer *iface, IMapView_HSTRING_ApplicationDataContainer **first, IMapView_HSTRING_ApplicationDataContainer **second );
    HRESULT (STDMETHODCALLTYPE *First)( IMapView_HSTRING_ApplicationDataContainer *iface, IUnknown **current );
    HRESULT (STDMETHODCALLTYPE *add_MapChanged)( IMapView_HSTRING_ApplicationDataContainer *iface, IUnknown *handler, EventRegistrationToken *token );
    HRESULT (STDMETHODCALLTYPE *remove_MapChanged)( IMapView_HSTRING_ApplicationDataContainer *iface, EventRegistrationToken token );
};

static const struct empty_observable_map_view_vtbl empty_map_view_vtbl =
{
    empty_map_view_QueryInterface,
    empty_map_view_AddRef,
    empty_map_view_Release,
    empty_map_view_GetIids,
    empty_map_view_GetRuntimeClassName,
    empty_map_view_GetTrustLevel,
    empty_map_view_Lookup,
    empty_map_view_get_Size,
    empty_map_view_HasKey,
    empty_map_view_Split,
    empty_map_view_First,
    empty_map_view_add_MapChanged,
    empty_map_view_remove_MapChanged,
};

struct empty_map_view_obj { const IMapView_HSTRING_ApplicationDataContainerVtbl *vtbl; struct winrt_obj core; };
static struct empty_map_view_obj empty_map_view = {
    .vtbl = (const IMapView_HSTRING_ApplicationDataContainerVtbl *)&empty_map_view_vtbl,
    /* core initialized in applicationdata_object_init() */
};

static HRESULT container_create_subkey( ApplicationDataLocality locality, struct application_data *owner,
                                        const WCHAR *subkey, IApplicationDataContainer **out );

static const struct winrt_type container_map_view_type;

struct container_map_view
{
    const IMapView_HSTRING_ApplicationDataContainerVtbl *vtbl;
    const void *iter_vtbl;
    struct winrt_obj core;
    ApplicationDataLocality locality;
    struct application_data *owner;
    WCHAR parent_subkey[512];
};

static void WINAPI container_map_view_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct container_map_view, core ) );
}

static const struct winrt_flat_face_entry container_map_view_faces[] =
{
    { &IID_mapview_container_local, offsetof( struct container_map_view, vtbl ) },
    { &IID_IObservableMap_HSTRING_IInspectable, offsetof( struct container_map_view, vtbl ) },
    { &IID_IMapView_HSTRING_ApplicationDataContainer, offsetof( struct container_map_view, vtbl ) },
    { &IID_iterable_kvp_container, offsetof( struct container_map_view, iter_vtbl ) },
    { &IID_iterable_kvp_container_appsdk, offsetof( struct container_map_view, iter_vtbl ) },
};
static const struct winrt_type container_map_view_type =
{
    "Windows.Foundation.Collections.IMapView`2<String, Windows.Storage.ApplicationDataContainer>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, container_map_view_destroy, NULL, 0,
    container_map_view_faces, ARRAY_SIZE( container_map_view_faces ),
};

static HRESULT WINAPI cmv_QueryInterface( IMapView_HSTRING_ApplicationDataContainer *iface, REFIID iid, void **out )
{
    struct container_map_view *impl = (struct container_map_view *)iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI cmv_AddRef( IMapView_HSTRING_ApplicationDataContainer *iface )
{
    return winrt_obj_addref( &((struct container_map_view *)iface)->core );
}
static ULONG WINAPI cmv_Release( IMapView_HSTRING_ApplicationDataContainer *iface )
{
    return winrt_obj_release( &((struct container_map_view *)iface)->core );
}
static HRESULT WINAPI cmv_GetIids( IMapView_HSTRING_ApplicationDataContainer *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}
static HRESULT WINAPI cmv_GetRuntimeClassName( IMapView_HSTRING_ApplicationDataContainer *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IMapView`2<String, Windows.Storage.ApplicationDataContainer>", 89, n );
}
static HRESULT WINAPI cmv_GetTrustLevel( IMapView_HSTRING_ApplicationDataContainer *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT build_child_subkey( const WCHAR *parent_subkey, const WCHAR *name, WCHAR *out, SIZE_T out_cap )
{
    int n;
    if (!name || !name[0] || wcschr( name, L'\\' )) return E_INVALIDARG;
    n = swprintf( out, out_cap, L"%ls\\%ls", parent_subkey, name );
    if (n < 0 || (SIZE_T)n >= out_cap)
        return HRESULT_FROM_WIN32( ERROR_FILENAME_EXCED_RANGE );
    return S_OK;
}

static HRESULT WINAPI cmv_Lookup( IMapView_HSTRING_ApplicationDataContainer *iface,
                                  HSTRING key, IApplicationDataContainer **value )
{
    struct container_map_view *impl = (struct container_map_view *)iface;
    const WCHAR *k = WindowsGetStringRawBuffer( key, NULL );
    WCHAR child_subkey[512];
    HKEY hkey;
    HRESULT hr;
    if (!value) return E_POINTER;
    *value = NULL;
    if (!k || !k[0]) return 0x8000000b; /* E_BOUNDS */
    if (FAILED(hr = build_child_subkey( impl->parent_subkey, k, child_subkey, ARRAY_SIZE(child_subkey) )))
        return hr;
    if (RegOpenKeyExW( HKEY_CURRENT_USER, child_subkey, 0, KEY_READ, &hkey ) != ERROR_SUCCESS)
        return 0x8000000b; /* E_BOUNDS */
    RegCloseKey( hkey );
    return container_create_subkey( impl->locality, impl->owner, child_subkey, value );
}
static HRESULT WINAPI cmv_get_Size( IMapView_HSTRING_ApplicationDataContainer *iface, UINT32 *size )
{
    struct container_map_view *impl = (struct container_map_view *)iface;
    HKEY hkey;
    DWORD subkeys = 0;
    if (!size) return E_POINTER;
    if (RegOpenKeyExW( HKEY_CURRENT_USER, impl->parent_subkey, 0, KEY_READ, &hkey ) == ERROR_SUCCESS)
    {
        RegQueryInfoKeyW( hkey, NULL, NULL, NULL, &subkeys, NULL, NULL, NULL, NULL, NULL, NULL, NULL );
        RegCloseKey( hkey );
    }
    *size = subkeys;
    return S_OK;
}
static HRESULT WINAPI cmv_HasKey( IMapView_HSTRING_ApplicationDataContainer *iface, HSTRING key, boolean *found )
{
    struct container_map_view *impl = (struct container_map_view *)iface;
    const WCHAR *k = WindowsGetStringRawBuffer( key, NULL );
    WCHAR child_subkey[512];
    HKEY hkey;
    HRESULT hr;
    if (!found) return E_POINTER;
    *found = FALSE;
    if (!k || !k[0]) return S_OK;
    if (FAILED(hr = build_child_subkey( impl->parent_subkey, k, child_subkey, ARRAY_SIZE(child_subkey) )))
        return hr;
    if (RegOpenKeyExW( HKEY_CURRENT_USER, child_subkey, 0, KEY_READ, &hkey ) == ERROR_SUCCESS)
    {
        RegCloseKey( hkey );
        *found = TRUE;
    }
    return S_OK;
}

static const struct winrt_type cmv_kvp_type;

struct cmv_kvp
{
    const void *vtbl;
    struct winrt_obj core;
    HSTRING key;
    IApplicationDataContainer *val;
};

static void WINAPI cmv_kvp_destroy( struct winrt_obj *obj )
{
    struct cmv_kvp *impl = CONTAINING_RECORD( obj, struct cmv_kvp, core );

    if (impl->key) WindowsDeleteString( impl->key );
    if (impl->val) IApplicationDataContainer_Release( impl->val );
    free( impl );
}

static const GUID * const cmv_kvp_rejects[] =
{
    &IID_IReferenceTracker_wine,
};
static const struct winrt_type cmv_kvp_type =
{
    "Windows.Foundation.Collections.IKeyValuePair`2<String, Windows.Storage.ApplicationDataContainer>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, cmv_kvp_destroy, cmv_kvp_rejects, ARRAY_SIZE( cmv_kvp_rejects ),
    NULL, 0,
};

static HRESULT WINAPI cmv_kvp_QI( void *iface, REFIID iid, void **out )
{
    struct cmv_kvp *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI cmv_kvp_AddRef( void *iface )
{ return winrt_obj_addref( &((struct cmv_kvp *)iface)->core ); }
static ULONG WINAPI cmv_kvp_Release( void *iface )
{ return winrt_obj_release( &((struct cmv_kvp *)iface)->core ); }
static HRESULT WINAPI cmv_kvp_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI cmv_kvp_GetRCN( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IKeyValuePair`2<String, Windows.Storage.ApplicationDataContainer>", 94, n );
}
static HRESULT WINAPI cmv_kvp_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI cmv_kvp_get_Key( void *iface, HSTRING *key )
{
    return WindowsDuplicateString( ((struct cmv_kvp *)iface)->key, key );
}
static HRESULT WINAPI cmv_kvp_get_Value( void *iface, IApplicationDataContainer **val )
{
    struct cmv_kvp *impl = iface;
    if (!val) return E_POINTER;
    *val = impl->val;
    if (*val) IApplicationDataContainer_AddRef( *val );
    return S_OK;
}
static const void *cmv_kvp_vtbl[] =
{
    cmv_kvp_QI, cmv_kvp_AddRef, cmv_kvp_Release,
    cmv_kvp_GetIids, cmv_kvp_GetRCN, cmv_kvp_GetTL,
    cmv_kvp_get_Key, cmv_kvp_get_Value,
};

static const struct winrt_type cmv_iter_type;

struct cmv_iter
{
    const void *vtbl;
    struct winrt_obj core;
    struct container_map_view *view;
    HSTRING *keys;
    UINT32 count;
    UINT32 index;
};

static void WINAPI cmv_iter_destroy( struct winrt_obj *obj )
{
    struct cmv_iter *impl = CONTAINING_RECORD( obj, struct cmv_iter, core );
    UINT32 i;

    for (i = 0; i < impl->count; i++)
        if (impl->keys[i]) WindowsDeleteString( impl->keys[i] );
    free( impl->keys );
    if (impl->view) cmv_Release( (IMapView_HSTRING_ApplicationDataContainer *)impl->view );
    free( impl );
}

static const GUID * const cmv_iter_rejects[] =
{
    &IID_IReferenceTracker_wine,
};
static const struct winrt_type cmv_iter_type =
{
    "Windows.Foundation.Collections.IIterator`1<Windows.Foundation.Collections.IKeyValuePair`2<String, Windows.Storage.ApplicationDataContainer>>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, cmv_iter_destroy, cmv_iter_rejects, ARRAY_SIZE( cmv_iter_rejects ),
    NULL, 0,
};

static HRESULT WINAPI cmv_iter_QI( void *iface, REFIID iid, void **out )
{
    struct cmv_iter *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI cmv_iter_AddRef( void *iface )
{ return winrt_obj_addref( &((struct cmv_iter *)iface)->core ); }
static ULONG WINAPI cmv_iter_Release( void *iface )
{ return winrt_obj_release( &((struct cmv_iter *)iface)->core ); }
static HRESULT WINAPI cmv_iter_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI cmv_iter_GetRCN( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IIterator`1<Windows.Foundation.Collections.IKeyValuePair`2<String, Windows.Storage.ApplicationDataContainer>>", 138, n );
}
static HRESULT WINAPI cmv_iter_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI cmv_iter_get_Current( void *iface, void **current )
{
    struct cmv_iter *impl = iface;
    struct cmv_kvp *kvp;
    IApplicationDataContainer *c = NULL;
    HRESULT hr;
    if (!current) return E_POINTER;
    *current = NULL;
    if (impl->index >= impl->count) return 0x8000000b;
    hr = cmv_Lookup( (IMapView_HSTRING_ApplicationDataContainer *)impl->view, impl->keys[impl->index], &c );
    if (FAILED( hr )) return hr;
    if (!(kvp = calloc( 1, sizeof(*kvp) ))) { IApplicationDataContainer_Release( c ); return E_OUTOFMEMORY; }
    kvp->vtbl = cmv_kvp_vtbl;
    winrt_obj_init_flat( &kvp->core, &cmv_kvp_type, &kvp->vtbl );
    WindowsDuplicateString( impl->keys[impl->index], &kvp->key );
    kvp->val = c;
    *current = kvp;
    return S_OK;
}
static HRESULT WINAPI cmv_iter_get_HasCurrent( void *iface, boolean *has )
{
    struct cmv_iter *impl = iface;
    if (!has) return E_POINTER;
    *has = impl->index < impl->count;
    return S_OK;
}
static HRESULT WINAPI cmv_iter_MoveNext( void *iface, boolean *has )
{
    struct cmv_iter *impl = iface;
    if (!has) return E_POINTER;
    if (impl->index < impl->count) impl->index++;
    *has = impl->index < impl->count;
    return S_OK;
}
static HRESULT WINAPI cmv_iter_GetMany( void *iface, UINT32 cap, void **items, UINT32 *actual )
{
    struct cmv_iter *impl = iface;
    UINT32 n = 0;
    if (!actual || (!items && cap)) return E_POINTER;
    while (n < cap && impl->index < impl->count)
    {
        if (FAILED( cmv_iter_get_Current( iface, &items[n] ) )) break;
        impl->index++;
        n++;
    }
    *actual = n;
    return S_OK;
}
static const void *cmv_iter_vtbl[] =
{
    cmv_iter_QI, cmv_iter_AddRef, cmv_iter_Release,
    cmv_iter_GetIids, cmv_iter_GetRCN, cmv_iter_GetTL,
    cmv_iter_get_Current, cmv_iter_get_HasCurrent, cmv_iter_MoveNext, cmv_iter_GetMany,
};

static HRESULT WINAPI cmv_First( IMapView_HSTRING_ApplicationDataContainer *iface, IUnknown **current )
{
    struct container_map_view *impl = (struct container_map_view *)iface;
    struct cmv_iter *it;
    HKEY hkey;
    DWORD cap = 8;
    if (!current) return E_POINTER;
    *current = NULL;
    if (!(it = calloc( 1, sizeof(*it) ))) return E_OUTOFMEMORY;
    it->vtbl = cmv_iter_vtbl;
    winrt_obj_init_flat( &it->core, &cmv_iter_type, &it->vtbl );
    it->view = impl;
    cmv_AddRef( iface );
    it->keys = calloc( cap, sizeof(HSTRING) );
    if (it->keys && RegOpenKeyExW( HKEY_CURRENT_USER, impl->parent_subkey, 0, KEY_READ, &hkey ) == ERROR_SUCCESS)
    {
        WCHAR name[256];
        DWORD idx = 0;
        for (;;)
        {
            DWORD len = ARRAY_SIZE(name);
            if (RegEnumKeyExW( hkey, idx++, name, &len, NULL, NULL, NULL, NULL ) != ERROR_SUCCESS) break;
            if (it->count >= cap)
            {
                HSTRING *nk = realloc( it->keys, cap * 2 * sizeof(HSTRING) );
                if (!nk) break;
                it->keys = nk;
                cap *= 2;
            }
            if (SUCCEEDED( WindowsCreateString( name, len, &it->keys[it->count] ) ))
                it->count++;
        }
        RegCloseKey( hkey );
    }
    *current = (IUnknown *)it;
    return S_OK;
}

static const struct empty_observable_map_view_vtbl cmv_vtbl =
{
    cmv_QueryInterface,
    cmv_AddRef,
    cmv_Release,
    cmv_GetIids,
    cmv_GetRuntimeClassName,
    cmv_GetTrustLevel,
    cmv_Lookup,
    cmv_get_Size,
    cmv_HasKey,
    empty_map_view_Split,
    cmv_First,
    empty_map_view_add_MapChanged,
    empty_map_view_remove_MapChanged,
};

static inline struct container_map_view *impl_from_cmv_iter( void *iface )
{
    return CONTAINING_RECORD( iface, struct container_map_view, iter_vtbl );
}
static HRESULT WINAPI cmv_iterable_QI( void *iface, REFIID iid, void **out )
{
    return cmv_QueryInterface( (IMapView_HSTRING_ApplicationDataContainer *)impl_from_cmv_iter( iface ), iid, out );
}
static ULONG WINAPI cmv_iterable_AddRef( void *iface )
{
    return cmv_AddRef( (IMapView_HSTRING_ApplicationDataContainer *)impl_from_cmv_iter( iface ) );
}
static ULONG WINAPI cmv_iterable_Release( void *iface )
{
    return cmv_Release( (IMapView_HSTRING_ApplicationDataContainer *)impl_from_cmv_iter( iface ) );
}
static HRESULT WINAPI cmv_iterable_GetIids( void *iface, ULONG *c, IID **i )
{
    return cmv_GetIids( (IMapView_HSTRING_ApplicationDataContainer *)impl_from_cmv_iter( iface ), c, i );
}
static HRESULT WINAPI cmv_iterable_GetRCN( void *iface, HSTRING *n )
{
    return cmv_GetRuntimeClassName( (IMapView_HSTRING_ApplicationDataContainer *)impl_from_cmv_iter( iface ), n );
}
static HRESULT WINAPI cmv_iterable_GetTL( void *iface, TrustLevel *l )
{
    return cmv_GetTrustLevel( (IMapView_HSTRING_ApplicationDataContainer *)impl_from_cmv_iter( iface ), l );
}
static HRESULT WINAPI cmv_iterable_First( void *iface, IUnknown **current )
{
    return cmv_First( (IMapView_HSTRING_ApplicationDataContainer *)impl_from_cmv_iter( iface ), current );
}
static const void *cmv_iterable_vtbl[] =
{
    cmv_iterable_QI,
    cmv_iterable_AddRef,
    cmv_iterable_Release,
    cmv_iterable_GetIids,
    cmv_iterable_GetRCN,
    cmv_iterable_GetTL,
    cmv_iterable_First,
};

static HRESULT WINAPI container_get_Containers( IApplicationDataContainer *iface, IMapView_HSTRING_ApplicationDataContainer **value )
{
    struct application_data_container *parent = impl_from_IApplicationDataContainer( iface );
    struct container_map_view *obj;
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    if (!(obj = calloc( 1, sizeof(*obj) ))) return E_OUTOFMEMORY;
    obj->vtbl = (const IMapView_HSTRING_ApplicationDataContainerVtbl *)&cmv_vtbl;
    obj->iter_vtbl = cmv_iterable_vtbl;
    winrt_obj_init_flat( &obj->core, &container_map_view_type, &obj->vtbl );
    obj->core.tracker_face = applicationdata_tracker_face;
    obj->locality = parent->locality;
    obj->owner = parent->owner;
    lstrcpynW( obj->parent_subkey, parent->subkey, ARRAY_SIZE(obj->parent_subkey) );
    *value = (IMapView_HSTRING_ApplicationDataContainer *)obj;
    return S_OK;
}

static HRESULT container_create( ApplicationDataLocality locality, struct application_data *owner,
                                 IApplicationDataContainer **out );

static HRESULT WINAPI container_CreateContainer( IApplicationDataContainer *iface, HSTRING name, ApplicationDataCreateDisposition disposition, IApplicationDataContainer **container )
{
    struct application_data_container *parent = impl_from_IApplicationDataContainer( iface );
    const WCHAR *k = WindowsGetStringRawBuffer( name, NULL );
    WCHAR child_subkey[512];
    HKEY hkey = NULL;
    LSTATUS st;
    HRESULT hr;
    TRACE( "iface %p, name %s, disposition %d, container %p\n", iface, debugstr_hstring(name), disposition, container );
    if (!container) return E_POINTER;
    *container = NULL;
    if (FAILED(hr = build_child_subkey( parent->subkey, k, child_subkey, ARRAY_SIZE(child_subkey) )))
        return hr;
    if (disposition == ApplicationDataCreateDisposition_Existing)
    {
        if (RegOpenKeyExW( HKEY_CURRENT_USER, child_subkey, 0, KEY_READ, &hkey ) != ERROR_SUCCESS)
            return HRESULT_FROM_WIN32( ERROR_FILE_NOT_FOUND );
        RegCloseKey( hkey );
    }
    else
    {
        st = RegCreateKeyExW( HKEY_CURRENT_USER, child_subkey, 0, NULL, 0, KEY_READ | KEY_WRITE, NULL, &hkey, NULL );
        if (st != ERROR_SUCCESS) return HRESULT_FROM_WIN32( st );
        RegCloseKey( hkey );
    }
    return container_create_subkey( parent->locality, parent->owner, child_subkey, container );
}

static HRESULT WINAPI container_DeleteContainer( IApplicationDataContainer *iface, HSTRING name )
{
    struct application_data_container *parent = impl_from_IApplicationDataContainer( iface );
    const WCHAR *k = WindowsGetStringRawBuffer( name, NULL );
    WCHAR child_subkey[512];
    HRESULT hr;
    if (FAILED(hr = build_child_subkey( parent->subkey, k, child_subkey, ARRAY_SIZE(child_subkey) )))
        return hr;
    RegDeleteTreeW( HKEY_CURRENT_USER, child_subkey );
    return S_OK;
}

static const struct IApplicationDataContainerVtbl container_vtbl =
{
    container_QueryInterface,
    container_AddRef,
    container_Release,
    container_GetIids,
    container_GetRuntimeClassName,
    container_GetTrustLevel,
    container_get_Name,
    container_get_Locality,
    container_get_Values,
    container_get_Containers,
    container_CreateContainer,
    container_DeleteContainer,
};

/* CsWinRT projection face: the .NET ApplicationDataContainer wrapper dispatches
 * Values/Containers through IApplicationDataContainerMethods (8dd8fcc5-...);
 * without it the shader decodes get_Values off the property-face ComVirtualMethodData
 * and the Values RCW chain AV-storms (s220-s223, 33M first-chance lines). */
static HRESULT WINAPI container_methods_QueryInterface( IApplicationDataContainerMethods *iface, REFIID iid, void **out )
{
    struct application_data_container *impl = impl_from_container_methods( iface );
    TRACE( "%s\n", debugstr_a(__func__) );
    return IApplicationDataContainer_QueryInterface( &impl->IApplicationDataContainer_iface, iid, out );
}

static ULONG WINAPI container_methods_AddRef( IApplicationDataContainerMethods *iface )
{
    struct application_data_container *impl = impl_from_container_methods( iface );
    TRACE( "%s\n", debugstr_a(__func__) );
    return IApplicationDataContainer_AddRef( &impl->IApplicationDataContainer_iface );
}

static ULONG WINAPI container_methods_Release( IApplicationDataContainerMethods *iface )
{
    struct application_data_container *impl = impl_from_container_methods( iface );
    TRACE( "%s\n", debugstr_a(__func__) );
    return IApplicationDataContainer_Release( &impl->IApplicationDataContainer_iface );
}

static HRESULT WINAPI container_methods_GetIids( IApplicationDataContainerMethods *iface, ULONG *count, IID **iids )
{
    struct application_data_container *impl = impl_from_container_methods( iface );
    TRACE( "%s\n", debugstr_a(__func__) );
    return IApplicationDataContainer_GetIids( &impl->IApplicationDataContainer_iface, count, iids );
}

static HRESULT WINAPI container_methods_GetRuntimeClassName( IApplicationDataContainerMethods *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Storage.ApplicationDataContainer", 39, name );
}

static HRESULT WINAPI container_methods_GetTrustLevel( IApplicationDataContainerMethods *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI container_methods_GetAllContains( IApplicationDataContainerMethods *iface,
                                                       IApplicationDataContainer **container )
{
    struct application_data_container *impl = impl_from_container_methods( iface );
    TRACE( "%s\n", debugstr_a(__func__) );
    return container_create( impl->locality, impl->owner, container );
}

static HRESULT WINAPI container_methods_get_Values( IApplicationDataContainerMethods *iface, IPropertySet **value )
{
    struct application_data_container *impl = impl_from_container_methods( iface );
    TRACE( "%s\n", debugstr_a(__func__) );
    return container_get_Values( &impl->IApplicationDataContainer_iface, value );
}

static HRESULT WINAPI container_methods_get_Containers( IApplicationDataContainerMethods *iface, IMapView_HSTRING_ApplicationDataContainer **value )
{
    struct application_data_container *impl = impl_from_container_methods( iface );
    TRACE( "%s\n", debugstr_a(__func__) );
    return container_get_Containers( &impl->IApplicationDataContainer_iface, value );
}

static HRESULT WINAPI container_methods_CreateContainer( IApplicationDataContainerMethods *iface, HSTRING name,
                                                        ApplicationDataCreateDisposition disposition, IApplicationDataContainer **container )
{
    struct application_data_container *impl = impl_from_container_methods( iface );
    TRACE( "%s\n", debugstr_a(__func__) );
    return container_CreateContainer( &impl->IApplicationDataContainer_iface, name, disposition, container );
}

static HRESULT WINAPI container_methods_DeleteContainer( IApplicationDataContainerMethods *iface, HSTRING name )
{
    struct application_data_container *impl = impl_from_container_methods( iface );
    TRACE( "%s\n", debugstr_a(__func__) );
    return container_DeleteContainer( &impl->IApplicationDataContainer_iface, name );
}

static const struct IApplicationDataContainerMethodsVtbl container_methods_vtbl =
{
    container_methods_QueryInterface,
    container_methods_AddRef,
    container_methods_Release,
    container_methods_GetIids,
    container_methods_GetRuntimeClassName,
    container_methods_GetTrustLevel,
        container_methods_get_Values,
    container_methods_get_Containers,
    container_methods_CreateContainer,
    container_methods_DeleteContainer,
container_methods_GetAllContains,
};

static HRESULT container_create_subkey( ApplicationDataLocality locality, struct application_data *owner,
                                        const WCHAR *subkey, IApplicationDataContainer **out )
{
    struct application_data_container *impl;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IApplicationDataContainer_iface.lpVtbl = &container_vtbl;
    impl->IApplicationDataContainerMethods_iface.lpVtbl = &container_methods_vtbl;
    winrt_obj_init_flat( &impl->core, &application_data_container_type,
                         &impl->IApplicationDataContainer_iface );
    impl->core.tracker_face = applicationdata_tracker_face;
    impl->locality = locality;
    impl->owner = owner;
    lstrcpynW( impl->subkey, subkey, ARRAY_SIZE(impl->subkey) );
    *out = &impl->IApplicationDataContainer_iface;
    return S_OK;
}

static HRESULT container_create( ApplicationDataLocality locality, struct application_data *owner,
                                 IApplicationDataContainer **out )
{
    WCHAR subkey[512];
    settings_subkey( locality, subkey, ARRAY_SIZE(subkey) );
    return container_create_subkey( locality, owner, subkey, out );
}

static HRESULT WINAPI application_data_get_LocalSettings( IApplicationData *iface, IApplicationDataContainer **value )
{
    static IApplicationDataContainer *local_settings;
    if (!value) return E_POINTER;
    if (!local_settings)
        container_create( ApplicationDataLocality_Local, impl_from_IApplicationData( iface ), &local_settings );
    *value = local_settings;
    if (local_settings) IApplicationDataContainer_AddRef( local_settings );
    return *value ? S_OK : E_FAIL;
}

static HRESULT WINAPI application_data_get_RoamingSettings( IApplicationData *iface, IApplicationDataContainer **value )
{
    static IApplicationDataContainer *roaming_settings;
    if (!value) return E_POINTER;
    if (!roaming_settings)
        container_create( ApplicationDataLocality_Roaming, impl_from_IApplicationData( iface ), &roaming_settings );
    *value = roaming_settings;
    if (roaming_settings) IApplicationDataContainer_AddRef( roaming_settings );
    return *value ? S_OK : E_FAIL;
}

static HRESULT WINAPI application_data_methods_QueryInterface( IApplicationDataMethods *iface, REFIID iid, void **out )
{
    struct application_data *impl = impl_from_IApplicationDataMethods( iface );
    return IApplicationData_QueryInterface( &impl->IApplicationData_iface, iid, out );
}

static ULONG WINAPI application_data_methods_AddRef( IApplicationDataMethods *iface )
{
    struct application_data *impl = impl_from_IApplicationDataMethods( iface );
    return IApplicationData_AddRef( &impl->IApplicationData_iface );
}

static ULONG WINAPI application_data_methods_Release( IApplicationDataMethods *iface )
{
    struct application_data *impl = impl_from_IApplicationDataMethods( iface );
    return IApplicationData_Release( &impl->IApplicationData_iface );
}

static HRESULT WINAPI application_data_methods_GetIids( IApplicationDataMethods *iface, ULONG *count, IID **iids )
{
    struct application_data *impl = impl_from_IApplicationDataMethods( iface );
    return application_data_GetIids( &impl->IApplicationData_iface, count, iids );
}

static HRESULT WINAPI application_data_methods_GetRuntimeClassName( IApplicationDataMethods *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Storage.ApplicationData", 31, name );
}

static HRESULT WINAPI application_data_methods_GetTrustLevel( IApplicationDataMethods *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI application_data_methods_get_LocalSettings( IApplicationDataMethods *iface, IApplicationDataContainer **value )
{
    struct application_data *impl = impl_from_IApplicationDataMethods( iface );
    return application_data_get_LocalSettings( &impl->IApplicationData_iface, value );
}

static HRESULT WINAPI application_data_methods_get_RoamingSettings( IApplicationDataMethods *iface, IApplicationDataContainer **value )
{
    struct application_data *impl = impl_from_IApplicationDataMethods( iface );
    return application_data_get_RoamingSettings( &impl->IApplicationData_iface, value );
}

static HRESULT WINAPI application_data_methods_CreateCompositeStream( IApplicationDataMethods *iface,
                                                                      IInspectable *stream,
                                                                      struct __x_ABI_CWindows_CStorage_CStreams_CIRandomAccessStream **composite_stream )
{
    return E_NOTIMPL;
}

static const struct IApplicationDataMethodsVtbl application_data_methods_vtbl =
{
    application_data_methods_QueryInterface,
    application_data_methods_AddRef,
    application_data_methods_Release,
    application_data_methods_GetIids,
    application_data_methods_GetRuntimeClassName,
    application_data_methods_GetTrustLevel,
    application_data_methods_get_LocalSettings,
    application_data_methods_get_RoamingSettings,
    application_data_methods_CreateCompositeStream,
};

/* Windows.Storage.IStorageFolder2 is commented out in our windows.storage.idl,
 * so declare the interface locally. {e827e6b9-08d9-0aae-a0ac-fe5ed3cbbbd3} */
interface IStorageFolder2;
typedef interface IStorageFolder2 IStorageFolder2;
struct IStorageFolder2Vtbl;
interface IStorageFolder2
{
    const struct IStorageFolder2Vtbl *lpVtbl;
};
typedef struct IStorageFolder2Vtbl
{
    HRESULT (WINAPI *QueryInterface)( IStorageFolder2 *iface, REFIID iid, void **out );
    ULONG (WINAPI *AddRef)( IStorageFolder2 *iface );
    ULONG (WINAPI *Release)( IStorageFolder2 *iface );
    HRESULT (WINAPI *GetIids)( IStorageFolder2 *iface, ULONG *iid_count, IID **iids );
    HRESULT (WINAPI *GetRuntimeClassName)( IStorageFolder2 *iface, HSTRING *class_name );
    HRESULT (WINAPI *GetTrustLevel)( IStorageFolder2 *iface, TrustLevel *trust_level );
    HRESULT (WINAPI *TryGetItemAsync)( IStorageFolder2 *iface, HSTRING name,
                                       IAsyncOperation_IStorageItem **result );
} IStorageFolder2Vtbl;

static const IID IID_IStorageFolder2 =
{ 0xe827e8b9, 0x08d9, 0x4a8e, { 0xa0, 0xac, 0xfe, 0x5e, 0xd3, 0xcb, 0xbb, 0xd3 } };

static const struct winrt_type storage_folder_type;

struct storage_folder
{
    IStorageFolder IStorageFolder_iface;
    IStorageItem IStorageItem_iface;
    IStorageItem2 IStorageItem2_iface;
    IStorageFolder2 IStorageFolder2_iface;
    IApplicationDataContainerMethods IApplicationDataContainerMethods_iface;
    struct winrt_obj core;
    WCHAR path[MAX_PATH];
};

static void WINAPI storage_folder_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct storage_folder, core ) );
}

static const struct winrt_flat_face_entry storage_folder_faces[] =
{
    { &IID_IStorageFolder, offsetof( struct storage_folder, IStorageFolder_iface ) },
    { &IID_IStorageItem, offsetof( struct storage_folder, IStorageItem_iface ) },
    { &IID_IStorageItem2, offsetof( struct storage_folder, IStorageItem2_iface ) },
    { &IID_IStorageFolder2, offsetof( struct storage_folder, IStorageFolder2_iface ) },
};
static const struct winrt_type storage_folder_type =
{
    "Windows.Storage.StorageFolder",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, storage_folder_destroy, NULL, 0,
    storage_folder_faces, ARRAY_SIZE( storage_folder_faces ),
};

static inline struct storage_folder *impl_from_IStorageFolder( IStorageFolder *iface )
{
    return CONTAINING_RECORD( iface, struct storage_folder, IStorageFolder_iface );
}

static inline struct storage_folder *impl_from_IStorageItem( IStorageItem *iface )
{
    return CONTAINING_RECORD( iface, struct storage_folder, IStorageItem_iface );
}

static inline struct storage_folder *impl_from_IStorageItem2( IStorageItem2 *iface )
{
    return CONTAINING_RECORD( iface, struct storage_folder, IStorageItem2_iface );
}

static inline struct storage_folder *impl_from_IStorageFolder2( IStorageFolder2 *iface )
{
    return CONTAINING_RECORD( iface, struct storage_folder, IStorageFolder2_iface );
}

static inline struct storage_folder *folder_impl_from_IApplicationDataContainerMethods(
        IApplicationDataContainerMethods *iface )
{
    return CONTAINING_RECORD( iface, struct storage_folder, IApplicationDataContainerMethods_iface );
}

static HRESULT WINAPI storage_folder_QueryInterface( IStorageFolder *iface, REFIID iid, void **out );
static ULONG WINAPI storage_folder_AddRef( IStorageFolder *iface );
static ULONG WINAPI storage_folder_Release( IStorageFolder *iface );
static HRESULT WINAPI storage_folder_GetIids( IStorageFolder *iface, ULONG *count, IID **iids );
static HRESULT WINAPI storage_folder_GetRuntimeClassName( IStorageFolder *iface, HSTRING *name );
static HRESULT WINAPI storage_folder_GetTrustLevel( IStorageFolder *iface, TrustLevel *level );

static HRESULT WINAPI folder_methods_QueryInterface( IApplicationDataContainerMethods *iface, REFIID iid, void **out )
{
    return storage_folder_QueryInterface( &folder_impl_from_IApplicationDataContainerMethods( iface )->IStorageFolder_iface, iid, out );
}

static ULONG WINAPI folder_methods_AddRef( IApplicationDataContainerMethods *iface )
{
    return storage_folder_AddRef( &folder_impl_from_IApplicationDataContainerMethods( iface )->IStorageFolder_iface );
}

static ULONG WINAPI folder_methods_Release( IApplicationDataContainerMethods *iface )
{
    return storage_folder_Release( &folder_impl_from_IApplicationDataContainerMethods( iface )->IStorageFolder_iface );
}

static HRESULT WINAPI folder_methods_GetIids( IApplicationDataContainerMethods *iface, ULONG *count, IID **iids )
{
    return storage_folder_GetIids( &folder_impl_from_IApplicationDataContainerMethods( iface )->IStorageFolder_iface, count, iids );
}

static HRESULT WINAPI folder_methods_GetRuntimeClassName( IApplicationDataContainerMethods *iface, HSTRING *name )
{
    return storage_folder_GetRuntimeClassName( &folder_impl_from_IApplicationDataContainerMethods( iface )->IStorageFolder_iface, name );
}

static HRESULT WINAPI folder_methods_GetTrustLevel( IApplicationDataContainerMethods *iface, TrustLevel *level )
{
    return storage_folder_GetTrustLevel( &folder_impl_from_IApplicationDataContainerMethods( iface )->IStorageFolder_iface, level );
}

static HRESULT WINAPI folder_methods_GetAllContains( IApplicationDataContainerMethods *iface,
                                                    IApplicationDataContainer **container )
{
    return container_create( ApplicationDataLocality_Local, NULL, container );
}

static HRESULT WINAPI folder_methods_get_Values( IApplicationDataContainerMethods *iface, IPropertySet **value )
{
    IApplicationDataContainer *snap;
    HRESULT hr = container_create( ApplicationDataLocality_Local, NULL, &snap );
    if (FAILED( hr )) return hr;
    hr = container_get_Values( snap, value );
    IApplicationDataContainer_Release( snap );
    return hr;
}

static HRESULT WINAPI folder_methods_get_Containers( IApplicationDataContainerMethods *iface,
                                                    IMapView_HSTRING_ApplicationDataContainer **value )
{
    IApplicationDataContainer *snap;
    HRESULT hr = container_create( ApplicationDataLocality_Local, NULL, &snap );
    if (FAILED( hr )) return hr;
    hr = container_get_Containers( snap, value );
    IApplicationDataContainer_Release( snap );
    return hr;
}

static HRESULT WINAPI folder_methods_CreateContainer( IApplicationDataContainerMethods *iface, HSTRING name,
                                                     ApplicationDataCreateDisposition disposition,
                                                     IApplicationDataContainer **container )
{
    IApplicationDataContainer *snap;
    HRESULT hr = container_create( ApplicationDataLocality_Local, NULL, &snap );
    if (FAILED( hr )) return hr;
    hr = container_CreateContainer( snap, name, disposition, container );
    IApplicationDataContainer_Release( snap );
    return hr;
}

static HRESULT WINAPI folder_methods_DeleteContainer( IApplicationDataContainerMethods *iface, HSTRING name )
{
    IApplicationDataContainer *snap;
    HRESULT hr = container_create( ApplicationDataLocality_Local, NULL, &snap );
    if (FAILED( hr )) return hr;
    hr = container_DeleteContainer( snap, name );
    IApplicationDataContainer_Release( snap );
    return hr;
}

static const struct IApplicationDataContainerMethodsVtbl storage_folder_methods_vtbl =
{
    folder_methods_QueryInterface,
    folder_methods_AddRef,
    folder_methods_Release,
    folder_methods_GetIids,
    folder_methods_GetRuntimeClassName,
    folder_methods_GetTrustLevel,
        folder_methods_get_Values,
    folder_methods_get_Containers,
    folder_methods_CreateContainer,
    folder_methods_DeleteContainer,
folder_methods_GetAllContains,
};

static HRESULT WINAPI storage_folder_QueryInterface( IStorageFolder *iface, REFIID iid, void **out )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI storage_folder_AddRef( IStorageFolder *iface )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI storage_folder_Release( IStorageFolder *iface )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI storage_folder_GetIids( IStorageFolder *iface, ULONG *count, IID **iids )
{
    IID *array;

    if (!count || !iids) return E_INVALIDARG;
    array = CoTaskMemAlloc( 4 * sizeof(IID) );
    if (!array) return E_OUTOFMEMORY;
    array[0] = IID_IStorageFolder;
    array[1] = IID_IStorageItem;
    array[2] = IID_IStorageItem2;
    array[3] = IID_IStorageFolder2;
    *count = 4;
    *iids = array;
    return S_OK;
}
static HRESULT WINAPI storage_folder_GetRuntimeClassName( IStorageFolder *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.Storage.StorageFolder", 29, name ); }
static HRESULT WINAPI storage_folder_GetTrustLevel( IStorageFolder *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }

static HRESULT storage_folder_create( const WCHAR *path, IStorageFolder **out );

static const struct winrt_type folder_async_op_type;

struct folder_async_op
{
    IAsyncOperation_StorageFolder IAsyncOperation_iface;
    IAsyncInfo IAsyncInfo_iface;
    struct winrt_obj core;
    IStorageFolder *result;
};

static void WINAPI folder_async_op_destroy( struct winrt_obj *obj )
{
    struct folder_async_op *impl = CONTAINING_RECORD( obj, struct folder_async_op, core );

    if (impl->result) IStorageFolder_Release( impl->result );
    free( impl );
}

static const struct winrt_flat_face_entry folder_async_op_faces[] =
{
    { &IID_asyncop_storagefolder_local, offsetof( struct folder_async_op, IAsyncOperation_iface ) },
    { &IID_IAsyncInfo, offsetof( struct folder_async_op, IAsyncInfo_iface ) },
};
static const struct winrt_type folder_async_op_type =
{
    "Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFolder>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, folder_async_op_destroy, NULL, 0,
    folder_async_op_faces, ARRAY_SIZE( folder_async_op_faces ),
};

static inline struct folder_async_op *impl_from_folder_op( IAsyncOperation_StorageFolder *iface )
{
    return CONTAINING_RECORD( iface, struct folder_async_op, IAsyncOperation_iface );
}
static inline struct folder_async_op *impl_from_folder_info( IAsyncInfo *iface )
{
    return CONTAINING_RECORD( iface, struct folder_async_op, IAsyncInfo_iface );
}

static HRESULT WINAPI folder_op_QueryInterface( IAsyncOperation_StorageFolder *iface, REFIID iid, void **out )
{
    struct folder_async_op *impl = impl_from_folder_op( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI folder_op_AddRef( IAsyncOperation_StorageFolder *iface )
{
    return winrt_obj_addref( &impl_from_folder_op( iface )->core );
}
static ULONG WINAPI folder_op_Release( IAsyncOperation_StorageFolder *iface )
{
    return winrt_obj_release( &impl_from_folder_op( iface )->core );
}
static HRESULT WINAPI folder_op_GetIids( IAsyncOperation_StorageFolder *iface, ULONG *count, IID **iids )
{
    if (!count || !iids) return E_POINTER;
    *count = 0; *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI folder_op_GetRuntimeClassName( IAsyncOperation_StorageFolder *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFolder>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}
static HRESULT WINAPI folder_op_GetTrustLevel( IAsyncOperation_StorageFolder *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI folder_op_put_Completed( IAsyncOperation_StorageFolder *iface,
        __FIAsyncOperationCompletedHandler_1_Windows__CStorage__CStorageFolder *handler )
{
    if (handler) handler->lpVtbl->Invoke( handler, iface, Completed );
    return S_OK;
}
static HRESULT WINAPI folder_op_get_Completed( IAsyncOperation_StorageFolder *iface,
        __FIAsyncOperationCompletedHandler_1_Windows__CStorage__CStorageFolder **handler )
{
    if (handler) *handler = NULL;
    return S_OK;
}
static HRESULT WINAPI folder_op_GetResults( IAsyncOperation_StorageFolder *iface, IStorageFolder **results )
{
    struct folder_async_op *impl = impl_from_folder_op( iface );
    if (!results) return E_POINTER;
    *results = impl->result;
    if (*results) IStorageFolder_AddRef( *results );
    return S_OK;
}
static const struct __FIAsyncOperation_1_Windows__CStorage__CStorageFolderVtbl folder_op_vtbl =
{
    folder_op_QueryInterface,
    folder_op_AddRef,
    folder_op_Release,
    folder_op_GetIids,
    folder_op_GetRuntimeClassName,
    folder_op_GetTrustLevel,
    folder_op_put_Completed,
    folder_op_get_Completed,
    folder_op_GetResults,
};

static HRESULT WINAPI folder_info_QueryInterface( IAsyncInfo *iface, REFIID iid, void **out )
{
    return folder_op_QueryInterface( &impl_from_folder_info( iface )->IAsyncOperation_iface, iid, out );
}
static ULONG WINAPI folder_info_AddRef( IAsyncInfo *iface )
{
    return folder_op_AddRef( &impl_from_folder_info( iface )->IAsyncOperation_iface );
}
static ULONG WINAPI folder_info_Release( IAsyncInfo *iface )
{
    return folder_op_Release( &impl_from_folder_info( iface )->IAsyncOperation_iface );
}
static HRESULT WINAPI folder_info_GetIids( IAsyncInfo *iface, ULONG *count, IID **iids )
{
    if (!count || !iids) return E_POINTER;
    *count = 0; *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI folder_info_GetRuntimeClassName( IAsyncInfo *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.Foundation.IAsyncInfo";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}
static HRESULT WINAPI folder_info_GetTrustLevel( IAsyncInfo *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI folder_info_get_Id( IAsyncInfo *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI folder_info_get_Status( IAsyncInfo *iface, AsyncStatus *status ) { if (status) *status = Completed; return S_OK; }
static HRESULT WINAPI folder_info_get_ErrorCode( IAsyncInfo *iface, HRESULT *err ) { if (err) *err = S_OK; return S_OK; }
static HRESULT WINAPI folder_info_Cancel( IAsyncInfo *iface ) { return S_OK; }
static HRESULT WINAPI folder_info_Close( IAsyncInfo *iface ) { return S_OK; }
static const struct IAsyncInfoVtbl folder_info_vtbl =
{
    folder_info_QueryInterface,
    folder_info_AddRef,
    folder_info_Release,
    folder_info_GetIids,
    folder_info_GetRuntimeClassName,
    folder_info_GetTrustLevel,
    folder_info_get_Id,
    folder_info_get_Status,
    folder_info_get_ErrorCode,
    folder_info_Cancel,
    folder_info_Close,
};

static HRESULT folder_op_create( IStorageFolder *folder, IAsyncOperation_StorageFolder **out )
{
    struct folder_async_op *op;
    if (!out) return E_POINTER;
    if (!(op = calloc( 1, sizeof(*op) ))) return E_OUTOFMEMORY;
    op->IAsyncOperation_iface.lpVtbl = &folder_op_vtbl;
    op->IAsyncInfo_iface.lpVtbl = &folder_info_vtbl;
    winrt_obj_init_flat( &op->core, &folder_async_op_type, &op->IAsyncOperation_iface );
    op->core.tracker_face = applicationdata_tracker_face;
    op->result = folder;
    if (folder) IStorageFolder_AddRef( folder );
    *out = &op->IAsyncOperation_iface;
    return S_OK;
}

/* StorageFile + IAsyncOperation<StorageFile*> */
static const struct winrt_type storage_file_type;

struct storage_file
{
    IStorageFile IStorageFile_iface;
    IStorageItem IStorageItem_iface;
    struct winrt_obj core;
    WCHAR path[MAX_PATH];
};

static void WINAPI storage_file_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct storage_file, core ) );
}

static const struct winrt_flat_face_entry storage_file_faces[] =
{
    { &IID_IStorageFile, offsetof( struct storage_file, IStorageFile_iface ) },
    { &IID_IStorageItem, offsetof( struct storage_file, IStorageItem_iface ) },
};
static const struct winrt_type storage_file_type =
{
    "Windows.Storage.StorageFile",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, storage_file_destroy, NULL, 0,
    storage_file_faces, ARRAY_SIZE( storage_file_faces ),
};

static inline struct storage_file *impl_from_IStorageFile( IStorageFile *iface )
{
    return CONTAINING_RECORD( iface, struct storage_file, IStorageFile_iface );
}
static inline struct storage_file *file_impl_from_IStorageItem( IStorageItem *iface )
{
    return CONTAINING_RECORD( iface, struct storage_file, IStorageItem_iface );
}

static HRESULT WINAPI storage_file_QueryInterface( IStorageFile *iface, REFIID iid, void **out )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI storage_file_AddRef( IStorageFile *iface )
{
    return winrt_obj_addref( &impl_from_IStorageFile( iface )->core );
}
static ULONG WINAPI storage_file_Release( IStorageFile *iface )
{
    return winrt_obj_release( &impl_from_IStorageFile( iface )->core );
}
static HRESULT WINAPI storage_file_GetIids( IStorageFile *iface, ULONG *count, IID **iids )
{
    IID *array;
    if (!count || !iids) return E_INVALIDARG;
    if (!(array = CoTaskMemAlloc( 2 * sizeof(IID) ))) return E_OUTOFMEMORY;
    array[0] = IID_IStorageFile;
    array[1] = IID_IStorageItem;
    *count = 2;
    *iids = array;
    return S_OK;
}
static HRESULT WINAPI storage_file_GetRuntimeClassName( IStorageFile *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Storage.StorageFile", 27, name );
}
static HRESULT WINAPI storage_file_GetTrustLevel( IStorageFile *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI storage_file_get_FileType( IStorageFile *iface, HSTRING *value )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    const WCHAR *dot = wcsrchr( impl->path, '.' );
    if (!value) return E_POINTER;
    return WindowsCreateString( dot ? dot : L"", dot ? wcslen(dot) : 0, value );
}
static HRESULT WINAPI storage_file_get_ContentType( IStorageFile *iface, HSTRING *value )
{
    if (!value) return E_POINTER;
    return WindowsCreateString( L"application/octet-stream", 24, value );
}
/* File-backed IRandomAccessStream (IInputStream + IOutputStream + IClosable) */
static const struct winrt_type file_ras_u32_op_type;

struct file_ras_u32_op
{
    const void *const *vtbl_op;
    const IAsyncInfoVtbl *vtbl_info;
    struct winrt_obj core;
    UINT32 val_u32;
    boolean val_bool;
    BOOL is_bool;
    void *val_obj;
};

static void WINAPI file_ras_u32_op_destroy( struct winrt_obj *obj )
{
    struct file_ras_u32_op *impl = CONTAINING_RECORD( obj, struct file_ras_u32_op, core );

    if (impl->val_obj) IUnknown_Release( (IUnknown *)impl->val_obj );
    free( impl );
}

static const struct winrt_flat_face_entry file_ras_u32_op_faces[] =
{
    { &IID_IAsyncAction, offsetof( struct file_ras_u32_op, vtbl_op ) },
    { &IID_asyncop_prog_u32_u32, offsetof( struct file_ras_u32_op, vtbl_op ) },
    { &IID_asyncop_prog_ibuffer_u32, offsetof( struct file_ras_u32_op, vtbl_op ) },
    { &IID_asyncop_boolean, offsetof( struct file_ras_u32_op, vtbl_op ) },
    { &IID_asyncop_ras, offsetof( struct file_ras_u32_op, vtbl_op ) },
    { &IID_asyncop_storageitem, offsetof( struct file_ras_u32_op, vtbl_op ) },
    { &IID_IAsyncOperation_IVectorView_StorageFile, offsetof( struct file_ras_u32_op, vtbl_op ) },
    { &IID_IAsyncInfo, offsetof( struct file_ras_u32_op, vtbl_info ) },
};
static const struct winrt_type file_ras_u32_op_type =
{
    "Windows.Foundation.IAsyncOperation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, file_ras_u32_op_destroy, NULL, 0,
    file_ras_u32_op_faces, ARRAY_SIZE( file_ras_u32_op_faces ),
};

static inline struct file_ras_u32_op *impl_from_fras_op( void *iface )
{
    return CONTAINING_RECORD( iface, struct file_ras_u32_op, vtbl_op );
}
static inline struct file_ras_u32_op *impl_from_fras_info( IAsyncInfo *iface )
{
    return CONTAINING_RECORD( iface, struct file_ras_u32_op, vtbl_info );
}

static HRESULT WINAPI fras_op_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct file_ras_u32_op *impl = impl_from_fras_op( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI fras_op_AddRef( void *iface ) { return winrt_obj_addref( &impl_from_fras_op( iface )->core ); }
static ULONG WINAPI fras_op_Release( void *iface ) { return winrt_obj_release( &impl_from_fras_op( iface )->core ); }
static HRESULT WINAPI fras_op_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI fras_op_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.IAsyncOperation";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI fras_op_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI fras_op_put_Progress( void *iface, void *h ) { return S_OK; }
static HRESULT WINAPI fras_op_get_Progress( void *iface, void **h ) { if (h) *h = NULL; return S_OK; }
static HRESULT WINAPI fras_op_put_Completed( void *iface, void *handler )
{
    if (handler)
    {
        HRESULT (STDMETHODCALLTYPE *invoke)( void *, void *, AsyncStatus ) =
            (void *)((void *const *)(*(void *const **)handler))[3];
        invoke( handler, iface, Completed );
    }
    return S_OK;
}
static HRESULT WINAPI fras_op_get_Completed( void *iface, void **h ) { if (h) *h = NULL; return S_OK; }
static HRESULT WINAPI fras_op_GetResults( void *iface, void *results )
{
    struct file_ras_u32_op *impl = impl_from_fras_op( iface );
    if (!results) return E_POINTER;
    if (impl->val_obj)
    {
        IUnknown_AddRef( (IUnknown *)impl->val_obj );
        *(void **)results = impl->val_obj;
    }
    else if (impl->is_bool)
        *(boolean *)results = impl->val_bool;
    else
        *(UINT32 *)results = impl->val_u32;
    return S_OK;
}
static HRESULT WINAPI fras_action_GetResults( void *iface )
{
    return S_OK;
}
/* IAsyncAction vtbl (slots 6=put_Completed, 7=get_Completed, 8=GetResults) */
static const void *const fras_action_op_vtbl[] =
{
    fras_op_QueryInterface, fras_op_AddRef, fras_op_Release,
    fras_op_GetIids, fras_op_GetRuntimeClassName, fras_op_GetTrustLevel,
    fras_op_put_Completed, fras_op_get_Completed, fras_action_GetResults,
};
/* Plain IAsyncOperation<T> vtbl (slots 6=put_Completed, 7=get_Completed, 8=GetResults) */
static const void *const fras_plain_op_vtbl[] =
{
    fras_op_QueryInterface, fras_op_AddRef, fras_op_Release,
    fras_op_GetIids, fras_op_GetRuntimeClassName, fras_op_GetTrustLevel,
    fras_op_put_Completed, fras_op_get_Completed, fras_op_GetResults,
};
/* IAsyncOperationWithProgress<T, P> vtbl (slots 6=put_Progress, 7=get_Progress, 8=put_Completed, 9=get_Completed, 10=GetResults) */
static const void *const fras_prog_op_vtbl[] =
{
    fras_op_QueryInterface, fras_op_AddRef, fras_op_Release,
    fras_op_GetIids, fras_op_GetRuntimeClassName, fras_op_GetTrustLevel,
    fras_op_put_Progress, fras_op_get_Progress,
    fras_op_put_Completed, fras_op_get_Completed, fras_op_GetResults,
};

static HRESULT WINAPI fras_info_QI( IAsyncInfo *iface, REFIID iid, void **out )
{ return fras_op_QueryInterface( &impl_from_fras_info( iface )->vtbl_op, iid, out ); }
static ULONG WINAPI fras_info_AddRef( IAsyncInfo *iface ) { return fras_op_AddRef( &impl_from_fras_info( iface )->vtbl_op ); }
static ULONG WINAPI fras_info_Release( IAsyncInfo *iface ) { return fras_op_Release( &impl_from_fras_info( iface )->vtbl_op ); }
static HRESULT WINAPI fras_info_GetIids( IAsyncInfo *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI fras_info_GetRuntimeClassName( IAsyncInfo *iface, HSTRING *n )
{ static const WCHAR cls[] = L"Windows.Foundation.IAsyncInfo"; return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n ); }
static HRESULT WINAPI fras_info_GetTrustLevel( IAsyncInfo *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI fras_info_get_Id( IAsyncInfo *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI fras_info_get_Status( IAsyncInfo *iface, AsyncStatus *s ) { if (s) *s = Completed; return S_OK; }
static HRESULT WINAPI fras_info_get_ErrorCode( IAsyncInfo *iface, HRESULT *e ) { if (e) *e = S_OK; return S_OK; }
static HRESULT WINAPI fras_info_Cancel( IAsyncInfo *iface ) { return S_OK; }
static HRESULT WINAPI fras_info_Close( IAsyncInfo *iface ) { return S_OK; }
static const IAsyncInfoVtbl fras_info_vtbl =
{
    fras_info_QI, fras_info_AddRef, fras_info_Release,
    fras_info_GetIids, fras_info_GetRuntimeClassName, fras_info_GetTrustLevel,
    fras_info_get_Id, fras_info_get_Status, fras_info_get_ErrorCode, fras_info_Cancel, fras_info_Close,
};

static HRESULT create_fras_op( BOOL with_progress, void *obj, UINT32 u32, BOOL is_bool, boolean bval, void **out )
{
    struct file_ras_u32_op *op;
    if (!out) return E_POINTER;
    if (!(op = calloc( 1, sizeof(*op) ))) return E_OUTOFMEMORY;
    op->vtbl_op = with_progress ? fras_prog_op_vtbl : fras_plain_op_vtbl;
    op->vtbl_info = &fras_info_vtbl;
    winrt_obj_init_flat( &op->core, &file_ras_u32_op_type, &op->vtbl_op );
    op->core.tracker_face = applicationdata_tracker_face;
    op->val_obj = obj;
    if (obj) IUnknown_AddRef( (IUnknown *)obj );
    op->val_u32 = u32;
    op->is_bool = is_bool;
    op->val_bool = bval;
    *out = &op->vtbl_op;
    return S_OK;
}

static HRESULT create_fras_action_op( void **out )
{
    struct file_ras_u32_op *op;
    if (!out) return E_POINTER;
    if (!(op = calloc( 1, sizeof(*op) ))) return E_OUTOFMEMORY;
    op->vtbl_op = fras_action_op_vtbl;
    op->vtbl_info = &fras_info_vtbl;
    winrt_obj_init_flat( &op->core, &file_ras_u32_op_type, &op->vtbl_op );
    op->core.tracker_face = applicationdata_tracker_face;
    *out = &op->vtbl_op;
    return S_OK;
}

static const struct winrt_type file_ras_type;

struct file_ras
{
    IRandomAccessStream IRandomAccessStream_iface;
    IInputStream IInputStream_iface;
    IOutputStream IOutputStream_iface;
    IClosable IClosable_iface;
    struct winrt_obj core;
    HANDLE handle;
    BOOL writable;
    WCHAR path[MAX_PATH];
};

static void WINAPI file_ras_destroy( struct winrt_obj *obj )
{
    struct file_ras *impl = CONTAINING_RECORD( obj, struct file_ras, core );

    if (impl->handle != INVALID_HANDLE_VALUE) CloseHandle( impl->handle );
    free( impl );
}

static const struct winrt_flat_face_entry file_ras_faces[] =
{
    { &IID_IRandomAccessStream, offsetof( struct file_ras, IRandomAccessStream_iface ) },
    { &IID_IInputStream, offsetof( struct file_ras, IInputStream_iface ) },
    { &IID_IOutputStream, offsetof( struct file_ras, IOutputStream_iface ) },
    { &IID_IClosable, offsetof( struct file_ras, IClosable_iface ) },
};
static const struct winrt_type file_ras_type =
{
    "Windows.Storage.Streams.FileRandomAccessStream",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, file_ras_destroy, NULL, 0,
    file_ras_faces, ARRAY_SIZE( file_ras_faces ),
};

static inline struct file_ras *impl_from_file_ras( IRandomAccessStream *iface )
{ return CONTAINING_RECORD( iface, struct file_ras, IRandomAccessStream_iface ); }
static inline struct file_ras *impl_from_file_in( IInputStream *iface )
{ return CONTAINING_RECORD( iface, struct file_ras, IInputStream_iface ); }
static inline struct file_ras *impl_from_file_out( IOutputStream *iface )
{ return CONTAINING_RECORD( iface, struct file_ras, IOutputStream_iface ); }
static inline struct file_ras *impl_from_file_close( IClosable *iface )
{ return CONTAINING_RECORD( iface, struct file_ras, IClosable_iface ); }

static HRESULT WINAPI file_ras_QueryInterface( IRandomAccessStream *iface, REFIID iid, void **out )
{
    struct file_ras *impl = impl_from_file_ras( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI file_ras_AddRef( IRandomAccessStream *iface )
{ return winrt_obj_addref( &impl_from_file_ras( iface )->core ); }
static ULONG WINAPI file_ras_Release( IRandomAccessStream *iface )
{ return winrt_obj_release( &impl_from_file_ras( iface )->core ); }
static HRESULT WINAPI file_ras_GetIids( IRandomAccessStream *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI file_ras_GetRuntimeClassName( IRandomAccessStream *iface, HSTRING *n )
{ static const WCHAR cls[] = L"Windows.Storage.Streams.FileRandomAccessStream"; return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n ); }
static HRESULT WINAPI file_ras_GetTrustLevel( IRandomAccessStream *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI file_ras_get_Size( IRandomAccessStream *iface, UINT64 *val )
{
    struct file_ras *impl = impl_from_file_ras( iface );
    LARGE_INTEGER sz;
    if (!val) return E_POINTER;
    if (impl->handle == INVALID_HANDLE_VALUE || !GetFileSizeEx( impl->handle, &sz )) { *val = 0; return S_OK; }
    *val = (UINT64)sz.QuadPart;
    return S_OK;
}
static HRESULT WINAPI file_ras_put_Size( IRandomAccessStream *iface, UINT64 val )
{
    struct file_ras *impl = impl_from_file_ras( iface );
    LARGE_INTEGER cur, target;
    if (impl->handle == INVALID_HANDLE_VALUE) return E_HANDLE;
    cur.QuadPart = 0;
    SetFilePointerEx( impl->handle, cur, &cur, FILE_CURRENT );
    target.QuadPart = (LONGLONG)val;
    SetFilePointerEx( impl->handle, target, NULL, FILE_BEGIN );
    SetEndOfFile( impl->handle );
    SetFilePointerEx( impl->handle, cur, NULL, FILE_BEGIN );
    return S_OK;
}
static HRESULT WINAPI file_ras_GetInputStreamAt( IRandomAccessStream *iface, UINT64 pos, IInputStream **stream )
{
    struct file_ras *impl = impl_from_file_ras( iface );
    LARGE_INTEGER li;
    if (!stream) return E_POINTER;
    li.QuadPart = (LONGLONG)pos;
    if (impl->handle != INVALID_HANDLE_VALUE) SetFilePointerEx( impl->handle, li, NULL, FILE_BEGIN );
    *stream = &impl->IInputStream_iface;
    winrt_obj_addref( &impl->core );
    return S_OK;
}
static HRESULT WINAPI file_ras_GetOutputStreamAt( IRandomAccessStream *iface, UINT64 pos, IOutputStream **stream )
{
    struct file_ras *impl = impl_from_file_ras( iface );
    LARGE_INTEGER li;
    if (!stream) return E_POINTER;
    li.QuadPart = (LONGLONG)pos;
    if (impl->handle != INVALID_HANDLE_VALUE) SetFilePointerEx( impl->handle, li, NULL, FILE_BEGIN );
    *stream = &impl->IOutputStream_iface;
    winrt_obj_addref( &impl->core );
    return S_OK;
}
static HRESULT WINAPI file_ras_get_Position( IRandomAccessStream *iface, UINT64 *val )
{
    struct file_ras *impl = impl_from_file_ras( iface );
    LARGE_INTEGER zero = { .QuadPart = 0 }, cur;
    if (!val) return E_POINTER;
    if (impl->handle == INVALID_HANDLE_VALUE || !SetFilePointerEx( impl->handle, zero, &cur, FILE_CURRENT )) { *val = 0; return S_OK; }
    *val = (UINT64)cur.QuadPart;
    return S_OK;
}
static HRESULT WINAPI file_ras_Seek( IRandomAccessStream *iface, UINT64 pos )
{
    struct file_ras *impl = impl_from_file_ras( iface );
    LARGE_INTEGER li;
    li.QuadPart = (LONGLONG)pos;
    if (impl->handle != INVALID_HANDLE_VALUE) SetFilePointerEx( impl->handle, li, NULL, FILE_BEGIN );
    return S_OK;
}
static HRESULT WINAPI file_ras_CloneStream( IRandomAccessStream *iface, IRandomAccessStream **stream )
{
    if (!stream) return E_POINTER;
    *stream = iface;
    file_ras_AddRef( iface );
    return S_OK;
}
static HRESULT WINAPI file_ras_get_CanRead( IRandomAccessStream *iface, boolean *val ) { if (val) *val = TRUE; return S_OK; }
static HRESULT WINAPI file_ras_get_CanWrite( IRandomAccessStream *iface, boolean *val )
{ if (val) *val = impl_from_file_ras( iface )->writable ? TRUE : FALSE; return S_OK; }

static const struct __x_ABI_CWindows_CStorage_CStreams_CIRandomAccessStreamVtbl file_ras_vtbl =
{
    file_ras_QueryInterface, file_ras_AddRef, file_ras_Release,
    file_ras_GetIids, file_ras_GetRuntimeClassName, file_ras_GetTrustLevel,
    file_ras_get_Size, file_ras_put_Size, file_ras_GetInputStreamAt, file_ras_GetOutputStreamAt,
    file_ras_get_Position, file_ras_Seek, file_ras_CloneStream, file_ras_get_CanRead, file_ras_get_CanWrite,
};

static HRESULT WINAPI file_in_QI( IInputStream *iface, REFIID iid, void **out )
{ return file_ras_QueryInterface( &impl_from_file_in( iface )->IRandomAccessStream_iface, iid, out ); }
static ULONG WINAPI file_in_AddRef( IInputStream *iface ) { return file_ras_AddRef( &impl_from_file_in( iface )->IRandomAccessStream_iface ); }
static ULONG WINAPI file_in_Release( IInputStream *iface ) { return file_ras_Release( &impl_from_file_in( iface )->IRandomAccessStream_iface ); }
static HRESULT WINAPI file_in_GetIids( IInputStream *iface, ULONG *c, IID **i ) { return file_ras_GetIids( &impl_from_file_in( iface )->IRandomAccessStream_iface, c, i ); }
static HRESULT WINAPI file_in_GetRuntimeClassName( IInputStream *iface, HSTRING *n ) { return file_ras_GetRuntimeClassName( &impl_from_file_in( iface )->IRandomAccessStream_iface, n ); }
static HRESULT WINAPI file_in_GetTrustLevel( IInputStream *iface, TrustLevel *l ) { return file_ras_GetTrustLevel( &impl_from_file_in( iface )->IRandomAccessStream_iface, l ); }
static HRESULT WINAPI file_in_ReadAsync( IInputStream *iface, IBuffer *buffer, UINT32 count, InputStreamOptions options,
        __FIAsyncOperationWithProgress_2_Windows__CStorage__CStreams__CIBuffer_UINT32 **operation )
{
    static const GUID IID_IBufferByteAccess_f =
        { 0x905a0fef, 0xbc53, 0x11df, { 0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda } };
    struct file_ras *impl = impl_from_file_in( iface );
    void *ba = NULL;
    DWORD got = 0;
    if (!buffer || !operation) return E_POINTER;
    if (impl->handle != INVALID_HANDLE_VALUE &&
        SUCCEEDED( IUnknown_QueryInterface( (IUnknown *)buffer, &IID_IBufferByteAccess_f, &ba ) ) && ba)
    {
        BYTE *ptr = NULL;
        HRESULT (WINAPI *get_buf)( void *, BYTE ** ) = (void *)((void *const *)(*(void *const **)ba))[3];
        if (SUCCEEDED( get_buf( ba, &ptr ) ) && ptr && count)
            ReadFile( impl->handle, ptr, count, &got, NULL );
        IUnknown_Release( (IUnknown *)ba );
        IBuffer_put_Length( buffer, got );
    }
    return create_fras_op( TRUE, buffer, got, FALSE, FALSE, (void **)operation );
}
static const struct __x_ABI_CWindows_CStorage_CStreams_CIInputStreamVtbl file_in_vtbl =
{
    file_in_QI, file_in_AddRef, file_in_Release,
    file_in_GetIids, file_in_GetRuntimeClassName, file_in_GetTrustLevel,
    file_in_ReadAsync,
};

static HRESULT WINAPI file_out_QI( IOutputStream *iface, REFIID iid, void **out )
{ return file_ras_QueryInterface( &impl_from_file_out( iface )->IRandomAccessStream_iface, iid, out ); }
static ULONG WINAPI file_out_AddRef( IOutputStream *iface ) { return file_ras_AddRef( &impl_from_file_out( iface )->IRandomAccessStream_iface ); }
static ULONG WINAPI file_out_Release( IOutputStream *iface ) { return file_ras_Release( &impl_from_file_out( iface )->IRandomAccessStream_iface ); }
static HRESULT WINAPI file_out_GetIids( IOutputStream *iface, ULONG *c, IID **i ) { return file_ras_GetIids( &impl_from_file_out( iface )->IRandomAccessStream_iface, c, i ); }
static HRESULT WINAPI file_out_GetRuntimeClassName( IOutputStream *iface, HSTRING *n ) { return file_ras_GetRuntimeClassName( &impl_from_file_out( iface )->IRandomAccessStream_iface, n ); }
static HRESULT WINAPI file_out_GetTrustLevel( IOutputStream *iface, TrustLevel *l ) { return file_ras_GetTrustLevel( &impl_from_file_out( iface )->IRandomAccessStream_iface, l ); }
static HRESULT WINAPI file_out_WriteAsync( IOutputStream *iface, IBuffer *buffer,
        __FIAsyncOperationWithProgress_2_UINT32_UINT32 **operation )
{
    static const GUID IID_IBufferByteAccess_f =
        { 0x905a0fef, 0xbc53, 0x11df, { 0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda } };
    struct file_ras *impl = impl_from_file_out( iface );
    void *ba = NULL;
    UINT32 len = 0;
    DWORD written = 0;
    if (!buffer || !operation) return E_POINTER;
    IBuffer_get_Length( buffer, &len );
    if (impl->handle != INVALID_HANDLE_VALUE && len &&
        SUCCEEDED( IUnknown_QueryInterface( (IUnknown *)buffer, &IID_IBufferByteAccess_f, &ba ) ) && ba)
    {
        BYTE *ptr = NULL;
        HRESULT (WINAPI *get_buf)( void *, BYTE ** ) = (void *)((void *const *)(*(void *const **)ba))[3];
        if (SUCCEEDED( get_buf( ba, &ptr ) ) && ptr)
            WriteFile( impl->handle, ptr, len, &written, NULL );
        IUnknown_Release( (IUnknown *)ba );
    }
    return create_fras_op( TRUE, NULL, written, FALSE, FALSE, (void **)operation );
}
static HRESULT WINAPI file_out_FlushAsync( IOutputStream *iface, __FIAsyncOperation_1_boolean **operation )
{
    struct file_ras *impl = impl_from_file_out( iface );
    if (impl->handle != INVALID_HANDLE_VALUE) FlushFileBuffers( impl->handle );
    return create_fras_op( FALSE, NULL, 0, TRUE, TRUE, (void **)operation );
}
static const struct __x_ABI_CWindows_CStorage_CStreams_CIOutputStreamVtbl file_out_vtbl =
{
    file_out_QI, file_out_AddRef, file_out_Release,
    file_out_GetIids, file_out_GetRuntimeClassName, file_out_GetTrustLevel,
    file_out_WriteAsync, file_out_FlushAsync,
};

static HRESULT WINAPI file_close_QI( IClosable *iface, REFIID iid, void **out )
{ return file_ras_QueryInterface( &impl_from_file_close( iface )->IRandomAccessStream_iface, iid, out ); }
static ULONG WINAPI file_close_AddRef( IClosable *iface ) { return file_ras_AddRef( &impl_from_file_close( iface )->IRandomAccessStream_iface ); }
static ULONG WINAPI file_close_Release( IClosable *iface ) { return file_ras_Release( &impl_from_file_close( iface )->IRandomAccessStream_iface ); }
static HRESULT WINAPI file_close_GetIids( IClosable *iface, ULONG *c, IID **i ) { return file_ras_GetIids( &impl_from_file_close( iface )->IRandomAccessStream_iface, c, i ); }
static HRESULT WINAPI file_close_GetRuntimeClassName( IClosable *iface, HSTRING *n ) { return file_ras_GetRuntimeClassName( &impl_from_file_close( iface )->IRandomAccessStream_iface, n ); }
static HRESULT WINAPI file_close_GetTrustLevel( IClosable *iface, TrustLevel *l ) { return file_ras_GetTrustLevel( &impl_from_file_close( iface )->IRandomAccessStream_iface, l ); }
static HRESULT WINAPI file_close_Close( IClosable *iface )
{
    struct file_ras *impl = impl_from_file_close( iface );
    if (impl->handle != INVALID_HANDLE_VALUE)
    {
        CloseHandle( impl->handle );
        impl->handle = INVALID_HANDLE_VALUE;
    }
    return S_OK;
}
static const struct __x_ABI_CWindows_CFoundation_CIClosableVtbl file_close_vtbl =
{
    file_close_QI, file_close_AddRef, file_close_Release,
    file_close_GetIids, file_close_GetRuntimeClassName, file_close_GetTrustLevel,
    file_close_Close,
};

static HRESULT WINAPI storage_file_OpenAsync( IStorageFile *iface, FileAccessMode mode,
        __FIAsyncOperation_1_Windows__CStorage__CStreams__CIRandomAccessStream **operation )
{
    struct storage_file *impl = impl_from_IStorageFile( iface );
    struct file_ras *ras;
    DWORD access = (mode == FileAccessMode_ReadWrite) ? (GENERIC_READ | GENERIC_WRITE) : GENERIC_READ;
    HANDLE h;
    HRESULT hr;

    TRACE( "iface %p, path %s, mode %d\n", iface, debugstr_w( impl->path ), mode );
    if (!operation) return E_POINTER;
    h = CreateFileW( impl->path, access, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                     (mode == FileAccessMode_ReadWrite) ? OPEN_ALWAYS : OPEN_EXISTING,
                     FILE_ATTRIBUTE_NORMAL, NULL );
    if (h == INVALID_HANDLE_VALUE) return HRESULT_FROM_WIN32( GetLastError() );
    if (!(ras = calloc( 1, sizeof(*ras) ))) { CloseHandle( h ); return E_OUTOFMEMORY; }
    ras->IRandomAccessStream_iface.lpVtbl = &file_ras_vtbl;
    ras->IInputStream_iface.lpVtbl = &file_in_vtbl;
    ras->IOutputStream_iface.lpVtbl = &file_out_vtbl;
    ras->IClosable_iface.lpVtbl = &file_close_vtbl;
    winrt_obj_init_flat( &ras->core, &file_ras_type, &ras->IRandomAccessStream_iface );
    ras->core.tracker_face = applicationdata_tracker_face;
    ras->handle = h;
    ras->writable = (mode == FileAccessMode_ReadWrite);
    lstrcpynW( ras->path, impl->path, ARRAY_SIZE(ras->path) );
    hr = create_fras_op( FALSE, &ras->IRandomAccessStream_iface, 0, FALSE, FALSE, (void **)operation );
    file_ras_Release( &ras->IRandomAccessStream_iface );
    return hr;
}
static HRESULT WINAPI storage_file_OpenTransactedWriteAsync( IStorageFile *iface,
        __FIAsyncOperation_1_Windows__CStorage__CStorageStreamTransaction **operation )
{
    FIXME( "stub!\n" );
    return E_NOTIMPL;
}
static HRESULT WINAPI storage_file_CopyOverloadDefaultNameAndOptions( IStorageFile *iface, IStorageFolder *folder, IAsyncOperation_StorageFile **op )
{ FIXME( "stub!\n" ); return E_NOTIMPL; }
static HRESULT WINAPI storage_file_CopyOverloadDefaultOptions( IStorageFile *iface, IStorageFolder *folder, HSTRING name, IAsyncOperation_StorageFile **op )
{ FIXME( "stub!\n" ); return E_NOTIMPL; }
static HRESULT WINAPI storage_file_CopyOverload( IStorageFile *iface, IStorageFolder *folder, HSTRING name, NameCollisionOption opt, IAsyncOperation_StorageFile **op )
{ FIXME( "stub!\n" ); return E_NOTIMPL; }
static HRESULT WINAPI storage_file_CopyAndReplaceAsync( IStorageFile *iface, IStorageFile *file, IAsyncAction **op )
{ FIXME( "stub!\n" ); return E_NOTIMPL; }
static HRESULT WINAPI storage_file_MoveOverloadDefaultNameAndOptions( IStorageFile *iface, IStorageFolder *folder, IAsyncAction **op )
{ FIXME( "stub!\n" ); return E_NOTIMPL; }
static HRESULT WINAPI storage_file_MoveOverloadDefaultOptions( IStorageFile *iface, IStorageFolder *folder, HSTRING name, IAsyncAction **op )
{ FIXME( "stub!\n" ); return E_NOTIMPL; }
static HRESULT WINAPI storage_file_MoveOverload( IStorageFile *iface, IStorageFolder *folder, HSTRING name, NameCollisionOption opt, IAsyncAction **op )
{ FIXME( "stub!\n" ); return E_NOTIMPL; }
static HRESULT WINAPI storage_file_MoveAndReplaceAsync( IStorageFile *iface, IStorageFile *file, IAsyncAction **op )
{ FIXME( "stub!\n" ); return E_NOTIMPL; }

static const struct IStorageFileVtbl storage_file_vtbl =
{
    storage_file_QueryInterface,
    storage_file_AddRef,
    storage_file_Release,
    storage_file_GetIids,
    storage_file_GetRuntimeClassName,
    storage_file_GetTrustLevel,
    storage_file_get_FileType,
    storage_file_get_ContentType,
    storage_file_OpenAsync,
    storage_file_OpenTransactedWriteAsync,
    storage_file_CopyOverloadDefaultNameAndOptions,
    storage_file_CopyOverloadDefaultOptions,
    storage_file_CopyOverload,
    storage_file_CopyAndReplaceAsync,
    storage_file_MoveOverloadDefaultNameAndOptions,
    storage_file_MoveOverloadDefaultOptions,
    storage_file_MoveOverload,
    storage_file_MoveAndReplaceAsync,
};

static HRESULT WINAPI file_item_QueryInterface( IStorageItem *iface, REFIID iid, void **out )
{
    return storage_file_QueryInterface( &file_impl_from_IStorageItem( iface )->IStorageFile_iface, iid, out );
}
static ULONG WINAPI file_item_AddRef( IStorageItem *iface )
{
    return storage_file_AddRef( &file_impl_from_IStorageItem( iface )->IStorageFile_iface );
}
static ULONG WINAPI file_item_Release( IStorageItem *iface )
{
    return storage_file_Release( &file_impl_from_IStorageItem( iface )->IStorageFile_iface );
}
static HRESULT WINAPI file_item_GetIids( IStorageItem *iface, ULONG *count, IID **iids )
{
    return storage_file_GetIids( &file_impl_from_IStorageItem( iface )->IStorageFile_iface, count, iids );
}
static HRESULT WINAPI file_item_GetRuntimeClassName( IStorageItem *iface, HSTRING *name )
{
    return storage_file_GetRuntimeClassName( &file_impl_from_IStorageItem( iface )->IStorageFile_iface, name );
}
static HRESULT WINAPI file_item_GetTrustLevel( IStorageItem *iface, TrustLevel *level )
{
    return storage_file_GetTrustLevel( &file_impl_from_IStorageItem( iface )->IStorageFile_iface, level );
}
static HRESULT WINAPI file_item_Rename1( IStorageItem *iface, HSTRING name, IAsyncAction **op ) { FIXME( "stub\n" ); return E_NOTIMPL; }
static HRESULT WINAPI file_item_Rename2( IStorageItem *iface, HSTRING name, NameCollisionOption c, IAsyncAction **op ) { FIXME( "stub\n" ); return E_NOTIMPL; }
static HRESULT WINAPI file_item_Delete1( IStorageItem *iface, IAsyncAction **op )
{
    struct storage_file *impl = file_impl_from_IStorageItem( iface );
    TRACE( "iface %p, path %s\n", iface, debugstr_w( impl->path ) );
    DeleteFileW( impl->path );
    return create_fras_action_op( (void **)op );
}
static HRESULT WINAPI file_item_Delete2( IStorageItem *iface, StorageDeleteOption opt, IAsyncAction **op )
{
    return file_item_Delete1( iface, op );
}
static HRESULT WINAPI file_item_GetBasicProps( IStorageItem *iface, IAsyncOperation_BasicProperties **op ) { FIXME( "stub\n" ); return E_NOTIMPL; }
static HRESULT WINAPI file_item_get_Name( IStorageItem *iface, HSTRING *value )
{
    struct storage_file *impl = file_impl_from_IStorageItem( iface );
    const WCHAR *slash = wcsrchr( impl->path, '\\' );
    const WCHAR *name = slash ? slash + 1 : impl->path;
    return WindowsCreateString( name, wcslen(name), value );
}
static HRESULT WINAPI file_item_get_Path( IStorageItem *iface, HSTRING *value )
{
    struct storage_file *impl = file_impl_from_IStorageItem( iface );
    return WindowsCreateString( impl->path, wcslen(impl->path), value );
}
static HRESULT WINAPI file_item_get_Attributes( IStorageItem *iface, FileAttributes *value )
{
    if (value) *value = FileAttributes_Normal;
    return S_OK;
}
static HRESULT WINAPI file_item_get_DateCreated( IStorageItem *iface, DateTime *value )
{
    if (value) value->UniversalTime = 0;
    return S_OK;
}
static HRESULT WINAPI file_item_IsOfType( IStorageItem *iface, StorageItemTypes type, boolean *value )
{
    if (value) *value = (type == StorageItemTypes_File);
    return S_OK;
}

static const struct IStorageItemVtbl file_item_vtbl =
{
    file_item_QueryInterface,
    file_item_AddRef,
    file_item_Release,
    file_item_GetIids,
    file_item_GetRuntimeClassName,
    file_item_GetTrustLevel,
    file_item_Rename1,
    file_item_Rename2,
    file_item_Delete1,
    file_item_Delete2,
    file_item_GetBasicProps,
    file_item_get_Name,
    file_item_get_Path,
    file_item_get_Attributes,
    file_item_get_DateCreated,
    file_item_IsOfType,
};

static const struct winrt_type file_async_op_type;

struct file_async_op
{
    IAsyncOperation_StorageFile IAsyncOperation_iface;
    IAsyncInfo IAsyncInfo_iface;
    struct winrt_obj core;
    IStorageFile *result;
};

static void WINAPI file_async_op_destroy( struct winrt_obj *obj )
{
    struct file_async_op *impl = CONTAINING_RECORD( obj, struct file_async_op, core );

    if (impl->result) IStorageFile_Release( impl->result );
    free( impl );
}

static const struct winrt_flat_face_entry file_async_op_faces[] =
{
    { &IID_asyncop_storagefile_local, offsetof( struct file_async_op, IAsyncOperation_iface ) },
    { &IID_IAsyncInfo, offsetof( struct file_async_op, IAsyncInfo_iface ) },
};
static const struct winrt_type file_async_op_type =
{
    "Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFile>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, file_async_op_destroy, NULL, 0,
    file_async_op_faces, ARRAY_SIZE( file_async_op_faces ),
};

static inline struct file_async_op *impl_from_file_op( IAsyncOperation_StorageFile *iface )
{
    return CONTAINING_RECORD( iface, struct file_async_op, IAsyncOperation_iface );
}
static inline struct file_async_op *impl_from_file_info( IAsyncInfo *iface )
{
    return CONTAINING_RECORD( iface, struct file_async_op, IAsyncInfo_iface );
}
static HRESULT WINAPI file_op_QueryInterface( IAsyncOperation_StorageFile *iface, REFIID iid, void **out )
{
    struct file_async_op *impl = impl_from_file_op( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI file_op_AddRef( IAsyncOperation_StorageFile *iface )
{ return winrt_obj_addref( &impl_from_file_op( iface )->core ); }
static ULONG WINAPI file_op_Release( IAsyncOperation_StorageFile *iface )
{ return winrt_obj_release( &impl_from_file_op( iface )->core ); }
static HRESULT WINAPI file_op_GetIids( IAsyncOperation_StorageFile *iface, ULONG *count, IID **iids )
{ if (!count || !iids) return E_POINTER; *count = 0; *iids = NULL; return S_OK; }
static HRESULT WINAPI file_op_GetRuntimeClassName( IAsyncOperation_StorageFile *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFile>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}
static HRESULT WINAPI file_op_GetTrustLevel( IAsyncOperation_StorageFile *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }
static HRESULT WINAPI file_op_put_Completed( IAsyncOperation_StorageFile *iface,
        __FIAsyncOperationCompletedHandler_1_Windows__CStorage__CStorageFile *handler )
{ if (handler) handler->lpVtbl->Invoke( handler, iface, Completed ); return S_OK; }
static HRESULT WINAPI file_op_get_Completed( IAsyncOperation_StorageFile *iface,
        __FIAsyncOperationCompletedHandler_1_Windows__CStorage__CStorageFile **handler )
{ if (handler) *handler = NULL; return S_OK; }
static HRESULT WINAPI file_op_GetResults( IAsyncOperation_StorageFile *iface, IStorageFile **results )
{
    struct file_async_op *impl = impl_from_file_op( iface );
    if (!results) return E_POINTER;
    *results = impl->result;
    if (*results) IStorageFile_AddRef( *results );
    return S_OK;
}
static const struct __FIAsyncOperation_1_Windows__CStorage__CStorageFileVtbl file_op_vtbl =
{
    file_op_QueryInterface, file_op_AddRef, file_op_Release,
    file_op_GetIids, file_op_GetRuntimeClassName, file_op_GetTrustLevel,
    file_op_put_Completed, file_op_get_Completed, file_op_GetResults,
};

static HRESULT WINAPI file_info_QueryInterface( IAsyncInfo *iface, REFIID iid, void **out )
{ return file_op_QueryInterface( &impl_from_file_info( iface )->IAsyncOperation_iface, iid, out ); }
static ULONG WINAPI file_info_AddRef( IAsyncInfo *iface ) { return file_op_AddRef( &impl_from_file_info( iface )->IAsyncOperation_iface ); }
static ULONG WINAPI file_info_Release( IAsyncInfo *iface ) { return file_op_Release( &impl_from_file_info( iface )->IAsyncOperation_iface ); }
static HRESULT WINAPI file_info_GetIids( IAsyncInfo *iface, ULONG *count, IID **iids )
{ if (!count || !iids) return E_POINTER; *count = 0; *iids = NULL; return S_OK; }
static HRESULT WINAPI file_info_GetRuntimeClassName( IAsyncInfo *iface, HSTRING *name )
{ static const WCHAR cls[] = L"Windows.Foundation.IAsyncInfo"; return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name ); }
static HRESULT WINAPI file_info_GetTrustLevel( IAsyncInfo *iface, TrustLevel *level ) { if (level) *level = BaseTrust; return S_OK; }
static HRESULT WINAPI file_info_get_Id( IAsyncInfo *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI file_info_get_Status( IAsyncInfo *iface, AsyncStatus *status ) { if (status) *status = Completed; return S_OK; }
static HRESULT WINAPI file_info_get_ErrorCode( IAsyncInfo *iface, HRESULT *err ) { if (err) *err = S_OK; return S_OK; }
static HRESULT WINAPI file_info_Cancel( IAsyncInfo *iface ) { return S_OK; }
static HRESULT WINAPI file_info_Close( IAsyncInfo *iface ) { return S_OK; }
static const struct IAsyncInfoVtbl file_info_vtbl =
{
    file_info_QueryInterface, file_info_AddRef, file_info_Release,
    file_info_GetIids, file_info_GetRuntimeClassName, file_info_GetTrustLevel,
    file_info_get_Id, file_info_get_Status, file_info_get_ErrorCode, file_info_Cancel, file_info_Close,
};

static HRESULT file_op_create( const WCHAR *full_path, BOOL create_file, IAsyncOperation_StorageFile **out )
{
    struct storage_file *sf;
    struct file_async_op *op;
    if (!out) return E_POINTER;
    if (create_file)
    {
        HANDLE h = CreateFileW( full_path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
        if (h == INVALID_HANDLE_VALUE) return HRESULT_FROM_WIN32( GetLastError() );
        CloseHandle( h );
    }
    else if (GetFileAttributesW( full_path ) == INVALID_FILE_ATTRIBUTES)
        return HRESULT_FROM_WIN32( ERROR_FILE_NOT_FOUND );
    if (!(sf = calloc( 1, sizeof(*sf) ))) return E_OUTOFMEMORY;
    sf->IStorageFile_iface.lpVtbl = &storage_file_vtbl;
    sf->IStorageItem_iface.lpVtbl = &file_item_vtbl;
    winrt_obj_init_flat( &sf->core, &storage_file_type, &sf->IStorageFile_iface );
    sf->core.tracker_face = applicationdata_tracker_face;
    lstrcpynW( sf->path, full_path, ARRAY_SIZE(sf->path) );
    if (!(op = calloc( 1, sizeof(*op) ))) { free( sf ); return E_OUTOFMEMORY; }
    op->IAsyncOperation_iface.lpVtbl = &file_op_vtbl;
    op->IAsyncInfo_iface.lpVtbl = &file_info_vtbl;
    winrt_obj_init_flat( &op->core, &file_async_op_type, &op->IAsyncOperation_iface );
    op->core.tracker_face = applicationdata_tracker_face;
    op->result = &sf->IStorageFile_iface;
    *out = &op->IAsyncOperation_iface;
    return S_OK;
}

static HRESULT WINAPI storage_folder_CreateFileAsync( IStorageFolder *iface, HSTRING name, CreationCollisionOption collision, IAsyncOperation_StorageFile **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    const WCHAR *fname = WindowsGetStringRawBuffer( name, NULL );
    WCHAR full[MAX_PATH];
    TRACE( "iface %p, name %s, collision %d\n", iface, debugstr_hstring( name ), collision );
    if (!operation) return E_POINTER;
    if (!fname || !fname[0]) return E_INVALIDARG;
    lstrcpynW( full, impl->path, ARRAY_SIZE(full) );
    if (lstrlenW( full ) + 1 + lstrlenW( fname ) + 1 >= ARRAY_SIZE(full)) return E_INVALIDARG;
    lstrcatW( full, L"\\" );
    lstrcatW( full, fname );
    return file_op_create( full, TRUE, operation );
}
static HRESULT WINAPI storage_folder_CreateFileAsyncOverloadDefaultOptions( IStorageFolder *iface, HSTRING name, IAsyncOperation_StorageFile **operation )
{
    return storage_folder_CreateFileAsync( iface, name, CreationCollisionOption_FailIfExists, operation );
}
static HRESULT WINAPI storage_folder_CreateFolderAsync( IStorageFolder *iface, HSTRING name, CreationCollisionOption collision, IAsyncOperation_StorageFolder **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    const WCHAR *sub_name = WindowsGetStringRawBuffer( name, NULL );
    WCHAR full[MAX_PATH];
    IStorageFolder *sub = NULL;
    HRESULT hr;

    TRACE( "iface %p, name %s, collision %d\n", iface, debugstr_hstring( name ), collision );
    if (!operation) return E_POINTER;
    if (!sub_name || !sub_name[0]) return E_INVALIDARG;
    lstrcpynW( full, impl->path, ARRAY_SIZE(full) );
    if (lstrlenW( full ) + 1 + lstrlenW( sub_name ) + 1 >= ARRAY_SIZE(full)) return E_INVALIDARG;
    lstrcatW( full, L"\\" );
    lstrcatW( full, sub_name );
    hr = storage_folder_create( full, &sub );
    if (FAILED( hr )) return hr;
    hr = folder_op_create( sub, operation );
    IStorageFolder_Release( sub );
    return hr;
}
static HRESULT WINAPI storage_folder_CreateFolderAsyncOverloadDefaultOptions( IStorageFolder *iface, HSTRING name, IAsyncOperation_StorageFolder **operation )
{
    return storage_folder_CreateFolderAsync( iface, name, CreationCollisionOption_FailIfExists, operation );
}
static HRESULT WINAPI storage_folder_GetFileAsync( IStorageFolder *iface, HSTRING name, IAsyncOperation_StorageFile **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    const WCHAR *fname = WindowsGetStringRawBuffer( name, NULL );
    WCHAR full[MAX_PATH];
    TRACE( "iface %p, name %s\n", iface, debugstr_hstring( name ) );
    if (!operation) return E_POINTER;
    if (!fname || !fname[0]) return E_INVALIDARG;
    lstrcpynW( full, impl->path, ARRAY_SIZE(full) );
    if (lstrlenW( full ) + 1 + lstrlenW( fname ) + 1 >= ARRAY_SIZE(full)) return E_INVALIDARG;
    lstrcatW( full, L"\\" );
    lstrcatW( full, fname );
    return file_op_create( full, FALSE, operation );
}
static HRESULT WINAPI storage_folder_GetFolderAsync( IStorageFolder *iface, HSTRING name, IAsyncOperation_StorageFolder **operation )
{
    return storage_folder_CreateFolderAsync( iface, name, CreationCollisionOption_OpenIfExists, operation );
}
static HRESULT WINAPI storage_folder_GetItemAsync( IStorageFolder *iface, HSTRING name, IAsyncOperation_IStorageItem **operation )
{ FIXME( "stub\n" ); return E_NOTIMPL; }
static const struct winrt_type file_vec_view_type;

struct file_vec_view
{
    IVectorView_StorageFile IVectorView_iface;
    const void *const *vtbl_iterable;
    struct winrt_obj core;
    IStorageFile **items;
    UINT32 count;
};

static void WINAPI file_vec_view_destroy( struct winrt_obj *obj )
{
    struct file_vec_view *impl = CONTAINING_RECORD( obj, struct file_vec_view, core );
    UINT32 i;

    for (i = 0; i < impl->count; i++) IStorageFile_Release( impl->items[i] );
    free( impl->items );
    free( impl );
}

static const struct winrt_flat_face_entry file_vec_view_faces[] =
{
    { &IID_IVectorView_StorageFile, offsetof( struct file_vec_view, IVectorView_iface ) },
    { &IID_iterable_storagefile_local, offsetof( struct file_vec_view, vtbl_iterable ) },
};
static const struct winrt_type file_vec_view_type =
{
    "Windows.Foundation.Collections.IVectorView`1<Windows.Storage.StorageFile>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, file_vec_view_destroy, NULL, 0,
    file_vec_view_faces, ARRAY_SIZE( file_vec_view_faces ),
};

static inline struct file_vec_view *impl_from_file_vec( IVectorView_StorageFile *iface )
{ return CONTAINING_RECORD( iface, struct file_vec_view, IVectorView_iface ); }
static inline struct file_vec_view *impl_from_file_iter( void *iface )
{ return CONTAINING_RECORD( iface, struct file_vec_view, vtbl_iterable ); }

static HRESULT WINAPI file_vec_QueryInterface( IVectorView_StorageFile *iface, REFIID iid, void **out )
{
    struct file_vec_view *impl = impl_from_file_vec( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI file_vec_AddRef( IVectorView_StorageFile *iface )
{ return winrt_obj_addref( &impl_from_file_vec( iface )->core ); }
static ULONG WINAPI file_vec_Release( IVectorView_StorageFile *iface )
{ return winrt_obj_release( &impl_from_file_vec( iface )->core ); }
static HRESULT WINAPI file_vec_GetIids( IVectorView_StorageFile *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI file_vec_GetRuntimeClassName( IVectorView_StorageFile *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.Collections.IVectorView`1<Windows.Storage.StorageFile>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI file_vec_GetTrustLevel( IVectorView_StorageFile *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI file_vec_GetAt( IVectorView_StorageFile *iface, UINT32 idx, IStorageFile **value )
{
    struct file_vec_view *impl = impl_from_file_vec( iface );
    if (!value) return E_POINTER;
    if (idx >= impl->count) { *value = NULL; return E_BOUNDS; }
    *value = impl->items[idx];
    IStorageFile_AddRef( *value );
    return S_OK;
}
static HRESULT WINAPI file_vec_get_Size( IVectorView_StorageFile *iface, UINT32 *size )
{
    if (!size) return E_POINTER;
    *size = impl_from_file_vec( iface )->count;
    return S_OK;
}
static HRESULT WINAPI file_vec_IndexOf( IVectorView_StorageFile *iface, IStorageFile *val, UINT32 *idx, boolean *found )
{
    if (idx) *idx = 0;
    if (found) *found = FALSE;
    return S_OK;
}
static HRESULT WINAPI file_vec_GetMany( IVectorView_StorageFile *iface, UINT32 start, UINT32 cap, IStorageFile **items, UINT32 *actual )
{
    struct file_vec_view *impl = impl_from_file_vec( iface );
    UINT32 n = 0;
    if (actual) *actual = 0;
    if (!items) return E_POINTER;
    while (n < cap && start + n < impl->count)
    {
        items[n] = impl->items[start + n];
        IStorageFile_AddRef( items[n] );
        n++;
    }
    if (actual) *actual = n;
    return S_OK;
}
static const struct __FIVectorView_1_Windows__CStorage__CStorageFileVtbl file_vec_vtbl =
{
    file_vec_QueryInterface, file_vec_AddRef, file_vec_Release,
    file_vec_GetIids, file_vec_GetRuntimeClassName, file_vec_GetTrustLevel,
    file_vec_GetAt, file_vec_get_Size, file_vec_IndexOf, file_vec_GetMany,
};

static const struct winrt_type file_vec_iterator_type;

struct file_vec_iterator
{
    const void *const *vtbl;
    struct winrt_obj core;
    struct file_vec_view *vec;
    UINT32 idx;
};

static void WINAPI file_vec_iterator_destroy( struct winrt_obj *obj )
{
    struct file_vec_iterator *it = CONTAINING_RECORD( obj, struct file_vec_iterator, core );

    if (it->vec) file_vec_Release( &it->vec->IVectorView_iface );
    free( it );
}

static const struct winrt_flat_face_entry file_vec_iterator_faces[] =
{
    { &IID_iterator_storagefile_real, offsetof( struct file_vec_iterator, vtbl ) },
};
static const struct winrt_type file_vec_iterator_type =
{
    "Windows.Foundation.Collections.IIterator`1<Windows.Storage.StorageFile>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, file_vec_iterator_destroy, NULL, 0,
    file_vec_iterator_faces, ARRAY_SIZE( file_vec_iterator_faces ),
};

static HRESULT WINAPI fvit_QI( void *iface, REFIID iid, void **out )
{
    struct file_vec_iterator *it = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &it->core, iface, iid, out );
}
static ULONG WINAPI fvit_AddRef( void *iface ) { return winrt_obj_addref( &((struct file_vec_iterator *)iface)->core ); }
static ULONG WINAPI fvit_Release( void *iface ) { return winrt_obj_release( &((struct file_vec_iterator *)iface)->core ); }
static HRESULT WINAPI fvit_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI fvit_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.Collections.IIterator`1<Windows.Storage.StorageFile>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI fvit_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI fvit_get_Current( void *iface, IStorageFile **val )
{
    struct file_vec_iterator *it = iface;
    if (!val) return E_POINTER;
    if (it->idx >= it->vec->count) { *val = NULL; return E_BOUNDS; }
    *val = it->vec->items[it->idx];
    IStorageFile_AddRef( *val );
    return S_OK;
}
static HRESULT WINAPI fvit_get_HasCurrent( void *iface, boolean *has )
{
    struct file_vec_iterator *it = iface;
    if (has) *has = (it->idx < it->vec->count) ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI fvit_MoveNext( void *iface, boolean *has )
{
    struct file_vec_iterator *it = iface;
    if (it->idx < it->vec->count) it->idx++;
    if (has) *has = (it->idx < it->vec->count) ? TRUE : FALSE;
    return S_OK;
}
static const void *const fvit_vtbl[] =
{
    fvit_QI, fvit_AddRef, fvit_Release,
    fvit_GetIids, fvit_GetRuntimeClassName, fvit_GetTrustLevel,
    fvit_get_Current, fvit_get_HasCurrent, fvit_MoveNext,
};

static HRESULT WINAPI file_iter_QI( void *iface, REFIID iid, void **out )
{ return file_vec_QueryInterface( &impl_from_file_iter( iface )->IVectorView_iface, iid, out ); }
static ULONG WINAPI file_iter_AddRef( void *iface ) { return file_vec_AddRef( &impl_from_file_iter( iface )->IVectorView_iface ); }
static ULONG WINAPI file_iter_Release( void *iface ) { return file_vec_Release( &impl_from_file_iter( iface )->IVectorView_iface ); }
static HRESULT WINAPI file_iter_First( void *iface, void **out )
{
    struct file_vec_view *vec = impl_from_file_iter( iface );
    struct file_vec_iterator *it;
    if (!out) return E_POINTER;
    if (!(it = calloc( 1, sizeof(*it) ))) return E_OUTOFMEMORY;
    it->vtbl = fvit_vtbl;
    winrt_obj_init_flat( &it->core, &file_vec_iterator_type, &it->vtbl );
    it->core.tracker_face = applicationdata_tracker_face;
    it->vec = vec;
    file_vec_AddRef( &vec->IVectorView_iface );
    *out = it;
    return S_OK;
}
static const void *const file_iter_vtbl[] =
{
    file_iter_QI, file_iter_AddRef, file_iter_Release,
    file_vec_GetIids, file_vec_GetRuntimeClassName, file_vec_GetTrustLevel,
    file_iter_First,
};

static HRESULT WINAPI storage_folder_GetFilesAsyncOverloadDefaultOptionsStartAndCount( IStorageFolder *iface, IAsyncOperation_IVectorView_StorageFile **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    struct file_vec_view *vec;
    WCHAR pattern[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE hfind;
    HRESULT hr;

    TRACE( "iface %p, path %s\n", iface, debugstr_w( impl->path ) );
    if (!operation) return E_POINTER;
    if (!(vec = calloc( 1, sizeof(*vec) ))) return E_OUTOFMEMORY;
    vec->IVectorView_iface.lpVtbl = &file_vec_vtbl;
    vec->vtbl_iterable = file_iter_vtbl;
    winrt_obj_init_flat( &vec->core, &file_vec_view_type, &vec->IVectorView_iface );
    vec->core.tracker_face = applicationdata_tracker_face;

    lstrcpynW( pattern, impl->path, ARRAY_SIZE(pattern) );
    if (lstrlenW( pattern ) + 3 < ARRAY_SIZE(pattern))
    {
        lstrcatW( pattern, L"\\*" );
        hfind = FindFirstFileW( pattern, &fd );
        if (hfind != INVALID_HANDLE_VALUE)
        {
            do
            {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                {
                    struct storage_file *sf = calloc( 1, sizeof(*sf) );
                    IStorageFile **ni;
                    if (!sf) continue;
                    sf->IStorageFile_iface.lpVtbl = &storage_file_vtbl;
                    sf->IStorageItem_iface.lpVtbl = &file_item_vtbl;
                    winrt_obj_init_flat( &sf->core, &storage_file_type, &sf->IStorageFile_iface );
                    sf->core.tracker_face = applicationdata_tracker_face;
                    lstrcpynW( sf->path, impl->path, ARRAY_SIZE(sf->path) );
                    if (lstrlenW( sf->path ) + 1 + lstrlenW( fd.cFileName ) + 1 < ARRAY_SIZE(sf->path))
                    {
                        lstrcatW( sf->path, L"\\" );
                        lstrcatW( sf->path, fd.cFileName );
                    }
                    ni = realloc( vec->items, (vec->count + 1) * sizeof(*ni) );
                    if (ni) { vec->items = ni; vec->items[vec->count++] = &sf->IStorageFile_iface; }
                    else free( sf );
                }
            } while (FindNextFileW( hfind, &fd ));
            FindClose( hfind );
        }
    }

    hr = create_fras_op( FALSE, &vec->IVectorView_iface, 0, FALSE, FALSE, (void **)operation );
    file_vec_Release( &vec->IVectorView_iface );
    return hr;
}
static HRESULT WINAPI storage_folder_GetFoldersAsyncOverloadDefaultOptionsStartAndCount( IStorageFolder *iface, IAsyncOperation_IVectorView_StorageFolder **operation )
{ FIXME( "stub\n" ); return E_NOTIMPL; }
static HRESULT WINAPI storage_folder_GetItemsAsyncOverloadDefaultStartAndCount( IStorageFolder *iface, IAsyncOperation_IVectorView_IStorageItem **operation )
{ FIXME( "stub\n" ); return E_NOTIMPL; }

static const struct IStorageFolderVtbl storage_folder_vtbl =
{
    storage_folder_QueryInterface,
    storage_folder_AddRef,
    storage_folder_Release,
    storage_folder_GetIids,
    storage_folder_GetRuntimeClassName,
    storage_folder_GetTrustLevel,
    storage_folder_CreateFileAsyncOverloadDefaultOptions,
    storage_folder_CreateFileAsync,
    storage_folder_CreateFolderAsyncOverloadDefaultOptions,
    storage_folder_CreateFolderAsync,
    storage_folder_GetFileAsync,
    storage_folder_GetFolderAsync,
    storage_folder_GetItemAsync,
    storage_folder_GetFilesAsyncOverloadDefaultOptionsStartAndCount,
    storage_folder_GetFoldersAsyncOverloadDefaultOptionsStartAndCount,
    storage_folder_GetItemsAsyncOverloadDefaultStartAndCount,
};

/* IStorageItem2 (WinAppSDK layout: GetParentAsync, IsEqual, GetAttributesAsync)
 * and IStorageFolder2 (TryGetItemAsync) faces: the LocalFolder RCW projection
 * (StorageFolder CCW) casts to both; without them CoreCLR's vtable generator
 * throws MissingMethodException 0x80131506 in
 * TryGetOrCreateObjectForComInstanceInternal. Forwarding mirrors
 * dlls/windows.storage/storage.c storage_item2_folder_vtbl. */
static HRESULT WINAPI storage_item2_QueryInterface( IStorageItem2 *iface, REFIID iid, void **out )
{
    struct storage_folder *impl = impl_from_IStorageItem2( iface );
    return IStorageFolder_QueryInterface( &impl->IStorageFolder_iface, iid, out );
}
static ULONG WINAPI storage_item2_AddRef( IStorageItem2 *iface )
{
    struct storage_folder *impl = impl_from_IStorageItem2( iface );
    return IStorageFolder_AddRef( &impl->IStorageFolder_iface );
}
static ULONG WINAPI storage_item2_Release( IStorageItem2 *iface )
{
    struct storage_folder *impl = impl_from_IStorageItem2( iface );
    return IStorageFolder_Release( &impl->IStorageFolder_iface );
}
static HRESULT WINAPI storage_item2_GetIids( IStorageItem2 *iface, ULONG *count, IID **iids )
{
    struct storage_folder *impl = impl_from_IStorageItem2( iface );
    return IStorageFolder_GetIids( &impl->IStorageFolder_iface, count, iids );
}
static HRESULT WINAPI storage_item2_GetRuntimeClassName( IStorageItem2 *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.Storage.StorageFolder", 29, name ); }
static HRESULT WINAPI storage_item2_GetTrustLevel( IStorageItem2 *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }
static HRESULT WINAPI storage_item2_GetParentAsync( IStorageItem2 *iface, IAsyncOperation_IStorageItem **result )
{ FIXME( "stub\n" ); return E_NOTIMPL; }
static HRESULT WINAPI storage_item2_IsEqual( IStorageItem2 *iface, IStorageItem *item, boolean *result )
{
    struct storage_folder *impl = impl_from_IStorageItem2( iface );
    HSTRING str = NULL;
    if (!result) return E_POINTER;
    *result = FALSE;
    if (!item) return S_OK;
    if (SUCCEEDED( IStorageItem_get_Path( item, &str ) ) && str)
    {
        const WCHAR *p = WindowsGetStringRawBuffer( str, NULL );
        if (p && !wcsicmp( p, impl->path )) *result = TRUE;
        WindowsDeleteString( str );
    }
    return S_OK;
}
static HRESULT WINAPI storage_item2_GetAttributesAsync( IStorageItem2 *iface, IAsyncOperation_FileAttributes **result )
{ FIXME( "stub\n" ); return E_NOTIMPL; }
static const struct IStorageItem2Vtbl storage_item2_vtbl =
{
    storage_item2_QueryInterface,
    storage_item2_AddRef,
    storage_item2_Release,
    storage_item2_GetIids,
    storage_item2_GetRuntimeClassName,
    storage_item2_GetTrustLevel,
    storage_item2_GetParentAsync,
    storage_item2_IsEqual,
    storage_item2_GetAttributesAsync,
};

static HRESULT WINAPI storage_folder2_QueryInterface( IStorageFolder2 *iface, REFIID iid, void **out )
{
    struct storage_folder *impl = impl_from_IStorageFolder2( iface );
    return IStorageFolder_QueryInterface( &impl->IStorageFolder_iface, iid, out );
}
static ULONG WINAPI storage_folder2_AddRef( IStorageFolder2 *iface )
{
    struct storage_folder *impl = impl_from_IStorageFolder2( iface );
    return IStorageFolder_AddRef( &impl->IStorageFolder_iface );
}
static ULONG WINAPI storage_folder2_Release( IStorageFolder2 *iface )
{
    struct storage_folder *impl = impl_from_IStorageFolder2( iface );
    return IStorageFolder_Release( &impl->IStorageFolder_iface );
}
static HRESULT WINAPI storage_folder2_GetIids( IStorageFolder2 *iface, ULONG *count, IID **iids )
{
    struct storage_folder *impl = impl_from_IStorageFolder2( iface );
    return IStorageFolder_GetIids( &impl->IStorageFolder_iface, count, iids );
}
static HRESULT WINAPI storage_folder2_GetRuntimeClassName( IStorageFolder2 *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.Storage.StorageFolder", 29, name ); }
static HRESULT WINAPI storage_folder2_GetTrustLevel( IStorageFolder2 *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }
static HRESULT WINAPI storage_folder2_TryGetItemAsync( IStorageFolder2 *iface, HSTRING name,
                                                       IAsyncOperation_IStorageItem **result )
{
    struct storage_folder *impl = impl_from_IStorageFolder2( iface );
    const WCHAR *item_name = WindowsGetStringRawBuffer( name, NULL );
    WCHAR full[MAX_PATH];
    DWORD attrs;
    IStorageItem *item = NULL;
    HRESULT hr;

    TRACE( "iface %p, name %s, result %p\n", iface, debugstr_hstring( name ), result );
    if (!result) return E_POINTER;
    if (!item_name || !item_name[0]) return create_fras_op( FALSE, NULL, 0, FALSE, FALSE, (void **)result );
    lstrcpynW( full, impl->path, ARRAY_SIZE(full) );
    if (lstrlenW( full ) + 1 + lstrlenW( item_name ) + 1 >= ARRAY_SIZE(full))
        return create_fras_op( FALSE, NULL, 0, FALSE, FALSE, (void **)result );
    lstrcatW( full, L"\\" );
    lstrcatW( full, item_name );
    attrs = GetFileAttributesW( full );
    if (attrs != INVALID_FILE_ATTRIBUTES)
    {
        if (attrs & FILE_ATTRIBUTE_DIRECTORY)
        {
            IStorageFolder *sf = NULL;
            if (SUCCEEDED( storage_folder_create( full, &sf ) ) && sf)
            {
                IStorageFolder_QueryInterface( sf, &IID_IStorageItem, (void **)&item );
                IStorageFolder_Release( sf );
            }
        }
        else
        {
            struct storage_file *sf = calloc( 1, sizeof(*sf) );
            if (sf)
            {
                sf->IStorageFile_iface.lpVtbl = &storage_file_vtbl;
                sf->IStorageItem_iface.lpVtbl = &file_item_vtbl;
                winrt_obj_init_flat( &sf->core, &storage_file_type, &sf->IStorageFile_iface );
                sf->core.tracker_face = applicationdata_tracker_face;
                lstrcpynW( sf->path, full, ARRAY_SIZE(sf->path) );
                item = &sf->IStorageItem_iface;
            }
        }
    }
    hr = create_fras_op( FALSE, item, 0, FALSE, FALSE, (void **)result );
    if (item) IStorageItem_Release( item );
    return hr;
}
static const struct IStorageFolder2Vtbl storage_folder2_vtbl =
{
    storage_folder2_QueryInterface,
    storage_folder2_AddRef,
    storage_folder2_Release,
    storage_folder2_GetIids,
    storage_folder2_GetRuntimeClassName,
    storage_folder2_GetTrustLevel,
    storage_folder2_TryGetItemAsync,
};

static HRESULT WINAPI storage_item_QueryInterface( IStorageItem *iface, REFIID iid, void **out )
{
    struct storage_folder *impl = impl_from_IStorageItem( iface );
    return IStorageFolder_QueryInterface( &impl->IStorageFolder_iface, iid, out );
}
static ULONG WINAPI storage_item_AddRef( IStorageItem *iface )
{
    struct storage_folder *impl = impl_from_IStorageItem( iface );
    return IStorageFolder_AddRef( &impl->IStorageFolder_iface );
}
static ULONG WINAPI storage_item_Release( IStorageItem *iface )
{
    struct storage_folder *impl = impl_from_IStorageItem( iface );
    return IStorageFolder_Release( &impl->IStorageFolder_iface );
}
static HRESULT WINAPI storage_item_GetIids( IStorageItem *iface, ULONG *count, IID **iids )
{ FIXME( "stub\n" ); return E_NOTIMPL; }
static HRESULT WINAPI storage_item_GetRuntimeClassName( IStorageItem *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.Storage.StorageFolder", 29, name ); }
static HRESULT WINAPI storage_item_GetTrustLevel( IStorageItem *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }

static HRESULT WINAPI storage_item_RenameAsyncOverloadDefaultOptions( IStorageItem *iface, HSTRING name, IAsyncAction **action )
{ FIXME( "stub\n" ); return E_NOTIMPL; }
static HRESULT WINAPI storage_item_RenameAsync( IStorageItem *iface, HSTRING name, NameCollisionOption collision, IAsyncAction **action )
{ FIXME( "stub\n" ); return E_NOTIMPL; }
static HRESULT sva_create( IAsyncAction **operation )
{
    struct set_version_action *act;
    if (!operation) return E_POINTER;
    if (!(act = calloc( 1, sizeof(*act) ))) return E_OUTOFMEMORY;
    act->IAsyncAction_iface.lpVtbl = &sva_vtbl;
    act->IAsyncInfo_iface.lpVtbl = &sva_info_vtbl;
    winrt_obj_init_flat( &act->core, &set_version_action_type, &act->IAsyncAction_iface );
    *operation = &act->IAsyncAction_iface;
    return S_OK;
}

static HRESULT WINAPI storage_item_DeleteAsyncOverloadDefaultOptions( IStorageItem *iface, IAsyncAction **action )
{
    TRACE( "iface %p, action %p.\n", iface, action );
    return sva_create( action );
}
static HRESULT WINAPI storage_item_DeleteAsync( IStorageItem *iface, StorageDeleteOption option, IAsyncAction **action )
{
    TRACE( "iface %p, option %d, action %p.\n", iface, option, action );
    return sva_create( action );
}
static HRESULT WINAPI storage_item_GetBasicPropertiesAsync( IStorageItem *iface, IAsyncOperation_BasicProperties **operation )
{ FIXME( "stub\n" ); return E_NOTIMPL; }
static HRESULT WINAPI storage_item_get_Name( IStorageItem *iface, HSTRING *value )
{ return WindowsCreateString( L"LocalState", 10, value ); }
static HRESULT WINAPI storage_item_get_Path( IStorageItem *iface, HSTRING *value )
{
    struct storage_folder *impl = impl_from_IStorageItem( iface );
    return WindowsCreateString( impl->path, wcslen(impl->path), value );
}
static HRESULT WINAPI storage_item_get_Attributes( IStorageItem *iface, FileAttributes *value )
{ if (value) *value = FileAttributes_Directory; return S_OK; }
static HRESULT WINAPI storage_item_get_DateCreated( IStorageItem *iface, DateTime *value )
{ FIXME( "stub\n" ); return E_NOTIMPL; }
static HRESULT WINAPI storage_item_IsOfType( IStorageItem *iface, StorageItemTypes type, boolean *value )
{ if (value) *value = (type == StorageItemTypes_Folder); return S_OK; }

static const struct IStorageItemVtbl storage_item_vtbl =
{
    storage_item_QueryInterface,
    storage_item_AddRef,
    storage_item_Release,
    storage_item_GetIids,
    storage_item_GetRuntimeClassName,
    storage_item_GetTrustLevel,
    storage_item_RenameAsyncOverloadDefaultOptions,
    storage_item_RenameAsync,
    storage_item_DeleteAsyncOverloadDefaultOptions,
    storage_item_DeleteAsync,
    storage_item_GetBasicPropertiesAsync,
    storage_item_get_Name,
    storage_item_get_Path,
    storage_item_get_Attributes,
    storage_item_get_DateCreated,
    storage_item_IsOfType,
};

static HRESULT storage_folder_create( const WCHAR *path, IStorageFolder **out )
{
    struct storage_folder *impl;
    WCHAR *p;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IStorageFolder_iface.lpVtbl = &storage_folder_vtbl;
    impl->IStorageItem_iface.lpVtbl = &storage_item_vtbl;
    impl->IStorageItem2_iface.lpVtbl = &storage_item2_vtbl;
    impl->IStorageFolder2_iface.lpVtbl = &storage_folder2_vtbl;
    impl->IApplicationDataContainerMethods_iface.lpVtbl = &storage_folder_methods_vtbl;
    winrt_obj_init_flat( &impl->core, &storage_folder_type, &impl->IStorageFolder_iface );
    impl->core.tracker_face = applicationdata_tracker_face;
    lstrcpynW( impl->path, path, ARRAY_SIZE(impl->path) );
    for (p = impl->path + 3; *p; p++)
    {
        if (*p == '\\')
        {
            *p = 0;
            CreateDirectoryW( impl->path, NULL );
            *p = '\\';
        }
    }
    CreateDirectoryW( impl->path, NULL );
    *out = &impl->IStorageFolder_iface;
    return S_OK;
}

/* Per-package state folders: %LOCALAPPDATA%\<pkg>\{LocalState,RoamingState,
 * TempState,LocalCache}, created on demand. */
static HRESULT appdata_folder_create( const WCHAR *subdir, IStorageFolder **value )
{
    WCHAR path[MAX_PATH], name[MAX_PATH];

    get_package_name( name, ARRAY_SIZE(name) );
    TRACE( "appdata_folder_create subdir %s pkg %s\n", debugstr_w(subdir), debugstr_w(name) );
    if (!GetEnvironmentVariableW( L"LOCALAPPDATA", path, ARRAY_SIZE(path) ))
    {
        if (!GetEnvironmentVariableW( L"USERPROFILE", path, ARRAY_SIZE(path) ))
            return E_FAIL;
        lstrcatW( path, L"\\AppData\\Local" );
    }
    lstrcatW( path, L"\\Packages\\" );
    lstrcatW( path, name );
    lstrcatW( path, L"\\" );
    lstrcatW( path, subdir );
    return storage_folder_create( path, value );
}

static HRESULT WINAPI application_data_get_LocalFolder( IApplicationData *iface, IStorageFolder **value )
{
    if (!value) return E_POINTER;
    return appdata_folder_create( L"LocalState", value );
}

static HRESULT WINAPI application_data_get_RoamingFolder( IApplicationData *iface, IStorageFolder **value )
{
    if (!value) return E_POINTER;
    return appdata_folder_create( L"RoamingState", value );
}

static HRESULT WINAPI application_data_get_TemporaryFolder( IApplicationData *iface, IStorageFolder **value )
{
    if (!value) return E_POINTER;
    return appdata_folder_create( L"TempState", value );
}

static HRESULT WINAPI application_data_add_DataChanged( IApplicationData *iface, ITypedEventHandler_ApplicationData_IInspectable *handler,
                                                        EventRegistrationToken *token )
{
    struct application_data *impl = impl_from_IApplicationData( iface );
    struct data_changed_entry *entry;

    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );

    if (!token) return E_POINTER;
    if (!(entry = calloc( 1, sizeof(*entry) ))) return E_OUTOFMEMORY;
    entry->handler = handler;
    ITypedEventHandler_ApplicationData_IInspectable_AddRef( handler );
    entry->token.value = (UINT64)(ULONG)InterlockedIncrement( &impl->next_data_changed_token );
    entry->next = impl->handlers;
    impl->handlers = entry;
    *token = entry->token;
    return S_OK;
}

static HRESULT WINAPI application_data_remove_DataChanged( IApplicationData *iface, EventRegistrationToken token )
{
    struct application_data *impl = impl_from_IApplicationData( iface );
    struct data_changed_entry **link = &impl->handlers;

    TRACE( "iface %p, token %#I64x.\n", iface, token.value );

    while (*link)
    {
        struct data_changed_entry *entry = *link;
        if (entry->token.value == token.value)
        {
            *link = entry->next;
            ITypedEventHandler_ApplicationData_IInspectable_Release( entry->handler );
            free( entry );
            return S_OK;
        }
        link = &entry->next;
    }
    return S_OK; /* unknown token: remove is idempotent, matching Windows */
}

static HRESULT WINAPI application_data_SignalDataChanged( IApplicationData *iface )
{
    struct application_data *impl = impl_from_IApplicationData( iface );

    TRACE( "iface %p.\n", iface );
    application_data_fire_data_changed( impl );
    return S_OK;
}

static HRESULT WINAPI application_data_get_RoamingStorageQuota( IApplicationData *iface, UINT64 *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static const struct IApplicationDataVtbl application_data_vtbl =
{
    application_data_QueryInterface,
    application_data_AddRef,
    application_data_Release,
    /* IInspectable methods */
    application_data_GetIids,
    application_data_GetRuntimeClassName,
    application_data_GetTrustLevel,
    /* IApplicationData methods */
    application_data_get_Version,
    application_data_SetVersionAsync,
    application_data_ClearAllAsync,
    application_data_ClearAsync,
    application_data_get_LocalSettings,
    application_data_get_RoamingSettings,
    application_data_get_LocalFolder,
    application_data_get_RoamingFolder,
    application_data_get_TemporaryFolder,
    application_data_add_DataChanged,
    application_data_remove_DataChanged,
    application_data_SignalDataChanged,
    application_data_get_RoamingStorageQuota,
};

static HRESULT WINAPI application_data2_QueryInterface( IApplicationData2 *iface, REFIID iid, void **out )
{
    struct application_data *impl = impl_from_IApplicationData2( iface );
    return IApplicationData_QueryInterface( &impl->IApplicationData_iface, iid, out );
}
static ULONG WINAPI application_data2_AddRef( IApplicationData2 *iface )
{
    struct application_data *impl = impl_from_IApplicationData2( iface );
    return IApplicationData_AddRef( &impl->IApplicationData_iface );
}
static ULONG WINAPI application_data2_Release( IApplicationData2 *iface )
{
    struct application_data *impl = impl_from_IApplicationData2( iface );
    return IApplicationData_Release( &impl->IApplicationData_iface );
}
static HRESULT WINAPI application_data2_GetIids( IApplicationData2 *iface, ULONG *iid_count, IID **iids )
{
    struct application_data *impl = impl_from_IApplicationData2( iface );
    return application_data_GetIids( &impl->IApplicationData_iface, iid_count, iids );
}
static HRESULT WINAPI application_data2_GetRuntimeClassName( IApplicationData2 *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.Storage.ApplicationData", 31, class_name );
}
static HRESULT WINAPI application_data2_GetTrustLevel( IApplicationData2 *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust; return S_OK;
}
static HRESULT WINAPI application_data2_get_LocalCacheFolder( IApplicationData2 *iface, IStorageFolder **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return appdata_folder_create( L"LocalCache", value );
}

static const struct IApplicationData2Vtbl application_data2_vtbl =
{
    application_data2_QueryInterface,
    application_data2_AddRef,
    application_data2_Release,
    /* IInspectable methods */
    application_data2_GetIids,
    application_data2_GetRuntimeClassName,
    application_data2_GetTrustLevel,
    /* IApplicationData2 methods */
    application_data2_get_LocalCacheFolder,
};

static HRESULT WINAPI application_data3_QueryInterface( IApplicationData3 *iface, REFIID iid, void **out )
{
    return application_data_QueryInterface( &impl_from_IApplicationData3( iface )->IApplicationData_iface, iid, out );
}
static ULONG WINAPI application_data3_AddRef( IApplicationData3 *iface )
{
    return application_data_AddRef( &impl_from_IApplicationData3( iface )->IApplicationData_iface );
}
static ULONG WINAPI application_data3_Release( IApplicationData3 *iface )
{
    return application_data_Release( &impl_from_IApplicationData3( iface )->IApplicationData_iface );
}
static HRESULT WINAPI application_data3_GetIids( IApplicationData3 *iface, ULONG *count, IID **iids )
{
    return application_data_GetIids( &impl_from_IApplicationData3( iface )->IApplicationData_iface, count, iids );
}
static HRESULT WINAPI application_data3_GetRuntimeClassName( IApplicationData3 *iface, HSTRING *name )
{
    return application_data_GetRuntimeClassName( &impl_from_IApplicationData3( iface )->IApplicationData_iface, name );
}
static HRESULT WINAPI application_data3_GetTrustLevel( IApplicationData3 *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust; return S_OK;
}
static HRESULT WINAPI application_data3_GetPublisherCacheFolder( IApplicationData3 *iface, HSTRING folder_name, IStorageFolder **value )
{
    const WCHAR *sub = WindowsGetStringRawBuffer( folder_name, NULL );
    WCHAR rel[MAX_PATH];

    TRACE( "iface %p, folder_name %s, value %p\n", iface, debugstr_w(sub), value );
    if (!value) return E_POINTER;
    if (sub && sub[0])
        swprintf( rel, ARRAY_SIZE(rel), L"PublisherCache\\%s", sub );
    else
        lstrcpyW( rel, L"PublisherCache" );
    return appdata_folder_create( rel, value );
}
static HRESULT WINAPI application_data3_ClearPublisherCacheFolderAsync( IApplicationData3 *iface, HSTRING folder_name, IAsyncAction **operation )
{
    FIXME( "iface %p, folder_name %s, operation %p stub!\n", iface, debugstr_hstring(folder_name), operation );
    return E_NOTIMPL;
}
static HRESULT WINAPI application_data3_get_SharedLocalFolder( IApplicationData3 *iface, IStorageFolder **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    return appdata_folder_create( L"SharedLocal", value );
}

static const struct IApplicationData3Vtbl application_data3_vtbl =
{
    application_data3_QueryInterface,
    application_data3_AddRef,
    application_data3_Release,
    /* IInspectable methods */
    application_data3_GetIids,
    application_data3_GetRuntimeClassName,
    application_data3_GetTrustLevel,
    /* IApplicationData3 methods */
    application_data3_GetPublisherCacheFolder,
    application_data3_ClearPublisherCacheFolderAsync,
    application_data3_get_SharedLocalFolder,
};

DEFINE_IINSPECTABLE( application_data_statics, IApplicationDataStatics, struct application_data_statics, IActivationFactory_iface )

/* IApplicationData.Current is a process-wide singleton on Windows: the CLR RCW
 * cache is keyed by ABI pointer, and per-call fresh objects hand the shader a
 * new identity per decode (one ComVirtualMethodData composite + heap chunk
 * each), so the Current chain re-fetches on every property hop. Create-on-ask
 * once, AddRef per call; never freed. */
static struct application_data *application_data_current( void )
{
    static struct application_data *singleton;
    struct application_data *impl;

    if (!singleton)
    {
        if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
        impl->IApplicationData_iface.lpVtbl = &application_data_vtbl;
        impl->IApplicationData2_iface.lpVtbl = &application_data2_vtbl;
        impl->IApplicationData3_iface.lpVtbl = &application_data3_vtbl;
        impl->IApplicationDataMethods_iface.lpVtbl = &application_data_methods_vtbl;
        impl->IApplicationDataGetForApplication_iface.lpVtbl = &application_data_getforapp_vtbl;
        winrt_obj_init_flat( &impl->core, &application_data_type, &impl->IApplicationData_iface );
        impl->core.tracker_face = applicationdata_tracker_face;
        if (InterlockedCompareExchangePointer( (void **)&singleton, impl, NULL )) free( impl );
    }
    impl = singleton;
    return impl;
}

static HRESULT WINAPI application_data_statics_get_Current( IApplicationDataStatics *iface, IApplicationData **value )
{
    struct application_data *impl;

    TRACE( "iface %p, value %p\n", iface, value );

    if (!value) return E_INVALIDARG;
    if (!(impl = application_data_current() )) return E_OUTOFMEMORY;

    *value = &impl->IApplicationData_iface;
    IApplicationData_AddRef( *value );
    TRACE( "returning singleton IApplicationData %p.\n", *value );
    return S_OK;
}

static const struct IApplicationDataStaticsVtbl application_data_statics_vtbl =
{
    application_data_statics_QueryInterface,
    application_data_statics_AddRef,
    application_data_statics_Release,
    /* IInspectable methods */
    application_data_statics_GetIids,
    application_data_statics_GetRuntimeClassName,
    application_data_statics_GetTrustLevel,
    /* IApplicationDataStatics methods */
    application_data_statics_get_Current,
};

static struct application_data_statics application_data_statics =
{
    .IActivationFactory_iface = {&factory_vtbl},
    .IApplicationDataStatics_iface = {&application_data_statics_vtbl},
};

IActivationFactory *application_data_factory = &application_data_statics.IActivationFactory_iface;

void applicationdata_object_init( void )
{
    winrt_obj_init_flat( &application_data_statics.core, &application_data_statics_type,
                         &application_data_statics.IActivationFactory_iface );
    application_data_statics.core.tracker_face = application_data_factory_tracker_face;
    winrt_obj_init_flat( &empty_map_view.core, &empty_map_view_type, &empty_map_view.vtbl );
}

/* Probe 4/5 wrappers: log iid + result on every QI (bounded, see
 * qi_log_record); IApplicationDataGetForApplication face, see the IID
 * comment - for the in-app activation the requested app instance is self,
 * so GetForApp returns the same application_data object. */
static HRESULT WINAPI application_data_QueryInterface( IApplicationData *iface, REFIID iid, void **out )
{
    HRESULT hr;
    application_data_preseed();
    hr = application_data_qi_impl( iface, iid, out );
    qi_log_record( iid, hr, "appdata" );
    return hr;
}

static HRESULT WINAPI container_QueryInterface( IApplicationDataContainer *iface, REFIID iid, void **out )
{
    HRESULT hr = container_qi_impl( iface, iid, out );
    qi_log_record( iid, hr, "container" );
    return hr;
}

/* Arm-3 probe 9/11 (s240/s249): pre-populate the pinned heap-head composite
 * blocks ahead of any QI cascade. CoreCLR builds one composite per provider
 * object in heap-head order; each build consumes the pair array its provider
 * GetIids returns and faults on the slot-7 fetch of a not-yet-written field.
 * Seed every provider block up front, at 64-byte stride:
 *   +0x00 factory:   {factory, IActivationFactory},{statics, IApplicationDataStatics},{tracker, IReferenceTracker}
 *   +0x40 appdata:   the 5-pair application_data_GetIids array
 *   +0x80 container: the 2-pair container_GetIids array
 * (propertyset's block lands at +0xc0, seeded by wintypes heap_prewarm.)
 * Runs at DllGetActivationFactory entry, ahead of the (NULL,NULL) count
 * probe, so no composite build ever reads an unseeded block. */
void application_data_preseed( void )
{
    static BOOL done;
    void **base = (void **)0x6fff00000000;
    MEMORY_BASIC_INFORMATION mbi;

    if (done) return;
    done = TRUE;
    if (VirtualQuery( (void *)base, &mbi, sizeof(mbi) ) != sizeof(mbi) ||
        mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_READONLY)))
    {
        /* Page not mapped yet (fresh process, heap-head never grown): commit
         * one page here. The CoreRT composite builder reads the pinned blocks
         * unconditionally; with the page absent its first read faults
         * (0x6fff00000048, rip inside the provider dll) and the app converts
         * the AV to the SharedLibrary 0x1007 failfast. Committing keeps the
         * seeded pairs readable; a later allocator reserve at the same base
         * reuses the committed allocation. */
        if (!VirtualAlloc( (void *)base, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE ))
        {
            TRACE( "preseed: commit of %p failed\n", base );
            return;
        }
        TRACE( "preseed: committed heap-head page %p\n", base );
    }
    base[0] = (void **)&factory_vtbl;
    base[1] = (void *)&IID_IActivationFactory;
    base[2] = (void **)&application_data_statics_vtbl;
    base[3] = (void *)&IID_IApplicationDataStatics;
    base[4] = (void **)&appdata_tracker_vtbl;
    base[5] = (void *)&IID_IReferenceTracker_wine;
    base[8] = (void **)&application_data_vtbl;
    base[9] = (void *)&IID_IApplicationData;
    base[10] = (void **)&application_data2_vtbl;
    base[11] = (void *)&IID_IApplicationData2;
    base[12] = (void **)&application_data_methods_vtbl;
    base[13] = (void *)&IID_IApplicationDataMethods;
    base[24] = (void **)&container_vtbl;
    base[25] = (void *)&IID_IApplicationDataContainer;
    /* propertyset (values) provider block at +0xc0: seeded by wintypes
     * heap_prewarm via propertyset_pair_array_seed (same-DLL symbols; the
     * cross-DLL import was not worth a spec export). */
    /* LocalFolder provider block at +0x100 (4th composite in heap-head
     * order after factory/appdata/container/propertyset): the StorageFolder
     * RCW build consumes this pair array; unseeded, the shader's slot fetch
     * threw MissingMethodException 0x80131506 in
     * TryGetOrCreateObjectForComInstanceInternal (sad-record ctor wall). */
    base[32] = (void **)&storage_folder_vtbl;
    base[33] = (void *)&IID_IStorageFolder;
    base[34] = (void **)&storage_item_vtbl;
    base[35] = (void *)&IID_IStorageItem;
    base[36] = (void **)&storage_item2_vtbl;
    base[37] = (void *)&IID_IStorageItem2;
    base[38] = (void **)&storage_folder2_vtbl;
    base[39] = (void *)&IID_IStorageFolder2;
}

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    HRESULT hr;
    application_data_preseed();
    hr = factory_qi_impl( iface, iid, out );
    qi_log_record( iid, hr, "factory" );
    return hr;
}

static inline struct application_data *impl_from_IApplicationDataGetForApplication(
        struct IApplicationDataGetForApplication *iface )
{
    return CONTAINING_RECORD( iface, struct application_data, IApplicationDataGetForApplication_iface );
}

static HRESULT WINAPI application_data_getforapp_QueryInterface(
        struct IApplicationDataGetForApplication *iface, REFIID iid, void **out )
{
    struct application_data *impl = impl_from_IApplicationDataGetForApplication( iface );
    return IApplicationData_QueryInterface( &impl->IApplicationData_iface, iid, out );
}

static ULONG WINAPI application_data_getforapp_AddRef( struct IApplicationDataGetForApplication *iface )
{
    struct application_data *impl = impl_from_IApplicationDataGetForApplication( iface );
    return IApplicationData_AddRef( &impl->IApplicationData_iface );
}

static ULONG WINAPI application_data_getforapp_Release( struct IApplicationDataGetForApplication *iface )
{
    struct application_data *impl = impl_from_IApplicationDataGetForApplication( iface );
    return IApplicationData_Release( &impl->IApplicationData_iface );
}

static HRESULT WINAPI application_data_getforapp_GetIids(
        struct IApplicationDataGetForApplication *iface, ULONG *count, IID **iids )
{
    struct application_data *impl = impl_from_IApplicationDataGetForApplication( iface );
    return application_data_GetIids( &impl->IApplicationData_iface, count, iids );
}

static HRESULT WINAPI application_data_getforapp_GetRuntimeClassName(
        struct IApplicationDataGetForApplication *iface, HSTRING *name )
{
    struct application_data *impl = impl_from_IApplicationDataGetForApplication( iface );
    return application_data_GetRuntimeClassName( &impl->IApplicationData_iface, name );
}

static HRESULT WINAPI application_data_getforapp_GetTrustLevel(
        struct IApplicationDataGetForApplication *iface, TrustLevel *level )
{
    struct application_data *impl = impl_from_IApplicationDataGetForApplication( iface );
    return application_data_GetTrustLevel( &impl->IApplicationData_iface, level );
}

static HRESULT WINAPI application_data_getforapp_GetForApp(
        struct IApplicationDataGetForApplication *iface, HSTRING app_name, IApplicationData **value )
{
    struct application_data *impl = impl_from_IApplicationDataGetForApplication( iface );

    TRACE( "iface %p, app_name %s, value %p.\n", iface, debugstr_hstring( app_name ), value );

    if (!value) return E_POINTER;
    *value = &impl->IApplicationData_iface;
    IApplicationData_AddRef( *value );
    return S_OK;
}

static const struct IApplicationDataGetForApplicationVtbl application_data_getforapp_vtbl =
{
    application_data_getforapp_QueryInterface,
    application_data_getforapp_AddRef,
    application_data_getforapp_Release,
    /* IInspectable methods */
    application_data_getforapp_GetIids,
    application_data_getforapp_GetRuntimeClassName,
    application_data_getforapp_GetTrustLevel,
    /* IApplicationDataGetForApplication methods */
    application_data_getforapp_GetForApp,
};
