/*
 * WinRT Windows.Storage.Pickers FileTypeChoices Map Implementation
 *
 * Copyright 2026 Wine Project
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

#include "pickers_private.h"

/* =========================================================================
 * IMap<HSTRING, IVector<HSTRING> *> for FileSavePicker.FileTypeChoices
 * ========================================================================= */

struct choices_kvp
{
    __FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING __FIKeyValuePair_iface;
    struct winrt_obj core;
    HSTRING key;
    __FIVector_1_HSTRING *value;
};

struct choices_iterator
{
    __FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING __FIIterator_iface;
    struct winrt_obj core;
    struct choices_map *map;
    UINT32 index;
};

static void WINAPI choices_iterator_destroy( struct winrt_obj *obj )
{
    struct choices_iterator *impl = CONTAINING_RECORD( obj, struct choices_iterator, core );
    __FIMap_2_HSTRING___FIVector_1_HSTRING_Release( &impl->map->__FIMap_2_HSTRING___FIVector_1_HSTRING_iface );
    free( impl );
}
static const struct winrt_flat_face_entry choices_iterator_faces[] =
{
    { &IID___FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING,
      offsetof( struct choices_iterator, __FIIterator_iface ) },
};
static const GUID *const choices_iterator_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type choices_iterator_type =
{
    "Windows.Foundation.Collections.IIterator`1<Windows.Foundation.Collections.IKeyValuePair`2<String, Windows.Foundation.Collections.IVector`1<String>>>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, choices_iterator_destroy,
    choices_iterator_reject_iids, ARRAY_SIZE( choices_iterator_reject_iids ),
    choices_iterator_faces, ARRAY_SIZE( choices_iterator_faces ),
};

static void WINAPI choices_kvp_destroy( struct winrt_obj *obj )
{
    struct choices_kvp *impl = CONTAINING_RECORD( obj, struct choices_kvp, core );
    WindowsDeleteString( impl->key );
    if (impl->value) __FIVector_1_HSTRING_Release( impl->value );
    free( impl );
}
static const struct winrt_flat_face_entry choices_kvp_faces[] =
{
    { &IID___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING,
      offsetof( struct choices_kvp, __FIKeyValuePair_iface ) },
};
static const GUID *const choices_kvp_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type choices_kvp_type =
{
    "Windows.Foundation.Collections.IKeyValuePair`2<String, Windows.Foundation.Collections.IVector`1<String>>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, choices_kvp_destroy,
    choices_kvp_reject_iids, ARRAY_SIZE( choices_kvp_reject_iids ),
    choices_kvp_faces, ARRAY_SIZE( choices_kvp_faces ),
};

static inline struct choices_map *impl_from_choices_map( __FIMap_2_HSTRING___FIVector_1_HSTRING *iface )
{
    return CONTAINING_RECORD( iface, struct choices_map, __FIMap_2_HSTRING___FIVector_1_HSTRING_iface );
}

static inline struct choices_kvp *impl_from_choices_kvp( __FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface )
{
    return CONTAINING_RECORD( iface, struct choices_kvp, __FIKeyValuePair_iface );
}

static inline struct choices_iterator *impl_from_choices_iterator( __FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface )
{
    return CONTAINING_RECORD( iface, struct choices_iterator, __FIIterator_iface );
}

static HRESULT WINAPI choices_kvp_QueryInterface( __FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface, REFIID iid, void **out )
{
    struct choices_kvp *impl = impl_from_choices_kvp( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI choices_kvp_AddRef( __FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface )
{
    return winrt_obj_addref( &impl_from_choices_kvp( iface )->core );
}

static ULONG WINAPI choices_kvp_Release( __FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface )
{
    return winrt_obj_release( &impl_from_choices_kvp( iface )->core );
}

static HRESULT WINAPI choices_kvp_GetIids( __FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface, ULONG *c, IID **iids )
{
    return winrt_obj_get_iids( &choices_kvp_type, c, iids );
}
static HRESULT WINAPI choices_kvp_GetRuntimeClassName( __FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface, HSTRING *n )
{
    static const WCHAR name[] =
        L"Windows.Foundation.Collections.IKeyValuePair`2<String, Windows.Foundation.Collections.IVector`1<String>>";
    return WindowsCreateString( name, ARRAY_SIZE( name ) - 1, n );
}
static HRESULT WINAPI choices_kvp_GetTrustLevel( __FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface, TrustLevel *l )
{
    if (!l) return E_POINTER;
    *l = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI choices_kvp_get_Key( __FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface, HSTRING *value )
{
    return WindowsDuplicateString( impl_from_choices_kvp( iface )->key, value );
}

static HRESULT WINAPI choices_kvp_get_Value( __FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface, __FIVector_1_HSTRING **value )
{
    struct choices_kvp *impl = impl_from_choices_kvp( iface );
    if (!value) return E_POINTER;
    *value = impl->value;
    if (*value) __FIVector_1_HSTRING_AddRef( *value );
    return S_OK;
}

static const struct __FIKeyValuePair_2_HSTRING___FIVector_1_HSTRINGVtbl choices_kvp_vtbl =
{
    choices_kvp_QueryInterface,
    choices_kvp_AddRef,
    choices_kvp_Release,
    choices_kvp_GetIids,
    choices_kvp_GetRuntimeClassName,
    choices_kvp_GetTrustLevel,
    choices_kvp_get_Key,
    choices_kvp_get_Value,
};

static HRESULT choices_kvp_create( HSTRING key, __FIVector_1_HSTRING *val, __FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING **out )
{
    struct choices_kvp *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->__FIKeyValuePair_iface.lpVtbl = &choices_kvp_vtbl;
    winrt_obj_init_flat( &impl->core, &choices_kvp_type, &impl->__FIKeyValuePair_iface );
    WindowsDuplicateString( key, &impl->key );
    impl->value = val;
    if (val) __FIVector_1_HSTRING_AddRef( val );
    *out = &impl->__FIKeyValuePair_iface;
    return S_OK;
}

static HRESULT WINAPI choices_iterator_QueryInterface( __FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface, REFIID iid, void **out )
{
    struct choices_iterator *impl = impl_from_choices_iterator( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI choices_iterator_AddRef( __FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface )
{
    return winrt_obj_addref( &impl_from_choices_iterator( iface )->core );
}

static ULONG WINAPI choices_iterator_Release( __FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface )
{
    return winrt_obj_release( &impl_from_choices_iterator( iface )->core );
}

static HRESULT WINAPI choices_iterator_GetIids( __FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface, ULONG *c, IID **iids )
{
    return winrt_obj_get_iids( &choices_iterator_type, c, iids );
}
static HRESULT WINAPI choices_iterator_GetRuntimeClassName( __FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface, HSTRING *n )
{
    static const WCHAR name[] =
        L"Windows.Foundation.Collections.IIterator`1<Windows.Foundation.Collections.IKeyValuePair`2<String, Windows.Foundation.Collections.IVector`1<String>>>";
    return WindowsCreateString( name, ARRAY_SIZE( name ) - 1, n );
}
static HRESULT WINAPI choices_iterator_GetTrustLevel( __FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface, TrustLevel *l )
{
    if (!l) return E_POINTER;
    *l = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI choices_iterator_get_Current( __FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface,
                                                   __FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING **value )
{
    struct choices_iterator *impl = impl_from_choices_iterator( iface );
    HRESULT hr = E_BOUNDS;
    if (!value) return E_POINTER;
    *value = NULL;
    EnterCriticalSection( &impl->map->cs );
    if (impl->index < impl->map->count)
        hr = choices_kvp_create( impl->map->entries[impl->index].key, impl->map->entries[impl->index].value, value );
    LeaveCriticalSection( &impl->map->cs );
    return hr;
}

static HRESULT WINAPI choices_iterator_get_HasCurrent( __FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface, boolean *value )
{
    struct choices_iterator *impl = impl_from_choices_iterator( iface );
    if (!value) return E_POINTER;
    EnterCriticalSection( &impl->map->cs );
    *value = impl->index < impl->map->count;
    LeaveCriticalSection( &impl->map->cs );
    return S_OK;
}

static HRESULT WINAPI choices_iterator_MoveNext( __FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface, boolean *value )
{
    struct choices_iterator *impl = impl_from_choices_iterator( iface );
    if (!value) return E_POINTER;
    EnterCriticalSection( &impl->map->cs );
    if (impl->index < impl->map->count) ++impl->index;
    *value = impl->index < impl->map->count;
    LeaveCriticalSection( &impl->map->cs );
    return S_OK;
}

static HRESULT WINAPI choices_iterator_GetMany( __FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface, UINT32 size,
                                                __FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING **items, UINT32 *count )
{
    struct choices_iterator *impl = impl_from_choices_iterator( iface );
    UINT32 n = 0;
    if (!count) return E_POINTER;
    EnterCriticalSection( &impl->map->cs );
    while (n < size && impl->index + n < impl->map->count)
    {
        if (!items) { LeaveCriticalSection( &impl->map->cs ); return E_POINTER; }
        choices_kvp_create( impl->map->entries[impl->index + n].key, impl->map->entries[impl->index + n].value, &items[n] );
        ++n;
    }
    impl->index += n;
    LeaveCriticalSection( &impl->map->cs );
    *count = n;
    return S_OK;
}

static const struct __FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRINGVtbl choices_iterator_vtbl =
{
    choices_iterator_QueryInterface,
    choices_iterator_AddRef,
    choices_iterator_Release,
    choices_iterator_GetIids,
    choices_iterator_GetRuntimeClassName,
    choices_iterator_GetTrustLevel,
    choices_iterator_get_Current,
    choices_iterator_get_HasCurrent,
    choices_iterator_MoveNext,
    choices_iterator_GetMany,
};

static int choices_map_find( struct choices_map *impl, HSTRING key )
{
    UINT32 i;
    INT32 cmp;
    for (i = 0; i < impl->count; ++i)
    {
        if (SUCCEEDED(WindowsCompareStringOrdinal( impl->entries[i].key, key, &cmp )) && cmp == 0)
            return (int)i;
    }
    return -1;
}

static void WINAPI choices_map_destroy( struct winrt_obj *obj )
{
    struct choices_map *impl = CONTAINING_RECORD( obj, struct choices_map, core );
    UINT32 i;

    for (i = 0; i < impl->count; ++i)
    {
        WindowsDeleteString( impl->entries[i].key );
        if (impl->entries[i].value) __FIVector_1_HSTRING_Release( impl->entries[i].value );
    }
    free( impl->entries );
    DeleteCriticalSection( &impl->cs );
    free( impl );
}
static const struct winrt_flat_face_entry choices_map_faces[] =
{
    { &IID___FIMap_2_HSTRING___FIVector_1_HSTRING,
      offsetof( struct choices_map, __FIMap_2_HSTRING___FIVector_1_HSTRING_iface ) },
    { &IID___FIMapView_2_HSTRING___FIVector_1_HSTRING,
      offsetof( struct choices_map, __FIMapView_2_HSTRING___FIVector_1_HSTRING_iface ) },
    { &IID___FIIterable_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING,
      offsetof( struct choices_map, __FIIterable_iface ) },
};
static const GUID *const choices_map_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type choices_map_type =
{
    "Windows.Foundation.Collections.IMap`2<String, Windows.Foundation.Collections.IVector`1<String>>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, choices_map_destroy,
    choices_map_reject_iids, ARRAY_SIZE( choices_map_reject_iids ),
    choices_map_faces, ARRAY_SIZE( choices_map_faces ),
};

static HRESULT WINAPI choices_map_QueryInterface( __FIMap_2_HSTRING___FIVector_1_HSTRING *iface, REFIID iid, void **out )
{
    struct choices_map *impl = impl_from_choices_map( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI choices_map_AddRef( __FIMap_2_HSTRING___FIVector_1_HSTRING *iface )
{
    return winrt_obj_addref( &impl_from_choices_map( iface )->core );
}

static ULONG WINAPI choices_map_Release( __FIMap_2_HSTRING___FIVector_1_HSTRING *iface )
{
    return winrt_obj_release( &impl_from_choices_map( iface )->core );
}

static HRESULT WINAPI choices_map_GetIids( __FIMap_2_HSTRING___FIVector_1_HSTRING *iface, ULONG *c, IID **iids )
{
    return winrt_obj_get_iids( &choices_map_type, c, iids );
}
static HRESULT WINAPI choices_map_GetRuntimeClassName( __FIMap_2_HSTRING___FIVector_1_HSTRING *iface, HSTRING *n )
{
    static const WCHAR name[] =
        L"Windows.Foundation.Collections.IMap`2<String, Windows.Foundation.Collections.IVector`1<String>>";
    return WindowsCreateString( name, ARRAY_SIZE( name ) - 1, n );
}
static HRESULT WINAPI choices_map_GetTrustLevel( __FIMap_2_HSTRING___FIVector_1_HSTRING *iface, TrustLevel *l )
{
    if (!l) return E_POINTER;
    *l = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI choices_map_Lookup( __FIMap_2_HSTRING___FIVector_1_HSTRING *iface, HSTRING key, __FIVector_1_HSTRING **value )
{
    struct choices_map *impl = impl_from_choices_map( iface );
    int idx;
    if (!value) return E_POINTER;
    *value = NULL;
    EnterCriticalSection( &impl->cs );
    idx = choices_map_find( impl, key );
    if (idx >= 0)
    {
        *value = impl->entries[idx].value;
        if (*value) __FIVector_1_HSTRING_AddRef( *value );
    }
    LeaveCriticalSection( &impl->cs );
    return idx >= 0 ? S_OK : E_BOUNDS;
}

static HRESULT WINAPI choices_map_get_Size( __FIMap_2_HSTRING___FIVector_1_HSTRING *iface, UINT32 *size )
{
    struct choices_map *impl = impl_from_choices_map( iface );
    if (!size) return E_POINTER;
    EnterCriticalSection( &impl->cs );
    *size = impl->count;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT WINAPI choices_map_HasKey( __FIMap_2_HSTRING___FIVector_1_HSTRING *iface, HSTRING key, boolean *found )
{
    struct choices_map *impl = impl_from_choices_map( iface );
    if (!found) return E_POINTER;
    EnterCriticalSection( &impl->cs );
    *found = choices_map_find( impl, key ) >= 0;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT WINAPI choices_map_GetView( __FIMap_2_HSTRING___FIVector_1_HSTRING *iface, __FIMapView_2_HSTRING___FIVector_1_HSTRING **view )
{
    struct choices_map *impl = impl_from_choices_map( iface );
    if (!view) return E_POINTER;
    *view = &impl->__FIMapView_2_HSTRING___FIVector_1_HSTRING_iface;
    IInspectable_AddRef( (IInspectable *)*view );
    return S_OK;
}

static HRESULT WINAPI choices_map_Insert( __FIMap_2_HSTRING___FIVector_1_HSTRING *iface, HSTRING key, __FIVector_1_HSTRING *value, boolean *replaced )
{
    struct choices_map *impl = impl_from_choices_map( iface );
    int idx;
    HSTRING key_copy = NULL;
    HRESULT hr;

    if (!replaced) return E_POINTER;
    if (key && FAILED(hr = WindowsDuplicateString( key, &key_copy ))) return hr;
    EnterCriticalSection( &impl->cs );
    idx = choices_map_find( impl, key );
    if (idx >= 0)
    {
        if (key_copy) WindowsDeleteString( key_copy );
        if (impl->entries[idx].value) __FIVector_1_HSTRING_Release( impl->entries[idx].value );
        impl->entries[idx].value = value;
        if (value) __FIVector_1_HSTRING_AddRef( value );
        *replaced = TRUE;
    }
    else
    {
        if (impl->count == impl->capacity)
        {
            UINT32 new_cap = impl->capacity ? impl->capacity * 2 : 8;
            struct choices_entry *grown = realloc( impl->entries, new_cap * sizeof(*grown) );
            if (!grown)
            {
                LeaveCriticalSection( &impl->cs );
                if (key_copy) WindowsDeleteString( key_copy );
                return E_OUTOFMEMORY;
            }
            impl->entries = grown;
            impl->capacity = new_cap;
        }
        impl->entries[impl->count].key = key_copy;
        impl->entries[impl->count].value = value;
        if (value) __FIVector_1_HSTRING_AddRef( value );
        impl->count++;
        *replaced = FALSE;
    }
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT WINAPI choices_map_Remove( __FIMap_2_HSTRING___FIVector_1_HSTRING *iface, HSTRING key )
{
    struct choices_map *impl = impl_from_choices_map( iface );
    int idx;
    EnterCriticalSection( &impl->cs );
    idx = choices_map_find( impl, key );
    if (idx >= 0)
    {
        WindowsDeleteString( impl->entries[idx].key );
        if (impl->entries[idx].value) __FIVector_1_HSTRING_Release( impl->entries[idx].value );
        if ((UINT32)idx + 1 < impl->count)
            memmove( &impl->entries[idx], &impl->entries[idx + 1], (impl->count - idx - 1) * sizeof(*impl->entries) );
        impl->count--;
    }
    LeaveCriticalSection( &impl->cs );
    return idx >= 0 ? S_OK : E_BOUNDS;
}

static HRESULT WINAPI choices_map_Clear( __FIMap_2_HSTRING___FIVector_1_HSTRING *iface )
{
    struct choices_map *impl = impl_from_choices_map( iface );
    UINT32 i;
    EnterCriticalSection( &impl->cs );
    for (i = 0; i < impl->count; ++i)
    {
        WindowsDeleteString( impl->entries[i].key );
        if (impl->entries[i].value) __FIVector_1_HSTRING_Release( impl->entries[i].value );
    }
    impl->count = 0;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static const struct __FIMap_2_HSTRING___FIVector_1_HSTRINGVtbl choices_map_vtbl =
{
    choices_map_QueryInterface,
    choices_map_AddRef,
    choices_map_Release,
    choices_map_GetIids,
    choices_map_GetRuntimeClassName,
    choices_map_GetTrustLevel,
    choices_map_Lookup,
    choices_map_get_Size,
    choices_map_HasKey,
    choices_map_GetView,
    choices_map_Insert,
    choices_map_Remove,
    choices_map_Clear,
};

DEFINE_IINSPECTABLE_( choices_map_view, __FIMapView_2_HSTRING___FIVector_1_HSTRING, struct choices_map, impl_from_choices_map_view, __FIMapView_2_HSTRING___FIVector_1_HSTRING_iface, &impl->__FIMap_2_HSTRING___FIVector_1_HSTRING_iface )

static HRESULT WINAPI choices_map_view_Lookup( __FIMapView_2_HSTRING___FIVector_1_HSTRING *iface, HSTRING key, __FIVector_1_HSTRING **value )
{
    return choices_map_Lookup( &impl_from_choices_map_view( iface )->__FIMap_2_HSTRING___FIVector_1_HSTRING_iface, key, value );
}

static HRESULT WINAPI choices_map_view_get_Size( __FIMapView_2_HSTRING___FIVector_1_HSTRING *iface, UINT32 *size )
{
    return choices_map_get_Size( &impl_from_choices_map_view( iface )->__FIMap_2_HSTRING___FIVector_1_HSTRING_iface, size );
}

static HRESULT WINAPI choices_map_view_HasKey( __FIMapView_2_HSTRING___FIVector_1_HSTRING *iface, HSTRING key, boolean *found )
{
    return choices_map_HasKey( &impl_from_choices_map_view( iface )->__FIMap_2_HSTRING___FIVector_1_HSTRING_iface, key, found );
}

static HRESULT WINAPI choices_map_view_Split( __FIMapView_2_HSTRING___FIVector_1_HSTRING *iface,
                                            __FIMapView_2_HSTRING___FIVector_1_HSTRING **first,
                                            __FIMapView_2_HSTRING___FIVector_1_HSTRING **second )
{
    if (!first || !second) return E_POINTER;
    *first = NULL;
    *second = NULL;
    return S_OK;
}

static const struct __FIMapView_2_HSTRING___FIVector_1_HSTRINGVtbl choices_map_view_vtbl =
{
    choices_map_view_QueryInterface,
    choices_map_view_AddRef,
    choices_map_view_Release,
    choices_map_view_GetIids,
    choices_map_view_GetRuntimeClassName,
    choices_map_view_GetTrustLevel,
    choices_map_view_Lookup,
    choices_map_view_get_Size,
    choices_map_view_HasKey,
    choices_map_view_Split,
};

DEFINE_IINSPECTABLE_( choices_iterable, __FIIterable_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING, struct choices_map, impl_from_choices_iterable, __FIIterable_iface, &impl->__FIMap_2_HSTRING___FIVector_1_HSTRING_iface )

static HRESULT WINAPI choices_iterable_First( __FIIterable_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING *iface,
                                              __FIIterator_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING **value )
{
    struct choices_map *impl = impl_from_choices_iterable( iface );
    struct choices_iterator *iter;

    if (!value) return E_POINTER;
    if (!(iter = calloc( 1, sizeof(*iter) ))) return E_OUTOFMEMORY;
    iter->__FIIterator_iface.lpVtbl = &choices_iterator_vtbl;
    winrt_obj_init_flat( &iter->core, &choices_iterator_type, &iter->__FIIterator_iface );
    iter->map = impl;
    __FIMap_2_HSTRING___FIVector_1_HSTRING_AddRef( &impl->__FIMap_2_HSTRING___FIVector_1_HSTRING_iface );
    *value = &iter->__FIIterator_iface;
    return S_OK;
}

static const struct __FIIterable_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRINGVtbl choices_iterable_vtbl =
{
    choices_iterable_QueryInterface,
    choices_iterable_AddRef,
    choices_iterable_Release,
    choices_iterable_GetIids,
    choices_iterable_GetRuntimeClassName,
    choices_iterable_GetTrustLevel,
    choices_iterable_First,
};

struct choices_map *choices_map_create( void )
{
    struct choices_map *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->__FIMap_2_HSTRING___FIVector_1_HSTRING_iface.lpVtbl = &choices_map_vtbl;
    impl->__FIMapView_2_HSTRING___FIVector_1_HSTRING_iface.lpVtbl = &choices_map_view_vtbl;
    impl->__FIIterable_iface.lpVtbl = &choices_iterable_vtbl;
    winrt_obj_init_flat( &impl->core, &choices_map_type, &impl->__FIMap_2_HSTRING___FIVector_1_HSTRING_iface );
    InitializeCriticalSection( &impl->cs );
    return impl;
}
