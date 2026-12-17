/* WinRT Windows.Media.Playback.MediaPlayer Implementation
 *
 * Copyright (C) 2025 Mohamad Al-Jaf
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
#include "private.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(mediaplayer);

static const GUID IID_IClosable_local =
    { 0x30d5a829, 0x7fa4, 0x4026, {0x83, 0xbb, 0xd7, 0x5b, 0xae, 0x4e, 0xa9, 0x9e} };
static const GUID IID_IMediaPlayerSource2_local =
    { 0x82449b9f, 0x7322, 0x4c0b, {0xb0, 0x3b, 0x3e, 0x69, 0xa4, 0x82, 0x60, 0xc5} };
static const GUID IID_IMediaPlayer3_local =
    { 0xee0660da, 0x031b, 0x4feb, {0xbd, 0x9b, 0x92, 0xe0, 0xa0, 0xa8, 0xd2, 0x99} };
static const GUID IID_IMediaPlaybackSession_local =
    { 0xc32b683d, 0x0407, 0x41ba, {0x89, 0x46, 0x8b, 0x34, 0x5a, 0x5a, 0x54, 0x35} };
static const GUID IID_IMediaPlaybackSession2_local =
    { 0x14952325, 0x7107, 0x44f5, {0xb1, 0x29, 0x73, 0x21, 0x63, 0x2d, 0x6b, 0x4f} };
static const GUID IID_IMediaPlaybackSession3_local =
    { 0x1e60a86b, 0x2d2a, 0x4d04, {0x88, 0x38, 0xec, 0x25, 0x58, 0xc3, 0x92, 0xa3} };
static const GUID IID_IMediaPlaybackCommandManager_local =
    { 0x5acee5a6, 0x5cb6, 0x4a5a, {0x85, 0x21, 0xcc, 0x86, 0xb1, 0xc1, 0xed, 0x37} };
static const GUID IID_IMediaBreakManager_local =
    { 0x92a25f1f, 0x4191, 0x4c26, {0xa7, 0xf7, 0x1b, 0x95, 0x9a, 0x04, 0xc6, 0xf1} };
static const GUID IID_IMediaPlaybackCommandManagerCommandBehavior_local =
    { 0x786c1f1f, 0xd035, 0x445e, {0xa1, 0xdb, 0xf1, 0x4d, 0x5f, 0x8d, 0x0c, 0x7f} };

struct media_player
{
    IMediaPlayer IMediaPlayer_iface;
    IMediaPlayer2 IMediaPlayer2_iface;
    const void *IClosable_vtbl;
    const void *IMediaPlayerSource2_vtbl;
    const void *IMediaPlayer3_vtbl;
    LONG ref;

    ISystemMediaTransportControls *controls;
    HWND window;
    CRITICAL_SECTION session_cs;
    boolean auto_play;
    boolean is_looping;
    boolean is_muted;
    double volume;
    double playback_rate;
    IUnknown *source;
    INT64 next_token;
    MediaPlayerAudioCategory audio_category;
    MediaPlayerAudioDeviceType audio_device_type;
    double audio_balance;
    boolean real_time_playback;
    INT64 timeline_offset;
    INT32 stereo_mode;
    struct mp_session *session;
};

static inline struct media_player *impl_from_IMediaPlayer( IMediaPlayer *iface )
{
    return CONTAINING_RECORD( iface, struct media_player, IMediaPlayer_iface );
}

static HRESULT WINAPI media_player_QueryInterface( IMediaPlayer *iface, REFIID iid, void **out )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    HRESULT hr;

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IMediaPlayer ))
    {
        *out = &impl->IMediaPlayer_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IMediaPlayer2 ))
    {
        *out = &impl->IMediaPlayer2_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IClosable_local ))
    {
        *out = &impl->IClosable_vtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IMediaPlayerSource2_local ))
    {
        *out = &impl->IMediaPlayerSource2_vtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IMediaPlayer3_local ))
    {
        *out = &impl->IMediaPlayer3_vtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }

    hr = winrt_tracker_face( impl, iid, out );
    if (hr != E_NOINTERFACE) return hr;

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI media_player_AddRef( IMediaPlayer *iface )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI media_player_Release( IMediaPlayer *iface )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );

    if (!ref)
    {
        if (impl->source) IUnknown_Release( impl->source );
        ISystemMediaTransportControls_Release( impl->controls );
        DestroyWindow( impl->window );
        DeleteCriticalSection( &impl->session_cs );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI media_player_GetIids( IMediaPlayer *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI media_player_GetRuntimeClassName( IMediaPlayer *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI media_player_GetTrustLevel( IMediaPlayer *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI media_player_get_AutoPlay( IMediaPlayer *iface, boolean *value )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (!value) return E_POINTER;
    *value = impl->auto_play;
    return S_OK;
}

static HRESULT WINAPI media_player_put_AutoPlay( IMediaPlayer *iface, boolean value )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    impl->auto_play = value;
    return S_OK;
}

static HRESULT WINAPI media_player_get_NaturalDuration( IMediaPlayer *iface, TimeSpan *value )
{
    if (!value) return E_POINTER;
    value->Duration = 0;
    return S_OK;
}

static HRESULT WINAPI media_player_get_Position( IMediaPlayer *iface, TimeSpan *value )
{
    if (!value) return E_POINTER;
    value->Duration = 0;
    return S_OK;
}

static HRESULT WINAPI media_player_put_Position( IMediaPlayer *iface, TimeSpan value )
{
    return S_OK;
}

static HRESULT WINAPI media_player_get_BufferingProgress( IMediaPlayer *iface, DOUBLE *value )
{
    if (!value) return E_POINTER;
    *value = 1.0;
    return S_OK;
}

static HRESULT WINAPI media_player_get_CurrentState( IMediaPlayer *iface, MediaPlayerState *value )
{
    if (!value) return E_POINTER;
    *value = MediaPlayerState_Closed;
    return S_OK;
}

static HRESULT WINAPI media_player_get_CanSeek( IMediaPlayer *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI media_player_get_CanPause( IMediaPlayer *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI media_player_get_IsLoopingEnabled( IMediaPlayer *iface, boolean *value )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (!value) return E_POINTER;
    *value = impl->is_looping;
    return S_OK;
}

static HRESULT WINAPI media_player_put_IsLoopingEnabled( IMediaPlayer *iface, boolean value )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    impl->is_looping = value;
    return S_OK;
}

static HRESULT WINAPI media_player_get_IsProtected( IMediaPlayer *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI media_player_get_IsMuted( IMediaPlayer *iface, boolean *value )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (!value) return E_POINTER;
    *value = impl->is_muted;
    return S_OK;
}

static HRESULT WINAPI media_player_put_IsMuted( IMediaPlayer *iface, boolean value )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    impl->is_muted = value;
    return S_OK;
}

static HRESULT WINAPI media_player_get_PlaybackRate( IMediaPlayer *iface, DOUBLE *value )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (!value) return E_POINTER;
    *value = impl->playback_rate;
    return S_OK;
}

static HRESULT WINAPI media_player_put_PlaybackRate( IMediaPlayer *iface, DOUBLE value )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    impl->playback_rate = value;
    return S_OK;
}

static HRESULT WINAPI media_player_get_Volume( IMediaPlayer *iface, DOUBLE *value )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (!value) return E_POINTER;
    *value = impl->volume;
    return S_OK;
}

static HRESULT WINAPI media_player_put_Volume( IMediaPlayer *iface, DOUBLE value )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    impl->volume = value;
    return S_OK;
}

static HRESULT WINAPI media_player_get_PlaybackMediaMarkers( IMediaPlayer *iface, IPlaybackMediaMarkerSequence **value )
{
    if (value) *value = NULL;
    return S_OK;
}

static HRESULT WINAPI media_player_add_MediaOpened( IMediaPlayer *iface, ITypedEventHandler_MediaPlayer_IInspectable *value, EventRegistrationToken *token )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (token) token->value = InterlockedIncrement64( &impl->next_token );
    return S_OK;
}

static HRESULT WINAPI media_player_remove_MediaOpened( IMediaPlayer *iface, EventRegistrationToken token )
{
    return S_OK;
}

static HRESULT WINAPI media_player_add_MediaEnded( IMediaPlayer *iface, ITypedEventHandler_MediaPlayer_IInspectable *value, EventRegistrationToken *token )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (token) token->value = InterlockedIncrement64( &impl->next_token );
    return S_OK;
}

static HRESULT WINAPI media_player_remove_MediaEnded( IMediaPlayer *iface, EventRegistrationToken token )
{
    return S_OK;
}

static HRESULT WINAPI media_player_add_MediaFailed( IMediaPlayer *iface, ITypedEventHandler_MediaPlayer_MediaPlayerFailedEventArgs *value,
                                                    EventRegistrationToken *token )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (token) token->value = InterlockedIncrement64( &impl->next_token );
    return S_OK;
}

static HRESULT WINAPI media_player_remove_MediaFailed( IMediaPlayer *iface, EventRegistrationToken token )
{
    return S_OK;
}

static HRESULT WINAPI media_player_add_CurrentStateChanged( IMediaPlayer *iface, ITypedEventHandler_MediaPlayer_IInspectable *value,
                                                            EventRegistrationToken *token )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (token) token->value = InterlockedIncrement64( &impl->next_token );
    return S_OK;
}

static HRESULT WINAPI media_player_remove_CurrentStateChanged( IMediaPlayer *iface, EventRegistrationToken token )
{
    return S_OK;
}

static HRESULT WINAPI media_player_add_PlaybackMediaMarkerReached( IMediaPlayer *iface, ITypedEventHandler_MediaPlayer_PlaybackMediaMarkerReachedEventArgs *value,
                                                                   EventRegistrationToken *token )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (token) token->value = InterlockedIncrement64( &impl->next_token );
    return S_OK;
}

static HRESULT WINAPI media_player_remove_PlaybackMediaMarkerReached( IMediaPlayer *iface, EventRegistrationToken token )
{
    return S_OK;
}

static HRESULT WINAPI media_player_add_MediaPlayerRateChanged( IMediaPlayer *iface, ITypedEventHandler_MediaPlayer_MediaPlayerRateChangedEventArgs *value,
                                                               EventRegistrationToken *token )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (token) token->value = InterlockedIncrement64( &impl->next_token );
    return S_OK;
}

static HRESULT WINAPI media_player_remove_MediaPlayerRateChanged( IMediaPlayer *iface, EventRegistrationToken token )
{
    return S_OK;
}

static HRESULT WINAPI media_player_add_VolumeChanged( IMediaPlayer *iface, ITypedEventHandler_MediaPlayer_IInspectable *value, EventRegistrationToken *token )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (token) token->value = InterlockedIncrement64( &impl->next_token );
    return S_OK;
}

static HRESULT WINAPI media_player_remove_VolumeChanged( IMediaPlayer *iface, EventRegistrationToken token )
{
    return S_OK;
}

static HRESULT WINAPI media_player_add_SeekCompleted( IMediaPlayer *iface, ITypedEventHandler_MediaPlayer_IInspectable *value, EventRegistrationToken *token )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (token) token->value = InterlockedIncrement64( &impl->next_token );
    return S_OK;
}

static HRESULT WINAPI media_player_remove_SeekCompleted( IMediaPlayer *iface, EventRegistrationToken token )
{
    return S_OK;
}

static HRESULT WINAPI media_player_add_BufferingStarted( IMediaPlayer *iface, ITypedEventHandler_MediaPlayer_IInspectable *value, EventRegistrationToken *token )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (token) token->value = InterlockedIncrement64( &impl->next_token );
    return S_OK;
}

static HRESULT WINAPI media_player_remove_BufferingStarted( IMediaPlayer *iface, EventRegistrationToken token )
{
    return S_OK;
}

static HRESULT WINAPI media_player_add_BufferingEnded( IMediaPlayer *iface, ITypedEventHandler_MediaPlayer_IInspectable *value, EventRegistrationToken *token )
{
    struct media_player *impl = impl_from_IMediaPlayer( iface );
    if (token) token->value = InterlockedIncrement64( &impl->next_token );
    return S_OK;
}

static HRESULT WINAPI media_player_remove_BufferingEnded( IMediaPlayer *iface, EventRegistrationToken token )
{
    return S_OK;
}

static HRESULT WINAPI media_player_Play( IMediaPlayer *iface )
{
    return S_OK;
}

static HRESULT WINAPI media_player_Pause( IMediaPlayer *iface )
{
    return S_OK;
}

static HRESULT WINAPI media_player_SetUriSource( IMediaPlayer *iface, IUriRuntimeClass *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static const struct IMediaPlayerVtbl media_player_vtbl =
{
    /* IUnknown methods */
    media_player_QueryInterface,
    media_player_AddRef,
    media_player_Release,
    /* IInspectable methods */
    media_player_GetIids,
    media_player_GetRuntimeClassName,
    media_player_GetTrustLevel,
    /* IMediaPlayer methods */
    media_player_get_AutoPlay,
    media_player_put_AutoPlay,
    media_player_get_NaturalDuration,
    media_player_get_Position,
    media_player_put_Position,
    media_player_get_BufferingProgress,
    media_player_get_CurrentState,
    media_player_get_CanSeek,
    media_player_get_CanPause,
    media_player_get_IsLoopingEnabled,
    media_player_put_IsLoopingEnabled,
    media_player_get_IsProtected,
    media_player_get_IsMuted,
    media_player_put_IsMuted,
    media_player_get_PlaybackRate,
    media_player_put_PlaybackRate,
    media_player_get_Volume,
    media_player_put_Volume,
    media_player_get_PlaybackMediaMarkers,
    media_player_add_MediaOpened,
    media_player_remove_MediaOpened,
    media_player_add_MediaEnded,
    media_player_remove_MediaEnded,
    media_player_add_MediaFailed,
    media_player_remove_MediaFailed,
    media_player_add_CurrentStateChanged,
    media_player_remove_CurrentStateChanged,
    media_player_add_PlaybackMediaMarkerReached,
    media_player_remove_PlaybackMediaMarkerReached,
    media_player_add_MediaPlayerRateChanged,
    media_player_remove_MediaPlayerRateChanged,
    media_player_add_VolumeChanged,
    media_player_remove_VolumeChanged,
    media_player_add_SeekCompleted,
    media_player_remove_SeekCompleted,
    media_player_add_BufferingStarted,
    media_player_remove_BufferingStarted,
    media_player_add_BufferingEnded,
    media_player_remove_BufferingEnded,
    media_player_Play,
    media_player_Pause,
    media_player_SetUriSource,
};

DEFINE_IINSPECTABLE( media_player2, IMediaPlayer2, struct media_player, IMediaPlayer_iface )

static HRESULT WINAPI media_player2_get_SystemMediaTransportControls( IMediaPlayer2 *iface, ISystemMediaTransportControls **value )
{
    struct media_player *impl = impl_from_IMediaPlayer2( iface );

    TRACE( "iface %p, value %p\n", iface, value );

    *value = impl->controls;
    ISystemMediaTransportControls_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI media_player2_get_AudioCategory( IMediaPlayer2 *iface, MediaPlayerAudioCategory *value )
{
    struct media_player *impl = impl_from_IMediaPlayer2( iface );
    if (!value) return E_POINTER;
    *value = impl->audio_category;
    return S_OK;
}

static HRESULT WINAPI media_player2_put_AudioCategory( IMediaPlayer2 *iface, MediaPlayerAudioCategory value )
{
    struct media_player *impl = impl_from_IMediaPlayer2( iface );
    impl->audio_category = value;
    return S_OK;
}

static HRESULT WINAPI media_player2_get_AudioDeviceType( IMediaPlayer2 *iface, MediaPlayerAudioDeviceType *value )
{
    struct media_player *impl = impl_from_IMediaPlayer2( iface );
    if (!value) return E_POINTER;
    *value = impl->audio_device_type;
    return S_OK;
}

static HRESULT WINAPI media_player2_put_AudioDeviceType( IMediaPlayer2 *iface, MediaPlayerAudioDeviceType value )
{
    struct media_player *impl = impl_from_IMediaPlayer2( iface );
    impl->audio_device_type = value;
    return S_OK;
}

static const struct IMediaPlayer2Vtbl media_player2_vtbl =
{
    /* IUnknown methods */
    media_player2_QueryInterface,
    media_player2_AddRef,
    media_player2_Release,
    /* IInspectable methods */
    media_player2_GetIids,
    media_player2_GetRuntimeClassName,
    media_player2_GetTrustLevel,
    /* IMediaPlayer2 methods */
    media_player2_get_SystemMediaTransportControls,
    media_player2_get_AudioCategory,
    media_player2_put_AudioCategory,
    media_player2_get_AudioDeviceType,
    media_player2_put_AudioDeviceType,
};

struct media_player_statics
{
    struct winrt_obj core;
    IActivationFactory IActivationFactory_iface;
};

static inline struct media_player_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct media_player_statics, IActivationFactory_iface );
}

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct media_player_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct media_player_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct media_player_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_release( &impl->core );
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

static HRESULT get_system_media_transport_controls( HWND *window, ISystemMediaTransportControls **controls )
{
    static const WCHAR *media_control_statics_name = L"Windows.Media.SystemMediaTransportControls";
    ISystemMediaTransportControlsInterop *media_control_interop_statics = NULL;
    HSTRING str = NULL;
    HRESULT hr;
    HWND hwnd;

    FIXME( "shell integration not implemented.\n" );

    if (!(hwnd = CreateWindowExW( 0, L"static", NULL, WS_POPUP, 0, 0, 0, 0, NULL, NULL, GetModuleHandleW( NULL ), NULL ))) return HRESULT_FROM_WIN32( GetLastError() );

    if (FAILED(hr = WindowsCreateString( media_control_statics_name, wcslen( media_control_statics_name ), &str ))) goto done;
    hr = RoGetActivationFactory( str, &IID_ISystemMediaTransportControlsInterop, (void **)&media_control_interop_statics );
    if (SUCCEEDED(hr))
    {
        hr = ISystemMediaTransportControlsInterop_GetForWindow( media_control_interop_statics, hwnd, &IID_ISystemMediaTransportControls, (void **)controls );
        ISystemMediaTransportControlsInterop_Release( media_control_interop_statics );
    }
    WindowsDeleteString( str );

done:
    if (FAILED(hr)) DestroyWindow( hwnd );
    else *window = hwnd;
    return hr;
}

static HRESULT WINAPI mp_closable_QI( void *iface, REFIID iid, void **out )
{
    struct media_player *impl = CONTAINING_RECORD( iface, struct media_player, IClosable_vtbl );
    return media_player_QueryInterface( &impl->IMediaPlayer_iface, iid, out );
}
static ULONG WINAPI mp_closable_AddRef( void *iface )
{
    struct media_player *impl = CONTAINING_RECORD( iface, struct media_player, IClosable_vtbl );
    return media_player_AddRef( &impl->IMediaPlayer_iface );
}
static ULONG WINAPI mp_closable_Release( void *iface )
{
    struct media_player *impl = CONTAINING_RECORD( iface, struct media_player, IClosable_vtbl );
    return media_player_Release( &impl->IMediaPlayer_iface );
}
static HRESULT WINAPI mp_closable_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI mp_closable_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Media.Playback.MediaPlayer";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI mp_closable_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI mp_closable_Close( void *iface ) { return S_OK; }

static const void * const mp_closable_vtbl[] =
{
    mp_closable_QI, mp_closable_AddRef, mp_closable_Release,
    mp_closable_GetIids, mp_closable_GetRuntimeClassName, mp_closable_GetTrustLevel,
    mp_closable_Close,
};

static HRESULT WINAPI mp_src2_QI( void *iface, REFIID iid, void **out )
{
    struct media_player *impl = CONTAINING_RECORD( iface, struct media_player, IMediaPlayerSource2_vtbl );
    return media_player_QueryInterface( &impl->IMediaPlayer_iface, iid, out );
}
static ULONG WINAPI mp_src2_AddRef( void *iface )
{
    struct media_player *impl = CONTAINING_RECORD( iface, struct media_player, IMediaPlayerSource2_vtbl );
    return media_player_AddRef( &impl->IMediaPlayer_iface );
}
static ULONG WINAPI mp_src2_Release( void *iface )
{
    struct media_player *impl = CONTAINING_RECORD( iface, struct media_player, IMediaPlayerSource2_vtbl );
    return media_player_Release( &impl->IMediaPlayer_iface );
}
static HRESULT WINAPI mp_src2_get_Source( void *iface, IUnknown **src )
{
    struct media_player *impl = CONTAINING_RECORD( iface, struct media_player, IMediaPlayerSource2_vtbl );
    TRACE( "iface %p, src %p\n", iface, src );
    if (!src) return E_POINTER;
    if (!impl->source)
    {
        /* Windows initializes MediaPlayer.Source with a MediaPlaybackList. */
        static const WCHAR list_name[] = L"Windows.Media.Playback.MediaPlaybackList";
        IActivationFactory *factory = NULL;
        HSTRING str = NULL;
        if (SUCCEEDED(WindowsCreateString( list_name, ARRAY_SIZE(list_name) - 1, &str ))
            && SUCCEEDED(RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory )))
        {
            IInspectable *instance = NULL;
            if (SUCCEEDED( IActivationFactory_ActivateInstance( factory, &instance )) && instance)
            {
                IInspectable_QueryInterface( instance, &IID_IUnknown, (void **)&impl->source );
                IInspectable_Release( instance );
            }
            IActivationFactory_Release( factory );
        }
        WindowsDeleteString( str );
    }
    *src = impl->source;
    if (*src) IUnknown_AddRef( *src );
    return S_OK;
}
static HRESULT WINAPI mp_src2_put_Source( void *iface, IUnknown *src )
{
    struct media_player *impl = CONTAINING_RECORD( iface, struct media_player, IMediaPlayerSource2_vtbl );
    TRACE( "iface %p, src %p\n", iface, src );
    if (impl->source) IUnknown_Release( impl->source );
    impl->source = src;
    if (src) IUnknown_AddRef( src );
    return S_OK;
}

static const void * const mp_src2_vtbl[] =
{
    mp_src2_QI, mp_src2_AddRef, mp_src2_Release,
    mp_closable_GetIids, mp_closable_GetRuntimeClassName, mp_closable_GetTrustLevel,
    mp_src2_get_Source, mp_src2_put_Source,
};

/* MediaPlaybackSession */
struct mp_session
{
    const void * const *vtbl1;
    const void * const *vtbl2;
    const void * const *vtbl3;
    LONG ref;
    struct media_player *player;
    INT32 state;
    INT64 position;
    double rate;
    UINT32 width;
    UINT32 height;
};
static const void * const mp_sess1_vtbl[];
static const void * const mp_sess2_vtbl[];
static const void * const mp_sess3_vtbl[];
static struct mp_session *mp_sess_from_iface( void *iface )
{
    const void * const *vt = *(const void * const **)iface;
    if (vt == mp_sess1_vtbl) return CONTAINING_RECORD( iface, struct mp_session, vtbl1 );
    if (vt == mp_sess2_vtbl) return CONTAINING_RECORD( iface, struct mp_session, vtbl2 );
    return CONTAINING_RECORD( iface, struct mp_session, vtbl3 );
}
static HRESULT WINAPI mp_sess_QI( void *iface, REFIID iid, void **out )
{
    struct mp_session *impl = mp_sess_from_iface( iface );
    HRESULT hr;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IMediaPlaybackSession_local ))
        *out = &impl->vtbl1;
    else if (IsEqualGUID( iid, &IID_IMediaPlaybackSession2_local ))
        *out = &impl->vtbl2;
    else if (IsEqualGUID( iid, &IID_IMediaPlaybackSession3_local ))
        *out = &impl->vtbl3;
    else
    {
        hr = winrt_tracker_face( impl, iid, out );
        if (hr != E_NOINTERFACE) return hr;

        FIXME( "mp_sess unsupported iid %s\n", debugstr_guid( iid ) );
        *out = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement( &impl->ref );
    return S_OK;
}
static ULONG WINAPI mp_sess_AddRef( void *iface ) { return InterlockedIncrement( &mp_sess_from_iface( iface )->ref ); }
static ULONG WINAPI mp_sess_Release( void *iface )
{
    struct mp_session *impl = mp_sess_from_iface( iface );
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r)
    {
        if (impl->player)
        {
            EnterCriticalSection( &impl->player->session_cs );
            if (impl->player->session == impl) impl->player->session = NULL;
            LeaveCriticalSection( &impl->player->session_cs );
            media_player_Release( &impl->player->IMediaPlayer_iface );
        }
        free( impl );
    }
    return r;
}
static HRESULT WINAPI mp_sess_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI mp_sess_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Media.Playback.MediaPlaybackSession", 43, n ); }
static HRESULT WINAPI mp_sess_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI mp_sess_add_ev( void *iface, void *h, EventRegistrationToken *t )
{
    TRACE( "iface %p, h %p\n", iface, h );
    if (t) t->value = 1;
    return S_OK;
}
static HRESULT WINAPI mp_sess_rem_ev( void *iface, EventRegistrationToken t ) { return S_OK; }
static HRESULT WINAPI mp_sess_get_Player( void *iface, void **out )
{
    struct mp_session *impl = mp_sess_from_iface( iface );
    TRACE( "iface %p, out %p\n", iface, out );
    if (!out) return E_POINTER;
    *out = &impl->player->IMediaPlayer_iface;
    media_player_AddRef( &impl->player->IMediaPlayer_iface );
    return S_OK;
}
static HRESULT WINAPI mp_sess_get_NaturalDuration( void *iface, INT64 *v ) { if (v) *v = 0; return S_OK; }
static HRESULT WINAPI mp_sess_get_Position( void *iface, INT64 *v ) { if (v) *v = mp_sess_from_iface( iface )->position; return S_OK; }
static HRESULT WINAPI mp_sess_put_Position( void *iface, INT64 v ) { mp_sess_from_iface( iface )->position = v; return S_OK; }
static HRESULT WINAPI mp_sess_get_BufferingProgress( void *iface, double *v ) { if (v) *v = 0.0; return S_OK; }
static HRESULT WINAPI mp_sess_get_DownloadProgress( void *iface, double *v ) { if (v) *v = 0.0; return S_OK; }
static HRESULT WINAPI mp_sess_get_CanSeek( void *iface, boolean *v ) { if (v) *v = FALSE; return S_OK; }
static HRESULT WINAPI mp_sess_get_CanPause( void *iface, boolean *v ) { if (v) *v = FALSE; return S_OK; }
static HRESULT WINAPI mp_sess_get_IsProtected( void *iface, boolean *v ) { if (v) *v = FALSE; return S_OK; }
static HRESULT WINAPI mp_sess_get_PlaybackRate( void *iface, double *v ) { if (v) *v = mp_sess_from_iface( iface )->rate; return S_OK; }
static HRESULT WINAPI mp_sess_put_PlaybackRate( void *iface, double v ) { mp_sess_from_iface( iface )->rate = v; return S_OK; }
static HRESULT WINAPI mp_sess_get_NormalizedSourceRect( void *iface, RECT *v ) { if (v) memset( v, 0, sizeof(*v) ); return S_OK; }
static HRESULT WINAPI mp_sess_put_NormalizedSourceRect( void *iface, const RECT *v ) { return S_OK; }
static HRESULT WINAPI mp_sess_get_NaturalVideoWidth( void *iface, UINT32 *v ) { if (v) *v = mp_sess_from_iface( iface )->width; return S_OK; }
static HRESULT WINAPI mp_sess_get_NaturalVideoHeight( void *iface, UINT32 *v ) { if (v) *v = mp_sess_from_iface( iface )->height; return S_OK; }
static HRESULT WINAPI mp_sess_get_PlaybackState( void *iface, INT32 *v ) { if (v) *v = mp_sess_from_iface( iface )->state; return S_OK; }
static HRESULT WINAPI mp_sess_get_IsMirroring( void *iface, boolean *v ) { if (v) *v = FALSE; return S_OK; }
static HRESULT WINAPI mp_sess_put_IsMirroring( void *iface, boolean v ) { return S_OK; }
static HRESULT WINAPI mp_sess_get_Spherical( void *iface, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI mp_sess_get_PlaybackRotation( void *iface, INT32 *v ) { if (v) *v = 0; return S_OK; }
static HRESULT WINAPI mp_sess_put_PlaybackRotation( void *iface, INT32 v ) { return S_OK; }

static const void * const mp_sess1_vtbl[] =
{
    mp_sess_QI, mp_sess_AddRef, mp_sess_Release, mp_sess_GetIids, mp_sess_GetRCN, mp_sess_GetTL,
    mp_sess_add_ev, mp_sess_rem_ev, /* 6..7: PlaybackStateChanged */
    mp_sess_add_ev, mp_sess_rem_ev, /* 8..9: NaturalDurationChanged */
    mp_sess_add_ev, mp_sess_rem_ev, /* 10..11: PositionChanged */
    mp_sess_add_ev, mp_sess_rem_ev, /* 12..13: BufferingProgressChanged */
    mp_sess_add_ev, mp_sess_rem_ev, /* 14..15: BufferingStarted */
    mp_sess_add_ev, mp_sess_rem_ev, /* 16..17: BufferingEnded */
    mp_sess_add_ev, mp_sess_rem_ev, /* 18..19: DownloadProgressChanged */
    mp_sess_add_ev, mp_sess_rem_ev, /* 20..21: NaturalVideoSizeChanged */
    mp_sess_get_Player, mp_sess_get_NaturalDuration, mp_sess_get_Position, mp_sess_put_Position,
    mp_sess_get_BufferingProgress, mp_sess_get_DownloadProgress, mp_sess_get_CanSeek, mp_sess_get_CanPause,
    mp_sess_get_IsProtected, mp_sess_get_PlaybackRate, mp_sess_put_PlaybackRate,
    mp_sess_get_NormalizedSourceRect, mp_sess_put_NormalizedSourceRect,
    mp_sess_get_NaturalVideoWidth, mp_sess_get_NaturalVideoHeight, mp_sess_get_PlaybackState,
};
static const void * const mp_sess2_vtbl[] =
{
    mp_sess_QI, mp_sess_AddRef, mp_sess_Release, mp_sess_GetIids, mp_sess_GetRCN, mp_sess_GetTL,
    mp_sess_add_ev, mp_sess_rem_ev, mp_sess_get_IsMirroring, mp_sess_put_IsMirroring, mp_sess_get_Spherical,
};
static HRESULT WINAPI mp_sess3_get_RateConstrained( void *iface, boolean *v ) { if (v) *v = TRUE; return S_OK; }
static HRESULT WINAPI mp_sess3_put_RateConstrained( void *iface, boolean v ) { return S_OK; }
static HRESULT WINAPI mp_sess3_get_RateMax( void *iface, double *v ) { if (v) *v = 1.0; return S_OK; }
static HRESULT WINAPI mp_sess3_put_RateMax( void *iface, double v ) { return S_OK; }
static HRESULT WINAPI mp_sess3_get_Projection( void *iface, INT32 *v ) { if (v) *v = 0; return S_OK; }
static HRESULT WINAPI mp_sess3_put_Projection( void *iface, INT32 v ) { return S_OK; }
static HRESULT WINAPI mp_sess3_get_Boundaries( void *iface, void *v )
{
    memset( v, 0, 24 ); /* MediaProcessingBoundaries: four normalized floats + two UINT32. */
    return S_OK;
}
static HRESULT WINAPI mp_sess3_put_Boundaries( void *iface, const void *v ) { return S_OK; }
static const void * const mp_sess3_vtbl[] =
{
    mp_sess_QI, mp_sess_AddRef, mp_sess_Release, mp_sess_GetIids, mp_sess_GetRCN, mp_sess_GetTL,
    mp_sess_get_PlaybackRotation, mp_sess_put_PlaybackRotation,
    mp_sess_add_ev, mp_sess_rem_ev,                          /* PlaybackRotationChanged */
    mp_sess3_get_RateConstrained, mp_sess3_put_RateConstrained,
    mp_sess3_get_RateMax, mp_sess3_put_RateMax,
    mp_sess3_get_Projection, mp_sess3_put_Projection,
    mp_sess3_get_Boundaries, mp_sess3_put_Boundaries,
    mp_sess_add_ev, mp_sess_rem_ev,                          /* BoundariesChanged */
};

/* MediaPlaybackCommandManager */
struct mp_cmd_mgr { const void * const *vtbl; LONG ref; };
static HRESULT WINAPI mp_cmd_QI( void *iface, REFIID iid, void **out )
{
    HRESULT hr;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IMediaPlaybackCommandManager_local ))
    {
        *out = iface;
        InterlockedIncrement( &((struct mp_cmd_mgr *)iface)->ref );
        return S_OK;
    }
    hr = winrt_tracker_face( iface, iid, out );
    if (hr != E_NOINTERFACE) return hr;
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI mp_cmd_AddRef( void *iface ) { return InterlockedIncrement( &((struct mp_cmd_mgr *)iface)->ref ); }
static ULONG WINAPI mp_cmd_Release( void *iface )
{
    struct mp_cmd_mgr *impl = iface;
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r) free( impl );
    return r;
}
static HRESULT WINAPI mp_cmd_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI mp_cmd_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Media.Playback.MediaPlaybackCommandManager", 50, n ); }
static HRESULT WINAPI mp_cmd_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI mp_cmd_get_IsEnabled( void *iface, boolean *v ) { if (v) *v = TRUE; return S_OK; }
static HRESULT WINAPI mp_cmd_put_IsEnabled( void *iface, boolean v ) { return S_OK; }
/* MediaPlaybackCommandManagerCommandBehavior */
struct mp_cmd_beh { const void * const *vtbl; LONG ref; INT32 rule; };
static HRESULT WINAPI mp_beh_QI( void *iface, REFIID iid, void **out )
{
    HRESULT hr;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IMediaPlaybackCommandManagerCommandBehavior_local ))
    {
        *out = iface;
        InterlockedIncrement( &((struct mp_cmd_beh *)iface)->ref );
        return S_OK;
    }
    hr = winrt_tracker_face( iface, iid, out );
    if (hr != E_NOINTERFACE) return hr;
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI mp_beh_AddRef( void *iface ) { return InterlockedIncrement( &((struct mp_cmd_beh *)iface)->ref ); }
static ULONG WINAPI mp_beh_Release( void *iface )
{
    struct mp_cmd_beh *impl = iface;
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r) free( impl );
    return r;
}
static HRESULT WINAPI mp_beh_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI mp_beh_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Media.Playback.MediaPlaybackCommandManagerCommandBehavior", 65, n ); }
static HRESULT WINAPI mp_beh_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI mp_beh_get_CommandManager( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI mp_beh_get_IsEnabled( void *iface, boolean *v ) { if (v) *v = TRUE; return S_OK; }
static HRESULT WINAPI mp_beh_get_EnablingRule( void *iface, INT32 *v ) { if (v) *v = ((struct mp_cmd_beh *)iface)->rule; return S_OK; }
static HRESULT WINAPI mp_beh_put_EnablingRule( void *iface, INT32 v ) { ((struct mp_cmd_beh *)iface)->rule = v; return S_OK; }
static HRESULT WINAPI mp_beh_add_ev( void *iface, void *h, EventRegistrationToken *t ) { if (t) t->value = 1; return S_OK; }
static HRESULT WINAPI mp_beh_rem_ev( void *iface, EventRegistrationToken t ) { return S_OK; }
static const void * const mp_beh_vtbl[] =
{
    mp_beh_QI, mp_beh_AddRef, mp_beh_Release, mp_beh_GetIids, mp_beh_GetRCN, mp_beh_GetTL,
    mp_beh_get_CommandManager, mp_beh_get_IsEnabled, mp_beh_get_EnablingRule, mp_beh_put_EnablingRule,
    mp_beh_add_ev, mp_beh_rem_ev,
};

/* MediaBreakManager */
static HRESULT WINAPI mp3_get_PlaybackSession( void *iface, void **out );
struct mp_break_mgr { const void * const *vtbl; LONG ref; struct media_player *player; };
static HRESULT WINAPI mp_brk_QI( void *iface, REFIID iid, void **out )
{
    HRESULT hr;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IMediaBreakManager_local ))
    {
        *out = iface;
        InterlockedIncrement( &((struct mp_break_mgr *)iface)->ref );
        return S_OK;
    }
    hr = winrt_tracker_face( iface, iid, out );
    if (hr != E_NOINTERFACE) return hr;
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI mp_brk_AddRef( void *iface ) { return InterlockedIncrement( &((struct mp_break_mgr *)iface)->ref ); }
static ULONG WINAPI mp_brk_Release( void *iface )
{
    struct mp_break_mgr *impl = iface;
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r)
    {
        if (impl->player) media_player_Release( &impl->player->IMediaPlayer_iface );
        free( impl );
    }
    return r;
}
static HRESULT WINAPI mp_brk_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI mp_brk_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Media.Playback.MediaBreakManager", 40, n ); }
static HRESULT WINAPI mp_brk_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI mp_brk_add_ev( void *iface, void *h, EventRegistrationToken *t ) { if (t) t->value = 1; return S_OK; }
static HRESULT WINAPI mp_brk_rem_ev( void *iface, EventRegistrationToken t ) { return S_OK; }
static HRESULT WINAPI mp_brk_get_CurrentBreak( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI mp_brk_get_PlaybackSession( void *iface, void **out )
{
    struct mp_break_mgr *impl = iface;
    return mp3_get_PlaybackSession( &impl->player->IMediaPlayer3_vtbl, out );
}
static HRESULT WINAPI mp_brk_PlayBreak( void *iface, void *brk ) { return S_OK; }
static HRESULT WINAPI mp_brk_SkipCurrentBreak( void *iface ) { return S_OK; }
static const void * const mp_brk_vtbl[] =
{
    mp_brk_QI, mp_brk_AddRef, mp_brk_Release, mp_brk_GetIids, mp_brk_GetRCN, mp_brk_GetTL,
    mp_brk_add_ev, mp_brk_rem_ev, mp_brk_add_ev, mp_brk_rem_ev, mp_brk_add_ev, mp_brk_rem_ev,
    mp_brk_get_CurrentBreak, mp_brk_get_PlaybackSession, mp_brk_PlayBreak, mp_brk_SkipCurrentBreak,
};

static HRESULT WINAPI mp_cmd_get_Rule( void *iface, void **out )
{
    struct mp_cmd_beh *b;
    if (!out) return E_POINTER;
    if (!(b = calloc( 1, sizeof(*b) ))) return E_OUTOFMEMORY;
    b->vtbl = mp_beh_vtbl;
    b->ref = 1;
    *out = b;
    return S_OK;
}
static HRESULT WINAPI mp_cmd_add_ev( void *iface, void *h, EventRegistrationToken *t ) { if (t) t->value = 1; return S_OK; }
static HRESULT WINAPI mp_cmd_rem_ev( void *iface, EventRegistrationToken t ) { return S_OK; }
static const void * const mp_cmd_vtbl[] =
{
    mp_cmd_QI, mp_cmd_AddRef, mp_cmd_Release, mp_cmd_GetIids, mp_cmd_GetRCN, mp_cmd_GetTL,
    mp_cmd_get_IsEnabled, mp_cmd_put_IsEnabled,
    mp_cmd_add_ev, mp_cmd_rem_ev, mp_cmd_add_ev, mp_cmd_rem_ev, mp_cmd_add_ev, mp_cmd_rem_ev,
    mp_cmd_add_ev, mp_cmd_rem_ev, mp_cmd_add_ev, mp_cmd_rem_ev, mp_cmd_add_ev, mp_cmd_rem_ev,
    mp_cmd_add_ev, mp_cmd_rem_ev, mp_cmd_add_ev, mp_cmd_rem_ev, mp_cmd_add_ev, mp_cmd_rem_ev,
    mp_cmd_get_Rule, mp_cmd_get_Rule, mp_cmd_get_Rule, mp_cmd_get_Rule, mp_cmd_get_Rule,
    mp_cmd_get_Rule, mp_cmd_get_Rule, mp_cmd_get_Rule, mp_cmd_get_Rule,
};

/* IMediaPlayer3 */
static struct media_player *impl_from_IMediaPlayer3( void *iface )
{
    return CONTAINING_RECORD( iface, struct media_player, IMediaPlayer3_vtbl );
}
static HRESULT WINAPI mp3_QI( void *iface, REFIID iid, void **out )
{
    return media_player_QueryInterface( &impl_from_IMediaPlayer3( iface )->IMediaPlayer_iface, iid, out );
}
static ULONG WINAPI mp3_AddRef( void *iface )
{
    return media_player_AddRef( &impl_from_IMediaPlayer3( iface )->IMediaPlayer_iface );
}
static ULONG WINAPI mp3_Release( void *iface )
{
    return media_player_Release( &impl_from_IMediaPlayer3( iface )->IMediaPlayer_iface );
}
static HRESULT WINAPI mp3_add_ev( void *iface, void *h, EventRegistrationToken *t ) { if (t) t->value = 1; return S_OK; }
static HRESULT WINAPI mp3_rem_ev( void *iface, EventRegistrationToken t ) { return S_OK; }
static HRESULT WINAPI mp3_get_PlaybackSession( void *iface, void **out )
{
    struct media_player *player = impl_from_IMediaPlayer3( iface );
    struct mp_session *s;
    TRACE( "iface %p, out %p\n", iface, out );
    if (!out) return E_POINTER;
    EnterCriticalSection( &player->session_cs );
    if (player->session)
    {
        InterlockedIncrement( &player->session->ref );
        *out = &player->session->vtbl1;
        LeaveCriticalSection( &player->session_cs );
        return S_OK;
    }
    if (!(s = calloc( 1, sizeof(*s) )))
    {
        LeaveCriticalSection( &player->session_cs );
        return E_OUTOFMEMORY;
    }
    s->vtbl1 = mp_sess1_vtbl;
    s->vtbl2 = mp_sess2_vtbl;
    s->vtbl3 = mp_sess3_vtbl;
    s->ref = 1;
    s->player = player;
    s->rate = 1.0;
    media_player_AddRef( &player->IMediaPlayer_iface );
    player->session = s;
    *out = &s->vtbl1;
    LeaveCriticalSection( &player->session_cs );
    return S_OK;
}
static HRESULT WINAPI mp3_get_CommandManager( void *iface, void **out )
{
    struct mp_cmd_mgr *c;
    TRACE( "iface %p, out %p\n", iface, out );
    if (!out) return E_POINTER;
    if (!(c = calloc( 1, sizeof(*c) ))) return E_OUTOFMEMORY;
    c->vtbl = mp_cmd_vtbl;
    c->ref = 1;
    *out = c;
    return S_OK;
}
static HRESULT WINAPI mp3_get_BreakManager( void *iface, void **out )
{
    struct media_player *player = impl_from_IMediaPlayer3( iface );
    struct mp_break_mgr *b;
    TRACE( "iface %p, out %p\n", iface, out );
    if (!out) return E_POINTER;
    if (!(b = calloc( 1, sizeof(*b) ))) return E_OUTOFMEMORY;
    b->vtbl = mp_brk_vtbl;
    b->ref = 1;
    b->player = player;
    media_player_AddRef( &player->IMediaPlayer_iface );
    *out = b;
    return S_OK;
}
static HRESULT WINAPI mp3_get_TimelineController( void *iface, void **out )
{
    TRACE( "iface %p, out %p\n", iface, out );
    if (out) *out = NULL;
    return S_OK;
}
static HRESULT WINAPI mp3_put_TimelineController( void *iface, void *v ) { return S_OK; }
static HRESULT WINAPI mp3_get_TimelineOffset( void *iface, INT64 *v ) { if (v) *v = impl_from_IMediaPlayer3( iface )->timeline_offset; return S_OK; }
static HRESULT WINAPI mp3_put_TimelineOffset( void *iface, INT64 v ) { impl_from_IMediaPlayer3( iface )->timeline_offset = v; return S_OK; }
static HRESULT WINAPI mp3_get_RealTimePlayback( void *iface, boolean *v ) { if (v) *v = impl_from_IMediaPlayer3( iface )->real_time_playback; return S_OK; }
static HRESULT WINAPI mp3_put_RealTimePlayback( void *iface, boolean v ) { impl_from_IMediaPlayer3( iface )->real_time_playback = v; return S_OK; }
static HRESULT WINAPI mp3_get_AudioBalance( void *iface, double *v ) { if (v) *v = impl_from_IMediaPlayer3( iface )->audio_balance; return S_OK; }
static HRESULT WINAPI mp3_put_AudioBalance( void *iface, double v ) { impl_from_IMediaPlayer3( iface )->audio_balance = v; return S_OK; }
static HRESULT WINAPI mp3_get_StereoMode( void *iface, INT32 *v ) { if (v) *v = impl_from_IMediaPlayer3( iface )->stereo_mode; return S_OK; }
static HRESULT WINAPI mp3_put_StereoMode( void *iface, INT32 v ) { impl_from_IMediaPlayer3( iface )->stereo_mode = v; return S_OK; }
static HRESULT WINAPI mp3_StepForward( void *iface ) { return S_OK; }
static HRESULT WINAPI mp3_StepBackward( void *iface ) { return S_OK; }

static HRESULT WINAPI mp3_get_AudioDevice( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI mp3_put_AudioDevice( void *iface, void *v ) { return S_OK; }
static HRESULT WINAPI mp3_GetAsCastingSource( void *iface, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }

static const void * const mp3_vtbl[] =
{
    mp3_QI, mp3_AddRef, mp3_Release,
    mp_closable_GetIids, mp_closable_GetRuntimeClassName, mp_closable_GetTrustLevel,
    mp3_add_ev, mp3_rem_ev,                             /* 6..7: IsMutedChanged */
    mp3_add_ev, mp3_rem_ev,                             /* 8..9: SourceChanged */
    mp3_get_AudioBalance, mp3_put_AudioBalance,         /* 10..11: AudioBalance */
    mp3_get_RealTimePlayback, mp3_put_RealTimePlayback, /* 12..13: RealTimePlayback */
    mp3_get_StereoMode, mp3_put_StereoMode,             /* 14..15: StereoscopicVideoRenderMode */
    mp3_get_BreakManager,                               /* 16: BreakManager */
    mp3_get_CommandManager,                             /* 17: CommandManager */
    mp3_get_AudioDevice, mp3_put_AudioDevice,           /* 18..19: AudioDevice */
    mp3_get_TimelineController, mp3_put_TimelineController, /* 20..21: TimelineController */
    mp3_get_TimelineOffset, mp3_put_TimelineOffset,     /* 22..23: TimelineControllerPositionOffset */
    mp3_get_PlaybackSession,                            /* 24: PlaybackSession */
    mp3_StepForward, mp3_StepBackward,                  /* 25..26: StepForward/BackwardOneFrame */
    mp3_GetAsCastingSource,                             /* 27: GetAsCastingSource */
};

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    struct media_player *impl;
    HRESULT hr;

    TRACE( "iface %p, instance %p.\n", iface, instance );

    *instance = NULL;

    if (!(impl = calloc( 1, sizeof( *impl ) ))) return E_OUTOFMEMORY;
    if (FAILED(hr = get_system_media_transport_controls( &impl->window, &impl->controls )))
    {
        free( impl );
        return hr;
    }

    impl->IMediaPlayer_iface.lpVtbl = &media_player_vtbl;
    impl->IMediaPlayer2_iface.lpVtbl = &media_player2_vtbl;
    impl->IClosable_vtbl = mp_closable_vtbl;
    impl->IMediaPlayerSource2_vtbl = mp_src2_vtbl;
    impl->IMediaPlayer3_vtbl = mp3_vtbl;
    InitializeCriticalSection( &impl->session_cs );
    impl->volume = 1.0;
    impl->playback_rate = 1.0;
    impl->ref = 1;

    *instance = (IInspectable *)&impl->IMediaPlayer_iface;
    return S_OK;
}

static const struct IActivationFactoryVtbl factory_vtbl =
{
    /* IUnknown methods */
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

static struct media_player_statics media_player_statics =
{
    { NULL },
    {&factory_vtbl},
};

static IActivationFactory *media_player_factory = &media_player_statics.IActivationFactory_iface;

/* Table-driven IID dispatch (wine/winrt_object.h). */
static const struct winrt_face_entry media_player_factory_faces[] =
{
    { &IID_IActivationFactory, &media_player_statics.IActivationFactory_iface },
};

static const struct winrt_type media_player_factory_type =
{
    "Windows.Media.Playback.MediaPlayer (statics)",
    media_player_factory_faces,
    ARRAY_SIZE( media_player_factory_faces ),
    WINRT_FLAG_AGILE,
    NULL,   /* activate */
    NULL,   /* destroy: static object, never freed */
};

BOOL WINAPI DllMain( HINSTANCE instance, DWORD reason, void *reserved )
{
    if (reason == DLL_PROCESS_ATTACH)
        winrt_obj_init( &media_player_statics.core, &media_player_factory_type );
    return TRUE;
}

HRESULT WINAPI DllGetClassObject( REFCLSID clsid, REFIID riid, void **out )
{
    FIXME( "clsid %s, riid %s, out %p stub!\n", debugstr_guid( clsid ), debugstr_guid( riid ), out );
    return CLASS_E_CLASSNOTAVAILABLE;
}

HRESULT WINAPI DllGetActivationFactory( HSTRING classid, IActivationFactory **factory )
{
    const WCHAR *buffer = WindowsGetStringRawBuffer( classid, NULL );

    TRACE( "class %s, factory %p.\n", debugstr_hstring( classid ), factory );

    *factory = NULL;

    if (!wcscmp( buffer, RuntimeClass_Windows_Media_Playback_MediaPlayer ))
        IActivationFactory_QueryInterface( media_player_factory, &IID_IActivationFactory, (void **)factory );

    if (*factory) return S_OK;
    return E_NOINTERFACE;
}
