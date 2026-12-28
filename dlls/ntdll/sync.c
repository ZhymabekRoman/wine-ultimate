/*
 *	Process synchronisation
 *
 * Copyright 1996, 1997, 1998 Marcus Meissner
 * Copyright 1997, 1998, 1999 Alexandre Julliard
 * Copyright 1999, 2000 Juergen Schmied
 * Copyright 2003 Eric Pouech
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

#include <limits.h>
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "ntstatus.h"
#include "windef.h"
#include "winternl.h"
#include "wine/debug.h"
#include "wine/list.h"
#include "wine/exception.h"
#include "ntdll_misc.h"

WINE_DEFAULT_DEBUG_CHANNEL(sync);
WINE_DECLARE_DEBUG_CHANNEL(relay);

static const char *debugstr_timeout( const LARGE_INTEGER *timeout )
{
    if (!timeout) return "(infinite)";
    return wine_dbgstr_longlong( timeout->QuadPart );
}

/******************************************************************
 *              RtlRunOnceInitialize (NTDLL.@)
 */
void WINAPI RtlRunOnceInitialize( RTL_RUN_ONCE *once )
{
    once->Ptr = NULL;
}

/******************************************************************
 *              RtlRunOnceBeginInitialize (NTDLL.@)
 */
DWORD WINAPI RtlRunOnceBeginInitialize( RTL_RUN_ONCE *once, ULONG flags, void **context )
{
    if (flags & RTL_RUN_ONCE_CHECK_ONLY)
    {
        ULONG_PTR val = (ULONG_PTR)ReadPointerAcquire( &once->Ptr );

        if (flags & RTL_RUN_ONCE_ASYNC) return STATUS_INVALID_PARAMETER;
        if ((val & 3) != 2) return STATUS_UNSUCCESSFUL;
        if (context) *context = (void *)(val & ~3);
        return STATUS_SUCCESS;
    }

    for (;;)
    {
        ULONG_PTR next, val = (ULONG_PTR)ReadPointerAcquire( &once->Ptr );

        switch (val & 3)
        {
        case 0:  /* first time */
            if (!InterlockedCompareExchangePointer( &once->Ptr,
                                                    (flags & RTL_RUN_ONCE_ASYNC) ? (void *)3 : (void *)1, 0 ))
                return STATUS_PENDING;
            break;

        case 1:  /* in progress, wait */
            if (flags & RTL_RUN_ONCE_ASYNC) return STATUS_INVALID_PARAMETER;
            next = val & ~3;
            if (InterlockedCompareExchangePointer( &once->Ptr, (void *)((ULONG_PTR)&next | 1),
                                                   (void *)val ) == (void *)val)
                NtWaitForKeyedEvent( 0, &next, FALSE, NULL );
            break;

        case 2:  /* done */
            if (context) *context = (void *)(val & ~3);
            return STATUS_SUCCESS;

        case 3:  /* in progress, async */
            if (!(flags & RTL_RUN_ONCE_ASYNC)) return STATUS_INVALID_PARAMETER;
            return STATUS_PENDING;
        }
    }
}

/******************************************************************
 *              RtlRunOnceComplete (NTDLL.@)
 */
DWORD WINAPI RtlRunOnceComplete( RTL_RUN_ONCE *once, ULONG flags, void *context )
{
    if ((ULONG_PTR)context & 3) return STATUS_INVALID_PARAMETER;

    if (flags & RTL_RUN_ONCE_INIT_FAILED)
    {
        if (context) return STATUS_INVALID_PARAMETER;
        if (flags & RTL_RUN_ONCE_ASYNC) return STATUS_INVALID_PARAMETER;
    }
    else context = (void *)((ULONG_PTR)context | 2);

    for (;;)
    {
        ULONG_PTR val = (ULONG_PTR)ReadPointerAcquire( &once->Ptr );

        switch (val & 3)
        {
        case 1:  /* in progress */
            if (InterlockedCompareExchangePointer( &once->Ptr, context, (void *)val ) != (void *)val) break;
            val &= ~3;
            while (val)
            {
                ULONG_PTR next = *(ULONG_PTR *)val;
                NtReleaseKeyedEvent( 0, (void *)val, FALSE, NULL );
                val = next;
            }
            return STATUS_SUCCESS;

        case 3:  /* in progress, async */
            if (!(flags & RTL_RUN_ONCE_ASYNC)) return STATUS_INVALID_PARAMETER;
            if (InterlockedCompareExchangePointer( &once->Ptr, context, (void *)val ) != (void *)val) break;
            return STATUS_SUCCESS;

        default:
            return STATUS_UNSUCCESSFUL;
        }
    }
}


/***********************************************************************
 * Critical sections
 ***********************************************************************/


static void *no_debug_info_marker = (void *)(ULONG_PTR)-1;

static BOOL crit_section_has_debuginfo( const RTL_CRITICAL_SECTION *crit )
{
    return crit->DebugInfo != NULL && crit->DebugInfo != no_debug_info_marker;
}

static const char *crit_section_get_name( const RTL_CRITICAL_SECTION *crit )
{
    if (crit_section_has_debuginfo( crit ))
        return (char *)crit->DebugInfo->Spare[0];
    return "?";
}

static inline HANDLE get_semaphore( RTL_CRITICAL_SECTION *crit )
{
    if ((ULONG_PTR)crit->LockSemaphore > 1) return crit->LockSemaphore;
    return NULL;
}

static inline NTSTATUS wait_semaphore( RTL_CRITICAL_SECTION *crit, int timeout )
{
    LARGE_INTEGER time = {.QuadPart = timeout * (LONGLONG)-10000000};
    HANDLE sem = get_semaphore( crit );

    if (sem) return NtWaitForSingleObject( sem, FALSE, &time );
    else
    {
        LONG *lock = (LONG *)&crit->LockSemaphore;
        while (!InterlockedCompareExchange( lock, 0, 1 ))
        {
            static const LONG zero;
            /* this may wait longer than specified in case of multiple wake-ups */
            if (RtlWaitOnAddress( lock, &zero, sizeof(LONG), &time ) == STATUS_TIMEOUT)
                return STATUS_TIMEOUT;
        }
        return STATUS_WAIT_0;
    }
}

static ULONG crit_sect_default_flags(void)
{
    if (NtCurrentTeb()->Peb->OSMajorVersion > 6 ||
        (NtCurrentTeb()->Peb->OSMajorVersion == 6 && NtCurrentTeb()->Peb->OSMinorVersion >= 2)) return 0;
    return RTL_CRITICAL_SECTION_FLAG_FORCE_DEBUG_INFO;
}

/******************************************************************************
 *      RtlInitializeCriticalSection   (NTDLL.@)
 */
NTSTATUS WINAPI RtlInitializeCriticalSection( RTL_CRITICAL_SECTION *crit )
{
    return RtlInitializeCriticalSectionEx( crit, 0, crit_sect_default_flags() );
}


/******************************************************************************
 *      RtlInitializeCriticalSectionAndSpinCount   (NTDLL.@)
 */
NTSTATUS WINAPI RtlInitializeCriticalSectionAndSpinCount( RTL_CRITICAL_SECTION *crit, ULONG spincount )
{
    return RtlInitializeCriticalSectionEx( crit, spincount, crit_sect_default_flags() );
}


/******************************************************************************
 *      RtlInitializeCriticalSectionEx   (NTDLL.@)
 */
NTSTATUS WINAPI RtlInitializeCriticalSectionEx( RTL_CRITICAL_SECTION *crit, ULONG spincount, ULONG flags )
{
    if (flags & (RTL_CRITICAL_SECTION_FLAG_DYNAMIC_SPIN|RTL_CRITICAL_SECTION_FLAG_STATIC_INIT))
        FIXME("(%p,%lu,0x%08lx) semi-stub\n", crit, spincount, flags);

    /* FIXME: if RTL_CRITICAL_SECTION_FLAG_STATIC_INIT is given, we should use
     * memory from a static pool to hold the debug info. Then heap.c could pass
     * this flag rather than initialising the process heap CS by hand. If this
     * is done, then debug info should be managed through Rtlp[Allocate|Free]DebugInfo
     * so (e.g.) MakeCriticalSectionGlobal() doesn't free it using HeapFree().
     */
    if (!(flags & RTL_CRITICAL_SECTION_FLAG_FORCE_DEBUG_INFO))
        crit->DebugInfo = no_debug_info_marker;
    else
    {
        crit->DebugInfo = RtlAllocateHeap( GetProcessHeap(), 0, sizeof(RTL_CRITICAL_SECTION_DEBUG ));
        if (crit->DebugInfo)
        {
            crit->DebugInfo->Type = 0;
            crit->DebugInfo->CreatorBackTraceIndex = 0;
            crit->DebugInfo->CriticalSection = crit;
            crit->DebugInfo->ProcessLocksList.Blink = &crit->DebugInfo->ProcessLocksList;
            crit->DebugInfo->ProcessLocksList.Flink = &crit->DebugInfo->ProcessLocksList;
            crit->DebugInfo->EntryCount = 0;
            crit->DebugInfo->ContentionCount = 0;
            memset( crit->DebugInfo->Spare, 0, sizeof(crit->DebugInfo->Spare) );
        }
    }
    crit->LockCount      = -1;
    crit->RecursionCount = 0;
    crit->OwningThread   = 0;
    crit->LockSemaphore  = 0;
    if (NtCurrentTeb()->Peb->NumberOfProcessors <= 1) spincount = 0;
    crit->SpinCount = spincount & ~0x80000000;
    return STATUS_SUCCESS;
}


/******************************************************************************
 *      RtlSetCriticalSectionSpinCount   (NTDLL.@)
 */
ULONG WINAPI RtlSetCriticalSectionSpinCount( RTL_CRITICAL_SECTION *crit, ULONG spincount )
{
    ULONG oldspincount = crit->SpinCount;
    if (NtCurrentTeb()->Peb->NumberOfProcessors <= 1) spincount = 0;
    crit->SpinCount = spincount;
    return oldspincount;
}


/******************************************************************************
 *      RtlDeleteCriticalSection   (NTDLL.@)
 */
NTSTATUS WINAPI RtlDeleteCriticalSection( RTL_CRITICAL_SECTION *crit )
{
    HANDLE sem;

    crit->LockCount      = -1;
    crit->RecursionCount = 0;
    crit->OwningThread   = 0;
    if (crit_section_has_debuginfo( crit ))
    {
        /* only free the ones we made in here */
        if (!crit->DebugInfo->Spare[0])
        {
            RtlFreeHeap( GetProcessHeap(), 0, crit->DebugInfo );
            crit->DebugInfo = NULL;
        }
    }
    else crit->DebugInfo = NULL;

    if ((sem = get_semaphore( crit ))) NtClose( sem );
    crit->LockSemaphore = 0;
    return STATUS_SUCCESS;
}


/******************************************************************************
 *      RtlpWaitForCriticalSection   (NTDLL.@)
 */
NTSTATUS WINAPI RtlpWaitForCriticalSection( RTL_CRITICAL_SECTION *crit )
{
    unsigned int timeout = 5;

    /* Don't allow blocking on a critical section during process termination */
    if (RtlDllShutdownInProgress())
    {
        WARN( "process %s is shutting down, returning STATUS_SUCCESS\n",
              debugstr_w(NtCurrentTeb()->Peb->ProcessParameters->ImagePathName.Buffer) );
        return STATUS_SUCCESS;
    }

    for (;;)
    {
        NTSTATUS status = wait_semaphore( crit, timeout );

        if (status == STATUS_WAIT_0) break;
        if (status != WAIT_TIMEOUT) return status;

        if (!crit->OwningThread)
        {
            WARN( "critical section %p has no owner, breaking deadlock!\n", crit );
            break;
        }

        timeout = (TRACE_ON(relay) ? 300 : 60);

        ERR( "section %p %s wait timed out in thread %04lx, blocked by %04lx, retrying (%u sec)\n",
             crit, debugstr_a(crit_section_get_name(crit)), GetCurrentThreadId(), HandleToULong(crit->OwningThread), timeout );
    }
    if (crit_section_has_debuginfo( crit )) crit->DebugInfo->ContentionCount++;
    return STATUS_SUCCESS;
}


/******************************************************************************
 *      RtlpUnWaitCriticalSection   (NTDLL.@)
 */
NTSTATUS WINAPI RtlpUnWaitCriticalSection( RTL_CRITICAL_SECTION *crit )
{
    HANDLE sem = get_semaphore( crit );

    if (sem) NtReleaseSemaphore( sem, 1, NULL );
    else
    {
        LONG *lock = (LONG *)&crit->LockSemaphore;
        InterlockedExchange( lock, 1 );
        RtlWakeAddressSingle( lock );
    }
    return STATUS_SUCCESS;
}


/******************************************************************************
 *      RtlEnterCriticalSection   (NTDLL.@)
 */
static NTSTATUS DECLSPEC_NOINLINE crit_enter_slow( RTL_CRITICAL_SECTION *crit )
{
    HANDLE tid = ULongToHandle(GetCurrentThreadId());

    if (crit->SpinCount)
    {
        ULONG count;

        if (RtlTryEnterCriticalSection( crit )) return STATUS_SUCCESS;
        for (count = crit->SpinCount; count > 0; count--)
        {
            if (crit->LockCount > 0) break;  /* more than one waiter, don't bother spinning */
            if (crit->LockCount == -1)       /* try again */
            {
                if (InterlockedCompareExchange( &crit->LockCount, 0, -1 ) == -1) goto done;
            }
            YieldProcessor();
        }
    }

    if (InterlockedIncrement( &crit->LockCount ))
    {
        NTSTATUS status;

        if (crit->OwningThread == tid)
        {
            crit->RecursionCount++;
            return STATUS_SUCCESS;
        }

        /* Now wait for it */
        if ((status = RtlpWaitForCriticalSection( crit ))) RtlRaiseStatus( status );
    }
done:
    crit->OwningThread   = tid;
    crit->RecursionCount = 1;
    return STATUS_SUCCESS;
}

NTSTATUS WINAPI RtlEnterCriticalSection( RTL_CRITICAL_SECTION *crit )
{
    if (InterlockedCompareExchange( &crit->LockCount, 0, -1 ) == -1)
    {
        crit->OwningThread   = ULongToHandle(GetCurrentThreadId());
        crit->RecursionCount = 1;
        return STATUS_SUCCESS;
    }

    return crit_enter_slow( crit );
}


/******************************************************************************
 *      RtlTryEnterCriticalSection   (NTDLL.@)
 */
BOOL WINAPI RtlTryEnterCriticalSection( RTL_CRITICAL_SECTION *crit )
{
    BOOL ret = FALSE;
    if (InterlockedCompareExchange( &crit->LockCount, 0, -1 ) == -1)
    {
        crit->OwningThread   = ULongToHandle(GetCurrentThreadId());
        crit->RecursionCount = 1;
        ret = TRUE;
    }
    else if (crit->OwningThread == ULongToHandle(GetCurrentThreadId()))
    {
        InterlockedIncrement( &crit->LockCount );
        crit->RecursionCount++;
        ret = TRUE;
    }
    return ret;
}


/******************************************************************************
 *      RtlIsCriticalSectionLocked   (NTDLL.@)
 */
BOOL WINAPI RtlIsCriticalSectionLocked( RTL_CRITICAL_SECTION *crit )
{
    return crit->RecursionCount != 0;
}


/******************************************************************************
 *      RtlIsCriticalSectionLockedByThread   (NTDLL.@)
 */
BOOL WINAPI RtlIsCriticalSectionLockedByThread( RTL_CRITICAL_SECTION *crit )
{
    return crit->OwningThread == ULongToHandle(GetCurrentThreadId()) &&
           crit->RecursionCount;
}


/******************************************************************************
 *      RtlLeaveCriticalSection   (NTDLL.@)
 */
static void DECLSPEC_NOINLINE crit_leave_not_acquired( RTL_CRITICAL_SECTION *crit )
{
    ERR( "section %p %s is not acquired\n", crit, debugstr_a( crit_section_get_name( crit )));
}

static void DECLSPEC_NOINLINE crit_leave_unwait( RTL_CRITICAL_SECTION *crit )
{
    RtlpUnWaitCriticalSection( crit );
}

NTSTATUS WINAPI RtlLeaveCriticalSection( RTL_CRITICAL_SECTION *crit )
{
    if (--crit->RecursionCount)
    {
        if (crit->RecursionCount > 0) InterlockedDecrement( &crit->LockCount );
        else crit_leave_not_acquired( crit );
    }
    else
    {
        crit->OwningThread = 0;
        if (InterlockedDecrement( &crit->LockCount ) >= 0)
        {
            /* someone is waiting */
            crit_leave_unwait( crit );
        }
    }
    return STATUS_SUCCESS;
}

/******************************************************************
 *              RtlRunOnceExecuteOnce (NTDLL.@)
 */
static DWORD DECLSPEC_NOINLINE run_once_execute_slow( RTL_RUN_ONCE *once, PRTL_RUN_ONCE_INIT_FN func,
                                                      void *param, void **context )
{
    DWORD ret = RtlRunOnceBeginInitialize( once, 0, context );

    if (ret != STATUS_PENDING) return ret;

    if (!func( once, param, context ))
    {
        RtlRunOnceComplete( once, RTL_RUN_ONCE_INIT_FAILED, NULL );
        return STATUS_UNSUCCESSFUL;
    }

    return RtlRunOnceComplete( once, 0, context ? *context : NULL );
}

DWORD WINAPI RtlRunOnceExecuteOnce( RTL_RUN_ONCE *once, PRTL_RUN_ONCE_INIT_FN func,
                                    void *param, void **context )
{
    ULONG_PTR val = (ULONG_PTR)ReadPointerAcquire( &once->Ptr );

    if ((val & 3) == 2)  /* already completed, no server round trip and no waiter list */
    {
        if (context) *context = (void *)(val & ~3);
        return STATUS_SUCCESS;
    }

    return run_once_execute_slow( once, func, param, context );
}

struct srw_lock
{
    /* bit 0 - if the lock is held exclusive. bit 1.. - number of exclusive waiters. */
    short exclusive_waiters;

    /* Number of owners.
     *
     * Sadly Windows has no equivalent to FUTEX_WAIT_BITSET, so in order to wake
     * up *only* exclusive or *only* shared waiters (and thus avoid spurious
     * wakeups), we need to wait on two different addresses.
     * RtlAcquireSRWLockShared() needs to know the values of "exclusive_waiters"
     * and "owners", but RtlAcquireSRWLockExclusive() only needs to know the
     * value of "owners", so the former can wait on the entire structure, and
     * the latter waits only on the "owners" member. Note then that "owners"
     * must not be the first element in the structure.
     */
    unsigned short owners;
};
C_ASSERT( sizeof(struct srw_lock) == 4 );

/* Adaptive spin iterations (hardware pause) before sleeping on RtlWaitOnAddress */
#define SRW_SPIN_COUNT 40

/***********************************************************************
 *              RtlInitializeSRWLock (NTDLL.@)
 *
 * NOTES
 *  Please note that SRWLocks do not keep track of the owner of a lock.
 *  It doesn't make any difference which thread for example unlocks an
 *  SRWLock (see corresponding tests). This implementation uses two
 *  keyed events (one for the exclusive waiters and one for the shared
 *  waiters) and is limited to 2^15-1 waiting threads.
 */
void WINAPI RtlInitializeSRWLock( RTL_SRWLOCK *lock )
{
    lock->Ptr = NULL;
}

/***********************************************************************
 *              RtlAcquireSRWLockExclusive (NTDLL.@)
 *
 * NOTES
 *  Unlike RtlAcquireResourceExclusive this function doesn't allow
 *  nested calls from the same thread. "Upgrading" a shared access lock
 *  to an exclusive access lock also doesn't seem to be supported.
 */
void WINAPI RtlAcquireSRWLockExclusive( RTL_SRWLOCK *lock )
{
    union { RTL_SRWLOCK *rtl; struct srw_lock *s; LONG *l; } u = { lock };

    InterlockedExchangeAdd16( &u.s->exclusive_waiters, 2 );

    for (;;)
    {
        union { struct srw_lock s; LONG l; } old, new;
        BOOL wait;

        do
        {
            old.l = *(volatile LONG *)u.l;
            new.l = old.l;

            if (!old.s.owners)
            {
                /* Not locked exclusive or shared. We can try to grab it. */
                new.s.owners = 1;
                new.s.exclusive_waiters -= 2;
                new.s.exclusive_waiters |= 1;
                wait = FALSE;
            }
            else
            {
                wait = TRUE;
            }
        } while (InterlockedCompareExchange( u.l, new.l, old.l ) != old.l);

        if (!wait) return;

        if (NtCurrentTeb()->Peb->NumberOfProcessors > 1)
        {
            union { struct srw_lock s; LONG l; } spin_old, spin_new;

            for (int spin = 0; spin <= SRW_SPIN_COUNT; spin++)
            {
                if (spin < SRW_SPIN_COUNT)
                    YieldProcessor(); /* hardware pause, e.g. _mm_pause on x86/x64 */
                else
                    NtYieldExecution(); /* Sleep(0) yield fallback */
                spin_old.l = *(volatile LONG *)u.l;
                if (spin_old.s.owners)
                {
                    new.l = spin_old.l;
                    continue;
                }

                spin_new.l = spin_old.l;
                spin_new.s.owners = 1;
                spin_new.s.exclusive_waiters -= 2;
                spin_new.s.exclusive_waiters |= 1;
                if (InterlockedCompareExchange( u.l, spin_new.l, spin_old.l ) == spin_old.l)
                    return;
            }
        }
        RtlWaitOnAddress( &u.s->owners, &new.s.owners, sizeof(short), NULL );
    }
}

/***********************************************************************
 *              RtlAcquireSRWLockShared (NTDLL.@)
 *
 * NOTES
 *   Do not call this function recursively - it will only succeed when
 *   there are no threads waiting for an exclusive lock!
 */
static void __attribute__((noinline)) acquire_srwlock_shared_slow( RTL_SRWLOCK *lock )
{
    union { RTL_SRWLOCK *rtl; struct srw_lock *s; LONG *l; } u = { lock };

    for (;;)
    {
        union { struct srw_lock s; LONG l; } old, new;
        BOOL wait;

        do
        {
            old.l = *(volatile LONG *)u.l;
            new.l = old.l;

            if (!old.s.exclusive_waiters)
            {
                /* Not locked exclusive, and no exclusive waiters.
                 * We can try to grab it. */
                ++new.s.owners;
                wait = FALSE;
            }
            else
            {
                wait = TRUE;
            }
        } while (InterlockedCompareExchange( u.l, new.l, old.l ) != old.l);

        if (!wait) return;

        if (NtCurrentTeb()->Peb->NumberOfProcessors > 1)
        {
            union { struct srw_lock s; LONG l; } spin_old, spin_new;

            for (int spin = 0; spin <= SRW_SPIN_COUNT; spin++)
            {
                if (spin < SRW_SPIN_COUNT)
                    YieldProcessor(); /* hardware pause, e.g. _mm_pause on x86/x64 */
                else
                    NtYieldExecution(); /* Sleep(0) yield fallback */
                spin_old.l = *(volatile LONG *)u.l;
                if (spin_old.s.exclusive_waiters || spin_old.s.owners == 0xffff)
                {
                    new.l = spin_old.l;
                    continue;
                }

                spin_new.l = spin_old.l;
                ++spin_new.s.owners;
                if (InterlockedCompareExchange( u.l, spin_new.l, spin_old.l ) == spin_old.l)
                    return;
            }
        }
        RtlWaitOnAddress( u.s, &new.s, sizeof(struct srw_lock), NULL );
    }
}

void WINAPI RtlAcquireSRWLockShared( RTL_SRWLOCK *lock )
{
    union { RTL_SRWLOCK *rtl; struct srw_lock *s; LONG *l; } u = { lock };
    union { struct srw_lock s; LONG l; } old, new;

    old.l = *(volatile LONG *)u.l;
    if (__builtin_expect( !old.s.exclusive_waiters, 1 ))
    {
        new.l = old.l;
        ++new.s.owners;
        if (__builtin_expect( InterlockedCompareExchange( u.l, new.l, old.l ) == old.l, 1 ))
            return;
    }
    acquire_srwlock_shared_slow( lock );
}

/***********************************************************************
 *              RtlReleaseSRWLockExclusive (NTDLL.@)
 */
void WINAPI RtlReleaseSRWLockExclusive( RTL_SRWLOCK *lock )
{
    union { RTL_SRWLOCK *rtl; struct srw_lock *s; LONG *l; } u = { lock };
    union { struct srw_lock s; LONG l; } old, new;

    do
    {
        old.l = *(volatile LONG *)u.l;
        new.l = old.l;

        if (!(old.s.exclusive_waiters & 1)) ERR("Lock %p is not owned exclusive!\n", lock);

        new.s.owners = 0;
        new.s.exclusive_waiters &= ~1;
    } while (InterlockedCompareExchange( u.l, new.l, old.l ) != old.l);

    if (new.s.exclusive_waiters)
        RtlWakeAddressSingle( &u.s->owners );
    else
        RtlWakeAddressAll( u.s );
}

/***********************************************************************
 *              RtlReleaseSRWLockShared (NTDLL.@)
 */
static void __attribute__((noinline)) release_srwlock_shared_slow( RTL_SRWLOCK *lock )
{
    union { RTL_SRWLOCK *rtl; struct srw_lock *s; LONG *l; } u = { lock };
    union { struct srw_lock s; LONG l; } old, new;

    do
    {
        old.l = *(volatile LONG *)u.l;
        new.l = old.l;

        if (old.s.exclusive_waiters & 1) ERR("Lock %p is owned exclusive!\n", lock);
        else if (!old.s.owners) ERR("Lock %p is not owned shared!\n", lock);

        --new.s.owners;
    } while (InterlockedCompareExchange( u.l, new.l, old.l ) != old.l);

    if (!new.s.owners)
        RtlWakeAddressSingle( &u.s->owners );
}

void WINAPI RtlReleaseSRWLockShared( RTL_SRWLOCK *lock )
{
    union { RTL_SRWLOCK *rtl; struct srw_lock *s; LONG *l; } u = { lock };
    union { struct srw_lock s; LONG l; } old, new;

    old.l = *(volatile LONG *)u.l;
    if (__builtin_expect( !(old.s.exclusive_waiters & 1) && old.s.owners, 1 ))
    {
        new.l = old.l;
        --new.s.owners;
        if (__builtin_expect( InterlockedCompareExchange( u.l, new.l, old.l ) == old.l, 1 ))
        {
            if (__builtin_expect( !new.s.owners, 0 ))
                RtlWakeAddressSingle( &u.s->owners );
            return;
        }
    }
    release_srwlock_shared_slow( lock );
}

/***********************************************************************
 *              RtlTryAcquireSRWLockExclusive (NTDLL.@)
 *
 * NOTES
 *  Similarly to AcquireSRWLockExclusive, recursive calls are not allowed
 *  and will fail with a FALSE return value.
 */
BOOLEAN WINAPI RtlTryAcquireSRWLockExclusive( RTL_SRWLOCK *lock )
{
    union { RTL_SRWLOCK *rtl; struct srw_lock *s; LONG *l; } u = { lock };
    union { struct srw_lock s; LONG l; } old, new;
    BOOLEAN ret;

    do
    {
        old.l = *(volatile LONG *)u.l;
        new.l = old.l;

        if (!old.s.owners)
        {
            /* Not locked exclusive or shared. We can try to grab it. */
            new.s.owners = 1;
            new.s.exclusive_waiters |= 1;
            ret = TRUE;
        }
        else
        {
            ret = FALSE;
        }
    } while (InterlockedCompareExchange( u.l, new.l, old.l ) != old.l);

    return ret;
}

/***********************************************************************
 *              RtlTryAcquireSRWLockShared (NTDLL.@)
 */
BOOLEAN WINAPI RtlTryAcquireSRWLockShared( RTL_SRWLOCK *lock )
{
    union { RTL_SRWLOCK *rtl; struct srw_lock *s; LONG *l; } u = { lock };
    union { struct srw_lock s; LONG l; } old, new;
    BOOLEAN ret;

    do
    {
        old.l = *(volatile LONG *)u.l;
        new.l = old.l;

        if (!old.s.exclusive_waiters)
        {
            /* Not locked exclusive, and no exclusive waiters.
             * We can try to grab it. */
            ++new.s.owners;
            ret = TRUE;
        }
        else
        {
            ret = FALSE;
        }
    } while (InterlockedCompareExchange( u.l, new.l, old.l ) != old.l);

    return ret;
}

/***********************************************************************
 *           RtlInitializeConditionVariable   (NTDLL.@)
 *
 * Initializes the condition variable with NULL.
 *
 * PARAMS
 *  variable [O] condition variable
 *
 * RETURNS
 *  Nothing.
 */
void WINAPI RtlInitializeConditionVariable( RTL_CONDITION_VARIABLE *variable )
{
    variable->Ptr = NULL;
}

/***********************************************************************
 *           RtlWakeConditionVariable   (NTDLL.@)
 *
 * Wakes up one thread waiting on the condition variable.
 *
 * PARAMS
 *  variable [I/O] condition variable to wake up.
 *
 * RETURNS
 *  Nothing.
 *
 * NOTES
 *  The calling thread does not have to own any lock in order to call
 *  this function.
 */
#ifdef __unix__
#  define TPDBG_OUT(...) fprintf( stderr, __VA_ARGS__ )
static int tpdbg_on(void) { static int v = -1; if (v < 0) v = getenv( "TPDBG" ) ? 1 : 0; return v; }
#else
#  define TPDBG_OUT(...) do {} while (0)
static int tpdbg_on(void) { return 1; }
#endif

void WINAPI RtlWakeConditionVariable( RTL_CONDITION_VARIABLE *variable )
{
    static int dbg = -1;
#ifdef __unix__
    LONG v = (LONG)(ULONG_PTR)variable->Ptr;
#endif
    InterlockedIncrement( (LONG *)&variable->Ptr );
    if (dbg < 0) dbg = tpdbg_on();
    if (dbg) TPDBG_OUT( "CVWAKE %p v=%ld tid=%lx\n", variable, v + 1, GetCurrentThreadId() );
    RtlWakeAddressSingle( variable );
}

/***********************************************************************
 *           RtlWakeAllConditionVariable   (NTDLL.@)
 *
 * See WakeConditionVariable, wakes up all waiting threads.
 */
void WINAPI RtlWakeAllConditionVariable( RTL_CONDITION_VARIABLE *variable )
{
    InterlockedIncrement( (LONG *)&variable->Ptr );
    RtlWakeAddressAll( variable );
}

/***********************************************************************
 *           RtlSleepConditionVariableCS   (NTDLL.@)
 *
 * Atomically releases the critical section and suspends the thread,
 * waiting for a Wake(All)ConditionVariable event. Afterwards it enters
 * the critical section again and returns.
 *
 * PARAMS
 *  variable  [I/O] condition variable
 *  crit      [I/O] critical section to leave temporarily
 *  timeout   [I]   timeout
 *
 * RETURNS
 *  see NtWaitForKeyedEvent for all possible return values.
 */
NTSTATUS WINAPI RtlSleepConditionVariableCS( RTL_CONDITION_VARIABLE *variable, RTL_CRITICAL_SECTION *crit,
                                             const LARGE_INTEGER *timeout )
{
    int value = *(int *)&variable->Ptr;
    NTSTATUS status;
    static int dbg = -1;

    if (dbg < 0) dbg = tpdbg_on();
    if (dbg) TPDBG_OUT( "CVPARK tid=%lx v=%d\n", GetCurrentThreadId(), value );
    RtlLeaveCriticalSection( crit );
    status = RtlWaitOnAddress( &variable->Ptr, &value, sizeof(value), timeout );
    if (dbg) TPDBG_OUT( "CVWOKEN tid=%lx st=%x\n", GetCurrentThreadId(), status );
    RtlEnterCriticalSection( crit );
    return status;
}

/***********************************************************************
 *           RtlSleepConditionVariableSRW   (NTDLL.@)
 *
 * Atomically releases the SRWLock and suspends the thread,
 * waiting for a Wake(All)ConditionVariable event. Afterwards it enters
 * the SRWLock again with the same access rights and returns.
 *
 * PARAMS
 *  variable  [I/O] condition variable
 *  lock      [I/O] SRWLock to leave temporarily
 *  timeout   [I]   timeout
 *  flags     [I]   type of the current lock (exclusive / shared)
 *
 * RETURNS
 *  see NtWaitForKeyedEvent for all possible return values.
 *
 * NOTES
 *  the behaviour is undefined if the thread doesn't own the lock.
 */
NTSTATUS WINAPI RtlSleepConditionVariableSRW( RTL_CONDITION_VARIABLE *variable, RTL_SRWLOCK *lock,
                                              const LARGE_INTEGER *timeout, ULONG flags )
{
    int value = *(int *)&variable->Ptr;
    NTSTATUS status;

    if (flags & RTL_CONDITION_VARIABLE_LOCKMODE_SHARED)
        RtlReleaseSRWLockShared( lock );
    else
        RtlReleaseSRWLockExclusive( lock );

    status = RtlWaitOnAddress( &variable->Ptr, &value, sizeof(value), timeout );

    if (flags & RTL_CONDITION_VARIABLE_LOCKMODE_SHARED)
        RtlAcquireSRWLockShared( lock );
    else
        RtlAcquireSRWLockExclusive( lock );
    return status;
}

/* RtlWaitOnAddress() and RtlWakeAddress*(), hereafter referred to as "Win32
 * futexes", offer futex-like semantics with a variable set of address sizes,
 * but are limited to a single process. They are also fair—the documentation
 * specifies this, and tests bear it out.
 *
 * On Windows they are implemented using NtAlertThreadByThreadId and
 * NtWaitForAlertByThreadId, which manipulate a single flag (similar to an
 * auto-reset event) per thread. This can be tested by attempting to wake a
 * thread waiting in RtlWaitOnAddress() via NtAlertThreadByThreadId.
 */

struct futex_entry
{
    struct list entry;
    const void *addr;
    DWORD tid;
};

struct futex_queue
{
    struct list queue;
    LONG lock;
};

static struct futex_queue futex_queues[256];

/* Lock-free waiters-presence counters, one per futex_queues[] bucket.
 * RtlWakeAddress*() can bail out with zero syscalls and zero lock
 * acquisitions when the bucket for an address has no registered waiters.
 * A positive value is a count of waiters; buckets collide on the hash,
 * so a nonzero value may be a benign false positive. */
static LONG addr_waiters[ARRAY_SIZE(futex_queues)];

static inline ULONG get_futex_hash( const void *addr )
{
    ULONG_PTR val = (ULONG_PTR)addr;

    return (val >> 4) & (ARRAY_SIZE(futex_queues) - 1);
}

#ifdef __linux__

#include <errno.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <linux/futex.h>

#define NT_TICKSPERSEC 10000000
#define FUTEX_TIMEOUT_INFINITE ((LONGLONG)0x7fffffff7fffffff)
#define FUTEX_WAKE_ALL 0x7fffffff

#ifndef __NR_futex_waitv
#define __NR_futex_waitv 449
#endif
#ifndef FUTEX_32
#define FUTEX_32 2
#endif

/* defined in unix/sync.c, per-thread alert futex word */
extern LONG *get_thread_alert_futex( void );

struct local_futex_waitv
{
    __u32 val;
    __u64 uaddr;
    __u32 flags;
    __u32 __reserved;
};

static inline int local_futex_wait( const LONG *addr, int val, const struct timespec *timeout )
{
    return syscall( __NR_futex, (void *)addr, FUTEX_WAIT_PRIVATE, val, (void *)timeout, 0, 0 );
}

static inline int local_futex_wake( const LONG *addr, int count )
{
    return syscall( __NR_futex, (void *)addr, FUTEX_WAKE_PRIVATE, count, NULL, 0, 0 );
}

static inline int local_futex_waitv( const struct local_futex_waitv *wv, unsigned int count,
                                     const struct timespec *timeout )
{
    return syscall( __NR_futex_waitv, (void *)wv, count, 0, (void *)timeout );
}

/* futex_waitv() is available since Linux 5.16; probe once, a NULL timeout
 * makes it poll the addresses and return without sleeping */
static BOOL has_futex_waitv( void )
{
    static int cached = -1;

    if (cached == -1)
    {
        struct local_futex_waitv wv = { 1, 0, FUTEX_32 | FUTEX_PRIVATE_FLAG, 0 };
        local_futex_waitv( &wv, 1, NULL );
        cached = (errno == ENOSYS) ? 0 : 1;
    }
    return cached;
}

/* Fast path for 4-byte aligned, size 4 waits (backing SRWLOCK,
 * CRITICAL_SECTION, CONDITION_VARIABLE, SYNCHRONIZATION_BARRIER):
 * sleep on a kernel futex on the address itself, so RtlWakeAddress*()
 * resolves a waiter with a single FUTEX_WAKE on the address instead of
 * walking a hash bucket under a spinlock and alerting threads by id.
 * The wait is combined with the per-thread alert futex through
 * futex_waitv() (Linux 5.16+) to preserve NtAlertThreadByThreadId()
 * wakeup semantics; kernels without it fall back to plain futex. */
static NTSTATUS futex_wait_on_address( const ULONG *addr, ULONG cmp, const LARGE_INTEGER *timeout )
{
    ULONGLONG end = 0;
    LONG *alert;

    if (timeout)
    {
        if (timeout->QuadPart == FUTEX_TIMEOUT_INFINITE) timeout = NULL;
        else
        {
            LARGE_INTEGER now;
            NtQuerySystemTime( &now );
            end = timeout->QuadPart >= 0 ? (ULONGLONG)timeout->QuadPart
                                         : (ULONGLONG)(now.QuadPart - timeout->QuadPart);
        }
    }

    alert = get_thread_alert_futex();

    for (;;)
    {
        ULONG val = *addr;
        struct timespec ts, *pts = NULL;

        if (val != cmp) return STATUS_SUCCESS;

        /* a pending thread alert wakes the wait, like it does on Windows */
        if (alert && InterlockedExchange( alert, 0 )) return STATUS_SUCCESS;

        if (timeout)
        {
            LARGE_INTEGER now;
            LONGLONG timeleft;

            NtQuerySystemTime( &now );
            timeleft = (LONGLONG)(end - (ULONGLONG)now.QuadPart);
            if (timeleft <= 0) return STATUS_TIMEOUT;
            ts.tv_sec = timeleft / NT_TICKSPERSEC;
            ts.tv_nsec = (timeleft % NT_TICKSPERSEC) * 100;
            pts = &ts;
        }

        if (alert && has_futex_waitv())
        {
            struct local_futex_waitv wv[2];
            int ret;

            wv[0].val = val;
            wv[0].uaddr = (ULONG64)(ULONG_PTR)addr;
            wv[0].flags = FUTEX_32 | FUTEX_PRIVATE_FLAG;
            wv[0].__reserved = 0;
            wv[1].val = 0;
            wv[1].uaddr = (ULONG64)(ULONG_PTR)alert;
            wv[1].flags = FUTEX_32 | FUTEX_PRIVATE_FLAG;
            wv[1].__reserved = 0;

            ret = local_futex_waitv( wv, 2, pts );
            if (ret == 1) return STATUS_SUCCESS; /* thread alert */
            if (ret == -1 && errno == ETIMEDOUT) return STATUS_TIMEOUT;
        }
        else
        {
            if (local_futex_wait( (const LONG *)addr, val, pts ) == -1 && errno == ETIMEDOUT)
                return STATUS_TIMEOUT;
        }
    }
}
#endif /* __linux__ */

static void spin_lock( LONG *lock )
{
    while (InterlockedCompareExchange( lock, -1, 0 ))
        YieldProcessor();
}

static void spin_unlock( LONG *lock )
{
    InterlockedExchange( lock, 0 );
}

static BOOL compare_addr( const void *addr, const void *cmp, SIZE_T size )
{
    switch (size)
    {
        case 1:
            return (*(const UCHAR *)addr == *(const UCHAR *)cmp);
        case 2:
            return (*(const USHORT *)addr == *(const USHORT *)cmp);
        case 4:
            return (*(const ULONG *)addr == *(const ULONG *)cmp);
        case 8:
            return (*(const ULONG64 *)addr == *(const ULONG64 *)cmp);
    }

    return FALSE;
}

/***********************************************************************
 *           RtlWaitOnAddress   (NTDLL.@)
 */
NTSTATUS WINAPI RtlWaitOnAddress( const void *addr, const void *cmp, SIZE_T size,
                                  const LARGE_INTEGER *timeout )
{
    ULONG hash = get_futex_hash( addr );
    struct futex_queue *queue = &futex_queues[hash];
    struct futex_entry entry;
    NTSTATUS ret;

    TRACE("addr %p cmp %p size %#Ix timeout %s\n", addr, cmp, size, debugstr_timeout( timeout ));

    if (size != 1 && size != 2 && size != 4 && size != 8)
        return STATUS_INVALID_PARAMETER;

#ifdef __linux__
    if (size == 4 && !(((ULONG_PTR)addr) & 3))
    {
        InterlockedIncrement( &addr_waiters[hash] );
        ret = futex_wait_on_address( addr, *(const ULONG *)cmp, timeout );
        InterlockedDecrement( &addr_waiters[hash] );
        TRACE("returning %#lx\n", ret);
        return ret;
    }
#endif

    entry.addr = addr;
    entry.tid = GetCurrentThreadId();

    InterlockedIncrement( &addr_waiters[hash] );
    spin_lock( &queue->lock );

    /* Do the comparison inside of the spinlock, to reduce spurious wakeups. */

    if (!compare_addr( addr, cmp, size ))
    {
        spin_unlock( &queue->lock );
        InterlockedDecrement( &addr_waiters[hash] );
        return STATUS_SUCCESS;
    }

    if (!queue->queue.next)
        list_init( &queue->queue );
    list_add_tail( &queue->queue, &entry.entry );

    spin_unlock( &queue->lock );

    ret = NtWaitForAlertByThreadId( NULL, timeout );

    /* We may have already been removed by a call to RtlWakeAddressSingle() or RtlWakeAddressAll(). */
    if (ReadPointerAcquire( (void * volatile *)&entry.addr ))
    {
        spin_lock( &queue->lock );
        if (entry.addr)
            list_remove( &entry.entry );
        spin_unlock( &queue->lock );
    }

    InterlockedDecrement( &addr_waiters[hash] );

    TRACE("returning %#lx\n", ret);

    if (ret == STATUS_ALERTED) ret = STATUS_SUCCESS;
    return ret;
}

/***********************************************************************
 *           RtlWakeAddressAll    (NTDLL.@)
 */
void WINAPI RtlWakeAddressAll( const void *addr )
{
    ULONG hash = get_futex_hash( addr );
    struct futex_queue *queue = &futex_queues[hash];
    struct futex_entry *entry, *next;
    unsigned int count = 0;
    HANDLE tids[256];
    DWORD tid;

    TRACE("%p\n", addr);

    if (!addr) return;
    /* Read-only check: an atomic load is sufficient and avoids a locked cmpxchg. */
    if (!__atomic_load_n( &addr_waiters[hash], __ATOMIC_SEQ_CST )) return; /* no waiters, zero syscalls */

#ifdef __linux__
    /* wake every fast-path waiter parked on this exact address in one syscall */
    if (!(((ULONG_PTR)addr) & 3)) local_futex_wake( addr, FUTEX_WAKE_ALL );
#endif

    spin_lock( &queue->lock );

    if (!queue->queue.next)
        list_init(&queue->queue);

    LIST_FOR_EACH_ENTRY_SAFE( entry, next, &queue->queue, struct futex_entry, entry )
    {
        if (entry->addr == addr)
        {
            tid = entry->tid;
            list_remove( &entry->entry );
            WritePointerRelease( (void * volatile *)&entry->addr, NULL );
            if (count == ARRAY_SIZE(tids))
            {
                NtAlertMultipleThreadByThreadId( tids, count, NULL, NULL );
                count = 0;
            }
            tids[count++] = (HANDLE)(ULONG_PTR)tid;
        }
    }

    /* Try not to make a system call while holding a spinlock (even if that can be responsible for spurious wake
     * up scenario). */
    spin_unlock( &queue->lock );
    if (count)
        NtAlertMultipleThreadByThreadId( tids, count, NULL, NULL );
}

/***********************************************************************
 *           RtlWakeAddressSingle (NTDLL.@)
 */
void WINAPI RtlWakeAddressSingle( const void *addr )
{
    ULONG hash = get_futex_hash( addr );
    struct futex_queue *queue = &futex_queues[hash];
    struct futex_entry *entry;
    DWORD tid = 0;

    TRACE("%p\n", addr);

    if (!addr) return;
    /* Read-only check: an atomic load is sufficient and avoids a locked cmpxchg. */
    if (!__atomic_load_n( &addr_waiters[hash], __ATOMIC_SEQ_CST )) return; /* no waiters, zero syscalls */

#ifdef __linux__
    /* wake one fast-path waiter parked on this exact address in one syscall,
     * the kernel wakes them in FIFO order, keeping the queue fair */
    if (!(((ULONG_PTR)addr) & 3)) local_futex_wake( addr, 1 );
#endif

    spin_lock( &queue->lock );

    if (!queue->queue.next)
        list_init(&queue->queue);

    LIST_FOR_EACH_ENTRY( entry, &queue->queue, struct futex_entry, entry )
    {
        if (entry->addr == addr)
        {
            /* Try to buffer wakes, so that we don't make a system call while
             * holding a spinlock. */
            tid = entry->tid;

            /* Remove this entry from the queue, so that a simultaneous call to
             * RtlWakeAddressSingle() will not also wake it—two simultaneous
             * calls must wake at least two waiters if they exist. */
            list_remove( &entry->entry );
            WritePointerRelease( (void * volatile *)&entry->addr, NULL );
            break;
        }
    }

    spin_unlock( &queue->lock );

    if (tid) NtAlertThreadByThreadId( (HANDLE)(DWORD_PTR)tid );
}

/*************************************************************************
 *           RtlInitializeSListHead (NTDLL.@)
 */
void WINAPI RtlInitializeSListHead(PSLIST_HEADER list)
{
#ifdef _WIN64
    list->Alignment = list->Region = 0;
    list->Header16.HeaderType = 1;  /* we use the 16-byte header */
#else
    list->Alignment = 0;
#endif
}

/*************************************************************************
 *           RtlQueryDepthSList (NTDLL.@)
 */
WORD WINAPI RtlQueryDepthSList(PSLIST_HEADER list)
{
#ifdef _WIN64
    return list->Header16.Depth;
#else
    return list->Depth;
#endif
}

/*************************************************************************
 *           RtlFirstEntrySList (NTDLL.@)
 */
PSLIST_ENTRY WINAPI RtlFirstEntrySList(const SLIST_HEADER* list)
{
#ifdef _WIN64
    return (SLIST_ENTRY *)((ULONG_PTR)list->Header16.NextEntry << 4);
#else
    return list->Next.Next;
#endif
}

/*************************************************************************
 *           RtlInterlockedFlushSList (NTDLL.@)
 */
PSLIST_ENTRY WINAPI RtlInterlockedFlushSList(PSLIST_HEADER list)
{
    SLIST_HEADER old, new;

#ifdef _WIN64
    if (!list->Header16.NextEntry) return NULL;
    new.Alignment = new.Region = 0;
    new.Header16.HeaderType = 1;  /* we use the 16-byte header */
    do
    {
        old = *list;
        new.Header16.Sequence = old.Header16.Sequence + 1;
    } while (!InterlockedCompareExchange128((__int64 *)list, new.Region, new.Alignment, (__int64 *)&old));
    return (SLIST_ENTRY *)((ULONG_PTR)old.Header16.NextEntry << 4);
#else
    if (!list->Next.Next) return NULL;
    new.Alignment = 0;
    do
    {
        old = *list;
        new.Sequence = old.Sequence + 1;
    } while (InterlockedCompareExchange64((__int64 *)&list->Alignment, new.Alignment,
                                          old.Alignment) != old.Alignment);
    return old.Next.Next;
#endif
}

/*************************************************************************
 *           RtlInterlockedPushEntrySList (NTDLL.@)
 */
PSLIST_ENTRY WINAPI RtlInterlockedPushEntrySList(PSLIST_HEADER list, PSLIST_ENTRY entry)
{
    SLIST_HEADER old, new;

#ifdef _WIN64
    new.Header16.NextEntry = (ULONG_PTR)entry >> 4;
    do
    {
        old = *list;
        entry->Next = (SLIST_ENTRY *)((ULONG_PTR)old.Header16.NextEntry << 4);
        new.Header16.Depth = old.Header16.Depth + 1;
        new.Header16.Sequence = old.Header16.Sequence + 1;
    } while (!InterlockedCompareExchange128((__int64 *)list, new.Region, new.Alignment, (__int64 *)&old));
    return (SLIST_ENTRY *)((ULONG_PTR)old.Header16.NextEntry << 4);
#else
    new.Next.Next = entry;
    do
    {
        old = *list;
        entry->Next = old.Next.Next;
        new.Depth = old.Depth + 1;
        new.Sequence = old.Sequence + 1;
    } while (InterlockedCompareExchange64((__int64 *)&list->Alignment, new.Alignment,
                                          old.Alignment) != old.Alignment);
    return old.Next.Next;
#endif
}

/*************************************************************************
 *           RtlInterlockedPopEntrySList (NTDLL.@)
 */
#ifdef _WIN64
static PSLIST_ENTRY __attribute__((noinline)) slist_pop_entry_slow( PSLIST_HEADER list )
{
    SLIST_HEADER old, new;
    PSLIST_ENTRY entry;

    do
    {
        old = *list;
        if (!(entry = (SLIST_ENTRY *)((ULONG_PTR)old.Header16.NextEntry << 4))) return NULL;
        /* entry could be deleted by another thread */
        __TRY
        {
            new.Header16.NextEntry = (ULONG_PTR)entry->Next >> 4;
            new.Header16.Depth = old.Header16.Depth - 1;
            new.Header16.Sequence = old.Header16.Sequence + 1;
        }
        __EXCEPT_PAGE_FAULT
        {
        }
        __ENDTRY
    } while (!InterlockedCompareExchange128((__int64 *)list, new.Region, new.Alignment, (__int64 *)&old));
    return entry;
}
#endif

PSLIST_ENTRY WINAPI RtlInterlockedPopEntrySList(PSLIST_HEADER list)
{
#ifdef _WIN64
    SLIST_HEADER old, new;
    PSLIST_ENTRY entry;

    old = *list;
    if (!(entry = (SLIST_ENTRY *)((ULONG_PTR)old.Header16.NextEntry << 4))) return NULL;
    /* A singleton list needs no out-of-band dereference of entry->Next, so it
     * can avoid the SEH setup; the generic path protects a possibly stale entry. */
    if (__builtin_expect( old.Header16.Depth == 1, 1 ))
    {
        new = old;
        new.Header16.NextEntry = 0;
        new.Header16.Depth = 0;
        new.Header16.Sequence = old.Header16.Sequence + 1;
        if (InterlockedCompareExchange128((__int64 *)list, new.Region, new.Alignment, (__int64 *)&old))
            return entry;
    }
    return slist_pop_entry_slow( list );
#else
    SLIST_HEADER old, new;
    PSLIST_ENTRY entry;

    do
    {
        old = *list;
        if (!(entry = old.Next.Next)) return NULL;
        /* entry could be deleted by another thread */
        __TRY
        {
            new.Next.Next = entry->Next;
            new.Depth = old.Depth - 1;
            new.Sequence = old.Sequence + 1;
        }
        __EXCEPT_PAGE_FAULT
        {
        }
        __ENDTRY
    } while (InterlockedCompareExchange64((__int64 *)&list->Alignment, new.Alignment,
                                          old.Alignment) != old.Alignment);
    return entry;
#endif
}

/*************************************************************************
 *           RtlInterlockedPushListSListEx (NTDLL.@)
 */
PSLIST_ENTRY WINAPI RtlInterlockedPushListSListEx(PSLIST_HEADER list, PSLIST_ENTRY first,
                                                  PSLIST_ENTRY last, ULONG count)
{
    SLIST_HEADER old, new;

#ifdef _WIN64
    new.Header16.NextEntry = (ULONG_PTR)first >> 4;
    do
    {
        old = *list;
        new.Header16.Depth = old.Header16.Depth + count;
        new.Header16.Sequence = old.Header16.Sequence + 1;
        last->Next = (SLIST_ENTRY *)((ULONG_PTR)old.Header16.NextEntry << 4);
    } while (!InterlockedCompareExchange128((__int64 *)list, new.Region, new.Alignment, (__int64 *)&old));
    return (SLIST_ENTRY *)((ULONG_PTR)old.Header16.NextEntry << 4);
#else
    new.Next.Next = first;
    do
    {
        old = *list;
        new.Depth = old.Depth + count;
        new.Sequence = old.Sequence + 1;
        last->Next = old.Next.Next;
    } while (InterlockedCompareExchange64((__int64 *)&list->Alignment, new.Alignment,
                                          old.Alignment) != old.Alignment);
    return old.Next.Next;
#endif
}

/*************************************************************************
 *           RtlInterlockedPushListSList (NTDLL.@)
 */
DEFINE_FASTCALL_WRAPPER(RtlInterlockedPushListSList, 16)
PSLIST_ENTRY FASTCALL RtlInterlockedPushListSList(PSLIST_HEADER list, PSLIST_ENTRY first,
                                                  PSLIST_ENTRY last, ULONG count)
{
    return RtlInterlockedPushListSListEx(list, first, last, count);
}

/***********************************************************************
 *           RtlInitializeResource  (NTDLL.@)
 *
 * xxxResource() functions implement multiple-reader-single-writer lock.
 * The code is based on information published in WDJ January 1999 issue.
 */
void WINAPI RtlInitializeResource(LPRTL_RWLOCK rwl)
{
    if (!rwl) return;
    rwl->iNumberActive = 0;
    rwl->uExclusiveWaiters = 0;
    rwl->uSharedWaiters = 0;
    rwl->hOwningThreadId = 0;
    rwl->dwTimeoutBoost = 0; /* no info on this one, default value is 0 */
    RtlInitializeCriticalSectionEx( &rwl->rtlCS, 0, RTL_CRITICAL_SECTION_FLAG_FORCE_DEBUG_INFO );
    rwl->rtlCS.DebugInfo->Spare[0] = (DWORD_PTR)(__FILE__ ": RTL_RWLOCK.rtlCS");
    NtCreateSemaphore( &rwl->hExclusiveReleaseSemaphore, SEMAPHORE_ALL_ACCESS, NULL, 0, 65535 );
    NtCreateSemaphore( &rwl->hSharedReleaseSemaphore, SEMAPHORE_ALL_ACCESS, NULL, 0, 65535 );
}

/***********************************************************************
 *           WNF Notification Stubs (NTDLL.@)
 */
NTSTATUS WINAPI RtlSubscribeWnfStateChangeNotification( void **subscription, ULONG64 state_name,
                                                        ULONG change_stamp, void *callback,
                                                        void *context, void *type_id,
                                                        ULONG serialization_group, ULONG flags )
{
    FIXME( "(%p, %016llx, %lu, %p, %p, %p, %lu, %lu): stub\n",
           subscription, (long long unsigned int)state_name, change_stamp, callback, context, type_id, serialization_group, flags );
    if (subscription) *subscription = (void *)0xdeadbeef;
    return STATUS_SUCCESS;
}

NTSTATUS WINAPI RtlUnsubscribeWnfStateChangeNotification( void *subscription )
{
    FIXME( "(%p): stub\n", subscription );
    return STATUS_SUCCESS;
}

NTSTATUS WINAPI NtQueryWnfStateData( const ULONG64 *state_name, const void *type_id, const void *explicit_scope,
                                     ULONG *change_stamp, void *buffer, ULONG *buffer_size )
{
    FIXME( "(%p, %p, %p, %p, %p, %p): stub\n", state_name, type_id, explicit_scope, change_stamp, buffer, buffer_size );
    if (change_stamp) *change_stamp = 1;
    if (buffer_size) *buffer_size = 0;
    return STATUS_SUCCESS;
}

NTSTATUS WINAPI RtlQueryWnfStateData( ULONG64 *state_name, void *type_id, void *buffer, ULONG *buffer_size, ULONG *change_stamp )
{
    FIXME( "(%p, %p, %p, %p, %p): stub\n", state_name, type_id, buffer, buffer_size, change_stamp );
    return STATUS_SUCCESS;
}

NTSTATUS WINAPI RtlPublishWnfStateData( ULONG64 *state_name, void *type_id, const void *buffer, ULONG buffer_size, void *explicit_scope )
{
    FIXME( "(%p, %p, %p, %lu, %p): stub\n", state_name, type_id, buffer, buffer_size, explicit_scope );
    return STATUS_SUCCESS;
}

/***********************************************************************
 *           RtlDeleteResource   (NTDLL.@)
 */
void WINAPI RtlDeleteResource(LPRTL_RWLOCK rwl)
{
    if (!rwl) return;
    RtlEnterCriticalSection( &rwl->rtlCS );
    if( rwl->iNumberActive || rwl->uExclusiveWaiters || rwl->uSharedWaiters )
        ERR("Deleting active MRSW lock (%p), expect failure\n", rwl );
    rwl->hOwningThreadId = 0;
    rwl->uExclusiveWaiters = rwl->uSharedWaiters = 0;
    rwl->iNumberActive = 0;
    NtClose( rwl->hExclusiveReleaseSemaphore );
    NtClose( rwl->hSharedReleaseSemaphore );
    RtlLeaveCriticalSection( &rwl->rtlCS );
    rwl->rtlCS.DebugInfo->Spare[0] = 0;
    RtlDeleteCriticalSection( &rwl->rtlCS );
}

/***********************************************************************
 *          RtlAcquireResourceExclusive	(NTDLL.@)
 */
BYTE WINAPI RtlAcquireResourceExclusive(LPRTL_RWLOCK rwl, BYTE fWait)
{
    BYTE retVal = 0;

    if (!rwl) return 0;

    for (;;)
    {
        RtlEnterCriticalSection( &rwl->rtlCS );
        if( rwl->iNumberActive == 0 ) /* lock is free */
        {
            rwl->iNumberActive = -1;
            retVal = 1;
        }
        else if( rwl->iNumberActive < 0 ) /* exclusive lock in progress */
        {
            if( rwl->hOwningThreadId == ULongToHandle(GetCurrentThreadId()) )
            {
                retVal = 1;
                rwl->iNumberActive--;
                break;
            }
        wait:
            if( fWait )
            {
                NTSTATUS status;

                rwl->uExclusiveWaiters++;

                RtlLeaveCriticalSection( &rwl->rtlCS );
                status = NtWaitForSingleObject( rwl->hExclusiveReleaseSemaphore, FALSE, NULL );
                if( HIWORD(status) ) break;
                continue; /* restart the acquisition to avoid deadlocks */
            }
        }
        else  /* one or more shared locks are in progress */
            if( fWait )
                goto wait;

        if( retVal == 1 ) rwl->hOwningThreadId = ULongToHandle(GetCurrentThreadId());
        break;
    }
    RtlLeaveCriticalSection( &rwl->rtlCS );
    return retVal;
}

/***********************************************************************
 *          RtlAcquireResourceShared  (NTDLL.@)
 */
BYTE WINAPI RtlAcquireResourceShared(LPRTL_RWLOCK rwl, BYTE fWait)
{
    NTSTATUS status = STATUS_UNSUCCESSFUL;
    BYTE retVal = 0;

    if (!rwl) return 0;
    for (;;)
    {
        RtlEnterCriticalSection( &rwl->rtlCS );
        if( rwl->iNumberActive < 0 )
        {
            if( rwl->hOwningThreadId == ULongToHandle(GetCurrentThreadId()) )
            {
                rwl->iNumberActive--;
                retVal = 1;
                break;
            }

            if( fWait )
            {
                rwl->uSharedWaiters++;
                RtlLeaveCriticalSection( &rwl->rtlCS );
                status = NtWaitForSingleObject( rwl->hSharedReleaseSemaphore, FALSE, NULL );
                if( HIWORD(status) ) break;
                continue;
            }
        }
        else
        {
            if( status != STATUS_WAIT_0 ) /* otherwise RtlReleaseResource() has already done it */
                rwl->iNumberActive++;
            retVal = 1;
        }
        break;
    }
    RtlLeaveCriticalSection( &rwl->rtlCS );
    return retVal;
}


/***********************************************************************
 *           RtlReleaseResource  (NTDLL.@)
 */
void WINAPI RtlReleaseResource(LPRTL_RWLOCK rwl)
{
    RtlEnterCriticalSection( &rwl->rtlCS );

    if( rwl->iNumberActive > 0 ) /* have one or more readers */
    {
	if( --rwl->iNumberActive == 0 )
	{
	    if( rwl->uExclusiveWaiters )
	    {
		rwl->uExclusiveWaiters--;
		NtReleaseSemaphore( rwl->hExclusiveReleaseSemaphore, 1, NULL );
	    }
	}
    }
    else if( rwl->iNumberActive < 0 ) /* have a writer, possibly recursive */
    {
	if( ++rwl->iNumberActive == 0 )
	{
	    rwl->hOwningThreadId = 0;
	    if( rwl->uExclusiveWaiters )
	    {
		rwl->uExclusiveWaiters--;
		NtReleaseSemaphore( rwl->hExclusiveReleaseSemaphore, 1, NULL );
	    }
	    else if( rwl->uSharedWaiters )
            {
                UINT n = rwl->uSharedWaiters;
                rwl->iNumberActive = rwl->uSharedWaiters; /* prevent new writers from joining until
                                                           * all queued readers have done their thing */
                rwl->uSharedWaiters = 0;
                NtReleaseSemaphore( rwl->hSharedReleaseSemaphore, n, NULL );
            }
	}
    }
    RtlLeaveCriticalSection( &rwl->rtlCS );
}


/***********************************************************************
 *           RtlDumpResource		(NTDLL.@)
 */
void WINAPI RtlDumpResource(LPRTL_RWLOCK rwl)
{
    if (!rwl) return;
    ERR( "%p: active count = %i waiting readers = %i waiting writers = %i owner thread = %p",
         rwl, rwl->iNumberActive, rwl->uSharedWaiters, rwl->uExclusiveWaiters, rwl->hOwningThreadId );
    ERR( "\n" );
}


struct barrier_impl
{
    LONG spin_count;
    LONG total_thread_count;
    volatile LONG reached_thread_count;
    volatile LONG structure_lock_count;
    volatile LONG waiting_thread_count;
    volatile LONG wait_barrier_complete;
};

C_ASSERT( sizeof(struct barrier_impl) <= sizeof(RTL_BARRIER) );

/***********************************************************************
 *           RtlInitBarrier  (NTDLL.@)
 */
NTSTATUS WINAPI RtlInitBarrier( RTL_BARRIER *barrier, LONG thread_count, LONG spin_count )
{
    struct barrier_impl *b = (struct barrier_impl *)barrier;

    TRACE( "barrier %p, thread_count %ld, spin_count %ld.\n", barrier, thread_count, spin_count );

    if (!barrier) return STATUS_INVALID_PARAMETER;
    b->total_thread_count = thread_count;
    b->spin_count = spin_count;
    b->reached_thread_count = 0;
    b->structure_lock_count = 0;
    b->waiting_thread_count = 0;
    b->wait_barrier_complete = 0;
    return STATUS_SUCCESS;
}


/***********************************************************************
 *           RtlDeleteBarrier  (NTDLL.@)
 */
void WINAPI RtlDeleteBarrier( RTL_BARRIER *barrier )
{
    struct barrier_impl *b = (struct barrier_impl *)barrier;
    LONG count;

    TRACE( "barrier %p.\n", barrier );

    if (!barrier) return;
    if (ReadAcquire( &b->reached_thread_count ) < b->total_thread_count && b->structure_lock_count)
    {
        /* On Windows this case will make RtlDeleteBarrier and the threads joining after wait forever,
         * unless the threads joining after will have SYNCHRONIZATION_BARRIER_FLAGS_NO_DELETE. */
        ERR( "called before the barrier wait is satisfied.\n" );
    }
    while ((count = ReadAcquire( &b->structure_lock_count )))
        RtlWaitOnAddress( (void *)&b->structure_lock_count, &count, sizeof(b->structure_lock_count), NULL );
}


/***********************************************************************
 *           RtlBarrier  (NTDLL.@)
 */
BOOLEAN WINAPI RtlBarrier( RTL_BARRIER *barrier, ULONG flags )
{
    static unsigned int once;
    static const LONG zero;

    struct barrier_impl *b = (struct barrier_impl *)barrier;
    unsigned int spin_count, count;
    BOOL ret = FALSE;

    TRACE( "barrier %p, flags %#lx.\n", barrier, flags );

    if (flags & ~0x10000 && !once++) FIXME( "Unknown flags %#lx.\n", flags );
    if (!barrier) return FALSE;

    /* Incrementing reached_thread_count may trigger RTL_BARRIER data desrtuction from another thread,
     * so lock RtlDeleteBarrier with waiting_thread_count before that. */
    if (flags & 0x10000) InterlockedIncrement( &b->structure_lock_count );

    /* On Windows the long wait doesn't consume CPU with any spin count, so probably the spin count
     * is limited or not used at all. */
    spin_count = min( 2000, (unsigned int)b->spin_count );

    /* Wait for previous wait iteration to complete. */
    count = 0;
    while (ReadAcquire( &b->reached_thread_count ) >= b->total_thread_count)
    {
        if (count < spin_count)
        {
            ++count;
            YieldProcessor();
            continue;
        }
        RtlWaitOnAddress( (void *)&b->reached_thread_count, &b->total_thread_count,
                          sizeof(b->reached_thread_count), NULL );
    }
    InterlockedIncrement( &b->waiting_thread_count );
    if (InterlockedIncrement( &b->reached_thread_count ) >= b->total_thread_count)
    {
        WriteRelease( &b->wait_barrier_complete, 1 );
        RtlWakeAddressAll( (const void *)&b->wait_barrier_complete );
        ret = TRUE;
        goto done;
    }
    count = 0;
    while (ReadAcquire( &b->reached_thread_count ) < b->total_thread_count )
    {
        if (count < spin_count)
        {
            ++count;
            YieldProcessor();
            continue;
        }
        RtlWaitOnAddress( (void *)&b->wait_barrier_complete, &zero, sizeof(b->wait_barrier_complete), NULL );
    }

done:
    if (!InterlockedDecrement( &b->waiting_thread_count ))
    {
        WriteRelease( &b->wait_barrier_complete, 0 );
        WriteRelease( &b->reached_thread_count, 0 );
        RtlWakeAddressAll( (const void *)&b->reached_thread_count );
    }

    if (flags & 0x10000 && !InterlockedDecrement( &b->structure_lock_count ))
    {
        /* Now RTL_BARRIER structure contents may become invalid. Signaling on its address should be fine, the worst
         * (unlikely) case it will wake something unrelated on reused address but that should be a legitimate spurious
         * wakeup case. */
        RtlWakeAddressAll( (const void *)&b->structure_lock_count );
    }
    return ret;
}
