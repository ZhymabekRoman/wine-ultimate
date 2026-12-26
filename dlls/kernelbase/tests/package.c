/*
 * Package identity tests for the AppModel registry layer (Exes\<exe>, Identity, Packages)
 * and its v2/v3 extensions: GetCurrentPackageInfo2/3, GetCurrentPackagePath2,
 * the package context APIs, FindPackagesByPackageFamily and CloseState.
 *
 * Copyright 2026 the Wine project authors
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

#include <stdarg.h>

#include "windef.h"
#include "winbase.h"
#include "winreg.h"
#include "winerror.h"

#include "appmodel.h"

#include "wine/test.h"

#define FULL_NAME   L"WineWpTest_1.2.3.4_x64__8wekyb3d8bbwe"
#define FAMILY_NAME L"WineWpTest_8wekyb3d8bbwe"
#define PKG_PATH    L"C:\\windows\\temp\\wp011pkg"

typedef LONG (WINAPI *context_fn)( UINT32 flags, UINT32 *length, WCHAR *buffer );
typedef LONG (WINAPI *info2_fn)( UINT32 flags, UINT64 buffer_size, BYTE *buffer, UINT32 *count );
typedef LONG (WINAPI *find_fn)( const WCHAR *family, UINT32 count, WCHAR *full_names, UINT32 *full_names_len,
                                PACKAGE_INFO *package_info, UINT32 *package_info_count, void *filter );
typedef LONG (WINAPI *close_state_fn)( void *state );
typedef void *(WINAPI *fls_get2_fn)( DWORD index );
typedef LONG (WINAPI *open_info_fn)( const WCHAR *full_name, UINT32 reserved, PACKAGE_INFO **info );
typedef LONG (WINAPI *open_info_for_user_fn)( const WCHAR *full_name, const WCHAR *user, UINT32 reserved,
                                              PACKAGE_INFO **info );
typedef LONG (WINAPI *close_info_fn)( PACKAGE_INFO *info );
/* GetPackageApplicationIds takes the package enumeration type (a GUID) by value. */
typedef LONG (WINAPI *app_ids_fn)( const WCHAR *family, GUID type, UINT32 *count, HANDLE *packages );

static void *kb_export( const char *name )
{
    HMODULE mod = GetModuleHandleA( "kernelbase.dll" );
    return mod ? (void *)GetProcAddress( mod, name ) : NULL;
}

#define REG_APPMODEL L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel"

static BOOL set_test_exe_reg( const WCHAR *pkg_path )
{
    WCHAR exe[256], subkey[512], value[512];
    HKEY hkey;
    DWORD len;

    len = GetModuleFileNameW( 0, exe, ARRAY_SIZE(exe) );
    ok( len && len < ARRAY_SIZE(exe), "module name len %lu\n", len );
    if (!len || len >= ARRAY_SIZE(exe)) return FALSE;

    lstrcpyW( subkey, REG_APPMODEL L"\\Exes\\" );
    {
        WCHAR *p = wcsrchr( exe, L'\\' );
        lstrcatW( subkey, p ? p + 1 : exe );
    }
    if (RegCreateKeyExW( HKEY_CURRENT_USER, subkey, 0, NULL, 0, KEY_WRITE, NULL, &hkey, NULL ))
    {
        win_skip( "cannot create the AppModel Exes key\n" );
        return FALSE;
    }
    lstrcpyW( value, FULL_NAME );
    RegSetValueExW( hkey, L"PackageFullName", 0, REG_SZ, (const BYTE *)value, (lstrlenW( value ) + 1) * sizeof(WCHAR) );
    lstrcpyW( value, pkg_path );
    RegSetValueExW( hkey, L"PackagePath", 0, REG_SZ, (const BYTE *)value, (lstrlenW( value ) + 1) * sizeof(WCHAR) );
    lstrcpyW( value, FAMILY_NAME L"!App" );
    RegSetValueExW( hkey, L"ApplicationUserModelId", 0, REG_SZ, (const BYTE *)value, (lstrlenW( value ) + 1) * sizeof(WCHAR) );
    RegCloseKey( hkey );
    return TRUE;
}

static void clear_test_exe_reg( void )
{
    WCHAR exe[256], subkey[512];
    DWORD len = GetModuleFileNameW( 0, exe, ARRAY_SIZE(exe) );
    if (len && len < ARRAY_SIZE(exe))
    {
        WCHAR *p = wcsrchr( exe, L'\\' );
        lstrcpyW( subkey, REG_APPMODEL L"\\Exes\\" );
        lstrcatW( subkey, p ? p + 1 : exe );
        RegDeleteTreeW( HKEY_CURRENT_USER, subkey );
    }
}

/* baseline: the v1 AppModel registry layer the v2/v3 APIs sit on */
static void test_v1_baseline( void )
{
    WCHAR buf[256];
    UINT32 len = 0;
    LONG ret;

    ret = GetCurrentPackageFullName( &len, NULL );
    ok( ret == ERROR_INSUFFICIENT_BUFFER && len == lstrlenW( FULL_NAME ) + 1,
        "v1 query ret %ld len %u\n", ret, len );

    len = ARRAY_SIZE( buf );
    ret = GetCurrentPackageFullName( &len, buf );
    ok( ret == ERROR_SUCCESS && !wcscmp( buf, FULL_NAME ), "v1 fill ret %ld name %s\n", ret, debugstr_w( buf ) );
}

static void test_package_path2( void )
{
    context_fn p = (void *)kb_export( "GetCurrentPackagePath2" );
    WCHAR buf[256];
    UINT32 len;
    LONG ret;

    ok( p != NULL, "GetCurrentPackagePath2 not exported\n" );
    if (!p) return;

    len = 0;
    ret = p( 0, &len, NULL );
    ok( ret == ERROR_INSUFFICIENT_BUFFER && len == lstrlenW( PKG_PATH ) + 1,
        "Path2 query ret %ld len %u\n", ret, len );

    len = ARRAY_SIZE( buf );
    ret = p( 0, &len, buf );
    ok( ret == ERROR_SUCCESS && !wcscmp( buf, PKG_PATH ), "Path2 fill ret %ld path %s\n", ret, debugstr_w( buf ) );
}

static void check_package_info( const char *name, info2_fn f )
{
    UINT32 count = 0, v1_size = 0;
    PACKAGE_INFO *info;
    BYTE *buffer;
    LONG ret;

    if (!f)
    {
        ok( 0, "%s not exported\n", name );
        return;
    }

    /* negotiate the size through v1, then widen through v2/v3 */
    ret = GetCurrentPackageInfo( 0, &v1_size, NULL, &count );
    ok( ret == ERROR_INSUFFICIENT_BUFFER && v1_size, "%s v1 negotiation ret %ld size %u\n", name, ret, v1_size );

    count = 0;
    ret = f( 0, 0, NULL, &count );
    ok( ret == ERROR_INSUFFICIENT_BUFFER, "%s query ret %ld\n", name, ret );
    ok( count == 1, "%s query count %u\n", name, count );

    buffer = HeapAlloc( GetProcessHeap(), 0, 8192 );
    count = 0;
    ret = f( 0, 8192, buffer, &count );
    ok( ret == ERROR_SUCCESS, "%s fill ret %ld\n", name, ret );
    ok( count == 1, "%s fill count %u\n", name, count );

    info = (PACKAGE_INFO *)buffer;
    if (count == 1)
    {
        ok( info->packageFullName && !wcscmp( info->packageFullName, FULL_NAME ),
            "%s full name %s\n", name, debugstr_w( info->packageFullName ) );
        ok( info->path && !wcscmp( info->path, PKG_PATH ), "%s path %s\n", name, debugstr_w( info->path ) );
        ok( info->packageFamilyName && !wcscmp( info->packageFamilyName, FAMILY_NAME ),
            "%s family %s\n", name, debugstr_w( info->packageFamilyName ) );
        ok( info->packageId.version.Major == 1 && info->packageId.version.Minor == 2
            && info->packageId.version.Build == 3 && info->packageId.version.Revision == 4,
            "%s version %u.%u.%u.%u\n", name, info->packageId.version.Major, info->packageId.version.Minor,
            info->packageId.version.Build, info->packageId.version.Revision );
    }
    HeapFree( GetProcessHeap(), 0, buffer );
}

static void test_package_info_v2_v3( void )
{
    check_package_info( "GetCurrentPackageInfo2", (void *)kb_export( "GetCurrentPackageInfo2" ) );
    check_package_info( "GetCurrentPackageInfo3", (void *)kb_export( "GetCurrentPackageInfo3" ) );
}

static void check_context( const char *name )
{
    context_fn p = (void *)kb_export( name );
    WCHAR buf[256];
    UINT32 len;
    LONG ret;

    ok( p != NULL, "%s not exported\n", name );
    if (!p) return;

    len = 0;
    ret = p( 0, &len, NULL );
    ok( ret == ERROR_INSUFFICIENT_BUFFER && len == lstrlenW( FULL_NAME ) + 1,
        "%s query ret %ld len %u\n", name, ret, len );

    len = ARRAY_SIZE( buf );
    ret = p( 0, &len, buf );
    ok( ret == ERROR_SUCCESS && !wcscmp( buf, FULL_NAME ), "%s fill ret %ld context %s\n", name, ret, debugstr_w( buf ) );
}

static void test_package_contexts( void )
{
    check_context( "GetCurrentPackageContext" );
    check_context( "GetCurrentPackageApplicationContext" );
    check_context( "GetCurrentPackageApplicationResourcesContext" );
    check_context( "GetCurrentPackageGlobalizationContext" );
}

static void test_find_packages_by_family( void )
{
    find_fn p = (void *)kb_export( "FindPackagesByPackageFamily" );
    WCHAR names[256];
    PACKAGE_INFO info[2];
    UINT32 names_len, info_count;
    LONG ret;

    ok( p != NULL, "FindPackagesByPackageFamily not exported\n" );
    if (!p) return;

    /* query mode */
    names_len = 0;
    info_count = 0;
    ret = p( FAMILY_NAME, 0, NULL, &names_len, NULL, &info_count, NULL );
    ok( ret == ERROR_SUCCESS && info_count == 1 && names_len == lstrlenW( FULL_NAME ) + 1,
        "query ret %ld count %u names_len %u\n", ret, info_count, names_len );

    /* fill mode */
    names[0] = 0;
    names_len = ARRAY_SIZE( names );
    info_count = ARRAY_SIZE( info );
    memset( info, 0, sizeof(info) );
    ret = p( FAMILY_NAME, 1, names, &names_len, info, &info_count, NULL );
    ok( ret == ERROR_SUCCESS, "fill ret %ld\n", ret );
    ok( info_count == 1, "fill count %u\n", info_count );
    ok( !wcscmp( names, FULL_NAME ), "fill names %s\n", debugstr_w( names ) );
    ok( info[0].packageFullName && !wcscmp( info[0].packageFullName, FULL_NAME ),
        "fill full name %s\n", debugstr_w( info[0].packageFullName ) );
    ok( info[0].path && !wcscmp( info[0].path, PKG_PATH ), "fill path %s\n", debugstr_w( info[0].path ) );

    /* a family that is not installed resolves to nothing, not an error */
    names_len = ARRAY_SIZE( names );
    info_count = ARRAY_SIZE( info );
    ret = p( L"NotExist_8wekyb3d8bbwe", 1, names, &names_len, info, &info_count, NULL );
    ok( ret == ERROR_SUCCESS && info_count == 0, "absent ret %ld count %u\n", ret, info_count );
}

static void test_close_state( void )
{
    close_state_fn p = (void *)kb_export( "CloseState" );

    ok( p != NULL, "CloseState not exported\n" );
    if (!p) return;
    ok( p( (void *)1 ) == ERROR_SUCCESS, "CloseState returned an error\n" );
}

/* FlsGetValue2 is the callback-free reader of the same FLS slot FlsGetValue
 * reads; msedge.dll 136 looks it up in kernelbase.dll directly. */
static void test_fls_get_value2( void )
{
    fls_get2_fn get2 = (void *)kb_export( "FlsGetValue2" );
    DWORD index;

    ok( get2 != NULL, "FlsGetValue2 not exported\n" );
    if (!get2) return;

    ok( get2( 0 ) == NULL, "reserved index returned %p\n", get2( 0 ) );

    index = FlsAlloc( NULL );
    ok( index != FLS_OUT_OF_INDEXES, "FlsAlloc failed\n" );
    if (index == FLS_OUT_OF_INDEXES) return;

    ok( get2( index ) == NULL, "fresh slot returned %p\n", get2( index ) );
    ok( FlsSetValue( index, (void *)0x1234 ), "FlsSetValue failed\n" );
    ok( get2( index ) == (void *)0x1234, "slot value %p\n", get2( index ) );
    ok( get2( index ) == FlsGetValue( index ), "value2 %p value %p\n", get2( index ), FlsGetValue( index ) );

    ok( FlsSetValue( index, NULL ), "clear FlsSetValue failed\n" );
    ok( get2( index ) == NULL, "cleared slot returned %p\n", get2( index ) );
    ok( FlsFree( index ), "FlsFree failed\n" );
}

/* The identity OpenPackageInfoByFullName hands back has to be the one
 * GetCurrentPackageInfo builds for the running package. */
static void check_info_against_current( const char *name, const PACKAGE_INFO *info )
{
    BYTE buffer[8192];
    PACKAGE_INFO *ref = (PACKAGE_INFO *)buffer;
    UINT32 size = sizeof( buffer ), count = 0;
    LONG ret = GetCurrentPackageInfo( 0, &size, buffer, &count );

    ok( ret == ERROR_SUCCESS && count == 1, "%s reference ret %ld count %u\n", name, ret, count );
    if (ret != ERROR_SUCCESS || count != 1) return;

    ok( info->reserved == ref->reserved, "%s reserved %u\n", name, info->reserved );
    ok( info->flags == ref->flags, "%s flags %#x\n", name, info->flags );
    ok( info->path && !wcscmp( info->path, ref->path ), "%s path %s\n", name, debugstr_w( info->path ) );
    ok( info->packageFullName && !wcscmp( info->packageFullName, ref->packageFullName ),
        "%s full name %s\n", name, debugstr_w( info->packageFullName ) );
    ok( info->packageFamilyName && !wcscmp( info->packageFamilyName, ref->packageFamilyName ),
        "%s family %s\n", name, debugstr_w( info->packageFamilyName ) );
    ok( info->packageId.processorArchitecture == ref->packageId.processorArchitecture,
        "%s arch %#x\n", name, info->packageId.processorArchitecture );
    ok( info->packageId.version.Version == ref->packageId.version.Version,
        "%s version %#llx\n", name, info->packageId.version.Version );
    ok( info->packageId.name && !wcscmp( info->packageId.name, ref->packageId.name ),
        "%s id name %s\n", name, debugstr_w( info->packageId.name ) );
    ok( info->packageId.publisherId && !wcscmp( info->packageId.publisherId, ref->packageId.publisherId ),
        "%s publisher id %s\n", name, debugstr_w( info->packageId.publisherId ) );
    ok( info->packageId.resourceId && !wcscmp( info->packageId.resourceId, ref->packageId.resourceId ),
        "%s resource id %s\n", name, debugstr_w( info->packageId.resourceId ) );
    ok( info->packageFullName && !wcscmp( info->packageFullName, FULL_NAME ),
        "%s full name is not the test package %s\n", name, debugstr_w( info->packageFullName ) );
}

/*
 * Documented return values of OpenPackageInfoByFullName for a name we have no
 * identity for, taken from the APPMODEL codes in include/winerror.h:3387-3389:
 * a name that does not parse as a package full name reports the identity-corrupt
 * code, a well-formed name of another package the no-package code.
 */
#define HR_CORRUPT_NAME   HRESULT_FROM_WIN32( APPMODEL_ERROR_PACKAGE_IDENTITY_CORRUPT )
#define HR_NO_PACKAGE     HRESULT_FROM_WIN32( APPMODEL_ERROR_NO_PACKAGE )

static void test_open_package_info_by_full_name( void )
{
    open_info_fn open = (void *)kb_export( "OpenPackageInfoByFullName" );
    close_info_fn close = (void *)kb_export( "ClosePackageInfo" );
    PACKAGE_INFO *info = (PACKAGE_INFO *)0x1;
    LONG ret;

    ok( open != NULL, "OpenPackageInfoByFullName not exported\n" );
    if (!open) return;

    info = NULL;
    ret = open( FULL_NAME, 0, &info );
    ok( ret == S_OK && info != NULL, "open ret %#lx info %p\n", ret, info );
    if (ret == S_OK && info)
    {
        check_info_against_current( "open", info );
        if (close) ok( close( info ) == S_OK, "close returned an error\n" );
    }

    info = NULL;
    ret = open( L"garbage", 0, &info );
    ok( ret == HR_CORRUPT_NAME && !info, "bogus name ret %#lx info %p\n", ret, info );

    info = NULL;
    ret = open( L"NotExist_1.2.3.4_x64__8wekyb3d8bbwe", 0, &info );
    ok( ret == HR_NO_PACKAGE && !info, "absent package ret %#lx info %p\n", ret, info );

    ok( open( NULL, 0, &info ) == E_INVALIDARG, "null name not rejected\n" );
    ok( open( FULL_NAME, 0, NULL ) == E_INVALIDARG, "null out not rejected\n" );

    if (close) ok( close( NULL ) == E_INVALIDARG, "close of null not rejected\n" );
}

/* The per-user entry opens the same registration for the prefix's one user:
 * the block it hands back is the one OpenPackageInfoByFullName builds. */
static void test_open_package_info_for_user( void )
{
    open_info_for_user_fn open = (void *)kb_export( "OpenPackageInfoByFullNameForUser" );
    close_info_fn close = (void *)kb_export( "ClosePackageInfo" );
    PACKAGE_INFO *info = (PACKAGE_INFO *)0x1;
    LONG ret;

    ok( open != NULL, "OpenPackageInfoByFullNameForUser not exported\n" );
    if (!open) return;

    info = NULL;
    ret = open( FULL_NAME, L"S-1-5-21-0", 0, &info );
    ok( ret == S_OK && info, "open for user ret %#lx info %p\n", ret, info );
    if (ret == S_OK && info)
    {
        check_info_against_current( "open-for-user", info );
        if (close) ok( close( info ) == S_OK, "close for user returned an error\n" );
    }

    info = NULL;
    ret = open( L"garbage", L"S-1-5-21-0", 0, &info );
    ok( ret == HR_CORRUPT_NAME && !info, "for-user bogus name ret %#lx info %p\n", ret, info );

    info = NULL;
    ret = open( L"NotExist_1.2.3.4_x64__8wekyb3d8bbwe", L"S-1-5-21-0", 0, &info );
    ok( ret == HR_NO_PACKAGE && !info, "for-user absent package ret %#lx info %p\n", ret, info );

    info = NULL;
    ret = open( NULL, NULL, 0, &info );
    ok( ret == E_INVALIDARG && !info, "null name ret %#lx info %p\n", ret, info );
    ok( open( FULL_NAME, NULL, 0, NULL ) == E_INVALIDARG, "null out not rejected\n" );
}

/*
 * Registry layer: package registration seeded in
 * <root>\Software\Microsoft\Windows NT\CurrentVersion\AppModel -- Exes\<image>
 * names the package an image runs as, Identity is the fallback, Packages\
 * <FullName> is the deployment view.
 */
#define REG_PKG_PATH PKG_PATH L"\\reg"
#define REG_FW_NAME  L"WineWpTest_9.9.9.9_x64__8wekyb3d8bbwe"
#define REG_FW_PATH  PKG_PATH L"\\fw"
/* a deployment that records only the installer's root, no PackagePath */
#define REG_ROOT_NAME L"WineWpTestRoot_5.5.5.5_x64__8wekyb3d8bbwe"
#define REG_ROOT_PATH PKG_PATH L"\\root"

typedef LONG (WINAPI *family_from_full_fn)( const WCHAR *full, UINT32 *len, WCHAR *family );
typedef LONG (WINAPI *get_by_family_fn)( const WCHAR *family, UINT32 *count, WCHAR *full_names,
                                         UINT32 *buffer_len, WCHAR *buffer );
typedef LONG (WINAPI *pkg_full_name_fn)( HANDLE process, UINT32 *len, WCHAR *name );
typedef LONG (WINAPI *aumid_fn)( UINT32 *len, WCHAR *id );
typedef LONG (WINAPI *packages_for_user_fn)( const WCHAR *user, const WCHAR *family, UINT32 *count, WCHAR **buffer );
typedef LONG (WINAPI *packages_for_user_types_fn)( const WCHAR *user, const WCHAR *family, UINT32 path_type,
                                                   UINT32 types, UINT32 *count, WCHAR **buffer, UINT32 *buffer_len );
typedef LONG (WINAPI *family_for_user_fn)( const WCHAR *user, HANDLE process, UINT32 *len, WCHAR *family );

static void set_test_registry( void )
{
    WCHAR subkey[512], value[512];
    HKEY hkey;

    if (!set_test_exe_reg( REG_PKG_PATH )) return;

    /* a registered framework package of the test family */
    lstrcpyW( subkey, REG_APPMODEL L"\\Packages\\" REG_FW_NAME );
    if (RegCreateKeyExW( HKEY_CURRENT_USER, subkey, 0, NULL, 0, KEY_WRITE, NULL, &hkey, NULL ) == ERROR_SUCCESS)
    {
        DWORD framework = 1;
        lstrcpyW( value, REG_FW_PATH );
        RegSetValueExW( hkey, L"PackagePath", 0, REG_SZ, (const BYTE *)value, (lstrlenW( value ) + 1) * sizeof(WCHAR) );
        RegSetValueExW( hkey, L"Framework", 0, REG_DWORD, (const BYTE *)&framework, sizeof(framework) );
        RegCloseKey( hkey );
    }

    /* a deployed package whose only recorded path is the install root */
    lstrcpyW( subkey, REG_APPMODEL L"\\Packages\\" REG_ROOT_NAME );
    if (RegCreateKeyExW( HKEY_CURRENT_USER, subkey, 0, NULL, 0, KEY_WRITE, NULL, &hkey, NULL ) == ERROR_SUCCESS)
    {
        lstrcpyW( value, REG_ROOT_PATH );
        RegSetValueExW( hkey, L"PackageRootPath", 0, REG_SZ, (const BYTE *)value, (lstrlenW( value ) + 1) * sizeof(WCHAR) );
        RegCloseKey( hkey );
    }
}

static void clear_test_registry( void )
{
    clear_test_exe_reg();
    RegDeleteTreeW( HKEY_CURRENT_USER, REG_APPMODEL L"\\Packages\\" REG_FW_NAME );
    RegDeleteTreeW( HKEY_CURRENT_USER, REG_APPMODEL L"\\Packages\\" REG_ROOT_NAME );
}

static void check_for_user( const char *name );

static void check_from_registry( const char *name, const WCHAR *pkg_path )
{
    family_from_full_fn family_from_full = (void *)kb_export( "PackageFamilyNameFromFullName" );
    pkg_full_name_fn get_full_name = (void *)kb_export( "GetPackageFullName" );
    get_by_family_fn get_by_family = (void *)kb_export( "GetPackagesByPackageFamily" );
    aumid_fn get_aumid = (void *)kb_export( "GetCurrentApplicationUserModelId" );
    WCHAR buf[256], fam[256], names[512];
    UINT32 len, count, buffer_len;
    LONG ret;

    /* full name: from the Exes registration, not a stub default */
    len = 0;
    ret = GetCurrentPackageFullName( &len, NULL );
    ok( ret == ERROR_INSUFFICIENT_BUFFER && len == lstrlenW( FULL_NAME ) + 1,
        "%s full-name query ret %ld len %u\n", name, ret, len );
    len = ARRAY_SIZE(buf);
    ret = GetCurrentPackageFullName( &len, buf );
    ok( ret == ERROR_SUCCESS && !wcscmp( buf, FULL_NAME ), "%s full-name fill ret %ld name %s\n",
        name, ret, debugstr_w( buf ) );

    /* family: not seeded, derived from the full name */
    len = ARRAY_SIZE(buf);
    ret = GetCurrentPackageFamilyName( &len, buf );
    ok( ret == ERROR_SUCCESS && !wcscmp( buf, FAMILY_NAME ), "%s family ret %ld name %s\n",
        name, ret, debugstr_w( buf ) );
    if (family_from_full)
    {
        len = ARRAY_SIZE(fam);
        ret = family_from_full( FULL_NAME, &len, fam );
        ok( ret == ERROR_SUCCESS && !wcscmp( fam, FAMILY_NAME ), "%s derive ret %ld fam %s\n",
            name, ret, debugstr_w( fam ) );
    }

    /* path: the registered PackagePath */
    len = ARRAY_SIZE(buf);
    ret = GetCurrentPackagePath( &len, buf );
    ok( ret == ERROR_SUCCESS && !wcscmp( buf, pkg_path ), "%s path ret %ld path %s\n",
        name, ret, debugstr_w( buf ) );

    /* AUMID: seeded value */
    if (get_aumid)
    {
        len = ARRAY_SIZE(buf);
        ret = get_aumid( &len, buf );
        ok( ret == ERROR_SUCCESS && !wcscmp( buf, FAMILY_NAME L"!App" ), "%s aumid ret %ld id %s\n",
            name, ret, debugstr_w( buf ) );
    }

    /* GetPackageFullName for this very process answers the identity */
    if (get_full_name)
    {
        len = ARRAY_SIZE(buf);
        ret = get_full_name( GetCurrentProcess(), &len, buf );
        ok( ret == ERROR_SUCCESS && !wcscmp( buf, FULL_NAME ), "%s self ret %ld name %s\n",
            name, ret, debugstr_w( buf ) );
    }

    /* the family enumeration covers the registered framework, not only the
     * running package: two entries in FAMILY_NAME */
    if (get_by_family)
    {
        count = 0;
        buffer_len = ARRAY_SIZE(names);
        ret = get_by_family( FAMILY_NAME, &count, NULL, &buffer_len, NULL );
        ok( ret == ERROR_INSUFFICIENT_BUFFER && count == 2,
            "%s enum query ret %ld count %u len %u\n", name, ret, count, buffer_len );
        count = 2;
        buffer_len = ARRAY_SIZE(names);
        ret = get_by_family( FAMILY_NAME, &count, names, &buffer_len, NULL );
        ok( ret == ERROR_SUCCESS && count == 2, "%s enum fill ret %ld count %u\n", name, ret, count, buffer_len );
        ok( !wcsncmp( names, FULL_NAME, lstrlenW( FULL_NAME ) ), "%s enum names %s\n", name, debugstr_w( names ) );
        count = 0;
        buffer_len = 0;
        ret = get_by_family( L"NotExist_8wekyb3d8bbwe", &count, NULL, &buffer_len, NULL );
        ok( ret == ERROR_SUCCESS && count == 0, "%s absent family ret %ld count %u\n", name, ret, count, buffer_len );
    }

    /* OpenPackageInfoByFullName opens the registered set by name: every entry's
     * identity and path come from the deployment, PackageRootPath standing in
     * for a package that records no PackagePath */
    {
        open_info_fn open = (void *)kb_export( "OpenPackageInfoByFullName" );
        close_info_fn close = (void *)kb_export( "ClosePackageInfo" );
        PACKAGE_INFO *info = NULL;

        if (!open) ok( 0, "%s: OpenPackageInfoByFullName not exported\n", name );
        else
        {
            ret = open( FULL_NAME, 0, &info );
            ok( ret == S_OK && info, "%s open running ret %#lx info %p\n", name, ret, info );
            if (ret == S_OK && info)
            {
                ok( info->path && !wcscmp( info->path, pkg_path ), "%s open running path %s\n",
                    name, debugstr_w( info->path ) );
                if (close) ok( close( info ) == S_OK, "%s open running close\n", name );
            }
            info = NULL;
            ret = open( REG_FW_NAME, 0, &info );
            ok( ret == S_OK && info, "%s open framework ret %#lx info %p\n", name, ret, info );
            if (ret == S_OK && info)
            {
                ok( info->packageFullName && !wcscmp( info->packageFullName, REG_FW_NAME ),
                    "%s open framework name %s\n", name, debugstr_w( info->packageFullName ) );
                ok( info->path && !wcscmp( info->path, REG_FW_PATH ), "%s open framework path %s\n",
                    name, debugstr_w( info->path ) );
                ok( info->packageFamilyName && !wcscmp( info->packageFamilyName, FAMILY_NAME ),
                    "%s open framework family %s\n", name, debugstr_w( info->packageFamilyName ) );
                if (close) ok( close( info ) == S_OK, "%s open framework close\n", name );
            }
            info = NULL;
            ret = open( REG_ROOT_NAME, 0, &info );
            ok( ret == S_OK && info, "%s open root-only ret %#lx info %p\n", name, ret, info );
            if (ret == S_OK && info)
            {
                ok( info->path && !wcscmp( info->path, REG_ROOT_PATH ), "%s open root path %s\n",
                    name, debugstr_w( info->path ) );
                if (close) ok( close( info ) == S_OK, "%s open root close\n", name );
            }
        }
    }

    check_for_user( name );
}

/* The per-user deployment view: the same registration, seen as the packages of
 * the prefix's one user. The block GetPackagesForUser hands back is one
 * LocalAlloc'd run of consecutive NUL-terminated names, released with LocalFree. */
static void check_for_user( const char *name )
{
    packages_for_user_fn get_for_user = (void *)kb_export( "GetPackagesForUser" );
    packages_for_user_types_fn get_with_types = (void *)kb_export( "GetPackagesForUserWithPackageTypes" );
    family_for_user_fn get_family = (void *)kb_export( "GetPackageFamilyNameForUser" );
    WCHAR buf[256], *block = (WCHAR *)0x1;
    UINT32 count, len;
    LONG ret;

    if (!get_for_user)
    {
        ok( 0, "GetPackagesForUser not exported\n" );
        return;
    }

    /* the family of this process, for the prefix's user */
    if (get_family)
    {
        len = ARRAY_SIZE( buf );
        ret = get_family( L"S-1-5-21-0", GetCurrentProcess(), &len, buf );
        ok( ret == ERROR_SUCCESS && !wcscmp( buf, FAMILY_NAME ), "%s family-for-user ret %ld name %s\n",
            name, ret, debugstr_w( buf ) );
    }

    /* the family's packages: the running package + the registered framework */
    count = 0;
    block = NULL;
    ret = get_for_user( NULL, FAMILY_NAME, &count, &block );
    ok( ret == ERROR_SUCCESS && count == 2, "%s for-user ret %ld count %u\n", name, ret, count );
    ok( block != NULL, "%s for-user block %p\n", name, block );
    if (ret == ERROR_SUCCESS && count == 2 && block)
    {
        ok( !wcscmp( block, FULL_NAME ), "%s for-user [0] %s\n", name, debugstr_w( block ) );
        ok( !wcscmp( block + wcslen( block ) + 1, REG_FW_NAME ), "%s for-user [1] %s\n",
            name, debugstr_w( block + wcslen( block ) + 1 ) );
    }
    LocalFree( block );

    if (!get_with_types)
    {
        ok( 0, "GetPackagesForUserWithPackageTypes not exported\n" );
        return;
    }

    /* framework packages only */
    count = 0;
    block = NULL;
    len = 0;
    ret = get_with_types( NULL, FAMILY_NAME, 0 /* APPLICATION_PACKAGE_PATH */, 2 /* FRAMEWORK */,
                          &count, &block, &len );
    ok( ret == ERROR_SUCCESS && count == 1, "%s framework-only ret %ld count %u\n", name, ret, count );
    ok( block && !wcscmp( block, REG_FW_NAME ), "%s framework-only name %s\n", name, debugstr_w( block ) );
    ok( len == lstrlenW( REG_FW_NAME ) + 1, "%s framework-only len %u\n", name, len );
    LocalFree( block );

    /* app packages only */
    count = 0;
    block = NULL;
    len = 0;
    ret = get_with_types( NULL, FAMILY_NAME, 0, 1 /* PACKAGE */, &count, &block, &len );
    ok( ret == ERROR_SUCCESS && count == 1, "%s app-only ret %ld count %u\n", name, ret, count );
    ok( block && !wcscmp( block, FULL_NAME ), "%s app-only name %s\n", name, debugstr_w( block ) );
    LocalFree( block );

    /* both types (0) is the unfiltered set */
    count = 0;
    block = NULL;
    ret = get_with_types( NULL, FAMILY_NAME, 0, 0, &count, &block, &len );
    ok( ret == ERROR_SUCCESS && count == 2 && len == (lstrlenW( FULL_NAME ) + 1 + lstrlenW( REG_FW_NAME ) + 1),
        "%s both ret %ld count %u len %u\n", name, ret, count, len );
    LocalFree( block );

    /* a family that is not deployed resolves to nothing, not an error */
    count = 0xdead;
    block = (WCHAR *)0x1;
    ret = get_for_user( NULL, L"NotExist_8wekyb3d8bbwe", &count, &block );
    ok( ret == ERROR_SUCCESS && count == 0 && !block, "%s absent family ret %ld count %u block %p\n",
        name, ret, count, block );

    ok( get_for_user( NULL, FAMILY_NAME, NULL, &block ) == ERROR_INVALID_PARAMETER,
        "%s null count not rejected\n", name );

    /* the per-user open answers the same registration: the framework's block
     * with its recorded path, for the prefix's one user */
    {
        open_info_for_user_fn open_for_user = (void *)kb_export( "OpenPackageInfoByFullNameForUser" );
        close_info_fn close = (void *)kb_export( "ClosePackageInfo" );
        PACKAGE_INFO *info = (PACKAGE_INFO *)0x1;

        if (!open_for_user) ok( 0, "%s: OpenPackageInfoByFullNameForUser not exported\n", name );
        else
        {
            ret = open_for_user( REG_FW_NAME, L"S-1-5-21-0", 0, &info );
            ok( ret == S_OK && info, "%s open-for-user ret %#lx info %p\n", name, ret, info );
            if (ret == S_OK && info)
            {
                ok( info->packageFullName && !wcscmp( info->packageFullName, REG_FW_NAME ),
                    "%s open-for-user name %s\n", name, debugstr_w( info->packageFullName ) );
                ok( info->path && !wcscmp( info->path, REG_FW_PATH ), "%s open-for-user path %s\n",
                    name, debugstr_w( info->path ) );
                if (close) ok( close( info ) == S_OK, "%s open-for-user close\n", name );
            }
        }
    }
}

static void test_package_registry( void )
{
    set_test_registry();
    check_from_registry( "registry", REG_PKG_PATH );
    clear_test_registry();
}

/* The package-graph reader must split a ';'-joined Dependencies component
 * (the `wine reg add` import path stores the raw /d string as ONE multi-sz
 * component) into individual package full names — the native dxaml package
 * graph walk treats any other error than SUCCESS / NO_PACKAGE /
 * INSUFFICIENT_BUFFER as fatal. */
static void test_package_info_deps_semisplit( void )
{
    static const WCHAR *deps[] =
    {
        L"WineWpTestFw1_2.0.0.0_x64__8wekyb3d8bbwe",
        L"WineWpTestFw2_3.0.0.0_x64__8wekyb3d8bbwe",
    };
    WCHAR joined[256], subkey[512], pkg_key[512];
    HKEY hkey;
    BYTE buffer[8192];
    UINT32 size, count = 0xdead, i;
    LONG ret;
    int found = 0;

    /* one REG_MULTI_SZ component carrying both full names ';'-joined */
    lstrcpyW( joined, deps[0] );
    lstrcatW( joined, L";" );
    lstrcatW( joined, deps[1] );
    joined[lstrlenW( joined ) + 1] = 0; /* the multi-sz list terminator */

    lstrcpyW( pkg_key, REG_APPMODEL L"\\Packages\\" FULL_NAME );
    if (RegCreateKeyExW( HKEY_CURRENT_USER, pkg_key, 0, NULL, 0, KEY_WRITE, NULL, &hkey, NULL ))
    {
        win_skip( "cannot create the test package key\n" );
        return;
    }
    RegSetValueExW( hkey, L"Dependencies", 0, REG_MULTI_SZ, (const BYTE *)joined,
                    (lstrlenW( joined ) + 2) * sizeof(WCHAR) );
    RegCloseKey( hkey );

    size = sizeof( buffer );
    ret = GetCurrentPackageInfo( 0, &size, buffer, &count );
    ok( ret == ERROR_SUCCESS, "semisplit graph ret %ld\n", ret );
    ok( count == 1 + ARRAY_SIZE( deps ), "semisplit graph count %u\n", count );

    if (ret == ERROR_SUCCESS)
    {
        PACKAGE_INFO *info = (PACKAGE_INFO *)buffer;
        for (i = 0; i < count; i++)
        {
            UINT32 j;
            for (j = 0; j < ARRAY_SIZE( deps ); j++)
                if (info[i].packageFullName && !wcscmp( info[i].packageFullName, deps[j] ))
                {
                    found++;
                    break;
                }
        }
    }
    ok( found == ARRAY_SIZE( deps ), "semisplit graph deps found %d\n", found );

    RegDeleteTreeW( HKEY_CURRENT_USER, pkg_key );
}

static void test_get_package_application_ids( void )
{
    app_ids_fn f = (void *)kb_export( "GetPackageApplicationIds" );
    HANDLE packages = NULL;
    UINT32 count = 0xdead;
    GUID type;
    LONG ret;

    ok( f != NULL, "GetPackageApplicationIds not exported\n" );
    if (!f) return;

    memset( &type, 0, sizeof(type) );

    /* query: the count of packages in our own family, without an array */
    ret = f( FAMILY_NAME, type, &count, NULL );
    ok( ret == ERROR_SUCCESS && count >= 1, "query ret %#lx count %u\n", ret, count );

    /* fill: one HPKG per package in the family */
    count = 0;
    packages = NULL;
    ret = f( FAMILY_NAME, type, &count, &packages );
    ok( ret == ERROR_SUCCESS, "fill ret %#lx\n", ret );
    ok( count >= 1, "fill count %u\n", count );
    ok( packages != NULL, "fill array %p\n", packages );

    /* a family that is not ours resolves to nothing */
    count = 0xdead;
    ret = f( L"NotExist_8wekyb3d8bbwe", type, &count, NULL );
    ok( ret == ERROR_SUCCESS && count == 0, "absent family ret %#lx count %u\n", ret, count );

    ok( f( NULL, type, &count, NULL ) == E_INVALIDARG, "null family not rejected\n" );
    ok( f( FAMILY_NAME, type, NULL, NULL ) == E_INVALIDARG, "null count not rejected\n" );
}

static void test_package_name_parsers(void)
{
    typedef LONG (WINAPI *id_from_full_fn)( const WCHAR *full_name, UINT32 flags, UINT32 *buffer_length, BYTE *buffer );
    id_from_full_fn id_from_full = (void *)kb_export( "PackageIdFromFullName" );
    family_from_full_fn family_from_full = (void *)kb_export( "PackageFamilyNameFromFullName" );
    static const WCHAR res_full[] = L"WineResTest_1.2.10.0_x64_resid_8wekyb3d8bbwe";
    static const WCHAR no_dot[] = L"WineWpTest_1.2.3_x64__8wekyb3d8bbwe";
    static const WCHAR short_pub[] = L"WineWpTest_1.2.3.4_x64__short";
    static const WCHAR few_sep[] = L"WineWpTest_1.2.3.4_x64_8wekyb3d8bbwe";
    BYTE buf[1024];
    PACKAGE_ID *id = (PACKAGE_ID *)buf;
    WCHAR fam[128], small[4];
    UINT32 len, flen;
    LONG ret;

    ok( id_from_full != NULL, "PackageIdFromFullName unavailable\n" );
    ok( family_from_full != NULL, "PackageFamilyNameFromFullName unavailable\n" );
    if (!id_from_full || !family_from_full) return;

    memset( buf, 0xCC, sizeof(buf) );
    len = sizeof(buf);
    ret = id_from_full( FULL_NAME, 0, &len, buf );
    ok( ret == ERROR_SUCCESS, "PackageIdFromFullName ret %ld\n", ret );
    if (ret == ERROR_SUCCESS)
    {
        ok( id->version.Major == 1 && id->version.Minor == 2 && id->version.Build == 3 && id->version.Revision == 4,
            "version %u.%u.%u.%u\n", id->version.Major, id->version.Minor, id->version.Build, id->version.Revision );
        ok( id->processorArchitecture == PROCESSOR_ARCHITECTURE_AMD64, "arch %#x\n", id->processorArchitecture );
        ok( id->name && !wcscmp( id->name, L"WineWpTest" ), "name %s\n", debugstr_w( id->name ) );
        ok( id->resourceId && !id->resourceId[0], "resourceId %s\n", debugstr_w( id->resourceId ) );
        ok( id->publisherId && !wcscmp( id->publisherId, L"8wekyb3d8bbwe" ), "publisherId %s\n", debugstr_w( id->publisherId ) );
    }

    memset( buf, 0xCC, sizeof(buf) );
    len = sizeof(buf);
    ret = id_from_full( res_full, 0, &len, buf );
    ok( ret == ERROR_SUCCESS, "PackageIdFromFullName(resource) ret %ld\n", ret );
    if (ret == ERROR_SUCCESS)
    {
        ok( id->version.Build == 10, "resource version build %u\n", id->version.Build );
        ok( id->name && !wcscmp( id->name, L"WineResTest" ), "name %s\n", debugstr_w( id->name ) );
        ok( id->resourceId && !wcscmp( id->resourceId, L"resid" ), "resourceId %s\n", debugstr_w( id->resourceId ) );
    }

    len = ARRAY_SIZE(fam);
    ret = family_from_full( FULL_NAME, &len, fam );
    ok( ret == ERROR_SUCCESS && !wcscmp( fam, FAMILY_NAME ), "family ret %ld fam %s\n", ret, debugstr_w( fam ) );
    ok( len == lstrlenW( FAMILY_NAME ) + 1, "family len %u\n", len );

    len = ARRAY_SIZE(fam);
    ret = family_from_full( res_full, &len, fam );
    ok( ret == ERROR_SUCCESS && !wcscmp( fam, L"WineResTest_8wekyb3d8bbwe" ),
        "resource family ret %ld fam %s\n", ret, debugstr_w( fam ) );

    len = 0;
    ret = id_from_full( FULL_NAME, 0, &len, NULL );
    ok( ret == ERROR_INSUFFICIENT_BUFFER && len > sizeof(*id), "id size query ret %ld len %u\n", ret, len );

    flen = ARRAY_SIZE(small);
    ret = family_from_full( FULL_NAME, &flen, small );
    ok( ret == ERROR_INSUFFICIENT_BUFFER && flen == lstrlenW( FAMILY_NAME ) + 1,
        "family size query ret %ld len %u\n", ret, flen );

    len = sizeof(buf);
    ok( id_from_full( L"WineWpTest", 0, &len, buf ) == ERROR_INVALID_PARAMETER, "missing separators accepted\n" );
    len = sizeof(buf);
    ok( id_from_full( no_dot, 0, &len, buf ) == ERROR_INVALID_PARAMETER, "missing version dot accepted\n" );
    len = sizeof(buf);
    ok( id_from_full( short_pub, 0, &len, buf ) == ERROR_INVALID_PARAMETER, "short publisher accepted\n" );
    len = sizeof(fam);
    ok( family_from_full( few_sep, &len, fam ) == ERROR_INVALID_PARAMETER, "short family name accepted\n" );
}

static void test_manifest_xml_parser(void)
{
    typedef BOOL (WINAPI *parse_fn)( const WCHAR *xml, const WCHAR *exe, WCHAR *out, DWORD cch );
    static const WCHAR manifest1[] =
        L"<?xml version=\"1.0\" encoding=\"utf-8\"?>\r\n"
        L"<Package xmlns=\"http://schemas.microsoft.com/appx/manifest/foundation/windows10\">\r\n"
        L"  <Identity Name=\"Test.Pkg\" Publisher=\"CN=Test\" Version=\"1.2.3.4\" "
        L"ProcessorArchitecture=\"x64\" ResourceId=\"res\" />\r\n"
        L"  <mp:PhoneIdentity PhoneProductId=\"00000000-0000-0000-0000-000000000000\" />\r\n"
        L"  <Applications>\r\n"
        L"    <Application Id=\"App1\" Executable=\"bin\\Other.exe\" />\r\n"
        L"    <Application Id=\"App2\" Executable=\"dir\\\\MyApp.exe\" />\r\n"
        L"    <Application Id='App3' Executable='MyApp.exe' />\r\n"
        L"  </Applications>\r\n"
        L"  <Dependencies>\r\n"
        L"    <PackageDependency Name=\"Microsoft.UI.Xaml\" MinVersion=\"2.0.0.0\" Publisher=\"CN=Microsoft\" />\r\n"
        L"    <PackageDependency MinVersion=\"9.9.9.9\" Publisher=\"CN=Skip\" />\r\n"
        L"    <PackageDependency Name='Second.Dep' MinVersion='1.0' Publisher='CN=Two' />\r\n"
        L"  </Dependencies>\r\n"
        L"</Package>\r\n";
    static const WCHAR manifest2[] =
        L"<Package><Identity Name=\"A\" Version=\"1.0\" />"
        L"<Application Id=\"Only\" Executable=\"other.exe\"/>"
        L"<PackageDependency Name=\"Late.Dep\" MinVersion=\"5.0\" Publisher=\"CN=X\" />"
        L"</Package>";
    static const WCHAR manifest3[] = L"<Package><NotIdentity Name=\"No\"/></Package>";
    parse_fn parse = (void *)kb_export( "WINE_kernelbase_test_manifest_parse" );
    WCHAR out[2048];

    ok( parse != NULL, "manifest parser hook unavailable\n" );
    if (!parse) return;

    ok( parse( manifest1, L"MyApp.exe", out, ARRAY_SIZE(out) ),
        "parse manifest1 failed\n" );
    ok( !wcscmp( out, L"id=Test.Pkg|pub=CN=Test|ver=1.2.3.4|arch=x64|res=res|app=App2|"
                      L"deps=|Microsoft.UI.Xaml,2.0.0.0,CN=Microsoft|Second.Dep,1.0,CN=Two" ),
        "manifest1 got %s\n", debugstr_w( out ) );

    ok( parse( manifest2, L"MyApp.exe", out, ARRAY_SIZE(out) ),
        "parse manifest2 failed\n" );
    ok( !wcscmp( out, L"id=A|pub=|ver=1.0|arch=neutral|res=|app=Only|deps=|Late.Dep,5.0,CN=X" ),
        "manifest2 got %s\n", debugstr_w( out ) );

    ok( parse( manifest3, L"MyApp.exe", out, ARRAY_SIZE(out) ),
        "parse manifest3 failed\n" );
    ok( !wcscmp( out, L"id=|pub=|ver=|arch=neutral|res=|app=App|deps=" ),
        "manifest3 got %s\n", debugstr_w( out ) );
}

START_TEST( package )
{
    test_manifest_xml_parser();
    test_package_name_parsers();
    if (set_test_exe_reg( PKG_PATH ))
    {
        test_v1_baseline();
        test_package_path2();
        test_package_info_v2_v3();
        test_package_contexts();
        test_find_packages_by_family();
        test_close_state();
        test_fls_get_value2();
        test_open_package_info_by_full_name();
        test_open_package_info_for_user();
        test_get_package_application_ids();
        test_package_info_deps_semisplit();
        clear_test_exe_reg();
    }
    test_package_registry();
}
