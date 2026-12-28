/*
 * Wine private helper: the unified WinRT census writer ("winrt_census",
 * UWP refactor phase 3).  One flag-gated API replaces the ad-hoc inline
 * NtCreateFile/NtWriteFile census blocks (wcs_census in combase/string.c,
 * rln_census in kernelbase/locale.c): entries are queued in memory and a
 * dedicated per-process writer thread appends them to
 * /var/tmp/wa-lanes/logs/<category>_census.log — never inline file IO on a
 * hot API or exception path (the 376fb7921d9 revert law).
 *
 * Copyright 2026 Zhymabek Roman for the Wine project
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

/*
 * Enabled by the WINRT_CENSUS environment variable: a comma-separated list of
 * categories (e.g. WINRT_CENSUS=wcs,rln).  A category not listed — or an
 * unset variable — makes winrt_census_log() a no-op with no thread spawned.
 * WINRT_CENSUS is the single census flag; the older WV2_CENSUS file-path
 * hooks were retired (376fb7921d9: inline file IO in raise/activation paths
 * stalls apps pre-browser).
 *
 * Call sites that do expensive probe/format work (VirtualQuery, backtraces,
 * string walking) must check winrt_census_enabled( category ) first: with the
 * variable unset the module initializes disabled and every helper is a cheap
 * no-op (no thread, no log file, no heap allocation).
 *
 * Each category logs at most WINRT_CENSUS_MAX_ENTRIES entries per process
 * (the one-shot cap the former inline wrappers used); entries beyond the cap
 * are dropped.  winrt_census_log() only formats/queues in memory; the
 * writer thread snapshots the queue under the critical section and performs
 * NtCreateFile/NtWriteFile outside it, so callers never block behind file IO.
 *
 * Built on ntdll primitives only (RTL_CRITICAL_SECTION, RtlAllocateHeap,
 * CreateThread), so both kernelbase (which implements the Win32 layer) and
 * combase can host it.  Header-only, per-TU state: include it from the one
 * translation unit that hosts a DLL's census call sites, after winternl.h
 * (NtCreateFile/NtWriteFile/RtlInitUnicodeString come from there).
 */

#ifndef __WINE_WINRT_CENSUS_H
#define __WINE_WINRT_CENSUS_H

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <windef.h>
#include <winbase.h>
#include <winstring.h>
#include <winternl.h>

#define WINRT_CENSUS_MAX_ENTRIES 16
#define WINRT_CENSUS_MAX_LINE    384
#define WINRT_CENSUS_MAX_CATEGORIES 8
#define WINRT_CENSUS_DIR_W       L"\\??\\Z:\\var\\tmp\\wa-lanes\\logs\\"

struct winrt_census_category
{
    const char *name;
    char *entries[WINRT_CENSUS_MAX_ENTRIES];   /* owned formatted lines */
    LONG queued;                               /* lines not yet taken by writer */
    LONG inflight;                             /* lines taken and being written */
    LONG total;                                /* accepted entries (cap counter) */
};

static struct
{
    volatile LONG init;              /* 0 = not initialized, 1 = initializing, 2 = on */
    volatile LONG writer_ticks;      /* diagnostic: writer loop iterations */
    NTSTATUS writer_status;          /* diagnostic: last NtCreateFile status */
    int enabled_count;
    char names[WINRT_CENSUS_MAX_CATEGORIES][32];   /* owned category names */
    const char *enabled[WINRT_CENSUS_MAX_CATEGORIES];
    struct winrt_census_category categories[WINRT_CENSUS_MAX_CATEGORIES];
    RTL_CRITICAL_SECTION cs;
    HANDLE thread;
} winrt_census_state;

static DWORD WINAPI winrt_census_writer( void *arg )
{
    (void)arg;
    for (;;)
    {
        int i;

        winrt_census_state.writer_ticks++;
        Sleep( 100 );
        for (i = 0; i < WINRT_CENSUS_MAX_CATEGORIES; i++)
        {
            struct winrt_census_category *cat = &winrt_census_state.categories[i];
            char *batch[WINRT_CENSUS_MAX_ENTRIES];
            int taken = 0, j;
            WCHAR path[96];
            UNICODE_STRING str;
            OBJECT_ATTRIBUTES attr;
            IO_STATUS_BLOCK iosb;
            HANDLE handle;
            NTSTATUS status;
            int w, k;

            if (!cat->name) continue;

            /* Snapshot the queue under the lock and release it BEFORE any
             * file IO: winrt_census_log() callers must never block behind
             * the writer's NtCreateFile/NtWriteFile (376fb7921d9 law). */
            RtlEnterCriticalSection( &winrt_census_state.cs );
            if (cat->queued)
            {
                for (j = 0; j < WINRT_CENSUS_MAX_ENTRIES; j++)
                {
                    if (!cat->entries[j]) continue;
                    batch[taken++] = cat->entries[j];
                    cat->entries[j] = NULL;
                }
                cat->queued -= taken;
                cat->inflight += taken;
            }
            RtlLeaveCriticalSection( &winrt_census_state.cs );
            if (!taken) continue;

            w = wcslen( WINRT_CENSUS_DIR_W );
            memcpy( path, WINRT_CENSUS_DIR_W, w * sizeof(WCHAR) );
            for (k = 0; cat->name[k] && w < 88; k++) path[w++] = (WCHAR)(unsigned char)cat->name[k];
            path[w++] = '_'; path[w++] = 'c'; path[w++] = 'e'; path[w++] = 'n';
            path[w++] = 's'; path[w++] = 'u'; path[w++] = 's'; path[w++] = '.';
            path[w++] = 'l'; path[w++] = 'o'; path[w++] = 'g'; path[w] = 0;

            RtlInitUnicodeString( &str, path );
            InitializeObjectAttributes( &attr, &str, OBJ_CASE_INSENSITIVE, NULL, NULL );
            status = NtCreateFile( &handle, FILE_APPEND_DATA | SYNCHRONIZE, &attr, &iosb, NULL,
                                   FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   FILE_OPEN_IF, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0 );
            winrt_census_state.writer_status = status;
            if (status)
            {
                /* Re-queue the batch for the next tick (e.g. the log directory
                 * does not exist yet) so no accepted entry is lost. */
                RtlEnterCriticalSection( &winrt_census_state.cs );
                for (j = 0; j < taken; j++)
                {
                    int slot = -1;

                    for (k = 0; k < WINRT_CENSUS_MAX_ENTRIES; k++)
                        if (!cat->entries[k]) { slot = k; break; }
                    if (slot >= 0)
                    {
                        cat->entries[slot] = batch[j];
                        cat->queued++;
                    }
                    else RtlFreeHeap( GetProcessHeap(), 0, batch[j] );
                }
                cat->inflight -= taken;
                RtlLeaveCriticalSection( &winrt_census_state.cs );
                continue;
            }
            for (j = 0; j < taken; j++)
            {
                NtWriteFile( handle, NULL, NULL, NULL, &iosb, batch[j], strlen( batch[j] ), NULL, NULL );
                RtlFreeHeap( GetProcessHeap(), 0, batch[j] );
            }
            NtClose( handle );
            RtlEnterCriticalSection( &winrt_census_state.cs );
            cat->inflight -= taken;
            RtlLeaveCriticalSection( &winrt_census_state.cs );
        }
    }
    return 0;
}

/* Lazily parse WINRT_CENSUS and spawn the writer thread.  Returns the number
 * of enabled categories (0 = census disabled). */
static int winrt_census_init(void)
{
    char list[256];
    DWORD n;
    char *tok;

    if (InterlockedCompareExchange( &winrt_census_state.init, 1, 0 ) != 0)
    {
        while (winrt_census_state.init == 1) Sleep( 1 );
        return winrt_census_state.enabled_count;
    }

    n = GetEnvironmentVariableA( "WINRT_CENSUS", list, sizeof(list) );
    if (!n || n >= sizeof(list))
    {
        winrt_census_state.enabled_count = 0;
        InterlockedExchange( &winrt_census_state.init, 2 );
        return 0;
    }

    RtlInitializeCriticalSection( &winrt_census_state.cs );

    tok = list;
    while (tok && winrt_census_state.enabled_count < WINRT_CENSUS_MAX_CATEGORIES)
    {
        char *comma = strchr( tok, ',' );
        const char *name;
        int idx = winrt_census_state.enabled_count;

        if (comma) *comma = 0;
        while (*tok == ' ' || *tok == '\t') tok++;
        name = tok;
        if (*name)
        {
            /* own the name: `list` dies with this function's frame */
            lstrcpynA( winrt_census_state.names[idx], name, sizeof(winrt_census_state.names[0]) );
            winrt_census_state.enabled[idx] = winrt_census_state.names[idx];
            winrt_census_state.categories[idx].name = winrt_census_state.names[idx];
            winrt_census_state.enabled_count++;
        }
        tok = comma ? comma + 1 : NULL;
    }

    InterlockedExchange( &winrt_census_state.init, 2 );
    if (winrt_census_state.enabled_count)
    {
        /* CreateThread, not RtlCreateUserThread: a raw NT thread never runs
         * the loader's thread init and cannot resolve \??\<dosdev> paths. */
        winrt_census_state.thread = CreateThread( NULL, 0, winrt_census_writer, NULL, 0, NULL );
    }
    return winrt_census_state.enabled_count;
}

/* Cheap category gate for call sites that would otherwise do expensive probe
 * or formatting work before calling winrt_census_log().  With WINRT_CENSUS
 * unset this initializes once (disabled), then returns FALSE with no thread
 * and no file access. */
static inline BOOL WINAPI winrt_census_enabled( const char *category )
{
    int i;

    if (!winrt_census_state.init && winrt_census_init() == 0) return FALSE;
    while (winrt_census_state.init == 1) Sleep( 1 );
    if (!winrt_census_state.enabled_count) return FALSE;
    for (i = 0; i < winrt_census_state.enabled_count; i++)
        if (!strcmp( winrt_census_state.enabled[i], category )) return TRUE;
    return FALSE;
}

/* Test hook: restore the uninitialized state after a disabled initialization
 * (WINRT_CENSUS unset: no thread, no categories) so one test process can flip
 * the flag and exercise the enabled path.  Refuses once any category or the
 * writer thread exists. */
static inline BOOL WINAPI winrt_census_reset(void)
{
    if (winrt_census_state.thread || winrt_census_state.enabled_count) return FALSE;
    winrt_census_state.init = 0;
    winrt_census_state.writer_status = 0;
    winrt_census_state.writer_ticks = 0;
    memset( winrt_census_state.enabled, 0, sizeof(winrt_census_state.enabled) );
    memset( winrt_census_state.names, 0, sizeof(winrt_census_state.names) );
    memset( winrt_census_state.categories, 0, sizeof(winrt_census_state.categories) );
    return TRUE;
}

/* Queue one formatted line into <category> (first 16 per process).  The line
 * is written asynchronously by the census writer thread. */
static inline void WINAPI winrt_census_log( const char *category, const char *fmt, ... )
{
    struct winrt_census_category *cat = NULL;
    char *line;
    va_list args;
    int i, slot;
    LONG total;

    if (!winrt_census_state.init && winrt_census_init() == 0) return;
    while (winrt_census_state.init == 1) Sleep( 1 );
    if (!winrt_census_state.enabled_count) return;

    for (i = 0; i < winrt_census_state.enabled_count; i++)
        if (!strcmp( winrt_census_state.enabled[i], category )) { cat = &winrt_census_state.categories[i]; break; }
    if (!cat) return;

    total = InterlockedIncrement( &cat->total );
    if (total > WINRT_CENSUS_MAX_ENTRIES) return;   /* one-shot cap */

    if (!(line = RtlAllocateHeap( GetProcessHeap(), 0, WINRT_CENSUS_MAX_LINE ))) return;
    va_start( args, fmt );
    vsnprintf( line, WINRT_CENSUS_MAX_LINE - 1, fmt, args );
    va_end( args );
    strcat( line, "\n" );

    RtlEnterCriticalSection( &winrt_census_state.cs );
    slot = -1;
    for (i = 0; i < WINRT_CENSUS_MAX_ENTRIES; i++)
        if (!cat->entries[i]) { slot = i; break; }
    if (slot >= 0)
    {
        cat->entries[slot] = line;
        cat->queued++;
        line = NULL;
    }
    RtlLeaveCriticalSection( &winrt_census_state.cs );
    if (line) RtlFreeHeap( GetProcessHeap(), 0, line );   /* queue was full */
}

/* Test hook: wait until every queued entry of every category is written. */
static inline BOOL WINAPI winrt_census_drain( ULONG timeout_ms )
{
    ULONG waited = 0;

    while (waited < timeout_ms)
    {
        int pending = 0;
        int i;
        RtlEnterCriticalSection( &winrt_census_state.cs );
        for (i = 0; i < WINRT_CENSUS_MAX_CATEGORIES; i++)
            pending += winrt_census_state.categories[i].queued + winrt_census_state.categories[i].inflight;
        RtlLeaveCriticalSection( &winrt_census_state.cs );
        if (!pending) return TRUE;
        Sleep( 50 );
        waited += 50;
    }
    return FALSE;
}

#endif /* __WINE_WINRT_CENSUS_H */
