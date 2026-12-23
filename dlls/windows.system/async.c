/* WinRT asynchronous operations that are born completed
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

WINE_DEFAULT_DEBUG_CHANNEL(winsystem);

/*
 * Windows.System.User property lookups are RemoteAsync calls into the per-user property store,
 * which a prefix has no provider for, so the operations this module hands out are created already
 * completed: IAsyncInfo::Status reports Completed, put_Completed invokes the handler synchronously
 * and GetResults returns the result built at creation time (here NULL, the documented "no such
 * property" answer).  Both the C++/CX and the C++/WinRT projection accept a completed operation
 * whose handler is called on the calling thread, and no failure is ever thrown, which is what the
 * app's await path needs to make progress instead of parking.
 *
 * The object is one allocation with the operation vtable at offset 0 and the IAsyncInfo vtable
 * pointer at offset sizeof(void *), so IAsyncInfo_QueryInterface can hand back the same object;
 * one vtable pair serves every closed instantiation because the parameterized IID and the runtime
 * class name are per-object fields.  Same shape as
 * dlls/windows.networking.pushnotifications/async.c.
 */

struct async_op
{
    const void *self_vtbl;
    const void *info_vtbl;
    struct winrt_obj core;
    const IID *iid;
    const WCHAR *class_name;
    void *handler;        /* IAsyncOperationCompletedHandler`1<T> *, owned */
    IInspectable *result; /* owned */
};

static void WINAPI async_op_destroy( struct winrt_obj *obj )
{
    struct async_op *impl = CONTAINING_RECORD( obj, struct async_op, core );

    if (impl->handler) IUnknown_Release( (IUnknown *)impl->handler );
    if (impl->result) IInspectable_Release( impl->result );
    free( impl );
}

/* Flat leading-slot type: slot 0 is the per-instance closed-instantiation face
 * (its IID is chosen at creation, so a NULL table IID keeps it out of the
 * static face list and the QI wrapper matches impl->iid first), slot 1 is the
 * fixed IAsyncInfo face. */
static const struct winrt_flat_face_entry async_op_faces[] =
{
    { NULL, offsetof( struct async_op, self_vtbl ) },
    { &IID_IAsyncInfo, offsetof( struct async_op, info_vtbl ) },
};
static const struct winrt_type async_op_type =
{
    "Windows.Foundation.IAsyncOperation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, async_op_destroy, NULL, 0,
    async_op_faces, ARRAY_SIZE( async_op_faces ),
};

static inline struct async_op *impl_from_self( const void *iface )
{
    return (struct async_op *)iface;
}

static inline struct async_op *impl_from_info( const void *iface )
{
    return (struct async_op *)((const BYTE *)iface - sizeof(void *));
}

static void invoke_completed_handler( struct async_op *impl )
{
    void **vtbl;
    HRESULT (STDMETHODCALLTYPE *invoke)( void *handler, void *async, enum AsyncStatus status );

    if (!impl->handler) return;

    /* The completed handlers are { QueryInterface, AddRef, Release, Invoke }. */
    vtbl = *(void ***)impl->handler;
    invoke = (void *)vtbl[3];
    invoke( impl->handler, (void *)impl, Completed );
}

static HRESULT WINAPI op_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct async_op *impl = impl_from_self( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    *out = NULL;

    /* The closed-instantiation face IID is per-instance. */
    if (IsEqualGUID( iid, impl->iid ))
    {
        *out = (void *)impl;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }

    return winrt_obj_qi( &impl->core, (void *)iface, iid, out );
}

static ULONG WINAPI op_AddRef( const void *iface )
{
    struct async_op *impl = impl_from_self( iface );
    ULONG ref = winrt_obj_addref( &impl->core );

    TRACE( "iface %p, new ref %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI op_Release( const void *iface )
{
    struct async_op *impl = impl_from_self( iface );
    ULONG ref = winrt_obj_release( &impl->core );

    TRACE( "iface %p, new ref %lu.\n", iface, ref );
    return ref;
}

static HRESULT async_op_get_iids( struct async_op *impl, ULONG *iid_count, IID **iids )
{
    IID *array;

    if (!iid_count || !iids) return E_POINTER;
    if (!(array = CoTaskMemAlloc( 2 * sizeof(*array) ))) return E_OUTOFMEMORY;
    array[0] = *impl->iid;
    array[1] = IID_IAsyncInfo;
    *iid_count = 2;
    *iids = array;
    return S_OK;
}

static HRESULT WINAPI op_GetIids( const void *iface, ULONG *iid_count, IID **iids )
{
    struct async_op *impl = impl_from_self( iface );

    return async_op_get_iids( impl, iid_count, iids );
}

static HRESULT WINAPI op_GetRuntimeClassName( const void *iface, HSTRING *class_name )
{
    struct async_op *impl = impl_from_self( iface );

    if (!class_name) return E_POINTER;
    return WindowsCreateString( impl->class_name, lstrlenW( impl->class_name ), class_name );
}

static HRESULT WINAPI op_GetTrustLevel( const void *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI op_put_Completed( const void *iface, void *handler )
{
    struct async_op *impl = impl_from_self( iface );

    TRACE( "iface %p, handler %p.\n", iface, handler );

    if (impl->handler) IUnknown_Release( (IUnknown *)impl->handler );
    impl->handler = handler;
    if (handler) IUnknown_AddRef( (IUnknown *)handler );

    /* The operation is born completed: a handler attached later fires at once. */
    invoke_completed_handler( impl );
    return S_OK;
}

static HRESULT WINAPI op_get_Completed( const void *iface, void **handler )
{
    struct async_op *impl = impl_from_self( iface );

    TRACE( "iface %p, handler %p.\n", iface, handler );

    if (!handler) return E_POINTER;
    *handler = impl->handler;
    if (*handler) IUnknown_AddRef( (IUnknown *)*handler );
    return S_OK;
}

static HRESULT WINAPI op_GetResults( const void *iface, void **results )
{
    struct async_op *impl = impl_from_self( iface );

    TRACE( "iface %p, results %p.\n", iface, results );

    if (!results) return E_POINTER;
    *results = (void *)impl->result;
    if (*results) IInspectable_AddRef( impl->result );
    return S_OK;
}

const void *async_op_vtbl[] =
{
    op_QueryInterface,
    op_AddRef,
    op_Release,
    op_GetIids,
    op_GetRuntimeClassName,
    op_GetTrustLevel,
    op_put_Completed,
    op_get_Completed,
    op_GetResults,
};

static HRESULT WINAPI info_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct async_op *impl = impl_from_info( iface );

    return op_QueryInterface( (void *)impl, iid, out );
}

static ULONG WINAPI info_AddRef( const void *iface )
{
    struct async_op *impl = impl_from_info( iface );

    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI info_Release( const void *iface )
{
    struct async_op *impl = impl_from_info( iface );
    ULONG ref = winrt_obj_release( &impl->core );

    TRACE( "iface %p, new ref %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI info_GetIids( const void *iface, ULONG *iid_count, IID **iids )
{
    struct async_op *impl = impl_from_info( iface );

    return async_op_get_iids( impl, iid_count, iids );
}

static HRESULT WINAPI info_GetRuntimeClassName( const void *iface, HSTRING *class_name )
{
    if (!class_name) return E_POINTER;
    return WindowsCreateString( L"Windows.Foundation.IAsyncInfo", 29, class_name );
}

static HRESULT WINAPI info_GetTrustLevel( const void *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI info_get_Id( const void *iface, UINT32 *id )
{
    TRACE( "iface %p, id %p.\n", iface, id );
    if (!id) return E_POINTER;
    *id = 1;
    return S_OK;
}

static HRESULT WINAPI info_get_Status( const void *iface, enum AsyncStatus *status )
{
    TRACE( "iface %p, status %p.\n", iface, status );
    if (!status) return E_POINTER;
    *status = Completed;
    return S_OK;
}

static HRESULT WINAPI info_get_ErrorCode( const void *iface, HRESULT *error_code )
{
    TRACE( "iface %p, error_code %p.\n", iface, error_code );
    if (!error_code) return E_POINTER;
    *error_code = S_OK;
    return S_OK;
}

static HRESULT WINAPI info_Cancel( const void *iface )
{
    TRACE( "iface %p.\n", iface );
    return S_OK;
}

static HRESULT WINAPI info_Close( const void *iface )
{
    TRACE( "iface %p.\n", iface );
    return S_OK;
}

const void *async_info_vtbl[] =
{
    info_QueryInterface,
    info_AddRef,
    info_Release,
    info_GetIids,
    info_GetRuntimeClassName,
    info_GetTrustLevel,
    info_get_Id,
    info_get_Status,
    info_get_ErrorCode,
    info_Cancel,
    info_Close,
};

struct async_op *create_async_op( const IID *iid, const WCHAR *class_name, IInspectable *result )
{
    struct async_op *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;

    impl->self_vtbl = async_op_vtbl;
    impl->info_vtbl = async_info_vtbl;
    winrt_obj_init_flat( &impl->core, &async_op_type, &impl->self_vtbl );
    impl->iid = iid;
    impl->class_name = class_name;
    impl->result = result;
    if (result) IInspectable_AddRef( result );

    TRACE( "created op %p, iid %s, result %p.\n", impl, debugstr_guid( iid ), result );
    return impl;
}

void *async_op_iface( struct async_op *impl )
{
    return (void *)impl;
}

void async_op_release( struct async_op *impl )
{
    op_Release( (void *)impl );
}
