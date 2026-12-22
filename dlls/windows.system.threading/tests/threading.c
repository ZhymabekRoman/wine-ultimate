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
#include "objbase.h"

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

static const IID IID_IThreadPoolStatics_local =
    { 0xb6bf67dd, 0x84bd, 0x44f8, { 0xac, 0x1c, 0x93, 0xeb, 0xcb, 0x9d, 0xba, 0x91 } };
static const IID IID_IAsyncAction_real =
    { 0x5a648006, 0x843a, 0x4da9, { 0x86, 0x5b, 0x9d, 0x26, 0xe5, 0xdf, 0xad, 0x7b } };
static const IID IID_IAsyncInfo_real =
    { 0x00000036, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const IID IID_bogus_local =
    { 0x7f3b9d11, 0x2c84, 0x4e60, { 0x91, 0x35, 0xab, 0x6d, 0x02, 0xcf, 0x8e, 0x57 } };

static HRESULT test_iface_qi( void *iface, REFIID iid, void **out )
{
    return ((HRESULT (WINAPI *)(void *, REFIID, void **))(*(void ***)iface)[0])( iface, iid, out );
}

static ULONG test_iface_release( void *iface )
{
    return ((ULONG (WINAPI *)(void *))(*(void ***)iface)[2])( iface );
}

/* Windows.System.Threading.ThreadPool: the flat leading-slot factory and
 * RunAsync async-action objects migrated to wine/winrt_object.h.  Checks
 * QI dispatch over both slots, canonical slot-0 IUnknown identity, flat
 * GetIids, and the slot addresses as interface pointers. */
static void test_ThreadPool_flat_slots( void )
{
    static const WCHAR tp_class[] = L"Windows.System.Threading.ThreadPool";
    IActivationFactory *factory = NULL;
    void *statics = NULL;
    void *out = (void *)0xdeadbeef;
    void *action = (void *)0xdeadbeef;
    void *info = NULL;
    void *canon = (void *)0xdeadbeef;
    HSTRING cls = NULL;
    struct test_elapsed_handler wh = { elapsed_vtbl, 1, 0, NULL };
    ULONG count;
    GUID *iids = NULL;
    UINT32 id = 0;
    INT32 status = -1;
    HRESULT hr;
    unsigned int i;

    hr = WindowsCreateString( tp_class, sizeof(tp_class) / sizeof(tp_class[0]) - 1, &cls );
    ok( hr == S_OK, "WindowsCreateString failed, hr %#lx\n", hr );
    hr = RoGetActivationFactory( cls, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( cls );
    ok( hr == S_OK && factory, "RoGetActivationFactory(ThreadPool) hr %#lx factory %p\n", hr, factory );
    if (hr != S_OK || !factory) return;

    /* flat factory serves the statics face at slot 1 = slot 0 + sizeof(void*) */
    hr = test_iface_qi( (void *)factory, &IID_IThreadPoolStatics_local, &statics );
    ok( hr == S_OK && statics, "factory QI(IThreadPoolStatics_local) hr %#lx statics %p\n", hr, statics );
    if (hr != S_OK || !statics)
    {
        IActivationFactory_Release( factory );
        return;
    }
    ok( (BYTE *)statics == (BYTE *)factory + sizeof(void *),
        "statics face %p is not the next leading slot after %p\n", statics, factory );

    /* canonical primary identity: QI from either slot yields slot 0 */
    out = (void *)0xdeadbeef;
    hr = test_iface_qi( (void *)factory, &IID_IUnknown, &out );
    ok( hr == S_OK && out == (void *)factory, "factory QI(IUnknown) hr %#lx out %p\n", hr, out );
    if (SUCCEEDED( hr )) test_iface_release( out );

    out = (void *)0xdeadbeef;
    hr = test_iface_qi( statics, &IID_IUnknown, &out );
    ok( hr == S_OK && out == (void *)factory,
        "statics QI(IUnknown) hr %#lx out %p (expected canonical slot 0 %p)\n",
        hr, out, factory );
    if (SUCCEEDED( hr )) test_iface_release( out );

    out = (void *)0xdeadbeef;
    hr = test_iface_qi( statics, &IID_IThreadPoolStatics_local, &out );
    ok( hr == S_OK && out == statics, "statics self QI hr %#lx out %p\n", hr, out );
    if (SUCCEEDED( hr )) test_iface_release( out );

    out = (void *)0xdeadbeef;
    hr = test_iface_qi( (void *)factory, &IID_bogus_local, &out );
    ok( hr == E_NOINTERFACE && !out, "factory unknown QI hr %#lx out %p\n", hr, out );

    /* RunAsync (statics slot 6) yields a flat tp_async_action: the returned
     * pointer is the address of the action vtbl slot (offset 0). */
    wh.event = CreateEventW( NULL, TRUE, FALSE, NULL );
    wh.count = 0;
    hr = ((HRESULT (WINAPI *)(void *, void *, void **))(*(void ***)statics)[6])(
            statics, &wh, &action );
    ok( hr == S_OK && action, "ThreadPool.RunAsync hr %#lx action %p\n", hr, action );
    if (hr == S_OK && action)
    {
        hr = test_iface_qi( action, &IID_IAsyncAction_real, &out );
        ok( hr == S_OK && out == action, "action QI(IAsyncAction) hr %#lx out %p\n", hr, out );
        if (SUCCEEDED( hr )) test_iface_release( out );

        hr = test_iface_qi( action, &IID_IAsyncInfo_real, &out );
        ok( hr == S_OK && out == (void *)((BYTE *)action + sizeof(void *)),
            "action QI(IAsyncInfo) hr %#lx out %p (expected slot 1)\n", hr, out );
        if (SUCCEEDED( hr ))
        {
            info = out;
            /* canonical IUnknown from the info slot must return the action slot */
            canon = (void *)0xdeadbeef;
            hr = test_iface_qi( info, &IID_IUnknown, &canon );
            ok( hr == S_OK && canon == action,
                "info QI(IUnknown) hr %#lx canon %p (expected %p)\n", hr, canon, action );
            if (SUCCEEDED( hr )) test_iface_release( canon );
            test_iface_release( info );
        }

        /* flat GetIids enumerates both face IIDs */
        hr = ((HRESULT (WINAPI *)(void *, ULONG *, GUID **))(*(void ***)action)[3])(
                action, &count, &iids );
        ok( hr == S_OK && count == 2 && iids, "action GetIids hr %#lx count %lu\n", hr, count );
        if (iids)
        {
            ok( IsEqualGUID( &iids[0], &IID_IAsyncAction_real ), "GetIids[0] mismatch\n" );
            ok( IsEqualGUID( &iids[1], &IID_IAsyncInfo_real ), "GetIids[1] mismatch\n" );
            CoTaskMemFree( iids );
        }

        /* wait for the work handler; status then flips to completed (1) */
        ok( WaitForSingleObject( wh.event, 2000 ) == WAIT_OBJECT_0, "RunAsync handler timeout\n" );
        if (info)
        {
            for (i = 0; i < 200; i++)
            {
                hr = ((HRESULT (WINAPI *)(void *, INT32 *))(*(void ***)info)[7])( info, &status );
                if (FAILED( hr ) || status != 0) break;
                Sleep( 5 );
            }
            ok( hr == S_OK && status == 1,
                "info get_Status hr %#lx status %d (expected completed=1)\n", hr, status );
            hr = ((HRESULT (WINAPI *)(void *, UINT32 *))(*(void ***)info)[6])( info, &id );
            ok( hr == S_OK && id == 1, "info get_Id hr %#lx id %u\n", hr, id );
        }
        ok( wh.count == 1, "work handler invoked %ld times\n", wh.count );
        test_iface_release( action );
    }
    CloseHandle( wh.event );
    if (statics) test_iface_release( statics );
    IActivationFactory_Release( factory );
}

START_TEST(threading)
{
    HRESULT hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    test_ThreadPoolTimer();
    test_ThreadPool_flat_slots();

    RoUninitialize();
}
