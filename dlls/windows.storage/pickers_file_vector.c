/*
 * WinRT Windows.Storage.Pickers StorageFile VectorView Implementation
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

#include "pickers_private.h"

/* =========================================================================
 * IVectorView<StorageFile *> + IIterable<StorageFile *> for PickMultipleFilesAsync
 * ========================================================================= */

struct file_vector_view
{
    IVectorView_StorageFile IVectorView_StorageFile_iface;
    __FIIterable_1_Windows__CStorage__CStorageFile __FIIterable_iface;
    struct winrt_obj core;
    IStorageFile **items;
    UINT32 count;
};

struct file_iterator
{
    __FIIterator_1_Windows__CStorage__CStorageFile __FIIterator_iface;
    struct winrt_obj core;
    struct file_vector_view *view;
    UINT32 index;
};

static void WINAPI file_vector_view_destroy( struct winrt_obj *obj )
{
    struct file_vector_view *impl = CONTAINING_RECORD( obj, struct file_vector_view, core );
    UINT32 i;
    for (i = 0; i < impl->count; ++i) IStorageFile_Release( impl->items[i] );
    free( impl->items );
    free( impl );
}
static const struct winrt_flat_face_entry file_vector_view_faces[] =
{
    { &IID_IVectorView_StorageFile, offsetof( struct file_vector_view, IVectorView_StorageFile_iface ) },
    { &IID___FIIterable_1_Windows__CStorage__CStorageFile, offsetof( struct file_vector_view, __FIIterable_iface ) },
};
static const GUID *const file_vector_view_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type file_vector_view_type =
{
    "Windows.Foundation.Collections.IVectorView`1<Windows.Storage.StorageFile>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, file_vector_view_destroy,
    file_vector_view_reject_iids, ARRAY_SIZE( file_vector_view_reject_iids ),
    file_vector_view_faces, ARRAY_SIZE( file_vector_view_faces ),
};

static void WINAPI file_iterator_destroy( struct winrt_obj *obj )
{
    struct file_iterator *impl = CONTAINING_RECORD( obj, struct file_iterator, core );
    IVectorView_StorageFile_Release( &impl->view->IVectorView_StorageFile_iface );
    free( impl );
}
static const struct winrt_flat_face_entry file_iterator_faces[] =
{
    { &IID___FIIterator_1_Windows__CStorage__CStorageFile,
      offsetof( struct file_iterator, __FIIterator_iface ) },
};
static const GUID *const file_iterator_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type file_iterator_type =
{
    "Windows.Foundation.Collections.IIterator`1<Windows.Storage.StorageFile>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, file_iterator_destroy,
    file_iterator_reject_iids, ARRAY_SIZE( file_iterator_reject_iids ),
    file_iterator_faces, ARRAY_SIZE( file_iterator_faces ),
};

static inline struct file_vector_view *impl_from_file_vector_view( IVectorView_StorageFile *iface )
{
    return CONTAINING_RECORD( iface, struct file_vector_view, IVectorView_StorageFile_iface );
}

static inline struct file_iterator *impl_from_file_iterator( __FIIterator_1_Windows__CStorage__CStorageFile *iface )
{
    return CONTAINING_RECORD( iface, struct file_iterator, __FIIterator_iface );
}

static HRESULT WINAPI file_iterator_QueryInterface( __FIIterator_1_Windows__CStorage__CStorageFile *iface, REFIID iid, void **out )
{
    struct file_iterator *impl = impl_from_file_iterator( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI file_iterator_AddRef( __FIIterator_1_Windows__CStorage__CStorageFile *iface )
{
    return winrt_obj_addref( &impl_from_file_iterator( iface )->core );
}

static ULONG WINAPI file_iterator_Release( __FIIterator_1_Windows__CStorage__CStorageFile *iface )
{
    return winrt_obj_release( &impl_from_file_iterator( iface )->core );
}

static HRESULT WINAPI file_iterator_GetIids( __FIIterator_1_Windows__CStorage__CStorageFile *iface, ULONG *c, IID **iids )
{
    return winrt_obj_get_iids( &file_iterator_type, c, iids );
}
static HRESULT WINAPI file_iterator_GetRuntimeClassName( __FIIterator_1_Windows__CStorage__CStorageFile *iface, HSTRING *n )
{
    static const WCHAR name[] = L"Windows.Foundation.Collections.IIterator`1<Windows.Storage.StorageFile>";
    return WindowsCreateString( name, ARRAY_SIZE( name ) - 1, n );
}
static HRESULT WINAPI file_iterator_GetTrustLevel( __FIIterator_1_Windows__CStorage__CStorageFile *iface, TrustLevel *l )
{
    if (!l) return E_POINTER;
    *l = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI file_iterator_get_Current( __FIIterator_1_Windows__CStorage__CStorageFile *iface, IStorageFile **value )
{
    struct file_iterator *impl = impl_from_file_iterator( iface );
    if (!value) return E_POINTER;
    *value = NULL;
    if (impl->index >= impl->view->count) return E_BOUNDS;
    *value = impl->view->items[impl->index];
    IStorageFile_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI file_iterator_get_HasCurrent( __FIIterator_1_Windows__CStorage__CStorageFile *iface, boolean *value )
{
    struct file_iterator *impl = impl_from_file_iterator( iface );
    if (!value) return E_POINTER;
    *value = impl->index < impl->view->count;
    return S_OK;
}

static HRESULT WINAPI file_iterator_MoveNext( __FIIterator_1_Windows__CStorage__CStorageFile *iface, boolean *value )
{
    struct file_iterator *impl = impl_from_file_iterator( iface );
    if (!value) return E_POINTER;
    if (impl->index < impl->view->count) ++impl->index;
    *value = impl->index < impl->view->count;
    return S_OK;
}

static HRESULT WINAPI file_iterator_GetMany( __FIIterator_1_Windows__CStorage__CStorageFile *iface, UINT32 size, IStorageFile **items, UINT32 *count )
{
    struct file_iterator *impl = impl_from_file_iterator( iface );
    UINT32 n = 0;
    if (!count) return E_POINTER;
    while (n < size && impl->index + n < impl->view->count)
    {
        if (!items) return E_POINTER;
        items[n] = impl->view->items[impl->index + n];
        IStorageFile_AddRef( items[n] );
        ++n;
    }
    impl->index += n;
    *count = n;
    return S_OK;
}

static const struct __FIIterator_1_Windows__CStorage__CStorageFileVtbl file_iterator_vtbl =
{
    file_iterator_QueryInterface,
    file_iterator_AddRef,
    file_iterator_Release,
    file_iterator_GetIids,
    file_iterator_GetRuntimeClassName,
    file_iterator_GetTrustLevel,
    file_iterator_get_Current,
    file_iterator_get_HasCurrent,
    file_iterator_MoveNext,
    file_iterator_GetMany,
};

static HRESULT WINAPI file_vector_view_QueryInterface( IVectorView_StorageFile *iface, REFIID iid, void **out )
{
    struct file_vector_view *impl = impl_from_file_vector_view( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI file_vector_view_AddRef( IVectorView_StorageFile *iface )
{
    return winrt_obj_addref( &impl_from_file_vector_view( iface )->core );
}

static ULONG WINAPI file_vector_view_Release( IVectorView_StorageFile *iface )
{
    return winrt_obj_release( &impl_from_file_vector_view( iface )->core );
}

static HRESULT WINAPI file_vector_view_GetIids( IVectorView_StorageFile *iface, ULONG *c, IID **iids )
{
    return winrt_obj_get_iids( &file_vector_view_type, c, iids );
}
static HRESULT WINAPI file_vector_view_GetRuntimeClassName( IVectorView_StorageFile *iface, HSTRING *n )
{
    static const WCHAR name[] = L"Windows.Foundation.Collections.IVectorView`1<Windows.Storage.StorageFile>";
    return WindowsCreateString( name, ARRAY_SIZE( name ) - 1, n );
}
static HRESULT WINAPI file_vector_view_GetTrustLevel( IVectorView_StorageFile *iface, TrustLevel *l )
{
    if (!l) return E_POINTER;
    *l = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI file_vector_view_GetAt( IVectorView_StorageFile *iface, UINT32 index, IStorageFile **value )
{
    struct file_vector_view *impl = impl_from_file_vector_view( iface );
    if (!value) return E_POINTER;
    *value = NULL;
    if (index >= impl->count) return E_BOUNDS;
    *value = impl->items[index];
    IStorageFile_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI file_vector_view_get_Size( IVectorView_StorageFile *iface, UINT32 *size )
{
    if (!size) return E_POINTER;
    *size = impl_from_file_vector_view( iface )->count;
    return S_OK;
}

static HRESULT WINAPI file_vector_view_IndexOf( IVectorView_StorageFile *iface, IStorageFile *element, UINT32 *index, boolean *value )
{
    struct file_vector_view *impl = impl_from_file_vector_view( iface );
    UINT32 i;
    if (!index || !value) return E_POINTER;
    for (i = 0; i < impl->count; ++i)
    {
        if (impl->items[i] == element)
        {
            *index = i;
            *value = TRUE;
            return S_OK;
        }
    }
    *index = 0;
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI file_vector_view_GetMany( IVectorView_StorageFile *iface, UINT32 start, UINT32 size, IStorageFile **items, UINT32 *count )
{
    struct file_vector_view *impl = impl_from_file_vector_view( iface );
    UINT32 n = 0;
    if (!count) return E_POINTER;
    while (n < size && start + n < impl->count)
    {
        if (!items) return E_POINTER;
        items[n] = impl->items[start + n];
        IStorageFile_AddRef( items[n] );
        ++n;
    }
    *count = n;
    return S_OK;
}

static const struct IVectorView_StorageFileVtbl file_vector_view_vtbl =
{
    file_vector_view_QueryInterface,
    file_vector_view_AddRef,
    file_vector_view_Release,
    file_vector_view_GetIids,
    file_vector_view_GetRuntimeClassName,
    file_vector_view_GetTrustLevel,
    file_vector_view_GetAt,
    file_vector_view_get_Size,
    file_vector_view_IndexOf,
    file_vector_view_GetMany,
};

DEFINE_IINSPECTABLE_( file_iterable, __FIIterable_1_Windows__CStorage__CStorageFile, struct file_vector_view, impl_from_file_iterable, __FIIterable_iface, &impl->IVectorView_StorageFile_iface )

static HRESULT WINAPI file_iterable_First( __FIIterable_1_Windows__CStorage__CStorageFile *iface, __FIIterator_1_Windows__CStorage__CStorageFile **value )
{
    struct file_vector_view *impl = impl_from_file_iterable( iface );
    struct file_iterator *iter;
    if (!value) return E_POINTER;
    if (!(iter = calloc( 1, sizeof(*iter) ))) return E_OUTOFMEMORY;
    iter->__FIIterator_iface.lpVtbl = &file_iterator_vtbl;
    winrt_obj_init_flat( &iter->core, &file_iterator_type, &iter->__FIIterator_iface );
    iter->view = impl;
    IVectorView_StorageFile_AddRef( &impl->IVectorView_StorageFile_iface );
    *value = &iter->__FIIterator_iface;
    return S_OK;
}

static const struct __FIIterable_1_Windows__CStorage__CStorageFileVtbl file_iterable_vtbl =
{
    file_iterable_QueryInterface,
    file_iterable_AddRef,
    file_iterable_Release,
    file_iterable_GetIids,
    file_iterable_GetRuntimeClassName,
    file_iterable_GetTrustLevel,
    file_iterable_First,
};

HRESULT file_vector_view_create( IStorageFile **items, UINT32 count, IVectorView_StorageFile **out )
{
    struct file_vector_view *impl = calloc( 1, sizeof(*impl) );
    if (!impl)
    {
        UINT32 i;
        for (i = 0; i < count; ++i) IStorageFile_Release( items[i] );
        free( items );
        return E_OUTOFMEMORY;
    }
    impl->IVectorView_StorageFile_iface.lpVtbl = &file_vector_view_vtbl;
    impl->__FIIterable_iface.lpVtbl = &file_iterable_vtbl;
    winrt_obj_init_flat( &impl->core, &file_vector_view_type, &impl->IVectorView_StorageFile_iface );
    impl->items = items;
    impl->count = count;
    *out = &impl->IVectorView_StorageFile_iface;
    return S_OK;
}
