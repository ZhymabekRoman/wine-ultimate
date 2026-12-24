/* WinRT weak reference helpers
 *
 * Copyright 2025 Zhiyi Zhang for CodeWeavers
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

#define COBJMACROS
#include "weakref.h"
#include "objbase.h"
#include "inspectable.h"
#include "wine/winrt_object.h"

/* The winrt_obj control block is contained in struct weak_reference so that we don't have to
 * allocate a separate struct for it */
struct weak_reference
{
    IWeakReference IWeakReference_iface;
    struct winrt_obj core;
    struct winrt_obj *target;
    IUnknown *object;
};

static void WINAPI weak_reference_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct weak_reference, core ) );
}

static const struct winrt_flat_face_entry weak_reference_faces[] =
{
    { &IID_IWeakReference, offsetof( struct weak_reference, IWeakReference_iface ) },
};
static const GUID *const weak_reference_reject_iids[] =
{
    &IID_IInspectable,
    &IID_IReferenceTracker_wine,
};
static const struct winrt_type weak_reference_type =
{
    "Windows.Foundation.IWeakReference`1",
    NULL, 0, WINRT_FLAG_FLAT,
    NULL, weak_reference_destroy,
    weak_reference_reject_iids, ARRAY_SIZE( weak_reference_reject_iids ),
    weak_reference_faces, ARRAY_SIZE( weak_reference_faces ),
};

static inline struct weak_reference *impl_from_IWeakReference( IWeakReference *iface )
{
    return CONTAINING_RECORD(iface, struct weak_reference, IWeakReference_iface);
}

static HRESULT WINAPI weak_reference_QueryInterface( IWeakReference *iface, REFIID iid, void **out )
{
    struct weak_reference *impl = impl_from_IWeakReference( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI weak_reference_AddRef( IWeakReference *iface )
{
    struct weak_reference *impl = impl_from_IWeakReference( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI weak_reference_Release( IWeakReference *iface )
{
    struct weak_reference *impl = impl_from_IWeakReference( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI weak_reference_Resolve( IWeakReference *iface, REFIID iid, IInspectable **out )
{
    struct weak_reference *impl = impl_from_IWeakReference( iface );
    HRESULT hr;

    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl->target || !impl->object)
        return S_OK;

    winrt_obj_addref( impl->target );
    hr = IUnknown_QueryInterface( impl->object, iid, (void **)out );
    winrt_obj_release( impl->target );
    return hr;
}

static const struct IWeakReferenceVtbl weak_reference_vtbl =
{
    weak_reference_QueryInterface,
    weak_reference_AddRef,
    weak_reference_Release,
    weak_reference_Resolve,
};

static inline struct weak_reference_source *impl_from_IWeakReferenceSource( IWeakReferenceSource *iface )
{
    return CONTAINING_RECORD(iface, struct weak_reference_source, IWeakReferenceSource_iface);
}

static HRESULT WINAPI weak_reference_source_QueryInterface( IWeakReferenceSource *iface, REFIID iid, void **out )
{
    struct weak_reference_source *weak_reference_source = impl_from_IWeakReferenceSource( iface );
    struct weak_reference *weak_reference = impl_from_IWeakReference( weak_reference_source->weak_reference );
    return IUnknown_QueryInterface( weak_reference->object, iid, out );
}

static ULONG WINAPI weak_reference_source_AddRef( IWeakReferenceSource *iface )
{
    struct weak_reference_source *weak_reference_source = impl_from_IWeakReferenceSource( iface );
    struct weak_reference *weak_reference = impl_from_IWeakReference( weak_reference_source->weak_reference );
    return IUnknown_AddRef( weak_reference->object );
}

static ULONG WINAPI weak_reference_source_Release( IWeakReferenceSource *iface )
{
    struct weak_reference_source *weak_reference_source = impl_from_IWeakReferenceSource( iface );
    struct weak_reference *weak_reference = impl_from_IWeakReference( weak_reference_source->weak_reference );
    return IUnknown_Release( weak_reference->object );
}

static HRESULT WINAPI weak_reference_source_GetWeakReference( IWeakReferenceSource *iface,
                                                              IWeakReference **weak_reference )
{
    struct weak_reference_source *impl = impl_from_IWeakReferenceSource( iface );

    *weak_reference = impl->weak_reference;
    IWeakReference_AddRef( *weak_reference );
    return S_OK;
}

static const struct IWeakReferenceSourceVtbl weak_reference_source_vtbl =
{
    weak_reference_source_QueryInterface,
    weak_reference_source_AddRef,
    weak_reference_source_Release,
    weak_reference_source_GetWeakReference,
};

static HRESULT weak_reference_create( struct winrt_obj *target, IUnknown *object, IWeakReference **out )
{
    struct weak_reference *weak_reference;

    if (!(weak_reference = calloc( 1, sizeof(*weak_reference) )))
        return E_OUTOFMEMORY;

    weak_reference->IWeakReference_iface.lpVtbl = &weak_reference_vtbl;
    winrt_obj_init_flat( &weak_reference->core, &weak_reference_type,
                         &weak_reference->IWeakReference_iface );
    weak_reference->target = target;
    weak_reference->object = object;
    *out = &weak_reference->IWeakReference_iface;
    return S_OK;
}

HRESULT weak_reference_source_init( struct weak_reference_source *source, IUnknown *object,
                                    struct winrt_obj *target )
{
    source->IWeakReferenceSource_iface.lpVtbl = &weak_reference_source_vtbl;
    return weak_reference_create( target, object, &source->weak_reference );
}

void weak_reference_source_clear( struct weak_reference_source *source )
{
    struct weak_reference *weak_reference;

    if (!source->weak_reference) return;
    weak_reference = impl_from_IWeakReference( source->weak_reference );
    weak_reference->target = NULL;
    weak_reference->object = NULL;
    source->weak_reference = NULL;
    /* release the base reference held by the managed object */
    winrt_obj_release( &weak_reference->core );
}
