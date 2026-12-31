/* WinRT Windows.ApplicationModel Package Implementation
 *
 * Copyright (C) 2023 Mohamad Al-Jaf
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

#include <stdlib.h>
#include <string.h>

#include "private.h"
#include "wine/winrt_tracker_face.h"
#include "appmodel.h"
#include "winreg.h"
#include "objbase.h"
#include "wine/debug.h"

#include "pathcch.h"

WINE_DEFAULT_DEBUG_CHANNEL(model);

/* CoreRT's RCW: failing the {11d3b13a} (IReferenceTracker) query makes the
 * projection glue store the raw pointer as a managed reference and the GC then
 * walks into the Wine vtable (failfast c0000005 at mrt100_app+0x727d0). */
extern HRESULT WINAPI RoapiGetTrackerFace( void *owner, INT32 type, UINT32 count, void **out );


struct package_statics
{
    IActivationFactory IActivationFactory_iface;
    IPackageStatics IPackageStatics_iface;
    IPackage IPackage_iface;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry package_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct package_statics, IActivationFactory_iface ) },
    { &IID_IPackageStatics, offsetof( struct package_statics, IPackageStatics_iface ) },
    { &IID_IPackage, offsetof( struct package_statics, IPackage_iface ) },
};
static const struct winrt_type package_statics_type =
{
    "Windows.ApplicationModel.Package",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    package_statics_faces, ARRAY_SIZE( package_statics_faces ),
};

static inline struct package_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct package_statics, IActivationFactory_iface );
}

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct package_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct package_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct package_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &package_statics_type, iid_count, iids );
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_ApplicationModel_Package, lstrlenW( RuntimeClass_Windows_ApplicationModel_Package ), class_name );
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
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

const WCHAR appmodel_reg_key[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel";

/* One cached view of the AppModel registry plane (HKCU before HKLM, fields
 * merged HKCU-first) shared by package identity, StoreContext enumeration,
 * framework detection and the dynamic-dependency graph.  Registry subtrees
 * are watched so changes made by PackageManager register/remove or test seeds
 * invalidate the cache instead of leaving stale lookups. */
#define APPMODEL_CACHE_MAX_WATCHES 8

struct appmodel_reg_entry
{
    WCHAR *key_name;
    WCHAR *full_name;
    WCHAR *family_name;
    WCHAR *name;
    WCHAR *display_name;
    WCHAR *app_short_name;
    WCHAR *publisher;
    WCHAR *publisher_id;
    WCHAR *publisher_display_name;
    WCHAR *root_path;
    BOOL is_framework;
};

struct appmodel_reg_cache
{
    BOOL initialized;
    struct appmodel_reg_entry *packages;
    SIZE_T package_count, package_capacity;
    struct appmodel_reg_entry *exes;
    SIZE_T exe_count, exe_capacity;
    HKEY watch_keys[APPMODEL_CACHE_MAX_WATCHES];
    HANDLE watch_events[APPMODEL_CACHE_MAX_WATCHES];
    UINT32 watch_count;
};

static struct appmodel_reg_cache appmodel_cache;
static CRITICAL_SECTION appmodel_cache_cs;
static CRITICAL_SECTION_DEBUG appmodel_cache_cs_debug =
{
    0, 0, &appmodel_cache_cs,
    { &appmodel_cache_cs_debug.ProcessLocksList, &appmodel_cache_cs_debug.ProcessLocksList },
    0, 0, { (DWORD_PTR)(__FILE__ ": appmodel_cache_cs") }
};
static CRITICAL_SECTION appmodel_cache_cs = { &appmodel_cache_cs_debug, -1, 0, 0, 0, 0 };

static WCHAR *reg_read_sz( HKEY key, const WCHAR *name )
{
    DWORD type = 0, size = 0, actual;
    WCHAR *buf;
    SIZE_T chars;

    if (RegQueryValueExW( key, name, NULL, &type, NULL, &size ) || type != REG_SZ || !size)
        return NULL;
    chars = size / sizeof(WCHAR) + 2;
    if (!(buf = calloc( chars, sizeof(WCHAR) ))) return NULL;
    actual = size;
    if (RegQueryValueExW( key, name, NULL, &type, (BYTE *)buf, &actual ) || type != REG_SZ ||
        actual < sizeof(WCHAR) || !buf[0])
    {
        free( buf );
        return NULL;
    }
    buf[chars - 1] = 0;
    return buf;
}

static BOOL reg_read_dword( HKEY key, const WCHAR *name, DWORD *out )
{
    DWORD type = 0, size = sizeof(*out), data = 0;

    if (RegQueryValueExW( key, name, NULL, &type, (BYTE *)&data, &size ) ||
        type != REG_DWORD || size != sizeof(DWORD))
        return FALSE;
    *out = data;
    return TRUE;
}

static WCHAR *reg_enum_key_name( HKEY key, DWORD index )
{
    DWORD cap = 256;

    for (;;)
    {
        WCHAR *buf;
        DWORD len = cap;
        LONG err;

        if (cap > 16384 || !(buf = calloc( (SIZE_T)cap + 1, sizeof(WCHAR) ))) return NULL;
        err = RegEnumKeyExW( key, index, buf, &len, NULL, NULL, NULL, NULL );
        if (!err)
        {
            buf[len < cap ? len : cap] = 0;
            return buf;
        }
        free( buf );
        if (err != ERROR_MORE_DATA) return NULL;
        cap *= 2;
    }
}

static void reg_entry_free( struct appmodel_reg_entry *entry )
{
    free( entry->key_name );
    free( entry->full_name );
    free( entry->family_name );
    free( entry->name );
    free( entry->display_name );
    free( entry->app_short_name );
    free( entry->publisher );
    free( entry->publisher_id );
    free( entry->publisher_display_name );
    free( entry->root_path );
    memset( entry, 0, sizeof(*entry) );
}

static struct appmodel_reg_entry *reg_entry_append( struct appmodel_reg_entry **entries,
                                                    SIZE_T *count, SIZE_T *capacity )
{
    struct appmodel_reg_entry *grown, *entry;

    if (*count == *capacity)
    {
        SIZE_T new_cap = *capacity ? *capacity * 2 : 16;
        if (!(grown = realloc( *entries, new_cap * sizeof(**entries) ))) return NULL;
        *entries = grown;
        *capacity = new_cap;
    }
    entry = &(*entries)[(*count)++];
    memset( entry, 0, sizeof(*entry) );
    return entry;
}

static void reg_entry_take_missing( WCHAR **field, WCHAR *value )
{
    if (value && !*field) *field = value;
    else free( value );
}

static void reg_entry_read_props( struct appmodel_reg_entry *entry, HKEY key, BOOL is_exe )
{
    DWORD framework = 0;

    reg_entry_take_missing( &entry->family_name, reg_read_sz( key, L"PackageFamilyName" ) );
    reg_entry_take_missing( &entry->name, reg_read_sz( key, L"PackageName" ) );
    reg_entry_take_missing( &entry->display_name, reg_read_sz( key, L"DisplayName" ) );
    reg_entry_take_missing( &entry->app_short_name, reg_read_sz( key, L"ApplicationShortName" ) );
    reg_entry_take_missing( &entry->publisher, reg_read_sz( key, L"PackagePublisher" ) );
    reg_entry_take_missing( &entry->publisher_id, reg_read_sz( key, L"PackagePublisherId" ) );
    reg_entry_take_missing( &entry->publisher_display_name, reg_read_sz( key, L"PublisherDisplayName" ) );
    if (is_exe)
        reg_entry_take_missing( &entry->full_name, reg_read_sz( key, L"PackageFullName" ) );

    if (!entry->root_path)
    {
        WCHAR *path = reg_read_sz( key, L"PackagePath" );
        if (!path) path = reg_read_sz( key, L"PackageRootPath" );
        if (!path) path = reg_read_sz( key, L"FrameworkPath" );
        entry->root_path = path;
    }
    if (!is_exe && reg_read_dword( key, L"Framework", &framework ))
        entry->is_framework = (framework != 0);
}

static BOOL reg_entry_merge_tree_locked( struct appmodel_reg_entry **entries,
                                         SIZE_T *count, SIZE_T *capacity,
                                         const WCHAR *subpath, BOOL is_exe )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    BOOL complete = TRUE;
    SIZE_T r;

    for (r = 0; r < ARRAY_SIZE(roots); r++)
    {
        HKEY tree, scan_key;
        HANDLE event = NULL;
        DWORD index = 0;
        BOOL watched = FALSE;

        if (RegOpenKeyExW( roots[r], subpath, 0, KEY_READ | KEY_NOTIFY, &tree ) != ERROR_SUCCESS)
            continue;
        scan_key = tree;

        if ((event = CreateEventW( NULL, TRUE, FALSE, NULL )))
        {
            ResetEvent( event );
            if (RegNotifyChangeKeyValue( tree, TRUE, REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET,
                                         event, TRUE ) == ERROR_SUCCESS &&
                appmodel_cache.watch_count < APPMODEL_CACHE_MAX_WATCHES)
            {
                UINT32 slot = appmodel_cache.watch_count++;
                appmodel_cache.watch_keys[slot] = tree;
                appmodel_cache.watch_events[slot] = event;
                watched = TRUE;
                tree = NULL;
                event = NULL;
            }
        }

        for (;;)
        {
            WCHAR *name = reg_enum_key_name( scan_key, index );
            HKEY child;
            struct appmodel_reg_entry *entry = NULL;
            SIZE_T i;

            if (!name) break;
            index++;
            if (RegOpenKeyExW( scan_key, name, 0, KEY_READ, &child ) != ERROR_SUCCESS)
            {
                free( name );
                continue;
            }
            if (is_exe)
            {
                for (i = 0; i < *count; i++)
                    if ((*entries)[i].key_name && !wcsicmp( (*entries)[i].key_name, name ))
                    {
                        entry = &(*entries)[i];
                        break;
                    }
            }
            else
            {
                for (i = 0; i < *count; i++)
                    if ((*entries)[i].full_name && !wcsicmp( (*entries)[i].full_name, name ))
                    {
                        entry = &(*entries)[i];
                        break;
                    }
            }
            if (!entry)
            {
                if (!(entry = reg_entry_append( entries, count, capacity )))
                {
                    RegCloseKey( child );
                    free( name );
                    complete = FALSE;
                    break;
                }
                if (is_exe) entry->key_name = name;
                else entry->full_name = name;
                name = NULL;
            }
            reg_entry_read_props( entry, child, is_exe );
            RegCloseKey( child );
            free( name );
        }

        if (!watched)
        {
            RegCloseKey( scan_key );
            if (event) CloseHandle( event );
        }
    }
    return complete;
}

static void reg_cache_close_watches_locked( void )
{
    UINT32 i;

    for (i = 0; i < appmodel_cache.watch_count; i++)
    {
        if (appmodel_cache.watch_keys[i]) RegCloseKey( appmodel_cache.watch_keys[i] );
        if (appmodel_cache.watch_events[i]) CloseHandle( appmodel_cache.watch_events[i] );
    }
    appmodel_cache.watch_count = 0;
}

static void reg_cache_rebuild_locked( void )
{
    SIZE_T i;
    WCHAR packages_path[512], exes_path[512];
    BOOL complete = TRUE;
    int printed;

    reg_cache_close_watches_locked();
    for (i = 0; i < appmodel_cache.package_count; i++)
        reg_entry_free( &appmodel_cache.packages[i] );
    for (i = 0; i < appmodel_cache.exe_count; i++)
        reg_entry_free( &appmodel_cache.exes[i] );
    appmodel_cache.package_count = 0;
    appmodel_cache.exe_count = 0;

    packages_path[0] = 0;
    exes_path[0] = 0;
    printed = swprintf( packages_path, ARRAY_SIZE(packages_path), L"%s\\Packages", appmodel_reg_key );
    if (printed < 0 || printed >= ARRAY_SIZE(packages_path)) complete = FALSE;
    printed = swprintf( exes_path, ARRAY_SIZE(exes_path), L"%s\\Exes", appmodel_reg_key );
    if (printed < 0 || printed >= ARRAY_SIZE(exes_path)) complete = FALSE;
    if (packages_path[0] &&
        !reg_entry_merge_tree_locked( &appmodel_cache.packages, &appmodel_cache.package_count,
                                      &appmodel_cache.package_capacity, packages_path, FALSE ))
        complete = FALSE;
    if (exes_path[0] &&
        !reg_entry_merge_tree_locked( &appmodel_cache.exes, &appmodel_cache.exe_count,
                                      &appmodel_cache.exe_capacity, exes_path, TRUE ))
        complete = FALSE;
    appmodel_cache.initialized = complete;
}

static void reg_cache_ensure_locked( void )
{
    BOOL dirty = !appmodel_cache.initialized;
    UINT32 i;

    /* If no registry watch could be armed (for example, notification support
     * unavailable), rebuild instead of serving an uninvalidatable cache. */
    if (!dirty && !appmodel_cache.watch_count) dirty = TRUE;
    if (!dirty)
    {
        for (i = 0; i < appmodel_cache.watch_count; i++)
            if (appmodel_cache.watch_events[i] &&
                WaitForSingleObject( appmodel_cache.watch_events[i], 0 ) == WAIT_OBJECT_0)
            {
                dirty = TRUE;
                break;
            }
    }
    if (dirty) reg_cache_rebuild_locked();
}

static const WCHAR *reg_entry_prop( const struct appmodel_reg_entry *entry, const WCHAR *prop_name )
{
    if (!wcscmp( prop_name, L"PackageFullName" )) return entry->full_name;
    if (!wcscmp( prop_name, L"PackageFamilyName" )) return entry->family_name;
    if (!wcscmp( prop_name, L"PackageName" )) return entry->name;
    if (!wcscmp( prop_name, L"DisplayName" )) return entry->display_name;
    if (!wcscmp( prop_name, L"ApplicationShortName" )) return entry->app_short_name;
    if (!wcscmp( prop_name, L"PackagePublisher" )) return entry->publisher;
    if (!wcscmp( prop_name, L"PackagePublisherId" )) return entry->publisher_id;
    if (!wcscmp( prop_name, L"PublisherDisplayName" )) return entry->publisher_display_name;
    if (!wcscmp( prop_name, L"PackagePath" )) return entry->root_path;
    return NULL;
}

static void reg_current_exe_name( WCHAR *buf, DWORD cch )
{
    DWORD len = GetModuleFileNameW( NULL, buf, cch );
    WCHAR *slash;

    if (!len || len >= cch)
    {
        buf[0] = 0;
        return;
    }
    if ((slash = wcsrchr( buf, '\\' ))) memmove( buf, slash + 1, (wcslen( slash + 1 ) + 1) * sizeof(WCHAR) );
}

static const struct appmodel_reg_entry *reg_find_package_locked( const WCHAR *full_name )
{
    SIZE_T i;

    if (!full_name || !full_name[0]) return NULL;
    for (i = 0; i < appmodel_cache.package_count; i++)
        if (appmodel_cache.packages[i].full_name &&
            !wcsicmp( appmodel_cache.packages[i].full_name, full_name ))
            return &appmodel_cache.packages[i];
    return NULL;
}

static BOOL copy_bounded( WCHAR *buf, DWORD cch, const WCHAR *value )
{
    SIZE_T len;

    if (!buf || !cch) return FALSE;
    buf[0] = 0;
    if (!value) return FALSE;
    len = wcslen( value );
    if (len >= cch) return FALSE;
    memcpy( buf, value, (len + 1) * sizeof(WCHAR) );
    return TRUE;
}

BOOL package_get_reg_str( const WCHAR *prop_name, WCHAR *buf, DWORD cch )
{
    WCHAR exe_name[MAX_PATH], full_name[MAX_PATH];
    const WCHAR *value = NULL;
    SIZE_T i;

    if (!prop_name || !buf || !cch) return FALSE;
    buf[0] = 0;
    reg_current_exe_name( exe_name, ARRAY_SIZE(exe_name) );

    EnterCriticalSection( &appmodel_cache_cs );
    reg_cache_ensure_locked();

    if (exe_name[0])
    {
        for (i = 0; i < appmodel_cache.exe_count; i++)
        {
            const struct appmodel_reg_entry *entry = &appmodel_cache.exes[i];
            if (!entry->key_name || wcsicmp( entry->key_name, exe_name )) continue;
            value = reg_entry_prop( entry, prop_name );
            if (!value && entry->full_name)
            {
                const struct appmodel_reg_entry *pkg = reg_find_package_locked( entry->full_name );
                if (pkg) value = reg_entry_prop( pkg, prop_name );
            }
            break;
        }
    }

    if (!value)
    {
        full_name[0] = 0;
        {
            SIZE_T i;
            for (i = 0; i < appmodel_cache.exe_count; i++)
                if (appmodel_cache.exes[i].key_name && !wcsicmp( appmodel_cache.exes[i].key_name, exe_name ) &&
                    appmodel_cache.exes[i].full_name)
                {
                    copy_bounded( full_name, ARRAY_SIZE(full_name), appmodel_cache.exes[i].full_name );
                    break;
                }
        }
        if (!full_name[0])
        {
            UINT32 len = ARRAY_SIZE(full_name);
            if (GetCurrentPackageFullName( &len, full_name ) != ERROR_SUCCESS)
                full_name[0] = 0;
        }
        if (full_name[0])
        {
            const struct appmodel_reg_entry *pkg = reg_find_package_locked( full_name );
            if (pkg) value = reg_entry_prop( pkg, prop_name );
        }
    }

    if (value) copy_bounded( buf, cch, value );
    LeaveCriticalSection( &appmodel_cache_cs );
    return buf[0] != 0;
}

/* Install directory of the running package: GetCurrentPackagePath first,
 * then the AppModel registration (PackagePath, then the installer-recorded
 * PackageRootPath), then the executable directory as the last resort. */
static void package_root_path( WCHAR *buf, DWORD cch )
{
    WCHAR name[MAX_PATH];
    UINT32 path_len = cch, full_len = ARRAY_SIZE(name);
    const struct appmodel_reg_entry *entry;
    BOOL found = FALSE;

    if (GetCurrentPackagePath( &path_len, buf ) == ERROR_SUCCESS && buf[0]) return;

    if (!package_get_reg_str( L"PackageFullName", name, ARRAY_SIZE(name) ) &&
        GetCurrentPackageFullName( &full_len, name ) != ERROR_SUCCESS)
        name[0] = 0;

    if (name[0])
    {
        EnterCriticalSection( &appmodel_cache_cs );
        reg_cache_ensure_locked();
        if ((entry = reg_find_package_locked( name )) && entry->root_path)
            found = copy_bounded( buf, cch, entry->root_path );
        LeaveCriticalSection( &appmodel_cache_cs );
        if (found) return;
    }

    if (!GetModuleFileNameW( NULL, buf, cch )) buf[0] = 0;
    else PathCchRemoveFileSpec( buf, cch );
}

typedef BOOL (*package_index_enum_fn)( void *context, const WCHAR *full_name, const WCHAR *family_name,
                                       const WCHAR *name, const WCHAR *display_name,
                                       const WCHAR *root_path, BOOL is_framework );

UINT package_index_enum( package_index_enum_fn callback, void *context )
{
    UINT count = 0;
    SIZE_T i;

    if (!callback) return 0;
    EnterCriticalSection( &appmodel_cache_cs );
    reg_cache_ensure_locked();
    for (i = 0; i < appmodel_cache.package_count; i++)
    {
        const struct appmodel_reg_entry *entry = &appmodel_cache.packages[i];
        if (!callback( context, entry->full_name ? entry->full_name : L"",
                       entry->family_name ? entry->family_name : L"",
                       entry->name ? entry->name : L"",
                       entry->display_name ? entry->display_name : L"",
                       entry->root_path ? entry->root_path : L"",
                       entry->is_framework ))
            break;
        count++;
    }
    LeaveCriticalSection( &appmodel_cache_cs );
    return count;
}

static void reg_parse_version_w( const WCHAR *s, WORD v[4] )
{
    int i;

    v[0] = v[1] = v[2] = v[3] = 0;
    for (i = 0; i < 4 && s && *s; i++)
    {
        WCHAR *end = NULL;
        unsigned long n = wcstoul( s, &end, 10 );
        if (!end || end == s) break;
        v[i] = (WORD)n;
        s = end;
        if (*s == L'.') s++;
        else break;
    }
}

static int reg_cmp_version( const WORD a[4], const WORD b[4] )
{
    int i;

    for (i = 0; i < 4; i++)
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}

BOOL package_index_framework_installed( const WCHAR *pkg_name, const WORD version[4], int cand_arch )
{
    BOOL found = FALSE;
    SIZE_T dep_len, i;

    if (!pkg_name || !pkg_name[0]) return FALSE;
    dep_len = wcslen( pkg_name );

    EnterCriticalSection( &appmodel_cache_cs );
    reg_cache_ensure_locked();
    for (i = 0; i < appmodel_cache.package_count; i++)
    {
        const struct appmodel_reg_entry *entry = &appmodel_cache.packages[i];
        const WCHAR *full_key = entry->full_name;
        const WCHAR *p1, *p2, *p3;
        WORD reg_ver[4];
        int reg_arch = 2;

        if (!entry->is_framework || !full_key) continue;
        if (wcsnicmp( full_key, pkg_name, dep_len ) || full_key[dep_len] != L'_') continue;

        p1 = full_key + dep_len;
        reg_parse_version_w( p1 + 1, reg_ver );
        p2 = wcschr( p1 + 1, L'_' );
        p3 = p2 ? wcschr( p2 + 1, L'_' ) : NULL;
        if (p2 && p3)
        {
            SIZE_T alen = (SIZE_T)(p3 - (p2 + 1));
            if (alen == 3 && !wcsnicmp( p2 + 1, L"x64", 3 )) reg_arch = 3;
            else if (alen == 7 && !wcsnicmp( p2 + 1, L"neutral", 7 )) reg_arch = 2;
            else if (alen == 3 && !wcsnicmp( p2 + 1, L"x86", 3 )) reg_arch = 1;
            else reg_arch = 0;
        }
        if (cand_arch >= 2 && reg_arch < 2) continue;
        if (reg_cmp_version( reg_ver, version ) < 0) continue;

        if (entry->root_path && GetFileAttributesW( entry->root_path ) != INVALID_FILE_ATTRIBUTES)
        {
            TRACE( "Skipping already-registered framework %s (%s)\n",
                   debugstr_w(full_key), debugstr_w(entry->root_path) );
            found = TRUE;
            break;
        }
    }
    LeaveCriticalSection( &appmodel_cache_cs );
    return found;
}

struct storage_folder
{
    IStorageFolder IStorageFolder_iface;
    IStorageItem IStorageItem_iface;
    struct winrt_obj core;
    WCHAR path[MAX_PATH];
};

static void WINAPI storage_folder_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct storage_folder, core ) );
}

static const struct winrt_flat_face_entry storage_folder_faces[] =
{
    { &IID_IStorageFolder, offsetof( struct storage_folder, IStorageFolder_iface ) },
    { &IID_IStorageItem, offsetof( struct storage_folder, IStorageItem_iface ) },
};
static const GUID *const storage_folder_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type storage_folder_type =
{
    "Windows.Storage.StorageFolder",
    NULL, 0, WINRT_FLAG_FLAT,
    NULL, storage_folder_destroy,
    storage_folder_reject_iids, ARRAY_SIZE( storage_folder_reject_iids ),
    storage_folder_faces, ARRAY_SIZE( storage_folder_faces ),
};

static inline struct storage_folder *impl_from_IStorageFolder( IStorageFolder *iface )
{
    return CONTAINING_RECORD( iface, struct storage_folder, IStorageFolder_iface );
}

static HRESULT WINAPI storage_folder_QueryInterface( IStorageFolder *iface, REFIID iid, void **out )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI storage_folder_AddRef( IStorageFolder *iface )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI storage_folder_Release( IStorageFolder *iface )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );
    ULONG ref = winrt_obj_release( &impl->core );

    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );

    return ref;
}

static HRESULT WINAPI storage_folder_GetIids( IStorageFolder *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &storage_folder_type, iid_count, iids );
}

static HRESULT WINAPI storage_folder_GetRuntimeClassName( IStorageFolder *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_GetTrustLevel( IStorageFolder *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_GetParentAsync( IStorageFolder *iface, IAsyncOperation_StorageFolder **operation )
{
    FIXME( "iface %p, operation %p stub!\n", iface, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_CreateFileAsyncOverloadDefaultOptions( IStorageFolder *iface, HSTRING name,
                                                                            IAsyncOperation_StorageFile **operation )
{
    FIXME( "iface %p, name %s, operation %p stub!\n", iface, debugstr_hstring(name), operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_CreateFileAsync( IStorageFolder *iface, HSTRING name, CreationCollisionOption options,
                                                      IAsyncOperation_StorageFile **operation )
{
    FIXME( "iface %p, name %s, options %d, operation %p stub!\n", iface, debugstr_hstring(name), options, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_CreateFolderAsyncOverloadDefaultOptions( IStorageFolder *iface, HSTRING name,
                                                                              IAsyncOperation_StorageFolder **operation )
{
    FIXME( "iface %p, name %s, operation %p stub!\n", iface, debugstr_hstring(name), operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_CreateFolderAsync( IStorageFolder *iface, HSTRING name, CreationCollisionOption options,
                                                        IAsyncOperation_StorageFolder **operation )
{
    FIXME( "iface %p, name %s, options %d, operation %p stub!\n", iface, debugstr_hstring(name), options, operation );
    return E_NOTIMPL;
}

static HRESULT create_async_result( struct storage_folder *folder, int kind, HSTRING name, IInspectable **ret );

static HRESULT WINAPI storage_folder_GetFileAsync( IStorageFolder *iface, HSTRING name, IAsyncOperation_StorageFile **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );

    return create_async_result( impl, 0, name, (IInspectable **)operation );
}

static HRESULT WINAPI storage_folder_GetFolderAsync( IStorageFolder *iface, HSTRING name, IAsyncOperation_StorageFolder **operation )
{
    FIXME( "iface %p, name %s, operation %p stub!\n", iface, debugstr_hstring(name), operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_folder_GetItemAsync( IStorageFolder *iface, HSTRING name, IAsyncOperation_IStorageItem **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );

    return create_async_result( impl, 1, name, (IInspectable **)operation );
}

static HRESULT WINAPI storage_folder_GetFilesAsyncOverloadDefaultOptionsStartAndCount( IStorageFolder *iface,
                                                                                       IAsyncOperation_IVectorView_StorageFile **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );

    return create_async_result( impl, 2, NULL, (IInspectable **)operation );
}

static HRESULT WINAPI storage_folder_GetFoldersAsyncOverloadDefaultOptionsStartAndCount( IStorageFolder *iface,
                                                                                       IAsyncOperation_IVectorView_StorageFolder **operation )
{
    struct storage_folder *impl = impl_from_IStorageFolder( iface );

    return create_async_result( impl, 3, NULL, (IInspectable **)operation );
}

static HRESULT WINAPI storage_folder_GetItemsAsyncOverloadDefaultStartAndCount( IStorageFolder *iface,
                                                                                IAsyncOperation_IVectorView_IStorageItem **operation )
{
    FIXME( "iface %p, operation %p stub!\n", iface, operation );
    return E_NOTIMPL;
}

static const struct IStorageFolderVtbl storage_folder_vtbl =
{
    storage_folder_QueryInterface,
    storage_folder_AddRef,
    storage_folder_Release,
    /* IInspectable methods */
    storage_folder_GetIids,
    storage_folder_GetRuntimeClassName,
    storage_folder_GetTrustLevel,
    /* IStorageFolder methods */
    storage_folder_CreateFileAsyncOverloadDefaultOptions,
    storage_folder_CreateFileAsync,
    storage_folder_CreateFolderAsyncOverloadDefaultOptions,
    storage_folder_CreateFolderAsync,
    storage_folder_GetFileAsync,
    storage_folder_GetFolderAsync,
    storage_folder_GetItemAsync,
    storage_folder_GetFilesAsyncOverloadDefaultOptionsStartAndCount,
    storage_folder_GetFoldersAsyncOverloadDefaultOptionsStartAndCount,
    storage_folder_GetItemsAsyncOverloadDefaultStartAndCount,
};

DEFINE_IINSPECTABLE( storage_item, IStorageItem, struct storage_folder, IStorageFolder_iface )

static HRESULT WINAPI storage_item_RenameAsyncOverloadDefaultOptions( IStorageItem *iface, HSTRING name, IAsyncAction **operation )
{
    FIXME( "iface %p, name %s, operation %p stub!\n", iface, debugstr_hstring(name), operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_RenameAsync( IStorageItem *iface, HSTRING name, NameCollisionOption option, IAsyncAction **operation )
{
    FIXME( "iface %p, name %s, option %d, operation %p stub!\n", iface, debugstr_hstring(name), option, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_DeleteAsyncOverloadDefaultOptions( IStorageItem *iface, IAsyncAction **operation )
{
    FIXME( "iface %p, operation %p stub!\n", iface, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_DeleteAsync( IStorageItem *iface, StorageDeleteOption option, IAsyncAction **operation )
{
    FIXME( "iface %p, option %d, operation %p stub!\n", iface, option, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_GetBasicPropertiesAsync( IStorageItem *iface, IAsyncOperation_BasicProperties **operation )
{
    FIXME( "iface %p, operation %p stub!\n", iface, operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_get_Name( IStorageItem *iface, HSTRING *value )
{
    struct storage_folder *impl = impl_from_IStorageItem( iface );
    WCHAR name[MAX_PATH];
    const WCHAR *base;

    TRACE( "iface %p, value %p\n", iface, value );

    if (!impl->path[0]) package_root_path( impl->path, ARRAY_SIZE(impl->path) );
    if (!(base = wcsrchr( impl->path, L'\\' ))) base = impl->path;
    else base = base[1] ? base + 1 : base;
    lstrcpyW( name, base );
    return WindowsCreateString( name, wcslen(name), value );
}

static HRESULT WINAPI storage_item_get_Path( IStorageItem *iface, HSTRING *value )
{
    struct storage_folder *impl = impl_from_IStorageItem( iface );

    TRACE( "iface %p, value %p\n", iface, value );

    if (!impl->path[0]) package_root_path( impl->path, ARRAY_SIZE(impl->path) );
    return WindowsCreateString( impl->path, wcslen(impl->path), value );
}

static HRESULT WINAPI storage_item_get_Attributes( IStorageItem *iface, FileAttributes *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_get_DateCreated( IStorageItem *iface, DateTime *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI storage_item_IsOfType( IStorageItem *iface, StorageItemTypes type, boolean *value )
{
    FIXME( "iface %p, type %d, value %p stub!\n", iface, type, value );
    return E_NOTIMPL;
}


static const struct IStorageItemVtbl storage_item_vtbl =
{
    storage_item_QueryInterface,
    storage_item_AddRef,
    storage_item_Release,
    /* IInspectable methods */
    storage_item_GetIids,
    storage_item_GetRuntimeClassName,
    storage_item_GetTrustLevel,
    /* IStorageItem methods */
    storage_item_RenameAsyncOverloadDefaultOptions,
    storage_item_RenameAsync,
    storage_item_DeleteAsyncOverloadDefaultOptions,
    storage_item_DeleteAsync,
    storage_item_GetBasicPropertiesAsync,
    storage_item_get_Name,
    storage_item_get_Path,
    storage_item_get_Attributes,
    storage_item_get_DateCreated,
    storage_item_IsOfType,
};

struct storageFile
{
    IStorageFile IStorageFile_iface;
    IStorageItem IStorageItem_iface;
    struct winrt_obj core;
    WCHAR path[MAX_PATH];
};

static void WINAPI storage_file_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct storageFile, core ) );
}

static const struct winrt_flat_face_entry storage_file_faces[] =
{
    { &IID_IStringable, offsetof( struct storageFile, IStorageFile_iface ) },
    { &IID_IStorageFile, offsetof( struct storageFile, IStorageFile_iface ) },
    { &IID_IStorageItem, offsetof( struct storageFile, IStorageItem_iface ) },
};
static const GUID *const storage_file_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type storage_file_type =
{
    "Windows.Storage.StorageFile",
    NULL, 0, WINRT_FLAG_FLAT,
    NULL, storage_file_destroy,
    storage_file_reject_iids, ARRAY_SIZE( storage_file_reject_iids ),
    storage_file_faces, ARRAY_SIZE( storage_file_faces ),
};

static inline struct storageFile *impl_from_IStorageFile( IStorageFile *iface )
{
    return CONTAINING_RECORD( iface, struct storageFile, IStorageFile_iface );
}

static HRESULT WINAPI storageFile_QueryInterface( IStorageFile *iface, REFIID iid, void **out )
{
    struct storageFile *This = impl_from_IStorageFile( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &This->core, This->core.base, iid, out );
}

static ULONG WINAPI storageFile_AddRef( IStorageFile *iface )
{
    struct storageFile *This = impl_from_IStorageFile( iface );
    return winrt_obj_addref( &This->core );
}

static ULONG WINAPI storageFile_Release( IStorageFile *iface )
{
    struct storageFile *This = impl_from_IStorageFile( iface );
    return winrt_obj_release( &This->core );
}

static HRESULT WINAPI storageFile_GetIids( IStorageFile *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &storage_file_type, iid_count, iids );
}

static HRESULT WINAPI storageFile_GetRuntimeClassName( IStorageFile *iface, HSTRING *name )
{
    static const WCHAR class[] = L"Windows.Storage.StorageFile";
    return WindowsCreateString( class, ARRAY_SIZE(class) - 1, name );
}

static HRESULT WINAPI storageFile_GetTrustLevel( IStorageFile *iface, TrustLevel *level )
{
    *level = FullTrust;
    return S_OK;
}

static HRESULT WINAPI storageFile_get_FileType( IStorageFile *iface, HSTRING *value )
{
    struct storageFile *This = impl_from_IStorageFile( iface );
    const WCHAR *dot = wcsrchr( This->path, '.' );
    WCHAR ext[16] = L"";

    if (dot) lstrcpyW( ext, dot );
    return WindowsCreateString( ext, lstrlenW( ext ), value );
}

static HRESULT WINAPI storageFile_get_ContentType( IStorageFile *iface, HSTRING *value )
{
    return WindowsCreateString( L"*/*", 3, value );
}

static HRESULT WINAPI storageFile_OpenAsync( IStorageFile *iface, enum FileAccessMode mode,
        IAsyncOperation_IRandomAccessStream **operation )
{
    FIXME( "iface %p, mode %d, operation %p stub!\n", iface, mode, operation );
    *operation = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI storageFile_OpenTransactedWriteAsync( IStorageFile *iface,
        IAsyncOperation_StorageStreamTransaction **operation )
{
    FIXME( "iface %p, operation %p stub!\n", iface, operation );
    *operation = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI storageFile_CopyOverloadDefaultNameAndOptions( IStorageFile *iface, IStorageFolder *folder,
        IAsyncOperation_StorageFile **operation )
{
    FIXME( "iface %p, folder %p, operation %p stub!\n", iface, folder, operation );
    *operation = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI storageFile_CopyOverloadDefaultOptions( IStorageFile *iface, IStorageFolder *folder,
        HSTRING name, IAsyncOperation_StorageFile **operation )
{
    FIXME( "iface %p, folder %p, name %s, operation %p stub!\n", iface, folder, debugstr_hstring( name ), operation );
    *operation = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI storageFile_CopyOverload( IStorageFile *iface, IStorageFolder *folder, HSTRING name,
        enum NameCollisionOption option, IAsyncOperation_StorageFile **operation )
{
    FIXME( "iface %p, folder %p, name %s, option %d, operation %p stub!\n",
            iface, folder, debugstr_hstring( name ), option, operation );
    *operation = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI storageFile_CopyAndReplaceAsync( IStorageFile *iface, IStorageFile *file,
        IAsyncAction **operation )
{
    FIXME( "iface %p, file %p, operation %p stub!\n", iface, file, operation );
    *operation = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI storageFile_MoveOverloadDefaultNameAndOptions( IStorageFile *iface, IStorageFolder *folder,
        IAsyncAction **operation )
{
    FIXME( "iface %p, folder %p, operation %p stub!\n", iface, folder, operation );
    *operation = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI storageFile_MoveOverloadDefaultOptions( IStorageFile *iface, IStorageFolder *folder,
        HSTRING name, IAsyncAction **operation )
{
    FIXME( "iface %p, folder %p, name %s, operation %p stub!\n", iface, folder, debugstr_hstring( name ), operation );
    *operation = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI storageFile_MoveOverload( IStorageFile *iface, IStorageFolder *folder, HSTRING name,
        enum NameCollisionOption option, IAsyncAction **operation )
{
    FIXME( "iface %p, folder %p, name %s, option %d, operation %p stub!\n",
            iface, folder, debugstr_hstring( name ), option, operation );
    *operation = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI storageFile_MoveAndReplaceAsync( IStorageFile *iface, IStorageFile *file,
        IAsyncAction **operation )
{
    FIXME( "iface %p, file %p, operation %p stub!\n", iface, file, operation );
    *operation = NULL;
    return E_NOTIMPL;
}

static const struct IStorageFileVtbl storage_file_vtbl =
{
    storageFile_QueryInterface,
    storageFile_AddRef,
    storageFile_Release,
    storageFile_GetIids,
    storageFile_GetRuntimeClassName,
    storageFile_GetTrustLevel,
    storageFile_get_FileType,
    storageFile_get_ContentType,
    storageFile_OpenAsync,
    storageFile_OpenTransactedWriteAsync,
    storageFile_CopyOverloadDefaultNameAndOptions,
    storageFile_CopyOverloadDefaultOptions,
    storageFile_CopyOverload,
    storageFile_CopyAndReplaceAsync,
    storageFile_MoveOverloadDefaultNameAndOptions,
    storageFile_MoveOverloadDefaultOptions,
    storageFile_MoveOverload,
    storageFile_MoveAndReplaceAsync,
};

static struct storageFile *create_storage_file( const WCHAR *path )
{
    struct storageFile *file = calloc( 1, sizeof(*file) );

    if (!file) return NULL;
    file->IStorageFile_iface.lpVtbl = &storage_file_vtbl;
    file->IStorageItem_iface.lpVtbl = &storage_item_vtbl;
    winrt_obj_init_flat( &file->core, &storage_file_type, &file->IStorageFile_iface );
    lstrcpyW( file->path, path );
    return file;
}

/* ---- completed eager async operations (GetFileAsync/GetItemAsync/GetFilesAsync) ---- */

struct async_result
{
    IAsyncOperation_StorageFile op_file;
    IAsyncOperation_IStorageItem op_item;
    IAsyncOperation_IVectorView_StorageFile op_vec;
    IAsyncOperation_IVectorView_StorageFolder op_vecf;
    IAsyncInfo info;
    IVectorView_StorageFile view;
    IVectorView_StorageFolder view_folder;
    struct winrt_obj core;
    int kind;
    struct storageFile *file;
    struct storageFile *files[16];
    UINT32 file_count;
    struct storage_folder *folders[16];
    UINT32 folder_count;
    IUnknown *handler;
};

static void WINAPI async_result_destroy( struct winrt_obj *obj )
{
    struct async_result *This = CONTAINING_RECORD( obj, struct async_result, core );
    UINT32 i;

    if (This->handler) IUnknown_Release( This->handler );
    if (This->file) IStorageFile_Release( &This->file->IStorageFile_iface );
    for (i = 0; i < This->file_count; i++) IStorageFile_Release( &This->files[i]->IStorageFile_iface );
    for (i = 0; i < This->folder_count; i++) IStorageFolder_Release( &This->folders[i]->IStorageFolder_iface );
    free( This );
}

static const struct winrt_flat_face_entry async_result_faces[] =
{
    { &IID_IAsyncOperation_StorageFile, offsetof( struct async_result, op_file ) },
    { &IID_IAsyncOperationCompletedHandler_StorageFile, offsetof( struct async_result, op_file ) },
    { &IID_IAsyncOperation_IStorageItem, offsetof( struct async_result, op_item ) },
    { &IID_IAsyncOperationCompletedHandler_IStorageItem, offsetof( struct async_result, op_item ) },
    { &IID_IAsyncOperation_IVectorView_StorageFile, offsetof( struct async_result, op_vec ) },
    { &IID_IAsyncOperationCompletedHandler_IVectorView_StorageFile, offsetof( struct async_result, op_vec ) },
    { &IID_IAsyncOperation_IVectorView_StorageFolder, offsetof( struct async_result, op_vecf ) },
    { &IID_IAsyncOperationCompletedHandler_IVectorView_StorageFolder, offsetof( struct async_result, op_vecf ) },
    { &IID_IAsyncInfo, offsetof( struct async_result, info ) },
    { &IID_IVectorView_StorageFile, offsetof( struct async_result, view ) },
    { &IID_IVectorView_StorageFolder, offsetof( struct async_result, view_folder ) },
};
static const GUID *const async_result_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type async_result_type =
{
    "Windows.Foundation.IAsyncOperation",
    NULL, 0, WINRT_FLAG_FLAT,
    NULL, async_result_destroy,
    async_result_reject_iids, ARRAY_SIZE( async_result_reject_iids ),
    async_result_faces, ARRAY_SIZE( async_result_faces ),
};

static inline struct async_result *async_from_op( IAsyncOperation_StorageFile *iface )
{
    return CONTAINING_RECORD( iface, struct async_result, op_file );
}

static inline struct async_result *async_from_op_item( IAsyncOperation_IStorageItem *iface )
{
    return CONTAINING_RECORD( iface, struct async_result, op_item );
}

static inline struct async_result *async_from_op_vec( IAsyncOperation_IVectorView_StorageFile *iface )
{
    return CONTAINING_RECORD( iface, struct async_result, op_vec );
}

static inline struct async_result *async_from_info( IAsyncInfo *iface )
{
    return CONTAINING_RECORD( iface, struct async_result, info );
}

static inline struct async_result *async_from_view( IVectorView_StorageFile *iface )
{
    return CONTAINING_RECORD( iface, struct async_result, view );
}

static inline struct async_result *async_from_op_vecf( IAsyncOperation_IVectorView_StorageFolder *iface )
{
    return CONTAINING_RECORD( iface, struct async_result, op_vecf );
}

static inline struct async_result *async_from_viewf( IVectorView_StorageFolder *iface )
{
    return CONTAINING_RECORD( iface, struct async_result, view_folder );
}

static void async_invoke_handler( struct async_result *This )
{
    if (!This->handler) return;
    switch (This->kind)
    {
    case 0:
        {
            __FIAsyncOperationCompletedHandler_1_Windows__CStorage__CStorageFile *h = (void *)This->handler;
            h->lpVtbl->Invoke( h, (IAsyncOperation_StorageFile *)&This->op_file, 1 /* AsyncStatus_Completed */ );
            break;
        }
    case 1:
        {
            __FIAsyncOperationCompletedHandler_1_Windows__CStorage__CIStorageItem *h = (void *)This->handler;
            h->lpVtbl->Invoke( h, (IAsyncOperation_IStorageItem *)&This->op_item, 1 /* AsyncStatus_Completed */ );
            break;
        }
    case 2:
        {
            __FIAsyncOperationCompletedHandler_1___FIVectorView_1_Windows__CStorage__CStorageFile *h = (void *)This->handler;
            h->lpVtbl->Invoke( h, (IAsyncOperation_IVectorView_StorageFile *)&This->op_vec, 1 /* AsyncStatus_Completed */ );
            break;
        }
    default:
        {
            __FIAsyncOperationCompletedHandler_1___FIVectorView_1_Windows__CStorage__CStorageFolder *h = (void *)This->handler;
            h->lpVtbl->Invoke( h, (IAsyncOperation_IVectorView_StorageFolder *)&This->op_vecf, 1 /* AsyncStatus_Completed */ );
            break;
        }
    }
}

static HRESULT async_query( struct async_result *This, REFIID iid, void **out )
{
    TRACE( "iid %s out %p.\n", debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &This->core, This->core.base, iid, out );
}

static ULONG async_addref( struct async_result *This )
{
    return winrt_obj_addref( &This->core );
}

static ULONG async_release( struct async_result *This )
{
    return winrt_obj_release( &This->core );
}

#define ASYNC_FWD(name, type, from) \
static HRESULT WINAPI name##_QueryInterface( type *iface, REFIID iid, void **out ) { return async_query( from( iface ), iid, out ); } \
static ULONG WINAPI name##_addref( type *iface ) { return async_addref( from( iface ) ); } \
static ULONG WINAPI name##_release( type *iface ) { return async_release( from( iface ) ); } \
static HRESULT WINAPI name##_GetIids( type *iface, ULONG *count, IID **iids ) { return winrt_obj_get_iids( &async_result_type, count, iids ); } \
static HRESULT WINAPI name##_GetRuntimeClassName( type *iface, HSTRING *name ) { return WindowsCreateString( L"Windows.Foundation.IAsyncOperation", 34, name ); } \
static HRESULT WINAPI name##_GetTrustLevel( type *iface, TrustLevel *level ) { *level = FullTrust; return S_OK; } \

ASYNC_FWD(async_file, IAsyncOperation_StorageFile, async_from_op)
ASYNC_FWD(async_item, IAsyncOperation_IStorageItem, async_from_op_item)
ASYNC_FWD(async_vec, IAsyncOperation_IVectorView_StorageFile, async_from_op_vec)
ASYNC_FWD(async_info, IAsyncInfo, async_from_info)
ASYNC_FWD(async_view, IVectorView_StorageFile, async_from_view)
ASYNC_FWD(async_vecf, IAsyncOperation_IVectorView_StorageFolder, async_from_op_vecf)
ASYNC_FWD(async_viewf, IVectorView_StorageFolder, async_from_viewf)
static HRESULT WINAPI async_file_put_Completed( IAsyncOperation_StorageFile *iface,
        __FIAsyncOperationCompletedHandler_1_Windows__CStorage__CStorageFile *handler )
{
    struct async_result *This = async_from_op( iface );

    if (This->handler) IUnknown_Release( This->handler );
    This->handler = (IUnknown *)handler;
    if (handler) IUnknown_AddRef( This->handler );
    async_invoke_handler( This );
    return S_OK;
}

static HRESULT WINAPI async_file_get_Completed( IAsyncOperation_StorageFile *iface,
        IAsyncOperationCompletedHandler_StorageFile **handler )
{
    struct async_result *This = async_from_op( iface );

    *handler = (__FIAsyncOperationCompletedHandler_1_Windows__CStorage__CStorageFile *)This->handler;
    if (*handler) IUnknown_AddRef( (IUnknown *)*handler );
    return S_OK;
}

static HRESULT WINAPI async_file_GetResults( IAsyncOperation_StorageFile *iface, IStorageFile **results )
{
    struct async_result *This = async_from_op( iface );

    *results = &This->file->IStorageFile_iface;
    IStorageFile_AddRef( *results );
    return S_OK;
}

static const struct __FIAsyncOperation_1_Windows__CStorage__CStorageFileVtbl async_file_vtbl =
{
    async_file_QueryInterface, async_file_addref, async_file_release,
    async_file_GetIids, async_file_GetRuntimeClassName, async_file_GetTrustLevel,
    async_file_put_Completed, async_file_get_Completed, async_file_GetResults,
};

static HRESULT WINAPI async_item_put_Completed( IAsyncOperation_IStorageItem *iface,
        __FIAsyncOperationCompletedHandler_1_Windows__CStorage__CIStorageItem *handler )
{
    struct async_result *This = async_from_op_item( iface );

    if (This->handler) IUnknown_Release( This->handler );
    This->handler = (IUnknown *)handler;
    if (handler) IUnknown_AddRef( This->handler );
    async_invoke_handler( This );
    return S_OK;
}

static HRESULT WINAPI async_item_get_Completed( IAsyncOperation_IStorageItem *iface,
        IAsyncOperationCompletedHandler_IStorageItem **handler )
{
    struct async_result *This = async_from_op_item( iface );

    *handler = (__FIAsyncOperationCompletedHandler_1_Windows__CStorage__CIStorageItem *)This->handler;
    if (*handler) IUnknown_AddRef( (IUnknown *)*handler );
    return S_OK;
}

static HRESULT WINAPI async_item_GetResults( IAsyncOperation_IStorageItem *iface, IStorageItem **results )
{
    struct async_result *This = async_from_op_item( iface );

    *results = &This->file->IStorageItem_iface;
    IStorageFile_AddRef( &This->file->IStorageFile_iface );
    return S_OK;
}

static const struct __FIAsyncOperation_1_Windows__CStorage__CIStorageItemVtbl async_item_vtbl =
{
    async_item_QueryInterface, async_item_addref, async_item_release,
    async_item_GetIids, async_item_GetRuntimeClassName, async_item_GetTrustLevel,
    async_item_put_Completed, async_item_get_Completed, async_item_GetResults,
};

static HRESULT WINAPI async_vec_put_Completed( IAsyncOperation_IVectorView_StorageFile *iface,
        __FIAsyncOperationCompletedHandler_1___FIVectorView_1_Windows__CStorage__CStorageFile *handler )
{
    struct async_result *This = async_from_op_vec( iface );

    if (This->handler) IUnknown_Release( This->handler );
    This->handler = (IUnknown *)handler;
    if (handler) IUnknown_AddRef( This->handler );
    async_invoke_handler( This );
    return S_OK;
}

static HRESULT WINAPI async_vec_get_Completed( IAsyncOperation_IVectorView_StorageFile *iface,
        IAsyncOperationCompletedHandler_IVectorView_StorageFile **handler )
{
    struct async_result *This = async_from_op_vec( iface );

    *handler = (__FIAsyncOperationCompletedHandler_1___FIVectorView_1_Windows__CStorage__CStorageFile *)This->handler;
    if (*handler) IUnknown_AddRef( (IUnknown *)*handler );
    return S_OK;
}

static HRESULT WINAPI async_vec_GetResults( IAsyncOperation_IVectorView_StorageFile *iface,
        IVectorView_StorageFile **results )
{
    struct async_result *This = async_from_op_vec( iface );

    *results = &This->view;
    IInspectable_AddRef( (IInspectable *)*results );
    return S_OK;
}

static const struct __FIAsyncOperation_1___FIVectorView_1_Windows__CStorage__CStorageFileVtbl async_vec_vtbl =
{
    async_vec_QueryInterface, async_vec_addref, async_vec_release,
    async_vec_GetIids, async_vec_GetRuntimeClassName, async_vec_GetTrustLevel,
    async_vec_put_Completed, async_vec_get_Completed, async_vec_GetResults,
};

static HRESULT WINAPI async_vecf_put_Completed( IAsyncOperation_IVectorView_StorageFolder *iface,
        __FIAsyncOperationCompletedHandler_1___FIVectorView_1_Windows__CStorage__CStorageFolder *handler )
{
    struct async_result *This = async_from_op_vecf( iface );

    if (This->handler) IUnknown_Release( This->handler );
    This->handler = (IUnknown *)handler;
    if (handler) IUnknown_AddRef( This->handler );
    async_invoke_handler( This );
    return S_OK;
}

static HRESULT WINAPI async_vecf_get_Completed( IAsyncOperation_IVectorView_StorageFolder *iface,
        __FIAsyncOperationCompletedHandler_1___FIVectorView_1_Windows__CStorage__CStorageFolder **handler )
{
    struct async_result *This = async_from_op_vecf( iface );

    *handler = (__FIAsyncOperationCompletedHandler_1___FIVectorView_1_Windows__CStorage__CStorageFolder *)This->handler;
    if (*handler) IUnknown_AddRef( (IUnknown *)*handler );
    return S_OK;
}

static HRESULT WINAPI async_vecf_GetResults( IAsyncOperation_IVectorView_StorageFolder *iface,
        IVectorView_StorageFolder **results )
{
    struct async_result *This = async_from_op_vecf( iface );

    *results = &This->view_folder;
    IInspectable_AddRef( (IInspectable *)*results );
    return S_OK;
}

static const struct __FIAsyncOperation_1___FIVectorView_1_Windows__CStorage__CStorageFolderVtbl async_vecf_vtbl =
{
    async_vecf_QueryInterface, async_vecf_addref, async_vecf_release,
    async_vecf_GetIids, async_vecf_GetRuntimeClassName, async_vecf_GetTrustLevel,
    async_vecf_put_Completed, async_vecf_get_Completed, async_vecf_GetResults,
};

static HRESULT WINAPI async_viewf_GetAt( IVectorView_StorageFolder *iface, UINT32 index,
        IStorageFolder **item )
{
    struct async_result *This = async_from_viewf( iface );

    if (index >= This->folder_count) return E_INVALIDARG;
    *item = &This->folders[index]->IStorageFolder_iface;
    IStorageFolder_AddRef( *item );
    return S_OK;
}

static HRESULT WINAPI async_viewf_get_Size( IVectorView_StorageFolder *iface, UINT32 *size )
{
    struct async_result *This = async_from_viewf( iface );

    *size = This->folder_count;
    return S_OK;
}

static HRESULT WINAPI async_viewf_IndexOf( IVectorView_StorageFolder *iface, IStorageFolder *item,
        UINT32 *index, boolean *found )
{
    struct async_result *This = async_from_viewf( iface );
    UINT32 i;

    for (i = 0; i < This->folder_count; i++)
    {
        if (&This->folders[i]->IStorageFolder_iface == item)
        {
            *index = i;
            *found = TRUE;
            return S_OK;
        }
    }
    *index = 0;
    *found = FALSE;
    return S_OK;
}

static const struct __FIVectorView_1_Windows__CStorage__CStorageFolderVtbl async_viewf_vtbl =
{
    async_viewf_QueryInterface, async_viewf_addref, async_viewf_release,
    async_viewf_GetIids, async_viewf_GetRuntimeClassName, async_viewf_GetTrustLevel,
    async_viewf_GetAt, async_viewf_get_Size, async_viewf_IndexOf,
};

static HRESULT WINAPI async_info_get_Id( IAsyncInfo *iface, UINT32 *id )
{
    *id = 1;
    return S_OK;
}

static HRESULT WINAPI async_info_get_Status( IAsyncInfo *iface, enum AsyncStatus *status )
{
    *status = 1 /* AsyncStatus_Completed */;
    return S_OK;
}

static HRESULT WINAPI async_info_get_ErrorCode( IAsyncInfo *iface, HRESULT *code )
{
    *code = S_OK;
    return S_OK;
}

static HRESULT WINAPI async_info_Cancel( IAsyncInfo *iface )
{
    return S_OK;
}

static HRESULT WINAPI async_info_Close( IAsyncInfo *iface )
{
    return S_OK;
}

static HRESULT WINAPI async_info_GetResults( IAsyncInfo *iface, HRESULT *code )
{
    *code = S_OK;
    return S_OK;
}

static const struct IAsyncInfoVtbl async_info_vtbl =
{
    async_info_QueryInterface, async_info_addref, async_info_release,
    async_info_GetIids, async_info_GetRuntimeClassName, async_info_GetTrustLevel,
    async_info_get_Id, async_info_get_Status, async_info_get_ErrorCode,
    async_info_Cancel, async_info_Close,
};

static HRESULT WINAPI async_view_GetAt( IVectorView_StorageFile *iface, UINT32 index,
        IStorageFile **item )
{
    struct async_result *This = async_from_view( iface );

    if (index >= This->file_count) return E_INVALIDARG;
    *item = &This->files[index]->IStorageFile_iface;
    IStorageFile_AddRef( *item );
    return S_OK;
}

static HRESULT WINAPI async_view_get_Size( IVectorView_StorageFile *iface, UINT32 *size )
{
    struct async_result *This = async_from_view( iface );

    *size = This->file_count;
    return S_OK;
}

static HRESULT WINAPI async_view_IndexOf( IVectorView_StorageFile *iface, IStorageFile *item,
        UINT32 *index, boolean *found )
{
    struct async_result *This = async_from_view( iface );
    UINT32 i;

    for (i = 0; i < This->file_count; i++)
    {
        if (&This->files[i]->IStorageFile_iface == item)
        {
            *index = i;
            *found = TRUE;
            return S_OK;
        }
    }
    *index = 0;
    *found = FALSE;
    return S_OK;
}

static const struct __FIVectorView_1_Windows__CStorage__CStorageFileVtbl async_view_vtbl =
{
    async_view_QueryInterface, async_view_addref, async_view_release,
    async_view_GetIids, async_view_GetRuntimeClassName, async_view_GetTrustLevel,
    async_view_GetAt, async_view_get_Size, async_view_IndexOf,
};

static struct storage_folder *make_storage_folder( const WCHAR *path )
{
    struct storage_folder *folder = calloc( 1, sizeof(*folder) );

    if (!folder) return NULL;
    folder->IStorageFolder_iface.lpVtbl = &storage_folder_vtbl;
    folder->IStorageItem_iface.lpVtbl = &storage_item_vtbl;
    winrt_obj_init_flat( &folder->core, &storage_folder_type, &folder->IStorageFolder_iface );
    lstrcpyW( folder->path, path );
    return folder;
}

static void fill_named_file( WCHAR *path, const WCHAR *root, HSTRING name )
{
    const WCHAR *n;

    lstrcpyW( path, root );
    if ((n = WindowsGetStringRawBuffer( name, NULL )) && *n)
    {
        lstrcatW( path, L"\\" );
        lstrcatW( path, n );
    }
    else lstrcatW( path, L"\\AppXManifest.xml" );
}

static void enumerate_dir( struct async_result *async, const WCHAR *root, int folders_only )
{
    WCHAR pattern[MAX_PATH];
    WIN32_FIND_DATAW data;
    HANDLE handle;

    lstrcpyW( pattern, root );
    lstrcatW( pattern, L"\\*" );
    if ((handle = FindFirstFileW( pattern, &data )) == INVALID_HANDLE_VALUE) return;
    do
    {
        if (!lstrcmpW( data.cFileName, L"." ) || !lstrcmpW( data.cFileName, L".." )) continue;
        if (folders_only ? !(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                         : !!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            continue;
        lstrcpyW( pattern, root );
        lstrcatW( pattern, L"\\" );
        lstrcatW( pattern, data.cFileName );
        if (folders_only)
        {
            if (async->folder_count < ARRAY_SIZE(async->folders) &&
                    (async->folders[async->folder_count] = make_storage_folder( pattern )))
                async->folder_count++;
        }
        else if (async->file_count < ARRAY_SIZE(async->files) &&
                (async->files[async->file_count] = create_storage_file( pattern )))
            async->file_count++;
    } while (async->file_count + async->folder_count < 16 && FindNextFileW( handle, &data ));
    FindClose( handle );
}

static HRESULT create_async_result( struct storage_folder *folder, int kind,
        HSTRING name, IInspectable **ret )
{
    struct async_result *async = calloc( 1, sizeof(*async) );
    WCHAR path[MAX_PATH];

    if (!async) return E_OUTOFMEMORY;
    if (!folder->path[0]) package_root_path( folder->path, ARRAY_SIZE(folder->path) );
    async->kind = kind;
    async->op_file.lpVtbl = &async_file_vtbl;
    async->op_item.lpVtbl = &async_item_vtbl;
    async->op_vec.lpVtbl = &async_vec_vtbl;
    async->op_vecf.lpVtbl = &async_vecf_vtbl;
    async->info.lpVtbl = &async_info_vtbl;
    async->view.lpVtbl = &async_view_vtbl;
    async->view_folder.lpVtbl = &async_viewf_vtbl;
    winrt_obj_init_flat( &async->core, &async_result_type, &async->op_file );

    if (kind <= 1)
    {
        fill_named_file( path, folder->path, name );
        if (!(async->file = create_storage_file( path )))
        {
            free( async );
            return E_OUTOFMEMORY;
        }
        async->files[0] = async->file;
        async->file_count = 1;
    }
    else
    {
        enumerate_dir( async, folder->path, kind == 3 );
        if (kind == 2 && !async->file_count)
        {
            fill_named_file( path, folder->path, NULL );
            if (!(async->file = create_storage_file( path )))
            {
                free( async );
                return E_OUTOFMEMORY;
            }
            async->files[0] = async->file;
            async->file_count = 1;
        }
    }
    switch (kind)
    {
    case 0: *ret = (IInspectable *)&async->op_file; break;
    case 1: *ret = (IInspectable *)&async->op_item; break;
    case 3: *ret = (IInspectable *)&async->op_vecf; break;
    default: *ret = (IInspectable *)&async->op_vec; break;
    }
    IInspectable_AddRef( *ret );
    return S_OK;
}


static const GUID IID_IPackage8 =
    { 0x2c584f7b, 0xce2a, 0x4be6, { 0xa0, 0x93, 0x77, 0xcf, 0xbb, 0x2a, 0x7e, 0xa1 } };

struct package
{
    IPackage IPackage_iface;
    IPackage2 IPackage2_iface;
    const void *IPackage8_vtbl;
    struct winrt_obj core;
};

static void WINAPI package_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct package, core ) );
}

static const struct winrt_flat_face_entry package_faces[] =
{
    { &IID_IPackage, offsetof( struct package, IPackage_iface ) },
    { &IID_IPackage2, offsetof( struct package, IPackage2_iface ) },
    { &IID_IPackage8, offsetof( struct package, IPackage8_vtbl ) },
};
static const struct winrt_type package_type =
{
    "Windows.ApplicationModel.Package",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, package_destroy, NULL, 0,
    package_faces, ARRAY_SIZE( package_faces ),
};

static inline struct package *impl_from_IPackage( IPackage *iface )
{
    return CONTAINING_RECORD( iface, struct package, IPackage_iface );
}

static HRESULT WINAPI package_QueryInterface( IPackage *iface, REFIID iid, void **out )
{
    struct package *impl = impl_from_IPackage( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI package_AddRef( IPackage *iface )
{
    struct package *impl = impl_from_IPackage( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI package_Release( IPackage *iface )
{
    struct package *impl = impl_from_IPackage( iface );
    ULONG ref = winrt_obj_release( &impl->core );

    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );

    return ref;
}

static HRESULT WINAPI package_GetIids( IPackage *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &package_type, iid_count, iids );
}

static HRESULT WINAPI package_GetRuntimeClassName( IPackage *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI package_GetTrustLevel( IPackage *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

struct package_id
{
    IPackageId IPackageId_iface;
    struct winrt_obj core;
};

static void WINAPI package_id_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct package_id, core ) );
}

static const struct winrt_flat_face_entry package_id_faces[] =
{
    { &IID_IPackageId, offsetof( struct package_id, IPackageId_iface ) },
};
static const GUID *const package_id_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type package_id_type =
{
    "Windows.ApplicationModel.PackageId",
    NULL, 0, WINRT_FLAG_FLAT,
    NULL, package_id_destroy,
    package_id_reject_iids, ARRAY_SIZE( package_id_reject_iids ),
    package_id_faces, ARRAY_SIZE( package_id_faces ),
};

static inline struct package_id *impl_from_IPackageId( IPackageId *iface )
{
    return CONTAINING_RECORD( iface, struct package_id, IPackageId_iface );
}

static HRESULT WINAPI package_id_QueryInterface( IPackageId *iface, REFIID iid, void **out )
{
    struct package_id *impl = impl_from_IPackageId( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI package_id_AddRef( IPackageId *iface )
{
    struct package_id *impl = impl_from_IPackageId( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "package_id %p increasing refcount to %lu.\n", impl, ref );
    return ref;
}

static ULONG WINAPI package_id_Release( IPackageId *iface )
{
    struct package_id *impl = impl_from_IPackageId( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "package_id %p decreasing refcount to %lu.\n", impl, ref );
    return ref;
}

static HRESULT WINAPI package_id_GetIids( IPackageId *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &package_id_type, count, iids );
}

static HRESULT WINAPI package_id_GetTrustLevel( IPackageId *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

struct package_manifest_meta
{
    WCHAR manifest_path[MAX_PATH + 32];
    WCHAR id_name[256];
    WCHAR id_publisher[512];
    WCHAR id_version[64];
    WCHAR display_name[256];
    WCHAR publisher_display_name[256];
    WCHAR description[512];
    BOOL loaded;
};

static void get_package_manifest_meta( struct package_manifest_meta *out );

static HRESULT WINAPI package_id_get_Name( IPackageId *iface, HSTRING *value )
{
    WCHAR buf[MAX_PATH], *us;
    UINT32 len = ARRAY_SIZE(buf);
    struct package_manifest_meta meta;

    if (GetCurrentPackageFamilyName( &len, buf ) == ERROR_SUCCESS && buf[0])
        ;
    else if (len = ARRAY_SIZE(buf), GetCurrentPackageFullName( &len, buf ) == ERROR_SUCCESS && buf[0])
        ;
    else if (package_get_reg_str( L"PackageFamilyName", buf, ARRAY_SIZE(buf) ) ||
             package_get_reg_str( L"PackageFullName", buf, ARRAY_SIZE(buf) ))
        ;
    else
    {
        get_package_manifest_meta( &meta );
        if (meta.id_name[0]) lstrcpynW( buf, meta.id_name, ARRAY_SIZE(buf) );
        else buf[0] = 0;
    }
    if ((us = wcschr( buf, '_' ))) *us = 0;
    return WindowsCreateString( buf, wcslen(buf), value );
}

static HRESULT WINAPI package_id_get_Version( IPackageId *iface, struct PackageVersion *value )
{
    WCHAR full[MAX_PATH];
    const WCHAR *us;
    UINT32 len = ARRAY_SIZE(full);
    struct package_manifest_meta meta;
    unsigned int maj = 0, min = 0, bld = 0, rev = 0;

    if (!value) return E_POINTER;
    full[0] = 0;
    if (GetCurrentPackageFullName( &len, full ) != ERROR_SUCCESS || !full[0])
    {
        if (!package_get_reg_str( L"PackageFullName", full, ARRAY_SIZE(full) ))
            full[0] = 0;
    }
    if (full[0] && (us = wcschr( full, '_' )) &&
        swscanf( us + 1, L"%u.%u.%u.%u", &maj, &min, &bld, &rev ) == 4)
    {
        value->Major = (UINT16)maj;
        value->Minor = (UINT16)min;
        value->Build = (UINT16)bld;
        value->Revision = (UINT16)rev;
        return S_OK;
    }
    get_package_manifest_meta( &meta );
    if (meta.id_version[0] && swscanf( meta.id_version, L"%u.%u.%u.%u", &maj, &min, &bld, &rev ) == 4)
    {
        value->Major = (UINT16)maj;
        value->Minor = (UINT16)min;
        value->Build = (UINT16)bld;
        value->Revision = (UINT16)rev;
        return S_OK;
    }
    value->Major = 0;
    value->Minor = 0;
    value->Build = 0;
    value->Revision = 0;
    return S_OK;
}

static HRESULT WINAPI package_id_get_Architecture( IPackageId *iface, enum __x_ABI_CWindows_CSystem_CProcessorArchitecture *value )
{
    if (!value) return E_POINTER;
    *value = 9; /* X64 */
    return S_OK;
}

static HRESULT WINAPI package_id_get_ResourceId( IPackageId *iface, HSTRING *value )
{
    return WindowsCreateString( L"", 0, value );
}

static HRESULT WINAPI package_id_get_Publisher( IPackageId *iface, HSTRING *value )
{
    WCHAR buf[MAX_PATH];
    struct package_manifest_meta meta;

    if (!package_get_reg_str( L"PackagePublisher", buf, ARRAY_SIZE(buf) ))
    {
        get_package_manifest_meta( &meta );
        if (meta.id_publisher[0]) lstrcpynW( buf, meta.id_publisher, ARRAY_SIZE(buf) );
        else buf[0] = 0;
    }
    return WindowsCreateString( buf, wcslen(buf), value );
}

static HRESULT WINAPI package_id_get_PublisherId( IPackageId *iface, HSTRING *value )
{
    WCHAR buf[MAX_PATH], *sep;
    UINT32 len = ARRAY_SIZE(buf);

    if (!package_get_reg_str( L"PackagePublisherId", buf, ARRAY_SIZE(buf) ))
    {
        buf[0] = 0;
        if ((GetCurrentPackageFamilyName( &len, buf ) == ERROR_SUCCESS && buf[0]) ||
            package_get_reg_str( L"PackageFamilyName", buf, ARRAY_SIZE(buf) ))
        {
            if ((sep = wcsrchr( buf, '_' )) && sep[1])
                memmove( buf, sep + 1, (wcslen( sep + 1 ) + 1) * sizeof(WCHAR) );
            else
                buf[0] = 0;
        }
        else buf[0] = 0;
    }
    return WindowsCreateString( buf, wcslen(buf), value );
}

static HRESULT WINAPI package_id_get_FullName( IPackageId *iface, HSTRING *value )
{
    WCHAR buf[MAX_PATH];
    UINT32 len = ARRAY_SIZE(buf);

    if ((GetCurrentPackageFullName( &len, buf ) != ERROR_SUCCESS || !buf[0]) &&
        !package_get_reg_str( L"PackageFullName", buf, ARRAY_SIZE(buf) ))
        buf[0] = 0;
    return WindowsCreateString( buf, wcslen(buf), value );
}

static HRESULT WINAPI package_id_get_FamilyName( IPackageId *iface, HSTRING *value )
{
    WCHAR buf[MAX_PATH];
    UINT32 len = ARRAY_SIZE(buf);

    if ((GetCurrentPackageFamilyName( &len, buf ) != ERROR_SUCCESS || !buf[0]) &&
        !package_get_reg_str( L"PackageFamilyName", buf, ARRAY_SIZE(buf) ))
        buf[0] = 0;
    return WindowsCreateString( buf, wcslen(buf), value );
}

static HRESULT WINAPI package_id_GetRuntimeClassName( IPackageId *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.ApplicationModel.PackageId", 34, name );
}

static const struct IPackageIdVtbl package_id_vtbl =
{
    package_id_QueryInterface,
    package_id_AddRef,
    package_id_Release,
    package_id_GetIids,
    package_id_GetRuntimeClassName,
    package_id_GetTrustLevel,
    package_id_get_Name,
    package_id_get_Version,
    package_id_get_Architecture,
    package_id_get_ResourceId,
    package_id_get_Publisher,
    package_id_get_PublisherId,
    package_id_get_FullName,
    package_id_get_FamilyName,
};

static HRESULT WINAPI package_get_Id( IPackage *iface, IPackageId **value )
{
    struct package_id *impl;
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_INVALIDARG;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IPackageId_iface.lpVtbl = &package_id_vtbl;
    winrt_obj_init_flat( &impl->core, &package_id_type, &impl->IPackageId_iface );
    *value = &impl->IPackageId_iface;
    return S_OK;
}

static HRESULT WINAPI package_get_InstalledLocation( IPackage *iface, IStorageFolder **value )
{
    struct storage_folder *impl;

    TRACE( "iface %p, value %p\n", iface, value );

    if (!value) return E_INVALIDARG;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;

    impl->IStorageFolder_iface.lpVtbl = &storage_folder_vtbl;
    impl->IStorageItem_iface.lpVtbl = &storage_item_vtbl;
    winrt_obj_init_flat( &impl->core, &storage_folder_type, &impl->IStorageFolder_iface );

    *value = &impl->IStorageFolder_iface;
    TRACE( "created IStorageFolder %p.\n", *value );
    return S_OK;
}

static HRESULT WINAPI package_get_IsFramework( IPackage *iface, boolean *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI package_get_Dependencies( IPackage *iface, IVectorView_Package **value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static const struct IPackageVtbl package_vtbl =
{
    package_QueryInterface,
    package_AddRef,
    package_Release,
    /* IInspectable methods */
    package_GetIids,
    package_GetRuntimeClassName,
    package_GetTrustLevel,
    /* IPackage methods */
    package_get_Id,
    package_get_InstalledLocation,
    package_get_IsFramework,
    package_get_Dependencies,
};

DEFINE_IINSPECTABLE( package2, IPackage2, struct package, IPackage_iface )

static SRWLOCK package_meta_lock = SRWLOCK_INIT;
static struct package_manifest_meta package_meta_cache;

static BOOL xml_is_space_w( WCHAR c )
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static void xml_trim_w( WCHAR *s )
{
    WCHAR *start = s, *end;

    while (*start && xml_is_space_w( *start )) start++;
    if (start != s) memmove( s, start, (wcslen( start ) + 1) * sizeof(WCHAR) );
    end = s + wcslen( s );
    while (end > s && xml_is_space_w( end[-1] )) *--end = 0;
}

static void xml_unescape_w( WCHAR *s )
{
    WCHAR *r = s, *w = s;

    while (*r)
    {
        if (*r == '&')
        {
            if (!wcsncmp( r, L"&amp;", 5 )) { *w++ = '&'; r += 5; continue; }
            if (!wcsncmp( r, L"&lt;", 4 )) { *w++ = '<'; r += 4; continue; }
            if (!wcsncmp( r, L"&gt;", 4 )) { *w++ = '>'; r += 4; continue; }
            if (!wcsncmp( r, L"&quot;", 6 )) { *w++ = '"'; r += 6; continue; }
            if (!wcsncmp( r, L"&apos;", 6 )) { *w++ = '\''; r += 6; continue; }
            if (r[1] == '#')
            {
                WCHAR *semi = wcschr( r + 2, ';' );
                if (semi && semi - (r + 2) <= 8)
                {
                    unsigned long cp = (r[2] == 'x' || r[2] == 'X')
                            ? wcstoul( r + 3, NULL, 16 )
                            : wcstoul( r + 2, NULL, 10 );
                    if (cp > 0 && cp <= 0xffff)
                    {
                        *w++ = (WCHAR)cp;
                        r = semi + 1;
                        continue;
                    }
                }
            }
        }
        *w++ = *r++;
    }
    *w = 0;
}

static const WCHAR *xml_skip_ignored_w( const WCHAR *p, const WCHAR *limit )
{
    const WCHAR *end;

    if (p + 4 <= limit && !wcsncmp( p, L"<!--", 4 ))
    {
        end = wcsstr( p + 4, L"-->" );
        return (end && end + 3 <= limit) ? end + 3 : limit;
    }
    if (p + 2 <= limit && !wcsncmp( p, L"<?", 2 ))
    {
        end = wcsstr( p + 2, L"?>" );
        return (end && end + 2 <= limit) ? end + 2 : limit;
    }
    if (p + 9 <= limit && !wcsncmp( p, L"<![CDATA[", 9 ))
    {
        end = wcsstr( p + 9, L"]]>" );
        return (end && end + 3 <= limit) ? end + 3 : limit;
    }
    return NULL;
}

static const WCHAR *xml_find_tag_gt_w( const WCHAR *tag, const WCHAR *limit )
{
    const WCHAR *p = tag + 1;
    WCHAR quote = 0;

    while (p < limit && *p)
    {
        if (quote)
        {
            if (*p == quote) quote = 0;
        }
        else if (*p == '"' || *p == '\'')
        {
            quote = *p;
        }
        else if (*p == '>')
        {
            return p;
        }
        p++;
    }
    return NULL;
}

static BOOL xml_name_matches_w( const WCHAR *name_start, SIZE_T name_len,
                                const WCHAR *target, BOOL allow_ns_prefix )
{
    SIZE_T target_len = wcslen( target );

    if (!allow_ns_prefix)
        return name_len == target_len && !wcsncmp( name_start, target, target_len );

    if (name_len == target_len && !wcsncmp( name_start, target, target_len ))
        return TRUE;
    if (name_len > target_len + 1 &&
        name_start[name_len - target_len - 1] == ':' &&
        !wcsncmp( name_start + name_len - target_len, target, target_len ))
        return TRUE;
    return FALSE;
}

static const WCHAR *xml_find_tag_w( const WCHAR *start, const WCHAR *limit,
                                    const WCHAR *name, BOOL allow_ns_prefix,
                                    const WCHAR **gt_out )
{
    const WCHAR *p = start;

    while (p < limit && (p = wcschr( p, '<' )) && p < limit)
    {
        const WCHAR *skip, *gt, *name_start, *name_end;

        if ((skip = xml_skip_ignored_w( p, limit )))
        {
            p = skip;
            continue;
        }
        if (!(gt = xml_find_tag_gt_w( p, limit ))) return NULL;
        if (p + 1 < gt && p[1] != '/' && p[1] != '!')
        {
            name_start = p + 1;
            name_end = name_start;
            while (name_end < gt && !xml_is_space_w( *name_end ) && *name_end != '/')
                name_end++;
            if (xml_name_matches_w( name_start, name_end - name_start, name, allow_ns_prefix ))
            {
                if (gt_out) *gt_out = gt;
                return p;
            }
        }
        p = gt + 1;
    }
    return NULL;
}

static BOOL xml_find_element_range_w( const WCHAR *start, const WCHAR *limit, const WCHAR *name,
                                      const WCHAR **content_start, const WCHAR **content_end )
{
    const WCHAR *p = start, *open_gt, *q;
    SIZE_T target_len = wcslen( name );
    int depth;

    while ((p = xml_find_tag_w( p, limit, name, FALSE, &open_gt )))
    {
        const WCHAR *tail = open_gt;
        while (tail > p && xml_is_space_w( tail[-1] )) tail--;
        if (tail > p && tail[-1] == '/')
        {
            p = open_gt + 1;
            continue;
        }

        depth = 1;
        q = open_gt + 1;
        while (q < limit && (q = wcschr( q, '<' )) && q < limit)
        {
            const WCHAR *skip, *gt, *ns, *ne;

            if ((skip = xml_skip_ignored_w( q, limit )))
            {
                q = skip;
                continue;
            }
            if (!(gt = xml_find_tag_gt_w( q, limit ))) return FALSE;
            if (q + 1 < gt && q[1] == '/')
            {
                ns = q + 2;
                ne = ns;
                while (ne < gt && !xml_is_space_w( *ne )) ne++;
                if ((SIZE_T)(ne - ns) == target_len && !wcsncmp( ns, name, target_len ))
                {
                    if (--depth == 0)
                    {
                        *content_start = open_gt + 1;
                        *content_end = q;
                        return TRUE;
                    }
                }
            }
            else if (q + 1 < gt && q[1] != '!')
            {
                const WCHAR *t2 = gt;
                while (t2 > q && xml_is_space_w( t2[-1] )) t2--;
                if (!(t2 > q && t2[-1] == '/'))
                {
                    ns = q + 1;
                    ne = ns;
                    while (ne < gt && !xml_is_space_w( *ne ) && *ne != '/') ne++;
                    if ((SIZE_T)(ne - ns) == target_len && !wcsncmp( ns, name, target_len ))
                        depth++;
                }
            }
            q = gt + 1;
        }
        return FALSE;
    }
    return FALSE;
}

static BOOL xml_extract_element_text_w( const WCHAR *start, const WCHAR *limit,
                                        const WCHAR *name, WCHAR *out, DWORD cch )
{
    const WCHAR *cstart, *cend;
    SIZE_T len;

    if (!cch) return FALSE;
    out[0] = 0;
    if (!xml_find_element_range_w( start, limit, name, &cstart, &cend )) return FALSE;
    len = min( (SIZE_T)(cend - cstart), (SIZE_T)(cch - 1) );
    memcpy( out, cstart, len * sizeof(WCHAR) );
    out[len] = 0;
    xml_unescape_w( out );
    xml_trim_w( out );
    return out[0] != 0;
}

static BOOL xml_tag_get_attr_w( const WCHAR *tag, const WCHAR *gt,
                                const WCHAR *attr, WCHAR *out, DWORD cch )
{
    const WCHAR *p = tag + 1;
    SIZE_T attr_len = wcslen( attr );

    if (!cch) return FALSE;
    out[0] = 0;
    while (p < gt && !xml_is_space_w( *p ) && *p != '/') p++;

    while (p < gt)
    {
        const WCHAR *ks, *ke, *vs, *ve;
        WCHAR quote;

        while (p < gt && (xml_is_space_w( *p ) || *p == '/')) p++;
        if (p >= gt) break;
        ks = p;
        while (p < gt && *p != '=' && !xml_is_space_w( *p ) && *p != '/') p++;
        ke = p;
        while (p < gt && xml_is_space_w( *p )) p++;
        if (p >= gt || *p != '=') continue;
        p++;
        while (p < gt && xml_is_space_w( *p )) p++;
        if (p >= gt || (*p != '"' && *p != '\'')) continue;
        quote = *p++;
        vs = p;
        while (p < gt && *p != quote) p++;
        ve = p;
        if (p < gt && *p == quote) p++;

        if ((SIZE_T)(ke - ks) == attr_len && !wcsncmp( ks, attr, attr_len ))
        {
            SIZE_T len = min( (SIZE_T)(ve - vs), (SIZE_T)(cch - 1) );
            memcpy( out, vs, len * sizeof(WCHAR) );
            out[len] = 0;
            xml_unescape_w( out );
            xml_trim_w( out );
            return out[0] != 0;
        }
    }
    return FALSE;
}

static WCHAR *read_manifest_wide( const WCHAR *path )
{
    HANDLE file;
    DWORD size, rd = 0;
    char *raw;
    WCHAR *xml = NULL;

    file = CreateFileW( path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL );
    if (file == INVALID_HANDLE_VALUE) return NULL;

    size = GetFileSize( file, NULL );
    if (!size || size == INVALID_FILE_SIZE || size > 4 * 1024 * 1024 ||
        !(raw = malloc( size + 2 )))
    {
        CloseHandle( file );
        return NULL;
    }
    if (!ReadFile( file, raw, size, &rd, NULL ) || !rd)
    {
        free( raw );
        CloseHandle( file );
        return NULL;
    }
    CloseHandle( file );
    raw[rd] = 0;
    raw[rd + 1] = 0;

    if (rd >= 2 && (unsigned char)raw[0] == 0xff && (unsigned char)raw[1] == 0xfe)
    {
        DWORD wlen = (rd - 2) / sizeof(WCHAR);
        if ((xml = malloc( (wlen + 1) * sizeof(WCHAR) )))
        {
            memcpy( xml, raw + 2, wlen * sizeof(WCHAR) );
            xml[wlen] = 0;
        }
    }
    else
    {
        const char *utf8 = raw;
        int wlen;
        if (rd >= 3 && (unsigned char)raw[0] == 0xef &&
            (unsigned char)raw[1] == 0xbb && (unsigned char)raw[2] == 0xbf)
            utf8 += 3;
        wlen = MultiByteToWideChar( CP_UTF8, 0, utf8, -1, NULL, 0 );
        if (wlen > 0 && (xml = malloc( (SIZE_T)wlen * sizeof(WCHAR) )))
            MultiByteToWideChar( CP_UTF8, 0, utf8, -1, xml, wlen );
    }

    free( raw );
    return xml;
}

static BOOL is_ms_resource_uri( const WCHAR *s )
{
    return s && !wcsnicmp( s, L"ms-resource:", 12 );
}

static BOOL resolve_ms_resource_uri( const WCHAR *uri, WCHAR *out, DWORD cch )
{
    static const IID iid_resource_loader_statics2 =
        {0x0cc04141, 0x6466, 0x4989, {0x94, 0x94, 0x0b, 0x82, 0xdf, 0xc5, 0x3f, 0x1f}};
    static const WCHAR class_name[] = L"Windows.ApplicationModel.Resources.ResourceLoader";
    const WCHAR *p, *candidates[2];
    WCHAR key[256];
    HSTRING hclass = NULL;
    void *statics = NULL, *loader = NULL;
    HRESULT (STDMETHODCALLTYPE *get_for_view_independent)( void *, void ** );
    HRESULT (STDMETHODCALLTYPE *get_string)( void *, HSTRING, HSTRING * );
    ULONG (STDMETHODCALLTYPE *release_fn)( void * );
    UINT32 cand_count = 0, i;
    BOOL resolved = FALSE;

    if (!is_ms_resource_uri( uri ) || !out || !cch) return FALSE;
    out[0] = 0;

    p = uri + 12;
    if (p[0] == '/' && p[1] == '/')
    {
        p += 2;
        while (*p && *p != '/') p++;
        if (*p == '/') p++;
    }
    else if (*p == '/')
    {
        p++;
    }
    if (!*p) return FALSE;

    lstrcpynW( key, p, ARRAY_SIZE(key) );
    candidates[cand_count++] = key;
    if (!wcsnicmp( key, L"Resources/", 10 ) || !wcsnicmp( key, L"Resources\\", 10 ))
    {
        if (key[10]) candidates[cand_count++] = key + 10;
    }

    if (FAILED( WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, &hclass ) ))
        return FALSE;
    if (FAILED( RoGetActivationFactory( hclass, &iid_resource_loader_statics2, &statics ) ) || !statics)
    {
        WindowsDeleteString( hclass );
        return FALSE;
    }
    WindowsDeleteString( hclass );

    get_for_view_independent = (void *)((void **)(*(void **)statics))[8];
    if (SUCCEEDED( get_for_view_independent( statics, &loader ) ) && loader)
    {
        get_string = (void *)((void **)(*(void **)loader))[6];
        for (i = 0; i < cand_count && !resolved; i++)
        {
            HSTRING hkey = NULL, hval = NULL;
            if (SUCCEEDED( WindowsCreateString( candidates[i], wcslen( candidates[i] ), &hkey ) ))
            {
                if (SUCCEEDED( get_string( loader, hkey, &hval ) ) && hval)
                {
                    const WCHAR *raw = WindowsGetStringRawBuffer( hval, NULL );
                    if (raw && raw[0] && wcsicmp( raw, candidates[i] ) && !is_ms_resource_uri( raw ))
                    {
                        lstrcpynW( out, raw, cch );
                        resolved = out[0] != 0;
                    }
                    WindowsDeleteString( hval );
                }
                WindowsDeleteString( hkey );
            }
        }
        release_fn = (void *)((void **)(*(void **)loader))[2];
        release_fn( loader );
    }

    release_fn = (void *)((void **)(*(void **)statics))[2];
    release_fn( statics );
    return resolved;
}

static BOOL resolve_manifest_string( const WCHAR *raw, WCHAR *out, DWORD cch )
{
    if (!raw || !raw[0] || !out || !cch) return FALSE;
    if (!is_ms_resource_uri( raw ))
    {
        lstrcpynW( out, raw, cch );
        return out[0] != 0;
    }
    return resolve_ms_resource_uri( raw, out, cch );
}

static BOOL extract_cn_from_publisher( const WCHAR *pub, WCHAR *out, DWORD cch )
{
    const WCHAR *p = pub, *start, *end;
    SIZE_T len;

    if (!pub || !pub[0] || !out || !cch) return FALSE;
    out[0] = 0;

    while (*p)
    {
        while (*p && (xml_is_space_w( *p ) || *p == ',')) p++;
        if (!wcsnicmp( p, L"CN=", 3 ))
        {
            p += 3;
            while (*p && xml_is_space_w( *p )) p++;
            if (*p == '"')
            {
                start = ++p;
                while (*p && *p != '"') p++;
                end = p;
            }
            else
            {
                start = p;
                while (*p && *p != ',') p++;
                end = p;
            }
            len = min( (SIZE_T)(end - start), (SIZE_T)(cch - 1) );
            memcpy( out, start, len * sizeof(WCHAR) );
            out[len] = 0;
            xml_trim_w( out );
            return out[0] != 0;
        }
        while (*p && *p != ',')
        {
            if (*p == '"')
            {
                p++;
                while (*p && *p != '"') p++;
                if (*p == '"') p++;
            }
            else p++;
        }
    }
    return FALSE;
}

static BOOL load_package_manifest_metadata( const WCHAR *manifest_path, struct package_manifest_meta *meta )
{
    WCHAR *xml;
    WCHAR prop_disp[256] = {0}, prop_pub[256] = {0}, prop_desc[512] = {0};
    WCHAR vis_disp[256] = {0};
    WCHAR buf[512];
    BOOL from_manifest = FALSE;

    memset( meta, 0, sizeof(*meta) );
    lstrcpynW( meta->manifest_path, manifest_path, ARRAY_SIZE(meta->manifest_path) );

    if ((xml = read_manifest_wide( manifest_path )))
    {
        const WCHAR *xml_end = xml + wcslen( xml );
        const WCHAR *props_start, *props_end, *tag, *gt;

        from_manifest = TRUE;
        if (xml_find_element_range_w( xml, xml_end, L"Properties", &props_start, &props_end ))
        {
            xml_extract_element_text_w( props_start, props_end, L"DisplayName", prop_disp, ARRAY_SIZE(prop_disp) );
            xml_extract_element_text_w( props_start, props_end, L"PublisherDisplayName", prop_pub, ARRAY_SIZE(prop_pub) );
            xml_extract_element_text_w( props_start, props_end, L"Description", prop_desc, ARRAY_SIZE(prop_desc) );
        }
        if ((tag = xml_find_tag_w( xml, xml_end, L"Identity", FALSE, &gt )))
        {
            xml_tag_get_attr_w( tag, gt, L"Name", meta->id_name, ARRAY_SIZE(meta->id_name) );
            xml_tag_get_attr_w( tag, gt, L"Publisher", meta->id_publisher, ARRAY_SIZE(meta->id_publisher) );
            xml_tag_get_attr_w( tag, gt, L"Version", meta->id_version, ARRAY_SIZE(meta->id_version) );
        }
        if ((tag = xml_find_tag_w( xml, xml_end, L"VisualElements", TRUE, &gt )))
        {
            xml_tag_get_attr_w( tag, gt, L"DisplayName", vis_disp, ARRAY_SIZE(vis_disp) );
        }
        free( xml );
    }

    if (!resolve_manifest_string( prop_disp, meta->display_name, ARRAY_SIZE(meta->display_name) ) &&
        !resolve_manifest_string( vis_disp, meta->display_name, ARRAY_SIZE(meta->display_name) ))
    {
        BOOL got_disp = FALSE;
        UINT32 len = ARRAY_SIZE(buf);

        if (package_get_reg_str( L"DisplayName", buf, ARRAY_SIZE(buf) ))
            got_disp = resolve_manifest_string( buf, meta->display_name, ARRAY_SIZE(meta->display_name) );
        if (!got_disp && package_get_reg_str( L"ApplicationShortName", buf, ARRAY_SIZE(buf) ))
            got_disp = resolve_manifest_string( buf, meta->display_name, ARRAY_SIZE(meta->display_name) );
        if (!got_disp && meta->id_name[0])
        {
            lstrcpynW( meta->display_name, meta->id_name, ARRAY_SIZE(meta->display_name) );
            got_disp = TRUE;
        }
        if (!got_disp &&
            ((GetCurrentPackageFamilyName( &len, buf ) == ERROR_SUCCESS && buf[0]) ||
             (len = ARRAY_SIZE(buf), GetCurrentPackageFullName( &len, buf ) == ERROR_SUCCESS && buf[0]) ||
             package_get_reg_str( L"PackageFamilyName", buf, ARRAY_SIZE(buf) ) ||
             package_get_reg_str( L"PackageFullName", buf, ARRAY_SIZE(buf) )))
        {
            WCHAR *us = wcschr( buf, '_' );
            if (us) *us = 0;
            lstrcpynW( meta->display_name, buf, ARRAY_SIZE(meta->display_name) );
            got_disp = TRUE;
        }
        if (!got_disp && GetModuleFileNameW( NULL, buf, ARRAY_SIZE(buf) ))
        {
            WCHAR *slash = wcsrchr( buf, '\\' ), *base = slash ? slash + 1 : buf, *dot = wcsrchr( base, '.' );
            if (dot) *dot = 0;
            lstrcpynW( meta->display_name, base, ARRAY_SIZE(meta->display_name) );
        }
    }

    if (!resolve_manifest_string( prop_pub, meta->publisher_display_name, ARRAY_SIZE(meta->publisher_display_name) ))
    {
        BOOL got_pub = FALSE;

        if (package_get_reg_str( L"PublisherDisplayName", buf, ARRAY_SIZE(buf) ))
            got_pub = resolve_manifest_string( buf, meta->publisher_display_name, ARRAY_SIZE(meta->publisher_display_name) );
        if (!got_pub)
            got_pub = extract_cn_from_publisher( meta->id_publisher, meta->publisher_display_name, ARRAY_SIZE(meta->publisher_display_name) );
        if (!got_pub && package_get_reg_str( L"PackagePublisher", buf, ARRAY_SIZE(buf) ))
            extract_cn_from_publisher( buf, meta->publisher_display_name, ARRAY_SIZE(meta->publisher_display_name) );
    }

    resolve_manifest_string( prop_desc, meta->description, ARRAY_SIZE(meta->description) );
    meta->loaded = from_manifest;
    TRACE( "manifest %s -> DisplayName=%s PublisherDisplayName=%s\n",
           debugstr_w( manifest_path ), debugstr_w( meta->display_name ),
           debugstr_w( meta->publisher_display_name ) );
    return from_manifest;
}

static void get_package_manifest_meta( struct package_manifest_meta *out )
{
    WCHAR dir[MAX_PATH], manifest_path[MAX_PATH + 32];
    SIZE_T len;

    package_root_path( dir, ARRAY_SIZE(dir) );
    len = wcslen( dir );
    if (len && dir[len - 1] == '\\')
        swprintf( manifest_path, ARRAY_SIZE(manifest_path), L"%lsAppxManifest.xml", dir );
    else if (len)
        swprintf( manifest_path, ARRAY_SIZE(manifest_path), L"%ls\\AppxManifest.xml", dir );
    else
        manifest_path[0] = 0;

    AcquireSRWLockShared( &package_meta_lock );
    if (package_meta_cache.loaded && !wcsicmp( package_meta_cache.manifest_path, manifest_path ))
    {
        *out = package_meta_cache;
        ReleaseSRWLockShared( &package_meta_lock );
        return;
    }
    ReleaseSRWLockShared( &package_meta_lock );

    if (load_package_manifest_metadata( manifest_path, out ))
    {
        AcquireSRWLockExclusive( &package_meta_lock );
        package_meta_cache = *out;
        ReleaseSRWLockExclusive( &package_meta_lock );
    }
}

static HRESULT WINAPI package2_get_DisplayName( IPackage2 *iface, HSTRING *value )
{
    struct package_manifest_meta meta;

    if (!value) return E_POINTER;
    get_package_manifest_meta( &meta );
    return WindowsCreateString( meta.display_name, wcslen( meta.display_name ), value );
}
static HRESULT WINAPI package2_get_PublisherDisplayName( IPackage2 *iface, HSTRING *value )
{
    struct package_manifest_meta meta;

    if (!value) return E_POINTER;
    get_package_manifest_meta( &meta );
    return WindowsCreateString( meta.publisher_display_name, wcslen( meta.publisher_display_name ), value );
}
static HRESULT WINAPI package2_get_Description( IPackage2 *iface, HSTRING *value )
{
    struct package_manifest_meta meta;

    if (!value) return E_POINTER;
    get_package_manifest_meta( &meta );
    return WindowsCreateString( meta.description, wcslen( meta.description ), value );
}
static HRESULT WINAPI package2_get_Logo( IPackage2 *iface, IUriRuntimeClass **value )
{
    if (!value) return E_POINTER;
    *value = NULL;
    return S_OK;
}
static HRESULT WINAPI package2_get_IsResourcePackage( IPackage2 *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}
static HRESULT WINAPI package2_get_IsBundle( IPackage2 *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}
static HRESULT WINAPI package2_get_IsDevelopmentMode( IPackage2 *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static const struct IPackage2Vtbl package2_vtbl =
{
    package2_QueryInterface,
    package2_AddRef,
    package2_Release,
    package2_GetIids,
    package2_GetRuntimeClassName,
    package2_GetTrustLevel,
    package2_get_DisplayName,
    package2_get_PublisherDisplayName,
    package2_get_Description,
    package2_get_Logo,
    package2_get_IsResourcePackage,
    package2_get_IsBundle,
    package2_get_IsDevelopmentMode,
};

static inline struct package *impl_from_IPackage8( void *iface )
{
    return CONTAINING_RECORD( iface, struct package, IPackage8_vtbl );
}
static HRESULT WINAPI package8_QueryInterface( void *iface, REFIID iid, void **out )
{
    return package_QueryInterface( &impl_from_IPackage8( iface )->IPackage_iface, iid, out );
}
static ULONG WINAPI package8_AddRef( void *iface )
{
    return package_AddRef( &impl_from_IPackage8( iface )->IPackage_iface );
}
static ULONG WINAPI package8_Release( void *iface )
{
    return package_Release( &impl_from_IPackage8( iface )->IPackage_iface );
}
static HRESULT WINAPI package8_GetIids( void *iface, ULONG *count, IID **iids )
{
    return package_GetIids( &impl_from_IPackage8( iface )->IPackage_iface, count, iids );
}
static HRESULT WINAPI package8_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.ApplicationModel.Package", 32, name );
}
static HRESULT WINAPI package8_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI package8_get_Path( void *iface, HSTRING *value )
{
    WCHAR path[MAX_PATH];
    if (!value) return E_POINTER;
    package_root_path( path, ARRAY_SIZE( path ) );
    return WindowsCreateString( path, wcslen( path ), value );
}
static HRESULT WINAPI package8_get_Location( void *iface, IStorageFolder **value )
{
    return package_get_InstalledLocation( &impl_from_IPackage8( iface )->IPackage_iface, value );
}
static HRESULT WINAPI package8_get_SourceUriSchemeName( void *iface, HSTRING *value )
{
    if (!value) return E_POINTER;
    return WindowsCreateString( L"", 0, value );
}
static const void *package8_vtbl[] =
{
    package8_QueryInterface, package8_AddRef, package8_Release,
    package8_GetIids, package8_GetRuntimeClassName, package8_GetTrustLevel,
    package8_get_Location,              /* 6:  get_EffectiveExternalLocation */
    package8_get_Location,              /* 7:  get_MachineExternalLocation */
    package8_get_Location,              /* 8:  get_UserExternalLocation */
    package8_get_Path,                  /* 9:  get_InstalledPath */
    package8_get_Path,                  /* 10: get_EffectivePath */
    package8_get_Path,                  /* 11: get_MutablePath */
    package8_get_Path,                  /* 12: get_EffectiveExternalPath */
    package8_get_Path,                  /* 13: get_MachineExternalPath */
    package8_get_Path,                  /* 14: get_UserExternalPath */
    package8_get_SourceUriSchemeName,   /* 15: get_SourceUriSchemeName */
};

DEFINE_IINSPECTABLE( package_statics, IPackageStatics, struct package_statics, IActivationFactory_iface )

/* The running process is the package Wine reports, both IPackageStatics.Current
 * and AppInfo.Package hand out an instance of it. */
HRESULT create_package_instance( IPackage **out )
{
    struct package *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;

    impl->IPackage_iface.lpVtbl = &package_vtbl;
    impl->IPackage2_iface.lpVtbl = &package2_vtbl;
    impl->IPackage8_vtbl = package8_vtbl;
    winrt_obj_init_flat( &impl->core, &package_type, &impl->IPackage_iface );
    *out = &impl->IPackage_iface;
    return S_OK;
}

static HRESULT WINAPI package_statics_get_Current( IPackageStatics *iface, IPackage **value )
{
    TRACE( "iface %p, value %p\n", iface, value );

    if (!value) return E_INVALIDARG;
    *value = NULL;
    return create_package_instance( value );
}

static const struct IPackageStaticsVtbl package_statics_vtbl =
{
    package_statics_QueryInterface,
    package_statics_AddRef,
    package_statics_Release,
    /* IInspectable methods */
    package_statics_GetIids,
    package_statics_GetRuntimeClassName,
    package_statics_GetTrustLevel,
    /* IPackageStatics methods */
    package_statics_get_Current,
};


/* Windows aggregates the class default interface (IPackage) on the factory object;
 * the factory is not an instance: method calls fail. */
DEFINE_IINSPECTABLE_( factory_def, IPackage, struct package_statics, impl_from_IPackage_factory_def,
                      IPackage_iface, &impl->IActivationFactory_iface )

static HRESULT WINAPI factory_def_get_Id( IPackage *iface, IPackageId **value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_InstalledLocation( IPackage *iface, IStorageFolder **value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_IsFramework( IPackage *iface, boolean *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_Dependencies( IPackage *iface, __FIVectorView_1_Windows__CApplicationModel__CPackage **value ) { return E_FAIL; }

static const struct IPackageVtbl factory_def_vtbl =
{
    factory_def_QueryInterface,
    factory_def_AddRef,
    factory_def_Release,
    factory_def_GetIids,
    factory_def_GetRuntimeClassName,
    factory_def_GetTrustLevel,
    factory_def_get_Id,
    factory_def_get_InstalledLocation,
    factory_def_get_IsFramework,
    factory_def_get_Dependencies,
};

static struct package_statics package_statics =
{
    {&factory_vtbl},
    {&package_statics_vtbl},
    {&factory_def_vtbl},
};

void package_object_init( void )
{
    winrt_obj_init_flat_refs( &package_statics.core, &package_statics_type,
                              &package_statics.IActivationFactory_iface, 1 );
}

IActivationFactory *package_factory = &package_statics.IActivationFactory_iface;
