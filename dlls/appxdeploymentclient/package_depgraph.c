/* WinRT Windows.Management.Deployment.PackageManager Implementation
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

/* Parse the full name's identity parts; missing parts answer neutral/zero. */
void split_full_name( const WCHAR *full, WCHAR *name, DWORD cch_name,
                             PackageVersion *version, ProcessorArchitecture *arch,
                             WCHAR *publisher, DWORD cch_publisher )
{
    WCHAR ver[32];
    const WCHAR *p = full, *end;
    SIZE_T i = 0;

    if (name) name[0] = 0;
    if (publisher) publisher[0] = 0;
    if (version) version->Major = version->Minor = version->Build = version->Revision = 0;
    if (arch) *arch = ProcessorArchitecture_Neutral;
    if (!full || !full[0]) return;

    end = wcschr( p, L'_' );
    if (!end) end = p + lstrlenW( p );
    if (name)
    {
        for (i = 0; p + i < end && i + 1 < cch_name; i++) name[i] = p[i];
        name[i] = 0;
    }
    if (!*end) return;
    p = end + 1;

    /* version: four decimal fields; a short one is a short version, not an error */
    end = wcschr( p, L'_' );
    i = end ? (SIZE_T)(end - p) : lstrlenW( p );
    if (i < ARRAY_SIZE(ver))
    {
        memcpy( ver, p, i * sizeof(WCHAR) );
        ver[i] = 0;
        if (version) swscanf( ver, L"%hu.%hu.%hu.%hu",
                &version->Major, &version->Minor, &version->Build, &version->Revision );
    }
    if (!end) return;
    p = end + 1;

    end = wcschr( p, L'_' );
    if (end)
    {
        if (arch)
        {
            if (!wcsncmp( p, L"x86", 3 ) && (end - p == 3 )) *arch = ProcessorArchitecture_X86;
            else if (!wcsncmp( p, L"x64", 3 ) && (end - p == 3 )) *arch = ProcessorArchitecture_X64;
            else if (!wcsncmp( p, L"arm64", 5 ) && (end - p == 5 )) *arch = ProcessorArchitecture_Arm64;
            else if (!wcsncmp( p, L"arm", 3 ) && (end - p == 3 )) *arch = ProcessorArchitecture_Arm;
            else if (!wcsncmp( p, L"neutral", 7 ) && (end - p == 7 )) *arch = ProcessorArchitecture_Neutral;
        }
        if (!*end) return;
        p = end + 1;  /* skip ResourceId (empty for 'Name_Version_Arch__Publisher') */
        end = wcschr( p, L'_' );
        if (end) p = end + 1;
    }
    if (publisher) lstrcpynW( publisher, p, cch_publisher );
}

/*
 * The dependency graph: <PackageDependency Name="..." MinVersion="..."/> names
 * a package family and a version floor, and registration (manifest.c's
 * process_dependencies) resolves each against the staged framework set,
 * writing the resolved full name into a numbered
 * AppModel\Packages\<FullName>\Dependencies\<index> subkey and, as the legacy
 * shape, into the package's Dependencies multi-sz value. The rows IPackage::
 * Dependencies hands back are that graph, read through the same registration
 * the FindPackages calls answer from: HKCU's shadow over HKLM's, framework
 * flag and path from the framework's own key. A hand-seeded key naming only
 * the family resolves to the staged package prefixed by it, at a version at
 * least the entry's MinVersion; with no recorded graph the package's own
 * AppxManifest.xml <PackageDependency> entries answer.
 */

/* 'major.minor.build.revision' into a PackageVersion; short versions have
 * implicit zero tails. */
static void parse_pkg_version( const WCHAR *s, PackageVersion *v )
{
    WORD *fields = (WORD *)v;
    int i;

    v->Major = v->Minor = v->Build = v->Revision = 0;
    for (i = 0; i < 4 && s && *s; i++)
    {
        WCHAR *end = NULL;
        unsigned long n = wcstoul( s, &end, 10 );
        if (!end || end == s) break;
        fields[i] = (WORD)n;
        s = end;
        if (*s == L'.') s++;
        else break;
    }
}

/* -1 when a is older, 0 equal, 1 newer. */
static int cmp_pkg_version( const PackageVersion *a, const PackageVersion *b )
{
    const WORD *fa = (const WORD *)a, *fb = (const WORD *)b;
    int i;

    for (i = 0; i < 4; i++)
        if (fa[i] != fb[i]) return fa[i] < fb[i] ? -1 : 1;
    return 0;
}

static BOOL pkg_version_satisfies( const PackageVersion *installed, const WCHAR *min )
{
    PackageVersion floor;

    if (!min || !min[0]) return TRUE;
    parse_pkg_version( min, &floor );
    return cmp_pkg_version( installed, &floor ) >= 0;
}

static int pkg_arch_score( ProcessorArchitecture arch )
{
#ifdef _WIN64
    if (arch == ProcessorArchitecture_X64) return 3;
    if (arch == ProcessorArchitecture_Neutral) return 2;
    if (arch == ProcessorArchitecture_X86) return 1;
#else
    if (arch == ProcessorArchitecture_X86) return 3;
    if (arch == ProcessorArchitecture_Neutral) return 2;
#endif
    return 0;
}

/* Family name in, staged full name out: the package key prefixed by it whose
 * version is the lowest one at least MinVersion (the framework the app was
 * built against before its next compatible bump). */
static BOOL dependency_find_full_name( HKEY root, const WCHAR *family, const WCHAR *min_version,
                                       WCHAR *full, DWORD cch )
{
    HKEY hkey;
    DWORD i = 0;
    SIZE_T n = lstrlenW( family );
    WCHAR best[PACKAGE_FULL_NAME_MAX_LENGTH + 1];
    PackageVersion best_ver;
    int best_arch = -1;
    BOOL have_best = FALSE;

    if (RegOpenKeyExW( root, APPMODEL_PACKAGES_KEY, 0, KEY_READ, &hkey )) return FALSE;

    for (;; i++)
    {
        WCHAR cand[PACKAGE_FULL_NAME_MAX_LENGTH + 1];
        DWORD size = ARRAY_SIZE(cand);
        PackageVersion ver;
        ProcessorArchitecture arch = ProcessorArchitecture_Neutral;
        int ascore;

        if (RegEnumKeyExW( hkey, i, cand, &size, NULL, NULL, NULL, NULL )) break;
        if (wcsnicmp( cand, family, n ) || cand[n] != L'_') continue;

        ver.Major = ver.Minor = ver.Build = ver.Revision = 0;
        split_full_name( cand, NULL, 0, &ver, &arch, NULL, 0 );
        ascore = pkg_arch_score( arch );
        if (!ascore || !pkg_version_satisfies( &ver, min_version )) continue;

        if (have_best && (ascore < best_arch ||
            (ascore == best_arch && cmp_pkg_version( &ver, &best_ver ) >= 0)))
            continue;
        lstrcpynW( best, cand, ARRAY_SIZE(best) );
        best_ver = ver;
        best_arch = ascore;
        have_best = TRUE;
    }

    RegCloseKey( hkey );
    if (!have_best) return FALSE;
    lstrcpynW( full, best, cch );
    return TRUE;
}

/*
 * One graph row in, one record out. The entry is a full name (its own key
 * answers) or a bare family (the staged package prefixed by it answers, at a
 * version at least min_version). HKCU shadows HKLM.
 */
static BOOL dependency_record_fill( const WCHAR *entry, const WCHAR *min_version,
                                    struct package_record *rec )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    WCHAR full[PACKAGE_FULL_NAME_MAX_LENGTH + 1], subkey[640];
    SIZE_T r;

    for (r = 0; r < ARRAY_SIZE(roots); r++)
    {
        DWORD type = 0, len = 0, fw = 0;
        HKEY hkey;

        lstrcpynW( full, entry, ARRAY_SIZE(full) );
        swprintf( subkey, ARRAY_SIZE(subkey), L"%ls\\%ls", APPMODEL_PACKAGES_KEY, full );
        if (!RegOpenKeyExW( roots[r], subkey, 0, KEY_READ, &hkey ))
        {
            /* the entry is a full name and its key is present: the floor must
             * be met by the version inside the name itself */
            PackageVersion ver;

            ver.Major = ver.Minor = ver.Build = ver.Revision = 0;
            split_full_name( full, NULL, 0, &ver, NULL, NULL, 0 );
            if (!pkg_version_satisfies( &ver, min_version ))
            {
                RegCloseKey( hkey );
                continue;
            }
        }
        else
        {
            if (!dependency_find_full_name( roots[r], entry, min_version, full, ARRAY_SIZE(full) ))
                continue;
            swprintf( subkey, ARRAY_SIZE(subkey), L"%ls\\%ls", APPMODEL_PACKAGES_KEY, full );
            if (RegOpenKeyExW( roots[r], subkey, 0, KEY_READ, &hkey )) continue;
        }

        rec->full_name[0] = rec->family_name[0] = rec->path[0] = 0;
        rec->framework = TRUE;
        lstrcpynW( rec->full_name, full, ARRAY_SIZE(rec->full_name) );

        len = sizeof(fw);
        type = 0;
        if (RegQueryValueExW( hkey, L"Framework", NULL, &type, (BYTE *)&fw, &len ) == ERROR_SUCCESS
            && type == REG_DWORD)
            rec->framework = fw;
        len = sizeof(rec->path);
        type = 0;
        RegQueryValueExW( hkey, L"PackagePath", NULL, &type, (BYTE *)rec->path, &len );
        RegCloseKey( hkey );

        if (!rec->path[0])
        {
            UINT32 path_len = ARRAY_SIZE(rec->path);
            GetPackagePathByFullName( rec->full_name, &path_len, rec->path );
        }
        {
            UINT32 family_len = ARRAY_SIZE(rec->family_name);
            PackageFamilyNameFromFullName( rec->full_name, &family_len, rec->family_name );
        }
        return TRUE;
    }

    return FALSE;
}

/* The numbered-subkey graph: Dependencies\0, \1, ... dense from 0, each
 * carrying the resolved FullName (a Name naming the family answers too) and
 * the MinVersion floor. Enumeration stops at the first missing index. */
static ULONG dependency_read_subkeys( HKEY pkg_key, struct package **items, ULONG max )
{
    WCHAR slot[32];
    HKEY hkey;
    ULONG count = 0;

    if (RegOpenKeyExW( pkg_key, L"Dependencies", 0, KEY_READ, &hkey )) return 0;

    for (ULONG i = 0; count < max; i++)
    {
        WCHAR entry[PACKAGE_FULL_NAME_MAX_LENGTH + 1] = {0}, minv[64] = {0};
        struct package_record rec;
        HKEY sub;
        DWORD size, type;

        swprintf( slot, ARRAY_SIZE(slot), L"%lu", i );
        if (RegOpenKeyExW( hkey, slot, 0, KEY_READ, &sub )) break;

        size = sizeof(entry);
        type = 0;
        if (RegQueryValueExW( sub, L"FullName", NULL, &type, (BYTE *)entry, &size ) != ERROR_SUCCESS
            || !entry[0])
        {
            size = sizeof(entry);
            type = 0;
            entry[0] = 0;
            RegQueryValueExW( sub, L"Name", NULL, &type, (BYTE *)entry, &size );
        }
        entry[ARRAY_SIZE(entry) - 1] = 0;

        size = sizeof(minv);
        type = 0;
        minv[0] = 0;
        RegQueryValueExW( sub, L"MinVersion", NULL, &type, (BYTE *)minv, &size );
        minv[ARRAY_SIZE(minv) - 1] = 0;
        RegCloseKey( sub );

        if (!entry[0]) continue;
        if (!dependency_record_fill( entry, minv, &rec )) continue;
        if (SUCCEEDED(package_create( &rec, &items[count] ))) count++;
    }

    RegCloseKey( hkey );
    return count;
}

/* The legacy shape: the Dependencies REG_MULTI_SZ of resolved full names (a
 * bare-family entry resolves to the staged package prefixed by it). */
static ULONG dependency_read_value( HKEY pkg_key, struct package **items, ULONG max )
{
    WCHAR *buf = NULL, *p, *end;
    DWORD size = 0, type = 0;
    ULONG count = 0;

    if (RegQueryValueExW( pkg_key, L"Dependencies", NULL, &type, NULL, &size ) != ERROR_SUCCESS
        || type != REG_MULTI_SZ || size < sizeof(WCHAR) || !(buf = malloc( size + sizeof(WCHAR) )))
        return 0;

    size += sizeof(WCHAR);  /* room for the closing NUL a short value may omit */
    type = 0;
    if (RegQueryValueExW( pkg_key, L"Dependencies", NULL, &type, (BYTE *)buf, &size ) == ERROR_SUCCESS)
    {
        for (p = buf, end = (WCHAR *)((BYTE *)buf + size); p < end && *p && count < max;
             p += lstrlenW( p ) + 1)
        {
            struct package_record rec;

            if (!dependency_record_fill( p, NULL, &rec )) continue;
            if (SUCCEEDED(package_create( &rec, &items[count] ))) count++;
        }
    }

    free( buf );
    return count;
}

/* No recorded graph: the package's own AppxManifest.xml answers, resolving its
 * <PackageDependency Name MinVersion> entries against the staged set. */
static ULONG dependency_read_manifest( HKEY pkg_key, struct package **items, ULONG max )
{
    WCHAR path[MAX_PATH + 32];
    DWORD size = sizeof(path), type = 0;
    HANDLE hFile;
    DWORD file_size, read_bytes;
    char *raw = NULL;
    HGLOBAL hMem = NULL;
    IStream *stream = NULL;
    IXmlReader *reader = NULL;
    XmlNodeType node_type;
    BOOL in_dependencies = FALSE;
    ULONG count = 0;

    if (RegQueryValueExW( pkg_key, L"PackagePath", NULL, &type, (BYTE *)path, &size ) != ERROR_SUCCESS
        || !path[0])
        return 0;
    path[ARRAY_SIZE(path) - 1] = 0;
    path[ARRAY_SIZE(path) - 17] = 0; /* leave room for L"\\AppxManifest.xml" */
    lstrcatW( path, L"\\AppxManifest.xml" );

    hFile = CreateFileW( path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
    if (hFile == INVALID_HANDLE_VALUE) return 0;
    file_size = GetFileSize( hFile, NULL );
    if (!file_size || file_size == INVALID_FILE_SIZE || !(raw = malloc( file_size ))
        || !ReadFile( hFile, raw, file_size, &read_bytes, NULL ) || !read_bytes)
    {
        CloseHandle( hFile );
        free( raw );
        return 0;
    }
    CloseHandle( hFile );

    if ((hMem = GlobalAlloc( GMEM_MOVEABLE, read_bytes )))
    {
        memcpy( GlobalLock( hMem ), raw, read_bytes );
        GlobalUnlock( hMem );
    }
    free( raw );
    if (!hMem) return 0;

    if (FAILED(CreateStreamOnHGlobal( hMem, TRUE, &stream ))) { GlobalFree( hMem ); return 0; }
    if (FAILED(CreateXmlReader( &IID_IXmlReader, (void **)&reader, NULL )))
    {
        IStream_Release( stream );
        return 0;
    }
    if (FAILED(IXmlReader_SetInput( reader, (IUnknown *)stream ))) goto done;

    while (IXmlReader_Read( reader, &node_type ) == S_OK)
    {
        const WCHAR *local_name = NULL;

        if (node_type == XmlNodeType_EndElement)
        {
            IXmlReader_GetLocalName( reader, &local_name, NULL );
            if (local_name && !wcscmp( local_name, L"Dependencies" )) in_dependencies = FALSE;
            continue;
        }
        if (node_type != XmlNodeType_Element) continue;

        IXmlReader_GetLocalName( reader, &local_name, NULL );
        if (!local_name) continue;
        if (!wcscmp( local_name, L"Dependencies" ))
        {
            in_dependencies = TRUE;
            continue;
        }
        if (in_dependencies && !wcscmp( local_name, L"PackageDependency" ) && count < max)
        {
            WCHAR name[256] = {0}, minv[64] = {0};

            if (IXmlReader_MoveToFirstAttribute( reader ) == S_OK)
            {
                do
                {
                    const WCHAR *aname = NULL, *aval = NULL;
                    IXmlReader_GetLocalName( reader, &aname, NULL );
                    IXmlReader_GetValue( reader, &aval, NULL );
                    if (aname && aval)
                    {
                        if (!wcscmp( aname, L"Name" )) lstrcpynW( name, aval, ARRAY_SIZE(name) );
                        else if (!wcscmp( aname, L"MinVersion" )) lstrcpynW( minv, aval, ARRAY_SIZE(minv) );
                    }
                } while (IXmlReader_MoveToNextAttribute( reader ) == S_OK);
                IXmlReader_MoveToElement( reader );
            }
            if (name[0])
            {
                struct package_record rec;
                if (dependency_record_fill( name, minv, &rec )
                    && SUCCEEDED(package_create( &rec, &items[count] ))) count++;
            }
        }
    }

done:
    IXmlReader_Release( reader );
    IStream_Release( stream );
    return count;
}

ULONG depgraph_read_dependencies( const WCHAR *full_name, struct package **items, ULONG max )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    ULONG count = 0;
    SIZE_T r;

    /* the first hive holding a graph answers; an unregistered package has none.
     * inside one hive: the numbered subkeys, then the legacy value, then the
     * package's own manifest. */
    for (r = 0; r < ARRAY_SIZE(roots) && !count; r++)
    {
        WCHAR subkey[640];
        HKEY hkey;

        swprintf( subkey, ARRAY_SIZE(subkey), L"%ls\\%ls", APPMODEL_PACKAGES_KEY, full_name );
        if (RegOpenKeyExW( roots[r], subkey, 0, KEY_READ, &hkey )) continue;

        if ((count = dependency_read_subkeys( hkey, items, max ))) goto done;
        if ((count = dependency_read_value( hkey, items, max ))) goto done;
        count = dependency_read_manifest( hkey, items, max );
done:
        RegCloseKey( hkey );
    }

    TRACE( "full_name %s -> %lu dependencies.\n", debugstr_w(full_name), count );
    return count;
}

/*
 * The registration read: the running package, the env framework, then every
 * Packages\<FullName> key HKCU over HKLM (a user deployment shadows the
 * machine one, kernelbase's merge order). Family/name/publisher filters narrow
 * the set; the package APIs answer the family and path for each record. This
 * is the same graph kernelbase's GetCurrentPackageInfo builds.
 */
static BOOL registration_add( struct registration *reg, const WCHAR *full_name, BOOL framework )
{
    struct package_record *rec;
    UINT32 len;
    SIZE_T i;

    for (i = 0; i < reg->count; i++)
        if (!wcsicmp( reg->records[i].full_name, full_name )) return FALSE;
    if (reg->count == MAX_RECORDS) return FALSE;

    rec = &reg->records[reg->count];
    lstrcpynW( rec->full_name, full_name, ARRAY_SIZE(rec->full_name) );
    rec->framework = framework;
    rec->family_name[0] = 0;
    len = ARRAY_SIZE(rec->family_name);
    PackageFamilyNameFromFullName( full_name, &len, rec->family_name );
    rec->path[0] = 0;
    len = ARRAY_SIZE(rec->path);
    GetPackagePathByFullName( full_name, &len, rec->path );
    reg->count++;
    return TRUE;
}

void registration_read( struct registration *reg, const WCHAR *family, const WCHAR *name,
                               const WCHAR *publisher )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    static const WCHAR appmodel_path[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages";
    WCHAR full[PACKAGE_FULL_NAME_MAX_LENGTH + 1], key[600], subkey[620];
    SIZE_T r, i;

    reg->count = 0;

    /* the running package and its framework graph */
    {
        BYTE info_buf[8192], *heap_buf = NULL;
        UINT32 sz = sizeof(info_buf), cnt = 0;
        PACKAGE_INFO *info = (PACKAGE_INFO *)info_buf;
        LONG ret = GetCurrentPackageInfo( 0, &sz, info_buf, &cnt );
        if (ret == ERROR_INSUFFICIENT_BUFFER && (heap_buf = malloc( sz )))
        {
            info = (PACKAGE_INFO *)heap_buf;
            ret = GetCurrentPackageInfo( 0, &sz, heap_buf, &cnt );
        }
        if (ret == ERROR_SUCCESS)
        {
            for (i = 0; i < cnt; i++)
                if (info[i].packageFullName && info[i].packageFullName[0])
                    registration_add( reg, info[i].packageFullName, !!(info[i].flags & 1) );
        }
        else
        {
            UINT32 len = ARRAY_SIZE(full);
            if (!GetCurrentPackageFullName( &len, full )) registration_add( reg, full, FALSE );
        }
        free( heap_buf );
    }

    for (r = 0; r < ARRAY_SIZE(roots); r++)
    {
        HKEY hkey;
        DWORD i = 0;

        if (RegOpenKeyExW( roots[r], appmodel_path, 0, KEY_READ, &hkey )) continue;
        for (;; i++)
        {
            DWORD len = ARRAY_SIZE(key), type;
            HKEY pkg;

            if (RegEnumKeyExW( hkey, i, key, &len, NULL, NULL, NULL, NULL )) break;
            lstrcpyW( subkey, appmodel_path );
            lstrcatW( subkey, L"\\" );
            lstrcatW( subkey, key );
            type = 0;
            len = sizeof(type);
            if (RegOpenKeyExW( roots[r], subkey, 0, KEY_READ, &pkg ) == ERROR_SUCCESS)
            {
                RegQueryValueExW( pkg, L"Framework", NULL, &type, (BYTE *)&type, &len );
                RegCloseKey( pkg );
            }
            else type = 0;
            registration_add( reg, key, type == 1 );
        }
        RegCloseKey( hkey );
    }

    /* the filters narrow the set; every record keeps its own family/path reads */
    for (i = 0; i < reg->count; i++)
    {
        struct package_record *rec = &reg->records[i];
        BOOL keep = TRUE;

        if (family && wcsicmp( rec->family_name, family )) keep = FALSE;
        if (keep && (name || publisher))
        {
            WCHAR part[256];
            if (name)
            {
                split_full_name( rec->full_name, part, ARRAY_SIZE(part), NULL, NULL, NULL, 0 );
                if (wcsicmp( part, name )) keep = FALSE;
            }
            if (keep && publisher)
            {
                WCHAR pub_id[32] = {0};
                split_full_name( rec->full_name, NULL, 0, NULL, NULL, part, ARRAY_SIZE(part) );
                if (wcsicmp( part, publisher ))
                {
                    if (!appx_derive_publisher_id( publisher, pub_id, ARRAY_SIZE(pub_id) ) ||
                        wcsicmp( part, pub_id ))
                        keep = FALSE;
                }
            }
        }
        if (!keep) reg->records[i--] = reg->records[--reg->count];
    }
}
