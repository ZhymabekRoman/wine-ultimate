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
#include <stdlib.h>
#include <string.h>

#include "windef.h"
#include "winbase.h"
#include "wingdi.h"
#include "winuser.h"
#include "winstring.h"

#include "roapi.h"

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#define WIDL_using_Windows_Devices_Input
#define WIDL_using_Windows_UI
#define WIDL_using_Windows_UI_Input
#define WIDL_using_Windows_UI_Core
#define WIDL_using_Windows_ApplicationModel_Core
#include "windows.foundation.h"
#include "windows.devices.input.h"
#include "windows.ui.h"
#include "windows.ui.input.h"
#include "windows.ui.core.h"
#include "windows.applicationmodel.core.h"

#include "wine/test.h"
#include "wine/winrt_tracker_face.h"

#define check_interface( obj, iid, is_broken ) check_interface_( __LINE__, obj, iid, is_broken )
static void check_interface_( unsigned int line, void *obj, const IID *iid, BOOL is_broken )
{
    IUnknown *iface = obj;
    IUnknown *unk;
    HRESULT hr;

    hr = IUnknown_QueryInterface( iface, iid, (void **)&unk );
    ok_(__FILE__, line)( hr == S_OK || broken( is_broken && hr == E_NOINTERFACE ), "got hr %#lx.\n", hr );
    if (SUCCEEDED(hr))
        IUnknown_Release( unk );
}

/* Windows WinRT objects are agile: the free-threaded marshaler must be
 * reachable through IMarshal, or a projection that builds an object on a
 * worker thread (e.g. the app's TrayIconManager constructing a BitmapImage
 * off the UI thread) gets a proxy whose channel fails the call with
 * RPC_E_WRONG_THREAD (0x8001010e). */
static void test_BitmapImage_factory_agile(void)
{
    static const WCHAR *name = L"Microsoft.UI.Xaml.Media.Imaging.BitmapImage";
    IActivationFactory *factory = (void *)0xdeadbeef;
    HSTRING str;
    HRESULT hr;

    winetest_push_context( "BitmapImage factory agile" );

    hr = WindowsCreateString( name, wcslen( name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory got hr %#lx.\n", hr );
    if (hr != S_OK) return;

    check_interface( factory, &IID_IMarshal, FALSE );
    check_interface( factory, &IID_IAgileObject, FALSE );

    /* the activated instance must be agile too: TrayIconManager builds the
     * BitmapImage on a worker thread and the projection QIs IAgileObject
     * right after activation to decide between agile and proxied access */
    {
        IInspectable *instance = (void *)0xdeadbeef;
        hr = IActivationFactory_ActivateInstance( factory, &instance );
        ok( hr == S_OK, "ActivateInstance got hr %#lx.\n", hr );
        if (hr == S_OK)
        {
            check_interface( instance, &IID_IMarshal, FALSE );
            check_interface( instance, &IID_IAgileObject, FALSE );
            IInspectable_Release( instance );
        }
    }

    IActivationFactory_Release( factory );
    winetest_pop_context();
}

/* WinStore's ThemeAwareBitmapSource constructor reaches the abstract base class
 * through RoGetActivationFactory(BitmapSource, IBitmapSourceFactory); the
 * composable factory must be served, or the managed constructor fails with
 * InvalidCastException (E_NOINTERFACE). */
static void test_BitmapSource_composable_factory(void)
{
    static const WCHAR *name = L"Windows.UI.Xaml.Media.Imaging.BitmapSource";
    static const GUID iid_bitmap_source_factory =
        { 0xe240420e, 0xd4a7, 0x49a4, { 0xa0, 0xb4, 0xa5, 0x9f, 0xdd, 0x77, 0xe5, 0x08 } };
    IUnknown *factory = (void *)0xdeadbeef;
    HSTRING str;
    HRESULT hr;

    winetest_push_context( "BitmapSource composable factory" );

    hr = WindowsCreateString( name, wcslen( name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &iid_bitmap_source_factory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory != NULL, "RoGetActivationFactory got hr %#lx, factory %p.\n", hr, factory );
    if (hr == S_OK && factory)
        IUnknown_Release( factory );

    winetest_pop_context();
}

static void test_ColorHelper(void)
{
    static const WCHAR *color_helper_statics_name = L"Windows.UI.ColorHelper";
    IColorHelperStatics *color_helper_statics = (void *)0xdeadbeef;
    IActivationFactory *factory = (void *)0xdeadbeef;
    Color color;
    HSTRING str;
    HRESULT hr;

    hr = WindowsCreateString( color_helper_statics_name, wcslen( color_helper_statics_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    if (hr == REGDB_E_CLASSNOTREG)
    {
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( color_helper_statics_name ) );
        return;
    }

    check_interface( factory, &IID_IUnknown, FALSE );
    check_interface( factory, &IID_IInspectable, FALSE );
    check_interface( factory, &IID_IAgileObject, TRUE /* Missing on Windows older than 1809v2 */ );

    hr = IActivationFactory_QueryInterface( factory, &IID_IColorHelperStatics, (void **)&color_helper_statics );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    memset( &color, 0, sizeof( color ) );
    hr = IColorHelperStatics_FromArgb( color_helper_statics, 255, 255, 255, 255, NULL );
    ok( hr == E_POINTER, "got hr %#lx.\n", hr );
    hr = IColorHelperStatics_FromArgb( color_helper_statics, 255, 255, 255, 255, &color );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( color.A == 255 && color.R == 255 && color.G == 255 && color.B == 255,
        "got color.A = %u, color.R = %u, color.G = %u, color.B = %u,\n", color.A, color.R, color.G, color.B );

    IColorHelperStatics_Release( color_helper_statics );
    IActivationFactory_Release( factory );
}

/* Phase A1: ColorHelper/SizeHelper statics factories moved to winrt_object.h
 * flat leading slots.  Pins face sets, aliases, canonical identity, refcount
 * transitions, tracker decline and the preserved GetIids/RCN/TL behavior. */
static void test_WinrtCoreColorHelperQIs(void)
{
    static const GUID IID_IColorHelperStatics_WinUI_t =
        { 0x1d1d85a1, 0xeb63, 0x538a, { 0x84, 0xf0, 0x01, 0x92, 0x10, 0xbc, 0x40, 0x6b } };
    static const GUID IID_IColorHelperStatics_WinUI2_t =
        { 0x982a2d93, 0x0ec4, 0x56b7, { 0x9c, 0x20, 0x0b, 0x5c, 0x77, 0x94, 0x90, 0x66 } };
    static const GUID IID_ISizeHelperStatics_t =
        { 0x6286c5b2, 0xcf78, 0x4915, { 0xaa, 0x40, 0x76, 0x00, 0x4a, 0x16, 0x5f, 0x5e } };
    static const GUID bogus_iid =
        { 0x3a6d90c4, 0x51b2, 0x4f77, { 0x9c, 0x13, 0x62, 0x7e, 0x0a, 0xbd, 0x44, 0x85 } };
    static const WCHAR *color_cls = L"Windows.UI.ColorHelper";
    static const WCHAR *size_cls = L"Windows.UI.Xaml.SizeHelper";
    /* the pre-migration stub passes length 25 for the 26-character literal,
     * so the preserved RCN HSTRING is the 25-character prefix */
    static const WCHAR *size_rcn = L"Windows.UI.Xaml.SizeHelpe";
    IActivationFactory *factory = (void *)0xdeadbeef;
    IColorHelperStatics *statics = (void *)0xdeadbeef;
    IInspectable *inst = (void *)0xdeadbeef;
    void *face = (void *)0xdeadbeef;
    HSTRING str, name;
    const WCHAR *raw;
    ULONG count, added1, added2, rel1, rel2;
    ULONG s_added, s_released;
    IID *iids;
    TrustLevel level;
    HRESULT hr;

    /* ---- Windows.UI.ColorHelper ---- */
    hr = WindowsCreateString( color_cls, wcslen( color_cls ), &str );
    ok( hr == S_OK, "ColorHelper create string hr %#lx.\n", hr );
    factory = (void *)0xdeadbeef;
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory != (void *)0xdeadbeef, "ColorHelper factory hr %#lx.\n", hr );
    if (FAILED( hr ) || factory == (void *)0xdeadbeef) return;

    for (count = 0; count < 3; count++)
    {
        static const GUID *arms[3] = { &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject };
        face = (void *)0xdeadbeef;
        hr = IActivationFactory_QueryInterface( factory, arms[count], &face );
        ok( hr == S_OK && face == (void *)factory,
            "ColorHelper arm %lu QI hr %#lx face %p factory %p.\n",
            (unsigned long)count, hr, face, factory );
        if (SUCCEEDED( hr )) IUnknown_Release( (IUnknown *)face );
    }

    statics = (void *)0xdeadbeef;
    hr = IActivationFactory_QueryInterface( factory, &IID_IColorHelperStatics, (void **)&statics );
    ok( hr == S_OK && statics != (void *)0xdeadbeef, "ColorHelper statics QI hr %#lx.\n", hr );
    if (FAILED( hr ) || statics == (void *)0xdeadbeef)
    {
        IActivationFactory_Release( factory );
        return;
    }

    face = (void *)0xdeadbeef;
    hr = IActivationFactory_QueryInterface( factory, &IID_IColorHelperStatics_WinUI_t, &face );
    ok( hr == S_OK && face == (void *)statics, "ColorHelper WinUI alias QI hr %#lx face %p.\n", hr, face );
    if (SUCCEEDED( hr )) IUnknown_Release( (IUnknown *)face );

    face = (void *)0xdeadbeef;
    hr = IActivationFactory_QueryInterface( factory, &IID_IColorHelperStatics_WinUI2_t, &face );
    ok( hr == S_OK && face == (void *)statics, "ColorHelper WinUI2 alias QI hr %#lx face %p.\n", hr, face );
    if (SUCCEEDED( hr )) IUnknown_Release( (IUnknown *)face );

    /* canonical identity from the secondary statics face */
    face = (void *)0xdeadbeef;
    hr = IInspectable_QueryInterface( (IInspectable *)statics, &IID_IUnknown, &face );
    ok( hr == S_OK && face == (void *)factory, "ColorHelper statics->IUnknown hr %#lx face %p.\n", hr, face );
    if (SUCCEEDED( hr )) IUnknown_Release( (IUnknown *)face );

    /* unknown IID and the combase tracker face are declined, *out cleared */
    face = (void *)0xdeadbeef;
    hr = IActivationFactory_QueryInterface( factory, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "ColorHelper unknown QI hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = IActivationFactory_QueryInterface( factory, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "ColorHelper factory tracker QI hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = IInspectable_QueryInterface( (IInspectable *)statics, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "ColorHelper statics tracker QI hr %#lx face %p.\n", hr, face );

    /* dynamic shared refcount on both faces (AddRef increments, Release decrements) */
    added1 = IActivationFactory_AddRef( factory );
    added2 = IActivationFactory_AddRef( factory );
    rel1 = IActivationFactory_Release( factory );
    rel2 = IActivationFactory_Release( factory );
    ok( added2 == added1 + 1 && rel1 == added2 - 1 && rel2 == rel1 - 1 && rel2 == added1 - 1,
        "ColorHelper ref transitions AddRef %lu/%lu Release %lu/%lu.\n",
        added1, added2, rel1, rel2 );
    s_added = IColorHelperStatics_AddRef( statics );
    s_released = IColorHelperStatics_Release( statics );
    ok( s_added == s_released + 1, "ColorHelper statics ref AddRef %lu Release %lu.\n",
        s_added, s_released );

    /* preserved GetIids/RCN/TL/ActivateInstance stubs */
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = IActivationFactory_GetIids( factory, &count, &iids );
    ok( hr == E_NOTIMPL, "ColorHelper factory GetIids hr %#lx.\n", hr );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = IInspectable_GetIids( (IInspectable *)statics, &count, &iids );
    ok( hr == E_NOTIMPL, "ColorHelper statics GetIids hr %#lx.\n", hr );
    name = NULL;
    hr = IActivationFactory_GetRuntimeClassName( factory, &name );
    ok( hr == E_NOTIMPL, "ColorHelper factory RCN hr %#lx.\n", hr );
    level = 0xdeadbeef;
    hr = IActivationFactory_GetTrustLevel( factory, &level );
    ok( hr == E_NOTIMPL, "ColorHelper factory TL hr %#lx.\n", hr );
    inst = (void *)0xdeadbeef;
    hr = IActivationFactory_ActivateInstance( factory, &inst );
    ok( hr == E_NOTIMPL, "ColorHelper ActivateInstance hr %#lx.\n", hr );

    IColorHelperStatics_Release( statics );
    IActivationFactory_Release( factory );

    /* ---- Windows.UI.Xaml.SizeHelper ---- */
    hr = WindowsCreateString( size_cls, wcslen( size_cls ), &str );
    ok( hr == S_OK, "SizeHelper create string hr %#lx.\n", hr );
    factory = (void *)0xdeadbeef;
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory != (void *)0xdeadbeef, "SizeHelper factory hr %#lx.\n", hr );
    if (FAILED( hr ) || factory == (void *)0xdeadbeef) goto size_helper_out;

    for (count = 0; count < 3; count++)
    {
        static const GUID *arms[3] = { &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject };
        face = (void *)0xdeadbeef;
        hr = IActivationFactory_QueryInterface( factory, arms[count], &face );
        ok( hr == S_OK && face == (void *)factory,
            "SizeHelper arm %lu QI hr %#lx face %p factory %p.\n",
            (unsigned long)count, hr, face, factory );
        if (SUCCEEDED( hr )) IUnknown_Release( (IUnknown *)face );
    }

    face = (void *)0xdeadbeef;
    hr = IActivationFactory_QueryInterface( factory, &IID_ISizeHelperStatics_t, &face );
    ok( hr == S_OK && face != (void *)0xdeadbeef && face != (void *)factory,
        "SizeHelper statics QI hr %#lx face %p.\n", hr, face );
    if (SUCCEEDED( hr ))
    {
        void *statics_face = face;
        void *unk = (void *)0xdeadbeef;

        hr = IInspectable_QueryInterface( (IInspectable *)statics_face, &IID_IUnknown, &unk );
        ok( hr == S_OK && unk == (void *)factory, "SizeHelper statics->IUnknown hr %#lx unk %p.\n", hr, unk );
        if (SUCCEEDED( hr )) IUnknown_Release( (IUnknown *)unk );

        face = (void *)0xdeadbeef;
        hr = IInspectable_QueryInterface( (IInspectable *)statics_face, &bogus_iid, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "SizeHelper unknown QI hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = IInspectable_QueryInterface( (IInspectable *)statics_face, &IID_IReferenceTracker_wine, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "SizeHelper statics tracker QI hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = IActivationFactory_QueryInterface( factory, &IID_IReferenceTracker_wine, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "SizeHelper factory tracker QI hr %#lx face %p.\n", hr, face );

        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = IActivationFactory_GetIids( factory, &count, &iids );
        ok( hr == S_OK && count == 0 && iids == NULL,
            "SizeHelper factory GetIids hr %#lx count %lu iids %p.\n", hr, count, (void *)iids );
        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = IInspectable_GetIids( (IInspectable *)statics_face, &count, &iids );
        ok( hr == S_OK && count == 0 && iids == NULL,
            "SizeHelper statics GetIids hr %#lx count %lu iids %p.\n", hr, count, (void *)iids );

        name = NULL;
        hr = IActivationFactory_GetRuntimeClassName( factory, &name );
        ok( hr == S_OK && name != NULL, "SizeHelper factory RCN hr %#lx name %p.\n", hr, name );
        raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
        ok( raw && !lstrcmpW( raw, size_rcn ), "SizeHelper factory RCN text %s.\n", debugstr_w( raw ) );
        if (name) WindowsDeleteString( name );
        name = NULL;
        hr = IInspectable_GetRuntimeClassName( (IInspectable *)statics_face, &name );
        ok( hr == S_OK && name != NULL, "SizeHelper statics RCN hr %#lx.\n", hr );
        if (name) WindowsDeleteString( name );

        level = 0xdeadbeef;
        hr = IActivationFactory_GetTrustLevel( factory, &level );
        ok( hr == S_OK && level == BaseTrust, "SizeHelper factory TL hr %#lx level %d.\n", hr, level );
        level = 0xdeadbeef;
        hr = IInspectable_GetTrustLevel( (IInspectable *)statics_face, &level );
        ok( hr == S_OK && level == BaseTrust, "SizeHelper statics TL hr %#lx level %d.\n", hr, level );

        inst = (void *)0xdeadbeef;
        hr = IActivationFactory_ActivateInstance( factory, &inst );
        ok( hr == E_NOTIMPL, "SizeHelper ActivateInstance hr %#lx.\n", hr );

        s_added = IActivationFactory_AddRef( factory );
        s_released = IActivationFactory_Release( factory );
        ok( s_added == s_released + 1, "SizeHelper ref AddRef %lu Release %lu.\n", s_added, s_released );

        IUnknown_Release( (IUnknown *)statics_face );
    }
    IActivationFactory_Release( factory );

size_helper_out:
    (void)0;
}

/* Phase-0 baseline lock for the windows.ui.xaml winrt_object.h migration:
 * pins the perf-critical struct uwp_element offsets/size and dispatch QI
 * counters, plus the fixed-singleton and tracker-decline behaviors that
 * migration steps must not disturb. */
static void test_WinrtCoreBaselineLock(void)
{
    static const GUID bogus_iid =
        { 0x8f4b1c2d, 0x7a63, 0x4e91, { 0xb5, 0xd2, 0x09, 0x36, 0xce, 0x74, 0xa1, 0x55 } };
    void (WINAPI *p_baseline)( UINT64 * ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    UINT64 before[11], after[11], mid[11];
    IActivationFactory *factory = NULL;
    IInspectable *inst = NULL, *out = (void *)0xdeadbeef;
    ULONG count = 0xdeadbeef, added, released;
    IID *iids = (IID *)0xdeadbeef;
    HSTRING str;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_baseline = (void *)GetProcAddress( hmod, "uwp_test_xaml_baseline" );
    ok( !!p_baseline, "uwp_test_xaml_baseline not exported\n" );
    if (!p_baseline) return;

    memset( before, 0, sizeof(before) );
    p_baseline( before );

    /* Element layout lock: the 2624-byte cap and the hot field offsets the
     * VMAP/QI map and caches rely on. */
    ok( before[0] == 2584 && before[0] <= 2624, "struct uwp_element size %llu.\n",
        (unsigned long long)before[0] );
    ok( before[1] == 0, "nondelegating_iface offset %llu.\n", (unsigned long long)before[1] );
    ok( before[2] == 1000, "outer offset %llu.\n", (unsigned long long)before[2] );
    ok( before[3] == 1484, "name_id offset %llu.\n", (unsigned long long)before[3] );
    ok( before[4] == 1488, "name_flags offset %llu.\n", (unsigned long long)before[4] );
    ok( before[5] == 2568, "IUIElementProtected_iface offset %llu.\n", (unsigned long long)before[5] );
    ok( before[6] == 2576, "protected_cursor offset %llu.\n", (unsigned long long)before[6] );

    /* Fixed singleton factory: ResourceDictionary factory keeps AddRef 2 /
     * Release 1 and its two-IID GetIids list. */
    hr = WindowsCreateString( L"Windows.UI.Xaml.ResourceDictionary",
                              wcslen( L"Windows.UI.Xaml.ResourceDictionary" ), &str );
    ok( hr == S_OK, "RD create string hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory != NULL, "RD RoGetActivationFactory hr %#lx factory %p.\n", hr, factory );
    if (SUCCEEDED( hr ))
    {
        added = IActivationFactory_AddRef( factory );
        released = IActivationFactory_Release( factory );
        ok( added == 2 && released == 1, "RD fixed factory AddRef %lu Release %lu.\n", added, released );
        added = IActivationFactory_AddRef( factory );
        released = IActivationFactory_Release( factory );
        ok( added == 2 && released == 1, "RD fixed factory repeated AddRef %lu Release %lu.\n", added, released );

        hr = IActivationFactory_GetIids( factory, &count, &iids );
        ok( hr == S_OK && count == 2 && iids && iids != (IID *)0xdeadbeef,
            "RD factory GetIids hr %#lx count %lu iids %p.\n", hr, count, (void *)iids );
        if (iids && iids != (IID *)0xdeadbeef) CoTaskMemFree( iids );

        /* RD instance deliberately declines the combase tracker face. */
        inst = (void *)0xdeadbeef;
        hr = IActivationFactory_ActivateInstance( factory, &inst );
        ok( hr == S_OK && inst != NULL, "RD ActivateInstance hr %#lx inst %p.\n", hr, inst );
        if (SUCCEEDED( hr ) && inst)
        {
            out = (void *)0xdeadbeef;
            hr = IInspectable_QueryInterface( inst, &IID_IReferenceTracker_wine, (void **)&out );
            ok( hr == E_NOINTERFACE && out == NULL,
                "RD tracker QI hr %#lx out %p.\n", hr, out );
            IUnknown_Release( (IUnknown *)inst );
        }
        IActivationFactory_Release( factory );
    }

    /* Element QI counters: activation face QI goes through the inline
     * nondelegating fast path; an unknown IID misses without bumping hits. */
    str = NULL;
    hr = WindowsCreateString( L"Windows.UI.Xaml.Controls.ContentControl",
                              wcslen( L"Windows.UI.Xaml.Controls.ContentControl" ), &str );
    ok( hr == S_OK, "CC create string hr %#lx.\n", hr );
    factory = NULL;
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory != NULL, "CC RoGetActivationFactory hr %#lx.\n", hr );
    if (SUCCEEDED( hr ))
    {
        inst = NULL;
        hr = IActivationFactory_ActivateInstance( factory, &inst );
        IActivationFactory_Release( factory );
        ok( hr == S_OK && inst != NULL, "CC ActivateInstance hr %#lx inst %p.\n", hr, inst );
        if (SUCCEEDED( hr ) && inst)
        {
            p_baseline( before );

            out = (void *)0xdeadbeef;
            hr = IInspectable_QueryInterface( inst, &bogus_iid, (void **)&out );
            ok( hr == E_NOINTERFACE && out == NULL, "bogus QI hr %#lx out %p.\n", hr, out );
            p_baseline( mid );
            ok( mid[7] == before[7] + 1 && mid[10] == before[10] + 1 &&
                mid[8] == before[8] && mid[9] == before[9],
                "miss counters calls %llu inline %llu generic %llu misses %llu.\n",
                (unsigned long long)(mid[7] - before[7]),
                (unsigned long long)(mid[8] - before[8]),
                (unsigned long long)(mid[9] - before[9]),
                (unsigned long long)(mid[10] - before[10]) );

            out = (void *)0xdeadbeef;
            hr = IInspectable_QueryInterface( inst, &IID_IInspectable, (void **)&out );
            ok( hr == S_OK && out != NULL, "IInspectable QI hr %#lx out %p.\n", hr, out );
            p_baseline( after );
            ok( after[7] == mid[7] + 1 && after[8] == mid[8] + 1 &&
                after[9] == mid[9] && after[10] == mid[10],
                "inline counters calls %llu inline %llu generic %llu misses %llu.\n",
                (unsigned long long)(after[7] - mid[7]),
                (unsigned long long)(after[8] - mid[8]),
                (unsigned long long)(after[9] - mid[9]),
                (unsigned long long)(after[10] - mid[10]) );

            {
                void *canon = out, *unk = (void *)0xdeadbeef;
                hr = IInspectable_QueryInterface( inst, &IID_IUnknown, &unk );
                ok( hr == S_OK && unk == canon, "IUnknown QI hr %#lx unk %p canon %p.\n",
                    hr, unk, canon );
                if (SUCCEEDED( hr ) && unk) IUnknown_Release( (IUnknown *)unk );
                IUnknown_Release( (IUnknown *)canon );
            }
            IUnknown_Release( (IUnknown *)inst );
        }
    }
}

static const GUID IID_ISwapChainPanelNative = {0xf92f19d2, 0x3ade, 0x45a6, {0xa2, 0x0c, 0xf6, 0xf1, 0xea, 0x90, 0x55, 0x4b}};

struct test_thickness;

struct test_ptr_args_vtbl
{
    void *pad0_8[9];
    HRESULT (WINAPI *put_Handled)(void *, boolean);
    HRESULT (WINAPI *GetCurrentPoint)(void *, void *, IPointerPoint **);
};
struct test_ptr_args_iface { const struct test_ptr_args_vtbl *lpVtbl; };

struct test_window_statics_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *get_Current)(void *, void **);
};
struct test_window_statics_iface { const struct test_window_statics_vtbl *lpVtbl; };

struct test_window_vtbl
{
    void *pad0_8[9];
    HRESULT (WINAPI *put_Content)(void *, void *);
    HRESULT (WINAPI *get_CoreWindow)(void *, ICoreWindow **);
    void *pad11_19[9];
    HRESULT (WINAPI *Activate)(void *);
};
struct test_window_iface { const struct test_window_vtbl *lpVtbl; };

struct test_fe_vtbl
{
    void *pad0_15[16];
    HRESULT (WINAPI *put_Width)(void *, double);
    void *pad17;
    HRESULT (WINAPI *put_Height)(void *, double);
    void *pad19_27[9];
    HRESULT (WINAPI *put_HorizontalAlignment)(void *, int);
    void *pad29;
    HRESULT (WINAPI *put_VerticalAlignment)(void *, int);
    void *pad31;
    HRESULT (WINAPI *put_Margin)(void *, struct test_thickness *);
    void *pad33;
    HRESULT (WINAPI *put_Name)(void *, HSTRING);
    void *pad35;
    HRESULT (WINAPI *get_DataContext)(void *, void **);
    HRESULT (WINAPI *put_DataContext)(void *, void *);
    void *pad38_51[14];
    HRESULT (WINAPI *SetBinding)(void *, void *, void *);
};
struct test_fe_iface { const struct test_fe_vtbl *lpVtbl; };

struct test_panel_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *get_Children)(void *, void **);
};
struct test_panel_iface { const struct test_panel_vtbl *lpVtbl; };

struct test_vec_vtbl
{
    void *pad0_12[13];
    HRESULT (WINAPI *Append)(void *, void *);
};
struct test_vec_iface { const struct test_vec_vtbl *lpVtbl; };

struct test_ui_vtbl
{
    void *pad0_19[20];
    HRESULT (WINAPI *put_IsHitTestVisible)(void *, boolean);
    void *pad21_56[36];
    HRESULT (WINAPI *add_PointerPressed)(void *, void *, EventRegistrationToken *);
    HRESULT (WINAPI *remove_PointerPressed)(void *, EventRegistrationToken);
    void *pad59_72[14];
    HRESULT (WINAPI *add_Tapped)(void *, void *, EventRegistrationToken *);
    HRESULT (WINAPI *remove_Tapped)(void *, EventRegistrationToken);
};
struct test_ui_iface { const struct test_ui_vtbl *lpVtbl; };

struct test_tb_vtbl
{
    void *pad0_25[26];
    HRESULT (WINAPI *get_Text)(void *, HSTRING *);
};
struct test_tb_iface { const struct test_tb_vtbl *lpVtbl; };

struct test_dp_statics_vtbl
{
    void *pad0_6[7];
    HRESULT (WINAPI *Register)(void *, HSTRING, void *, void *, void *, IUnknown **);
};
struct test_dp_statics_iface { const struct test_dp_statics_vtbl *lpVtbl; };

struct test_do_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *GetValue)(void *, void *, IInspectable **);
    HRESULT (WINAPI *SetValue)(void *, void *, IInspectable *);
};
struct test_do_iface { const struct test_do_vtbl *lpVtbl; };

struct test_xr_statics_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *Load)(void *, HSTRING, IInspectable **);
};
struct test_xr_statics_iface { const struct test_xr_statics_vtbl *lpVtbl; };

static void test_Application(void)
{
    static const WCHAR *class_name = L"Windows.UI.Xaml.Application";
    IActivationFactory *factory = NULL;
    HSTRING str;
    HRESULT hr;

    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    ok( hr == S_OK, "WindowsCreateString failed, hr %#lx\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory failed, hr %#lx\n", hr );

    if (SUCCEEDED(hr))
    {
        check_interface( factory, &IID_IUnknown, FALSE );
        check_interface( factory, &IID_IInspectable, FALSE );
        check_interface( factory, &IID_IActivationFactory, FALSE );
        IActivationFactory_Release( factory );
    }
}

/* ---- view lifecycle invariants (WP1.11) ----
 *
 * The Application factory answers IFrameworkViewSource with the view source whose CreateView makes
 * the framework view CoreApplication::Run drives (real XAML answers this QI E_NOINTERFACE, so the
 * checks are the broken-on-Windows case). A minimal CoreWindow stand-in is enough: the view stores
 * the pointer and keeps a reference, nothing else calls into it.
 *
 * The strict refusals are opt-in on the builtin (WINE_XAML_STRICT_LIFECYCLE, live bisect: the
 * unpackaged WinUI3 client activates and pumps across threads, and refusing that pattern
 * regressed it; the builtin defaults to the pre-WP1.11 permissive accept). The builtin latches the
 * environment on first use, so a single test process runs in exactly one mode and the assertions
 * below match the mode of the current environment: with WINE_XAML_STRICT_LIFECYCLE set they assert
 * the strict refusals, unset they assert the permissive accepts. Run the suite both ways to cover
 * both shapes; SetEnvironmentVariableA inside the test cannot flip a latched mode mid-process, so
 * the mode is chosen by the environment of the test run, not by the test.
 */
static BOOL strict_mode( void )
{
    static int cached = -1;

    if (cached == -1)
    {
        const char *v = getenv( "WINE_XAML_STRICT_LIFECYCLE" );
        cached = v && strcmp( v, "0" ) != 0;
    }
    return cached;
}

static const GUID IID_IWindowNative = {0xeecdbf0e, 0xbae9, 0x4cb6, {0xa6, 0x8e, 0x95, 0x98, 0xe1, 0xcb, 0x57, 0xbb}};
static const GUID IID_ICoreWindowInterop = {0x45d64a29, 0xa63e, 0x4cb6, {0xb4, 0x98, 0x57, 0x81, 0xd2, 0x98, 0xcb, 0x4f}};

typedef struct ICoreWindowInterop ICoreWindowInterop;
typedef struct ICoreWindowInteropVtbl
{
    HRESULT (WINAPI *QueryInterface)( ICoreWindowInterop *This, REFIID riid, void **out );
    ULONG (WINAPI *AddRef)( ICoreWindowInterop *This );
    ULONG (WINAPI *Release)( ICoreWindowInterop *This );
    HRESULT (WINAPI *GetWindowHandle)( ICoreWindowInterop *This, HWND *hwnd );
    HRESULT (WINAPI *SetMessageHandled)( ICoreWindowInterop *This, boolean value );
} ICoreWindowInteropVtbl;
struct ICoreWindowInterop { const ICoreWindowInteropVtbl *lpVtbl; };

typedef struct IWindowNative IWindowNative;
typedef struct IWindowNativeVtbl
{
    HRESULT (WINAPI *QueryInterface)( IWindowNative *This, REFIID riid, void **out );
    ULONG (WINAPI *AddRef)( IWindowNative *This );
    ULONG (WINAPI *Release)( IWindowNative *This );
    HRESULT (WINAPI *GetWindowHandle)( IWindowNative *This, HWND *hwnd );
} IWindowNativeVtbl;
struct IWindowNative { const IWindowNativeVtbl *lpVtbl; };

struct fake_window
{
    ICoreWindow ICoreWindow_iface;
    LONG ref;
    HWND hwnd;
};

struct fake_window_interop
{
    ICoreWindowInterop ICoreWindowInterop_iface;
    struct fake_window *window;
};

static struct fake_window_interop fake_interop;

static inline struct fake_window *impl_from_fake( ICoreWindow *iface )
{
    return CONTAINING_RECORD( iface, struct fake_window, ICoreWindow_iface );
}

static HRESULT WINAPI fake_interop_QueryInterface( ICoreWindowInterop *iface, REFIID iid, void **out )
{
    struct fake_window_interop *interop = CONTAINING_RECORD( iface, struct fake_window_interop, ICoreWindowInterop_iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) || IsEqualGUID( iid, &IID_ICoreWindowInterop ))
    {
        *out = iface;
        InterlockedIncrement( &interop->window->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI fake_interop_AddRef( ICoreWindowInterop *iface )
{
    struct fake_window_interop *interop = CONTAINING_RECORD( iface, struct fake_window_interop, ICoreWindowInterop_iface );
    return InterlockedIncrement( &interop->window->ref );
}
static ULONG WINAPI fake_interop_Release( ICoreWindowInterop *iface )
{
    struct fake_window_interop *interop = CONTAINING_RECORD( iface, struct fake_window_interop, ICoreWindowInterop_iface );
    return InterlockedDecrement( &interop->window->ref );
}
static HRESULT WINAPI fake_interop_GetWindowHandle( ICoreWindowInterop *iface, HWND *hwnd )
{
    struct fake_window_interop *interop = CONTAINING_RECORD( iface, struct fake_window_interop, ICoreWindowInterop_iface );
    if (!hwnd) return E_POINTER;
    *hwnd = interop->window->hwnd;
    return S_OK;
}
static HRESULT WINAPI fake_interop_SetMessageHandled( ICoreWindowInterop *iface, boolean value ) { return S_OK; }
static const ICoreWindowInteropVtbl fake_interop_vtbl =
{
    fake_interop_QueryInterface, fake_interop_AddRef, fake_interop_Release,
    fake_interop_GetWindowHandle, fake_interop_SetMessageHandled,
};

static HRESULT WINAPI fake_QueryInterface( ICoreWindow *iface, REFIID iid, void **out )
{
    struct fake_window *window = impl_from_fake( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) || IsEqualGUID( iid, &IID_ICoreWindow ))
    {
        *out = iface;
        InterlockedIncrement( &window->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ICoreWindowInterop ))
    {
        *out = &fake_interop.ICoreWindowInterop_iface;
        InterlockedIncrement( &window->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI fake_AddRef( ICoreWindow *iface )
{
    return InterlockedIncrement( &impl_from_fake( iface )->ref );
}
static ULONG WINAPI fake_Release( ICoreWindow *iface )
{
    return InterlockedDecrement( &impl_from_fake( iface )->ref );
}

static const ICoreWindowVtbl fake_window_vtbl =
{
    fake_QueryInterface,
    fake_AddRef,
    fake_Release,
};

static void fake_window_init( struct fake_window *w )
{
    w->ICoreWindow_iface.lpVtbl = &fake_window_vtbl;
    w->ref = 1;
    w->hwnd = (HWND)0x1234;
    fake_interop.ICoreWindowInterop_iface.lpVtbl = &fake_interop_vtbl;
    fake_interop.window = w;
}

static IFrameworkViewSource *get_view_source( void )
{
    static const WCHAR *class_name = L"Windows.UI.Xaml.Application";
    IActivationFactory *factory = NULL;
    IFrameworkViewSource *source = NULL;
    HSTRING str;
    HRESULT hr;

    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    if (FAILED( hr )) return NULL;

    hr = IActivationFactory_QueryInterface( factory, &IID_IFrameworkViewSource, (void **)&source );
    IActivationFactory_Release( factory );
    ok( hr == S_OK || broken( hr == E_NOINTERFACE ), "QI IFrameworkViewSource got hr %#lx.\n", hr );
    return source;
}

static IFrameworkView *create_view( IFrameworkViewSource *source )
{
    IFrameworkView *view = NULL;
    HRESULT hr = IFrameworkViewSource_CreateView( source, &view );
    ok( hr == S_OK, "CreateView got hr %#lx.\n", hr );
    return view;
}

static void test_View_SetWindow( IFrameworkViewSource *source )
{
    struct fake_window w1, w2;
    IFrameworkView *view;
    HRESULT hr;

    winetest_push_context( "SetWindow" );

    fake_window_init( &w1 );
    fake_window_init( &w2 );

    view = create_view( source );
    if (!view) goto done;

    hr = IFrameworkView_Initialize( view, NULL );
    ok( hr == S_OK, "Initialize got hr %#lx.\n", hr );

    hr = IFrameworkView_SetWindow( view, &w1.ICoreWindow_iface );
    ok( hr == S_OK, "SetWindow(w1) got hr %#lx, expected S_OK.\n", hr );

    hr = IFrameworkView_SetWindow( view, &w1.ICoreWindow_iface );
    ok( hr == S_OK, "SetWindow(w1) again got hr %#lx, expected S_OK.\n", hr );

    hr = IFrameworkView_SetWindow( view, &w2.ICoreWindow_iface );
    if (strict_mode())
        ok( hr == E_UNEXPECTED, "SetWindow(w2) got hr %#lx, expected E_UNEXPECTED.\n", hr );
    else
        ok( hr == S_OK, "SetWindow(w2) got hr %#lx, expected S_OK (strict=off, second window accepted).\n", hr );

    IFrameworkView_Release( view );
done:
    winetest_pop_context();
}

static void test_View_Load( IFrameworkViewSource *source )
{
    struct fake_window w1;
    IFrameworkView *view;
    HRESULT hr;

    winetest_push_context( "Load" );

    fake_window_init( &w1 );

    view = create_view( source );
    if (!view) goto done;

    hr = IFrameworkView_Initialize( view, NULL );
    ok( hr == S_OK, "Initialize got hr %#lx.\n", hr );

    hr = IFrameworkView_Load( view, NULL );
    if (strict_mode())
        ok( hr == E_UNEXPECTED, "Load before SetWindow got hr %#lx, expected E_UNEXPECTED.\n", hr );
    else
        ok( hr == S_OK, "Load before SetWindow got hr %#lx, expected S_OK (strict=off, accepted).\n", hr );

    hr = IFrameworkView_SetWindow( view, &w1.ICoreWindow_iface );
    ok( hr == S_OK, "SetWindow got hr %#lx.\n", hr );

    hr = IFrameworkView_Load( view, NULL );
    ok( hr == S_OK, "Load after SetWindow got hr %#lx, expected S_OK.\n", hr );

    hr = IFrameworkView_Load( view, NULL );
    ok( hr == S_OK, "Load twice got hr %#lx, expected S_OK.\n", hr );

    IFrameworkView_Release( view );
done:
    winetest_pop_context();
}

static HANDLE foreign_thread;
static HANDLE foreign_event;
static HRESULT foreign_hr;
static IFrameworkView *foreign_view;
static ICoreWindow *foreign_window;

static DWORD WINAPI set_window_thread( LPVOID param )
{
    foreign_hr = IFrameworkView_SetWindow( foreign_view, foreign_window );
    SetEvent( foreign_event );
    return 0;
}

static void test_View_SetWindow_foreign_thread( IFrameworkViewSource *source )
{
    struct fake_window w1;
    IFrameworkView *view;
    DWORD tid;
    HRESULT hr;

    winetest_push_context( "SetWindow foreign thread" );

    fake_window_init( &w1 );

    view = create_view( source );
    if (!view) goto done;

    hr = IFrameworkView_Initialize( view, NULL );
    ok( hr == S_OK, "Initialize got hr %#lx.\n", hr );

    foreign_view = view;
    foreign_window = &w1.ICoreWindow_iface;
    foreign_hr = 0xdeadbeef;
    foreign_event = CreateEventW( NULL, TRUE, FALSE, NULL );

    foreign_thread = CreateThread( NULL, 0, set_window_thread, NULL, 0, &tid );
    ok( foreign_thread != NULL, "CreateThread failed, error %lu.\n", GetLastError() );
    if (foreign_thread)
    {
        WaitForSingleObject( foreign_event, 5000 );
        if (strict_mode())
            ok( foreign_hr == RPC_E_WRONG_THREAD,
                "SetWindow from foreign thread got hr %#lx, expected RPC_E_WRONG_THREAD.\n", foreign_hr );
        else
            ok( foreign_hr == S_OK,
                "SetWindow from foreign thread got hr %#lx, expected S_OK (strict=off, accepted).\n", foreign_hr );
        CloseHandle( foreign_thread );
    }
    CloseHandle( foreign_event );

    /* the owner thread may still set its window: strict, the foreign call changed nothing;
     * permissive, the foreign call took the same window, so this is the idempotent path */
    hr = IFrameworkView_SetWindow( view, &w1.ICoreWindow_iface );
    ok( hr == S_OK, "owner SetWindow after foreign attempt got hr %#lx, expected S_OK.\n", hr );

    IFrameworkView_Release( view );
done:
    winetest_pop_context();
}

static void test_View_exiting( IFrameworkViewSource *source )
{
    struct fake_window w1;
    IFrameworkView *view;
    HRESULT hr;

    winetest_push_context( "exiting view" );

    fake_window_init( &w1 );

    view = create_view( source );
    if (!view) goto done;

    hr = IFrameworkView_Initialize( view, NULL );
    ok( hr == S_OK, "Initialize got hr %#lx.\n", hr );
    hr = IFrameworkView_SetWindow( view, &w1.ICoreWindow_iface );
    ok( hr == S_OK, "SetWindow got hr %#lx.\n", hr );
    hr = IFrameworkView_Uninitialize( view );
    ok( hr == S_OK, "Uninitialize got hr %#lx.\n", hr );

    hr = IFrameworkView_SetWindow( view, &w1.ICoreWindow_iface );
    if (strict_mode())
        ok( hr == E_APPLICATION_VIEW_EXITING,
            "SetWindow after Uninitialize got hr %#lx, expected E_APPLICATION_VIEW_EXITING.\n", hr );
    else
        ok( hr == S_OK,
            "SetWindow after Uninitialize got hr %#lx, expected S_OK (strict=off, accepted).\n", hr );

    hr = IFrameworkView_Load( view, NULL );
    if (strict_mode())
        ok( hr == E_APPLICATION_VIEW_EXITING,
            "Load after Uninitialize got hr %#lx, expected E_APPLICATION_VIEW_EXITING.\n", hr );
    else
        ok( hr == S_OK,
            "Load after Uninitialize got hr %#lx, expected S_OK (strict=off, accepted).\n", hr );

    IFrameworkView_Release( view );
done:
    winetest_pop_context();
}

static void test_WindowNative( void )
{
    static const WCHAR class_name[] = L"Microsoft.UI.Xaml.Window";
    IFrameworkViewSource *source = get_view_source();
    IFrameworkView *view;
    struct fake_window window;
    IInspectable *xaml_window = NULL;
    IWindowNative *window_native = NULL;
    HSTRING class_id;
    HWND hwnd = NULL;
    HRESULT hr;

    if (!source) return;
    fake_window_init( &window );
    view = create_view( source );
    if (!view) goto done;
    hr = IFrameworkView_Initialize( view, NULL );
    ok( hr == S_OK, "Initialize got hr %#lx.\n", hr );
    hr = IFrameworkView_SetWindow( view, &window.ICoreWindow_iface );
    ok( hr == S_OK, "SetWindow got hr %#lx.\n", hr );

    hr = WindowsCreateString( class_name, wcslen( class_name ), &class_id );
    ok( hr == S_OK, "WindowsCreateString got hr %#lx.\n", hr );
    if (SUCCEEDED(hr))
    {
        hr = RoActivateInstance( class_id, &xaml_window );
        WindowsDeleteString( class_id );
        ok( hr == S_OK, "RoActivateInstance got hr %#lx.\n", hr );
    }
    if (SUCCEEDED(hr) && xaml_window)
    {
        hr = IInspectable_QueryInterface( xaml_window, &IID_IWindowNative, (void **)&window_native );
        ok( hr == S_OK, "QI IWindowNative got hr %#lx.\n", hr );
        if (SUCCEEDED(hr))
        {
            hr = window_native->lpVtbl->GetWindowHandle( window_native, &hwnd );
            ok( hr == S_OK, "GetWindowHandle got hr %#lx.\n", hr );
            ok( hwnd == window.hwnd, "got hwnd %p, expected %p.\n", hwnd, window.hwnd );
            window_native->lpVtbl->Release( window_native );
        }
        IInspectable_Release( xaml_window );
    }
    IFrameworkView_Release( view );
done:
    IFrameworkViewSource_Release( source );
}

static void test_View_lifecycle( void )
{
    IFrameworkViewSource *source = get_view_source();

    test_WindowNative();

    if (!source)
    {
        win_skip( "no IFrameworkViewSource seam on the Application factory.\n" );
        return;
    }

    test_View_SetWindow( source );
    test_View_Load( source );
    test_View_SetWindow_foreign_thread( source );
    test_View_exiting( source );

    IFrameworkViewSource_Release( source );
}

static void test_SwapChainPanel(void)
{
    static const WCHAR *class_name = L"Windows.UI.Xaml.Controls.SwapChainPanel";
    IActivationFactory *factory = NULL;
    IUnknown *native_panel = NULL;
    HSTRING str;
    HRESULT hr;

    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    ok( hr == S_OK, "WindowsCreateString failed, hr %#lx\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory failed, hr %#lx\n", hr );

    if (SUCCEEDED(hr))
    {
        check_interface( factory, &IID_IUnknown, FALSE );
        check_interface( factory, &IID_IInspectable, FALSE );
        check_interface( factory, &IID_IActivationFactory, FALSE );

        hr = IActivationFactory_QueryInterface( factory, &IID_ISwapChainPanelNative, (void **)&native_panel );
        ok( hr == S_OK, "QueryInterface ISwapChainPanelNative failed, hr %#lx\n", hr );
        if (SUCCEEDED(hr))
            IUnknown_Release( native_panel );

        IActivationFactory_Release( factory );
    }
}

/* ---- Generic Pointer Bridge tests (CoreWindow + XAML element hit-test/bubbling) ---- */
static const GUID IID_IWindowStatics_test = {0x93bbe361, 0xbe5a, 0x4ee3, {0xb4, 0xa3, 0x95, 0x11, 0x8d, 0xc9, 0x7a, 0x89}};
static const GUID IID_IWindow_test        = {0x3276167d, 0xc9f6, 0x462d, {0x9d, 0xe2, 0xae, 0x4c, 0x1f, 0xd8, 0xc2, 0xe5}};
static const GUID IID_IUIElement_test     = {0x676d0be9, 0xb65c, 0x41c6, {0xba, 0x40, 0x58, 0xcf, 0x87, 0xf2, 0x01, 0xc1}};
static const GUID IID_IFrameworkElement_test = {0xa391d09b, 0x4a99, 0x4b7c, {0x9d, 0x8d, 0x6f, 0xa5, 0xd0, 0x1f, 0x6f, 0xbf}};
static const GUID IID_IPanel_test         = {0xa50a4bbd, 0x8361, 0x469c, {0x90, 0xda, 0xe9, 0xa4, 0x0c, 0x74, 0x74, 0xdf}};
static const GUID IID_IPointerRoutedEventArgs_test = {0xda628f0a, 0x9752, 0x49e2, {0xbd, 0xe2, 0x49, 0xec, 0xca, 0xb9, 0x19, 0x4d}};

struct test_thickness { double Left, Top, Right, Bottom; };

struct cw_ptr_test_state
{
    int pressed_cnt;
    int moved_cnt;
    int released_cnt;
    int wheel_cnt;
    float press_x, press_y;
    UINT32 press_ptr_id;
    boolean press_left;
    PointerUpdateKind press_kind;
    FLOAT press_pressure;
    Rect press_contact;
    BOOL saw_move_55_75;
    PointerUpdateKind rel_kind;
    INT32 last_wheel;
};

struct cw_ptr_handler
{
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs iface;
    LONG ref;
    int kind; /* 0=pressed, 1=moved, 2=released, 3=wheel */
    struct cw_ptr_test_state *st;
};

static HRESULT WINAPI cw_ptr_handler_QI(
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *iface,
    REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID___FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs ))
    {
        *out = iface;
        ((struct cw_ptr_handler *)iface)->ref++;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI cw_ptr_handler_AddRef(
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *iface )
{
    return InterlockedIncrement( &((struct cw_ptr_handler *)iface)->ref );
}
static ULONG WINAPI cw_ptr_handler_Release(
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *iface )
{
    return InterlockedDecrement( &((struct cw_ptr_handler *)iface)->ref );
}
static HRESULT WINAPI cw_ptr_handler_Invoke(
    __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgs *iface,
    ICoreWindow *sender, __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *args )
{
    struct cw_ptr_handler *h = (struct cw_ptr_handler *)iface;
    IPointerPoint *pt = NULL;
    IPointerPointProperties *props = NULL;
    Point pos = {0};
    HRESULT hr;

    if (h->kind == 0) h->st->pressed_cnt++;
    else if (h->kind == 1) h->st->moved_cnt++;
    else if (h->kind == 2) h->st->released_cnt++;
    else if (h->kind == 3) h->st->wheel_cnt++;

    if (args && SUCCEEDED( hr = __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs_get_CurrentPoint( args, &pt )) && pt)
    {
        IPointerPoint_get_Position( pt, &pos );
        if (h->kind == 0)
        {
            h->st->press_x = pos.X;
            h->st->press_y = pos.Y;
            IPointerPoint_get_pointer_id( pt, &h->st->press_ptr_id );
        }
        else if (h->kind == 1 && pos.X == 55.0f && pos.Y == 75.0f)
        {
            h->st->saw_move_55_75 = TRUE;
        }
        if (SUCCEEDED( IPointerPoint_get_Properties( pt, &props ) ) && props)
        {
            if (h->kind == 0)
            {
                IPointerPointProperties_get_IsLeftButtonPressed( props, &h->st->press_left );
                IPointerPointProperties_get_PointerUpdateKind( props, &h->st->press_kind );
                IPointerPointProperties_get_Pressure( props, &h->st->press_pressure );
                IPointerPointProperties_get_ContactRect( props, &h->st->press_contact );
            }
            else if (h->kind == 2)
            {
                IPointerPointProperties_get_PointerUpdateKind( props, &h->st->rel_kind );
            }
            else if (h->kind == 3)
            {
                IPointerPointProperties_get_MouseWheelDelta( props, &h->st->last_wheel );
            }
            IPointerPointProperties_Release( props );
        }
        IPointerPoint_Release( pt );
    }
    return S_OK;
}
static const __FITypedEventHandler_2_Windows__CUI__CCore__CCoreWindow_Windows__CUI__CCore__CPointerEventArgsVtbl cw_ptr_handler_vtbl =
{
    cw_ptr_handler_QI,
    cw_ptr_handler_AddRef,
    cw_ptr_handler_Release,
    cw_ptr_handler_Invoke,
};

struct elem_ptr_handler
{
    const void **lpVtbl;
    LONG ref;
    int fired_cnt;
    float last_abs_x, last_abs_y;
    float last_rel_x, last_rel_y;
    void *rel_elem;
    boolean set_handled;
};

static HRESULT WINAPI elem_ptr_QI( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAgileObject ))
    {
        *out = iface;
        InterlockedIncrement( &((struct elem_ptr_handler *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI elem_ptr_AddRef( void *iface ) { return InterlockedIncrement( &((struct elem_ptr_handler *)iface)->ref ); }
static ULONG WINAPI elem_ptr_Release( void *iface ) { return InterlockedDecrement( &((struct elem_ptr_handler *)iface)->ref ); }
static HRESULT WINAPI elem_ptr_Invoke( void *iface, IInspectable *sender, void *args )
{
    struct elem_ptr_handler *h = iface;
    void *pargs = NULL;
    h->fired_cnt++;
    if (args && SUCCEEDED( IUnknown_QueryInterface( (IUnknown *)args, &IID_IPointerRoutedEventArgs_test, &pargs ) ) && pargs)
    {
        const struct test_ptr_args_iface *pa = (const struct test_ptr_args_iface *)pargs;
        IPointerPoint *pt = NULL;
        if (pa->lpVtbl->GetCurrentPoint && SUCCEEDED( pa->lpVtbl->GetCurrentPoint( pargs, NULL, &pt ) ) && pt)
        {
            Point pos = {0};
            IPointerPoint_get_Position( pt, &pos );
            h->last_abs_x = pos.X;
            h->last_abs_y = pos.Y;
            IPointerPoint_Release( pt );
        }
        if (h->rel_elem && pa->lpVtbl->GetCurrentPoint && SUCCEEDED( pa->lpVtbl->GetCurrentPoint( pargs, h->rel_elem, &pt ) ) && pt)
        {
            Point pos = {0};
            IPointerPoint_get_Position( pt, &pos );
            h->last_rel_x = pos.X;
            h->last_rel_y = pos.Y;
            IPointerPoint_Release( pt );
        }
        if (h->set_handled && pa->lpVtbl->put_Handled)
            pa->lpVtbl->put_Handled( pargs, TRUE );
        IUnknown_Release( (IUnknown *)pargs );
    }
    return S_OK;
}
static const void *elem_ptr_vtbl[] = { elem_ptr_QI, elem_ptr_AddRef, elem_ptr_Release, elem_ptr_Invoke };

static BOOL (WINAPI *pPeekMessageW)(MSG *, HWND, UINT, UINT, UINT);
static BOOL (WINAPI *pTranslateMessage)(const MSG *);
static LRESULT (WINAPI *pDispatchMessageW)(const MSG *);
static BOOL (WINAPI *pIsWindow)(HWND);
static BOOL (WINAPI *pPostMessageW)(HWND, UINT, WPARAM, LPARAM);
static BOOL (WINAPI *pClientToScreen)(HWND, POINT *);

static void init_user32_procs( void )
{
    HMODULE u32 = GetModuleHandleA( "user32.dll" );
    if (!u32) u32 = LoadLibraryA( "user32.dll" );
    pPeekMessageW = (void *)GetProcAddress( u32, "PeekMessageW" );
    pTranslateMessage = (void *)GetProcAddress( u32, "TranslateMessage" );
    pDispatchMessageW = (void *)GetProcAddress( u32, "DispatchMessageW" );
    pIsWindow = (void *)GetProcAddress( u32, "IsWindow" );
    pPostMessageW = (void *)GetProcAddress( u32, "PostMessageW" );
    pClientToScreen = (void *)GetProcAddress( u32, "ClientToScreen" );
}

static void pump_messages( HWND hwnd )
{
    MSG msg;
    DWORD start = GetTickCount();
    while (GetTickCount() - start < 50)
    {
        while (pPeekMessageW( &msg, NULL, 0, 0, PM_REMOVE ))
        {
            pTranslateMessage( &msg );
            pDispatchMessageW( &msg );
        }
        Sleep( 2 );
    }
}

static void test_PointerBridge( void )
{
    IActivationFactory *win_af = NULL, *grid_af = NULL, *sp_af = NULL;
    IInspectable *win_statics = NULL, *win = NULL;
    IInspectable *parent_obj = NULL, *child_obj = NULL;
    void *parent_ui = NULL, *child_ui = NULL, *parent_fe = NULL, *child_fe = NULL;
    void *parent_panel = NULL, *children_vec = NULL;
    ICoreWindow *cw = NULL;
    ICoreWindowInterop *interop = NULL;
    HWND hwnd = NULL;
    HSTRING str;
    HRESULT hr;
    struct cw_ptr_test_state cw_st = {0};
    struct cw_ptr_handler h_press = { { &cw_ptr_handler_vtbl }, 1, 0, &cw_st };
    struct cw_ptr_handler h_move  = { { &cw_ptr_handler_vtbl }, 1, 1, &cw_st };
    struct cw_ptr_handler h_rel   = { { &cw_ptr_handler_vtbl }, 1, 2, &cw_st };
    struct cw_ptr_handler h_wheel = { { &cw_ptr_handler_vtbl }, 1, 3, &cw_st };
    struct elem_ptr_handler h_child = { elem_ptr_vtbl, 1 };
    struct elem_ptr_handler h_parent = { elem_ptr_vtbl, 1 };
    EventRegistrationToken tok_press = {0}, tok_move = {0}, tok_rel = {0}, tok_wheel = {0};
    EventRegistrationToken tok_child = {0}, tok_parent = {0};
    struct test_thickness margin = { 20.0, 20.0, 0.0, 0.0 };

    init_user32_procs();

    WindowsCreateString( L"Windows.UI.Xaml.Window", 22, &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&win_af );
    WindowsDeleteString( str );
    ok( hr == S_OK, "Window factory hr %#lx\n", hr );
    if (FAILED(hr)) return;

    hr = IActivationFactory_QueryInterface( win_af, &IID_IWindowStatics_test, (void **)&win_statics );
    IActivationFactory_Release( win_af );
    ok( hr == S_OK, "QI IWindowStatics hr %#lx\n", hr );
    if (FAILED(hr)) return;

    hr = ((const struct test_window_statics_iface *)win_statics)->lpVtbl->get_Current( win_statics, (void **)&win );
    IInspectable_Release( win_statics );
    ok( hr == S_OK && win != NULL, "get_Current hr %#lx\n", hr );
    if (FAILED(hr) || !win) return;
    check_interface( win, &IID_IWindow_test, FALSE );

    /* Activate creates/attaches the CoreWindow HWND and subclasses it */
    hr = ((const struct test_window_iface *)win)->lpVtbl->Activate( win );
    ok( hr == S_OK, "Window.Activate hr %#lx\n", hr );

    hr = ((const struct test_window_iface *)win)->lpVtbl->get_CoreWindow( win, &cw );
    ok( hr == S_OK && cw != NULL, "Window.get_CoreWindow hr %#lx\n", hr );
    if (!cw) { IInspectable_Release( win ); return; }

    hr = ICoreWindow_QueryInterface( cw, &IID_ICoreWindowInterop, (void **)&interop );
    ok( hr == S_OK && interop != NULL, "QI ICoreWindowInterop hr %#lx\n", hr );
    if (SUCCEEDED(hr) && interop)
    {
        hr = interop->lpVtbl->GetWindowHandle( interop, &hwnd );
        ok( hr == S_OK && pIsWindow( hwnd ), "GetWindowHandle hr %#lx hwnd %p\n", hr, hwnd );
        interop->lpVtbl->Release( interop );
    }
    if (!pIsWindow( hwnd )) { ICoreWindow_Release( cw ); IInspectable_Release( win ); return; }

    /* 1. CoreWindow pointer event registry + WM_* bridge */
    hr = ICoreWindow_add_PointerPressed( cw, &h_press.iface, &tok_press );
    ok( hr == S_OK && tok_press.value != 0, "add_PointerPressed hr %#lx tok %I64d\n", hr, tok_press.value );
    hr = ICoreWindow_add_PointerMoved( cw, &h_move.iface, &tok_move );
    ok( hr == S_OK && tok_move.value != 0, "add_PointerMoved hr %#lx\n", hr );
    hr = ICoreWindow_add_PointerReleased( cw, &h_rel.iface, &tok_rel );
    ok( hr == S_OK && tok_rel.value != 0, "add_PointerReleased hr %#lx\n", hr );
    hr = ICoreWindow_add_PointerWheelChanged( cw, &h_wheel.iface, &tok_wheel );
    ok( hr == S_OK && tok_wheel.value != 0, "add_PointerWheelChanged hr %#lx\n", hr );

    pPostMessageW( hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM( 45, 65 ) );
    pump_messages( hwnd );
    ok( cw_st.pressed_cnt == 1, "expected 1 PointerPressed, got %d\n", cw_st.pressed_cnt );
    ok( cw_st.press_x == 45.0f && cw_st.press_y == 65.0f, "got coords (%.1f, %.1f)\n", cw_st.press_x, cw_st.press_y );
    ok( cw_st.press_ptr_id == 1, "expected PointerId 1, got %u\n", cw_st.press_ptr_id );
    ok( cw_st.press_left == TRUE, "expected IsLeftButtonPressed TRUE\n" );
    ok( cw_st.press_kind == PointerUpdateKind_LeftButtonPressed, "got update kind %d\n", cw_st.press_kind );
    ok( cw_st.press_pressure == 0.5f, "expected pressure 0.5, got %.2f\n", cw_st.press_pressure );
    ok( cw_st.press_contact.Width == 1.0f && cw_st.press_contact.Height == 1.0f,
        "expected 1x1 contact rect, got %.1fx%.1f\n", cw_st.press_contact.Width, cw_st.press_contact.Height );

    pPostMessageW( hwnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM( 55, 75 ) );
    pump_messages( hwnd );
    ok( cw_st.moved_cnt >= 1 && cw_st.saw_move_55_75, "expected PointerMoved at (55,75), cnt=%d saw=%d\n",
        cw_st.moved_cnt, cw_st.saw_move_55_75 );

    pPostMessageW( hwnd, WM_LBUTTONUP, 0, MAKELPARAM( 55, 75 ) );
    pump_messages( hwnd );
    ok( cw_st.released_cnt == 1, "expected 1 PointerReleased, got %d\n", cw_st.released_cnt );
    ok( cw_st.rel_kind == PointerUpdateKind_LeftButtonReleased, "got release kind %d\n", cw_st.rel_kind );

    {
        POINT spt = { 55, 75 };
        pClientToScreen( hwnd, &spt );
        pPostMessageW( hwnd, WM_MOUSEWHEEL, MAKEWPARAM( 0, 120 ), MAKELPARAM( spt.x, spt.y ) );
        pump_messages( hwnd );
        ok( cw_st.wheel_cnt == 1, "expected 1 PointerWheelChanged, got %d\n", cw_st.wheel_cnt );
        ok( cw_st.last_wheel == 120, "expected wheel delta 120, got %d\n", cw_st.last_wheel );
    }

    ICoreWindow_remove_PointerPressed( cw, tok_press );
    ICoreWindow_remove_PointerMoved( cw, tok_move );
    ICoreWindow_remove_PointerReleased( cw, tok_rel );
    ICoreWindow_remove_PointerWheelChanged( cw, tok_wheel );
    pPostMessageW( hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM( 10, 10 ) );
    pPostMessageW( hwnd, WM_LBUTTONUP, 0, MAKELPARAM( 10, 10 ) );
    pump_messages( hwnd );
    ok( cw_st.pressed_cnt == 1, "removed PointerPressed handler still fired (%d)\n", cw_st.pressed_cnt );

    /* 2. Element tree hit-testing & bubbling */
    WindowsCreateString( L"Windows.UI.Xaml.Controls.Grid", 29, &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&grid_af );
    WindowsDeleteString( str );
    ok( hr == S_OK, "Grid factory hr %#lx\n", hr );
    hr = IActivationFactory_ActivateInstance( grid_af, &parent_obj );
    IActivationFactory_Release( grid_af );
    ok( hr == S_OK && parent_obj != NULL, "Grid ActivateInstance hr %#lx\n", hr );

    WindowsCreateString( L"Windows.UI.Xaml.Controls.StackPanel", 35, &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&sp_af );
    WindowsDeleteString( str );
    ok( hr == S_OK, "StackPanel factory hr %#lx\n", hr );
    hr = IActivationFactory_ActivateInstance( sp_af, &child_obj );
    IActivationFactory_Release( sp_af );
    ok( hr == S_OK && child_obj != NULL, "StackPanel ActivateInstance hr %#lx\n", hr );

    IInspectable_QueryInterface( parent_obj, &IID_IFrameworkElement_test, &parent_fe );
    IInspectable_QueryInterface( child_obj, &IID_IFrameworkElement_test, &child_fe );
    ((const struct test_fe_iface *)parent_fe)->lpVtbl->put_Width( parent_fe, 200.0 );
    ((const struct test_fe_iface *)parent_fe)->lpVtbl->put_Height( parent_fe, 200.0 );
    ((const struct test_fe_iface *)parent_fe)->lpVtbl->put_HorizontalAlignment( parent_fe, 0 );
    ((const struct test_fe_iface *)parent_fe)->lpVtbl->put_VerticalAlignment( parent_fe, 0 );
    ((const struct test_fe_iface *)child_fe)->lpVtbl->put_Width( child_fe, 80.0 );
    ((const struct test_fe_iface *)child_fe)->lpVtbl->put_Height( child_fe, 80.0 );
    ((const struct test_fe_iface *)child_fe)->lpVtbl->put_HorizontalAlignment( child_fe, 0 );
    ((const struct test_fe_iface *)child_fe)->lpVtbl->put_VerticalAlignment( child_fe, 0 );
    ((const struct test_fe_iface *)child_fe)->lpVtbl->put_Margin( child_fe, &margin );

    IInspectable_QueryInterface( parent_obj, &IID_IPanel_test, &parent_panel );
    ((const struct test_panel_iface *)parent_panel)->lpVtbl->get_Children( parent_panel, &children_vec );
    ((const struct test_vec_iface *)children_vec)->lpVtbl->Append( children_vec, child_obj );

    IInspectable_QueryInterface( parent_obj, &IID_IUIElement_test, &parent_ui );
    IInspectable_QueryInterface( child_obj, &IID_IUIElement_test, &child_ui );
    h_child.rel_elem = child_obj;
    ((const struct test_ui_iface *)child_ui)->lpVtbl->add_PointerPressed( child_ui, &h_child, &tok_child );
    ((const struct test_ui_iface *)parent_ui)->lpVtbl->add_PointerPressed( parent_ui, &h_parent, &tok_parent );

    ((const struct test_window_iface *)win)->lpVtbl->put_Content( win, parent_obj );
    pump_messages( hwnd );

    /* Inside child rect [20,20 .. 100,100]: child fires and bubbles to parent */
    pPostMessageW( hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM( 50, 50 ) );
    pPostMessageW( hwnd, WM_LBUTTONUP, 0, MAKELPARAM( 50, 50 ) );
    pump_messages( hwnd );
    ok( h_child.fired_cnt == 1, "expected child PointerPressed count 1, got %d\n", h_child.fired_cnt );
    ok( h_parent.fired_cnt == 1, "expected parent PointerPressed (bubbled) count 1, got %d\n", h_parent.fired_cnt );
    ok( h_child.last_abs_x == 50.0f && h_child.last_abs_y == 50.0f,
        "child abs coords (%.1f, %.1f)\n", h_child.last_abs_x, h_child.last_abs_y );
    ok( h_child.last_rel_x == 30.0f && h_child.last_rel_y == 30.0f,
        "child rel coords (%.1f, %.1f), expected (30, 30)\n", h_child.last_rel_x, h_child.last_rel_y );

    /* Outside parent rect [0,0 .. 200,200]: neither fires */
    pPostMessageW( hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM( 300, 300 ) );
    pPostMessageW( hwnd, WM_LBUTTONUP, 0, MAKELPARAM( 300, 300 ) );
    pump_messages( hwnd );
    ok( h_child.fired_cnt == 1, "outside click fired child (%d)\n", h_child.fired_cnt );
    ok( h_parent.fired_cnt == 1, "outside click fired parent (%d)\n", h_parent.fired_cnt );

    /* Handled=TRUE on child stops bubbling to parent */
    h_child.set_handled = TRUE;
    pPostMessageW( hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM( 50, 50 ) );
    pPostMessageW( hwnd, WM_LBUTTONUP, 0, MAKELPARAM( 50, 50 ) );
    pump_messages( hwnd );
    ok( h_child.fired_cnt == 2, "expected child count 2, got %d\n", h_child.fired_cnt );
    ok( h_parent.fired_cnt == 1, "expected parent count still 1 when Handled=TRUE, got %d\n", h_parent.fired_cnt );

    ((const struct test_ui_iface *)child_ui)->lpVtbl->remove_PointerPressed( child_ui, tok_child );
    ((const struct test_ui_iface *)parent_ui)->lpVtbl->remove_PointerPressed( parent_ui, tok_parent );
    ((const struct test_window_iface *)win)->lpVtbl->put_Content( win, NULL );
    IUnknown_Release( (IUnknown *)child_ui );
    IUnknown_Release( (IUnknown *)parent_ui );
    IUnknown_Release( (IUnknown *)children_vec );
    IUnknown_Release( (IUnknown *)parent_panel );
    IUnknown_Release( (IUnknown *)child_fe );
    IUnknown_Release( (IUnknown *)parent_fe );
    IInspectable_Release( child_obj );
    IInspectable_Release( parent_obj );
    ICoreWindow_Release( cw );
    IInspectable_Release( win );
}

static const GUID IID_ITextBlock_test =
    { 0xae2d9271, 0x3b4a, 0x45fc, { 0x84, 0x68, 0xf7, 0x94, 0x95, 0x48, 0xf4, 0xd5 } };
static const GUID IID_IPropertyValue_test =
    { 0x4bd682dd, 0x7554, 0x40e9, { 0x9a, 0x9b, 0x82, 0x65, 0x4e, 0xde, 0x7e, 0x62 } };

struct fake_string_pv
{
    const void **vtbl;
    LONG ref;
    const WCHAR *val;
};

static HRESULT WINAPI fake_pv_QI( void *iface, REFIID iid, void **out )
{
    struct fake_string_pv *pv = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IPropertyValue_test ))
    {
        InterlockedIncrement( &pv->ref );
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI fake_pv_AddRef( void *iface )
{
    struct fake_string_pv *pv = iface;
    return InterlockedIncrement( &pv->ref );
}
static ULONG WINAPI fake_pv_Release( void *iface )
{
    struct fake_string_pv *pv = iface;
    return InterlockedDecrement( &pv->ref );
}
static HRESULT WINAPI fake_pv_GetIids( void *iface, ULONG *cnt, IID **iids )
{
    if (cnt) *cnt = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI fake_pv_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.Foundation.IPropertyValue";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}
static HRESULT WINAPI fake_pv_GetTrustLevel( void *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI fake_pv_get_Type( void *iface, int *type )
{
    if (type) *type = 12; /* PropertyType_String */
    return S_OK;
}
static HRESULT WINAPI fake_pv_get_IsNumericScalar( void *iface, boolean *val )
{
    if (val) *val = FALSE;
    return S_OK;
}
static HRESULT WINAPI fake_pv_noop( void *iface ) { return E_NOTIMPL; }
static HRESULT WINAPI fake_pv_GetString( void *iface, HSTRING *out )
{
    struct fake_string_pv *pv = iface;
    const WCHAR *s = pv->val ? pv->val : L"";
    return WindowsCreateString( s, wcslen( s ), out );
}

static const void *fake_pv_vtbl[] =
{
    fake_pv_QI,
    fake_pv_AddRef,
    fake_pv_Release,
    fake_pv_GetIids,
    fake_pv_GetRuntimeClassName,
    fake_pv_GetTrustLevel,
    fake_pv_get_Type,          /* 6 */
    fake_pv_get_IsNumericScalar, /* 7 */
    fake_pv_noop, fake_pv_noop, fake_pv_noop, fake_pv_noop, fake_pv_noop, /* 8..12 */
    fake_pv_noop, fake_pv_noop, fake_pv_noop, fake_pv_noop, fake_pv_noop, /* 13..17 */
    fake_pv_noop,              /* 18: GetBoolean */
    fake_pv_GetString,         /* 19: GetString */
};

static void test_VmDataContextBinding( void )
{
    static const GUID IID_IDependencyPropertyStatics_test =
        { 0x49e5f28f, 0x8259, 0x4d5c, { 0xaa, 0xe0, 0x83, 0xd5, 0x6d, 0xbb, 0x68, 0xd9 } };
    IActivationFactory *tb_af = NULL, *dp_af = NULL, *bind_af = NULL;
    IInspectable *tb_obj = NULL, *bind_obj = NULL;
    void *tb_fe = NULL, *tb_iface = NULL, *dp_statics = NULL, *dc_out = NULL;
    IUnknown *text_dp = NULL;
    HSTRING str = NULL, htxt = NULL;
    struct { HSTRING Name; int Kind; } tname = { NULL, 0 };
    const WCHAR *raw = NULL;
    HRESULT hr;
    struct fake_string_pv pv1 = { fake_pv_vtbl, 1, L"42" };
    struct fake_string_pv pv2 = { fake_pv_vtbl, 1, L"2718" };

    WindowsCreateString( L"Windows.UI.Xaml.Controls.TextBlock", 34, &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&tb_af );
    WindowsDeleteString( str );
    ok( hr == S_OK && tb_af != NULL, "TextBlock factory hr %#lx\n", hr );
    if (FAILED(hr) || !tb_af) return;

    hr = IActivationFactory_ActivateInstance( tb_af, &tb_obj );
    IActivationFactory_Release( tb_af );
    ok( hr == S_OK && tb_obj != NULL, "TextBlock ActivateInstance hr %#lx\n", hr );
    if (FAILED(hr) || !tb_obj) return;

    hr = IInspectable_QueryInterface( tb_obj, &IID_IFrameworkElement_test, &tb_fe );
    ok( hr == S_OK && tb_fe != NULL, "QI IFrameworkElement hr %#lx\n", hr );
    hr = IInspectable_QueryInterface( tb_obj, &IID_ITextBlock_test, &tb_iface );
    ok( hr == S_OK && tb_iface != NULL, "QI ITextBlock hr %#lx\n", hr );

    WindowsCreateString( L"Windows.UI.Xaml.DependencyProperty", 34, &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&dp_af );
    WindowsDeleteString( str );
    ok( hr == S_OK && dp_af != NULL, "DependencyProperty factory hr %#lx\n", hr );
    hr = IActivationFactory_QueryInterface( dp_af, &IID_IDependencyPropertyStatics_test, &dp_statics );
    IActivationFactory_Release( dp_af );
    ok( hr == S_OK && dp_statics != NULL, "QI IDependencyPropertyStatics hr %#lx\n", hr );

    WindowsCreateString( L"String", 6, &tname.Name );
    WindowsCreateString( L"Text", 4, &str );
    hr = ((const struct test_dp_statics_iface *)dp_statics)->lpVtbl->Register(
        dp_statics, str, &tname, &tname, NULL, &text_dp );
    WindowsDeleteString( str );
    WindowsDeleteString( tname.Name );
    ok( hr == S_OK && text_dp != NULL, "Register Text DP hr %#lx\n", hr );

    WindowsCreateString( L"Windows.UI.Xaml.Data.Binding", 28, &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&bind_af );
    WindowsDeleteString( str );
    ok( hr == S_OK && bind_af != NULL, "Binding factory hr %#lx\n", hr );
    hr = IActivationFactory_ActivateInstance( bind_af, &bind_obj );
    IActivationFactory_Release( bind_af );
    ok( hr == S_OK && bind_obj != NULL, "Binding ActivateInstance hr %#lx\n", hr );

    hr = ((const struct test_fe_iface *)tb_fe)->lpVtbl->SetBinding( tb_fe, text_dp, bind_obj );
    ok( hr == S_OK, "SetBinding hr %#lx\n", hr );

    /* 1. Setting DataContext to pv1 applies binding to TextBlock ("42") */
    hr = ((const struct test_fe_iface *)tb_fe)->lpVtbl->put_DataContext( tb_fe, &pv1 );
    ok( hr == S_OK, "put_DataContext(pv1) hr %#lx\n", hr );
    hr = ((const struct test_fe_iface *)tb_fe)->lpVtbl->get_DataContext( tb_fe, &dc_out );
    ok( hr == S_OK && dc_out == &pv1, "expected DataContext == pv1, got %p\n", dc_out );
    if (dc_out) IUnknown_Release( (IUnknown *)dc_out );
    dc_out = NULL;

    hr = ((const struct test_tb_iface *)tb_iface)->lpVtbl->get_Text( tb_iface, &htxt );
    raw = htxt ? WindowsGetStringRawBuffer( htxt, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"42" ), "expected bound TextBlock text '42', got %s\n", wine_dbgstr_w( raw ) );
    if (htxt) { WindowsDeleteString( htxt ); htxt = NULL; }

    /* 2. Switching DataContext to pv2 updates bound text ("2718") and releases pv1 */
    hr = ((const struct test_fe_iface *)tb_fe)->lpVtbl->put_DataContext( tb_fe, &pv2 );
    ok( hr == S_OK, "put_DataContext(pv2) hr %#lx\n", hr );
    ok( pv1.ref == 1, "expected pv1 refcount restored to 1 after switch, got %ld\n", pv1.ref );

    hr = ((const struct test_tb_iface *)tb_iface)->lpVtbl->get_Text( tb_iface, &htxt );
    raw = htxt ? WindowsGetStringRawBuffer( htxt, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"2718" ), "expected bound TextBlock text '2718', got %s\n", wine_dbgstr_w( raw ) );
    if (htxt) { WindowsDeleteString( htxt ); htxt = NULL; }

    /* 3. Clearing DataContext to NULL returns NULL and releases pv2 once element is freed */
    hr = ((const struct test_fe_iface *)tb_fe)->lpVtbl->put_DataContext( tb_fe, NULL );
    ok( hr == S_OK, "put_DataContext(NULL) hr %#lx\n", hr );
    hr = ((const struct test_fe_iface *)tb_fe)->lpVtbl->get_DataContext( tb_fe, &dc_out );
    ok( hr == S_OK && dc_out == NULL, "expected NULL DataContext, got %p\n", dc_out );

    IInspectable_Release( bind_obj );
    IUnknown_Release( text_dp );
    IUnknown_Release( (IUnknown *)dp_statics );
    IUnknown_Release( (IUnknown *)tb_iface );
    IUnknown_Release( (IUnknown *)tb_fe );
    IInspectable_Release( tb_obj );
    ok( pv2.ref == 1, "expected pv2 refcount restored to 1 after teardown, got %ld\n", pv2.ref );
}

static void test_VectorGrowthBeyondOldCaps( void )
{
    static const GUID IID_IDependencyObject_test =
        { 0x5c526665, 0xf60e, 0x4912, { 0xaf, 0x59, 0x5f, 0xe0, 0x68, 0x0f, 0x08, 0x9d } };
    static const GUID IID_IDependencyPropertyStatics_test =
        { 0x49e5f28f, 0x8259, 0x4d5c, { 0xaa, 0xe0, 0x83, 0xd5, 0x6d, 0xbb, 0x68, 0xd9 } };
    IActivationFactory *tb_af = NULL, *dp_af = NULL;
    IInspectable *elem_obj = NULL;
    void *do_iface = NULL, *dp_statics = NULL;
    IUnknown *dps[30] = {0};
    IInspectable *vals[30] = {0};
    HSTRING str = NULL, hname = NULL;
    struct { HSTRING Name; int Kind; } tname = { NULL, 0 };
    HRESULT hr;
    int i;

    WindowsCreateString( L"Windows.UI.Xaml.Controls.TextBlock", 34, &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&tb_af );
    WindowsDeleteString( str );
    ok( hr == S_OK && tb_af != NULL, "TextBlock factory hr %#lx\n", hr );
    if (FAILED(hr) || !tb_af) return;

    hr = IActivationFactory_ActivateInstance( tb_af, &elem_obj );
    IActivationFactory_Release( tb_af );
    ok( hr == S_OK && elem_obj != NULL, "TextBlock ActivateInstance hr %#lx\n", hr );
    if (FAILED(hr) || !elem_obj) return;

    hr = IInspectable_QueryInterface( elem_obj, &IID_IDependencyObject_test, &do_iface );
    ok( hr == S_OK && do_iface != NULL, "QI IDependencyObject hr %#lx\n", hr );

    WindowsCreateString( L"Windows.UI.Xaml.DependencyProperty", 34, &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&dp_af );
    WindowsDeleteString( str );
    ok( hr == S_OK && dp_af != NULL, "DependencyProperty factory hr %#lx\n", hr );
    hr = IActivationFactory_QueryInterface( dp_af, &IID_IDependencyPropertyStatics_test, &dp_statics );
    IActivationFactory_Release( dp_af );
    ok( hr == S_OK && dp_statics != NULL, "QI IDependencyPropertyStatics hr %#lx\n", hr );

    WindowsCreateString( L"Int32", 5, &tname.Name );

    /* Register and SetValue 30 distinct DependencyProperties (exceeding old dp_store[24] cap) */
    for (i = 0; i < 30; i++)
    {
        WCHAR prop_name[32];
        swprintf( prop_name, ARRAY_SIZE(prop_name), L"TestDP_%d", i );
        WindowsCreateString( prop_name, wcslen( prop_name ), &hname );
        /* Slot 7 on IDependencyPropertyStatics: Register(HSTRING, TypeName, TypeName, IPropertyMetadata*, IDependencyProperty**) */
        hr = ((const struct test_dp_statics_iface *)dp_statics)->lpVtbl->Register(
            dp_statics, hname, &tname, &tname, NULL, &dps[i] );
        WindowsDeleteString( hname );
        ok( hr == S_OK && dps[i] != NULL, "Register DP[%d] hr %#lx\n", i, hr );

        /* Use a distinct TextBlock instance as the boxed value for each DP */
        WindowsCreateString( L"Windows.UI.Xaml.Controls.TextBlock", 34, &str );
        hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&tb_af );
        WindowsDeleteString( str );
        if (SUCCEEDED(hr) && tb_af)
        {
            IActivationFactory_ActivateInstance( tb_af, &vals[i] );
            IActivationFactory_Release( tb_af );
        }
        /* Slot 7 on IDependencyObject: SetValue(IDependencyProperty*, IInspectable*) */
        hr = ((const struct test_do_iface *)do_iface)->lpVtbl->SetValue( do_iface, dps[i], vals[i] );
        ok( hr == S_OK, "SetValue DP[%d] hr %#lx\n", i, hr );
    }

    /* Round-trip GetValue for all 30 DependencyProperties */
    for (i = 0; i < 30; i++)
    {
        IInspectable *got = NULL;
        /* Slot 6 on IDependencyObject: GetValue(IDependencyProperty*, IInspectable**) */
        hr = ((const struct test_do_iface *)do_iface)->lpVtbl->GetValue( do_iface, dps[i], &got );
        ok( hr == S_OK && got == vals[i], "GetValue DP[%d] expected %p, got %p (hr %#lx)\n", i, vals[i], got, hr );
        if (got) IInspectable_Release( got );
        if (vals[i]) IInspectable_Release( vals[i] );
        if (dps[i]) IUnknown_Release( dps[i] );
    }

    WindowsDeleteString( tname.Name );
    IUnknown_Release( (IUnknown *)dp_statics );
    IUnknown_Release( (IUnknown *)do_iface );
    IInspectable_Release( elem_obj );
}

static const GUID IID_IXamlReaderStatics_test =
    { 0x9891c6bd, 0x534f, 0x4955, { 0xb8, 0x5a, 0x8a, 0x8d, 0xc0, 0xdc, 0xa6, 0x02 } };

static void test_TruncatedXbfBounds( void )
{
    IActivationFactory *xr_af = NULL;
    void *xr_statics = NULL;
    HSTRING str = NULL;
    HRESULT hr;
    BOOL all_ok = TRUE;
    BYTE blob[160];
    unsigned int tc;

    WindowsCreateString( L"Windows.UI.Xaml.Markup.XamlReader", 33, &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&xr_af );
    WindowsDeleteString( str );
    if (FAILED(hr) || !xr_af)
    {
        ok( FALSE, "XamlReader factory hr %#lx\n", hr );
        return;
    }
    hr = IActivationFactory_QueryInterface( xr_af, &IID_IXamlReaderStatics_test, &xr_statics );
    IActivationFactory_Release( xr_af );
    if (FAILED(hr) || !xr_statics)
    {
        ok( FALSE, "QI IXamlReaderStatics hr %#lx\n", hr );
        return;
    }

    for (tc = 0; tc < 4; tc++)
    {
        IInspectable *root = NULL;
        DWORD meta_sz = 0x44, node_sz = 0x38;
        BYTE *nodes = blob + 12 + meta_sz;

        memset( blob, 0, sizeof(blob) );
        memcpy( blob, "XBF\0", 4 );
        *(DWORD *)(blob + 4) = meta_sz;
        *(DWORD *)(blob + 8) = node_sz;
        /* Minimal valid metadata: offs[0..5] = 0x38, 0 entries at offset 0x38 */
        *(UINT64 *)(blob + 20 + 0 * 8) = 0x38;
        *(UINT64 *)(blob + 20 + 3 * 8) = 0x38;
        *(UINT64 *)(blob + 20 + 4 * 8) = 0x38;
        *(UINT64 *)(blob + 20 + 5 * 8) = 0x38;

        /* 2 substreams: sub 0 = [0, 0x18), sub 1 = [0x18, 0x1c) (size 4) */
        *(DWORD *)(nodes + 0) = 2;
        *(DWORD *)(nodes + 4) = 0;
        *(DWORD *)(nodes + 8) = 0x18;
        *(DWORD *)(nodes + 12) = 0x18;
        *(DWORD *)(nodes + 16) = 0x1c;

        if (tc == 0)
        {
            /* Truncated def_kind=0x0a ResourceDictionary c1..c6 ULEB counts exceeding substream end */
            BYTE *s0 = nodes + 20;
            s0[0] = 0x17; s0[1] = 0x73; s0[2] = 0x81; /* Push ResourceDictionary */
            s0[3] = 0x0f; s0[4] = 0x01; s0[5] = 0x00; s0[6] = 0x00; s0[7] = 0x0a; /* DeferSubstream sub=1 kind=0x0a */
            s0[8] = 0x01; /* c1 = 1 */
            s0[9] = 0x00; s0[10] = 0x00; s0[11] = 0x7f; /* key_sid=0, sub_off=127 (> def_sub_sz 4!) */
            s0[12] = 0xff; s0[13] = 0x7f; /* c2 = 16383 (> remaining substream!) */
        }
        else if (tc == 1)
        {
            /* Truncated def_kind=0x05 VisualStateGroupCollection with state offset exceeding def_sub end */
            BYTE *s0 = nodes + 20;
            s0[0] = 0x17; s0[1] = 0xba; s0[2] = 0x81; /* Push Grid */
            s0[3] = 0x0f; s0[4] = 0x01; s0[5] = 0x00; s0[6] = 0x00; s0[7] = 0x05; /* DeferSubstream sub=1 kind=0x05 */
            s0[8] = 0x02; /* n_states = 2 */
            s0[9] = 0x40; /* st_off = 64 (> def_sub_sz 4!) */
            s0[10] = 0x80; /* truncated ULEB at substream end */
        }
        else if (tc == 2)
        {
            /* Out-of-range def_sub index in DeferSubstream */
            BYTE *s0 = nodes + 20;
            s0[0] = 0x0f; s0[1] = 0x55; s0[2] = 0x00; s0[3] = 0x00; s0[4] = 0x0a;
        }
        else
        {
            /* Substream directory end offset exceeding node_sz */
            *(DWORD *)(nodes + 16) = 0x9999;
        }

        hr = WindowsCreateString( (const WCHAR *)blob, sizeof(blob) / sizeof(WCHAR), &str );
        if (FAILED(hr)) { all_ok = FALSE; break; }
        /* Slot 6 on IXamlReaderStatics: Load(HSTRING, IInspectable**) */
        hr = ((const struct test_xr_statics_iface *)xr_statics)->lpVtbl->Load( xr_statics, str, &root );
        WindowsDeleteString( str );
        if (FAILED(hr) || !root) all_ok = FALSE;
        if (root) IInspectable_Release( root );
    }

    ok( all_ok, "truncated/malformed XBF v2 blobs should be rejected gracefully without crash\n" );
    IUnknown_Release( (IUnknown *)xr_statics );
}

struct test_dummy_handler
{
    const void **lpVtbl;
    LONG ref;
    LONG invoke_cnt;
};

static HRESULT WINAPI test_dh_QI( void *iface, REFIID iid, void **out )
{
    struct test_dummy_handler *h = iface;
    if (!out) return E_POINTER;
    *out = iface;
    InterlockedIncrement( &h->ref );
    return S_OK;
}
static ULONG WINAPI test_dh_AddRef( void *iface )
{
    struct test_dummy_handler *h = iface;
    return InterlockedIncrement( &h->ref );
}
static ULONG WINAPI test_dh_Release( void *iface )
{
    struct test_dummy_handler *h = iface;
    return InterlockedDecrement( &h->ref );
}
static HRESULT WINAPI test_dh_Invoke( void *iface, void *sender, void *args )
{
    struct test_dummy_handler *h = iface;
    InterlockedIncrement( &h->invoke_cnt );
    return S_OK;
}
static const void *test_dh_vtbl[] = { test_dh_QI, test_dh_AddRef, test_dh_Release, test_dh_Invoke };

struct test_wrs_vtbl
{
    HRESULT (WINAPI *QueryInterface)(void *, REFIID, void **);
    ULONG (WINAPI *AddRef)(void *);
    ULONG (WINAPI *Release)(void *);
    HRESULT (WINAPI *GetWeakReference)(void *, void **);
};
struct test_wrs_iface { const struct test_wrs_vtbl *lpVtbl; };

struct test_wr_vtbl
{
    HRESULT (WINAPI *QueryInterface)(void *, REFIID, void **);
    ULONG (WINAPI *AddRef)(void *);
    ULONG (WINAPI *Release)(void *);
    HRESULT (WINAPI *Resolve)(void *, REFIID, IInspectable **);
};
struct test_wr_iface { const struct test_wr_vtbl *lpVtbl; };

struct test_fe_ev_vtbl
{
    void *pad0_42[43];
    HRESULT (WINAPI *add_Loaded)(void *, void *, EventRegistrationToken *);
    HRESULT (WINAPI *remove_Loaded)(void *, EventRegistrationToken);
    void *pad45_46[2];
    HRESULT (WINAPI *add_SizeChanged)(void *, void *, EventRegistrationToken *);
    HRESULT (WINAPI *remove_SizeChanged)(void *, EventRegistrationToken);
    HRESULT (WINAPI *add_LayoutUpdated)(void *, void *, EventRegistrationToken *);
    HRESULT (WINAPI *remove_LayoutUpdated)(void *, EventRegistrationToken);
};
struct test_fe_ev_iface { const struct test_fe_ev_vtbl *lpVtbl; };

struct test_btn_ev_vtbl
{
    void *pad0_13[14];
    HRESULT (WINAPI *add_Click)(void *, void *, EventRegistrationToken *);
    HRESULT (WINAPI *remove_Click)(void *, EventRegistrationToken);
};
struct test_btn_ev_iface { const struct test_btn_ev_vtbl *lpVtbl; };

struct test_fe7_ev_vtbl
{
    void *pad0_6[7];
    HRESULT (WINAPI *add_EffectiveViewportChanged)(void *, void *, EventRegistrationToken *);
    HRESULT (WINAPI *remove_EffectiveViewportChanged)(void *, EventRegistrationToken);
};
struct test_fe7_ev_iface { const struct test_fe7_ev_vtbl *lpVtbl; };

static void test_EventRegistryAndTransientLifecycle(void)
{
    static const GUID IID_IFrameworkElement_t = { 0xa391d09b, 0x4a99, 0x4b7c, { 0x9d, 0x8d, 0x6f, 0xa5, 0xd0, 0x1f, 0x6f, 0xbf } };
    static const GUID IID_IFrameworkElement7_t = { 0xc62080a9, 0x475e, 0x4b78, { 0x8a, 0xe8, 0x7c, 0x99, 0x46, 0x43, 0x1c, 0x45 } };
    static const GUID IID_IButtonBase_t = { 0xfa002c1a, 0x494e, 0x46cf, { 0x91, 0xd4, 0xe1, 0x4a, 0x8d, 0x79, 0x86, 0x74 } };
    static const GUID IID_IWeakReferenceSource_t = { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    HSTRING hcls;
    IInspectable *btn = NULL, *resolved = NULL;
    void *fe = NULL, *fe7 = NULL, *bb = NULL, *wrs = NULL, *wr = NULL;
    struct test_dummy_handler h1 = { test_dh_vtbl, 1, 0 };
    struct test_dummy_handler h2 = { test_dh_vtbl, 1, 0 };
    EventRegistrationToken tok1 = {0}, tok2 = {0};
    HRESULT hr;

    hr = WindowsCreateString( L"Windows.UI.Xaml.Controls.Button", 31, &hcls );
    ok( hr == S_OK, "got hr %#lx\n", hr );
    hr = RoActivateInstance( hcls, &btn );
    WindowsDeleteString( hcls );
    if (FAILED(hr) || !btn)
    {
        win_skip( "Button activation unavailable (hr %#lx)\n", hr );
        return;
    }

    /* 1. Test WeakReference before and after transient element destroy */
    hr = IInspectable_QueryInterface( btn, &IID_IWeakReferenceSource_t, &wrs );
    ok( hr == S_OK && wrs != NULL, "QI IWeakReferenceSource got hr %#lx wrs %p\n", hr, wrs );
    if (wrs)
    {
        hr = ((const struct test_wrs_iface *)wrs)->lpVtbl->GetWeakReference( wrs, &wr );
        ok( hr == S_OK && wr != NULL, "GetWeakReference got hr %#lx wr %p\n", hr, wr );
        IUnknown_Release( (IUnknown *)wrs );
    }
    if (wr)
    {
        hr = ((const struct test_wr_iface *)wr)->lpVtbl->Resolve( wr, &IID_IInspectable, &resolved );
        ok( hr == S_OK && resolved != NULL, "Resolve while alive got hr %#lx resolved %p\n", hr, resolved );
        if (resolved) IInspectable_Release( resolved );
    }

    /* 2. Test add/remove on migrated event registries (Loaded, SizeChanged, LayoutUpdated, Click, EVC) */
    if (SUCCEEDED(IInspectable_QueryInterface( btn, &IID_IFrameworkElement_t, &fe )) && fe)
    {
        const struct test_fe_ev_iface *f = (const struct test_fe_ev_iface *)fe;
        hr = f->lpVtbl->add_Loaded( fe, &h1, &tok1 );
        ok( hr == S_OK && tok1.value != 0, "add_Loaded hr %#lx tok %I64d\n", hr, tok1.value );
        ok( h1.ref == 2, "add_Loaded should AddRef handler (ref=%ld)\n", h1.ref );
        hr = f->lpVtbl->remove_Loaded( fe, tok1 );
        ok( hr == S_OK && h1.ref == 1, "remove_Loaded should Release handler (hr=%#lx ref=%ld)\n", hr, h1.ref );

        hr = f->lpVtbl->add_SizeChanged( fe, &h1, &tok1 );
        ok( hr == S_OK && tok1.value != 0 && h1.ref == 2, "add_SizeChanged hr %#lx ref %ld\n", hr, h1.ref );
        hr = f->lpVtbl->remove_SizeChanged( fe, tok1 );
        ok( hr == S_OK && h1.ref == 1, "remove_SizeChanged hr %#lx ref %ld\n", hr, h1.ref );

        hr = f->lpVtbl->add_LayoutUpdated( fe, &h1, &tok1 );
        ok( hr == S_OK && tok1.value != 0 && h1.ref == 2, "add_LayoutUpdated hr %#lx ref %ld\n", hr, h1.ref );
        hr = f->lpVtbl->remove_LayoutUpdated( fe, tok1 );
        ok( hr == S_OK && h1.ref == 1, "remove_LayoutUpdated hr %#lx ref %ld\n", hr, h1.ref );
        IUnknown_Release( (IUnknown *)fe );
    }

    if (SUCCEEDED(IInspectable_QueryInterface( btn, &IID_IButtonBase_t, &bb )) && bb)
    {
        const struct test_btn_ev_iface *b = (const struct test_btn_ev_iface *)bb;
        hr = b->lpVtbl->add_Click( bb, &h1, &tok1 );
        ok( hr == S_OK && tok1.value != 0 && h1.ref == 2, "add_Click hr %#lx ref %ld\n", hr, h1.ref );
        hr = b->lpVtbl->remove_Click( bb, tok1 );
        ok( hr == S_OK && h1.ref == 1, "remove_Click hr %#lx ref %ld\n", hr, h1.ref );
        /* Also leave h2 registered so we verify uwp_element_destroy releases it */
        hr = b->lpVtbl->add_Click( bb, &h2, &tok2 );
        ok( hr == S_OK && h2.ref == 2, "add_Click(h2) hr %#lx ref %ld\n", hr, h2.ref );
        IUnknown_Release( (IUnknown *)bb );
    }

    if (SUCCEEDED(IInspectable_QueryInterface( btn, &IID_IFrameworkElement7_t, &fe7 )) && fe7)
    {
        const struct test_fe7_ev_iface *f7 = (const struct test_fe7_ev_iface *)fe7;
        hr = f7->lpVtbl->add_EffectiveViewportChanged( fe7, &h1, &tok1 );
        ok( hr == S_OK && tok1.value != 0 && h1.ref == 2, "add_EVC hr %#lx ref %ld\n", hr, h1.ref );
        hr = f7->lpVtbl->remove_EffectiveViewportChanged( fe7, tok1 );
        ok( hr == S_OK && h1.ref == 1, "remove_EVC hr %#lx ref %ld\n", hr, h1.ref );
        IUnknown_Release( (IUnknown *)fe7 );
    }

    /* 3. Final Release destroys transient Button, releases h2, and invalidates WeakReference */
    IInspectable_Release( btn );
    ok( h2.ref == 1, "destroying transient element should release remaining event handlers (h2.ref=%ld)\n", h2.ref );
    if (wr)
    {
        resolved = (IInspectable *)0xdeadbeef;
        hr = ((const struct test_wr_iface *)wr)->lpVtbl->Resolve( wr, &IID_IInspectable, &resolved );
        ok( hr == S_OK && resolved == NULL, "Resolve after destroy should return NULL (hr=%#lx resolved=%p)\n", hr, resolved );
        IUnknown_Release( (IUnknown *)wr );
    }
}

struct test_fe2_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *get_RequestedTheme)(void *, int *);
    HRESULT (WINAPI *put_RequestedTheme)(void *, int);
};
struct test_fe2_iface { const struct test_fe2_vtbl *lpVtbl; };

struct test_fe6_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *get_ActualTheme)(void *, int *);
    HRESULT (WINAPI *add_ActualThemeChanged)(void *, void *, EventRegistrationToken *);
    HRESULT (WINAPI *remove_ActualThemeChanged)(void *, EventRegistrationToken);
};
struct test_fe6_iface { const struct test_fe6_vtbl *lpVtbl; };

struct test_fe7_full_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *get_IsLoaded)(void *, boolean *);
};
struct test_fe7_full_iface { const struct test_fe7_full_vtbl *lpVtbl; };

struct test_icm_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *ItemFromContainer)(void *, void *, void **);
    HRESULT (WINAPI *ContainerFromItem)(void *, void *, void **);
    HRESULT (WINAPI *IndexFromContainer)(void *, void *, INT32 *);
    HRESULT (WINAPI *ContainerFromIndex)(void *, INT32, void **);
};
struct test_icm_iface { const struct test_icm_vtbl *lpVtbl; };

struct test_ic_vtbl
{
    void *pad0_6[7];
    HRESULT (WINAPI *put_ItemsSource)(void *, void *);
};
struct test_ic_iface { const struct test_ic_vtbl *lpVtbl; };

struct test_vec_vtbl
{
    void *pad0_12[13];
    HRESULT (WINAPI *Append)(void *, void *);
};
struct test_vec_iface { const struct test_vec_vtbl *lpVtbl; };

struct test_fm_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *GetFocusedElement)(void *, void **);
};
struct test_fm_iface { const struct test_fm_vtbl *lpVtbl; };

struct test_scale_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *get_CenterX)(void *, double *);
    HRESULT (WINAPI *put_CenterX)(void *, double);
    HRESULT (WINAPI *get_CenterY)(void *, double *);
    HRESULT (WINAPI *put_CenterY)(void *, double);
    HRESULT (WINAPI *get_ScaleX)(void *, double *);
    HRESULT (WINAPI *put_ScaleX)(void *, double);
    HRESULT (WINAPI *get_ScaleY)(void *, double *);
    HRESULT (WINAPI *put_ScaleY)(void *, double);
};
struct test_scale_iface { const struct test_scale_vtbl *lpVtbl; };

struct test_ts_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *get_IsOn)(void *, boolean *);
    HRESULT (WINAPI *put_IsOn)(void *, boolean);
    HRESULT (WINAPI *add_Toggled)(void *, void *, EventRegistrationToken *);
    HRESULT (WINAPI *remove_Toggled)(void *, EventRegistrationToken);
};
struct test_ts_iface { const struct test_ts_vtbl *lpVtbl; };

struct test_pv_statics_vtbl
{
    void *pad0_17[18];
    HRESULT (WINAPI *CreateString)(void *, HSTRING, IInspectable **);
};
struct test_pv_statics_iface { const struct test_pv_statics_vtbl *lpVtbl; };

static void test_WinUINotepadRegressions(void)
{
    static const GUID IID_IFrameworkElement2_t = { 0xf19104be, 0x422a, 0x4904, { 0xa5, 0x2f, 0xee, 0x72, 0x01, 0x04, 0x29, 0xe5 } };
    static const GUID IID_IFrameworkElement6_t = { 0x792a5d91, 0x62a1, 0x40bf, { 0xa0, 0xce, 0xf9, 0xc1, 0x31, 0xfc, 0xb7, 0xa7 } };
    static const GUID IID_IFrameworkElement7_t = { 0x2263886c, 0xc069, 0x570f, { 0xb9, 0xcc, 0x9e, 0x21, 0xdd, 0x02, 0x8d, 0x8e } };
    static const GUID IID_IItemsControl_t = { 0xf4a91dd8, 0xd979, 0x4381, { 0x86, 0x52, 0xbd, 0xa0, 0x34, 0x2a, 0x76, 0x5e } };
    static const GUID IID_IItemContainerMapping_t = { 0x53c9f23a, 0xf25d, 0x446a, { 0x99, 0xb8, 0xc7, 0xae, 0xb8, 0x39, 0x05, 0x0f } };
    static const GUID IID_ITabView_t = { 0x6aa787ab, 0x5a30, 0x5ea2, { 0xbe, 0x5b, 0xae, 0xd8, 0x68, 0x38, 0x17, 0x56 } };
    static const GUID IID_IFocusManagerStatics_t = { 0x1eccd326, 0x8182, 0x4482, { 0x82, 0x6a, 0x09, 0x18, 0xe9, 0xed, 0x9a, 0xf7 } };
    static const GUID IID_IScaleTransform_t = { 0xed67f18d, 0x936e, 0x43ab, { 0x92, 0x9a, 0xe9, 0xcd, 0x0a, 0x51, 0x1e, 0x52 } };
    static const GUID IID_IFrame2_t = { 0x65d505d9, 0xf6c5, 0x489a, { 0x93, 0xeb, 0x77, 0xa8, 0xc0, 0xdd, 0x46, 0x5b } };
    static const GUID IID_IVector_obj_t = { 0x771b857e, 0xab5c, 0x5db8, { 0xa0, 0x21, 0x39, 0x7c, 0x92, 0xcd, 0xc4, 0x4c } };
    static const GUID IID_IPropertyValueStatics_t = { 0x629bdbc8, 0xd932, 0x4ff4, { 0x96, 0xb9, 0x8d, 0x96, 0xc5, 0xc1, 0xe8, 0x58 } };
    HSTRING hcls, hs0 = NULL, hs1 = NULL;
    IInspectable *grid = NULL, *lv = NULL, *tv = NULL, *item0 = NULL, *item1 = NULL, *vec_obj = NULL, *st = NULL;
    void *fe2 = NULL, *fe6 = NULL, *fe7 = NULL, *ic = NULL, *icm = NULL, *tabview_if = NULL, *fm = NULL, *sc = NULL, *frame2 = NULL;
    void *vec = NULL, *c0 = NULL, *it0 = NULL, *pvs = NULL;
    struct test_dummy_handler theme_h = { test_dh_vtbl, 1, 0 };
    EventRegistrationToken tok = {0};
    int theme = -1;
    boolean is_loaded = TRUE;
    INT32 idx = -99;
    void *focused = (void *)0xdeadbeef;
    double sx = 0.0, sy = 0.0, cx = 0.0, cy = 0.0;
    HRESULT hr;

    /* 1. IFrameworkElement6 (ActualTheme + ActualThemeChanged) vs IFrameworkElement7 (IsLoaded) */
    hr = WindowsCreateString( L"Windows.UI.Xaml.Controls.Grid", 29, &hcls );
    ok( hr == S_OK, "got hr %#lx\n", hr );
    hr = RoActivateInstance( hcls, &grid );
    WindowsDeleteString( hcls );
    ok( hr == S_OK && grid != NULL, "Grid activate hr %#lx\n", hr );
    if (grid)
    {
        hr = IInspectable_QueryInterface( grid, &IID_IFrameworkElement6_t, &fe6 );
        ok( hr == S_OK && fe6 != NULL, "QI IFrameworkElement6 got hr %#lx\n", hr );
        hr = IInspectable_QueryInterface( grid, &IID_IFrameworkElement2_t, &fe2 );
        ok( hr == S_OK && fe2 != NULL, "QI IFrameworkElement2 got hr %#lx\n", hr );
        if (fe6 && fe2)
        {
            const struct test_fe6_iface *f6 = (const struct test_fe6_iface *)fe6;
            const struct test_fe2_iface *f2 = (const struct test_fe2_iface *)fe2;
            hr = f6->lpVtbl->get_ActualTheme( fe6, &theme );
            ok( hr == S_OK && (theme == 1 || theme == 2), "ActualTheme should be Light(1) or Dark(2), got %d (hr=%#lx)\n", theme, hr );
            hr = f6->lpVtbl->add_ActualThemeChanged( fe6, &theme_h, &tok );
            ok( hr == S_OK && tok.value != 0 && theme_h.ref == 2, "add_ActualThemeChanged hr %#lx ref %ld\n", hr, theme_h.ref );

            hr = f2->lpVtbl->put_RequestedTheme( fe2, 1 );
            ok( hr == S_OK, "put_RequestedTheme(1) hr %#lx\n", hr );
            hr = f6->lpVtbl->get_ActualTheme( fe6, &theme );
            ok( hr == S_OK && theme == 1, "ActualTheme after Light should be 1, got %d\n", theme );
            ok( theme_h.invoke_cnt >= 1, "ActualThemeChanged should fire on Light switch (invoked=%ld)\n", theme_h.invoke_cnt );

            hr = f2->lpVtbl->put_RequestedTheme( fe2, 2 );
            ok( hr == S_OK, "put_RequestedTheme(2) hr %#lx\n", hr );
            hr = f6->lpVtbl->get_ActualTheme( fe6, &theme );
            ok( hr == S_OK && theme == 2, "ActualTheme after Dark should be 2, got %d\n", theme );
            ok( theme_h.invoke_cnt >= 2, "ActualThemeChanged should fire on Dark switch (invoked=%ld)\n", theme_h.invoke_cnt );

            hr = f6->lpVtbl->remove_ActualThemeChanged( fe6, tok );
            ok( hr == S_OK && theme_h.ref == 1, "remove_ActualThemeChanged hr %#lx ref %ld\n", hr, theme_h.ref );
        }
        if (fe2) IUnknown_Release( (IUnknown *)fe2 );
        if (fe6) IUnknown_Release( (IUnknown *)fe6 );

        hr = IInspectable_QueryInterface( grid, &IID_IFrameworkElement7_t, &fe7 );
        ok( hr == S_OK && fe7 != NULL, "QI IFrameworkElement7 got hr %#lx\n", hr );
        if (fe7)
        {
            const struct test_fe7_full_iface *f7 = (const struct test_fe7_full_iface *)fe7;
            hr = f7->lpVtbl->get_IsLoaded( fe7, &is_loaded );
            ok( hr == S_OK && is_loaded == FALSE, "standalone Grid IsLoaded should be FALSE, got %d\n", is_loaded );
            IUnknown_Release( (IUnknown *)fe7 );
        }
        IInspectable_Release( grid );
    }

    /* 2. ListView rejects ITabView and implements IItemContainerMapping; TabView accepts ITabView */
    hr = WindowsCreateString( L"Windows.UI.Xaml.Controls.ListView", 33, &hcls );
    ok( hr == S_OK, "got hr %#lx\n", hr );
    hr = RoActivateInstance( hcls, &lv );
    WindowsDeleteString( hcls );
    ok( hr == S_OK && lv != NULL, "ListView activate hr %#lx\n", hr );
    if (lv)
    {
        hr = IInspectable_QueryInterface( lv, &IID_ITabView_t, &tabview_if );
        ok( hr == E_NOINTERFACE && tabview_if == NULL, "ListView must NOT answer ITabView (hr=%#lx)\n", hr );
        if (tabview_if) { IUnknown_Release( (IUnknown *)tabview_if ); tabview_if = NULL; }

        hr = IInspectable_QueryInterface( lv, &IID_IItemContainerMapping_t, &icm );
        ok( hr == S_OK && icm != NULL, "ListView should answer IItemContainerMapping (hr=%#lx)\n", hr );
        hr = IInspectable_QueryInterface( lv, &IID_IItemsControl_t, &ic );
        ok( hr == S_OK && ic != NULL, "ListView should answer IItemsControl (hr=%#lx)\n", hr );

        hr = WindowsCreateString( L"Windows.Foundation.PropertyValue", 32, &hcls );
        if (SUCCEEDED(hr) && SUCCEEDED(RoGetActivationFactory( hcls, &IID_IPropertyValueStatics_t, &pvs )) && pvs)
        {
            WindowsCreateString( L"Tab0", 4, &hs0 );
            WindowsCreateString( L"Tab1", 4, &hs1 );
            ((const struct test_pv_statics_iface *)pvs)->lpVtbl->CreateString( pvs, hs0, &item0 );
            ((const struct test_pv_statics_iface *)pvs)->lpVtbl->CreateString( pvs, hs1, &item1 );
            if (hs0) WindowsDeleteString( hs0 );
            if (hs1) WindowsDeleteString( hs1 );
            IUnknown_Release( (IUnknown *)pvs );
        }
        WindowsDeleteString( hcls );
        hr = WindowsCreateString( L"Windows.UI.Xaml.DependencyObjectCollection", 44, &hcls );
        if (SUCCEEDED(hr)) { RoActivateInstance( hcls, &vec_obj ); WindowsDeleteString( hcls ); }

        if (ic && icm && item0 && item1 && vec_obj &&
            SUCCEEDED(IInspectable_QueryInterface( vec_obj, &IID_IVector_obj_t, &vec )) && vec)
        {
            const struct test_vec_iface *v = (const struct test_vec_iface *)vec;
            const struct test_ic_iface *ici = (const struct test_ic_iface *)ic;
            const struct test_icm_iface *icmi = (const struct test_icm_iface *)icm;
            v->lpVtbl->Append( vec, item0 );
            v->lpVtbl->Append( vec, item1 );
            hr = ici->lpVtbl->put_ItemsSource( ic, vec_obj );
            ok( hr == S_OK, "put_ItemsSource hr %#lx\n", hr );

            hr = icmi->lpVtbl->ContainerFromIndex( icm, 1, &c0 );
            ok( hr == S_OK && c0 != NULL, "ContainerFromIndex(1) hr %#lx c0=%p\n", hr, c0 );
            if (c0)
            {
                hr = icmi->lpVtbl->IndexFromContainer( icm, c0, &idx );
                ok( hr == S_OK && idx == 1, "IndexFromContainer(c0) should be 1, got %d (hr=%#lx)\n", idx, hr );
                hr = icmi->lpVtbl->ItemFromContainer( icm, c0, &it0 );
                ok( hr == S_OK && it0 == item1, "ItemFromContainer(c0) should return item1=%p, got %p\n", item1, it0 );
                if (it0) IUnknown_Release( (IUnknown *)it0 );
                IUnknown_Release( (IUnknown *)c0 );
            }
        }
        if (vec) IUnknown_Release( (IUnknown *)vec );
        if (vec_obj) IInspectable_Release( vec_obj );
        if (item0) IInspectable_Release( item0 );
        if (item1) IInspectable_Release( item1 );
        if (ic) IUnknown_Release( (IUnknown *)ic );
        if (icm) IUnknown_Release( (IUnknown *)icm );
        IInspectable_Release( lv );
    }

    {
        HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
        typedef HRESULT (WINAPI *pDllGetActivationFactory)(HSTRING, IActivationFactory **);
        pDllGetActivationFactory pGetFactory = hmod ? (pDllGetActivationFactory)GetProcAddress( hmod, "DllGetActivationFactory" ) : NULL;
        IActivationFactory *fac = NULL;
        hr = WindowsCreateString( L"Microsoft.UI.Xaml.Controls.TabView", 34, &hcls );
        ok( hr == S_OK, "got hr %#lx\n", hr );
        if (pGetFactory && SUCCEEDED(pGetFactory( hcls, &fac )) && fac)
        {
            hr = IActivationFactory_ActivateInstance( fac, &tv );
            IActivationFactory_Release( fac );
        }
        else
            hr = E_FAIL;
        WindowsDeleteString( hcls );
        ok( hr == S_OK && tv != NULL, "TabView activate hr %#lx\n", hr );
        if (tv)
        {
            hr = IInspectable_QueryInterface( tv, &IID_ITabView_t, &tabview_if );
            ok( hr == S_OK && tabview_if != NULL, "TabView should answer ITabView (hr=%#lx)\n", hr );
            if (tabview_if) IUnknown_Release( (IUnknown *)tabview_if );
            IInspectable_Release( tv );
        }
    }

    /* 3. FocusManager::GetFocusedElement returns NULL instead of a DependencyProperty */
    hr = WindowsCreateString( L"Windows.UI.Xaml.Input.FocusManager", 34, &hcls );
    ok( hr == S_OK, "got hr %#lx\n", hr );
    hr = RoGetActivationFactory( hcls, &IID_IFocusManagerStatics_t, &fm );
    WindowsDeleteString( hcls );
    ok( hr == S_OK && fm != NULL, "RoGetActivationFactory FocusManager hr %#lx\n", hr );
    if (fm)
    {
        hr = ((const struct test_fm_iface *)fm)->lpVtbl->GetFocusedElement( fm, &focused );
        ok( hr == S_OK && focused == NULL, "GetFocusedElement should return S_OK + NULL, got hr=%#lx focused=%p\n", hr, focused );
        if (focused && (ULONG_PTR)focused > 0x10000) IUnknown_Release( (IUnknown *)focused );
        IUnknown_Release( (IUnknown *)fm );
    }

    /* 4. ScaleTransform getters/setters and QI_GUARD_NOT_FRAME */
    hr = WindowsCreateString( L"Windows.UI.Xaml.Media.ScaleTransform", 36, &hcls );
    ok( hr == S_OK, "got hr %#lx\n", hr );
    hr = RoActivateInstance( hcls, &st );
    WindowsDeleteString( hcls );
    ok( hr == S_OK && st != NULL, "ScaleTransform activate hr %#lx\n", hr );
    if (st)
    {
        hr = IInspectable_QueryInterface( st, &IID_IFrame2_t, &frame2 );
        ok( hr == E_NOINTERFACE && frame2 == NULL, "ScaleTransform must not answer IFrame2 (hr=%#lx)\n", hr );
        if (frame2) IUnknown_Release( (IUnknown *)frame2 );

        hr = IInspectable_QueryInterface( st, &IID_IScaleTransform_t, &sc );
        ok( hr == S_OK && sc != NULL, "QI IScaleTransform got hr %#lx\n", hr );
        if (sc)
        {
            const struct test_scale_iface *si = (const struct test_scale_iface *)sc;
            si->lpVtbl->get_ScaleX( sc, &sx );
            si->lpVtbl->get_ScaleY( sc, &sy );
            ok( sx == 1.0 && sy == 1.0, "ScaleTransform defaults should be 1.0/1.0, got %.2f/%.2f\n", sx, sy );
            si->lpVtbl->put_CenterX( sc, 10.0 );
            si->lpVtbl->put_CenterY( sc, 12.0 );
            si->lpVtbl->put_ScaleX( sc, 1.5 );
            si->lpVtbl->put_ScaleY( sc, 0.75 );
            si->lpVtbl->get_CenterX( sc, &cx );
            si->lpVtbl->get_CenterY( sc, &cy );
            si->lpVtbl->get_ScaleX( sc, &sx );
            si->lpVtbl->get_ScaleY( sc, &sy );
            ok( cx == 10.0 && cy == 12.0 && sx == 1.5 && sy == 0.75,
                "ScaleTransform roundtrip got (%.2f, %.2f, %.2f, %.2f)\n", cx, cy, sx, sy );
            IUnknown_Release( (IUnknown *)sc );
        }
        IInspectable_Release( st );
    }

    /* 5. ToggleSwitch (IToggleSwitch IsOn + Toggled) & HyperlinkButton */
    {
        static const GUID IID_IToggleSwitch_t = { 0x331d8f00, 0xc5f9, 0x46a5, { 0xb6, 0xc8, 0xed, 0xe5, 0x39, 0x30, 0x45, 0x67 } };
        static const GUID IID_IHyperlinkButton_t = { 0xccebaca3, 0x3b5c, 0x4f4c, { 0x9b, 0xfd, 0x86, 0x88, 0x7b, 0xc7, 0x97, 0x72 } };
        IInspectable *ts = NULL, *hb = NULL;
        void *its = NULL, *ihb = NULL;
        struct test_dummy_handler ts_h = { test_dh_vtbl, 1, 0 };
        EventRegistrationToken ts_tok = {0};
        boolean is_on = TRUE;

        hr = WindowsCreateString( L"Windows.UI.Xaml.Controls.ToggleSwitch", 37, &hcls );
        ok( hr == S_OK, "got hr %#lx\n", hr );
        hr = RoActivateInstance( hcls, &ts );
        WindowsDeleteString( hcls );
        ok( hr == S_OK && ts != NULL, "ToggleSwitch activate hr %#lx\n", hr );
        if (ts)
        {
            hr = IInspectable_QueryInterface( ts, &IID_IToggleSwitch_t, &its );
            ok( hr == S_OK && its != NULL, "QI IToggleSwitch hr %#lx\n", hr );
            if (its)
            {
                const struct test_ts_iface *tsi = (const struct test_ts_iface *)its;
                hr = tsi->lpVtbl->get_IsOn( its, &is_on );
                ok( hr == S_OK && is_on == FALSE, "ToggleSwitch IsOn default should be FALSE, got %d\n", is_on );
                hr = tsi->lpVtbl->add_Toggled( its, &ts_h, &ts_tok );
                ok( hr == S_OK && ts_tok.value != 0 && ts_h.ref == 2, "add_Toggled hr %#lx ref %ld\n", hr, ts_h.ref );
                hr = tsi->lpVtbl->put_IsOn( its, TRUE );
                ok( hr == S_OK, "put_IsOn(TRUE) hr %#lx\n", hr );
                hr = tsi->lpVtbl->get_IsOn( its, &is_on );
                ok( hr == S_OK && is_on == TRUE && ts_h.invoke_cnt >= 1,
                    "ToggleSwitch IsOn should be TRUE and Toggled fired (on=%d cnt=%ld)\n", is_on, ts_h.invoke_cnt );
                hr = tsi->lpVtbl->remove_Toggled( its, ts_tok );
                ok( hr == S_OK && ts_h.ref == 1, "remove_Toggled hr %#lx ref %ld\n", hr, ts_h.ref );
                IUnknown_Release( (IUnknown *)its );
            }
            IInspectable_Release( ts );
        }

        hr = WindowsCreateString( L"Windows.UI.Xaml.Controls.HyperlinkButton", 40, &hcls );
        ok( hr == S_OK, "got hr %#lx\n", hr );
        hr = RoActivateInstance( hcls, &hb );
        WindowsDeleteString( hcls );
        ok( hr == S_OK && hb != NULL, "HyperlinkButton activate hr %#lx\n", hr );
        if (hb)
        {
            hr = IInspectable_QueryInterface( hb, &IID_IHyperlinkButton_t, &ihb );
            ok( hr == S_OK && ihb != NULL, "QI IHyperlinkButton hr %#lx\n", hr );
            if (ihb) IUnknown_Release( (IUnknown *)ihb );
            IInspectable_Release( hb );
        }
    }
}

struct test_typename { HSTRING Name; int Kind; };

struct test_conv_obj
{
    const void **lpVtbl;
    LONG ref;
    LONG convert_cnt;
    IInspectable *last_param;
    WCHAR last_lang[32];
};

static HRESULT WINAPI test_conv_QI( void *iface, REFIID iid, void **out )
{
    static const GUID IID_IValueConverter_t = { 0xe6f2fef0, 0x0712, 0x487f, { 0xb3, 0x13, 0xf3, 0x00, 0xb8, 0xd7, 0x9a, 0xa1 } };
    struct test_conv_obj *c = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IValueConverter_t ))
    {
        *out = iface;
        InterlockedIncrement( &c->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI test_conv_AddRef( void *iface ) { return InterlockedIncrement( &((struct test_conv_obj *)iface)->ref ); }
static ULONG WINAPI test_conv_Release( void *iface ) { return InterlockedDecrement( &((struct test_conv_obj *)iface)->ref ); }
static HRESULT WINAPI test_conv_GetIids( void *iface, ULONG *c, IID **iids ) { if (c) *c = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI test_conv_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Test.Converter", 14, n ); }
static HRESULT WINAPI test_conv_GetTL( void *iface, TrustLevel *tl ) { if (tl) *tl = BaseTrust; return S_OK; }
static HRESULT WINAPI test_conv_Convert( void *iface, IInspectable *val, struct test_typename tname,
                                          IInspectable *param, HSTRING lang, IInspectable **out )
{
    struct test_conv_obj *c = iface;
    const WCHAR *lraw = lang ? WindowsGetStringRawBuffer( lang, NULL ) : L"";
    (void)val;
    (void)tname;
    InterlockedIncrement( &c->convert_cnt );
    c->last_param = param;
    lstrcpynW( c->last_lang, lraw ? lraw : L"", ARRAY_SIZE(c->last_lang) );
    if (out)
    {
        static struct fake_string_pv converted_pv = { fake_pv_vtbl, 1, L"converted" };
        converted_pv.ref++;
        *out = (IInspectable *)&converted_pv;
    }
    return S_OK;
}
static HRESULT WINAPI test_conv_ConvertBack( void *iface, IInspectable *val, struct test_typename tname,
                                              IInspectable *param, HSTRING lang, IInspectable **out )
{
    (void)iface; (void)val; (void)tname; (void)param; (void)lang;
    if (out) *out = NULL;
    return E_NOTIMPL;
}
static const void *test_conv_vtbl[] = {
    test_conv_QI, test_conv_AddRef, test_conv_Release,
    test_conv_GetIids, test_conv_GetRCN, test_conv_GetTL,
    test_conv_Convert, test_conv_ConvertBack
};

struct test_binding_vtbl
{
    void *pad0_7[8];
    HRESULT (WINAPI *get_Mode)(void *, INT32 *);
    HRESULT (WINAPI *put_Mode)(void *, INT32);
    void *pad10_15[6];
    HRESULT (WINAPI *get_Converter)(void *, IInspectable **);
    HRESULT (WINAPI *put_Converter)(void *, IInspectable *);
    HRESULT (WINAPI *get_ConverterParameter)(void *, IInspectable **);
    HRESULT (WINAPI *put_ConverterParameter)(void *, IInspectable *);
    HRESULT (WINAPI *get_ConverterLanguage)(void *, HSTRING *);
    HRESULT (WINAPI *put_ConverterLanguage)(void *, HSTRING);
};
struct test_binding_iface { const struct test_binding_vtbl *lpVtbl; };

struct test_bops_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *SetBinding)(void *, void *, void *, void *);
};
struct test_bops_iface { const struct test_bops_vtbl *lpVtbl; };

struct test_pr_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *get_IsActive)(void *, boolean *);
    HRESULT (WINAPI *put_IsActive)(void *, boolean);
};
struct test_pr_iface { const struct test_pr_vtbl *lpVtbl; };

struct test_flyout_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *get_Content)(void *, IInspectable **);
    HRESULT (WINAPI *put_Content)(void *, IInspectable *);
};
struct test_flyout_iface { const struct test_flyout_vtbl *lpVtbl; };

struct test_flyout_base_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *ShowAt)(void *, void *);
    HRESULT (WINAPI *Hide)(void *);
};
struct test_flyout_base_iface { const struct test_flyout_base_vtbl *lpVtbl; };

struct test_feap_statics_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *CreatePeerForElement)(void *, void *, void **);
};
struct test_feap_statics_iface { const struct test_feap_statics_vtbl *lpVtbl; };

struct test_ap_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *GetPattern)(void *, INT32, void **);
};
struct test_ap_iface { const struct test_ap_vtbl *lpVtbl; };

struct test_invoke_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *Invoke)(void *);
};
struct test_invoke_iface { const struct test_invoke_vtbl *lpVtbl; };

struct test_dp_prop_slot_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *get_Prop)(void *, void **);
};
struct test_dp_prop_slot_iface { const struct test_dp_prop_slot_vtbl *lpVtbl; };

static void test_CalculatorQaRegressions(void)
{
    static const GUID IID_IReferenceTrackerTarget_t = { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID IID_IUIElementStatics_t = { 0x58d3573b, 0xf52c, 0x45be, { 0x98, 0x8b, 0xa5, 0x86, 0x95, 0x64, 0x87, 0x3c } };
    static const GUID IID_IControlStatics_t = { 0x473b305b, 0x877d, 0x4c35, { 0x8f, 0xca, 0x46, 0xa0, 0x5f, 0x96, 0x60, 0x7a } };
    static const GUID IID_IProgressRingStatics_t = { 0x6e820f24, 0x64d6, 0x4570, { 0x8d, 0xc2, 0xb1, 0xc8, 0x20, 0xec, 0x52, 0xd6 } };
    static const GUID IID_IBindingOperationsStatics_t = { 0xe155ef73, 0x95a0, 0x4aab, { 0x8c, 0x7d, 0x2a, 0x47, 0xda, 0x07, 0x3c, 0x79 } };
    static const GUID IID_IButtonBaseStatics_t = { 0x77b0fb6e, 0x2950, 0x4b42, { 0xbf, 0xae, 0xf1, 0x05, 0xaa, 0x5a, 0xa1, 0x16 } };
    static const GUID IID_ISelectorStatics_t = { 0x13300b06, 0xc2ef, 0x4b08, { 0xb5, 0x14, 0xdd, 0x8f, 0xe8, 0xfa, 0x37, 0xbe } };
    static const GUID IID_IGridStatics_t = { 0x1e661634, 0x7856, 0x44f4, { 0x89, 0x2e, 0x14, 0xd1, 0x15, 0x5c, 0xa2, 0x10 } };
    static const GUID IID_IFocusManagerStatics_t = { 0x1eccd326, 0x8182, 0x4482, { 0x82, 0x6a, 0x09, 0x18, 0xe9, 0xed, 0x9a, 0xf7 } };
    static const GUID IID_IThicknessHelperStatics_t = { 0xc0991a7c, 0x070c, 0x4da6, { 0x87, 0x84, 0x01, 0xca, 0x80, 0x0e, 0xb7, 0x3a } };
    static const GUID IID_IXamlMarkupHelperStatics_t = { 0xc9bc3725, 0xf34f, 0x445c, { 0x81, 0xa2, 0x6b, 0x72, 0xa5, 0xe8, 0xf0, 0x72 } };
    static const GUID IID_IBinding_t = { 0x3f7a0c6b, 0xd00f, 0x4730, { 0x8c, 0x1d, 0x48, 0xe1, 0x6c, 0x46, 0xf9, 0xca } };
    static const GUID IID_IProgressRing_t = { 0x6da5e49e, 0x6e9d, 0x425c, { 0xbd, 0x7c, 0x02, 0x17, 0x3e, 0x39, 0x76, 0x3f } };
    static const GUID IID_IFlyout_t = { 0x6584ebdf, 0xcbc7, 0x4e19, { 0x84, 0x3a, 0xa1, 0x4f, 0x24, 0xa7, 0x93, 0xea } };
    static const GUID IID_IFlyoutBase_t = { 0x723eea0b, 0xd12e, 0x430d, { 0xa9, 0xf0, 0x9b, 0xb3, 0x2b, 0xbf, 0x99, 0x13 } };
    static const GUID IID_IFeapStatics_t = { 0x6c218499, 0x6708, 0x454f, { 0xb1, 0xc6, 0x4f, 0x9b, 0x9d, 0x45, 0xef, 0x9e } };
    static const GUID IID_IButtonBase_t = { 0xfa002c1a, 0x494e, 0x46cf, { 0x91, 0xd4, 0xe1, 0x4a, 0x8d, 0x79, 0x86, 0x74 } };
    static const GUID IID_IInvokeProvider_t = { 0xf7d1a187, 0xb13c, 0x4540, { 0xb0, 0x9e, 0x67, 0x78, 0xe2, 0xdc, 0x9b, 0xa5 } };
    static const GUID IID_IDependencyPropertyStatics_t = { 0x49e5f28f, 0x8259, 0x4d5c, { 0xaa, 0xe0, 0x83, 0xd5, 0x6d, 0xbb, 0x68, 0xd9 } };
    static const struct { const WCHAR *cls; const GUID *statics_iid; } statics_cases[] = {
        { L"Windows.UI.Xaml.Controls.Primitives.ButtonBase", &IID_IButtonBaseStatics_t },
        { L"Windows.UI.Xaml.Controls.Primitives.Selector",   &IID_ISelectorStatics_t },
        { L"Windows.UI.Xaml.UIElement",                      &IID_IUIElementStatics_t },
        { L"Windows.UI.Xaml.Controls.Grid",                  &IID_IGridStatics_t },
        { L"Windows.UI.Xaml.Input.FocusManager",             &IID_IFocusManagerStatics_t },
        { L"Windows.UI.Xaml.Data.BindingOperations",         &IID_IBindingOperationsStatics_t },
        { L"Windows.UI.Xaml.ThicknessHelper",                &IID_IThicknessHelperStatics_t },
        { L"Windows.UI.Xaml.Markup.XamlMarkupHelper",        &IID_IXamlMarkupHelperStatics_t },
    };
    HSTRING hcls = NULL, hstr = NULL, htxt = NULL;
    IActivationFactory *af = NULL;
    void *dummy = NULL, *dp_statics = NULL;
    IInspectable *tb = NULL, *bind = NULL, *pr = NULL, *fl = NULL, *grd = NULL, *btn = NULL;
    void *bops = NULL, *ibind = NULL, *tb_fe = NULL, *tb_if = NULL, *ipr = NULL;
    void *ifl = NULL, *ifb = NULL, *feap_st = NULL, *peer = NULL, *invp = NULL, *bb = NULL;
    IUnknown *text_dp = NULL;
    struct { HSTRING Name; int Kind; } tname = { NULL, 0 };
    struct test_conv_obj conv = { test_conv_vtbl, 1, 0, NULL, {0} };
    struct fake_string_pv param_pv = { fake_pv_vtbl, 1, L"p1" };
    struct fake_string_pv src_pv = { fake_pv_vtbl, 1, L"raw" };
    struct test_dummy_handler clk_h = { test_dh_vtbl, 1, 0 };
    EventRegistrationToken clk_tok = {0};
    HRESULT hr;
    unsigned int k;

    /* 1. Embedded statics interfaces resolve back to factory via QI and reject tracker/marshal IIDs */
    {
        HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
        typedef HRESULT (WINAPI *pDllGetActivationFactory)(HSTRING, IActivationFactory **);
        pDllGetActivationFactory pGetFactory = hmod ? (pDllGetActivationFactory)GetProcAddress( hmod, "DllGetActivationFactory" ) : NULL;
        for (k = 0; k < ARRAY_SIZE(statics_cases); k++)
        {
            void *st_if = NULL, *af_back = NULL;
            WindowsCreateString( statics_cases[k].cls, wcslen( statics_cases[k].cls ), &hcls );
            hr = RoGetActivationFactory( hcls, &IID_IActivationFactory, (void **)&af );
            if (FAILED(hr) && pGetFactory)
                hr = pGetFactory( hcls, &af );
            WindowsDeleteString( hcls );
            ok( hr == S_OK && af != NULL, "factory[%u] hr %#lx\n", k, hr );
            if (af)
            {
                dummy = (void *)0xdeadbeef;
                hr = IActivationFactory_QueryInterface( af, &IID_IReferenceTrackerTarget_t, &dummy );
                ok( hr == E_NOINTERFACE && dummy == NULL, "factory[%u] tracker QI expected E_NOINTERFACE, got %#lx (%p)\n",
                    k, hr, dummy );
                hr = IActivationFactory_QueryInterface( af, statics_cases[k].statics_iid, &st_if );
                ok( hr == S_OK && st_if != NULL, "factory[%u] statics QI hr %#lx\n", k, hr );
                if (st_if)
                {
                    hr = IUnknown_QueryInterface( (IUnknown *)st_if, &IID_IActivationFactory, &af_back );
                    ok( hr == S_OK && af_back == (void *)af, "factory[%u] roundtrip QI got hr=%#lx back=%p af=%p\n",
                        k, hr, af_back, af );
                    if (af_back) IUnknown_Release( (IUnknown *)af_back );
                    IUnknown_Release( (IUnknown *)st_if );
                }
                IActivationFactory_Release( af );
                af = NULL;
            }
        }
    }

    /* 2. Named DPs on UIElementStatics / ControlStatics / ProgressRingStatics */
    {
        void *vis_dp = NULL, *en_dp = NULL, *act_dp = NULL;
        void *uie_st = NULL, *ctrl_st = NULL, *pr_st = NULL;
        WindowsCreateString( L"Windows.UI.Xaml.UIElement", 25, &hcls );
        if (SUCCEEDED(RoGetActivationFactory( hcls, &IID_IUIElementStatics_t, &uie_st )) && uie_st)
        {
            const struct test_dp_prop_slot_vtbl *v = *(const struct test_dp_prop_slot_vtbl **)uie_st;
            typedef HRESULT (WINAPI *get_dp_fn)(void *, void **);
            hr = ((get_dp_fn)((void *const *)v)[35])( uie_st, &vis_dp );
            ok( hr == S_OK && vis_dp != NULL, "UIElementStatics::VisibilityProperty hr %#lx dp=%p\n", hr, vis_dp );
            IUnknown_Release( (IUnknown *)uie_st );
        }
        WindowsDeleteString( hcls );

        WindowsCreateString( L"Windows.UI.Xaml.Controls.Control", 32, &hcls );
        if (SUCCEEDED(RoGetActivationFactory( hcls, &IID_IControlStatics_t, &ctrl_st )) && ctrl_st)
        {
            typedef HRESULT (WINAPI *get_dp_fn)(void *, void **);
            hr = ((get_dp_fn)(*(void *const **)ctrl_st)[14])( ctrl_st, &en_dp );
            ok( hr == S_OK && en_dp != NULL, "ControlStatics::IsEnabledProperty hr %#lx dp=%p\n", hr, en_dp );
            IUnknown_Release( (IUnknown *)ctrl_st );
        }
        WindowsDeleteString( hcls );

        WindowsCreateString( L"Windows.UI.Xaml.Controls.ProgressRing", 37, &hcls );
        if (SUCCEEDED(RoGetActivationFactory( hcls, &IID_IProgressRingStatics_t, &pr_st )) && pr_st)
        {
            typedef HRESULT (WINAPI *get_dp_fn)(void *, void **);
            hr = ((get_dp_fn)(*(void *const **)pr_st)[6])( pr_st, &act_dp );
            ok( hr == S_OK && act_dp != NULL, "ProgressRingStatics::IsActiveProperty hr %#lx dp=%p\n", hr, act_dp );
            IUnknown_Release( (IUnknown *)pr_st );
        }
        WindowsDeleteString( hcls );

        ok( vis_dp != en_dp && vis_dp != act_dp && en_dp != act_dp,
            "named DPs should be distinct (%p, %p, %p)\n", vis_dp, en_dp, act_dp );
        if (vis_dp) IUnknown_Release( (IUnknown *)vis_dp );
        if (en_dp) IUnknown_Release( (IUnknown *)en_dp );
        if (act_dp) IUnknown_Release( (IUnknown *)act_dp );
    }

    /* 3. IValueConverter + BindingOperations::SetBinding */
    WindowsCreateString( L"Windows.UI.Xaml.Controls.TextBlock", 34, &hcls );
    hr = RoActivateInstance( hcls, &tb );
    WindowsDeleteString( hcls );
    ok( hr == S_OK && tb != NULL, "TextBlock activate hr %#lx\n", hr );
    WindowsCreateString( L"Windows.UI.Xaml.Data.Binding", 28, &hcls );
    hr = RoActivateInstance( hcls, &bind );
    WindowsDeleteString( hcls );
    ok( hr == S_OK && bind != NULL, "Binding activate hr %#lx\n", hr );
    WindowsCreateString( L"Windows.UI.Xaml.DependencyProperty", 34, &hcls );
    RoGetActivationFactory( hcls, &IID_IDependencyPropertyStatics_t, &dp_statics );
    WindowsDeleteString( hcls );
    WindowsCreateString( L"Windows.UI.Xaml.Data.BindingOperations", 38, &hcls );
    RoGetActivationFactory( hcls, &IID_IBindingOperationsStatics_t, &bops );
    WindowsDeleteString( hcls );

    if (tb && bind && dp_statics && bops)
    {
        WindowsCreateString( L"String", 6, &tname.Name );
        WindowsCreateString( L"Text", 4, &hstr );
        ((const struct test_dp_statics_iface *)dp_statics)->lpVtbl->Register( dp_statics, hstr, &tname, &tname, NULL, &text_dp );
        WindowsDeleteString( hstr );
        WindowsDeleteString( tname.Name );

        if (SUCCEEDED(IInspectable_QueryInterface( bind, &IID_IBinding_t, &ibind )) && ibind)
        {
            const struct test_binding_iface *bi = (const struct test_binding_iface *)ibind;
            INT32 mode = 0;
            WindowsCreateString( L"en-US", 5, &hstr );
            bi->lpVtbl->put_Mode( ibind, 3 );
            bi->lpVtbl->get_Mode( ibind, &mode );
            ok( mode == 3, "Binding Mode expected 3, got %d\n", mode );
            bi->lpVtbl->put_Converter( ibind, (IInspectable *)&conv );
            bi->lpVtbl->put_ConverterParameter( ibind, (IInspectable *)&param_pv );
            bi->lpVtbl->put_ConverterLanguage( ibind, hstr );
            WindowsDeleteString( hstr );
            IUnknown_Release( (IUnknown *)ibind );
        }
        IInspectable_QueryInterface( tb, &IID_IFrameworkElement_test, &tb_fe );
        IInspectable_QueryInterface( tb, &IID_ITextBlock_test, &tb_if );
        if (tb_fe && tb_if && text_dp)
        {
            ((const struct test_bops_iface *)bops)->lpVtbl->SetBinding( bops, tb, text_dp, bind );
            ((const struct test_fe_iface *)tb_fe)->lpVtbl->put_DataContext( tb_fe, &src_pv );
            hr = ((const struct test_tb_iface *)tb_if)->lpVtbl->get_Text( tb_if, &htxt );
            ok( hr == S_OK && htxt && !wcscmp( WindowsGetStringRawBuffer( htxt, NULL ), L"converted" ),
                "expected converted TextBlock text, got %s\n", wine_dbgstr_w( htxt ? WindowsGetStringRawBuffer( htxt, NULL ) : NULL ) );
            ok( conv.convert_cnt >= 1 && conv.last_param == (IInspectable *)&param_pv && !wcscmp( conv.last_lang, L"en-US" ),
                "expected converter called with param & en-US (cnt=%ld lang=%s)\n",
                conv.convert_cnt, wine_dbgstr_w( conv.last_lang ) );
            if (htxt) WindowsDeleteString( htxt );
        }
        if (tb_fe) IUnknown_Release( (IUnknown *)tb_fe );
        if (tb_if) IUnknown_Release( (IUnknown *)tb_if );
        if (text_dp) IUnknown_Release( text_dp );
    }
    if (bops) IUnknown_Release( (IUnknown *)bops );
    if (dp_statics) IUnknown_Release( (IUnknown *)dp_statics );
    if (bind) IInspectable_Release( bind );
    if (tb) IInspectable_Release( tb );

    /* 4. IProgressRing IsActive */
    WindowsCreateString( L"Windows.UI.Xaml.Controls.ProgressRing", 37, &hcls );
    hr = RoActivateInstance( hcls, &pr );
    WindowsDeleteString( hcls );
    ok( hr == S_OK && pr != NULL, "ProgressRing activate hr %#lx\n", hr );
    if (pr && SUCCEEDED(IInspectable_QueryInterface( pr, &IID_IProgressRing_t, &ipr )) && ipr)
    {
        const struct test_pr_iface *pri = (const struct test_pr_iface *)ipr;
        boolean act = TRUE;
        pri->lpVtbl->get_IsActive( ipr, &act );
        ok( act == FALSE, "ProgressRing IsActive default should be FALSE, got %d\n", act );
        pri->lpVtbl->put_IsActive( ipr, TRUE );
        pri->lpVtbl->get_IsActive( ipr, &act );
        ok( act == TRUE, "ProgressRing IsActive after put(TRUE) should be TRUE, got %d\n", act );
        IUnknown_Release( (IUnknown *)ipr );
    }
    if (pr) IInspectable_Release( pr );

    /* 5. Flyout.Content + ShowAt/Hide */
    WindowsCreateString( L"Windows.UI.Xaml.Controls.Flyout", 31, &hcls );
    hr = RoActivateInstance( hcls, &fl );
    WindowsDeleteString( hcls );
    WindowsCreateString( L"Windows.UI.Xaml.Controls.Grid", 29, &hcls );
    RoActivateInstance( hcls, &grd );
    WindowsDeleteString( hcls );
    ok( hr == S_OK && fl != NULL && grd != NULL, "Flyout/Grid activate hr %#lx\n", hr );
    if (fl && grd)
    {
        hr = IInspectable_QueryInterface( fl, &IID_IFlyout_t, &ifl );
        ok( hr == S_OK && ifl != NULL, "QI IFlyout hr %#lx\n", hr );
        hr = IInspectable_QueryInterface( fl, &IID_IFlyoutBase_t, &ifb );
        ok( hr == S_OK && ifb != NULL, "QI IFlyoutBase hr %#lx\n", hr );
        if (ifl && ifb)
        {
            IInspectable *got_c = NULL;
            ((const struct test_flyout_iface *)ifl)->lpVtbl->put_Content( ifl, grd );
            ((const struct test_flyout_iface *)ifl)->lpVtbl->get_Content( ifl, &got_c );
            ok( got_c != NULL, "Flyout.Content should survive ShowAt/Hide slot separation\n" );
            if (got_c) IInspectable_Release( got_c );
            hr = ((const struct test_flyout_base_iface *)ifb)->lpVtbl->ShowAt( ifb, grd );
            ok( hr == S_OK, "FlyoutBase::ShowAt hr %#lx\n", hr );
            hr = ((const struct test_flyout_base_iface *)ifb)->lpVtbl->Hide( ifb );
            ok( hr == S_OK, "FlyoutBase::Hide hr %#lx\n", hr );
        }
        if (ifl) IUnknown_Release( (IUnknown *)ifl );
        if (ifb) IUnknown_Release( (IUnknown *)ifb );
    }
    if (fl) IInspectable_Release( fl );
    if (grd) IInspectable_Release( grd );

    /* 6. FrameworkElementAutomationPeer::CreatePeerForElement -> IInvokeProvider::Invoke */
    WindowsCreateString( L"Windows.UI.Xaml.Controls.Button", 31, &hcls );
    hr = RoActivateInstance( hcls, &btn );
    WindowsDeleteString( hcls );
    WindowsCreateString( L"Windows.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer", 63, &hcls );
    RoGetActivationFactory( hcls, &IID_IFeapStatics_t, &feap_st );
    WindowsDeleteString( hcls );
    if (btn && feap_st)
    {
        if (SUCCEEDED(IInspectable_QueryInterface( btn, &IID_IButtonBase_t, &bb )) && bb)
        {
            ((const struct test_btn_ev_iface *)bb)->lpVtbl->add_Click( bb, &clk_h, &clk_tok );
            hr = ((const struct test_feap_statics_iface *)feap_st)->lpVtbl->CreatePeerForElement( feap_st, btn, &peer );
            ok( hr == S_OK && peer != NULL, "CreatePeerForElement hr %#lx peer=%p\n", hr, peer );
            if (peer)
            {
                hr = ((const struct test_ap_iface *)peer)->lpVtbl->GetPattern( peer, 0 /* Invoke */, &invp );
                ok( hr == S_OK && invp != NULL, "GetPattern(Invoke) hr %#lx invp=%p\n", hr, invp );
                if (invp)
                {
                    void *inv_qi = NULL;
                    hr = IUnknown_QueryInterface( (IUnknown *)invp, &IID_IInvokeProvider_t, &inv_qi );
                    ok( hr == S_OK && inv_qi != NULL, "QI IInvokeProvider hr %#lx\n", hr );
                    if (inv_qi)
                    {
                        hr = ((const struct test_invoke_iface *)inv_qi)->lpVtbl->Invoke( inv_qi );
                        ok( hr == S_OK && clk_h.invoke_cnt >= 1,
                            "IInvokeProvider::Invoke should fire Button::Click (hr=%#lx cnt=%ld)\n", hr, clk_h.invoke_cnt );
                        IUnknown_Release( (IUnknown *)inv_qi );
                    }
                    IUnknown_Release( (IUnknown *)invp );
                }
                IUnknown_Release( (IUnknown *)peer );
            }
            ((const struct test_btn_ev_iface *)bb)->lpVtbl->remove_Click( bb, clk_tok );
            IUnknown_Release( (IUnknown *)bb );
        }
    }
    if (feap_st) IUnknown_Release( (IUnknown *)feap_st );
    if (btn) IInspectable_Release( btn );
}

struct tap_test_handler
{
    const void **lpVtbl;
    LONG ref;
    int fired_cnt;
    IUnknown *last_orig_unk;
    boolean set_handled;
};

struct test_tap_args_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *get_PointerDeviceType)(void *, INT32 *);
    HRESULT (WINAPI *get_Handled)(void *, boolean *);
    HRESULT (WINAPI *put_Handled)(void *, boolean);
    HRESULT (WINAPI *GetPosition)(void *, void *, Point *);
};
struct test_tap_args_iface { const struct test_tap_args_vtbl *lpVtbl; };

struct test_routed_args_vtbl
{
    void *pad0_5[6];
    HRESULT (WINAPI *get_OriginalSource)(void *, IInspectable **);
};
struct test_routed_args_iface { const struct test_routed_args_vtbl *lpVtbl; };

static HRESULT WINAPI tap_test_QI( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAgileObject ))
    {
        *out = iface;
        InterlockedIncrement( &((struct tap_test_handler *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI tap_test_AddRef( void *iface ) { return InterlockedIncrement( &((struct tap_test_handler *)iface)->ref ); }
static ULONG WINAPI tap_test_Release( void *iface ) { return InterlockedDecrement( &((struct tap_test_handler *)iface)->ref ); }
static HRESULT WINAPI tap_test_Invoke( void *iface, IInspectable *sender, void *args )
{
    static const GUID IID_ITappedRoutedEventArgs_t = { 0xa099e6be, 0xe624, 0x459a, { 0xbb, 0x1d, 0xe0, 0x5c, 0x73, 0xe2, 0xcc, 0x66 } };
    static const GUID IID_IRoutedEventArgs_t       = { 0x5c985ac6, 0xd802, 0x4b38, { 0xa2, 0x23, 0xbf, 0x07, 0x0c, 0x43, 0xfe, 0xdf } };
    struct tap_test_handler *h = iface;
    void *targs = NULL, *rargs = NULL;

    (void)sender;
    h->fired_cnt++;
    if (h->last_orig_unk) { IUnknown_Release( h->last_orig_unk ); h->last_orig_unk = NULL; }
    if (args && SUCCEEDED( IUnknown_QueryInterface( (IUnknown *)args, &IID_IRoutedEventArgs_t, &rargs ) ) && rargs)
    {
        IInspectable *orig = NULL;
        if (SUCCEEDED( ((const struct test_routed_args_iface *)rargs)->lpVtbl->get_OriginalSource( rargs, &orig ) ) && orig)
        {
            IInspectable_QueryInterface( orig, &IID_IUnknown, (void **)&h->last_orig_unk );
            IInspectable_Release( orig );
        }
        IUnknown_Release( (IUnknown *)rargs );
    }
    if (args && SUCCEEDED( IUnknown_QueryInterface( (IUnknown *)args, &IID_ITappedRoutedEventArgs_t, &targs ) ) && targs)
    {
        if (h->set_handled)
            ((const struct test_tap_args_iface *)targs)->lpVtbl->put_Handled( targs, TRUE );
        IUnknown_Release( (IUnknown *)targs );
    }
    return S_OK;
}
static const void *tap_test_vtbl[] = { tap_test_QI, tap_test_AddRef, tap_test_Release, tap_test_Invoke };

static void test_HitTestAndRoutedBubbling( void )
{
    IActivationFactory *win_af = NULL, *grid_af = NULL, *sp_af = NULL;
    IInspectable *win_statics = NULL, *win = NULL;
    IInspectable *root_obj = NULL, *back_obj = NULL, *front_obj = NULL, *leaf_obj = NULL;
    void *root_fe = NULL, *back_fe = NULL, *front_fe = NULL, *leaf_fe = NULL;
    void *root_ui = NULL, *back_ui = NULL, *front_ui = NULL, *leaf_ui = NULL;
    void *root_panel = NULL, *root_children = NULL, *front_panel = NULL, *front_children = NULL;
    IUnknown *back_unk = NULL, *leaf_unk = NULL;
    ICoreWindow *cw = NULL;
    ICoreWindowInterop *interop = NULL;
    HWND hwnd = NULL;
    HSTRING str;
    HRESULT hr;
    struct tap_test_handler h_root  = { tap_test_vtbl, 1 };
    struct tap_test_handler h_back  = { tap_test_vtbl, 1 };
    struct tap_test_handler h_front = { tap_test_vtbl, 1 };
    struct tap_test_handler h_leaf  = { tap_test_vtbl, 1 };
    EventRegistrationToken tok_root = {0}, tok_back = {0}, tok_front = {0}, tok_leaf = {0};
    struct test_thickness m_back  = { 20.0, 20.0, 0.0, 0.0 };
    struct test_thickness m_front = { 40.0, 40.0, 0.0, 0.0 };
    struct test_thickness m_leaf  = { 10.0, 10.0, 0.0, 0.0 };

    init_user32_procs();

    WindowsCreateString( L"Windows.UI.Xaml.Window", 22, &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&win_af );
    WindowsDeleteString( str );
    if (FAILED(hr)) return;

    hr = IActivationFactory_QueryInterface( win_af, &IID_IWindowStatics_test, (void **)&win_statics );
    IActivationFactory_Release( win_af );
    if (FAILED(hr)) return;

    hr = ((const struct test_window_statics_iface *)win_statics)->lpVtbl->get_Current( win_statics, (void **)&win );
    IInspectable_Release( win_statics );
    if (FAILED(hr) || !win) return;

    ((const struct test_window_iface *)win)->lpVtbl->Activate( win );
    hr = ((const struct test_window_iface *)win)->lpVtbl->get_CoreWindow( win, &cw );
    if (FAILED(hr) || !cw) { IInspectable_Release( win ); return; }

    if (SUCCEEDED(ICoreWindow_QueryInterface( cw, &IID_ICoreWindowInterop, (void **)&interop )) && interop)
    {
        interop->lpVtbl->GetWindowHandle( interop, &hwnd );
        interop->lpVtbl->Release( interop );
    }
    if (!pIsWindow( hwnd )) { ICoreWindow_Release( cw ); IInspectable_Release( win ); return; }

    WindowsCreateString( L"Windows.UI.Xaml.Controls.Grid", 29, &str );
    RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&grid_af );
    WindowsDeleteString( str );
    WindowsCreateString( L"Windows.UI.Xaml.Controls.StackPanel", 35, &str );
    RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&sp_af );
    WindowsDeleteString( str );

    IActivationFactory_ActivateInstance( grid_af, &root_obj );
    IActivationFactory_ActivateInstance( grid_af, &back_obj );
    IActivationFactory_ActivateInstance( grid_af, &front_obj );
    IActivationFactory_ActivateInstance( sp_af, &leaf_obj );
    IActivationFactory_Release( grid_af );
    IActivationFactory_Release( sp_af );

    IInspectable_QueryInterface( back_obj, &IID_IUnknown, (void **)&back_unk );
    IInspectable_QueryInterface( leaf_obj, &IID_IUnknown, (void **)&leaf_unk );
    IInspectable_QueryInterface( root_obj, &IID_IFrameworkElement_test, &root_fe );
    IInspectable_QueryInterface( back_obj, &IID_IFrameworkElement_test, &back_fe );
    IInspectable_QueryInterface( front_obj, &IID_IFrameworkElement_test, &front_fe );
    IInspectable_QueryInterface( leaf_obj, &IID_IFrameworkElement_test, &leaf_fe );

    ((const struct test_fe_iface *)root_fe)->lpVtbl->put_Width( root_fe, 300.0 );
    ((const struct test_fe_iface *)root_fe)->lpVtbl->put_Height( root_fe, 300.0 );
    ((const struct test_fe_iface *)root_fe)->lpVtbl->put_HorizontalAlignment( root_fe, 0 );
    ((const struct test_fe_iface *)root_fe)->lpVtbl->put_VerticalAlignment( root_fe, 0 );

    ((const struct test_fe_iface *)back_fe)->lpVtbl->put_Width( back_fe, 100.0 );
    ((const struct test_fe_iface *)back_fe)->lpVtbl->put_Height( back_fe, 100.0 );
    ((const struct test_fe_iface *)back_fe)->lpVtbl->put_HorizontalAlignment( back_fe, 0 );
    ((const struct test_fe_iface *)back_fe)->lpVtbl->put_VerticalAlignment( back_fe, 0 );
    ((const struct test_fe_iface *)back_fe)->lpVtbl->put_Margin( back_fe, &m_back );

    ((const struct test_fe_iface *)front_fe)->lpVtbl->put_Width( front_fe, 100.0 );
    ((const struct test_fe_iface *)front_fe)->lpVtbl->put_Height( front_fe, 100.0 );
    ((const struct test_fe_iface *)front_fe)->lpVtbl->put_HorizontalAlignment( front_fe, 0 );
    ((const struct test_fe_iface *)front_fe)->lpVtbl->put_VerticalAlignment( front_fe, 0 );
    ((const struct test_fe_iface *)front_fe)->lpVtbl->put_Margin( front_fe, &m_front );

    ((const struct test_fe_iface *)leaf_fe)->lpVtbl->put_Width( leaf_fe, 60.0 );
    ((const struct test_fe_iface *)leaf_fe)->lpVtbl->put_Height( leaf_fe, 60.0 );
    ((const struct test_fe_iface *)leaf_fe)->lpVtbl->put_HorizontalAlignment( leaf_fe, 0 );
    ((const struct test_fe_iface *)leaf_fe)->lpVtbl->put_VerticalAlignment( leaf_fe, 0 );
    ((const struct test_fe_iface *)leaf_fe)->lpVtbl->put_Margin( leaf_fe, &m_leaf );

    IInspectable_QueryInterface( front_obj, &IID_IPanel_test, &front_panel );
    ((const struct test_panel_iface *)front_panel)->lpVtbl->get_Children( front_panel, &front_children );
    ((const struct test_vec_iface *)front_children)->lpVtbl->Append( front_children, leaf_obj );

    IInspectable_QueryInterface( root_obj, &IID_IPanel_test, &root_panel );
    ((const struct test_panel_iface *)root_panel)->lpVtbl->get_Children( root_panel, &root_children );
    ((const struct test_vec_iface *)root_children)->lpVtbl->Append( root_children, back_obj );
    ((const struct test_vec_iface *)root_children)->lpVtbl->Append( root_children, front_obj );

    IInspectable_QueryInterface( root_obj, &IID_IUIElement_test, &root_ui );
    IInspectable_QueryInterface( back_obj, &IID_IUIElement_test, &back_ui );
    IInspectable_QueryInterface( front_obj, &IID_IUIElement_test, &front_ui );
    IInspectable_QueryInterface( leaf_obj, &IID_IUIElement_test, &leaf_ui );

    ((const struct test_ui_iface *)root_ui)->lpVtbl->add_Tapped( root_ui, &h_root, &tok_root );
    ((const struct test_ui_iface *)back_ui)->lpVtbl->add_Tapped( back_ui, &h_back, &tok_back );
    ((const struct test_ui_iface *)front_ui)->lpVtbl->add_Tapped( front_ui, &h_front, &tok_front );
    ((const struct test_ui_iface *)leaf_ui)->lpVtbl->add_Tapped( leaf_ui, &h_leaf, &tok_leaf );

    ((const struct test_window_iface *)win)->lpVtbl->put_Content( win, root_obj );
    pump_messages( hwnd );

    /* 1. Overlap region (60,60): front_grid's leaf wins z-order, bubbles leaf -> front -> root, not back */
    pPostMessageW( hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM( 60, 60 ) );
    pPostMessageW( hwnd, WM_LBUTTONUP, 0, MAKELPARAM( 60, 60 ) );
    pump_messages( hwnd );
    ok( h_leaf.fired_cnt == 1, "expected leaf Tapped 1, got %d\n", h_leaf.fired_cnt );
    ok( h_front.fired_cnt == 1, "expected front Tapped 1, got %d\n", h_front.fired_cnt );
    ok( h_root.fired_cnt == 1, "expected root Tapped 1, got %d\n", h_root.fired_cnt );
    ok( h_back.fired_cnt == 0, "expected back Tapped 0 under front, got %d\n", h_back.fired_cnt );
    ok( h_root.last_orig_unk == leaf_unk, "expected root OriginalSource == leaf (%p vs %p)\n",
        h_root.last_orig_unk, leaf_unk );

    /* 2. Handled=TRUE on front stops bubbling to root */
    h_front.set_handled = TRUE;
    pPostMessageW( hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM( 60, 60 ) );
    pPostMessageW( hwnd, WM_LBUTTONUP, 0, MAKELPARAM( 60, 60 ) );
    pump_messages( hwnd );
    ok( h_leaf.fired_cnt == 2, "expected leaf Tapped 2, got %d\n", h_leaf.fired_cnt );
    ok( h_front.fired_cnt == 2, "expected front Tapped 2, got %d\n", h_front.fired_cnt );
    ok( h_root.fired_cnt == 1, "expected root Tapped still 1 when Handled=TRUE, got %d\n", h_root.fired_cnt );
    ok( h_back.fired_cnt == 0, "expected back Tapped still 0, got %d\n", h_back.fired_cnt );
    h_front.set_handled = FALSE;

    /* 3. Non-overlapped region of back_grid (25,25): hits back_grid and bubbles to root */
    pPostMessageW( hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM( 25, 25 ) );
    pPostMessageW( hwnd, WM_LBUTTONUP, 0, MAKELPARAM( 25, 25 ) );
    pump_messages( hwnd );
    ok( h_back.fired_cnt == 1, "expected back Tapped 1, got %d\n", h_back.fired_cnt );
    ok( h_root.fired_cnt == 2, "expected root Tapped 2, got %d\n", h_root.fired_cnt );
    ok( h_root.last_orig_unk == back_unk, "expected root OriginalSource == back (%p vs %p)\n",
        h_root.last_orig_unk, back_unk );

    /* 4. IsHitTestVisible=FALSE on front_grid passes overlap click through to back_grid */
    ((const struct test_ui_iface *)front_ui)->lpVtbl->put_IsHitTestVisible( front_ui, FALSE );
    pPostMessageW( hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM( 60, 60 ) );
    pPostMessageW( hwnd, WM_LBUTTONUP, 0, MAKELPARAM( 60, 60 ) );
    pump_messages( hwnd );
    ok( h_leaf.fired_cnt == 2, "expected leaf Tapped still 2 when front hit-test invisible, got %d\n", h_leaf.fired_cnt );
    ok( h_front.fired_cnt == 2, "expected front Tapped still 2 when hit-test invisible, got %d\n", h_front.fired_cnt );
    ok( h_back.fired_cnt == 2, "expected back Tapped 2 on pass-through, got %d\n", h_back.fired_cnt );
    ok( h_root.fired_cnt == 3, "expected root Tapped 3 on pass-through, got %d\n", h_root.fired_cnt );

    if (h_root.last_orig_unk) IUnknown_Release( h_root.last_orig_unk );
    if (h_back.last_orig_unk) IUnknown_Release( h_back.last_orig_unk );
    if (h_front.last_orig_unk) IUnknown_Release( h_front.last_orig_unk );
    if (h_leaf.last_orig_unk) IUnknown_Release( h_leaf.last_orig_unk );
    ((const struct test_ui_iface *)root_ui)->lpVtbl->remove_Tapped( root_ui, tok_root );
    ((const struct test_ui_iface *)back_ui)->lpVtbl->remove_Tapped( back_ui, tok_back );
    ((const struct test_ui_iface *)front_ui)->lpVtbl->remove_Tapped( front_ui, tok_front );
    ((const struct test_ui_iface *)leaf_ui)->lpVtbl->remove_Tapped( leaf_ui, tok_leaf );
    ((const struct test_window_iface *)win)->lpVtbl->put_Content( win, NULL );
    IUnknown_Release( (IUnknown *)leaf_ui );
    IUnknown_Release( (IUnknown *)front_ui );
    IUnknown_Release( (IUnknown *)back_ui );
    IUnknown_Release( (IUnknown *)root_ui );
    IUnknown_Release( (IUnknown *)front_children );
    IUnknown_Release( (IUnknown *)front_panel );
    IUnknown_Release( (IUnknown *)root_children );
    IUnknown_Release( (IUnknown *)root_panel );
    IUnknown_Release( (IUnknown *)leaf_fe );
    IUnknown_Release( (IUnknown *)front_fe );
    IUnknown_Release( (IUnknown *)back_fe );
    IUnknown_Release( (IUnknown *)root_fe );
    IUnknown_Release( leaf_unk );
    IUnknown_Release( back_unk );
    IInspectable_Release( leaf_obj );
    IInspectable_Release( front_obj );
    IInspectable_Release( back_obj );
    IInspectable_Release( root_obj );
    ICoreWindow_Release( cw );
    IInspectable_Release( win );
}

/* IFontFamilyFactory derives from IActivationFactory (both the UWP
 * {d5603377} and the WinUI3/camera {52ad7af9} IIDs hit the same face):
 * slot 6 = inherited ActivateInstance(out instance), slot 7 =
 * CreateInstance(HSTRING fontName, outer, inner, out instance).  Camera's
 * XamlTypeInfo calls slot 6 with plain ActivateInstance semantics. */
struct test_ff_factory_vtbl
{
    HRESULT (WINAPI *QueryInterface)(void *, REFIID, void **);
    ULONG (WINAPI *AddRef)(void *);
    ULONG (WINAPI *Release)(void *);
    HRESULT (WINAPI *GetIids)(void *, ULONG *, IID **);
    HRESULT (WINAPI *GetRuntimeClassName)(void *, HSTRING *);
    HRESULT (WINAPI *GetTrustLevel)(void *, TrustLevel *);
    HRESULT (WINAPI *ActivateInstance)(void *, IInspectable **);
    HRESULT (WINAPI *CreateInstanceWithName)(void *, HSTRING, IInspectable *, IInspectable **, void **);
};
struct test_ff_factory_iface { const struct test_ff_factory_vtbl *lpVtbl; };

struct test_ff_vtbl
{
    HRESULT (WINAPI *QueryInterface)(void *, REFIID, void **);
    ULONG (WINAPI *AddRef)(void *);
    ULONG (WINAPI *Release)(void *);
    HRESULT (WINAPI *GetIids)(void *, ULONG *, IID **);
    HRESULT (WINAPI *GetRuntimeClassName)(void *, HSTRING *);
    HRESULT (WINAPI *GetTrustLevel)(void *, TrustLevel *);
    HRESULT (WINAPI *get_Source)(void *, HSTRING *);
};
struct test_ff_iface { const struct test_ff_vtbl *lpVtbl; };

static void test_FontFamily(void)
{
    static const GUID IID_IFontFamily_t = { 0x92467e64, 0xd66a, 0x4cf4, { 0x93, 0x22, 0x3d, 0x23, 0xb3, 0xc0, 0xc3, 0x61 } };
    static const GUID IID_IFontFamilyFactory_t = { 0xd5603377, 0x3dae, 0x4dcd, { 0xaf, 0x09, 0xf9, 0x49, 0x8e, 0x9e, 0xc6, 0x59 } };
    static const GUID IID_IFontFamilyFactory_WinUI3_t = { 0x52ad7af9, 0x37e6, 0x4297, { 0xa2, 0x38, 0x97, 0xfb, 0x6a, 0x40, 0x8d, 0x9e } };
    static const WCHAR * const cases[] = {
        L"Segoe UI, Arial",
        L"SymbolThemeFontFamily",
        L"ms-appx:///Assets/MyFont.ttf#My Bundled Font",
    };
    static const GUID * const factory_iids[] = { &IID_IFontFamilyFactory_t, &IID_IFontFamilyFactory_WinUI3_t };
    struct test_ff_factory_iface *factory = NULL;
    HSTRING cls = NULL;
    HRESULT hr;
    unsigned int i, f;

    WindowsCreateString( L"Windows.UI.Xaml.Media.FontFamily", 32, &cls );

    for (f = 0; f < ARRAY_SIZE(factory_iids); f++)
    {
        factory = NULL;
        hr = RoGetActivationFactory( cls, factory_iids[f], (void **)&factory );
        ok( hr == S_OK && factory != NULL, "iid %u: RoGetActivationFactory(FontFamily) hr %#lx\n", f, hr );
        if (FAILED(hr) || !factory) continue;

        /* slot 6: inherited IActivationFactory::ActivateInstance */
        {
            IInspectable *inst = (void *)0xdeadbeef;
            hr = factory->lpVtbl->ActivateInstance( factory, &inst );
            ok( hr == S_OK && inst != NULL && (ULONG_PTR)inst >= 0x10000,
                "iid %u: ActivateInstance got hr %#lx inst %p\n", f, hr, inst );
            if (SUCCEEDED(hr) && inst)
            {
                struct test_ff_iface *ff2 = NULL;
                HSTRING out_h = NULL;
                const WCHAR *raw;
                hr = ((struct test_ff_iface *)inst)->lpVtbl->QueryInterface( inst, &IID_IFontFamily_t, (void **)&ff2 );
                ok( hr == S_OK && ff2 != NULL, "iid %u: ActivateInstance QI IFontFamily hr %#lx\n", f, hr );
                if (ff2)
                {
                    hr = ff2->lpVtbl->get_Source( ff2, &out_h );
                    ok( hr == S_OK && out_h != NULL, "iid %u: ActivateInstance get_Source hr %#lx\n", f, hr );
                    raw = out_h ? WindowsGetStringRawBuffer( out_h, NULL ) : NULL;
                    ok( raw && raw[0], "iid %u: ActivateInstance Source empty\n", f );
                    if (out_h) WindowsDeleteString( out_h );
                    ff2->lpVtbl->Release( ff2 );
                }
                IUnknown_Release( (IUnknown *)inst );
            }
        }

        /* slot 7: CreateInstance(HSTRING fontName, outer, inner, out) */
        for (i = 0; i < ARRAY_SIZE(cases); i++)
        {
            struct test_ff_iface *ff = NULL;
            HSTRING in_h = NULL, out_h = NULL;
            const WCHAR *raw;

            WindowsCreateString( cases[i], wcslen(cases[i]), &in_h );
            hr = factory->lpVtbl->CreateInstanceWithName( factory, in_h, NULL, NULL, (void **)&ff );
            WindowsDeleteString( in_h );
            ok( hr == S_OK && ff != NULL, "iid %u case %u: CreateInstanceWithName hr %#lx\n", f, i, hr );
            if (ff)
            {
                struct test_ff_iface *ff2 = NULL;
                hr = ff->lpVtbl->QueryInterface( ff, &IID_IFontFamily_t, (void **)&ff2 );
                ok( hr == S_OK && ff2 != NULL, "iid %u case %u: QI IFontFamily hr %#lx\n", f, i, hr );
                if (ff2)
                {
                    hr = ff2->lpVtbl->get_Source( ff2, &out_h );
                    ok( hr == S_OK && out_h != NULL, "iid %u case %u: get_Source hr %#lx\n", f, i, hr );
                    raw = out_h ? WindowsGetStringRawBuffer( out_h, NULL ) : NULL;
                    ok( raw && !wcscmp( raw, cases[i] ), "iid %u case %u: got %s, expected %s\n",
                        f, i, wine_dbgstr_w(raw), wine_dbgstr_w(cases[i]) );
                    if (out_h) WindowsDeleteString( out_h );
                    ff2->lpVtbl->Release( ff2 );
                }
                ff->lpVtbl->Release( ff );
            }
        }

        factory->lpVtbl->Release( factory );
    }

    WindowsDeleteString( cls );
}

/* ==== Custom XAML member collection routing (wall #2: AddToVector failfast) ====
 *
 * The generated IXamlMember.SetValue for collection-typed members routes into
 * the stringly-typed XamlSystemBaseType.AddToVector helper, which throws
 * NotImplementedException when the collection does not cast to
 * IVector<Object>/IMap<Object,Object> (Calculator handles the exception,
 * Clock fail-fasts).  Windows-correct parser behavior: collection members
 * must be appended via the collection's own IVector, never SetValue.
 */

struct test_meta_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
};

/* mock app object exposing IXamlMetadataProvider */
static const GUID test_iid_metadata = { 0xb3765d69, 0x68a5, 0x4b32, { 0x88, 0x61, 0xfd, 0xb9, 0x0c, 0x1f, 0x58, 0x36 } };
static const GUID test_iid_ivector_object = { 0xb32bdca4, 0x5e52, 0x5b27, { 0xbc, 0x5d, 0xd6, 0x6a, 0x1a, 0x26, 0x8c, 0x2a } };

static HRESULT WINAPI test_meta_QI( void *iface, REFIID iid, void **out );
static ULONG WINAPI test_meta_AddRef( void *iface );
static ULONG WINAPI test_meta_Release( void *iface );

struct test_meta { const struct test_meta_vtbl *lpVtbl; LONG ref; };

static const struct test_meta_vtbl test_meta_vtbl =
{
    test_meta_QI,
    test_meta_AddRef,
    test_meta_Release,
};

/* provider vtbl: QI/AddRef/Release + pad + GetXamlTypeByFullName (slot 7) */
struct test_provider_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    void *pad3, *pad4, *pad5, *pad6;
    HRESULT (WINAPI *GetXamlTypeByFullName)( void *, HSTRING, void ** );
};

static HRESULT WINAPI test_provider_GetXamlTypeByFullName( void *iface, HSTRING name, void **type );

struct test_provider { const struct test_provider_vtbl *lpVtbl; LONG ref; };

static const struct test_provider_vtbl test_provider_vtbl =
{
    test_meta_QI,          /* shared QI: answers metadata IID on the provider object */
    test_meta_AddRef,
    test_meta_Release,
    NULL, NULL, NULL, NULL,
    test_provider_GetXamlTypeByFullName,
};

/* owner xaml_type: FullName + GetMember */
struct test_owner_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    void *pad3, *pad4, *pad5, *pad6, *pad7;
    HRESULT (WINAPI *get_FullName)( void *, HSTRING * );
    void *pad9, *pad10, *pad11, *pad12, *pad13, *pad14, *pad15, *pad16, *pad17;
    void *pad18, *pad19;
    HRESULT (WINAPI *GetMember)( void *, HSTRING, void ** );
    void *pad21, *pad22;
};

static HRESULT WINAPI test_type_QI( void *iface, REFIID iid, void **out );
static ULONG WINAPI test_type_AddRef( void *iface );
static ULONG WINAPI test_type_Release( void *iface );
static HRESULT WINAPI test_owner_FullName( void *iface, HSTRING *name );
static HRESULT WINAPI test_owner_GetMember( void *iface, HSTRING name, void **member );

struct test_owner { const struct test_owner_vtbl *lpVtbl; LONG ref; };

static const struct test_owner_vtbl test_owner_vtbl =
{
    test_type_QI, test_type_AddRef, test_type_Release,
    NULL, NULL, NULL, NULL, NULL,
    test_owner_FullName,
    NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
    NULL, NULL,
    test_owner_GetMember,
    NULL, NULL,
};

/* member type: FullName only (a system-collection stub) */
struct test_mtype_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    void *pad3, *pad4, *pad5, *pad6, *pad7;
    HRESULT (WINAPI *get_FullName)( void *, HSTRING * );
};

static HRESULT WINAPI test_mtype_FullName( void *iface, HSTRING *name );

struct test_mtype { const struct test_mtype_vtbl *lpVtbl; LONG ref; };

static const struct test_mtype_vtbl test_mtype_vtbl =
{
    test_type_QI, test_type_AddRef, test_type_Release,
    NULL, NULL, NULL, NULL, NULL,
    test_mtype_FullName,
};

/* member: get_Type + GetValue + SetValue (records use) */
struct test_member_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    void *pad3, *pad4, *pad5;
    void *pad6, *pad7, *pad8, *pad9, *pad10;
    HRESULT (WINAPI *get_Type)( void *, void ** );
    HRESULT (WINAPI *GetValue)( void *, void *, IInspectable ** );
    HRESULT (WINAPI *SetValue)( void *, void *, void * );
};

static HRESULT WINAPI test_member_get_Type( void *iface, void **type );
static HRESULT WINAPI test_member_GetValue( void *iface, void *instance, IInspectable **value );
static HRESULT WINAPI test_member_SetValue( void *iface, void *instance, void *value );

struct test_member { const struct test_member_vtbl *lpVtbl; LONG ref; };

static const struct test_member_vtbl test_member_vtbl =
{
    test_type_QI, test_type_AddRef, test_type_Release,
    NULL, NULL, NULL,
    NULL, NULL, NULL, NULL, NULL,
    test_member_get_Type,
    test_member_GetValue,
    test_member_SetValue,
};

/* collection implementing IVector<Object> with a recording Append */
struct test_coll_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    void *pad3, *pad4, *pad5;
    void *GetAt, *get_Size, *GetView, *IndexOf, *SetAt, *InsertAt, *RemoveAt;
    HRESULT (WINAPI *Append)( void *, void * );
};

static HRESULT WINAPI test_coll_QI( void *iface, REFIID iid, void **out );
static ULONG WINAPI test_coll_AddRef( void *iface );
static ULONG WINAPI test_coll_Release( void *iface );
static HRESULT WINAPI test_coll_Append( void *iface, void *item );

struct test_coll { const struct test_coll_vtbl *lpVtbl; LONG ref; int append_count; IInspectable *last_item; };

static const struct test_coll_vtbl test_coll_vtbl =
{
    test_coll_QI, test_coll_AddRef, test_coll_Release,
    NULL, NULL, NULL,
    NULL, NULL, NULL, NULL, NULL, NULL, NULL,
    test_coll_Append,
};

/* plain item object */
static HRESULT WINAPI test_meta_QI( void *iface, REFIID iid, void **out )
{
    struct test_meta *m = (struct test_meta *)iface;

    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &test_iid_metadata ))
    {
        *out = iface;
        InterlockedIncrement( &m->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI test_meta_AddRef( void *iface )
{
    struct test_meta *m = (struct test_meta *)iface;
    return InterlockedIncrement( &m->ref );
}

static ULONG WINAPI test_meta_Release( void *iface )
{
    struct test_meta *m = (struct test_meta *)iface;
    return InterlockedDecrement( &m->ref );
}

#define TEST_OWNER_POOL_SIZE 256
static struct test_owner g_test_owner_pool[TEST_OWNER_POOL_SIZE];

static HRESULT WINAPI test_provider_GetXamlTypeByFullName( void *iface, HSTRING name, void **type )
{
    const WCHAR *raw = WindowsGetStringRawBuffer( name, NULL );
    const WCHAR *p;
    unsigned int idx = 0;
    struct test_owner *owner;

    for (p = raw; p && *p; p++) idx = idx * 33u + (unsigned int)*p;
    owner = &g_test_owner_pool[idx % TEST_OWNER_POOL_SIZE];
    if (!owner->lpVtbl) owner->lpVtbl = &test_owner_vtbl;
    if (!owner->ref) owner->ref = 1;
    InterlockedIncrement( &owner->ref );

    *type = owner;
    return S_OK;
}

static HRESULT WINAPI test_type_QI( void *iface, REFIID iid, void **out )
{
    struct test_owner *t = (struct test_owner *)iface;

    if (!out) return E_POINTER;
    *out = NULL;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ))
    {
        *out = iface;
        InterlockedIncrement( &t->ref );
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG WINAPI test_type_AddRef( void *iface )
{
    struct test_owner *t = (struct test_owner *)iface;
    return InterlockedIncrement( &t->ref );
}

static ULONG WINAPI test_type_Release( void *iface )
{
    struct test_owner *t = (struct test_owner *)iface;
    return InterlockedDecrement( &t->ref );
}

static HRESULT WINAPI test_owner_FullName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"App.TestControl", 14, name );
}

/* ---- Nullable<T> member dispatch fixtures (declared before the owner so
 * test_owner_GetMember can route to them) ---- */
static BOOL g_nullable_member_mode;
static LONG g_owner_getmember_calls;
static LONG g_member_gettype_calls;
static LONG g_nullable_gettype_calls;

/* mirrors struct xaml_type_vtbl (uwp_types.h): FullName at slot 8,
 * ActivateInstance 18, CreateFromString 19, GetMember 20 */
struct test_nullable_mtype_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    void *pad3, *pad4, *pad5, *pad6, *pad7;
    HRESULT (WINAPI *get_FullName)( void *, HSTRING * );
    void *pad9, *pad10, *pad11, *pad12, *pad13, *pad14, *pad15, *pad16, *pad17;
    HRESULT (WINAPI *ActivateInstance)( void *, IInspectable ** );
    HRESULT (WINAPI *CreateFromString)( void *, HSTRING, void ** );
    HRESULT (WINAPI *GetMember)( void *, HSTRING, void ** );
    HRESULT (WINAPI *AddToVector)( void *, void *, void * );
    HRESULT (WINAPI *AddToMap)( void *, void *, void *, void * );
};

/* mirrors struct xaml_member_vtbl: get_IsAttachable slot 6, get_Type 11,
 * GetValue 12, SetValue 13 */
struct test_nullable_member_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    void *pad3, *pad4, *pad5;
    HRESULT (WINAPI *get_IsAttachable)( void *, boolean * );
    void *pad7, *pad8, *pad9, *pad10;
    HRESULT (WINAPI *get_Type)( void *, void ** );
    HRESULT (WINAPI *GetValue)( void *, void *, IInspectable ** );
    HRESULT (WINAPI *SetValue)( void *, void *, void * );
};

static struct { const struct test_nullable_mtype_vtbl *lpVtbl; LONG ref; } g_nullable_mtype;
static struct { const struct test_nullable_member_vtbl *lpVtbl; LONG ref; } g_nullable_member;

static HRESULT WINAPI test_owner_GetMember( void *iface, HSTRING name, void **member )
{
    static struct test_member mem = { &test_member_vtbl, 1 };

    InterlockedIncrement( &g_owner_getmember_calls );
    if (g_nullable_member_mode)
    {
        *member = &g_nullable_member;
        InterlockedIncrement( &g_nullable_member.ref );
        return S_OK;
    }
    *member = &mem;
    InterlockedIncrement( &mem.ref );
    return S_OK;
}

/* direct-mode: member type is a plain object type and SetValue records —
 * used by the known-prop routing test (SplitView.Content/Pane ids on
 * app-owned types must reach IXamlMember::SetValue) */
static BOOL g_member_direct_mode;
static void *g_member_last_instance;
static void *g_member_last_value;
static LONG g_member_set_calls;

static HRESULT WINAPI test_mtype_FullName( void *iface, HSTRING *name )
{
    if (g_member_direct_mode)
        return WindowsCreateString( L"Windows.UI.Xaml.Controls.SplitView", 33, name );
    return WindowsCreateString( L"Windows.Foundation.Collections.IVector`1<Windows.UI.Xaml.Controls.SettingEntity>", 89, name );
}

static HRESULT WINAPI test_member_get_Type( void *iface, void **type )
{
    static struct test_mtype mtype = { &test_mtype_vtbl, 1 };

    InterlockedIncrement( &g_member_gettype_calls );
    *type = &mtype;
    InterlockedIncrement( &mtype.ref );
    return S_OK;
}

static struct test_coll g_route_coll = { &test_coll_vtbl, 1, 0, NULL };

static HRESULT WINAPI test_member_GetValue( void *iface, void *instance, IInspectable **value )
{
    *value = (IInspectable *)&g_route_coll;
    InterlockedIncrement( &g_route_coll.ref );
    return S_OK;
}

static HRESULT WINAPI test_member_SetValue( void *iface, void *instance, void *value )
{
    /* mirrors the generated implementation: the stringly helper throws
     * NotImplementedException for typed collections, converted to E_NOTIMPL
     * at the COM boundary */
    if (g_member_direct_mode)
    {
        /* the value arrives with the caller's reference; keep it past the
         * dispatch's release like the generated binder does */
        IInspectable_AddRef( (IInspectable *)value );
        g_member_last_instance = instance;
        g_member_last_value = value;
        InterlockedIncrement( &g_member_set_calls );
        return S_OK;
    }
    return E_NOTIMPL;
}

static HRESULT WINAPI test_coll_QI( void *iface, REFIID iid, void **out )
{
    struct test_coll *c = (struct test_coll *)iface;

    if (!out) return E_POINTER;
    *out = NULL;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &test_iid_ivector_object ))
    {
        *out = iface;
        InterlockedIncrement( &c->ref );
        return S_OK;
    }
    return E_NOINTERFACE;
}

static ULONG WINAPI test_coll_AddRef( void *iface )
{
    struct test_coll *c = (struct test_coll *)iface;
    return InterlockedIncrement( &c->ref );
}

static ULONG WINAPI test_coll_Release( void *iface )
{
    struct test_coll *c = (struct test_coll *)iface;
    return InterlockedDecrement( &c->ref );
}

static HRESULT WINAPI test_coll_Append( void *iface, void *item )
{
    struct test_coll *c = (struct test_coll *)iface;

    c->append_count++;
    c->last_item = (IInspectable *)item;
    return S_OK;
}

static void test_CustomMemberCollectionRouting(void)
{
    /* the dll functions are not WINAPI on x86_64; same ABI */
    BOOL (CDECL *p_set_member_obj)( void *, const WCHAR *, const WCHAR *, void *, void * ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    static struct test_meta meta = { &test_meta_vtbl, 1 };
    static struct test_provider provider = { &test_provider_vtbl, 1 };
    struct test_meta item = { &test_meta_vtbl, 1 };
    BOOL routed;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_set_member_obj = (void *)GetProcAddress( hmod, "uwp_set_custom_xaml_member_obj" );
    ok( !!p_set_member_obj, "uwp_set_custom_xaml_member_obj not exported\n" );
    if (!p_set_member_obj) return;

    /* the app object doubles as the metadata provider */
    routed = p_set_member_obj( &provider, L"App.TestControl", L"Items", &meta, &item );
    ok( routed == TRUE,
        "collection member should be appended, not SetValue'd\n" );
    /* the GetValue target collection received the item via Append */
    ok( g_route_coll.append_count == 1, "Append not called, count %d\n", g_route_coll.append_count );
}

/* ---- Nullable<T> member dispatch (observed live: the clock's Toolkit
 * Animation.Duration registers as System.Nullable`1[[System.TimeSpan, ...]];
 * boxing the XBF string raw made the generated binder setter throw
 * ArgumentException("0:0:0.2", "TimeSpan") — 16 E_INVALIDARGs per gate) ---- */
static BOOL g_nullable_member_mode;
static void *g_nullable_last_value;
static LONG g_nullable_set_calls;

static BOOL g_nullable_short_form;   /* 0: the DP-registration bracketed form; 1: the IXamlType short form */

static HRESULT WINAPI test_nullable_mtype_FullName( void *iface, HSTRING *name )
{
    static const WCHAR full[] = L"System.Nullable`1[[System.TimeSpan, System.Private.CoreLib, "
                               L"Version=4.0.0.0, Culture=neutral, PublicKeyToken=b03f5f7f11d50a3a]], "
                               L"System.Private.CoreLib, Version=4.0.0.0";
    static const WCHAR short_form[] = L"System.Nullable`1<TimeSpan>";
    const WCHAR *s = g_nullable_short_form ? short_form : full;
    return WindowsCreateString( s, lstrlenW( s ), name );
}

static HRESULT WINAPI test_nullable_mtype_CreateFromString( void *iface, HSTRING input, void **value )
{
    /* the dispatch requires the slot non-NULL to enter the typed block;
     * the TimeSpan branch never calls it */
    return E_NOTIMPL;
}

static const struct test_nullable_mtype_vtbl test_nullable_mtype_vtbl =
{
    test_type_QI, test_type_AddRef, test_type_Release,
    NULL, NULL, NULL, NULL, NULL,
    test_nullable_mtype_FullName,                                       /* slot 8 */
    NULL, NULL, NULL,NULL, NULL, NULL, NULL, NULL, NULL,
    NULL,                                                               /* ActivateInstance (18) */
    test_nullable_mtype_CreateFromString,                               /* slot 19 */
    NULL, NULL, NULL,                                                   /* GetMember/AddToVector/AddToMap */
};

static HRESULT WINAPI test_nullable_member_get_Type( void *iface, void **type );
static HRESULT WINAPI test_nullable_member_SetValue( void *iface, void *instance, void *value );

static const struct test_nullable_member_vtbl test_nullable_member_vtbl =
{
    test_type_QI, test_type_AddRef, test_type_Release,
    NULL, NULL, NULL,
    NULL,                                                               /* get_IsAttachable (6) */
    NULL, NULL, NULL, NULL,
    test_nullable_member_get_Type,                                      /* slot 11 */
    NULL,                                                               /* GetValue */
    test_nullable_member_SetValue,                                      /* slot 13 */
};

static HRESULT WINAPI test_nullable_member_get_Type( void *iface, void **type )
{
    InterlockedIncrement( &g_nullable_gettype_calls );
    *type = &g_nullable_mtype;
    InterlockedIncrement( &g_nullable_mtype.ref );
    return S_OK;
}

static HRESULT WINAPI test_nullable_member_SetValue( void *iface, void *instance, void *value )
{
    /* mirror the generated setter contract: the value arrives with the
     * caller's reference, AddRef to keep it past the dispatch's release */
    IInspectable_AddRef( (IInspectable *)value );
    g_nullable_last_value = value;
    InterlockedIncrement( &g_nullable_set_calls );
    return S_OK;
}

static void test_CustomMemberNullableTimeSpan(void)
{
    BOOL (CDECL *p_set_member)( void *, const WCHAR *, const WCHAR *, void *, const WCHAR * ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    static struct test_meta meta = { &test_meta_vtbl, 1 };
    static struct test_provider provider = { &test_provider_vtbl, 1 };
    int form;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_set_member = (void *)GetProcAddress( hmod, "uwp_set_custom_xaml_member" );
    ok( !!p_set_member, "uwp_set_custom_xaml_member not exported\n" );
    if (!p_set_member) return;

    g_nullable_mtype.lpVtbl = &test_nullable_mtype_vtbl;
    g_nullable_member.lpVtbl = &test_nullable_member_vtbl;

    for (form = 0; form < 2; form++)
    {
        IPropertyValue *pv = NULL;
        HRESULT hr;
        TimeSpan ts;

        g_nullable_short_form = form;
        g_nullable_member_mode = TRUE;
        g_nullable_last_value = NULL;
        g_nullable_set_calls = 0;
        p_set_member( &provider, L"App.TestControl", L"Duration", &meta, L"0:0:0.2" );
        g_nullable_member_mode = FALSE;

        ok( g_nullable_set_calls == 1, "form %d: SetValue not called, count %d\n",
            form, g_nullable_set_calls );
        if (!g_nullable_set_calls) continue;
        ok( !!g_nullable_last_value, "form %d: no value reached SetValue\n", form );
        hr = IInspectable_QueryInterface( (IInspectable *)g_nullable_last_value,
                                          &IID_IPropertyValue, (void **)&pv );
        ok( hr == S_OK, "form %d: boxed value is not an IPropertyValue, hr %#lx\n", form, hr );
        if (FAILED(hr)) continue;
        hr = IPropertyValue_GetTimeSpan( pv, &ts );
        ok( hr == S_OK, "form %d: GetTimeSpan failed hr %#lx\n", form, hr );
        if (SUCCEEDED(hr))
            ok( ts.Duration == 2000000, "form %d: Duration ticks %ld, expected 2000000\n",
                form, (LONG)ts.Duration );
        IPropertyValue_Release( pv );
        IInspectable_Release( (IInspectable *)g_nullable_last_value );
        g_nullable_last_value = NULL;
    }
}

/* Tier-1 member plan cache: (interned IXamlType pointer, member-name hash)
 * caches the resolved member/member type and dispatch strategy.  A repeat
 * owner.prop must not call GetMember/get_Type again; a new owner type or
 * member name must miss; both Nullable TimeSpan and object SetValue
 * strategies must keep working on cached plans. */
static void test_CustomMemberPlanCache(void)
{
    BOOL (CDECL *p_set_member)( void *, const WCHAR *, const WCHAR *, void *, const WCHAR * ) = NULL;
    BOOL (CDECL *p_set_member_obj)( void *, const WCHAR *, const WCHAR *, void *, void * ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    static struct test_meta meta = { &test_meta_vtbl, 1 };
    static struct test_provider provider = { &test_provider_vtbl, 1 };
    struct test_meta item = { &test_meta_vtbl, 1 };
    LONG before_member, before_type;
    BOOL routed;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_set_member = (void *)GetProcAddress( hmod, "uwp_set_custom_xaml_member" );
    p_set_member_obj = (void *)GetProcAddress( hmod, "uwp_set_custom_xaml_member_obj" );
    ok( !!p_set_member, "uwp_set_custom_xaml_member not exported\n" );
    ok( !!p_set_member_obj, "uwp_set_custom_xaml_member_obj not exported\n" );
    if (!p_set_member || !p_set_member_obj) return;

    /* Nullable<TimeSpan> strategy: first call resolves, second hits cache */
    g_nullable_mtype.lpVtbl = &test_nullable_mtype_vtbl;
    g_nullable_member.lpVtbl = &test_nullable_member_vtbl;
    g_nullable_short_form = 1;
    g_nullable_member_mode = TRUE;
    g_nullable_last_value = NULL;

    before_member = g_owner_getmember_calls;
    before_type = g_nullable_gettype_calls;
    g_nullable_set_calls = 0;
    p_set_member( &provider, L"App.PlanCacheOwner", L"Duration", &meta, L"0:0:0.2" );
    ok( g_nullable_set_calls == 1, "nullable first call SetValue count %ld\n", g_nullable_set_calls );
    ok( g_owner_getmember_calls == before_member + 1, "nullable resolution GetMember calls %ld, expected %ld\n",
        g_owner_getmember_calls, before_member + 1 );
    ok( g_nullable_gettype_calls == before_type + 1, "nullable resolution get_Type calls %ld, expected %ld\n",
        g_nullable_gettype_calls, before_type + 1 );
    if (g_nullable_last_value) IInspectable_Release( (IInspectable *)g_nullable_last_value );
    g_nullable_last_value = NULL;

    before_member = g_owner_getmember_calls;
    before_type = g_nullable_gettype_calls;
    g_nullable_set_calls = 0;
    p_set_member( &provider, L"App.PlanCacheOwner", L"Duration", &meta, L"0:0:0.25" );
    ok( g_nullable_set_calls == 1, "nullable cached call SetValue count %ld\n", g_nullable_set_calls );
    ok( g_owner_getmember_calls == before_member, "plan hit must skip GetMember (%ld -> %ld)\n",
        before_member, g_owner_getmember_calls );
    ok( g_nullable_gettype_calls == before_type, "plan hit must skip get_Type (%ld -> %ld)\n",
        before_type, g_nullable_gettype_calls );
    if (g_nullable_last_value) IInspectable_Release( (IInspectable *)g_nullable_last_value );
    g_nullable_last_value = NULL;
    g_nullable_member_mode = FALSE;

    /* object strategy: first call resolves, repeat hits cache */
    g_member_direct_mode = TRUE;
    before_member = g_owner_getmember_calls;
    before_type = g_member_gettype_calls;
    g_member_set_calls = 0;
    g_member_last_value = NULL;
    routed = p_set_member_obj( &provider, L"App.PlanCacheObjA", L"Content", &meta, &item );
    ok( routed == TRUE, "object first call did not route to SetValue\n" );
    ok( g_member_set_calls == 1, "object first call SetValue count %ld\n", g_member_set_calls );
    ok( g_owner_getmember_calls == before_member + 1 && g_member_gettype_calls == before_type + 1,
        "object resolution calls GetMember %ld get_Type %ld\n",
        g_owner_getmember_calls - before_member, g_member_gettype_calls - before_type );
    if (g_member_last_value) IInspectable_Release( (IInspectable *)g_member_last_value );
    g_member_last_value = NULL;

    before_member = g_owner_getmember_calls;
    before_type = g_member_gettype_calls;
    g_member_set_calls = 0;
    routed = p_set_member_obj( &provider, L"App.PlanCacheObjA", L"Content", &meta, &item );
    ok( routed == TRUE, "object cached call did not route to SetValue\n" );
    ok( g_member_set_calls == 1, "object cached call SetValue count %ld\n", g_member_set_calls );
    ok( g_owner_getmember_calls == before_member && g_member_gettype_calls == before_type,
        "object plan hit must resolve nothing (GetMember %ld get_Type %ld)\n",
        g_owner_getmember_calls - before_member, g_member_gettype_calls - before_type );
    if (g_member_last_value) IInspectable_Release( (IInspectable *)g_member_last_value );
    g_member_last_value = NULL;

    /* a different owner type with the same member name must miss */
    before_member = g_owner_getmember_calls;
    before_type = g_member_gettype_calls;
    g_member_set_calls = 0;
    routed = p_set_member_obj( &provider, L"App.PlanCacheObjB", L"Content", &meta, &item );
    ok( routed == TRUE, "different owner type did not route\n" );
    ok( g_owner_getmember_calls == before_member + 1 && g_member_gettype_calls == before_type + 1,
        "different owner type must miss (GetMember %ld get_Type %ld)\n",
        g_owner_getmember_calls - before_member, g_member_gettype_calls - before_type );
    if (g_member_last_value) IInspectable_Release( (IInspectable *)g_member_last_value );
    g_member_last_value = NULL;

    /* a different member name on the same owner type must miss */
    before_member = g_owner_getmember_calls;
    before_type = g_member_gettype_calls;
    g_member_set_calls = 0;
    routed = p_set_member_obj( &provider, L"App.PlanCacheObjA", L"Pane", &meta, &item );
    ok( routed == TRUE, "different member name did not route\n" );
    ok( g_owner_getmember_calls == before_member + 1 && g_member_gettype_calls == before_type + 1,
        "different member name must miss (GetMember %ld get_Type %ld)\n",
        g_owner_getmember_calls - before_member, g_member_gettype_calls - before_type );
    if (g_member_last_value) IInspectable_Release( (IInspectable *)g_member_last_value );
    g_member_last_value = NULL;

    g_member_direct_mode = FALSE;
}

/* Known-bprop object values on app-provided types must reach the app
 * binder's IXamlMember::SetValue (media shell wall c127: SplitView.Content
 * 0x85bc / SplitView.Pane 0x85c0 object values on MS.Entertainment.UI.Shell.*
 * parents were dropped, leaving the app's content-host slot NULL). */
static void test_KnownPropObjRoutesToSetValue(void)
{
    BOOL (CDECL *p_route)( void *, const WCHAR *, unsigned short, void *, void * ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    static struct test_provider provider = { &test_provider_vtbl, 1 };
    struct test_meta meta = { &test_meta_vtbl, 1 };
    struct test_meta item = { &test_meta_vtbl, 1 };
    BOOL routed;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_route = (void *)GetProcAddress( hmod, "uwp_xbf_route_known_prop" );
    ok( !!p_route, "uwp_xbf_route_known_prop not exported\n" );
    if (!p_route) return;

    g_member_direct_mode = TRUE;
    g_member_last_instance = NULL;
    g_member_last_value = NULL;
    g_member_set_calls = 0;

    /* SplitView.Content (0x85bc) on an app-owned type routes to SetValue */
    routed = p_route( &provider, L"MS.Test.ShellWidget", 0x85bc, &meta, &item );
    ok( routed == TRUE, "SplitView.Content id should route on app-owned type\n" );
    ok( g_member_set_calls == 1, "SetValue not called, count %d\n", g_member_set_calls );
    if (g_member_set_calls == 1)
    {
        ok( (void *)g_member_last_instance == &meta, "wrong SetValue instance\n" );
        ok( (void *)g_member_last_value == &item, "wrong SetValue value\n" );
    }
    IInspectable_Release( (IInspectable *)g_member_last_value );

    /* SplitView.Pane (0x85c0) routes the same way */
    g_member_last_instance = NULL;
    g_member_last_value = NULL;
    g_member_set_calls = 0;
    routed = p_route( &provider, L"MS.Test.ShellWidget", 0x85c0, &meta, &item );
    ok( routed == TRUE, "SplitView.Pane id should route on app-owned type\n" );
    ok( g_member_set_calls == 1, "Pane SetValue not called, count %d\n", g_member_set_calls );
    if (g_member_set_calls == 1)
        IInspectable_Release( (IInspectable *)g_member_last_value );

    /* builtin owners keep the builtin path (no app-binder SetValue) */
    g_member_set_calls = 0;
    routed = p_route( &provider, L"Windows.UI.Xaml.Controls.SplitView", 0x85bc, &meta, &item );
    ok( routed == FALSE, "builtin owner must not route\n" );
    ok( g_member_set_calls == 0, "SetValue called for builtin owner, count %d\n", g_member_set_calls );

    /* unknown builtin id (no name in the table) never routes */
    routed = p_route( &provider, L"MS.Test.ShellWidget", 0x8999, &meta, &item );
    ok( routed == FALSE, "unknown known-prop id must not route\n" );

    /* x:Name is connector-handled, never routed through SetValue */
    routed = p_route( &provider, L"MS.Test.ShellWidget", 0x8192, &meta, &item );
    ok( routed == FALSE, "Name must not route\n" );

    g_member_direct_mode = FALSE;
}

/* Component-root app class recording (media shell wall c128): a component
 * root derives from a builtin base (Page/UserControl), so the wine element
 * carries the base class name while the XBF declares the app class.  The
 * known-prop routing must pick up the recorded app class and deliver
 * builtin-pid object values (UserControl.Content 0x83e7) to the app binder
 * under the real owner type, filling the app's content-host slot. */
static void test_AppClassRootRoutesKnownProp(void)
{
    BOOL (CDECL *p_route)( void *, const WCHAR *, unsigned short, void *, void * ) = NULL;
    BOOL (CDECL *p_record)( void *, const WCHAR * ) = NULL;
    HRESULT (WINAPI *p_create)( const WCHAR *, void ** ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    static struct test_provider provider = { &test_provider_vtbl, 1 };
    struct test_meta meta = { &test_meta_vtbl, 1 };
    struct test_meta item = { &test_meta_vtbl, 1 };
    IInspectable *page = NULL;
    BOOL routed;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_route = (void *)GetProcAddress( hmod, "uwp_xbf_route_known_prop" );
    ok( !!p_route, "uwp_xbf_route_known_prop not exported\n" );
    p_record = (void *)GetProcAddress( hmod, "uwp_xbf_record_app_class" );
    ok( !!p_record, "uwp_xbf_record_app_class not exported\n" );
    p_create = (void *)GetProcAddress( hmod, "uwp_element_create_typed" );
    ok( !!p_create, "uwp_element_create_typed not exported\n" );
    if (!p_route || !p_record || !p_create) return;

    g_member_direct_mode = TRUE;
    g_member_set_calls = 0;

    /* builtin owner with no recorded app class still does not route */
    routed = p_route( &provider, L"Windows.UI.Xaml.Controls.Page", 0x83e7, &meta, &item );
    ok( routed == FALSE, "builtin owner without app class must not route\n" );
    ok( g_member_set_calls == 0, "SetValue called without app class, count %d\n", g_member_set_calls );

    /* create a builtin Page element and record the XBF-declared app class */
    if (FAILED( p_create( L"Windows.UI.Xaml.Controls.Page", (void **)&page ) ) || !page)
    {
        ok( FALSE, "element_create_typed(Page) failed\n" );
        g_member_direct_mode = FALSE;
        return;
    }
    ok( p_record( page, L"MS.Test.ShellPage" ), "record app class failed\n" );

    routed = p_route( &provider, L"Windows.UI.Xaml.Controls.Page", 0x83e7, page, &item );
    ok( routed == TRUE, "Content id on recorded app root must route\n" );
    ok( g_member_set_calls == 1, "SetValue not called, count %d\n", g_member_set_calls );
    if (g_member_set_calls == 1)
    {
        ok( (void *)g_member_last_instance == page, "wrong SetValue instance\n" );
        ok( (void *)g_member_last_value == &item, "wrong SetValue value\n" );
        IInspectable_Release( (IInspectable *)g_member_last_value );
    }

    /* recording a builtin class name is refused */
    ok( p_record( page, L"Windows.UI.Xaml.Controls.Grid" ) == FALSE,
        "builtin class name must be refused\n" );

    IInspectable_Release( page );
    g_member_direct_mode = FALSE;
}

/* First-size semantics on a root-replaced element (clock w132): the app
 * subscribes Page.SizeChanged in code-behind while the XBF op-0x17 root
 * replacement keeps the builtin Page element as the arranged root, so the
 * fire path must raise SizeChanged on the SAME element instance at the
 * first arrange.  Drives element_create_typed + the uwp_test_arrange_root
 * exported hook (no window needed). */
static void test_SizeChangedFiresOnArrangedRoot(void)
{
    static const GUID IID_IFrameworkElement_t = { 0xa391d09b, 0x4a99, 0x4b7c, { 0x9d, 0x8d, 0x6f, 0xa5, 0xd0, 0x1f, 0x6f, 0xbf } };
    HRESULT (WINAPI *p_create)( const WCHAR *, void ** ) = NULL;
    void (CDECL *p_arrange)( void *, const RECT * ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    IInspectable *page = NULL;
    void *fe = NULL;
    struct test_dummy_handler h = { test_dh_vtbl, 1, 0 };
    EventRegistrationToken tok = {0};
    RECT rc = { 0, 0, 800, 600 };
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_create = (void *)GetProcAddress( hmod, "uwp_element_create_typed" );
    ok( !!p_create, "uwp_element_create_typed not exported\n" );
    p_arrange = (void *)GetProcAddress( hmod, "uwp_test_arrange_root" );
    ok( !!p_arrange, "uwp_test_arrange_root not exported\n" );
    if (!p_create || !p_arrange) return;

    hr = p_create( L"Windows.UI.Xaml.Controls.Page", (void **)&page );
    ok( hr == S_OK && page != NULL, "element_create_typed(Page) got hr %#lx\n", hr );
    if (FAILED(hr) || !page) return;

    hr = IInspectable_QueryInterface( page, &IID_IFrameworkElement_t, &fe );
    ok( hr == S_OK && fe != NULL, "QI IFrameworkElement got hr %#lx\n", hr );
    if (FAILED(hr) || !fe)
    {
        IInspectable_Release( page );
        return;
    }

    {
        const struct test_fe_ev_iface *f = (const struct test_fe_ev_iface *)fe;
        hr = f->lpVtbl->add_SizeChanged( fe, &h, &tok );
        ok( hr == S_OK && tok.value != 0, "add_SizeChanged got hr %#lx tok %I64d\n", hr, tok.value );
    }

    /* first arrange must raise the first-size event on the subscribed element */
    p_arrange( page, &rc );
    ok( h.invoke_cnt == 1, "first arrange did not raise SizeChanged, invokes %ld\n", h.invoke_cnt );

    /* re-arrange with the same size must not re-raise (Windows dedups on size) */
    p_arrange( page, &rc );
    ok( h.invoke_cnt == 1, "same-size re-arrange re-raised SizeChanged, invokes %ld\n", h.invoke_cnt );

    /* a real size change must re-raise */
    rc.right = 1024;
    p_arrange( page, &rc );
    ok( h.invoke_cnt == 2, "size change did not re-raise SizeChanged, invokes %ld\n", h.invoke_cnt );

    {
        const struct test_fe_ev_iface *f = (const struct test_fe_ev_iface *)fe;
        hr = f->lpVtbl->remove_SizeChanged( fe, tok );
        ok( hr == S_OK, "remove_SizeChanged got hr %#lx\n", hr );
    }

    IUnknown_Release( (IUnknown *)fe );
    IInspectable_Release( page );
}

/* ---- TwoPaneView pane slots (clock w130): the app XAML sets
 * TwoPaneView.Pane1/Pane2 through the app binder's IXamlMember::SetValue,
 * which lands on the generated member and stores nothing wine-side — the
 * layout engine then finds no pane subtrees and the view renders empty.
 * The obj member dispatch must mirror the framework DP engine: Pane1 fills
 * the element content slot, Pane2 the pane slot, so arrange/paint reach the
 * pane subtrees. ---- */
static void test_RdThemeFallbackProbe(void)
{
    int (CDECL *p_probe)( const WCHAR *, int, UINT32 * ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    UINT32 argb = 0;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_probe = (void *)GetProcAddress( hmod, "uwp_rd_probe_key" );
    ok( !!p_probe, "uwp_rd_probe_key not exported\n" );
    if (!p_probe) return;

    /* seeded fallback: ApplicationPageBackgroundThemeBrush in both themes */
    ok( p_probe( L"ApplicationPageBackgroundThemeBrush", 0, &argb ) == 1,
        "fallback dark ApplicationPageBackgroundThemeBrush missing\n" );
    ok( p_probe( L"ApplicationPageBackgroundThemeBrush", 1, &argb ) == 1,
        "fallback light ApplicationPageBackgroundThemeBrush missing\n" );

    /* standard SystemControl foreground family: Base* brushes map to the
     * SystemBase*Color values in both themes (themeresources.xaml) */
    ok( p_probe( L"SystemControlForegroundBaseHighBrush", 0, &argb ) == 1,
        "fallback dark SystemControlForegroundBaseHighBrush missing\n" );
    ok( p_probe( L"SystemControlForegroundBaseHighBrush", 1, &argb ) == 1,
        "fallback light SystemControlForegroundBaseHighBrush missing\n" );
    ok( p_probe( L"SystemControlForegroundBaseMediumHighBrush", 0, &argb ) == 1,
        "fallback dark SystemControlForegroundBaseMediumHighBrush missing\n" );
    ok( p_probe( L"SystemControlForegroundBaseMediumBrush", 1, &argb ) == 1,
        "fallback light SystemControlForegroundBaseMediumBrush missing\n" );
    ok( p_probe( L"SystemControlForegroundBaseMediumLowBrush", 0, &argb ) == 1,
        "fallback dark SystemControlForegroundBaseMediumLowBrush missing\n" );
    ok( p_probe( L"SystemControlForegroundBaseLowBrush", 1, &argb ) == 1,
        "fallback light SystemControlForegroundBaseLowBrush missing\n" );
    ok( p_probe( L"SystemControlTransparentBrush", 0, &argb ) == 1,
        "fallback dark SystemControlTransparentBrush missing\n" );

    /* a key nobody seeds must still miss */
    ok( p_probe( L"NoSuchResourceKeyXYZ", 0, &argb ) == 0,
        "nonexistent key unexpectedly found\n" );
}

static void test_TwoPaneViewPaneSlots(void)
{
    BOOL (CDECL *p_set_member_obj)( void *, const WCHAR *, const WCHAR *, void *, void * ) = NULL;
    HRESULT (CDECL *p_slot)( void *, const WCHAR *, void ** ) = NULL;
    HRESULT (WINAPI *p_create)( const WCHAR *, void ** ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    static struct test_provider provider = { &test_provider_vtbl, 1 };
    struct test_meta pane1 = { &test_meta_vtbl, 1 };
    struct test_meta pane2 = { &test_meta_vtbl, 1 };
    IInspectable *tpv = NULL, *out = NULL;
    BOOL routed;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_set_member_obj = (void *)GetProcAddress( hmod, "uwp_set_custom_xaml_member_obj" );
    ok( !!p_set_member_obj, "uwp_set_custom_xaml_member_obj not exported\n" );
    p_create = (void *)GetProcAddress( hmod, "uwp_element_create_typed" );
    ok( !!p_create, "uwp_element_create_typed not exported\n" );
    p_slot = (void *)GetProcAddress( hmod, "uwp_two_pane_slot" );
    ok( !!p_slot, "uwp_two_pane_slot not exported\n" );
    if (!p_set_member_obj || !p_create || !p_slot) return;

    g_member_direct_mode = TRUE;
    g_member_set_calls = 0;

    if (FAILED( p_create( L"Microsoft.UI.Xaml.Controls.TwoPaneView", (void **)&tpv ) ) || !tpv)
    {
        ok( FALSE, "element_create_typed(TwoPaneView) failed\n" );
        g_member_direct_mode = FALSE;
        return;
    }

    routed = p_set_member_obj( &provider, L"Microsoft.UI.Xaml.Controls.TwoPaneView", L"Pane1", tpv, &pane1 );
    ok( routed == TRUE, "Pane1 member dispatch failed\n" );
    ok( g_member_set_calls == 1, "Pane1 SetValue not called, count %d\n", g_member_set_calls );

    routed = p_set_member_obj( &provider, L"Microsoft.UI.Xaml.Controls.TwoPaneView", L"Pane2", tpv, &pane2 );
    ok( routed == TRUE, "Pane2 member dispatch failed\n" );

    out = NULL;
    ok( p_slot( tpv, L"Pane1", (void **)&out ) == S_OK && out == (void *)&pane1,
        "Pane1 slot did not receive the pane value\n" );
    if (out) IInspectable_Release( out );
    out = NULL;
    ok( p_slot( tpv, L"Pane2", (void **)&out ) == S_OK && out == (void *)&pane2,
        "Pane2 slot did not receive the pane value\n" );
    if (out) IInspectable_Release( out );

    IInspectable_Release( tpv );
    g_member_direct_mode = FALSE;
}

/* ---- .NET Native null-interface sentinel (observed live: a UWP app's
 * generated Application.add_Suspending stub marshals a null handler as
 * (void *)1 and passes a sentinel token-out as (void *)1 too; registry_add
 * must no-op instead of dereferencing 1 and failing fast) ---- */
static void test_EventRegistryNullSentinel( void )
{
    static const GUID IID_IApplication_t = { 0x74b861a1, 0x7487, 0x46a9, { 0x9a, 0x6e, 0xc7, 0x8b, 0x51, 0x27, 0x26, 0xc5 } };
    typedef HRESULT (WINAPI *add_Suspending_t)( void *, void *, EventRegistrationToken * );
    /* Windows.UI.Xaml.IApplication vtbl order: get/put Resources,
     * add/remove UnhandledException, add/remove Suspending, add/remove
     * Resuming, Exit — after the IInspectable slots. */
    IActivationFactory *factory = NULL;
    IInspectable *app = NULL, *iapp = NULL;
    HSTRING str;
    HRESULT hr;
    struct test_dummy_handler h = { test_dh_vtbl, 1, 0 };
    EventRegistrationToken tok = { 12345 };
    add_Suspending_t add_susp;

    /* level 1: registry_add via the projected Application.add_Suspending */
    hr = WindowsCreateString( L"Windows.UI.Xaml.Application", 27, &str );
    ok( hr == S_OK, "WindowsCreateString failed, hr %#lx\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    if (FAILED(hr) || !factory)
    {
        win_skip( "Application activation factory unavailable (hr %#lx)\n", hr );
        return;
    }
    hr = IActivationFactory_ActivateInstance( factory, &app );
    IActivationFactory_Release( factory );
    if (FAILED(hr) || !app)
    {
        win_skip( "Application activation unavailable (hr %#lx)\n", hr );
        return;
    }
    hr = IInspectable_QueryInterface( app, &IID_IApplication_t, (void **)&iapp );
    ok( hr == S_OK, "QI IApplication got hr %#lx\n", hr );
    if (SUCCEEDED(hr))
    {
        void *iface = (void *)iapp;
        void **obj = (void **)iface;
        const void **vt = (const void **)obj[0];
        add_susp = (add_Suspending_t)vt[10];

        hr = add_susp( iface, (void *)1, &tok );
        ok( hr == S_OK, "add_Suspending(null-sentinel handler) got hr %#lx\n", hr );
        ok( tok.value == 0, "null-sentinel add must leave a zero token, got %I64d\n", tok.value );
        /* a sentinel token-out cannot report the token back, but the
         * registration itself is real Windows behavior: the handler is
         * registered and AddRef'd */
        hr = add_susp( iface, &h, (EventRegistrationToken *)1 );
        ok( hr == S_OK, "add_Suspending(sentinel token-out) got hr %#lx\n", hr );
        ok( h.ref == 2, "sentinel token-out add registers the handler, ref=%ld\n", h.ref );
        tok.value = 0;
        hr = add_susp( iface, &h, &tok );
        ok( hr == S_OK && tok.value != 0 && h.ref == 3, "real add got hr %#lx tok %I64d ref %ld\n", hr, tok.value, h.ref );
        IUnknown_Release( (IUnknown *)iface );
    }
    IInspectable_Release( app );
}

static void test_DispatcherTimerProjectionLayout(void)
{
    static const WCHAR *timer_name = L"Windows.UI.Xaml.DispatcherTimer";
    /* IDispatcherTimer as the Clock app's projection drives it: Interval(6,7),
     * bool pair(8,9), IsRunning(10), Start(11), Stop(12), add_Tick(13),
     * remove_Tick(14). */
    static const GUID IID_IDispatcherTimer_local =
        { 0xd160ce46, 0xcd22, 0x4f5f, { 0x8c, 0x97, 0x40, 0xe6, 0x1d, 0xa3, 0xe2, 0xdc } };
    struct test_timer_vtbl
    {
        void *pad0[6];
        HRESULT (WINAPI *get_Interval)( void *, INT64 * );
        HRESULT (WINAPI *put_Interval)( void *, INT64 );
        HRESULT (WINAPI *get_IsEnabled)( void *, boolean * );
        HRESULT (WINAPI *put_IsEnabled)( void *, boolean );
        HRESULT (WINAPI *get_IsRunning)( void *, boolean * );
        HRESULT (WINAPI *Start)( void * );
        HRESULT (WINAPI *Stop)( void * );
        HRESULT (WINAPI *add_Tick)( void *, void *, EventRegistrationToken * );
        HRESULT (WINAPI *remove_Tick)( void *, EventRegistrationToken );
    };
    const struct test_timer_vtbl *timer_vtbl;
    IActivationFactory *factory = (void *)0xdeadbeef;
    IInspectable *inst = (void *)0xdeadbeef;
    void *timer = (void *)0xdeadbeef;
    struct test_dummy_handler handler = { test_dh_vtbl, 0, 0 };
    EventRegistrationToken tok = {0};
    boolean running;
    HSTRING str;
    HRESULT hr;
    DWORD deadline;
    MSG msg;
    INT64 interval;

    hr = WindowsCreateString( timer_name, wcslen( timer_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    if (hr != S_OK) return;

    hr = IActivationFactory_ActivateInstance( factory, &inst );
    ok( hr == S_OK, "ActivateInstance got hr %#lx.\n", hr );
    if (hr != S_OK) { IActivationFactory_Release( factory ); return; }

    hr = IInspectable_QueryInterface( inst, &IID_IDispatcherTimer_local, &timer );
    ok( hr == S_OK, "QI IDispatcherTimer got hr %#lx.\n", hr );
    if (hr != S_OK) { IInspectable_Release( inst ); IActivationFactory_Release( factory ); return; }

    timer_vtbl = *(const struct test_timer_vtbl **)timer;

    /* slot 10 is the IsRunning getter: it must write the out value and must
     * not start the timer as a side effect */
    running = 0xAA;
    hr = timer_vtbl->get_IsRunning( timer, &running );
    ok( hr == S_OK, "get_IsRunning got hr %#lx.\n", hr );
    ok( running == FALSE, "get_IsRunning wrote %d.\n", running );

    hr = timer_vtbl->put_Interval( timer, 500000 /* 50 ms */ );
    ok( hr == S_OK, "put_Interval got hr %#lx.\n", hr );
    hr = timer_vtbl->get_Interval( timer, &interval );
    ok( hr == S_OK && interval == 500000, "get_Interval got hr %#lx interval %s.\n",
        hr, wine_dbgstr_longlong( interval ) );

    /* slot 13 is add_Tick: it must actually register the handler */
    hr = timer_vtbl->add_Tick( timer, &handler, &tok );
    ok( hr == S_OK, "add_Tick got hr %#lx.\n", hr );
    ok( tok.value != 0, "add_Tick did not register the handler, token %I64d.\n", tok.value );
    ok( handler.ref >= 1, "add_Tick did not AddRef the handler, ref %ld.\n", handler.ref );

    hr = timer_vtbl->Start( timer );
    ok( hr == S_OK, "Start got hr %#lx.\n", hr );

    running = 0xAA;
    hr = timer_vtbl->get_IsRunning( timer, &running );
    ok( hr == S_OK && running == TRUE, "get_IsRunning after Start got hr %#lx value %d.\n", hr, running );

    deadline = GetTickCount() + 1000;
    while (handler.invoke_cnt == 0 && GetTickCount() < deadline)
    {
        while (PeekMessageW( &msg, NULL, 0, 0, PM_REMOVE ))
        {
            TranslateMessage( &msg );
            DispatchMessageW( &msg );
        }
        Sleep( 10 );
    }
    ok( handler.invoke_cnt >= 1, "timer never ticked, invokes %ld.\n", handler.invoke_cnt );

    hr = timer_vtbl->Stop( timer );
    ok( hr == S_OK, "Stop got hr %#lx.\n", hr );
    running = 0xAA;
    hr = timer_vtbl->get_IsRunning( timer, &running );
    ok( hr == S_OK && running == FALSE, "get_IsRunning after Stop got hr %#lx value %d.\n", hr, running );

    hr = timer_vtbl->remove_Tick( timer, tok );
    ok( hr == S_OK, "remove_Tick got hr %#lx.\n", hr );

    IUnknown_Release( (IUnknown *)timer );
    IInspectable_Release( inst );
    IActivationFactory_Release( factory );
}

/* GetRuntimeClassName must serve the real class name on EVERY face, not just
 * the IInspectable base.  The IUIElement face (+0x40) and the
 * IDependencyObject face (+0x58) carry vtbls whose slot 4 dispatched the raw
 * base mapper (impl_from_element on a face pointer), so the app read a
 * class_name pointer from past the struct end (WA ucrtbase+0x48cd8 wcslen(3)
 * AV during MainWindow tree build).  Drives element_create_typed (exported
 * test hook) because the caps probe keeps the test process on the UWP
 * factory path, which never hands out these winui faces. */
static void test_ElementFaceRuntimeClassName(void)
{
    static const GUID IID_IUIElement_WinUI_t =
        { 0xc3c01020, 0x320c, 0x5cf6, { 0x9d, 0x24, 0xd3, 0x96, 0xbb, 0xfa, 0x4d, 0x8b } };
    static const GUID IID_IDependencyObject_WinUI_t =
        { 0xe7beaee7, 0x160e, 0x50f7, { 0x87, 0x89, 0xd6, 0x34, 0x63, 0xf9, 0x79, 0xfa } };
    static const WCHAR cls[] = L"Microsoft.UI.Xaml.Controls.ContentControl";
    struct test_face_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    };
    HRESULT (WINAPI *element_create_typed)( const WCHAR *, void ** );
    HMODULE mod;
    IInspectable *inst = (void *)0xdeadbeef;
    HSTRING name = (void *)0xdeadbeef;
    unsigned int len = 0xdeadbeef, f;
    const WCHAR *buf;
    HRESULT hr;

    mod = LoadLibraryA( "windows.ui.xaml.dll" );
    ok( !!mod, "windows.ui.xaml.dll not loaded\n" );
    if (!mod) return;
    element_create_typed = (void *)(ULONG_PTR)GetProcAddress( mod, "element_create_typed" );
    ok( !!element_create_typed, "element_create_typed not exported\n" );
    if (!element_create_typed) { FreeLibrary( mod ); return; }

    hr = element_create_typed( cls, (void **)&inst );
    ok( hr == S_OK && inst != NULL && (ULONG_PTR)inst >= 0x10000,
        "element_create_typed hr %#lx inst %p\n", hr, inst );
    FreeLibrary( mod );
    if (hr != S_OK || !inst || (ULONG_PTR)inst < 0x10000) return;

    for (f = 0; f < 2; f++)
    {
        const GUID *iid = f ? &IID_IDependencyObject_WinUI_t : &IID_IUIElement_WinUI_t;
        void *face = (void *)0xdeadbeef;
        const struct test_face_vtbl *v;

        hr = IInspectable_QueryInterface( inst, iid, &face );
        ok( hr == S_OK && face != NULL && (ULONG_PTR)face >= 0x10000,
            "%u: face QI hr %#lx face %p\n", f, hr, face );
        if (hr != S_OK || !face || (ULONG_PTR)face < 0x10000) continue;

        v = *(const struct test_face_vtbl **)face;
        name = (void *)0xdeadbeef;
        hr = v->GetRuntimeClassName( face, &name );
        ok( hr == S_OK, "%u: GetRuntimeClassName hr %#lx\n", f, hr );
        if (hr == S_OK)
        {
            buf = WindowsGetStringRawBuffer( name, &len );
            ok( len == wcslen( cls ) && buf && !wcscmp( buf, cls ),
                "%u: face class name %s len %u (expected %s)\n",
                f, wine_dbgstr_w( buf ), len, wine_dbgstr_w( cls ) );
            WindowsDeleteString( name );
        }
        IUnknown_Release( (IUnknown *)face );
    }

    IInspectable_Release( inst );
}

/* WinUI3 XBF binds Viewbox.Child through the {510683e8} IViewbox face
 * (uwp_vb_vtbl).  put_Child must resolve the FACE pointer back to its
 * element; an unresolvable face must fall out as E_NOINTERFACE / NULL,
 * never recurse.  When the face vtable is missing from the vtbl->offset
 * map, resolution falls through to the SELF-identity QI probe and
 * uwp_sub_QueryInterface re-enters uwp_elem_from_any on the same
 * unresolved face: unbounded recursion, stack overflow inside XBF
 * Connect(cid=3) (WhatsApp MainWindow Viewbox). */
static void test_ViewboxFacePutChild(void)
{
    static const GUID IID_IViewbox_t =
        { 0x510683e8, 0xd0fe, 0x5ef4, { 0x85, 0xbd, 0xe1, 0x13, 0x10, 0x76, 0xac, 0x22 } };
    struct test_vb_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, DWORD * );
        HRESULT (WINAPI *get_Child)( void *, void ** );
        HRESULT (WINAPI *put_Child)( void *, void * );
    };
    HRESULT (WINAPI *uwp_element_create_typed)( const WCHAR *, void ** );
    const struct test_vb_vtbl *v;
    HMODULE mod;
    IInspectable *vb_inst = (void *)0xdeadbeef;
    IInspectable *child_inst = (void *)0xdeadbeef;
    void *face = (void *)0xdeadbeef;
    void *out = (void *)0xdeadbeef;
    HRESULT hr;

    mod = LoadLibraryA( "windows.ui.xaml.dll" );
    ok( !!mod, "windows.ui.xaml.dll not loaded\n" );
    if (!mod) return;
    uwp_element_create_typed = (void *)(ULONG_PTR)GetProcAddress( mod, "uwp_element_create_typed" );
    ok( !!uwp_element_create_typed, "uwp_element_create_typed not exported\n" );
    if (!uwp_element_create_typed) { FreeLibrary( mod ); return; }

    hr = uwp_element_create_typed( L"Microsoft.UI.Xaml.Controls.Viewbox", (void **)&vb_inst );
    ok( hr == S_OK && vb_inst != NULL && (ULONG_PTR)vb_inst >= 0x10000,
        "Viewbox create hr %#lx inst %p\n", hr, vb_inst );
    if (hr != S_OK || !vb_inst || (ULONG_PTR)vb_inst < 0x10000) { FreeLibrary( mod ); return; }

    hr = uwp_element_create_typed( L"Microsoft.UI.Xaml.Controls.Border", (void **)&child_inst );
    ok( hr == S_OK && child_inst != NULL && (ULONG_PTR)child_inst >= 0x10000,
        "Border create hr %#lx inst %p\n", hr, child_inst );
    if (hr != S_OK || !child_inst || (ULONG_PTR)child_inst < 0x10000) { FreeLibrary( mod ); IInspectable_Release( vb_inst ); return; }

    hr = IInspectable_QueryInterface( vb_inst, &IID_IViewbox_t, &face );
    ok( hr == S_OK && face != NULL && (ULONG_PTR)face >= 0x10000,
        "IViewbox face QI hr %#lx face %p\n", hr, face );
    if (hr == S_OK && face && (ULONG_PTR)face >= 0x10000)
    {
        v = *(const struct test_vb_vtbl **)face;
        hr = v->put_Child( face, child_inst );
        ok( hr == S_OK, "put_Child hr %#lx\n", hr );
        out = (void *)0xdeadbeef;
        hr = v->get_Child( face, &out );
        ok( hr == S_OK && out == (void *)child_inst,
            "get_Child hr %#lx out %p (expected %p)\n", hr, out, child_inst );
        IUnknown_Release( (IUnknown *)face );
    }

    IInspectable_Release( child_inst );
    IInspectable_Release( vb_inst );
    FreeLibrary( mod );
}

/* App-generated XamlTypeInfo ActivateInstance() resolves a user control's
 * base instance through the base class's composable factory interface
 * (ISliderFactory et al: CreateInstance(outer, inner, instance) at slot 6;
 * IToggleSwitchFactory derives from IActivationFactory, so its slot 6 is the
 * inherited ActivateInstance and CreateInstance moves to slot 7). */
static void test_ControlComposableFactories(void)
{
    static const struct
    {
        const WCHAR *cls;
        GUID iid;
    } factories[] =
    {
        { L"Windows.UI.Xaml.Controls.Slider",       { 0x03a67b37, 0xc7bf, 0x437c, { 0x84, 0x8f, 0x8c, 0xb5, 0xb7, 0x53, 0xea, 0xb4 } } },
        { L"Windows.UI.Xaml.Controls.ToggleSwitch", { 0x1d37147f, 0x97df, 0x4226, { 0x92, 0xca, 0xdd, 0xf4, 0x53, 0xd7, 0xfd, 0x5a } } },
        { L"Windows.UI.Xaml.Controls.ItemsControl", { 0xf7bbc359, 0xf8fd, 0x471c, { 0xbc, 0xb2, 0x2c, 0x74, 0xbe, 0x8e, 0xbf, 0x8c } } },
        { L"Windows.UI.Xaml.Controls.ContentPresenter", { 0x3339d4f7, 0x4815, 0x44c4, { 0x9f, 0x76, 0x68, 0xc8, 0x38, 0x80, 0xef, 0x10 } } },
        /* ZuneMusic: the app-generated XamlTypeInfo helper for
         * MS.Entertainment.UI.Shell.SwipeToOpenSplitView (a SplitView
         * subclass) asks the base SplitView factory for this IID and calls
         * slot 6 with CreateInstance(outer, inner, instance) semantics
         * (GetActivationFactoryByPCWSTR evidence in Music.UI.exe). */
        { L"Windows.UI.Xaml.Controls.SplitView",    { 0xf101773a, 0x084e, 0x4fb9, { 0x84, 0x42, 0x63, 0x22, 0x1b, 0x44, 0x53, 0x3f } } },
    };
    struct test_comp_factory_vtbl
    {
        void *pad[6];
        HRESULT (WINAPI *CreateInstance)( void *, IInspectable *, IInspectable **, void ** );
    };
    struct test_comp_act_factory_vtbl
    {
        void *pad[6];
        HRESULT (WINAPI *ActivateInstance)( void *, IInspectable ** );
        HRESULT (WINAPI *CreateInstance)( void *, IInspectable *, IInspectable **, void ** );
    };
    const struct test_comp_factory_vtbl *comp;
    const struct test_comp_act_factory_vtbl *comp_act;
    IActivationFactory *factory = (void *)0xdeadbeef;
    IInspectable *inner = (void *)0xdeadbeef;
    void *instance = (void *)0xdeadbeef;
    void *face = (void *)0xdeadbeef;
    HSTRING str;
    HRESULT hr;
    unsigned int i;

    for (i = 0; i < ARRAY_SIZE( factories ); i++)
    {
        /* IToggleSwitchFactory {1d37147f} and IContentPresenterFactory
         * {18c2893b} derive from IActivationFactory: slot 6 = inherited
         * ActivateInstance, slot 7 = CreateInstance (camera evidence). */
        BOOL act_derived = (factories[i].iid.Data1 == 0x1d37147f ||
                            factories[i].iid.Data1 == 0x3339d4f7);

        hr = WindowsCreateString( factories[i].cls, wcslen( factories[i].cls ), &str );
        ok( hr == S_OK, "%u: got hr %#lx.\n", i, hr );
        hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
        WindowsDeleteString( str );
        ok( hr == S_OK, "%u %s: got hr %#lx.\n", i, wine_dbgstr_w( factories[i].cls ), hr );
        if (hr != S_OK) continue;

        hr = IActivationFactory_QueryInterface( factory, &factories[i].iid, &face );
        ok( hr == S_OK, "%u %s: composable factory QI got hr %#lx.\n",
            i, wine_dbgstr_w( factories[i].cls ), hr );
        if (hr != S_OK) { IActivationFactory_Release( factory ); continue; }

        if (act_derived)
        {
            /* slot 6 = inherited IActivationFactory::ActivateInstance(instance),
             * slot 7 = CreateInstance(outer, inner, instance). */
            comp_act = *(const struct test_comp_act_factory_vtbl **)face;
            instance = (void *)0xdeadbeef;
            hr = comp_act->ActivateInstance( face, (IInspectable **)&instance );
            ok( hr == S_OK, "%u %s: ActivateInstance got hr %#lx.\n",
                i, wine_dbgstr_w( factories[i].cls ), hr );
            ok( instance != NULL && (ULONG_PTR)instance >= 0x10000,
                "%u %s: ActivateInstance returned %p.\n", i, wine_dbgstr_w( factories[i].cls ), instance );
            if (SUCCEEDED( hr ) && instance) IUnknown_Release( (IUnknown *)instance );

            inner = (void *)0xdeadbeef;
            instance = (void *)0xdeadbeef;
            hr = comp_act->CreateInstance( face, NULL, &inner, &instance );
        }
        else
        {
            comp = *(const struct test_comp_factory_vtbl **)face;
            inner = (void *)0xdeadbeef;
            instance = (void *)0xdeadbeef;
            hr = comp->CreateInstance( face, NULL, &inner, &instance );
        }
        ok( hr == S_OK, "%u %s: CreateInstance got hr %#lx.\n",
            i, wine_dbgstr_w( factories[i].cls ), hr );
        ok( instance != NULL && (ULONG_PTR)instance >= 0x10000,
            "%u %s: CreateInstance returned %p.\n", i, wine_dbgstr_w( factories[i].cls ), instance );

        if (SUCCEEDED( hr ) && instance) IUnknown_Release( (IUnknown *)instance );
        IUnknown_Release( (IUnknown *)face );
        IActivationFactory_Release( factory );
    }
}

/* Aggregated composable CreateInstance(outer, inner, instance): the inner's
 * IUnknown must delegate to the app's outer object; the returned non-delegating
 * `inner` must not. */
struct test_agg_outer
{
    IInspectable IInspectable_iface;
    LONG ref;
    unsigned int addref_cnt, release_cnt, qi_cnt;
};

static const GUID IID_test_agg_outer_only = { 0x6d6f6d61, 0x6767, 0x6167, { 0x65, 0x6f, 0x6e, 0x6c, 0x79, 0x21, 0x21, 0x21 } };

static HRESULT WINAPI test_agg_outer_QI( IInspectable *iface, REFIID iid, void **out )
{
    struct test_agg_outer *o = CONTAINING_RECORD( iface, struct test_agg_outer, IInspectable_iface );
    o->qi_cnt++;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_test_agg_outer_only ))
    {
        *out = &o->IInspectable_iface;
        InterlockedIncrement( &o->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI test_agg_outer_AddRef( IInspectable *iface )
{
    struct test_agg_outer *o = CONTAINING_RECORD( iface, struct test_agg_outer, IInspectable_iface );
    o->addref_cnt++;
    return InterlockedIncrement( &o->ref );
}
static ULONG WINAPI test_agg_outer_Release( IInspectable *iface )
{
    struct test_agg_outer *o = CONTAINING_RECORD( iface, struct test_agg_outer, IInspectable_iface );
    o->release_cnt++;
    return InterlockedDecrement( &o->ref );
}
static HRESULT WINAPI test_agg_outer_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    (void)iface;
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI test_agg_outer_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    (void)iface;
    return WindowsCreateString( L"test.agg.outer", 13, name );
}
static HRESULT WINAPI test_agg_outer_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    (void)iface;
    if (level) *level = BaseTrust;
    return S_OK;
}
static const IInspectableVtbl test_agg_outer_vtbl =
{
    test_agg_outer_QI,
    test_agg_outer_AddRef,
    test_agg_outer_Release,
    test_agg_outer_GetIids,
    test_agg_outer_GetRuntimeClassName,
    test_agg_outer_GetTrustLevel,
};

static void test_ComposableFactoryAggregation(void)
{
    static const GUID IID_ToggleSwitchFactory = { 0x1d37147f, 0x97df, 0x4226, { 0x92, 0xca, 0xdd, 0xf4, 0x53, 0xd7, 0xfd, 0x5a } };
    struct test_comp_act_factory_vtbl
    {
        void *pad[6];
        HRESULT (WINAPI *ActivateInstance)( void *, IInspectable ** );
        HRESULT (WINAPI *CreateInstance)( void *, IInspectable *, IInspectable **, void ** );
    };
    const struct test_comp_act_factory_vtbl *comp;
    struct test_agg_outer outer;
    IActivationFactory *factory = (void *)0xdeadbeef;
    IInspectable *inner = (void *)0xdeadbeef;
    void *instance = (void *)0xdeadbeef;
    void *face = (void *)0xdeadbeef;
    IUnknown *unk = (void *)0xdeadbeef;
    HSTRING str;
    HRESULT hr;

    hr = WindowsCreateString( L"Windows.UI.Xaml.Controls.ToggleSwitch", wcslen( L"Windows.UI.Xaml.Controls.ToggleSwitch" ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    if (hr != S_OK) return;

    hr = IActivationFactory_QueryInterface( factory, &IID_ToggleSwitchFactory, &face );
    ok( hr == S_OK, "composable factory QI got hr %#lx.\n", hr );
    if (hr != S_OK) { IActivationFactory_Release( factory ); return; }

    outer.IInspectable_iface.lpVtbl = (const IInspectableVtbl *)&test_agg_outer_vtbl;
    outer.ref = 1;
    outer.addref_cnt = outer.release_cnt = outer.qi_cnt = 0;

    comp = *(const struct test_comp_act_factory_vtbl **)face;
    hr = comp->CreateInstance( face, &outer.IInspectable_iface, &inner, &instance );
    ok( hr == S_OK, "CreateInstance got hr %#lx.\n", hr );
    ok( inner != NULL && (ULONG_PTR)inner >= 0x10000, "inner = %p.\n", inner );
    ok( instance != NULL && (ULONG_PTR)instance >= 0x10000, "instance = %p.\n", instance );
    ok( outer.addref_cnt >= 1, "outer AddRef count %u.\n", outer.addref_cnt );

    if (SUCCEEDED( hr ))
    {
        /* the aggregated instance's IUnknown delegates to the outer */
        IUnknown_AddRef( (IUnknown *)instance );
        ok( outer.addref_cnt >= 2, "AddRef(instance) did not reach outer, count %u.\n", outer.addref_cnt );
        IUnknown_Release( (IUnknown *)instance );
        ok( outer.release_cnt >= 1, "Release(instance) did not reach outer, count %u.\n", outer.release_cnt );

        unk = (void *)0xdeadbeef;
        hr = IUnknown_QueryInterface( (IUnknown *)instance, &IID_test_agg_outer_only, (void **)&unk );
        ok( hr == S_OK && unk == (void *)&outer.IInspectable_iface,
            "aggregated QI did not forward to outer: hr %#lx unk %p.\n", hr, unk );
        if (SUCCEEDED( hr )) IUnknown_Release( (IUnknown *)unk );

        /* the non-delegating inner must NOT forward to the outer */
        unk = (void *)0xdeadbeef;
        hr = IUnknown_QueryInterface( (IUnknown *)inner, &IID_test_agg_outer_only, (void **)&unk );
        ok( hr == E_NOINTERFACE && unk == NULL, "inner non-delegating QI forwarded: hr %#lx unk %p.\n", hr, unk );
    }

    if (SUCCEEDED( hr ) && instance) IUnknown_Release( (IUnknown *)instance );
    if (SUCCEEDED( hr ) && inner) IUnknown_Release( (IUnknown *)inner );
    IUnknown_Release( (IUnknown *)face );
    IActivationFactory_Release( factory );
}

/* Cycle 124: the ZuneMusic shell cast that RoFailFasts with 0x80004002 is
 * (obj as IContentControl) {A26DD1DC-CD44-435C-BE94-01D6241C231C} — NOT
 * IDataTemplateSelector ({A907D496-46A0-4CD7-8DBE-F9A581DF60B1}), which the
 * cycle-123 head notes mislabelled (scriptjunkie IID list + winmd agree:
 * A26DD1DC = IContentControl).  The app-generated XamlTypeInfo helpers cast
 * shell content hosts (SplitView subclasses, selector stubs, UserControl
 * pages) through IContentControl's get_Content/put_Content, so every builtin
 * element must serve the face with a working Content roundtrip. */
static void test_ContentControlFaceOnStubElements(void)
{
    static const GUID IID_IContentControl_check =
        { 0xa26dd1dc, 0xcd44, 0x435c, { 0xbe, 0x94, 0x01, 0xd6, 0x24, 0x1c, 0x23, 0x1c } };
    static const GUID IID_IDataTemplateSelector_check =
        { 0xa907d496, 0x46a0, 0x4cd7, { 0x8d, 0xbe, 0xf9, 0xa5, 0x81, 0xdf, 0x60, 0xb1 } };
    struct test_cc_vtbl
    {
        void *pad[6];
        HRESULT (WINAPI *get_Content)( void *, IInspectable ** );
        HRESULT (WINAPI *put_Content)( void *, IInspectable * );
    };
    static const struct
    {
        const WCHAR *cls;
        const WCHAR *what;
    } hosts[] =
    {
        { L"Windows.UI.Xaml.Controls.DataTemplateSelector", L"dts stub" },
        { L"Windows.UI.Xaml.Controls.SplitView",            L"splitview" },
        { L"Windows.UI.Xaml.Controls.UserControl",          L"usercontrol" },
        { L"Windows.UI.Xaml.Controls.Page",                 L"page" },
    };
    const struct test_cc_vtbl *cc;
    IActivationFactory *factory;
    IInspectable *inst, *child, *got;
    void *face;
    HSTRING str;
    HRESULT hr;
    unsigned int i;

    for (i = 0; i < ARRAY_SIZE( hosts ); i++)
    {
        hr = WindowsCreateString( hosts[i].cls, wcslen( hosts[i].cls ), &str );
        ok( hr == S_OK, "%u %s: create string got hr %#lx.\n", i, hosts[i].what, hr );
        if (hr != S_OK) continue;

        factory = NULL;
        hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
        WindowsDeleteString( str );
        ok( hr == S_OK, "%u %s: RoGetActivationFactory got hr %#lx.\n", i, hosts[i].what, hr );
        if (hr != S_OK) continue;

        inst = NULL;
        hr = IActivationFactory_ActivateInstance( factory, &inst );
        ok( hr == S_OK && inst != NULL, "%u %s: ActivateInstance got hr %#lx inst %p.\n",
            i, hosts[i].what, hr, inst );

        IActivationFactory_Release( factory );
        if (!inst) continue;

        /* the instance itself must serve IContentControl with a working
         * get/put Content roundtrip */
        face = (void *)0xdeadbeef;
        hr = IInspectable_QueryInterface( inst, &IID_IContentControl_check, &face );
        ok( hr == S_OK && face != (void *)0xdeadbeef,
            "%u %s: instance IContentControl QI got hr %#lx.\n", i, hosts[i].what, hr );
        if (hr != S_OK) { IUnknown_Release( (IUnknown *)inst ); continue; }

        /* the DataTemplateSelector stub must also serve IDataTemplateSelector */
        if (i == 0)
        {
            void *dts = (void *)0xdeadbeef;
            hr = IInspectable_QueryInterface( inst, &IID_IDataTemplateSelector_check, &dts );
            ok( hr == S_OK && dts != (void *)0xdeadbeef,
                "dts stub: IDataTemplateSelector QI got hr %#lx.\n", hr );
            if (hr == S_OK) IUnknown_Release( (IUnknown *)dts );
        }

        cc = *(const struct test_cc_vtbl **)face;
        got = (void *)0xdeadbeef;
        hr = cc->get_Content( face, &got );
        ok( hr == S_OK, "%u %s: get_Content got hr %#lx.\n", i, hosts[i].what, hr );
        if (SUCCEEDED( hr ) && got) IUnknown_Release( (IUnknown *)got );

        child = NULL;
        hr = WindowsCreateString( L"Windows.UI.Xaml.Controls.ContentControl",
                                  wcslen( L"Windows.UI.Xaml.Controls.ContentControl" ), &str );
        if (hr == S_OK)
        {
            IActivationFactory *cfac = NULL;
            hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&cfac );
            WindowsDeleteString( str );
            if (hr == S_OK && cfac)
            {
                hr = IActivationFactory_ActivateInstance( cfac, &child );
                IActivationFactory_Release( cfac );
            }
            else
                child = NULL;
        }
        if (SUCCEEDED( hr ) && child)
        {
            hr = cc->put_Content( face, child );
            ok( hr == S_OK, "%u %s: put_Content got hr %#lx.\n", i, hosts[i].what, hr );

            got = (void *)0xdeadbeef;
            hr = cc->get_Content( face, &got );
            ok( hr == S_OK && got == child,
                "%u %s: get_Content roundtrip got hr %#lx got %p want %p.\n",
                i, hosts[i].what, hr, got, child );
            if (SUCCEEDED( hr ) && got) IUnknown_Release( (IUnknown *)got );
            IUnknown_Release( (IUnknown *)child );
        }
        else
            skip( "%u %s: child ContentControl unavailable (hr %#lx).\n", i, hosts[i].what, hr );

        IUnknown_Release( (IUnknown *)face );
        IUnknown_Release( (IUnknown *)inst );
    }
}

/* w125: IInspectable::GetIids must return the element's REAL served-face list.
 * .NET Native interop caches RCW projected casts from GetIids; the old empty /
 * 3-IID stubs made every real projected cast fail E_NOINTERFACE without a
 * single QI (media-player CFrameImpl content-host failfast).  The list must be
 * non-empty, contain the class's own faces, and every listed IID must QI back
 * successfully on the same object. */
static void test_GetIidsListsServedFaces(void)
{
    static const GUID IID_IDependencyObject_check =
        { 0x5c526665, 0xf60e, 0x4912, { 0xaf, 0x59, 0x5f, 0xe0, 0x68, 0x0f, 0x08, 0x9d } };
    static const GUID IID_IContentControl_check =
        { 0xa26dd1dc, 0xcd44, 0x435c, { 0xbe, 0x94, 0x01, 0xd6, 0x24, 0x1c, 0x23, 0x1c } };
    struct inspectable_vtbl
    {
        void *pad[3];
        HRESULT (WINAPI *GetIids)( IInspectable *, ULONG *, IID ** );
    };
    static const struct
    {
        const WCHAR *cls;
        const GUID *must_have;
        const char *what;
    } cases[] =
    {
        { L"Windows.UI.Xaml.DependencyObject",          &IID_IDependencyObject_check, "depobj" },
        { L"Windows.UI.Xaml.Controls.ContentControl",   &IID_IContentControl_check,   "cc" },
    };
    unsigned int i;

    for (i = 0; i < ARRAY_SIZE( cases ); i++)
    {
        const struct inspectable_vtbl *vt;
        IActivationFactory *factory;
        IInspectable *inst;
        ULONG count = 0xdeadbeef, j;
        IID *iids = (IID *)0xdeadbeef;
        HSTRING str;
        HRESULT hr;
        BOOL have = FALSE;

        hr = WindowsCreateString( cases[i].cls, wcslen( cases[i].cls ), &str );
        ok( hr == S_OK, "%s: create string got hr %#lx.\n", cases[i].what, hr );
        if (hr != S_OK) continue;

        factory = NULL;
        hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
        WindowsDeleteString( str );
        ok( hr == S_OK && factory != NULL, "%s: RoGetActivationFactory got hr %#lx.\n", cases[i].what, hr );
        if (hr != S_OK) continue;

        inst = NULL;
        hr = IActivationFactory_ActivateInstance( factory, &inst );
        IActivationFactory_Release( factory );
        ok( hr == S_OK && inst != NULL, "%s: ActivateInstance got hr %#lx inst %p.\n",
            cases[i].what, hr, inst );
        if (hr != S_OK || !inst) continue;

        vt = *(const struct inspectable_vtbl **)inst;
        hr = vt->GetIids( inst, &count, &iids );
        ok( hr == S_OK, "%s: GetIids got hr %#lx.\n", cases[i].what, hr );
        ok( hr == S_OK && count != 0xdeadbeef && count != 0 && iids != (IID *)0xdeadbeef && iids != NULL,
            "%s: GetIids returned count %lu iids %p.\n", cases[i].what, count, (void *)iids );
        if (hr != S_OK || !iids) { IUnknown_Release( (IUnknown *)inst ); continue; }

        for (j = 0; j < count; j++)
        {
            void *face = (void *)0xdeadbeef;
            hr = IInspectable_QueryInterface( inst, &iids[j], &face );
            ok( hr == S_OK && face != (void *)0xdeadbeef,
                "%s: listed iid %lu QI got hr %#lx.\n", cases[i].what, (unsigned long)j, hr );
            if (hr == S_OK && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
            if (!have && IsEqualGUID( &iids[j], cases[i].must_have )) have = TRUE;
        }
        ok( have, "%s: GetIids list misses the class face.\n", cases[i].what );

        CoTaskMemFree( iids );
        IUnknown_Release( (IUnknown *)inst );
    }
}

/* Cycle-122 cxrl loader UAF: ZuneMusic creates CustomXamlResourceLoader with an
 * aggregation outer, releases the non-delegating inner immediately (the .NET
 * Native pattern) and then holds the delegating loader face (put_Current).  The
 * instance face must hold its own ref so the inner release does not free the
 * object out from under it; AddRef/Release on the loader face must never touch
 * the (possibly gone) outer. */
static void test_CxrlLoaderLifetime(void)
{
    static const GUID IID_CxrlFactory = { 0x5bfd7e49, 0x7886, 0x44f3, { 0x8e, 0xd3, 0x6f, 0xec, 0x04, 0x63, 0xed, 0x69 } };
    static const WCHAR *cls = L"Windows.UI.Xaml.Resources.CustomXamlResourceLoader";
    struct cxrl_fac_vtbl
    {
        void *pad[6];
        HRESULT (WINAPI *CreateInstance)( void *, IInspectable *, IInspectable **, void ** );
    } *fac;
    struct test_agg_outer outer;
    IActivationFactory *factory = (void *)0xdeadbeef;
    IInspectable *inner = (void *)0xdeadbeef;
    void *instance = (void *)0xdeadbeef;
    void *face = (void *)0xdeadbeef;
    IUnknown *unk = (void *)0xdeadbeef;
    HSTRING str;
    HRESULT hr;

    hr = WindowsCreateString( cls, wcslen( cls ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory got hr %#lx.\n", hr );
    if (hr != S_OK) return;

    hr = IActivationFactory_QueryInterface( factory, &IID_CxrlFactory, &face );
    ok( hr == S_OK, "factory QI got hr %#lx.\n", hr );
    if (hr != S_OK) { IActivationFactory_Release( factory ); return; }

    outer.IInspectable_iface.lpVtbl = (const IInspectableVtbl *)&test_agg_outer_vtbl;
    outer.ref = 1;
    outer.addref_cnt = outer.release_cnt = outer.qi_cnt = 0;

    fac = *(struct cxrl_fac_vtbl **)face;
    hr = fac->CreateInstance( face, &outer.IInspectable_iface, &inner, &instance );
    ok( hr == S_OK, "CreateInstance got hr %#lx.\n", hr );
    ok( inner != NULL && (ULONG_PTR)inner >= 0x10000, "inner = %p.\n", inner );
    ok( instance != NULL && (ULONG_PTR)instance >= 0x10000, "instance = %p.\n", instance );
    ok( outer.addref_cnt == 1, "outer AddRef count %u.\n", outer.addref_cnt );

    if (SUCCEEDED( hr ))
    {
        /* the app pattern: drop the inner first, then keep using the instance */
        IUnknown_Release( (IUnknown *)inner );

        IUnknown_AddRef( (IUnknown *)instance );
        ok( outer.addref_cnt == 1, "AddRef(instance) delegated to outer, count %u.\n", outer.addref_cnt );
        IUnknown_Release( (IUnknown *)instance );
        ok( outer.release_cnt == 0, "Release(instance) delegated to outer, count %u.\n", outer.release_cnt );

        unk = (void *)0xdeadbeef;
        hr = IUnknown_QueryInterface( (IUnknown *)instance, &IID_test_agg_outer_only, (void **)&unk );
        ok( hr == S_OK && unk == (void *)&outer.IInspectable_iface,
            "aggregated QI did not forward to outer: hr %#lx unk %p.\n", hr, unk );
        if (SUCCEEDED( hr )) IUnknown_Release( (IUnknown *)unk );

        /* final instance release frees the object and drops our hold on the outer
         * (release_cnt: one from the QI'd unk above, one from the free path) */
        IUnknown_Release( (IUnknown *)instance );
        ok( outer.release_cnt == 2, "outer release count %u.\n", outer.release_cnt );
        ok( outer.ref == 1, "outer ref not restored.\n" );
    }

    IUnknown_Release( (IUnknown *)face );
    IActivationFactory_Release( factory );
}

/* WinUI3 paint cycle-7: PaintUI.dll (C++/WinRT) calls
 * RoGetActivationFactory("Microsoft.UI.Xaml.Hosting.WindowsXamlManager",
 * IID_IWindowsXamlManagerStatics {56cb591d-de97-539f-881d-8ccdc44fa6c4})
 * from its generated factory wrapper (GUID proven against the .rdata blob
 * next to the 44-char class string in PaintUI.dll); a real Windows App SDK
 * runtime answers the statics with InitializeForCurrentThread /
 * UninitializeForCurrentThread. Slot layout 0..5 = IInspectable, 6 =
 * InitializeForCurrentThread(void **), 7 = UninitializeForCurrentThread(). */
static void test_WinUI3WindowsXamlManagerStatics(void)
{
    static const GUID IID_IWindowsXamlManagerStatics_WinUI3 =
        { 0x56cb591d, 0xde97, 0x539f, { 0x88, 0x1d, 0x8c, 0xcd, 0xc4, 0x4f, 0xa6, 0xc4 } };
    static const WCHAR *cls = L"Microsoft.UI.Xaml.Hosting.WindowsXamlManager";
    struct winui3_wxm_statics_vtbl
    {
        void *q, *a, *r, *gi, *grc, *gt;
        HRESULT (WINAPI *pInitializeForCurrentThread)( void *, void ** );
        HRESULT (WINAPI *pUninitializeForCurrentThread)( void * );
    } *statics = NULL;
    struct winui3_wxm_statics_vtbl vtbl_copy;
    void *manager = (void *)0xdeadbeef;
    HSTRING name = NULL;
    IActivationFactory *factory = NULL;
    HSTRING str;
    HRESULT hr;
    wchar_t *buf;

    hr = WindowsCreateString( cls, wcslen( cls ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    /* Target the builtin windows.ui.xaml.dll factory directly: routing the
     * class through RoGetActivationFactory on a prefix with the WindowsAppRuntime
     * package hands the activation to the packaged native Microsoft.ui.xaml.dll,
     * whose InitializeForCurrentThread demands live CoreApplication context the
     * test harness does not have (hr 0x8007139f, then c0000005 on its objects).
     * The builtin face is what this test owns; DllGetActivationFactory pins it. */
    {
        typedef HRESULT (WINAPI *pDllGetActivationFactory_t)( HSTRING, IActivationFactory ** );
        pDllGetActivationFactory_t pfn;
        HMODULE xaml_mod = LoadLibraryW( L"windows.ui.xaml.dll" );
        ok( xaml_mod != NULL, "LoadLibraryW(windows.ui.xaml.dll) failed.\n" );
        if (!xaml_mod) { WindowsDeleteString( str ); return; }
        pfn = (pDllGetActivationFactory_t)(void *)GetProcAddress( xaml_mod, "DllGetActivationFactory" );
        ok( pfn != NULL, "DllGetActivationFactory export missing.\n" );
        if (!pfn) { WindowsDeleteString( str ); return; }
        hr = pfn( str, &factory );
        WindowsDeleteString( str );
        ok( hr == S_OK, "DllGetActivationFactory failed, hr %#lx.\n", hr );
    }

    /* Contract (generic, package-graph driven, no app names): when a packaged
     * native WinUI3 XAML runtime (Microsoft.ui.xaml.dll) is present the builtin
     * must NOT shadow it for Hosting.WindowsXamlManager.  A WinUI3 projection
     * binds these statics at startup; on refusal it falls back to the native
     * runtime and gets further (PRI/XBF catalog, window creation) than on the
     * builtin's semi-stub manager.  The builtin face is served only when the
     * native runtime is absent. */
    {
        HMODULE native_mod = LoadLibraryW( L"Microsoft.ui.xaml.dll" );
        hr = IActivationFactory_QueryInterface( factory, &IID_IWindowsXamlManagerStatics_WinUI3, (void **)&statics );
        if (native_mod)
        {
            ok( hr == E_NOINTERFACE,
                "WinUI3 wxm statics must be refused when native Microsoft.ui.xaml.dll is present, got hr %#lx.\n", hr );
            if (SUCCEEDED(hr)) { IUnknown_Release( (IUnknown *)statics ); statics = NULL; }
            /* leave native_mod loaded: the caller's fallback will use it next */
        }
        else
            ok( hr == S_OK, "WinUI3 WindowsXamlManager statics QI failed, hr %#lx.\n", hr );
    }
    if (FAILED(hr)) { IActivationFactory_Release( factory ); return; }

    /* the QI hands back the object; its first qword is the vtbl array */
    memcpy( &vtbl_copy, *(void ***)statics, sizeof( vtbl_copy ) );
    hr = vtbl_copy.pInitializeForCurrentThread( statics, &manager );
    ok( hr == S_OK, "InitializeForCurrentThread failed, hr %#lx.\n", hr );
    ok( manager != NULL && manager != (void *)0xdeadbeef, "manager not created.\n" );

    if (SUCCEEDED(hr) && manager)
    {
        /* dialect runtime class name: Microsoft.UI.Xaml.Hosting.WindowsXamlManager (44 chars) */
        hr = IInspectable_GetRuntimeClassName( (IInspectable *)manager, &name );
        ok( hr == S_OK, "GetRuntimeClassName failed, hr %#lx.\n", hr );
        if (SUCCEEDED(hr) && name)
        {
            buf = (wchar_t *)WindowsGetStringRawBuffer( name, NULL );
            ok( buf && !wcscmp( buf, cls ), "runtime class name is not the WinUI3 dialect: %s\n",
                debugstr_w( buf ) );
            WindowsDeleteString( name );
        }
        IUnknown_Release( (IUnknown *)manager );
    }

    hr = vtbl_copy.pUninitializeForCurrentThread( statics );
    ok( hr == S_OK, "UninitializeForCurrentThread failed, hr %#lx.\n", hr );

    IUnknown_Release( (IUnknown *)statics );
    IActivationFactory_Release( factory );
}

static void test_navigation_view_item_cast_shape(void)
{
    static const GUID IID_INavigationViewItem_app =
        { 0x143324cb, 0xbb4c, 0x5261, { 0xad, 0x98, 0xa3, 0x1b, 0x4b, 0x57, 0xa0, 0xcc } };
    IActivationFactory *af = NULL;
    IInspectable *obj = NULL, *iface = NULL;
    HSTRING str = NULL;
    HRESULT hr;

    WindowsCreateString( L"Microsoft.UI.Xaml.Controls.NavigationViewItem", 45, &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&af );
    WindowsDeleteString( str );
    ok( hr == S_OK && af != NULL, "NavigationViewItem factory hr %#lx\n", hr );
    if (FAILED(hr) || !af) return;

    hr = IActivationFactory_ActivateInstance( af, &obj );
    IActivationFactory_Release( af );
    ok( hr == S_OK && obj != NULL, "NavigationViewItem ActivateInstance hr %#lx\n", hr );
    if (FAILED(hr) || !obj) return;

    /* The clock's HomePage casts the item to its typed interface; the
     * Microsoft.WinUI metadata derives pinterface IID
     * {143324cb-bb4c-5261-ad98-a31b4b57a0cc} for INavigationViewItem —
     * cycle-66: the cast threw InvalidCastException when this QI missed. */
    hr = IInspectable_QueryInterface( obj, &IID_INavigationViewItem_app, (void **)&iface );
    ok( hr == S_OK, "NavigationViewItem QI app INavigationViewItem hr %#lx\n", hr );
    if (SUCCEEDED(hr)) IInspectable_Release( iface );

    /* {d94ee683-d437-5523-9c5c-11d4804e471e}: harvested live on the clock
     * gate (cycle-117) — the app casts the wrapper to this interface and the
     * QI miss threw InvalidCastException 80004002 at the cast. */
    {
        static const GUID IID_INavigationViewItem_cast2 =
            { 0xd94ee683, 0xd437, 0x5523, { 0x9c, 0x5c, 0x11, 0xd4, 0x80, 0x4e, 0x47, 0x1e } };
        hr = IInspectable_QueryInterface( obj, &IID_INavigationViewItem_cast2, (void **)&iface );
        ok( hr == S_OK, "NavigationViewItem QI cast2 IID hr %#lx\n", hr );
        if (SUCCEEDED(hr)) IInspectable_Release( iface );
    }
    IInspectable_Release( obj );

    /* A non-item element must NOT serve the item interface. */
    WindowsCreateString( L"Microsoft.UI.Xaml.Controls.TextBlock", 36, &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&af );
    WindowsDeleteString( str );
    if (FAILED(hr) || !af) return;
    hr = IActivationFactory_ActivateInstance( af, &obj );
    IActivationFactory_Release( af );
    ok( hr == S_OK && obj != NULL, "TextBlock ActivateInstance hr %#lx\n", hr );
    if (FAILED(hr) || !obj) return;
    hr = IInspectable_QueryInterface( obj, &IID_INavigationViewItem_app, (void **)&iface );
    ok( hr == E_NOINTERFACE, "TextBlock QI app INavigationViewItem hr %#lx\n", hr );
    IInspectable_Release( obj );
}

static void test_winui3_clock_types_cast_shape(void)
{
    static const struct { const WCHAR *cls; DWORD len; GUID iid; const char *what; }
        probes[] =
    {
        { L"Microsoft.UI.Xaml.Controls.TwoPaneView", 44,
          { 0x85edc585, 0x1481, 0x5477, { 0xbb, 0x12, 0x2a, 0x18, 0xa3, 0x2b, 0x83, 0x4e } },
          "TwoPaneView" },
        { L"Microsoft.UI.Xaml.Controls.AnimatedIcon", 44,
          { 0xf705dfda, 0x8196, 0x56d0, { 0x8d, 0xcf, 0x2b, 0x66, 0xc2, 0xae, 0xd7, 0x91 } },
          "AnimatedIcon" },
        { L"Microsoft.UI.Xaml.Controls.AnimatedVisuals.AnimatedBackVisualSource", 70,
          { 0x1a3b53a7, 0xa8fe, 0x59a1, { 0xb5, 0x44, 0x43, 0xa4, 0xd9, 0xc8, 0x1e, 0xf2 } },
          "AnimatedBackVisualSource" },
    };
    unsigned int i;

    for (i = 0; i < ARRAY_SIZE(probes); i++)
    {
        IActivationFactory *af = NULL;
        IInspectable *obj = NULL, *iface = NULL;
        HSTRING str = NULL;
        HRESULT hr;

        WindowsCreateString( probes[i].cls, probes[i].len, &str );
        hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&af );
        WindowsDeleteString( str );
        ok( hr == S_OK && af != NULL, "%s factory hr %#lx\n", probes[i].what, hr );
        if (FAILED(hr) || !af) continue;

        hr = IActivationFactory_ActivateInstance( af, &obj );
        IActivationFactory_Release( af );
        ok( hr == S_OK && obj != NULL, "%s ActivateInstance hr %#lx\n", probes[i].what, hr );
        if (FAILED(hr) || !obj) continue;

        /* The clock's HomePage casts these to their typed interfaces; the
         * app's Microsoft.WinUI metadata derives the probed pinterface
         * IIDs (cycle-67/68: each miss failfasts the app). */
        hr = IInspectable_QueryInterface( obj, &probes[i].iid, (void **)&iface );
        ok( hr == S_OK, "%s QI app IID hr %#lx\n", probes[i].what, hr );
        if (SUCCEEDED(hr)) IInspectable_Release( iface );
        IInspectable_Release( obj );
    }
}

/* CoreApplication-view implicit window content binding: apps whose shell
 * derives from Application never query the Window statics, so nothing
 * assigns Window.Content.  The executor records the non-constructible
 * App.xbf root stub; binding hands it to an uncontented window at
 * activation time.  Arm the stub through the exported store hook (the
 * op-0x17 capture runs only inside real app parses) and verify an
 * uncontented window binds it on Activate. */
static void test_CoreviewRootImplicitContent( void )
{
    static const GUID IID_IWindow2_WinUI_test =
        { 0x61f0ec79, 0x5d52, 0x56b5, { 0x86, 0xfb, 0x40, 0xfa, 0x4a, 0xf2, 0x88, 0xb0 } };
    HMODULE hmod;
    HRESULT (WINAPI *p_create)( const WCHAR *, void ** );
    void (WINAPI *p_store)( void * );
    IActivationFactory *win_af = NULL;
    IInspectable *win_statics = NULL, *win = NULL, *content = NULL, *root = NULL;
    HSTRING str;
    HRESULT hr;
    void *win2 = NULL;

    hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    ok( !!hmod, "windows.ui.xaml.dll module\n" );
    if (!hmod) return;
    p_create = (void *)GetProcAddress( hmod, "uwp_element_create_typed" );
    p_store  = (void *)GetProcAddress( hmod, "xbf_coreview_root_store_inst" );
    ok( !!p_create, "uwp_element_create_typed exported\n" );
    ok( !!p_store, "xbf_coreview_root_store exported\n" );
    if (!p_create || !p_store) return;

    hr = p_create( L"MS.Test.CoreViewRoot", (void **)&root );
    ok( hr == S_OK && root != NULL, "stub root create hr %#lx\n", hr );
    if (FAILED(hr) || !root) return;
    p_store( root );


    WindowsCreateString( L"Windows.UI.Xaml.Window", 22, &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&win_af );
    WindowsDeleteString( str );
    ok( hr == S_OK, "Window factory hr %#lx\n", hr );
    if (FAILED(hr)) { IInspectable_Release( root ); return; }

    hr = IActivationFactory_QueryInterface( win_af, &IID_IWindowStatics_test, (void **)&win_statics );
    IActivationFactory_Release( win_af );
    ok( hr == S_OK, "QI IWindowStatics hr %#lx\n", hr );
    if (FAILED(hr)) { IInspectable_Release( root ); return; }

    hr = ((const struct test_window_statics_iface *)win_statics)->lpVtbl->get_Current( win_statics, (void **)&win );
    IInspectable_Release( win_statics );
    ok( hr == S_OK && win != NULL, "get_Current hr %#lx\n", hr );
    if (FAILED(hr) || !win) { IInspectable_Release( root ); return; }

    hr = IInspectable_QueryInterface( win, &IID_IWindow2_WinUI_test, (void **)&win2 );
    ok( hr == S_OK, "QI IWindow2 (WinUI) hr %#lx\n", hr );
    if (SUCCEEDED(hr))
    {
        /* ms_IWindow2 face: get_Content slot 8, Activate slot 26. */
        struct test_ms_w2_vtbl
        {
            void *pad0_8[8];
            HRESULT (WINAPI *get_Content)( void *, void ** );
            void *pad9_25[17];
            HRESULT (WINAPI *Activate)( void * );
        };
        struct { const struct test_ms_w2_vtbl *lpVtbl; } *w2 = win2;

        hr = w2->lpVtbl->get_Content( win2, (void **)&content );
        /* The lazy present hook may already have bound the stub when the
         * window was created; either way it binds by activation. */
        ok( hr == S_OK, "pre-Activate get_Content hr %#lx\n", hr );
        if (content) IInspectable_Release( content );
        hr = w2->lpVtbl->Activate( win2 );
        ok( hr == S_OK, "Activate hr %#lx\n", hr );
        hr = w2->lpVtbl->get_Content( win2, (void **)&content );
        ok( hr == S_OK && content != NULL, "post-Activate bound content hr %#lx, got %p\n", hr, content );
        if (content)
        {
            /* The bound content must be OUR armed stub element: both faces
             * QI to the element's one true IUnknown. */
            IUnknown *unk_c = NULL, *unk_r = NULL;
            if (SUCCEEDED(IInspectable_QueryInterface( content, &IID_IUnknown, (void **)&unk_c )) &&
                SUCCEEDED(IInspectable_QueryInterface( root, &IID_IUnknown, (void **)&unk_r )))
                ok( unk_c == unk_r, "bound content %p is not the armed stub %p\n", unk_c, unk_r );
            else
                ok( FALSE, "content/root IUnknown QI failed\n" );
            if (unk_c) IUnknown_Release( unk_c );
            if (unk_r) IUnknown_Release( unk_r );
            IInspectable_Release( content );
        }
        IInspectable_Release( win2 );
    }
    IInspectable_Release( win );
    IInspectable_Release( root );
}

static void test_IXamlTypeCanonicalIid(void)
{
    static const GUID iid_xaml_type_uwp =
        { 0x7920eab1, 0xa2e5, 0x479a, { 0xbd, 0x50, 0x6c, 0xef, 0x3c, 0x0b, 0x49, 0x70 } };
    static const GUID iid_xaml_type_winui3 =
        { 0xd24219df, 0x7ec9, 0x57f1, { 0xa2, 0x7b, 0x6a, 0xf2, 0x51, 0xd9, 0xc5, 0xbc } };
    HMODULE hmod;
    BOOL (*qis)( const WCHAR *, const GUID * );

    hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    ok( !!hmod, "windows.ui.xaml.dll module\n" );
    if (!hmod) return;
    qis = (void *)GetProcAddress( hmod, "uwp_test_cached_xaml_type_qis" );
    ok( !!qis, "uwp_test_cached_xaml_type_qis exported\n" );
    if (!qis) return;

    ok( qis( L"Windows.UI.Xaml.Controls.SplitView", &iid_xaml_type_uwp ),
        "cached UWP IXamlType serves canonical Windows.UI.Xaml.Markup.IXamlType IID\n" );
    ok( qis( L"Microsoft.UI.Xaml.Controls.SplitView", &iid_xaml_type_winui3 ),
        "cached WinUI3 IXamlType serves canonical Microsoft.UI.Xaml.Markup.IXamlType IID\n" );
}

static void test_FabricatedGuidCollisionsFixed(void)
{
    static const GUID canonical[] =
    {
        { 0x9e942ae7, 0x3761, 0x447f, { 0x8f, 0x97, 0x29, 0xe3, 0x9d, 0x5e, 0xb3, 0x10 } },
        { 0x55ee2e81, 0x1c18, 0x59ed, { 0xbd, 0x3d, 0xc4, 0xca, 0x8f, 0xa7, 0xd1, 0x90 } },
        { 0x83e6dbad, 0xfc67, 0x41d5, { 0x87, 0x97, 0x60, 0xac, 0xd1, 0xce, 0xb1, 0xd9 } },
    };
    HMODULE hmod;
    BOOL (*lookup)( unsigned int, GUID * );
    unsigned int i;
    GUID g;

    hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    ok( !!hmod, "windows.ui.xaml.dll module\n" );
    if (!hmod) return;
    lookup = (void *)GetProcAddress( hmod, "uwp_test_iid_canonical" );
    ok( !!lookup, "uwp_test_iid_canonical exported\n" );
    if (!lookup) return;

    for (i = 0; i < sizeof(canonical) / sizeof(canonical[0]); i++)
        ok( lookup( i, &g ) && IsEqualGUID( &g, &canonical[i] ),
            "IID %u matches canonical SDK IDL\n", i );
    ok( !lookup( sizeof(canonical) / sizeof(canonical[0]), &g ),
        "out-of-range index rejected\n" );
}

/* mrt100.dll's stale-transition-frame sweeper validates thread-list pointers
 * without syscalls (SEH-guarded probe instead of VirtualQuery per field).
 * The probe helpers are exported as WINE_ test hooks: valid memory reads and
 * writes succeed, unmapped/guard/read-only addresses fail safely. */
static void test_Mrt100SafeProbe(void)
{
    typedef BOOL (WINAPI *probe_read)( void *, void * );
    typedef BOOL (WINAPI *probe_write)( void *, void * );
    HMODULE mrt;
    probe_read read_qword;
    probe_write write_qword;
    ULONG64 src = 0x1122334455667788ULL, dst = 0;
    BYTE *mem;
    DWORD old_prot;

    mrt = LoadLibraryW( L"mrt100.dll" );
    ok( !!mrt || broken( !mrt ), "LoadLibraryW(mrt100.dll)\n" );
    if (!mrt) return;
    read_qword = (void *)GetProcAddress( mrt, "WINE_Mrt100TestReadQword" );
    write_qword = (void *)GetProcAddress( mrt, "WINE_Mrt100TestWriteQword" );
    ok( !!read_qword, "WINE_Mrt100TestReadQword exported\n" );
    ok( !!write_qword, "WINE_Mrt100TestWriteQword exported\n" );
    if (!read_qword || !write_qword) return;

    ok( !read_qword( NULL, &dst ), "NULL rejected\n" );
    ok( !read_qword( (void *)0x1000, &dst ), "low address rejected\n" );
    ok( !read_qword( (void *)0xdeadbeefdeadbeefULL, &dst ), "unmapped address rejected\n" );
    ok( read_qword( &src, &dst ) && dst == src, "mapped qword read (%#I64x)\n", dst );
    dst = 0;
    ok( write_qword( &dst, &src ) && dst == src, "mapped qword write (%#I64x)\n", dst );
    ok( !write_qword( (void *)0xdeadbeefdeadbeefULL, &src ), "unmapped write rejected\n" );

    mem = VirtualAlloc( NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE );
    ok( !!mem, "VirtualAlloc failed, err %lu\n", GetLastError() );
    if (mem)
    {
        old_prot = 0;
        ok( VirtualProtect( mem, 0x1000, PAGE_READONLY, &old_prot ), "VirtualProtect failed\n" );
        ok( read_qword( mem, &dst ), "read-only page readable\n" );
        ok( !write_qword( mem, &src ), "read-only page write rejected safely\n" );
        VirtualFree( mem, 0, MEM_RELEASE );
    }

    FreeLibrary( mrt );
}

/* mrt100.dll's sweeper adaptive cadence: 1 ms while suspension is armed or
 * frames are live/stale or GC activity is recent, 16 ms once idle. The hook
 * takes the state inputs directly so the decision is deterministic. */
static void test_Mrt100SweeperCadence(void)
{
    typedef ULONG (WINAPI *sleep_ms_fn)( const ULONG *, const ULONG *, const ULONG64 * );
    HMODULE mrt;
    sleep_ms_fn sleep_ms;
    ULONG suspending, active;
    ULONG64 idle_us;

    mrt = LoadLibraryW( L"mrt100.dll" );
    ok( !!mrt || broken( !mrt ), "LoadLibraryW(mrt100.dll)\n" );
    if (!mrt) return;
    sleep_ms = (void *)GetProcAddress( mrt, "WINE_Mrt100TestSweeperSleepMs" );
    ok( !!sleep_ms, "WINE_Mrt100TestSweeperSleepMs exported\n" );
    if (!sleep_ms) return;

    suspending = 1; active = 0; idle_us = 0;
    ok( sleep_ms( &suspending, &active, &idle_us ) == 1, "suspending keeps 1 ms cadence\n" );
    suspending = 0; active = 1; idle_us = 0;
    ok( sleep_ms( &suspending, &active, &idle_us ) == 1, "live frames keep 1 ms cadence\n" );
    suspending = 0; active = 0; idle_us = 0;
    ok( sleep_ms( &suspending, &active, &idle_us ) == 1, "fresh activity keeps 1 ms cadence\n" );
    idle_us = 199999;
    ok( sleep_ms( &suspending, &active, &idle_us ) == 1, "activity within window keeps 1 ms cadence\n" );
    idle_us = 200000;
    ok( sleep_ms( &suspending, &active, &idle_us ) == 16, "expired activity window uses idle cadence\n" );
    idle_us = 1000000;
    ok( sleep_ms( &suspending, &active, &idle_us ) == 16, "long idle uses idle cadence\n" );
    suspending = 1; idle_us = 1000000;
    ok( sleep_ms( &suspending, &active, &idle_us ) == 1, "suspension overrides idle cadence\n" );
    suspending = 0; active = 1;
    ok( sleep_ms( &suspending, &active, &idle_us ) == 1, "active frames override idle cadence\n" );
    ok( !sleep_ms( NULL, &active, &idle_us ), "NULL suspending rejected\n" );
    FreeLibrary( mrt );
}

/* opengl32's Wine-private bulk pixel-format helpers: wined3d enumerates every
 * format through these instead of per-format wglGetPixelFormatAttribivARB /
 * DescribePixelFormat calls (each of which validated the DC through a
 * NtGdiGetDCDword syscall). */
static void test_OpenglBulkPixelFormatHelpers(void)
{
    typedef BOOL (WINAPI *bulk_desc_fn)( HDC, PIXELFORMATDESCRIPTOR *, UINT, UINT * );
    typedef BOOL (WINAPI *bulk_attr_fn)( HDC, const int *, UINT, int *, UINT * );
    typedef INT  (WINAPI *describe_fn)( HDC, INT, UINT, PIXELFORMATDESCRIPTOR * );
    HMODULE gl;
    bulk_desc_fn bulk_desc;
    bulk_attr_fn bulk_attribs;
    describe_fn describe;
    HDC hdc;
    UINT count = 123;

    gl = LoadLibraryW( L"opengl32.dll" );
    ok( !!gl, "LoadLibraryW(opengl32.dll)\n" );
    if (!gl) return;
    bulk_desc = (void *)GetProcAddress( gl, "WINE_GetPixelFormatDescriptors" );
    bulk_attribs = (void *)GetProcAddress( gl, "WINE_GetPixelFormatAttribivBulk" );
    describe = (void *)GetProcAddress( gl, "wglDescribePixelFormat" );
    ok( !!bulk_desc && !!bulk_attribs, "bulk pixel format helpers exported\n" );
    ok( !!describe, "wglDescribePixelFormat exported\n" );
    if (!bulk_desc || !bulk_attribs || !describe) { FreeLibrary( gl ); return; }

    ok( !bulk_desc( NULL, NULL, 0, &count ) && count == 0,
        "invalid DC rejected by bulk descriptor query\n" );
    count = 123;
    ok( !bulk_attribs( NULL, NULL, 0, NULL, &count ) && count == 0,
        "invalid DC rejected by bulk attribute query\n" );

    hdc = GetDC( NULL );
    if (!hdc)
    {
        skip( "no screen DC available\n" );
        FreeLibrary( gl );
        return;
    }
    if (!bulk_desc( hdc, NULL, 0, &count ))
    {
        skip( "no GL pixel formats on this display (%lu)\n", GetLastError() );
        ReleaseDC( NULL, hdc );
        FreeLibrary( gl );
        return;
    }
    ok( count > 0, "bulk descriptor count positive (%u)\n", count );
    if (count)
    {
        PIXELFORMATDESCRIPTOR *all = calloc( count, sizeof(*all) );
        PIXELFORMATDESCRIPTOR one;
        UINT got = 0;
        INT idx;

        ok( !!all && bulk_desc( hdc, all, count, &got ) && got == count,
            "bulk descriptors copied (%u)\n", got );
        if (all)
        {
            idx = describe( hdc, 1, sizeof(one), &one );
            ok( idx > 0 && !memcmp( &one, &all[0], sizeof(one) ),
                "first bulk descriptor matches wglDescribePixelFormat\n" );
            free( all );
        }

        {
            const int attrs[2] = { 0x2014 /* WGL_COLOR_BITS_ARB */, 0x2000 /* WGL_NUMBER_PIXEL_FORMATS_ARB */ };
            int vals[2] = { -1, -1 };
            int *allvals = NULL;
            UINT fcount = 0;

            ok( !bulk_attribs( hdc, NULL, 1, vals, &fcount ),
                "NULL attribute list rejected\n" );
            fcount = 0;
            ok( bulk_attribs( hdc, attrs, 2, NULL, &fcount ) && fcount > 0,
                "bulk attribute count query (%u)\n", fcount );
            allvals = calloc( (size_t)fcount * 2, sizeof(*allvals) );
            ok( !!allvals && bulk_attribs( hdc, attrs, 2, allvals, &fcount ),
                "bulk attribute query filled formats\n" );
            if (allvals)
            {
                ok( allvals[1] == (int)fcount,
                    "WGL_NUMBER_PIXEL_FORMATS_ARB row matches format count (%d/%u)\n", allvals[1], fcount );
                free( allvals );
            }
        }
    }
    ReleaseDC( NULL, hdc );
    FreeLibrary( gl );
}

static void test_ElemCreateClassifyCache(void)
{
    BOOL (CDECL *p_cls_eval)( const WCHAR *, UINT64 * ) = NULL;
    void (CDECL *p_cls_reset)( void ) = NULL;
    BOOL (CDECL *p_ecp_eval)( const WCHAR *, UINT64 * ) = NULL;
    void (CDECL *p_ecp_reset)( void ) = NULL;
    void (CDECL *p_stats)( UINT64 * ) = NULL;
    HRESULT (WINAPI *p_create)( const WCHAR *, void ** ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    UINT64 cout[2], cout2[2], eout[3], eout2[3], st[4];
    UINT64 kind_textbox, kind_combobox, kind_piv, kind_nav, kind_tab, kind_frame, kind_fw;
    IInspectable *inst1 = NULL, *inst2 = NULL;
    HRESULT hr;

#define TST_ECP_TIMER       (1ULL << 0)
#define TST_ECP_WINUI_NAV   (1ULL << 1)
#define TST_ECP_RICH_EDIT   (1ULL << 2)
#define TST_ECP_INK_CANVAS  (1ULL << 3)
#define TST_ECP_VISSTATE    (1ULL << 4)
#define TST_ECP_THEMESHADOW (1ULL << 5)
#define TST_ECP_TRANSFORM   (1ULL << 6)
#define TST_ECP_MATRIX      (1ULL << 7)
#define TST_ECP_LOADED_IMG  (1ULL << 8)
#define TST_ECP_MENUFLYOUT  (1ULL << 9)
#define TST_ECP_BITMAP_ICON (1ULL << 10)
#define TST_ECP_ICON_ELEM   (1ULL << 11)

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_cls_eval = (void *)GetProcAddress( hmod, "uwp_test_classify_cache_eval" );
    p_cls_reset = (void *)GetProcAddress( hmod, "uwp_test_classify_cache_reset" );
    p_ecp_eval = (void *)GetProcAddress( hmod, "uwp_test_elem_create_plan_eval" );
    p_ecp_reset = (void *)GetProcAddress( hmod, "uwp_test_elem_create_plan_reset" );
    p_stats = (void *)GetProcAddress( hmod, "uwp_test_xaml_name_cache_stats" );
    p_create = (void *)GetProcAddress( hmod, "uwp_element_create_typed" );
    ok( !!p_cls_eval, "uwp_test_classify_cache_eval not exported\n" );
    ok( !!p_cls_reset, "uwp_test_classify_cache_reset not exported\n" );
    ok( !!p_ecp_eval, "uwp_test_elem_create_plan_eval not exported\n" );
    ok( !!p_ecp_reset, "uwp_test_elem_create_plan_reset not exported\n" );
    ok( !!p_stats, "uwp_test_xaml_name_cache_stats not exported\n" );
    ok( !!p_create, "uwp_element_create_typed not exported\n" );
    if (!p_cls_eval || !p_cls_reset || !p_ecp_eval || !p_ecp_reset || !p_stats || !p_create)
        return;

    p_cls_reset();
    p_ecp_reset();

    /* classify cache: first call computes (miss), repeat hits with identical kind. */
    memset( cout, 0, sizeof(cout) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.TextBox", cout ) && !cout[1],
        "TextBox classify first cached %llu\n", (unsigned long long)cout[1] );
    kind_textbox = cout[0];
    memset( cout2, 0, sizeof(cout2) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.TextBox", cout2 ) &&
        cout2[1] && cout2[0] == kind_textbox,
        "TextBox classify repeat cached %llu kind %llu/%llu\n",
        (unsigned long long)cout2[1], (unsigned long long)cout2[0],
        (unsigned long long)kind_textbox );
    memset( st, 0, sizeof(st) );
    p_stats( st );
    ok( st[0] == 1 && st[1] == 1, "classify stats hit=%llu miss=%llu\n",
        (unsigned long long)st[0], (unsigned long long)st[1] );

    /* Different class names must miss and occupy separate entries: ComboBoxItem
     * vs ComboBox are both generic-kind but must not alias each other. */
    memset( cout, 0, sizeof(cout) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.ComboBox", cout ) && !cout[1],
        "ComboBox classify first cached %llu\n", (unsigned long long)cout[1] );
    kind_combobox = cout[0];
    memset( cout2, 0, sizeof(cout2) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.ComboBoxItem", cout2 ) && !cout2[1],
        "ComboBoxItem classify first cached %llu\n", (unsigned long long)cout2[1] );
    ok( cout2[0] == kind_combobox, "ComboBoxItem kind %llu != ComboBox kind %llu\n",
        (unsigned long long)cout2[0], (unsigned long long)kind_combobox );
    {
        UINT64 a[2], b[2];
        memset( a, 0, sizeof(a) );
        ok( p_cls_eval( L"Windows.UI.Xaml.Controls.ComboBox", a ) && a[1] && a[0] == kind_combobox,
            "ComboBox repeat cached %llu\n", (unsigned long long)a[1] );
        memset( b, 0, sizeof(b) );
        ok( p_cls_eval( L"Windows.UI.Xaml.Controls.ComboBoxItem", b ) && b[1] && b[0] == kind_combobox,
            "ComboBoxItem repeat cached %llu\n", (unsigned long long)b[1] );
    }

    /* Inherited suffix names stay distinct from their base types in classify:
     * Frame vs FrameworkElement, InkCanvas (Canvas -> Grid) vs TextBox, plus
     * NavigationViewItem/Pivot/PivotItem/TabView/TabViewItem kind semantics. */
    memset( cout, 0, sizeof(cout) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.Frame", cout ) && !cout[1],
        "Frame classify cached %llu\n", (unsigned long long)cout[1] );
    kind_frame = cout[0];
    memset( cout2, 0, sizeof(cout2) );
    ok( p_cls_eval( L"Windows.UI.Xaml.FrameworkElement", cout2 ) && !cout2[1],
        "FrameworkElement classify cached %llu\n", (unsigned long long)cout2[1] );
    kind_fw = cout2[0];
    ok( kind_frame != kind_fw, "Frame kind %llu == FrameworkElement kind %llu\n",
        (unsigned long long)kind_frame, (unsigned long long)kind_fw );

    memset( cout, 0, sizeof(cout) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.NavigationViewItem", cout ) && !cout[1],
        "NavigationViewItem classify cached %llu\n", (unsigned long long)cout[1] );
    kind_nav = cout[0];
    memset( cout2, 0, sizeof(cout2) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.NavigationViewItem", cout2 ) &&
        cout2[1] && cout2[0] == kind_nav,
        "NavigationViewItem classify repeat cached %llu\n", (unsigned long long)cout2[1] );

    memset( cout, 0, sizeof(cout) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.Pivot", cout ) && !cout[1],
        "Pivot classify cached %llu\n", (unsigned long long)cout[1] );
    kind_piv = cout[0];
    memset( cout2, 0, sizeof(cout2) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.PivotItem", cout2 ) && !cout2[1],
        "PivotItem classify cached %llu\n", (unsigned long long)cout2[1] );
    ok( cout2[0] == kind_piv && kind_piv == kind_nav,
        "Pivot/PivotItem/NavigationViewItem kinds %llu/%llu/%llu\n",
        (unsigned long long)kind_piv, (unsigned long long)cout2[0],
        (unsigned long long)kind_nav );
    memset( cout, 0, sizeof(cout) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.PivotItem", cout ) && cout[1],
        "PivotItem classify repeat cached %llu\n", (unsigned long long)cout[1] );

    memset( cout, 0, sizeof(cout) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.TabView", cout ) && !cout[1],
        "TabView classify cached %llu\n", (unsigned long long)cout[1] );
    kind_tab = cout[0];
    memset( cout2, 0, sizeof(cout2) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.TabViewItem", cout2 ) && !cout2[1],
        "TabViewItem classify cached %llu\n", (unsigned long long)cout2[1] );
    ok( cout2[0] == kind_tab, "TabViewItem kind %llu != TabView kind %llu\n",
        (unsigned long long)cout2[0], (unsigned long long)kind_tab );
    memset( cout, 0, sizeof(cout) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.TabViewItem", cout ) && cout[1],
        "TabViewItem classify repeat cached %llu\n", (unsigned long long)cout[1] );

    memset( cout, 0, sizeof(cout) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.InkCanvas", cout ) && !cout[1],
        "InkCanvas classify cached %llu\n", (unsigned long long)cout[1] );
    ok( cout[0] != kind_textbox, "InkCanvas kind %llu == TextBox kind %llu\n",
        (unsigned long long)cout[0], (unsigned long long)kind_textbox );

    /* Element-create plan cache: TextBox first miss, repeat hit with same
     * kind + predicate bits (no RichEditBox/Canvas/Transform etc. bits). */
    p_ecp_reset();
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.TextBox", eout ) &&
        !eout[2] && eout[0] == kind_textbox && eout[1] == 0,
        "TextBox create plan first kind=%llu bits=%llx cached=%llu\n",
        (unsigned long long)eout[0], (unsigned long long)eout[1],
        (unsigned long long)eout[2] );
    {
        UINT64 prev_kind = eout[0], prev_bits = eout[1];
        memset( eout2, 0, sizeof(eout2) );
        ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.TextBox", eout2 ) &&
            eout2[2] && eout2[0] == prev_kind && eout2[1] == prev_bits,
            "TextBox create plan repeat kind=%llu bits=%llx cached=%llu\n",
            (unsigned long long)eout2[0], (unsigned long long)eout2[1],
            (unsigned long long)eout2[2] );
    }
    memset( st, 0, sizeof(st) );
    p_stats( st );
    ok( st[2] == 1 && st[3] == 1, "create plan stats hit=%llu miss=%llu\n",
        (unsigned long long)st[2], (unsigned long long)st[3] );

    /* Edge classes: ComboBoxItem vs ComboBox, NavigationViewItem, TabViewItem,
     * PivotItem and TextBox keep separate cache entries and predicate bits. */
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.ComboBox", eout ) && !eout[2] && eout[1] == 0,
        "ComboBox create plan bits=%llx cached=%llu\n",
        (unsigned long long)eout[1], (unsigned long long)eout[2] );
    memset( eout2, 0, sizeof(eout2) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.ComboBoxItem", eout2 ) &&
        !eout2[2] && eout2[1] == 0,
        "ComboBoxItem create plan bits=%llx cached=%llu\n",
        (unsigned long long)eout2[1], (unsigned long long)eout2[2] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.ComboBox", eout ) && eout[2] && eout[1] == 0,
        "ComboBox create plan repeat cached=%llu\n", (unsigned long long)eout[2] );
    memset( eout2, 0, sizeof(eout2) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.ComboBoxItem", eout2 ) && eout2[2] &&
        eout2[1] == 0,
        "ComboBoxItem create plan repeat cached=%llu\n", (unsigned long long)eout2[2] );

    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.NavigationViewItem", eout ) &&
        !eout[2] && eout[1] == 0 && eout[0] == kind_nav,
        "NavigationViewItem create plan kind=%llu bits=%llx\n",
        (unsigned long long)eout[0], (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.PivotItem", eout ) &&
        !eout[2] && eout[1] == 0,
        "PivotItem create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.TabViewItem", eout ) &&
        !eout[2] && eout[1] == 0,
        "TabViewItem create plan bits=%llx\n", (unsigned long long)eout[1] );

    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.NavigationView", eout ) &&
        !eout[2] && !(eout[1] & TST_ECP_WINUI_NAV) && eout[0] == kind_nav,
        "UWP NavigationView create plan kind=%llu bits=%llx\n",
        (unsigned long long)eout[0], (unsigned long long)eout[1] );
    memset( eout2, 0, sizeof(eout2) );
    ok( p_ecp_eval( L"Microsoft.UI.Xaml.Controls.NavigationView", eout2 ) &&
        !eout2[2] && (eout2[1] & TST_ECP_WINUI_NAV) && eout2[0] == kind_nav,
        "WinUI NavigationView create plan kind=%llu bits=%llx\n",
        (unsigned long long)eout2[0], (unsigned long long)eout2[1] );

    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.Frame", eout ) &&
        !eout[2] && eout[0] == kind_frame && eout[1] == 0,
        "Frame create plan kind=%llu bits=%llx\n",
        (unsigned long long)eout[0], (unsigned long long)eout[1] );
    memset( eout2, 0, sizeof(eout2) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.FrameworkElement", eout2 ) &&
        !eout2[2] && eout2[0] == kind_fw && eout2[1] == 0,
        "FrameworkElement create plan kind=%llu bits=%llx\n",
        (unsigned long long)eout2[0], (unsigned long long)eout2[1] );

    /* RichEditBox / InkCanvas / TransformGroup / MatrixTransform /
     * LoadedImageSurface / BitmapIconSource / IconSourceElement / MenuFlyout
     * predicate bits and exact-name edges. */
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.RichEditBox", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_RICH_EDIT) && !(eout[1] & TST_ECP_INK_CANVAS),
        "RichEditBox create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout2, 0, sizeof(eout2) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.RichEditBox", eout2 ) &&
        eout2[2] && eout2[1] == eout[1],
        "RichEditBox create plan repeat cached=%llu bits=%llx\n",
        (unsigned long long)eout2[2], (unsigned long long)eout2[1] );

    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.InkCanvas", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_INK_CANVAS) && !(eout[1] & TST_ECP_RICH_EDIT),
        "InkCanvas create plan bits=%llx\n", (unsigned long long)eout[1] );

    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.TransformGroup", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_TRANSFORM) && !(eout[1] & TST_ECP_MATRIX),
        "TransformGroup create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.MatrixTransform", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_MATRIX) && !(eout[1] & TST_ECP_TRANSFORM),
        "MatrixTransform create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.Image", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_LOADED_IMG) == 0,
        "Image create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Media.LoadedImageSurface", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_LOADED_IMG),
        "LoadedImageSurface create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Media.Imaging.BitmapIconSource", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_BITMAP_ICON) && !(eout[1] & TST_ECP_ICON_ELEM),
        "BitmapIconSource create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.IconSourceElement", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_ICON_ELEM) && !(eout[1] & TST_ECP_BITMAP_ICON),
        "IconSourceElement create plan bits=%llx\n", (unsigned long long)eout[1] );

    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.MenuFlyout", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_MENUFLYOUT),
        "MenuFlyout create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Microsoft.UI.Xaml.Controls.MenuFlyout", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_MENUFLYOUT),
        "WinUI MenuFlyout create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.MenuFlyoutItem", eout ) &&
        !eout[2] && !(eout[1] & TST_ECP_MENUFLYOUT),
        "MenuFlyoutItem create plan bits=%llx\n", (unsigned long long)eout[1] );

    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.VisualState", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_VISSTATE),
        "VisualState create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.VisualStateGroup", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_VISSTATE),
        "VisualStateGroup create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.VisualStateManager", eout ) &&
        !eout[2] && !(eout[1] & TST_ECP_VISSTATE),
        "VisualStateManager create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Media.ThemeShadow", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_THEMESHADOW),
        "ThemeShadow create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.DispatcherTimer", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_TIMER),
        "DispatcherTimer create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Microsoft.UI.Xaml.DispatcherTimer", eout ) &&
        !eout[2] && (eout[1] & TST_ECP_TIMER),
        "WinUI DispatcherTimer create plan bits=%llx\n", (unsigned long long)eout[1] );
    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"DispatcherTimer", eout ) &&
        !eout[2] && !(eout[1] & TST_ECP_TIMER),
        "bare DispatcherTimer create plan bits=%llx\n", (unsigned long long)eout[1] );

    /* Real element-create path: two creations of the same class hit the plan
     * cache (first create computes classify once), and a fresh class misses. */
    p_ecp_reset();
    p_cls_reset();
    p_stats( st );
    ok( st[0] == 0 && st[1] == 0 && st[2] == 0 && st[3] == 0,
        "reset stats classify %llu/%llu create %llu/%llu\n",
        (unsigned long long)st[0], (unsigned long long)st[1],
        (unsigned long long)st[2], (unsigned long long)st[3] );

    hr = p_create( L"Windows.UI.Xaml.Controls.RichEditBox", (void **)&inst1 );
    ok( SUCCEEDED(hr) && inst1, "element_create_typed(RichEditBox) hr %#lx inst %p\n", hr, inst1 );
    hr = p_create( L"Windows.UI.Xaml.Controls.RichEditBox", (void **)&inst2 );
    ok( SUCCEEDED(hr) && inst2, "element_create_typed(RichEditBox x2) hr %#lx inst %p\n", hr, inst2 );
    if (inst1) IInspectable_Release( inst1 );
    if (inst2) IInspectable_Release( inst2 );

    memset( st, 0, sizeof(st) );
    p_stats( st );
    ok( st[2] == 1 && st[3] == 1 && st[0] == 0 && st[1] == 1,
        "element_create plan stats classify %llu/%llu create %llu/%llu\n",
        (unsigned long long)st[0], (unsigned long long)st[1],
        (unsigned long long)st[2], (unsigned long long)st[3] );

    memset( eout, 0, sizeof(eout) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.RichEditBox", eout ) &&
        eout[2] && (eout[1] & TST_ECP_RICH_EDIT),
        "RichEditBox cached after create bits=%llx cached=%llu\n",
        (unsigned long long)eout[1], (unsigned long long)eout[2] );
    memset( cout, 0, sizeof(cout) );
    ok( p_cls_eval( L"Windows.UI.Xaml.Controls.RichEditBox", cout ) &&
        cout[1] && cout[0] == eout[0],
        "RichEditBox classify cached after create kind=%llu cached=%llu\n",
        (unsigned long long)cout[0], (unsigned long long)cout[1] );

    memset( eout2, 0, sizeof(eout2) );
    ok( p_ecp_eval( L"Windows.UI.Xaml.Controls.InkCanvas", eout2 ) &&
        !eout2[2] && (eout2[1] & TST_ECP_INK_CANVAS),
        "fresh InkCanvas create plan miss bits=%llx cached=%llu\n",
        (unsigned long long)eout2[1], (unsigned long long)eout2[2] );

#undef TST_ECP_TIMER
#undef TST_ECP_WINUI_NAV
#undef TST_ECP_RICH_EDIT
#undef TST_ECP_INK_CANVAS
#undef TST_ECP_VISSTATE
#undef TST_ECP_THEMESHADOW
#undef TST_ECP_TRANSFORM
#undef TST_ECP_MATRIX
#undef TST_ECP_LOADED_IMG
#undef TST_ECP_MENUFLYOUT
#undef TST_ECP_BITMAP_ICON
#undef TST_ECP_ICON_ELEM
}

static void test_ClassFlagsPlanCache(void)
{
    BOOL (CDECL *p_eval)( const WCHAR *, const WCHAR *, UINT64 * ) = NULL;
    BOOL (CDECL *p_elem)( void *, UINT64 * ) = NULL;
    void (CDECL *p_reset)( void ) = NULL;
    HRESULT (WINAPI *p_create)( const WCHAR *, void ** ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    UINT64 out[3], prev_flags, prev_flags2;
    IInspectable *tb = NULL;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_eval  = (void *)GetProcAddress( hmod, "uwp_test_class_flags_eval" );
    p_elem  = (void *)GetProcAddress( hmod, "uwp_test_element_class_flags" );
    p_reset = (void *)GetProcAddress( hmod, "uwp_test_class_flags_cache_reset" );
    p_create = (void *)GetProcAddress( hmod, "uwp_element_create_typed" );
    ok( !!p_eval, "uwp_test_class_flags_eval not exported\n" );
    ok( !!p_elem, "uwp_test_element_class_flags not exported\n" );
    ok( !!p_reset, "uwp_test_class_flags_cache_reset not exported\n" );
    ok( !!p_create, "uwp_element_create_typed not exported\n" );
    if (!p_eval || !p_elem || !p_reset || !p_create) return;

    p_reset();

    /* First sync computes the masks (miss); a repeat on the same class/style
     * key must hit the plan cache and return identical masks. */
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.TextBox", L"", out ) &&
        !out[2] && (out[0] & (1ULL << 2)) && (out[0] & (1ULL << 62)) &&
        !(out[0] & (1ULL << 19)),
        "TextBox first eval flags %llx flags2 %llx cached %llu\n",
        (unsigned long long)out[0], (unsigned long long)out[1], (unsigned long long)out[2] );
    prev_flags = out[0];
    prev_flags2 = out[1];
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.TextBox", L"", out ) &&
        out[2] && out[0] == prev_flags && out[1] == prev_flags2,
        "TextBox cached eval flags %llx/%llx cached %llu\n",
        (unsigned long long)out[0], (unsigned long long)out[1], (unsigned long long)out[2] );

    /* The default style key is part of the cache key: the same class name with
     * a NavigationViewItem style key resolves NAV_ITEM and misses separately. */
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.TextBox",
                L"Microsoft.UI.Xaml.Controls.NavigationViewItem", out ) &&
        !out[2] && (out[0] & (1ULL << 9)) && out[0] != prev_flags,
        "TextBox with NavViewItem style key flags %llx cached %llu\n",
        (unsigned long long)out[0], (unsigned long long)out[2] );
    prev_flags = out[0];
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.TextBox",
                L"Microsoft.UI.Xaml.Controls.NavigationViewItem", out ) &&
        out[2] && out[0] == prev_flags,
        "dsk-keyed entry cached hit flags %llx cached %llu\n",
        (unsigned long long)out[0], (unsigned long long)out[2] );

    /* ComboBox / ComboBoxItem exclusion and Item substring semantics. */
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.ComboBox", L"", out ) &&
        (out[0] & (1ULL << 6)) && !(out[0] & (1ULL << 19)),
        "ComboBox flags %llx\n", (unsigned long long)out[0] );
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.ComboBoxItem", L"", out ) &&
        !(out[0] & (1ULL << 6)) && (out[0] & (1ULL << 19)),
        "ComboBoxItem flags %llx\n", (unsigned long long)out[0] );

    /* Pivot / PivotItem and TabView / TabViewItem exclusive branches. */
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.Pivot", L"", out ) &&
        (out[0] & (1ULL << 25)) && !(out[0] & (1ULL << 26)),
        "Pivot flags %llx\n", (unsigned long long)out[0] );
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.PivotItem", L"", out ) &&
        !(out[0] & (1ULL << 25)) && (out[0] & (1ULL << 26)),
        "PivotItem flags %llx\n", (unsigned long long)out[0] );
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.TabView", L"", out ) &&
        (out[0] & (1ULL << 36)),
        "TabView flags %llx\n", (unsigned long long)out[0] );
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.TabViewItem", L"", out ) &&
        !(out[0] & (1ULL << 36)) && (out[0] & (1ULL << 19)),
        "TabViewItem flags %llx\n", (unsigned long long)out[0] );

    /* WinUI NavigationView: exact NAV_VIEW, substring NAV_VIEW_ANY and the
     * secondary flags2 bits all remain in the cached entry. */
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Microsoft.UI.Xaml.Controls.NavigationView", L"", out ) &&
        (out[0] & (1ULL << 7)) && (out[0] & (1ULL << 8)) && (out[0] & (1ULL << 61)) &&
        (out[1] & (1ULL << 5)) && (out[1] & (1ULL << 19)),
        "NavigationView flags %llx flags2 %llx\n",
        (unsigned long long)out[0], (unsigned long long)out[1] );

    /* Dependency-object dispatch predicates are cached class bits too:
     * ContentPresenter, SplitView substring, and the display-text class set
     * (OverflowTextBlock/TabsBarItem/TabViewItem/MenuBarItem substrings plus
     * exact Control/ListViewItem). */
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.ContentPresenter", L"", out ) &&
        (out[1] & (1ULL << 47)) && !(out[1] & (1ULL << 46)),
        "ContentPresenter flags2 %llx\n", (unsigned long long)out[1] );
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Microsoft.UI.Xaml.Controls.SplitView", L"", out ) &&
        (out[1] & (1ULL << 46)),
        "SplitView flags2 %llx\n", (unsigned long long)out[1] );
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.Control", L"", out ) &&
        (out[1] & (1ULL << 48)),
        "Control display-text flags2 %llx\n", (unsigned long long)out[1] );
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.ListViewItem", L"", out ) &&
        (out[1] & (1ULL << 48)),
        "ListViewItem display-text flags2 %llx\n", (unsigned long long)out[1] );
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.OverflowTextBlock", L"", out ) &&
        (out[1] & (1ULL << 48)),
        "OverflowTextBlock display-text flags2 %llx\n", (unsigned long long)out[1] );
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.TabViewItem", L"", out ) &&
        (out[1] & (1ULL << 48)) && !(out[1] & (1ULL << 46)),
        "TabViewItem display-text flags2 %llx\n", (unsigned long long)out[1] );
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.Button", L"", out ) &&
        !(out[1] & (1ULL << 46)) && !(out[1] & (1ULL << 47)) && !(out[1] & (1ULL << 48)),
        "Button dispatch flags2 %llx\n", (unsigned long long)out[1] );

    /* Real element path: element sync applies the cached masks to class_flags. */
    if (FAILED( p_create( L"Windows.UI.Xaml.Controls.TextBox", (void **)&tb ) ) || !tb)
    {
        ok( FALSE, "element_create_typed(TextBox) failed\n" );
        return;
    }
    memset( out, 0, sizeof(out) );
    ok( p_elem( tb, out ) && (out[0] & (1ULL << 2)) && (out[0] & (1ULL << 62)),
        "element TextBox class_flags %llx flags2 %llx\n",
        (unsigned long long)out[0], (unsigned long long)out[1] );
    IInspectable_Release( tb );
}

static void test_RdBucketHashFind(void)
{
    void * (CDECL *p_up)( void *, const WCHAR * ) = NULL;
    void * (CDECL *p_find)( void *, const WCHAR * ) = NULL;
    void (CDECL *p_stats)( UINT64 * ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    static int sentinel, sentinel2;
    void *ea, *eb, *e2, *found;
    UINT64 before[4], after[4];
    WCHAR name[32];
    int i;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_up = (void *)GetProcAddress( hmod, "uwp_test_rd_bucket_upsert" );
    p_find = (void *)GetProcAddress( hmod, "uwp_test_rd_bucket_find" );
    p_stats = (void *)GetProcAddress( hmod, "uwp_test_rd_bucket_stats" );
    ok( !!p_up, "uwp_test_rd_bucket_upsert not exported\n" );
    ok( !!p_find, "uwp_test_rd_bucket_find not exported\n" );
    ok( !!p_stats, "uwp_test_rd_bucket_stats not exported\n" );
    if (!p_up || !p_find || !p_stats) return;

    /* HashCollideA and HashCollideB9 have equal low-6-bit FNV-64 bucket
     * indices but different full hashes (slot capacity starts at 64). */
    ea = p_up( &sentinel, L"HashCollideA" );
    eb = p_up( &sentinel, L"HashCollideB9" );
    ok( ea && eb && ea != eb, "upsert colliders %p %p\n", ea, eb );
    ok( p_up( &sentinel, L"HashCollideA" ) == ea, "duplicate upsert did not return same entry\n" );
    ok( p_find( &sentinel, L"HashCollideA" ) == ea, "find HashCollideA mismatch\n" );
    ok( p_find( &sentinel, L"HashCollideB9" ) == eb, "find HashCollideB9 mismatch\n" );
    ok( !p_find( &sentinel, L"hashcollidea" ), "case-different lookup unexpectedly matched\n" );
    ok( !p_find( &sentinel, L"HashCollideB" ), "prefix lookup unexpectedly matched\n" );
    ok( !p_find( &sentinel, L"NoSuchResourceKeyXYZ" ), "unknown key unexpectedly matched\n" );
    ok( !p_find( &sentinel2, L"HashCollideA" ), "lookup in uncreated bucket matched\n" );

    memset( before, 0, sizeof(before) );
    p_stats( before );
    found = p_find( &sentinel, L"HashCollideB9" );
    memset( after, 0, sizeof(after) );
    p_stats( after );
    ok( found == eb, "colliding lookup returned %p\n", found );
    ok( after[0] == before[0] + 1 && after[1] == before[1] + 1 &&
        after[2] == before[2] + 1 && after[3] == before[3] + 1,
        "hash filter counters calls %llu matches %llu skips %llu str_eqs %llu\n",
        (unsigned long long)(after[0] - before[0]),
        (unsigned long long)(after[1] - before[1]),
        (unsigned long long)(after[2] - before[2]),
        (unsigned long long)(after[3] - before[3]) );

    /* Rehash path: insert enough keys to grow the slot table and verify every
     * stored key still resolves to its own entry. */
    for (i = 0; i < 48; i++)
    {
        lstrcpyW( name, L"RehashKey" );
        name[9] = L'A' + i / 26;
        name[10] = L'a' + i % 26;
        name[11] = 0;
        e2 = p_up( &sentinel, name );
        ok( e2 != NULL, "upsert %d failed\n", i );
        found = p_find( &sentinel, name );
        ok( found != NULL, "find %s after rehash returned NULL\n", debugstr_w(name) );
    }
    ok( p_find( &sentinel, L"HashCollideA" ) == ea && p_find( &sentinel, L"HashCollideB9" ) == eb,
        "collider entries lost across rehash\n" );
}

static void test_DpNameDispatchMap(void)
{
    int (CDECL *p_id)( const WCHAR * ) = NULL;
    void (CDECL *p_stats)( UINT64 * ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    UINT64 before[3], after[3];
    int id_text, id_content, id_header, id_item, id_sel, id_pane, id_dc, id_title, id_meta;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_id = (void *)GetProcAddress( hmod, "uwp_test_dp_name_id" );
    p_stats = (void *)GetProcAddress( hmod, "uwp_test_dp_name_stats" );
    ok( !!p_id, "uwp_test_dp_name_id not exported\n" );
    ok( !!p_stats, "uwp_test_dp_name_stats not exported\n" );
    if (!p_id || !p_stats) return;

    id_text    = p_id( L"Text" );
    id_content = p_id( L"Content" );
    id_header  = p_id( L"Header" );
    id_item    = p_id( L"ItemsSource" );
    id_sel     = p_id( L"SelectedItem" );
    id_pane    = p_id( L"IsPaneOpen" );
    id_dc      = p_id( L"DataContext" );
    id_title   = p_id( L"Title" );
    id_meta    = p_id( L"LocalizedControlType" );
    ok( id_text && id_content && id_header && id_item && id_sel && id_pane && id_dc && id_title && id_meta,
        "known ids %d %d %d %d %d %d %d %d %d\n",
        id_text, id_content, id_header, id_item, id_sel, id_pane, id_dc, id_title, id_meta );
    ok( id_text != id_content && id_content != id_header && id_header != id_item &&
        id_item != id_sel && id_sel != id_pane && id_pane != id_dc && id_dc != id_title &&
        id_title != id_meta, "known property ids must be distinct\n" );
    ok( p_id( L"Text" ) == id_text && p_id( L"Content" ) == id_content,
        "repeat lookups must return stable ids\n" );

    /* Case-sensitive and unknown names resolve to the miss id; empty does not
     * count as a lookup. */
    ok( p_id( L"text" ) == 0 && p_id( L"CONTENT" ) == 0 && p_id( L"IsPaneOpenX" ) == 0,
        "case-different/unknown names must miss\n" );

    memset( before, 0, sizeof(before) );
    p_stats( before );
    ok( p_id( L"Text" ) == id_text && p_id( L"Header" ) == id_header &&
        p_id( L"NoSuchPropertyXYZ" ) == 0 && p_id( L"Text" ) == id_text &&
        p_id( L"" ) == 0,
        "lookup sequence returned unexpected ids\n" );
    memset( after, 0, sizeof(after) );
    p_stats( after );
    ok( after[0] == before[0] + 4 && after[1] == before[1] + 3 && after[2] == before[2] + 1,
        "dispatch map counters calls %llu hits %llu misses %llu\n",
        (unsigned long long)(after[0] - before[0]),
        (unsigned long long)(after[1] - before[1]),
        (unsigned long long)(after[2] - before[2]) );
}

static void test_ClassFlagsPlanHashFilter(void)
{
    BOOL (CDECL *p_eval)( const WCHAR *, const WCHAR *, UINT64 * ) = NULL;
    void (CDECL *p_reset)( void ) = NULL;
    void (CDECL *p_stats)( UINT64 * ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    UINT64 out[3], st0[8], st1[8], st2[8], st3[8], st4[8];
    UINT64 flags_a, flags2_a;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_eval  = (void *)GetProcAddress( hmod, "uwp_test_class_flags_eval" );
    p_reset = (void *)GetProcAddress( hmod, "uwp_test_class_flags_cache_reset" );
    p_stats = (void *)GetProcAddress( hmod, "uwp_test_class_flags_stats" );
    ok( !!p_eval && !!p_reset && !!p_stats, "class flags hooks missing\n" );
    if (!p_eval || !p_reset || !p_stats) return;

    /* Collider pair: same low-8-bit FNV-64 bucket (0x91) but different full
     * hashes.  The second miss must hash-skip the stored entry without any
     * string compare; the third call hits with one key compare. */
    p_reset();
    memset( out, 0, sizeof(out) );
    st0[0] = st0[1] = st0[2] = st0[3] = st0[4] = st0[5] = st0[6] = st0[7] = 0;
    p_stats( st0 );
    ok( p_eval( L"Windows.UI.Xaml.Controls.CollideTest26", L"", out ) && !out[2],
        "collider A eval flags %llx cached %llu\n",
        (unsigned long long)out[0], (unsigned long long)out[2] );
    flags_a = out[0];
    flags2_a = out[1];

    memset( st1, 0, sizeof(st1) );
    p_stats( st1 );
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.CollideTest80", L"", out ) && !out[2],
        "collider B eval cached %llu\n", (unsigned long long)out[2] );
    memset( st2, 0, sizeof(st2) );
    p_stats( st2 );
    ok( st2[2] == st1[2] + 2,
        "collider hash-skip delta %llu\n", (unsigned long long)(st2[2] - st1[2]) );
    ok( st2[3] == st1[3],
        "collider unexpectedly ran a string compare (delta %llu)\n",
        (unsigned long long)(st2[3] - st1[3]) );
    ok( st2[1] == st1[1] + 1, "collider B miss not counted\n" );

    memset( st3, 0, sizeof(st3) );
    p_stats( st3 );
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.CollideTest26", L"", out ) && out[2] &&
        out[0] == flags_a && out[1] == flags2_a,
        "collider A cached flags %llx/%llx cached %llu\n",
        (unsigned long long)out[0], (unsigned long long)out[1], (unsigned long long)out[2] );
    memset( st4, 0, sizeof(st4) );
    p_stats( st4 );
    ok( st4[0] == st3[0] + 1 && st4[2] == st3[2] + 1 && st4[3] == st3[3] + 1,
        "collider A hit counters hit %llu skip %llu str_eq %llu\n",
        (unsigned long long)(st4[0] - st3[0]),
        (unsigned long long)(st4[2] - st3[2]),
        (unsigned long long)(st4[3] - st3[3]) );

    /* Compute probes are gated by first-char presence and length: a short
     * class with few characters must skip probes yet still compute flags. */
    p_reset();
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"ClsCol13", L"", out ) && !out[2],
        "ClsCol13 eval cached %llu\n", (unsigned long long)out[2] );
    memset( st0, 0, sizeof(st0) );
    p_stats( st0 );
    ok( st0[4] > 0 && st0[5] > 0 && st0[7] > 0,
        "probe gating counters calls %llu skips %llu exact_skips %llu\n",
        (unsigned long long)st0[4], (unsigned long long)st0[5], (unsigned long long)st0[7] );

    p_reset();
    memset( out, 0, sizeof(out) );
    ok( p_eval( L"Windows.UI.Xaml.Controls.ContentPresenter", L"", out ) && !out[2] &&
        (out[1] & (1ULL << 47)) && !(out[1] & (1ULL << 46)),
        "ContentPresenter gated eval flags2 %llx cached %llu\n",
        (unsigned long long)out[1], (unsigned long long)out[2] );
    memset( st1, 0, sizeof(st1) );
    p_stats( st1 );
    ok( st1[6] > 0 && st1[5] > 0 && st1[7] > 0,
        "exact gating counters calls %llu skips %llu exact_skips %llu\n",
        (unsigned long long)st1[6], (unsigned long long)st1[5], (unsigned long long)st1[7] );
}

static BOOL test_find_is_element( void *found, void *ref_fe )
{
    void *qf = NULL;
    HRESULT hr;

    if (!found || !ref_fe) return FALSE;
    hr = IInspectable_QueryInterface( (IInspectable *)found, &IID_IFrameworkElement_test, &qf );
    if (hr != S_OK) return FALSE;
    IUnknown_Release( (IUnknown *)qf );
    return qf == ref_fe;
}

static void test_NameInternFindName(void)
{
    UINT32 (CDECL *p_id)( const WCHAR * ) = NULL;
    void (CDECL *p_stats)( UINT64 * ) = NULL;
    void (CDECL *p_reset)( void ) = NULL;
    BOOL (CDECL *p_find)( void *, const WCHAR *, void ** ) = NULL;
    BOOL (CDECL *p_setup)( void *, void *, const WCHAR * ) = NULL;
    HRESULT (WINAPI *p_create)( const WCHAR *, void ** ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    UINT64 st0[9], st1[9], st2[9], st3[9], st4[9];
    UINT32 id_a, id_b;
    HSTRING str = NULL;
    IInspectable *root = NULL, *c1 = NULL, *c2 = NULL, *found = NULL;
    void *fe1 = NULL, *fe2 = NULL;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_id   = (void *)GetProcAddress( hmod, "uwp_test_name_intern_id" );
    p_stats = (void *)GetProcAddress( hmod, "uwp_test_name_intern_stats" );
    p_reset = (void *)GetProcAddress( hmod, "uwp_test_name_intern_reset" );
    p_find = (void *)GetProcAddress( hmod, "uwp_test_findname_eval" );
    p_setup = (void *)GetProcAddress( hmod, "uwp_test_setup_named_child" );
    p_create = (void *)GetProcAddress( hmod, "uwp_element_create_typed" );
    ok( !!p_id && !!p_stats && !!p_reset && !!p_find && !!p_setup && !!p_create,
        "name intern/findname hooks missing\n" );
    if (!p_id || !p_stats || !p_reset || !p_find || !p_setup || !p_create) return;

    p_reset();
    id_a = p_id( L"RootSplitView" );
    id_b = p_id( L"HeaderText" );
    ok( id_a && id_b && id_a != id_b, "intern ids %u %u\n", id_a, id_b );
    ok( p_id( L"RootSplitView" ) == id_a && p_id( L"RootSplitView" ) == id_a,
        "intern id unstable\n" );
    ok( p_id( L"rootsplitview" ) && p_id( L"rootsplitview" ) != id_a,
        "intern lookup must stay case-sensitive\n" );

    memset( st1, 0, sizeof(st1) );
    p_stats( st1 );
    ok( p_id( L"RootSplitView" ) == id_a, "intern repeat returned wrong id\n" );
    memset( st2, 0, sizeof(st2) );
    p_stats( st2 );
    ok( st2[0] == st1[0] + 1 && st2[1] == st1[1] + 1 && st2[2] == st1[2],
        "intern counters calls %llu hits %llu misses %llu\n",
        (unsigned long long)(st2[0] - st1[0]),
        (unsigned long long)(st2[1] - st1[1]),
        (unsigned long long)(st2[2] - st1[2]) );

    /* NameCol62 / NameCol80 share the low-8-bit intern bucket (0x3c) with
     * different full hashes: the second insert hash-skips without a string
     * compare, the repeat lookup of NameCol80 matches by hash + inline eq. */
    p_reset();
    ok( p_id( L"NameCol62" ) != 0, "NameCol62 intern failed\n" );
    memset( st0, 0, sizeof(st0) );
    p_stats( st0 );
    ok( p_id( L"NameCol80" ) != 0, "NameCol80 intern failed\n" );
    memset( st1, 0, sizeof(st1) );
    p_stats( st1 );
    ok( st1[3] == st0[3] + 2 && st1[4] == st0[4] && st1[2] == st0[2] + 1,
        "intern collider counters hash_skip %llu str_eq %llu miss %llu\n",
        (unsigned long long)(st1[3] - st0[3]),
        (unsigned long long)(st1[4] - st0[4]),
        (unsigned long long)(st1[2] - st0[2]) );
    memset( st2, 0, sizeof(st2) );
    p_stats( st2 );
    ok( p_id( L"NameCol80" ) != 0, "NameCol80 repeat intern failed\n" );
    memset( st3, 0, sizeof(st3) );
    p_stats( st3 );
    ok( st3[3] == st2[3] && st3[4] == st2[4] + 1 && st3[1] == st2[1] + 1,
        "intern collider hit counters hash_skip %llu str_eq %llu hit %llu\n",
        (unsigned long long)(st3[3] - st2[3]),
        (unsigned long long)(st3[4] - st2[4]),
        (unsigned long long)(st3[1] - st2[1]) );

    p_reset();
    hr = p_create( L"Windows.UI.Xaml.Controls.Grid", (void **)&root );
    ok( hr == S_OK && root != NULL, "create root Grid hr %#lx\n", hr );
    hr = p_create( L"Windows.UI.Xaml.Controls.TextBox", (void **)&c1 );
    ok( hr == S_OK && c1 != NULL, "create child1 TextBox hr %#lx\n", hr );
    hr = p_create( L"Windows.UI.Xaml.Controls.TextBlock", (void **)&c2 );
    ok( hr == S_OK && c2 != NULL, "create child2 TextBlock hr %#lx\n", hr );
    if (!root || !c1 || !c2)
    {
        if (root) IInspectable_Release( root );
        if (c1) IInspectable_Release( c1 );
        if (c2) IInspectable_Release( c2 );
        return;
    }
    ok( p_setup( root, c1, L"RootSplitView" ) && p_setup( root, c2, L"HeaderText" ),
        "named child setup failed\n" );
    hr = IInspectable_QueryInterface( c1, &IID_IFrameworkElement_test, &fe1 );
    ok( hr == S_OK && fe1 != NULL, "QI IFrameworkElement on child1 hr %#lx\n", hr );
    hr = IInspectable_QueryInterface( c2, &IID_IFrameworkElement_test, &fe2 );
    ok( hr == S_OK && fe2 != NULL, "QI IFrameworkElement on child2 hr %#lx\n", hr );

    memset( st0, 0, sizeof(st0) );
    p_stats( st0 );
    found = NULL;
    ok( p_find( root, L"HeaderText", (void **)&found ) &&
        test_find_is_element( found, fe2 ),
        "FindName(HeaderText) found %p expected %p\n", found, fe2 );
    memset( st1, 0, sizeof(st1) );
    p_stats( st1 );
    ok( st1[5] == st0[5] + 1 && st1[6] == st0[6] + 1 && st1[7] == st0[7] &&
        st1[8] == st0[8] + 1,
        "FindName id-skip counters call %llu skip %llu str_eq %llu match %llu\n",
        (unsigned long long)(st1[5] - st0[5]),
        (unsigned long long)(st1[6] - st0[6]),
        (unsigned long long)(st1[7] - st0[7]),
        (unsigned long long)(st1[8] - st0[8]) );
    if (found) IInspectable_Release( found );
    found = NULL;

    /* Real IFrameworkElement::put_Name path must refresh the interned id. */
    if (fe2)
    {
        hr = WindowsCreateString( L"RenamedText", 11, &str );
        ok( hr == S_OK, "WindowsCreateString hr %#lx\n", hr );
        hr = ((const struct test_fe_iface *)fe2)->lpVtbl->put_Name( fe2, str );
        ok( hr == S_OK, "put_Name hr %#lx\n", hr );
        WindowsDeleteString( str );
    }

    memset( st2, 0, sizeof(st2) );
    p_stats( st2 );
    ok( !p_find( root, L"HeaderText", (void **)&found ) && !found,
        "old name still resolves after put_Name\n" );
    memset( st3, 0, sizeof(st3) );
    p_stats( st3 );
    ok( st3[5] == st2[5] + 1 && st3[8] == st2[8],
        "renamed old lookup counters call %llu match %llu\n",
        (unsigned long long)(st3[5] - st2[5]),
        (unsigned long long)(st3[8] - st2[8]) );

    memset( st2, 0, sizeof(st2) );
    p_stats( st2 );
    ok( p_find( root, L"RenamedText", (void **)&found ) &&
        test_find_is_element( found, fe2 ),
        "FindName(RenamedText) found %p expected %p\n", found, fe2 );
    memset( st3, 0, sizeof(st3) );
    p_stats( st3 );
    ok( st3[5] == st2[5] + 1 && st3[6] == st2[6] + 1 && st3[7] == st2[7] &&
        st3[8] == st2[8] + 1,
        "renamed lookup counters call %llu skip %llu str_eq %llu match %llu\n",
        (unsigned long long)(st3[5] - st2[5]),
        (unsigned long long)(st3[6] - st2[6]),
        (unsigned long long)(st3[7] - st2[7]),
        (unsigned long long)(st3[8] - st2[8]) );
    if (found) IInspectable_Release( found );
    found = NULL;

    ok( !p_find( root, L"rootSplitView", (void **)&found ) && !found,
        "case-different lookup unexpectedly matched\n" );
    ok( !p_find( root, L"NoSuchNameXYZ", (void **)&found ) && !found,
        "unknown lookup unexpectedly matched\n" );

    memset( st4, 0, sizeof(st4) );
    p_stats( st4 );
    ok( p_find( root, L"RootSplitView", (void **)&found ) &&
        test_find_is_element( found, fe1 ),
        "FindName(RootSplitView) found %p expected %p\n", found, fe1 );
    memset( st2, 0, sizeof(st2) );
    p_stats( st2 );
    ok( st2[6] == st4[6] && st2[7] == st4[7] && st2[8] == st4[8] + 1,
        "first-named match counters skip %llu str_eq %llu match %llu\n",
        (unsigned long long)(st2[6] - st4[6]),
        (unsigned long long)(st2[7] - st4[7]),
        (unsigned long long)(st2[8] - st4[8]) );
    if (found) IInspectable_Release( found );

    if (fe1) IUnknown_Release( (IUnknown *)fe1 );
    if (fe2) IUnknown_Release( (IUnknown *)fe2 );
    IInspectable_Release( c1 );
    IInspectable_Release( c2 );
    IInspectable_Release( root );
}

static void test_ElementPredicateCacheBits(void)
{
    BOOL (WINAPI *p_set_name)( void *, const WCHAR * ) = NULL;
    BOOL (WINAPI *p_name_flags)( void *, UINT64 * ) = NULL;
    BOOL (WINAPI *p_predicates)( void *, UINT64 * ) = NULL;
    BOOL (WINAPI *p_cls_flags)( void *, UINT64 * ) = NULL;
    BOOL (WINAPI *p_setup)( void *, void *, const WCHAR * ) = NULL;
    HRESULT (WINAPI *p_create)( const WCHAR *, void ** ) = NULL;
    int (WINAPI *p_dp_id)( const WCHAR * ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void *el = NULL, *parent = NULL, *child = NULL;
    UINT64 f[2], pred[6], cf[2];
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_set_name = (void *)GetProcAddress( hmod, "uwp_test_elem_set_name_raw" );
    p_name_flags = (void *)GetProcAddress( hmod, "uwp_test_elem_name_flags" );
    p_predicates = (void *)GetProcAddress( hmod, "uwp_test_elem_predicates" );
    p_cls_flags = (void *)GetProcAddress( hmod, "uwp_test_element_class_flags" );
    p_setup = (void *)GetProcAddress( hmod, "uwp_test_setup_named_child" );
    p_create = (void *)GetProcAddress( hmod, "uwp_element_create_typed" );
    p_dp_id = (void *)GetProcAddress( hmod, "uwp_test_dp_name_id" );
    ok( !!p_set_name && !!p_name_flags && !!p_predicates && !!p_cls_flags &&
        !!p_setup && !!p_create && !!p_dp_id, "element predicate cache hooks missing\n" );
    if (!p_set_name || !p_name_flags || !p_predicates || !p_cls_flags ||
        !p_setup || !p_create || !p_dp_id) return;

    hr = p_create( L"Windows.UI.Xaml.Controls.Grid", (void **)&el );
    ok( hr == S_OK && el != NULL, "create Grid hr %#lx\n", hr );
    if (!el) return;

    ok( p_set_name( el, L"SettingsItem" ) && p_name_flags( el, f ) &&
        (f[1] & (1ULL << 0)), "SettingsItem name flag missing (%#llx)\n", (unsigned long long)f[1] );
    ok( p_set_name( el, L"MainSearchBox" ) && p_name_flags( el, f ) &&
        (f[1] & (1ULL << 1)) && !(f[1] & (1ULL << 0)),
        "SearchBox rename flags stale/missing (%#llx)\n", (unsigned long long)f[1] );
    ok( p_set_name( el, L"InputSuggestBox" ) && p_name_flags( el, f ) &&
        (f[1] & (1ULL << 2)) && !(f[1] & (1ULL << 1)),
        "SuggestBox name flag wrong (%#llx)\n", (unsigned long long)f[1] );
    ok( p_set_name( el, L"FooterMenuItemsHost" ) && p_name_flags( el, f ) &&
        (f[1] & (1ULL << 6)) && (f[1] & (1ULL << 8)) && !(f[1] & (1ULL << 5)),
        "FooterMenuItemsHost flags wrong (%#llx)\n", (unsigned long long)f[1] );
    ok( p_set_name( el, L"MenuItemsHost" ) && p_name_flags( el, f ) &&
        (f[1] & (1ULL << 5)) && (f[1] & (1ULL << 7)) && !(f[1] & (1ULL << 8)),
        "MenuItemsHost flags wrong (%#llx)\n", (unsigned long long)f[1] );
    ok( p_set_name( el, L"TogglePaneButton" ) && p_name_flags( el, f ) &&
        (f[1] & (1ULL << 3)), "TogglePaneButton flag missing (%#llx)\n", (unsigned long long)f[1] );
    ok( p_set_name( el, L"CloseButton" ) && p_name_flags( el, f ) &&
        (f[1] & (1ULL << 4)) && !(f[1] & (1ULL << 3)),
        "CloseButton flag wrong (%#llx)\n", (unsigned long long)f[1] );
    ok( p_set_name( el, L"ContentRoot" ) && p_name_flags( el, f ) && (f[1] & (1ULL << 9)) &&
        p_set_name( el, L"TabRow" ) && p_name_flags( el, f ) && (f[1] & (1ULL << 10)) &&
        p_set_name( el, L"InitialsTextBlock" ) && p_name_flags( el, f ) && (f[1] & (1ULL << 11)) &&
        p_set_name( el, L"RootSplitView" ) && p_name_flags( el, f ) && (f[1] & (1ULL << 12)) &&
        p_set_name( el, L"ContentRootGrid" ) && p_name_flags( el, f ) && (f[1] & (1ULL << 13)) &&
        p_set_name( el, L"RootGrid" ) && p_name_flags( el, f ) && (f[1] & (1ULL << 14)) &&
        p_set_name( el, L"DialogSpace" ) && p_name_flags( el, f ) && (f[1] & (1ULL << 15)) &&
        p_set_name( el, L"CommandSpace" ) && p_name_flags( el, f ) && (f[1] & (1ULL << 16)) &&
        p_set_name( el, L"PrimaryButton" ) && p_name_flags( el, f ) && (f[1] & (1ULL << 17)) &&
        p_set_name( el, L"SecondaryButton" ) && p_name_flags( el, f ) && (f[1] & (1ULL << 18)) &&
        p_set_name( el, L"TabListView" ) && p_name_flags( el, f ) && (f[1] & (1ULL << 19)),
        "template part name flags missing\n" );
    ok( p_set_name( el, L"PlainName" ) && p_name_flags( el, f ) && !f[1] && f[0],
        "unknown name must have no flags but keep intern id (%#llx %#llx)\n",
        (unsigned long long)f[0], (unsigned long long)f[1] );
    ok( p_set_name( el, L"" ) && p_name_flags( el, f ) && !f[0] && !f[1],
        "empty name must clear id and flags (%#llx %#llx)\n",
        (unsigned long long)f[0], (unsigned long long)f[1] );
    ok( p_predicates( el, pred ) && pred[0] == 0 && pred[1] == 0 && pred[2] == 0 &&
        pred[3] == 0 && pred[4] == 0 && pred[5] == 0,
        "plain Grid predicates must be false (%llu %llu %llu %llu %llu)\n",
        (unsigned long long)pred[0], (unsigned long long)pred[1], (unsigned long long)pred[2],
        (unsigned long long)pred[3], (unsigned long long)pred[4] );

    ok( p_set_name( el, L"HeaderSearchBox" ) && p_predicates( el, pred ) &&
        pred[1] == 1 && (pred[5] & (1ULL << 1)),
        "SearchBox name must drive uwp_is_text_input (pred=%llu flags=%#llx)\n",
        (unsigned long long)pred[1], (unsigned long long)pred[5] );
    ok( p_set_name( el, L"SuggestBox" ) && p_predicates( el, pred ) && pred[1] == 1,
        "SuggestBox name must drive uwp_is_text_input\n" );
    IInspectable_Release( (IInspectable *)el );
    el = NULL;

#define TST_CREATE_CLS(cls) do { \
        hr = p_create( (cls), (void **)&el ); \
        ok( hr == S_OK && el != NULL, "create %s hr %#lx\n", debugstr_w(cls), hr ); \
        if (!el) return; \
        ok( p_cls_flags( el, cf ), "class flag sync failed for %s\n", debugstr_w(cls) ); \
    } while (0)

    TST_CREATE_CLS( L"Microsoft.UI.Xaml.Controls.TwoPaneView" );
    ok( (cf[1] & (1ULL << 24)) && (cf[1] & (1ULL << 62)) &&
        p_predicates( el, pred ) && pred[0] == 1,
        "TwoPaneView class bit/predicate missing (%#llx)\n", (unsigned long long)cf[1] );
    IInspectable_Release( (IInspectable *)el ); el = NULL;

    TST_CREATE_CLS( L"Microsoft.UI.Xaml.Controls.AnimatedIcon" );
    ok( (cf[1] & (1ULL << 25)) && (cf[1] & (1ULL << 57)) &&
        p_predicates( el, pred ) && pred[2] == 1,
        "AnimatedIcon class bit/predicate missing (%#llx)\n", (unsigned long long)cf[1] );
    IInspectable_Release( (IInspectable *)el ); el = NULL;

    TST_CREATE_CLS( L"Windows.UI.Xaml.Controls.AnimatedIconSource" );
    ok( !(cf[1] & (1ULL << 57)) && p_predicates( el, pred ) && pred[2] == 0,
        "AnimatedIconSource must not match animated icon predicate (%#llx)\n", (unsigned long long)cf[1] );
    IInspectable_Release( (IInspectable *)el ); el = NULL;

    TST_CREATE_CLS( L"Windows.UI.Xaml.Controls.AnimatedIcon" );
    ok( (cf[1] & (1ULL << 57)) && !(cf[1] & (1ULL << 25)) &&
        p_predicates( el, pred ) && pred[2] == 1,
        "substring AnimatedIcon predicate mismatch (%#llx)\n", (unsigned long long)cf[1] );
    IInspectable_Release( (IInspectable *)el ); el = NULL;

    TST_CREATE_CLS( L"Windows.UI.Xaml.DeferredElement" );
    ok( (cf[1] & (1ULL << 49)) != 0, "DeferredElement exact bit missing (%#llx)\n", (unsigned long long)cf[1] );
    IInspectable_Release( (IInspectable *)el ); el = NULL;

    TST_CREATE_CLS( L"Windows.UI.Xaml.Media.ThemeShadow" );
    ok( (cf[1] & (1ULL << 50)) != 0, "ThemeShadow exact bit missing (%#llx)\n", (unsigned long long)cf[1] );
    IInspectable_Release( (IInspectable *)el ); el = NULL;

    TST_CREATE_CLS( L"Microsoft.UI.Xaml.Controls.TabView" );
    ok( (cf[1] & (1ULL << 51)) && !(cf[1] & (1ULL << 52)) && !(cf[1] & (1ULL << 53)) &&
        (cf[0] & (1ULL << 36)) && p_predicates( el, pred ) && pred[4] == 1,
        "TabView bits mismatch (%#llx %#llx)\n",
        (unsigned long long)cf[0], (unsigned long long)cf[1] );
    IInspectable_Release( (IInspectable *)el ); el = NULL;

    TST_CREATE_CLS( L"Microsoft.UI.Xaml.Controls.TabViewItem" );
    ok( (cf[1] & (1ULL << 51)) && (cf[1] & (1ULL << 52)) && !(cf[0] & (1ULL << 36)) &&
        p_predicates( el, pred ) && pred[4] == 0,
        "TabViewItem bits mismatch (%#llx %#llx)\n",
        (unsigned long long)cf[0], (unsigned long long)cf[1] );
    IInspectable_Release( (IInspectable *)el ); el = NULL;

    TST_CREATE_CLS( L"Microsoft.UI.Xaml.Controls.TabViewListView" );
    ok( (cf[1] & (1ULL << 51)) && (cf[1] & (1ULL << 53)) && !(cf[0] & (1ULL << 36)),
        "TabViewListView bits mismatch (%#llx %#llx)\n",
        (unsigned long long)cf[0], (unsigned long long)cf[1] );
    IInspectable_Release( (IInspectable *)el ); el = NULL;

    TST_CREATE_CLS( L"Windows.UI.Xaml.Controls.StackPanel" );
    ok( (cf[1] & (1ULL << 54)) && (cf[1] & (1ULL << 55)),
        "Panel/StackPanel substring bits missing (%#llx)\n", (unsigned long long)cf[1] );
    IInspectable_Release( (IInspectable *)el ); el = NULL;

    TST_CREATE_CLS( L"Windows.UI.Xaml.Controls.RadioButton" );
    ok( (cf[1] & (1ULL << 58)) != 0, "RadioButton exact bit missing (%#llx)\n", (unsigned long long)cf[1] );
    IInspectable_Release( (IInspectable *)el ); el = NULL;

    TST_CREATE_CLS( L"Windows.UI.Xaml.Controls.Viewbox" );
    ok( (cf[1] & (1ULL << 59)) != 0, "Viewbox substring bit missing (%#llx)\n", (unsigned long long)cf[1] );
    IInspectable_Release( (IInspectable *)el ); el = NULL;

    TST_CREATE_CLS( L"Windows.UI.Xaml.Data.Binding" );
    ok( (cf[1] & (1ULL << 61)) != 0, "UWP Binding exact bit missing (%#llx)\n", (unsigned long long)cf[1] );
    IInspectable_Release( (IInspectable *)el ); el = NULL;

    TST_CREATE_CLS( L"Windows.UI.Xaml.Controls.TextBox" );
    ok( p_predicates( el, pred ) && pred[1] == 1, "TextBox class flag must satisfy text input predicate\n" );
    IInspectable_Release( (IInspectable *)el ); el = NULL;
#undef TST_CREATE_CLS

    hr = p_create( L"Windows.UI.Xaml.Controls.Grid", (void **)&parent );
    hr = p_create( L"Windows.UI.Xaml.Controls.Button", (void **)&child );
    ok( hr == S_OK && parent && child, "create parent/child hr %#lx\n", hr );
    if (parent && child)
    {
        ok( p_set_name( parent, L"SettingsItem" ) && p_setup( parent, child, L"ChildName" ),
            "SettingsItem parent setup failed\n" );
        ok( p_predicates( child, pred ) && pred[3] == 1,
            "child must see SettingsItem ancestor predicate\n" );
        ok( p_set_name( parent, L"RenamedParent" ) && p_predicates( child, pred ) && pred[3] == 0,
            "renamed parent must clear SettingsItem ancestor predicate\n" );
    }
    if (child) IInspectable_Release( (IInspectable *)child );
    if (parent) IInspectable_Release( (IInspectable *)parent );

    {
        static const WCHAR *const ids[] =
        {
            L"Opacity", L"MaxLines", L"TextWrapping", L"FontWeight", L"TextAlignment",
            L"FlowDirection", L"MinWidth", L"MaxWidth", L"MinHeight", L"MaxHeight",
            L"Label", L"ButtonText", L"Description", L"Converter", L"ConverterParameter",
            L"SelectionBoxItem", L"FallbackIconSource", L"Child", L"Children", L"Items",
            L"MergedDictionaries", L"ThemeDictionaries", L"RowDefinitions",
            L"ColumnDefinitions", L"KeyboardAccelerators", L"Resources", L"ContextFlyout",
            L"Pane", L"MinWideModeWidth", L"MinTallModeHeight", L"Pane1", L"Pane2",
        };
        size_t i;
        int prev = p_dp_id( L"Width" );

        ok( prev != 0 && p_dp_id( L"Opacity" ) != 0 &&
            p_dp_id( L"Pane1" ) != 0 && p_dp_id( L"Pane2" ) != 0 &&
            p_dp_id( L"Pane1" ) != p_dp_id( L"Pane2" ) &&
            p_dp_id( L"NoSuchPropertyXYZ" ) == 0,
            "extended DP ids missing or unstable\n" );
        for (i = 0; i < ARRAY_SIZE(ids); i++)
        {
            int id = p_dp_id( ids[i] );
            if (!id || id == prev) break;
            prev = id;
        }
        ok( i == ARRAY_SIZE(ids), "extended DP id %s missing/duplicate\n",
            i < ARRAY_SIZE(ids) ? debugstr_w( ids[i] ) : "" );
    }
}

/* Phase A2a: app_identity.c IXamlMetadataProvider face moved to
 * winrt_object.h flat slots.  Reached through Application's inner
 * IXamlMetadataProvider query. */
static void test_WinrtCoreAppMetaProviderQi(void)
{
    static const GUID IID_IXamlMetadataProvider_WinUI =
        { 0xa96251f0, 0x2214, 0x5d53, { 0x87, 0x46, 0xce, 0x99, 0xa2, 0x59, 0x3c, 0xd7 } };
    static const GUID bogus_iid =
        { 0x7a1e2b44, 0x5c6d, 0x4e8f, { 0xb1, 0x93, 0x25, 0x6a, 0xde, 0x07, 0x41, 0xf8 } };
    struct test_app_factory_vtbl
    {
        void *pad[6];
        HRESULT (WINAPI *CreateInstance)( void *, IInspectable *, IInspectable **, void ** );
    };
    struct test_meta_provider_qivtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    static struct test_agg_outer outer;
    static const GUID *arms[5] =
    {
        &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject,
        &test_iid_metadata, &IID_IXamlMetadataProvider_WinUI,
    };
    IActivationFactory *factory = (void *)0xdeadbeef;
    void *app_factory = (void *)0xdeadbeef;
    IInspectable *inner = (void *)0xdeadbeef, *instance = (void *)0xdeadbeef;
    void *provider = (void *)0xdeadbeef, *face = (void *)0xdeadbeef;
    const struct test_app_factory_vtbl *afvt;
    const struct test_meta_provider_qivtbl *vt;
    ULONG count, added1, added2, rel1, rel2;
    IID *iids;
    HSTRING str, name = NULL;
    TrustLevel level;
    HRESULT hr;

    WindowsCreateString( L"Windows.UI.Xaml.Application",
                         wcslen( L"Windows.UI.Xaml.Application" ), &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory != (void *)0xdeadbeef, "Application factory hr %#lx.\n", hr );
    if (FAILED(hr) || factory == (void *)0xdeadbeef) return;

    hr = IActivationFactory_QueryInterface( factory, &IID_IWindowStatics_test, &app_factory );
    ok( hr == S_OK && app_factory != (void *)0xdeadbeef,
        "ApplicationFactory QI hr %#lx.\n", hr );
    if (FAILED(hr) || app_factory == (void *)0xdeadbeef)
    {
        IActivationFactory_Release( factory );
        return;
    }

    memset( &outer, 0, sizeof(outer) );
    outer.IInspectable_iface.lpVtbl = (const IInspectableVtbl *)&test_agg_outer_vtbl;
    outer.ref = 1;
    afvt = *(const struct test_app_factory_vtbl * const *)app_factory;
    inner = instance = (void *)0xdeadbeef;
    hr = afvt->CreateInstance( app_factory, &outer.IInspectable_iface, &inner, (void **)&instance );
    ok( hr == S_OK && inner != (void *)0xdeadbeef && inner != NULL,
        "Application CreateInstance hr %#lx inner %p.\n", hr, inner );
    if (FAILED(hr) || inner == (void *)0xdeadbeef || !inner)
    {
        IUnknown_Release( (IUnknown *)app_factory );
        IActivationFactory_Release( factory );
        return;
    }

    provider = (void *)0xdeadbeef;
    hr = IInspectable_QueryInterface( inner, &test_iid_metadata, &provider );
    ok( hr == S_OK && provider != (void *)0xdeadbeef && provider != inner,
        "app inner metadata provider QI hr %#lx provider %p inner %p.\n", hr, provider, inner );
    if (SUCCEEDED(hr) && provider && provider != (void *)0xdeadbeef)
    {
        vt = *(const struct test_meta_provider_qivtbl * const *)provider;
        for (count = 0; count < ARRAY_SIZE(arms); count++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( provider, arms[count], &face );
            ok( hr == S_OK && face == provider,
                "app meta arm %lu QI hr %#lx face %p provider %p.\n",
                (unsigned long)count, hr, face, provider );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( provider, &bogus_iid, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "app meta unknown QI hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( provider, &IID_IReferenceTracker_wine, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "app meta tracker QI hr %#lx face %p.\n", hr, face );
        hr = vt->QueryInterface( provider, &IID_IUnknown, NULL );
        ok( hr == E_POINTER, "app meta null-out QI hr %#lx.\n", hr );

        added1 = vt->AddRef( provider );
        added2 = vt->AddRef( provider );
        rel1 = vt->Release( provider );
        rel2 = vt->Release( provider );
        ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
            "app meta fixed refs AddRef %lu/%lu Release %lu/%lu.\n",
            added1, added2, rel1, rel2 );

        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = vt->GetIids( provider, &count, &iids );
        ok( hr == S_OK && count == 0 && iids == NULL,
            "app meta GetIids hr %#lx count %lu iids %p.\n", hr, count, (void *)iids );
        hr = vt->GetRuntimeClassName( provider, &name );
        ok( hr == S_OK && name != NULL, "app meta RCN hr %#lx name %p.\n", hr, name );
        if (name)
        {
            const WCHAR *raw = WindowsGetStringRawBuffer( name, NULL );
            /* pre-migration literal passes length 43, truncating the 45-char name */
            ok( !lstrcmpW( raw, L"Windows.UI.Xaml.Markup.IXamlMetadataProvide" ),
                "app meta RCN text %s.\n", debugstr_w( raw ) );
            WindowsDeleteString( name );
        }
        level = 0xdeadbeef;
        hr = vt->GetTrustLevel( provider, &level );
        ok( hr == S_OK && level == BaseTrust, "app meta TL hr %#lx level %d.\n", hr, level );
    }

    IInspectable_Release( inner );
    IInspectable_Release( instance );
    IUnknown_Release( (IUnknown *)app_factory );
    IActivationFactory_Release( factory );
}

/* Phase A2a: uwp_binding.c XamlReader/XamlBindingHelper fixed singletons
 * moved to winrt_object.h flat slots.  Preserves the historical shared-QI
 * mapping: IXamlBindingHelperStatics answers the statics object, every other
 * arm answers the factory object (even when queried from the statics face). */
static void test_WinrtCoreXbhBindingQi(void)
{
    static const GUID IID_IXamlBindingHelperStatics_UWP =
        { 0xf65cfb71, 0xc80c, 0x4ffa, { 0x86, 0xee, 0x55, 0x87, 0x54, 0xee, 0x33, 0x6d } };
    static const GUID IID_IXamlReaderStatics_WinUI3 =
        { 0x82a4cd9e, 0x435e, 0x5aeb, { 0x8c, 0x4f, 0x30, 0x0c, 0xec, 0xe4, 0x5c, 0xae } };
    static const GUID bogus_iid =
        { 0x5d2c9f11, 0x8a37, 0x4e6b, { 0xc2, 0x74, 0x01, 0x9d, 0x63, 0x88, 0xab, 0x20 } };
    struct test_xbh_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        void *GetRuntimeClassName;
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    static const WCHAR *const classes[4] =
    {
        L"Windows.UI.Xaml.Markup.XamlReader",
        L"Microsoft.UI.Xaml.Markup.XamlReader",
        L"Windows.UI.Xaml.Markup.XamlBindingHelper",
        L"Microsoft.UI.Xaml.Markup.XamlBindingHelper",
    };
    static const GUID *factory_arms[6] =
    {
        &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory,
        &IID_IXamlReaderStatics_test, &IID_IXamlReaderStatics_WinUI3,
    };
    IActivationFactory *factory = (void *)0xdeadbeef, *first = NULL;
    void *statics = (void *)0xdeadbeef, *face = (void *)0xdeadbeef;
    const struct test_xbh_vtbl *vt, *svt;
    HSTRING str;
    ULONG count, added1, added2, rel1, rel2, i;
    IID *iids;
    TrustLevel level;
    HRESULT hr;

    for (i = 0; i < ARRAY_SIZE(classes); i++)
    {
        factory = (void *)0xdeadbeef;
        hr = WindowsCreateString( classes[i], wcslen( classes[i] ), &str );
        ok( hr == S_OK, "xbh create string hr %#lx.\n", hr );
        hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
        WindowsDeleteString( str );
        ok( hr == S_OK && factory != (void *)0xdeadbeef,
            "xbh factory %s hr %#lx.\n", debugstr_w( classes[i] ), hr );
        if (FAILED(hr) || factory == (void *)0xdeadbeef) continue;
        if (!first) first = factory;
        ok( factory == first, "xbh factory %s pointer %p first %p.\n",
            debugstr_w( classes[i] ), factory, first );
        IActivationFactory_Release( factory );
    }
    if (!first) return;
    vt = *(const struct test_xbh_vtbl * const *)first;

    for (i = 0; i < ARRAY_SIZE(factory_arms); i++)
    {
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( first, factory_arms[i], &face );
        ok( hr == S_OK && face == first,
            "xbh factory arm %lu QI hr %#lx face %p first %p.\n",
            (unsigned long)i, hr, face, first );
        if (SUCCEEDED(hr)) vt->Release( face );
    }
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( first, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "xbh unknown QI hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( first, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "xbh tracker QI hr %#lx face %p.\n", hr, face );
    hr = vt->QueryInterface( first, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "xbh null-out QI hr %#lx.\n", hr );

    statics = (void *)0xdeadbeef;
    hr = vt->QueryInterface( first, &IID_IXamlBindingHelperStatics_UWP, &statics );
    ok( hr == S_OK && statics != (void *)0xdeadbeef && statics != NULL && statics != first,
        "xbh statics QI hr %#lx statics %p first %p.\n", hr, statics, first );
    if (SUCCEEDED(hr) && statics && statics != (void *)0xdeadbeef)
    {
        svt = *(const struct test_xbh_vtbl * const *)statics;
        face = (void *)0xdeadbeef;
        hr = svt->QueryInterface( statics, &IID_IXamlBindingHelperStatics_UWP, &face );
        ok( hr == S_OK && face == statics, "xbh statics self QI hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED(hr)) svt->Release( face );
        face = (void *)0xdeadbeef;
        hr = svt->QueryInterface( statics, &IID_IUnknown, &face );
        ok( hr == S_OK && face == first, "xbh statics IUnknown QI hr %#lx face %p first %p.\n",
            hr, face, first );
        if (SUCCEEDED(hr)) svt->Release( face );
        face = (void *)0xdeadbeef;
        hr = svt->QueryInterface( statics, &IID_IAgileObject, &face );
        ok( hr == S_OK && face == first, "xbh statics agile QI hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED(hr)) svt->Release( face );
        face = (void *)0xdeadbeef;
        hr = svt->QueryInterface( statics, &IID_IReferenceTracker_wine, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "xbh statics tracker QI hr %#lx face %p.\n", hr, face );

        added1 = svt->AddRef( statics );
        added2 = svt->AddRef( statics );
        rel1 = svt->Release( statics );
        rel2 = svt->Release( statics );
        ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
            "xbh statics fixed refs AddRef %lu/%lu Release %lu/%lu.\n",
            added1, added2, rel1, rel2 );
        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = svt->GetIids( statics, &count, &iids );
        ok( hr == S_OK && count == 0 && iids == NULL,
            "xbh statics GetIids hr %#lx count %lu iids %p.\n", hr, count, (void *)iids );
        level = 0xdeadbeef;
        hr = svt->GetTrustLevel( statics, &level );
        ok( hr == S_OK && level == BaseTrust, "xbh statics TL hr %#lx level %d.\n", hr, level );
    }

    added1 = vt->AddRef( first );
    added2 = vt->AddRef( first );
    rel1 = vt->Release( first );
    rel2 = vt->Release( first );
    ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
        "xbh factory fixed refs AddRef %lu/%lu Release %lu/%lu.\n",
        added1, added2, rel1, rel2 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( first, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL,
        "xbh factory GetIids hr %#lx count %lu iids %p.\n", hr, count, (void *)iids );
    level = 0xdeadbeef;
    hr = vt->GetTrustLevel( first, &level );
    ok( hr == S_OK && level == BaseTrust, "xbh factory TL hr %#lx level %d.\n", hr, level );
}

/* Phase A2a: uwp_fe_binding.c binding_npc fixed singleton handler moved to
 * winrt_object.h flat slots.  Keeps the historical explicit-arm QI that
 * declines IInspectable and the combase tracker face. */
static void test_WinrtCoreBindingNpcQi(void)
{
    static const GUID IID_IPropertyChangedEventHandler_UWP =
        { 0x50f19c16, 0x0a22, 0x4d8e, { 0xa0, 0x89, 0x1e, 0xa9, 0x95, 0x16, 0x57, 0xd2 } };
    static const GUID IID_IPropertyChangedEventHandler_WinUI =
        { 0xe3de52f6, 0x1e32, 0x5da6, { 0xbb, 0x2d, 0xb5, 0xb6, 0x09, 0x6c, 0x96, 0x2d } };
    static const GUID bogus_iid =
        { 0x3c7d4a90, 0x62b1, 0x4f58, { 0xa5, 0x16, 0x8e, 0xd3, 0x40, 0x77, 0xcb, 0x12 } };
    struct test_npc_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
    };
    static const GUID *serve_arms[4] =
    {
        &IID_IUnknown, &IID_IAgileObject,
        &IID_IPropertyChangedEventHandler_UWP,
        &IID_IPropertyChangedEventHandler_WinUI,
    };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_handler)( void ) = NULL;
    const struct test_npc_vtbl *vt;
    void *handler, *face = (void *)0xdeadbeef;
    ULONG added1, added2, rel1, rel2, i;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_handler = (void *)GetProcAddress( hmod, "uwp_test_binding_npc_handler" );
    ok( !!p_handler, "uwp_test_binding_npc_handler not exported\n" );
    if (!p_handler) return;
    handler = p_handler();
    ok( handler != NULL, "binding npc handler %p.\n", handler );
    if (!handler) return;
    vt = *(const struct test_npc_vtbl * const *)handler;

    for (i = 0; i < ARRAY_SIZE(serve_arms); i++)
    {
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( handler, serve_arms[i], &face );
        ok( hr == S_OK && face == handler,
            "npc arm %lu QI hr %#lx face %p handler %p.\n",
            (unsigned long)i, hr, face, handler );
        if (SUCCEEDED(hr)) vt->Release( face );
    }
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( handler, &IID_IInspectable, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "npc IInspectable decline hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( handler, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "npc tracker decline hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( handler, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "npc unknown QI hr %#lx face %p.\n", hr, face );
    hr = vt->QueryInterface( handler, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "npc null-out QI hr %#lx.\n", hr );

    added1 = vt->AddRef( handler );
    added2 = vt->AddRef( handler );
    rel1 = vt->Release( handler );
    rel2 = vt->Release( handler );
    ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
        "npc fixed refs AddRef %lu/%lu Release %lu/%lu.\n",
        added1, added2, rel1, rel2 );
}

/* Phase A2b: frame.c xaml_dp_token and winui_controls_ext.c canvas_factory
 * fixed singletons moved to winrt_object.h flat slots.  Pins face sets,
 * canonical identity, tracker behavior, GetIids quirks and fixed 2/1 refs. */
static void test_WinrtCoreFixedSingletons(void)
{
    static const GUID IID_ICanvasStatics_UWP_t =
        { 0x40ce5c46, 0x2962, 0x446f, { 0xaa, 0xfb, 0x4c, 0xdc, 0x48, 0x69, 0x39, 0xc9 } };
    static const GUID IID_ICanvasFactory_t =
        { 0x005ac3d1, 0xb031, 0x58ab, { 0x91, 0x8d, 0x03, 0x0f, 0xab, 0xae, 0xaf, 0x87 } };
    static const GUID IID_IResourceDictionaryFactory_UWP_t =
        { 0xea3639b5, 0x31b7, 0x4271, { 0x92, 0xc9, 0x7c, 0x95, 0x84, 0xa9, 0x1c, 0x22 } };
    static const GUID IID_IResourceDictionaryFactory_WinUI_t =
        { 0xea22a48f, 0xab71, 0x56f6, { 0xa3, 0x92, 0xd8, 0x23, 0x10, 0xc8, 0xaa, 0x7b } };
    static const GUID IID_IResourceDictionary_Mcg =
        { 0xc1ea4f24, 0xd6de, 0x4191, { 0x8e, 0x3a, 0xf4, 0x86, 0x01, 0xf7, 0x48, 0x9c } };
    static const GUID bogus_iid =
        { 0x9f3e7c21, 0x4a88, 0x4d15, { 0x8b, 0x26, 0xe1, 0x70, 0xc9, 0x35, 0x5d, 0x42 } };
    struct test_singleton_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    static const GUID *canvas_arms[4] =
    {
        &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory,
    };
    static const GUID *token_arms[3] =
    {
        &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject,
    };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_token)( void ) = NULL;
    void * (WINAPI *p_canvas)( void ) = NULL;
    void * (WINAPI *p_rd)( void ) = NULL;
    void * (WINAPI *p_iter)( void ) = NULL;
    IActivationFactory *cf = (void *)0xdeadbeef;
    const struct test_singleton_vtbl *vt;
    void *obj, *stface = NULL, *compface = NULL, *face = (void *)0xdeadbeef;
    void *rdinst = NULL, *facface = NULL;
    ULONG count, added1, added2, rel1, rel2, i;
    IID *iids;
    HSTRING name;
    const WCHAR *raw;
    TrustLevel level;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;

    /* ---- Windows.UI.Xaml.Controls.Canvas factory ---- */
    p_canvas = (void *)GetProcAddress( hmod, "uwp_test_canvas_factory" );
    ok( !!p_canvas, "uwp_test_canvas_factory not exported\n" );
    if (!p_canvas) return;
    cf = p_canvas();
    ok( cf != NULL && cf != (void *)0xdeadbeef, "Canvas factory cf %p.\n", cf );
    if (cf != NULL && cf != (void *)0xdeadbeef)
    {
        vt = *(const struct test_singleton_vtbl * const *)cf;
        for (i = 0; i < ARRAY_SIZE(canvas_arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( cf, canvas_arms[i], &face );
            ok( hr == S_OK && face == cf,
                "Canvas arm %lu QI hr %#lx face %p cf %p.\n",
                (unsigned long)i, hr, face, cf );
            if (SUCCEEDED( hr )) vt->Release( face );
        }

        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( cf, &IID_ICanvasStatics_UWP_t, &stface );
        ok( hr == S_OK && stface != NULL && stface != (void *)0xdeadbeef && stface != cf,
            "Canvas statics QI hr %#lx stface %p cf %p.\n", hr, stface, cf );
        if (SUCCEEDED( hr ) && stface && stface != (void *)0xdeadbeef)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( stface, &IID_IUnknown, &face );
            ok( hr == S_OK && face == cf, "Canvas statics->IUnknown hr %#lx face %p cf %p.\n", hr, face, cf );
            if (SUCCEEDED( hr )) vt->Release( face );
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( stface, &IID_IActivationFactory, &face );
            ok( hr == S_OK && face == cf, "Canvas statics->IActivationFactory hr %#lx face %p cf %p.\n", hr, face, cf );
            if (SUCCEEDED( hr )) vt->Release( face );
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( stface, &IID_ICanvasFactory_t, &compface );
            ok( hr == S_OK && compface != NULL && compface != (void *)0xdeadbeef && compface != cf
                && compface != stface,
                "Canvas statics->ICanvasFactory hr %#lx compface %p.\n", hr, compface );
            if (SUCCEEDED( hr ) && compface && compface != (void *)0xdeadbeef)
            {
                face = (void *)0xdeadbeef;
                hr = vt->QueryInterface( compface, &IID_ICanvasStatics_UWP_t, &face );
                ok( hr == S_OK && face == stface, "Canvas composable->statics hr %#lx face %p stface %p.\n",
                    hr, face, stface );
                if (SUCCEEDED( hr )) vt->Release( face );
                face = (void *)0xdeadbeef;
                hr = vt->QueryInterface( compface, &IID_IUnknown, &face );
                ok( hr == S_OK && face == cf, "Canvas composable->IUnknown hr %#lx face %p cf %p.\n", hr, face, cf );
                if (SUCCEEDED( hr )) vt->Release( face );
            }
        }

        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( cf, &bogus_iid, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "Canvas unknown QI hr %#lx face %p.\n", hr, face );
        hr = vt->QueryInterface( cf, &IID_IUnknown, NULL );
        ok( hr == E_POINTER, "Canvas null-out QI hr %#lx.\n", hr );

        /* historical tracker arm stays live */
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( cf, &IID_IReferenceTracker_wine, &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
            "Canvas tracker arm hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );

        added1 = vt->AddRef( cf );
        added2 = vt->AddRef( cf );
        rel1 = vt->Release( cf );
        rel2 = vt->Release( cf );
        ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
            "Canvas fixed refs AddRef %lu/%lu Release %lu/%lu.\n",
            added1, added2, rel1, rel2 );

        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = vt->GetIids( cf, &count, &iids );
        ok( hr == S_OK && count == 1 && iids && iids != (IID *)0xdeadbeef
            && IsEqualGUID( &iids[0], &IID_ICanvasStatics_UWP_t ),
            "Canvas GetIids hr %#lx count %lu iids %p.\n", hr, count, (void *)iids );
        if (iids && iids != (IID *)0xdeadbeef) CoTaskMemFree( iids );

        name = NULL;
        hr = vt->GetRuntimeClassName( cf, &name );
        ok( hr == S_OK && name != NULL, "Canvas RCN hr %#lx name %p.\n", hr, name );
        raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
        ok( raw && !wcscmp( raw, L"Windows.UI.Xaml.Controls.Canvas" ), "Canvas RCN text %s.\n",
            wine_dbgstr_w( raw ) );
        if (name) WindowsDeleteString( name );
        level = 0xdeadbeef;
        hr = vt->GetTrustLevel( cf, &level );
        ok( hr == S_OK && level == BaseTrust, "Canvas TL hr %#lx level %d.\n", hr, level );
    }

    /* ---- Microsoft.UI.Xaml.DependencyProperty token (frame.c) ---- */
    p_token = (void *)GetProcAddress( hmod, "uwp_test_xaml_dp_token" );
    ok( !!p_token, "uwp_test_xaml_dp_token not exported\n" );
    if (!p_token) return;
    obj = p_token();
    ok( obj != NULL, "xaml dp token %p.\n", obj );
    if (!obj) return;
    vt = *(const struct test_singleton_vtbl * const *)obj;
    for (i = 0; i < ARRAY_SIZE(token_arms); i++)
    {
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( obj, token_arms[i], &face );
        ok( hr == S_OK && face == obj, "dp token arm %lu QI hr %#lx face %p obj %p.\n",
            (unsigned long)i, hr, face, obj );
        if (SUCCEEDED( hr )) vt->Release( face );
    }
    /* preserved catch-all: historical stub accepted every IID */
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &bogus_iid, &face );
    ok( hr == S_OK && face == obj, "dp token catch-all QI hr %#lx face %p obj %p.\n", hr, face, obj );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "dp token tracker QI hr %#lx face %p.\n", hr, face );
    hr = vt->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "dp token null-out QI hr %#lx.\n", hr );

    added1 = vt->AddRef( obj );
    added2 = vt->AddRef( obj );
    rel1 = vt->Release( obj );
    rel2 = vt->Release( obj );
    ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
        "dp token fixed refs AddRef %lu/%lu Release %lu/%lu.\n",
        added1, added2, rel1, rel2 );

    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "dp token GetIids hr %#lx count %lu iids %p.\n",
        hr, count, (void *)iids );
    name = NULL;
    hr = vt->GetRuntimeClassName( obj, &name );
    ok( hr == S_OK && name != NULL, "dp token RCN hr %#lx name %p.\n", hr, name );
    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    ok( raw && !wcscmp( raw, L"Microsoft.UI.Xaml.DependencyProperty" ), "dp token RCN text %s.\n",
        wine_dbgstr_w( raw ) );
    if (name) WindowsDeleteString( name );
    level = 0xdeadbeef;
    hr = vt->GetTrustLevel( obj, &level );
    ok( hr == S_OK && level == BaseTrust, "dp token TL hr %#lx level %d.\n", hr, level );

    /* ---- Windows.UI.Xaml.ResourceDictionary factory (resource_dict.c) ---- */
    p_rd = (void *)GetProcAddress( hmod, "uwp_test_rd_factory" );
    p_iter = (void *)GetProcAddress( hmod, "uwp_test_rd_empty_iter" );
    ok( !!p_rd && !!p_iter, "RD hooks factory=%p empty_iter=%p\n", p_rd, p_iter );
    if (!p_rd || !p_iter) return;
    obj = p_rd();
    ok( obj != NULL, "RD factory %p.\n", obj );
    if (!obj) return;
    vt = *(const struct test_singleton_vtbl * const *)obj;
    {
        static const GUID *rd_arms[4] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory,
        };
        for (i = 0; i < ARRAY_SIZE(rd_arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, rd_arms[i], &face );
            ok( hr == S_OK && face == obj, "RD factory arm %lu QI hr %#lx face %p obj %p.\n",
                (unsigned long)i, hr, face, obj );
            if (SUCCEEDED( hr )) vt->Release( face );
        }
    }
    {
        static const GUID *fac_arms[2] =
        {
            &IID_IResourceDictionaryFactory_UWP_t, &IID_IResourceDictionaryFactory_WinUI_t,
        };
        for (i = 0; i < ARRAY_SIZE(fac_arms); i++)
        {
            facface = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, fac_arms[i], &facface );
            ok( hr == S_OK && facface != NULL && facface != (void *)0xdeadbeef && facface != obj,
                "RD factory face %lu QI hr %#lx facface %p obj %p.\n",
                (unsigned long)i, hr, facface, obj );
            if (SUCCEEDED( hr ) && facface && facface != (void *)0xdeadbeef)
            {
                face = (void *)0xdeadbeef;
                hr = vt->QueryInterface( facface, &IID_IUnknown, &face );
                ok( hr == S_OK && face == obj, "RD factory face %lu->IUnknown hr %#lx face %p.\n",
                    (unsigned long)i, hr, face );
                if (SUCCEEDED( hr )) vt->Release( face );
            }
        }
    }
    rdinst = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IResourceDictionary_Mcg, &rdinst );
    ok( hr == S_OK && rdinst != NULL && rdinst != (void *)0xdeadbeef && rdinst != obj,
        "RD factory IResourceDictionary query hr %#lx inst %p obj %p.\n", hr, rdinst, obj );
    if (SUCCEEDED( hr ) && rdinst && rdinst != (void *)0xdeadbeef)
        IUnknown_Release( (IUnknown *)rdinst );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "RD factory unknown QI hr %#lx face %p.\n", hr, face );
    hr = vt->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "RD factory null-out QI hr %#lx.\n", hr );

    /* historical tracker arm stays live on the factory */
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
        "RD factory tracker arm hr %#lx face %p.\n", hr, face );
    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );

    added1 = vt->AddRef( obj );
    added2 = vt->AddRef( obj );
    rel1 = vt->Release( obj );
    rel2 = vt->Release( obj );
    ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
        "RD factory fixed refs AddRef %lu/%lu Release %lu/%lu.\n",
        added1, added2, rel1, rel2 );

    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 2 && iids && iids != (IID *)0xdeadbeef
        && IsEqualGUID( &iids[0], &IID_IResourceDictionaryFactory_UWP_t )
        && IsEqualGUID( &iids[1], &IID_IResourceDictionaryFactory_WinUI_t ),
        "RD factory GetIids hr %#lx count %lu iids %p.\n", hr, count, (void *)iids );
    if (iids && iids != (IID *)0xdeadbeef) CoTaskMemFree( iids );

    name = NULL;
    hr = vt->GetRuntimeClassName( obj, &name );
    ok( hr == S_OK && name != NULL, "RD factory RCN hr %#lx name %p.\n", hr, name );
    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    ok( raw && !wcscmp( raw, L"Windows.UI.Xaml.ResourceDictionary" ),
        "RD factory RCN text %s.\n", wine_dbgstr_w( raw ) );
    if (name) WindowsDeleteString( name );
    level = 0xdeadbeef;
    hr = vt->GetTrustLevel( obj, &level );
    ok( hr == S_OK && level == BaseTrust, "RD factory TL hr %#lx level %d.\n", hr, level );

    /* ---- ResourceDictionary empty iterator ---- */
    obj = p_iter();
    ok( obj != NULL, "RD empty iterator %p.\n", obj );
    if (!obj) return;
    vt = *(const struct test_singleton_vtbl * const *)obj;
    {
        static const GUID *iter_arms[5] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject,
            &bogus_iid, &IID_IReferenceTracker_wine,
        };
        for (i = 0; i < ARRAY_SIZE(iter_arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, iter_arms[i], &face );
            ok( hr == S_OK && face == obj, "RD iter catch-all arm %lu QI hr %#lx face %p obj %p.\n",
                (unsigned long)i, hr, face, obj );
            if (SUCCEEDED( hr )) vt->Release( face );
        }
    }
    hr = vt->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "RD iter null-out QI hr %#lx.\n", hr );
    added1 = vt->AddRef( obj );
    added2 = vt->AddRef( obj );
    rel1 = vt->Release( obj );
    rel2 = vt->Release( obj );
    ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
        "RD iter fixed refs AddRef %lu/%lu Release %lu/%lu.\n",
        added1, added2, rel1, rel2 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "RD iter GetIids hr %#lx count %lu iids %p.\n",
        hr, count, (void *)iids );
    name = NULL;
    hr = vt->GetRuntimeClassName( obj, &name );
    ok( hr == S_OK && name != NULL, "RD iter RCN hr %#lx name %p.\n", hr, name );
    if (name) WindowsDeleteString( name );
    level = 0xdeadbeef;
    hr = vt->GetTrustLevel( obj, &level );
    ok( hr == S_OK && level == BaseTrust, "RD iter TL hr %#lx level %d.\n", hr, level );
}

/* Phase A2c: ResourceDictionary factory tracker arm vs RD object tracker
 * decline, plus the RD object's IMap/IIterable faces and IIterable::First
 * handing back the fixed empty iterator singleton.  Also pins the factory's
 * CreateInstance inner-out semantics. */
static void test_WinrtCoreResourceDictFactory(void)
{
    static const GUID IID_IResourceDictionaryFactory_UWP_t =
        { 0xea3639b5, 0x31b7, 0x4271, { 0x92, 0xc9, 0x7c, 0x95, 0x84, 0xa9, 0x1c, 0x22 } };
    static const GUID IID_IResourceDictionary_Mcg =
        { 0xc1ea4f24, 0xd6de, 0x4191, { 0x8e, 0x3a, 0xf4, 0x86, 0x01, 0xf7, 0x48, 0x9c } };
    static const GUID IID_IMap_Object_Object_WinUI_t =
        { 0x1c200999, 0x1a6d, 0x5f79, { 0xb6, 0x10, 0xf8, 0x5a, 0x2c, 0xd7, 0x77, 0xd8 } };
    static const GUID IID_IIterable_KVP_Object_Object_t =
        { 0x33ac68f0, 0x1084, 0x529a, { 0x8a, 0x17, 0x4e, 0x7c, 0x8a, 0xdb, 0x7a, 0x0c } };
    static const GUID bogus_iid =
        { 0x7a1d4c93, 0xe25f, 0x4b08, { 0x9c, 0x16, 0x40, 0xd7, 0x3b, 0x82, 0xca, 0x55 } };
    struct test_iface6_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_rd)( void ) = NULL;
    void * (WINAPI *p_iter)( void ) = NULL;
    const struct test_iface6_vtbl *vt, *rdvt;
    void *cf, *inst = NULL, *face = (void *)0xdeadbeef, *empty_iter;
    void *mapface = NULL, *iterface = NULL, *out = (void *)0xdeadbeef;
    void *facface = NULL, *create_inst = NULL, *create_inner = NULL;
    const void * const *rawvt;
    ULONG count, added1, added2, rel1, rel2;
    IID *iids;
    HSTRING name;
    TrustLevel level;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_rd = (void *)GetProcAddress( hmod, "uwp_test_rd_factory" );
    p_iter = (void *)GetProcAddress( hmod, "uwp_test_rd_empty_iter" );
    ok( !!p_rd && !!p_iter, "RD hooks factory=%p empty_iter=%p\n", p_rd, p_iter );
    if (!p_rd || !p_iter) return;
    cf = p_rd();
    empty_iter = p_iter();
    ok( cf != NULL && empty_iter != NULL, "RD factory cf %p empty_iter %p.\n", cf, empty_iter );
    if (!cf || !empty_iter) return;
    vt = *(const struct test_iface6_vtbl * const *)cf;

    /* Factory tracker arm: the combase tracker face is served. */
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( cf, &IID_IReferenceTracker_wine, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
        "RD factory tracker arm hr %#lx face %p.\n", hr, face );
    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );

    /* Querying a ResourceDictionary interface through the factory creates
     * an instance; that RD object deliberately declines the tracker face. */
    inst = (void *)0xdeadbeef;
    hr = vt->QueryInterface( cf, &IID_IResourceDictionary_Mcg, &inst );
    ok( hr == S_OK && inst != NULL && inst != (void *)0xdeadbeef,
        "RD factory QueryInterface creates instance hr %#lx inst %p.\n", hr, inst );
    if (!SUCCEEDED( hr ) || !inst || inst == (void *)0xdeadbeef) return;

    rdvt = *(const struct test_iface6_vtbl * const *)inst;
    face = (void *)0xdeadbeef;
    hr = rdvt->QueryInterface( inst, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL,
        "RD object tracker decline hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = rdvt->QueryInterface( inst, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "RD object unknown QI hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = rdvt->QueryInterface( inst, &IID_IUnknown, &face );
    ok( hr == S_OK && face == inst, "RD object IUnknown QI hr %#lx face %p inst %p.\n", hr, face, inst );
    if (SUCCEEDED( hr )) rdvt->Release( face );
    face = (void *)0xdeadbeef;
    hr = rdvt->QueryInterface( inst, &IID_IInspectable, &face );
    ok( hr == S_OK && face == inst, "RD object IInspectable QI hr %#lx face %p inst %p.\n", hr, face, inst );
    if (SUCCEEDED( hr )) rdvt->Release( face );

    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = rdvt->GetIids( inst, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "RD object GetIids hr %#lx count %lu iids %p.\n",
        hr, count, (void *)iids );
    name = NULL;
    hr = rdvt->GetRuntimeClassName( inst, &name );
    ok( hr == S_OK && name != NULL, "RD object RCN hr %#lx name %p.\n", hr, name );
    if (name) WindowsDeleteString( name );
    level = 0xdeadbeef;
    hr = rdvt->GetTrustLevel( inst, &level );
    ok( hr == S_OK && level == BaseTrust, "RD object TL hr %#lx level %d.\n", hr, level );

    /* IMap face is a distinct interface pointer sharing the object refcount. */
    mapface = (void *)0xdeadbeef;
    hr = rdvt->QueryInterface( inst, &IID_IMap_Object_Object_WinUI_t, &mapface );
    ok( hr == S_OK && mapface != NULL && mapface != (void *)0xdeadbeef && mapface != inst,
        "RD object IMap QI hr %#lx mapface %p inst %p.\n", hr, mapface, inst );
    if (SUCCEEDED( hr ) && mapface && mapface != (void *)0xdeadbeef)
    {
        face = (void *)0xdeadbeef;
        hr = IUnknown_QueryInterface( (IUnknown *)mapface, &IID_IUnknown, (void **)&face );
        ok( hr == S_OK && face == inst, "RD IMap->IUnknown hr %#lx face %p inst %p.\n", hr, face, inst );
        if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
        IUnknown_Release( (IUnknown *)mapface );
    }

    /* IIterable face and First hand back the fixed empty iterator singleton. */
    iterface = (void *)0xdeadbeef;
    hr = rdvt->QueryInterface( inst, &IID_IIterable_KVP_Object_Object_t, &iterface );
    ok( hr == S_OK && iterface != NULL && iterface != (void *)0xdeadbeef && iterface != inst,
        "RD object IIterable QI hr %#lx iterface %p inst %p.\n", hr, iterface, inst );
    if (SUCCEEDED( hr ) && iterface && iterface != (void *)0xdeadbeef)
    {
        face = (void *)0xdeadbeef;
        hr = IUnknown_QueryInterface( (IUnknown *)iterface, &IID_IUnknown, (void **)&face );
        ok( hr == S_OK && face == inst, "RD IIterable->IUnknown hr %#lx face %p inst %p.\n", hr, face, inst );
        if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );

        rawvt = *(const void * const * const *)iterface;
        out = (void *)0xdeadbeef;
        hr = ((HRESULT (WINAPI *)(void *, void **))rawvt[6])( iterface, &out );
        ok( hr == S_OK && out == empty_iter, "RD IIterable First hr %#lx out %p empty %p.\n",
            hr, out, empty_iter );
        IUnknown_Release( (IUnknown *)iterface );
    }
    IUnknown_Release( (IUnknown *)inst );

    /* Factory CreateInstance: outer NULL, inner receives a second reference. */
    facface = (void *)0xdeadbeef;
    hr = vt->QueryInterface( cf, &IID_IResourceDictionaryFactory_UWP_t, &facface );
    ok( hr == S_OK && facface != NULL && facface != (void *)0xdeadbeef && facface != cf,
        "RD factory face QI hr %#lx facface %p cf %p.\n", hr, facface, cf );
    if (SUCCEEDED( hr ) && facface && facface != (void *)0xdeadbeef)
    {
        rawvt = *(const void * const * const *)facface;
        create_inst = (void *)0xdeadbeef;
        create_inner = (void *)0xdeadbeef;
        hr = ((HRESULT (WINAPI *)(void *, void *, void **, void **))rawvt[6])
             ( facface, NULL, &create_inner, &create_inst );
        ok( hr == S_OK && create_inst != NULL && create_inst != (void *)0xdeadbeef
            && create_inner == create_inst,
            "RD factory CreateInstance hr %#lx inst %p inner %p.\n", hr, create_inst, create_inner );
        if (SUCCEEDED( hr ) && create_inst && create_inst != (void *)0xdeadbeef)
        {
            if (create_inner == create_inst) IUnknown_Release( (IUnknown *)create_inner );
            IUnknown_Release( (IUnknown *)create_inst );
        }
    }

    /* Factory fixed refs stay 2/1. */
    added1 = vt->AddRef( cf );
    added2 = vt->AddRef( cf );
    rel1 = vt->Release( cf );
    rel2 = vt->Release( cf );
    ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
        "RD factory repeated fixed refs AddRef %lu/%lu Release %lu/%lu.\n",
        added1, added2, rel1, rel2 );
}

/* Phase A2c: SwapChainPanel factory/native helper faces on winrt_object flat
 * slots.  Pins slot-0 IActivationFactory identity, the shared native face for
 * ISwapChainPanelNative/ISwapChainPanelNative2, fixed 2/1 refs, the historical
 * combase tracker arm and the preserved E_NOTIMPL GetIids/RCN/TL stubs. */
static void test_WinrtCoreSwapChainFactoryFaces(void)
{
    static const GUID IID_ISwapChainPanelNative_t =
        { 0xf92f19d2, 0x3ade, 0x45a6, { 0xa2, 0x0c, 0xf6, 0xf1, 0xea, 0x90, 0x55, 0x4b } };
    static const GUID IID_ISwapChainPanelNative2_t =
        { 0xd2521730, 0x6d90, 0x4ae7, { 0xaf, 0x63, 0x40, 0x09, 0x49, 0xbf, 0x6b, 0x9d } };
    static const GUID bogus_iid =
        { 0x4b8e2f61, 0x39d2, 0x4c7a, { 0xa1, 0x05, 0x63, 0x8e, 0xc2, 0x17, 0xd4, 0x95 } };
    struct test_iface6_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_sc)( void ) = NULL;
    const struct test_iface6_vtbl *vt, *nvt;
    void *cf, *face = (void *)0xdeadbeef;
    void *native1 = NULL, *native2 = NULL;
    ULONG count, added1, added2, rel1, rel2, i;
    IID *iids;
    HSTRING name;
    TrustLevel level;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_sc = (void *)GetProcAddress( hmod, "uwp_test_swapchain_panel_factory" );
    ok( !!p_sc, "uwp_test_swapchain_panel_factory not exported\n" );
    if (!p_sc) return;
    cf = p_sc();
    ok( cf != NULL, "SwapChain factory cf %p.\n", cf );
    if (!cf) return;
    vt = *(const struct test_iface6_vtbl * const *)cf;

    {
        static const GUID *arms[4] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory,
        };
        for (i = 0; i < ARRAY_SIZE(arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( cf, arms[i], &face );
            ok( hr == S_OK && face == cf, "SwapChain arm %lu QI hr %#lx face %p cf %p.\n",
                (unsigned long)i, hr, face, cf );
            if (SUCCEEDED( hr )) vt->Release( face );
        }
    }

    native1 = (void *)0xdeadbeef;
    hr = vt->QueryInterface( cf, &IID_ISwapChainPanelNative_t, &native1 );
    ok( hr == S_OK && native1 != NULL && native1 != (void *)0xdeadbeef && native1 != cf,
        "SwapChain native QI hr %#lx native %p cf %p.\n", hr, native1, cf );
    native2 = (void *)0xdeadbeef;
    hr = vt->QueryInterface( cf, &IID_ISwapChainPanelNative2_t, &native2 );
    ok( hr == S_OK && native2 != NULL && native2 != (void *)0xdeadbeef && native2 != cf,
        "SwapChain native2 QI hr %#lx native2 %p cf %p.\n", hr, native2, cf );
    ok( native1 == native2, "SwapChain native/native2 shared face %p/%p.\n", native1, native2 );
    if (native1 && native1 != (void *)0xdeadbeef)
    {
        nvt = *(const struct test_iface6_vtbl * const *)native1;
        face = (void *)0xdeadbeef;
        hr = nvt->QueryInterface( native1, &IID_IUnknown, &face );
        ok( hr == S_OK && face == cf, "SwapChain native->IUnknown hr %#lx face %p cf %p.\n", hr, face, cf );
        if (SUCCEEDED( hr )) IUnknown_Release( (IUnknown *)face );
        face = (void *)0xdeadbeef;
        hr = nvt->QueryInterface( native1, &IID_ISwapChainPanelNative2_t, &face );
        ok( hr == S_OK && face == native1, "SwapChain native->native2 hr %#lx face %p native %p.\n",
            hr, face, native1 );
        if (SUCCEEDED( hr )) IUnknown_Release( (IUnknown *)face );
        IUnknown_Release( (IUnknown *)native1 );
    }

    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( cf, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "SwapChain factory unknown QI hr %#lx face %p.\n", hr, face );
    hr = vt->QueryInterface( cf, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "SwapChain factory null-out QI hr %#lx.\n", hr );

    /* historical tracker arm stays live */
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( cf, &IID_IReferenceTracker_wine, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
        "SwapChain factory tracker arm hr %#lx face %p.\n", hr, face );
    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );

    added1 = vt->AddRef( cf );
    added2 = vt->AddRef( cf );
    rel1 = vt->Release( cf );
    rel2 = vt->Release( cf );
    ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
        "SwapChain factory fixed refs AddRef %lu/%lu Release %lu/%lu.\n",
        added1, added2, rel1, rel2 );

    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( cf, &count, &iids );
    ok( hr == E_NOTIMPL, "SwapChain factory GetIids stub hr %#lx.\n", hr );
    name = (HSTRING)0xdeadbeef;
    hr = vt->GetRuntimeClassName( cf, &name );
    ok( hr == E_NOTIMPL, "SwapChain factory RCN stub hr %#lx.\n", hr );
    level = 0xdeadbeef;
    hr = vt->GetTrustLevel( cf, &level );
    ok( hr == E_NOTIMPL, "SwapChain factory TL stub hr %#lx.\n", hr );
}

/* Phase D4: ResourceDictionary object and SwapChainPanel object flat cores
 * behind file-local trailing containers.  Pins the RD 256-slot vtbl slot
 * dispatch, IMap/IIterable cross-face identity and shared refcount, empty
 * GetIids/RCN/TL, tracker decline vs factory tracker arm, fixed factory 2/1
 * refs and empty-iterator catch-all; SwapChain primary/native faces, tracker
 * arm ordering, RCN/TL quirks and dynamic refcount/destroy. */
static void test_WinrtCoreResourceDictQi(void)
{
    static const GUID IID_IResourceDictionary_WinUI_t =
        { 0x1b690975, 0xa710, 0x5783, { 0xa6, 0xe1, 0x15, 0x83, 0x6f, 0x61, 0x86, 0xc2 } };
    static const GUID IID_IResourceDictionary_Mcg_t =
        { 0xc1ea4f24, 0xd6de, 0x4191, { 0x8e, 0x3a, 0xf4, 0x86, 0x01, 0xf7, 0x48, 0x9c } };
    static const GUID IID_IResourceDictionaryFactory_UWP_t =
        { 0xea3639b5, 0x31b7, 0x4271, { 0x92, 0xc9, 0x7c, 0x95, 0x84, 0xa9, 0x1c, 0x22 } };
    static const GUID IID_IResourceDictionaryFactory_WinUI_t =
        { 0xea22a48f, 0xab71, 0x56f6, { 0xa3, 0x92, 0xd8, 0x23, 0x10, 0xc8, 0xaa, 0x7b } };
    static const GUID IID_IMap_Object_Object_WinUI_t =
        { 0x1c200999, 0x1a6d, 0x5f79, { 0xb6, 0x10, 0xf8, 0x5a, 0x2c, 0xd7, 0x77, 0xd8 } };
    static const GUID IID_IMapView_Object_Object_WinUI_t =
        { 0x8e411a90, 0x5410, 0x5dd2, { 0x9b, 0x64, 0x25, 0xb5, 0xc5, 0xf0, 0xfc, 0x9f } };
    static const GUID IID_IDictionary_Object_Object_t =
        { 0xf5f69427, 0x55ed, 0x5512, { 0x84, 0x29, 0xd4, 0xf6, 0x62, 0x6d, 0xfc, 0xdd } };
    static const GUID IID_IMap_Object_Object_Old_t =
        { 0x9f03235a, 0xf3e2, 0x5cbe, { 0x81, 0x22, 0x21, 0xf7, 0xf4, 0xda, 0xd6, 0xf6 } };
    static const GUID IID_IMapView_Object_Object_Old_t =
        { 0x28cb687b, 0xca64, 0x5c58, { 0xa0, 0xc5, 0xee, 0x73, 0x50, 0x15, 0x10, 0xc2 } };
    static const GUID IID_IIterable_KVP_Object_Object_t =
        { 0x33ac68f0, 0x1084, 0x529a, { 0x8a, 0x17, 0x4e, 0x7c, 0x8a, 0xdb, 0x7a, 0x0c } };
    static const GUID IID_IPropertySet_t =
        { 0x8a43ed9f, 0xf4e6, 0x4421, { 0xac, 0xf9, 0x1d, 0xab, 0x29, 0x86, 0x82, 0x0c } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID bogus_rd_iid =
        { 0x3f9a7c51, 0x6d24, 0x4e08, { 0xb1, 0x62, 0xc8, 0x05, 0x97, 0x33, 0x2a, 0xd4 } };
    struct test_rd_head
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    typedef void *(WINAPI *p_void_fn)( void );
    typedef void *(WINAPI *p_rd_helper_fn)( UINT32 );
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    p_rd_helper_fn p_helper = NULL;
    p_void_fn p_rd_factory = NULL, p_empty_iter = NULL;
    void *inst = NULL, *inst2 = NULL, *cf = NULL, *empty_iter = NULL;
    void *face = (void *)0xdeadbeef, *mapface = NULL, *iterface = NULL;
    void *out = (void *)0xdeadbeef, *iter_out = (void *)0xdeadbeef;
    const struct test_rd_head *hvt;
    const void * const *rawvt;
    const void * const *rawmap = NULL;
    const void * const *rawiter = NULL;
    const WCHAR *raw;
    ULONG count, added, released, i;
    IID *iids;
    HSTRING name;
    TrustLevel level;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_helper = (p_rd_helper_fn)GetProcAddress( hmod, "uwp_test_xaml_rd_helper" );
    p_rd_factory = (p_void_fn)GetProcAddress( hmod, "uwp_test_rd_factory" );
    p_empty_iter = (p_void_fn)GetProcAddress( hmod, "uwp_test_rd_empty_iter" );
    ok( !!p_helper && !!p_rd_factory && !!p_empty_iter,
        "RD hooks helper=%p factory=%p iter=%p.\n",
        (void *)p_helper, (void *)p_rd_factory, (void *)p_empty_iter );
    if (!p_helper || !p_rd_factory || !p_empty_iter) return;

    cf = p_rd_factory();
    empty_iter = p_empty_iter();
    ok( !!cf && !!empty_iter, "RD factory %p empty_iter %p.\n", cf, empty_iter );
    if (!cf || !empty_iter) return;

    /* ---- ResourceDictionary object: flat core behind frozen 256-slot vtbls ---- */
    inst = p_helper( 0 );
    ok( inst != NULL, "RD helper instance %p.\n", inst );
    if (!inst) return;
    hvt = *(const struct test_rd_head * const *)inst;
    rawvt = *(const void * const * const *)inst;
    ok( hvt && hvt->QueryInterface && hvt->AddRef && hvt->Release &&
        hvt->GetIids && hvt->GetRuntimeClassName && hvt->GetTrustLevel,
        "RD head vtbl %p.\n", (void *)hvt );
    ok( rawvt && rawvt[0] && rawvt[1] && rawvt[2] && rawvt[3] &&
        rawvt[4] && rawvt[5] && rawvt[6] && rawvt[7] && rawvt[8] &&
        rawvt[9] && rawvt[10] && rawvt[255],
        "RD 256-slot vtbl map %p.\n", (const void *)rawvt );
    if (!hvt || !hvt->QueryInterface) return;

    /* Primary identity arms: IUnknown / IInspectable / IAgileObject plus the
     * IPropertySet and ResourceDictionary dialect aliases all echo slot 0. */
    {
        static const GUID *primary_arms[] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject,
            &IID_IPropertySet_t, &IID_IResourceDictionary_Mcg_t,
            &IID_IResourceDictionary_WinUI_t,
        };
        for (i = 0; i < ARRAY_SIZE(primary_arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = hvt->QueryInterface( inst, primary_arms[i], &face );
            ok( hr == S_OK && face == inst, "RD primary arm %lu hr %#lx face %p inst %p.\n",
                (unsigned long)i, hr, face, inst );
            if (SUCCEEDED( hr ) && face == inst) hvt->Release( face );
        }
    }

    /* IMap face aliases share one distinct interface pointer and refcount. */
    {
        static const GUID *map_arms[] =
        {
            &IID_IDictionary_Object_Object_t, &IID_IMap_Object_Object_WinUI_t,
            &IID_IMapView_Object_Object_WinUI_t, &IID_IMap_Object_Object_Old_t,
            &IID_IMapView_Object_Object_Old_t,
        };
        for (i = 0; i < ARRAY_SIZE(map_arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = hvt->QueryInterface( inst, map_arms[i], &face );
            ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef && face != inst,
                "RD map arm %lu hr %#lx face %p inst %p.\n",
                (unsigned long)i, hr, face, inst );
            if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
            {
                if (!mapface)
                {
                    mapface = face;
                    rawmap = *(const void * const * const *)mapface;
                }
                else ok( face == mapface, "RD map arm %lu same face %p/%p.\n",
                         (unsigned long)i, face, mapface );
                IUnknown_Release( (IUnknown *)face );
            }
        }
    }
    ok( mapface != NULL && rawmap && rawmap[7] && rawmap[10],
        "RD IMap face %p slot map %p.\n", mapface, (const void *)rawmap );
    if (mapface && rawmap && rawmap[7])
    {
        face = (void *)0xdeadbeef;
        hr = IUnknown_QueryInterface( (IUnknown *)mapface, &IID_IUnknown, &face );
        ok( hr == S_OK && face == inst, "RD IMap->IUnknown hr %#lx face %p inst %p.\n",
            hr, face, inst );
        if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
        /* Slot 7 get_Size stays at its custom vtbl index. */
        {
            UINT32 size = 0xdeadbeef;
            hr = ((HRESULT (WINAPI *)(void *, UINT32 *))rawmap[7])( mapface, &size );
            ok( hr == S_OK && size == 0, "RD IMap slot7 get_Size hr %#lx size %u.\n",
                hr, (unsigned)size );
        }
        /* Slot 6 get_Source on the primary vtbl stays at its custom index. */
        {
            void *source = (void *)0xdeadbeef;
            hr = ((HRESULT (WINAPI *)(void *, void **))rawvt[6])( inst, &source );
            ok( hr == S_OK && source == NULL, "RD slot6 get_Source hr %#lx out %p.\n",
                hr, source );
        }
    }

    /* IIterable face: distinct slot sharing the object refcount, First hands
     * back the fixed empty iterator singleton. */
    face = (void *)0xdeadbeef;
    hr = hvt->QueryInterface( inst, &IID_IIterable_KVP_Object_Object_t, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef && face != inst,
        "RD IIterable QI hr %#lx face %p inst %p.\n", hr, face, inst );
    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
    {
        iterface = face;
        rawiter = *(const void * const * const *)iterface;
        ok( rawiter && rawiter[6], "RD IIterable slot6 First %p.\n", (const void *)rawiter );
        face = (void *)0xdeadbeef;
        hr = IUnknown_QueryInterface( (IUnknown *)iterface, &IID_IUnknown, (void **)&face );
        ok( hr == S_OK && face == inst, "RD IIterable->IUnknown hr %#lx face %p inst %p.\n",
            hr, face, inst );
        if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
        if (rawiter && rawiter[6])
        {
            iter_out = (void *)0xdeadbeef;
            hr = ((HRESULT (WINAPI *)(void *, void **))rawiter[6])( iterface, &iter_out );
            ok( hr == S_OK && iter_out == empty_iter,
                "RD IIterable First hr %#lx out %p empty %p.\n", hr, iter_out, empty_iter );
        }
        IUnknown_Release( (IUnknown *)iterface );
    }

    /* Tracker decline: no combase tracker arm, tracker target and unknown stay
     * rejected; null-out follows the kernel E_POINTER fallthrough. */
    face = (void *)0xdeadbeef;
    hr = hvt->QueryInterface( inst, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "RD tracker decline hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = hvt->QueryInterface( inst, &IID_IReferenceTrackerTarget_t, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "RD tracker target decline hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = hvt->QueryInterface( inst, &bogus_rd_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "RD unknown QI hr %#lx face %p.\n", hr, face );
    hr = hvt->QueryInterface( inst, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "RD null-out QI hr %#lx.\n", hr );

    /* GetIids empty list, dialect RCN, BaseTrust. */
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = hvt->GetIids( inst, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "RD GetIids hr %#lx count %lu iids %p.\n",
        hr, count, (void *)iids );
    name = NULL;
    hr = hvt->GetRuntimeClassName( inst, &name );
    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.ResourceDictionary" ),
        "RD RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( raw ) );
    if (name) WindowsDeleteString( name );
    level = 0xdeadbeef;
    hr = hvt->GetTrustLevel( inst, &level );
    ok( hr == S_OK && level == BaseTrust, "RD TL hr %#lx level %d.\n", hr, level );

    /* Refcount contract: dynamic non-fixed core, shared across all faces. */
    added = hvt->AddRef( inst );
    ok( added == 2, "RD AddRef -> %lu.\n", added );
    released = hvt->Release( inst );
    ok( released == 1, "RD Release -> %lu.\n", released );

    /* Second instance reuses the same static 256-slot vtbl arrays. */
    inst2 = p_helper( 0 );
    ok( inst2 != NULL, "RD second instance %p.\n", inst2 );
    if (inst2)
    {
        const void * const *vt2 = *(const void * const * const *)inst2;
        ok( vt2 == rawvt, "RD second instance vtbl %p/%p.\n",
            (const void *)vt2, (const void *)rawvt );
        IUnknown_Release( (IUnknown *)inst2 );
    }
    IUnknown_Release( (IUnknown *)inst );

    /* Factory tracker arm vs RD object decline, fixed 2/1 refs and factory
     * IResourceDictionary QI create-on-request path stay live. */
    {
        const struct test_rd_head *fvt = *(const struct test_rd_head * const *)cf;
        face = (void *)0xdeadbeef;
        hr = fvt->QueryInterface( cf, &IID_IReferenceTracker_wine, &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
            "RD factory tracker arm hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );

        added = fvt->AddRef( cf );
        released = fvt->Release( cf );
        ok( added == 2 && released == 1, "RD factory refs AddRef %lu Release %lu.\n",
            added, released );

        inst2 = (void *)0xdeadbeef;
        hr = fvt->QueryInterface( cf, &IID_IResourceDictionary_Mcg_t, &inst2 );
        ok( hr == S_OK && inst2 != NULL && inst2 != (void *)0xdeadbeef,
            "RD factory create-on-QI hr %#lx inst %p.\n", hr, inst2 );
        if (SUCCEEDED( hr ) && inst2 && inst2 != (void *)0xdeadbeef)
        {
            const struct test_rd_head *ovt = *(const struct test_rd_head * const *)inst2;
            face = (void *)0xdeadbeef;
            hr = ovt->QueryInterface( inst2, &IID_IReferenceTracker_wine, &face );
            ok( hr == E_NOINTERFACE && face == NULL,
                "RD factory-created object tracker decline hr %#lx face %p.\n", hr, face );
            IUnknown_Release( (IUnknown *)inst2 );
        }
    }

    /* Empty iterator fixed singleton keeps its catch-all QI and 2/1 refs. */
    {
        const struct test_rd_head *ivt = *(const struct test_rd_head * const *)empty_iter;
        out = (void *)0xdeadbeef;
        hr = ivt->QueryInterface( empty_iter, &bogus_rd_iid, &out );
        ok( hr == S_OK && out == empty_iter, "RD empty iter catch-all hr %#lx out %p.\n",
            hr, out );
        added = ivt->AddRef( empty_iter );
        released = ivt->Release( empty_iter );
        ok( added == 2 && released == 1, "RD empty iter refs AddRef %lu Release %lu.\n",
            added, released );
    }
}

static void test_WinrtCoreSwapChainPanelQi(void)
{
    static const GUID IID_ISwapChainPanelNative_t =
        { 0xf92f19d2, 0x3ade, 0x45a6, { 0xa2, 0x0c, 0xf6, 0xf1, 0xea, 0x90, 0x55, 0x4b } };
    static const GUID IID_ISwapChainPanelNative2_t =
        { 0xd2521730, 0x6d90, 0x4ae7, { 0xaf, 0x63, 0x40, 0x09, 0x49, 0xbf, 0x6b, 0x9d } };
    static const GUID bogus_scp_iid =
        { 0x91c4e07f, 0x2b65, 0x4d19, { 0x86, 0xa3, 0x54, 0x07, 0xde, 0x2c, 0x70, 0x18 } };
    struct test_scp_head
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    struct test_scp_native
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *SetSwapChain)( void *, void * );
        HRESULT (WINAPI *SetSwapChainHandle)( void *, HANDLE );
    };
    typedef void *(WINAPI *p_sc_helper_fn)( UINT32 );
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    p_sc_helper_fn p_helper = NULL;
    void *inst = NULL, *face = (void *)0xdeadbeef;
    void *native1 = NULL, *native2 = NULL;
    const struct test_scp_head *hvt;
    const struct test_scp_native *nvt;
    const WCHAR *raw;
    ULONG count, added, released, i;
    IID *iids;
    HSTRING name;
    TrustLevel level;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_helper = (p_sc_helper_fn)GetProcAddress( hmod, "uwp_test_xaml_swapchain_helper" );
    ok( !!p_helper, "uwp_test_xaml_swapchain_helper not exported\n" );
    if (!p_helper) return;
    inst = p_helper( 0 );
    ok( inst != NULL, "SwapChain helper instance %p.\n", inst );
    if (!inst) return;
    hvt = *(const struct test_scp_head * const *)inst;
    ok( hvt && hvt->QueryInterface && hvt->AddRef && hvt->Release &&
        hvt->GetIids && hvt->GetRuntimeClassName && hvt->GetTrustLevel,
        "SwapChain object vtbl %p.\n", (void *)hvt );
    if (!hvt || !hvt->QueryInterface) return;

    /* Primary arms echo slot 0; AGILE serves IAgileObject. */
    {
        static const GUID *arms[] = { &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject };
        for (i = 0; i < ARRAY_SIZE(arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = hvt->QueryInterface( inst, arms[i], &face );
            ok( hr == S_OK && face == inst, "SwapChain arm %lu hr %#lx face %p inst %p.\n",
                (unsigned long)i, hr, face, inst );
            if (SUCCEEDED( hr ) && face == inst) hvt->Release( face );
        }
    }

    /* Shared native slot: ISwapChainPanelNative and Native2 are one face. */
    hr = hvt->QueryInterface( inst, &IID_ISwapChainPanelNative_t, &native1 );
    ok( hr == S_OK && native1 && native1 != (void *)0xdeadbeef && native1 != inst,
        "SwapChain native QI hr %#lx native %p inst %p.\n", hr, native1, inst );
    hr = hvt->QueryInterface( inst, &IID_ISwapChainPanelNative2_t, &native2 );
    ok( hr == S_OK && native2 && native2 != (void *)0xdeadbeef && native2 != inst,
        "SwapChain native2 QI hr %#lx native2 %p inst %p.\n", hr, native2, inst );
    ok( native1 == native2, "SwapChain native/native2 shared %p/%p.\n", native1, native2 );
    if (native1 && native1 != (void *)0xdeadbeef)
    {
        nvt = *(const struct test_scp_native * const *)native1;
        ok( nvt && nvt->QueryInterface && nvt->AddRef && nvt->Release &&
            nvt->SetSwapChain && nvt->SetSwapChainHandle,
            "SwapChain native vtbl %p.\n", (void *)nvt );
        if (nvt && nvt->QueryInterface)
        {
            face = (void *)0xdeadbeef;
            hr = nvt->QueryInterface( native1, &IID_IUnknown, &face );
            ok( hr == S_OK && face == inst, "SwapChain native->IUnknown hr %#lx face %p.\n",
                hr, face );
            if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
            face = (void *)0xdeadbeef;
            hr = nvt->QueryInterface( native1, &IID_ISwapChainPanelNative_t, &face );
            ok( hr == S_OK && face == native1, "SwapChain native->native hr %#lx face %p.\n",
                hr, face );
            if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
            hr = nvt->SetSwapChain( native1, NULL );
            ok( hr == S_OK, "SwapChain SetSwapChain NULL hr %#lx.\n", hr );
            hr = nvt->SetSwapChainHandle( native1, (HANDLE)0x1234 );
            ok( hr == S_OK, "SwapChain SetSwapChainHandle hr %#lx.\n", hr );
        }
        IUnknown_Release( (IUnknown *)native1 );
    }
    if (native2 && native2 != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)native2 );

    /* Tracker arm stays after primary/native arms and answers the combase
     * tracker IID; unknown IIDs still fall through to E_NOINTERFACE. */
    face = (void *)0xdeadbeef;
    hr = hvt->QueryInterface( inst, &IID_IReferenceTracker_wine, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
        "SwapChain object tracker arm hr %#lx face %p.\n", hr, face );
    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
    face = (void *)0xdeadbeef;
    hr = hvt->QueryInterface( inst, &bogus_scp_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "SwapChain unknown QI hr %#lx face %p.\n", hr, face );
    hr = hvt->QueryInterface( inst, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "SwapChain null-out QI hr %#lx.\n", hr );

    /* GetIids stub, class name and trust-level quirks. */
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = hvt->GetIids( inst, &count, &iids );
    ok( hr == E_NOTIMPL, "SwapChain object GetIids stub hr %#lx.\n", hr );
    name = NULL;
    hr = hvt->GetRuntimeClassName( inst, &name );
    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Controls.SwapChainPanel" ),
        "SwapChain RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( raw ) );
    if (name) WindowsDeleteString( name );
    level = 0xdeadbeef;
    hr = hvt->GetTrustLevel( inst, &level );
    ok( hr == S_OK && level == BaseTrust, "SwapChain TL hr %#lx level %d.\n", hr, level );
    hr = hvt->GetTrustLevel( inst, NULL );
    ok( hr == E_POINTER, "SwapChain TL NULL hr %#lx.\n", hr );

    /* Dynamic refcount: 1 -> AddRef 2 -> Release 1 -> final Release frees. */
    added = hvt->AddRef( inst );
    ok( added == 2, "SwapChain AddRef -> %lu.\n", added );
    released = hvt->Release( inst );
    ok( released == 1, "SwapChain Release -> %lu.\n", released );
    released = hvt->Release( inst );
    ok( released == 0, "SwapChain final Release -> %lu.\n", released );
}

/* Phase A2b: core_input.c mouse_dev, controls_text_grid.c uwp_tdoc and
 * uwp_brush.c uwp_lis_args fixed singletons moved to winrt_object.h flat
 * slots.  Pins arms, declinature, GetIids stub, RCN/TL, fixed 2/1 refs and
 * the preserved 64-slot ubp_tdoc vtable index layout. */
static void test_WinrtCorePointerAndTextDocQIs(void)
{
    static const GUID IID_IPointerDevice_t =
        { 0x93c9bafc, 0xebcb, 0x467e, { 0x82, 0xc6, 0x27, 0x6f, 0xea, 0xe3, 0x6b, 0x5a } };
    static const GUID IID_ITextDocument_tdoc =
        { 0xbbee4e34, 0xbe4b, 0x4b6b, { 0x8a, 0x3b, 0x20, 0x37, 0x05, 0x2f, 0x3c, 0x77 } };
    static const GUID IID_ILoadedImageSourceLoadCompletedEventArgs_t =
        { 0x1ac60b1e, 0x7837, 0x4489, { 0xb3, 0xe5, 0xd0, 0xd5, 0xad, 0x0a, 0x56, 0xc4 } };
    static const GUID bogus_iid =
        { 0x6b5d2f90, 0x1c44, 0x4e27, { 0xa3, 0x58, 0x71, 0x09, 0xd6, 0x2e, 0xb8, 0x5c } };
    struct test_singleton_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void *(WINAPI *p_mouse)( void ) = NULL;
    void *(WINAPI *p_tdoc)( void ) = NULL;
    void *(WINAPI *p_lis)( void ) = NULL;
    void *obj, *face = (void *)0xdeadbeef, *out = (void *)0xdeadbeef;
    const struct test_singleton_vtbl *vt;
    const void * const *rawvt;
    ULONG count, added1, added2, rel1, rel2;
    IID *iids;
    HSTRING name;
    const WCHAR *raw;
    TrustLevel level;
    HRESULT hr;
    int status;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_mouse = (void *)GetProcAddress( hmod, "uwp_test_mouse_pointer_device" );
    p_tdoc = (void *)GetProcAddress( hmod, "uwp_test_uwp_tdoc_object" );
    p_lis = (void *)GetProcAddress( hmod, "uwp_test_lis_args_object" );
    ok( !!p_mouse && !!p_tdoc && !!p_lis,
        "hooks mouse=%p tdoc=%p lis=%p\n", p_mouse, p_tdoc, p_lis );
    if (!p_mouse || !p_tdoc || !p_lis) return;

    /* ---- mouse_dev ---- */
    obj = p_mouse();
    ok( obj != NULL, "mouse_pointer_device %p.\n", obj );
    vt = *(const struct test_singleton_vtbl * const *)obj;
    {
        static const GUID *arms[4] = { &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IPointerDevice_t };
        ULONG i;
        for (i = 0; i < ARRAY_SIZE(arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, arms[i], &face );
            ok( hr == S_OK && face == obj, "mouse arm %lu QI hr %#lx face %p obj %p.\n",
                (unsigned long)i, hr, face, obj );
            if (SUCCEEDED( hr )) vt->Release( face );
        }
    }
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "mouse unknown QI hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "mouse tracker QI hr %#lx face %p.\n", hr, face );
    hr = vt->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "mouse null-out QI hr %#lx.\n", hr );

    added1 = vt->AddRef( obj ); added2 = vt->AddRef( obj );
    rel1 = vt->Release( obj ); rel2 = vt->Release( obj );
    ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
        "mouse fixed refs AddRef %lu/%lu Release %lu/%lu.\n", added1, added2, rel1, rel2 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "mouse GetIids hr %#lx count %lu iids %p.\n",
        hr, count, (void *)iids );
    name = NULL;
    hr = vt->GetRuntimeClassName( obj, &name );
    ok( hr == S_OK && name != NULL, "mouse RCN hr %#lx name %p.\n", hr, name );
    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    ok( raw && !wcscmp( raw, L"Windows.Devices.Input.PointerDevice" ), "mouse RCN text %s.\n",
        wine_dbgstr_w( raw ) );
    if (name) WindowsDeleteString( name );
    level = 0xdeadbeef;
    hr = vt->GetTrustLevel( obj, &level );
    ok( hr == S_OK && level == BaseTrust, "mouse TL hr %#lx level %d.\n", hr, level );

    /* ---- uwp_tdoc ---- */
    obj = p_tdoc();
    ok( obj != NULL, "uwp_tdoc %p.\n", obj );
    vt = *(const struct test_singleton_vtbl * const *)obj;
    rawvt = *(const void * const * const *)obj;
    /* slot layout kept: 6 = noop, 10 = get_Selection, 22 = GetRange */
    hr = ((HRESULT (WINAPI *)(void *))rawvt[6])( obj );
    ok( hr == S_OK, "tdoc slot 6 noop hr %#lx.\n", hr );
    out = (void *)0xdeadbeef;
    hr = ((HRESULT (WINAPI *)(void *, void **))rawvt[10])( obj, &out );
    ok( hr == S_OK && out == obj, "tdoc slot 10 get_Selection hr %#lx out %p obj %p.\n", hr, out, obj );
    out = (void *)0xdeadbeef;
    hr = ((HRESULT (WINAPI *)(void *, INT32, INT32, void **))rawvt[22])( obj, 0, 1, &out );
    ok( hr == S_OK && out == obj, "tdoc slot 22 GetRange hr %#lx out %p obj %p.\n", hr, out, obj );

    {
        static const GUID *arms[4] = { &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_ITextDocument_tdoc };
        ULONG i;
        for (i = 0; i < ARRAY_SIZE(arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, arms[i], &face );
            ok( hr == S_OK && face == obj, "tdoc arm %lu QI hr %#lx face %p obj %p.\n",
                (unsigned long)i, hr, face, obj );
            if (SUCCEEDED( hr )) vt->Release( face );
        }
    }
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "tdoc unknown QI hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "tdoc tracker QI hr %#lx face %p.\n", hr, face );
    hr = vt->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "tdoc null-out QI hr %#lx.\n", hr );

    added1 = vt->AddRef( obj ); added2 = vt->AddRef( obj );
    rel1 = vt->Release( obj ); rel2 = vt->Release( obj );
    ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
        "tdoc fixed refs AddRef %lu/%lu Release %lu/%lu.\n", added1, added2, rel1, rel2 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "tdoc GetIids hr %#lx count %lu iids %p.\n",
        hr, count, (void *)iids );
    name = NULL;
    hr = vt->GetRuntimeClassName( obj, &name );
    ok( hr == S_OK && name != NULL, "tdoc RCN hr %#lx name %p.\n", hr, name );
    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    ok( raw && !wcscmp( raw, L"Windows.UI.Text.RichEditTextDocument" ), "tdoc RCN text %s.\n",
        wine_dbgstr_w( raw ) );
    if (name) WindowsDeleteString( name );
    level = 0xdeadbeef;
    hr = vt->GetTrustLevel( obj, &level );
    ok( hr == S_OK && level == BaseTrust, "tdoc TL hr %#lx level %d.\n", hr, level );

    /* ---- uwp_lis_args ---- */
    obj = p_lis();
    ok( obj != NULL, "uwp_lis_args %p.\n", obj );
    vt = *(const struct test_singleton_vtbl * const *)obj;
    rawvt = *(const void * const * const *)obj;
    {
        static const GUID *arms[4] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject,
            &IID_ILoadedImageSourceLoadCompletedEventArgs_t,
        };
        ULONG i;
        for (i = 0; i < ARRAY_SIZE(arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, arms[i], &face );
            ok( hr == S_OK && face == obj, "lis args arm %lu QI hr %#lx face %p obj %p.\n",
                (unsigned long)i, hr, face, obj );
            if (SUCCEEDED( hr )) vt->Release( face );
        }
    }
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "lis args unknown QI hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "lis args tracker QI hr %#lx face %p.\n", hr, face );
    hr = vt->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "lis args null-out QI hr %#lx.\n", hr );

    added1 = vt->AddRef( obj ); added2 = vt->AddRef( obj );
    rel1 = vt->Release( obj ); rel2 = vt->Release( obj );
    ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
        "lis args fixed refs AddRef %lu/%lu Release %lu/%lu.\n", added1, added2, rel1, rel2 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "lis args GetIids hr %#lx count %lu iids %p.\n",
        hr, count, (void *)iids );
    name = NULL;
    hr = vt->GetRuntimeClassName( obj, &name );
    ok( hr == S_OK && name != NULL, "lis args RCN hr %#lx name %p.\n", hr, name );
    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    ok( raw && !wcscmp( raw, L"Windows.UI.Xaml.Media.LoadedImageSourceLoadCompletedEventArgs" ),
        "lis args RCN text %s.\n", wine_dbgstr_w( raw ) );
    if (name) WindowsDeleteString( name );
    level = 0xdeadbeef;
    hr = vt->GetTrustLevel( obj, &level );
    ok( hr == S_OK && level == BaseTrust, "lis args TL hr %#lx level %d.\n", hr, level );
    status = 0xdeadbeef;
    hr = ((HRESULT (WINAPI *)(void *, int *))rawvt[6])( obj, &status );
    ok( hr == S_OK && status == 0, "lis args get_Status hr %#lx status %d.\n", hr, status );
}

/* Phase A3: boxed Thickness/CornerRadius/Color values on the winrt_object
 * flat-slot kernel.  Two flat leading slots (slot 0 canonical identity,
 * slot 1 IPropertyValue), per-instance variant IID check, shared dynamic
 * refcount, empty GetIids, no tracker arm, destroy on last release. */
static void test_WinrtCoreBoxedValueQIs(void)
{
    static const GUID IID_IReference_Thickness_UWP_t =
        { 0xa19f7ba8, 0xd8cd, 0x5df2, { 0xab, 0x44, 0xfe, 0xfd, 0x26, 0x64, 0x44, 0x84 } };
    static const GUID IID_IReference_CornerRadius_UWP_t =
        { 0x96d922e6, 0xa7ca, 0x5c21, { 0xb9, 0xf7, 0xe4, 0x50, 0x4e, 0x8c, 0x71, 0x12 } };
    static const GUID IID_IReference_Color_UWP_t =
        { 0xab8e5d11, 0xb0c1, 0x5a21, { 0x95, 0xae, 0xf1, 0x6b, 0xf3, 0xa3, 0x76, 0x24 } };
    static const GUID bogus_iid =
        { 0x7c4f1b26, 0x8d39, 0x4a55, { 0x9e, 0x02, 0x5b, 0x77, 0xc1, 0x60, 0x3a, 0xd8 } };
    struct test_boxed_face_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    struct test_boxed_pv_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *get_Type)( void *, INT32 * );
        HRESULT (WINAPI *get_IsNumericScalar)( void *, boolean * );
    };
    struct test_boxed_ref_double_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *get_Value)( void *, double * );
    };
    struct test_boxed_ref_byte_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *get_Value)( void *, BYTE * );
    };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_thickness)( const double *, long ) = NULL;
    void * (WINAPI *p_color)( UINT32 ) = NULL;
    const struct test_boxed_face_vtbl *vt, *cv;
    const struct test_boxed_pv_vtbl *pvt;
    const struct test_boxed_ref_double_vtbl *dvt;
    const struct test_boxed_ref_byte_vtbl *bvt;
    const GUID *arms[4] = { NULL, NULL, &IID_IAgileObject, NULL };
    double vec[4] = { 1.5, 2.5, 3.5, 4.5 };
    double outv[4];
    BYTE argb[4];
    void *obj, *face, *pv;
    const WCHAR *raw;
    HSTRING name = NULL;
    ULONG count, added1, added2, rel1, rel2, rel3, rel4;
    IID *iids;
    TrustLevel level;
    INT32 ptype;
    boolean numeric;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_thickness = (void *)GetProcAddress( hmod, "uwp_test_box_thickness_value" );
    ok( !!p_thickness, "uwp_test_box_thickness_value not exported\n" );
    p_color = (void *)GetProcAddress( hmod, "uwp_test_box_color_value" );
    ok( !!p_color, "uwp_test_box_color_value not exported\n" );
    if (!p_thickness || !p_color) return;

    /* ---- Thickness boxed value (non-CornerRadius variant) ---- */
    obj = p_thickness( vec, 0 );
    ok( obj != NULL, "boxed thickness %p.\n", obj );
    if (!obj) return;
    vt = *(const struct test_boxed_face_vtbl * const *)obj;
    dvt = (const struct test_boxed_ref_double_vtbl *)vt;
    arms[0] = &IID_IUnknown;
    arms[1] = &IID_IInspectable;
    arms[3] = &IID_IReference_Thickness_UWP_t;
    {
        ULONG i;
        for (i = 0; i < ARRAY_SIZE(arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, arms[i], &face );
            ok( hr == S_OK && face == obj, "thickness arm %lu QI hr %#lx face %p obj %p.\n",
                (unsigned long)i, hr, face, obj );
            if (SUCCEEDED( hr )) vt->Release( face );
        }
    }
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReference_CornerRadius_UWP_t, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "thickness wrong variant QI hr %#lx face %p.\n", hr, face );
    pv = NULL;
    hr = vt->QueryInterface( obj, &IID_IPropertyValue, &pv );
    ok( hr == S_OK && pv != NULL && pv != obj && pv != (void *)0xdeadbeef,
        "thickness IPropertyValue QI hr %#lx pv %p obj %p.\n", hr, pv, obj );
    if (FAILED( hr ) || !pv)
    {
        vt->Release( obj );
        return;
    }
    pvt = *(const struct test_boxed_pv_vtbl * const *)pv;

    /* shared dynamic refcount across both flat faces */
    added1 = pvt->AddRef( pv );
    added2 = vt->AddRef( obj );
    rel1 = vt->Release( obj );
    rel2 = pvt->Release( pv );
    ok( added1 == 3 && added2 == 4 && rel1 == 3 && rel2 == 2,
        "thickness shared refs AddRef %lu/%lu Release %lu/%lu.\n",
        added1, added2, rel1, rel2 );

    face = (void *)0xdeadbeef;
    hr = pvt->QueryInterface( pv, &IID_IUnknown, &face );
    ok( hr == S_OK && face == obj, "thickness pv->IUnknown hr %#lx face %p obj %p.\n", hr, face, obj );
    if (SUCCEEDED( hr )) vt->Release( face );
    face = (void *)0xdeadbeef;
    hr = pvt->QueryInterface( pv, &IID_IReference_Thickness_UWP_t, &face );
    ok( hr == S_OK && face == obj, "thickness pv variant QI hr %#lx face %p obj %p.\n", hr, face, obj );
    if (SUCCEEDED( hr )) vt->Release( face );
    face = (void *)0xdeadbeef;
    hr = pvt->QueryInterface( pv, &IID_IReference_CornerRadius_UWP_t, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "thickness pv wrong-variant QI hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = pvt->QueryInterface( pv, &IID_IPropertyValue, &face );
    ok( hr == S_OK && face == pv, "thickness pv->IPropertyValue hr %#lx face %p pv %p.\n", hr, face, pv );
    if (SUCCEEDED( hr )) pvt->Release( face );

    ptype = -1;
    hr = pvt->get_Type( pv, &ptype );
    ok( hr == S_OK && ptype == 20, "thickness PV Type hr %#lx type %d.\n", hr, ptype );
    numeric = TRUE;
    hr = pvt->get_IsNumericScalar( pv, &numeric );
    ok( hr == S_OK && numeric == FALSE, "thickness PV IsNumericScalar hr %#lx val %d.\n", hr, numeric );
    memset( outv, 0, sizeof(outv) );
    hr = dvt->get_Value( obj, outv );
    ok( hr == S_OK && outv[0] == 1.5 && outv[1] == 2.5 && outv[2] == 3.5 && outv[3] == 4.5,
        "thickness get_Value hr %#lx vals %g,%g,%g,%g.\n", hr, outv[0], outv[1], outv[2], outv[3] );
    name = NULL;
    hr = vt->GetRuntimeClassName( obj, &name );
    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.Foundation.IReference`1<Windows.UI.Xaml.Thickness>" ),
        "thickness RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( raw ) );
    if (name) WindowsDeleteString( name );
    name = NULL;
    hr = pvt->GetRuntimeClassName( pv, &name );
    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.Foundation.IReference`1<Windows.UI.Xaml.Thickness>" ),
        "thickness pv RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( raw ) );
    if (name) WindowsDeleteString( name );

    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "thickness GetIids hr %#lx count %lu iids %p.\n",
        hr, count, (void *)iids );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = pvt->GetIids( pv, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "thickness pv GetIids hr %#lx count %lu iids %p.\n",
        hr, count, (void *)iids );

    level = 0xdeadbeef;
    hr = vt->GetTrustLevel( obj, &level );
    ok( hr == S_OK && level == BaseTrust, "thickness TL hr %#lx level %d.\n", hr, level );
    level = 0xdeadbeef;
    hr = pvt->GetTrustLevel( pv, &level );
    ok( hr == S_OK && level == BaseTrust, "thickness pv TL hr %#lx level %d.\n", hr, level );

    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "thickness tracker QI hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = pvt->QueryInterface( pv, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "thickness pv tracker QI hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "thickness unknown QI hr %#lx face %p.\n", hr, face );
    hr = vt->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "thickness null-out QI hr %#lx.\n", hr );

    /* last release destroys: 2 -> 1 (pv QI ref) -> 0 (original ref) */
    rel3 = pvt->Release( pv );
    rel4 = vt->Release( obj );
    ok( rel3 == 1 && rel4 == 0, "thickness final refs Release %lu/%lu.\n", rel3, rel4 );

    /* ---- CornerRadius variant ---- */
    obj = p_thickness( vec, 1 );
    ok( obj != NULL, "boxed corner radius %p.\n", obj );
    if (!obj) return;
    vt = *(const struct test_boxed_face_vtbl * const *)obj;
    dvt = (const struct test_boxed_ref_double_vtbl *)vt;
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReference_CornerRadius_UWP_t, &face );
    ok( hr == S_OK && face == obj, "corner radius variant QI hr %#lx face %p obj %p.\n", hr, face, obj );
    if (SUCCEEDED( hr )) vt->Release( face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReference_Thickness_UWP_t, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "corner radius wrong variant QI hr %#lx face %p.\n", hr, face );
    name = NULL;
    hr = vt->GetRuntimeClassName( obj, &name );
    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.Foundation.IReference`1<Windows.UI.Xaml.CornerRadius>" ),
        "corner radius RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( raw ) );
    if (name) WindowsDeleteString( name );
    memset( outv, 0, sizeof(outv) );
    hr = dvt->get_Value( obj, outv );
    ok( hr == S_OK && outv[0] == 1.5 && outv[1] == 2.5 && outv[2] == 3.5 && outv[3] == 4.5,
        "corner radius get_Value hr %#lx vals %g,%g,%g,%g.\n",
        hr, outv[0], outv[1], outv[2], outv[3] );
    rel3 = vt->Release( obj );
    ok( rel3 == 0, "corner radius final Release %lu.\n", rel3 );

    /* ---- Color boxed value ---- */
    obj = p_color( 0x11223344 );
    ok( obj != NULL, "boxed color %p.\n", obj );
    if (!obj) return;
    cv = *(const struct test_boxed_face_vtbl * const *)obj;
    bvt = (const struct test_boxed_ref_byte_vtbl *)cv;
    arms[0] = &IID_IUnknown;
    arms[1] = &IID_IInspectable;
    arms[3] = &IID_IReference_Color_UWP_t;
    {
        ULONG i;
        for (i = 0; i < ARRAY_SIZE(arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = cv->QueryInterface( obj, arms[i], &face );
            ok( hr == S_OK && face == obj, "color arm %lu QI hr %#lx face %p obj %p.\n",
                (unsigned long)i, hr, face, obj );
            if (SUCCEEDED( hr )) cv->Release( face );
        }
    }
    face = (void *)0xdeadbeef;
    hr = cv->QueryInterface( obj, &IID_IReference_Thickness_UWP_t, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "color wrong thickness QI hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = cv->QueryInterface( obj, &IID_IReference_CornerRadius_UWP_t, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "color wrong corner QI hr %#lx face %p.\n", hr, face );
    pv = NULL;
    hr = cv->QueryInterface( obj, &IID_IPropertyValue, &pv );
    ok( hr == S_OK && pv != NULL && pv != obj && pv != (void *)0xdeadbeef,
        "color IPropertyValue QI hr %#lx pv %p obj %p.\n", hr, pv, obj );
    if (FAILED( hr ) || !pv)
    {
        cv->Release( obj );
        return;
    }
    pvt = *(const struct test_boxed_pv_vtbl * const *)pv;

    added1 = pvt->AddRef( pv );
    added2 = cv->AddRef( obj );
    rel1 = cv->Release( obj );
    rel2 = pvt->Release( pv );
    ok( added1 == 3 && added2 == 4 && rel1 == 3 && rel2 == 2,
        "color shared refs AddRef %lu/%lu Release %lu/%lu.\n",
        added1, added2, rel1, rel2 );

    face = (void *)0xdeadbeef;
    hr = pvt->QueryInterface( pv, &IID_IUnknown, &face );
    ok( hr == S_OK && face == obj, "color pv->IUnknown hr %#lx face %p obj %p.\n", hr, face, obj );
    if (SUCCEEDED( hr )) cv->Release( face );
    face = (void *)0xdeadbeef;
    hr = pvt->QueryInterface( pv, &IID_IReference_Color_UWP_t, &face );
    ok( hr == S_OK && face == obj, "color pv variant QI hr %#lx face %p obj %p.\n", hr, face, obj );
    if (SUCCEEDED( hr )) cv->Release( face );
    face = (void *)0xdeadbeef;
    hr = pvt->QueryInterface( pv, &IID_IPropertyValue, &face );
    ok( hr == S_OK && face == pv, "color pv->IPropertyValue hr %#lx face %p pv %p.\n", hr, face, pv );
    if (SUCCEEDED( hr )) pvt->Release( face );

    ptype = -1;
    hr = pvt->get_Type( pv, &ptype );
    ok( hr == S_OK && ptype == 20, "color PV Type hr %#lx type %d.\n", hr, ptype );
    numeric = TRUE;
    hr = pvt->get_IsNumericScalar( pv, &numeric );
    ok( hr == S_OK && numeric == FALSE, "color PV IsNumericScalar hr %#lx val %d.\n", hr, numeric );
    memset( argb, 0, sizeof(argb) );
    hr = bvt->get_Value( obj, argb );
    ok( hr == S_OK && argb[0] == 0x11 && argb[1] == 0x22 && argb[2] == 0x33 && argb[3] == 0x44,
        "color get_Value hr %#lx argb %02x%02x%02x%02x.\n", hr, argb[0], argb[1], argb[2], argb[3] );
    name = NULL;
    hr = cv->GetRuntimeClassName( obj, &name );
    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.Foundation.IReference`1<Windows.UI.Color>" ),
        "color RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( raw ) );
    if (name) WindowsDeleteString( name );
    name = NULL;
    hr = pvt->GetRuntimeClassName( pv, &name );
    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.Foundation.IReference`1<Windows.UI.Color>" ),
        "color pv RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( raw ) );
    if (name) WindowsDeleteString( name );

    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = cv->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "color GetIids hr %#lx count %lu iids %p.\n",
        hr, count, (void *)iids );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = pvt->GetIids( pv, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "color pv GetIids hr %#lx count %lu iids %p.\n",
        hr, count, (void *)iids );

    level = 0xdeadbeef;
    hr = cv->GetTrustLevel( obj, &level );
    ok( hr == S_OK && level == BaseTrust, "color TL hr %#lx level %d.\n", hr, level );
    level = 0xdeadbeef;
    hr = pvt->GetTrustLevel( pv, &level );
    ok( hr == S_OK && level == BaseTrust, "color pv TL hr %#lx level %d.\n", hr, level );

    face = (void *)0xdeadbeef;
    hr = cv->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "color tracker QI hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = pvt->QueryInterface( pv, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "color pv tracker QI hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = cv->QueryInterface( obj, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "color unknown QI hr %#lx face %p.\n", hr, face );
    hr = cv->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "color null-out QI hr %#lx.\n", hr );

    rel3 = pvt->Release( pv );
    rel4 = cv->Release( obj );
    ok( rel3 == 1 && rel4 == 0, "color final refs Release %lu/%lu.\n", rel3, rel4 );
}

/* Phase A4b: standalone statics helpers and class factory vtbl set on
 * winrt_object.h flat slots.  Pins canonical/agile/statics arms, legacy
 * cross-object/catch-all quirks, tracker arm vs decline parity, fixed 2/1
 * refs, empty GetIids lists, RCN/TL and FTM Marshal on scb_factory_obj. */
static void test_WinrtCoreStaticsControlsQIs(void)
{
    static const GUID IID_IElementCompositionPreviewStatics_t =
        { 0x08c92b38, 0xec99, 0x4c55, { 0xbc, 0x85, 0xa1, 0xc1, 0x80, 0xb2, 0x76, 0x46 } };
    static const GUID IID_IElementCompositionPreviewStatics2_t =
        { 0x24148fbb, 0x23d6, 0x4f37, { 0xba, 0x0c, 0x07, 0x33, 0xe7, 0x99, 0x72, 0x2d } };
    static const GUID IID_IElementCompositionPreviewStatics_WinUI3_t =
        { 0x585a3a99, 0x9d25, 0x5673, { 0xa1, 0x0d, 0xd1, 0xf2, 0x92, 0xb8, 0x50, 0x53 } };
    static const GUID IID_IElementCompositionPreviewStatics_WinUI3_v2_t =
        { 0x84da5a6c, 0x0cfa, 0x532b, { 0x9b, 0x15, 0xcc, 0xd9, 0x86, 0x37, 0x43, 0x42 } };
    static const GUID IID_ILayoutInformationStatics_t =
        { 0xcf06cf99, 0x58e9, 0x4682, { 0x83, 0x26, 0x50, 0xca, 0xab, 0x65, 0xed, 0x7c } };
    static const GUID IID_IConnectedAnimationService_t =
        { 0x1c6875c9, 0x19bb, 0x4d47, { 0xb9, 0xaa, 0x66, 0xc8, 0x02, 0xdc, 0xb9, 0xff } };
    static const GUID IID_IConnectedAnimationServiceStatics_t =
        { 0xc7078ea5, 0xd688, 0x40e8, { 0x8f, 0x90, 0x96, 0xa6, 0x27, 0x92, 0x73, 0xd2 } };
    static const GUID IID_ILoadedImageSurfaceStatics_t =
        { 0x22b8edf6, 0x84ad, 0x40ab, { 0x93, 0x7d, 0x48, 0x71, 0x61, 0x3e, 0x76, 0x5d } };
    static const GUID IID_IDurationHelperStatics_t =
        { 0xbc88093e, 0x3547, 0x4ec0, { 0xb5, 0x19, 0xff, 0xa8, 0xf9, 0xc4, 0x83, 0x8c } };
    static const GUID IID_IGridLengthHelperStatics_t =
        { 0x9d457b9b, 0x019f, 0x4266, { 0x88, 0x72, 0x21, 0x5f, 0x19, 0x8f, 0x6a, 0x9d } };
    static const GUID IID_IGridLengthHelperStatics_WinUI_t =
        { 0xcea8881b, 0x4e64, 0x535d, { 0x9f, 0xcd, 0xb4, 0x82, 0x8d, 0x39, 0x79, 0xb0 } };
    static const GUID IID_IPageStackEntryFactory_t =
        { 0x4454048a, 0xa8b9, 0x4f78, { 0x9b, 0x84, 0x1f, 0x51, 0xf5, 0x88, 0x51, 0xff } };
    static const GUID IID_IFocusManagerStatics_t =
        { 0x1eccd326, 0x8182, 0x4482, { 0x82, 0x6a, 0x09, 0x18, 0xe9, 0xed, 0x9a, 0xf7 } };
    static const GUID IID_IFocusManagerStatics4_t =
        { 0x29276e9c, 0x1c6c, 0x414a, { 0xba, 0x1c, 0x96, 0xef, 0xd5, 0x96, 0x2b, 0xcd } };
    static const GUID IID_IFocusManagerStatics6_t =
        { 0x3546a1b6, 0x20bf, 0x5007, { 0x92, 0x9d, 0xe6, 0xd3, 0x2e, 0x16, 0xaf, 0xe4 } };
    static const GUID IID_IFocusManagerStatics7_t =
        { 0x95d6fa97, 0xf0fc, 0x5c32, { 0xb2, 0x9d, 0x07, 0xc0, 0x4e, 0xc9, 0x66, 0xb0 } };
    static const GUID IID_IRenderingEventArgs_t =
        { 0x5bf7d30d, 0x9748, 0x4aed, { 0x83, 0x80, 0xd7, 0x89, 0x0e, 0xb7, 0x76, 0xa0 } };
    static const GUID IID_ISolidColorBrushFactory_t =
        { 0xd935ce0c, 0x86f5, 0x4da6, { 0x8a, 0x27, 0xb1, 0x61, 0x9e, 0xf7, 0xf9, 0x2b } };
    static const GUID IID_IThicknessHelperStatics_t =
        { 0xc0991a7c, 0x070c, 0x4da6, { 0x87, 0x84, 0x01, 0xca, 0x80, 0x0e, 0xb7, 0x3a } };
    static const GUID IID_IButtonBaseStatics_t =
        { 0x77b0fb6e, 0x2950, 0x4b42, { 0xbf, 0xae, 0xf1, 0x05, 0xaa, 0x5a, 0xa1, 0x16 } };
    static const GUID IID_IButtonBaseStatics_Alt_t =
        { 0x67ef17e1, 0xfe37, 0x474f, { 0x9e, 0x97, 0x3b, 0x5e, 0x0b, 0x30, 0xf2, 0xdf } };
    static const GUID IID_IButtonFactory_t =
        { 0x80a13c19, 0x843a, 0x451c, { 0x8c, 0xf5, 0x44, 0xc7, 0x01, 0xb0, 0xe2, 0x16 } };
    static const GUID IID_IContentExternalOutputLink_WinUI3_t =
        { 0x1054bf83, 0xb35b, 0x5fde, { 0x8d, 0xd7, 0xac, 0x3b, 0xb3, 0xe6, 0xce, 0x27 } };
    static const GUID IID_IDCompositionTarget_t =
        { 0xeacdd04c, 0x117e, 0x4e17, { 0x88, 0xf4, 0xd1, 0xb1, 0x2b, 0x0e, 0x3d, 0x89 } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID bogus_iid =
        { 0x93b7d61c, 0x4a2e, 0x4f10, { 0x8c, 0x21, 0x77, 0x55, 0xe0, 0x9a, 0x3b, 0x44 } };
    struct test_singleton_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    struct test_cas_statics_vtbl
    {
        struct test_singleton_vtbl base;
        HRESULT (WINAPI *GetForCurrentView)( void *, void ** );
    };
    struct test_render_args_vtbl
    {
        struct test_singleton_vtbl base;
        HRESULT (WINAPI *get_RenderingTime)( void *, INT64 * );
    };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void *(WINAPI *p_obj)( UINT32 ) = NULL;
    void *(WINAPI *p_cobj)( UINT32 ) = NULL;
    HRESULT (WINAPI *p_ceol)( void ** ) = NULL;
    const struct test_singleton_vtbl *vt;
    const struct test_cas_statics_vtbl *cvt;
    const struct test_render_args_vtbl *rvt;
    void *obj, *obj2, *face, *out, *statics, *comp, *target;
    IActivationFactory *af = NULL;
    HSTRING hcls = NULL, hstr = NULL;
    const WCHAR *raw;
    ULONG added1, added2, rel1, rel2, count;
    IID *iids;
    TrustLevel level;
    INT64 rt = 0;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_obj = (void *)GetProcAddress( hmod, "uwp_test_statics_object" );
    p_cobj = (void *)GetProcAddress( hmod, "uwp_test_statics_controls_object" );
    p_ceol = (void *)GetProcAddress( hmod, "uwp_test_ceol_instance" );
    ok( !!p_obj && !!p_cobj && !!p_ceol,
        "statics hooks obj=%p cobj=%p ceol=%p\n", (void *)p_obj, (void *)p_cobj, (void *)p_ceol );
    if (!p_obj || !p_cobj || !p_ceol) return;

    /* ---- ElementCompositionPreview statics trio (legacy cross arms) ---- */
    obj = p_obj( 0 );
    obj2 = p_obj( 1 );
    ok( obj && obj2 && p_obj( 2 ) && p_obj( 3 ), "ecp/layout objects %p/%p\n", obj, obj2 );
    if (!obj || !obj2) return;
    vt = *(const struct test_singleton_vtbl * const *)obj;
    {
        static const GUID *arms[5] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject,
            &IID_IActivationFactory, &IID_IElementCompositionPreviewStatics_t,
        };
        ULONG i;
        for (i = 0; i < ARRAY_SIZE(arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, arms[i], &face );
            ok( hr == S_OK && face == obj, "ecp statics arm %lu hr %#lx face %p obj %p\n",
                (unsigned long)i, hr, face, obj );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
    }
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IElementCompositionPreviewStatics_WinUI3_t, &face );
    ok( hr == S_OK && face == obj2, "ecp winui cross QI hr %#lx face %p obj2 %p\n", hr, face, obj2 );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IElementCompositionPreviewStatics_WinUI3_v2_t, &face );
    ok( hr == S_OK && face == obj2, "ecp winui2 cross QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IElementCompositionPreviewStatics2_t, &face );
    ok( hr == S_OK && face == p_obj( 2 ), "ecp statics2 cross QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "ecp unknown QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTrackerTarget_t, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "ecp tracker target QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
        "ecp tracker arm hr %#lx face %p\n", hr, face );
    if (SUCCEEDED(hr) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
    hr = vt->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "ecp null-out QI hr %#lx\n", hr );
    added1 = vt->AddRef( obj ); added2 = vt->AddRef( obj );
    rel1 = vt->Release( obj ); rel2 = vt->Release( obj );
    ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
        "ecp fixed refs %lu/%lu %lu/%lu\n", added1, added2, rel1, rel2 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "ecp GetIids hr %#lx count %lu iids %p\n",
        hr, count, (void *)iids );
    hstr = NULL;
    hr = vt->GetRuntimeClassName( obj, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Hosting.ElementCompositionPreview" ),
        "ecp RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );
    level = 0xdeadbeef;
    hr = vt->GetTrustLevel( obj, &level );
    ok( hr == S_OK && level == BaseTrust, "ecp TL hr %#lx level %d\n", hr, level );

    vt = *(const struct test_singleton_vtbl * const *)obj2;
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj2, &IID_IElementCompositionPreviewStatics_WinUI3_t, &face );
    ok( hr == S_OK && face == obj2, "ecp winui own QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj2, &IID_IElementCompositionPreviewStatics_t, &face );
    ok( hr == S_OK && face == obj, "ecp winui cross UWP QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj2, &IID_IElementCompositionPreviewStatics2_t, &face );
    ok( hr == S_OK && face == p_obj( 2 ), "ecp winui cross statics2 QI hr %#lx face %p\n", hr, face );
    vt = *(const struct test_singleton_vtbl * const *)p_obj( 2 );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( p_obj( 2 ), &IID_IElementCompositionPreviewStatics2_t, &face );
    ok( hr == S_OK && face == p_obj( 2 ), "ecp statics2 own QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( p_obj( 2 ), &IID_IElementCompositionPreviewStatics_WinUI3_t, &face );
    ok( hr == S_OK && face == obj2, "ecp statics2 cross winui QI hr %#lx face %p\n", hr, face );

    vt = *(const struct test_singleton_vtbl * const *)p_obj( 3 );
    {
        static const GUID *arms[4] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory,
        };
        ULONG i;
        for (i = 0; i < ARRAY_SIZE(arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( p_obj( 3 ), arms[i], &face );
            ok( hr == S_OK && face == p_obj( 3 ), "layout_info arm %lu hr %#lx face %p\n",
                (unsigned long)i, hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
    }
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( p_obj( 3 ), &IID_IElementCompositionPreviewStatics_t, &face );
    ok( hr == S_OK && face == obj, "layout_info cross UWP QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( p_obj( 3 ), &IID_ILayoutInformationStatics_t, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "layout_info own IID legacy QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( p_obj( 3 ), &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "layout_info unknown QI hr %#lx face %p\n", hr, face );
    added1 = vt->AddRef( p_obj( 3 ) ); rel1 = vt->Release( p_obj( 3 ) );
    ok( added1 == 2 && rel1 == 1, "layout_info fixed refs %lu/%lu\n", added1, rel1 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( p_obj( 3 ), &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "layout_info GetIids hr %#lx count %lu\n", hr, count );

    /* ---- ConnectedAnimationService / statics ---- */
    obj = p_obj( 4 );
    vt = *(const struct test_singleton_vtbl * const *)obj;
    {
        static const GUID *arms[4] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IConnectedAnimationService_t,
        };
        ULONG i;
        for (i = 0; i < ARRAY_SIZE(arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, arms[i], &face );
            ok( hr == S_OK && face == obj, "cas arm %lu hr %#lx face %p\n", (unsigned long)i, hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
    }
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "cas tracker decline hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "cas unknown QI hr %#lx face %p\n", hr, face );
    added1 = vt->AddRef( obj ); rel1 = vt->Release( obj );
    ok( added1 == 2 && rel1 == 1, "cas fixed refs %lu/%lu\n", added1, rel1 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "cas GetIids hr %#lx count %lu\n", hr, count );

    obj2 = p_obj( 5 );
    cvt = *(const struct test_cas_statics_vtbl * const *)obj2;
    face = (void *)0xdeadbeef;
    hr = cvt->base.QueryInterface( obj2, &IID_IConnectedAnimationServiceStatics_t, &face );
    ok( hr == S_OK && face == obj2, "cas statics own QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = cvt->base.QueryInterface( obj2, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "cas statics tracker decline hr %#lx face %p\n", hr, face );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = cvt->base.GetIids( obj2, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "cas statics GetIids hr %#lx count %lu\n", hr, count );
    hstr = NULL;
    hr = cvt->base.GetRuntimeClassName( obj2, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Media.Animation.ConnectedAnimationService" ),
        "cas statics RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );
    out = (void *)0xdeadbeef;
    hr = cvt->GetForCurrentView( obj2, &out );
    ok( hr == S_OK && out == obj, "cas statics GetForCurrentView hr %#lx out %p obj %p\n", hr, out, obj );

    /* ---- LoadedImageSurface / Duration / GridLength statics ---- */
    obj = p_obj( 6 );
    vt = *(const struct test_singleton_vtbl * const *)obj;
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_ILoadedImageSurfaceStatics_t, &face );
    ok( hr == S_OK && face == obj, "lis statics QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "lis statics tracker decline hr %#lx face %p\n", hr, face );
    added1 = vt->AddRef( obj ); rel1 = vt->Release( obj );
    ok( added1 == 2 && rel1 == 1, "lis statics fixed refs %lu/%lu\n", added1, rel1 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "lis statics GetIids hr %#lx count %lu\n", hr, count );
    hstr = NULL;
    hr = vt->GetRuntimeClassName( obj, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Media.LoadedImageSurface" ),
        "lis statics RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );

    obj = p_obj( 7 );
    vt = *(const struct test_singleton_vtbl * const *)obj;
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IDurationHelperStatics_t, &face );
    ok( hr == S_OK && face == obj, "duration statics QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "duration tracker decline hr %#lx face %p\n", hr, face );
    added1 = vt->AddRef( obj ); rel1 = vt->Release( obj );
    ok( added1 == 2 && rel1 == 1, "duration fixed refs %lu/%lu\n", added1, rel1 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "duration GetIids hr %#lx count %lu\n", hr, count );
    hstr = NULL;
    hr = vt->GetRuntimeClassName( obj, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.DurationHelper" ),
        "duration RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );

    obj = p_obj( 8 );
    vt = *(const struct test_singleton_vtbl * const *)obj;
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IGridLengthHelperStatics_t, &face );
    ok( hr == S_OK && face == obj, "gl UWP QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IGridLengthHelperStatics_WinUI_t, &face );
    ok( hr == S_OK && face == obj, "gl WinUI QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "gl tracker decline hr %#lx face %p\n", hr, face );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "gl GetIids hr %#lx count %lu\n", hr, count );
    hstr = NULL;
    hr = vt->GetRuntimeClassName( obj, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.GridLengthHelper" ),
        "gl RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );

    /* ---- FlyoutBase statics legacy E_NOINTERFACE contract + PageStackEntry factory ---- */
    obj = p_obj( 9 );
    vt = *(const struct test_singleton_vtbl * const *)obj;
    {
        static const GUID *arms[7] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory,
            &bogus_iid, &IID_IMarshal, &IID_IReferenceTracker_wine,
        };
        ULONG i;
        for (i = 0; i < ARRAY_SIZE(arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, arms[i], &face );
            ok( hr == E_NOINTERFACE && face == NULL, "flyout statics arm %lu hr %#lx face %p\n",
                (unsigned long)i, hr, face );
        }
    }
    added1 = vt->AddRef( obj ); rel1 = vt->Release( obj );
    ok( added1 == 2 && rel1 == 1, "flyout statics fixed refs %lu/%lu\n", added1, rel1 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "flyout statics GetIids hr %#lx count %lu\n", hr, count );
    hstr = NULL;
    hr = vt->GetRuntimeClassName( obj, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.FrameworkElement" ),
        "flyout statics RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );

    obj = p_obj( 10 );
    vt = *(const struct test_singleton_vtbl * const *)obj;
    {
        static const GUID *arms[4] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IPageStackEntryFactory_t,
        };
        ULONG i;
        for (i = 0; i < ARRAY_SIZE(arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, arms[i], &face );
            ok( hr == S_OK && face == obj, "pse factory arm %lu hr %#lx face %p\n",
                (unsigned long)i, hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
    }
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "pse tracker decline hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "pse unknown QI hr %#lx face %p\n", hr, face );
    hr = vt->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "pse null-out QI hr %#lx\n", hr );
    added1 = vt->AddRef( obj ); rel1 = vt->Release( obj );
    ok( added1 == 2 && rel1 == 1, "pse fixed refs %lu/%lu\n", added1, rel1 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "pse GetIids hr %#lx count %lu\n", hr, count );
    hstr = NULL;
    hr = vt->GetRuntimeClassName( obj, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Navigation.PageStackEntry" ),
        "pse RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );

    /* ---- FocusManager statics4/6/7 cores (cross-object legacy arms) ---- */
    obj = p_cobj( 0 );
    obj2 = p_cobj( 1 );
    ok( obj && obj2, "fm statics objects %p/%p\n", obj, obj2 );
    if (!obj || !obj2) return;
    vt = *(const struct test_singleton_vtbl * const *)obj;
    {
        static const GUID *arms[5] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject,
            &IID_IActivationFactory, &IID_IFocusManagerStatics4_t,
        };
        ULONG i;
        for (i = 0; i < ARRAY_SIZE(arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, arms[i], &face );
            ok( hr == S_OK && face == obj, "fm4 arm %lu hr %#lx face %p\n", (unsigned long)i, hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
    }
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IFocusManagerStatics6_t, &face );
    ok( hr == S_OK && face == obj2, "fm4 cross statics6 hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IFocusManagerStatics7_t, &face );
    ok( hr == S_OK && face == obj2, "fm4 cross statics7 hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "fm4 tracker decline hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "fm4 unknown QI hr %#lx face %p\n", hr, face );
    added1 = vt->AddRef( obj ); rel1 = vt->Release( obj );
    ok( added1 == 2 && rel1 == 1, "fm4 fixed refs %lu/%lu\n", added1, rel1 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "fm4 GetIids hr %#lx count %lu\n", hr, count );
    hstr = NULL;
    hr = vt->GetRuntimeClassName( obj, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Input.FocusManager" ),
        "fm4 RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );
    level = 0xdeadbeef;
    hr = vt->GetTrustLevel( obj, &level );
    ok( hr == S_OK && level == BaseTrust, "fm4 TL hr %#lx level %d\n", hr, level );

    vt = *(const struct test_singleton_vtbl * const *)obj2;
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj2, &IID_IUnknown, &face );
    ok( hr == S_OK && face == obj, "fm6 canonical maps to fm4 hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj2, &IID_IFocusManagerStatics4_t, &face );
    ok( hr == S_OK && face == obj, "fm6 statics4 maps to fm4 hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj2, &IID_IFocusManagerStatics6_t, &face );
    ok( hr == S_OK && face == obj2, "fm6 own statics6 hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj2, &IID_IFocusManagerStatics7_t, &face );
    ok( hr == S_OK && face == obj2, "fm6 own statics7 hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj2, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "fm6 tracker decline hr %#lx face %p\n", hr, face );
    added1 = vt->AddRef( obj2 ); rel1 = vt->Release( obj2 );
    ok( added1 == 2 && rel1 == 1, "fm6 fixed refs %lu/%lu\n", added1, rel1 );

    /* ---- RenderingEventArgs / CompositionTarget / CEOL statics ---- */
    obj = p_cobj( 2 );
    rvt = *(const struct test_render_args_vtbl * const *)obj;
    face = (void *)0xdeadbeef;
    hr = rvt->base.QueryInterface( obj, &IID_IRenderingEventArgs_t, &face );
    ok( hr == S_OK && face == obj, "rendering args QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = rvt->base.QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "rendering args tracker decline hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = rvt->base.QueryInterface( obj, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "rendering args unknown QI hr %#lx face %p\n", hr, face );
    added1 = rvt->base.AddRef( obj ); rel1 = rvt->base.Release( obj );
    ok( added1 == 2 && rel1 == 1, "rendering args fixed refs %lu/%lu\n", added1, rel1 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = rvt->base.GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "rendering args GetIids hr %#lx count %lu\n", hr, count );
    hr = rvt->get_RenderingTime( obj, &rt );
    ok( hr == S_OK && rt > 0, "rendering args RenderingTime hr %#lx val %lld\n", hr, (long long)rt );
    hstr = NULL;
    hr = rvt->base.GetRuntimeClassName( obj, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Hosting.ElementCompositionPreview" ),
        "rendering args legacy RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );

    obj = p_cobj( 3 );
    vt = *(const struct test_singleton_vtbl * const *)obj;
    {
        static const GUID *arms[4] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory,
        };
        ULONG i;
        for (i = 0; i < ARRAY_SIZE(arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, arms[i], &face );
            ok( hr == S_OK && face == obj, "comp target arm %lu hr %#lx face %p\n",
                (unsigned long)i, hr, face );
        }
    }
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &bogus_iid, &face );
    ok( hr == S_OK && face == obj, "comp target catch-all hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IMarshal, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "comp target marshal reject hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "comp target tracker reject hr %#lx face %p\n", hr, face );
    added1 = vt->AddRef( obj ); rel1 = vt->Release( obj );
    ok( added1 == 2 && rel1 == 1, "comp target fixed refs %lu/%lu\n", added1, rel1 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "comp target GetIids hr %#lx count %lu\n", hr, count );
    hstr = NULL;
    hr = vt->GetRuntimeClassName( obj, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Hosting.ElementCompositionPreview" ),
        "comp target RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );

    obj = p_cobj( 4 );
    vt = *(const struct test_singleton_vtbl * const *)obj;
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IUnknown, &face );
    ok( hr == S_OK && face == obj, "ceol statics canonical hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IContentExternalOutputLink_WinUI3_t, &face );
    ok( hr == S_OK && face == obj, "ceol statics catch-all hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IMarshal, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "ceol statics marshal reject hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( obj, &IID_IReferenceTrackerTarget_t, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "ceol statics tracker reject hr %#lx face %p\n", hr, face );
    added1 = vt->AddRef( obj ); rel1 = vt->Release( obj );
    ok( added1 == 2 && rel1 == 1, "ceol statics fixed refs %lu/%lu\n", added1, rel1 );
    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "ceol statics GetIids hr %#lx count %lu\n", hr, count );

    /* ---- CEOL dynamic instance lifecycle (flat link/target slots) ---- */
    obj = NULL;
    hr = p_ceol( &obj );
    ok( hr == S_OK && obj != NULL, "ceol create hr %#lx obj %p\n", hr, obj );
    if (SUCCEEDED(hr) && obj)
    {
        vt = *(const struct test_singleton_vtbl * const *)obj;
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( obj, &IID_IUnknown, &face );
        ok( hr == S_OK && face == obj, "ceol link canonical hr %#lx face %p obj %p\n", hr, face, obj );
        if (SUCCEEDED(hr)) vt->Release( face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( obj, &IID_IContentExternalOutputLink_WinUI3_t, &face );
        ok( hr == S_OK && face == obj, "ceol link iface hr %#lx face %p\n", hr, face );
        if (SUCCEEDED(hr)) vt->Release( face );
        target = NULL;
        hr = vt->QueryInterface( obj, &IID_IDCompositionTarget_t, &target );
        ok( hr == S_OK && target != NULL && target != obj && target != (void *)0xdeadbeef,
            "ceol target face hr %#lx target %p obj %p\n", hr, target, obj );
        if (SUCCEEDED(hr) && target)
        {
            const struct test_singleton_vtbl *tvt = *(const struct test_singleton_vtbl * const *)target;
            face = (void *)0xdeadbeef;
            hr = tvt->QueryInterface( target, &IID_IUnknown, &face );
            ok( hr == S_OK && face == obj, "ceol target canonical hr %#lx face %p obj %p\n", hr, face, obj );
            if (SUCCEEDED(hr)) vt->Release( face );
            added1 = vt->AddRef( obj );
            added2 = tvt->AddRef( target );
            rel1 = tvt->Release( target );
            rel2 = vt->Release( obj );
            ok( added1 == 3 && added2 == 4 && rel1 == 3 && rel2 == 2,
                "ceol shared refs %lu/%lu %lu/%lu\n", added1, added2, rel1, rel2 );
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, &bogus_iid, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "ceol unknown QI hr %#lx face %p\n", hr, face );
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( obj, &IID_IReferenceTracker_wine, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "ceol tracker decline hr %#lx face %p\n", hr, face );
        }
        if (target)
        {
            const struct test_singleton_vtbl *tvt = *(const struct test_singleton_vtbl * const *)target;
            rel1 = tvt->Release( target );
            ok( rel1 == 1, "ceol target release hr %lu\n", rel1 );
        }
        hr = vt->Release( obj );
        ok( hr == 0, "ceol final release hr %lu\n", hr );
    }

    /* ---- scb_factory_obj: flat core + copied act/compose/statics vtbls ---- */
    af = p_cobj( 5 );
    ok( af != NULL, "scb factory hook %p\n", (void *)af );
    if (af)
    {
        vt = *(const struct test_singleton_vtbl * const *)af;
        {
            static const GUID *arms[4] =
            {
                &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory,
            };
            ULONG i;
            for (i = 0; i < ARRAY_SIZE(arms); i++)
            {
                face = (void *)0xdeadbeef;
                hr = vt->QueryInterface( af, arms[i], &face );
                ok( hr == S_OK && face == af, "scb factory arm %lu hr %#lx face %p af %p\n",
                    (unsigned long)i, hr, face, (void *)af );
            }
        }
        comp = NULL;
        hr = vt->QueryInterface( af, &IID_ISolidColorBrushFactory_t, &comp );
        ok( hr == S_OK && comp != NULL && comp != (void *)0xdeadbeef && comp != (void *)af,
            "scb composable face hr %#lx comp %p af %p\n", hr, comp, (void *)af );
        if (SUCCEEDED(hr) && comp)
        {
            const struct test_singleton_vtbl *cv = *(const struct test_singleton_vtbl * const *)comp;
            face = (void *)0xdeadbeef;
            hr = cv->QueryInterface( comp, &IID_IUnknown, &face );
            ok( hr == S_OK && face == af, "scb comp->IUnknown hr %#lx face %p af %p\n",
                hr, face, (void *)af );
            if (SUCCEEDED(hr)) vt->Release( face );
            added1 = cv->AddRef( comp ); rel1 = cv->Release( comp );
            ok( added1 == 2 && rel1 == 1, "scb comp fixed refs %lu/%lu\n", added1, rel1 );
        }
        statics = NULL;
        hr = vt->QueryInterface( af, &IID_IThicknessHelperStatics_t, &statics );
        ok( hr == S_OK && statics != NULL && statics != (void *)0xdeadbeef && statics != (void *)af,
            "scb statics face hr %#lx statics %p af %p\n", hr, statics, (void *)af );
        if (SUCCEEDED(hr) && statics)
        {
            const struct test_singleton_vtbl *sv = *(const struct test_singleton_vtbl * const *)statics;
            face = (void *)0xdeadbeef;
            hr = sv->QueryInterface( statics, &IID_IActivationFactory, &face );
            ok( hr == S_OK && face == af, "scb statics->IActivationFactory hr %#lx face %p af %p\n",
                hr, face, (void *)af );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IMarshal, &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
            "scb IMarshal FTM arm hr %#lx face %p\n", hr, face );
        if (SUCCEEDED(hr) && face && face != (void *)0xdeadbeef)
            IUnknown_Release( (IUnknown *)face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTrackerTarget_t, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "scb tracker target reject hr %#lx face %p\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTracker_wine, &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
            "scb tracker arm hr %#lx face %p\n", hr, face );
        if (SUCCEEDED(hr) && face && face != (void *)0xdeadbeef)
            IUnknown_Release( (IUnknown *)face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &bogus_iid, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "scb unknown QI hr %#lx face %p\n", hr, face );
        hr = vt->QueryInterface( af, &IID_IUnknown, NULL );
        ok( hr == E_POINTER, "scb null-out QI hr %#lx\n", hr );
        added1 = vt->AddRef( af ); rel1 = vt->Release( af );
        ok( added1 == 2 && rel1 == 1, "scb factory fixed refs %lu/%lu\n", added1, rel1 );
        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = vt->GetIids( af, &count, &iids );
        ok( hr == S_OK && count == 0 && iids == NULL, "scb GetIids hr %#lx count %lu\n", hr, count );
        hstr = NULL;
        hr = vt->GetRuntimeClassName( af, &hstr );
        raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
        ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Media.SolidColorBrush" ),
            "scb RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
        if (hstr) WindowsDeleteString( hstr );
        level = 0xdeadbeef;
        hr = vt->GetTrustLevel( af, &level );
        ok( hr == S_OK && level == BaseTrust, "scb TL hr %#lx level %d\n", hr, level );
    }

    /* ---- per-class statics face selection (pointer + factory_flags arms) ---- */
    hr = WindowsCreateString( L"Windows.UI.Xaml.Controls.Primitives.ButtonBase",
                              wcslen( L"Windows.UI.Xaml.Controls.Primitives.ButtonBase" ), &hcls );
    ok( hr == S_OK, "create ButtonBase string hr %#lx\n", hr );
    af = NULL;
    hr = RoGetActivationFactory( hcls, &IID_IActivationFactory, (void **)&af );
    WindowsDeleteString( hcls );
    ok( hr == S_OK && af != NULL, "ButtonBase factory hr %#lx af %p\n", hr, (void *)af );
    if (SUCCEEDED(hr) && af)
    {
        vt = *(const struct test_singleton_vtbl * const *)af;
        statics = NULL;
        hr = vt->QueryInterface( af, &IID_IButtonBaseStatics_t, &statics );
        ok( hr == S_OK && statics != NULL && statics != (void *)0xdeadbeef && statics != (void *)af,
            "ButtonBase statics selection hr %#lx statics %p af %p\n", hr, statics, (void *)af );
        if (SUCCEEDED(hr) && statics)
        {
            const struct test_singleton_vtbl *sv = *(const struct test_singleton_vtbl * const *)statics;
            face = (void *)0xdeadbeef;
            hr = sv->QueryInterface( statics, &IID_IUnknown, &face );
            ok( hr == S_OK && face == af, "ButtonBase statics roundtrip hr %#lx face %p af %p\n",
                hr, face, (void *)af );
            if (SUCCEEDED(hr)) vt->Release( face );
            face = (void *)0xdeadbeef;
            hr = sv->QueryInterface( statics, &IID_IButtonBaseStatics_Alt_t, &face );
            ok( hr == S_OK && face == statics, "ButtonBase alt statics alias hr %#lx face %p\n", hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
            face = (void *)0xdeadbeef;
            hr = sv->QueryInterface( statics, &IID_IReferenceTrackerTarget_t, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "ButtonBase statics tracker reject hr %#lx face %p\n", hr, face );
        }
    }

    hr = WindowsCreateString( L"Windows.UI.Xaml.Input.FocusManager",
                              wcslen( L"Windows.UI.Xaml.Input.FocusManager" ), &hcls );
    ok( hr == S_OK, "create FocusManager string hr %#lx\n", hr );
    af = NULL;
    hr = RoGetActivationFactory( hcls, &IID_IActivationFactory, (void **)&af );
    WindowsDeleteString( hcls );
    ok( hr == S_OK && af != NULL, "FocusManager factory hr %#lx af %p\n", hr, (void *)af );
    if (SUCCEEDED(hr) && af)
    {
        vt = *(const struct test_singleton_vtbl * const *)af;
        face = NULL;
        hr = vt->QueryInterface( af, &IID_IFocusManagerStatics4_t, &face );
        ok( hr == S_OK && face == p_cobj( 0 ), "FocusManager statics4 selection hr %#lx face %p fm4 %p\n",
            hr, face, p_cobj( 0 ) );
        face = NULL;
        hr = vt->QueryInterface( af, &IID_IFocusManagerStatics6_t, &face );
        ok( hr == S_OK && face == p_cobj( 1 ), "FocusManager statics6 selection hr %#lx face %p fm6 %p\n",
            hr, face, p_cobj( 1 ) );
        face = NULL;
        hr = vt->QueryInterface( af, &IID_IFocusManagerStatics7_t, &face );
        ok( hr == S_OK && face == p_cobj( 1 ), "FocusManager statics7 selection hr %#lx face %p fm6 %p\n",
            hr, face, p_cobj( 1 ) );
        statics = NULL;
        hr = vt->QueryInterface( af, &IID_IFocusManagerStatics_t, &statics );
        ok( hr == S_OK && statics != NULL && statics != (void *)0xdeadbeef && statics != (void *)af,
            "FocusManager base statics selection hr %#lx statics %p\n", hr, statics );
        if (SUCCEEDED(hr) && statics)
        {
            const struct test_singleton_vtbl *sv = *(const struct test_singleton_vtbl * const *)statics;
            face = (void *)0xdeadbeef;
            hr = sv->QueryInterface( statics, &IID_IUnknown, &face );
            ok( hr == S_OK && face == af, "FocusManager statics roundtrip hr %#lx face %p\n", hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
    }

    hr = WindowsCreateString( L"Windows.UI.Xaml.Controls.Primitives.FlyoutBase",
                              wcslen( L"Windows.UI.Xaml.Controls.Primitives.FlyoutBase" ), &hcls );
    ok( hr == S_OK, "create FlyoutBase string hr %#lx\n", hr );
    af = NULL;
    hr = RoGetActivationFactory( hcls, &IID_IActivationFactory, (void **)&af );
    WindowsDeleteString( hcls );
    ok( hr == S_OK && af != NULL, "FlyoutBase factory hr %#lx af %p\n", hr, (void *)af );
    if (SUCCEEDED(hr) && af)
    {
        vt = *(const struct test_singleton_vtbl * const *)af;
        face = NULL;
        hr = vt->QueryInterface( af, &IID_IButtonFactory_t, &face );
        ok( hr == S_OK && face == p_obj( 9 ), "FlyoutBase IButtonFactory selection hr %#lx face %p obj %p\n",
            hr, face, p_obj( 9 ) );
    }
}

static void test_WinrtCoreStaticFactoryTable(void)
{
    static const GUID IID_IThicknessHelperStatics_t =
        { 0xc0991a7c, 0x070c, 0x4da6, { 0x87, 0x84, 0x01, 0xca, 0x80, 0x0e, 0xb7, 0x3a } };
    static const GUID IID_IThicknessHelperStatics_WinUI_t =
        { 0x0e3b81ce, 0xd278, 0x577f, { 0x98, 0xea, 0x1b, 0x60, 0x10, 0xf8, 0x6d, 0x7f } };
    static const GUID IID_IStoryboardStatics_t =
        { 0xd82f07d8, 0x73d5, 0x4379, { 0xbd, 0x48, 0x7e, 0x05, 0x18, 0x4a, 0x8b, 0xad } };
    static const GUID IID_IFrameworkElementAutomationPeerFactory_t =
        { 0x0db9b8bc, 0xb812, 0x48e3, { 0xaf, 0x1f, 0xdb, 0xc5, 0x76, 0x00, 0xc3, 0x25 } };
    static const GUID IID_IAutomationPeerStatics_t =
        { 0x562f7fb0, 0xa331, 0x4a9c, { 0x9d, 0xec, 0xbf, 0xb7, 0x58, 0x6f, 0xff, 0xff } };
    static const GUID IID_IAccessKeyManagerStatics_t =
        { 0x4ca0efe6, 0xd9c8, 0x4ebc, { 0xb4, 0xc7, 0x30, 0xd1, 0x83, 0x8a, 0x81, 0xf1 } };
    static const GUID IID_IDataTemplateFactory_WinUI_t =
        { 0xd8e8249d, 0x305b, 0x5ca5, { 0xac, 0xf8, 0x3e, 0x1b, 0xef, 0xfd, 0x02, 0x19 } };
    static const GUID IID_IDataTemplateStatics_t =
        { 0x8af77d73, 0xaa01, 0x471e, { 0xbe, 0xdd, 0x8b, 0xad, 0x86, 0x21, 0x9b, 0x77 } };
    static const GUID IID_IVisualStateManagerStatics_t =
        { 0x01d0e9e0, 0xd713, 0x414e, { 0xa7, 0x4e, 0xe6, 0x3e, 0xc7, 0xac, 0x8c, 0x3d } };
    static const GUID IID_IVisualStateManagerFactory_t =
        { 0x85e598fd, 0xa575, 0x47b6, { 0x9e, 0x30, 0x38, 0x3c, 0xd0, 0x85, 0x85, 0xf2 } };
    static const GUID IID_IVisualTreeHelperStatics2_t =
        { 0x07bcd176, 0x869f, 0x44a7, { 0x87, 0x97, 0x21, 0x03, 0xa4, 0xc3, 0xe4, 0x7a } };
    static const GUID IID_IMatrixHelperStatics_WinUI_t =
        { 0x5762cf6b, 0x4fb0, 0x532f, { 0x83, 0x68, 0xde, 0x96, 0x00, 0x42, 0x70, 0x1f } };
    static const GUID IID_IToolTipFactory_t =
        { 0x89839403, 0xb538, 0x49e3, { 0xa4, 0x30, 0x3a, 0xc0, 0x37, 0xdc, 0x6f, 0xe0 } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID bogus_iid =
        { 0x2b6d8f41, 0x9c57, 0x4a12, { 0x93, 0x6e, 0x11, 0xc8, 0x4d, 0x70, 0x5a, 0x28 } };
    struct test_factory_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    const struct test_factory_vtbl *vt = NULL, *sv = NULL, *cv = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    UINT32 (WINAPI *p_count)( void ) = NULL;
    IActivationFactory * (WINAPI *p_entry)( UINT32 ) = NULL;
    const WCHAR * (WINAPI *p_name)( UINT32 ) = NULL;
    typedef HRESULT (WINAPI *pDllGetActivationFactory)( HSTRING, IActivationFactory ** );
    pDllGetActivationFactory pGetFactory;
    IActivationFactory *entries[32], *af;
    const WCHAR *names[32];
    void *comp, *statics, *vth2, *back;
    HSTRING hcls = NULL, hstr = NULL;
    const WCHAR *raw;
    ULONG added, released, cnt;
    IID *iids;
    TrustLevel level;
    UINT32 count, hashes[32], i, j;
    void *face, *unk;
    BOOL collision = FALSE;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_count = (void *)GetProcAddress( hmod, "uwp_test_static_factory_count" );
    p_entry = (void *)GetProcAddress( hmod, "uwp_test_static_factory_entry" );
    p_name = (void *)GetProcAddress( hmod, "uwp_test_static_factory_name" );
    pGetFactory = (void *)GetProcAddress( hmod, "DllGetActivationFactory" );
    ok( !!p_count && !!p_entry && !!p_name && !!pGetFactory,
        "static factory test hooks/pGetFactory %p/%p/%p/%p\n",
        (void *)p_count, (void *)p_entry, (void *)p_name, (void *)pGetFactory );
    if (!p_count || !p_entry || !p_name || !pGetFactory) return;

    count = p_count();
    ok( count == 30, "static factory table count %u\n", count );
    if (count != 30) return;
    for (i = 0; i < count; i++)
    {
        entries[i] = p_entry( i );
        names[i] = p_name( i );
        ok( entries[i] != NULL && names[i] != NULL && names[i][0],
            "static table[%u] ptr %p name %p\n", i, (void *)entries[i], (void *)names[i] );
        if (!entries[i] || !names[i]) return;
    }

    /* Table order/alias groups preserved. */
    ok( entries[0] == entries[1], "ThicknessHelper Windows/MS alias %p/%p\n",
        (void *)entries[0], (void *)entries[1] );
    ok( entries[2] == entries[3], "MatrixHelper Windows/MS alias %p/%p\n",
        (void *)entries[2], (void *)entries[3] );
    ok( entries[4] == entries[5], "AutomationPeer Windows/MS alias %p/%p\n",
        (void *)entries[4], (void *)entries[5] );
    ok( entries[6] == entries[7], "FEAP Windows/MS alias %p/%p\n",
        (void *)entries[6], (void *)entries[7] );
    ok( entries[8] == entries[9], "SolidColorBrush Windows/MS alias %p/%p\n",
        (void *)entries[8], (void *)entries[9] );
    ok( entries[10] == entries[11] && entries[10] == entries[12] &&
        entries[10] == entries[13], "XAML binding helper/reader aliases %p/%p/%p/%p\n",
        (void *)entries[10], (void *)entries[11], (void *)entries[12], (void *)entries[13] );
    ok( entries[14] == entries[15], "VSM Windows/MS alias %p/%p\n",
        (void *)entries[14], (void *)entries[15] );
    ok( entries[16] != NULL && entries[17] != NULL && entries[18] != NULL &&
        entries[16] != entries[17] && entries[16] != entries[18] && entries[17] != entries[18],
        "xoc/mica/pdoc distinct %p/%p/%p\n",
        (void *)entries[16], (void *)entries[17], (void *)entries[18] );
    ok( entries[19] == entries[20], "VTH Windows/MS alias %p/%p\n",
        (void *)entries[19], (void *)entries[20] );
    ok( entries[21] == entries[22] && entries[21] == entries[23],
        "AutomationProperties/ToolTipService aliases %p/%p/%p\n",
        (void *)entries[21], (void *)entries[22], (void *)entries[23] );
    ok( entries[24] != entries[25], "Storyboard Windows/MS distinct %p/%p\n",
        (void *)entries[24], (void *)entries[25] );
    ok( entries[26] == entries[27], "AKM Windows/MS alias %p/%p\n",
        (void *)entries[26], (void *)entries[27] );
    ok( entries[28] == entries[29], "DataTemplate Windows/MS alias %p/%p\n",
        (void *)entries[28], (void *)entries[29] );
    ok( !wcscmp( names[14], L"Windows.UI.Xaml.VisualStateManager" ) &&
        !wcscmp( names[24], L"Windows.UI.Xaml.Media.Animation.Storyboard" ) &&
        !wcscmp( names[25], L"Microsoft.UI.Xaml.Media.Animation.Storyboard" ),
        "static table order names preserved\n" );

    /* FNV bucket collision exists; linear-probe lookup still resolves it. */
    for (i = 0; i < count; i++)
    {
        UINT32 h = 2166136261u;
        const WCHAR *p = names[i];
        for (; *p; p++) { h ^= (UINT32)*p; h *= 16777619u; }
        hashes[i] = h & 31;
    }
    for (i = 0; i < count && !collision; i++)
        for (j = i + 1; j < count; j++)
            if (hashes[i] == hashes[j] && wcscmp( names[i], names[j] ))
            { collision = TRUE; break; }
    ok( collision, "expected FNV bucket collision among static table names\n" );

    /* Every table alias resolves to its exact entry pointer through
     * DllGetActivationFactory's hash lookup; fixed refs and empty GetIids
     * hold on every migrated factory object. */
    for (i = 0; i < count; i++)
    {
        af = NULL;
        hr = WindowsCreateString( names[i], wcslen(names[i]), &hcls );
        ok( hr == S_OK, "table[%u] create string hr %#lx\n", i, hr );
        hr = pGetFactory( hcls, &af );
        WindowsDeleteString( hcls );
        ok( hr == S_OK && af == entries[i], "table[%u] lookup hr %#lx af %p entry %p\n",
            i, hr, (void *)af, (void *)entries[i] );
        if (SUCCEEDED( hr ) && af)
        {
            vt = *(const struct test_factory_vtbl * const *)af;
            added = vt->AddRef( af );
            released = vt->Release( af );
            ok( added == 2 && released == 1, "table[%u] fixed refs AddRef %lu Release %lu\n",
                i, added, released );
            added = vt->AddRef( af );
            released = vt->Release( af );
            ok( added == 2 && released == 1, "table[%u] repeated fixed refs %lu/%lu\n",
                i, added, released );
            cnt = 0xdeadbeef; iids = (IID *)0xdeadbeef;
            hr = vt->GetIids( af, &cnt, &iids );
            ok( hr == S_OK && cnt == 0 && iids == NULL,
                "table[%u] GetIids hr %#lx cnt %lu iids %p\n", i, hr, cnt, (void *)iids );
        }
    }

    /* Unknown class returns E_NOINTERFACE with NULL factory. */
    af = (IActivationFactory *)0xdeadbeef;
    hr = WindowsCreateString( L"Bogus.Namespace.UnknownClass",
                              wcslen( L"Bogus.Namespace.UnknownClass" ), &hcls );
    ok( hr == S_OK, "unknown create string hr %#lx\n", hr );
    hr = pGetFactory( hcls, &af );
    WindowsDeleteString( hcls );
    ok( hr == E_NOINTERFACE && af == NULL, "unknown class DllGet hr %#lx af %p\n", hr, (void *)af );

    /* ThicknessHelper: canonical face, statics alias, tracker decline, fixed
     * refs, empty GetIids/RCN, tracker arm through the uwp_cf_QI fallback. */
    af = entries[0];
    vt = *(const struct test_factory_vtbl * const *)af;
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IUnknown, &face );
    ok( hr == S_OK && face == af, "ThicknessHelper IUnknown QI hr %#lx face %p af %p\n",
        hr, face, (void *)af );
    if (SUCCEEDED( hr ) && face != NULL ) vt->Release( face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IInspectable, &face );
    ok( hr == S_OK && face == af, "ThicknessHelper IInspectable QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IAgileObject, &face );
    ok( hr == S_OK && face == af, "ThicknessHelper IAgileObject QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IActivationFactory, &face );
    ok( hr == S_OK && face == af, "ThicknessHelper IActivationFactory QI hr %#lx face %p\n", hr, face );

    face = NULL;
    hr = vt->QueryInterface( af, &IID_IThicknessHelperStatics_t, &face );
    ok( hr == S_OK && face && face != (void *)0xdeadbeef && face != af,
        "ThicknessHelper statics QI hr %#lx face %p af %p\n", hr, face, (void *)af );
    if (SUCCEEDED( hr ) && face)
    {
        sv = *(const struct test_factory_vtbl * const *)face;
        back = (IActivationFactory *)0xdeadbeef;
        hr = sv->QueryInterface( face, &IID_IActivationFactory, &back );
        ok( hr == S_OK && back == af, "ThicknessHelper statics->IActivationFactory hr %#lx back %p af %p\n",
            hr, (void *)back, (void *)af );
        if (SUCCEEDED( hr ) && back) sv->Release( back );
        sv->Release( face );
    }
    face = NULL;
    hr = vt->QueryInterface( af, &IID_IThicknessHelperStatics_WinUI_t, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
        "ThicknessHelper WinUI statics QI hr %#lx face %p\n", hr, face );
    if (SUCCEEDED( hr ) && face) vt->Release( face );

    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IReferenceTrackerTarget_t, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "ThicknessHelper tracker target QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "ThicknessHelper unknown QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IReferenceTracker_wine, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
        "ThicknessHelper tracker arm hr %#lx face %p\n", hr, face );
    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
        IUnknown_Release( (IUnknown *)face );
    hr = vt->QueryInterface( af, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "ThicknessHelper null-out QI hr %#lx\n", hr );

    hstr = NULL;
    hr = vt->GetRuntimeClassName( af, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.ThicknessHelper" ),
        "ThicknessHelper RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );
    level = 0xdeadbeef;
    hr = vt->GetTrustLevel( af, &level );
    ok( hr == S_OK && level == BaseTrust, "ThicknessHelper TL hr %#lx level %d\n", hr, level );

    /* Storyboard Windows/MS objects are distinct; IStoryboardStatics points
     * at each object's own statics face and roundtrips to its factory. */
    face = NULL;
    hr = vt->QueryInterface( entries[24], &IID_IStoryboardStatics_t, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef && face != (void *)entries[24],
        "Storyboard Windows statics QI hr %#lx face %p\n", hr, face );
    statics = face;
    if (SUCCEEDED( hr ) && statics)
    {
        sv = *(const struct test_factory_vtbl * const *)statics;
        back = (IActivationFactory *)0xdeadbeef;
        hr = sv->QueryInterface( statics, &IID_IActivationFactory, &back );
        ok( hr == S_OK && back == entries[24], "Storyboard statics->IActivationFactory hr %#lx back %p\n",
            hr, (void *)back );
        if (SUCCEEDED( hr ) && back) sv->Release( back );
        sv->Release( statics );
    }
    face = NULL;
    {
        const struct test_factory_vtbl *mvt = *(const struct test_factory_vtbl * const *)entries[25];
        hr = mvt->QueryInterface( entries[25], &IID_IStoryboardStatics_t, &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef &&
            face == statics,
            "Storyboard WinUI3 statics QI hr %#lx face %p statics %p\n",
            hr, face, statics );
        if (SUCCEEDED( hr ) && face)
        {
            sv = *(const struct test_factory_vtbl * const *)face;
            back = (IActivationFactory *)0xdeadbeef;
            hr = sv->QueryInterface( face, &IID_IActivationFactory, &back );
            ok( hr == S_OK && back == entries[24],
                "Storyboard WinUI3 statics->IActivationFactory hr %#lx back %p\n", hr, (void *)back );
            if (SUCCEEDED( hr ) && back) sv->Release( back );
            sv->Release( face );
        }
        hstr = NULL;
        hr = mvt->GetRuntimeClassName( entries[25], &hstr );
        raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
        ok( hr == S_OK && raw && !wcscmp( raw, L"Microsoft.UI.Xaml.Media.Animation.Storyboard" ),
            "Storyboard WinUI3 RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
        if (hstr) WindowsDeleteString( hstr );
        face = NULL;
        hr = mvt->QueryInterface( entries[25], &IID_IToolTipFactory_t, &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef &&
            face != (void *)entries[25], "Storyboard composable QI hr %#lx face %p\n", hr, face );
        if (SUCCEEDED( hr ) && face)
        {
            cv = *(const struct test_factory_vtbl * const *)face;
            unk = (void *)0xdeadbeef;
            hr = cv->QueryInterface( face, &IID_IUnknown, &unk );
            ok( hr == S_OK && unk == entries[25],
                "Storyboard composable->IUnknown hr %#lx unk %p af %p\n", hr, unk, (void *)entries[25] );
            if (SUCCEEDED( hr ) && unk) cv->Release( unk );
            cv->Release( face );
        }
    }

    /* FrameworkElementAutomationPeer: composable/statics faces are distinct
     * and both QI(IUnknown) back to the activation identity. */
    af = entries[6];
    vt = *(const struct test_factory_vtbl * const *)af;
    comp = NULL;
    hr = vt->QueryInterface( af, &IID_IFrameworkElementAutomationPeerFactory_t, &comp );
    ok( hr == S_OK && comp != NULL && comp != (void *)0xdeadbeef && comp != (void *)af,
        "FEAP composable QI hr %#lx comp %p\n", hr, (void *)comp );
    if (SUCCEEDED( hr ) && comp)
    {
        cv = *(const struct test_factory_vtbl * const *)comp;
        unk = (void *)0xdeadbeef;
        hr = cv->QueryInterface( comp, &IID_IUnknown, &unk );
        ok( hr == S_OK && unk == af, "FEAP composable->IUnknown hr %#lx unk %p\n", hr, unk );
        if (SUCCEEDED( hr ) && unk) cv->Release( unk );
    }
    statics = NULL;
    hr = vt->QueryInterface( af, &IID_IAutomationPeerStatics_t, &statics );
    ok( hr == S_OK && statics != NULL && statics != (void *)0xdeadbeef &&
        statics != (void *)af && statics != comp,
        "FEAP statics QI hr %#lx statics %p\n", hr, (void *)statics );
    if (SUCCEEDED( hr ) && statics)
    {
        sv = *(const struct test_factory_vtbl * const *)statics;
        back = (IActivationFactory *)0xdeadbeef;
        hr = sv->QueryInterface( statics, &IID_IUnknown, &back );
        ok( hr == S_OK && back == af, "FEAP statics->IUnknown hr %#lx back %p\n", hr, (void *)back );
        if (SUCCEEDED( hr ) && back) sv->Release( back );
    }
    if (comp) cv->Release( comp );
    if (statics) sv->Release( statics );

    /* AutomationPeer statics, AccessKeyManager statics, DataTemplate faces. */
    af = entries[4];
    vt = *(const struct test_factory_vtbl * const *)af;
    face = NULL;
    hr = vt->QueryInterface( af, &IID_IAutomationPeerStatics_t, &face );
    ok( hr == S_OK && face != NULL && face != (void *)af,
        "AutomationPeer statics QI hr %#lx face %p\n", hr, face );
    if (SUCCEEDED( hr ) && face)
    {
        sv = *(const struct test_factory_vtbl * const *)face;
        back = (IActivationFactory *)0xdeadbeef;
        hr = sv->QueryInterface( face, &IID_IUnknown, &back );
        ok( hr == S_OK && back == af, "AutomationPeer statics->IUnknown hr %#lx back %p\n", hr, (void *)back );
        if (SUCCEEDED( hr ) && back) sv->Release( back );
        sv->Release( face );
    }
    af = entries[26];
    vt = *(const struct test_factory_vtbl * const *)af;
    face = NULL;
    hr = vt->QueryInterface( af, &IID_IAccessKeyManagerStatics_t, &face );
    ok( hr == S_OK && face != NULL && face != (void *)af,
        "AKM statics QI hr %#lx face %p\n", hr, face );
    if (SUCCEEDED( hr ) && face)
    {
        sv = *(const struct test_factory_vtbl * const *)face;
        back = (IActivationFactory *)0xdeadbeef;
        hr = sv->QueryInterface( face, &IID_IUnknown, &back );
        ok( hr == S_OK && back == af, "AKM statics->IUnknown hr %#lx back %p\n", hr, (void *)back );
        if (SUCCEEDED( hr ) && back) sv->Release( back );
        sv->Release( face );
    }
    af = entries[28];
    vt = *(const struct test_factory_vtbl * const *)af;
    comp = NULL;
    hr = vt->QueryInterface( af, &IID_IDataTemplateFactory_WinUI_t, &comp );
    ok( hr == S_OK && comp != NULL && comp != (void *)0xdeadbeef && comp != (void *)af,
        "DataTemplate composable QI hr %#lx comp %p\n", hr, (void *)comp );
    statics = NULL;
    hr = vt->QueryInterface( af, &IID_IDataTemplateStatics_t, &statics );
    ok( hr == S_OK && statics != NULL && statics != (void *)0xdeadbeef &&
        statics != (void *)af, "DataTemplate statics QI hr %#lx statics %p\n", hr, (void *)statics );
    if (statics)
    {
        sv = *(const struct test_factory_vtbl * const *)statics;
        back = (IActivationFactory *)0xdeadbeef;
        hr = sv->QueryInterface( statics, &IID_IUnknown, &back );
        ok( hr == S_OK && back == af, "DataTemplate statics->IUnknown hr %#lx back %p\n", hr, (void *)back );
        if (SUCCEEDED( hr ) && back) sv->Release( back );
        sv->Release( statics );
    }
    if (comp)
    {
        cv = *(const struct test_factory_vtbl * const *)comp;
        unk = (void *)0xdeadbeef;
        hr = cv->QueryInterface( comp, &IID_IUnknown, &unk );
        ok( hr == S_OK && unk == af, "DataTemplate composable->IUnknown hr %#lx unk %p\n", hr, unk );
        if (SUCCEEDED( hr ) && unk) cv->Release( unk );
        cv->Release( comp );
    }

    /* VisualStateManager: statics and composable faces. */
    af = entries[14];
    vt = *(const struct test_factory_vtbl * const *)af;
    statics = NULL;
    hr = vt->QueryInterface( af, &IID_IVisualStateManagerStatics_t, &statics );
    ok( hr == S_OK && statics != NULL && statics != (void *)0xdeadbeef &&
        statics != (void *)af, "VSM statics QI hr %#lx statics %p\n", hr, (void *)statics );
    comp = NULL;
    hr = vt->QueryInterface( af, &IID_IVisualStateManagerFactory_t, &comp );
    ok( hr == S_OK && comp != NULL && comp != (void *)0xdeadbeef &&
        comp != (void *)af && comp != statics, "VSM composable QI hr %#lx comp %p\n", hr, (void *)comp );
    if (statics)
    {
        sv = *(const struct test_factory_vtbl * const *)statics;
        back = (IActivationFactory *)0xdeadbeef;
        hr = sv->QueryInterface( statics, &IID_IUnknown, &back );
        ok( hr == S_OK && back == af, "VSM statics->IUnknown hr %#lx back %p\n", hr, (void *)back );
        if (SUCCEEDED( hr ) && back) sv->Release( back );
        sv->Release( statics );
    }
    if (comp)
    {
        cv = *(const struct test_factory_vtbl * const *)comp;
        unk = (void *)0xdeadbeef;
        hr = cv->QueryInterface( comp, &IID_IUnknown, &unk );
        ok( hr == S_OK && unk == af, "VSM composable->IUnknown hr %#lx unk %p\n", hr, unk );
        if (SUCCEEDED( hr ) && unk) cv->Release( unk );
        cv->Release( comp );
    }

    /* AutomationProperties / ToolTipService shared singleton. */
    af = entries[21];
    vt = *(const struct test_factory_vtbl * const *)af;
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IUnknown, &face );
    ok( hr == S_OK && face == af, "AutoProps IUnknown QI hr %#lx face %p\n", hr, face );
    face = NULL;
    hr = vt->QueryInterface( af, &IID_IToolTipFactory_t, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef &&
        face != (void *)af, "AutoProps composable QI hr %#lx face %p\n", hr, face );
    if (SUCCEEDED( hr ) && face)
    {
        cv = *(const struct test_factory_vtbl * const *)face;
        unk = (void *)0xdeadbeef;
        hr = cv->QueryInterface( face, &IID_IUnknown, &unk );
        ok( hr == S_OK && unk == af, "AutoProps composable->IUnknown hr %#lx unk %p\n", hr, unk );
        if (SUCCEEDED( hr ) && unk) cv->Release( unk );
        cv->Release( face );
    }
    hstr = NULL;
    hr = vt->GetRuntimeClassName( af, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Automation.AutomationProperties" ),
        "AutoProps RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );

    /* VisualTreeHelper: historical catch-all vth_QI semantics are preserved
     * (canonical arms echo the statics face, statics2 resolves to the
     * popup helper object, tracker/Marshal are declined). */
    af = entries[19];
    vt = *(const struct test_factory_vtbl * const *)af;
    statics = NULL;
    hr = vt->QueryInterface( af, &IID_IUnknown, &statics );
    ok( hr == S_OK && statics != NULL && statics != (void *)0xdeadbeef && statics != (void *)af,
        "VTH catch-all IUnknown QI hr %#lx statics %p af %p\n", hr, (void *)statics, (void *)af );
    if (statics)
    {
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IInspectable, &face );
        ok( hr == S_OK && face == statics, "VTH IInspectable catch-all hr %#lx face %p\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IAgileObject, &face );
        ok( hr == S_OK && face == statics, "VTH IAgileObject catch-all hr %#lx face %p\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IActivationFactory, &face );
        ok( hr == S_OK && face == statics, "VTH IActivationFactory arm hr %#lx face %p\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &bogus_iid, &face );
        ok( hr == S_OK && face == statics, "VTH unknown catch-all hr %#lx face %p\n", hr, face );
    }
    vth2 = NULL;
    hr = vt->QueryInterface( af, &IID_IVisualTreeHelperStatics2_t, &vth2 );
    ok( hr == S_OK && vth2 != NULL && vth2 != (void *)0xdeadbeef && vth2 != statics,
        "VTH statics2 QI hr %#lx vth2 %p\n", hr, (void *)vth2 );
    if (SUCCEEDED( hr ) && vth2)
    {
        sv = *(const struct test_factory_vtbl * const *)vth2;
        added = sv->AddRef( vth2 );
        released = sv->Release( vth2 );
        ok( added == 2 && released == 1, "VTH statics2 fixed refs %lu/%lu\n", added, released );
        if (statics) vt->Release( statics );
    }
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "VTH tracker wine QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IReferenceTrackerTarget_t, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "VTH tracker target QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IMarshal, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "VTH marshal QI hr %#lx face %p\n", hr, face );
    hstr = NULL;
    hr = vt->GetRuntimeClassName( af, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Media.VisualTreeHelper" ),
        "VTH RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );

    /* MatrixHelper: flat fixed singleton, no tracker helper, single face. */
    af = entries[2];
    vt = *(const struct test_factory_vtbl * const *)af;
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IUnknown, &face );
    ok( hr == S_OK && face == af, "MatrixHelper IUnknown QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IMatrixHelperStatics_WinUI_t, &face );
    ok( hr == S_OK && face == af, "MatrixHelper statics QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IAgileObject, &face );
    ok( hr == S_OK && face == af, "MatrixHelper IAgileObject QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IReferenceTracker_wine, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "MatrixHelper tracker QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "MatrixHelper unknown QI hr %#lx face %p\n", hr, face );
    hstr = NULL;
    hr = vt->GetRuntimeClassName( af, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Microsoft.UI.Xaml.Media.MatrixHelper" ),
        "MatrixHelper RCN hr %#lx raw %s\n", hr, wine_dbgstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );
    level = 0xdeadbeef;
    hr = vt->GetTrustLevel( af, &level );
    ok( hr == S_OK && level == BaseTrust, "MatrixHelper TL hr %#lx level %d\n", hr, level );

    /* Cross-class statics arm and IMarshal FTM fallback still served by the
     * uwp_cf_QI fallback path. */
    af = entries[0];
    vt = *(const struct test_factory_vtbl * const *)af;
    face = NULL;
    hr = vt->QueryInterface( af, &IID_IStoryboardStatics_t, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef && face != (void *)af,
        "cross-class statics arm QI hr %#lx face %p\n", hr, face );
    if (SUCCEEDED( hr ) && face) vt->Release( face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( af, &IID_IMarshal, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
        "factory IMarshal FTM arm hr %#lx face %p\n", hr, face );
    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
        IUnknown_Release( (IUnknown *)face );

    /* ---- Phase A4d: Frame/Page/Application singleton factories and the
     * UIElement-statics / SolidColorBrush-factory stub objects ---- */
    {
        static const GUID IID_IFrameFactory_UWP =
            { 0x02ee93d4, 0x448e, 0x469e, { 0x97, 0x99, 0x0a, 0x8a, 0x1f, 0x70, 0xf1, 0x71 } };
        static const GUID IID_IPageFactory_UWP =
            { 0xdfa149ac, 0x1849, 0x445e, { 0x93, 0x7c, 0x40, 0xa9, 0x59, 0x0c, 0xc0, 0x76 } };
        static const GUID IID_IPageFactory_WinUI =
            { 0xff4357d5, 0xddcd, 0x5129, { 0x9d, 0x0f, 0xd8, 0xae, 0xd2, 0xad, 0xc1, 0xa9 } };
        static const GUID IID_IGridStatics =
            { 0xef9cf81d, 0xa431, 0x50f4, { 0xab, 0xf5, 0x30, 0x23, 0xfe, 0x44, 0x77, 0x04 } };
        static const GUID IID_IUIElementStatics_WinUI3 =
            { 0xd2921d87, 0x3584, 0x5e22, { 0x8a, 0x3a, 0xc2, 0xc7, 0x8d, 0xab, 0x4f, 0x6e } };
        static const GUID IID_ISolidColorBrushFactory_WinUI3 =
            { 0x7b559384, 0x4daa, 0x54f4, { 0x91, 0xef, 0x33, 0xa2, 0x3f, 0xd8, 0x16, 0xca } };
        static const GUID IID_IReferenceTrackerTarget =
            { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
        static const GUID IID_IWeakReferenceSource =
            { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
        static const GUID IID_Windows_UI_Xaml_Application =
            { 0x06499997, 0xf7b4, 0x45fe, { 0xb7, 0x63, 0x75, 0x77, 0xd1, 0xd3, 0xcb, 0x4a } };
        static const GUID IID_IApplicationStatics =
            { 0x06499997, 0xf7b4, 0x45fe, { 0xb7, 0x63, 0x75, 0x77, 0xd1, 0xd3, 0xcb, 0x4a } };
        static const GUID IID_IApplicationStatics_WinUI =
            { 0x4e0d09f5, 0x4358, 0x512c, { 0xa9, 0x87, 0x50, 0x3b, 0x52, 0x84, 0x8e, 0x95 } };
        static const GUID IID_IApplicationFactory_WinUI =
            { 0x93bbe361, 0xbe5a, 0x4ee3, { 0xb4, 0xa3, 0x95, 0x11, 0x8d, 0xc9, 0x7a, 0x89 } };
        static const GUID IID_IApplicationFactory_WinUI3 =
            { 0x9fd96657, 0x5294, 0x5a65, { 0xa1, 0xdb, 0x4f, 0xea, 0x14, 0x35, 0x97, 0xda } };
        static const GUID IID_IApplication_WinUI =
            { 0x74b861a1, 0x7487, 0x46a9, { 0x9a, 0x6e, 0xc7, 0x8b, 0x51, 0x27, 0x26, 0xc5 } };
        static const GUID IID_IFrameworkViewSource =
            { 0xcd770614, 0x65c4, 0x426c, { 0x94, 0x94, 0x34, 0xfc, 0x43, 0x55, 0x48, 0x62 } };
        static const GUID IID_IWindowStatics =
            { 0x93bbe361, 0xbe5a, 0x4ee3, { 0xb4, 0xa3, 0x95, 0x11, 0x8d, 0xc9, 0x7a, 0x89 } };
        static const GUID IID_IWindowStatics2 =
            { 0x93328409, 0x4ea1, 0x4afa, { 0x83, 0xdc, 0x0c, 0x4e, 0x73, 0xe8, 0x8b, 0xb1 } };
        static const GUID IID_IWindowStatics_WinUI =
            { 0x8cc985e3, 0xa41a, 0x5df4, { 0xb5, 0x31, 0xd3, 0xa1, 0x78, 0x8d, 0x86, 0xc5 } };
        static const GUID IID_IWindowFactory_WinUI =
            { 0xf0441536, 0xafef, 0x5222, { 0x91, 0x8f, 0x32, 0x4a, 0x9b, 0x2d, 0xec, 0x75 } };
        static const GUID bogus_a4d =
            { 0x5e1a7b33, 0xc4d0, 0x4f26, { 0xa2, 0x91, 0x60, 0x3d, 0x88, 0x0f, 0x7c, 0x52 } };
        struct test_uie_vtbl7_a4d
        {
            struct test_factory_vtbl base;
            HRESULT (WINAPI *get_field)( void *, void ** );
        };
        struct test_scb_vtbl7_a4d
        {
            struct test_factory_vtbl base;
            HRESULT (WINAPI *create_color)( void *, UINT32, void ** );
        };
        typedef void * (WINAPI *p_dp_token_fn)( void );
        HMODULE hmod2 = GetModuleHandleW( L"windows.ui.xaml.dll" );
        p_dp_token_fn p_tok, p_frame_hook, p_page_hook;
        HSTRING cls2;
        IActivationFactory *frame_af = NULL, *page_af = NULL, *app1 = NULL, *app2 = NULL, *win_f = NULL;
        const struct test_factory_vtbl *fvt = NULL, *pvt = NULL, *uvt = NULL, *cvt = NULL,
                                        *mvt = NULL, *afv = NULL, *svt2 = NULL;
        const struct test_uie_vtbl7_a4d *uie7;
        const struct test_scb_vtbl7_a4d *scb7;
        void *uie_obj = NULL, *scb_obj = NULL, *comp = NULL, *face = NULL, *back = NULL;
        void *msface = NULL, *appfac = NULL, *src = NULL, *instance = NULL, *tok = NULL;
        ULONG add1, add2, rel_one, rel_two;
        HSTRING rcn = NULL;
        const WCHAR *rcnraw;
        TrustLevel tlvl = 0xdeadbeef;
        HRESULT hr2;

        /* ---- Static Frame factory singleton (uwp class factories intercept
         * Frame/Page via the dynamic per-class path, so the hook reaches the
         * migrated statics directly) ---- */
        p_frame_hook = (p_dp_token_fn)GetProcAddress( hmod2, "uwp_test_frame_factory" );
        p_page_hook = (p_dp_token_fn)GetProcAddress( hmod2, "uwp_test_page_factory" );
        ok( !!p_frame_hook && !!p_page_hook,
            "frame/page factory hooks %p/%p.\n", (void *)p_frame_hook, (void *)p_page_hook );
        frame_af = p_frame_hook ? p_frame_hook() : NULL;
        ok( frame_af != NULL, "Frame static factory %p.\n", frame_af );
        if (!frame_af) goto a4d_done;

        fvt = *(const struct test_factory_vtbl * const *)frame_af;
        {
            static const GUID *arms[] = { &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory };
            unsigned int k;
            for (k = 0; k < ARRAY_SIZE(arms); k++)
            {
                face = (void *)0xdeadbeef;
                hr2 = fvt->QueryInterface( frame_af, arms[k], &face );
                ok( hr2 == S_OK && face == (void *)frame_af,
                    "Frame canonical arm %u hr %#lx face %p af %p.\n", k, hr2, face, (void *)frame_af );
                if (SUCCEEDED( hr2 )) fvt->Release( face );
            }
        }
        face = (void *)0xdeadbeef;
        hr2 = fvt->QueryInterface( frame_af, &IID_IGridStatics, &face );
        ok( hr2 == S_OK && face == (void *)frame_af, "Frame IGridStatics hr %#lx face %p.\n", hr2, face );
        if (SUCCEEDED( hr2 )) fvt->Release( face );

        hr2 = fvt->QueryInterface( frame_af, &IID_IFrameFactory_UWP, &comp );
        ok( hr2 == S_OK && comp != NULL && comp != (void *)0xdeadbeef && comp != (void *)frame_af,
            "Frame composable QI hr %#lx comp %p.\n", hr2, comp );
        if (SUCCEEDED( hr2 ) && comp)
        {
            pvt = *(const struct test_factory_vtbl * const *)comp;
            back = (void *)0xdeadbeef;
            hr2 = pvt->QueryInterface( comp, &IID_IUnknown, &back );
            ok( hr2 == S_OK && back == (void *)frame_af, "Frame comp->IUnknown hr %#lx back %p.\n", hr2, back );
            if (SUCCEEDED( hr2 )) fvt->Release( back );
        }
        face = (void *)0xdeadbeef;
        hr2 = fvt->QueryInterface( frame_af, &IID_IPageFactory_UWP, &face );
        ok( hr2 == S_OK && face == comp, "Frame IPageFactory alias hr %#lx face %p comp %p.\n", hr2, face, comp );
        if (SUCCEEDED( hr2 ) && face)
        {
            const struct test_factory_vtbl *fv = *(const struct test_factory_vtbl * const *)face;
            fv->Release( face );
        }

        hr2 = fvt->QueryInterface( frame_af, &IID_IUIElementStatics_WinUI3, &uie_obj );
        ok( hr2 == S_OK && uie_obj != NULL && uie_obj != (void *)0xdeadbeef &&
            uie_obj != (void *)frame_af, "Frame UIElementStatics QI hr %#lx obj %p.\n", hr2, uie_obj );
        hr2 = fvt->QueryInterface( frame_af, &IID_ISolidColorBrushFactory_WinUI3, &scb_obj );
        ok( hr2 == S_OK && scb_obj != NULL && scb_obj != (void *)0xdeadbeef &&
            scb_obj != (void *)frame_af && scb_obj != uie_obj,
            "Frame SolidColorBrushFactory QI hr %#lx obj %p.\n", hr2, scb_obj );

        face = (void *)0xdeadbeef;
        hr2 = fvt->QueryInterface( frame_af, &IID_IReferenceTracker_wine, &face );
        ok( hr2 == S_OK && face != NULL && face != (void *)0xdeadbeef,
            "Frame tracker arm hr %#lx face %p.\n", hr2, face );
        if (SUCCEEDED( hr2 ) && face && face != (void *)0xdeadbeef)
            IUnknown_Release( (IUnknown *)face );
        face = (void *)0xdeadbeef;
        hr2 = fvt->QueryInterface( frame_af, &IID_IReferenceTrackerTarget, &face );
        ok( hr2 == E_NOINTERFACE && face == NULL, "Frame tracker target hr %#lx face %p.\n", hr2, face );
        face = (void *)0xdeadbeef;
        hr2 = fvt->QueryInterface( frame_af, &IID_IWeakReferenceSource, &face );
        ok( hr2 == E_NOINTERFACE && face == NULL, "Frame weak source hr %#lx face %p.\n", hr2, face );
        face = (void *)0xdeadbeef;
        hr2 = fvt->QueryInterface( frame_af, &IID_IMarshal, &face );
        ok( hr2 == E_NOINTERFACE && face == NULL, "Frame marshal hr %#lx face %p.\n", hr2, face );
        face = (void *)0xdeadbeef;
        hr2 = fvt->QueryInterface( frame_af, &bogus_a4d, &face );
        ok( hr2 == E_NOINTERFACE && face == NULL, "Frame unknown hr %#lx face %p.\n", hr2, face );
        hr2 = fvt->QueryInterface( frame_af, &IID_IUnknown, NULL );
        ok( hr2 == E_POINTER, "Frame null-out hr %#lx.\n", hr2 );

        add1 = fvt->AddRef( frame_af ); add2 = fvt->AddRef( frame_af );
        rel_one = fvt->Release( frame_af ); rel_two = fvt->Release( frame_af );
        ok( add1 == 2 && add2 == 2 && rel_one == 1 && rel_two == 1,
            "Frame fixed refs %lu/%lu/%lu/%lu.\n", add1, add2, rel_one, rel_two );
        cnt = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr2 = fvt->GetIids( frame_af, &cnt, &iids );
        ok( hr2 == S_OK && cnt == 0 && iids == NULL, "Frame GetIids hr %#lx cnt %lu iids %p.\n",
            hr2, cnt, (void *)iids );
        rcn = NULL;
        hr2 = fvt->GetRuntimeClassName( frame_af, &rcn );
        rcnraw = rcn ? WindowsGetStringRawBuffer( rcn, NULL ) : NULL;
        ok( hr2 == S_OK && rcnraw && !wcscmp( rcnraw, L"Windows.UI.Xaml.Controls.Frame" ),
            "Frame RCN hr %#lx raw %s.\n", hr2, wine_dbgstr_w( rcnraw ) );
        if (rcn) WindowsDeleteString( rcn );
        tlvl = 0xdeadbeef;
        hr2 = fvt->GetTrustLevel( frame_af, &tlvl );
        ok( hr2 == S_OK && tlvl == BaseTrust, "Frame TL hr %#lx lvl %d.\n", hr2, tlvl );

        /* ---- Static Page factory singleton ---- */
        page_af = p_page_hook ? p_page_hook() : NULL;
        ok( page_af != NULL && page_af != frame_af,
            "Page static factory af %p frame %p.\n", page_af, frame_af );
        if (page_af)
        {
            pvt = *(const struct test_factory_vtbl * const *)page_af;
            face = (void *)0xdeadbeef;
            hr2 = pvt->QueryInterface( page_af, &IID_IUnknown, &face );
            ok( hr2 == S_OK && face == (void *)page_af, "Page IUnknown hr %#lx face %p.\n", hr2, face );
            if (SUCCEEDED( hr2 )) pvt->Release( face );
            face = (void *)0xdeadbeef;
            hr2 = pvt->QueryInterface( page_af, &IID_IPageFactory_UWP, &face );
            ok( hr2 == S_OK && face == (void *)page_af, "Page UWP factory alias hr %#lx face %p.\n", hr2, face );
            if (SUCCEEDED( hr2 )) pvt->Release( face );
            face = (void *)0xdeadbeef;
            hr2 = pvt->QueryInterface( page_af, &IID_IPageFactory_WinUI, &face );
            ok( hr2 == S_OK && face == (void *)page_af, "Page WinUI factory alias hr %#lx face %p.\n", hr2, face );
            if (SUCCEEDED( hr2 )) pvt->Release( face );
            face = (void *)0xdeadbeef;
            hr2 = pvt->QueryInterface( page_af, &IID_IReferenceTracker_wine, &face );
            ok( hr2 == S_OK && face != NULL && face != (void *)0xdeadbeef,
                "Page tracker arm hr %#lx face %p.\n", hr2, face );
            if (SUCCEEDED( hr2 ) && face && face != (void *)0xdeadbeef)
                IUnknown_Release( (IUnknown *)face );
            face = (void *)0xdeadbeef;
            hr2 = pvt->QueryInterface( page_af, &IID_IReferenceTrackerTarget, &face );
            ok( hr2 == E_NOINTERFACE && face == NULL, "Page tracker target hr %#lx face %p.\n", hr2, face );
            face = (void *)0xdeadbeef;
            hr2 = pvt->QueryInterface( page_af, &IID_IWeakReferenceSource, &face );
            ok( hr2 == E_NOINTERFACE && face == NULL, "Page weak source hr %#lx face %p.\n", hr2, face );
            face = (void *)0xdeadbeef;
            hr2 = pvt->QueryInterface( page_af, &bogus_a4d, &face );
            ok( hr2 == E_NOINTERFACE && face == NULL, "Page unknown hr %#lx face %p.\n", hr2, face );
            add1 = pvt->AddRef( page_af ); add2 = pvt->AddRef( page_af );
            rel_one = pvt->Release( page_af ); rel_two = pvt->Release( page_af );
            ok( add1 == 2 && add2 == 2 && rel_one == 1 && rel_two == 1,
                "Page fixed refs %lu/%lu/%lu/%lu.\n", add1, add2, rel_one, rel_two );
            cnt = 0xdeadbeef; iids = (IID *)0xdeadbeef;
            hr2 = pvt->GetIids( page_af, &cnt, &iids );
            ok( hr2 == S_OK && cnt == 0 && iids == NULL, "Page GetIids hr %#lx cnt %lu.\n", hr2, cnt );
            rcn = NULL;
            hr2 = pvt->GetRuntimeClassName( page_af, &rcn );
            rcnraw = rcn ? WindowsGetStringRawBuffer( rcn, NULL ) : NULL;
            ok( hr2 == S_OK && rcnraw && !wcscmp( rcnraw, L"Windows.UI.Xaml.Controls.Page" ),
                "Page RCN hr %#lx raw %s.\n", hr2, wine_dbgstr_w( rcnraw ) );
            if (rcn) WindowsDeleteString( rcn );
        }

        /* ---- xaml_uielem_statics_obj catch-all stub ---- */
        if (uie_obj)
        {
            uvt = *(const struct test_factory_vtbl * const *)uie_obj;
            {
                static const GUID *arms[] =
                { &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IUIElementStatics_WinUI3, &bogus_a4d };
                unsigned int k;
                for (k = 0; k < ARRAY_SIZE(arms); k++)
                {
                    face = (void *)0xdeadbeef;
                    hr2 = uvt->QueryInterface( uie_obj, arms[k], &face );
                    ok( hr2 == S_OK && face == uie_obj,
                        "UIElementStatics catch-all arm %u hr %#lx face %p.\n", k, hr2, face );
                }
            }
            face = (void *)0xdeadbeef;
            hr2 = uvt->QueryInterface( uie_obj, &IID_IReferenceTracker_wine, &face );
            ok( hr2 == E_NOINTERFACE && face == NULL, "UIElementStatics tracker hr %#lx face %p.\n", hr2, face );
            hr2 = uvt->QueryInterface( uie_obj, &IID_IUnknown, NULL );
            ok( hr2 == E_POINTER, "UIElementStatics null-out hr %#lx.\n", hr2 );
            add1 = uvt->AddRef( uie_obj ); add2 = uvt->AddRef( uie_obj );
            rel_one = uvt->Release( uie_obj ); rel_two = uvt->Release( uie_obj );
            ok( add1 == 2 && add2 == 2 && rel_one == 1 && rel_two == 1,
                "UIElementStatics fixed refs %lu/%lu/%lu/%lu.\n", add1, add2, rel_one, rel_two );
            cnt = 0xdeadbeef; iids = (IID *)0xdeadbeef;
            hr2 = uvt->GetIids( uie_obj, &cnt, &iids );
            ok( hr2 == S_OK && cnt == 0 && iids == NULL, "UIElementStatics GetIids hr %#lx cnt %lu.\n", hr2, cnt );
            rcn = NULL;
            hr2 = uvt->GetRuntimeClassName( uie_obj, &rcn );
            rcnraw = rcn ? WindowsGetStringRawBuffer( rcn, NULL ) : NULL;
            ok( hr2 == S_OK && rcnraw && !wcscmp( rcnraw, L"Microsoft.UI.Xaml.DependencyProperty" ),
                "UIElementStatics RCN quirk hr %#lx raw %s.\n", hr2, wine_dbgstr_w( rcnraw ) );
            if (rcn) WindowsDeleteString( rcn );
            tlvl = 0xdeadbeef;
            hr2 = uvt->GetTrustLevel( uie_obj, &tlvl );
            ok( hr2 == S_OK && tlvl == BaseTrust, "UIElementStatics TL hr %#lx lvl %d.\n", hr2, tlvl );
            uie7 = *(const struct test_uie_vtbl7_a4d * const *)uie_obj;
            p_tok = (p_dp_token_fn)GetProcAddress( hmod2, "uwp_test_xaml_dp_token" );
            tok = NULL;
            hr2 = p_tok ? uie7->get_field( uie_obj, &tok ) : E_FAIL;
            ok( hr2 == S_OK && tok == p_tok(),
                "UIElementStatics getter slot6 hr %#lx tok %p.\n", hr2, tok );
        }

        /* ---- winui_scb_factory_obj catch-all stub ---- */
        if (scb_obj)
        {
            cvt = *(const struct test_factory_vtbl * const *)scb_obj;
            {
                static const GUID *arms[] =
                { &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_ISolidColorBrushFactory_WinUI3, &bogus_a4d };
                unsigned int k;
                for (k = 0; k < ARRAY_SIZE(arms); k++)
                {
                    face = (void *)0xdeadbeef;
                    hr2 = cvt->QueryInterface( scb_obj, arms[k], &face );
                    ok( hr2 == S_OK && face == scb_obj,
                        "SCB factory catch-all arm %u hr %#lx face %p.\n", k, hr2, face );
                }
            }
            face = (void *)0xdeadbeef;
            hr2 = cvt->QueryInterface( scb_obj, &IID_IReferenceTracker_wine, &face );
            ok( hr2 == E_NOINTERFACE && face == NULL, "SCB factory tracker hr %#lx face %p.\n", hr2, face );
            hr2 = cvt->QueryInterface( scb_obj, &IID_IUnknown, NULL );
            ok( hr2 == E_POINTER, "SCB factory null-out hr %#lx.\n", hr2 );
            add1 = cvt->AddRef( scb_obj ); add2 = cvt->AddRef( scb_obj );
            rel_one = cvt->Release( scb_obj ); rel_two = cvt->Release( scb_obj );
            ok( add1 == 2 && add2 == 2 && rel_one == 1 && rel_two == 1,
                "SCB factory fixed refs %lu/%lu/%lu/%lu.\n", add1, add2, rel_one, rel_two );
            cnt = 0xdeadbeef; iids = (IID *)0xdeadbeef;
            hr2 = cvt->GetIids( scb_obj, &cnt, &iids );
            ok( hr2 == S_OK && cnt == 0 && iids == NULL, "SCB factory GetIids hr %#lx cnt %lu.\n", hr2, cnt );
            rcn = NULL;
            hr2 = cvt->GetRuntimeClassName( scb_obj, &rcn );
            rcnraw = rcn ? WindowsGetStringRawBuffer( rcn, NULL ) : NULL;
            ok( hr2 == S_OK && rcnraw && !wcscmp( rcnraw, L"Microsoft.UI.Xaml.DependencyProperty" ),
                "SCB factory RCN quirk hr %#lx raw %s.\n", hr2, wine_dbgstr_w( rcnraw ) );
            if (rcn) WindowsDeleteString( rcn );
            scb7 = *(const struct test_scb_vtbl7_a4d * const *)scb_obj;
            instance = NULL;
            hr2 = scb7->create_color( scb_obj, 0xff112233, &instance );
            ok( hr2 == S_OK && instance != NULL && instance != (void *)0xdeadbeef,
                "SCB factory CreateInstanceWithColor hr %#lx inst %p.\n", hr2, instance );
            if (SUCCEEDED( hr2 ) && instance && instance != (void *)0xdeadbeef)
                IUnknown_Release( (IUnknown *)instance );
        }

        /* ---- Windows.UI.Xaml.Application factory ---- */
        hr2 = WindowsCreateString( L"Windows.UI.Xaml.Application",
                                   wcslen( L"Windows.UI.Xaml.Application" ), &cls2 );
        hr2 = RoGetActivationFactory( cls2, &IID_IActivationFactory, (void **)&app1 );
        hr2 = RoGetActivationFactory( cls2, &IID_IActivationFactory, (void **)&app2 );
        WindowsDeleteString( cls2 );
        ok( hr2 == S_OK && app1 != NULL && app2 == app1,
            "Application factory hr %#lx app1 %p app2 %p.\n", hr2, app1, app2 );
        if (SUCCEEDED( hr2 ) && app2) IActivationFactory_Release( app2 );
        if (app1)
        {
            afv = *(const struct test_factory_vtbl * const *)app1;
            {
                static const GUID *arms[] =
                {
                    &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory,
                    &IID_Windows_UI_Xaml_Application, &IID_IApplicationStatics,
                };
                unsigned int k;
                for (k = 0; k < ARRAY_SIZE(arms); k++)
                {
                    face = (void *)0xdeadbeef;
                    hr2 = afv->QueryInterface( app1, arms[k], &face );
                    ok( hr2 == S_OK && face == (void *)app1,
                        "Application factory arm %u hr %#lx face %p app %p.\n", k, hr2, face, app1 );
                    if (SUCCEEDED( hr2 )) afv->Release( face );
                }
            }
            face = (void *)0xdeadbeef;
            hr2 = afv->QueryInterface( app1, &IID_IApplicationStatics_WinUI, &msface );
            ok( hr2 == S_OK && msface != NULL && msface != (void *)0xdeadbeef &&
                msface != (void *)app1, "Application WinUI statics QI hr %#lx face %p.\n", hr2, msface );
            if (SUCCEEDED( hr2 ) && msface)
            {
                mvt = *(const struct test_factory_vtbl * const *)msface;
                back = (void *)0xdeadbeef;
                hr2 = mvt->QueryInterface( msface, &IID_IUnknown, &back );
                ok( hr2 == S_OK && back == (void *)app1, "Application ms statics->IUnknown hr %#lx back %p.\n", hr2, back );
                if (SUCCEEDED( hr2 )) afv->Release( back );
                face = (void *)0xdeadbeef;
                hr2 = mvt->QueryInterface( msface, &IID_IApplicationStatics_WinUI, &face );
                ok( hr2 == S_OK && face == msface, "Application ms statics self QI hr %#lx face %p.\n", hr2, face );
                if (SUCCEEDED( hr2 )) mvt->Release( face );
                add1 = mvt->AddRef( msface ); add2 = mvt->AddRef( msface );
                rel_one = mvt->Release( msface ); rel_two = mvt->Release( msface );
                ok( add1 == 2 && add2 == 2 && rel_one == 1 && rel_two == 1,
                    "Application ms statics fixed refs %lu/%lu/%lu/%lu.\n", add1, add2, rel_one, rel_two );
                cnt = 0xdeadbeef; iids = (IID *)0xdeadbeef;
                hr2 = mvt->GetIids( msface, &cnt, &iids );
                ok( hr2 == E_NOTIMPL, "Application ms statics GetIids hr %#lx.\n", hr2 );
                rcn = NULL;
                hr2 = mvt->GetRuntimeClassName( msface, &rcn );
                rcnraw = rcn ? WindowsGetStringRawBuffer( rcn, NULL ) : NULL;
                ok( hr2 == S_OK && rcnraw && !wcscmp( rcnraw, L"Microsoft.UI.Xaml.Applicatio" ),
                    "Application ms statics RCN quirk hr %#lx raw %s.\n", hr2, wine_dbgstr_w( rcnraw ) );
                if (rcn) WindowsDeleteString( rcn );
                tlvl = 0xdeadbeef;
                hr2 = mvt->GetTrustLevel( msface, &tlvl );
                ok( hr2 == E_NOTIMPL, "Application ms statics TL hr %#lx.\n", hr2 );
            }

            face = (void *)0xdeadbeef;
            hr2 = afv->QueryInterface( app1, &IID_IApplicationFactory_WinUI, &appfac );
            ok( hr2 == S_OK && appfac != NULL && appfac != (void *)0xdeadbeef &&
                appfac != (void *)app1 && appfac != msface,
                "Application factory face QI hr %#lx face %p app %p.\n", hr2, appfac, app1 );
            if (SUCCEEDED( hr2 ) && appfac)
            {
                svt2 = *(const struct test_factory_vtbl * const *)appfac;
                back = (void *)0xdeadbeef;
                hr2 = svt2->QueryInterface( appfac, &IID_IUnknown, &back );
                ok( hr2 == S_OK && back == (void *)app1, "Application factory face->IUnknown hr %#lx back %p.\n", hr2, back );
                if (SUCCEEDED( hr2 )) afv->Release( back );
                face = (void *)0xdeadbeef;
                hr2 = svt2->QueryInterface( appfac, &IID_IApplicationFactory_WinUI3, &face );
                ok( hr2 == S_OK && face == appfac, "Application factory WinUI3 alias hr %#lx face %p.\n", hr2, face );
                if (SUCCEEDED( hr2 )) svt2->Release( face );
                add1 = svt2->AddRef( appfac ); add2 = svt2->AddRef( appfac );
                rel_one = svt2->Release( appfac ); rel_two = svt2->Release( appfac );
                ok( add1 == 2 && add2 == 2 && rel_one == 1 && rel_two == 1,
                    "Application factory face refs %lu/%lu/%lu/%lu.\n", add1, add2, rel_one, rel_two );
                cnt = 0xdeadbeef; iids = (IID *)0xdeadbeef;
                hr2 = svt2->GetIids( appfac, &cnt, &iids );
                ok( hr2 == E_NOTIMPL, "Application factory face GetIids hr %#lx.\n", hr2 );
                rcn = NULL;
                hr2 = svt2->GetRuntimeClassName( appfac, &rcn );
                ok( hr2 == E_NOTIMPL, "Application factory face RCN hr %#lx.\n", hr2 );
                tlvl = 0xdeadbeef;
                hr2 = svt2->GetTrustLevel( appfac, &tlvl );
                ok( hr2 == E_NOTIMPL, "Application factory face TL hr %#lx.\n", hr2 );
            }

            /* IApplication/IApplication_WinUI arm activates a fresh instance. */
            face = (void *)0xdeadbeef;
            hr2 = afv->QueryInterface( app1, &IID_IApplication_WinUI, &face );
            ok( hr2 == S_OK && face != NULL && face != (void *)0xdeadbeef && face != appfac &&
                face != msface, "Application IApplication arm hr %#lx face %p.\n", hr2, face );
            if (SUCCEEDED( hr2 ) && face && face != (void *)0xdeadbeef)
                IUnknown_Release( (IUnknown *)face );

            /* IFrameworkViewSource face stays the embedded view_source face;
             * its legacy ref slot is balanced by view_source_AddRef/Release. */
            face = (void *)0xdeadbeef;
            hr2 = afv->QueryInterface( app1, &IID_IFrameworkViewSource, &src );
            ok( hr2 == S_OK && src != NULL && src != (void *)0xdeadbeef && src != (void *)app1,
                "Application IFrameworkViewSource QI hr %#lx src %p.\n", hr2, src );
            if (SUCCEEDED( hr2 ) && src)
            {
                back = (void *)0xdeadbeef;
                hr2 = ((const struct test_factory_vtbl *)*(const void * const *)src)->QueryInterface(
                    src, &IID_IUnknown, &back );
                ok( hr2 == S_OK && back == src, "Application view source->IUnknown hr %#lx back %p.\n", hr2, back );
                if (SUCCEEDED( hr2 )) IUnknown_Release( (IUnknown *)back );
                IFrameworkViewSource_Release( (IFrameworkViewSource *)src );
            }

            /* Window statics/factory aliases off the Application factory. */
            face = (void *)0xdeadbeef;
            hr2 = afv->QueryInterface( app1, &IID_IWindowStatics, &face );
            ok( hr2 == S_OK && face == appfac,
                "Application IWindowStatics(shared GUID) hr %#lx face %p appfac %p.\n", hr2, face, appfac );
            if (SUCCEEDED( hr2 ) && face != (void *)0xdeadbeef && face)
                IUnknown_Release( (IUnknown *)face );

            hr2 = WindowsCreateString( L"Windows.UI.Xaml.Window", wcslen( L"Windows.UI.Xaml.Window" ), &cls2 );
            hr2 = RoGetActivationFactory( cls2, &IID_IActivationFactory, (void **)&win_f );
            WindowsDeleteString( cls2 );
            ok( hr2 == S_OK && win_f != NULL, "Window factory for app aliases hr %#lx af %p.\n", hr2, win_f );
            if (SUCCEEDED( hr2 ) && win_f)
            {
                face = (void *)0xdeadbeef;
                hr2 = afv->QueryInterface( app1, &IID_IWindowStatics2, &face );
                ok( hr2 == S_OK && face == (void *)win_f,
                    "Application IWindowStatics2 hr %#lx face %p win_f %p.\n", hr2, face, win_f );
                if (SUCCEEDED( hr2 ) && face && face != (void *)0xdeadbeef)
                    IUnknown_Release( (IUnknown *)face );
                face = (void *)0xdeadbeef;
                hr2 = afv->QueryInterface( app1, &IID_IWindowStatics_WinUI, &face );
                ok( hr2 == S_OK && face == (void *)win_f,
                    "Application IWindowStatics_WinUI hr %#lx face %p.\n", hr2, face );
                if (SUCCEEDED( hr2 ) && face && face != (void *)0xdeadbeef)
                    IUnknown_Release( (IUnknown *)face );
                face = (void *)0xdeadbeef;
                hr2 = afv->QueryInterface( app1, &IID_IWindowFactory_WinUI, &face );
                ok( hr2 == S_OK && face != NULL && face != (void *)0xdeadbeef &&
                    face != (void *)win_f, "Application IWindowFactory_WinUI hr %#lx face %p.\n", hr2, face );
                if (SUCCEEDED( hr2 ) && face && face != (void *)0xdeadbeef)
                    IUnknown_Release( (IUnknown *)face );
            }

            face = (void *)0xdeadbeef;
            hr2 = afv->QueryInterface( app1, &IID_IReferenceTracker_wine, &face );
            ok( hr2 == S_OK && face != NULL && face != (void *)0xdeadbeef,
                "Application tracker arm hr %#lx face %p.\n", hr2, face );
            if (SUCCEEDED( hr2 ) && face && face != (void *)0xdeadbeef)
                IUnknown_Release( (IUnknown *)face );
            face = (void *)0xdeadbeef;
            hr2 = afv->QueryInterface( app1, &IID_IReferenceTrackerTarget, &face );
            ok( hr2 == E_NOINTERFACE && face == NULL, "Application tracker target hr %#lx face %p.\n", hr2, face );
            face = (void *)0xdeadbeef;
            hr2 = afv->QueryInterface( app1, &bogus_a4d, &face );
            ok( hr2 == E_NOINTERFACE && face == NULL, "Application unknown hr %#lx face %p.\n", hr2, face );
            hr2 = afv->QueryInterface( app1, &IID_IUnknown, NULL );
            ok( hr2 == E_POINTER, "Application null-out hr %#lx.\n", hr2 );

            add1 = afv->AddRef( app1 ); add2 = afv->AddRef( app1 );
            rel_one = afv->Release( app1 ); rel_two = afv->Release( app1 );
            ok( add1 == 2 && add2 == 2 && rel_one == 1 && rel_two == 1,
                "Application factory fixed refs %lu/%lu/%lu/%lu.\n", add1, add2, rel_one, rel_two );
            cnt = 0xdeadbeef; iids = (IID *)0xdeadbeef;
            hr2 = afv->GetIids( app1, &cnt, &iids );
            ok( hr2 == E_NOTIMPL, "Application factory GetIids hr %#lx.\n", hr2 );
            rcn = NULL;
            hr2 = afv->GetRuntimeClassName( app1, &rcn );
            ok( hr2 == E_NOTIMPL, "Application factory RCN hr %#lx.\n", hr2 );
            tlvl = 0xdeadbeef;
            hr2 = afv->GetTrustLevel( app1, &tlvl );
            ok( hr2 == E_NOTIMPL, "Application factory TL hr %#lx.\n", hr2 );
        }

a4d_done:
        if (comp)
        {
            pvt = *(const struct test_factory_vtbl * const *)comp;
            pvt->Release( comp );
        }
        if (frame_af) fvt->Release( frame_af );
        if (page_af)
        {
            pvt = *(const struct test_factory_vtbl * const *)page_af;
            pvt->Release( page_af );
        }
        if (app1) IActivationFactory_Release( app1 );
        if (win_f) IActivationFactory_Release( win_f );
    }
}

static HRESULT test_main_get_factory( const WCHAR *cls, IActivationFactory **factory )
{
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    typedef HRESULT (WINAPI *pDllGetActivationFactory)( HSTRING, IActivationFactory ** );
    pDllGetActivationFactory pGetFactory;
    HSTRING str;
    HRESULT hr;

    *factory = NULL;
    if (!hmod) return E_FAIL;
    pGetFactory = (void *)GetProcAddress( hmod, "DllGetActivationFactory" );
    if (!pGetFactory) return E_FAIL;
    hr = WindowsCreateString( cls, wcslen( cls ), &str );
    if (FAILED( hr )) return hr;
    hr = pGetFactory( str, factory );
    WindowsDeleteString( str );
    return hr;
}

/* Phase A4d: Window statics/factory singletons on winrt_object.h flat cores.
 * Pins fixed 2/1 refs, canonical alias identity, the historical
 * win_factory_instance delegation (canonical answers Window statics, only
 * IWindowFactory_WinUI answers itself), tracker arms/declines, empty GetIids
 * and the truncated Windows.UI.Xaml.Windo RCN quirk. */
static void test_WindowStaticsFactoryQIs(void)
{
    static const GUID IID_IWindowStatics =
        { 0x93bbe361, 0xbe5a, 0x4ee3, { 0xb4, 0xa3, 0x95, 0x11, 0x8d, 0xc9, 0x7a, 0x89 } };
    static const GUID IID_IWindowStatics2 =
        { 0x93328409, 0x4ea1, 0x4afa, { 0x83, 0xdc, 0x0c, 0x4e, 0x73, 0xe8, 0x8b, 0xb1 } };
    static const GUID IID_IWindowStatics_WinUI =
        { 0x8cc985e3, 0xa41a, 0x5df4, { 0xb5, 0x31, 0xd3, 0xa1, 0x78, 0x8d, 0x86, 0xc5 } };
    static const GUID IID_IWindowFactory_WinUI =
        { 0xf0441536, 0xafef, 0x5222, { 0x91, 0x8f, 0x32, 0x4a, 0x9b, 0x2d, 0xec, 0x75 } };
    static const GUID IID_IReferenceTrackerTarget =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID IID_IWeakReferenceSource =
        { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID bogus_win =
        { 0x2f9c6a11, 0xb0d4, 0x4e57, { 0x96, 0x31, 0x7e, 0xd2, 0x0a, 0x45, 0xc8, 0x63 } };
    static const GUID *canon_arms[] =
    {
        &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory,
        &IID_IWindowStatics, &IID_IWindowStatics2, &IID_IWindowStatics_WinUI,
    };
    struct test_ws_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *get_Current)( void *, void ** );
    };
    HSTRING cls, rcn;
    const WCHAR *rcnraw;
    IActivationFactory *wf = NULL, *wf2 = NULL;
    IInspectable *win_inst = NULL;
    const struct test_ws_vtbl *wt, *wt2;
    void *face;
    ULONG cnt, add1, add2, rel_one, rel_two;
    IID *iids;
    TrustLevel lvl;
    HRESULT hr;
    unsigned int k;

    hr = WindowsCreateString( L"Windows.UI.Xaml.Window", wcslen( L"Windows.UI.Xaml.Window" ), &cls );
    ok( hr == S_OK, "Window create string hr %#lx.\n", hr );
    hr = RoGetActivationFactory( cls, &IID_IActivationFactory, (void **)&wf );
    WindowsDeleteString( cls );
    ok( hr == S_OK && wf != NULL, "Window factory hr %#lx wf %p.\n", hr, wf );
    if (FAILED( hr ) || !wf) return;
    wt = *(const struct test_ws_vtbl * const *)wf;

    for (k = 0; k < ARRAY_SIZE(canon_arms); k++)
    {
        face = (void *)0xdeadbeef;
        hr = wt->QueryInterface( wf, canon_arms[k], &face );
        ok( hr == S_OK && face == (void *)wf,
            "Window factory arm %u hr %#lx face %p wf %p.\n", k, hr, face, (void *)wf );
        if (SUCCEEDED( hr )) wt->Release( face );
    }
    face = (void *)0xdeadbeef;
    hr = wt->QueryInterface( wf, &IID_IWindowFactory_WinUI, (void **)&wf2 );
    ok( hr == S_OK && wf2 != NULL && wf2 != (void *)0xdeadbeef && wf2 != wf,
        "Window IWindowFactory_WinUI hr %#lx wf2 %p.\n", hr, wf2 );
    if (SUCCEEDED( hr ) && wf2)
    {
        wt2 = *(const struct test_ws_vtbl * const *)wf2;
        /* Historical delegation: canonical/statics queries off win_factory
         * answer the Window statics object; only IWindowFactory_WinUI echoes. */
        for (k = 0; k < 3; k++)
        {
            static const GUID *deleg_arms[3] = { &IID_IUnknown, &IID_IWindowStatics, &IID_IWindowStatics2 };
            face = (void *)0xdeadbeef;
            hr = wt2->QueryInterface( wf2, deleg_arms[k], &face );
            ok( hr == S_OK && face == (void *)wf,
                "win_factory delegated arm %u hr %#lx face %p wf %p.\n", k, hr, face, (void *)wf );
            if (SUCCEEDED( hr )) wt->Release( face );
        }
        face = (void *)0xdeadbeef;
        hr = wt2->QueryInterface( wf2, &IID_IWindowFactory_WinUI, &face );
        ok( hr == S_OK && face == (void *)wf2,
            "win_factory self IWindowFactory_WinUI hr %#lx face %p wf2 %p.\n", hr, face, (void *)wf2 );
        if (SUCCEEDED( hr )) wt2->Release( face );

        add1 = wt2->AddRef( wf2 ); add2 = wt2->AddRef( wf2 );
        rel_one = wt2->Release( wf2 ); rel_two = wt2->Release( wf2 );
        ok( add1 == 2 && add2 == 2 && rel_one == 1 && rel_two == 1,
            "win_factory fixed refs %lu/%lu/%lu/%lu.\n", add1, add2, rel_one, rel_two );
        cnt = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = wt2->GetIids( wf2, &cnt, &iids );
        ok( hr == S_OK && cnt == 0 && iids == NULL, "win_factory GetIids hr %#lx cnt %lu.\n", hr, cnt );
        rcn = NULL;
        hr = wt2->GetRuntimeClassName( wf2, &rcn );
        rcnraw = rcn ? WindowsGetStringRawBuffer( rcn, NULL ) : NULL;
        ok( hr == S_OK && rcnraw && !wcscmp( rcnraw, L"Windows.UI.Xaml.Windo" ),
            "win_factory RCN quirk hr %#lx raw %s.\n", hr, wine_dbgstr_w( rcnraw ) );
        if (rcn) WindowsDeleteString( rcn );
        lvl = 0xdeadbeef;
        hr = wt2->GetTrustLevel( wf2, &lvl );
        ok( hr == S_OK && lvl == BaseTrust, "win_factory TL hr %#lx lvl %d.\n", hr, lvl );
        face = (void *)0xdeadbeef;
        hr = wt2->QueryInterface( wf2, &IID_IReferenceTracker_wine, &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
            "win_factory tracker arm hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
            IUnknown_Release( (IUnknown *)face );
        face = (void *)0xdeadbeef;
        hr = wt2->QueryInterface( wf2, &bogus_win, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "win_factory unknown hr %#lx face %p.\n", hr, face );
        hr = wt2->QueryInterface( wf2, &IID_IUnknown, NULL );
        ok( hr == E_POINTER, "win_factory null-out hr %#lx.\n", hr );
    }

    face = (void *)0xdeadbeef;
    hr = wt->QueryInterface( wf, &IID_IReferenceTracker_wine, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
        "Window tracker arm hr %#lx face %p.\n", hr, face );
    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
        IUnknown_Release( (IUnknown *)face );
    face = (void *)0xdeadbeef;
    hr = wt->QueryInterface( wf, &IID_IReferenceTrackerTarget, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "Window tracker target hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = wt->QueryInterface( wf, &IID_IWeakReferenceSource, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "Window weak source hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = wt->QueryInterface( wf, &IID_IMarshal, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "Window marshal hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = wt->QueryInterface( wf, &bogus_win, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "Window unknown hr %#lx face %p.\n", hr, face );
    hr = wt->QueryInterface( wf, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "Window null-out hr %#lx.\n", hr );

    add1 = wt->AddRef( wf ); add2 = wt->AddRef( wf );
    rel_one = wt->Release( wf ); rel_two = wt->Release( wf );
    ok( add1 == 2 && add2 == 2 && rel_one == 1 && rel_two == 1,
        "Window factory fixed refs %lu/%lu/%lu/%lu.\n", add1, add2, rel_one, rel_two );
    cnt = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = wt->GetIids( wf, &cnt, &iids );
    ok( hr == S_OK && cnt == 0 && iids == NULL, "Window factory GetIids hr %#lx cnt %lu.\n", hr, cnt );
    rcn = NULL;
    hr = wt->GetRuntimeClassName( wf, &rcn );
    rcnraw = rcn ? WindowsGetStringRawBuffer( rcn, NULL ) : NULL;
    ok( hr == S_OK && rcnraw && !wcscmp( rcnraw, L"Windows.UI.Xaml.Windo" ),
        "Window factory RCN quirk hr %#lx raw %s.\n", hr, wine_dbgstr_w( rcnraw ) );
    if (rcn) WindowsDeleteString( rcn );
    lvl = 0xdeadbeef;
    hr = wt->GetTrustLevel( wf, &lvl );
    ok( hr == S_OK && lvl == BaseTrust, "Window factory TL hr %#lx lvl %d.\n", hr, lvl );

    win_inst = (void *)0xdeadbeef;
    hr = wt->get_Current( wf, (void **)&win_inst );
    ok( hr == S_OK && win_inst != NULL && win_inst != (void *)0xdeadbeef,
        "Window factory get_Current hr %#lx win %p.\n", hr, win_inst );
    if (SUCCEEDED( hr ) && win_inst && win_inst != (void *)0xdeadbeef)
        IInspectable_Release( win_inst );

    if (wf2) wt2->Release( wf2 );
    wt->Release( wf );
}

/* Phase D1: Window weak helper / dummy event-args and XamlRoot native
 * singleton on winrt_object.h cores.  Pins QI parity (including the dummy
 * WA cross-object arms), fixed 2/1 refcounts, GetIids order, RCN/TL and the
 * unchanged custom main-window QI/tracker/outer path. */
static void test_WinrtCoreWindowRootQi(void)
{
    static const GUID IID_IWindowActivatedEventArgs_app =
        { 0x179d65e7, 0x4658, 0x4cb6, { 0xaa, 0x13, 0x41, 0xd0, 0x94, 0xea, 0x25, 0x5e } };
    static const GUID IID_IWindowActivatedEventArgs_winui3 =
        { 0xc723a5ea, 0x82c4, 0x5dd6, { 0x86, 0x1b, 0x70, 0xef, 0x57, 0x3b, 0x88, 0xd6 } };
    static const GUID IID_IVisibilityChangedEventArgs_app =
        { 0xbf9918ea, 0xd801, 0x4564, { 0xa4, 0x95, 0xb1, 0xe8, 0x4f, 0x8a, 0xd0, 0x85 } };
    static const GUID IID_IWindowVisibilityChangedEventArgs_winui3 =
        { 0x7bb24a6d, 0x070c, 0x5cb6, { 0x8e, 0x9c, 0x54, 0x79, 0x05, 0xbe, 0x82, 0x65 } };
    static const GUID IID_IXamlRootNative_t =
        { 0xf88a52af, 0x87d6, 0x4f58, { 0x87, 0x58, 0x55, 0xed, 0x42, 0xbd, 0xcc, 0xf3 } };
    static const GUID IID_IWindowPrivate_t =
        { 0x06636c29, 0x5a17, 0x458d, { 0x8e, 0xa2, 0x24, 0x22, 0xd9, 0x97, 0xa9, 0x22 } };
    static const GUID IID_IWeakReferenceSource_t =
        { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID IID_IWeakReference_t =
        { 0x00000037, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID bogus_iid =
        { 0x4d22a6c7, 0x1c88, 0x4b53, { 0x9f, 0x21, 0x6e, 0x0c, 0xd4, 0x53, 0x77, 0xb8 } };
    struct test_common_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    struct test_wa_app_vtbl
    {
        struct test_common_vtbl head;
        HRESULT (WINAPI *get_WindowActivationState)( void *, int * );
        HRESULT (WINAPI *get_Handled)( void *, boolean * );
        HRESULT (WINAPI *put_Handled)( void *, boolean );
    };
    struct test_wa_winui_vtbl
    {
        struct test_common_vtbl head;
        HRESULT (WINAPI *get_Handled)( void *, boolean * );
        HRESULT (WINAPI *put_Handled)( void *, boolean );
        HRESULT (WINAPI *get_WindowActivationState)( void *, int * );
    };
    struct test_vis_vtbl
    {
        struct test_common_vtbl head;
        HRESULT (WINAPI *get_Handled)( void *, boolean * );
        HRESULT (WINAPI *put_Handled)( void *, boolean );
        HRESULT (WINAPI *get_Visible)( void *, boolean * );
    };
    struct test_root_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetHostWindow)( void *, HWND * );
    };
    struct test_win_head_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
    };
    struct test_priv_vtbl
    {
        struct test_common_vtbl head;
        HRESULT (WINAPI *get_TransparentBackground)( void *, boolean * );
        HRESULT (WINAPI *put_TransparentBackground)( void *, boolean );
    };
    struct test_weak_src_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetWeakReference)( void *, void ** );
    };
    struct test_weak_ref_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *Resolve)( void *, REFIID, void ** );
    };
    struct simple_iface { const void *lpVtbl; };
    void * (WINAPI *p_helper)( UINT32 ) = NULL;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    const struct simple_iface *wa_app, *wa_winui, *vis, *root;
    const struct test_wa_app_vtbl *wa_app_vt;
    const struct test_wa_winui_vtbl *wa_winui_vt;
    const struct test_vis_vtbl *vis_vt;
    const struct test_root_vtbl *root_vt;
    const struct simple_iface *winst = NULL;
    const struct test_win_head_vtbl *wvt = NULL;
    HSTRING cls, rcn;
    const WCHAR *rcnraw;
    IActivationFactory *waf = NULL;
    IInspectable *win = NULL;
    void *face, *canon;
    ULONG cnt, add1, add2, rel_one, rel_two;
    IID *iids;
    TrustLevel lvl;
    boolean flag;
    int state = -1;
    HWND hwnd = NULL;
    HRESULT hr;
    unsigned int k;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_helper = (void *)GetProcAddress( hmod, "uwp_test_xaml_window_helper" );
    ok( !!p_helper, "uwp_test_xaml_window_helper not exported\n" );
    if (!p_helper) return;
    wa_app = p_helper( 0 );
    wa_winui = p_helper( 1 );
    vis = p_helper( 2 );
    root = p_helper( 3 );
    ok( wa_app && wa_winui && vis && root && wa_app != wa_winui,
        "helper pointers %p/%p/%p/%p.\n", wa_app, wa_winui, vis, root );
    if (!wa_app || !wa_winui || !vis || !root) return;
    wa_app_vt = (const void *)wa_app->lpVtbl;
    wa_winui_vt = (const void *)wa_winui->lpVtbl;
    vis_vt = (const void *)vis->lpVtbl;
    root_vt = (const void *)root->lpVtbl;
    ok( wa_app_vt->head.QueryInterface && wa_winui_vt->head.QueryInterface &&
        vis_vt->head.QueryInterface && root_vt->QueryInterface,
        "helper vtbls %p/%p/%p/%p.\n", (void *)wa_app_vt, (void *)wa_winui_vt,
        (void *)vis_vt, (void *)root_vt );

    /* Dummy WindowActivated event args: cross-object event-args arms. */
    face = (void *)0xdeadbeef;
    hr = wa_app_vt->head.QueryInterface( wa_app, &IID_IWindowActivatedEventArgs_app, &face );
    ok( hr == S_OK && face == (void *)wa_app, "wa app self arm hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = wa_app_vt->head.QueryInterface( wa_app, &IID_IWindowActivatedEventArgs_winui3, &face );
    ok( hr == S_OK && face == (void *)wa_winui, "wa app winui arm hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = wa_winui_vt->head.QueryInterface( wa_winui, &IID_IWindowActivatedEventArgs_winui3, &face );
    ok( hr == S_OK && face == (void *)wa_winui, "wa winui self arm hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = wa_winui_vt->head.QueryInterface( wa_winui, &IID_IWindowActivatedEventArgs_app, &face );
    ok( hr == S_OK && face == (void *)wa_app, "wa winui app arm hr %#lx face %p.\n", hr, face );
    canon = NULL;
    for (k = 0; k < 3; k++)
    {
        static const GUID *wa_canon[] = { &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject };
        face = (void *)0xdeadbeef;
        hr = wa_app_vt->head.QueryInterface( wa_app, wa_canon[k], &face );
        ok( hr == S_OK && face == (void *)wa_app, "wa canon arm %u hr %#lx face %p.\n", k, hr, face );
        if (k == 0) canon = face;
        else ok( face == canon, "wa canon arm %u %p != %p.\n", k, face, canon );
    }
    face = (void *)0xdeadbeef;
    hr = wa_app_vt->head.QueryInterface( wa_app, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "wa bogus hr %#lx face %p.\n", hr, face );
    hr = wa_app_vt->head.QueryInterface( wa_app, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "wa null-out hr %#lx.\n", hr );
    face = (void *)0xdeadbeef;
    hr = wa_app_vt->head.QueryInterface( wa_app, &IID_IReferenceTracker_wine, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
        "wa tracker arm hr %#lx face %p.\n", hr, face );
    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
    face = (void *)0xdeadbeef;
    hr = wa_app_vt->head.QueryInterface( wa_app, &IID_IReferenceTrackerTarget_t, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "wa tracker target hr %#lx face %p.\n", hr, face );
    add1 = wa_app_vt->head.AddRef( (void *)wa_app );
    add2 = wa_app_vt->head.AddRef( (void *)wa_app );
    rel_one = wa_app_vt->head.Release( (void *)wa_app );
    rel_two = wa_app_vt->head.Release( (void *)wa_app );
    ok( add1 == 2 && add2 == 2 && rel_one == 1 && rel_two == 1,
        "wa fixed refs %lu/%lu/%lu/%lu.\n", add1, add2, rel_one, rel_two );
    cnt = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = wa_app_vt->head.GetIids( (void *)wa_app, &cnt, &iids );
    ok( hr == S_OK && cnt == 2 && iids && !memcmp( &iids[0], &IID_IWindowActivatedEventArgs_winui3, sizeof(GUID) ) &&
        !memcmp( &iids[1], &IID_IWindowActivatedEventArgs_app, sizeof(GUID) ),
        "wa GetIids hr %#lx cnt %lu iids %p.\n", hr, cnt, (void *)iids );
    if (iids && iids != (IID *)0xdeadbeef) CoTaskMemFree( iids );
    rcn = NULL;
    hr = wa_app_vt->head.GetRuntimeClassName( (void *)wa_app, &rcn );
    rcnraw = rcn ? WindowsGetStringRawBuffer( rcn, NULL ) : NULL;
    ok( hr == S_OK && rcnraw && !wcscmp( rcnraw, L"Windows.UI.Core.WindowActivatedEventArgs" ),
        "wa app RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( rcnraw ) );
    if (rcn) WindowsDeleteString( rcn );
    rcn = NULL;
    hr = wa_winui_vt->head.GetRuntimeClassName( (void *)wa_winui, &rcn );
    rcnraw = rcn ? WindowsGetStringRawBuffer( rcn, NULL ) : NULL;
    ok( hr == S_OK && rcnraw && !wcscmp( rcnraw, L"Microsoft.UI.Xaml.WindowActivatedEventArgs" ),
        "wa winui RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( rcnraw ) );
    if (rcn) WindowsDeleteString( rcn );
    lvl = (TrustLevel)-1;
    hr = wa_app_vt->head.GetTrustLevel( (void *)wa_app, &lvl );
    ok( hr == S_OK && lvl == BaseTrust, "wa TL hr %#lx lvl %d.\n", hr, lvl );
    state = -1; flag = TRUE;
    hr = wa_app_vt->get_WindowActivationState( (void *)wa_app, &state );
    ok( hr == S_OK && state == 0 && wa_app_vt->get_Handled( (void *)wa_app, &flag ) == S_OK && flag == FALSE &&
        wa_app_vt->put_Handled( (void *)wa_app, TRUE ) == S_OK,
        "wa app slots hr %#lx state %d handled %d.\n", hr, state, flag );
    state = -1; flag = TRUE;
    hr = wa_winui_vt->get_Handled( (void *)wa_winui, &flag );
    ok( hr == S_OK && flag == FALSE && wa_winui_vt->put_Handled( (void *)wa_winui, TRUE ) == S_OK &&
        wa_winui_vt->get_WindowActivationState( (void *)wa_winui, &state ) == S_OK && state == 0,
        "wa winui slots hr %#lx state %d handled %d.\n", hr, state, flag );

    /* Dummy WindowVisibilityChanged event args. */
    for (k = 0; k < 5; k++)
    {
        static const GUID *vis_arms[] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject,
            &IID_IWindowVisibilityChangedEventArgs_winui3, &IID_IVisibilityChangedEventArgs_app,
        };
        face = (void *)0xdeadbeef;
        hr = vis_vt->head.QueryInterface( (void *)vis, vis_arms[k], &face );
        ok( hr == S_OK && face == (void *)vis, "vis arm %u hr %#lx face %p vis %p.\n", k, hr, face, vis );
    }
    face = (void *)0xdeadbeef;
    hr = vis_vt->head.QueryInterface( (void *)vis, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "vis bogus hr %#lx face %p.\n", hr, face );
    add1 = vis_vt->head.AddRef( (void *)vis );
    add2 = vis_vt->head.AddRef( (void *)vis );
    rel_one = vis_vt->head.Release( (void *)vis );
    rel_two = vis_vt->head.Release( (void *)vis );
    ok( add1 == 2 && add2 == 2 && rel_one == 1 && rel_two == 1,
        "vis fixed refs %lu/%lu/%lu/%lu.\n", add1, add2, rel_one, rel_two );
    cnt = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vis_vt->head.GetIids( (void *)vis, &cnt, &iids );
    ok( hr == S_OK && cnt == 2 && iids &&
        !memcmp( &iids[0], &IID_IWindowVisibilityChangedEventArgs_winui3, sizeof(GUID) ) &&
        !memcmp( &iids[1], &IID_IVisibilityChangedEventArgs_app, sizeof(GUID) ),
        "vis GetIids hr %#lx cnt %lu iids %p.\n", hr, cnt, (void *)iids );
    if (iids && iids != (IID *)0xdeadbeef) CoTaskMemFree( iids );
    rcn = NULL;
    hr = vis_vt->head.GetRuntimeClassName( (void *)vis, &rcn );
    rcnraw = rcn ? WindowsGetStringRawBuffer( rcn, NULL ) : NULL;
    ok( hr == S_OK && rcnraw && !wcscmp( rcnraw, L"Microsoft.UI.Xaml.WindowVisibilityChangedEventArgs" ),
        "vis RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( rcnraw ) );
    if (rcn) WindowsDeleteString( rcn );
    lvl = (TrustLevel)-1; flag = TRUE;
    hr = vis_vt->get_Handled( (void *)vis, &flag );
    ok( hr == S_OK && flag == FALSE && vis_vt->put_Handled( (void *)vis, TRUE ) == S_OK &&
        vis_vt->get_Visible( (void *)vis, &flag ) == S_OK && flag == TRUE &&
        vis_vt->head.GetTrustLevel( (void *)vis, &lvl ) == S_OK && lvl == BaseTrust,
        "vis slots/TL hr %#lx lvl %d flag %d.\n", hr, lvl, flag );

    /* XamlRoot native singleton: IUnknown/IXamlRootNative only. */
    face = (void *)0xdeadbeef;
    hr = root_vt->QueryInterface( (void *)root, &IID_IUnknown, &face );
    ok( hr == S_OK && face == (void *)root, "root IUnknown hr %#lx face %p.\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = root_vt->QueryInterface( (void *)root, &IID_IXamlRootNative_t, &face );
    ok( hr == S_OK && face == (void *)root, "root native hr %#lx face %p.\n", hr, face );
    for (k = 0; k < 3; k++)
    {
        static const GUID *root_rejects[] = { &IID_IInspectable, &IID_IAgileObject, &IID_IReferenceTracker_wine };
        face = (void *)0xdeadbeef;
        hr = root_vt->QueryInterface( (void *)root, root_rejects[k], &face );
        ok( hr == E_NOINTERFACE && face == NULL, "root reject %u hr %#lx face %p.\n", k, hr, face );
    }
    face = (void *)0xdeadbeef;
    hr = root_vt->QueryInterface( (void *)root, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "root bogus hr %#lx face %p.\n", hr, face );
    hr = root_vt->QueryInterface( (void *)root, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "root null-out hr %#lx.\n", hr );
    add1 = root_vt->AddRef( (void *)root );
    add2 = root_vt->AddRef( (void *)root );
    rel_one = root_vt->Release( (void *)root );
    rel_two = root_vt->Release( (void *)root );
    ok( add1 == 2 && add2 == 2 && rel_one == 1 && rel_two == 1,
        "root fixed refs %lu/%lu/%lu/%lu.\n", add1, add2, rel_one, rel_two );
    hwnd = (HWND)0xdeadbeef;
    hr = root_vt->GetHostWindow( (void *)root, &hwnd );
    ok( hr == S_OK && hwnd != (HWND)0xdeadbeef, "root GetHostWindow hr %#lx hwnd %p.\n", hr, hwnd );

    /* Main window stays custom QI/refcount; its weak helper runs on the
     * shared D1 kernel core. */
    hr = WindowsCreateString( L"Windows.UI.Xaml.Window", 22, &cls );
    ok( hr == S_OK, "Window class string hr %#lx.\n", hr );
    hr = RoGetActivationFactory( cls, &IID_IActivationFactory, (void **)&waf );
    WindowsDeleteString( cls );
    ok( hr == S_OK && waf != NULL, "Window factory hr %#lx waf %p.\n", hr, waf );
    if (SUCCEEDED( hr ) && waf)
    {
        hr = IActivationFactory_ActivateInstance( waf, &win );
        IActivationFactory_Release( waf );
        ok( hr == S_OK && win != NULL, "Window ActivateInstance hr %#lx win %p.\n", hr, win );
    }
    if (win)
    {
        const struct test_weak_src_vtbl *src_vt;
        const struct test_weak_ref_vtbl *wr_vt;
        void *src = (void *)0xdeadbeef, *wr = (void *)0xdeadbeef, *resolved = (void *)0xdeadbeef;

        winst = (const struct simple_iface *)win;
        wvt = (const void *)winst->lpVtbl;
        ok( wvt && wvt->QueryInterface && wvt->Release, "window vtbl %p.\n", (void *)wvt );

        canon = NULL;
        for (k = 0; k < 3; k++)
        {
            static const GUID *win_canon[] = { &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject };
            face = (void *)0xdeadbeef;
            hr = wvt->QueryInterface( win, win_canon[k], &face );
            ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
                "window canon arm %u hr %#lx face %p.\n", k, hr, face );
            if (k == 0) canon = face;
            else ok( face == canon, "window canon arm %u %p != %p.\n", k, face, canon );
            if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) wvt->Release( face );
        }
        face = (void *)0xdeadbeef;
        hr = wvt->QueryInterface( win, &IID_IReferenceTracker_wine, &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
            "window tracker arm hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
        face = (void *)0xdeadbeef;
        hr = wvt->QueryInterface( win, &IID_IReferenceTrackerTarget_t, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "window tracker target hr %#lx face %p.\n", hr, face );

        {
            const struct test_priv_vtbl *priv_vt;
            face = (void *)0xdeadbeef;
            hr = wvt->QueryInterface( win, &IID_IWindowPrivate_t, &face );
            ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
                "window private QI hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
            {
                priv_vt = *(const struct test_priv_vtbl * const *)face;
                flag = TRUE;
                hr = priv_vt->get_TransparentBackground( face, &flag );
                ok( hr == S_OK && flag == FALSE, "window private transparent hr %#lx flag %d.\n", hr, flag );
                priv_vt->head.Release( face );
            }
        }

        face = (void *)0xdeadbeef;
        hr = wvt->QueryInterface( win, &IID_IWeakReferenceSource_t, &src );
        ok( hr == S_OK && src != NULL && src != (void *)0xdeadbeef,
            "window weak source QI hr %#lx src %p.\n", hr, src );
        if (SUCCEEDED( hr ) && src && src != (void *)0xdeadbeef)
        {
            src_vt = *(const struct test_weak_src_vtbl * const *)src;
            wr = (void *)0xdeadbeef;
            hr = src_vt->GetWeakReference( src, &wr );
            ok( hr == S_OK && wr != NULL && wr != (void *)0xdeadbeef && wr != src,
                "window GetWeakReference hr %#lx wr %p.\n", hr, wr );
            if (SUCCEEDED( hr ) && wr && wr != (void *)0xdeadbeef)
            {
                wr_vt = *(const struct test_weak_ref_vtbl * const *)wr;
                for (k = 0; k < 2; k++)
                {
                    static const GUID *wr_arms[] = { &IID_IUnknown, &IID_IWeakReference_t };
                    face = (void *)0xdeadbeef;
                    hr = wr_vt->QueryInterface( wr, wr_arms[k], &face );
                    ok( hr == S_OK && face == wr, "wr arm %u hr %#lx face %p wr %p.\n", k, hr, face, wr );
                }
                face = (void *)0xdeadbeef;
                hr = wr_vt->QueryInterface( wr, &IID_IAgileObject, &face );
                ok( hr == S_OK && face == wr, "wr agile hr %#lx face %p wr %p.\n", hr, face, wr );
                face = (void *)0xdeadbeef;
                hr = wr_vt->QueryInterface( wr, &IID_IInspectable, &face );
                ok( hr == E_NOINTERFACE && face == NULL, "wr inspectable reject hr %#lx face %p.\n", hr, face );
                face = (void *)0xdeadbeef;
                hr = wr_vt->QueryInterface( wr, &bogus_iid, &face );
                ok( hr == E_NOINTERFACE && face == NULL, "wr bogus hr %#lx face %p.\n", hr, face );
                hr = wr_vt->QueryInterface( wr, &IID_IUnknown, NULL );
                ok( hr == E_POINTER, "wr null-out hr %#lx.\n", hr );
                add1 = wr_vt->AddRef( wr );
                add2 = wr_vt->AddRef( wr );
                rel_one = wr_vt->Release( wr );
                rel_two = wr_vt->Release( wr );
                ok( add1 == 2 && add2 == 2 && rel_one == 1 && rel_two == 1,
                    "wr fixed refs %lu/%lu/%lu/%lu.\n", add1, add2, rel_one, rel_two );
                hr = wr_vt->Resolve( wr, &IID_IUnknown, &resolved );
                ok( hr == S_OK && resolved != NULL && resolved != (void *)0xdeadbeef && resolved != wr,
                    "wr Resolve IUnknown hr %#lx out %p.\n", hr, resolved );
                if (SUCCEEDED( hr ) && resolved && resolved != (void *)0xdeadbeef)
                    wvt->Release( resolved );
                hr = wr_vt->Resolve( wr, &IID_IUnknown, NULL );
                ok( hr == E_POINTER, "wr Resolve null-out hr %#lx.\n", hr );
            }
            src_vt->Release( src );
        }
        wvt->Release( win );
    }
}

/* Phase A4c: main.c factories/statics/inner event args run through
 * winrt_object.h flat cores.  Pins the per-class faces, fixed 2/1 singleton
 * refs, factory_rt tracker shims, GetIids/RCN/TL quirks and the dynamic
 * PCEA/NCCEA inner/outer aggregation paths. */
static void test_WinrtCoreMainFactories(void)
{
    static const GUID IID_IPropertyMetadata_UWP =
        { 0x814ef30d, 0x8d18, 0x448a, { 0x86, 0x44, 0xf2, 0xcb, 0x51, 0xe7, 0x03, 0x80 } };
    static const GUID IID_IPropertyMetadata_WinUI =
        { 0xb3644425, 0x9464, 0x5434, { 0xb0, 0xae, 0xaf, 0xf8, 0xd3, 0x15, 0x9f, 0xe1 } };
    static const GUID IID_IPropertyMetadataFactory_UWP =
        { 0xc1b81cc0, 0x57cd, 0x4f2f, { 0xb0, 0xa9, 0xe1, 0x80, 0x1b, 0x28, 0xf7, 0x6b } };
    static const GUID IID_IPropertyMetadataFactory_WinUI =
        { 0x9f420906, 0x111a, 0x5465, { 0x91, 0xee, 0xbe, 0xd1, 0x4b, 0x3e, 0x7f, 0xec } };
    static const GUID IID_IPropertyMetadataStatics_UWP =
        { 0x3b01077a, 0x6e06, 0x45e9, { 0x8b, 0x5c, 0xaf, 0x24, 0x34, 0x58, 0xc0, 0x62 } };
    static const GUID IID_IPropertyMetadataStatics_WinUI =
        { 0x37b8add4, 0x7a4a, 0x5cf7, { 0xa1, 0x74, 0x23, 0x51, 0x82, 0xcd, 0x08, 0x2e } };
    static const GUID IID_IDependencyPropertyStatics_UWP =
        { 0x49e5f28f, 0x8259, 0x4d5c, { 0xaa, 0xe0, 0x83, 0xd5, 0x6d, 0xbb, 0x68, 0xd9 } };
    static const GUID IID_IDependencyPropertyStatics_WinUI =
        { 0x61ddc651, 0x0383, 0x5d6f, { 0x98, 0xce, 0x5c, 0x04, 0x6a, 0xaa, 0xaa, 0x8f } };
    static const GUID IID_ICollectionViewSource =
        { 0xa45e3b3a, 0xf31e, 0x5bbb, { 0x8a, 0x7c, 0x70, 0xcf, 0x5c, 0x64, 0xbc, 0x3f } };
    static const GUID IID_ICollectionViewSourceStatics =
        { 0xe282f10f, 0xd4b1, 0x5769, { 0x8a, 0x11, 0x30, 0xf7, 0x39, 0xe6, 0x11, 0x3b } };
    static const GUID IID_IXamlMetadataProvider_WinUI =
        { 0xa96251f0, 0x2214, 0x5d53, { 0x87, 0x46, 0xce, 0x99, 0xa2, 0x59, 0x3c, 0xd7 } };
    static const GUID IID_IPropertyPath_UWP =
        { 0x300e5d8a, 0x1ff3, 0x4d2c, { 0x95, 0xec, 0x27, 0xf8, 0x1d, 0xeb, 0xac, 0xb8 } };
    static const GUID IID_IPropertyPath =
        { 0x8b0712f6, 0x9e57, 0x53b0, { 0x80, 0xb1, 0x96, 0x6a, 0x79, 0xf6, 0x0b, 0x96 } };
    static const GUID IID_IPropertyPathFactory =
        { 0x08a8ccab, 0x7ff8, 0x5cec, { 0xbd, 0x3c, 0x72, 0xc9, 0x88, 0x04, 0xd9, 0x89 } };
    static const GUID IID_IPropertyPathFactory_UWP =
        { 0x4e4cdf99, 0x9826, 0x4e56, { 0x84, 0x7c, 0xca, 0x05, 0x5f, 0x16, 0x29, 0x05 } };
    static const GUID IID_IPropertyChangedEventArgsFactory =
        { 0x6dcc9c03, 0xe0c7, 0x4eee, { 0x8e, 0xa9, 0x37, 0xe3, 0x40, 0x6e, 0xeb, 0x1c } };
    static const GUID IID_IPropertyChangedEventArgsFactory_WinUI =
        { 0x7c0c27a8, 0x0b41, 0x5070, { 0xb1, 0x60, 0xfc, 0x9a, 0xe9, 0x60, 0xa3, 0x6c } };
    static const GUID IID_IPropertyChangedEventArgs_UWP =
        { 0x4f33a9a0, 0x5cf4, 0x47a4, { 0xb1, 0x6f, 0xd7, 0xfa, 0xaf, 0x17, 0x45, 0x7e } };
    static const GUID IID_IPropertyChangedEventArgs_WinUI =
        { 0x63d0c952, 0x396b, 0x54f4, { 0xaf, 0x8c, 0xba, 0x87, 0x24, 0xa4, 0x27, 0xbf } };
    static const GUID IID_INotifyCollectionChangedEventArgs_UWP =
        { 0x4cf68d33, 0xe3f2, 0x4964, { 0xb8, 0x5e, 0x94, 0x5b, 0x4f, 0x7e, 0x2f, 0x21 } };
    static const GUID IID_INotifyCollectionChangedEventArgs_WinUI =
        { 0xda049ff2, 0xd2e0, 0x5fe8, { 0x8c, 0x7b, 0xf8, 0x7f, 0x26, 0x06, 0x0b, 0x6f } };
    static const GUID IID_INotifyCollectionChangedEventArgsFactory_UWP =
        { 0xb30c3e3a, 0xdf8d, 0x44a5, { 0x9a, 0x38, 0x7a, 0xc0, 0xd0, 0x8c, 0xe6, 0x3d } };
    static const GUID IID_INotifyCollectionChangedEventArgsFactory_WinUI =
        { 0x5108eba4, 0x4892, 0x5a20, { 0x83, 0x74, 0xa9, 0x68, 0x15, 0xe0, 0xfd, 0x27 } };
    static const GUID IID_IReferenceTrackerTarget_UWP =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID IID_IReferenceTrackerTarget_UWP2 =
        { 0x64e71ddf, 0x2424, 0x4ec5, { 0x86, 0x27, 0x15, 0x05, 0x08, 0x96, 0xd9, 0xb6 } };
    static const GUID bogus_iid_m =
        { 0x41b8f22e, 0x7d50, 0x4a9c, { 0xa2, 0x11, 0x5e, 0x63, 0xc9, 0x34, 0x08, 0x77 } };
    static const GUID *const canonical_arms[] =
    {
        &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory,
    };
    struct test_main_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    struct test_main_act_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *ActivateInstance)( void *, IInspectable ** );
    };
    struct test_main_pcea_create_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *CreateInstance)( void *, HSTRING, void *, void **, void ** );
    };
    struct test_main_pp_create_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *CreateInstance)( void *, HSTRING, void ** );
    };
    struct test_main_nccea_create_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *CreateInstanceWithAllParameters)( void *, INT32, IUnknown *, IUnknown *,
                                                           INT32, INT32, IInspectable *,
                                                           IInspectable **, void ** );
    };
    struct test_main_pcea_value_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *get_PropertyName)( void *, HSTRING * );
    };
    struct test_main_pp_value_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *get_Path)( void *, HSTRING * );
    };
    struct test_main_nccea_value_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *get_Action)( void *, INT32 * );
        HRESULT (WINAPI *get_NewItems)( void *, void ** );
        HRESULT (WINAPI *get_OldItems)( void *, void ** );
        HRESULT (WINAPI *get_NewStartingIndex)( void *, INT32 * );
        HRESULT (WINAPI *get_OldStartingIndex)( void *, INT32 * );
    };
    struct test_main_tracker_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *ConnectFromTrackerSource)( void * );
        HRESULT (WINAPI *DisconnectFromTrackerSource)( void * );
        HRESULT (WINAPI *FindTrackerTargets)( void *, void ** );
        HRESULT (WINAPI *GetReferenceTrackerManager)( void *, void ** );
        HRESULT (WINAPI *AddRefFromTrackerSource)( void * );
        HRESULT (WINAPI *ReleaseFromTrackerSource)( void * );
        HRESULT (WINAPI *PegFromTrackerSource)( void * );
    };
    IActivationFactory *af = NULL, *af_alias = NULL;
    void *face = NULL, *factory_face = NULL, *statics_face = NULL, *tracker_face = NULL;
    void *back = NULL, *tgt = NULL, *mgr = NULL;
    const struct test_main_vtbl *vt = NULL, *fvt = NULL, *svt = NULL, *ivt = NULL, *ovt = NULL;
    const struct test_main_tracker_vtbl *rvt = NULL;
    ULONG count, added1, added2, rel1, rel2;
    IID *iids;
    HSTRING str = NULL, name = NULL;
    TrustLevel level;
    unsigned int i;
    HRESULT hr;

    /* ---- A4c token table / factory_rt / metadata / dependency property ---- */
    hr = test_main_get_factory( L"Windows.UI.Xaml.MainFactoryNonexistent", &af );
    ok( hr == S_OK && af != NULL, "unknown main class dynamic factory hr %#lx af %p.\n", hr, (void *)af );
    if (af) IUnknown_Release( (IUnknown *)af );
    af = NULL;

    hr = test_main_get_factory( L"Windows.UI.Xaml.PropertyMetadata", &af );
    ok( hr == S_OK && af != NULL, "pm factory hr %#lx af %p.\n", hr, (void *)af );
    if (SUCCEEDED(hr) && af)
    {
        const struct test_main_act_vtbl *pm_act_vt;
        IInspectable *inst = (void *)0xdeadbeef, *meta_face = NULL;

        vt = *(const struct test_main_vtbl * const *)af;
        pm_act_vt = *(const struct test_main_act_vtbl * const *)af;
        for (i = 0; i < ARRAY_SIZE(canonical_arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( af, canonical_arms[i], &face );
            ok( hr == S_OK && face == (void *)af, "pm canonical arm %u hr %#lx face %p af %p.\n",
                i, hr, face, (void *)af );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
        factory_face = statics_face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IPropertyMetadataFactory_UWP, &factory_face );
        ok( hr == S_OK && factory_face != NULL && factory_face != (void *)0xdeadbeef &&
            factory_face != (void *)af, "pm factory face hr %#lx face %p.\n", hr, factory_face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IPropertyMetadataFactory_WinUI, &face );
        ok( hr == S_OK && face == factory_face, "pm factory WinUI alias hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED(hr)) vt->Release( face );
        hr = vt->QueryInterface( af, &IID_IPropertyMetadataStatics_UWP, &statics_face );
        ok( hr == S_OK && statics_face != NULL && statics_face != (void *)0xdeadbeef &&
            statics_face != (void *)af && statics_face != factory_face,
            "pm statics face hr %#lx face %p.\n", hr, statics_face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IPropertyMetadataStatics_WinUI, &face );
        ok( hr == S_OK && face == statics_face, "pm statics WinUI alias hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED(hr)) vt->Release( face );
        if (factory_face && factory_face != (void *)0xdeadbeef)
        {
            fvt = *(const struct test_main_vtbl * const *)factory_face;
            face = (void *)0xdeadbeef;
            hr = fvt->QueryInterface( factory_face, &IID_IActivationFactory, &face );
            ok( hr == S_OK && face == (void *)af, "pm factory->activation hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
            added1 = fvt->AddRef( factory_face ); rel1 = fvt->Release( factory_face );
            ok( added1 == 2 && rel1 == 1, "pm factory face refs %lu/%lu.\n", added1, rel1 );
        }
        if (statics_face && statics_face != (void *)0xdeadbeef)
        {
            svt = *(const struct test_main_vtbl * const *)statics_face;
            face = (void *)0xdeadbeef;
            hr = svt->QueryInterface( statics_face, &IID_IUnknown, &face );
            ok( hr == S_OK && face == (void *)af, "pm statics->IUnknown hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
            added1 = svt->AddRef( statics_face ); rel1 = svt->Release( statics_face );
            ok( added1 == 2 && rel1 == 1, "pm statics face refs %lu/%lu.\n", added1, rel1 );
            count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
            hr = svt->GetIids( statics_face, &count, &iids );
            ok( hr == S_OK && count == 0 && iids == NULL, "pm statics GetIids hr %#lx.\n", hr );
            name = NULL;
            hr = svt->GetRuntimeClassName( statics_face, &name );
            ok( hr == S_OK && name != NULL, "pm statics RCN hr %#lx.\n", hr );
            if (name) WindowsDeleteString( name );
        }
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &bogus_iid_m, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "pm unknown QI hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTrackerTarget_UWP2, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "pm tracker target decline hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTracker_wine, &tracker_face );
        ok( hr == S_OK && tracker_face != NULL && tracker_face != (void *)0xdeadbeef,
            "pm tracker arm hr %#lx face %p.\n", hr, tracker_face );
        if (SUCCEEDED(hr) && tracker_face && tracker_face != (void *)0xdeadbeef)
        {
            rvt = *(const struct test_main_tracker_vtbl * const *)tracker_face;
            back = (void *)0xdeadbeef;
            hr = rvt->QueryInterface( tracker_face, &IID_IReferenceTracker_wine, &back );
            ok( hr == S_OK && back == tracker_face, "pm rt self tracker QI hr %#lx back %p.\n", hr, back );
            if (SUCCEEDED(hr)) rvt->Release( back );
            face = (void *)0xdeadbeef;
            hr = rvt->QueryInterface( tracker_face, &IID_IActivationFactory, &face );
            ok( hr == S_OK && face == (void *)af, "pm rt->activation QI hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
            face = (void *)0xdeadbeef;
            hr = rvt->QueryInterface( tracker_face, &IID_IPropertyMetadataStatics_UWP, &face );
            ok( hr == S_OK && face == statics_face, "pm rt->statics QI hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
            added1 = rvt->AddRef( tracker_face ); rel1 = rvt->Release( tracker_face );
            ok( added1 == 2 && rel1 == 1, "pm rt refs %lu/%lu.\n", added1, rel1 );
            ok( rvt->ConnectFromTrackerSource( tracker_face ) == S_OK, "pm rt ConnectFromTrackerSource.\n" );
            ok( rvt->DisconnectFromTrackerSource( tracker_face ) == S_OK, "pm rt DisconnectFromTrackerSource.\n" );
            tgt = (void *)0xdeadbeef;
            hr = rvt->FindTrackerTargets( tracker_face, &tgt );
            ok( hr == S_OK && tgt == NULL, "pm rt FindTrackerTargets hr %#lx tgt %p.\n", hr, tgt );
            mgr = (void *)0xdeadbeef;
            hr = rvt->GetReferenceTrackerManager( tracker_face, &mgr );
            ok( hr == E_NOTIMPL && mgr == NULL, "pm rt GetReferenceTrackerManager hr %#lx.\n", hr );
            ok( rvt->AddRefFromTrackerSource( tracker_face ) == S_OK &&
                rvt->ReleaseFromTrackerSource( tracker_face ) == S_OK &&
                rvt->PegFromTrackerSource( tracker_face ) == S_OK,
                "pm rt tracker source methods.\n" );
            rvt->Release( tracker_face );
        }
        added1 = vt->AddRef( af ); added2 = vt->AddRef( af );
        rel1 = vt->Release( af ); rel2 = vt->Release( af );
        ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
            "pm fixed refs AddRef %lu/%lu Release %lu/%lu.\n", added1, added2, rel1, rel2 );
        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = vt->GetIids( af, &count, &iids );
        ok( hr == S_OK && count == 0 && iids == NULL, "pm GetIids hr %#lx count %lu.\n", hr, count );
        name = NULL;
        hr = vt->GetRuntimeClassName( af, &name );
        ok( hr == S_OK && name != NULL &&
            !wcscmp( WindowsGetStringRawBuffer( name, NULL ), L"Windows.UI.Xaml.PropertyMetadata" ),
            "pm RCN hr %#lx.\n", hr );
        if (name) WindowsDeleteString( name );
        level = 0xdeadbeef;
        hr = vt->GetTrustLevel( af, &level );
        ok( hr == S_OK && level == BaseTrust, "pm TL hr %#lx level %d.\n", hr, level );
        hr = vt->QueryInterface( af, &IID_IUnknown, NULL );
        ok( hr == E_POINTER, "pm null-out QI hr %#lx.\n", hr );
        inst = (void *)0xdeadbeef;
        hr = pm_act_vt->ActivateInstance( af, &inst );
        ok( hr == S_OK && inst != NULL && inst != (void *)0xdeadbeef,
            "pm ActivateInstance hr %#lx inst %p.\n", hr, inst );
        if (SUCCEEDED(hr) && inst && inst != (void *)0xdeadbeef)
        {
            meta_face = NULL;
            hr = IInspectable_QueryInterface( inst, &IID_IPropertyMetadata_UWP, (void **)&meta_face );
            ok( hr == S_OK && meta_face != NULL, "pm instance QI IPropertyMetadata hr %#lx.\n", hr );
            if (SUCCEEDED(hr) && meta_face) IInspectable_Release( meta_face );
            meta_face = NULL;
            hr = IInspectable_QueryInterface( inst, &IID_IPropertyMetadata_WinUI, (void **)&meta_face );
            ok( hr == S_OK && meta_face != NULL, "pm instance QI WinUI hr %#lx.\n", hr );
            if (SUCCEEDED(hr) && meta_face) IInspectable_Release( meta_face );
            IInspectable_Release( inst );
        }
        hr = test_main_get_factory( L"Microsoft.UI.Xaml.PropertyMetadata", &af_alias );
        ok( hr == S_OK && af_alias == af, "pm MS alias hr %#lx af %p alias %p.\n",
            hr, (void *)af, (void *)af_alias );
        if (SUCCEEDED(hr) && af_alias) vt->Release( af_alias );
        vt->Release( af );
        af = NULL;
    }

    /* DependencyProperty factory */
    hr = test_main_get_factory( L"Windows.UI.Xaml.DependencyProperty", &af );
    ok( hr == S_OK && af != NULL, "dp factory hr %#lx af %p.\n", hr, (void *)af );
    if (SUCCEEDED(hr) && af)
    {
        const struct test_main_act_vtbl *dp_avt;
        IInspectable *inst = (void *)0xdeadbeef;

        vt = *(const struct test_main_vtbl * const *)af;
        dp_avt = *(const struct test_main_act_vtbl * const *)af;
        for (i = 0; i < ARRAY_SIZE(canonical_arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( af, canonical_arms[i], &face );
            ok( hr == S_OK && face == (void *)af, "dp canonical arm %u hr %#lx face %p.\n",
                i, hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
        statics_face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IDependencyPropertyStatics_UWP, &statics_face );
        ok( hr == S_OK && statics_face != NULL && statics_face != (void *)0xdeadbeef &&
            statics_face != (void *)af, "dp statics face hr %#lx face %p.\n", hr, statics_face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IDependencyPropertyStatics_WinUI, &face );
        ok( hr == S_OK && face == statics_face, "dp statics WinUI alias hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED(hr)) vt->Release( face );
        if (statics_face && statics_face != (void *)0xdeadbeef)
        {
            svt = *(const struct test_main_vtbl * const *)statics_face;
            face = (void *)0xdeadbeef;
            hr = svt->QueryInterface( statics_face, &IID_IUnknown, &face );
            ok( hr == S_OK && face == (void *)af, "dp statics->IUnknown hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
            added1 = svt->AddRef( statics_face ); rel1 = svt->Release( statics_face );
            ok( added1 == 2 && rel1 == 1, "dp statics refs %lu/%lu.\n", added1, rel1 );
        }
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &bogus_iid_m, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "dp unknown QI hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTrackerTarget_UWP, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "dp tracker target decline hr %#lx face %p.\n", hr, face );
        tracker_face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTracker_wine, &tracker_face );
        ok( hr == S_OK && tracker_face != NULL && tracker_face != (void *)0xdeadbeef,
            "dp tracker arm hr %#lx face %p.\n", hr, tracker_face );
        if (SUCCEEDED(hr) && tracker_face && tracker_face != (void *)0xdeadbeef)
        {
            rvt = *(const struct test_main_tracker_vtbl * const *)tracker_face;
            face = (void *)0xdeadbeef;
            hr = rvt->QueryInterface( tracker_face, &IID_IDependencyPropertyStatics_UWP, &face );
            ok( hr == S_OK && face == statics_face, "dp rt->statics QI hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
            added1 = rvt->AddRef( tracker_face ); rel1 = rvt->Release( tracker_face );
            ok( added1 == 2 && rel1 == 1, "dp rt refs %lu/%lu.\n", added1, rel1 );
            tgt = (void *)0xdeadbeef;
            hr = rvt->FindTrackerTargets( tracker_face, &tgt );
            ok( hr == S_OK && tgt == NULL, "dp rt FindTrackerTargets hr %#lx tgt %p.\n", hr, tgt );
            mgr = (void *)0xdeadbeef;
            hr = rvt->GetReferenceTrackerManager( tracker_face, &mgr );
            ok( hr == E_NOTIMPL && mgr == NULL, "dp rt GetReferenceTrackerManager hr %#lx.\n", hr );
            rvt->Release( tracker_face );
        }
        added1 = vt->AddRef( af ); added2 = vt->AddRef( af );
        rel1 = vt->Release( af ); rel2 = vt->Release( af );
        ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
            "dp fixed refs AddRef %lu/%lu Release %lu/%lu.\n", added1, added2, rel1, rel2 );
        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = vt->GetIids( af, &count, &iids );
        ok( hr == S_OK && count == 0 && iids == NULL, "dp GetIids hr %#lx count %lu.\n", hr, count );
        name = NULL;
        hr = vt->GetRuntimeClassName( af, &name );
        ok( hr == S_OK && name != NULL &&
            !wcscmp( WindowsGetStringRawBuffer( name, NULL ), L"Microsoft.UI.Xaml.DependencyProperty" ),
            "dp RCN hr %#lx.\n", hr );
        if (name) WindowsDeleteString( name );
        level = 0xdeadbeef;
        hr = vt->GetTrustLevel( af, &level );
        ok( hr == S_OK && level == BaseTrust, "dp TL hr %#lx level %d.\n", hr, level );
        hr = vt->QueryInterface( af, &IID_IUnknown, NULL );
        ok( hr == E_POINTER, "dp null-out QI hr %#lx.\n", hr );
        inst = (void *)0xdeadbeef;
        hr = dp_avt->ActivateInstance( af, &inst );
        ok( hr == E_NOTIMPL && inst == (void *)0xdeadbeef,
            "dp ActivateInstance hr %#lx inst %p.\n", hr, inst );
        hr = test_main_get_factory( L"Microsoft.UI.Xaml.DependencyProperty", &af_alias );
        ok( hr == S_OK && af_alias == af, "dp MS alias hr %#lx af %p alias %p.\n",
            hr, (void *)af, (void *)af_alias );
        if (SUCCEEDED(hr) && af_alias) vt->Release( af_alias );
        vt->Release( af );
        af = NULL;
    }

    /* CollectionViewSource factory */
    hr = test_main_get_factory( L"Windows.UI.Xaml.Data.CollectionViewSource", &af );
    ok( hr == S_OK && af != NULL, "cvs factory hr %#lx af %p.\n", hr, (void *)af );
    if (SUCCEEDED(hr) && af)
    {
        const struct test_main_act_vtbl *cvs_avt;
        IInspectable *inst = (void *)0xdeadbeef;

        vt = *(const struct test_main_vtbl * const *)af;
        cvs_avt = *(const struct test_main_act_vtbl * const *)af;
        for (i = 0; i < ARRAY_SIZE(canonical_arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( af, canonical_arms[i], &face );
            ok( hr == S_OK && face == (void *)af, "cvs canonical arm %u hr %#lx face %p.\n",
                i, hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
        statics_face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_ICollectionViewSourceStatics, &statics_face );
        ok( hr == S_OK && statics_face != NULL && statics_face != (void *)0xdeadbeef &&
            statics_face != (void *)af, "cvs statics face hr %#lx face %p.\n", hr, statics_face );
        if (statics_face && statics_face != (void *)0xdeadbeef)
        {
            svt = *(const struct test_main_vtbl * const *)statics_face;
            face = (void *)0xdeadbeef;
            hr = svt->QueryInterface( statics_face, &IID_IUnknown, &face );
            ok( hr == S_OK && face == (void *)af, "cvs statics->IUnknown hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
            face = (void *)0xdeadbeef;
            hr = svt->QueryInterface( statics_face, &IID_ICollectionViewSourceStatics, &face );
            ok( hr == S_OK && face == statics_face, "cvs statics self-QI hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
            added1 = svt->AddRef( statics_face ); rel1 = svt->Release( statics_face );
            ok( added1 == 2 && rel1 == 1, "cvs statics refs %lu/%lu.\n", added1, rel1 );
            count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
            hr = svt->GetIids( statics_face, &count, &iids );
            ok( hr == S_OK && count == 0 && iids == NULL, "cvs statics GetIids hr %#lx.\n", hr );
            name = NULL;
            hr = svt->GetRuntimeClassName( statics_face, &name );
            ok( hr == S_OK && name != NULL &&
                !wcscmp( WindowsGetStringRawBuffer( name, NULL ), L"Microsoft.UI.Xaml.Data.CollectionViewSourc" ),
                "cvs statics RCN hr %#lx.\n", hr );
            if (name) WindowsDeleteString( name );
            level = 0xdeadbeef;
            hr = svt->GetTrustLevel( statics_face, &level );
            ok( hr == S_OK && level == BaseTrust, "cvs statics TL hr %#lx level %d.\n", hr, level );
        }
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &bogus_iid_m, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "cvs unknown QI hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTracker_wine, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "cvs tracker decline hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTrackerTarget_UWP, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "cvs tracker target decline hr %#lx face %p.\n", hr, face );
        hr = vt->QueryInterface( af, &IID_IUnknown, NULL );
        ok( hr == E_POINTER, "cvs null-out QI hr %#lx.\n", hr );
        added1 = vt->AddRef( af ); added2 = vt->AddRef( af );
        rel1 = vt->Release( af ); rel2 = vt->Release( af );
        ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
            "cvs fixed refs AddRef %lu/%lu Release %lu/%lu.\n", added1, added2, rel1, rel2 );
        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = vt->GetIids( af, &count, &iids );
        ok( hr == S_OK && count == 0 && iids == NULL, "cvs GetIids hr %#lx count %lu.\n", hr, count );
        name = NULL;
        hr = vt->GetRuntimeClassName( af, &name );
        ok( hr == S_OK && name != NULL &&
            !wcscmp( WindowsGetStringRawBuffer( name, NULL ), L"Microsoft.UI.Xaml.Data.CollectionViewSourc" ),
            "cvs RCN hr %#lx.\n", hr );
        if (name) WindowsDeleteString( name );
        level = 0xdeadbeef;
        hr = vt->GetTrustLevel( af, &level );
        ok( hr == S_OK && level == BaseTrust, "cvs TL hr %#lx level %d.\n", hr, level );
        inst = (void *)0xdeadbeef;
        hr = cvs_avt->ActivateInstance( af, &inst );
        ok( hr == S_OK && inst != NULL && inst != (void *)0xdeadbeef,
            "cvs ActivateInstance hr %#lx inst %p.\n", hr, inst );
        if (SUCCEEDED(hr) && inst && inst != (void *)0xdeadbeef)
        {
            const struct test_main_vtbl *ivt2 = *(const struct test_main_vtbl * const *)(void *)inst;

            face = (void *)0xdeadbeef;
            hr = ivt2->QueryInterface( inst, &IID_ICollectionViewSource, &face );
            ok( hr == S_OK && face == (void *)inst, "cvs instance QI hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) ivt2->Release( face );
            face = (void *)0xdeadbeef;
            hr = ivt2->QueryInterface( inst, &bogus_iid_m, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "cvs instance unknown QI hr %#lx face %p.\n", hr, face );
            rel1 = ivt2->Release( inst );
            ok( rel1 == 0, "cvs instance release to zero %lu.\n", rel1 );
        }
        hr = test_main_get_factory( L"Microsoft.UI.Xaml.Data.CollectionViewSource", &af_alias );
        ok( hr == S_OK && af_alias != NULL, "cvs MS class hr %#lx af %p alias %p.\n",
            hr, (void *)af, (void *)af_alias );
        if (SUCCEEDED(hr) && af_alias) IUnknown_Release( (IUnknown *)af_alias );
        vt->Release( af );
        af = NULL;
    }

    /* Meta provider factory + provider singleton */
    hr = test_main_get_factory( L"Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider", &af );
    ok( hr == S_OK && af != NULL, "meta factory hr %#lx af %p.\n", hr, (void *)af );
    if (SUCCEEDED(hr) && af)
    {
        const struct test_main_act_vtbl *meta_avt;
        void *provider = (void *)0xdeadbeef;
        IInspectable *inst = (void *)0xdeadbeef;
        const struct test_main_vtbl *pvt;

        vt = *(const struct test_main_vtbl * const *)af;
        meta_avt = *(const struct test_main_act_vtbl * const *)af;
        for (i = 0; i < ARRAY_SIZE(canonical_arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( af, canonical_arms[i], &face );
            ok( hr == S_OK && face == (void *)af, "meta factory canonical arm %u hr %#lx face %p.\n",
                i, hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
        hr = vt->QueryInterface( af, &IID_IXamlMetadataProvider_WinUI, &provider );
        ok( hr == S_OK && provider != NULL && provider != (void *)0xdeadbeef &&
            provider != (void *)af, "meta provider face hr %#lx provider %p.\n", hr, provider );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &test_iid_metadata, &face );
        ok( hr == S_OK && face == provider, "meta provider UWP alias hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED(hr)) vt->Release( face );
        if (provider && provider != (void *)0xdeadbeef)
        {
            pvt = *(const struct test_main_vtbl * const *)provider;
            for (i = 0; i < 3; i++)
            {
                face = (void *)0xdeadbeef;
                hr = pvt->QueryInterface( provider, canonical_arms[i], &face );
                ok( hr == S_OK && face == provider, "meta provider arm %u hr %#lx face %p.\n",
                    i, hr, face );
                if (SUCCEEDED(hr)) pvt->Release( face );
            }
            face = (void *)0xdeadbeef;
            hr = pvt->QueryInterface( provider, &IID_IXamlMetadataProvider_WinUI, &face );
            ok( hr == S_OK && face == provider, "meta provider WinUI QI hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) pvt->Release( face );
            face = (void *)0xdeadbeef;
            hr = pvt->QueryInterface( provider, &test_iid_metadata, &face );
            ok( hr == S_OK && face == provider, "meta provider UWP QI hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) pvt->Release( face );
            face = (void *)0xdeadbeef;
            hr = pvt->QueryInterface( provider, &bogus_iid_m, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "meta provider unknown QI hr %#lx face %p.\n", hr, face );
            face = (void *)0xdeadbeef;
            hr = pvt->QueryInterface( provider, &IID_IReferenceTracker_wine, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "meta provider tracker decline hr %#lx face %p.\n", hr, face );
            face = (void *)0xdeadbeef;
            hr = pvt->QueryInterface( provider, &IID_IReferenceTrackerTarget_UWP, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "meta provider tracker target decline hr %#lx face %p.\n", hr, face );
            hr = pvt->QueryInterface( provider, &IID_IUnknown, NULL );
            ok( hr == E_POINTER, "meta provider null-out QI hr %#lx.\n", hr );
            added1 = pvt->AddRef( provider ); added2 = pvt->AddRef( provider );
            rel1 = pvt->Release( provider ); rel2 = pvt->Release( provider );
            ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
                "meta provider fixed refs %lu/%lu/%lu/%lu.\n", added1, added2, rel1, rel2 );
            count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
            hr = pvt->GetIids( provider, &count, &iids );
            ok( hr == S_OK && count == 0 && iids == NULL, "meta provider GetIids hr %#lx.\n", hr );
            name = NULL;
            hr = pvt->GetRuntimeClassName( provider, &name );
            ok( hr == S_OK && name != NULL &&
                !wcscmp( WindowsGetStringRawBuffer( name, NULL ),
                          L"Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider" ),
                "meta provider RCN hr %#lx.\n", hr );
            if (name) WindowsDeleteString( name );
            level = 0xdeadbeef;
            hr = pvt->GetTrustLevel( provider, &level );
            ok( hr == S_OK && level == BaseTrust, "meta provider TL hr %#lx level %d.\n", hr, level );
        }
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &bogus_iid_m, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "meta factory unknown QI hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTracker_wine, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "meta factory tracker decline hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTrackerTarget_UWP, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "meta factory tracker target decline hr %#lx face %p.\n", hr, face );
        hr = vt->QueryInterface( af, &IID_IUnknown, NULL );
        ok( hr == E_POINTER, "meta factory null-out QI hr %#lx.\n", hr );
        added1 = vt->AddRef( af ); added2 = vt->AddRef( af );
        rel1 = vt->Release( af ); rel2 = vt->Release( af );
        ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
            "meta factory fixed refs %lu/%lu/%lu/%lu.\n", added1, added2, rel1, rel2 );
        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = vt->GetIids( af, &count, &iids );
        ok( hr == S_OK && count == 0 && iids == NULL, "meta factory GetIids hr %#lx.\n", hr );
        name = NULL;
        hr = vt->GetRuntimeClassName( af, &name );
        ok( hr == S_OK && name != NULL &&
            !wcscmp( WindowsGetStringRawBuffer( name, NULL ), L"Microsoft.UI.Xaml.Data.CollectionViewSourc" ),
            "meta factory RCN quirk hr %#lx.\n", hr );
        if (name) WindowsDeleteString( name );
        level = 0xdeadbeef;
        hr = vt->GetTrustLevel( af, &level );
        ok( hr == S_OK && level == BaseTrust, "meta factory TL hr %#lx level %d.\n", hr, level );
        hr = meta_avt->ActivateInstance( af, &inst );
        ok( hr == S_OK && inst != NULL && inst != (void *)0xdeadbeef,
            "meta ActivateInstance hr %#lx inst %p.\n", hr, inst );
        if (SUCCEEDED(hr) && provider && provider != (void *)0xdeadbeef)
        {
            const struct test_main_vtbl *pvt2 = *(const struct test_main_vtbl * const *)provider;

            ok( (void *)inst == provider, "meta ActivateInstance returns provider %p/%p.\n",
                (void *)inst, provider );
            pvt2->Release( inst );
        }
        vt->Release( af );
        af = NULL;
    }

    /* PropertyPath factory + CreateInstance */
    hr = test_main_get_factory( L"Windows.UI.Xaml.PropertyPath", &af );
    ok( hr == S_OK && af != NULL, "pp factory hr %#lx af %p.\n", hr, (void *)af );
    if (SUCCEEDED(hr) && af)
    {
        const struct test_main_pp_create_vtbl *pcreate;
        void *inst_val = NULL;
        HSTRING hpath = NULL, pth = NULL;

        vt = *(const struct test_main_vtbl * const *)af;
        pcreate = *(const struct test_main_pp_create_vtbl * const *)af;
        for (i = 0; i < ARRAY_SIZE(canonical_arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( af, canonical_arms[i], &face );
            ok( hr == S_OK && face == (void *)af, "pp canonical arm %u hr %#lx face %p.\n",
                i, hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IPropertyPathFactory, &face );
        ok( hr == S_OK && face == (void *)af, "pp factory face QI hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED(hr)) vt->Release( face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IPropertyPathFactory_UWP, &face );
        ok( hr == S_OK && face == (void *)af, "pp factory UWP alias QI hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED(hr)) vt->Release( face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &bogus_iid_m, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "pp unknown QI hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTracker_wine, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "pp tracker decline hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTrackerTarget_UWP2, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "pp tracker target decline hr %#lx face %p.\n", hr, face );
        hr = vt->QueryInterface( af, &IID_IUnknown, NULL );
        ok( hr == E_POINTER, "pp null-out QI hr %#lx.\n", hr );
        added1 = vt->AddRef( af ); added2 = vt->AddRef( af );
        rel1 = vt->Release( af ); rel2 = vt->Release( af );
        ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
            "pp fixed refs AddRef %lu/%lu Release %lu/%lu.\n", added1, added2, rel1, rel2 );
        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = vt->GetIids( af, &count, &iids );
        ok( hr == S_OK && count == 0 && iids == NULL, "pp GetIids hr %#lx count %lu.\n", hr, count );
        name = NULL;
        hr = vt->GetRuntimeClassName( af, &name );
        ok( hr == S_OK && name != NULL &&
            !wcscmp( WindowsGetStringRawBuffer( name, NULL ), L"Microsoft.UI.Xaml.PropertyPath" ),
            "pp RCN hr %#lx.\n", hr );
        if (name) WindowsDeleteString( name );
        level = 0xdeadbeef;
        hr = vt->GetTrustLevel( af, &level );
        ok( hr == S_OK && level == BaseTrust, "pp TL hr %#lx level %d.\n", hr, level );
        WindowsCreateString( L"Foo.Bar", 7, &hpath );
        inst_val = NULL;
        hr = pcreate->CreateInstance( af, hpath, &inst_val );
        WindowsDeleteString( hpath );
        ok( hr == S_OK && inst_val != NULL && inst_val != (void *)0xdeadbeef,
            "pp CreateInstance hr %#lx inst %p.\n", hr, inst_val );
        if (SUCCEEDED(hr) && inst_val && inst_val != (void *)0xdeadbeef)
        {
            const struct test_main_vtbl *pvt = *(const struct test_main_vtbl * const *)(void *)inst_val;
            const struct test_main_pp_value_vtbl *pvalvt =
                *(const struct test_main_pp_value_vtbl * const *)(void *)inst_val;

            pth = NULL;
            hr = pvalvt->get_Path( inst_val, &pth );
            ok( hr == S_OK && pth != NULL &&
                !wcscmp( WindowsGetStringRawBuffer( pth, NULL ), L"Foo.Bar" ),
                "pp instance get_Path hr %#lx.\n", hr );
            if (pth) WindowsDeleteString( pth );
            face = (void *)0xdeadbeef;
            hr = pvt->QueryInterface( inst_val, &IID_IPropertyPath, &face );
            ok( hr == S_OK && face == inst_val, "pp instance QI hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) pvt->Release( face );
            face = (void *)0xdeadbeef;
            hr = pvt->QueryInterface( inst_val, &IID_IPropertyPath_UWP, &face );
            ok( hr == S_OK && face == inst_val, "pp instance UWP QI hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) pvt->Release( face );
            face = (void *)0xdeadbeef;
            hr = pvt->QueryInterface( inst_val, &bogus_iid_m, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "pp instance unknown QI hr %#lx face %p.\n", hr, face );
            face = (void *)0xdeadbeef;
            hr = pvt->QueryInterface( inst_val, &IID_IReferenceTracker_wine, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "pp instance tracker decline hr %#lx face %p.\n", hr, face );
            rel1 = pvt->Release( inst_val );
            ok( rel1 == 0, "pp instance release to zero %lu.\n", rel1 );
        }
        hr = test_main_get_factory( L"Microsoft.UI.Xaml.PropertyPath", &af_alias );
        ok( hr == S_OK && af_alias == af, "pp MS alias hr %#lx af %p alias %p.\n",
            hr, (void *)af, (void *)af_alias );
        if (SUCCEEDED(hr) && af_alias) vt->Release( af_alias );
        vt->Release( af );
        af = NULL;
    }

    /* PropertyChangedEventArgs factory + inner args */
    hr = test_main_get_factory( L"Windows.UI.Xaml.Data.PropertyChangedEventArgs", &af );
    ok( hr == S_OK && af != NULL, "pcea factory hr %#lx af %p.\n", hr, (void *)af );
    if (SUCCEEDED(hr) && af)
    {
        const struct test_main_act_vtbl *pcea_avt;
        const struct test_main_pcea_create_vtbl *pcreate;
        IInspectable *inst = (void *)0xdeadbeef;
        void *inner_out = NULL, *inst_one = NULL;
        struct test_agg_outer outer;

        vt = *(const struct test_main_vtbl * const *)af;
        pcea_avt = *(const struct test_main_act_vtbl * const *)af;
        for (i = 0; i < ARRAY_SIZE(canonical_arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( af, canonical_arms[i], &face );
            ok( hr == S_OK && face == (void *)af, "pcea canonical arm %u hr %#lx face %p.\n",
                i, hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
        factory_face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IPropertyChangedEventArgsFactory, &factory_face );
        ok( hr == S_OK && factory_face != NULL && factory_face != (void *)0xdeadbeef &&
            factory_face != (void *)af, "pcea factory face hr %#lx face %p.\n", hr, factory_face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IPropertyChangedEventArgsFactory_WinUI, &face );
        ok( hr == S_OK && face == factory_face, "pcea factory WinUI alias hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED(hr)) vt->Release( face );
        if (factory_face && factory_face != (void *)0xdeadbeef)
        {
            fvt = *(const struct test_main_vtbl * const *)factory_face;
            face = (void *)0xdeadbeef;
            hr = fvt->QueryInterface( factory_face, &IID_IActivationFactory, &face );
            ok( hr == S_OK && face == (void *)af, "pcea factory->activation hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
            face = (void *)0xdeadbeef;
            hr = fvt->QueryInterface( factory_face, &bogus_iid_m, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "pcea factory unknown QI hr %#lx face %p.\n", hr, face );
            added1 = fvt->AddRef( factory_face ); rel1 = fvt->Release( factory_face );
            ok( added1 == 2 && rel1 == 1, "pcea factory face refs %lu/%lu.\n", added1, rel1 );
            count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
            hr = fvt->GetIids( factory_face, &count, &iids );
            ok( hr == S_OK && count == 0 && iids == NULL, "pcea factory GetIids hr %#lx.\n", hr );
            name = NULL;
            hr = fvt->GetRuntimeClassName( factory_face, &name );
            ok( hr == S_OK && name != NULL &&
                ( !wcscmp( WindowsGetStringRawBuffer( name, NULL ), L"Windows.UI.Xaml.Data.PropertyChangedEventArgs" ) ||
                  !wcscmp( WindowsGetStringRawBuffer( name, NULL ), L"Microsoft.UI.Xaml.Data.PropertyChangedEventArgs" ) ),
                "pcea factory RCN hr %#lx name %p.\n", hr, name );
            if (name) WindowsDeleteString( name );
        }
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTracker_wine, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "pcea factory tracker decline hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTrackerTarget_UWP2, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "pcea factory tracker target decline hr %#lx face %p.\n", hr, face );
        hr = vt->QueryInterface( af, &IID_IUnknown, NULL );
        ok( hr == E_POINTER, "pcea factory null-out QI hr %#lx.\n", hr );
        added1 = vt->AddRef( af ); added2 = vt->AddRef( af );
        rel1 = vt->Release( af ); rel2 = vt->Release( af );
        ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
            "pcea factory fixed refs %lu/%lu/%lu/%lu.\n", added1, added2, rel1, rel2 );
        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = vt->GetIids( af, &count, &iids );
        ok( hr == S_OK && count == 0 && iids == NULL, "pcea GetIids hr %#lx count %lu.\n", hr, count );
        name = NULL;
        hr = vt->GetRuntimeClassName( af, &name );
        ok( hr == S_OK && name != NULL &&
            ( !wcscmp( WindowsGetStringRawBuffer( name, NULL ), L"Windows.UI.Xaml.Data.PropertyChangedEventArgs" ) ||
              !wcscmp( WindowsGetStringRawBuffer( name, NULL ), L"Microsoft.UI.Xaml.Data.PropertyChangedEventArgs" ) ),
            "pcea RCN hr %#lx.\n", hr );
        if (name) WindowsDeleteString( name );
        level = 0xdeadbeef;
        hr = vt->GetTrustLevel( af, &level );
        ok( hr == S_OK && level == BaseTrust, "pcea TL hr %#lx level %d.\n", hr, level );

        inst = (void *)0xdeadbeef;
        hr = pcea_avt->ActivateInstance( af, &inst );
        ok( hr == S_OK && inst != NULL && inst != (void *)0xdeadbeef,
            "pcea ActivateInstance hr %#lx inst %p.\n", hr, inst );
        if (SUCCEEDED(hr) && inst && inst != (void *)0xdeadbeef)
        {
            void *inner_ptr = NULL, *retface = (void *)0xdeadbeef;

            ovt = *(const struct test_main_vtbl * const *)(void *)inst;
            retface = (void *)0xdeadbeef;
            hr = ovt->QueryInterface( inst, &IID_IUnknown, &retface );
            ok( hr == S_OK && retface != NULL && retface != (void *)inst &&
                retface != (void *)0xdeadbeef,
                "pcea inst canonical hr %#lx face %p inst %p.\n", hr, retface, (void *)inst );
            inner_ptr = retface;
            if (SUCCEEDED(hr) && retface != (void *)0xdeadbeef)
                IUnknown_Release( (IUnknown *)retface );
            if (inner_ptr && inner_ptr != (void *)0xdeadbeef)
            {
                ivt = *(const struct test_main_vtbl * const *)inner_ptr;
                retface = (void *)0xdeadbeef;
                hr = ovt->QueryInterface( inst, &IID_IInspectable, &retface );
                ok( hr == S_OK && retface == inner_ptr, "pcea inst IInspectable hr %#lx face %p.\n", hr, retface );
                if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
                retface = (void *)0xdeadbeef;
                hr = ovt->QueryInterface( inst, &IID_IAgileObject, &retface );
                ok( hr == S_OK && retface == inner_ptr, "pcea inst IAgileObject hr %#lx face %p.\n", hr, retface );
                if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
                retface = (void *)0xdeadbeef;
                hr = ovt->QueryInterface( inst, &IID_IPropertyChangedEventArgs_UWP, &retface );
                ok( hr == S_OK && retface == (void *)inst, "pcea inst args UWP hr %#lx face %p.\n", hr, retface );
                if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
                retface = (void *)0xdeadbeef;
                hr = ovt->QueryInterface( inst, &IID_IPropertyChangedEventArgs_WinUI, &retface );
                ok( hr == S_OK && retface == (void *)inst, "pcea inst args WinUI hr %#lx face %p.\n", hr, retface );
                if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
                retface = (void *)0xdeadbeef;
                hr = ovt->QueryInterface( inst, &IID_IReferenceTracker_wine, &retface );
                ok( hr == E_NOINTERFACE && retface == NULL, "pcea inst tracker decline hr %#lx face %p.\n", hr, retface );
                retface = (void *)0xdeadbeef;
                hr = ovt->QueryInterface( inst, &IID_IReferenceTrackerTarget_UWP2, &retface );
                ok( hr == E_NOINTERFACE && retface == NULL, "pcea inst tracker target decline hr %#lx face %p.\n", hr, retface );
                hr = ovt->QueryInterface( inst, &bogus_iid_m, &retface );
                ok( hr == E_NOINTERFACE && retface == NULL, "pcea inst unknown QI hr %#lx face %p.\n", hr, retface );
                hr = ovt->QueryInterface( inst, &IID_IUnknown, NULL );
                ok( hr == E_POINTER, "pcea inst null-out QI hr %#lx.\n", hr );
                count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
                hr = ovt->GetIids( inst, &count, &iids );
                ok( hr == S_OK && count == 0 && iids == NULL, "pcea inst GetIids hr %#lx.\n", hr );
                level = 0xdeadbeef;
                hr = ovt->GetTrustLevel( inst, &level );
                ok( hr == S_OK && level == BaseTrust, "pcea inst TL hr %#lx level %d.\n", hr, level );

                retface = (void *)0xdeadbeef;
                hr = ivt->QueryInterface( inner_ptr, &IID_IUnknown, &retface );
                ok( hr == S_OK && retface == inner_ptr, "pcea inner canonical hr %#lx face %p.\n", hr, retface );
                if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
                retface = (void *)0xdeadbeef;
                hr = ivt->QueryInterface( inner_ptr, &IID_IPropertyChangedEventArgs_UWP, &retface );
                ok( hr == S_OK && retface == (void *)inst, "pcea inner args UWP hr %#lx face %p.\n", hr, retface );
                if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
                retface = (void *)0xdeadbeef;
                hr = ivt->QueryInterface( inner_ptr, &IID_IPropertyChangedEventArgs_WinUI, &retface );
                ok( hr == S_OK && retface == (void *)inst, "pcea inner args WinUI hr %#lx face %p.\n", hr, retface );
                if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
                retface = (void *)0xdeadbeef;
                hr = ivt->QueryInterface( inner_ptr, &IID_IReferenceTracker_wine, &retface );
                ok( hr == E_NOINTERFACE && retface == NULL, "pcea inner tracker decline hr %#lx face %p.\n", hr, retface );
                retface = (void *)0xdeadbeef;
                hr = ivt->QueryInterface( inner_ptr, &IID_IReferenceTrackerTarget_UWP2, &retface );
                ok( hr == E_NOINTERFACE && retface == NULL, "pcea inner tracker target decline hr %#lx face %p.\n", hr, retface );
                count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
                hr = ivt->GetIids( inner_ptr, &count, &iids );
                ok( hr == S_OK && count == 0 && iids == NULL, "pcea inner GetIids hr %#lx.\n", hr );
                added1 = ivt->AddRef( inner_ptr ); rel1 = ivt->Release( inner_ptr );
                ok( added1 == 2 && rel1 == 1, "pcea inner refs %lu/%lu.\n", added1, rel1 );
            }
            rel1 = ovt->Release( inst );
            ok( rel1 == 0, "pcea ActivateInstance release to zero %lu.\n", rel1 );
        }

        pcreate = *(const struct test_main_pcea_create_vtbl * const *)factory_face;
        WindowsCreateString( L"Alpha", 5, &str );
        inner_out = inst_one = NULL;
        hr = pcreate->CreateInstance( factory_face, str, NULL, &inner_out, &inst_one );
        WindowsDeleteString( str );
        ok( hr == S_OK && inner_out != NULL && inst_one != NULL &&
            inner_out != (void *)0xdeadbeef && inst_one != (void *)0xdeadbeef,
            "pcea CreateInstance hr %#lx inner %p inst %p.\n", hr, inner_out, inst_one );
        if (SUCCEEDED(hr) && inner_out && inst_one &&
            inner_out != (void *)0xdeadbeef && inst_one != (void *)0xdeadbeef)
        {
            const struct test_main_pcea_value_vtbl *valvt =
                *(const struct test_main_pcea_value_vtbl * const *)inst_one;
            void *retface = (void *)0xdeadbeef;
            HSTRING pname = NULL;

            hr = valvt->get_PropertyName( inst_one, &pname );
            ok( hr == S_OK && pname != NULL &&
                !wcscmp( WindowsGetStringRawBuffer( pname, NULL ), L"Alpha" ),
                "pcea CreateInstance get_PropertyName hr %#lx.\n", hr );
            if (pname) WindowsDeleteString( pname );
            ovt = *(const struct test_main_vtbl * const *)inst_one;
            ivt = *(const struct test_main_vtbl * const *)inner_out;
            retface = (void *)0xdeadbeef;
            hr = ovt->QueryInterface( inst_one, &IID_IUnknown, &retface );
            ok( hr == S_OK && retface == inner_out, "pcea created outer canonical hr %#lx face %p.\n", hr, retface );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
            retface = (void *)0xdeadbeef;
            hr = ovt->QueryInterface( inst_one, &IID_IPropertyChangedEventArgs_UWP, &retface );
            ok( hr == S_OK && retface == inst_one, "pcea created outer args UWP hr %#lx face %p.\n", hr, retface );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
            retface = (void *)0xdeadbeef;
            hr = ovt->QueryInterface( inst_one, &IID_IReferenceTracker_wine, &retface );
            ok( hr == E_NOINTERFACE && retface == NULL, "pcea created outer tracker decline hr %#lx.\n", hr );
            retface = (void *)0xdeadbeef;
            hr = ivt->QueryInterface( inner_out, &IID_IUnknown, &retface );
            ok( hr == S_OK && retface == inner_out, "pcea created inner canonical hr %#lx face %p.\n", hr, retface );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
            retface = (void *)0xdeadbeef;
            hr = ivt->QueryInterface( inner_out, &IID_IPropertyChangedEventArgs_UWP, &retface );
            ok( hr == S_OK && retface == inst_one, "pcea created inner args UWP hr %#lx face %p.\n", hr, retface );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
            count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
            hr = ovt->GetIids( inst_one, &count, &iids );
            ok( hr == S_OK && count == 0 && iids == NULL, "pcea created outer GetIids hr %#lx.\n", hr );
            retface = (void *)0xdeadbeef;
            rel1 = ivt->Release( inner_out );
            rel2 = ovt->Release( inst_one );
            ok( rel1 == 1 && rel2 == 0, "pcea created refs release %lu/%lu.\n", rel1, rel2 );
        }

        inst_one = NULL;
        hr = pcreate->CreateInstance( factory_face, NULL, NULL, NULL, &inst_one );
        ok( hr == S_OK && inst_one != NULL && inst_one != (void *)0xdeadbeef,
            "pcea CreateInstance no-name hr %#lx inst %p.\n", hr, inst_one );
        if (SUCCEEDED(hr) && inst_one && inst_one != (void *)0xdeadbeef)
        {
            ovt = *(const struct test_main_vtbl * const *)inst_one;
            added1 = ovt->AddRef( inst_one ); added2 = ovt->AddRef( inst_one );
            rel1 = ovt->Release( inst_one ); rel2 = ovt->Release( inst_one );
            ok( added1 == 2 && added2 == 3 && rel1 == 2 && rel2 == 1,
                "pcea dynamic ref transitions %lu/%lu/%lu/%lu.\n", added1, added2, rel1, rel2 );
            rel1 = ovt->Release( inst_one );
            ok( rel1 == 0, "pcea dynamic final release %lu.\n", rel1 );
        }

        memset( &outer, 0, sizeof(outer) );
        outer.IInspectable_iface.lpVtbl = (const IInspectableVtbl *)&test_agg_outer_vtbl;
        outer.ref = 1;
        WindowsCreateString( L"Beta", 4, &str );
        inner_out = inst_one = NULL;
        hr = pcreate->CreateInstance( factory_face, str, &outer.IInspectable_iface, &inner_out, &inst_one );
        WindowsDeleteString( str );
        ok( hr == S_OK && inner_out != NULL && inst_one != NULL &&
            inner_out != (void *)0xdeadbeef && inst_one != (void *)0xdeadbeef,
            "pcea outer CreateInstance hr %#lx inner %p inst %p.\n", hr, inner_out, inst_one );
        if (SUCCEEDED(hr) && inner_out && inst_one &&
            inner_out != (void *)0xdeadbeef && inst_one != (void *)0xdeadbeef)
        {
            void *retface = (void *)0xdeadbeef;

            ok( outer.addref_cnt == 0, "pcea outer create did not AddRef outer %u.\n", outer.addref_cnt );
            ovt = *(const struct test_main_vtbl * const *)inst_one;
            ivt = *(const struct test_main_vtbl * const *)inner_out;
            retface = (void *)0xdeadbeef;
            hr = ovt->QueryInterface( inst_one, &IID_test_agg_outer_only, &retface );
            ok( hr == S_OK && retface == (void *)&outer.IInspectable_iface,
                "pcea outer forwarding QI hr %#lx face %p.\n", hr, retface );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
            ok( outer.qi_cnt >= 1, "pcea outer qi count %u.\n", outer.qi_cnt );
            added1 = ovt->AddRef( inst_one ); rel1 = ovt->Release( inst_one );
            ok( outer.addref_cnt >= 1 && outer.release_cnt >= 1,
                "pcea outer refs counts a=%u r=%u.\n", outer.addref_cnt, outer.release_cnt );
            retface = (void *)0xdeadbeef;
            hr = ivt->QueryInterface( inner_out, &IID_test_agg_outer_only, &retface );
            ok( hr == E_NOINTERFACE && retface == NULL, "pcea inner non-delegating hr %#lx.\n", hr );
            retface = (void *)0xdeadbeef;
            hr = ivt->QueryInterface( inner_out, &IID_IUnknown, &retface );
            ok( hr == S_OK && retface == inner_out, "pcea outer-case inner canonical hr %#lx face %p.\n", hr, retface );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
            ovt->Release( inst_one );
            rel1 = ivt->Release( inner_out );
            ok( rel1 == 0, "pcea outer inner release to zero %lu.\n", rel1 );
        }

        hr = test_main_get_factory( L"Microsoft.UI.Xaml.Data.PropertyChangedEventArgs", &af_alias );
        ok( hr == S_OK && af_alias == af, "pcea MS alias hr %#lx af %p alias %p.\n",
            hr, (void *)af, (void *)af_alias );
        if (SUCCEEDED(hr) && af_alias) vt->Release( af_alias );
        vt->Release( af );
        af = NULL;
    }

    /* NotifyCollectionChangedEventArgs factory + inner args */
    hr = test_main_get_factory( L"Windows.UI.Xaml.Interop.NotifyCollectionChangedEventArgs", &af );
    ok( hr == S_OK && af != NULL, "nccea factory hr %#lx af %p.\n", hr, (void *)af );
    if (SUCCEEDED(hr) && af)
    {
        const struct test_main_act_vtbl *nccea_avt;
        const struct test_main_nccea_create_vtbl *ncreate;
        IInspectable *ninst = (void *)0xdeadbeef, *inner_insp = (void *)0xdeadbeef;
        void *nc_inst = NULL;
        struct test_agg_outer outer;

        vt = *(const struct test_main_vtbl * const *)af;
        nccea_avt = *(const struct test_main_act_vtbl * const *)af;
        ncreate = *(const struct test_main_nccea_create_vtbl * const *)af;
        for (i = 0; i < ARRAY_SIZE(canonical_arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( af, canonical_arms[i], &face );
            ok( hr == S_OK && face == (void *)af, "nccea canonical arm %u hr %#lx face %p.\n",
                i, hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
        }
        factory_face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_INotifyCollectionChangedEventArgsFactory_UWP, &factory_face );
        ok( hr == S_OK && factory_face != NULL && factory_face != (void *)0xdeadbeef &&
            factory_face != (void *)af, "nccea factory face hr %#lx face %p.\n", hr, factory_face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_INotifyCollectionChangedEventArgsFactory_WinUI, &face );
        ok( hr == S_OK && face == factory_face, "nccea factory WinUI alias hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED(hr)) vt->Release( face );
        if (factory_face && factory_face != (void *)0xdeadbeef)
        {
            fvt = *(const struct test_main_vtbl * const *)factory_face;
            ncreate = *(const struct test_main_nccea_create_vtbl * const *)factory_face;
            face = (void *)0xdeadbeef;
            hr = fvt->QueryInterface( factory_face, &IID_IActivationFactory, &face );
            ok( hr == S_OK && face == (void *)af, "nccea factory->activation hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
            face = (void *)0xdeadbeef;
            hr = fvt->QueryInterface( factory_face, &IID_IUnknown, &face );
            ok( hr == S_OK && face == (void *)af, "nccea factory->IUnknown hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr)) vt->Release( face );
            face = (void *)0xdeadbeef;
            hr = fvt->QueryInterface( factory_face, &bogus_iid_m, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "nccea factory unknown QI hr %#lx face %p.\n", hr, face );
            added1 = fvt->AddRef( factory_face ); rel1 = fvt->Release( factory_face );
            ok( added1 == 2 && rel1 == 1, "nccea factory face refs %lu/%lu.\n", added1, rel1 );
        }
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTracker_wine, &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
            "nccea tracker arm hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED(hr) && face && face != (void *)0xdeadbeef)
            IUnknown_Release( (IUnknown *)face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( af, &IID_IReferenceTrackerTarget_UWP2, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "nccea tracker target decline hr %#lx face %p.\n", hr, face );
        hr = vt->QueryInterface( af, &IID_IUnknown, NULL );
        ok( hr == E_POINTER, "nccea factory null-out QI hr %#lx.\n", hr );
        added1 = vt->AddRef( af ); added2 = vt->AddRef( af );
        rel1 = vt->Release( af ); rel2 = vt->Release( af );
        ok( added1 == 2 && added2 == 2 && rel1 == 1 && rel2 == 1,
            "nccea factory fixed refs %lu/%lu/%lu/%lu.\n", added1, added2, rel1, rel2 );
        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = vt->GetIids( af, &count, &iids );
        ok( hr == S_OK && count == 2 && iids != NULL &&
            IsEqualGUID( &iids[0], &IID_IActivationFactory ) &&
            IsEqualGUID( &iids[1], &IID_INotifyCollectionChangedEventArgsFactory_UWP ),
            "nccea GetIids hr %#lx count %lu.\n", hr, count );
        if (iids && iids != (IID *)0xdeadbeef) CoTaskMemFree( iids );
        hr = vt->GetIids( af, NULL, &iids );
        ok( hr == E_POINTER, "nccea GetIids null count hr %#lx.\n", hr );
        hr = vt->GetIids( af, &count, NULL );
        ok( hr == E_POINTER, "nccea GetIids null iids hr %#lx.\n", hr );
        name = NULL;
        hr = vt->GetRuntimeClassName( af, &name );
        ok( hr == S_OK && name != NULL &&
            !wcscmp( WindowsGetStringRawBuffer( name, NULL ),
                      L"Windows.UI.Xaml.Interop.NotifyCollectionChangedEventArgs" ),
            "nccea RCN hr %#lx.\n", hr );
        if (name) WindowsDeleteString( name );
        level = 0xdeadbeef;
        hr = vt->GetTrustLevel( af, &level );
        ok( hr == S_OK && level == BaseTrust, "nccea TL hr %#lx level %d.\n", hr, level );
        hr = vt->GetTrustLevel( af, NULL );
        ok( hr == E_POINTER, "nccea TL null level hr %#lx.\n", hr );
        ninst = (void *)0xdeadbeef;
        hr = nccea_avt->ActivateInstance( af, &ninst );
        ok( hr == E_NOTIMPL && ninst == NULL, "nccea ActivateInstance hr %#lx inst %p.\n", hr, ninst );
        hr = nccea_avt->ActivateInstance( af, NULL );
        ok( hr == E_POINTER, "nccea ActivateInstance null out hr %#lx.\n", hr );

        WindowsCreateString( L"Notify", 6, &str );
        inner_insp = (void *)0xdeadbeef;
        nc_inst = NULL;
        hr = ncreate->CreateInstanceWithAllParameters( factory_face, 7, NULL, NULL, 5, 4,
                                                       NULL, &inner_insp, &nc_inst );
        WindowsDeleteString( str );
        ok( hr == S_OK && inner_insp != NULL && inner_insp != (void *)0xdeadbeef &&
            nc_inst != NULL && nc_inst != (void *)0xdeadbeef,
            "nccea create hr %#lx inner %p value %p.\n", hr, (void *)inner_insp, nc_inst );
        if (SUCCEEDED(hr) && inner_insp && inner_insp != (void *)0xdeadbeef &&
            nc_inst && nc_inst != (void *)0xdeadbeef)
        {
            const struct test_main_nccea_value_vtbl *nvt =
                *(const struct test_main_nccea_value_vtbl * const *)nc_inst;
            void *retface = (void *)0xdeadbeef;
            INT32 act_val = 0, new_idx = 0, old_idx = 0;
            void *new_items = (void *)0xdeadbeef, *old_items = (void *)0xdeadbeef;
            IID *ciids = NULL;
            ULONG ccount = 0xdeadbeef;

            ovt = *(const struct test_main_vtbl * const *)nc_inst;
            ivt = *(const struct test_main_vtbl * const *)(void *)inner_insp;
            retface = (void *)0xdeadbeef;
            hr = ovt->QueryInterface( nc_inst, &IID_IUnknown, &retface );
            ok( hr == S_OK && retface == (void *)inner_insp, "nccea value canonical hr %#lx face %p.\n", hr, retface );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
            retface = (void *)0xdeadbeef;
            hr = ovt->QueryInterface( nc_inst, &IID_INotifyCollectionChangedEventArgs_UWP, &retface );
            ok( hr == S_OK && retface == nc_inst, "nccea value args UWP hr %#lx face %p.\n", hr, retface );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
            retface = (void *)0xdeadbeef;
            hr = ovt->QueryInterface( nc_inst, &IID_INotifyCollectionChangedEventArgs_WinUI, &retface );
            ok( hr == S_OK && retface == nc_inst, "nccea value args WinUI hr %#lx face %p.\n", hr, retface );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
            retface = (void *)0xdeadbeef;
            hr = ovt->QueryInterface( nc_inst, &IID_IReferenceTracker_wine, &retface );
            ok( hr == E_NOINTERFACE && retface == NULL, "nccea value tracker decline hr %#lx.\n", hr );
            retface = (void *)0xdeadbeef;
            hr = ovt->QueryInterface( nc_inst, &bogus_iid_m, &retface );
            ok( hr == E_NOINTERFACE && retface == NULL, "nccea value unknown QI hr %#lx.\n", hr );
            retface = (void *)0xdeadbeef;
            hr = ovt->QueryInterface( nc_inst, &IID_IUnknown, NULL );
            ok( hr == E_POINTER, "nccea value null-out QI hr %#lx.\n", hr );
            hr = nvt->get_Action( nc_inst, &act_val );
            ok( hr == S_OK && act_val == 7, "nccea get_Action hr %#lx val %d.\n", hr, (int)act_val );
            hr = nvt->get_NewItems( nc_inst, &new_items );
            ok( hr == S_OK && new_items == NULL, "nccea get_NewItems hr %#lx val %p.\n", hr, new_items );
            hr = nvt->get_OldItems( nc_inst, &old_items );
            ok( hr == S_OK && old_items == NULL, "nccea get_OldItems hr %#lx val %p.\n", hr, old_items );
            hr = nvt->get_NewStartingIndex( nc_inst, &new_idx );
            ok( hr == S_OK && new_idx == 5, "nccea get_NewStartingIndex hr %#lx val %d.\n", hr, (int)new_idx );
            hr = nvt->get_OldStartingIndex( nc_inst, &old_idx );
            ok( hr == S_OK && old_idx == 4, "nccea get_OldStartingIndex hr %#lx val %d.\n", hr, (int)old_idx );
            hr = ovt->GetIids( nc_inst, &ccount, &ciids );
            ok( hr == S_OK && ccount == 1 && ciids != NULL &&
                IsEqualGUID( &ciids[0], &IID_INotifyCollectionChangedEventArgs_UWP ),
                "nccea value GetIids hr %#lx count %lu.\n", hr, ccount );
            if (ciids && ciids != (IID *)0xdeadbeef) CoTaskMemFree( ciids );
            retface = (void *)0xdeadbeef;
            hr = ivt->QueryInterface( inner_insp, &IID_INotifyCollectionChangedEventArgs_UWP, &retface );
            ok( hr == S_OK && retface == nc_inst, "nccea inner args UWP hr %#lx face %p.\n", hr, retface );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
            retface = (void *)0xdeadbeef;
            hr = ivt->QueryInterface( inner_insp, &IID_IUnknown, &retface );
            ok( hr == S_OK && retface == (void *)inner_insp, "nccea inner canonical hr %#lx face %p.\n", hr, retface );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
            rel1 = ivt->Release( inner_insp );
            rel2 = ovt->Release( nc_inst );
            ok( rel1 == 1 && rel2 == 0, "nccea created refs release %lu/%lu.\n", rel1, rel2 );
        }

        nc_inst = NULL;
        hr = ncreate->CreateInstanceWithAllParameters( factory_face, 0, NULL, NULL, 0, 2,
                                                       NULL, NULL, &nc_inst );
        ok( hr == S_OK && nc_inst != NULL && nc_inst != (void *)0xdeadbeef,
            "nccea create no-inner hr %#lx value %p.\n", hr, nc_inst );
        if (SUCCEEDED(hr) && nc_inst && nc_inst != (void *)0xdeadbeef)
        {
            ovt = *(const struct test_main_vtbl * const *)nc_inst;
            added1 = ovt->AddRef( nc_inst ); added2 = ovt->AddRef( nc_inst );
            rel1 = ovt->Release( nc_inst ); rel2 = ovt->Release( nc_inst );
            ok( added1 == 2 && added2 == 3 && rel1 == 2 && rel2 == 1,
                "nccea dynamic ref transitions %lu/%lu/%lu/%lu.\n", added1, added2, rel1, rel2 );
            rel1 = ovt->Release( nc_inst );
            ok( rel1 == 0, "nccea dynamic final release %lu.\n", rel1 );
        }

        memset( &outer, 0, sizeof(outer) );
        outer.IInspectable_iface.lpVtbl = (const IInspectableVtbl *)&test_agg_outer_vtbl;
        outer.ref = 1;
        inner_insp = (void *)0xdeadbeef;
        nc_inst = NULL;
        hr = ncreate->CreateInstanceWithAllParameters( factory_face, 1, NULL, NULL, 2, 3,
                                                       &outer.IInspectable_iface, &inner_insp, &nc_inst );
        ok( hr == S_OK && inner_insp != NULL && inner_insp != (void *)0xdeadbeef &&
            nc_inst != NULL && nc_inst != (void *)0xdeadbeef,
            "nccea outer create hr %#lx inner %p value %p.\n", hr, (void *)inner_insp, nc_inst );
        if (SUCCEEDED(hr) && inner_insp && inner_insp != (void *)0xdeadbeef &&
            nc_inst && nc_inst != (void *)0xdeadbeef)
        {
            void *retface = (void *)0xdeadbeef;

            ok( outer.addref_cnt >= 1, "nccea outer create AddRef count %u.\n", outer.addref_cnt );
            ovt = *(const struct test_main_vtbl * const *)nc_inst;
            ivt = *(const struct test_main_vtbl * const *)(void *)inner_insp;
            retface = (void *)0xdeadbeef;
            hr = ovt->QueryInterface( nc_inst, &IID_test_agg_outer_only, &retface );
            ok( hr == S_OK && retface == (void *)&outer.IInspectable_iface,
                "nccea outer forwarding QI hr %#lx face %p.\n", hr, retface );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
            added1 = ovt->AddRef( nc_inst ); rel1 = ovt->Release( nc_inst );
            ok( outer.addref_cnt >= 2 && outer.release_cnt >= 1,
                "nccea outer refs counts a=%u r=%u.\n", outer.addref_cnt, outer.release_cnt );
            retface = (void *)0xdeadbeef;
            hr = ivt->QueryInterface( inner_insp, &IID_test_agg_outer_only, &retface );
            ok( hr == E_NOINTERFACE && retface == NULL, "nccea inner non-delegating hr %#lx.\n", hr );
            retface = (void *)0xdeadbeef;
            hr = ivt->QueryInterface( inner_insp, &IID_IUnknown, &retface );
            ok( hr == S_OK && retface == (void *)inner_insp, "nccea outer-case inner canonical hr %#lx face %p.\n", hr, retface );
            if (SUCCEEDED(hr)) IUnknown_Release( (IUnknown *)retface );
            ovt->Release( nc_inst );
            rel1 = ivt->Release( inner_insp );
            ok( rel1 == 0, "nccea outer inner release to zero %lu.\n", rel1 );
        }

        hr = test_main_get_factory( L"Microsoft.UI.Xaml.Interop.NotifyCollectionChangedEventArgs", &af_alias );
        ok( hr == S_OK && af_alias == af, "nccea MS alias hr %#lx af %p alias %p.\n",
            hr, (void *)af, (void *)af_alias );
        if (SUCCEEDED(hr) && af_alias) vt->Release( af_alias );
        vt->Release( af );
        af = NULL;
    }
}

/* Phase A4e: dynamic activation-factory registry (FNV static hash, excluded
 * names, WinUI3 allowlist, 512-bucket dynamic chain) and the flat cores the
 * dynamically created class factories carry. */
struct reg_factory_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
};

static void test_WinrtCoreActivationRegistry(void)
{
    static const GUID IID_IThicknessHelperStatics_t =
        { 0xc0991a7c, 0x070c, 0x4da6, { 0x87, 0x84, 0x01, 0xca, 0x80, 0x0e, 0xb7, 0x3a } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID bogus_iid =
        { 0x6f1c8b27, 0x93da, 0x4e65, { 0xb4, 0x19, 0x52, 0xc7, 0x8e, 0x30, 0xa5, 0xd1 } };
    static const GUID * const canonical_arms[] =
    {
        &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory,
    };
    static const WCHAR * const excluded_names[] =
    {
        L"Windows.UI.Xaml.Application",
        L"Microsoft.UI.Xaml.Application",
        L"Windows.UI.Xaml.Window",
        L"Microsoft.UI.Xaml.Window",
        L"Windows.UI.Xaml.PropertyMetadata",
        L"Windows.UI.Xaml.DependencyProperty",
        L"Windows.UI.Xaml.ResourceDictionary",
        L"Microsoft.UI.Xaml.ResourceDictionary",
        L"Windows.UI.Xaml.SizeHelper",
        L"Windows.UI.Xaml.Data.PropertyChangedEventArgs",
        L"Microsoft.UI.Xaml.Data.PropertyChangedEventArgs",
        L"Windows.UI.Xaml.Interop.NotifyCollectionChangedEventArgs",
        L"Microsoft.UI.Xaml.Interop.NotifyCollectionChangedEventArgs",
        L"Windows.UI.Xaml.Data.CollectionViewSource",
        L"Windows.UI.Xaml.PropertyPath",
        L"Microsoft.UI.Xaml.PropertyPath",
        L"Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider",
    };
    static const struct { const WCHAR *cls; BOOL allowed; } winui3_cases[] =
    {
        { L"Windows.UI.Xaml.Controls.Grid", TRUE },
        { L"Windows.UI.Xaml.Controls.StackPanel", TRUE },
        { L"Windows.UI.Xaml.Controls.Border", TRUE },
        { L"Microsoft.UI.Xaml.Controls.Grid", TRUE },
        { L"Microsoft.UI.Xaml.Controls.Page", TRUE },
        { L"Microsoft.UI.Xaml.Controls.Primitives.Popup", TRUE },
        { L"Microsoft.UI.Xaml.DispatcherTimer", TRUE },
        { L"Microsoft.UI.Xaml.Automation.Peers.AutomationPeer", TRUE },
        { L"Windows.UI.Xaml.Controls.Frame", FALSE },
        { L"Windows.UI.Xaml.Controls.Page", FALSE },
        { L"Windows.UI.Xaml.Data.Binding", FALSE },
        { L"Microsoft.UI.Xaml.Application", FALSE },
        { L"Microsoft.UI.Xaml.Controls.NavigationView", FALSE },
        { L"Windows.UI.Xaml.Media.Animation.Storyboard", FALSE },
    };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    UINT32 (WINAPI *p_count)( void ) = NULL;
    IActivationFactory * (WINAPI *p_entry)( UINT32 ) = NULL;
    const WCHAR * (WINAPI *p_name)( UINT32 ) = NULL;
    IActivationFactory * (WINAPI *p_static_lookup)( const WCHAR * ) = NULL;
    HRESULT (WINAPI *p_dyn_lookup)( const WCHAR *, IActivationFactory ** ) = NULL;
    HRESULT (WINAPI *p_raw_lookup)( const WCHAR *, IActivationFactory ** ) = NULL;
    BOOL (WINAPI *p_excluded)( const WCHAR * ) = NULL;
    BOOL (WINAPI *p_allowed)( const WCHAR * ) = NULL;
    UINT32 (WINAPI *p_stats)( UINT64 * ) = NULL;
    UINT32 (WINAPI *p_core_info)( const void *, UINT64 * ) = NULL;
    IActivationFactory *af = NULL, *entry, *probe = NULL, *col1 = NULL, *col2 = NULL;
    const struct reg_factory_vtbl *pvt;
    const WCHAR *nm, *raw;
    HSTRING hstr = NULL;
    IID *iids;
    ULONG cnt, added, released;
    TrustLevel level;
    UINT64 st[16], st2[16], info[16];
    UINT32 count, i, b, j, cnt_before, cap_cur, target, needed;
    void *face, *back;
    HRESULT hr;
    static WCHAR rnames[512][80];
    static IActivationFactory *rptrs[512];
    static UINT32 colhash[512];
    static WCHAR col_tmp[96], col1_name[96], col2_name[96];

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_count = (void *)GetProcAddress( hmod, "uwp_test_static_factory_count" );
    p_entry = (void *)GetProcAddress( hmod, "uwp_test_static_factory_entry" );
    p_name = (void *)GetProcAddress( hmod, "uwp_test_static_factory_name" );
    p_static_lookup = (void *)GetProcAddress( hmod, "uwp_test_static_factory_lookup" );
    p_dyn_lookup = (void *)GetProcAddress( hmod, "uwp_test_dynamic_factory_lookup" );
    p_raw_lookup = (void *)GetProcAddress( hmod, "uwp_test_get_activation_factory_raw" );
    p_excluded = (void *)GetProcAddress( hmod, "uwp_test_dyn_factory_excluded" );
    p_allowed = (void *)GetProcAddress( hmod, "uwp_test_winui3_class_allowed" );
    p_stats = (void *)GetProcAddress( hmod, "uwp_test_activation_registry_stats" );
    p_core_info = (void *)GetProcAddress( hmod, "uwp_test_dynamic_factory_core_info" );
    ok( !!p_count && !!p_entry && !!p_name && !!p_static_lookup &&
        !!p_dyn_lookup && !!p_raw_lookup && !!p_excluded && !!p_allowed &&
        !!p_stats && !!p_core_info,
        "activation-registry hooks %p/%p/%p/%p/%p/%p/%p/%p/%p/%p\n",
        (void *)p_count, (void *)p_entry, (void *)p_name, (void *)p_static_lookup,
        (void *)p_dyn_lookup, (void *)p_raw_lookup, (void *)p_excluded, (void *)p_allowed,
        (void *)p_stats, (void *)p_core_info );
    if (!p_count || !p_entry || !p_name || !p_static_lookup || !p_dyn_lookup ||
        !p_raw_lookup || !p_excluded || !p_allowed || !p_stats || !p_core_info)
        return;

    /* DllMain init hook: dynamic vtbl copies must be wired before any
     * activation request, and every cached dynamic factory must carry its
     * flat core. */
    memset( st, 0, sizeof(st) );
    ok( p_stats( st ) == 7, "registry stats slot count\n" );
    ok( st[2] == 1, "dynamic vtbl copies initialized before activation (%llu)\n",
        (unsigned long long)st[2] );
    ok( st[3] == st[0], "all %llu dynamic factories carry flat cores (%llu)\n",
        (unsigned long long)st[0], (unsigned long long)st[3] );
    cnt_before = (UINT32)st[0];

    /* Hash parity: every static table entry resolves through the FNV-1a
     * index to its exact table pointer; unknown names miss; static lookups
     * never allocate dynamic factories (static-before-dynamic precedence). */
    count = p_count();
    ok( count == 30, "static factory table count %u\n", count );
    for (i = 0; i < count; i++)
    {
        entry = p_entry( i );
        nm = p_name( i );
        ok( entry != NULL && nm != NULL && p_static_lookup( nm ) == entry,
            "static hash lookup[%u] %s -> %p entry %p\n",
            i, debugstr_w( nm ), (void *)p_static_lookup( nm ? nm : L"" ), (void *)entry );
    }
    ok( p_static_lookup( L"Bogus.Static.Missing" ) == NULL,
        "unknown static lookup must miss\n" );
    memset( st2, 0, sizeof(st2) );
    p_stats( st2 );
    ok( st2[0] == cnt_before, "static lookup must not grow dynamic registry %llu -> %llu\n",
        (unsigned long long)cnt_before, (unsigned long long)st2[0] );

    /* Static precedence through the activation path plus fixed-singleton
     * core readiness before any activation of that class in this test. */
    entry = p_entry( 0 );
    af = NULL;
    hr = p_raw_lookup( L"Windows.UI.Xaml.ThicknessHelper", &af );
    ok( hr == S_OK && af == entry, "static precedence raw lookup hr %#lx af %p entry %p\n",
        hr, (void *)af, (void *)entry );
    if (SUCCEEDED(hr) && af)
    {
        pvt = *(const struct reg_factory_vtbl * const *)af;
        for (i = 0; i < ARRAY_SIZE(canonical_arms); i++)
        {
            face = (void *)0xdeadbeef;
            hr = pvt->QueryInterface( af, canonical_arms[i], &face );
            ok( hr == S_OK && face == af,
                "static canonical arm %u hr %#lx face %p af %p\n", i, hr, face, (void *)af );
            if (SUCCEEDED(hr)) pvt->Release( face );
        }
        added = pvt->AddRef( af );
        released = pvt->Release( af );
        ok( added == 2 && released == 1, "static fixed refs %lu/%lu\n", added, released );
        memset( info, 0, sizeof(info) );
        ok( p_core_info( af, info ) == 0,
            "static factory must not resolve as a dynamic registry core\n" );
    }

    /* WinUI3 allowlist predicate and the dynamic registry exclusion hash. */
    for (i = 0; i < ARRAY_SIZE(winui3_cases); i++)
    {
        ok( p_allowed( winui3_cases[i].cls ) == winui3_cases[i].allowed,
            "winui3 allowlist %s -> %d expected %d\n",
            debugstr_w( winui3_cases[i].cls ), p_allowed( winui3_cases[i].cls ),
            winui3_cases[i].allowed );
    }
    for (i = 0; i < ARRAY_SIZE(excluded_names); i++)
    {
        ok( p_excluded( excluded_names[i] ) == TRUE,
            "excluded-name hash miss %s\n", debugstr_w( excluded_names[i] ) );
        af = NULL;
        hr = p_dyn_lookup( excluded_names[i], &af );
        ok( hr == E_NOINTERFACE && af == NULL,
            "dynamic lookup of excluded %s hr %#lx af %p\n",
            debugstr_w( excluded_names[i] ), hr, (void *)af );
    }
    ok( p_excluded( L"Windows.UI.Xaml.Controls.Grid" ) == FALSE,
        "Grid must not be in the excluded-name hash\n" );
    ok( p_excluded( L"Microsoft.UI.Xaml.Media.SolidColorBrush" ) == FALSE,
        "SolidColorBrush must not be in the excluded-name hash\n" );
    af = NULL;
    hr = p_raw_lookup( L"Windows.UI.Xaml.Application", &af );
    ok( hr == E_NOINTERFACE && af == NULL,
        "excluded Application raw lookup hr %#lx af %p\n", hr, (void *)af );
    af = NULL;
    hr = p_dyn_lookup( L"Bogus.Namespace.UnknownRegistryClass", &af );
    ok( hr == E_NOINTERFACE && af == NULL,
        "unknown dynamic prefix lookup hr %#lx af %p\n", hr, (void *)af );
    af = NULL;
    hr = p_raw_lookup( L"Bogus.Namespace.UnknownRegistryClass", &af );
    ok( hr == E_NOINTERFACE && af == NULL,
        "unknown activation lookup hr %#lx af %p\n", hr, (void *)af );
    memset( st2, 0, sizeof(st2) );
    p_stats( st2 );
    ok( st2[0] == cnt_before, "excluded/unknown lookups must not grow registry\n" );

    /* Dynamic factory descriptor + flat core wrappers. */
    af = NULL;
    hr = p_dyn_lookup( L"Windows.UI.Xaml.Controls.A4eRegistryProbe", &af );
    ok( hr == S_OK && af != NULL && af != (void *)0xdeadbeef,
        "dynamic probe lookup hr %#lx af %p\n", hr, (void *)af );
    if (!SUCCEEDED(hr) || !af) return;
    probe = af;
    memset( info, 0, sizeof(info) );
    ok( p_core_info( probe, info ) == 1, "dynamic probe core presence\n" );
    ok( info[0] == (0xbu /* FLAT|AGILE|FIXED */), "core flags %#llx\n",
        (unsigned long long)info[0] );
    ok( info[1] == 1, "core initial refs %llu\n", (unsigned long long)info[1] );
    ok( info[2] == 1, "core base is canonical activation slot\n" );
    ok( info[3] == 4, "core reject IID count %llu\n", (unsigned long long)info[3] );
    ok( info[4] == 1, "core flat face count %llu\n", (unsigned long long)info[4] );
    ok( info[5] == 1, "core type descriptor identity\n" );
    ok( info[6] == 1, "flat face 0 is slot 0\n" );
    ok( info[7] == 1 && info[8] == 1, "core base set and tracker hook left to fallback\n" );

    pvt = *(const struct reg_factory_vtbl * const *)probe;
    for (i = 0; i < ARRAY_SIZE(canonical_arms); i++)
    {
        face = (void *)0xdeadbeef;
        hr = pvt->QueryInterface( probe, canonical_arms[i], &face );
        ok( hr == S_OK && face == probe,
            "dynamic canonical arm %u hr %#lx face %p probe %p\n", i, hr, face, (void *)probe );
        if (SUCCEEDED(hr)) pvt->Release( face );
    }
    face = (void *)0xdeadbeef;
    hr = pvt->QueryInterface( probe, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL,
        "dynamic unknown QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = pvt->QueryInterface( probe, &IID_IReferenceTrackerTarget_t, &face );
    ok( hr == E_NOINTERFACE && face == NULL,
        "dynamic tracker target QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = pvt->QueryInterface( probe, &IID_IReferenceTracker_wine, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
        "dynamic tracker arm fallback hr %#lx face %p\n", hr, face );
    if (SUCCEEDED(hr) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
    check_interface( (void *)probe, &IID_IMarshal, FALSE );
    hr = pvt->QueryInterface( probe, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "dynamic null-out QI hr %#lx\n", hr );
    added = pvt->AddRef( probe );
    released = pvt->Release( probe );
    ok( added == 2 && released == 1, "dynamic fixed refs %lu/%lu\n", added, released );
    cnt = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = pvt->GetIids( probe, &cnt, &iids );
    ok( hr == S_OK && cnt == 0 && iids == NULL,
        "dynamic GetIids hr %#lx cnt %lu iids %p\n", hr, cnt, (void *)iids );
    hstr = NULL;
    hr = pvt->GetRuntimeClassName( probe, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw &&
        !wcscmp( raw, L"Windows.UI.Xaml.Controls.A4eRegistryProbe" ),
        "dynamic RCN hr %#lx raw %s\n", hr, debugstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );
    level = 0xdeadbeef;
    hr = pvt->GetTrustLevel( probe, &level );
    ok( hr == S_OK && level == BaseTrust, "dynamic TL hr %#lx level %d\n", hr, level );

    /* Class-specific statics face uses the copied vtbl: its canonical arm
     * resolves back to the activation identity and its refs are fixed. */
    face = NULL;
    hr = pvt->QueryInterface( probe, &IID_IThicknessHelperStatics_t, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef && face != (void *)probe,
        "dynamic statics QI hr %#lx face %p probe %p\n", hr, face, (void *)probe );
    if (SUCCEEDED(hr) && face)
    {
        const struct reg_factory_vtbl *svt = *(const struct reg_factory_vtbl * const *)face;
        memset( info, 0, sizeof(info) );
        ok( p_core_info( face, info ) == 1, "statics face resolves to dynamic core\n" );
        ok( info[0] == (0xbu /* FLAT|AGILE|FIXED */),
            "statics face core flags %#llx\n", (unsigned long long)info[0] );
        back = (void *)0xdeadbeef;
        hr = svt->QueryInterface( face, &IID_IUnknown, &back );
        ok( hr == S_OK && back == (void *)probe,
            "statics face canonical QI hr %#lx back %p probe %p\n", hr, back, (void *)probe );
        if (SUCCEEDED(hr)) svt->Release( back );
        added = svt->AddRef( face );
        released = svt->Release( face );
        ok( added == 2 && released == 1, "statics face fixed refs %lu/%lu\n", added, released );
        svt->Release( face );
    }

    memset( st, 0, sizeof(st) );
    p_stats( st );
    ok( st[0] == cnt_before + 1, "registry grew by one probe (%llu -> %llu)\n",
        (unsigned long long)cnt_before, (unsigned long long)st[0] );
    ok( st[3] == st[0], "every registry entry carries its flat core\n" );
    ok( st[4] == 1, "dynamic hash chain built\n" );
    ok( st[6] == st[0], "hash chain covers all %llu entries (%llu)\n",
        (unsigned long long)st[0], (unsigned long long)st[6] );
    af = NULL;
    hr = p_dyn_lookup( L"Windows.UI.Xaml.Controls.A4eRegistryProbe", &af );
    ok( hr == S_OK && af == probe, "dynamic probe cache hit hr %#lx af %p probe %p\n",
        hr, (void *)af, (void *)probe );

    /* 512-bucket chain collision: two class names landing in the same bucket
     * must both stay reachable after insertion. */
    for (i = 0; i < 512; i++)
    {
        UINT32 h = 2166136261u;
        const WCHAR *p;
        swprintf( col_tmp, ARRAY_SIZE(col_tmp), L"Windows.UI.Xaml.Controls.A4eCol%u", i );
        for (p = col_tmp; *p; p++) { h ^= (UINT32)*p; h *= 16777619u; }
        colhash[i] = h & 511;
    }
    b = 512; j = 512;
    for (i = 0; i < 512; i++)
        for (b = i + 1; b < 512; b++)
            if (colhash[i] == colhash[b]) { j = i; i = 512; break; }
    ok( j != 512, "no 512-bucket collision found among probe suffixes\n" );
    if (j != 512)
    {
        swprintf( col1_name, ARRAY_SIZE(col1_name), L"Windows.UI.Xaml.Controls.A4eCol%u", j );
        swprintf( col2_name, ARRAY_SIZE(col2_name), L"Windows.UI.Xaml.Controls.A4eCol%u", b );
        hr = p_dyn_lookup( col1_name, &col1 );
        ok( hr == S_OK && col1 != NULL, "collision name 1 create hr %#lx\n", hr );
        hr = p_dyn_lookup( col2_name, &col2 );
        ok( hr == S_OK && col2 != NULL, "collision name 2 create hr %#lx\n", hr );
        ok( col1 != col2, "collision entries are distinct %p/%p\n", (void *)col1, (void *)col2 );
        af = NULL; hr = p_dyn_lookup( col1_name, &af );
        ok( hr == S_OK && af == col1, "collision name 1 lookup hr %#lx af %p col %p\n",
            hr, (void *)af, (void *)col1 );
        af = NULL; hr = p_dyn_lookup( col2_name, &af );
        ok( hr == S_OK && af == col2, "collision name 2 lookup hr %#lx af %p col %p\n",
            hr, (void *)af, (void *)col2 );
    }

    /* Dynamic cache resize: grow past the current capacity; old and new
     * entries must stay reachable and the chain must cover every entry. */
    memset( st, 0, sizeof(st) );
    p_stats( st );
    cap_cur = (UINT32)st[1];
    cnt_before = (UINT32)st[0];
    target = cap_cur + 4;
    needed = target - cnt_before;
    ok( cap_cur >= cnt_before && needed > 0 && needed <= 512,
        "resize plan cap %u cnt %u needed %u\n", cap_cur, cnt_before, needed );
    if (needed > 0 && needed <= 512)
    {
        for (i = 0; i < needed; i++)
        {
            swprintf( rnames[i], ARRAY_SIZE(rnames[i]),
                      L"Windows.UI.Xaml.Controls.A4eResize%04u", i );
            af = NULL;
            hr = p_dyn_lookup( rnames[i], &af );
            ok( hr == S_OK && af != NULL, "resize create[%u] hr %#lx af %p\n", i, hr, (void *)af );
            rptrs[i] = af;
        }
        memset( st2, 0, sizeof(st2) );
        p_stats( st2 );
        ok( st2[0] == cnt_before + needed, "resize count %llu expected %u\n",
            (unsigned long long)st2[0], cnt_before + needed );
        ok( st2[1] > cap_cur, "capacity must grow: %llu -> %llu\n",
            (unsigned long long)cap_cur, (unsigned long long)st2[1] );
        ok( st2[1] >= st2[0], "capacity covers count %llu/%llu\n",
            (unsigned long long)st2[1], (unsigned long long)st2[0] );
        ok( st2[3] == st2[0], "resized entries all carry cores %llu/%llu\n",
            (unsigned long long)st2[3], (unsigned long long)st2[0] );
        ok( st2[6] == st2[0], "resized hash chain covers every entry %llu/%llu\n",
            (unsigned long long)st2[6], (unsigned long long)st2[0] );
        for (i = 0; i < needed; i++)
        {
            af = NULL;
            hr = p_dyn_lookup( rnames[i], &af );
            ok( hr == S_OK && af == rptrs[i],
                "resize lookup[%u] hr %#lx af %p created %p\n",
                i, hr, (void *)af, (void *)rptrs[i] );
        }
        af = NULL;
        hr = p_dyn_lookup( L"Windows.UI.Xaml.Controls.A4eRegistryProbe", &af );
        ok( hr == S_OK && af == probe, "pre-resize entry survives resize hr %#lx af %p\n",
            hr, (void *)af );
    }
}

/* Phase A4e: FontFamily factory/composable vtbl wrappers route slots 0..2
 * through the dynamic factory flat core; the slot 6/7 composable layout and
 * GetIids/RCN/TL quirks stay historical. */
static void test_WinrtCoreFontFactoryWrappers(void)
{
    static const GUID IID_IFontFamilyFactory_t =
        { 0xd5603377, 0x3dae, 0x4dcd, { 0xaf, 0x09, 0xf9, 0x49, 0x8e, 0x9e, 0xc6, 0x59 } };
    static const GUID IID_IFontFamilyFactory_WinUI3_t =
        { 0x52ad7af9, 0x37e6, 0x4297, { 0xa2, 0x38, 0x97, 0xfb, 0x6a, 0x40, 0x8d, 0x9e } };
    static const GUID IID_IFontFamily_t =
        { 0x92467e64, 0xd66a, 0x4cf4, { 0x93, 0x22, 0x3d, 0x23, 0xb3, 0xc0, 0xc3, 0x61 } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID bogus_iid =
        { 0x3d8a6f15, 0xc207, 0x4b9e, { 0x88, 0x61, 0xd4, 0x72, 0x05, 0xeb, 0x2c, 0x9f } };
    static const GUID * const canonical_arms[] =
    {
        &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory,
    };
    struct font_fac_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *ActivateInstance)( void *, IInspectable ** );
        HRESULT (WINAPI *CreateInstanceWithName)( void *, HSTRING, IInspectable *, IInspectable **, void ** );
    };
    struct font_fac_iface { const struct font_fac_vtbl *lpVtbl; };
    struct font_elem_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *get_Source)( void *, HSTRING * );
    };
    struct font_elem_iface { const struct font_elem_vtbl *lpVtbl; };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    UINT32 (WINAPI *p_core_info)( const void *, UINT64 * ) = NULL;
    struct font_fac_iface *fac = NULL, *canon = NULL;
    const struct font_fac_vtbl *vt;
    IInspectable *inst;
    HSTRING cls = NULL, hstr = NULL, in_h = NULL, out_h = NULL;
    const WCHAR *raw;
    ULONG cnt, added, released;
    IID *iids;
    TrustLevel level;
    UINT64 info[16];
    UINT32 i;
    void *face, *back;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_core_info = (void *)GetProcAddress( hmod, "uwp_test_dynamic_factory_core_info" );
    ok( !!p_core_info, "uwp_test_dynamic_factory_core_info not exported\n" );
    if (!p_core_info) return;

    WindowsCreateString( L"Windows.UI.Xaml.Media.FontFamily", 32, &cls );
    ok( cls != NULL, "create FontFamily class string\n" );
    hr = RoGetActivationFactory( cls, &IID_IFontFamilyFactory_t, (void **)&fac );
    ok( hr == S_OK && fac != NULL && fac != (void *)0xdeadbeef,
        "FontFamily factory (IFontFamilyFactory) hr %#lx fac %p\n", hr, (void *)fac );
    if (!SUCCEEDED(hr) || !fac) { WindowsDeleteString( cls ); return; }
    vt = fac->lpVtbl;

    memset( info, 0, sizeof(info) );
    ok( p_core_info( fac, info ) == 1, "font factory face resolves to dynamic core\n" );
    ok( info[0] == (0xbu /* FLAT|AGILE|FIXED */),
        "font core flags %#llx\n", (unsigned long long)info[0] );
    ok( info[1] == 1, "font core initial refs %llu\n", (unsigned long long)info[1] );
    ok( info[2] == 1, "font core base is canonical activation slot\n" );
    ok( info[3] == 4, "font core reject IID count %llu\n", (unsigned long long)info[3] );
    ok( info[4] == 1, "font core flat face count %llu\n", (unsigned long long)info[4] );
    ok( info[5] == 1 && info[6] == 1 && info[7] == 1 && info[8] == 1,
        "font core descriptor/base/tracker hook layout\n" );

    face = NULL;
    back = NULL;
    hr = vt->QueryInterface( fac, &IID_IActivationFactory, &back );
    ok( hr == S_OK && back != NULL && back != (void *)0xdeadbeef && back != (void *)fac,
        "font face -> IActivationFactory hr %#lx back %p fac %p\n", hr, back, (void *)fac );
    canon = back;
    for (i = 0; i < ARRAY_SIZE(canonical_arms); i++)
    {
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( fac, canonical_arms[i], &face );
        ok( hr == S_OK && face == (void *)canon,
            "font canonical arm %u hr %#lx face %p canon %p\n",
            i, hr, face, (void *)canon );
        if (SUCCEEDED(hr)) vt->Release( face );
    }
    if (canon)
    {
        memset( info, 0, sizeof(info) );
        ok( p_core_info( canon, info ) == 1 &&
            info[0] == (0xbu /* FLAT|AGILE|FIXED */),
            "canonical font activation face shares the dynamic core\n" );
    }
    face = NULL;
    hr = vt->QueryInterface( fac, &IID_IFontFamilyFactory_WinUI3_t, &face );
    ok( hr == S_OK && face == (void *)fac,
        "font WinUI3 factory alias hr %#lx face %p fac %p\n", hr, face, (void *)fac );
    if (canon)
    {
        face = NULL;
        hr = canon->lpVtbl->QueryInterface( canon, &IID_IFontFamilyFactory_t, &face );
        ok( hr == S_OK && face == (void *)fac,
            "canonical->IFontFamilyFactory hr %#lx face %p fac %p\n", hr, face, (void *)fac );
    }
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( fac, &bogus_iid, &face );
    ok( hr == E_NOINTERFACE && face == NULL, "font unknown QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( fac, &IID_IReferenceTrackerTarget_t, &face );
    ok( hr == E_NOINTERFACE && face == NULL,
        "font tracker target QI hr %#lx face %p\n", hr, face );
    face = (void *)0xdeadbeef;
    hr = vt->QueryInterface( fac, &IID_IReferenceTracker_wine, &face );
    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
        "font tracker arm fallback hr %#lx face %p\n", hr, face );
    if (SUCCEEDED(hr) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
    check_interface( (void *)fac, &IID_IMarshal, FALSE );
    hr = vt->QueryInterface( fac, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "font null-out QI hr %#lx\n", hr );
    added = vt->AddRef( fac );
    released = vt->Release( fac );
    ok( added == 2 && released == 1, "font fixed refs %lu/%lu\n", added, released );
    cnt = 0xdeadbeef; iids = (IID *)0xdeadbeef;
    hr = vt->GetIids( fac, &cnt, &iids );
    ok( hr == S_OK && cnt == 0 && iids == NULL,
        "font GetIids hr %#lx cnt %lu iids %p\n", hr, cnt, (void *)iids );
    hstr = NULL;
    hr = vt->GetRuntimeClassName( fac, &hstr );
    raw = hstr ? WindowsGetStringRawBuffer( hstr, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Media.FontFamily" ),
        "font RCN hr %#lx raw %s\n", hr, debugstr_w( raw ) );
    if (hstr) WindowsDeleteString( hstr );
    level = 0xdeadbeef;
    hr = vt->GetTrustLevel( fac, &level );
    ok( hr == S_OK && level == BaseTrust, "font TL hr %#lx level %d\n", hr, level );

    /* Historical slot 6 ActivateInstance and slot 7 named CreateInstance. */
    inst = (void *)0xdeadbeef;
    hr = vt->ActivateInstance( fac, &inst );
    ok( hr == S_OK && inst != NULL && (ULONG_PTR)inst >= 0x10000,
        "font ActivateInstance hr %#lx inst %p\n", hr, inst );
    if (SUCCEEDED(hr) && inst)
    {
        struct font_elem_iface *ff = NULL;
        hr = ((struct font_elem_iface *)inst)->lpVtbl->QueryInterface( inst, &IID_IFontFamily_t, (void **)&ff );
        ok( hr == S_OK && ff != NULL, "font instance QI IFontFamily hr %#lx\n", hr );
        if (ff) ff->lpVtbl->Release( ff );
        IUnknown_Release( (IUnknown *)inst );
    }
    hr = WindowsCreateString( L"Segoe UI", 8, &in_h );
    ok( hr == S_OK && in_h != NULL, "font create name string hr %#lx\n", hr );
    if (in_h)
    {
        struct font_elem_iface *ff = NULL;
        hr = vt->CreateInstanceWithName( fac, in_h, NULL, NULL, (void **)&ff );
        WindowsDeleteString( in_h );
        ok( hr == S_OK && ff != NULL, "font CreateInstanceWithName hr %#lx ff %p\n", hr, (void *)ff );
        if (ff)
        {
            struct font_elem_iface *ff2 = NULL;
            hr = ff->lpVtbl->QueryInterface( ff, &IID_IFontFamily_t, (void **)&ff2 );
            ok( hr == S_OK && ff2 != NULL, "font CreateInstanceWithName QI IFontFamily hr %#lx\n", hr );
            if (ff2)
            {
                hr = ff2->lpVtbl->get_Source( ff2, &out_h );
                raw = out_h ? WindowsGetStringRawBuffer( out_h, NULL ) : NULL;
                ok( hr == S_OK && raw && !wcscmp( raw, L"Segoe UI" ),
                    "font CreateInstanceWithName Source hr %#lx raw %s\n", hr, debugstr_w( raw ) );
                if (out_h) WindowsDeleteString( out_h );
                ff2->lpVtbl->Release( ff2 );
            }
            ff->lpVtbl->Release( ff );
        }
    }

    WindowsDeleteString( cls );
}

struct test_winui_ev_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *iface, REFIID iid, void **out );
    ULONG (WINAPI *AddRef)( void *iface );
    ULONG (WINAPI *Release)( void *iface );
    HRESULT (WINAPI *GetIids)( void *iface, ULONG *count, IID **iids );
    HRESULT (WINAPI *GetRuntimeClassName)( void *iface, HSTRING *name );
    HRESULT (WINAPI *GetTrustLevel)( void *iface, TrustLevel *level );
};

static void test_winui_ev_check_qi( const struct test_winui_ev_vtbl *vt, void *obj, const GUID *iid,
                                    void *expect, const char *label )
{
    void *face = (void *)0xdeadbeef;
    HRESULT hr = vt->QueryInterface( obj, iid, &face );

    ok( hr == S_OK && face == expect, "%s: QI hr %#lx face %p expect %p.\n", label, hr, face, expect );
    if (SUCCEEDED( hr ) && face)
    {
        const struct test_winui_ev_vtbl *facevt = *(const struct test_winui_ev_vtbl * const *)face;
        facevt->Release( face );
    }
}

static void test_winui_ev_check_no_iid( const struct test_winui_ev_vtbl *vt, void *obj,
                                        const GUID *iid, const char *label )
{
    void *face = (void *)0xdeadbeef;
    HRESULT hr = vt->QueryInterface( obj, iid, &face );

    ok( hr == E_NOINTERFACE && face == NULL, "%s: QI hr %#lx face %p.\n", label, hr, face );
}

static void test_winui_ev_check_inspectable( const struct test_winui_ev_vtbl *vt, void *obj,
                                             const char *label )
{
    HSTRING name = NULL;
    ULONG count = 0xdeadbeef;
    IID *iids = (IID *)0xdeadbeef;
    TrustLevel level = (TrustLevel)-1;
    const WCHAR *raw;
    HRESULT hr;

    hr = vt->GetIids( obj, &count, &iids );
    ok( hr == S_OK && count == 0 && iids == NULL, "%s: GetIids hr %#lx count %lu iids %p.\n",
        label, hr, count, iids );
    hr = vt->GetRuntimeClassName( obj, &name );
    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, L"Microsoft.UI.Xaml.XamlRoot" ),
        "%s: RCN hr %#lx raw %s.\n", label, hr, debugstr_w( raw ) );
    if (name) WindowsDeleteString( name );
    hr = vt->GetTrustLevel( obj, &level );
    ok( hr == S_OK && level == BaseTrust, "%s: TrustLevel hr %#lx level %d.\n", label, hr, level );
}

/* Phase B1: WinUI pointer/key/size/viewport event-args objects migrated to
 * winrt_object.h flat slots. */
static void test_WinrtCoreWinUIEventArgs(void)
{
    static const GUID IID_ISizeChangedEventArgs_WinUI3_t =
        { 0xfe76324e, 0x6dfb, 0x58b1, { 0x9d, 0xcd, 0x88, 0x6c, 0xa8, 0xf9, 0xa2, 0xea } };
    static const GUID IID_IEffectiveViewportChangedEventArgs_WinUI3_t =
        { 0x636e8159, 0x2d82, 0x538a, { 0x84, 0x83, 0xcd, 0x57, 0x6e, 0x41, 0xd0, 0xdf } };
    static const GUID IID_IPointerRoutedEventArgs_WinUI3_t =
        { 0x66e78a9a, 0x1bec, 0x5f92, { 0xb1, 0xa1, 0xea, 0x63, 0x34, 0xee, 0x51, 0x1c } };
    static const GUID IID_IPointer_WinUI3_t =
        { 0x1f9afbf5, 0x11a3, 0x5e68, { 0xaa, 0x1b, 0x72, 0xfe, 0xbf, 0xa0, 0xab, 0x23 } };
    static const GUID IID_IPointerPoint_WinUI3_t =
        { 0x0d430ee6, 0x252c, 0x59a4, { 0xb2, 0xa2, 0xd4, 0x42, 0x64, 0xdc, 0x6a, 0x40 } };
    static const GUID IID_IPointerPointProperties_WinUI3_t =
        { 0xd760ed77, 0x4b10, 0x57a5, { 0xb3, 0xcc, 0xd9, 0xbf, 0x34, 0x13, 0xe9, 0x96 } };
    static const GUID IID_IKeyRoutedEventArgs_WinUI3_t =
        { 0xee357007, 0xa2d6, 0x5c75, { 0x94, 0x31, 0x05, 0xfd, 0x66, 0xec, 0x79, 0x15 } };
    static const GUID IID_IRoutedEventArgs_WinUI3_t =
        { 0x0908c407, 0x1c7d, 0x5de3, { 0x9c, 0x50, 0xd9, 0x71, 0xc6, 0x2e, 0xc8, 0xec } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID bogus_iid =
        { 0x2a9b3f41, 0x6c17, 0x4d08, { 0x8e, 0x44, 0x91, 0x73, 0xd2, 0x0a, 0x5f, 0x1b } };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_args)( long ) = NULL;
    void *obj, *ptr_face, *pt_face, *props_face;
    const struct test_winui_ev_vtbl *vt, *pvt, *ptvt, *propvt;
    ULONG rel;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_args = (void *)GetProcAddress( hmod, "uwp_test_winui_event_args" );
    ok( !!p_args, "uwp_test_winui_event_args not exported\n" );
    if (!p_args) return;

    /* ---- SizeChangedEventArgs ---- */
    obj = p_args( 0 );
    ok( obj != NULL, "winui size args %p.\n", obj );
    if (!obj) return;
    vt = *(const struct test_winui_ev_vtbl * const *)obj;
    test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "size IUnknown" );
    test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "size IInspectable" );
    test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "size IAgileObject" );
    test_winui_ev_check_qi( vt, obj, &IID_ISizeChangedEventArgs_WinUI3_t, obj, "size own iid" );
    test_winui_ev_check_qi( vt, obj, &IID_IRoutedEventArgs_WinUI3_t, obj, "size routed iid" );
    test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "size bogus iid" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "size tracker wine" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_t, "size tracker target" );
    hr = vt->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "size QI null out hr %#lx.\n", hr );
    test_winui_ev_check_inspectable( vt, obj, "size inspectable" );
    rel = vt->AddRef( obj );
    ok( rel == 2, "size AddRef rel %lu.\n", rel );
    rel = vt->Release( obj );
    ok( rel == 1, "size Release rel %lu.\n", rel );
    rel = vt->Release( obj );
    ok( rel == 0, "size final Release rel %lu.\n", rel );

    /* ---- EffectiveViewportChangedEventArgs ---- */
    obj = p_args( 1 );
    ok( obj != NULL, "winui vp args %p.\n", obj );
    if (!obj) return;
    vt = *(const struct test_winui_ev_vtbl * const *)obj;
    test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "vp IUnknown" );
    test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "vp IInspectable" );
    test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "vp IAgileObject" );
    test_winui_ev_check_qi( vt, obj, &IID_IEffectiveViewportChangedEventArgs_WinUI3_t, obj, "vp own iid" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IRoutedEventArgs_WinUI3_t, "vp routed iid" );
    test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "vp bogus iid" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "vp tracker wine" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_t, "vp tracker target" );
    hr = vt->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "vp QI null out hr %#lx.\n", hr );
    test_winui_ev_check_inspectable( vt, obj, "vp inspectable" );
    rel = vt->AddRef( obj );
    ok( rel == 2, "vp AddRef rel %lu.\n", rel );
    rel = vt->Release( obj );
    ok( rel == 1, "vp Release rel %lu.\n", rel );
    rel = vt->Release( obj );
    ok( rel == 0, "vp final Release rel %lu.\n", rel );

    /* ---- KeyRoutedEventArgs ---- */
    obj = p_args( 3 );
    ok( obj != NULL, "winui key args %p.\n", obj );
    if (!obj) return;
    vt = *(const struct test_winui_ev_vtbl * const *)obj;
    test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "key IUnknown" );
    test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "key IInspectable" );
    test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "key IAgileObject" );
    test_winui_ev_check_qi( vt, obj, &IID_IKeyRoutedEventArgs_WinUI3_t, obj, "key own iid" );
    test_winui_ev_check_qi( vt, obj, &IID_IRoutedEventArgs_WinUI3_t, obj, "key routed iid" );
    test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "key bogus iid" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "key tracker wine" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_t, "key tracker target" );
    hr = vt->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "key QI null out hr %#lx.\n", hr );
    test_winui_ev_check_inspectable( vt, obj, "key inspectable" );
    rel = vt->AddRef( obj );
    ok( rel == 2, "key AddRef rel %lu.\n", rel );
    rel = vt->Release( obj );
    ok( rel == 1, "key Release rel %lu.\n", rel );
    rel = vt->Release( obj );
    ok( rel == 0, "key final Release rel %lu.\n", rel );

    /* ---- PointerRoutedEventArgs + IPointer + IPointerPoint + Properties ---- */
    obj = p_args( 2 );
    ok( obj != NULL, "winui ptr args %p.\n", obj );
    if (!obj) return;
    vt = *(const struct test_winui_ev_vtbl * const *)obj;
    test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "ptr IUnknown" );
    test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "ptr IInspectable" );
    test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "ptr IAgileObject" );
    test_winui_ev_check_qi( vt, obj, &IID_IPointerRoutedEventArgs_WinUI3_t, obj, "ptr args iid" );
    test_winui_ev_check_qi( vt, obj, &IID_IRoutedEventArgs_WinUI3_t, obj, "ptr routed iid" );
    test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "ptr bogus iid" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "ptr tracker wine" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_t, "ptr tracker target" );
    hr = vt->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "ptr QI null out hr %#lx.\n", hr );

    ptr_face = NULL;
    hr = vt->QueryInterface( obj, &IID_IPointer_WinUI3_t, &ptr_face );
    ok( hr == S_OK && ptr_face && ptr_face != obj && ptr_face != (void *)0xdeadbeef,
        "ptr IPointer QI hr %#lx face %p obj %p.\n", hr, ptr_face, obj );
    pt_face = NULL;
    hr = vt->QueryInterface( obj, &IID_IPointerPoint_WinUI3_t, &pt_face );
    ok( hr == S_OK && pt_face && pt_face != obj && pt_face != ptr_face,
        "ptr IPointerPoint QI hr %#lx face %p obj %p.\n", hr, pt_face, obj );
    props_face = NULL;
    hr = vt->QueryInterface( obj, &IID_IPointerPointProperties_WinUI3_t, &props_face );
    ok( hr == S_OK && props_face && props_face != obj && props_face != ptr_face &&
        props_face != pt_face, "ptr properties QI hr %#lx face %p obj %p.\n", hr, props_face, obj );
    if (!ptr_face || !pt_face || !props_face)
    {
        const struct test_winui_ev_vtbl *fv;

        if (ptr_face) { fv = *(const struct test_winui_ev_vtbl * const *)ptr_face; fv->Release( ptr_face ); }
        if (pt_face) { fv = *(const struct test_winui_ev_vtbl * const *)pt_face; fv->Release( pt_face ); }
        if (props_face) { fv = *(const struct test_winui_ev_vtbl * const *)props_face; fv->Release( props_face ); }
        vt->Release( obj );
        return;
    }

    pvt = *(const struct test_winui_ev_vtbl * const *)ptr_face;
    ptvt = *(const struct test_winui_ev_vtbl * const *)pt_face;
    propvt = *(const struct test_winui_ev_vtbl * const *)props_face;

    /* every face's canonical identity resolves back to slot 0 */
    test_winui_ev_check_qi( pvt, ptr_face, &IID_IUnknown, obj, "ptr-face IUnknown" );
    test_winui_ev_check_qi( pvt, ptr_face, &IID_IInspectable, obj, "ptr-face IInspectable" );
    test_winui_ev_check_qi( pvt, ptr_face, &IID_IAgileObject, obj, "ptr-face IAgileObject" );
    test_winui_ev_check_qi( pvt, ptr_face, &IID_IPointer_WinUI3_t, ptr_face, "ptr-face own iid" );
    test_winui_ev_check_qi( pvt, ptr_face, &IID_IPointerRoutedEventArgs_WinUI3_t, obj, "ptr-face args iid" );
    test_winui_ev_check_qi( pvt, ptr_face, &IID_IPointerPoint_WinUI3_t, pt_face, "ptr-face point iid" );
    test_winui_ev_check_qi( pvt, ptr_face, &IID_IPointerPointProperties_WinUI3_t, props_face,
                            "ptr-face props iid" );
    test_winui_ev_check_no_iid( pvt, ptr_face, &bogus_iid, "ptr-face bogus iid" );
    test_winui_ev_check_no_iid( pvt, ptr_face, &IID_IReferenceTracker_wine, "ptr-face tracker" );
    test_winui_ev_check_inspectable( pvt, ptr_face, "ptr-face inspectable" );

    test_winui_ev_check_qi( ptvt, pt_face, &IID_IUnknown, obj, "pt-face IUnknown" );
    test_winui_ev_check_qi( ptvt, pt_face, &IID_IInspectable, obj, "pt-face IInspectable" );
    test_winui_ev_check_qi( ptvt, pt_face, &IID_IAgileObject, obj, "pt-face IAgileObject" );
    test_winui_ev_check_qi( ptvt, pt_face, &IID_IPointerPoint_WinUI3_t, pt_face, "pt-face own iid" );
    test_winui_ev_check_qi( ptvt, pt_face, &IID_IPointer_WinUI3_t, ptr_face, "pt-face pointer iid" );
    test_winui_ev_check_qi( ptvt, pt_face, &IID_IPointerPointProperties_WinUI3_t, props_face,
                            "pt-face props iid" );
    test_winui_ev_check_no_iid( ptvt, pt_face, &IID_IKeyRoutedEventArgs_WinUI3_t, "pt-face key iid" );
    test_winui_ev_check_no_iid( ptvt, pt_face, &bogus_iid, "pt-face bogus iid" );
    test_winui_ev_check_no_iid( ptvt, pt_face, &IID_IReferenceTracker_wine, "pt-face tracker" );
    test_winui_ev_check_inspectable( ptvt, pt_face, "pt-face inspectable" );

    test_winui_ev_check_qi( propvt, props_face, &IID_IUnknown, obj, "props-face IUnknown" );
    test_winui_ev_check_qi( propvt, props_face, &IID_IInspectable, obj, "props-face IInspectable" );
    test_winui_ev_check_qi( propvt, props_face, &IID_IAgileObject, obj, "props-face IAgileObject" );
    test_winui_ev_check_qi( propvt, props_face, &IID_IPointerPointProperties_WinUI3_t, props_face,
                            "props-face own iid" );
    test_winui_ev_check_qi( propvt, props_face, &IID_IPointerPoint_WinUI3_t, pt_face, "props-face point iid" );
    test_winui_ev_check_no_iid( propvt, props_face, &bogus_iid, "props-face bogus iid" );
    test_winui_ev_check_no_iid( propvt, props_face, &IID_IReferenceTracker_wine, "props-face tracker" );
    test_winui_ev_check_inspectable( propvt, props_face, "props-face inspectable" );

    /* shared dynamic refcount across all four flat faces */
    rel = vt->AddRef( obj );
    ok( rel == 5, "ptr shared base AddRef rel %lu.\n", rel );
    rel = pvt->Release( ptr_face );
    ok( rel == 4, "ptr shared pointer-face Release rel %lu.\n", rel );
    rel = ptvt->Release( pt_face );
    ok( rel == 3, "ptr shared point-face Release rel %lu.\n", rel );
    rel = propvt->Release( props_face );
    ok( rel == 2, "ptr shared props-face Release rel %lu.\n", rel );
    rel = vt->Release( obj );
    ok( rel == 1, "ptr shared base Release rel %lu.\n", rel );
    rel = vt->Release( obj );
    ok( rel == 0, "ptr shared final Release rel %lu.\n", rel );
}

/* Phase B2a helpers: weak-reference ownership probe, owned-ref release probe,
 * empty/one-IID GetIids and RCN/TL parity checks. */
struct test_b2a_weak_ref
{
    const void *vtbl;
    LONG ref;
};
static LONG test_b2a_weak_releases;
static HRESULT WINAPI test_b2a_weak_qi( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ))
    {
        *out = iface;
        InterlockedIncrement( &((struct test_b2a_weak_ref *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI test_b2a_weak_addref( void *iface )
{
    return InterlockedIncrement( &((struct test_b2a_weak_ref *)iface)->ref );
}
static ULONG WINAPI test_b2a_weak_release( void *iface )
{
    InterlockedIncrement( &test_b2a_weak_releases );
    return InterlockedDecrement( &((struct test_b2a_weak_ref *)iface)->ref );
}
static HRESULT WINAPI test_b2a_weak_resolve( void *iface, REFIID iid, void **out )
{
    (void)iface;
    if (out) *out = NULL;
    return E_NOINTERFACE;
}
static const void *const test_b2a_weak_vtbl[] =
{
    test_b2a_weak_qi, test_b2a_weak_addref, test_b2a_weak_release, test_b2a_weak_resolve,
};

static void test_b2a_init_owned( struct test_agg_outer *o )
{
    memset( o, 0, sizeof(*o) );
    o->IInspectable_iface.lpVtbl = (const IInspectableVtbl *)&test_agg_outer_vtbl;
    o->ref = 1;
}
static void test_b2a_init_weak_ref( struct test_b2a_weak_ref *wr )
{
    memset( wr, 0, sizeof(*wr) );
    wr->vtbl = test_b2a_weak_vtbl;
    wr->ref = 1;
}
static void test_b2a_check_empty_iids( const struct test_winui_ev_vtbl *vt, void *obj,
                                       const char *label )
{
    ULONG count = 0xdeadbeef;
    IID *iids = (IID *)0xdeadbeef;
    HRESULT hr = vt->GetIids( obj, &count, &iids );

    ok( hr == S_OK && count == 0 && iids == NULL, "%s: GetIids hr %#lx count %lu iids %p.\n",
        label, hr, count, (void *)iids );
    if (iids && iids != (IID *)0xdeadbeef) CoTaskMemFree( iids );
}
static void test_b2a_check_one_iid( const struct test_winui_ev_vtbl *vt, void *obj,
                                    const GUID *expect, const char *label )
{
    ULONG count = 0xdeadbeef;
    IID *iids = (IID *)0xdeadbeef;
    HRESULT hr = vt->GetIids( obj, &count, &iids );

    ok( hr == S_OK && count == 1 && iids && IsEqualGUID( &iids[0], expect ),
        "%s: GetIids hr %#lx count %lu iids %p.\n", label, hr, count, (void *)iids );
    if (iids && iids != (IID *)0xdeadbeef) CoTaskMemFree( iids );
}
static void test_b2a_check_tl( const struct test_winui_ev_vtbl *vt, void *obj, const char *label )
{
    TrustLevel level = (TrustLevel)-1;
    HRESULT hr = vt->GetTrustLevel( obj, &level );
    ok( hr == S_OK && level == BaseTrust, "%s: TrustLevel hr %#lx level %d.\n", label, hr, level );
}
static void test_b2a_check_rcn( const struct test_winui_ev_vtbl *vt, void *obj,
                                const WCHAR *expect, const char *label )
{
    HSTRING name = NULL;
    const WCHAR *raw;
    HRESULT hr = vt->GetRuntimeClassName( obj, &name );
    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    ok( hr == S_OK && raw && !wcscmp( raw, expect ),
        "%s: RCN hr %#lx raw %s.\n", label, hr, debugstr_w( raw ) );
    if (name) WindowsDeleteString( name );
}
static void test_b2a_check_null_out( const struct test_winui_ev_vtbl *vt, void *obj,
                                     const char *label )
{
    HRESULT hr = vt->QueryInterface( obj, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "%s: QI null out hr %#lx.\n", label, hr );
}

/* Phase B2a: dialog/nav/selector argument/aux objects migrated to
 * winrt_object.h flat slots (KA/Execute/ContentDialog/async op/ASB/SplitView/
 * TeachingTip/TabView/SplitView SelectionChanged/CDP/key/observer callback). */
static void test_WinrtCoreDialogNavArgs(void)
{
    static const GUID IID_IKeyboardAcceleratorInvokedEventArgs_UWP_t =
        { 0xc00b03f2, 0x04e7, 0x4415, { 0xb1, 0x7d, 0xd7, 0x6b, 0x94, 0x90, 0xde, 0x2b } };
    static const GUID IID_IExecuteRequestedEventArgs_UWP_t =
        { 0xe07fa734, 0xa0b6, 0x5755, { 0x9e, 0x87, 0x24, 0xf5, 0x4c, 0xca, 0x93, 0x72 } };
    static const GUID IID_IContentDialogClosedEventArgs_UWP_t =
        { 0x905522ef, 0x2cba, 0x4af8, { 0xb6, 0x66, 0xcc, 0x36, 0xc2, 0x27, 0x32, 0xfb } };
    static const GUID IID_IAsyncOperation_ContentDialogResult_UWP_t =
        { 0x1f23bdd1, 0x06dc, 0x5be9, { 0x9a, 0x60, 0x0b, 0x4d, 0x94, 0xd4, 0xd7, 0x2c } };
    static const GUID IID_IAsyncInfo_cd_t =
        { 0x00000036, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID IID_IAutoSuggestBoxTextChangedEventArgs_UWP_t =
        { 0x3a6f7254, 0x1ed5, 0x4bc5, { 0xa0, 0x60, 0x65, 0x55, 0x30, 0xbc, 0xa6, 0xba } };
    static const GUID IID_IAutoSuggestBoxTextChangedEventArgs_Alt_UWP_t =
        { 0x38c5e3a3, 0x5f44, 0x47f4, { 0xa4, 0x50, 0x1c, 0x5e, 0x1f, 0x4d, 0x4b, 0x9f } };
    static const GUID IID_IAutoSuggestBoxQuerySubmittedEventArgs_UWP_t =
        { 0x78dcb116, 0x818a, 0x4cb5, { 0xbc, 0xa7, 0x38, 0x2c, 0xe6, 0xdd, 0xc9, 0x0d } };
    static const GUID IID_IAutoSuggestBoxQuerySubmittedEventArgs_Alt_UWP_t =
        { 0xd5f5b0d0, 0x7d72, 0x4c76, { 0x9e, 0x77, 0x28, 0xa3, 0xd5, 0xa2, 0xe7, 0x11 } };
    static const GUID IID_IAutoSuggestBoxSuggestionChosenEventArgs_UWP_t =
        { 0x396f7254, 0x1ed5, 0x4bc5, { 0xa0, 0x60, 0x65, 0x55, 0x30, 0xbc, 0xa6, 0xba } };
    static const GUID IID_ITabViewTabCloseRequestedEventArgs_t =
        { 0xba8ef6c1, 0x2084, 0x5c36, { 0x89, 0x2d, 0x3b, 0x05, 0x2e, 0x26, 0xeb, 0x38 } };
    static const GUID IID_IRoutedEventArgs_t =
        { 0x5c985ac6, 0xd802, 0x4b38, { 0xa2, 0x23, 0xbf, 0x07, 0x0c, 0x43, 0xfe, 0xdf } };
    static const GUID IID_ISelectionChangedEventArgs_local_t =
        { 0xc972d2dc, 0xb609, 0x4758, { 0x85, 0x1e, 0xa7, 0x99, 0xc2, 0x1d, 0xe9, 0x7d } };
    static const GUID IID_ICalendarDatePickerDateChangedEventArgs_UWP_t =
        { 0x60d90db2, 0x5010, 0x46ba, { 0x84, 0x2d, 0xa4, 0x15, 0x2c, 0x65, 0x04, 0xe7 } };
    static const GUID IID_IKeyRoutedEventArgs_UWP_t =
        { 0xd4cd3dfe, 0x4079, 0x42e9, { 0xa3, 0x9a, 0x30, 0x95, 0xd3, 0xf0, 0x49, 0xc6 } };
    static const GUID IID_ICharacterReceivedRoutedEventArgs_UWP_t =
        { 0x7849fd82, 0x48e4, 0x444d, { 0x94, 0x19, 0x93, 0xab, 0x88, 0x92, 0xc1, 0x07 } };
    static const GUID IID_BindableVectorChangedHandler_UWP_t =
        { 0x624cd4e1, 0xd007, 0x43b1, { 0x9c, 0x03, 0xaf, 0x4d, 0x3e, 0x62, 0x58, 0xc4 } };
    static const GUID IID_NotifyCollectionChangedHandler_UWP_t =
        { 0xca10b37c, 0xf382, 0x4591, { 0x85, 0x57, 0x5e, 0x24, 0x96, 0x52, 0x79, 0xb0 } };
    static const GUID IID_VectorChangedHandler_Obj_t =
        { 0xb423a801, 0xd35e, 0x56b9, { 0x81, 0x3b, 0x00, 0x88, 0x95, 0x36, 0xcb, 0x98 } };
    static const GUID IID_IReferenceTrackerTarget_UWP =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID IID_IReferenceTrackerTarget_UWP2 =
        { 0x64e71ddf, 0x2424, 0x4ec5, { 0x86, 0x27, 0x15, 0x05, 0x08, 0x96, 0xd9, 0xb6 } };
    static const GUID IID_IMarshal_t =
        { 0x00000003, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID bogus_iid =
        { 0x2a9b3f41, 0x6c17, 0x4d08, { 0x8e, 0x44, 0x91, 0x73, 0xd2, 0x0a, 0x5f, 0x1b } };
    static const WCHAR rcn_asb_tc[] = L"Windows.UI.Xaml.Controls.AutoSuggestBoxTextChangedEventArgs";
    static const WCHAR rcn_asb_qs[] = L"Windows.UI.Xaml.Controls.AutoSuggestBoxQuerySubmittedEventArgs";
    static const WCHAR rcn_asb_sc[] = L"Windows.UI.Xaml.Controls.AutoSuggestBoxSuggestionChosenEventArgs";
    static const WCHAR rcn_cdp[] = L"Windows.UI.Xaml.Controls.CalendarDatePickerDateChangedEventArgs";
    static const WCHAR rcn_key[] = L"Windows.UI.Xaml.Input.KeyRoutedEventArgs";
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_dialog)( long, void *, void * ) = NULL;
    void * (WINAPI *p_nav)( long, void *, void * ) = NULL;
    void * (WINAPI *p_selector)( long, void *, void * ) = NULL;
    const struct test_winui_ev_vtbl *vt, *ivt = NULL;
    struct test_agg_outer owned, owned2;
    struct test_b2a_weak_ref wr;
    void *obj, *info;
    ULONG rel;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_dialog = (void *)GetProcAddress( hmod, "uwp_test_dialog_args" );
    p_nav = (void *)GetProcAddress( hmod, "uwp_test_nav_args" );
    p_selector = (void *)GetProcAddress( hmod, "uwp_test_selector_args" );
    ok( !!p_dialog, "uwp_test_dialog_args not exported\n" );
    ok( !!p_nav, "uwp_test_nav_args not exported\n" );
    ok( !!p_selector, "uwp_test_selector_args not exported\n" );
    if (!p_dialog || !p_nav || !p_selector) return;

    /* ---- KeyboardAcceleratorInvokedEventArgs ---- */
    test_b2a_init_owned( &owned );
    obj = p_dialog( 0, &owned.IInspectable_iface, NULL );
    ok( obj != NULL, "dialog ka args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "dialog ka IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "dialog ka IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "dialog ka IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IKeyboardAcceleratorInvokedEventArgs_UWP_t, obj, "dialog ka own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "dialog ka bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "dialog ka tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP, "dialog ka tracker target" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP2, "dialog ka tracker target2" );
        test_b2a_check_null_out( vt, obj, "dialog ka" );
        test_b2a_check_empty_iids( vt, obj, "dialog ka" );
        test_b2a_check_tl( vt, obj, "dialog ka" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "dialog ka AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "dialog ka Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "dialog ka final Release rel %lu.\n", rel );
        ok( owned.ref == 1 && owned.release_cnt == 1,
            "dialog ka owned element ref %ld release_cnt %u.\n", owned.ref, owned.release_cnt );
    }

    /* ---- ExecuteRequestedEventArgs ---- */
    test_b2a_init_owned( &owned );
    obj = p_dialog( 1, &owned.IInspectable_iface, NULL );
    ok( obj != NULL, "dialog exec args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "dialog exec IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "dialog exec IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "dialog exec IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IExecuteRequestedEventArgs_UWP_t, obj, "dialog exec own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "dialog exec bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "dialog exec tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP, "dialog exec tracker target" );
        test_b2a_check_empty_iids( vt, obj, "dialog exec" );
        test_b2a_check_tl( vt, obj, "dialog exec" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "dialog exec AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "dialog exec Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "dialog exec final Release rel %lu.\n", rel );
        ok( owned.ref == 1 && owned.release_cnt == 1,
            "dialog exec owned param ref %ld release_cnt %u.\n", owned.ref, owned.release_cnt );
    }

    /* ---- ContentDialogClosedEventArgs ---- */
    obj = p_dialog( 2, NULL, NULL );
    ok( obj != NULL, "dialog closed args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "dialog closed IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "dialog closed IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "dialog closed IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IContentDialogClosedEventArgs_UWP_t, obj, "dialog closed own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "dialog closed bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "dialog closed tracker wine" );
        test_b2a_check_empty_iids( vt, obj, "dialog closed" );
        test_b2a_check_tl( vt, obj, "dialog closed" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "dialog closed AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "dialog closed Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "dialog closed final Release rel %lu.\n", rel );
    }

    /* ---- cd_async_op: two flat vtbl slots (op + AsyncInfo) ---- */
    test_b2a_init_owned( &owned );
    obj = p_dialog( 3, &owned.IInspectable_iface, NULL );
    ok( obj != NULL, "dialog async op %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "cd-op IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "cd-op IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "cd-op IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IAsyncOperation_ContentDialogResult_UWP_t, obj, "cd-op own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "cd-op bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "cd-op tracker wine" );
        test_b2a_check_null_out( vt, obj, "cd-op" );
        test_b2a_check_empty_iids( vt, obj, "cd-op" );
        test_b2a_check_tl( vt, obj, "cd-op" );

        info = NULL;
        hr = vt->QueryInterface( obj, &IID_IAsyncInfo_cd_t, &info );
        ok( hr == S_OK && info && info != obj, "cd-op info QI hr %#lx info %p obj %p.\n",
            hr, info, obj );
        if (info)
        {
            ivt = *(const struct test_winui_ev_vtbl * const *)info;
            /* historical cd_info_QI redirects canonical arms to op face */
            test_winui_ev_check_qi( ivt, info, &IID_IUnknown, obj, "cd-info->IUnknown op face" );
            test_winui_ev_check_qi( ivt, info, &IID_IInspectable, obj, "cd-info->IInspectable op face" );
            test_winui_ev_check_qi( ivt, info, &IID_IAgileObject, obj, "cd-info->IAgileObject op face" );
            test_winui_ev_check_qi( ivt, info, &IID_IAsyncOperation_ContentDialogResult_UWP_t, obj,
                                    "cd-info->async op iid op face" );
            test_winui_ev_check_qi( ivt, info, &IID_IAsyncInfo_cd_t, info, "cd-info own iid" );
            test_winui_ev_check_no_iid( ivt, info, &bogus_iid, "cd-info bogus iid" );
            test_winui_ev_check_no_iid( ivt, info, &IID_IReferenceTracker_wine, "cd-info tracker wine" );
            test_b2a_check_empty_iids( ivt, info, "cd-info" );
            test_b2a_check_tl( ivt, info, "cd-info" );
            rel = ivt->Release( info );
            ok( rel == 1, "cd-op info QI release rel %lu.\n", rel );

            rel = vt->AddRef( obj );
            ok( rel == 2, "cd-op shared AddRef rel %lu.\n", rel );
            rel = ivt->Release( info );
            ok( rel == 1, "cd-op shared info Release rel %lu.\n", rel );
            rel = vt->Release( obj );
            ok( rel == 0, "cd-op shared final Release rel %lu.\n", rel );
        }
        ok( owned.ref == 1 && owned.release_cnt == 1,
            "cd-op owned handler ref %ld release_cnt %u.\n", owned.ref, owned.release_cnt );
    }

    /* ---- SplitViewPaneClosingEventArgs: catch-all QI ---- */
    obj = p_dialog( 4, NULL, NULL );
    ok( obj != NULL, "dialog splitview closing args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "sv-close IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "sv-close IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "sv-close IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &bogus_iid, obj, "sv-close catch-all bogus" );
        test_winui_ev_check_qi( vt, obj, &IID_IMarshal_t, obj, "sv-close catch-all marshal" );
        test_winui_ev_check_qi( vt, obj, &IID_IReferenceTracker_wine, obj, "sv-close catch-all tracker wine" );
        test_winui_ev_check_qi( vt, obj, &IID_IReferenceTrackerTarget_UWP, obj, "sv-close catch-all tracker target" );
        test_b2a_check_null_out( vt, obj, "sv-close" );
        test_b2a_check_empty_iids( vt, obj, "sv-close" );
        test_b2a_check_tl( vt, obj, "sv-close" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "sv-close AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "sv-close Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "sv-close final Release rel %lu.\n", rel );
    }

    /* ---- TeachingTip Closing/Closed args: catch-all except rejects ---- */
    {
        const GUID *rejects[] =
        {
            &IID_IMarshal_t, &IID_IReferenceTracker_wine, &IID_IReferenceTrackerTarget_UWP, &IID_IReferenceTrackerTarget_UWP2
        };
        long kinds[] = { 5, 6 };
        unsigned int k;
        for (k = 0; k < sizeof(kinds) / sizeof(kinds[0]); k++)
        {
            const char *label = kinds[k] == 5 ? "tt-closing" : "tt-closed";
            obj = p_dialog( kinds[k], NULL, NULL );
            ok( obj != NULL, "%s args %p.\n", label, obj );
            if (!obj) continue;
            vt = *(const struct test_winui_ev_vtbl * const *)obj;
            test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, label );
            test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, label );
            test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, label );
            test_winui_ev_check_qi( vt, obj, &bogus_iid, obj, label );
            {
                unsigned int r;
                for (r = 0; r < sizeof(rejects) / sizeof(rejects[0]); r++)
                    test_winui_ev_check_no_iid( vt, obj, rejects[r], label );
            }
            test_b2a_check_null_out( vt, obj, label );
            test_b2a_check_empty_iids( vt, obj, label );
            test_b2a_check_tl( vt, obj, label );
            rel = vt->AddRef( obj );
            ok( rel == 2, "%s AddRef rel %lu.\n", label, rel );
            rel = vt->Release( obj );
            ok( rel == 1, "%s Release rel %lu.\n", label, rel );
            rel = vt->Release( obj );
            ok( rel == 0, "%s final Release rel %lu.\n", label, rel );
        }
    }

    /* ---- AutoSuggestBoxTextChangedEventArgs ---- */
    obj = p_dialog( 7, NULL, NULL );
    ok( obj != NULL, "dialog asb tc args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "asb-tc IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "asb-tc IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "asb-tc IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IAutoSuggestBoxTextChangedEventArgs_UWP_t, obj, "asb-tc own iid" );
        test_winui_ev_check_qi( vt, obj, &IID_IAutoSuggestBoxTextChangedEventArgs_Alt_UWP_t, obj, "asb-tc alt iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "asb-tc bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "asb-tc tracker wine" );
        test_b2a_check_one_iid( vt, obj, &IID_IAutoSuggestBoxTextChangedEventArgs_UWP_t, "asb-tc" );
        test_b2a_check_rcn( vt, obj, rcn_asb_tc, "asb-tc" );
        test_b2a_check_tl( vt, obj, "asb-tc" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "asb-tc AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "asb-tc Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "asb-tc final Release rel %lu.\n", rel );
    }

    /* ---- AutoSuggestBoxQuerySubmittedEventArgs ---- */
    test_b2a_init_owned( &owned );
    obj = p_dialog( 8, &owned.IInspectable_iface, NULL );
    ok( obj != NULL, "dialog asb qs args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "asb-qs IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "asb-qs IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "asb-qs IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IAutoSuggestBoxQuerySubmittedEventArgs_UWP_t, obj, "asb-qs own iid" );
        test_winui_ev_check_qi( vt, obj, &IID_IAutoSuggestBoxQuerySubmittedEventArgs_Alt_UWP_t, obj, "asb-qs alt iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "asb-qs bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "asb-qs tracker wine" );
        test_b2a_check_one_iid( vt, obj, &IID_IAutoSuggestBoxQuerySubmittedEventArgs_UWP_t, "asb-qs" );
        test_b2a_check_rcn( vt, obj, rcn_asb_qs, "asb-qs" );
        test_b2a_check_tl( vt, obj, "asb-qs" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "asb-qs AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "asb-qs Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "asb-qs final Release rel %lu.\n", rel );
        ok( owned.ref == 1 && owned.release_cnt == 1,
            "asb-qs owned suggestion ref %ld release_cnt %u.\n", owned.ref, owned.release_cnt );
    }

    /* ---- AutoSuggestBoxSuggestionChosenEventArgs ---- */
    test_b2a_init_owned( &owned );
    obj = p_dialog( 9, &owned.IInspectable_iface, NULL );
    ok( obj != NULL, "dialog asb sc args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "asb-sc IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "asb-sc IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "asb-sc IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IAutoSuggestBoxSuggestionChosenEventArgs_UWP_t, obj, "asb-sc own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "asb-sc bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "asb-sc tracker wine" );
        test_b2a_check_one_iid( vt, obj, &IID_IAutoSuggestBoxSuggestionChosenEventArgs_UWP_t, "asb-sc" );
        test_b2a_check_rcn( vt, obj, rcn_asb_sc, "asb-sc" );
        test_b2a_check_tl( vt, obj, "asb-sc" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "asb-sc AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "asb-sc Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "asb-sc final Release rel %lu.\n", rel );
        ok( owned.ref == 1 && owned.release_cnt == 1,
            "asb-sc owned item ref %ld release_cnt %u.\n", owned.ref, owned.release_cnt );
    }

    /* ---- TabViewTabCloseRequestedEventArgs ---- */
    test_b2a_init_owned( &owned );
    obj = p_nav( 0, &owned.IInspectable_iface, &owned.IInspectable_iface );
    ok( obj != NULL, "nav tab close args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "tab-close IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "tab-close IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "tab-close IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_ITabViewTabCloseRequestedEventArgs_t, obj, "tab-close own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "tab-close bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "tab-close tracker wine" );
        test_b2a_check_empty_iids( vt, obj, "tab-close" );
        test_b2a_check_tl( vt, obj, "tab-close" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "tab-close AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "tab-close Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "tab-close final Release rel %lu.\n", rel );
        ok( owned.ref == 1 && owned.release_cnt == 2,
            "tab-close owned item/tab ref %ld release_cnt %u.\n", owned.ref, owned.release_cnt );
    }

    /* ---- SelectionChangedEventArgs ---- */
    test_b2a_init_owned( &owned );
    obj = p_nav( 1, &owned.IInspectable_iface, &owned.IInspectable_iface );
    ok( obj != NULL, "nav selection args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "sel-args IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "sel-args IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "sel-args IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IRoutedEventArgs_t, obj, "sel-args routed iid" );
        test_winui_ev_check_qi( vt, obj, &IID_ISelectionChangedEventArgs_local_t, obj, "sel-args own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "sel-args bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "sel-args tracker wine" );
        test_b2a_check_empty_iids( vt, obj, "sel-args" );
        test_b2a_check_tl( vt, obj, "sel-args" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "sel-args AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "sel-args Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "sel-args final Release rel %lu.\n", rel );
        ok( owned.ref == 1 && owned.release_cnt == 2,
            "sel-args owned old/new ref %ld release_cnt %u.\n", owned.ref, owned.release_cnt );
    }

    /* ---- CalendarDatePickerDateChangedEventArgs ---- */
    test_b2a_init_owned( &owned );
    test_b2a_init_owned( &owned2 );
    obj = p_selector( 0, &owned.IInspectable_iface, &owned2.IInspectable_iface );
    ok( obj != NULL, "selector cdp args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "cdp-args IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "cdp-args IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "cdp-args IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_ICalendarDatePickerDateChangedEventArgs_UWP_t, obj,
                                "cdp-args own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "cdp-args bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "cdp-args tracker wine" );
        test_b2a_check_empty_iids( vt, obj, "cdp-args" );
        test_b2a_check_rcn( vt, obj, rcn_cdp, "cdp-args" );
        test_b2a_check_tl( vt, obj, "cdp-args" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "cdp-args AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "cdp-args Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "cdp-args final Release rel %lu.\n", rel );
        ok( owned.ref == 0 && owned.release_cnt == 1 && owned2.ref == 0 && owned2.release_cnt == 1,
            "cdp-args owned dates new ref %ld relcnt %u old ref %ld relcnt %u.\n",
            owned.ref, owned.release_cnt, owned2.ref, owned2.release_cnt );
    }

    /* ---- observable-vector observer callback ---- */
    test_b2a_weak_releases = 0;
    test_b2a_init_weak_ref( &wr );
    obj = p_selector( 1, &wr, NULL );
    ok( obj != NULL, "selector obsvec cb %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "obsvec-cb IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "obsvec-cb IAgileObject" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IInspectable, "obsvec-cb IInspectable declined" );
        test_winui_ev_check_qi( vt, obj, &IID_BindableVectorChangedHandler_UWP_t, obj,
                                "obsvec-cb bindable handler iid" );
        test_winui_ev_check_qi( vt, obj, &IID_NotifyCollectionChangedHandler_UWP_t, obj,
                                "obsvec-cb notify handler iid" );
        test_winui_ev_check_qi( vt, obj, &IID_VectorChangedHandler_Obj_t, obj,
                                "obsvec-cb vector handler iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "obsvec-cb bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "obsvec-cb tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP, "obsvec-cb tracker target" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "obsvec-cb AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "obsvec-cb Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "obsvec-cb final Release rel %lu.\n", rel );
        ok( wr.ref == 0 && test_b2a_weak_releases == 1,
            "obsvec-cb weak_ctrl ref %ld releases %ld.\n", wr.ref, test_b2a_weak_releases );
    }

    /* ---- KeyRoutedEventArgs / CharacterReceivedRoutedEventArgs ---- */
    obj = p_selector( 2, NULL, NULL );
    ok( obj != NULL, "selector key args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "key-args IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "key-args IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "key-args IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IKeyRoutedEventArgs_UWP_t, obj, "key-args own iid" );
        test_winui_ev_check_qi( vt, obj, &IID_ICharacterReceivedRoutedEventArgs_UWP_t, obj,
                                "key-args char iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "key-args bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "key-args tracker wine" );
        test_b2a_check_empty_iids( vt, obj, "key-args" );
        test_b2a_check_rcn( vt, obj, rcn_key, "key-args" );
        test_b2a_check_tl( vt, obj, "key-args" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "key-args AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "key-args Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "key-args final Release rel %lu.\n", rel );
    }
}

/* Phase B2b: page/framework/binding/ink argument & auxiliary objects migrated
 * to winrt_object.h flat slots (EffectiveViewportChangedEventArgs,
 * NavigationEventArgs/PageStackEntry, DP-changed/DC-changed args,
 * GeneralTransform, command handler, InkPresenter, NavigationView catch-all
 * args). */
static void test_WinrtCorePageBindingArgs(void)
{
    static const GUID IID_IEVC_t =
        { 0x55ee2e81, 0x1c18, 0x59ed, { 0xbd, 0x3d, 0xc4, 0xca, 0x8f, 0xa7, 0xd1, 0x90 } };
    static const GUID IID_INavigationEventArgs_UWP =
        { 0xb6aa9834, 0x6691, 0x44d1, { 0xbd, 0xf7, 0x58, 0x82, 0x0c, 0x27, 0xb0, 0xd0 } };
    static const GUID IID_INavigationEventArgs2_UWP =
        { 0xdbff71d9, 0x979a, 0x4b2e, { 0xa4, 0x9b, 0x3b, 0xb1, 0x7f, 0xde, 0xf5, 0x74 } };
    static const GUID IID_INavigationEventArgs_WinUI =
        { 0x876b70b4, 0x2923, 0x5785, { 0x9c, 0xea, 0x2e, 0x44, 0xaa, 0x07, 0x61, 0xbd } };
    static const GUID IID_IPageStackEntry_t =
        { 0xef8814a6, 0x9388, 0x4aca, { 0x85, 0x72, 0x40, 0x51, 0x94, 0x06, 0x90, 0x80 } };
    static const GUID IID_IDependencyObject_test =
        { 0x5c526665, 0xf60e, 0x4912, { 0xaf, 0x59, 0x5f, 0xe0, 0x68, 0x0f, 0x08, 0x9d } };
    static const GUID IID_IDPChangedArgs_t =
        { 0x81212c2b, 0x24d0, 0x4957, { 0xab, 0xc3, 0x22, 0x44, 0x70, 0xa9, 0x3a, 0x4e } };
    static const GUID IID_IRoutedClone_t =
        { 0x443ecc75, 0x7e5d, 0x48a5, { 0x93, 0x1a, 0x30, 0x0e, 0x46, 0xa4, 0x91, 0x6a } };
    static const GUID IID_IDCChangedArgs_t =
        { 0x7da68e21, 0x0b8f, 0x4f9f, { 0xa1, 0x43, 0xf8, 0xe7, 0x78, 0x01, 0x36, 0xa2 } };
    static const GUID IID_IGeneralTransform_t =
        { 0xa06798b7, 0xa2ec, 0x415f, { 0xad, 0xe2, 0xea, 0xde, 0x93, 0x33, 0xf2, 0xc7 } };
    static const GUID IID_IEventHandlerIInspectable_t =
        { 0xc50898f6, 0xc536, 0x5f47, { 0x85, 0x83, 0x8b, 0x2c, 0x24, 0x38, 0xa1, 0x3b } };
    static const GUID IID_EventHandler_UWP =
        { 0x9de1c535, 0x6ae1, 0x11e0, { 0x84, 0xe1, 0x18, 0xa9, 0x05, 0xbc, 0xc5, 0x3f } };
    static const GUID IID_IInkPresenter_t =
        { 0xa69b70e2, 0x887b, 0x458f, { 0xb1, 0x73, 0x4f, 0xe4, 0x43, 0x89, 0x30, 0xa3 } };
    static const GUID IID_IInkPresenter2_t =
        { 0xcf53e612, 0x9a34, 0x11e6, { 0x9f, 0x33, 0xa2, 0x4f, 0xc0, 0xd9, 0x64, 0x9c } };
    static const GUID IID_IInkUnprocessedInput_UWP =
        { 0xdb4445e0, 0x8398, 0x4921, { 0xac, 0x3b, 0xab, 0x97, 0x8c, 0x5b, 0xa2, 0x56 } };
    static const GUID IID_IInkStrokeInput_UWP =
        { 0xcf2ffe7b, 0x5e10, 0x43c6, { 0xa0, 0x80, 0x88, 0xf2, 0x6e, 0x1d, 0xc6, 0x7d } };
    static const GUID IID_IInkInputProcessingConfiguration_UWP =
        { 0x2778d85e, 0x33ca, 0x4b06, { 0xa6, 0xd3, 0xac, 0x39, 0x45, 0x11, 0x6d, 0x37 } };
    static const GUID IID_IInkSynchronizer_UWP =
        { 0x9b9ea160, 0xae9b, 0x45f9, { 0x84, 0x07, 0x4b, 0x49, 0x3b, 0x16, 0x36, 0x61 } };
    static const GUID IID_IReferenceTrackerTarget_UWP_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID IID_IReferenceTrackerTarget_UWP2_t =
        { 0x64e71ddf, 0x2424, 0x4ec5, { 0x86, 0x27, 0x15, 0x05, 0x08, 0x96, 0xd9, 0xb6 } };
    static const GUID IID_IMarshal_t =
        { 0x00000003, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID bogus_iid =
        { 0x2a9b3f41, 0x6c17, 0x4d08, { 0x8e, 0x44, 0x91, 0x73, 0xd2, 0x0a, 0x5f, 0x1b } };
    struct test_b2b_gt_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *get_Inverse)( void *, void ** );
        HRESULT (WINAPI *TransformPoint)( void *, UINT64, float * );
    };
    struct test_b2b_ink_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *get_IsInputEnabled)( void *, boolean * );
        HRESULT (WINAPI *put_IsInputEnabled)( void *, boolean );
        HRESULT (WINAPI *get_InputDeviceTypes)( void *, UINT32 * );
        HRESULT (WINAPI *put_InputDeviceTypes)( void *, UINT32 );
        HRESULT (WINAPI *get_UnprocessedInput)( void *, void ** );
    };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_page)( long, void *, void *, void * ) = NULL;
    void * (WINAPI *p_framework)( long, void * ) = NULL;
    void * (WINAPI *p_gt)( long, long ) = NULL;
    void * (WINAPI *p_cmd)( void * ) = NULL;
    void * (WINAPI *p_ink)( void *, void * ) = NULL;
    void * (WINAPI *p_nav)( long, void *, void * ) = NULL;
    const struct test_winui_ev_vtbl *vt = NULL, *vt2 = NULL, *fvt = NULL;
    const struct test_b2b_gt_vtbl *gvt = NULL, *igvt = NULL;
    const struct test_b2b_ink_vtbl *ivt = NULL;
    struct test_agg_outer owned_a, owned_b, owned_c;
    struct test_b2a_weak_ref wr;
    void *obj, *face2, *unproc, *strokein, *proccfg, *sync, *gu, *inv;
    LONG weak_before;
    HSTRING hname = NULL;
    const WCHAR *raw;
    ULONG rel, count;
    IID *iids;
    HRESULT hr;
    float pts[2];
    UINT64 bits;
    float px = 100.0f, py = 50.0f;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_page = (void *)GetProcAddress( hmod, "uwp_test_page_args" );
    p_framework = (void *)GetProcAddress( hmod, "uwp_test_framework_args" );
    p_gt = (void *)GetProcAddress( hmod, "uwp_test_general_transform_args" );
    p_cmd = (void *)GetProcAddress( hmod, "uwp_test_cmd_handler" );
    p_ink = (void *)GetProcAddress( hmod, "uwp_test_ink_presenter_args" );
    p_nav = (void *)GetProcAddress( hmod, "uwp_test_nav_args" );
    ok( !!p_page, "uwp_test_page_args not exported\n" );
    ok( !!p_framework, "uwp_test_framework_args not exported\n" );
    ok( !!p_gt, "uwp_test_general_transform_args not exported\n" );
    ok( !!p_cmd, "uwp_test_cmd_handler not exported\n" );
    ok( !!p_ink, "uwp_test_ink_presenter_args not exported\n" );
    ok( !!p_nav, "uwp_test_nav_args not exported\n" );
    if (!p_page || !p_framework || !p_gt || !p_cmd || !p_ink || !p_nav) return;

    /* ---- EffectiveViewportChangedEventArgs ---- */
    obj = p_page( 10, NULL, NULL, NULL );
    ok( obj != NULL, "evc args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "evc IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "evc IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "evc IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IEVC_t, obj, "evc own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "evc bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "evc tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "evc tracker target" );
        test_b2a_check_null_out( vt, obj, "evc" );
        test_b2a_check_empty_iids( vt, obj, "evc" );
        test_b2a_check_rcn( vt, obj, L"Windows.UI.Xaml.EffectiveViewportChangedEventArgs", "evc" );
        test_b2a_check_tl( vt, obj, "evc" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "evc AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "evc Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "evc final Release rel %lu.\n", rel );
    }

    /* ---- NavigationEventArgs: two flat vtbl slots (UWP+WinUI & v2) ---- */
    test_b2a_init_owned( &owned_a );
    test_b2a_init_owned( &owned_b );
    test_b2a_init_owned( &owned_c );
    obj = p_page( 11, &owned_a.IInspectable_iface, &owned_b.IInspectable_iface, &owned_c.IInspectable_iface );
    ok( obj != NULL, "nav args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "nav IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "nav IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "nav IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_INavigationEventArgs_UWP, obj, "nav own iid" );
        test_winui_ev_check_qi( vt, obj, &IID_INavigationEventArgs_WinUI, obj, "nav winui iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "nav bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "nav tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "nav tracker target" );
        test_b2a_check_null_out( vt, obj, "nav" );

        face2 = NULL;
        hr = vt->QueryInterface( obj, &IID_INavigationEventArgs2_UWP, &face2 );
        ok( hr == S_OK && face2 && face2 != obj, "nav v2 QI hr %#lx face %p obj %p.\n",
            hr, face2, obj );
        if (face2)
        {
            vt2 = *(const struct test_winui_ev_vtbl * const *)face2;
            test_winui_ev_check_qi( vt2, face2, &IID_IUnknown, obj, "nav-v2 IUnknown" );
            test_winui_ev_check_qi( vt2, face2, &IID_IInspectable, obj, "nav-v2 IInspectable" );
            test_winui_ev_check_qi( vt2, face2, &IID_IAgileObject, obj, "nav-v2 IAgileObject" );
            test_winui_ev_check_qi( vt2, face2, &IID_INavigationEventArgs_UWP, obj, "nav-v2 uwp iid" );
            test_winui_ev_check_qi( vt2, face2, &IID_INavigationEventArgs_WinUI, obj, "nav-v2 winui iid" );
            test_winui_ev_check_qi( vt2, face2, &IID_INavigationEventArgs2_UWP, face2, "nav-v2 own iid" );
            test_winui_ev_check_no_iid( vt2, face2, &bogus_iid, "nav-v2 bogus iid" );
            test_winui_ev_check_no_iid( vt2, face2, &IID_IReferenceTracker_wine, "nav-v2 tracker" );
        }

        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = vt->GetIids( obj, &count, &iids );
        ok( hr == S_OK && count == 2 && iids &&
            IsEqualGUID( &iids[0], &IID_INavigationEventArgs_UWP ) &&
            IsEqualGUID( &iids[1], &IID_INavigationEventArgs2_UWP ),
            "nav GetIids hr %#lx count %lu iids %p.\n", hr, count, (void *)iids );
        if (iids && iids != (IID *)0xdeadbeef) CoTaskMemFree( iids );

        hname = NULL;
        hr = vt->GetRuntimeClassName( obj, &hname );
        raw = hname ? WindowsGetStringRawBuffer( hname, NULL ) : NULL;
        ok( hr == S_OK && raw &&
            (!wcscmp( raw, L"Windows.UI.Xaml.Navigation.NavigationEventArgs" ) ||
             !wcscmp( raw, L"Microsoft.UI.Xaml.Navigation.NavigationEventArgs" )),
            "nav RCN hr %#lx raw %s.\n", hr, debugstr_w( raw ) );
        if (hname) WindowsDeleteString( hname );
        test_b2a_check_tl( vt, obj, "nav" );

        rel = vt->AddRef( obj );
        ok( rel == 3, "nav AddRef rel %lu.\n", rel );
        if (face2)
        {
            rel = vt2->Release( face2 );
            ok( rel == 2, "nav v2 Release rel %lu.\n", rel );
        }
        else rel = vt->Release( obj );
        rel = vt->Release( obj );
        ok( rel == 1, "nav Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "nav final Release rel %lu.\n", rel );
        ok( owned_a.ref == 1 && owned_a.release_cnt == 1 &&
            owned_b.ref == 1 && owned_b.release_cnt == 1 &&
            owned_c.ref == 1 && owned_c.release_cnt == 1,
            "nav owned refs %ld/%ld/%ld releases %u/%u/%u.\n",
            owned_a.ref, owned_b.ref, owned_c.ref,
            owned_a.release_cnt, owned_b.release_cnt, owned_c.release_cnt );
    }

    /* ---- PageStackEntry: pse face table + v2 slot quirk ---- */
    test_b2a_init_owned( &owned_a );
    test_b2a_init_owned( &owned_b );
    test_b2a_init_owned( &owned_c );
    obj = p_page( 12, &owned_a.IInspectable_iface, &owned_b.IInspectable_iface, &owned_c.IInspectable_iface );
    ok( obj != NULL, "pse args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "pse IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "pse IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "pse IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IPageStackEntry_t, obj, "pse own iid" );
        test_winui_ev_check_qi( vt, obj, &IID_IDependencyObject_test, obj, "pse depobj iid" );
        test_winui_ev_check_qi( vt, obj, &IID_INavigationEventArgs_UWP, obj, "pse nav iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_INavigationEventArgs_WinUI, "pse winui decline" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "pse bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "pse tracker wine" );
        test_b2a_check_null_out( vt, obj, "pse" );
        test_b2a_check_one_iid( vt, obj, &IID_IPageStackEntry_t, "pse" );
        test_b2a_check_rcn( vt, obj, L"Windows.UI.Xaml.Navigation.PageStackEntry", "pse" );
        test_b2a_check_tl( vt, obj, "pse" );

        face2 = NULL;
        hr = vt->QueryInterface( obj, &IID_INavigationEventArgs2_UWP, &face2 );
        ok( hr == S_OK && face2 && face2 != obj, "pse v2 QI hr %#lx face %p obj %p.\n",
            hr, face2, obj );
        if (face2)
        {
            vt2 = *(const struct test_winui_ev_vtbl * const *)face2;
            /* Historical slot-1 quirk: pse's INavigationEventArgs2 face routes
             * through uwp_nea_QI, so it serves only nea faces. */
            test_winui_ev_check_qi( vt2, face2, &IID_IUnknown, obj, "pse-v2 IUnknown" );
            test_winui_ev_check_qi( vt2, face2, &IID_INavigationEventArgs_UWP, obj, "pse-v2 uwp iid" );
            test_winui_ev_check_qi( vt2, face2, &IID_INavigationEventArgs_WinUI, obj, "pse-v2 winui iid" );
            test_winui_ev_check_qi( vt2, face2, &IID_INavigationEventArgs2_UWP, face2, "pse-v2 own iid" );
            test_winui_ev_check_no_iid( vt2, face2, &IID_IPageStackEntry_t, "pse-v2 pse decline" );
            test_winui_ev_check_no_iid( vt2, face2, &IID_IDependencyObject_test, "pse-v2 depobj decline" );
            test_winui_ev_check_no_iid( vt2, face2, &bogus_iid, "pse-v2 bogus iid" );
        }

        rel = vt->AddRef( obj );
        ok( rel == 3, "pse AddRef rel %lu.\n", rel );
        if (face2)
        {
            rel = vt2->Release( face2 );
            ok( rel == 2, "pse v2 Release rel %lu.\n", rel );
        }
        else rel = vt->Release( obj );
        rel = vt->Release( obj );
        ok( rel == 1, "pse Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "pse final Release rel %lu.\n", rel );
        ok( owned_a.ref == 1 && owned_a.release_cnt == 1 &&
            owned_b.ref == 1 && owned_b.release_cnt == 1 &&
            owned_c.ref == 1 && owned_c.release_cnt == 1,
            "pse owned refs %ld/%ld/%ld releases %u/%u/%u.\n",
            owned_a.ref, owned_b.ref, owned_c.ref,
            owned_a.release_cnt, owned_b.release_cnt, owned_c.release_cnt );
    }

    /* ---- NavigationEventArgs URI ownership path ---- */
    test_b2a_init_owned( &owned_c );
    obj = p_page( 13, NULL, NULL, &owned_c.IInspectable_iface );
    ok( obj != NULL, "nav uri args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        rel = vt->Release( obj );
        ok( rel == 0, "nav-uri final Release rel %lu.\n", rel );
        ok( owned_c.ref == 1 && owned_c.release_cnt == 1,
            "nav-uri owned uri ref %ld release_cnt %u.\n", owned_c.ref, owned_c.release_cnt );
    }

    /* ---- DependencyPropertyChangedEventArgs ---- */
    test_b2a_init_owned( &owned_a );
    test_b2a_init_owned( &owned_b );
    obj = p_page( 14, &owned_a.IInspectable_iface, &owned_b.IInspectable_iface, NULL );
    ok( obj != NULL, "dp args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "dp IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "dp IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "dp IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IDPChangedArgs_t, obj, "dp own iid" );
        test_winui_ev_check_qi( vt, obj, &IID_IRoutedClone_t, obj, "dp routed clone iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "dp bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "dp tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "dp tracker target" );
        test_b2a_check_null_out( vt, obj, "dp" );
        test_b2a_check_empty_iids( vt, obj, "dp" );
        test_b2a_check_rcn( vt, obj, L"Windows.UI.Xaml.DependencyPropertyChangedEventArgs", "dp" );
        test_b2a_check_tl( vt, obj, "dp" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "dp AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "dp Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "dp final Release rel %lu.\n", rel );
        ok( owned_a.ref == 1 && owned_a.release_cnt == 1 &&
            owned_b.ref == 1 && owned_b.release_cnt == 1,
            "dp owned refs %ld/%ld releases %u/%u.\n",
            owned_a.ref, owned_b.ref, owned_a.release_cnt, owned_b.release_cnt );
    }

    /* ---- routed fallback static dp args: historical 0x100000 refs ---- */
    obj = p_page( 15, NULL, NULL, NULL );
    ok( obj != NULL, "dp fallback %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "dp-fb IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IDPChangedArgs_t, obj, "dp-fb own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "dp-fb bogus iid" );
        test_b2a_check_empty_iids( vt, obj, "dp-fb" );
        rel = vt->AddRef( obj );
        ok( rel == 0x100001, "dp-fb AddRef rel %#lx.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0x100000, "dp-fb Release rel %#lx.\n", rel );
    }

    /* ---- DataContextChangedEventArgs ---- */
    test_b2a_init_owned( &owned_a );
    obj = p_framework( 0, &owned_a.IInspectable_iface );
    ok( obj != NULL, "dc args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "dc IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "dc IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "dc IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IDCChangedArgs_t, obj, "dc own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "dc bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "dc tracker wine" );
        test_b2a_check_null_out( vt, obj, "dc" );
        test_b2a_check_empty_iids( vt, obj, "dc" );
        test_b2a_check_rcn( vt, obj, L"Windows.UI.Xaml.DataContextChangedEventArgs", "dc" );
        test_b2a_check_tl( vt, obj, "dc" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "dc AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "dc Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "dc final Release rel %lu.\n", rel );
        ok( owned_a.ref == 1 && owned_a.release_cnt == 1,
            "dc owned new_val ref %ld release_cnt %u.\n", owned_a.ref, owned_a.release_cnt );
    }

    /* ---- GeneralTransform ---- */
    obj = p_gt( 5, -2 );
    ok( obj != NULL, "general transform %p.\n", obj );
    if (obj)
    {
        gvt = *(const struct test_b2b_gt_vtbl * const *)obj;
        vt = (const struct test_winui_ev_vtbl *)gvt;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "gt IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "gt IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "gt IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IGeneralTransform_t, obj, "gt own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "gt bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "gt tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "gt tracker target" );
        test_b2a_check_null_out( vt, obj, "gt" );
        test_b2a_check_empty_iids( vt, obj, "gt" );
        test_b2a_check_rcn( vt, obj, L"Windows.UI.Xaml.Media.GeneralTransform", "gt" );
        test_b2a_check_tl( vt, obj, "gt" );

        px = 100.0f; py = 50.0f;
        memcpy( &bits, &px, 4 );
        memcpy( (char *)&bits + 4, &py, 4 );
        pts[0] = pts[1] = -1.0f;
        hr = gvt->TransformPoint( obj, bits, pts );
        ok( hr == S_OK && pts[0] == 105.0f && pts[1] == 48.0f,
            "gt TransformPoint hr %#lx pts %.2f/%.2f.\n", hr, pts[0], pts[1] );

        inv = NULL;
        hr = gvt->get_Inverse( obj, &inv );
        ok( hr == S_OK && inv && inv != obj, "gt Inverse hr %#lx inv %p obj %p.\n",
            hr, inv, obj );
        if (inv)
        {
            igvt = *(const struct test_b2b_gt_vtbl * const *)inv;
            pts[0] = pts[1] = -1.0f;
            hr = igvt->TransformPoint( inv, bits, pts );
            ok( hr == S_OK && pts[0] == 95.0f && pts[1] == 52.0f,
                "gt inverse point hr %#lx pts %.2f/%.2f.\n", hr, pts[0], pts[1] );
            rel = igvt->Release( inv );
            ok( rel == 0, "gt inverse Release rel %lu.\n", rel );
        }
        rel = vt->AddRef( obj );
        ok( rel == 2, "gt AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "gt Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "gt final Release rel %lu.\n", rel );
    }

    /* ---- Command CanExecuteChanged event handler (4-slot vtbl) ---- */
    weak_before = test_b2a_weak_releases;
    test_b2a_init_weak_ref( &wr );
    obj = p_cmd( &wr );
    ok( obj != NULL, "cmd handler %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "cmd IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "cmd IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IEventHandlerIInspectable_t, obj, "cmd evh-iins" );
        test_winui_ev_check_qi( vt, obj, &IID_EventHandler_UWP, obj, "cmd evh-uwp" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IInspectable, "cmd inspectable reject" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "cmd bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "cmd tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "cmd tracker target" );
        test_b2a_check_null_out( vt, obj, "cmd" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "cmd AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "cmd Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "cmd final Release rel %lu.\n", rel );
        ok( wr.ref == 0 && test_b2a_weak_releases == weak_before + 1,
            "cmd weak_btn ref %ld releases %ld (before %ld).\n",
            wr.ref, test_b2a_weak_releases, weak_before );
    }

    /* ---- InkPresenter: six flat slots, subface QI quirks, destroy cleanup ---- */
    test_b2a_init_owned( &owned_a );
    test_b2a_init_owned( &owned_b );
    obj = p_ink( &owned_a.IInspectable_iface, &owned_b.IInspectable_iface );
    ok( obj != NULL, "ink presenter %p.\n", obj );
    if (obj)
    {
        ivt = *(const struct test_b2b_ink_vtbl * const *)obj;
        vt = (const struct test_winui_ev_vtbl *)ivt;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "ink IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "ink IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "ink IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IInkPresenter_t, obj, "ink own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "ink bogus iid" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "ink tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "ink tracker target" );
        test_b2a_check_null_out( vt, obj, "ink" );
        test_b2a_check_empty_iids( vt, obj, "ink" );
        test_b2a_check_rcn( vt, obj, L"Windows.UI.Input.Inking.InkPresenter", "ink" );
        test_b2a_check_tl( vt, obj, "ink" );

        rel = ivt->AddRef( obj );
        ok( rel == 2, "ink AddRef rel %lu.\n", rel );

        face2 = unproc = strokein = proccfg = sync = NULL;
        hr = ivt->QueryInterface( obj, &IID_IInkPresenter2_t, &face2 );
        ok( hr == S_OK && face2 && face2 != obj, "ink v2 QI hr %#lx face %p obj %p.\n",
            hr, face2, obj );
        if (face2)
        {
            fvt = *(const struct test_winui_ev_vtbl * const *)face2;
            test_winui_ev_check_qi( fvt, face2, &IID_IUnknown, obj, "ink-v2 IUnknown" );
            test_winui_ev_check_qi( fvt, face2, &IID_IInspectable, obj, "ink-v2 IInspectable" );
            test_winui_ev_check_qi( fvt, face2, &IID_IAgileObject, obj, "ink-v2 IAgileObject" );
            test_winui_ev_check_qi( fvt, face2, &IID_IInkPresenter2_t, face2, "ink-v2 own iid" );
            test_winui_ev_check_qi( fvt, face2, &IID_IInkPresenter_t, obj, "ink-v2 ink1 iid" );
            test_b2a_check_empty_iids( fvt, face2, "ink-v2" );
        }

        hr = ivt->QueryInterface( obj, &IID_IInkUnprocessedInput_UWP, &unproc );
        ok( hr == S_OK && unproc && unproc != obj && unproc != face2,
            "ink unproc QI hr %#lx face %p.\n", hr, unproc );
        hr = ivt->QueryInterface( obj, &IID_IInkStrokeInput_UWP, &strokein );
        ok( hr == S_OK && strokein && strokein != obj && strokein != unproc && strokein != face2,
            "ink strokein QI hr %#lx face %p.\n", hr, strokein );
        hr = ivt->QueryInterface( obj, &IID_IInkInputProcessingConfiguration_UWP, &proccfg );
        ok( hr == S_OK && proccfg && proccfg != obj && proccfg != unproc && proccfg != strokein &&
            proccfg != face2, "ink proccfg QI hr %#lx face %p.\n", hr, proccfg );
        hr = ivt->QueryInterface( obj, &IID_IInkSynchronizer_UWP, &sync );
        ok( hr == S_OK && sync && sync != obj && sync != unproc && sync != strokein &&
            sync != proccfg && sync != face2, "ink sync QI hr %#lx face %p.\n", hr, sync );

        if (unproc)
        {
            fvt = *(const struct test_winui_ev_vtbl * const *)unproc;
            /* Preserved historical quirk: arriving on a subface routes
             * unmatched/cross IIDs to that subface itself. */
            test_winui_ev_check_qi( fvt, unproc, &bogus_iid, unproc, "ink-unproc catch-all bogus" );
            test_winui_ev_check_qi( fvt, unproc, &IID_IInkStrokeInput_UWP, unproc,
                                    "ink-unproc cross iid quirk" );
            test_winui_ev_check_qi( fvt, unproc, &IID_IUnknown, obj, "ink-unproc IUnknown" );
        }

        gu = NULL;
        hr = ivt->get_UnprocessedInput( obj, &gu );
        ok( hr == S_OK && gu == unproc, "ink get_UnprocessedInput hr %#lx gu %p unproc %p.\n",
            hr, gu, unproc );
        if (gu) vt->Release( gu );

        if (face2) vt->Release( face2 );
        if (unproc) vt->Release( unproc );
        if (strokein) vt->Release( strokein );
        if (proccfg) vt->Release( proccfg );
        if (sync) vt->Release( sync );

        rel = vt->Release( obj );
        ok( rel == 1, "ink Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "ink final Release rel %lu.\n", rel );
        ok( owned_a.ref == 1 && owned_a.release_cnt == 1 &&
            owned_b.ref == 1 && owned_b.release_cnt == 1,
            "ink owned refs %ld/%ld releases %u/%u.\n",
            owned_a.ref, owned_b.ref, owned_a.release_cnt, owned_b.release_cnt );
    }

    /* ---- NavigationView catch-all args (framework nav args) ---- */
    test_b2a_init_owned( &owned_a );
    obj = p_nav( 2, &owned_a.IInspectable_iface, NULL );
    ok( obj != NULL, "navview args %p.\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "navview IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "navview IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "navview IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &bogus_iid, obj, "navview catch-all bogus" );
        test_winui_ev_check_qi( vt, obj, &IID_IMarshal_t, obj, "navview catch-all marshal" );
        test_winui_ev_check_qi( vt, obj, &IID_IReferenceTracker_wine, obj, "navview catch-all tracker" );
        test_b2a_check_null_out( vt, obj, "navview" );
        test_b2a_check_empty_iids( vt, obj, "navview" );
        hname = NULL;
        hr = vt->GetRuntimeClassName( obj, &hname );
        raw = hname ? WindowsGetStringRawBuffer( hname, NULL ) : NULL;
        ok( hr == S_OK && raw &&
            (!wcscmp( raw, L"Windows.UI.Xaml.Controls.NavigationViewItemInvokedEventArgs" ) ||
             !wcscmp( raw, L"Microsoft.UI.Xaml.Controls.NavigationViewItemInvokedEventArgs" )),
            "navview RCN hr %#lx raw %s.\n", hr, debugstr_w( raw ) );
        if (hname) WindowsDeleteString( hname );
        test_b2a_check_tl( vt, obj, "navview" );
        rel = vt->AddRef( obj );
        ok( rel == 2, "navview AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "navview Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "navview final Release rel %lu.\n", rel );
        ok( owned_a.ref == 1 && owned_a.release_cnt == 1,
            "navview owned item ref %ld release_cnt %u.\n",
            owned_a.ref, owned_a.release_cnt );
    }
}

struct test_b3_ccc_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *get_ItemContainer)( void *, IInspectable ** );
    HRESULT (WINAPI *get_InRecycleQueue)( void *, boolean * );
    HRESULT (WINAPI *get_ItemIndex)( void *, INT32 * );
    HRESULT (WINAPI *get_Item)( void *, IInspectable ** );
    HRESULT (WINAPI *get_Phase)( void *, UINT32 * );
    HRESULT (WINAPI *put_Handled)( void *, boolean );
    HRESULT (WINAPI *get_Handled)( void *, boolean * );
};
struct test_b3_routed_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *get_OriginalSource)( void *, IInspectable ** );
};
struct test_b3_sc_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *get_PreviousSize)( void *, Size * );
    HRESULT (WINAPI *get_NewSize)( void *, Size * );
};
struct test_b3_tap_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *get_PointerDeviceType)( void *, INT32 * );
    HRESULT (WINAPI *get_Handled)( void *, boolean * );
    HRESULT (WINAPI *put_Handled)( void *, boolean );
    HRESULT (WINAPI *GetPosition)( void *, void *, Point * );
};
struct test_b3_ptr_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *get_PointerId)( void *, UINT32 * );
    HRESULT (WINAPI *get_PointerDeviceType)( void *, PointerDeviceType * );
    HRESULT (WINAPI *get_IsInContact)( void *, boolean * );
    HRESULT (WINAPI *get_IsInRange)( void *, boolean * );
};
struct test_b3_pra_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *get_Pointer)( void *, void ** );
    HRESULT (WINAPI *get_KeyModifiers)( void *, UINT32 * );
    HRESULT (WINAPI *get_Handled)( void *, boolean * );
    HRESULT (WINAPI *put_Handled)( void *, boolean );
    HRESULT (WINAPI *GetCurrentPoint)( void *, void *, IPointerPoint ** );
    HRESULT (WINAPI *GetIntermediatePoints)( void *, void *, void ** );
};

/* Phase B3: element event-args objects (ContainerContentChangingEventArgs,
 * RoutedEventArgs, fixed SizeChangedEventArgs singleton, TappedRoutedEventArgs,
 * Pointer, PointerRoutedEventArgs) migrated to winrt_object.h flat slots. */
static void test_WinrtCoreElementEventArgs(void)
{
    static const GUID IID_IContainerContentChangingEventArgs_t =
        { 0x13922481, 0x41f3, 0x4e20, { 0xb6, 0x3a, 0x3f, 0x53, 0x63, 0x2e, 0x10, 0x85 } };
    static const GUID IID_IRoutedEventArgs_QI_UWP_t =
        { 0x5c985ac6, 0xd802, 0x4b38, { 0xa2, 0x23, 0xbf, 0x07, 0x0c, 0x43, 0xfe, 0xdf } };
    static const GUID IID_IRoutedEventArgs_Clone_UWP_t =
        { 0x443ecc75, 0x7e5d, 0x48a5, { 0x93, 0x1a, 0x30, 0x0e, 0x46, 0xa4, 0x91, 0x6a } };
    static const GUID IID_IRoutedEventArgs2_UWP_t =
        { 0xfd1d67ae, 0xeafb, 0x4079, { 0xbe, 0x80, 0x6d, 0xc9, 0x2a, 0x03, 0xae, 0xdf } };
    static const GUID IID_IRoutedEventArgs_WinUI3_t =
        { 0x0908c407, 0x1c7d, 0x5de3, { 0x9c, 0x50, 0xd9, 0x71, 0xc6, 0x2e, 0xc8, 0xec } };
    static const GUID IID_ISizeChangedEventArgs_UWP_t =
        { 0xd5312e60, 0x5cc1, 0x42a1, { 0x92, 0x0c, 0x1a, 0xf4, 0x6b, 0xe2, 0xf9, 0x86 } };
    static const GUID IID_ITappedRoutedEventArgs_UWP_t =
        { 0xa099e6be, 0xe624, 0x459a, { 0xbb, 0x1d, 0xe0, 0x5c, 0x73, 0xe2, 0xcc, 0x66 } };
    static const GUID IID_IPointerRoutedEventArgs_UWP_t =
        { 0xda628f0a, 0x9752, 0x49e2, { 0xbd, 0xe2, 0x49, 0xec, 0xca, 0xb9, 0x19, 0x4d } };
    static const GUID IID_IPointer_UWP_t =
        { 0x5ee8f39f, 0x747d, 0x4171, { 0x90, 0xe6, 0xcd, 0x37, 0xa9, 0xdf, 0xfb, 0x11 } };
    static const GUID IID_IReferenceTrackerTarget_UWP2_t =
        { 0x64e71ddf, 0x2424, 0x4ec5, { 0x86, 0x27, 0x15, 0x05, 0x08, 0x96, 0xd9, 0xb6 } };
    static const GUID IID_IReferenceTrackerTarget_UWP_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID bogus_iid =
        { 0x2a9b3f41, 0x6c17, 0x4d08, { 0x8e, 0x44, 0x91, 0x73, 0xd2, 0x0a, 0x5f, 0x1b } };
    static const WCHAR rcn_ccc[] = L"Windows.UI.Xaml.Controls.ContainerContentChangingEventArgs";
    static const WCHAR rcn_routed[] = L"Windows.UI.Xaml.RoutedEventArgs";
    static const WCHAR rcn_sc[] = L"Windows.UI.Xaml.SizeChangedEventArgs";
    static const WCHAR rcn_tap[] = L"Windows.UI.Xaml.Input.TappedRoutedEventArgs";
    static const WCHAR rcn_ptr[] = L"Windows.UI.Xaml.Input.Pointer";
    static const WCHAR rcn_pra[] = L"Windows.UI.Xaml.Input.PointerRoutedEventArgs";
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_args)( long, void *, void * ) = NULL;
    void *obj, *face, *obj2;
    ULONG rel;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_args = (void *)GetProcAddress( hmod, "uwp_test_event_args" );
    ok( !!p_args, "uwp_test_event_args not exported\n" );
    if (!p_args) return;

    /* ---- ContainerContentChangingEventArgs (dynamic, owned refs) ---- */
    {
        struct test_agg_outer owned, owned2;
        const struct test_b3_ccc_vtbl *cvt;
        const struct test_winui_ev_vtbl *vt;
        IInspectable *item = NULL, *cont = NULL;
        boolean handled = TRUE, recycle = TRUE;
        UINT32 phase = 0xdeadbeef;
        INT32 index = -1;

        test_b2a_init_owned( &owned );
        test_b2a_init_owned( &owned2 );
        obj = p_args( 0, &owned.IInspectable_iface, &owned2.IInspectable_iface );
        ok( obj != NULL, "ccc args %p.\n", obj );
        if (!obj) return;
        cvt = *(const struct test_b3_ccc_vtbl * const *)obj;
        vt = (const struct test_winui_ev_vtbl *)cvt;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "ccc IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "ccc IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "ccc IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IContainerContentChangingEventArgs_t, obj, "ccc own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "ccc bogus" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "ccc tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "ccc tracker target" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP2_t, "ccc tracker target2" );
        test_b2a_check_null_out( vt, obj, "ccc" );
        test_b2a_check_empty_iids( vt, obj, "ccc" );
        test_b2a_check_rcn( vt, obj, rcn_ccc, "ccc" );
        test_b2a_check_tl( vt, obj, "ccc" );

        ok( owned.ref == 2 && owned2.ref == 2,
            "ccc initial owned refs %ld/%ld.\n", owned.ref, owned2.ref );
        hr = cvt->get_Item( obj, &item );
        ok( hr == S_OK && item == &owned.IInspectable_iface,
            "ccc get_Item hr %#lx item %p.\n", hr, (void *)item );
        if (item) IInspectable_Release( item );
        hr = cvt->get_ItemContainer( obj, &cont );
        ok( hr == S_OK && cont == &owned2.IInspectable_iface,
            "ccc get_ItemContainer hr %#lx cont %p.\n", hr, (void *)cont );
        if (cont) IInspectable_Release( cont );
        ok( owned.ref == 2 && owned2.ref == 2,
            "ccc getter released refs %ld/%ld.\n", owned.ref, owned2.ref );
        hr = cvt->get_InRecycleQueue( obj, &recycle );
        ok( hr == S_OK && recycle == FALSE, "ccc get_InRecycleQueue hr %#lx v %d.\n", hr, recycle );
        hr = cvt->get_Phase( obj, &phase );
        ok( hr == S_OK && phase == 0, "ccc get_Phase hr %#lx phase %u.\n", hr, phase );
        hr = cvt->get_ItemIndex( obj, &index );
        ok( hr == S_OK && index == 0, "ccc get_ItemIndex hr %#lx idx %d.\n", hr, index );
        hr = cvt->put_Handled( obj, TRUE );
        ok( hr == S_OK, "ccc put_Handled hr %#lx.\n", hr );
        handled = FALSE;
        hr = cvt->get_Handled( obj, &handled );
        ok( hr == S_OK && handled == TRUE, "ccc get_Handled hr %#lx v %d.\n", hr, handled );

        rel = vt->AddRef( obj );
        ok( rel == 2, "ccc AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "ccc Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "ccc final Release rel %lu.\n", rel );
        ok( owned.ref == 1 && owned.release_cnt == 2 &&
            owned2.ref == 1 && owned2.release_cnt == 2,
            "ccc destroy owned refs %ld/%ld releases %u/%u.\n",
            owned.ref, owned2.ref, owned.release_cnt, owned2.release_cnt );
    }

    /* ---- RoutedEventArgs (dynamic IInspectable-headed, 4 routed IIDs) ---- */
    {
        struct test_agg_outer owned;
        const struct test_b3_routed_vtbl *rvt;
        const struct test_winui_ev_vtbl *vt;
        IInspectable *orig = NULL;

        test_b2a_init_owned( &owned );
        obj = p_args( 1, &owned.IInspectable_iface, NULL );
        ok( obj != NULL, "routed args %p.\n", obj );
        if (!obj) return;
        rvt = *(const struct test_b3_routed_vtbl * const *)obj;
        vt = (const struct test_winui_ev_vtbl *)rvt;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "routed IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "routed IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "routed IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IRoutedEventArgs_QI_UWP_t, obj, "routed QI iid" );
        test_winui_ev_check_qi( vt, obj, &IID_IRoutedEventArgs_Clone_UWP_t, obj, "routed Clone iid" );
        test_winui_ev_check_qi( vt, obj, &IID_IRoutedEventArgs2_UWP_t, obj, "routed v2 iid" );
        test_winui_ev_check_qi( vt, obj, &IID_IRoutedEventArgs_WinUI3_t, obj, "routed WinUI3 iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "routed bogus" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "routed tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "routed tracker target" );
        test_b2a_check_null_out( vt, obj, "routed" );
        test_b2a_check_empty_iids( vt, obj, "routed" );
        test_b2a_check_rcn( vt, obj, rcn_routed, "routed" );
        test_b2a_check_tl( vt, obj, "routed" );

        hr = rvt->get_OriginalSource( obj, &orig );
        ok( hr == S_OK && orig == &owned.IInspectable_iface,
            "routed get_OriginalSource hr %#lx orig %p.\n", hr, (void *)orig );
        if (orig) IInspectable_Release( orig );
        ok( owned.ref == 2, "routed owned ref after getter %ld.\n", owned.ref );

        rel = vt->AddRef( obj );
        ok( rel == 2, "routed AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "routed Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "routed final Release rel %lu.\n", rel );
        ok( owned.ref == 1 && owned.release_cnt == 2,
            "routed destroy owned ref %ld release_cnt %u.\n", owned.ref, owned.release_cnt );
    }

    /* ---- SizeChangedEventArgs (fixed singleton, AddRef 2 / Release 1) ---- */
    {
        const struct test_b3_sc_vtbl *svt;
        const struct test_winui_ev_vtbl *vt;
        Size prev = { 1.0f, 1.0f }, next = { 0.0f, 0.0f };

        obj = p_args( 2, NULL, NULL );
        obj2 = p_args( 2, NULL, NULL );
        ok( obj != NULL && obj == obj2, "sc args %p/%p.\n", obj, obj2 );
        if (!obj) return;
        svt = *(const struct test_b3_sc_vtbl * const *)obj;
        vt = (const struct test_winui_ev_vtbl *)svt;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "sc IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "sc IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "sc IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IRoutedEventArgs_QI_UWP_t, obj, "sc routed iid" );
        test_winui_ev_check_qi( vt, obj, &IID_ISizeChangedEventArgs_UWP_t, obj, "sc own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "sc bogus" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "sc tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "sc tracker target" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP2_t, "sc tracker target2" );
        test_b2a_check_null_out( vt, obj, "sc" );
        test_b2a_check_empty_iids( vt, obj, "sc" );
        test_b2a_check_rcn( vt, obj, rcn_sc, "sc" );
        test_b2a_check_tl( vt, obj, "sc" );

        hr = svt->get_PreviousSize( obj, &prev );
        ok( hr == S_OK && prev.Width == 0.0f && prev.Height == 0.0f,
            "sc get_PreviousSize hr %#lx %.1fx%.1f.\n", hr, prev.Width, prev.Height );
        hr = svt->get_NewSize( obj, &next );
        ok( hr == S_OK && next.Width > 0.0f && next.Height > 0.0f,
            "sc get_NewSize hr %#lx %.1fx%.1f.\n", hr, next.Width, next.Height );

        rel = vt->AddRef( obj );
        ok( rel == 2, "sc AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "sc Release rel %lu.\n", rel );
        rel = vt->AddRef( obj );
        ok( rel == 2, "sc repeated AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "sc repeated Release rel %lu.\n", rel );
        obj2 = p_args( 2, NULL, NULL );
        ok( obj2 == obj, "sc singleton identity %p/%p.\n", obj2, obj );
    }

    /* ---- TappedRoutedEventArgs (two leading slots, shared ref) ---- */
    {
        struct test_agg_outer owned;
        const struct test_b3_tap_vtbl *tvt;
        const struct test_b3_routed_vtbl *rvt;
        const struct test_winui_ev_vtbl *vt, *rvt6;
        IInspectable *orig = NULL;
        boolean handled = TRUE;
        INT32 dev = 0;

        test_b2a_init_owned( &owned );
        obj = p_args( 3, &owned.IInspectable_iface, NULL );
        ok( obj != NULL, "tap args %p.\n", obj );
        if (!obj) return;
        tvt = *(const struct test_b3_tap_vtbl * const *)obj;
        vt = (const struct test_winui_ev_vtbl *)tvt;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "tap IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "tap IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "tap IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_ITappedRoutedEventArgs_UWP_t, obj, "tap own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "tap bogus" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IRoutedEventArgs_Clone_UWP_t, "tap clone" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IRoutedEventArgs2_UWP_t, "tap v2" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IRoutedEventArgs_WinUI3_t, "tap WinUI3" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "tap tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "tap tracker target" );
        test_b2a_check_null_out( vt, obj, "tap" );
        test_b2a_check_empty_iids( vt, obj, "tap" );
        test_b2a_check_rcn( vt, obj, rcn_tap, "tap" );
        test_b2a_check_tl( vt, obj, "tap" );

        face = NULL;
        hr = vt->QueryInterface( obj, &IID_IRoutedEventArgs_QI_UWP_t, &face );
        ok( hr == S_OK && face && face != obj, "tap routed QI hr %#lx face %p obj %p.\n",
            hr, face, obj );
        if (face)
        {
            rvt = *(const struct test_b3_routed_vtbl * const *)face;
            rvt6 = (const struct test_winui_ev_vtbl *)rvt;
            test_winui_ev_check_qi( rvt6, face, &IID_IUnknown, obj, "tap-faced IUnknown" );
            test_winui_ev_check_qi( rvt6, face, &IID_IInspectable, obj, "tap-faced IInspectable" );
            test_winui_ev_check_qi( rvt6, face, &IID_IAgileObject, obj, "tap-faced IAgileObject" );
            test_winui_ev_check_qi( rvt6, face, &IID_ITappedRoutedEventArgs_UWP_t, obj, "tap-faced own iid" );
            test_winui_ev_check_qi( rvt6, face, &IID_IRoutedEventArgs_QI_UWP_t, face, "tap-faced routed iid" );
            test_winui_ev_check_no_iid( rvt6, face, &IID_IRoutedEventArgs2_UWP_t, "tap-faced v2" );
            test_b2a_check_empty_iids( rvt6, face, "tap-faced" );
            test_b2a_check_rcn( rvt6, face, rcn_tap, "tap-faced" );
            test_b2a_check_tl( rvt6, face, "tap-faced" );

            orig = NULL;
            hr = rvt->get_OriginalSource( face, &orig );
            ok( hr == S_OK && orig == &owned.IInspectable_iface,
                "tap-faced get_OriginalSource hr %#lx orig %p.\n", hr, (void *)orig );
            if (orig) IInspectable_Release( orig );

            rel = rvt6->AddRef( face );
            ok( rel == 3, "tap-faced AddRef rel %lu.\n", rel );
            rel = rvt6->Release( face );
            ok( rel == 2, "tap-faced Release rel %lu.\n", rel );
            rel = rvt6->Release( face );
            ok( rel == 1, "tap-faced final Release rel %lu.\n", rel );
        }
        hr = tvt->get_PointerDeviceType( obj, &dev );
        ok( hr == S_OK && dev == 2, "tap get_PointerDeviceType hr %#lx dev %d.\n", hr, dev );
        hr = tvt->put_Handled( obj, TRUE );
        ok( hr == S_OK, "tap put_Handled hr %#lx.\n", hr );
        handled = FALSE;
        hr = tvt->get_Handled( obj, &handled );
        ok( hr == S_OK && handled == TRUE, "tap get_Handled hr %#lx v %d.\n", hr, handled );
        {
            Point pt = { 0.0f, 0.0f };
            hr = tvt->GetPosition( obj, NULL, &pt );
            ok( hr == S_OK && pt.X == 12.0f && pt.Y == 34.0f,
                "tap GetPosition hr %#lx %.1f,%.1f.\n", hr, pt.X, pt.Y );
        }
        ok( owned.ref == 2, "tap owned ref before final release %ld.\n", owned.ref );
        rel = vt->AddRef( obj );
        ok( rel == 2, "tap AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "tap Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "tap final Release rel %lu.\n", rel );
        ok( owned.ref == 1 && owned.release_cnt == 2,
            "tap destroy owned ref %ld release_cnt %u.\n", owned.ref, owned.release_cnt );
    }

    /* ---- Pointer (dynamic flat single-slot) ---- */
    {
        const struct test_b3_ptr_vtbl *pvt;
        const struct test_winui_ev_vtbl *vt;
        UINT32 id = 0;
        PointerDeviceType type = (PointerDeviceType)-1;
        boolean contact = FALSE, range = TRUE;

        obj = p_args( 4, NULL, NULL );
        ok( obj != NULL, "pointer obj %p.\n", obj );
        if (!obj) return;
        pvt = *(const struct test_b3_ptr_vtbl * const *)obj;
        vt = (const struct test_winui_ev_vtbl *)pvt;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "ptr IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "ptr IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "ptr IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IPointer_UWP_t, obj, "ptr own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "ptr bogus" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "ptr tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "ptr tracker target" );
        test_b2a_check_null_out( vt, obj, "ptr" );
        test_b2a_check_empty_iids( vt, obj, "ptr" );
        test_b2a_check_rcn( vt, obj, rcn_ptr, "ptr" );
        test_b2a_check_tl( vt, obj, "ptr" );
        hr = pvt->get_PointerId( obj, &id );
        ok( hr == S_OK && id == 7, "ptr get_PointerId hr %#lx id %u.\n", hr, id );
        hr = pvt->get_PointerDeviceType( obj, &type );
        ok( hr == S_OK && type == PointerDeviceType_Mouse,
            "ptr get_PointerDeviceType hr %#lx type %d.\n", hr, type );
        hr = pvt->get_IsInContact( obj, &contact );
        ok( hr == S_OK && contact == TRUE, "ptr get_IsInContact hr %#lx v %d.\n", hr, contact );
        hr = pvt->get_IsInRange( obj, &range );
        ok( hr == S_OK && range == FALSE, "ptr get_IsInRange hr %#lx v %d.\n", hr, range );
        rel = vt->AddRef( obj );
        ok( rel == 2, "ptr AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "ptr Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "ptr final Release rel %lu.\n", rel );
    }

    /* ---- PointerRoutedEventArgs + lazy IPointer (two slots, shared ref) ---- */
    {
        struct test_agg_outer owned;
        const struct test_b3_pra_vtbl *pvt;
        const struct test_b3_routed_vtbl *rvt;
        const struct test_b3_ptr_vtbl *ptvt;
        const struct test_winui_ev_vtbl *vt, *rvt6, *ptvt6;
        IInspectable *orig = NULL;
        void *ptr_face = NULL;
        UINT32 km = 0, pid = 0;
        boolean handled = TRUE, contact = FALSE;

        test_b2a_init_owned( &owned );
        obj = p_args( 5, &owned.IInspectable_iface, NULL );
        ok( obj != NULL, "pra args %p.\n", obj );
        if (!obj) return;
        pvt = *(const struct test_b3_pra_vtbl * const *)obj;
        vt = (const struct test_winui_ev_vtbl *)pvt;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "pra IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "pra IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "pra IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_IPointerRoutedEventArgs_UWP_t, obj, "pra own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "pra bogus" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IRoutedEventArgs_Clone_UWP_t, "pra clone" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IRoutedEventArgs2_UWP_t, "pra v2" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IRoutedEventArgs_WinUI3_t, "pra WinUI3" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "pra tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "pra tracker target" );
        test_b2a_check_null_out( vt, obj, "pra" );
        test_b2a_check_empty_iids( vt, obj, "pra" );
        test_b2a_check_rcn( vt, obj, rcn_pra, "pra" );
        test_b2a_check_tl( vt, obj, "pra" );

        face = NULL;
        hr = vt->QueryInterface( obj, &IID_IRoutedEventArgs_QI_UWP_t, &face );
        ok( hr == S_OK && face && face != obj, "pra routed QI hr %#lx face %p obj %p.\n",
            hr, face, obj );
        if (face)
        {
            rvt = *(const struct test_b3_routed_vtbl * const *)face;
            rvt6 = (const struct test_winui_ev_vtbl *)rvt;
            test_winui_ev_check_qi( rvt6, face, &IID_IUnknown, obj, "pra-faced IUnknown" );
            test_winui_ev_check_qi( rvt6, face, &IID_IInspectable, obj, "pra-faced IInspectable" );
            test_winui_ev_check_qi( rvt6, face, &IID_IAgileObject, obj, "pra-faced IAgileObject" );
            test_winui_ev_check_qi( rvt6, face, &IID_IPointerRoutedEventArgs_UWP_t, obj, "pra-faced own iid" );
            test_winui_ev_check_qi( rvt6, face, &IID_IRoutedEventArgs_QI_UWP_t, face, "pra-faced routed iid" );
            test_winui_ev_check_no_iid( rvt6, face, &IID_IRoutedEventArgs2_UWP_t, "pra-faced v2" );
            test_b2a_check_empty_iids( rvt6, face, "pra-faced" );
            test_b2a_check_rcn( rvt6, face, rcn_pra, "pra-faced" );
            test_b2a_check_tl( rvt6, face, "pra-faced" );

            orig = NULL;
            hr = rvt->get_OriginalSource( face, &orig );
            ok( hr == S_OK && orig == &owned.IInspectable_iface,
                "pra-faced get_OriginalSource hr %#lx orig %p.\n", hr, (void *)orig );
            if (orig) IInspectable_Release( orig );

            rel = rvt6->AddRef( face );
            ok( rel == 3, "pra-faced AddRef rel %lu.\n", rel );
            rel = rvt6->Release( face );
            ok( rel == 2, "pra-faced Release rel %lu.\n", rel );
            rel = rvt6->Release( face );
            ok( rel == 1, "pra-faced final Release rel %lu.\n", rel );
        }

        hr = pvt->get_KeyModifiers( obj, &km );
        ok( hr == S_OK && km == 17, "pra get_KeyModifiers hr %#lx km %u.\n", hr, km );
        hr = pvt->put_Handled( obj, TRUE );
        ok( hr == S_OK, "pra put_Handled hr %#lx.\n", hr );
        handled = FALSE;
        hr = pvt->get_Handled( obj, &handled );
        ok( hr == S_OK && handled == TRUE, "pra get_Handled hr %#lx v %d.\n", hr, handled );

        ptr_face = NULL;
        hr = pvt->get_Pointer( obj, &ptr_face );
        ok( hr == S_OK && ptr_face != NULL, "pra get_Pointer hr %#lx face %p.\n", hr, ptr_face );
        if (ptr_face)
        {
            ptvt = *(const struct test_b3_ptr_vtbl * const *)ptr_face;
            ptvt6 = (const struct test_winui_ev_vtbl *)ptvt;
            test_winui_ev_check_qi( ptvt6, ptr_face, &IID_IUnknown, ptr_face, "pra-ptr IUnknown" );
            test_winui_ev_check_qi( ptvt6, ptr_face, &IID_IInspectable, ptr_face, "pra-ptr IInspectable" );
            test_winui_ev_check_qi( ptvt6, ptr_face, &IID_IAgileObject, ptr_face, "pra-ptr IAgileObject" );
            test_winui_ev_check_qi( ptvt6, ptr_face, &IID_IPointer_UWP_t, ptr_face, "pra-ptr own iid" );
            test_winui_ev_check_no_iid( ptvt6, ptr_face, &bogus_iid, "pra-ptr bogus" );
            test_winui_ev_check_no_iid( ptvt6, ptr_face, &IID_IReferenceTracker_wine, "pra-ptr tracker wine" );
            test_b2a_check_empty_iids( ptvt6, ptr_face, "pra-ptr" );
            test_b2a_check_rcn( ptvt6, ptr_face, rcn_ptr, "pra-ptr" );
            hr = ptvt->get_PointerId( ptr_face, &pid );
            ok( hr == S_OK && pid == 9, "pra-ptr get_PointerId hr %#lx id %u.\n", hr, pid );
            hr = ptvt->get_IsInContact( ptr_face, &contact );
            ok( hr == S_OK && contact == TRUE, "pra-ptr get_IsInContact hr %#lx v %d.\n", hr, contact );
            IUnknown_Release( (IUnknown *)ptr_face );
        }

        {
            IPointerPoint *pt = NULL;
            hr = pvt->GetCurrentPoint( obj, NULL, &pt );
            ok( hr == S_OK && pt != NULL, "pra GetCurrentPoint hr %#lx pt %p.\n", hr, (void *)pt );
            if (pt) IPointerPoint_Release( pt );
        }

        ok( owned.ref == 2, "pra owned ref before final release %ld.\n", owned.ref );
        rel = vt->AddRef( obj );
        ok( rel == 2, "pra AddRef rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "pra Release rel %lu.\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "pra final Release rel %lu.\n", rel );
        ok( owned.ref == 1 && owned.release_cnt == 2,
            "pra destroy owned ref %ld release_cnt %u.\n", owned.ref, owned.release_cnt );
    }
}

struct test_b4_point_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *get_PointerDevice)( void *, void ** );
    HRESULT (WINAPI *get_Position)( void *, Point * );
    HRESULT (WINAPI *get_RawPosition)( void *, Point * );
    HRESULT (WINAPI *get_PointerId)( void *, UINT32 * );
    HRESULT (WINAPI *get_FrameId)( void *, UINT32 * );
    HRESULT (WINAPI *get_Timestamp)( void *, UINT64 * );
    HRESULT (WINAPI *get_IsInContact)( void *, boolean * );
    HRESULT (WINAPI *get_Properties)( void *, void ** );
};
struct test_b4_props_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *get_Pressure)( void *, FLOAT * );
    void *pad7; /* IsInverted */
    void *pad8; /* IsEraser */
    void *pad9; /* Orientation */
    void *pad10; /* XTilt */
    void *pad11; /* YTilt */
    void *pad12; /* Twist */
    HRESULT (WINAPI *get_ContactRect)( void *, Rect * );
    void *pad14; /* ContactRectRaw */
    void *pad15; /* TouchConfidence */
    HRESULT (WINAPI *get_IsLeftButtonPressed)( void *, boolean * );
    HRESULT (WINAPI *get_IsRightButtonPressed)( void *, boolean * );
    HRESULT (WINAPI *get_IsMiddleButtonPressed)( void *, boolean * );
    HRESULT (WINAPI *get_MouseWheelDelta)( void *, INT32 * );
    void *pad20; /* IsHorizontalMouseWheel */
    HRESULT (WINAPI *get_IsPrimary)( void *, boolean * );
    HRESULT (WINAPI *get_IsInRange)( void *, boolean * );
    void *pad23; /* IsCanceled */
    void *pad24; /* IsBarrelButtonPressed */
    void *pad25; /* IsXButton1Pressed */
    void *pad26; /* IsXButton2Pressed */
    HRESULT (WINAPI *get_PointerUpdateKind)( void *, PointerUpdateKind * );
    void *pad28; /* HasUsage */
    void *pad29; /* GetUsageValue */
};
struct test_b4_ptrargs_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *get_CurrentPoint)( void *, void ** );
    HRESULT (WINAPI *get_KeyModifiers)( void *, UINT32 * );
    HRESULT (WINAPI *GetIntermediatePoints)( void *, void ** );
};
struct test_b4_corewinargs_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *get_Handled)( void *, boolean * );
    HRESULT (WINAPI *put_Handled)( void *, boolean );
};
struct test_b4_keyargs_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *get_VirtualKey)( void *, INT32 * );
    HRESULT (WINAPI *get_KeyStatus)( void *, struct __x_ABI_CWindows_CUI_CCore_CCorePhysicalKeyStatus * );
};
struct test_b4_charargs_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *get_KeyCode)( void *, UINT32 * );
    HRESULT (WINAPI *get_KeyStatus)( void *, struct __x_ABI_CWindows_CUI_CCore_CCorePhysicalKeyStatus * );
};
struct test_b4_ciis_base_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    void *slot6; /* get_Dispatcher */
    HRESULT (WINAPI *get_IsInputEnabled)( void *, boolean * );
    HRESULT (WINAPI *put_IsInputEnabled)( void *, boolean );
    void *slot9; /* add event */
    void *slot10; /* remove event */
};
struct test_b4_ciis_ptr_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    void *slots6_19[14];
    HRESULT (WINAPI *add_PointerPressed)( void *, void *, EventRegistrationToken * );
};
struct test_b4_ciis_ptr2_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    void *slot6; /* get_DispatcherQueue */
};

struct test_b4_ciis_handler
{
    const void *const *vtbl;
    LONG ref;
    unsigned int addref_cnt, release_cnt, invoke_cnt;
};
static HRESULT WINAPI test_b4_ciis_handler_QI( void *iface, REFIID iid, void **out )
{
    struct test_b4_ciis_handler *h = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ))
    {
        *out = h;
        InterlockedIncrement( &h->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI test_b4_ciis_handler_AddRef( void *iface )
{
    struct test_b4_ciis_handler *h = iface;
    h->addref_cnt++;
    return InterlockedIncrement( &h->ref );
}
static ULONG WINAPI test_b4_ciis_handler_Release( void *iface )
{
    struct test_b4_ciis_handler *h = iface;
    h->release_cnt++;
    return InterlockedDecrement( &h->ref );
}
static HRESULT WINAPI test_b4_ciis_handler_Invoke( void *iface, void *sender, void *args )
{
    struct test_b4_ciis_handler *h = iface;
    (void)sender;
    if (!args) return E_POINTER;
    h->invoke_cnt++;
    return S_OK;
}
static const void *const test_b4_ciis_handler_vtbl[] =
{
    test_b4_ciis_handler_QI,
    test_b4_ciis_handler_AddRef,
    test_b4_ciis_handler_Release,
    test_b4_ciis_handler_Invoke,
};

/* Phase B4: pointer/core argument objects (PointerPoint + Properties, core
 * Pointer/Key/CharacterReceivedEventArgs) and CoreIndependentInputSource
 * migrated to winrt_object.h flat slots. */
static void test_WinrtCorePointerObjects(void)
{
    static const GUID IID_IPointerPoint_UWP_t =
        { 0xe995317d, 0x7296, 0x42d9, { 0x82, 0x33, 0xc5, 0xbe, 0x73, 0xb7, 0x4a, 0x4a } };
    static const GUID IID_IPointerPointProperties_UWP_t =
        { 0xc79d8a4b, 0xc163, 0x4ee7, { 0x80, 0x3f, 0x67, 0xce, 0x79, 0xf9, 0x97, 0x2d } };
    static const GUID IID_IPointerEventArgs_UWP_t =
        { 0x920d9cb1, 0xa5fc, 0x4a21, { 0x8c, 0x09, 0x49, 0xdf, 0xe6, 0xff, 0xe2, 0x5f } };
    static const GUID IID_ICoreWindowEventArgs_UWP_t =
        { 0x272b1ef3, 0xc633, 0x4da5, { 0xa2, 0x6c, 0xc6, 0xd0, 0xf5, 0x6b, 0x29, 0xda } };
    static const GUID IID_IKeyEventArgs_UWP_t =
        { 0x5ff5e930, 0x2544, 0x4a17, { 0xbd, 0x78, 0x1f, 0x2f, 0xde, 0xbb, 0x10, 0x6b } };
    static const GUID IID_ICharacterReceivedEventArgs_UWP_t =
        { 0xc584659f, 0x99b2, 0x4bcc, { 0xbd, 0x33, 0x04, 0xe6, 0x3f, 0x42, 0x90, 0x2e } };
    static const GUID IID_ICoreInputSourceBase_UWP_t =
        { 0x9f488807, 0x4580, 0x4be8, { 0xbe, 0x68, 0x92, 0xa9, 0x31, 0x17, 0x13, 0xbb } };
    static const GUID IID_ICorePointerInputSource_UWP_t =
        { 0xbbf1bb18, 0xe47a, 0x48eb, { 0x88, 0x07, 0xf8, 0xf8, 0xd3, 0xea, 0x45, 0x51 } };
    static const GUID IID_ICorePointerInputSource2_UWP_t =
        { 0xd70370ba, 0x1953, 0x4271, { 0xb8, 0x65, 0x72, 0x77, 0x0c, 0x92, 0x7d, 0x03 } };
    static const GUID IID_IReferenceTrackerTarget_UWP_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID IID_IReferenceTrackerTarget_UWP2_t =
        { 0x64e71ddf, 0x2424, 0x4ec5, { 0x86, 0x27, 0x15, 0x05, 0x08, 0x96, 0xd9, 0xb6 } };
    static const GUID bogus_iid =
        { 0x2a9b3f41, 0x6c17, 0x4d08, { 0x8e, 0x44, 0x91, 0x73, 0xd2, 0x0a, 0x5f, 0x1b } };
    static const WCHAR rcn_point[] = L"Windows.UI.Input.PointerPoint";
    static const WCHAR rcn_props[] = L"Windows.UI.Input.PointerPointProperties";
    static const WCHAR rcn_ptrargs[] = L"Windows.UI.Core.PointerEventArgs";
    static const WCHAR rcn_keyargs[] = L"Windows.UI.Core.KeyEventArgs";
    static const WCHAR rcn_charargs[] = L"Windows.UI.Core.CharacterReceivedEventArgs";
    static const WCHAR rcn_ciis[] = L"Windows.UI.Core.CoreIndependentInputSource";
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_obj)( long ) = NULL;
    void * (WINAPI *p_mouse)( void ) = NULL;
    void * (WINAPI *p_ciis)( void ) = NULL;
    long (WINAPI *p_count)( void ) = NULL;
    void (WINAPI *p_dispatch)( long ) = NULL;
    void *obj, *face, *props, *props2, *coreface, *ptrface, *ptr2face;
    const struct test_winui_ev_vtbl *vt, *fvt;
    const struct test_b4_point_vtbl *pvt;
    const struct test_b4_props_vtbl *prvt;
    const struct test_b4_ptrargs_vtbl *pavt;
    const struct test_b4_keyargs_vtbl *kvt;
    const struct test_b4_charargs_vtbl *cvt;
    const struct test_b4_corewinargs_vtbl *cwvt;
    ULONG rel;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_obj = (void *)GetProcAddress( hmod, "uwp_test_pointer_objects" );
    p_mouse = (void *)GetProcAddress( hmod, "uwp_test_mouse_pointer_device" );
    p_ciis = (void *)GetProcAddress( hmod, "uwp_test_ciis_source" );
    p_count = (void *)GetProcAddress( hmod, "uwp_test_ciis_source_count" );
    p_dispatch = (void *)GetProcAddress( hmod, "uwp_test_ciis_dispatch" );
    ok( !!p_obj && !!p_mouse && !!p_ciis && !!p_count && !!p_dispatch,
        "hooks pointer=%p mouse=%p ciis=%p count=%p dispatch=%p\n",
        p_obj, p_mouse, p_ciis, p_count, p_dispatch );
    if (!p_obj || !p_ciis || !p_count || !p_dispatch) return;

    /* ---- PointerPoint + PointerPointProperties (2 flat leading slots) ---- */
    obj = p_obj( 0 );
    ok( obj != NULL, "pointer point %p.\n", obj );
    if (!obj) return;
    pvt = *(const struct test_b4_point_vtbl * const *)obj;
    vt = *(const struct test_winui_ev_vtbl * const *)obj;
    test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "point IUnknown" );
    test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "point IInspectable" );
    test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "point IAgileObject" );
    test_winui_ev_check_qi( vt, obj, &IID_IPointerPoint_UWP_t, obj, "point own iid" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IKeyEventArgs_UWP_t, "point key iid" );
    test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "point bogus" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "point tracker wine" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "point tracker target" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP2_t, "point tracker target2" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IMarshal, "point marshal" );
    test_b2a_check_null_out( vt, obj, "point" );
    test_b2a_check_empty_iids( vt, obj, "point" );
    test_b2a_check_rcn( vt, obj, rcn_point, "point" );
    test_b2a_check_tl( vt, obj, "point" );

    props = NULL;
    hr = pvt->QueryInterface( obj, &IID_IPointerPointProperties_UWP_t, &props );
    ok( hr == S_OK && props != NULL && props != obj, "point props QI hr %#lx props %p obj %p.\n",
        hr, props, obj );
    if (!props) { pvt->Release( obj ); return; }
    prvt = *(const struct test_b4_props_vtbl * const *)props;
    fvt = *(const struct test_winui_ev_vtbl * const *)props;
    test_winui_ev_check_qi( fvt, props, &IID_IUnknown, obj, "props IUnknown" );
    test_winui_ev_check_qi( fvt, props, &IID_IInspectable, obj, "props IInspectable" );
    test_winui_ev_check_qi( fvt, props, &IID_IAgileObject, obj, "props IAgileObject" );
    test_winui_ev_check_qi( fvt, props, &IID_IPointerPointProperties_UWP_t, props, "props own iid" );
    test_winui_ev_check_qi( fvt, props, &IID_IPointerPoint_UWP_t, obj, "props point iid" );
    test_winui_ev_check_no_iid( fvt, props, &bogus_iid, "props bogus" );
    test_winui_ev_check_no_iid( fvt, props, &IID_IReferenceTracker_wine, "props tracker wine" );
    test_winui_ev_check_no_iid( fvt, props, &IID_IMarshal, "props marshal" );
    test_b2a_check_null_out( fvt, props, "props" );
    test_b2a_check_empty_iids( fvt, props, "props" );
    test_b2a_check_rcn( fvt, props, rcn_props, "props" );
    test_b2a_check_tl( fvt, props, "props" );

    {
        Point pt = { 0.0f, 0.0f };
        Point raw = { 0.0f, 0.0f };
        UINT32 id = 0, frame = 0;
        UINT64 ts = 0;
        boolean contact = FALSE, left = FALSE, right = TRUE, middle = FALSE, in_range = FALSE;
        INT32 wheel = 0;
        FLOAT pressure = 0.0f;
        PointerUpdateKind uk = PointerUpdateKind_Other;
        Rect rc = { 0.0f, 0.0f, 0.0f, 0.0f };
        void *dev = NULL;

        hr = pvt->get_Position( obj, &pt );
        ok( hr == S_OK && pt.X == 12.5f && pt.Y == 34.25f, "point Position hr %#lx %.2f,%.2f.\n",
            hr, pt.X, pt.Y );
        hr = pvt->get_RawPosition( obj, &raw );
        ok( hr == S_OK && raw.X == 12.5f && raw.Y == 34.25f, "point RawPosition hr %#lx %.2f,%.2f.\n",
            hr, raw.X, raw.Y );
        hr = pvt->get_PointerId( obj, &id );
        ok( hr == S_OK && id == 7, "point PointerId hr %#lx id %u.\n", hr, id );
        hr = pvt->get_FrameId( obj, &frame );
        ok( hr == S_OK && frame != 0, "point FrameId hr %#lx frame %u.\n", hr, frame );
        hr = pvt->get_Timestamp( obj, &ts );
        ok( hr == S_OK && ts != 0, "point Timestamp hr %#lx ts %llu.\n", hr, (unsigned long long)ts );
        hr = pvt->get_IsInContact( obj, &contact );
        ok( hr == S_OK && contact == TRUE, "point IsInContact hr %#lx v %d.\n", hr, contact );
        hr = pvt->get_PointerDevice( obj, &dev );
        ok( hr == S_OK && dev == p_mouse(), "point PointerDevice hr %#lx dev %p mouse %p.\n",
            hr, dev, p_mouse() );

        hr = prvt->get_Pressure( props, &pressure );
        ok( hr == S_OK && pressure == 0.5f, "props Pressure hr %#lx %.2f.\n", hr, pressure );
        hr = prvt->get_ContactRect( props, &rc );
        ok( hr == S_OK && rc.X == 12.5f && rc.Y == 34.25f && rc.Width == 1.0f && rc.Height == 1.0f,
            "props ContactRect hr %#lx %.2f,%.2f %.2fx%.2f.\n", hr, rc.X, rc.Y, rc.Width, rc.Height );
        hr = prvt->get_IsLeftButtonPressed( props, &left );
        ok( hr == S_OK && left == TRUE, "props IsLeft hr %#lx v %d.\n", hr, left );
        hr = prvt->get_IsRightButtonPressed( props, &right );
        ok( hr == S_OK && right == FALSE, "props IsRight hr %#lx v %d.\n", hr, right );
        hr = prvt->get_IsMiddleButtonPressed( props, &middle );
        ok( hr == S_OK && middle == TRUE, "props IsMiddle hr %#lx v %d.\n", hr, middle );
        hr = prvt->get_MouseWheelDelta( props, &wheel );
        ok( hr == S_OK && wheel == -120, "props MouseWheelDelta hr %#lx delta %d.\n", hr, wheel );
        hr = prvt->get_IsPrimary( props, &in_range );
        ok( hr == S_OK && in_range == TRUE, "props IsPrimary hr %#lx v %d.\n", hr, in_range );
        hr = prvt->get_IsInRange( props, &in_range );
        ok( hr == S_OK && in_range == TRUE, "props IsInRange hr %#lx v %d.\n", hr, in_range );
        hr = prvt->get_PointerUpdateKind( props, &uk );
        ok( hr == S_OK && uk == PointerUpdateKind_LeftButtonPressed,
            "props PointerUpdateKind hr %#lx kind %d.\n", hr, uk );
    }

    rel = prvt->AddRef( props );
    ok( rel == 3, "props AddRef rel %lu.\n", rel );
    rel = prvt->Release( props );
    ok( rel == 2, "props Release rel %lu.\n", rel );
    rel = prvt->Release( props );
    ok( rel == 1, "props drop held ref rel %lu.\n", rel );

    props2 = NULL;
    hr = pvt->get_Properties( obj, &props2 );
    ok( hr == S_OK && props2 == props, "point get_Properties hr %#lx props %p expect %p.\n",
        hr, props2, props );
    if (props2) prvt->Release( props2 );
    rel = pvt->Release( obj );
    ok( rel == 0, "point final Release rel %lu.\n", rel );

    /* ---- core PointerEventArgs + CoreWindowEventArgs (shared owned point) ---- */
    obj = p_obj( 1 );
    ok( obj != NULL, "core pointer args %p.\n", obj );
    if (!obj) return;
    pavt = *(const struct test_b4_ptrargs_vtbl * const *)obj;
    vt = *(const struct test_winui_ev_vtbl * const *)obj;
    test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "ptrargs IUnknown" );
    test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "ptrargs IInspectable" );
    test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "ptrargs IAgileObject" );
    test_winui_ev_check_qi( vt, obj, &IID_IPointerEventArgs_UWP_t, obj, "ptrargs own iid" );
    test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "ptrargs bogus" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "ptrargs tracker wine" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "ptrargs tracker target" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IMarshal, "ptrargs marshal" );
    test_b2a_check_null_out( vt, obj, "ptrargs" );
    test_b2a_check_empty_iids( vt, obj, "ptrargs" );
    test_b2a_check_rcn( vt, obj, rcn_ptrargs, "ptrargs" );
    test_b2a_check_tl( vt, obj, "ptrargs" );

    coreface = NULL;
    hr = pavt->QueryInterface( obj, &IID_ICoreWindowEventArgs_UWP_t, &coreface );
    ok( hr == S_OK && coreface && coreface != obj, "ptrargs core QI hr %#lx face %p obj %p.\n",
        hr, coreface, obj );
    if (!coreface) { pavt->Release( obj ); return; }
    cwvt = *(const struct test_b4_corewinargs_vtbl * const *)coreface;
    fvt = *(const struct test_winui_ev_vtbl * const *)coreface;
    test_winui_ev_check_qi( fvt, coreface, &IID_IUnknown, obj, "ptrargs-core IUnknown" );
    test_winui_ev_check_qi( fvt, coreface, &IID_IInspectable, obj, "ptrargs-core IInspectable" );
    test_winui_ev_check_qi( fvt, coreface, &IID_IAgileObject, obj, "ptrargs-core IAgileObject" );
    test_winui_ev_check_qi( fvt, coreface, &IID_ICoreWindowEventArgs_UWP_t, coreface,
                            "ptrargs-core own iid" );
    test_winui_ev_check_qi( fvt, coreface, &IID_IPointerEventArgs_UWP_t, obj,
                            "ptrargs-core pointer iid" );
    test_winui_ev_check_no_iid( fvt, coreface, &bogus_iid, "ptrargs-core bogus" );
    test_winui_ev_check_no_iid( fvt, coreface, &IID_IReferenceTracker_wine, "ptrargs-core tracker" );
    test_b2a_check_empty_iids( fvt, coreface, "ptrargs-core" );
    test_b2a_check_rcn( fvt, coreface, rcn_ptrargs, "ptrargs-core" );
    test_b2a_check_tl( fvt, coreface, "ptrargs-core" );

    {
        UINT32 mods = 0;
        void *pt = NULL, *inter = (void *)0xdeadbeef;
        boolean handled = TRUE;
        const struct test_b4_point_vtbl *ppvt;
        Point pos = { 0.0f, 0.0f };

        hr = pavt->get_KeyModifiers( obj, &mods );
        ok( hr == S_OK && mods == 17, "ptrargs KeyModifiers hr %#lx mods %u.\n", hr, mods );
        hr = pavt->get_CurrentPoint( obj, &pt );
        ok( hr == S_OK && pt != NULL, "ptrargs CurrentPoint hr %#lx pt %p.\n", hr, pt );
        if (!pt) { cwvt->Release( coreface ); pavt->Release( obj ); return; }
        ppvt = *(const struct test_b4_point_vtbl * const *)pt;
        hr = ppvt->get_Position( pt, &pos );
        ok( hr == S_OK && pos.X == 12.5f && pos.Y == 34.25f,
            "ptrargs point Position hr %#lx %.2f,%.2f.\n", hr, pos.X, pos.Y );
        hr = pavt->GetIntermediatePoints( obj, &inter );
        ok( hr == S_OK && inter == NULL, "ptrargs GetIntermediatePoints hr %#lx out %p.\n",
            hr, inter );
        hr = cwvt->get_Handled( coreface, &handled );
        ok( hr == S_OK && handled == FALSE, "ptrargs get_Handled hr %#lx v %d.\n", hr, handled );
        hr = cwvt->put_Handled( coreface, TRUE );
        ok( hr == S_OK, "ptrargs put_Handled hr %#lx.\n", hr );
        handled = FALSE;
        hr = cwvt->get_Handled( coreface, &handled );
        ok( hr == S_OK && handled == TRUE, "ptrargs get_Handled after put hr %#lx v %d.\n",
            hr, handled );

        rel = pavt->AddRef( obj );
        ok( rel == 3, "ptrargs AddRef rel %lu.\n", rel );
        rel = cwvt->Release( coreface );
        ok( rel == 2, "ptrargs core Release rel %lu.\n", rel );
        rel = cwvt->Release( coreface );
        ok( rel == 1, "ptrargs core drop held ref rel %lu.\n", rel );
        rel = pavt->Release( obj );
        ok( rel == 0, "ptrargs final Release rel %lu.\n", rel );
        /* the args destroy must have released its owned point ref; our held
         * point reference now owns the last ref and frees the point. */
        rel = ppvt->Release( pt );
        ok( rel == 0, "ptrargs owned point released by destroy rel %lu.\n", rel );
    }

    /* ---- core KeyEventArgs + CoreWindowEventArgs ---- */
    obj = p_obj( 2 );
    ok( obj != NULL, "core key args %p.\n", obj );
    if (!obj) return;
    kvt = *(const struct test_b4_keyargs_vtbl * const *)obj;
    vt = *(const struct test_winui_ev_vtbl * const *)obj;
    test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "keyargs IUnknown" );
    test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "keyargs IInspectable" );
    test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "keyargs IAgileObject" );
    test_winui_ev_check_qi( vt, obj, &IID_IKeyEventArgs_UWP_t, obj, "keyargs own iid" );
    test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "keyargs bogus" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "keyargs tracker wine" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IMarshal, "keyargs marshal" );
    test_b2a_check_null_out( vt, obj, "keyargs" );
    test_b2a_check_empty_iids( vt, obj, "keyargs" );
    test_b2a_check_rcn( vt, obj, rcn_keyargs, "keyargs" );
    test_b2a_check_tl( vt, obj, "keyargs" );

    coreface = NULL;
    hr = kvt->QueryInterface( obj, &IID_ICoreWindowEventArgs_UWP_t, &coreface );
    ok( hr == S_OK && coreface && coreface != obj, "keyargs core QI hr %#lx face %p obj %p.\n",
        hr, coreface, obj );
    if (!coreface) { kvt->Release( obj ); return; }
    cwvt = *(const struct test_b4_corewinargs_vtbl * const *)coreface;
    fvt = *(const struct test_winui_ev_vtbl * const *)coreface;
    test_winui_ev_check_qi( fvt, coreface, &IID_IUnknown, obj, "keyargs-core IUnknown" );
    test_winui_ev_check_qi( fvt, coreface, &IID_IKeyEventArgs_UWP_t, obj, "keyargs-core key iid" );
    test_winui_ev_check_qi( fvt, coreface, &IID_ICoreWindowEventArgs_UWP_t, coreface,
                            "keyargs-core own iid" );
    test_b2a_check_empty_iids( fvt, coreface, "keyargs-core" );
    test_b2a_check_rcn( fvt, coreface, rcn_keyargs, "keyargs-core" );
    test_b2a_check_tl( fvt, coreface, "keyargs-core" );

    {
        INT32 key = 0;
        struct __x_ABI_CWindows_CUI_CCore_CCorePhysicalKeyStatus st;
        boolean handled = TRUE;

        memset( &st, 0, sizeof(st) );
        hr = kvt->get_VirtualKey( obj, &key );
        ok( hr == S_OK && key == 0x41, "keyargs Key hr %#lx key %#x.\n", hr, key );
        hr = kvt->get_KeyStatus( obj, &st );
        ok( hr == S_OK && st.RepeatCount == 1 && st.ScanCode == 0x1e &&
            st.IsExtendedKey == TRUE && st.WasKeyDown == TRUE && st.IsKeyReleased == FALSE,
            "keyargs KeyStatus hr %#lx repeat %u scan %#x ext %d down %d up %d.\n",
            hr, st.RepeatCount, st.ScanCode, st.IsExtendedKey, st.WasKeyDown, st.IsKeyReleased );
        hr = cwvt->get_Handled( coreface, &handled );
        ok( hr == S_OK && handled == FALSE, "keyargs get_Handled hr %#lx v %d.\n", hr, handled );
        hr = cwvt->put_Handled( coreface, TRUE );
        ok( hr == S_OK, "keyargs put_Handled hr %#lx.\n", hr );

        rel = kvt->AddRef( obj );
        ok( rel == 3, "keyargs AddRef rel %lu.\n", rel );
        rel = cwvt->Release( coreface );
        ok( rel == 2, "keyargs core Release rel %lu.\n", rel );
        rel = cwvt->Release( coreface );
        ok( rel == 1, "keyargs core drop held ref rel %lu.\n", rel );
        rel = kvt->Release( obj );
        ok( rel == 0, "keyargs final Release rel %lu.\n", rel );
    }

    /* ---- core CharacterReceivedEventArgs + CoreWindowEventArgs ---- */
    obj = p_obj( 3 );
    ok( obj != NULL, "core char args %p.\n", obj );
    if (!obj) return;
    cvt = *(const struct test_b4_charargs_vtbl * const *)obj;
    vt = *(const struct test_winui_ev_vtbl * const *)obj;
    test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "charargs IUnknown" );
    test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "charargs IInspectable" );
    test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "charargs IAgileObject" );
    test_winui_ev_check_qi( vt, obj, &IID_ICharacterReceivedEventArgs_UWP_t, obj,
                            "charargs own iid" );
    test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "charargs bogus" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "charargs tracker wine" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IMarshal, "charargs marshal" );
    test_b2a_check_null_out( vt, obj, "charargs" );
    test_b2a_check_empty_iids( vt, obj, "charargs" );
    test_b2a_check_rcn( vt, obj, rcn_charargs, "charargs" );
    test_b2a_check_tl( vt, obj, "charargs" );

    coreface = NULL;
    hr = cvt->QueryInterface( obj, &IID_ICoreWindowEventArgs_UWP_t, &coreface );
    ok( hr == S_OK && coreface && coreface != obj, "charargs core QI hr %#lx face %p obj %p.\n",
        hr, coreface, obj );
    if (!coreface) { cvt->Release( obj ); return; }
    cwvt = *(const struct test_b4_corewinargs_vtbl * const *)coreface;
    fvt = *(const struct test_winui_ev_vtbl * const *)coreface;
    test_winui_ev_check_qi( fvt, coreface, &IID_IUnknown, obj, "charargs-core IUnknown" );
    test_winui_ev_check_qi( fvt, coreface, &IID_ICharacterReceivedEventArgs_UWP_t, obj,
                            "charargs-core char iid" );
    test_winui_ev_check_qi( fvt, coreface, &IID_ICoreWindowEventArgs_UWP_t, coreface,
                            "charargs-core own iid" );
    test_b2a_check_empty_iids( fvt, coreface, "charargs-core" );
    test_b2a_check_rcn( fvt, coreface, rcn_charargs, "charargs-core" );
    test_b2a_check_tl( fvt, coreface, "charargs-core" );

    {
        UINT32 code = 0;
        struct __x_ABI_CWindows_CUI_CCore_CCorePhysicalKeyStatus st;
        boolean handled = TRUE;

        memset( &st, 0, sizeof(st) );
        hr = cvt->get_KeyCode( obj, &code );
        ok( hr == S_OK && code == 0x5a, "charargs KeyCode hr %#lx code %#x.\n", hr, code );
        hr = cvt->get_KeyStatus( obj, &st );
        ok( hr == S_OK && st.RepeatCount == 2 && st.ScanCode == 0x2c &&
            st.IsExtendedKey == FALSE && st.WasKeyDown == TRUE && st.IsKeyReleased == FALSE,
            "charargs KeyStatus hr %#lx repeat %u scan %#x ext %d down %d up %d.\n",
            hr, st.RepeatCount, st.ScanCode, st.IsExtendedKey, st.WasKeyDown, st.IsKeyReleased );
        hr = cwvt->get_Handled( coreface, &handled );
        ok( hr == S_OK && handled == FALSE, "charargs get_Handled hr %#lx v %d.\n", hr, handled );
        hr = cwvt->put_Handled( coreface, TRUE );
        ok( hr == S_OK, "charargs put_Handled hr %#lx.\n", hr );

        rel = cvt->AddRef( obj );
        ok( rel == 3, "charargs AddRef rel %lu.\n", rel );
        rel = cwvt->Release( coreface );
        ok( rel == 2, "charargs core Release rel %lu.\n", rel );
        rel = cwvt->Release( coreface );
        ok( rel == 1, "charargs core drop held ref rel %lu.\n", rel );
        rel = cvt->Release( obj );
        ok( rel == 0, "charargs final Release rel %lu.\n", rel );
    }

    /* ---- CoreIndependentInputSource (3 flat leading slots, dynamic ref,
     * destroy unregisters and releases registered handlers) ---- */
    {
        const struct test_b4_ciis_base_vtbl *bvt;
        const struct test_b4_ciis_ptr_vtbl *prvt2;
        const struct test_b4_ciis_ptr2_vtbl *p2vt;
        struct test_b4_ciis_handler handler;
        EventRegistrationToken tok = { 0 };
        boolean enabled = FALSE;
        long count0, count;

        memset( &handler, 0, sizeof(handler) );
        handler.vtbl = test_b4_ciis_handler_vtbl;
        handler.ref = 1;

        count0 = p_count();
        obj = p_ciis();
        ok( obj != NULL, "ciis source %p.\n", obj );
        if (!obj) return;
        count = p_count();
        ok( count == count0 + 1, "ciis registered count %ld expect %ld.\n", count, count0 + 1 );

        bvt = *(const struct test_b4_ciis_base_vtbl * const *)obj;
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "ciis IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "ciis IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "ciis IAgileObject" );
        test_winui_ev_check_qi( vt, obj, &IID_ICoreInputSourceBase_UWP_t, obj, "ciis base iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "ciis bogus" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "ciis tracker wine" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP_t, "ciis tracker target" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP2_t, "ciis tracker target2" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IMarshal, "ciis marshal" );
        test_b2a_check_null_out( vt, obj, "ciis" );
        test_b2a_check_empty_iids( vt, obj, "ciis" );
        test_b2a_check_rcn( vt, obj, rcn_ciis, "ciis" );
        test_b2a_check_tl( vt, obj, "ciis" );

        ptrface = NULL;
        hr = bvt->QueryInterface( obj, &IID_ICorePointerInputSource_UWP_t, &ptrface );
        ok( hr == S_OK && ptrface && ptrface != obj, "ciis ptr QI hr %#lx face %p obj %p.\n",
            hr, ptrface, obj );
        ptr2face = NULL;
        hr = bvt->QueryInterface( obj, &IID_ICorePointerInputSource2_UWP_t, &ptr2face );
        ok( hr == S_OK && ptr2face && ptr2face != obj && ptr2face != ptrface,
            "ciis ptr2 QI hr %#lx face %p obj %p ptr %p.\n", hr, ptr2face, obj, ptrface );
        if (!ptrface || !ptr2face) { bvt->Release( obj ); return; }
        prvt2 = *(const struct test_b4_ciis_ptr_vtbl * const *)ptrface;
        p2vt = *(const struct test_b4_ciis_ptr2_vtbl * const *)ptr2face;
        fvt = *(const struct test_winui_ev_vtbl * const *)ptrface;
        test_winui_ev_check_qi( fvt, ptrface, &IID_IUnknown, obj, "ciis-ptr IUnknown" );
        test_winui_ev_check_qi( fvt, ptrface, &IID_IInspectable, obj, "ciis-ptr IInspectable" );
        test_winui_ev_check_qi( fvt, ptrface, &IID_IAgileObject, obj, "ciis-ptr IAgileObject" );
        test_winui_ev_check_qi( fvt, ptrface, &IID_ICorePointerInputSource_UWP_t, ptrface,
                                "ciis-ptr own iid" );
        test_winui_ev_check_qi( fvt, ptrface, &IID_ICoreInputSourceBase_UWP_t, obj,
                                "ciis-ptr base iid" );
        test_winui_ev_check_qi( fvt, ptrface, &IID_ICorePointerInputSource2_UWP_t, ptr2face,
                                "ciis-ptr ptr2 iid" );
        test_winui_ev_check_no_iid( fvt, ptrface, &bogus_iid, "ciis-ptr bogus" );
        test_winui_ev_check_no_iid( fvt, ptrface, &IID_IReferenceTracker_wine, "ciis-ptr tracker" );
        test_winui_ev_check_no_iid( fvt, ptrface, &IID_IMarshal, "ciis-ptr marshal" );
        fvt = *(const struct test_winui_ev_vtbl * const *)ptr2face;
        test_winui_ev_check_qi( fvt, ptr2face, &IID_IUnknown, obj, "ciis-ptr2 IUnknown" );
        test_winui_ev_check_qi( fvt, ptr2face, &IID_ICorePointerInputSource2_UWP_t, ptr2face,
                                "ciis-ptr2 own iid" );
        test_winui_ev_check_qi( fvt, ptr2face, &IID_ICorePointerInputSource_UWP_t, ptrface,
                                "ciis-ptr2 ptr iid" );
        test_winui_ev_check_no_iid( fvt, ptr2face, &bogus_iid, "ciis-ptr2 bogus" );
        test_winui_ev_check_no_iid( fvt, ptr2face, &IID_IReferenceTracker_wine, "ciis-ptr2 tracker" );

        hr = bvt->get_IsInputEnabled( obj, &enabled );
        ok( hr == S_OK && enabled == TRUE, "ciis get_IsInputEnabled hr %#lx v %d.\n", hr, enabled );
        hr = bvt->put_IsInputEnabled( obj, FALSE );
        ok( hr == S_OK, "ciis put_IsInputEnabled false hr %#lx.\n", hr );
        enabled = TRUE;
        hr = bvt->get_IsInputEnabled( obj, &enabled );
        ok( hr == S_OK && enabled == FALSE, "ciis get_IsInputEnabled false v %d.\n", enabled );
        hr = bvt->put_IsInputEnabled( obj, TRUE );
        ok( hr == S_OK, "ciis put_IsInputEnabled true hr %#lx.\n", hr );

        hr = prvt2->add_PointerPressed( ptrface, &handler, &tok );
        ok( hr == S_OK && tok.value != 0 && handler.ref == 2,
            "ciis add_PointerPressed hr %#lx tok %I64d ref %ld.\n", hr, tok.value, handler.ref );

        p_dispatch( 0 );
        ok( handler.invoke_cnt == 1 && handler.ref == 2,
            "ciis dispatch invoke %u ref %ld.\n", handler.invoke_cnt, handler.ref );

        rel = prvt2->AddRef( ptrface );
        ok( rel == 4, "ciis ptr AddRef rel %lu.\n", rel );
        rel = p2vt->Release( ptr2face );
        ok( rel == 3, "ciis ptr2 Release rel %lu.\n", rel );
        rel = bvt->Release( obj );
        ok( rel == 2, "ciis base Release rel %lu.\n", rel );
        rel = prvt2->Release( ptrface );
        ok( rel == 1, "ciis ptr drop held ref rel %lu.\n", rel );
        rel = p2vt->Release( ptr2face );
        ok( rel == 0, "ciis final Release rel %lu.\n", rel );
        ok( handler.ref == 1 && handler.release_cnt >= 2,
            "ciis destroy handler ref %ld releases %u.\n", handler.ref, handler.release_cnt );
        count = p_count();
        ok( count == count0, "ciis unregistered count %ld expect %ld.\n", count, count0 );
    }
}

struct test_b5_uwp_iterable_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *First)( void *, void ** );
};
struct test_b5_uwp_iter_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *get_Current)( void *, void ** );
    HRESULT (WINAPI *get_HasCurrent)( void *, boolean * );
    HRESULT (WINAPI *MoveNext)( void *, boolean * );
    HRESULT (WINAPI *GetMany)( void *, unsigned int, void **, unsigned int * );
};
struct test_b5_vec_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *GetAt)( void *, unsigned int, void ** );
    HRESULT (WINAPI *get_Size)( void *, unsigned int * );
    HRESULT (WINAPI *GetView)( void *, void ** );
    HRESULT (WINAPI *IndexOf)( void *, void *, unsigned int *, boolean * );
    HRESULT (WINAPI *SetAt)( void *, unsigned int, void * );
    HRESULT (WINAPI *InsertAt)( void *, unsigned int, void * );
    HRESULT (WINAPI *RemoveAt)( void *, unsigned int );
    HRESULT (WINAPI *Append)( void *, void * );
    void *slot14;
    HRESULT (WINAPI *RemoveAtEnd)( void * );
    HRESULT (WINAPI *Clear)( void * );
    HRESULT (WINAPI *GetMany)( void *, unsigned int, unsigned int, void **, unsigned int * );
};
struct test_b5_vca_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *get_CollectionChange)( void *, int * );
    HRESULT (WINAPI *get_Index)( void *, unsigned int * );
};
struct test_b5_winui_coll_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *GetAt)( void *, ULONG_PTR, void ** );
    HRESULT (WINAPI *get_Size)( void *, unsigned int * );
    HRESULT (WINAPI *GetView)( void *, void ** );
    HRESULT (WINAPI *IndexOf)( void *, void *, unsigned int *, boolean * );
    HRESULT (WINAPI *SetAt)( void *, unsigned int, void * );
    HRESULT (WINAPI *InsertAt)( void *, unsigned int, void * );
    HRESULT (WINAPI *RemoveAt)( void *, unsigned int );
    HRESULT (WINAPI *Append)( void *, void * );
    void *slot14;
    HRESULT (WINAPI *Clear)( void * );
    HRESULT (WINAPI *GetMany)( void *, unsigned int, unsigned int, void **, unsigned int * );
};
struct test_b5_winui_view_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *GetAt)( void *, ULONG_PTR, void ** );
    HRESULT (WINAPI *get_Size)( void *, unsigned int * );
    HRESULT (WINAPI *GetView)( void *, void ** );
    HRESULT (WINAPI *IndexOf)( void *, void *, unsigned int *, boolean * );
    HRESULT (WINAPI *GetMany)( void *, unsigned int, void **, unsigned int * );
};
struct test_b5_winui_iterable_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *First)( void *, void ** );
};
struct test_b5_winui_iter_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    HRESULT (WINAPI *MoveNext)( void *, boolean * );
    HRESULT (WINAPI *get_Current)( void *, void ** );
    HRESULT (WINAPI *get_HasCurrent)( void *, boolean * );
    HRESULT (WINAPI *GetMany)( void *, unsigned int, void **, unsigned int * );
};

/* Phase B5: UWP collection/parameterized objects + changed args and legacy
 * WinUI collections migrated to winrt_object.h flat slots. */
static const struct test_winui_ev_vtbl *test_b5_face_vt( void *face )
{
    return *(const struct test_winui_ev_vtbl * const *)face;
}
static void test_WinrtCoreCollectionsParameterized(void)
{
    static const GUID IID_IIterable_IInspectable_UWP_t =
        { 0x092b849b, 0x60b1, 0x52be, { 0xa4, 0x4a, 0x6f, 0xe8, 0xe9, 0x33, 0xcb, 0xe4 } };
    static const GUID IID_IBindableIterable_UWP_t =
        { 0x036d2c08, 0xdf29, 0x41af, { 0x8a, 0xa2, 0xd7, 0x74, 0xbe, 0x62, 0xba, 0x6f } };
    static const GUID IID_IIterable_PageStackEntry_UWP_t =
        { 0xdd2278a5, 0x4c14, 0x5967, { 0x8a, 0x41, 0x9a, 0x47, 0xc3, 0xc5, 0xc4, 0xa7 } };
    static const GUID IID_IIterable_UIElement_UWP_t =
        { 0x1d1f9d60, 0xd53b, 0x57f7, { 0xb1, 0x44, 0x8f, 0x7c, 0x48, 0x78, 0x46, 0xe8 } };
    static const GUID IID_IIterable_RowDef_UWP_t =
        { 0x11fdab6b, 0x6769, 0x5c78, { 0x93, 0x21, 0x1c, 0x29, 0x30, 0x25, 0x38, 0x7d } };
    static const GUID IID_IIterable_GradientStop_UWP_t =
        { 0x9105bb93, 0xac26, 0x5bae, { 0x8c, 0x1e, 0xdf, 0x8e, 0xcf, 0x00, 0xde, 0xe6 } };
    static const GUID IID_IIterator_PageStackEntry_UWP_t =
        { 0xb89ca96c, 0xded1, 0x53bd, { 0x87, 0x44, 0xca, 0xa8, 0x4e, 0x87, 0xba, 0x87 } };
    static const GUID IID_IIterator_IInspectable_UWP_t =
        { 0x44a94f2d, 0x04f8, 0x5091, { 0xb3, 0x36, 0xbe, 0x78, 0x92, 0xdd, 0x10, 0xbe } };
    static const GUID IID_IIterator_UIElement_UWP_t =
        { 0x42614e61, 0xb0aa, 0x5e72, { 0x93, 0x54, 0x27, 0x71, 0xf4, 0x32, 0x90, 0x78 } };
    static const GUID IID_IIterator_DO_UWP_t =
        { 0x9247b89e, 0xd40f, 0x54c3, { 0xa7, 0xfe, 0x14, 0xfe, 0xe9, 0x37, 0x61, 0xc5 } };
    static const GUID IID_IIterator_GradientStop_UWP_t =
        { 0x01dca32b, 0x0938, 0x5e4a, { 0x94, 0xad, 0xbb, 0x49, 0x06, 0xf6, 0x51, 0xed } };
    static const GUID IID_IIterator_MenuFlyoutItemBase_WinUI_t =
        { 0x64dc6e15, 0x7649, 0x563f, { 0x9a, 0xbc, 0x05, 0x3e, 0x01, 0x0b, 0xc9, 0xaf } };
    static const GUID IID_IVectorView_Object_UWP_t =
        { 0xa6487363, 0xb074, 0x5c60, { 0xab, 0x16, 0x86, 0x6d, 0xce, 0x4e, 0xe5, 0x4d } };
    static const GUID IID_IVectorView_IInspectable_WinUI_t =
        { 0xe6f2fef0, 0x0712, 0x587f, { 0x8b, 0x13, 0x48, 0x21, 0x24, 0x9a, 0x20, 0xb5 } };
    static const GUID IID_IBindableVector_UWP_t =
        { 0x393de7de, 0x6fd0, 0x4c0d, { 0xbb, 0x71, 0x47, 0x24, 0x4a, 0x11, 0x3e, 0x93 } };
    static const GUID IID_IBindableObservableVector_UWP_t =
        { 0xfe1eb536, 0x7e7f, 0x4f90, { 0xac, 0x9a, 0x47, 0x49, 0x84, 0xaa, 0xe5, 0x12 } };
    static const GUID IID_INotifyCollectionChanged_UWP_t =
        { 0x28b167d5, 0x1a31, 0x465b, { 0x9b, 0x25, 0xd5, 0xc3, 0xae, 0x68, 0x6c, 0x40 } };
    static const GUID IID_IVector_Inline_UWP_t =
        { 0x7b81c56a, 0x0985, 0x518d, { 0xba, 0xa9, 0x0d, 0xa9, 0xae, 0x00, 0x9f, 0x65 } };
    static const GUID IID_IVectorChangedEventArgs_UWP_t =
        { 0x575933df, 0x34fe, 0x4480, { 0xaf, 0x15, 0x07, 0x69, 0x1f, 0x3d, 0x5d, 0x9b } };
    static const GUID IID_IIterable_RowDef_WinUI_t =
        { 0x5ddd9577, 0x3f94, 0x567f, { 0xbe, 0xef, 0x54, 0x05, 0x68, 0x52, 0x22, 0x89 } };
    static const GUID IID_IVectorView_RowDef_WinUI_t =
        { 0x94ea2b94, 0xe9cc, 0x49e0, { 0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90 } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID IID_IReferenceTrackerTarget_UWP2_t =
        { 0x64e71ddf, 0x2424, 0x4ec5, { 0x86, 0x27, 0x15, 0x05, 0x08, 0x96, 0xd9, 0xb6 } };
    static const GUID IID_IWeakReferenceSource_t =
        { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID bogus_iid =
        { 0x2a9b3f41, 0x6c17, 0x4d08, { 0x8e, 0x44, 0x91, 0x73, 0xd2, 0x0a, 0x5f, 0x1b } };
    static const WCHAR rcn_vec_default[] = L"Windows.UI.Xaml.Controls.UIElementCollection";
    static const WCHAR rcn_vec_obj[] = L"Windows.Foundation.Collections.IVector`1<Object>";
    static const WCHAR rcn_rowdef[] = L"Windows.UI.Xaml.Controls.RowDefinitionCollection";
    static const WCHAR rcn_iter[] = L"Windows.Foundation.Collections.IIterator";
    static const WCHAR rcn_dep_iter[] = L"Windows.Foundation.Collections.IIterator`1<Windows.UI.Xaml.DependencyObject>";
    static const WCHAR rcn_vca[] = L"Windows.Foundation.Collections.VectorChangedEventArgs";
    static const WCHAR rcn_rowdef_coll[] =
        L"Windows.Foundation.Collections.IVector`1<Windows.UI.Xaml.Controls.RowDefinition>";
    static const WCHAR rcn_rowdef_iter[] =
        L"Windows.Foundation.Collections.IIterator`1<Windows.UI.Xaml.Controls.RowDefinition>";
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_uwp)( long, long, long ) = NULL;
    void * (WINAPI *p_winui)( long, void *, void * ) = NULL;
    HRESULT (WINAPI *p_append)( void *, void * ) = NULL;
    struct test_dummy_handler item1 = { test_dh_vtbl, 1, 0 };
    struct test_dummy_handler item2 = { test_dh_vtbl, 1, 0 };
    struct test_dummy_handler item3 = { test_dh_vtbl, 1, 0 };
    void *obj, *face, *iter, *iter2, *item, *coll, *coll2, *view, *view2, *iterface, *iterface2;
    void **rawvt, **rawvt2;
    const struct test_winui_ev_vtbl *vt;
    const struct test_b5_uwp_iterable_vtbl *uwp_iterable_vt;
    const struct test_b5_uwp_iter_vtbl *uwp_iter_vt;
    const struct test_b5_vec_vtbl *vec_vt;
    const struct test_b5_vca_vtbl *vca_vt;
    const struct test_b5_winui_coll_vtbl *winui_coll_vt;
    const struct test_b5_winui_view_vtbl *winui_view_vt;
    const struct test_b5_winui_iterable_vtbl *winui_iterable_vt;
    const struct test_b5_winui_iter_vtbl *winui_iter_vt;
    unsigned int size = 0, idx = 0, actual = 0;
    boolean found = FALSE, has = TRUE;
    int change = 0;
    ULONG rel;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_uwp = (void *)GetProcAddress( hmod, "uwp_test_collection_objects" );
    p_winui = (void *)GetProcAddress( hmod, "uwp_test_winui_collection" );
    p_append = (void *)GetProcAddress( hmod, "uwp_test_winui_collection_append" );
    ok( !!p_uwp && !!p_winui && !!p_append,
        "collection hooks uwp=%p winui=%p append=%p\n", p_uwp, p_winui, p_append );
    if (!p_uwp || !p_winui || !p_append) return;

    /* ---- UWP generic vector: catch-all QI, parameterized IID table,
     * reject list, iterator, refcount/destroy ---- */
    obj = p_uwp( 0, 0, 0 );
    ok( obj != NULL, "uwp generic vector %p\n", obj );
    if (!obj) return;
    vt = *(const struct test_winui_ev_vtbl * const *)obj;
    vec_vt = *(const struct test_b5_vec_vtbl * const *)obj;
    test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "uwp vec IUnknown" );
    test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "uwp vec IInspectable" );
    test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "uwp vec IAgileObject" );
    test_winui_ev_check_qi( vt, obj, &test_iid_ivector_object, obj, "uwp vec IVector iface" );
    test_winui_ev_check_qi( vt, obj, &IID_IVector_Inline_UWP_t, obj, "uwp vec IVector inline" );
    test_winui_ev_check_qi( vt, obj, &IID_IBindableObservableVector_UWP_t, obj, "uwp vec bindable obs" );
    test_winui_ev_check_qi( vt, obj, &IID_INotifyCollectionChanged_UWP_t, obj, "uwp vec notify" );
    test_winui_ev_check_qi( vt, obj, &bogus_iid, obj, "uwp vec catch-all unknown" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IMarshal, "uwp vec marshal reject" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IPropertyValue, "uwp vec propvalue reject" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "uwp vec tracker reject" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_t, "uwp vec tracker target" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP2_t, "uwp vec tracker target2" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IWeakReferenceSource_t, "uwp vec weak reject" );
    test_b2a_check_null_out( vt, obj, "uwp vec" );
    test_b2a_check_empty_iids( vt, obj, "uwp vec" );
    test_b2a_check_rcn( vt, obj, rcn_vec_default, "uwp vec" );
    test_b2a_check_tl( vt, obj, "uwp vec" );

    iterface = NULL;
    hr = vt->QueryInterface( obj, &IID_IIterable_PageStackEntry_UWP_t, &iterface );
    ok( hr == S_OK && iterface != NULL && iterface != obj,
        "uwp vec IIterable param QI hr %#lx face %p obj %p\n", hr, iterface, obj );
    if (!iterface) { vt->Release( obj ); return; }
    uwp_iterable_vt = *(const struct test_b5_uwp_iterable_vtbl * const *)iterface;
    {
        const struct test_winui_ev_vtbl *ivt = *(const struct test_winui_ev_vtbl * const *)iterface;
        test_winui_ev_check_qi( ivt, iterface, &IID_IUnknown, obj, "uwp vec iterable IUnknown" );
        test_winui_ev_check_qi( ivt, iterface, &IID_IIterable_IInspectable_UWP_t, iterface,
                                "uwp vec iterable IInspectable param" );
        test_winui_ev_check_qi( ivt, iterface, &IID_IIterable_UIElement_UWP_t, iterface,
                                "uwp vec iterable UIElement param" );
        test_winui_ev_check_qi( ivt, iterface, &IID_IIterable_RowDef_UWP_t, iterface,
                                "uwp vec iterable RowDef param" );
        test_winui_ev_check_qi( ivt, iterface, &IID_IBindableIterable_UWP_t, iterface,
                                "uwp vec iterable bindable" );
    }
    /* Parameterized iterable IIDs all resolve to the same IIterable face. */
    {
        static const GUID *const param_iids[] =
        {
            &IID_IIterable_IInspectable_UWP_t,
            &IID_IIterable_PageStackEntry_UWP_t,
            &IID_IIterable_UIElement_UWP_t,
            &IID_IIterable_RowDef_UWP_t,
            &IID_IIterable_GradientStop_UWP_t,
            &IID_IBindableIterable_UWP_t,
        };
        size_t i;
        for (i = 0; i < ARRAY_SIZE( param_iids ); i++)
        {
            face = NULL;
            hr = vt->QueryInterface( obj, param_iids[i], &face );
            ok( hr == S_OK && face == iterface,
                "uwp vec param iid %u hr %#lx face %p expect %p\n", (unsigned)i, hr, face, iterface );
            if (SUCCEEDED(hr) && face) test_b5_face_vt( face )->Release( face );
        }
    }

    /* Append item, exercise vector operations, verify destroy releases items. */
    hr = vec_vt->Append( obj, &item1 );
    ok( hr == S_OK && item1.ref == 2, "uwp vec Append hr %#lx item ref %ld\n", hr, item1.ref );
    size = 0;
    hr = vec_vt->get_Size( obj, &size );
    ok( hr == S_OK && size == 1, "uwp vec get_Size hr %#lx size %u\n", hr, size );
    item = NULL;
    hr = vec_vt->GetAt( obj, 0, &item );
    ok( hr == S_OK && item == &item1 && item1.ref == 3,
        "uwp vec GetAt hr %#lx item %p ref %ld\n", hr, item, item1.ref );
    if (item) IInspectable_Release( (IInspectable *)item );
    ok( item1.ref == 2, "uwp vec GetAt released item ref %ld\n", item1.ref );
    face = NULL;
    hr = vec_vt->GetView( obj, &face );
    ok( hr == S_OK && face == obj, "uwp vec GetView hr %#lx face %p obj %p\n", hr, face, obj );
    if (face) vt->Release( face );

    /* Iterator from generic vector: parameterized iterator whitelist. */
    iter = NULL;
    hr = uwp_iterable_vt->First( iterface, &iter );
    ok( hr == S_OK && iter != NULL, "uwp vec First hr %#lx iter %p\n", hr, iter );
    if (!iter) { test_b5_face_vt( iterface )->Release( iterface ); vt->Release( obj ); return; }
    uwp_iter_vt = *(const struct test_b5_uwp_iter_vtbl * const *)iter;
    vt = *(const struct test_winui_ev_vtbl * const *)iter;
    test_winui_ev_check_qi( vt, iter, &IID_IUnknown, iter, "uwp iter IUnknown" );
    test_winui_ev_check_qi( vt, iter, &IID_IInspectable, iter, "uwp iter IInspectable" );
    test_winui_ev_check_qi( vt, iter, &IID_IAgileObject, iter, "uwp iter agile" );
    test_winui_ev_check_qi( vt, iter, &IID_IIterator_PageStackEntry_UWP_t, iter, "uwp iter param page" );
    test_winui_ev_check_qi( vt, iter, &IID_IIterable_UIElement_UWP_t, iter, "uwp iter odd UIElement arm" );
    test_winui_ev_check_qi( vt, iter, &IID_IIterator_MenuFlyoutItemBase_WinUI_t, iter, "uwp iter menu winui" );
    test_winui_ev_check_no_iid( vt, iter, &IID_IIterator_DO_UWP_t, "uwp iter not DO" );
    test_winui_ev_check_no_iid( vt, iter, &bogus_iid, "uwp iter bogus" );
    test_winui_ev_check_no_iid( vt, iter, &IID_IReferenceTracker_wine, "uwp iter tracker" );
    test_b2a_check_empty_iids( vt, iter, "uwp iter" );
    test_b2a_check_rcn( vt, iter, rcn_iter, "uwp iter" );
    test_b2a_check_tl( vt, iter, "uwp iter" );

    /* One appended item: iterator bounds semantics and held-item AddRef. */
    has = TRUE;
    hr = uwp_iter_vt->get_HasCurrent( iter, &has );
    ok( hr == S_OK && has == TRUE, "uwp iter HasCurrent hr %#lx v %d\n", hr, has );
    item = NULL;
    hr = uwp_iter_vt->get_Current( iter, &item );
    ok( hr == S_OK && item == &item1 && item1.ref == 3, "uwp iter Current hr %#lx item %p ref %ld\n",
        hr, item, item1.ref );
    if (item) IInspectable_Release( (IInspectable *)item );
    ok( item1.ref == 2, "uwp iter Current release item ref %ld\n", item1.ref );
    has = TRUE;
    hr = uwp_iter_vt->MoveNext( iter, &has );
    ok( hr == S_OK && has == FALSE, "uwp iter MoveNext hr %#lx v %d\n", hr, has );
    item = (void *)0xdeadbeef;
    hr = uwp_iter_vt->get_Current( iter, &item );
    ok( hr == 0x8000000b && item == NULL, "uwp iter Current end hr %#lx item %p\n", hr, item );
    has = TRUE;
    hr = uwp_iter_vt->get_HasCurrent( iter, &has );
    ok( hr == S_OK && has == FALSE, "uwp iter HasCurrent end hr %#lx v %d\n", hr, has );
    actual = 99;
    hr = uwp_iter_vt->GetMany( iter, 2, NULL, &actual );
    ok( hr == S_OK && actual == 0, "uwp iter GetMany hr %#lx actual %u\n", hr, actual );
    rel = vt->Release( iter );
    ok( rel == 0, "uwp iter final Release rel %lu\n", rel );
    vt = *(const struct test_winui_ev_vtbl * const *)obj;
    rel = test_b5_face_vt( iterface )->Release( iterface );
    ok( rel == 1, "uwp vec iterable release rel %lu\n", rel );
    rel = vt->Release( obj );
    ok( rel == 0, "uwp vec final Release rel %lu item ref %ld\n", rel, item1.ref );
    ok( item1.ref == 1, "uwp vec destroy released item ref %ld\n", item1.ref );
    test_dh_Release( &item1 );
    ok( item1.ref == 0, "uwp vec item final ref %ld\n", item1.ref );

    /* ---- UWP <Object> parameterized vector: restricted whitelist, no
     * catch-all, object runtime class ---- */
    obj = p_uwp( 1, 0, 0 );
    ok( obj != NULL, "uwp object vector %p\n", obj );
    if (!obj) return;
    vt = *(const struct test_winui_ev_vtbl * const *)obj;
    test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "obj vec IUnknown" );
    test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "obj vec IInspectable" );
    test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "obj vec agile" );
    test_winui_ev_check_qi( vt, obj, &test_iid_ivector_object, obj, "obj vec IVector" );
    test_winui_ev_check_qi( vt, obj, &IID_IVectorView_Object_UWP_t, obj, "obj vec IVectorView obj" );
    test_winui_ev_check_qi( vt, obj, &IID_IVectorView_IInspectable_WinUI_t, obj, "obj vec IVectorView winui" );
    test_winui_ev_check_qi( vt, obj, &IID_IBindableVector_UWP_t, obj, "obj vec bindable" );
    test_winui_ev_check_qi( vt, obj, &IID_IBindableObservableVector_UWP_t, obj, "obj vec bindable obs" );
    test_winui_ev_check_qi( vt, obj, &IID_INotifyCollectionChanged_UWP_t, obj, "obj vec notify" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IIterable_PageStackEntry_UWP_t, "obj vec page param blocked" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IVector_Inline_UWP_t, "obj vec inline param blocked" );
    test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "obj vec no catch-all" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IMarshal, "obj vec marshal" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IPropertyValue, "obj vec propvalue" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "obj vec tracker" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_t, "obj vec tracker target" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP2_t, "obj vec tracker target2" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IWeakReferenceSource_t, "obj vec weak" );
    test_b2a_check_empty_iids( vt, obj, "obj vec" );
    test_b2a_check_rcn( vt, obj, rcn_vec_obj, "obj vec" );
    test_b2a_check_tl( vt, obj, "obj vec" );
    iterface = NULL;
    hr = vt->QueryInterface( obj, &IID_IIterable_IInspectable_UWP_t, &iterface );
    ok( hr == S_OK && iterface != NULL && iterface != obj,
        "obj vec IIterable QI hr %#lx face %p\n", hr, iterface );
    if (iterface)
    {
        const struct test_winui_ev_vtbl *ivt = *(const struct test_winui_ev_vtbl * const *)iterface;
        test_winui_ev_check_qi( ivt, iterface, &IID_IBindableIterable_UWP_t, iterface,
                                "obj vec bindable iterable" );
        uwp_iterable_vt = *(const struct test_b5_uwp_iterable_vtbl * const *)iterface;
        iter = NULL;
        hr = uwp_iterable_vt->First( iterface, &iter );
        ok( hr == S_OK && iter != NULL, "obj vec First hr %#lx iter %p\n", hr, iter );
        if (iter)
        {
            uwp_iter_vt = *(const struct test_b5_uwp_iter_vtbl * const *)iter;
            vt = *(const struct test_winui_ev_vtbl * const *)iter;
            test_winui_ev_check_qi( vt, iter, &IID_IUnknown, iter, "obj iter IUnknown" );
            test_winui_ev_check_qi( vt, iter, &IID_IAgileObject, iter, "obj iter agile" );
            test_winui_ev_check_qi( vt, iter, &IID_IIterator_IInspectable_UWP_t, iter,
                                    "obj iter IInspectable param" );
            test_winui_ev_check_no_iid( vt, iter, &IID_IIterator_UIElement_UWP_t, "obj iter UIElement blocked" );
            test_winui_ev_check_no_iid( vt, iter, &IID_IIterator_PageStackEntry_UWP_t, "obj iter page blocked" );
            test_winui_ev_check_no_iid( vt, iter, &bogus_iid, "obj iter bogus" );
            test_winui_ev_check_no_iid( vt, iter, &IID_IReferenceTracker_wine, "obj iter tracker" );
            test_b2a_check_empty_iids( vt, iter, "obj iter" );
            test_b2a_check_rcn( vt, iter, rcn_iter, "obj iter" );
            test_b2a_check_tl( vt, iter, "obj iter" );
            has = TRUE;
            hr = uwp_iter_vt->get_HasCurrent( iter, &has );
            ok( hr == S_OK && has == FALSE, "obj iter HasCurrent v %d hr %#lx\n", has, hr );
            rel = vt->Release( iter );
            ok( rel == 0, "obj iter Release rel %lu\n", rel );
            vt = *(const struct test_winui_ev_vtbl * const *)obj;
        }
        ivt->Release( iterface );
    }
    rel = vt->Release( obj );
    ok( rel == 0, "obj vec final Release rel %lu\n", rel );

    /* ---- named generic vector runtime class ---- */
    obj = p_uwp( 2, 0, 0 );
    ok( obj != NULL, "named vector %p\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_b2a_check_rcn( vt, obj, rcn_rowdef, "named vec" );
        test_winui_ev_check_qi( vt, obj, &bogus_iid, obj, "named vec catch-all" );
        iterface = NULL;
        hr = vt->QueryInterface( obj, &IID_IIterable_RowDef_UWP_t, &iterface );
        ok( hr == S_OK && iterface != NULL && iterface != obj,
            "named vec IIterable RowDef hr %#lx face %p\n", hr, iterface );
        if (iterface) test_b5_face_vt( iterface )->Release( iterface );
        rel = vt->Release( obj );
        ok( rel == 0, "named vec Release rel %lu\n", rel );
    }

    /* ---- vector changed args ---- */
    obj = p_uwp( 3, 1, 42 );
    ok( obj != NULL, "vector changed args %p\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        vca_vt = *(const struct test_b5_vca_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "vca IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "vca IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "vca agile" );
        test_winui_ev_check_qi( vt, obj, &IID_IVectorChangedEventArgs_UWP_t, obj, "vca own iid" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "vca bogus" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "vca tracker" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_t, "vca tracker target" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IMarshal, "vca marshal" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IWeakReferenceSource_t, "vca weak" );
        test_b2a_check_null_out( vt, obj, "vca" );
        test_b2a_check_empty_iids( vt, obj, "vca" );
        test_b2a_check_rcn( vt, obj, rcn_vca, "vca" );
        test_b2a_check_tl( vt, obj, "vca" );
        change = -1;
        hr = vca_vt->get_CollectionChange( obj, &change );
        ok( hr == S_OK && change == 1, "vca CollectionChange hr %#lx change %d\n", hr, change );
        idx = 0;
        hr = vca_vt->get_Index( obj, &idx );
        ok( hr == S_OK && idx == 42, "vca Index hr %#lx idx %u\n", hr, idx );
        rel = vt->AddRef( obj );
        ok( rel == 2, "vca AddRef rel %lu\n", rel );
        rel = vt->Release( obj );
        ok( rel == 1, "vca Release rel %lu\n", rel );
        rel = vt->Release( obj );
        ok( rel == 0, "vca final Release rel %lu\n", rel );
    }

    /* ---- owner-backed vector: release at zero resets ref and keeps alive ---- */
    obj = p_uwp( 4, 1, 0 );
    ok( obj != NULL, "owned vector %p\n", obj );
    if (obj)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        rel = vt->Release( obj );
        ok( rel == 0, "owned vec release at zero rel %lu\n", rel );
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "owned vec still alive IUnknown" );
        test_winui_ev_check_qi( vt, obj, &bogus_iid, obj, "owned vec still alive catch-all" );
    }

    /* ---- standalone element iterator (uwp_el_iter) ---- */
    obj = p_uwp( 5, 0, 0 );
    ok( obj != NULL, "element iterator %p\n", obj );
    if (obj)
    {
        uwp_iter_vt = *(const struct test_b5_uwp_iter_vtbl * const *)obj;
        vt = *(const struct test_winui_ev_vtbl * const *)obj;
        test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "el iter IUnknown" );
        test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "el iter IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "el iter agile" );
        test_winui_ev_check_qi( vt, obj, &IID_IIterator_DO_UWP_t, obj, "el iter DO" );
        test_winui_ev_check_qi( vt, obj, &IID_IIterator_GradientStop_UWP_t, obj, "el iter GradientStop" );
        test_winui_ev_check_qi( vt, obj, &IID_IIterator_IInspectable_UWP_t, obj, "el iter IInspectable" );
        test_winui_ev_check_qi( vt, obj, &IID_IIterator_UIElement_UWP_t, obj, "el iter UIElement" );
        test_winui_ev_check_qi( vt, obj, &IID_IIterator_MenuFlyoutItemBase_WinUI_t, obj,
                                "el iter MenuFlyout WinUI" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IIterator_PageStackEntry_UWP_t, "el iter page blocked" );
        test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "el iter bogus" );
        test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "el iter tracker" );
        test_b2a_check_empty_iids( vt, obj, "el iter" );
        test_b2a_check_rcn( vt, obj, rcn_dep_iter, "el iter" );
        test_b2a_check_tl( vt, obj, "el iter" );
        has = TRUE;
        hr = uwp_iter_vt->get_HasCurrent( obj, &has );
        ok( hr == S_OK && has == FALSE, "el iter HasCurrent v %d hr %#lx\n", has, hr );
        rel = vt->Release( obj );
        ok( rel == 0, "el iter final Release rel %lu\n", rel );
    }

    /* ---- legacy WinUI collection/view/iterator: vtbl_dup 256-slot copies,
     * catch-all QI, reject list, leak-keep refs, iterator end snapshot ---- */
    item1.ref = 1;
    item2.ref = 1;
    coll = p_winui( 1, &item1, &item2 );
    ok( coll != NULL, "winui collection %p\n", coll );
    if (!coll) return;
    ok( item1.ref == 2 && item2.ref == 2, "winui coll append item refs %ld/%ld\n",
        item1.ref, item2.ref );
    vt = *(const struct test_winui_ev_vtbl * const *)coll;
    winui_coll_vt = *(const struct test_b5_winui_coll_vtbl * const *)coll;
    rawvt = *(void ***)coll;
    test_winui_ev_check_qi( vt, coll, &IID_IUnknown, coll, "winui coll IUnknown" );
    test_winui_ev_check_qi( vt, coll, &IID_IInspectable, coll, "winui coll IInspectable" );
    /* Historical GUID collision: IVectorView_RowDef == IAgileObject
     * {94ea2b94-e9cc-49e0-c0ff-ee64ca8f5b90}; the special arm runs before
     * the catch-all, so QI(IAgileObject) hands back the view shard. */
    {
        void *agile_face = NULL;
        hr = vt->QueryInterface( coll, &IID_IAgileObject, &agile_face );
        ok( hr == S_OK && agile_face != NULL && agile_face != coll,
            "winui coll agile collision shard hr %#lx face %p coll %p\n", hr, agile_face, coll );
        if (agile_face) test_b5_face_vt( agile_face )->Release( agile_face );
    }
    test_winui_ev_check_qi( vt, coll, &bogus_iid, coll, "winui coll catch-all" );
    test_winui_ev_check_no_iid( vt, coll, &IID_IReferenceTracker_wine, "winui coll tracker" );
    test_winui_ev_check_no_iid( vt, coll, &IID_IReferenceTrackerTarget_t, "winui coll tracker target" );
    test_winui_ev_check_no_iid( vt, coll, &IID_IWeakReferenceSource_t, "winui coll weak" );
    test_winui_ev_check_no_iid( vt, coll, &IID_IMarshal, "winui coll marshal" );
    test_b2a_check_null_out( vt, coll, "winui coll" );
    test_b2a_check_empty_iids( vt, coll, "winui coll" );
    test_b2a_check_rcn( vt, coll, rcn_rowdef_coll, "winui coll" );
    test_b2a_check_tl( vt, coll, "winui coll" );
    ok( rawvt && rawvt[255] != NULL, "winui coll vtbl 256-slot copy slot255 %p\n",
        rawvt ? rawvt[255] : NULL );

    size = 0;
    hr = winui_coll_vt->get_Size( coll, &size );
    ok( hr == S_OK && size == 2, "winui coll size hr %#lx size %u\n", hr, size );
    item = NULL;
    hr = winui_coll_vt->GetAt( coll, 0, &item );
    ok( hr == S_OK && item == &item1 && item1.ref == 3, "winui coll GetAt hr %#lx item %p ref %ld\n",
        hr, item, item1.ref );
    if (item) IInspectable_Release( (IInspectable *)item );
    found = FALSE;
    idx = 99;
    hr = winui_coll_vt->IndexOf( coll, &item2, &idx, &found );
    ok( hr == S_OK && idx == 1 && found == TRUE, "winui coll IndexOf hr %#lx idx %u found %d\n",
        hr, idx, found );
    face = NULL;
    hr = winui_coll_vt->GetView( coll, &face );
    ok( hr == S_OK && face == coll, "winui coll GetView hr %#lx face %p coll %p\n", hr, face, coll );
    if (face) vt->Release( face );

    /* QI IIterable<RowDefinition> cached dephased view + iterable view kind. */
    iterface = NULL;
    hr = vt->QueryInterface( coll, &IID_IIterable_RowDef_WinUI_t, &iterface );
    ok( hr == S_OK && iterface != NULL && iterface != coll,
        "winui coll IIterable QI hr %#lx iterable %p coll %p\n", hr, iterface, coll );
    if (!iterface) { vt->Release( coll ); return; }
    iterface2 = NULL;
    hr = vt->QueryInterface( coll, &IID_IIterable_RowDef_WinUI_t, &iterface2 );
    ok( hr == S_OK && iterface2 == iterface, "winui coll IIterable cached hr %#lx p %p expect %p\n",
        hr, iterface2, iterface );
    if (iterface2) test_b5_face_vt( iterface2 )->Release( iterface2 );
    winui_iterable_vt = *(const struct test_b5_winui_iterable_vtbl * const *)iterface;
    {
        const struct test_winui_ev_vtbl *ivt = *(const struct test_winui_ev_vtbl * const *)iterface;
        rawvt2 = *(void ***)iterface;
        test_winui_ev_check_qi( ivt, iterface, &IID_IUnknown, iterface, "winui iterable IUnknown" );
        test_winui_ev_check_qi( ivt, iterface, &bogus_iid, iterface, "winui iterable catch-all" );
        test_winui_ev_check_no_iid( ivt, iterface, &IID_IMarshal, "winui iterable marshal" );
        test_winui_ev_check_no_iid( ivt, iterface, &IID_IReferenceTracker_wine, "winui iterable tracker" );
        test_b2a_check_empty_iids( ivt, iterface, "winui iterable" );
        test_b2a_check_rcn( ivt, iterface, rcn_rowdef_iter, "winui iterable" );
        test_b2a_check_tl( ivt, iterface, "winui iterable" );
        ok( rawvt2 && rawvt2[255] != NULL && rawvt2 != rawvt,
            "winui iterable vtbl heap copy %p coll %p slot255 %p\n",
            rawvt2, rawvt, rawvt2 ? rawvt2[255] : NULL );
    }

    iter = NULL;
    hr = winui_iterable_vt->First( iterface, &iter );
    ok( hr == S_OK && iter != NULL, "winui iterable First hr %#lx iter %p\n", hr, iter );
    if (!iter) { test_b5_face_vt( iterface )->Release( iterface ); vt->Release( coll ); return; }
    winui_iter_vt = *(const struct test_b5_winui_iter_vtbl * const *)iter;
    {
        const struct test_winui_ev_vtbl *ivt = *(const struct test_winui_ev_vtbl * const *)iter;
        rawvt2 = *(void ***)iter;
        test_winui_ev_check_qi( ivt, iter, &IID_IUnknown, iter, "winui iter IUnknown" );
        test_winui_ev_check_qi( ivt, iter, &IID_IInspectable, iter, "winui iter IInspectable" );
        test_winui_ev_check_qi( ivt, iter, &IID_IAgileObject, iter, "winui iter agile" );
        test_winui_ev_check_qi( ivt, iter, &bogus_iid, iter, "winui iter catch-all" );
        test_winui_ev_check_no_iid( ivt, iter, &IID_IReferenceTracker_wine, "winui iter tracker" );
        test_winui_ev_check_no_iid( ivt, iter, &IID_IMarshal, "winui iter marshal" );
        test_b2a_check_empty_iids( ivt, iter, "winui iter" );
        test_b2a_check_rcn( ivt, iter, rcn_rowdef_iter, "winui iter" );
        test_b2a_check_tl( ivt, iter, "winui iter" );
        ok( rawvt2 && rawvt2[255] != NULL && rawvt2 != rawvt && rawvt2 != *(void ***)iterface,
            "winui iter vtbl heap copy %p slot255 %p\n", rawvt2, rawvt2 ? rawvt2[255] : NULL );
    }

    /* Iterator snapshot end semantics: iterable cached end=2, appended third
     * item must not extend Current/MoveNext enumeration. */
    hr = p_append( coll, &item3 );
    ok( hr == S_OK && item3.ref == 2, "winui coll append third hr %#lx ref %ld\n", hr, item3.ref );
    has = FALSE;
    hr = winui_iter_vt->get_HasCurrent( iter, &has );
    ok( hr == S_OK && has == TRUE, "winui iter HasCurrent hr %#lx v %d\n", hr, has );
    item = NULL;
    hr = winui_iter_vt->get_Current( iter, &item );
    ok( hr == S_OK && item == &item1 && item1.ref == 3, "winui iter Current0 hr %#lx item %p ref %ld\n",
        hr, item, item1.ref );
    if (item) IInspectable_Release( (IInspectable *)item );
    has = FALSE;
    hr = winui_iter_vt->MoveNext( iter, &has );
    ok( hr == S_OK && has == TRUE, "winui iter MoveNext1 hr %#lx v %d\n", hr, has );
    item = NULL;
    hr = winui_iter_vt->get_Current( iter, &item );
    ok( hr == S_OK && item == &item2 && item2.ref == 3, "winui iter Current1 hr %#lx item %p ref %ld\n",
        hr, item, item2.ref );
    if (item) IInspectable_Release( (IInspectable *)item );
    has = TRUE;
    hr = winui_iter_vt->MoveNext( iter, &has );
    ok( hr == S_OK && has == FALSE, "winui iter MoveNext end snapshot hr %#lx v %d\n", hr, has );
    has = TRUE;
    hr = winui_iter_vt->get_HasCurrent( iter, &has );
    ok( hr == S_OK && has == FALSE, "winui iter HasCurrent after end v %d\n", has );
    item = (void *)0xdeadbeef;
    hr = winui_iter_vt->get_Current( iter, &item );
    ok( hr == 0x8000000b && item == NULL, "winui iter Current after end hr %#lx item %p\n", hr, item );
    /* GetMany historically reads live coll->count (not end); lock it. */
    iter2 = NULL;
    hr = winui_iterable_vt->First( iterface, &iter2 );
    ok( hr == S_OK && iter2 != NULL && iter2 != iter,
        "winui iterable First second hr %#lx iter %p first %p\n", hr, iter2, iter );
    if (iter2)
    {
        void *got[5];
        const struct test_b5_winui_iter_vtbl *ivt2 = *(const struct test_b5_winui_iter_vtbl * const *)iter2;
        const struct test_winui_ev_vtbl *hvt2 = *(const struct test_winui_ev_vtbl * const *)iter2;
        void **raw2 = *(void ***)iter2;
        memset( got, 0, sizeof(got) );
        actual = 0;
        hr = ivt2->GetMany( iter2, 5, got, &actual );
        ok( hr == S_OK && actual == 3 && got[0] == &item1 && got[1] == &item2 && got[2] == &item3,
            "winui iter GetMany live count hr %#lx actual %u got %p,%p,%p\n",
            hr, actual, got[0], got[1], got[2] );
        ok( raw2 && raw2[255] != NULL && raw2 != *(void ***)iter,
            "winui iter second vtbl heap copy %p distinct\n", raw2 );
        rel = hvt2->Release( iter2 );
        ok( rel == 1, "winui iter leak-keep Release rel %lu\n", rel );
    }
    /* VTbl copy distinctness across two collections, slot count width. */
    coll2 = p_winui( 0, NULL, NULL );
    ok( coll2 != NULL, "winui collection second %p\n", coll2 );
    if (coll2)
    {
        void **raw2 = *(void ***)coll2;
        ok( raw2 != rawvt && raw2[255] != NULL && raw2[0] == rawvt[0] && raw2[6] == rawvt[6],
            "winui coll vtbl copies distinct raw %p/%p slot0 %p/%p slot6 %p/%p slot255 %p\n",
            raw2, rawvt, raw2[0], rawvt[0], raw2[6], rawvt[6], raw2[255] );
        rel = (*(const struct test_winui_ev_vtbl * const *)coll2)->Release( coll2 );
        ok( rel == 1, "winui coll2 leak-keep Release rel %lu\n", rel );
    }

    /* VectorView<RowDefinition> shard: heap-dup vtbl, GetMany_view 3-arg
     * slot, shared array, free at zero and parent cache cleared. */
    view = NULL;
    hr = vt->QueryInterface( coll, &IID_IVectorView_RowDef_WinUI_t, &view );
    ok( hr == S_OK && view != NULL && view != coll,
        "winui view QI hr %#lx view %p coll %p\n", hr, view, coll );
    if (view)
    {
        const struct test_winui_ev_vtbl *svt = *(const struct test_winui_ev_vtbl * const *)view;
        winui_view_vt = *(const struct test_b5_winui_view_vtbl * const *)view;
        rawvt2 = *(void ***)view;
        ok( rawvt2 != rawvt && rawvt2[255] != NULL, "winui view vtbl heap copy %p slot255 %p\n",
            rawvt2, rawvt2 ? rawvt2[255] : NULL );
        test_winui_ev_check_qi( svt, view, &IID_IUnknown, view, "winui view IUnknown" );
        test_winui_ev_check_qi( svt, view, &bogus_iid, view, "winui view catch-all" );
        test_winui_ev_check_no_iid( svt, view, &IID_IReferenceTracker_wine, "winui view tracker" );
        test_winui_ev_check_no_iid( svt, view, &IID_IMarshal, "winui view marshal" );
        test_b2a_check_empty_iids( svt, view, "winui view" );
        test_b2a_check_rcn( svt, view, rcn_rowdef_coll, "winui view" );
        test_b2a_check_tl( svt, view, "winui view" );

        size = 0;
        hr = winui_view_vt->get_Size( view, &size );
        ok( hr == S_OK && size == 3, "winui view size hr %#lx size %u\n", hr, size );
        item = NULL;
        hr = winui_view_vt->GetAt( view, 2, &item );
        ok( hr == S_OK && item == &item3 && item3.ref == 3, "winui view GetAt2 hr %#lx item %p ref %ld\n",
            hr, item, item3.ref );
        if (item) IInspectable_Release( (IInspectable *)item );
        {
            void *many[4];
            memset( many, 0, sizeof(many) );
            actual = 0;
            hr = winui_view_vt->GetMany( view, 2, many, &actual );
            ok( hr == S_OK && actual == 2 && many[0] == &item1 && many[1] == &item2,
                "winui view GetMany(3-arg) hr %#lx actual %u many %p,%p\n", hr, actual, many[0], many[1] );
        }
        /* Cached view pointer reuse increments the shared core refcount. */
        view2 = NULL;
        hr = vt->QueryInterface( coll, &IID_IVectorView_RowDef_WinUI_t, &view2 );
        ok( hr == S_OK && view2 == view, "winui view cached hr %#lx p %p expect %p\n",
            hr, view2, view );
        if (view2) svt->Release( view2 );
        rel = svt->AddRef( view );
        ok( rel == 2, "winui view AddRef rel %lu\n", rel );
        rel = svt->Release( view );
        ok( rel == 1, "winui view Release rel %lu\n", rel );
        rel = svt->Release( view );
        ok( rel == 0, "winui view free Release rel %lu\n", rel );
        /* parent cache cleared: fresh query creates a new shard and works. */
        view = NULL;
        hr = vt->QueryInterface( coll, &IID_IVectorView_RowDef_WinUI_t, &view );
        ok( hr == S_OK && view != NULL, "winui view recreate hr %#lx view %p\n", hr, view );
        if (view)
        {
            svt = *(const struct test_winui_ev_vtbl * const *)view;
            rel = svt->Release( view );
            ok( rel == 0, "winui recreated view Release rel %lu\n", rel );
        }
    }

    /* Iterable cached view leak-keep ref semantics. */
    {
        const struct test_winui_ev_vtbl *ivt = *(const struct test_winui_ev_vtbl * const *)iterface;
        rel = ivt->Release( iterface );
        ok( rel == 1, "winui iterable leak-keep Release rel %lu\n", rel );
        rel = test_b5_face_vt( iter )->Release( iter );
        ok( rel == 1, "winui iter leak-keep Release rel %lu\n", rel );
    }

    rel = vt->Release( coll );
    ok( rel == 1, "winui coll leak-keep Release rel %lu\n", rel );
    rel = vt->Release( coll );
    ok( rel == 1, "winui coll repeated leak-keep Release rel %lu\n", rel );
}

/* Phase B6: storyboard runtime auxiliary objects migrated to winrt_object.h
 * flat slots.  Pins peer faces/reject list, mica/xoc/pdoc factory fixed refs
 * and activation, printdoc weak src/ref resolve/lifetime and tracker rejects. */
static void test_WinrtCoreStoryboardAuxObjects(void)
{
    static const GUID IID_IAutomationPeer_UWP_t =
        { 0x35aac87a, 0x62ee, 0x4d3e, { 0xa2, 0x4c, 0x2b, 0xc8, 0x43, 0x2d, 0x68, 0xb7 } };
    static const GUID IID_IAutomationPeer_UWP_ALT_t =
        { 0x37f929b9, 0x08a5, 0x4439, { 0x90, 0x17, 0x63, 0xa9, 0x35, 0x35, 0x69, 0x0c } };
    static const GUID IID_IAutomationPeer7_UWP_t =
        { 0x796b3287, 0xe642, 0x48ab, { 0xb2, 0x23, 0x52, 0x08, 0xb4, 0x1d, 0xa9, 0xd6 } };
    static const GUID IID_IFrameworkElementAutomationPeer_UWP_t =
        { 0xb90ad781, 0xbfeb, 0x4451, { 0xbd, 0x47, 0x9f, 0x3a, 0x63, 0xeb, 0xd2, 0x4a } };
    static const GUID IID_IInvokeProvider_UWP_t =
        { 0xf7d1a187, 0xb13c, 0x4540, { 0xb0, 0x9e, 0x67, 0x78, 0xe2, 0xdc, 0x9b, 0xa5 } };
    static const GUID IID_IXamlOptionalChangesStatics_t =
        { 0xedb65323, 0x1884, 0x51c9, { 0x8b, 0x79, 0x71, 0x95, 0x54, 0xde, 0x4d, 0xd9 } };
    static const GUID IID_IMicaBackdropFactory_t =
        { 0x774379ce, 0x74bd, 0x59d4, { 0x84, 0x9d, 0xd9, 0x9c, 0x41, 0x84, 0xd8, 0x38 } };
    static const GUID IID_IMicaBackdrop_t =
        { 0x2f9d505e, 0xf386, 0x548d, { 0x98, 0x11, 0x7e, 0xbf, 0xd2, 0x73, 0xf2, 0x91 } };
    static const GUID IID_ISystemBackdrop_WinUI_t =
        { 0x5aeed5c4, 0x37ac, 0x5852, { 0xb7, 0x3f, 0x1b, 0x76, 0xeb, 0xc3, 0x20, 0x5f } };
    static const GUID IID_IPrintDocumentFactory_WinUI_t =
        { 0xc4c1bc12, 0x84d1, 0x539c, { 0xb4, 0x16, 0xd7, 0xe5, 0x4c, 0x45, 0xab, 0x58 } };
    static const GUID IID_IPrintDocument_WinUI_t =
        { 0x1e4d1282, 0xf345, 0x5fc9, { 0xa4, 0x8b, 0xe1, 0xeb, 0xac, 0x28, 0x56, 0x21 } };
    static const GUID IID_IWeakReferenceSource_t =
        { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID IID_IWeakReference_t =
        { 0x00000037, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID IID_IReferenceTrackerTarget_UWP2_t =
        { 0x64e71ddf, 0x2424, 0x4ec5, { 0x86, 0x27, 0x15, 0x05, 0x08, 0x96, 0xd9, 0xb6 } };
    static const GUID IID_IPropertyValue_test =
        { 0x4bd682dd, 0x7554, 0x40e9, { 0x9a, 0x9b, 0x82, 0x65, 0x4e, 0xde, 0x7e, 0x62 } };
    static const GUID bogus_iid =
        { 0x5e7c2d19, 0x1f88, 0x4c43, { 0xa6, 0x22, 0x9b, 0x71, 0xe4, 0x36, 0x0d, 0x55 } };
    static const WCHAR rcn_peer[] = L"Windows.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer";
    static const WCHAR rcn_mica[] = L"Microsoft.UI.Xaml.Media.MicaBackdrop";
    static const WCHAR rcn_xoc[] = L"Microsoft.UI.Xaml.Settings.XamlOptionalChanges";
    static const WCHAR rcn_pdoc[] = L"Microsoft.UI.Xaml.Printing.PrintDocument";
    struct b6_peer_vtbl7
    {
        struct test_winui_ev_vtbl base;
        HRESULT (WINAPI *GetPattern)( void *, int, void ** );
    };
    struct b6_invoke_vtbl7
    {
        struct test_winui_ev_vtbl base;
        HRESULT (WINAPI *Invoke)( void * );
    };
    struct b6_mica_vtbl8
    {
        struct test_winui_ev_vtbl base;
        HRESULT (WINAPI *get_Kind)( void *, INT32 * );
        HRESULT (WINAPI *put_Kind)( void *, INT32 );
    };
    struct b6_factory_vtbl7
    {
        struct test_winui_ev_vtbl base;
        HRESULT (WINAPI *ActivateInstance)( void *, IInspectable ** );
    };
    struct b6_comp_vtbl7
    {
        struct test_winui_ev_vtbl base;
        HRESULT (WINAPI *CreateInstance)( void *, void *, void **, void ** );
    };
    struct b6_xoc_statics_vtbl7
    {
        struct test_winui_ev_vtbl base;
        HRESULT (WINAPI *IsEnabled)( void *, INT32, boolean * );
    };
    struct b6_weak_src_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetWeakReference)( void *, void ** );
    };
    struct b6_weak_ref_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *Resolve)( void *, REFIID, void ** );
    };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_aux)( long, void *, void * ) = NULL;
    void *obj = NULL, *face = NULL, *inv = NULL, *peer7 = NULL, *feap = NULL;
    void *fac = NULL, *comp = NULL, *sf = NULL, *inst = NULL, *inner = NULL;
    void *outinst = NULL, *ws = NULL, *wr = NULL, *res = NULL, *pat = NULL;
    const struct test_winui_ev_vtbl *vt = NULL, *fvt = NULL, *cvt = NULL, *svt = NULL;
    const struct b6_peer_vtbl7 *pvt = NULL;
    const struct b6_invoke_vtbl7 *ivt = NULL;
    const struct b6_mica_vtbl8 *mvt = NULL;
    const struct b6_factory_vtbl7 *v7 = NULL;
    const struct b6_comp_vtbl7 *c7 = NULL;
    const struct b6_xoc_statics_vtbl7 *xvt = NULL;
    const struct b6_weak_src_vtbl *wsvt = NULL;
    const struct b6_weak_ref_vtbl *wrvt = NULL;
    ULONG added, released, rel;
    IID *iids;
    ULONG count;
    TrustLevel level;
    INT32 kind = 0;
    boolean enabled = FALSE;
    HSTRING name = NULL;
    HRESULT hr;
    UINT32 i;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_aux = (void *)GetProcAddress( hmod, "uwp_test_storyboard_aux_objects" );
    ok( !!p_aux, "uwp_test_storyboard_aux_objects not exported\n" );
    if (!p_aux) return;

    /* ---- FrameworkElementAutomationPeer runtime object ---- */
    obj = p_aux( 0, NULL, NULL );
    ok( obj != NULL, "auto peer object %p.\n", obj );
    if (!obj) return;
    vt = *(const struct test_winui_ev_vtbl * const *)obj;
    pvt = *(const struct b6_peer_vtbl7 * const *)obj;
    test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "peer IUnknown" );
    test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "peer IInspectable" );
    test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "peer IAgileObject" );
    test_winui_ev_check_qi( vt, obj, &IID_IAutomationPeer_UWP_t, obj, "peer own iid" );
    test_winui_ev_check_qi( vt, obj, &IID_IAutomationPeer_UWP_ALT_t, obj, "peer alt iid" );
    test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "peer bogus" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IMarshal, "peer marshal" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "peer tracker wine" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_t, "peer tracker target" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_UWP2_t, "peer tracker target2" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IWeakReferenceSource_t, "peer weak src" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IPropertyValue_test, "peer property value" );
    test_b2a_check_null_out( vt, obj, "peer" );
    test_b2a_check_empty_iids( vt, obj, "peer" );
    test_b2a_check_rcn( vt, obj, rcn_peer, "peer" );
    test_b2a_check_tl( vt, obj, "peer" );

    inv = NULL;
    hr = vt->QueryInterface( obj, &IID_IInvokeProvider_UWP_t, &inv );
    ok( hr == S_OK && inv != NULL && inv != obj, "peer invoke face hr %#lx inv %p.\n", hr, inv );
    if (SUCCEEDED( hr ) && inv)
    {
        ivt = *(const struct b6_invoke_vtbl7 * const *)inv;
        test_winui_ev_check_qi( &ivt->base, inv, &IID_IUnknown, obj, "peer invoke IUnknown" );
        test_winui_ev_check_qi( &ivt->base, inv, &IID_IInspectable, obj, "peer invoke IInspectable" );
        test_winui_ev_check_qi( &ivt->base, inv, &IID_IAgileObject, obj, "peer invoke IAgileObject" );
        test_winui_ev_check_qi( &ivt->base, inv, &IID_IInvokeProvider_UWP_t, inv, "peer invoke own iid" );
        test_winui_ev_check_no_iid( &ivt->base, inv, &bogus_iid, "peer invoke bogus" );
        test_winui_ev_check_no_iid( &ivt->base, inv, &IID_IReferenceTracker_wine, "peer invoke tracker wine" );
        hr = ivt->Invoke( inv );
        ok( hr == S_OK, "peer Invoke hr %#lx.\n", hr );
        added = ivt->base.AddRef( inv );
        released = ivt->base.Release( inv );
        ok( added == 3 && released == 2, "peer shared refs %lu/%lu.\n", added, released );
    }
    pat = (void *)0xdeadbeef;
    hr = pvt->GetPattern( obj, 0, &pat );
    ok( hr == S_OK && pat != NULL && pat != obj, "peer GetPattern Invoke hr %#lx pat %p.\n", hr, pat );
    if (SUCCEEDED( hr ) && pat)
    {
        const struct test_winui_ev_vtbl *patvt = *(const struct test_winui_ev_vtbl * const *)pat;
        patvt->Release( pat );
    }
    pat = (void *)0xdeadbeef;
    hr = pvt->GetPattern( obj, 1, &pat );
    ok( hr == S_OK && pat == NULL, "peer GetPattern miss hr %#lx pat %p.\n", hr, pat );

    peer7 = NULL;
    hr = vt->QueryInterface( obj, &IID_IAutomationPeer7_UWP_t, &peer7 );
    ok( hr == S_OK && peer7 != NULL && peer7 != obj && peer7 != inv,
        "peer7 face hr %#lx face %p.\n", hr, peer7 );
    if (SUCCEEDED( hr ) && peer7)
    {
        const struct test_winui_ev_vtbl *p7vt = *(const struct test_winui_ev_vtbl * const *)peer7;
        test_winui_ev_check_qi( p7vt, peer7, &IID_IUnknown, obj, "peer7 IUnknown" );
        test_winui_ev_check_qi( p7vt, peer7, &IID_IAutomationPeer7_UWP_t, peer7, "peer7 own iid" );
        p7vt->Release( peer7 );
    }
    feap = NULL;
    hr = vt->QueryInterface( obj, &IID_IFrameworkElementAutomationPeer_UWP_t, &feap );
    ok( hr == S_OK && feap != NULL && feap != obj && feap != peer7 && feap != inv,
        "feap face hr %#lx face %p.\n", hr, feap );
    if (SUCCEEDED( hr ) && feap)
    {
        const struct test_winui_ev_vtbl *fevt = *(const struct test_winui_ev_vtbl * const *)feap;
        test_winui_ev_check_qi( fevt, feap, &IID_IUnknown, obj, "feap IUnknown" );
        test_winui_ev_check_qi( fevt, feap, &IID_IFrameworkElementAutomationPeer_UWP_t, feap, "feap own iid" );
        fevt->Release( feap );
    }
    if (inv)
    {
        ivt = *(const struct b6_invoke_vtbl7 * const *)inv;
        rel = ivt->base.Release( inv );
        ok( rel == 1, "peer invoke drop rel %lu.\n", rel );
    }
    added = vt->AddRef( obj );
    released = vt->Release( obj );
    ok( added == 2 && released == 1, "peer refs %lu/%lu.\n", added, released );
    rel = vt->Release( obj );
    ok( rel == 0, "peer final Release rel %lu.\n", rel );

    /* ---- MicaBackdrop dynamic object ---- */
    obj = p_aux( 1, NULL, NULL );
    ok( obj != NULL, "mica object %p.\n", obj );
    if (!obj) return;
    vt = *(const struct test_winui_ev_vtbl * const *)obj;
    mvt = *(const struct b6_mica_vtbl8 * const *)obj;
    test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "mica IUnknown" );
    test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "mica IInspectable" );
    test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "mica IAgileObject" );
    test_winui_ev_check_qi( vt, obj, &IID_IMicaBackdrop_t, obj, "mica own iid" );
    test_winui_ev_check_qi( vt, obj, &IID_ISystemBackdrop_WinUI_t, obj, "mica backdrop iid" );
    test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "mica bogus" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "mica tracker wine" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_t, "mica tracker target" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IMarshal, "mica marshal" );
    test_b2a_check_null_out( vt, obj, "mica" );
    test_b2a_check_empty_iids( vt, obj, "mica" );
    test_b2a_check_rcn( vt, obj, rcn_mica, "mica" );
    test_b2a_check_tl( vt, obj, "mica" );
    kind = 0x12345678;
    hr = mvt->get_Kind( obj, &kind );
    ok( hr == S_OK && kind == 0, "mica initial Kind hr %#lx kind %d.\n", hr, kind );
    hr = mvt->put_Kind( obj, -7 );
    ok( hr == S_OK, "mica put_Kind hr %#lx.\n", hr );
    hr = mvt->get_Kind( obj, &kind );
    ok( hr == S_OK && kind == -7, "mica Kind roundtrip hr %#lx kind %d.\n", hr, kind );
    added = vt->AddRef( obj );
    released = vt->Release( obj );
    ok( added == 2 && released == 1, "mica dynamic refs %lu/%lu.\n", added, released );
    rel = vt->Release( obj );
    ok( rel == 0, "mica final Release rel %lu.\n", rel );

    /* ---- MicaBackdrop factory singleton ---- */
    fac = p_aux( 4, NULL, NULL );
    ok( fac != NULL, "mica factory %p.\n", fac );
    if (!fac) return;
    vt = *(const struct test_winui_ev_vtbl * const *)fac;
    v7 = *(const struct b6_factory_vtbl7 * const *)fac;
    test_winui_ev_check_qi( vt, fac, &IID_IUnknown, fac, "mica fac IUnknown" );
    test_winui_ev_check_qi( vt, fac, &IID_IInspectable, fac, "mica fac IInspectable" );
    test_winui_ev_check_qi( vt, fac, &IID_IAgileObject, fac, "mica fac IAgileObject" );
    test_winui_ev_check_qi( vt, fac, &IID_IActivationFactory, fac, "mica fac activation" );
    test_winui_ev_check_no_iid( vt, fac, &bogus_iid, "mica fac bogus" );
    test_winui_ev_check_no_iid( vt, fac, &IID_IReferenceTracker_wine, "mica fac tracker wine" );
    test_winui_ev_check_no_iid( vt, fac, &IID_IReferenceTrackerTarget_t, "mica fac tracker target" );
    test_winui_ev_check_no_iid( vt, fac, &IID_IMarshal, "mica fac marshal" );
    test_b2a_check_null_out( vt, fac, "mica fac" );
    test_b2a_check_empty_iids( vt, fac, "mica fac" );
    test_b2a_check_rcn( vt, fac, rcn_mica, "mica fac" );
    test_b2a_check_tl( vt, fac, "mica fac" );
    comp = NULL;
    hr = vt->QueryInterface( fac, &IID_IMicaBackdropFactory_t, &comp );
    ok( hr == S_OK && comp != NULL && comp != fac, "mica factory face hr %#lx face %p.\n", hr, comp );
    if (SUCCEEDED( hr ) && comp)
    {
        cvt = *(const struct test_winui_ev_vtbl * const *)comp;
        test_winui_ev_check_qi( cvt, comp, &IID_IUnknown, fac, "mica fac comp IUnknown" );
        test_winui_ev_check_qi( cvt, comp, &IID_IMicaBackdropFactory_t, comp, "mica fac comp own iid" );
        c7 = *(const struct b6_comp_vtbl7 * const *)comp;
        inner = NULL;
        outinst = NULL;
        hr = c7->CreateInstance( comp, NULL, &inner, &outinst );
        ok( hr == S_OK && inner != NULL && outinst == inner,
            "mica CreateInstance hr %#lx inner %p out %p.\n", hr, inner, outinst );
        if (inner && outinst)
        {
            const struct test_winui_ev_vtbl *ivt2 = *(const struct test_winui_ev_vtbl * const *)inner;
            hr = ivt2->QueryInterface( inner, &IID_IMicaBackdrop_t, &face );
            ok( hr == S_OK && face == inner, "mica created QI hr %#lx face %p.\n", hr, face );
            if (face) ivt2->Release( face );
            rel = ivt2->Release( inner );
            ok( rel == 1, "mica created inner release rel %lu.\n", rel );
            rel = ivt2->Release( outinst );
            ok( rel == 0, "mica created final release rel %lu.\n", rel );
        }
        cvt->Release( comp );
    }
    added = vt->AddRef( fac );
    released = vt->Release( fac );
    ok( added == 2 && released == 1, "mica fac fixed refs %lu/%lu.\n", added, released );
    added = vt->AddRef( fac );
    released = vt->Release( fac );
    ok( added == 2 && released == 1, "mica fac repeated fixed refs %lu/%lu.\n", added, released );
    inst = (void *)0xdeadbeef;
    hr = v7->ActivateInstance( fac, (IInspectable **)&inst );
    ok( hr == S_OK && inst != NULL && inst != (void *)0xdeadbeef,
        "mica ActivateInstance hr %#lx inst %p.\n", hr, inst );
    if (SUCCEEDED( hr ) && inst)
    {
        const struct test_winui_ev_vtbl *ivt2 = *(const struct test_winui_ev_vtbl * const *)inst;
        hr = ivt2->QueryInterface( inst, &IID_IMicaBackdrop_t, &face );
        ok( hr == S_OK && face == inst, "mica act QI hr %#lx face %p.\n", hr, face );
        if (face) ivt2->Release( face );
        rel = ivt2->Release( inst );
        ok( rel == 0, "mica act release rel %lu.\n", rel );
    }

    /* ---- XamlOptionalChanges factory singleton ---- */
    fac = p_aux( 3, NULL, NULL );
    ok( fac != NULL, "xoc factory %p.\n", fac );
    if (!fac) return;
    vt = *(const struct test_winui_ev_vtbl * const *)fac;
    v7 = *(const struct b6_factory_vtbl7 * const *)fac;
    test_winui_ev_check_qi( vt, fac, &IID_IUnknown, fac, "xoc IUnknown" );
    test_winui_ev_check_qi( vt, fac, &IID_IInspectable, fac, "xoc IInspectable" );
    test_winui_ev_check_qi( vt, fac, &IID_IAgileObject, fac, "xoc IAgileObject" );
    test_winui_ev_check_qi( vt, fac, &IID_IActivationFactory, fac, "xoc activation" );
    test_winui_ev_check_no_iid( vt, fac, &bogus_iid, "xoc bogus" );
    test_winui_ev_check_no_iid( vt, fac, &IID_IReferenceTracker_wine, "xoc tracker wine" );
    test_winui_ev_check_no_iid( vt, fac, &IID_IReferenceTrackerTarget_t, "xoc tracker target" );
    test_winui_ev_check_no_iid( vt, fac, &IID_IMarshal, "xoc marshal" );
    test_b2a_check_null_out( vt, fac, "xoc" );
    test_b2a_check_empty_iids( vt, fac, "xoc" );
    test_b2a_check_rcn( vt, fac, rcn_xoc, "xoc" );
    test_b2a_check_tl( vt, fac, "xoc" );
    sf = NULL;
    hr = vt->QueryInterface( fac, &IID_IXamlOptionalChangesStatics_t, &sf );
    ok( hr == S_OK && sf != NULL && sf != fac, "xoc statics face hr %#lx sf %p.\n", hr, sf );
    if (SUCCEEDED( hr ) && sf)
    {
        svt = *(const struct test_winui_ev_vtbl * const *)sf;
        xvt = *(const struct b6_xoc_statics_vtbl7 * const *)sf;
        test_winui_ev_check_qi( svt, sf, &IID_IUnknown, fac, "xoc statics IUnknown" );
        test_winui_ev_check_qi( svt, sf, &IID_IInspectable, fac, "xoc statics IInspectable" );
        test_winui_ev_check_qi( svt, sf, &IID_IXamlOptionalChangesStatics_t, sf, "xoc statics own iid" );
        enabled = FALSE;
        hr = xvt->IsEnabled( sf, 5, &enabled );
        ok( hr == S_OK && enabled == TRUE, "xoc IsEnabled hr %#lx enabled %d.\n", hr, enabled );
        svt->Release( sf );
    }
    added = vt->AddRef( fac );
    released = vt->Release( fac );
    ok( added == 2 && released == 1, "xoc fixed refs %lu/%lu.\n", added, released );
    added = vt->AddRef( fac );
    released = vt->Release( fac );
    ok( added == 2 && released == 1, "xoc repeated fixed refs %lu/%lu.\n", added, released );
    inst = (void *)0xdeadbeef;
    hr = v7->ActivateInstance( fac, (IInspectable **)&inst );
    ok( hr == E_NOTIMPL && inst == NULL, "xoc ActivateInstance hr %#lx inst %p.\n", hr, inst );

    /* ---- PrintDocument object + weak faces ---- */
    obj = p_aux( 2, NULL, NULL );
    ok( obj != NULL, "printdoc object %p.\n", obj );
    if (!obj) return;
    vt = *(const struct test_winui_ev_vtbl * const *)obj;
    test_winui_ev_check_qi( vt, obj, &IID_IUnknown, obj, "pdoc IUnknown" );
    test_winui_ev_check_qi( vt, obj, &IID_IInspectable, obj, "pdoc IInspectable" );
    test_winui_ev_check_qi( vt, obj, &IID_IAgileObject, obj, "pdoc IAgileObject" );
    test_winui_ev_check_qi( vt, obj, &IID_IPrintDocument_WinUI_t, obj, "pdoc own iid" );
    test_winui_ev_check_no_iid( vt, obj, &bogus_iid, "pdoc bogus" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IMarshal, "pdoc marshal" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTracker_wine, "pdoc tracker wine" );
    test_winui_ev_check_no_iid( vt, obj, &IID_IReferenceTrackerTarget_t, "pdoc tracker target" );
    test_b2a_check_null_out( vt, obj, "pdoc" );
    test_b2a_check_empty_iids( vt, obj, "pdoc" );
    test_b2a_check_rcn( vt, obj, rcn_pdoc, "pdoc" );
    test_b2a_check_tl( vt, obj, "pdoc" );
    ws = NULL;
    hr = vt->QueryInterface( obj, &IID_IWeakReferenceSource_t, &ws );
    ok( hr == S_OK && ws != NULL && ws != obj, "pdoc weak src hr %#lx ws %p.\n", hr, ws );
    if (SUCCEEDED( hr ) && ws)
    {
        wsvt = *(const struct b6_weak_src_vtbl * const *)ws;
        face = NULL;
        hr = wsvt->QueryInterface( ws, &IID_IUnknown, &face );
        ok( hr == S_OK && face == obj, "pdoc ws IUnknown hr %#lx face %p.\n", hr, face );
        if (face) vt->Release( face );
        face = NULL;
        hr = wsvt->QueryInterface( ws, &IID_IWeakReferenceSource_t, &face );
        ok( hr == S_OK && face == ws, "pdoc ws own iid hr %#lx face %p.\n", hr, face );
        if (face) wsvt->Release( face );
        wr = NULL;
        hr = wsvt->GetWeakReference( ws, &wr );
        ok( hr == S_OK && wr != NULL && wr != ws && wr != obj,
            "pdoc GetWeakReference hr %#lx wr %p.\n", hr, wr );
        if (SUCCEEDED( hr ) && wr)
        {
            wrvt = *(const struct b6_weak_ref_vtbl * const *)wr;
            face = NULL;
            hr = wrvt->QueryInterface( wr, &IID_IUnknown, &face );
            ok( hr == S_OK && face == obj, "pdoc wr IUnknown hr %#lx face %p.\n", hr, face );
            if (face) vt->Release( face );
            face = NULL;
            hr = wrvt->QueryInterface( wr, &IID_IWeakReference_t, &face );
            ok( hr == S_OK && face == wr, "pdoc wr own iid hr %#lx face %p.\n", hr, face );
            if (face) wrvt->Release( face );
            res = NULL;
            hr = wrvt->Resolve( wr, &IID_IPrintDocument_WinUI_t, &res );
            ok( hr == S_OK && res == obj, "pdoc wr Resolve hr %#lx res %p.\n", hr, res );
            if (res) rel = vt->Release( res );
            else rel = 0;
            ok( rel == 3, "pdoc resolve keep rel %lu.\n", rel );
            res = (void *)0xdeadbeef;
            hr = wrvt->Resolve( wr, &bogus_iid, &res );
            ok( hr == E_NOINTERFACE && res == NULL, "pdoc wr Resolve bogus hr %#lx res %p.\n", hr, res );
            added = wrvt->AddRef( wr );
            released = wrvt->Release( wr );
            ok( added == 4 && released == 3, "pdoc wr shared refs %lu/%lu.\n", added, released );
        }
    }
    if (wr)
    {
        rel = wrvt->Release( wr );
        ok( rel == 2, "pdoc wr drop rel %lu.\n", rel );
    }
    if (ws)
    {
        rel = wsvt->Release( ws );
        ok( rel == 1, "pdoc ws drop rel %lu.\n", rel );
    }
    rel = vt->Release( obj );
    ok( rel == 0, "pdoc final Release rel %lu.\n", rel );

    /* ---- PrintDocument factory singleton ---- */
    fac = p_aux( 5, NULL, NULL );
    ok( fac != NULL, "pdoc factory %p.\n", fac );
    if (!fac) return;
    vt = *(const struct test_winui_ev_vtbl * const *)fac;
    v7 = *(const struct b6_factory_vtbl7 * const *)fac;
    test_winui_ev_check_qi( vt, fac, &IID_IUnknown, fac, "pdoc fac IUnknown" );
    test_winui_ev_check_qi( vt, fac, &IID_IInspectable, fac, "pdoc fac IInspectable" );
    test_winui_ev_check_qi( vt, fac, &IID_IAgileObject, fac, "pdoc fac IAgileObject" );
    test_winui_ev_check_qi( vt, fac, &IID_IActivationFactory, fac, "pdoc fac activation" );
    test_winui_ev_check_no_iid( vt, fac, &bogus_iid, "pdoc fac bogus" );
    test_winui_ev_check_no_iid( vt, fac, &IID_IReferenceTracker_wine, "pdoc fac tracker wine" );
    test_winui_ev_check_no_iid( vt, fac, &IID_IReferenceTrackerTarget_t, "pdoc fac tracker target" );
    test_winui_ev_check_no_iid( vt, fac, &IID_IMarshal, "pdoc fac marshal" );
    test_b2a_check_null_out( vt, fac, "pdoc fac" );
    test_b2a_check_empty_iids( vt, fac, "pdoc fac" );
    test_b2a_check_rcn( vt, fac, rcn_pdoc, "pdoc fac" );
    test_b2a_check_tl( vt, fac, "pdoc fac" );
    comp = NULL;
    hr = vt->QueryInterface( fac, &IID_IPrintDocumentFactory_WinUI_t, &comp );
    ok( hr == S_OK && comp != NULL && comp != fac, "pdoc factory face hr %#lx comp %p.\n", hr, comp );
    if (SUCCEEDED( hr ) && comp)
    {
        cvt = *(const struct test_winui_ev_vtbl * const *)comp;
        test_winui_ev_check_qi( cvt, comp, &IID_IUnknown, fac, "pdoc fac comp IUnknown" );
        test_winui_ev_check_qi( cvt, comp, &IID_IPrintDocumentFactory_WinUI_t, comp, "pdoc fac comp own iid" );
        c7 = *(const struct b6_comp_vtbl7 * const *)comp;
        inner = NULL;
        outinst = NULL;
        hr = c7->CreateInstance( comp, NULL, &inner, &outinst );
        ok( hr == S_OK && inner != NULL && outinst == inner,
            "pdoc CreateInstance hr %#lx inner %p out %p.\n", hr, inner, outinst );
        if (inner && outinst)
        {
            const struct test_winui_ev_vtbl *ivt2 = *(const struct test_winui_ev_vtbl * const *)inner;
            hr = ivt2->QueryInterface( inner, &IID_IPrintDocument_WinUI_t, &face );
            ok( hr == S_OK && face == inner, "pdoc created QI hr %#lx face %p.\n", hr, face );
            if (face) ivt2->Release( face );
            rel = ivt2->Release( inner );
            ok( rel == 1, "pdoc created inner release rel %lu.\n", rel );
            rel = ivt2->Release( outinst );
            ok( rel == 0, "pdoc created final release rel %lu.\n", rel );
        }
        cvt->Release( comp );
    }
    added = vt->AddRef( fac );
    released = vt->Release( fac );
    ok( added == 2 && released == 1, "pdoc fac fixed refs %lu/%lu.\n", added, released );
    added = vt->AddRef( fac );
    released = vt->Release( fac );
    ok( added == 2 && released == 1, "pdoc fac repeated fixed refs %lu/%lu.\n", added, released );
    inst = NULL;
    hr = v7->ActivateInstance( fac, (IInspectable **)&inst );
    ok( hr == S_OK && inst != NULL, "pdoc ActivateInstance hr %#lx inst %p.\n", hr, inst );
    if (SUCCEEDED( hr ) && inst)
    {
        const struct test_winui_ev_vtbl *ivt2 = *(const struct test_winui_ev_vtbl * const *)inst;
        hr = ivt2->QueryInterface( inst, &IID_IPrintDocument_WinUI_t, &face );
        ok( hr == S_OK && face == inst, "pdoc act QI hr %#lx face %p.\n", hr, face );
        if (face) ivt2->Release( face );
        rel = ivt2->Release( inst );
        ok( rel == 0, "pdoc act release rel %lu.\n", rel );
    }
    (void)i; (void)count; (void)iids; (void)name; (void)inst; (void)level;
}

/* Phase B6: legacy frame_factory sibling class factories and XamlRoot /
 * GeneralTransform root helper slots migrated to winrt_object.h flat cores. */
static void test_WinrtCoreLegacyFactoryRootHelpers(void)
{
    static const GUID IID_IGridFactory_t =
        { 0xb16bf561, 0xfc6c, 0x57c6, { 0x8e, 0xbc, 0x0b, 0x06, 0xce, 0x45, 0x13, 0xaa } };
    static const GUID IID_IGridStatics_t =
        { 0xef9cf81d, 0xa431, 0x50f4, { 0xab, 0xf5, 0x30, 0x23, 0xfe, 0x44, 0x77, 0x04 } };
    static const GUID IID_IRowDefinitionStatics_t =
        { 0x7317c7c5, 0xfd6f, 0x58d9, { 0x9b, 0x53, 0x49, 0x78, 0xdb, 0xac, 0xde, 0x23 } };
    static const GUID IID_IColumnDefinitionStatics_t =
        { 0xaba4b755, 0xca63, 0x5ed7, { 0xae, 0x31, 0x45, 0xf9, 0xf9, 0x19, 0x20, 0xb0 } };
    static const GUID IID_ITextBlockStatics_WinUI_t =
        { 0x3187104b, 0x65c2, 0x5e53, { 0xb8, 0x89, 0xc8, 0x27, 0x2b, 0x13, 0x14, 0xcd } };
    static const GUID IID_IContentControlFactory_t =
        { 0x3dea958e, 0x5acd, 0x5f80, { 0x89, 0x38, 0x38, 0x63, 0x4f, 0x51, 0x49, 0x3a } };
    static const GUID IID_IFrameworkElementFactory_WinUI_t =
        { 0x894e2704, 0x14e7, 0x569a, { 0xb2, 0x1e, 0xaf, 0xc7, 0xdf, 0x71, 0x45, 0xa1 } };
    static const GUID IID_IWebView2Statics_t =
        { 0x7f3226d0, 0xf6d5, 0x5aa7, { 0xb1, 0x75, 0x64, 0x54, 0x51, 0xca, 0x3c, 0x85 } };
    static const GUID IID_IWebView2Factory_t =
        { 0xfb4ec2ce, 0x3074, 0x5c42, { 0xb6, 0x55, 0x64, 0xfa, 0x72, 0x45, 0xb1, 0xc6 } };
    static const GUID IID_IUserControlFactory_WinUI_t =
        { 0x61ac9074, 0xaab3, 0x50b8, { 0x8b, 0x18, 0xd4, 0xd2, 0x57, 0x3a, 0x52, 0x35 } };
    static const GUID IID_IUserControlStatics_WinUI_t =
        { 0x575e8fa1, 0x2e2d, 0x5857, { 0x9a, 0x93, 0x6b, 0x11, 0xe5, 0x43, 0x16, 0xba } };
    static const GUID IID_IFrameFactory_UWP_t =
        { 0x02ee93d4, 0x448e, 0x469e, { 0x97, 0x99, 0x0a, 0x8a, 0x1f, 0x70, 0xf1, 0x71 } };
    static const GUID IID_IXamlRoot_UWP_t =
        { 0x34b50756, 0x1696, 0x5b6d, { 0x8e, 0x9b, 0xc7, 0x14, 0x64, 0xcc, 0xad, 0x5a } };
    static const GUID IID_IXamlRoot_WinUI3_t =
        { 0x60cb215a, 0xad15, 0x520a, { 0x8b, 0x01, 0x44, 0x16, 0x82, 0x4f, 0x04, 0x41 } };
    static const GUID IID_IXamlRoot2_WinUI3_t =
        { 0xbdee0f42, 0x71cb, 0x50c5, { 0x82, 0x9b, 0x46, 0x14, 0xd9, 0x8c, 0x57, 0x94 } };
    static const GUID IID_IXamlRootNative_t =
        { 0xf88a52af, 0x87d6, 0x4f58, { 0x87, 0x58, 0x55, 0xed, 0x42, 0xbd, 0xcc, 0xf3 } };
    static const GUID IID_IWeakReferenceSource_t =
        { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID IID_IWeakReference_local_t =
        { 0x00000037, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID bogus_iid =
        { 0x9c4e21a7, 0x3b0f, 0x4f91, { 0xa8, 0x55, 0x0c, 0xe1, 0x76, 0x4d, 0x2b, 0x90 } };
    static const WCHAR rcn_frame[] = L"Windows.UI.Xaml.Controls.Frame";
    static const WCHAR rcn_root[] = L"Microsoft.UI.Xaml.XamlRoot";
    struct b6_weak_src_vtbl2
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetWeakReference)( void *, void ** );
    };
    struct b6_resolve_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *Resolve)( void *, REFIID, void ** );
    };
    struct b6_fac_case
    {
        long kind;
        const GUID *comp_iid;
        const GUID *statics_iid;
    };
    static const struct b6_fac_case cases[] =
    {
        { 0, &IID_IGridFactory_t, &IID_IGridStatics_t },
        { 1, &IID_IFrameFactory_UWP_t, &IID_IRowDefinitionStatics_t },
        { 2, &IID_IFrameFactory_UWP_t, &IID_IColumnDefinitionStatics_t },
        { 3, &IID_IContentControlFactory_t, &IID_IUserControlStatics_WinUI_t },
        { 4, &IID_IFrameworkElementFactory_WinUI_t, &IID_ITextBlockStatics_WinUI_t },
        { 6, &IID_IUserControlFactory_WinUI_t, &IID_IUserControlStatics_WinUI_t },
        { 7, &IID_IFrameFactory_UWP_t, &IID_IGridStatics_t },
    };
    static const GUID * const arms[] =
        { &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IActivationFactory };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_obj)( long ) = NULL;
    void *fac = NULL, *comp = NULL, *face = NULL, *statics = NULL, *root = NULL;
    void *root2, *native, *wsrc, *wref, *wrout = NULL, *ref = NULL, *res = NULL;
    void *gt = NULL;
    const struct test_winui_ev_vtbl *vt = NULL, *cvt = NULL, *svt = NULL, *fvt = NULL;
    const struct b6_weak_src_vtbl2 *wsvt = NULL;
    const struct b6_resolve_vtbl *wrvt = NULL;
    ULONG added, released, rel;
    unsigned int i, k;
    boolean tracked_seen = FALSE;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_obj = (void *)GetProcAddress( hmod, "uwp_test_legacy_ext_object" );
    ok( !!p_obj, "uwp_test_legacy_ext_object not exported\n" );
    if (!p_obj) return;

    /* ---- legacy frame_factory sibling factories (grid/row/col/content/
         element/user_control/coll) ---- */
    for (i = 0; i < ARRAY_SIZE(cases); i++)
    {
        fac = p_obj( cases[i].kind );
        ok( fac != NULL, "legacy factory kind %ld ptr %p.\n", cases[i].kind, fac );
        if (!fac) continue;
        vt = *(const struct test_winui_ev_vtbl * const *)fac;
        for (k = 0; k < ARRAY_SIZE(arms); k++)
        {
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( fac, arms[k], &face );
            ok( hr == S_OK && face == fac,
                "legacy fac %ld arm %u hr %#lx face %p.\n",
                cases[i].kind, k, hr, face );
            if (SUCCEEDED( hr )) vt->Release( face );
        }
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( fac, cases[i].statics_iid, &face );
        ok( hr == S_OK && face == fac,
            "legacy fac %ld statics alias hr %#lx face %p.\n", cases[i].kind, hr, face );
        if (SUCCEEDED( hr )) vt->Release( face );
        comp = NULL;
        hr = vt->QueryInterface( fac, cases[i].comp_iid, &comp );
        ok( hr == S_OK && comp != NULL && comp != (void *)0xdeadbeef && comp != fac,
            "legacy fac %ld composable hr %#lx comp %p.\n", cases[i].kind, hr, comp );
        if (SUCCEEDED( hr ) && comp)
        {
            cvt = *(const struct test_winui_ev_vtbl * const *)comp;
            test_winui_ev_check_qi( cvt, comp, &IID_IUnknown, fac, "legacy comp IUnknown" );
            test_winui_ev_check_qi( cvt, comp, cases[i].comp_iid, comp, "legacy comp own iid" );
            cvt->Release( comp );
        }
        test_winui_ev_check_no_iid( vt, fac, &bogus_iid, "legacy fac bogus" );
        test_winui_ev_check_no_iid( vt, fac, &IID_IReferenceTrackerTarget_t, "legacy fac tracker target" );
        test_winui_ev_check_no_iid( vt, fac, &IID_IWeakReferenceSource_t, "legacy fac weak src" );
        test_winui_ev_check_no_iid( vt, fac, &IID_IMarshal, "legacy fac marshal" );
        test_b2a_check_null_out( vt, fac, "legacy fac" );
        test_b2a_check_empty_iids( vt, fac, "legacy fac" );
        test_b2a_check_rcn( vt, fac, rcn_frame, "legacy fac" );
        test_b2a_check_tl( vt, fac, "legacy fac" );
        added = vt->AddRef( fac );
        released = vt->Release( fac );
        ok( added == 2 && released == 1, "legacy fac %ld fixed refs %lu/%lu.\n",
            cases[i].kind, added, released );
        added = vt->AddRef( fac );
        released = vt->Release( fac );
        ok( added == 2 && released == 1, "legacy fac %ld repeated fixed refs %lu/%lu.\n",
            cases[i].kind, added, released );
        if (cases[i].kind == 0)
        {
            face = NULL;
            hr = vt->QueryInterface( fac, &IID_IReferenceTracker_wine, &face );
            ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef &&
                face != fac, "legacy fac tracker arm hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
            {
                fvt = *(const struct test_winui_ev_vtbl * const *)face;
                fvt->Release( face );
            }
        }
    }

    /* ---- WebView2 factory: statics slot is distinct from the act slot ---- */
    fac = p_obj( 5 );
    ok( fac != NULL, "webview2 factory ptr %p.\n", fac );
    if (fac)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)fac;
        test_winui_ev_check_qi( vt, fac, &IID_IUnknown, fac, "webview2 fac IUnknown" );
        test_winui_ev_check_qi( vt, fac, &IID_IInspectable, fac, "webview2 fac IInspectable" );
        test_winui_ev_check_qi( vt, fac, &IID_IAgileObject, fac, "webview2 fac IAgileObject" );
        test_winui_ev_check_qi( vt, fac, &IID_IActivationFactory, fac, "webview2 fac activation" );
        comp = NULL;
        hr = vt->QueryInterface( fac, &IID_IWebView2Factory_t, &comp );
        ok( hr == S_OK && comp != NULL && comp != fac, "webview2 comp hr %#lx comp %p.\n", hr, comp );
        statics = NULL;
        hr = vt->QueryInterface( fac, &IID_IWebView2Statics_t, &statics );
        ok( hr == S_OK && statics != NULL && statics != fac && statics != comp,
            "webview2 statics hr %#lx statics %p fac %p comp %p.\n", hr, statics, fac, comp );
        if (statics)
        {
            svt = *(const struct test_winui_ev_vtbl * const *)statics;
            test_winui_ev_check_qi( svt, statics, &IID_IUnknown, fac, "webview2 statics IUnknown" );
            test_winui_ev_check_qi( svt, statics, &IID_IWebView2Statics_t, statics,
                                    "webview2 statics own iid" );
            svt->Release( statics );
        }
        if (comp)
        {
            cvt = *(const struct test_winui_ev_vtbl * const *)comp;
            test_winui_ev_check_qi( cvt, comp, &IID_IUnknown, fac, "webview2 comp IUnknown" );
            test_winui_ev_check_qi( cvt, comp, &IID_IWebView2Factory_t, comp, "webview2 comp own iid" );
            cvt->Release( comp );
        }
        test_winui_ev_check_no_iid( vt, fac, &IID_IReferenceTrackerTarget_t, "webview2 tracker target" );
        test_winui_ev_check_no_iid( vt, fac, &IID_IWeakReferenceSource_t, "webview2 weak src" );
        test_winui_ev_check_no_iid( vt, fac, &IID_IMarshal, "webview2 marshal" );
        test_b2a_check_empty_iids( vt, fac, "webview2 fac" );
        test_b2a_check_rcn( vt, fac, rcn_frame, "webview2 fac" );
        added = vt->AddRef( fac );
        released = vt->Release( fac );
        ok( added == 2 && released == 1, "webview2 fixed refs %lu/%lu.\n", added, released );
    }

    /* ---- XamlRoot flat slot family ---- */
    root = p_obj( 8 );
    root2 = p_obj( 9 );
    native = p_obj( 10 );
    wsrc = p_obj( 11 );
    wref = p_obj( 12 );
    ok( root && root2 && native && wsrc && wref &&
        root != root2 && root != native && root != wsrc && root != wref,
        "root slots %p/%p/%p/%p/%p.\n", root, root2, native, wsrc, wref );
    if (!root) return;
    vt = *(const struct test_winui_ev_vtbl * const *)root;
    test_winui_ev_check_qi( vt, root, &IID_IUnknown, root, "root IUnknown" );
    test_winui_ev_check_qi( vt, root, &IID_IInspectable, root, "root IInspectable" );
    test_winui_ev_check_qi( vt, root, &IID_IAgileObject, root, "root IAgileObject" );
    test_winui_ev_check_qi( vt, root, &IID_IXamlRoot_UWP_t, root, "root UWP iid" );
    test_winui_ev_check_qi( vt, root, &IID_IXamlRoot_WinUI3_t, root, "root WinUI3 iid" );
    test_winui_ev_check_no_iid( vt, root, &bogus_iid, "root bogus" );
    test_winui_ev_check_no_iid( vt, root, &IID_IReferenceTrackerTarget_t, "root tracker target" );
    test_winui_ev_check_no_iid( vt, root, &IID_IMarshal, "root marshal" );
    test_b2a_check_null_out( vt, root, "root" );
    test_b2a_check_empty_iids( vt, root, "root" );
    test_b2a_check_rcn( vt, root, rcn_root, "root" );
    test_b2a_check_tl( vt, root, "root" );
    face = NULL;
    hr = vt->QueryInterface( root, &IID_IXamlRoot2_WinUI3_t, &face );
    ok( hr == S_OK && face == root2, "root2 QI hr %#lx face %p root2 %p.\n", hr, face, root2 );
    if (face) vt->Release( face );
    face = NULL;
    hr = vt->QueryInterface( root, &IID_IXamlRootNative_t, &face );
    ok( hr == S_OK && face == native, "root native QI hr %#lx face %p native %p.\n", hr, face, native );
    if (face) vt->Release( face );
    face = NULL;
    hr = vt->QueryInterface( root, &IID_IWeakReferenceSource_t, &face );
    ok( hr == S_OK && face == wsrc, "root weak src QI hr %#lx face %p wsrc %p.\n", hr, face, wsrc );
    if (SUCCEEDED( hr ) && face)
    {
        wsvt = *(const struct b6_weak_src_vtbl2 * const *)wsrc;
        face = NULL;
        hr = wsvt->QueryInterface( wsrc, &IID_IUnknown, &face );
        ok( hr == S_OK && face == root, "root ws IUnknown hr %#lx face %p.\n", hr, face );
        if (face) vt->Release( face );
        face = NULL;
        hr = wsvt->QueryInterface( wsrc, &IID_IWeakReferenceSource_t, &face );
        ok( hr == S_OK && face == wsrc, "root ws own iid hr %#lx face %p.\n", hr, face );
        if (face) wsvt->Release( face );
        wrout = NULL;
        hr = wsvt->GetWeakReference( wsrc, &wrout );
        ok( hr == S_OK && wrout == wref, "root GetWeakReference hr %#lx wr %p wref %p.\n",
            hr, wrout, wref );
        if (wrout)
        {
            wrvt = *(const struct b6_resolve_vtbl * const *)wrout;
            wrvt->QueryInterface( wrout, &IID_IUnknown, &face );
            ok( face == wrout, "root wref IUnknown face %p wr %p.\n", face, wrout );
            wrvt->QueryInterface( wrout, &IID_IAgileObject, &face );
            ok( face == wrout, "root wref IAgileObject face %p wr %p.\n", face, wrout );
            wrvt->QueryInterface( wrout, &IID_IWeakReference_local_t, &face );
            ok( face == wrout, "root wref own iid face %p wr %p.\n", face, wrout );
            test_winui_ev_check_no_iid( (const struct test_winui_ev_vtbl *)wrvt, wrout,
                                        &IID_IInspectable, "root wref IInspectable" );
            test_winui_ev_check_no_iid( (const struct test_winui_ev_vtbl *)wrvt, wrout,
                                        &bogus_iid, "root wref bogus" );
            res = NULL;
            hr = wrvt->Resolve( wrout, &IID_IXamlRoot_UWP_t, &res );
            ok( hr == S_OK && res == root, "root wref Resolve hr %#lx res %p root %p.\n", hr, res, root );
            if (res) vt->Release( res );
        }
    }
    added = vt->AddRef( root );
    released = vt->Release( root );
    ok( added == 2 && released == 1, "root fixed refs %lu/%lu.\n", added, released );
    added = vt->AddRef( root );
    released = vt->Release( root );
    ok( added == 2 && released == 1, "root repeated fixed refs %lu/%lu.\n", added, released );
    (void)tracked_seen; (void)ref;

    /* ---- GeneralTransform helper slot (catch-all preserved) ---- */
    gt = p_obj( 13 );
    ok( gt != NULL, "general transform obj %p.\n", gt );
    if (gt)
    {
        vt = *(const struct test_winui_ev_vtbl * const *)gt;
        test_winui_ev_check_qi( vt, gt, &IID_IUnknown, gt, "gt IUnknown" );
        test_winui_ev_check_qi( vt, gt, &IID_IInspectable, gt, "gt IInspectable" );
        test_winui_ev_check_qi( vt, gt, &IID_IAgileObject, gt, "gt IAgileObject" );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( gt, &bogus_iid, &face );
        ok( hr == S_OK && face == gt, "gt catch-all hr %#lx face %p gt %p.\n", hr, face, gt );
        if (face == gt) vt->Release( face );
        face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( gt, &IID_IReferenceTracker_wine, &face );
        ok( hr == S_OK && face == gt, "gt tracker catch-all hr %#lx face %p gt %p.\n", hr, face, gt );
        if (face == gt) vt->Release( face );
        test_winui_ev_check_no_iid( vt, gt, &IID_IMarshal, "gt marshal" );
        test_b2a_check_null_out( vt, gt, "gt" );
        test_b2a_check_empty_iids( vt, gt, "gt" );
        test_b2a_check_rcn( vt, gt, rcn_root, "gt" );
        test_b2a_check_tl( vt, gt, "gt" );
        added = vt->AddRef( gt );
        released = vt->Release( gt );
        ok( added == 2 && released == 1, "gt fixed refs %lu/%lu.\n", added, released );
        added = vt->AddRef( gt );
        released = vt->Release( gt );
        ok( added == 2 && released == 1, "gt repeated fixed refs %lu/%lu.\n", added, released );
    }
    (void)rel; (void)res; (void)face;
}

/* Phase C1/C2 parity freeze for the element core: fixed pre-map arm descriptor,
 * QI map guards/alt/partials, fake tracker manager and dispatch counters.  The
 * element struct/layout and its custom QI/release paths stay untouched. */
struct test_c1_face_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
    HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
    HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
};
struct test_c1_rt_vtbl
{
    void *qi, *addref, *release, *connect, *disconnect, *find;
    HRESULT (WINAPI *GetReferenceTrackerManager)( void *, void ** );
};
struct test_c1_rtm_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
    ULONG (WINAPI *AddRef)( void * );
    ULONG (WINAPI *Release)( void * );
    HRESULT (WINAPI *ReferenceTrackingStarted)( void * );
    HRESULT (WINAPI *FindTrackerTargetsCompleted)( void *, BOOL );
    HRESULT (WINAPI *ReferenceTrackingCompleted)( void * );
    HRESULT (WINAPI *SetReferenceTrackerHost)( void *, void * );
};

static void *test_c1_create( HRESULT (WINAPI *create)( const WCHAR *, void ** ),
                             const WCHAR *cls, const char *what )
{
    void *inst = (void *)0xdeadbeef;
    HRESULT hr = create( cls, &inst );

    ok( hr == S_OK && inst != NULL && inst != (void *)0xdeadbeef &&
        (ULONG_PTR)inst >= 0x10000, "%s: create hr %#lx inst %p.\n", what, hr, inst );
    if (hr != S_OK || !inst || inst == (void *)0xdeadbeef || (ULONG_PTR)inst < 0x10000)
        return NULL;
    return inst;
}

static void test_c1_release_face( void *face )
{
    const struct test_c1_face_vtbl *fvt;

    if (!face || face == (void *)0xdeadbeef) return;
    fvt = *(const struct test_c1_face_vtbl * const *)face;
    fvt->Release( face );
}

static void test_c1_qi_counter( const struct test_c1_face_vtbl *vt, void *inst,
                                void (WINAPI *baseline)( UINT64 * ), const GUID *iid,
                                HRESULT expect, UINT64 calls, UINT64 inline_hits,
                                UINT64 generic_hits, UINT64 misses, const char *what )
{
    UINT64 before[11], after[11];
    void *face = (void *)0xdeadbeef;
    HRESULT hr;

    baseline( before );
    hr = vt->QueryInterface( inst, iid, &face );
    baseline( after );

    ok( hr == expect, "%s: QI hr %#lx (expected %#lx).\n", what, hr, expect );
    if (SUCCEEDED(expect))
    {
        ok( face != NULL && face != (void *)0xdeadbeef, "%s: QI face %p.\n", what, face );
        if (face && face != (void *)0xdeadbeef) test_c1_release_face( face );
    }
    else
        ok( face == NULL, "%s: QI decline out %p.\n", what, face );
    ok( after[7] == before[7] + calls && after[8] == before[8] + inline_hits &&
        after[9] == before[9] + generic_hits && after[10] == before[10] + misses,
        "%s: counters calls %llu inline %llu generic %llu misses %llu.\n", what,
        (unsigned long long)(after[7] - before[7]),
        (unsigned long long)(after[8] - before[8]),
        (unsigned long long)(after[9] - before[9]),
        (unsigned long long)(after[10] - before[10]) );
}

static void test_c1_getiids_parity( HRESULT (WINAPI *create)( const WCHAR *, void ** ),
                                    const WCHAR *cls, const char *what )
{
    const struct test_c1_face_vtbl *vt;
    void *inst = test_c1_create( create, cls, what );
    ULONG count = 0xdeadbeef, filled = 0, j, k;
    IID *iids = (IID *)0xdeadbeef;
    HRESULT hr;
    BOOL dup;

    if (!inst) return;
    vt = *(const struct test_c1_face_vtbl * const *)inst;
    hr = vt->GetIids( inst, &count, &iids );
    ok( hr == S_OK && count > 0 && count < 1024 && iids != NULL &&
        iids != (IID *)0xdeadbeef, "%s: GetIids hr %#lx count %lu iids %p.\n",
        what, hr, (unsigned long)count, (void *)iids );
    if (hr != S_OK || !iids || iids == (IID *)0xdeadbeef || !count)
    {
        vt->Release( inst );
        return;
    }

    dup = FALSE;
    for (j = 0; j < count; j++)
    {
        BOOL seen = FALSE;
        for (k = 0; k < filled; k++)
            if (IsEqualGUID( &iids[k], &iids[j] )) { seen = TRUE; break; }
        if (seen) dup = TRUE;
        else iids[filled++] = iids[j];
    }
    ok( !dup && filled == count, "%s: GetIids dedupe filled %lu count %lu dup %d.\n",
        what, (unsigned long)filled, (unsigned long)count, dup );
    /* Restore original list? we overwrote later entries with compacted earlier
     * ones only after checking duplicates; still every original IID appears in
     * first `filled` slots because first occurrence stayed at its position. */
    for (j = 0; j < filled; j++)
    {
        void *face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( inst, &iids[j], &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
            "%s: listed IID %lu QI hr %#lx face %p.\n", what, (unsigned long)j,
            hr, face );
        if (SUCCEEDED(hr) && face && face != (void *)0xdeadbeef)
            test_c1_release_face( face );
    }
    CoTaskMemFree( iids );
    vt->Release( inst );
}

static void test_c1_getiids_has( void *inst, const GUID *iid, BOOL expect, const char *what )
{
    const struct test_c1_face_vtbl *vt = *(const struct test_c1_face_vtbl * const *)inst;
    ULONG count = 0, j;
    IID *iids = NULL;
    HRESULT hr = vt->GetIids( inst, &count, &iids );
    BOOL found = FALSE;

    ok( hr == S_OK && iids != NULL, "%s: GetIids hr %#lx iids %p.\n", what, hr, iids );
    if (hr == S_OK && iids)
    {
        for (j = 0; j < count; j++)
            if (IsEqualGUID( &iids[j], iid )) found = TRUE;
        CoTaskMemFree( iids );
    }
    ok( found == expect, "%s: GetIids listed %d (expected %d).\n", what, found, expect );
}

static void test_ElementQiMapParity(void)
{
    static const GUID IID_IDependencyObject_test =
        { 0x5c526665, 0xf60e, 0x4912, { 0xaf, 0x59, 0x5f, 0xe0, 0x68, 0x0f, 0x08, 0x9d } };
    static const GUID IID_IUIElement_test =
        { 0x676d0be9, 0xb65c, 0x41c6, { 0xba, 0x40, 0x58, 0xcf, 0x87, 0xf2, 0x01, 0xc1 } };
    static const GUID IID_IFrameworkElement_UWP_t =
        { 0xa391d09b, 0x4a99, 0x4b7c, { 0x9d, 0x8d, 0x6f, 0xa5, 0xd0, 0x1f, 0x6f, 0xbf } };
    static const GUID IID_IWeakReferenceSource_t =
        { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID IID_IDependencyObject_WinUI_t =
        { 0xe7beaee7, 0x160e, 0x50f7, { 0x87, 0x89, 0xd6, 0x34, 0x63, 0xf9, 0x79, 0xfa } };
    static const GUID IID_IUIElement_WinUI_t =
        { 0xc3c01020, 0x320c, 0x5cf6, { 0x9d, 0x24, 0xd3, 0x96, 0xbb, 0xfa, 0x4d, 0x8b } };
    static const GUID IID_IFrameworkElement_WinUI_t =
        { 0xfe08f13d, 0xdc6a, 0x5495, { 0xad, 0x44, 0xc2, 0xd8, 0xd2, 0x18, 0x63, 0xb0 } };
    static const GUID IID_IControl_WinUI_t =
        { 0x857d6e8a, 0xd45a, 0x5c69, { 0xa9, 0x9c, 0xbf, 0x6a, 0x5c, 0x54, 0xfb, 0x38 } };
    static const GUID IID_IUIElementProtected_WinUI3_t =
        { 0x8f69b9e9, 0x1f00, 0x5834, { 0x9b, 0xf1, 0xa9, 0x25, 0x7b, 0xed, 0x39, 0xf0 } };
    static const GUID IID_IFrameworkElement2_UWP_t =
        { 0xf19104be, 0x422a, 0x4904, { 0xa5, 0x2f, 0xee, 0x72, 0x01, 0x04, 0x29, 0xe5 } };
    static const GUID IID_UWP_ELEM_SELF_t =
        { 0x7a1b2c3d, 0x4e5f, 0x4678, { 0x9a, 0xbc, 0xde, 0xf0, 0x12, 0x34, 0x56, 0x79 } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID IID_IReferenceTrackerManager_local_t =
        { 0x3cf184b4, 0x7ccb, 0x4dda, { 0x84, 0x55, 0x7e, 0x6c, 0xe9, 0x9a, 0x32, 0x98 } };
    static const GUID IID_IThemeShadow_local_t =
        { 0x3eccad09, 0x7985, 0x5f39, { 0x8b, 0x62, 0x6c, 0x10, 0x69, 0x6d, 0xca, 0x6f } };
    static const GUID IID_IViewbox_local_t =
        { 0x510683e8, 0xd0fe, 0x5ef4, { 0x85, 0xbd, 0xe1, 0x13, 0x10, 0x76, 0xac, 0x22 } };
    static const GUID IID_IXamlRootNative_t =
        { 0xf88a52af, 0x87d6, 0x4f58, { 0x87, 0x58, 0x55, 0xed, 0x42, 0xbd, 0xcc, 0xf3 } };
    static const GUID IID_IDCompositionVisual_t =
        { 0x4d93059d, 0x097b, 0x4651, { 0x9a, 0x60, 0xf0, 0xf2, 0x51, 0x16, 0xe2, 0xf3 } };
    static const GUID IID_IStyle_UWP_t =
        { 0xc4a9f225, 0x9db7, 0x4a7d, { 0xb6, 0xd1, 0xf7, 0x4e, 0xdb, 0x92, 0x93, 0xc2 } };
    static const GUID IID_ITextBlock6_UWP_t =
        { 0x31816cd9, 0x0404, 0x410f, { 0x91, 0xec, 0x33, 0xb0, 0xa0, 0xbb, 0x92, 0xb2 } };
    static const GUID p_ITextBlock6_t =
        { 0xce5eb4c8, 0x2f10, 0x4b88, { 0, 0, 0, 0, 0, 0, 0, 0 } };
    static const GUID p_IRichTextBlock6_t =
        { 0x394b0030, 0x9f4e, 0x41e6, { 0, 0, 0, 0, 0, 0, 0, 0 } };
    static const GUID p_ITextBlock6_anydata_t =
        { 0xce5eb4c8, 0x2f10, 0x4b88, { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88 } };
    static const GUID IID_INavigationView_UWP_t =
        { 0xf209ce15, 0x391a, 0x42ca, { 0x9f, 0xc6, 0xf7, 0x9d, 0xa6, 0x5a, 0xca, 0x32 } };
    static const GUID IID_IContentControl_check =
        { 0xa26dd1dc, 0xcd44, 0x435c, { 0xbe, 0x94, 0x01, 0xd6, 0x24, 0x1c, 0x23, 0x1c } };
    static const GUID IID_IUIElement2_UWP_t =
        { 0x676d0bf9, 0xb66c, 0x41d6, { 0xba, 0x50, 0x58, 0xcf, 0x87, 0xf2, 0x01, 0xd1 } };
    static const GUID IID_IFlyoutBase5_UWP_t =
        { 0xad3ec0c7, 0x12bb, 0x5a73, { 0xb7, 0x8e, 0x10, 0x51, 0x92, 0xca, 0x73, 0xd6 } };
    static const GUID IID_IAutoSuggestBox2_Real_UWP_t =
        { 0xaa87ddde, 0xe679, 0x45b2, { 0xa7, 0xc9, 0x9a, 0xed, 0xc3, 0x9d, 0xb8, 0x86 } };
    static const GUID IID_ITextBlock_test =
        { 0xae2d9271, 0x3b4a, 0x45fc, { 0x84, 0x68, 0xf7, 0x94, 0x95, 0x48, 0xf4, 0xd5 } };
    static const GUID g_iframe3_uwp = { 0x648a2b4d, 0x53ca, 0x4b5a, { 0xaa, 0x8e, 0x3c, 0xc7, 0x44, 0x0f, 0x4a, 0x67 } };
    static const GUID IID_IItemContainerMapping_t = { 0x53c9f23a, 0xf25d, 0x446a, { 0x99, 0xb8, 0xc7, 0xae, 0xb8, 0x39, 0x05, 0x0f } };
    static const GUID g_imp_uwp = { 0x3b4ca526, 0x2e25, 0x4598, { 0xbc, 0x71, 0xd4, 0x91, 0xf8, 0xe8, 0xde, 0x39 } };
    static const GUID IID_IToggleSwitch_t = { 0x331d8f00, 0xc5f9, 0x46a5, { 0xb6, 0xc8, 0xed, 0xe5, 0x39, 0x30, 0x45, 0x67 } };
    static const GUID g_imfi_uwp = { 0x160775cf, 0xb598, 0x44af, { 0xa4, 0x88, 0xc3, 0xce, 0x2a, 0xf6, 0xd3, 0xf0 } };
    static const GUID g_imfsi_uwp = { 0xe5386550, 0xfe2c, 0x43e2, { 0xa7, 0x3f, 0x62, 0x16, 0x8f, 0x61, 0x99, 0x73 } };
    static const GUID IID_ITabView_t = { 0x6aa787ab, 0x5a30, 0x5ea2, { 0xbe, 0x5b, 0xae, 0xd8, 0x68, 0x38, 0x17, 0x56 } };
    static const GUID g_idatatemplate = { 0x9910aec7, 0x8ab5, 0x4118, { 0x9b, 0xc6, 0x09, 0xf4, 0x5a, 0x35, 0x07, 0x3d } };
    static const GUID IID_IFrameworkElement6_t = { 0x792a5d91, 0x62a1, 0x40bf, { 0xa0, 0xce, 0xf9, 0xc1, 0x31, 0xfc, 0xb7, 0xa7 } };
    static const GUID IID_IEasingFunctionBase_UWP_t = { 0xc108383f, 0x2c02, 0x4151, { 0x8e, 0xcd, 0x68, 0xdd, 0xaa, 0x3f, 0x0d, 0x9b } };
    static const GUID g_iimage2 = { 0xf445119e, 0x881f, 0x48bb, { 0x87, 0x3a, 0x64, 0x41, 0x7c, 0xa4, 0xf0, 0x02 } };
    static const GUID IID_IScrollAnchorProvider_UWP_t = { 0x6ae99a0f, 0x478c, 0x5440, { 0xb2, 0xc6, 0xea, 0xd4, 0x37, 0x8e, 0xf8, 0xe4 } };
    static const GUID IID_ITwoPaneView_WinUI_t = { 0x85edc585, 0x1481, 0x5477, { 0xbb, 0x12, 0x2a, 0x18, 0xa3, 0x2b, 0x83, 0x4e } };
    static const GUID IID_IAnimatedIcon_WinUI_t = { 0xf705dfda, 0x8196, 0x56d0, { 0x8d, 0xcf, 0x2b, 0x66, 0xc2, 0xae, 0xd7, 0x91 } };
    static const GUID IID_IAnimatedVisualSource_WinUI_t = { 0x1a3b53a7, 0xa8fe, 0x59a1, { 0xb5, 0x44, 0x43, 0xa4, 0xd9, 0xc8, 0x1e, 0xf2 } };
    static const GUID IID_INavigationViewItem_WinUI2_t = { 0x143324cb, 0xbb4c, 0x5261, { 0xad, 0x98, 0xa3, 0x1b, 0x4b, 0x57, 0xa0, 0xcc } };
    static const GUID IID_IToggleMenuFlyoutItem_t =
        { 0x49841edd, 0x88e9, 0x4663, { 0xa7, 0x01, 0xcd, 0x4f, 0xd2, 0x5e, 0x39, 0x8f } };
    static const GUID bogus_iid =
        { 0x7c3e1a55, 0x9b2d, 0x4f08, { 0xa6, 0x1f, 0x43, 0xce, 0x70, 0x22, 0xdf, 0x19 } };
    static const WCHAR *const getiids_classes[] =
    {
        L"Windows.UI.Xaml.DependencyObject",
        L"Windows.UI.Xaml.FrameworkElement",
        L"Windows.UI.Xaml.Controls.ContentControl",
        L"Windows.UI.Xaml.Controls.Button",
        L"Windows.UI.Xaml.Controls.Grid",
        L"Windows.UI.Xaml.Controls.TextBlock",
        L"Windows.UI.Xaml.Controls.RichTextBlock",
        L"Windows.UI.Xaml.Controls.NavigationView",
        L"Microsoft.UI.Xaml.Controls.NavigationView",
        L"Microsoft.UI.Xaml.Controls.TabView",
        L"Windows.UI.Xaml.Media.ThemeShadow",
        L"Microsoft.UI.Xaml.Controls.Viewbox",
        L"Windows.UI.Xaml.Media.Animation.Storyboard",
        L"Windows.UI.Xaml.Controls.ScrollViewer",
    };
    static const struct test_c1_guard_case
    {
        const WCHAR *cls;
        const GUID *iid;
        BOOL served;
        const char *what;
    } guards[] =
    {
        { L"Windows.UI.Xaml.Controls.Frame", &g_iframe3_uwp, TRUE, "Frame IFrame3 served" },
        { L"Windows.UI.Xaml.Controls.Frame", &IID_IItemContainerMapping_t, FALSE, "Frame not-frame declined" },
        { L"Windows.UI.Xaml.Controls.Button", &g_iframe3_uwp, FALSE, "Button IFrame3 declined" },
        { L"Windows.UI.Xaml.Controls.Button", &IID_IItemContainerMapping_t, TRUE, "Button not-frame served" },
        { L"Windows.UI.Xaml.Controls.MediaPlayerElement", &g_imp_uwp, TRUE, "MPE guard served" },
        { L"Windows.UI.Xaml.Controls.Button", &g_imp_uwp, FALSE, "Button MPE declined" },
        { L"Windows.UI.Xaml.Controls.ToggleSwitch", &IID_IToggleSwitch_t, TRUE, "ToggleSwitch guard served" },
        { L"Windows.UI.Xaml.Controls.Button", &IID_IToggleSwitch_t, FALSE, "Button ToggleSwitch declined" },
        { L"Windows.UI.Xaml.Controls.MenuFlyoutItem", &g_imfi_uwp, TRUE, "MFI guard served" },
        { L"Windows.UI.Xaml.Controls.Button", &g_imfi_uwp, FALSE, "Button MFI declined" },
        { L"Windows.UI.Xaml.Controls.MenuFlyoutSubItem", &g_imfsi_uwp, TRUE, "MFSI guard served" },
        { L"Windows.UI.Xaml.Controls.Button", &g_imfsi_uwp, FALSE, "Button MFSI declined" },
        { L"Microsoft.UI.Xaml.Controls.TabView", &IID_ITabView_t, TRUE, "TabView guard served" },
        { L"Windows.UI.Xaml.Controls.Button", &IID_ITabView_t, FALSE, "Button TabView declined" },
        { L"Windows.UI.Xaml.DataTemplate", &g_idatatemplate, TRUE, "DataTemplate served" },
        { L"Windows.UI.Xaml.DataTemplateSelector", &g_idatatemplate, FALSE, "TemplateSelector declined" },
        { L"Windows.UI.Xaml.Media.LoadedImageSurface", &IID_IFrameworkElement6_t, FALSE, "LoadedImageSurface guard declined" },
        { L"Windows.UI.Xaml.Controls.Button", &IID_IFrameworkElement6_t, TRUE, "Button IFE6 served" },
        { L"Windows.UI.Xaml.Media.Animation.QuadraticEase", &IID_IEasingFunctionBase_UWP_t, TRUE, "Ease guard served" },
        { L"Windows.UI.Xaml.Controls.Button", &IID_IEasingFunctionBase_UWP_t, FALSE, "Button Ease declined" },
        { L"Windows.UI.Xaml.Controls.Image", &g_iimage2, TRUE, "Image guard served" },
        { L"Windows.UI.Xaml.Controls.Button", &g_iimage2, FALSE, "Button Image2 declined" },
        { L"Windows.UI.Xaml.Controls.ScrollViewer", &IID_IScrollAnchorProvider_UWP_t, TRUE, "ScrollViewer guard served" },
        { L"Windows.UI.Xaml.Controls.Button", &IID_IScrollAnchorProvider_UWP_t, FALSE, "Button ScrollAnchor declined" },
        { L"Microsoft.UI.Xaml.Controls.TwoPaneView", &IID_ITwoPaneView_WinUI_t, TRUE, "TwoPane guard served" },
        { L"Windows.UI.Xaml.Controls.Button", &IID_ITwoPaneView_WinUI_t, FALSE, "Button TwoPane declined" },
        { L"Microsoft.UI.Xaml.Controls.AnimatedIcon", &IID_IAnimatedIcon_WinUI_t, TRUE, "AnimatedIcon guard served" },
        { L"Windows.UI.Xaml.Controls.Button", &IID_IAnimatedIcon_WinUI_t, FALSE, "Button AnimatedIcon declined" },
        { L"Microsoft.UI.Xaml.Controls.AnimatedVisuals.AnimatedVisualSource", &IID_IAnimatedVisualSource_WinUI_t, TRUE, "AnimatedVisualSource served" },
        { L"Windows.UI.Xaml.Controls.Button", &IID_IAnimatedVisualSource_WinUI_t, FALSE, "Button AnimVisualSource declined" },
        { L"Microsoft.UI.Xaml.Controls.NavigationViewItem", &IID_INavigationViewItem_WinUI2_t, TRUE, "NavViewItem WinUI2 served" },
        { L"Windows.UI.Xaml.Controls.Button", &IID_INavigationViewItem_WinUI2_t, FALSE, "Button NavViewItem declined" },
        { L"Windows.UI.Xaml.Controls.ToggleMenuFlyoutItem", &IID_IToggleMenuFlyoutItem_t, TRUE, "ToggleMFI guard served" },
        { L"Windows.UI.Xaml.Controls.Button", &IID_IToggleMenuFlyoutItem_t, FALSE, "Button ToggleMFI declined" },
    };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    HRESULT (WINAPI *create)( const WCHAR *, void ** ) = NULL;
    void (WINAPI *baseline)( UINT64 * ) = NULL;
    unsigned int i;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    create = (void *)GetProcAddress( hmod, "uwp_element_create_typed" );
    baseline = (void *)GetProcAddress( hmod, "uwp_test_xaml_baseline" );
    ok( !!create, "uwp_element_create_typed not exported\n" );
    ok( !!baseline, "uwp_test_xaml_baseline not exported\n" );
    if (!create || !baseline) return;

    /* GetIids list matches QI for every sample class; dedupe holds. */
    for (i = 0; i < ARRAY_SIZE(getiids_classes); i++)
        test_c1_getiids_parity( create, getiids_classes[i], "getiids sample" );

    /* Guarded map entries: served/declined per class. */
    for (i = 0; i < ARRAY_SIZE(guards); i++)
    {
        void *inst = test_c1_create( create, guards[i].cls, guards[i].what );
        void *face = (void *)0xdeadbeef;
        const struct test_c1_face_vtbl *vt;

        if (!inst) continue;
        vt = *(const struct test_c1_face_vtbl * const *)inst;
        hr = vt->QueryInterface( inst, guards[i].iid, &face );
        ok( hr == (guards[i].served ? S_OK : E_NOINTERFACE) &&
            (guards[i].served ? (face != NULL && face != (void *)0xdeadbeef) : face == NULL),
            "%s: hr %#lx face %p.\n", guards[i].what, hr, face );
        if (SUCCEEDED(hr) && face && face != (void *)0xdeadbeef) vt->Release( inst );
        vt->Release( inst );
    }

    /* Partial GUID match (Data1-3 only) and its face alias. */
    {
        static const WCHAR text_cls[] = L"Windows.UI.Xaml.Controls.TextBlock";
        static const WCHAR rich_cls[] = L"Windows.UI.Xaml.Controls.RichTextBlock";
        void *tb = test_c1_create( create, text_cls, "partial TextBlock" );
        void *rtb = test_c1_create( create, rich_cls, "partial RichTextBlock" );
        const struct test_c1_face_vtbl *vt;
        void *p1 = (void *)0xdeadbeef, *full = (void *)0xdeadbeef, *any = (void *)0xdeadbeef;
        void *r1 = (void *)0xdeadbeef;

        if (tb)
        {
            vt = *(const struct test_c1_face_vtbl * const *)tb;
            hr = vt->QueryInterface( tb, &p_ITextBlock6_t, &p1 );
            ok( hr == S_OK && p1 != NULL && p1 != (void *)0xdeadbeef,
                "p_ITextBlock6 partial QI hr %#lx face %p.\n", hr, p1 );
            hr = vt->QueryInterface( tb, &IID_ITextBlock6_UWP_t, &full );
            ok( hr == S_OK && full != NULL && p1 == full,
                "p_ITextBlock6 alias hr %#lx p %p full %p.\n", hr, p1, full );
            hr = vt->QueryInterface( tb, &p_ITextBlock6_anydata_t, &any );
            ok( hr == S_OK && any == full,
                "p_ITextBlock6 Data4-independent hr %#lx face %p.\n", hr, any );
            if (p1 != NULL && p1 != (void *)0xdeadbeef) vt->Release( tb );
            if (full != NULL && full != (void *)0xdeadbeef) vt->Release( tb );
            if (any != NULL && any != (void *)0xdeadbeef) vt->Release( tb );
            test_c1_getiids_has( tb, &p_ITextBlock6_t, TRUE, "TextBlock GetIids partial" );
            vt->Release( tb );
        }
        if (rtb)
        {
            vt = *(const struct test_c1_face_vtbl * const *)rtb;
            hr = vt->QueryInterface( rtb, &p_IRichTextBlock6_t, &r1 );
            ok( hr == S_OK && r1 != NULL && r1 != (void *)0xdeadbeef,
                "p_IRichTextBlock6 partial QI hr %#lx face %p.\n", hr, r1 );
            if (r1) vt->Release( rtb );
            test_c1_getiids_has( rtb, &p_IRichTextBlock6_t, TRUE, "RichTextBlock GetIids partial" );
            vt->Release( rtb );
        }
    }

    /* Alt guards select the documented face offsets. */
    {
        void *nv = test_c1_create( create, L"Windows.UI.Xaml.Controls.NavigationView", "navview UWP" );
        if (nv)
        {
            const struct test_c1_face_vtbl *vt = *(const struct test_c1_face_vtbl * const *)nv;
            void *alt = (void *)0xdeadbeef, *cc = (void *)0xdeadbeef;
            hr = vt->QueryInterface( nv, &IID_INavigationView_UWP_t, &alt );
            ok( hr == S_OK && alt != NULL, "navview UWP alt QI hr %#lx face %p.\n", hr, alt );
            hr = vt->QueryInterface( nv, &IID_IContentControl_check, &cc );
            ok( hr == S_OK && alt == cc, "navview UWP alt==contentcontrol %p %p.\n", alt, cc );
            if (alt && alt != (void *)0xdeadbeef) vt->Release( nv );
            if (cc && cc != (void *)0xdeadbeef) vt->Release( nv );
            vt->Release( nv );
        }
        nv = test_c1_create( create, L"Microsoft.UI.Xaml.Controls.NavigationView", "navview WinUI" );
        if (nv)
        {
            const struct test_c1_face_vtbl *vt = *(const struct test_c1_face_vtbl * const *)nv;
            void *alt = (void *)0xdeadbeef, *st = (void *)0xdeadbeef;
            hr = vt->QueryInterface( nv, &IID_INavigationView_UWP_t, &alt );
            ok( hr == S_OK && alt != NULL, "navview WinUI alt QI hr %#lx face %p.\n", hr, alt );
            hr = vt->QueryInterface( nv, &IID_IUIElement2_UWP_t, &st );
            ok( hr == S_OK && alt == st, "navview WinUI alt==style %p %p.\n", alt, st );
            if (alt && alt != (void *)0xdeadbeef) vt->Release( nv );
            if (st && st != (void *)0xdeadbeef) vt->Release( nv );
            vt->Release( nv );
        }
        nv = test_c1_create( create, L"Windows.UI.Xaml.Controls.Button", "button flyout alt" );
        if (nv)
        {
            const struct test_c1_face_vtbl *vt = *(const struct test_c1_face_vtbl * const *)nv;
            void *fb = (void *)0xdeadbeef, *st = (void *)0xdeadbeef;
            hr = vt->QueryInterface( nv, &IID_IFlyoutBase5_UWP_t, &fb );
            ok( hr == S_OK && fb != NULL, "non-flyout FlyoutBase5 alt QI hr %#lx face %p.\n", hr, fb );
            hr = vt->QueryInterface( nv, &IID_IUIElement2_UWP_t, &st );
            ok( hr == S_OK && fb == st, "non-flyout alt==style %p %p.\n", fb, st );
            if (fb && fb != (void *)0xdeadbeef) vt->Release( nv );
            if (st && st != (void *)0xdeadbeef) vt->Release( nv );
            vt->Release( nv );
        }
        nv = test_c1_create( create, L"Windows.UI.Xaml.Controls.Flyout", "flyout alt" );
        if (nv)
        {
            const struct test_c1_face_vtbl *vt = *(const struct test_c1_face_vtbl * const *)nv;
            void *fb = (void *)0xdeadbeef, *st = (void *)0xdeadbeef;
            hr = vt->QueryInterface( nv, &IID_IFlyoutBase5_UWP_t, &fb );
            ok( hr == S_OK && fb != NULL, "flyout FlyoutBase5 QI hr %#lx face %p.\n", hr, fb );
            hr = vt->QueryInterface( nv, &IID_IUIElement2_UWP_t, &st );
            ok( hr == S_OK && fb != NULL && fb != st, "flyout picks IFlyout5 %p != style %p.\n", fb, st );
            if (fb && fb != (void *)0xdeadbeef) vt->Release( nv );
            if (st && st != (void *)0xdeadbeef) vt->Release( nv );
            vt->Release( nv );
        }
        nv = test_c1_create( create, L"Windows.UI.Xaml.Controls.Button", "autosuggest alt" );
        if (nv)
        {
            const struct test_c1_face_vtbl *vt = *(const struct test_c1_face_vtbl * const *)nv;
            void *asb2 = (void *)0xdeadbeef, *tbface = (void *)0xdeadbeef;
            hr = vt->QueryInterface( nv, &IID_IAutoSuggestBox2_Real_UWP_t, &asb2 );
            ok( hr == S_OK && asb2 != NULL, "non-asb alt asb2 QI hr %#lx face %p.\n", hr, asb2 );
            hr = vt->QueryInterface( nv, &IID_ITextBlock_test, &tbface );
            ok( hr == S_OK && asb2 == tbface, "non-asb alt picks ITextBlock %p %p.\n", asb2, tbface );
            if (asb2 && asb2 != (void *)0xdeadbeef) vt->Release( nv );
            if (tbface && tbface != (void *)0xdeadbeef) vt->Release( nv );
            vt->Release( nv );
        }
    }

    /* Special arms: inline Viewbox, ThemeShadow Style, IXamlRootNative (no
     * element ref bump), IDispatch/IMarshal/weak/tracker, and counters. */
    {
        void *vb = test_c1_create( create, L"Microsoft.UI.Xaml.Controls.Viewbox", "viewbox special" );
        if (vb)
        {
            const struct test_c1_face_vtbl *vt = *(const struct test_c1_face_vtbl * const *)vb;
            test_c1_qi_counter( vt, vb, baseline, &IID_IViewbox_local_t, S_OK, 1, 1, 0, 0,
                                "IViewbox inline" );
            test_c1_getiids_has( vb, &IID_IViewbox_local_t, TRUE, "Viewbox GetIids viewbox" );
            vt->Release( vb );
        }
        vb = test_c1_create( create, L"Windows.UI.Xaml.Media.ThemeShadow", "themeshadow special" );
        if (vb)
        {
            const struct test_c1_face_vtbl *vt = *(const struct test_c1_face_vtbl * const *)vb;
            void *ts = (void *)0xdeadbeef, *st = (void *)0xdeadbeef;
            hr = vt->QueryInterface( vb, &IID_IThemeShadow_local_t, &ts );
            ok( hr == S_OK && ts != NULL, "ThemeShadow special QI hr %#lx face %p.\n", hr, ts );
            hr = vt->QueryInterface( vb, &IID_IStyle_UWP_t, &st );
            ok( hr == S_OK && ts == st, "ThemeShadow special==IStyle %p %p.\n", ts, st );
            if (ts && ts != (void *)0xdeadbeef) vt->Release( vb );
            if (st && st != (void *)0xdeadbeef) vt->Release( vb );
            test_c1_getiids_has( vb, &IID_IThemeShadow_local_t, TRUE, "ThemeShadow GetIids" );
            vt->Release( vb );
        }
    }

    {
        void *cc = test_c1_create( create, L"Windows.UI.Xaml.Controls.ContentControl", "counter cc" );
        if (cc)
        {
            const struct test_c1_face_vtbl *vt = *(const struct test_c1_face_vtbl * const *)cc;
            void *canon = (void *)0xdeadbeef, *canon2 = (void *)0xdeadbeef;
            void *face = (void *)0xdeadbeef;
            UINT64 before[11], after[11];

            test_c1_qi_counter( vt, cc, baseline, &IID_IUnknown, S_OK, 1, 1, 0, 0, "IUnknown inline" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IInspectable, S_OK, 1, 1, 0, 0, "IInspectable inline" );
            test_c1_qi_counter( vt, cc, baseline, &IID_UWP_ELEM_SELF_t, S_OK, 0, 0, 0, 0, "self IID local arm" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IDispatch, S_OK, 1, 1, 0, 0, "IDispatch inline" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IAgileObject, S_OK, 1, 1, 0, 0, "IAgileObject inline" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IWeakReferenceSource_t, S_OK, 0, 0, 0, 0, "weak source local arm" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IReferenceTracker_wine, S_OK, 1, 1, 0, 0, "tracker inline" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IDependencyObject_test, S_OK, 1, 0, 1, 0, "DO UWP fixed arm" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IDependencyObject_WinUI_t, S_OK, 1, 0, 1, 0, "DO WinUI fixed arm" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IUIElement_test, S_OK, 1, 0, 1, 0, "UIE UWP fixed arm" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IUIElement_WinUI_t, S_OK, 1, 0, 1, 0, "UIE WinUI fixed arm" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IFrameworkElement_UWP_t, S_OK, 1, 0, 1, 0, "FE UWP fixed arm" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IFrameworkElement_WinUI_t, S_OK, 1, 0, 1, 0, "FE WinUI fixed arm" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IControl_WinUI_t, S_OK, 1, 0, 1, 0, "Control WinUI fixed arm" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IUIElementProtected_WinUI3_t, S_OK, 1, 0, 1, 0, "UIEProt fixed arm" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IFrameworkElement2_UWP_t, S_OK, 1, 0, 1, 0, "FE2 map arm" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IContentControl_check, S_OK, 1, 0, 1, 0, "CC map arm" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IReferenceTrackerTarget_t, E_NOINTERFACE, 1, 0, 0, 1, "tracker target declined" );
            test_c1_qi_counter( vt, cc, baseline, &IID_IDCompositionVisual_t, S_OK, 1, 0, 1, 0, "visual served arm" );
            test_c1_qi_counter( vt, cc, baseline, &bogus_iid, E_NOINTERFACE, 1, 0, 0, 1, "bogus miss" );

            /* IUnknown and IInspectable canonical identity agree. */
            hr = vt->QueryInterface( cc, &IID_IUnknown, &canon );
            ok( hr == S_OK && canon != NULL, "canonical IUnknown hr %#lx %p.\n", hr, canon );
            hr = vt->QueryInterface( cc, &IID_IInspectable, &canon2 );
            ok( hr == S_OK && canon == canon2, "canonical identity %p %p.\n", canon, canon2 );
            if (canon && canon != (void *)0xdeadbeef) vt->Release( cc );
            if (canon2 && canon2 != (void *)0xdeadbeef) vt->Release( cc );

            /* IXamlRootNative special arm counts as generic hit and carries no
             * element ref bump (static interface pointer). */
            baseline( before );
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( cc, &IID_IXamlRootNative_t, &face );
            baseline( after );
            ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
                "IXamlRootNative QI hr %#lx face %p.\n", hr, face );
            ok( after[7] == before[7] + 1 && after[8] == before[8] &&
                after[9] == before[9] + 1 && after[10] == before[10],
                "IXamlRootNative counters calls %llu inline %llu generic %llu misses %llu.\n",
                (unsigned long long)(after[7] - before[7]),
                (unsigned long long)(after[8] - before[8]),
                (unsigned long long)(after[9] - before[9]),
                (unsigned long long)(after[10] - before[10]) );

            /* IMarshal early-return arm: FTM returned without hit/miss bump. */
            baseline( before );
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( cc, &IID_IMarshal, &face );
            baseline( after );
            ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
                "IMarshal FTM QI hr %#lx face %p.\n", hr, face );
            ok( after[7] == before[7] + 1 && after[8] == before[8] &&
                after[9] == before[9] && after[10] == before[10],
                "IMarshal counters calls %llu inline %llu generic %llu misses %llu.\n",
                (unsigned long long)(after[7] - before[7]),
                (unsigned long long)(after[8] - before[8]),
                (unsigned long long)(after[9] - before[9]),
                (unsigned long long)(after[10] - before[10]) );
            if (face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );

            /* Element fake tracker face and fixed manager singleton. */
            face = (void *)0xdeadbeef;
            hr = vt->QueryInterface( cc, &IID_IReferenceTracker_wine, &face );
            ok( hr == S_OK && face != NULL && face != cc,
                "element tracker face QI hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED(hr) && face && face != (void *)0xdeadbeef)
            {
                const struct test_c1_rt_vtbl *rtv =
                    *(const struct test_c1_rt_vtbl * const *)face;
                void *mgr = (void *)0xdeadbeef;

                hr = rtv->GetReferenceTrackerManager( face, &mgr );
                ok( hr == S_OK && mgr != NULL && mgr != (void *)0xdeadbeef,
                    "GetReferenceTrackerManager hr %#lx mgr %p.\n", hr, mgr );
                hr = rtv->GetReferenceTrackerManager( face, NULL );
                ok( hr == E_POINTER, "GetReferenceTrackerManager null hr %#lx.\n", hr );
                if (SUCCEEDED(hr) && mgr && mgr != (void *)0xdeadbeef)
                {
                    const struct test_c1_rtm_vtbl *rmv =
                        *(const struct test_c1_rtm_vtbl * const *)mgr;
                    void *mface = (void *)0xdeadbeef;
                    ULONG added, released;

                    hr = rmv->QueryInterface( mgr, &IID_IUnknown, &mface );
                    ok( hr == S_OK && mface == mgr, "manager IUnknown hr %#lx face %p.\n", hr, mface );
                    hr = rmv->QueryInterface( mgr, &IID_IReferenceTrackerManager_local_t, &mface );
                    ok( hr == S_OK && mface == mgr, "manager IID hr %#lx face %p.\n", hr, mface );
                    mface = (void *)0xdeadbeef;
                    hr = rmv->QueryInterface( mgr, &IID_IInspectable, &mface );
                    ok( hr == E_NOINTERFACE && mface == NULL, "manager IInspectable decline hr %#lx face %p.\n", hr, mface );
                    mface = (void *)0xdeadbeef;
                    hr = rmv->QueryInterface( mgr, &IID_IAgileObject, &mface );
                    ok( hr == E_NOINTERFACE && mface == NULL, "manager IAgileObject decline hr %#lx face %p.\n", hr, mface );
                    mface = (void *)0xdeadbeef;
                    hr = rmv->QueryInterface( mgr, &IID_IReferenceTracker_wine, &mface );
                    ok( hr == E_NOINTERFACE && mface == NULL, "manager tracker decline hr %#lx face %p.\n", hr, mface );
                    mface = (void *)0xdeadbeef;
                    hr = rmv->QueryInterface( mgr, &IID_IReferenceTrackerTarget_t, &mface );
                    ok( hr == E_NOINTERFACE && mface == NULL, "manager tracker target decline hr %#lx face %p.\n", hr, mface );
                    mface = (void *)0xdeadbeef;
                    hr = rmv->QueryInterface( mgr, &bogus_iid, &mface );
                    ok( hr == E_NOINTERFACE && mface == NULL, "manager bogus decline hr %#lx face %p.\n", hr, mface );
                    hr = rmv->QueryInterface( mgr, &IID_IUnknown, NULL );
                    ok( hr == E_POINTER, "manager null-out hr %#lx.\n", hr );

                    added = rmv->AddRef( mgr );
                    released = rmv->Release( mgr );
                    ok( added == 2 && released == 1, "manager fixed refs %lu/%lu.\n", added, released );
                    added = rmv->AddRef( mgr );
                    released = rmv->Release( mgr );
                    ok( added == 2 && released == 1, "manager repeated fixed refs %lu/%lu.\n", added, released );

                    ok( rmv->ReferenceTrackingStarted( mgr ) == S_OK, "manager Started S_OK.\n" );
                    ok( rmv->FindTrackerTargetsCompleted( mgr, TRUE ) == S_OK, "manager Completed S_OK.\n" );
                    ok( rmv->ReferenceTrackingCompleted( mgr ) == S_OK, "manager TrackingCompleted S_OK.\n" );
                    ok( rmv->SetReferenceTrackerHost( mgr, NULL ) == S_OK, "manager SetHost S_OK.\n" );
                }
                vt->Release( cc );
            }
            vt->Release( cc );
        }
    }
}

/* Phase C3: element-backed interface vtbl slot-index/face-mapping freeze for
 * representative UIE/FE/Control/Brush/Popup/MenuFlyout/Storyboard/Animation/
 * Resources/Page/ScrollViewer faces.  Test-only parity: no vtbl arrays,
 * struct uwp_element fields or cache paths change. */
static void *test_c3_qi( void *inst, const GUID *iid, const char *what )
{
    const struct test_c1_face_vtbl *vt = *(const struct test_c1_face_vtbl * const *)inst;
    void *face = (void *)0xdeadbeef;
    HRESULT hr = vt->QueryInterface( inst, iid, &face );

    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
        "%s: QI hr %#lx face %p.\n", what, hr, face );
    if (hr != S_OK || !face || face == (void *)0xdeadbeef) return NULL;
    return face;
}

static void test_ElementInterfaceVtblParity(void)
{
    static const GUID IID_IUIElement_test =
        { 0x676d0be9, 0xb65c, 0x41c6, { 0xba, 0x40, 0x58, 0xcf, 0x87, 0xf2, 0x01, 0xc1 } };
    static const GUID IID_IFrameworkElement_UWP_t =
        { 0xa391d09b, 0x4a99, 0x4b7c, { 0x9d, 0x8d, 0x6f, 0xa5, 0xd0, 0x1f, 0x6f, 0xbf } };
    static const GUID IID_IControl_UWP_t =
        { 0xa8912263, 0x2951, 0x4f58, { 0xa9, 0xc5, 0x5a, 0x13, 0x4e, 0xaa, 0x7f, 0x07 } };
    static const GUID IID_IBrush_UWP_t =
        { 0x8806a321, 0x1e06, 0x422c, { 0xa1, 0xcc, 0x01, 0x69, 0x65, 0x59, 0xe0, 0x21 } };
    static const GUID IID_IPopup_UWP_t =
        { 0x62418240, 0xe6d3, 0x4705, { 0xa1, 0xdc, 0x39, 0x15, 0x64, 0x56, 0xee, 0x29 } };
    static const GUID IID_IMenuFlyout_UWP_t =
        { 0xad3210f1, 0x985b, 0x4171, { 0xbb, 0xba, 0x67, 0xbc, 0xc7, 0x29, 0x64, 0x9b } };
    static const GUID IID_IStoryboard_Real_UWP_t =
        { 0xd45c1e6e, 0x3594, 0x460e, { 0x98, 0x1a, 0x32, 0x27, 0x1b, 0xd3, 0xaa, 0x06 } };
    static const GUID IID_IPage_UWP_t =
        { 0xc4b27075, 0xe641, 0x453e, { 0x82, 0x4d, 0x01, 0x2f, 0xc7, 0xcf, 0x95, 0xcf } };
    static const GUID IID_IScrollViewer_UWP_t =
        { 0x64e9be00, 0x4dc1, 0x493d, { 0xab, 0xe7, 0xcb, 0xd3, 0xc5, 0x77, 0x49, 0x0d } };
    static const GUID IID_IEasingFunctionBase_UWP_t =
        { 0xc108383f, 0x2c02, 0x4151, { 0x8e, 0xcd, 0x68, 0xdd, 0xaa, 0x3f, 0x0d, 0x9b } };
    static const GUID IID_IMap_Object_Object_WinUI_t =
        { 0x1c200999, 0x1a6d, 0x5f79, { 0xb6, 0x10, 0xf8, 0x5a, 0x2c, 0xd7, 0x77, 0xd8 } };
    struct ui_vtbl
    {
        void *pad0_8[9];                    /* slots 0..8 */
        HRESULT (WINAPI *get_Opacity)( void *, double * );        /* 9 */
        HRESULT (WINAPI *put_Opacity)( void *, double );          /* 10 */
        void *pad11_18[8];                  /* slots 11..18 */
        HRESULT (WINAPI *get_IsHitTestVisible)( void *, boolean * ); /* 19 */
        HRESULT (WINAPI *put_IsHitTestVisible)( void *, boolean );   /* 20 */
    };
    struct fe_vtbl
    {
        void *pad0_26[27];                  /* slots 0..26 */
        HRESULT (WINAPI *get_HorizontalAlignment)( void *, INT32 * ); /* 27 */
        HRESULT (WINAPI *put_HorizontalAlignment)( void *, INT32 );   /* 28 */
        HRESULT (WINAPI *get_VerticalAlignment)( void *, INT32 * );   /* 29 */
        HRESULT (WINAPI *put_VerticalAlignment)( void *, INT32 );     /* 30 */
    };
    struct ctrl_vtbl
    {
        void *pad0_5[6];                    /* slots 0..5 */
        HRESULT (WINAPI *get_FontSize)( void *, double * );          /* 6 */
        HRESULT (WINAPI *put_FontSize)( void *, double );            /* 7 */
        void *pad8_21[14];                  /* slots 8..21 */
        HRESULT (WINAPI *get_IsEnabled)( void *, boolean * );        /* 22 */
        HRESULT (WINAPI *put_IsEnabled)( void *, boolean );          /* 23 */
    };
    struct brush_vtbl
    {
        void *pad0_5[6];                    /* slots 0..5 */
        HRESULT (WINAPI *get_Opacity)( void *, double * );           /* 6 */
        HRESULT (WINAPI *put_Opacity)( void *, double );             /* 7 */
    };
    struct popup_vtbl
    {
        void *pad0_7[8];                    /* slots 0..7 */
        HRESULT (WINAPI *get_IsOpen)( void *, boolean * );           /* 8 */
        void *pad9;                         /* 9 */
        HRESULT (WINAPI *get_HorizontalOffset)( void *, double * );  /* 10 */
        HRESULT (WINAPI *put_HorizontalOffset)( void *, double );    /* 11 */
    };
    struct flyout_vtbl
    {
        void *pad0_5[6];                    /* slots 0..5 */
        HRESULT (WINAPI *get_Items)( void *, void ** );              /* 6 */
    };
    struct sb_vtbl
    {
        void *pad0_5[6];                    /* slots 0..5 */
        HRESULT (WINAPI *get_Children)( void *, void ** );           /* 6 */
        void *pad7_8[2];                    /* slots 7..8 */
        HRESULT (WINAPI *Begin)( void * );                           /* 9 */
    };
    struct page_vtbl
    {
        void *pad0_5[6];                    /* slots 0..5 */
        HRESULT (WINAPI *get_Frame)( void *, void ** );              /* 6 */
        HRESULT (WINAPI *get_NavigationCacheMode)( void *, INT32 * ); /* 7 */
        HRESULT (WINAPI *put_NavigationCacheMode)( void *, INT32 );   /* 8 */
    };
    struct sv_vtbl
    {
        void *pad0_5[6];                    /* slots 0..5 */
        HRESULT (WINAPI *get_HorizontalScrollMode)( void *, int * ); /* 6 */
        void *pad7_39[33];                  /* slots 7..39 */
        HRESULT (WINAPI *get_HorizontalOffset)( void *, double * );  /* 40 */
    };
    struct ease_vtbl
    {
        void *pad0_5[6];                    /* slots 0..5 */
        HRESULT (WINAPI *get_EasingMode)( void *, INT32 * );         /* 6 */
        HRESULT (WINAPI *put_EasingMode)( void *, INT32 );           /* 7 */
        HRESULT (WINAPI *Ease)( void *, double, double * );          /* 8 */
    };
    struct rd_vtbl
    {
        void *pad0_5[6];                    /* slots 0..5 */
        HRESULT (WINAPI *get_Source)( void *, void ** );             /* 6 */
    };
    struct map_vtbl
    {
        void *pad0_6[7];                    /* slots 0..6 */
        HRESULT (WINAPI *get_Size)( void *, UINT32 * );              /* 7 */
    };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    HRESULT (WINAPI *create)( const WCHAR *, void ** ) = NULL;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    create = (void *)GetProcAddress( hmod, "uwp_element_create_typed" );
    ok( !!create, "uwp_element_create_typed not exported\n" );
    if (!create) return;

    /* Button: IUIElement slots 9/10 opacity + 19/20 hit-test, IFrameworkElement
     * slots 27..30 alignment, IControl slots 6/7 font size + 22/23 IsEnabled. */
    {
        void *inst = test_c1_create( create, L"Windows.UI.Xaml.Controls.Button", "vt button" );
        if (inst)
        {
            void *face = test_c3_qi( inst, &IID_IUIElement_test, "button UIE" );
            if (face)
            {
                const struct ui_vtbl *v = *(const struct ui_vtbl * const *)face;
                double opacity = -1.0;
                boolean hit = FALSE;
                hr = v->put_Opacity( face, 0.4 );
                ok( hr == S_OK, "UIE slot10 put_Opacity hr %#lx.\n", hr );
                hr = v->get_Opacity( face, &opacity );
                ok( hr == S_OK && opacity == 0.4, "UIE slot9 get_Opacity hr %#lx val %f.\n", hr, opacity );
                hr = v->get_IsHitTestVisible( face, &hit );
                ok( hr == S_OK, "UIE slot19 get_IsHitTestVisible hr %#lx.\n", hr );
                hr = v->put_IsHitTestVisible( face, !hit );
                ok( hr == S_OK, "UIE slot20 put_IsHitTestVisible hr %#lx.\n", hr );
                test_c1_release_face( face );
            }
            face = test_c3_qi( inst, &IID_IFrameworkElement_UWP_t, "button FE" );
            if (face)
            {
                const struct fe_vtbl *v = *(const struct fe_vtbl * const *)face;
                INT32 hval = -1, vval = -1;
                hr = v->put_HorizontalAlignment( face, 2 );
                ok( hr == S_OK, "FE slot28 put_HorizontalAlignment hr %#lx.\n", hr );
                hr = v->get_HorizontalAlignment( face, &hval );
                ok( hr == S_OK && hval == 2, "FE slot27 get_HorizontalAlignment hr %#lx val %d.\n", hr, hval );
                hr = v->put_VerticalAlignment( face, 1 );
                ok( hr == S_OK, "FE slot30 put_VerticalAlignment hr %#lx.\n", hr );
                hr = v->get_VerticalAlignment( face, &vval );
                ok( hr == S_OK && vval == 1, "FE slot29 get_VerticalAlignment hr %#lx val %d.\n", hr, vval );
                test_c1_release_face( face );
            }
            face = test_c3_qi( inst, &IID_IControl_UWP_t, "button Control" );
            if (face)
            {
                const struct ctrl_vtbl *v = *(const struct ctrl_vtbl * const *)face;
                double fs = -1.0;
                boolean en = FALSE, en2 = TRUE;
                hr = v->put_FontSize( face, 22.5 );
                ok( hr == S_OK, "Control slot7 put_FontSize hr %#lx.\n", hr );
                hr = v->get_FontSize( face, &fs );
                ok( hr == S_OK && fs == 22.5, "Control slot6 get_FontSize hr %#lx val %f.\n", hr, fs );
                hr = v->get_IsEnabled( face, &en );
                ok( hr == S_OK, "Control slot22 get_IsEnabled hr %#lx.\n", hr );
                hr = v->put_IsEnabled( face, !en );
                ok( hr == S_OK, "Control slot23 put_IsEnabled hr %#lx.\n", hr );
                hr = v->get_IsEnabled( face, &en2 );
                ok( hr == S_OK && en2 == !en, "Control slot22 roundtrip hr %#lx val %d.\n", hr, en2 );
                test_c1_release_face( face );
            }
            test_c1_release_face( inst );
        }
    }

    /* Brush slots 6/7 Opacity. */
    {
        void *inst = test_c1_create( create, L"Windows.UI.Xaml.Media.SolidColorBrush", "vt brush" );
        if (inst)
        {
            void *face = test_c3_qi( inst, &IID_IBrush_UWP_t, "brush IBrush" );
            if (face)
            {
                const struct brush_vtbl *v = *(const struct brush_vtbl * const *)face;
                double op = -1.0;
                hr = v->put_Opacity( face, 0.6 );
                ok( hr == S_OK, "Brush slot7 put_Opacity hr %#lx.\n", hr );
                hr = v->get_Opacity( face, &op );
                ok( hr == S_OK && op == 0.6, "Brush slot6 get_Opacity hr %#lx val %f.\n", hr, op );
                test_c1_release_face( face );
            }
            test_c1_release_face( inst );
        }
    }

    /* Popup slots 8 IsOpen, 10/11 HorizontalOffset. */
    {
        void *inst = test_c1_create( create, L"Windows.UI.Xaml.Controls.Primitives.Popup", "vt popup" );
        if (inst)
        {
            void *face = test_c3_qi( inst, &IID_IPopup_UWP_t, "popup IPopup" );
            if (face)
            {
                const struct popup_vtbl *v = *(const struct popup_vtbl * const *)face;
                boolean open = TRUE;
                double off = -1.0;
                hr = v->get_IsOpen( face, &open );
                ok( hr == S_OK && open == FALSE, "Popup slot8 get_IsOpen hr %#lx val %d.\n", hr, open );
                hr = v->put_HorizontalOffset( face, 12.5 );
                ok( hr == S_OK, "Popup slot11 put_HorizontalOffset hr %#lx.\n", hr );
                hr = v->get_HorizontalOffset( face, &off );
                ok( hr == S_OK && off == 12.5, "Popup slot10 get_HorizontalOffset hr %#lx val %f.\n", hr, off );
                test_c1_release_face( face );
            }
            test_c1_release_face( inst );
        }
    }

    /* MenuFlyout slot 6 get_Items. */
    {
        void *inst = test_c1_create( create, L"Windows.UI.Xaml.Controls.MenuFlyout", "vt menuflyout" );
        if (inst)
        {
            void *face = test_c3_qi( inst, &IID_IMenuFlyout_UWP_t, "menuflyout IMenuFlyout" );
            if (face)
            {
                const struct flyout_vtbl *v = *(const struct flyout_vtbl * const *)face;
                void *items = (void *)0xdeadbeef;
                hr = v->get_Items( face, &items );
                ok( hr == S_OK && items != NULL && items != (void *)0xdeadbeef,
                    "MenuFlyout slot6 get_Items hr %#lx out %p.\n", hr, items );
                if (SUCCEEDED(hr) && items && items != (void *)0xdeadbeef)
                    IUnknown_Release( (IUnknown *)items );
                test_c1_release_face( face );
            }
            test_c1_release_face( inst );
        }
    }

    /* Storyboard slots 6 get_Children, 9 Begin. */
    {
        void *inst = test_c1_create( create, L"Windows.UI.Xaml.Media.Animation.Storyboard", "vt storyboard" );
        if (inst)
        {
            void *face = test_c3_qi( inst, &IID_IStoryboard_Real_UWP_t, "storyboard IStoryboard" );
            if (face)
            {
                const struct sb_vtbl *v = *(const struct sb_vtbl * const *)face;
                void *children = (void *)0xdeadbeef;
                hr = v->get_Children( face, &children );
                ok( hr == S_OK && children != NULL && children != (void *)0xdeadbeef,
                    "Storyboard slot6 get_Children hr %#lx out %p.\n", hr, children );
                if (SUCCEEDED(hr) && children && children != (void *)0xdeadbeef)
                    IUnknown_Release( (IUnknown *)children );
                hr = v->Begin( face );
                ok( hr == S_OK, "Storyboard slot9 Begin hr %#lx.\n", hr );
                test_c1_release_face( face );
            }
            test_c1_release_face( inst );
        }
    }

    /* Animation easing slots 6/7 EasingMode + 8 Ease. */
    {
        void *inst = test_c1_create( create, L"Windows.UI.Xaml.Media.Animation.QuadraticEase", "vt ease" );
        if (inst)
        {
            void *face = test_c3_qi( inst, &IID_IEasingFunctionBase_UWP_t, "ease IEasingFunctionBase" );
            if (face)
            {
                const struct ease_vtbl *v = *(const struct ease_vtbl * const *)face;
                INT32 mode = -1;
                double val = -1.0;
                hr = v->put_EasingMode( face, 1 );
                ok( hr == S_OK, "Ease slot7 put_EasingMode hr %#lx.\n", hr );
                hr = v->get_EasingMode( face, &mode );
                ok( hr == S_OK && mode == 1, "Ease slot6 get_EasingMode hr %#lx val %d.\n", hr, mode );
                hr = v->Ease( face, 0.5, &val );
                ok( hr == S_OK && val == 0.25, "Ease slot8 Ease hr %#lx val %f.\n", hr, val );
                test_c1_release_face( face );
            }
            test_c1_release_face( inst );
        }
    }

    /* Page slots 6 Frame, 7/8 NavigationCacheMode. */
    {
        void *inst = test_c1_create( create, L"Windows.UI.Xaml.Controls.Page", "vt page" );
        if (inst)
        {
            void *face = test_c3_qi( inst, &IID_IPage_UWP_t, "page IPage" );
            if (face)
            {
                const struct page_vtbl *v = *(const struct page_vtbl * const *)face;
                void *frame = (void *)0xdeadbeef;
                INT32 mode = -1;
                hr = v->get_Frame( face, &frame );
                ok( hr == S_OK && frame == NULL, "Page slot6 get_Frame hr %#lx out %p.\n", hr, frame );
                hr = v->get_NavigationCacheMode( face, &mode );
                ok( hr == S_OK && mode == 0, "Page slot7 get_NavigationCacheMode hr %#lx val %d.\n", hr, mode );
                hr = v->put_NavigationCacheMode( face, 2 );
                ok( hr == S_OK, "Page slot8 put_NavigationCacheMode hr %#lx.\n", hr );
                test_c1_release_face( face );
            }
            test_c1_release_face( inst );
        }
    }

    /* ScrollViewer slots 6 horizontal mode + 40 horizontal offset. */
    {
        void *inst = test_c1_create( create, L"Windows.UI.Xaml.Controls.ScrollViewer", "vt scrollviewer" );
        if (inst)
        {
            void *face = test_c3_qi( inst, &IID_IScrollViewer_UWP_t, "scrollviewer IScrollViewer" );
            if (face)
            {
                const struct sv_vtbl *v = *(const struct sv_vtbl * const *)face;
                int mode = -1;
                double off = -1.0;
                hr = v->get_HorizontalScrollMode( face, &mode );
                ok( hr == S_OK && mode == 1, "ScrollViewer slot6 get_HorizontalScrollMode hr %#lx val %d.\n", hr, mode );
                hr = v->get_HorizontalOffset( face, &off );
                ok( hr == S_OK && off == 0.0, "ScrollViewer slot40 get_HorizontalOffset hr %#lx val %f.\n", hr, off );
                test_c1_release_face( face );
            }
            test_c1_release_face( inst );
        }
    }

    /* ResourceDictionary: rd_vtbl slot 6 get_Source and IMap face slot 7
     * get_Size (256-slot static vtbl layout preserved). */
    {
        static const WCHAR cls[] = L"Windows.UI.Xaml.ResourceDictionary";
        IActivationFactory *fac = (void *)0xdeadbeef;
        IInspectable *inst = (void *)0xdeadbeef;
        HSTRING str = NULL;
        void *mapface = (void *)0xdeadbeef, *source = (void *)0xdeadbeef;
        UINT32 size = 0xdeadbeef;

        hr = WindowsCreateString( cls, wcslen( cls ), &str );
        ok( hr == S_OK, "RD create string hr %#lx.\n", hr );
        if (hr == S_OK)
        {
            hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&fac );
            WindowsDeleteString( str );
            ok( hr == S_OK && fac != NULL, "RD factory hr %#lx fac %p.\n", hr, fac );
            if (SUCCEEDED(hr) && fac && fac != (void *)0xdeadbeef)
            {
                hr = IActivationFactory_ActivateInstance( fac, &inst );
                ok( hr == S_OK && inst != NULL, "RD ActivateInstance hr %#lx inst %p.\n", hr, inst );
                if (SUCCEEDED(hr) && inst && inst != (void *)0xdeadbeef)
                {
                    const struct rd_vtbl *rvt = *(const struct rd_vtbl * const *)inst;
                    const struct test_c1_face_vtbl *ivt = *(const struct test_c1_face_vtbl * const *)inst;

                    hr = rvt->get_Source( inst, &source );
                    ok( hr == S_OK && source == NULL, "RD slot6 get_Source hr %#lx out %p.\n", hr, source );

                    hr = ivt->QueryInterface( inst, &IID_IMap_Object_Object_WinUI_t, &mapface );
                    ok( hr == S_OK && mapface != NULL && mapface != inst,
                        "RD IMap QI hr %#lx map %p inst %p.\n", hr, mapface, inst );
                    if (SUCCEEDED(hr) && mapface && mapface != (void *)0xdeadbeef)
                    {
                        const struct map_vtbl *mvt = *(const struct map_vtbl * const *)mapface;
                        hr = mvt->get_Size( mapface, &size );
                        ok( hr == S_OK && size == 0, "RD IMap slot7 get_Size hr %#lx size %u.\n",
                            hr, (unsigned)size );
                        test_c1_release_face( mapface );
                    }
                    IUnknown_Release( (IUnknown *)inst );
                }
                IActivationFactory_Release( fac );
            }
        }
    }
}

/* Phase C4: fallback CoreDispatcher auxiliary descriptor parity (DP dispatch
 * map/init stays untouched and its counters do not move). */
static void test_WinrtCoreDpAuxArgs(void)
{
    static const GUID IID_ICoreDispatcher2_loc_t =
        { 0x6f5e63c7, 0xe3aa, 0x4eae, { 0xb0, 0xe0, 0xdc, 0xf3, 0x21, 0xca, 0x4b, 0x2f } };
    static const GUID IID_ICoreDispatcherWithTaskPriority_loc_t =
        { 0xbaafa942, 0x054c, 0x4c3c, { 0xa2, 0xc3, 0xa9, 0xb8, 0x0c, 0x0d, 0x68, 0xc7 } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID IID_IWeakReferenceSource_t =
        { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID bogus_iid =
        { 0xd14a6c28, 0x5f0b, 0x4ba7, { 0x93, 0x55, 0x1e, 0xc6, 0x07, 0x9a, 0xe2, 0x33 } };
    static const WCHAR rcn_disp[] = L"Windows.UI.Core.CoreDispatcher";
    struct disp_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *get_HasThreadAccess)( void *, boolean * );
    };
    static const GUID *const serve_arms[] =
    {
        &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_ICoreDispatcher,
        &IID_ICoreDispatcher2_loc_t, &IID_ICoreDispatcherWithTaskPriority_loc_t,
    };
    static const GUID *const decline_iids[] =
    {
        &IID_IReferenceTracker_wine, &IID_IReferenceTrackerTarget_t,
        &IID_IWeakReferenceSource_t, &IID_IMarshal, &bogus_iid,
    };
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_disp)( void ) = NULL;
    void (CDECL *p_stats)( UINT64 * ) = NULL;
    const struct disp_vtbl *vt;
    void *disp;
    UINT64 before[3], after[3];
    ULONG added1, added2, rel1, rel2;
    unsigned int i;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_disp = (void *)GetProcAddress( hmod, "uwp_test_fallback_dispatcher" );
    p_stats = (void *)GetProcAddress( hmod, "uwp_test_dp_name_stats" );
    ok( !!p_disp, "uwp_test_fallback_dispatcher not exported\n" );
    ok( !!p_stats, "uwp_test_dp_name_stats not exported\n" );
    if (!p_disp || !p_stats) return;

    memset( before, 0, sizeof(before) );
    p_stats( before );

    disp = p_disp();
    ok( disp != NULL && disp != (void *)0xdeadbeef, "fallback dispatcher %p.\n", disp );
    if (!disp || disp == (void *)0xdeadbeef) { p_stats( after ); return; }
    vt = *(const struct disp_vtbl * const *)disp;

    /* Legacy refcount shape: AddRef increments from 1 (2 then 3), Release
     * answers 1 without decrementing. */
    added1 = vt->AddRef( disp );
    rel1 = vt->Release( disp );
    added2 = vt->AddRef( disp );
    rel2 = vt->Release( disp );
    ok( added1 == 2 && rel1 == 1 && added2 == 3 && rel2 == 1,
        "dispatcher refs %lu/%lu %lu/%lu.\n", added1, rel1, added2, rel2 );

    for (i = 0; i < ARRAY_SIZE(serve_arms); i++)
    {
        void *face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( disp, serve_arms[i], &face );
        ok( hr == S_OK && face == disp, "dispatcher arm %lu QI hr %#lx face %p disp %p.\n",
            (unsigned long)i, hr, face, disp );
        if (SUCCEEDED(hr) && face && face != (void *)0xdeadbeef)
            ok( vt->Release( face ) == 1, "dispatcher arm %lu Release 1.\n", (unsigned long)i );
    }
    for (i = 0; i < ARRAY_SIZE(decline_iids); i++)
    {
        void *face = (void *)0xdeadbeef;
        hr = vt->QueryInterface( disp, decline_iids[i], &face );
        ok( hr == E_NOINTERFACE && face == NULL, "dispatcher decline %lu hr %#lx face %p.\n",
            (unsigned long)i, hr, face );
    }
    hr = vt->QueryInterface( disp, &IID_IUnknown, NULL );
    ok( hr == E_POINTER, "dispatcher null-out QI hr %#lx.\n", hr );

    {
        ULONG count = 0xdeadbeef;
        IID *iids = (IID *)0xdeadbeef;
        hr = vt->GetIids( disp, &count, &iids );
        ok( hr == S_OK && count == 0 && iids == NULL,
            "dispatcher GetIids hr %#lx count %lu iids %p.\n", hr, (unsigned long)count, (void *)iids );
        hr = vt->GetIids( disp, NULL, &iids );
        ok( hr == E_POINTER, "dispatcher GetIids null count hr %#lx.\n", hr );
        hr = vt->GetIids( disp, &count, NULL );
        ok( hr == E_POINTER, "dispatcher GetIids null iids hr %#lx.\n", hr );
    }
    {
        HSTRING name = (void *)0xdeadbeef;
        const WCHAR *buf;
        unsigned int len = 0xdeadbeef;
        hr = vt->GetRuntimeClassName( disp, &name );
        ok( hr == S_OK && name != NULL && name != (void *)0xdeadbeef,
            "dispatcher RCN hr %#lx name %p.\n", hr, name );
        if (SUCCEEDED(hr) && name && name != (void *)0xdeadbeef)
        {
            buf = WindowsGetStringRawBuffer( name, &len );
            ok( len == wcslen( rcn_disp ) && buf && !wcscmp( buf, rcn_disp ),
                "dispatcher RCN got %s len %u.\n", wine_dbgstr_w( buf ), len );
            WindowsDeleteString( name );
        }
    }
    {
        TrustLevel level = (TrustLevel)-1;
        boolean access = TRUE;
        hr = vt->GetTrustLevel( disp, &level );
        ok( hr == S_OK && level == BaseTrust, "dispatcher trust hr %#lx level %d.\n", hr, level );
        hr = vt->get_HasThreadAccess( disp, &access );
        ok( hr == S_OK && access == FALSE, "dispatcher HasThreadAccess hr %#lx val %d.\n", hr, access );
    }

    memset( after, 0, sizeof(after) );
    p_stats( after );
    ok( after[0] == before[0] && after[1] == before[1] && after[2] == before[2],
        "DP dispatch stats moved during dispatcher checks: %llu/%llu/%llu -> %llu/%llu/%llu.\n",
        (unsigned long long)before[0], (unsigned long long)before[1], (unsigned long long)before[2],
        (unsigned long long)after[0], (unsigned long long)after[1], (unsigned long long)after[2] );
}

static void test_WinrtCoreApplicationQi(void)
{
    static const GUID IID_IFrameworkView_t =
        { 0xfaab5cd0, 0x8924, 0x45ac, { 0xad, 0x0f, 0xa0, 0x8f, 0xae, 0x5d, 0x03, 0x24 } };
    static const GUID IID_IFrameworkViewSource_t =
        { 0xcd770614, 0x65c4, 0x426c, { 0x94, 0x94, 0x34, 0xfc, 0x43, 0x55, 0x48, 0x62 } };
    static const GUID IID_typed_handler_t =
        { 0xcf193a96, 0xeb13, 0x5e3b, { 0x8b, 0xdf, 0x87, 0xb6, 0xef, 0xae, 0x83, 0x39 } };
    static const GUID IID_IApplication_WinUI_t =
        { 0x74b861a1, 0x7487, 0x46a9, { 0x9a, 0x6e, 0xc7, 0x8b, 0x51, 0x27, 0x26, 0xc5 } };
    static const GUID IID_IApplication_WinUI3_t =
        { 0x06a8f4e7, 0x1146, 0x55af, { 0x82, 0x0d, 0xeb, 0xd5, 0x56, 0x43, 0xb0, 0x21 } };
    static const GUID IID_IApplicationFactory_WinUI_t =
        { 0x93bbe361, 0xbe5a, 0x4ee3, { 0xb4, 0xa3, 0x95, 0x11, 0x8d, 0xc9, 0x7a, 0x89 } };
    static const GUID IID_IApplicationOverrides_UWP_t =
        { 0x25f99ff7, 0x9347, 0x459a, { 0x9f, 0xac, 0xb2, 0xd0, 0xe1, 0x1c, 0x1a, 0x0f } };
    static const GUID IID_IPropertySet_t =
        { 0x8a43ed9f, 0xf4e6, 0x4421, { 0xac, 0xf9, 0x1d, 0xab, 0x29, 0x86, 0x82, 0x0c } };
    static const GUID IID_IMap_2_HSTRING_IInspectable_t =
        { 0x1b0d3570, 0x0877, 0x5ec2, { 0x8a, 0x2c, 0x3b, 0x95, 0x39, 0x50, 0x6a, 0xca } };
    static const GUID IID_IMapView_2_HSTRING_IInspectable_t =
        { 0xbb78502a, 0xf79d, 0x54fa, { 0x92, 0xc9, 0x90, 0xc5, 0x03, 0x9f, 0xdf, 0x7e } };
    static const GUID IID_pinterface_IMap_Object_Object_t =
        { 0xf5f69427, 0x55ed, 0x5512, { 0x84, 0x29, 0xd4, 0xf6, 0x62, 0x6d, 0xfc, 0xdd } };
    static const GUID IID_pinterface_IMapView_HSTRING_IInspectable_t =
        { 0x2f13c006, 0xa03a, 0x5f69, { 0xb0, 0x90, 0x75, 0xa4, 0x3e, 0x33, 0x42, 0x3e } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID bogus_app_iid =
        { 0x7c2a5d14, 0x9e88, 0x4b37, { 0x95, 0x60, 0xd4, 0x1a, 0x2f, 0x0e, 0x73, 0xc9 } };
    struct test_common_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    struct test_app_vtbl
    {
        struct test_common_vtbl head;
        HRESULT (WINAPI *get_Resources)( void *, void ** );
    };
    struct test_app_factory_vtbl
    {
        void *pad[6];
        HRESULT (WINAPI *CreateInstance)( void *, IInspectable *, IInspectable **, void ** );
    };
    struct test_handler_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *Invoke)( void *, void *, void * );
    };
    struct test_view_source_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
        HRESULT (WINAPI *CreateView)( void *, void ** );
    };
    struct test_view_vtbl
    {
        struct test_common_vtbl head;
        HRESULT (WINAPI *Initialize)( void *, void * );
        HRESULT (WINAPI *SetWindow)( void *, void * );
        HRESULT (WINAPI *Load)( void *, HSTRING );
        HRESULT (WINAPI *Run)( void * );
        HRESULT (WINAPI *Uninitialize)( void * );
    };
    static struct test_agg_outer outer;
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    void * (WINAPI *p_helper)( UINT32 ) = NULL;
    IActivationFactory *factory = NULL;
    void *handler, *src, *view, *face, *msface, *ovface, *prov, *res;
    void *app0, *appfac, *inner_p, *inst2, *ms2, *ms3, *ov3, *inner_unk;
    const struct test_handler_vtbl *hvt;
    const struct test_view_source_vtbl *svt;
    const struct test_view_vtbl *vvt;
    const struct test_app_vtbl *avt;
    const struct test_app_vtbl *ivt;
    const struct test_common_vtbl *mvt;
    const struct test_common_vtbl *outvt;
    const struct test_app_factory_vtbl *afvt;
    const struct test_common_vtbl *ftvt;
    ULONG count, add1, add2, rel1, rel2;
    unsigned int qi_before, add_before, rel_before;
    IID *iids;
    HSTRING str, rcn;
    const WCHAR *rcnraw;
    TrustLevel level;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_helper = (void *)GetProcAddress( hmod, "uwp_test_xaml_app_helper" );
    ok( !!p_helper, "uwp_test_xaml_app_helper not exported\n" );
    if (!p_helper) return;

    /* Fixed activated-event handler singleton: FLAT|AGILE|FIXED core. */
    handler = p_helper( 0 );
    ok( handler != NULL, "handler helper NULL.\n" );
    if (handler)
    {
        hvt = *(const struct test_handler_vtbl * const *)handler;
        ok( hvt && hvt->QueryInterface && hvt->AddRef && hvt->Release && hvt->Invoke,
            "handler vtbl %p.\n", (void *)hvt );
        if (hvt && hvt->QueryInterface)
        {
            static const GUID *served[] =
            { &IID_IUnknown, &IID_IAgileObject, &IID_typed_handler_t };
            unsigned int i;
            for (i = 0; i < ARRAY_SIZE(served); i++)
            {
                face = (void *)0xdeadbeef;
                hr = hvt->QueryInterface( handler, served[i], &face );
                ok( hr == S_OK && face == handler, "handler arm %u hr %#lx face %p.\n",
                    i, hr, face );
            }
            face = (void *)0xdeadbeef;
            hr = hvt->QueryInterface( handler, &IID_IInspectable, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "handler IInspectable reject hr %#lx face %p.\n",
                hr, face );
            face = (void *)0xdeadbeef;
            hr = hvt->QueryInterface( handler, &IID_IReferenceTracker_wine, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "handler tracker reject hr %#lx face %p.\n",
                hr, face );
            face = (void *)0xdeadbeef;
            hr = hvt->QueryInterface( handler, &IID_IReferenceTrackerTarget_t, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "handler tracker target reject hr %#lx face %p.\n",
                hr, face );
            face = (void *)0xdeadbeef;
            hr = hvt->QueryInterface( handler, &bogus_app_iid, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "handler bogus hr %#lx face %p.\n", hr, face );
            hr = hvt->QueryInterface( handler, &IID_IUnknown, NULL );
            ok( hr == E_POINTER, "handler null-out hr %#lx.\n", hr );
            add1 = hvt->AddRef( handler ); add2 = hvt->AddRef( handler );
            rel1 = hvt->Release( handler ); rel2 = hvt->Release( handler );
            ok( add1 == 2 && add2 == 2 && rel1 == 1 && rel2 == 1,
                "handler fixed refs %lu/%lu/%lu/%lu.\n", add1, add2, rel1, rel2 );
        }
    }

    /* Heap view source wrapper: FLAT|AGILE dynamic core (refs 1 + destroy). */
    src = p_helper( 1 );
    view = NULL;
    ok( src != NULL, "view source helper NULL.\n" );
    if (src)
    {
        svt = *(const struct test_view_source_vtbl * const *)src;
        ok( svt && svt->QueryInterface && svt->CreateView, "view source vtbl %p.\n", (void *)svt );
        if (svt && svt->QueryInterface)
        {
            static const GUID *served[] =
            {
                &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IFrameworkViewSource_t,
            };
            unsigned int i;
            for (i = 0; i < ARRAY_SIZE(served); i++)
            {
                face = (void *)0xdeadbeef;
                hr = svt->QueryInterface( src, served[i], &face );
                ok( hr == S_OK && face == src, "view source arm %u hr %#lx face %p.\n",
                    i, hr, face );
                if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                    IUnknown_Release( (IUnknown *)face );
            }
            face = (void *)0xdeadbeef;
            hr = svt->QueryInterface( src, &IID_IReferenceTracker_wine, &face );
            ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
                "view source tracker arm hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                IUnknown_Release( (IUnknown *)face );
            face = (void *)0xdeadbeef;
            hr = svt->QueryInterface( src, &IID_IReferenceTrackerTarget_t, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "view source tracker target hr %#lx face %p.\n",
                hr, face );
            face = (void *)0xdeadbeef;
            hr = svt->QueryInterface( src, &bogus_app_iid, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "view source bogus hr %#lx face %p.\n", hr, face );
            hr = svt->QueryInterface( src, &IID_IUnknown, NULL );
            ok( hr == E_POINTER, "view source null-out hr %#lx.\n", hr );
            count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
            hr = svt->GetIids( src, &count, &iids );
            ok( hr == E_NOTIMPL, "view source GetIids hr %#lx.\n", hr );
            rcn = NULL;
            hr = svt->GetRuntimeClassName( src, &rcn );
            ok( hr == E_NOTIMPL, "view source RCN hr %#lx.\n", hr );
            level = (TrustLevel)-1;
            hr = svt->GetTrustLevel( src, &level );
            ok( hr == E_NOTIMPL, "view source TL hr %#lx.\n", hr );
            add1 = svt->AddRef( src );
            rel1 = svt->Release( src );
            ok( add1 == 2 && rel1 == 1, "view source dynamic refs %lu/%lu.\n", add1, rel1 );
            if (svt->CreateView)
            {
                hr = svt->CreateView( src, &view );
                ok( hr == S_OK && view != NULL && view != src,
                    "view source CreateView hr %#lx view %p.\n", hr, view );
            }
        }
        /* Last release runs view_source_destroy (free); do not touch src after. */
        svt->Release( src );
    }

    /* Heap framework view wrapper: FLAT|AGILE dynamic core (refs 1 + destroy). */
    if (view)
    {
        vvt = *(const struct test_view_vtbl * const *)view;
        ok( vvt && vvt->head.QueryInterface && vvt->Initialize && vvt->Load,
            "view vtbl %p.\n", (void *)vvt );
        if (vvt && vvt->head.QueryInterface)
        {
            static const GUID *served[] =
            {
                &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject, &IID_IFrameworkView_t,
            };
            unsigned int i;
            for (i = 0; i < ARRAY_SIZE(served); i++)
            {
                face = (void *)0xdeadbeef;
                hr = vvt->head.QueryInterface( view, served[i], &face );
                ok( hr == S_OK && face == view, "view arm %u hr %#lx face %p.\n", i, hr, face );
                if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                    IUnknown_Release( (IUnknown *)face );
            }
            face = (void *)0xdeadbeef;
            hr = vvt->head.QueryInterface( view, &IID_IReferenceTracker_wine, &face );
            ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
                "view tracker arm hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                IUnknown_Release( (IUnknown *)face );
            face = (void *)0xdeadbeef;
            hr = vvt->head.QueryInterface( view, &IID_IReferenceTrackerTarget_t, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "view tracker target hr %#lx face %p.\n",
                hr, face );
            face = (void *)0xdeadbeef;
            hr = vvt->head.QueryInterface( view, &bogus_app_iid, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "view bogus hr %#lx face %p.\n", hr, face );
            hr = vvt->head.QueryInterface( view, &IID_IUnknown, NULL );
            ok( hr == E_POINTER, "view null-out hr %#lx.\n", hr );
            count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
            hr = vvt->head.GetIids( view, &count, &iids );
            ok( hr == E_NOTIMPL, "view GetIids hr %#lx.\n", hr );
            rcn = NULL;
            hr = vvt->head.GetRuntimeClassName( view, &rcn );
            ok( hr == E_NOTIMPL, "view RCN hr %#lx.\n", hr );
            level = (TrustLevel)-1;
            hr = vvt->head.GetTrustLevel( view, &level );
            ok( hr == E_NOTIMPL, "view TL hr %#lx.\n", hr );
            add1 = vvt->head.AddRef( view );
            rel1 = vvt->head.Release( view );
            ok( add1 == 2 && rel1 == 1, "view dynamic refs %lu/%lu.\n", add1, rel1 );
            hr = vvt->Initialize( view, NULL );
            ok( hr == S_OK, "view Initialize hr %#lx.\n", hr );
            hr = vvt->Load( view, NULL );
            if (strict_mode())
                ok( hr == E_UNEXPECTED, "view Load before SetWindow hr %#lx.\n", hr );
            else
                ok( hr == S_OK, "view Load before SetWindow hr %#lx.\n", hr );
            /* Final release frees the view (window is NULL). */
            vvt->head.Release( view );
        }
    }

    /* Application custom QI/refcount stays intact; test tracker decline and
     * Resources property-set faces on a fresh outer-less instance. */
    str = NULL;
    hr = WindowsCreateString( L"Windows.UI.Xaml.Application",
                              wcslen( L"Windows.UI.Xaml.Application" ), &str );
    ok( hr == S_OK, "Application create string hr %#lx.\n", hr );
    factory = NULL;
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory != NULL, "Application factory hr %#lx factory %p.\n", hr, factory );
    if (factory && hr == S_OK)
    {
        ftvt = *(const struct test_common_vtbl * const *)factory;
        appfac = NULL;
        hr = ftvt->QueryInterface( factory, &IID_IApplicationFactory_WinUI_t, &appfac );
        ok( hr == S_OK && appfac != NULL && appfac != (void *)0xdeadbeef,
            "ApplicationFactory face QI hr %#lx appfac %p.\n", hr, appfac );
        app0 = NULL;
        if (SUCCEEDED( hr ) && appfac)
        {
            afvt = *(const struct test_app_factory_vtbl * const *)appfac;
            hr = afvt->CreateInstance( appfac, NULL, NULL, &app0 );
            ok( hr == S_OK && app0 != NULL && app0 != (void *)0xdeadbeef,
                "Application fresh CreateInstance hr %#lx app %p.\n", hr, app0 );
            IUnknown_Release( (IUnknown *)appfac );
            appfac = NULL;
        }

        if (SUCCEEDED( hr ) && app0)
        {
            avt = *(const struct test_app_vtbl * const *)app0;
            ok( avt && avt->head.QueryInterface && avt->get_Resources,
                "Application vtbl %p.\n", (void *)avt );
            if (avt && avt->head.QueryInterface)
            {
                static const GUID *canon[] =
                {
                    &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject,
                    &IID_IApplication_WinUI_t,
                };
                face = (void *)0xdeadbeef;
                hr = avt->head.QueryInterface( app0, &IID_IReferenceTracker_wine, &face );
                ok( hr == E_NOINTERFACE && face == NULL,
                    "Application tracker decline hr %#lx face %p.\n", hr, face );
                face = (void *)0xdeadbeef;
                hr = avt->head.QueryInterface( app0, &bogus_app_iid, &face );
                ok( hr == E_NOINTERFACE && face == NULL, "Application bogus hr %#lx face %p.\n",
                    hr, face );

                for (count = 0; count < ARRAY_SIZE(canon); count++)
                {
                    face = (void *)0xdeadbeef;
                    hr = avt->head.QueryInterface( app0, canon[count], &face );
                    ok( hr == S_OK && face == app0, "Application canon arm %lu hr %#lx face %p.\n",
                        (unsigned long)count, hr, face );
                    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                        IUnknown_Release( (IUnknown *)face );
                }

                /* Resources property set: IPropertySet/pinterface map served by
                 * the lazily created ResourceDictionary; get_Resources returns
                 * the same IPropertySet face. */
                res = NULL;
                hr = avt->get_Resources( app0, &res );
                ok( hr == S_OK && res != NULL && res != (void *)0xdeadbeef,
                    "Application get_Resources hr %#lx res %p.\n", hr, res );
                if (SUCCEEDED( hr ) && res)
                {
                    face = (void *)0xdeadbeef;
                    hr = avt->head.QueryInterface( app0, &IID_IPropertySet_t, &face );
                    ok( hr == S_OK && face == res,
                        "Application IPropertySet QI hr %#lx face %p res %p.\n", hr, face, res );
                    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                        IUnknown_Release( (IUnknown *)face );
                    face = (void *)0xdeadbeef;
                    hr = avt->head.QueryInterface( app0, &IID_pinterface_IMap_Object_Object_t, &face );
                    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef && face != res,
                        "Application pinterface IMap QI hr %#lx face %p.\n", hr, face );
                    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                        IUnknown_Release( (IUnknown *)face );
                    face = (void *)0xdeadbeef;
                    hr = avt->head.QueryInterface( app0, &IID_pinterface_IMapView_HSTRING_IInspectable_t, &face );
                    ok( hr == E_NOINTERFACE && face == NULL,
                        "Application pinterface IMapView QI hr %#lx face %p.\n", hr, face );
                    face = (void *)0xdeadbeef;
                    hr = avt->head.QueryInterface( app0, &IID_IMap_2_HSTRING_IInspectable_t, &face );
                    ok( hr == E_NOINTERFACE && face == NULL,
                        "Application IMap QI hr %#lx face %p.\n", hr, face );
                    face = (void *)0xdeadbeef;
                    hr = avt->head.QueryInterface( app0, &IID_IMapView_2_HSTRING_IInspectable_t, &face );
                    ok( hr == E_NOINTERFACE && face == NULL,
                        "Application IMapView QI hr %#lx face %p.\n", hr, face );
                }

                /* Custom GetIids stays E_NOTIMPL, RCN/TL preserved. */
                count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
                hr = avt->head.GetIids( app0, &count, &iids );
                ok( hr == E_NOTIMPL, "Application GetIids hr %#lx.\n", hr );
                rcn = NULL;
                hr = avt->head.GetRuntimeClassName( app0, &rcn );
                rcnraw = rcn ? WindowsGetStringRawBuffer( rcn, NULL ) : NULL;
                ok( hr == S_OK && rcnraw && !wcscmp( rcnraw, L"Windows.UI.Xaml.Application" ),
                    "Application RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( rcnraw ) );
                if (rcn) WindowsDeleteString( rcn );
                level = (TrustLevel)-1;
                hr = avt->head.GetTrustLevel( app0, &level );
                ok( hr == S_OK && level == BaseTrust, "Application TL hr %#lx level %d.\n", hr, level );
                hr = avt->head.GetTrustLevel( app0, NULL );
                ok( hr == E_POINTER, "Application TL null-out hr %#lx.\n", hr );

                /* Custom dynamic refcount (not fixed 2/1). */
                add1 = avt->head.AddRef( app0 );
                add2 = avt->head.AddRef( app0 );
                rel1 = avt->head.Release( app0 );
                rel2 = avt->head.Release( app0 );
                ok( add2 == add1 + 1 && rel1 == add1 && rel2 == add1 - 1,
                    "Application dynamic refs %lu/%lu/%lu/%lu.\n", add1, add2, rel1, rel2 );

                /* ms and overrides faces: inner QI faces, GetIids/RCN/TL quirks. */
                msface = ovface = (void *)0xdeadbeef;
                hr = avt->head.QueryInterface( app0, &IID_IApplication_WinUI3_t, &msface );
                ok( hr == S_OK && msface != NULL && msface != (void *)0xdeadbeef && msface != app0,
                    "Application ms face QI hr %#lx ms %p.\n", hr, msface );
                face = (void *)0xdeadbeef;
                hr = avt->head.QueryInterface( app0, &IID_IApplicationOverrides_UWP_t, &ovface );
                ok( hr == S_OK && ovface != NULL && ovface != (void *)0xdeadbeef &&
                    ovface != app0 && ovface != msface,
                    "Application overrides face QI hr %#lx ov %p.\n", hr, ovface );

                if (msface && msface != (void *)0xdeadbeef)
                {
                    mvt = *(const struct test_common_vtbl * const *)msface;
                    face = (void *)0xdeadbeef;
                    hr = mvt->QueryInterface( msface, &IID_IApplication_WinUI3_t, &face );
                    ok( hr == S_OK && face == msface, "ms face self QI hr %#lx face %p.\n", hr, face );
                    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                        IUnknown_Release( (IUnknown *)face );
                    face = (void *)0xdeadbeef;
                    hr = mvt->QueryInterface( msface, &IID_IUnknown, &face );
                    ok( hr == S_OK && face == app0, "ms face IUnknown hr %#lx face %p app %p.\n",
                        hr, face, app0 );
                    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                        IUnknown_Release( (IUnknown *)face );
                    face = (void *)0xdeadbeef;
                    hr = mvt->QueryInterface( msface, &bogus_app_iid, &face );
                    ok( hr == E_NOINTERFACE && face == NULL, "ms face bogus hr %#lx face %p.\n",
                        hr, face );
                    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
                    hr = mvt->GetIids( msface, &count, &iids );
                    ok( hr == E_NOTIMPL, "ms face GetIids hr %#lx.\n", hr );
                    rcn = NULL;
                    hr = mvt->GetRuntimeClassName( msface, &rcn );
                    rcnraw = rcn ? WindowsGetStringRawBuffer( rcn, NULL ) : NULL;
                    ok( hr == S_OK && rcnraw && !wcscmp( rcnraw, L"Microsoft.UI.Xaml.Application" ),
                        "ms face RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( rcnraw ) );
                    if (rcn) WindowsDeleteString( rcn );
                    level = (TrustLevel)-1;
                    hr = mvt->GetTrustLevel( msface, &level );
                    ok( hr == S_OK && level == BaseTrust, "ms face TL hr %#lx level %d.\n", hr, level );
                    IUnknown_Release( (IUnknown *)msface );
                }

                if (ovface && ovface != (void *)0xdeadbeef)
                {
                    outvt = *(const struct test_common_vtbl * const *)ovface;
                    face = (void *)0xdeadbeef;
                    hr = outvt->QueryInterface( ovface, &IID_IApplicationOverrides_UWP_t, &face );
                    ok( hr == S_OK && face == ovface, "overrides self QI hr %#lx face %p.\n", hr, face );
                    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                        IUnknown_Release( (IUnknown *)face );
                    inner_unk = (void *)0xdeadbeef;
                    hr = outvt->QueryInterface( ovface, &IID_IUnknown, &inner_unk );
                    ok( hr == S_OK && inner_unk != NULL && inner_unk != (void *)0xdeadbeef &&
                        inner_unk != ovface && inner_unk != app0 && inner_unk != msface,
                        "overrides IUnknown->inner hr %#lx inner %p.\n", hr, inner_unk );
                    if (SUCCEEDED( hr ) && inner_unk && inner_unk != (void *)0xdeadbeef)
                        IUnknown_Release( (IUnknown *)inner_unk );
                    face = (void *)0xdeadbeef;
                    hr = outvt->QueryInterface( ovface, &IID_IApplication_WinUI_t, &face );
                    ok( hr == S_OK && face == inner_unk,
                        "overrides IApplication outerless->inner hr %#lx face %p inner %p.\n",
                        hr, face, inner_unk );
                    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                        IUnknown_Release( (IUnknown *)face );
                    face = (void *)0xdeadbeef;
                    hr = outvt->QueryInterface( ovface, &IID_IApplication_WinUI3_t, &face );
                    ok( hr == S_OK && face == msface, "overrides WinUI3->ms hr %#lx face %p.\n",
                        hr, face );
                    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                        IUnknown_Release( (IUnknown *)face );
                    face = (void *)0xdeadbeef;
                    hr = outvt->QueryInterface( ovface, &IID_IReferenceTracker_wine, &face );
                    ok( hr == E_NOINTERFACE && face == NULL, "overrides tracker inner decline hr %#lx face %p.\n",
                        hr, face );
                    face = (void *)0xdeadbeef;
                    hr = outvt->QueryInterface( ovface, &IID_IPropertySet_t, &face );
                    ok( hr == E_NOINTERFACE && face == NULL, "overrides IPropertySet inner decline hr %#lx face %p.\n",
                        hr, face );
                    face = (void *)0xdeadbeef;
                    hr = outvt->QueryInterface( ovface, &IID_pinterface_IMap_Object_Object_t, &face );
                    ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
                        "overrides pinterface IMap inner arm hr %#lx face %p.\n", hr, face );
                    if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                        IUnknown_Release( (IUnknown *)face );
                    face = (void *)0xdeadbeef;
                    hr = outvt->QueryInterface( ovface, &bogus_app_iid, &face );
                    ok( hr == E_NOINTERFACE && face == NULL, "overrides bogus hr %#lx face %p.\n",
                        hr, face );
                    prov = (void *)0xdeadbeef;
                    hr = outvt->QueryInterface( ovface, &test_iid_metadata, &prov );
                    ok( hr == S_OK && prov != NULL && prov != (void *)0xdeadbeef && prov != inner_unk,
                        "overrides metadata provider QI hr %#lx prov %p.\n", hr, prov );
                    if (SUCCEEDED( hr ) && prov && prov != (void *)0xdeadbeef)
                        IUnknown_Release( (IUnknown *)prov );
                    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
                    hr = outvt->GetIids( ovface, &count, &iids );
                    ok( hr == E_NOTIMPL, "overrides GetIids hr %#lx.\n", hr );
                    rcn = NULL;
                    hr = outvt->GetRuntimeClassName( ovface, &rcn );
                    rcnraw = rcn ? WindowsGetStringRawBuffer( rcn, NULL ) : NULL;
                    ok( hr == S_OK && rcnraw && !wcscmp( rcnraw, L"Windows.UI.Xaml.Application" ),
                        "overrides RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( rcnraw ) );
                    if (rcn) WindowsDeleteString( rcn );
                    level = (TrustLevel)-1;
                    hr = outvt->GetTrustLevel( ovface, &level );
                    ok( hr == S_OK && level == BaseTrust, "overrides TL hr %#lx level %d.\n", hr, level );
                    IUnknown_Release( (IUnknown *)ovface );
                }
                if (res) IUnknown_Release( (IUnknown *)res );
            }
        }
        if (app0) IUnknown_Release( (IUnknown *)app0 );

        /* Outer aggregation: CreateInstance(outer, inner, instance).  App
         * AddRef/Release delegate to outer; QI forwards non-allowlisted IIDs
         * to outer; inner face keeps custom outer-aware canonical routing. */
        appfac = NULL;
        hr = ftvt->QueryInterface( factory, &IID_IApplicationFactory_WinUI_t, &appfac );
        ok( hr == S_OK && appfac != NULL && appfac != (void *)0xdeadbeef,
            "ApplicationFactory face QI hr %#lx appfac %p.\n", hr, appfac );
        if (SUCCEEDED( hr ) && appfac)
        {
            memset( &outer, 0, sizeof(outer) );
            outer.IInspectable_iface.lpVtbl = (const IInspectableVtbl *)&test_agg_outer_vtbl;
            outer.ref = 1;
            afvt = *(const struct test_app_factory_vtbl * const *)appfac;
            inner_p = inst2 = (void *)0xdeadbeef;
            hr = afvt->CreateInstance( appfac, &outer.IInspectable_iface,
                                       (IInspectable **)&inner_p, &inst2 );
            ok( hr == S_OK && inner_p != NULL && inner_p != (void *)0xdeadbeef &&
                inst2 != NULL && inst2 != (void *)0xdeadbeef && inner_p != inst2,
                "Application outer CreateInstance hr %#lx inner %p inst %p.\n",
                hr, inner_p, inst2 );

            if (SUCCEEDED( hr ) && inner_p && inst2 &&
                inner_p != (void *)0xdeadbeef && inst2 != (void *)0xdeadbeef)
            {
                ivt = *(const struct test_app_vtbl * const *)inner_p;
                avt = *(const struct test_app_vtbl * const *)inst2;

                qi_before = outer.qi_cnt;
                face = (void *)0xdeadbeef;
                hr = avt->head.QueryInterface( inst2, &IID_test_agg_outer_only, &face );
                ok( hr == S_OK && face == (void *)&outer.IInspectable_iface &&
                    outer.qi_cnt == qi_before + 1,
                    "outer forward QI hr %#lx face %p qi %u.\n", hr, face, outer.qi_cnt - qi_before );
                if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                    IUnknown_Release( (IUnknown *)face );

                qi_before = outer.qi_cnt;
                face = (void *)0xdeadbeef;
                hr = avt->head.QueryInterface( inst2, &bogus_app_iid, &face );
                ok( hr == E_NOINTERFACE && face == NULL && outer.qi_cnt == qi_before + 1,
                    "outer forward bogus hr %#lx face %p qi %u.\n", hr, face, outer.qi_cnt - qi_before );

                qi_before = outer.qi_cnt;
                ms2 = (void *)0xdeadbeef;
                hr = avt->head.QueryInterface( inst2, &IID_IApplication_WinUI3_t, &ms2 );
                ok( hr == S_OK && ms2 != NULL && ms2 != (void *)0xdeadbeef && ms2 != inst2 &&
                    outer.qi_cnt == qi_before,
                    "outer allowlist WinUI3 QI hr %#lx ms %p qi %u.\n", hr, ms2, outer.qi_cnt - qi_before );
                if (SUCCEEDED( hr ) && ms2 && ms2 != (void *)0xdeadbeef)
                    IUnknown_Release( (IUnknown *)ms2 );

                qi_before = outer.qi_cnt;
                face = (void *)0xdeadbeef;
                hr = avt->head.QueryInterface( inst2, &IID_IApplication_WinUI_t, &face );
                ok( hr == S_OK && face == inst2 && outer.qi_cnt == qi_before,
                    "outer allowlist IApplication QI hr %#lx face %p qi %u.\n",
                    hr, face, outer.qi_cnt - qi_before );
                if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                    IUnknown_Release( (IUnknown *)face );

                /* App AddRef/Release delegate to outer counters. */
                add_before = outer.addref_cnt;
                add1 = avt->head.AddRef( inst2 );
                ok( outer.addref_cnt == add_before + 1,
                    "outer delegation AddRef cnt %u -> %u ret %lu.\n",
                    add_before, outer.addref_cnt, add1 );
                rel_before = outer.release_cnt;
                rel1 = avt->head.Release( inst2 );
                ok( outer.release_cnt == rel_before + 1 && rel1 == add1 - 1,
                    "outer delegation Release cnt %u -> %u ret %lu add %lu.\n",
                    rel_before, outer.release_cnt, rel1, add1 );

                /* Inner face custom outer-aware routing. */
                face = (void *)0xdeadbeef;
                hr = ivt->head.QueryInterface( inner_p, &IID_IUnknown, &face );
                ok( hr == S_OK && face == inner_p,
                    "inner outer IUnknown QI hr %#lx face %p inner %p.\n", hr, face, inner_p );
                if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                    IUnknown_Release( (IUnknown *)face );
                face = (void *)0xdeadbeef;
                hr = ivt->head.QueryInterface( inner_p, &IID_IApplication_WinUI_t, &face );
                ok( hr == S_OK && face == inst2,
                    "inner outer IApplication QI hr %#lx face %p inst %p.\n", hr, face, inst2 );
                if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                    IUnknown_Release( (IUnknown *)face );
                ms3 = (void *)0xdeadbeef;
                hr = ivt->head.QueryInterface( inner_p, &IID_IApplication_WinUI3_t, &ms3 );
                ok( hr == S_OK && ms3 != NULL && ms3 != (void *)0xdeadbeef && ms3 != inner_p &&
                    ms3 != inst2, "inner WinUI3 QI hr %#lx ms %p.\n", hr, ms3 );
                if (SUCCEEDED( hr ) && ms3 && ms3 != (void *)0xdeadbeef)
                    IUnknown_Release( (IUnknown *)ms3 );
                ov3 = (void *)0xdeadbeef;
                hr = ivt->head.QueryInterface( inner_p, &IID_IApplicationOverrides_UWP_t, &ov3 );
                ok( hr == S_OK && ov3 != NULL && ov3 != (void *)0xdeadbeef && ov3 != inner_p &&
                    ov3 != inst2, "inner overrides QI hr %#lx ov %p.\n", hr, ov3 );
                if (SUCCEEDED( hr ) && ov3 && ov3 != (void *)0xdeadbeef)
                    IUnknown_Release( (IUnknown *)ov3 );
                face = (void *)0xdeadbeef;
                hr = ivt->head.QueryInterface( inner_p, &IID_IReferenceTracker_wine, &face );
                ok( hr == E_NOINTERFACE && face == NULL, "inner tracker decline hr %#lx face %p.\n",
                    hr, face );
                face = (void *)0xdeadbeef;
                hr = ivt->head.QueryInterface( inner_p, &IID_IPropertySet_t, &face );
                ok( hr == E_NOINTERFACE && face == NULL, "inner IPropertySet decline hr %#lx face %p.\n",
                    hr, face );
                face = (void *)0xdeadbeef;
                hr = ivt->head.QueryInterface( inner_p, &bogus_app_iid, &face );
                ok( hr == E_NOINTERFACE && face == NULL, "inner bogus hr %#lx face %p.\n", hr, face );

                IUnknown_Release( (IUnknown *)inner_p );
                IUnknown_Release( (IUnknown *)inst2 );
            }
            IUnknown_Release( (IUnknown *)appfac );
        }
        IActivationFactory_Release( factory );
    }

    /* The factory's embedded IFrameworkViewSource face keeps the legacy
     * custom arms/refslot (dedicated factory_view_source_vtbl). */
    str = NULL;
    hr = WindowsCreateString( L"Windows.UI.Xaml.Application",
                              wcslen( L"Windows.UI.Xaml.Application" ), &str );
    factory = NULL;
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory != NULL, "Application factory reopen hr %#lx.\n", hr );
    if (factory && hr == S_OK)
    {
        ftvt = *(const struct test_common_vtbl * const *)factory;
        src = (void *)0xdeadbeef;
        hr = ftvt->QueryInterface( factory, &IID_IFrameworkViewSource_t, &src );
        ok( hr == S_OK && src != NULL && src != (void *)0xdeadbeef,
            "factory embedded view source QI hr %#lx src %p.\n", hr, src );
        if (SUCCEEDED( hr ) && src && src != (void *)0xdeadbeef)
        {
            svt = *(const struct test_view_source_vtbl * const *)src;
            add1 = svt->AddRef( src );
            rel1 = svt->Release( src );
            ok( add1 == rel1 + 1, "embedded source legacy refs %lu/%lu.\n", add1, rel1 );
            face = (void *)0xdeadbeef;
            hr = svt->QueryInterface( src, &IID_IReferenceTracker_wine, &face );
            ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
                "embedded source tracker arm hr %#lx face %p.\n", hr, face );
            if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef)
                IUnknown_Release( (IUnknown *)face );
            face = (void *)0xdeadbeef;
            hr = svt->QueryInterface( src, &bogus_app_iid, &face );
            ok( hr == E_NOINTERFACE && face == NULL, "embedded source bogus hr %#lx face %p.\n",
                hr, face );
            /* Balance the QI AddRef held by the factory arm. */
            IUnknown_Release( (IUnknown *)src );
        }
        IActivationFactory_Release( factory );
    }
}

static void test_WinrtCoreFramePageQi(void)
{
    static const GUID IID_IFrame_UWP_t =
        { 0x68ea500b, 0x3fe9, 0x4735, { 0xb6, 0xa0, 0xe7, 0x60, 0x19, 0x33, 0xb0, 0x89 } };
    static const GUID IID_INavigate_UWP_t =
        { 0xbf2195a9, 0xf4ea, 0x4336, { 0x97, 0x7c, 0xf8, 0xfc, 0xf7, 0x8b, 0x0d, 0x9e } };
    static const GUID IID_IDependencyObject_UWP_t =
        { 0x5c526665, 0xf60e, 0x4912, { 0xaf, 0x59, 0x5f, 0xe0, 0x68, 0x0f, 0x08, 0x9d } };
    static const GUID IID_IDependencyObject_WinUI_t =
        { 0xe7beaee7, 0x160e, 0x50f7, { 0x87, 0x89, 0xd6, 0x34, 0x63, 0xf9, 0x79, 0xfa } };
    static const GUID IID_IWeakReferenceSource_t =
        { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID IID_IWeakReference_t =
        { 0x00000037, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
    static const GUID IID_IReferenceTrackerTarget_t =
        { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
    static const GUID IID_IDCompositionVisual_t =
        { 0x4d93059d, 0x097b, 0x4651, { 0x9a, 0x60, 0xf0, 0xf2, 0x51, 0x16, 0xe2, 0xf3 } };
    static const GUID IID_IDCompositionVisual2_t =
        { 0xe8de1639, 0x4331, 0x4b26, { 0xbc, 0x5f, 0x6a, 0x32, 0x1d, 0x34, 0x7a, 0x85 } };
    static const GUID bogus_app_iid =
        { 0x7c2a5d14, 0x9e88, 0x4b37, { 0x95, 0x60, 0xd4, 0x1a, 0x2f, 0x0e, 0x73, 0xc9 } };
    struct test_fp_head
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetIids)( void *, ULONG *, IID ** );
        HRESULT (WINAPI *GetRuntimeClassName)( void *, HSTRING * );
        HRESULT (WINAPI *GetTrustLevel)( void *, TrustLevel * );
    };
    struct test_fp_ws_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *GetWeakReference)( void *, void ** );
    };
    struct test_fp_wr_vtbl
    {
        HRESULT (WINAPI *QueryInterface)( void *, REFIID, void ** );
        ULONG (WINAPI *AddRef)( void * );
        ULONG (WINAPI *Release)( void * );
        HRESULT (WINAPI *Resolve)( void *, REFIID, void ** );
    };
    typedef void * (WINAPI *p_frame_helper_fn)( UINT32 );
    typedef void * (WINAPI *p_void_fn)( void );
    HMODULE hmod = GetModuleHandleW( L"windows.ui.xaml.dll" );
    p_frame_helper_fn p_helper;
    p_void_fn p_frame_hook, p_page_hook, p_token_hook;
    void *frame = NULL, *page = NULL, *page2 = NULL, *token = NULL;
    void *face = NULL, *dep = NULL, *dep2 = NULL, *ws = NULL, *wr = NULL, *resolved = NULL;
    const struct test_fp_head *hvt = NULL, *dvt = NULL;
    const struct test_fp_ws_vtbl *wsvt = NULL;
    const struct test_fp_wr_vtbl *wrvt = NULL;
    const void *vtbl;
    ULONG add1, add2, rel1, rel2, count;
    IID *iids;
    HSTRING name;
    const WCHAR *raw;
    TrustLevel level;
    HRESULT hr;

    ok( !!hmod, "no windows.ui.xaml module\n" );
    if (!hmod) return;
    p_helper = (p_frame_helper_fn)GetProcAddress( hmod, "uwp_test_xaml_frame_helper" );
    ok( !!p_helper, "uwp_test_xaml_frame_helper not exported\n" );
    p_frame_hook = (p_void_fn)GetProcAddress( hmod, "uwp_test_frame_factory" );
    p_page_hook = (p_void_fn)GetProcAddress( hmod, "uwp_test_page_factory" );
    p_token_hook = (p_void_fn)GetProcAddress( hmod, "uwp_test_xaml_dp_token" );
    ok( !!p_frame_hook && !!p_page_hook && !!p_token_hook,
        "frame/page/token hooks %p/%p/%p.\n", (void *)p_frame_hook, (void *)p_page_hook,
        (void *)p_token_hook );
    if (!p_helper) return;

    /* ---- Frame instance: FLAT|AGILE dynamic core, frozen layout ---- */
    frame = p_helper( 0 );
    ok( frame != NULL, "frame helper NULL.\n" );
    if (frame)
    {
        static const GUID *served[] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject,
            &IID_IFrame_UWP_t, &IID_INavigate_UWP_t,
        };
        unsigned int i;

        hvt = *(const struct test_fp_head * const *)frame;
        ok( hvt && hvt->QueryInterface && hvt->AddRef && hvt->Release &&
            hvt->GetIids && hvt->GetRuntimeClassName && hvt->GetTrustLevel,
            "frame head vtbl %p.\n", (void *)hvt );
        vtbl = *(const void * const **)frame;
        ok( vtbl && ((const void * const *)vtbl)[0] && ((const void * const *)vtbl)[1] &&
            ((const void * const *)vtbl)[2] && ((const void * const *)vtbl)[3] &&
            ((const void * const *)vtbl)[4] && ((const void * const *)vtbl)[5],
            "frame head slot map %p.\n", vtbl );
        if (!hvt || !hvt->QueryInterface) goto frame_done;

        for (i = 0; i < ARRAY_SIZE(served); i++)
        {
            face = (void *)0xdeadbeef;
            hr = hvt->QueryInterface( frame, served[i], &face );
            ok( hr == S_OK && face == frame, "frame arm %u hr %#lx face %p.\n", i, hr, face );
            if (SUCCEEDED( hr ) && face == frame) hvt->Release( face );
        }
        face = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( frame, &IID_IReferenceTracker_wine, &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
            "frame tracker arm hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
        face = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( frame, &IID_IReferenceTrackerTarget_t, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "frame tracker target hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( frame, &IID_IWeakReferenceSource_t, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "frame weak source reject hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( frame, &IID_IMarshal, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "frame marshal reject hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( frame, &bogus_app_iid, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "frame bogus hr %#lx face %p.\n", hr, face );
        hr = hvt->QueryInterface( frame, &IID_IUnknown, NULL );
        ok( hr == E_POINTER, "frame null-out hr %#lx.\n", hr );

        face = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( frame, &IID_IDCompositionVisual_t, &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
            "frame visual arm hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
        face = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( frame, &IID_IDCompositionVisual2_t, &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
            "frame visual2 arm hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );

        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = hvt->GetIids( frame, &count, &iids );
        ok( hr == S_OK && count == 0 && iids == NULL, "frame GetIids hr %#lx cnt %lu.\n", hr, count );
        name = NULL;
        hr = hvt->GetRuntimeClassName( frame, &name );
        raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
        ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Controls.Frame" ),
            "frame RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( raw ) );
        if (name) WindowsDeleteString( name );
        level = 0xdeadbeef;
        hr = hvt->GetTrustLevel( frame, &level );
        ok( hr == S_OK && level == BaseTrust, "frame TL hr %#lx lvl %d.\n", hr, level );

        /* DependencyObject helper face keeps its raw vtbl-pointer slot. */
        dep = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( frame, &IID_IDependencyObject_UWP_t, &dep );
        ok( hr == S_OK && dep != NULL && dep != (void *)0xdeadbeef && dep != frame,
            "frame depobj QI hr %#lx dep %p.\n", hr, dep );
        if (SUCCEEDED( hr ) && dep && dep != (void *)0xdeadbeef)
        {
            dep2 = (void *)0xdeadbeef;
            hr = hvt->QueryInterface( frame, &IID_IDependencyObject_WinUI_t, &dep2 );
            ok( hr == S_OK && dep2 == dep, "frame depobj WinUI alias hr %#lx dep %p.\n", hr, dep );
            if (SUCCEEDED( hr ) && dep2 == dep)
            {
                dvt = *(const struct test_fp_head * const *)dep;
                ok( dvt && dvt->QueryInterface && dvt->AddRef && dvt->Release &&
                    dvt->GetIids && dvt->GetRuntimeClassName && dvt->GetTrustLevel,
                    "frame depobj vtbl %p.\n", (void *)dvt );
                vtbl = *(const void * const **)dep;
                ok( vtbl && ((const void * const *)vtbl)[5] && ((const void * const *)vtbl)[13],
                    "frame depobj slot map %p.\n", vtbl );
                if (dvt && dvt->Release)
                {
                    face = (void *)0xdeadbeef;
                    hr = dvt->QueryInterface( dep, &IID_IUnknown, &face );
                    ok( hr == S_OK && face == frame, "frame depobj->IUnknown hr %#lx face %p.\n", hr, face );
                    if (SUCCEEDED( hr ) && face) hvt->Release( face );
                    add1 = dvt->AddRef( dep );
                    rel1 = dvt->Release( dep );
                    ok( add1 == rel1 + 1, "frame depobj shared refs %lu/%lu.\n", add1, rel1 );
                    count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
                    hr = dvt->GetIids( dep, &count, &iids );
                    ok( hr == S_OK && count == 0 && iids == NULL,
                        "frame depobj GetIids hr %#lx cnt %lu.\n", hr, count );
                    name = NULL;
                    hr = dvt->GetRuntimeClassName( dep, &name );
                    raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
                    ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Controls.Frame" ),
                        "frame depobj RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( raw ) );
                    if (name) WindowsDeleteString( name );
                    level = 0xdeadbeef;
                    hr = dvt->GetTrustLevel( dep, &level );
                    ok( hr == S_OK && level == BaseTrust, "frame depobj TL hr %#lx lvl %d.\n", hr, level );
                }
                dvt->Release( dep2 );
            }
            dvt = *(const struct test_fp_head * const *)dep;
            if (dvt && dvt->Release) dvt->Release( dep );
        }

        /* refcount contract: dynamic refs 1, balanced AddRef/Release. */
        add1 = hvt->AddRef( frame );
        add2 = hvt->AddRef( frame );
        rel1 = hvt->Release( frame );
        rel2 = hvt->Release( frame );
        ok( add1 == 2 && add2 == 3 && rel1 == 2 && rel2 == 1,
            "frame refs %lu/%lu/%lu/%lu.\n", add1, add2, rel1, rel2 );
    }
frame_done:
    if (frame)
    {
        hvt = *(const struct test_fp_head * const *)frame;
        if (hvt && hvt->Release) hvt->Release( frame );
    }

    /* ---- Page instance: frozen layout + flat core + weak helpers ---- */
    page = p_helper( 1 );
    ok( page != NULL, "page helper NULL.\n" );
    if (page)
    {
        static const GUID *served[] =
        {
            &IID_IUnknown, &IID_IInspectable, &IID_IAgileObject,
            &IID_IFrame_UWP_t, &IID_INavigate_UWP_t,
        };
        unsigned int i;

        hvt = *(const struct test_fp_head * const *)page;
        ok( hvt && hvt->QueryInterface && hvt->AddRef && hvt->Release &&
            hvt->GetIids && hvt->GetRuntimeClassName && hvt->GetTrustLevel,
            "page head vtbl %p.\n", (void *)hvt );
        vtbl = *(const void * const **)page;
        ok( vtbl && ((const void * const *)vtbl)[0] && ((const void * const *)vtbl)[1] &&
            ((const void * const *)vtbl)[2] && ((const void * const *)vtbl)[3] &&
            ((const void * const *)vtbl)[4] && ((const void * const *)vtbl)[5],
            "page head slot map %p.\n", vtbl );
        if (!hvt || !hvt->QueryInterface) goto page_done;

        for (i = 0; i < ARRAY_SIZE(served); i++)
        {
            face = (void *)0xdeadbeef;
            hr = hvt->QueryInterface( page, served[i], &face );
            ok( hr == S_OK && face == page, "page arm %u hr %#lx face %p.\n", i, hr, face );
            if (SUCCEEDED( hr ) && face == page) hvt->Release( face );
        }
        face = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( page, &IID_IReferenceTracker_wine, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "page tracker reject hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( page, &IID_IReferenceTrackerTarget_t, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "page tracker target hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( page, &IID_IMarshal, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "page marshal reject hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( page, &IID_IWeakReference_t, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "page weakref reject hr %#lx face %p.\n", hr, face );
        face = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( page, &bogus_app_iid, &face );
        ok( hr == E_NOINTERFACE && face == NULL, "page bogus hr %#lx face %p.\n", hr, face );
        hr = hvt->QueryInterface( page, &IID_IUnknown, NULL );
        ok( hr == E_POINTER, "page null-out hr %#lx.\n", hr );

        face = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( page, &IID_IDCompositionVisual_t, &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
            "page visual arm hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );
        face = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( page, &IID_IDCompositionVisual2_t, &face );
        ok( hr == S_OK && face != NULL && face != (void *)0xdeadbeef,
            "page visual2 arm hr %#lx face %p.\n", hr, face );
        if (SUCCEEDED( hr ) && face && face != (void *)0xdeadbeef) IUnknown_Release( (IUnknown *)face );

        count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
        hr = hvt->GetIids( page, &count, &iids );
        ok( hr == S_OK && count == 0 && iids == NULL, "page GetIids hr %#lx cnt %lu.\n", hr, count );
        name = NULL;
        hr = hvt->GetRuntimeClassName( page, &name );
        raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
        ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Controls.Page" ),
            "page RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( raw ) );
        if (name) WindowsDeleteString( name );
        level = 0xdeadbeef;
        hr = hvt->GetTrustLevel( page, &level );
        ok( hr == S_OK && level == BaseTrust, "page TL hr %#lx lvl %d.\n", hr, level );

        dep = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( page, &IID_IDependencyObject_UWP_t, &dep );
        ok( hr == S_OK && dep != NULL && dep != (void *)0xdeadbeef && dep != page,
            "page depobj QI hr %#lx dep %p.\n", hr, dep );
        if (SUCCEEDED( hr ) && dep && dep != (void *)0xdeadbeef)
        {
            dvt = *(const struct test_fp_head * const *)dep;
            ok( dvt && dvt->QueryInterface && dvt->AddRef && dvt->Release &&
                dvt->GetIids && dvt->GetRuntimeClassName && dvt->GetTrustLevel,
                "page depobj vtbl %p.\n", (void *)dvt );
            if (dvt && dvt->QueryInterface)
            {
                dep2 = (void *)0xdeadbeef;
                hr = dvt->QueryInterface( dep, &IID_IDependencyObject_WinUI_t, &dep2 );
                ok( hr == S_OK && dep2 == dep, "page depobj WinUI alias hr %#lx dep %p.\n", hr, dep );
                if (SUCCEEDED( hr ) && dep2 == dep)
                {
                    face = (void *)0xdeadbeef;
                    hr = dvt->QueryInterface( dep, &IID_IUnknown, &face );
                    ok( hr == S_OK && face == page, "page depobj->IUnknown hr %#lx face %p.\n", hr, face );
                    if (SUCCEEDED( hr ) && face) hvt->Release( face );
                }
                add1 = dvt->AddRef( dep );
                rel1 = dvt->Release( dep );
                ok( add1 == rel1 + 1, "page depobj shared refs %lu/%lu.\n", add1, rel1 );
                count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
                hr = dvt->GetIids( dep, &count, &iids );
                ok( hr == S_OK && count == 0 && iids == NULL,
                    "page depobj GetIids hr %#lx cnt %lu.\n", hr, count );
                name = NULL;
                hr = dvt->GetRuntimeClassName( dep, &name );
                raw = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
                ok( hr == S_OK && raw && !wcscmp( raw, L"Windows.UI.Xaml.Controls.Page" ),
                    "page depobj RCN hr %#lx raw %s.\n", hr, wine_dbgstr_w( raw ) );
                if (name) WindowsDeleteString( name );
                level = 0xdeadbeef;
                hr = dvt->GetTrustLevel( dep, &level );
                ok( hr == S_OK && level == BaseTrust, "page depobj TL hr %#lx lvl %d.\n", hr, level );
            }
            if (dep2 && dep2 == dep) dvt->Release( dep2 );
            dvt->Release( dep );
        }

        /* Weak-source helper face (page_ws) shares the page core refcount. */
        ws = (void *)0xdeadbeef;
        hr = hvt->QueryInterface( page, &IID_IWeakReferenceSource_t, &ws );
        ok( hr == S_OK && ws != NULL && ws != (void *)0xdeadbeef && ws != page,
            "page weak source QI hr %#lx ws %p.\n", hr, ws );
        if (SUCCEEDED( hr ) && ws && ws != (void *)0xdeadbeef)
        {
            wsvt = *(const struct test_fp_ws_vtbl * const *)ws;
            ok( wsvt && wsvt->QueryInterface && wsvt->AddRef &&
                wsvt->Release && wsvt->GetWeakReference,
                "page ws vtbl %p.\n", (void *)wsvt );
            vtbl = *(const void * const **)ws;
            ok( vtbl && ((const void * const *)vtbl)[3],
                "page ws slot map %p.\n", vtbl );
            if (wsvt && wsvt->QueryInterface)
            {
                face = (void *)0xdeadbeef;
                hr = wsvt->QueryInterface( ws, &IID_IUnknown, &face );
                ok( hr == S_OK && face == page, "page ws->IUnknown hr %#lx face %p.\n", hr, face );
                if (SUCCEEDED( hr ) && face) hvt->Release( face );
                face = (void *)0xdeadbeef;
                hr = wsvt->QueryInterface( ws, &bogus_app_iid, &face );
                ok( hr == E_NOINTERFACE && face == NULL, "page ws bogus hr %#lx face %p.\n", hr, face );
                add1 = wsvt->AddRef( ws );
                rel1 = wsvt->Release( ws );
                ok( add1 == rel1 + 1, "page ws shared refs %lu/%lu.\n", add1, rel1 );

                wr = NULL;
                hr = wsvt->GetWeakReference( ws, &wr );
                ok( hr == S_OK && wr != NULL && wr != page && wr != ws,
                    "page ws GetWeakReference hr %#lx wr %p.\n", hr, wr );
                if (SUCCEEDED( hr ) && wr)
                {
                    wrvt = *(const struct test_fp_wr_vtbl * const *)wr;
                    ok( wrvt && wrvt->QueryInterface && wrvt->AddRef &&
                        wrvt->Release && wrvt->Resolve,
                        "page wr vtbl %p.\n", (void *)wrvt );
                    vtbl = *(const void * const **)wr;
                    ok( vtbl && ((const void * const *)vtbl)[3],
                        "page wr slot map %p.\n", vtbl );
                    if (wrvt && wrvt->QueryInterface && wrvt->Resolve)
                    {
                        static const GUID *warm[] = { &IID_IUnknown, &IID_IWeakReference_t };
                        unsigned int k;
                        for (k = 0; k < ARRAY_SIZE(warm); k++)
                        {
                            face = (void *)0xdeadbeef;
                            hr = wrvt->QueryInterface( wr, warm[k], &face );
                            ok( hr == S_OK && face == wr, "page wr arm %u hr %#lx face %p.\n",
                                k, hr, face );
                            if (SUCCEEDED( hr ) && face == wr) wrvt->Release( face );
                        }
                        face = (void *)0xdeadbeef;
                        hr = wrvt->QueryInterface( wr, &bogus_app_iid, &face );
                        ok( hr == E_NOINTERFACE && face == NULL, "page wr bogus hr %#lx face %p.\n",
                            hr, face );

                        resolved = (void *)0xdeadbeef;
                        hr = wrvt->Resolve( wr, &IID_IInspectable, &resolved );
                        ok( hr == S_OK && resolved == page,
                            "page wr Resolve IInspectable hr %#lx res %p.\n", hr, resolved );
                        if (SUCCEEDED( hr ) && resolved && resolved != (void *)0xdeadbeef)
                            hvt->Release( resolved );
                        resolved = (void *)0xdeadbeef;
                        hr = wrvt->Resolve( wr, &IID_IFrame_UWP_t, &resolved );
                        ok( hr == S_OK && resolved == page,
                            "page wr Resolve Frame hr %#lx res %p.\n", hr, resolved );
                        if (SUCCEEDED( hr ) && resolved && resolved != (void *)0xdeadbeef)
                            hvt->Release( resolved );
                        resolved = (void *)0xdeadbeef;
                        hr = wrvt->Resolve( wr, &IID_IWeakReferenceSource_t, &resolved );
                        ok( hr == S_OK && resolved == ws,
                            "page wr Resolve weak source hr %#lx res %p.\n", hr, resolved );
                        if (SUCCEEDED( hr ) && resolved && resolved != (void *)0xdeadbeef)
                            wsvt->Release( resolved );
                        resolved = (void *)0xdeadbeef;
                        hr = wrvt->Resolve( wr, &bogus_app_iid, &resolved );
                        ok( hr == E_NOINTERFACE && resolved == NULL,
                            "page wr Resolve bogus hr %#lx res %p.\n", hr, resolved );
                    }
                    wrvt->Release( wr );
                }
            }
            wsvt->Release( ws );
        }

        /* refcount contract after weak-source/weak-ref balances: ref 1. */
        add1 = hvt->AddRef( page );
        add2 = hvt->AddRef( page );
        rel1 = hvt->Release( page );
        rel2 = hvt->Release( page );
        ok( add1 == 2 && add2 == 3 && rel1 == 2 && rel2 == 1,
            "page refs %lu/%lu/%lu/%lu.\n", add1, add2, rel1, rel2 );
    }
page_done:
    if (page)
    {
        hvt = *(const struct test_fp_head * const *)page;
        if (hvt && hvt->Release) hvt->Release( page );
    }

    /* ---- Page with static outer: weak Resolve forwards to outer QI ---- */
    page2 = p_helper( 2 );
    ok( page2 != NULL, "page2 helper NULL.\n" );
    token = p_token_hook ? p_token_hook() : NULL;
    ok( token != NULL, "dp token hook result %p.\n", token );
    if (page2 && token)
    {
        hvt = *(const struct test_fp_head * const *)page2;
        ws = NULL;
        hr = hvt->QueryInterface( page2, &IID_IWeakReferenceSource_t, &ws );
        ok( hr == S_OK && ws != NULL && ws != page2, "page2 ws QI hr %#lx ws %p.\n", hr, ws );
        if (SUCCEEDED( hr ) && ws)
        {
            wsvt = *(const struct test_fp_ws_vtbl * const *)ws;
            wr = NULL;
            hr = wsvt->GetWeakReference( ws, &wr );
            ok( hr == S_OK && wr != NULL, "page2 wr hr %#lx wr %p.\n", hr, wr );
            if (SUCCEEDED( hr ) && wr)
            {
                wrvt = *(const struct test_fp_wr_vtbl * const *)wr;
                resolved = (void *)0xdeadbeef;
                hr = wrvt->Resolve( wr, &bogus_app_iid, &resolved );
                ok( hr == S_OK && resolved == token,
                    "page2 outer Resolve bogus hr %#lx res %p token %p.\n", hr, resolved, token );
                resolved = (void *)0xdeadbeef;
                hr = wrvt->Resolve( wr, &IID_IFrame_UWP_t, &resolved );
                ok( hr == S_OK && resolved == token,
                    "page2 outer Resolve Frame hr %#lx res %p token %p.\n", hr, resolved, token );
                wrvt->Release( wr );
            }
            wsvt->Release( ws );
        }
        hvt->Release( page2 );
    }

    /* ---- Factory hooks stay fixed 2/1 with empty GetIids ---- */
    if (p_frame_hook && p_page_hook)
    {
        void *factories[2];
        unsigned int i;
        factories[0] = p_frame_hook();
        factories[1] = p_page_hook();
        for (i = 0; i < 2; i++)
        {
            void *fac = factories[i];
            ok( fac != NULL, "factory hook %u NULL.\n", i );
            if (!fac) continue;
            hvt = *(const struct test_fp_head * const *)fac;
            add1 = hvt->AddRef( fac );
            add2 = hvt->AddRef( fac );
            rel1 = hvt->Release( fac );
            rel2 = hvt->Release( fac );
            ok( add1 == 2 && add2 == 2 && rel1 == 1 && rel2 == 1,
                "factory %u fixed refs %lu/%lu/%lu/%lu.\n", i, add1, add2, rel1, rel2 );
            count = 0xdeadbeef; iids = (IID *)0xdeadbeef;
            hr = hvt->GetIids( fac, &count, &iids );
            ok( hr == S_OK && count == 0 && iids == NULL, "factory %u GetIids hr %#lx cnt %lu.\n",
                i, hr, count );
        }
    }
}

START_TEST(xaml)
{
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    test_navigation_view_item_cast_shape();
    test_winui3_clock_types_cast_shape();

    test_BitmapImage_factory_agile();
    test_BitmapSource_composable_factory();
    test_ColorHelper();
    test_WinrtCoreColorHelperQIs();
    test_WinrtCoreBaselineLock();
    test_FontFamily();
    test_Application();
    test_SwapChainPanel();
    test_View_lifecycle();
    test_PointerBridge();
    test_HitTestAndRoutedBubbling();
    test_VmDataContextBinding();
    test_VectorGrowthBeyondOldCaps();
    test_TruncatedXbfBounds();
    test_EventRegistryAndTransientLifecycle();
    test_EventRegistryNullSentinel();
    test_WinUINotepadRegressions();
    test_CalculatorQaRegressions();
    test_CustomMemberCollectionRouting();
    test_CustomMemberNullableTimeSpan();
    test_CustomMemberPlanCache();
    test_ClassFlagsPlanCache();
    test_ElemCreateClassifyCache();
    test_KnownPropObjRoutesToSetValue();
    test_AppClassRootRoutesKnownProp();
    test_SizeChangedFiresOnArrangedRoot();
    test_TwoPaneViewPaneSlots();
    test_RdThemeFallbackProbe();
    test_RdBucketHashFind();
    test_DpNameDispatchMap();
    test_ClassFlagsPlanHashFilter();
    test_NameInternFindName();
    test_ElementPredicateCacheBits();
    test_DispatcherTimerProjectionLayout();
    test_ElementFaceRuntimeClassName();
    test_ViewboxFacePutChild();
    test_ControlComposableFactories();
    test_ComposableFactoryAggregation();
    test_ContentControlFaceOnStubElements();
    test_GetIidsListsServedFaces();
    test_CxrlLoaderLifetime();
    test_WinUI3WindowsXamlManagerStatics();
    test_CoreviewRootImplicitContent();
    test_IXamlTypeCanonicalIid();
    test_FabricatedGuidCollisionsFixed();
    test_Mrt100SafeProbe();
    test_Mrt100SweeperCadence();
    test_OpenglBulkPixelFormatHelpers();
    test_WinrtCoreAppMetaProviderQi();
    test_WinrtCoreXbhBindingQi();
    test_WinrtCoreBindingNpcQi();
    test_WinrtCoreFixedSingletons();
    test_WinrtCoreResourceDictFactory();
    test_WinrtCoreSwapChainFactoryFaces();
    test_WinrtCoreResourceDictQi();
    test_WinrtCoreSwapChainPanelQi();
    test_WinrtCorePointerAndTextDocQIs();
    test_WinrtCoreBoxedValueQIs();
    test_WinrtCoreStaticsControlsQIs();
    test_WinrtCoreStaticFactoryTable();
    test_WindowStaticsFactoryQIs();
    test_WinrtCoreWindowRootQi();
    test_WinrtCoreApplicationQi();
    test_WinrtCoreFramePageQi();
    test_WinrtCoreMainFactories();
    test_WinrtCoreActivationRegistry();
    test_WinrtCoreFontFactoryWrappers();
    test_WinrtCoreWinUIEventArgs();
    test_WinrtCoreDialogNavArgs();
    test_WinrtCorePageBindingArgs();
    test_WinrtCoreElementEventArgs();
    test_WinrtCorePointerObjects();
    test_WinrtCoreCollectionsParameterized();
    test_WinrtCoreStoryboardAuxObjects();
    test_WinrtCoreLegacyFactoryRootHelpers();
    test_ElementQiMapParity();
    test_ElementInterfaceVtblParity();
    test_WinrtCoreDpAuxArgs();

    RoUninitialize();
}
