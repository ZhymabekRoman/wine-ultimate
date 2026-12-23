/* BluetoothDevice, BluetoothLEDevice Implementation
 *
 * Copyright 2025 Vibhav Pant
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
#include "roapi.h"
#include "setupapi.h"
#include "initguid.h"
#include "devpkey.h"
#include "bthledef.h"
#include "ddk/bthguid.h"
#include "bluetoothleapis.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL( bluetooth );

static const struct winrt_type bluetoothdevice_statics_type;

struct bluetoothdevice_statics
{
    IActivationFactory IActivationFactory_iface;
    IBluetoothDeviceStatics IBluetoothDeviceStatics_iface;
    struct winrt_obj core;
};

static inline struct bluetoothdevice_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct bluetoothdevice_statics, IActivationFactory_iface );
}

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct bluetoothdevice_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "(%p, %s, %p)\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct bluetoothdevice_statics *impl = impl_from_IActivationFactory( iface );
    TRACE( "(%p)\n", iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct bluetoothdevice_statics *impl = impl_from_IActivationFactory( iface );
    TRACE( "(%p)\n", iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &bluetoothdevice_statics_type, iid_count, iids );
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.Devices.Bluetooth.BluetoothDevice";

    return WindowsCreateString( name, ARRAY_SIZE( name ) - 1, class_name );
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "(%p, %p): stub!\n", iface, instance );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl factory_vtbl =
{
    factory_QueryInterface,
    factory_AddRef,
    factory_Release,
    /* IInspectable */
    factory_GetIids,
    factory_GetRuntimeClassName,
    factory_GetTrustLevel,
    /* IActivationFactory */
    factory_ActivateInstance
};

static inline struct bluetoothdevice_statics *impl_from_IBluetoothDeviceStatics( IBluetoothDeviceStatics *iface )
{
    return CONTAINING_RECORD( iface, struct bluetoothdevice_statics, IBluetoothDeviceStatics_iface );
}

static HRESULT WINAPI bluetoothdevice_statics_QueryInterface( IBluetoothDeviceStatics *iface, REFIID iid, void **out )
{
    struct bluetoothdevice_statics *impl = impl_from_IBluetoothDeviceStatics( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI bluetoothdevice_statics_AddRef( IBluetoothDeviceStatics *iface )
{
    struct bluetoothdevice_statics *impl = impl_from_IBluetoothDeviceStatics( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI bluetoothdevice_statics_Release( IBluetoothDeviceStatics *iface )
{
    struct bluetoothdevice_statics *impl = impl_from_IBluetoothDeviceStatics( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI bluetoothdevice_statics_GetIids( IBluetoothDeviceStatics *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &bluetoothdevice_statics_type, iid_count, iids );
}

static HRESULT WINAPI bluetoothdevice_statics_GetRuntimeClassName( IBluetoothDeviceStatics *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.Devices.Bluetooth.BluetoothDevice";

    return WindowsCreateString( name, ARRAY_SIZE( name ) - 1, class_name );
}

static HRESULT WINAPI bluetoothdevice_statics_GetTrustLevel( IBluetoothDeviceStatics *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI bluetoothdevice_statics_FromIdAsync( IBluetoothDeviceStatics *iface, HSTRING id, IAsyncOperation_BluetoothDevice **async_op )
{
    FIXME( "(%p, %s, %p): stub!\n", iface, debugstr_hstring( id ), async_op );
    return E_NOTIMPL;
}

static HRESULT WINAPI bluetoothdevice_statics_FromHostNameAsync( IBluetoothDeviceStatics *iface, IHostName *name, IAsyncOperation_BluetoothDevice **async_op )
{
    FIXME( "(%p, %p, %p): stub!\n", iface, name, async_op );
    return E_NOTIMPL;
}

static HRESULT WINAPI bluetoothdevice_statics_FromBluetoothAddressAsync( IBluetoothDeviceStatics *iface,
                                                                         UINT64 address,
                                                                         IAsyncOperation_BluetoothDevice **async_op )
{
    FIXME( "(%p, %#I64x, %p): stub!\n", iface, address, async_op );
    return E_NOTIMPL;
}

static HRESULT WINAPI bluetoothdevice_statics_GetDeviceSelector( IBluetoothDeviceStatics *iface, HSTRING *value )
{
    FIXME( "(%p, %p): stub!\n", iface, value );
    *value = NULL;
    return E_NOTIMPL;
}

static const IBluetoothDeviceStaticsVtbl bluetoothdevice_statics_vtbl =
{
    bluetoothdevice_statics_QueryInterface,
    bluetoothdevice_statics_AddRef,
    bluetoothdevice_statics_Release,
    /* IInspectable */
    bluetoothdevice_statics_GetIids,
    bluetoothdevice_statics_GetRuntimeClassName,
    bluetoothdevice_statics_GetTrustLevel,
    /* IBluetoothDeviceStatics */
    bluetoothdevice_statics_FromIdAsync,
    bluetoothdevice_statics_FromHostNameAsync,
    bluetoothdevice_statics_FromBluetoothAddressAsync,
    bluetoothdevice_statics_GetDeviceSelector,
};

static const struct winrt_type ble_device_type;

struct ble_device
{
    IBluetoothLEDevice IBluetoothLEDevice_iface;
    IBluetoothLEDevice3 IBluetoothLEDevice3_iface;
    HSTRING id;
    UINT64 addr;
    HANDLE device;
    struct winrt_obj core;
};

static void WINAPI ble_device_destroy( struct winrt_obj *obj )
{
    struct ble_device *impl = CONTAINING_RECORD( obj, struct ble_device, core );

    WindowsDeleteString( impl->id );
    CloseHandle( impl->device );
    free( impl );
}

static inline struct ble_device *impl_from_IBluetoothLEDevice( IBluetoothLEDevice *iface )
{
    return CONTAINING_RECORD( iface, struct ble_device, IBluetoothLEDevice_iface );
}

static HRESULT WINAPI ble_device_QueryInterface( IBluetoothLEDevice *iface, REFIID iid, void **out )
{
    struct ble_device *impl = impl_from_IBluetoothLEDevice( iface );

    TRACE( "(%p, %s, %p)\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI ble_device_AddRef( IBluetoothLEDevice *iface )
{
     struct ble_device *impl = impl_from_IBluetoothLEDevice( iface );
     TRACE( "(%p)\n", iface );
     return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI ble_device_Release( IBluetoothLEDevice *iface )
{
    struct ble_device *impl = impl_from_IBluetoothLEDevice( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "(%p)\n", iface );
    return ref;
}

static HRESULT WINAPI ble_device_GetIids( IBluetoothLEDevice *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &ble_device_type, iid_count, iids );
}

static HRESULT WINAPI ble_device_GetRuntimeClassName( IBluetoothLEDevice *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.Devices.Bluetooth.BluetoothLEDevice";

    return WindowsCreateString( name, ARRAY_SIZE( name ) - 1, class_name );
}

static HRESULT WINAPI ble_device_GetTrustLevel( IBluetoothLEDevice *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI ble_device_get_DeviceId( IBluetoothLEDevice *iface, HSTRING *value )
{
    struct ble_device *impl = impl_from_IBluetoothLEDevice( iface );
    TRACE( "(%p, %p)\n", iface, value );
    return WindowsDuplicateString( impl->id, value );
}

static HRESULT WINAPI ble_device_get_Name( IBluetoothLEDevice *iface, HSTRING *value )
{
    FIXME( "(%p, %p): stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI ble_device_get_GattServices( IBluetoothLEDevice *iface, IVectorView_GattDeviceService **services )
{
    static const struct vector_iids iids = {
        .vector = &IID_IVector_IInspectable,
        .view = &IID_IVectorView_GattDeviceService,
        .iterable = &IID_IIterable_GattDeviceService,
        .iterator = &IID_IIterator_GattDeviceService,
    };
    struct ble_device *impl = impl_from_IBluetoothLEDevice( iface );
    BTH_LE_GATT_SERVICE *buf = NULL;
    IVector_IInspectable *vector;
    USHORT actual = 0, i;
    HRESULT hr;

    TRACE( "(%p, %p)\n", iface, services );

    *services = NULL;
    if (FAILED(hr = vector_create( &iids, (void **)&vector ))) return hr;
    hr = BluetoothGATTGetServices( impl->device, 0, NULL, &actual, 0 );
    if (SUCCEEDED( hr ) || hr != HRESULT_FROM_WIN32( ERROR_MORE_DATA )) goto done;

    for (;;)
    {
        UINT32 size = actual;
        void *tmp;

        if (!(tmp = realloc( buf, sizeof( *buf ) * size )))
        {
            hr = E_OUTOFMEMORY;
            goto done;
        }
        buf = tmp;
        if (SUCCEEDED(hr = BluetoothGATTGetServices( impl->device, size, buf, &actual, 0 ))) break;
        if (hr != HRESULT_FROM_WIN32( ERROR_INVALID_USER_BUFFER )) goto done;
    }
    for (i = 0; i < actual; i++)
    {
        IGattDeviceService *service;

        if (FAILED(hr = gatt_service_create( &buf[i], impl->device, &service ))) goto done;
        hr = IVector_IInspectable_Append( vector, (IInspectable *)service );
        IGattDeviceService_Release( service );
        if (FAILED( hr )) goto done;
    }
done:
    free( buf );
    if (FAILED( hr ))
    {
        IVector_IInspectable_Release( vector );
        return hr;
    }
    hr = IVector_IInspectable_GetView( vector, (IVectorView_IInspectable **)services );
    IVector_IInspectable_Release( vector );
    return hr;
}

static HRESULT WINAPI ble_device_get_ConnectionStatus( IBluetoothLEDevice *iface, BluetoothConnectionStatus *value )
{
    FIXME( "(%p, %p): stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI ble_device_get_BluetoothAddress( IBluetoothLEDevice *iface, UINT64 *value )
{
    struct ble_device *impl = impl_from_IBluetoothLEDevice( iface );
    TRACE( "(%p, %p)\n", iface, value );
    *value = impl->addr;
    return S_OK;
}

static HRESULT WINAPI ble_device_GetGattService( IBluetoothLEDevice *iface, GUID uuid, IGattDeviceService **service )
{
    FIXME( "(%p, %s, %p): stub!\n", iface, debugstr_guid( &uuid ), service );
    return E_NOTIMPL;
}

static HRESULT WINAPI ble_device_add_NameChanged( IBluetoothLEDevice *iface, ITypedEventHandler_BluetoothLEDevice_IInspectable *handler,
                                                  EventRegistrationToken *token )
{
    FIXME( "(%p, %p, %p): stub!\n", iface, handler, token );
    return E_NOTIMPL;
}

static HRESULT WINAPI ble_device_remove_NameChanged( IBluetoothLEDevice *iface, EventRegistrationToken token )
{
    FIXME( "(%p, %I64d): stub!\n", iface, token.value );
    return E_NOTIMPL;
}

static HRESULT WINAPI ble_device_add_GattServicesChanged( IBluetoothLEDevice *iface, ITypedEventHandler_BluetoothLEDevice_IInspectable *handler,
                                                          EventRegistrationToken *token )
{
    FIXME( "(%p, %p, %p): stub!\n", iface, handler, token );
    return E_NOTIMPL;
}

static HRESULT WINAPI ble_device_remove_GattServicesChanged( IBluetoothLEDevice *iface, EventRegistrationToken token )
{
    FIXME( "(%p, %I64d): stub!\n", iface, token.value );
    return E_NOTIMPL;
}

static HRESULT WINAPI ble_device_add_ConnectionStatusChanged( IBluetoothLEDevice *iface, ITypedEventHandler_BluetoothLEDevice_IInspectable *handler,
                                                              EventRegistrationToken *token )
{
    FIXME( "(%p, %p, %p): stub!\n", iface, handler, token );
    return E_NOTIMPL;
}

static HRESULT WINAPI ble_device_remove_ConnectionStatusChanged( IBluetoothLEDevice *iface, EventRegistrationToken token )
{
    FIXME( "(%p, %I64d): stub!\n", iface, token.value );
    return E_NOTIMPL;
}

static const IBluetoothLEDeviceVtbl ble_device_vtbl = {
    /* IUnknown */
    ble_device_QueryInterface,
    ble_device_AddRef,
    ble_device_Release,
    /* IInspectable */
    ble_device_GetIids,
    ble_device_GetRuntimeClassName,
    ble_device_GetTrustLevel,
    /* IBluetoothLEDevice */
    ble_device_get_DeviceId,
    ble_device_get_Name,
    ble_device_get_GattServices,
    ble_device_get_ConnectionStatus,
    ble_device_get_BluetoothAddress,
    ble_device_GetGattService,
    ble_device_add_NameChanged,
    ble_device_remove_NameChanged,
    ble_device_add_GattServicesChanged,
    ble_device_remove_GattServicesChanged,
    ble_device_add_ConnectionStatusChanged,
    ble_device_remove_ConnectionStatusChanged,
};

static const struct winrt_flat_face_entry ble_device_faces[] =
{
    { &IID_IBluetoothLEDevice, offsetof( struct ble_device, IBluetoothLEDevice_iface ) },
    { &IID_IBluetoothLEDevice3, offsetof( struct ble_device, IBluetoothLEDevice3_iface ) },
};
static const struct winrt_type ble_device_type =
{
    "Windows.Devices.Bluetooth.BluetoothLEDevice",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, ble_device_destroy, NULL, 0,
    ble_device_faces, ARRAY_SIZE( ble_device_faces ),
};

static inline struct ble_device *impl_from_IBluetoothLEDevice3( IBluetoothLEDevice3 *iface )
{
    return CONTAINING_RECORD( iface, struct ble_device, IBluetoothLEDevice3_iface );
}

static HRESULT WINAPI bluetoothledevice3_QueryInterface( IBluetoothLEDevice3 *iface, REFIID iid, void **out )
{
    struct ble_device *impl = impl_from_IBluetoothLEDevice3( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI bluetoothledevice3_AddRef( IBluetoothLEDevice3 *iface )
{
    struct ble_device *impl = impl_from_IBluetoothLEDevice3( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI bluetoothledevice3_Release( IBluetoothLEDevice3 *iface )
{
    struct ble_device *impl = impl_from_IBluetoothLEDevice3( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI bluetoothledevice3_GetIids( IBluetoothLEDevice3 *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &ble_device_type, iid_count, iids );
}

static HRESULT WINAPI bluetoothledevice3_GetRuntimeClassName( IBluetoothLEDevice3 *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.Devices.Bluetooth.BluetoothLEDevice";

    return WindowsCreateString( name, ARRAY_SIZE( name ) - 1, class_name );
}

static HRESULT WINAPI bluetoothledevice3_GetTrustLevel( IBluetoothLEDevice3 *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT ble_gatt_services_async( IUnknown *invoker, IUnknown *param, PROPVARIANT *result, BOOL called_async )
{
    struct ble_device *impl = impl_from_IBluetoothLEDevice( (IBluetoothLEDevice *)invoker );
    BTH_LE_GATT_SERVICE *buf = NULL;
    IGattDeviceServicesResult *services_result;
    const GUID *filter = NULL;
    USHORT actual = 0;
    HRESULT hr;

    if (!called_async) return STATUS_PENDING;
    if (param)
    {
        GUID uuid;

        if (FAILED(hr = IPropertyValue_GetGuid( (IPropertyValue *)param, &uuid ))) return hr;
        filter = &uuid;
    }

    hr = BluetoothGATTGetServices( impl->device, 0, NULL, &actual, 0 );
    if (SUCCEEDED( hr ) || hr != HRESULT_FROM_WIN32( ERROR_MORE_DATA )) goto done;

    for (;;)
    {
        UINT32 size = actual;
        void *tmp;

        if (!(tmp = realloc( buf, sizeof( *buf ) * size )))
        {
            hr = E_OUTOFMEMORY;
            goto done;
        }
        buf = tmp;
        if (SUCCEEDED(hr = BluetoothGATTGetServices( impl->device, size, buf, &actual, 0 ))) break;
        if (hr != HRESULT_FROM_WIN32( ERROR_INVALID_USER_BUFFER )) goto done;
    }
    hr = gatt_services_result_create( actual, buf, impl->device, filter, &services_result );

done:
    free( buf );
    if (FAILED( hr )) return hr;

    result->vt = VT_UNKNOWN;
    result->punkVal = (IUnknown *)services_result;
    return S_OK;
}

static HRESULT WINAPI bluetoothledevice3_GetGattServicesAsync( IBluetoothLEDevice3 *iface,
                                                               IAsyncOperation_GattDeviceServicesResult **async )
{
    TRACE( "(%p, %p)\n", iface, async );
    return async_operation_inspectable_create( &IID_IAsyncOperation_GattDeviceServicesResult, (IUnknown *)iface, NULL,
                                               ble_gatt_services_async, (IAsyncOperation_IInspectable **)async );
}

static HRESULT WINAPI bluetoothledevice3_GetGattServicesWithCacheModeAsync( IBluetoothLEDevice3 *iface,
                                                                            BluetoothCacheMode mode,
                                                                            IAsyncOperation_GattDeviceServicesResult **async )
{
    TRACE( "(%p, %u, %p)\n", iface, mode, async );
    return bluetoothledevice3_GetGattServicesAsync( iface, async );
}

static HRESULT WINAPI bluetoothledevice3_GetGattServicesForUuidAsync( IBluetoothLEDevice3 *iface, GUID uuid,
                                                                      IAsyncOperation_GattDeviceServicesResult **async )
{
    static const WCHAR *property_value_class = RuntimeClass_Windows_Foundation_PropertyValue;
    IPropertyValueStatics *statics;
    IPropertyValue *val;
    HSTRING_HEADER hdr;
    HSTRING str;
    HRESULT hr;

    TRACE( "(%p, %s, %p)\n", iface, debugstr_guid( &uuid ), async );

    if (FAILED(hr = WindowsCreateStringReference( property_value_class, wcslen( property_value_class ), &hdr, &str )))
        return hr;
    if (FAILED(hr = RoGetActivationFactory( str, &IID_IPropertyValueStatics, (void **)&statics ))) return hr;
    hr = IPropertyValueStatics_CreateGuid( statics, uuid, (IInspectable **)&val );
    IPropertyValueStatics_Release( statics );
    if (FAILED( hr )) return hr;

    hr = async_operation_inspectable_create( &IID_IAsyncOperation_GattDeviceServicesResult, (IUnknown *)iface,
                                             (IUnknown *)val, ble_gatt_services_async,
                                             (IAsyncOperation_IInspectable **)async );
    IPropertyValue_Release( val );
    return hr;
}

static HRESULT WINAPI bluetoothledevice3_GetGattServicesForUuidWithCacheModeAsync( IBluetoothLEDevice3 *iface,
                                                                                   GUID uuid, BluetoothCacheMode mode,
                                                                                   IAsyncOperation_GattDeviceServicesResult **async )
{
    TRACE( "(%p, %s, %u, %p)\n", iface, debugstr_guid( &uuid ), mode, async );
    return bluetoothledevice3_GetGattServicesForUuidAsync( iface, uuid, async );
}

static const IBluetoothLEDevice3Vtbl bluetoothledevice3_vtbl = {
    /* IUnknown */
    bluetoothledevice3_QueryInterface,
    bluetoothledevice3_AddRef,
    bluetoothledevice3_Release,
    /* IInspectable */
    bluetoothledevice3_GetIids,
    bluetoothledevice3_GetRuntimeClassName,
    bluetoothledevice3_GetTrustLevel,
    /* IBluetoothLEDevice3 */
    bluetoothledevice3_GetGattServicesAsync,
    bluetoothledevice3_GetGattServicesWithCacheModeAsync,
    bluetoothledevice3_GetGattServicesForUuidAsync,
    bluetoothledevice3_GetGattServicesForUuidWithCacheModeAsync,
};

static HRESULT ble_device_create( IBluetoothLEDevice **device, const WCHAR *id, UINT64 addr )
{
    struct ble_device *impl;
    HRESULT hr;

    TRACE( "(%p, %s, %I64x)\n", device, debugstr_w( id ), addr );

    if (!(impl = calloc( 1, sizeof( *impl ))))
        return E_OUTOFMEMORY;
    if (FAILED(hr = WindowsCreateString( id, wcslen( id ), &impl->id )))
    {
        free( impl );
        return hr;
    }
    impl->device = CreateFileW( id, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL );
    if (impl->device == INVALID_HANDLE_VALUE)
    {
        WindowsDeleteString( impl->id );
        free( impl );
        return HRESULT_FROM_WIN32( GetLastError() );
    }
    impl->addr = addr;
    impl->IBluetoothLEDevice_iface.lpVtbl = &ble_device_vtbl;
    impl->IBluetoothLEDevice3_iface.lpVtbl = &bluetoothledevice3_vtbl;
    winrt_obj_init_flat( &impl->core, &ble_device_type, &impl->IBluetoothLEDevice_iface );
    *device = &impl->IBluetoothLEDevice_iface;
    return S_OK;
}

static HRESULT bluetoothledevice_get_device_async( IUnknown *invoker, IUnknown *param, PROPVARIANT *result, BOOL called_async )
{
    char buffer[sizeof( SP_DEVICE_INTERFACE_DETAIL_DATA_W ) + MAX_PATH * sizeof( WCHAR )];
    SP_DEVICE_INTERFACE_DETAIL_DATA_W *iface_detail = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)buffer;
    SP_DEVICE_INTERFACE_DATA iface_data = { .cbSize = sizeof( iface_data ) };
    IBluetoothLEDevice *device;
    BOOL found = FALSE;
    HDEVINFO devinfo;
    DWORD idx = 0;
    UINT64 addr;
    HRESULT hr;

    if (!called_async) return STATUS_PENDING;
    if (FAILED(hr = IPropertyValue_GetUInt64( (IPropertyValue *)param, &addr )))
        return hr;

    devinfo = SetupDiGetClassDevsW( &GUID_BLUETOOTHLE_DEVICE_INTERFACE, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE );
    if (devinfo == INVALID_HANDLE_VALUE)
        return HRESULT_FROM_WIN32( GetLastError() );
    iface_detail->cbSize = sizeof( *iface_detail );
    result->vt = VT_NULL;
    while (SetupDiEnumDeviceInterfaces( devinfo, NULL, &GUID_BLUETOOTHLE_DEVICE_INTERFACE, idx++, &iface_data ))
    {
        SP_DEVINFO_DATA devinfo_data = { .cbSize = sizeof( devinfo_data ) };
        WCHAR addr_str[13];
        DEVPROPTYPE type;
        UINT64 addr2 = 0;

        if (!SetupDiGetDeviceInterfaceDetailW( devinfo, &iface_data, iface_detail, sizeof( buffer ), NULL, &devinfo_data ))
            continue;
        if (!SetupDiGetDevicePropertyW( devinfo, &devinfo_data, &DEVPKEY_Bluetooth_DeviceAddress, &type, (BYTE *)addr_str, sizeof( addr_str ), NULL, 0 ))
            continue;
        if (swscanf( addr_str, L"%I64x", &addr2 ) != 1)
            continue;
        if (addr == addr2)
        {
            found = TRUE;
            break;
        }
    }

    SetupDiDestroyDeviceInfoList( devinfo );
    if (!found)
        return S_OK;
    if (FAILED(hr = ble_device_create( &device, iface_detail->DevicePath, addr )))
        return hr;
    result->vt = VT_UNKNOWN;
    result->punkVal = (IUnknown *)device;
    return S_OK;
}

static const struct winrt_type bluetoothledevice_statics_type;

struct bluetoothledevice_statics
{
    IActivationFactory IActivationFactory_iface;
    IBluetoothLEDeviceStatics IBluetoothLEDeviceStatics_iface;
    struct winrt_obj core;
};

static inline struct bluetoothledevice_statics *ble_device_impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct bluetoothledevice_statics, IActivationFactory_iface );
}

static HRESULT WINAPI ble_device_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct bluetoothledevice_statics *impl = ble_device_impl_from_IActivationFactory( iface );

    TRACE( "(%p, %s, %p)\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI ble_device_factory_AddRef( IActivationFactory *iface )
{
    struct bluetoothledevice_statics *impl = ble_device_impl_from_IActivationFactory( iface );
    TRACE( "(%p)\n", iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI ble_device_factory_Release( IActivationFactory *iface )
{
    struct bluetoothledevice_statics *impl = ble_device_impl_from_IActivationFactory( iface );
    TRACE( "(%p)\n", iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI ble_device_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &bluetoothledevice_statics_type, iid_count, iids );
}

static HRESULT WINAPI ble_device_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.Devices.Bluetooth.BluetoothLEDevice";

    return WindowsCreateString( name, ARRAY_SIZE( name ) - 1, class_name );
}

static HRESULT WINAPI ble_device_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI ble_device_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "(%p, %p): stub!\n", iface, instance );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl ble_device_factory_vtbl =
{
    ble_device_factory_QueryInterface,
    ble_device_factory_AddRef,
    ble_device_factory_Release,
    /* IInspectable */
    ble_device_factory_GetIids,
    ble_device_factory_GetRuntimeClassName,
    ble_device_factory_GetTrustLevel,
    /* IActivationFactory */
    ble_device_factory_ActivateInstance
};

static inline struct bluetoothledevice_statics *impl_from_IBluetoothLEDeviceStatics( IBluetoothLEDeviceStatics *iface )
{
    return CONTAINING_RECORD( iface, struct bluetoothledevice_statics, IBluetoothLEDeviceStatics_iface );
}

static HRESULT WINAPI bluetoothledevice_statics_QueryInterface( IBluetoothLEDeviceStatics *iface, REFIID iid, void **out )
{
    struct bluetoothledevice_statics *impl = impl_from_IBluetoothLEDeviceStatics( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI bluetoothledevice_statics_AddRef( IBluetoothLEDeviceStatics *iface )
{
    struct bluetoothledevice_statics *impl = impl_from_IBluetoothLEDeviceStatics( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI bluetoothledevice_statics_Release( IBluetoothLEDeviceStatics *iface )
{
    struct bluetoothledevice_statics *impl = impl_from_IBluetoothLEDeviceStatics( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI bluetoothledevice_statics_GetIids( IBluetoothLEDeviceStatics *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &bluetoothledevice_statics_type, iid_count, iids );
}

static HRESULT WINAPI bluetoothledevice_statics_GetRuntimeClassName( IBluetoothLEDeviceStatics *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.Devices.Bluetooth.BluetoothLEDevice";

    return WindowsCreateString( name, ARRAY_SIZE( name ) - 1, class_name );
}

static HRESULT WINAPI bluetoothledevice_statics_GetTrustLevel( IBluetoothLEDeviceStatics *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI bluetoothledevice_statics_FromIdAsync( IBluetoothLEDeviceStatics *iface, HSTRING id, IAsyncOperation_BluetoothLEDevice **async_op )
{
    FIXME( "(%p, %s, %p): stub!\n", iface, debugstr_hstring( id ), async_op );
    return E_NOTIMPL;
}

static HRESULT WINAPI bluetoothledevice_statics_FromBluetoothAddressAsync( IBluetoothLEDeviceStatics *iface,
                                                                           UINT64 addr,
                                                                           IAsyncOperation_BluetoothLEDevice **async_op )
{
    static const WCHAR *class_name = RuntimeClass_Windows_Foundation_PropertyValue;
    IPropertyValueStatics *statics;
    IPropertyValue *addr_val;
    HSTRING_HEADER hdr;
    HSTRING str;
    HRESULT hr;

    TRACE( "(%p, %#I64x, %p)\n", iface, addr, async_op );

    if (FAILED(hr = WindowsCreateStringReference( class_name, wcslen( class_name ), &hdr, &str ))) return hr;
    if (FAILED(hr = RoGetActivationFactory( str, &IID_IPropertyValueStatics, (void **)&statics ))) return hr;
    if (FAILED(hr = IPropertyValueStatics_CreateUInt64( statics, addr, (IInspectable **)&addr_val )))
    {
        IPropertyValueStatics_Release( statics );
        return hr;
    }
    IPropertyValueStatics_Release( statics );

    return async_operation_inspectable_create( &IID_IAsyncOperation_BluetoothLEDevice, (IUnknown *)iface, (IUnknown *)addr_val, bluetoothledevice_get_device_async,
                                               (IAsyncOperation_IInspectable **)async_op );
}

static HRESULT WINAPI bluetoothledevice_statics_GetDeviceSelector( IBluetoothLEDeviceStatics *iface, HSTRING *result )
{
    FIXME( "(%p, %p): stub!\n", iface, result );
    return E_NOTIMPL;
}

static const IBluetoothLEDeviceStaticsVtbl bluetoothledevice_statics_vtbl =
{
    /* IUnknown */
    bluetoothledevice_statics_QueryInterface,
    bluetoothledevice_statics_AddRef,
    bluetoothledevice_statics_Release,
    /* IInspectable */
    bluetoothledevice_statics_GetIids,
    bluetoothledevice_statics_GetRuntimeClassName,
    bluetoothledevice_statics_GetTrustLevel,
    /* IBluetoothLEDeviceStatics */
    bluetoothledevice_statics_FromIdAsync,
    bluetoothledevice_statics_FromBluetoothAddressAsync,
    bluetoothledevice_statics_GetDeviceSelector
};


static const struct winrt_flat_face_entry bluetoothdevice_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct bluetoothdevice_statics, IActivationFactory_iface ) },
    { &IID_IBluetoothDeviceStatics, offsetof( struct bluetoothdevice_statics, IBluetoothDeviceStatics_iface ) },
};
static const struct winrt_type bluetoothdevice_statics_type =
{
    "Windows.Devices.Bluetooth.BluetoothDevice",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    bluetoothdevice_statics_faces, ARRAY_SIZE( bluetoothdevice_statics_faces ),
};

static struct bluetoothdevice_statics bluetoothdevice_statics =
{
    {&factory_vtbl},
    {&bluetoothdevice_statics_vtbl},
};

IActivationFactory *bluetoothdevice_statics_factory = &bluetoothdevice_statics.IActivationFactory_iface;

static const struct winrt_flat_face_entry bluetoothledevice_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct bluetoothledevice_statics, IActivationFactory_iface ) },
    { &IID_IBluetoothLEDeviceStatics, offsetof( struct bluetoothledevice_statics, IBluetoothLEDeviceStatics_iface ) },
};
static const struct winrt_type bluetoothledevice_statics_type =
{
    "Windows.Devices.Bluetooth.BluetoothLEDevice",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    bluetoothledevice_statics_faces, ARRAY_SIZE( bluetoothledevice_statics_faces ),
};

static struct bluetoothledevice_statics bluetoothledevice_statics =
{
    {&ble_device_factory_vtbl},
    {&bluetoothledevice_statics_vtbl},
};

IActivationFactory *bluetoothledevice_statics_factory = &bluetoothledevice_statics.IActivationFactory_iface;

void bluetoothdevice_object_init( void )
{
    winrt_obj_init_flat( &bluetoothdevice_statics.core, &bluetoothdevice_statics_type,
                         &bluetoothdevice_statics.IActivationFactory_iface );
    winrt_obj_init_flat( &bluetoothledevice_statics.core, &bluetoothledevice_statics_type,
                         &bluetoothledevice_statics.IActivationFactory_iface );
}
