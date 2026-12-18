/* WinRT Windows.Management.Deployment.PackageManager Query & Enumeration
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

#include "appx_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(appx);

struct appmodel_reg_source
{
    HKEY root;
    const WCHAR *subkey;
    BOOL state_repo;
};

static const struct appmodel_reg_source extra_appmodel_sources[] =
{
    { HKEY_CURRENT_USER, L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages", FALSE },
    { HKEY_CURRENT_USER, L"Software\\Classes\\AppModel\\Repository\\Packages", FALSE },
    { HKEY_LOCAL_MACHINE, L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages", FALSE },
    { HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages", FALSE },
    { HKEY_LOCAL_MACHINE, L"Software\\Classes\\AppModel\\Repository\\Packages", FALSE },
    { HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\StateRepository\\Package", TRUE },
    { HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\StateRepository\\Package", TRUE },
};

BOOL query_reg_sz( HKEY hkey, const WCHAR *name, WCHAR *out, DWORD cch )
{
    DWORD type = 0, size = cch * sizeof(WCHAR);

    if (!out || !cch) return FALSE;
    out[0] = 0;
    if (RegQueryValueExW( hkey, name, NULL, &type, (BYTE *)out, &size ) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ))
    {
        out[cch - 1] = 0;
        return out[0] != 0;
    }
    out[0] = 0;
    return FALSE;
}

static BOOL query_reg_dword( HKEY hkey, const WCHAR *name, DWORD *out )
{
    DWORD type = 0, size = sizeof(*out);

    if (RegQueryValueExW( hkey, name, NULL, &type, (BYTE *)out, &size ) == ERROR_SUCCESS && type == REG_DWORD)
        return TRUE;
    return FALSE;
}

static BOOL package_matches_filters( const WCHAR *full_name, const WCHAR *family_name,
                                     const WCHAR *family, const WCHAR *name, const WCHAR *publisher )
{
    WCHAR part[256];

    if (family && wcsicmp( family_name, family )) return FALSE;
    if (name)
    {
        split_full_name( full_name, part, ARRAY_SIZE(part), NULL, NULL, NULL, 0 );
        if (wcsicmp( part, name )) return FALSE;
    }
    if (publisher)
    {
        WCHAR pub_id[32] = {0};
        split_full_name( full_name, NULL, 0, NULL, NULL, part, ARRAY_SIZE(part) );
        if (wcsicmp( part, publisher ))
        {
            if (!appx_derive_publisher_id( publisher, pub_id, ARRAY_SIZE(pub_id) ) ||
                wcsicmp( part, pub_id ))
                return FALSE;
        }
    }
    return TRUE;
}

static void reg_upsert_package( struct registration *reg, const WCHAR *full_name,
                                const WCHAR *path, BOOL framework )
{
    struct package_record *rec;
    UINT32 len;
    ULONG i;

    if (!full_name || !full_name[0]) return;
    for (i = 0; i < reg->count; i++)
    {
        if (!wcsicmp( reg->records[i].full_name, full_name ))
        {
            if (!reg->records[i].path[0] && path && path[0])
                lstrcpynW( reg->records[i].path, path, ARRAY_SIZE(reg->records[i].path) );
            return;
        }
    }
    if (reg->count >= MAX_RECORDS) return;

    rec = &reg->records[reg->count];
    memset( rec, 0, sizeof(*rec) );
    lstrcpynW( rec->full_name, full_name, ARRAY_SIZE(rec->full_name) );
    rec->framework = framework;
    len = ARRAY_SIZE(rec->family_name);
    PackageFamilyNameFromFullName( full_name, &len, rec->family_name );
    if (path && path[0])
        lstrcpynW( rec->path, path, ARRAY_SIZE(rec->path) );
    else
    {
        len = ARRAY_SIZE(rec->path);
        GetPackagePathByFullName( full_name, &len, rec->path );
    }
    reg->count++;
}

void collect_extra_appmodel_packages( struct registration *reg, const WCHAR *family,
                                      const WCHAR *name, const WCHAR *publisher )
{
    SIZE_T s;

    for (s = 0; s < ARRAY_SIZE(extra_appmodel_sources); s++)
    {
        HKEY hkey;
        DWORD idx = 0;

        if (RegOpenKeyExW( extra_appmodel_sources[s].root, extra_appmodel_sources[s].subkey, 0, KEY_READ, &hkey ))
            continue;

        for (;; idx++)
        {
            WCHAR sub_name[512], full_name[PACKAGE_FULL_NAME_MAX_LENGTH + 1], family_name[256], path[512];
            DWORD sub_len = ARRAY_SIZE(sub_name), fw = 0;
            BOOL framework = FALSE;
            UINT32 fam_len;
            HKEY sub = NULL;

            if (RegEnumKeyExW( hkey, idx, sub_name, &sub_len, NULL, NULL, NULL, NULL ))
                break;

            full_name[0] = 0;
            path[0] = 0;
            if (!RegOpenKeyExW( hkey, sub_name, 0, KEY_READ, &sub ))
            {
                if (!query_reg_sz( sub, L"PackageFullName", full_name, ARRAY_SIZE(full_name) ) &&
                    wcschr( sub_name, L'_' ))
                    lstrcpynW( full_name, sub_name, ARRAY_SIZE(full_name) );

                if (!query_reg_sz( sub, L"PackageRootFolder", path, ARRAY_SIZE(path) ) &&
                    !query_reg_sz( sub, L"PackagePath", path, ARRAY_SIZE(path) ) &&
                    !query_reg_sz( sub, L"PackageRootPath", path, ARRAY_SIZE(path) ) &&
                    !query_reg_sz( sub, L"InstalledLocation", path, ARRAY_SIZE(path) ))
                    query_reg_sz( sub, L"Path", path, ARRAY_SIZE(path) );

                if (query_reg_dword( sub, L"Framework", &fw ) || query_reg_dword( sub, L"IsFramework", &fw ))
                    framework = !!fw;

                RegCloseKey( sub );
            }
            else if (!extra_appmodel_sources[s].state_repo && wcschr( sub_name, L'_' ))
            {
                lstrcpynW( full_name, sub_name, ARRAY_SIZE(full_name) );
            }

            if (!full_name[0]) continue;

            family_name[0] = 0;
            fam_len = ARRAY_SIZE(family_name);
            PackageFamilyNameFromFullName( full_name, &fam_len, family_name );
            if (!package_matches_filters( full_name, family_name, family, name, publisher ))
                continue;

            reg_upsert_package( reg, full_name, path, framework );
        }

        RegCloseKey( hkey );
    }
}

/*
 * The registered package, read from the deployment registration (kernelbase's
 * plane: Packages\<FullName> under the AppModel key, HKCU over HKLM, plus the
 * env-pinned running package and framework the identity APIs answer from). A
 * FindPackages call hands back these records as IPackage rows: the identity
 * fields parse out of the full name (Name_Version_Arch_Publisher grammar),
 * the path is the registration's, and the framework flag its Framework value.
 */

/* Hand the registration (filtered) back as the collection the caller asked
 * for. The SID is the single user a prefix has, so the ByUserSecurityId
 * methods answer the same set the plain ones do; types selects frameworks,
 * apps, or both (0 answers both). */
/* The Windows App SDK bootstrap (MddBootstrapInitialize) enumerates the
 * DDLM family to find a lifetime-manager app; without one it retries the
 * whole initialization every 3 seconds forever (cycle-71/72).  Under wine
 * the lifetime manager's purpose — holding the framework package against
 * OS servicing — is vacuous, so we materialize a manifest-only DDLM
 * package derived from the installed WindowsAppRuntime framework: same
 * version, publisher and architecture, description in the exact shape the
 * bootstrap's FindDDLMViaEnumeration matches
 * ("Microsoft Windows App Runtime DDLM <major>.<minor> <version>"). */
static void ensure_virtual_ddlm_package( struct registration *reg )
{
    static const WCHAR ddlm_prefix[] = L"microsoft.winappruntime.ddlm.";
    static const WCHAR fw_family_prefix[] = L"Microsoft.WindowsAppRuntime.";
    ULONG i;
    WCHAR fw_full[PACKAGE_FULL_NAME_MAX_LENGTH + 1] = { 0 };
    WCHAR fw_path[512] = { 0 };
    const WCHAR *dash;
    WCHAR minor[8] = { 0 };
    const WCHAR *ver_start, *ver_end;
    SIZE_T ver_len;
    WCHAR version[64] = { 0 };
    WCHAR publisher[128] = { 0 };
    WCHAR arch[16] = L"x64";
    WCHAR name[128], full_name[PACKAGE_FULL_NAME_MAX_LENGTH + 1];
    WCHAR dir[512], manifest_path[600];
    WCHAR desc[192];
    HKEY root, sub;
    DWORD disp;
    HANDLE handle;
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, FALSE };
    static const WCHAR manifest[] =
        L"<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        L"<Package xmlns=\"http://schemas.microsoft.com/appx/manifest/foundation/windows10\"\n"
        L"         xmlns:uap=\"http://schemas.microsoft.com/appx/manifest/uap/windows10\">\n"
        L"  <Identity Name=\"%s\" Version=\"%s\" Publisher=\"%s\" />\n"
        L"  <Properties>\n"
        L"    <DisplayName>Windows App Runtime DDLM</DisplayName>\n"
        L"    <PublisherDescription>%s</PublisherDescription>\n"
        L"    <Description>Microsoft Windows App Runtime DDLM %s %s</Description>\n"
        L"  </Properties>\n"
        L"  <Resources>\n"
        L"    <Resource Language=\"en-us\" />\n"
        L"  </Resources>\n"
        L"  <Applications>\n"
        L"    <Application Id=\"DDLM\">\n"
        L"      <uap:VisualElements DisplayName=\"DDLM\" Square150x150Logo=\"placeholder.png\"\n"
        L"                           Square44x44Logo=\"placeholder.png\" Description=\"DDLM\"\n"
        L"                           BackgroundColor=\"transparent\" />\n"
        L"    </Application>\n"
        L"  </Applications>\n"
        L"</Package>\n";

    /* Already registered? */
    for (i = 0; i < reg->count; i++)
        if (!wcsnicmp( reg->records[i].full_name, ddlm_prefix, ARRAY_SIZE( ddlm_prefix ) - 1 ))
            return;

    /* Find the installed WindowsAppRuntime framework to derive from. */
    for (i = 0; i < reg->count; i++)
    {
        if (!wcsnicmp( reg->records[i].family_name, fw_family_prefix, ARRAY_SIZE( fw_family_prefix ) - 1 ))
        {
            lstrcpynW( fw_full, reg->records[i].full_name, ARRAY_SIZE( fw_full ) );
            lstrcpynW( fw_path, reg->records[i].path, ARRAY_SIZE( fw_path ) );
            break;
        }
    }
    if (!fw_full[0]) return;

    /* <major>.<minor> from the framework's version field. */
    ver_start = wcsrchr( fw_full, L'_' );
    if (!ver_start) return;
    ver_start++;                              /* version "2.7.2.0_x64__pub" */
    ver_end = wcschr( ver_start, L'_' );
    if (!ver_end) return;
    ver_len = ver_end - ver_start;
    if (ver_len >= ARRAY_SIZE( version )) return;
    memcpy( version, ver_start, ver_len * sizeof(WCHAR) );
    version[ver_len] = 0;

    /* minor = the second version component ("7" of "2.7"). */
    {
        const WCHAR *p = version, *dot2 = NULL;
        int dots = 0;
        for (; *p; p++)
        {
            if (*p == L'.')
            {
                if (++dots == 2) { dot2 = p + 1; break; }
            }
        }
        if (!dot2) return;
        for (i = 0; dot2[i] && dot2[i] != L'.'; i++)
            if (i < ARRAY_SIZE( minor ) - 1) minor[i] = dot2[i];
        minor[i] = 0;
    }

    /* Publisher = the framework full name's suffix after the last '_'. */
    dash = wcsrchr( fw_full, L'_' );
    dash = wcsrchr( fw_full - 1, L'_' );  /* second-to-last separator */
    {
        const WCHAR *p = fw_full + lstrlenW( fw_full ) - 1;
        int underscores = 0;
        while (p > fw_full)
        {
            if (*p == L'_')
            {
                if (++underscores == 2) { dash = p + 1; break; }
            }
            p--;
        }
        if (!dash) return;
        lstrcpynW( publisher, dash, ARRAY_SIZE( publisher ) );
    }

    lstrcpyW( name, ddlm_prefix );
    lstrcatW( name, minor );
    lstrcatW( name, L"." );
    lstrcatW( name, arch );

    lstrcpyW( full_name, name );
    lstrcatW( full_name, L"_" );
    lstrcatW( full_name, version );
    lstrcatW( full_name, L"_" );
    lstrcatW( full_name, publisher );

    swprintf( desc, ARRAY_SIZE( desc ), L"Microsoft Windows App Runtime DDLM %s %s", version, version );

    /* Materialize the manifest-only package dir next to the framework. */
    {
        const WCHAR *slash = wcsrchr( fw_path, L'\\' );
        if (!slash) return;
        lstrcpynW( dir, fw_path, (int)(slash - fw_path + 1) + 1 );
        dir[slash - fw_path + 1] = 0;
        lstrcatW( dir, full_name );
    }

    handle = CreateFileW( dir, GENERIC_READ | GENERIC_WRITE, 0, &sa,
                          CREATE_NEW, FILE_FLAG_BACKUP_SEMANTICS | FILE_ATTRIBUTE_DIRECTORY, NULL );
    if (handle == INVALID_HANDLE_VALUE && GetLastError() != ERROR_ALREADY_EXISTS) return;
    if (handle != INVALID_HANDLE_VALUE) CloseHandle( handle );

    swprintf( manifest_path, ARRAY_SIZE( manifest_path ), L"%s\\AppxManifest.xml", dir );
    handle = CreateFileW( manifest_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
    if (handle == INVALID_HANDLE_VALUE) return;
    {
        char utf8[2048];
        DWORD written;
        int n = WideCharToMultiByte( CP_UTF8, 0, manifest, -1, utf8, sizeof(utf8), NULL, NULL );
        WriteFile( handle, utf8, n - 1, &written, NULL );
        CloseHandle( handle );
    }

    /* Register in the AppModel repository (the enumeration source). */
    root = HKEY_CURRENT_USER;
    if (!RegCreateKeyExW( root,
                          L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages",
                          0, NULL, 0, KEY_WRITE, NULL, &sub, &disp ))
    {
        HKEY pkg;
        if (!RegCreateKeyExW( sub, full_name, 0, NULL, 0, KEY_WRITE, NULL, &pkg, &disp ))
        {
            DWORD zero = 0;
            RegSetKeyValueW( pkg, NULL, L"PackageFullName", REG_SZ, full_name, (lstrlenW( full_name ) + 1) * sizeof(WCHAR) );
            RegSetKeyValueW( pkg, NULL, L"PackageRootFolder", REG_SZ, dir, (lstrlenW( dir ) + 1) * sizeof(WCHAR) );
            RegSetKeyValueW( pkg, NULL, L"Framework", REG_DWORD, &zero, sizeof(zero) );
            RegCloseKey( pkg );

            /* The AppSDK bootstrap CoCreates the shell activation manager
             * (CLSCTX_INPROC_SERVER) to activate the DDLM app; the coclass
             * has no builtin registration on its own — point it at our
             * windows.applicationmodel host (appxactivation.c). */
            if (!RegCreateKeyExW( HKEY_LOCAL_MACHINE,
                                  L"Software\\Classes\\CLSID\\{45ba127d-10a8-46ea-8ab7-56ea9078943c}\\InprocServer32",
                                  0, NULL, 0, KEY_WRITE, NULL, &pkg, &disp ))
            {
                WCHAR dll_path[MAX_PATH];
                DWORD len = GetModuleFileNameW( GetModuleHandleW( L"windows.applicationmodel.dll" ),
                                                dll_path, MAX_PATH );
                if (len && len < MAX_PATH)
                    RegSetKeyValueW( pkg, NULL, NULL, REG_SZ, dll_path, (len + 1) * sizeof(WCHAR) );
                RegCloseKey( pkg );
            }
        }
        RegCloseKey( sub );
    }

    reg_upsert_package( reg, full_name, dir, FALSE );
    TRACE( "virtual DDLM package %s generated\n", debugstr_w( full_name ) );
}

static HRESULT find_packages( const WCHAR *family, const WCHAR *name, const WCHAR *publisher,
                              PackageTypes types, IIterable_Package **packages )
{
    struct registration *reg;
    struct package **items = NULL;
    IIterable_Package *iterable = NULL;
    HRESULT hr;
    ULONG i, n = 0;

    if (!packages) return E_INVALIDARG;
    if (!(reg = calloc( 1, sizeof(*reg) ))) return E_OUTOFMEMORY;
    {
        /* Materialize the virtual DDLM package once a WindowsAppRuntime
         * framework is installed — before the filtered read, so the
         * generated registry entry shows up in this enumeration. */
        struct registration *fw_reg = calloc( 1, sizeof(*fw_reg) );
        if (fw_reg)
        {
            registration_read( fw_reg, NULL, NULL, NULL );
            collect_extra_appmodel_packages( fw_reg, NULL, NULL, NULL );
            ensure_virtual_ddlm_package( fw_reg );
            free( fw_reg );
        }
    }
    registration_read( reg, family, name, publisher );
    collect_extra_appmodel_packages( reg, family, name, publisher );

    if (!(items = calloc( max( reg->count, 1 ), sizeof(*items) )))
    {
        free( reg );
        return E_OUTOFMEMORY;
    }
    for (i = 0; i < reg->count; i++)
    {
        BOOL keep = !types || (types == PackageTypes_All)
                    || (reg->records[i].framework ? (types & PackageTypes_Framework)
                                                 : (types & PackageTypes_Main));
        if (!keep) continue;
        if (FAILED( (hr = package_create( &reg->records[i], &items[n] ) ) )) goto done;
        n++;
    }
    if (FAILED( (hr = package_collection_create( items, n, &iterable ) ) )) goto done;
    *packages = iterable;
    TRACE( "returning %lu packages (reg->count=%lu, types=%u), iterable %p.\n", n, reg->count, types, iterable );
    hr = S_OK;
done:
    for (i = 0; i < n; i++) IPackage_Release( &items[i]->IPackage_iface );
    free( items );
    free( reg );
    return hr;
}

/* One registered package by full name: the registration's path is the proof
 * the name is deployed; an unregistered name is E_NOT_FOUND, what Windows
 * hands the caller of FindPackageByPackageFullName. */
HRESULT find_package_by_full_name( const WCHAR *full_name, IPackage **package )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    struct package_record rec;
    struct package *impl;
    WCHAR subkey[640];
    UINT32 len;
    DWORD r;
    BOOL found = FALSE;
    HRESULT hr;

    if (!full_name || !full_name[0]) return E_INVALIDARG;
    memset( &rec, 0, sizeof(rec) );
    len = ARRAY_SIZE(rec.path);
    if (!GetPackagePathByFullName( full_name, &len, rec.path ))
        found = TRUE;

    lstrcpynW( rec.full_name, full_name, ARRAY_SIZE(rec.full_name) );
    len = ARRAY_SIZE(rec.family_name);
    PackageFamilyNameFromFullName( full_name, &len, rec.family_name );

    swprintf( subkey, ARRAY_SIZE(subkey), L"%ls\\%ls", APPMODEL_PACKAGES_KEY, full_name );
    for (r = 0; r < ARRAY_SIZE(roots); r++)
    {
        HKEY hkey;
        DWORD fw = 0;
        if (!RegOpenKeyExW( roots[r], subkey, 0, KEY_READ, &hkey ))
        {
            if (query_reg_dword( hkey, L"Framework", &fw ))
                rec.framework = !!fw;
            if (!rec.path[0])
                query_reg_sz( hkey, L"PackagePath", rec.path, ARRAY_SIZE(rec.path) );
            found = TRUE;
            RegCloseKey( hkey );
            break;
        }
    }

    if (!found || !rec.path[0])
    {
        SIZE_T s;
        for (s = 0; s < ARRAY_SIZE(extra_appmodel_sources); s++)
        {
            HKEY hkey;
            DWORD fw = 0;
            swprintf( subkey, ARRAY_SIZE(subkey), L"%ls\\%ls", extra_appmodel_sources[s].subkey, full_name );
            if (!RegOpenKeyExW( extra_appmodel_sources[s].root, subkey, 0, KEY_READ, &hkey ))
            {
                found = TRUE;
                if (!rec.path[0] &&
                    !query_reg_sz( hkey, L"PackageRootFolder", rec.path, ARRAY_SIZE(rec.path) ) &&
                    !query_reg_sz( hkey, L"PackagePath", rec.path, ARRAY_SIZE(rec.path) ) &&
                    !query_reg_sz( hkey, L"PackageRootPath", rec.path, ARRAY_SIZE(rec.path) ))
                    query_reg_sz( hkey, L"InstalledLocation", rec.path, ARRAY_SIZE(rec.path) );
                if (query_reg_dword( hkey, L"Framework", &fw ) || query_reg_dword( hkey, L"IsFramework", &fw ))
                    rec.framework = !!fw;
                RegCloseKey( hkey );
                if (rec.path[0]) break;
            }
        }
    }

    if (!found) return E_NOT_FOUND;
    if (FAILED( (hr = package_create( &rec, &impl ) ) )) return hr;
    *package = &impl->IPackage_iface;
    return S_OK;
}

/*
 * FindUsers: the prefix registers packages per user under the AppModel key;
 * every registered package's UserSecurityId value names a user that has it.
 * Enumerate that hive, dedupe by family filter, answer with
 * PackageUserInformation faces (security id + Installed) behind an
 * IIterable<PackageUserInformation> with a single-pass iterator.
 */

struct pui_entry
{
    struct package_user_info *info;
    WCHAR sid[128];
};

struct pui_list
{
    IIterable_PackageUserInformation IIterable_PackageUserInformation_iface;
    LONG ref;
    struct pui_entry entries[8];
    UINT32 count;
};

struct package_user_info
{
    IPackageUserInformation IPackageUserInformation_iface;
    struct pui_list *list;
    UINT32 index;
    LONG ref;
};

struct pui_iterator
{
    IIterator_PackageUserInformation IIterator_PackageUserInformation_iface;
    struct pui_list *list;
    LONG pos;
    LONG ref;
};

static inline struct package_user_info *pui_from_iface( IPackageUserInformation *iface )
{
    return CONTAINING_RECORD( iface, struct package_user_info, IPackageUserInformation_iface );
}

static void pui_list_release( struct pui_list *list );

static HRESULT WINAPI package_user_info_QueryInterface( IPackageUserInformation *iface, REFIID iid, void **out )
{
    struct package_user_info *This = pui_from_iface( iface );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable )
            || IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IPackageUserInformation ))
        *out = &This->IPackageUserInformation_iface;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    IInspectable_AddRef( *out );
    return S_OK;
}

static ULONG WINAPI package_user_info_AddRef( IPackageUserInformation *iface )
{
    struct package_user_info *This = pui_from_iface( iface );
    return InterlockedIncrement( &This->ref );
}

static ULONG WINAPI package_user_info_Release( IPackageUserInformation *iface )
{
    struct package_user_info *This = pui_from_iface( iface );
    ULONG ref = InterlockedDecrement( &This->ref );

    if (!ref)
    {
        pui_list_release( This->list );
        free( This );
    }
    return ref;
}

static HRESULT WINAPI package_user_info_GetIids( IPackageUserInformation *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_user_info_GetRuntimeClassName( IPackageUserInformation *iface, HSTRING *name )
{
    static const WCHAR class_w[] = L"Windows.Management.Deployment.PackageUserInformation";
    return WindowsCreateString( class_w, ARRAY_SIZE(class_w) - 1, name );
}

static HRESULT WINAPI package_user_info_GetTrustLevel( IPackageUserInformation *iface, TrustLevel *trust )
{
    *trust = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_user_info_get_UserSecurityId( IPackageUserInformation *iface, HSTRING *value )
{
    struct package_user_info *This = pui_from_iface( iface );
    const WCHAR *sid = This->list->entries[This->index].sid[0] ? This->list->entries[This->index].sid : L"S-1-5-21-0";
    return WindowsCreateString( sid, lstrlenW( sid ), value );
}

static HRESULT WINAPI package_user_info_get_InstallState( IPackageUserInformation *iface, PackageInstallState *state )
{
    *state = PackageInstallState_Installed;
    return S_OK;
}

static const struct IPackageUserInformationVtbl package_user_info_vtbl =
{
    package_user_info_QueryInterface,
    package_user_info_AddRef,
    package_user_info_Release,
    package_user_info_GetIids,
    package_user_info_GetRuntimeClassName,
    package_user_info_GetTrustLevel,
    package_user_info_get_UserSecurityId,
    package_user_info_get_InstallState,
};

static inline struct pui_iterator *pui_iter_from_iface( IIterator_PackageUserInformation *iface )
{
    return CONTAINING_RECORD( iface, struct pui_iterator, IIterator_PackageUserInformation_iface );
}

static HRESULT WINAPI pui_iterator_QueryInterface( IIterator_PackageUserInformation *iface, REFIID iid, void **out )
{
    struct pui_iterator *This = pui_iter_from_iface( iface );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable )
            || IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IIterator_PackageUserInformation ))
        *out = &This->IIterator_PackageUserInformation_iface;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    IInspectable_AddRef( *out );
    return S_OK;
}

static ULONG WINAPI pui_iterator_AddRef( IIterator_PackageUserInformation *iface )
{
    struct pui_iterator *This = pui_iter_from_iface( iface );
    return InterlockedIncrement( &This->ref );
}

static ULONG WINAPI pui_iterator_Release( IIterator_PackageUserInformation *iface )
{
    struct pui_iterator *This = pui_iter_from_iface( iface );
    ULONG ref = InterlockedDecrement( &This->ref );

    if (!ref)
    {
        pui_list_release( This->list );
        free( This );
    }
    return ref;
}

static HRESULT WINAPI pui_iterator_GetIids( IIterator_PackageUserInformation *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI pui_iterator_GetRuntimeClassName( IIterator_PackageUserInformation *iface, HSTRING *name )
{
    static const WCHAR class_w[] = L"Windows.Foundation.Collections.IIterator";
    return WindowsCreateString( class_w, ARRAY_SIZE(class_w) - 1, name );
}

static HRESULT WINAPI pui_iterator_GetTrustLevel( IIterator_PackageUserInformation *iface, TrustLevel *trust )
{
    *trust = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI pui_iterator_get_Current( IIterator_PackageUserInformation *iface, IPackageUserInformation **item )
{
    struct pui_iterator *This = pui_iter_from_iface( iface );

    if (This->pos < 0 || This->pos >= (LONG)This->list->count) return E_FAIL;
    *item = &This->list->entries[This->pos].info->IPackageUserInformation_iface;
    IPackageUserInformation_AddRef( *item );
    return S_OK;
}

static HRESULT WINAPI pui_iterator_get_HasCurrent( IIterator_PackageUserInformation *iface, boolean *value )
{
    struct pui_iterator *This = pui_iter_from_iface( iface );
    *value = (This->pos >= 0 && This->pos < (LONG)This->list->count);
    return S_OK;
}

static HRESULT WINAPI pui_iterator_MoveNext( IIterator_PackageUserInformation *iface, boolean *value )
{
    struct pui_iterator *This = pui_iter_from_iface( iface );

    This->pos++;
    *value = (This->pos < (LONG)This->list->count);
    return S_OK;
}

static HRESULT WINAPI pui_iterator_GetMany( IIterator_PackageUserInformation *iface, UINT32 count,
        IPackageUserInformation **items, UINT32 *actual )
{
    FIXME( "iface %p, count %u, items %p, actual %p stub!\n", iface, count, items, actual );
    return E_NOTIMPL;
}

static const struct IIterator_PackageUserInformationVtbl pui_iterator_vtbl =
{
    pui_iterator_QueryInterface,
    pui_iterator_AddRef,
    pui_iterator_Release,
    pui_iterator_GetIids,
    pui_iterator_GetRuntimeClassName,
    pui_iterator_GetTrustLevel,
    pui_iterator_get_Current,
    pui_iterator_get_HasCurrent,
    pui_iterator_MoveNext,
    pui_iterator_GetMany,
};

static inline struct pui_list *pui_list_from_iface( IIterable_PackageUserInformation *iface )
{
    return CONTAINING_RECORD( iface, struct pui_list, IIterable_PackageUserInformation_iface );
}

static ULONG WINAPI pui_list_Release( IIterable_PackageUserInformation *iface )
{
    struct pui_list *This = pui_list_from_iface( iface );
    ULONG ref = InterlockedDecrement( &This->ref );

    if (!ref)
    {
        UINT32 i;
        for (i = 0; i < This->count; i++) free( This->entries[i].info );
        free( This );
    }
    return ref;
}

static HRESULT WINAPI pui_list_GetIids( IIterable_PackageUserInformation *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI pui_list_GetRuntimeClassName( IIterable_PackageUserInformation *iface, HSTRING *name )
{
    static const WCHAR class_w[] = L"Windows.Foundation.Collections.IIterable";
    return WindowsCreateString( class_w, ARRAY_SIZE(class_w) - 1, name );
}

static HRESULT WINAPI pui_list_GetTrustLevel( IIterable_PackageUserInformation *iface, TrustLevel *trust )
{
    *trust = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI pui_list_QueryInterface( IIterable_PackageUserInformation *iface, REFIID iid, void **out )
{
    struct pui_list *This = pui_list_from_iface( iface );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable )
            || IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IIterable_PackageUserInformation ))
        *out = &This->IIterable_PackageUserInformation_iface;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    IInspectable_AddRef( *out );
    return S_OK;
}

static ULONG WINAPI pui_list_AddRef( IIterable_PackageUserInformation *iface )
{
    struct pui_list *This = pui_list_from_iface( iface );
    return InterlockedIncrement( &This->ref );
}

static void pui_list_release( struct pui_list *This )
{
    ULONG ref = InterlockedDecrement( &This->ref );
    UINT32 i;

    if (!ref)
    {
        for (i = 0; i < This->count; i++) free( This->entries[i].info );
        free( This );
    }
}

static HRESULT WINAPI pui_list_First( IIterable_PackageUserInformation *iface,
        IIterator_PackageUserInformation **iterator )
{
    struct pui_list *This = pui_list_from_iface( iface );
    struct pui_iterator *iter;

    if (!(iter = calloc( 1, sizeof(*iter) ))) return E_OUTOFMEMORY;
    iter->IIterator_PackageUserInformation_iface.lpVtbl = &pui_iterator_vtbl;
    iter->list = This;
    iter->pos = 0;
    iter->ref = 1;
    InterlockedIncrement( &This->ref );
    *iterator = &iter->IIterator_PackageUserInformation_iface;
    return S_OK;
}

static const struct IIterable_PackageUserInformationVtbl pui_list_vtbl =
{
    pui_list_QueryInterface,
    pui_list_AddRef,
    pui_list_Release,
    pui_list_GetIids,
    pui_list_GetRuntimeClassName,
    pui_list_GetTrustLevel,
    pui_list_First,
};

/* ---- born-completed IAsyncOperation<IVectorView<User>> over the FindUsers
 * face: Windows.System.User over the registration's UserSecurityId ---- */

struct user_list;

struct user_item
{
    IUser IUser_iface;
    struct user_list *list;
    UINT32 index;
    LONG ref;
};

struct user_list
{
    IAsyncOperation_IVectorView_User op;
    IVectorView_User view;
    IAsyncInfo info;
    LONG ref;
    IUnknown *handler;
    WCHAR sid[8][128];
    UINT32 count;
};

static inline struct user_list *user_from_op( IAsyncOperation_IVectorView_User *iface )
{
    return CONTAINING_RECORD( iface, struct user_list, op );
}

static inline struct user_list *user_from_view( IVectorView_User *iface )
{
    return CONTAINING_RECORD( iface, struct user_list, view );
}

static inline struct user_list *user_from_info( IAsyncInfo *iface )
{
    return CONTAINING_RECORD( iface, struct user_list, info );
}

static inline struct user_item *user_from_iface( IUser *iface )
{
    return CONTAINING_RECORD( iface, struct user_item, IUser_iface );
}

static void user_list_release( struct user_list *This );

static HRESULT WINAPI user_item_QueryInterface( IUser *iface, REFIID iid, void **out )
{
    struct user_item *This = user_from_iface( iface );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable )
            || IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IUser ))
        *out = &This->IUser_iface;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    IInspectable_AddRef( *out );
    return S_OK;
}

static ULONG WINAPI user_item_AddRef( IUser *iface )
{
    struct user_item *This = user_from_iface( iface );
    return InterlockedIncrement( &This->ref );
}

static ULONG WINAPI user_item_Release( IUser *iface )
{
    struct user_item *This = user_from_iface( iface );
    ULONG ref = InterlockedDecrement( &This->ref );

    if (!ref)
    {
        user_list_release( This->list );
        free( This );
    }
    return ref;
}

static HRESULT WINAPI user_item_GetIids( IUser *iface, ULONG *count, IID **iids )
{
    *count = 0; *iids = NULL; return S_OK;
}

static HRESULT WINAPI user_item_GetRuntimeClassName( IUser *iface, HSTRING *name )
{
    static const WCHAR class_w[] = L"Windows.System.User";
    return WindowsCreateString( class_w, ARRAY_SIZE(class_w) - 1, name );
}

static HRESULT WINAPI user_item_GetTrustLevel( IUser *iface, TrustLevel *trust )
{
    *trust = BaseTrust; return S_OK;
}

static HRESULT WINAPI user_item_get_DomainAccountName( IUser *iface, HSTRING *value )
{
    struct user_item *This = user_from_iface( iface );
    WCHAR name[192], user[64];
    DWORD chars = ARRAY_SIZE(user);

    GetUserNameW( user, &chars );
    lstrcpyW( name, user );
    lstrcatW( name, L"\\" );
    lstrcatW( name, This->list->sid[This->index] );
    return WindowsCreateString( name, lstrlenW( name ), value );
}

static const struct IUserVtbl user_item_vtbl =
{
    user_item_QueryInterface, user_item_AddRef, user_item_Release,
    user_item_GetIids, user_item_GetRuntimeClassName, user_item_GetTrustLevel,
    user_item_get_DomainAccountName,
};

static HRESULT user_list_query( struct user_list *This, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) || IsEqualGUID( iid, &IID_IAgileObject ))
        *out = &This->op;
    else if (IsEqualGUID( iid, &IID_IAsyncOperation_IVectorView_User ))
        *out = &This->op;
    else if (IsEqualGUID( iid, &IID_IAsyncOperationCompletedHandler_IVectorView_User ))
        *out = &This->op;
    else if (IsEqualGUID( iid, &IID_IVectorView_User ))
        *out = &This->view;
    else if (IsEqualGUID( iid, &IID_IAsyncInfo ))
        *out = &This->info;
    else
    {
        HRESULT hr = winrt_tracker_face_qi( This, iid, out );
        if (hr != E_NOINTERFACE) return hr;
        FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
        *out = NULL;
        return E_NOINTERFACE;
    }
    IInspectable_AddRef( *out );
    return S_OK;
}

#define USER_FWD(name, type, from) \
static HRESULT WINAPI name##_QueryInterface( type *iface, REFIID iid, void **out ) { return user_list_query( from( iface ), iid, out ); } \
static ULONG WINAPI name##_addref( type *iface ) { struct user_list *This = from( iface ); return InterlockedIncrement( &This->ref ); } \
static ULONG WINAPI name##_release( type *iface ) { struct user_list *This = from( iface ); ULONG ref = InterlockedDecrement( &This->ref ); \
    if (!ref) user_list_release( This ); return ref; } \
static HRESULT WINAPI name##_GetIids( type *iface, ULONG *count, IID **iids ) { *count = 0; *iids = NULL; return S_OK; } \
static HRESULT WINAPI name##_GetRuntimeClassName( type *iface, HSTRING *name ) { return WindowsCreateString( L"Windows.Foundation.IAsyncOperation", 34, name ); } \
static HRESULT WINAPI name##_GetTrustLevel( type *iface, TrustLevel *level ) { *level = BaseTrust; return S_OK; }
USER_FWD(user_op, IAsyncOperation_IVectorView_User, user_from_op)
USER_FWD(user_view, IVectorView_User, user_from_view)
USER_FWD(user_info, IAsyncInfo, user_from_info)

static HRESULT WINAPI user_op_put_Completed( IAsyncOperation_IVectorView_User *iface,
        IAsyncOperationCompletedHandler_IVectorView_User *handler )
{
    struct user_list *This = user_from_op( iface );

    if (This->handler) IUnknown_Release( This->handler );
    This->handler = (IUnknown *)handler;
    if (handler)
    {
        IUnknown_AddRef( This->handler );
        IAsyncOperationCompletedHandler_IVectorView_User_Invoke( handler, iface, 1 /* AsyncStatus_Completed */ );
    }
    return S_OK;
}

static HRESULT WINAPI user_op_get_Completed( IAsyncOperation_IVectorView_User *iface,
        IAsyncOperationCompletedHandler_IVectorView_User **handler )
{
    struct user_list *This = user_from_op( iface );

    *handler = (IAsyncOperationCompletedHandler_IVectorView_User *)This->handler;
    if (*handler) IUnknown_AddRef( (IUnknown *)*handler );
    return S_OK;
}

static HRESULT WINAPI user_op_GetResults( IAsyncOperation_IVectorView_User *iface, IVectorView_User **results )
{
    struct user_list *This = user_from_op( iface );

    *results = &This->view;
    IInspectable_AddRef( (IInspectable *)*results );
    return S_OK;
}

static const struct __FIAsyncOperation_1___FIVectorView_1_Windows__CSystem__CUserVtbl user_op_vtbl =
{
    user_op_QueryInterface, user_op_addref, user_op_release,
    user_op_GetIids, user_op_GetRuntimeClassName, user_op_GetTrustLevel,
    user_op_put_Completed, user_op_get_Completed, user_op_GetResults,
};

static HRESULT WINAPI user_view_GetAt( IVectorView_User *iface, UINT32 index, IUser **item )
{
    struct user_list *This = user_from_view( iface );
    struct user_item *item_impl;

    if (index >= This->count) return E_INVALIDARG;
    if (!(item_impl = calloc( 1, sizeof(*item_impl) ))) return E_OUTOFMEMORY;
    item_impl->IUser_iface.lpVtbl = &user_item_vtbl;
    item_impl->list = This;
    item_impl->index = index;
    item_impl->ref = 1;
    InterlockedIncrement( &This->ref );
    *item = &item_impl->IUser_iface;
    return S_OK;
}

static HRESULT WINAPI user_view_get_Size( IVectorView_User *iface, UINT32 *size )
{
    struct user_list *This = user_from_view( iface );
    *size = This->count;
    return S_OK;
}

static HRESULT WINAPI user_view_IndexOf( IVectorView_User *iface, IUser *item, UINT32 *index, boolean *found )
{
    *index = 0;
    *found = FALSE;
    return S_OK;
}

static const struct __FIVectorView_1_Windows__CSystem__CUserVtbl user_view_vtbl =
{
    user_view_QueryInterface, user_view_addref, user_view_release,
    user_view_GetIids, user_view_GetRuntimeClassName, user_view_GetTrustLevel,
    user_view_GetAt, user_view_get_Size, user_view_IndexOf,
};

static HRESULT WINAPI user_info_get_Id( IAsyncInfo *iface, UINT32 *id ) { *id = 1; return S_OK; }
static HRESULT WINAPI user_info_get_Status( IAsyncInfo *iface, enum AsyncStatus *status ) { *status = (enum AsyncStatus)1; /* Completed */ return S_OK; }
static HRESULT WINAPI user_info_get_ErrorCode( IAsyncInfo *iface, HRESULT *code ) { *code = S_OK; return S_OK; }
static HRESULT WINAPI user_info_Cancel( IAsyncInfo *iface ) { return S_OK; }
static HRESULT WINAPI user_info_Close( IAsyncInfo *iface ) { return S_OK; }

static const struct IAsyncInfoVtbl user_info_vtbl =
{
    user_info_QueryInterface, user_info_addref, user_info_release,
    user_info_GetIids, user_info_GetRuntimeClassName, user_info_GetTrustLevel,
    user_info_get_Id, user_info_get_Status, user_info_get_ErrorCode,
    user_info_Cancel, user_info_Close,
};

static void user_list_release( struct user_list *This )
{
    if (This->handler) IUnknown_Release( This->handler );
    free( This );
}

/* enumerate the AppModel registration, filter by family, answer with a
 * born-completed async operation over a single Windows.System.User */
static HRESULT find_users_async( const WCHAR *family, IAsyncOperation_IVectorView_User **operation )
{
    static const WCHAR appmodel_path[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages";
    WCHAR keyname[512], value[128], fam[512];
    struct user_list *list;
    HKEY hkey, hsub;
    DWORD i = 0;

    if (!operation) return E_INVALIDARG;
    if (!(list = calloc( 1, sizeof(*list) ))) return E_OUTOFMEMORY;
    list->op.lpVtbl = &user_op_vtbl;
    list->view.lpVtbl = &user_view_vtbl;
    list->info.lpVtbl = &user_info_vtbl;
    list->ref = 1;

    if (!RegOpenKeyExW( HKEY_CURRENT_USER, appmodel_path, 0, KEY_READ, &hkey ))
    {
        while (list->count < ARRAY_SIZE(list->sid))
        {
            if (RegEnumKeyW( hkey, i++, keyname, ARRAY_SIZE(keyname) )) break;
            if (family)
            {
                UINT32 chars2 = ARRAY_SIZE(fam);
                lstrcpyW( fam, keyname );
                if (!PackageFamilyNameFromFullName( fam, &chars2, fam ) && lstrcmpiW( fam, family ))
                    continue;
            }
            lstrcpynW( value, L"S-1-5-21-0", ARRAY_SIZE(value) );
            if (!RegOpenKeyExW( hkey, keyname, 0, KEY_READ, &hsub ))
            {
                DWORD type = REG_SZ, size = sizeof(value);
                RegQueryValueExW( hsub, L"UserSecurityId", NULL, &type, (BYTE *)value, &size );
                value[ARRAY_SIZE(value) - 1] = 0;
                RegCloseKey( hsub );
            }
            lstrcpynW( list->sid[list->count], value, ARRAY_SIZE(list->sid[list->count]) );
            list->count++;
        }
        RegCloseKey( hkey );
    }
    if (!list->count)
    {
        lstrcpyW( list->sid[0], L"S-1-5-21-0" );
        list->count = 1;
    }

    *operation = &list->op;
    IInspectable_AddRef( (IInspectable *)*operation );
    return S_OK;
}

HRESULT WINAPI package_manager_FindPackages( IPackageManager *iface, IIterable_Package **packages )
{
    TRACE( "iface %p, packages %p.\n", iface, packages );
    return find_packages( NULL, NULL, NULL, 0, packages );
}

HRESULT WINAPI package_manager_FindPackagesByUserSecurityId( IPackageManager *iface, HSTRING sid, IIterable_Package **packages )
{
    TRACE( "iface %p, sid %s, packages %p.\n", iface, debugstr_hstring(sid), packages );
    return find_packages( NULL, NULL, NULL, 0, packages );
}

HRESULT WINAPI package_manager_FindPackagesByNamePublisher( IPackageManager *iface, HSTRING name, HSTRING publisher, IIterable_Package **packages )
{
    TRACE( "iface %p, name %s, publisher %s, packages %p.\n", iface, debugstr_hstring(name), debugstr_hstring(publisher), packages );

    if (!name || !publisher) return E_INVALIDARG;
    return find_packages( NULL, WindowsGetStringRawBuffer( name, NULL ),
                          WindowsGetStringRawBuffer( publisher, NULL ), 0, packages );
}

HRESULT WINAPI package_manager_FindPackagesByUserSecurityIdNamePublisher( IPackageManager *iface, HSTRING sid,
    HSTRING name, HSTRING publisher, IIterable_Package **packages )
{
    TRACE( "iface %p, sid %s, name %s, publisher %s, packages %p.\n", iface, debugstr_hstring(sid), debugstr_hstring(name), debugstr_hstring(publisher), packages );

    if (!name || !publisher) return E_INVALIDARG;
    return find_packages( NULL, WindowsGetStringRawBuffer( name, NULL ),
                          WindowsGetStringRawBuffer( publisher, NULL ), 0, packages );
}

HRESULT WINAPI package_manager_FindUsers( IPackageManager *iface, HSTRING name, IIterable_PackageUserInformation **users )
{
    static const WCHAR appmodel_path[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages";
    const WCHAR *family = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    WCHAR keyname[512], value[128];
    DWORD type, size;
    HKEY hkey, hsub;
    struct pui_list *list;
    DWORD i = 0;

    TRACE( "iface %p, name %s, users %p.\n", iface, debugstr_hstring(name), users );

    if (!users) return E_INVALIDARG;
    if (!(list = calloc( 1, sizeof(*list) ))) return E_OUTOFMEMORY;
    list->IIterable_PackageUserInformation_iface.lpVtbl = &pui_list_vtbl;
    list->ref = 1;

    if (RegOpenKeyExW( HKEY_CURRENT_USER, appmodel_path, 0, KEY_READ, &hkey ))
    {
        free( list );
        return E_NOT_FOUND;
    }
    while (list->count < ARRAY_SIZE(list->entries))
    {
        struct package_user_info *info;

        if (RegEnumKeyW( hkey, i++, keyname, ARRAY_SIZE(keyname) )) break;
        if (family && wcsncmp( keyname, family, lstrlenW(family) )) continue;
        lstrcpynW( value, L"S-1-5-21-0", ARRAY_SIZE(value) );
        if (!RegOpenKeyExW( hkey, keyname, 0, KEY_READ, &hsub ))
        {
            type = REG_SZ;
            size = sizeof(value);
            RegQueryValueExW( hsub, L"UserSecurityId", NULL, &type, (BYTE *)value, &size );
            value[ARRAY_SIZE(value) - 1] = 0;
            RegCloseKey( hsub );
        }
        if (!(info = calloc( 1, sizeof(*info) )))
        {
            RegCloseKey( hkey );
            IIterable_PackageUserInformation_Release( &list->IIterable_PackageUserInformation_iface );
            return E_OUTOFMEMORY;
        }
        info->IPackageUserInformation_iface.lpVtbl = &package_user_info_vtbl;
        info->list = list;
        info->index = list->count;
        info->ref = 1;
        lstrcpynW( list->entries[list->count].sid, value, ARRAY_SIZE(list->entries[list->count].sid) );
        list->entries[list->count].info = info;
        list->count++;
    }
    RegCloseKey( hkey );

    *users = &list->IIterable_PackageUserInformation_iface;
    return S_OK;
}

HRESULT WINAPI package_manager_FindPackageByPackageFullName( IPackageManager *iface, HSTRING name, IPackage **package )
{
    TRACE( "iface %p, name %s, package %p.\n", iface, debugstr_hstring(name), package );

    if (!name || !package) return E_INVALIDARG;
    return find_package_by_full_name( WindowsGetStringRawBuffer( name, NULL ), package );
}

HRESULT WINAPI package_manager_FindPackagesByPackageFamilyName( IPackageManager *iface, HSTRING family_name,
    IIterable_Package **packages )
{
    TRACE( "iface %p, family_name %s, packages %p.\n", iface, debugstr_hstring(family_name), packages );

    if (!family_name || !packages) return E_INVALIDARG;
    *packages = NULL;
    return find_packages( WindowsGetStringRawBuffer( family_name, NULL ), NULL, NULL, 0, packages );
}

HRESULT WINAPI package_manager_FindPackagesByUserSecurityIdPackageFamilyName( IPackageManager *iface, HSTRING sid,
    HSTRING family_name, IIterable_Package **packages )
{
    TRACE( "iface %p, sid %s, family_name %s, packages %p.\n", iface, debugstr_hstring(sid), debugstr_hstring(family_name), packages );

    if (!family_name || !packages) return E_INVALIDARG;
    *packages = NULL;
    return find_packages( WindowsGetStringRawBuffer( family_name, NULL ), NULL, NULL, 0, packages );
}

HRESULT WINAPI package_manager_FindPackageByUserSecurityIdPackageFullName( IPackageManager *iface, HSTRING sid, HSTRING name, IPackage **package )
{
    TRACE( "iface %p, sid %s, name %s, package %p.\n", iface, debugstr_hstring(sid), debugstr_hstring(name), package );

    if (!name || !package) return E_INVALIDARG;
    return find_package_by_full_name( WindowsGetStringRawBuffer( name, NULL ), package );
}

/* The WithPackageTypes family answers the plain one with the Framework flag
 * of the registration deciding which side of the filter each record is on. */

HRESULT WINAPI package_manager2_FindPackagesWithPackageTypes( IPackageManager2 *iface, PackageTypes types, IIterable_Package **packages )
{
    TRACE( "iface %p, types %d, packages %p.\n", iface, types, packages );
    return find_packages( NULL, NULL, NULL, types, packages );
}

HRESULT WINAPI package_manager2_FindPackagesByUserSecurityIdWithPackageTypes( IPackageManager2 *iface, HSTRING sid,
    PackageTypes types, IIterable_Package **packages )
{
    TRACE( "iface %p, sid %s, types %d, packages %p.\n", iface, debugstr_hstring(sid), types, packages );

    /* Ignore the per-user SID filter in single-user prefix deployments and
     * delegate to find_packages. */
    if (!types || types == PackageTypes_All)
        return find_packages( NULL, NULL, NULL, 0, packages );
    return find_packages( NULL, NULL, NULL, types, packages );
}

HRESULT WINAPI package_manager2_FindPackagesByNamePublisherWithPackageTypes( IPackageManager2 *iface, HSTRING name, HSTRING publisher,
    PackageTypes types, IIterable_Package **packages )
{
    TRACE( "iface %p, name %s, publisher %s, types %d, packages %p.\n", iface, debugstr_hstring(name), debugstr_hstring(publisher), types, packages );

    if (!name || !publisher) return E_INVALIDARG;
    return find_packages( NULL, WindowsGetStringRawBuffer( name, NULL ),
                          WindowsGetStringRawBuffer( publisher, NULL ), types, packages );
}

HRESULT WINAPI package_manager2_FindPackagesByUserSecurityIdNamePublisherWithPackageTypes( IPackageManager2 *iface, HSTRING sid, HSTRING name,
    HSTRING publisher, PackageTypes types, IIterable_Package **packages )
{
    TRACE( "iface %p, sid %s, name %s, publisher %s, types %d, packages %p.\n", iface, debugstr_hstring(sid), debugstr_hstring(name), debugstr_hstring(publisher), types, packages );

    if (!name || !publisher) return E_INVALIDARG;
    return find_packages( NULL, WindowsGetStringRawBuffer( name, NULL ),
                          WindowsGetStringRawBuffer( publisher, NULL ), types, packages );
}

HRESULT WINAPI package_manager2_FindPackagesByPackageFamilyNameWithPackageTypes( IPackageManager2 *iface, HSTRING family_name, PackageTypes types,
   IIterable_Package **packages )
{
    TRACE( "iface %p, family_name %s, types %d, packages %p.\n", iface, debugstr_hstring(family_name), types, packages );

    if (!family_name) return E_INVALIDARG;
    return find_packages( WindowsGetStringRawBuffer( family_name, NULL ), NULL, NULL, types, packages );
}

HRESULT WINAPI package_manager2_FindPackagesByUserSecurityIdPackageFamilyNameWithPackageTypes( IPackageManager2 *iface, HSTRING sid, HSTRING family_name,
    PackageTypes types, IIterable_Package **packages )
{
    TRACE( "iface %p, sid %s, family_name %s, types %d, packages %p.\n", iface, debugstr_hstring(sid), debugstr_hstring(family_name), types, packages );

    if (!family_name) return E_INVALIDARG;
    return find_packages( WindowsGetStringRawBuffer( family_name, NULL ), NULL, NULL, types, packages );
}

static HRESULT WINAPI __attribute__((unused)) package_manager2_FindUsersAsync( IPackageManager2 *iface,
        IIterable_Package *packages, IAsyncOperation_IVectorView_User **operation )
{
    TRACE( "iface %p, packages %p, operation %p.\n", iface, packages, operation );

    return find_users_async( NULL, operation );
}

static HRESULT WINAPI __attribute__((unused)) package_manager2_FindUsersForPackageFamilyAsync( IPackageManager2 *iface,
        HSTRING family_name, IAsyncOperation_IVectorView_User **operation )
{
    const WCHAR *family = family_name ? WindowsGetStringRawBuffer( family_name, NULL ) : NULL;

    TRACE( "iface %p, family_name %s, operation %p.\n", iface, debugstr_hstring( family_name ), operation );

    return find_users_async( family, operation );
}
