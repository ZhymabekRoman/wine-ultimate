/* WinRT Windows.UI.Xaml app identity: AppModel package identity,
 * AppxManifest.xml DisplayName / PRI resource resolution, window icons,
 * app capability probing and the IXamlMetadataProvider face.
 *
 * Copyright (C) 2026 Wine project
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
#include "app_private.h"
#include "uwp_abi_vtbls.h"
#include "weakreference.h"
#include "wine/exception.h"
#include "windows.applicationmodel.activation.h"
#include "appmodel.h"
#define WINRT_PRI_DECLS_ONLY
#include "wine/winrt_pri.h"
#include "wincodec.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static HRESULT WINAPI app_meta_GetXamlType( void *iface, TypeName type_name, void **out )
{
    return xaml_metadata_cache_get_type_hstring( type_name.Name, out );
}
static HRESULT WINAPI app_meta_GetXamlTypeByFullName( void *iface, HSTRING name, void **out )
{
    return xaml_metadata_cache_get_type_hstring( name, out );
}
static HRESULT WINAPI app_meta_GetXmlnsDefinitions( void *iface, ULONG *count, void ***out )
{ if (count) *count = 0; if (out) *out = NULL; return S_OK; }

/* Table-driven IID dispatch (wine/winrt_object.h).  The provider face lives
 * in arbitrary host objects (application's static app_meta_provider_obj and
 * embedded metadata_provider_iface), so the fixed singleton control block is
 * stack-local with slot 0 at the arriving interface pointer. */
static const struct winrt_flat_face_entry app_meta_faces[] =
{
    { &IID_IXamlMetadataProvider_UWP, 0 },
    { &IID_IXamlMetadataProvider_WinUI, 0 },
};
static const GUID *const app_meta_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
};
static const struct winrt_type app_meta_type =
{
    "Windows.UI.Xaml.Markup.IXamlMetadataProvider",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,   /* activate */
    NULL,   /* destroy: fixed provider face, never freed */
    app_meta_reject_iids,
    ARRAY_SIZE( app_meta_reject_iids ),
    app_meta_faces,
    ARRAY_SIZE( app_meta_faces ),
};

static HRESULT WINAPI app_meta_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winrt_obj core;

    winrt_obj_init_flat_refs( &core, &app_meta_type, iface, 1 );
    return winrt_obj_qi( &core, iface, iid, out );
}
static ULONG WINAPI app_meta_AddRef( void *iface ) { return 2; }
static ULONG WINAPI app_meta_Release( void *iface ) { return 1; }
static HRESULT WINAPI app_meta_GetIids( void *iface, ULONG *count, IID **iids )
{ if (count) *count = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI app_meta_GetRuntimeClassName( void *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.UI.Xaml.Markup.IXamlMetadataProvider", 43, name ); }
static HRESULT WINAPI app_meta_GetTrustLevel( void *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }

const void *app_meta_provider_vtbl[] =
{
    app_meta_QueryInterface,
    app_meta_AddRef,
    app_meta_Release,
    app_meta_GetIids,
    app_meta_GetRuntimeClassName,
    app_meta_GetTrustLevel,
    app_meta_GetXamlType,           /* 6: GetXamlType */
    app_meta_GetXamlTypeByFullName, /* 7: GetXamlTypeByFullName */
    app_meta_GetXmlnsDefinitions,   /* 8: GetXmlnsDefinitions */
};

/* AppModel package identity, not process-name sniffing: the deployment record
 * (AppModel\Exes\<image>, AppModel\Packages\<FullName>, seeded per prefix and
 * read by kernelbase's GetCurrentPackage*) is the source of truth. The
 * display name comes from the package manifest's uap:VisualElements
 * DisplayName, with ms-resource: keys resolved from the package
 * resources.pri (the same mrm_pri2 reader twinapi.appcore uses). */

struct xaml_package
{
    BOOL is_packaged;
    WCHAR full_name[512];
    WCHAR family_name[512];
    WCHAR installed_location[MAX_PATH];
    WCHAR display_name[512];
};

static struct xaml_package xaml_package;
static INIT_ONCE xaml_package_once = INIT_ONCE_STATIC_INIT;
static pri_index *xaml_package_pri;

static const HKEY xaml_reg_roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
static const WCHAR xaml_appmodel_key[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel";

static BOOL xaml_read_reg_str( HKEY root, const WCHAR *subkey, const WCHAR *value, WCHAR *buf, DWORD cch )
{
    WCHAR path[640];
    HKEY hkey;
    DWORD type = 0, size;
    LONG ret;

    if (subkey && subkey[0])
        swprintf( path, ARRAY_SIZE(path), L"%s\\%s", xaml_appmodel_key, subkey );
    else
        lstrcpynW( path, xaml_appmodel_key, ARRAY_SIZE(path) );
    if (RegOpenKeyExW( root, path, 0, KEY_READ, &hkey )) return FALSE;
    size = cch * sizeof(*buf);
    ret = RegQueryValueExW( hkey, value, NULL, &type, (BYTE *)buf, &size );
    RegCloseKey( hkey );
    if (ret != ERROR_SUCCESS || type != REG_SZ) return FALSE;
    buf[min( size / sizeof(*buf), cch - 1 )] = 0;
    return buf[0] != 0;
}

/* InstalledLocation: GetCurrentPackagePath, then Packages\<FullName>\PackagePath
 * (PackageRootPath accepted as a synonym), HKCU before HKLM. May stay empty;
 * callers fall back to the exe directory, which is the package dir for UWP. */
static void xaml_package_resolve_location( struct xaml_package *pkg )
{
    WCHAR subkey[600];
    UINT32 path_len = ARRAY_SIZE( pkg->installed_location );
    SIZE_T i;

    pkg->installed_location[0] = 0;
    if (GetCurrentPackagePath( &path_len, pkg->installed_location ) == ERROR_SUCCESS && pkg->installed_location[0])
        return;
    pkg->installed_location[0] = 0;
    if (!pkg->full_name[0]) return;

    swprintf( subkey, ARRAY_SIZE(subkey), L"Packages\\%s", pkg->full_name );
    for (i = 0; i < ARRAY_SIZE( xaml_reg_roots ); i++)
    {
        static const WCHAR *const values[] = { L"PackagePath", L"PackageRootPath" };
        SIZE_T j;
        for (j = 0; j < ARRAY_SIZE( values ); j++)
            if (xaml_read_reg_str( xaml_reg_roots[i], subkey, values[j],
                                   pkg->installed_location, ARRAY_SIZE( pkg->installed_location ) ))
                return;
    }
}

static void xml_unescape( WCHAR *s )
{
    static const struct { const WCHAR *ent; WCHAR ch; } ents[] =
    {
        { L"&amp;", L'&' }, { L"&lt;", L'<' }, { L"&gt;", L'>' }, { L"&quot;", L'"' }, { L"&apos;", L'\'' },
    };
    SIZE_T i;

    for (i = 0; i < ARRAY_SIZE( ents ); i++)
    {
        WCHAR *p;
        while ((p = wcsstr( s, ents[i].ent )))
        {
            *p = ents[i].ch;
            memmove( p + 1, p + lstrlenW( ents[i].ent ),
                     (lstrlenW( p + lstrlenW( ents[i].ent ) ) + 1) * sizeof(WCHAR) );
        }
    }
}

/* <uap:VisualElements DisplayName="..." ...> attribute from AppxManifest.xml
 * in dir. Returns FALSE when the file or attribute is absent. */
static BOOL xaml_manifest_display_name( const WCHAR *dir, WCHAR *out, DWORD cch )
{
    static const WCHAR manifest_name[] = L"\\AppxManifest.xml";
    WCHAR path[MAX_PATH + 32];
    char *raw;
    WCHAR *xml;
    DWORD size, read, wlen;
    HANDLE file;
    BOOL ok = FALSE;
    UINT cp = CP_UTF8;

    swprintf( path, ARRAY_SIZE(path), L"%.260s%s", dir, manifest_name );
    if ((file = CreateFileW( path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL )) == INVALID_HANDLE_VALUE)
    {
        TRACE( "manifest open %s failed, err %u\n", debugstr_w( path ), (unsigned int)GetLastError() );
        return FALSE;
    }
    size = GetFileSize( file, NULL );
    if (!size || size == INVALID_FILE_SIZE || !(raw = malloc( size + 2 )))
    {
        CloseHandle( file );
        return FALSE;
    }
    ReadFile( file, raw, size, &read, NULL );
    CloseHandle( file );
    raw[read] = 0;
    wlen = MultiByteToWideChar( cp, 0, raw, read, NULL, 0 );
    if (!wlen
            && !(wlen = MultiByteToWideChar( cp = CP_UTF8, MB_USEGLYPHCHARS, raw, read, NULL, 0 ))
            && !(wlen = MultiByteToWideChar( cp = CP_UNIXCP, 0, raw, read, NULL, 0 )))
    {
        free( raw );
        return FALSE;
    }
    if (!(xml = malloc( (wlen + 1) * sizeof(*xml) )))
    {
        free( raw );
        return FALSE;
    }
    MultiByteToWideChar( cp, cp == CP_UTF8 ? MB_USEGLYPHCHARS : 0, raw, read, xml, wlen );
    xml[wlen] = 0;
    free( raw );

    {
        WCHAR *tag = wcsstr( xml, L"uap:VisualElements" );
        WCHAR *end, *attr;
        if (tag && (end = wcschr( tag, L'>' )) && (attr = wcsstr( tag, L"DisplayName=\"" )) && attr < end)
        {
            WCHAR *val = attr + lstrlenW( L"DisplayName=\"" );
            WCHAR *close = wcschr( val, L'"' );
            if (close)
            {
                DWORD len = min( (DWORD)(close - val), cch - 1 );
                memcpy( out, val, len * sizeof(WCHAR) );
                out[len] = 0;
                xml_unescape( out );
                ok = out[0] != 0;
            }
        }
    }
    free( xml );
    return ok;
}

static pri_index *xaml_package_open_pri( struct xaml_package *pkg )
{
    static const WCHAR pri_name[] = L"\\resources.pri";
    WCHAR dir[MAX_PATH], path[MAX_PATH + 32];
    DWORD len;

    if (pkg->installed_location[0])
    {
        swprintf( path, ARRAY_SIZE(path), L"%.260s%s", pkg->installed_location, pri_name );
        if ((xaml_package_pri = pri_load( path ))) return xaml_package_pri;
    }
    len = GetModuleFileNameW( NULL, dir, ARRAY_SIZE( dir ) );
    if (len && len < ARRAY_SIZE( dir ) && wcsrchr( dir, L'\\' ))
    {
        *wcsrchr( dir, L'\\' ) = 0;
        swprintf( path, ARRAY_SIZE(path), L"%.260s%s", dir, pri_name );
        xaml_package_pri = pri_load( path );
    }
    return xaml_package_pri;
}

/* DisplayName="ms-resource:AppName" resolves through the package resource map:
 * bare key, then Resources\ and Files\ scopes (same order as twinapi's
 * ResourceLoader). Leaves display_name as the bare key on a miss. */
static void xaml_package_resolve_ms_resource( struct xaml_package *pkg )
{
    static const WCHAR ms_resource[] = L"ms-resource:";
    static const WCHAR *const scopes[] = { L"", L"Resources\\", L"Files\\" };
    WCHAR key[512], full[600], namebuf[512];
    WCHAR *val = NULL;
    SIZE_T i;

    if (wcsncmp( pkg->display_name, ms_resource, ARRAY_SIZE( ms_resource ) - 1 )) return;

    lstrcpynW( key, pkg->display_name + ARRAY_SIZE( ms_resource ) - 1, ARRAY_SIZE( key ) );
    if (key[0] == L'/' && key[1] == L'/') memmove( key, key + 2, (wcslen( key + 2 ) + 1) * sizeof(WCHAR) );
    if (key[0] == L'/') memmove( key, key + 1, (wcslen( key + 1 ) + 1) * sizeof(WCHAR) );
    for (i = 0; key[i]; i++) if (key[i] == L'/') key[i] = L'\\';

    if (xaml_package_open_pri( pkg ))
    {
        for (i = 0; i < ARRAY_SIZE( scopes ); i++)
        {
            swprintf( full, ARRAY_SIZE( full ), L"%s%s", scopes[i], key );
            if (pri_lookup( xaml_package_pri, full, NULL, 0, namebuf, ARRAY_SIZE( namebuf ),
                            &val, NULL, NULL ))
            {
                lstrcpynW( pkg->display_name, val, ARRAY_SIZE( pkg->display_name ) );
                pri_free_result( val, NULL );
                return;
            }
        }
    }
    lstrcpynW( pkg->display_name, key, ARRAY_SIZE( pkg->display_name ) );
}

static BOOL WINAPI xaml_package_init( INIT_ONCE *once, void *param, void **context )
{
    struct xaml_package *pkg = &xaml_package;
    WCHAR subkey[600];
    UINT32 len;
    SIZE_T i;

    pkg->full_name[0] = pkg->family_name[0] = 0;
    len = ARRAY_SIZE( pkg->full_name );
    pkg->is_packaged = GetCurrentPackageFullName( &len, pkg->full_name ) == ERROR_SUCCESS;
    if (pkg->is_packaged)
    {
        len = ARRAY_SIZE( pkg->family_name );
        GetCurrentPackageFamilyName( &len, pkg->family_name );
    }

    xaml_package_resolve_location( pkg );

    /* manifest in the installed location, then the exe dir (the package dir
     * for a deployed UWP app): the authoritative DisplayName. */
    if (pkg->installed_location[0] && xaml_manifest_display_name( pkg->installed_location,
                                                                  pkg->display_name, ARRAY_SIZE( pkg->display_name ) ));
    else
    {
        WCHAR dir[MAX_PATH];
        DWORD len2 = GetModuleFileNameW( NULL, dir, ARRAY_SIZE( dir ) );
        if (len2 && len2 < ARRAY_SIZE( dir ) && wcsrchr( dir, L'\\' ))
        {
            *wcsrchr( dir, L'\\' ) = 0;
            xaml_manifest_display_name( dir, pkg->display_name, ARRAY_SIZE( pkg->display_name ) );
        }
    }

    /* a DisplayName seeded on the deployment record overrides, and covers
     * packages shipping no manifest attribute. */
    if (pkg->full_name[0])
    {
        swprintf( subkey, ARRAY_SIZE(subkey), L"Packages\\%s", pkg->full_name );
        for (i = 0; i < ARRAY_SIZE( xaml_reg_roots ); i++)
            if (xaml_read_reg_str( xaml_reg_roots[i], subkey, L"DisplayName",
                                   pkg->display_name, ARRAY_SIZE( pkg->display_name ) ))
                break;
    }

    TRACE( "package init: manifest/reg display_name %s, ms-resource resolving\n", debugstr_w( pkg->display_name ) );
    xaml_package_resolve_ms_resource( pkg );
    TRACE( "package init: resolved display_name %s\n", debugstr_w( pkg->display_name ) );

    /* Publish the resolved DisplayName as the package short name on the seeded
     * AppModel identity: windows.ui names the CoreWindow window class with it,
     * and winex11 publishes that class name as WM_CLASS (taskbar identity). */
    if (pkg->full_name[0] && pkg->display_name[0])
    {
        WCHAR sub[640];
        HKEY hkey;
        swprintf( sub, ARRAY_SIZE(sub), L"%s\\Packages\\%s", xaml_appmodel_key, pkg->full_name );
        if (RegCreateKeyExW( HKEY_CURRENT_USER, sub, 0, NULL, 0, KEY_WRITE, NULL, &hkey, NULL ) == ERROR_SUCCESS)
        {
            RegSetValueExW( hkey, L"ApplicationShortName", 0, REG_SZ, (const BYTE *)pkg->display_name,
                            (lstrlenW( pkg->display_name ) + 1) * sizeof(WCHAR) );
            RegCloseKey( hkey );
        }
    }
    return TRUE;
}

const WCHAR *xaml_package_display_name( void )
{
    InitOnceExecuteOnce( &xaml_package_once, xaml_package_init, NULL, NULL );
    return xaml_package.display_name[0] ? xaml_package.display_name : NULL;
}

static const WCHAR *xaml_package_short_name( void );

void xaml_package_warm( void )
{
    const WCHAR *short_name = xaml_package_short_name();
    TRACE( "package warm: short name %s\n", debugstr_w( short_name ) );
}

static WCHAR xaml_short_name_aumid[128];

static BOOL CALLBACK init_xaml_short_name_cb( INIT_ONCE *once, void *param, void **ctx )
{
    WCHAR buf[256];
    UINT32 len = ARRAY_SIZE(buf);

    if (GetCurrentApplicationUserModelId( &len, buf ) == ERROR_SUCCESS && buf[0])
    {
        WCHAR *p = wcschr( buf, L'!' );
        lstrcpynW( xaml_short_name_aumid, p ? p + 1 : buf, ARRAY_SIZE(xaml_short_name_aumid) );
    }
    return TRUE;
}

/* Short app identity for window lookups: the package DisplayName, else the
 * current AUMID app id (the part after '!'), else nothing. Matches what
 * windows.ui/corewindow.c picks as the CoreWindow class name. */
static const WCHAR *xaml_package_short_name( void )
{
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    const WCHAR *name = xaml_package_display_name();

    if (name) return name;
    InitOnceExecuteOnce( &once, init_xaml_short_name_cb, NULL, NULL );
    return xaml_short_name_aumid[0] ? xaml_short_name_aumid : NULL;
}

HWND xaml_find_core_window( void )
{
    const WCHAR *short_name = xaml_package_short_name();
    HWND hw = NULL;
    if (short_name) hw = FindWindowW( short_name, NULL );
    if (!hw) hw = FindWindowW( L"Windows.UI.Core.CoreWindow", NULL );
    if (!hw) hw = FindWindowW( L"App", NULL );
    return hw;
}

static BOOL xaml_package_logo_path( WCHAR *out_path, DWORD cch )
{
    typedef HRESULT (WINAPI *p_AppxGetCurrentPackageSquare44x44Logo)( WCHAR *, DWORD );
    p_AppxGetCurrentPackageSquare44x44Logo fn;
    HMODULE mod;
    WCHAR key[640];
    SIZE_T i;

    if (!out_path || !cch) return FALSE;
    out_path[0] = 0;

    InitOnceExecuteOnce( &xaml_package_once, xaml_package_init, NULL, NULL );
    if (xaml_package.full_name[0])
    {
        swprintf( key, ARRAY_SIZE(key), L"Software\\Classes\\AppModel\\Repository\\Packages\\%s\\VisualElements",
                  xaml_package.full_name );
        for (i = 0; i < ARRAY_SIZE( xaml_reg_roots ); i++)
        {
            HKEY hkey;
            DWORD type = 0, size = cch * sizeof(WCHAR), attr;
            if (RegOpenKeyExW( xaml_reg_roots[i], key, 0, KEY_READ, &hkey ) == ERROR_SUCCESS)
            {
                LONG ret = RegQueryValueExW( hkey, L"Square44x44LogoPath", NULL, &type, (BYTE *)out_path, &size );
                RegCloseKey( hkey );
                if (ret == ERROR_SUCCESS && type == REG_SZ && out_path[0] &&
                    (attr = GetFileAttributesW( out_path )) != INVALID_FILE_ATTRIBUTES &&
                    !(attr & FILE_ATTRIBUTE_DIRECTORY))
                    return TRUE;
                out_path[0] = 0;
            }
        }
    }

    mod = GetModuleHandleW( L"appxdeploymentclient.dll" );
    if (!mod) mod = LoadLibraryW( L"appxdeploymentclient.dll" );
    if (mod && (fn = (p_AppxGetCurrentPackageSquare44x44Logo)GetProcAddress( mod, "AppxGetCurrentPackageSquare44x44Logo" )))
    {
        if (SUCCEEDED( fn( out_path, cch ) ) && out_path[0])
            return TRUE;
        out_path[0] = 0;
    }
    return FALSE;
}

static HICON xaml_wic_create_icon_from_frame( IWICImagingFactory *wic, IWICBitmapSource *src, UINT w, UINT h )
{
    IWICBitmapScaler *scaler = NULL;
    IWICFormatConverter *conv = NULL;
    BITMAPINFO bmi;
    void *bits = NULL;
    HDC hdc;
    HBITMAP color = NULL, mask = NULL;
    HICON icon = NULL;
    HRESULT hr;

    hr = IWICImagingFactory_CreateBitmapScaler( wic, &scaler );
    if (SUCCEEDED( hr ))
        hr = IWICBitmapScaler_Initialize( scaler, src, w, h, WICBitmapInterpolationModeFant );
    if (SUCCEEDED( hr ))
        hr = IWICImagingFactory_CreateFormatConverter( wic, &conv );
    if (SUCCEEDED( hr ))
        hr = IWICFormatConverter_Initialize( conv, (IWICBitmapSource *)scaler, &GUID_WICPixelFormat32bppBGRA_local,
                                             WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom );
    if (SUCCEEDED( hr ))
    {
        memset( &bmi, 0, sizeof(bmi) );
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = (LONG)w;
        bmi.bmiHeader.biHeight = -(LONG)h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        hdc = GetDC( NULL );
        color = CreateDIBSection( hdc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0 );
        ReleaseDC( NULL, hdc );
        if (color && bits &&
            SUCCEEDED( IWICFormatConverter_CopyPixels( conv, NULL, w * 4, w * h * 4, bits ) ))
        {
            mask = CreateBitmap( w, h, 1, 1, NULL );
            if (mask)
            {
                ICONINFO ii = {0};
                ii.fIcon = TRUE;
                ii.hbmMask = mask;
                ii.hbmColor = color;
                icon = CreateIconIndirect( &ii );
                DeleteObject( mask );
            }
        }
        if (color) DeleteObject( color );
    }

    if (conv) IWICFormatConverter_Release( conv );
    if (scaler) IWICBitmapScaler_Release( scaler );
    return icon;
}

static void xaml_load_package_icons( HICON *out_big, HICON *out_small )
{
    WCHAR logo_path[MAX_PATH];
    IWICImagingFactory *wic = NULL;
    IWICBitmapDecoder *dec = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    BOOL com_init = FALSE;
    HRESULT hr;

    *out_big = NULL;
    *out_small = NULL;
    if (!xaml_package_logo_path( logo_path, ARRAY_SIZE( logo_path ) )) return;

    hr = CoCreateInstance( &CLSID_WICImagingFactory_local, NULL, CLSCTX_INPROC_SERVER,
                           &IID_IWICImagingFactory_local, (void **)&wic );
    if (hr == CO_E_NOTINITIALIZED && SUCCEEDED( CoInitializeEx( NULL, COINIT_APARTMENTTHREADED ) ))
    {
        com_init = TRUE;
        hr = CoCreateInstance( &CLSID_WICImagingFactory_local, NULL, CLSCTX_INPROC_SERVER,
                               &IID_IWICImagingFactory_local, (void **)&wic );
    }
    if (SUCCEEDED( hr ) && wic)
    {
        if (SUCCEEDED( IWICImagingFactory_CreateDecoderFromFilename( wic, logo_path, NULL, GENERIC_READ,
                                                                     WICDecodeMetadataCacheOnLoad, &dec ) ) && dec)
        {
            if (SUCCEEDED( IWICBitmapDecoder_GetFrame( dec, 0, &frame ) ) && frame)
            {
                *out_big = xaml_wic_create_icon_from_frame( wic, (IWICBitmapSource *)frame, 48, 48 );
                *out_small = xaml_wic_create_icon_from_frame( wic, (IWICBitmapSource *)frame, 16, 16 );
                TRACE( "loaded package icon from %s -> big=%p small=%p\n",
                       debugstr_w( logo_path ), *out_big, *out_small );
                IWICBitmapFrameDecode_Release( frame );
            }
            IWICBitmapDecoder_Release( dec );
        }
        IWICImagingFactory_Release( wic );
    }
    if (com_init) CoUninitialize();
}

void xaml_apply_window_icon( HWND top )
{
    static HICON big_icon, small_icon;
    static BOOL icons_init;
    static HWND last_icon_hwnd;

    if (!top) return;
    if (!icons_init)
    {
        xaml_load_package_icons( &big_icon, &small_icon );
        if (!big_icon)
            big_icon = LoadImageW( 0, (LPCWSTR)IDI_APPLICATION, IMAGE_ICON, 32, 32, LR_SHARED );
        if (!small_icon)
            small_icon = LoadImageW( 0, (LPCWSTR)IDI_APPLICATION, IMAGE_ICON, 16, 16, LR_SHARED );
        icons_init = TRUE;
    }
    if (top != last_icon_hwnd)
    {
        last_icon_hwnd = top;
        if (big_icon)
        {
            SetClassLongPtrW( top, GCLP_HICON, (LONG_PTR)big_icon );
            SendMessageW( top, WM_SETICON, ICON_BIG, (LPARAM)big_icon );
        }
        if (small_icon)
        {
            SetClassLongPtrW( top, GCLP_HICONSM, (LONG_PTR)small_icon );
            SendMessageW( top, WM_SETICON, ICON_SMALL, (LPARAM)small_icon );
        }
    }
}

static struct xaml_app_caps g_caps;
static BOOL g_caps_ready;
static CRITICAL_SECTION g_caps_cs;
static CRITICAL_SECTION_DEBUG g_caps_cs_debug =
{
    0, 0, &g_caps_cs,
    { &g_caps_cs_debug.ProcessLocksList, &g_caps_cs_debug.ProcessLocksList },
    0, 0, { (DWORD_PTR)(__FILE__ ": g_caps_cs") }
};
static CRITICAL_SECTION g_caps_cs = { &g_caps_cs_debug, -1, 0, 0, 0, 0 };

/* Probe the running application's COM surface: which IXamlMetadataProvider face
 * it answers (UWP vs WinUI 3). */
static BOOL caps_probe( IInspectable *outer )
{
    void *provider = NULL;

    if (SUCCEEDED( IInspectable_QueryInterface( outer, &IID_IXamlMetadataProvider_WinUI, &provider ) ) && provider)
        g_caps.winui3 = TRUE;
    else if (SUCCEEDED( IInspectable_QueryInterface( outer, &IID_IXamlMetadataProvider_UWP, &provider ) ) && provider)
        g_caps.winui3 = FALSE;
    else
        return FALSE; /* app object not metadata-ready yet: probe again later */

    IInspectable_Release( (IInspectable *)provider );
    return TRUE;
}

const struct xaml_app_caps *xaml_get_app_caps( void )
{
    static BOOL probing;
    if (__atomic_load_n( &g_caps_ready, __ATOMIC_ACQUIRE ))
        return &g_caps;
    EnterCriticalSection( &g_caps_cs );
    if (!__atomic_load_n( &g_caps_ready, __ATOMIC_RELAXED ) && !probing &&
        current_application && current_application->outer)
    {
        probing = TRUE;
        if (caps_probe( (IInspectable *)current_application->outer ))
            __atomic_store_n( &g_caps_ready, TRUE, __ATOMIC_RELEASE );
        probing = FALSE;
    }
    LeaveCriticalSection( &g_caps_cs );
    return &g_caps;
}

void *uwp_get_app_outer( void )
{
    return current_application ? current_application->outer : NULL;
}

/* ------------------------------------------------------------------------
 * WinUI framework type map.  The installed Microsoft.UI.Xaml framework
 * package ships Microsoft.UI.Xaml.winmd (ECMA-335 metadata); parsing its
 * TypeDef/TypeRef rows gives every framework control's base-type chain and
 * flags (abstract etc.) with zero app-specific tables.  The metadata
 * provider's cached IXamlType answers get_BaseType from this map, which is
 * what C++/WinRT projections walk when materialising controls such as
 * InfoBar.
 * ------------------------------------------------------------------------ */

struct xaml_winmd_entry
{
    struct xaml_winmd_entry *next;
    WCHAR *full_name;
    WCHAR *base_name;   /* NULL = abstract / no base */
    BOOL abstract;
};

#define XAML_WINMD_BUCKETS 4096
static struct xaml_winmd_entry *xaml_winmd_map[XAML_WINMD_BUCKETS];
static INIT_ONCE xaml_winmd_once = INIT_ONCE_STATIC_INIT;

static UINT32 xaml_winmd_hash( const WCHAR *s )
{
    UINT32 h = 2166136261u;
    for (; *s; s++) { h ^= (UINT32)*s; h *= 16777619u; }
    return h;
}

static const WCHAR *xaml_winmd_reg_roots2[] = { L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages" };

/* Locate <family-dir>\Microsoft.UI.Xaml.winmd from the AppModel package
 * registry (Framework=1, family Microsoft.UI.Xaml.*). */
static BOOL xaml_winmd_find_file( WCHAR *path, DWORD cch )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    static const WCHAR winmd_name[] = L"Microsoft.UI.Xaml.winmd";
    HKEY root;
    size_t r;

    for (r = 0; r < ARRAY_SIZE(roots); r++)
    {
        WCHAR subkey[128];
        DWORD i = 0;
        if (RegOpenKeyExW( roots[r], xaml_winmd_reg_roots2[0], 0, KEY_READ, &root ))
            continue;
        while (RegEnumKeyW( root, i++, subkey, ARRAY_SIZE(subkey) ) == ERROR_SUCCESS)
        {
            static const WCHAR prefix[] = L"Microsoft.UI.Xaml.";
            HKEY hkey;
            DWORD framework = 0, size;

            if (wcsncmp( subkey, prefix, wcslen(prefix) )) continue;
            if (RegOpenKeyExW( root, subkey, 0, KEY_READ, &hkey )) continue;
            size = sizeof(framework);
            RegQueryValueExW( hkey, L"Framework", NULL, NULL, (BYTE *)&framework, &size );
            if (framework == 1)
            {
                WCHAR buf[MAX_PATH];
                size = sizeof(buf);
                if (RegQueryValueExW( hkey, L"PackagePath", NULL, NULL, (BYTE *)buf, &size ) == ERROR_SUCCESS)
                {
                    size_t len = wcslen( buf );
                    while (len && (buf[len-1] == L'\\' || buf[len-1] == L'/')) buf[--len] = 0;
                    if (len + wcslen(winmd_name) + 2 < cch)
                    {
                        swprintf( path, cch, L"%s\\%s", buf, winmd_name );
                        RegCloseKey( hkey );
                        RegCloseKey( root );
                        return TRUE;
                    }
                }
            }
            RegCloseKey( hkey );
        }
        RegCloseKey( root );
    }
    return FALSE;
}

/* --- minimal ECMA-335 table reader ------------------------------------- */

struct xaml_md_ctx
{
    BYTE *data;
    DWORD size;
    BYTE *strings;
    DWORD strings_size;
    BYTE *tables;   /* tables stream start (24-byte header at start) */
    DWORD tables_size;
    UINT64 valid;
    DWORD rows[64];
    WORD str_sz, guid_sz, blob_sz;
};

static const WORD xaml_md_coded_sets[][6] =
{
    { 0x02, 0x01, 0x1b, 0xffff },                    /* 0: TypeDefOrRef */
    { 0x04, 0x08, 0x17, 0xffff },                    /* 1: HasConstant */
    { 0x06, 0x04, 0x0a, 0x01, 0x02, 0x08 },          /* 2: (unused) */
    { 0x04, 0x01, 0xffff },                          /* 3: HasFieldMarshal */
    { 0x02, 0x06, 0x20, 0xffff },                    /* 4: HasDeclSecurity */
    { 0x02, 0x1a, 0x1b, 0x06, 0x01, 0xffff },        /* 5: MemberRefParent */
    { 0x17, 0x14, 0xffff },                          /* 6: HasSemantics */
    { 0x06, 0x01, 0xffff },                          /* 7: MethodDefOrRef */
    { 0x04, 0x17, 0xffff },                          /* 8: MemberForwarded */
    { 0x23, 0x26, 0x27, 0xffff },                    /* 9: Implementation */
    { 0x0a, 0x06, 0xffff },                          /* 10: CustomAttributeType */
    { 0x00, 0x1a, 0x23, 0x01, 0xffff },              /* 11: ResolutionScope */
    { 0x02, 0x06, 0xffff },                          /* 12: TypeOrMethodDef */
    { 0x06, 0x04, 0x0a, 0x01, 0x02, 0x08 },          /* 13: HasCustomAttribute (subset) */
};

static WORD xaml_md_coded_size( struct xaml_md_ctx *ctx, int set, int *bits )
{
    DWORD max = 0;
    int n = 0, b = 0, i;
    for (i = 0; i < 6; i++)
    {
        WORD t = xaml_md_coded_sets[set][i];
        if (t == 0xffff) break;
        if (ctx->rows[t] > max) max = ctx->rows[t];
        n++;
    }
    while ((1 << b) < n) b++;
    if (bits) *bits = b;
    return max < (DWORD)(1u << (16 - b)) ? 2 : 4;
}

static WORD xaml_md_idx_size( DWORD rows ) { return rows < 0x10000 ? 2 : 4; }

static WORD xaml_md_row_size( struct xaml_md_ctx *ctx, WORD t )
{
    WORD s = ctx->str_sz, b = ctx->blob_sz, g = ctx->guid_sz;
    WORD fd = xaml_md_idx_size( ctx->rows[0x04] );
    WORD md = xaml_md_idx_size( ctx->rows[0x06] );
    WORD ptx = xaml_md_idx_size( ctx->rows[0x08] );
    WORD ev = xaml_md_idx_size( ctx->rows[0x14] );
    WORD pr = xaml_md_idx_size( ctx->rows[0x17] );
    WORD tdr = xaml_md_coded_size( ctx, 0, NULL );
    WORD hc  = xaml_md_coded_size( ctx, 1, NULL );
    WORD hfm = xaml_md_coded_size( ctx, 3, NULL );
    WORD hds = xaml_md_coded_size( ctx, 4, NULL );
    WORD mrp = xaml_md_coded_size( ctx, 5, NULL );
    WORD mdr = xaml_md_coded_size( ctx, 7, NULL );
    WORD imp = xaml_md_coded_size( ctx, 9, NULL );
    WORD cat = xaml_md_coded_size( ctx, 10, NULL );
    WORD rs  = xaml_md_coded_size( ctx, 11, NULL );
    WORD gp  = xaml_md_coded_size( ctx, 12, NULL );

    switch (t)
    {
    case 0x00: return 2 + s + 3*g;              /* Module */
    case 0x01: return rs + 2*s;                 /* TypeRef */
    case 0x02: return 2 + 2*s + tdr;            /* TypeDef */
    case 0x03: return fd;                       /* FieldPtr */
    case 0x04: return 2 + 2 + s;                /* Field */
    case 0x05: return md;                       /* MethodPtr */
    case 0x06: return 4 + 2 + 2 + s + b + ptx;  /* Method */
    case 0x07: return ptx;                      /* ParamPtr */
    case 0x08: return 4 + 2 + 2 + s;            /* Param */
    case 0x09: return tdr;                      /* InterfaceImpl */
    case 0x0a: return mrp + s + b;              /* MemberRef */
    case 0x0b: return 1 + hc + b;               /* Constant */
    case 0x0c: return 4 + cat + b;              /* CustomAttribute (Parent 4B-safe) */
    case 0x0d: return hfm + b;                  /* FieldMarshal */
    case 0x0e: return 2 + hds + b;              /* DeclSecurity */
    case 0x0f: return 8 + xaml_md_idx_size( ctx->rows[0x02] ); /* ClassLayout */
    case 0x10: return 4 + fd;                   /* FieldLayout */
    case 0x11: return b;                        /* StandAloneSig */
    case 0x12: return xaml_md_idx_size( ctx->rows[0x02] ) + ev; /* EventMap */
    case 0x13: return ev;                       /* EventPtr */
    case 0x14: return 2 + s + tdr;              /* Event */
    case 0x15: return xaml_md_idx_size( ctx->rows[0x02] ) + pr; /* PropertyMap */
    case 0x16: return pr;                       /* PropertyPtr */
    case 0x17: return 2 + s + b;                /* Property */
    case 0x18: return 2 + md + tdr;             /* MethodSemantics */
    case 0x19: return md + mdr + mdr;           /* MethodImpl */
    case 0x1a: return s;                        /* ModuleRef */
    case 0x1b: return b;                        /* TypeSpec */
    case 0x1c: return 2 + md + s + rs;          /* ImplMap */
    case 0x1d: return 4 + fd;                   /* FieldRVA */
    case 0x1e: return 4;                        /* EncMethod */
    case 0x1f: return 4;                        /* EncField */
    case 0x20: return 4;                        /* EncType */
    case 0x21: return 4 + 8 + 4 + b + s + s;    /* Assembly */
    case 0x22: return 4;                        /* AssemblyProcessor */
    case 0x23: return 8 + 4 + b + s + s + b;    /* AssemblyRef */
    case 0x24: return 12;                       /* AssemblyOS */
    case 0x25: return 4;                        /* NetModule */
    case 0x26: return 4 + s + tdr;              /* ExportedType */
    case 0x27: return 4 + 4 + s + imp;          /* ManifestResource */
    case 0x28: return 2*xaml_md_idx_size( ctx->rows[0x02] ); /* NestedClass */
    case 0x29: return 2 + 2 + gp + s;           /* GenericParam */
    case 0x2a: return md + b;                   /* MethodSpec */
    case 0x2b: return xaml_md_idx_size( ctx->rows[0x29] ) + tdr; /* GenericParamConstraint */
    default: return 0;
    }
}

static DWORD xaml_md_rd( const BYTE *p, WORD sz )
{
    return sz == 2 ? *(const WORD *)p : *(const DWORD *)p;
}

static WCHAR *xaml_md_name( struct xaml_md_ctx *ctx, DWORD idx, const WCHAR *ns )
{
    char buf[256];
    WCHAR wns[128], wname[128];
    DWORD off = idx;

    wname[0] = wns[0] = 0;
    if (idx && idx < ctx->strings_size)
    {
        lstrcpynA( buf, (const char *)(ctx->strings + off), sizeof(buf) );
        buf[sizeof(buf)-1] = 0;
        MultiByteToWideChar( CP_UTF8, 0, buf, -1, wname, ARRAY_SIZE(wname) );
        wname[ARRAY_SIZE(wname)-1] = 0;
    }
    if (ns)
    {
        char nbuf[192];
        lstrcpynA( nbuf, (const char *)ns, sizeof(nbuf) );
        MultiByteToWideChar( CP_UTF8, 0, nbuf, -1, wns, ARRAY_SIZE(wns) );
        wns[ARRAY_SIZE(wns)-1] = 0;
    }
    {
        WCHAR *full = malloc( (wcslen(wns) + wcslen(wname) + 2) * sizeof(*full) );
        if (!full) return NULL;
        if (wns[0]) swprintf( full, 1024, L"%s.%s", wns, wname );
        else lstrcpyW( full, wname );
        return full;
    }
}

static void xaml_md_insert( WCHAR *full, WCHAR *base, BOOL abstract )
{
    UINT32 bucket = xaml_winmd_hash( full ) & (XAML_WINMD_BUCKETS - 1);
    struct xaml_winmd_entry *e = malloc( sizeof(*e) );
    if (!e) { free( full ); free( base ); return; }
    e->full_name = full;
    e->base_name = base;
    e->abstract = abstract;
    e->next = xaml_winmd_map[bucket];
    xaml_winmd_map[bucket] = e;
}

static void xaml_md_parse( struct xaml_md_ctx *ctx )
{
    BYTE *root = NULL, *p, *end = ctx->data + ctx->size, *streams;
    DWORD i, vlen, rows_count = 0, data_off;
    BYTE *typedef_ptr, *typeref_ptr;
    const BYTE *cur;

    for (p = ctx->data; p + 4 <= end; p += 4)
    {
        if (*(const DWORD *)p == 0x424a5342) { root = p; break; }
    }
    if (!root) return;

    vlen = *(const DWORD *)(root + 12);
    p = root + 16 + ((vlen + 3) & ~3u);
    p += 2;                                   /* Flags */
    vlen = *(const WORD *)p; p += 2;          /* version (stream name) length */
    p += 2;                                   /* HeapSizes + Reserved */
    p += 1 + 1;
    /* The fields above were consumed by pointer arithmetic; recompute cleanly: */
    p = root + 16 + ((vlen + 3) & ~3u);
    p += 2;               /* Flags u16 */
    {
        WORD namelen = *(const WORD *)p; p += 2;
        p += 1;           /* HeapSizes */
        p += 1;           /* Reserved */
        p += 8;           /* Valid */
        p += 8;           /* Sorted */
        (void)namelen;
    }
    for (i = 0; i < 64; i++)
        if (0) {}
    /* rows: 4 bytes per set bit in Valid (bits 0..63) */
    {
        UINT64 valid = *(const UINT64 *)(root + 16 + ((vlen + 3) & ~3u) + 18);
        ctx->valid = valid;
        for (i = 0; i < 64; i++)
        {
            if (valid & (UINT64)1 << i)
            {
                ctx->rows[i] = *(const DWORD *)p;
                p += 4;
            }
            else ctx->rows[i] = 0;
        }
        rows_count++;
    }
    streams = p;

    /* locate #Strings and #~ streams (offsets relative to metadata root) */
    ctx->strings = NULL; ctx->strings_size = 0; ctx->tables = NULL; ctx->tables_size = 0;
    cur = streams;
    for (;;)
    {
        DWORD off, size;
        const char *name;
        size_t nlen;
        if (cur + 8 > end) return;
        off = *(const DWORD *)cur;
        size = *(const DWORD *)(cur + 4);
        name = (const char *)(cur + 8);
        nlen = strlen( name );
        if (!strcmp( name, "#Strings" ))
        {
            ctx->strings = root + off;
            ctx->strings_size = size;
        }
        else if (!strcmp( name, "#~" ) || !strcmp( name, "#-" ))
        {
            ctx->tables = root + off;
            ctx->tables_size = size;
        }
        cur += 8 + (((nlen + 1) + 3) & ~3u);
        if (nlen == 0) break;
    }
    if (!ctx->strings || !ctx->tables) return;

    /* tables stream header */
    {
        BYTE heaps = ctx->tables[6];
        ctx->str_sz = (heaps & 1) ? 4 : 2;
        ctx->guid_sz = (heaps & 2) ? 4 : 2;
        ctx->blob_sz = (heaps & 4) ? 4 : 2;
        ctx->valid = *(const UINT64 *)(ctx->tables + 8);
        rows_count = 0;
        for (i = 0; i < 64; i++)
        {
            if (ctx->valid & ((UINT64)1 << i))
            {
                ctx->rows[i] = *(const DWORD *)(ctx->tables + 24 + 4*rows_count);
                rows_count++;
            }
            else ctx->rows[i] = 0;
        }
        data_off = 24 + 4*rows_count;
    }
    if (ctx->rows[0x02] == 0) return;

    /* walk to TypeRef / TypeDef row starts */
    typeref_ptr = ctx->tables + data_off;
    for (i = 0; i < 0x01; i++)
        if (ctx->rows[i]) typeref_ptr += (SIZE_T)xaml_md_row_size( ctx, (WORD)i ) * ctx->rows[i];
    typedef_ptr = typeref_ptr;
    if (ctx->rows[0x01])
        typedef_ptr += (SIZE_T)xaml_md_row_size( ctx, 0x01 ) * ctx->rows[0x01];

    {
        WORD rs_sz = xaml_md_coded_size( ctx, 11, NULL );
        WORD td_sz = xaml_md_coded_size( ctx, 0, NULL );
        DWORD n;

        for (n = 0; n < ctx->rows[0x02]; n++)
        {
            const BYTE *row = typedef_ptr + (SIZE_T)xaml_md_row_size( ctx, 0x02 ) * n;
            WORD flags = *(const WORD *)row;
            DWORD name_idx = xaml_md_rd( row + 2, ctx->str_sz );
            DWORD ns_idx = xaml_md_rd( row + 2 + ctx->str_sz, ctx->str_sz );
            DWORD ext = 0;

            if (ctx->rows[0x01] || td_sz)
                ext = xaml_md_rd( row + 2 + 2*ctx->str_sz, td_sz );

            if (ns_idx && name_idx)
            {
                const char *ns = (const char *)(ctx->strings + ns_idx);
                WCHAR *full = xaml_md_name( ctx, name_idx, (const WCHAR *)ns );
                WCHAR *base = NULL;
                if (full)
                {
                    WORD tag = ext & 3;
                    DWORD idx = ext >> 2;
                    if (tag == 1 && idx && idx <= ctx->rows[0x01])
                    {
                        const BYTE *tr = typeref_ptr + (SIZE_T)xaml_md_row_size( ctx, 0x01 ) * (idx - 1);
                        DWORD tns = xaml_md_rd( tr + rs_sz, ctx->str_sz );
                        DWORD tname = xaml_md_rd( tr + rs_sz + ctx->str_sz, ctx->str_sz );
                        WCHAR *w = xaml_md_name( ctx, tname, tns ? (const WCHAR *)(ctx->strings + tns) : NULL );
                        WCHAR *tick;
                        if (w && (tick = wcschr( w, L'`' ))) *tick = 0;
                        base = w;
                    }
                    xaml_md_insert( full, base, (flags & 0x80) != 0 );
                }
            }
        }
    }
}

static BOOL WINAPI init_xaml_winmd( PINIT_ONCE once, void *param, void **context )
{
    static const WCHAR winmd_path_max = MAX_PATH;
    WCHAR path[MAX_PATH];
    HANDLE file;
    struct xaml_md_ctx ctx = {0};
    DWORD size, got;
    (void)winmd_path_max; (void)param; (void)context;

    if (!xaml_winmd_find_file( path, ARRAY_SIZE(path) ))
        return TRUE;
    file = CreateFileW( path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                        OPEN_EXISTING, 0, NULL );
    if (file == INVALID_HANDLE_VALUE) return TRUE;
    size = GetFileSize( file, NULL );
    if (size && size != 0xffffffff)
    {
        ctx.data = malloc( size );
        if (ctx.data && ReadFile( file, ctx.data, size, &got, NULL ) && got == size)
        {
            ctx.size = size;
            xaml_md_parse( &ctx );
        }
    }
    CloseHandle( file );
    free( ctx.data );
    return TRUE;
}

BOOL xaml_winmd_get_base_type( const WCHAR *full_name, WCHAR *out, DWORD cch, BOOL *abstract )
{
    struct xaml_winmd_entry *e;

    if (!full_name || !out || !cch) return FALSE;
    out[0] = 0;
    if (abstract) *abstract = FALSE;
    InitOnceExecuteOnce( &xaml_winmd_once, init_xaml_winmd, NULL, NULL );

    for (e = xaml_winmd_map[xaml_winmd_hash( full_name ) & (XAML_WINMD_BUCKETS - 1)]; e; e = e->next)
    {
        if (!wcscmp( e->full_name, full_name ))
        {
            if (abstract) *abstract = e->abstract;
            lstrcpynW( out, e->base_name ? e->base_name : L"", (int)cch );
            return TRUE;
        }
    }
    return FALSE;
}
