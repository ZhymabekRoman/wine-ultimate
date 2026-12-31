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
#include "objbase.h"
#include "winhttp.h"
#include "winreg.h"
#include "xmllite.h"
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
static const GUID IID_IXmlReader_local =
    { 0x7279fc81, 0x709d, 0x4095, { 0xb6, 0x3d, 0x69, 0xfe, 0x4b, 0x0d, 0x90, 0x30 } };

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

static HRESULT app_install_http_request( const WCHAR *method, const WCHAR *url, const WCHAR *content_type,
                                         const char *req_body, DWORD req_len, char **resp_out, DWORD *resp_len_out )
{
    URL_COMPONENTSW uc;
    WCHAR host[256], path[2048];
    HINTERNET hSession = NULL, hConnect = NULL, hRequest = NULL;
    DWORD flags = 0, total = 0, cap = 16384, avail = 0, read_bytes = 0;
    char *buf = NULL;
    BOOL ok = FALSE;
    HRESULT hr = E_FAIL;

    *resp_out = NULL;
    if (resp_len_out) *resp_len_out = 0;

    memset( &uc, 0, sizeof(uc) );
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host;
    uc.dwHostNameLength = ARRAY_SIZE(host);
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = ARRAY_SIZE(path);
    if (!WinHttpCrackUrl( url, 0, 0, &uc ))
    {
        DWORD err = GetLastError();
        return err ? HRESULT_FROM_WIN32(err) : HRESULT_FROM_WIN32(ERROR_WINHTTP_INVALID_URL);
    }

    hSession = WinHttpOpen( L"WineStore/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 );
    if (!hSession) { hr = HRESULT_FROM_WIN32(GetLastError()); goto done; }
    WinHttpSetTimeouts( hSession, 15000, 15000, 30000, 30000 );

    hConnect = WinHttpConnect( hSession, host, uc.nPort, 0 );
    if (!hConnect) { hr = HRESULT_FROM_WIN32(GetLastError()); goto done; }

    if (uc.nScheme == INTERNET_SCHEME_HTTPS) flags |= WINHTTP_FLAG_SECURE;
    hRequest = WinHttpOpenRequest( hConnect, method, path, NULL, WINHTTP_NO_REFERER,
                                   WINHTTP_DEFAULT_ACCEPT_TYPES, flags );
    if (!hRequest) { hr = HRESULT_FROM_WIN32(GetLastError()); goto done; }

    if (content_type)
    {
        WCHAR hdr[256];
        swprintf( hdr, ARRAY_SIZE(hdr), L"Content-Type: %s\r\n", content_type );
        WinHttpAddRequestHeaders( hRequest, hdr, -1L, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE );
    }

    if (!WinHttpSendRequest( hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                             (LPVOID)req_body, req_len, req_len, 0 ))
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
        goto done;
    }
    if (!WinHttpReceiveResponse( hRequest, NULL ))
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
        goto done;
    }

    buf = malloc( cap );
    if (!buf) { hr = E_OUTOFMEMORY; goto done; }

    for (;;)
    {
        DWORD err;
        avail = 0;
        if (!WinHttpQueryDataAvailable( hRequest, &avail ))
        {
            err = GetLastError();
            hr = err ? HRESULT_FROM_WIN32(err) : E_FAIL;
            goto done;
        }
        if (!avail) { ok = TRUE; break; }
        if (total + avail + 1 > 8 * 1024 * 1024) { hr = HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE); goto done; }
        if (total + avail + 1 > cap)
        {
            DWORD new_cap = cap * 2;
            char *nb;
            while (new_cap < total + avail + 1) new_cap *= 2;
            nb = realloc( buf, new_cap );
            if (!nb) { hr = E_OUTOFMEMORY; goto done; }
            buf = nb;
            cap = new_cap;
        }
        read_bytes = 0;
        if (!WinHttpReadData( hRequest, buf + total, avail, &read_bytes ))
        {
            err = GetLastError();
            hr = err ? HRESULT_FROM_WIN32(err) : E_FAIL;
            goto done;
        }
        if (!read_bytes) { ok = TRUE; break; }
        total += read_bytes;
    }

    if (ok)
    {
        buf[total] = '\0';
        *resp_out = buf;
        if (resp_len_out) *resp_len_out = total;
        buf = NULL;
        hr = S_OK;
    }

done:
    free( buf );
    if (hRequest) WinHttpCloseHandle( hRequest );
    if (hConnect) WinHttpCloseHandle( hConnect );
    if (hSession) WinHttpCloseHandle( hSession );
    return hr;
}

/* Growable UTF-8 builder: requests are assembled without fixed-size
 * formatting buffers so long ids, cookies or configured attributes cannot
 * overflow or silently truncate. */
struct fe3_buf
{
    char *data;
    SIZE_T len, cap;
};

static void fe3_buf_free( struct fe3_buf *buf )
{
    free( buf->data );
    memset( buf, 0, sizeof(*buf) );
}

static BOOL fe3_buf_reserve( struct fe3_buf *buf, SIZE_T extra )
{
    SIZE_T need, cap;
    char *grown;

    if (extra > ((SIZE_T)-1) - buf->len - 1) return FALSE;
    need = buf->len + extra + 1;
    if (need <= buf->cap) return TRUE;
    cap = buf->cap ? buf->cap : 128;
    while (cap < need)
    {
        if (cap > ((SIZE_T)-1) / 2) return FALSE;
        cap *= 2;
    }
    if (!(grown = realloc( buf->data, cap ))) return FALSE;
    buf->data = grown;
    buf->cap = cap;
    if (!buf->len) buf->data[0] = 0;
    return TRUE;
}

static BOOL fe3_buf_append_len( struct fe3_buf *buf, const char *str, SIZE_T len )
{
    if (!fe3_buf_reserve( buf, len )) return FALSE;
    memcpy( buf->data + buf->len, str, len );
    buf->len += len;
    buf->data[buf->len] = 0;
    return TRUE;
}

static BOOL fe3_buf_append( struct fe3_buf *buf, const char *str )
{
    return str ? fe3_buf_append_len( buf, str, strlen( str ) ) : TRUE;
}

static BOOL fe3_buf_appendf( struct fe3_buf *buf, const char *fmt, ... )
{
    va_list args;
    int n;

    va_start( args, fmt );
    n = vsnprintf( NULL, 0, fmt, args );
    va_end( args );
    if (n < 0) return FALSE;
    if (!fe3_buf_reserve( buf, (SIZE_T)n )) return FALSE;
    va_start( args, fmt );
    vsnprintf( buf->data + buf->len, (SIZE_T)n + 1, fmt, args );
    va_end( args );
    buf->len += (SIZE_T)n;
    return TRUE;
}

static char *fe3_wstr_to_utf8( const WCHAR *str )
{
    int len;
    char *out;

    if (!str) return NULL;
    len = WideCharToMultiByte( CP_UTF8, 0, str, -1, NULL, 0, NULL, NULL );
    if (len <= 0) return NULL;
    if (!(out = malloc( (SIZE_T)len ))) return NULL;
    if (!WideCharToMultiByte( CP_UTF8, 0, str, -1, out, len, NULL, NULL ))
    {
        free( out );
        return NULL;
    }
    return out;
}

static WCHAR *fe3_utf8_to_wstr( const char *str )
{
    int len;
    WCHAR *out;

    if (!str) return NULL;
    len = MultiByteToWideChar( CP_UTF8, 0, str, -1, NULL, 0 );
    if (len <= 0) return NULL;
    if (!(out = malloc( (SIZE_T)len * sizeof(WCHAR) ))) return NULL;
    if (!MultiByteToWideChar( CP_UTF8, 0, str, -1, out, len ))
    {
        free( out );
        return NULL;
    }
    return out;
}

static BOOL fe3_copy_utf8_fixed( char *dst, SIZE_T cap, const char *src )
{
    SIZE_T len;

    if (!src) src = "";
    len = strlen( src );
    if (len + 1 > cap) return FALSE;
    memcpy( dst, src, len + 1 );
    return TRUE;
}

static BOOL fe3_copy_wstr_fixed( WCHAR *dst, SIZE_T cap, const WCHAR *src )
{
    SIZE_T len;

    if (!src) src = L"";
    len = wcslen( src );
    if (len + 1 > cap) return FALSE;
    memcpy( dst, src, (len + 1) * sizeof(WCHAR) );
    return TRUE;
}

static BOOL fe3_buf_append_escaped( struct fe3_buf *buf, const char *str )
{
    const char *p = str ? str : "";

    while (*p)
    {
        switch (*p)
        {
        case '&': if (!fe3_buf_append( buf, "&amp;" )) return FALSE; break;
        case '<': if (!fe3_buf_append( buf, "&lt;" )) return FALSE; break;
        case '>': if (!fe3_buf_append( buf, "&gt;" )) return FALSE; break;
        case '"': if (!fe3_buf_append( buf, "&quot;" )) return FALSE; break;
        case '\'': if (!fe3_buf_append( buf, "&apos;" )) return FALSE; break;
        default:
            if (!fe3_buf_append_len( buf, p, 1 )) return FALSE;
            break;
        }
        p++;
    }
    return TRUE;
}

static BOOL fe3_buf_append_escaped_w( struct fe3_buf *buf, const WCHAR *str )
{
    char *utf8;
    BOOL ret;

    if (!str) return TRUE;
    if (!(utf8 = fe3_wstr_to_utf8( str ))) return FALSE;
    ret = fe3_buf_append_escaped( buf, utf8 );
    free( utf8 );
    return ret;
}

static BOOL fe3_contains_ci( const char *haystack, const char *needle )
{
    SIZE_T nlen = strlen( needle );
    const char *p;

    if (!haystack || !nlen) return FALSE;
    for (p = haystack; *p; p++)
        if (!strnicmp( p, needle, nlen )) return TRUE;
    return FALSE;
}

static char *fe3_extract_json_string( const char *haystack, const char *start_tok, const char *end_tok )
{
    const char *p, *q;
    SIZE_T len;
    char *out;

    if (!haystack || !start_tok || !end_tok) return NULL;
    if (!(p = strstr( haystack, start_tok ))) return NULL;
    p += strlen( start_tok );
    if (!(q = strstr( p, end_tok ))) return NULL;
    len = (SIZE_T)(q - p);
    if (!len) return NULL;
    if (!(out = malloc( len + 1 ))) return NULL;
    memcpy( out, p, len );
    out[len] = 0;
    return out;
}

/* Structured XML response parsing through xmllite (loaded on demand so the
 * generic applicationmodel DLL keeps its import list unchanged).  The simple
 * DOM tree keeps element names, attributes, child order and decoded text. */
struct fe3_xml_attr
{
    char *name;
    char *value;
};

struct fe3_xml_node
{
    char *name;
    struct fe3_xml_node *parent;
    struct fe3_xml_attr *attrs;
    SIZE_T attr_count, attr_cap;
    struct fe3_xml_node **children;
    SIZE_T child_count, child_cap;
    struct fe3_buf text;
};

typedef HRESULT (WINAPI *fe3_create_xml_reader_fn)( REFIID, void **, IMalloc * );

static fe3_create_xml_reader_fn fe3_get_xml_reader( void )
{
    static HMODULE module;
    static fe3_create_xml_reader_fn create_reader;

    if (!module && (module = LoadLibraryW( L"xmllite.dll" )))
        create_reader = (fe3_create_xml_reader_fn)GetProcAddress( module, "CreateXmlReader" );
    return create_reader;
}

static void fe3_xml_node_free( struct fe3_xml_node *node )
{
    SIZE_T i;

    if (!node) return;
    for (i = 0; i < node->attr_count; i++)
    {
        free( node->attrs[i].name );
        free( node->attrs[i].value );
    }
    free( node->attrs );
    for (i = 0; i < node->child_count; i++)
        fe3_xml_node_free( node->children[i] );
    free( node->children );
    free( node->name );
    fe3_buf_free( &node->text );
    free( node );
}

static struct fe3_xml_node *fe3_xml_node_create( const char *name )
{
    struct fe3_xml_node *node;
    SIZE_T len;

    if (!(node = calloc( 1, sizeof(*node) ))) return NULL;
    if (name)
    {
        len = strlen( name ) + 1;
        if (!(node->name = malloc( len )))
        {
            free( node );
            return NULL;
        }
        memcpy( node->name, name, len );
    }
    return node;
}

static BOOL fe3_xml_node_add_attr( struct fe3_xml_node *node, const char *name, const char *value )
{
    struct fe3_xml_attr *grown;

    if (node->attr_count == node->attr_cap)
    {
        SIZE_T cap = node->attr_cap ? node->attr_cap * 2 : 4;
        if (!(grown = realloc( node->attrs, cap * sizeof(*grown) ))) return FALSE;
        node->attrs = grown;
        node->attr_cap = cap;
    }
    grown = &node->attrs[node->attr_count];
    memset( grown, 0, sizeof(*grown) );
    if (!(grown->name = malloc( strlen( name ) + 1 ))) return FALSE;
    strcpy( grown->name, name );
    if (!(grown->value = malloc( strlen( value ) + 1 )))
    {
        free( grown->name );
        grown->name = NULL;
        return FALSE;
    }
    strcpy( grown->value, value );
    node->attr_count++;
    return TRUE;
}

static BOOL fe3_xml_node_add_child( struct fe3_xml_node *parent, struct fe3_xml_node *child )
{
    struct fe3_xml_node **grown;

    if (parent->child_count == parent->child_cap)
    {
        SIZE_T cap = parent->child_cap ? parent->child_cap * 2 : 4;
        if (!(grown = realloc( parent->children, cap * sizeof(*grown) ))) return FALSE;
        parent->children = grown;
        parent->child_cap = cap;
    }
    child->parent = parent;
    parent->children[parent->child_count++] = child;
    return TRUE;
}

static struct fe3_xml_node *fe3_xml_parse( const char *xml, SIZE_T len )
{
    fe3_create_xml_reader_fn create_reader;
    HGLOBAL hglobal = NULL;
    IStream *stream = NULL;
    IXmlReader *reader = NULL;
    struct fe3_xml_node *root = NULL, *current = NULL;
    XmlNodeType node_type;
    void *ptr;

    if (!xml || !len || !(create_reader = fe3_get_xml_reader())) return NULL;
    if (!(hglobal = GlobalAlloc( GMEM_MOVEABLE, len ))) return NULL;
    if (!(ptr = GlobalLock( hglobal ))) { GlobalFree( hglobal ); return NULL; }
    memcpy( ptr, xml, len );
    GlobalUnlock( hglobal );
    if (FAILED(CreateStreamOnHGlobal( hglobal, TRUE, &stream )))
    {
        GlobalFree( hglobal );
        return NULL;
    }
    if (FAILED(create_reader( &IID_IXmlReader_local, (void **)&reader, NULL )))
    {
        IStream_Release( stream );
        return NULL;
    }
    if (FAILED(IXmlReader_SetInput( reader, (IUnknown *)stream )))
    {
        IXmlReader_Release( reader );
        IStream_Release( stream );
        return NULL;
    }
    while (IXmlReader_Read( reader, &node_type ) == S_OK)
    {
        const WCHAR *wname = NULL, *wval = NULL;
        struct fe3_xml_node *node;
        char *name = NULL, *value = NULL;

        if (node_type == XmlNodeType_Element)
        {
            BOOL empty = IXmlReader_IsEmptyElement( reader );
            IXmlReader_GetLocalName( reader, &wname, NULL );
            if (!(name = fe3_wstr_to_utf8( wname ? wname : L"" ))) goto parse_fail;
            if (!(node = fe3_xml_node_create( name ))) { free( name ); goto parse_fail; }
            free( name );
            if (IXmlReader_MoveToFirstAttribute( reader ) == S_OK)
            {
                do
                {
                    IXmlReader_GetLocalName( reader, &wname, NULL );
                    IXmlReader_GetValue( reader, &wval, NULL );
                    name = fe3_wstr_to_utf8( wname ? wname : L"" );
                    value = fe3_wstr_to_utf8( wval ? wval : L"" );
                    if (!name || !value || !fe3_xml_node_add_attr( node, name, value ))
                    {
                        free( name );
                        free( value );
                        fe3_xml_node_free( node );
                        goto parse_fail;
                    }
                    free( name );
                    free( value );
                } while (IXmlReader_MoveToNextAttribute( reader ) == S_OK);
                IXmlReader_MoveToElement( reader );
            }
            if (!root) root = node;
            else if (!current)
            {
                fe3_xml_node_free( node );
                goto parse_fail;
            }
            else if (!fe3_xml_node_add_child( current, node ))
            {
                fe3_xml_node_free( node );
                goto parse_fail;
            }
            if (!empty) current = node;
        }
        else if ((node_type == XmlNodeType_Text || node_type == XmlNodeType_CDATA) && current)
        {
            IXmlReader_GetValue( reader, &wval, NULL );
            if (!(value = fe3_wstr_to_utf8( wval ? wval : L"" ))) goto parse_fail;
            if (!fe3_buf_append( &current->text, value ))
            {
                free( value );
                goto parse_fail;
            }
            free( value );
        }
        else if (node_type == XmlNodeType_EndElement)
        {
            if (current) current = current->parent;
        }
    }

    IXmlReader_Release( reader );
    IStream_Release( stream );
    return root;

parse_fail:
    fe3_xml_node_free( root );
    IXmlReader_Release( reader );
    IStream_Release( stream );
    return NULL;
}

/* Some update responses carry an entity-escaped XML fragment inside a text
 * node; xmllite decodes the entities, so parse such a fragment as its own
 * structured document instead of searching the raw response string. */
static struct fe3_xml_node *fe3_xml_parse_embedded( struct fe3_xml_node *node, const char *marker )
{
    SIZE_T i;
    struct fe3_xml_node *doc;

    if (!node) return NULL;
    if (node->text.data && strstr( node->text.data, marker ) &&
        (doc = fe3_xml_parse( node->text.data, node->text.len )))
        return doc;
    for (i = 0; i < node->child_count; i++)
        if ((doc = fe3_xml_parse_embedded( node->children[i], marker ))) return doc;
    return NULL;
}

static struct fe3_xml_node *fe3_xml_find_descendant( struct fe3_xml_node *node, const char *name )
{
    SIZE_T i;
    struct fe3_xml_node *found;

    if (!node) return NULL;
    if (node->name && !strcmp( node->name, name )) return node;
    for (i = 0; i < node->child_count; i++)
        if ((found = fe3_xml_find_descendant( node->children[i], name ))) return found;
    return NULL;
}

static BOOL fe3_xml_collect_descendants( struct fe3_xml_node *node, const char *name,
                                         struct fe3_xml_node ***out, SIZE_T *count, SIZE_T *cap )
{
    SIZE_T i;

    if (!node) return TRUE;
    if (node->name && !strcmp( node->name, name ))
    {
        if (*count == *cap)
        {
            SIZE_T new_cap = *cap ? *cap * 2 : 8;
            struct fe3_xml_node **grown = realloc( *out, new_cap * sizeof(**out) );
            if (!grown) return FALSE;
            *out = grown;
            *cap = new_cap;
        }
        (*out)[(*count)++] = node;
    }
    for (i = 0; i < node->child_count; i++)
        if (!fe3_xml_collect_descendants( node->children[i], name, out, count, cap )) return FALSE;
    return TRUE;
}

static const char *fe3_xml_find_attr( struct fe3_xml_node *node, const char *name )
{
    SIZE_T i;

    if (!node || !name) return NULL;
    for (i = 0; i < node->attr_count; i++)
        if (!strcmp( node->attrs[i].name, name )) return node->attrs[i].value;
    return NULL;
}

static const char *fe3_xml_find_attr_recursive( struct fe3_xml_node *node, const char *name )
{
    SIZE_T i;
    const char *value;

    if (!node) return NULL;
    if ((value = fe3_xml_find_attr( node, name ))) return value;
    for (i = 0; i < node->child_count; i++)
        if ((value = fe3_xml_find_attr_recursive( node->children[i], name ))) return value;
    return NULL;
}

static const char *fe3_xml_child_text( struct fe3_xml_node *node, const char *name )
{
    struct fe3_xml_node *child = fe3_xml_find_descendant( node, name );
    if (!child || !child->text.data) return NULL;
    return child->text.data;
}

static BOOL fe3_xml_subtree_contains_ci( struct fe3_xml_node *node, const char *needle )
{
    SIZE_T i;

    if (!node) return FALSE;
    if (node->text.data && fe3_contains_ci( node->text.data, needle )) return TRUE;
    for (i = 0; i < node->attr_count; i++)
        if (fe3_contains_ci( node->attrs[i].value, needle )) return TRUE;
    for (i = 0; i < node->child_count; i++)
        if (fe3_xml_subtree_contains_ci( node->children[i], needle )) return TRUE;
    return FALSE;
}

/* Service configuration lives under the AppModel registry plane instead of
 * hardwired Microsoft endpoints/attributes in this generic DLL.  Without a
 * complete configuration install resolution fails gracefully with an HRESULT
 * and never touches the network. */
struct fe3_service_config
{
    WCHAR *catalog_base_url;
    WCHAR *catalog_market;
    WCHAR *catalog_languages;
    WCHAR *update_service_url;
    WCHAR *update_secured_url;
    WCHAR *action_namespace;
    WCHAR *authorization_namespace;
    WCHAR *extended_device_attributes;
    WCHAR *sync_device_attributes;
    WCHAR *caller_attributes;
    WCHAR *update_locale;
    WCHAR *ticket_type_name;
    WCHAR *ticket_type_version;
    WCHAR *ticket_type_policy;
    WCHAR *ticket_id;
    WCHAR *tlu_host;
    WCHAR *installed_ids;
};

static void fe3_config_free( struct fe3_service_config *cfg )
{
    free( cfg->catalog_base_url );
    free( cfg->catalog_market );
    free( cfg->catalog_languages );
    free( cfg->update_service_url );
    free( cfg->update_secured_url );
    free( cfg->action_namespace );
    free( cfg->authorization_namespace );
    free( cfg->extended_device_attributes );
    free( cfg->sync_device_attributes );
    free( cfg->caller_attributes );
    free( cfg->update_locale );
    free( cfg->ticket_type_name );
    free( cfg->ticket_type_version );
    free( cfg->ticket_type_policy );
    free( cfg->ticket_id );
    free( cfg->tlu_host );
    free( cfg->installed_ids );
    memset( cfg, 0, sizeof(*cfg) );
}

static WCHAR *fe3_reg_read_sz( HKEY key, const WCHAR *name )
{
    DWORD type = 0, size = 0, actual;
    SIZE_T chars;
    WCHAR *buf;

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

static HRESULT fe3_service_config_load( struct fe3_service_config *cfg )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    WCHAR path[512];
    HKEY key = NULL;
    SIZE_T i;

    memset( cfg, 0, sizeof(*cfg) );
    swprintf( path, ARRAY_SIZE(path), L"%s\\StoreService", appmodel_reg_key );
    for (i = 0; i < ARRAY_SIZE(roots); i++)
    {
        if (RegOpenKeyExW( roots[i], path, 0, KEY_READ, &key ) == ERROR_SUCCESS) break;
        key = NULL;
    }
    if (!key)
    {
        WARN( "store service configuration missing at %s\n", debugstr_w(path) );
        return HRESULT_FROM_WIN32(ERROR_SERVICE_NOT_ACTIVE);
    }

    cfg->catalog_base_url = fe3_reg_read_sz( key, L"DisplayCatalogBaseUrl" );
    cfg->catalog_market = fe3_reg_read_sz( key, L"CatalogMarket" );
    cfg->catalog_languages = fe3_reg_read_sz( key, L"CatalogLanguages" );
    cfg->update_service_url = fe3_reg_read_sz( key, L"UpdateServiceUrl" );
    cfg->update_secured_url = fe3_reg_read_sz( key, L"UpdateServiceSecuredUrl" );
    cfg->action_namespace = fe3_reg_read_sz( key, L"UpdateActionNamespace" );
    cfg->authorization_namespace = fe3_reg_read_sz( key, L"AuthorizationNamespace" );
    cfg->extended_device_attributes = fe3_reg_read_sz( key, L"ExtendedDeviceAttributes" );
    cfg->sync_device_attributes = fe3_reg_read_sz( key, L"SyncDeviceAttributes" );
    cfg->caller_attributes = fe3_reg_read_sz( key, L"CallerAttributes" );
    cfg->update_locale = fe3_reg_read_sz( key, L"UpdateLocale" );
    cfg->ticket_type_name = fe3_reg_read_sz( key, L"TicketTypeName" );
    cfg->ticket_type_version = fe3_reg_read_sz( key, L"TicketTypeVersion" );
    cfg->ticket_type_policy = fe3_reg_read_sz( key, L"TicketTypePolicy" );
    cfg->ticket_id = fe3_reg_read_sz( key, L"TicketId" );
    cfg->tlu_host = fe3_reg_read_sz( key, L"TluHost" );
    cfg->installed_ids = fe3_reg_read_sz( key, L"InstalledNonLeafUpdateIds" );
    RegCloseKey( key );

    if (!cfg->catalog_base_url || !cfg->catalog_market || !cfg->catalog_languages ||
        !cfg->update_service_url || !cfg->update_secured_url || !cfg->action_namespace ||
        !cfg->authorization_namespace || !cfg->extended_device_attributes ||
        !cfg->sync_device_attributes || !cfg->caller_attributes || !cfg->update_locale ||
        !cfg->ticket_type_name || !cfg->ticket_type_version || !cfg->ticket_type_policy ||
        !cfg->ticket_id)
    {
        WARN( "store service configuration incomplete under %s\n", debugstr_w(path) );
        fe3_config_free( cfg );
        return HRESULT_FROM_WIN32(ERROR_SERVICE_NOT_ACTIVE);
    }
    return S_OK;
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

static BOOL fe3_xml_subtree_attr_is_true( struct fe3_xml_node *node, const char *attr_name )
{
    const char *value = fe3_xml_find_attr_recursive( node, attr_name );
    return value && !stricmp( value, "true" );
}

static BOOL fe3_parse_extended_files_node( struct fe3_xml_node *ext_node, struct fe3_candidate *c,
                                           BOOL *ext_is_fw )
{
    struct fe3_xml_node **updates = NULL, **files = NULL;
    SIZE_T update_count = 0, update_cap = 0, file_count = 0, file_cap = 0;
    SIZE_T u, f;
    BOOL got_pkg = FALSE;

    if (ext_is_fw) *ext_is_fw = FALSE;
    if (!ext_node || !c->num_id[0]) return FALSE;
    if (!fe3_xml_collect_descendants( ext_node, "Update", &updates, &update_count, &update_cap ))
        goto done;

    for (u = 0; u < update_count && !got_pkg && !c->is_encrypted; u++)
    {
        const char *id_text = fe3_xml_child_text( updates[u], "ID" );
        if (!id_text || strcmp( id_text, c->num_id )) continue;
        if (ext_is_fw && fe3_xml_subtree_attr_is_true( updates[u], "IsAppxFramework" ))
            *ext_is_fw = TRUE;

        files = NULL;
        file_count = file_cap = 0;
        if (!fe3_xml_collect_descendants( updates[u], "File", &files, &file_count, &file_cap ))
            goto done;
        for (f = 0; f < file_count; f++)
        {
            const char *fname = fe3_xml_find_attr( files[f], "FileName" );
            const char *patch_type = fe3_xml_find_attr( files[f], "PatchingType" );
            const char *digest = fe3_xml_find_attr( files[f], "Digest" );
            const char *size = fe3_xml_find_attr( files[f], "Size" );
            const char *dot;
            SIZE_T glen;

            if (!fname) fname = "";
            if (!patch_type) patch_type = "";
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
                    if (!fe3_copy_utf8_fixed( c->file_ext, sizeof(c->file_ext), dot ) ||
                        !fe3_copy_utf8_fixed( c->digest, sizeof(c->digest), digest ? digest : "" ))
                        continue;
                    if (!stricmp( dot, ".msixbundle" ) || !stricmp( dot, ".appxbundle" ))
                        c->is_bundle = TRUE;
                    glen = (SIZE_T)(dot - fname);
                    if (glen >= sizeof(c->file_guid)) glen = sizeof(c->file_guid) - 1;
                    memcpy( c->file_guid, fname, glen );
                    c->file_guid[glen] = 0;
                    c->file_size = size ? _strtoui64( size, NULL, 10 ) : 0;
                    got_pkg = TRUE;
                    break;
                }
            }
        }
        free( files );
        files = NULL;
    }

done:
    free( updates );
    free( files );
    return got_pkg && !c->is_encrypted;
}

extern BOOL package_index_framework_installed( const WCHAR *pkg_name, const WORD version[4], int cand_arch );

static BOOL fe3_is_framework_installed( const struct fe3_candidate *c )
{
    WCHAR *dep_name;
    BOOL installed;

    if (!c->pkg_name[0]) return FALSE;
    if (!(dep_name = fe3_utf8_to_wstr( c->pkg_name ))) return FALSE;
    installed = package_index_framework_installed( dep_name, c->ver, fe3_arch_score_a( c->arch ) );
    free( dep_name );
    return installed;
}

static LONG fe3_message_counter;
static const char fe3_soap_oasis_security[] =
    "http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-secext-1.0.xsd";
static const char fe3_soap_oasis_utility[] =
    "http://docs.oasis-open.org/wss/2004/01/oasis-200401-wss-wssecurity-utility-1.0.xsd";

static BOOL fe3_soap_start( struct fe3_buf *buf, const struct fe3_service_config *cfg,
                            const char *action, const WCHAR *endpoint )
{
    const WCHAR *ns = cfg->action_namespace;
    SIZE_T nslen = wcslen( ns );
    LONG msg = InterlockedIncrement( &fe3_message_counter );

    if (!fe3_buf_append( buf, "<s:Envelope xmlns:a=\"http://www.w3.org/2005/08/addressing\" "
                              "xmlns:s=\"http://www.w3.org/2003/05/soap-envelope\">"
                              "<s:Header><a:Action s:mustUnderstand=\"1\">" )) return FALSE;
    if (!fe3_buf_append_escaped_w( buf, ns )) return FALSE;
    if (nslen && ns[nslen - 1] != L'/' && !fe3_buf_append( buf, "/" )) return FALSE;
    if (!fe3_buf_append( buf, action ) ||
        !fe3_buf_appendf( buf, "</a:Action><a:MessageID>urn:wine:%08lx-%08lx</a:MessageID>"
                               "<a:To s:mustUnderstand=\"1\">",
                          (unsigned long)GetTickCount(), (unsigned long)msg ) ||
        !fe3_buf_append_escaped_w( buf, endpoint ) ||
        !fe3_buf_append( buf, "</a:To><o:Security s:mustUnderstand=\"1\" xmlns:o=\"" ) ||
        !fe3_buf_append( buf, fe3_soap_oasis_security ) ||
        !fe3_buf_append( buf, "\"><wuws:WindowsUpdateTicketsToken wsu:id=\"" ) ||
        !fe3_buf_append_escaped_w( buf, cfg->ticket_id ) ||
        !fe3_buf_append( buf, "\" xmlns:wsu=\"" ) ||
        !fe3_buf_append( buf, fe3_soap_oasis_utility ) ||
        !fe3_buf_append( buf, "\" xmlns:wuws=\"" ) ||
        !fe3_buf_append_escaped_w( buf, cfg->authorization_namespace ) ||
        !fe3_buf_append( buf, "\"><TicketType Name=\"" ) ||
        !fe3_buf_append_escaped_w( buf, cfg->ticket_type_name ) ||
        !fe3_buf_append( buf, "\" Version=\"" ) ||
        !fe3_buf_append_escaped_w( buf, cfg->ticket_type_version ) ||
        !fe3_buf_append( buf, "\" Policy=\"" ) ||
        !fe3_buf_append_escaped_w( buf, cfg->ticket_type_policy ) ||
        !fe3_buf_append( buf, "\"/></wuws:WindowsUpdateTicketsToken></o:Security></s:Header>"
                              "<s:Body><" ) ||
        !fe3_buf_append( buf, action ) ||
        !fe3_buf_append( buf, " xmlns=\"" ) ||
        !fe3_buf_append_escaped_w( buf, ns ) ||
        !fe3_buf_append( buf, "\">" ))
        return FALSE;
    return TRUE;
}

static BOOL fe3_soap_finish( struct fe3_buf *buf, const char *action )
{
    return fe3_buf_append( buf, "</" ) && fe3_buf_append( buf, action ) &&
           fe3_buf_append( buf, "></s:Body></s:Envelope>" );
}

static char *fe3_strdup( const char *str )
{
    SIZE_T len;
    char *out;

    if (!str) return NULL;
    len = strlen( str ) + 1;
    if (!(out = malloc( len ))) return NULL;
    memcpy( out, str, len );
    return out;
}

static BOOL fe3_parse_cookie_response( const char *resp, char **enc_out, char **exp_out )
{
    struct fe3_xml_node *doc, *embedded;
    const char *enc, *exp;

    if (!(doc = fe3_xml_parse( resp, strlen( resp ) ))) return FALSE;
    enc = fe3_xml_child_text( doc, "EncryptedData" );
    exp = fe3_xml_child_text( doc, "Expiration" );
    if ((!enc || !exp) &&
        (embedded = fe3_xml_parse_embedded( doc, "<EncryptedData" )))
    {
        fe3_xml_node_free( doc );
        doc = embedded;
        enc = fe3_xml_child_text( doc, "EncryptedData" );
        exp = fe3_xml_child_text( doc, "Expiration" );
    }
    if (!enc || !*enc || !exp || !*exp ||
        !(*enc_out = fe3_strdup( enc )) || !(*exp_out = fe3_strdup( exp )))
    {
        free( *enc_out );
        free( *exp_out );
        *enc_out = NULL;
        *exp_out = NULL;
        fe3_xml_node_free( doc );
        return FALSE;
    }
    fe3_xml_node_free( doc );
    return TRUE;
}

static HRESULT fe3_fetch_file_urls( const struct fe3_service_config *cfg,
                                    struct fe3_candidate *cands, DWORD count )
{
    struct fe3_buf soap = {0}, ids = {0};
    struct fe3_xml_node *doc = NULL, **locations = NULL;
    char *resp = NULL, *tlu = NULL;
    SIZE_T loc_count = 0, loc_cap = 0, loc;
    DWORD i;
    HRESULT hr = S_OK;

    if (!count) return S_OK;

    for (i = 0; i < count; i++)
    {
        if (!fe3_buf_append( &ids, "<UpdateIdentity><UpdateID>" ) ||
            !fe3_buf_append_escaped( &ids, cands[i].update_id ) ||
            !fe3_buf_append( &ids, "</UpdateID><RevisionNumber>" ) ||
            !fe3_buf_append_escaped( &ids, cands[i].revision ) ||
            !fe3_buf_append( &ids, "</RevisionNumber></UpdateIdentity>" ))
        {
            hr = E_OUTOFMEMORY;
            goto done;
        }
    }

    if (!fe3_soap_start( &soap, cfg, "GetExtendedUpdateInfo2", cfg->update_secured_url ) ||
        !fe3_buf_append( &soap, "<updateIDs>" ) ||
        !fe3_buf_append( &soap, ids.data ? ids.data : "" ) ||
        !fe3_buf_append( &soap, "</updateIDs><infoTypes><XmlUpdateFragmentType>FileUrl</XmlUpdateFragmentType>"
                                "</infoTypes><deviceAttributes>" ) ||
        !fe3_buf_append_escaped_w( &soap, cfg->extended_device_attributes ) ||
        !fe3_buf_append( &soap, "</deviceAttributes>" ) ||
        !fe3_soap_finish( &soap, "GetExtendedUpdateInfo2" ))
    {
        hr = E_OUTOFMEMORY;
        goto done;
    }
    fe3_buf_free( &ids );

    hr = app_install_http_request( L"POST", cfg->update_secured_url, L"application/soap+xml; charset=utf-8",
                                   soap.data, (DWORD)soap.len, &resp, NULL );
    fe3_buf_free( &soap );
    if (FAILED(hr)) goto done;

    if (!(doc = fe3_xml_parse( resp, strlen( resp ) )))
    {
        hr = HRESULT_FROM_WIN32( ERROR_BAD_FORMAT );
        goto done;
    }
    if (cfg->tlu_host) tlu = fe3_wstr_to_utf8( cfg->tlu_host );
    if (!fe3_xml_collect_descendants( doc, "FileLocation", &locations, &loc_count, &loc_cap ))
    {
        hr = E_OUTOFMEMORY;
        goto done;
    }
    if (!loc_count)
    {
        struct fe3_xml_node *embedded = fe3_xml_parse_embedded( doc, "<FileLocation" );
        if (embedded)
        {
            fe3_xml_node_free( doc );
            doc = embedded;
            if (!fe3_xml_collect_descendants( doc, "FileLocation", &locations, &loc_count, &loc_cap ))
            {
                hr = E_OUTOFMEMORY;
                goto done;
            }
        }
    }

    for (loc = 0; loc < loc_count; loc++)
    {
        const char *loc_digest = fe3_xml_child_text( locations[loc], "FileDigest" );
        const char *loc_url = fe3_xml_child_text( locations[loc], "Url" );
        BOOL is_tlu = tlu && loc_url && strstr( loc_url, tlu );

        if (!loc_url || !*loc_url) continue;
        for (i = 0; i < count; i++)
        {
            BOOL match = FALSE;
            WCHAR *wide;

            if (cands[i].digest[0] && loc_digest && *loc_digest && !strcmp( cands[i].digest, loc_digest ))
                match = TRUE;
            else if (cands[i].file_guid[0] && strstr( loc_url, cands[i].file_guid ))
                match = TRUE;
            else if (count == 1)
                match = TRUE;

            if (match && (!cands[i].url[0] || is_tlu))
            {
                if (!(wide = fe3_utf8_to_wstr( loc_url ))) { hr = E_OUTOFMEMORY; goto done; }
                if (!fe3_copy_wstr_fixed( cands[i].url, ARRAY_SIZE(cands[i].url), wide ))
                {
                    free( wide );
                    WARN( "FileLocation Url too long for candidate %lu\n", i );
                    hr = HRESULT_FROM_WIN32( ERROR_BUFFER_OVERFLOW );
                    goto done;
                }
                free( wide );
                if (count > 1) break;
            }
        }
    }

    /* Per-UpdateIdentity fallback for any item missing from batched response */
    if (count > 1)
    {
        for (i = 0; i < count; i++)
        {
            if (!cands[i].url[0])
            {
                HRESULT subhr = fe3_fetch_file_urls( cfg, &cands[i], 1 );
                if (FAILED(subhr)) { hr = subhr; goto done; }
            }
        }
    }

done:
    free( locations );
    fe3_xml_node_free( doc );
    free( resp );
    free( tlu );
    fe3_buf_free( &ids );
    fe3_buf_free( &soap );
    return hr;
}

static HRESULT fe3_append_installed_ids( struct fe3_buf *buf, const WCHAR *ids )
{
    char *utf8 = NULL;
    const char *p;

    if (!fe3_buf_append( buf, "<InstalledNonLeafUpdateIDs>" )) return E_OUTOFMEMORY;
    if (ids && ids[0])
    {
        if (!(utf8 = fe3_wstr_to_utf8( ids ))) return E_OUTOFMEMORY;
        p = utf8;
        while (*p)
        {
            const char *start;
            while (*p && (*p < '0' || *p > '9')) p++;
            if (!*p) break;
            start = p;
            while (*p >= '0' && *p <= '9') p++;
            if (!fe3_buf_append( buf, "<int>" ) || !fe3_buf_append_len( buf, start, (SIZE_T)(p - start) ) ||
                !fe3_buf_append( buf, "</int>" ))
            {
                free( utf8 );
                return E_OUTOFMEMORY;
            }
        }
        free( utf8 );
    }
    return fe3_buf_append( buf, "</InstalledNonLeafUpdateIDs>" ) ? S_OK : E_OUTOFMEMORY;
}

static HRESULT app_install_resolve_store_packages( const WCHAR *product_id, WCHAR *pfn_out, SIZE_T pfn_cap,
                                                   struct fe3_candidate *main_out,
                                                   struct fe3_candidate *deps_out, DWORD *dep_count_out )
{
    struct fe3_service_config cfg = {0};
    struct fe3_buf dc = {0}, soap = {0};
    struct fe3_xml_node *doc = NULL, **update_infos = NULL;
    struct fe3_candidate all_needed[FE3_MAX_DEPS + 1];
    char *base_url = NULL, *market_utf8 = NULL, *langs_utf8 = NULL, *clean_utf8 = NULL;
    char *resp = NULL, *wu_cat = NULL, *pfn_utf8 = NULL, *enc_cookie = NULL, *exp_cookie = NULL;
    WCHAR *clean_id = NULL, *dc_url = NULL;
    SIZE_T update_count = 0, update_cap = 0, ui;
    DWORD needed_deps = 0, i;
    BOOL have_main = FALSE;
    int main_score = -1;
    HRESULT hr = S_OK;

    if (pfn_out && pfn_cap) pfn_out[0] = 0;
    *dep_count_out = 0;
    memset( main_out, 0, sizeof(*main_out) );
    if (!product_id || !product_id[0]) return HRESULT_FROM_WIN32( ERROR_INVALID_PARAMETER );

    if (!wcsnicmp( product_id, L"http://", 7 ) ||
        !wcsnicmp( product_id, L"https://", 8 ) ||
        !wcsnicmp( product_id, L"file://", 7 ))
    {
        if (!fe3_copy_wstr_fixed( main_out->url, ARRAY_SIZE(main_out->url), product_id ))
            return HRESULT_FROM_WIN32( ERROR_BUFFER_OVERFLOW );
        fe3_copy_utf8_fixed( main_out->file_ext, sizeof(main_out->file_ext), ".msixbundle" );
        return S_OK;
    }

    if (FAILED(hr = fe3_service_config_load( &cfg )))
    {
        WARN( "Store install service unavailable for %s hr=0x%08lx\n", debugstr_w(product_id), hr );
        return hr;
    }

    /* 1. DisplayCatalog -> WuCategoryId */
    {
        const WCHAR *slash = wcschr( product_id, L'/' );
        SIZE_T clen = slash ? (SIZE_T)(slash - product_id) : wcslen( product_id );

        if (!(clean_id = calloc( clen + 1, sizeof(WCHAR) ))) { hr = E_OUTOFMEMORY; goto done; }
        memcpy( clean_id, product_id, clen * sizeof(WCHAR) );
        if (!(clean_utf8 = fe3_wstr_to_utf8( clean_id ))) { hr = E_OUTOFMEMORY; goto done; }
        if (!(base_url = fe3_wstr_to_utf8( cfg.catalog_base_url )) ||
            !(market_utf8 = fe3_wstr_to_utf8( cfg.catalog_market )) ||
            !(langs_utf8 = fe3_wstr_to_utf8( cfg.catalog_languages ))) { hr = E_OUTOFMEMORY; goto done; }
        if (!fe3_buf_append( &dc, base_url ) || !fe3_buf_append( &dc, "?bigIds=" ) ||
            !fe3_buf_append( &dc, clean_utf8 ) || !fe3_buf_append( &dc, "&market=" ) ||
            !fe3_buf_append( &dc, market_utf8 ) || !fe3_buf_append( &dc, "&languages=" ) ||
            !fe3_buf_append( &dc, langs_utf8 ) ||
            !(dc_url = fe3_utf8_to_wstr( dc.data ))) { hr = E_OUTOFMEMORY; goto done; }
    }
    hr = app_install_http_request( L"GET", dc_url, NULL, NULL, 0, &resp, NULL );
    fe3_buf_free( &dc );
    if (FAILED(hr))
    {
        WARN( "DisplayCatalog request failed for %s hr=0x%08lx\n", debugstr_w(product_id), hr );
        goto done;
    }
    wu_cat = fe3_extract_json_string( resp, "\"WuCategoryId\":\"", "\"" );
    pfn_utf8 = fe3_extract_json_string( resp, "\"PackageFamilyName\":\"", "\"" );
    free( resp );
    resp = NULL;
    if (!wu_cat)
    {
        WARN( "WuCategoryId not found for %s\n", debugstr_w(product_id) );
        hr = HRESULT_FROM_WIN32( ERROR_BAD_FORMAT );
        goto done;
    }
    if (pfn_utf8 && pfn_utf8[0] && pfn_out && pfn_cap)
    {
        WCHAR *pfn_w = fe3_utf8_to_wstr( pfn_utf8 );
        if (!pfn_w) { hr = E_OUTOFMEMORY; goto done; }
        if (!fe3_copy_wstr_fixed( pfn_out, pfn_cap, pfn_w ))
        {
            free( pfn_w );
            hr = HRESULT_FROM_WIN32( ERROR_BUFFER_OVERFLOW );
            goto done;
        }
        free( pfn_w );
    }
    TRACE( "Resolved %s -> WuCategoryId=%s PFN=%s\n", debugstr_w(product_id),
           debugstr_a(wu_cat), debugstr_a(pfn_utf8 ? pfn_utf8 : "") );

    /* 2. GetCookie */
    if (!fe3_soap_start( &soap, &cfg, "GetCookie", cfg.update_service_url ) ||
        !fe3_soap_finish( &soap, "GetCookie" )) { hr = E_OUTOFMEMORY; goto done; }
    hr = app_install_http_request( L"POST", cfg.update_service_url, L"application/soap+xml; charset=utf-8",
                                   soap.data, (DWORD)soap.len, &resp, NULL );
    fe3_buf_free( &soap );
    if (FAILED(hr))
    {
        WARN( "GetCookie request failed for %s hr=0x%08lx\n", debugstr_w(product_id), hr );
        goto done;
    }
    if (!fe3_parse_cookie_response( resp, &enc_cookie, &exp_cookie ))
    {
        WARN( "GetCookie response missing cookie data\n" );
        hr = HRESULT_FROM_WIN32( ERROR_BAD_FORMAT );
        free( resp );
        resp = NULL;
        goto done;
    }
    free( resp );
    resp = NULL;

    /* 3. SyncUpdates */
    if (!fe3_soap_start( &soap, &cfg, "SyncUpdates", cfg.update_service_url ) ||
        !fe3_buf_append( &soap, "<cookie><Expiration>" ) ||
        !fe3_buf_append_escaped( &soap, exp_cookie ) ||
        !fe3_buf_append( &soap, "</Expiration><EncryptedData>" ) ||
        !fe3_buf_append_escaped( &soap, enc_cookie ) ||
        !fe3_buf_append( &soap, "</EncryptedData></cookie><parameters>"
                                "<ExpressQuery>false</ExpressQuery>" ))
    {
        hr = E_OUTOFMEMORY;
        goto done;
    }
    hr = fe3_append_installed_ids( &soap, cfg.installed_ids );
    if (FAILED(hr)) goto done;
    if (!fe3_buf_append( &soap, "<OtherCachedUpdateIDs/><SkipSoftwareSync>false</SkipSoftwareSync>"
                                "<NeedTwoGroupOutOfScopeUpdates>true</NeedTwoGroupOutOfScopeUpdates>"
                                "<FilterAppCategoryIds><CategoryIdentifier><Id>" ) ||
        !fe3_buf_append_escaped( &soap, wu_cat ) ||
        !fe3_buf_append( &soap, "</Id></CategoryIdentifier></FilterAppCategoryIds>"
                                "<TreatAppCategoryIdsAsInstalled>true</TreatAppCategoryIdsAsInstalled>"
                                "<AlsoPerformRegularSync>false</AlsoPerformRegularSync><ComputerSpec/>"
                                "<ExtendedUpdateInfoParameters><XmlUpdateFragmentTypes>"
                                "<XmlUpdateFragmentType>Extended</XmlUpdateFragmentType></XmlUpdateFragmentTypes>"
                                "<Locales><string>" ) ||
        !fe3_buf_append_escaped_w( &soap, cfg.update_locale ) ||
        !fe3_buf_append( &soap, "</string></Locales></ExtendedUpdateInfoParameters>"
                                "<ClientPreferredLanguages><string>" ) ||
        !fe3_buf_append_escaped_w( &soap, cfg.update_locale ) ||
        !fe3_buf_append( &soap, "</string></ClientPreferredLanguages>"
                                "<ProductsParameters><SyncCurrentVersionOnly>false</SyncCurrentVersionOnly>"
                                "<DeviceAttributes>" ) ||
        !fe3_buf_append_escaped_w( &soap, cfg.sync_device_attributes ) ||
        !fe3_buf_append( &soap, "</DeviceAttributes><CallerAttributes>" ) ||
        !fe3_buf_append_escaped_w( &soap, cfg.caller_attributes ) ||
        !fe3_buf_append( &soap, "</CallerAttributes><Products/></ProductsParameters>"
                                "</parameters>" ) ||
        !fe3_soap_finish( &soap, "SyncUpdates" ))
    {
        hr = E_OUTOFMEMORY;
        goto done;
    }

    hr = app_install_http_request( L"POST", cfg.update_service_url, L"application/soap+xml; charset=utf-8",
                                   soap.data, (DWORD)soap.len, &resp, NULL );
    fe3_buf_free( &soap );
    if (FAILED(hr))
    {
        WARN( "SyncUpdates request failed for %s hr=0x%08lx\n", debugstr_w(product_id), hr );
        goto done;
    }
    if (!(doc = fe3_xml_parse( resp, strlen( resp ) )))
    {
        WARN( "SyncUpdates response is not valid XML\n" );
        hr = HRESULT_FROM_WIN32( ERROR_BAD_FORMAT );
        free( resp );
        resp = NULL;
        goto done;
    }
    free( resp );
    resp = NULL;

    {
        struct fe3_xml_node *ext_node;
        struct fe3_candidate dep_cands[FE3_MAX_DEPS];
        DWORD cand_dep_count = 0;

        if (!fe3_xml_find_descendant( doc, "UpdateInfo" ))
        {
            struct fe3_xml_node *embedded = fe3_xml_parse_embedded( doc, "<UpdateInfo" );
            if (embedded)
            {
                fe3_xml_node_free( doc );
                doc = embedded;
            }
        }
        ext_node = fe3_xml_find_descendant( doc, "ExtendedUpdateInfo" );
        memset( dep_cands, 0, sizeof(dep_cands) );
        if (!fe3_xml_collect_descendants( doc, "UpdateInfo", &update_infos, &update_count, &update_cap ))
        {
            hr = E_OUTOFMEMORY;
            goto done;
        }
        for (ui = 0; ui < update_count; ui++)
        {
            struct fe3_xml_node *info = update_infos[ui];
            struct fe3_candidate cand;
            BOOL ext_is_fw = FALSE;
            const char *uid, *rev, *mon, *id_text, *appx;
            const char *appx_fw;

            if (!fe3_xml_find_descendant( info, "SecuredFragment" )) continue;
            uid = fe3_xml_find_attr_recursive( info, "UpdateID" );
            rev = fe3_xml_find_attr_recursive( info, "RevisionNumber" );
            mon = fe3_xml_find_attr_recursive( info, "PackageMoniker" );
            if (!uid || !*uid || !rev || !*rev) continue;

            memset( &cand, 0, sizeof(cand) );
            if (!fe3_copy_utf8_fixed( cand.update_id, sizeof(cand.update_id), uid ) ||
                !fe3_copy_utf8_fixed( cand.revision, sizeof(cand.revision), rev ))
                continue;
            if (mon && *mon && !fe3_copy_utf8_fixed( cand.moniker, sizeof(cand.moniker), mon ))
                continue;
            id_text = fe3_xml_child_text( info, "ID" );
            if (id_text && *id_text && !fe3_copy_utf8_fixed( cand.num_id, sizeof(cand.num_id), id_text ))
                continue;

            fe3_parse_moniker( &cand );
            if (!fe3_parse_extended_files_node( ext_node, &cand, &ext_is_fw )) continue;

            appx = fe3_xml_find_attr_recursive( info, "IsAppxFramework" );
            appx_fw = appx && !stricmp( appx, "true" ) ? appx : NULL;
            if (ext_is_fw || appx_fw ||
                fe3_xml_subtree_contains_ci( info, "\"content.isFramework\":true" ))
            {
                cand.is_framework = TRUE;
            }
            else if (pfn_utf8 && pfn_utf8[0] && cand.pkg_family[0] && stricmp( cand.pkg_family, pfn_utf8 ))
            {
                cand.is_framework = TRUE;
            }
            else if (!strnicmp( cand.pkg_name, "Microsoft.WindowsAppRuntime.", 28 ) ||
                     !strnicmp( cand.pkg_name, "Microsoft.VCLibs.", 17 ) ||
                     !strnicmp( cand.pkg_name, "Microsoft.UI.Xaml.", 18 ) ||
                     !strnicmp( cand.pkg_name, "Microsoft.NET.Native.", 21 ) ||
                     !stricmp( cand.pkg_name, "Microsoft.Services.Store.Engagement" ))
            {
                if (!pfn_utf8 || !pfn_utf8[0] || stricmp( cand.pkg_family, pfn_utf8 ))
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

        for (i = 0; i < cand_dep_count; i++)
        {
            if (!fe3_is_framework_installed( &dep_cands[i] ))
                all_needed[needed_deps++] = dep_cands[i];
        }
    }
    fe3_xml_node_free( doc );
    doc = NULL;

    if (!have_main)
    {
        WARN( "SyncUpdates returned no compatible unencrypted main package for %s\n", debugstr_w(product_id) );
        hr = HRESULT_FROM_WIN32( ERROR_NOT_FOUND );
        goto done;
    }

    all_needed[needed_deps] = *main_out;
    hr = fe3_fetch_file_urls( &cfg, all_needed, needed_deps + 1 );
    if (FAILED(hr))
    {
        WARN( "GetExtendedUpdateInfo2 failed for %s hr=0x%08lx\n", debugstr_w(product_id), hr );
        goto done;
    }
    if (!all_needed[needed_deps].url[0])
    {
        WARN( "GetExtendedUpdateInfo2 returned no FileLocation Url for %s\n", debugstr_w(product_id) );
        hr = HRESULT_FROM_WIN32( ERROR_NOT_FOUND );
        goto done;
    }

    *main_out = all_needed[needed_deps];
    for (i = 0; i < needed_deps; i++)
    {
        if (all_needed[i].url[0])
            deps_out[(*dep_count_out)++] = all_needed[i];
        else
            WARN( "GetExtendedUpdateInfo2 returned no Url for framework %s\n", debugstr_a(all_needed[i].moniker) );
    }

    WARN( "Resolved Store product %s -> main=%s (%s) + %lu framework dep(s)\n",
          debugstr_w(product_id), debugstr_a(main_out->moniker), debugstr_w(main_out->url), *dep_count_out );

done:
    free( resp );
    fe3_xml_node_free( doc );
    free( update_infos );
    free( wu_cat );
    free( pfn_utf8 );
    free( enc_cookie );
    free( exp_cookie );
    free( clean_id );
    free( base_url );
    free( market_utf8 );
    free( langs_utf8 );
    free( clean_utf8 );
    free( dc_url );
    fe3_buf_free( &dc );
    fe3_buf_free( &soap );
    fe3_config_free( &cfg );
    return hr;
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
    int printed;
    HSTRING h_uri_str = NULL;
    HRESULT hr;

    printed = swprintf( uri_str, ARRAY_SIZE(uri_str), L"file:///%s", local_path );
    if (printed < 0 || printed >= ARRAY_SIZE(uri_str))
        return HRESULT_FROM_WIN32( ERROR_BUFFER_OVERFLOW );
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
    hr = app_install_resolve_store_packages( prod_buf, pfn, ARRAY_SIZE(pfn), &main_pkg, deps, &dep_count );
    if (FAILED(hr)) goto failed;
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
        int printed;
        fe3_sanitize_filename( deps[k].moniker[0] ? deps[k].moniker : deps[k].update_id, fw_name, ARRAY_SIZE(fw_name) );
        MultiByteToWideChar( CP_UTF8, 0, deps[k].file_ext[0] ? deps[k].file_ext : ".appx", -1, ext_w, ARRAY_SIZE(ext_w) );
        printed = swprintf( deps[k].local_path, ARRAY_SIZE(deps[k].local_path), L"%s\\%s%s", dir, fw_name, ext_w );
        if (printed < 0 || printed >= ARRAY_SIZE(deps[k].local_path))
        {
            hr = HRESULT_FROM_WIN32( ERROR_BUFFER_OVERFLOW );
            goto failed;
        }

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
    {
        int printed = swprintf( main_pkg.local_path, ARRAY_SIZE(main_pkg.local_path), L"%s\\%s%s", dir, safe_id, ext_w );
        if (printed < 0 || printed >= ARRAY_SIZE(main_pkg.local_path))
        {
            hr = HRESULT_FROM_WIN32( ERROR_BUFFER_OVERFLOW );
            goto failed;
        }
    }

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
