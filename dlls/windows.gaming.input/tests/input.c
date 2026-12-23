/*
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
#define COBJMACROS
#include <stdarg.h>

#include "windef.h"
#include "winbase.h"
#include "winerror.h"
#include "winstring.h"
#include "objbase.h"

#include "initguid.h"
#include "roapi.h"

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#include "windows.foundation.h"
#define WIDL_using_Windows_Gaming_Input
#define WIDL_using_Windows_Gaming_Input_Custom
#define WIDL_using_Windows_Gaming_Input_ForceFeedback
#include "windows.gaming.input.h"
#include "windows.gaming.input.custom.h"

#include "wine/test.h"
#include "wine/winrt_tracker_face.h"

struct gamepad_event_handler
{
    IEventHandler_Gamepad IEventHandler_Gamepad_iface;
    LONG ref;
};

static inline struct gamepad_event_handler *impl_from_IEventHandler_Gamepad(IEventHandler_Gamepad *iface)
{
    return CONTAINING_RECORD(iface, struct gamepad_event_handler, IEventHandler_Gamepad_iface);
}

static HRESULT STDMETHODCALLTYPE gamepad_event_handler_QueryInterface(
        IEventHandler_Gamepad *iface, REFIID iid, void **out)
{
    if (IsEqualGUID(iid, &IID_IUnknown) ||
        IsEqualGUID(iid, &IID_IEventHandler_Gamepad))
    {
        IUnknown_AddRef(iface);
        *out = iface;
        return S_OK;
    }

    trace("%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid(iid));
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE gamepad_event_handler_AddRef(
        IEventHandler_Gamepad *iface)
{
    struct gamepad_event_handler *impl = impl_from_IEventHandler_Gamepad(iface);
    ULONG ref = InterlockedIncrement(&impl->ref);
    return ref;
}

static ULONG STDMETHODCALLTYPE gamepad_event_handler_Release(
        IEventHandler_Gamepad *iface)
{
    struct gamepad_event_handler *impl = impl_from_IEventHandler_Gamepad(iface);
    ULONG ref = InterlockedDecrement(&impl->ref);
    return ref;
}

static HRESULT STDMETHODCALLTYPE gamepad_event_handler_Invoke(
        IEventHandler_Gamepad *iface, IInspectable *sender, IGamepad *args)
{
    trace("iface %p, sender %p, args %p\n", iface, sender, args);
    return S_OK;
}

static const IEventHandler_GamepadVtbl gamepad_event_handler_vtbl =
{
    gamepad_event_handler_QueryInterface,
    gamepad_event_handler_AddRef,
    gamepad_event_handler_Release,
    /*** IEventHandler<ABI::Windows::Gaming::Input::Gamepad* > methods ***/
    gamepad_event_handler_Invoke,
};

static void test_Gamepad(void)
{
    static const WCHAR *gamepad_name = L"Windows.Gaming.Input.Gamepad";

    struct gamepad_event_handler gamepad_event_handler;
    EventRegistrationToken token;
    IVectorView_Gamepad *gamepads = NULL;
    IActivationFactory *factory = NULL;
    IGamepadStatics *gamepad_statics = NULL;
    IInspectable *inspectable = NULL, *tmp_inspectable = NULL;
    IAgileObject *agile_object = NULL, *tmp_agile_object = NULL;
    IGamepad *gamepad;
    BOOLEAN found;
    HSTRING str;
    HRESULT hr;
    UINT32 size;

    gamepad_event_handler.IEventHandler_Gamepad_iface.lpVtbl = &gamepad_event_handler_vtbl;

    hr = RoInitialize(RO_INIT_MULTITHREADED);
    ok(hr == S_OK, "RoInitialize failed, hr %#lx\n", hr);

    hr = WindowsCreateString(gamepad_name, wcslen(gamepad_name), &str);
    ok(hr == S_OK, "WindowsCreateString failed, hr %#lx\n", hr);

    hr = RoGetActivationFactory(str, &IID_IActivationFactory, (void **)&factory);
    ok(hr == S_OK || broken(hr == REGDB_E_CLASSNOTREG), "RoGetActivationFactory failed, hr %#lx\n", hr);
    if (hr == REGDB_E_CLASSNOTREG)
    {
        win_skip("%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w(gamepad_name));
        return;
    }

    hr = IActivationFactory_QueryInterface(factory, &IID_IInspectable, (void **)&inspectable);
    ok(hr == S_OK, "IActivationFactory_QueryInterface IID_IInspectable failed, hr %#lx\n", hr);

    hr = IActivationFactory_QueryInterface(factory, &IID_IAgileObject, (void **)&agile_object);
    ok(hr == S_OK, "IActivationFactory_QueryInterface IID_IAgileObject failed, hr %#lx\n", hr);

    hr = IActivationFactory_QueryInterface(factory, &IID_IGamepadStatics, (void **)&gamepad_statics);
    ok(hr == S_OK, "IActivationFactory_QueryInterface IID_IGamepadStatics failed, hr %#lx\n", hr);

    hr = IGamepadStatics_QueryInterface(gamepad_statics, &IID_IInspectable, (void **)&tmp_inspectable);
    ok(hr == S_OK, "IGamepadStatics_QueryInterface IID_IInspectable failed, hr %#lx\n", hr);
    ok(tmp_inspectable == inspectable, "IGamepadStatics_QueryInterface IID_IInspectable returned %p, expected %p\n", tmp_inspectable, inspectable);
    IInspectable_Release(tmp_inspectable);

    hr = IGamepadStatics_QueryInterface(gamepad_statics, &IID_IAgileObject, (void **)&tmp_agile_object);
    ok(hr == S_OK, "IGamepadStatics_QueryInterface IID_IAgileObject failed, hr %#lx\n", hr);
    ok(tmp_agile_object == agile_object, "IGamepadStatics_QueryInterface IID_IAgileObject returned %p, expected %p\n", tmp_agile_object, agile_object);
    IAgileObject_Release(tmp_agile_object);

    hr = IGamepadStatics_get_Gamepads(gamepad_statics, &gamepads);
    ok(hr == S_OK, "IGamepadStatics_get_Gamepads failed, hr %#lx\n", hr);

    hr = IVectorView_Gamepad_QueryInterface(gamepads, &IID_IInspectable, (void **)&tmp_inspectable);
    ok(hr == S_OK, "IVectorView_Gamepad_QueryInterface failed, hr %#lx\n", hr);
    ok(tmp_inspectable != inspectable, "IVectorView_Gamepad_QueryInterface returned %p, expected %p\n", tmp_inspectable, inspectable);
    IInspectable_Release(tmp_inspectable);

    hr = IVectorView_Gamepad_QueryInterface(gamepads, &IID_IAgileObject, (void **)&tmp_agile_object);
    ok(hr == S_OK, "IVectorView_Gamepad_QueryInterface failed, hr %#lx\n", hr);
    ok(tmp_agile_object != agile_object, "IVectorView_Gamepad_QueryInterface IID_IAgileObject returned agile_object\n");
    IAgileObject_Release(tmp_agile_object);

    size = 0xdeadbeef;
    hr = IVectorView_Gamepad_get_Size(gamepads, &size);
    ok(hr == S_OK, "IVectorView_Gamepad_get_Size failed, hr %#lx\n", hr);
    ok(size != 0xdeadbeef, "IVectorView_Gamepad_get_Size returned %u\n", size);

    gamepad = (IGamepad *)0xdeadbeef;
    hr = IVectorView_Gamepad_GetAt(gamepads, size, &gamepad);
    ok(hr == E_BOUNDS, "IVectorView_Gamepad_GetAt failed, hr %#lx\n", hr);
    ok(gamepad == NULL, "IVectorView_Gamepad_GetAt returned %p\n", gamepad);

    hr = IVectorView_Gamepad_GetMany(gamepads, size, 1, &gamepad, &size);
    ok(hr == E_BOUNDS, "IVectorView_Gamepad_GetMany failed, hr %#lx\n", hr);
    ok(size == 0, "IVectorView_Gamepad_GetMany returned count %u\n", size);

    size = 0xdeadbeef;
    found = TRUE;
    gamepad = (IGamepad *)0xdeadbeef;
    hr = IVectorView_Gamepad_IndexOf(gamepads, gamepad, &size, &found);
    ok(hr == S_OK, "IVectorView_Gamepad_IndexOf failed, hr %#lx\n", hr);
    ok(size == 0 && found == FALSE, "IVectorView_Gamepad_IndexOf returned size %d, found %d\n", size, found);

    IVectorView_Gamepad_Release(gamepads);

    token.value = 0xdeadbeef;
    hr = IGamepadStatics_add_GamepadAdded(gamepad_statics, &gamepad_event_handler.IEventHandler_Gamepad_iface, &token);
    ok(hr == S_OK, "IGamepadStatics_add_GamepadAdded failed, hr %#lx\n", hr);
    ok(token.value != 0xdeadbeef, "IGamepadStatics_add_GamepadAdded returned token %#I64x\n", token.value);

    hr = IGamepadStatics_remove_GamepadAdded(gamepad_statics, token);
    ok(hr == S_OK, "IGamepadStatics_add_GamepadAdded failed, hr %#lx\n", hr);

    token.value = 0xdeadbeef;
    hr = IGamepadStatics_add_GamepadRemoved(gamepad_statics, &gamepad_event_handler.IEventHandler_Gamepad_iface, &token);
    ok(hr == S_OK, "IGamepadStatics_add_GamepadRemoved failed, hr %#lx\n", hr);
    ok(token.value != 0xdeadbeef, "IGamepadStatics_add_GamepadRemoved returned token %#I64x\n", token.value);

    hr = IGamepadStatics_remove_GamepadRemoved(gamepad_statics, token);
    ok(hr == S_OK, "IGamepadStatics_add_GamepadAdded failed, hr %#lx\n", hr);

    hr = IGamepadStatics_add_GamepadAdded(gamepad_statics, NULL, &token);
    ok(hr == E_INVALIDARG, "IGamepadStatics_add_GamepadAdded failed, hr %#lx\n", hr);

    IGamepadStatics_Release(gamepad_statics);

    IAgileObject_Release(agile_object);
    IInspectable_Release(inspectable);
    IActivationFactory_Release(factory);

    WindowsDeleteString(str);

    RoUninitialize();
}

struct controller_event_handler
{
    IEventHandler_RawGameController IEventHandler_RawGameController_iface;
    LONG ref;
};

static inline struct controller_event_handler *impl_from_IEventHandler_RawGameController(IEventHandler_RawGameController *iface)
{
    return CONTAINING_RECORD(iface, struct controller_event_handler, IEventHandler_RawGameController_iface);
}

static HRESULT STDMETHODCALLTYPE controller_event_handler_QueryInterface(
        IEventHandler_RawGameController *iface, REFIID iid, void **out)
{
    if (IsEqualGUID(iid, &IID_IUnknown) ||
        IsEqualGUID(iid, &IID_IEventHandler_RawGameController))
    {
        IUnknown_AddRef(iface);
        *out = iface;
        return S_OK;
    }

    trace("%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid(iid));
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE controller_event_handler_AddRef(
        IEventHandler_RawGameController *iface)
{
    struct controller_event_handler *impl = impl_from_IEventHandler_RawGameController(iface);
    ULONG ref = InterlockedIncrement(&impl->ref);
    return ref;
}

static ULONG STDMETHODCALLTYPE controller_event_handler_Release(
        IEventHandler_RawGameController *iface)
{
    struct controller_event_handler *impl = impl_from_IEventHandler_RawGameController(iface);
    ULONG ref = InterlockedDecrement(&impl->ref);
    return ref;
}

static HRESULT STDMETHODCALLTYPE controller_event_handler_Invoke(
        IEventHandler_RawGameController *iface, IInspectable *sender, IRawGameController *args)
{
    trace("iface %p, sender %p, args %p\n", iface, sender, args);
    return S_OK;
}

static const IEventHandler_RawGameControllerVtbl controller_event_handler_vtbl =
{
    controller_event_handler_QueryInterface,
    controller_event_handler_AddRef,
    controller_event_handler_Release,
    /*** IEventHandler<ABI::Windows::Gaming::Input::Gamepad* > methods ***/
    controller_event_handler_Invoke,
};

static void test_RawGameController(void)
{
    static const WCHAR *controller_name = L"Windows.Gaming.Input.RawGameController";

    struct controller_event_handler controller_event_handler;
    EventRegistrationToken token;
    IVectorView_RawGameController *controllers = NULL;
    IActivationFactory *factory = NULL;
    IRawGameControllerStatics *controller_statics = NULL;
    IInspectable *inspectable = NULL, *tmp_inspectable = NULL;
    IAgileObject *agile_object = NULL, *tmp_agile_object = NULL;
    IRawGameController *controller;
    BOOLEAN found;
    HSTRING str;
    HRESULT hr;
    UINT32 size;

    controller_event_handler.IEventHandler_RawGameController_iface.lpVtbl = &controller_event_handler_vtbl;

    hr = RoInitialize(RO_INIT_MULTITHREADED);
    ok(hr == S_OK || hr == S_FALSE, "RoInitialize failed, hr %#lx\n", hr);

    hr = WindowsCreateString(controller_name, wcslen(controller_name), &str);
    ok(hr == S_OK, "WindowsCreateString failed, hr %#lx\n", hr);

    hr = RoGetActivationFactory(str, &IID_IActivationFactory, (void **)&factory);
    ok(hr == S_OK || broken(hr == REGDB_E_CLASSNOTREG), "RoGetActivationFactory failed, hr %#lx\n", hr);
    if (hr == REGDB_E_CLASSNOTREG)
    {
        win_skip("%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w(controller_name));
        return;
    }

    hr = IActivationFactory_QueryInterface(factory, &IID_IInspectable, (void **)&inspectable);
    ok(hr == S_OK, "IActivationFactory_QueryInterface IID_IInspectable failed, hr %#lx\n", hr);

    hr = IActivationFactory_QueryInterface(factory, &IID_IAgileObject, (void **)&agile_object);
    ok(hr == S_OK, "IActivationFactory_QueryInterface IID_IAgileObject failed, hr %#lx\n", hr);

    hr = IActivationFactory_QueryInterface(factory, &IID_IRawGameControllerStatics, (void **)&controller_statics);
    ok(hr == S_OK, "IActivationFactory_QueryInterface IID_IRawGameControllerStatics failed, hr %#lx\n", hr);

    hr = IRawGameControllerStatics_QueryInterface(controller_statics, &IID_IInspectable, (void **)&tmp_inspectable);
    ok(hr == S_OK, "IRawGameControllerStatics_QueryInterface IID_IInspectable failed, hr %#lx\n", hr);
    ok(tmp_inspectable == inspectable, "IRawGameControllerStatics_QueryInterface IID_IInspectable returned %p, expected %p\n", tmp_inspectable, inspectable);
    IInspectable_Release(tmp_inspectable);

    hr = IRawGameControllerStatics_QueryInterface(controller_statics, &IID_IAgileObject, (void **)&tmp_agile_object);
    ok(hr == S_OK, "IRawGameControllerStatics_QueryInterface IID_IAgileObject failed, hr %#lx\n", hr);
    ok(tmp_agile_object == agile_object, "IRawGameControllerStatics_QueryInterface IID_IAgileObject returned %p, expected %p\n", tmp_agile_object, agile_object);
    IAgileObject_Release(tmp_agile_object);

    hr = IRawGameControllerStatics_get_RawGameControllers(controller_statics, &controllers);
    ok(hr == S_OK, "IRawGameControllerStatics_get_RawGameControllers failed, hr %#lx\n", hr);

    hr = IVectorView_RawGameController_QueryInterface(controllers, &IID_IInspectable, (void **)&tmp_inspectable);
    ok(hr == S_OK, "IVectorView_RawGameController_QueryInterface failed, hr %#lx\n", hr);
    ok(tmp_inspectable != inspectable, "IVectorView_RawGameController_QueryInterface returned %p, expected %p\n", tmp_inspectable, inspectable);
    IInspectable_Release(tmp_inspectable);

    hr = IVectorView_RawGameController_QueryInterface(controllers, &IID_IAgileObject, (void **)&tmp_agile_object);
    ok(hr == S_OK, "IVectorView_RawGameController_QueryInterface failed, hr %#lx\n", hr);
    ok(tmp_agile_object != agile_object, "IVectorView_RawGameController_QueryInterface IID_IAgileObject returned agile_object\n");
    IAgileObject_Release(tmp_agile_object);

    size = 0xdeadbeef;
    hr = IVectorView_RawGameController_get_Size(controllers, &size);
    ok(hr == S_OK, "IVectorView_RawGameController_get_Size failed, hr %#lx\n", hr);
    ok(size != 0xdeadbeef, "IVectorView_RawGameController_get_Size returned %u\n", size);

    hr = IVectorView_RawGameController_GetMany(controllers, size, 1, &controller, &size);
    ok(hr == E_BOUNDS, "IVectorView_RawGameController_GetMany failed, hr %#lx\n", hr);
    ok(size == 0, "IVectorView_RawGameController_GetMany returned count %u\n", size);

    controller = (IRawGameController *)0xdeadbeef;
    hr = IVectorView_RawGameController_GetAt(controllers, size, &controller);
    ok(hr == E_BOUNDS, "IVectorView_RawGameController_GetAt failed, hr %#lx\n", hr);
    ok(controller == NULL, "IVectorView_RawGameController_GetAt returned %p\n", controller);

    size = 0xdeadbeef;
    found = TRUE;
    controller = (IRawGameController *)0xdeadbeef;
    hr = IVectorView_RawGameController_IndexOf(controllers, controller, &size, &found);
    ok(hr == S_OK, "IVectorView_RawGameController_IndexOf failed, hr %#lx\n", hr);
    ok(size == 0 && found == FALSE, "IVectorView_RawGameController_IndexOf returned size %d, found %d\n", size, found);

    IVectorView_RawGameController_Release(controllers);

    token.value = 0xdeadbeef;
    hr = IRawGameControllerStatics_add_RawGameControllerAdded(controller_statics, &controller_event_handler.IEventHandler_RawGameController_iface, &token);
    ok(hr == S_OK, "IRawGameControllerStatics_add_RawGameControllerAdded failed, hr %#lx\n", hr);
    ok(token.value != 0xdeadbeef, "IRawGameControllerStatics_add_RawGameControllerAdded returned token %#I64x\n", token.value);

    hr = IRawGameControllerStatics_remove_RawGameControllerAdded(controller_statics, token);
    ok(hr == S_OK, "IRawGameControllerStatics_add_RawGameControllerAdded failed, hr %#lx\n", hr);

    token.value = 0xdeadbeef;
    hr = IRawGameControllerStatics_add_RawGameControllerRemoved(controller_statics, &controller_event_handler.IEventHandler_RawGameController_iface, &token);
    ok(hr == S_OK, "IRawGameControllerStatics_add_RawGameControllerRemoved failed, hr %#lx\n", hr);
    ok(token.value != 0xdeadbeef, "IRawGameControllerStatics_add_RawGameControllerRemoved returned token %#I64x\n", token.value);

    hr = IRawGameControllerStatics_remove_RawGameControllerRemoved(controller_statics, token);
    ok(hr == S_OK, "IRawGameControllerStatics_add_RawGameControllerAdded failed, hr %#lx\n", hr);

    hr = IRawGameControllerStatics_add_RawGameControllerAdded(controller_statics, NULL, &token);
    ok(hr == E_INVALIDARG, "IRawGameControllerStatics_add_RawGameControllerAdded failed, hr %#lx\n", hr);

    IRawGameControllerStatics_Release(controller_statics);

    IAgileObject_Release(agile_object);
    IInspectable_Release(inspectable);
    IActivationFactory_Release(factory);

    WindowsDeleteString(str);

    RoUninitialize();
}

static BOOL flat_iid_in_list( const IID *iids, ULONG count, REFIID iid )
{
    ULONG i;

    for (i = 0; i < count; i++)
        if (IsEqualGUID( iids + i, iid )) return TRUE;
    return FALSE;
}

static void flat_check_tracker( void *iface, const char *what )
{
    void *tracker = (void *)0xdeadbeef;
    HRESULT hr;

    hr = IUnknown_QueryInterface( (IUnknown *)iface, &IID_IReferenceTracker_wine, &tracker );
    ok( hr == S_OK && tracker && tracker != (void *)0xdeadbeef,
        "%s: QI IReferenceTracker hr %#lx tracker %p\n", what, hr, tracker );
    if (SUCCEEDED( hr ) && tracker) IUnknown_Release( (IUnknown *)tracker );
}

static void flat_check_bogus( void *iface, const char *what )
{
    static const GUID bogus_iid =
        { 0x9a41c3d2, 0x5e17, 0x4b88, { 0x8a, 0x0c, 0x3d, 0x4e, 0x5f, 0x60, 0x71, 0x82 } };
    void *out = (void *)0xdeadbeef;
    HRESULT hr;

    hr = IUnknown_QueryInterface( (IUnknown *)iface, &bogus_iid, &out );
    ok( hr == E_NOINTERFACE && !out, "%s: QI(bogus) hr %#lx out %p\n", what, hr, out );
}

static IActivationFactory *flat_get_factory( const WCHAR *name )
{
    IActivationFactory *factory = NULL;
    HSTRING str = NULL;
    HRESULT hr;

    hr = WindowsCreateString( name, lstrlenW( name ), &str );
    ok( hr == S_OK, "WindowsCreateString(%s) hr %#lx\n", debugstr_w( name ), hr );
    if (FAILED( hr )) return NULL;

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory, "RoGetActivationFactory(%s) hr %#lx factory %p\n",
        debugstr_w( name ), hr, factory );
    return factory;
}

static void test_flat_objects( void )
{
    IActivationFactory *factory = NULL;
    IGamepadStatics *gamepad_statics = NULL;
    IVectorView_Gamepad *gamepads = NULL;
    IIterable_Gamepad *iterable = NULL;
    IIterator_Gamepad *iterator = NULL;
    IInspectable *instance = NULL, *inspectable = NULL;
    IForceFeedbackEffect *effect = NULL;
    IPeriodicForceEffectFactory *periodic_factory = NULL;
    IPeriodicForceEffect *periodic = NULL;
    IConditionForceEffectFactory *condition_factory = NULL;
    IConditionForceEffect *condition = NULL;
    HSTRING str = NULL;
    IID *iids = NULL;
    ULONG count = 0;
    TrustLevel trust;
    void *obj;
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    /* Gamepad activation factory: flat slot tables, identity and GetIids. */
    factory = flat_get_factory( RuntimeClass_Windows_Gaming_Input_Gamepad );
    if (!factory) { RoUninitialize(); return; }

    inspectable = NULL;
    hr = IActivationFactory_QueryInterface( factory, &IID_IInspectable, (void **)&inspectable );
    ok( hr == S_OK && inspectable == (IInspectable *)factory,
        "factory QI(IInspectable) identity hr %#lx got %p want %p\n", hr, inspectable, factory );
    if (inspectable) IInspectable_Release( inspectable );
    flat_check_bogus( factory, "Gamepad factory" );
    flat_check_tracker( factory, "Gamepad factory" );

    hr = IActivationFactory_GetTrustLevel( factory, &trust );
    ok( hr == S_OK && trust == BaseTrust, "factory GetTrustLevel hr %#lx trust %u\n", hr, trust );

    iids = NULL; count = 0;
    hr = IActivationFactory_GetIids( factory, &count, &iids );
    ok( hr == S_OK && count == 4 && iids, "factory GetIids hr %#lx count %lu\n", hr, count );
    if (hr == S_OK && iids)
    {
        ok( flat_iid_in_list( iids, count, &IID_IActivationFactory ), "factory GetIids lacks IActivationFactory\n" );
        ok( flat_iid_in_list( iids, count, &IID_IGamepadStatics ), "factory GetIids lacks IGamepadStatics\n" );
        ok( flat_iid_in_list( iids, count, &IID_IGamepadStatics2 ), "factory GetIids lacks IGamepadStatics2\n" );
        ok( flat_iid_in_list( iids, count, &IID_ICustomGameControllerFactory ),
            "factory GetIids lacks ICustomGameControllerFactory\n" );
        CoTaskMemFree( iids );
    }

    hr = IActivationFactory_QueryInterface( factory, &IID_IGamepadStatics, (void **)&gamepad_statics );
    ok( hr == S_OK && gamepad_statics, "factory QI IGamepadStatics hr %#lx\n", hr );
    hr = IGamepadStatics_get_Gamepads( gamepad_statics, &gamepads );
    ok( hr == S_OK && gamepads, "get_Gamepads hr %#lx\n", hr );

    iids = NULL; count = 0;
    hr = IVectorView_Gamepad_GetIids( gamepads, &count, &iids );
    ok( hr == S_OK && count == 2 && iids, "vector view GetIids hr %#lx count %lu\n", hr, count );
    if (hr == S_OK && iids)
    {
        ok( flat_iid_in_list( iids, count, &IID_IVectorView_Gamepad ), "view GetIids lacks vector view IID\n" );
        ok( flat_iid_in_list( iids, count, &IID_IIterable_Gamepad ), "view GetIids lacks iterable IID\n" );
        CoTaskMemFree( iids );
    }
    flat_check_tracker( gamepads, "vector view" );

    hr = IVectorView_Gamepad_QueryInterface( gamepads, &IID_IIterable_Gamepad, (void **)&iterable );
    ok( hr == S_OK && iterable, "view QI iterable hr %#lx\n", hr );
    hr = IIterable_Gamepad_First( iterable, &iterator );
    ok( hr == S_OK && iterator, "iterable First hr %#lx\n", hr );

    inspectable = NULL;
    hr = IIterator_Gamepad_QueryInterface( iterator, &IID_IInspectable, (void **)&inspectable );
    ok( hr == S_OK && (void *)inspectable == (void *)iterator,
        "iterator QI IInspectable identity hr %#lx got %p want %p\n", hr, inspectable, iterator );
    if (inspectable) IInspectable_Release( inspectable );

    iids = NULL; count = 0;
    hr = IIterator_Gamepad_GetIids( iterator, &count, &iids );
    ok( hr == S_OK && count == 1 && iids && IsEqualGUID( iids, &IID_IIterator_Gamepad ),
        "iterator GetIids hr %#lx count %lu\n", hr, count );
    if (iids) CoTaskMemFree( iids );
    flat_check_tracker( iterator, "iterator" );

    IIterator_Gamepad_Release( iterator );
    IIterable_Gamepad_Release( iterable );
    IVectorView_Gamepad_Release( gamepads );
    IGamepadStatics_Release( gamepad_statics );
    IActivationFactory_Release( factory );
    factory = NULL;

    /* ConstantForceEffect activation and wrapper/tracker identity. */
    factory = flat_get_factory( RuntimeClass_Windows_Gaming_Input_ForceFeedback_ConstantForceEffect );
    if (factory)
    {
        flat_check_tracker( factory, "ConstantForceEffect factory" );
        hr = IActivationFactory_ActivateInstance( factory, &instance );
        ok( hr == S_OK && instance, "ActivateInstance(ConstantForceEffect) hr %#lx\n", hr );
        if (instance)
        {
            obj = NULL;
            hr = IInspectable_QueryInterface( instance, &IID_IConstantForceEffect, (void **)&obj );
            ok( hr == S_OK && obj == (void *)instance,
                "ConstantForceEffect QI(default) hr %#lx identity %p/%p\n", hr, obj, instance );
            if (SUCCEEDED( hr ) && obj) ((IInspectable *)obj)->lpVtbl->Release( (IInspectable *)obj );

            hr = IInspectable_QueryInterface( instance, &IID_IForceFeedbackEffect, (void **)&effect );
            ok( hr == S_OK && effect, "ConstantForceEffect QI(IForceFeedbackEffect) hr %#lx\n", hr );
            if (effect)
            {
                hr = IForceFeedbackEffect_QueryInterface( effect, &IID_IInspectable, (void **)&inspectable );
                ok( hr == S_OK && inspectable == instance,
                    "IForceFeedbackEffect QI(IInspectable) identity hr %#lx got %p want %p\n",
                    hr, inspectable, instance );
                if (inspectable) IInspectable_Release( inspectable );
                IForceFeedbackEffect_Release( effect );
            }

            iids = NULL; count = 0;
            hr = IInspectable_GetIids( instance, &count, &iids );
            ok( hr == S_OK && count == 1 && iids && IsEqualGUID( iids, &IID_IConstantForceEffect ),
                "ConstantForceEffect GetIids hr %#lx count %lu\n", hr, count );
            if (iids) CoTaskMemFree( iids );

            hr = IInspectable_GetRuntimeClassName( instance, &str );
            ok( hr == S_OK && str &&
                !wcscmp( WindowsGetStringRawBuffer( str, NULL ), RuntimeClass_Windows_Gaming_Input_ForceFeedback_ConstantForceEffect ),
                "ConstantForceEffect RuntimeClassName hr %#lx\n", hr );
            WindowsDeleteString( str ); str = NULL;
            hr = IInspectable_GetTrustLevel( instance, &trust );
            ok( hr == S_OK && trust == BaseTrust, "ConstantForceEffect GetTrustLevel hr %#lx trust %u\n", hr, trust );
            flat_check_tracker( instance, "ConstantForceEffect instance" );
            flat_check_bogus( instance, "ConstantForceEffect instance" );

            IInspectable_Release( instance );
            instance = NULL;
        }
        IActivationFactory_Release( factory );
        factory = NULL;
    }

    /* Periodic and Condition factories build their effect through CreateInstance. */
    factory = flat_get_factory( RuntimeClass_Windows_Gaming_Input_ForceFeedback_PeriodicForceEffect );
    if (factory)
    {
        hr = IActivationFactory_QueryInterface( factory, &IID_IPeriodicForceEffectFactory, (void **)&periodic_factory );
        ok( hr == S_OK && periodic_factory, "PeriodicForceEffect factory QI hr %#lx\n", hr );
        if (periodic_factory)
        {
            effect = NULL;
            hr = IPeriodicForceEffectFactory_CreateInstance( periodic_factory, PeriodicForceEffectKind_SineWave, &effect );
            ok( hr == S_OK && effect, "Periodic CreateInstance hr %#lx\n", hr );
            if (effect)
            {
                hr = IForceFeedbackEffect_QueryInterface( effect, &IID_IPeriodicForceEffect, (void **)&periodic );
                ok( hr == S_OK && periodic, "Periodic effect QI hr %#lx\n", hr );
                if (periodic)
                {
                    inspectable = NULL;
                    hr = IPeriodicForceEffect_QueryInterface( periodic, &IID_IInspectable, (void **)&inspectable );
                    ok( hr == S_OK && (void *)inspectable == (void *)periodic,
                        "Periodic QI(IInspectable) identity hr %#lx\n", hr );
                    if (inspectable) IInspectable_Release( inspectable );
                    IPeriodicForceEffect_Release( periodic );
                }
                IForceFeedbackEffect_Release( effect );
            }
            IPeriodicForceEffectFactory_Release( periodic_factory );
        }
        IActivationFactory_Release( factory );
        factory = NULL;
    }

    factory = flat_get_factory( RuntimeClass_Windows_Gaming_Input_ForceFeedback_ConditionForceEffect );
    if (factory)
    {
        hr = IActivationFactory_QueryInterface( factory, &IID_IConditionForceEffectFactory, (void **)&condition_factory );
        ok( hr == S_OK && condition_factory, "ConditionForceEffect factory QI hr %#lx\n", hr );
        if (condition_factory)
        {
            effect = NULL;
            hr = IConditionForceEffectFactory_CreateInstance( condition_factory, ConditionForceEffectKind_Spring, &effect );
            ok( hr == S_OK && effect, "Condition CreateInstance hr %#lx\n", hr );
            if (effect)
            {
                hr = IForceFeedbackEffect_QueryInterface( effect, &IID_IConditionForceEffect, (void **)&condition );
                ok( hr == S_OK && condition, "Condition effect QI hr %#lx\n", hr );
                if (condition)
                {
                    iids = NULL; count = 0;
                    hr = IConditionForceEffect_GetIids( condition, &count, &iids );
                    ok( hr == S_OK && count == 1 && iids && IsEqualGUID( iids, &IID_IConditionForceEffect ),
                        "Condition GetIids hr %#lx count %lu\n", hr, count );
                    if (iids) CoTaskMemFree( iids );
                    IConditionForceEffect_Release( condition );
                }
                IForceFeedbackEffect_Release( effect );
            }
            IConditionForceEffectFactory_Release( condition_factory );
        }
        IActivationFactory_Release( factory );
        factory = NULL;
    }

    RoUninitialize();
}

START_TEST(input)
{
    test_Gamepad();
    test_RawGameController();
    test_flat_objects();
}
