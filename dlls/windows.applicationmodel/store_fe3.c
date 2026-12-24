/* WinRT Windows.ApplicationModel Implementation - Store DisplayCatalog / FE3 / PackageManager worker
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "private.h"
#include "winhttp.h"
#include "winreg.h"
#include "asyncinfo.h"
#define WIDL_using_Windows_Management_Deployment
#include "windows.management.deployment.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(model);

static const GUID IID_IUriRuntimeClassFactory_local =
    { 0x44a9796f, 0x723e, 0x4fdf, { 0xa2, 0x18, 0x03, 0x3e, 0x75, 0xb0, 0xc0, 0x84 } };
static const GUID IID_IPackageManager_local =
    { 0x9a7d4b65, 0x5e8f, 0x4fc7, { 0xa2, 0xe5, 0x7f, 0x69, 0x25, 0xcb, 0x8b, 0x53 } };
static const GUID IID_IAsyncInfo_local =
    { 0x00000036, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const GUID IID_IIterator_Uri_local =
    { 0x1c157d0f, 0x5efe, 0x5cec, { 0xbb, 0xd6, 0x0c, 0x6c, 0xe9, 0xaf, 0x07, 0xa5 } };

#define FE3_MAX_DEPS 32

struct fe3_candidate
{
    char update_id[128];
    char revision[32];
    char num_id[32];
    char moniker[256];
    char pkg_name[192];
    char pkg_family[256];
    char arch[32];
    WORD ver[4];
    char digest[128];
    char file_guid[64];
    char file_ext[32];
    UINT64 file_size;
    BOOL is_framework;
    BOOL is_bundle;
    BOOL is_encrypted;
    WCHAR url[2048];
    WCHAR local_path[MAX_PATH];
};

static BOOL app_install_check_control( struct app_install_item_impl *item )
{
    for (;;)
    {
        BOOL canceled, paused;
        EnterCriticalSection( &app_install_cs );
        canceled = item->canceled;
        paused = item->paused;
        LeaveCriticalSection( &app_install_cs );
        if (canceled) return FALSE;
        if (!paused) return TRUE;
        Sleep( 100 );
    }
}

static BOOL app_install_http_request( const WCHAR *method, const WCHAR *url, const WCHAR *content_type,
                                      const char *req_body, DWORD req_len, char **resp_out, DWORD *resp_len_out )
{
    URL_COMPONENTSW uc;
    WCHAR host[256], path[2048];
    HINTERNET hSession = NULL, hConnect = NULL, hRequest = NULL;
    DWORD flags = 0, total = 0, cap = 16384, avail = 0, read_bytes = 0;
    char *buf = NULL;
    BOOL ok = FALSE;

    *resp_out = NULL;
    if (resp_len_out) *resp_len_out = 0;

    memset( &uc, 0, sizeof(uc) );
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host;
    uc.dwHostNameLength = ARRAY_SIZE(host);
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = ARRAY_SIZE(path);
    if (!WinHttpCrackUrl( url, 0, 0, &uc )) return FALSE;

    hSession = WinHttpOpen( L"WineStore/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 );
    if (!hSession) goto done;
    WinHttpSetTimeouts( hSession, 15000, 15000, 30000, 30000 );

    hConnect = WinHttpConnect( hSession, host, uc.nPort, 0 );
    if (!hConnect) goto done;

    if (uc.nScheme == INTERNET_SCHEME_HTTPS) flags |= WINHTTP_FLAG_SECURE;
    hRequest = WinHttpOpenRequest( hConnect, method, path, NULL, WINHTTP_NO_REFERER,
                                   WINHTTP_DEFAULT_ACCEPT_TYPES, flags );
    if (!hRequest) goto done;

    if (content_type)
    {
        WCHAR hdr[256];
        swprintf( hdr, ARRAY_SIZE(hdr), L"Content-Type: %s\r\n", content_type );
        WinHttpAddRequestHeaders( hRequest, hdr, -1L, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE );
    }

    if (!WinHttpSendRequest( hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                             (LPVOID)req_body, req_len, req_len, 0 ))
        goto done;
    if (!WinHttpReceiveResponse( hRequest, NULL )) goto done;

    buf = malloc( cap );
    if (!buf) goto done;

    for (;;)
    {
        avail = 0;
        if (!WinHttpQueryDataAvailable( hRequest, &avail )) break;
        if (!avail) { ok = TRUE; break; }
        if (total + avail + 1 > 8 * 1024 * 1024) { ok = TRUE; break; }
        if (total + avail + 1 > cap)
        {
            DWORD new_cap = cap * 2;
            char *nb;
            while (new_cap < total + avail + 1) new_cap *= 2;
            nb = realloc( buf, new_cap );
            if (!nb) goto done;
            buf = nb;
            cap = new_cap;
        }
        read_bytes = 0;
        if (!WinHttpReadData( hRequest, buf + total, avail, &read_bytes )) break;
        if (!read_bytes) { ok = TRUE; break; }
        total += read_bytes;
    }

    if (ok)
    {
        buf[total] = '\0';
        *resp_out = buf;
        if (resp_len_out) *resp_len_out = total;
        buf = NULL;
    }

done:
    free( buf );
    if (hRequest) WinHttpCloseHandle( hRequest );
    if (hConnect) WinHttpCloseHandle( hConnect );
    if (hSession) WinHttpCloseHandle( hSession );
    return ok;
}

static BOOL app_install_extract_between( const char *haystack, const char *start_tok, const char *end_tok,
                                         char *out, SIZE_T out_cap )
{
    const char *p, *q;
    SIZE_T len;

    if (!haystack || !start_tok || !end_tok || !out || !out_cap) return FALSE;
    p = strstr( haystack, start_tok );
    if (!p) return FALSE;
    p += strlen( start_tok );
    q = strstr( p, end_tok );
    if (!q) return FALSE;
    len = (SIZE_T)(q - p);
    if (len >= out_cap) len = out_cap - 1;
    memcpy( out, p, len );
    out[len] = '\0';
    return len > 0;
}

static void app_install_xml_unescape_amp( char *s )
{
    char *r = s, *w = s;
    while (*r)
    {
        if (!strncmp( r, "&amp;", 5 ))
        {
            *w++ = '&';
            r += 5;
        }
        else *w++ = *r++;
    }
    *w = '\0';
}

static void app_install_xml_unescape_all( char *s )
{
    char *r = s, *w = s;
    while (*r)
    {
        if (*r == '&')
        {
            if (!strncmp( r, "&lt;", 4 )) { *w++ = '<'; r += 4; continue; }
            if (!strncmp( r, "&gt;", 4 )) { *w++ = '>'; r += 4; continue; }
            if (!strncmp( r, "&quot;", 6 )) { *w++ = '"'; r += 6; continue; }
            if (!strncmp( r, "&apos;", 6 )) { *w++ = '\''; r += 6; continue; }
            if (!strncmp( r, "&amp;", 5 )) { *w++ = '&'; r += 5; continue; }
        }
        *w++ = *r++;
    }
    *w = '\0';
}

static void fe3_parse_ver_a( const char *s, WORD v[4] )
{
    int i;
    v[0] = v[1] = v[2] = v[3] = 0;
    for (i = 0; i < 4 && s && *s; i++)
    {
        char *end = NULL;
        unsigned long n = strtoul( s, &end, 10 );
        if (!end || end == s) break;
        v[i] = (WORD)n;
        s = end;
        if (*s == '.') s++;
        else break;
    }
}

static void fe3_parse_ver_w( const WCHAR *s, WORD v[4] )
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

static int fe3_cmp_ver( const WORD a[4], const WORD b[4] )
{
    int i;
    for (i = 0; i < 4; i++)
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}

static int fe3_arch_score_a( const char *arch )
{
    if (!arch || !arch[0]) return 0;
#ifdef _WIN64
    if (!stricmp( arch, "x64" )) return 3;
    if (!stricmp( arch, "neutral" )) return 2;
    if (!stricmp( arch, "x86" )) return 1;
#else
    if (!stricmp( arch, "x86" )) return 3;
    if (!stricmp( arch, "neutral" )) return 2;
#endif
    return 0;
}

static void fe3_parse_moniker( struct fe3_candidate *c )
{
    const char *u1, *u2, *u3, *last_u;
    SIZE_T nlen, alen;

    c->pkg_name[0] = 0;
    c->pkg_family[0] = 0;
    c->arch[0] = 0;
    memset( c->ver, 0, sizeof(c->ver) );
    if (!c->moniker[0]) return;

    u1 = strchr( c->moniker, '_' );
    if (!u1)
    {
        lstrcpynA( c->pkg_name, c->moniker, sizeof(c->pkg_name) );
        return;
    }
    nlen = (SIZE_T)(u1 - c->moniker);
    if (nlen >= sizeof(c->pkg_name)) nlen = sizeof(c->pkg_name) - 1;
    memcpy( c->pkg_name, c->moniker, nlen );
    c->pkg_name[nlen] = 0;

    u2 = strchr( u1 + 1, '_' );
    fe3_parse_ver_a( u1 + 1, c->ver );
    if (u2)
    {
        u3 = strchr( u2 + 1, '_' );
        alen = u3 ? (SIZE_T)(u3 - (u2 + 1)) : strlen( u2 + 1 );
        if (alen >= sizeof(c->arch)) alen = sizeof(c->arch) - 1;
        memcpy( c->arch, u2 + 1, alen );
        c->arch[alen] = 0;
    }
    last_u = strrchr( c->moniker, '_' );
    if (last_u && last_u > u1 && last_u[1])
        snprintf( c->pkg_family, sizeof(c->pkg_family), "%s_%s", c->pkg_name, last_u + 1 );
}

static BOOL fe3_substr_ci( const char *haystack, const char *limit, const char *needle )
{
    SIZE_T nlen = strlen( needle );
    const char *p;
    for (p = haystack; p && (!limit || p + nlen <= limit) && *p; p++)
    {
        if (!strnicmp( p, needle, nlen )) return TRUE;
    }
    return FALSE;
}

static BOOL fe3_parse_extended_files( const char *ext_section, struct fe3_candidate *c, BOOL *ext_is_fw )
{
    char id_tag[64];
    const char *u_blk, *u_end, *p;
    BOOL got_pkg = FALSE;

    if (ext_is_fw) *ext_is_fw = FALSE;
    if (!ext_section || !c->num_id[0]) return FALSE;
    snprintf( id_tag, sizeof(id_tag), "<ID>%s</ID>", c->num_id );
    u_blk = strstr( ext_section, id_tag );
    if (!u_blk || !(u_end = strstr( u_blk, "</Update>" ))) return FALSE;

    if (ext_is_fw && fe3_substr_ci( u_blk, u_end, "IsAppxFramework=\"true\"" ))
        *ext_is_fw = TRUE;

    p = u_blk;
    while ((p = strstr( p, "<File " )) != NULL && p < u_end)
    {
        const char *gt = strchr( p, '>' );
        char fname[256] = {0}, digest[128] = {0}, sz_str[32] = {0}, patch_type[64] = {0};
        const char *dot;
        if (!gt || gt > u_end) break;

        app_install_extract_between( p, "FileName=\"", "\"", fname, sizeof(fname) );
        if (strstr( p, "PatchingType=\"" ) && strstr( p, "PatchingType=\"" ) < gt)
            app_install_extract_between( p, "PatchingType=\"", "\"", patch_type, sizeof(patch_type) );
        if (strstr( p, "Digest=\"" ) && strstr( p, "Digest=\"" ) < gt)
            app_install_extract_between( p, "Digest=\"", "\"", digest, sizeof(digest) );
        if (strstr( p, "Size=\"" ) && strstr( p, "Size=\"" ) < gt)
            app_install_extract_between( p, "Size=\"", "\"", sz_str, sizeof(sz_str) );

        dot = strrchr( fname, '.' );
        if (fname[0] && dot && stricmp( dot, ".cab" ) && stricmp( patch_type, "DynamicMetadata" ))
        {
            if (!stricmp( dot, ".eappxbundle" ) || !stricmp( dot, ".emsixbundle" ) ||
                !stricmp( dot, ".eappx" ) || !stricmp( dot, ".emsix" ))
            {
                c->is_encrypted = TRUE;
            }
            else if (!stricmp( dot, ".msixbundle" ) || !stricmp( dot, ".appxbundle" ) ||
                     !stricmp( dot, ".msix" ) || !stricmp( dot, ".appx" ))
            {
                SIZE_T glen = (SIZE_T)(dot - fname);
                if (!stricmp( dot, ".msixbundle" ) || !stricmp( dot, ".appxbundle" ))
                    c->is_bundle = TRUE;
                lstrcpynA( c->file_ext, dot, sizeof(c->file_ext) );
                if (glen >= sizeof(c->file_guid)) glen = sizeof(c->file_guid) - 1;
                memcpy( c->file_guid, fname, glen );
                c->file_guid[glen] = 0;
                lstrcpynA( c->digest, digest, sizeof(c->digest) );
                c->file_size = sz_str[0] ? _strtoui64( sz_str, NULL, 10 ) : 0;
                got_pkg = TRUE;
                break;
            }
        }
        p = gt + 1;
    }
    return got_pkg && !c->is_encrypted;
}

static BOOL fe3_is_framework_installed( const struct fe3_candidate *c )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    WCHAR dep_name[192], key_name[512], subkey[640], pkg_path[MAX_PATH];
    SIZE_T dep_len;
    int cand_arch;
    DWORD r, i;

    if (!c->pkg_name[0]) return FALSE;
    MultiByteToWideChar( CP_UTF8, 0, c->pkg_name, -1, dep_name, ARRAY_SIZE(dep_name) );
    dep_len = lstrlenW( dep_name );
    cand_arch = fe3_arch_score_a( c->arch );

    for (r = 0; r < ARRAY_SIZE(roots); r++)
    {
        HKEY hkey;
        if (RegOpenKeyExW( roots[r], L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages",
                           0, KEY_READ, &hkey ) != ERROR_SUCCESS)
            continue;

        for (i = 0; ; i++)
        {
            DWORD klen = ARRAY_SIZE(key_name);
            const WCHAR *p1, *p2, *p3;
            WORD reg_ver[4];
            int reg_arch = 2;
            HKEY sub;
            DWORD type = 0, fw = 0, sz;

            if (RegEnumKeyExW( hkey, i, key_name, &klen, NULL, NULL, NULL, NULL ) != ERROR_SUCCESS)
                break;
            if (wcsnicmp( key_name, dep_name, dep_len ) || key_name[dep_len] != L'_')
                continue;

            p1 = key_name + dep_len;
            fe3_parse_ver_w( p1 + 1, reg_ver );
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
            if (fe3_cmp_ver( reg_ver, c->ver ) < 0) continue;

            swprintf( subkey, ARRAY_SIZE(subkey),
                      L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages\\%ls", key_name );
            if (RegOpenKeyExW( roots[r], subkey, 0, KEY_READ, &sub ) != ERROR_SUCCESS)
                continue;

            sz = sizeof(fw);
            type = 0;
            fw = 0;
            RegQueryValueExW( sub, L"Framework", NULL, &type, (BYTE *)&fw, &sz );
            pkg_path[0] = 0;
            sz = sizeof(pkg_path);
            type = 0;
            if (RegQueryValueExW( sub, L"PackagePath", NULL, &type, (BYTE *)pkg_path, &sz ) != ERROR_SUCCESS || !pkg_path[0])
            {
                sz = sizeof(pkg_path);
                type = 0;
                if (RegQueryValueExW( sub, L"FrameworkPath", NULL, &type, (BYTE *)pkg_path, &sz ) != ERROR_SUCCESS || !pkg_path[0])
                {
                    sz = sizeof(pkg_path);
                    type = 0;
                    RegQueryValueExW( sub, L"PackageRootPath", NULL, &type, (BYTE *)pkg_path, &sz );
                }
            }
            RegCloseKey( sub );

            if (fw == 1 && pkg_path[0] && GetFileAttributesW( pkg_path ) != INVALID_FILE_ATTRIBUTES)
            {
                RegCloseKey( hkey );
                TRACE( "Skipping already-registered framework %s (%s)\n", debugstr_w(key_name), debugstr_w(pkg_path) );
                return TRUE;
            }
        }
        RegCloseKey( hkey );
    }
    return FALSE;
}

static BOOL fe3_fetch_file_urls( struct fe3_candidate *cands, DWORD count )
{
    char *soap_body, *ids_xml, *resp = NULL;
    SIZE_T ids_cap = 16384, ids_len = 0, soap_cap;
    const char *scan;
    DWORD i;

    if (!count) return TRUE;
    ids_xml = malloc( ids_cap );
    if (!ids_xml) return FALSE;
    ids_xml[0] = 0;

    for (i = 0; i < count; i++)
    {
        char item_xml[384];
        int n = snprintf( item_xml, sizeof(item_xml),
                          "<UpdateIdentity><UpdateID>%s</UpdateID><RevisionNumber>%s</RevisionNumber></UpdateIdentity>",
                          cands[i].update_id, cands[i].revision );
        if (n > 0 && ids_len + (SIZE_T)n + 1 < ids_cap)
        {
            memcpy( ids_xml + ids_len, item_xml, (SIZE_T)n + 1 );
            ids_len += (SIZE_T)n;
        }
    }

    soap_cap = ids_len + 4096;
    soap_body = malloc( soap_cap );
    if (!soap_body) { free( ids_xml ); return FALSE; }

    snprintf( soap_body, soap_cap,
        "<s:Envelope xmlns:a=\"http://www.w3.org/2005/08/addressing\" xmlns:s=\"http://www.w3.org/2003/05/soap-envelope\">"
        "<s:Header>"
        "<a:Action s:mustUnderstand=\"1\">http://www.microsoft.com/SoftwareDistribution/Server/ClientWebService/GetExtendedUpdateInfo2</a:Action>"
        "<a:MessageID>urn:uuid:11111111-2222-3333-4444-555555555557</a:MessageID>"
        "<a:To s:mustUnderstand=\"1\">https://fe3.delivery.mp.microsoft.com/ClientWebService/client.asmx/secured</a:To>"
        "<o:Security s:mustUnderstand=\"1\" xmlns:o=\"http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-secext-1.0.xsd\">"
        "<wuws:WindowsUpdateTicketsToken wsu:id=\"ClientMSA\" xmlns:wsu=\"http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-utility-1.0.xsd\" xmlns:wuws=\"http://schemas.microsoft.com/msus/2014/10/WindowsUpdateAuthorization\">"
        "<TicketType Name=\"MSA\" Version=\"1.0\" Policy=\"MBI_SSL\"/>"
        "</wuws:WindowsUpdateTicketsToken>"
        "</o:Security>"
        "</s:Header>"
        "<s:Body><GetExtendedUpdateInfo2 xmlns=\"http://www.microsoft.com/SoftwareDistribution/Server/ClientWebService\">"
        "<updateIDs>%s</updateIDs>"
        "<infoTypes><XmlUpdateFragmentType>FileUrl</XmlUpdateFragmentType></infoTypes>"
        "<deviceAttributes>E:BranchReadinessLevel=CBB&amp;CurrentBranch=19041&amp;FlightRing=Retail&amp;OSArchitecture=AMD64&amp;OSVersion=10.0.19041.1&amp;DeviceFamily=Windows.Desktop</deviceAttributes>"
        "</GetExtendedUpdateInfo2></s:Body></s:Envelope>",
        ids_xml );
    free( ids_xml );

    if (!app_install_http_request( L"POST",
            L"https://fe3.delivery.mp.microsoft.com/ClientWebService/client.asmx/secured",
            L"application/soap+xml; charset=utf-8",
            soap_body, (DWORD)strlen(soap_body), &resp, NULL ))
    {
        free( soap_body );
        return FALSE;
    }
    free( soap_body );

    scan = resp;
    while ((scan = strstr( scan, "<FileLocation>" )) != NULL)
    {
        const char *end = strstr( scan, "</FileLocation>" );
        char loc_digest[128] = {0}, loc_url[2048] = {0};
        if (!end) break;

        if (strstr( scan, "<FileDigest>" ) && strstr( scan, "<FileDigest>" ) < end)
            app_install_extract_between( scan, "<FileDigest>", "</FileDigest>", loc_digest, sizeof(loc_digest) );
        if (strstr( scan, "<Url>" ) && strstr( scan, "<Url>" ) < end)
            app_install_extract_between( scan, "<Url>", "</Url>", loc_url, sizeof(loc_url) );
        app_install_xml_unescape_amp( loc_url );

        if (loc_url[0])
        {
            BOOL is_tlu = (strstr( loc_url, "tlu.dl.delivery.mp.microsoft.com" ) != NULL);
            for (i = 0; i < count; i++)
            {
                BOOL match = FALSE;
                if (cands[i].digest[0] && loc_digest[0] && !strcmp( cands[i].digest, loc_digest ))
                    match = TRUE;
                else if (cands[i].file_guid[0] && strstr( loc_url, cands[i].file_guid ))
                    match = TRUE;
                else if (count == 1)
                    match = TRUE;

                if (match && (!cands[i].url[0] || is_tlu))
                {
                    MultiByteToWideChar( CP_UTF8, 0, loc_url, -1, cands[i].url, ARRAY_SIZE(cands[i].url) );
                    if (count > 1) break;
                }
            }
        }
        scan = end + 15;
    }
    free( resp );

    /* Per-UpdateIdentity fallback for any item missing from batched response */
    if (count > 1)
    {
        for (i = 0; i < count; i++)
        {
            if (!cands[i].url[0])
                fe3_fetch_file_urls( &cands[i], 1 );
        }
    }
    return TRUE;
}

static BOOL app_install_resolve_store_packages( const WCHAR *product_id, WCHAR *pfn_out, SIZE_T pfn_cap,
                                                struct fe3_candidate *main_out,
                                                struct fe3_candidate *deps_out, DWORD *dep_count_out )
{
    WCHAR dc_url[512];
    char *resp = NULL;
    char wu_cat[128], pfn_utf8[256] = {0}, enc_cookie[4096], exp_cookie[128];
    char *soap_body = NULL;
    const char *scan;
    struct fe3_candidate all_needed[FE3_MAX_DEPS + 1];
    DWORD needed_deps = 0, i;
    BOOL have_main = FALSE;
    int main_score = -1;

    if (pfn_out && pfn_cap) pfn_out[0] = 0;
    *dep_count_out = 0;
    memset( main_out, 0, sizeof(*main_out) );
    if (!product_id || !product_id[0]) return FALSE;

    if (!wcsnicmp( product_id, L"http://", 7 ) ||
        !wcsnicmp( product_id, L"https://", 8 ) ||
        !wcsnicmp( product_id, L"file://", 7 ))
    {
        lstrcpynW( main_out->url, product_id, ARRAY_SIZE(main_out->url) );
        strcpy( main_out->file_ext, ".msixbundle" );
        return TRUE;
    }

    /* 1. DisplayCatalog -> WuCategoryId */
    {
        WCHAR clean_id[128], *slash;
        lstrcpynW( clean_id, product_id, ARRAY_SIZE(clean_id) );
        if ((slash = wcschr( clean_id, L'/' ))) *slash = 0;
        swprintf( dc_url, ARRAY_SIZE(dc_url),
                  L"https://displaycatalog.mp.microsoft.com/v7.0/products?bigIds=%s&market=US&languages=en-us",
                  clean_id );
    }
    if (!app_install_http_request( L"GET", dc_url, NULL, NULL, 0, &resp, NULL ))
    {
        WARN( "DisplayCatalog request failed for %s\n", debugstr_w(product_id) );
        return FALSE;
    }
    if (!app_install_extract_between( resp, "\"WuCategoryId\":\"", "\"", wu_cat, sizeof(wu_cat) ))
    {
        WARN( "WuCategoryId not found for %s\n", debugstr_w(product_id) );
        free( resp );
        return FALSE;
    }
    if (app_install_extract_between( resp, "\"PackageFamilyName\":\"", "\"", pfn_utf8, sizeof(pfn_utf8) ) &&
        pfn_utf8[0] && pfn_out && pfn_cap)
    {
        MultiByteToWideChar( CP_UTF8, 0, pfn_utf8, -1, pfn_out, (int)pfn_cap );
    }
    free( resp );
    resp = NULL;
    TRACE( "Resolved %s -> WuCategoryId=%s PFN=%s\n", debugstr_w(product_id), debugstr_a(wu_cat), debugstr_a(pfn_utf8) );

    /* 2. FE3 GetCookie */
    {
        static const char get_cookie_soap[] =
            "<s:Envelope xmlns:a=\"http://www.w3.org/2005/08/addressing\" xmlns:s=\"http://www.w3.org/2003/05/soap-envelope\">"
            "<s:Header>"
            "<a:Action s:mustUnderstand=\"1\">http://www.microsoft.com/SoftwareDistribution/Server/ClientWebService/GetCookie</a:Action>"
            "<a:MessageID>urn:uuid:11111111-2222-3333-4444-555555555555</a:MessageID>"
            "<a:To s:mustUnderstand=\"1\">https://fe3.delivery.mp.microsoft.com/ClientWebService/client.asmx</a:To>"
            "<o:Security s:mustUnderstand=\"1\" xmlns:o=\"http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-secext-1.0.xsd\">"
            "<wuws:WindowsUpdateTicketsToken wsu:id=\"ClientMSA\" xmlns:wsu=\"http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-utility-1.0.xsd\" xmlns:wuws=\"http://schemas.microsoft.com/msus/2014/10/WindowsUpdateAuthorization\">"
            "<TicketType Name=\"MSA\" Version=\"1.0\" Policy=\"MBI_SSL\"/>"
            "</wuws:WindowsUpdateTicketsToken>"
            "</o:Security>"
            "</s:Header>"
            "<s:Body><GetCookie xmlns=\"http://www.microsoft.com/SoftwareDistribution/Server/ClientWebService\"/></s:Body>"
            "</s:Envelope>";

        if (!app_install_http_request( L"POST",
                L"https://fe3.delivery.mp.microsoft.com/ClientWebService/client.asmx",
                L"application/soap+xml; charset=utf-8",
                get_cookie_soap, (DWORD)strlen(get_cookie_soap), &resp, NULL ))
        {
            WARN( "FE3 GetCookie failed for %s\n", debugstr_w(product_id) );
            return FALSE;
        }
        if (!app_install_extract_between( resp, "<EncryptedData>", "</EncryptedData>", enc_cookie, sizeof(enc_cookie) ) ||
            !app_install_extract_between( resp, "<Expiration>", "</Expiration>", exp_cookie, sizeof(exp_cookie) ))
        {
            WARN( "FE3 GetCookie missing cookie data\n" );
            free( resp );
            return FALSE;
        }
        free( resp );
        resp = NULL;
    }

    /* 3. FE3 SyncUpdates */
    soap_body = malloc( 16384 );
    if (!soap_body) return FALSE;
    snprintf( soap_body, 16384,
        "<s:Envelope xmlns:a=\"http://www.w3.org/2005/08/addressing\" xmlns:s=\"http://www.w3.org/2003/05/soap-envelope\">"
        "<s:Header>"
        "<a:Action s:mustUnderstand=\"1\">http://www.microsoft.com/SoftwareDistribution/Server/ClientWebService/SyncUpdates</a:Action>"
        "<a:MessageID>urn:uuid:11111111-2222-3333-4444-555555555556</a:MessageID>"
        "<a:To s:mustUnderstand=\"1\">https://fe3.delivery.mp.microsoft.com/ClientWebService/client.asmx</a:To>"
        "<o:Security s:mustUnderstand=\"1\" xmlns:o=\"http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-secext-1.0.xsd\">"
        "<wuws:WindowsUpdateTicketsToken wsu:id=\"ClientMSA\" xmlns:wsu=\"http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-utility-1.0.xsd\" xmlns:wuws=\"http://schemas.microsoft.com/msus/2014/10/WindowsUpdateAuthorization\">"
        "<TicketType Name=\"MSA\" Version=\"1.0\" Policy=\"MBI_SSL\"/>"
        "</wuws:WindowsUpdateTicketsToken>"
        "</o:Security>"
        "</s:Header>"
        "<s:Body><SyncUpdates xmlns=\"http://www.microsoft.com/SoftwareDistribution/Server/ClientWebService\">"
        "<cookie><Expiration>%s</Expiration><EncryptedData>%s</EncryptedData></cookie>"
        "<parameters>"
        "<ExpressQuery>false</ExpressQuery>"
        "<InstalledNonLeafUpdateIDs><int>1</int><int>2</int><int>3</int><int>11</int><int>19</int><int>2359974</int><int>5169044</int><int>8788830</int><int>23110993</int><int>23110994</int><int>59830006</int><int>59830007</int><int>59830008</int><int>60484010</int><int>62450018</int><int>62450019</int><int>62450020</int><int>98959022</int><int>98959023</int><int>98959024</int><int>98959025</int><int>98959026</int><int>129905029</int><int>130040030</int><int>130040031</int><int>130040032</int><int>130040033</int><int>138372035</int><int>138372036</int><int>139536037</int><int>158941041</int><int>158941042</int><int>158941043</int><int>158941044</int></InstalledNonLeafUpdateIDs>"
        "<OtherCachedUpdateIDs/>"
        "<SkipSoftwareSync>false</SkipSoftwareSync>"
        "<NeedTwoGroupOutOfScopeUpdates>true</NeedTwoGroupOutOfScopeUpdates>"
        "<FilterAppCategoryIds><CategoryIdentifier><Id>%s</Id></CategoryIdentifier></FilterAppCategoryIds>"
        "<TreatAppCategoryIdsAsInstalled>true</TreatAppCategoryIdsAsInstalled>"
        "<AlsoPerformRegularSync>false</AlsoPerformRegularSync>"
        "<ComputerSpec/>"
        "<ExtendedUpdateInfoParameters><XmlUpdateFragmentTypes><XmlUpdateFragmentType>Extended</XmlUpdateFragmentType></XmlUpdateFragmentTypes><Locales><string>en-US</string></Locales></ExtendedUpdateInfoParameters>"
        "<ClientPreferredLanguages><string>en-US</string></ClientPreferredLanguages>"
        "<ProductsParameters><SyncCurrentVersionOnly>false</SyncCurrentVersionOnly><DeviceAttributes>E:BranchReadinessLevel=CBB&amp;DchuNvidiaGrfxExists=1&amp;ProcessorIdentifier=Intel64%%20Family%%206&amp;CurrentBranch=19041&amp;DataVer_RS5=1942&amp;FlightRing=Retail&amp;AttrDataVer=57&amp;InstallLanguage=en-US&amp;DchuAmdGrfxExists=1&amp;OSUILocale=en-US&amp;InstallationType=Client&amp;FlightingBranchName=&amp;OSSkuId=48&amp;GStatus=2&amp;ProcessorManufacturer=GenuineIntel&amp;AppVer=10.0.19041.1&amp;OSArchitecture=AMD64&amp;UpdateManagementGroup=2&amp;IsDeviceRetailDemo=0&amp;HidOverGattReg=C%%3A%%5CWINDOWS%%5CSystem32%%5CDriverStore%%5CFileRepository%%5Chidbthle.inf_amd64_467f181075371c89%%5CMicrosoft.Bluetooth.Profiles.HidOverGatt.dll&amp;IsFlightingEnabled=0&amp;DchuIntelGrfxExists=1&amp;TelemetryLevel=1&amp;DefaultUserRegion=244&amp;DeferFeatureUpdatePeriodInDays=365&amp;Bios=Unknown&amp;WuClientVer=10.0.19041.1&amp;PausedFeatureStatus=1&amp;Steam=URL%%3Asteam%%20protocol&amp;Free=8to16&amp;OSVersion=10.0.19041.1&amp;DeviceFamily=Windows.Desktop</DeviceAttributes><CallerAttributes>E:Interactive=1&amp;IsSeeker=1&amp;Acquisition=1&amp;SheddingAware=1&amp;Id=Acquisition%%3BMicrosoft.WindowsStore_8wekyb3d8bbwe&amp;</CallerAttributes><Products/></ProductsParameters>"
        "</parameters></SyncUpdates></s:Body></s:Envelope>",
        exp_cookie, enc_cookie, wu_cat );

    if (!app_install_http_request( L"POST",
            L"https://fe3.delivery.mp.microsoft.com/ClientWebService/client.asmx",
            L"application/soap+xml; charset=utf-8",
            soap_body, (DWORD)strlen(soap_body), &resp, NULL ))
    {
        WARN( "FE3 SyncUpdates failed for %s\n", debugstr_w(product_id) );
        free( soap_body );
        return FALSE;
    }
    free( soap_body );

    app_install_xml_unescape_all( resp );

    {
        const char *ext_section = strstr( resp, "<ExtendedUpdateInfo>" );
        struct fe3_candidate dep_cands[FE3_MAX_DEPS];
        DWORD cand_dep_count = 0;

        memset( dep_cands, 0, sizeof(dep_cands) );
        scan = resp;
        while ((scan = strstr( scan, "<UpdateInfo>" )) != NULL)
        {
            const char *end = strstr( scan, "</UpdateInfo>" );
            const char *sec;
            if (!end) break;
            sec = strstr( scan, "SecuredFragment" );
            if (sec && sec < end)
            {
                const char *uid_p = strstr( scan, "UpdateID=\"" );
                const char *rev_p = strstr( scan, "RevisionNumber=\"" );
                const char *mon_p = strstr( scan, "PackageMoniker=\"" );
                struct fe3_candidate cand;
                BOOL ext_is_fw = FALSE;

                memset( &cand, 0, sizeof(cand) );
                if (uid_p && uid_p < end && rev_p && rev_p < end &&
                    app_install_extract_between( uid_p, "UpdateID=\"", "\"", cand.update_id, sizeof(cand.update_id) ) &&
                    app_install_extract_between( rev_p, "RevisionNumber=\"", "\"", cand.revision, sizeof(cand.revision) ))
                {
                    if (mon_p && mon_p < end)
                        app_install_extract_between( mon_p, "PackageMoniker=\"", "\"", cand.moniker, sizeof(cand.moniker) );
                    if (strstr( scan, "<ID>" ) && strstr( scan, "<ID>" ) < end)
                        app_install_extract_between( scan, "<ID>", "</ID>", cand.num_id, sizeof(cand.num_id) );

                    fe3_parse_moniker( &cand );
                    if (!fe3_parse_extended_files( ext_section, &cand, &ext_is_fw ))
                    {
                        scan = end + 13;
                        continue;
                    }

                    if (ext_is_fw ||
                        fe3_substr_ci( scan, end, "IsAppxFramework=\"true\"" ) ||
                        fe3_substr_ci( scan, end, "\"content.isFramework\":true" ))
                    {
                        cand.is_framework = TRUE;
                    }
                    else if (pfn_utf8[0] && cand.pkg_family[0] && stricmp( cand.pkg_family, pfn_utf8 ))
                    {
                        cand.is_framework = TRUE;
                    }
                    else if (!strnicmp( cand.pkg_name, "Microsoft.WindowsAppRuntime.", 28 ) ||
                             !strnicmp( cand.pkg_name, "Microsoft.VCLibs.", 17 ) ||
                             !strnicmp( cand.pkg_name, "Microsoft.UI.Xaml.", 18 ) ||
                             !strnicmp( cand.pkg_name, "Microsoft.NET.Native.", 21 ) ||
                             !stricmp( cand.pkg_name, "Microsoft.Services.Store.Engagement" ))
                    {
                        if (!pfn_utf8[0] || stricmp( cand.pkg_family, pfn_utf8 ))
                            cand.is_framework = TRUE;
                    }

                    if (cand.is_framework)
                    {
                        int ascore = fe3_arch_score_a( cand.arch );
                        if (ascore > 0 && cand.pkg_name[0])
                        {
                            DWORD idx;
                            for (idx = 0; idx < cand_dep_count; idx++)
                                if (!stricmp( dep_cands[idx].pkg_name, cand.pkg_name )) break;
                            if (idx == cand_dep_count && cand_dep_count < FE3_MAX_DEPS)
                            {
                                dep_cands[cand_dep_count++] = cand;
                            }
                            else if (idx < cand_dep_count)
                            {
                                int cur_ascore = fe3_arch_score_a( dep_cands[idx].arch );
                                if (ascore > cur_ascore ||
                                    (ascore == cur_ascore && fe3_cmp_ver( cand.ver, dep_cands[idx].ver ) > 0))
                                {
                                    dep_cands[idx] = cand;
                                }
                            }
                        }
                    }
                    else
                    {
                        int ascore = cand.is_bundle ? 4 : fe3_arch_score_a( cand.arch );
                        if (ascore > 0 &&
                            (!have_main || ascore > main_score ||
                             (ascore == main_score && fe3_cmp_ver( cand.ver, main_out->ver ) > 0)))
                        {
                            *main_out = cand;
                            main_score = ascore;
                            have_main = TRUE;
                        }
                    }
                }
            }
            scan = end + 13;
        }

        for (i = 0; i < cand_dep_count; i++)
        {
            if (!fe3_is_framework_installed( &dep_cands[i] ))
                all_needed[needed_deps++] = dep_cands[i];
        }
    }
    free( resp );
    resp = NULL;

    if (!have_main)
    {
        WARN( "FE3 SyncUpdates returned no compatible unencrypted main package for %s\n", debugstr_w(product_id) );
        return FALSE;
    }

    all_needed[needed_deps] = *main_out;
    if (!fe3_fetch_file_urls( all_needed, needed_deps + 1 ) || !all_needed[needed_deps].url[0])
    {
        WARN( "FE3 GetExtendedUpdateInfo2 returned no FileLocation Url for %s\n", debugstr_w(product_id) );
        return FALSE;
    }

    *main_out = all_needed[needed_deps];
    for (i = 0; i < needed_deps; i++)
    {
        if (all_needed[i].url[0])
            deps_out[(*dep_count_out)++] = all_needed[i];
        else
            WARN( "FE3 GetExtendedUpdateInfo2 returned no Url for framework %s\n", debugstr_a(all_needed[i].moniker) );
    }

    WARN( "Resolved Store product %s -> main=%s (%s) + %lu framework dep(s)\n",
          debugstr_w(product_id), debugstr_a(main_out->moniker), debugstr_w(main_out->url), *dep_count_out );
    return TRUE;
}

static HRESULT app_install_download_file( struct app_install_item_impl *item, const WCHAR *url, const WCHAR *dest_path,
                                          UINT64 *batch_downloaded, UINT64 batch_total )
{
    URL_COMPONENTSW uc;
    WCHAR host[256], path[2048], cl_buf[64];
    HINTERNET hSession = NULL, hConnect = NULL, hRequest = NULL;
    HANDLE hFile = INVALID_HANDLE_VALUE;
    DWORD flags = 0, cl_len = sizeof(cl_buf), read_bytes = 0, written = 0;
    UINT64 total_size = 0, downloaded = 0, base_done = batch_downloaded ? *batch_downloaded : 0;
    ULONGLONG last_notify_tick = 0;
    double last_notify_pct = 10.0;
    char *chunk = NULL;
    HRESULT hr = E_FAIL;

    if (!wcsnicmp( url, L"file:///", 8 ))
    {
        WCHAR src_path[MAX_PATH];
        SIZE_T k;
        lstrcpynW( src_path, url + 8, ARRAY_SIZE(src_path) );
        for (k = 0; src_path[k]; k++) if (src_path[k] == L'/') src_path[k] = L'\\';
        if (CopyFileW( src_path, dest_path, FALSE ))
        {
            WIN32_FILE_ATTRIBUTE_DATA fad;
            if (GetFileAttributesExW( dest_path, GetFileExInfoStandard, &fad ))
            {
                UINT64 sz = ((UINT64)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
                if (batch_downloaded) *batch_downloaded = base_done + sz;
                EnterCriticalSection( &app_install_cs );
                item->download_size = max( batch_total, base_done + sz );
                item->bytes_downloaded = base_done + sz;
                item->percent_complete = item->download_size ? min( 85.0, 10.0 + 75.0 * ((double)item->bytes_downloaded / (double)item->download_size) ) : 85.0;
                LeaveCriticalSection( &app_install_cs );
                app_install_notify_item_change( item, FALSE );
            }
            return S_OK;
        }
        return HRESULT_FROM_WIN32( GetLastError() );
    }

    memset( &uc, 0, sizeof(uc) );
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host;
    uc.dwHostNameLength = ARRAY_SIZE(host);
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = ARRAY_SIZE(path);
    if (!WinHttpCrackUrl( url, 0, 0, &uc )) return E_INVALIDARG;

    hSession = WinHttpOpen( L"WineStore/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 );
    if (!hSession) goto done;
    WinHttpSetTimeouts( hSession, 15000, 15000, 60000, 60000 );

    hConnect = WinHttpConnect( hSession, host, uc.nPort, 0 );
    if (!hConnect) goto done;

    if (uc.nScheme == INTERNET_SCHEME_HTTPS) flags |= WINHTTP_FLAG_SECURE;
    hRequest = WinHttpOpenRequest( hConnect, L"GET", path, NULL, WINHTTP_NO_REFERER,
                                   WINHTTP_DEFAULT_ACCEPT_TYPES, flags );
    if (!hRequest) goto done;

    if (!WinHttpSendRequest( hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, NULL, 0, 0, 0 )) goto done;
    if (!WinHttpReceiveResponse( hRequest, NULL )) goto done;

    if (WinHttpQueryHeaders( hRequest, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                             cl_buf, &cl_len, WINHTTP_NO_HEADER_INDEX ))
        total_size = wcstoull( cl_buf, NULL, 10 );

    EnterCriticalSection( &app_install_cs );
    item->download_size = max( batch_total, base_done + total_size );
    item->bytes_downloaded = base_done;
    LeaveCriticalSection( &app_install_cs );

    hFile = CreateFileW( dest_path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
    if (hFile == INVALID_HANDLE_VALUE)
    {
        hr = HRESULT_FROM_WIN32( GetLastError() );
        goto done;
    }

    chunk = malloc( 65536 );
    if (!chunk) { hr = E_OUTOFMEMORY; goto done; }

    last_notify_tick = GetTickCount64();
    for (;;)
    {
        double pct;
        ULONGLONG now;
        UINT64 cur_done, cur_total;

        if (!app_install_check_control( item ))
        {
            hr = HRESULT_FROM_WIN32( ERROR_CANCELLED );
            goto done;
        }
        read_bytes = 0;
        if (!WinHttpReadData( hRequest, chunk, 65536, &read_bytes ))
        {
            hr = HRESULT_FROM_WIN32( GetLastError() );
            goto done;
        }
        if (!read_bytes) break;

        if (!WriteFile( hFile, chunk, read_bytes, &written, NULL ) || written != read_bytes)
        {
            hr = HRESULT_FROM_WIN32( GetLastError() );
            goto done;
        }
        downloaded += read_bytes;
        cur_done = base_done + downloaded;
        cur_total = max( batch_total, base_done + max( total_size, downloaded ) );
        if (cur_total > 0)
            pct = 10.0 + 75.0 * ((double)cur_done / (double)cur_total);
        else
            pct = 50.0;
        if (pct > 85.0) pct = 85.0;

        EnterCriticalSection( &app_install_cs );
        item->bytes_downloaded = cur_done;
        if (item->download_size < cur_total) item->download_size = cur_total;
        item->percent_complete = pct;
        LeaveCriticalSection( &app_install_cs );

        now = GetTickCount64();
        if (pct - last_notify_pct >= 5.0 || now - last_notify_tick >= 250)
        {
            last_notify_pct = pct;
            last_notify_tick = now;
            app_install_notify_item_change( item, FALSE );
        }
    }

    if (batch_downloaded) *batch_downloaded = base_done + downloaded;
    EnterCriticalSection( &app_install_cs );
    item->bytes_downloaded = base_done + downloaded;
    if (item->download_size < base_done + downloaded) item->download_size = base_done + downloaded;
    item->percent_complete = item->download_size ? min( 85.0, 10.0 + 75.0 * ((double)item->bytes_downloaded / (double)item->download_size) ) : 85.0;
    LeaveCriticalSection( &app_install_cs );
    app_install_notify_item_change( item, FALSE );
    hr = (downloaded > 0) ? S_OK : E_FAIL;

done:
    free( chunk );
    if (hFile != INVALID_HANDLE_VALUE) CloseHandle( hFile );
    if (hRequest) WinHttpCloseHandle( hRequest );
    if (hConnect) WinHttpCloseHandle( hConnect );
    if (hSession) WinHttpCloseHandle( hSession );
    return hr;
}

struct uri_list
{
    IIterable_Uri IIterable_Uri_iface;
    struct winrt_obj core;
    IUriRuntimeClass *items[FE3_MAX_DEPS];
    UINT32 count;
};

struct uri_list_iter
{
    IIterator_Uri IIterator_Uri_iface;
    struct winrt_obj core;
    struct uri_list *list;
    UINT32 pos;
};

static void WINAPI uri_list_destroy( struct winrt_obj *obj )
{
    struct uri_list *impl = CONTAINING_RECORD( obj, struct uri_list, core );
    UINT32 i;

    for (i = 0; i < impl->count; i++) IUriRuntimeClass_Release( impl->items[i] );
    free( impl );
}

static const struct winrt_flat_face_entry uri_list_faces[] =
{
    { &IID_IIterable_Uri, offsetof( struct uri_list, IIterable_Uri_iface ) },
};
static const GUID *const uri_list_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type uri_list_type =
{
    "Windows.Foundation.Collections.IIterable`1<Windows.Foundation.Uri>",
    NULL, 0, WINRT_FLAG_FLAT,
    NULL, uri_list_destroy,
    uri_list_reject_iids, ARRAY_SIZE( uri_list_reject_iids ),
    uri_list_faces, ARRAY_SIZE( uri_list_faces ),
};

static void WINAPI uri_list_iter_destroy( struct winrt_obj *obj )
{
    struct uri_list_iter *impl = CONTAINING_RECORD( obj, struct uri_list_iter, core );
    winrt_obj_release( &impl->list->core );
    free( impl );
}

static const struct winrt_flat_face_entry uri_list_iter_faces[] =
{
    { &IID_IIterator_Uri_local, offsetof( struct uri_list_iter, IIterator_Uri_iface ) },
};
static const struct winrt_type uri_list_iter_type =
{
    "Windows.Foundation.Collections.IIterator`1<Windows.Foundation.Uri>",
    NULL, 0, WINRT_FLAG_FLAT,
    NULL, uri_list_iter_destroy,
    uri_list_reject_iids, ARRAY_SIZE( uri_list_reject_iids ),
    uri_list_iter_faces, ARRAY_SIZE( uri_list_iter_faces ),
};

static inline struct uri_list *uri_list_from_iface( IIterable_Uri *iface )
{
    return CONTAINING_RECORD( iface, struct uri_list, IIterable_Uri_iface );
}

static inline struct uri_list_iter *uri_iter_from_iface( IIterator_Uri *iface )
{
    return CONTAINING_RECORD( iface, struct uri_list_iter, IIterator_Uri_iface );
}

static HRESULT WINAPI uri_iter_QueryInterface( IIterator_Uri *iface, REFIID iid, void **out )
{
    struct uri_list_iter *impl = uri_iter_from_iface( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI uri_iter_AddRef( IIterator_Uri *iface )
{
    return winrt_obj_addref( &uri_iter_from_iface( iface )->core );
}

static ULONG WINAPI uri_iter_Release( IIterator_Uri *iface )
{
    return winrt_obj_release( &uri_iter_from_iface( iface )->core );
}

static HRESULT WINAPI uri_iter_GetIids( IIterator_Uri *iface, ULONG *c, IID **iids )
{
    return winrt_obj_get_iids( &uri_list_iter_type, c, iids );
}

static HRESULT WINAPI uri_iter_GetRuntimeClassName( IIterator_Uri *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IIterator`1<Windows.Foundation.Uri>", 65, name );
}

static HRESULT WINAPI uri_iter_GetTrustLevel( IIterator_Uri *iface, TrustLevel *tl )
{
    *tl = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI uri_iter_get_Current( IIterator_Uri *iface, IUriRuntimeClass **val )
{
    struct uri_list_iter *impl = uri_iter_from_iface( iface );
    if (impl->pos >= impl->list->count) return E_BOUNDS;
    *val = impl->list->items[impl->pos];
    IUriRuntimeClass_AddRef( *val );
    return S_OK;
}

static HRESULT WINAPI uri_iter_get_HasCurrent( IIterator_Uri *iface, boolean *val )
{
    struct uri_list_iter *impl = uri_iter_from_iface( iface );
    *val = (impl->pos < impl->list->count);
    return S_OK;
}

static HRESULT WINAPI uri_iter_MoveNext( IIterator_Uri *iface, boolean *val )
{
    struct uri_list_iter *impl = uri_iter_from_iface( iface );
    if (impl->pos < impl->list->count) impl->pos++;
    *val = (impl->pos < impl->list->count);
    return S_OK;
}

static HRESULT WINAPI uri_iter_GetMany( IIterator_Uri *iface, UINT32 cap, IUriRuntimeClass **items, UINT32 *actual )
{
    struct uri_list_iter *impl = uri_iter_from_iface( iface );
    UINT32 n = 0;
    while (n < cap && impl->pos < impl->list->count)
    {
        items[n] = impl->list->items[impl->pos++];
        IUriRuntimeClass_AddRef( items[n] );
        n++;
    }
    *actual = n;
    return S_OK;
}

static const struct IIterator_UriVtbl uri_iter_vtbl =
{
    uri_iter_QueryInterface,
    uri_iter_AddRef,
    uri_iter_Release,
    uri_iter_GetIids,
    uri_iter_GetRuntimeClassName,
    uri_iter_GetTrustLevel,
    uri_iter_get_Current,
    uri_iter_get_HasCurrent,
    uri_iter_MoveNext,
    uri_iter_GetMany,
};

static HRESULT WINAPI uri_list_QueryInterface( IIterable_Uri *iface, REFIID iid, void **out )
{
    struct uri_list *impl = uri_list_from_iface( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI uri_list_AddRef( IIterable_Uri *iface )
{
    return winrt_obj_addref( &uri_list_from_iface( iface )->core );
}

static ULONG WINAPI uri_list_Release( IIterable_Uri *iface )
{
    return winrt_obj_release( &uri_list_from_iface( iface )->core );
}

static HRESULT WINAPI uri_list_GetIids( IIterable_Uri *iface, ULONG *c, IID **iids )
{
    return winrt_obj_get_iids( &uri_list_type, c, iids );
}

static HRESULT WINAPI uri_list_GetRuntimeClassName( IIterable_Uri *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IIterable`1<Windows.Foundation.Uri>", 65, name );
}

static HRESULT WINAPI uri_list_GetTrustLevel( IIterable_Uri *iface, TrustLevel *tl )
{
    *tl = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI uri_list_First( IIterable_Uri *iface, IIterator_Uri **out )
{
    struct uri_list_iter *iter = calloc( 1, sizeof(*iter) );
    if (!iter) return E_OUTOFMEMORY;
    iter->IIterator_Uri_iface.lpVtbl = &uri_iter_vtbl;
    winrt_obj_init_flat( &iter->core, &uri_list_iter_type, &iter->IIterator_Uri_iface );
    iter->list = uri_list_from_iface( iface );
    IIterable_Uri_AddRef( iface );
    *out = &iter->IIterator_Uri_iface;
    return S_OK;
}

static const struct IIterable_UriVtbl uri_list_vtbl =
{
    uri_list_QueryInterface,
    uri_list_AddRef,
    uri_list_Release,
    uri_list_GetIids,
    uri_list_GetRuntimeClassName,
    uri_list_GetTrustLevel,
    uri_list_First,
};

static HRESULT create_file_uri( IInspectable *uri_factory, const WCHAR *local_path, IUriRuntimeClass **out )
{
    WCHAR uri_str[MAX_PATH + 16];
    SIZE_T k;
    HSTRING h_uri_str = NULL;
    HRESULT hr;

    swprintf( uri_str, ARRAY_SIZE(uri_str), L"file:///%s", local_path );
    for (k = 8; uri_str[k]; k++) if (uri_str[k] == L'\\') uri_str[k] = L'/';
    WindowsCreateString( uri_str, lstrlenW(uri_str), &h_uri_str );
    /* IUriRuntimeClassFactory::CreateUri is vtable slot 6 */
    hr = ((HRESULT (WINAPI *)(void *, HSTRING, IUriRuntimeClass **))(*(void ***)uri_factory)[6])( uri_factory, h_uri_str, out );
    WindowsDeleteString( h_uri_str );
    return hr;
}

static HRESULT app_install_register_package( const WCHAR *main_path, const struct fe3_candidate *deps, DWORD dep_count )
{
    HSTRING h_uri_cls = NULL, h_pm_cls = NULL;
    IInspectable *uri_factory = NULL, *pm_obj = NULL;
    IUriRuntimeClass *main_uri = NULL;
    struct uri_list *dep_list = NULL;
    void *pm = NULL;
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *op = NULL;
    IAsyncInfo *async_info = NULL;
    IDeploymentResult *dep_res = NULL;
    DWORD i;
    HRESULT hr;

    WindowsCreateString( L"Windows.Foundation.Uri", 22, &h_uri_cls );
    WindowsCreateString( L"Windows.Management.Deployment.PackageManager", 44, &h_pm_cls );

    hr = RoGetActivationFactory( h_uri_cls, &IID_IUriRuntimeClassFactory_local, (void **)&uri_factory );
    if (FAILED(hr) || !uri_factory) goto done;

    hr = create_file_uri( uri_factory, main_path, &main_uri );
    if (FAILED(hr) || !main_uri) goto done;

    if (dep_count > 0)
    {
        dep_list = calloc( 1, sizeof(*dep_list) );
        if (!dep_list) { hr = E_OUTOFMEMORY; goto done; }
        dep_list->IIterable_Uri_iface.lpVtbl = &uri_list_vtbl;
        winrt_obj_init_flat( &dep_list->core, &uri_list_type, &dep_list->IIterable_Uri_iface );
        for (i = 0; i < dep_count && dep_list->count < FE3_MAX_DEPS; i++)
        {
            IUriRuntimeClass *duri = NULL;
            if (!deps[i].local_path[0]) continue;
            hr = create_file_uri( uri_factory, deps[i].local_path, &duri );
            if (FAILED(hr) || !duri) goto done;
            dep_list->items[dep_list->count++] = duri;
        }
    }

    hr = RoActivateInstance( h_pm_cls, &pm_obj );
    if (FAILED(hr) || !pm_obj) goto done;

    hr = IInspectable_QueryInterface( pm_obj, &IID_IPackageManager_local, &pm );
    if (FAILED(hr) || !pm) goto done;

    /* IPackageManager::AddPackageAsync is vtable slot 6 */
    hr = ((HRESULT (WINAPI *)(void *, void *, void *, INT32, void **))(*(void ***)pm)[6])(
            pm, main_uri, dep_list ? &dep_list->IIterable_Uri_iface : NULL, 0, (void **)&op );
    WARN( "PackageManager::AddPackageAsync(%s, deps=%u) hr=0x%08lx op=%p\n",
          debugstr_w(main_path), dep_list ? dep_list->count : 0, hr, op );
    if (FAILED(hr) || !op) goto done;

    if (SUCCEEDED( IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_QueryInterface(
            op, &IID_IAsyncInfo_local, (void **)&async_info ) ) && async_info)
    {
        AsyncStatus status = Started;
        HRESULT op_err = S_OK;
        DWORD waited = 0;
        while (SUCCEEDED( IAsyncInfo_get_Status( async_info, &status ) ) && status == Started && waited < 120000)
        {
            Sleep( 20 );
            waited += 20;
        }
        if (status == Started)
            hr = HRESULT_FROM_WIN32( ERROR_TIMEOUT );
        else if (SUCCEEDED( IAsyncInfo_get_ErrorCode( async_info, &op_err ) ) && FAILED( op_err ))
            hr = op_err;
        else if (status == Error)
            hr = E_FAIL;
        else if (status == Canceled)
            hr = HRESULT_FROM_WIN32( ERROR_CANCELLED );
    }

    if (SUCCEEDED( hr ) &&
        SUCCEEDED( IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_GetResults( op, &dep_res ) ) &&
        dep_res)
    {
        HRESULT ext_err = S_OK;
        if (SUCCEEDED( IDeploymentResult_get_ExtendedErrorCode( dep_res, &ext_err ) ) && FAILED( ext_err ))
            hr = ext_err;
    }

done:
    if (dep_res) IDeploymentResult_Release( dep_res );
    if (async_info) IAsyncInfo_Release( async_info );
    if (op) IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_Release( op );
    if (pm) IUnknown_Release( (IUnknown *)pm );
    if (pm_obj) IInspectable_Release( pm_obj );
    if (dep_list) IIterable_Uri_Release( &dep_list->IIterable_Uri_iface );
    if (main_uri) IUriRuntimeClass_Release( main_uri );
    if (uri_factory) IInspectable_Release( uri_factory );
    if (h_pm_cls) WindowsDeleteString( h_pm_cls );
    if (h_uri_cls) WindowsDeleteString( h_uri_cls );
    return hr;
}

static void fe3_sanitize_filename( const char *in, WCHAR *out, SIZE_T out_cap )
{
    SIZE_T i, j = 0;
    for (i = 0; in[i] && j + 1 < out_cap; i++)
    {
        char c = in[i];
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            c == '-' || c == '_' || c == '.')
            out[j++] = (WCHAR)(unsigned char)c;
    }
    if (!j && out_cap > 8) lstrcpyW( out, L"package" );
    else out[j] = 0;
}

DWORD WINAPI app_install_worker_proc( void *param )
{
    struct app_install_item_impl *item = param;
    const WCHAR *prod_buf;
    WCHAR pfn[256], dir[MAX_PATH], safe_id[128], ext_w[32];
    struct fe3_candidate main_pkg, *deps = NULL;
    DWORD dep_count = 0, env_len, k;
    UINT64 batch_total = 0, batch_downloaded = 0;
    SIZE_T i, j;
    HRESULT hr = S_OK;

    RoInitialize( RO_INIT_MULTITHREADED );

    prod_buf = WindowsGetStringRawBuffer( item->product_id, NULL );
    if (!prod_buf) prod_buf = L"";

    deps = calloc( FE3_MAX_DEPS, sizeof(*deps) );
    if (!deps) { hr = E_OUTOFMEMORY; goto failed; }

    /* 1. Starting */
    if (!app_install_check_control( item )) goto canceled;
    EnterCriticalSection( &app_install_cs );
    item->state = APP_INSTALL_STATE_STARTING;
    item->percent_complete = 5.0;
    LeaveCriticalSection( &app_install_cs );
    app_install_notify_item_change( item, FALSE );

    /* 2. AcquiringLicense + Resolve URLs (frameworks + main package) */
    if (!app_install_check_control( item )) goto canceled;
    EnterCriticalSection( &app_install_cs );
    item->state = APP_INSTALL_STATE_ACQUIRING_LICENSE;
    item->percent_complete = 10.0;
    LeaveCriticalSection( &app_install_cs );
    app_install_notify_item_change( item, FALSE );

    pfn[0] = 0;
    if (!app_install_resolve_store_packages( prod_buf, pfn, ARRAY_SIZE(pfn), &main_pkg, deps, &dep_count ))
    {
        hr = HRESULT_FROM_WIN32( ERROR_FILE_NOT_FOUND );
        goto failed;
    }
    if (pfn[0])
    {
        EnterCriticalSection( &app_install_cs );
        if (item->package_family_name) WindowsDeleteString( item->package_family_name );
        WindowsCreateString( pfn, lstrlenW( pfn ), &item->package_family_name );
        LeaveCriticalSection( &app_install_cs );
    }

    /* 3. Downloading needed frameworks + main package */
    if (!app_install_check_control( item )) goto canceled;
    EnterCriticalSection( &app_install_cs );
    item->state = APP_INSTALL_STATE_DOWNLOADING;
    LeaveCriticalSection( &app_install_cs );
    app_install_notify_item_change( item, FALSE );

    env_len = GetEnvironmentVariableW( L"LOCALAPPDATA", dir, ARRAY_SIZE(dir) - 32 );
    if (env_len && env_len < ARRAY_SIZE(dir) - 32)
    {
        lstrcatW( dir, L"\\Temp" );
        CreateDirectoryW( dir, NULL );
        lstrcatW( dir, L"\\WineStoreDownloads" );
        CreateDirectoryW( dir, NULL );
    }
    else
    {
        GetTempPathW( ARRAY_SIZE(dir) - 24, dir );
        lstrcatW( dir, L"WineStoreDownloads" );
        CreateDirectoryW( dir, NULL );
    }

    batch_total = main_pkg.file_size;
    for (k = 0; k < dep_count; k++) batch_total += deps[k].file_size;

    for (k = 0; k < dep_count; k++)
    {
        WCHAR fw_name[192];
        fe3_sanitize_filename( deps[k].moniker[0] ? deps[k].moniker : deps[k].update_id, fw_name, ARRAY_SIZE(fw_name) );
        MultiByteToWideChar( CP_UTF8, 0, deps[k].file_ext[0] ? deps[k].file_ext : ".appx", -1, ext_w, ARRAY_SIZE(ext_w) );
        swprintf( deps[k].local_path, ARRAY_SIZE(deps[k].local_path), L"%s\\%s%s", dir, fw_name, ext_w );

        hr = app_install_download_file( item, deps[k].url, deps[k].local_path, &batch_downloaded, batch_total );
        if (hr == HRESULT_FROM_WIN32( ERROR_CANCELLED )) goto canceled;
        if (FAILED(hr))
        {
            WARN( "Framework download failed hr=0x%08lx for %s\n", hr, debugstr_a(deps[k].moniker) );
            goto failed;
        }
    }

    for (i = 0, j = 0; prod_buf[i] && j < ARRAY_SIZE(safe_id) - 1; i++)
    {
        WCHAR c = prod_buf[i];
        if ((c >= L'0' && c <= L'9') || (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') || c == L'-' || c == L'_')
            safe_id[j++] = c;
    }
    if (!j) { lstrcpyW( safe_id, L"package" ); }
    else safe_id[j] = 0;
    MultiByteToWideChar( CP_UTF8, 0, main_pkg.file_ext[0] ? main_pkg.file_ext : ".msixbundle", -1, ext_w, ARRAY_SIZE(ext_w) );
    swprintf( main_pkg.local_path, ARRAY_SIZE(main_pkg.local_path), L"%s\\%s%s", dir, safe_id, ext_w );

    hr = app_install_download_file( item, main_pkg.url, main_pkg.local_path, &batch_downloaded, batch_total );
    if (hr == HRESULT_FROM_WIN32( ERROR_CANCELLED )) goto canceled;
    if (FAILED(hr)) goto failed;

    /* 4. Installing via PackageManager::AddPackageAsync with dependencyPackageUris */
    if (!app_install_check_control( item )) goto canceled;
    EnterCriticalSection( &app_install_cs );
    item->state = APP_INSTALL_STATE_INSTALLING;
    item->percent_complete = 90.0;
    LeaveCriticalSection( &app_install_cs );
    app_install_notify_item_change( item, FALSE );

    hr = app_install_register_package( main_pkg.local_path, deps, dep_count );
    if (FAILED(hr))
    {
        WARN( "AddPackageAsync failed hr=0x%08lx for %s\n", hr, debugstr_w(main_pkg.local_path) );
        goto failed;
    }

    /* 5. Completed */
    EnterCriticalSection( &app_install_cs );
    item->state = APP_INSTALL_STATE_COMPLETED;
    item->percent_complete = 100.0;
    item->error_code = S_OK;
    item->ready_for_launch = TRUE;
    LeaveCriticalSection( &app_install_cs );

    WARN( "AppInstallItem completed product=%s deps=%lu bytes=%I64u/%I64u\n",
          debugstr_hstring(item->product_id), dep_count, item->bytes_downloaded, item->download_size );
    app_install_notify_item_change( item, TRUE );

    free( deps );
    RoUninitialize();
    IUnknown_Release( (IUnknown *)&item->vtbl1 );
    return 0;

failed:
    EnterCriticalSection( &app_install_cs );
    item->state = APP_INSTALL_STATE_ERROR;
    item->error_code = hr;
    item->ready_for_launch = FALSE;
    LeaveCriticalSection( &app_install_cs );
    WARN( "AppInstallItem failed product=%s hr=0x%08lx\n", debugstr_hstring(item->product_id), hr );
    app_install_notify_item_change( item, TRUE );

canceled:
    free( deps );
    RoUninitialize();
    IUnknown_Release( (IUnknown *)&item->vtbl1 );
    return 0;
}

void store_fe3_object_init( void )
{
}
