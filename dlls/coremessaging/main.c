/* WinRT CoreMessaging Implementation
 *
 * Copyright (C) 2024 Mohamad Al-Jaf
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
#include "dispatcherqueue.h"

#include <stdarg.h>
#include <stdio.h>
#define DQDBG(...) fprintf(stderr, "DQW " __VA_ARGS__)
#include "windef.h"
#include "winbase.h"
#include "wingdi.h"
#include "winuser.h"
#include "winternl.h"
#include "wine/list.h"
#include "wine/exception.h"
#include "wine/winrt_tracker_face.h"

WINE_DEFAULT_DEBUG_CHANNEL(messaging);

/*
 * Probe a caller supplied interface identifier.
 *
 * The CoreMessaging conversation engine dispatches vtable slot 0 of the
 * object a conversation reply carries as a plain call with its own registers
 * left in place (measured on the CoreMessagingXP receiver dispatch): the first
 * argument is the address of the reply slot, not an interface pointer of this
 * object, and the second argument is the caller's leftover register (measured
 * value 0x10, the verb of the pending request), not a readable REFIID.  A slot
 * 0 implementation may therefore not read through - or print - the second
 * argument before it has been probed.  Copy the guid through a guarded read;
 * a probe fault means the caller never intended a QueryInterface here.
 */
static BOOL probe_refiid( REFIID iid, GUID *buf )
{
    if (!iid) return FALSE;
    __TRY
    {
        *buf = *iid;
    }
    __EXCEPT_ALL
    {
        return FALSE;
    }
    __ENDTRY
    return TRUE;
}

struct dispatcher_queue_controller_statics
{
    IActivationFactory IActivationFactory_iface;
    IDispatcherQueueControllerStatics IDispatcherQueueControllerStatics_iface;
    LONG ref;
};

static inline struct dispatcher_queue_controller_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct dispatcher_queue_controller_statics, IActivationFactory_iface );
}

static const GUID IID_IReferenceTrackerTarget = {0x5c13e51c, 0x4f32, 0x4726, {0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0}};
static const GUID IID_IMicrosoftDispatcherQueueControllerStatics = {0xf18d6145, 0x722b, 0x593d, {0xbc, 0xf2, 0xa6, 0x1e, 0x71, 0x3f, 0x00, 0x37}};

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct dispatcher_queue_controller_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &impl->IActivationFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IDispatcherQueueControllerStatics ) ||
        IsEqualGUID( iid, &IID_IMicrosoftDispatcherQueueControllerStatics ))
    {
        *out = &impl->IDispatcherQueueControllerStatics_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct dispatcher_queue_controller_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing ref to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct dispatcher_queue_controller_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p decreasing ref to %lu.\n", iface, ref );
    return ref;
}

/* A runtime class factory exposes no projected interfaces of its own. */
static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    if (!iid_count || !iids) return E_POINTER;
    *iid_count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_System_DispatcherQueueController,
                                ARRAY_SIZE( RuntimeClass_Windows_System_DispatcherQueueController ) - 1, class_name );
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = FullTrust;
    return S_OK;
}

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "iface %p, instance %p stub!\n", iface, instance );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl factory_vtbl =
{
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

#define DQMSG_RUN      (WM_USER + 0x11)
#define DQMSG_SHUTDOWN (WM_USER + 0x12)
#define DQMSG_DESTROY  (WM_USER + 0x13)
#define DQMSG_TIMER_HI (WM_USER + 0x14)
#define DQMSG_SHUTDOWN_COMPLETED (WM_USER + 0x15)

/* High-resolution waitable timer pacing.  WM_TIMER is quantised to the ~15.6 ms
 * system clock; Chromium/WebView2 script pacing wants 1 ms ticks, so short
 * intervals are driven by CREATE_WAITABLE_TIMER_HIGH_RESOLUTION instead. */
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#ifndef TIMER_ALL_ACCESS
#define TIMER_ALL_ACCESS (TIMER_SET_TIMER|TIMER_RELEASE_TIMER|0x0002u)
#endif

#define DQ_PRIORITY_COUNT 3

/* Drain order index for DispatcherQueuePriority.  Accept both the Windows.System values
 * ( High = 10, Normal = 0, Low = -10 ) and the Microsoft.UI.Dispatching values
 * ( High = 1, Normal = 0, Low = -1 ) that the Windows App SDK passes through. */
static unsigned int dq_priority_index( DispatcherQueuePriority priority )
{
    if (priority > DispatcherQueuePriority_Normal) return 0;
    if (priority < DispatcherQueuePriority_Normal) return 2;
    return 1;
}

static const struct IDispatcherQueueVtbl dispatcher_queue_vtbl;
static const struct IDispatcherQueue2Vtbl dispatcher_queue2_vtbl;
static const void *const dispatcher_queue3_vtbl[];
static const void *const dispatcher_queue_internal_vtbl[];
static const void *const dq_weak_source_vtbl[];
static const void *const dq_weak_ref_vtbl[];

struct dq_weak_ref
{
    const void *const *lpVtbl;
    LONG ref;
    struct dispatcher_queue *queue;
};

struct dispatcher_queue_item
{
    struct list entry;
    IDispatcherQueueHandler *handler;
};

struct dispatcher_event_handler
{
    struct list entry;
    struct list copy;    /* secondary link used by the Tick snapshot */
    EventRegistrationToken token;
    IUnknown *handler;
};

struct dispatcher_queue_timer;

struct dispatcher_queue
{
    IDispatcherQueue IDispatcherQueue_iface;
    IDispatcherQueue2 IDispatcherQueue2_iface;
    IInspectable IMicrosoftUiDispatcherQueue3_iface;
    IInspectable IMicrosoftUiDispatcherQueueInternal_iface;
    IUnknown IWeakReferenceSource_iface;
    struct dq_weak_ref *weak_ref;
    LONG ref;
    DWORD tid;
    BOOL dedicated;
    struct list tid_entry;
    HWND hwnd;
    CRITICAL_SECTION cs;
    struct list items[DQ_PRIORITY_COUNT];
    struct list timers;
    struct list shutdown_starting;
    struct list shutdown_completed;
    boolean shutdown;
    LONG64 next_timer_id;
    LONG64 next_token;
    /* Wake handle: a wait completion packet signalled whenever work is enqueued, so a
     * consumer can block on dispatcher_queue_get_wake_handle() instead of polling. */
    HANDLE wake_event;
    HANDLE completion_packet;
};

static struct list dispatcher_queue_obj_list = LIST_INIT( dispatcher_queue_obj_list );
static CRITICAL_SECTION dispatcher_queue_list_lock;
static INIT_ONCE dispatcher_queue_init_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK dispatcher_queue_init_once_cb( INIT_ONCE *once, void *param, void **context )
{
    InitializeCriticalSection( &dispatcher_queue_list_lock );
    return TRUE;
}

static inline struct dispatcher_queue *impl_from_IDispatcherQueue( IDispatcherQueue *iface )
{
    return CONTAINING_RECORD( iface, struct dispatcher_queue, IDispatcherQueue_iface );
}
static inline struct dispatcher_queue *impl_from_IDispatcherQueue2( IDispatcherQueue2 *iface )
{
    return CONTAINING_RECORD( iface, struct dispatcher_queue, IDispatcherQueue2_iface );
}
static inline struct dispatcher_queue *impl_from_IMicrosoftUiDispatcherQueue3( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct dispatcher_queue, IMicrosoftUiDispatcherQueue3_iface );
}
static inline struct dispatcher_queue *impl_from_IMicrosoftUiDispatcherQueueInternal( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct dispatcher_queue, IMicrosoftUiDispatcherQueueInternal_iface );
}

static struct dispatcher_queue *dispatcher_queue_from_thread( DWORD tid )
{
    struct dispatcher_queue *queue;

    InitOnceExecuteOnce( &dispatcher_queue_init_once, dispatcher_queue_init_once_cb, NULL, NULL );
    EnterCriticalSection( &dispatcher_queue_list_lock );
    LIST_FOR_EACH_ENTRY( queue, &dispatcher_queue_obj_list, struct dispatcher_queue, tid_entry )
    {
        if (queue->tid == tid)
        {
            IDispatcherQueue_AddRef( &queue->IDispatcherQueue_iface );
            LeaveCriticalSection( &dispatcher_queue_list_lock );
            return queue;
        }
    }
    LeaveCriticalSection( &dispatcher_queue_list_lock );
    return NULL;
}

/* Projected interfaces of the Windows.System.DispatcherQueue runtime class, in the
 * order the Windows implementation reports them: the aggregate's own interface first,
 * then the versioned interfaces it accumulated. */
static const IID *const dispatcher_queue_iids[] =
{
    &IID_IDispatcherQueue,
    &IID_IDispatcherQueue2,
};

static const IID *const dispatcher_queue_controller_iids[] =
{
    &IID_IDispatcherQueueController,
};

static HRESULT dispatcher_queue_fill_iids( const IID *const *iids, ULONG count, ULONG *iid_count, IID **out )
{
    IID *array;
    ULONG i;

    if (!iid_count || !out) return E_POINTER;
    if (!(array = CoTaskMemAlloc( count * sizeof(*array) ))) return E_OUTOFMEMORY;
    for (i = 0; i < count; i++) array[i] = *iids[i];
    *iid_count = count;
    *out = array;
    return S_OK;
}

/* Lazily create the queue wake handle: an auto-reset event backed by a wait completion
 * packet.  Signalled by dispatcher_queue_notify_wake() on every successful enqueue, it
 * lets a consumer block for queue activity without busy-polling the queue. */
static HRESULT dispatcher_queue_create_wake( struct dispatcher_queue *queue )
{
    NTSTATUS status;

    if (queue->wake_event) return S_OK;
    if (!(queue->wake_event = CreateEventW( NULL, FALSE, FALSE, NULL ))) return E_OUTOFMEMORY;
    status = NtCreateWaitCompletionPacket( &queue->completion_packet, GENERIC_ALL, NULL );
    if (status)
    {
        TRACE( "NtCreateWaitCompletionPacket failed, status %#lx.\n", status );
        return E_OUTOFMEMORY;
    }
    status = NtAssociateWaitCompletionPacket( queue->completion_packet, queue->wake_event,
                                             NULL, NULL, NULL, 0, 0, FALSE );
    if (status)
    {
        TRACE( "NtAssociateWaitCompletionPacket failed, status %#lx.\n", status );
        NtCancelWaitCompletionPacket( queue->completion_packet, FALSE );
        CloseHandle( queue->completion_packet );
        queue->completion_packet = NULL;
        CloseHandle( queue->wake_event );
        queue->wake_event = NULL;
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

HRESULT WINAPI dispatcher_queue_get_wake_handle( IDispatcherQueue *iface, HANDLE *handle )
{
    struct dispatcher_queue *queue = impl_from_IDispatcherQueue( iface );
    HRESULT hr;

    if (!handle) return E_POINTER;
    if (FAILED( hr = dispatcher_queue_create_wake( queue ) )) return hr;
    *handle = queue->wake_event;
    return S_OK;
}

static void dispatcher_queue_notify_wake( struct dispatcher_queue *queue )
{
    if (queue->wake_event) SetEvent( queue->wake_event );
}

static void dispatcher_queue_destroy_wake( struct dispatcher_queue *queue )
{
    if (queue->completion_packet)
    {
        NtCancelWaitCompletionPacket( queue->completion_packet, TRUE );
        CloseHandle( queue->completion_packet );
        queue->completion_packet = NULL;
    }
    if (queue->wake_event)
    {
        CloseHandle( queue->wake_event );
        queue->wake_event = NULL;
    }
}

static const GUID IID_IMicrosoftDispatcherQueue = {0xf6ebf8fa, 0xbe1c, 0x5bf6, {0xa4, 0x67, 0x73, 0xda, 0x28, 0x73, 0x8a, 0xe8}};
static const GUID IID_IMicrosoftUiDispatcherQueue2 = {0x0cf48751, 0xf1ac, 0x59b8, {0xba, 0x52, 0x6c, 0xe7, 0xa1, 0x44, 0x4d, 0x6f}};
/* Microsoft.UI.Dispatching.IDispatcherQueue3 (Windows App SDK generated IID). */
static const GUID IID_IMicrosoftUiDispatcherQueue3 = {0x14a7a175, 0x5c27, 0x5a35, {0xb0, 0x79, 0x21, 0x96, 0x0c, 0xf7, 0x64, 0xa8}};
static const GUID IID_IMicrosoftUiDispatcherQueueInternal = {0x7f3c9b24, 0xefc1, 0x53a2, {0xa2, 0xa9, 0x88, 0x28, 0x0f, 0x24, 0x1a, 0xc0}};
static const GUID IID_IWeakReferenceSource_local = {0x00000038, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const GUID IID_IWeakReference_local = {0x00000037, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};

static inline struct dispatcher_queue *impl_from_IWeakReferenceSource( IUnknown *iface )
{
    return CONTAINING_RECORD( iface, struct dispatcher_queue, IWeakReferenceSource_iface );
}

static HRESULT WINAPI dispatcher_queue_QueryInterface( IDispatcherQueue *iface, REFIID iid, void **out )
{
    struct dispatcher_queue *impl = impl_from_IDispatcherQueue( iface );
    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IDispatcherQueue ) ||
        IsEqualGUID( iid, &IID_IMicrosoftDispatcherQueue ))
    {
        *out = &impl->IDispatcherQueue_iface;
        IDispatcherQueue_AddRef( *out );
        return S_OK;
    }
    else if (IsEqualGUID( iid, &IID_IDispatcherQueue2 ) ||
             IsEqualGUID( iid, &IID_IMicrosoftUiDispatcherQueue2 ))
    {
        *out = &impl->IDispatcherQueue2_iface;
        IDispatcherQueue2_AddRef( *out );
        return S_OK;
    }
    else if (IsEqualGUID( iid, &IID_IMicrosoftUiDispatcherQueue3 ))
    {
        *out = &impl->IMicrosoftUiDispatcherQueue3_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    else if (IsEqualGUID( iid, &IID_IMicrosoftUiDispatcherQueueInternal ))
    {
        *out = &impl->IMicrosoftUiDispatcherQueueInternal_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    else if (IsEqualGUID( iid, &IID_IWeakReferenceSource_local ))
    {
        *out = &impl->IWeakReferenceSource_iface;
        IUnknown_AddRef( (IUnknown *)*out );
        return S_OK;
    }
    FIXME( "%s not implemented.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI dispatcher_queue_AddRef( IDispatcherQueue *iface )
{
    struct dispatcher_queue *impl = impl_from_IDispatcherQueue( iface );
    return InterlockedIncrement( &impl->ref );
}
static ULONG WINAPI dispatcher_queue_Release( IDispatcherQueue *iface )
{
    struct dispatcher_queue *impl = impl_from_IDispatcherQueue( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        EnterCriticalSection( &dispatcher_queue_list_lock );
        if (impl->weak_ref)
        {
            impl->weak_ref->queue = NULL;
            IUnknown_Release( (IUnknown *)impl->weak_ref );
            impl->weak_ref = NULL;
        }
        LeaveCriticalSection( &dispatcher_queue_list_lock );
        if (impl->hwnd)
        {
            EnterCriticalSection( &dispatcher_queue_list_lock );
            list_remove( &impl->tid_entry );
            LeaveCriticalSection( &dispatcher_queue_list_lock );
            SendMessageW( impl->hwnd, DQMSG_DESTROY, 0, 0 );
            if (impl->dedicated && impl->tid) PostThreadMessageW( impl->tid, WM_QUIT, 0, 0 );
        }
        dispatcher_queue_destroy_wake( impl );
        DeleteCriticalSection( &impl->cs );
        free( impl );
    }
    return ref;
}
static HRESULT WINAPI dispatcher_queue_GetIids( IDispatcherQueue *iface, ULONG *count, IID **iids )
{
    return dispatcher_queue_fill_iids( dispatcher_queue_iids, ARRAY_SIZE( dispatcher_queue_iids ), count, iids );
}
static HRESULT WINAPI dispatcher_queue_GetRuntimeClassName( IDispatcherQueue *iface, HSTRING *name )
{
    return WindowsCreateString( RuntimeClass_Windows_System_DispatcherQueue,
                                ARRAY_SIZE( RuntimeClass_Windows_System_DispatcherQueue ) - 1, name );
}
static HRESULT WINAPI dispatcher_queue_GetTrustLevel( IDispatcherQueue *iface, TrustLevel *level )
{
    if (!level) return E_POINTER;
    *level = FullTrust;
    return S_OK;
}

/* ---------------- dispatcher queue timer ---------------- */

struct dqt_weak_ref
{
    const void *const *lpVtbl;
    LONG ref;
    struct dispatcher_queue_timer *timer;
    CRITICAL_SECTION *cs;
};

struct dispatcher_queue_timer
{
    IDispatcherQueueTimer IDispatcherQueueTimer_iface;
    IUnknown IWeakReferenceSource_iface;
    struct dispatcher_queue *queue;
    struct list entry;
    LONG ref;
    struct dqt_weak_ref *weak_ref;
    TimeSpan interval;
    boolean repeating;
    boolean running;
    UINT timer_id;
    struct list handlers;
    /* High-resolution pacing state.  When the interval is below the ~15.6 ms WM_TIMER
     * quantisation the timer runs off a dedicated pump thread waiting on a
     * CREATE_WAITABLE_TIMER_HIGH_RESOLUTION handle (hi_timer) instead of SetTimer; the
     * pump posts DQMSG_TIMER_HI to the queue window so the Tick handlers still run on
     * the dispatcher-queue thread.  hi_stop asks the pump to exit; hi_thread is the
     * pump's join handle and stays owned by this timer until it is joined and closed;
     * hi_exited is set by the pump thread itself just before it returns, so a stale
     * handle left at that point can be reaped before starting a replacement pump.
     * Handle creation, thread start/stop/join and the lifecycle serialization are
     * guarded by lifecycle_cs; queue->cs guards the fields shared with the pump and
     * other timer users.  Lock order is lifecycle_cs then queue->cs; code holding
     * lifecycle_cs must drop queue->cs before joining a pump thread. */
    HANDLE hi_timer;
    HANDLE hi_stop;
    HANDLE hi_thread;
    BOOL hi_exited;
    CRITICAL_SECTION lifecycle_cs;
};

static inline struct dispatcher_queue_timer *impl_from_IDispatcherQueueTimer( IDispatcherQueueTimer *iface )
{
    return CONTAINING_RECORD( iface, struct dispatcher_queue_timer, IDispatcherQueueTimer_iface );
}

static inline struct dispatcher_queue_timer *impl_from_IWeakReferenceSource_timer( IUnknown *iface )
{
    return CONTAINING_RECORD( iface, struct dispatcher_queue_timer, IWeakReferenceSource_iface );
}

static HRESULT WINAPI dqt_weak_ref_QueryInterface( IUnknown *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IWeakReference_local ))
    {
        *out = iface;
        IUnknown_AddRef( iface );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI dqt_weak_ref_AddRef( IUnknown *iface )
{
    struct dqt_weak_ref *wr = (struct dqt_weak_ref *)iface;
    return InterlockedIncrement( &wr->ref );
}

static ULONG WINAPI dqt_weak_ref_Release( IUnknown *iface )
{
    struct dqt_weak_ref *wr = (struct dqt_weak_ref *)iface;
    ULONG ref = InterlockedDecrement( &wr->ref );
    if (!ref) free( wr );
    return ref;
}

static HRESULT WINAPI dqt_weak_ref_Resolve( IUnknown *iface, REFIID iid, IInspectable **out )
{
    struct dqt_weak_ref *wr = (struct dqt_weak_ref *)iface;
    HRESULT hr = S_OK;
    if (!out) return E_POINTER;
    *out = NULL;
    EnterCriticalSection( wr->cs );
    if (wr->timer)
    {
        LONG r = wr->timer->ref;
        while (r > 0 && InterlockedCompareExchange( &wr->timer->ref, r + 1, r ) != r)
            r = wr->timer->ref;
        if (r > 0)
        {
            hr = IDispatcherQueueTimer_QueryInterface( &wr->timer->IDispatcherQueueTimer_iface, iid, (void **)out );
            IDispatcherQueueTimer_Release( &wr->timer->IDispatcherQueueTimer_iface );
        }
    }
    LeaveCriticalSection( wr->cs );
    return hr;
}

static const void *const dqt_weak_ref_vtbl[] =
{
    dqt_weak_ref_QueryInterface,
    dqt_weak_ref_AddRef,
    dqt_weak_ref_Release,
    dqt_weak_ref_Resolve,
};

static HRESULT WINAPI dqt_weak_source_QueryInterface( IUnknown *iface, REFIID iid, void **out )
{
    struct dispatcher_queue_timer *impl = impl_from_IWeakReferenceSource_timer( iface );
    return IDispatcherQueueTimer_QueryInterface( &impl->IDispatcherQueueTimer_iface, iid, out );
}

static ULONG WINAPI dqt_weak_source_AddRef( IUnknown *iface )
{
    struct dispatcher_queue_timer *impl = impl_from_IWeakReferenceSource_timer( iface );
    return IDispatcherQueueTimer_AddRef( &impl->IDispatcherQueueTimer_iface );
}

static ULONG WINAPI dqt_weak_source_Release( IUnknown *iface )
{
    struct dispatcher_queue_timer *impl = impl_from_IWeakReferenceSource_timer( iface );
    return IDispatcherQueueTimer_Release( &impl->IDispatcherQueueTimer_iface );
}

static HRESULT WINAPI dqt_weak_source_GetWeakReference( IUnknown *iface, IUnknown **out )
{
    struct dispatcher_queue_timer *impl = impl_from_IWeakReferenceSource_timer( iface );
    struct dqt_weak_ref *wr;
    if (!out) return E_POINTER;
    *out = NULL;
    EnterCriticalSection( &impl->queue->cs );
    if (!impl->weak_ref)
    {
        if (!(wr = calloc( 1, sizeof(*wr) )))
        {
            LeaveCriticalSection( &impl->queue->cs );
            return E_OUTOFMEMORY;
        }
        wr->lpVtbl = dqt_weak_ref_vtbl;
        wr->ref = 1;
        wr->timer = impl;
        wr->cs = &impl->queue->cs;
        impl->weak_ref = wr;
    }
    wr = impl->weak_ref;
    InterlockedIncrement( &wr->ref );
    LeaveCriticalSection( &impl->queue->cs );
    *out = (IUnknown *)wr;
    return S_OK;
}

static const void *const dqt_weak_source_vtbl[] =
{
    dqt_weak_source_QueryInterface,
    dqt_weak_source_AddRef,
    dqt_weak_source_Release,
    dqt_weak_source_GetWeakReference,
};

/* TimeSpan.Duration is in 100 ns units; the Win32 timer takes milliseconds, minimum 1. */
static UINT dq_timer_ms( const TimeSpan *interval )
{
    LONG64 ms = interval->Duration / 10000;
    if (ms <= 0) return 1;
    if (ms > ~0u) return ~0u;
    return (UINT)ms;
}

/* WM_TIMER fires on the system clock, quantised to ~15.6 ms.  Intervals below that are
 * driven by a high-resolution waitable timer to give the sub-10 ms tick pacing that
 * Chromium/WebView2 script engines expect. */
#define DQ_TIMER_HIRES_MS 16

static boolean dq_timer_is_hires( const TimeSpan *interval )
{
    return dq_timer_ms( interval ) < DQ_TIMER_HIRES_MS;
}

/* Forward declaration: defined below, invoked from the queue window proc on
 * DQMSG_TIMER_HI, exactly as the WM_TIMER path invokes it. */
static void dispatcher_queue_timer_tick( struct dispatcher_queue_timer *timer );

/* Dedicated pump for a high-resolution timer.  Runs independently of the queue thread:
 * it arms a one-shot high-resolution waitable timer, blocks on it, and posts a tick
 * message to the queue window when it expires.  The queue thread (window proc) delivers
 * the Tick handlers, preserving the WinRT contract.  Re-arming is a loop: after each
 * delivery the pump re-arms the one-shot for the next period, so interval changes and
 * stop requests made under queue->cs are picked up on the next wake — the pump never
 * touches the handler list, so it cannot block on user code. */
static DWORD WINAPI dispatcher_queue_timer_hi_thread( void *arg )
{
    struct dispatcher_queue_timer *timer = arg;
    struct dispatcher_queue *queue = timer->queue;
    HANDLE handles[2];
    LARGE_INTEGER due;
    LONG period;
    boolean repeating;
    DWORD r;

    handles[0] = timer->hi_timer;
    handles[1] = timer->hi_stop;

    for (;;)
    {
        EnterCriticalSection( &queue->cs );
        period = (LONG)dq_timer_ms( &timer->interval );
        repeating = timer->repeating;
        LeaveCriticalSection( &queue->cs );

        /* Relative due time, in 100 ns units (negative => from now).  One-shot: the
         * loop re-arms each period, giving a clean restart when the interval changes. */
        due.QuadPart = -(LONGLONG)period * 10000;
        SetWaitableTimer( timer->hi_timer, &due, 0, NULL, 0, FALSE );

        r = WaitForMultipleObjects( 2, handles, FALSE, INFINITE );
        if (r != 0) break;                        /* hi_stop set, or wait failed */

        EnterCriticalSection( &queue->cs );
        if (!timer->running)
        {
            LeaveCriticalSection( &queue->cs );
            break;
        }
        repeating = timer->repeating;
        if (!repeating) timer->running = FALSE;   /* one-shot: consume the running flag */
        LeaveCriticalSection( &queue->cs );

        PostMessageW( queue->hwnd, DQMSG_TIMER_HI, (WPARAM)timer->timer_id, 0 );
        if (!repeating) break;
    }

    EnterCriticalSection( &queue->cs );
    timer->hi_exited = TRUE;
    LeaveCriticalSection( &queue->cs );
    return 0;
}

/* Join and reap the pump thread, closing its handle.  Requires lifecycle_cs held and
 * queue->cs NOT held: the pump needs queue->cs on exit and must not be blocked behind
 * the caller waiting for it.  hi_timer/hi_stop stay allocated here; Release closes
 * them only after this join has completed.  Safe to call when no pump or an already
 * exited pump is present. */
static void dispatcher_queue_timer_hi_join( struct dispatcher_queue *queue,
        struct dispatcher_queue_timer *timer )
{
    HANDLE thread;

    EnterCriticalSection( &queue->cs );
    thread = timer->hi_thread;
    timer->hi_thread = NULL;
    timer->hi_exited = FALSE;
    if (thread)
    {
        if (timer->hi_stop) SetEvent( timer->hi_stop );
        if (timer->hi_timer) CancelWaitableTimer( timer->hi_timer );
    }
    LeaveCriticalSection( &queue->cs );

    if (thread)
    {
        WaitForSingleObject( thread, INFINITE );
        CloseHandle( thread );
    }
}

/* Start a fresh pump thread, reaping any stale/exited one first.  Requires
 * lifecycle_cs held and queue->cs NOT held.  Returns FALSE without leaving a live
 * pump when handle creation or thread start fails. */
static BOOL dispatcher_queue_timer_hi_start( struct dispatcher_queue *queue,
        struct dispatcher_queue_timer *timer )
{
    HANDLE thread;

    dispatcher_queue_timer_hi_join( queue, timer );

    EnterCriticalSection( &queue->cs );
    if (!queue->hwnd)
    {
        timer->running = FALSE;
        LeaveCriticalSection( &queue->cs );
        return FALSE;
    }
    if (!timer->hi_timer &&
        !(timer->hi_timer = CreateWaitableTimerExW( NULL, NULL,
                                                    CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS )))
    {
        timer->running = FALSE;
        LeaveCriticalSection( &queue->cs );
        return FALSE;
    }
    if (!timer->hi_stop && !(timer->hi_stop = CreateEventW( NULL, TRUE, FALSE, NULL )))
    {
        timer->running = FALSE;
        LeaveCriticalSection( &queue->cs );
        return FALSE;
    }
    ResetEvent( timer->hi_stop );
    if (!(thread = CreateThread( NULL, 0, dispatcher_queue_timer_hi_thread, timer, 0, NULL )))
    {
        timer->running = FALSE;
        LeaveCriticalSection( &queue->cs );
        return FALSE;
    }
    timer->hi_thread = thread;
    timer->hi_exited = FALSE;
    timer->running = TRUE;
    LeaveCriticalSection( &queue->cs );
    return TRUE;
}

/* (Re)arm the active mechanism and restart the countdown.  Requires lifecycle_cs held
 * and queue->cs NOT held, on a timer that is running with a valid timer_id and a bound
 * window.  High-resolution: cancelling wakes the pump, which re-arms with the freshly
 * set interval.  Coarse: join the pump before switching mechanisms, then SetTimer
 * restarts the WM_TIMER countdown. */
static void dispatcher_queue_timer_arm( struct dispatcher_queue *queue, struct dispatcher_queue_timer *timer )
{
    BOOL hires, pump_live;

    EnterCriticalSection( &queue->cs );
    hires = dq_timer_is_hires( &timer->interval );
    pump_live = timer->hi_thread && !timer->hi_exited &&
                WaitForSingleObject( timer->hi_stop, 0 ) != WAIT_OBJECT_0;
    if (hires && pump_live) CancelWaitableTimer( timer->hi_timer );
    LeaveCriticalSection( &queue->cs );

    if (hires)
    {
        /* Pump already live: the cancel above makes it re-arm.  Otherwise (exited
         * one-shot or a coarse timer switching to hires) reap and start a fresh one. */
        if (!pump_live) dispatcher_queue_timer_hi_start( queue, timer );
    }
    else
    {
        dispatcher_queue_timer_hi_join( queue, timer );
        EnterCriticalSection( &queue->cs );
        if (queue->hwnd && timer->timer_id)
            SetTimer( queue->hwnd, timer->timer_id, dq_timer_ms( &timer->interval ), NULL );
        LeaveCriticalSection( &queue->cs );
    }
}

/* Cancel the active mechanism.  Call with queue->cs held.  The pump thread is asked to
 * exit and reaped later under lifecycle_cs (Stop/Start/Release), so the handles stay
 * allocated and valid meanwhile; KillTimer covers coarse timers even when a stale pump
 * handle is still present. */
static void dispatcher_queue_timer_disarm( struct dispatcher_queue *queue, struct dispatcher_queue_timer *timer )
{
    timer->running = FALSE;
    if (timer->hi_thread)
    {
        if (timer->hi_stop) SetEvent( timer->hi_stop );
        if (timer->hi_timer) CancelWaitableTimer( timer->hi_timer );
    }
    if (queue->hwnd && timer->timer_id) KillTimer( queue->hwnd, timer->timer_id );
}

static HRESULT WINAPI dispatcher_queue_timer_QueryInterface( IDispatcherQueueTimer *iface, REFIID iid, void **out )
{
    struct dispatcher_queue_timer *impl = impl_from_IDispatcherQueueTimer( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IDispatcherQueueTimer ))
    {
        *out = &impl->IDispatcherQueueTimer_iface;
        IDispatcherQueueTimer_AddRef( *out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IWeakReferenceSource_local ))
    {
        *out = &impl->IWeakReferenceSource_iface;
        IDispatcherQueueTimer_AddRef( &impl->IDispatcherQueueTimer_iface );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI dispatcher_queue_timer_AddRef( IDispatcherQueueTimer *iface )
{
    return InterlockedIncrement( &impl_from_IDispatcherQueueTimer( iface )->ref );
}
static ULONG WINAPI dispatcher_queue_timer_Release( IDispatcherQueueTimer *iface )
{
    struct dispatcher_queue_timer *impl = impl_from_IDispatcherQueueTimer( iface );
    struct dispatcher_queue *queue = impl->queue;
    HANDLE hi_timer, hi_stop;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        struct dqt_weak_ref *wr;
        /* lifecycle_cs serializes release against Start/Stop/arm transitions; the pump
         * thread is stopped and joined before its handles and this object are freed. */
        EnterCriticalSection( &impl->lifecycle_cs );
        EnterCriticalSection( &queue->cs );
        dispatcher_queue_timer_disarm( queue, impl );
        list_remove( &impl->entry );
        wr = impl->weak_ref;
        impl->weak_ref = NULL;
        if (wr) wr->timer = NULL;
        LeaveCriticalSection( &queue->cs );

        if (wr) dqt_weak_ref_Release( (IUnknown *)wr );
        dispatcher_queue_timer_hi_join( queue, impl );

        EnterCriticalSection( &queue->cs );
        hi_timer = impl->hi_timer;
        hi_stop = impl->hi_stop;
        impl->hi_timer = impl->hi_stop = NULL;
        LeaveCriticalSection( &queue->cs );
        LeaveCriticalSection( &impl->lifecycle_cs );

        if (hi_timer) CloseHandle( hi_timer );
        if (hi_stop) CloseHandle( hi_stop );
        DeleteCriticalSection( &impl->lifecycle_cs );
        {
            struct dispatcher_event_handler *entry, *tmp;
            LIST_FOR_EACH_ENTRY_SAFE( entry, tmp, &impl->handlers, struct dispatcher_event_handler, entry )
            {
                list_remove( &entry->entry );
                IUnknown_Release( entry->handler );
                free( entry );
            }
        }
        free( impl );
        IDispatcherQueue_Release( &queue->IDispatcherQueue_iface );
    }
    return ref;
}
static HRESULT WINAPI dispatcher_queue_timer_GetIids( IDispatcherQueueTimer *iface, ULONG *c, IID **i )
{
    static const IID *const iids[] = { &IID_IDispatcherQueueTimer };
    return dispatcher_queue_fill_iids( iids, ARRAY_SIZE( iids ), c, i );
}
static HRESULT WINAPI dispatcher_queue_timer_GetRuntimeClassName( IDispatcherQueueTimer *iface, HSTRING *n )
{
    return WindowsCreateString( RuntimeClass_Windows_System_DispatcherQueueTimer,
                                ARRAY_SIZE( RuntimeClass_Windows_System_DispatcherQueueTimer ) - 1, n );
}
static HRESULT WINAPI dispatcher_queue_timer_GetTrustLevel( IDispatcherQueueTimer *iface, TrustLevel *l )
{
    if (!l) return E_POINTER;
    *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue_timer_get_Interval( IDispatcherQueueTimer *iface, TimeSpan *value )
{
    struct dispatcher_queue_timer *impl = impl_from_IDispatcherQueueTimer( iface );
    if (!value) return E_POINTER;
    *value = impl->interval;
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue_timer_put_Interval( IDispatcherQueueTimer *iface, TimeSpan value )
{
    struct dispatcher_queue_timer *impl = impl_from_IDispatcherQueueTimer( iface );
    struct dispatcher_queue *queue = impl->queue;
    /* Changing the interval of a running timer restarts the countdown, for both the
     * repeating and the one-shot case. */
    EnterCriticalSection( &impl->lifecycle_cs );
    EnterCriticalSection( &queue->cs );
    impl->interval = value;
    if (impl->running && queue->hwnd && impl->timer_id)
    {
        LeaveCriticalSection( &queue->cs );
        dispatcher_queue_timer_arm( queue, impl );
    }
    else LeaveCriticalSection( &queue->cs );
    LeaveCriticalSection( &impl->lifecycle_cs );
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue_timer_get_IsRunning( IDispatcherQueueTimer *iface, boolean *value )
{
    struct dispatcher_queue_timer *impl = impl_from_IDispatcherQueueTimer( iface );
    if (!value) return E_POINTER;
    *value = impl->running;
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue_timer_get_IsRepeating( IDispatcherQueueTimer *iface, boolean *value )
{
    struct dispatcher_queue_timer *impl = impl_from_IDispatcherQueueTimer( iface );
    if (!value) return E_POINTER;
    *value = impl->repeating;
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue_timer_put_IsRepeating( IDispatcherQueueTimer *iface, boolean value )
{
    struct dispatcher_queue_timer *impl = impl_from_IDispatcherQueueTimer( iface );
    struct dispatcher_queue *queue = impl->queue;
    EnterCriticalSection( &impl->lifecycle_cs );
    EnterCriticalSection( &queue->cs );
    impl->repeating = value;
    if (impl->running && queue->hwnd && impl->timer_id)
    {
        LeaveCriticalSection( &queue->cs );
        dispatcher_queue_timer_arm( queue, impl );
    }
    else LeaveCriticalSection( &queue->cs );
    LeaveCriticalSection( &impl->lifecycle_cs );
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue_timer_Start( IDispatcherQueueTimer *iface )
{
    struct dispatcher_queue_timer *impl = impl_from_IDispatcherQueueTimer( iface );
    struct dispatcher_queue *queue = impl->queue;
    BOOL hires, pump_live;

    TRACE( "timer %p queue %p\n", iface, queue );
    /* Start on an already running timer restarts the countdown. */
    EnterCriticalSection( &impl->lifecycle_cs );
    EnterCriticalSection( &queue->cs );
    if (!queue->hwnd)
    {
        LeaveCriticalSection( &queue->cs );
        LeaveCriticalSection( &impl->lifecycle_cs );
        return E_FAIL;
    }
    if (!impl->timer_id) impl->timer_id = (UINT)InterlockedIncrement64( &queue->next_timer_id );
    hires = dq_timer_is_hires( &impl->interval );
    pump_live = impl->hi_thread && !impl->hi_exited &&
                WaitForSingleObject( impl->hi_stop, 0 ) != WAIT_OBJECT_0;

    if (hires)
    {
        /* High-resolution pacing: drive ticks from a waitable timer on a pump thread. */
        if (pump_live)
        {
            /* Pump already live (restart of a running timer): wake it to re-arm. */
            impl->running = TRUE;
            CancelWaitableTimer( impl->hi_timer );
            LeaveCriticalSection( &queue->cs );
            LeaveCriticalSection( &impl->lifecycle_cs );
            return S_OK;
        }
        LeaveCriticalSection( &queue->cs );
        if (!dispatcher_queue_timer_hi_start( queue, impl ))
        {
            LeaveCriticalSection( &impl->lifecycle_cs );
            return E_FAIL;
        }
    }
    else
    {
        /* Coarse pacing: WM_TIMER on the queue window.  Stop and join any hires pump
         * before switching the timer to the coarse mechanism. */
        LeaveCriticalSection( &queue->cs );
        dispatcher_queue_timer_hi_join( queue, impl );
        EnterCriticalSection( &queue->cs );
        if (!queue->hwnd)
        {
            LeaveCriticalSection( &queue->cs );
            LeaveCriticalSection( &impl->lifecycle_cs );
            return E_FAIL;
        }
        impl->running = TRUE;
        SetTimer( queue->hwnd, impl->timer_id, dq_timer_ms( &impl->interval ), NULL );
        LeaveCriticalSection( &queue->cs );
    }
    LeaveCriticalSection( &impl->lifecycle_cs );
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue_timer_Stop( IDispatcherQueueTimer *iface )
{
    struct dispatcher_queue_timer *impl = impl_from_IDispatcherQueueTimer( iface );
    struct dispatcher_queue *queue = impl->queue;

    EnterCriticalSection( &impl->lifecycle_cs );
    EnterCriticalSection( &queue->cs );
    dispatcher_queue_timer_disarm( queue, impl );
    LeaveCriticalSection( &queue->cs );
    dispatcher_queue_timer_hi_join( queue, impl );
    LeaveCriticalSection( &impl->lifecycle_cs );
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue_timer_add_Tick( IDispatcherQueueTimer *iface,
        __FITypedEventHandler_2_Windows__CSystem__CDispatcherQueueTimer_IInspectable *handler, EventRegistrationToken *token )
{
    struct dispatcher_queue_timer *impl = impl_from_IDispatcherQueueTimer( iface );
    struct dispatcher_event_handler *entry;
    TRACE( "timer %p handler %p\n", iface, handler );
    if (!handler) return E_INVALIDARG;
    if (!(entry = calloc( 1, sizeof(*entry) ))) return E_OUTOFMEMORY;
    entry->handler = (IUnknown *)handler;
    IUnknown_AddRef( entry->handler );
    entry->token.value = InterlockedIncrement64( &impl->queue->next_token );
    list_add_tail( &impl->handlers, &entry->entry );
    if (token) *token = entry->token;
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue_timer_remove_Tick( IDispatcherQueueTimer *iface, EventRegistrationToken token )
{
    struct dispatcher_queue_timer *impl = impl_from_IDispatcherQueueTimer( iface );
    struct dispatcher_event_handler *entry, *tmp;
    LIST_FOR_EACH_ENTRY_SAFE( entry, tmp, &impl->handlers, struct dispatcher_event_handler, entry )
    {
        if (entry->token.value == token.value)
        {
            list_remove( &entry->entry );
            IUnknown_Release( entry->handler );
            free( entry );
            return S_OK;
        }
    }
    return E_INVALIDARG;
}

static const struct IDispatcherQueueTimerVtbl dispatcher_queue_timer_vtbl =
{
    dispatcher_queue_timer_QueryInterface,
    dispatcher_queue_timer_AddRef,
    dispatcher_queue_timer_Release,
    /* IInspectable methods */
    dispatcher_queue_timer_GetIids,
    dispatcher_queue_timer_GetRuntimeClassName,
    dispatcher_queue_timer_GetTrustLevel,
    /* IDispatcherQueueTimer methods */
    dispatcher_queue_timer_get_Interval,
    dispatcher_queue_timer_put_Interval,
    dispatcher_queue_timer_get_IsRunning,
    dispatcher_queue_timer_get_IsRepeating,
    dispatcher_queue_timer_put_IsRepeating,
    dispatcher_queue_timer_Start,
    dispatcher_queue_timer_Stop,
    dispatcher_queue_timer_add_Tick,
    dispatcher_queue_timer_remove_Tick,
};

/* Runs on the queue thread (WM_TIMER is delivered to the queue's window), so the Tick
 * handlers are invoked on the dispatcher queue thread as the WinRT contract requires.
 * The handler list is snapshotted first: a handler is allowed to add or remove Tick
 * handlers while it runs. */
static void dispatcher_queue_timer_tick( struct dispatcher_queue_timer *timer )
{
    struct dispatcher_queue *queue = timer->queue;
    struct dispatcher_event_handler *entry;
    IDispatcherQueueTimer *iface = &timer->IDispatcherQueueTimer_iface;
    struct list handlers = LIST_INIT( handlers );

    EnterCriticalSection( &queue->cs );
    if (!timer->repeating)
        dispatcher_queue_timer_disarm( queue, timer );
    LIST_FOR_EACH_ENTRY( entry, &timer->handlers, struct dispatcher_event_handler, entry )
    {
        struct dispatcher_event_handler *snapshot;
        if (!(snapshot = calloc( 1, sizeof(*snapshot) ))) continue;
        snapshot->handler = entry->handler;
        IUnknown_AddRef( snapshot->handler );
        list_add_tail( &handlers, &snapshot->copy );
    }
    LeaveCriticalSection( &queue->cs );

    IDispatcherQueueTimer_AddRef( iface );
    LIST_FOR_EACH_ENTRY( entry, &handlers, struct dispatcher_event_handler, copy )
    {
        __FITypedEventHandler_2_Windows__CSystem__CDispatcherQueueTimer_IInspectable *handler =
            (__FITypedEventHandler_2_Windows__CSystem__CDispatcherQueueTimer_IInspectable *)entry->handler;
        handler->lpVtbl->Invoke( handler, iface, (IInspectable *)iface );
    }
    IDispatcherQueueTimer_Release( iface );

    /* drop the snapshot refs taken above */
    while (!list_empty( &handlers ))
    {
        entry = CONTAINING_RECORD( list_head( &handlers ), struct dispatcher_event_handler, copy );
        list_remove( &entry->copy );
        IUnknown_Release( entry->handler );
        free( entry );
    }
}

/* ---------------- queue pumping ---------------- */

static struct dispatcher_queue_timer *dispatcher_queue_find_timer( struct dispatcher_queue *queue, UINT id )
{
    struct dispatcher_queue_timer *timer;
    LIST_FOR_EACH_ENTRY( timer, &queue->timers, struct dispatcher_queue_timer, entry )
        if (timer->timer_id == id) return timer;
    return NULL;
}

/* Pop the oldest item of the highest non-empty priority band.  High dispatches
 * before Normal, Normal before Low; within a band the order is FIFO. */
static struct dispatcher_queue_item *dispatcher_queue_pop( struct dispatcher_queue *queue )
{
    struct dispatcher_queue_item *item = NULL;
    unsigned int i;

    EnterCriticalSection( &queue->cs );
    for (i = 0; i < DQ_PRIORITY_COUNT; i++)
    {
        if (!list_empty( &queue->items[i] ))
        {
            item = CONTAINING_RECORD( list_head( &queue->items[i] ), struct dispatcher_queue_item, entry );
            list_remove( &item->entry );
            break;
        }
    }
    LeaveCriticalSection( &queue->cs );
    return item;
}

static BOOL dispatcher_queue_has_items( struct dispatcher_queue *queue )
{
    unsigned int i;
    BOOL more = FALSE;

    EnterCriticalSection( &queue->cs );
    for (i = 0; i < DQ_PRIORITY_COUNT; i++)
        if (!list_empty( &queue->items[i] )) { more = TRUE; break; }
    LeaveCriticalSection( &queue->cs );
    return more;
}

static void dispatcher_queue_run_next( struct dispatcher_queue *queue )
{
    struct dispatcher_queue_item *item = dispatcher_queue_pop( queue );

    if (!item) return;
    {
        static LONG dq_cnt;
        LONG n = InterlockedIncrement( &dq_cnt );
        if (n <= 400) DQDBG( "run#%ld handler %p vtbl %p slot3 %p\n", (long)n, (void *)item->handler,
                             item->handler ? *(void **)item->handler : NULL,
                             item->handler ? *(void **)*(void **)item->handler : NULL );
    }
    TRACE( "dispatcher_queue_run_next: invoking handler %p\n", item->handler );
    IDispatcherQueueHandler_Invoke( item->handler );
    IDispatcherQueueHandler_Release( item->handler );
    free( item );
}

static void dispatcher_queue_drain( struct dispatcher_queue *queue )
{
    struct dispatcher_queue_item *item;

    while ((item = dispatcher_queue_pop( queue )))
    {
        IDispatcherQueueHandler_Invoke( item->handler );
        IDispatcherQueueHandler_Release( item->handler );
        free( item );
    }
}

static void dispatcher_queue_fire_shutdown_events( struct dispatcher_queue *queue, boolean starting )
{
    struct list *list = starting ? &queue->shutdown_starting : &queue->shutdown_completed;
    struct dispatcher_event_handler *entry;
    IDispatcherQueue *iface = &queue->IDispatcherQueue_iface;

    IDispatcherQueue_AddRef( iface );
    if (starting)
    {
        LIST_FOR_EACH_ENTRY( entry, list, struct dispatcher_event_handler, entry )
        {
            ITypedEventHandler_DispatcherQueue_DispatcherQueueShutdownStartingEventArgs *handler =
                (void *)entry->handler;
            handler->lpVtbl->Invoke( handler, iface, NULL );
        }
    }
    else
    {
        LIST_FOR_EACH_ENTRY( entry, list, struct dispatcher_event_handler, entry )
        {
            ITypedEventHandler_DispatcherQueue_IInspectable *handler = (void *)entry->handler;
            handler->lpVtbl->Invoke( handler, iface, NULL );
        }
    }
    IDispatcherQueue_Release( iface );
}

static HRESULT dispatcher_queue_shutdown_drain( struct dispatcher_queue *queue )
{
    if (!queue) return S_OK;
    EnterCriticalSection( &queue->cs );
    if (queue->shutdown)
    {
        LeaveCriticalSection( &queue->cs );
        return S_OK;
    }
    queue->shutdown = TRUE;
    LeaveCriticalSection( &queue->cs );
    if (queue->hwnd) SendMessageW( queue->hwnd, DQMSG_SHUTDOWN, 0, 0 );
    return S_OK;
}

static void dispatcher_queue_shutdown_complete( struct dispatcher_queue *queue )
{
    if (!queue) return;
    if (queue->hwnd) SendMessageW( queue->hwnd, DQMSG_SHUTDOWN_COMPLETED, 0, 0 );
}

static HRESULT dispatcher_queue_shutdown( struct dispatcher_queue *queue )
{
    if (!queue) return S_OK;
    EnterCriticalSection( &queue->cs );
    if (queue->shutdown)
    {
        LeaveCriticalSection( &queue->cs );
        return S_OK;
    }
    queue->shutdown = TRUE;
    LeaveCriticalSection( &queue->cs );
    if (queue->hwnd)
    {
        SendMessageW( queue->hwnd, DQMSG_SHUTDOWN, 0, 0 );
        SendMessageW( queue->hwnd, DQMSG_SHUTDOWN_COMPLETED, 0, 0 );
    }
    if (queue->dedicated && queue->tid) PostThreadMessageW( queue->tid, WM_QUIT, 0, 0 );
    return S_OK;
}

static LRESULT WINAPI dispatcher_queue_wndproc( HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam )
{
    struct dispatcher_queue *queue = (struct dispatcher_queue *)GetWindowLongPtrW( hwnd, GWLP_USERDATA );

    switch (msg)
    {
    case DQMSG_RUN:
        TRACE( "run tid %04lx\n", GetCurrentThreadId() );
        dispatcher_queue_run_next( queue );
        /* One DQMSG_RUN is posted per enqueue; keep the pump running while the
         * priority bands still hold work. */
        if (dispatcher_queue_has_items( queue )) PostMessageW( hwnd, DQMSG_RUN, 0, 0 );
        return 0;

    case DQMSG_SHUTDOWN:
        dispatcher_queue_fire_shutdown_events( queue, TRUE );
        dispatcher_queue_drain( queue );
        return 0;

    case DQMSG_SHUTDOWN_COMPLETED:
        dispatcher_queue_fire_shutdown_events( queue, FALSE );
        return 0;

    case DQMSG_DESTROY:
        {
            struct dispatcher_queue_timer *timer, *tmp;
            struct dispatcher_queue_item *item;
            EnterCriticalSection( &queue->cs );
            LIST_FOR_EACH_ENTRY_SAFE( timer, tmp, &queue->timers, struct dispatcher_queue_timer, entry )
                if (timer->running) dispatcher_queue_timer_disarm( queue, timer );
            LeaveCriticalSection( &queue->cs );
            while ((item = dispatcher_queue_pop( queue )))
            {
                IDispatcherQueueHandler_Release( item->handler );
                free( item );
            }
            queue->hwnd = NULL;
            DestroyWindow( hwnd );
        }
        return 0;

    case WM_TIMER:          /* coarse (SetTimer) tick */
    case DQMSG_TIMER_HI:    /* high-resolution pump tick */
        {
            struct dispatcher_queue_timer *timer;
            EnterCriticalSection( &queue->cs );
            timer = dispatcher_queue_find_timer( queue, (UINT)wparam );
            if (timer) IDispatcherQueueTimer_AddRef( &timer->IDispatcherQueueTimer_iface );
            LeaveCriticalSection( &queue->cs );
            if (timer)
            {
                dispatcher_queue_timer_tick( timer );
                IDispatcherQueueTimer_Release( &timer->IDispatcherQueueTimer_iface );
            }
        }
        return 0;

    case WM_NCDESTROY:
        SetWindowLongPtrW( hwnd, GWLP_USERDATA, 0 );
        return 0;
    }
    return DefWindowProcW( hwnd, msg, wparam, lparam );
}

static HRESULT dispatcher_queue_bind_thread( struct dispatcher_queue *queue )
{
    static const WCHAR class_name[] = L"wineCoreMessagingDispatcherQueue";
    static WNDCLASSEXW wc = { sizeof(wc) };
    static volatile LONG class_registered;
    HINSTANCE inst = GetModuleHandleW( NULL );

    if (!InterlockedExchange( &class_registered, 1 ))
    {
        wc.style = 0;
        wc.lpfnWndProc = dispatcher_queue_wndproc;
        wc.hInstance = inst;
        wc.lpszClassName = class_name;
        if (!RegisterClassExW( &wc )) return E_FAIL;
    }

    queue->tid = GetCurrentThreadId();
    queue->hwnd = CreateWindowExW( 0, class_name, NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, inst, NULL );
    if (!queue->hwnd) return E_FAIL;
    SetWindowLongPtrW( queue->hwnd, GWLP_USERDATA, (LPARAM)queue );
    TRACE( "bind tid %04lx hwnd %p\n", GetCurrentThreadId(), queue->hwnd );

    InitOnceExecuteOnce( &dispatcher_queue_init_once, dispatcher_queue_init_once_cb, NULL, NULL );
    EnterCriticalSection( &dispatcher_queue_list_lock );
    list_add_tail( &dispatcher_queue_obj_list, &queue->tid_entry );
    LeaveCriticalSection( &dispatcher_queue_list_lock );
    return S_OK;
}

static struct dispatcher_queue *dispatcher_queue_alloc(void)
{
    struct dispatcher_queue *queue;
    unsigned int i;

    if (!(queue = calloc( 1, sizeof(*queue) ))) return NULL;
    queue->IDispatcherQueue_iface.lpVtbl = &dispatcher_queue_vtbl;
    queue->IDispatcherQueue2_iface.lpVtbl = &dispatcher_queue2_vtbl;
    queue->IMicrosoftUiDispatcherQueue3_iface.lpVtbl = (const IInspectableVtbl *)dispatcher_queue3_vtbl;
    queue->IMicrosoftUiDispatcherQueueInternal_iface.lpVtbl = (const IInspectableVtbl *)dispatcher_queue_internal_vtbl;
    queue->IWeakReferenceSource_iface.lpVtbl = (const IUnknownVtbl *)dq_weak_source_vtbl;
    InitOnceExecuteOnce( &dispatcher_queue_init_once, dispatcher_queue_init_once_cb, NULL, NULL );
    queue->ref = 1;
    queue->tid = 0;
    queue->hwnd = NULL;
    InitializeCriticalSection( &queue->cs );
    for (i = 0; i < DQ_PRIORITY_COUNT; i++) list_init( &queue->items[i] );
    list_init( &queue->timers );
    list_init( &queue->shutdown_starting );
    list_init( &queue->shutdown_completed );
    list_init( &queue->tid_entry );
    return queue;
}

struct dq_dedicated_thread_init
{
    struct dispatcher_queue *queue;
    HANDLE ready;
    HRESULT hr;
};

static DWORD WINAPI dispatcher_queue_thread_proc( void *param )
{
    struct dq_dedicated_thread_init *init = param;
    struct dispatcher_queue *queue = init->queue;
    MSG msg;

    init->hr = dispatcher_queue_bind_thread( queue );
    if (SUCCEEDED( init->hr )) IDispatcherQueue_AddRef( &queue->IDispatcherQueue_iface );
    SetEvent( init->ready );
    if (FAILED( init->hr )) return 0;

    while (GetMessageW( &msg, NULL, 0, 0 ))
    {
        TranslateMessage( &msg );
        DispatchMessageW( &msg );
    }
    if (queue->hwnd) SendMessageW( queue->hwnd, DQMSG_DESTROY, 0, 0 );
    IDispatcherQueue_Release( &queue->IDispatcherQueue_iface );
    return 0;
}

static HRESULT dispatcher_queue_create_dedicated( struct dispatcher_queue **out )
{
    struct dq_dedicated_thread_init init;
    HANDLE thread;
    DWORD tid;

    if (!(*out = dispatcher_queue_alloc())) return E_OUTOFMEMORY;
    (*out)->dedicated = TRUE;
    init.queue = *out;
    init.hr = E_FAIL;
    if (!(init.ready = CreateEventW( NULL, TRUE, FALSE, NULL )))
    {
        free( *out );
        return E_OUTOFMEMORY;
    }
    if (!(thread = CreateThread( NULL, 0, dispatcher_queue_thread_proc, &init, 0, &tid )))
    {
        CloseHandle( init.ready );
        free( *out );
        return E_FAIL;
    }
    CloseHandle( thread );
    WaitForSingleObject( init.ready, INFINITE );
    CloseHandle( init.ready );
    if (FAILED( init.hr ))
    {
        free( *out );
        *out = NULL;
    }
    return init.hr;
}

static HRESULT WINAPI dispatcher_queue_CreateTimer( IDispatcherQueue *iface, IDispatcherQueueTimer **result )
{
    TRACE( "queue %p tid %lu\n", iface, GetCurrentThreadId() );
    struct dispatcher_queue *queue = impl_from_IDispatcherQueue( iface );
    struct dispatcher_queue_timer *timer;

    TRACE( "iface %p, result %p.\n", iface, result );
    if (!result) return E_POINTER;
    if (!(timer = calloc( 1, sizeof(*timer) ))) return E_OUTOFMEMORY;
    timer->IDispatcherQueueTimer_iface.lpVtbl = &dispatcher_queue_timer_vtbl;
    timer->IWeakReferenceSource_iface.lpVtbl = (const IUnknownVtbl *)dqt_weak_source_vtbl;
    timer->queue = queue;
    IDispatcherQueue_AddRef( &queue->IDispatcherQueue_iface );
    timer->ref = 1;
    list_init( &timer->handlers );
    InitializeCriticalSection( &timer->lifecycle_cs );
    EnterCriticalSection( &queue->cs );
    list_add_tail( &queue->timers, &timer->entry );
    LeaveCriticalSection( &queue->cs );
    *result = &timer->IDispatcherQueueTimer_iface;
    return S_OK;
}

static HRESULT dispatcher_queue_try_enqueue( struct dispatcher_queue *queue, DispatcherQueuePriority priority,
        IDispatcherQueueHandler *callback, boolean *result )
{
    struct dispatcher_queue_item *item;

    TRACE( "queue %p, priority %d, callback %p, result %p.\n", queue, priority, callback, result );
    if (!callback || !result) return E_INVALIDARG;

    EnterCriticalSection( &queue->cs );
    if (queue->shutdown)
    {
        LeaveCriticalSection( &queue->cs );
        *result = FALSE;
        return S_OK;
    }
    if (!(item = calloc( 1, sizeof(*item) )))
    {
        LeaveCriticalSection( &queue->cs );
        return E_OUTOFMEMORY;
    }
    item->handler = callback;
    IDispatcherQueueHandler_AddRef( callback );
    list_add_tail( &queue->items[dq_priority_index( priority )], &item->entry );
    LeaveCriticalSection( &queue->cs );

    TRACE( "enqueue tid %04x hwnd %p prio %u callback %p\n", (unsigned int)GetCurrentThreadId(), queue->hwnd, priority, callback );
    if (!queue->hwnd || !PostMessageW( queue->hwnd, DQMSG_RUN, 0, 0 ))
    {
        /* queue window gone: run inline to keep the callback contract */
        dispatcher_queue_run_next( queue );
    }
    dispatcher_queue_notify_wake( queue );
    *result = TRUE;
    return S_OK;
}

static HRESULT WINAPI dispatcher_queue_TryEnqueue( IDispatcherQueue *iface, IDispatcherQueueHandler *callback, boolean *result )
{
    return dispatcher_queue_try_enqueue( impl_from_IDispatcherQueue( iface ), DispatcherQueuePriority_Normal, callback, result );
}
static HRESULT WINAPI dispatcher_queue_TryEnqueueWithPriority( IDispatcherQueue *iface, DispatcherQueuePriority priority,
        IDispatcherQueueHandler *callback, boolean *result )
{
    return dispatcher_queue_try_enqueue( impl_from_IDispatcherQueue( iface ), priority, callback, result );
}

static HRESULT dispatcher_queue_add_handler( struct dispatcher_queue *queue, struct list *list,
        IUnknown *handler, EventRegistrationToken *token )
{
    struct dispatcher_event_handler *entry;
    if (!handler) return E_INVALIDARG;
    if (!(entry = calloc( 1, sizeof(*entry) ))) return E_OUTOFMEMORY;
    entry->handler = handler;
    IUnknown_AddRef( entry->handler );
    entry->token.value = InterlockedIncrement64( &queue->next_token );
    list_add_tail( list, &entry->entry );
    if (token) *token = entry->token;
    return S_OK;
}

static HRESULT dispatcher_queue_remove_handler( struct dispatcher_queue *queue, struct list *list,
        EventRegistrationToken token )
{
    struct dispatcher_event_handler *entry, *tmp;
    LIST_FOR_EACH_ENTRY_SAFE( entry, tmp, list, struct dispatcher_event_handler, entry )
    {
        if (entry->token.value == token.value)
        {
            list_remove( &entry->entry );
            IUnknown_Release( entry->handler );
            free( entry );
            return S_OK;
        }
    }
    return E_INVALIDARG;
}

static HRESULT WINAPI dispatcher_queue_add_ShutdownStarting( IDispatcherQueue *iface,
        ITypedEventHandler_DispatcherQueue_DispatcherQueueShutdownStartingEventArgs *handler, EventRegistrationToken *token )
{
    struct dispatcher_queue *queue = impl_from_IDispatcherQueue( iface );
    return dispatcher_queue_add_handler( queue, &queue->shutdown_starting, (IUnknown *)handler, token );
}
static HRESULT WINAPI dispatcher_queue_remove_ShutdownStarting( IDispatcherQueue *iface, EventRegistrationToken token )
{
    struct dispatcher_queue *queue = impl_from_IDispatcherQueue( iface );
    return dispatcher_queue_remove_handler( queue, &queue->shutdown_starting, token );
}
static HRESULT WINAPI dispatcher_queue_add_ShutdownCompleted( IDispatcherQueue *iface,
        ITypedEventHandler_DispatcherQueue_IInspectable *handler, EventRegistrationToken *token )
{
    struct dispatcher_queue *queue = impl_from_IDispatcherQueue( iface );
    return dispatcher_queue_add_handler( queue, &queue->shutdown_completed, (IUnknown *)handler, token );
}
static HRESULT WINAPI dispatcher_queue_remove_ShutdownCompleted( IDispatcherQueue *iface, EventRegistrationToken token )
{
    struct dispatcher_queue *queue = impl_from_IDispatcherQueue( iface );
    return dispatcher_queue_remove_handler( queue, &queue->shutdown_completed, token );
}

static const struct IDispatcherQueueVtbl dispatcher_queue_vtbl =
{
    dispatcher_queue_QueryInterface,
    dispatcher_queue_AddRef,
    dispatcher_queue_Release,
    dispatcher_queue_GetIids,
    dispatcher_queue_GetRuntimeClassName,
    dispatcher_queue_GetTrustLevel,
    dispatcher_queue_CreateTimer,
    dispatcher_queue_TryEnqueue,
    dispatcher_queue_TryEnqueueWithPriority,
    dispatcher_queue_add_ShutdownStarting,
    dispatcher_queue_remove_ShutdownStarting,
    dispatcher_queue_add_ShutdownCompleted,
    dispatcher_queue_remove_ShutdownCompleted,
};

static HRESULT WINAPI dispatcher_queue2_QueryInterface( IDispatcherQueue2 *iface, REFIID iid, void **out )
{
    struct dispatcher_queue *impl = impl_from_IDispatcherQueue2( iface );
    return IDispatcherQueue_QueryInterface( &impl->IDispatcherQueue_iface, iid, out );
}
static ULONG WINAPI dispatcher_queue2_AddRef( IDispatcherQueue2 *iface )
{
    struct dispatcher_queue *impl = impl_from_IDispatcherQueue2( iface );
    return IDispatcherQueue_AddRef( &impl->IDispatcherQueue_iface );
}
static ULONG WINAPI dispatcher_queue2_Release( IDispatcherQueue2 *iface )
{
    struct dispatcher_queue *impl = impl_from_IDispatcherQueue2( iface );
    return IDispatcherQueue_Release( &impl->IDispatcherQueue_iface );
}
static HRESULT WINAPI dispatcher_queue2_GetIids( IDispatcherQueue2 *iface, ULONG *c, IID **i )
{
    /* Both interfaces of the aggregate report the same projected interface set. */
    return dispatcher_queue_fill_iids( dispatcher_queue_iids, ARRAY_SIZE( dispatcher_queue_iids ), c, i );
}
static HRESULT WINAPI dispatcher_queue2_GetRuntimeClassName( IDispatcherQueue2 *iface, HSTRING *n )
{
    return WindowsCreateString( RuntimeClass_Windows_System_DispatcherQueue,
                                ARRAY_SIZE( RuntimeClass_Windows_System_DispatcherQueue ) - 1, n );
}
static HRESULT WINAPI dispatcher_queue2_GetTrustLevel( IDispatcherQueue2 *iface, TrustLevel *l )
{
    if (!l) return E_POINTER;
    *l = FullTrust;
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue2_get_HasThreadAccess( IDispatcherQueue2 *iface, boolean *value )
{
    struct dispatcher_queue *impl = impl_from_IDispatcherQueue2( iface );
    if (!value) return E_POINTER;
    *value = (impl->tid == GetCurrentThreadId());
    return S_OK;
}

static const struct IDispatcherQueue2Vtbl dispatcher_queue2_vtbl =
{
    dispatcher_queue2_QueryInterface,
    dispatcher_queue2_AddRef,
    dispatcher_queue2_Release,
    dispatcher_queue2_GetIids,
    dispatcher_queue2_GetRuntimeClassName,
    dispatcher_queue2_GetTrustLevel,
    dispatcher_queue2_get_HasThreadAccess,
};

static HRESULT WINAPI dispatcher_queue3_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct dispatcher_queue *impl = impl_from_IMicrosoftUiDispatcherQueue3( iface );
    return IDispatcherQueue_QueryInterface( &impl->IDispatcherQueue_iface, iid, out );
}
static ULONG WINAPI dispatcher_queue3_AddRef( IInspectable *iface )
{
    struct dispatcher_queue *impl = impl_from_IMicrosoftUiDispatcherQueue3( iface );
    return IDispatcherQueue_AddRef( &impl->IDispatcherQueue_iface );
}
static ULONG WINAPI dispatcher_queue3_Release( IInspectable *iface )
{
    struct dispatcher_queue *impl = impl_from_IMicrosoftUiDispatcherQueue3( iface );
    return IDispatcherQueue_Release( &impl->IDispatcherQueue_iface );
}
static HRESULT WINAPI dispatcher_queue3_GetIids( IInspectable *iface, ULONG *c, IID **i )
{
    return dispatcher_queue_fill_iids( dispatcher_queue_iids, ARRAY_SIZE( dispatcher_queue_iids ), c, i );
}
static HRESULT WINAPI dispatcher_queue3_GetRuntimeClassName( IInspectable *iface, HSTRING *n )
{
    return WindowsCreateString( RuntimeClass_Windows_System_DispatcherQueue,
                                ARRAY_SIZE( RuntimeClass_Windows_System_DispatcherQueue ) - 1, n );
}
static HRESULT WINAPI dispatcher_queue3_GetTrustLevel( IInspectable *iface, TrustLevel *l )
{
    if (!l) return E_POINTER;
    *l = FullTrust;
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue3_EnqueueEventLoopExit( IInspectable *iface )
{
    struct dispatcher_queue *impl = impl_from_IMicrosoftUiDispatcherQueue3( iface );
    TRACE( "iface %p\n", iface );
    if (impl->tid) PostThreadMessageW( impl->tid, WM_QUIT, 0, 0 );
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue3_EnsureSystemDispatcherQueue( IInspectable *iface )
{
    TRACE( "iface %p\n", iface );
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue3_RunEventLoop( IInspectable *iface )
{
    MSG msg;
    TRACE( "iface %p\n", iface );
    while (GetMessageW( &msg, NULL, 0, 0 ) > 0)
    {
        TranslateMessage( &msg );
        DispatchMessageW( &msg );
    }
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue3_RunEventLoopWithOptions( IInspectable *iface, UINT32 options, void *reserved )
{
    TRACE( "iface %p options %u\n", iface, options );
    return dispatcher_queue3_RunEventLoop( iface );
}
static HRESULT WINAPI dispatcher_queue3_add_FrameworkShutdownStarting( IInspectable *iface,
        IUnknown *handler, EventRegistrationToken *token )
{
    struct dispatcher_queue *impl = impl_from_IMicrosoftUiDispatcherQueue3( iface );
    TRACE( "iface %p handler %p token %p\n", iface, handler, token );
    return dispatcher_queue_add_handler( impl, &impl->shutdown_starting, handler, token );
}
static HRESULT WINAPI dispatcher_queue3_remove_FrameworkShutdownStarting( IInspectable *iface,
        EventRegistrationToken token )
{
    struct dispatcher_queue *impl = impl_from_IMicrosoftUiDispatcherQueue3( iface );
    return dispatcher_queue_remove_handler( impl, &impl->shutdown_starting, token );
}
static HRESULT WINAPI dispatcher_queue3_add_FrameworkShutdownCompleted( IInspectable *iface,
        IUnknown *handler, EventRegistrationToken *token )
{
    struct dispatcher_queue *impl = impl_from_IMicrosoftUiDispatcherQueue3( iface );
    TRACE( "iface %p handler %p token %p\n", iface, handler, token );
    return dispatcher_queue_add_handler( impl, &impl->shutdown_completed, handler, token );
}
static HRESULT WINAPI dispatcher_queue3_remove_FrameworkShutdownCompleted( IInspectable *iface,
        EventRegistrationToken token )
{
    struct dispatcher_queue *impl = impl_from_IMicrosoftUiDispatcherQueue3( iface );
    return dispatcher_queue_remove_handler( impl, &impl->shutdown_completed, token );
}

static const void *const dispatcher_queue3_vtbl[] =
{
    dispatcher_queue3_QueryInterface,
    dispatcher_queue3_AddRef,
    dispatcher_queue3_Release,
    dispatcher_queue3_GetIids,
    dispatcher_queue3_GetRuntimeClassName,
    dispatcher_queue3_GetTrustLevel,
    dispatcher_queue3_EnqueueEventLoopExit,
    dispatcher_queue3_EnsureSystemDispatcherQueue,
    dispatcher_queue3_RunEventLoop,
    dispatcher_queue3_RunEventLoopWithOptions,
    dispatcher_queue3_add_FrameworkShutdownStarting,
    dispatcher_queue3_remove_FrameworkShutdownStarting,
    dispatcher_queue3_add_FrameworkShutdownCompleted,
    dispatcher_queue3_remove_FrameworkShutdownCompleted,
};

static HRESULT WINAPI dispatcher_queue_internal_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct dispatcher_queue *impl = impl_from_IMicrosoftUiDispatcherQueueInternal( iface );
    return IDispatcherQueue_QueryInterface( &impl->IDispatcherQueue_iface, iid, out );
}
static ULONG WINAPI dispatcher_queue_internal_AddRef( IInspectable *iface )
{
    struct dispatcher_queue *impl = impl_from_IMicrosoftUiDispatcherQueueInternal( iface );
    return IDispatcherQueue_AddRef( &impl->IDispatcherQueue_iface );
}
static ULONG WINAPI dispatcher_queue_internal_Release( IInspectable *iface )
{
    struct dispatcher_queue *impl = impl_from_IMicrosoftUiDispatcherQueueInternal( iface );
    return IDispatcherQueue_Release( &impl->IDispatcherQueue_iface );
}
static HRESULT WINAPI dispatcher_queue_internal_GetIids( IInspectable *iface, ULONG *c, IID **i )
{
    return dispatcher_queue_fill_iids( dispatcher_queue_iids, ARRAY_SIZE( dispatcher_queue_iids ), c, i );
}
static HRESULT WINAPI dispatcher_queue_internal_GetRuntimeClassName( IInspectable *iface, HSTRING *n )
{
    return WindowsCreateString( RuntimeClass_Windows_System_DispatcherQueue,
                                ARRAY_SIZE( RuntimeClass_Windows_System_DispatcherQueue ) - 1, n );
}
static HRESULT WINAPI dispatcher_queue_internal_GetTrustLevel( IInspectable *iface, TrustLevel *l )
{
    if (!l) return E_POINTER;
    *l = FullTrust;
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue_internal_add_Shutdown( IInspectable *iface,
        IUnknown *handler, EventRegistrationToken *token )
{
    struct dispatcher_queue *impl = impl_from_IMicrosoftUiDispatcherQueueInternal( iface );
    TRACE( "iface %p handler %p token %p\n", iface, handler, token );
    return dispatcher_queue_add_handler( impl, &impl->shutdown_starting, handler, token );
}
static HRESULT WINAPI dispatcher_queue_internal_remove_Shutdown( IInspectable *iface,
        EventRegistrationToken token )
{
    struct dispatcher_queue *impl = impl_from_IMicrosoftUiDispatcherQueueInternal( iface );
    TRACE( "iface %p token %I64d\n", iface, token.value );
    return dispatcher_queue_remove_handler( impl, &impl->shutdown_starting, token );
}

static const void *const dispatcher_queue_internal_vtbl[] =
{
    dispatcher_queue_internal_QueryInterface,
    dispatcher_queue_internal_AddRef,
    dispatcher_queue_internal_Release,
    dispatcher_queue_internal_GetIids,
    dispatcher_queue_internal_GetRuntimeClassName,
    dispatcher_queue_internal_GetTrustLevel,
    dispatcher_queue_internal_add_Shutdown,
    dispatcher_queue_internal_remove_Shutdown,
};

static HRESULT WINAPI dq_weak_ref_QueryInterface( IUnknown *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IWeakReference_local ))
    {
        *out = iface;
        IUnknown_AddRef( iface );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI dq_weak_ref_AddRef( IUnknown *iface )
{
    struct dq_weak_ref *wr = (struct dq_weak_ref *)iface;
    return InterlockedIncrement( &wr->ref );
}

static ULONG WINAPI dq_weak_ref_Release( IUnknown *iface )
{
    struct dq_weak_ref *wr = (struct dq_weak_ref *)iface;
    ULONG ref = InterlockedDecrement( &wr->ref );
    if (!ref) free( wr );
    return ref;
}

static HRESULT WINAPI dq_weak_ref_Resolve( IUnknown *iface, REFIID iid, IInspectable **out )
{
    struct dq_weak_ref *wr = (struct dq_weak_ref *)iface;
    HRESULT hr = S_OK;
    if (!out) return E_POINTER;
    *out = NULL;
    EnterCriticalSection( &dispatcher_queue_list_lock );
    if (wr->queue)
    {
        LONG r = wr->queue->ref;
        while (r > 0 && InterlockedCompareExchange( &wr->queue->ref, r + 1, r ) != r)
            r = wr->queue->ref;
        if (r > 0)
        {
            hr = IDispatcherQueue_QueryInterface( &wr->queue->IDispatcherQueue_iface, iid, (void **)out );
            IDispatcherQueue_Release( &wr->queue->IDispatcherQueue_iface );
        }
    }
    LeaveCriticalSection( &dispatcher_queue_list_lock );
    return hr;
}

static const void *const dq_weak_ref_vtbl[] =
{
    dq_weak_ref_QueryInterface,
    dq_weak_ref_AddRef,
    dq_weak_ref_Release,
    dq_weak_ref_Resolve,
};

static HRESULT WINAPI dq_weak_source_QueryInterface( IUnknown *iface, REFIID iid, void **out )
{
    struct dispatcher_queue *impl = impl_from_IWeakReferenceSource( iface );
    return IDispatcherQueue_QueryInterface( &impl->IDispatcherQueue_iface, iid, out );
}

static ULONG WINAPI dq_weak_source_AddRef( IUnknown *iface )
{
    struct dispatcher_queue *impl = impl_from_IWeakReferenceSource( iface );
    return IDispatcherQueue_AddRef( &impl->IDispatcherQueue_iface );
}

static ULONG WINAPI dq_weak_source_Release( IUnknown *iface )
{
    struct dispatcher_queue *impl = impl_from_IWeakReferenceSource( iface );
    return IDispatcherQueue_Release( &impl->IDispatcherQueue_iface );
}

static HRESULT WINAPI dq_weak_source_GetWeakReference( IUnknown *iface, IUnknown **out )
{
    struct dispatcher_queue *impl = impl_from_IWeakReferenceSource( iface );
    struct dq_weak_ref *wr;
    if (!out) return E_POINTER;
    *out = NULL;
    EnterCriticalSection( &dispatcher_queue_list_lock );
    if (!impl->weak_ref)
    {
        if (!(wr = calloc( 1, sizeof(*wr) )))
        {
            LeaveCriticalSection( &dispatcher_queue_list_lock );
            return E_OUTOFMEMORY;
        }
        wr->lpVtbl = dq_weak_ref_vtbl;
        wr->ref = 1;
        wr->queue = impl;
        impl->weak_ref = wr;
    }
    wr = impl->weak_ref;
    InterlockedIncrement( &wr->ref );
    LeaveCriticalSection( &dispatcher_queue_list_lock );
    *out = (IUnknown *)wr;
    return S_OK;
}

static const void *const dq_weak_source_vtbl[] =
{
    dq_weak_source_QueryInterface,
    dq_weak_source_AddRef,
    dq_weak_source_Release,
    dq_weak_source_GetWeakReference,
};

/* CoreMessagingXP (the WinAppSDK-lifted CoreMessaging) keeps its own
 * per-thread DispatcherQueue registry behind its WinUI* exports.  XAML and
 * dcompi fetch the queue through WinUIGetDispatcherQueueForCurrentThread,
 * which always returns S_OK and hands back NULL when that registry has no
 * queue for the thread; the lifted Compositor then dereferences the NULL
 * (dcompi RVA 0x7592d, inside Compositor::RuntimeClassInitialize).  Mirror
 * the native Microsoft.UI.Dispatching implementation, which routes
 * controller creation into CoreMessagingXP: after creating our own queue,
 * also create its controller so its registry sees this thread's queue.
 * Best-effort: CoreMessagingXP may be absent (UWP-only prefixes), and its
 * create errors out when a queue already exists there.  The controller is
 * held for the thread's lifetime: releasing it destroys the registered
 * queue.  The module lookup is done once under INIT_ONCE; it only probes an
 * already-loaded CoreMessagingXP.dll (never force-loads a native module) and
 * pins the found module so the cached export pointer stays valid.  Each
 * thread's controller lives in an FLS slot whose exit callback releases it,
 * so repeated queue creation on one thread is a no-op and thread exit does
 * not leak the controller. */
struct dispatcher_queue_cmxp_thread
{
    void *controller;
};

struct dispatcher_queue_cmxp_state
{
    HRESULT (WINAPI *create_controller)( const void *options, void **controller );
    ULONG fls_index;
};

static INIT_ONCE dispatcher_queue_cmxp_once = INIT_ONCE_STATIC_INIT;
static struct dispatcher_queue_cmxp_state dispatcher_queue_cmxp_state;

static VOID NTAPI dispatcher_queue_cmxp_fls_callback( void *ptr )
{
    struct dispatcher_queue_cmxp_thread *bridge = ptr;

    if (!bridge) return;
    if (bridge->controller) IUnknown_Release( (IUnknown *)bridge->controller );
    free( bridge );
}

static BOOL CALLBACK dispatcher_queue_cmxp_init_cb( INIT_ONCE *once, void *param, void **context )
{
    HMODULE cmxp = NULL;
    HRESULT (WINAPI *create_controller)( const void *options, void **controller );
    ULONG index;

    if (!GetModuleHandleExW( GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             L"CoreMessagingXP.dll", &cmxp ) || !cmxp)
        return TRUE;
    create_controller = (HRESULT (WINAPI *)( const void *, void **))
            GetProcAddress( cmxp, "WinUICreateDispatcherQueueController" );
    if (!create_controller) return TRUE;
    /* Retain the module for this DLL's lifetime without forcing it to load. */
    if (!GetModuleHandleExW( GET_MODULE_HANDLE_EX_FLAG_PIN, L"CoreMessagingXP.dll", &cmxp ))
        return TRUE;
    if (RtlFlsAlloc( dispatcher_queue_cmxp_fls_callback, &index ) != 0) return TRUE;

    dispatcher_queue_cmxp_state.create_controller = create_controller;
    dispatcher_queue_cmxp_state.fls_index = index;
    return TRUE;
}

static void dispatcher_queue_bridge_cmxp( void )
{
    struct dispatcher_queue_cmxp_thread *bridge = NULL;
    DispatcherQueueOptions options = { sizeof(options), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE };
    void *controller = NULL;
    ULONG index;

    InitOnceExecuteOnce( &dispatcher_queue_cmxp_once, dispatcher_queue_cmxp_init_cb, NULL, NULL );
    if (!dispatcher_queue_cmxp_state.create_controller) return;

    index = dispatcher_queue_cmxp_state.fls_index;
    RtlFlsGetValue( index, (void **)&bridge );
    if (bridge) return;
    if (!(bridge = calloc( 1, sizeof(*bridge) ))) return;
    if (FAILED( dispatcher_queue_cmxp_state.create_controller( &options, &controller ) ))
    {
        free( bridge );
        return;
    }
    bridge->controller = controller;
    if (RtlFlsSetValue( index, bridge ) != 0)
    {
        if (controller) IUnknown_Release( (IUnknown *)controller );
        free( bridge );
    }
}

static HRESULT dispatcher_queue_create_current( struct dispatcher_queue **out )
{
    struct dispatcher_queue *queue;
    HRESULT hr;

    if (!(queue = dispatcher_queue_alloc())) return E_OUTOFMEMORY;
    if (FAILED( hr = dispatcher_queue_bind_thread( queue ) ))
    {
        DeleteCriticalSection( &queue->cs );
        free( queue );
        return hr;
    }
    *out = queue;
    dispatcher_queue_bridge_cmxp();
    return S_OK;
}

struct dispatcher_queue_controller
{
    IDispatcherQueueController IDispatcherQueueController_iface;
    const void *IDispatcherQueueController2_vtbl;
    struct dispatcher_queue *queue;
    IAsyncAction *shutdown_action;
    DispatcherQueueOptions options;
    LONG ref;
};

static inline struct dispatcher_queue_controller *impl_from_IDispatcherQueueController( IDispatcherQueueController *iface )
{
    return CONTAINING_RECORD( iface, struct dispatcher_queue_controller, IDispatcherQueueController_iface );
}

static inline struct dispatcher_queue_controller *impl_from_IDispatcherQueueController2( void *iface )
{
    return CONTAINING_RECORD( iface, struct dispatcher_queue_controller, IDispatcherQueueController2_vtbl );
}

static const GUID IID_IMicrosoftDispatcherQueueController = {0xbce8178d, 0x2183, 0x584c, {0x9e, 0x5b, 0xf9, 0x36, 0x6f, 0x6a, 0xe4, 0x84}};
static const GUID IID_IMicrosoftDispatcherQueueController2 = {0x4c68ee2a, 0x1cb1, 0x5591, {0xa3, 0xa2, 0x9b, 0x59, 0x0b, 0x8f, 0x8b, 0x9a}};

static HRESULT WINAPI dispatcher_queue_controller_QueryInterface( IDispatcherQueueController *iface, REFIID iid, void **out )
{
    struct dispatcher_queue_controller *impl = impl_from_IDispatcherQueueController( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IDispatcherQueueController ) ||
        IsEqualGUID( iid, &IID_IMicrosoftDispatcherQueueController ))
    {
        *out = &impl->IDispatcherQueueController_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IMicrosoftDispatcherQueueController2 ))
    {
        *out = &impl->IDispatcherQueueController2_vtbl;
        IDispatcherQueueController_AddRef( &impl->IDispatcherQueueController_iface );
        return S_OK;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI dispatcher_queue_controller2_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct dispatcher_queue_controller *impl = impl_from_IDispatcherQueueController2( iface );
    return IDispatcherQueueController_QueryInterface( &impl->IDispatcherQueueController_iface, iid, out );
}
static ULONG WINAPI dispatcher_queue_controller2_AddRef( void *iface )
{
    struct dispatcher_queue_controller *impl = impl_from_IDispatcherQueueController2( iface );
    return IDispatcherQueueController_AddRef( &impl->IDispatcherQueueController_iface );
}
static ULONG WINAPI dispatcher_queue_controller2_Release( void *iface )
{
    struct dispatcher_queue_controller *impl = impl_from_IDispatcherQueueController2( iface );
    return IDispatcherQueueController_Release( &impl->IDispatcherQueueController_iface );
}
static HRESULT WINAPI dispatcher_queue_controller2_ShutdownQueue( void *iface )
{
    struct dispatcher_queue_controller *impl = impl_from_IDispatcherQueueController2( iface );
    TRACE( "iface %p\n", iface );
    return dispatcher_queue_shutdown( impl->queue );
}
static HRESULT WINAPI dispatcher_queue_controller_GetIids( IDispatcherQueueController *iface, ULONG *iid_count, IID **iids );
static HRESULT WINAPI dispatcher_queue_controller_GetRuntimeClassName( IDispatcherQueueController *iface, HSTRING *class_name );
static HRESULT WINAPI dispatcher_queue_controller_GetTrustLevel( IDispatcherQueueController *iface, TrustLevel *trust_level );

static const void *dispatcher_queue_controller2_vtbl_array[] =
{
    dispatcher_queue_controller2_QueryInterface,
    dispatcher_queue_controller2_AddRef,
    dispatcher_queue_controller2_Release,
    dispatcher_queue_controller_GetIids,
    dispatcher_queue_controller_GetRuntimeClassName,
    dispatcher_queue_controller_GetTrustLevel,
    dispatcher_queue_controller2_ShutdownQueue,
};

static ULONG WINAPI dispatcher_queue_controller_AddRef( IDispatcherQueueController *iface )
{
    struct dispatcher_queue_controller *impl = impl_from_IDispatcherQueueController( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing ref to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI dispatcher_queue_controller_Release( IDispatcherQueueController *iface )
{
    struct dispatcher_queue_controller *impl = impl_from_IDispatcherQueueController( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    TRACE( "iface %p decreasing ref to %lu.\n", iface, ref );

    if (!ref)
    {
        if (impl->shutdown_action) IAsyncAction_Release( impl->shutdown_action );
        if (impl->queue)
        {
            dispatcher_queue_shutdown( impl->queue );
            IDispatcherQueue_Release( &impl->queue->IDispatcherQueue_iface );
        }
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI dispatcher_queue_controller_GetIids( IDispatcherQueueController *iface, ULONG *iid_count, IID **iids )
{
    return dispatcher_queue_fill_iids( dispatcher_queue_controller_iids,
                                       ARRAY_SIZE( dispatcher_queue_controller_iids ), iid_count, iids );
}

static HRESULT WINAPI dispatcher_queue_controller_GetRuntimeClassName( IDispatcherQueueController *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_System_DispatcherQueueController,
                                ARRAY_SIZE( RuntimeClass_Windows_System_DispatcherQueueController ) - 1, class_name );
}

static HRESULT WINAPI dispatcher_queue_controller_GetTrustLevel( IDispatcherQueueController *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = FullTrust;
    return S_OK;
}

static HRESULT WINAPI dispatcher_queue_controller_get_DispatcherQueue( IDispatcherQueueController *iface, IDispatcherQueue **value )
{
    struct dispatcher_queue_controller *impl = impl_from_IDispatcherQueueController( iface );
    HRESULT hr;

    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    if (!impl->queue)
    {
        if (impl->options.threadType == DQTYPE_THREAD_DEDICATED)
            hr = dispatcher_queue_create_dedicated( &impl->queue );
        else
            hr = dispatcher_queue_create_current( &impl->queue );
        if (FAILED( hr )) return hr;
    }
    IDispatcherQueue_AddRef( &impl->queue->IDispatcherQueue_iface );
    *value = &impl->queue->IDispatcherQueue_iface;
    return S_OK;
}

static HRESULT shutdown_queue_async( IUnknown *invoker, IUnknown *param, PROPVARIANT *result, BOOL called_async )
{
    struct dispatcher_queue *queue = invoker ? impl_from_IDispatcherQueue( (IDispatcherQueue *)invoker ) : NULL;
    if (!called_async) return STATUS_PENDING;
    return dispatcher_queue_shutdown_drain( queue );
}

static void shutdown_queue_post_complete( IUnknown *invoker )
{
    struct dispatcher_queue *queue = invoker ? impl_from_IDispatcherQueue( (IDispatcherQueue *)invoker ) : NULL;
    dispatcher_queue_shutdown_complete( queue );
}

static HRESULT WINAPI dispatcher_queue_controller_ShutdownQueueAsync( IDispatcherQueueController *iface, IAsyncAction **operation )
{
    struct dispatcher_queue_controller *impl = impl_from_IDispatcherQueueController( iface );
    HRESULT hr;

    TRACE( "iface %p, operation %p\n", iface, operation );

    if (!operation) return E_POINTER;
    *operation = NULL;

    if (!impl->shutdown_action)
    {
        IUnknown *queue_unk = impl->queue ? (IUnknown *)&impl->queue->IDispatcherQueue_iface : NULL;
        hr = async_action_create_ex( queue_unk, shutdown_queue_async, shutdown_queue_post_complete, &impl->shutdown_action );
        if (FAILED( hr )) return hr;
    }

    IAsyncAction_AddRef( impl->shutdown_action );
    *operation = impl->shutdown_action;
    return S_OK;
}

static const struct IDispatcherQueueControllerVtbl dispatcher_queue_controller_vtbl =
{
    dispatcher_queue_controller_QueryInterface,
    dispatcher_queue_controller_AddRef,
    dispatcher_queue_controller_Release,
    /* IInspectable methods */
    dispatcher_queue_controller_GetIids,
    dispatcher_queue_controller_GetRuntimeClassName,
    dispatcher_queue_controller_GetTrustLevel,
    /* IDispatcherQueueController methods */
    dispatcher_queue_controller_get_DispatcherQueue,
    dispatcher_queue_controller_ShutdownQueueAsync,
};

DEFINE_IINSPECTABLE( dispatcher_queue_controller_statics, IDispatcherQueueControllerStatics, struct dispatcher_queue_controller_statics, IActivationFactory_iface )

static HRESULT WINAPI dispatcher_queue_controller_statics_CreateOnDedicatedThread( IDispatcherQueueControllerStatics *iface, IDispatcherQueueController **result )
{
    DispatcherQueueOptions opts = { sizeof(opts), DQTYPE_THREAD_DEDICATED, DQTAT_COM_NONE };
    TRACE( "iface %p, result %p\n", iface, result );
    return CreateDispatcherQueueController( opts, (PDISPATCHERQUEUECONTROLLER *)result );
}

static HRESULT WINAPI dispatcher_queue_controller_statics_CreateOnCurrentThread( IDispatcherQueueControllerStatics *iface, IDispatcherQueueController **result )
{
    DispatcherQueueOptions opts = { sizeof(opts), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE };
    TRACE( "CreateOnCurrentThread result %p, tid %lu.\n", result, GetCurrentThreadId() );
    return CreateDispatcherQueueController( opts, (PDISPATCHERQUEUECONTROLLER *)result );
}

static const void *dispatcher_queue_controller_statics_vtbl[] =
{
    dispatcher_queue_controller_statics_QueryInterface,
    dispatcher_queue_controller_statics_AddRef,
    dispatcher_queue_controller_statics_Release,
    /* IInspectable methods */
    dispatcher_queue_controller_statics_GetIids,
    dispatcher_queue_controller_statics_GetRuntimeClassName,
    dispatcher_queue_controller_statics_GetTrustLevel,
    /* IDispatcherQueueControllerStatics methods */
    dispatcher_queue_controller_statics_CreateOnDedicatedThread,
    dispatcher_queue_controller_statics_CreateOnCurrentThread,
};

static struct dispatcher_queue_controller_statics dispatcher_queue_controller_statics =
{
    {&factory_vtbl},
    {(const struct IDispatcherQueueControllerStaticsVtbl *)dispatcher_queue_controller_statics_vtbl},
    1,
};

static IActivationFactory *dispatcher_queue_controller_factory = &dispatcher_queue_controller_statics.IActivationFactory_iface;

static const GUID IID_IMicrosoftDispatcherQueueStatics = {0xcd3382ea, 0xa455, 0x5124, {0xb6, 0x3a, 0xca, 0x40, 0xd3, 0x4c, 0xa2, 0x3c}};


static HRESULT WINAPI dispatcher_queue_statics_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ) ||
        IsEqualGUID( iid, &IID_IDispatcherQueueStatics ) ||
        IsEqualGUID( iid, &IID_IMicrosoftDispatcherQueueStatics ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI dispatcher_queue_statics_AddRef( void *iface ) { return 2; }
static ULONG WINAPI dispatcher_queue_statics_Release( void *iface ) { return 1; }
static HRESULT WINAPI dispatcher_queue_statics_GetIids( void *iface, ULONG *c, IID **i )
{
    /* A runtime class factory exposes no projected interfaces of its own. */
    if (!c || !i) return E_POINTER;
    *c = 0;
    *i = NULL;
    return S_OK;
}
static HRESULT WINAPI dispatcher_queue_statics_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.System.DispatcherQueue", 30, n );
}
static HRESULT WINAPI dispatcher_queue_statics_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust; return S_OK;
}
static HRESULT WINAPI dispatcher_queue_statics_GetForCurrentThread( void *iface, IDispatcherQueue **result )
{
    struct dispatcher_queue *queue;

    if (!result) return E_POINTER;
    queue = dispatcher_queue_from_thread( GetCurrentThreadId() );
    *result = queue ? &queue->IDispatcherQueue_iface : NULL;
    TRACE( "statics GetForCurrentThread returning queue %p for tid %lu.\n", *result, GetCurrentThreadId() );
    return S_OK;
}

static const void *dispatcher_queue_statics_vtbl[] =
{
    dispatcher_queue_statics_QueryInterface,
    dispatcher_queue_statics_AddRef,
    dispatcher_queue_statics_Release,
    dispatcher_queue_statics_GetIids,
    dispatcher_queue_statics_GetRuntimeClassName,
    dispatcher_queue_statics_GetTrustLevel,
    dispatcher_queue_statics_GetForCurrentThread,
};

static struct { const void *vtbl; } dispatcher_queue_statics = { dispatcher_queue_statics_vtbl };

HRESULT WINAPI DllGetActivationFactory( HSTRING classid, IActivationFactory **factory )
{
    const WCHAR *name = WindowsGetStringRawBuffer( classid, NULL );

    TRACE( "classid %s, factory %p.\n", debugstr_hstring( classid ), factory );

    *factory = NULL;

    if (!wcscmp( name, RuntimeClass_Windows_System_DispatcherQueueController ) ||
        !wcscmp( name, L"Microsoft.UI.Dispatching.DispatcherQueueController" ))
        IActivationFactory_QueryInterface( dispatcher_queue_controller_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( name, L"Windows.System.DispatcherQueue" ) ||
             !wcscmp( name, L"Microsoft.UI.Dispatching.DispatcherQueue" ))
        *factory = (IActivationFactory *)&dispatcher_queue_statics;

    if (*factory) return S_OK;
    return E_NOINTERFACE;
}

/* Raw apiset entry for Microsoft.UI.Dispatching: return the calling thread's
 * dispatcher queue, creating one bound to this thread when it has none (native
 * GetDispatcherQueueForCurrentThread lazily creates the queue, so mirror that).
 * The activatable-class statics path already does this; the bare export was a
 * stub, which left the caller's out-pointer uninitialised. */
HRESULT WINAPI GetDispatcherQueueForCurrentThread( IDispatcherQueue **dispatcher_queue )
{
    struct dispatcher_queue *queue;
    HRESULT hr;

    if (!dispatcher_queue) return E_POINTER;
    if (!(queue = dispatcher_queue_from_thread( GetCurrentThreadId() )))
    {
        if (FAILED( hr = dispatcher_queue_create_current( &queue ) )) return hr;
        *dispatcher_queue = &queue->IDispatcherQueue_iface;
        IDispatcherQueue_AddRef( *dispatcher_queue );
    }
    else
    {
        *dispatcher_queue = &queue->IDispatcherQueue_iface;
    }
    TRACE( "returning queue %p for tid %lu.\n", *dispatcher_queue, GetCurrentThreadId() );
    return S_OK;
}

HRESULT WINAPI CreateDispatcherQueueController( DispatcherQueueOptions options, PDISPATCHERQUEUECONTROLLER *queue_controller )
{
    struct dispatcher_queue_controller *impl;

    FIXME( "options.dwSize = %lu, options.threadType = %d, options.apartmentType = %d, queue_controller %p semi-stub!\n",
            options.dwSize, options.threadType, options.apartmentType, queue_controller );

    if (!queue_controller) return E_POINTER;
    if (options.dwSize != sizeof( DispatcherQueueOptions )) return E_INVALIDARG;
    if (options.threadType != DQTYPE_THREAD_DEDICATED && options.threadType != DQTYPE_THREAD_CURRENT) return E_INVALIDARG;
    if (!(impl = calloc( 1, sizeof( *impl ) ))) return E_OUTOFMEMORY;

    impl->IDispatcherQueueController_iface.lpVtbl = &dispatcher_queue_controller_vtbl;
    impl->IDispatcherQueueController2_vtbl = dispatcher_queue_controller2_vtbl_array;
    impl->options = options;
    impl->ref = 1;

    if (options.threadType == DQTYPE_THREAD_CURRENT)
    {
        struct dispatcher_queue *existing = dispatcher_queue_from_thread( GetCurrentThreadId() );
        if (existing)
        {
            IDispatcherQueue_Release( &existing->IDispatcherQueue_iface );
        }
        else
        {
            HRESULT hr = dispatcher_queue_create_current( &impl->queue );
            if (FAILED( hr ))
            {
                free( impl );
                return hr;
            }
        }
    }

    *queue_controller = &impl->IDispatcherQueueController_iface;
    TRACE( "created IDispatcherQueueController %p, threadType %d.\n", *queue_controller, options.threadType );
    return S_OK;
}

struct core_ui
{
    IUnknown IUnknown_iface;
    LONG ref;
};

static inline struct core_ui *impl_from_IUnknown( IUnknown *iface )
{
    return CONTAINING_RECORD( iface, struct core_ui, IUnknown_iface );
}

static const struct IUnknownVtbl core_ui_vtbl;

static HRESULT WINAPI core_ui_QueryInterface( IUnknown *iface, REFIID iid, void **out )
{
    struct core_ui *impl;
    GUID guid;

    /* Vtable-ownership guard: the engine dispatches the vtable slot 0 of an
     * object handed out in a conversation reply as a plain call with its own
     * registers left in place; 'iface' is then the address of the reply slot
     * (not an interface pointer of this object) and 'iid' is the caller's
     * leftover register.  Verify that 'iface' really is this object before
     * touching the struct, probe 'iid' before reading or printing it, and
     * never write through an unverified out-pointer. */
    if (!iface || !iface->lpVtbl || iface->lpVtbl != &core_ui_vtbl) return E_NOINTERFACE;
    if (!probe_refiid( iid, &guid )) return E_POINTER;
    TRACE( "iface %p, iid %s.\n", iface, debugstr_guid( &guid ) );
    impl = impl_from_IUnknown( iface );
    if (IsEqualGUID( &guid, &IID_IUnknown ))
    {
        if (!out) return E_POINTER;
        InterlockedIncrement( &impl->ref );
        *out = &impl->IUnknown_iface;
        return S_OK;
    }
    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( &guid ) );
    return E_NOINTERFACE;
}

static ULONG WINAPI core_ui_AddRef( IUnknown *iface )
{
    /* Ownership guard as in core_ui_QueryInterface: vtable slots 1 and 2 are
     * dispatched on the same path, so 'iface' may name foreign memory.  Do
     * not touch a foreign object's reference count. */
    if (!iface || !iface->lpVtbl || iface->lpVtbl != &core_ui_vtbl) return 1;
    return InterlockedIncrement( &impl_from_IUnknown( iface )->ref );
}

static ULONG WINAPI core_ui_Release( IUnknown *iface )
{
    struct core_ui *impl;
    ULONG ref;

    if (!iface || !iface->lpVtbl || iface->lpVtbl != &core_ui_vtbl) return 0;
    impl = impl_from_IUnknown( iface );
    ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}

static const struct IUnknownVtbl core_ui_vtbl =
{
    core_ui_QueryInterface,
    core_ui_AddRef,
    core_ui_Release,
};

HRESULT WINAPI CoreUICreate( void **out )
{
    struct core_ui *impl;
    TRACE( "out %p\n", out );
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IUnknown_iface.lpVtbl = &core_ui_vtbl;
    impl->ref = 1;
    *out = &impl->IUnknown_iface;
    return S_OK;
}

