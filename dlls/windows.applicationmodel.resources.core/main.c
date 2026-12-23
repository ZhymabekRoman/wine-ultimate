/*
 * WinRT Windows.ApplicationModel.Resources.Core (PRM/MRT) implementation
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

/*
 * Surface required by .NET Native MRT (Calculator: mrt100_app/SharedLibrary
 * ResourceManager.Current -> RoGetActivationFactory(ResourceContext) x8 ->
 * unhandled exception -> FailFast c0000602).
 *
 * Interface IIDs and vtable slot ordering are taken from the official
 * Windows.WinRT metadata (19041 generation).  IResourceContextStatics2
 * {41f752ef-12af-41b9-ab36-b1eb4b512460} was confirmed live: its GUID is
 * embedded in Calculator's failfast stack (qword 41b912af41f752ef).
 *
 * Values come from the app's own resources.pri via the minimal reader in
 * pri.c (name index + value blob scan; documented stub tier when the
 * qualifier-aware res_map2 index tables are not parsed - see pri.h).
 *
 * Windows.System.MemoryManager is co-hosted as a no-op activation stub
 * (Removes the one-shot "Failed to find library" warning on Calculator).
 */

#include <stdarg.h>
#include <ctype.h>
#define COBJMACROS
#include "windef.h"
#include "winbase.h"
#include "winstring.h"
#include "winnls.h"
#include "winreg.h"
#include "initguid.h"
#include "activation.h"
#include "resources_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(resources);

static const struct winrt_type res_manager_type;
static const struct winrt_type res_loader_type;
static const struct winrt_type rm_factory_type;
static const struct winrt_type rl_factory_type;
static const struct winrt_type simple_factory_type;
static const struct winrt_type memory_manager_type;
static const struct winrt_type mm_app_report_type;
static const struct winrt_type mm_factory_type;

/* IIDs from Windows.WinRT metadata (19041). Factory IIDs are the standard
 * {00000035-*}. Named/Factory interfaces predate 19041 metadata; marked
 * (unverified). */
const GUID IID_IResourceContext_g          = {0x2fa22f4b, 0x707e, 0x4b27, {0xad, 0x0d, 0xd0, 0xd8, 0xcd, 0x46, 0x8f, 0xd2}};
const GUID IID_IResourceContextStatics_g   = {0x98be9d6c, 0x6338, 0x4b31, {0x99, 0xdf, 0xb2, 0xb4, 0x42, 0xf1, 0x71, 0x49}};
const GUID IID_IResourceContextStatics2_g  = {0x41f752ef, 0x12af, 0x41b9, {0xab, 0x36, 0xb1, 0xeb, 0x4b, 0x51, 0x24, 0x60}};
const GUID IID_IResourceContextStatics3_g  = {0x20cf492c, 0xaf0f, 0x450b, {0x9d, 0xa6, 0x10, 0x6d, 0xd0, 0xc2, 0x9a, 0x39}};
const GUID IID_IResourceContextStatics4_g  = {0x22eb9ccd, 0xfb31, 0x4bfa, {0xb8, 0x6b, 0xdf, 0x9d, 0x9d, 0x7b, 0xdc, 0x39}};
const GUID IID_IResourceManager_g          = {0xf744d97b, 0x9988, 0x44fb, {0xab, 0xd6, 0x53, 0x78, 0x84, 0x4c, 0xfa, 0x8b}};
const GUID IID_IResourceManager2_g         = {0x9d66fe6c, 0xa4d7, 0x4c23, {0x9e, 0x85, 0x67, 0x5f, 0x30, 0x4c, 0x25, 0x2d}};
const GUID IID_IResourceManagerStatics_g   = {0x1cc0fdfc, 0x69ee, 0x4e43, {0x99, 0x01, 0x47, 0xf1, 0x26, 0x87, 0xba, 0xf7}};
const GUID IID_IResourceManagerFactory_g   = {0xd6acf18f, 0x458a, 0x535b, {0xa5, 0xc4, 0xac, 0x2d, 0xc4, 0xe4, 0x90, 0x99}}; /* WinAppSDK MRM (unverified name, GUID from Microsoft.ui.xaml.dll 2.7.2.0 ModernResourceProvider::Create) */
const GUID IID_IResourceMap_g              = {0x72284824, 0xdb8c, 0x42f8, {0xb0, 0x8c, 0x53, 0xff, 0x35, 0x7d, 0xad, 0x82}};
const GUID IID_IResourceMap2_g             = {0xd4a52cd1, 0xc6a5, 0x4824, {0x94, 0x53, 0xcc, 0x86, 0x18, 0x5b, 0x6f, 0xd4}}; /* (unverified) */
const GUID IID_IResourceContext2_g         = {0xb6d312f1, 0xbc62, 0x4208, {0xb8, 0xa1, 0xb8, 0x42, 0xc0, 0xc4, 0xbb, 0x54}}; /* (unverified) */
const GUID IID_IResourceCandidate_g        = {0xaf5207d9, 0xc433, 0x4764, {0xb3, 0xfd, 0x8f, 0xa6, 0xbf, 0xbc, 0xba, 0xdc}};
const GUID IID_IResourceCandidate2_g       = {0x69e5b468, 0xf6fc, 0x4013, {0xaa, 0xa2, 0xd5, 0x3f, 0x17, 0x57, 0xd3, 0xb5}};
const GUID IID_IResourceCandidate3_g       = {0x08ae97f8, 0x517a, 0x4674, {0x95, 0x8c, 0x4a, 0x3c, 0x7c, 0xd2, 0xcc, 0x6b}};
const GUID IID_INamedResource_g            = {0x1c98c219, 0x0b13, 0x4240, {0x89, 0xa5, 0xd4, 0x95, 0xdc, 0x18, 0x9a, 0x00}};
const GUID IID_IMapView_String_NamedRes_g  = {0x4825d6c4, 0x835a, 0x5da1, {0x9b, 0xdd, 0x12, 0xe9, 0x7e, 0x16, 0xfb, 0x7a}};
const GUID IID_IIterable_KVP_String_NR_g   = {0xbf16482e, 0x80ed, 0x51f0, {0xb9, 0xc9, 0x3a, 0x80, 0x4e, 0x2d, 0x64, 0x03}};
const GUID IID_IIterator_KVP_String_NR_g   = {0x46ad4d3d, 0x8a84, 0x5d07, {0xbc, 0xa8, 0x58, 0xd2, 0x8a, 0xb0, 0x2f, 0xf9}};
const GUID IID_IKVP_String_NamedRes_g      = {0xbd4b0143, 0x3a22, 0x5ee2, {0x92, 0xed, 0x7b, 0xc3, 0xc1, 0x29, 0xe5, 0x2b}};
const GUID IID_IResourceLoader_g           = {0x59ed1f35, 0x0942, 0x4b61, {0x9a, 0xef, 0x20, 0xd8, 0x94, 0x8f, 0x46, 0x28}}; /* (unverified) */
const GUID IID_IResourceLoader2_g          = {0xe29bbb9e, 0xbb14, 0x47d2, {0x9a, 0x2e, 0xf1, 0xa7, 0x4a, 0x58, 0x38, 0x7f}}; /* (unverified, 8.1 metadata) */
const GUID IID_IResourceQualifier_g        = {0x785da5b2, 0x4afd, 0x4376, {0xa8, 0x88, 0xc5, 0xf9, 0xa6, 0xb7, 0xa0, 0x5c}};
const GUID IID_IActivationFactory_g_       = {0x00000035, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
const GUID IID_IReferenceTrackerManager_g  = {0x3cf184b4, 0x7ccb, 0x4dda, {0x84, 0x55, 0x7e, 0x6c, 0xe9, 0x9a, 0x32, 0x98}};
const GUID IID_IResourceContextNamed_g     = {0x12f5efaf, 0x45fb, 0x4669, {0x93, 0x5c, 0x3f, 0x38, 0xa9, 0x0d, 0xab, 0x26}}; /* (unverified, 8.1 metadata) */
const GUID IID_IStringable_g               = {0x96369f54, 0x8eb6, 0x48f0, {0xab, 0xce, 0xc1, 0xb2, 0x11, 0xe6, 0x27, 0xc3}};
const GUID IID_INotifyCollectionChanged_g  = {0x350ffb1a, 0xdf08, 0x56fd, {0x98, 0xd1, 0x37, 0x4d, 0x77, 0x72, 0x34, 0x9f}};
const GUID IID_INotifyPropertyChanged_g    = {0xe8a31095, 0x6789, 0x587b, {0xb8, 0xe5, 0xcc, 0x7a, 0x1b, 0xdd, 0x8e, 0x37}};
const GUID IID_IMemoryManagerStatics_g     = {0x6eee351f, 0x6d62, 0x423f, {0x94, 0x79, 0xb0, 0x1f, 0x9c, 0x9f, 0x76, 0x69}};
const GUID IID_IMemoryManagerStatics_Real  = {0x5c6c279c, 0xd7ca, 0x4779, {0x91, 0x88, 0x40, 0x57, 0x21, 0x9c, 0xe6, 0x4c}};
const GUID IID_IMemoryManagerStatics2_g    = {0x13dc79ba, 0x55e3, 0x5951, {0xa1, 0xb8, 0xdd, 0x0a, 0xbd, 0xd3, 0x01, 0x60}};
const GUID IID_IMemoryManagerStatics3_g    = {0xecb7a292, 0xfd03, 0x5492, {0xb4, 0xd8, 0xd9, 0xd5, 0x17, 0xd7, 0x9e, 0x5c}}; /* (unverified) */
const GUID IID_IMemoryAppReport_g          = {0x267f7f6a, 0x5743, 0x4acf, {0xb2, 0x04, 0xe5, 0xc4, 0xd0, 0x86, 0x4a, 0x0a}}; /* (unverified) */
const GUID IID_IMemoryAppEntry_g           = {0x0a5bd48c, 0x7a98, 0x4db9, {0x9f, 0xca, 0x03, 0x40, 0x6c, 0xdf, 0x3c, 0xbf}}; /* (unverified) */

/* ResourceManager */
struct res_manager
{
    const void *vt_rm;
    const void *vt_rm2;
    const void *vt_wasdk_rm;
    struct ref_tracker rt;
    struct winrt_obj core;
};
static inline struct res_manager *rm_from( void *iface ) { return (struct res_manager *)iface; }
static inline struct res_manager *rm2_from( void *iface ) { return (struct res_manager *)((BYTE *)iface - sizeof(void *)); }
static inline struct res_manager *wasdk_rm_from( void *iface ) { return CONTAINING_RECORD( iface, struct res_manager, vt_wasdk_rm ); }

/* ResourceLoader: the app-facing facade over a resource map / PRI file. */
struct res_loader
{
    const void *vt_loader;
    const void *vt_loader2;
    BOOL heap;
    pri_index *pri;
    WCHAR *prefix;
    struct winrt_obj core;
};
static const void *res_loader_vtbl[];
static const void *res_loader2_vtbl[];
static struct res_loader res_loader_inst = { res_loader_vtbl, res_loader2_vtbl, FALSE, NULL, NULL };
static inline struct res_loader *loader_from( void *iface ) { return (struct res_loader *)iface; }
static inline struct res_loader *loader2_from( void *iface ) { return (struct res_loader *)((BYTE *)iface - sizeof(void *)); }

static const GUID IID_IResourceManager_WinAppSDK =
    { 0xac2291ef, 0x81be, 0x5c99, { 0xa0, 0xae, 0xbc, 0xee, 0x01, 0x80, 0xb8, 0xa8 } };

static HRESULT WINAPI res_manager_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct res_manager *impl = CONTAINING_RECORD( obj, struct res_manager, core );

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        rc_tracker_init_flat( &impl->rt );
        *out = &impl->rt;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI rm_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct res_manager *impl = rm_from( iface );
    TRACE( "iid %s\n", debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IResourceLoader_g ))
    {
        *out = &res_loader_inst.vt_loader;
        winrt_obj_addref( &res_loader_inst.core );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IResourceLoader2_g ))
    {
        *out = &res_loader_inst.vt_loader2;
        winrt_obj_addref( &res_loader_inst.core );
        return S_OK;
    }
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI rm_AddRef( void *iface ) { return winrt_obj_addref( &rm_from( iface )->core ); }
static ULONG WINAPI rm_Release( void *iface ) { return winrt_obj_release( &rm_from( iface )->core ); }
static HRESULT WINAPI rm_GetIids( void *iface, ULONG *c, IID **i )
{
    static const IID *const served[] =
    {
        &IID_IResourceManager_g, &IID_IResourceManager2_g, &IID_IResourceManager_WinAppSDK,
    };
    return fill_iids( served, ARRAY_SIZE( served ), c, i );
}
static HRESULT WINAPI rm_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCEMANAGER, n ); }
static HRESULT WINAPI rm_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI rm_MainResourceMap( void *iface, void **out )
{
    TRACE( "rm get_MainResourceMap\n" );
    *out = &main_map.vt_map;
    winrt_obj_addref( &main_map.core );
    return S_OK;
}
static struct rm_map_entry all_maps_entries[64];
static struct rm_map_view all_maps_view = { .entries = all_maps_entries, .count = 1 };
static INIT_ONCE all_maps_init_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK init_all_maps( INIT_ONCE *once, void *param, void **ctx )
{
    all_maps_entries[0].key = (WCHAR *)L"MainPkg";
    all_maps_entries[0].map = &main_map.vt_map;
    all_maps_view.vt_mv = rm_map_view_vtbl;
    return TRUE;
}

static HRESULT WINAPI rm_AllResourceMaps( void *iface, void **out )
{
    TRACE( "rm_AllResourceMaps enter\n" );

    InitOnceExecuteOnce( &all_maps_init_once, init_all_maps, NULL, NULL );
    *out = &all_maps_view.vt_mv;
    winrt_obj_addref( &all_maps_view.core );
    return S_OK;
}
static HRESULT WINAPI rm_DefaultContext( void *iface, void **out )
{
    TRACE( "rm_DefaultContext enter\n" );
    return get_current_context( out );
}
/* Load a PRI file and register its map under the file's schema name in the
 * all-maps registry (shared by IResourceManager::LoadPriFiles and the
 * IResourceManagerFactory::CreateInstance face). */
static HRESULT pri_register_path( const WCHAR *path )
{
    pri_index *idx;
    const WCHAR *sname;
    struct res_map *rm;
    UINT32 k;
    BOOL updated = FALSE;

    if (!path || !*path) return E_INVALIDARG;
    idx = pri_load( path );
    sname = pri_schema_name( idx );
    TRACE( "pri_load(%s) -> %p (schema=%s tops=%u)\n", debugstr_w( path ), idx, debugstr_w( sname ), idx ? pri_top_count( idx ) : 0 );
    if (!idx || !sname || !sname[0] || all_maps_view.count >= ARRAY_SIZE( all_maps_entries ))
    {
        /* best effort: the manager falls back to the global maps */
        FIXME( "pri %s not registered\n", debugstr_w( path ) );
        return S_OK;
    }
    rm = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*rm) );
    if (!rm) return E_OUTOFMEMORY;
    res_map_flat_init( rm, 1 );
    rm->pri = idx;
    for (k = 0; k < all_maps_view.count; k++)
    {
        if (all_maps_entries[k].key && !lstrcmpiW( all_maps_entries[k].key, sname ))
        {
            all_maps_entries[k].map = &rm->vt_map;
            updated = TRUE;
            break;
        }
    }
    if (!updated)
    {
        all_maps_entries[all_maps_view.count].key = lstrdupW( sname );
        all_maps_entries[all_maps_view.count].map = &rm->vt_map;
        all_maps_view.count++;
    }
    return S_OK;
}

static HRESULT WINAPI rm_LoadPriFiles( void *iface, void *files )
{
    static const GUID IID_IIterable_StorageFile_loc =
        { 0x9ac00304, 0x83ea, 0x5688, { 0x87, 0xb6, 0xae, 0x38, 0xaa, 0xb6, 0x5d, 0x0b } };
    static const GUID IID_IStorageItem_loc =
        { 0x4207a996, 0xca2f, 0x42f7, { 0xbd, 0xe8, 0x8b, 0x10, 0x45, 0x7a, 0x7f, 0x30 } };
    void *iterable = NULL, *iter = NULL;
    boolean has = FALSE;
    HRESULT hr;

    TRACE( "iface %p, files %p\n", iface, files );
    if (!files) return E_INVALIDARG;
    InitOnceExecuteOnce( &all_maps_init_once, init_all_maps, NULL, NULL );

    if (FAILED( IUnknown_QueryInterface( (IUnknown *)files, &IID_IIterable_StorageFile_loc, &iterable ) ) || !iterable)
    {
        iterable = files;
        IUnknown_AddRef( (IUnknown *)iterable );
    }
    hr = ((HRESULT (STDMETHODCALLTYPE *)( void *, void ** ))(*(void ***)iterable)[6])( iterable, &iter );
    IUnknown_Release( (IUnknown *)iterable );
    if (FAILED( hr ) || !iter) return hr;

    while (SUCCEEDED( ((HRESULT (STDMETHODCALLTYPE *)( void *, boolean * ))(*(void ***)iter)[7])( iter, &has ) ) && has)
    {
        void *sf = NULL, *si = NULL;
        HSTRING path_hstr = NULL;
        if (SUCCEEDED( ((HRESULT (STDMETHODCALLTYPE *)( void *, void ** ))(*(void ***)iter)[6])( iter, &sf ) ) && sf)
        {
            if (SUCCEEDED( IUnknown_QueryInterface( (IUnknown *)sf, &IID_IStorageItem_loc, &si ) ) && si)
            {
                if (SUCCEEDED( ((HRESULT (STDMETHODCALLTYPE *)( void *, HSTRING * ))(*(void ***)si)[12])( si, &path_hstr ) ) && path_hstr)
                {
                    const WCHAR *path = WindowsGetStringRawBuffer( path_hstr, NULL );
                    if (path && *path)
                    {
                        HRESULT hrp = pri_register_path( path );
                        if (FAILED( hrp )) return hrp;
                    }
                    WindowsDeleteString( path_hstr );
                }
                IUnknown_Release( (IUnknown *)si );
            }
            IUnknown_Release( (IUnknown *)sf );
        }
        has = FALSE;
        if (FAILED( ((HRESULT (STDMETHODCALLTYPE *)( void *, boolean * ))(*(void ***)iter)[8])( iter, &has ) ) || !has)
            break;
    }
    IUnknown_Release( (IUnknown *)iter );
    return S_OK;
}
static HRESULT WINAPI rm_UnloadPriFiles( void *iface, void *files )
{
    TRACE( "iface %p, files %p\n", iface, files );
    return S_OK;
}
static const void *res_manager_vtbl[] =
{
    rm_QueryInterface, rm_AddRef, rm_Release, rm_GetIids, rm_GetRuntimeClassName, rm_GetTrustLevel,
    rm_MainResourceMap, rm_AllResourceMaps, rm_DefaultContext, rm_LoadPriFiles, rm_UnloadPriFiles,
};
static HRESULT WINAPI rm2_QueryInterface( void *iface, REFIID iid, void **out ) { return rm_QueryInterface( rm2_from( iface ), iid, out ); }
static ULONG WINAPI rm2_AddRef( void *iface ) { return winrt_obj_addref( &rm2_from( iface )->core ); }
static ULONG WINAPI rm2_Release( void *iface ) { return winrt_obj_release( &rm2_from( iface )->core ); }
static HRESULT WINAPI rm2_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI rm2_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR mcg_key_rmwr[] = L"Microsoft.Windows.ApplicationModel.Resources.ResourceManager";

    return className( mcg_key_rmwr, n );
}
static HRESULT WINAPI rm2_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI rm2_CandidateLanguages( void *iface, void **out )
{
    struct res_context *ctx;
    HRESULT hr;

    TRACE( "rm2 get_CandidateLanguages\n" );
    if ((hr = get_current_context( (void **)&ctx ))) return hr;
    *out = &ctx->languages.vt_ov;
    winrt_obj_addref( &ctx->languages.core );
    winrt_obj_release( &ctx->core );
    return S_OK;
}
static HRESULT WINAPI rm2_InsertResourceFile( void *iface, HSTRING filename )
{
    TRACE( "stub\n" );
    return S_OK;
}
static HRESULT WINAPI rm2_InsertResourceStream( void *iface, HSTRING stream, INT32 filetype )
{
    TRACE( "stub\n" );
    return S_OK;
}
static HRESULT WINAPI rm2_GetAllNamedResourcesForPackage( void *iface, HSTRING pkgname, INT32 info, void **out )
{
    struct iface_vector *vec;

    TRACE( "rm2_GetAllNamedResourcesForPackage enter\n" );
    vec = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*vec) );
    if (!vec) return E_OUTOFMEMORY;
    iface_vector_init( vec );
    vec->count = 0;
    vec->elem = ELEM_NAMEDRES;
    *out = &vec->vt_vv;
    return S_OK;
}
static HRESULT WINAPI rm2_GetAllSubtreesForPackage( void *iface, HSTRING pkgname, INT32 info, void **out )
{
    TRACE( "rm2_GetAllSubtreesForPackage enter\n" );
    return rm2_GetAllNamedResourcesForPackage( iface, pkgname, info, out );
}
static const void *res_manager2_vtbl[] =
{
    rm2_QueryInterface, rm2_AddRef, rm2_Release, rm2_GetIids, rm2_GetRuntimeClassName, rm2_GetTrustLevel,
    rm2_CandidateLanguages, rm2_InsertResourceFile, rm2_InsertResourceStream,
    rm2_GetAllNamedResourcesForPackage, rm2_GetAllSubtreesForPackage,
};
static HRESULT WINAPI wasdk_rm_QueryInterface( void *iface, REFIID iid, void **out ) { return rm_QueryInterface( wasdk_rm_from( iface ), iid, out ); }
static ULONG WINAPI wasdk_rm_AddRef( void *iface ) { return winrt_obj_addref( &wasdk_rm_from( iface )->core ); }
static ULONG WINAPI wasdk_rm_Release( void *iface ) { return winrt_obj_release( &wasdk_rm_from( iface )->core ); }
static HRESULT WINAPI wasdk_rm_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI wasdk_rm_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR mcg_key_rmwr[] = L"Microsoft.Windows.ApplicationModel.Resources.ResourceManager";
    return className( mcg_key_rmwr, n );
}
static HRESULT WINAPI wasdk_rm_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI wasdk_rm_add_ResourceNotFound( void *iface, void *handler, INT64 *token )
{
    if (token) *token = 1;
    return S_OK;
}
static HRESULT WINAPI wasdk_rm_remove_ResourceNotFound( void *iface, INT64 token )
{
    return S_OK;
}
static HRESULT WINAPI wasdk_rm_MainResourceMap( void *iface, void **out )
{
    return rm_MainResourceMap( wasdk_rm_from( iface ), out );
}
static HRESULT WINAPI wasdk_rm_CreateResourceContext( void *iface, void **out )
{
    return rm_DefaultContext( wasdk_rm_from( iface ), out );
}
static const void *wasdk_res_manager_vtbl[] =
{
    wasdk_rm_QueryInterface, wasdk_rm_AddRef, wasdk_rm_Release,
    wasdk_rm_GetIids, wasdk_rm_GetRuntimeClassName, wasdk_rm_GetTrustLevel,
    wasdk_rm_MainResourceMap,
    wasdk_rm_CreateResourceContext,
    wasdk_rm_add_ResourceNotFound,
    wasdk_rm_remove_ResourceNotFound,
};
static struct res_manager res_manager_inst = { res_manager_vtbl, res_manager2_vtbl, wasdk_res_manager_vtbl,
    { rc_tracker_vtbl, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
      offsetof( struct res_manager, rt ), 0, 0, 0 } };

static const GUID IID_IResourceLoader_WinAppSDK =
    { 0xbc3f76bf, 0xda46, 0x54cd, { 0x87, 0x15, 0x8b, 0x8a, 0xaf, 0x16, 0xea, 0x13 } };
static const GUID IID_IResourceLoader_WinAppSDK2 =
    { 0xbc3f76bf, 0xda46, 0x54cd, { 0x87, 0x15, 0x8b, 0x8a, 0xaf, 0x16, 0xea, 0xac } };

/* ---- ResourceLoader faces (see the struct res_loader note) ---- */
static HRESULT WINAPI loader_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct res_loader *impl = loader_from( iface );
    TRACE( "loader_QueryInterface enter\n" );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static void WINAPI loader_destroy( struct winrt_obj *obj )
{
    struct res_loader *impl = CONTAINING_RECORD( obj, struct res_loader, core );

    if (!impl->heap) return;
    HeapFree( GetProcessHeap(), 0, impl->prefix );
    if (impl->pri) pri_release( impl->pri );
    HeapFree( GetProcessHeap(), 0, impl );
}
static ULONG WINAPI loader_AddRef( void *iface ) { return winrt_obj_addref( &loader_from( iface )->core ); }
static ULONG WINAPI loader_Release( void *iface ) { return winrt_obj_release( &loader_from( iface )->core ); }
static HRESULT WINAPI loader_GetIids( void *iface, ULONG *c, IID **i )
{
    static const IID *const served[] =
    {
        &IID_IResourceLoader_g, &IID_IResourceLoader2_g,
        &IID_IResourceLoader_WinAppSDK, &IID_IResourceLoader_WinAppSDK2,
    };
    return fill_iids( served, ARRAY_SIZE( served ), c, i );
}
static HRESULT WINAPI loader_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( L"Microsoft.Windows.ApplicationModel.Resources.ResourceLoader", n ); }
static HRESULT WINAPI loader_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI loader_GetString( void *iface, HSTRING resource, HSTRING *value )
{
    struct res_loader *impl = loader_from( iface );
    struct res_candidate *cand;
    struct res_map tmp_map;
    const WCHAR *raw;
    HSTRING tmp;
    BOOL owned;
    HRESULT hr;

    TRACE( "loader GetString %s\n", debugstr_hstring( resource ) );
    if (!value) return E_POINTER;
    *value = NULL;
    if (!key_decode( resource, &raw, &tmp, &owned )) return ELEMENT_NOT_FOUND_E;
    tmp_map = main_map;
    if (impl->pri) tmp_map.pri = impl->pri;
    if (impl->prefix) tmp_map.prefix = impl->prefix;
    hr = map_lookup( &tmp_map, raw, &cand );
    if (SUCCEEDED( hr ) && impl->pri && cand->not_found)
    {
        struct res_candidate *cand2 = NULL;
        tmp_map.pri = NULL;
        if (SUCCEEDED( map_lookup( &tmp_map, raw, &cand2 ) ))
        {
            winrt_obj_release( &cand->core );
            cand = cand2;
        }
    }
    if (SUCCEEDED( hr ))
    {
        hr = WindowsCreateString( cand->value, (UINT32)lstrlenW( cand->value ), value );
        winrt_obj_release( &cand->core );
    }
    else
        TRACE( "loader GetString %s miss -> %#lx\n", debugstr_w( raw ), hr );
    key_release( tmp, owned );
    return hr;
}
static HRESULT WINAPI loader_GetStringForUri( void *iface, void *uri, HSTRING *value )
{
    FIXME( "stub\n" );
    if (!value) return E_POINTER;
    *value = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI loader_MainResourceMap( void *iface, void **out )
{
    TRACE( "loader get_MainResourceMap\n" );
    if (!out) return E_POINTER;
    *out = &main_map.vt_map;
    winrt_obj_addref( &main_map.core );
    return S_OK;
}
static const void *res_loader_vtbl[] =
{
    loader_QueryInterface, loader_AddRef, loader_Release, loader_GetIids, loader_GetRuntimeClassName, loader_GetTrustLevel,
    loader_GetString, loader_GetStringForUri, loader_MainResourceMap,
};
static HRESULT WINAPI loader2_QueryInterface( void *iface, REFIID iid, void **out ) { return loader_QueryInterface( loader2_from( iface ), iid, out ); }
static ULONG WINAPI loader2_AddRef( void *iface ) { return winrt_obj_addref( &loader2_from( iface )->core ); }
static ULONG WINAPI loader2_Release( void *iface ) { return winrt_obj_release( &loader2_from( iface )->core ); }
static HRESULT WINAPI loader2_GetIids( void *iface, ULONG *c, IID **i )
{
    static const IID *const served[] =
    {
        &IID_IResourceLoader_g, &IID_IResourceLoader2_g,
        &IID_IResourceLoader_WinAppSDK, &IID_IResourceLoader_WinAppSDK2,
    };
    return fill_iids( served, ARRAY_SIZE( served ), c, i );
}
static HRESULT WINAPI loader2_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( L"Microsoft.Windows.ApplicationModel.Resources.ResourceLoader", n ); }
static HRESULT WINAPI loader2_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI loader2_Languages( void *iface, void **out )
{
    struct res_context *ctx;
    HRESULT hr;

    TRACE( "loader2 get_Languages\n" );
    if (!out) return E_POINTER;
    if ((hr = get_current_context( (void **)&ctx ))) return hr;
    *out = &ctx->languages.vt_ov;
    winrt_obj_addref( &ctx->languages.core );
    winrt_obj_release( &ctx->core );
    return S_OK;
}
static HRESULT WINAPI loader2_put_Languages( void *iface, void *languages ) { TRACE( "stub\n" ); return S_OK; }
static HRESULT WINAPI loader2_InsertResourceFile( void *iface, HSTRING filename ) { TRACE( "stub\n" ); return S_OK; }
static HRESULT WINAPI loader2_InsertResourceStream( void *iface, HSTRING stream, INT32 filetype ) { TRACE( "stub\n" ); return S_OK; }
static const void *res_loader2_vtbl[] =
{
    loader2_QueryInterface, loader2_AddRef, loader2_Release, loader2_GetIids, loader2_GetRuntimeClassName, loader2_GetTrustLevel,
    loader2_Languages, loader2_put_Languages, loader2_InsertResourceFile, loader2_InsertResourceStream,
};

struct rm_factory
{
    const void *vt_primary;
    const void *vt_statics;
    const void *vt_factory;
    struct ref_tracker rt;
    struct winrt_obj core;
};
static struct rm_factory *rmf_from( void *iface ) { return (struct rm_factory *)iface; }
static struct rm_factory *rmf_from_s( void *iface, size_t off ) { return (struct rm_factory *)((BYTE *)iface - off); }

static HRESULT WINAPI rm_factory_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct rm_factory *impl = CONTAINING_RECORD( obj, struct rm_factory, core );

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        rc_tracker_init_flat( &impl->rt );
        *out = &impl->rt;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI rmf_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct rm_factory *impl = rmf_from( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static HRESULT WINAPI rmff_QueryInterface( void *iface, REFIID iid, void **out )
{
    return rmf_QueryInterface( rmf_from_s( iface, offsetof( struct rm_factory, vt_factory ) ), iid, out );
}
static ULONG WINAPI rmf_AddRef( void *iface ) { return winrt_obj_addref( &rmf_from( iface )->core ); }
static ULONG WINAPI rmf_Release( void *iface ) { return winrt_obj_release( &rmf_from( iface )->core ); }
static ULONG WINAPI rmff_AddRef( void *iface ) { return winrt_obj_addref( &rmf_from_s( iface, offsetof( struct rm_factory, vt_factory ) )->core ); }
static ULONG WINAPI rmff_Release( void *iface ) { return winrt_obj_release( &rmf_from_s( iface, offsetof( struct rm_factory, vt_factory ) )->core ); }
static HRESULT WINAPI rmf_GetIids( void *iface, ULONG *c, IID **i )
{
    static const IID *const served[] =
    {
        &IID_IActivationFactory_g_, &IID_IResourceManagerStatics_g, &IID_IResourceManagerFactory_g,
    };
    return fill_iids( served, ARRAY_SIZE( served ), c, i );
}
static HRESULT WINAPI rmf_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCEMANAGER, n ); }
static HRESULT WINAPI rmf_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI rmf_ActivateInstance( void *iface, void **instance )
{
    TRACE( "rmf_ActivateInstance enter\n" );

    *instance = &res_manager_inst.vt_rm;
    winrt_obj_addref( &res_manager_inst.core );
    return S_OK;
}
static const GUID IID_IResourceLoaderStatics_WinAppSDK =
    { 0xec9c894a, 0x1466, 0x5f2f, { 0x8e, 0xee, 0xa7, 0x0c, 0xbd, 0x2b, 0x51, 0xbb } };
static const GUID IID_IResourceLoaderFactory_WinAppSDK =
    { 0x871f83aa, 0xfb34, 0x50d6, { 0xb9, 0xb9, 0x2c, 0x35, 0xf3, 0xff, 0xc0, 0x04 } };

struct rl_factory
{
    const void *vt_act;
    const void *vt_rlf;
    const void *vt_stat;
    struct winrt_obj core;
};
static struct rl_factory rl_factory_inst;

static HRESULT WINAPI rlf_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    return winrt_obj_qi( &rl_factory_inst.core, iface, iid, out );
}
static ULONG WINAPI rlf_AddRef( void *iface ) { return winrt_obj_addref( &rl_factory_inst.core ); }
static ULONG WINAPI rlf_Release( void *iface ) { return winrt_obj_release( &rl_factory_inst.core ); }
static HRESULT WINAPI rlf_GetIids( void *iface, ULONG *c, IID **i )
{
    static const IID *const served[] =
    {
        &IID_IActivationFactory_g_, &IID_IResourceLoaderFactory_WinAppSDK, &IID_IResourceLoaderStatics_WinAppSDK,
    };
    return fill_iids( served, ARRAY_SIZE( served ), c, i );
}
static HRESULT WINAPI rlf_ActivateInstance( void *iface, void **instance )
{
    TRACE( "iface %p, instance %p\n", iface, instance );
    if (!instance) return E_POINTER;
    *instance = &res_loader_inst.vt_loader;
    winrt_obj_addref( &res_loader_inst.core );
    return S_OK;
}
static HRESULT WINAPI rlf_CreateInstance2( void *iface, HSTRING file_name, HSTRING resource_map, void **instance )
{
    struct res_loader *l;
    const WCHAR *fname = NULL, *rmap = NULL;
    HSTRING tmpf = NULL, tmpm = NULL;
    BOOL ownf = FALSE, ownm = FALSE;

    TRACE( "iface %p, file_name %p, resource_map %p, instance %p\n", iface, file_name, resource_map, instance );
    if (!instance) return E_POINTER;
    *instance = NULL;
    if (file_name && key_decode( file_name, &fname, &tmpf, &ownf ) && !fname[0]) fname = NULL;
    if (resource_map && key_decode( resource_map, &rmap, &tmpm, &ownm ) && !rmap[0]) rmap = NULL;
    TRACE( "  file=%s map=%s\n", debugstr_w( fname ), debugstr_w( rmap ) );

    if (!(l = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*l) )))
    {
        if (tmpf || ownf) key_release( tmpf, ownf );
        if (tmpm || ownm) key_release( tmpm, ownm );
        return E_OUTOFMEMORY;
    }
    l->vt_loader = res_loader_vtbl;
    l->vt_loader2 = res_loader2_vtbl;
    winrt_obj_init_flat( &l->core, &res_loader_type, &l->vt_loader );
    l->heap = TRUE;
    if (fname) l->pri = pri_load( fname );
    if (rmap)
    {
        const WCHAR *p = rmap;
        size_t len;
        WCHAR *dst;
        while (*p == L'/' || *p == L'\\') p++;
        len = wcslen( p );
        if (len && (l->prefix = HeapAlloc( GetProcessHeap(), 0, (len + 2) * sizeof(WCHAR) )))
        {
            wcscpy( l->prefix, p );
            for (dst = l->prefix; *dst; dst++) if (*dst == L'/') *dst = L'\\';
            if (l->prefix[len - 1] != L'\\') { l->prefix[len] = L'\\'; l->prefix[len + 1] = 0; }
        }
    }
    if (tmpf || ownf) key_release( tmpf, ownf );
    if (tmpm || ownm) key_release( tmpm, ownm );
    *instance = &l->vt_loader;
    return S_OK;
}
static HRESULT WINAPI rlf_CreateInstance( void *iface, HSTRING file_name, void **instance )
{
    TRACE( "iface %p, file_name %p, instance %p\n", iface, file_name, instance );
    if (!instance && file_name) return rlf_ActivateInstance( iface, (void **)file_name );
    return rlf_CreateInstance2( iface, file_name, NULL, instance );
}
static HRESULT WINAPI rls_GetDefaultResourceFilePath( void *iface, HSTRING *out )
{
    WCHAR path[MAX_PATH], *slash;
    DWORD len;

    TRACE( "iface %p, out %p\n", iface, out );
    if (!out) return E_POINTER;
    len = GetModuleFileNameW( NULL, path, ARRAY_SIZE( path ) );
    if (len && len < ARRAY_SIZE( path ) - 16 && (slash = wcsrchr( path, '\\' )))
    {
        wcscpy( slash + 1, L"resources.pri" );
        TRACE( "returning %s\n", debugstr_w( path ) );
        return WindowsCreateString( path, wcslen( path ), out );
    }
    TRACE( "returning resources.pri\n" );
    return WindowsCreateString( L"resources.pri", 13, out );
}
static const void *rl_factory_vtbl[] =
{
    rlf_QueryInterface, rlf_AddRef, rlf_Release, rlf_GetIids, rmf_GetRuntimeClassName, rmf_GetTrustLevel,
    rlf_CreateInstance,
    rlf_CreateInstance2,
};
static const void *rl_act_factory_vtbl[] =
{
    rlf_QueryInterface, rlf_AddRef, rlf_Release, rlf_GetIids, rmf_GetRuntimeClassName, rmf_GetTrustLevel,
    rlf_ActivateInstance,
};
static const void *rl_stat_vtbl[] =
{
    rlf_QueryInterface, rlf_AddRef, rlf_Release, rlf_GetIids, rmf_GetRuntimeClassName, rmf_GetTrustLevel,
    rls_GetDefaultResourceFilePath,
};
static struct rl_factory rl_factory_inst =
{
    rl_act_factory_vtbl, rl_factory_vtbl, rl_stat_vtbl
};

/* IResourceManagerFactory::CreateInstance(HSTRING priPath, IResourceManager **)
 * — consumed by the native Microsoft.ui.xaml engine (ModernResourceProvider::Create,
 * vtbl slot 0x30 = IInspectable + first custom method); its RoGetActivationFactory
 * for this face failfasts the process when the face is missing. */
static HRESULT WINAPI rmf_CreateInstance( void *iface, HSTRING pri_path, void **instance )
{
    const WCHAR *path = NULL;
    HRESULT hr;

    TRACE( "iface %p, pri_path %s\n", iface, debugstr_hstring( pri_path ) );
    if (!instance) return E_POINTER;
    *instance = NULL;
    if (pri_path) path = WindowsGetStringRawBuffer( pri_path, NULL );
    if ((hr = pri_register_path( path )) != S_OK) return hr;
    *instance = &res_manager_inst.vt_rm;
    winrt_obj_addref( &res_manager_inst.core );
    return S_OK;
}
static const void *rm_act_factory_vtbl[] =
{
    rmf_QueryInterface, rmf_AddRef, rmf_Release, rmf_GetIids, rmf_GetRuntimeClassName, rmf_GetTrustLevel,
    rmf_ActivateInstance,
};
static const void *rm_factory_vtbl[] =
{
    rmff_QueryInterface, rmff_AddRef, rmff_Release, rmf_GetIids, rmf_GetRuntimeClassName, rmf_GetTrustLevel,
    rmf_CreateInstance,
};
static HRESULT WINAPI rms_QueryInterface( void *iface, REFIID iid, void **out ) { return rmf_QueryInterface( rmf_from_s( iface, offsetof(struct rm_factory, vt_statics) ), iid, out ); }
static ULONG WINAPI rms_AddRef( void *iface ) { return winrt_obj_addref( &rmf_from_s( iface, offsetof(struct rm_factory, vt_statics) )->core ); }
static ULONG WINAPI rms_Release( void *iface ) { return winrt_obj_release( &rmf_from_s( iface, offsetof(struct rm_factory, vt_statics) )->core ); }
static HRESULT WINAPI rms_GetIids( void *iface, ULONG *c, IID **i ) { return rmf_GetIids( iface, c, i ); }
static HRESULT WINAPI rms_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_RESOURCEMANAGER, n ); }
static HRESULT WINAPI rms_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI rms_Current( void *iface, void **out )
{
    TRACE( "ResourceManager::Current\n" );
    *out = &res_manager_inst.vt_rm;
    winrt_obj_addref( &res_manager_inst.core );
    return S_OK;
}
static HRESULT WINAPI rms_IsResourceReference( void *iface, HSTRING resource, INT32 *result )
{
    const WCHAR *raw;

    TRACE( "rms_IsResourceReference enter\n" );
    if (!hstring_decode( resource, &raw, NULL )) { *result = FALSE; return S_OK; }
    *result = !!wcschr( raw, L'/' );
    return S_OK;
}
static const void *rm_statics_vtbl[] =
{
    rms_QueryInterface, rms_AddRef, rms_Release, rms_GetIids, rms_GetRuntimeClassName, rms_GetTrustLevel,
    rms_Current, rms_IsResourceReference,
};
static struct rm_factory rm_factory_inst = { rm_act_factory_vtbl, rm_statics_vtbl, rm_factory_vtbl,
    { rc_tracker_vtbl, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
      offsetof( struct rm_factory, rt ), 0, 0, 0 } };

/* passive factories for non-activatable classes */
struct simple_factory
{
    const void *vt_primary;
    const WCHAR *class_name;
    struct winrt_obj core;
};
static struct simple_factory *sf_from( void *iface ) { return (struct simple_factory *)iface; }
static HRESULT WINAPI sf_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct simple_factory *impl = sf_from( iface );
    TRACE( "sf_QueryInterface enter\n" );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI sf_AddRef( void *iface ) { return winrt_obj_addref( &sf_from( iface )->core ); }
static ULONG WINAPI sf_Release( void *iface ) { return winrt_obj_release( &sf_from( iface )->core ); }
static HRESULT WINAPI sf_GetIids( void *iface, ULONG *c, IID **i )
{
    static const IID *const served[] = { &IID_IActivationFactory_g_ };
    return fill_iids( served, ARRAY_SIZE( served ), c, i );
}
static HRESULT WINAPI sf_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( sf_from( iface )->class_name, n ); }
static HRESULT WINAPI sf_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI sf_ActivateInstance( void *iface, void **instance )
{
    FIXME( "%s not activatable\n", debugstr_w( sf_from( iface )->class_name ) );
    *instance = NULL;
    return E_FAIL;
}
static const void *simple_factory_vtbl[] =
{
    sf_QueryInterface, sf_AddRef, sf_Release, sf_GetIids, sf_GetRuntimeClassName, sf_GetTrustLevel,
    sf_ActivateInstance,
};
static struct simple_factory map_factory_inst   = { simple_factory_vtbl, RTCLASS_RESOURCEMAP };
static struct simple_factory cand_factory_inst  = { simple_factory_vtbl, RTCLASS_RESOURCECANDIDATE };
static struct simple_factory named_factory_inst = { simple_factory_vtbl, RTCLASS_NAMEDRESOURCE };
static struct simple_factory qual_factory_inst  = { simple_factory_vtbl, RTCLASS_RESOURCEQUALIFIER };

/* Windows.System.MemoryManager: stub instance + two-stage responder. */
#define ELEM_MEMAPPENTRY L"Windows.System.MemoryManager.MemoryAppEntry"

struct memory_manager
{
    const void *vt_obj;
    struct winrt_obj core;
};
static inline struct memory_manager *mm_from( void *iface ) { return (struct memory_manager *)iface; }
static HRESULT WINAPI mm_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct memory_manager *impl = mm_from( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI mm_AddRef( void *iface ) { return winrt_obj_addref( &mm_from( iface )->core ); }
static ULONG WINAPI mm_Release( void *iface ) { return winrt_obj_release( &mm_from( iface )->core ); }
static HRESULT WINAPI mm_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI mm_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_MEMORYMANAGER, n ); }
static HRESULT WINAPI mm_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static const void *memory_manager_vtbl[] =
{
    mm_QueryInterface, mm_AddRef, mm_Release, mm_GetIids, mm_GetRuntimeClassName, mm_GetTrustLevel,
};
static struct memory_manager memory_manager_inst = { memory_manager_vtbl };

struct mm_app_report
{
    const void *vt_rep;
    struct winrt_obj core;
};
static inline struct mm_app_report *rep_from( void *iface ) { return (struct mm_app_report *)iface; }
static HRESULT WINAPI rep_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct mm_app_report *impl = rep_from( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI rep_AddRef( void *iface ) { return winrt_obj_addref( &rep_from( iface )->core ); }
static ULONG WINAPI rep_Release( void *iface ) { return winrt_obj_release( &rep_from( iface )->core ); }
static HRESULT WINAPI rep_GetIids( void *iface, ULONG *c, IID **i )
{
    static const IID *const served[] = { &IID_IMemoryAppReport_g };
    return fill_iids( served, ARRAY_SIZE( served ), c, i );
}
static HRESULT WINAPI rep_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( L"Windows.System.MemoryManager.MemoryAppReport", n ); }
static HRESULT WINAPI rep_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI rep_Current( void *iface, UINT64 *v ) { TRACE( "enter\n" ); if (!v) return E_POINTER; *v = 0x02000000; return S_OK; }
static HRESULT WINAPI rep_Peak( void *iface, UINT64 *v ) { TRACE( "enter\n" ); if (!v) return E_POINTER; *v = 0x03000000; return S_OK; }
static HRESULT WINAPI rep_Default( void *iface, UINT64 *v ) { TRACE( "enter\n" ); if (!v) return E_POINTER; *v = 0x60000000; return S_OK; }
static HRESULT WINAPI rep_GetAppEntries( void *iface, void **out )
{
    struct iface_vector *vec;

    TRACE( "enter\n" );
    if (!out) return E_POINTER;
    vec = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*vec) );
    if (!vec) return E_OUTOFMEMORY;
    iface_vector_init( vec );
    vec->count = 0;
    vec->elem = ELEM_MEMAPPENTRY;
    *out = &vec->vt_vv;
    return S_OK;
}
static const void *mm_app_report_vtbl[] =
{
    rep_QueryInterface, rep_AddRef, rep_Release, rep_GetIids, rep_GetRuntimeClassName, rep_GetTrustLevel,
    rep_Current, rep_Peak, rep_Default, rep_GetAppEntries,
};
static struct mm_app_report mm_app_report_inst = { mm_app_report_vtbl };

struct mm_factory
{
    const void *vt_primary;
    const void *vt_statics;
    const void *vt_statics2;
    const void *vt_statics3;
    const void *vt_statics_report;
    struct winrt_obj core;
};
static struct mm_factory mm_factory;
static struct mm_factory *mmf_from_s( void *iface, size_t off ) { return (struct mm_factory *)((BYTE *)iface - off); }

static HRESULT WINAPI msm_AppMemoryUsage( void *iface, UINT64 *v ) { TRACE( "enter\n" ); if (!v) return E_POINTER; *v = 0x02000000; return S_OK; }
static HRESULT WINAPI msm_AvailableMemoryUsage( void *iface, UINT64 *v ) { TRACE( "enter\n" ); if (!v) return E_POINTER; *v = 0x40000000; return S_OK; }
static HRESULT WINAPI msm_add_event( void *iface, void *handler, UINT64 *token )
{
    TRACE( "iface %p, handler %p, token %p\n", iface, handler, token );
    if (token) *token = 1;
    return S_OK;
}
static HRESULT WINAPI msm_remove_event( void *iface, UINT64 token )
{
    TRACE( "iface %p, token %llu\n", iface, (unsigned long long)token );
    return S_OK;
}
static HRESULT WINAPI msm_stub_zero( void *iface, void *v )
{
    if (v) *(UINT64 *)v = 0;
    return S_OK;
}
static HRESULT WINAPI msm_GetCurrentAppMemoryReport( void *iface, void **out )
{
    TRACE( "enter\n" );
    if (!out) return E_POINTER;
    *out = &mm_app_report_inst.vt_rep;
    winrt_obj_addref( &mm_app_report_inst.core );
    return S_OK;
}
static HRESULT WINAPI msmf_QueryInterface( struct mm_factory *impl, REFIID iid, void **out );
static HRESULT WINAPI memory_manager_factory_get_iids( ULONG *c, IID **i )
{
    static const IID *const served[] =
    {
        &IID_IActivationFactory_g_, &IID_IMemoryManagerStatics_g, &IID_IMemoryManagerStatics_Real,
        &IID_IMemoryManagerStatics2_g, &IID_IMemoryManagerStatics3_g,
    };
    return fill_iids( served, ARRAY_SIZE( served ), c, i );
}
static HRESULT WINAPI msm_QueryInterface( void *iface, REFIID iid, void **out )
{
    return msmf_QueryInterface( mmf_from_s( iface, offsetof( struct mm_factory, vt_statics )), iid, out );
}
static ULONG WINAPI msm_AddRef( void *iface ) { return winrt_obj_addref( &mm_factory.core ); }
static ULONG WINAPI msm_Release( void *iface ) { return winrt_obj_release( &mm_factory.core ); }
static HRESULT WINAPI msm_GetIids( void *iface, ULONG *c, IID **i ) { return memory_manager_factory_get_iids( c, i ); }
static HRESULT WINAPI msm_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_MEMORYMANAGER, n ); }
static HRESULT WINAPI msm_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static const void *mm_statics_vtbl[] =
{
    msm_QueryInterface, msm_AddRef, msm_Release, msm_GetIids, msm_GetRuntimeClassName, msm_GetTrustLevel,
    msm_AppMemoryUsage,
    msm_AvailableMemoryUsage,
    msm_stub_zero,
    msm_add_event,
    msm_remove_event,
    msm_add_event,
    msm_remove_event,
    msm_add_event,
    msm_remove_event,
    msm_AvailableMemoryUsage,
    msm_GetCurrentAppMemoryReport,
    msm_stub_zero, msm_stub_zero, msm_stub_zero, msm_stub_zero,
    msm_stub_zero, msm_stub_zero, msm_stub_zero, msm_stub_zero,
};
static HRESULT WINAPI msm2_QueryInterface( void *iface, REFIID iid, void **out )
{
    return msmf_QueryInterface( mmf_from_s( iface, offsetof( struct mm_factory, vt_statics2 )), iid, out );
}
static HRESULT WINAPI msm2_GetForPackageFamily( void *iface, HSTRING family, void **out )
{
    TRACE( "enter\n" );
    if (!out) return E_POINTER;
    *out = &mm_app_report_inst.vt_rep;
    winrt_obj_addref( &mm_app_report_inst.core );
    return S_OK;
}
static const void *mm_statics2_vtbl[] =
{
    msm2_QueryInterface, msm_AddRef, msm_Release, msm_GetIids, msm_GetRuntimeClassName, msm_GetTrustLevel,
    msm2_GetForPackageFamily,
};
static HRESULT WINAPI msm3_QueryInterface( void *iface, REFIID iid, void **out )
{
    return msmf_QueryInterface( mmf_from_s( iface, offsetof( struct mm_factory, vt_statics3 )), iid, out );
}
static HRESULT WINAPI msm3_get_UsageLimit( void *iface, UINT64 *v ) { TRACE( "enter\n" ); if (!v) return E_POINTER; *v = 0x10000000; return S_OK; }
static HRESULT WINAPI msm3_put_UsageLimit( void *iface, UINT64 v ) { TRACE( "stub\n" ); return S_OK; }
static HRESULT WINAPI msm3_get_DiagnosticEnabled( void *iface, INT32 *v ) { TRACE( "enter\n" ); if (!v) return E_POINTER; *v = FALSE; return S_OK; }
static HRESULT WINAPI msm3_put_DiagnosticEnabled( void *iface, INT32 v ) { TRACE( "stub\n" ); return S_OK; }
static const void *mm_statics3_vtbl[] =
{
    msm3_QueryInterface, msm_AddRef, msm_Release, msm_GetIids, msm_GetRuntimeClassName, msm_GetTrustLevel,
    msm3_get_UsageLimit, msm3_put_UsageLimit, msm3_get_DiagnosticEnabled, msm3_put_DiagnosticEnabled,
};
static HRESULT WINAPI msmr_QueryInterface( void *iface, REFIID iid, void **out )
{
    return msmf_QueryInterface( mmf_from_s( iface, offsetof( struct mm_factory, vt_statics_report )), iid, out );
}
static const void *mm_statics_report_vtbl[] =
{
    msmr_QueryInterface, msm_AddRef, msm_Release, msm_GetIids, msm_GetRuntimeClassName, msm_GetTrustLevel,
    msm_GetCurrentAppMemoryReport,
    msm_GetCurrentAppMemoryReport,
};
static HRESULT WINAPI mmf_QueryInterface( void *iface, REFIID iid, void **out )
{
    return msmf_QueryInterface( (struct mm_factory *)iface, iid, out );
}
static HRESULT WINAPI mm_factory_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct mm_factory *impl = CONTAINING_RECORD( obj, struct mm_factory, core );
    return winrt_tracker_face_qi( impl, iid, out );
}
static HRESULT WINAPI msmf_QueryInterface( struct mm_factory *impl, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl, iid, out );
}
static ULONG WINAPI mmf_AddRef( void *iface ) { return winrt_obj_addref( &mm_factory.core ); }
static ULONG WINAPI mmf_Release( void *iface ) { return winrt_obj_release( &mm_factory.core ); }
static HRESULT WINAPI mmf_GetIids( void *iface, ULONG *c, IID **i ) { return memory_manager_factory_get_iids( c, i ); }
static HRESULT WINAPI mmf_GetRuntimeClassName( void *iface, HSTRING *n ) { return className( RTCLASS_MEMORYMANAGER, n ); }
static HRESULT WINAPI mmf_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI mmf_ActivateInstance( void *iface, void **instance )
{
    TRACE( "MemoryManager::ActivateInstance stub\n" );
    if (!instance) return E_POINTER;
    *instance = &memory_manager_inst.vt_obj;
    winrt_obj_addref( &memory_manager_inst.core );
    return S_OK;
}
static const void *mm_factory_vtbl[] =
{
    mmf_QueryInterface, mmf_AddRef, mmf_Release, mmf_GetIids, mmf_GetRuntimeClassName, mmf_GetTrustLevel,
    mmf_ActivateInstance,
};
static struct mm_factory mm_factory = { mm_factory_vtbl, mm_statics_vtbl, mm_statics2_vtbl, mm_statics3_vtbl, mm_statics_report_vtbl };

static const struct winrt_flat_face_entry res_manager_faces[] =
{
    { &IID_IResourceManager_g, offsetof( struct res_manager, vt_rm ) },
    { &IID_IResourceManager2_g, offsetof( struct res_manager, vt_rm2 ) },
    { &IID_IResourceManager_WinAppSDK, offsetof( struct res_manager, vt_wasdk_rm ) },
};
static const struct winrt_type res_manager_type =
{
    "Windows.ApplicationModel.Resources.Core.ResourceManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    res_manager_faces, ARRAY_SIZE( res_manager_faces ),
};

static const struct winrt_flat_face_entry res_loader_faces[] =
{
    { &IID_IResourceLoader_g, offsetof( struct res_loader, vt_loader ) },
    { &IID_IResourceLoader2_g, offsetof( struct res_loader, vt_loader2 ) },
    { &IID_IResourceLoader_WinAppSDK, offsetof( struct res_loader, vt_loader ) },
    { &IID_IResourceLoader_WinAppSDK2, offsetof( struct res_loader, vt_loader ) },
};
static const struct winrt_type res_loader_type =
{
    "Microsoft.Windows.ApplicationModel.Resources.ResourceLoader",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, loader_destroy, NULL, 0,
    res_loader_faces, ARRAY_SIZE( res_loader_faces ),
};

static const struct winrt_flat_face_entry rm_factory_faces[] =
{
    { &IID_IActivationFactory_g_, offsetof( struct rm_factory, vt_primary ) },
    { &IID_IResourceManagerStatics_g, offsetof( struct rm_factory, vt_statics ) },
    { &IID_IResourceManagerFactory_g, offsetof( struct rm_factory, vt_factory ) },
};
static const struct winrt_type rm_factory_type =
{
    "Windows.ApplicationModel.Resources.Core.ResourceManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    rm_factory_faces, ARRAY_SIZE( rm_factory_faces ),
};

static const struct winrt_flat_face_entry rl_factory_faces[] =
{
    { &IID_IActivationFactory_g_, offsetof( struct rl_factory, vt_act ) },
    { &IID_IResourceLoaderFactory_WinAppSDK, offsetof( struct rl_factory, vt_rlf ) },
    { &IID_IResourceLoaderStatics_WinAppSDK, offsetof( struct rl_factory, vt_stat ) },
};
static const struct winrt_type rl_factory_type =
{
    "Microsoft.Windows.ApplicationModel.Resources.ResourceLoader",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    rl_factory_faces, ARRAY_SIZE( rl_factory_faces ),
};

static const struct winrt_flat_face_entry simple_factory_faces[] =
{
    { &IID_IActivationFactory_g_, offsetof( struct simple_factory, vt_primary ) },
};
static const struct winrt_type simple_factory_type =
{
    "Windows.ApplicationModel.Resources.Core.PassiveFactory",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    simple_factory_faces, ARRAY_SIZE( simple_factory_faces ),
};

static const struct winrt_type memory_manager_type =
{
    "Windows.System.MemoryManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    NULL, 0,
};

static const struct winrt_flat_face_entry mm_app_report_faces[] =
{
    { &IID_IMemoryAppReport_g, offsetof( struct mm_app_report, vt_rep ) },
};
static const struct winrt_type mm_app_report_type =
{
    "Windows.System.MemoryManager.MemoryAppReport",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    mm_app_report_faces, ARRAY_SIZE( mm_app_report_faces ),
};

static const struct winrt_flat_face_entry mm_factory_faces[] =
{
    { &IID_IActivationFactory_g_, offsetof( struct mm_factory, vt_primary ) },
    { &IID_IMemoryManagerStatics_g, offsetof( struct mm_factory, vt_statics_report ) },
    { &IID_IMemoryManagerStatics_Real, offsetof( struct mm_factory, vt_statics ) },
    { &IID_IMemoryManagerStatics2_g, offsetof( struct mm_factory, vt_statics2 ) },
    { &IID_IMemoryManagerStatics3_g, offsetof( struct mm_factory, vt_statics3 ) },
};
static const struct winrt_type mm_factory_type =
{
    "Windows.System.MemoryManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    mm_factory_faces, ARRAY_SIZE( mm_factory_faces ),
};

BOOL WINAPI DllMain( HINSTANCE instance, DWORD reason, void *reserved )
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        winrt_obj_init_flat( &res_manager_inst.core, &res_manager_type, &res_manager_inst.vt_rm );
        res_manager_inst.core.tracker_face = res_manager_tracker_face;
        winrt_obj_init_flat( &res_loader_inst.core, &res_loader_type, &res_loader_inst.vt_loader );
        winrt_obj_init_flat( &rm_factory_inst.core, &rm_factory_type, &rm_factory_inst.vt_primary );
        rm_factory_inst.core.tracker_face = rm_factory_tracker_face;
        winrt_obj_init_flat( &rl_factory_inst.core, &rl_factory_type, &rl_factory_inst.vt_act );
        winrt_obj_init_flat( &map_factory_inst.core, &simple_factory_type, &map_factory_inst.vt_primary );
        winrt_obj_init_flat( &cand_factory_inst.core, &simple_factory_type, &cand_factory_inst.vt_primary );
        winrt_obj_init_flat( &named_factory_inst.core, &simple_factory_type, &named_factory_inst.vt_primary );
        winrt_obj_init_flat( &qual_factory_inst.core, &simple_factory_type, &qual_factory_inst.vt_primary );
        winrt_obj_init_flat( &memory_manager_inst.core, &memory_manager_type, &memory_manager_inst.vt_obj );
        winrt_obj_init_flat( &mm_app_report_inst.core, &mm_app_report_type, &mm_app_report_inst.vt_rep );
        winrt_obj_init_flat( &mm_factory.core, &mm_factory_type, &mm_factory.vt_primary );
        mm_factory.core.tracker_face = mm_factory_tracker_face;
        pri_core_object_init();
        resource_context_factory_init();
        resource_map_main_init();
        rm_map_view_init( &all_maps_view );
    }
    return TRUE;
}

/* ------------------------------------------------------------------ */
/* exports                                                             */
/* ------------------------------------------------------------------ */

HRESULT WINAPI DllCanUnloadNow(void)
{
    return S_FALSE;
}

HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID riid, void **out)
{
    FIXME("clsid %s, riid %s, out %p stub!\n", debugstr_guid(clsid), debugstr_guid(riid), out);
    return CLASS_E_CLASSNOTAVAILABLE;
}

static const WCHAR *mrtcore_tail( const WCHAR *name )
{
    static const WCHAR prefix[] = L"Microsoft.Windows.ApplicationModel.Resources.";
    size_t len = ARRAYSIZE( prefix ) - 1;

    return !wcsncmp( name, prefix, len ) ? name + len : NULL;
}

static void mrm_prearm_werfacade( void )
{
    static const GUID IID_IWerServices_local =
        { 0x0b378299, 0xcb24, 0x4ee1, { 0x95, 0xad, 0xfd, 0x54, 0x8a, 0xe3, 0x41, 0xd1 } };
    static const GUID IID_IManagedRuntimeServicesExtended_local =
        { 0x2f4bac61, 0x3ab9, 0x46a0, { 0x8d, 0x62, 0x1f, 0x3f, 0xf8, 0x80, 0x90, 0xfa } };
    static volatile LONG done;
    HMODULE hmod;
    HRESULT (WINAPI *pGetService)( const GUID *, void ** );
    IUnknown *ext = NULL, *wer = NULL;
    void **ext_vtbl, **wer_vtbl;
    DWORD old;

    if (InterlockedCompareExchange( &done, 0, 0 )) return;
    if (!(hmod = GetModuleHandleA( "mrt100.dll" ))) return;
    if (!(pGetService = (void *)GetProcAddress( hmod, "GetManagedRuntimeService" ))) return;
    if (SUCCEEDED(pGetService( &IID_IManagedRuntimeServicesExtended_local, (void **)&ext )) && ext &&
        SUCCEEDED(pGetService( &IID_IWerServices_local, (void **)&wer )) && wer)
    {
        ext_vtbl = *(void ***)ext;
        wer_vtbl = *(void ***)wer;
        if (ext_vtbl && wer_vtbl && wer_vtbl[3] && ext_vtbl[3] != wer_vtbl[3])
        {
            if (VirtualProtect( &ext_vtbl[3], sizeof(*ext_vtbl), PAGE_READWRITE, &old ))
            {
                ext_vtbl[3] = wer_vtbl[3];
                VirtualProtect( &ext_vtbl[3], sizeof(*ext_vtbl), old, &old );
            }
        }
        InterlockedExchange( &done, 1 );
    }
    if (ext) IUnknown_Release( ext );
    if (wer) IUnknown_Release( wer );
}

HRESULT WINAPI DllGetActivationFactory(HSTRING classid, void **factory)
{
    const WCHAR *buffer = WindowsGetStringRawBuffer( classid, NULL );
    const WCHAR *mrt = mrtcore_tail( buffer );

    TRACE("class %s, factory %p.\n", debugstr_hstring(classid), factory);

    mrm_prearm_werfacade();

    if (!factory) return E_POINTER;
    *factory = NULL;

    if (!wcscmp( buffer, RTCLASS_RESOURCECONTEXT ) || (mrt && !wcscmp( mrt, L"ResourceContext" )))
    {
        main_map.vt_map = res_map_vtbl;
        main_map.vt_map2 = res_map2_vtbl;
        main_map.vt_mapview = res_mapview_vtbl;
        main_map.vt_mapiter = res_mapiter_vtbl;
        *factory = (void *)&rc_factory_inst.vt_primary;
        return S_OK;
    }
    if (!wcscmp( buffer, RTCLASS_RESOURCEMANAGER ) || (mrt && !wcscmp( mrt, L"ResourceManager" )))
    {
        main_map.vt_map = res_map_vtbl;
        main_map.vt_map2 = res_map2_vtbl;
        main_map.vt_mapview = res_mapview_vtbl;
        main_map.vt_mapiter = res_mapiter_vtbl;
        *factory = (void *)&rm_factory_inst.vt_primary;
        return S_OK;
    }
    if (!wcscmp( buffer, RTCLASS_RESOURCEMAP ) || (mrt && !wcscmp( mrt, L"ResourceMap" )))
    {
        main_map.vt_map = res_map_vtbl;
        main_map.vt_map2 = res_map2_vtbl;
        main_map.vt_mapview = res_mapview_vtbl;
        main_map.vt_mapiter = res_mapiter_vtbl;
        *factory = (void *)&map_factory_inst.vt_primary;
        return S_OK;
    }
    if (!wcscmp( buffer, RTCLASS_RESOURCECANDIDATE ) || (mrt && !wcscmp( mrt, L"ResourceCandidate" )))
    {
        *factory = (void *)&cand_factory_inst.vt_primary;
        return S_OK;
    }
    if (mrt && !wcscmp( mrt, L"ResourceLoader" ))
    {
        main_map.vt_map = res_map_vtbl;
        main_map.vt_map2 = res_map2_vtbl;
        main_map.vt_mapview = res_mapview_vtbl;
        main_map.vt_mapiter = res_mapiter_vtbl;
        *factory = (void *)&rl_factory_inst.vt_act;
        return S_OK;
    }
    if (mrt && !wcscmp( mrt, L"KnownResourceQualifierName" ))
    {
        *factory = (void *)&qual_factory_inst.vt_primary;
        return S_OK;
    }
    if (!wcscmp( buffer, RTCLASS_NAMEDRESOURCE ))
    {
        *factory = (void *)&named_factory_inst.vt_primary;
        return S_OK;
    }
    if (!wcscmp( buffer, RTCLASS_RESOURCEQUALIFIER ))
    {
        *factory = (void *)&qual_factory_inst.vt_primary;
        return S_OK;
    }
    if (!wcscmp( buffer, RTCLASS_MEMORYMANAGER ))
    {
        TRACE( "MemoryManager activation -> factory %p\n", &mm_factory.vt_primary );
        *factory = (void *)&mm_factory.vt_primary;
        return S_OK;
    }

    FIXME("class %s not supported\n", debugstr_hstring(classid));
    return E_NOINTERFACE;
}
