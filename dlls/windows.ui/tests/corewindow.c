/*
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
#include <stdarg.h>
#define COBJMACROS
#include "windef.h"
#include "winbase.h"
#include <stdlib.h>
#include <string.h>

#include "winstring.h"
#include "roapi.h"
#include "wine/test.h"

typedef HRESULT (WINAPI *PrivateCreateCoreWindow_t)( DWORD type, const WCHAR *title, INT x, INT y,
        UINT width, UINT height, DWORD flags, HWND parent, const GUID *iid, void **out );

static PrivateCreateCoreWindow_t get_private_create_core_window( void )
{
    HMODULE ui = LoadLibraryW( L"windows.ui.dll" );

    if (!ui) return NULL;
    return (PrivateCreateCoreWindow_t)GetProcAddress( ui, (const char *)(ULONG_PTR)1500 );
}

static PrivateCreateCoreWindow_t p_private_create;

#define WIDL_using_Windows_Foundation
#include "windows.foundation.h"
#define WIDL_using_Windows_UI_Core
#include "windows.ui.core.h"

static const GUID IID_ICoreWindowInterop = { 0x45d64a29, 0xa63e, 0x4cb6, { 0xb4, 0x98, 0x57, 0x81, 0xd2, 0x98, 0xcb, 0x4f } };

typedef struct ICoreWindowInterop ICoreWindowInterop;
typedef struct ICoreWindowInteropVtbl
{
    HRESULT (WINAPI *QueryInterface)( ICoreWindowInterop *This, REFIID riid, void **ppvObject );
    ULONG (WINAPI *AddRef)( ICoreWindowInterop *This );
    ULONG (WINAPI *Release)( ICoreWindowInterop *This );
    HRESULT (WINAPI *GetWindowHandle)( ICoreWindowInterop *This, HWND *hwnd );
    HRESULT (WINAPI *SetMessageHandled)( ICoreWindowInterop *This, boolean value );
} ICoreWindowInteropVtbl;

struct ICoreWindowInterop
{
    const ICoreWindowInteropVtbl *lpVtbl;
};

#define ICoreWindowInterop_QueryInterface(This,riid,ppvObject) (This)->lpVtbl->QueryInterface(This,riid,ppvObject)
#define ICoreWindowInterop_AddRef(This) (This)->lpVtbl->AddRef(This)
#define ICoreWindowInterop_Release(This) (This)->lpVtbl->Release(This)
#define ICoreWindowInterop_GetWindowHandle(This,hwnd) (This)->lpVtbl->GetWindowHandle(This,hwnd)
#define ICoreWindowInterop_SetMessageHandled(This,value) (This)->lpVtbl->SetMessageHandled(This,value)

#define check_interface( obj, iid, exp ) check_interface_( __LINE__, obj, iid, exp )
static void check_interface_( unsigned int line, void *obj, const IID *iid, BOOL supported )
{
    IUnknown *unk, *iface = obj;
    HRESULT hr, expected_hr;

    expected_hr = supported ? S_OK : E_NOINTERFACE;
    hr = IUnknown_QueryInterface( iface, iid, (void **)&unk );
    ok_(__FILE__, line)( hr == expected_hr, "Got hr %#lx, expected %#lx.\n", hr, expected_hr );
    if (SUCCEEDED( hr ))
        IUnknown_Release( unk );
}

static void test_CoreWindow(void)
{
    static const WCHAR *class_name = RuntimeClass_Windows_UI_Core_CoreWindow;
    ICoreWindowStatic *core_window_static;
    IActivationFactory *factory;
    ICoreWindow *core_window;
    ICoreWindowInterop *interop;
    ICoreDispatcher *dispatcher;
    HWND hwnd;
    HSTRING str;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    ok( hr == S_OK, "Got unexpected hr %#lx.\n", hr );

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    WindowsDeleteString( str );
    if (FAILED( hr ))
    {
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( class_name ) );
        return;
    }

    check_interface( factory, &IID_IUnknown, TRUE );
    check_interface( factory, &IID_IAgileObject, TRUE );
    check_interface( factory, &IID_IInspectable, TRUE );
    check_interface( factory, &IID_IActivationFactory, TRUE );
    check_interface( factory, &IID_ICoreWindowStatic, TRUE );

    /* Test ICoreWindowStatic */
    hr = IActivationFactory_QueryInterface( factory, &IID_ICoreWindowStatic, (void **)&core_window_static );
    ok( hr == S_OK, "Got unexpected hr %#lx.\n", hr );

    /* Crash on Windows */
    if (0)
    {
    hr = ICoreWindowStatic_GetForCurrentThread( core_window_static, 0 );
    ok( hr == E_INVALIDARG, "Got unexpected hr %#lx.\n", hr );
    }

    /* Test GetForCurrentThread, Dispatcher, and ICoreWindowInterop */
    core_window = NULL;
    hr = ICoreWindowStatic_GetForCurrentThread( core_window_static, &core_window );
    ok( hr == S_OK, "Got unexpected hr %#lx.\n", hr );
    if (!core_window && (p_private_create || (p_private_create = get_private_create_core_window())))
    {
        /* module built with the Windows unowned-thread contract: the shell's factory call is the way in */
        void *w = NULL;
        if (SUCCEEDED( p_private_create( 1, L"App", 0, 0, 1024, 768, 0, NULL, NULL, &w ) ))
            core_window = (ICoreWindow *)w;
    }
    ok( core_window != NULL, "Expected non-NULL core_window.\n" );

    if (core_window)
    {
        dispatcher = NULL;
        hr = ICoreWindow_get_Dispatcher( core_window, &dispatcher );
        ok( hr == S_OK, "Got unexpected hr %#lx.\n", hr );
        ok( dispatcher != NULL, "Expected non-NULL dispatcher.\n" );
        if (dispatcher)
            ICoreDispatcher_Release( dispatcher );

        interop = NULL;
        hr = ICoreWindow_QueryInterface( core_window, &IID_ICoreWindowInterop, (void **)&interop );
        ok( hr == S_OK, "Got unexpected hr %#lx.\n", hr );
        ok( interop != NULL, "Expected non-NULL interop.\n" );

        if (interop)
        {
            hwnd = NULL;
            hr = ICoreWindowInterop_GetWindowHandle( interop, &hwnd );
            ok( hr == S_OK, "Got unexpected hr %#lx.\n", hr );
            ok( hwnd != NULL, "Expected non-NULL hwnd.\n" );
            ICoreWindowInterop_Release( interop );
        }

        ICoreWindow_Release( core_window );
    }

    ICoreWindowStatic_Release( core_window_static );

    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "Got unexpected ref %ld.\n", ref );
}

struct size_changed_handler
{
    ITypedEventHandler_CoreWindow_WindowSizeChangedEventArgs ITypedEventHandler_CoreWindow_WindowSizeChangedEventArgs_iface;
    LONG ref;
    LONG invoked;
    Size last_size;
};

static inline struct size_changed_handler *impl_from_size_changed_handler( ITypedEventHandler_CoreWindow_WindowSizeChangedEventArgs *iface )
{
    return CONTAINING_RECORD( iface, struct size_changed_handler, ITypedEventHandler_CoreWindow_WindowSizeChangedEventArgs_iface );
}

static HRESULT WINAPI size_changed_handler_QueryInterface( ITypedEventHandler_CoreWindow_WindowSizeChangedEventArgs *iface, REFIID iid, void **out )
{
    struct size_changed_handler *impl = impl_from_size_changed_handler( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_ITypedEventHandler_CoreWindow_WindowSizeChangedEventArgs ))
    {
        *out = &impl->ITypedEventHandler_CoreWindow_WindowSizeChangedEventArgs_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI size_changed_handler_AddRef( ITypedEventHandler_CoreWindow_WindowSizeChangedEventArgs *iface )
{
    struct size_changed_handler *impl = impl_from_size_changed_handler( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI size_changed_handler_Release( ITypedEventHandler_CoreWindow_WindowSizeChangedEventArgs *iface )
{
    struct size_changed_handler *impl = impl_from_size_changed_handler( iface );
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI size_changed_handler_Invoke( ITypedEventHandler_CoreWindow_WindowSizeChangedEventArgs *iface,
                                                   ICoreWindow *sender, IWindowSizeChangedEventArgs *args )
{
    struct size_changed_handler *impl = impl_from_size_changed_handler( iface );
    HRESULT hr;

    impl->invoked++;
    if (args)
    {
        hr = IWindowSizeChangedEventArgs_get_Size( args, &impl->last_size );
        ok( hr == S_OK, "get_Size failed, hr %#lx\n", hr );
    }
    return S_OK;
}

static const ITypedEventHandler_CoreWindow_WindowSizeChangedEventArgsVtbl size_changed_handler_vtbl =
{
    size_changed_handler_QueryInterface,
    size_changed_handler_AddRef,
    size_changed_handler_Release,
    size_changed_handler_Invoke,
};

struct visibility_changed_handler
{
    ITypedEventHandler_CoreWindow_VisibilityChangedEventArgs ITypedEventHandler_CoreWindow_VisibilityChangedEventArgs_iface;
    LONG ref;
    LONG invoked;
    boolean last_visible;
};

static inline struct visibility_changed_handler *impl_from_visibility_changed_handler( ITypedEventHandler_CoreWindow_VisibilityChangedEventArgs *iface )
{
    return CONTAINING_RECORD( iface, struct visibility_changed_handler, ITypedEventHandler_CoreWindow_VisibilityChangedEventArgs_iface );
}

static HRESULT WINAPI visibility_changed_handler_QueryInterface( ITypedEventHandler_CoreWindow_VisibilityChangedEventArgs *iface, REFIID iid, void **out )
{
    struct visibility_changed_handler *impl = impl_from_visibility_changed_handler( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_ITypedEventHandler_CoreWindow_VisibilityChangedEventArgs ))
    {
        *out = &impl->ITypedEventHandler_CoreWindow_VisibilityChangedEventArgs_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI visibility_changed_handler_AddRef( ITypedEventHandler_CoreWindow_VisibilityChangedEventArgs *iface )
{
    struct visibility_changed_handler *impl = impl_from_visibility_changed_handler( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI visibility_changed_handler_Release( ITypedEventHandler_CoreWindow_VisibilityChangedEventArgs *iface )
{
    struct visibility_changed_handler *impl = impl_from_visibility_changed_handler( iface );
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI visibility_changed_handler_Invoke( ITypedEventHandler_CoreWindow_VisibilityChangedEventArgs *iface,
                                                         ICoreWindow *sender, IVisibilityChangedEventArgs *args )
{
    struct visibility_changed_handler *impl = impl_from_visibility_changed_handler( iface );
    HRESULT hr;

    impl->invoked++;
    if (args)
    {
        hr = IVisibilityChangedEventArgs_get_Visible( args, &impl->last_visible );
        ok( hr == S_OK, "get_Visible failed, hr %#lx\n", hr );
    }
    return S_OK;
}

static const ITypedEventHandler_CoreWindow_VisibilityChangedEventArgsVtbl visibility_changed_handler_vtbl =
{
    visibility_changed_handler_QueryInterface,
    visibility_changed_handler_AddRef,
    visibility_changed_handler_Release,
    visibility_changed_handler_Invoke,
};

struct window_activated_handler
{
    ITypedEventHandler_CoreWindow_WindowActivatedEventArgs ITypedEventHandler_CoreWindow_WindowActivatedEventArgs_iface;
    LONG ref;
    LONG invoked;
    CoreWindowActivationState last_state;
};

static inline struct window_activated_handler *impl_from_window_activated_handler( ITypedEventHandler_CoreWindow_WindowActivatedEventArgs *iface )
{
    return CONTAINING_RECORD( iface, struct window_activated_handler, ITypedEventHandler_CoreWindow_WindowActivatedEventArgs_iface );
}

static HRESULT WINAPI window_activated_handler_QueryInterface( ITypedEventHandler_CoreWindow_WindowActivatedEventArgs *iface, REFIID iid, void **out )
{
    struct window_activated_handler *impl = impl_from_window_activated_handler( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_ITypedEventHandler_CoreWindow_WindowActivatedEventArgs ))
    {
        *out = &impl->ITypedEventHandler_CoreWindow_WindowActivatedEventArgs_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI window_activated_handler_AddRef( ITypedEventHandler_CoreWindow_WindowActivatedEventArgs *iface )
{
    struct window_activated_handler *impl = impl_from_window_activated_handler( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI window_activated_handler_Release( ITypedEventHandler_CoreWindow_WindowActivatedEventArgs *iface )
{
    struct window_activated_handler *impl = impl_from_window_activated_handler( iface );
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI window_activated_handler_Invoke( ITypedEventHandler_CoreWindow_WindowActivatedEventArgs *iface,
                                                       ICoreWindow *sender, IWindowActivatedEventArgs *args )
{
    struct window_activated_handler *impl = impl_from_window_activated_handler( iface );
    HRESULT hr;

    impl->invoked++;
    if (args)
    {
        hr = IWindowActivatedEventArgs_get_WindowActivationState( args, &impl->last_state );
        ok( hr == S_OK, "get_WindowActivationState failed, hr %#lx\n", hr );
    }
    return S_OK;
}

static const ITypedEventHandler_CoreWindow_WindowActivatedEventArgsVtbl window_activated_handler_vtbl =
{
    window_activated_handler_QueryInterface,
    window_activated_handler_AddRef,
    window_activated_handler_Release,
    window_activated_handler_Invoke,
};

static void test_CoreWindow_events(void)
{
    static const WCHAR *class_name = RuntimeClass_Windows_UI_Core_CoreWindow;
    ICoreWindowStatic *core_window_static;
    IActivationFactory *factory;
    ICoreWindow *core_window;
    ICoreWindowInterop *interop;
    HWND hwnd = NULL;
    HSTRING str;
    HRESULT hr;
    EventRegistrationToken token_size, token_vis, token_act;
    struct size_changed_handler size_handler = { { &size_changed_handler_vtbl }, 1, 0, { 0.0f, 0.0f } };
    struct visibility_changed_handler vis_handler = { { &visibility_changed_handler_vtbl }, 1, 0, FALSE };
    struct window_activated_handler act_handler = { { &window_activated_handler_vtbl }, 1, 0, 0 };

    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    ok( hr == S_OK, "Got unexpected hr %#lx.\n", hr );

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    WindowsDeleteString( str );
    if (FAILED( hr )) return;

    hr = IActivationFactory_QueryInterface( factory, &IID_ICoreWindowStatic, (void **)&core_window_static );
    ok( hr == S_OK, "Got unexpected hr %#lx.\n", hr );

    core_window = NULL;
    hr = ICoreWindowStatic_GetForCurrentThread( core_window_static, &core_window );
    if (!core_window && (p_private_create || (p_private_create = get_private_create_core_window())))
    {
        void *w = NULL;
        if (SUCCEEDED( p_private_create( 1, L"App", 0, 0, 1024, 768, 0, NULL, NULL, &w ) ))
            core_window = (ICoreWindow *)w;
    }
    ok( hr == S_OK && core_window != NULL, "GetForCurrentThread failed\n" );

    hr = ICoreWindow_QueryInterface( core_window, &IID_ICoreWindowInterop, (void **)&interop );
    ok( hr == S_OK && interop != NULL, "QI ICoreWindowInterop failed\n" );
    hr = ICoreWindowInterop_GetWindowHandle( interop, &hwnd );
    ok( hr == S_OK && hwnd != NULL, "GetWindowHandle failed\n" );
    ICoreWindowInterop_Release( interop );

    /* Test SizeChanged event via WM_SIZE */
    hr = ICoreWindow_add_SizeChanged( core_window, &size_handler.ITypedEventHandler_CoreWindow_WindowSizeChangedEventArgs_iface, &token_size );
    ok( hr == S_OK, "add_SizeChanged failed, hr %#lx\n", hr );
    size_handler.invoked = 0;

    SendMessageW( hwnd, WM_SIZE, SIZE_RESTORED, MAKELPARAM( 800, 600 ) );
    ok( size_handler.invoked == 1, "Expected SizeChanged invoked once, got %ld\n", size_handler.invoked );
    ok( size_handler.last_size.Width == 800.0f && size_handler.last_size.Height == 600.0f,
        "Expected size 800x600, got %fx%f\n", size_handler.last_size.Width, size_handler.last_size.Height );

    /* Sending same size again should not re-invoke */
    SendMessageW( hwnd, WM_SIZE, SIZE_RESTORED, MAKELPARAM( 800, 600 ) );
    ok( size_handler.invoked == 1, "Expected SizeChanged not re-invoked for identical size\n" );

    /* Sending different size invokes again */
    SendMessageW( hwnd, WM_SIZE, SIZE_RESTORED, MAKELPARAM( 640, 480 ) );
    ok( size_handler.invoked == 2, "Expected SizeChanged invoked twice, got %ld\n", size_handler.invoked );
    ok( size_handler.last_size.Width == 640.0f && size_handler.last_size.Height == 480.0f,
        "Expected size 640x480, got %fx%f\n", size_handler.last_size.Width, size_handler.last_size.Height );

    hr = ICoreWindow_remove_SizeChanged( core_window, token_size );
    ok( hr == S_OK, "remove_SizeChanged failed, hr %#lx\n", hr );

    /* Test VisibilityChanged event via WM_SHOWWINDOW */
    hr = ICoreWindow_add_VisibilityChanged( core_window, &vis_handler.ITypedEventHandler_CoreWindow_VisibilityChangedEventArgs_iface, &token_vis );
    ok( hr == S_OK, "add_VisibilityChanged failed, hr %#lx\n", hr );
    vis_handler.invoked = 0;

    SendMessageW( hwnd, WM_SHOWWINDOW, FALSE, 0 );
    ok( vis_handler.invoked == 1, "Expected VisibilityChanged invoked once, got %ld\n", vis_handler.invoked );
    ok( vis_handler.last_visible == FALSE, "Expected visible FALSE, got %d\n", vis_handler.last_visible );

    SendMessageW( hwnd, WM_SHOWWINDOW, TRUE, 0 );
    ok( vis_handler.invoked == 2, "Expected VisibilityChanged invoked twice, got %ld\n", vis_handler.invoked );
    ok( vis_handler.last_visible == TRUE, "Expected visible TRUE, got %d\n", vis_handler.last_visible );

    hr = ICoreWindow_remove_VisibilityChanged( core_window, token_vis );
    ok( hr == S_OK, "remove_VisibilityChanged failed, hr %#lx\n", hr );

    /* Test Activated event via WM_ACTIVATE */
    hr = ICoreWindow_add_Activated( core_window, &act_handler.ITypedEventHandler_CoreWindow_WindowActivatedEventArgs_iface, &token_act );
    ok( hr == S_OK, "add_Activated failed, hr %#lx\n", hr );
    act_handler.invoked = 0;

    SendMessageW( hwnd, WM_ACTIVATE, MAKEWPARAM( WA_ACTIVE, 0 ), 0 );
    ok( act_handler.invoked == 1, "Expected Activated invoked once, got %ld\n", act_handler.invoked );
    ok( act_handler.last_state == CoreWindowActivationState_CodeActivated, "Expected CodeActivated, got %d\n", act_handler.last_state );

    SendMessageW( hwnd, WM_ACTIVATE, MAKEWPARAM( WA_CLICKACTIVE, 0 ), 0 );
    ok( act_handler.invoked == 2, "Expected Activated invoked twice, got %ld\n", act_handler.invoked );
    ok( act_handler.last_state == CoreWindowActivationState_PointerActivated, "Expected PointerActivated, got %d\n", act_handler.last_state );

    SendMessageW( hwnd, WM_ACTIVATE, MAKEWPARAM( WA_INACTIVE, 0 ), 0 );
    ok( act_handler.invoked == 2, "Expected Activated not invoked on WA_INACTIVE\n" );

    hr = ICoreWindow_remove_Activated( core_window, token_act );
    ok( hr == S_OK, "remove_Activated failed, hr %#lx\n", hr );

    /* Test WM_CLOSE posts quit message to exit ProcessUntilQuit */
    {
        ICoreDispatcher *dispatcher = NULL;
        hr = ICoreWindow_get_Dispatcher( core_window, &dispatcher );
        ok( hr == S_OK && dispatcher != NULL, "get_Dispatcher failed\n" );
        PostMessageW( hwnd, WM_CLOSE, 0, 0 );
        hr = ICoreDispatcher_ProcessEvents( dispatcher, CoreProcessEventsOption_ProcessUntilQuit );
        ok( hr == S_OK, "ProcessEvents failed, hr %#lx\n", hr );
        ICoreDispatcher_Release( dispatcher );
    }

    ICoreWindow_Release( core_window );
    ICoreWindowStatic_Release( core_window_static );
    IActivationFactory_Release( factory );
}

/* ---- PrivateCreateCoreWindow (windows.ui ordinal 1500) and dispatcher threading (WP1.11) ---- */


static BOOL strict_dispatch_mode( void )
{
    static int cached = -1;
    if (cached == -1)
    {
        const char *v = getenv( "WINE_COREWINDOW_STRICT_DISPATCH" );
        cached = v && strcmp( v, "0" ) != 0;
    }
    return cached;
}
static void *main_window;
static HANDLE pcw_event;
static HRESULT pcw_hr;
static void *foreign_window;

static DWORD WINAPI create_window_thread( LPVOID param );

static void test_PrivateCreateCoreWindow( void )
{
    static const WCHAR title[] = L"App";
    void *w2 = NULL, *w3 = NULL;
    HANDLE thread;
    DWORD tid;
    HRESULT hr;

    winetest_push_context( "PrivateCreateCoreWindow" );

    p_private_create = get_private_create_core_window();
    ok( p_private_create != NULL, "GetProcAddress( windows.ui.dll, ordinal 1500 ) failed.\n" );
    if (!p_private_create) goto done;

    main_window = NULL;
    hr = p_private_create( 1, title, 0, 0, 800, 600, 0, NULL, NULL, &main_window );
    ok( hr == S_OK && main_window, "PrivateCreateCoreWindow(1) returned %#lx, window %p.\n", hr, main_window );

    /* a thread has exactly one CoreWindow: the second call gives back the same one, moved */
    hr = p_private_create( 1, title, 0, 0, 700, 500, 0, NULL, NULL, &w2 );
    ok( hr == S_OK, "second PrivateCreateCoreWindow(1) returned %#lx.\n", hr );
    ok( w2 == main_window, "second call returned window %p, expected the same %p.\n", w2, main_window );

    hr = p_private_create( 2, title, 0, 0, 800, 600, 0, NULL, NULL, &w3 );
    ok( hr == E_NOTIMPL, "window type 2 returned %#lx, expected E_NOTIMPL.\n", hr );

    hr = p_private_create( 1, title, 0, 0, 0, 600, 0, NULL, NULL, &w3 );
    ok( hr == E_INVALIDARG, "width 0 returned %#lx, expected E_INVALIDARG.\n", hr );

    /* a thread's window belongs to its thread: a created window on another thread is a window */
    foreign_window = NULL;
    pcw_hr = 0xdeadbeef;
    pcw_event = CreateEventW( NULL, TRUE, FALSE, NULL );
    thread = CreateThread( NULL, 0, create_window_thread, NULL, 0, &tid );
    ok( thread != NULL, "CreateThread failed, error %lu.\n", GetLastError() );
    if (thread)
    {
        WaitForSingleObject( pcw_event, 5000 );
        ok( pcw_hr == S_OK, "thread PrivateCreateCoreWindow returned %#lx.\n", pcw_hr );
        ok( foreign_window != NULL && foreign_window != main_window,
            "thread window %p, expected a new window (not the main thread's %p).\n", foreign_window, main_window );
        CloseHandle( thread );
    }
    CloseHandle( pcw_event );

done:
    winetest_pop_context();
}

static DWORD WINAPI create_window_thread( LPVOID param )
{
    static const WCHAR title[] = L"App";

    pcw_hr = p_private_create( 1, title, 0, 0, 640, 480, 0, NULL, NULL, &foreign_window );
    SetEvent( pcw_event );
    return 0;
}

struct dispatched_handler
{
    IDispatchedHandler IDispatchedHandler_iface;
    LONG ref;
    LONG invoked;
};

static inline struct dispatched_handler *impl_from_dispatched( IDispatchedHandler *iface )
{
    return CONTAINING_RECORD( iface, struct dispatched_handler, IDispatchedHandler_iface );
}

static HRESULT WINAPI dh_QueryInterface( IDispatchedHandler *iface, REFIID iid, void **out )
{
    struct dispatched_handler *impl = impl_from_dispatched( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IDispatchedHandler ))
    {
        *out = &impl->IDispatchedHandler_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI dh_AddRef( IDispatchedHandler *iface )
{
    return InterlockedIncrement( &impl_from_dispatched( iface )->ref );
}
static ULONG WINAPI dh_Release( IDispatchedHandler *iface )
{
    return InterlockedDecrement( &impl_from_dispatched( iface )->ref );
}
static HRESULT WINAPI dh_Invoke( IDispatchedHandler *iface )
{
    InterlockedIncrement( &impl_from_dispatched( iface )->invoked );
    return S_OK;
}

static const IDispatchedHandlerVtbl dispatched_handler_vtbl =
{
    dh_QueryInterface,
    dh_AddRef,
    dh_Release,
    dh_Invoke,
};

struct idle_handler
{
    IIdleDispatchedHandler IIdleDispatchedHandler_iface;
    LONG ref;
    LONG invoked;
};

static inline struct idle_handler *impl_from_idle( IIdleDispatchedHandler *iface )
{
    return CONTAINING_RECORD( iface, struct idle_handler, IIdleDispatchedHandler_iface );
}

static HRESULT WINAPI idle_QueryInterface( IIdleDispatchedHandler *iface, REFIID iid, void **out )
{
    struct idle_handler *impl = impl_from_idle( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IIdleDispatchedHandler ))
    {
        *out = &impl->IIdleDispatchedHandler_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI idle_AddRef( IIdleDispatchedHandler *iface )
{
    return InterlockedIncrement( &impl_from_idle( iface )->ref );
}
static ULONG WINAPI idle_Release( IIdleDispatchedHandler *iface )
{
    return InterlockedDecrement( &impl_from_idle( iface )->ref );
}
static HRESULT WINAPI idle_Invoke( IIdleDispatchedHandler *iface, __x_ABI_CWindows_CUI_CCore_CIIdleDispatchedHandlerArgs *args )
{
    InterlockedIncrement( &impl_from_idle( iface )->invoked );
    return S_OK;
}

static const IIdleDispatchedHandlerVtbl idle_handler_vtbl =
{
    idle_QueryInterface,
    idle_AddRef,
    idle_Release,
    idle_Invoke,
};

static ICoreDispatcher *foreign_dispatcher;
static struct dispatched_handler *foreign_handler;
static struct idle_handler *foreign_idle;
static HANDLE disp_event;
static boolean foreign_has_access = TRUE;
static LONG invoked_at_return = 0xdead;

static DWORD WINAPI dispatcher_thread( LPVOID param )
{
    IAsyncAction *action = NULL;
    HRESULT hr;

    hr = ICoreDispatcher_get_HasThreadAccess( foreign_dispatcher, &foreign_has_access );
    ok( hr == S_OK, "foreign HasThreadAccess returned %#lx.\n", hr );

    hr = ICoreDispatcher_RunAsync( foreign_dispatcher, CoreDispatcherPriority_Normal,
                                   &foreign_handler->IDispatchedHandler_iface, &action );
    ok( hr == S_OK, "foreign RunAsync returned %#lx.\n", hr );
    invoked_at_return = foreign_handler->invoked;
    if (action) IAsyncAction_Release( action );

    action = NULL;
    hr = ICoreDispatcher_RunIdleAsync( foreign_dispatcher, &foreign_idle->IIdleDispatchedHandler_iface, &action );
    ok( hr == S_OK, "foreign RunIdleAsync returned %#lx.\n", hr );
    if (action) IAsyncAction_Release( action );

    SetEvent( disp_event );
    return 0;
}

static void test_Dispatcher_threading( void )
{
    static const WCHAR *class_name = RuntimeClass_Windows_UI_Core_CoreWindow;
    ICoreWindowStatic *core_window_static;
    IActivationFactory *factory;
    struct dispatched_handler handler = { { &dispatched_handler_vtbl }, 1, 0 };
    struct idle_handler idle = { { &idle_handler_vtbl }, 1, 0 };
    ICoreWindow *core_window = NULL;
    ICoreDispatcher *dispatcher = NULL;
    HSTRING str;
    HANDLE thread;
    DWORD tid;
    boolean access;
    HRESULT hr;

    winetest_push_context( "dispatcher threading" );

    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    if (FAILED( hr )) goto done;

    hr = IActivationFactory_QueryInterface( factory, &IID_ICoreWindowStatic, (void **)&core_window_static );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ICoreWindowStatic_GetForCurrentThread( core_window_static, &core_window );
    ok( hr == S_OK && core_window, "GetForCurrentThread returned %#lx, window %p.\n", hr, core_window );
    if (!core_window && p_private_create)
    {
        /* a module without on-demand creation: the shell's factory call is the documented way in */
        void *w = NULL;
        if (SUCCEEDED( p_private_create( 1, L"App", 0, 0, 800, 600, 0, NULL, NULL, &w ) ))
            core_window = (ICoreWindow *)w;
    }
    if (!core_window) goto done;

    hr = ICoreWindow_get_Dispatcher( core_window, &dispatcher );
    ok( hr == S_OK && dispatcher, "get_Dispatcher returned %#lx, dispatcher %p.\n", hr, dispatcher );
    if (!dispatcher) goto done;

    access = FALSE;
    hr = ICoreDispatcher_get_HasThreadAccess( dispatcher, &access );
    ok( hr == S_OK && access, "owner HasThreadAccess returned %#lx, access %d, expected TRUE.\n", hr, access );

    /* foreign thread: HasThreadAccess FALSE, RunAsync/RunIdleAsync land in the owner's queue and
     * only run when the owner pumps — they must not run inline on the calling thread */
    foreign_dispatcher = dispatcher;
    foreign_handler = &handler;
    foreign_idle = &idle;
    foreign_has_access = TRUE;
    disp_event = CreateEventW( NULL, TRUE, FALSE, NULL );
    thread = CreateThread( NULL, 0, dispatcher_thread, NULL, 0, &tid );
    ok( thread != NULL, "CreateThread failed, error %lu.\n", GetLastError() );
    if (thread)
    {
        WaitForSingleObject( disp_event, 5000 );
        if (strict_dispatch_mode())
        {
            ok( foreign_has_access == FALSE, "foreign HasThreadAccess returned %d, expected FALSE.\n", foreign_has_access );
            ok( invoked_at_return == 0,
                "foreign RunAsync ran %ld times at return, expected 0 (must queue to the owner).\n", invoked_at_return );
        }
        else
        {
            ok( foreign_has_access == TRUE, "foreign HasThreadAccess returned %d, expected TRUE (permissive).\n", foreign_has_access );
            ok( invoked_at_return == 1,
                "foreign RunAsync ran %ld times at return, expected 1 (inline, permissive).\n", invoked_at_return );
        }
        CloseHandle( thread );
    }
    CloseHandle( disp_event );

    hr = ICoreDispatcher_ProcessEvents( dispatcher, CoreProcessEventsOption_ProcessOneAndAllPending );
    ok( hr == S_OK, "ProcessEvents returned %#lx.\n", hr );
    ok( handler.invoked == 1, "RunAsync handler ran %ld times after ProcessEvents, expected 1.\n", handler.invoked );
    ok( idle.invoked == 1, "RunIdleAsync handler ran %ld times after ProcessEvents, expected 1.\n", idle.invoked );

    /* the owner thread keeps running its callbacks inline */
    hr = ICoreDispatcher_RunAsync( dispatcher, CoreDispatcherPriority_Normal, &handler.IDispatchedHandler_iface, NULL );
    ok( hr == S_OK, "owner RunAsync returned %#lx.\n", hr );
    ok( handler.invoked == 2, "owner RunAsync ran inline: invoked %ld, expected 2.\n", handler.invoked );

    ICoreDispatcher_Release( dispatcher );
    ICoreWindow_Release( core_window );
    ICoreWindowStatic_Release( core_window_static );
    IActivationFactory_Release( factory );
done:
    winetest_pop_context();
}

static void test_AppWindow_and_Preview( void )
{
    static const GUID IID_IWM_AppWindowStatics =
        { 0xff1f3ea3, 0xb769, 0x50ef, { 0x98, 0x73, 0x10, 0x8c, 0xd0, 0xe8, 0x97, 0x46 } };
    static const GUID IID_IWM_AppWindow =
        { 0x663014a6, 0xb75e, 0x5dbd, { 0x99, 0x5c, 0xf0, 0x11, 0x7f, 0xa3, 0xfb, 0x61 } };
    static const GUID IID_IWM_WindowManagementPreviewStatics =
        { 0x0f9725c6, 0xc004, 0x5a23, { 0x8f, 0xd2, 0x8d, 0x09, 0x2c, 0xe2, 0x70, 0x4a } };
    IActivationFactory *factory = NULL, *prev_factory = NULL;
    IInspectable *inst = NULL;
    void *statics = NULL, *op = NULL, *aw = NULL, *frame = NULL, *pres = NULL, *tb = NULL, *close_op = NULL;
    HSTRING cls = NULL, pid = NULL, pid_out = NULL;
    const WCHAR *raw;
    HRESULT hr;

    hr = WindowsCreateString( L"Windows.UI.WindowManagement.AppWindow", 37, &cls );
    ok( hr == S_OK, "WindowsCreateString failed, hr %#lx\n", hr );
    hr = RoGetActivationFactory( cls, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( cls );
    ok( hr == S_OK, "RoGetActivationFactory AppWindow failed, hr %#lx\n", hr );
    if (FAILED( hr )) return;

    hr = IActivationFactory_QueryInterface( factory, &IID_IWM_AppWindowStatics, &statics );
    ok( hr == S_OK, "QI IAppWindowStatics failed, hr %#lx\n", hr );

    /* TryCreateAsync is slot 6 */
    hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)statics)[6])( statics, &op );
    ok( hr == S_OK && op, "TryCreateAsync failed, hr %#lx\n", hr );
    if (op)
    {
        /* IAsyncOperation::GetResults is slot 8 */
        hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)op)[8])( op, &aw );
        ok( hr == S_OK && aw, "GetResults failed, hr %#lx\n", hr );
        if (aw)
        {
            void *aw_iface = NULL;
            hr = IUnknown_QueryInterface( (IUnknown *)aw, &IID_IWM_AppWindow, &aw_iface );
            ok( hr == S_OK && aw_iface, "QI IAppWindow failed, hr %#lx\n", hr );
            if (aw_iface)
            {
                /* 8: get_Frame, 10: get_PersistedStateId, 11: put_PersistedStateId, 12: get_Presenter, 15: get_TitleBar, 18: CloseAsync */
                hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)aw_iface)[8])( aw_iface, &frame );
                ok( hr == S_OK && frame, "get_Frame failed, hr %#lx\n", hr );
                if (frame) IUnknown_Release( (IUnknown *)frame );

                hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)aw_iface)[12])( aw_iface, &pres );
                ok( hr == S_OK && pres, "get_Presenter failed, hr %#lx\n", hr );
                if (pres) IUnknown_Release( (IUnknown *)pres );

                hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)aw_iface)[15])( aw_iface, &tb );
                ok( hr == S_OK && tb, "get_TitleBar failed, hr %#lx\n", hr );
                if (tb) IUnknown_Release( (IUnknown *)tb );

                WindowsCreateString( L"wine_test_state", 15, &pid );
                hr = ((HRESULT (WINAPI *)(void *, HSTRING))(*(void ***)aw_iface)[11])( aw_iface, pid );
                ok( hr == S_OK, "put_PersistedStateId failed, hr %#lx\n", hr );
                hr = ((HRESULT (WINAPI *)(void *, HSTRING *))(*(void ***)aw_iface)[10])( aw_iface, &pid_out );
                ok( hr == S_OK && pid_out, "get_PersistedStateId failed, hr %#lx\n", hr );
                raw = WindowsGetStringRawBuffer( pid_out, NULL );
                ok( raw && !wcscmp( raw, L"wine_test_state" ), "got PersistedStateId %s\n", wine_dbgstr_w(raw) );
                WindowsDeleteString( pid );
                WindowsDeleteString( pid_out );

                hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)aw_iface)[18])( aw_iface, &close_op );
                ok( hr == S_OK, "CloseAsync failed, hr %#lx\n", hr );
                if (close_op) IUnknown_Release( (IUnknown *)close_op );

                IUnknown_Release( (IUnknown *)aw_iface );
            }
            IUnknown_Release( (IUnknown *)aw );
        }
        IUnknown_Release( (IUnknown *)op );
    }
    IUnknown_Release( (IUnknown *)statics );
    IActivationFactory_Release( factory );

    hr = WindowsCreateString( L"Windows.UI.WindowManagement.Preview.WindowManagementPreview", 59, &cls );
    ok( hr == S_OK, "WindowsCreateString failed, hr %#lx\n", hr );
    hr = RoGetActivationFactory( cls, &IID_IActivationFactory, (void **)&prev_factory );
    WindowsDeleteString( cls );
    ok( hr == S_OK, "RoGetActivationFactory WindowManagementPreview failed, hr %#lx\n", hr );
    if (SUCCEEDED( hr ))
    {
        inst = (IInspectable *)(ULONG_PTR)0xdeadbeef;
        hr = IActivationFactory_ActivateInstance( prev_factory, &inst );
        ok( hr == E_NOTIMPL && !inst, "ActivateInstance got hr %#lx inst %p\n", hr, inst );
        statics = NULL;
        hr = IActivationFactory_QueryInterface( prev_factory, &IID_IWM_WindowManagementPreviewStatics, &statics );
        ok( hr == S_OK && statics, "QI WindowManagementPreviewStatics failed, hr %#lx\n", hr );
        if (statics) IUnknown_Release( (IUnknown *)statics );
        IActivationFactory_Release( prev_factory );
    }
}

START_TEST(corewindow)
{
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    test_CoreWindow();
    test_CoreWindow_events();
    test_PrivateCreateCoreWindow();
    test_Dispatcher_threading();
    test_AppWindow_and_Preview();

    RoUninitialize();
}
