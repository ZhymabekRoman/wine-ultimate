/* WinRT Windows.UI.Xaml.ResourceDictionary Implementation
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

#include "private.h"
#include "uwp_types.h"
#include "app_private.h"
#include "wine/winrt_tracker_face.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static const GUID IID_IResourceDictionary_Mcg =
    { 0xc1ea4f24, 0xd6de, 0x4191, { 0x8e, 0x3a, 0xf4, 0x86, 0x01, 0xf7, 0x48, 0x9c } };
static const GUID IID_IResourceDictionaryFactory_UWP =
    { 0xea3639b5, 0x31b7, 0x4271, { 0x92, 0xc9, 0x7c, 0x95, 0x84, 0xa9, 0x1c, 0x22 } };
static const GUID IID_IResourceDictionaryFactory_WinUI =
    { 0xea22a48f, 0xab71, 0x56f6, { 0xa3, 0x92, 0xd8, 0x23, 0x10, 0xc8, 0xaa, 0x7b } };
static const GUID IID_IMap_Object_Object_WinUI =
    { 0x1c200999, 0x1a6d, 0x5f79, { 0xb6, 0x10, 0xf8, 0x5a, 0x2c, 0xd7, 0x77, 0xd8 } };
static const GUID IID_IMapView_Object_Object_WinUI =
    { 0x8e411a90, 0x5410, 0x5dd2, { 0x9b, 0x64, 0x25, 0xb5, 0xc5, 0xf0, 0xfc, 0x9f } };
static const GUID IID_IDictionary_Object_Object =
    { 0xf5f69427, 0x55ed, 0x5512, { 0x84, 0x29, 0xd4, 0xf6, 0x62, 0x6d, 0xfc, 0xdd } };
static const GUID IID_IMap_Object_Object_Old =
    { 0x9f03235a, 0xf3e2, 0x5cbe, { 0x81, 0x22, 0x21, 0xf7, 0xf4, 0xda, 0xd6, 0xf6 } };
static const GUID IID_IMapView_Object_Object_Old =
    { 0x28cb687b, 0xca64, 0x5c58, { 0xa0, 0xc5, 0xee, 0x73, 0x50, 0x15, 0x10, 0xc2 } };
static const GUID IID_IIterable_KVP_Object_Object =
    { 0x33ac68f0, 0x1084, 0x529a, { 0x8a, 0x17, 0x4e, 0x7c, 0x8a, 0xdb, 0x7a, 0x0c } };

struct xaml_resource_dictionary
{
    IInspectable IInspectable_iface; /* IResourceDictionary face */
    IInspectable IMap_iface;          /* IMap / IDictionary face */
    IInspectable IIterable_iface;     /* IIterable<IKeyValuePair<Object,Object>> face */
    LONG ref;
    struct { WCHAR *key_str; void *key_ptr; IInspectable *val; } entries[32];
    int entry_count;
    IInspectable *merged_dicts;
    IInspectable *theme_dicts;
    IInspectable *source_uri;
};

/* Phase D4: the ResourceDictionary object keeps its frozen face layout and
 * 256-slot custom vtbls; its dynamic instances run QI/refcount through a
 * trailing winrt_object.h flat core inside a file-local container.  The flat
 * slots are the three embedded IInspectable faces (primary IInspectable,
 * IMap, IIterable); the per-instance tracker hook declines every tracker arm,
 * preserving the historical no-tracker behavior, while the factory keeps its
 * combase tracker arm. */
struct xaml_resource_dictionary_ext
{
    struct xaml_resource_dictionary rd;
    struct winrt_obj core;
};

static WCHAR *rd_key_to_wstr( void *key )
{
    IPropertyValue *pv = NULL;
    HSTRING hs = NULL;
    WCHAR *dup = NULL;
    if (!key) return NULL;
    if (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)key, &IID_IPropertyValue, (void **)&pv )) && pv)
    {
        if (SUCCEEDED(IPropertyValue_GetString( pv, &hs )) && hs)
        {
            const WCHAR *buf = WindowsGetStringRawBuffer( hs, NULL );
            if (buf) dup = wcsdup( buf );
            WindowsDeleteString( hs );
        }
        IPropertyValue_Release( pv );
    }
    return dup;
}

static int rd_find_entry( struct xaml_resource_dictionary *impl, void *key )
{
    WCHAR *ks = rd_key_to_wstr( key );
    int i, found = -1;
    for (i = 0; i < impl->entry_count; i++)
    {
        if (ks && impl->entries[i].key_str && uwp_wstr_equal( ks, impl->entries[i].key_str ))
        {
            found = i;
            break;
        }
        if (!ks && impl->entries[i].key_ptr == key)
        {
            found = i;
            break;
        }
    }
    free( ks );
    return found;
}

static inline struct xaml_resource_dictionary *impl_from_rd( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_resource_dictionary, IInspectable_iface );
}
static inline struct xaml_resource_dictionary *impl_from_rd_map( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_resource_dictionary, IMap_iface );
}
static inline struct xaml_resource_dictionary *impl_from_rd_iter( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_resource_dictionary, IIterable_iface );
}
static inline struct xaml_resource_dictionary_ext *rd_ext_from_rd( struct xaml_resource_dictionary *impl )
{
    return CONTAINING_RECORD( impl, struct xaml_resource_dictionary_ext, rd );
}

static HRESULT WINAPI rd_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    /* No winrt_tracker_face_qi arm on the resource dictionary object: the combase
     * tracker face handed to the app's RCW failfasts 0x80004005 (cycle 54,
     * c54v2gate1: rd_QueryInterface {11d3b13a} then RaiseFailFastException). */
    (void)obj;
    (void)iid;
    (void)out;
    return E_NOINTERFACE;
}

static void WINAPI rd_destroy( struct winrt_obj *obj )
{
    struct xaml_resource_dictionary_ext *ext = CONTAINING_RECORD( obj, struct xaml_resource_dictionary_ext, core );
    struct xaml_resource_dictionary *impl = &ext->rd;

    if (impl->merged_dicts) IInspectable_Release( impl->merged_dicts );
    if (impl->theme_dicts) IInspectable_Release( impl->theme_dicts );
    if (impl->source_uri) IInspectable_Release( impl->source_uri );
    free( ext );
}

static const struct winrt_flat_face_entry rd_faces[] =
{
    { &IID_IResourceDictionary_UWP, offsetof( struct xaml_resource_dictionary, IInspectable_iface ) },
    { &IID_IResourceDictionary_WinUI, offsetof( struct xaml_resource_dictionary, IInspectable_iface ) },
    { &IID_IResourceDictionary_Mcg, offsetof( struct xaml_resource_dictionary, IInspectable_iface ) },
    { &IID_IPropertySet, offsetof( struct xaml_resource_dictionary, IInspectable_iface ) },
    { &IID_IDictionary_Object_Object, offsetof( struct xaml_resource_dictionary, IMap_iface ) },
    { &IID_IMap_Object_Object_WinUI, offsetof( struct xaml_resource_dictionary, IMap_iface ) },
    { &IID_IMapView_Object_Object_WinUI, offsetof( struct xaml_resource_dictionary, IMap_iface ) },
    { &IID_IMap_Object_Object_Old, offsetof( struct xaml_resource_dictionary, IMap_iface ) },
    { &IID_IMapView_Object_Object_Old, offsetof( struct xaml_resource_dictionary, IMap_iface ) },
    { &IID_IIterable_KVP_Object_Object, offsetof( struct xaml_resource_dictionary, IIterable_iface ) },
};
static const struct winrt_type rd_type =
{
    "Windows.UI.Xaml.ResourceDictionary",
    NULL,   /* faces: unused for flat types */
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,   /* activate: factory helpers keep their create bodies */
    rd_destroy,
    NULL,   /* reject_iids: the per-instance tracker hook declines all arms */
    0,
    rd_faces,
    ARRAY_SIZE( rd_faces ),
};

static HRESULT WINAPI rd_generic_slot( void *iface, ... )
{
    return S_OK;
}

static HRESULT WINAPI rd_QueryInterface( IInspectable *iface, REFIID iid, void **out );
static ULONG WINAPI rd_AddRef( IInspectable *iface );
static ULONG WINAPI rd_Release( IInspectable *iface );
static HRESULT WINAPI rd_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{ if (count) *count = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI rd_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    const WCHAR *cls = xaml_dialect_resource_dict_class();
    return WindowsCreateString( cls, wcslen( cls ), name );
}
static HRESULT WINAPI rd_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }

static HRESULT WINAPI rd_map_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct xaml_resource_dictionary *impl = impl_from_rd_map( iface );
    return rd_QueryInterface( &impl->IInspectable_iface, iid, out );
}
static ULONG WINAPI rd_map_AddRef( void *iface )
{
    struct xaml_resource_dictionary *impl = impl_from_rd_map( iface );
    return rd_AddRef( &impl->IInspectable_iface );
}
static ULONG WINAPI rd_map_Release( void *iface )
{
    struct xaml_resource_dictionary *impl = impl_from_rd_map( iface );
    return rd_Release( &impl->IInspectable_iface );
}
static HRESULT WINAPI rd_iter_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct xaml_resource_dictionary *impl = impl_from_rd_iter( iface );
    return rd_QueryInterface( &impl->IInspectable_iface, iid, out );
}
static ULONG WINAPI rd_iter_AddRef( void *iface )
{
    struct xaml_resource_dictionary *impl = impl_from_rd_iter( iface );
    return rd_AddRef( &impl->IInspectable_iface );
}
static ULONG WINAPI rd_iter_Release( void *iface )
{
    struct xaml_resource_dictionary *impl = impl_from_rd_iter( iface );
    return rd_Release( &impl->IInspectable_iface );
}

static HRESULT WINAPI rd_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct xaml_resource_dictionary *impl = impl_from_rd( iface );
    struct xaml_resource_dictionary_ext *ext = rd_ext_from_rd( impl );
    HRESULT hr;

    TRACE( "rd_QueryInterface %p, iid %s\n", iface, debugstr_guid( iid ) );
    hr = winrt_obj_qi( &ext->core, iface, iid, out );
    if (hr == E_NOINTERFACE)
        TRACE( "rd_QueryInterface iid %s not implemented, returning E_NOINTERFACE\n", debugstr_guid( iid ) );
    return hr;
}
static ULONG WINAPI rd_AddRef( IInspectable *iface )
{
    struct xaml_resource_dictionary *impl = impl_from_rd( iface );
    struct xaml_resource_dictionary_ext *ext = rd_ext_from_rd( impl );
    return winrt_obj_addref( &ext->core );
}
static ULONG WINAPI rd_Release( IInspectable *iface )
{
    struct xaml_resource_dictionary *impl = impl_from_rd( iface );
    struct xaml_resource_dictionary_ext *ext = rd_ext_from_rd( impl );
    return winrt_obj_release( &ext->core );
}

static HRESULT WINAPI rd_get_MergedDictionaries( void *iface, void **value )
{
    struct xaml_resource_dictionary *impl = impl_from_rd( iface );
    TRACE( "rd_get_MergedDictionaries iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    if (!impl->merged_dicts)
        uwp_vec_create( NULL, &impl->merged_dicts );
    *value = impl->merged_dicts;
    if (*value) IInspectable_AddRef( (IInspectable *)*value );
    return S_OK;
}
static HRESULT WINAPI rd_get_Source( void *iface, void **value )
{
    struct xaml_resource_dictionary *impl = impl_from_rd( iface );
    if (!value) return E_POINTER;
    *value = impl->source_uri;
    if (*value) IInspectable_AddRef( (IInspectable *)*value );
    return S_OK;
}
static HRESULT WINAPI rd_set_Source( void *iface, void *value )
{
    struct xaml_resource_dictionary *impl = impl_from_rd( iface );
    if (value) IInspectable_AddRef( (IInspectable *)value );
    if (impl->source_uri) IInspectable_Release( impl->source_uri );
    impl->source_uri = (IInspectable *)value;
    return S_OK;
}
static HRESULT WINAPI rd_get_ThemeDictionaries( void *iface, void **value )
{
    struct xaml_resource_dictionary *impl = impl_from_rd( iface );
    if (!value) return E_POINTER;
    if (!impl->theme_dicts)
    {
        void *td = NULL;
        if (SUCCEEDED( xaml_resource_dictionary_create( &td ) ) && td)
        {
            struct xaml_resource_dictionary *td_impl = impl_from_rd( (IInspectable *)td );
            static const WCHAR *const themes[] = { L"Light", L"Dark", L"HighContrast" };
            unsigned int ti;
            for (ti = 0; ti < ARRAY_SIZE(themes); ti++)
            {
                void *sub = NULL;
                if (SUCCEEDED( xaml_resource_dictionary_create( &sub ) ) && sub)
                {
                    int n = td_impl->entry_count++;
                    td_impl->entries[n].key_str = wcsdup( themes[ti] );
                    td_impl->entries[n].val = (IInspectable *)sub;
                }
            }
            impl->theme_dicts = (IInspectable *)td;
        }
    }
    *value = impl->theme_dicts;
    if (*value) IInspectable_AddRef( (IInspectable *)*value );
    return S_OK;
}

static HRESULT WINAPI rd_map_Lookup( void *iface, void *key, void **value )
{
    struct xaml_resource_dictionary *impl = impl_from_rd_map( iface );
    int idx;
    TRACE( "rd_map_Lookup iface %p, key %p, value %p\n", iface, key, value );
    idx = rd_find_entry( impl, key );
    if (idx >= 0)
    {
        if (value)
        {
            *value = impl->entries[idx].val;
            if (impl->entries[idx].val) IInspectable_AddRef( impl->entries[idx].val );
        }
        return S_OK;
    }
    return uwp_rd_lookup( &impl->IInspectable_iface, key, value );
}
static HRESULT WINAPI rd_map_get_Size( void *iface, UINT32 *size )
{
    struct xaml_resource_dictionary *impl = impl_from_rd_map( iface );
    if (size) *size = (UINT32)impl->entry_count;
    return S_OK;
}
static HRESULT WINAPI rd_map_HasKey( void *iface, void *key, boolean *found )
{
    struct xaml_resource_dictionary *impl = impl_from_rd_map( iface );
    if (rd_find_entry( impl, key ) >= 0)
    {
        if (found) *found = TRUE;
        return S_OK;
    }
    if (found) *found = uwp_rd_haskey( &impl->IInspectable_iface, key );
    return S_OK;
}
static HRESULT WINAPI rd_map_GetView( void *iface, void **view )
{
    if (view) *view = NULL;
    return S_OK;
}
static HRESULT WINAPI rd_map_Insert( void *iface, void *key, IInspectable *val, boolean *replaced )
{
    struct xaml_resource_dictionary *impl = impl_from_rd_map( iface );
    int idx = rd_find_entry( impl, key );
    if (idx >= 0)
    {
        if (impl->entries[idx].val) IInspectable_Release( impl->entries[idx].val );
        impl->entries[idx].val = val;
        if (val) IInspectable_AddRef( val );
        if (replaced) *replaced = TRUE;
        return S_OK;
    }
    if (impl->entry_count < 32)
    {
        int n = impl->entry_count++;
        impl->entries[n].key_str = rd_key_to_wstr( key );
        impl->entries[n].key_ptr = key;
        impl->entries[n].val = val;
        if (val) IInspectable_AddRef( val );
    }
    if (replaced) *replaced = FALSE;
    return S_OK;
}

static const void *rd_vtbl[256] =
{
    [0] = rd_QueryInterface,
    [1] = rd_AddRef,
    [2] = rd_Release,
    [3] = rd_GetIids,
    [4] = rd_GetRuntimeClassName,
    [5] = rd_GetTrustLevel,
    [6] = rd_get_Source,
    [7] = rd_set_Source,
    [8] = rd_get_MergedDictionaries,
    [9] = rd_get_ThemeDictionaries,
    [10 ... 255] = rd_generic_slot,
};

static const void *rd_map_vtbl[256] =
{
    [0] = rd_map_QueryInterface,
    [1] = rd_map_AddRef,
    [2] = rd_map_Release,
    [3] = rd_GetIids,
    [4] = rd_GetRuntimeClassName,
    [5] = rd_GetTrustLevel,
    [11 ... 255] = rd_generic_slot,
    [6] = rd_map_Lookup,
    [7] = rd_map_get_Size,
    [8] = rd_map_HasKey,
    [9] = rd_map_GetView,
    [10] = rd_map_Insert,
};

/* Phase A2c: the empty-resource-dictionary iterator is a fixed flat singleton
 * on the winrt_object kernel.  Its historical catch-all QI echoed the
 * interface pointer for every IID (tracker included), so the per-instance
 * tracker hook answers S_OK with slot 0; AddRef 2 / Release 1 and the empty
 * GetIids stub are preserved. */
struct rd_empty_iter_obj_s
{
    const void *lpVtbl;
    struct winrt_obj core;
};

static HRESULT WINAPI rd_empty_iter_tracker_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    *out = obj->base;
    return S_OK;
}

static const struct winrt_flat_face_entry rd_empty_iter_faces[] =
{
    { &IID_IInspectable, offsetof( struct rd_empty_iter_obj_s, lpVtbl ) },
};
static const struct winrt_type rd_empty_iter_type =
{
    "Windows.UI.Xaml.ResourceDictionary.IIterator",
    NULL,   /* faces: unused for flat types */
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,   /* activate */
    NULL,   /* destroy: static singleton stays allocated */
    NULL,   /* reject_iids: catch-all answers every IID, tracker included */
    0,
    rd_empty_iter_faces,
    ARRAY_SIZE( rd_empty_iter_faces ),
};

static HRESULT WINAPI rd_empty_iter_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct rd_empty_iter_obj_s *impl = CONTAINING_RECORD( iface, struct rd_empty_iter_obj_s, lpVtbl );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI rd_empty_iter_AddRef( void *iface )
{
    struct rd_empty_iter_obj_s *impl = CONTAINING_RECORD( iface, struct rd_empty_iter_obj_s, lpVtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI rd_empty_iter_Release( void *iface )
{
    struct rd_empty_iter_obj_s *impl = CONTAINING_RECORD( iface, struct rd_empty_iter_obj_s, lpVtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI rd_empty_iter_get_Current( void *iface, void **cur )
{
    if (cur) *cur = NULL;
    return 0x8000000b; /* E_BOUNDS */
}
static HRESULT WINAPI rd_empty_iter_get_HasCurrent( void *iface, boolean *has )
{
    if (has) *has = FALSE;
    return S_OK;
}
static HRESULT WINAPI rd_empty_iter_MoveNext( void *iface, boolean *has )
{
    if (has) *has = FALSE;
    return S_OK;
}
static HRESULT WINAPI rd_empty_iter_GetMany( void *iface, UINT32 cap, void **items, UINT32 *actual )
{
    if (actual) *actual = 0;
    return S_OK;
}
static const void *rd_empty_iter_vtbl[] =
{
    rd_empty_iter_QueryInterface,
    rd_empty_iter_AddRef,
    rd_empty_iter_Release,
    rd_GetIids,
    rd_GetRuntimeClassName,
    rd_GetTrustLevel,
    rd_empty_iter_get_Current,
    rd_empty_iter_get_HasCurrent,
    rd_empty_iter_MoveNext,
    rd_empty_iter_GetMany,
};
static struct rd_empty_iter_obj_s rd_empty_iter_obj =
{
    (const void *)rd_empty_iter_vtbl,
};

static HRESULT WINAPI rd_iter_First( void *iface, void **out )
{
    if (!out) return E_POINTER;
    *out = (void *)&rd_empty_iter_obj.lpVtbl;
    return S_OK;
}

static const void *rd_iter_vtbl[] =
{
    rd_iter_QueryInterface,
    rd_iter_AddRef,
    rd_iter_Release,
    rd_GetIids,
    rd_GetRuntimeClassName,
    rd_GetTrustLevel,
    rd_iter_First,
};

HRESULT xaml_resource_dictionary_create( void **out )
{
    struct xaml_resource_dictionary_ext *ext;
    struct xaml_resource_dictionary *impl;
    if (!out) return E_POINTER;
    if (!(ext = calloc( 1, sizeof(*ext) ))) return E_OUTOFMEMORY;
    impl = &ext->rd;
    impl->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)rd_vtbl;
    impl->IMap_iface.lpVtbl = (const struct IInspectableVtbl *)rd_map_vtbl;
    impl->IIterable_iface.lpVtbl = (const struct IInspectableVtbl *)rd_iter_vtbl;
    winrt_obj_init_flat_refs( &ext->core, &rd_type, &impl->IInspectable_iface, 1 );
    ext->core.tracker_face = rd_tracker_face;
    *out = &impl->IInspectable_iface;
    return S_OK;
}

HRESULT xaml_resource_dictionary_create_for_uwp( void **out )
{
    return xaml_resource_dictionary_create( out );
}

/* ResourceDictionary Factory */
struct rd_factory
{
    const void **vtbl_act;
    const void **vtbl_fac;
    struct winrt_obj core;
};

static struct rd_factory rd_factory_obj;

/* Table-driven IID dispatch (wine/winrt_object.h): the fixed singleton
 * ResourceDictionary factory keeps AddRef 2 / Release 1, its activation and
 * factory faces as flat slots, the two-IID GetIids list and its historical
 * combase tracker arm.  ResourceDictionary interface queries still create an
 * instance ahead of the tracker arm, as before. */
static const struct winrt_flat_face_entry rd_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct rd_factory, vtbl_act ) },
    { &IID_IResourceDictionaryFactory_UWP, offsetof( struct rd_factory, vtbl_fac ) },
    { &IID_IResourceDictionaryFactory_WinUI, offsetof( struct rd_factory, vtbl_fac ) },
};
static const struct winrt_type rd_factory_type =
{
    "Windows.UI.Xaml.ResourceDictionary",
    NULL,   /* faces: unused for flat types */
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,   /* activate: ActivateInstance stays xaml_resource_dictionary_create */
    NULL,   /* destroy: static singleton stays allocated */
    NULL,   /* reject_iids: historical tracker arm preserved */
    0,
    rd_factory_faces,
    ARRAY_SIZE( rd_factory_faces ),
};

static HRESULT WINAPI rd_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    TRACE( "iface %p, iid %s, out %p\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IResourceDictionary_UWP ) ||
        IsEqualGUID( iid, &IID_IResourceDictionary_WinUI ) ||
        IsEqualGUID( iid, &IID_IResourceDictionary_Mcg ))
    {
        return xaml_resource_dictionary_create( out );
    }
    return winrt_obj_qi( &rd_factory_obj.core, iface, iid, out );
}
static ULONG WINAPI rd_factory_AddRef( void *iface ) { return winrt_obj_addref( &rd_factory_obj.core ); }
static ULONG WINAPI rd_factory_Release( void *iface ) { return winrt_obj_release( &rd_factory_obj.core ); }
static HRESULT WINAPI rd_factory_GetIids( void *iface, ULONG *count, IID **iids )
{
    IID *array;
    if (!count || !iids) return E_POINTER;
    array = CoTaskMemAlloc( sizeof(IID) * 2 );
    if (!array) return E_OUTOFMEMORY;
    array[0] = IID_IResourceDictionaryFactory_UWP;
    array[1] = IID_IResourceDictionaryFactory_WinUI;
    *count = 2;
    *iids = array;
    return S_OK;
}
static HRESULT WINAPI rd_factory_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.ResourceDictionary", 34, name );
}
static HRESULT WINAPI rd_factory_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI rd_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    return xaml_resource_dictionary_create( (void **)instance );
}
static HRESULT WINAPI rd_factory_CreateInstance( void *iface, void *outer, void **inner, void **instance )
{
    HRESULT hr = xaml_resource_dictionary_create( instance );
    if (SUCCEEDED(hr) && inner)
    {
        *inner = *instance;
        IInspectable_AddRef( (IInspectable *)*inner );
    }
    return hr;
}

static const void *rd_act_vtbl[] =
{
    rd_factory_QueryInterface,
    rd_factory_AddRef,
    rd_factory_Release,
    rd_factory_GetIids,
    rd_factory_GetRuntimeClassName,
    rd_factory_GetTrustLevel,
    rd_factory_ActivateInstance,
};

static const void *rd_fac_vtbl[] =
{
    rd_factory_QueryInterface,
    rd_factory_AddRef,
    rd_factory_Release,
    rd_factory_GetIids,
    rd_factory_GetRuntimeClassName,
    rd_factory_GetTrustLevel,
    rd_factory_CreateInstance,
};

static struct rd_factory rd_factory_obj = { rd_act_vtbl, rd_fac_vtbl };
IActivationFactory *resource_dictionary_factory = (IActivationFactory *)&rd_factory_obj.vtbl_act;

void resource_dict_objects_init( void )
{
    winrt_obj_init_flat_refs( &rd_empty_iter_obj.core, &rd_empty_iter_type,
                              (void *)&rd_empty_iter_obj.lpVtbl, 1 );
    rd_empty_iter_obj.core.tracker_face = rd_empty_iter_tracker_face;
    winrt_obj_init_flat_refs( &rd_factory_obj.core, &rd_factory_type,
                              (void *)&rd_factory_obj.vtbl_act, 1 );
}

void * WINAPI uwp_test_rd_factory( void )
{
    return (void *)&rd_factory_obj.vtbl_act;
}

void * WINAPI uwp_test_rd_empty_iter( void )
{
    return (void *)&rd_empty_iter_obj.lpVtbl;
}

void * WINAPI uwp_test_xaml_rd_helper( UINT32 kind )
{
    IInspectable *inst = NULL;
    HRESULT hr;

    switch (kind)
    {
    case 0:
        hr = xaml_resource_dictionary_create( (void **)&inst );
        break;
    default:
        return NULL;
    }
    return SUCCEEDED(hr) ? inst : NULL;
}
