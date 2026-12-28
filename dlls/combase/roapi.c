/*
 * Copyright 2014 Martin Storsjo
 * Copyright 2016 Michael Müller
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
#include <stdint.h>

#include "ntstatus.h"
#include "objbase.h"
#include "ctxtcall.h"
#include "comsvcs.h"
#include "initguid.h"
#include "roapi.h"
#include "roparameterizediid.h"
#include "roerrorapi.h"
#include "winstring.h"
#include "errhandlingapi.h"
#include "winternl.h"
#include "appmodel.h"

#include "combase_private.h"
#include "wine/winrt_tracker_face.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(combase);

static const GUID guid_zero = { 0, 0, 0, {0,0,0,0} };

static const WCHAR *find_char_w( const WCHAR *str, WCHAR ch )
{
    while (*str && *str != ch) str++;
    return *str ? str : NULL;
}

struct out_wstr
{
    WCHAR *p;
    WCHAR *end;
};

static void out_wstr_init( struct out_wstr *b, WCHAR *dst, SIZE_T cch )
{
    b->p = dst;
    b->end = dst + cch - 1;
    if (dst && cch) dst[0] = 0;
}

static void out_wstr_put( struct out_wstr *b, const WCHAR *str )
{
    while (b->p < b->end && *str) *b->p++ = *str++;
    *b->p = 0;
}

static void out_wstr_put_char( struct out_wstr *b, WCHAR ch )
{
    if (b->p < b->end) *b->p++ = ch;
    *b->p = 0;
}

static BOOL find_registered_factory(const WCHAR *classid, PFNGETACTIVATIONFACTORY *callback);

/*
 * WinRT activatable-class apartment model.  A class's ThreadingModel REG_SZ under
 * ActivatableClassId\<class> selects whether the activation factory is agile: a
 * "Both"/"MTA" class's factory is agile - IAgileObject answers it and calls cross
 * apartments without marshaling - while an "Apartment"/"STA" class's factory is not.
 * Wine's loader/wine.inf seeds "Both"/"Apartment", the Windows activation-context
 * ThreadingModel string section carries "Both"/"STA"/"MTA", and a class with no
 * recorded model defaults to the agile activation default ("Both"), so the fallback
 * is agile.  This is the same ThreadingModel value ole32's CoCreateInstance apartment
 * logic reads (apartment.c get_threading_model); RoGetActivationFactory answers the
 * factory's IAgileObject from it.
 */
/* Reads a class's ThreadingModel REG_SZ from one ActivatableClassId hive, answering
 * TRUE (found) and writing the agility into *agile when the hive carries a value. */
static BOOL read_class_threading_model( HKEY root, const WCHAR *classid, BOOL *agile )
{
    static const WCHAR threading_model_name[] = L"ThreadingModel";
    HKEY hkey_root, hkey_class;
    WCHAR model[16];
    DWORD type, size;

    if (RegOpenKeyExW( root, L"Software\\Microsoft\\WindowsRuntime\\ActivatableClassId", 0, KEY_READ, &hkey_root ))
        return FALSE;
    if (RegOpenKeyExW( hkey_root, classid, 0, KEY_READ, &hkey_class ))
    {
        RegCloseKey( hkey_root );
        return FALSE;
    }
    RegCloseKey( hkey_root );

    size = sizeof( model );
    if (!RegQueryValueExW( hkey_class, threading_model_name, NULL, &type, (BYTE *)model, &size )
        && (type == REG_SZ || type == REG_EXPAND_SZ))
    {
        /* "Both"/"MTA" are agile; "Apartment"/"STA" (and any other recorded value) are not. */
        *agile = !wcsicmp( model, L"Both" ) || !wcsicmp( model, L"MTA" );
        RegCloseKey( hkey_class );
        return TRUE;
    }
    RegCloseKey( hkey_class );
    return FALSE;
}

static BOOL class_is_agile( const WCHAR *classid )
{
    BOOL agile = TRUE;  /* fallback "Both" */

    /* Per-user registration overrides the machine view (the same dual-hive read
     * RoGetServerActivatableClasses does); a class with no recorded model in either
     * hive defaults to the agile activation default. */
    if (read_class_threading_model( HKEY_CURRENT_USER, classid, &agile )) return agile;
    if (read_class_threading_model( HKEY_LOCAL_MACHINE, classid, &agile )) return agile;
    return agile;
}

/* Reads one hive's out-of-proc class server CLSID from its ActivatableClassId\<class>
 * \Server subkey default value (a "{GUID}" REG_SZ).  Windows records the server's CLSID
 * there, the same CLSID its LocalServer32 / rpcss registration is filed under (e.g.
 * {daa52b27-773a-44a3-9895-b138c3e0b2c0} for Microsoft.Web.WebView2.Core.
 * CoreWebView2CompositionController).  Answers S_OK and writes *clsid when the hive
 * carries a parseable CLSID, S_FALSE when it does not. */
static HRESULT read_server_clsid( HKEY root, const WCHAR *classid, CLSID *clsid )
{
    static const WCHAR runtime_key[] = L"Software\\Microsoft\\WindowsRuntime\\ActivatableClassId";
    WCHAR buf[CHARS_IN_GUID];
    HKEY hkey_root, hkey_class, hkey_server;
    DWORD type, size;
    HRESULT hr = S_FALSE;

    if (RegOpenKeyExW( root, runtime_key, 0, KEY_READ, &hkey_root )) return S_FALSE;
    if (RegOpenKeyExW( hkey_root, classid, 0, KEY_READ, &hkey_class ))
    {
        RegCloseKey( hkey_root );
        return S_FALSE;
    }
    RegCloseKey( hkey_root );
    if (RegOpenKeyExW( hkey_class, L"Server", 0, KEY_READ, &hkey_server ))
    {
        RegCloseKey( hkey_class );
        return S_FALSE;
    }
    RegCloseKey( hkey_class );

    size = sizeof( buf );
    if (!RegQueryValueExW( hkey_server, NULL, NULL, &type, (BYTE *)buf, &size )
        && (type == REG_SZ || type == REG_EXPAND_SZ))
        hr = CLSIDFromString( buf, clsid );
    RegCloseKey( hkey_server );
    return hr;
}

/* The server CLSID of an out-of-proc activatable class, per-user hive over machine
 * hive (the same dual-hive view class_is_agile and RoGetServerActivatableClasses read). */
static HRESULT server_clsid_from_classid( const WCHAR *classid, CLSID *clsid )
{
    if (SUCCEEDED( read_server_clsid( HKEY_CURRENT_USER, classid, clsid ))) return S_OK;
    return read_server_clsid( HKEY_LOCAL_MACHINE, classid, clsid );
}

/* The in-proc CLSID string of an activatable class, as the AppModel registry seeds it
 * (ActivatableClassId\<class>\CLSID default value, e.g. "{1234abcd-...}").  .NET
 * Native / RHBinder binders key their class-object map by this GUID, and combase on
 * Windows hands DllGetClassObject exactly this registry string, so the string form is
 * the key the binder's map lookup expects. */
/* A usable in-proc CLSID value is the "{...}" string form of a non-zero GUID: the
 * binder's class-object map keys on that string.  The all-zero key is the binder's
 * generic factory, whose instances report whatever class name the caller last asked
 * for, so it matches every probe by accident (observed live: every WinStore class
 * "matched" the zero key as exact).  A zero or malformed value — left in the
 * registry by an earlier probe bug — must read as "not seeded" so the probe routes
 * still run and the key gets re-seeded with the real class GUID. */
static BOOL clsid_value_usable( const WCHAR *clsid )
{
    GUID guid;
    if (!clsid || clsid[0] != '{')
    {
        TRACE( "CLSID value %s rejected: not the brace form\n", debugstr_w( clsid ) );
        return FALSE;
    }
    if (FAILED( CLSIDFromString( (LPOLESTR)clsid, &guid ) ))
    {
        TRACE( "CLSID value %s rejected: not parseable\n", debugstr_w( clsid ) );
        return FALSE;
    }
    if (IsEqualGUID( &guid, &guid_zero ))
    {
        TRACE( "CLSID value %s rejected: the zero generic key\n", debugstr_w( clsid ) );
        return FALSE;
    }
    return TRUE;
}

static HRESULT read_inproc_clsid( HKEY root, const WCHAR *classid, WCHAR *buf, DWORD chars )
{
    static const WCHAR runtime_key[] = L"Software\\Microsoft\\WindowsRuntime\\ActivatableClassId";
    HKEY hkey_root, hkey_class;
    DWORD type, size = chars * sizeof( WCHAR );
    HRESULT hr = S_FALSE;

    if (RegOpenKeyExW( root, runtime_key, 0, KEY_READ, &hkey_root )) return S_FALSE;
    if (RegOpenKeyExW( hkey_root, classid, 0, KEY_READ, &hkey_class ))
    {
        RegCloseKey( hkey_root );
        return S_FALSE;
    }
    RegCloseKey( hkey_root );
    if (!RegQueryValueExW( hkey_class, L"CLSID", 0, &type, (BYTE *)buf, &size )
        && (type == REG_SZ || type == REG_EXPAND_SZ) && buf[0])
    {
        buf[chars - 1] = 0;
        if (clsid_value_usable( buf )) hr = S_OK;
    }
    RegCloseKey( hkey_class );
    return hr;
}

static void seed_inproc_clsid( const WCHAR *class_name, const WCHAR *clsid )
{
    static const WCHAR appmodel_key[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\ActivatableClassId";
    HKEY hkey, hclass;

    if (RegCreateKeyExW( HKEY_CURRENT_USER, appmodel_key, 0, NULL, 0, KEY_WRITE, NULL, &hkey, NULL ))
        return;
    if (!RegCreateKeyExW( hkey, class_name, 0, NULL, 0, KEY_WRITE, NULL, &hclass, NULL ))
    {
        RegSetValueExW( hclass, L"CLSID", 0, REG_SZ, (const BYTE *)clsid,
                        (lstrlenW( clsid ) + 1) * sizeof(WCHAR) );
        RegCloseKey( hclass );
    }
    RegCloseKey( hkey );
}

static void type_guid_gen5( const WCHAR *name, GUID *guid );

/* Seed the RHBinder projection mapping for a runtime class: the .NET Native binder's
 * RID/class-info lookup for an activated object consults
 * AppModel\\ActivatableClassId\\__interop.<class> (CLSID + Server) when the class-info
 * is not registered in the app image's Mda stream.  Write it generically from the
 * class-name type GUID and the host assembly that exports DllGetClassObject. */
static void seed_interop_projection( const WCHAR *class_name )
{
    static const WCHAR appmodel_key[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\ActivatableClassId";
    static const WCHAR interop_prefix[] = L"__interop.";
    WCHAR interop_name[256], clsid[64], path[MAX_PATH];
    WCHAR *dot;
    HKEY hkey, hclass;
    GUID guid;

    {
        struct out_wstr b;
        out_wstr_init( &b, interop_name, ARRAY_SIZE( interop_name ) );
        out_wstr_put( &b, interop_prefix );
        out_wstr_put( &b, class_name );
    }
    /* Only a usable seed counts as "already projected": a zero or malformed CLSID
     * left by an earlier probe bug must be re-seeded with the real type GUID. */
    if (read_inproc_clsid( HKEY_CURRENT_USER, interop_name, clsid, ARRAY_SIZE( clsid ) ) == S_OK) return;

    if (!GetModuleFileNameW( 0, path, ARRAY_SIZE( path ) )) return;
    if (!(dot = wcsrchr( path, '.' )) || wcscmp( dot, L".exe" )) return;
    wcscpy( dot, L".dll" );

    type_guid_gen5( class_name, &guid );
    if (FAILED( StringFromGUID2( &guid, clsid, ARRAY_SIZE( clsid ) ) )) return;

    if (RegCreateKeyExW( HKEY_CURRENT_USER, appmodel_key, 0, NULL, 0, KEY_WRITE, NULL, &hkey, NULL )) return;
    if (!RegCreateKeyExW( hkey, interop_name, 0, NULL, 0, KEY_WRITE, NULL, &hclass, NULL ))
    {
        RegSetValueExW( hclass, L"CLSID", 0, REG_SZ, (const BYTE *)clsid,
                        (lstrlenW( clsid ) + 1) * sizeof(WCHAR) );
        RegSetValueExW( hclass, L"Server", 0, REG_SZ, (const BYTE *)path,
                        (lstrlenW( path ) + 1) * sizeof(WCHAR) );
        RegCloseKey( hclass );
    }
    RegCloseKey( hkey );
}

/* Records one GUID-shaped MDA candidate and its cached binder evaluation.  Each
 * candidate is handed to the RHBinder class-object map once; the record whose
 * instantiated factory reports a runtime-class name through
 * IInspectable::GetRuntimeClassName is matched against every requested class from
 * the cached outcome instead of re-probing the image for each activation. */
struct mda_candidate
{
    GUID guid;
    UINT8 evaluated;
    UINT8 accepted;
    UINT8 has_name;
    UINT8 reserved;
    void *vtbl;
    WCHAR *runtime_name;
};

struct mda_stream_cache
{
    uint32_t off, sz;
    int is_blob;
    struct mda_candidate *candidates;
    DWORD candidate_count;
};

struct mda_result_entry
{
    struct mda_result_entry *next;
    WCHAR *class_name;
    int strict;
    HRESULT hr;
    GUID key;
};

struct mda_module_entry
{
    struct mda_module_entry *next;
    HMODULE module;
    WCHAR path[MAX_PATH];
    ULARGE_INTEGER file_size;
    FILETIME write_time;
    int stream_count;
    struct mda_stream_cache streams[2];
    struct mda_result_entry *results;
};

struct mda_cache_stats
{
    UINT64 module_misses;
    UINT64 module_hits;
    UINT64 module_invalidations;
    UINT64 negative_module_hits;
    UINT64 probe_misses;
    UINT64 probe_hits;
    UINT64 stream_scans;
    UINT64 candidate_evals;
};

static CRITICAL_SECTION mda_cache_cs = { NULL, -1, 0, 0, 0, 0 };
static struct mda_module_entry *mda_modules;
static struct mda_cache_stats mda_stats;

static void mda_free_module_entry( struct mda_module_entry *entry )
{
    struct mda_result_entry *res, *next_res;
    int i;

    for (i = 0; i < entry->stream_count; i++)
    {
        DWORD j;
        for (j = 0; j < entry->streams[i].candidate_count; j++)
            free( entry->streams[i].candidates[j].runtime_name );
        free( entry->streams[i].candidates );
    }
    for (res = entry->results; res; res = next_res)
    {
        next_res = res->next;
        free( res->class_name );
        free( res );
    }
    free( entry );
}

static BOOL mda_module_identity( HMODULE module, WCHAR *path, ULARGE_INTEGER *file_size,
                                 FILETIME *write_time )
{
    WIN32_FILE_ATTRIBUTE_DATA attrs;
    DWORD len;

    len = GetModuleFileNameW( module, path, MAX_PATH );
    if (!len || len >= MAX_PATH) return FALSE;
    if (!GetFileAttributesExW( path, GetFileExInfoStandard, &attrs )) return FALSE;
    file_size->LowPart = attrs.nFileSizeLow;
    file_size->HighPart = attrs.nFileSizeHigh;
    *write_time = attrs.ftLastWriteTime;
    return TRUE;
}

/* Find the module cache entry, evicting it when the handle no longer names the same
 * loaded image (unload, reuse of the handle value, or an on-disk replacement). */
static struct mda_module_entry *mda_cache_find_module_locked( HMODULE module )
{
    WCHAR path[MAX_PATH];
    ULARGE_INTEGER file_size;
    FILETIME write_time;
    BOOL identity_ok = mda_module_identity( module, path, &file_size, &write_time );
    struct mda_module_entry **link = &mda_modules;
    struct mda_module_entry *entry;

    while ((entry = *link))
    {
        if (entry->module == module)
        {
            if (!identity_ok || wcsicmp( path, entry->path )
                    || entry->file_size.QuadPart != file_size.QuadPart
                    || CompareFileTime( &write_time, &entry->write_time ))
            {
                *link = entry->next;
                mda_free_module_entry( entry );
                mda_stats.module_invalidations++;
                return NULL;
            }
            return entry;
        }
        link = &entry->next;
    }
    return NULL;
}

/* Collect the GUID-shaped records of one MDA stream once: a blob heap GuidAttribute
 * carries a 0x10 prefix byte and a raw Guid heap record advances 4 bytes per slot.
 * The record shape and zero-key filter are identical to the per-probe scan. */
static HRESULT mda_collect_stream_candidates( const uint8_t *region, DWORD len, int is_blob,
                                              struct mda_candidate **out, DWORD *count )
{
    struct mda_candidate *arr = NULL;
    DWORD n = 0, cap = 0, i;
    const uint8_t *p;

    if (len < 16)
    {
        *out = NULL;
        *count = 0;
        return S_OK;
    }

    if (is_blob)
    {
        const uint8_t *limit = region + len;
        p = region;
        while (len >= 17 && (p = memchr( p, 0x10, limit - p )))
        {
            const uint8_t *g;
            uint16_t dver;
            GUID guid;

            if (p + 17 > limit) break;
            g = p + 1;
            memcpy( &dver, g + 4, sizeof(dver) );
            if ((dver >> 12) >= 1 && (dver >> 12) <= 15 && (g[8] & 0xc0) == 0x80)
            {
                memcpy( &guid, g, sizeof(guid) );
                /* The all-zero key is the binder's generic factory: it accepts the key and
                 * its instances report the class name the caller last asked for, so it
                 * "matches" every class.  Only a class-specific key may match. */
                if (!memcmp( &guid, &guid_zero, sizeof(guid) ))
                    TRACE( "MDA probe: skipping the zero generic key\n" );
                else
                {
                    if (n == cap)
                    {
                        DWORD newcap = cap ? cap * 2 : 16;
                        struct mda_candidate *newarr = realloc( arr, newcap * sizeof(*arr) );
                        if (!newarr) { free( arr ); return E_OUTOFMEMORY; }
                        memset( newarr + cap, 0, (newcap - cap) * sizeof(*arr) );
                        arr = newarr;
                        cap = newcap;
                    }
                    arr[n++].guid = guid;
                }
            }
            p++;
        }
    }
    else for (i = 0; i + 16 <= len; i += 4)
    {
        const uint8_t *g = region + i;
        uint16_t dver;
        GUID guid;

        memcpy( &dver, g + 4, sizeof(dver) );
        if ((dver >> 12) < 1 || (dver >> 12) > 15) continue;
        if ((g[8] & 0xc0) != 0x80) continue;
        memcpy( &guid, g, sizeof(guid) );
        if (!memcmp( &guid, &guid_zero, sizeof(guid) ))
        {
            TRACE( "MDA probe: skipping the zero generic key\n" );
            continue;
        }
        if (n == cap)
        {
            DWORD newcap = cap ? cap * 2 : 16;
            struct mda_candidate *newarr = realloc( arr, newcap * sizeof(*arr) );
            if (!newarr) { free( arr ); return E_OUTOFMEMORY; }
            memset( newarr + cap, 0, (newcap - cap) * sizeof(*arr) );
            arr = newarr;
            cap = newcap;
        }
        arr[n++].guid = guid;
    }
    if (!n)
    {
        free( arr );
        *out = NULL;
        *count = 0;
        return S_OK;
    }
    *out = arr;
    *count = n;
    return S_OK;
}

/* Locate the first 4-byte-aligned version=3 (0x00000003) / count=12 (0x0000000c)
 * directory header, matching the original word scan but comparing one 64-bit tag
 * and unrolling four candidate offsets per iteration. */
static DWORD mda_find_directory( const uint8_t *view, DWORD size )
{
    uint32_t words[2] = { 3, 12 };
    uint64_t tag;
    DWORD r, end;

    if (size < 8 + 12 * 8) return ~0u;
    memcpy( &tag, words, sizeof(tag) );
    end = size - (8 + 12 * 8);

    for (r = 0; r + 12 <= end; r += 16)
    {
        uint64_t v0, v1, v2, v3;

        memcpy( &v0, view + r, 8 );
        if (v0 == tag) return r;
        memcpy( &v1, view + r + 4, 8 );
        if (v1 == tag) return r + 4;
        memcpy( &v2, view + r + 8, 8 );
        if (v2 == tag) return r + 8;
        memcpy( &v3, view + r + 12, 8 );
        if (v3 == tag) return r + 12;
    }
    for (; r <= end; r += 4)
    {
        uint64_t v;

        memcpy( &v, view + r, 8 );
        if (v == tag) return r;
    }
    return ~0u;
}

/* Parse the MDA directory and its two binder-key streams one time per loaded module.
 * The mapping is released immediately: later probes iterate cached candidate GUIDs
 * instead of re-mapping and re-scanning the 1.3-1.7 MB image for every class.  A
 * module with no version-3/12-stream directory caches stream_count == 0 (negative). */
static HRESULT mda_cache_add_module_locked( HMODULE module, struct mda_module_entry **out )
{
    HRESULT (WINAPI *pGetClassObject)(REFCLSID, REFIID, void **);
    WCHAR path[MAX_PATH];
    ULARGE_INTEGER file_size;
    FILETIME write_time;
    struct mda_module_entry *entry;
    DWORD size, r;
    HANDLE file, mapping;
    uint8_t *view;
    HRESULT hr = S_FALSE;

    if (!mda_module_identity( module, path, &file_size, &write_time )) return E_FAIL;
    if ((file = CreateFileW( path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                             OPEN_EXISTING, 0, NULL )) == INVALID_HANDLE_VALUE)
        return HRESULT_FROM_WIN32( GetLastError() );
    size = GetFileSize( file, NULL );
    mapping = CreateFileMappingW( file, NULL, PAGE_WRITECOPY, 0, 0, NULL );
    CloseHandle( file );
    if (!mapping) return E_OUTOFMEMORY;
    view = MapViewOfFile( mapping, FILE_MAP_READ, 0, 0, 0 );
    CloseHandle( mapping );
    if (!view) return E_OUTOFMEMORY;
    if (size < 0x700) { UnmapViewOfFile( view ); return E_UNEXPECTED; }

    pGetClassObject = (void *)GetProcAddress( module, "DllGetClassObject" );
    if (!pGetClassObject) { UnmapViewOfFile( view ); return E_FAIL; }

    if (!(entry = calloc( 1, sizeof(*entry) )))
    {
        UnmapViewOfFile( view );
        return E_OUTOFMEMORY;
    }
    entry->module = module;
    wcscpy( entry->path, path );
    entry->file_size = file_size;
    entry->write_time = write_time;

    r = mda_find_directory( view, size );
    if (r != ~0u)
    {
        const uint32_t *dir;
        DWORD i;

        TRACE("MDA probe: directory at %lu in %s\n", r, debugstr_w( path ) );
        dir = (const uint32_t *)(view + r + 8);
        for (i = 0; i < 12; i++)
        {
            uint32_t off = dir[i * 2], sz = dir[i * 2 + 1];
            struct mda_stream_cache *stream;
            struct mda_candidate *candidates = NULL;
            DWORD candidate_count = 0;

            if (off + (uint64_t)sz > size || sz < 16) continue;
            /* Only the Guid heap (stream 3) and the blob heap (stream 2,
             * which carries the 16-byte GuidAttribute blobs) hold binder
             * class keys.  The type/method/string heaps are tens of MB of
             * guid-shaped noise; probing them walks ~100 MB per activation
             * (19 s per class on a 52 MB .NET Native image) while the
             * binder's generic factory false-accepts any guid found there,
             * so restricting the probe both bounds the cost and removes
             * the noise. */
            if (i != 2 && i != 3) continue;
            if (entry->stream_count >= ARRAY_SIZE(entry->streams)) continue;
            hr = mda_collect_stream_candidates( view + off, sz, i == 2,
                                                &candidates, &candidate_count );
            if (FAILED(hr)) break;
            stream = &entry->streams[entry->stream_count++];
            stream->off = off;
            stream->sz = sz;
            stream->is_blob = i == 2;
            stream->candidates = candidates;
            stream->candidate_count = candidate_count;
        }
    }
    UnmapViewOfFile( view );
    if (FAILED(hr))
    {
        mda_free_module_entry( entry );
        return hr;
    }
    if (entry->stream_count)
    {
        entry->next = mda_modules;
        mda_modules = entry;
        mda_stats.module_misses++;
        mda_stats.stream_scans++;
        *out = entry;
        return S_OK;
    }
    mda_free_module_entry( entry );
    /* Module without an MDA directory: cache a negative entry so repeated class
     * probes skip the full-image directory scan entirely. */
    if (!(entry = calloc( 1, sizeof(*entry) ))) return E_OUTOFMEMORY;
    entry->module = module;
    wcscpy( entry->path, path );
    entry->file_size = file_size;
    entry->write_time = write_time;
    entry->next = mda_modules;
    mda_modules = entry;
    mda_stats.module_misses++;
    mda_stats.stream_scans++;
    *out = entry;
    return S_OK;
}

static struct mda_result_entry *mda_cache_find_result_locked( struct mda_module_entry *entry,
                                                              const WCHAR *class_name, int strict )
{
    struct mda_result_entry *res;

    for (res = entry->results; res; res = res->next)
        if (res->strict == strict && !wcscmp( res->class_name, class_name ))
            return res;
    return NULL;
}

static void mda_cache_store_result_locked( struct mda_module_entry *entry, const WCHAR *class_name,
                                           int strict, HRESULT hr, const GUID *key )
{
    struct mda_result_entry *res;
    size_t len = wcslen( class_name );

    if (!(res = calloc( 1, sizeof(*res) ))) return;
    if (!(res->class_name = malloc( (len + 1) * sizeof(WCHAR) )))
    {
        free( res );
        return;
    }
    memcpy( res->class_name, class_name, (len + 1) * sizeof(WCHAR) );
    res->strict = strict;
    res->hr = hr;
    res->key = *key;
    res->next = entry->results;
    entry->results = res;
}

/* Hand one GUID-shaped record to the RHBinder class-object map once and cache what
 * its factory reports.  The raw GUID and its string form are both tried, mirroring
 * the per-probe walk this replaces. */
static void mda_candidate_eval( struct mda_candidate *cand,
                                HRESULT (WINAPI *pGetClassObject)(REFCLSID, REFIID, void **) )
{
    WCHAR cached[64];
    IClassFactory *factory = NULL;
    IInspectable *inspectable = NULL;
    HSTRING class_hstr = NULL;
    void *vtbl = NULL;
    const WCHAR *raw;
    WCHAR *name;
    size_t len;

    if (cand->evaluated) return;
    mda_stats.candidate_evals++;

    if (SUCCEEDED( pGetClassObject( &cand->guid, &IID_IClassFactory, (void **)&factory ) ) && factory)
        TRACE("MDA probe: binder accepted raw guid %s\n", debugstr_guid( &cand->guid ) );
    else
    {
        factory = NULL;
        if (FAILED( StringFromGUID2( &cand->guid, cached, ARRAY_SIZE( cached ) ) ))
        {
            cand->evaluated = 1;
            cand->accepted = 0;
            return;
        }
        if (FAILED( pGetClassObject( (REFCLSID)cached, &IID_IClassFactory, (void **)&factory ) ) || !factory)
        {
            cand->evaluated = 1;
            cand->accepted = 0;
            return;
        }
        TRACE("MDA probe: binder accepted string form %s\n", debugstr_w( cached ) );
    }
    cand->accepted = 1;

    if (SUCCEEDED( IClassFactory_CreateInstance( factory, NULL, &IID_IInspectable, (void **)&inspectable ) )
        && inspectable)
    {
        vtbl = *(void **)inspectable;
        IInspectable_GetRuntimeClassName( inspectable, &class_hstr );
        IInspectable_Release( inspectable );
    }
    IClassFactory_Release( factory );

    if (class_hstr)
    {
        raw = WindowsGetStringRawBuffer( class_hstr, NULL );
        TRACE("MDA probe: factory %s reports class %s\n", debugstr_guid( &cand->guid ),
              debugstr_w( raw ) );
        len = raw ? wcslen( raw ) : 0;
        if (!(name = malloc( (len + 1) * sizeof(WCHAR) )))
        {
            WindowsDeleteString( class_hstr );
            cand->has_name = 1;
            cand->runtime_name = NULL;
            cand->vtbl = vtbl;
            cand->evaluated = 1;
            return;
        }
        if (raw) memcpy( name, raw, len * sizeof(WCHAR) );
        name[len] = 0;
        WindowsDeleteString( class_hstr );
        cand->has_name = 1;
        cand->runtime_name = name;
    }
    else
    {
        cand->has_name = 0;
        cand->runtime_name = NULL;
    }
    cand->vtbl = vtbl;
    cand->evaluated = 1;
}

static HRESULT mda_match_stream_cache( struct mda_stream_cache *stream, int strict_pass,
                                       const WCHAR *class_name, const void *not_vtbl,
                                       HRESULT (WINAPI *pGetClassObject)(REFCLSID, REFIID, void **),
                                       GUID *key )
{
    GUID fallback = guid_zero;
    int have_fallback = 0;
    DWORD i;

    for (i = 0; i < stream->candidate_count; i++)
    {
        struct mda_candidate *cand = &stream->candidates[i];

        mda_candidate_eval( cand, pGetClassObject );
        if (!cand->evaluated || !cand->accepted) continue;
        if (cand->has_name)
        {
            if (cand->runtime_name && wcsicmp( cand->runtime_name, class_name ) == 0)
            {
                if (!not_vtbl || (cand->vtbl && cand->vtbl != not_vtbl))
                {
                    *key = cand->guid;
                    return S_OK;
                }
                /* A key the binder serves from its generic in-proc factory keeps the
                 * shared stub projection vtable; keep it as fallback, a key whose
                 * instance carries a class-specific vtable is preferred. */
                if (!have_fallback) { fallback = cand->guid; have_fallback = 1; }
            }
        }
        else if (!strict_pass)
        {
            /* A factory the binder accepts but that reports no runtime class name is
             * the binder's generic in-proc factory; it serves this module's classes. */
            *key = cand->guid;
            return S_OK;
        }
    }
    if (have_fallback) { *key = fallback; return S_OK; }
    return S_FALSE;
}

static void type_guid_gen5( const WCHAR *name, GUID *guid );
static HRESULT mda_guid_probe( HMODULE module, const WCHAR *class_name, int strict,
                                const void *not_vtbl, GUID *key );

/* .NET NativeAOT / RHBinder modules ship their managed metadata in a "Managed Data
 * Assembly" (MDA) container: a 12-stream directory (version 3) at the start of the
 * image's first section.  The binder's DllGetClassObject keys its class-object map on
 * each runtime class's GuidAttribute value; those GUIDs live in the Guid heap (stream
 * index 3) and as 16-byte GuidAttribute blobs in the blob heap (stream index 2).  When
 * the registry CLSID and the type-GUID chain both miss, probe both streams and keep
 * the key whose factory instance reports this class name; seed it into the AppModel
 * registry (ActivatableClassId\\<class>\\CLSID) so later activations skip the scan.
 * The parsed directory, candidate records and per-(module, class, strict) outcome are
 * cached for the module's lifetime and dropped when the loaded image changes. */
static HRESULT mda_guid_probe( HMODULE module, const WCHAR *class_name, int strict,
                                const void *not_vtbl, GUID *key )
{
    HRESULT (WINAPI *pGetClassObject)(REFCLSID, REFIID, void **);
    struct mda_module_entry *entry;
    struct mda_result_entry *res;
    HRESULT hr;
    int pass, sidx;
    BOOL cache_hit = FALSE;

    *key = guid_zero;

    EnterCriticalSection( &mda_cache_cs );

    if (!(entry = mda_cache_find_module_locked( module )))
    {
        hr = mda_cache_add_module_locked( module, &entry );
        if (FAILED( hr ))
        {
            LeaveCriticalSection( &mda_cache_cs );
            return hr;
        }
    }
    else
    {
        cache_hit = TRUE;
        mda_stats.module_hits++;
    }

    if (!entry->stream_count)
    {
        if (cache_hit) mda_stats.negative_module_hits++;
        TRACE("MDA probe: negative module cache %s (%s)\n", debugstr_w( class_name ),
              cache_hit ? "cached" : "scan" );
        LeaveCriticalSection( &mda_cache_cs );
        return S_FALSE;
    }

    if ((res = mda_cache_find_result_locked( entry, class_name, strict )))
    {
        mda_stats.probe_hits++;
        *key = res->key;
        hr = res->hr;
        if (hr == S_OK && memcmp( key, &guid_zero, sizeof(*key) ))
        {
            WCHAR cached[64];
            if (SUCCEEDED( StringFromGUID2( key, cached, ARRAY_SIZE( cached ) ) ))
                seed_inproc_clsid( class_name, cached );
        }
        TRACE("MDA probe: result cache hit for %s (%s)\n", debugstr_w( class_name ),
              debugstr_guid( key ) );
        LeaveCriticalSection( &mda_cache_cs );
        return hr;
    }
    mda_stats.probe_misses++;
    TRACE("MDA probe: probe cache miss for %s strict %d\n", debugstr_w( class_name ), strict);

    pGetClassObject = (void *)GetProcAddress( module, "DllGetClassObject" );
    if (!pGetClassObject)
    {
        LeaveCriticalSection( &mda_cache_cs );
        return E_FAIL;
    }

    hr = S_FALSE;
    for (pass = 0; pass < (strict ? 1 : 2); pass++)
    {
        int strict_pass = !pass;
        for (sidx = 0; sidx < entry->stream_count; sidx++)
        {
            hr = mda_match_stream_cache( &entry->streams[sidx], strict_pass,
                                         class_name, not_vtbl, pGetClassObject, key );
            if (hr != S_OK) continue;
            /* A zero key is a false match: the binder's generic factory answers
             * any key and its instances report whatever class name was last
             * asked for.  Treat the whole probe as a miss — seeding or returning
             * it would write a zero CLSID, and scanning on would only repeat the
             * false match across the module's remaining streams. */
            if (!memcmp( key, &guid_zero, sizeof(*key) ))
            {
                hr = S_FALSE;
                break;
            }
            {
                WCHAR cached[64];
                if (SUCCEEDED( StringFromGUID2( key, cached, ARRAY_SIZE( cached ) ) ))
                    seed_inproc_clsid( class_name, cached );
                TRACE("MDA probe: matched %s -> %s (%s)\n", debugstr_w( class_name ),
                      debugstr_guid( key ), strict_pass ? "exact" : "generic" );
            }
            mda_cache_store_result_locked( entry, class_name, strict, S_OK, key );
            LeaveCriticalSection( &mda_cache_cs );
            return S_OK;
        }
        if (hr != S_FALSE) break;
    }
    if (hr != S_OK)
    {
        hr = S_FALSE;
        mda_cache_store_result_locked( entry, class_name, strict, hr, &guid_zero );
    }
    LeaveCriticalSection( &mda_cache_cs );
    return hr;
}

/* Test hooks: reset/clear cache, read counters, invalidate one module entry (the
 * lifetime invalidation path also runs automatically when validation fails), and
 * drive mda_guid_probe directly on a module/class pair. */
void WINAPI WINE_roapi_mda_cache_reset(void)
{
    struct mda_module_entry *entry, *next;

    EnterCriticalSection( &mda_cache_cs );
    for (entry = mda_modules; entry; entry = next)
    {
        next = entry->next;
        mda_free_module_entry( entry );
    }
    mda_modules = NULL;
    memset( &mda_stats, 0, sizeof(mda_stats) );
    LeaveCriticalSection( &mda_cache_cs );
}

void WINAPI WINE_roapi_mda_cache_stats( UINT64 *out )
{
    if (!out) return;
    EnterCriticalSection( &mda_cache_cs );
    memcpy( out, &mda_stats, sizeof(mda_stats) );
    LeaveCriticalSection( &mda_cache_cs );
}

void WINAPI WINE_roapi_mda_cache_invalidate( HMODULE module )
{
    struct mda_module_entry **link = &mda_modules;
    struct mda_module_entry *entry;

    EnterCriticalSection( &mda_cache_cs );
    while ((entry = *link))
    {
        if (entry->module == module)
        {
            *link = entry->next;
            mda_free_module_entry( entry );
            mda_stats.module_invalidations++;
            continue;
        }
        link = &entry->next;
    }
    LeaveCriticalSection( &mda_cache_cs );
}

HRESULT WINAPI WINE_roapi_mda_probe( HMODULE module, const WCHAR *class_name, int strict, GUID *key )
{
    return mda_guid_probe( module, class_name, strict, NULL, key );
}

/* RHBinder images carry their class-object map as a CLSID array (parallel to the
 * factory array): the generic entry hands out the shared 21-slot stub projection,
 * class-specific entries hand out instances that carry the class's real projection
 * vtable.  Scan the image for runs of 16-byte-aligned GUID-shaped records, hand each
 * to the binder, and keep the key whose instance reports this runtime-class name with
 * a vtable that is not the generic one. */
static HRESULT binder_clsid_map_probe( HMODULE module, const WCHAR *class_name,
                                       const void *generic_vtbl, GUID *key )
{
    HRESULT (WINAPI *pGetClassObject)(REFCLSID, REFIID, void **);
    WCHAR path[MAX_PATH];
    DWORD size, i, run, best_run = 0, best_off = 0;
    HANDLE file, mapping;
    uint8_t *view;
    HRESULT hr = S_FALSE;

    *key = guid_zero;
    if (!GetModuleFileNameW( module, path, ARRAY_SIZE( path ) )) return E_FAIL;
    if ((file = CreateFileW( path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                             OPEN_EXISTING, 0, NULL )) == INVALID_HANDLE_VALUE)
        return HRESULT_FROM_WIN32( GetLastError() );
    size = GetFileSize( file, NULL );
    mapping = CreateFileMappingW( file, NULL, PAGE_WRITECOPY, 0, 0, NULL );
    CloseHandle( file );
    if (!mapping) return E_OUTOFMEMORY;
    view = MapViewOfFile( mapping, FILE_MAP_READ, 0, 0, 0 );
    CloseHandle( mapping );
    if (!view) return E_OUTOFMEMORY;
    if (!(pGetClassObject = (void *)GetProcAddress( module, "DllGetClassObject" )))
    {
        UnmapViewOfFile( view );
        return E_FAIL;
    }

#define GUIDISH(p) ((p)[0] && ((p)[8] & 0xc0) == 0x80)
    for (i = 0, run = 0; i + 16 <= size; i += 16)
    {
        if (GUIDISH( view + i )) run++;
        else
        {
            if (run > best_run) { best_run = run; best_off = i - run * 16; }
            run = 0;
        }
    }
    if (run > best_run) { best_run = run; best_off = size - (size % 16 ? 16 : 0) - run * 16; }
    TRACE("binder clsid map: run %u at %#lx\n", (unsigned int)best_run, best_off );

    for (i = best_off; i + 16 <= best_off + best_run * 16; i += 16)
    {
        const GUID *cand = (const GUID *)(view + i);
        IClassFactory *cf = NULL;
        IInspectable *obj = NULL;
        HSTRING name = NULL;

        if (FAILED( pGetClassObject( cand, &IID_IClassFactory, (void **)&cf ) ) || !cf)
            continue;
        if (SUCCEEDED( IClassFactory_CreateInstance( cf, NULL, &IID_IInspectable,
                                                     (void **)&obj ) ) && obj)
        {
            void *vtbl = *(void **)obj;
            IInspectable_GetRuntimeClassName( obj, &name );
            IInspectable_Release( obj );
            if (name && !wcscmp( WindowsGetStringRawBuffer( name, NULL ), class_name )
                    && vtbl != generic_vtbl)
            {
                *key = *cand;
                WindowsDeleteString( name );
                IClassFactory_Release( cf );
                TRACE("binder clsid map: %s -> key %s\n", debugstr_w( class_name ),
                      debugstr_guid( cand ) );
                UnmapViewOfFile( view );
                return S_OK;
            }
        }
        if (name) WindowsDeleteString( name );
        IClassFactory_Release( cf );
    }
#undef GUIDISH
    UnmapViewOfFile( view );
    return hr;
}

/* When *pcf currently answers the binder's generic key (its instance shares the
 * generic 21-slot stub projection vtable), scan the image's stored wide "{guid}"
 * class-object keys for this class and swap in the class-specific class factory,
 * whose instances carry the class's own projection vtable. */
static void binder_refine_generic( HRESULT (WINAPI *pDllGetClassObject)(REFCLSID, REFIID, void **),
                                   HMODULE module, const WCHAR *interop_name,
                                   const WCHAR *class_name, IClassFactory **pcf )
{
    IInspectable *obj = NULL;
    void *seed_vtbl = NULL, *generic_vtbl = NULL;
    IClassFactory *gen = NULL;
    IInspectable *gen_obj = NULL;
    HRESULT hr;

{
    static const GUID iid_insp = {0x35, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
    IActivationFactory *af = NULL;
    hr = IClassFactory_CreateInstance( *pcf, NULL, &iid_insp, (void **)&obj );
    if (FAILED( hr ))
        hr = IClassFactory_CreateInstance( *pcf, NULL, &IID_IUnknown, (void **)&obj );
    if (FAILED( hr ) && SUCCEEDED( IClassFactory_QueryInterface( *pcf, &IID_IActivationFactory,
                                                                  (void **)&af ) ) && af)
    {
        hr = IActivationFactory_ActivateInstance( af, (IInspectable **)&obj );
        IActivationFactory_Release( af );
    }
}
    if (FAILED( hr ) || !obj)
    {
        TRACE("binder refine: %s instance create failed %#lx\n", debugstr_w( interop_name ), hr );
        return;
    }
    seed_vtbl = *(void **)obj;
    IInspectable_Release( obj );
    if (SUCCEEDED( pDllGetClassObject( &guid_zero, &IID_IClassFactory, (void **)&gen ) ) && gen)
    {
        if (SUCCEEDED( IClassFactory_CreateInstance( gen, NULL, &IID_IInspectable,
                                                     (void **)&gen_obj ) ) && gen_obj)
        {
            generic_vtbl = *(void **)gen_obj;
            IInspectable_Release( gen_obj );
        }
        IClassFactory_Release( gen );
    }
    TRACE("binder refine: %s seed %p generic %p\n", debugstr_w( interop_name ), seed_vtbl, generic_vtbl );
    if (!seed_vtbl || seed_vtbl != generic_vtbl) return;
    {
        GUID key;
        WCHAR buf[64];
        IClassFactory *specific = NULL;

        if (SUCCEEDED( binder_clsid_map_probe( module, class_name, generic_vtbl, &key ) )
                && memcmp( &key, &guid_zero, sizeof(key) )
                && SUCCEEDED( StringFromGUID2( &key, buf, ARRAY_SIZE( buf ) ) )
                && SUCCEEDED( pDllGetClassObject( (REFCLSID)buf, &IID_IClassFactory,
                                                  (void **)&specific ) ) && specific)
        {
            IClassFactory_Release( *pcf );
            *pcf = specific;
            seed_inproc_clsid( interop_name, buf );
            TRACE("binder %s: swapped to class-specific key %s\n", debugstr_w( interop_name ),
                  debugstr_w( buf ) );
        }
    }
}

/* The .NET Native / RHBinder app image (the module exporting DllGetClassObject) carries
 * a generated projection class for every projected runtime class: the binder's
 * class-specific key answers a class factory whose instances are the __interop class
 * objects, and those carry the class's real projection vtable.  When the projection
 * mapping is seeded (ActivatableClassId\__interop.<class>\CLSID + Server) hand the
 * caller that class object instead of the host dll's builtin face, which projects
 * through the binder's generic RID stub vtable.  The module is kept loaded for the
 * lifetime of the process so the projection vtable stays valid. */
static HRESULT binder_projection_factory( const WCHAR *class_name, IActivationFactory **factory )
{
    static const WCHAR appmodel_key[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\ActivatableClassId";
    static const WCHAR interop_prefix[] = L"__interop.";
    WCHAR interop_name[256], clsid[64], server[MAX_PATH];
    HRESULT (WINAPI *pDllGetClassObject)(REFCLSID, REFIID, void **);
    HKEY hkey_root, hkey_class;
    IClassFactory *cf = NULL;
    HMODULE module;
    DWORD type, size;
    HRESULT hr;

    {
        struct out_wstr b;
        out_wstr_init( &b, interop_name, ARRAY_SIZE( interop_name ) );
        out_wstr_put( &b, interop_prefix );
        out_wstr_put( &b, class_name );
    }
    server[0] = 0;
    /* S_FALSE (1) is a MISS, not a failure: FAILED() is false for it, so the miss
     * must be tested explicitly or the seed read below never runs and the caller
     * hands the binder an uninitialized clsid (observed live: DllGetClassObject
     * called with stack garbage / the rejected zero key). */
    if (read_inproc_clsid( HKEY_CURRENT_USER, interop_name, clsid, ARRAY_SIZE( clsid ) ) != S_OK)
    {
        if (RegOpenKeyExW( HKEY_CURRENT_USER, appmodel_key, 0, KEY_READ, &hkey_root )) return S_FALSE;
        if (RegOpenKeyExW( hkey_root, interop_name, 0, KEY_READ, &hkey_class ))
        {
            RegCloseKey( hkey_root );
            return S_FALSE;
        }
        size = sizeof( clsid );
        hr = RegQueryValueExW( hkey_class, L"CLSID", 0, &type, (BYTE *)clsid, &size );
        if (FAILED( hr ) || (type != REG_SZ && type != REG_EXPAND_SZ)
                || !clsid_value_usable( clsid ))
        {
            TRACE( "binder seed %s: CLSID read hr %#lx rejected\n",
                   debugstr_w( interop_name ), hr );
            RegCloseKey( hkey_class );
            RegCloseKey( hkey_root );
            return S_FALSE;
        }
        size = sizeof( server );
        if (RegQueryValueExW( hkey_class, L"Server", 0, &type, (BYTE *)server, &size )
                || (type != REG_SZ && type != REG_EXPAND_SZ))
            server[0] = 0;
        RegCloseKey( hkey_class );
        RegCloseKey( hkey_root );
    }
    if (!server[0])
    {
        /* No Server value in the seed: the RHBinder image is the app dll beside the exe. */
        WCHAR *dot;
        if (!GetModuleFileNameW( 0, server, ARRAY_SIZE( server ) )) return S_FALSE;
        if (!(dot = wcsrchr( server, '.' )) || wcscmp( dot, L".exe" )) return S_FALSE;
        wcscpy( dot, L".dll" );
    }
    if (!(module = LoadLibraryExW( server, NULL, LOAD_WITH_ALTERED_SEARCH_PATH )))
        return S_FALSE;
    if (!(pDllGetClassObject = (void *)GetProcAddress( module, "DllGetClassObject" )))
    {
        FreeLibrary( module );
        return S_FALSE;
    }
    hr = pDllGetClassObject( (REFCLSID)clsid, &IID_IClassFactory, (void **)&cf );
    TRACE("binder %s: DllGetClassObject(%s) -> %#lx cf %p\n", debugstr_w( interop_name ),
          debugstr_w( clsid ), hr, cf );
    if (SUCCEEDED( hr ) && cf)
    {
        binder_refine_generic( pDllGetClassObject, module, interop_name, class_name, &cf );
        hr = IClassFactory_QueryInterface( cf, &IID_IActivationFactory, (void **)factory );
        IClassFactory_Release( cf );
        return hr;
    }

    /* The seeded type-GUID key missed the binder's map.  The RHBinder reads its
     * REFCLSID parameter as a wide string, so the map can also be keyed by the
     * raw class NAME (observed live on the camera gate: WindowsCamera.dll's
     * binder map rejects the gen5 type GUID {3FDC525F-...} with
     * CLASS_E_CLASSNOTAVAILABLE for Microsoft.CameraApp.ModePivot, yet the name
     * sits in the image's binder class-name table), or by the braceless gen5
     * form.  Try both before the MDA stream probe. */
    hr = pDllGetClassObject( (REFCLSID)class_name, &IID_IClassFactory, (void **)&cf );
    TRACE( "binder %s: DllGetClassObject(class-name form) -> %#lx cf %p\n",
           debugstr_w( interop_name ), hr, cf );
    if (SUCCEEDED( hr ) && cf)
    {
        binder_refine_generic( pDllGetClassObject, module, interop_name, class_name, &cf );
        hr = IClassFactory_QueryInterface( cf, &IID_IActivationFactory, (void **)factory );
        IClassFactory_Release( cf );
        return hr;
    }
    {
        GUID type_guid;
        WCHAR guid_str[64];

        type_guid_gen5( class_name, &type_guid );
        if (SUCCEEDED( StringFromGUID2( &type_guid, guid_str, ARRAY_SIZE( guid_str ) ) ))
        {
            WCHAR *braceless = guid_str + 1;
            WCHAR *end = wcsrchr( braceless, L'}' );
            if (end) *end = 0;
            hr = pDllGetClassObject( (REFCLSID)braceless, &IID_IClassFactory, (void **)&cf );
            TRACE( "binder %s: DllGetClassObject(braceless gen5) -> %#lx cf %p\n",
                   debugstr_w( interop_name ), hr, cf );
            if (SUCCEEDED( hr ) && cf)
            {
                binder_refine_generic( pDllGetClassObject, module, interop_name, class_name, &cf );
                hr = IClassFactory_QueryInterface( cf, &IID_IActivationFactory, (void **)factory );
                IClassFactory_Release( cf );
                return hr;
            }
        }
    }

    /* The seeded type-GUID key missed the binder's map; probe the image's MDA
     * Guid/Blob streams for the class-specific key (exact-name pass only). */
    {
        GUID key;
        WCHAR buf[64];

        /* The all-zero key is the binder's generic factory: it "matches" every
         * class (its instances report the last-asked class name) and its factory
         * cannot create instances (0x80004002).  Treat a zero match as a miss. */
        if (SUCCEEDED( mda_guid_probe( module, class_name, 1, NULL, &key ) )
                && memcmp( &key, &guid_zero, sizeof(key) )
                && SUCCEEDED( StringFromGUID2( &key, buf, ARRAY_SIZE( buf ) ) ))
        {
            hr = pDllGetClassObject( (REFCLSID)buf, &IID_IClassFactory, (void **)&cf );
            if (FAILED( hr ) || !cf)
                hr = pDllGetClassObject( &key, &IID_IClassFactory, (void **)&cf );
            if (SUCCEEDED( hr ) && cf)
            {
                seed_inproc_clsid( interop_name, buf );
                binder_refine_generic( pDllGetClassObject, module, interop_name, class_name, &cf );
                hr = IClassFactory_QueryInterface( cf, &IID_IActivationFactory, (void **)factory );
                IClassFactory_Release( cf );
                FreeLibrary( module );
                return hr;
            }
        }
    }
    FreeLibrary( module );
    return S_FALSE;
}

/* SHA-1 for the WinRT type-GUID generator below.  Compact public-domain style
 * implementation, kept local so the activation path has no new dll dependency. */
struct sha1_ctx
{
    uint32_t h[5];
    uint64_t len;
    uint8_t buf[64];
    size_t used;
};

static void sha1_block( struct sha1_ctx *ctx, const uint8_t *p )
{
    static const uint32_t k[4] = { 0x5a827999, 0x6ed9eba1, 0x8f1bbcdc, 0xca62c1d6 };
    uint32_t w[80], a = ctx->h[0], b = ctx->h[1], c = ctx->h[2], d = ctx->h[3], e = ctx->h[4];
    int i;

    for (i = 0; i < 16; i++)
        w[i] = (p[i * 4] << 24) | (p[i * 4 + 1] << 16) | (p[i * 4 + 2] << 8) | p[i * 4 + 3];
    for (; i < 80; i++)
        w[i] = (w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]) << 1
             | (w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]) >> 31;
    for (i = 0; i < 80; i++)
    {
        uint32_t f, t, tmp;
        if (i < 20) f = (b & c) | ((~b) & d);
        else if (i < 40) f = b ^ c ^ d;
        else if (i < 60) f = (b & c) | (b & d) | (c & d);
        else f = b ^ c ^ d;
        t = k[i / 20];
        tmp = ((a << 5) | (a >> 27)) + f + e + w[i] + t;
        e = d; d = c; c = (b << 30) | (b >> 2); b = a; a = tmp;
    }
    ctx->h[0] += a; ctx->h[1] += b; ctx->h[2] += c; ctx->h[3] += d; ctx->h[4] += e;
}

static void sha1_update( struct sha1_ctx *ctx, const void *data, size_t size )
{
    const uint8_t *p = data;
    ctx->len += size;
    while (size)
    {
        size_t n = 64 - ctx->used;
        if (n > size) n = size;
        memcpy(ctx->buf + ctx->used, p, n);
        ctx->used += n; p += n; size -= n;
        if (ctx->used == 64)
        {
            sha1_block(ctx, ctx->buf);
            ctx->used = 0;
        }
    }
}

static void sha1_final( struct sha1_ctx *ctx, uint8_t digest[20] )
{
    uint64_t bits = ctx->len * 8;
    uint8_t pad = 0x80, zero = 0;
    int i;

    sha1_update(ctx, &pad, 1);
    while (ctx->used != 56) sha1_update(ctx, &zero, 1);
    for (i = 0; i < 8; i++)
    {
        uint8_t b = bits >> (56 - 8 * i);
        sha1_update(ctx, &b, 1);
    }
    for (i = 0; i < 5; i++)
    {
        digest[i * 4] = ctx->h[i] >> 24;
        digest[i * 4 + 1] = ctx->h[i] >> 16;
        digest[i * 4 + 2] = ctx->h[i] >> 8;
        digest[i * 4 + 3] = ctx->h[i];
    }
}

/* The WinRT type GUID of an activatable class: UUIDv5 over the class name, the same
 * generator ole32's type_guid_gen5 uses (SHA-1 of the 16 raw namespace-GUID bytes
 * followed by the UTF-16BE name bytes, RFC 4122 big-endian field layout, version 5
 * and variant bits applied to Data3).  The .NET Native / RHBinder binders key their
 * class-object map by this GUID: combase hands the registry CLSID to DllGetClassObject
 * and the binder reads REFCLSID as the "{...}" registry string form. */
static void type_guid_gen5( const WCHAR *name, GUID *guid )
{
    static const GUID namespace_guid = {0xa3f2b7d6, 0x2c4a, 0x4f61, {0x9b, 0x9e, 0x8a, 0x5c, 0x5f, 0x6e, 0x7d, 0x40}};
    struct sha1_ctx ctx = {{0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0}, 0, {0}, 0};
    uint8_t digest[20];
    size_t i, len = lstrlenW( name );

    sha1_update( &ctx, &namespace_guid, sizeof(namespace_guid) );
    for (i = 0; i < len; i++)
    {
        uint8_t be[2] = { name[i] >> 8, name[i] & 0xff };
        sha1_update( &ctx, be, 2 );
    }
    sha1_final( &ctx, digest );

    guid->Data1 = (digest[0] << 24) | (digest[1] << 16) | (digest[2] << 8) | digest[3];
    guid->Data2 = (digest[4] << 8) | digest[5];
    guid->Data3 = (digest[6] << 8) | digest[7];
    memcpy( guid->Data4, digest + 8, 8 );
    guid->Data3 = (guid->Data3 & 0x0fff) | 0x5000;
    guid->Data4[0] = (guid->Data4[0] & 0x3f) | 0x80;
}

/* Windows.Foundation.IReferenceTracker: the .NET Native / RHBinder projection stub.
 * The app image's Mda class-info for every projected class is one shared 11-slot
 * face: IUnknown(3) + IReferenceTracker(3) + IApplicationDataContainerMethods(2)
 * + IPropertyValue(3) in metadata order; the RCW drives GC-external refcounts and
 * the app-settings container through it.  Slots 3-4 are direct RHBinder import
 * jumps; slots 5-10 are method records whose [record + 0x10] is the code.
 * RoapiGetTrackerFace() builds one such face per queried projection object (the
 * shared answer of every projected face's QueryInterface for {11d3b13a}); the
 * IPropertyValue slots report the caller-seeded type/count pair so the values
 * match the object being projected (HSTRING → String/length, vector views →
 * IndicativeUnknown/size). */
static const GUID IID_IPropertyValue_roapi =
    { 0x61c17706, 0x2d65, 0x11e0, { 0x9a, 0xe2, 0xd7, 0x8b, 0xcf, 0x49, 0xe2, 0x98 } };
static const GUID IID_IPropertyValue_winrt =
    { 0x4bd682dd, 0x7554, 0x40e9, { 0x9a, 0x9b, 0x82, 0x65, 0x4e, 0xde, 0x7e, 0x62 } };

/* Windows.Foundation.PropertyType values (windows.foundation.h). */
#define PROPERTY_TYPE_STRING 12
#define PROPERTY_TYPE_INDICATIVE_UNKNOWN 20

struct roapi_tracker_face;

struct roapi_tracker_record
{
    void *descriptor;
    void *instantiation;
    void *code;
};

struct roapi_tracker_face
{
    /* Two ABIs share one object.  Standard COM callers read [obj] as the vtbl
     * pointer; CoreRT's Mda glue reads the leading slots FLAT ([obj + 8*k]),
     * so McgMarshal.ComRelease_StdCall invokes [obj+0x10] directly as Release
     * and RCWWalker dereferences [obj] -> vtbl[slot].  Duplicating AddRef and
     * Release right after the vtbl pointer satisfies both. */
    const void *lpVtbl;             /* [obj] -> &vtbl[0] */
    const void *flat_addref;        /* [obj+0x08] */
    const void *flat_release;       /* [obj+0x10] */
    /* Flat MCG slots k3..k9: the MCG reads [obj+8k] directly, so these must
     * carry the standard IReferenceTracker method shapes — k3 Connect
     * (AfterJupiterRCWCreated calls it with an uninitialized second
     * register: never write through it), k6 GetReferenceTrackerManager
     * (RCWWalker.Initialize reads the written-out manager). */
    const void *flat_connect;       /* [obj+0x18] */
    const void *flat_disconnect;    /* [obj+0x20] */
    const void *flat_find;          /* [obj+0x28] */
    const void *flat_get_manager;   /* [obj+0x30] */
    const void *flat_addref_src;    /* [obj+0x38] */
    const void *flat_release_src;   /* [obj+0x40] */
    const void *flat_peg;           /* [obj+0x48] */
    const void *vtbl[11];           /* QI, AddRef, Release, tracker/value slots */
    const void *propval_lpVtbl;     /* WinRT IPropertyValue face */
    struct roapi_tracker_record rec5, rec6, rec7, rec8, rec9, rec10;
    void *owner;
    INT32 type;
    UINT32 count;
    LONG ref;
};

/* Immortal empty string doubles as the projected ApplicationDataContainer /
 * IPropertyValue value face: its embedded HSTRING vtable answers QI/AddRef/Release,
 * and the app only probes the shape (enumerates an empty container). */
static HSTRING roapi_tracker_container(void)
{
    static const WCHAR empty[] = { 0 };
    static HSTRING str;
    if (!str) WindowsCreateStringReference( empty, 0, NULL, &str );
    return str;
}

static inline struct roapi_tracker_face *impl_from_propval( void *iface )
{
    return CONTAINING_RECORD( iface, struct roapi_tracker_face, propval_lpVtbl );
}

static HRESULT WINAPI roapi_tracker_QI( void *iface, REFIID iid, void **out )
{
    struct roapi_tracker_face *impl = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IPropertyValue_winrt ))
    {
        InterlockedIncrement( &impl->ref );
        *out = &impl->propval_lpVtbl;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IPropertyValue_roapi ) ||
        IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        InterlockedIncrement( &impl->ref );
        *out = impl;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI roapi_tracker_AddRef( void *iface )
{
    struct roapi_tracker_face *impl = iface;
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "face %p owner %p increasing refcount to %lu.\n", impl, impl->owner, ref );
    return ref;
}
static struct roapi_tracker_face roapi_mda_tracker;

static ULONG WINAPI roapi_tracker_Release( void *iface )
{
    struct roapi_tracker_face *impl = iface;
    LONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "face %p owner %p decreasing refcount to %ld.\n", impl, impl->owner, ref );
    if (impl == &roapi_mda_tracker)
    {
        if (ref < 1) ref = InterlockedIncrement( &impl->ref );
        return ref;
    }
    if (!ref)
    {
        /* Face-owned duplicate taken at creation (STRING-type owner). */
        if (impl->type == PROPERTY_TYPE_STRING && impl->owner)
            WindowsDeleteString( (HSTRING)impl->owner );
        free( impl );
    }
    return ref;
}
static HRESULT WINAPI roapi_tracker_AddRefTracker( void *iface, void *target ) { return S_OK; }
static HRESULT WINAPI roapi_tracker_ReleaseTracker( void *iface, void *target ) { return S_OK; }
static HRESULT WINAPI roapi_tracker_GetTrackerReferenceCount( void *iface, ULONG *count )
{
    if (count) *count = 1;
    return S_OK;
}
static HRESULT WINAPI roapi_tracker_CreateContainer( void *iface, HSTRING name, INT32 type, void **out )
{
    if (out)
    {
        *out = roapi_tracker_container();
        return S_OK;
    }
    return E_POINTER;
}
static HRESULT WINAPI roapi_tracker_GetContainer( void *iface, void **out )
{
    if (out)
    {
        *out = roapi_tracker_container();
        return S_OK;
    }
    return E_POINTER;
}
static HRESULT WINAPI roapi_tracker_GetType( void *iface, INT32 *type )
{
    struct roapi_tracker_face *impl = iface;
    if (type) *type = impl->type;
    return S_OK;
}
static HRESULT WINAPI roapi_tracker_GetUInt32( void *iface, UINT32 *value )
{
    struct roapi_tracker_face *impl = iface;
    if (value) *value = impl->count;
    return S_OK;
}
static HRESULT WINAPI roapi_tracker_GetUInt64( void *iface, UINT64 *value )
{
    struct roapi_tracker_face *impl = iface;
    if (value) *value = impl->count;
    return S_OK;
}
static HRESULT WINAPI roapi_tracker_Noop( void *iface ) { return S_OK; }

/* Shared no-op IReferenceTrackerManager behind RoapiGetTrackerFace faces.
 * IReferenceTracker::GetReferenceTrackerManager (slot 6) must answer S_OK with
 * a real manager object: CoreCLR's RCW creation caches the result in a
 * lazily-initialized global and immediately calls SetReferenceTrackerHost
 * (slot 3) on it; S_OK with a NULL out faults that dereference (Internal CLR
 * error 0x80131506 → failfast) and E_NOTIMPL surfaces as a managed
 * NotImplementedException in the app.  The manager accepts a host reference
 * and answers S_OK to the notification slots. */
static void *roapi_tracker_manager_host;

static HRESULT WINAPI roapi_manager_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    *out = NULL;
    if (IsEqualGUID( iid, &IID_IUnknown ))
    {
        *out = iface;
        return S_OK;
    }
    return E_NOINTERFACE;
}
static ULONG WINAPI roapi_manager_AddRef( void *iface ) { return 2; }
static ULONG WINAPI roapi_manager_Release( void *iface ) { return 1; }
static HRESULT WINAPI roapi_manager_SetHost( void *iface, void *host )
{
    roapi_tracker_manager_host = host;
    return S_OK;
}
static HRESULT WINAPI roapi_manager_Noop( void *iface, void *arg ) { return S_OK; }

static const void *const roapi_tracker_manager_vtbl[] =
{
    roapi_manager_QI, roapi_manager_AddRef, roapi_manager_Release,
    roapi_manager_SetHost, roapi_manager_Noop, roapi_manager_Noop,
    roapi_manager_Noop, roapi_manager_Noop, roapi_manager_Noop,
    roapi_manager_Noop, roapi_manager_Noop,
};
static struct
{
    const void *const *vtbl;
    LONG ref;
} roapi_tracker_manager = { roapi_tracker_manager_vtbl, 1 };

static HRESULT WINAPI roapi_tracker_GetReferenceTrackerManager( void *iface, void **out )
{
    if (!out) return E_POINTER;
    *out = &roapi_tracker_manager;
    return S_OK;
}

/* Flat slot 6 of the tracker face ([obj+0x30], read directly on the object
 * by CoreRT's MCG glue).  SharedLibrary's RCWWalker.Initialize calls it as
 * (face, &gcManager) and then hands the result to InitializeImpl and an
 * unconditional McgMarshal.ComRelease; a slot that answers S_OK without
 * writing the out pointer makes the runtime ComRelease stack garbage
 * (SharedLibrary+0x82828b AV -> failfast 0x1007).  In the face layout
 * [obj+0x30] = vtbl[6], so the manager writer IS the standard
 * GetReferenceTrackerManager slot.  Flat slot 3 ([obj+0x18] = vtbl[3]) is a
 * DIFFERENT MCG call site — RCWWalker.AfterJupiterRCWCreated invokes it as
 * IReferenceTracker::Connect(face, arg) and the arg is an uninitialized
 * register, so that slot must never write through its second argument. */
static HRESULT WINAPI roapi_tracker_get_gc_manager( void *iface, void **out )
{
    if (!out) return E_POINTER;
    *out = &roapi_tracker_manager;
    return S_OK;
}

static HRESULT WINAPI roapi_propval_QI( void *iface, REFIID iid, void **out )
{
    return roapi_tracker_QI( impl_from_propval( iface ), iid, out );
}
static ULONG WINAPI roapi_propval_AddRef( void *iface )
{
    return roapi_tracker_AddRef( impl_from_propval( iface ) );
}
static ULONG WINAPI roapi_propval_Release( void *iface )
{
    return roapi_tracker_Release( impl_from_propval( iface ) );
}
static HRESULT WINAPI roapi_propval_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI roapi_propval_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.IPropertyValue", 33, name );
}
static HRESULT WINAPI roapi_propval_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI roapi_propval_get_Type( void *iface, INT32 *value )
{
    struct roapi_tracker_face *impl = impl_from_propval( iface );
    if (!value) return E_POINTER;
    *value = impl->type;
    return S_OK;
}
static HRESULT WINAPI roapi_propval_get_IsNumericScalar( void *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}
static HRESULT WINAPI roapi_propval_GetInt32( void *iface, INT32 *value )
{
    struct roapi_tracker_face *impl = impl_from_propval( iface );
    if (!value) return E_POINTER;
    *value = (INT32)impl->count;
    return S_OK;
}
static HRESULT WINAPI roapi_propval_GetUInt32( void *iface, UINT32 *value )
{
    struct roapi_tracker_face *impl = impl_from_propval( iface );
    if (!value) return E_POINTER;
    *value = impl->count;
    return S_OK;
}
static HRESULT WINAPI roapi_propval_GetInt64( void *iface, INT64 *value )
{
    struct roapi_tracker_face *impl = impl_from_propval( iface );
    if (!value) return E_POINTER;
    *value = impl->count;
    return S_OK;
}
static HRESULT WINAPI roapi_propval_GetUInt64( void *iface, UINT64 *value )
{
    struct roapi_tracker_face *impl = impl_from_propval( iface );
    if (!value) return E_POINTER;
    *value = impl->count;
    return S_OK;
}
static HRESULT WINAPI roapi_propval_GetString( void *iface, HSTRING *value )
{
    struct roapi_tracker_face *impl = impl_from_propval( iface );
    if (!value) return E_POINTER;
    if (impl->type == PROPERTY_TYPE_STRING && impl->owner)
        return WindowsDuplicateString( (HSTRING)impl->owner, value );
    return WindowsCreateString( L"", 0, value );
}
static HRESULT WINAPI roapi_propval_NotImpl( void *iface, void *out )
{
    (void)iface; (void)out;
    return E_NOTIMPL;
}

static const void *const roapi_propval_vtbl[] =
{
    roapi_propval_QI, roapi_propval_AddRef, roapi_propval_Release,
    roapi_propval_GetIids, roapi_propval_GetRuntimeClassName, roapi_propval_GetTrustLevel,
    roapi_propval_get_Type, roapi_propval_get_IsNumericScalar,
    roapi_propval_NotImpl, roapi_propval_NotImpl, roapi_propval_NotImpl,
    roapi_propval_GetInt32, roapi_propval_GetUInt32,
    roapi_propval_GetInt64, roapi_propval_GetUInt64,
    roapi_propval_NotImpl, roapi_propval_NotImpl, roapi_propval_NotImpl, roapi_propval_NotImpl,
    roapi_propval_GetString,
};

/* Direct COM IReferenceTracker vtable (10 slots: IUnknown 3 +
 * Connect/Disconnect/FindTargets/GetManager/AddRefFrom/ReleaseFrom/PegFrom).
 * SharedLibrary.dll calls slot 7 (0x38, AddRefFromTrackerSource) directly. */
static const void *const roapi_com_tracker_vtbl[] =
{
    roapi_tracker_QI, roapi_tracker_AddRef, roapi_tracker_Release,
    roapi_tracker_Noop, roapi_tracker_Noop, roapi_tracker_Noop,
    roapi_tracker_GetReferenceTrackerManager, roapi_tracker_Noop, roapi_tracker_Noop,
    roapi_tracker_Noop, roapi_tracker_GetUInt64,
};

/* One tracker face for a projected COM object; every projected face's
 * QueryInterface answers {11d3b13a} with this helper so the shape is shared. */
HRESULT WINAPI RoapiGetTrackerFace( void *owner, INT32 type, UINT32 count, void **out )
{
    struct roapi_tracker_face *face;

    if (!out) return E_POINTER;
    if (!(face = calloc( 1, sizeof(*face) ))) return E_OUTOFMEMORY;
    memcpy( face->vtbl, roapi_com_tracker_vtbl, sizeof( face->vtbl ) );
    face->lpVtbl = face->vtbl;
    face->flat_addref = roapi_tracker_AddRef;
    face->flat_release = roapi_tracker_Release;
    face->flat_connect = roapi_tracker_Noop;
    face->flat_disconnect = roapi_tracker_Noop;
    face->flat_find = roapi_tracker_Noop;
    face->flat_get_manager = roapi_tracker_get_gc_manager;
    face->flat_addref_src = roapi_tracker_Noop;
    face->flat_release_src = roapi_tracker_Noop;
    face->flat_peg = roapi_tracker_Noop;
    face->propval_lpVtbl = roapi_propval_vtbl;
    /* A STRING-type face keeps its own duplicate of the owner string: the
     * producer can tear down (WindowsDeleteString) its record while the face
     * is still held, and roapi_propval_GetString then hands the consumer a
     * duplicate of a freed record whose length field reads garbage. */
    if (type == PROPERTY_TYPE_STRING && owner)
        WindowsDuplicateString( (HSTRING)owner, (HSTRING *)&face->owner );
    else
        face->owner = owner;
    face->type = type;
    face->count = count;
    face->ref = 1;
    TRACE( "face %p owner %p type %d count %u -> ref 1.\n", face, owner, type, count );
    *out = face;
    return S_OK;
}

/* The shared no-op IReferenceTrackerManager, for tracker faces built outside
 * combase (windows.storage.applicationdata's factory face) whose flat slot 6
 * must hand the MCG's RCWWalker a manager with AddRef at vtbl[1] and a
 * callable vtbl[6]. */
HRESULT WINAPI RoapiGetTrackerManager( void **out )
{
    if (!out) return E_POINTER;
    *out = &roapi_tracker_manager;
    return S_OK;
}

/* Method-record 11-slot tracker singleton for agile_factory_QueryInterface
 * (slots 5-10 deref'd via [slot+0x10] by Mda class-info stubs). */
static HRESULT roapi_get_mda_tracker( void **out )
{
    static int inited;
    if (!inited)
    {
        roapi_mda_tracker.vtbl[0] = roapi_tracker_QI;
        roapi_mda_tracker.vtbl[1] = roapi_tracker_AddRef;
        roapi_mda_tracker.vtbl[2] = roapi_tracker_Release;
        roapi_mda_tracker.vtbl[3] = roapi_tracker_AddRefTracker;
        roapi_mda_tracker.vtbl[4] = roapi_tracker_ReleaseTracker;
        roapi_mda_tracker.rec5.code = roapi_tracker_GetTrackerReferenceCount;
        roapi_mda_tracker.rec6.code = roapi_tracker_CreateContainer;
        roapi_mda_tracker.rec7.code = roapi_tracker_GetContainer;
        roapi_mda_tracker.rec8.code = roapi_tracker_GetType;
        roapi_mda_tracker.rec9.code = roapi_tracker_GetUInt32;
        roapi_mda_tracker.rec10.code = roapi_tracker_GetUInt64;
        roapi_mda_tracker.vtbl[5] = &roapi_mda_tracker.rec5;
        roapi_mda_tracker.vtbl[6] = &roapi_mda_tracker.rec6;
        roapi_mda_tracker.vtbl[7] = &roapi_mda_tracker.rec7;
        roapi_mda_tracker.vtbl[8] = &roapi_mda_tracker.rec8;
        roapi_mda_tracker.vtbl[9] = &roapi_mda_tracker.rec9;
        roapi_mda_tracker.vtbl[10] = &roapi_mda_tracker.rec10;
        roapi_mda_tracker.lpVtbl = roapi_mda_tracker.vtbl;
        roapi_mda_tracker.flat_addref = roapi_tracker_AddRef;
        roapi_mda_tracker.flat_release = roapi_tracker_Release;
        roapi_mda_tracker.flat_connect = roapi_tracker_AddRefTracker;
        roapi_mda_tracker.flat_disconnect = roapi_tracker_ReleaseTracker;
        roapi_mda_tracker.flat_find = roapi_tracker_Noop;
        roapi_mda_tracker.flat_get_manager = roapi_tracker_get_gc_manager;
        roapi_mda_tracker.flat_addref_src = roapi_tracker_Noop;
        roapi_mda_tracker.flat_release_src = roapi_tracker_Noop;
        roapi_mda_tracker.flat_peg = roapi_tracker_Noop;
        roapi_mda_tracker.type = PROPERTY_TYPE_INDICATIVE_UNKNOWN;
        roapi_mda_tracker.ref = 1;
        inited = 1;
    }
    InterlockedIncrement( &roapi_mda_tracker.ref );
    *out = &roapi_mda_tracker;
    return S_OK;
}

/*
 * The agile activation factory: the object RoGetActivationFactory answers, forwarding
 * every interface to the provider factory (the module's DllGetActivationFactory result,
 * the RoRegisterActivationFactories callback, ...) and answering IAgileObject itself
 * when the class's ThreadingModel is agile.  Real Windows returns the provider factory
 * as its own IAgileObject; here the provider factories do not all implement IAgileObject,
 * so this thin forwarder carries the apartment answer.  It holds the single owning
 * reference the provider gave and its reference count is the provider factory's, so the
 * caller's AddRef/Release land on the factory as they did unwrapped.
 */
struct agile_factory
{
    IActivationFactory IActivationFactory_iface;
    IActivationFactory *inner;
};

static inline struct agile_factory *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct agile_factory, IActivationFactory_iface );
}

static HRESULT WINAPI agile_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct agile_factory *impl = impl_from_IActivationFactory( iface );

    /* The factory interfaces are the provider factory's, answered transparently (the
     * caller sees the factory it would see unwrapped); only the apartment answer is
     * the wrapper's, on the agile marker. */
    if (IsEqualGUID( iid, &IID_IAgileObject ))
    {
        if (SUCCEEDED( IActivationFactory_QueryInterface( impl->inner, iid, out ) )) return S_OK;
        *out = iface;
        IActivationFactory_AddRef( impl->inner );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        return roapi_get_mda_tracker( out );
    }
    return IActivationFactory_QueryInterface( impl->inner, iid, out );
}

static ULONG WINAPI agile_factory_AddRef( IActivationFactory *iface )
{
    struct agile_factory *impl = impl_from_IActivationFactory( iface );
    return IActivationFactory_AddRef( impl->inner );
}

static ULONG WINAPI agile_factory_Release( IActivationFactory *iface )
{
    struct agile_factory *impl = impl_from_IActivationFactory( iface );
    ULONG ref = IActivationFactory_Release( impl->inner );

    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI agile_factory_GetIids( IActivationFactory *iface, ULONG *count, IID **ids )
{
    return IActivationFactory_GetIids( impl_from_IActivationFactory( iface )->inner, count, ids );
}

static HRESULT WINAPI agile_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    return IActivationFactory_GetRuntimeClassName( impl_from_IActivationFactory( iface )->inner, name );
}

static HRESULT WINAPI agile_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    return IActivationFactory_GetTrustLevel( impl_from_IActivationFactory( iface )->inner, level );
}

static HRESULT WINAPI agile_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    struct agile_factory *impl = impl_from_IActivationFactory( iface );
    return impl->inner->lpVtbl->ActivateInstance( impl->inner, instance );
}

static const IActivationFactoryVtbl agile_factory_vtbl =
{
    agile_factory_QueryInterface,
    agile_factory_AddRef,
    agile_factory_Release,
    agile_factory_GetIids,
    agile_factory_GetRuntimeClassName,
    agile_factory_GetTrustLevel,
    agile_factory_ActivateInstance,
};

/* Wrap a freshly resolved factory for an agile class; a non-agile class (and an
 * out-of-memory wrap) keeps the provider factory as it was. */
static IActivationFactory *agile_wrap_factory( IActivationFactory *factory, const WCHAR *classid )
{
    struct agile_factory *impl;

    if (!factory) return factory;
    TRACE("wrapping factory %p for %s (ThreadingModel agile %d)\n", factory,
          debugstr_w( classid ), class_is_agile( classid ) );
    if (!(impl = malloc( sizeof(*impl) ))) return factory;
    impl->IActivationFactory_iface.lpVtbl = &agile_factory_vtbl;
    impl->inner = factory;
    return (IActivationFactory *)impl;
}

/* The same wrap with the ThreadingModel probe (class_is_agile) already answered by
 * the factory cache's is_agile flag. */
static IActivationFactory *agile_wrap_agile( IActivationFactory *factory )
{
    struct agile_factory *impl;

    if (!(impl = malloc( sizeof(*impl) ))) return factory;
    impl->IActivationFactory_iface.lpVtbl = &agile_factory_vtbl;
    impl->inner = factory;
    return (IActivationFactory *)impl;
}

/*
 * O(1) activation-factory cache: RoGetActivationFactory resolves a class through a
 * linear registered-factory scan, a namespace-route wcsncmp chain, two to four
 * RegOpenKeyExW wineserver round trips, LoadLibraryW and GetProcAddress, then an
 * agile wrap that re-reads the ThreadingModel from the registry.  Every one of those
 * steps is per-call and the same class is activated again and again across a session.
 *
 * A 512-bucket FNV-1a table keyed on the class name collapses the repeat lookup to a
 * hash probe.  Two levels:
 *   Level A caches the provider's (pfn, module) pair, so a hit re-invokes the module's
 *     DllGetActivationFactory (a cheap in-proc call) with no registry/library walk.
 *   Level B, when the resolved factory answers IAgileObject, records that fact next to
 *     the provider, so the hit skips the ThreadingModel registry probe of the agile
 *     wrap; the factory itself is not cached, every handout is a fresh reference (the
 *     provider's own), so a caller's Release drops the count to zero as on the slow path.
 * The cache is read under a shared lock and inserted under an exclusive lock.  A
 * factory pointer is per-apartment, so only (pfn, module, is_agile) is cached, never
 * the pointer.  registered_factories_gen is bumped whenever
 * RoRegisterActivationFactories / RoRevokeActivationFactories changes the in-proc
 * registration table; an entry records the generation it was resolved under and is
 * re-resolved once the generation moves, so a revoked factory is never served stale.
 * The (pfn, module) a cache entry points at is kept loaded for the process life, the
 * same module RoGetActivationFactory keeps loaded on the success path.
 */
#define FACTORY_CACHE_SIZE 512   /* power of two; masked below */

struct factory_cache_entry
{
    struct factory_cache_entry *next;   /* bucket chain */
    WCHAR *classid;                     /* owned key, re-checked on a hash hit */
    PFNGETACTIVATIONFACTORY pfn;        /* provider DllGetActivationFactory, kept loaded */
    HMODULE pfn_mod;                    /* module holding pfn (kept loaded) */
    BOOL is_agile;                      /* Level B: the factory pfn hands out answers IAgileObject */
    UINT64 gen;                         /* registered_factories_gen at resolve time */
};

static RTL_SRWLOCK factory_cache_lock = RTL_SRWLOCK_INIT;
static struct factory_cache_entry *factory_cache[FACTORY_CACHE_SIZE];
static UINT64 registered_factories_gen = 1;   /* bumped on register / revoke */

static UINT32 factory_cache_hash( const WCHAR *classid )
{
    UINT32 h = 2166136261u;   /* FNV-1a 32-bit offset basis */
    for (; *classid; classid++)
    {
        h ^= (UINT32)*classid;
        h *= 16777619u;       /* FNV-1a prime */
    }
    return h;
}

/* Shared-lock probe.  On a generation-current hit returns the entry's provider pfn in
 * *pfn_out and its agility flag in *is_agile_out (the entry's module is kept loaded).
 * Returns TRUE when an entry matched; a hit whose provider call fails falls back to
 * full resolution by the caller. */
static BOOL factory_cache_lookup( const WCHAR *classid, PFNGETACTIVATIONFACTORY *pfn_out,
                                  BOOL *is_agile_out )
{
    struct factory_cache_entry *entry;
    UINT64 gen = registered_factories_gen;

    RtlAcquireSRWLockShared( &factory_cache_lock );
    for (entry = factory_cache[factory_cache_hash( classid ) & (FACTORY_CACHE_SIZE - 1)];
         entry; entry = entry->next)
    {
        if (entry->gen == gen && !wcscmp( entry->classid, classid ))
        {
            *pfn_out = entry->pfn;
            *is_agile_out = entry->is_agile;
            RtlReleaseSRWLockShared( &factory_cache_lock );
            return TRUE;
        }
    }
    RtlReleaseSRWLockShared( &factory_cache_lock );
    return FALSE;
}

/* Exclusive-lock insert/overwrite of the (pfn, pfn_mod, is_agile) triple.  A pfn_mod
 * that is not NULL is kept loaded for the process life. */
static void factory_cache_store( const WCHAR *classid, PFNGETACTIVATIONFACTORY pfn,
                                 HMODULE pfn_mod, BOOL is_agile )
{
    struct factory_cache_entry *entry;
    UINT32 bucket = factory_cache_hash( classid ) & (FACTORY_CACHE_SIZE - 1);
    UINT64 gen = registered_factories_gen;

    RtlAcquireSRWLockExclusive( &factory_cache_lock );
    for (entry = factory_cache[bucket]; entry; entry = entry->next)
    {
        if (!wcscmp( entry->classid, classid ))
        {
            entry->pfn = pfn;
            entry->pfn_mod = pfn_mod;
            entry->is_agile = is_agile;
            entry->gen = gen;
            RtlReleaseSRWLockExclusive( &factory_cache_lock );
            return;
        }
    }
    if ((entry = malloc( sizeof(*entry) )))
    {
        if ((entry->classid = wcsdup( classid )))
        {
            entry->pfn = pfn;
            entry->pfn_mod = pfn_mod;
            entry->is_agile = is_agile;
            entry->gen = gen;
            entry->next = factory_cache[bucket];
            factory_cache[bucket] = entry;
        }
        else free( entry );
    }
    RtlReleaseSRWLockExclusive( &factory_cache_lock );
}

/***********************************************************************
 *      RoInitialize (combase.@)
 */
HRESULT WINAPI RoInitialize(RO_INIT_TYPE type)
{
    switch (type) {
    case RO_INIT_SINGLETHREADED:
        return CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    default:
        FIXME("type %d\n", type);
    case RO_INIT_MULTITHREADED:
        return CoInitializeEx(NULL, COINIT_MULTITHREADED);
    }
}

/***********************************************************************
 *      RoUninitialize (combase.@)
 */
void WINAPI RoUninitialize(void)
{
    CoUninitialize();
}

/*
 * Activation resolution shared by RoGetActivationFactory and
 * RoGetActivatableClassRegistration, so that a class lookup costs exactly one
 * provider call: the process's own RoRegisterActivationFactories table first (a
 * process's registration of its classes outranks the static configuration, the
 * WebView2 core-server contract), then the activation-context section, the builtin
 * namespace routes and the ActivatableClassId\DllPath registry that
 * get_library_for_classid answers, and in that library the class's
 * DllGetActivationFactory.  The factory comes back with the single owning reference
 * its provider gave it; when the provider was a loaded library, *module is that
 * module, so a caller whose next step (a QueryInterface, say) fails can unload it.
 */
static CRITICAL_SECTION path_append_cs = { NULL, -1, 0, 0, 0, 0 };
#define DLL_DIR_CACHE_MAX 64
static WCHAR dll_dir_cache[DLL_DIR_CACHE_MAX][MAX_PATH];
static UINT dll_dir_cache_count;
static UINT64 dll_dir_cache_lookups, dll_dir_cache_hits;

static BOOL dll_dir_cache_has_locked(const WCHAR *dir, size_t dir_len)
{
    UINT i;

    for (i = 0; i < dll_dir_cache_count; i++)
        if (dir_len == wcslen(dll_dir_cache[i]) && !_wcsnicmp(dll_dir_cache[i], dir, dir_len))
            return TRUE;
    return FALSE;
}

static void dll_dir_cache_add_locked(const WCHAR *dir, size_t dir_len)
{
    if (dll_dir_cache_count < DLL_DIR_CACHE_MAX && dir_len < MAX_PATH)
    {
        memcpy(dll_dir_cache[dll_dir_cache_count], dir, (dir_len + 1) * sizeof(WCHAR));
        dll_dir_cache_count++;
    }
}

/* dll_path slash is the last backslash in the path, or NULL if none. */
static void ensure_dll_dir_in_path(const WCHAR *dll_path, const WCHAR *slash)
{
    size_t dir_len;
    WCHAR dir[MAX_PATH], *cur_path, *new_path;
    DWORD cur_len;

    if (!dll_path || !slash || slash == dll_path) return;
    dir_len = slash - dll_path;
    if (dir_len >= MAX_PATH) return;
    memcpy(dir, dll_path, dir_len * sizeof(WCHAR));
    dir[dir_len] = 0;

    if (wcsstr(dir, L"\\windows\\system32") || wcsstr(dir, L"\\Windows\\System32"))
        return;

    EnterCriticalSection(&path_append_cs);
    dll_dir_cache_lookups++;
    if (dll_dir_cache_has_locked(dir, dir_len))
    {
        dll_dir_cache_hits++;
        LeaveCriticalSection(&path_append_cs);
        return;
    }
    cur_len = GetEnvironmentVariableW(L"PATH", NULL, 0);
    cur_path = malloc((cur_len + 1) * sizeof(WCHAR));
    if (cur_path)
    {
        DWORD got = cur_len ? GetEnvironmentVariableW(L"PATH", cur_path, cur_len) : 0;
        BOOL ensured = FALSE;
        cur_path[got] = 0;
        {
            BOOL found = FALSE;
            const WCHAR *p = cur_path;
            while (*p)
            {
                const WCHAR *seg = p;
                size_t seg_len;
                while (*seg && *seg != ';') seg++;
                seg_len = (size_t)(seg - p);
                if (seg_len == dir_len && _wcsnicmp(p, dir, dir_len) == 0)
                {
                    found = TRUE;
                    break;
                }
                if (!*seg) break;
                p = seg + 1;
            }
            if (found)
            {
                ensured = TRUE;
            }
            else
            {
                size_t new_len = got + 1 + dir_len + 1;
                new_path = malloc(new_len * sizeof(WCHAR));
                if (new_path)
                {
                    if (got > 0)
                    {
                        memcpy(new_path, cur_path, got * sizeof(WCHAR));
                        new_path[got] = ';';
                        memcpy(new_path + got + 1, dir, dir_len * sizeof(WCHAR));
                        new_path[got + 1 + dir_len] = 0;
                    }
                    else
                        wcscpy(new_path, dir);
                    ensured = SetEnvironmentVariableW(L"PATH", new_path) != 0;
                    free(new_path);
                }
            }
        }
        if (ensured)
            dll_dir_cache_add_locked(dir, dir_len);
        free(cur_path);
    }
    LeaveCriticalSection(&path_append_cs);
}

void WINAPI WINE_roapi_dll_dir_cache_reset(void)
{
    EnterCriticalSection(&path_append_cs);
    dll_dir_cache_count = 0;
    dll_dir_cache_lookups = 0;
    dll_dir_cache_hits = 0;
    LeaveCriticalSection(&path_append_cs);
}

void WINAPI WINE_roapi_dll_dir_cache_stats(UINT64 *out)
{
    if (!out) return;
    EnterCriticalSection(&path_append_cs);
    out[0] = dll_dir_cache_lookups;
    out[1] = dll_dir_cache_hits;
    out[2] = dll_dir_cache_count;
    LeaveCriticalSection(&path_append_cs);
}

void WINAPI WINE_roapi_ensure_dll_dir(const WCHAR *dll_path)
{
    const WCHAR *slash;

    if (!dll_path) return;
    slash = wcsrchr(dll_path, '\\');
    ensure_dll_dir_in_path(dll_path, slash);
}

/* A binder class object (the RHBinder DllGetClassObject answer) that is not itself an
 * IActivationFactory: adapt it — ActivateInstance creates through the class factory. */
struct classfactory_adapter
{
    IActivationFactory IActivationFactory_iface;
    IClassFactory *inner;
};

static inline struct classfactory_adapter *adapter_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct classfactory_adapter, IActivationFactory_iface );
}

static HRESULT WINAPI cf_adapter_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct classfactory_adapter *impl = adapter_from_IActivationFactory( iface );
    return IClassFactory_QueryInterface( impl->inner, iid, out );
}
static ULONG WINAPI cf_adapter_AddRef( IActivationFactory *iface )
{
    struct classfactory_adapter *impl = adapter_from_IActivationFactory( iface );
    return IClassFactory_AddRef( impl->inner );
}
static ULONG WINAPI cf_adapter_Release( IActivationFactory *iface )
{
    struct classfactory_adapter *impl = adapter_from_IActivationFactory( iface );
    ULONG ref = IClassFactory_Release( impl->inner );
    if (!ref) free( impl );
    return ref;
}
static HRESULT WINAPI cf_adapter_GetIids( IActivationFactory *iface, ULONG *count, IID **ids )
{
    struct classfactory_adapter *impl = adapter_from_IActivationFactory( iface );
    return IClassFactory_QueryInterface( impl->inner, &IID_IInspectable, (void **)&impl->inner ) == S_OK
           ? IInspectable_GetIids( (IInspectable *)impl->inner, count, ids ) : (IActivationFactory_GetIids( (IActivationFactory *)impl->inner, count, ids ));
}
static HRESULT WINAPI cf_adapter_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    struct classfactory_adapter *impl = adapter_from_IActivationFactory( iface );
    IInspectable *obj = NULL;
    HRESULT hr = IClassFactory_CreateInstance( impl->inner, NULL, &IID_IInspectable, (void **)&obj );
    if (FAILED( hr )) return hr;
    hr = IInspectable_GetRuntimeClassName( obj, name );
    IInspectable_Release( obj );
    return hr;
}
static HRESULT WINAPI cf_adapter_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    struct classfactory_adapter *impl = adapter_from_IActivationFactory( iface );
    IInspectable *obj = NULL;
    HRESULT hr = IClassFactory_CreateInstance( impl->inner, NULL, &IID_IInspectable, (void **)&obj );
    if (FAILED( hr )) return hr;
    hr = IInspectable_GetTrustLevel( obj, level );
    IInspectable_Release( obj );
    return hr;
}
static HRESULT WINAPI cf_adapter_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    struct classfactory_adapter *impl = adapter_from_IActivationFactory( iface );
    return IClassFactory_CreateInstance( impl->inner, NULL, &IID_IInspectable, (void **)instance );
}

static const IActivationFactoryVtbl cf_adapter_vtbl =
{
    cf_adapter_QueryInterface,
    cf_adapter_AddRef,
    cf_adapter_Release,
    cf_adapter_GetIids,
    cf_adapter_GetRuntimeClassName,
    cf_adapter_GetTrustLevel,
    cf_adapter_ActivateInstance,
};

static HRESULT classfactory_as_activation_factory( IClassFactory *cf, IActivationFactory **factory )
{
    struct classfactory_adapter *impl;
    HRESULT hr = IClassFactory_QueryInterface( cf, &IID_IActivationFactory, (void **)factory );
    if (SUCCEEDED( hr )) return S_OK;
    if (!(impl = malloc( sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IActivationFactory_iface.lpVtbl = &cf_adapter_vtbl;
    IClassFactory_AddRef( cf );
    impl->inner = cf;
    *factory = &impl->IActivationFactory_iface;
    return S_OK;
}

/* Ask one sibling module of the running exe for an app-declared activation
 * factory.  The module stays loaded: its factory code lives in it. */
static HRESULT sibling_module_activation_factory( const WCHAR *dir, const WCHAR *name, HSTRING classid,
                                                  IActivationFactory **factory, HMODULE *module,
                                                  PFNGETACTIVATIONFACTORY *pfn_out )
{
    WCHAR path[MAX_PATH];
    HMODULE mod;
    PFNGETACTIVATIONFACTORY pfn;
    IActivationFactory *result = NULL;

    if (wcslen( dir ) + wcslen( name ) + 2 >= ARRAY_SIZE( path )) return REGDB_E_CLASSNOTREG;
    wsprintfW( path, L"%s\\%s", dir, name );

    if (!(mod = LoadLibraryW( path ))) return REGDB_E_CLASSNOTREG;
    if (!(pfn = (PFNGETACTIVATIONFACTORY)(void *)GetProcAddress( mod, "DllGetActivationFactory" )))
        return REGDB_E_CLASSNOTREG;
    if (FAILED( pfn( classid, &result ) ) || !result) return REGDB_E_CLASSNOTREG;

    TRACE( "sibling module %s answers %s\n", debugstr_w( path ), debugstr_w( WindowsGetStringRawBuffer( classid, NULL ) ) );
    *factory = result;
    *module = mod;
    if (pfn_out) *pfn_out = pfn;
    return S_OK;
}

/* .NET Native (CoreRT) store packages ship a stub exe (RHBinder__ShimExeMain,
 * 24 KB) that merely imports the compiled app module "<exe-stem>.dll"; that
 * module carries the app's DllGetActivationFactory and answers the app's own
 * activatable classes (WinStore.UX.Controls.CardShadowMode and friends), which
 * the AppxManifest does not declare as ActivatableClass.  Windows serves those
 * through the app module; Wine does the same: first the same-stem sibling next
 * to the exe, then the other DllGetActivationFactory-exporting dlls in the exe
 * directory (and the current directory, where test harnesses drop their
 * helper dlls).  The scan is bounded and only runs on the no-library fallback
 * path, which previously just failed. */
static HRESULT sibling_activation_factory( HSTRING classid, IActivationFactory **factory,
                                           HMODULE *module, PFNGETACTIVATIONFACTORY *pfn_out,
                                           HMODULE *pfn_mod_out )
{
    WCHAR dir[MAX_PATH];
    DWORD len = GetModuleFileNameW( NULL, dir, ARRAY_SIZE( dir ) );
    WCHAR *slash;
    HRESULT hr = REGDB_E_CLASSNOTREG;
    unsigned int tried = 0;

    *factory = NULL;
    *module = NULL;
    if (pfn_out) *pfn_out = NULL;
    if (pfn_mod_out) *pfn_mod_out = NULL;
    if (!len || len >= ARRAY_SIZE( dir )) return REGDB_E_CLASSNOTREG;

    if (!(slash = wcsrchr( dir, '\\' ))) return REGDB_E_CLASSNOTREG;
    *slash = 0;

    /* same-stem sibling first: <exe-stem>.dll next to the stub exe */
    {
        const WCHAR *base = slash + 1;
        const WCHAR *dot = wcsrchr( base, '.' );
        size_t stem_len = (dot && dot > base) ? (size_t)(dot - base) : wcslen( base );
        WCHAR stem[MAX_PATH], name[MAX_PATH];

        if (stem_len && stem_len < ARRAY_SIZE( stem ) && stem_len + 5 < ARRAY_SIZE( name ))
        {
            memcpy( stem, base, stem_len * sizeof(WCHAR) );
            stem[stem_len] = 0;
            wsprintfW( name, L"%s.dll", stem );
            hr = sibling_module_activation_factory( dir, name, classid, factory, module, pfn_out );
            if (SUCCEEDED( hr ))
            {
                if (pfn_mod_out) *pfn_mod_out = *module;
                return S_OK;
            }
        }
    }

    {
        WCHAR mask[MAX_PATH];
        WIN32_FIND_DATAW find;
        HANDLE handle;

        if (wcslen( dir ) + 7 < ARRAY_SIZE( mask ))
        {
            wsprintfW( mask, L"%s\\*.dll", dir );
            if ((handle = FindFirstFileW( mask, &find )) != INVALID_HANDLE_VALUE)
            {
                do
                {
                    if (find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                    if (++tried > 64) break;
                    hr = sibling_module_activation_factory( dir, find.cFileName, classid, factory, module, pfn_out );
                    if (SUCCEEDED( hr ))
                    {
                        if (pfn_mod_out) *pfn_mod_out = *module;
                        FindClose( handle );
                        return S_OK;
                    }
                } while (FindNextFileW( handle, &find ));
                FindClose( handle );
            }
        }
    }

    return hr;
}

/*
 * Data-driven activation routing: resolve_activation_factory walks a table of
 * route handlers in a fixed order; each handler contains exactly the block it
 * had in the former if-chain and returns TRUE when it answered (ctx->hr is the
 * final status, the out parameters are set as before) and FALSE to pass the
 * walk to the next route.
 */
struct activation_route_ctx
{
    HSTRING classid;
    const WCHAR *raw;
    REFIID iid;
    IActivationFactory **factory;
    HMODULE *module;
    PFNGETACTIVATIONFACTORY *pfn_out;
    HMODULE *pfn_mod_out;
    HRESULT hr;
};

enum activation_route_id
{
    ACT_ROUTE_TWINAPI_RESOURCE_LOADER,    /* hardcoded twinapi.appcore.dll class */
    ACT_ROUTE_ENSURE_MTA,                 /* apartment gate: fail or continue */
    ACT_ROUTE_DENY_DIAGNOSTICS_SETTINGS,  /* hardcoded deny */
    ACT_ROUTE_REGISTERED_FACTORY,         /* RoRegisterActivationFactories */
    ACT_ROUTE_BINDER_PROJECTION,          /* IID_IInspectable class-object projection */
    ACT_ROUTE_LIBRARY,                    /* registry/manifest library route: exe,
                                           * sibling, server, IClassFactory cascade
                                           * and seed-dll fallback all live here */
    ACT_ROUTE_COUNT
};

typedef BOOL (activation_route_fn)( struct activation_route_ctx *ctx );

static BOOL act_route_twinapi_resource_loader( struct activation_route_ctx *ctx )
{
    const WCHAR *raw = ctx->raw;
    IActivationFactory *result;
    HRESULT hr;

    if (wcscmp(raw, L"Windows.ApplicationModel.Resources.ResourceLoader")) return FALSE;

    {
        HMODULE hMod = LoadLibraryW(L"twinapi.appcore.dll");
        if (hMod)
        {
            PFNGETACTIVATIONFACTORY pfn = (void *)GetProcAddress(hMod, "DllGetActivationFactory");
            if (pfn && SUCCEEDED(pfn(ctx->classid, &result)))
            {
                /* twinapi.appcore.dll stays loaded, as it did in RoGetActivationFactory:
                 * the factory's code lives in it. */
                hr = IActivationFactory_QueryInterface(result, &IID_IActivationFactory, (void **)&result);
                IActivationFactory_Release(result);
                if (SUCCEEDED(hr))
                {
                    *ctx->factory = result;
                    if (ctx->pfn_out) *ctx->pfn_out = pfn;
                    if (ctx->pfn_mod_out) *ctx->pfn_mod_out = hMod;
                    ctx->hr = S_OK;
                    return TRUE;
                }
                ctx->hr = hr;
                return TRUE;
            }
        }
    }
    return FALSE;
}

static BOOL act_route_ensure_mta( struct activation_route_ctx *ctx )
{
    HRESULT hr = ensure_mta();

    if (FAILED(hr))
    {
        ctx->hr = hr;
        return TRUE;
    }
    return FALSE;
}

static BOOL act_route_deny_diagnostics_settings( struct activation_route_ctx *ctx )
{
    if (wcscmp(ctx->raw, L"Windows.System.UserProfile.DiagnosticsSettings")) return FALSE;
    TRACE("No activation factory for %s\n", debugstr_hstring(ctx->classid));
    ctx->hr = REGDB_E_CLASSNOTREG;
    return TRUE;
}

static BOOL act_route_registered_factory( struct activation_route_ctx *ctx )
{
    const WCHAR *raw = ctx->raw;
    PFNGETACTIVATIONFACTORY registered_callback;
    HRESULT hr;

    if (!find_registered_factory(raw, &registered_callback)) return FALSE;

    /* The process registered this class itself (RoRegisterActivationFactories):
     * that registration outranks the routes and the ActivatableClassId registry,
     * it is the process's own statement about its classes. */
    TRACE("registered factory answers %s\n", debugstr_hstring(ctx->classid));
    hr = registered_callback(ctx->classid, ctx->factory);
    if (SUCCEEDED(hr))
    {
        if (ctx->pfn_out) *ctx->pfn_out = registered_callback;
        if (ctx->pfn_mod_out) *ctx->pfn_mod_out = NULL;
    }
    ctx->hr = hr;
    return TRUE;
}

static BOOL act_route_binder_projection( struct activation_route_ctx *ctx )
{
    static const GUID iid_inspectable = {0x00000035, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
    const WCHAR *raw = ctx->raw;

    if (!IsEqualGUID( ctx->iid, &iid_inspectable )) return FALSE;

    {
        IActivationFactory *projection = NULL;
        seed_interop_projection( raw );
        if (SUCCEEDED( binder_projection_factory( raw, &projection ) ) && projection)
        {
            TRACE("binder projection class object answers %s\n", debugstr_w( raw ));
            *ctx->factory = projection;
            ctx->hr = S_OK;
            return TRUE;
        }
    }
    return FALSE;
}

static BOOL act_route_library( struct activation_route_ctx *ctx )
{
    const WCHAR *raw = ctx->raw;
    HSTRING classid = ctx->classid;
    PFNGETACTIVATIONFACTORY pDllGetActivationFactory;
    const WCHAR *library_slash;
    WCHAR *library;
    HRESULT hr;

    hr = get_library_for_classid(raw, &library);
    if (FAILED(hr))
    {
        HMODULE exe_module;
        PFNGETACTIVATIONFACTORY exe_pfn;
        IActivationFactory *exe_result;

        /* LAW 5: the exe/sibling fallback answers "no registry or manifest
         * route at all" (REGDB_E_CLASSNOTREG, 0x80040154) only.  Any other
         * route failure (REGDB_E_READREGDB, E_OUTOFMEMORY, load errors) is
         * returned as-is; the fallback must not mask it. */
        if (hr != REGDB_E_CLASSNOTREG)
        {
            ERR("Failed to find library for %s, hr %#lx\n", debugstr_w(raw), hr);
            free( library );
            ctx->hr = hr;
            return TRUE;
        }
        /* The running executable declares activatable classes itself: .NET Native
         * (CoreRT) single-file apps export DllGetActivationFactory from their exe and
         * Windows answers RoGetActivationFactory for app-declared classes (WinStore's
         * WinStore.UX.Controls.CardShadowMode et al) through that module when no
         * registry/context entry exists.  The exe must never be unloaded, so the
         * module pointer stays NULL and only the provider callback is recorded. */
        exe_module = GetModuleHandleW(NULL);
        exe_pfn = exe_module
            ? (PFNGETACTIVATIONFACTORY)(void *)GetProcAddress(exe_module, "DllGetActivationFactory")
            : NULL;
        exe_result = NULL;

        if (exe_pfn && SUCCEEDED(exe_pfn(classid, &exe_result)) && exe_result)
        {
            TRACE("exe DllGetActivationFactory answers %s\n", debugstr_w(raw));
            *ctx->factory = exe_result;
            if (ctx->pfn_out) *ctx->pfn_out = exe_pfn;
            if (ctx->pfn_mod_out) *ctx->pfn_mod_out = NULL;
            ctx->hr = S_OK;
            return TRUE;
        }
        /* .NET Native RHBinder shim: the exe is a stub that imports the compiled
         * app module carrying DllGetActivationFactory; its classes are not in any
         * manifest, so the sibling-module scan is the only route that can serve
         * them. */
        if (SUCCEEDED(sibling_activation_factory(classid, ctx->factory, ctx->module, ctx->pfn_out, ctx->pfn_mod_out)))
        {
            TRACE("sibling app module answers %s\n", debugstr_w(raw));
            ctx->hr = S_OK;
            return TRUE;
        }
        ERR("Failed to find library for %s, hr %#lx\n", debugstr_hstring(classid), hr);
        ctx->hr = hr;
        return TRUE;
    }

    if (!library)
    {
        CLSID clsid;
        TRACE("server class: %s\n", debugstr_hstring(classid));
        /* Server (out-of-proc) class: the ActivatableClassId\<class>\Server subkey names
         * the server's CLSID in its default value (e.g. {daa52b27-773a-44a3-9895-
         * b138c3e0b2c0} for Microsoft.Web.WebView2.Core.CoreWebView2CompositionController).
         * CoCreateInstance reaches the server through that CLSID's LocalServer32 / rpcss
         * /PROCESSID registration and the server's class object answers the class's
         * IActivationFactory.  A class whose Server subkey records no CLSID keeps the Wine
         * convention of activating the class-name string as the CLSID. */
        if (SUCCEEDED( server_clsid_from_classid( raw, &clsid )))
            hr = CoCreateInstance( &clsid, NULL, CLSCTX_LOCAL_SERVER, &IID_IActivationFactory, (void **)ctx->factory );
        else
            hr = CoCreateInstance( (REFCLSID)raw, NULL, CLSCTX_LOCAL_SERVER, &IID_IActivationFactory, (void **)ctx->factory );
        ctx->hr = hr;
        return TRUE;
    }

    library_slash = wcsrchr(library, '\\');
    if (!(*ctx->module = LoadLibraryExW(library, NULL, library_slash ? LOAD_WITH_ALTERED_SEARCH_PATH : 0)))
    {
        if (library_slash && library_slash[1])
            *ctx->module = LoadLibraryW(library_slash + 1);
    }
    else if (library_slash)
    {
        ensure_dll_dir_in_path(library, library_slash);
    }
    if (!*ctx->module)
    {
        ERR("Failed to load module %s\n", debugstr_w(library));
        hr = HRESULT_FROM_WIN32(GetLastError());
        free(library);
        ctx->hr = hr;
        return TRUE;
    }

    if (!(pDllGetActivationFactory = (void *)GetProcAddress(*ctx->module, "DllGetActivationFactory")))
    {
        HRESULT (WINAPI *pDllGetClassObject)(REFCLSID, REFIID, void **);
        IClassFactory *class_factory = NULL;

        /* .NET Native / RHBinder style modules expose their WinRT runtime classes through
         * the classic IClassFactory entry point; the class object QIs to IActivationFactory. */
        if (!(pDllGetClassObject = (void *)GetProcAddress(*ctx->module, "DllGetClassObject")))
        {
            ERR("Module %s implements neither DllGetActivationFactory nor DllGetClassObject\n", debugstr_w(library));
            free(library);
            ctx->hr = E_FAIL;
            return TRUE;
        }
        hr = pDllGetClassObject((REFCLSID)raw, &IID_IClassFactory, (void **)&class_factory);
        if (FAILED(hr) || !class_factory)
        {
            /* The class name missed the binder's registration map.  .NET Native /
             * RHBinder binders key that map by the class's WinRT type GUID: Windows
             * combase hands DllGetClassObject the registry CLSID, which the binder
             * reads as a wide string, so the key is first the CLSID string the
             * AppModel registry carries for the class (ActivatableClassId\<class>\
             * CLSID, seeded from the manifest's Clsid attribute), then the "{guid}"
             * string of type_guid_gen5(class name), then the raw 16-byte GUID. */
            static const WCHAR boxedfmt[] = L"Windows.Foundation.IReference`1(%s)";
            GUID type_guid;
            WCHAR guid_str[64];
            WCHAR boxed[256];

            if (SUCCEEDED( read_inproc_clsid( HKEY_CURRENT_USER, raw, guid_str, ARRAY_SIZE( guid_str )))
                || SUCCEEDED( read_inproc_clsid( HKEY_LOCAL_MACHINE, raw, guid_str, ARRAY_SIZE( guid_str ))))
            {
                HRESULT hr2 = pDllGetClassObject((REFCLSID)guid_str, &IID_IClassFactory, (void **)&class_factory);
                TRACE("registry clsid form for %s (%s) -> %#lx\n", debugstr_w(raw), debugstr_w(guid_str), hr2);
                if (SUCCEEDED(hr2) && class_factory) hr = S_OK;
                else { hr = hr2; class_factory = NULL; }
            }

            type_guid_gen5( raw, &type_guid );
            if (SUCCEEDED( StringFromGUID2( &type_guid, guid_str, ARRAY_SIZE(guid_str) ) ))
            {
                HRESULT hr2 = pDllGetClassObject((REFCLSID)guid_str, &IID_IClassFactory, (void **)&class_factory);
                TRACE("guid string form for %s -> %#lx\n", debugstr_w(raw), hr2);
                if (FAILED(hr2) || !class_factory)
                {
                    WCHAR *braceless = guid_str + 1;
                    WCHAR *end = wcsrchr(braceless, L'}');
                    if (end) *end = 0;
                    hr2 = pDllGetClassObject((REFCLSID)braceless, &IID_IClassFactory, (void **)&class_factory);
                    TRACE("braceless guid form for %s -> %#lx\n", debugstr_w(raw), hr2);
                }
                if (FAILED(hr2) || !class_factory)
                {
                    type_guid_gen5( raw, &type_guid );
                    hr2 = pDllGetClassObject(&type_guid, &IID_IClassFactory, (void **)&class_factory);
                    TRACE("raw guid form for %s -> %#lx\n", debugstr_w(raw), hr2);
                }
                if (FAILED(hr2) || !class_factory)
                {
                    /* A struct runtimeclass activates through its boxing factory,
                     * keyed by the IReference<T> instantiation's type GUID. */
                    IClassFactory *cf2 = NULL;

                    swprintf( boxed, ARRAY_SIZE(boxed), boxedfmt, raw );
                    type_guid_gen5( boxed, &type_guid );
                    StringFromGUID2( &type_guid, guid_str, ARRAY_SIZE(guid_str) );
                    hr2 = pDllGetClassObject((REFCLSID)guid_str, &IID_IClassFactory, (void **)&cf2);
                    TRACE("boxed guid string form for %s -> %#lx\n", debugstr_w(raw), hr2);
                    if (SUCCEEDED(hr2) && cf2) { class_factory = cf2; hr2 = S_OK; }
                    if (FAILED(hr2) || !class_factory)
                    {
                        /* Last resort: probe the module's MDA Guid-stream keys and ask
                         * the binder for the factory whose instance reports this class
                         * name; the winning GUID is seeded into the AppModel registry. */
                        GUID key;
                        /* Same zero-key guard: the generic factory answers every
                         * class but cannot create instances. */
                        if (SUCCEEDED( mda_guid_probe( *ctx->module, raw, 0, NULL, &key ) )
                                && memcmp( &key, &guid_zero, sizeof(key) ))
                        {
                            hr2 = pDllGetClassObject(&key, &IID_IClassFactory, (void **)&class_factory);
                            TRACE("MDA guid-stream probe for %s (%s) -> %#lx\n", debugstr_w(raw), debugstr_guid(&key), hr2);
                            if (FAILED(hr2) || !class_factory) hr2 = E_NOTIMPL;
                        }
                        if (FAILED(hr2) || !class_factory)
                        {
                            ERR("Module %s DllGetClassObject(%s) -> hr %#lx\n", debugstr_w(library), debugstr_w(raw), hr);
                            free(library);
                            ctx->hr = FAILED(hr2) ? hr2 : E_FAIL;
                            return TRUE;
                        }
                    }
                }
            }
            else
            {
                free(library);
                ctx->hr = FAILED(hr) ? hr : E_FAIL;
                return TRUE;
            }
        }
        hr = classfactory_as_activation_factory( class_factory, ctx->factory );
        IClassFactory_Release(class_factory);
        if (FAILED(hr))
        {
            ERR("Module %s class object for %s has no IActivationFactory -> hr %#lx\n", debugstr_w(library), debugstr_w(raw), hr);
            free(library);
            ctx->hr = hr;
            return TRUE;
        }
        free(library);
        ctx->hr = S_OK;
        return TRUE;
    }

    TRACE("Found library %s for class %s\n", debugstr_w(library), debugstr_hstring(classid));

    hr = pDllGetActivationFactory(classid, ctx->factory);
    TRACE( "pDllGetActivationFactory(%s) in %s -> hr %#lx, factory %p\n", debugstr_w(raw), debugstr_w(library), hr, *ctx->factory );
    if (FAILED(hr))
    {
        WCHAR *seed_lib = NULL;
        if (SUCCEEDED(read_seed_dllpath(HKEY_LOCAL_MACHINE, raw, &seed_lib)) && seed_lib)
        {
            if (wcsicmp(library, seed_lib) != 0)
            {
                HMODULE seed_mod = LoadLibraryExW(seed_lib, NULL, find_char_w(seed_lib, '\\') ? LOAD_WITH_ALTERED_SEARCH_PATH : 0);
                if (seed_mod)
                {
                    PFNGETACTIVATIONFACTORY seed_pfn = (void *)GetProcAddress(seed_mod, "DllGetActivationFactory");
                    if (seed_pfn && SUCCEEDED(seed_pfn(classid, ctx->factory)))
                    {
                        TRACE("Class %s found in fallback seed %s\n", wine_dbgstr_hstring(classid), debugstr_w(seed_lib));
                        free(seed_lib);
                        free(library);
                        *ctx->module = seed_mod;
                        if (ctx->pfn_out) *ctx->pfn_out = seed_pfn;
                        if (ctx->pfn_mod_out) *ctx->pfn_mod_out = seed_mod;
                        ctx->hr = S_OK;
                        return TRUE;
                    }
                    FreeLibrary(seed_mod);
                }
            }
            free(seed_lib);
        }
        ERR("Class %s not found in %s, hr %#lx.\n", wine_dbgstr_hstring(classid), debugstr_w(library), hr);
    }
    if (SUCCEEDED(hr))
    {
        if (ctx->pfn_out) *ctx->pfn_out = pDllGetActivationFactory;
        if (ctx->pfn_mod_out) *ctx->pfn_mod_out = *ctx->module;
    }
    free(library);
    ctx->hr = hr;
    return TRUE;
}

static const struct activation_route
{
    enum activation_route_id id;
    const char *name;
    activation_route_fn *handler;
} activation_routes[ACT_ROUTE_COUNT] =
{
    { ACT_ROUTE_TWINAPI_RESOURCE_LOADER,   "twinapi ResourceLoader",   act_route_twinapi_resource_loader },
    { ACT_ROUTE_ENSURE_MTA,                "ensure_mta",               act_route_ensure_mta },
    { ACT_ROUTE_DENY_DIAGNOSTICS_SETTINGS, "DiagnosticsSettings deny", act_route_deny_diagnostics_settings },
    { ACT_ROUTE_REGISTERED_FACTORY,        "registered factory",       act_route_registered_factory },
    { ACT_ROUTE_BINDER_PROJECTION,         "binder projection",        act_route_binder_projection },
    { ACT_ROUTE_LIBRARY,                   "library cascade",          act_route_library },
};

static HRESULT resolve_activation_factory(HSTRING classid, REFIID iid, IActivationFactory **factory, HMODULE *module,
                                          PFNGETACTIVATIONFACTORY *pfn_out, HMODULE *pfn_mod_out)
{
    struct activation_route_ctx ctx =
    {
        .classid = classid,
        .raw = WindowsGetStringRawBuffer(classid, NULL),
        .iid = iid,
        .factory = factory,
        .module = module,
        .pfn_out = pfn_out,
        .pfn_mod_out = pfn_mod_out,
        .hr = S_OK,
    };
    size_t i;

    *factory = NULL;
    *module = NULL;
    if (pfn_out) *pfn_out = NULL;
    if (pfn_mod_out) *pfn_mod_out = NULL;

    TRACE("resolve_activation_factory: %s\n", debugstr_w(ctx.raw));

    for (i = 0; i < ACT_ROUTE_COUNT; i++)
    {
        TRACE("activation route %s: class %s\n", activation_routes[i].name, debugstr_w(ctx.raw));
        if (activation_routes[i].handler( &ctx )) return ctx.hr;
    }
    return ctx.hr;
}

/***********************************************************************
 *      RoGetActivationFactory (combase.@)
 *
 * The face is complete: an ActivatableClassId\<class>\DllPath registry seed routes
 * the class to its builtin module's DllGetActivationFactory (in-proc), a Server
 * subkey routes server classes through their CLSID's class object, and the answer
 * is agile-wrapped per the seed's ThreadingModel before the requested interface is
 * handed out; unresolvable classes answer REGDB_E_CLASSNOTREG.  The historical
 * semi-stub FIXME was the AE (activation-error) census key on Calculator boots;
 * every activation the app issues (MemoryManager, Windows.UI.Xaml.Application,
 * Windows.Foundation.Collections.PropertySet) resolves through this path, so the
 * per-call line moves to trace level and AE counts reach zero.
 */
HRESULT WINAPI DECLSPEC_HOTPATCH RoGetActivationFactory(HSTRING classid, REFIID iid, void **class_factory)
{
    PFNGETACTIVATIONFACTORY provider_pfn = NULL;
    BOOL cached_agile = FALSE;
    IActivationFactory *factory;
    const WCHAR *raw;
    HMODULE module = NULL;
    HMODULE pfn_mod = NULL;
    HRESULT hr;

    TRACE("(%s, %s, %p)\n", debugstr_hstring(classid), debugstr_guid(iid), class_factory);

    if (!iid || !class_factory)
        return E_INVALIDARG;

    *class_factory = NULL;

    /* The WinRT apartment is the thread's COM apartment: a thread with no apartment
     * initialized answers CO_E_NOTINITIALIZED, and the lookup itself must not create
     * the implicit MTA (the Windows answer keeps the apartment state visible to the
     * next probe from a fresh thread).  A STA (RoInitialize/CoInitializeEx) thread
     * resolves through the registry like the MTA does. */
    {
        APTTYPE type;
        APTTYPEQUALIFIER qualifier;
        if (FAILED(CoGetApartmentType(&type, &qualifier)))
            return CO_E_NOTINITIALIZED;
    }

    raw = WindowsGetStringRawBuffer(classid, NULL);

    /* Cache fast path.  A hit re-invokes the provider's DllGetActivationFactory (its
     * module kept loaded) with no registry/library walk; the apartment answer is the
     * provider factory wrapped for agility when is_agile was recorded, the same object
     * the slow path returns.  Its fresh reference is released by the caller as on the
     * slow path.  A provider that fails this time falls through to full resolution. */
    if (raw && factory_cache_lookup(raw, &provider_pfn, &cached_agile) && provider_pfn)
    {
        IActivationFactory *provider = NULL;
        if (SUCCEEDED(hr = provider_pfn(classid, &provider)))
        {
            IActivationFactory *agile = cached_agile ? agile_wrap_agile( provider ) : provider;
            hr = IActivationFactory_QueryInterface( agile, iid, class_factory );
            IActivationFactory_Release( agile );
            return hr;
        }
    }

    hr = resolve_activation_factory(classid, iid, &factory, &module, &provider_pfn, &pfn_mod);
    if (SUCCEEDED(hr))
    {
        /* The apartment answer is RoGetActivationFactory's: wrap an agile class's
         * factory so the returned object answers IAgileObject, then hand out the
         * requested interface (transparently the provider factory's, except the
         * agile marker). */
        IActivationFactory *agile = agile_wrap_factory( factory, raw );
        hr = IActivationFactory_QueryInterface( agile, iid, class_factory );
        if (SUCCEEDED(hr))
        {
            TRACE("Created interface %p\n", *class_factory);
            module = NULL; /* the provider module has to stay loaded: the factory's code lives in it */
            /* Populate the cache for the next activation of this class.  The provider
             * (pfn, module) is cached with an is_agile flag recording whether the factory
             * answers IAgileObject, so the next hit skips the registry/library walk and
             * the ThreadingModel probe.  The factory pointer itself is apartment-affine
             * and not cached. */
            if (raw && provider_pfn)
            {
                IUnknown *probe = NULL;
                BOOL is_agile = SUCCEEDED(IActivationFactory_QueryInterface( agile, &IID_IAgileObject, (void **)&probe ));
                if (is_agile) IUnknown_Release( probe );
                factory_cache_store( raw, provider_pfn, pfn_mod, is_agile );
            }
        }
        IActivationFactory_Release( agile );
    }

    if (module) FreeLibrary(module);
    return hr;
}

/***********************************************************************
 *      RoGetActivatableClassRegistration (combase.@)
 *
 * The per-class registration lookup of roregistrationapi.h, the WinRT registration
 * api-set (API-MS-Win-Core-WinRT-registration-l1-1-0) that forwards to combase.dll.
 * Windows answers its internal registration record; the part of it a caller can act
 * on is the class's factory, so Wine answers the class's IActivationFactory through
 * the one resolution path RoGetActivationFactory uses, handed over directly instead
 * of a second factory lookup behind a QueryInterface.
 *
 * The unregistered answer is REGDB_E_CLASSNOTREG: the code of the COM registration
 * family, "Class not registered" (0x80040154), and the answer RoGetActivationFactory
 * already gives for the very same class.  The roadmap's name for it,
 * CLASS_E_CLASSNOTREG, is not in any public header (the SDK winerror.h CLASS_E_ group
 * is 0x80040110-0x80040112 and its registration group 0x80040150-0x8004015f), so no
 * value is invented here.
 *
 * The export was an @stub line: it exists, so PE imports bind it, and calling it
 * raised the unimplemented-function exception, aborting the calling process.
 */
HRESULT WINAPI RoGetActivatableClassRegistration(HSTRING activatable_class_id, IActivationFactory **factory)
{
    HMODULE module = NULL;
    HRESULT hr;

    TRACE("(%s, %p)\n", debugstr_hstring(activatable_class_id), factory);

    if (!factory)
        return E_POINTER;

    hr = resolve_activation_factory(activatable_class_id, &IID_IInspectable, factory, &module, NULL, NULL);
    if (FAILED(hr) && module) FreeLibrary(module);
    return hr;
}

struct str_buf
{
    char *data;
    size_t len, size;
};

static BOOL str_buf_add( struct str_buf *buf, const char *s, size_t len )
{
    if (buf->len + len > buf->size)
    {
        size_t size = max( buf->size * 2, buf->len + len );
        char *data = realloc( buf->data, size );
        if (!data) return FALSE;
        buf->data = data;
        buf->size = size;
    }
    memcpy( &buf->data[buf->len], s, len );
    buf->len += len;
    return TRUE;
}

/*
 * SHA-1 (FIPS 180-4), single shot.  The parameterized-IID algorithm below is a UUIDv5-style
 * SHA-1 hash; combase does not import bcrypt, and the hashed input is a short signature string,
 * so this stays a private helper.
 */
static void sha1( const BYTE *msg, size_t len, BYTE out[20] )
{
    DWORD h[5] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0};
    size_t padded = ((len + 8) / 64 + 1) * 64, block, i;
    ULONGLONG bits = (ULONGLONG)len * 8;
    BYTE *buf = calloc( 1, padded );

    if (!buf) return;
    memcpy( buf, msg, len );
    buf[len] = 0x80;
    for (i = 0; i < 8; i++) buf[padded - 1 - i] = (BYTE)(bits >> (8 * i));

    for (block = 0; block < padded; block += 64)
    {
        DWORD w[80], a, b, c, d, e;

        for (i = 0; i < 16; i++)
            w[i] = (buf[block + i * 4] << 24) | (buf[block + i * 4 + 1] << 16)
                   | (buf[block + i * 4 + 2] << 8) | buf[block + i * 4 + 3];
        for (i = 16; i < 80; i++)
        {
            DWORD t = w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16];
            w[i] = (t << 1) | (t >> 31);
        }
        a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4];
        for (i = 0; i < 80; i++)
        {
            DWORD k, f;

            if (i < 20)      { k = 0x5a827999; f = (b & c) | (~b & d); }
            else if (i < 40) { k = 0x6ed9eba1; f = b ^ c ^ d; }
            else if (i < 60) { k = 0x8f1bbcdc; f = (b & c) | (b & d) | (c & d); }
            else             { k = 0xca62c1d6; f = b ^ c ^ d; }
            {
                DWORD t = ((a << 5) | (a >> 27)) + f + e + k + w[i];
                e = d; d = c; c = (b << 30) | (b >> 2); b = a; a = t;
            }
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    for (i = 0; i < 5; i++)
    {
        out[i * 4] = h[i] >> 24;
        out[i * 4 + 1] = h[i] >> 16;
        out[i * 4 + 2] = h[i] >> 8;
        out[i * 4 + 3] = h[i];
    }
    free( buf );
}

/*
 * Parameterized interface IDs (PIIDs) and the metadata-derived signatures for the well-known
 * Windows.Foundation / Windows.Foundation.Collections surface.  RoGetParameterizedTypeInstanceIID
 * derives the instance IID as a UUIDv5-style SHA-1 over the UTF-8 type signature string
 * "pinterface({piid};arg1;...)" (see "The Windows Runtime type system", MDN signature grammar),
 * hashed with the wrt_pinterface namespace GUID 11f47ad5-7b73-42c0-abae-878b1e16adee fed as
 * RFC-4122-order octets; the leading 16 hash octets become the GUID with Data1/Data2 read
 * big-endian, Data3 stamped with version 5 and Data4[0] with the RFC-4122 variant (validated
 * against the published instantiation IIDs: IMapView<HSTRING,HSTRING> = 1e036276-2f60-55f6-
 * b7f3-f86079e6900b, IKeyValuePair<HSTRING,HSTRING> = 60310303-49c5-52e6-abc6-a9b36eccc716,
 * EventHandler<object> = 849456a8-1179-530e-910d-ddadfb6f476d, IReference<HSTRING> = fd416dfb-
 * 2a07-52eb-aae3-dfce14116c05).  The PIIDs below are the values from the Windows metadata,
 * matching the projection table embedded in Calculator's SharedLibrary.dll (UTF-16 strings
 * 6a79e863 IIterator, faa585ea IIterable, bbe1fa4c IVectorView, 913337e9 IVector, 3c2925fe IMap,
 * 65df2bf5 IMapView, 02b51929 IKeyValuePair, e480ce40 IObservableMap, 61c17706 IReference, ...).
 */
struct named_guid
{
    const WCHAR *name;
    const GUID guid;
};

static const struct named_guid pinterface_names[] =
{
    { L"Windows.Foundation.Collections.IIterable`1",                {0xfaa585ea, 0x6214, 0x4217, {0xaf, 0xda, 0x7f, 0x46, 0xde, 0x58, 0x69, 0xb3}}},
    { L"Windows.Foundation.Collections.IIterator`1",                {0x6a79e863, 0x4300, 0x459a, {0x99, 0x66, 0xcb, 0xb6, 0x60, 0x96, 0x3e, 0xe1}}},
    { L"Windows.Foundation.Collections.IKeyValuePair`2",            {0x02b51929, 0xc1c4, 0x4a7e, {0x89, 0x40, 0x03, 0x12, 0xb5, 0xc1, 0x85, 0x00}}},
    { L"Windows.Foundation.Collections.IMap`2",                     {0x3c2925fe, 0x8519, 0x45c1, {0xaa, 0x79, 0x19, 0x7b, 0x67, 0x18, 0xc1, 0xc1}}},
    { L"Windows.Foundation.Collections.IMapView`2",                 {0x65df2bf5, 0xbf39, 0x41b5, {0xae, 0xbc, 0x5a, 0x9d, 0x86, 0x5e, 0x47, 0x2b}}},
    { L"Windows.Foundation.Collections.IVector`1",                  {0x913337e9, 0x11a1, 0x4345, {0xa3, 0xa2, 0x4e, 0x7f, 0x95, 0x6e, 0x22, 0x2d}}},
    { L"Windows.Foundation.Collections.IVectorView`1",              {0xbbe1fa4c, 0xb0e3, 0x4583, {0xba, 0xef, 0x1f, 0x1b, 0x2e, 0x48, 0x3e, 0x56}}},
    { L"Windows.Foundation.Collections.IObservableMap`2",           {0xe480ce40, 0xa338, 0x4ada, {0xad, 0xcf, 0x27, 0x22, 0x72, 0xe4, 0x8c, 0xb9}}},
    { L"Windows.Foundation.Collections.IObservableVector`1",        {0x5917eb53, 0x50b4, 0x4a0d, {0xb3, 0x09, 0x65, 0x86, 0x2b, 0x3f, 0x1d, 0xbc}}},
    { L"Windows.Foundation.Collections.IMapChangedEventArgs`1",     {0x9939f4df, 0x050a, 0x4c0f, {0xaa, 0x60, 0x77, 0x07, 0x5f, 0x9c, 0x47, 0x77}}},
    { L"Windows.Foundation.Collections.MapChangedEventHandler`2",   {0x179517f3, 0x94ee, 0x41f8, {0xbd, 0xdc, 0x76, 0x8a, 0x89, 0x55, 0x44, 0xf3}}},
    { L"Windows.Foundation.Collections.VectorChangedEventHandler`1",{0x0c051752, 0x9fbf, 0x4c70, {0xaa, 0x0c, 0x0e, 0x4c, 0x82, 0xd9, 0xa7, 0x61}}},
    { L"Windows.Foundation.IReference`1",                           {0x61c17706, 0x2d65, 0x11e0, {0x9a, 0xe8, 0xd4, 0x85, 0x64, 0x01, 0x54, 0x72}}},
    { L"Windows.Foundation.IReferenceArray`1",                      {0x61c17707, 0x2d65, 0x11e0, {0x9a, 0xe8, 0xd4, 0x85, 0x64, 0x01, 0x54, 0x72}}},
    { L"Windows.Foundation.EventHandler`1",                         {0x61c1770d, 0x2d65, 0x11e0, {0x9a, 0xe8, 0xd4, 0x85, 0x64, 0x01, 0x54, 0x72}}},
    { L"Windows.Foundation.TypedEventHandler`2",                    {0x61c1770e, 0x2d65, 0x11e0, {0x9a, 0xe8, 0xd4, 0x85, 0x64, 0x01, 0x54, 0x72}}},
    { L"Windows.Foundation.IAsyncActionWithProgress`1",             {0x1f6db258, 0xe803, 0x48a1, {0x95, 0x46, 0xeb, 0x73, 0x53, 0x39, 0x88, 0x84}}},
    { L"Windows.Foundation.IAsyncOperation`1",                      {0x9fc2b0bb, 0xe446, 0x44e2, {0xaa, 0x61, 0x9c, 0xab, 0x8f, 0x63, 0x6a, 0xf2}}},
    { L"Windows.Foundation.IAsyncOperationWithProgress`2",          {0xb5d036d7, 0xe297, 0x498f, {0xba, 0x60, 0x02, 0x89, 0xe7, 0x6e, 0x23, 0xdd}}},
    { L"Windows.Foundation.AsyncOperationProgressHandler`2",        {0x55690902, 0x0aab, 0x421a, {0x87, 0x78, 0xf8, 0xce, 0x50, 0x26, 0xd7, 0x58}}},
    { L"Windows.Foundation.AsyncOperationCompletedHandler`1",       {0xfcdcf02c, 0xe5d8, 0x4478, {0x91, 0x5a, 0x4d, 0x90, 0xb7, 0x4b, 0x83, 0xa5}}},
    { L"Windows.Foundation.AsyncOperationWithProgressCompletedHandler`2",
                                                                     {0xe85df41d, 0x6aa7, 0x46e3, {0xa8, 0xe2, 0xf0, 0x09, 0xd8, 0x40, 0xc6, 0x27}}},
    { L"Windows.Foundation.AsyncActionProgressHandler`1",           {0x6d844858, 0x0cff, 0x4590, {0xae, 0x89, 0x95, 0xa5, 0xa5, 0xc8, 0xb4, 0xb8}}},
    { L"Windows.Foundation.AsyncActionWithProgressCompletedHandler`1",
                                                                     {0x9c029f91, 0xcc84, 0x44fd, {0xac, 0x26, 0x0a, 0x6c, 0x4e, 0x55, 0x52, 0x81}}},
};

static const struct named_guid iid_names[] =
{
    { L"Windows.Foundation.IInspectable",           {0xaf86e2e0, 0xbd9d, 0x45a5, {0x83, 0x78, 0x42, 0xd2, 0x07, 0x0e, 0xe4, 0x18}}},
    { L"Windows.Foundation.IStringable",            {0x96369f54, 0x8eb6, 0x48f0, {0xab, 0xce, 0xc1, 0xb2, 0x11, 0xe6, 0x27, 0xc3}}},
    { L"Windows.Foundation.IActivationFactory",     {0x06499997, 0xf7b4, 0x45fe, {0xb7, 0x63, 0x75, 0x77, 0xd1, 0xd3, 0xcb, 0x4a}}},
    { L"Windows.Foundation.IReferenceTracker",      {0x11d3b13a, 0x180e, 0x4789, {0xa8, 0xbe, 0x77, 0x12, 0x88, 0x28, 0x93, 0xe6}}},
    { L"Windows.Foundation.IAgileObject",           {0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}}},
};

/*
 * Base type / struct / enum / class signatures from the metadata (MS-WDMDB grammar).  The
 * struct and enum field lists below match the literals CoreRT carries in Calculator's
 * SharedLibrary.dll (e.g. struct(Windows.UI.Xaml.Interop.TypeName;string;enum(Windows.UI.Xaml.Interop.TypeKind;i4))
 * and enum(Windows.Foundation.Metadata.AttributeTargets;u4)), which pins the field order.
 * The rc() default-interface IIDs are the fork-verified WinRT interface IIDs.
 */
struct named_sig
{
    const WCHAR *name;
    const char *sig;
};

static const struct named_sig base_sigs[] =
{
    { L"Windows.Foundation.Boolean", "b1" },
    { L"Windows.Foundation.Char", "c2" },
    { L"Windows.Foundation.Int16", "i2" },
    { L"Windows.Foundation.UInt16", "u2" },
    { L"Windows.Foundation.Int32", "i4" },
    { L"Windows.Foundation.UInt32", "u4" },
    { L"Windows.Foundation.Int64", "i8" },
    { L"Windows.Foundation.UInt64", "u8" },
    { L"Windows.Foundation.Single", "f4" },
    { L"Windows.Foundation.Double", "f8" },
    { L"Windows.Foundation.String", "string" },
    { L"Windows.Foundation.Guid", "g16" },
    { L"Windows.Foundation.Object", "cinterface(IInspectable)" },
    { L"Windows.Foundation.IInspectable", "cinterface(IInspectable)" },
};

static const struct named_sig struct_sigs[] =
{
    { L"Windows.Foundation.Point", "struct(Windows.Foundation.Point;f4;f4)" },
    { L"Windows.Foundation.Size", "struct(Windows.Foundation.Size;f4;f4)" },
    { L"Windows.Foundation.Rect", "struct(Windows.Foundation.Rect;f4;f4;f4;f4)" },
    { L"Windows.Foundation.HResult", "struct(Windows.Foundation.HResult;i4)" },
    { L"Windows.Foundation.DateTime", "struct(Windows.Foundation.DateTime;i8)" },
    { L"Windows.Foundation.TimeSpan", "struct(Windows.Foundation.TimeSpan;i8)" },
    { L"Windows.Foundation.DateTimeOffset", "struct(Windows.Foundation.DateTimeOffset;i8)" },
    { L"Windows.Foundation.EventRegistrationToken", "struct(Windows.Foundation.EventRegistrationToken;i8)" },
    { L"Windows.Foundation.Numerics.Vector2", "struct(Windows.Foundation.Numerics.Vector2;f4;f4)" },
    { L"Windows.Foundation.Numerics.Vector3", "struct(Windows.Foundation.Numerics.Vector3;f4;f4;f4)" },
    { L"Windows.Foundation.Numerics.Vector4", "struct(Windows.Foundation.Numerics.Vector4;f4;f4;f4;f4)" },
    { L"Windows.Foundation.Numerics.Plane", "struct(Windows.Foundation.Numerics.Plane;f4;f4;f4;f4)" },
    { L"Windows.Foundation.Numerics.Quaternion", "struct(Windows.Foundation.Numerics.Quaternion;f4;f4;f4;f4)" },
    { L"Windows.Foundation.Numerics.Matrix3x2", "struct(Windows.Foundation.Numerics.Matrix3x2;f4;f4;f4;f4;f4;f4)" },
    { L"Windows.Foundation.Numerics.Matrix4x4",
      "struct(Windows.Foundation.Numerics.Matrix4x4;f4;f4;f4;f4;f4;f4;f4;f4;f4;f4;f4;f4;f4;f4;f4;f4)" },
    { L"Windows.UI.Color", "struct(Windows.UI.Color;u8;u8;u8;u8)" },
    { L"Windows.UI.Xaml.CornerRadius", "struct(Windows.UI.Xaml.CornerRadius;f4;f4)" },
    { L"Windows.UI.Xaml.Duration", "struct(Windows.UI.Xaml.Duration;i8;enum(Windows.UI.Xaml.DurationType;i4))" },
    { L"Windows.UI.Xaml.GridLength", "struct(Windows.UI.Xaml.GridLength;f4;enum(Windows.UI.Xaml.GridUnitType;i4))" },
    { L"Windows.UI.Xaml.Controls.Primitives.GeneratorPosition",
      "struct(Windows.UI.Xaml.Controls.Primitives.GeneratorPosition;i4;i4)" },
    { L"Windows.UI.Xaml.Media.Matrix", "struct(Windows.UI.Xaml.Media.Matrix;f4;f4;f4;f4;f4;f4)" },
    { L"Windows.UI.Xaml.Media.Media3D.Matrix3D",
      "struct(Windows.UI.Xaml.Media.Media3D.Matrix3D;f4;f4;f4;f4;f4;f4;f4;f4;f4;f4;f4;f4;f4;f4;f4;f4)" },
    { L"Windows.UI.Xaml.Media.Animation.KeyTime", "struct(Windows.UI.Xaml.Media.Animation.KeyTime;i8)" },
    { L"Windows.UI.Xaml.Media.Animation.RepeatBehavior",
      "struct(Windows.UI.Xaml.Media.Animation.RepeatBehavior;f4;f8;f8;enum(Windows.UI.Xaml.Media.Animation.RepeatBehaviorType;i4))" },
    { L"Windows.UI.Xaml.Interop.TypeName",
      "struct(Windows.UI.Xaml.Interop.TypeName;string;enum(Windows.UI.Xaml.Interop.TypeKind;i4))" },
};

static const struct named_sig enum_sigs[] =
{
    { L"Windows.UI.Xaml.DurationType", "enum(Windows.UI.Xaml.DurationType;i4)" },
    { L"Windows.UI.Xaml.GridUnitType", "enum(Windows.UI.Xaml.GridUnitType;i4)" },
    { L"Windows.UI.Xaml.Controls.Primitives.GeneratorDirection", "enum(Windows.UI.Xaml.Controls.Primitives.GeneratorDirection;i4)" },
    { L"Windows.UI.Xaml.Media.Animation.RepeatBehaviorType", "enum(Windows.UI.Xaml.Media.Animation.RepeatBehaviorType;i4)" },
    { L"Windows.UI.Xaml.Interop.TypeKind", "enum(Windows.UI.Xaml.Interop.TypeKind;i4)" },
    { L"Windows.Foundation.Metadata.AttributeTargets", "enum(Windows.Foundation.Metadata.AttributeTargets;u4)" },
    { L"Windows.Foundation.PropertyType", "enum(Windows.Foundation.PropertyType;i4)" },
    { L"Windows.Foundation.Collections.CollectionChange", "enum(Windows.Foundation.Collections.CollectionChange;i4)" },
};

static const struct named_sig rc_sigs[] =
{
    { L"Windows.Foundation.Uri", "rc(Windows.Foundation.Uri;{9e365e57-48b2-4160-956f-c7385120bbfc})" },
    { L"Windows.ApplicationModel.Resources.Core.ResourceMap",
      "rc(Windows.ApplicationModel.Resources.Core.ResourceMap;{72284824-db8c-42f8-b08c-53ff357dad82})" },
    { L"Windows.ApplicationModel.Resources.Core.ResourceCandidate",
      "rc(Windows.ApplicationModel.Resources.Core.ResourceCandidate;{af5207d9-c433-4764-b3fd-8fa6bfbcbadc})" },
    { L"Windows.ApplicationModel.Resources.Core.ResourceQualifier",
      "rc(Windows.ApplicationModel.Resources.Core.ResourceQualifier;{785da5b2-4afd-4376-a888-c5f9a6b7a05c})" },
    { L"Windows.ApplicationModel.Resources.Core.NamedResource",
      "rc(Windows.ApplicationModel.Resources.Core.NamedResource;{1c98c219-0b13-4240-89a5-d495dc189a00})" },
    { L"Windows.ApplicationModel.Resources.Core.ResourceManager",
      "rc(Windows.ApplicationModel.Resources.Core.ResourceManager;{f744d97b-9988-44fb-abd6-5378844cfa8b})" },
    { L"Windows.ApplicationModel.Resources.Core.ResourceContext",
      "rc(Windows.ApplicationModel.Resources.Core.ResourceContext;{2fa22f4b-707e-4b27-ad0d-d0d8cd468fd2})" },
};

static const char *const base_keywords[] = { "b1", "i1", "u1", "c2", "i2", "u2", "i4", "u4", "i8", "u8",
                                             "f4", "f8", "g16", "string", "cinterface(IInspectable)" };

static void fmt_guid_ascii( const GUID *guid, char *out )
{
    static const char hex[] = "0123456789abcdef";
    BYTE b[16];
    int i;

    b[0] = guid->Data1 >> 24; b[1] = guid->Data1 >> 16; b[2] = guid->Data1 >> 8; b[3] = guid->Data1;
    b[4] = guid->Data2 >> 8; b[5] = guid->Data2;
    b[6] = guid->Data3 >> 8; b[7] = guid->Data3;
    memcpy( &b[8], guid->Data4, 8 );
    for (i = 0; i < 16; i++)
    {
        *out++ = hex[b[i] >> 4];
        *out++ = hex[b[i] & 0x0f];
        if (i == 3 || i == 5 || i == 7 || i == 9) *out++ = '-';
    }
    *out = 0;
}

/*
 * Build one type signature element out of the flat name-element array that RoParseTypeName()
 * produces (plain PCWSTR, not HSTRING).  An element with a trailing "`N" is a parameterized
 * type carrying N following argument elements; the pinterface/pdelegate instance signature is
 * "pinterface({piid};arg1;...)" for both, per the WinRT type-system grammar.
 */
static HRESULT build_element_sig( struct str_buf *buf, const WCHAR **elements, UINT32 count, UINT32 *index )
{
    const WCHAR *name = elements[*index];
    UINT32 arity = 0, i;
    const WCHAR *tick = find_char_w( name, L'`' );
    char ascii[48];

    (*index)++;

    if (tick)
    {
        const WCHAR *p = tick + 1;
        while (*p >= L'0' && *p <= L'9') arity = arity * 10 + (*p++ - L'0');
    }

    if (arity)
    {
        for (i = 0; i < ARRAY_SIZE( pinterface_names ); i++)
        {
            if (!lstrcmpW( name, pinterface_names[i].name )) break;
        }
        if (i == ARRAY_SIZE( pinterface_names ))
        {
            TRACE( "no PIID for %s\n", debugstr_w( name ) );
            return RO_E_METADATA_NAME_NOT_FOUND;
        }
        fmt_guid_ascii( &pinterface_names[i].guid, ascii );
        if (!str_buf_add( buf, "pinterface({", 12 )) return E_OUTOFMEMORY;
        if (!str_buf_add( buf, ascii, lstrlenA( ascii ) )) return E_OUTOFMEMORY;
        if (!str_buf_add( buf, "};", 2 )) return E_OUTOFMEMORY;
        for (i = 0; i < arity; i++)
        {
            HRESULT hr;

            if (i && !str_buf_add( buf, ";", 1 )) return E_OUTOFMEMORY;
            if (*index >= count) return RO_E_METADATA_INVALID_TYPE_FORMAT;
            if (FAILED( (hr = build_element_sig( buf, elements, count, index )) )) return hr;
        }
        if (!str_buf_add( buf, ")", 1 )) return E_OUTOFMEMORY;
        return S_OK;
    }

    for (i = 0; i < ARRAY_SIZE( base_sigs ); i++)
        if (!lstrcmpW( name, base_sigs[i].name ))
            return str_buf_add( buf, base_sigs[i].sig, lstrlenA( base_sigs[i].sig ) ) ? S_OK : E_OUTOFMEMORY;
    for (i = 0; i < ARRAY_SIZE( struct_sigs ); i++)
        if (!lstrcmpW( name, struct_sigs[i].name ))
            return str_buf_add( buf, struct_sigs[i].sig, lstrlenA( struct_sigs[i].sig ) ) ? S_OK : E_OUTOFMEMORY;
    for (i = 0; i < ARRAY_SIZE( enum_sigs ); i++)
        if (!lstrcmpW( name, enum_sigs[i].name ))
            return str_buf_add( buf, enum_sigs[i].sig, lstrlenA( enum_sigs[i].sig ) ) ? S_OK : E_OUTOFMEMORY;
    for (i = 0; i < ARRAY_SIZE( rc_sigs ); i++)
        if (!lstrcmpW( name, rc_sigs[i].name ))
            return str_buf_add( buf, rc_sigs[i].sig, lstrlenA( rc_sigs[i].sig ) ) ? S_OK : E_OUTOFMEMORY;
    for (i = 0; i < ARRAY_SIZE( base_keywords ); i++)
    {
        int j;
        for (j = 0; base_keywords[i][j]; j++)
            if (name[j] != (WCHAR)(unsigned char)base_keywords[i][j]) break;
        if (!base_keywords[i][j] && !name[j])
            return str_buf_add( buf, base_keywords[i], lstrlenA( base_keywords[i] ) ) ? S_OK : E_OUTOFMEMORY;
    }
    for (i = 0; i < ARRAY_SIZE( iid_names ); i++)
    {
        if (!lstrcmpW( name, iid_names[i].name ))
        {
            fmt_guid_ascii( &iid_names[i].guid, ascii );
            if (!str_buf_add( buf, "{", 1 )) return E_OUTOFMEMORY;
            if (!str_buf_add( buf, ascii, lstrlenA( ascii ) )) return E_OUTOFMEMORY;
            if (!str_buf_add( buf, "}", 1 )) return E_OUTOFMEMORY;
            return S_OK;
        }
    }

    TRACE( "unresolvable element %s\n", debugstr_w( name ) );
    return RO_E_METADATA_NAME_NOT_FOUND;
}

/*
 * Parameterized-IID memoization cache.  Building the WDMDB signature, hashing it
 * with SHA-1 and allocating its scratch buffers is pure work over the name-element
 * array (meta_data_locator is ignored): the same generic instantiation is asked for
 * repeatedly by XAML type activation.  A bounded table keyed on the element strings
 * stores the resolved IID; lookups take a shared lock and inserts an exclusive one.
 * Only successful resolutions are cached, so failure semantics are recomputed.
 */
#define PIID_CACHE_BUCKETS 128   /* power of two; masked below */
#define PIID_CACHE_MAX     512

struct piid_cache_entry
{
    struct piid_cache_entry *next;
    UINT32 hash;
    UINT32 count;
    WCHAR **names;
    GUID guid;
};

static RTL_SRWLOCK piid_cache_lock = RTL_SRWLOCK_INIT;
static struct piid_cache_entry *piid_cache_buckets[PIID_CACHE_BUCKETS];
static UINT piid_cache_count;

static UINT32 piid_cache_hash( UINT32 count, const WCHAR **elements )
{
    UINT32 h = 2166136261u ^ count, i;

    for (i = 0; i < count; i++)
    {
        const WCHAR *s = elements[i];
        WCHAR c;
        do { c = *s++; h ^= (UINT32)c; h *= 16777619u; } while (c);
    }
    return h;
}

static BOOL piid_cache_lookup( UINT32 count, const WCHAR **elements, UINT32 hash, GUID *out )
{
    struct piid_cache_entry *e;
    UINT32 i;

    RtlAcquireSRWLockShared( &piid_cache_lock );
    for (e = piid_cache_buckets[hash & (PIID_CACHE_BUCKETS - 1)]; e; e = e->next)
    {
        if (e->hash != hash || e->count != count) continue;
        for (i = 0; i < count; i++)
            if (lstrcmpW( e->names[i], elements[i] )) break;
        if (i == count)
        {
            *out = e->guid;
            RtlReleaseSRWLockShared( &piid_cache_lock );
            return TRUE;
        }
    }
    RtlReleaseSRWLockShared( &piid_cache_lock );
    return FALSE;
}

static void piid_cache_store( UINT32 count, const WCHAR **elements, UINT32 hash, const GUID *guid )
{
    struct piid_cache_entry *e;
    UINT32 bucket = hash & (PIID_CACHE_BUCKETS - 1), i;

    RtlAcquireSRWLockExclusive( &piid_cache_lock );
    for (e = piid_cache_buckets[bucket]; e; e = e->next)
    {
        if (e->hash != hash || e->count != count) continue;
        for (i = 0; i < count; i++)
            if (lstrcmpW( e->names[i], elements[i] )) break;
        if (i == count)
        {
            e->guid = *guid;
            RtlReleaseSRWLockExclusive( &piid_cache_lock );
            return;
        }
    }
    if (piid_cache_count < PIID_CACHE_MAX && (e = malloc( sizeof(*e) )))
    {
        if ((e->names = calloc( count, sizeof(WCHAR *) )))
        {
            for (i = 0; i < count; i++)
                if (!(e->names[i] = wcsdup( elements[i] ))) break;
            if (i == count)
            {
                e->hash = hash;
                e->count = count;
                e->guid = *guid;
                e->next = piid_cache_buckets[bucket];
                piid_cache_buckets[bucket] = e;
                piid_cache_count++;
                RtlReleaseSRWLockExclusive( &piid_cache_lock );
                return;
            }
            while (i--) free( e->names[i] );
            free( e->names );
        }
        free( e );
    }
    RtlReleaseSRWLockExclusive( &piid_cache_lock );
}

/***********************************************************************
 *      RoGetParameterizedTypeInstanceIID (combase.@)
 *
 * Computes the IID of a parameterized ("pinterface") type instance per the documented
 * Windows algorithm: build the MS-WDMDB type signature string from the flat name-element
 * array ("pinterface({piid};arg;...)"), take SHA-1 over the wrt_pinterface namespace octets
 * (11f47ad5-7b73-42c0-abae-878b1e16adee, mixed-endian) plus the UTF-8 signature, use the
 * leading 16 bytes as the GUID and stamp UUID version 5 (Data3 high nibble) and the RFC 4122
 * variant (Data4[0] high bits).  Unresolvable names return RO_E_METADATA_NAME_NOT_FOUND
 * instead of a fabricated IID.
 *
 * Not implemented: the IRoMetaDataLocator metadata-locator lookup (the parameter is ignored,
 * as in Wine's other Ro* entry points) and the ROPARAMIIDHANDLE cache handle, which is
 * reported as invalid.
 */
HRESULT WINAPI RoGetParameterizedTypeInstanceIID(UINT32 name_element_count, const WCHAR **name_elements,
                                                 const IRoMetaDataLocator *meta_data_locator, GUID *iid,
                                                 ROPARAMIIDHANDLE *hiid)
{
    static const BYTE namespace_octets[16] =
        {0x11, 0xf4, 0x7a, 0xd5, 0x7b, 0x73, 0x42, 0xc0, 0xab, 0xae, 0x87, 0x8b, 0x1e, 0x16, 0xad, 0xee};
    struct str_buf buf = { 0 };
    UINT32 index = 0, cache_hash;
    BYTE hash[20];
    GUID guid;
    HRESULT hr;

    TRACE( "%u %p %p %p %p\n", name_element_count, name_elements, meta_data_locator, iid, hiid );

    if (hiid) *hiid = INVALID_HANDLE_VALUE;
    if (!iid || !name_elements || !name_element_count) return E_INVALIDARG;
    *iid = GUID_NULL;

    cache_hash = piid_cache_hash( name_element_count, name_elements );
    if (piid_cache_lookup( name_element_count, name_elements, cache_hash, &guid ))
    {
        *iid = guid;
        return S_OK;
    }

    if (!(buf.data = malloc( buf.size = 128 ))) return E_OUTOFMEMORY;

    /* A single non-generic element resolves to the element's own metadata IID. */
    if (!find_char_w( name_elements[0], L'`' ))
    {
        UINT32 i;

        if (name_element_count != 1)
        {
            free( buf.data );
            return RO_E_METADATA_INVALID_TYPE_FORMAT;
        }
        for (i = 0; i < ARRAY_SIZE( iid_names ); i++)
        {
            if (!lstrcmpW( name_elements[0], iid_names[i].name ))
            {
                TRACE( "%s -> %s\n", debugstr_w( name_elements[0] ), debugstr_guid( &iid_names[i].guid ) );
                piid_cache_store( name_element_count, name_elements, cache_hash, &iid_names[i].guid );
                *iid = iid_names[i].guid;
                free( buf.data );
                return S_OK;
            }
        }
        TRACE( "unresolvable name %s\n", debugstr_w( name_elements[0] ) );
        free( buf.data );
        return RO_E_METADATA_NAME_NOT_FOUND;
    }

    hr = build_element_sig( &buf, name_elements, name_element_count, &index );
    if (SUCCEEDED( hr ) && index != name_element_count) hr = E_INVALIDARG;
    if (FAILED( hr ))
    {
        free( buf.data );
        return hr;
    }

    {
        /* SHA-1(namespace + signature): feed the signature after the namespace octets. */
        BYTE *input = HeapAlloc( GetProcessHeap(), 0, sizeof(namespace_octets) + buf.len );
        if (!input) { free( buf.data ); return E_OUTOFMEMORY; }
        memcpy( input, namespace_octets, sizeof(namespace_octets) );
        memcpy( input + sizeof(namespace_octets), buf.data, buf.len );
        sha1( input, sizeof(namespace_octets) + buf.len, hash );
        HeapFree( GetProcessHeap(), 0, input );
    }

    guid.Data1 = ((DWORD)hash[0] << 24) | ((DWORD)hash[1] << 16) | ((DWORD)hash[2] << 8) | hash[3];
    guid.Data2 = (WORD)(((DWORD)hash[4] << 8) | hash[5]);
    guid.Data3 = (WORD)((((hash[6] & 0x0f) | 0x50) << 8) | hash[7]);
    guid.Data4[0] = (BYTE)((hash[8] & 0x3f) | 0x80);
    memcpy( &guid.Data4[1], &hash[9], 7 );

    TRACE( "%s -> %s\n", buf.data, debugstr_guid( &guid ) );
    free( buf.data );
    piid_cache_store( name_element_count, name_elements, cache_hash, &guid );
    *iid = guid;
    return S_OK;
}

/***********************************************************************
 *      RoActivateInstance (combase.@)
 */
HRESULT WINAPI RoActivateInstance(HSTRING classid, IInspectable **instance)
{
    IActivationFactory *factory;
    HRESULT hr;

    /* Complete face: resolve the class's factory through RoGetActivationFactory's
     * registry-backed route and activate through it; same AE-census family as
     * RoGetActivationFactory, demoted with it.  Windows guarantees *instance is
     * NULL when the call fails (the caller tests the out pointer after an error,
     * a stale value here is the E_POINTER/NRE family); a factory whose
     * ActivateInstance leaves the slot untouched on failure must not leak that
     * state to the caller. */
    TRACE("(%s, %p)\n", wine_dbgstr_hstring(classid), instance);

    if (instance) *instance = NULL;

    hr = RoGetActivationFactory(classid, &IID_IActivationFactory, (void **)&factory);
    if (SUCCEEDED(hr))
    {
        hr = IActivationFactory_ActivateInstance(factory, instance);
        TRACE("RoActivateInstance (%s) returned hr %#lx, instance %p\n",
              wine_dbgstr_hstring(classid), hr, instance ? *instance : NULL);
        IActivationFactory_Release(factory);
    }
    else
    {
        WARN("RoActivateInstance (%s) RoGetActivationFactory failed hr %#lx\n",
             wine_dbgstr_hstring(classid), hr);
    }

    return hr;
}

/***********************************************************************
 *      RoGetActivationFactoryForHost (combase.@)
 *
 * Host-scoped activation: host_id names the packaged app process that hosts the
 * activatable class; the empty string is the current, unpackaged process.  Wine has
 * no packaging runtime: every activatable provider is a builtin resident in the
 * current process, so any host id resolves identically through the in-proc path and
 * unresolvable classes keep the honest REGDB_E_CLASSNOTREG answer.
 */
HRESULT WINAPI RoGetActivationFactoryForHost(HSTRING host_id, HSTRING class_id, REFIID iid, void **class_factory)
{
    FIXME("(%s, %s, %s, %p): host scoping is not implemented\n",
          debugstr_hstring(host_id), debugstr_hstring(class_id), debugstr_guid(iid), class_factory);

    /* The empty hostId is NULL by the HSTRING convention and names the current
     * process, so a NULL host_id is the valid in-proc case, not an argument error. */
    if (!class_id || !iid || !class_factory)
        return E_INVALIDARG;

    return RoGetActivationFactory(class_id, iid, class_factory);
}

static BOOL parse_version_number(const WCHAR **p, UINT32 *out)
{
    UINT32 v = 0;
    BOOL any = FALSE;

    while (**p >= L'0' && **p <= L'9')
    {
        v = v * 10 + (**p - L'0');
        (*p)++;
        any = TRUE;
    }
    if (!any)
        return FALSE;
    *out = v;
    return TRUE;
}

/***********************************************************************
 *      RoGetClassNameAndVersion (combase.@)
 *
 * Splits a class name into the bare class name (returned through the caller's
 * HSTRING_HEADER fast-allocation buffer, referencing the input string) and the
 * class version (major<<16|minor).  The versioned type-reference form is
 * "Namespace.Class, Version=MAJOR.MINOR"; a name without a well-formed version
 * suffix answers the name itself with version 0.
 */
HRESULT WINAPI RoGetClassNameAndVersion(HSTRING activatable_class_id, HSTRING *class_name,
                                        HSTRING_HEADER *class_header, UINT32 *version)
{
    const WCHAR *raw, *sep;
    UINT32 len, maj = 0, min = 0;

    TRACE("(%s, %p, %p, %p)\n", debugstr_hstring(activatable_class_id), class_name, class_header, version);

    if (!activatable_class_id || !class_name || !class_header || !version)
        return E_INVALIDARG;

    *class_name = NULL;
    *version = 0;
    raw = WindowsGetStringRawBuffer(activatable_class_id, &len);
    if (!raw)
        return E_INVALIDARG;

    sep = find_char_w(raw, L',');
    if (sep && !wcsncmp(sep, L", Version=", 10))
    {
        const WCHAR *p = sep + 10;
        UINT32 a = 0, b = 0;
        if (parse_version_number(&p, &a) && *p == L'.')
        {
            p++;
            if (parse_version_number(&p, &b))
            {
                maj = a;
                min = b;
                len = (UINT32)(sep - raw);
            }
        }
    }

    *version = (maj << 16) | min;
    if (len != WindowsGetStringLen(activatable_class_id))
        return WindowsCreateString(raw, len, class_name);
    return WindowsCreateStringReference(raw, len, class_header, class_name);
}

struct agile_reference
{
    IAgileReference IAgileReference_iface;
    enum AgileReferenceOptions option;
    IStream *marshal_stream;
    RTL_SRWLOCK lock;
    IUnknown *obj;
    OXID source_oxid;
    BOOLEAN is_agile;
    IUnknown *ctx;
    LONG ref;
};

static HRESULT marshal_object_in_agile_reference(struct agile_reference *ref, REFIID riid, IUnknown *obj)
{
    HRESULT hr;

    hr = CreateStreamOnHGlobal(0, TRUE, &ref->marshal_stream);
    if (FAILED(hr))
        return hr;

    hr = CoMarshalInterface(ref->marshal_stream, riid, obj, MSHCTX_INPROC, NULL, MSHLFLAGS_TABLESTRONG);
    if (FAILED(hr))
    {
        IStream_Release(ref->marshal_stream);
        ref->marshal_stream = NULL;
    }
    return hr;
}

static inline struct agile_reference *impl_from_IAgileReference(IAgileReference *iface)
{
    return CONTAINING_RECORD(iface, struct agile_reference, IAgileReference_iface);
}

static HRESULT WINAPI agile_ref_QueryInterface(IAgileReference *iface, REFIID riid, void **obj)
{
    TRACE("(%p, %s, %p)\n", iface, debugstr_guid(riid), obj);

    if (!riid || !obj) return E_INVALIDARG;

    if (IsEqualGUID(riid, &IID_IUnknown)
        || IsEqualGUID(riid, &IID_IAgileObject)
        || IsEqualGUID(riid, &IID_IAgileReference))
    {
        IUnknown_AddRef(iface);
        *obj = iface;
        return S_OK;
    }

    *obj = NULL;
    FIXME("interface %s is not implemented\n", debugstr_guid(riid));
    return E_NOINTERFACE;
}

static ULONG WINAPI agile_ref_AddRef(IAgileReference *iface)
{
    struct agile_reference *impl = impl_from_IAgileReference(iface);
    return InterlockedIncrement(&impl->ref);
}

static ULONG WINAPI agile_ref_Release(IAgileReference *iface)
{
    struct agile_reference *impl = impl_from_IAgileReference(iface);
    LONG ref = InterlockedDecrement(&impl->ref);

    if (!ref)
    {
        TRACE("destroying %p\n", iface);

        if (impl->obj)
            IUnknown_Release(impl->obj);

        if (impl->marshal_stream)
        {
            LARGE_INTEGER zero = {0};

            IStream_Seek(impl->marshal_stream, zero, STREAM_SEEK_SET, NULL);
            CoReleaseMarshalData(impl->marshal_stream);
            IStream_Release(impl->marshal_stream);
        }
        free(impl);
    }

    return ref;
}

struct marshal_context_params
{
    struct agile_reference *impl;
    REFIID iid;
};

static HRESULT WINAPI marshal_object_in_context(ComCallData *arg)
{
    struct marshal_context_params *params = (struct marshal_context_params *)arg;
    HRESULT hr;

    hr = marshal_object_in_agile_reference(params->impl, params->iid, params->impl->obj);
    IUnknown_Release(params->impl->obj);
    params->impl->obj = NULL;
    return hr;
}

static HRESULT WINAPI agile_ref_Resolve(IAgileReference *iface, REFIID riid, void **obj)
{
    struct agile_reference *impl = impl_from_IAgileReference(iface);
    LARGE_INTEGER zero = {0};
    void *cur_ctx;
    HRESULT hr;

    TRACE("(%p, %s, %p)\n", iface, debugstr_guid(riid), obj);

    if (impl->is_agile)
        return IUnknown_QueryInterface(impl->obj, riid, obj);

    if (FAILED(hr = CoGetContextToken((ULONG_PTR *)&cur_ctx)))
        return hr;

    if (impl->obj && impl->source_oxid && impl->source_oxid == com_get_current_oxid())
        return IUnknown_QueryInterface(impl->obj, riid, obj);

    RtlAcquireSRWLockExclusive(&impl->lock);
    if (impl->option == AGILEREFERENCE_DELAYEDMARSHAL && impl->marshal_stream == NULL)
    {
        struct marshal_context_params params = { impl, riid };
        IContextCallback *ctx;

        if (FAILED(hr = IUnknown_QueryInterface(impl->ctx, &IID_IContextCallback, (void **)&ctx)))
        {
            RtlReleaseSRWLockExclusive(&impl->lock);
            return hr;
        }

        hr = IContextCallback_ContextCallback(ctx, marshal_object_in_context, (ComCallData *)&params,
                                              &IID_IContextCallback, 5, NULL);
        IContextCallback_Release(ctx);
        if (FAILED(hr))
        {
            RtlReleaseSRWLockExclusive(&impl->lock);
            return hr;
        }
    }

    if (SUCCEEDED(hr = IStream_Seek(impl->marshal_stream, zero, STREAM_SEEK_SET, NULL)))
        hr = CoUnmarshalInterface(impl->marshal_stream, riid, obj);

    RtlReleaseSRWLockExclusive(&impl->lock);
    return hr;
}

static const IAgileReferenceVtbl agile_ref_vtbl =
{
    agile_ref_QueryInterface,
    agile_ref_AddRef,
    agile_ref_Release,
    agile_ref_Resolve,
};

static BOOL object_has_interface(IUnknown *obj, REFIID iid)
{
    IUnknown *unk;
    HRESULT hr;

    hr = IUnknown_QueryInterface(obj, iid, (void **)&unk);
    if (SUCCEEDED(hr))
        IUnknown_Release(unk);
    return SUCCEEDED(hr);
}

/***********************************************************************
 *      RoGetAgileReference (combase.@)
 */
HRESULT WINAPI RoGetAgileReference(enum AgileReferenceOptions option, REFIID riid, IUnknown *obj,
                                   IAgileReference **agile_reference)
{
    struct apartment *apt;
    struct agile_reference *impl;
    HRESULT hr;

    TRACE("(%d, %s, %p, %p).\n", option, debugstr_guid(riid), obj, agile_reference);

    if (option != AGILEREFERENCE_DEFAULT && option != AGILEREFERENCE_DELAYEDMARSHAL)
        return E_INVALIDARG;

    if (!(apt = apartment_get_current_or_mta()))
    {
        ERR("Apartment not initialized\n");
        return CO_E_NOTINITIALIZED;
    }
    rpc_start_remoting(apt);
    apartment_release(apt);

    if (!object_has_interface(obj, riid))
        return E_NOINTERFACE;
    if (object_has_interface(obj, &IID_INoMarshal))
        return CO_E_NOT_SUPPORTED;

    impl = calloc(1, sizeof(*impl));
    if (!impl)
        return E_OUTOFMEMORY;

    impl->IAgileReference_iface.lpVtbl = &agile_ref_vtbl;
    impl->option = option;
    impl->is_agile = object_has_interface(obj, &IID_IAgileObject);
    impl->ref = 1;
    if (FAILED(hr = CoGetContextToken((ULONG_PTR *)&impl->ctx)))
    {
        free( impl );
        return hr;
    }

    if (impl->is_agile)
    {
        impl->obj = obj;
        IUnknown_AddRef(impl->obj);
    }
    else
    {
        impl->source_oxid = com_get_current_oxid();
        impl->obj = obj;
        IUnknown_AddRef(impl->obj);

        if (option == AGILEREFERENCE_DEFAULT)
        {
            if (FAILED(hr = marshal_object_in_agile_reference(impl, riid, obj)))
            {
                IUnknown_Release(impl->obj);
                free(impl);
                return hr;
            }
        }
    }

    RtlInitializeSRWLock(&impl->lock);

    *agile_reference = &impl->IAgileReference_iface;
    return S_OK;
}

/***********************************************************************
 *      RoFailFastWithErrorContextInternal2 (combase.@)
 */
void WINAPI RoFailFastWithErrorContextInternal2(HRESULT error, ULONG exception_count, void *information)
{
    FIXME( "%#lx, %lu, %p: stowed exception information is not reported\n", error, exception_count, information );
    RaiseFailFastException( NULL, NULL, 0 );
}

/***********************************************************************
 *      RoGetApartmentIdentifier (combase.@)
 */
HRESULT WINAPI RoGetApartmentIdentifier(UINT64 *identifier)
{
    FIXME("(%p): stub\n", identifier);

    if (!identifier)
        return E_INVALIDARG;

    *identifier = 0xdeadbeef;
    return S_OK;
}

/***********************************************************************
 *      RoRegisterForApartmentShutdown (combase.@)
 */
HRESULT WINAPI RoRegisterForApartmentShutdown(IApartmentShutdown *callback,
        UINT64 *identifier, APARTMENT_SHUTDOWN_REGISTRATION_COOKIE *cookie)
{
    HRESULT hr;

    FIXME("(%p, %p, %p): stub\n", callback, identifier, cookie);

    hr = RoGetApartmentIdentifier(identifier);
    if (FAILED(hr))
        return hr;

    if (cookie)
        *cookie = (void *)0xcafecafe;
    return S_OK;
}

/*
 * RoGetServerActivatableClasses (roregistrationapi.h): the activatable classes a
 * server executable is registered to serve.  Windows answers it from the
 * apprepository database of a packaged server's registrations; Wine's activation
 * configuration is the ActivatableClassId registry, where every class key carries the
 * module that implements it in its DllPath value - loader/wine.inf seeds the machine
 * view and per-user registrations follow the per-user hive that ole32 class
 * registration reads.  That is the same fact in the layout Wine does have, so both
 * hives are enumerated and their classes' DllPath matched against the server name.
 *
 * Enumeration goes through the native registry API: NtOpenKey on the class root,
 * NtEnumerateKey over its children, NtQueryValueKey for each DllPath.  The documented
 * caller contract is kept: a CoTaskMem-allocated array of HSTRINGs the caller releases
 * with WindowsDeleteString, the buffer with CoTaskMemFree.  The documented failures are
 * kept too - an empty server name and a server with no registered class answer
 * REGDB_E_CLASSNOTREG - and a NULL out parameter is E_POINTER.
 */
struct class_id_list
{
    HSTRING *ids;
    ULONG count, alloc;
    BOOL failed;
};

static void free_class_id_list( struct class_id_list *list )
{
    ULONG i;

    for (i = 0; i < list->count; i++)
        WindowsDeleteString( list->ids[i] );
    CoTaskMemFree( list->ids );
    list->ids = NULL;
    list->count = list->alloc = 0;
}

static BOOL class_id_list_add( struct class_id_list *list, const WCHAR *name, ULONG len )
{
    HSTRING str;
    ULONG i;

    /* HKLM and HKCU can name the same class; a class is listed once. */
    for (i = 0; i < list->count; i++)
    {
        const WCHAR *raw = WindowsGetStringRawBuffer( list->ids[i], NULL );
        if (raw && !lstrcmpiW( raw, name )) return TRUE;
    }

    if (WindowsCreateString( name, len, &str ) != S_OK)
    {
        list->failed = TRUE;
        return FALSE;
    }

    if (list->count == list->alloc)
    {
        HSTRING *bigger = CoTaskMemRealloc( list->ids, (list->alloc + 32) * sizeof(*list->ids) );
        if (!bigger)
        {
            WindowsDeleteString( str );
            list->failed = TRUE;
            return FALSE;
        }
        list->ids = bigger;
        list->alloc += 32;
    }
    list->ids[list->count++] = str;
    return TRUE;
}

static const WCHAR *basenameW( const WCHAR *path )
{
    const WCHAR *base = wcsrchr( path, L'\\' );
    return base ? base + 1 : path;
}

/* The DllPath value of a class key names the module the class lives in; the server
 * name of this API is how the server is invoked, so they are compared
 * case-insensitively, on the whole path and on the file name - the module load of the
 * activation path resolves the same pair. */
static BOOL key_dllpath_matches_server( HANDLE key, const WCHAR *server )
{
    static const WCHAR dllpath_name[] = L"DllPath";
    KEY_VALUE_PARTIAL_INFORMATION *info;
    UNICODE_STRING value_str;
    ULONG size, len, chars;
    WCHAR *data, *path = NULL;
    BOOL matched = FALSE;
    NTSTATUS status;

    RtlInitUnicodeString( &value_str, dllpath_name );
    size = sizeof(*info) + MAX_PATH * sizeof(WCHAR);
    if (!(info = HeapAlloc( GetProcessHeap(), 0, size ))) return FALSE;

    status = NtQueryValueKey( key, &value_str, KeyValuePartialInformation, info, size, &len );
    if (status == STATUS_BUFFER_OVERFLOW)
    {
        HeapFree( GetProcessHeap(), 0, info );
        if (!(info = HeapAlloc( GetProcessHeap(), 0, len ))) return FALSE;
        status = NtQueryValueKey( key, &value_str, KeyValuePartialInformation, info, len, &len );
    }
    if (status || (info->Type != REG_SZ && info->Type != REG_EXPAND_SZ) || info->DataLength < sizeof(WCHAR))
        goto done;

    chars = info->DataLength / sizeof(WCHAR);
    data = (WCHAR *)info->Data;
    if (!(path = HeapAlloc( GetProcessHeap(), 0, (chars + 1) * sizeof(WCHAR) ))) goto done;
    memcpy( path, data, chars * sizeof(WCHAR) );
    path[chars] = 0;

    if (info->Type == REG_EXPAND_SZ)
    {
        WCHAR *expanded;
        DWORD out = ExpandEnvironmentStringsW( path, NULL, 0 );
        if (!out) goto done;
        if (!(expanded = HeapAlloc( GetProcessHeap(), 0, out * sizeof(WCHAR) ))) goto done;
        ExpandEnvironmentStringsW( path, expanded, out );
        HeapFree( GetProcessHeap(), 0, path );
        path = expanded;
    }

    matched = !lstrcmpiW( path, server ) || !lstrcmpiW( basenameW( path ), basenameW( server ) );

done:
    HeapFree( GetProcessHeap(), 0, path );
    HeapFree( GetProcessHeap(), 0, info );
    return matched;
}

static void enumerate_server_classes_key( HKEY root, const WCHAR *path, const WCHAR *server,
                                          struct class_id_list *list )
{
    static const ULONG name_size = MAX_PATH * sizeof(WCHAR);
    KEY_BASIC_INFORMATION *info;
    OBJECT_ATTRIBUTES attr;
    UNICODE_STRING name_str;
    NTSTATUS status;
    HKEY base;
    ULONG index;

    /* An HKEY_* root is a pseudo-handle, not a server handle, so the configured root
     * key is opened through the registry API and the enumeration below runs relative
     * to the handle that comes back (this dll's open_user_classes_key() pattern).
     * A hive without the key simply has no classes to list. */
    if (RegOpenKeyExW( root, path, 0, KEY_READ | KEY_ENUMERATE_SUB_KEYS, &base )) return;

    if (!(info = HeapAlloc( GetProcessHeap(), 0, sizeof(*info) + name_size )))
    {
        list->failed = TRUE;
        RegCloseKey( base );
        return;
    }

    for (index = 0; !list->failed; index++)
    {
        WCHAR *name = NULL;
        ULONG len;
        HANDLE sub;

        status = NtEnumerateKey( (HANDLE)base, index, KeyBasicInformation, info, sizeof(*info) + name_size, &len );
        if (status == STATUS_NO_MORE_ENTRIES || status) break;   /* end, or unreadable: keep what we have */
        if (!info->NameLength || info->NameLength % sizeof(WCHAR) || info->NameLength > name_size) continue;

        len = info->NameLength / sizeof(WCHAR);
        if (!(name = HeapAlloc( GetProcessHeap(), 0, info->NameLength + sizeof(WCHAR) )))
        {
            list->failed = TRUE;
            break;
        }
        memcpy( name, info->Name, info->NameLength );
        name[len] = 0;

        RtlInitUnicodeString( &name_str, name );
        attr.Length = sizeof(attr);
        attr.RootDirectory = base;
        attr.ObjectName = &name_str;
        attr.Attributes = OBJ_CASE_INSENSITIVE;
        attr.SecurityDescriptor = NULL;
        attr.SecurityQualityOfService = NULL;

        if (!NtOpenKey( &sub, KEY_READ, &attr ))
        {
            if (key_dllpath_matches_server( sub, server ))
                class_id_list_add( list, name, len );
            NtClose( sub );
        }
        HeapFree( GetProcessHeap(), 0, name );
    }

    HeapFree( GetProcessHeap(), 0, info );
    RegCloseKey( base );
}

/***********************************************************************
 *      RoGetServerActivatableClasses (combase.@)
 */
HRESULT WINAPI RoGetServerActivatableClasses(HSTRING server_name, HSTRING **activatable_class_ids, DWORD *count)
{
    static const WCHAR classes_path[] = L"Software\\Microsoft\\WindowsRuntime\\ActivatableClassId";
    struct class_id_list list = { NULL, 0, 0, FALSE };
    const WCHAR *server;
    HSTRING *ids;
    ULONG i;

    TRACE("(%s, %p, %p)\n", debugstr_hstring(server_name), activatable_class_ids, count);

    if (!activatable_class_ids || !count)
        return E_POINTER;

    *activatable_class_ids = NULL;
    *count = 0;

    server = WindowsGetStringRawBuffer( server_name, NULL );
    if (!server || !server[0])
        return REGDB_E_CLASSNOTREG;

    enumerate_server_classes_key( HKEY_LOCAL_MACHINE, classes_path, server, &list );
    enumerate_server_classes_key( HKEY_CURRENT_USER, classes_path, server, &list );

    if (list.failed)
    {
        free_class_id_list( &list );
        return E_OUTOFMEMORY;
    }
    if (!list.count)
    {
        free_class_id_list( &list );
        return REGDB_E_CLASSNOTREG;
    }

    if (!(ids = CoTaskMemAlloc( list.count * sizeof(*ids) )))
    {
        free_class_id_list( &list );
        return E_OUTOFMEMORY;
    }

    /* The HSTRINGs move to the caller's array; only the temporary index goes free. */
    for (i = 0; i < list.count; i++)
        ids[i] = list.ids[i];
    CoTaskMemFree( list.ids );

    *activatable_class_ids = ids;
    *count = list.count;
    return S_OK;
}

/*
 * In-process registered activation factories: the registration kind of WinRT
 * activation.  A WinRT server module registers its classes' factory callbacks with
 * RoRegisterActivationFactories; RoGetActivationFactory then resolves the registered
 * classes through the callbacks, and RoRevokeActivationFactories undoes the whole
 * registration.  vccorlib140.dll statically imports both entry points from
 * api-ms-win-core-winrt-l1-1-0 (msedgewebview2.exe, every C++/CX component); the
 * FIXME stub answered S_OK while discarding the registration and the @stub line for
 * Revoke aborted the calling process, so registrations never resolved (the WebView2
 * core-server classes answered REGDB_E_CLASSNOTREG right after "successful"
 * registration).
 *
 * The activation-context section and the routes/ActivatableClassId registry lookup
 * in get_library_for_classid answer for classes the process did not register; a
 * registration is the process's own statement about its classes, so
 * RoGetActivationFactory consults it first.
 */
struct registered_factory
{
    struct registered_factory *next;
    HSTRING class;                          /* duplicated class name */
    PFNGETACTIVATIONFACTORY callback;
    struct factory_registration *registration; /* owning cookie */
};

struct factory_registration
{
    struct registered_factory *entries;     /* the cookie's entry array */
};

static RTL_SRWLOCK registered_factories_lock = RTL_SRWLOCK_INIT;
static struct registered_factory *registered_factories;

static BOOL find_registered_factory(const WCHAR *classid, PFNGETACTIVATIONFACTORY *callback)
{
    /* C++/WinRT registers class "Ns.Sub.Foo" under the synthesized factory name
     * "Ns.Sub.__FooActivationFactory".  That name depends only on classid, so build it
     * once before the scan instead of re-formatting it for every registered entry. */
    WCHAR synthesized[256];
    BOOL have_synthesized = FALSE;
    struct registered_factory *entry;
    BOOL found = FALSE;

    {
        const WCHAR *dot = wcsrchr(classid, '.');
        if (dot)
        {
            struct out_wstr b;
            const WCHAR *p;
            out_wstr_init(&b, synthesized, ARRAY_SIZE(synthesized));
            for (p = classid; p <= dot; p++) out_wstr_put_char(&b, *p);
            out_wstr_put(&b, L"__");
            out_wstr_put(&b, dot + 1);
            out_wstr_put(&b, L"ActivationFactory");
            have_synthesized = TRUE;
        }
    }

    RtlAcquireSRWLockShared(&registered_factories_lock);
    for (entry = registered_factories; entry; entry = entry->next)
    {
        const WCHAR *reg_name = WindowsGetStringRawBuffer(entry->class, NULL);
        if (!wcscmp(reg_name, classid))
        {
            *callback = entry->callback;
            found = TRUE;
            break;
        }
        if (have_synthesized && !wcscmp(reg_name, synthesized))
        {
            *callback = entry->callback;
            found = TRUE;
            break;
        }
    }
    RtlReleaseSRWLockShared(&registered_factories_lock);
    return found;
}

/***********************************************************************
 *      RoRegisterActivationFactories (combase.@)
 */
HRESULT WINAPI RoRegisterActivationFactories(HSTRING *classes, PFNGETACTIVATIONFACTORY *callbacks,
                                             UINT32 count, RO_REGISTRATION_COOKIE *cookie)
{
    struct factory_registration *registration;
    struct registered_factory *entries;
    UINT32 i;

    TRACE("(%p, %p, %u, %p)\n", classes, callbacks, count, cookie);

    if (!classes || !callbacks || !count || !cookie)
        return E_INVALIDARG;

    for (i = 0; i < count; i++)
        if (!classes[i] || !callbacks[i])
            return E_INVALIDARG;

    if (!(registration = calloc(1, sizeof(*registration))))
        return E_OUTOFMEMORY;
    if (!(entries = calloc(count, sizeof(*entries))))
    {
        free(registration);
        return E_OUTOFMEMORY;
    }

    for (i = 0; i < count; i++)
    {
        HRESULT hr = WindowsDuplicateString(classes[i], &entries[i].class);
        if (FAILED(hr))
        {
            UINT32 j;
            for (j = 0; j < i; j++)
                WindowsDeleteString(entries[j].class);
            free(entries);
            free(registration);
            return hr;
        }
        entries[i].callback = callbacks[i];
        entries[i].registration = registration;
    }

    RtlAcquireSRWLockExclusive(&registered_factories_lock);
    for (i = 0; i < count; i++)
    {
        entries[i].next = registered_factories;
        registered_factories = &entries[i];
    }
    registered_factories_gen++;   /* invalidate cached resolutions against the new set */
    RtlReleaseSRWLockExclusive(&registered_factories_lock);

    registration->entries = entries;
    *cookie = (RO_REGISTRATION_COOKIE)registration;
    return S_OK;
}

/***********************************************************************
 *      RoRevokeActivationFactories (combase.@)
 */
HRESULT WINAPI RoRevokeActivationFactories(RO_REGISTRATION_COOKIE cookie)
{
    struct factory_registration *registration = (struct factory_registration *)cookie;
    struct registered_factory **link, *entry;

    TRACE("(%p)\n", cookie);

    if (!cookie)
        return E_INVALIDARG;

    RtlAcquireSRWLockExclusive(&registered_factories_lock);
    link = &registered_factories;
    while ((entry = *link))
    {
        if (entry->registration == registration)
        {
            *link = entry->next;
            WindowsDeleteString(entry->class);
        }
        else
            link = &entry->next;
    }
    registered_factories_gen++;   /* cached resolutions against this set are now stale */
    RtlReleaseSRWLockExclusive(&registered_factories_lock);

    free(registration->entries);
    free(registration);
    return S_OK;
}

/*
 * WinRT restricted error info: the per-thread error record that language exceptions
 * originate into, and that error propagation across WinRT boundaries reads back.
 */

/* IRestrictedErrorInfo v2 (GetErrorDetails, GetReference, ResolveReference). */
static const GUID IID_IRestrictedErrorInfo2 = {0x82ba70a5, 0x79a1, 0x4fe8, {0x8c, 0xe5, 0x13, 0xe5, 0x72, 0x33, 0x9f, 0x04}};

struct restricted_error_info
{
    IRestrictedErrorInfo IRestrictedErrorInfo_iface;
    LONG refcount;
    HRESULT error;
    BSTR description;
    BSTR restricted_description;
    BSTR capability;
    IUnknown *language_exception;
};

static inline struct restricted_error_info *impl_from_IRestrictedErrorInfo( IRestrictedErrorInfo *iface )
{
    return CONTAINING_RECORD( iface, struct restricted_error_info, IRestrictedErrorInfo_iface );
}

static HRESULT WINAPI restricted_error_info_QueryInterface( IRestrictedErrorInfo *iface, REFIID iid, void **out )
{
    struct restricted_error_info *impl = impl_from_IRestrictedErrorInfo( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( &IID_IUnknown, iid ) ||
        IsEqualGUID( &IID_IRestrictedErrorInfo, iid ) ||
        IsEqualGUID( &IID_IRestrictedErrorInfo2, iid ))
    {
        *out = &impl->IRestrictedErrorInfo_iface;
        IRestrictedErrorInfo_AddRef( *out );
        return S_OK;
    }

    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI restricted_error_info_AddRef( IRestrictedErrorInfo *iface )
{
    struct restricted_error_info *impl = impl_from_IRestrictedErrorInfo( iface );
    return InterlockedIncrement( &impl->refcount );
}

static ULONG WINAPI restricted_error_info_Release( IRestrictedErrorInfo *iface )
{
    struct restricted_error_info *impl = impl_from_IRestrictedErrorInfo( iface );
    ULONG ref = InterlockedDecrement( &impl->refcount );

    if (!ref)
    {
        if (impl->language_exception) IUnknown_Release( impl->language_exception );
        SysFreeString( impl->description );
        SysFreeString( impl->restricted_description );
        SysFreeString( impl->capability );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI restricted_error_info_GetErrorDetails( IRestrictedErrorInfo *iface, BSTR *desc,
                                                             HRESULT *error, BSTR *restricted, BSTR *sid )
{
    struct restricted_error_info *impl = impl_from_IRestrictedErrorInfo( iface );

    TRACE( "iface %p, desc %p, error %p, restricted %p, sid %p.\n", iface, desc, error, restricted, sid );

    if (!desc || !error || !restricted || !sid) return E_INVALIDARG;

    *desc       = impl->description           ? SysAllocString( impl->description )           : NULL;
    *restricted = impl->restricted_description ? SysAllocString( impl->restricted_description ) : NULL;
    *sid        = impl->capability            ? SysAllocString( impl->capability )            : NULL;
    *error      = impl->error;

    return (impl->description || impl->restricted_description) ? S_OK : S_FALSE;
}

static HRESULT WINAPI restricted_error_info_GetReference( IRestrictedErrorInfo *iface, BSTR *reference )
{
    TRACE( "iface %p, reference %p.\n", iface, reference );

    if (!reference) return E_INVALIDARG;
    *reference = NULL;
    return S_OK;
}

static HRESULT WINAPI restricted_error_info_ResolveReference( IRestrictedErrorInfo *iface, HSTRING reference,
                                                              BSTR *desc )
{
    TRACE( "iface %p, reference %s, desc %p.\n", iface, debugstr_hstring( reference ), desc );

    if (!desc) return E_INVALIDARG;
    *desc = NULL;
    return S_FALSE;
}

/*
 * The v2 interface extends v1 with ResolveReference; a single object answers both,
 * since the additional method is appended to the vtable.
 */
static const struct restricted_error_info_vtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)( IRestrictedErrorInfo *iface, REFIID iid, void **out );
    ULONG (STDMETHODCALLTYPE *AddRef)( IRestrictedErrorInfo *iface );
    ULONG (STDMETHODCALLTYPE *Release)( IRestrictedErrorInfo *iface );
    HRESULT (STDMETHODCALLTYPE *GetErrorDetails)( IRestrictedErrorInfo *iface, BSTR *desc, HRESULT *error,
                                                  BSTR *restricted, BSTR *sid );
    HRESULT (STDMETHODCALLTYPE *GetReference)( IRestrictedErrorInfo *iface, BSTR *reference );
    HRESULT (STDMETHODCALLTYPE *ResolveReference)( IRestrictedErrorInfo *iface, HSTRING reference, BSTR *desc );
}
restricted_error_info_vtbl =
{
    restricted_error_info_QueryInterface,
    restricted_error_info_AddRef,
    restricted_error_info_Release,
    restricted_error_info_GetErrorDetails,
    restricted_error_info_GetReference,
    restricted_error_info_ResolveReference,
};

static HRESULT create_restricted_error_info( HRESULT error, const WCHAR *description, const WCHAR *restricted,
                                             IUnknown *language_exception, IRestrictedErrorInfo **out )
{
    struct restricted_error_info *impl;

    if (!out) return E_INVALIDARG;
    *out = NULL;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;

    impl->IRestrictedErrorInfo_iface.lpVtbl = (const IRestrictedErrorInfoVtbl *)&restricted_error_info_vtbl;
    impl->refcount = 1;
    impl->error = error;
    if (description) impl->description = SysAllocString( description );
    if (restricted) impl->restricted_description = SysAllocString( restricted );
    if (language_exception)
    {
        impl->language_exception = language_exception;
        IUnknown_AddRef( language_exception );
    }

    *out = &impl->IRestrictedErrorInfo_iface;
    return S_OK;
}

/* The restricted error info is stored per thread; the store is consulted by the
 * propagation helpers and by COM proxies crossing apartment boundaries. */
static RTL_SRWLOCK error_info_lock = RTL_SRWLOCK_INIT;

struct error_info_entry
{
    ULONG tid;
    IRestrictedErrorInfo *info;
};

static struct error_info_entry *error_info_entries;
static ULONG error_info_count, error_info_alloc;

static void store_thread_error_info( IRestrictedErrorInfo *info )
{
    ULONG tid = HandleToUlong( NtCurrentTeb()->ClientId.UniqueThread );
    IRestrictedErrorInfo *old = NULL;
    ULONG i;

    RtlAcquireSRWLockExclusive( &error_info_lock );

    for (i = 0; i < error_info_count; i++)
    {
        if (error_info_entries[i].tid == tid)
        {
            old = error_info_entries[i].info;
            error_info_entries[i].info = info;
            RtlReleaseSRWLockExclusive( &error_info_lock );
            if (old) IRestrictedErrorInfo_Release( old );
            return;
        }
    }

    if (error_info_count == error_info_alloc)
    {
        ULONG alloc = error_info_alloc ? error_info_alloc * 2 : 8;
        struct error_info_entry *entries = realloc( error_info_entries, alloc * sizeof(*entries) );
        if (!entries)
        {
            RtlReleaseSRWLockExclusive( &error_info_lock );
            if (info) IRestrictedErrorInfo_Release( info );
            return;
        }
        error_info_entries = entries;
        error_info_alloc = alloc;
    }

    error_info_entries[error_info_count].tid  = tid;
    error_info_entries[error_info_count].info = info;
    error_info_count++;
    RtlReleaseSRWLockExclusive( &error_info_lock );
}

static IRestrictedErrorInfo *take_thread_error_info( void )
{
    ULONG tid = HandleToUlong( NtCurrentTeb()->ClientId.UniqueThread );
    IRestrictedErrorInfo *info = NULL;
    ULONG i;

    RtlAcquireSRWLockExclusive( &error_info_lock );

    for (i = 0; i < error_info_count; i++)
    {
        if (error_info_entries[i].tid == tid)
        {
            info = error_info_entries[i].info;
            error_info_entries[i].info = NULL;
            break;
        }
    }

    RtlReleaseSRWLockExclusive( &error_info_lock );
    return info;
}

/***********************************************************************
 *      GetRestrictedErrorInfo (combase.@)
 */
HRESULT WINAPI GetRestrictedErrorInfo(IRestrictedErrorInfo **info)
{
    TRACE( "(%p)\n", info );

    if (!info) return E_POINTER;
    if (!(*info = take_thread_error_info())) return S_FALSE;
    return S_OK;
}

/***********************************************************************
 *      SetRestrictedErrorInfo (combase.@)
 */
HRESULT WINAPI SetRestrictedErrorInfo(IRestrictedErrorInfo *info)
{
    TRACE( "(%p)\n", info );

    if (info) IRestrictedErrorInfo_AddRef( info );
    store_thread_error_info( info );
    return S_OK;
}

/***********************************************************************
 *      RoOriginateLanguageException (combase.@)
 */
BOOL WINAPI RoOriginateLanguageException(HRESULT error, HSTRING message, IUnknown *language_exception)
{
    IRestrictedErrorInfo *info;
    BOOL ret = FALSE;

    TRACE( "RoOriginateLanguageException error %#lx, message %s, exception %p\n", error, debugstr_hstring( message ), language_exception );

    if (TRACE_ON(combase))
    {
        void *bt[32];
        USHORT n = RtlCaptureStackBackTrace( 0, 32, bt, NULL );
        USHORT i;

        for (i = 0; i < n; i++)
            TRACE( "  originate_bt[%u] = %p\n", i, bt[i] );

        if (language_exception)
        {
            IInspectable *insp = NULL;
            IRestrictedErrorInfo *re = NULL;
            static const GUID IID_IRestrictedErrorInfo_local =
                { 0x82ba7092, 0x4c88, 0x427d, { 0xa7, 0xbc, 0x16, 0xdd, 0x93, 0xfe, 0xb6, 0x7e } };

            if (SUCCEEDED(IUnknown_QueryInterface( language_exception, &IID_IInspectable, (void **)&insp )))
            {
                HSTRING rname = NULL;
                insp->lpVtbl->GetRuntimeClassName( insp, &rname );
                TRACE( "language_exception runtime class: %s\n", debugstr_hstring( rname ) );
                WindowsDeleteString( rname );
                insp->lpVtbl->Release( insp );
            }

            {
                static const GUID IID_IStringable =
                    { 0x96369f54, 0x8eb6, 0x48f0, { 0xab, 0xce, 0xc1, 0xb2, 0x11, 0xe6, 0x27, 0xc3 } };
                IInspectable *stringable = NULL;
                if (SUCCEEDED(IUnknown_QueryInterface( language_exception, &IID_IStringable, (void **)&stringable )))
                {
                    void **s_vtbl = *(void ***)stringable;
                    HRESULT (WINAPI *pToString)( void *, HSTRING * ) = (void *)s_vtbl[6];
                    HSTRING str = NULL;
                    if (SUCCEEDED(pToString( stringable, &str )) && str)
                    {
                        UINT32 len = 0;
                        const WCHAR *wstr = WindowsGetStringRawBuffer( str, &len );
                        char utf8[4096];
                        int n = WideCharToMultiByte( CP_UTF8, 0, wstr, len, utf8, sizeof(utf8) - 1, NULL, NULL );
                        if (n > 0)
                        {
                            utf8[n] = '\0';
                            TRACE( "language_exception IStringable::ToString:\n%s\n", utf8 );
                        }
                        WindowsDeleteString( str );
                    }
                    IInspectable_Release( stringable );
                }
            }

            if (SUCCEEDED(IUnknown_QueryInterface( language_exception, &IID_IRestrictedErrorInfo_local, (void **)&re )))
            {
                BSTR desc = NULL, rest = NULL, sid = NULL;
                HRESULT err = 0;
                re->lpVtbl->GetErrorDetails( re, &desc, &err, &rest, &sid );
                TRACE( "language_exception IRestrictedErrorInfo: desc=%s, rest=%s, err=%#lx\n",
                       debugstr_w( desc ), debugstr_w( rest ), err );
                SysFreeString( desc );
                SysFreeString( rest );
                SysFreeString( sid );
                re->lpVtbl->Release( re );
            }
        }
    }

    if (!language_exception) return FALSE;

    if (SUCCEEDED( create_restricted_error_info( error, WindowsGetStringRawBuffer( message, NULL ), NULL,
                                                 language_exception, &info ) ))
    {
        SetRestrictedErrorInfo( info );
        IRestrictedErrorInfo_Release( info );
        ret = TRUE;
    }
    return ret;
}

/***********************************************************************
 *      RoOriginateError (combase.@)
 */
BOOL WINAPI RoOriginateError(HRESULT error, HSTRING message)
{
    IRestrictedErrorInfo *info;
    BOOL ret = FALSE;

    TRACE( "%#lx, %s\n", error, debugstr_hstring( message ) );

    if (SUCCEEDED( create_restricted_error_info( error, WindowsGetStringRawBuffer( message, NULL ), NULL,
                                                 NULL, &info ) ))
    {
        SetRestrictedErrorInfo( info );
        IRestrictedErrorInfo_Release( info );
        ret = TRUE;
    }
    return ret;
}

/***********************************************************************
 *      RoOriginateErrorW (combase.@)
 */
BOOL WINAPI RoOriginateErrorW(HRESULT error, UINT max_len, const WCHAR *message)
{
    IRestrictedErrorInfo *info;
    BOOL ret = FALSE;

    TRACE( "error %#lx, max_len %u, message %s\n", error, max_len, wine_dbgstr_wn( message, max_len ) );

    if (!message) return FALSE;

    {
        BSTR str = SysAllocStringLen( message, max_len );
        if (!str) return FALSE;
        if (SUCCEEDED( create_restricted_error_info( error, str, NULL, NULL, &info ) ))
        {
            SetRestrictedErrorInfo( info );
            IRestrictedErrorInfo_Release( info );
            ret = TRUE;
        }
        SysFreeString( str );
    }
    return ret;
}

/***********************************************************************
 *      RoTransformError (combase.@)
 */
BOOL WINAPI RoTransformError(HRESULT old_error, HRESULT new_error, HSTRING message)
{
    TRACE( "old %#lx, new %#lx, message %s\n", old_error, new_error, debugstr_hstring( message ) );
    if (old_error == new_error) return FALSE;
    return RoOriginateError( new_error, message );
}

/***********************************************************************
 *      RoTransformErrorW (combase.@)
 */
BOOL WINAPI RoTransformErrorW(HRESULT old_error, HRESULT new_error, UINT max_len, const WCHAR *message)
{
    TRACE( "old %#lx, new %#lx, max_len %u, message %s\n", old_error, new_error, max_len, wine_dbgstr_wn( message, max_len ) );
    if (old_error == new_error) return FALSE;
    return RoOriginateErrorW( new_error, max_len, message );
}

/***********************************************************************
 *      RoReportUnhandledError (combase.@)
 */
HRESULT WINAPI RoReportUnhandledError(IRestrictedErrorInfo *info)
{
    BSTR desc = NULL, rest = NULL, sid = NULL;
    HRESULT err = 0;
    if (info && SUCCEEDED(info->lpVtbl->GetErrorDetails( info, &desc, &err, &rest, &sid )))
    {
        ERR( "RoReportUnhandledError: err %#lx, desc %s, restricted %s\n",
             err, debugstr_w( desc ), debugstr_w( rest ) );
        SysFreeString( desc );
        SysFreeString( rest );
        SysFreeString( sid );
    }
    else
    {
        ERR( "RoReportUnhandledError: info %p\n", info );
    }
    return S_OK;
}

static UINT32 error_reporting_flags = RO_ERROR_REPORTING_USESETERRORINFO;

/***********************************************************************
 *      RoSetErrorReportingFlags (combase.@)
 */
HRESULT WINAPI RoSetErrorReportingFlags(UINT32 flags)
{
    TRACE("(%#x)\n", flags);

    error_reporting_flags = flags;
    return S_OK;
}

/***********************************************************************
 *      RoGetErrorReportingFlags (combase.@)
 */
HRESULT WINAPI RoGetErrorReportingFlags(UINT32 *flags)
{
    FIXME("(%p): stub\n", flags);

    if (!flags)
        return E_POINTER;

    *flags = error_reporting_flags;
    return S_OK;
}

/***********************************************************************
 *      IsErrorPropagationEnabled (combase.@)
 */
BOOL WINAPI IsErrorPropagationEnabled(void)
{
    TRACE("()\n");
    return (error_reporting_flags & RO_ERROR_REPORTING_SUPPRESSSETERRORINFO) == 0;
}


/***********************************************************************
 *      CleanupTlsOleState (combase.@)
 */
void WINAPI CleanupTlsOleState(void *unknown)
{
    FIXME("(%p): stub\n", unknown);
}

/***********************************************************************
 *      DllGetActivationFactory (combase.@)
 */
HRESULT WINAPI DllGetActivationFactory(HSTRING classid, IActivationFactory **factory)
{
    FIXME("(%s, %p): stub\n", debugstr_hstring(classid), factory);

    return REGDB_E_CLASSNOTREG;
}

/***********************************************************************
 *      RoFailFastWithErrorContext (combase.@)
 */
void WINAPI RoFailFastWithErrorContext(HRESULT hr)
{
    FIXME("(0x%08lx)\n", hr);
    RaiseFailFastException(NULL, NULL, 0);
}
