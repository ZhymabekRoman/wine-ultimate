/*
 * Copyright (C) 2023 Mohamad Al-Jaf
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
#include "initguid.h"
#include <stdarg.h>
#include <string.h>

#include "windef.h"
#include "winbase.h"
#include "winstring.h"
#include "objbase.h"

#include "roapi.h"

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#include "windows.foundation.h"
#define WIDL_using_Windows_Media
#define WIDL_using_Windows_Storage_Streams
#include "windows.media.h"
#include "systemmediatransportcontrolsinterop.h"

#include "wine/test.h"
#include "wine/winrt_tracker_face.h"

struct test_handler
{
    ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgs ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgs_iface;
    LONG ref;
    ULONG calls;
    SystemMediaTransportControlsButton last_button;
};

static struct test_handler *test_handler_from_iface(
        ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgs *iface )
{
    return CONTAINING_RECORD( iface, struct test_handler,
            ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgs_iface );
}

static HRESULT WINAPI test_handler_QueryInterface(
        ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgs *iface,
        REFIID iid, void **out )
{
    struct test_handler *impl = test_handler_from_iface( iface );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgs ))
    {
        *out = &impl->ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgs_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI test_handler_AddRef(
        ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgs *iface )
{
    struct test_handler *impl = test_handler_from_iface( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI test_handler_Release(
        ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgs *iface )
{
    struct test_handler *impl = test_handler_from_iface( iface );
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI test_handler_Invoke(
        ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgs *iface,
        ISystemMediaTransportControls *sender,
        ISystemMediaTransportControlsButtonPressedEventArgs *args )
{
    struct test_handler *impl = test_handler_from_iface( iface );

    impl->calls++;
    ISystemMediaTransportControlsButtonPressedEventArgs_get_Button( args, &impl->last_button );
    return S_OK;
}

static const struct ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgsVtbl
        test_handler_vtbl =
{
    test_handler_QueryInterface,
    test_handler_AddRef,
    test_handler_Release,
    test_handler_Invoke,
};

static void init_test_handler( struct test_handler *handler )
{
    handler->ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgs_iface.lpVtbl = &test_handler_vtbl;
    handler->ref = 1;
    handler->calls = 0;
    handler->last_button = (SystemMediaTransportControlsButton)-1;
}

#define check_interface( obj, iid ) check_interface_( __LINE__, obj, iid )
static void check_interface_( unsigned int line, void *obj, const IID *iid )
{
    IUnknown *iface = obj;
    IUnknown *unk;
    HRESULT hr;

    hr = IUnknown_QueryInterface( iface, iid, (void **)&unk );
    ok_(__FILE__, line)( hr == S_OK, "got hr %#lx.\n", hr );
    IUnknown_Release( unk );
}

static void check_interface_GetForWindow( void *media_control_interop_statics, HWND window, const IID *iid )
{
    ISystemMediaTransportControls *media_control_statics = NULL;
    HRESULT hr;

    hr = ISystemMediaTransportControlsInterop_GetForWindow( media_control_interop_statics, window, iid, (void **)&media_control_statics );
    ok( hr == S_OK || broken(hr == 0x80070578) /* Win8 */, "got hr %#lx.\n", hr );
    if (media_control_statics) ISystemMediaTransportControls_Release( media_control_statics );
}

static void test_MediaControlStatics(void)
{
    static const WCHAR *media_control_statics_name = L"Windows.Media.SystemMediaTransportControls";
    ISystemMediaTransportControlsInterop *media_control_interop_statics = NULL;
    ISystemMediaTransportControlsDisplayUpdater *display_updater = NULL;
    ISystemMediaTransportControls *media_control_statics = NULL;
    IMusicDisplayProperties2 *music_properties2 = NULL;
    IMusicDisplayProperties *music_properties = NULL;
    IRandomAccessStreamReference *stream_ref;
    MediaPlaybackType playback_type;
    IActivationFactory *factory;
    HSTRING_HEADER header;
    HSTRING str, ret_str;
    HWND window = NULL;
    BOOLEAN value;
    HRESULT hr;
    INT32 res;
    LONG ref;

    hr = WindowsCreateString( media_control_statics_name, wcslen( media_control_statics_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    if (hr == REGDB_E_CLASSNOTREG)
    {
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( media_control_statics_name ) );
        return;
    }

    check_interface( factory, &IID_IUnknown );
    check_interface( factory, &IID_IInspectable );
    check_interface( factory, &IID_IAgileObject );

    hr = IActivationFactory_QueryInterface( factory, &IID_ISystemMediaTransportControlsInterop, (void **)&media_control_interop_statics );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = ISystemMediaTransportControlsInterop_GetForWindow( media_control_interop_statics, NULL, &IID_ISystemMediaTransportControls, (void **)&media_control_statics );
    ok( hr == E_POINTER || broken(hr == 0x80070578) /* Win8 */, "got hr %#lx.\n", hr );

    window = CreateWindowExA( 0, "static", 0, 0, CW_USEDEFAULT, CW_USEDEFAULT, 800, 600, NULL, NULL, GetModuleHandleA( NULL ), 0 );
    ok( window != NULL, "Failed to create a window\n" );
    hr = ISystemMediaTransportControlsInterop_GetForWindow( media_control_interop_statics, window, &IID_ISystemMediaTransportControlsInterop, (void **)&media_control_statics );
    ok( hr == E_NOINTERFACE || broken(hr == 0x80070578) /* Win8 */, "got hr %#lx.\n", hr );

    check_interface_GetForWindow( media_control_interop_statics, window, &IID_IUnknown );
    check_interface_GetForWindow( media_control_interop_statics, window, &IID_IInspectable );
    check_interface_GetForWindow( media_control_interop_statics, window, &IID_IAgileObject );

    hr = ISystemMediaTransportControlsInterop_GetForWindow( media_control_interop_statics, window, &IID_ISystemMediaTransportControls, (void **)&media_control_statics );
    ok( hr == S_OK || broken(hr == 0x80070578) /* Win8 */, "got hr %#lx.\n", hr );
    if (!media_control_statics) goto done;

    hr = ISystemMediaTransportControls_put_PlaybackStatus( media_control_statics, -1 );
    ok( hr == E_INVALIDARG, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_put_PlaybackStatus( media_control_statics, 5 );
    ok( hr == E_INVALIDARG, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_put_PlaybackStatus( media_control_statics, MediaPlaybackStatus_Closed );
    ok( hr == S_OK || broken(hr == S_FALSE) /* Win10 1507,1607 */, "got hr %#lx.\n", hr );

    hr = ISystemMediaTransportControls_put_IsPlayEnabled( media_control_statics, FALSE );
    ok( hr == S_OK || broken(hr == S_FALSE) /* Win10 1507,1607 */, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_put_IsStopEnabled( media_control_statics, FALSE );
    ok( hr == S_OK || broken(hr == S_FALSE) /* Win10 1507,1607 */, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_put_IsPauseEnabled( media_control_statics, FALSE );
    ok( hr == S_OK || broken(hr == S_FALSE) /* Win10 1507,1607 */, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_put_IsPreviousEnabled( media_control_statics, FALSE );
    ok( hr == S_OK || broken(hr == S_FALSE) /* Win10 1507,1607 */, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_put_IsNextEnabled( media_control_statics, FALSE );
    ok( hr == S_OK || broken(hr == S_FALSE) /* Win10 1507,1607 */, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_put_IsEnabled( media_control_statics, FALSE );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    value = TRUE;
    hr = ISystemMediaTransportControls_get_IsPlayEnabled( media_control_statics, &value );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( value == FALSE, "got value %d.\n", value );

    value = TRUE;
    hr = ISystemMediaTransportControls_get_IsStopEnabled( media_control_statics, &value );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( value == FALSE, "got value %d.\n", value );

    value = TRUE;
    hr = ISystemMediaTransportControls_get_IsPauseEnabled( media_control_statics, &value );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( value == FALSE, "got value %d.\n", value );

    value = TRUE;
    hr = ISystemMediaTransportControls_get_IsPreviousEnabled( media_control_statics, &value );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( value == FALSE, "got value %d.\n", value );

    value = TRUE;
    hr = ISystemMediaTransportControls_get_IsNextEnabled( media_control_statics, &value );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( value == FALSE, "got value %d.\n", value );

    value = TRUE;
    hr = ISystemMediaTransportControls_get_IsEnabled( media_control_statics, &value );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( value == FALSE, "got value %d.\n", value );

    hr = ISystemMediaTransportControls_get_DisplayUpdater( media_control_statics, &display_updater );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    check_interface( display_updater, &IID_IUnknown );
    check_interface( display_updater, &IID_IInspectable );
    check_interface( display_updater, &IID_IAgileObject );

    hr = ISystemMediaTransportControlsDisplayUpdater_put_Type( display_updater, -1 );
    ok( hr == E_INVALIDARG, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControlsDisplayUpdater_put_Type( display_updater, 4 );
    ok( hr == E_INVALIDARG, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControlsDisplayUpdater_put_Type( display_updater, MediaPlaybackType_Music );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControlsDisplayUpdater_put_Thumbnail( display_updater, NULL );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    playback_type = -1;
    hr = ISystemMediaTransportControlsDisplayUpdater_get_Type( display_updater, &playback_type );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( playback_type == MediaPlaybackType_Music, "got playback_type %d.\n", playback_type );

    hr = ISystemMediaTransportControlsDisplayUpdater_Update( display_updater );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = ISystemMediaTransportControlsDisplayUpdater_get_MusicProperties( display_updater, &music_properties );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    stream_ref = (void *)0xdeadbeef;
    hr = ISystemMediaTransportControlsDisplayUpdater_get_Thumbnail( display_updater, &stream_ref );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( stream_ref == NULL, "got stream_ref %p.\n", stream_ref );

    check_interface( music_properties, &IID_IUnknown );
    check_interface( music_properties, &IID_IInspectable );
    check_interface( music_properties, &IID_IAgileObject );

    hr = IMusicDisplayProperties_put_Title( music_properties, NULL );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = WindowsCreateStringReference( L"Wine", wcslen( L"Wine" ), &header, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IMusicDisplayProperties_put_Title( music_properties, str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IMusicDisplayProperties_get_Title( music_properties, &ret_str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = WindowsCompareStringOrdinal( str, ret_str, &res );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( !res, "got string %s.\n", debugstr_hstring( ret_str ) );
    ok( str != ret_str, "got same HSTRINGs %p, %p.\n", str, ret_str );
    WindowsDeleteString( str );
    WindowsDeleteString( ret_str );

    hr = IMusicDisplayProperties_put_Artist( music_properties, NULL );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = WindowsCreateStringReference( L"The Wine Project", wcslen( L"The Wine Project" ), &header, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IMusicDisplayProperties_put_Artist( music_properties, str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IMusicDisplayProperties_get_Artist( music_properties, &ret_str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = WindowsCompareStringOrdinal( str, ret_str, &res );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( !res, "got string %s.\n", debugstr_hstring( ret_str ) );
    ok( str != ret_str, "got same HSTRINGs %p, %p.\n", str, ret_str );
    WindowsDeleteString( str );
    WindowsDeleteString( ret_str );

    hr = IMusicDisplayProperties_QueryInterface( music_properties, &IID_IMusicDisplayProperties2, (void **)&music_properties2 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IMusicDisplayProperties2_put_AlbumTitle( music_properties2, NULL );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = WindowsCreateStringReference( L"Wine Hits", wcslen( L"Wine Hits" ), &header, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IMusicDisplayProperties2_put_AlbumTitle( music_properties2, str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IMusicDisplayProperties2_get_AlbumTitle( music_properties2, &ret_str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = WindowsCompareStringOrdinal( str, ret_str, &res );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( !res, "got string %s.\n", debugstr_hstring( ret_str ) );
    ok( str != ret_str, "got same HSTRINGs %p, %p.\n", str, ret_str );
    WindowsDeleteString( str );
    WindowsDeleteString( ret_str );

    IMusicDisplayProperties2_Release( music_properties2 );
    IMusicDisplayProperties_Release( music_properties );
    ISystemMediaTransportControlsDisplayUpdater_Release( display_updater );
    ISystemMediaTransportControls_Release( media_control_statics );
done:
    DestroyWindow( window );
    ref = ISystemMediaTransportControlsInterop_Release( media_control_interop_statics );
    ok( ref == 2, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "got ref %ld.\n", ref );
}

static void test_ButtonPressed( void )
{
    ISystemMediaTransportControlsStatics *statics = NULL;
    ISystemMediaTransportControls *control = NULL;
    IActivationFactory *factory;
    struct test_handler handler1, handler2;
    EventRegistrationToken token1 = {0}, token2 = {0};
    HSTRING str;
    HRESULT hr;

    hr = WindowsCreateString( L"Windows.Media.SystemMediaTransportControls", 42, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IActivationFactory_QueryInterface( factory, &IID_ISystemMediaTransportControlsStatics, (void **)&statics );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControlsStatics_GetForCurrentView( statics, &control );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    init_test_handler( &handler1 );
    init_test_handler( &handler2 );

    hr = ISystemMediaTransportControls_add_ButtonPressed( control,
            &handler1.ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgs_iface, &token1 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( token1.value != 0, "got token %#I64x.\n", token1.value );

    hr = ISystemMediaTransportControls_add_ButtonPressed( control,
            &handler2.ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgs_iface, &token2 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( token2.value != 0, "got token %#I64x.\n", token2.value );
    ok( token1.value != token2.value, "got same tokens %#I64x, %#I64x.\n", token1.value, token2.value );

    hr = ISystemMediaTransportControls_remove_ButtonPressed( control, token1 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_remove_ButtonPressed( control, token1 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_remove_ButtonPressed( control, token2 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    ISystemMediaTransportControls_Release( control );
    ISystemMediaTransportControlsStatics_Release( statics );
    IActivationFactory_Release( factory );
}

static void test_DisplayUpdater_state( void )
{
    ISystemMediaTransportControlsStatics *statics = NULL;
    ISystemMediaTransportControlsDisplayUpdater *updater = NULL, *updater2 = NULL;
    IMusicDisplayProperties2 *music2 = NULL;
    IMusicDisplayProperties *music = NULL, *music_b = NULL;
    IVideoDisplayProperties *video = NULL;
    ISystemMediaTransportControls *control = NULL;
    IActivationFactory *factory;
    HSTRING_HEADER header;
    HSTRING str, ret_str;
    UINT32 len;
    HRESULT hr;
    INT32 res;

    hr = WindowsCreateString( L"Windows.Media.SystemMediaTransportControls", 42, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IActivationFactory_QueryInterface( factory, &IID_ISystemMediaTransportControlsStatics, (void **)&statics );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControlsStatics_GetForCurrentView( statics, &control );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = ISystemMediaTransportControls_get_DisplayUpdater( control, &updater );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_get_DisplayUpdater( control, &updater2 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( updater == updater2, "got updaters %p, %p.\n", updater, updater2 );
    ISystemMediaTransportControlsDisplayUpdater_Release( updater2 );

    hr = ISystemMediaTransportControlsDisplayUpdater_put_Type( updater, MediaPlaybackType_Music );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = ISystemMediaTransportControlsDisplayUpdater_get_MusicProperties( updater, &music );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControlsDisplayUpdater_get_MusicProperties( updater, &music_b );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( music == music_b, "got music properties %p, %p.\n", music, music_b );
    IMusicDisplayProperties_Release( music_b );

    hr = WindowsCreateStringReference( L"Voice Note", 10, &header, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IMusicDisplayProperties_put_Title( music, str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IMusicDisplayProperties_put_Artist( music, str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IMusicDisplayProperties_put_AlbumArtist( music, str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IMusicDisplayProperties_get_AlbumArtist( music, &ret_str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = WindowsCompareStringOrdinal( str, ret_str, &res );
    ok( hr == S_OK && !res, "got album artist %s.\n", wine_dbgstr_w( WindowsGetStringRawBuffer( ret_str, &len ) ) );
    WindowsDeleteString( ret_str );

    hr = IMusicDisplayProperties_QueryInterface( music, &IID_IMusicDisplayProperties2, (void **)&music2 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IMusicDisplayProperties2_put_AlbumTitle( music2, str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IMusicDisplayProperties2_Release( music2 );

    hr = ISystemMediaTransportControlsDisplayUpdater_get_VideoProperties( updater, &video );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IVideoDisplayProperties_put_Title( video, str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IVideoDisplayProperties_put_Subtitle( video, str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IVideoDisplayProperties_get_Subtitle( video, &ret_str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    WindowsDeleteString( ret_str );

    hr = ISystemMediaTransportControlsDisplayUpdater_Update( updater );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = ISystemMediaTransportControlsDisplayUpdater_ClearAll( updater );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IMusicDisplayProperties_get_Title( music, &ret_str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( WindowsGetStringLen( ret_str ) == 0, "got title %s.\n", wine_dbgstr_w( WindowsGetStringRawBuffer( ret_str, &len ) ) );
    WindowsDeleteString( ret_str );

    hr = ISystemMediaTransportControlsDisplayUpdater_Update( updater );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    IVideoDisplayProperties_Release( video );
    IMusicDisplayProperties_Release( music );
    ISystemMediaTransportControlsDisplayUpdater_Release( updater );
    ISystemMediaTransportControls_Release( control );
    ISystemMediaTransportControlsStatics_Release( statics );
    IActivationFactory_Release( factory );
}

static void test_playback_status( void )
{
    ISystemMediaTransportControlsDisplayUpdater *updater = NULL;
    ISystemMediaTransportControls *control = NULL;
    ISystemMediaTransportControlsStatics *statics = NULL;
    IActivationFactory *factory;
    MediaPlaybackStatus status;
    HSTRING str;
    BOOLEAN value;
    HRESULT hr;

    hr = WindowsCreateString( L"Windows.Media.SystemMediaTransportControls", 42, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IActivationFactory_QueryInterface( factory, &IID_ISystemMediaTransportControlsStatics, (void **)&statics );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControlsStatics_GetForCurrentView( statics, &control );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    /* exercise the D-Bus push paths with the controls enabled and disabled */
    hr = ISystemMediaTransportControls_put_IsEnabled( control, TRUE );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    value = FALSE;
    hr = ISystemMediaTransportControls_get_IsEnabled( control, &value );
    ok( hr == S_OK && value == TRUE, "got value %d.\n", value );

    hr = ISystemMediaTransportControls_put_PlaybackStatus( control, MediaPlaybackStatus_Playing );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    status = MediaPlaybackStatus_Closed;
    hr = ISystemMediaTransportControls_get_PlaybackStatus( control, &status );
    ok( hr == S_OK && status == MediaPlaybackStatus_Playing, "got status %d.\n", status );

    hr = ISystemMediaTransportControls_put_PlaybackStatus( control, MediaPlaybackStatus_Paused );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_put_PlaybackStatus( control, MediaPlaybackStatus_Stopped );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = ISystemMediaTransportControls_put_IsPlayEnabled( control, TRUE );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_put_IsNextEnabled( control, TRUE );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_put_IsPreviousEnabled( control, TRUE );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_put_IsPauseEnabled( control, TRUE );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_put_IsStopEnabled( control, TRUE );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = ISystemMediaTransportControls_get_DisplayUpdater( control, &updater );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControlsDisplayUpdater_Update( updater );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ISystemMediaTransportControlsDisplayUpdater_Release( updater );

    hr = ISystemMediaTransportControls_put_IsEnabled( control, FALSE );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    ISystemMediaTransportControls_Release( control );
    ISystemMediaTransportControlsStatics_Release( statics );
    IActivationFactory_Release( factory );
}

static struct test_handler live_handler;

static void test_live( void )
{
    ISystemMediaTransportControlsStatics *statics = NULL;
    ISystemMediaTransportControlsDisplayUpdater *updater = NULL;
    IMusicDisplayProperties *music = NULL;
    ISystemMediaTransportControls *control = NULL;
    IActivationFactory *factory;
    EventRegistrationToken token;
    HSTRING_HEADER header;
    HSTRING str;
    HRESULT hr;

    hr = WindowsCreateString( L"Windows.Media.SystemMediaTransportControls", 42, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IActivationFactory_QueryInterface( factory, &IID_ISystemMediaTransportControlsStatics, (void **)&statics );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControlsStatics_GetForCurrentView( statics, &control );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    init_test_handler( &live_handler );
    token.value = 0;
    hr = ISystemMediaTransportControls_add_ButtonPressed( control,
            &live_handler.ITypedEventHandler_SystemMediaTransportControls_SystemMediaTransportControlsButtonPressedEventArgs_iface,
            &token );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = ISystemMediaTransportControls_get_DisplayUpdater( control, &updater );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControlsDisplayUpdater_put_Type( updater, MediaPlaybackType_Music );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControlsDisplayUpdater_get_MusicProperties( updater, &music );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = WindowsCreateStringReference( L"MPRIS Title", 11, &header, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IMusicDisplayProperties_put_Title( music, str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IMusicDisplayProperties_put_Artist( music, str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControlsDisplayUpdater_Update( updater );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = ISystemMediaTransportControls_put_IsEnabled( control, TRUE );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControls_put_IsPlayEnabled( control, TRUE );
    hr = ISystemMediaTransportControls_put_IsPauseEnabled( control, TRUE );
    hr = ISystemMediaTransportControls_put_IsStopEnabled( control, TRUE );
    hr = ISystemMediaTransportControls_put_IsNextEnabled( control, TRUE );
    hr = ISystemMediaTransportControls_put_IsPreviousEnabled( control, TRUE );
    hr = ISystemMediaTransportControls_put_PlaybackStatus( control, MediaPlaybackStatus_Playing );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    for (unsigned int i = 0; i < 60; i++)
    {
        printf( "LIVE tick %u calls %lu last %d\n", i, live_handler.calls, live_handler.last_button );
        fflush( stdout );
        Sleep( 500 );
    }

    ISystemMediaTransportControls_remove_ButtonPressed( control, token );
    IMusicDisplayProperties_Release( music );
    ISystemMediaTransportControlsDisplayUpdater_Release( updater );
    ISystemMediaTransportControls_Release( control );
    ISystemMediaTransportControlsStatics_Release( statics );
    IActivationFactory_Release( factory );
}

static BOOL iid_list_has( const IID *iids, ULONG count, const IID *want )
{
    ULONG i;

    for (i = 0; i < count; i++)
        if (IsEqualGUID( &iids[i], want )) return TRUE;
    return FALSE;
}

static BOOL check_rcn( unsigned int line, void *obj, const WCHAR *want )
{
    HSTRING cls = NULL;
    const WCHAR *raw;
    HRESULT hr;

    hr = IInspectable_GetRuntimeClassName( (IInspectable *)obj, &cls );
    ok_(__FILE__, line)( hr == S_OK && cls, "GetRuntimeClassName hr %#lx.\n", hr );
    if (!cls) return FALSE;
    raw = WindowsGetStringRawBuffer( cls, NULL );
    if (raw && !lstrcmpW( raw, want ))
    {
        WindowsDeleteString( cls );
        return TRUE;
    }
    ok_(__FILE__, line)( FALSE, "runtime class %s, expected %s.\n",
                         wine_dbgstr_w( raw ), wine_dbgstr_w( want ) );
    WindowsDeleteString( cls );
    return FALSE;
}

/* The migrated flat-slot objects serve canonical QI identity, the face IID
 * table through GetIids, runtime class names, trust level and the preserved
 * per-instance tracker-face hook. */
static void test_winrt_flat_faces( void )
{
    static const GUID bogus_iid =
        { 0x0badf003, 0x5678, 0x1234, { 0xa1, 0xb2, 0xc3, 0xd4, 0xe5, 0xf6, 0x07, 0x18 } };
    IActivationFactory *factory;
    ISystemMediaTransportControlsStatics *statics;
    ISystemMediaTransportControlsDisplayUpdater *updater;
    IMusicDisplayProperties2 *music2;
    IMusicDisplayProperties *music;
    IVideoDisplayProperties *video;
    ISystemMediaTransportControls *control;
    IUnknown *unk;
    IID *iids;
    TrustLevel level;
    HSTRING str;
    ULONG count;
    HRESULT hr;

    hr = WindowsCreateString( L"Windows.Media.SystemMediaTransportControls", 42, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    if (hr == REGDB_E_CLASSNOTREG) return;

    count = 0; iids = NULL;
    hr = IActivationFactory_GetIids( factory, &count, &iids );
    ok( hr == S_OK && count == 3 && iids, "factory GetIids hr %#lx count %lu.\n", hr, count );
    if (iids)
    {
        ok( iid_list_has( iids, count, &IID_IActivationFactory ), "missing IActivationFactory.\n" );
        ok( iid_list_has( iids, count, &IID_ISystemMediaTransportControlsInterop ),
            "missing ISystemMediaTransportControlsInterop.\n" );
        ok( iid_list_has( iids, count, &IID_ISystemMediaTransportControlsStatics ),
            "missing ISystemMediaTransportControlsStatics.\n" );
        CoTaskMemFree( iids );
    }
    ok( check_rcn( __LINE__, factory, L"Windows.Media.SystemMediaTransportControls" ),
        "factory runtime class.\n" );
    level = (TrustLevel)0xdeadbeef;
    hr = IActivationFactory_GetTrustLevel( factory, &level );
    ok( hr == S_OK && level == BaseTrust, "factory trust hr %#lx level %u.\n", hr, level );
    unk = (void *)0xdeadbeef;
    hr = IUnknown_QueryInterface( (IUnknown *)factory, &bogus_iid, (void **)&unk );
    ok( hr == E_NOINTERFACE && !unk, "factory bogus QI hr %#lx out %p.\n", hr, unk );
    unk = (void *)0xdeadbeef;
    hr = IUnknown_QueryInterface( (IUnknown *)factory, &IID_IReferenceTracker_wine, (void **)&unk );
    ok( hr == S_OK && unk, "factory tracker QI hr %#lx out %p.\n", hr, unk );
    if (unk) IUnknown_Release( unk );

    hr = IActivationFactory_QueryInterface( factory, &IID_ISystemMediaTransportControlsStatics,
                                            (void **)&statics );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = ISystemMediaTransportControlsStatics_GetForCurrentView( statics, &control );
    ok( hr == S_OK && control, "GetForCurrentView hr %#lx.\n", hr );
    if (!control) goto done_statics;

    count = 0; iids = NULL;
    hr = IInspectable_GetIids( (IInspectable *)control, &count, &iids );
    ok( hr == S_OK && count == 1 && iids, "control GetIids hr %#lx count %lu.\n", hr, count );
    if (iids)
    {
        ok( IsEqualGUID( &iids[0], &IID_ISystemMediaTransportControls ), "control IID mismatch.\n" );
        CoTaskMemFree( iids );
    }
    ok( check_rcn( __LINE__, control, L"Windows.Media.SystemMediaTransportControls" ),
        "control runtime class.\n" );
    unk = (void *)0xdeadbeef;
    hr = IUnknown_QueryInterface( (IUnknown *)control, &bogus_iid, (void **)&unk );
    ok( hr == E_NOINTERFACE && !unk, "control bogus QI hr %#lx out %p.\n", hr, unk );
    unk = (void *)0xdeadbeef;
    hr = IUnknown_QueryInterface( (IUnknown *)control, &IID_IReferenceTracker_wine, (void **)&unk );
    ok( hr == S_OK && unk, "control tracker QI hr %#lx out %p.\n", hr, unk );
    if (unk) IUnknown_Release( unk );

    hr = ISystemMediaTransportControls_get_DisplayUpdater( control, &updater );
    ok( hr == S_OK && updater, "get_DisplayUpdater hr %#lx.\n", hr );
    if (updater)
    {
        count = 0; iids = NULL;
        hr = IInspectable_GetIids( (IInspectable *)updater, &count, &iids );
        ok( hr == S_OK && count == 1 && iids, "updater GetIids hr %#lx count %lu.\n", hr, count );
        if (iids)
        {
            ok( IsEqualGUID( &iids[0], &IID_ISystemMediaTransportControlsDisplayUpdater ),
                "updater IID mismatch.\n" );
            CoTaskMemFree( iids );
        }
        ok( check_rcn( __LINE__, updater,
                       L"Windows.Media.SystemMediaTransportControlsDisplayUpdater" ),
            "updater runtime class.\n" );
        unk = (void *)0xdeadbeef;
        hr = IUnknown_QueryInterface( (IUnknown *)updater, &IID_IReferenceTracker_wine, (void **)&unk );
        ok( hr == S_OK && unk, "updater tracker QI hr %#lx out %p.\n", hr, unk );
        if (unk) IUnknown_Release( unk );

        hr = ISystemMediaTransportControlsDisplayUpdater_get_MusicProperties( updater, &music );
        ok( hr == S_OK && music, "get_MusicProperties hr %#lx.\n", hr );
        if (music)
        {
            count = 0; iids = NULL;
            hr = IInspectable_GetIids( (IInspectable *)music, &count, &iids );
            ok( hr == S_OK && count == 2 && iids, "music GetIids hr %#lx count %lu.\n", hr, count );
            if (iids)
            {
                ok( iid_list_has( iids, count, &IID_IMusicDisplayProperties ),
                    "missing IMusicDisplayProperties.\n" );
                ok( iid_list_has( iids, count, &IID_IMusicDisplayProperties2 ),
                    "missing IMusicDisplayProperties2.\n" );
                CoTaskMemFree( iids );
            }
            ok( check_rcn( __LINE__, music, L"Windows.Media.MusicDisplayProperties" ),
                "music runtime class.\n" );
            unk = (void *)0xdeadbeef;
            hr = IUnknown_QueryInterface( (IUnknown *)music, &bogus_iid, (void **)&unk );
            ok( hr == E_NOINTERFACE && !unk, "music bogus QI hr %#lx out %p.\n", hr, unk );

            hr = IMusicDisplayProperties_QueryInterface( music, &IID_IMusicDisplayProperties2,
                                                         (void **)&music2 );
            ok( hr == S_OK && music2, "music2 QI hr %#lx.\n", hr );
            if (music2)
            {
                unk = (void *)0xdeadbeef;
                hr = IMusicDisplayProperties2_QueryInterface( music2, &IID_IReferenceTracker_wine,
                                                              (void **)&unk );
                ok( hr == S_OK && unk, "music2 tracker QI hr %#lx out %p.\n", hr, unk );
                if (unk) IUnknown_Release( unk );
            }
        }

        hr = ISystemMediaTransportControlsDisplayUpdater_get_VideoProperties( updater, &video );
        ok( hr == S_OK && video, "get_VideoProperties hr %#lx.\n", hr );
        if (video)
        {
            count = 0; iids = NULL;
            hr = IInspectable_GetIids( (IInspectable *)video, &count, &iids );
            ok( hr == S_OK && count == 1 && iids, "video GetIids hr %#lx count %lu.\n", hr, count );
            if (iids)
            {
                ok( IsEqualGUID( &iids[0], &IID_IVideoDisplayProperties ), "video IID mismatch.\n" );
                CoTaskMemFree( iids );
            }
            ok( check_rcn( __LINE__, video, L"Windows.Media.VideoDisplayProperties" ),
                "video runtime class.\n" );
            unk = (void *)0xdeadbeef;
            hr = IUnknown_QueryInterface( (IUnknown *)video, &IID_IReferenceTracker_wine, (void **)&unk );
            ok( hr == S_OK && unk, "video tracker QI hr %#lx out %p.\n", hr, unk );
            if (unk) IUnknown_Release( unk );
            IVideoDisplayProperties_Release( video );
        }
        if (music2) IMusicDisplayProperties2_Release( music2 );
        if (music) IMusicDisplayProperties_Release( music );
        ISystemMediaTransportControlsDisplayUpdater_Release( updater );
    }
    ISystemMediaTransportControls_Release( control );

done_statics:
    ISystemMediaTransportControlsStatics_Release( statics );
    IActivationFactory_Release( factory );
}

START_TEST(mediacontrol)
{
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    if (strstr( GetCommandLineA(), "live" ))
    {
        test_live();
        RoUninitialize();
        return;
    }

    test_MediaControlStatics();
    test_ButtonPressed();
    test_DisplayUpdater_state();
    test_playback_status();
    test_winrt_flat_faces();

    RoUninitialize();
}
