/*
 * Copyright 2026 Wine project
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
#include "windows.foundation.h"
#define WIDL_using_Windows_System_Threading
#include "windows.system.threading.h"

#include "wine/test.h"

static const IID IID_IThreadPoolTimerStatics_local =
    { 0x1a8a9d02, 0xe482, 0x461b, { 0xb8, 0xc7, 0x8e, 0xfa, 0xd1, 0xcc, 0xe5, 0x90 } };

struct test_elapsed_handler
{
    const void *vtbl;
    LONG ref;
    LONG count;
    HANDLE event;
};

static HRESULT WINAPI elapsed_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAgileObject ))
    {
        *out = iface;
        InterlockedIncrement( &((struct test_elapsed_handler *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI elapsed_AddRef( void *iface ) { return InterlockedIncrement( &((struct test_elapsed_handler *)iface)->ref ); }
static ULONG WINAPI elapsed_Release( void *iface ) { return InterlockedDecrement( &((struct test_elapsed_handler *)iface)->ref ); }
static HRESULT WINAPI elapsed_Invoke( void *iface, void *timer )
{
    struct test_elapsed_handler *h = iface;
    InterlockedIncrement( &h->count );
    if (h->event) SetEvent( h->event );
    return S_OK;
}
static const void *elapsed_vtbl[] = { elapsed_QI, elapsed_AddRef, elapsed_Release, elapsed_Invoke };

struct test_destroyed_handler
{
    const void *vtbl;
    LONG ref;
    LONG count;
    HANDLE event;
};

static HRESULT WINAPI destroyed_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAgileObject ))
    {
        *out = iface;
        InterlockedIncrement( &((struct test_destroyed_handler *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI destroyed_AddRef( void *iface ) { return InterlockedIncrement( &((struct test_destroyed_handler *)iface)->ref ); }
static ULONG WINAPI destroyed_Release( void *iface ) { return InterlockedDecrement( &((struct test_destroyed_handler *)iface)->ref ); }
static HRESULT WINAPI destroyed_Invoke( void *iface, void *timer )
{
    struct test_destroyed_handler *h = iface;
    InterlockedIncrement( &h->count );
    if (h->event) SetEvent( h->event );
    return S_OK;
}
static const void *destroyed_vtbl[] = { destroyed_QI, destroyed_AddRef, destroyed_Release, destroyed_Invoke };

static void test_ThreadPoolTimer( void )
{
    IActivationFactory *factory = NULL;
    void *statics = NULL;
    IUnknown *timer = NULL;
    HSTRING cls = NULL;
    TimeSpan ts, out_ts;
    DWORD t0, elapsed, r;
    struct test_elapsed_handler eh = { elapsed_vtbl, 1, 0, NULL };
    struct test_destroyed_handler dh = { destroyed_vtbl, 1, 0, NULL };
    HRESULT hr;

    hr = WindowsCreateString( L"Windows.System.Threading.ThreadPoolTimer", 40, &cls );
    ok( hr == S_OK, "WindowsCreateString failed, hr %#lx\n", hr );
    hr = RoGetActivationFactory( cls, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( cls );
    ok( hr == S_OK && factory, "RoGetActivationFactory failed, hr %#lx\n", hr );
    if (FAILED( hr )) return;

    hr = IActivationFactory_QueryInterface( factory, &IID_IThreadPoolTimerStatics_local, &statics );
    ok( hr == S_OK && statics, "QI IThreadPoolTimerStatics failed, hr %#lx\n", hr );

    /* 1. Negative duration returns E_INVALIDARG */
    ts.Duration = -1;
    hr = ((HRESULT (WINAPI *)(void *, void *, TimeSpan, void **))(*(void ***)statics)[7])( statics, &eh, ts, (void **)&timer );
    ok( hr == E_INVALIDARG && !timer, "CreateTimer(-1) got hr %#lx timer %p\n", hr, timer );
    hr = ((HRESULT (WINAPI *)(void *, void *, TimeSpan, void **))(*(void ***)statics)[6])( statics, &eh, ts, (void **)&timer );
    ok( hr == E_INVALIDARG && !timer, "CreatePeriodicTimer(-1) got hr %#lx timer %p\n", hr, timer );

    /* 2. CreateTimer with 80ms delay: get_Delay > 0 and fires >= ~60ms (not 1ms immediately) */
    eh.event = CreateEventW( NULL, TRUE, FALSE, NULL );
    eh.count = 0;
    ts.Duration = 80 * 10000; /* 80 ms in 100ns ticks */
    t0 = GetTickCount();
    hr = ((HRESULT (WINAPI *)(void *, void *, TimeSpan, void **))(*(void ***)statics)[7])( statics, &eh, ts, (void **)&timer );
    ok( hr == S_OK && timer, "CreateTimer(80ms) failed, hr %#lx\n", hr );
    if (timer)
    {
        out_ts.Duration = 0;
        hr = ((HRESULT (WINAPI *)(void *, TimeSpan *))(*(void ***)timer)[6])( timer, &out_ts );
        ok( hr == S_OK && out_ts.Duration > 0, "get_Delay got hr %#lx dur %I64d\n", hr, out_ts.Duration );
        r = WaitForSingleObject( eh.event, 2000 );
        elapsed = GetTickCount() - t0;
        ok( r == WAIT_OBJECT_0, "timer wait returned %lu\n", r );
        ok( elapsed >= 50, "timer fired too early (%lu ms, expected >= 50ms)\n", elapsed );
        ok( eh.count == 1, "expected 1 invocation, got %ld\n", eh.count );
        IUnknown_Release( timer );
        timer = NULL;
    }
    CloseHandle( eh.event );

    /* 3. CreateTimerWithCompletion invokes TimerDestroyedHandler upon completion */
    eh.event = CreateEventW( NULL, TRUE, FALSE, NULL );
    eh.count = 0;
    dh.event = CreateEventW( NULL, TRUE, FALSE, NULL );
    dh.count = 0;
    ts.Duration = 20 * 10000;
    hr = ((HRESULT (WINAPI *)(void *, void *, TimeSpan, void *, void **))(*(void ***)statics)[9])(
            statics, &eh, ts, &dh, (void **)&timer );
    ok( hr == S_OK && timer, "CreateTimerWithCompletion failed, hr %#lx\n", hr );
    if (timer)
    {
        r = WaitForSingleObject( dh.event, 2000 );
        ok( r == WAIT_OBJECT_0, "destroyed handler wait returned %lu\n", r );
        ok( eh.count == 1 && dh.count == 1, "got elapsed=%ld destroyed=%ld\n", eh.count, dh.count );
        IUnknown_Release( timer );
        timer = NULL;
    }
    CloseHandle( eh.event );
    CloseHandle( dh.event );

    /* 4. CreatePeriodicTimer + Cancel() stops firing */
    eh.event = CreateEventW( NULL, FALSE, FALSE, NULL );
    eh.count = 0;
    ts.Duration = 20 * 10000;
    hr = ((HRESULT (WINAPI *)(void *, void *, TimeSpan, void **))(*(void ***)statics)[6])( statics, &eh, ts, (void **)&timer );
    ok( hr == S_OK && timer, "CreatePeriodicTimer failed, hr %#lx\n", hr );
    if (timer)
    {
        LONG c1;
        r = WaitForSingleObject( eh.event, 2000 );
        ok( r == WAIT_OBJECT_0, "periodic wait returned %lu\n", r );
        /* Cancel is slot 8 */
        hr = ((HRESULT (WINAPI *)(void *))(*(void ***)timer)[8])( timer );
        ok( hr == S_OK, "Cancel failed, hr %#lx\n", hr );
        Sleep( 80 );
        c1 = eh.count;
        Sleep( 80 );
        ok( eh.count == c1, "periodic timer continued firing after Cancel (%ld -> %ld)\n", c1, eh.count );
        IUnknown_Release( timer );
    }
    CloseHandle( eh.event );

    IUnknown_Release( (IUnknown *)statics );
    IActivationFactory_Release( factory );
}

START_TEST(threading)
{
    HRESULT hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    test_ThreadPoolTimer();

    RoUninitialize();
}
