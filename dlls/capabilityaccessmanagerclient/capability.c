/* Copyright 2026 Paul Gofman for CodeWeavers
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

WINE_DEFAULT_DEBUG_CHANNEL(capability);

/* CoreRT's RCW: failing the {11d3b13a} (IReferenceTracker) query makes the
 * projection glue store the raw pointer as a managed reference and the GC then
 * walks into the Wine vtable (failfast c0000005 at mrt100_app+0x727d0). */
extern HRESULT WINAPI RoapiGetTrackerFace( void *owner, INT32 type, UINT32 count, void **out );

static const GUID IID_IReferenceTracker_cap =
    { 0x11d3b13a, 0x180e, 0x4789, { 0xa8, 0xbe, 0x77, 0x12, 0x88, 0x28, 0x93, 0xe6 } };

static EventRegistrationToken dummy_cookie = {.value = 0xdeadbeef};

struct capability_statics
{
    IActivationFactory IActivationFactory_iface;
    IAppCapabilityStatics IAppCapabilityStatics_iface;
    LONG ref;
};

static struct capability_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct capability_statics, IActivationFactory_iface );
}

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct capability_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &impl->IActivationFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IAppCapabilityStatics ))
    {
        *out = &impl->IAppCapabilityStatics_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IReferenceTracker_cap ))
        return RoapiGetTrackerFace( impl, 20, 0, out );

    FIXME( "%s not implemented.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct capability_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct capability_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "iface %p, instance %p stub!\n", iface, instance );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl factory_vtbl =
{
    factory_QueryInterface,
    factory_AddRef,
    factory_Release,
    /* IInspectable methods */
    factory_GetIids,
    factory_GetRuntimeClassName,
    factory_GetTrustLevel,
    /* IActivationFactory methods */
    factory_ActivateInstance,
};

struct capability
{
    IAppCapability IAppCapability_iface;
    HSTRING name;
    LONG ref;
};

static struct capability *impl_from_IAppCapability( IAppCapability *iface )
{
    return CONTAINING_RECORD( iface, struct capability, IAppCapability_iface );
}

static HRESULT WINAPI cap_QueryInterface( IAppCapability *iface, REFIID iid, void **out )
{
    struct capability *impl = impl_from_IAppCapability( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IAppCapability ))
    {
        *out = &impl->IAppCapability_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IReferenceTracker_cap ))
        return RoapiGetTrackerFace( impl, 20, 0, out );

    FIXME( "%s not implemented.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI cap_AddRef( IAppCapability *iface )
{
    struct capability *impl = impl_from_IAppCapability( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI cap_Release( IAppCapability *iface )
{
    struct capability *impl = impl_from_IAppCapability( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    if (!ref)
    {
        WindowsDeleteString( impl->name );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI cap_GetIids( IAppCapability *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI cap_GetRuntimeClassName( IAppCapability *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI cap_GetTrustLevel( IAppCapability *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI cap_get_CapabilityName( IAppCapability *iface, HSTRING *name )
{
    struct capability *impl = impl_from_IAppCapability( iface );

    TRACE( "iface %p, name %p.\n", iface, name );
    return WindowsDuplicateString( impl->name, name );
}

static HRESULT WINAPI cap_get_User( IAppCapability *iface, __x_ABI_CWindows_CSystem_CIUser **user )
{
    FIXME( "iface %p, user %p stub.\n", iface, user );
    return E_NOTIMPL;
}

static HRESULT WINAPI cap_RequestAccessAsync( IAppCapability *iface, IAsyncOperation_AppCapabilityAccessStatus **operation )
{
    FIXME( "iface %p, operation %p stub.\n", iface, operation );
    *operation = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI cap_CheckAccess( IAppCapability *iface, AppCapabilityAccessStatus *result)
{
    FIXME( "iface %p, result %p semi-stub.\n", iface, result );

    *result = AppCapabilityAccessStatus_Allowed;
    return S_OK;
}

static HRESULT WINAPI cap_add_AccessChanged( IAppCapability *iface,
        ITypedEventHandler_AppCapability_AppCapabilityAccessChangedEventArgs *handler, EventRegistrationToken *token)
{
    FIXME( "iface %p, handler %p, token %p stub.\n", iface, handler, token );

    *token = dummy_cookie;
    return S_OK;
}

static HRESULT WINAPI cap_remove_AccessChanged( IAppCapability *iface, EventRegistrationToken cookie )
{
    FIXME( "iface %p, cookie %#I64x stub.\n", iface, cookie.value );
    return S_OK;
}

static const struct IAppCapabilityVtbl cap_vtbl =
{
    cap_QueryInterface,
    cap_AddRef,
    cap_Release,
    /* IInspectable methods */
    cap_GetIids,
    cap_GetRuntimeClassName,
    cap_GetTrustLevel,
    /* IAppCapability methods */
    cap_get_CapabilityName,
    cap_get_User,
    cap_RequestAccessAsync,
    cap_CheckAccess,
    cap_add_AccessChanged,
    cap_remove_AccessChanged,
};

static HRESULT cap_create( HSTRING cap_name, IAppCapability **cap )
{
    struct capability *obj;
    HRESULT hr;

    *cap = NULL;
    if (!(obj = calloc( 1, sizeof(*obj) ))) return E_OUTOFMEMORY;
    if (FAILED(hr = WindowsDuplicateString( cap_name, &obj->name ))) return hr;
    obj->IAppCapability_iface.lpVtbl = &cap_vtbl;
    obj->ref = 1;
    *cap = &obj->IAppCapability_iface;
    return S_OK;
}

DEFINE_IINSPECTABLE( capability_statics, IAppCapabilityStatics, struct capability_statics, IActivationFactory_iface )

struct cap_map_entry
{
    HSTRING name;
    AppCapabilityAccessStatus status;
};

struct cap_map_view
{
    IMapView_HSTRING_AppCapabilityAccessStatus IMapView_iface;
    LONG ref;
    SIZE_T count;
    struct cap_map_entry *entries;
};

static inline struct cap_map_view *cmv_from_iface( IMapView_HSTRING_AppCapabilityAccessStatus *iface )
{
    return CONTAINING_RECORD( iface, struct cap_map_view, IMapView_iface );
}

static HRESULT WINAPI cmv_QueryInterface( IMapView_HSTRING_AppCapabilityAccessStatus *iface, REFIID iid, void **out )
{
    struct cap_map_view *impl = cmv_from_iface( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IMapView_HSTRING_AppCapabilityAccessStatus ))
    {
        *out = &impl->IMapView_iface;
        IMapView_HSTRING_AppCapabilityAccessStatus_AddRef( *out );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI cmv_AddRef( IMapView_HSTRING_AppCapabilityAccessStatus *iface )
{
    return InterlockedIncrement( &cmv_from_iface( iface )->ref );
}

static ULONG WINAPI cmv_Release( IMapView_HSTRING_AppCapabilityAccessStatus *iface )
{
    struct cap_map_view *impl = cmv_from_iface( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        SIZE_T i;
        for (i = 0; i < impl->count; i++) WindowsDeleteString( impl->entries[i].name );
        free( impl->entries );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI cmv_GetIids( IMapView_HSTRING_AppCapabilityAccessStatus *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}

static HRESULT WINAPI cmv_GetRuntimeClassName( IMapView_HSTRING_AppCapabilityAccessStatus *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IMapView`2<String, Windows.Security.Authorization.AppCapabilityAccess.AppCapabilityAccessStatus>", 127, n );
}

static HRESULT WINAPI cmv_GetTrustLevel( IMapView_HSTRING_AppCapabilityAccessStatus *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI cmv_Lookup( IMapView_HSTRING_AppCapabilityAccessStatus *iface, HSTRING key, AppCapabilityAccessStatus *value )
{
    struct cap_map_view *impl = cmv_from_iface( iface );
    SIZE_T i;
    INT32 cmp = 0;
    for (i = 0; i < impl->count; i++)
    {
        if (SUCCEEDED(WindowsCompareStringOrdinal( impl->entries[i].name, key, &cmp )) && cmp == 0)
        {
            if (value) *value = impl->entries[i].status;
            return S_OK;
        }
    }
    if (value) *value = AppCapabilityAccessStatus_Allowed;
    return S_OK;
}

static HRESULT WINAPI cmv_get_Size( IMapView_HSTRING_AppCapabilityAccessStatus *iface, unsigned int *size )
{
    if (size) *size = (unsigned int)cmv_from_iface( iface )->count;
    return S_OK;
}

static HRESULT WINAPI cmv_HasKey( IMapView_HSTRING_AppCapabilityAccessStatus *iface, HSTRING key, boolean *found )
{
    struct cap_map_view *impl = cmv_from_iface( iface );
    SIZE_T i;
    INT32 cmp = 0;
    if (found) *found = FALSE;
    for (i = 0; i < impl->count; i++)
    {
        if (SUCCEEDED(WindowsCompareStringOrdinal( impl->entries[i].name, key, &cmp )) && cmp == 0)
        {
            if (found) *found = TRUE;
            return S_OK;
        }
    }
    return S_OK;
}

static HRESULT WINAPI cmv_Split( IMapView_HSTRING_AppCapabilityAccessStatus *iface,
        IMapView_HSTRING_AppCapabilityAccessStatus **first,
        IMapView_HSTRING_AppCapabilityAccessStatus **second )
{
    if (first) *first = NULL;
    if (second) *second = NULL;
    return S_OK;
}

static const struct IMapView_HSTRING_AppCapabilityAccessStatusVtbl cmv_vtbl =
{
    cmv_QueryInterface, cmv_AddRef, cmv_Release,
    cmv_GetIids, cmv_GetRuntimeClassName, cmv_GetTrustLevel,
    cmv_Lookup, cmv_get_Size, cmv_HasKey, cmv_Split,
};

struct cap_async_op
{
    IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus IAsyncOp_iface;
    IAsyncInfo IAsyncInfo_iface;
    LONG ref;
    IAsyncOperationCompletedHandler_IMapView_HSTRING_AppCapabilityAccessStatus *handler;
    IMapView_HSTRING_AppCapabilityAccessStatus *result;
};

static inline struct cap_async_op *cao_from_op( IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus *iface )
{
    return CONTAINING_RECORD( iface, struct cap_async_op, IAsyncOp_iface );
}
static inline struct cap_async_op *cao_from_info( IAsyncInfo *iface )
{
    return CONTAINING_RECORD( iface, struct cap_async_op, IAsyncInfo_iface );
}

static HRESULT WINAPI cao_QueryInterface( IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus *iface, REFIID iid, void **out )
{
    struct cap_async_op *impl = cao_from_op( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus ))
    {
        *out = &impl->IAsyncOp_iface;
        IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus_AddRef( *out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAsyncInfo ))
    {
        *out = &impl->IAsyncInfo_iface;
        IAsyncInfo_AddRef( *out );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI cao_AddRef( IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus *iface )
{
    return InterlockedIncrement( &cao_from_op( iface )->ref );
}

static ULONG WINAPI cao_Release( IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus *iface )
{
    struct cap_async_op *impl = cao_from_op( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        if (impl->handler) IAsyncOperationCompletedHandler_IMapView_HSTRING_AppCapabilityAccessStatus_Release( impl->handler );
        if (impl->result) IMapView_HSTRING_AppCapabilityAccessStatus_Release( impl->result );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI cao_GetIids( IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}
static HRESULT WINAPI cao_GetRuntimeClassName( IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus *iface, HSTRING *n )
{
    static const WCHAR name[] = L"Windows.Foundation.IAsyncOperation`1<Windows.Foundation.Collections.IMapView`2<String, Windows.Security.Authorization.AppCapabilityAccess.AppCapabilityAccessStatus>>";
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, n );
}
static HRESULT WINAPI cao_GetTrustLevel( IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI cao_put_Completed( IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus *iface,
        IAsyncOperationCompletedHandler_IMapView_HSTRING_AppCapabilityAccessStatus *handler )
{
    struct cap_async_op *impl = cao_from_op( iface );
    IAsyncOperationCompletedHandler_IMapView_HSTRING_AppCapabilityAccessStatus *old;
    if (handler) IAsyncOperationCompletedHandler_IMapView_HSTRING_AppCapabilityAccessStatus_AddRef( handler );
    old = InterlockedExchangePointer( (void **)&impl->handler, handler );
    if (old) IAsyncOperationCompletedHandler_IMapView_HSTRING_AppCapabilityAccessStatus_Release( old );
    if (handler)
        IAsyncOperationCompletedHandler_IMapView_HSTRING_AppCapabilityAccessStatus_Invoke( handler, iface, Completed );
    return S_OK;
}
static HRESULT WINAPI cao_get_Completed( IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus *iface,
        IAsyncOperationCompletedHandler_IMapView_HSTRING_AppCapabilityAccessStatus **handler )
{
    struct cap_async_op *impl = cao_from_op( iface );
    if (!handler) return E_POINTER;
    *handler = impl->handler;
    if (*handler) IAsyncOperationCompletedHandler_IMapView_HSTRING_AppCapabilityAccessStatus_AddRef( *handler );
    return S_OK;
}
static HRESULT WINAPI cao_GetResults( IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus *iface,
        IMapView_HSTRING_AppCapabilityAccessStatus **results )
{
    struct cap_async_op *impl = cao_from_op( iface );
    if (!results) return E_POINTER;
    *results = impl->result;
    if (*results) IMapView_HSTRING_AppCapabilityAccessStatus_AddRef( *results );
    return S_OK;
}

static const struct IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatusVtbl cao_vtbl =
{
    cao_QueryInterface, cao_AddRef, cao_Release,
    cao_GetIids, cao_GetRuntimeClassName, cao_GetTrustLevel,
    cao_put_Completed, cao_get_Completed, cao_GetResults,
};

static HRESULT WINAPI cao_info_QueryInterface( IAsyncInfo *iface, REFIID iid, void **out )
{
    return cao_QueryInterface( &cao_from_info( iface )->IAsyncOp_iface, iid, out );
}
static ULONG WINAPI cao_info_AddRef( IAsyncInfo *iface ) { return cao_AddRef( &cao_from_info( iface )->IAsyncOp_iface ); }
static ULONG WINAPI cao_info_Release( IAsyncInfo *iface ) { return cao_Release( &cao_from_info( iface )->IAsyncOp_iface ); }
static HRESULT WINAPI cao_info_GetIids( IAsyncInfo *iface, ULONG *c, IID **i ) { return cao_GetIids( &cao_from_info( iface )->IAsyncOp_iface, c, i ); }
static HRESULT WINAPI cao_info_GetRuntimeClassName( IAsyncInfo *iface, HSTRING *n ) { return cao_GetRuntimeClassName( &cao_from_info( iface )->IAsyncOp_iface, n ); }
static HRESULT WINAPI cao_info_GetTrustLevel( IAsyncInfo *iface, TrustLevel *l ) { return cao_GetTrustLevel( &cao_from_info( iface )->IAsyncOp_iface, l ); }
static HRESULT WINAPI cao_info_get_Id( IAsyncInfo *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI cao_info_get_Status( IAsyncInfo *iface, AsyncStatus *s ) { if (s) *s = Completed; return S_OK; }
static HRESULT WINAPI cao_info_get_ErrorCode( IAsyncInfo *iface, HRESULT *hr ) { if (hr) *hr = S_OK; return S_OK; }
static HRESULT WINAPI cao_info_Cancel( IAsyncInfo *iface ) { return S_OK; }
static HRESULT WINAPI cao_info_Close( IAsyncInfo *iface ) { return S_OK; }

static const struct IAsyncInfoVtbl cao_info_vtbl =
{
    cao_info_QueryInterface, cao_info_AddRef, cao_info_Release,
    cao_info_GetIids, cao_info_GetRuntimeClassName, cao_info_GetTrustLevel,
    cao_info_get_Id, cao_info_get_Status, cao_info_get_ErrorCode,
    cao_info_Cancel, cao_info_Close,
};

static HRESULT WINAPI capability_statics_RequestAccessForCapabilitiesAsync( IAppCapabilityStatics *iface,
        IIterable_HSTRING *cap_names,
        IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus **operations )
{
    struct cap_map_view *mv;
    struct cap_async_op *op;
    IIterator_HSTRING *iter = NULL;
    boolean has_cur = FALSE;

    TRACE( "iface %p, cap_names %p, operations %p.\n", iface, cap_names, operations );
    if (!operations) return E_POINTER;
    *operations = NULL;

    if (!(mv = calloc( 1, sizeof(*mv) ))) return E_OUTOFMEMORY;
    mv->IMapView_iface.lpVtbl = &cmv_vtbl;
    mv->ref = 1;

    if (cap_names && SUCCEEDED(IIterable_HSTRING_First( cap_names, &iter )) && iter)
    {
        while (SUCCEEDED(IIterator_HSTRING_get_HasCurrent( iter, &has_cur )) && has_cur)
        {
            HSTRING cur = NULL;
            if (SUCCEEDED(IIterator_HSTRING_get_Current( iter, &cur )) && cur)
            {
                struct cap_map_entry *tmp = realloc( mv->entries, (mv->count + 1) * sizeof(*tmp) );
                if (tmp)
                {
                    mv->entries = tmp;
                    mv->entries[mv->count].name = cur;
                    mv->entries[mv->count].status = AppCapabilityAccessStatus_Allowed;
                    mv->count++;
                }
                else
                {
                    WindowsDeleteString( cur );
                }
            }
            if (FAILED(IIterator_HSTRING_MoveNext( iter, &has_cur )) || !has_cur) break;
        }
        IIterator_HSTRING_Release( iter );
    }

    if (!(op = calloc( 1, sizeof(*op) )))
    {
        IMapView_HSTRING_AppCapabilityAccessStatus_Release( &mv->IMapView_iface );
        return E_OUTOFMEMORY;
    }
    op->IAsyncOp_iface.lpVtbl = &cao_vtbl;
    op->IAsyncInfo_iface.lpVtbl = &cao_info_vtbl;
    op->ref = 1;
    op->result = &mv->IMapView_iface;
    *operations = &op->IAsyncOp_iface;
    return S_OK;
}

static HRESULT WINAPI capability_statics_RequestAccessForCapabilitiesForUserAsync( IAppCapabilityStatics *iface,
            __x_ABI_CWindows_CSystem_CIUser *user, IIterable_HSTRING *cap_names,
            IAsyncOperation_IMapView_HSTRING_AppCapabilityAccessStatus **operations )
{
    FIXME( "iface %p, user %p, cap_names %p, operations %p.\n", iface, user, cap_names, operations );
    return E_NOTIMPL;
}

static HRESULT WINAPI capability_statics_Create( IAppCapabilityStatics *iface, HSTRING cap_name, IAppCapability **result )
{
    TRACE( "iface %p, cap_name %s, result %p.\n", iface, debugstr_hstring(cap_name), result );

    return cap_create( cap_name, result );
}

static HRESULT WINAPI capability_statics_CreateWithProcessIdForUser( IAppCapabilityStatics *iface,
        __x_ABI_CWindows_CSystem_CIUser *user, HSTRING cap_name, UINT32 pid, IAppCapability **result )
{
    FIXME( "iface %p, user %p, cap_name %s, pid %#x, result %p.\n", iface, user, debugstr_hstring(cap_name), pid, result );
    return E_NOTIMPL;
}

static const struct IAppCapabilityStaticsVtbl capability_statics_vtbl =
{
    capability_statics_QueryInterface,
    capability_statics_AddRef,
    capability_statics_Release,
    /* IInspectable methods */
    capability_statics_GetIids,
    capability_statics_GetRuntimeClassName,
    capability_statics_GetTrustLevel,
    /* IAppCapabilityStatics methods */
    capability_statics_RequestAccessForCapabilitiesAsync,
    capability_statics_RequestAccessForCapabilitiesForUserAsync,
    capability_statics_Create,
    capability_statics_CreateWithProcessIdForUser,
};

static struct capability_statics capability_statics =
{
    {&factory_vtbl},
    {&capability_statics_vtbl},
    1,
};

IActivationFactory *cap_access_factory = &capability_statics.IActivationFactory_iface;
