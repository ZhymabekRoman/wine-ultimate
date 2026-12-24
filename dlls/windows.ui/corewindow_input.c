/* WinRT Windows.UI.Core.CoreWindow Input Handling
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

#include "corewindow_private.h"

#include <stdlib.h>

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(ui);

#ifndef WM_POINTERDOWN
#define WM_POINTERDOWN 0x0246
#endif
#ifndef WM_POINTERUP
#define WM_POINTERUP 0x0247
#endif

HRESULT WINAPI core_window_GetAsyncKeyState( ICoreWindow *iface, __x_ABI_CWindows_CSystem_CVirtualKey key, CoreVirtualKeyStates *state )
{
    SHORT ks;
    if (!state) return E_POINTER;
    ks = GetAsyncKeyState( (int)key );
    *state = (ks & 0x8000) ? CoreVirtualKeyStates_Down : CoreVirtualKeyStates_None;
    return S_OK;
}

HRESULT WINAPI core_window_GetKeyState( ICoreWindow *iface, __x_ABI_CWindows_CSystem_CVirtualKey key, CoreVirtualKeyStates *state )
{
    SHORT ks;
    CoreVirtualKeyStates s = CoreVirtualKeyStates_None;
    if (!state) return E_POINTER;
    ks = GetKeyState( (int)key );
    if (ks & 0x8000) s |= CoreVirtualKeyStates_Down;
    if (ks & 1) s |= CoreVirtualKeyStates_Locked;
    *state = s;
    return S_OK;
}

HRESULT WINAPI core_window_ReleasePointerCapture( ICoreWindow *iface )
{ FIXME( "stub\n" ); return S_OK; }

HRESULT WINAPI core_window_SetPointerCapture( ICoreWindow *iface )
{ FIXME( "stub\n" ); return S_OK; }

HRESULT WINAPI core_window_add_CharacterReceived( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CCharacterReceivedEventArgs *handler, EventRegistrationToken *cookie )
{
    struct core_window *impl = impl_from_ICoreWindow( iface );
    unsigned int i;
    TRACE( "iface %p, handler %p\n", iface, handler );
    if (cookie) cookie->value = 0;
    if (!handler) return S_OK;
    for (i = 0; i < ARRAY_SIZE( impl->character_received_handlers ); i++)
    {
        if (!impl->character_received_handlers[i])
        {
            INT64 tok = ++impl->next_char_token;
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CCharacterReceivedEventArgs_AddRef( handler );
            impl->character_received_handlers[i] = handler;
            impl->character_received_tokens[i] = tok;
            if (cookie) cookie->value = tok;
            return S_OK;
        }
    }
    return E_OUTOFMEMORY;
}

HRESULT WINAPI core_window_remove_CharacterReceived( ICoreWindow *iface, EventRegistrationToken cookie )
{
    struct core_window *impl = impl_from_ICoreWindow( iface );
    unsigned int i;
    for (i = 0; i < ARRAY_SIZE( impl->character_received_handlers ); i++)
    {
        if (impl->character_received_handlers[i] && impl->character_received_tokens[i] == cookie.value)
        {
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CCharacterReceivedEventArgs_Release( impl->character_received_handlers[i] );
            impl->character_received_handlers[i] = NULL;
            impl->character_received_tokens[i] = 0;
            break;
        }
    }
    return S_OK;
}

HRESULT WINAPI core_window_add_KeyDown( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs *handler, EventRegistrationToken *cookie )
{
    struct core_window *impl = impl_from_ICoreWindow( iface );
    unsigned int i;
    TRACE( "iface %p, handler %p\n", iface, handler );
    if (cookie) cookie->value = 0;
    if (!handler) return S_OK;
    for (i = 0; i < ARRAY_SIZE( impl->keydown_handlers ); i++)
    {
        if (!impl->keydown_handlers[i])
        {
            INT64 tok = ++impl->next_keydown_token;
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs_AddRef( handler );
            impl->keydown_handlers[i] = handler;
            impl->keydown_tokens[i] = tok;
            if (cookie) cookie->value = tok;
            return S_OK;
        }
    }
    return E_OUTOFMEMORY;
}

HRESULT WINAPI core_window_remove_KeyDown( ICoreWindow *iface, EventRegistrationToken cookie )
{
    struct core_window *impl = impl_from_ICoreWindow( iface );
    unsigned int i;
    for (i = 0; i < ARRAY_SIZE( impl->keydown_handlers ); i++)
    {
        if (impl->keydown_handlers[i] && impl->keydown_tokens[i] == cookie.value)
        {
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs_Release( impl->keydown_handlers[i] );
            impl->keydown_handlers[i] = NULL;
            impl->keydown_tokens[i] = 0;
            break;
        }
    }
    return S_OK;
}

HRESULT WINAPI core_window_add_KeyUp( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs *handler, EventRegistrationToken *cookie )
{
    struct core_window *impl = impl_from_ICoreWindow( iface );
    unsigned int i;
    TRACE( "iface %p, handler %p\n", iface, handler );
    if (cookie) cookie->value = 0;
    if (!handler) return S_OK;
    for (i = 0; i < ARRAY_SIZE( impl->keyup_handlers ); i++)
    {
        if (!impl->keyup_handlers[i])
        {
            INT64 tok = ++impl->next_keyup_token;
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs_AddRef( handler );
            impl->keyup_handlers[i] = handler;
            impl->keyup_tokens[i] = tok;
            if (cookie) cookie->value = tok;
            return S_OK;
        }
    }
    return E_OUTOFMEMORY;
}

HRESULT WINAPI core_window_remove_KeyUp( ICoreWindow *iface, EventRegistrationToken cookie )
{
    struct core_window *impl = impl_from_ICoreWindow( iface );
    unsigned int i;
    for (i = 0; i < ARRAY_SIZE( impl->keyup_handlers ); i++)
    {
        if (impl->keyup_handlers[i] && impl->keyup_tokens[i] == cookie.value)
        {
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs_Release( impl->keyup_handlers[i] );
            impl->keyup_handlers[i] = NULL;
            impl->keyup_tokens[i] = 0;
            break;
        }
    }
    return S_OK;
}

CORE_WINDOW_EVENT_ADD_EX(, PointerCaptureLost, Windows__CUI__CCore__CPointerEventArgs )
CORE_WINDOW_EVENT_REMOVE_EX(, PointerCaptureLost )
CORE_WINDOW_EVENT_ADD_EX(, PointerEntered, Windows__CUI__CCore__CPointerEventArgs )
CORE_WINDOW_EVENT_REMOVE_EX(, PointerEntered )
CORE_WINDOW_EVENT_ADD_EX(, PointerExited, Windows__CUI__CCore__CPointerEventArgs )
CORE_WINDOW_EVENT_REMOVE_EX(, PointerExited )
CORE_WINDOW_EVENT_ADD_EX(, PointerMoved, Windows__CUI__CCore__CPointerEventArgs )
CORE_WINDOW_EVENT_REMOVE_EX(, PointerMoved )

HRESULT WINAPI core_window_add_PointerPressed( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *handler, EventRegistrationToken *cookie )
{
    struct core_window *impl = impl_from_ICoreWindow( iface );
    TRACE( "iface %p, handler %p\n", iface, handler );
    if (cookie) cookie->value = 1;
    if (handler)
    {
        __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs_AddRef( handler );
        impl->pointer_pressed_handler = handler;
    }
    return S_OK;
}

HRESULT WINAPI core_window_remove_PointerPressed( ICoreWindow *iface, EventRegistrationToken cookie )
{
    struct core_window *impl = impl_from_ICoreWindow( iface );
    if (impl->pointer_pressed_handler)
    {
        __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs_Release( impl->pointer_pressed_handler );
        impl->pointer_pressed_handler = NULL;
    }
    return S_OK;
}

HRESULT WINAPI core_window_add_PointerReleased( ICoreWindow *iface,
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *handler, EventRegistrationToken *cookie )
{
    struct core_window *impl = impl_from_ICoreWindow( iface );
    TRACE( "iface %p, handler %p\n", iface, handler );
    if (cookie) cookie->value = 1;
    if (handler)
    {
        __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs_AddRef( handler );
        impl->pointer_released_handler = handler;
    }
    return S_OK;
}

HRESULT WINAPI core_window_remove_PointerReleased( ICoreWindow *iface, EventRegistrationToken cookie )
{
    struct core_window *impl = impl_from_ICoreWindow( iface );
    if (impl->pointer_released_handler)
    {
        __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs_Release( impl->pointer_released_handler );
        impl->pointer_released_handler = NULL;
    }
    return S_OK;
}

CORE_WINDOW_EVENT_ADD_EX(, TouchHitTesting, Windows__CUI__CCore__CTouchHitTestingEventArgs )
CORE_WINDOW_EVENT_REMOVE_EX(, TouchHitTesting )
CORE_WINDOW_EVENT_ADD_EX(, PointerWheelChanged, Windows__CUI__CCore__CPointerEventArgs )
CORE_WINDOW_EVENT_REMOVE_EX(, PointerWheelChanged )

/* ---- ICoreWindowInputProperties (minimal live face) ----
 * The real class vtbl puts this at slot 9 (after Dispatcher); apps probe it on startup
 * (KeyboardPresent gates the whole keyboard-input path), so return a live face. */
static const IID IID_ICoreWindowInputProperties_local =
    { 0x46cb65bf, 0x0471, 0x42ab, { 0xa9, 0x48, 0x71, 0x00, 0x86, 0xf2, 0xd9, 0x88 } };

struct input_properties
{
    __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties ICoreWindowInputProperties_iface;
    struct winrt_obj core;
};

static void WINAPI input_props_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct input_properties, core ) );
}

static const struct winrt_flat_face_entry input_props_faces[] =
{
    { &IID_ICoreWindowInputProperties_local,
      offsetof( struct input_properties, ICoreWindowInputProperties_iface ) },
};
static const GUID *const input_props_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type input_props_type =
{
    "Windows.UI.Core.CoreWindowInputProperties",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, input_props_destroy, input_props_reject_iids, ARRAY_SIZE( input_props_reject_iids ),
    input_props_faces, ARRAY_SIZE( input_props_faces ),
};

static inline struct input_properties *impl_from_ICoreWindowInputProperties(
    __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface )
{
    return CONTAINING_RECORD( iface, struct input_properties, ICoreWindowInputProperties_iface );
}

static HRESULT WINAPI input_props_QueryInterface( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface,
                                                  REFIID iid, void **out )
{
    struct input_properties *impl = impl_from_ICoreWindowInputProperties( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI input_props_AddRef( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface )
{
    return winrt_obj_addref( &impl_from_ICoreWindowInputProperties( iface )->core );
}
static ULONG WINAPI input_props_Release( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface )
{
    return winrt_obj_release( &impl_from_ICoreWindowInputProperties( iface )->core );
}
static HRESULT WINAPI input_props_GetIids( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface, ULONG *count, IID **iids )
{ if (count) *count = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI input_props_GetRuntimeClassName( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.UI.Core.CoreWindowInputProperties", 41, name ); }
static HRESULT WINAPI input_props_GetTrustLevel( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }
static HRESULT WINAPI input_props_get_KeyboardPresent( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface, boolean *value )
{ if (!value) return E_POINTER; *value = TRUE; return S_OK; }
static HRESULT WINAPI input_props_get_MousePresent( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface, boolean *value )
{ if (!value) return E_POINTER; *value = TRUE; return S_OK; }
static HRESULT WINAPI input_props_get_TouchPresentation( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface, boolean *value )
{ if (!value) return E_POINTER; *value = FALSE; return S_OK; }
static HRESULT WINAPI input_props_get_PointerPointerPromoted( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface, boolean *value )
{ if (!value) return E_POINTER; *value = FALSE; return S_OK; }
static HRESULT WINAPI input_props_put_PointerPointerPromoted( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface, boolean value )
{ return S_OK; }
static HRESULT WINAPI input_props_get_PointerPromotion( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface, boolean *value )
{ if (!value) return E_POINTER; *value = FALSE; return S_OK; }
static HRESULT WINAPI input_props_put_PointerPromotion( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface, boolean value )
{ return S_OK; }
static HRESULT WINAPI input_props_get_FirstSignature( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface, INT32 *value )
{ if (!value) return E_POINTER; *value = 1; return S_OK; }
static HRESULT WINAPI input_props_get_MaxTouchPoints( __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties *iface, INT32 *value )
{ if (!value) return E_POINTER; *value = 10; return S_OK; }

static const struct __x_ABI_CWindows_CUI_CCore_CICoreWindowInputPropertiesVtbl input_props_vtbl =
{
    input_props_QueryInterface,
    input_props_AddRef,
    input_props_Release,
    input_props_GetIids,
    input_props_GetRuntimeClassName,
    input_props_GetTrustLevel,
    input_props_get_KeyboardPresent,
    input_props_get_MousePresent,
    input_props_get_TouchPresentation,
    input_props_get_PointerPointerPromoted,
    input_props_put_PointerPointerPromoted,
    input_props_get_PointerPromotion,
    input_props_put_PointerPromotion,
    input_props_get_FirstSignature,
    input_props_get_MaxTouchPoints,
};

HRESULT WINAPI core_window_get_InputProperties( ICoreWindow *iface,
    __x_ABI_CWindows_CUI_CCore_CICoreWindowInputProperties **value )
{
    struct input_properties *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->ICoreWindowInputProperties_iface.lpVtbl = &input_props_vtbl;
    winrt_obj_init_flat( &impl->core, &input_props_type, &impl->ICoreWindowInputProperties_iface );
    *value = &impl->ICoreWindowInputProperties_iface;
    return S_OK;
}

/* KeyEventArgs */
struct key_event_args
{
    __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs IKeyEventArgs_iface;
    __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs ICoreWindowEventArgs_iface;
    struct winrt_obj core;
    __x_ABI_CWindows_CSystem_CVirtualKey key;
    __x_ABI_CWindows_CUI_CCore_CCorePhysicalKeyStatus status;
    boolean handled;
};

static void WINAPI key_event_args_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct key_event_args, core ) );
}

static const struct winrt_flat_face_entry key_event_args_faces[] =
{
    { &IID___x_ABI_CWindows_CUI_CCore_CIKeyEventArgs,
      offsetof( struct key_event_args, IKeyEventArgs_iface ) },
    { &IID___x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs,
      offsetof( struct key_event_args, ICoreWindowEventArgs_iface ) },
};
static const GUID *const key_event_args_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type key_event_args_type =
{
    "Windows.UI.Core.KeyEventArgs",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, key_event_args_destroy, key_event_args_reject_iids, ARRAY_SIZE( key_event_args_reject_iids ),
    key_event_args_faces, ARRAY_SIZE( key_event_args_faces ),
};

static inline struct key_event_args *impl_from_IKeyEventArgs( __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs *iface )
{
    return CONTAINING_RECORD( iface, struct key_event_args, IKeyEventArgs_iface );
}
static inline struct key_event_args *impl_from_ICoreWindowEventArgs_key( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface )
{
    return CONTAINING_RECORD( iface, struct key_event_args, ICoreWindowEventArgs_iface );
}

static HRESULT WINAPI key_event_args_QueryInterface( __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs *iface, REFIID iid, void **out )
{
    struct key_event_args *impl = impl_from_IKeyEventArgs( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI key_event_args_AddRef( __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs *iface )
{
    return winrt_obj_addref( &impl_from_IKeyEventArgs( iface )->core );
}
static ULONG WINAPI key_event_args_Release( __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs *iface )
{
    return winrt_obj_release( &impl_from_IKeyEventArgs( iface )->core );
}
static HRESULT WINAPI key_event_args_GetIids( __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs *iface, ULONG *count, IID **iids )
{ if (count) *count = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI key_event_args_GetRuntimeClassName( __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.UI.Core.KeyEventArgs", 28, name ); }
static HRESULT WINAPI key_event_args_GetTrustLevel( __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }
static HRESULT WINAPI key_event_args_get_VirtualKey( __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs *iface, __x_ABI_CWindows_CSystem_CVirtualKey *value )
{
    struct key_event_args *impl = impl_from_IKeyEventArgs( iface );
    if (!value) return E_POINTER;
    *value = impl->key;
    return S_OK;
}
static HRESULT WINAPI key_event_args_get_KeyStatus( __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs *iface, __x_ABI_CWindows_CUI_CCore_CCorePhysicalKeyStatus *value )
{
    struct key_event_args *impl = impl_from_IKeyEventArgs( iface );
    if (!value) return E_POINTER;
    *value = impl->status;
    return S_OK;
}

static const struct __x_ABI_CWindows_CUI_CCore_CIKeyEventArgsVtbl key_event_args_vtbl =
{
    key_event_args_QueryInterface,
    key_event_args_AddRef,
    key_event_args_Release,
    key_event_args_GetIids,
    key_event_args_GetRuntimeClassName,
    key_event_args_GetTrustLevel,
    key_event_args_get_VirtualKey,
    key_event_args_get_KeyStatus,
};

static HRESULT WINAPI key_event_args_core_QueryInterface( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, REFIID iid, void **out )
{
    return key_event_args_QueryInterface( &impl_from_ICoreWindowEventArgs_key( iface )->IKeyEventArgs_iface, iid, out );
}
static ULONG WINAPI key_event_args_core_AddRef( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface )
{
    return key_event_args_AddRef( &impl_from_ICoreWindowEventArgs_key( iface )->IKeyEventArgs_iface );
}
static ULONG WINAPI key_event_args_core_Release( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface )
{
    return key_event_args_Release( &impl_from_ICoreWindowEventArgs_key( iface )->IKeyEventArgs_iface );
}
static HRESULT WINAPI key_event_args_core_GetIids( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, ULONG *count, IID **iids )
{ if (count) *count = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI key_event_args_core_GetRuntimeClassName( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.UI.Core.KeyEventArgs", 28, name ); }
static HRESULT WINAPI key_event_args_core_GetTrustLevel( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }
static HRESULT WINAPI key_event_args_core_get_Handled( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = impl_from_ICoreWindowEventArgs_key( iface )->handled;
    return S_OK;
}
static HRESULT WINAPI key_event_args_core_put_Handled( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, boolean value )
{
    impl_from_ICoreWindowEventArgs_key( iface )->handled = value;
    return S_OK;
}

static const struct __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgsVtbl key_event_args_core_vtbl =
{
    key_event_args_core_QueryInterface,
    key_event_args_core_AddRef,
    key_event_args_core_Release,
    key_event_args_core_GetIids,
    key_event_args_core_GetRuntimeClassName,
    key_event_args_core_GetTrustLevel,
    key_event_args_core_get_Handled,
    key_event_args_core_put_Handled,
};

static __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs *key_event_args_create( __x_ABI_CWindows_CSystem_CVirtualKey key )
{
    struct key_event_args *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->IKeyEventArgs_iface.lpVtbl = &key_event_args_vtbl;
    impl->ICoreWindowEventArgs_iface.lpVtbl = &key_event_args_core_vtbl;
    winrt_obj_init_flat( &impl->core, &key_event_args_type, &impl->IKeyEventArgs_iface );
    impl->key = key;
    return &impl->IKeyEventArgs_iface;
}

BOOL core_window_deliver_keydown( struct core_window *impl, __x_ABI_CWindows_CSystem_CVirtualKey key )
{
    __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs *args;
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs *snap[16];
    unsigned int i, cnt = 0;
    BOOL handled;

    if (!impl) return FALSE;
    for (i = 0; i < ARRAY_SIZE( impl->keydown_handlers ); i++)
    {
        if (impl->keydown_handlers[i])
        {
            snap[cnt] = impl->keydown_handlers[i];
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs_AddRef( snap[cnt] );
            cnt++;
        }
    }
    if (!cnt) return FALSE;
    if (!(args = key_event_args_create( key )))
    {
        for (i = 0; i < cnt; i++)
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs_Release( snap[i] );
        return FALSE;
    }
    for (i = 0; i < cnt; i++)
    {
        __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs_Invoke(
            snap[i], &impl->ICoreWindow_iface, args );
        __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs_Release( snap[i] );
    }
    handled = impl_from_IKeyEventArgs( args )->handled != 0;
    __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs_Release( args );
    return handled;
}

BOOL core_window_deliver_keyup( struct core_window *impl, __x_ABI_CWindows_CSystem_CVirtualKey key )
{
    __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs *args;
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs *snap[16];
    unsigned int i, cnt = 0;
    BOOL handled;

    if (!impl) return FALSE;
    for (i = 0; i < ARRAY_SIZE( impl->keyup_handlers ); i++)
    {
        if (impl->keyup_handlers[i])
        {
            snap[cnt] = impl->keyup_handlers[i];
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs_AddRef( snap[cnt] );
            cnt++;
        }
    }
    if (!cnt) return FALSE;
    if (!(args = key_event_args_create( key )))
    {
        for (i = 0; i < cnt; i++)
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs_Release( snap[i] );
        return FALSE;
    }
    for (i = 0; i < cnt; i++)
    {
        __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs_Invoke(
            snap[i], &impl->ICoreWindow_iface, args );
        __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs_Release( snap[i] );
    }
    handled = impl_from_IKeyEventArgs( args )->handled != 0;
    __x_ABI_CWindows_CUI_CCore_CIKeyEventArgs_Release( args );
    return handled;
}

/* CharacterReceivedEventArgs */
struct character_received_args
{
    __x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgs ICharacterReceivedEventArgs_iface;
    __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs ICoreWindowEventArgs_iface;
    struct winrt_obj core;
    UINT32 key_code;
    __x_ABI_CWindows_CUI_CCore_CCorePhysicalKeyStatus status;
    boolean handled;
};

static void WINAPI character_received_args_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct character_received_args, core ) );
}

static const struct winrt_flat_face_entry character_received_args_faces[] =
{
    { &IID___x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgs,
      offsetof( struct character_received_args, ICharacterReceivedEventArgs_iface ) },
    { &IID___x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs,
      offsetof( struct character_received_args, ICoreWindowEventArgs_iface ) },
};
static const GUID *const character_received_args_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type character_received_args_type =
{
    "Windows.UI.Core.CharacterReceivedEventArgs",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, character_received_args_destroy,
    character_received_args_reject_iids, ARRAY_SIZE( character_received_args_reject_iids ),
    character_received_args_faces, ARRAY_SIZE( character_received_args_faces ),
};

static inline struct character_received_args *impl_from_ICharacterReceivedEventArgs( __x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgs *iface )
{
    return CONTAINING_RECORD( iface, struct character_received_args, ICharacterReceivedEventArgs_iface );
}
static inline struct character_received_args *impl_from_ICoreWindowEventArgs_char( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface )
{
    return CONTAINING_RECORD( iface, struct character_received_args, ICoreWindowEventArgs_iface );
}

static HRESULT WINAPI character_received_args_QueryInterface( __x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgs *iface, REFIID iid, void **out )
{
    struct character_received_args *impl = impl_from_ICharacterReceivedEventArgs( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI character_received_args_AddRef( __x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgs *iface )
{
    return winrt_obj_addref( &impl_from_ICharacterReceivedEventArgs( iface )->core );
}
static ULONG WINAPI character_received_args_Release( __x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgs *iface )
{
    return winrt_obj_release( &impl_from_ICharacterReceivedEventArgs( iface )->core );
}
static HRESULT WINAPI character_received_args_GetIids( __x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgs *iface, ULONG *count, IID **iids )
{ if (count) *count = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI character_received_args_GetRuntimeClassName( __x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgs *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.UI.Core.CharacterReceivedEventArgs", 42, name ); }
static HRESULT WINAPI character_received_args_GetTrustLevel( __x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgs *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }
static HRESULT WINAPI character_received_args_get_KeyCode( __x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgs *iface, UINT32 *value )
{
    if (!value) return E_POINTER;
    *value = impl_from_ICharacterReceivedEventArgs( iface )->key_code;
    return S_OK;
}
static HRESULT WINAPI character_received_args_get_KeyStatus( __x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgs *iface, __x_ABI_CWindows_CUI_CCore_CCorePhysicalKeyStatus *value )
{
    if (!value) return E_POINTER;
    *value = impl_from_ICharacterReceivedEventArgs( iface )->status;
    return S_OK;
}

static const struct __x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgsVtbl character_received_args_vtbl =
{
    character_received_args_QueryInterface,
    character_received_args_AddRef,
    character_received_args_Release,
    character_received_args_GetIids,
    character_received_args_GetRuntimeClassName,
    character_received_args_GetTrustLevel,
    character_received_args_get_KeyCode,
    character_received_args_get_KeyStatus,
};

static HRESULT WINAPI character_received_args_core_QueryInterface( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, REFIID iid, void **out )
{
    return character_received_args_QueryInterface( &impl_from_ICoreWindowEventArgs_char( iface )->ICharacterReceivedEventArgs_iface, iid, out );
}
static ULONG WINAPI character_received_args_core_AddRef( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface )
{
    return character_received_args_AddRef( &impl_from_ICoreWindowEventArgs_char( iface )->ICharacterReceivedEventArgs_iface );
}
static ULONG WINAPI character_received_args_core_Release( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface )
{
    return character_received_args_Release( &impl_from_ICoreWindowEventArgs_char( iface )->ICharacterReceivedEventArgs_iface );
}
static HRESULT WINAPI character_received_args_core_GetIids( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, ULONG *count, IID **iids )
{ if (count) *count = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI character_received_args_core_GetRuntimeClassName( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.UI.Core.CharacterReceivedEventArgs", 42, name ); }
static HRESULT WINAPI character_received_args_core_GetTrustLevel( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }
static HRESULT WINAPI character_received_args_core_get_Handled( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = impl_from_ICoreWindowEventArgs_char( iface )->handled;
    return S_OK;
}
static HRESULT WINAPI character_received_args_core_put_Handled( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, boolean value )
{
    impl_from_ICoreWindowEventArgs_char( iface )->handled = value;
    return S_OK;
}

static const struct __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgsVtbl character_received_args_core_vtbl =
{
    character_received_args_core_QueryInterface,
    character_received_args_core_AddRef,
    character_received_args_core_Release,
    character_received_args_core_GetIids,
    character_received_args_core_GetRuntimeClassName,
    character_received_args_core_GetTrustLevel,
    character_received_args_core_get_Handled,
    character_received_args_core_put_Handled,
};

static __x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgs *character_received_args_create( UINT32 key_code )
{
    struct character_received_args *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->ICharacterReceivedEventArgs_iface.lpVtbl = &character_received_args_vtbl;
    impl->ICoreWindowEventArgs_iface.lpVtbl = &character_received_args_core_vtbl;
    winrt_obj_init_flat( &impl->core, &character_received_args_type,
                         &impl->ICharacterReceivedEventArgs_iface );
    impl->key_code = key_code;
    return &impl->ICharacterReceivedEventArgs_iface;
}

BOOL core_window_deliver_character_received( struct core_window *impl, UINT32 key_code )
{
    __x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgs *args;
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CCharacterReceivedEventArgs *snap[16];
    unsigned int i, cnt = 0;
    BOOL handled;

    if (!impl) return FALSE;
    for (i = 0; i < ARRAY_SIZE( impl->character_received_handlers ); i++)
    {
        if (impl->character_received_handlers[i])
        {
            snap[cnt] = impl->character_received_handlers[i];
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CCharacterReceivedEventArgs_AddRef( snap[cnt] );
            cnt++;
        }
    }
    if (!cnt) return FALSE;
    if (!(args = character_received_args_create( key_code )))
    {
        for (i = 0; i < cnt; i++)
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CCharacterReceivedEventArgs_Release( snap[i] );
        return FALSE;
    }
    for (i = 0; i < cnt; i++)
    {
        __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CCharacterReceivedEventArgs_Invoke(
            snap[i], &impl->ICoreWindow_iface, args );
        __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CCharacterReceivedEventArgs_Release( snap[i] );
    }
    handled = impl_from_ICharacterReceivedEventArgs( args )->handled != 0;
    __x_ABI_CWindows_CUI_CCore_CICharacterReceivedEventArgs_Release( args );
    return handled;
}

/* PointerEventArgs */
struct pointer_event_args
{
    __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs IPointerEventArgs_iface;
    __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs ICoreWindowEventArgs_iface;
    struct winrt_obj core;
    boolean handled;
};

static void WINAPI pointer_event_args_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct pointer_event_args, core ) );
}

static const struct winrt_flat_face_entry pointer_event_args_faces[] =
{
    { &IID___x_ABI_CWindows_CUI_CCore_CIPointerEventArgs,
      offsetof( struct pointer_event_args, IPointerEventArgs_iface ) },
    { &IID___x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs,
      offsetof( struct pointer_event_args, ICoreWindowEventArgs_iface ) },
};
static const GUID *const pointer_event_args_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type pointer_event_args_type =
{
    "Windows.UI.Core.PointerEventArgs",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, pointer_event_args_destroy,
    pointer_event_args_reject_iids, ARRAY_SIZE( pointer_event_args_reject_iids ),
    pointer_event_args_faces, ARRAY_SIZE( pointer_event_args_faces ),
};

static inline struct pointer_event_args *impl_from_IPointerEventArgs( __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *iface )
{
    return CONTAINING_RECORD( iface, struct pointer_event_args, IPointerEventArgs_iface );
}
static inline struct pointer_event_args *impl_from_ICoreWindowEventArgs_pointer( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface )
{
    return CONTAINING_RECORD( iface, struct pointer_event_args, ICoreWindowEventArgs_iface );
}

static HRESULT WINAPI pointer_event_args_QueryInterface( __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *iface, REFIID iid, void **out )
{
    struct pointer_event_args *impl = impl_from_IPointerEventArgs( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI pointer_event_args_AddRef( __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *iface )
{
    return winrt_obj_addref( &impl_from_IPointerEventArgs( iface )->core );
}
static ULONG WINAPI pointer_event_args_Release( __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *iface )
{
    return winrt_obj_release( &impl_from_IPointerEventArgs( iface )->core );
}
static HRESULT WINAPI pointer_event_args_GetIids( __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *iface, ULONG *count, IID **iids )
{ if (count) *count = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI pointer_event_args_GetRuntimeClassName( __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.UI.Core.PointerEventArgs", 31, name ); }
static HRESULT WINAPI pointer_event_args_GetTrustLevel( __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }
static HRESULT WINAPI pointer_event_args_get_CurrentPoint( __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *iface, __x_ABI_CWindows_CUI_CInput_CIPointerPoint **value )
{ if (value) *value = NULL; return S_OK; }
static HRESULT WINAPI pointer_event_args_get_KeyModifiers( __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *iface, UINT32 *value )
{ if (value) *value = 0; return S_OK; }
static HRESULT WINAPI pointer_event_args_GetIntermediatePoints( __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *iface, __FIVector_1_Windows__CUI__CInput__CPointerPoint **value )
{ if (value) *value = NULL; return S_OK; }

static const struct __x_ABI_CWindows_CUI_CCore_CIPointerEventArgsVtbl pointer_event_args_vtbl =
{
    pointer_event_args_QueryInterface,
    pointer_event_args_AddRef,
    pointer_event_args_Release,
    pointer_event_args_GetIids,
    pointer_event_args_GetRuntimeClassName,
    pointer_event_args_GetTrustLevel,
    pointer_event_args_get_CurrentPoint,
    pointer_event_args_get_KeyModifiers,
    pointer_event_args_GetIntermediatePoints,
};

static HRESULT WINAPI pointer_event_args_core_QueryInterface( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, REFIID iid, void **out )
{
    return pointer_event_args_QueryInterface( &impl_from_ICoreWindowEventArgs_pointer( iface )->IPointerEventArgs_iface, iid, out );
}
static ULONG WINAPI pointer_event_args_core_AddRef( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface )
{
    return pointer_event_args_AddRef( &impl_from_ICoreWindowEventArgs_pointer( iface )->IPointerEventArgs_iface );
}
static ULONG WINAPI pointer_event_args_core_Release( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface )
{
    return pointer_event_args_Release( &impl_from_ICoreWindowEventArgs_pointer( iface )->IPointerEventArgs_iface );
}
static HRESULT WINAPI pointer_event_args_core_GetIids( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, ULONG *count, IID **iids )
{ if (count) *count = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI pointer_event_args_core_GetRuntimeClassName( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.UI.Core.PointerEventArgs", 31, name ); }
static HRESULT WINAPI pointer_event_args_core_GetTrustLevel( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }
static HRESULT WINAPI pointer_event_args_core_get_Handled( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = impl_from_ICoreWindowEventArgs_pointer( iface )->handled;
    return S_OK;
}
static HRESULT WINAPI pointer_event_args_core_put_Handled( __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgs *iface, boolean value )
{
    impl_from_ICoreWindowEventArgs_pointer( iface )->handled = value;
    return S_OK;
}

static const struct __x_ABI_CWindows_CUI_CCore_CICoreWindowEventArgsVtbl pointer_event_args_core_vtbl =
{
    pointer_event_args_core_QueryInterface,
    pointer_event_args_core_AddRef,
    pointer_event_args_core_Release,
    pointer_event_args_core_GetIids,
    pointer_event_args_core_GetRuntimeClassName,
    pointer_event_args_core_GetTrustLevel,
    pointer_event_args_core_get_Handled,
    pointer_event_args_core_put_Handled,
};

static __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *pointer_event_args_create( void )
{
    struct pointer_event_args *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->IPointerEventArgs_iface.lpVtbl = &pointer_event_args_vtbl;
    impl->ICoreWindowEventArgs_iface.lpVtbl = &pointer_event_args_core_vtbl;
    winrt_obj_init_flat( &impl->core, &pointer_event_args_type, &impl->IPointerEventArgs_iface );
    return &impl->IPointerEventArgs_iface;
}

void core_window_deliver_pointer_pressed( struct core_window *impl, int x, int y )
{
    __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *args;
    if (!impl || !impl->pointer_pressed_handler) return;
    if (!(args = pointer_event_args_create())) return;
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs_Invoke(
        impl->pointer_pressed_handler, &impl->ICoreWindow_iface, args );
    __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs_Release( args );
}

void core_window_deliver_pointer_released( struct core_window *impl, int x, int y )
{
    __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *args;
    if (!impl || !impl->pointer_released_handler) return;
    if (!(args = pointer_event_args_create())) return;
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs_Invoke(
        impl->pointer_released_handler, &impl->ICoreWindow_iface, args );
    __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs_Release( args );
}

BOOL core_window_handle_input_msg( struct core_window *impl, UINT msg, WPARAM wparam, LPARAM lparam, LRESULT *res )
{
    switch (msg)
    {
    case WM_LBUTTONDOWN:
    case WM_POINTERDOWN:
    {
        int x = LOWORD( lparam );
        int y = HIWORD( lparam );
        if (impl && impl->pointer_pressed_handler)
            core_window_deliver_pointer_pressed( impl, x, y );
        *res = 0;
        return TRUE;
    }

    case WM_LBUTTONUP:
    case WM_POINTERUP:
    {
        int x = LOWORD( lparam );
        int y = HIWORD( lparam );
        if (impl && impl->pointer_released_handler)
            core_window_deliver_pointer_released( impl, x, y );
        *res = 0;
        return TRUE;
    }

    case WM_CHAR:
        if (impl)
            core_window_deliver_character_received( impl, (UINT32)wparam );
        *res = 0;
        return TRUE;

    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (impl)
            core_window_deliver_keydown( impl, (__x_ABI_CWindows_CSystem_CVirtualKey)wparam );
        *res = 0;
        return TRUE;

    case WM_KEYUP:
        if (impl)
            core_window_deliver_keyup( impl, (__x_ABI_CWindows_CSystem_CVirtualKey)wparam );
        *res = 0;
        return TRUE;

    default:
        return FALSE;
    }
}

void core_window_input_release( struct core_window *impl )
{
    unsigned int i;

    for (i = 0; i < ARRAY_SIZE( impl->character_received_handlers ); i++)
    {
        if (impl->character_received_handlers[i])
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CCharacterReceivedEventArgs_Release( impl->character_received_handlers[i] );
    }
    for (i = 0; i < ARRAY_SIZE( impl->keydown_handlers ); i++)
    {
        if (impl->keydown_handlers[i])
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs_Release( impl->keydown_handlers[i] );
    }
    for (i = 0; i < ARRAY_SIZE( impl->keyup_handlers ); i++)
    {
        if (impl->keyup_handlers[i])
            __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CKeyEventArgs_Release( impl->keyup_handlers[i] );
    }
    if (impl->pointer_pressed_handler)
        __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs_Release( impl->pointer_pressed_handler );
    if (impl->pointer_released_handler)
        __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs_Release( impl->pointer_released_handler );
}

/* Fire the KeyDown/KeyUp/CharacterReceived listeners of the CoreWindow that owns hwnd.
 * windows.ui.xaml's host window proc sits on the window slot ahead of core_window_proc
 * (it swallows pointer messages), so it drives this for keyboard messages it has
 * already routed to its own listener registries. */
HRESULT WINAPI core_window_notify_key( HWND hwnd, UINT msg, WPARAM wparam )
{
    struct core_window *impl = core_window_from_hwnd( hwnd );
    if (!impl) return E_FAIL;
    switch (msg)
    {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        return core_window_deliver_keydown( impl, (__x_ABI_CWindows_CSystem_CVirtualKey)wparam ) ? S_OK : S_FALSE;
    case WM_KEYUP:
        return core_window_deliver_keyup( impl, (__x_ABI_CWindows_CSystem_CVirtualKey)wparam ) ? S_OK : S_FALSE;
    case WM_CHAR:
        return core_window_deliver_character_received( impl, (UINT32)wparam ) ? S_OK : S_FALSE;
    default:
        return E_INVALIDARG;
    }
}
