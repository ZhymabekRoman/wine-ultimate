/* WinRT Windows.ApplicationModel Store Generic Collections & Async Helpers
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

#include "store_private.h"
#include "wine/winrt_tracker_face.h"

WINE_DEFAULT_DEBUG_CHANNEL(model);

/* WinRT generic collection implementation conforming to ABI:
 * IVectorView<T>, IMapView<K, V>, IIterable<T>, IIterator<T>, IKeyValuePair<K, V> */

static const GUID IID_IReferenceTrackerManager =
    { 0x3cf184b4, 0x7ccb, 0x4dda, { 0x84, 0x55, 0x7e, 0x39, 0x35, 0xe2, 0x37, 0xf3 } };
static const GUID IID_IReferenceTrackerTarget =
    { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };

/* Generic IIDs */
const GUID IID_IVectorView_Object =
    { 0xa6487363, 0xb074, 0x5c60, { 0xab, 0x16, 0x86, 0x6d, 0xce, 0x4e, 0xe5, 0x4d } };
const GUID IID_IIterable_Object =
    { 0x092b849b, 0x60b1, 0x52be, { 0xa4, 0x4a, 0x6f, 0xe8, 0xe9, 0x33, 0xcb, 0xe4 } };
static const GUID IID_IIterator_Object =
    { 0x44a94f2d, 0x04f8, 0x5091, { 0xb3, 0x36, 0xbe, 0x78, 0x92, 0xdd, 0x10, 0xbe } };
static const GUID IID_IMapView_Object =
    { 0x236aac9d, 0xfb12, 0x5c4d, { 0xa4, 0x1c, 0x9e, 0x44, 0x5f, 0xb4, 0xd7, 0xec } };
static const GUID IID_IKeyValuePair_Object =
    { 0x09335560, 0x6c6b, 0x5a26, { 0x93, 0x48, 0x97, 0xb7, 0x81, 0x13, 0x2b, 0x20 } };
static const GUID IID_IIterable_KeyValuePair_Object =
    { 0xcf2c8067, 0xa319, 0x570b, { 0xa2, 0x40, 0xd9, 0x30, 0x22, 0x05, 0xec, 0x92 } };
static const GUID IID_IIterator_KeyValuePair_Object =
    { 0xf3c2dc13, 0x6484, 0x5da6, { 0x9e, 0x3c, 0xdc, 0x03, 0x37, 0x4b, 0x0b, 0x36 } };

struct winrt_vector_iterator
{
    const void *vtbl_iterator;
    struct winrt_obj core;
    struct winrt_vector_view *vector;
    UINT32 index;
};

struct winrt_map_iterator
{
    const void *vtbl_iterator;
    struct winrt_obj core;
    struct winrt_map_view *map;
    UINT32 index;
};

struct winrt_key_value_pair
{
    const void *vtbl_kv;
    struct winrt_obj core;
    HSTRING key;
    IInspectable *value;
    GUID kv_iid;
};

static void WINAPI kv_destroy( struct winrt_obj *obj )
{
    struct winrt_key_value_pair *impl = CONTAINING_RECORD( obj, struct winrt_key_value_pair, core );
    WindowsDeleteString( impl->key );
    if (impl->value) IInspectable_Release( impl->value );
    free( impl );
}

static const struct winrt_flat_face_entry kv_faces[] =
{
    { &IID_IKeyValuePair_Object, offsetof( struct winrt_key_value_pair, vtbl_kv ) },
};
static const GUID *const kv_reject_iids[] =
{
    &IID_IReferenceTrackerManager,
    &IID_IReferenceTrackerTarget,
};
static const struct winrt_type kv_type =
{
    "Windows.Foundation.Collections.IKeyValuePair`2",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, kv_destroy,
    kv_reject_iids, ARRAY_SIZE( kv_reject_iids ),
    kv_faces, ARRAY_SIZE( kv_faces ),
};

static HRESULT WINAPI kv_dynamic_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct winrt_key_value_pair *impl = CONTAINING_RECORD( obj, struct winrt_key_value_pair, core );

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
        return RoapiGetTrackerFace( obj->base, 20, 0, out );
    if (IsEqualGUID( iid, &impl->kv_iid ))
    {
        if (out) *out = (void *)&impl->vtbl_kv;
        winrt_obj_addref( obj );
        return S_OK;
    }
    if (out) *out = NULL;
    return E_NOINTERFACE;
}

static inline struct winrt_key_value_pair *impl_from_kv( void *iface )
{
    return (struct winrt_key_value_pair *)iface;
}
static HRESULT WINAPI kv_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winrt_key_value_pair *impl = impl_from_kv( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI kv_AddRef( void *iface )
{
    return winrt_obj_addref( &impl_from_kv( iface )->core );
}
static ULONG WINAPI kv_Release( void *iface )
{
    return winrt_obj_release( &impl_from_kv( iface )->core );
}
static HRESULT WINAPI kv_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &kv_type, count, iids );
}
static HRESULT WINAPI kv_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Foundation.Collections.IKeyValuePair`2";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}
static HRESULT WINAPI kv_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust; return S_OK;
}
static HRESULT WINAPI kv_get_Key( void *iface, HSTRING *key )
{
    struct winrt_key_value_pair *impl = impl_from_kv( iface );
    if (!key) return E_POINTER;
    return WindowsDuplicateString( impl->key, key );
}
static HRESULT WINAPI kv_get_Value( void *iface, IInspectable **value )
{
    struct winrt_key_value_pair *impl = impl_from_kv( iface );
    if (!value) return E_POINTER;
    *value = impl->value;
    if (*value) IInspectable_AddRef( *value );
    return S_OK;
}
static const void *winrt_kv_vtbl[] =
{
    kv_QueryInterface,
    kv_AddRef,
    kv_Release,
    kv_GetIids,
    kv_GetRuntimeClassName,
    kv_GetTrustLevel,
    kv_get_Key,
    kv_get_Value,
};

static IInspectable *create_key_value_pair( HSTRING key, IInspectable *value, const GUID *kv_iid )
{
    struct winrt_key_value_pair *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->vtbl_kv = winrt_kv_vtbl;
    winrt_obj_init_flat( &impl->core, &kv_type, &impl->vtbl_kv );
    impl->core.tracker_face = kv_dynamic_face;
    WindowsDuplicateString( key, &impl->key );
    impl->value = value;
    if (impl->value) IInspectable_AddRef( impl->value );
    if (kv_iid) impl->kv_iid = *kv_iid;
    return (IInspectable *)&impl->vtbl_kv;
}

static void WINAPI vector_view_destroy( struct winrt_obj *obj )
{
    struct winrt_vector_view *impl = CONTAINING_RECORD( obj, struct winrt_vector_view, core );
    UINT32 i;

    for (i = 0; i < impl->count; i++)
    {
        if (impl->items[i]) IInspectable_Release( impl->items[i] );
    }
    free( impl->items );
    free( impl );
}

static const struct winrt_flat_face_entry vector_view_faces[] =
{
    { &IID_IVectorView_Object, offsetof( struct winrt_vector_view, vtbl_vector ) },
    { &IID_IIterable_Object, offsetof( struct winrt_vector_view, vtbl_iterable ) },
};
static const GUID *const vector_view_reject_iids[] =
{
    &IID_IReferenceTrackerManager,
    &IID_IReferenceTrackerTarget,
};
static const struct winrt_type vector_view_type =
{
    "Windows.Foundation.Collections.IVectorView`1",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, vector_view_destroy,
    vector_view_reject_iids, ARRAY_SIZE( vector_view_reject_iids ),
    vector_view_faces, ARRAY_SIZE( vector_view_faces ),
};

static HRESULT WINAPI vector_view_dynamic_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct winrt_vector_view *impl = CONTAINING_RECORD( obj, struct winrt_vector_view, core );

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
        return RoapiGetTrackerFace( obj->base, 20, 0, out );
    if (IsEqualGUID( iid, &impl->vector_iid ))
    {
        if (out) *out = (void *)&impl->vtbl_vector;
        winrt_obj_addref( obj );
        return S_OK;
    }
    if (IsEqualGUID( iid, &impl->iterable_iid ))
    {
        if (out) *out = (void *)&impl->vtbl_iterable;
        winrt_obj_addref( obj );
        return S_OK;
    }
    if (out) *out = NULL;
    return E_NOINTERFACE;
}

static void WINAPI vector_iterator_destroy( struct winrt_obj *obj )
{
    struct winrt_vector_iterator *impl = CONTAINING_RECORD( obj, struct winrt_vector_iterator, core );
    winrt_obj_release( &impl->vector->core );
    free( impl );
}

static const struct winrt_flat_face_entry vector_iterator_faces[] =
{
    { &IID_IIterator_Object, offsetof( struct winrt_vector_iterator, vtbl_iterator ) },
};
static const struct winrt_type vector_iterator_type =
{
    "Windows.Foundation.Collections.IIterator`1",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, vector_iterator_destroy,
    vector_view_reject_iids, ARRAY_SIZE( vector_view_reject_iids ),
    vector_iterator_faces, ARRAY_SIZE( vector_iterator_faces ),
};

static HRESULT WINAPI vector_iterator_dynamic_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct winrt_vector_iterator *impl = CONTAINING_RECORD( obj, struct winrt_vector_iterator, core );

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
        return RoapiGetTrackerFace( obj->base, 20, 0, out );
    if (IsEqualGUID( iid, &impl->vector->iterator_iid ))
    {
        if (out) *out = (void *)&impl->vtbl_iterator;
        winrt_obj_addref( obj );
        return S_OK;
    }
    if (out) *out = NULL;
    return E_NOINTERFACE;
}

static inline struct winrt_vector_view *impl_from_vector( void *iface )
{
    return (struct winrt_vector_view *)iface;
}
static inline struct winrt_vector_view *impl_from_vector_iterable( void *iface )
{
    return (struct winrt_vector_view *)((char *)iface - sizeof(void *));
}
static inline struct winrt_vector_iterator *impl_from_vector_iter( void *iface )
{
    return (struct winrt_vector_iterator *)iface;
}

static HRESULT WINAPI vector_view_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winrt_vector_view *impl = impl_from_vector( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI vector_view_AddRef( void *iface )
{
    return winrt_obj_addref( &impl_from_vector( iface )->core );
}
ULONG WINAPI vector_view_Release( void *iface )
{
    return winrt_obj_release( &impl_from_vector( iface )->core );
}
static HRESULT WINAPI vector_view_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &vector_view_type, count, iids );
}
static HRESULT WINAPI vector_view_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Foundation.Collections.IVectorView`1";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}
static HRESULT WINAPI vector_view_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust; return S_OK;
}
static HRESULT WINAPI vector_view_GetAt( void *iface, UINT32 index, IInspectable **item )
{
    struct winrt_vector_view *impl = impl_from_vector( iface );
    if (!item) return E_POINTER;
    if (index >= impl->count) { *item = NULL; return E_BOUNDS; }
    *item = impl->items[index];
    if (*item) IInspectable_AddRef( *item );
    return S_OK;
}
static HRESULT WINAPI vector_view_get_Size( void *iface, UINT32 *size )
{
    struct winrt_vector_view *impl = impl_from_vector( iface );
    if (!size) return E_POINTER;
    *size = impl->count;
    return S_OK;
}
static HRESULT WINAPI vector_view_IndexOf( void *iface, IInspectable *item, UINT32 *index, boolean *found )
{
    struct winrt_vector_view *impl = impl_from_vector( iface );
    if (!index || !found) return E_POINTER;
    for (UINT32 i = 0; i < impl->count; i++)
    {
        if (impl->items[i] == item)
        {
            *index = i;
            *found = TRUE;
            return S_OK;
        }
    }
    *index = 0;
    *found = FALSE;
    return S_OK;
}
static HRESULT WINAPI vector_view_GetMany( void *iface, UINT32 start_index, UINT32 count, IInspectable **items, UINT32 *actual )
{
    struct winrt_vector_view *impl = impl_from_vector( iface );
    UINT32 i, num;
    if (!actual) return E_POINTER;
    if (start_index >= impl->count) { *actual = 0; return S_OK; }
    num = min( count, impl->count - start_index );
    for (i = 0; i < num; i++)
    {
        items[i] = impl->items[start_index + i];
        if (items[i]) IInspectable_AddRef( items[i] );
    }
    *actual = num;
    return S_OK;
}

static HRESULT WINAPI vector_iter_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winrt_vector_iterator *impl = impl_from_vector_iter( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI vector_iter_AddRef( void *iface )
{
    return winrt_obj_addref( &impl_from_vector_iter( iface )->core );
}
static ULONG WINAPI vector_iter_Release( void *iface )
{
    return winrt_obj_release( &impl_from_vector_iter( iface )->core );
}
static HRESULT WINAPI vector_iter_get_Current( void *iface, IInspectable **item )
{
    struct winrt_vector_iterator *impl = impl_from_vector_iter( iface );
    if (!item) return E_POINTER;
    if (impl->index >= impl->vector->count) { *item = NULL; return E_BOUNDS; }
    *item = impl->vector->items[impl->index];
    if (*item) IInspectable_AddRef( *item );
    return S_OK;
}
static HRESULT WINAPI vector_iter_get_HasCurrent( void *iface, boolean *has )
{
    struct winrt_vector_iterator *impl = impl_from_vector_iter( iface );
    if (!has) return E_POINTER;
    *has = (impl->index < impl->vector->count);
    return S_OK;
}
static HRESULT WINAPI vector_iter_MoveNext( void *iface, boolean *has )
{
    struct winrt_vector_iterator *impl = impl_from_vector_iter( iface );
    if (!has) return E_POINTER;
    if (impl->index < impl->vector->count) impl->index++;
    *has = (impl->index < impl->vector->count);
    return S_OK;
}
static HRESULT WINAPI vector_iter_GetMany( void *iface, UINT32 count, IInspectable **items, UINT32 *actual )
{
    struct winrt_vector_iterator *impl = impl_from_vector_iter( iface );
    HRESULT hr = vector_view_GetMany( &impl->vector->vtbl_vector, impl->index, count, items, actual );
    if (SUCCEEDED(hr)) impl->index += *actual;
    return hr;
}
static HRESULT WINAPI vector_iter_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &vector_iterator_type, count, iids );
}

static const void *winrt_vector_iter_vtbl[] =
{
    vector_iter_QueryInterface,
    vector_iter_AddRef,
    vector_iter_Release,
    vector_iter_GetIids,
    vector_view_GetRuntimeClassName,
    vector_view_GetTrustLevel,
    vector_iter_get_Current,
    vector_iter_get_HasCurrent,
    vector_iter_MoveNext,
    vector_iter_GetMany,
};

static HRESULT WINAPI vector_iterable_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winrt_vector_view *impl = impl_from_vector_iterable( iface );
    return vector_view_QueryInterface( &impl->vtbl_vector, iid, out );
}
static ULONG WINAPI vector_iterable_AddRef( void *iface )
{
    return vector_view_AddRef( &impl_from_vector_iterable( iface )->vtbl_vector );
}
static ULONG WINAPI vector_iterable_Release( void *iface )
{
    return vector_view_Release( &impl_from_vector_iterable( iface )->vtbl_vector );
}
static HRESULT WINAPI vector_iterable_First( void *iface, void **iter )
{
    struct winrt_vector_view *impl = impl_from_vector_iterable( iface );
    struct winrt_vector_iterator *it;
    if (!iter) return E_POINTER;
    if (!(it = calloc( 1, sizeof(*it) ))) return E_OUTOFMEMORY;
    it->vtbl_iterator = winrt_vector_iter_vtbl;
    winrt_obj_init_flat( &it->core, &vector_iterator_type, &it->vtbl_iterator );
    it->core.tracker_face = vector_iterator_dynamic_face;
    it->vector = impl;
    vector_view_AddRef( &impl->vtbl_vector );
    it->index = 0;
    *iter = &it->vtbl_iterator;
    return S_OK;
}
static const void *winrt_vector_iterable_vtbl[] =
{
    vector_iterable_QueryInterface,
    vector_iterable_AddRef,
    vector_iterable_Release,
    vector_view_GetIids,
    vector_view_GetRuntimeClassName,
    vector_view_GetTrustLevel,
    vector_iterable_First,
};

static const void *winrt_vector_view_vtbl[] =
{
    vector_view_QueryInterface,
    vector_view_AddRef,
    vector_view_Release,
    vector_view_GetIids,
    vector_view_GetRuntimeClassName,
    vector_view_GetTrustLevel,
    vector_view_GetAt,
    vector_view_get_Size,
    vector_view_IndexOf,
    vector_view_GetMany,
};

struct winrt_vector_view *store_create_vector_view( IInspectable **items, UINT32 count,
                                                    const GUID *vec_iid, const GUID *iter_iid )
{
    struct winrt_vector_view *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->vtbl_vector = winrt_vector_view_vtbl;
    impl->vtbl_iterable = winrt_vector_iterable_vtbl;
    winrt_obj_init_flat( &impl->core, &vector_view_type, &impl->vtbl_vector );
    impl->core.tracker_face = vector_view_dynamic_face;
    if (vec_iid) impl->vector_iid = *vec_iid;
    if (iter_iid) impl->iterable_iid = *iter_iid;
    impl->count = count;
    if (count)
    {
        impl->items = calloc( count, sizeof(IInspectable *) );
        for (UINT32 i = 0; i < count; i++)
        {
            impl->items[i] = items[i];
            if (impl->items[i]) IInspectable_AddRef( impl->items[i] );
        }
    }
    return impl;
}

static void WINAPI map_view_destroy( struct winrt_obj *obj )
{
    struct winrt_map_view *impl = CONTAINING_RECORD( obj, struct winrt_map_view, core );
    UINT32 i;

    for (i = 0; i < impl->count; i++)
    {
        WindowsDeleteString( impl->keys[i] );
        if (impl->values[i]) IInspectable_Release( impl->values[i] );
    }
    free( impl->keys );
    free( impl->values );
    free( impl );
}

static const struct winrt_flat_face_entry map_view_faces[] =
{
    { &IID_IMapView_Object, offsetof( struct winrt_map_view, vtbl_map ) },
    { &IID_IIterable_KeyValuePair_Object, offsetof( struct winrt_map_view, vtbl_iterable ) },
};
static const GUID *const map_view_reject_iids[] =
{
    &IID_IReferenceTrackerManager,
    &IID_IReferenceTrackerTarget,
};
static const struct winrt_type map_view_type =
{
    "Windows.Foundation.Collections.IMapView`2",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, map_view_destroy,
    map_view_reject_iids, ARRAY_SIZE( map_view_reject_iids ),
    map_view_faces, ARRAY_SIZE( map_view_faces ),
};

static HRESULT WINAPI map_view_dynamic_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct winrt_map_view *impl = CONTAINING_RECORD( obj, struct winrt_map_view, core );

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
        return RoapiGetTrackerFace( obj->base, 20, 0, out );
    if (IsEqualGUID( iid, &impl->map_iid ))
    {
        if (out) *out = (void *)&impl->vtbl_map;
        winrt_obj_addref( obj );
        return S_OK;
    }
    if (IsEqualGUID( iid, &impl->iterable_iid ))
    {
        if (out) *out = (void *)&impl->vtbl_iterable;
        winrt_obj_addref( obj );
        return S_OK;
    }
    if (out) *out = NULL;
    return E_NOINTERFACE;
}

static void WINAPI map_iterator_destroy( struct winrt_obj *obj )
{
    struct winrt_map_iterator *impl = CONTAINING_RECORD( obj, struct winrt_map_iterator, core );
    winrt_obj_release( &impl->map->core );
    free( impl );
}

static const struct winrt_flat_face_entry map_iterator_faces[] =
{
    { &IID_IIterator_KeyValuePair_Object, offsetof( struct winrt_map_iterator, vtbl_iterator ) },
};
static const struct winrt_type map_iterator_type =
{
    "Windows.Foundation.Collections.IIterator`2",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, map_iterator_destroy,
    map_view_reject_iids, ARRAY_SIZE( map_view_reject_iids ),
    map_iterator_faces, ARRAY_SIZE( map_iterator_faces ),
};

static HRESULT WINAPI map_iterator_dynamic_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct winrt_map_iterator *impl = CONTAINING_RECORD( obj, struct winrt_map_iterator, core );

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
        return RoapiGetTrackerFace( obj->base, 20, 0, out );
    if (IsEqualGUID( iid, &impl->map->iterator_iid ))
    {
        if (out) *out = (void *)&impl->vtbl_iterator;
        winrt_obj_addref( obj );
        return S_OK;
    }
    if (out) *out = NULL;
    return E_NOINTERFACE;
}

static inline struct winrt_map_view *impl_from_map( void *iface )
{
    return (struct winrt_map_view *)iface;
}
static inline struct winrt_map_view *impl_from_map_iterable( void *iface )
{
    return (struct winrt_map_view *)((char *)iface - sizeof(void *));
}
static inline struct winrt_map_iterator *impl_from_map_iter( void *iface )
{
    return (struct winrt_map_iterator *)iface;
}

static HRESULT WINAPI map_view_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winrt_map_view *impl = impl_from_map( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI map_view_AddRef( void *iface )
{
    return winrt_obj_addref( &impl_from_map( iface )->core );
}
ULONG WINAPI map_view_Release( void *iface )
{
    return winrt_obj_release( &impl_from_map( iface )->core );
}
static HRESULT WINAPI map_view_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &map_view_type, count, iids );
}
static HRESULT WINAPI map_view_Lookup( void *iface, HSTRING key, IInspectable **value )
{
    struct winrt_map_view *impl = impl_from_map( iface );
    const WCHAR *raw_key = WindowsGetStringRawBuffer( key, NULL );
    if (!value) return E_POINTER;
    if (!raw_key) { *value = NULL; return E_BOUNDS; }
    for (UINT32 i = 0; i < impl->count; i++)
    {
        const WCHAR *k = WindowsGetStringRawBuffer( impl->keys[i], NULL );
        if (k && !wcscmp( k, raw_key ))
        {
            *value = impl->values[i];
            if (*value) IInspectable_AddRef( *value );
            return S_OK;
        }
    }
    *value = NULL;
    return E_BOUNDS;
}
static HRESULT WINAPI map_view_get_Size( void *iface, UINT32 *size )
{
    struct winrt_map_view *impl = impl_from_map( iface );
    if (!size) return E_POINTER;
    *size = impl->count;
    return S_OK;
}
static HRESULT WINAPI map_view_HasKey( void *iface, HSTRING key, boolean *found )
{
    struct winrt_map_view *impl = impl_from_map( iface );
    const WCHAR *raw_key = WindowsGetStringRawBuffer( key, NULL );
    if (!found) return E_POINTER;
    if (!raw_key) { *found = FALSE; return S_OK; }
    for (UINT32 i = 0; i < impl->count; i++)
    {
        const WCHAR *k = WindowsGetStringRawBuffer( impl->keys[i], NULL );
        if (k && !wcscmp( k, raw_key ))
        {
            *found = TRUE;
            return S_OK;
        }
    }
    *found = FALSE;
    return S_OK;
}
static HRESULT WINAPI map_view_Split( void *iface, void **first, void **second )
{
    if (first) *first = NULL;
    if (second) *second = NULL;
    return S_OK;
}
static const void *winrt_map_view_vtbl[] =
{
    map_view_QueryInterface,
    map_view_AddRef,
    map_view_Release,
    map_view_GetIids,
    vector_view_GetRuntimeClassName,
    vector_view_GetTrustLevel,
    map_view_Lookup,
    map_view_get_Size,
    map_view_HasKey,
    map_view_Split,
};

static HRESULT WINAPI map_iter_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winrt_map_iterator *impl = impl_from_map_iter( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI map_iter_AddRef( void *iface )
{
    return winrt_obj_addref( &impl_from_map_iter( iface )->core );
}
static ULONG WINAPI map_iter_Release( void *iface )
{
    return winrt_obj_release( &impl_from_map_iter( iface )->core );
}
static HRESULT WINAPI map_iter_get_Current( void *iface, IInspectable **item )
{
    struct winrt_map_iterator *impl = impl_from_map_iter( iface );
    if (!item) return E_POINTER;
    if (impl->index >= impl->map->count) { *item = NULL; return E_BOUNDS; }
    *item = create_key_value_pair( impl->map->keys[impl->index], impl->map->values[impl->index], &impl->map->kv_iid );
    return *item ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI map_iter_get_HasCurrent( void *iface, boolean *has )
{
    struct winrt_map_iterator *impl = impl_from_map_iter( iface );
    if (!has) return E_POINTER;
    *has = (impl->index < impl->map->count);
    return S_OK;
}
static HRESULT WINAPI map_iter_MoveNext( void *iface, boolean *has )
{
    struct winrt_map_iterator *impl = impl_from_map_iter( iface );
    if (!has) return E_POINTER;
    if (impl->index < impl->map->count) impl->index++;
    *has = (impl->index < impl->map->count);
    return S_OK;
}
static HRESULT WINAPI map_iter_GetMany( void *iface, UINT32 count, IInspectable **items, UINT32 *actual )
{
    struct winrt_map_iterator *impl = impl_from_map_iter( iface );
    UINT32 i, num;
    if (!actual) return E_POINTER;
    if (impl->index >= impl->map->count) { *actual = 0; return S_OK; }
    num = min( count, impl->map->count - impl->index );
    for (i = 0; i < num; i++)
    {
        items[i] = create_key_value_pair( impl->map->keys[impl->index + i], impl->map->values[impl->index + i], &impl->map->kv_iid );
    }
    impl->index += num;
    *actual = num;
    return S_OK;
}
static HRESULT WINAPI map_iter_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &map_iterator_type, count, iids );
}

static const void *winrt_map_iter_vtbl[] =
{
    map_iter_QueryInterface,
    map_iter_AddRef,
    map_iter_Release,
    map_iter_GetIids,
    vector_view_GetRuntimeClassName,
    vector_view_GetTrustLevel,
    map_iter_get_Current,
    map_iter_get_HasCurrent,
    map_iter_MoveNext,
    map_iter_GetMany,
};

static HRESULT WINAPI map_iterable_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winrt_map_view *impl = impl_from_map_iterable( iface );
    return map_view_QueryInterface( &impl->vtbl_map, iid, out );
}
static ULONG WINAPI map_iterable_AddRef( void *iface )
{
    return map_view_AddRef( &impl_from_map_iterable( iface )->vtbl_map );
}
static ULONG WINAPI map_iterable_Release( void *iface )
{
    return map_view_Release( &impl_from_map_iterable( iface )->vtbl_map );
}
static HRESULT WINAPI map_iterable_First( void *iface, void **iter )
{
    struct winrt_map_view *impl = impl_from_map_iterable( iface );
    struct winrt_map_iterator *it;
    if (!iter) return E_POINTER;
    if (!(it = calloc( 1, sizeof(*it) ))) return E_OUTOFMEMORY;
    it->vtbl_iterator = winrt_map_iter_vtbl;
    winrt_obj_init_flat( &it->core, &map_iterator_type, &it->vtbl_iterator );
    it->core.tracker_face = map_iterator_dynamic_face;
    it->map = impl;
    map_view_AddRef( &impl->vtbl_map );
    it->index = 0;
    *iter = &it->vtbl_iterator;
    return S_OK;
}
static const void *winrt_map_iterable_vtbl[] =
{
    map_iterable_QueryInterface,
    map_iterable_AddRef,
    map_iterable_Release,
    vector_view_GetIids,
    vector_view_GetRuntimeClassName,
    vector_view_GetTrustLevel,
    map_iterable_First,
};

struct winrt_map_view *store_create_map_view( HSTRING *keys, IInspectable **values, UINT32 count,
                                              const GUID *map_iid, const GUID *iter_iid, const GUID *kv_iid )
{
    struct winrt_map_view *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->vtbl_map = winrt_map_view_vtbl;
    impl->vtbl_iterable = winrt_map_iterable_vtbl;
    winrt_obj_init_flat( &impl->core, &map_view_type, &impl->vtbl_map );
    impl->core.tracker_face = map_view_dynamic_face;
    if (map_iid) impl->map_iid = *map_iid;
    if (iter_iid) impl->iterable_iid = *iter_iid;
    if (kv_iid) impl->kv_iid = *kv_iid;
    impl->count = count;
    if (count)
    {
        impl->keys = calloc( count, sizeof(HSTRING) );
        impl->values = calloc( count, sizeof(IInspectable *) );
        if (!impl->keys || !impl->values)
        {
            free( impl->keys );
            free( impl->values );
            free( impl );
            return NULL;
        }
        for (UINT32 i = 0; i < count; i++)
        {
            WindowsDuplicateString( keys[i], &impl->keys[i] );
            impl->values[i] = values[i];
            if (impl->values[i]) IInspectable_AddRef( impl->values[i] );
        }
    }
    return impl;
}

const GUID IID_IVectorView_AppInstallItem =
    { 0x48d7f874, 0xa83c, 0x55db, { 0xb2, 0xe6, 0x94, 0x0b, 0xe9, 0x56, 0x98, 0x69 } };
const GUID IID_IIterable_AppInstallItem =
    { 0x93e1cdc8, 0x503f, 0x55b1, { 0x91, 0x5b, 0xc0, 0xdc, 0x78, 0x88, 0xce, 0x31 } };
const GUID IID_IIterator_AppInstallItem =
    { 0xccaca81b, 0x6cf7, 0x56f0, { 0xb7, 0xff, 0x8a, 0xc5, 0x19, 0x1e, 0x79, 0xbf } };

void *store_create_empty_app_install_item_vector_view( void )
{
    struct winrt_vector_view *vv = store_create_vector_view( NULL, 0,
        &IID_IVectorView_AppInstallItem, &IID_IIterable_AppInstallItem );
    if (vv) vv->iterator_iid = IID_IIterator_AppInstallItem;
    return vv;
}

void *store_create_empty_map_view( void )
{
    return store_create_map_view( NULL, NULL, 0, &IID_IMapView_Object, &IID_IIterable_KeyValuePair_Object, &IID_IKeyValuePair_Object );
}

static const GUID IID_IAsyncInfo_local =
    { 0x00000036, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

struct store_async_op
{
    const void *vtbl_async_op;
    const void *vtbl_async_info;
    struct winrt_obj core;
    void *result;
    BOOL is_bool;
    BOOL bool_result;
    HRESULT error_code;
};

static void WINAPI store_async_destroy( struct winrt_obj *obj )
{
    struct store_async_op *op = CONTAINING_RECORD( obj, struct store_async_op, core );

    if (op->result && !op->is_bool) IUnknown_Release( (IUnknown *)op->result );
    HeapFree( GetProcessHeap(), 0, op );
}

static const GUID IID_IMarshal_local =
    { 0x00000003, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const GUID IID_IWeakReferenceSource_local =
    { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

static const struct winrt_flat_face_entry store_async_op_faces[] =
{
    { NULL, offsetof( struct store_async_op, vtbl_async_op ) },
    { &IID_IAsyncInfo_local, offsetof( struct store_async_op, vtbl_async_info ) },
};
static const GUID *const store_async_reject_iids[] =
{
    &IID_IReferenceTrackerManager,
    &IID_IReferenceTrackerTarget,
    &IID_IMarshal_local,
    &IID_IWeakReferenceSource_local,
};
static const struct winrt_type store_async_op_type =
{
    "Windows.Foundation.IAsyncOperation`1",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, store_async_destroy,
    store_async_reject_iids, ARRAY_SIZE( store_async_reject_iids ),
    store_async_op_faces, ARRAY_SIZE( store_async_op_faces ),
};

static HRESULT WINAPI store_async_dynamic_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct store_async_op *op = CONTAINING_RECORD( obj, struct store_async_op, core );

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
        return RoapiGetTrackerFace( obj->base, 20, 0, out );
    if (out) *out = (void *)&op->vtbl_async_op;
    winrt_obj_addref( obj );
    return S_OK;
}

static inline struct store_async_op *impl_from_async_info( void *iface )
{
    return (struct store_async_op *)((char *)iface - offsetof(struct store_async_op, vtbl_async_info));
}

static HRESULT WINAPI store_async_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct store_async_op *op = iface;

    if (!out) return E_INVALIDARG;
    ERR( "store_async_QueryInterface iid=%s\n", debugstr_guid(iid) );
    return winrt_obj_qi( &op->core, op->core.base, iid, out );
}

static ULONG WINAPI store_async_AddRef( void *iface )
{
    struct store_async_op *op = iface;
    return winrt_obj_addref( &op->core );
}
static ULONG WINAPI store_async_Release( void *iface )
{
    struct store_async_op *op = iface;
    return winrt_obj_release( &op->core );
}

static HRESULT WINAPI store_async_info_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct store_async_op *op = impl_from_async_info( iface );

    if (!out) return E_INVALIDARG;
    ERR( "store_async_QueryInterface iid=%s\n", debugstr_guid(iid) );
    return winrt_obj_qi( &op->core, op->core.base, iid, out );
}
static ULONG WINAPI store_async_info_AddRef( void *iface )
{
    struct store_async_op *op = impl_from_async_info( iface );
    return winrt_obj_addref( &op->core );
}
static ULONG WINAPI store_async_info_Release( void *iface )
{
    struct store_async_op *op = impl_from_async_info( iface );
    return winrt_obj_release( &op->core );
}
static HRESULT WINAPI store_async_info_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.IAsyncInfo", 29, n );
}
static HRESULT WINAPI store_async_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &store_async_op_type, c, i );
}
static HRESULT WINAPI store_async_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.IAsyncOperation`1", 34, n );
}
static HRESULT WINAPI store_async_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI store_async_put_Completed( void *iface, void *handler )
{
    struct store_async_op *op = iface;
    if (handler)
    {
        void **vtbl = *(void ***)handler;
        HRESULT (STDMETHODCALLTYPE *invoke)(void *, void *, UINT32) = (void *)vtbl[3];
        if (invoke) invoke( handler, &op->vtbl_async_op, 1 /* AsyncStatus_Completed */ );
    }
    return S_OK;
}
static HRESULT WINAPI store_async_get_Completed( void *iface, void **handler ) { if (handler) *handler = NULL; return S_OK; }
static HRESULT WINAPI store_async_GetResults( void *iface, void *results )
{
    struct store_async_op *op = iface;
    if (!results) return E_INVALIDARG;
    if (op->is_bool)
        *(boolean *)results = op->bool_result ? 1 : 0;
    else
    {
        *(void **)results = op->result;
        if (op->result) IUnknown_AddRef( (IUnknown *)op->result );
    }
    return op->error_code;
}
static HRESULT WINAPI store_async_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI store_async_get_Status( void *iface, UINT32 *status ) { if (status) *status = 1; return S_OK; }
static HRESULT WINAPI store_async_get_ErrorCode( void *iface, HRESULT *code )
{
    struct store_async_op *op = impl_from_async_info( iface );
    if (code) *code = op->error_code;
    return S_OK;
}
static HRESULT WINAPI store_async_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI store_async_Close( void *iface ) { return S_OK; }

static HRESULT WINAPI store_async_noop( void *iface, ... ) { return S_OK; }

static const void *store_async_vtbl[32] =
{
    [0] = store_async_QueryInterface,
    [1] = store_async_AddRef,
    [2] = store_async_Release,
    [3] = store_async_GetIids,
    [4] = store_async_GetRuntimeClassName,
    [5] = store_async_GetTrustLevel,
    [6] = store_async_put_Completed,
    [7] = store_async_get_Completed,
    [8] = store_async_GetResults,
    [9] = store_async_get_Completed,
    [10] = store_async_GetResults,
    [11 ... 31] = store_async_noop,
};

static const void *store_async_info_vtbl[32] =
{
    [0] = store_async_info_QueryInterface,
    [1] = store_async_info_AddRef,
    [2] = store_async_info_Release,
    [3] = store_async_GetIids,
    [4] = store_async_info_GetRuntimeClassName,
    [5] = store_async_GetTrustLevel,
    [6] = store_async_get_Id,
    [7] = store_async_get_Status,
    [8] = store_async_get_ErrorCode,
    [9] = store_async_Cancel,
    [10] = store_async_Close,
    [11 ... 31] = store_async_noop,
};

HRESULT store_async_create( void *result, BOOL is_bool, BOOL bool_result, HRESULT error_code, void **out )
{
    struct store_async_op *op;
    if (!out) return E_INVALIDARG;
    *out = NULL;
    if (!(op = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*op) ))) return E_OUTOFMEMORY;
    op->vtbl_async_op = store_async_vtbl;
    op->vtbl_async_info = store_async_info_vtbl;
    winrt_obj_init_flat( &op->core, &store_async_op_type, &op->vtbl_async_op );
    op->core.tracker_face = store_async_dynamic_face;
    op->result = result;
    if (result && !is_bool) IUnknown_AddRef( (IUnknown *)result );
    op->is_bool = is_bool;
    op->bool_result = bool_result;
    op->error_code = error_code;
    *out = &op->vtbl_async_op;
    return S_OK;
}

void store_collections_object_init( void )
{
}
