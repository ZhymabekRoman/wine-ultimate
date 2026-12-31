/*
 * WinRT Windows.Storage.Pickers HSTRING Vector Implementation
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
 * IVector<HSTRING> / IVectorView<HSTRING> / IIterable<HSTRING>
 * ========================================================================= */

struct hstring_iterator
{
    __FIIterator_1_HSTRING __FIIterator_1_HSTRING_iface;
    struct winrt_obj core;
    struct hstring_vector *vec;
    UINT32 index;
};

static void WINAPI hstring_vector_destroy( struct winrt_obj *obj )
{
    struct hstring_vector *impl = CONTAINING_RECORD( obj, struct hstring_vector, core );
    UINT32 i;

    for (i = 0; i < impl->count; ++i) WindowsDeleteString( impl->items[i] );
    free( impl->items );
    DeleteCriticalSection( &impl->cs );
    free( impl );
}
static const struct winrt_flat_face_entry hstring_vector_faces[] =
{
    { &IID___FIVector_1_HSTRING, offsetof( struct hstring_vector, __FIVector_1_HSTRING_iface ) },
    { &IID___FIVectorView_1_HSTRING, offsetof( struct hstring_vector, __FIVectorView_1_HSTRING_iface ) },
    { &IID___FIIterable_1_HSTRING, offsetof( struct hstring_vector, __FIIterable_1_HSTRING_iface ) },
};
static const GUID *const hstring_vector_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type hstring_vector_type =
{
    "Windows.Foundation.Collections.IVector`1<String>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, hstring_vector_destroy,
    hstring_vector_reject_iids, ARRAY_SIZE( hstring_vector_reject_iids ),
    hstring_vector_faces, ARRAY_SIZE( hstring_vector_faces ),
};

static void WINAPI hstring_iterator_destroy( struct winrt_obj *obj )
{
    struct hstring_iterator *impl = CONTAINING_RECORD( obj, struct hstring_iterator, core );
    __FIVector_1_HSTRING_Release( &impl->vec->__FIVector_1_HSTRING_iface );
    free( impl );
}
static const struct winrt_flat_face_entry hstring_iterator_faces[] =
{
    { &IID___FIIterator_1_HSTRING, offsetof( struct hstring_iterator, __FIIterator_1_HSTRING_iface ) },
};
static const GUID *const hstring_iterator_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type hstring_iterator_type =
{
    "Windows.Foundation.Collections.IIterator`1<String>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, hstring_iterator_destroy,
    hstring_iterator_reject_iids, ARRAY_SIZE( hstring_iterator_reject_iids ),
    hstring_iterator_faces, ARRAY_SIZE( hstring_iterator_faces ),
};

static inline struct hstring_vector *impl_from_IVector_HSTRING( __FIVector_1_HSTRING *iface )
{
    return CONTAINING_RECORD( iface, struct hstring_vector, __FIVector_1_HSTRING_iface );
}

static inline struct hstring_iterator *impl_from_IIterator_HSTRING( __FIIterator_1_HSTRING *iface )
{
    return CONTAINING_RECORD( iface, struct hstring_iterator, __FIIterator_1_HSTRING_iface );
}

static HRESULT WINAPI hstring_iterator_QueryInterface( __FIIterator_1_HSTRING *iface, REFIID iid, void **out )
{
    struct hstring_iterator *impl = impl_from_IIterator_HSTRING( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI hstring_iterator_AddRef( __FIIterator_1_HSTRING *iface )
{
    return winrt_obj_addref( &impl_from_IIterator_HSTRING( iface )->core );
}

static ULONG WINAPI hstring_iterator_Release( __FIIterator_1_HSTRING *iface )
{
    return winrt_obj_release( &impl_from_IIterator_HSTRING( iface )->core );
}

static HRESULT WINAPI hstring_iterator_GetIids( __FIIterator_1_HSTRING *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &hstring_iterator_type, count, iids );
}

static HRESULT WINAPI hstring_iterator_GetRuntimeClassName( __FIIterator_1_HSTRING *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IIterator`1<String>", 50, name );
}

static HRESULT WINAPI hstring_iterator_GetTrustLevel( __FIIterator_1_HSTRING *iface, TrustLevel *level )
{
    if (!level) return E_POINTER;
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI hstring_iterator_get_Current( __FIIterator_1_HSTRING *iface, HSTRING *value )
{
    struct hstring_iterator *impl = impl_from_IIterator_HSTRING( iface );
    HRESULT hr = E_BOUNDS;

    if (!value) return E_POINTER;
    *value = NULL;
    EnterCriticalSection( &impl->vec->cs );
    if (impl->index < impl->vec->count)
        hr = WindowsDuplicateString( impl->vec->items[impl->index], value );
    LeaveCriticalSection( &impl->vec->cs );
    return hr;
}

static HRESULT WINAPI hstring_iterator_get_HasCurrent( __FIIterator_1_HSTRING *iface, boolean *value )
{
    struct hstring_iterator *impl = impl_from_IIterator_HSTRING( iface );

    if (!value) return E_POINTER;
    EnterCriticalSection( &impl->vec->cs );
    *value = impl->index < impl->vec->count;
    LeaveCriticalSection( &impl->vec->cs );
    return S_OK;
}

static HRESULT WINAPI hstring_iterator_MoveNext( __FIIterator_1_HSTRING *iface, boolean *value )
{
    struct hstring_iterator *impl = impl_from_IIterator_HSTRING( iface );

    if (!value) return E_POINTER;
    EnterCriticalSection( &impl->vec->cs );
    if (impl->index < impl->vec->count) ++impl->index;
    *value = impl->index < impl->vec->count;
    LeaveCriticalSection( &impl->vec->cs );
    return S_OK;
}

static HRESULT WINAPI hstring_iterator_GetMany( __FIIterator_1_HSTRING *iface, UINT32 size, HSTRING *items, UINT32 *count )
{
    struct hstring_iterator *impl = impl_from_IIterator_HSTRING( iface );
    UINT32 n = 0;

    if (!count) return E_POINTER;
    EnterCriticalSection( &impl->vec->cs );
    while (n < size && impl->index + n < impl->vec->count)
    {
        if (!items) { LeaveCriticalSection( &impl->vec->cs ); return E_POINTER; }
        WindowsDuplicateString( impl->vec->items[impl->index + n], &items[n] );
        ++n;
    }
    impl->index += n;
    LeaveCriticalSection( &impl->vec->cs );
    *count = n;
    return S_OK;
}

static const struct __FIIterator_1_HSTRINGVtbl hstring_iterator_vtbl =
{
    hstring_iterator_QueryInterface,
    hstring_iterator_AddRef,
    hstring_iterator_Release,
    hstring_iterator_GetIids,
    hstring_iterator_GetRuntimeClassName,
    hstring_iterator_GetTrustLevel,
    hstring_iterator_get_Current,
    hstring_iterator_get_HasCurrent,
    hstring_iterator_MoveNext,
    hstring_iterator_GetMany,
};

static HRESULT WINAPI hstring_vector_QueryInterface( __FIVector_1_HSTRING *iface, REFIID iid, void **out )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI hstring_vector_AddRef( __FIVector_1_HSTRING *iface )
{
    return winrt_obj_addref( &impl_from_IVector_HSTRING( iface )->core );
}

static ULONG WINAPI hstring_vector_Release( __FIVector_1_HSTRING *iface )
{
    return winrt_obj_release( &impl_from_IVector_HSTRING( iface )->core );
}

static HRESULT WINAPI hstring_vector_GetIids( __FIVector_1_HSTRING *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &hstring_vector_type, count, iids );
}

static HRESULT WINAPI hstring_vector_GetRuntimeClassName( __FIVector_1_HSTRING *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IVector`1<String>", 48, name );
}

static HRESULT WINAPI hstring_vector_GetTrustLevel( __FIVector_1_HSTRING *iface, TrustLevel *level )
{
    if (!level) return E_POINTER;
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI hstring_vector_GetAt( __FIVector_1_HSTRING *iface, UINT32 index, HSTRING *value )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING( iface );
    HRESULT hr = E_BOUNDS;

    if (!value) return E_POINTER;
    *value = NULL;
    EnterCriticalSection( &impl->cs );
    if (index < impl->count)
        hr = WindowsDuplicateString( impl->items[index], value );
    LeaveCriticalSection( &impl->cs );
    return hr;
}

static HRESULT WINAPI hstring_vector_get_Size( __FIVector_1_HSTRING *iface, UINT32 *value )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING( iface );
    if (!value) return E_POINTER;
    EnterCriticalSection( &impl->cs );
    *value = impl->count;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT WINAPI hstring_vector_GetView( __FIVector_1_HSTRING *iface, __FIVectorView_1_HSTRING **value )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING( iface );
    if (!value) return E_POINTER;
    *value = &impl->__FIVectorView_1_HSTRING_iface;
    IInspectable_AddRef( (IInspectable *)*value );
    return S_OK;
}

static HRESULT WINAPI hstring_vector_IndexOf( __FIVector_1_HSTRING *iface, HSTRING element, UINT32 *index, boolean *value )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING( iface );
    UINT32 i;
    INT32 cmp;

    if (!index || !value) return E_POINTER;
    *index = 0;
    *value = FALSE;
    EnterCriticalSection( &impl->cs );
    for (i = 0; i < impl->count; ++i)
    {
        if (SUCCEEDED(WindowsCompareStringOrdinal( impl->items[i], element, &cmp )) && cmp == 0)
        {
            *index = i;
            *value = TRUE;
            break;
        }
    }
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT WINAPI hstring_vector_SetAt( __FIVector_1_HSTRING *iface, UINT32 index, HSTRING value )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING( iface );
    HSTRING copy = NULL;
    HRESULT hr;

    if (value && FAILED(hr = WindowsDuplicateString( value, &copy ))) return hr;
    EnterCriticalSection( &impl->cs );
    if (index >= impl->count)
    {
        LeaveCriticalSection( &impl->cs );
        if (copy) WindowsDeleteString( copy );
        return E_BOUNDS;
    }
    WindowsDeleteString( impl->items[index] );
    impl->items[index] = copy;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT WINAPI hstring_vector_InsertAt( __FIVector_1_HSTRING *iface, UINT32 index, HSTRING value )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING( iface );
    HSTRING copy = NULL;
    HRESULT hr;

    if (value && FAILED(hr = WindowsDuplicateString( value, &copy ))) return hr;
    EnterCriticalSection( &impl->cs );
    if (index > impl->count)
    {
        LeaveCriticalSection( &impl->cs );
        if (copy) WindowsDeleteString( copy );
        return E_BOUNDS;
    }
    if (impl->count == impl->capacity)
    {
        UINT32 new_cap = impl->capacity ? impl->capacity * 2 : 8;
        HSTRING *grown = realloc( impl->items, new_cap * sizeof(*grown) );
        if (!grown)
        {
            LeaveCriticalSection( &impl->cs );
            if (copy) WindowsDeleteString( copy );
            return E_OUTOFMEMORY;
        }
        impl->items = grown;
        impl->capacity = new_cap;
    }
    if (index < impl->count)
        memmove( &impl->items[index + 1], &impl->items[index], (impl->count - index) * sizeof(HSTRING) );
    impl->items[index] = copy;
    impl->count++;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT WINAPI hstring_vector_RemoveAt( __FIVector_1_HSTRING *iface, UINT32 index )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING( iface );

    EnterCriticalSection( &impl->cs );
    if (index >= impl->count)
    {
        LeaveCriticalSection( &impl->cs );
        return E_BOUNDS;
    }
    WindowsDeleteString( impl->items[index] );
    if (index + 1 < impl->count)
        memmove( &impl->items[index], &impl->items[index + 1], (impl->count - index - 1) * sizeof(HSTRING) );
    impl->count--;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT WINAPI hstring_vector_Append( __FIVector_1_HSTRING *iface, HSTRING value )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING( iface );
    UINT32 count;
    hstring_vector_get_Size( iface, &count );
    return hstring_vector_InsertAt( iface, impl->count, value );
}

static HRESULT WINAPI hstring_vector_RemoveAtEnd( __FIVector_1_HSTRING *iface )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING( iface );
    EnterCriticalSection( &impl->cs );
    if (!impl->count)
    {
        LeaveCriticalSection( &impl->cs );
        return E_BOUNDS;
    }
    impl->count--;
    WindowsDeleteString( impl->items[impl->count] );
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT WINAPI hstring_vector_Clear( __FIVector_1_HSTRING *iface )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING( iface );
    UINT32 i;
    EnterCriticalSection( &impl->cs );
    for (i = 0; i < impl->count; ++i) WindowsDeleteString( impl->items[i] );
    impl->count = 0;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT WINAPI hstring_vector_GetMany( __FIVector_1_HSTRING *iface, UINT32 start, UINT32 size, HSTRING *items, UINT32 *count )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING( iface );
    UINT32 n = 0;
    if (!count) return E_POINTER;
    EnterCriticalSection( &impl->cs );
    while (n < size && start + n < impl->count)
    {
        if (!items) { LeaveCriticalSection( &impl->cs ); return E_POINTER; }
        WindowsDuplicateString( impl->items[start + n], &items[n] );
        ++n;
    }
    LeaveCriticalSection( &impl->cs );
    *count = n;
    return S_OK;
}

static HRESULT WINAPI hstring_vector_ReplaceAll( __FIVector_1_HSTRING *iface, UINT32 count, HSTRING *items )
{
    UINT32 i;
    HRESULT hr;
    if (count && !items) return E_POINTER;
    hstring_vector_Clear( iface );
    for (i = 0; i < count; ++i)
    {
        if (FAILED(hr = hstring_vector_Append( iface, items[i] ))) return hr;
    }
    return S_OK;
}

static const struct __FIVector_1_HSTRINGVtbl hstring_vector_vtbl =
{
    hstring_vector_QueryInterface,
    hstring_vector_AddRef,
    hstring_vector_Release,
    hstring_vector_GetIids,
    hstring_vector_GetRuntimeClassName,
    hstring_vector_GetTrustLevel,
    hstring_vector_GetAt,
    hstring_vector_get_Size,
    hstring_vector_GetView,
    hstring_vector_IndexOf,
    hstring_vector_SetAt,
    hstring_vector_InsertAt,
    hstring_vector_RemoveAt,
    hstring_vector_Append,
    hstring_vector_RemoveAtEnd,
    hstring_vector_Clear,
    hstring_vector_GetMany,
    hstring_vector_ReplaceAll,
};

DEFINE_IINSPECTABLE_( hstring_vector_view, __FIVectorView_1_HSTRING, struct hstring_vector, impl_from_IVectorView_HSTRING, __FIVectorView_1_HSTRING_iface, &impl->__FIVector_1_HSTRING_iface )

static HRESULT WINAPI hstring_vector_view_GetAt( __FIVectorView_1_HSTRING *iface, UINT32 index, HSTRING *value )
{
    return hstring_vector_GetAt( &impl_from_IVectorView_HSTRING( iface )->__FIVector_1_HSTRING_iface, index, value );
}

static HRESULT WINAPI hstring_vector_view_get_Size( __FIVectorView_1_HSTRING *iface, UINT32 *value )
{
    return hstring_vector_get_Size( &impl_from_IVectorView_HSTRING( iface )->__FIVector_1_HSTRING_iface, value );
}

static HRESULT WINAPI hstring_vector_view_IndexOf( __FIVectorView_1_HSTRING *iface, HSTRING element, UINT32 *index, boolean *value )
{
    return hstring_vector_IndexOf( &impl_from_IVectorView_HSTRING( iface )->__FIVector_1_HSTRING_iface, element, index, value );
}

static HRESULT WINAPI hstring_vector_view_GetMany( __FIVectorView_1_HSTRING *iface, UINT32 start, UINT32 size, HSTRING *items, UINT32 *count )
{
    return hstring_vector_GetMany( &impl_from_IVectorView_HSTRING( iface )->__FIVector_1_HSTRING_iface, start, size, items, count );
}

static const struct __FIVectorView_1_HSTRINGVtbl hstring_vector_view_vtbl =
{
    hstring_vector_view_QueryInterface,
    hstring_vector_view_AddRef,
    hstring_vector_view_Release,
    hstring_vector_view_GetIids,
    hstring_vector_view_GetRuntimeClassName,
    hstring_vector_view_GetTrustLevel,
    hstring_vector_view_GetAt,
    hstring_vector_view_get_Size,
    hstring_vector_view_IndexOf,
    hstring_vector_view_GetMany,
};

DEFINE_IINSPECTABLE_( hstring_iterable, __FIIterable_1_HSTRING, struct hstring_vector, impl_from_IIterable_HSTRING, __FIIterable_1_HSTRING_iface, &impl->__FIVector_1_HSTRING_iface )

static HRESULT WINAPI hstring_iterable_First( __FIIterable_1_HSTRING *iface, __FIIterator_1_HSTRING **value )
{
    struct hstring_vector *impl = impl_from_IIterable_HSTRING( iface );
    struct hstring_iterator *iter;

    if (!value) return E_POINTER;
    if (!(iter = calloc( 1, sizeof(*iter) ))) return E_OUTOFMEMORY;
    iter->__FIIterator_1_HSTRING_iface.lpVtbl = &hstring_iterator_vtbl;
    winrt_obj_init_flat( &iter->core, &hstring_iterator_type, &iter->__FIIterator_1_HSTRING_iface );
    iter->vec = impl;
    __FIVector_1_HSTRING_AddRef( &impl->__FIVector_1_HSTRING_iface );
    *value = &iter->__FIIterator_1_HSTRING_iface;
    return S_OK;
}

static const struct __FIIterable_1_HSTRINGVtbl hstring_iterable_vtbl =
{
    hstring_iterable_QueryInterface,
    hstring_iterable_AddRef,
    hstring_iterable_Release,
    hstring_iterable_GetIids,
    hstring_iterable_GetRuntimeClassName,
    hstring_iterable_GetTrustLevel,
    hstring_iterable_First,
};

struct hstring_vector *hstring_vector_create( void )
{
    struct hstring_vector *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->__FIVector_1_HSTRING_iface.lpVtbl = &hstring_vector_vtbl;
    impl->__FIVectorView_1_HSTRING_iface.lpVtbl = &hstring_vector_view_vtbl;
    impl->__FIIterable_1_HSTRING_iface.lpVtbl = &hstring_iterable_vtbl;
    winrt_obj_init_flat( &impl->core, &hstring_vector_type, &impl->__FIVector_1_HSTRING_iface );
    InitializeCriticalSection( &impl->cs );
    return impl;
}
