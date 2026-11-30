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

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(combase);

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
static HRESULT read_seed_dllpath( HKEY root, const WCHAR *classid, WCHAR **out )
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
                    if (wcschr( rel_path, ':' ) || rel_path[0] == '\\' || rel_path[0] == '/')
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
            next = wcschr( tok, ';' );
            if (next) *next++ = 0;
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
    if (swprintf( key, ARRAY_SIZE(key),
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\%s", pkg_full_name ) <= 0)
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

    if (swprintf( key, ARRAY_SIZE(key),
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Exes\\%s", base ) <= 0)
        return;

    if (read_reg_sz_any_root( key, L"PackagePath", pkg_path, ARRAY_SIZE(pkg_path) ))
        scan_appx_manifest_file( pkg_path );

    if (!read_reg_sz_any_root( key, L"PackageFullName", pkg_full, ARRAY_SIZE(pkg_full) ))
        return;

    scan_appmodel_pkg_dir_locked( pkg_full );

    if (swprintf( key, ARRAY_SIZE(key),
            L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\%s", pkg_full ) <= 0)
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
           !wcsncmp( classid, disp_prefix, ARRAY_SIZE( disp_prefix ) - 1 );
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

static BOOL keep_builtin_winui_xaml( void )
{
    WCHAR buf[MAX_PATH], *slash;
    DWORD len = GetModuleFileNameW( NULL, buf, ARRAY_SIZE(buf) );
    BYTE info_buf[8192], *heap_buf = NULL;
    UINT32 sz = sizeof(info_buf), cnt = 0, i;
    PACKAGE_INFO *info = (PACKAGE_INFO *)info_buf;
    LONG ret;

    if (len && len < ARRAY_SIZE(buf))
    {
        if ((slash = wcsrchr( buf, '\\' )))
        {
            *slash = 0;
            if (manifest_declares_winappsdk2( buf )) return FALSE;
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
            if (info[i].packageFullName)
            {
                const WCHAR *p = wcsstr( info[i].packageFullName, L"Microsoft.WindowsAppRuntime." );
                if (p && p[28] >= '2' && p[28] <= '9' && p[29] == '.')
                {
                    free( heap_buf );
                    return FALSE;
                }
            }
            if (info[i].path && manifest_declares_winappsdk2( info[i].path ))
            {
                free( heap_buf );
                return FALSE;
            }
        }
    }
    free( heap_buf );
    return TRUE;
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
        { L"Microsoft.UI.Xaml.Controls.Frame",                          L"windows.ui.xaml.dll" },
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
        { L"Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider", L"windows.ui.xaml.dll" },
        { L"Windows.UI.Composition.Compositor",                         L"windows.ui.composition.dll" },
        { L"Microsoft.UI.Composition.Compositor",                       L"dcompi.dll" },
        { L"Microsoft.UI.Composition.CompositionEasingFunction",        L"dcompi.dll" },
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

    scan_current_package_paths_locked();
    scan_exe_dir_manifest_locked();
    scan_appx_env_paths_locked( L"WINEPATH" );
    scan_appx_env_paths_locked( L"PATH" );
    scan_appmodel_registered_paths_locked();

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
 * get_library_for_classid answers the module an activatable class's factory lives
 * in.  An out-of-proc (Server) class answers *out == NULL with S_OK: its key carries a
 * Server subkey (whose LocalServer32 registration launches the server exe through the
 * rpcss /PROCESSID chain, and whose own DllPath names the provider module inside the
 * server process), so the class resolves through CoCreateInstance, not an in-proc
 * DllGetActivationFactory.  resolve_activation_factory takes that signal.
 */
static HRESULT get_library_for_classid(const WCHAR *classid, WCHAR **out)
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

    /* winget's pre-indexed source resolution: AppExtensionCatalog + friends are
     * implemented in-proc by windows.applicationmodel.dll (appextensions.c). */
    if (!wcsncmp(classid, L"Windows.ApplicationModel.AppExtensions.", 39))
    {
        *out = wcsdup(L"windows.applicationmodel.dll");
        return S_OK;
    }

    if (!wcsncmp(classid, L"Windows.ApplicationModel.Core.", 30) ||
        !wcsncmp(classid, L"Windows.ApplicationModel.Background.", 36) ||
        !wcscmp(classid, L"Windows.ApplicationModel.AppInstance") ||
        !wcscmp(classid, L"Microsoft.Windows.AppLifecycle.AppInstance") ||
        !wcscmp(classid, L"Windows.ApplicationModel.StartupTask") ||
        !wcsncmp(classid, L"Windows.UI.ViewManagement.ApplicationView", 41))
    {
        *out = wcsdup(L"twinapi.appcore.dll");
        return S_OK;
    }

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
    if (!wcscmp( classid, L"Windows.ApplicationModel.DataTransfer.DragDrop.Core.CoreDragDropManager" ) &&
        dataexchange_enabled())
    {
        *out = wcsdup(L"windows.applicationmodel.dataexchange.dll");
        return S_OK;
    }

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
    if (!wcsncmp(classid, L"Windows.ApplicationModel.DataTransfer.", 38) &&
        wcsncmp(classid, L"Windows.ApplicationModel.DataTransfer.DragDrop.", 47) &&
        dataexchange_enabled())
    {
        *out = wcsdup(L"windows.applicationmodel.dataexchange.dll");
        return S_OK;
    }

    /* Windows.Networking.PushNotifications.* is the WNS channel surface: an
     * unpackaged prefix has no ActivatableClassId key for the classes, so route
     * the namespace to windows.networking.pushnotifications.dll, the module that
     * implements the classes' DllGetActivationFactory, per the own-name module
     * rule this file already applies to Windows.ApplicationModel.Core,
     * Windows.UI.Notifications and Windows.Security.Cryptography.  The module
     * covers the whole surface the twinapi.appcore stub answered (statics and
     * the ChannelsRevoked event) plus the statics2/statics3 GetForUser/GetDefault
     * points, the channel creation operations and the channel object. */
    if (!wcsncmp(classid, L"Windows.Networking.PushNotifications.", 37))
    {
        *out = wcsdup(L"windows.networking.pushnotifications.dll");
        return S_OK;
    }

    /* Windows.Graphics.Printing.* is the modern print surface (PrintManager,
     * PrintTask/PrintTaskRequest + the source-requested args): Windows hosts
     * the namespace in windows.graphics.printing.dll, so route it to the
     * own-name builtin implementing the classes' DllGetActivationFactory
     * (PrintManager statics, PrintTaskRequested event, winspool/CUPS
     * destination behind ShowPrintUIAsync), per the own-name module rule. */
    if (!wcsncmp(classid, L"Windows.Graphics.Printing.", 26))
    {
        *out = wcsdup(L"windows.graphics.printing.dll");
        return S_OK;
    }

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
    if (!wcsncmp(classid, L"Windows.Security.Authentication.Web.Core.", 41))
    {
        *out = wcsdup(L"windows.security.authentication.web.core.dll");
        return S_OK;
    }
    if (!wcsncmp(classid, L"Windows.Security.Credentials.Web", 32))
    {
        *out = wcsdup(L"windows.security.authentication.web.core.dll");
        return S_OK;
    }

    /* Windows.Security.Credentials.* (the rest: PasswordCredential, Password-
     * Vault and the KeyCredential surface) lives in the own-name module,
     * checked after the Web* route above so those classes keep answering from
     * windows.security.authentication.web.core.dll. */
    if (!wcsncmp(classid, L"Windows.Security.Credentials.", 29))
    {
        *out = wcsdup(L"windows.security.credentials.dll");
        return S_OK;
    }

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
    if (!wcsncmp(classid, L"Windows.UI.Notifications.", 25))
    {
        *out = wcsdup(L"twinapi.appcore.dll");
        return S_OK;
    }

    /* Windows.Data.Xml.Dom.XmlDocument is the DOM the notification path builds its
     * toast payload into (IToastNotificationFactory::CreateToastNotification takes
     * the class), and Windows.Data.Xml.Xsl.XsltProcessor is its transform partner.
     * This tree's MSXML DOM provider, msxml6.dll, implements the classes'
     * DllGetActivationFactory over the msxml6 DOM, so route the namespace there for
     * the same unpackaged-prefix reason as the two routes above. */
    if (!wcsncmp(classid, L"Windows.Data.Xml.", 17))
    {
        *out = wcsdup(L"msxml6.dll");
        return S_OK;
    }

    if (!wcsncmp(classid, L"Windows.Security.Cryptography.", 30))
    {
        *out = wcsdup(L"cryptowinrt.dll");
        return S_OK;
    }

    /* PRM/MRT resources layer: .NET Native (mrt100/SharedLibrary System.SR),
     * Microsoft.UI.Xaml and the app's compiled ResourceManager.Current call
     * sites activate Windows.ApplicationModel.Resources.Core.ResourceContext
     * during startup (Calculator: 8x) and FailFast c0000602 when it is absent.
     * Windows.System.MemoryManager is co-hosted as a no-op stub (1x warning). */
    if (!wcsncmp(classid, L"Windows.ApplicationModel.Resources.Core.", 38) ||
        !wcscmp(classid, L"Windows.System.MemoryManager"))
    {
        *out = wcsdup(L"windows.applicationmodel.resources.core.dll");
        return S_OK;
    }

    /* MRM's ModernResourceProvider::Create liveness probe activates the dummy
     * class L"FakeClass.ClassName" straight through RoActivateInstance (not
     * via the IRuntimeProvider faces); the MWR provider module answers it with
     * an empty activation. */
    if (!wcscmp(classid, L"FakeClass.ClassName"))
    {
        *out = wcsdup(L"windows.applicationmodel.resources.dll");
        return S_OK;
    }

    /* Classes consumed during XAML control construction: they fall through to the
     * ActivatableClassId registry lookup (absent in this unpackaged prefix) and return
     * REGDB_E_CLASSNOTREG, stalling the UI thread before the WebView2 environment is
     * created.  Route them to the Wine modules that already export DllGetActivationFactory. */
    if (!wcsncmp(classid, L"Windows.UI.Xaml.", 16) ||
        !wcscmp(classid, L"Windows.UI.Xaml") ||
        !wcscmp(classid, L"Windows.UI.ColorHelper"))
    {
        *out = wcsdup(L"windows.ui.xaml.dll");
        return S_OK;
    }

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
    if (!wcscmp(classid, L"Microsoft.UI.Xaml.Application") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Window") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.PropertyMetadata") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.DependencyProperty") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Data.CollectionViewSource") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.PropertyPath") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.SizeHelper") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.Frame") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.Page") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.Grid") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.Canvas") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.Panel") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.Control") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.FrameworkElement") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.UIElement") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Hosting.ElementCompositionPreview") ||
        !wcscmp(classid, L"Microsoft.UI.Content.ContentExternalOutputLink") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Media.CompositionTarget") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Markup.XamlReader") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.RoutedEventArgs") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Media.SolidColorBrush") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.StackPanel") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.Border") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.RowDefinition") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.ColumnDefinition") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.RowDefinitionCollection") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.ColumnDefinitionCollection") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.ContentControl") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.Image") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.SwapChainPanel") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.UserControl") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.Button") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.TextBlock") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Controls.Viewbox") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Shapes.Rectangle") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.Style") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider") ||
        !wcscmp(classid, L"Microsoft.UI.Xaml"))
    {
        *out = wcsdup(L"windows.ui.xaml.dll");
        return S_OK;
    }

    if (!wcsncmp(classid, L"Windows.UI.ViewManagement.", 26) ||
        !wcsncmp(classid, L"Windows.UI.Core.", 16))
    {
        *out = wcsdup(L"windows.ui.dll");
        return S_OK;
    }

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
    if (!wcscmp(classid, L"Windows.UI.Composition.Compositor"))
    {
        *out = wcsdup(L"windows.ui.composition.dll");
        return S_OK;
    }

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
    if (!wcscmp(classid, L"Microsoft.UI.Composition.Compositor") ||
        !wcscmp(classid, L"Microsoft.UI.Composition.CompositionEasingFunction"))
    {
        *out = wcsdup(L"dcompi.dll");
        return S_OK;
    }

    if (!wcsncmp(classid, L"Windows.Foundation.", 19))
    {
        *out = wcsdup(L"wintypes.dll");
        return S_OK;
    }

    if (!wcsncmp(classid, L"Windows.Storage.ApplicationData", 29))
    {
        *out = wcsdup(L"windows.storage.applicationdata.dll");
        return S_OK;
    }

    /* Microsoft.Web.WebView2.Core.* is an unpackaged native WinRT server shipped
     * side-by-side by the app.  It is resolved through the ActivatableClassId\DllPath
     * registry mapping (absolute path) below, so that the server loads regardless of
     * the activating process's own application directory. */

    if (!wcsncmp(classid, L"Windows.System.Threading.", 25))
    {
        *out = wcsdup(L"windows.system.threading.dll");
        return S_OK;
    }

    if (!wcsncmp(classid, L"Windows.ApplicationModel.Calls.", 31))
    {
        *out = wcsdup(L"windows.applicationmodel.calls.dll");
        return S_OK;
    }

    if (!wcsncmp(classid, L"Windows.Web.Http.", 17))
    {
        *out = wcsdup(L"windows.web.dll");
        return S_OK;
    }

    if (!wcsncmp(classid, L"Windows.Networking.Sockets.", 27))
    {
        *out = wcsdup(L"windows.networking.sockets.dll");
        return S_OK;
    }

    if (!wcsncmp(classid, L"Windows.Media.Editing.", 22) ||
        !wcsncmp(classid, L"Windows.Media.Transcoding.", 26) ||
        !wcsncmp(classid, L"Windows.Media.ClosedCaptioning.", 31) ||
        !wcsncmp(classid, L"Windows.Media.Audio.", 20))
    {
        *out = wcsdup(L"windows.media.dll");
        return S_OK;
    }

    if (!wcsncmp(classid, L"Windows.Storage.Streams.", 24) ||
        !wcsncmp(classid, L"Windows.Storage.Pickers.", 24))
    {
        *out = wcsdup(L"windows.storage.dll");
        return S_OK;
    }

    if (!wcscmp(classid, L"Windows.Storage.StorageFile") ||
        !wcscmp(classid, L"Windows.Storage.StorageFolder") ||
        !wcscmp(classid, L"Windows.Storage.FileIO") ||
        !wcscmp(classid, L"Windows.Storage.PathIO"))
    {
        *out = wcsdup(L"windows.storage.dll");
        return S_OK;
    }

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
    if (!wcscmp(classid, L"Windows.System.Profile.EducationSettings"))
    {
        *out = wcsdup(L"windows.system.profile.dll");
        return S_OK;
    }

    /* Windows.System.Profile.WindowsIntegrityPolicy is the fourth app-visible
     * probe of the namespace that has no ActivatableClassId key in the prefix:
     * the Microsoft Store asks for its statics at startup and retry-loops on the
     * REGDB_E_CLASSNOTREG answer. Route it to the builtin module that
     * implements the class' DllGetActivationFactory, in the exact style of the
     * EducationSettings route above. Exact-match, so that SystemId,
     * SystemManufacturers and Analytics retain the registry lookup. */
    if (!wcscmp(classid, L"Windows.System.Profile.WindowsIntegrityPolicy"))
    {
        *out = wcsdup(L"windows.system.profile.dll");
        return S_OK;
    }

    if (!wcscmp(classid, L"Windows.Devices.Input.PenDevice"))
    {
        *out = wcsdup(L"windows.devices.input.dll");
        return S_OK;
    }

    /* Windows.Devices.Geolocation.* (Geolocator, Geoposition, Geocoordinate) is the
     * location surface WhatsApp-style WinUI apps probe at startup: the Geolocator
     * probe retry-loops on the REGDB_E_CLASSNOTREG answer.  Route the whole
     * namespace to the own-name builtin module that implements the classes'
     * DllGetActivationFactory, in the exact style of the routes above. */
    if (!wcsncmp(classid, L"Windows.Devices.Geolocation.", 28))
    {
        *out = wcsdup(L"windows.devices.geolocation.dll");
        return S_OK;
    }

    if (!wcscmp(classid, L"Windows.System.User"))
    {
        *out = wcsdup(L"windows.system.dll");
        return S_OK;
    }

    if (!wcscmp(classid, L"Windows.System.DispatcherQueue") ||
        !wcscmp(classid, L"Windows.System.DispatcherQueueController") ||
        !wcscmp(classid, L"Microsoft.UI.Dispatching.DispatcherQueue") ||
        !wcscmp(classid, L"Microsoft.UI.Dispatching.DispatcherQueueController"))
    {
        *out = wcsdup(L"coremessaging.dll");
        return S_OK;
    }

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
    if (!wcsncmp( classid, L"Microsoft.Windows.ApplicationModel.Resources.", 45 ))
    {
        if (SUCCEEDED( seed_dllpath_from_classid( classid, out )) && *out) return S_OK;
        *out = wcsdup(L"windows.applicationmodel.resources.core.dll");
        return S_OK;
    }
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
    if (!wcsncmp( classid, L"Microsoft.Windows.Globalization.", 32 ))
    {
        *out = wcsdup(L"windows.globalization.dll");
        return S_OK;
    }
    if (!wcsncmp( classid, L"Microsoft.Windows.AppLifecycle.", 31 ))
    {
        *out = wcsdup(L"twinapi.appcore.dll");
        return S_OK;
    }
    if (!wcsncmp( classid, L"Microsoft.Windows.AppNotifications.", 35 ))
    {
        *out = wcsdup(L"twinapi.appcore.dll");
        return S_OK;
    }
    if (!wcsncmp( classid, L"Microsoft.Windows.Storage.ApplicationData", 41 ))
    {
        *out = wcsdup(L"windows.storage.applicationdata.dll");
        return S_OK;
    }
    if (!wcsncmp( classid, L"Microsoft.Windows.ApplicationModel.WindowsAppRuntime.", 53 ) ||
        !wcsncmp( classid, L"Microsoft.Windows.ApplicationModel.DynamicDependency.", 53 ) ||
        !wcsncmp( classid, L"Windows.ApplicationModel.Store.", 31 ) ||
        !wcsncmp( classid, L"Windows.Services.Store.", 23 ))
    {
        *out = wcsdup(L"windows.applicationmodel.dll");
        return S_OK;
    }
    /* Both deployment namespaces answer from appxdeploymentclient: the
     * WinAppSDK Microsoft.Windows.Management.Deployment.* classes and the
     * standard UWP Windows.Management.Deployment.PackageManager that
     * unpackaged app (and the Store) activate; without the plain namespace
     * route the class falls to the registry and answers REGDB_E_CLASSNOTREG
     * in a prefix that ships no appxdeploymentclient registration. */
    if (!wcsncmp( classid, L"Microsoft.Windows.Management.Deployment.", 40 ) ||
        !wcsncmp( classid, L"Windows.Management.Deployment.", 30 ))
    {
        *out = wcsdup(L"appxdeploymentclient.dll");
        return S_OK;
    }
    if (!wcsncmp( classid, L"Microsoft.Windows.PushNotifications.", 36))
    {
        *out = wcsdup(L"windows.networking.pushnotifications.dll");
        return S_OK;
    }
    if (!wcsncmp( classid, L"Microsoft.Windows.System.EnvironmentManager", 43 ))
    {
        *out = wcsdup(L"windows.system.dll");
        return S_OK;
    }
    if (!wcsncmp( classid, L"Microsoft.Windows.Security.AccessControl.", 41 ))
    {
        *out = wcsdup(L"cryptowinrt.dll");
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
            size_t len, i;

            if (keep_builtin_winui_xaml() && !wcsncmp( classid, L"Microsoft.UI.Xaml.", 18 ))
            {
                *out = wcsdup( L"windows.ui.xaml.dll" );
                class_lib_cache_store( classid, *out, S_OK );
                return S_OK;
            }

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
                        return S_OK;
                    }
                }
            }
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
        *out = iface;
        IActivationFactory_AddRef( impl->inner );
        return S_OK;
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

    if (!factory || !class_is_agile( classid )) return factory;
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
static HRESULT resolve_activation_factory(HSTRING classid, IActivationFactory **factory, HMODULE *module,
                                          PFNGETACTIVATIONFACTORY *pfn_out, HMODULE *pfn_mod_out)
{
    PFNGETACTIVATIONFACTORY pDllGetActivationFactory;
    PFNGETACTIVATIONFACTORY registered_callback;
    const WCHAR *raw = WindowsGetStringRawBuffer(classid, NULL);
    IActivationFactory *result;
    WCHAR *library;
    HRESULT hr;

    *factory = NULL;
    *module = NULL;
    if (pfn_out) *pfn_out = NULL;
    if (pfn_mod_out) *pfn_mod_out = NULL;

    TRACE("resolve_activation_factory: %s\n", debugstr_w(raw));

    if (!wcscmp(raw, L"Windows.ApplicationModel.Resources.ResourceLoader"))
    {
        HMODULE hMod = LoadLibraryW(L"twinapi.appcore.dll");
        if (hMod)
        {
            PFNGETACTIVATIONFACTORY pfn = (void *)GetProcAddress(hMod, "DllGetActivationFactory");
            if (pfn && SUCCEEDED(pfn(classid, &result)))
            {
                /* twinapi.appcore.dll stays loaded, as it did in RoGetActivationFactory:
                 * the factory's code lives in it. */
                hr = IActivationFactory_QueryInterface(result, &IID_IActivationFactory, (void **)&result);
                IActivationFactory_Release(result);
                if (SUCCEEDED(hr))
                {
                    *factory = result;
                    if (pfn_out) *pfn_out = pfn;
                    if (pfn_mod_out) *pfn_mod_out = hMod;
                    return S_OK;
                }
                return hr;
            }
        }
    }

    if (FAILED(hr = ensure_mta()))
        return hr;

    if (!wcscmp(raw, L"Windows.System.UserProfile.DiagnosticsSettings"))
    {
        TRACE("No activation factory for %s\n", debugstr_hstring(classid));
        return REGDB_E_CLASSNOTREG;
    }

    if (find_registered_factory(raw, &registered_callback))
    {
        /* The process registered this class itself (RoRegisterActivationFactories):
         * that registration outranks the routes and the ActivatableClassId registry,
         * it is the process's own statement about its classes. */
        TRACE("registered factory answers %s\n", debugstr_hstring(classid));
        hr = registered_callback(classid, factory);
        if (SUCCEEDED(hr))
        {
            if (pfn_out) *pfn_out = registered_callback;
            if (pfn_mod_out) *pfn_mod_out = NULL;
        }
        return hr;
    }

    hr = get_library_for_classid(raw, &library);
    if (FAILED(hr))
    {
        ERR("Failed to find library for %s\n", debugstr_hstring(classid));
        return hr;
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
            hr = CoCreateInstance( &clsid, NULL, CLSCTX_LOCAL_SERVER, &IID_IActivationFactory, (void **)factory );
        else
            hr = CoCreateInstance( (REFCLSID)raw, NULL, CLSCTX_LOCAL_SERVER, &IID_IActivationFactory, (void **)factory );
        return hr;
    }

    if (!(*module = LoadLibraryW(library)))
    {
        const WCHAR *base = wcsrchr(library, '\\');
        if (base && base[1])
            *module = LoadLibraryW(base + 1);
    }
    if (!*module)
    {
        ERR("Failed to load module %s\n", debugstr_w(library));
        hr = HRESULT_FROM_WIN32(GetLastError());
        free(library);
        return hr;
    }

    if (!(pDllGetActivationFactory = (void *)GetProcAddress(*module, "DllGetActivationFactory")))
    {
        ERR("Module %s does not implement DllGetActivationFactory\n", debugstr_w(library));
        free(library);
        return E_FAIL;
    }

    TRACE("Found library %s for class %s\n", debugstr_w(library), debugstr_hstring(classid));

    hr = pDllGetActivationFactory(classid, factory);
    TRACE( "pDllGetActivationFactory(%s) in %s -> hr %#lx, factory %p\n", debugstr_w(raw), debugstr_w(library), hr, *factory );
    if (FAILED(hr))
    {
        WCHAR *seed_lib = NULL;
        if (SUCCEEDED(read_seed_dllpath(HKEY_LOCAL_MACHINE, raw, &seed_lib)) && seed_lib)
        {
            if (wcsicmp(library, seed_lib) != 0)
            {
                HMODULE seed_mod = LoadLibraryW(seed_lib);
                if (seed_mod)
                {
                    PFNGETACTIVATIONFACTORY seed_pfn = (void *)GetProcAddress(seed_mod, "DllGetActivationFactory");
                    if (seed_pfn && SUCCEEDED(seed_pfn(classid, factory)))
                    {
                        TRACE("Class %s found in fallback seed %s\n", wine_dbgstr_hstring(classid), debugstr_w(seed_lib));
                        free(seed_lib);
                        free(library);
                        *module = seed_mod;
                        if (pfn_out) *pfn_out = seed_pfn;
                        if (pfn_mod_out) *pfn_mod_out = seed_mod;
                        return S_OK;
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
        if (pfn_out) *pfn_out = pDllGetActivationFactory;
        if (pfn_mod_out) *pfn_mod_out = *module;
    }
    free(library);
    return hr;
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

    hr = resolve_activation_factory(classid, &factory, &module, &provider_pfn, &pfn_mod);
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

    hr = resolve_activation_factory(activatable_class_id, factory, &module, NULL, NULL);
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
    const WCHAR *tick = wcschr( name, L'`' );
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
    UINT32 index = 0;
    BYTE hash[20];
    GUID guid;
    HRESULT hr;

    TRACE( "%u %p %p %p %p\n", name_element_count, name_elements, meta_data_locator, iid, hiid );

    if (hiid) *hiid = INVALID_HANDLE_VALUE;
    if (!iid || !name_elements || !name_element_count) return E_INVALIDARG;
    *iid = GUID_NULL;

    if (!(buf.data = malloc( buf.size = 128 ))) return E_OUTOFMEMORY;

    /* A single non-generic element resolves to the element's own metadata IID. */
    if (!wcschr( name_elements[0], L'`' ))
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
     * RoGetActivationFactory, demoted with it. */
    TRACE("(%s, %p)\n", wine_dbgstr_hstring(classid), instance);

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

    sep = wcschr(raw, L',');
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
            int prefix_len = dot - classid + 1;
            swprintf(synthesized, ARRAY_SIZE(synthesized), L"%.*ls__%lsActivationFactory",
                     prefix_len, classid, dot + 1);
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
