/*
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
#define COBJMACROS
#include "initguid.h"
#include <stdarg.h>

#include "windef.h"
#include "winbase.h"
#include "winstring.h"

#include "roapi.h"

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#include "windows.foundation.h"
#define WIDL_using_Windows_Media
#define WIDL_using_Windows_Media_Playback
#include "windows.media.playback.h"

#include "wine/test.h"

#define check_interface( obj, iid, supported ) check_interface_( __LINE__, obj, iid, supported )
static void check_interface_( unsigned int line, void *obj, const IID *iid, BOOL supported )
{
    IUnknown *iface = obj;
    IUnknown *unk;
    HRESULT hr;

    hr = IUnknown_QueryInterface( iface, iid, (void **)&unk );
    ok_(__FILE__, line)( hr == S_OK || (!supported && hr == E_NOINTERFACE), "got hr %#lx.\n", hr );
    if (SUCCEEDED(hr)) IUnknown_Release( unk );
}

static void test_MediaPlayer_Statics(void)
{
    static const WCHAR *media_player_name = L"Windows.Media.Playback.MediaPlayer";
    ISystemMediaTransportControls *media_transport_controls2 = (void *)0xdeadbeef;
    ISystemMediaTransportControls *media_transport_controls = (void *)0xdeadbeef;
    IMediaPlayer2 *media_player2 = (void *)0xdeadbeef;
    IActivationFactory *factory = (void *)0xdeadbeef;
    IMediaPlayer *media_player = (void *)0xdeadbeef;
    IInspectable *inspectable = (void *)0xdeadbeef;
    HSTRING str;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( media_player_name, wcslen( media_player_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ) || broken( hr == CLASS_E_CLASSNOTAVAILABLE ) /* w1064v1507 */, "got hr %#lx.\n", hr );
    if (hr == REGDB_E_CLASSNOTREG || hr == CLASS_E_CLASSNOTAVAILABLE)
    {
        WindowsDeleteString( str );
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( media_player_name ) );
        return;
    }

    check_interface( factory, &IID_IUnknown, TRUE );
    check_interface( factory, &IID_IInspectable, TRUE );
    /* WinAppSDK C++/WinRT resolves an agile reference on every activation factory before using it. */
    check_interface( factory, &IID_IAgileObject, TRUE );
    check_interface( factory, &IID_IMediaPlayer, FALSE );

    hr = RoActivateInstance( str, &inspectable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    WindowsDeleteString( str );

    hr = IInspectable_QueryInterface( inspectable, &IID_IMediaPlayer, (void **)&media_player );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    check_interface( media_player, &IID_IAgileObject, TRUE );

    hr = IMediaPlayer_QueryInterface( media_player, &IID_IMediaPlayer2, (void **)&media_player2 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IMediaPlayer2_get_SystemMediaTransportControls( media_player2, &media_transport_controls );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IMediaPlayer2_get_SystemMediaTransportControls( media_player2, &media_transport_controls2 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( media_transport_controls == media_transport_controls2, "got media_transport_controls %p, media_transport_controls2 %p.\n", media_transport_controls, media_transport_controls2 );
    ref = ISystemMediaTransportControls_Release( media_transport_controls2 );
    ok( ref == 3, "got ref %ld.\n", ref );

    ref = ISystemMediaTransportControls_Release( media_transport_controls );
    ok( ref == 2, "got ref %ld.\n", ref );
    ref = IMediaPlayer2_Release( media_player2 );
    ok( ref == 2, "got ref %ld.\n", ref );
    ref = IMediaPlayer_Release( media_player );
    ok( ref == 1, "got ref %ld.\n", ref );
    ref = IInspectable_Release( inspectable );
    ok( ref == 0, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "got ref %ld.\n", ref );
}

static void test_MediaPlaybackList_and_PlaybackSession( void )
{
    static const GUID IID_IMediaPlaybackList_local =
        { 0x7f77ee9c, 0xdc42, 0x4e26, { 0xa9, 0x8d, 0x78, 0x50, 0xdf, 0x8e, 0xc9, 0x25 } };
    /* SHA-1 parameterized instantiation IIDs (RoGetParameterizedTypeInstanceIID):
     * IVector`1<Windows.Media.Playback.MediaPlaybackItem> =
     *   pinterface({913337e9-11a1-4345-a3a2-4e7f956e222d};rc(Windows.Media.Playback.MediaPlaybackItem;{047097d2-e4af-48ab-b283-6929e674ece2}))
     * IVectorView`1<MediaPlaybackItem> likewise over {bbe1fa4c-b0e3-4583-baef-1f1b2e483e56}. */
    static const GUID IID_IVector_MediaPlaybackItem_local =
        { 0xe1504f46, 0xc4a6, 0x5a29, { 0x8f, 0xc9, 0xa9, 0x34, 0xd1, 0x2d, 0x72, 0x42 } };
    static const GUID IID_IVectorView_MediaPlaybackItem_local =
        { 0xb6a4c9fe, 0xc73d, 0x5eba, { 0xb5, 0xab, 0x6f, 0x8d, 0xea, 0xca, 0x30, 0xb9 } };
    static const GUID IID_IMediaPlayer3_local =
        { 0xee0660da, 0x031b, 0x4feb, { 0xbd, 0x9b, 0x92, 0xe0, 0xa0, 0xa8, 0xd2, 0x99 } };
    IInspectable *mpl_inst = NULL, *mp_inst = NULL;
    void *mpl = NULL, *items = NULL, *vec = NULL, *view = NULL, *mp3 = NULL, *sess1 = NULL, *sess2 = NULL;
    HSTRING cls = NULL;
    UINT32 sz = 99;
    HRESULT hr;

    WindowsCreateString( L"Windows.Media.Playback.MediaPlaybackList", 40, &cls );
    hr = RoActivateInstance( cls, &mpl_inst );
    WindowsDeleteString( cls );
    ok( hr == S_OK && mpl_inst, "RoActivateInstance MediaPlaybackList failed, hr %#lx\n", hr );
    if (SUCCEEDED( hr ) && mpl_inst)
    {
        hr = IInspectable_QueryInterface( mpl_inst, &IID_IMediaPlaybackList_local, &mpl );
        ok( hr == S_OK && mpl, "QI IMediaPlaybackList failed, hr %#lx\n", hr );
        if (mpl)
        {
            /* get_Items is slot 12 */
            hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)mpl)[12])( mpl, &items );
            ok( hr == S_OK && items, "get_Items failed, hr %#lx\n", hr );
            if (items)
            {
                hr = IUnknown_QueryInterface( (IUnknown *)items, &IID_IVector_MediaPlaybackItem_local, &vec );
                ok( hr == S_OK && vec, "QI IVector failed, hr %#lx\n", hr );
                if (vec)
                {
                    /* GetView is slot 8 */
                    hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)vec)[8])( vec, &view );
                    ok( hr == S_OK && view, "GetView failed, hr %#lx\n", hr );
                    if (view)
                    {
                        void *vv = NULL;
                        hr = IUnknown_QueryInterface( (IUnknown *)view, &IID_IVectorView_MediaPlaybackItem_local, &vv );
                        ok( hr == S_OK && vv, "QI IVectorView failed, hr %#lx\n", hr );
                        if (vv)
                        {
                            /* IVectorView::get_Size is slot 7 */
                            hr = ((HRESULT (WINAPI *)(void *, UINT32 *))(*(void ***)vv)[7])( vv, &sz );
                            ok( hr == S_OK && sz == 0, "IVectorView::get_Size hr %#lx sz %u\n", hr, sz );
                            IUnknown_Release( (IUnknown *)vv );
                        }
                        IUnknown_Release( (IUnknown *)view );
                    }
                    IUnknown_Release( (IUnknown *)vec );
                }
                IUnknown_Release( (IUnknown *)items );
            }
            IUnknown_Release( (IUnknown *)mpl );
        }
        IInspectable_Release( mpl_inst );
    }

    WindowsCreateString( L"Windows.Media.Playback.MediaPlayer", 34, &cls );
    hr = RoActivateInstance( cls, &mp_inst );
    WindowsDeleteString( cls );
    ok( hr == S_OK && mp_inst, "RoActivateInstance MediaPlayer failed, hr %#lx\n", hr );
    if (SUCCEEDED( hr ) && mp_inst)
    {
        hr = IInspectable_QueryInterface( mp_inst, &IID_IMediaPlayer3_local, &mp3 );
        ok( hr == S_OK && mp3, "QI IMediaPlayer3 failed, hr %#lx\n", hr );
        if (mp3)
        {
            /* get_PlaybackSession is slot 24 */
            hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)mp3)[24])( mp3, &sess1 );
            ok( hr == S_OK && sess1, "get_PlaybackSession 1 failed, hr %#lx\n", hr );
            hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)mp3)[24])( mp3, &sess2 );
            ok( hr == S_OK && sess2, "get_PlaybackSession 2 failed, hr %#lx\n", hr );
            ok( sess1 == sess2, "expected singleton PlaybackSession, got %p vs %p\n", sess1, sess2 );
            if (sess2) IUnknown_Release( (IUnknown *)sess2 );
            if (sess1) IUnknown_Release( (IUnknown *)sess1 );
            IUnknown_Release( (IUnknown *)mp3 );
        }
        IInspectable_Release( mp_inst );
    }
}

START_TEST(mediaplayer)
{
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    test_MediaPlayer_Statics();
    test_MediaPlaybackList_and_PlaybackSession();

    RoUninitialize();
}
