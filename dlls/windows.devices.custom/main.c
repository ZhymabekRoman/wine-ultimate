/*
 * Windows.Devices.Custom runtime classes
 *
 * Copyright 2026 Zhymabek Roman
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
#include "private.h"

#define WIDL_using_Windows_Foundation
#include "windows.foundation.h"
#include "roparameterizediid.h"

WINE_DEFAULT_DEBUG_CHANNEL(custom);

/* implemented in dlls/combase/roapi.c, exported by combase; not declared by
 * the generated roparameterizediid.h */
HRESULT WINAPI RoGetParameterizedTypeInstanceIID( UINT32 name_element_count, const WCHAR **name_elements,
                                                  const IRoMetaDataLocator *locator, GUID *iid,
                                                  ROPARAMIIDHANDLE *handle );

/* CoreRT's RCW: failing the {11d3b13a} (IReferenceTracker) query makes the
 * projection glue store the raw pointer as a managed reference and the GC then
 * walks into the Wine vtable (failfast c0000602 at mrt100_app+0x3a445). */
extern HRESULT WINAPI RoapiGetTrackerFace( void *owner, INT32 type, UINT32 count, void **out );

static const GUID IID_IReferenceTracker_custom =
    { 0x11d3b13a, 0x180e, 0x4789, { 0xa8, 0xbe, 0x77, 0x12, 0x88, 0x28, 0x93, 0xe6 } };

static const GUID IID_IAsyncInfo_custom =
    { 0x00000036, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

/* DeviceAccessMode (Windows.Devices.Custom) */
enum { DEVICE_ACCESS_READ = 0, DEVICE_ACCESS_WRITE = 1, DEVICE_ACCESS_READ_WRITE = 2 };
/* DeviceSharingMode */
enum { DEVICE_SHARING_SHARED = 0, DEVICE_SHARING_EXCLUSIVE = 1 };

static HRESULT WINAPI custom_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI custom_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Devices.Custom.CustomDevice";
    return WindowsCreateString( class_name, ARRAY_SIZE( class_name ) - 1, name );
}

static HRESULT WINAPI custom_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

/* IAsyncOperation<T>: born-completed operation object (the device open finishes
 * synchronously inside FromIdAsync).  One face per result kind; the queried
 * parameterized IID is carried per instance. */
enum async_kind
{
    ASYNC_INSPECTABLE,
    ASYNC_UINT32,
    ASYNC_BOOLEAN,
};

struct async_op
{
    const void **vtbl;
    const void **vtbl_async_info;
    LONG ref;
    GUID iid;
    const WCHAR *class_name;
    enum async_kind kind;
    AsyncStatus status;
    HRESULT hr;

    union
    {
        void *inspectable;
        UINT32 u32;
        boolean b;
    } result;
};

static inline struct async_op *async_op_from( void *iface )
{
    return CONTAINING_RECORD( iface, struct async_op, vtbl );
}

static HRESULT WINAPI async_op_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct async_op *impl = async_op_from( iface );

    TRACE( "iface %p, iid %s.\n", iface, debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    *out = NULL;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &impl->iid ))
        *out = &impl->vtbl;
    else if (IsEqualGUID( iid, &IID_IAsyncInfo_custom ))
        *out = &impl->vtbl_async_info;
    else if (IsEqualGUID( iid, &IID_IReferenceTracker_custom ))
        return RoapiGetTrackerFace( impl, 20, 0, out );
    else
        return E_NOINTERFACE;

    InterlockedIncrement( &impl->ref );
    return S_OK;
}

static ULONG WINAPI async_op_AddRef( void *iface )
{
    struct async_op *impl = async_op_from( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI async_op_Release( void *iface )
{
    struct async_op *impl = async_op_from( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        if (impl->kind == ASYNC_INSPECTABLE && impl->result.inspectable)
        {
            IUnknown *unk = (IUnknown *)impl->result.inspectable;
            IUnknown_Release( unk );
        }
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI async_op_put_Completed( void *iface, void *handler )
{
    struct async_op *impl = async_op_from( iface );
    IAsyncActionCompletedHandler *cb = (IAsyncActionCompletedHandler *)handler;
    AsyncStatus status;

    TRACE( "iface %p, handler %p.\n", iface, handler );
    if (!handler) return E_POINTER;

    status = impl->status;
    async_op_AddRef( iface );
    IAsyncActionCompletedHandler_Invoke( cb, (IAsyncAction *)iface, status );
    async_op_Release( iface );
    return S_OK;
}

static HRESULT WINAPI async_op_get_Completed( void *iface, void **handler )
{
    if (!handler) return E_POINTER;
    *handler = NULL;
    return S_OK;
}

static HRESULT WINAPI async_op_GetResults_Inspectable( void *iface, void **results )
{
    struct async_op *impl = async_op_from( iface );

    if (!results) return E_POINTER;
    *results = impl->result.inspectable;
    if (*results)
    {
        IUnknown *unk = (IUnknown *)impl->result.inspectable;
        IUnknown_AddRef( unk );
    }
    return impl->hr;
}

static HRESULT WINAPI async_op_GetResults_UInt32( void *iface, UINT32 *results )
{
    struct async_op *impl = async_op_from( iface );

    if (!results) return E_POINTER;
    *results = impl->result.u32;
    return impl->hr;
}

static HRESULT WINAPI async_op_GetResults_Boolean( void *iface, boolean *results )
{
    struct async_op *impl = async_op_from( iface );

    if (!results) return E_POINTER;
    *results = impl->result.b;
    return impl->hr;
}

/* IAsyncInfo face: Id/Status/ErrorCode/Cancel/Close. */
static HRESULT WINAPI async_info_get_Id( void *iface, UINT32 *id )
{
    if (!id) return E_POINTER;
    *id = 1;
    return S_OK;
}

static HRESULT WINAPI async_info_get_Status( void *iface, AsyncStatus *status )
{
    struct async_op *impl = async_op_from( iface );

    if (!status) return E_POINTER;
    *status = impl->status;
    return S_OK;
}

static HRESULT WINAPI async_info_get_ErrorCode( void *iface, HRESULT *code )
{
    struct async_op *impl = async_op_from( iface );

    if (!code) return E_POINTER;
    *code = impl->hr;
    return S_OK;
}

static HRESULT WINAPI async_info_Cancel( void *iface )
{
    return S_OK;
}

static HRESULT WINAPI async_info_Close( void *iface )
{
    return S_OK;
}

static const void *async_op_vtbl_inspectable[] =
{
    async_op_QueryInterface,
    async_op_AddRef,
    async_op_Release,
    custom_GetIids,
    custom_GetRuntimeClassName,
    custom_GetTrustLevel,
    async_op_put_Completed,
    async_op_get_Completed,
    async_op_GetResults_Inspectable, /* 8 — IAsyncOperation<T>::GetResults */
};

static const void *async_op_vtbl_uint32[] =
{
    async_op_QueryInterface,
    async_op_AddRef,
    async_op_Release,
    custom_GetIids,
    custom_GetRuntimeClassName,
    custom_GetTrustLevel,
    async_op_put_Completed,
    async_op_get_Completed,
    async_op_GetResults_UInt32,
};

static const void *async_op_vtbl_boolean[] =
{
    async_op_QueryInterface,
    async_op_AddRef,
    async_op_Release,
    custom_GetIids,
    custom_GetRuntimeClassName,
    custom_GetTrustLevel,
    async_op_put_Completed,
    async_op_get_Completed,
    async_op_GetResults_Boolean,
};

static const void *async_info_vtbl[] =
{
    async_op_QueryInterface,
    async_op_AddRef,
    async_op_Release,
    custom_GetIids,
    custom_GetRuntimeClassName,
    custom_GetTrustLevel,
    async_info_get_Id,      /* 6 — IAsyncInfo::Id */
    async_info_get_Status,  /* 7 */
    async_info_get_ErrorCode,
    async_info_Cancel,
    async_info_Close,
};

static HRESULT async_op_create( const GUID *iid, const WCHAR *class_name, enum async_kind kind,
                                HRESULT hr, void *result, void **out )
{
    struct async_op *impl;

    if (!out) return E_POINTER;
    *out = NULL;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;

    switch (kind)
    {
    case ASYNC_UINT32:
        impl->vtbl = async_op_vtbl_uint32;
        impl->result.u32 = (UINT32)(uintptr_t)result;
        break;
    case ASYNC_BOOLEAN:
        impl->vtbl = async_op_vtbl_boolean;
        impl->result.b = (boolean)(uintptr_t)result;
        break;
    default:
        impl->vtbl = async_op_vtbl_inspectable;
        impl->result.inspectable = result;
        break;
    }
    impl->vtbl_async_info = async_info_vtbl;
    impl->ref = 1;
    impl->iid = *iid;
    impl->class_name = class_name;
    impl->kind = kind;
    impl->hr = hr;
    impl->status = SUCCEEDED( hr ) ? Completed : Error;

    *out = &impl->vtbl;
    return S_OK;
}

/* Windows.Foundation.IAsyncOperation<UINT32> instance IID, computed through
 * combase's parameterized-IID algorithm (wrt_pinterface namespace + UTF-8
 * signature), so no instance GUID is hardcoded. */
static HRESULT async_operation_uint32_iid( GUID *iid )
{
    static const WCHAR *elems[] = { L"Windows.Foundation.IAsyncOperation`1", L"u4" };
    ROPARAMIIDHANDLE handle = NULL;
    HRESULT hr;

    hr = RoGetParameterizedTypeInstanceIID( 2, elems, NULL, iid, &handle );
    if (SUCCEEDED( hr ))
        TRACE( "IAsyncOperation<UINT32> -> %s\n", debugstr_guid( iid ) );
    return hr;
}

/* Same for Windows.Foundation.IAsyncOperation<boolean>. */
static HRESULT async_operation_boolean_iid( GUID *iid )
{
    static const WCHAR *elems[] = { L"Windows.Foundation.IAsyncOperation`1", L"b1" };
    ROPARAMIIDHANDLE handle = NULL;
    HRESULT hr;

    hr = RoGetParameterizedTypeInstanceIID( 2, elems, NULL, iid, &handle );
    if (SUCCEEDED( hr ))
        TRACE( "IAsyncOperation<boolean> -> %s\n", debugstr_guid( iid ) );
    return hr;
}

/* ICustomDevice instance: the handle opened by CustomDevice.FromIdAsync. */
struct custom_device
{
    const void **vtbl;
    LONG ref;
    HANDLE handle;
};

static inline struct custom_device *device_from( void *iface )
{
    return CONTAINING_RECORD( iface, struct custom_device, vtbl );
}

static HRESULT WINAPI device_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct custom_device *impl = device_from( iface );

    TRACE( "iface %p, iid %s.\n", iface, debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    *out = NULL;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_ICustomDevice ))
        *out = &impl->vtbl;
    else if (IsEqualGUID( iid, &IID_IReferenceTracker_custom ))
        return RoapiGetTrackerFace( impl, 20, 0, out );
    else
        return E_NOINTERFACE;

    InterlockedIncrement( &impl->ref );
    return S_OK;
}

static ULONG WINAPI device_AddRef( void *iface )
{
    struct custom_device *impl = device_from( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI device_Release( void *iface )
{
    struct custom_device *impl = device_from( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        if (impl->handle && impl->handle != INVALID_HANDLE_VALUE) CloseHandle( impl->handle );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI device_get_InputStream( void *iface, void **value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    if (!value) return E_POINTER;
    *value = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI device_get_OutputStream( void *iface, void **value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    if (!value) return E_POINTER;
    *value = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI device_SendIOControlAsync( void *iface, void *io_control_code,
                                                 void *input_buffer, void *output_buffer,
                                                 void **operation )
{
    GUID iid;
    HRESULT hr;

    FIXME( "iface %p, code %p stub!\n", iface, io_control_code );
    if (!operation) return E_POINTER;
    *operation = NULL;

    if (FAILED( (hr = async_operation_uint32_iid( &iid )) )) return hr;
    /* E_NOTIMPL as the operation error: the I/O surface behind the buffer
     * objects is not reachable generically yet. */
    return async_op_create( &iid, L"Windows.Foundation.IAsyncOperation`1<Windows.Foundation.UInt32>",
                            ASYNC_UINT32, E_NOTIMPL, (void *)(uintptr_t)0, operation );
}

static HRESULT WINAPI device_TrySendIOControlAsync( void *iface, void *io_control_code,
                                                    void *input_buffer, void *output_buffer,
                                                    void **operation )
{
    GUID iid;
    HRESULT hr;

    FIXME( "iface %p, code %p stub!\n", iface, io_control_code );
    if (!operation) return E_POINTER;
    *operation = NULL;

    if (FAILED( (hr = async_operation_boolean_iid( &iid )) )) return hr;
    return async_op_create( &iid, L"Windows.Foundation.IAsyncOperation`1<Windows.Foundation.Boolean>",
                            ASYNC_BOOLEAN, S_OK, (void *)(uintptr_t)0, operation );
}

static const void *device_vtbl[] =
{
    device_QueryInterface,
    device_AddRef,
    device_Release,
    custom_GetIids,
    custom_GetRuntimeClassName,
    custom_GetTrustLevel,
    device_get_InputStream,        /* 6 — ICustomDevice::InputStream */
    device_get_OutputStream,
    device_SendIOControlAsync,
    device_TrySendIOControlAsync,
};

static HRESULT create_device( HANDLE handle, void **out )
{
    struct custom_device *impl;

    if (!out) return E_POINTER;
    *out = NULL;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl = device_vtbl;
    impl->ref = 1;
    impl->handle = handle;
    *out = &impl->vtbl;
    return S_OK;
}

/* GetRuntimeClassName overload for IOControlCode instances. */
static HRESULT WINAPI custom_GetRuntimeClassName_io( void *iface, HSTRING *name );

/* ICustomDeviceStatics (the activation factory face of CustomDevice). */
struct custom_statics
{
    const void **vtbl_factory;
    const void **vtbl_statics;
};
static struct custom_statics custom_statics_obj;

static HRESULT WINAPI statics_QueryInterface( void *iface, REFIID iid, void **out )
{
    TRACE( "iface %p, iid %s.\n", iface, debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    *out = NULL;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
        *out = &custom_statics_obj.vtbl_factory;
    else if (IsEqualGUID( iid, &IID_ICustomDeviceStatics ))
        *out = &custom_statics_obj.vtbl_statics;
    else if (IsEqualGUID( iid, &IID_IReferenceTracker_custom ))
        return RoapiGetTrackerFace( iface, 20, 0, out );
    else
        return E_NOINTERFACE;

    return S_OK;
}

static ULONG WINAPI statics_AddRef( void *iface ) { return 2; }
static ULONG WINAPI statics_Release( void *iface ) { return 1; }

static HRESULT WINAPI factory_ActivateInstance( void *iface, IInspectable **instance )
{
    TRACE( "iface %p, instance %p.\n", iface, instance );
    if (!instance) return E_POINTER;
    *instance = NULL;
    /* CustomDevice has no default activation; Windows answers E_NOTIMPL. */
    return E_NOTIMPL;
}

static HRESULT WINAPI statics_GetDeviceSelector( void *iface, GUID class_guid, HSTRING *value )
{
    WCHAR selector[128];

    TRACE( "iface %p, class_guid %s.\n", iface, debugstr_guid( &class_guid ) );
    if (!value) return E_POINTER;
    *value = NULL;

    StringFromGUID2( &class_guid, selector, 64 );
    {
        WCHAR buf[128];
        swprintf( buf, ARRAY_SIZE( buf ), L"System.Devices.InterfaceClassGuid:=\"%s\"", selector );
        return WindowsCreateString( buf, wcslen( buf ), value );
    }
}

static HRESULT WINAPI statics_FromIdAsync( void *iface, HSTRING device_id, UINT32 desired_access,
                                           UINT32 sharing_mode, void **operation )
{
    const WCHAR *id = WindowsGetStringRawBuffer( device_id, NULL );
    DWORD access = 0, share = 0, err;
    HANDLE handle;
    void *device = NULL;
    HRESULT hr;

    TRACE( "iface %p, device_id %s, access %u, sharing %u.\n", iface, debugstr_hstring( device_id ),
           desired_access, sharing_mode );

    if (!operation) return E_POINTER;
    *operation = NULL;

    if (desired_access == DEVICE_ACCESS_READ) access = GENERIC_READ;
    else if (desired_access == DEVICE_ACCESS_WRITE) access = GENERIC_WRITE;
    else access = GENERIC_READ | GENERIC_WRITE;
    if (sharing_mode == DEVICE_SHARING_EXCLUSIVE) share = 0;
    else share = FILE_SHARE_READ | FILE_SHARE_WRITE;

    handle = CreateFileW( id, access, share, NULL, OPEN_EXISTING, 0, NULL );
    if (handle == INVALID_HANDLE_VALUE)
    {
        err = GetLastError();
        WARN( "failed to open %s: %lu\n", debugstr_w( id ), err );
        hr = HRESULT_FROM_WIN32( err );
        return async_op_create( &PIID_IAsyncOperation_CustomDevice,
                                L"Windows.Foundation.IAsyncOperation`1<Windows.Devices.Custom.CustomDevice>",
                                ASYNC_INSPECTABLE, hr, NULL, operation );
    }

    hr = create_device( handle, &device );
    if (FAILED( hr ))
    {
        CloseHandle( handle );
        return hr;
    }
    return async_op_create( &PIID_IAsyncOperation_CustomDevice,
                            L"Windows.Foundation.IAsyncOperation`1<Windows.Devices.Custom.CustomDevice>",
                            ASYNC_INSPECTABLE, S_OK, device, operation );
}

static const void *custom_factory_vtbl[] =
{
    statics_QueryInterface,
    statics_AddRef,
    statics_Release,
    custom_GetIids,
    custom_GetRuntimeClassName,
    custom_GetTrustLevel,
    factory_ActivateInstance,
};

static const void *custom_statics_vtbl[] =
{
    statics_QueryInterface,
    statics_AddRef,
    statics_Release,
    custom_GetIids,
    custom_GetRuntimeClassName,
    custom_GetTrustLevel,
    statics_GetDeviceSelector,  /* 6 — ICustomDeviceStatics::GetDeviceSelector */
    statics_FromIdAsync,
};

/* IIOControlCode instance. */
struct io_control_code
{
    const void **vtbl;
    LONG ref;
    UINT16 device_type;
    UINT16 function;
    UINT32 access_mode;
    UINT32 buffering_method;
};

static inline struct io_control_code *ioc_from( void *iface )
{
    return CONTAINING_RECORD( iface, struct io_control_code, vtbl );
}

static HRESULT WINAPI ioc_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct io_control_code *impl = ioc_from( iface );

    TRACE( "iface %p, iid %s.\n", iface, debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    *out = NULL;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IIOControlCode ))
        *out = &impl->vtbl;
    else if (IsEqualGUID( iid, &IID_IReferenceTracker_custom ))
        return RoapiGetTrackerFace( impl, 20, 0, out );
    else
        return E_NOINTERFACE;

    InterlockedIncrement( &impl->ref );
    return S_OK;
}

static ULONG WINAPI ioc_AddRef( void *iface )
{
    struct io_control_code *impl = ioc_from( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI ioc_Release( void *iface )
{
    struct io_control_code *impl = ioc_from( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI ioc_get_AccessMode( void *iface, UINT32 *value )
{
    struct io_control_code *impl = ioc_from( iface );
    if (!value) return E_POINTER;
    *value = impl->access_mode;
    return S_OK;
}

static HRESULT WINAPI ioc_get_BufferingMethod( void *iface, UINT32 *value )
{
    struct io_control_code *impl = ioc_from( iface );
    if (!value) return E_POINTER;
    *value = impl->buffering_method;
    return S_OK;
}

static HRESULT WINAPI ioc_get_Function( void *iface, UINT16 *value )
{
    struct io_control_code *impl = ioc_from( iface );
    if (!value) return E_POINTER;
    *value = impl->function;
    return S_OK;
}

static HRESULT WINAPI ioc_get_DeviceType( void *iface, UINT16 *value )
{
    struct io_control_code *impl = ioc_from( iface );
    if (!value) return E_POINTER;
    *value = impl->device_type;
    return S_OK;
}

static HRESULT WINAPI ioc_get_ControlCode( void *iface, UINT32 *value )
{
    struct io_control_code *impl = ioc_from( iface );
    if (!value) return E_POINTER;
    /* The WinRT control code packs device type, function and access: the
     * DeviceIoControl command value. */
    *value = ((UINT32)impl->device_type << 16) | impl->function;
    return S_OK;
}

static const void *ioc_vtbl[] =
{
    ioc_QueryInterface,
    ioc_AddRef,
    ioc_Release,
    custom_GetIids,
    custom_GetRuntimeClassName_io,
    custom_GetTrustLevel,
    ioc_get_AccessMode,       /* 6 — IIOControlCode::AccessMode */
    ioc_get_BufferingMethod,
    ioc_get_Function,
    ioc_get_DeviceType,
    ioc_get_ControlCode,
};

static HRESULT WINAPI custom_GetRuntimeClassName_io( void *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Devices.Custom.IOControlCode";
    return WindowsCreateString( class_name, ARRAY_SIZE( class_name ) - 1, name );
}

static HRESULT ioc_create( UINT16 device_type, UINT16 function, UINT32 access_mode,
                           UINT32 buffering_method, void **out )
{
    struct io_control_code *impl;

    if (!out) return E_POINTER;
    *out = NULL;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl = ioc_vtbl;
    impl->ref = 1;
    impl->device_type = device_type;
    impl->function = function;
    impl->access_mode = access_mode;
    impl->buffering_method = buffering_method;
    *out = &impl->vtbl;
    return S_OK;
}

/* IOControlCode activation factory (IIOControlCodeFactory). */
struct ioc_statics
{
    const void **vtbl_factory;
    const void **vtbl_factory_iface;
};
static struct ioc_statics ioc_statics_obj;

static HRESULT WINAPI ioc_statics_QueryInterface( void *iface, REFIID iid, void **out )
{
    TRACE( "iface %p, iid %s.\n", iface, debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    *out = NULL;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
        *out = &ioc_statics_obj.vtbl_factory;
    else if (IsEqualGUID( iid, &IID_IIOControlCodeFactory ))
        *out = &ioc_statics_obj.vtbl_factory_iface;
    else if (IsEqualGUID( iid, &IID_IReferenceTracker_custom ))
        return RoapiGetTrackerFace( iface, 20, 0, out );
    else
        return E_NOINTERFACE;

    return S_OK;
}

static ULONG WINAPI ioc_statics_AddRef( void *iface ) { return 2; }
static ULONG WINAPI ioc_statics_Release( void *iface ) { return 1; }

static HRESULT WINAPI ioc_factory_ActivateInstance( void *iface, IInspectable **instance )
{
    TRACE( "iface %p, instance %p.\n", iface, instance );
    if (!instance) return E_POINTER;
    *instance = NULL;
    return ioc_create( 0, 0, 0, 0, (void **)instance );
}

static HRESULT WINAPI ioc_factory_CreateIOControlCode( void *iface, UINT16 device_type, UINT16 function,
                                                       UINT32 access_mode, UINT32 buffering_method,
                                                       void **instance )
{
    TRACE( "iface %p, type %u, function %u, access %u, buffering %u.\n", iface, device_type,
           function, access_mode, buffering_method );
    if (!instance) return E_POINTER;
    return ioc_create( device_type, function, access_mode, buffering_method, instance );
}

static const void *ioc_factory_vtbl[] =
{
    ioc_statics_QueryInterface,
    ioc_statics_AddRef,
    ioc_statics_Release,
    custom_GetIids,
    custom_GetRuntimeClassName_io,
    custom_GetTrustLevel,
    ioc_factory_ActivateInstance,
};

static const void *ioc_factory_iface_vtbl[] =
{
    ioc_statics_QueryInterface,
    ioc_statics_AddRef,
    ioc_statics_Release,
    custom_GetIids,
    custom_GetRuntimeClassName_io,
    custom_GetTrustLevel,
    ioc_factory_CreateIOControlCode, /* 6 — IIOControlCodeFactory::CreateIOControlCode */
};

/* KnownDeviceTypes statics (IKnownDeviceTypesStatics). */
struct known_statics
{
    const void **vtbl_factory;
    const void **vtbl_statics;
};
static struct known_statics known_statics_obj;

static HRESULT WINAPI known_statics_QueryInterface( void *iface, REFIID iid, void **out )
{
    TRACE( "iface %p, iid %s.\n", iface, debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    *out = NULL;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
        *out = &known_statics_obj.vtbl_factory;
    else if (IsEqualGUID( iid, &IID_IKnownDeviceTypesStatics ))
        *out = &known_statics_obj.vtbl_statics;
    else if (IsEqualGUID( iid, &IID_IReferenceTracker_custom ))
        return RoapiGetTrackerFace( iface, 20, 0, out );
    else
        return E_NOINTERFACE;

    return S_OK;
}

static ULONG WINAPI known_statics_AddRef( void *iface ) { return 2; }
static ULONG WINAPI known_statics_Release( void *iface ) { return 1; }

static HRESULT WINAPI known_statics_get_Unknown( void *iface, UINT16 *value )
{
    if (!value) return E_POINTER;
    *value = 0;
    return S_OK;
}

static const void *known_factory_vtbl[] =
{
    known_statics_QueryInterface,
    known_statics_AddRef,
    known_statics_Release,
    custom_GetIids,
    custom_GetRuntimeClassName,
    custom_GetTrustLevel,
    factory_ActivateInstance,
};

static const void *known_statics_vtbl[] =
{
    known_statics_QueryInterface,
    known_statics_AddRef,
    known_statics_Release,
    custom_GetIids,
    custom_GetRuntimeClassName,
    custom_GetTrustLevel,
    known_statics_get_Unknown, /* 6 — IKnownDeviceTypesStatics::Unknown */
};

static struct custom_statics custom_statics_obj =
{
    custom_factory_vtbl,
    custom_statics_vtbl,
};

static struct ioc_statics ioc_statics_obj =
{
    ioc_factory_vtbl,
    ioc_factory_iface_vtbl,
};

static struct known_statics known_statics_obj =
{
    known_factory_vtbl,
    known_statics_vtbl,
};

HRESULT WINAPI DllGetActivationFactory( HSTRING classid, IActivationFactory **factory )
{
    const WCHAR *name = WindowsGetStringRawBuffer( classid, NULL );

    TRACE( "classid %s, factory %p.\n", debugstr_hstring( classid ), factory );

    if (!factory) return E_POINTER;
    *factory = NULL;

    if (!wcscmp( name, L"Windows.Devices.Custom.CustomDevice" ))
        statics_QueryInterface( &custom_statics_obj.vtbl_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( name, L"Windows.Devices.Custom.IOControlCode" ))
        ioc_statics_QueryInterface( &ioc_statics_obj.vtbl_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( name, L"Windows.Devices.Custom.KnownDeviceTypes" ))
        known_statics_QueryInterface( &known_statics_obj.vtbl_factory, &IID_IActivationFactory, (void **)factory );

    if (*factory) return S_OK;
    return E_NOINTERFACE;
}

HRESULT WINAPI DllCanUnloadNow( void )
{
    return S_FALSE;
}

HRESULT WINAPI DllGetClassObject( REFCLSID clsid, REFIID riid, void **out )
{
    FIXME( "clsid %s, riid %s, out %p stub!\n", debugstr_guid( clsid ), debugstr_guid( riid ), out );
    return CLASS_E_CLASSNOTAVAILABLE;
}
