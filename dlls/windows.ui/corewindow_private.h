/* WinRT Windows.UI.Core.CoreWindow Internal Declarations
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

#ifndef __WINE_WINDOWS_UI_COREWINDOW_PRIVATE_H
#define __WINE_WINDOWS_UI_COREWINDOW_PRIVATE_H

#include "private.h"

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

/* WindowServer's navigation client property, private, named from CoreUIComponents' symbols. Windows
 * puts the shell's INavigationClient on a CoreWindow when its window factory makes the window; a
 * view whose window has none fails CoreApplicationView::PrepareToActivateAsync with E_NOTIMPL, so
 * the activation never reaches the app. wineuwp's in-process broker puts its stand-in client here
 * (dlls/wineuwp/navigation.c). */
typedef struct ICoreWindowNavigation ICoreWindowNavigation;
typedef struct ICoreWindowNavigationVtbl
{
    HRESULT (WINAPI *QueryInterface)( ICoreWindowNavigation *This, REFIID riid, void **ppvObject );
    ULONG (WINAPI *AddRef)( ICoreWindowNavigation *This );
    ULONG (WINAPI *Release)( ICoreWindowNavigation *This );
    HRESULT (WINAPI *GetIids)( ICoreWindowNavigation *This, ULONG *count, IID **iids );
    HRESULT (WINAPI *GetRuntimeClassName)( ICoreWindowNavigation *This, HSTRING *name );
    HRESULT (WINAPI *GetTrustLevel)( ICoreWindowNavigation *This, TrustLevel *level );
    HRESULT (WINAPI *get_NavigationClient)( ICoreWindowNavigation *This, IUnknown **client );
    HRESULT (WINAPI *put_NavigationClient)( ICoreWindowNavigation *This, IUnknown *client );
} ICoreWindowNavigationVtbl;

struct ICoreWindowNavigation
{
    const ICoreWindowNavigationVtbl *lpVtbl;
};

/* The shell's window client adapter property (ICoreWindowAdapterInterop), installed with
 * SetWindowClientAdapter. On Windows this is CoreUIComponents' NavigationClientWindowClientAdapter,
 * and Windows.UI's WindowServer hands its sub-adapters to twinapi.appcore. This module's builtins
 * read none of them, so the getters answer NULL — the state a window with no adapter is in — and the
 * adapter itself is kept for whoever asks. */
typedef struct ICoreWindowAdapterInterop ICoreWindowAdapterInterop;
typedef struct ICoreWindowAdapterInteropVtbl
{
    HRESULT (WINAPI *QueryInterface)( ICoreWindowAdapterInterop *This, REFIID riid, void **ppvObject );
    ULONG (WINAPI *AddRef)( ICoreWindowAdapterInterop *This );
    ULONG (WINAPI *Release)( ICoreWindowAdapterInterop *This );
    HRESULT (WINAPI *GetIids)( ICoreWindowAdapterInterop *This, ULONG *count, IID **iids );
    HRESULT (WINAPI *GetRuntimeClassName)( ICoreWindowAdapterInterop *This, HSTRING *name );
    HRESULT (WINAPI *GetTrustLevel)( ICoreWindowAdapterInterop *This, TrustLevel *level );
    void *sub_adapters[7];  /* app activation, display, frame, positioner, presenter, title bar ... */
    HRESULT (WINAPI *SetWindowClientAdapter)( ICoreWindowAdapterInterop *This, IUnknown *adapter );
} ICoreWindowAdapterInteropVtbl;

struct ICoreWindowAdapterInterop
{
    const ICoreWindowAdapterInteropVtbl *lpVtbl;
};

struct core_window_weakref;

struct core_window
{
    ICoreWindow ICoreWindow_iface;
    ICoreWindowInterop ICoreWindowInterop_iface;
    ICoreWindowNavigation ICoreWindowNavigation_iface;
    ICoreWindowAdapterInterop ICoreWindowAdapterInterop_iface;
    const void *IWeakReferenceSource_iface;
    IInspectable dummy_iface;
    struct core_window_weakref *weakref;
    ICoreDispatcher *dispatcher;
    IUnknown *navigation_client;
    IUnknown *window_client_adapter;
    HWND hwnd;
    HWND csd_overlay_hwnd;
    struct winrt_obj core;
    float width;
    float height;
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CVisibilityChangedEventArgs *visibility_changed_handler;
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CWindowSizeChangedEventArgs *size_changed_handlers[16];
    INT64 size_changed_tokens[16];
    INT64 next_size_changed_token;
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CWindowActivatedEventArgs *activated_handler;
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CCharacterReceivedEventArgs *character_received_handlers[16];
    INT64 character_received_tokens[16];
    INT64 next_char_token;
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs *keydown_handlers[16];
    INT64 keydown_tokens[16];
    INT64 next_keydown_token;
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs *keyup_handlers[16];
    INT64 keyup_tokens[16];
    INT64 next_keyup_token;
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *pointer_pressed_handler;
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *pointer_released_handler;
    __x_ABI_CWindows_CFoundation_CCollections_CIPropertySet *custom_properties;
    ICoreCursor *pointer_cursor;
    CoreWindowFlowDirection flow_direction;
    boolean input_enabled;
};

static inline struct core_window *impl_from_ICoreWindow( ICoreWindow *iface )
{
    return CONTAINING_RECORD( iface, struct core_window, ICoreWindow_iface );
}

#define CORE_WINDOW_EVENT_ADD_EX(linkage, name, argtype) \
    linkage HRESULT WINAPI core_window_add_##name( ICoreWindow *iface, \
        __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_##argtype *handler, EventRegistrationToken *cookie ) \
    { FIXME( "iface %p semi-stub.\n", iface ); if (cookie) cookie->value = 0; return S_OK; }
#define CORE_WINDOW_EVENT_REMOVE_EX(linkage, name) \
    linkage HRESULT WINAPI core_window_remove_##name( ICoreWindow *iface, EventRegistrationToken cookie ) \
    { FIXME( "iface %p semi-stub.\n", iface ); return S_OK; }

extern struct core_window *core_window_from_hwnd( HWND hwnd );

extern HRESULT WINAPI core_window_get_InputProperties( ICoreWindow *iface,
    __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties **value );
extern HRESULT WINAPI core_window_GetAsyncKeyState( ICoreWindow *iface, __x_ABI_CWindows_CSystem_CVirtualKey key, CoreVirtualKeyStates *state );
extern HRESULT WINAPI core_window_GetKeyState( ICoreWindow *iface, __x_ABI_CWindows_CSystem_CVirtualKey key, CoreVirtualKeyStates *state );
extern HRESULT WINAPI core_window_ReleasePointerCapture( ICoreWindow *iface );
extern HRESULT WINAPI core_window_SetPointerCapture( ICoreWindow *iface );

extern HRESULT WINAPI core_window_add_CharacterReceived( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CCharacterReceivedEventArgs *handler, EventRegistrationToken *cookie );
extern HRESULT WINAPI core_window_remove_CharacterReceived( ICoreWindow *iface, EventRegistrationToken cookie );
extern HRESULT WINAPI core_window_add_KeyDown( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs *handler, EventRegistrationToken *cookie );
extern HRESULT WINAPI core_window_remove_KeyDown( ICoreWindow *iface, EventRegistrationToken cookie );
extern HRESULT WINAPI core_window_add_KeyUp( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs *handler, EventRegistrationToken *cookie );
extern HRESULT WINAPI core_window_remove_KeyUp( ICoreWindow *iface, EventRegistrationToken cookie );

extern HRESULT WINAPI core_window_add_PointerCaptureLost( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *handler, EventRegistrationToken *cookie );
extern HRESULT WINAPI core_window_remove_PointerCaptureLost( ICoreWindow *iface, EventRegistrationToken cookie );
extern HRESULT WINAPI core_window_add_PointerEntered( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *handler, EventRegistrationToken *cookie );
extern HRESULT WINAPI core_window_remove_PointerEntered( ICoreWindow *iface, EventRegistrationToken cookie );
extern HRESULT WINAPI core_window_add_PointerExited( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *handler, EventRegistrationToken *cookie );
extern HRESULT WINAPI core_window_remove_PointerExited( ICoreWindow *iface, EventRegistrationToken cookie );
extern HRESULT WINAPI core_window_add_PointerMoved( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *handler, EventRegistrationToken *cookie );
extern HRESULT WINAPI core_window_remove_PointerMoved( ICoreWindow *iface, EventRegistrationToken cookie );
extern HRESULT WINAPI core_window_add_PointerPressed( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *handler, EventRegistrationToken *cookie );
extern HRESULT WINAPI core_window_remove_PointerPressed( ICoreWindow *iface, EventRegistrationToken cookie );
extern HRESULT WINAPI core_window_add_PointerReleased( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *handler, EventRegistrationToken *cookie );
extern HRESULT WINAPI core_window_remove_PointerReleased( ICoreWindow *iface, EventRegistrationToken cookie );
extern HRESULT WINAPI core_window_add_TouchHitTesting( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CTouchHitTestingEventArgs *handler, EventRegistrationToken *cookie );
extern HRESULT WINAPI core_window_remove_TouchHitTesting( ICoreWindow *iface, EventRegistrationToken cookie );
extern HRESULT WINAPI core_window_add_PointerWheelChanged( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *handler, EventRegistrationToken *cookie );
extern HRESULT WINAPI core_window_remove_PointerWheelChanged( ICoreWindow *iface, EventRegistrationToken cookie );

extern BOOL core_window_deliver_keydown( struct core_window *impl, __x_ABI_CWindows_CSystem_CVirtualKey key );
extern BOOL core_window_deliver_keyup( struct core_window *impl, __x_ABI_CWindows_CSystem_CVirtualKey key );
extern BOOL core_window_deliver_character_received( struct core_window *impl, UINT32 key_code );
extern void core_window_deliver_pointer_pressed( struct core_window *impl, int x, int y );
extern void core_window_deliver_pointer_released( struct core_window *impl, int x, int y );
extern BOOL core_window_handle_input_msg( struct core_window *impl, UINT msg, WPARAM wparam, LPARAM lparam, LRESULT *res );
extern void core_window_input_release( struct core_window *impl );

#endif
