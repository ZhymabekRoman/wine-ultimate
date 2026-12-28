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
#include "objbase.h"
#include "winternl.h"
#include "appmodel.h"

#include "combase_private.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(combase);

static BOOL manifest_key_build(WCHAR *dst, SIZE_T cch, const WCHAR *prefix, const WCHAR *name)
{
    SIZE_T lp = 0, ln = 0, i;
    const WCHAR *p;

    for (p = prefix; *p; p++) lp++;
    for (p = name; *p; p++) ln++;
    if (!(lp + ln) || lp + ln >= cch) return FALSE;
    for (p = prefix, i = 0; p[i]; i++) dst[i] = p[i];
    for (p = name; *p; p++) dst[lp++] = *p;
    dst[lp] = 0;
    return TRUE;
}

struct activatable_class_data
{
    ULONG size;
    DWORD unk;
    DWORD module_len;
    DWORD module_offset;
    DWORD threading_model;
};

/*
 * WINE_ENABLE_DATAEXCHANGE=1 opts a process into the builtin
 * windows.applicationmodel.dataexchange.dll for the
 * Windows.ApplicationModel.DataTransfer.* namespace.  Default off:
 * Chromium/WebView2 children (msedgewebview2, network utility) activate
 * DataTransfer classes and tolerate REGDB_E_CLASSNOTREG (they fall back to
 * their own clipboard paths); a partial builtin answers them a live factory
 * and the msedge.dll+0x2d2e44c CHECK fires (gate60: browser gone at t100,
 * gate59 with the same binaries was green -- the registry seeds of the p54
 * wave are the only delta).  Store scenarios opt in; WP1.11 env-gate
 * convention.
 */
static BOOL dataexchange_enabled( void )
{
    static int cached = -1;
    if (cached < 0)
    {
        const char *v = getenv( "WINE_ENABLE_DATAEXCHANGE" );
        cached = (v && v[0] && v[0] != '0');
    }
    return cached;
}

/* Reads one hive's ActivatableClassId\<class>\DllPath seed (the packaged prefix's own
 * answer: an absolute path, REG_SZ / REG_EXPAND_SZ, to the module that exports the
 * class's DllGetActivationFactory).  Answers S_OK with a heap copy of the expanded
 * path, S_FALSE when the hive names no module for the class. */
HRESULT read_seed_dllpath( HKEY root, const WCHAR *classid, WCHAR **out )
{
    static const WCHAR runtime_key[] = L"Software\\Microsoft\\WindowsRuntime\\ActivatableClassId";
    HKEY hkey_root, hkey_class;
    WCHAR *buf;
    DWORD type, size;

    if (RegOpenKeyExW( root, runtime_key, 0, KEY_READ, &hkey_root )) return S_FALSE;
    if (RegOpenKeyExW( hkey_root, classid, 0, KEY_READ, &hkey_class ))
    {
        RegCloseKey( hkey_root );
        return S_FALSE;
    }
    RegCloseKey( hkey_root );
    if (RegQueryValueExW( hkey_class, L"DllPath", NULL, &type, NULL, &size )
            || (type != REG_SZ && type != REG_EXPAND_SZ) || size <= sizeof( WCHAR )
            || !(buf = malloc( size )))
    {
        RegCloseKey( hkey_class );
        return S_FALSE;
    }
    if (RegQueryValueExW( hkey_class, L"DllPath", NULL, NULL, (BYTE *)buf, &size ))
    {
        RegCloseKey( hkey_class );
        free( buf );
        return S_FALSE;
    }
    RegCloseKey( hkey_class );

    if (type == REG_EXPAND_SZ)
    {
        DWORD len = ExpandEnvironmentStringsW( buf, NULL, 0 );
        WCHAR *expanded = len ? malloc( len * sizeof( WCHAR )) : NULL;
        if (expanded && ExpandEnvironmentStringsW( buf, expanded, len ))
        {
            free( buf );
            buf = expanded;
        }
        else free( expanded );
    }
    *out = buf;
    return S_OK;
}

/* The prefix's own module for an activatable class, per-user hive over machine hive
 * (the dual-hive view class_is_agile and server_clsid_from_classid use). */
static HRESULT seed_dllpath_from_classid( const WCHAR *classid, WCHAR **out )
{
    if (SUCCEEDED( read_seed_dllpath( HKEY_CURRENT_USER, classid, out )))
    {
        TRACE("seed hit HKCU %s -> %s\n", debugstr_w(classid), debugstr_w(*out));
        return S_OK;
    }
    *out = NULL;
    return read_seed_dllpath( HKEY_LOCAL_MACHINE, classid, out );
}

/*
 * O(1) FNV-1a cache for get_library_for_classid, protected by RTL_SRWLOCK
 * (shared read on lookup, exclusive write on miss).  Pre-seeded with the
 * exact-match static WinRT/WinUI3 class routes so hot activation/metadata
 * lookups avoid linear wcscmp chains, HKCU/HKLM registry opens, and
 * side-by-side LoadLibraryW probes.
 */
#define CLASS_LIB_CACHE_SIZE 512

struct class_lib_entry
{
    struct class_lib_entry *next;
    WCHAR *classid;
    WCHAR *library;   /* NULL when server class or negative cache */
    HRESULT hr;
};

static RTL_SRWLOCK class_lib_cache_lock = RTL_SRWLOCK_INIT;
static INIT_ONCE class_lib_cache_once = INIT_ONCE_STATIC_INIT;
static struct class_lib_entry *class_lib_cache[CLASS_LIB_CACHE_SIZE];
static BOOL g_defer_xaml;
static BOOL g_native_winui3_xaml;

static UINT32 class_lib_hash( const WCHAR *s )
{
    UINT32 h = 2166136261u;
    for (; *s; s++)
    {
        h ^= (UINT32)*s;
        h *= 16777619u;
    }
    return h;
}

static BOOL class_lib_has_locked( const WCHAR *classid )
{
    struct class_lib_entry *e;
    for (e = class_lib_cache[class_lib_hash( classid ) & (CLASS_LIB_CACHE_SIZE - 1)];
         e; e = e->next)
    {
        if (!wcscmp( e->classid, classid )) return TRUE;
    }
    return FALSE;
}

static void class_lib_insert_locked( const WCHAR *classid, const WCHAR *library, HRESULT hr )
{
    UINT32 bucket = class_lib_hash( classid ) & (CLASS_LIB_CACHE_SIZE - 1);
    struct class_lib_entry *e;

    for (e = class_lib_cache[bucket]; e; e = e->next)
        if (!wcscmp( e->classid, classid )) return;

    if (!(e = malloc( sizeof(*e) ))) return;
    e->classid = wcsdup( classid );
    e->library = library ? wcsdup( library ) : NULL;
    if (!e->classid || (library && !e->library))
    {
        free( e->classid );
        free( e->library );
        free( e );
        return;
    }
    e->hr = hr;
    e->next = class_lib_cache[bucket];
    class_lib_cache[bucket] = e;
}

static void scan_appx_manifest_file( const WCHAR *dir )
{
    WCHAR manifest_path[MAX_PATH], dll_path[MAX_PATH];
    HANDLE hfile;
    LARGE_INTEGER file_size;
    char *buf, *p, *end;
    DWORD bytes_read = 0, dir_len;

    if (!dir || !dir[0]) return;
    dir_len = wcslen( dir );
    while (dir_len > 0 && (dir[dir_len - 1] == '\\' || dir[dir_len - 1] == '/'))
        dir_len--;
    if (dir_len + 18 >= MAX_PATH) return;

    memcpy( manifest_path, dir, dir_len * sizeof(WCHAR) );
    wcscpy( manifest_path + dir_len, L"\\AppxManifest.xml" );

    hfile = CreateFileW( manifest_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
    if (hfile == INVALID_HANDLE_VALUE) return;

    if (!GetFileSizeEx( hfile, &file_size ) || file_size.QuadPart <= 0 || file_size.QuadPart > 8 * 1024 * 1024)
    {
        CloseHandle( hfile );
        return;
    }

    buf = malloc( (size_t)file_size.QuadPart + 1 );
    if (!buf || !ReadFile( hfile, buf, (DWORD)file_size.QuadPart, &bytes_read, NULL ))
    {
        free( buf );
        CloseHandle( hfile );
        return;
    }
    CloseHandle( hfile );
    buf[bytes_read] = '\0';

    /* WinUI 2.x UWP framework packages (Microsoft.UI.Xaml.2.*) use the UWP
     * Windows.UI.Xaml ABI and are binary-incompatible with WinAppSDK 2.x /
     * WinUI 3 processes; skip them when scanning PATH for a WinUI 3 app. */
    if (g_defer_xaml &&
        (strstr( buf, "Name=\"Microsoft.UI.Xaml.2." ) || strstr( buf, "Name='Microsoft.UI.Xaml.2." )))
    {
        free( buf );
        return;
    }

    TRACE("Scanning AppxManifest %s (%lu bytes)\n", debugstr_w(manifest_path), bytes_read);

    p = buf;
    end = buf + bytes_read;
    while (p < end)
    {
        char *srv = strstr( p, "<InProcessServer" );
        char *srv_end, *path_start, *path_end, *cur;
        WCHAR rel_path[MAX_PATH];
        int rel_len;

        if (!srv) break;
        srv_end = strstr( srv, "</InProcessServer>" );
        if (!srv_end) break;

        path_start = strstr( srv, "<Path>" );
        if (path_start && path_start < srv_end)
        {
            path_start += 6;
            path_end = strstr( path_start, "</Path>" );
            if (path_end && path_end < srv_end)
            {
                while (path_start < path_end && (*path_start == ' ' || *path_start == '\t' || *path_start == '\r' || *path_start == '\n'))
                    path_start++;
                while (path_end > path_start && (path_end[-1] == ' ' || path_end[-1] == '\t' || path_end[-1] == '\r' || path_end[-1] == '\n'))
                    path_end--;

                rel_len = MultiByteToWideChar( CP_UTF8, 0, path_start, (int)(path_end - path_start), rel_path, MAX_PATH - 1 );
                if (rel_len > 0)
                {
                    rel_path[rel_len] = 0;
                    {
                        const WCHAR *rp;
                        BOOL absolute = FALSE;
                        for (rp = rel_path; *rp; rp++)
                            if (*rp == ':') { absolute = TRUE; break; }
                        if (absolute || rel_path[0] == '\\' || rel_path[0] == '/')
                        {
                            wcscpy( dll_path, rel_path );
                        }
                        else if (dir_len + 1 + rel_len < MAX_PATH)
                        {
                            memcpy( dll_path, dir, dir_len * sizeof(WCHAR) );
                            dll_path[dir_len] = '\\';
                            wcscpy( dll_path + dir_len + 1, rel_path );
                        }
                        else
                        {
                            dll_path[0] = 0;
                        }
                    }

                    if (dll_path[0])
                    {
                        cur = srv;
                        while (cur < srv_end)
                        {
                            char *ac = strstr( cur, "ActivatableClassId=" );
                            char quote, *q_end;
                            WCHAR classid_w[256];
                            int clen;

                            if (!ac || ac >= srv_end) break;
                            ac += 19;
                            if (ac >= srv_end || (*ac != '"' && *ac != '\'')) { cur = ac; continue; }
                            quote = *ac++;
                            q_end = memchr( ac, quote, srv_end - ac );
                            if (!q_end) break;

                            clen = MultiByteToWideChar( CP_UTF8, 0, ac, (int)(q_end - ac), classid_w, ARRAY_SIZE(classid_w) - 1 );
                            if (clen > 0)
                            {
                                classid_w[clen] = 0;
                                class_lib_insert_locked( classid_w, dll_path, S_OK );
                            }
                            cur = q_end + 1;
                        }
                    }
                }
            }
        }
        p = srv_end + 18;
    }

    free( buf );
}

static void scan_appx_env_paths_locked( const WCHAR *env_name )
{
    DWORD len = GetEnvironmentVariableW( env_name, NULL, 0 );
    WCHAR *val, *tok, *next;

    if (!len) return;
    if (!(val = malloc( len * sizeof(WCHAR) ))) return;
    if (GetEnvironmentVariableW( env_name, val, len ))
    {
        tok = val;
        while (tok && *tok)
        {
            next = tok;
            while (*next && *next != ';') next++;
            if (*next) *next++ = 0;
            else next = NULL;
            if (*tok) scan_appx_manifest_file( tok );
            tok = next;
        }
    }
    free( val );
}

static BOOL read_reg_sz_any_root( const WCHAR *subkey, const WCHAR *value, WCHAR *out, DWORD out_chars )
{
    static const HKEY roots[2] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    DWORD r;

    for (r = 0; r < ARRAY_SIZE(roots); r++)
    {
        HKEY hkey;
        if (!RegOpenKeyExW( roots[r], subkey, 0, KEY_READ, &hkey ))
        {
            DWORD type = 0, cb = out_chars * sizeof(WCHAR);
            LSTATUS st = RegQueryValueExW( hkey, value, NULL, &type, (BYTE *)out, &cb );
            RegCloseKey( hkey );
            if (!st && (type == REG_SZ || type == REG_EXPAND_SZ) && out[0])
            {
                out[out_chars - 1] = 0;
                return TRUE;
            }
        }
    }
    return FALSE;
}

static void scan_appmodel_pkg_dir_locked( const WCHAR *pkg_full_name )
{
    WCHAR key[512], path[MAX_PATH];

    if (!pkg_full_name || !pkg_full_name[0]) return;
    if (!manifest_key_build( key, ARRAY_SIZE(key),
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\", pkg_full_name ))
        return;

    if (read_reg_sz_any_root( key, L"PackagePath", path, ARRAY_SIZE(path) )
            || read_reg_sz_any_root( key, L"PackageRootPath", path, ARRAY_SIZE(path) ))
        scan_appx_manifest_file( path );
}

static void scan_appmodel_registered_paths_locked( void )
{
    static const HKEY roots[2] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    WCHAR exe_buf[MAX_PATH], key[512], pkg_full[256], pkg_path[MAX_PATH];
    const WCHAR *base;
    DWORD len, r;

    len = GetModuleFileNameW( NULL, exe_buf, ARRAY_SIZE(exe_buf) );
    if (!len || len >= ARRAY_SIZE(exe_buf)) return;
    base = wcsrchr( exe_buf, '\\' );
    base = base ? base + 1 : exe_buf;

    if (!manifest_key_build( key, ARRAY_SIZE(key),
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Exes\\", base ))
        return;

    if (read_reg_sz_any_root( key, L"PackagePath", pkg_path, ARRAY_SIZE(pkg_path) ))
        scan_appx_manifest_file( pkg_path );

    if (!read_reg_sz_any_root( key, L"PackageFullName", pkg_full, ARRAY_SIZE(pkg_full) ))
        return;

    scan_appmodel_pkg_dir_locked( pkg_full );

    if (!manifest_key_build( key, ARRAY_SIZE(key),
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\", pkg_full ))
        return;

    for (r = 0; r < ARRAY_SIZE(roots); r++)
    {
        HKEY hpkg, hdeps;
        if (RegOpenKeyExW( roots[r], key, 0, KEY_READ, &hpkg ))
            continue;

        {
            WCHAR multi[4096];
            DWORD type = 0, cb = sizeof(multi);
            if (!RegQueryValueExW( hpkg, L"Dependencies", NULL, &type, (BYTE *)multi, &cb )
                    && type == REG_MULTI_SZ)
            {
                const WCHAR *p = multi;
                while (*p)
                {
                    scan_appmodel_pkg_dir_locked( p );
                    p += wcslen( p ) + 1;
                }
            }
        }

        if (!RegOpenKeyExW( hpkg, L"Dependencies", 0, KEY_READ, &hdeps ))
        {
            WCHAR sub[128], dep_full[256];
            DWORD idx;
            for (idx = 0; ; idx++)
            {
                DWORD sub_len = ARRAY_SIZE(sub);
                HKEY hsub;
                if (RegEnumKeyExW( hdeps, idx, sub, &sub_len, NULL, NULL, NULL, NULL ))
                    break;
                if (!RegOpenKeyExW( hdeps, sub, 0, KEY_READ, &hsub ))
                {
                    DWORD type = 0, cb = sizeof(dep_full);
                    if (!RegQueryValueExW( hsub, L"FullName", NULL, &type, (BYTE *)dep_full, &cb )
                            && (type == REG_SZ || type == REG_EXPAND_SZ) && dep_full[0])
                    {
                        dep_full[ARRAY_SIZE(dep_full) - 1] = 0;
                        scan_appmodel_pkg_dir_locked( dep_full );
                    }
                    RegCloseKey( hsub );
                }
            }
            RegCloseKey( hdeps );
        }
        RegCloseKey( hpkg );
    }
}

static void scan_current_package_paths_locked( void )
{
    BYTE info_buf[8192], *heap_buf = NULL;
    UINT32 sz = sizeof(info_buf), cnt = 0, i;
    PACKAGE_INFO *info = (PACKAGE_INFO *)info_buf;
    LONG ret;

    ret = GetCurrentPackageInfo( 0, &sz, info_buf, &cnt );
    if (ret == ERROR_INSUFFICIENT_BUFFER && (heap_buf = malloc( sz )))
    {
        info = (PACKAGE_INFO *)heap_buf;
        ret = GetCurrentPackageInfo( 0, &sz, heap_buf, &cnt );
    }
    if (ret == ERROR_SUCCESS)
    {
        for (i = 0; i < cnt; i++)
            if (info[i].path && info[i].path[0])
                scan_appx_manifest_file( info[i].path );
    }
    free( heap_buf );
}

/* True for the WinUI XAML surface (Microsoft.UI.Xaml and Microsoft.UI.Xaml.*),
 * the class family a WinUI 3 app re-implements in its own Microsoft.UI.Xaml.dll
 * and a WinUI 2.8 app leaves on Wine's UWP windows.ui.xaml.dll.  Used to order
 * the cache seed below.  Microsoft.UI.Dispatching.* (DispatcherQueue) is not
 * part of it, so it keeps its coremessaging.dll route. */
static BOOL is_microsoft_ui_xaml_class( const WCHAR *classid )
{
    static const WCHAR prefix[] = L"Microsoft.UI.Xaml";
    static const WCHAR disp_prefix[] = L"Microsoft.UI.Dispatching.";
    return !wcsncmp( classid, prefix, ARRAY_SIZE( prefix ) - 1 ) ||
           !wcsncmp( classid, disp_prefix, ARRAY_SIZE( disp_prefix ) - 1 ) ||
           !wcscmp( classid, L"Microsoft.UI.ColorHelper" );
}

/* WinAppSDK 2.x apps declare Microsoft.WindowsAppRuntime.2+ dependencies and
 * require their manifest's own Microsoft.UI.Xaml.dll to win over Wine's
 * UWP windows.ui.xaml.dll. WinAppSDK 1.x apps rely on Wine's builtin XAML
 * stack for Microsoft.UI.Xaml.* routes. */
static BOOL manifest_declares_winappsdk2( const WCHAR *dir )
{
    WCHAR manifest_path[MAX_PATH];
    HANDLE hfile;
    LARGE_INTEGER file_size;
    char *buf;
    DWORD bytes_read = 0, dir_len;
    BOOL found = FALSE;
    const char *p;

    if (!dir || !dir[0]) return FALSE;
    dir_len = wcslen( dir );
    while (dir_len > 0 && (dir[dir_len - 1] == '\\' || dir[dir_len - 1] == '/'))
        dir_len--;
    if (dir_len + 18 >= MAX_PATH) return FALSE;
    memcpy( manifest_path, dir, dir_len * sizeof(WCHAR) );
    wcscpy( manifest_path + dir_len, L"\\AppxManifest.xml" );

    hfile = CreateFileW( manifest_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
    if (hfile == INVALID_HANDLE_VALUE) return FALSE;
    if (GetFileSizeEx( hfile, &file_size ) && file_size.QuadPart > 0 && file_size.QuadPart <= 8 * 1024 * 1024)
    {
        if ((buf = malloc( (size_t)file_size.QuadPart + 1 )))
        {
            if (ReadFile( hfile, buf, (DWORD)file_size.QuadPart, &bytes_read, NULL ))
            {
                buf[bytes_read] = '\0';
                p = buf;
                while ((p = strstr( p, "Microsoft.WindowsAppRuntime." )))
                {
                    p += 28;
                    if (*p >= '2' && *p <= '9' && (p[1] == '.' || p[1] == '"' || p[1] == '\''))
                    {
                        found = TRUE;
                        break;
                    }
                }
            }
            free( buf );
        }
    }
    CloseHandle( hfile );
    return found;
}

static BOOL manifest_declares_winui2( const WCHAR *dir )
{
    WCHAR manifest_path[MAX_PATH];
    HANDLE hfile;
    LARGE_INTEGER file_size;
    char *buf;
    DWORD bytes_read = 0, dir_len;
    BOOL found = FALSE;

    if (!dir || !dir[0]) return FALSE;
    dir_len = wcslen( dir );
    while (dir_len > 0 && (dir[dir_len - 1] == '\\' || dir[dir_len - 1] == '/'))
        dir_len--;
    if (dir_len + 18 >= MAX_PATH) return FALSE;
    memcpy( manifest_path, dir, dir_len * sizeof(WCHAR) );
    wcscpy( manifest_path + dir_len, L"\\AppxManifest.xml" );

    hfile = CreateFileW( manifest_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
    if (hfile == INVALID_HANDLE_VALUE) return FALSE;
    if (GetFileSizeEx( hfile, &file_size ) && file_size.QuadPart > 0 && file_size.QuadPart <= 8 * 1024 * 1024)
    {
        if ((buf = malloc( (size_t)file_size.QuadPart + 1 )))
        {
            if (ReadFile( hfile, buf, (DWORD)file_size.QuadPart, &bytes_read, NULL ))
            {
                buf[bytes_read] = '\0';
                found = strstr( buf, "Microsoft.UI.Xaml.2." ) != NULL;
            }
            free( buf );
        }
    }
    CloseHandle( hfile );
    return found;
}

static BOOL keep_builtin_winui_xaml( void )
{
    WCHAR buf[MAX_PATH], *slash;
    DWORD len = GetModuleFileNameW( NULL, buf, ARRAY_SIZE(buf) );
    BYTE info_buf[8192], *heap_buf = NULL;
    UINT32 sz = sizeof(info_buf), cnt = 0, i;
    PACKAGE_INFO *info = (PACKAGE_INFO *)info_buf;
    LONG ret;
    BOOL has_winappsdk2 = FALSE;

    if (len && len < ARRAY_SIZE(buf))
    {
        if ((slash = wcsrchr( buf, '\\' )))
        {
            *slash = 0;
            if (manifest_declares_winui2( buf )) return TRUE;
            if (manifest_declares_winappsdk2( buf )) has_winappsdk2 = TRUE;
        }
    }
    ret = GetCurrentPackageInfo( 0, &sz, info_buf, &cnt );
    if (ret == ERROR_INSUFFICIENT_BUFFER && (heap_buf = malloc( sz )))
    {
        info = (PACKAGE_INFO *)heap_buf;
        ret = GetCurrentPackageInfo( 0, &sz, heap_buf, &cnt );
    }
    if (ret == ERROR_SUCCESS)
    {
        for (i = 0; i < cnt; i++)
        {
            if (info[i].packageFullName && wcsstr( info[i].packageFullName, L"Microsoft.UI.Xaml.2." ))
            {
                free( heap_buf );
                return TRUE;
            }
            if (info[i].path && manifest_declares_winui2( info[i].path ))
            {
                free( heap_buf );
                return TRUE;
            }
            if (info[i].packageFullName)
            {
                const WCHAR *p = wcsstr( info[i].packageFullName, L"Microsoft.WindowsAppRuntime." );
                if (p && p[28] >= '2' && p[28] <= '9' && p[29] == '.')
                    has_winappsdk2 = TRUE;
            }
            if (info[i].path && manifest_declares_winappsdk2( info[i].path ))
                has_winappsdk2 = TRUE;
        }
    }
    free( heap_buf );
    return !has_winappsdk2;
}

static void scan_exe_dir_manifest_locked( void )
{
    WCHAR exe_buf[MAX_PATH], *slash;
    DWORD len = GetModuleFileNameW( NULL, exe_buf, ARRAY_SIZE(exe_buf) );
    if (len && len < ARRAY_SIZE(exe_buf) && (slash = wcsrchr( exe_buf, '\\' )))
    {
        *slash = 0;
        scan_appx_manifest_file( exe_buf );
    }
}

static void cache_seed_winpath( void )
{
    scan_appx_env_paths_locked( L"WINEPATH" );
}

static void cache_seed_system_path( void )
{
    scan_appx_env_paths_locked( L"PATH" );
}

/* AppxManifest seed sources for the class library cache, in init order (all run
 * under the exclusive cache lock between the non-XAML and XAML exact-route passes).
 * The exe-dir-manifest stage is the exe-side manifest scan; sibling-module probes
 * of the running exe live in registry_missing_fallbacks[]. */
struct cache_seed_source
{
    const char *name;
    void (*scan)( void );
};

static const struct cache_seed_source cache_seed_sources[] =
{
    { "current-package",   scan_current_package_paths_locked },
    { "exe-dir-manifest",  scan_exe_dir_manifest_locked },
    { "winpath-env",       cache_seed_winpath },
    { "system-path-env",   cache_seed_system_path },
    { "appmodel-registry", scan_appmodel_registered_paths_locked },
};

static BOOL WINAPI init_class_lib_cache( INIT_ONCE *once, void *param, void **ctx )
{
    static const struct
    {
        const WCHAR *classid;
        const WCHAR *library;
    } static_exact_routes[] =
    {
        { L"FakeClass.ClassName",                                       L"windows.applicationmodel.resources.dll" },
        { L"Windows.System.MemoryManager",                              L"windows.applicationmodel.resources.core.dll" },
        { L"Windows.ApplicationModel.AppInstance",                      L"twinapi.appcore.dll" },
        { L"Windows.ApplicationModel.LimitedAccessFeatures",            L"windows.applicationmodel.dll" },
        { L"Microsoft.Windows.AppLifecycle.AppInstance",                L"twinapi.appcore.dll" },
        { L"Windows.ApplicationModel.StartupTask",                      L"twinapi.appcore.dll" },
        { L"Windows.UI.Xaml",                                           L"windows.ui.xaml.dll" },
        { L"Windows.UI.ColorHelper",                                    L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.ColorHelper",                                  L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml",                                         L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Application",                             L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Window",                                  L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.DispatcherTimer",                         L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Data.Binding",                            L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer", L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.PropertyMetadata",                        L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.DependencyProperty",                      L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Data.CollectionViewSource",               L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.PropertyPath",                            L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.SizeHelper",                              L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.ThicknessHelper",                         L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Settings.XamlOptionalChanges",            L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Media.MicaBackdrop",                      L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Printing.PrintDocument",                  L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.Frame",                          L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.DataTemplateSelector",           L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.Page",                           L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.Grid",                           L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.Canvas",                         L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.Panel",                          L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.Control",                        L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.FrameworkElement",                        L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.UIElement",                               L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Hosting.ElementCompositionPreview",       L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Content.ContentExternalOutputLink",            L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Media.CompositionTarget",                 L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Markup.XamlReader",                       L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.RoutedEventArgs",                         L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Media.SolidColorBrush",                   L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.StackPanel",                     L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.Border",                         L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.RowDefinition",                  L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.ColumnDefinition",               L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.RowDefinitionCollection",        L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.ColumnDefinitionCollection",     L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.ContentControl",                 L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.Image",                          L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.SwapChainPanel",                 L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.UserControl",                    L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.Button",                         L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.Primitives.Popup",               L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.TextBlock",                      L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Controls.Viewbox",                        L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Shapes.Rectangle",                        L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.Style",                                   L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.ResourceDictionary",                      L"windows.ui.xaml.dll" },
        { L"Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider", L"windows.ui.xaml.dll" },
        { L"Windows.UI.Composition.Compositor",                         L"windows.ui.composition.dll" },
        { L"Microsoft.UI.Composition.Compositor",                       L"dcompi.dll" },
        { L"Microsoft.UI.Composition.CompositionEasingFunction",        L"dcompi.dll" },
        { L"Microsoft.UI.Composition.CompositionEngine",                L"dcompi.dll" },
        { L"Windows.Storage.StorageFile",                               L"windows.storage.dll" },
        { L"Windows.Storage.StorageFolder",                             L"windows.storage.dll" },
        { L"Windows.Storage.FileIO",                                    L"windows.storage.dll" },
        { L"Windows.Storage.PathIO",                                    L"windows.storage.dll" },
        { L"Windows.System.Profile.EducationSettings",                  L"windows.system.profile.dll" },
        { L"Windows.Devices.Input.PenDevice",                           L"windows.devices.input.dll" },
        { L"Windows.Devices.Haptics.KnownSimpleHapticsControllerWaveforms",  L"windows.devices.haptics.dll" },
        { L"Windows.System.User",                                       L"windows.system.dll" },
        { L"Windows.Management.Policies.NamedPolicy",                   L"windows.system.dll" },
        { L"Windows.System.DispatcherQueue",                            L"coremessaging.dll" },
        { L"Windows.System.DispatcherQueueController",                  L"coremessaging.dll" },
        { L"Microsoft.UI.Dispatching.DispatcherQueue",                  L"coremessaging.dll" },
        { L"Microsoft.UI.Dispatching.DispatcherQueueController",        L"coremessaging.dll" },
    };
    size_t i;
    BOOL defer_xaml = !keep_builtin_winui_xaml();

    RtlAcquireSRWLockExclusive( &class_lib_cache_lock );
    g_defer_xaml = defer_xaml;

    /* class_lib_insert_locked() is first-writer-wins, so the insert order sets the
     * priority between a hard-coded route and the app's own AppxManifest
     * (InProcessServer).  Seed in three passes:
     *
     *   1. Non-XAML exact routes first (and Microsoft.UI.Xaml.* too when
     *      keep_builtin_winui_xaml() is TRUE, e.g. WhatsApp).
     *      Microsoft.UI.Dispatching.DispatcherQueue/Controller -> coremessaging.dll
     *      and the twinapi.appcore / windows.storage / dcompi routes keep their
     *      exact target even when the app manifest also declares the class.
     *   2. AppxManifest scan.  A WinUI 3 app (Paint, Microsoft.WindowsAppRuntime.2)
     *      declares Microsoft.UI.Xaml.Application / DependencyProperty / the controls
     *      in its AppxManifest, pointing at its own Microsoft.UI.Xaml.dll, so those
     *      classes now route to the app's WinUI 3 module instead of Wine's UWP
     *      windows.ui.xaml.dll (which made PaintUI.dll's DllMain fail 0x800703e6).
     *   3. Microsoft.UI.Xaml exact routes last.  A WinUI 2.8 app (Calculator, Clock,
     *      Store) declares only Microsoft.UI.Xaml.Controls.* in its manifest, so the
     *      Microsoft.UI.Xaml.Application/DependencyProperty/PropertyMetadata statics
     *      are not in the cache and fall back to windows.ui.xaml.dll, as before. */
    for (i = 0; i < ARRAY_SIZE(static_exact_routes); i++)
        if (!defer_xaml || !is_microsoft_ui_xaml_class( static_exact_routes[i].classid ))
            class_lib_insert_locked( static_exact_routes[i].classid, static_exact_routes[i].library, S_OK );

    for (i = 0; i < ARRAY_SIZE( cache_seed_sources ); i++)
        cache_seed_sources[i].scan();

    g_native_winui3_xaml = defer_xaml && class_lib_has_locked( L"Microsoft.UI.Xaml.Application" );

    if (defer_xaml)
        for (i = 0; i < ARRAY_SIZE(static_exact_routes); i++)
            if (is_microsoft_ui_xaml_class( static_exact_routes[i].classid ))
                class_lib_insert_locked( static_exact_routes[i].classid, static_exact_routes[i].library, S_OK );

    RtlReleaseSRWLockExclusive( &class_lib_cache_lock );
    return TRUE;
}

static BOOL class_lib_cache_lookup( const WCHAR *classid, WCHAR **out, HRESULT *hr_out )
{
    struct class_lib_entry *e;

    InitOnceExecuteOnce( &class_lib_cache_once, init_class_lib_cache, NULL, NULL );

    RtlAcquireSRWLockShared( &class_lib_cache_lock );
    for (e = class_lib_cache[class_lib_hash( classid ) & (CLASS_LIB_CACHE_SIZE - 1)];
         e; e = e->next)
    {
        if (!wcscmp( e->classid, classid ))
        {
            *out = e->library ? wcsdup( e->library ) : NULL;
            *hr_out = e->hr;
            RtlReleaseSRWLockShared( &class_lib_cache_lock );
            return TRUE;
        }
    }
    RtlReleaseSRWLockShared( &class_lib_cache_lock );
    return FALSE;
}

static void class_lib_cache_store( const WCHAR *classid, const WCHAR *library, HRESULT hr )
{
    RtlAcquireSRWLockExclusive( &class_lib_cache_lock );
    class_lib_insert_locked( classid, library, hr );
    RtlReleaseSRWLockExclusive( &class_lib_cache_lock );
}

/*
 * Data-driven activation routing table: every builtin namespace/exact-class rule
 * of get_library_for_classid in its original precedence order (first match wins).
 * PREFIX entries reproduce wcsncmp() with the historical explicit compare length
 * (prefix_len), EXACT entries wcscmp(); a PREFIX row may carry an exclude_prefix
 * veto (the DataTransfer rule skips the DragDrop sub-namespace).  Flags encode
 * the rule gates: CLASS_ROUTE_FLAG_DATAEXCHANGE requires WINE_ENABLE_DATAEXCHANGE
 * (dataexchange_enabled()), CLASS_ROUTE_FLAG_SEED_FIRST tries the prefix's
 * ActivatableClassId\DllPath seed before the builtin fallback library (the MRM
 * Core route serving IResourceManagerFactory).  Special-case routes (AppService,
 * Microsoft.Windows.ApplicationModel.Resources, WindowsIntegrityPolicy) are plain
 * table rows here.
 */
enum class_route_match
{
    CLASS_ROUTE_EXACT,
    CLASS_ROUTE_PREFIX,
};

enum class_route_flags
{
    CLASS_ROUTE_FLAG_DATAEXCHANGE = 0x1,
    CLASS_ROUTE_FLAG_SEED_FIRST = 0x2,
};

struct class_route_entry
{
    UINT flags;
    enum class_route_match match;
    const WCHAR *pattern;
    UINT prefix_len;
    const WCHAR *exclude_prefix;
    UINT exclude_len;
    const WCHAR *library;
};

#define ROUTE_EXACT(pattern, library) \
    { 0, CLASS_ROUTE_EXACT, pattern, 0, NULL, 0, library }
#define ROUTE_PREFIX(pattern, len, library) \
    { 0, CLASS_ROUTE_PREFIX, pattern, len, NULL, 0, library }

static const struct class_route_entry class_routes[] =
{
    /* winget's pre-indexed source resolution: AppExtensionCatalog + friends are
     * implemented in-proc by windows.applicationmodel.dll (appextensions.c). */
    ROUTE_PREFIX( L"Windows.ApplicationModel.AppExtensions.", 39, L"windows.applicationmodel.dll" ),

    ROUTE_PREFIX( L"Windows.ApplicationModel.Core.", 30, L"twinapi.appcore.dll" ),
    ROUTE_PREFIX( L"Windows.ApplicationModel.Background.", 36, L"twinapi.appcore.dll" ),
    ROUTE_EXACT( L"Windows.ApplicationModel.AppInstance", L"twinapi.appcore.dll" ),
    ROUTE_EXACT( L"Microsoft.Windows.AppLifecycle.AppInstance", L"twinapi.appcore.dll" ),
    ROUTE_EXACT( L"Windows.ApplicationModel.StartupTask", L"twinapi.appcore.dll" ),
    ROUTE_PREFIX( L"Windows.UI.ViewManagement.ApplicationView", 41, L"twinapi.appcore.dll" ),

    /* Windows.ApplicationModel.DataTransfer.DragDrop.Core.CoreDragDropManager is
     * the drag/drop manager of the WinAppSDK input surface: Microsoft.UI.Input.dll
     * (and Microsoft.ui.xaml.dll for the statics) activates the class, queries the
     * factory for ICoreDragDropManagerStatics (0x9542fdca-da12-4c1c-8d06-041db29733c3)
     * and IDragDropManagerInterop (0x5ad8cba7-4c01-4dac-9074-827894292d63), and the
     * manager for ICoreDragDropManager (0x7d56d344-8464-4faf-aa49-37ea6e2d7bd1) to
     * register its TargetRequested handler.  twinapi.appcore.dll has no such class,
     * so an unpackaged prefix answers it the twinapi dummy factory: the
     * QI-everything shape hands the factory itself out as every one of those
     * interfaces and the method slots report E_NOTIMPL, which the .NET Native
     * projection turns into RaiseFailFastException (0x80004002) at startup.
     * Windows hosts the namespace in windows.applicationmodel.dataexchange.dll,
     * whose builtin implements the class's DllGetActivationFactory, so route this
     * one class there under the same WINE_ENABLE_DATAEXCHANGE opt-in as the rest of
     * the namespace; the remaining DragDrop.Core classes (CoreDragInfo,
     * CoreDragUIOverride, the event args) keep falling through, and WebView2
     * children keep the dummy. */
    { CLASS_ROUTE_FLAG_DATAEXCHANGE, CLASS_ROUTE_EXACT,
      L"Windows.ApplicationModel.DataTransfer.DragDrop.Core.CoreDragDropManager", 0, NULL, 0,
      L"windows.applicationmodel.dataexchange.dll" },

    /* Windows.ApplicationModel.DataTransfer.* is the clipboard/share surface
     * (DataPackage, DataPackageView, Clipboard, StandardDataFormats, the
     * share-UI classes): Windows hosts the namespace's implementation in
     * windows.applicationmodel.dataexchange.dll, so route the namespace to the
     * own-name builtin module that implements the classes'
     * DllGetActivationFactory, per the own-name module rule this file already
     * applies to Windows.Networking.PushNotifications and Windows.Web.Http.
     * The twinapi.appcore.dll stand-ins for these classes were dummy factories
     * whose QI-everything shape handed the factory itself out as every
     * interface; the real module answers the metadata surfaces.  The
     * DragDrop/DragDrop.Core sub-namespaces are separate classes: the
     * CoreDragDropManager class is routed by the rule above, the rest keeps
     * falling through, exact on the trailing dot like the
     * Windows.UI.Notifications route below. */
    { CLASS_ROUTE_FLAG_DATAEXCHANGE, CLASS_ROUTE_PREFIX,
      L"Windows.ApplicationModel.DataTransfer.", 38,
      L"Windows.ApplicationModel.DataTransfer.DragDrop.", 47,
      L"windows.applicationmodel.dataexchange.dll" },

    /* Windows.ApplicationModel.AppService.* is the cross-app service-pipe
     * surface (AppServiceConnection + AppService*EventArgs): the Windows Store
     * constructs an AppServiceConnection during startup and casts it to the
     * default IAppServiceConnection face; with no route and no
     * ActivatableClassId key the class fell to REGDB_E_CLASSNOTREG and CoreRT's
     * castclass wrapper turned that into an unhandled InvalidCastException
     * (failfast c0000409, exit 9 at t=0).  Windows hosts the namespace in
     * windows.applicationmodel.dll, whose builtin implements the class's
     * DllGetActivationFactory (appservice.c), so route the namespace there
     * under the own-name module rule, exact on the trailing dot. */
    ROUTE_PREFIX( L"Windows.ApplicationModel.AppService.", 36, L"windows.applicationmodel.dll" ),

    /* Windows.Networking.PushNotifications.* is the WNS channel surface: an
     * unpackaged prefix has no ActivatableClassId key for the classes, so route
     * the namespace to windows.networking.pushnotifications.dll, the module that
     * implements the classes' DllGetActivationFactory, per the own-name module
     * rule this file already applies to Windows.ApplicationModel.Core,
     * Windows.UI.Notifications and Windows.Security.Cryptography.  The module
     * covers the whole surface the twinapi.appcore stub answered (statics and
     * the ChannelsRevoked event) plus the statics2/statics3 GetForUser/GetDefault
     * points, the channel creation operations and the channel object. */
    ROUTE_PREFIX( L"Windows.Networking.PushNotifications.", 37, L"windows.networking.pushnotifications.dll" ),

    /* Windows.Graphics.Printing.* is the modern print surface (PrintManager,
     * PrintTask/PrintTaskRequest + the source-requested args): Windows hosts
     * the namespace in windows.graphics.printing.dll, so route it to the
     * own-name builtin implementing the classes' DllGetActivationFactory
     * (PrintManager statics, PrintTaskRequested event, winspool/CUPS
     * destination behind ShowPrintUIAsync), per the own-name module rule. */
    ROUTE_PREFIX( L"Windows.Graphics.Printing.", 26, L"windows.graphics.printing.dll" ),

    /* Windows.Security.Authentication.Web.Core.* is the MSA web-auth surface
     * (WebAuthenticationCoreManager, WebTokenRequest/Result/Response,
     * WebProviderError + the Windows.Security.Credentials WebAccount/WebAccount-
     * Provider classes): an unpackaged prefix has no ActivatableClassId keys for
     * them, and the gate trace shows the msedge children probing
     * WebAuthenticationCoreManager repeatedly (5x gate59).  Windows hosts the
     * namespace in windows.security.authentication.web.core.dll, so route it to
     * the own-name builtin implementing the classes' DllGetActivationFactory
     * (born-completed ops, UserCancel contract), per the own-name module rule
     * above.  The Windows.Security.Credentials pair shares the module (their
     * Web* providers are the web-auth types), routed on their own prefixes. */
    ROUTE_PREFIX( L"Windows.Security.Authentication.Web.Core.", 41, L"windows.security.authentication.web.core.dll" ),
    ROUTE_PREFIX( L"Windows.Security.Credentials.Web", 32, L"windows.security.authentication.web.core.dll" ),

    /* Windows.Security.Credentials.* (the rest: PasswordCredential, Password-
     * Vault and the KeyCredential surface) lives in the own-name module,
     * checked after the Web* route above so those classes keep answering from
     * windows.security.authentication.web.core.dll. */
    ROUTE_PREFIX( L"Windows.Security.Credentials.", 29, L"windows.security.credentials.dll" ),

    /* Windows.UI.Notifications.* is the toast/badge surface: the app's tray and
     * notification path activates Windows.UI.Notifications.ToastNotification-
     * Manager (Microsoft.Toolkit ToastNotificationManagerCompat.CreateToast-
     * Notifier logs "Failed initializing notifications" when the class does not
     * resolve) and hands the toast payload to ToastContentFactory/ToastNotification.
     * Windows serves the namespace out of twinapi.appcore.dll; an unpackaged
     * prefix has no ActivatableClassId key for the classes, so route the namespace
     * to the module that implements the classes' DllGetActivationFactory, like the
     * Windows.ApplicationModel.Core route above.  The namespace split is exact on
     * the trailing dot: the remaining Windows.UI.Notifications classes (the tile
     * and badge-manager surface twinapi does not implement) keep answering
     * E_NOINTERFACE from that factory. */
    ROUTE_PREFIX( L"Windows.UI.Notifications.", 25, L"twinapi.appcore.dll" ),

    /* Windows.Data.Xml.Dom.XmlDocument is the DOM the notification path builds its
     * toast payload into (IToastNotificationFactory::CreateToastNotification takes
     * the class), and Windows.Data.Xml.Xsl.XsltProcessor is its transform partner.
     * This tree's MSXML DOM provider, msxml6.dll, implements the classes'
     * DllGetActivationFactory over the msxml6 DOM, so route the namespace there for
     * the same unpackaged-prefix reason as the two routes above. */
    ROUTE_PREFIX( L"Windows.Data.Xml.", 17, L"msxml6.dll" ),

    ROUTE_PREFIX( L"Windows.Security.Cryptography.", 30, L"cryptowinrt.dll" ),

    /* PRM/MRT resources layer: .NET Native (mrt100/SharedLibrary System.SR),
     * Microsoft.UI.Xaml and the app's compiled ResourceManager.Current call
     * sites activate Windows.ApplicationModel.Resources.Core.ResourceContext
     * during startup (Calculator: 8x) and FailFast c0000602 when it is absent.
     * Windows.System.MemoryManager is co-hosted as a no-op stub (1x warning). */
    ROUTE_PREFIX( L"Windows.ApplicationModel.Resources.Core.", 38, L"windows.applicationmodel.resources.core.dll" ),
    ROUTE_EXACT( L"Windows.System.MemoryManager", L"windows.applicationmodel.resources.core.dll" ),

    /* MRM's ModernResourceProvider::Create liveness probe activates the dummy
     * class L"FakeClass.ClassName" straight through RoActivateInstance (not
     * via the IRuntimeProvider faces); the MWR provider module answers it with
     * an empty activation. */
    ROUTE_EXACT( L"FakeClass.ClassName", L"windows.applicationmodel.resources.dll" ),

    /* Classes consumed during XAML control construction: they fall through to the
     * ActivatableClassId registry lookup (absent in this unpackaged prefix) and return
     * REGDB_E_CLASSNOTREG, stalling the UI thread before the WebView2 environment is
     * created.  Route them to the Wine modules that already export DllGetActivationFactory. */
    ROUTE_PREFIX( L"Windows.UI.Xaml.", 16, L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Windows.UI.Xaml", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Windows.UI.ColorHelper", L"windows.ui.xaml.dll" ),

    /* Microsoft.UI.Xaml.* is the WinUI3 (Windows App SDK) projection of the same
     * namespace: the app's Mcg binder activates its Application class's BASE,
     * Microsoft.UI.Xaml.Application, as the fourth startup activation, and the
     * XAML page tree activates the Microsoft.UI.Xaml.Controls.* classes off the
     * same binder.  The prefix seeds point at the packaged Microsoft.ui.xaml.dll,
     * which this gate's process never loads; the fork builtin windows.ui.xaml.dll
     * (the Microsoft.UI.Xaml.dll internal port) answers the core types'
     * DllGetActivationFactory, so route the namespace there exactly like the
     * Windows.UI.Xaml.* route above.  The WinUI3 projection shares the ABI
     * interfaces (IApplication {c1b89ae4}, IFrameworkViewSource, the statics), so
     * the same factory answers both class strings. */
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Application", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Window", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.PropertyMetadata", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.DependencyProperty", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Data.CollectionViewSource", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.PropertyPath", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.SizeHelper", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.Frame", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.Page", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.Grid", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.Canvas", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.Panel", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.Control", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.FrameworkElement", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.UIElement", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Hosting.ElementCompositionPreview", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Content.ContentExternalOutputLink", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Media.CompositionTarget", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Markup.XamlReader", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.RoutedEventArgs", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Media.SolidColorBrush", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.StackPanel", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.Border", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.RowDefinition", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.ColumnDefinition", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.RowDefinitionCollection", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.ColumnDefinitionCollection", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.ContentControl", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.Image", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.SwapChainPanel", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.UserControl", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.Button", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.TextBlock", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.Viewbox", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Shapes.Rectangle", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Style", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.ResourceDictionary", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Controls.DataTemplateSelector", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Media.MicaBackdrop", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.Printing.PrintDocument", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider", L"windows.ui.xaml.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Xaml", L"windows.ui.xaml.dll" ),

    ROUTE_PREFIX( L"Windows.UI.ViewManagement.", 26, L"windows.ui.dll" ),
    ROUTE_PREFIX( L"Windows.UI.Core.", 16, L"windows.ui.dll" ),
    ROUTE_PREFIX( L"Windows.UI.WindowManagement.", 28, L"windows.ui.dll" ),
    ROUTE_PREFIX( L"Windows.UI.Input.Inking.", 24, L"windows.ui.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Windowing.AppWindow", L"windows.ui.dll" ),

    /* Windows.UI.Composition.Compositor is the class the XAML/Composition root of an
     * unpackaged WinUI 3 app activates on its UI thread (WhatsApp Desktop startup).  Such
     * an app registers its activatable classes through its framework package, so an
     * unpackaged prefix has no ActivatableClassId key for the class: the registry lookup
     * below returns REGDB_E_CLASSNOTREG, RoGetActivationFactory logs "Failed to find
     * library" and the UI thread parks with the await on the compositor never completing.
     * Windows hosts the class in Windows.UI.Composition.dll (inproc, ThreadingModel Both)
     * and WinAppSDK self-contained apps activate it in-proc, so route the class to the
     * builtin module that implements its activation factory, mirroring the
     * Windows.UI.ViewManagement route above.  Keep the route exact-match: the sibling
     * Windows.UI.Composition classes are not activatable (they come from the Compositor
     * factory) and must keep falling through to the registry lookup. */
    ROUTE_EXACT( L"Windows.UI.Composition.Compositor", L"windows.ui.composition.dll" ),

    ROUTE_PREFIX( L"Windows.Security.Authorization.AppCapabilityAccess.", 51, L"capabilityaccessmanagerclient.dll" ),

    /* Microsoft.UI.Composition.* is the Microsoft.WindowsAppRuntime composition namespace
     * that Microsoft.ui.xaml.dll activates for its composition tree:
     * ActivationFactoryCache::GetInteropCompositorFactoryPartner (0x18023586c) requests
     * Microsoft.UI.Composition.Compositor for IInteropCompositorFactoryPartner {22118adf}
     * and GetCompositionEasingFunctionStatics (0x18024f53c) requests
     * Microsoft.UI.Composition.CompositionEasingFunction; both FailFast the process when the
     * class does not resolve, and DCompTreeHost::CreateWinRTInteropCompositionDevice
     * (0x1802357b8) FailFasts when the factory refuses CreateInteropCompositor.  An
     * unpackaged app ships the provider (dcompi.dll) in its framework package, so an
     * unpackaged prefix has no ActivatableClassId key for these classes, and the
     * side-by-side probe below finds no "Microsoft.UI.Composition.dll" either: the
     * RoGetActivationFactory that opens the composition channel answers
     * REGDB_E_CLASSNOTREG.  Route the two classes XAML activates there to the builtin
     * provider, exact-match like the Windows.UI.Composition.Compositor route above: the
     * remaining Microsoft.UI.Composition classes are created through the Compositor, and a
     * prefix-separation route (wcsncmp over the namespace) is length-sensitive - comparing
     * past the literal's NUL makes it never match - so it is not used. */
    ROUTE_EXACT( L"Microsoft.UI.Composition.Compositor", L"dcompi.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Composition.CompositionEasingFunction", L"dcompi.dll" ),

    ROUTE_PREFIX( L"Windows.Foundation.", 19, L"wintypes.dll" ),

    ROUTE_PREFIX( L"Windows.Storage.ApplicationData", 29, L"windows.storage.applicationdata.dll" ),
    ROUTE_EXACT( L"Windows.Management.Core.ApplicationDataManager", L"windows.storage.applicationdata.dll" ),

    ROUTE_PREFIX( L"Windows.System.Threading.", 25, L"windows.system.threading.dll" ),

    ROUTE_PREFIX( L"Windows.ApplicationModel.Calls.", 31, L"windows.applicationmodel.calls.dll" ),

    ROUTE_PREFIX( L"Windows.ApplicationModel.Preview.Notes.", 39, L"windows.applicationmodel.dll" ),

    ROUTE_PREFIX( L"Windows.Web.Http.", 17, L"windows.web.dll" ),

    ROUTE_PREFIX( L"Windows.Networking.Sockets.", 27, L"windows.networking.sockets.dll" ),

    ROUTE_PREFIX( L"Windows.Media.Editing.", 22, L"windows.media.dll" ),
    ROUTE_PREFIX( L"Windows.Media.Transcoding.", 26, L"windows.media.dll" ),
    ROUTE_PREFIX( L"Windows.Media.ClosedCaptioning.", 31, L"windows.media.dll" ),
    ROUTE_PREFIX( L"Windows.Media.Audio.", 20, L"windows.media.dll" ),

    ROUTE_PREFIX( L"Windows.Storage.Streams.", 24, L"windows.storage.dll" ),
    ROUTE_PREFIX( L"Windows.Storage.Pickers.", 24, L"windows.storage.dll" ),

    ROUTE_EXACT( L"Windows.Storage.StorageFile", L"windows.storage.dll" ),
    ROUTE_EXACT( L"Windows.Storage.StorageFolder", L"windows.storage.dll" ),
    ROUTE_EXACT( L"Windows.Storage.FileIO", L"windows.storage.dll" ),
    ROUTE_EXACT( L"Windows.Storage.PathIO", L"windows.storage.dll" ),

    /* The three app-visible probe classes of the Windows.System and Windows.Devices.Input
     * namespaces: the live gate traces log one 'Failed to find library' line for each of them
     * (Windows.System.Profile.EducationSettings from client 042c, Windows.Devices.Input.PenDevice
     * from client 0468, Windows.System.User in the older-era traces).  Every such line is a
     * RoGetActivationFactory probe that answers REGDB_E_CLASSNOTREG and that the app then
     * retry-loops on: an unpackaged app registers its activatable classes through its framework
     * package, so the prefix has no ActivatableClassId key for these classes and the registry
     * lookup below (plus the side-by-side namespace-dll probe) finds nothing.  Route each class
     * to the builtin module that implements its DllGetActivationFactory, in the exact style of
     * the routes above.
     *
     * Exact-match on purpose: a namespace-prefix route (wcsncmp) over Windows.System. would
     * swallow Windows.System.UserProfile.* and Windows.System.Profile.SystemId/
     * SystemManufacturers, which today fall through to the registry lookup and the existing
     * per-class routes, and over Windows.Devices.Input. would swallow the PointerDevice/
     * TouchPanel classes of the namespace that this module does not implement.  Those classes
     * must keep answering REGDB_E_CLASSNOTREG: advertising a factory that cannot serve them is
     * a worse app-visible answer than the honest not-registered one. */
    ROUTE_EXACT( L"Windows.System.Profile.EducationSettings", L"windows.system.profile.dll" ),

    /* Windows.System.Profile.WindowsIntegrityPolicy is the fourth app-visible
     * probe of the namespace that has no ActivatableClassId key in the prefix:
     * the Microsoft Store asks for its statics at startup and retry-loops on the
     * REGDB_E_CLASSNOTREG answer. Route it to the builtin module that
     * implements the class' DllGetActivationFactory, in the exact style of the
     * EducationSettings route above. Exact-match, so that SystemId,
     * SystemManufacturers and Analytics retain the registry lookup. */
    ROUTE_EXACT( L"Windows.System.Profile.WindowsIntegrityPolicy", L"windows.system.profile.dll" ),

    ROUTE_EXACT( L"Windows.Devices.Input.PenDevice", L"windows.devices.input.dll" ),

    /* Windows.Devices.Geolocation.* (Geolocator, Geoposition, Geocoordinate) is the
     * location surface WhatsApp-style WinUI apps probe at startup: the Geolocator
     * probe retry-loops on the REGDB_E_CLASSNOTREG answer.  Route the whole
     * namespace to the own-name builtin module that implements the classes'
     * DllGetActivationFactory, in the exact style of the routes above. */
    ROUTE_PREFIX( L"Windows.Devices.Geolocation.", 28, L"windows.devices.geolocation.dll" ),

    /* Windows.Devices.Custom.* (CustomDevice + the IOControlCode/KnownDeviceTypes
     * statics) is the raw device-I/O surface the CD playback path opens devices
     * through; the class activation fails with "Failed to find library" on an
     * unpackaged prefix and the .NET Native projection failfasts (c0000602) on the
     * background thread that awaited it.  Route the namespace to the own-name
     * builtin implementing the classes' DllGetActivationFactory, like the
     * Geolocation route above. */
    ROUTE_PREFIX( L"Windows.Devices.Custom.", 23, L"windows.devices.custom.dll" ),

    ROUTE_EXACT( L"Windows.System.User", L"windows.system.dll" ),

    ROUTE_EXACT( L"Windows.System.DispatcherQueue", L"coremessaging.dll" ),
    ROUTE_EXACT( L"Windows.System.DispatcherQueueController", L"coremessaging.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Dispatching.DispatcherQueue", L"coremessaging.dll" ),
    ROUTE_EXACT( L"Microsoft.UI.Dispatching.DispatcherQueueController", L"coremessaging.dll" ),

    /* Windows App SDK namespaces.  A packaged WindowsAppSDK app (WhatsApp, the
     * WinUI3 set) activates its runtime classes from Microsoft.WindowsAppRuntime.dll
     * and its MRT Core provider from Microsoft.Windows.ApplicationModel.Resources.dll;
     * neither module ships as a builtin, so a prefix seed that names it leaves
     * RoGetActivationFactory at "Failed to load module".  The classes' own surfaces
     * mirror UWP namespaces that builtins do implement, so route each namespace to
     * the builtin provider of its shape — the packaged ActivatableClassId\DllPath
     * seeds of the same prefix are set to the same modules, and the two answers
     * agree by construction.  Microsoft.Windows.AppLifecycle.* extends the exact-match
     * AppInstance route above to the rest of the namespace (AppActivationArguments,
     * ActivationRegistrationManager: the redirection surface twinapi.appcore's dummy
     * factory answers wholesale). */
    /* The MRT Core namespace answers from the module the prefix seed names, with the
     * builtin as fallback.  A WinUI 3 app ships MRT Core side by side
     * (Microsoft.Windows.ApplicationModel.Resources.dll + its MRM.dll dependency), and
     * that provider answers the shape Microsoft.ui.xaml.dll's
     * ModernResourceProvider::Create(pCore, ppResourceProvider) QueryInterfaces for
     * (IResourceProvider); the builtin answers the UWP ResourceLoader/ResourceManager
     * shape and the create fails E_NOINTERFACE (0x80000002), leaving the XAML root with
     * no resource provider, so the page body, its Loaded handler and the
     * CoreWebView2Environment creation behind it never run.  Seed first keeps the app's
     * own provider in charge (the pre-route answer for these classes), and the builtin
     * still serves a prefix whose seed names a module the loader cannot find. */
    { CLASS_ROUTE_FLAG_SEED_FIRST, CLASS_ROUTE_PREFIX,
      L"Microsoft.Windows.ApplicationModel.Resources.", 45, NULL, 0,
      L"windows.applicationmodel.resources.core.dll" },
    /* Microsoft.Windows.AppNotifications.* is the WinAppSDK notification namespace
     * WhatsApp's startup activates AppNotificationManager::Current from.  The
     * provider ships side by side with the app in Microsoft.WindowsAppRuntime.dll
     * (the ActivatableClassId prefix seed names it; the prefix probe above finds
     * it only as long as the app ships the matching Microsoft.Windows.
     * AppNotifications.dll shim), so answer from the seed with the packaged
     * runtime DLL as the fallback - the same seed-first shape as the MRT Core
     * route above.  Without the route the Current() statics factory resolves
     * through the prefix probe only, and every sibling class of the namespace
     * (AppNotification, AppNotificationManagerStatics, AppNotificationActivationInfo)
     * falls to the registry and answers REGDB_E_CLASSNOTREG. */
    ROUTE_PREFIX( L"Microsoft.Windows.Globalization.", 32, L"windows.globalization.dll" ),
    ROUTE_PREFIX( L"Microsoft.Windows.AppLifecycle.", 31, L"twinapi.appcore.dll" ),
    ROUTE_PREFIX( L"Microsoft.Windows.AppNotifications.", 35, L"twinapi.appcore.dll" ),
    ROUTE_PREFIX( L"Microsoft.Windows.Storage.ApplicationData", 41, L"windows.storage.applicationdata.dll" ),
    ROUTE_PREFIX( L"Microsoft.Windows.ApplicationModel.WindowsAppRuntime.", 53, L"windows.applicationmodel.dll" ),
    ROUTE_PREFIX( L"Microsoft.Windows.ApplicationModel.DynamicDependency.", 53, L"windows.applicationmodel.dll" ),
    ROUTE_PREFIX( L"Windows.ApplicationModel.Store.", 31, L"windows.applicationmodel.dll" ),
    ROUTE_PREFIX( L"Windows.Services.Store.", 23, L"windows.applicationmodel.dll" ),
    /* Both deployment namespaces answer from appxdeploymentclient: the
     * WinAppSDK Microsoft.Windows.Management.Deployment.* classes and the
     * standard UWP Windows.Management.Deployment.PackageManager that
     * unpackaged app (and the Store) activate; without the plain namespace
     * route the class falls to the registry and answers REGDB_E_CLASSNOTREG
     * in a prefix that ships no appxdeploymentclient registration. */
    ROUTE_PREFIX( L"Microsoft.Windows.Management.Deployment.", 40, L"appxdeploymentclient.dll" ),
    ROUTE_PREFIX( L"Windows.Management.Deployment.", 30, L"appxdeploymentclient.dll" ),
    ROUTE_PREFIX( L"Microsoft.Windows.PushNotifications.", 36, L"windows.networking.pushnotifications.dll" ),
    ROUTE_PREFIX( L"Microsoft.Windows.System.EnvironmentManager", 43, L"windows.system.dll" ),
    ROUTE_PREFIX( L"Microsoft.Windows.Security.AccessControl.", 41, L"cryptowinrt.dll" ),
};

#undef ROUTE_EXACT
#undef ROUTE_PREFIX

static BOOL class_route_matches( const struct class_route_entry *route, const WCHAR *classid,
                                 BOOL dataexchange_on )
{
    if ((route->flags & CLASS_ROUTE_FLAG_DATAEXCHANGE) && !dataexchange_on) return FALSE;
    if (route->exclude_prefix &&
        !wcsncmp( classid, route->exclude_prefix, route->exclude_len ))
        return FALSE;

    switch (route->match)
    {
    case CLASS_ROUTE_EXACT:
        return !wcscmp( classid, route->pattern );
    case CLASS_ROUTE_PREFIX:
        return !wcsncmp( classid, route->pattern, route->prefix_len );
    }
    return FALSE;
}

static const struct class_route_entry *class_route_find( const WCHAR *classid, BOOL dataexchange_on )
{
    size_t i;

    for (i = 0; i < ARRAY_SIZE( class_routes ); i++)
        if (class_route_matches( &class_routes[i], classid, dataexchange_on ))
            return &class_routes[i];
    return NULL;
}

/* Test hook: pure route-table decision (no registry/actctx/cache access).  Returns
 * the matching rule's library or NULL; *flags_out receives the rule's flags. */
/* Registry-missing fallback stages of get_library_for_classid, in original order:
 * the builtin WinUI XAML fallback and the exe-sibling side-by-side namespace-dll
 * probe (the unpackaged-app sibling-module route).  A TRUE return answers the
 * lookup (out/cache set by the stage), FALSE passes to the next stage. */
static BOOL fallback_builtin_winui_xaml( const WCHAR *classid, WCHAR **out )
{
    if (g_native_winui3_xaml || wcsncmp( classid, L"Microsoft.UI.Xaml.", 18 )) return FALSE;
    *out = wcsdup( L"windows.ui.xaml.dll" );
    class_lib_cache_store( classid, *out, S_OK );
    return TRUE;
}

static BOOL fallback_sibling_dll_probe( const WCHAR *classid, WCHAR **out )
{
    size_t len, i;

    /* Unpackaged apps ship their activatable classes side-by-side in a dll named
     * after the class namespace (e.g. Microsoft.Windows.ApplicationModel.Resources.ResourceManager
     * is implemented by Microsoft.Windows.ApplicationModel.Resources.dll).  Probe every
     * dot separated namespace prefix of the class id, longest first, for a loadable dll. */
    len = lstrlenW( classid );
    for (i = len; i > 0; i--)
    {
        if (classid[i - 1] != '.' || i == len) continue;
        {
            WCHAR dll_name[MAX_PATH];
            HMODULE h;

            if (i + 4 >= MAX_PATH) continue;
            memcpy( dll_name, classid, (i - 1) * sizeof(WCHAR) );
            wcscpy( dll_name + (i - 1), L".dll" );
            if ((h = LoadLibraryW( dll_name )))
            {
                FreeLibrary( h );
                TRACE( "Found class %s in side-by-side dll %s\n", debugstr_w( classid ), debugstr_w( dll_name ) );
                *out = wcsdup( dll_name );
                class_lib_cache_store( classid, *out, S_OK );
                return TRUE;
            }
        }
    }
    return FALSE;
}

struct class_route_fallback
{
    const char *name;
    BOOL (*fallback)( const WCHAR *classid, WCHAR **out );
};

static const struct class_route_fallback registry_missing_fallbacks[] =
{
    { "builtin-winui-xaml", fallback_builtin_winui_xaml },
    { "sibling-dll-probe",  fallback_sibling_dll_probe },
};

static BOOL class_route_try_fallbacks( const WCHAR *classid, WCHAR **out )
{
    size_t i;

    for (i = 0; i < ARRAY_SIZE( registry_missing_fallbacks ); i++)
        if (registry_missing_fallbacks[i].fallback( classid, out )) return TRUE;
    return FALSE;
}

const WCHAR *WINAPI WINE_roapi_manifest_route( const WCHAR *classid, UINT *flags_out, LONG dataexchange_on )
{
    const struct class_route_entry *route = class_route_find( classid, dataexchange_on != 0 );

    if (flags_out) *flags_out = route ? route->flags : 0;
    return route ? route->library : NULL;
}

/*
 * get_library_for_classid answers the module an activatable class's factory lives
 * in.  An out-of-proc (Server) class answers *out == NULL with S_OK: its key carries a
 * Server subkey (whose LocalServer32 registration launches the server exe through the
 * rpcss /PROCESSID chain, and whose own DllPath names the provider module inside the
 * server process), so the class resolves through CoCreateInstance, not an in-proc
 * DllGetActivationFactory.  resolve_activation_factory takes that signal.
 */
HRESULT get_library_for_classid(const WCHAR *classid, WCHAR **out)
{
    ACTCTX_SECTION_KEYED_DATA data;
    HKEY hkey_root, hkey_class;
    DWORD type, size;
    HRESULT hr;
    WCHAR *buf = NULL;

    *out = NULL;

    TRACE( "lookup %s\n", debugstr_w( classid ) );

    /* search activation context first */
    data.cbSize = sizeof(data);
    if (FindActCtxSectionStringW(FIND_ACTCTX_SECTION_KEY_RETURN_HACTCTX, NULL,
            ACTIVATION_CONTEXT_SECTION_WINRT_ACTIVATABLE_CLASSES, classid, &data))
    {
        struct activatable_class_data *activatable_class = (struct activatable_class_data *)data.lpData;
        void *ptr = (BYTE *)data.lpSectionBase + activatable_class->module_offset;
        *out = wcsdup(ptr);
        return S_OK;
    }

    if (class_lib_cache_lookup(classid, out, &hr))
        return hr;

    {
        const struct class_route_entry *route = class_route_find( classid, dataexchange_enabled() );

        if (route)
        {
            if ((route->flags & CLASS_ROUTE_FLAG_SEED_FIRST) &&
                SUCCEEDED( seed_dllpath_from_classid( classid, out )) && *out)
                return S_OK;
            *out = wcsdup( route->library );
            return S_OK;
        }
    }

    /* (builtin namespace/exact-class routes above run from class_routes[] before
     * the registry lookup) */

    /* Microsoft.Web.WebView2.Core.* is an unpackaged native WinRT server shipped
     * side-by-side by the app.  It is resolved through the ActivatableClassId\DllPath
     * registry mapping (absolute path) below, so that the server loads regardless of
     * the activating process's own application directory. */


    if (g_defer_xaml && !g_native_winui3_xaml &&
        (!wcsncmp( classid, L"Microsoft.UI.Xaml.", 18 ) || !wcscmp( classid, L"Microsoft.UI.Xaml" )))
    {
        *out = wcsdup( L"windows.ui.xaml.dll" );
        class_lib_cache_store( classid, *out, S_OK );
        return S_OK;
    }

    /* Load class registry key.  The per-user hive wins over the machine hive:
     * per-user/packaged registration (RegisterPackageAsync, the AppModel identity
     * seeds) lands under HKCU, and Windows resolves the per-user ActivatableClassId
     * entry first — the same per-user-over-machine order the DllPath seed helper
     * uses, so a Server subkey (out-of-proc class) seeded per user resolves. */
    {
        static const HKEY roots[] = {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE};
        SIZE_T r;

        for (r = 0; r < ARRAY_SIZE(roots); r++)
        {
            if (RegOpenKeyExW(roots[r], L"Software\\Microsoft\\WindowsRuntime\\ActivatableClassId",
                              0, KEY_READ, &hkey_root))
                continue;
            if (!RegOpenKeyExW(hkey_root, classid, 0, KEY_READ, &hkey_class))
            {
                RegCloseKey(hkey_root);
                break;
            }
            RegCloseKey(hkey_root);
        }
        if (r == ARRAY_SIZE(roots))
        {
            if (class_route_try_fallbacks( classid, out )) return S_OK;
            WARN("Class %s not found in registry\n", debugstr_w(classid));
            class_lib_cache_store( classid, NULL, REGDB_E_CLASSNOTREG );
            return REGDB_E_CLASSNOTREG;
        }
    }

    /* An out-of-proc class carries a Server subkey; signal server activation to the
     * caller (*out stays NULL) and leave the DllPath in-proc path to the classes that
     * are configured for it. */
    {
        HKEY hserver;
        if (!RegOpenKeyExW(hkey_class, L"Server", 0, KEY_READ, &hserver))
        {
            RegCloseKey(hserver);
            RegCloseKey(hkey_class);
            class_lib_cache_store( classid, NULL, S_OK );
            return S_OK;
        }
    }

    /* load (and expand) DllPath registry value */
    if (RegQueryValueExW(hkey_class, L"DllPath", NULL, &type, NULL, &size))
    {
        hr = REGDB_E_READREGDB;
        goto done;
    }
    if (type != REG_SZ && type != REG_EXPAND_SZ)
    {
        hr = REGDB_E_READREGDB;
        goto done;
    }
    if (!(buf = malloc(size)))
    {
        hr = E_OUTOFMEMORY;
        goto done;
    }
    if (RegQueryValueExW(hkey_class, L"DllPath", NULL, NULL, (BYTE *)buf, &size))
    {
        hr = REGDB_E_READREGDB;
        goto done;
    }
    if (type == REG_EXPAND_SZ)
    {
        WCHAR *expanded;
        DWORD len = ExpandEnvironmentStringsW(buf, NULL, 0);
        if (!(expanded = malloc(len * sizeof(WCHAR))))
        {
            hr = E_OUTOFMEMORY;
            goto done;
        }
        ExpandEnvironmentStringsW(buf, expanded, len);
        free(buf);
        buf = expanded;
    }

    TRACE( "registry seed answers %s with %s\n", debugstr_w( classid ), debugstr_w( buf ) );
    class_lib_cache_store( classid, buf, S_OK );
    *out = buf;
    RegCloseKey(hkey_class);
    return S_OK;

done:
    free(buf);
    RegCloseKey(hkey_class);
    return hr;
}
