/* WinRT Windows.UI.Xaml UWP activation factory dispatch (dynamic factory hash table)
 *
 * Copyright (C) 2026 Wine project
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
#include <string.h>
#include "uwp_private.h"

/* Phase E3/E4 close-out: the DllGetActivationFactory token dispatch table
 * lives in main.c.  The static FNV-1a factory index, dynamic 512-bucket chain
 * cache, excluded-name hash and WinUI3 allowlist semantics are intentionally
 * untouched (parity + perf). */

/* Phase A4e: dynamic activation factories are cache-lifetime heap objects
 * (one per requested runtime class) served through winrt_object.h flat cores.
 * The allocation wrapper keeps the historical struct uwp_class_factory as
 * its leading member so uwp_cf_from_any()'s range probe keeps addressing
 * the same layout; the core sits alongside it. */
struct uwp_dynamic_factory
{
    struct uwp_class_factory factory;
    struct winrt_obj core;
};

static const GUID *const uwp_dyn_factory_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry uwp_dyn_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct uwp_class_factory, IActivationFactory_iface ) },
};
static const struct winrt_type uwp_dyn_factory_type =
{
    "Windows.UI.Xaml.ActivationFactory",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    uwp_dyn_factory_reject_iids,
    ARRAY_SIZE( uwp_dyn_factory_reject_iids ),
    uwp_dyn_factory_faces,
    ARRAY_SIZE( uwp_dyn_factory_faces ),
};

/* Per-face copies of the shared class-factory vtbls: the trailing slots
 * stay the historical uwp_cf_* callbacks, while slots 0..2 route through the
 * dynamic factory's winrt_object flat core (canonical identity/agile arms,
 * fixed 2/1 refs) and fall back to uwp_cf_QI for class-specific faces,
 * tracker/FTM handling and unknown IIDs. */
static const void *dyn_cf_act_vtbl[16];
static const void *dyn_cf_comp_vtbl[64];
static const void *dyn_cf_comp_act_vtbl[64];
static const void *dyn_cf_statics_vtbl[64];
static const void *dyn_cf_dp_statics_vtbl[32];
static const void *dyn_cf_bitmap_image_factory_vtbl[16];
static const void *dyn_cf_input_scope_name_factory_vtbl[16];
static const void *dyn_cf_buttonbase_statics_vtbl[16];
static const void *dyn_cf_selector_statics_vtbl[16];
static const void *dyn_cf_uielement_statics_vtbl[128];
static const void *dyn_cf_uielement_routed_statics_vtbl[32];
static const void *dyn_cf_grid_statics_vtbl[24];
static const void *dyn_cf_winui_grid_statics_vtbl[24];
static const void *dyn_cf_focus_manager_statics_vtbl[16];
static const void *dyn_cf_binding_ops_statics_vtbl[8];
static const void *dyn_cf_thickness_helper_statics_vtbl[8];
static const void *dyn_cf_xaml_markup_helper_statics_vtbl[16];
static const void *dyn_cf_scp_native_vtbl[8];
static BOOL dyn_factory_vtbls_ready;

struct winrt_obj *uwp_dyn_factory_core( struct uwp_class_factory *factory )
{
    int i;
    struct uwp_class_factory *f;

    if (!factory) return NULL;
    AcquireSRWLockShared( &g_dyn_factories_lock );
    for (i = 0; i < g_dyn_factory_cnt; i++)
    {
        f = g_dyn_factories[i];
        if (f == factory)
        {
            struct uwp_dynamic_factory *df = (struct uwp_dynamic_factory *)f;
            ReleaseSRWLockShared( &g_dyn_factories_lock );
            return &df->core;
        }
    }
    ReleaseSRWLockShared( &g_dyn_factories_lock );
    return NULL;
}

static HRESULT WINAPI dyn_cf_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_class_factory *f = uwp_cf_from_any( iface );
    struct winrt_obj *core = uwp_dyn_factory_core( f );
    HRESULT hr;

    if (!out) return E_POINTER;
    if (!core) return uwp_cf_QI( (IActivationFactory *)iface, iid, out );
    hr = winrt_obj_qi( core, iface, iid, out );
    if (hr != E_NOINTERFACE) return hr;
    return uwp_cf_QI( (IActivationFactory *)iface, iid, out );
}

static ULONG WINAPI dyn_cf_AddRef( void *iface )
{
    struct winrt_obj *core = uwp_dyn_factory_core( uwp_cf_from_any( iface ) );
    if (!core) return uwp_cf_AddRef( (IActivationFactory *)iface );
    return winrt_obj_addref( core );
}

static ULONG WINAPI dyn_cf_Release( void *iface )
{
    struct winrt_obj *core = uwp_dyn_factory_core( uwp_cf_from_any( iface ) );
    if (!core) return uwp_cf_Release( (IActivationFactory *)iface );
    return winrt_obj_release( core );
}

void uwp_factories_objects_init( void )
{
#define DYN_CF_VTBL_INIT( dst, src )                    \
    do                                                  \
    {                                                   \
        memcpy( (dst), (src), sizeof(dst) );            \
        (dst)[0] = dyn_cf_QI;                           \
        (dst)[1] = dyn_cf_AddRef;                       \
        (dst)[2] = dyn_cf_Release;                      \
    } while (0)

    DYN_CF_VTBL_INIT( dyn_cf_act_vtbl, uwp_cf_act_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_comp_vtbl, uwp_cf_comp_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_comp_act_vtbl, uwp_cf_comp_act_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_statics_vtbl, uwp_cf_statics_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_dp_statics_vtbl, uwp_dp_statics_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_bitmap_image_factory_vtbl, uwp_bitmap_image_factory_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_input_scope_name_factory_vtbl, uwp_input_scope_name_factory_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_buttonbase_statics_vtbl, uwp_buttonbase_statics_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_selector_statics_vtbl, uwp_selector_statics_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_uielement_statics_vtbl, uwp_uielement_statics_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_uielement_routed_statics_vtbl, uwp_uielement_routed_statics_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_grid_statics_vtbl, uwp_grid_statics_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_winui_grid_statics_vtbl, winui_grid_statics_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_focus_manager_statics_vtbl, uwp_focus_manager_statics_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_binding_ops_statics_vtbl, binding_ops_statics_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_thickness_helper_statics_vtbl, thickness_helper_statics_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_xaml_markup_helper_statics_vtbl, xaml_markup_helper_statics_vtbl );
    DYN_CF_VTBL_INIT( dyn_cf_scp_native_vtbl, uwp_cf_scp_native_vtbl );
#undef DYN_CF_VTBL_INIT

    dyn_factory_vtbls_ready = TRUE;
}

static UINT32 xaml_factory_hash_fnv( const WCHAR *name )
{
    UINT32 h = 2166136261u;   /* FNV-1a 32-bit offset basis */
    for (; *name; name++)
    {
        h ^= (UINT32)*name;
        h *= 16777619u;       /* FNV-1a prime */
    }
    return h;
}

static BOOL WINAPI init_xaml_factory_hash( INIT_ONCE *once, void *param, void **ctx )
{
    size_t i;
    for (i = 0; i < xaml_static_factories_count; i++)
    {
        const struct xaml_static_factory *e = &xaml_static_factories[i];
        UINT32 h = xaml_factory_hash_fnv( e->name ) & (XAML_FACTORY_HASH_SIZE - 1);
        while (xaml_factory_hash[h])   /* linear probe; first insert wins */
            h = (h + 1) & (XAML_FACTORY_HASH_SIZE - 1);
        xaml_factory_hash[h] = e;
    }
    return TRUE;
}

/* O(1) probe of the built index.  Returns the singleton factory for a known static
 * class name, NULL when the class is not in the table (the caller then falls through to
 * the dynamic per-class-name factory). */
static IActivationFactory *xaml_lookup_static_factory( const WCHAR *name )
{
    const struct xaml_static_factory *e;
    UINT32 h;

    InitOnceExecuteOnce( &xaml_factory_hash_once, init_xaml_factory_hash, NULL, NULL );
    h = xaml_factory_hash_fnv( name ) & (XAML_FACTORY_HASH_SIZE - 1);
    while ((e = xaml_factory_hash[h]))
    {
        if (uwp_wstr_equal( e->name, name )) return e->factory;
        h = (h + 1) & (XAML_FACTORY_HASH_SIZE - 1);
    }
    return NULL;
}

/* Hash index for the class names excluded from dynamic per-class factories
 * (served by dedicated static factories instead).  One hash probe replaces
 * the 17-way wcscmp chain that ran on every dynamic factory request. */
static const WCHAR *const xaml_dyn_excluded_names[] =
{
    L"Windows.UI.Xaml.Application",
    L"Microsoft.UI.Xaml.Application",
    L"Windows.UI.Xaml.Window",
    L"Microsoft.UI.Xaml.Window",
    L"Windows.UI.Xaml.PropertyMetadata",
    L"Windows.UI.Xaml.DependencyProperty",
    L"Windows.UI.Xaml.ResourceDictionary",
    L"Microsoft.UI.Xaml.ResourceDictionary",
    L"Windows.UI.Xaml.SizeHelper",
    L"Windows.UI.Xaml.Data.PropertyChangedEventArgs",
    L"Microsoft.UI.Xaml.Data.PropertyChangedEventArgs",
    L"Windows.UI.Xaml.Interop.NotifyCollectionChangedEventArgs",
    L"Microsoft.UI.Xaml.Interop.NotifyCollectionChangedEventArgs",
    L"Windows.UI.Xaml.Data.CollectionViewSource",
    L"Windows.UI.Xaml.PropertyPath",
    L"Microsoft.UI.Xaml.PropertyPath",
    L"Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider",
};

#define XAML_DYN_EXCL_HASH_SIZE 64
static UINT32 g_xaml_dyn_excl_hash[XAML_DYN_EXCL_HASH_SIZE];
static INIT_ONCE g_xaml_dyn_excl_once = INIT_ONCE_STATIC_INIT;

static BOOL WINAPI init_xaml_dyn_excl_hash( INIT_ONCE *once, void *param, void **ctx )
{
    size_t i;

    for (i = 0; i < ARRAY_SIZE(xaml_dyn_excluded_names); i++)
    {
        UINT32 h = xaml_factory_hash_fnv( xaml_dyn_excluded_names[i] ) & (XAML_DYN_EXCL_HASH_SIZE - 1);
        while (g_xaml_dyn_excl_hash[h])
            h = (h + 1) & (XAML_DYN_EXCL_HASH_SIZE - 1);
        g_xaml_dyn_excl_hash[h] = (UINT32)i + 1;
    }
    return TRUE;
}

static BOOL xaml_dynamic_factory_excluded( const WCHAR *name )
{
    const WCHAR *e;
    UINT32 h;

    InitOnceExecuteOnce( &g_xaml_dyn_excl_once, init_xaml_dyn_excl_hash, NULL, NULL );
    h = xaml_factory_hash_fnv( name ) & (XAML_DYN_EXCL_HASH_SIZE - 1);
    while (g_xaml_dyn_excl_hash[h])
    {
        e = xaml_dyn_excluded_names[g_xaml_dyn_excl_hash[h] - 1];
        if (uwp_wstr_equal( e, name )) return TRUE;
        h = (h + 1) & (XAML_DYN_EXCL_HASH_SIZE - 1);
    }
    return FALSE;
}

static int *g_dyn_hash_next = NULL;
static int g_dyn_hash_head[512];
static BOOL g_dyn_hash_init = FALSE;

HRESULT uwp_get_dynamic_activation_factory( const WCHAR *buf, IActivationFactory **factory )
{
    int i;

    if (!buf || !factory) return E_NOINTERFACE;

    if ((uwp_wstr_prefix_equal( buf, L"Windows.UI.Xaml.", 16 ) ||
         uwp_wstr_prefix_equal( buf, L"Microsoft.UI.Xaml.", 18 )) &&
        !xaml_dynamic_factory_excluded( buf ))
    {
        UINT32 bucket = xaml_factory_hash_fnv( buf ) & 511;

        AcquireSRWLockShared( &g_dyn_factories_lock );
        if (g_dyn_hash_init)
        {
            for (i = g_dyn_hash_head[bucket]; i >= 0; i = g_dyn_hash_next[i])
            {
                if (uwp_wstr_equal( g_dyn_factory_names[i], buf ))
                {
                    *factory = &g_dyn_factories[i]->IActivationFactory_iface;
                    ReleaseSRWLockShared( &g_dyn_factories_lock );
                    return S_OK;
                }
            }
        }
        ReleaseSRWLockShared( &g_dyn_factories_lock );

        AcquireSRWLockExclusive( &g_dyn_factories_lock );
        if (!g_dyn_hash_init)
        {
            memset( g_dyn_hash_head, -1, sizeof(g_dyn_hash_head) );
            for (i = 0; i < g_dyn_factory_cnt; i++)
            {
                UINT32 b = xaml_factory_hash_fnv( g_dyn_factory_names[i] ) & 511;
                g_dyn_hash_next[i] = g_dyn_hash_head[b];
                g_dyn_hash_head[b] = i;
            }
            g_dyn_hash_init = TRUE;
        }
        for (i = g_dyn_hash_head[bucket]; i >= 0; i = g_dyn_hash_next[i])
        {
            if (uwp_wstr_equal( g_dyn_factory_names[i], buf ))
            {
                *factory = &g_dyn_factories[i]->IActivationFactory_iface;
                ReleaseSRWLockExclusive( &g_dyn_factories_lock );
                return S_OK;
            }
        }
        if (g_dyn_factory_cnt >= g_dyn_factory_cap)
        {
            int new_cap = g_dyn_factory_cap ? g_dyn_factory_cap * 2 : 64;
            struct uwp_class_factory **new_factories = realloc( g_dyn_factories, (size_t)new_cap * sizeof(*new_factories) );
            WCHAR **new_names = new_factories ? realloc( g_dyn_factory_names, (size_t)new_cap * sizeof(*new_names) ) : NULL;
            int *new_next = new_names ? realloc( g_dyn_hash_next, (size_t)new_cap * sizeof(*new_next) ) : NULL;
            if (new_factories) g_dyn_factories = new_factories;
            if (new_names) g_dyn_factory_names = new_names;
            if (new_next) g_dyn_hash_next = new_next;
            if (new_factories && new_names && new_next)
                g_dyn_factory_cap = new_cap;
        }
        if (g_dyn_factory_cnt < g_dyn_factory_cap)
        {
            struct uwp_dynamic_factory *df = calloc( 1, sizeof(*df) );
            struct uwp_class_factory *cf = df ? &df->factory : NULL;
            size_t len = wcslen( buf ) + 1;
            WCHAR *name_copy = cf ? malloc( len * sizeof(WCHAR) ) : NULL;
            if (cf && name_copy)
            {
                int idx = g_dyn_factory_cnt++;
                memcpy( name_copy, buf, len * sizeof(WCHAR) );
                cf->IActivationFactory_iface.lpVtbl = (const struct IActivationFactoryVtbl *)dyn_cf_act_vtbl;
                cf->IComposableFactory_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_comp_vtbl;
                cf->IComposableFactoryAct_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_comp_act_vtbl;
                cf->IStatics_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_statics_vtbl;
                cf->IDpStatics_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_dp_statics_vtbl;
                cf->IBitmapImageFactory_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_bitmap_image_factory_vtbl;
                cf->IFontFamilyFactory_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_font_family_comp_act_vtbl;
                cf->IInputScopeNameFactory_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_input_scope_name_factory_vtbl;
                cf->IButtonBaseStatics_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_buttonbase_statics_vtbl;
                cf->ISelectorStatics_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_selector_statics_vtbl;
                cf->IUIElementStatics_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_uielement_statics_vtbl;
                cf->IUIElementRoutedStatics_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_uielement_routed_statics_vtbl;
                cf->IGridStatics_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_grid_statics_vtbl;
                cf->IGridStatics_WinUI_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_winui_grid_statics_vtbl;
                cf->IFocusManagerStatics_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_focus_manager_statics_vtbl;
                cf->IBindingOpsStatics_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_binding_ops_statics_vtbl;
                cf->IThicknessHelperStatics_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_thickness_helper_statics_vtbl;
                cf->IXamlMarkupHelperStatics_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_xaml_markup_helper_statics_vtbl;
                cf->ISwapChainPanelNative2_iface.lpVtbl = (const struct IInspectableVtbl *)dyn_cf_scp_native_vtbl;
                cf->class_name = name_copy;
                cf->factory_flags = uwp_cf_compute_flags( name_copy );
                winrt_obj_init_flat_refs( &df->core, &uwp_dyn_factory_type,
                                          (void *)&cf->IActivationFactory_iface, 1 );
                g_dyn_factories[idx] = cf;
                g_dyn_factory_names[idx] = name_copy;
                g_dyn_hash_next[idx] = g_dyn_hash_head[bucket];
                g_dyn_hash_head[bucket] = idx;
                *factory = &cf->IActivationFactory_iface;
                ReleaseSRWLockExclusive( &g_dyn_factories_lock );
                return S_OK;
            }
            free( name_copy );
            free( df );
        }
        ReleaseSRWLockExclusive( &g_dyn_factories_lock );
    }

    return E_NOINTERFACE;
}

static BOOL xaml_winui3_class_allowed( const WCHAR *buf )
{
    return uwp_wstr_equal( buf, L"Windows.UI.Xaml.Controls.Grid" ) ||
           uwp_wstr_equal( buf, L"Windows.UI.Xaml.Controls.StackPanel" ) ||
           uwp_wstr_equal( buf, L"Windows.UI.Xaml.Controls.Panel" ) ||
           uwp_wstr_equal( buf, L"Windows.UI.Xaml.Controls.Border" ) ||
           uwp_wstr_equal( buf, L"Windows.UI.Xaml.Controls.Canvas" ) ||
           uwp_wstr_equal( buf, L"Windows.UI.Xaml.Controls.Button" ) ||
           uwp_wstr_equal( buf, L"Windows.UI.Xaml.Controls.TextBlock" ) ||
           uwp_wstr_equal( buf, L"Microsoft.UI.Xaml.Controls.Primitives.Popup" ) ||
           uwp_wstr_equal( buf, L"Microsoft.UI.Xaml.Controls.ProgressBar" ) ||
           uwp_wstr_equal( buf, L"Microsoft.UI.Xaml.Controls.ProgressRing" ) ||
           uwp_wstr_equal( buf, L"Microsoft.UI.Xaml.Controls.Primitives.RangeBase" ) ||
           uwp_wstr_equal( buf, L"Microsoft.UI.Xaml.DispatcherTimer" ) ||
           uwp_wstr_equal( buf, L"Windows.UI.Xaml.DispatcherTimer" ) ||
           uwp_wstr_equal( buf, L"Microsoft.UI.Xaml.Data.Binding" ) ||
           uwp_wstr_equal( buf, L"Microsoft.UI.Xaml.Media.Imaging.BitmapImage" ) ||
           uwp_wstr_equal( buf, L"Microsoft.UI.Xaml.Controls.ContentDialog" ) ||
           uwp_wstr_equal( buf, L"Microsoft.UI.Xaml.Controls.DataTemplateSelector" ) ||
           uwp_wstr_equal( buf, L"Microsoft.UI.Xaml.Controls.Page" ) ||
           uwp_wstr_equal( buf, L"Microsoft.UI.Xaml.Controls.Grid" ) ||
           uwp_wstr_equal( buf, L"Microsoft.UI.Xaml.Controls.StackPanel" ) ||
           uwp_wstr_equal( buf, L"Microsoft.UI.Xaml.Controls.Panel" ) ||
           uwp_wstr_equal( buf, L"Microsoft.UI.Xaml.Controls.SwapChainPanel" ) ||
           uwp_wstr_prefix_equal( buf, L"Microsoft.UI.Xaml.Automation.", 29 );
}

static HRESULT xaml_get_activation_factory_raw( const WCHAR *buf, IActivationFactory **factory )
{
    /* Fixed singleton factories resolved through the FNV-1a index (one hash probe) in
     * place of the old linear wcscmp chain.  A miss falls through to the dynamic
     * per-class-name factory below. */
    if (!buf || !factory) return E_NOINTERFACE;
    {
        IActivationFactory *sf = xaml_lookup_static_factory( buf );
        if (sf)
        {
            *factory = sf;
            return S_OK;
        }
    }

    /* For UWP apps, serve all Windows.UI.Xaml.* and Microsoft.UI.Xaml.* runtime classes with our UWP multi-iface element factory;
     * also serve core Windows.UI.Xaml.Controls panels/buttons so UWP controls use the layout/pointer engine. */
    if (!xaml_get_app_caps()->winui3 || xaml_winui3_class_allowed( buf ))
        return uwp_get_dynamic_activation_factory( buf, factory );

    return E_NOINTERFACE;
}

HRESULT uwp_get_activation_factory( HSTRING classid, IActivationFactory **factory )
{
    const WCHAR *buf = WindowsGetStringRawBuffer( classid, NULL );

    return xaml_get_activation_factory_raw( buf, factory );
}

/* Phase A4e registry/factory test hooks (test_WinrtCoreActivationRegistry). */
IActivationFactory * WINAPI uwp_test_static_factory_lookup( const WCHAR *name )
{
    return name ? xaml_lookup_static_factory( name ) : NULL;
}

HRESULT WINAPI uwp_test_dynamic_factory_lookup( const WCHAR *name, IActivationFactory **factory )
{
    return uwp_get_dynamic_activation_factory( name, factory );
}

HRESULT WINAPI uwp_test_get_activation_factory_raw( const WCHAR *name, IActivationFactory **factory )
{
    return xaml_get_activation_factory_raw( name, factory );
}

BOOL WINAPI uwp_test_dyn_factory_excluded( const WCHAR *name )
{
    return name ? xaml_dynamic_factory_excluded( name ) : FALSE;
}

BOOL WINAPI uwp_test_winui3_class_allowed( const WCHAR *name )
{
    return name ? xaml_winui3_class_allowed( name ) : FALSE;
}

/* out slots: [0] g_dyn_factory_cnt, [1] g_dyn_factory_cap, [2] dyn vtbl
 * copies init-ready flag, [3] entries carrying the dynamic flat core,
 * [4] 512-bucket chain built flag, [5] occupied buckets, [6] chain nodes. */
UINT32 WINAPI uwp_test_activation_registry_stats( UINT64 *out )
{
    int i, b, cores = 0, occupied = 0, chained = 0;
    UINT32 cnt, cap, hash_init;

    if (!out) return 0;
    AcquireSRWLockShared( &g_dyn_factories_lock );
    cnt = (UINT32)g_dyn_factory_cnt;
    cap = (UINT32)g_dyn_factory_cap;
    hash_init = g_dyn_hash_init ? 1 : 0;
    for (i = 0; i < g_dyn_factory_cnt; i++)
    {
        struct uwp_dynamic_factory *df = (struct uwp_dynamic_factory *)g_dyn_factories[i];
        if (df && df->core.type == &uwp_dyn_factory_type) cores++;
    }
    if (hash_init)
    {
        int idx;
        for (b = 0; b < 512; b++)
        {
            if (g_dyn_hash_head[b] < 0) continue;
            occupied++;
            for (idx = g_dyn_hash_head[b]; idx >= 0; idx = g_dyn_hash_next[idx]) chained++;
        }
    }
    ReleaseSRWLockShared( &g_dyn_factories_lock );

    out[0] = cnt;
    out[1] = cap;
    out[2] = dyn_factory_vtbls_ready ? 1 : 0;
    out[3] = (UINT64)cores;
    out[4] = hash_init;
    out[5] = (UINT64)occupied;
    out[6] = (UINT64)chained;
    return 7;
}

/* out slots: [0] type flags, [1] initial refs, [2] base points at the
 * canonical activation slot, [3] reject IID count, [4] flat face count,
 * [5] core uses uwp_dyn_factory_type, [6] flat face 0 is slot 0, [7] core
 * base non-NULL, [8] no per-instance tracker hook (legacy fallback owns it).
 * Returns 1 when iface resolves to a live dynamic factory core, else 0. */
UINT32 WINAPI uwp_test_dynamic_factory_core_info( const void *iface, UINT64 *out )
{
    struct uwp_class_factory *f;
    struct winrt_obj *core;

    if (!out) return 0;
    f = uwp_cf_from_any( (void *)iface );
    core = uwp_dyn_factory_core( f );
    if (!core)
    {
        memset( out, 0, 9 * sizeof(*out) );
        return 0;
    }
    out[0] = core->type->flags;
    out[1] = core->refs;
    out[2] = core->base == (void *)&f->IActivationFactory_iface ? 1 : 0;
    out[3] = core->type->reject_count;
    out[4] = core->type->flat_face_count;
    out[5] = core->type == &uwp_dyn_factory_type ? 1 : 0;
    out[6] = core->type->flat_faces && core->type->flat_faces[0].offset == 0 ? 1 : 0;
    out[7] = core->base ? 1 : 0;
    out[8] = core->tracker_face == NULL ? 1 : 0;
    return 1;
}


const GUID IID_IXamlType_WinUI3_g =
    { 0xd24219df, 0x7ec9, 0x57f1, { 0xa2, 0x7b, 0x6a, 0xf2, 0x51, 0xd9, 0xc5, 0xbc } };
const void *dp_changed_args_vtbl[] =
{
    dp_args_QI,
    dp_args_AddRef,
    dp_args_Release,
    dp_args_GetIids,
    dp_args_GetRuntimeClassName,
    dp_args_GetTrustLevel,
    dp_args_get_Property, /* 6: get_Property */
    dp_args_get_OldValue, /* 7: get_OldValue */
    dp_args_get_NewValue, /* 8: get_NewValue */
};
