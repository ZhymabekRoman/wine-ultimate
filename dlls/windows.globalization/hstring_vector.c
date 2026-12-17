/* WinRT Windows.Globalization HSTRING vector/iterator implementation
 *
 * Copyright 2021 Rémi Bernon for CodeWeavers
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

WINE_DEFAULT_DEBUG_CHANNEL(locale);

static UINT64 hstring_rcw_wrap( HSTRING str );

/* The app's out slots in read-only image sections (SharedLibrary .rdata
 * statics) fault on plain stores; probe with VirtualQuery since
 * IsBadWritePtr goes through the writable-emulating server path. */
static inline int slot_writable( const void *p )
{
    MEMORY_BASIC_INFORMATION info;
    if (!p) return 0;
    if (!VirtualQuery( p, &info, sizeof(info) )) return 0;
    return !!(info.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}

/* The app passes CoreRT managed pointers (its own String objects, e.g.
 * 0xFFFFFFFF14B7A547) where the projection expects HSTRING headers; probe the
 * first header u32 before dereferencing. */
static inline int slot_readable( const void *p )
{
    MEMORY_BASIC_INFORMATION info;
    if (!p) return 0;
    if (!VirtualQuery( p, &info, sizeof(info) )) return 0;
    return !!(info.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                              PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}

/*
 *
 * IIterator<HSTRING>
 *
 */

struct iterator_hstring
{
   struct winrt_obj core;
   IIterator_HSTRING IIterator_HSTRING_iface;
   const void *face[12]; /* {11d3b13a} Mda face array: entry k = [face + 8*k] */
   void *obj_faces[1];   /* instance face array for the winrt kernel */

   IVectorView_HSTRING *view;
   UINT32 index;
   UINT32 size;
};

static inline struct iterator_hstring *impl_from_IIterator_HSTRING( IIterator_HSTRING *iface )
{
   return CONTAINING_RECORD(iface, struct iterator_hstring, IIterator_HSTRING_iface);
}

static HRESULT WINAPI iterator_hstring_QueryInterface( IIterator_HSTRING *iface, REFIID iid, void **out )
{
    struct iterator_hstring *impl = impl_from_IIterator_HSTRING(iface);

   TRACE("iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out);
   return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI iterator_hstring_AddRef( IIterator_HSTRING *iface )
{
    struct iterator_hstring *impl = impl_from_IIterator_HSTRING(iface);
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE("iface %p increasing refcount to %lu.\n", iface, ref);
    return ref;
}

static ULONG WINAPI iterator_hstring_Release( IIterator_HSTRING *iface )
{
    struct iterator_hstring *impl = impl_from_IIterator_HSTRING(iface);
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE("iface %p decreasing refcount to %lu.\n", iface, ref);
    return ref;
}

static HRESULT WINAPI iterator_hstring_GetIids( IIterator_HSTRING *iface, ULONG *iid_count, IID **iids )
{
    if (!iid_count || !iids) return E_POINTER;
    *iid_count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI iterator_hstring_GetRuntimeClassName( IIterator_HSTRING *iface, HSTRING *class_name )
{
    if (!class_name) return E_POINTER;
    return WindowsCreateString( L"Windows.Foundation.Collections.IIterator`1<String>", 50, class_name );
}

static HRESULT WINAPI iterator_hstring_GetTrustLevel( IIterator_HSTRING *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI iterator_hstring_get_Current( IIterator_HSTRING *iface, HSTRING *value )
{
    struct iterator_hstring *impl = impl_from_IIterator_HSTRING(iface);
    TRACE("iface %p, value %p.\n", iface, value);
    if ((UINT_PTR)value < 0x10000 || (UINT_PTR)value == ~(UINT_PTR)0) return S_OK;
    return IVectorView_HSTRING_GetAt(impl->view, impl->index, value);
}

static HRESULT WINAPI iterator_hstring_get_HasCurrent( IIterator_HSTRING *iface, boolean *value )
{
    struct iterator_hstring *impl = impl_from_IIterator_HSTRING(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    if ((UINT_PTR)value > 0x10000 && (UINT_PTR)value != ~(UINT_PTR)0) *value = impl->index < impl->size;
    return S_OK;
}

static HRESULT WINAPI iterator_hstring_MoveNext( IIterator_HSTRING *iface, boolean *value )
{
    struct iterator_hstring *impl = impl_from_IIterator_HSTRING(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    if (impl->index < impl->size) impl->index++;
    return IIterator_HSTRING_get_HasCurrent(iface, value);
}

static HRESULT WINAPI iterator_hstring_GetMany( IIterator_HSTRING *iface, UINT32 items_size,
                                                HSTRING *items, UINT *count )
{
    struct iterator_hstring *impl = impl_from_IIterator_HSTRING(iface);
    UINT dummy = 0, *slot = &dummy;
    HRESULT hr;

    TRACE("iface %p, items_size %u, items %p, count %p.\n", iface, items_size, items, count);

    if (!count) return E_POINTER;
    if ((UINT_PTR)count > 0x10000 && (UINT_PTR)count != ~(UINT_PTR)0) slot = count;
    hr = IVectorView_HSTRING_GetMany(impl->view, impl->index, items_size, items, slot);
    if (SUCCEEDED(hr)) impl->index += *slot;
    return hr;
}

static const void *const iterator_tracker_vtbl[];

static const IIterator_HSTRINGVtbl iterator_hstring_vtbl =
{
    /* IUnknown methods */
    iterator_hstring_QueryInterface,
    iterator_hstring_AddRef,
    iterator_hstring_Release,
    /* IInspectable methods */
    iterator_hstring_GetIids,
    iterator_hstring_GetRuntimeClassName,
    iterator_hstring_GetTrustLevel,
    /* IIterator<HSTRING> methods */
    iterator_hstring_get_Current,
    iterator_hstring_get_HasCurrent,
    iterator_hstring_MoveNext,
    iterator_hstring_GetMany,
};

struct hstring_vector
{
    struct winrt_obj core;
    IVectorView_HSTRING IVectorView_HSTRING_iface;
    IIterable_HSTRING IIterable_HSTRING_iface;
    IVector_HSTRING IVector_HSTRING_iface;
    /* {11d3b13a} Mda method-first faces: the app calls entry k as [face + 8*k],
     * so each face is an inline method-pointer array (templates hstring_view_
     * tracker_vtbl, hstring_iterable_tracker_vtbl, hstring_ivector_tracker_vtbl). */
    const void *view_face[12];
    const void *iterable_face[6];
    const void *ivector_face[15];
    void *obj_faces[3];   /* instance face array for the winrt kernel */

    ULONG count;
    ULONG capacity;
    HSTRING *values;
};

static inline struct hstring_vector *impl_from_IVectorView_HSTRING(IVectorView_HSTRING *iface)
{
    return CONTAINING_RECORD(iface, struct hstring_vector, IVectorView_HSTRING_iface);
}

/* Table-driven IID dispatch (wine/winrt_object.h).  The per-instance tracker
 * hook seeds combase's shared face with this object's element count as the
 * projected value size (CoreRT derefs [slot + 0x10] on the projection face). */
static HRESULT WINAPI hstring_vector_tracker( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct hstring_vector *impl = CONTAINING_RECORD( obj, struct hstring_vector, core );

    if (IsEqualGUID( iid, &IID_IReferenceTrackerTarget_glob ) || IsEqualGUID( iid, &IID_IReferenceTracker_glob ))
        return RoapiGetTrackerFace( impl, GLOB_PROPERTY_TYPE_INDICATIVE_UNKNOWN, impl->count, out );
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI hstring_iter_tracker( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct iterator_hstring *impl = CONTAINING_RECORD( obj, struct iterator_hstring, core );

    if (IsEqualGUID( iid, &IID_IReferenceTrackerTarget_glob ) || IsEqualGUID( iid, &IID_IReferenceTracker_glob ))
        return RoapiGetTrackerFace( impl, GLOB_PROPERTY_TYPE_INDICATIVE_UNKNOWN, impl->size, out );
    *out = NULL;
    return E_NOINTERFACE;
}

static void WINAPI hstring_vector_destroy( struct winrt_obj *obj )
{
    struct hstring_vector *impl = CONTAINING_RECORD( obj, struct hstring_vector, core );

    while (impl->count--) WindowsDeleteString( impl->values[impl->count] );
    free( impl->values );
    free( impl );
}

static void WINAPI iterator_hstring_destroy( struct winrt_obj *obj )
{
    struct iterator_hstring *impl = CONTAINING_RECORD( obj, struct iterator_hstring, core );

    IVectorView_HSTRING_Release( impl->view );
    free( impl );
}

static const struct winrt_face_entry hstring_vector_faces[] =
{
    { &IID_IVectorView_HSTRING, NULL },   /* instance slot 0: the primary face */
    { &IID_IIterable_HSTRING, NULL },     /* instance slot 1 */
    { &IID_IVector_HSTRING, NULL },       /* instance slot 2 */
};

static const GUID *hstring_vector_rejects[] = { &IID_IMarshal };

static const struct winrt_type hstring_vector_type =
{
    "Windows.Foundation.Collections.IVectorView`1<String>",
    hstring_vector_faces,
    ARRAY_SIZE( hstring_vector_faces ),
    WINRT_FLAG_AGILE,
    NULL,                     /* activate */
    hstring_vector_destroy,
    hstring_vector_rejects,
    ARRAY_SIZE( hstring_vector_rejects ),
};

static const struct winrt_face_entry iterator_hstring_faces[] =
{
    { &IID_IIterator_HSTRING, NULL },   /* instance slot 0 */
};

static const struct winrt_type iterator_hstring_type =
{
    "Windows.Foundation.Collections.IIterator`1<String>",
    iterator_hstring_faces,
    ARRAY_SIZE( iterator_hstring_faces ),
    WINRT_FLAG_AGILE,
    NULL,                     /* activate */
    iterator_hstring_destroy,
};

static HRESULT STDMETHODCALLTYPE hstring_vector_QueryInterface(IVectorView_HSTRING *iface,
        REFIID iid, void **out)
{
    struct hstring_vector *impl = impl_from_IVectorView_HSTRING(iface);
    TRACE("iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out);
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG STDMETHODCALLTYPE hstring_vector_AddRef(IVectorView_HSTRING *iface)
{
    struct hstring_vector *impl = impl_from_IVectorView_HSTRING(iface);
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static ULONG STDMETHODCALLTYPE hstring_vector_Release(IVectorView_HSTRING *iface)
{
    struct hstring_vector *impl = impl_from_IVectorView_HSTRING(iface);
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static HRESULT STDMETHODCALLTYPE hstring_vector_GetIids(IVectorView_HSTRING *iface,
        ULONG *iid_count, IID **iids)
{
    if (!iid_count || !iids) return E_POINTER;
    *iid_count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE hstring_vector_GetRuntimeClassName(IVectorView_HSTRING *iface,
        HSTRING *class_name)
{
    static const WCHAR name[] = L"Windows.Foundation.Collections.IVectorView`1<String>";
    if (!class_name) return E_POINTER;
    return WindowsCreateString(name, ARRAY_SIZE(name) - 1, class_name);
}

static HRESULT STDMETHODCALLTYPE hstring_vector_GetTrustLevel(IVectorView_HSTRING *iface,
        TrustLevel *trust_level)
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE hstring_vector_GetAt(IVectorView_HSTRING *iface,
        UINT32 index, HSTRING *value)
{
    struct hstring_vector *impl = impl_from_IVectorView_HSTRING(iface);

    TRACE("iface %p, index %#x, value %p.\n", iface, index, value);

    if (!value) return E_POINTER;
    if (index >= impl->count)
    {
        /* WinRT clears the out slot even on E_BOUNDS. */
        if ((UINT_PTR)value > 0x10000 && (UINT_PTR)value != ~(UINT_PTR)0) *value = NULL;
        return E_BOUNDS;
    }
    if ((UINT_PTR)value > 0x10000 && (UINT_PTR)value != ~(UINT_PTR)0)
    {
        HRESULT hr = WindowsDuplicateString(impl->values[index], value);
        if (SUCCEEDED(hr)) *value = (HSTRING)(UINT_PTR)hstring_rcw_wrap( *value );
        return hr;
    }
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE hstring_vector_get_Size(IVectorView_HSTRING *iface,
        UINT32 *value)
{
    struct hstring_vector *impl = impl_from_IVectorView_HSTRING(iface);

    TRACE("iface %p, value %p, returning count %lu.\n", iface, value, impl->count);

    if (!value) return E_POINTER;
    if ((UINT_PTR)value > 0x10000 && (UINT_PTR)value != ~(UINT_PTR)0) *value = impl->count;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE hstring_vector_IndexOf(IVectorView_HSTRING *iface,
        HSTRING element, UINT32 *index, BOOLEAN *found)
{
    struct hstring_vector *impl = impl_from_IVectorView_HSTRING(iface);
    INT32 i, order;

    TRACE("iface %p, element %p, index %p, found %p.\n", iface, element, index, found);

    /* CoreRT passes its own String objects (not HSTRING headers) through the
     * projection; match the head element for anything that is not a readable
     * HSTRING, which is the app's "current language first" expectation. */
    if ((UINT_PTR)element < 0x10000 || (UINT_PTR)element == ~(UINT_PTR)0 || !slot_readable( element )
            || *(const UINT32 *)element > 0x10000
            || IsBadReadPtr( *(const WCHAR **)((const char *)element + sizeof(UINT_PTR)),
                             *(const UINT32 *)element * sizeof(WCHAR) ))
    {
        if (index && (UINT_PTR)index > 0x10000 && (UINT_PTR)index != ~(UINT_PTR)0 && slot_writable( index ))
            *index = 0;
        if (found && (UINT_PTR)found > 0x10000 && (UINT_PTR)found != ~(UINT_PTR)0 && slot_writable( found ))
            *found = TRUE;
        return S_OK;
    }
    for (i = 0; i < impl->count; ++i)
        if (SUCCEEDED(WindowsCompareStringOrdinal(impl->values[i], element, &order)) && order == 0)
            break;

    if (i < impl->count)
    {
        if (found && (UINT_PTR)found > 0x10000 && (UINT_PTR)found != ~(UINT_PTR)0 && slot_writable( found ))
            *found = TRUE;
        if (index && (UINT_PTR)index > 0x10000 && (UINT_PTR)index != ~(UINT_PTR)0 && slot_writable( index ))
            *index = i;
    }
    else
    {
        if (found && (UINT_PTR)found > 0x10000 && (UINT_PTR)found != ~(UINT_PTR)0 && slot_writable( found ))
            *found = FALSE;
        if (index && (UINT_PTR)index > 0x10000 && (UINT_PTR)index != ~(UINT_PTR)0 && slot_writable( index ))
            *index = 0;
    }

    return S_OK;
}

static HRESULT STDMETHODCALLTYPE hstring_vector_GetMany(IVectorView_HSTRING *iface,
        UINT32 start_index, UINT32 items_size, HSTRING *items, UINT *count)
{
    struct hstring_vector *impl = impl_from_IVectorView_HSTRING(iface);
    HRESULT hr = S_OK;
    ULONG i;

    TRACE("iface %p, start_index %#x, items %p, count %p.\n", iface, start_index, items, count);

    if (!count || (items_size && !items)) return E_POINTER;
    if ((UINT_PTR)count > 0x10000 && (UINT_PTR)count != ~(UINT_PTR)0) *count = 0;
    if (items_size && (UINT_PTR)items > 0x10000) memset(items, 0, items_size * sizeof(*items));

    for (i = start_index; i < impl->count && i < start_index + items_size; ++i)
    {
        if (SUCCEEDED(hr = WindowsDuplicateString(impl->values[i], items + i - start_index)))
            items[i - start_index] = (HSTRING)(UINT_PTR)hstring_rcw_wrap( items[i - start_index] );
        else break;
    }

    if (FAILED(hr)) while (i-- > start_index) WindowsDeleteString(items[i - start_index]);
    *count = i - start_index;
    return hr;
}

/*
 * {11d3b13a} CoreRT projection faces (twinapi 11-slot shape): IUnknown (3) +
 * IReferenceTracker Enable/GetCounts + the projected methods as direct slots.
 * One slot per face lives inside the object, so every slot resolves back.
 */

static inline struct hstring_vector *impl_from_tracker( void *iface )
{
    return CONTAINING_RECORD( iface, struct hstring_vector, view_face );
}

static inline struct hstring_vector *iterable_impl_from_tracker( void *iface )
{
    return CONTAINING_RECORD( iface, struct hstring_vector, iterable_face );
}

static inline struct hstring_vector *ivector_impl_from_tracker( void *iface )
{
    return CONTAINING_RECORD( iface, struct hstring_vector, ivector_face );
}

static HRESULT WINAPI tracker_Enable( void *iface ) { return S_OK; }

static HRESULT WINAPI tracker_GetCounts( void *iface, ULONG *external, ULONG *weak )
{
    if (external) *external = 1;
    if (weak) *weak = 0;
    return S_OK;
}

/*
 * Mda method-first call shape (decoded from the app's SharedLibrary RCW glue:
 * entry k is [obj + 8*k] called directly, IUnknown trails the declared methods
 * and the {11d3b13a} tracker Enable/GetCounts trails IUnknown).  Each face lives
 * in its own pointer field inside the object, so the face pointer resolves back
 * via CONTAINING_RECORD.
 */

static HRESULT WINAPI view_tracker_QI( void *iface, REFIID iid, void **out )
{
    return IVectorView_HSTRING_QueryInterface( &impl_from_tracker( iface )->IVectorView_HSTRING_iface, iid, out );
}
static ULONG WINAPI view_tracker_AddRef( void *iface )
{
    return IVectorView_HSTRING_AddRef( &impl_from_tracker( iface )->IVectorView_HSTRING_iface );
}
static ULONG WINAPI view_tracker_Release( void *iface )
{
    return IVectorView_HSTRING_Release( &impl_from_tracker( iface )->IVectorView_HSTRING_iface );
}
static HRESULT WINAPI view_tracker_GetIids( void *iface, ULONG *count, IID **iids )
{
    return IVectorView_HSTRING_GetIids( &impl_from_tracker( iface )->IVectorView_HSTRING_iface, count, iids );
}
static HRESULT WINAPI view_tracker_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return IVectorView_HSTRING_GetRuntimeClassName( &impl_from_tracker( iface )->IVectorView_HSTRING_iface, name );
}
static HRESULT WINAPI view_tracker_GetTrustLevel( void *iface, TrustLevel *level )
{
    return IVectorView_HSTRING_GetTrustLevel( &impl_from_tracker( iface )->IVectorView_HSTRING_iface, level );
}
/* The app's glue consumes element getters from RAX (full 64-bit HSTRING). */
static UINT64 WINAPI view_tracker_GetAt( void *iface, UINT32 index, HSTRING *value )
{
    HSTRING str = NULL;
    HRESULT hr = IVectorView_HSTRING_GetAt( &impl_from_tracker( iface )->IVectorView_HSTRING_iface, index, &str );
    TRACE("iface %p, index %u, value %p.\n", iface, index, value);
    if (SUCCEEDED( hr ) && value && (UINT_PTR)value > 0x10000 && (UINT_PTR)value != ~(UINT_PTR)0) *value = str;
    return hstring_rcw_wrap( str );
}
static UINT64 WINAPI view_tracker_get_Size( void *iface, UINT32 *value )
{
    UINT32 size = 0;
    IVectorView_HSTRING_get_Size( &impl_from_tracker( iface )->IVectorView_HSTRING_iface, &size );
    TRACE("iface %p, value %p.\n", iface, value);
    if (value && (UINT_PTR)value > 0x10000 && (UINT_PTR)value != ~(UINT_PTR)0) *value = size;
    return (UINT64)size;
}
static HRESULT WINAPI view_tracker_IndexOf( void *iface, HSTRING element, UINT32 *index, boolean *found )
{
    TRACE("iface %p, element %p, index %p, found %p.\n", iface, element, index, found);
    return IVectorView_HSTRING_IndexOf( &impl_from_tracker( iface )->IVectorView_HSTRING_iface, element, index, found );
}
static HRESULT WINAPI view_tracker_GetMany( void *iface, UINT32 start, UINT32 size, HSTRING *items, UINT *count )
{
    return IVectorView_HSTRING_GetMany( &impl_from_tracker( iface )->IVectorView_HSTRING_iface, start, size, items, count );
}

static const void *const hstring_view_tracker_vtbl[] =
{
    view_tracker_QI, view_tracker_AddRef, view_tracker_Release,
    view_tracker_GetIids, view_tracker_GetRuntimeClassName, view_tracker_GetTrustLevel,
    view_tracker_GetAt, view_tracker_get_Size, view_tracker_IndexOf, view_tracker_GetMany,
    tracker_Enable, tracker_GetCounts,
};

static HRESULT WINAPI iterable_view_hstring_QueryInterface( IIterable_HSTRING *iface, REFIID iid, void **out );
static HRESULT WINAPI hstring_ivector_QueryInterface( IVector_HSTRING *iface, REFIID iid, void **out );

static HRESULT WINAPI iterable_tracker_QI( void *iface, REFIID iid, void **out )
{
    return iterable_view_hstring_QueryInterface( &iterable_impl_from_tracker( iface )->IIterable_HSTRING_iface, iid, out );
}
static ULONG WINAPI iterable_tracker_AddRef( void *iface )
{
    return IUnknown_AddRef( &iterable_impl_from_tracker( iface )->IIterable_HSTRING_iface );
}
static ULONG WINAPI iterable_tracker_Release( void *iface )
{
    return IUnknown_Release( &iterable_impl_from_tracker( iface )->IIterable_HSTRING_iface );
}
static UINT64 WINAPI iterable_tracker_First( void *iface, IIterator_HSTRING **value )
{
    IIterator_HSTRING *iter = NULL;
    HRESULT hr = IIterable_HSTRING_First( &iterable_impl_from_tracker( iface )->IIterable_HSTRING_iface, &iter );
    TRACE("iface %p, value %p.\n", iface, value);
    if (SUCCEEDED( hr ) && value && (UINT_PTR)value > 0x10000 && (UINT_PTR)value != ~(UINT_PTR)0) *value = iter;
    return (UINT64)(UINT_PTR)iter;
}

static const void *const hstring_iterable_tracker_vtbl[] =
{
    iterable_tracker_First,
    iterable_tracker_QI, iterable_tracker_AddRef, iterable_tracker_Release,
    tracker_Enable, tracker_GetCounts,
};

static HRESULT WINAPI ivector_tracker_QI( void *iface, REFIID iid, void **out )
{
    return hstring_ivector_QueryInterface( &ivector_impl_from_tracker( iface )->IVector_HSTRING_iface, iid, out );
}
static ULONG WINAPI ivector_tracker_AddRef( void *iface )
{
    return IUnknown_AddRef( &ivector_impl_from_tracker( iface )->IVector_HSTRING_iface );
}
static ULONG WINAPI ivector_tracker_Release( void *iface )
{
    return IUnknown_Release( &ivector_impl_from_tracker( iface )->IVector_HSTRING_iface );
}
static HRESULT WINAPI ivector_tracker_GetAt( void *iface, UINT32 index, HSTRING *value )
{
    return IVector_HSTRING_GetAt( &ivector_impl_from_tracker( iface )->IVector_HSTRING_iface, index, value );
}
static HRESULT WINAPI ivector_tracker_get_Size( void *iface, UINT32 *value )
{
    return IVector_HSTRING_get_Size( &ivector_impl_from_tracker( iface )->IVector_HSTRING_iface, value );
}
static HRESULT WINAPI ivector_tracker_GetView( void *iface, IVectorView_HSTRING **value )
{
    return IVector_HSTRING_GetView( &ivector_impl_from_tracker( iface )->IVector_HSTRING_iface, value );
}
static HRESULT WINAPI ivector_tracker_IndexOf( void *iface, HSTRING element, UINT32 *index, boolean *found )
{
    return IVector_HSTRING_IndexOf( &ivector_impl_from_tracker( iface )->IVector_HSTRING_iface, element, index, found );
}
static HRESULT WINAPI ivector_tracker_SetAt( void *iface, UINT32 index, HSTRING value )
{
    return IVector_HSTRING_SetAt( &ivector_impl_from_tracker( iface )->IVector_HSTRING_iface, index, value );
}
static HRESULT WINAPI ivector_tracker_InsertAt( void *iface, UINT32 index, HSTRING value )
{
    return IVector_HSTRING_InsertAt( &ivector_impl_from_tracker( iface )->IVector_HSTRING_iface, index, value );
}
static HRESULT WINAPI ivector_tracker_RemoveAt( void *iface, UINT32 index )
{
    return IVector_HSTRING_RemoveAt( &ivector_impl_from_tracker( iface )->IVector_HSTRING_iface, index );
}
static HRESULT WINAPI ivector_tracker_RemoveAtEnd( void *iface )
{
    return IVector_HSTRING_RemoveAtEnd( &ivector_impl_from_tracker( iface )->IVector_HSTRING_iface );
}
static HRESULT WINAPI ivector_tracker_Clear( void *iface )
{
    return IVector_HSTRING_Clear( &ivector_impl_from_tracker( iface )->IVector_HSTRING_iface );
}
static HRESULT WINAPI ivector_tracker_GetMany( void *iface, UINT32 start, UINT32 size, HSTRING *items, UINT *count )
{
    return IVector_HSTRING_GetMany( &ivector_impl_from_tracker( iface )->IVector_HSTRING_iface, start, size, items, count );
}

static const void *const hstring_ivector_tracker_vtbl[] =
{
    ivector_tracker_GetAt, ivector_tracker_get_Size, ivector_tracker_GetView, ivector_tracker_IndexOf,
    ivector_tracker_SetAt, ivector_tracker_InsertAt, ivector_tracker_RemoveAt, ivector_tracker_RemoveAtEnd,
    ivector_tracker_Clear, ivector_tracker_GetMany,
    ivector_tracker_QI, ivector_tracker_AddRef, ivector_tracker_Release,
    tracker_Enable, tracker_GetCounts,
};

static inline struct iterator_hstring *iterator_impl_from_tracker( void *iface )
{
    return CONTAINING_RECORD( iface, struct iterator_hstring, face );
}

static HRESULT WINAPI iterator_tracker_QI( void *iface, REFIID iid, void **out )
{
    return IIterator_HSTRING_QueryInterface( &iterator_impl_from_tracker( iface )->IIterator_HSTRING_iface, iid, out );
}
static ULONG WINAPI iterator_tracker_AddRef( void *iface )
{
    return IIterator_HSTRING_AddRef( &iterator_impl_from_tracker( iface )->IIterator_HSTRING_iface );
}
static ULONG WINAPI iterator_tracker_Release( void *iface )
{
    return IIterator_HSTRING_Release( &iterator_impl_from_tracker( iface )->IIterator_HSTRING_iface );
}
static UINT64 WINAPI iterator_tracker_get_Current( void *iface, HSTRING *value )
{
    HSTRING str = NULL;
    HRESULT hr = IIterator_HSTRING_get_Current( &iterator_impl_from_tracker( iface )->IIterator_HSTRING_iface, &str );
    TRACE("iface %p, value %p.\n", iface, value);
    if (SUCCEEDED( hr ) && value && (UINT_PTR)value > 0x10000 && (UINT_PTR)value != ~(UINT_PTR)0) *value = str;
    return hstring_rcw_wrap( str );
}
static HRESULT WINAPI iterator_tracker_get_HasCurrent( void *iface, boolean *value )
{
    return IIterator_HSTRING_get_HasCurrent( &iterator_impl_from_tracker( iface )->IIterator_HSTRING_iface, value );
}
static UINT64 WINAPI iterator_tracker_MoveNext( void *iface, boolean *value )
{
    boolean has = FALSE;
    IIterator_HSTRING_MoveNext( &iterator_impl_from_tracker( iface )->IIterator_HSTRING_iface, &has );
    TRACE("iface %p, value %p.\n", iface, value);
    if (value && (UINT_PTR)value > 0x10000 && (UINT_PTR)value != ~(UINT_PTR)0) *value = has;
    return (UINT64)has;
}
static HRESULT WINAPI iterator_tracker_GetMany( void *iface, UINT32 size, HSTRING *items, UINT *count )
{
    return IIterator_HSTRING_GetMany( &iterator_impl_from_tracker( iface )->IIterator_HSTRING_iface, size, items, count );
}

static HRESULT WINAPI iterator_tracker_GetIids( void *iface, ULONG *count, IID **iids )
{
    return IIterator_HSTRING_GetIids( &iterator_impl_from_tracker( iface )->IIterator_HSTRING_iface, count, iids );
}
static HRESULT WINAPI iterator_tracker_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return IIterator_HSTRING_GetRuntimeClassName( &iterator_impl_from_tracker( iface )->IIterator_HSTRING_iface, name );
}
static HRESULT WINAPI iterator_tracker_GetTrustLevel( void *iface, TrustLevel *level )
{
    return IIterator_HSTRING_GetTrustLevel( &iterator_impl_from_tracker( iface )->IIterator_HSTRING_iface, level );
}

static const void *const iterator_tracker_vtbl[] =
{
    iterator_tracker_QI, iterator_tracker_AddRef, iterator_tracker_Release,
    iterator_tracker_GetIids, iterator_tracker_GetRuntimeClassName, iterator_tracker_GetTrustLevel,
    iterator_tracker_get_Current, iterator_tracker_get_HasCurrent, iterator_tracker_MoveNext, iterator_tracker_GetMany,
    tracker_Enable, tracker_GetCounts,
};

static const struct IVectorView_HSTRINGVtbl hstring_vector_vtbl =
{
    hstring_vector_QueryInterface,
    hstring_vector_AddRef,
    hstring_vector_Release,
    /* IInspectable methods */
    hstring_vector_GetIids,
    hstring_vector_GetRuntimeClassName,
    hstring_vector_GetTrustLevel,
    /* IVectorView<HSTRING> methods */
    hstring_vector_GetAt,
    hstring_vector_get_Size,
    hstring_vector_IndexOf,
    hstring_vector_GetMany,
};

static const struct IIterable_HSTRINGVtbl iterable_view_hstring_vtbl;
static const struct IVector_HSTRINGVtbl hstring_ivector_vtbl;
static const void *const hstring_view_tracker_vtbl[];
static const void *const hstring_iterable_tracker_vtbl[];
static const void *const hstring_ivector_tracker_vtbl[];

HRESULT hstring_vector_create(HSTRING *values, SIZE_T count, IVectorView_HSTRING **out)
{
    struct hstring_vector *impl;
    HSTRING *buf = NULL;

    if (!out) return E_POINTER;
    if (!(impl = calloc(1, sizeof(*impl)))) return E_OUTOFMEMORY;
    if (count)
    {
        if (!(buf = malloc(count * sizeof(HSTRING))))
        {
            free(impl);
            return E_OUTOFMEMORY;
        }
        memcpy(buf, values, count * sizeof(HSTRING));
    }

    impl->IVectorView_HSTRING_iface.lpVtbl = &hstring_vector_vtbl;
    impl->IIterable_HSTRING_iface.lpVtbl = &iterable_view_hstring_vtbl;
    impl->IVector_HSTRING_iface.lpVtbl = &hstring_ivector_vtbl;
    winrt_obj_init_faces( &impl->core, &hstring_vector_type, impl->obj_faces );
    impl->core.tracker_face = hstring_vector_tracker;
    impl->obj_faces[0] = &impl->IVectorView_HSTRING_iface;
    impl->obj_faces[1] = &impl->IIterable_HSTRING_iface;
    impl->obj_faces[2] = &impl->IVector_HSTRING_iface;
    memcpy(impl->view_face, hstring_view_tracker_vtbl, sizeof(impl->view_face));
    memcpy(impl->iterable_face, hstring_iterable_tracker_vtbl, sizeof(impl->iterable_face));
    memcpy(impl->ivector_face, hstring_ivector_tracker_vtbl, sizeof(impl->ivector_face));
    impl->count = count;
    impl->capacity = count;
    impl->values = buf;

    *out = (IVectorView_HSTRING *)&impl->IVectorView_HSTRING_iface;
    return S_OK;
}

/* Return the COM IVectorView interface pointer (passthrough for COM faces). */
IVectorView_HSTRING *hstring_vector_com_iface( IVectorView_HSTRING *face )
{
    return face;
}

/* Release through the Mda face array (entry 2, COM order), not the COM lpVtbl. */
void hstring_vector_release(IVectorView_HSTRING *iface)
{
    const void *const *face = (const void *const *)iface;
    ((HRESULT (WINAPI *)(void *))face[2])(iface);
}

/*
 * CoreRT element getters consume the returned HSTRING as an RCW object.
 * Disassembly of the app's SharedLibrary glue (rcw wrapper at +0x82c8d0,
 * thunk at +0x82c930) pins the layout:
 *
 *   rax = *(obj + 0)          ; the projection entry (face[0])
 *   rcx = *(rax + 0)          ; "this" = face[0] address (never deref'd)
 *   call rax                  ; entry(rcx=this, rdx=obj, r8=arg, r9=&result)
 *
 * so obj+0 must be a pointer to a face array whose first slot is a callable
 * method, and that method receives the RCW in rdx plus the caller's out-slot
 * in r9 (index/arg in r8).  The out-slot can hold sentinels (-1, 0xC), so
 * writes go through the readable/writable probe pattern used by the faces.
 * Every slot recovers the object from rdx; the face array lives inline in the
 * object.  Entry hands back the plain HSTRING, which the framework's string
 * factory consumes as a {length, buffer} header, so marshalling stays generic.
 */
struct hstring_rcw
{
    UINT32 flags;               /* +0x00: HSTRING header flags (0) */
    UINT32 length;              /* +0x04: the app's HSTRING marshal reads it */
    const void *face_inline[1]; /* +0x08: face[0] = QI, the app calls this slot */
    WCHAR *buffer;              /* +0x10: the app's HSTRING marshal reads the
                                 * char pointer here (HSTRING_HEADER.str) */
    LONG ref;                   /* +0x18: the app's release-guard count */
    const void *face_ext[10];   /* +0x20: face[2..11], slot offsets unchanged */
    HSTRING str;                /* +0x48 */
};

/* Dual-shape object.  The CoreRT RCW release guard decrements the count at
 * +0x18 (two face slots then the count is the native-RCW layout the MCG
 * releases through) and the projection glue calls face[0] at +8, so our QI
 * face and that guard share one count; the guard reading a face pointer as
 * a refcount goes huge-negative and fail-fasts.  The MCG string marshal
 * reads the SAME object as a plain HSTRING header ({flags@0, length@4,
 * str@16}): the old {face-ptr@0, AddRef-face@16} layout made it read the
 * face-ptr high dword as the length and the AddRef machine code as the
 * chars, so the culture cache copied code bytes into a System.String and
 * ResolveLocaleName got len 153, str L"\01b8".  flags/length/buffer make
 * the wrapper a valid header for that read; Wine's own accessors
 * (GetStringLen/RawBuffer/Compare) read it correctly through the same
 * fields. */
C_ASSERT( offsetof( struct hstring_rcw, ref ) == 0x18 );
C_ASSERT( offsetof( struct hstring_rcw, length ) == 0x04 );
C_ASSERT( offsetof( struct hstring_rcw, buffer ) == 0x10 );
C_ASSERT( offsetof( struct hstring_rcw, face_ext ) == 0x20 );

static HRESULT WINAPI hstring_rcw_Entry( void *this, struct hstring_rcw *obj, UINT32 arg, HSTRING *out )
{
    (void)this; (void)arg;
    TRACE( "obj %p, out %p, str %s.\n", obj, out, debugstr_w( obj->buffer ) );
    if (out && (UINT_PTR)out > 0x10000 && (UINT_PTR)out != ~(UINT_PTR)0) *out = obj->str;
    return S_OK;
}

static HRESULT WINAPI hstring_rcw_QI( void *this, struct hstring_rcw *obj, REFIID iid, void **out )
{
    (void)this;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IReferenceTrackerTarget_glob ) || IsEqualGUID( iid, &IID_IReferenceTracker_glob ))
        return RoapiGetTrackerFace( obj->str, GLOB_PROPERTY_TYPE_STRING, obj->length, out );
    *out = obj;
    InterlockedIncrement( &obj->ref );
    return S_OK;
}

static ULONG WINAPI hstring_rcw_AddRef( void *this, struct hstring_rcw *obj )
{
    (void)this;
    return InterlockedIncrement( &obj->ref );
}

static ULONG WINAPI hstring_rcw_Release( void *this, struct hstring_rcw *obj )
{
    ULONG ref;
    (void)this;
    ref = InterlockedDecrement( &obj->ref );
    if (!ref)
    {
        WindowsDeleteString( obj->str );
        free( obj );
    }
    return ref;
}

static UINT64 WINAPI hstring_rcw_ToString( void *this, struct hstring_rcw *obj )
{
    (void)this;
    return (UINT64)(UINT_PTR)obj->str;
}

static UINT64 WINAPI hstring_rcw_get_Length( void *this, struct hstring_rcw *obj )
{
    (void)this;
    return (UINT64)obj->length;
}

static HRESULT WINAPI hstring_rcw_GetIids( void *this, struct hstring_rcw *obj, ULONG *count, IID **iids )
{
    (void)this; (void)obj;
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI hstring_rcw_GetRuntimeClassName( void *this, struct hstring_rcw *obj, HSTRING *name )
{
    static const WCHAR cn[] = L"Windows.Foundation.IReference`1<String>";
    (void)this; (void)obj;
    return WindowsCreateString( cn, ARRAY_SIZE(cn) - 1, name );
}

static HRESULT WINAPI hstring_rcw_GetTrustLevel( void *this, struct hstring_rcw *obj, TrustLevel *level )
{
    (void)this; (void)obj;
    if (level) *level = BaseTrust;
    return S_OK;
}

/* The app probes equality of two projected strings through IndexOf. */
static HRESULT WINAPI hstring_rcw_IndexOf( void *this, struct hstring_rcw *obj, HSTRING element,
                                           UINT32 *index, boolean *found )
{
    HSTRING probe = element;
    INT32 order = 1;
    (void)this;
    if (probe && (UINT_PTR)probe > 0x10000 && slot_readable( probe ) && *(const UINT32 *)probe > 0x10000)
        probe = ((struct hstring_rcw *)probe)->str; /* RCW probe */
    if (index && (UINT_PTR)index > 0x10000 && (UINT_PTR)index != ~(UINT_PTR)0) *index = 0;
    if (found && (UINT_PTR)found > 0x10000 && (UINT_PTR)found != ~(UINT_PTR)0)
    {
        *found = probe == obj->str;
        if (!*found && probe) *found = SUCCEEDED( WindowsCompareStringOrdinal( obj->str, probe, &order )) && !order;
    }
    return S_OK;
}

/* Duplicate str into an RCW-shaped object (ref 1); returns str on failure. */
static UINT64 hstring_rcw_wrap( HSTRING str )
{
    static const void *const hstring_rcw_vtbl[] =
    {
        hstring_rcw_QI, hstring_rcw_AddRef, hstring_rcw_Release,
        hstring_rcw_GetIids, hstring_rcw_GetRuntimeClassName, hstring_rcw_GetTrustLevel,
        hstring_rcw_Entry, hstring_rcw_get_Length, hstring_rcw_IndexOf, hstring_rcw_ToString,
        tracker_Enable, tracker_GetCounts,
    };
    struct hstring_rcw *rcw = calloc( 1, sizeof(*rcw) );
    if (!rcw) return (UINT64)(UINT_PTR)str;
    rcw->flags = 0;
    rcw->length = WindowsGetStringLen( str );
    rcw->buffer = (WCHAR *)WindowsGetStringRawBuffer( str, NULL );
    /* face[0] lives before the count (the app's projection glue calls it at
     * +8 and its release guard decrements the count at +0x18); face[1]'s old
     * slot is now the HSTRING header str pointer, and the rest of the array
     * keeps its offsets after the count, indices unchanged. */
    rcw->face_inline[0] = hstring_rcw_vtbl[0];
    memcpy( (void *)rcw->face_ext, hstring_rcw_vtbl + 2, sizeof(rcw->face_ext) );
    rcw->str = str;
    rcw->ref = 1;
    return (UINT64)(UINT_PTR)rcw;
}

/* Unwrap a projected-string RCW (as handed out by hstring_rcw_wrap / the
 * projection Entry face) back to a plain HSTRING; a plain HSTRING passes
 * through.  The RCW's first slot is a face pointer (huge), a plain HSTRING's
 * first u32 is its length (small), which discriminates the two shapes.  Reused
 * by every projected face that receives a string argument from the app. */
HSTRING hstring_rcw_unwrap( HSTRING s )
{
    if (s && (UINT_PTR)s > 0x10000 && slot_readable( s ) && *(const UINT32 *)s > 0x10000)
        return ((struct hstring_rcw *)s)->str;
    return s;
}

/*
 *
 * IIterable<HSTRING>
 *
 */

DEFINE_IINSPECTABLE_(iterable_view_hstring, IIterable_HSTRING, struct hstring_vector, view_impl_from_IIterable_HSTRING,
                     IIterable_HSTRING_iface, &impl->IVectorView_HSTRING_iface)

/* CoreRT asks the face for its {11d3b13a} projection; the face answers it through
 * the kernel's per-instance tracker hook. */
static HRESULT WINAPI iterable_view_hstring_QI( IIterable_HSTRING *iface, REFIID iid, void **out )
{
    struct hstring_vector *impl = view_impl_from_IIterable_HSTRING( iface );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static HRESULT WINAPI iterable_view_hstring_First( IIterable_HSTRING *iface, IIterator_HSTRING **value )
{
    struct hstring_vector *impl = view_impl_from_IIterable_HSTRING(iface);
    struct iterator_hstring *iter;

    TRACE("iface %p, value %p.\n", iface, value);

    if (!(iter = calloc(1, sizeof(*iter)))) return E_OUTOFMEMORY;
    iter->IIterator_HSTRING_iface.lpVtbl = &iterator_hstring_vtbl;
    winrt_obj_init_faces( &iter->core, &iterator_hstring_type, iter->obj_faces );
    iter->core.tracker_face = hstring_iter_tracker;
    iter->obj_faces[0] = &iter->IIterator_HSTRING_iface;

    memcpy(iter->face, iterator_tracker_vtbl, sizeof(iter->face));
    IVectorView_HSTRING_AddRef((iter->view = &impl->IVectorView_HSTRING_iface));
    iter->size = impl->count;

    *value = &iter->IIterator_HSTRING_iface;
    return S_OK;
}

static const struct IIterable_HSTRINGVtbl iterable_view_hstring_vtbl =
{
    /* IUnknown methods */
    iterable_view_hstring_QI,
    iterable_view_hstring_AddRef,
    iterable_view_hstring_Release,
    /* IInspectable methods */
    iterable_view_hstring_GetIids,
    iterable_view_hstring_GetRuntimeClassName,
    iterable_view_hstring_GetTrustLevel,
    /* IIterable<HSTRING> methods */
    iterable_view_hstring_First,
};

/*
 *
 * IVector<HSTRING> (Windows.Foundation.Collections.IVector`1<String>,
 * IID {98b9acc1-4b56-532e-ac73-03d5291cca90}). Shares the hstring_vector
 * buffer; mutation methods resize it with realloc().
 *
 */

DEFINE_IINSPECTABLE_(hstring_ivector, IVector_HSTRING, struct hstring_vector,
                     impl_from_IVector_HSTRING, IVector_HSTRING_iface, &impl->IVectorView_HSTRING_iface)

static HRESULT WINAPI hstring_ivector_QI( IVector_HSTRING *iface, REFIID iid, void **out )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING( iface );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static HRESULT WINAPI hstring_ivector_GetAt( IVector_HSTRING *iface, UINT32 index, HSTRING *value )
{
    return IVectorView_HSTRING_GetAt( &impl_from_IVector_HSTRING(iface)->IVectorView_HSTRING_iface, index, value );
}

static HRESULT WINAPI hstring_ivector_get_Size( IVector_HSTRING *iface, UINT32 *value )
{
    return IVectorView_HSTRING_get_Size( &impl_from_IVector_HSTRING(iface)->IVectorView_HSTRING_iface, value );
}

static HRESULT WINAPI hstring_ivector_GetView( IVector_HSTRING *iface, IVectorView_HSTRING **value )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING(iface);
    TRACE("iface %p, value %p.\n", iface, value);
    if (!value) return E_POINTER;
    *value = &impl->IVectorView_HSTRING_iface;
    IUnknown_AddRef(*value);
    return S_OK;
}

static HRESULT WINAPI hstring_ivector_IndexOf( IVector_HSTRING *iface, HSTRING element,
                                               UINT32 *index, boolean *found )
{
    return IVectorView_HSTRING_IndexOf( &impl_from_IVector_HSTRING(iface)->IVectorView_HSTRING_iface,
                                        element, index, found );
}

static HRESULT WINAPI hstring_ivector_SetAt( IVector_HSTRING *iface, UINT32 index, HSTRING value )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING(iface);
    HSTRING dup = NULL;
    HRESULT hr;

    TRACE("iface %p, index %u, value %p.\n", iface, index, value);
    if (index >= impl->count) return E_BOUNDS;
    if (FAILED(hr = WindowsDuplicateString(value, &dup))) return hr;
    WindowsDeleteString(impl->values[index]);
    impl->values[index] = dup;
    return S_OK;
}

static HRESULT hstring_vector_insert( struct hstring_vector *impl, UINT32 index, HSTRING value )
{
    HSTRING dup = NULL;
    HRESULT hr;

    if (index > impl->count) return E_BOUNDS;
    if (impl->count >= impl->capacity)
    {
        ULONG new_cap = impl->capacity ? impl->capacity * 2 : 4;
        HSTRING *grown = realloc(impl->values, new_cap * sizeof(*grown));
        if (!grown) return E_OUTOFMEMORY;
        impl->values = grown;
        impl->capacity = new_cap;
    }
    if (FAILED(hr = WindowsDuplicateString(value, &dup))) return hr;
    memmove(impl->values + index + 1, impl->values + index,
            (impl->count - index) * sizeof(*impl->values));
    impl->values[index] = dup;
    impl->count++;
    return S_OK;
}

static HRESULT WINAPI hstring_ivector_InsertAt( IVector_HSTRING *iface, UINT32 index, HSTRING value )
{
    return hstring_vector_insert(impl_from_IVector_HSTRING(iface), index, value);
}

static HRESULT WINAPI hstring_ivector_RemoveAt( IVector_HSTRING *iface, UINT32 index )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING(iface);

    TRACE("iface %p, index %u.\n", iface, index);
    if (index >= impl->count) return E_BOUNDS;
    WindowsDeleteString(impl->values[index]);
    impl->count--;
    memmove(impl->values + index, impl->values + index + 1,
            (impl->count - index) * sizeof(*impl->values));
    return S_OK;
}

static HRESULT WINAPI hstring_ivector_Append( IVector_HSTRING *iface, HSTRING value )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING(iface);
    return hstring_vector_insert(impl, impl->count, value);
}

static HRESULT WINAPI hstring_ivector_RemoveAtEnd( IVector_HSTRING *iface )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING(iface);

    TRACE("iface %p.\n", iface);
    if (!impl->count) return E_BOUNDS;
    WindowsDeleteString(impl->values[--impl->count]);
    return S_OK;
}

static HRESULT WINAPI hstring_ivector_Clear( IVector_HSTRING *iface )
{
    struct hstring_vector *impl = impl_from_IVector_HSTRING(iface);

    TRACE("iface %p.\n", iface);
    while (impl->count) WindowsDeleteString(impl->values[--impl->count]);
    return S_OK;
}

static const struct IVector_HSTRINGVtbl hstring_ivector_vtbl =
{
    /* IUnknown methods */
    hstring_ivector_QI,
    hstring_ivector_AddRef,
    hstring_ivector_Release,
    /* IInspectable methods */
    hstring_ivector_GetIids,
    hstring_ivector_GetRuntimeClassName,
    hstring_ivector_GetTrustLevel,
    /* IVector<HSTRING> methods */
    hstring_ivector_GetAt,
    hstring_ivector_get_Size,
    hstring_ivector_GetView,
    hstring_ivector_IndexOf,
    hstring_ivector_SetAt,
    hstring_ivector_InsertAt,
    hstring_ivector_RemoveAt,
    hstring_ivector_Append,
    hstring_ivector_RemoveAtEnd,
    hstring_ivector_Clear,
};
