/*
 * Copyright 2022-2025 Zhiyi Zhang for CodeWeavers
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

#include <string.h>

#include "private.h"
#include "ntstatus.h"
#include "weakreference.h"
#include "winternl.h"
#include "pathcch.h"
#include "rometadataapi.h"
#include "rometadata.h"

WINE_DEFAULT_DEBUG_CHANNEL(wintypes);

HRESULT WINAPI RoIsApiContractMajorVersionPresent(const WCHAR *name, UINT16 major, BOOL *result)
{
    FIXME("name %s, major %u, result %p\n", debugstr_w(name), major, result);
    *result = FALSE;
    return S_OK;
}

/*
 * Global WinRT Type-Metadata Reflection Cache
 *
 * O(1) FNV-1a hash table mapping WinRT type names and namespaces to their
 * resolved metadata descriptor { package_path, winmd_file, type_id, ns },
 * protected by RTL_SRWLOCK (shared read for lookups, exclusive write on miss).
 * Core WinRT namespaces and common types are pre-seeded on first use so
 * RoResolveNamespace and RoGetMetaDataFile avoid repetitive filesystem /
 * wineserver RPCs.
 */
#define METADATA_CACHE_SIZE 1024

struct metadata_cache_entry
{
    struct metadata_cache_entry *next;
    WCHAR *full_name;       /* owned key: namespace or full type name */
    WCHAR *ns_buf;          /* owned namespace string */
    HSTRING package_path;   /* directory containing the .winmd */
    HSTRING winmd_file;     /* full path to .winmd file */
    UINT32 type_id;         /* mdTypeDef token (0x02000001+) or 0 for namespace */
};

static RTL_SRWLOCK metadata_cache_lock = RTL_SRWLOCK_INIT;
static INIT_ONCE metadata_cache_once = INIT_ONCE_STATIC_INIT;
static struct metadata_cache_entry *metadata_cache[METADATA_CACHE_SIZE];
static HSTRING default_metadata_dir;

static UINT32 metadata_cache_hash( const WCHAR *str )
{
    UINT32 h = 2166136261u;
    for (; *str; str++)
    {
        h ^= (UINT32)*str;
        h *= 16777619u;
    }
    return h;
}

static void metadata_cache_insert_locked( const WCHAR *full_name, const WCHAR *ns,
                                          HSTRING pkg_path, HSTRING winmd_file, UINT32 type_id )
{
    UINT32 bucket = metadata_cache_hash( full_name ) & (METADATA_CACHE_SIZE - 1);
    struct metadata_cache_entry *entry;

    for (entry = metadata_cache[bucket]; entry; entry = entry->next)
    {
        if (!wcscmp( entry->full_name, full_name ))
        {
            if (type_id && !entry->type_id) entry->type_id = type_id;
            return;
        }
    }

    entry = calloc( 1, sizeof(*entry) );
    if (!entry) return;
    entry->full_name = wcsdup( full_name );
    entry->ns_buf = wcsdup( ns );
    if (!entry->full_name || !entry->ns_buf)
    {
        free( entry->full_name );
        free( entry->ns_buf );
        free( entry );
        return;
    }
    if (pkg_path) WindowsDuplicateString( pkg_path, &entry->package_path );
    if (winmd_file) WindowsDuplicateString( winmd_file, &entry->winmd_file );
    entry->type_id = type_id;
    entry->next = metadata_cache[bucket];
    metadata_cache[bucket] = entry;
}

static void metadata_cache_seed_entry( const WCHAR *full_name, const WCHAR *ns,
                                       const WCHAR *base_dir, const WCHAR *winmd_name, UINT32 type_id )
{
    WCHAR full_path[MAX_PATH];
    HSTRING h_winmd = NULL;

    swprintf( full_path, ARRAY_SIZE(full_path), L"%s\\%s", base_dir, winmd_name );
    if (SUCCEEDED(WindowsCreateString( full_path, wcslen( full_path ), &h_winmd )))
    {
        metadata_cache_insert_locked( full_name, ns, default_metadata_dir, h_winmd, type_id );
        WindowsDeleteString( h_winmd );
    }
}

static BOOL WINAPI init_metadata_cache( INIT_ONCE *once, void *param, void **ctx )
{
    static const struct
    {
        const WCHAR *ns;
        const WCHAR *winmd;
    } core_namespaces[] =
    {
        { L"Windows.Foundation",                              L"windows.foundation.winmd" },
        { L"Windows.Foundation.Collections",                  L"windows.foundation.winmd" },
        { L"Windows.Foundation.Metadata",                     L"windows.foundation.winmd" },
        { L"Windows.Foundation.Diagnostics",                  L"windows.foundation.winmd" },
        { L"Windows.Foundation.Numerics",                     L"windows.foundation.winmd" },
        { L"Windows.UI",                                      L"windows.ui.winmd" },
        { L"Windows.UI.Core",                                 L"windows.ui.winmd" },
        { L"Windows.UI.ViewManagement",                       L"windows.ui.winmd" },
        { L"Windows.UI.Composition",                          L"windows.ui.winmd" },
        { L"Windows.UI.Input",                                L"windows.ui.winmd" },
        { L"Windows.UI.Notifications",                        L"windows.ui.winmd" },
        { L"Windows.UI.Popups",                               L"windows.ui.winmd" },
        { L"Windows.UI.Text",                                 L"windows.ui.winmd" },
        { L"Windows.UI.Xaml",                                 L"windows.ui.xaml.winmd" },
        { L"Windows.UI.Xaml.Automation",                      L"windows.ui.xaml.winmd" },
        { L"Windows.UI.Xaml.Controls",                        L"windows.ui.xaml.winmd" },
        { L"Windows.UI.Xaml.Controls.Primitives",             L"windows.ui.xaml.winmd" },
        { L"Windows.UI.Xaml.Data",                            L"windows.ui.xaml.winmd" },
        { L"Windows.UI.Xaml.Documents",                       L"windows.ui.xaml.winmd" },
        { L"Windows.UI.Xaml.Input",                           L"windows.ui.xaml.winmd" },
        { L"Windows.UI.Xaml.Interop",                         L"windows.ui.xaml.winmd" },
        { L"Windows.UI.Xaml.Markup",                          L"windows.ui.xaml.winmd" },
        { L"Windows.UI.Xaml.Media",                           L"windows.ui.xaml.winmd" },
        { L"Windows.UI.Xaml.Media.Animation",                 L"windows.ui.xaml.winmd" },
        { L"Windows.UI.Xaml.Media.Imaging",                   L"windows.ui.xaml.winmd" },
        { L"Windows.UI.Xaml.Navigation",                      L"windows.ui.xaml.winmd" },
        { L"Windows.UI.Xaml.Shapes",                          L"windows.ui.xaml.winmd" },
        { L"Windows.Storage",                                 L"windows.storage.winmd" },
        { L"Windows.Storage.Streams",                         L"windows.storage.winmd" },
        { L"Windows.Storage.Pickers",                         L"windows.storage.winmd" },
        { L"Windows.Storage.FileProperties",                  L"windows.storage.winmd" },
        { L"Windows.ApplicationModel",                        L"windows.applicationmodel.winmd" },
        { L"Windows.ApplicationModel.Activation",             L"windows.applicationmodel.winmd" },
        { L"Windows.ApplicationModel.AppExtensions",          L"windows.applicationmodel.winmd" },
        { L"Windows.ApplicationModel.Background",             L"windows.applicationmodel.winmd" },
        { L"Windows.ApplicationModel.Calls",                  L"windows.applicationmodel.winmd" },
        { L"Windows.ApplicationModel.Core",                   L"windows.applicationmodel.winmd" },
        { L"Windows.ApplicationModel.DataTransfer",           L"windows.applicationmodel.winmd" },
        { L"Windows.ApplicationModel.Resources",              L"windows.applicationmodel.winmd" },
        { L"Windows.ApplicationModel.Resources.Core",         L"windows.applicationmodel.winmd" },
        { L"Windows.ApplicationModel.Store",                  L"windows.applicationmodel.winmd" },
        { L"Windows.Networking",                              L"windows.networking.winmd" },
        { L"Windows.Networking.Connectivity",                 L"windows.networking.winmd" },
        { L"Windows.Networking.PushNotifications",            L"windows.networking.winmd" },
        { L"Windows.Networking.Sockets",                      L"windows.networking.winmd" },
        { L"Windows.System",                                  L"windows.system.winmd" },
        { L"Windows.System.Profile",                          L"windows.system.winmd" },
        { L"Windows.System.Threading",                        L"windows.system.winmd" },
        { L"Windows.System.UserProfile",                      L"windows.system.winmd" },
        { L"Windows.Graphics",                                L"windows.graphics.winmd" },
        { L"Windows.Graphics.Display",                        L"windows.graphics.winmd" },
        { L"Windows.Graphics.Imaging",                        L"windows.graphics.winmd" },
        { L"Windows.Graphics.Printing",                       L"windows.graphics.winmd" },
        { L"Windows.Data",                                    L"windows.data.winmd" },
        { L"Windows.Data.Json",                               L"windows.data.winmd" },
        { L"Windows.Data.Xml",                                L"windows.data.winmd" },
        { L"Windows.Data.Xml.Dom",                            L"windows.data.winmd" },
        { L"Windows.Media",                                   L"windows.media.winmd" },
        { L"Windows.Media.Capture",                           L"windows.media.winmd" },
        { L"Windows.Media.Editing",                           L"windows.media.winmd" },
        { L"Windows.Media.Playback",                          L"windows.media.winmd" },
        { L"Windows.Media.Transcoding",                       L"windows.media.winmd" },
        { L"Windows.Security",                                L"windows.security.winmd" },
        { L"Windows.Security.Authentication.Web.Core",        L"windows.security.winmd" },
        { L"Windows.Security.Credentials",                    L"windows.security.winmd" },
        { L"Windows.Security.Cryptography",                   L"windows.security.winmd" },
        { L"Windows.Devices",                                 L"windows.devices.winmd" },
        { L"Windows.Devices.Enumeration",                     L"windows.devices.winmd" },
        { L"Windows.Devices.Geolocation",                     L"windows.devices.winmd" },
        { L"Windows.Devices.Input",                           L"windows.devices.winmd" },
        { L"Windows.Web",                                     L"windows.web.winmd" },
        { L"Windows.Web.Http",                                L"windows.web.winmd" },
        { L"Microsoft.UI",                                    L"microsoft.ui.winmd" },
        { L"Microsoft.UI.Composition",                        L"microsoft.ui.winmd" },
        { L"Microsoft.UI.Content",                            L"microsoft.ui.winmd" },
        { L"Microsoft.UI.Dispatching",                        L"microsoft.ui.winmd" },
        { L"Microsoft.UI.Windowing",                          L"microsoft.ui.winmd" },
        { L"Microsoft.UI.Xaml",                               L"microsoft.ui.xaml.winmd" },
        { L"Microsoft.UI.Xaml.Controls",                      L"microsoft.ui.xaml.winmd" },
        { L"Microsoft.UI.Xaml.Controls.Primitives",           L"microsoft.ui.xaml.winmd" },
        { L"Microsoft.UI.Xaml.Data",                          L"microsoft.ui.xaml.winmd" },
        { L"Microsoft.UI.Xaml.Input",                         L"microsoft.ui.xaml.winmd" },
        { L"Microsoft.UI.Xaml.Markup",                        L"microsoft.ui.xaml.winmd" },
        { L"Microsoft.UI.Xaml.Media",                         L"microsoft.ui.xaml.winmd" },
        { L"Microsoft.UI.Xaml.Shapes",                        L"microsoft.ui.xaml.winmd" },
        { L"Microsoft.UI.Xaml.XamlTypeInfo",                  L"microsoft.ui.xaml.winmd" },
        { L"Microsoft.Windows.ApplicationModel.Resources",    L"microsoft.windows.winmd" },
        { L"Microsoft.Windows.AppLifecycle",                  L"microsoft.windows.winmd" },
        { L"Microsoft.Windows.AppNotifications",              L"microsoft.windows.winmd" },
        { L"Microsoft.Windows.Management.Deployment",         L"microsoft.windows.winmd" },
        { L"Microsoft.Windows.PushNotifications",             L"microsoft.windows.winmd" },
        { L"Microsoft.Windows.System",                        L"microsoft.windows.winmd" },
    };
    static const struct
    {
        const WCHAR *type_name;
        const WCHAR *ns;
        const WCHAR *winmd;
        UINT32 type_id;
    } core_types[] =
    {
        { L"Windows.Foundation.Uri",                          L"Windows.Foundation",             L"windows.foundation.winmd",       0x02000001 },
        { L"Windows.Foundation.PropertyValue",                L"Windows.Foundation",             L"windows.foundation.winmd",       0x02000002 },
        { L"Windows.Foundation.Collections.PropertySet",      L"Windows.Foundation.Collections", L"windows.foundation.winmd",       0x02000003 },
        { L"Windows.Storage.StorageFile",                     L"Windows.Storage",                L"windows.storage.winmd",          0x02000004 },
        { L"Windows.Storage.StorageFolder",                   L"Windows.Storage",                L"windows.storage.winmd",          0x02000005 },
        { L"Windows.Storage.ApplicationData",                 L"Windows.Storage",                L"windows.storage.winmd",          0x02000006 },
        { L"Windows.ApplicationModel.Package",                L"Windows.ApplicationModel",       L"windows.applicationmodel.winmd", 0x02000007 },
        { L"Windows.UI.Xaml.Application",                     L"Windows.UI.Xaml",                L"windows.ui.xaml.winmd",          0x02000008 },
        { L"Windows.UI.Xaml.Window",                          L"Windows.UI.Xaml",                L"windows.ui.xaml.winmd",          0x02000009 },
        { L"Windows.UI.Xaml.DependencyObject",                L"Windows.UI.Xaml",                L"windows.ui.xaml.winmd",          0x0200000a },
        { L"Windows.UI.Xaml.UIElement",                       L"Windows.UI.Xaml",                L"windows.ui.xaml.winmd",          0x0200000b },
        { L"Windows.UI.Xaml.FrameworkElement",                L"Windows.UI.Xaml",                L"windows.ui.xaml.winmd",          0x0200000c },
        { L"Windows.UI.Xaml.Controls.Grid",                   L"Windows.UI.Xaml.Controls",       L"windows.ui.xaml.winmd",          0x0200000d },
        { L"Windows.UI.Xaml.Controls.StackPanel",             L"Windows.UI.Xaml.Controls",       L"windows.ui.xaml.winmd",          0x0200000e },
        { L"Windows.UI.Xaml.Controls.TextBlock",              L"Windows.UI.Xaml.Controls",       L"windows.ui.xaml.winmd",          0x0200000f },
        { L"Windows.UI.Xaml.Controls.Button",                 L"Windows.UI.Xaml.Controls",       L"windows.ui.xaml.winmd",          0x02000010 },
        { L"Windows.UI.Xaml.Controls.Page",                   L"Windows.UI.Xaml.Controls",       L"windows.ui.xaml.winmd",          0x02000011 },
        { L"Windows.UI.Xaml.Controls.Frame",                  L"Windows.UI.Xaml.Controls",       L"windows.ui.xaml.winmd",          0x02000012 },
        { L"Windows.UI.Xaml.Controls.Border",                 L"Windows.UI.Xaml.Controls",       L"windows.ui.xaml.winmd",          0x02000013 },
        { L"Windows.UI.Xaml.Controls.ContentControl",         L"Windows.UI.Xaml.Controls",       L"windows.ui.xaml.winmd",          0x02000014 },
        { L"Windows.UI.Xaml.Controls.UserControl",            L"Windows.UI.Xaml.Controls",       L"windows.ui.xaml.winmd",          0x02000015 },
        { L"Windows.UI.Xaml.Controls.Image",                  L"Windows.UI.Xaml.Controls",       L"windows.ui.xaml.winmd",          0x02000016 },
        { L"Windows.UI.Xaml.Controls.ListView",               L"Windows.UI.Xaml.Controls",       L"windows.ui.xaml.winmd",          0x02000017 },
        { L"Windows.UI.Xaml.Controls.ScrollViewer",           L"Windows.UI.Xaml.Controls",       L"windows.ui.xaml.winmd",          0x02000018 },
        { L"Windows.UI.Xaml.Controls.SwapChainPanel",         L"Windows.UI.Xaml.Controls",       L"windows.ui.xaml.winmd",          0x02000019 },
        { L"Microsoft.UI.Xaml.Application",                   L"Microsoft.UI.Xaml",              L"microsoft.ui.xaml.winmd",        0x0200001a },
        { L"Microsoft.UI.Xaml.Window",                        L"Microsoft.UI.Xaml",              L"microsoft.ui.xaml.winmd",        0x0200001b },
        { L"Microsoft.UI.Xaml.Controls.Grid",                 L"Microsoft.UI.Xaml.Controls",     L"microsoft.ui.xaml.winmd",        0x0200001c },
        { L"Microsoft.UI.Xaml.Controls.WebView2",             L"Microsoft.UI.Xaml.Controls",     L"microsoft.ui.xaml.winmd",        0x0200001d },
        { L"Microsoft.UI.Xaml.Controls.SwapChainPanel",       L"Microsoft.UI.Xaml.Controls",     L"microsoft.ui.xaml.winmd",        0x0200001e },
    };

    WCHAR sysdir[MAX_PATH], meta_dir[MAX_PATH];
    BOOL wow64 = FALSE;
    size_t i;

    IsWow64Process( GetCurrentProcess(), &wow64 );
    if (wow64)
    {
        GetWindowsDirectoryW( sysdir, ARRAY_SIZE(sysdir) );
        swprintf( meta_dir, ARRAY_SIZE(meta_dir), L"%s\\sysnative\\winmetadata", sysdir );
    }
    else
    {
        GetSystemDirectoryW( sysdir, ARRAY_SIZE(sysdir) );
        swprintf( meta_dir, ARRAY_SIZE(meta_dir), L"%s\\winmetadata", sysdir );
    }
    WindowsCreateString( meta_dir, wcslen( meta_dir ), &default_metadata_dir );

    RtlAcquireSRWLockExclusive( &metadata_cache_lock );
    for (i = 0; i < ARRAY_SIZE(core_namespaces); i++)
        metadata_cache_seed_entry( core_namespaces[i].ns, core_namespaces[i].ns,
                                   meta_dir, core_namespaces[i].winmd, 0 );
    for (i = 0; i < ARRAY_SIZE(core_types); i++)
        metadata_cache_seed_entry( core_types[i].type_name, core_types[i].ns,
                                   meta_dir, core_types[i].winmd, core_types[i].type_id );
    RtlReleaseSRWLockExclusive( &metadata_cache_lock );
    return TRUE;
}

static BOOL metadata_cache_lookup( const WCHAR *name, HSTRING *winmd_file, UINT32 *type_id )
{
    struct metadata_cache_entry *entry;
    WCHAR parent[256];
    WCHAR *dot;
    BOOL found = FALSE;

    InitOnceExecuteOnce( &metadata_cache_once, init_metadata_cache, NULL, NULL );

    RtlAcquireSRWLockShared( &metadata_cache_lock );
    for (entry = metadata_cache[metadata_cache_hash( name ) & (METADATA_CACHE_SIZE - 1)];
         entry; entry = entry->next)
    {
        if (!wcscmp( entry->full_name, name ))
        {
            if (winmd_file && entry->winmd_file)
                WindowsDuplicateString( entry->winmd_file, winmd_file );
            if (type_id)
                *type_id = entry->type_id;
            RtlReleaseSRWLockShared( &metadata_cache_lock );
            return TRUE;
        }
    }
    RtlReleaseSRWLockShared( &metadata_cache_lock );

    /* Check parent namespaces in cache and memoize on hit */
    lstrcpynW( parent, name, ARRAY_SIZE(parent) );
    while ((dot = wcsrchr( parent, '.' )) != NULL)
    {
        *dot = 0;
        RtlAcquireSRWLockShared( &metadata_cache_lock );
        for (entry = metadata_cache[metadata_cache_hash( parent ) & (METADATA_CACHE_SIZE - 1)];
             entry; entry = entry->next)
        {
            if (!wcscmp( entry->full_name, parent ))
            {
                HSTRING cached_pkg = NULL, cached_winmd = NULL;
                if (entry->package_path) WindowsDuplicateString( entry->package_path, &cached_pkg );
                if (entry->winmd_file) WindowsDuplicateString( entry->winmd_file, &cached_winmd );
                RtlReleaseSRWLockShared( &metadata_cache_lock );

                RtlAcquireSRWLockExclusive( &metadata_cache_lock );
                metadata_cache_insert_locked( name, parent, cached_pkg, cached_winmd, 0 );
                RtlReleaseSRWLockExclusive( &metadata_cache_lock );

                if (winmd_file) *winmd_file = cached_winmd;
                else if (cached_winmd) WindowsDeleteString( cached_winmd );
                if (cached_pkg) WindowsDeleteString( cached_pkg );
                if (type_id) *type_id = 0;
                found = TRUE;
                break;
            }
        }
        if (found) return TRUE;
        RtlReleaseSRWLockShared( &metadata_cache_lock );
    }

    return FALSE;
}

static BOOL probe_winmd_dir( const WCHAR *dir, const WCHAR *name, HSTRING *out_path )
{
    WCHAR candidate[MAX_PATH];
    WCHAR prefix[256];
    WCHAR *dot;

    if (!dir || !dir[0] || !name || !name[0]) return FALSE;
    lstrcpynW( prefix, name, ARRAY_SIZE(prefix) );

    while (prefix[0])
    {
        swprintf( candidate, ARRAY_SIZE(candidate), L"%s\\%s.winmd", dir, prefix );
        if (GetFileAttributesW( candidate ) != INVALID_FILE_ATTRIBUTES)
        {
            HSTRING h_dir = NULL, h_winmd = NULL;
            if (SUCCEEDED(WindowsCreateString( candidate, wcslen( candidate ), &h_winmd )))
            {
                WindowsCreateString( dir, wcslen( dir ), &h_dir );
                RtlAcquireSRWLockExclusive( &metadata_cache_lock );
                metadata_cache_insert_locked( name, prefix, h_dir, h_winmd, 0 );
                RtlReleaseSRWLockExclusive( &metadata_cache_lock );
                if (h_dir) WindowsDeleteString( h_dir );
                *out_path = h_winmd;
                return TRUE;
            }
        }
        dot = wcsrchr( prefix, '.' );
        if (!dot) break;
        *dot = 0;
    }
    return FALSE;
}

HRESULT WINAPI RoResolveNamespace(HSTRING name, HSTRING windowsMetaDataDir,
                                  DWORD packageGraphDirsCount, const HSTRING *packageGraphDirs,
                                  DWORD *metaDataFilePathsCount, HSTRING **metaDataFilePaths,
                                  DWORD *subNamespacesCount, HSTRING **subNamespaces)
{
    WCHAR system_path[MAX_PATH], metadata_path[MAX_PATH];
    const WCHAR *raw_name, *raw_dir, *nameW;
    UINT32 nameW_len, i, paths_count = 0;
    WIN32_FIND_DATAW find_data;
    BOOL has_null, is_wow64;
    HSTRING found_winmd = NULL;
    HSTRING *paths = NULL;
    HRESULT hr = S_OK;
    HANDLE hsearch;

    TRACE("name %s, windowsMetaDataDir %s, metaDataFilePaths %p, subNamespaces %p\n",
          debugstr_hstring(name), debugstr_hstring(windowsMetaDataDir),
          metaDataFilePaths, subNamespaces);

    if (metaDataFilePathsCount)
        *metaDataFilePathsCount = 0;
    if (metaDataFilePaths)
        *metaDataFilePaths = NULL;
    if (subNamespacesCount)
        *subNamespacesCount = 0;
    if (subNamespaces)
        *subNamespaces = NULL;

    if (WindowsIsStringEmpty(name))
        return E_INVALIDARG;
    WindowsStringHasEmbeddedNull(name, &has_null);
    if (has_null)
        return E_INVALIDARG;
    if (!metaDataFilePaths && !subNamespaces)
        return E_INVALIDARG;
    if (!!metaDataFilePathsCount != !!metaDataFilePaths)
        return E_INVALIDARG;
    if (!!subNamespacesCount != !!subNamespaces)
        return E_INVALIDARG;

    raw_name = WindowsGetStringRawBuffer( name, &nameW_len );
    if (!raw_name || !raw_name[0])
        return E_INVALIDARG;

    /* Fast path: O(1) lookup in the reflection cache when using default WinMetadata dir */
    raw_dir = windowsMetaDataDir ? WindowsGetStringRawBuffer( windowsMetaDataDir, NULL ) : NULL;
    if ((!raw_dir || !raw_dir[0]) && packageGraphDirsCount == 0)
    {
        if (metadata_cache_lookup( raw_name, &found_winmd, NULL ) && found_winmd)
        {
            if (metaDataFilePaths && metaDataFilePathsCount)
            {
                HSTRING *arr = CoTaskMemAlloc( sizeof(HSTRING) );
                if (!arr)
                {
                    WindowsDeleteString( found_winmd );
                    return E_OUTOFMEMORY;
                }
                arr[0] = found_winmd;
                *metaDataFilePaths = arr;
                *metaDataFilePathsCount = 1;
            }
            else WindowsDeleteString( found_winmd );
            return S_OK;
        }
    }

    /* Probe explicit windowsMetaDataDir or packageGraphDirs on disk (memoized on hit) */
    if (raw_dir && raw_dir[0] && probe_winmd_dir( raw_dir, raw_name, &found_winmd ))
    {
        if (metaDataFilePaths && metaDataFilePathsCount)
        {
            HSTRING *arr = CoTaskMemAlloc( sizeof(HSTRING) );
            if (!arr)
            {
                WindowsDeleteString( found_winmd );
                return E_OUTOFMEMORY;
            }
            arr[0] = found_winmd;
            *metaDataFilePaths = arr;
            *metaDataFilePathsCount = 1;
        }
        else WindowsDeleteString( found_winmd );
        return S_OK;
    }

    for (i = 0; i < packageGraphDirsCount; i++)
    {
        const WCHAR *pkg_dir = packageGraphDirs && packageGraphDirs[i]
            ? WindowsGetStringRawBuffer( packageGraphDirs[i], NULL ) : NULL;
        if (pkg_dir && pkg_dir[0] && probe_winmd_dir( pkg_dir, raw_name, &found_winmd ))
        {
            if (metaDataFilePaths && metaDataFilePathsCount)
            {
                HSTRING *arr = CoTaskMemAlloc( sizeof(HSTRING) );
                if (!arr)
                {
                    WindowsDeleteString( found_winmd );
                    return E_OUTOFMEMORY;
                }
                arr[0] = found_winmd;
                *metaDataFilePaths = arr;
                *metaDataFilePathsCount = 1;
            }
            else WindowsDeleteString( found_winmd );
            return S_OK;
        }
    }

    /* Fall back to seeded reflection cache even when custom dirs were provided */
    if (metadata_cache_lookup( raw_name, &found_winmd, NULL ) && found_winmd)
    {
        if (metaDataFilePaths && metaDataFilePathsCount)
        {
            HSTRING *arr = CoTaskMemAlloc( sizeof(HSTRING) );
            if (!arr)
            {
                WindowsDeleteString( found_winmd );
                return E_OUTOFMEMORY;
            }
            arr[0] = found_winmd;
            *metaDataFilePaths = arr;
            *metaDataFilePathsCount = 1;
        }
        else WindowsDeleteString( found_winmd );
        return S_OK;
    }

    /* Fall back to scanning System32/Sysnative WinMetaData\*.winmd on disk */
    if (!IsWow64Process(GetCurrentProcess(), &is_wow64))
        return HRESULT_FROM_WIN32(GetLastError());
    if (is_wow64)
    {
        WCHAR windows_path[MAX_PATH];

        GetWindowsDirectoryW(windows_path, MAX_PATH);
        hr = PathCchCombine(system_path, ARRAY_SIZE(system_path), windows_path, L"Sysnative");
        if (FAILED(hr))
            return hr;
    }
    else
        GetSystemDirectoryW(system_path, ARRAY_SIZE(system_path));
    hr = PathCchCombine(metadata_path, ARRAY_SIZE(metadata_path), system_path, L"WinMetaData\\*.winmd");
    if (FAILED(hr))
        return hr;

    hsearch = FindFirstFileW(metadata_path, &find_data);
    if (hsearch == INVALID_HANDLE_VALUE)
        return RO_E_METADATA_NAME_NOT_FOUND;

    nameW = raw_name;
    hr = PathCchCombine(metadata_path, ARRAY_SIZE(metadata_path), system_path, L"WinMetaData");
    while (hr == S_OK)
    {
        const WCHAR *file_name = find_data.cFileName;
        ULONG file_name_len = wcslen(file_name), file_ns_len = file_name_len - 6;

        /* According to Microsoft's WinRT metadata documentation, "All of the WinRT types in a given WinMD file must be
         * under a namespace that matches the name of the WinMD file". We add a WinMD file to the list if:
         * - The file's namespace starts with the requested namespace (file=windows.foundation.winmd,
         *   name=windows.foundation.collections), or
         * - The requested namespace starts with the file's namespace (file=windows.ui.xaml.winmd, name=windows.ui).
         * If an exact match is found, then only that file is returned.
         * Native does not check if there are any types with the namespace in the returned files, only that the
         * either namespace is nested under the other one.
         */
        if (!(find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && file_name_len > 6 &&
            !wcsnicmp(file_name, nameW, min(file_ns_len, nameW_len)))
        {
            WCHAR full_path[MAX_PATH];
            void *tmp;

            /* Exact match, so only this file path needs to be returned. */
            if (file_ns_len == nameW_len)
            {
                for (i = 0; i < paths_count; i++)
                    WindowsDeleteString(paths[i]);
                paths_count = 0;
            }
            tmp = CoTaskMemRealloc(paths, sizeof(*paths) * (paths_count + 1));
            if (!tmp)
            {
                hr = E_OUTOFMEMORY;
                break;
            }
            paths = tmp;
            hr = PathCchCombine(full_path, ARRAY_SIZE(full_path), metadata_path, file_name);
            if (FAILED(hr) || FAILED(hr = WindowsCreateString(full_path, wcslen(full_path), &paths[paths_count])))
                break;
            paths_count++;
            if (file_ns_len == nameW_len)
                break;
        }
        if (!FindNextFileW(hsearch, &find_data))
        {
            DWORD err = GetLastError();
            if (err == ERROR_NO_MORE_FILES)
                break;
            hr = HRESULT_FROM_WIN32(err);
        }
    }
    FindClose(hsearch);
    if (FAILED(hr))
    {
        for (i = 0; i < paths_count; i++)
            WindowsDeleteString(paths[i]);
        CoTaskMemFree(paths);
    }
    else if (paths_count)
    {
        if (metaDataFilePaths && metaDataFilePathsCount)
        {
            *metaDataFilePathsCount = paths_count;
            *metaDataFilePaths = paths;
        }
        else
        {
            for (i = 0; i < paths_count; i++)
                WindowsDeleteString(paths[i]);
            CoTaskMemFree(paths);
        }
    }
    else
        hr = RO_E_METADATA_NAME_NOT_FOUND;

    return hr;
}

static HRESULT open_winmd_import(const WCHAR *winmd_path, const WCHAR *type_name,
        void *dispenser_in, void **import_out, UINT32 *type_def_out)
{
    typedef HRESULT (WINAPI *pMetaDataGetDispenser)(REFCLSID, REFIID, void **);
    static HMODULE rometadata_mod;
    static pMetaDataGetDispenser p_get_dispenser;
    IMetaDataDispenser *disp = dispenser_in;
    IMetaDataDispenser *owned_disp = NULL;
    IMetaDataImport *import = NULL;
    HRESULT hr;

    if (GetFileAttributesW(winmd_path) == INVALID_FILE_ATTRIBUTES)
        return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);

    if (!disp)
    {
        if (!rometadata_mod)
            rometadata_mod = LoadLibraryW(L"rometadata.dll");
        if (!rometadata_mod)
            return E_NOINTERFACE;
        if (!p_get_dispenser)
            p_get_dispenser = (pMetaDataGetDispenser)GetProcAddress(rometadata_mod, "MetaDataGetDispenser");
        if (!p_get_dispenser)
            return E_NOINTERFACE;
        hr = p_get_dispenser(&CLSID_CorMetaDataDispenser, &IID_IMetaDataDispenser, (void **)&owned_disp);
        if (FAILED(hr))
            return hr;
        disp = owned_disp;
    }

    hr = IMetaDataDispenser_OpenScope(disp, winmd_path, 0 /* ofRead */, &IID_IMetaDataImport, (IUnknown **)&import);
    if (owned_disp)
        IMetaDataDispenser_Release(owned_disp);
    if (FAILED(hr))
        return hr;

    if (type_def_out && type_name)
    {
        mdTypeDef td = 0;
        if (SUCCEEDED(IMetaDataImport_FindTypeDefByName(import, type_name, mdTokenNil, &td)) && td)
            *type_def_out = td;
    }

    *import_out = import;
    return S_OK;
}

HRESULT WINAPI RoGetMetaDataFile(const HSTRING name, void *metaDataDispenser,
                                 HSTRING *metaDataFilePath, void **metaDataImport,
                                 UINT32 *typeDefToken)
{
    const WCHAR *raw_name;
    HSTRING found_winmd = NULL;
    UINT32 tid = 0;

    TRACE("name %s, dispenser %p, metaDataFilePath %p, metaDataImport %p, typeDefToken %p\n",
          debugstr_hstring(name), metaDataDispenser, metaDataFilePath, metaDataImport, typeDefToken);

    if (metaDataFilePath) *metaDataFilePath = NULL;
    if (metaDataImport) *metaDataImport = NULL;
    if (typeDefToken) *typeDefToken = 0;

    if (!name) return E_INVALIDARG;
    raw_name = WindowsGetStringRawBuffer( name, NULL );
    if (!raw_name || !raw_name[0]) return E_INVALIDARG;

    if (metadata_cache_lookup( raw_name, &found_winmd, &tid ) && found_winmd)
    {
        if (typeDefToken) *typeDefToken = tid ? tid : 0x02000001;
        if (metaDataImport)
        {
            const WCHAR *raw_winmd = WindowsGetStringRawBuffer( found_winmd, NULL );
            if (raw_winmd)
                open_winmd_import( raw_winmd, raw_name, metaDataDispenser, metaDataImport, typeDefToken );
        }
        if (metaDataFilePath) *metaDataFilePath = found_winmd;
        else WindowsDeleteString( found_winmd );
        return S_OK;
    }

    return RO_E_METADATA_NAME_NOT_FOUND;
}

struct parse_type_context
{
    DWORD allocated_parts_count;
    DWORD parts_count;
    HSTRING *parts;
};

static HRESULT add_part(struct parse_type_context *context, const WCHAR *part, size_t length)
{
    DWORD new_parts_count;
    HSTRING *new_parts;
    HRESULT hr;

    if (context->parts_count == context->allocated_parts_count)
    {
        new_parts_count = context->allocated_parts_count ? context->allocated_parts_count * 2 : 4;
        new_parts = CoTaskMemRealloc(context->parts, new_parts_count * sizeof(*context->parts));
        if (!new_parts)
            return E_OUTOFMEMORY;

        context->allocated_parts_count = new_parts_count;
        context->parts = new_parts;
    }

    if (FAILED(hr = WindowsCreateString(part, length, &context->parts[context->parts_count])))
        return hr;

    context->parts_count++;
    return S_OK;
}

static HRESULT parse_part(struct parse_type_context *context, const WCHAR *input, unsigned int length)
{
    const WCHAR *start, *end, *ptr;

    start = input;
    end = start + length;

    /* Remove leading spaces */
    while (start < end && *start == ' ')
        start++;

    /* Remove trailing spaces */
    while (end - 1 >= start && end[-1] == ' ')
        end--;

    /* Only contains spaces */
    if (start == end)
        return RO_E_METADATA_INVALID_TYPE_FORMAT;

    /* Has spaces in the middle */
    for (ptr = start; ptr < end; ptr++)
    {
        if (*ptr == ' ')
            return RO_E_METADATA_INVALID_TYPE_FORMAT;
    }

    return add_part(context, start, end - start);
}

static HRESULT parse_type(struct parse_type_context *context, const WCHAR *input, unsigned int length)
{
    unsigned int i, parameter_count, nested_level;
    const WCHAR *start, *end, *part_start, *ptr;
    HRESULT hr;

    start = input;
    end = start + length;
    part_start = start;
    ptr = start;

    /* Read until the end of input or '`' or '<' or '>' or ',' */
    while (ptr < end && *ptr != '`' && *ptr != '<' && *ptr != '>' && *ptr != ',')
        ptr++;

    /* If the type name has '`' and there are characters before '`' */
    if (ptr > start && ptr < end && *ptr == '`')
    {
        /* Move past the '`' */
        ptr++;

        /* Read the number of type parameters, expecting '1' to '9' */
        if (!(ptr < end && *ptr >= '1' && *ptr <= '9'))
            return RO_E_METADATA_INVALID_TYPE_FORMAT;
        parameter_count = *ptr - '0';

        /* Move past the number of type parameters, expecting '<' */
        ptr++;
        if (!(ptr < end && *ptr == '<'))
            return RO_E_METADATA_INVALID_TYPE_FORMAT;

        /* Add the name of parameterized interface, e.g., the "interface`1" in "interface`1<parameter>" */
        if (FAILED(hr = parse_part(context, part_start, ptr - part_start)))
            return hr;

        /* Move past the '<' */
        ptr++;
        nested_level = 1;

        /* Read parameters inside brackets, e.g., the "p1" and "p2" in "interface`2<p1, p2>" */
        for (i = 0; i < parameter_count; i++)
        {
            /* Read a new parameter */
            part_start = ptr;

            /* Read until ','. The comma must be at the same nested bracket level */
            while (ptr < end)
            {
                if (*ptr == '<')
                {
                    nested_level++;
                    ptr++;
                }
                else if (*ptr == '>')
                {
                    /* The last parameter before '>' */
                    if (i == parameter_count - 1 && nested_level == 1)
                    {
                        if (FAILED(hr = parse_type(context, part_start, ptr - part_start)))
                            return hr;

                        nested_level--;
                        ptr++;

                        /* Finish reading all parameters */
                        break;
                    }

                    nested_level--;
                    ptr++;
                }
                else if (*ptr == ',' && nested_level == 1)
                {
                    /* Parse the parameter, which can be another parameterized type */
                    if (FAILED(hr = parse_type(context, part_start, ptr - part_start)))
                        return hr;

                    /* Move past the ',' */
                    ptr++;

                    /* Finish reading one parameter */
                    break;
                }
                else
                {
                    ptr++;
                }
            }
        }

        /* Mismatching brackets or not enough parameters */
        if (nested_level != 0 || i != parameter_count)
            return RO_E_METADATA_INVALID_TYPE_FORMAT;

        /* The remaining characters must be spaces */
        while (ptr < end)
        {
            if (*ptr++ != ' ')
                return RO_E_METADATA_INVALID_TYPE_FORMAT;
        }

        return S_OK;
    }
    /* Contain invalid '`', '<', '>' or ',' */
    else if (ptr != end)
    {
        return RO_E_METADATA_INVALID_TYPE_FORMAT;
    }
    /* Non-parameterized */
    else
    {
        return parse_part(context, part_start, ptr - part_start);
    }
}

HRESULT WINAPI RoParseTypeName(HSTRING type_name, DWORD *parts_count, HSTRING **parts)
{
    struct parse_type_context context = {0};
    const WCHAR *input;
    unsigned int i;
    HRESULT hr;

    TRACE("%s %p %p.\n", debugstr_hstring(type_name), parts_count, parts);

    /* Empty string */
    if (!WindowsGetStringLen(type_name))
        return E_INVALIDARG;

    input = WindowsGetStringRawBuffer(type_name, NULL);
    /* The string has a leading space */
    if (input[0] == ' ')
        return RO_E_METADATA_INVALID_TYPE_FORMAT;

    *parts_count = 0;
    *parts = NULL;
    if (FAILED(hr = parse_type(&context, input, wcslen(input))))
    {
        for (i = 0; i < context.parts_count; i++)
            WindowsDeleteString(context.parts[i]);
        CoTaskMemFree(context.parts);
        return hr;
    }

    *parts_count = context.parts_count;
    *parts = context.parts;
    return S_OK;
}
