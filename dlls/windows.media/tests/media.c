/*
 * Copyright (C) 2022 Mohamad Al-Jaf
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
#include "objbase.h"

#include "roapi.h"
#include "wine/winrt_tracker_face.h"

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#include "windows.foundation.h"
#define WIDL_using_Windows_UI
#include "windows.ui.h"
#define WIDL_using_Windows_Media_ClosedCaptioning
#include "windows.media.closedcaptioning.h"
#define WIDL_using_Windows_Media_Transcoding
#include "windows.media.transcoding.h"

#include "wine/test.h"

#define check_interface( obj, iid, exp ) check_interface_( __LINE__, obj, iid, exp )
static void check_interface_( unsigned int line, void *obj, const IID *iid, BOOL supported )
{
    IUnknown *iface = obj;
    IUnknown *unk;
    HRESULT hr, expected_hr;

    expected_hr = supported ? S_OK : E_NOINTERFACE;

    hr = IUnknown_QueryInterface( iface, iid, (void **)&unk );
    ok_( __FILE__, line )( hr == expected_hr || broken(hr == E_NOINTERFACE ), "Got hr %#lx, expected %#lx.\n", hr, expected_hr );
    if (SUCCEEDED(hr))
        IUnknown_Release( unk );
}

static void test_CaptionStatics(void)
{
    static const WCHAR *caption_properties_name = L"Windows.Media.ClosedCaptioning.ClosedCaptionProperties";
    IClosedCaptionPropertiesStatics *caption_statics;
    IActivationFactory *factory;
    HSTRING str;
    HRESULT hr;
    LONG ref;
    /* Properties */
    ClosedCaptionColor color;
    ClosedCaptionOpacity opacity;
    ClosedCaptionSize size;
    ClosedCaptionStyle style;
    ClosedCaptionEdgeEffect effect;
    Color computed_color;

    hr = WindowsCreateString( caption_properties_name, wcslen( caption_properties_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    if (hr == REGDB_E_CLASSNOTREG)
    {
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( caption_properties_name ));
        return;
    }

    check_interface( factory, &IID_IUnknown, TRUE );
    check_interface( factory, &IID_IInspectable, TRUE );
    /* WinAppSDK C++/WinRT resolves an agile reference on every activation factory before using it. */
    check_interface( factory, &IID_IAgileObject, TRUE );

    hr = IActivationFactory_QueryInterface( factory, &IID_IClosedCaptionPropertiesStatics, (void **)&caption_statics );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    color = 0xdeadbeef;
    hr = IClosedCaptionPropertiesStatics_get_FontColor( caption_statics, &color );
    ok( hr == S_OK, "get_FontColor returned %#lx\n", hr );
    ok( color == ClosedCaptionColor_Default, "expected default font color, got %d\n", color );

    hr = IClosedCaptionPropertiesStatics_get_ComputedFontColor( caption_statics, &computed_color );
    todo_wine ok( hr == E_INVALIDARG, "get_ComputedFontColor returned %#lx\n", hr );
    hr = IClosedCaptionPropertiesStatics_get_ComputedFontColor( caption_statics, NULL );
    todo_wine ok( hr == E_INVALIDARG, "get_ComputedFontColor returned %#lx\n", hr );

    opacity = 0xdeadbeef;
    hr = IClosedCaptionPropertiesStatics_get_FontOpacity( caption_statics, &opacity );
    ok( hr == S_OK, "get_FontOpacity returned %#lx\n", hr );
    ok( opacity == ClosedCaptionOpacity_Default, "expected default font opacity, got %d\n", opacity );

    size = 0xdeadbeef;
    hr = IClosedCaptionPropertiesStatics_get_FontSize( caption_statics, &size );
    ok( hr == S_OK, "get_FontSize returned %#lx\n", hr );
    ok( size == ClosedCaptionSize_Default, "expected default font size, got %d\n", size );

    style = 0xdeadbeef;
    hr = IClosedCaptionPropertiesStatics_get_FontStyle( caption_statics, &style );
    ok( hr == S_OK, "get_FontStyle returned %#lx\n", hr );
    ok( style == ClosedCaptionStyle_Default, "expected default font style, got %d\n", style );

    effect = 0xdeadbeef;
    hr = IClosedCaptionPropertiesStatics_get_FontEffect( caption_statics, &effect );
    ok( hr == S_OK, "get_FontEffect returned %#lx\n", hr );
    ok( effect == ClosedCaptionEdgeEffect_Default, "expected default font effect, got %d\n", effect );

    color = 0xdeadbeef;
    hr = IClosedCaptionPropertiesStatics_get_BackgroundColor( caption_statics, &color );
    ok( hr == S_OK, "get_BackgroundColor returned %#lx\n", hr );
    ok( color == ClosedCaptionColor_Default, "expected default background color, got %d\n", color );

    hr = IClosedCaptionPropertiesStatics_get_ComputedBackgroundColor( caption_statics, &computed_color );
    todo_wine ok( hr == E_INVALIDARG, "get_ComputedBackgroundColor returned %#lx\n", hr );
    hr = IClosedCaptionPropertiesStatics_get_ComputedBackgroundColor( caption_statics, NULL );
    todo_wine ok( hr == E_INVALIDARG, "get_ComputedBackgroundColor returned %#lx\n", hr );

    opacity = 0xdeadbeef;
    hr = IClosedCaptionPropertiesStatics_get_BackgroundOpacity( caption_statics, &opacity );
    ok( hr == S_OK, "get_BackgroundOpacity returned %#lx\n", hr );
    ok( opacity == ClosedCaptionOpacity_Default, "expected default background opacity, got %d\n", opacity );

    color = 0xdeadbeef;
    hr = IClosedCaptionPropertiesStatics_get_RegionColor( caption_statics, &color );
    ok( hr == S_OK, "get_RegionColor returned %#lx\n", hr );
    ok( color == ClosedCaptionColor_Default, "expected default region color, got %d\n", color );

    hr = IClosedCaptionPropertiesStatics_get_ComputedRegionColor( caption_statics, &computed_color );
    todo_wine ok( hr == E_INVALIDARG, "get_ComputedRegionColor returned %#lx\n", hr );
    hr = IClosedCaptionPropertiesStatics_get_ComputedRegionColor( caption_statics, NULL );
    todo_wine ok( hr == E_INVALIDARG, "get_ComputedRegionColor returned %#lx\n", hr );

    opacity = 0xdeadbeef;
    hr = IClosedCaptionPropertiesStatics_get_RegionOpacity( caption_statics, &opacity );
    ok( hr == S_OK, "get_RegionOpacity returned %#lx\n", hr );
    ok( opacity == ClosedCaptionOpacity_Default, "expected default region opacity, got %d\n", opacity );

    ref = IClosedCaptionPropertiesStatics_Release( caption_statics );
    ok( ref == 2, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "got ref %ld.\n", ref );
}

static void test_MediaTranscoderStatics(void)
{
    static const WCHAR *media_transcoder_name = L"Windows.Media.Transcoding.MediaTranscoder";
    IMediaTranscoder *media_transcoder = (void *)0xdeadbeef;
    IActivationFactory *factory = (void *)0xdeadbeef;
    IInspectable *inspectable = (void *)0xdeadbeef;
    HSTRING str;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( media_transcoder_name, wcslen( media_transcoder_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    ok( hr == S_OK || broken(hr == REGDB_E_CLASSNOTREG), "got hr %#lx.\n", hr );
    if (hr == REGDB_E_CLASSNOTREG)
    {
        WindowsDeleteString( str );
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( media_transcoder_name ));
        return;
    }

    check_interface( factory, &IID_IUnknown, TRUE );
    check_interface( factory, &IID_IInspectable, TRUE );
    check_interface( factory, &IID_IAgileObject, TRUE );
    check_interface( factory, &IID_IMediaTranscoder, FALSE );

    hr = RoActivateInstance( str, &inspectable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    WindowsDeleteString( str );

    hr = IInspectable_QueryInterface( inspectable, &IID_IMediaTranscoder, (void **)&media_transcoder );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    check_interface( media_transcoder, &IID_IAgileObject, TRUE );

    ref = IMediaTranscoder_Release( media_transcoder );
    ok( ref == 1, "got ref %ld.\n", ref );
    ref = IInspectable_Release( inspectable );
    ok( ref == 0, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "got ref %ld.\n", ref );
}

/* Windows.Media.Protection.IMediaProtectionManager {45694947-c741-434b-a79e-474c12d93d2f}:
 * the default interface of MediaProtectionManager, hand-declared here because
 * wine does not ship windows.media.protection.h. */
static const GUID IID_IMediaProtectionManager_test =
    { 0x45694947, 0xc741, 0x434b, {0xa7, 0x9e, 0x47, 0x4c, 0x12, 0x93, 0xd2, 0xf} };

static void test_MediaProtectionManager(void)
{
    static const WCHAR *mgr_name = L"Windows.Media.Protection.MediaProtectionManager";
    struct mpm_vtbl_test
    {
        /* IUnknown */
        HRESULT (WINAPI *qi)( void *, REFIID, void ** );
        ULONG (WINAPI *addref)( void * );
        ULONG (WINAPI *release)( void * );
        /* IInspectable */
        HRESULT (WINAPI *getiids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *getrcn)( void *, HSTRING * );
        HRESULT (WINAPI *gettl)( void *, TrustLevel * );
        /* IMediaProtectionManager */
        HRESULT (WINAPI *add_service_requested)( void *, void *, EventRegistrationToken * );
        HRESULT (WINAPI *remove_service_requested)( void *, EventRegistrationToken );
        HRESULT (WINAPI *add_reboot_needed)( void *, void *, EventRegistrationToken * );
        HRESULT (WINAPI *remove_reboot_needed)( void *, EventRegistrationToken );
        HRESULT (WINAPI *add_component_load_failed)( void *, void *, EventRegistrationToken * );
        HRESULT (WINAPI *remove_component_load_failed)( void *, EventRegistrationToken );
        HRESULT (WINAPI *get_properties)( void *, IInspectable ** );
    };
    const struct mpm_vtbl_test *vtbl;
    IActivationFactory *factory;
    IInspectable *manager;
    IInspectable *mgr_iface;
    IPropertySet *properties;
    EventRegistrationToken token = {0};
    HSTRING str;
    HRESULT hr;
    ULONG ref;

    hr = WindowsCreateString( mgr_name, wcslen( mgr_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    if (hr != S_OK)
    {
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( mgr_name ));
        return;
    }

    check_interface( factory, &IID_IUnknown, TRUE );
    check_interface( factory, &IID_IInspectable, TRUE );
    check_interface( factory, &IID_IAgileObject, TRUE );

    hr = IActivationFactory_ActivateInstance( factory, &manager );
    ok( hr == S_OK, "ActivateInstance returned %#lx.\n", hr );

    check_interface( manager, &IID_IUnknown, TRUE );
    check_interface( manager, &IID_IInspectable, TRUE );
    check_interface( manager, &IID_IAgileObject, TRUE );
    check_interface( manager, &IID_IMediaProtectionManager_test, TRUE );

    hr = IInspectable_QueryInterface( manager, &IID_IMediaProtectionManager_test, (void **)&mgr_iface );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    /* The QI hands back the object; the vtable lives behind the object pointer. */
    vtbl = *(const struct mpm_vtbl_test **)(void *)mgr_iface;

    hr = vtbl->add_service_requested( mgr_iface, NULL, &token );
    ok( hr == S_OK, "add_ServiceRequested returned %#lx.\n", hr );
    ok( token.value != 0, "expected a non-zero cookie.\n" );
    hr = vtbl->remove_service_requested( mgr_iface, token );
    ok( hr == S_OK, "remove_ServiceRequested returned %#lx.\n", hr );

    hr = vtbl->add_reboot_needed( mgr_iface, NULL, &token );
    ok( hr == S_OK, "add_RebootNeeded returned %#lx.\n", hr );
    hr = vtbl->remove_reboot_needed( mgr_iface, token );
    ok( hr == S_OK, "remove_RebootNeeded returned %#lx.\n", hr );

    hr = vtbl->add_component_load_failed( mgr_iface, NULL, &token );
    ok( hr == S_OK, "add_ComponentLoadFailed returned %#lx.\n", hr );
    hr = vtbl->remove_component_load_failed( mgr_iface, token );
    ok( hr == S_OK, "remove_ComponentLoadFailed returned %#lx.\n", hr );

    properties = NULL;
    hr = vtbl->get_properties( mgr_iface, (IInspectable **)&properties );
    ok( hr == S_OK, "get_Properties returned %#lx.\n", hr );
    ok( properties != NULL, "expected a live Properties set.\n" );
    if (properties) IPropertySet_Release( properties );

    ref = IUnknown_Release( (IUnknown *)mgr_iface );
    ok( ref == 1, "expected 1 refcount after interface release, got %lu.\n", ref );

    ref = IInspectable_Release( manager );
    ok( ref == 0, "expected 0 refcount after release, got %lu.\n", ref );

    IActivationFactory_Release( factory );
}

static const GUID IID_ICodecQuery_loc =
    {0x222a953a, 0xaf61, 0x4e04, {0x80, 0x8a, 0xa4, 0x63, 0x4e, 0x2f, 0x3a, 0xc4}};
static const GUID IID_ICodecSubtypesStatics_loc =
    {0xa66ac4f2, 0x888b, 0x4224, {0x8c, 0xf6, 0x2a, 0x8d, 0x4e, 0xb0, 0x23, 0x82}};
static const GUID IID_IMediaSourceStatics_loc =
    {0xf77d6fa4, 0x4652, 0x410e, {0xb1, 0xd8, 0xe9, 0xa5, 0xe2, 0x45, 0xa4, 0x5c}};
static const GUID IID_IMediaSourceStatics2_loc =
    {0xeee161a4, 0x7f13, 0x4896, {0xb8, 0xcb, 0xdf, 0x0d, 0xe5, 0xbc, 0xb9, 0xf1}};
static const GUID IID_IMediaSource2_loc =
    {0x2eb61048, 0x655f, 0x4c37, {0xb8, 0x13, 0xb4, 0xe4, 0x5d, 0xfa, 0x0a, 0xbe}};
static const GUID IID_IMediaSource3_loc =
    {0xb59f0d9b, 0x4b6e, 0x41ed, {0xbb, 0xb4, 0x7c, 0x75, 0x09, 0xa9, 0x94, 0xad}};
static const GUID IID_IMediaSource4_loc =
    {0xbdafad57, 0x8eff, 0x4c63, {0x85, 0xa6, 0x84, 0xde, 0x0a, 0xe3, 0xe4, 0xf2}};
static const GUID IID_IMediaPlaybackSource_loc =
    {0xef9dc2bc, 0x9317, 0x4696, {0xb0, 0x51, 0x2b, 0xad, 0x64, 0x31, 0x77, 0xb5}};
static const GUID IID_IClosable_loc =
    {0x30d5a829, 0x7fa4, 0x4026, {0x83, 0xbb, 0xd7, 0x5b, 0xae, 0x4e, 0xa9, 0x9e}};
static const GUID IID_IMediaPlaybackList_loc =
    {0x7f77ee9c, 0xdc42, 0x4e26, {0xa9, 0x8d, 0x78, 0x50, 0xdf, 0x8e, 0xc9, 0x25}};
static const GUID IID_IMediaPlaybackList2_loc =
    {0x7703134a, 0xe9a7, 0x47c3, {0x86, 0x2c, 0xc6, 0x56, 0xd3, 0x06, 0x83, 0xd4}};
static const GUID IID_IMediaPlaybackList3_loc =
    {0x3f79221d, 0x8854, 0x4a56, {0x9a, 0x3f, 0xfb, 0x57, 0x57, 0x77, 0x44, 0x27}};
static const GUID IID_IMediaPlaybackItem_loc =
    {0x047097d2, 0xe4af, 0x48ab, {0xb2, 0x83, 0x69, 0x29, 0xe6, 0x74, 0xec, 0xe2}};
static const GUID IID_IMediaPlaybackItem2_loc =
    {0x77206f1f, 0xc34f, 0x494f, {0x80, 0x77, 0x2b, 0xad, 0x9f, 0xf4, 0xec, 0xf1}};
static const GUID guid_IMediaClip =
    {0x53f25366, 0x5fba, 0x3ea4, {0x86, 0x93, 0x24, 0x76, 0x18, 0x11, 0x14, 0x0a}};
static const GUID guid_IMediaClipStatics =
    {0xfa402b68, 0x928f, 0x43c4, {0xbc, 0x6e, 0x78, 0x3a, 0x1a, 0x35, 0x96, 0x56}};
static const GUID guid_IMediaComposition =
    {0x2e06e605, 0xdc71, 0x41d6, {0xb8, 0x37, 0x2d, 0xb1, 0x4a, 0x29, 0x47}};
static const GUID guid_IMediaComposition2 =
    {0xa59e5372, 0x2366, 0x492c, {0xbe, 0xc8, 0xe6, 0xdf, 0xba, 0x6d, 0x02, 0x81}};
static const GUID guid_IMediaCompositionStatics =
    {0x87a08f04, 0xe32a, 0x45ce, {0x8f, 0x66, 0xa3, 0x0d, 0xf0, 0x76, 0x62, 0x24}};
static const GUID IID_IAsyncOperation_PrepareTranscodeResult_loc =
    {0xf5f07c13, 0x3047, 0x5bab, {0x8e, 0xb7, 0x6e, 0x5d, 0x7d, 0x14, 0xaf, 0xae}};
static const GUID IID_IPrepareTranscodeResult_loc =
    {0x05f25dce, 0x994f, 0x4a34, {0x9d, 0x68, 0x97, 0xcc, 0xce, 0x17, 0x30, 0xd6}};

#define MEDIA_VT(obj, idx) (((void ***)(char *)(obj))[0][(idx)])

static HRESULT media_qi( void *obj, const IID *iid, void **out )
{
    return ((HRESULT (WINAPI *)(void *, const IID *, void **))MEDIA_VT(obj, 0))( obj, iid, out );
}
static ULONG media_release( void *obj )
{
    return ((ULONG (WINAPI *)(void *))MEDIA_VT(obj, 2))( obj );
}
static HRESULT media_get_iids_( void *obj, ULONG *count, IID **iids )
{
    return ((HRESULT (WINAPI *)(void *, ULONG *, IID **))MEDIA_VT(obj, 3))( obj, count, iids );
}
static HRESULT media_activate( void *factory, void **out )
{
    return ((HRESULT (WINAPI *)(void *, void **))MEDIA_VT(factory, 6))( factory, out );
}
static HRESULT media_get_factory( const WCHAR *cls, void **factory )
{
    HSTRING str;
    HRESULT hr;

    *factory = NULL;
    hr = WindowsCreateString( cls, (UINT32)lstrlenW( cls ), &str );
    if (hr != S_OK) return hr;
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, factory );
    WindowsDeleteString( str );
    return hr;
}
static void check_migrated_iids( void *obj, ULONG expect, const GUID *first, const char *who )
{
    ULONG count = 0xdeadbeef;
    IID *iids = NULL;
    HRESULT hr;

    hr = media_get_iids_( obj, &count, &iids );
    ok( hr == S_OK, "%s GetIids hr=%#lx\n", who, hr );
    ok( count == expect && iids, "%s GetIids count=%lu iids=%p (expect %lu)\n",
        who, count, iids, expect );
    if (count && iids) ok( IsEqualGUID( &iids[0], first ), "%s GetIids[0] mismatch\n", who );
    if (iids) CoTaskMemFree( iids );
}
static void check_identity( void *obj, const IID *iid, void *expect, const char *who )
{
    void *out = (void *)0xdeadbeef;
    HRESULT hr = media_qi( obj, iid, &out );

    ok( hr == S_OK && out == expect, "%s QI identity hr=%#lx out=%p expect=%p\n",
        who, hr, out, expect );
    if (SUCCEEDED( hr )) media_release( out );
}

static void test_migrated_flat_faces( void )
{
    void *factory = NULL, *obj = NULL, *statics = NULL, *statics2 = NULL;
    void *face = NULL, *out = (void *)0xdeadbeef, *tracker = NULL, *item = NULL, *result = NULL;
    HRESULT hr;

    /* CodecQuery factory + instance (main.c) */
    hr = media_get_factory( L"Windows.Media.Core.CodecQuery", &factory );
    ok( hr == S_OK && factory, "cq factory hr=%#lx\n", hr );
    if (hr == S_OK && factory)
    {
        check_identity( factory, &IID_IUnknown, factory, "cq factory IUnknown" );
        out = (void *)0xdeadbeef;
        hr = media_qi( factory, &IID_IAgileObject, &out );
        ok( hr == S_OK && out == factory, "cq factory QI(IAgileObject) hr=%#lx out=%p\n", hr, out );
        if (SUCCEEDED( hr )) media_release( out );
        out = (void *)0xdeadbeef;
        hr = media_qi( factory, &IID_ICodecQuery_loc, &out );
        ok( hr == E_NOINTERFACE && !out, "cq factory QI(cq) hr=%#lx out=%p\n", hr, out );
        check_migrated_iids( factory, 1, &IID_IActivationFactory, "cq factory" );
        tracker = NULL;
        hr = media_qi( factory, &IID_IReferenceTracker_wine, &tracker );
        ok( hr == S_OK && tracker, "cq factory QI(tracker) hr=%#lx tracker=%p\n", hr, tracker );
        if (tracker) check_identity( tracker, &IID_IUnknown, tracker, "cq tracker IUnknown" );
        hr = media_activate( factory, &obj );
        ok( hr == S_OK && obj, "cq ActivateInstance hr=%#lx obj=%p\n", hr, obj );
        if (SUCCEEDED( hr ) && obj)
        {
            check_identity( obj, &IID_ICodecQuery_loc, obj, "cq instance face" );
            check_migrated_iids( obj, 1, &IID_ICodecQuery_loc, "cq instance" );
            media_release( obj );
        }
        media_release( factory );
    }

    /* CodecSubtypes factory statics slot */
    factory = NULL;
    hr = media_get_factory( L"Windows.Media.Core.CodecSubtypes", &factory );
    ok( hr == S_OK && factory, "cs factory hr=%#lx\n", hr );
    if (hr == S_OK && factory)
    {
        check_identity( factory, &IID_IUnknown, factory, "cs factory IUnknown" );
        hr = media_qi( factory, &IID_ICodecSubtypesStatics_loc, &statics );
        ok( hr == S_OK && statics == (BYTE *)factory + sizeof(void *),
            "cs factory QI(statics) hr=%#lx ptr=%p factory=%p\n", hr, statics, factory );
        if (statics)
        {
            check_identity( statics, &IID_IUnknown, factory, "cs statics IUnknown" );
            media_release( statics );
        }
        check_migrated_iids( factory, 2, &IID_IActivationFactory, "cs factory" );
        tracker = NULL;
        hr = media_qi( factory, &IID_IReferenceTracker_wine, &tracker );
        ok( hr == S_OK && tracker, "cs factory QI(tracker) hr=%#lx tracker=%p\n", hr, tracker );
        media_release( factory );
    }

    /* MediaSource factory + instance multi-slots (main.c) */
    factory = NULL;
    hr = media_get_factory( L"Windows.Media.Core.MediaSource", &factory );
    ok( hr == S_OK && factory, "ms factory hr=%#lx\n", hr );
    if (hr == S_OK && factory)
    {
        check_identity( factory, &IID_IUnknown, factory, "ms factory IUnknown" );
        hr = media_qi( factory, &IID_IMediaSourceStatics_loc, &statics );
        ok( hr == S_OK && statics == (BYTE *)factory + sizeof(void *),
            "ms factory QI(statics) hr=%#lx ptr=%p factory=%p\n", hr, statics, factory );
        hr = media_qi( factory, &IID_IMediaSourceStatics2_loc, &statics2 );
        ok( hr == S_OK && statics2 == (BYTE *)factory + 2 * sizeof(void *),
            "ms factory QI(statics2) hr=%#lx ptr=%p factory=%p\n", hr, statics2, factory );
        if (statics) check_identity( statics, &IID_IUnknown, factory, "ms statics IUnknown" );
        check_migrated_iids( factory, 3, &IID_IActivationFactory, "ms factory" );
        tracker = NULL;
        hr = media_qi( factory, &IID_IReferenceTracker_wine, &tracker );
        ok( hr == S_OK && tracker, "ms factory QI(tracker) hr=%#lx tracker=%p\n", hr, tracker );

        if (statics)
        {
            obj = NULL;
            hr = ((HRESULT (WINAPI *)(void *, void *, void **))MEDIA_VT(statics, 13))(
                statics, NULL, &obj );
            ok( hr == S_OK && obj, "MediaSource CreateFromUri hr=%#lx obj=%p\n", hr, obj );
            if (SUCCEEDED( hr ) && obj)
            {
                check_identity( obj, &IID_IMediaSource2_loc, obj, "ms instance source2" );
                check_identity( obj, &IID_IUnknown, obj, "ms instance IUnknown" );
                hr = media_qi( obj, &IID_IMediaSource3_loc, &face );
                ok( hr == S_OK && face == (BYTE *)obj + sizeof(void *),
                    "ms QI(source3) hr=%#lx ptr=%p obj=%p\n", hr, face, obj );
                if (face) media_release( face );
                hr = media_qi( obj, &IID_IMediaSource4_loc, &face );
                ok( hr == S_OK && face == (BYTE *)obj + 2 * sizeof(void *),
                    "ms QI(source4) hr=%#lx ptr=%p obj=%p\n", hr, face, obj );
                if (face) media_release( face );
                hr = media_qi( obj, &IID_IMediaPlaybackSource_loc, &face );
                ok( hr == S_OK && face == (BYTE *)obj + 3 * sizeof(void *),
                    "ms QI(playbacksource) hr=%#lx ptr=%p obj=%p\n", hr, face, obj );
                if (face) media_release( face );
                hr = media_qi( obj, &IID_IClosable_loc, &face );
                ok( hr == S_OK && face == (BYTE *)obj + 4 * sizeof(void *),
                    "ms QI(closable) hr=%#lx ptr=%p obj=%p\n", hr, face, obj );
                if (face)
                {
                    check_identity( face, &IID_IUnknown, obj, "ms closable IUnknown" );
                    media_release( face );
                }
                check_migrated_iids( obj, 5, &IID_IMediaSource2_loc, "ms instance" );
                tracker = NULL;
                hr = media_qi( obj, &IID_IReferenceTracker_wine, &tracker );
                ok( hr == S_OK && tracker, "ms instance QI(tracker) hr=%#lx tracker=%p\n",
                    hr, tracker );
                media_release( obj );
            }
        }
        if (statics) media_release( statics );
        if (statics2) media_release( statics2 );
        media_release( factory );
    }

    /* MediaPlaybackList factory + instance + item (main.c) */
    factory = NULL;
    hr = media_get_factory( L"Windows.Media.Playback.MediaPlaybackList", &factory );
    ok( hr == S_OK && factory, "mpl factory hr=%#lx\n", hr );
    if (hr == S_OK && factory)
    {
        check_identity( factory, &IID_IUnknown, factory, "mpl factory IUnknown" );
        check_migrated_iids( factory, 1, &IID_IActivationFactory, "mpl factory" );
        tracker = NULL;
        hr = media_qi( factory, &IID_IReferenceTracker_wine, &tracker );
        ok( hr == S_OK && tracker, "mpl factory QI(tracker) hr=%#lx tracker=%p\n", hr, tracker );
        hr = media_activate( factory, &obj );
        ok( hr == S_OK && obj, "mpl ActivateInstance hr=%#lx obj=%p\n", hr, obj );
        if (SUCCEEDED( hr ) && obj)
        {
            check_identity( obj, &IID_IMediaPlaybackList_loc, obj, "mpl instance list" );
            hr = media_qi( obj, &IID_IMediaPlaybackList2_loc, &face );
            ok( hr == S_OK && face == (BYTE *)obj + sizeof(void *),
                "mpl QI(list2) hr=%#lx ptr=%p obj=%p\n", hr, face, obj );
            if (face) media_release( face );
            hr = media_qi( obj, &IID_IMediaPlaybackList3_loc, &face );
            ok( hr == S_OK && face == (BYTE *)obj + 2 * sizeof(void *),
                "mpl QI(list3) hr=%#lx ptr=%p obj=%p\n", hr, face, obj );
            if (face) media_release( face );
            hr = media_qi( obj, &IID_IMediaPlaybackSource_loc, &face );
            ok( hr == S_OK && face == (BYTE *)obj + 3 * sizeof(void *),
                "mpl QI(playbacksource) hr=%#lx ptr=%p obj=%p\n", hr, face, obj );
            if (face)
            {
                check_identity( face, &IID_IUnknown, obj, "mpl source IUnknown" );
                media_release( face );
            }
            check_migrated_iids( obj, 4, &IID_IMediaPlaybackList_loc, "mpl instance" );
            tracker = NULL;
            hr = media_qi( obj, &IID_IReferenceTracker_wine, &tracker );
            ok( hr == S_OK && tracker, "mpl instance QI(tracker) hr=%#lx tracker=%p\n", hr, tracker );

            item = NULL;
            hr = ((HRESULT (WINAPI *)(void *, void **))MEDIA_VT(obj, 17))( obj, &item );
            ok( hr == S_OK && item, "mpl get_CurrentItem hr=%#lx item=%p\n", hr, item );
            if (SUCCEEDED( hr ) && item)
            {
                check_identity( item, &IID_IMediaPlaybackItem_loc, item, "mpi item" );
                hr = media_qi( item, &IID_IMediaPlaybackItem2_loc, &face );
                ok( hr == S_OK && face == (BYTE *)item + sizeof(void *),
                    "mpi QI(item2) hr=%#lx ptr=%p item=%p\n", hr, face, item );
                if (face) media_release( face );
                check_migrated_iids( item, 2, &IID_IMediaPlaybackItem_loc, "mpi item" );
                tracker = NULL;
                hr = media_qi( item, &IID_IReferenceTracker_wine, &tracker );
                ok( hr == S_OK && tracker, "mpi item QI(tracker) hr=%#lx tracker=%p\n", hr, tracker );
                if (tracker) check_identity( tracker, &IID_IUnknown, tracker, "mpi tracker IUnknown" );
                media_release( item );
            }
            media_release( obj );
        }
        media_release( factory );
    }

    /* MediaClip and MediaComposition factory + instances (editing.c) */
    factory = NULL;
    hr = media_get_factory( L"Windows.Media.Editing.MediaClip", &factory );
    ok( hr == S_OK && factory, "clip factory hr=%#lx\n", hr );
    if (hr == S_OK && factory)
    {
        check_identity( factory, &IID_IUnknown, factory, "clip factory IUnknown" );
        hr = media_qi( factory, &guid_IMediaClipStatics, &statics );
        ok( hr == S_OK && statics == factory, "clip factory QI(statics) hr=%#lx ptr=%p factory=%p\n",
            hr, statics, factory );
        check_migrated_iids( factory, 2, &IID_IActivationFactory, "clip factory" );
        hr = media_activate( factory, &obj );
        ok( hr == S_OK && obj, "clip ActivateInstance hr=%#lx obj=%p\n", hr, obj );
        if (SUCCEEDED( hr ) && obj)
        {
            check_identity( obj, &guid_IMediaClip, obj, "clip instance" );
            check_migrated_iids( obj, 1, &guid_IMediaClip, "clip instance" );
            media_release( obj );
        }
        media_release( factory );
    }

    factory = NULL;
    hr = media_get_factory( L"Windows.Media.Editing.MediaComposition", &factory );
    ok( hr == S_OK && factory, "comp factory hr=%#lx\n", hr );
    if (hr == S_OK && factory)
    {
        check_identity( factory, &IID_IUnknown, factory, "comp factory IUnknown" );
        hr = media_qi( factory, &guid_IMediaCompositionStatics, &statics );
        ok( hr == S_OK && statics == factory, "comp factory QI(statics) hr=%#lx ptr=%p factory=%p\n",
            hr, statics, factory );
        check_migrated_iids( factory, 2, &IID_IActivationFactory, "comp factory" );
        hr = media_activate( factory, &obj );
        ok( hr == S_OK && obj, "comp ActivateInstance hr=%#lx obj=%p\n", hr, obj );
        if (SUCCEEDED( hr ) && obj )
        {
            check_identity( obj, &guid_IMediaComposition, obj, "comp instance" );
            hr = media_qi( obj, &guid_IMediaComposition2, &face );
            ok( hr == S_OK && face == (BYTE *)obj + sizeof(void *),
                "comp QI(comp2) hr=%#lx ptr=%p obj=%p\n", hr, face, obj );
            if (face)
            {
                check_identity( face, &IID_IUnknown, obj, "comp2 IUnknown" );
                media_release( face );
            }
            check_migrated_iids( obj, 2, &guid_IMediaComposition, "comp instance" );
            media_release( obj );
        }
        media_release( factory );
    }

    /* MediaTranscoder instance + async chain (transcoder.c) */
    factory = NULL;
    hr = media_get_factory( L"Windows.Media.Transcoding.MediaTranscoder", &factory );
    ok( hr == S_OK && factory, "transcoder factory hr=%#lx\n", hr );
    if (hr == S_OK && factory)
    {
        check_identity( factory, &IID_IUnknown, factory, "transcoder factory IUnknown" );
        check_migrated_iids( factory, 1, &IID_IActivationFactory, "transcoder factory" );
        hr = media_activate( factory, &obj );
        ok( hr == S_OK && obj, "transcoder ActivateInstance hr=%#lx obj=%p\n", hr, obj );
        if (SUCCEEDED( hr ) && obj )
        {
            check_identity( obj, &IID_IMediaTranscoder, obj, "transcoder instance" );
            hr = media_qi( obj, &IID_IMediaTranscoder2, &face );
            ok( hr == S_OK && face == (BYTE *)obj + sizeof(void *),
                "transcoder QI(IMediaTranscoder2) hr=%#lx ptr=%p obj=%p\n", hr, face, obj );
            if (face)
            {
                check_identity( face, &IID_IUnknown, obj, "transcoder2 IUnknown" );
                media_release( face );
            }
            check_migrated_iids( obj, 2, &IID_IMediaTranscoder, "transcoder instance" );

            statics = NULL;
            hr = ((HRESULT (WINAPI *)(void *, void *, void *, void *, void **))MEDIA_VT(obj, 19))(
                obj, NULL, NULL, NULL, &statics );
            ok( hr == S_OK && statics, "PrepareFileTranscodeAsync hr=%#lx op=%p\n", hr, statics );
            if (SUCCEEDED( hr ) && statics )
            {
                check_identity( statics, &IID_IAsyncOperation_PrepareTranscodeResult_loc, statics,
                                "prepare op" );
                hr = media_qi( statics, &IID_IAsyncInfo, &face );
                ok( hr == S_OK && face == (BYTE *)statics + sizeof(void *),
                    "prepare op QI(IAsyncInfo) hr=%#lx ptr=%p op=%p\n", hr, face, statics );
                if (face)
                {
                    check_identity( face, &IID_IUnknown, statics, "prepare asyncinfo IUnknown" );
                    media_release( face );
                }
                check_migrated_iids( statics, 2, &IID_IAsyncOperation_PrepareTranscodeResult_loc,
                                     "prepare op" );

                result = NULL;
                hr = ((HRESULT (WINAPI *)(void *, void **))MEDIA_VT(statics, 8))( statics, &result );
                ok( hr == S_OK && result, "prepare GetResults hr=%#lx result=%p\n", hr, result );
                if (SUCCEEDED( hr ) && result )
                {
                    check_identity( result, &IID_IPrepareTranscodeResult_loc, result, "prepare result" );
                    check_migrated_iids( result, 1, &IID_IPrepareTranscodeResult_loc, "prepare result" );
                    media_release( result );
                }
                media_release( statics );
            }
            media_release( obj );
        }
        media_release( factory );
    }
}

START_TEST(media)
{
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    test_CaptionStatics();
    test_MediaTranscoderStatics();
    test_MediaProtectionManager();
    test_migrated_flat_faces();

    RoUninitialize();
}
