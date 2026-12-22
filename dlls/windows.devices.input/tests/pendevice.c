/*
 * Windows.Devices.Input.PenDevice tests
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

#include "initguid.h"
#include <stdarg.h>

#define COBJMACROS
#include "windef.h"
#include "winbase.h"
#include "winstring.h"
#include "objbase.h"

#include "activation.h"
#include "roapi.h"

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Devices_Input
#include "windows.foundation.h"
#include "windows.devices.input.h"

#include "wine/test.h"

static void check_interface_( unsigned int line, void *obj, const IID *iid, BOOL supported )
{
    IUnknown *iface = obj;
    IUnknown *unk;
    HRESULT hr;

    hr = IUnknown_QueryInterface( iface, iid, (void **)&unk );
    ok_(__FILE__, line)( hr == S_OK || (!supported && hr == E_NOINTERFACE), "got hr %#lx.\n", hr );
    if (SUCCEEDED(hr))
        IUnknown_Release( unk );
}
#define check_interface( obj, iid, supported ) check_interface_( __LINE__, obj, iid, supported )

/*
 * The class must resolve (gate50 probes Windows.Devices.Input.PenDevice from client 0468 and
 * retry-loops on REGDB_E_CLASSNOTREG), IPenDeviceStatics {9dfbbe01-0966-5180-bcb4-b85060e39479}
 * must be answerable, and its single documented member GetFromPointerId must return the documented
 * "no pen for this pointer" answer: S_OK with a null PenDevice (learn.microsoft.com, "Pen Device.
 * Get From Pointer Id(UInt32) Method": "Returns null if the pointer input does not correspond to
 * the pen input, or if the pen does not support a unique ID.").
 */
static void test_PenDevice_Statics(void)
{
    static const WCHAR pen_device_name[] = L"Windows.Devices.Input.PenDevice";
    IActivationFactory *factory = (void *)0xdeadbeef;
    IPenDeviceStatics *statics = (void *)0xdeadbeef;
    IPenDevice *device = (void *)0xdeadbeef;
    HSTRING str = NULL;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( pen_device_name, ARRAYSIZE( pen_device_name ) - 1, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK || broken(hr == REGDB_E_CLASSNOTREG), "got hr %#lx.\n", hr );
    if (hr == REGDB_E_CLASSNOTREG)
    {
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( pen_device_name ) );
        return;
    }

    check_interface( factory, &IID_IUnknown, TRUE );
    check_interface( factory, &IID_IInspectable, TRUE );
    check_interface( factory, &IID_IAgileObject, TRUE );
    check_interface( factory, &IID_IPenDeviceStatics, TRUE );

    /* Instances only come out of GetFromPointerId; the statics factory does not answer them. */
    check_interface( factory, &IID_IPenDevice, FALSE );

    /* The class has no activatable constructor in the metadata. */
    hr = IActivationFactory_ActivateInstance( factory, NULL );
    ok( hr == E_POINTER, "got hr %#lx.\n", hr );

    hr = IActivationFactory_QueryInterface( factory, &IID_IPenDeviceStatics, (void **)&statics );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IPenDeviceStatics_GetFromPointerId( statics, 1, NULL );
    ok( hr == E_POINTER, "got hr %#lx.\n", hr );

    device = (void *)0xdeadbeef;
    hr = IPenDeviceStatics_GetFromPointerId( statics, 1, &device );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( !device, "got device %p, expected NULL.\n", device );

    /* A pointer id that maps to no pen answers the same documented null. */
    device = (void *)0xdeadbeef;
    hr = IPenDeviceStatics_GetFromPointerId( statics, 0xdeadbeef, &device );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( !device, "got device %p, expected NULL.\n", device );

    ref = IPenDeviceStatics_Release( statics );
    ok( ref == 2, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "got ref %ld.\n", ref );
}

#define CAPS_VT(obj, idx) (((void ***)(char *)(obj))[0][(idx)])

static HRESULT caps_qi( void *obj, const IID *iid, void **out )
{
    return ((HRESULT (STDMETHODCALLTYPE *)(void *, const IID *, void **))CAPS_VT(obj, 0))( obj, iid, out );
}
static ULONG caps_release( void *obj )
{
    return ((ULONG (STDMETHODCALLTYPE *)(void *))CAPS_VT(obj, 2))( obj );
}
static HRESULT caps_get_iids( void *obj, ULONG *count, IID **iids )
{
    return ((HRESULT (STDMETHODCALLTYPE *)(void *, ULONG *, IID **))CAPS_VT(obj, 3))( obj, count, iids );
}
static HRESULT caps_get_rcn( void *obj, HSTRING *name )
{
    return ((HRESULT (STDMETHODCALLTYPE *)(void *, HSTRING *))CAPS_VT(obj, 4))( obj, name );
}
static HRESULT caps_activate( void *factory, void **inst )
{
    return ((HRESULT (STDMETHODCALLTYPE *)(void *, void **))CAPS_VT(factory, 6))( factory, inst );
}
static HRESULT caps_get_u32( void *obj, int idx, UINT32 *value )
{
    return ((HRESULT (STDMETHODCALLTYPE *)(void *, UINT32 *))CAPS_VT(obj, idx))( obj, value );
}

/* The Keyboard/Touch/Mouse capability objects and their factories moved onto
 * the flat-leading-slot kernel (wine/winrt_object.h LAW 9): canonical slot-0
 * identity, per-family face IID, GetIids, runtime class name and activation. */
static void check_caps_family( const WCHAR *cls, const GUID *caps_iid, const WCHAR *rcn,
                               int value_idx, UINT32 value_expect )
{
    void *factory = NULL, *inst = NULL, *obj = NULL;
    HSTRING hcls = NULL, name = NULL;
    const WCHAR *raw;
    IID *iids = NULL;
    ULONG count = 0;
    UINT32 value = 0xdeadbeef;
    HRESULT hr;

    hr = WindowsCreateString( cls, (UINT32)lstrlenW( cls ), &hcls );
    ok( hr == S_OK, "caps: WindowsCreateString hr=%08lx\n", hr );
    hr = RoGetActivationFactory( hcls, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( hcls );
    ok( hr == S_OK && factory, "caps: RoGetActivationFactory(%s) hr=%08lx factory=%p\n",
        wine_dbgstr_w( cls ), hr, factory );
    if (hr != S_OK || !factory) return;

    /* factory canonical identity and activation-factory face */
    obj = (void *)0x1;
    hr = caps_qi( factory, &IID_IUnknown, &obj );
    ok( hr == S_OK && obj == factory, "caps factory QI(IUnknown) hr=%08lx out=%p factory=%p\n",
        hr, obj, factory );
    if (SUCCEEDED( hr )) caps_release( obj );
    obj = (void *)0x1;
    hr = caps_qi( factory, &IID_IActivationFactory, &obj );
    ok( hr == S_OK && obj == factory, "caps factory QI(IActivationFactory) hr=%08lx out=%p\n",
        hr, obj );
    if (SUCCEEDED( hr )) caps_release( obj );
    obj = (void *)0x1;
    hr = caps_qi( factory, &IID_IAgileObject, &obj );
    ok( hr == S_OK && obj == factory, "caps factory QI(IAgileObject) hr=%08lx out=%p\n", hr, obj );
    if (SUCCEEDED( hr )) caps_release( obj );

    obj = (void *)0x1;
    hr = caps_qi( factory, caps_iid, &obj );
    ok( hr == E_NOINTERFACE && !obj, "caps factory QI(caps iid) hr=%08lx out=%p\n", hr, obj );

    hr = caps_get_iids( factory, &count, &iids );
    ok( hr == S_OK && count == 1 && iids, "caps factory GetIids hr=%08lx count=%lu iids=%p\n",
        hr, count, iids );
    if (iids)
    {
        ok( IsEqualGUID( &iids[0], &IID_IActivationFactory ), "caps factory GetIids[0] mismatch\n" );
        CoTaskMemFree( iids );
    }

    hr = caps_get_rcn( factory, &name );
    ok( hr == S_OK && name, "caps factory GetRuntimeClassName hr=%08lx\n", hr );
    if (name)
    {
        raw = WindowsGetStringRawBuffer( name, NULL );
        ok( raw && !lstrcmpW( raw, rcn ), "caps factory class name %s want %s\n",
            wine_dbgstr_w( raw ), wine_dbgstr_w( rcn ) );
        WindowsDeleteString( name );
        name = NULL;
    }

    hr = caps_activate( factory, &inst );
    ok( hr == S_OK && inst && inst != (void *)0x1, "caps ActivateInstance hr=%08lx inst=%p\n", hr, inst );
    if (hr == S_OK && inst)
    {
        obj = (void *)0x1;
        hr = caps_qi( inst, &IID_IUnknown, &obj );
        ok( hr == S_OK && obj == inst, "caps QI(IUnknown) hr=%08lx out=%p inst=%p\n", hr, obj, inst );
        if (SUCCEEDED( hr )) caps_release( obj );
        obj = (void *)0x1;
        hr = caps_qi( inst, &IID_IInspectable, &obj );
        ok( hr == S_OK && obj == inst, "caps QI(IInspectable) hr=%08lx out=%p\n", hr, obj );
        if (SUCCEEDED( hr )) caps_release( obj );
        obj = (void *)0x1;
        hr = caps_qi( inst, &IID_IAgileObject, &obj );
        ok( hr == S_OK && obj == inst, "caps QI(IAgileObject) hr=%08lx out=%p\n", hr, obj );
        if (SUCCEEDED( hr )) caps_release( obj );
        obj = (void *)0x1;
        hr = caps_qi( inst, caps_iid, &obj );
        ok( hr == S_OK && obj == inst, "caps QI(face) hr=%08lx out=%p inst=%p\n", hr, obj, inst );
        if (SUCCEEDED( hr )) caps_release( obj );
        obj = (void *)0x1;
        hr = caps_qi( inst, &IID_IPenDevice, &obj );
        ok( hr == E_NOINTERFACE && !obj, "caps QI(bogus) hr=%08lx out=%p\n", hr, obj );

        hr = caps_get_iids( inst, &count, &iids );
        ok( hr == S_OK && count == 1 && iids, "caps GetIids hr=%08lx count=%lu iids=%p\n",
            hr, count, iids );
        if (iids)
        {
            ok( IsEqualGUID( &iids[0], caps_iid ), "caps GetIids[0] mismatch\n" );
            CoTaskMemFree( iids );
        }

        hr = caps_get_rcn( inst, &name );
        ok( hr == S_OK && name, "caps GetRuntimeClassName hr=%08lx\n", hr );
        if (name)
        {
            raw = WindowsGetStringRawBuffer( name, NULL );
            ok( raw && !lstrcmpW( raw, rcn ), "caps class name %s want %s\n",
                wine_dbgstr_w( raw ), wine_dbgstr_w( rcn ) );
            WindowsDeleteString( name );
        }

        hr = caps_get_u32( inst, value_idx, &value );
        ok( hr == S_OK && value == value_expect, "caps value@%d hr=%08lx value=%u want %u\n",
            value_idx, hr, value, value_expect );

        caps_release( inst );
    }
    caps_release( factory );
}

static void test_caps_flat_faces( void )
{
    static const GUID IID_IKeyboardCapabilities_loc =
        {0x3a3f9b56, 0x6798, 0x4bbc, {0x83, 0x3e, 0x0f, 0x34, 0xb1, 0x7c, 0x65, 0xff}};
    static const GUID IID_ITouchCapabilities_loc =
        {0x20dd55f9, 0x13f1, 0x46c8, {0x92, 0x85, 0x2c, 0x05, 0xfa, 0x3e, 0xda, 0x6f}};
    static const GUID IID_IMouseCapabilities_loc =
        {0xbca5e023, 0x7dd9, 0x4b6b, {0x9a, 0x92, 0x55, 0xd4, 0x3c, 0xb3, 0x8f, 0x73}};

    check_caps_family( L"Windows.Devices.Input.KeyboardCapabilities", &IID_IKeyboardCapabilities_loc,
                       L"Windows.Devices.Input.KeyboardCapabilities", 6, 1 );
    check_caps_family( L"Windows.Devices.Input.TouchCapabilities", &IID_ITouchCapabilities_loc,
                       L"Windows.Devices.Input.TouchCapabilities", 6, 0 );
    check_caps_family( L"Windows.Devices.Input.MouseCapabilities", &IID_IMouseCapabilities_loc,
                       L"Windows.Devices.Input.MouseCapabilities", 10, 3 );
}

START_TEST(pendevice)
{
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    test_PenDevice_Statics();
    test_caps_flat_faces();

    RoUninitialize();
}
