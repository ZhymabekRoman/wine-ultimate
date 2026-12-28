/* WinRT Windows.UI.Xaml UWP Reflection & Property Extraction Helpers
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

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>
#include <excpt.h>
#include "wine/exception.h"
#include "private.h"
#include "uwp_private.h"
#include "dp_vsm_private.h"
#include "xbf_known_types.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

SRWLOCK xaml_meta_cache_lock = SRWLOCK_INIT;
INIT_ONCE xaml_meta_cache_once = INIT_ONCE_STATIC_INIT;
struct xaml_meta_cache_entry *xaml_meta_cache[XAML_META_CACHE_SIZE];

struct xaml_member_cache_entry
{
    WCHAR key[320];
    struct xaml_member *member;
    BOOL resolved;
    BOOL no_getter;
};
static SRWLOCK g_member_cache_lock = SRWLOCK_INIT;
static struct xaml_member_cache_entry g_member_cache[2048];

/* Dispatch instrumentation: distinct owner.prop keys observed by the custom
 * member setter.  FNV-64 hash table, no locking (profiling counters only). */
static ULONG64 g_set_key_hashes[4096];
static UINT64 g_set_key_unique;

void xaml_dispatch_stats_note_set_key( const WCHAR *owner, const WCHAR *prop )
{
    const WCHAR *p;
    ULONG64 h = 1469598103934665603ull;
    unsigned int idx, probe;

    xaml_dispatch_stats.set_member_key_lookups++;
    for (p = owner; p && *p; p++) h = (h ^ (UINT16)*p) * 1099511628211ull;
    h = (h ^ 0x2e) * 1099511628211ull; /* '.' separator */
    for (p = prop; p && *p; p++) h = (h ^ (UINT16)*p) * 1099511628211ull;
    idx = (unsigned int)(h & 4095);
    for (probe = 0; probe < 64; probe++)
    {
        unsigned int slot = (idx + probe) & 4095;
        if (!g_set_key_hashes[slot])
        {
            g_set_key_hashes[slot] = h ? h : 1;
            g_set_key_unique++;
            xaml_dispatch_stats.set_member_key_unique = g_set_key_unique;
            return;
        }
        if (g_set_key_hashes[slot] == h) return;
    }
}

BOOL uwp_get_custom_xaml_member( void *app_outer, const WCHAR *owner_type_name,
                                 const WCHAR *prop_name, void *target_obj, IInspectable **out_val )
{
    void *provider = NULL, *xaml_type = NULL;
    struct xaml_member *xm = NULL;
    HSTRING h_prop = NULL;
    WCHAR key[320];
    UINT32 h = 2166136261u;
    const WCHAR *p;
    unsigned int idx, probe;
    BOOL ok = FALSE, found_entry = FALSE, no_getter = FALSE;

    if (!out_val) return FALSE;
    *out_val = NULL;
    if (!app_outer || !owner_type_name || !owner_type_name[0] || !prop_name || !target_obj) return FALSE;

    swprintf( key, ARRAY_SIZE(key), L"%s.%s", owner_type_name, prop_name );
    for (p = key; *p; p++) h = (h ^ (UINT32)*p) * 16777619u;
    idx = h & 2047u;

    AcquireSRWLockShared( &g_member_cache_lock );
    for (probe = 0; probe < 32; probe++)
    {
        unsigned int slot = (idx + probe) & 2047u;
        if (!g_member_cache[slot].resolved) break;
        if (uwp_wstr_equal( g_member_cache[slot].key, key ))
        {
            found_entry = TRUE;
            no_getter = g_member_cache[slot].no_getter;
            xm = g_member_cache[slot].member;
            if (xm && !no_getter) IInspectable_AddRef( (IInspectable *)xm );
            break;
        }
    }
    ReleaseSRWLockShared( &g_member_cache_lock );

    if (found_entry && (no_getter || !xm))
        return FALSE;

    if (!found_entry)
    {
        if (FAILED(uwp_qi_metadata_provider( app_outer, &provider )) || !provider)
            return FALSE;
        xaml_type = uwp_provider_get_xaml_type_cached( (struct xaml_metadata_provider *)provider, owner_type_name );
        if (xaml_type)
        {
            struct xaml_type *xt = (struct xaml_type *)xaml_type;
            if (xt->lpVtbl->GetMember && SUCCEEDED(WindowsCreateString( prop_name, wcslen(prop_name), &h_prop )))
            {
                __TRY
                {
                    xt->lpVtbl->GetMember( xt, h_prop, &xm );
                }
                __EXCEPT_ALL { xm = NULL; }
                __ENDTRY;
                WindowsDeleteString( h_prop );
            }
            IInspectable_Release( (IInspectable *)xaml_type );
        }
        IInspectable_Release( (IInspectable *)provider );

        AcquireSRWLockExclusive( &g_member_cache_lock );
        for (probe = 0; probe < 32; probe++)
        {
            unsigned int slot = (idx + probe) & 2047u;
            if (!g_member_cache[slot].resolved || uwp_wstr_equal( g_member_cache[slot].key, key ))
            {
                if (!g_member_cache[slot].resolved)
                {
                    lstrcpynW( g_member_cache[slot].key, key, ARRAY_SIZE(g_member_cache[slot].key) );
                    g_member_cache[slot].member = xm;
                    if (xm) IInspectable_AddRef( (IInspectable *)xm );
                    g_member_cache[slot].no_getter = (xm == NULL || xm->lpVtbl->GetValue == NULL);
                    g_member_cache[slot].resolved = TRUE;
                }
                break;
            }
        }
        ReleaseSRWLockExclusive( &g_member_cache_lock );
    }

    if (xm)
    {
        if (xm->lpVtbl->GetValue)
        {
            HRESULT hr = E_FAIL;
            __TRY
            {
                hr = xm->lpVtbl->GetValue( xm, target_obj, out_val );
            }
            __EXCEPT_ALL { hr = E_FAIL; *out_val = NULL; }
            __ENDTRY;
            if (SUCCEEDED(hr) && *out_val)
                ok = TRUE;
            else if (hr == E_NOTIMPL)
            {
                AcquireSRWLockExclusive( &g_member_cache_lock );
                for (probe = 0; probe < 32; probe++)
                {
                    unsigned int slot = (idx + probe) & 2047u;
                    if (!g_member_cache[slot].resolved) break;
                    if (uwp_wstr_equal( g_member_cache[slot].key, key ))
                    {
                        g_member_cache[slot].no_getter = TRUE;
                        break;
                    }
                }
                ReleaseSRWLockExclusive( &g_member_cache_lock );
            }
        }
        IInspectable_Release( (IInspectable *)xm );
    }
    return ok;
}

/* Return TRUE when the member's type is a collection-shaped system type
 * (IVector`1/IVectorView`1/IMap`2/IBindableVector/ICollection`1/IList`1).
 * The generated XamlSystemBaseType stubs raise from IsCollection-style
 * probes, so the closed-generic full name is the safe discriminator
 * (r90/r91 lesson: element-type-qualified names carry the `1/`2 arity
 * marker).  The DXAML parser appends items to such members via the member
 * type's AddToVector / the collection's own IVector, never via
 * IXamlMember::SetValue, whose generated implementation routes into the
 * stringly-typed helper and throws NotImplementedException for typed
 * collections (Clock/Calculator wall #2). */
static BOOL uwp_type_name_is_collection( const WCHAR *name )
{
#define UWP_COLL_MARK(lit) uwp_wstr_prefix_equal( p, lit, ARRAY_SIZE(lit) - 1 )
    const WCHAR *p;

    if (!name) return FALSE;
    for (p = name; *p; p++)
    {
        switch (*p)
        {
        case 'I':
            if (UWP_COLL_MARK( L"IVector`1" ) || UWP_COLL_MARK( L"IVectorView`1" ) ||
                UWP_COLL_MARK( L"IMap`2" ) || UWP_COLL_MARK( L"IMapView`2" ) ||
                UWP_COLL_MARK( L"IBindableVector" ) || UWP_COLL_MARK( L"IBindableIterable" ) ||
                UWP_COLL_MARK( L"ICollection`1" ) || UWP_COLL_MARK( L"IList`1" ) ||
                UWP_COLL_MARK( L"IObservableVector`1" ))
                return TRUE;
            break;
        case 'L':
            if (UWP_COLL_MARK( L"List`1" )) return TRUE;
            break;
        case 'D':
            if (UWP_COLL_MARK( L"Dictionary`2" )) return TRUE;
            break;
        default:
            break;
        }
    }
#undef UWP_COLL_MARK
    return FALSE;
}

static BOOL uwp_xaml_member_type_is_collection( struct xaml_type *mt )
{
    HRESULT hr;
    HSTRING h_name = NULL;
    const WCHAR *name;
    BOOL ret = FALSE;

    if (!mt || !mt->lpVtbl->get_FullName) return FALSE;
    __TRY { hr = mt->lpVtbl->get_FullName( mt, &h_name ); }
    __EXCEPT_ALL { hr = E_FAIL; h_name = NULL; }
    __ENDTRY;
    if (FAILED(hr) || !h_name) return FALSE;
    name = WindowsGetStringRawBuffer( h_name, NULL );
    if (name) ret = uwp_type_name_is_collection( name );
    WindowsDeleteString( h_name );
    return ret;
}

static BOOL uwp_member_type_name_is_primitive_element( const WCHAR *mtn )
{
    return mtn && (uwp_wstr_equal( mtn, L"Double" ) || uwp_wstr_equal( mtn, L"Single" ) ||
                   uwp_wstr_equal( mtn, L"Int32" ) || uwp_wstr_equal( mtn, L"UInt32" ) ||
                   uwp_wstr_equal( mtn, L"Int64" ) || uwp_wstr_equal( mtn, L"UInt64" ) ||
                   uwp_wstr_equal( mtn, L"Boolean" ) || uwp_wstr_equal( mtn, L"String" ) ||
                   uwp_wstr_equal( mtn, L"Windows.UI.Xaml.GridLength" ) ||
                   uwp_wstr_equal( mtn, L"Windows.UI.Xaml.Thickness" ) ||
                   uwp_wstr_equal( mtn, L"Windows.UI.Xaml.CornerRadius" ));
}

enum uwp_member_plan_kind
{
    UWP_MEMBER_PLAN_NONE = 0,
    UWP_MEMBER_PLAN_FROM_STRING,
    UWP_MEMBER_PLAN_BOOL,
    UWP_MEMBER_PLAN_INT32,
    UWP_MEMBER_PLAN_DOUBLE,
    UWP_MEMBER_PLAN_STRING,
    UWP_MEMBER_PLAN_TIMESPAN,
};

/* Tier-1 plan cache: (interned IXamlType pointer, member-name hash) ->
 * resolved member/member type plus dispatch strategy.  Member names are
 * copied and compared to make hash collisions harmless.  Cache entries live
 * for the process lifetime (like xaml_meta_cache) and hold their own
 * references, so callers reuse the resolved faces without AddRef/Release. */
struct uwp_member_plan
{
    struct uwp_member_plan *next;
    void *xaml_type;
    ULONGLONG name_hash;
    WCHAR *name;
    struct xaml_member *member;
    struct xaml_type *member_type;
    unsigned int kind;
    BOOL is_collection;
    BOOL obj_type_mismatch;
    BOOL string_can_convert;
    unsigned char pane_slot;  /* 0 none, 1 Pane1/content slot, 2 Pane2/pane slot */
};

#define UWP_MEMBER_PLAN_BUCKETS 1024
static SRWLOCK g_member_plan_lock = SRWLOCK_INIT;
static struct uwp_member_plan *g_member_plans[UWP_MEMBER_PLAN_BUCKETS];

static ULONGLONG uwp_member_plan_name_hash( const WCHAR *prop )
{
    const WCHAR *p;
    ULONGLONG h = 1469598103934665603ull;

    for (p = prop; p && *p; p++) h = (h ^ (UINT16)*p) * 1099511628211ull;
    return h;
}

static unsigned int uwp_member_type_classify( const WCHAR *mtn )
{
    static const WCHAR nullable_bracket[] = L"System.Nullable`1[[";
    static const WCHAR nullable_short[] = L"System.Nullable`1<";
    WCHAR tn_unwrap[160];
    const WCHAR *inner = NULL;
    const WCHAR *end = NULL;
    const WCHAR *tn = mtn;

    if (mtn)
    {
        /* Nullable<T> members dispatch by their INNER
         * type.  Both live forms: the DP registration
         * carries the bracketed form System.Nullable`1[[T,
         * ...]] while the member's IXamlType.FullName
         * carries the short form System.Nullable`1<T>
         * (observed live on the clock: the Toolkit
         * Animation.Duration's FullName = System.Nullable`1<TimeSpan>).
         * The generated binder setter converts the boxed
         * primitive and rejects a raw string with
         * ArgumentException(value, "TimeSpan") — the
         * clock's Toolkit Animation Duration="0:0:0.2"
         * threw exactly that (16 E_INVALIDARGs per
         * gate). */
        const WCHAR *nb = uwp_wstr_substr( mtn, nullable_bracket );
        if (nb)
        {
            inner = nb + lstrlenW( nullable_bracket );
            end = uwp_wstr_chr( inner, L',' );
        }
        else
        {
            nb = uwp_wstr_substr( mtn, nullable_short );
            if (nb)
            {
                inner = nb + lstrlenW( nullable_short );
                end = uwp_wstr_chr( inner, L'>' );
            }
        }
    }
    if (inner)
    {
        size_t len = end ? (size_t)(end - inner) : wcslen( inner );
        if (len < ARRAY_SIZE( tn_unwrap ))
        {
            lstrcpynW( tn_unwrap, inner, (INT32)len + 1 );
            tn = tn_unwrap;
        }
    }
    TRACE( "uwp_set_custom_xaml_member member type tn=%s\n", debugstr_w( tn ) );

    if (tn && (uwp_wstr_equal( tn, L"Boolean" ) || uwp_wstr_equal( tn, L"System.Boolean" )))
        return UWP_MEMBER_PLAN_BOOL;
    if (tn && (uwp_wstr_equal( tn, L"Int32" ) || uwp_wstr_equal( tn, L"System.Int32" )))
        return UWP_MEMBER_PLAN_INT32;
    if (tn && (uwp_wstr_equal( tn, L"Double" ) || uwp_wstr_equal( tn, L"System.Double" )))
        return UWP_MEMBER_PLAN_DOUBLE;
    if (tn && (uwp_wstr_equal( tn, L"String" ) || uwp_wstr_equal( tn, L"System.String" )))
        return UWP_MEMBER_PLAN_STRING;
    if (tn && (uwp_wstr_equal( tn, L"TimeSpan" ) || uwp_wstr_equal( tn, L"System.TimeSpan" ) ||
               uwp_wstr_equal( tn, L"Windows.Foundation.TimeSpan" )))
        return UWP_MEMBER_PLAN_TIMESPAN;
    return UWP_MEMBER_PLAN_FROM_STRING;
}

static struct uwp_member_plan *uwp_member_plan_resolve( struct xaml_type *xt, const WCHAR *prop_name,
                                                        ULONGLONG hash )
{
    struct uwp_member_plan tmp;
    struct uwp_member_plan *entry = NULL, *existing = NULL;
    struct xaml_member *member = NULL;
    struct xaml_type *member_type = NULL;
    HSTRING h_prop = NULL;
    HRESULT gm_hr = E_FAIL, gt_hr = E_FAIL;
    unsigned int bucket = (unsigned int)(hash & (UWP_MEMBER_PLAN_BUCKETS - 1));
    size_t name_len = wcslen( prop_name );
    WCHAR *name_copy;

    memset( &tmp, 0, sizeof(tmp) );
    tmp.xaml_type = xt;
    tmp.name_hash = hash;

    if (xt->lpVtbl->GetMember &&
        SUCCEEDED(WindowsCreateString( prop_name, name_len, &h_prop )))
    {
        xaml_dispatch_stats.set_member_getmember_calls++;
        __TRY
        {
            gm_hr = xt->lpVtbl->GetMember( xt, h_prop, (struct xaml_member **)&member );
        }
        __EXCEPT_ALL { gm_hr = E_FAIL; member = NULL; }
        __ENDTRY;
        WindowsDeleteString( h_prop );
        if (SUCCEEDED(gm_hr) && member)
        {
            xaml_dispatch_stats.set_member_getmember_ok++;
            tmp.member = member;
        }
    }

    if (tmp.member)
    {
        struct xaml_member *xm = tmp.member;
        __TRY { gt_hr = xm->lpVtbl->get_Type( xm, (struct xaml_type **)&member_type ); }
        __EXCEPT_ALL { gt_hr = E_FAIL; member_type = NULL; }
        __ENDTRY;
        if (SUCCEEDED(gt_hr) && member_type)
        {
            struct xaml_type *mt = member_type;
            HSTRING h_mt = NULL;
            const WCHAR *mtn = NULL;

            tmp.member_type = member_type;
            tmp.string_can_convert = (mt->lpVtbl->CreateFromString != NULL);
            if (mt->lpVtbl->get_FullName)
            {
                HRESULT fn_hr = E_FAIL;
                __TRY { fn_hr = mt->lpVtbl->get_FullName( mt, &h_mt ); }
                __EXCEPT_ALL { fn_hr = E_FAIL; h_mt = NULL; }
                __ENDTRY;
                if (SUCCEEDED(fn_hr) && h_mt)
                    mtn = WindowsGetStringRawBuffer( h_mt, NULL );
            }
            if (mtn)
            {
                tmp.is_collection = uwp_type_name_is_collection( mtn );
                tmp.obj_type_mismatch = uwp_member_type_name_is_primitive_element( mtn );
            }
            tmp.kind = uwp_member_type_classify( mtn );
            if (h_mt) WindowsDeleteString( h_mt );
        }
    }

    {
        int prop_id = uwp_dp_name_id( prop_name );
        if (prop_id == UWP_DPID_Pane1) tmp.pane_slot = 1;
        else if (prop_id == UWP_DPID_Pane2) tmp.pane_slot = 2;
    }

    if (!(name_copy = calloc( name_len + 1, sizeof(WCHAR) )))
    {
        if (member) IInspectable_Release( (IInspectable *)member );
        if (member_type) IInspectable_Release( (IInspectable *)member_type );
        return NULL;
    }
    memcpy( name_copy, prop_name, (name_len + 1) * sizeof(WCHAR) );

    AcquireSRWLockExclusive( &g_member_plan_lock );
    for (entry = g_member_plans[bucket]; entry; entry = entry->next)
    {
        if (entry->xaml_type == xt && entry->name_hash == hash &&
            uwp_wstr_equal( entry->name, prop_name ))
        {
            existing = entry;
            break;
        }
    }
    if (!existing)
    {
        if ((entry = calloc( 1, sizeof(*entry) )))
        {
            *entry = tmp;
            entry->name = name_copy;
            entry->next = g_member_plans[bucket];
            if (entry->member) IInspectable_AddRef( (IInspectable *)entry->member );
            if (entry->member_type) IInspectable_AddRef( (IInspectable *)entry->member_type );
            IInspectable_AddRef( (IInspectable *)xt );
            g_member_plans[bucket] = entry;
        }
        else
        {
            free( name_copy );
        }
    }
    else
    {
        free( name_copy );
        entry = existing;
    }
    ReleaseSRWLockExclusive( &g_member_plan_lock );

    if (member) IInspectable_Release( (IInspectable *)member );
    if (member_type) IInspectable_Release( (IInspectable *)member_type );
    return entry;
}

static struct uwp_member_plan *uwp_member_plan_get( struct xaml_type *xt, const WCHAR *prop_name )
{
    ULONGLONG hash = uwp_member_plan_name_hash( prop_name );
    unsigned int bucket = (unsigned int)(hash & (UWP_MEMBER_PLAN_BUCKETS - 1));
    struct uwp_member_plan *entry;

    AcquireSRWLockShared( &g_member_plan_lock );
    for (entry = g_member_plans[bucket]; entry; entry = entry->next)
    {
        if (entry->xaml_type == xt && entry->name_hash == hash &&
            uwp_wstr_equal( entry->name, prop_name ))
        {
            xaml_dispatch_stats.set_member_plan_hits++;
            ReleaseSRWLockShared( &g_member_plan_lock );
            return entry;
        }
    }
    ReleaseSRWLockShared( &g_member_plan_lock );

    xaml_dispatch_stats.set_member_plan_misses++;
    return uwp_member_plan_resolve( xt, prop_name, hash );
}

/* Insert (key,item) into an IMap`2<Object,Object>-shaped collection. */
struct abi_winrt_map_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *This, REFIID riid, void **ppv );
    ULONG (WINAPI *AddRef)( void *This );
    ULONG (WINAPI *Release)( void *This );
    void *pad3_5[3];
    HRESULT (WINAPI *get_Size)( void *This, unsigned int *size );               /* slot 6 */
    HRESULT (WINAPI *GetView)( void *This, void **view );                       /* slot 7 */
    HRESULT (WINAPI *HasKey)( void *This, void *key, boolean *found );          /* slot 8 */
    HRESULT (WINAPI *Lookup)( void *This, void *key, void **value );            /* slot 9 */
    HRESULT (WINAPI *Insert)( void *This, void *key, void *item, boolean *replaced ); /* slot 10 */
};

static HRESULT xaml_append_to_winrt_vector( IInspectable *coll, IInspectable *item );

static HRESULT uwp_insert_into_winrt_map( IInspectable *coll, IInspectable *key, IInspectable *item )
{
    static const GUID IID_IMap_OO_WinUI =
        { 0x1c200999, 0x1a6d, 0x5f79, { 0xb6, 0x10, 0xf8, 0x5a, 0x2c, 0xd7, 0x77, 0xd8 } };
    static const GUID IID_IMap_OO_UWP =
        { 0x9f03235a, 0xf3e2, 0x5cbe, { 0x81, 0x22, 0x21, 0xf7, 0xf4, 0xda, 0xd6, 0xf6 } };
    static const GUID *const map_iids[] = { &IID_IMap_OO_WinUI, &IID_IMap_OO_UWP };
    unsigned int qi;

    if (!coll || !key || !item) return E_INVALIDARG;
    for (qi = 0; qi < ARRAY_SIZE(map_iids); qi++)
    {
        void *map = NULL;
        if (SUCCEEDED(IInspectable_QueryInterface( coll, map_iids[qi], &map )) && map)
        {
            const struct abi_winrt_map_vtbl *amap = (const struct abi_winrt_map_vtbl *)map;
            boolean replaced = FALSE;
            HRESULT hr = E_NOTIMPL;
            if (amap->Insert)
                hr = amap->Insert( map, key, item, &replaced );
            IUnknown_Release( (IUnknown *)map );
            return hr;
        }
    }
    return E_NOINTERFACE;
}

/* Fetch the collection stored on the member and add item to it.  System-
 * collection stubs (IVector`1<Object> etc.) route straight to the
 * collection's own IVector/IBindableVector Append — their AddToVector is
 * the stringly-typed helper that throws NotImplementedException for typed
 * collections.  User collection types add via their typed
 * IXamlType::AddToVector (DXAML parser semantics), with the collection's
 * own Append as fallback. */
static HRESULT uwp_custom_member_collection_append( struct xaml_member *xm, void *target_obj,
                                                    struct xaml_type *mt, IInspectable *item )
{
    IInspectable *coll = NULL;
    HRESULT hr = E_FAIL;

    if (!xm || !xm->lpVtbl->GetValue) return E_FAIL;
    __TRY { hr = xm->lpVtbl->GetValue( xm, target_obj, &coll ); }
    __EXCEPT_ALL { hr = E_FAIL; coll = NULL; }
    __ENDTRY;
    if (FAILED(hr) || !coll) return FAILED(hr) ? hr : E_FAIL;

    hr = E_NOTIMPL;
    if (mt && mt->lpVtbl->AddToVector && !uwp_xaml_member_type_is_collection( mt ))
    {
        __TRY { hr = mt->lpVtbl->AddToVector( mt, coll, item ); }
        __EXCEPT_ALL { hr = E_FAIL; }
        __ENDTRY;
    }
    if (FAILED(hr))
    {
        hr = xaml_append_to_winrt_vector( coll, item );
        if (FAILED(hr))
            hr = uwp_insert_into_winrt_map( coll, item, item );
    }
    IInspectable_Release( coll );
    return hr;
}

void uwp_set_custom_xaml_member( void *app_outer, const WCHAR *owner_type_name,
                                 const WCHAR *prop_name, void *target_obj, const WCHAR *str_val )
{
    void *provider = NULL, *xaml_type = NULL, *boxed_val = NULL;
    struct uwp_member_plan *plan = NULL;
    HSTRING h_val = NULL;
    HRESULT hr = E_FAIL;

    if (!app_outer || !owner_type_name || !prop_name || !target_obj || !str_val) return;
    xaml_dispatch_stats.set_member_calls++;
    xaml_dispatch_stats_note_set_key( owner_type_name, prop_name );
    if (FAILED(uwp_qi_metadata_provider( app_outer, &provider )) || !provider)
        return;

    TRACE( "uwp_set_custom_xaml_member enter owner=%s prop=%s str=%s\n",
           debugstr_w( owner_type_name ), debugstr_w( prop_name ), debugstr_w( str_val ) );
    xaml_type = uwp_provider_get_xaml_type_cached( (struct xaml_metadata_provider *)provider, owner_type_name );
    if (xaml_type)
    {
        plan = uwp_member_plan_get( (struct xaml_type *)xaml_type, prop_name );
        if (plan && plan->member && plan->member_type && plan->string_can_convert &&
            SUCCEEDED(WindowsCreateString( str_val, wcslen(str_val), &h_val )))
        {
            struct xaml_member *xm = plan->member;
            struct xaml_type *mt = plan->member_type;
            boolean is_attachable = FALSE;

            if (xm->lpVtbl->get_IsAttachable)
                xm->lpVtbl->get_IsAttachable( xm, &is_attachable );

            switch (plan->kind)
            {
            case UWP_MEMBER_PLAN_BOOL:
                if (!wcsicmp( str_val, L"True" ) || !wcsicmp( str_val, L"False" ))
                {
                    boxed_val = box_bool_value( !wcsicmp( str_val, L"True" ) ? TRUE : FALSE );
                    hr = boxed_val ? S_OK : E_FAIL;
                }
                break;
            case UWP_MEMBER_PLAN_INT32:
                boxed_val = box_int32_value( _wtoi( str_val ) );
                hr = boxed_val ? S_OK : E_FAIL;
                break;
            case UWP_MEMBER_PLAN_DOUBLE:
                boxed_val = box_double_value( wcstod( str_val, NULL ) );
                hr = boxed_val ? S_OK : E_FAIL;
                break;
            case UWP_MEMBER_PLAN_STRING:
                boxed_val = box_string_value( str_val );
                hr = boxed_val ? S_OK : E_FAIL;
                break;
            case UWP_MEMBER_PLAN_TIMESPAN:
            {
                TimeSpan ts = { 0 };
                const WCHAR *c1 = uwp_wstr_chr( str_val, L':' );
                if (c1)
                {
                    const WCHAR *c2 = uwp_wstr_chr( c1 + 1, L':' );
                    double h = wcstod( str_val, NULL );
                    double m = c2 ? wcstod( c1 + 1, NULL ) : 0.0;
                    double s = c2 ? wcstod( c2 + 1, NULL ) : wcstod( c1 + 1, NULL );
                    ts.Duration = (INT64)((h * 3600.0 + m * 60.0 + s) * 10000000.0);
                }
                else
                {
                    ts.Duration = (INT64)(wcstod( str_val, NULL ) * 10000000.0);
                }
                {
                    IPropertyValueStatics *pvs = uwp_get_property_value_statics();
                    if (pvs)
                        IPropertyValueStatics_CreateTimeSpan( pvs, ts, (IInspectable **)&boxed_val );
                }
                hr = boxed_val ? S_OK : E_FAIL;
                break;
            }
            case UWP_MEMBER_PLAN_FROM_STRING:
            default:
                __TRY { hr = mt->lpVtbl->CreateFromString( mt, h_val, &boxed_val ); }
                __EXCEPT_ALL { hr = E_FAIL; boxed_val = NULL; }
                __ENDTRY;
                if (FAILED(hr)) boxed_val = NULL;
                break;
            }

            if (plan->is_collection)
            {
                /* Collection-typed member: append the converted
                 * value via the member type's typed AddToVector
                 * (DXAML parser semantics); never SetValue, whose
                 * generated implementation throws for collections. */
                hr = uwp_custom_member_collection_append( xm, target_obj, mt,
                                                          (IInspectable *)boxed_val );
                TRACE( "IXamlMember collection append (%s.%s) -> hr %#lx\n",
                       debugstr_w(owner_type_name), debugstr_w(prop_name), hr );
            }
            else if (SUCCEEDED(hr) && boxed_val && xm->lpVtbl->SetValue)
            {
                __TRY { hr = xm->lpVtbl->SetValue( xm, target_obj, boxed_val ); }
                __EXCEPT_ALL { hr = E_FAIL; }
                __ENDTRY;
                if (FAILED(hr))
                    WARN( "IXamlMember::SetValue(%s.%s = %s) -> hr %#lx\n",
                          debugstr_w(owner_type_name), debugstr_w(prop_name),
                          debugstr_w(str_val), hr );
                else
                    TRACE( "IXamlMember::SetValue(%s.%s = %s) -> hr %#lx\n",
                           debugstr_w(owner_type_name), debugstr_w(prop_name),
                           debugstr_w(str_val), hr );
            }
            if (boxed_val) IInspectable_Release( (IInspectable *)boxed_val );
            WindowsDeleteString( h_val );
        }
        IInspectable_Release( (IInspectable *)xaml_type );
    }
    IInspectable_Release( (IInspectable *)provider );
}

BOOL uwp_set_custom_xaml_member_obj( void *app_outer, const WCHAR *owner_type_name,
                                     const WCHAR *prop_name, void *target_obj, void *val_obj )
{
    void *provider = NULL, *xaml_type = NULL;
    struct uwp_member_plan *plan = NULL;
    HRESULT hr = E_FAIL;
    BOOL ok = FALSE;

    if (!app_outer || !owner_type_name || !prop_name || !target_obj || !val_obj) return FALSE;
    xaml_dispatch_stats.set_member_obj_calls++;
    xaml_dispatch_stats_note_set_key( owner_type_name, prop_name );
    if (FAILED(uwp_qi_metadata_provider( app_outer, &provider )) || !provider)
        return FALSE;

    TRACE( "uwp_set_custom_xaml_member_obj enter owner=%s prop=%s val=%p\n",
           debugstr_w( owner_type_name ), debugstr_w( prop_name ), val_obj );

    xaml_type = uwp_provider_get_xaml_type_cached( (struct xaml_metadata_provider *)provider, owner_type_name );
    TRACE( "uwp_set_custom_xaml_member_obj type lookup (%s) -> %p\n", debugstr_w( owner_type_name ), xaml_type );
    if (xaml_type)
    {
        plan = uwp_member_plan_get( (struct xaml_type *)xaml_type, prop_name );
        if (plan && plan->member)
        {
            struct xaml_member *xm = plan->member;
            struct xaml_type *mt = plan->member_type;
            BOOL type_mismatch = FALSE, is_collection = plan->is_collection;

            if (!is_collection && mt && uwp_elem_from_any( val_obj ))
                type_mismatch = plan->obj_type_mismatch;

            if (is_collection)
            {
                /* Collection-typed member: append via the collection's
                 * own storage (typed AddToVector / IVector Append),
                 * never SetValue, whose generated implementation routes
                 * into the stringly-typed helper and throws for typed
                 * collections (Clock/Calculator wall #2).  mt must stay
                 * referenced through this call: the face is released
                 * only after the append below, never before — a release
                 * here let the CCW die and its memory be reused, so the
                 * stale slot-8 read hit a foreign face's QueryInterface
                 * thunk and faulted writing [0x30] (Camera e92fdada
                 * SharedLibrary __vtable_IUnknown.QueryInterface). */
                hr = uwp_custom_member_collection_append( xm, target_obj, mt,
                                                          (IInspectable *)val_obj );
                ok = SUCCEEDED(hr);
                TRACE( "IXamlMember collection append obj (%s.%s) -> hr %#lx\n",
                       debugstr_w(owner_type_name), debugstr_w(prop_name), hr );
            }
            else if (!type_mismatch && xm->lpVtbl->SetValue)
            {
                TRACE( "uwp_set_custom_xaml_member_obj dispatch(%s.%s) mismatch %d\n",
                       debugstr_w( owner_type_name ), debugstr_w( prop_name ), type_mismatch );
                __TRY
                {
                    hr = xm->lpVtbl->SetValue( xm, target_obj, val_obj );
                }
                __EXCEPT_ALL { hr = E_FAIL; }
                __ENDTRY;
                ok = SUCCEEDED(hr);
                TRACE( "IXamlMember::SetValueObj(%s.%s) -> hr %#lx\n",
                       debugstr_w(owner_type_name), debugstr_w(prop_name), hr );
                if (ok)
                {
                    /* Framework pane-slot storage (clock w130): the app
                     * binder's SetValue for framework control DPs like
                     * TwoPaneView.Pane1/Pane2 lands on the generated
                     * member, which real Windows backs with the DXAML
                     * property engine.  The wine element stores nothing,
                     * so the layout engine finds no pane subtrees and the
                     * view renders empty.  Mirror the framework storage:
                     * Pane1 fills the content slot, Pane2 the pane slot
                     * (arrange_two_pane_view reads both back); builtin
                     * storage stays authoritative for rendering. */
                    struct uwp_element *pel = uwp_elem_from_any( target_obj );
                    struct uwp_element *cel = uwp_elem_from_any( val_obj );
                    if (pel && uwp_is_two_pane_view( pel ) && plan->pane_slot)
                    {
                        IInspectable **slot = plan->pane_slot == 1 ? &pel->content : &pel->pane;
                        if (*slot != (IInspectable *)val_obj)
                        {
                            if (*slot) IInspectable_Release( *slot );
                            *slot = (IInspectable *)val_obj;
                            IInspectable_AddRef( (IInspectable *)val_obj );
                        }
                        if (cel)
                        {
                            cel->parent = pel;
                            cel->in_visual_tree = TRUE;
                        }
                    }
                }
            }
        }
        IInspectable_Release( (IInspectable *)xaml_type );
    }
    IInspectable_Release( (IInspectable *)provider );
    return ok;
}

/* Route an OBJECT-typed value carried by a KNOWN (builtin-id) XBF property
 * (pid carries the 0x8000 bit) into the app metadata provider's
 * IXamlMember::SetValue.  The builtin engine keeps its own element storage
 * for rendering; this additionally delivers the value to the app's generated
 * binder so app-side typed fields (e.g. a shell content-host slot) populate
 * like on real Windows, where DXAML drives every member through SetValue.
 * Generic: no-op unless the owner type is app-provided (no Windows.UI.Xaml./
 * Microsoft.UI.Xaml. prefix) and the provider actually serves the member;
 * x:Name is excluded (handled by the connector, not the member surface). */
BOOL uwp_xbf_route_known_prop( void *app_outer, const WCHAR *owner_cls,
                               WORD pid, void *target_obj, void *val_obj )
{
    const WCHAR *name;
    const WCHAR *effective_cls = owner_cls;

    if (!owner_cls || !owner_cls[0] || !target_obj || !val_obj) return FALSE;
    if (uwp_wstr_prefix_equal( owner_cls, L"Windows.UI.Xaml.", 16 ) ||
        uwp_wstr_prefix_equal( owner_cls, L"Microsoft.UI.Xaml.", 18 ))
    {
        /* Builtin-named element wrapping an app-provided component root
         * (the page/control class derives from a builtin base, so the wine
         * element carries the base class name).  The XBF-declared app class
         * recorded at root replacement is the real owner for the app binder:
         * on real Windows DXAML resolves the member against the runtime class
         * of the instance, not the wine-side element stub. */
        struct uwp_element *el = uwp_elem_from_any( target_obj );
        const WCHAR *app_cls = uwp_elem_app_class_name( el );
        if (!app_cls[0]) return FALSE;
        effective_cls = app_cls;
    }
    if (!(pid & 0x8000)) return FALSE;
    name = xbf_bprop_to_name( pid );
    if (!name || !name[0] || uwp_dp_name_id( name ) == UWP_DPID_Name) return FALSE;
    return uwp_set_custom_xaml_member_obj( app_outer ? app_outer : uwp_get_app_outer(),
                                           effective_cls, name, target_obj, val_obj );
}

/* Test hook: record the XBF-declared app class name on an element looked up
 * from its raw outer, mirroring what the root-replacement push does during a
 * component XBF exec. */
BOOL uwp_xbf_record_app_class( void *raw, const WCHAR *app_cls )
{
    struct uwp_element *el;

    if (!raw || !app_cls || !app_cls[0]) return FALSE;
    if (uwp_wstr_prefix_equal( app_cls, L"Windows.UI.Xaml.", 16 ) ||
        uwp_wstr_prefix_equal( app_cls, L"Microsoft.UI.Xaml.", 18 ))
        return FALSE;
    el = uwp_elem_from_any( raw );
    if (!el) return FALSE;
    uwp_elem_set_app_class_name( el, app_cls );
    return TRUE;
}

static HRESULT xaml_append_to_winrt_vector( IInspectable *coll, IInspectable *item )
{
    static const GUID IID_IVector_DO_refl =
        { 0x771b857e, 0xab5c, 0x5db8, { 0xa0, 0x21, 0x39, 0x7c, 0x92, 0xcd, 0xc4, 0x4c } };
    static const GUID *const vec_iids[] =
    {
        &IID_IVector_DO_refl,
        &IID_IVector_IInspectable_UWP,
        &IID_IBindableVector_UWP,
    };
    unsigned int qi;
    if (!coll || !item) return E_INVALIDARG;
    for (qi = 0; qi < ARRAY_SIZE(vec_iids); qi++)
    {
        void *vec = NULL;
        if (SUCCEEDED(IInspectable_QueryInterface( coll, vec_iids[qi], &vec )) && vec)
        {
            const struct abi_winrt_vector *avec = (const struct abi_winrt_vector *)vec;
            HRESULT hr = E_NOTIMPL;
            if (avec->lpVtbl->Append)
                hr = avec->lpVtbl->Append( vec, item );
            IUnknown_Release( (IUnknown *)vec );
            return hr;
        }
    }
    return E_NOINTERFACE;
}

BOOL uwp_add_custom_xaml_collection_item( void *app_outer, const WCHAR *owner_type_name,
                                          const WCHAR *prop_name, void *target_obj, void *item_obj )
{
    void *provider = NULL, *xaml_type = NULL, *member = NULL, *member_type = NULL;
    IInspectable *coll = NULL;
    HSTRING h_prop = NULL;
    HRESULT hr = E_FAIL;
    BOOL ok = FALSE;

    if (!app_outer || !owner_type_name || !prop_name || !target_obj || !item_obj) return FALSE;
    if (FAILED(uwp_qi_metadata_provider( app_outer, &provider )) || !provider)
        return FALSE;

    xaml_type = uwp_provider_get_xaml_type_cached( (struct xaml_metadata_provider *)provider, owner_type_name );
    if (xaml_type)
    {
        struct xaml_type *xt = (struct xaml_type *)xaml_type;
        if (xt->lpVtbl->GetMember && SUCCEEDED(WindowsCreateString( prop_name, wcslen(prop_name), &h_prop )))
        {
            HRESULT gm_hr = E_FAIL;
            __TRY
            {
                gm_hr = xt->lpVtbl->GetMember( xt, h_prop, (struct xaml_member **)&member );
            }
            __EXCEPT_ALL { gm_hr = E_FAIL; member = NULL; }
            __ENDTRY;
            if (SUCCEEDED(gm_hr) && member)
            {
                struct xaml_member *xm = (struct xaml_member *)member;
                if (xm->lpVtbl->GetValue && xm->lpVtbl->get_Type)
                {
                    BOOL target_is_coll = FALSE;
                    boolean is_attachable = FALSE;
                    struct uwp_element *tel = uwp_elem_from_any( target_obj );
                    if (xm->lpVtbl->get_IsAttachable)
                        xm->lpVtbl->get_IsAttachable( xm, &is_attachable );
                    if (is_attachable && (!tel || (tel->class_flags2 & (UWP_CF2_COLLECTION | UWP_CF2_ANIMATION_SET))))
                        target_is_coll = TRUE;
                    {
                        HRESULT gt_hr = E_FAIL;
                        __TRY { gt_hr = xm->lpVtbl->get_Type( xm, (struct xaml_type **)&member_type ); }
                        __EXCEPT_ALL { gt_hr = E_FAIL; member_type = NULL; }
                        __ENDTRY;
                        if (SUCCEEDED(gt_hr) && member_type && !target_is_coll)
                        {
                        struct xaml_type *mt = (struct xaml_type *)member_type;
                        HSTRING h_mt = NULL, h_tc = NULL;
                        if (mt->lpVtbl->get_FullName && SUCCEEDED(mt->lpVtbl->get_FullName( mt, &h_mt )) && h_mt &&
                            SUCCEEDED(IInspectable_GetRuntimeClassName( (IInspectable *)target_obj, &h_tc )) && h_tc)
                        {
                            const WCHAR *mtn = WindowsGetStringRawBuffer( h_mt, NULL );
                            const WCHAR *tcn = WindowsGetStringRawBuffer( h_tc, NULL );
                            if (mtn && tcn && (uwp_wstr_equal( mtn, tcn ) ||
                                               uwp_wstr_substr( tcn, L"Collection" ) || uwp_wstr_substr( tcn, L"AnimationSet" )))
                                target_is_coll = TRUE;
                        }
                        if (h_mt) WindowsDeleteString( h_mt );
                        if (h_tc) WindowsDeleteString( h_tc );
                        }
                    }
                    if (target_is_coll)
                    {
                        hr = E_FAIL;
                    }
                    else
                    {
                        __TRY
                        {
                            hr = xm->lpVtbl->GetValue( xm, target_obj, &coll );
                        }
                        __EXCEPT_ALL { hr = E_FAIL; coll = NULL; }
                        __ENDTRY;
                    }
                    if (SUCCEEDED(hr) && coll && member_type)
                    {
                        struct xaml_type *mt = (struct xaml_type *)member_type;
                        struct uwp_element *cel = uwp_elem_from_any( coll );
                        unsigned int before_cnt = 0;
                        if (cel && cel->children_coll)
                        {
                            struct uwp_vec_view *cv = CONTAINING_RECORD( cel->children_coll, struct uwp_vec_view, IInspectable_iface );
                            before_cnt = cv->count;
                        }
                        if (mt->lpVtbl->AddToVector)
                        {
                            __TRY
                            {
                                hr = mt->lpVtbl->AddToVector( mt, coll, item_obj );
                            }
                            __EXCEPT_ALL { hr = E_FAIL; }
                            __ENDTRY;
                            if (SUCCEEDED(hr) && cel && uwp_wstr_equal( cel->class_name, L"Windows.UI.Xaml.DependencyObjectCollection" ))
                            {
                                unsigned int after_cnt = 0;
                                if (cel->children_coll)
                                {
                                    struct uwp_vec_view *cv = CONTAINING_RECORD( cel->children_coll, struct uwp_vec_view, IInspectable_iface );
                                    after_cnt = cv->count;
                                }
                                if (after_cnt == before_cnt)
                                {
                                    HSTRING h_mtn = NULL;
                                    if (mt->lpVtbl->get_FullName) mt->lpVtbl->get_FullName( mt, &h_mtn );
                                    WARN( "AddToVector(%s.%s mt=%s) left DependencyObjectCollection count=%u unchanged; appending via IVector\n",
                                          debugstr_w(owner_type_name), debugstr_w(prop_name),
                                          h_mtn ? debugstr_w(WindowsGetStringRawBuffer( h_mtn, NULL )) : "(null)", after_cnt );
                                    if (h_mtn) WindowsDeleteString( h_mtn );
                                    hr = xaml_append_to_winrt_vector( coll, (IInspectable *)item_obj );
                                }
                            }
                            ok = SUCCEEDED(hr);
                            TRACE( "IXamlMember::AddToVector(%s.%s coll=%p item=%p) -> hr %#lx\n",
                                   debugstr_w(owner_type_name), debugstr_w(prop_name), coll, item_obj, hr );
                        }
                    }
                    if (member_type) IInspectable_Release( (IInspectable *)member_type );
                    if (coll) IInspectable_Release( coll );
                }
                IInspectable_Release( (IInspectable *)member );
            }
            WindowsDeleteString( h_prop );
        }
        IInspectable_Release( (IInspectable *)xaml_type );
    }
    IInspectable_Release( (IInspectable *)provider );
    return ok;
}

BOOL uwp_inspectable_to_string( IInspectable *obj, WCHAR *buf, int buf_cch )
{
    void *strable = NULL;

    if (!buf || buf_cch <= 0) return FALSE;
    buf[0] = 0;
    if (!obj || (ULONG_PTR)obj < 0x10000) return FALSE;

    if (uwp_unbox_string( obj, buf, buf_cch ) && buf[0])
        return TRUE;

    if (SUCCEEDED(IInspectable_QueryInterface( obj, &IID_IStringable_UWP, &strable )) && strable)
    {
        const struct abi_stringable *astr = (const struct abi_stringable *)strable;
        HSTRING hs = NULL;
        if (astr->lpVtbl->ToString && SUCCEEDED(astr->lpVtbl->ToString( strable, &hs )) && hs)
        {
            const WCHAR *s = WindowsGetStringRawBuffer( hs, NULL );
            if (s && s[0]) lstrcpynW( buf, s, buf_cch );
            WindowsDeleteString( hs );
        }
        IUnknown_Release( (IUnknown *)strable );
    }
    return buf[0] != 0;
}

static void uwp_vm_extract_nested_url( IInspectable *pval, const WCHAR *const *props, unsigned int count,
                                       WCHAR *out, size_t out_len, int depth );

static BOOL uwp_vm_extract_hstring_vec_first( IInspectable *pval, WCHAR *out, size_t out_len )
{
    static const GUID IID_IVector_HSTRING_UWP =
        { 0x98b9acc1, 0x4b56, 0x532e, { 0xac, 0x73, 0x03, 0xd5, 0x29, 0x1c, 0xca, 0x90 } };
    static const GUID IID_IVectorView_HSTRING_UWP =
        { 0x2f13c006, 0xa03a, 0x5f69, { 0xb0, 0x90, 0x75, 0xa4, 0x3e, 0x33, 0x42, 0x3e } };
    static const GUID IID_IIterable_HSTRING_UWP =
        { 0xe2fcc7c1, 0x3bfc, 0x5a0b, { 0xb2, 0xb0, 0x72, 0xe7, 0x69, 0xd1, 0xcb, 0x7e } };
    void *svec = NULL;
    if (!pval || !out || !out_len) return FALSE;
    if (SUCCEEDED(IInspectable_QueryInterface( pval, &IID_IVector_HSTRING_UWP, &svec )) ||
        SUCCEEDED(IInspectable_QueryInterface( pval, &IID_IVectorView_HSTRING_UWP, &svec )))
    {
        const struct abi_winrt_hstring_vector *ahvec = (const struct abi_winrt_hstring_vector *)svec;
        unsigned int sz = 0;
        HSTRING hs = NULL;
        if (ahvec->lpVtbl->get_Size && ahvec->lpVtbl->GetAt && SUCCEEDED(ahvec->lpVtbl->get_Size( svec, &sz )) && sz > 0 &&
            SUCCEEDED(ahvec->lpVtbl->GetAt( svec, 0, &hs )) && hs)
        {
            const WCHAR *raw = WindowsGetStringRawBuffer( hs, NULL );
            if (raw && raw[0]) lstrcpynW( out, raw, (int)out_len );
            WindowsDeleteString( hs );
        }
        IUnknown_Release( (IUnknown *)svec );
        if (out[0]) return TRUE;
    }
    if (SUCCEEDED(IInspectable_QueryInterface( pval, &IID_IIterable_HSTRING_UWP, &svec )) && svec)
    {
        const struct abi_winrt_iterable *ait = (const struct abi_winrt_iterable *)svec;
        void *iter = NULL;
        if (ait->lpVtbl->First && SUCCEEDED(ait->lpVtbl->First( svec, &iter )) && iter)
        {
            const struct abi_winrt_hstring_iterator *ahiter = (const struct abi_winrt_hstring_iterator *)iter;
            boolean has = FALSE;
            HSTRING hs = NULL;
            if (ahiter->lpVtbl->get_HasCurrent && SUCCEEDED(ahiter->lpVtbl->get_HasCurrent( iter, &has )) && has &&
                ahiter->lpVtbl->get_Current && SUCCEEDED(ahiter->lpVtbl->get_Current( iter, &hs )) && hs)
            {
                const WCHAR *raw = WindowsGetStringRawBuffer( hs, NULL );
                if (raw && raw[0]) lstrcpynW( out, raw, (int)out_len );
                WindowsDeleteString( hs );
            }
            IUnknown_Release( (IUnknown *)iter );
        }
        IUnknown_Release( (IUnknown *)svec );
        if (out[0]) return TRUE;
    }
    return FALSE;
}

static void uwp_vm_extract_val_url( IInspectable *pval, const WCHAR *const *props, unsigned int count,
                                    WCHAR *out, size_t out_len, int depth )
{
    double dv = 0.0;
    if (uwp_unbox_string( pval, out, out_len ))
        return;
    if (uwp_unbox_double( pval, &dv ) && dv > 0.0 && dv < 100000.0)
    {
        swprintf( out, out_len, L"%.1f", dv );
        return;
    }
    if (uwp_vm_extract_hstring_vec_first( pval, out, out_len ))
        return;
    uwp_vm_extract_nested_url( pval, props, count, out, out_len, depth );
}

static void uwp_vm_probe_xaml_members( IInspectable *vm, const WCHAR *cls,
                                       const WCHAR *const *props, unsigned int count,
                                       WCHAR *out, size_t out_len, int depth )
{
    unsigned int pi;
    if (!cls || !cls[0]) return;
    for (pi = 0; pi < count && !out[0]; pi++)
    {
        IInspectable *pval = NULL;
        if (uwp_get_custom_xaml_member( uwp_get_app_outer(), cls, props[pi], vm, &pval ) && pval)
        {
            uwp_vm_extract_val_url( pval, props, count, out, out_len, depth );
            IInspectable_Release( pval );
        }
    }
}

BOOL uwp_vm_query_string_prop_depth( IInspectable *vm, const WCHAR *const *props, unsigned int count,
                                     WCHAR *out, size_t out_len, int depth )
{
    HSTRING hcls = NULL;
    void *cpp = NULL;
    unsigned int pi;

    if (!vm || !out || !out_len) return FALSE;
    out[0] = 0;

    if (SUCCEEDED(IInspectable_GetRuntimeClassName( vm, &hcls )) && hcls)
    {
        uwp_vm_probe_xaml_members( vm, WindowsGetStringRawBuffer( hcls, NULL ), props, count, out, out_len, depth );
        WindowsDeleteString( hcls );
    }
    if (!out[0] && SUCCEEDED(IInspectable_QueryInterface( vm, &IID_ICustomPropertyProvider_UWP, &cpp )) && cpp)
    {
        const struct abi_custom_property_provider *acpp = (const struct abi_custom_property_provider *)cpp;
        if (acpp->lpVtbl->get_Type)
        {
            TypeName tn = {0};
            if (SUCCEEDED(acpp->lpVtbl->get_Type( cpp, &tn )) && tn.Name)
            {
                WCHAR tcls[256] = {0};
                WCHAR *comma;
                const WCHAR *raw = WindowsGetStringRawBuffer( tn.Name, NULL );
                if (raw) lstrcpynW( tcls, raw, ARRAY_SIZE(tcls) );
                comma = uwp_wstr_chr( tcls, ',' );
                if (comma) *comma = 0;
                uwp_vm_probe_xaml_members( vm, tcls, props, count, out, out_len, depth );
                WindowsDeleteString( tn.Name );
            }
        }
        for (pi = 0; pi < count && !out[0]; pi++)
        {
            HSTRING hp = NULL;
            void *cp = NULL;
            if (acpp->lpVtbl->GetCustomProperty && SUCCEEDED(WindowsCreateString( props[pi], wcslen(props[pi]), &hp )) && hp)
            {
                if (SUCCEEDED(acpp->lpVtbl->GetCustomProperty( cpp, hp, &cp )) && cp)
                {
                    const struct abi_custom_property *acp = (const struct abi_custom_property *)cp;
                    IInspectable *pval = NULL;
                    if (acp->lpVtbl->GetValue && SUCCEEDED(acp->lpVtbl->GetValue( cp, vm, &pval )) && pval)
                    {
                        uwp_vm_extract_val_url( pval, props, count, out, out_len, depth );
                        IInspectable_Release( pval );
                    }
                    IUnknown_Release( (IUnknown *)cp );
                }
                WindowsDeleteString( hp );
            }
        }
        IUnknown_Release( (IUnknown *)cpp );
    }
    return out[0] != 0;
}

static void uwp_vm_extract_nested_url( IInspectable *pval, const WCHAR *const *props, unsigned int count,
                                       WCHAR *out, size_t out_len, int depth )
{
    static const WCHAR *const nested_url_props[] =
        { L"Url", L"Uri", L"ImageUrl", L"ImageUri", L"Source", L"AbsoluteUri", L"RawUri", L"Location", L"Path",
          L"UriString", L"UrlString", L"ImageSource", L"BitmapImage", L"ImageLinkUri", L"PrimaryImageUrl",
          L"TileImage", L"RequestedImage", L"CurrentImage", L"DefaultImage", L"BackgroundImage", L"ForegroundImage",
          L"SmallLogoImage", L"Icon", L"Image", L"Images" };
    struct uwp_element *pel = uwp_elem_from_any( pval );
    IInspectable *items[6];
    unsigned int cnt, i;

    if (uwp_elem_image_src( pel )[0])
    {
        lstrcpynW( out, uwp_elem_image_src( pel ), out_len );
        return;
    }
    uwp_extract_uri_string( pval, out, out_len );
    if (out[0] || depth <= 0) return;

    cnt = uwp_winrt_vec_snapshot( pval, items, ARRAY_SIZE(items) );
    for (i = 0; i < cnt; i++)
    {
        if (!out[0] && !uwp_unbox_string( items[i], out, out_len ))
        {
            if (props && count > 0)
                uwp_vm_query_string_prop_depth( items[i], props, count, out, out_len, depth - 1 );
            if (!out[0] && props != nested_url_props)
                uwp_vm_query_string_prop_depth( items[i], nested_url_props, ARRAY_SIZE(nested_url_props),
                                                out, out_len, depth - 1 );
        }
        IInspectable_Release( items[i] );
    }
    if (!out[0] && cnt == 0)
    {
        if (props && count > 0)
            uwp_vm_query_string_prop_depth( pval, props, count, out, out_len, depth - 1 );
        if (!out[0] && props != nested_url_props)
            uwp_vm_query_string_prop_depth( pval, nested_url_props, ARRAY_SIZE(nested_url_props), out, out_len, depth - 1 );
    }
}

BOOL uwp_vm_query_string_prop( IInspectable *vm, const WCHAR *const *props, unsigned int count,
                               WCHAR *out, size_t out_len )
{
    return uwp_vm_query_string_prop_depth( vm, props, count, out, out_len, 0 );
}

static UINT32 xaml_meta_hash( const WCHAR *s )
{
    UINT32 h = 2166136261u;
    for (; *s; s++)
    {
        h ^= (UINT32)*s;
        h *= 16777619u;
    }
    return h;
}

static SRWLOCK g_ct_weak_lock = SRWLOCK_INIT;

struct xaml_ct_weak_ctrl
{
    LONG ref;
    struct xaml_cached_type *obj;
};

struct xaml_ct_weak_ref
{
    const IWeakReferenceVtbl *lpVtbl;
    LONG ref;
    struct xaml_ct_weak_ctrl *ctrl;
};

static void xaml_ct_weak_ctrl_release( struct xaml_ct_weak_ctrl *ctrl )
{
    if (ctrl && !InterlockedDecrement( &ctrl->ref ))
        free( ctrl );
}

/* Phase D7: trailing winrt_object cores behind the frozen cached-type and
 * weak-reference layouts.  The leading raw vtbl slots keep their historical
 * offsets and the core lives after the unchanged struct, so no layout change
 * reaches uwp_xbf.h. */
struct xaml_ct_object
{
    struct xaml_cached_type type;
    struct winrt_obj core;
};

struct xaml_ct_weak_ref_object
{
    struct xaml_ct_weak_ref wr;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry xaml_cached_type_faces[] =
{
    { &IID_IXamlType_UWP_g, offsetof( struct xaml_cached_type, lpVtbl ) },
    { &IID_IXamlType_WinUI3_g, offsetof( struct xaml_cached_type, lpVtbl_winui3 ) },
    { &IID_IWeakReferenceSource_local, offsetof( struct xaml_cached_type, lpVtbl_weak_src ) },
};
/* The legacy cached-type QI has no tracker arm; keep declining it explicitly. */
static const GUID *const xaml_cached_type_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
};

static void WINAPI xaml_cached_type_destroy( struct winrt_obj *obj )
{
    struct xaml_ct_object *o = CONTAINING_RECORD( obj, struct xaml_ct_object, core );
    struct xaml_cached_type *t = &o->type;
    struct xaml_ct_weak_ctrl *ctrl;

    AcquireSRWLockExclusive( &g_ct_weak_lock );
    ctrl = t->weak_ctrl;
    t->weak_ctrl = NULL;
    if (ctrl) ctrl->obj = NULL;
    ReleaseSRWLockExclusive( &g_ct_weak_lock );
    xaml_ct_weak_ctrl_release( ctrl );
    free( t->full_name );
    free( t->base_name );
    free( o );
}

static const struct winrt_type xaml_cached_type_type =
{
    "Windows.UI.Xaml.Markup.IXamlType",
    NULL, 0, /* faces unused for flat types */
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, /* activate */
    xaml_cached_type_destroy,
    xaml_cached_type_reject_iids, ARRAY_SIZE( xaml_cached_type_reject_iids ),
    xaml_cached_type_faces, ARRAY_SIZE( xaml_cached_type_faces ),
};

static const struct winrt_flat_face_entry xaml_ct_weak_ref_faces[] =
{
    { &IID_IWeakReference_local, offsetof( struct xaml_ct_weak_ref, lpVtbl ) },
};
/* The weak reference is IUnknown-shaped only (no IInspectable arm) and has
 * no tracker arm; reject both before the kernel's identity arms. */
static const GUID *const xaml_ct_weak_ref_reject_iids[] =
{
    &IID_IInspectable,
    &IID_IReferenceTracker_wine,
};

static void WINAPI xaml_ct_weak_ref_destroy( struct winrt_obj *obj )
{
    struct xaml_ct_weak_ref_object *o =
        CONTAINING_RECORD( obj, struct xaml_ct_weak_ref_object, core );

    xaml_ct_weak_ctrl_release( o->wr.ctrl );
    free( o );
}

static const struct winrt_type xaml_ct_weak_ref_type =
{
    "Windows.Foundation.IWeakReference",
    NULL, 0, /* faces unused for flat types */
    WINRT_FLAG_FLAT,
    NULL, /* activate */
    xaml_ct_weak_ref_destroy,
    xaml_ct_weak_ref_reject_iids, ARRAY_SIZE( xaml_ct_weak_ref_reject_iids ),
    xaml_ct_weak_ref_faces, ARRAY_SIZE( xaml_ct_weak_ref_faces ),
};

static inline struct winrt_obj *xaml_ct_core_of( struct xaml_cached_type *t )
{
    return &CONTAINING_RECORD( t, struct xaml_ct_object, type )->core;
}

static inline struct xaml_ct_weak_ref_object *xaml_ct_wr_object( IWeakReference *iface )
{
    struct xaml_ct_weak_ref *wr =
        CONTAINING_RECORD( iface, struct xaml_ct_weak_ref, lpVtbl );
    return CONTAINING_RECORD( wr, struct xaml_ct_weak_ref_object, wr );
}

static inline struct xaml_cached_type *xaml_ct_from_uwp( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_cached_type, lpVtbl );
}

static inline struct xaml_cached_type *xaml_ct_from_winui3( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_cached_type, lpVtbl_winui3 );
}

static inline struct xaml_cached_type *xaml_ct_from_weak_src( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_cached_type, lpVtbl_weak_src );
}

static HRESULT WINAPI xaml_ct_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct xaml_cached_type *t = xaml_ct_from_uwp( iface );
    return winrt_obj_qi( xaml_ct_core_of( t ), iface, iid, out );
}

static ULONG WINAPI xaml_ct_AddRef( void *iface )
{
    return winrt_obj_addref( xaml_ct_core_of( xaml_ct_from_uwp( iface ) ) );
}

static ULONG WINAPI xaml_ct_Release( void *iface )
{
    /* Singleton-cached in xaml_meta_cache for process lifetime; ref stays >= 1 */
    return winrt_obj_release( xaml_ct_core_of( xaml_ct_from_uwp( iface ) ) );
}

static HRESULT WINAPI xaml_ct_winui3_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct xaml_cached_type *t = xaml_ct_from_winui3( iface );
    return winrt_obj_qi( xaml_ct_core_of( t ), iface, iid, out );
}

static ULONG WINAPI xaml_ct_winui3_AddRef( void *iface )
{
    return winrt_obj_addref( xaml_ct_core_of( xaml_ct_from_winui3( iface ) ) );
}

static ULONG WINAPI xaml_ct_winui3_Release( void *iface )
{
    return winrt_obj_release( xaml_ct_core_of( xaml_ct_from_winui3( iface ) ) );
}

static HRESULT WINAPI xaml_ct_wr_QI( IWeakReference *iface, REFIID iid, void **out )
{
    struct xaml_ct_weak_ref_object *o = xaml_ct_wr_object( iface );
    return winrt_obj_qi( &o->core, iface, iid, out );
}

static ULONG WINAPI xaml_ct_wr_AddRef( IWeakReference *iface )
{
    return winrt_obj_addref( &xaml_ct_wr_object( iface )->core );
}

static ULONG WINAPI xaml_ct_wr_Release( IWeakReference *iface )
{
    return winrt_obj_release( &xaml_ct_wr_object( iface )->core );
}

static HRESULT WINAPI xaml_ct_wr_Resolve( IWeakReference *iface, REFIID iid, IInspectable **out )
{
    struct xaml_ct_weak_ref_object *o = xaml_ct_wr_object( iface );
    struct xaml_ct_weak_ref *wr = &o->wr;
    struct xaml_cached_type *obj = NULL;
    HRESULT hr;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!wr->ctrl) return S_OK;
    AcquireSRWLockShared( &g_ct_weak_lock );
    obj = wr->ctrl->obj;
    if (obj)
    {
        struct winrt_obj *core = xaml_ct_core_of( obj );
        LONG cur = core->refs;
        while (cur > 0)
        {
            if (InterlockedCompareExchange( &core->refs, cur + 1, cur ) == cur)
                break;
            cur = core->refs;
        }
        if (cur <= 0) obj = NULL;
    }
    ReleaseSRWLockShared( &g_ct_weak_lock );
    if (!obj) return S_OK;
    hr = xaml_ct_QueryInterface( &obj->lpVtbl, iid, (void **)out );
    xaml_ct_Release( &obj->lpVtbl );
    return hr;
}

static const struct IWeakReferenceVtbl xaml_ct_weak_ref_vtbl =
{
    xaml_ct_wr_QI,
    xaml_ct_wr_AddRef,
    xaml_ct_wr_Release,
    xaml_ct_wr_Resolve,
};

static HRESULT WINAPI xaml_ct_wrs_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct xaml_cached_type *t = xaml_ct_from_weak_src( iface );
    return winrt_obj_qi( xaml_ct_core_of( t ), iface, iid, out );
}

static ULONG WINAPI xaml_ct_wrs_AddRef( void *iface )
{
    return winrt_obj_addref( xaml_ct_core_of( xaml_ct_from_weak_src( iface ) ) );
}

static ULONG WINAPI xaml_ct_wrs_Release( void *iface )
{
    return winrt_obj_release( xaml_ct_core_of( xaml_ct_from_weak_src( iface ) ) );
}

static HRESULT WINAPI xaml_ct_wrs_GetWeakReference( void *iface, IWeakReference **out )
{
    struct xaml_cached_type *t = xaml_ct_from_weak_src( iface );
    struct xaml_ct_weak_ctrl *ctrl;
    struct xaml_ct_weak_ref_object *wr;
    if (!out) return E_POINTER;
    *out = NULL;
    AcquireSRWLockExclusive( &g_ct_weak_lock );
    ctrl = t->weak_ctrl;
    if (!ctrl)
    {
        ctrl = calloc( 1, sizeof(*ctrl) );
        if (!ctrl)
        {
            ReleaseSRWLockExclusive( &g_ct_weak_lock );
            return E_OUTOFMEMORY;
        }
        ctrl->ref = 1;
        ctrl->obj = t;
        t->weak_ctrl = ctrl;
    }
    InterlockedIncrement( &ctrl->ref );
    ReleaseSRWLockExclusive( &g_ct_weak_lock );
    wr = calloc( 1, sizeof(*wr) );
    if (!wr)
    {
        xaml_ct_weak_ctrl_release( ctrl );
        return E_OUTOFMEMORY;
    }
    wr->wr.lpVtbl = &xaml_ct_weak_ref_vtbl;
    wr->wr.ref = 1;
    wr->wr.ctrl = ctrl;
    winrt_obj_init_flat( &wr->core, &xaml_ct_weak_ref_type, (void *)&wr->wr.lpVtbl );
    *out = (IWeakReference *)&wr->wr;
    return S_OK;
}

static const void *xaml_cached_type_wrs_vtbl[] =
{
    xaml_ct_wrs_QueryInterface,
    xaml_ct_wrs_AddRef,
    xaml_ct_wrs_Release,
    xaml_ct_wrs_GetWeakReference,
};

static HRESULT WINAPI xaml_ct_GetIids( void *iface, ULONG *cnt, IID **iids )
{
    if (cnt) *cnt = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI xaml_ct_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Markup.IXamlType", 32, name );
}

static HRESULT WINAPI xaml_ct_GetTrustLevel( void *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}

static HRESULT xaml_metadata_cache_get_type( const WCHAR *full_name, void **out );

static HRESULT WINAPI xaml_ct_get_NullPtr( void *iface, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}

static HRESULT WINAPI xaml_ct_get_BaseType( void *iface, void **out )
{
    struct xaml_cached_type *t = xaml_ct_from_uwp( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (!t->base_name) return S_OK;
    return xaml_metadata_cache_get_type( t->base_name, out );
}

static HRESULT WINAPI xaml_ct_get_False( void *iface, boolean *out )
{
    if (out) *out = FALSE;
    return S_OK;
}

static HRESULT WINAPI xaml_ct_get_True( void *iface, boolean *out )
{
    if (out) *out = TRUE;
    return S_OK;
}

static HRESULT WINAPI xaml_ct_get_FullName( void *iface, HSTRING *name )
{
    struct xaml_cached_type *t = xaml_ct_from_uwp( iface );
    if (!name) return E_POINTER;
    return WindowsCreateString( t->full_name, wcslen( t->full_name ), name );
}

static HRESULT WINAPI xaml_ct_get_Name( void *iface, HSTRING *name )
{
    struct xaml_cached_type *t = xaml_ct_from_uwp( iface );
    if (!name) return E_POINTER;
    return WindowsCreateString( t->short_name, wcslen( t->short_name ), name );
}

static HRESULT WINAPI xaml_ct_ActivateInstance( void *iface, IInspectable **instance )
{
    struct xaml_cached_type *t = xaml_ct_from_uwp( iface );
    HRESULT hr;
    if (!instance) return E_POINTER;
    *instance = NULL;
    hr = uwp_element_create( t->full_name, NULL, NULL, (void **)instance );
    if (SUCCEEDED(hr) && *instance) return hr;
    {
        HSTRING h_cls = NULL;
        if (SUCCEEDED(WindowsCreateString( t->full_name, wcslen( t->full_name ), &h_cls )))
        {
            hr = RoActivateInstance( h_cls, instance );
            WindowsDeleteString( h_cls );
        }
    }
    return hr;
}

static HRESULT WINAPI xaml_ct_CreateFromString( void *iface, HSTRING input, void **value )
{
    if (value) *value = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI xaml_ct_GetMember( void *iface, HSTRING name, struct xaml_member **member )
{
    if (member) *member = NULL;
    return S_OK;
}

static HRESULT WINAPI xaml_ct_RunInitializer( void *iface )
{
    return S_OK;
}

static HRESULT WINAPI xaml_ct_get_UnderlyingType( void *iface, TypeName *type )
{
    struct xaml_cached_type *t = xaml_ct_from_uwp( iface );
    if (!type) return E_POINTER;
    type->Kind = TypeKind_Metadata;
    return WindowsCreateString( t->full_name, wcslen( t->full_name ), &type->Name );
}

static HRESULT WINAPI xaml_ct_AddToVector( void *iface, IInspectable *instance, IInspectable *value )
{
    HRESULT hr = xaml_append_to_winrt_vector( instance, value );
    return (hr == E_NOINTERFACE) ? S_OK : hr;
}

static HRESULT WINAPI xaml_ct_AddToMap( void *iface, IInspectable *instance, IInspectable *key, IInspectable *value )
{
    return S_OK;
}

static const void *xaml_cached_type_uwp_vtbl[] =
{
    xaml_ct_QueryInterface,      /* 0 */
    xaml_ct_AddRef,              /* 1 */
    xaml_ct_Release,             /* 2 */
    xaml_ct_GetIids,             /* 3 */
    xaml_ct_GetRuntimeClassName, /* 4 */
    xaml_ct_GetTrustLevel,       /* 5 */
    xaml_ct_get_BaseType,        /* 6: get_BaseType (winmd framework chain) */
    xaml_ct_get_NullPtr,         /* 7: get_ContentProperty */
    xaml_ct_get_FullName,        /* 8: get_FullName */
    xaml_ct_get_False,           /* 9: get_IsArray */
    xaml_ct_get_False,           /* 10: get_IsCollection */
    xaml_ct_get_True,            /* 11: get_IsConstructible */
    xaml_ct_get_False,           /* 12: get_IsDictionary */
    xaml_ct_get_False,           /* 13: get_IsMarkupExtension */
    xaml_ct_get_False,           /* 14: get_IsBindable */
    xaml_ct_get_NullPtr,         /* 15: get_ItemType */
    xaml_ct_get_NullPtr,         /* 16: get_KeyType */
    xaml_ct_get_UnderlyingType,  /* 17: get_UnderlyingType */
    xaml_ct_ActivateInstance,    /* 18: ActivateInstance (UWP) */
    xaml_ct_CreateFromString,    /* 19: CreateFromString */
    xaml_ct_GetMember,           /* 20: GetMember */
    xaml_ct_AddToVector,         /* 21: AddToVector */
    xaml_ct_AddToMap,            /* 22: AddToMap */
    xaml_ct_RunInitializer,      /* 23: RunInitializer */
};

static HRESULT WINAPI xaml_ct_winui3_get_FullName( void *iface, HSTRING *name )
{ return xaml_ct_get_FullName( &xaml_ct_from_winui3( iface )->lpVtbl, name ); }
static HRESULT WINAPI xaml_ct_winui3_get_Name( void *iface, HSTRING *name )
{ return xaml_ct_get_Name( &xaml_ct_from_winui3( iface )->lpVtbl, name ); }
static HRESULT WINAPI xaml_ct_winui3_ActivateInstance( void *iface, IInspectable **instance )
{ return xaml_ct_ActivateInstance( &xaml_ct_from_winui3( iface )->lpVtbl, instance ); }
static HRESULT WINAPI xaml_ct_winui3_get_UnderlyingType( void *iface, TypeName *type )
{ return xaml_ct_get_UnderlyingType( &xaml_ct_from_winui3( iface )->lpVtbl, type ); }

static const void *xaml_cached_type_winui3_vtbl[] =
{
    xaml_ct_winui3_QueryInterface,      /* 0 */
    xaml_ct_winui3_AddRef,              /* 1 */
    xaml_ct_winui3_Release,             /* 2 */
    xaml_ct_GetIids,                    /* 3 */
    xaml_ct_GetRuntimeClassName,        /* 4 */
    xaml_ct_GetTrustLevel,              /* 5 */
    xaml_ct_get_BaseType,               /* 6: get_BaseType (winmd framework chain) */
    xaml_ct_get_NullPtr,                /* 7: get_ContentProperty */
    xaml_ct_winui3_get_FullName,        /* 8: get_FullName */
    xaml_ct_get_False,                  /* 9: get_IsArray */
    xaml_ct_get_False,                  /* 10: get_IsCollection */
    xaml_ct_get_True,                   /* 11: get_IsConstructible */
    xaml_ct_get_False,                  /* 12: get_IsDictionary */
    xaml_ct_get_False,                  /* 13: get_IsMarkupExtension */
    xaml_ct_get_False,                  /* 14: get_IsEnum */
    xaml_ct_get_False,                  /* 15: get_IsBindable */
    xaml_ct_get_NullPtr,                /* 16: get_ItemType */
    xaml_ct_get_NullPtr,                /* 17: get_KeyType */
    xaml_ct_winui3_get_Name,            /* 18: get_Name */
    xaml_ct_winui3_ActivateInstance,    /* 19: ActivateInstance (WinUI 3) */
    xaml_ct_CreateFromString,           /* 20: CreateFromString */
    xaml_ct_GetMember,                  /* 21: GetMember */
    xaml_ct_RunInitializer,             /* 22: RunInitializer */
    xaml_ct_winui3_get_UnderlyingType,  /* 23: get_UnderlyingType */
};

static struct xaml_cached_type *xaml_cached_type_create( const WCHAR *full_name, WORD xbf_id )
{
    struct xaml_ct_object *o = calloc( 1, sizeof(*o) );
    struct xaml_cached_type *t = o ? &o->type : NULL;
    const WCHAR *dot;
    if (!o) return NULL;
    t->lpVtbl = xaml_cached_type_uwp_vtbl;
    t->lpVtbl_winui3 = xaml_cached_type_winui3_vtbl;
    t->lpVtbl_weak_src = xaml_cached_type_wrs_vtbl;
    t->ref = 1;
    t->full_name = wcsdup( full_name );
    if (!t->full_name) { free( o ); return NULL; }
    dot = wcsrchr( t->full_name, '.' );
    t->short_name = dot ? dot + 1 : t->full_name;
    t->xbf_type_id = xbf_id;
    {
        WCHAR base[256];
        BOOL abstract;
        if (xaml_winmd_get_base_type( full_name, base, ARRAY_SIZE(base), &abstract ) && base[0])
            t->base_name = wcsdup( base );
    }
    winrt_obj_init_flat( &o->core, &xaml_cached_type_type, (void *)&t->lpVtbl );
    return t;
}

struct xaml_meta_cache_entry *xaml_meta_insert_locked( const WCHAR *full_name, WORD xbf_id )
{
    UINT32 hash = xaml_meta_hash( full_name );
    UINT32 bucket = hash & (XAML_META_CACHE_SIZE - 1);
    struct xaml_meta_cache_entry *e;

    for (e = xaml_meta_cache[bucket]; e; e = e->next)
    {
        if (e->full_name_hash == hash && uwp_wstr_equal( e->full_name, full_name ))
        {
            if (xbf_id && !e->xbf_type_id) e->xbf_type_id = xbf_id;
            return e;
        }
    }

    e = calloc( 1, sizeof(*e) );
    if (!e) return NULL;
    e->full_name = wcsdup( full_name );
    if (!e->full_name) { free( e ); return NULL; }
    e->full_name_hash = hash;
    e->xbf_type_id = xbf_id;
    e->next = xaml_meta_cache[bucket];
    xaml_meta_cache[bucket] = e;
    return e;
}

static HRESULT xaml_metadata_cache_get_type( const WCHAR *full_name, void **out )
{
    struct xaml_meta_cache_entry *e;
    struct xaml_cached_type *ct = NULL;
    UINT32 hash, bucket;

    if (!out) return E_POINTER;
    *out = NULL;
    if (!full_name || !full_name[0]) return E_INVALIDARG;

    InitOnceExecuteOnce( &xaml_meta_cache_once, init_xaml_meta_cache, NULL, NULL );
    hash = xaml_meta_hash( full_name );
    bucket = hash & (XAML_META_CACHE_SIZE - 1);

    AcquireSRWLockShared( &xaml_meta_cache_lock );
    for (e = xaml_meta_cache[bucket]; e; e = e->next)
    {
        if (e->full_name_hash == hash && uwp_wstr_equal( e->full_name, full_name ) && e->builtin_type)
        {
            ct = e->builtin_type;
            winrt_obj_addref( xaml_ct_core_of( ct ) );
            ReleaseSRWLockShared( &xaml_meta_cache_lock );
            *out = ct;
            return S_OK;
        }
    }
    ReleaseSRWLockShared( &xaml_meta_cache_lock );

    AcquireSRWLockExclusive( &xaml_meta_cache_lock );
    e = xaml_meta_insert_locked( full_name, 0 );
    if (e)
    {
        if (!e->builtin_type)
            e->builtin_type = xaml_cached_type_create( full_name, e->xbf_type_id );
        ct = e->builtin_type;
        if (ct) winrt_obj_addref( xaml_ct_core_of( ct ) );
    }
    ReleaseSRWLockExclusive( &xaml_meta_cache_lock );

    *out = ct;
    return ct ? S_OK : E_OUTOFMEMORY;
}

HRESULT xaml_metadata_cache_get_type_hstring( HSTRING full_name, void **out )
{
    const WCHAR *raw;
    if (!out) return E_POINTER;
    *out = NULL;
    raw = full_name ? WindowsGetStringRawBuffer( full_name, NULL ) : NULL;
    /* TypeName.Name is empty for primitive kinds; the C++/WinRT projection
     * calls through the result unconditionally, so hand back a usable
     * generic type instead of NULL. */
    if (!raw || !raw[0]) return xaml_metadata_cache_get_type( L"Windows.Foundation.Primitive", out );
    return xaml_metadata_cache_get_type( raw, out );
}

struct xaml_type *uwp_provider_get_xaml_type_cached( struct xaml_metadata_provider *mp,
                                                            const WCHAR *owner_type_name )
{
    struct xaml_meta_cache_entry *e;
    struct xaml_type *xt = NULL;
    HSTRING h_owner = NULL;
    UINT32 hash, bucket;

    if (!mp || !owner_type_name || !owner_type_name[0]) return NULL;
    InitOnceExecuteOnce( &xaml_meta_cache_once, init_xaml_meta_cache, NULL, NULL );
    hash = xaml_meta_hash( owner_type_name );
    bucket = hash & (XAML_META_CACHE_SIZE - 1);

    AcquireSRWLockShared( &xaml_meta_cache_lock );
    for (e = xaml_meta_cache[bucket]; e; e = e->next)
    {
        if (e->full_name_hash == hash && uwp_wstr_equal( e->full_name, owner_type_name ) && e->provider_key == mp && e->provider_type)
        {
            xt = e->provider_type;
            IInspectable_AddRef( (IInspectable *)xt );
            ReleaseSRWLockShared( &xaml_meta_cache_lock );
            return xt;
        }
    }
    ReleaseSRWLockShared( &xaml_meta_cache_lock );

    if (mp->lpVtbl->GetXamlTypeByFullName &&
        SUCCEEDED(WindowsCreateString( owner_type_name, wcslen( owner_type_name ), &h_owner )))
    {
        if (SUCCEEDED(mp->lpVtbl->GetXamlTypeByFullName( mp, h_owner, &xt )) && xt)
        {
            AcquireSRWLockExclusive( &xaml_meta_cache_lock );
            e = xaml_meta_insert_locked( owner_type_name, 0 );
            if (e && !e->provider_type)
            {
                e->provider_key = mp;
                e->provider_type = xt;
                IInspectable_AddRef( (IInspectable *)xt );
            }
            ReleaseSRWLockExclusive( &xaml_meta_cache_lock );
        }
        WindowsDeleteString( h_owner );
    }
    return xt;
}

/* Test hook: instantiate the cached IXamlType for a type name and QI it with
 * a given IID (pins the served IXamlType identity against the WinRT header). */
BOOL uwp_test_cached_xaml_type_qis( const WCHAR *full_name, REFIID iid )
{
    void *type = NULL, *qi = NULL;
    HRESULT hr;

    if (!full_name || !iid) return FALSE;
    hr = xaml_metadata_cache_get_type( full_name, &type );
    if (FAILED(hr) || !type) return FALSE;
    hr = IInspectable_QueryInterface( (IInspectable *)type, iid, &qi );
    if (qi) IInspectable_Release( (IInspectable *)qi );
    IInspectable_Release( (IInspectable *)type );
    return SUCCEEDED(hr) && qi != NULL;
}

/* Phase D7 test hook: instantiate a cached IXamlType for the parity tests.
 * kind 0 returns a fresh (uncached) object with one caller-owned ref so its
 * final Release exercises destroy/weak-ctrl cleanup; kind 1 returns the cached
 * IXamlType for SplitView with one caller-owned ref. */
void * WINAPI uwp_test_xaml_reflection_helper( UINT32 kind )
{
    if (kind == 0)
        return xaml_cached_type_create( L"Wine.Test.TypeProbe", 0 );
    if (kind == 1)
    {
        void *type = NULL;
        if (SUCCEEDED( xaml_metadata_cache_get_type( L"Windows.UI.Xaml.Controls.SplitView", &type ) ))
            return type;
    }
    return NULL;
}

/* Phase D7 test hook: member plan cache/counter snapshot (untouched by the
 * cached-type/weak-reference flat cores). */
void uwp_test_xaml_reflection_stats( UINT64 *out )
{
    if (!out) return;
    out[0] = xaml_dispatch_stats.set_member_plan_hits;
    out[1] = xaml_dispatch_stats.set_member_plan_misses;
    out[2] = xaml_dispatch_stats.set_member_getmember_calls;
    out[3] = xaml_dispatch_stats.set_member_getmember_ok;
}
