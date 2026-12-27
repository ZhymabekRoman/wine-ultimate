/* WinRT Windows.UI.Xaml FontFamily / FontIcon & Bundled Font Cache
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <excpt.h>
#include "wine/exception.h"
#include "private.h"
#include "weakreference.h"
#define WIDL_using_Windows_ApplicationModel
#define WIDL_using_Windows_Management_Deployment
#include "windows.management.deployment.h"
#define WIDL_using_Windows_UI_Composition
#include "windows.ui.composition.h"
#include "uwp_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static SRWLOCK g_bundled_fonts_lock = SRWLOCK_INIT;
static struct
{
    WCHAR path[MAX_PATH];
    WCHAR alias[64];
    WCHAR face[64];
} g_bundled_fonts[64];
static int g_bundled_font_cnt = 0;

static BOOL uwp_read_ttf_family_name( const WCHAR *path, WCHAR *out_face, size_t cap )
{
    HANDLE h;
    BYTE hdr[12];
    DWORD read_sz = 0, num_tables, i;
    DWORD name_off = 0, name_len = 0;
    BYTE *buf;
    WORD count, str_off;
    BOOL found = FALSE;

    if (!path || !out_face || !cap) return FALSE;
    out_face[0] = 0;
    h = CreateFileW( path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL );
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    if (!ReadFile( h, hdr, sizeof(hdr), &read_sz, NULL ) || read_sz != sizeof(hdr))
    {
        CloseHandle( h );
        return FALSE;
    }
    num_tables = ((DWORD)hdr[4] << 8) | hdr[5];
    if (num_tables > 64) { CloseHandle( h ); return FALSE; }
    for (i = 0; i < num_tables; i++)
    {
        BYTE rec[16];
        if (!ReadFile( h, rec, sizeof(rec), &read_sz, NULL ) || read_sz != sizeof(rec)) break;
        if (!memcmp( rec, "name", 4 ))
        {
            name_off = ((DWORD)rec[8] << 24) | ((DWORD)rec[9] << 16) | ((DWORD)rec[10] << 8) | rec[11];
            name_len = ((DWORD)rec[12] << 24) | ((DWORD)rec[13] << 16) | ((DWORD)rec[14] << 8) | rec[15];
            break;
        }
    }
    if (!name_off || name_len < 6 || name_len > 262144)
    {
        CloseHandle( h );
        return FALSE;
    }
    buf = malloc( name_len );
    if (!buf) { CloseHandle( h ); return FALSE; }
    if (SetFilePointer( h, name_off, NULL, FILE_BEGIN ) == INVALID_SET_FILE_POINTER ||
        !ReadFile( h, buf, name_len, &read_sz, NULL ) || read_sz != name_len)
    {
        free( buf );
        CloseHandle( h );
        return FALSE;
    }
    CloseHandle( h );

    count = ((WORD)buf[2] << 8) | buf[3];
    str_off = ((WORD)buf[4] << 8) | buf[5];
    if ((DWORD)count * 12 + 6 <= name_len && str_off < name_len)
    {
        /* Prefer nameID 1 (Font Family), platform 3 (Windows, UTF-16BE) */
        for (i = 0; i < count; i++)
        {
            const BYTE *nr = buf + 6 + i * 12;
            WORD plat = ((WORD)nr[0] << 8) | nr[1];
            WORD nid  = ((WORD)nr[6] << 8) | nr[7];
            WORD slen = ((WORD)nr[8] << 8) | nr[9];
            WORD soff = ((WORD)nr[10] << 8) | nr[11];
            DWORD abs_off = (DWORD)str_off + soff;
            if (nid == 1 && plat == 3 && slen >= 2 && abs_off + slen <= name_len)
            {
                size_t wlen = min( (size_t)(slen / 2), cap - 1 );
                size_t j;
                for (j = 0; j < wlen; j++)
                    out_face[j] = ((WCHAR)buf[abs_off + j * 2] << 8) | buf[abs_off + j * 2 + 1];
                out_face[wlen] = 0;
                found = out_face[0] != 0;
                if (found) break;
            }
        }
    }
    free( buf );
    return found;
}

static BOOL uwp_get_font_face_from_file( const WCHAR *full_path, WCHAR *out_face, size_t cap )
{
    typedef BOOL (WINAPI *pGetFontResourceInfoW)( const WCHAR *, DWORD *, void *, DWORD );
    static pGetFontResourceInfoW fn;
    static BOOL init;
    LOGFONTW lfs[4];
    DWORD cb = sizeof(lfs);

    if (!out_face || !cap) return FALSE;
    out_face[0] = 0;
    if (!init)
    {
        HMODULE gdi = GetModuleHandleW( L"gdi32.dll" );
        if (gdi) fn = (pGetFontResourceInfoW)(void *)GetProcAddress( gdi, "GetFontResourceInfoW" );
        init = TRUE;
    }
    if (fn && fn( full_path, &cb, lfs, 2 /* QFR_LOGFONT */ ) && cb >= sizeof(LOGFONTW) && lfs[0].lfFaceName[0])
    {
        lstrcpynW( out_face, lfs[0].lfFaceName, cap );
        return TRUE;
    }
    return uwp_read_ttf_family_name( full_path, out_face, cap );
}

static BOOL uwp_get_pkg_base_dir( WCHAR *base_dir, size_t cap )
{
    typedef LONG (WINAPI *pGetCurrentPackagePath)( UINT32 *, WCHAR * );
    static pGetCurrentPackagePath fn;
    static BOOL init;
    UINT32 len = (UINT32)cap;
    WCHAR *slash;

    if (!init)
    {
        HMODULE kb = GetModuleHandleW( L"kernelbase.dll" );
        if (!kb) kb = GetModuleHandleW( L"kernel32.dll" );
        if (kb) fn = (pGetCurrentPackagePath)(void *)GetProcAddress( kb, "GetCurrentPackagePath" );
        init = TRUE;
    }
    if (fn && fn( &len, base_dir ) == ERROR_SUCCESS && base_dir[0])
    {
        size_t l = wcslen( base_dir );
        if (l > 0 && base_dir[l - 1] != L'\\' && l + 1 < cap)
        {
            base_dir[l] = L'\\';
            base_dir[l + 1] = 0;
        }
        return TRUE;
    }
    if (GetModuleFileNameW( NULL, base_dir, (DWORD)cap ) && (slash = wcsrchr( base_dir, L'\\' )))
    {
        *(slash + 1) = 0;
        return TRUE;
    }
    return FALSE;
}

static void uwp_register_bundled_font_file( const WCHAR *rel_or_uri, const WCHAR *alias )
{
    WCHAR rel[MAX_PATH] = {0}, full[MAX_PATH] = {0}, base_dir[MAX_PATH] = {0};
    WCHAR actual_face[64] = {0};
    const WCHAR *p = rel_or_uri;
    size_t i;
    int k;

    if (!p || !p[0]) return;
    while (*p == L' ' || *p == L'\t') p++;
    if (!wcsnicmp( p, L"ms-appx:///", 11 )) p += 11;
    else if (!wcsnicmp( p, L"ms-appx://", 10 ))
    {
        const WCHAR *s = uwp_wstr_chr( p + 10, L'/' );
        p = s ? (s + 1) : (p + 10);
    }
    while (*p == L'/' || *p == L'\\') p++;
    if (!*p) return;

    lstrcpynW( rel, p, ARRAY_SIZE(rel) );
    for (i = 0; rel[i]; i++) if (rel[i] == L'/') rel[i] = L'\\';
    i = wcslen( rel );
    while (i > 0 && (rel[i - 1] == L' ' || rel[i - 1] == L'\t')) rel[--i] = 0;
    if (!rel[0]) return;

    if (uwp_get_pkg_base_dir( base_dir, ARRAY_SIZE(base_dir) ))
        swprintf( full, ARRAY_SIZE(full), L"%s%s", base_dir, rel );
    else
        lstrcpynW( full, rel, ARRAY_SIZE(full) );

    AcquireSRWLockShared( &g_bundled_fonts_lock );
    for (k = 0; k < g_bundled_font_cnt; k++)
    {
        if (!wcsicmp( g_bundled_fonts[k].path, full ))
        {
            ReleaseSRWLockShared( &g_bundled_fonts_lock );
            return;
        }
    }
    ReleaseSRWLockShared( &g_bundled_fonts_lock );

    if (GetFileAttributesW( full ) == INVALID_FILE_ATTRIBUTES)
    {
        WARN( "uwp_register_bundled_font_file: font file not found: %s\n", debugstr_w(full) );
        return;
    }

    AcquireSRWLockExclusive( &g_bundled_fonts_lock );
    for (k = 0; k < g_bundled_font_cnt; k++)
    {
        if (!wcsicmp( g_bundled_fonts[k].path, full ))
        {
            ReleaseSRWLockExclusive( &g_bundled_fonts_lock );
            return;
        }
    }
    if (g_bundled_font_cnt < (int)ARRAY_SIZE(g_bundled_fonts))
    {
        int added = AddFontResourceExW( full, FR_PRIVATE, 0 );
        if (!uwp_get_font_face_from_file( full, actual_face, ARRAY_SIZE(actual_face) ) && alias && alias[0])
            lstrcpynW( actual_face, alias, ARRAY_SIZE(actual_face) );
        TRACE( "uwp_register_bundled_font_file: AddFontResourceExW(%s) alias=%s actual=%s -> %d\n",
               debugstr_w(full), debugstr_w(alias ? alias : L""), debugstr_w(actual_face), added );
        lstrcpynW( g_bundled_fonts[g_bundled_font_cnt].path, full, ARRAY_SIZE(g_bundled_fonts[0].path) );
        if (alias && alias[0])
            lstrcpynW( g_bundled_fonts[g_bundled_font_cnt].alias, alias, ARRAY_SIZE(g_bundled_fonts[0].alias) );
        if (actual_face[0])
            lstrcpynW( g_bundled_fonts[g_bundled_font_cnt].face, actual_face, ARRAY_SIZE(g_bundled_fonts[0].face) );
        g_bundled_font_cnt++;
    }
    ReleaseSRWLockExclusive( &g_bundled_fonts_lock );
}

static BOOL uwp_lookup_bundled_face( const WCHAR *alias_or_face, WCHAR *out_face, size_t cap )
{
    int k;
    BOOL found = FALSE;
    if (!alias_or_face || !alias_or_face[0]) return FALSE;
    AcquireSRWLockShared( &g_bundled_fonts_lock );
    for (k = 0; k < g_bundled_font_cnt; k++)
    {
        if ((g_bundled_fonts[k].alias[0] && !wcsicmp( g_bundled_fonts[k].alias, alias_or_face )) ||
            (g_bundled_fonts[k].face[0] && !wcsicmp( g_bundled_fonts[k].face, alias_or_face )))
        {
            if (g_bundled_fonts[k].face[0])
            {
                if (out_face && cap) lstrcpynW( out_face, g_bundled_fonts[k].face, cap );
                found = TRUE;
                break;
            }
        }
    }
    ReleaseSRWLockShared( &g_bundled_fonts_lock );
    return found;
}

BOOL uwp_is_bundled_font_face( const WCHAR *face )
{
    return uwp_lookup_bundled_face( face, NULL, 0 );
}

void uwp_resolve_font_family_for_text( const WCHAR *raw_spec, const WCHAR *text, WCHAR *out_face, size_t cap )
{
    WCHAR first_valid[64] = {0};
    WCHAR matched[64] = {0};
    const WCHAR *p;
    BOOL has_text = (text && text[0]);

    if (!out_face || !cap) return;
    lstrcpynW( out_face, L"Segoe UI", cap );
    if (!raw_spec || !raw_spec[0]) return;

    p = raw_spec;
    while (*p)
    {
        WCHAR seg[256] = {0}, cand[64] = {0};
        const WCHAR *comma = uwp_wstr_chr( p, L',' );
        const WCHAR *hash;
        size_t len = comma ? (size_t)(comma - p) : wcslen( p );

        if (len >= ARRAY_SIZE(seg)) len = ARRAY_SIZE(seg) - 1;
        memcpy( seg, p, len * sizeof(WCHAR) );
        seg[len] = 0;
        p = comma ? (comma + 1) : (p + len);

        /* trim leading/trailing whitespace */
        {
            WCHAR *s = seg;
            size_t sl;
            while (*s == L' ' || *s == L'\t') s++;
            sl = wcslen( s );
            while (sl > 0 && (s[sl - 1] == L' ' || s[sl - 1] == L'\t')) s[--sl] = 0;
            if (s != seg) memmove( seg, s, (sl + 1) * sizeof(WCHAR) );
        }
        if (!seg[0] || !wcsicmp( seg, L"XamlAutoFontFamily" )) continue;

        if (!wcsicmp( seg, L"SymbolThemeFontFamily" ))
        {
            if (!first_valid[0]) lstrcpynW( first_valid, L"Segoe MDL2 Assets", ARRAY_SIZE(first_valid) );
            if (has_text && !matched[0])
            {
                if (xaml_gpu_font_has_glyphs( L"Segoe Fluent Icons", text ))
                    lstrcpynW( matched, L"Segoe Fluent Icons", ARRAY_SIZE(matched) );
                else if (xaml_gpu_font_has_glyphs( L"Segoe MDL2 Assets", text ))
                    lstrcpynW( matched, L"Segoe MDL2 Assets", ARRAY_SIZE(matched) );
            }
            continue;
        }

        hash = uwp_wstr_chr( seg, L'#' );
        if (hash)
        {
            WCHAR font_path[256] = {0};
            const WCHAR *fam = hash + 1;
            size_t plen = (size_t)(hash - seg);
            while (*fam == L' ' || *fam == L'\t') fam++;
            if (plen >= ARRAY_SIZE(font_path)) plen = ARRAY_SIZE(font_path) - 1;
            memcpy( font_path, seg, plen * sizeof(WCHAR) );
            font_path[plen] = 0;
            if (font_path[0]) uwp_register_bundled_font_file( font_path, fam );
            if (fam[0])
            {
                if (!uwp_lookup_bundled_face( fam, cand, ARRAY_SIZE(cand) ))
                    lstrcpynW( cand, fam, ARRAY_SIZE(cand) );
            }
        }
        else
        {
            if (!uwp_lookup_bundled_face( seg, cand, ARRAY_SIZE(cand) ))
                lstrcpynW( cand, seg, ARRAY_SIZE(cand) );
        }

        if (cand[0])
        {
            if (!first_valid[0]) lstrcpynW( first_valid, cand, ARRAY_SIZE(first_valid) );
            if (has_text && !matched[0])
            {
                if (xaml_gpu_font_has_glyphs( cand, text ))
                    lstrcpynW( matched, cand, ARRAY_SIZE(matched) );
                else if (!wcsicmp( cand, L"Segoe Fluent Icons" ) &&
                         xaml_gpu_font_has_glyphs( L"Segoe MDL2 Assets", text ))
                    lstrcpynW( matched, L"Segoe MDL2 Assets", ARRAY_SIZE(matched) );
            }
        }
    }

    if (matched[0])
    {
        lstrcpynW( out_face, matched, cap );
        return;
    }

    if (has_text && text[0] >= 0xE000 && text[0] <= 0xF8FF)
    {
        WCHAR bundled[64] = {0};
        int k, cnt;
        AcquireSRWLockShared( &g_bundled_fonts_lock );
        cnt = g_bundled_font_cnt;
        ReleaseSRWLockShared( &g_bundled_fonts_lock );
        for (k = 0; k < cnt; k++)
        {
            AcquireSRWLockShared( &g_bundled_fonts_lock );
            lstrcpynW( bundled, g_bundled_fonts[k].face, ARRAY_SIZE(bundled) );
            ReleaseSRWLockShared( &g_bundled_fonts_lock );
            if (bundled[0] && xaml_gpu_font_has_glyphs( bundled, text ))
            {
                lstrcpynW( out_face, bundled, cap );
                return;
            }
        }
        if (xaml_gpu_font_has_glyphs( L"Segoe MDL2 Assets", text ))
        {
            lstrcpynW( out_face, L"Segoe MDL2 Assets", cap );
            return;
        }
    }

    if (first_valid[0])
        lstrcpynW( out_face, first_valid, cap );
}

void uwp_resolve_font_family( const WCHAR *raw_spec, WCHAR *out_face, size_t cap )
{
    uwp_resolve_font_family_for_text( raw_spec, NULL, out_face, cap );
}

const WCHAR *uwp_resolve_elem_font_family( const struct uwp_element *el, WCHAR *buf, size_t cap )
{
    const struct uwp_element *cur;
    const WCHAR *text = (el && uwp_has_text( el )) ? uwp_elem_text( el ) : NULL;
    int hops = 0;

    if (!buf || !cap) return L"Segoe UI";
    lstrcpynW( buf, L"Segoe UI", cap );
    for (cur = el; cur && hops < 6; cur = cur->parent, hops++)
    {
        const WCHAR *cur_ff = uwp_elem_font_family( cur );
        if (cur_ff[0] && wcsicmp( cur_ff, L"XamlAutoFontFamily" ))
        {
            uwp_resolve_font_family_for_text( cur_ff, text, buf, cap );
            return buf;
        }
        if (cur->kind == UWP_KIND_PAGE || cur->kind == UWP_KIND_FRAME) break;
    }
    if (el && ((el->class_flags & (UWP_CF_FONT_ICON | UWP_CF_SYMBOL_ICON)) ||
               (text && text[0] >= 0xE000 && text[0] <= 0xF8FF && text[1] == 0)))
    {
        uwp_resolve_font_family_for_text( L"SymbolThemeFontFamily", text, buf, cap );
    }
    return buf;
}

static HRESULT WINAPI uwp_ff_get_Source( void *iface, HSTRING *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *ff = uwp_elem_font_family( impl );
    const WCHAR *src = ff[0] ? ff : L"Segoe UI";
    if (!out) return E_POINTER;
    return WindowsCreateString( src, wcslen(src), out );
}

const void *uwp_font_family_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_ff_get_Source,
    [7 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_ff_factory_CreateInstanceWithName( void *iface, HSTRING family_name,
                                                             IInspectable *outer, IInspectable **inner, void **instance )
{
    HRESULT hr;
    if (!instance) return E_POINTER;
    *instance = NULL;
    hr = uwp_element_create( L"Windows.UI.Xaml.Media.FontFamily", outer, inner, instance );
    if (SUCCEEDED(hr) && *instance && family_name)
    {
        struct uwp_element *ff_el = uwp_elem_from_any( *instance );
        const WCHAR *raw = WindowsGetStringRawBuffer( family_name, NULL );
        if (ff_el && raw && raw[0])
        {
            WCHAR face[64] = {0};
            uwp_elem_set_font_family( ff_el, raw );
            uwp_resolve_font_family( raw, face, ARRAY_SIZE(face) );
            TRACE( "FontFamily::CreateInstanceWithName(%s) -> face=%s\n", debugstr_w(raw), debugstr_w(face) );
        }
    }
    return hr;
}

/* Phase A4e: the FontFamily factory/composable vtbl wrappers route slots
 * 0..2 through the dynamic factory's winrt_object flat core (canonical
 * identity/agile arms, fixed 2/1 refs); class-specific IIDs, tracker arms,
 * FTM and unknown IIDs fall back to uwp_cf_QI.  GetIids/RCN/TL quirks and
 * the slot-6/slot-7 composable layout stay in the historical callbacks. */
static HRESULT WINAPI uwp_ff_factory_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_class_factory *f = uwp_cf_from_any( iface );
    struct winrt_obj *core = uwp_dyn_factory_core( f );
    HRESULT hr;

    if (!out) return E_POINTER;
    if (!core) return uwp_cf_QI( (IActivationFactory *)iface, iid, out );
    hr = winrt_obj_qi( core, iface, iid, out );
    if (hr != E_NOINTERFACE) return hr;
    return uwp_cf_QI( (IActivationFactory *)iface, iid, out );
}

static ULONG WINAPI uwp_ff_factory_AddRef( void *iface )
{
    struct winrt_obj *core = uwp_dyn_factory_core( uwp_cf_from_any( iface ) );
    if (!core) return uwp_cf_AddRef( (IActivationFactory *)iface );
    return winrt_obj_addref( core );
}

static ULONG WINAPI uwp_ff_factory_Release( void *iface )
{
    struct winrt_obj *core = uwp_dyn_factory_core( uwp_cf_from_any( iface ) );
    if (!core) return uwp_cf_Release( (IActivationFactory *)iface );
    return winrt_obj_release( core );
}

const void *uwp_font_family_factory_vtbl[16] =
{
    [0] = uwp_ff_factory_QI,
    [1] = uwp_ff_factory_AddRef,
    [2] = uwp_ff_factory_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_ff_factory_CreateInstanceWithName,
    [7 ... 15] = uwp_generic_noop,
};

/* IFontFamilyFactory derives from IActivationFactory (UWP {d5603377} and
 * WinUI3/camera {52ad7af9} both hit this face): slot 6 is the inherited
 * ActivateInstance and the named CreateInstance(HSTRING, outer, inner, out)
 * shifts to slot 7.  Camera's XamlTypeInfo calls slot 6 with ActivateInstance
 * semantics; serving the 4-arg CreateInstanceWithName there made the call
 * read the out-slot as the HSTRING name and E_POINTER out of the stale
 * inner/instance registers (camera failfast exit 7 @4s). */
const void *uwp_font_family_comp_act_vtbl[64] =
{
    [0] = uwp_ff_factory_QI,
    [1] = uwp_ff_factory_AddRef,
    [2] = uwp_ff_factory_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_cf_ActivateInstance,
    [7] = uwp_ff_factory_CreateInstanceWithName,
    [8 ... 63] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_fi_get_FontWeight( void *iface, WORD *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->font_weight > 0) ? (WORD)impl->font_weight : 400;
    return S_OK;
}

static HRESULT WINAPI uwp_fi_put_FontWeight( void *iface, WORD val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) impl->font_weight = val;
    return S_OK;
}

const void *uwp_font_icon_vtbl[24] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_tb_get_Text,           /* get_Glyph */
    [7] = uwp_tb_put_Text,           /* put_Glyph */
    [8] = uwp_ctrl_get_FontSize,     /* get_FontSize */
    [9] = uwp_ctrl_put_FontSize,     /* put_FontSize */
    [10] = uwp_ctrl_get_FontFamily,  /* get_FontFamily */
    [11] = uwp_ctrl_put_FontFamily,  /* put_FontFamily */
    [12] = uwp_fi_get_FontWeight,    /* get_FontWeight */
    [13] = uwp_fi_put_FontWeight,    /* put_FontWeight */
    [14 ... 23] = uwp_generic_noop,
};
