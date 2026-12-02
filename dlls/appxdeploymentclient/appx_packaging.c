/*
 * IAppxFactory / IAppxBundleFactory / IAppxPackageReader implementation
 * for MSIX / AppX package inspection (used by winget / WindowsPackageManager).
 *
 * Copyright (C) 2026 Wine contributors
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
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "windef.h"
#include "winbase.h"
#include "winerror.h"
#include "objbase.h"
#include "shlwapi.h"
#include "wine/debug.h"
#include "appx_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(appx);

/* CLSIDs & IIDs from appxpackaging.h */
const GUID CLSID_AppxFactory =
    { 0x5842a140, 0xff9f, 0x4166, { 0x8f, 0x5c, 0x62, 0xf5, 0xb7, 0xb0, 0xc7, 0x81 } };
const GUID CLSID_AppxBundleFactory =
    { 0x378e0446, 0x5384, 0x43b7, { 0x88, 0x77, 0xe7, 0xdb, 0xdd, 0x88, 0x34, 0x46 } };

static const GUID IID_IAppxFactory =
    { 0xbeb94909, 0xe451, 0x438b, { 0xb5, 0xa7, 0xd7, 0x9e, 0x76, 0x7b, 0x75, 0xd8 } };
static const GUID IID_IAppxBundleFactory =
    { 0xbba65864, 0x965f, 0x4a5f, { 0x85, 0x5f, 0xf0, 0x74, 0xbd, 0xbf, 0x3a, 0x7b } };
static const GUID IID_IAppxPackageReader =
    { 0xb5c49650, 0x99bc, 0x481c, { 0x9a, 0x34, 0x3d, 0x53, 0xa4, 0x10, 0x67, 0x08 } };
static const GUID IID_IAppxFile =
    { 0x91df827b, 0x94fd, 0x468f, { 0x82, 0x7b, 0x57, 0xf4, 0x1b, 0x2f, 0x6f, 0x2e } };
static const GUID IID_IAppxManifestReader =
    { 0x4e1bd148, 0x55a0, 0x4480, { 0xa3, 0xd1, 0x15, 0x54, 0x47, 0x10, 0x63, 0x7c } };
static const GUID IID_IAppxManifestPackageId =
    { 0x283ce2d7, 0x7153, 0x4a91, { 0x96, 0x49, 0x7a, 0x0f, 0x72, 0x40, 0x94, 0x5f } };
static const GUID IID_IAppxBundleReader =
    { 0xdd75b8c0, 0xba76, 0x43b0, { 0xae, 0x0f, 0x68, 0x65, 0x6a, 0x1d, 0xc5, 0xc8 } };
static const GUID IID_IAppxBundleManifestReader =
    { 0xcf0ebbc1, 0xcc99, 0x4106, { 0x91, 0xeb, 0xe6, 0x74, 0x62, 0xe0, 0x4f, 0xb0 } };
static const GUID IID_IAppxBundleManifestPackageInfoEnumerator =
    { 0xf9b856ee, 0x49a6, 0x4e19, { 0xb2, 0xb0, 0x6a, 0x24, 0x06, 0xd6, 0x3a, 0x32 } };
static const GUID IID_IAppxBundleManifestPackageInfo =
    { 0x54cd06c1, 0x268f, 0x40bb, { 0x8e, 0xd2, 0x75, 0x7a, 0x9e, 0xba, 0xec, 0x8d } };

/* --- Minimal ZIP archive reader over IStream --- */

struct zip_entry
{
    WCHAR *name;
    UINT16 method;
    UINT32 comp_size;
    UINT32 uncomp_size;
    UINT64 lfh_offset;
};

struct zip_archive
{
    BYTE *data;
    SIZE_T size;
    struct zip_entry *entries;
    UINT32 count;
};

static inline UINT16 rd16( const BYTE *p ) { return p[0] | (p[1] << 8); }
static inline UINT32 rd32( const BYTE *p ) { return p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24); }

static void zip_free( struct zip_archive *z )
{
    UINT32 i;
    if (!z) return;
    for (i = 0; i < z->count; i++) free( z->entries[i].name );
    free( z->entries );
    free( z->data );
    free( z );
}

static HRESULT zip_open_stream( IStream *stream, struct zip_archive **out )
{
    STATSTG st;
    LARGE_INTEGER zero = { 0 };
    BYTE *buf = NULL;
    SIZE_T total = 0, cap = 0, pos = 0;
    ULONG got;
    HRESULT hr;
    struct zip_archive *z;
    UINT32 eocd_off = 0, cd_off, cd_size, n_entries, i;
    BOOL found_eocd = FALSE;

    *out = NULL;
    if (!stream) return E_INVALIDARG;

    memset( &st, 0, sizeof(st) );
    hr = IStream_Stat( stream, &st, STATFLAG_NONAME );
    TRACE( "Stat hr=%08lx cbSize=%I64u\n", hr, st.cbSize.QuadPart );
    IStream_Seek( stream, zero, STREAM_SEEK_SET, NULL );

    if (SUCCEEDED(hr) && st.cbSize.QuadPart >= 22 && st.cbSize.QuadPart <= 0x7fffffff)
    {
        cap = (SIZE_T)st.cbSize.QuadPart;
        buf = malloc( cap );
        if (!buf) return E_OUTOFMEMORY;
        while (pos < cap)
        {
            ULONG chunk = (ULONG)min( cap - pos, 1024 * 1024 );
            got = 0;
            hr = IStream_Read( stream, buf + pos, chunk, &got );
            if (FAILED(hr) || got == 0) break;
            pos += got;
        }
        total = pos;
    }
    else
    {
        cap = 65536;
        buf = malloc( cap );
        if (!buf) return E_OUTOFMEMORY;
        for (;;)
        {
            if (total + 65536 > cap)
            {
                BYTE *nb;
                if (cap >= 0x7fffffff) { free( buf ); return E_OUTOFMEMORY; }
                cap = (cap <= 0x3fffffff) ? cap * 2 : 0x7fffffff;
                nb = realloc( buf, cap );
                if (!nb) { free( buf ); return E_OUTOFMEMORY; }
                buf = nb;
            }
            got = 0;
            hr = IStream_Read( stream, buf + total, 65536, &got );
            if (FAILED(hr) || got == 0) break;
            total += got;
        }
    }
    TRACE( "read total=%Iu\n", total );
    if (total < 22) { free( buf ); return APPX_E_MISSING_REQUIRED_FILE; }

    /* Find EOCD signature 0x06054b50 */
    {
        SIZE_T min_off = total > 65557 ? total - 65557 : 0;
        SIZE_T k = total - 22;
        for (;;)
        {
            if (buf[k] == 0x50 && buf[k+1] == 0x4b && buf[k+2] == 0x05 && buf[k+3] == 0x06)
            {
                eocd_off = (UINT32)k;
                found_eocd = TRUE;
                break;
            }
            if (k == min_off) break;
            k--;
        }
    }
    if (!found_eocd) { TRACE( "no EOCD total=%Iu head=%02x%02x%02x%02x tail=%02x%02x%02x%02x\n", total, buf[0], buf[1], buf[2], buf[3], buf[total-4], buf[total-3], buf[total-2], buf[total-1] ); free( buf ); return APPX_E_MISSING_REQUIRED_FILE; }

    n_entries = rd16( buf + eocd_off + 10 );
    cd_size = rd32( buf + eocd_off + 12 );
    cd_off = rd32( buf + eocd_off + 16 );
    if ((n_entries == 0xffff || cd_size == 0xffffffff || cd_off == 0xffffffff) && eocd_off >= 20)
    {
        UINT32 loc = eocd_off - 20;
        if (rd32( buf + loc ) == 0x07064b50)
        {
            UINT64 z64_off = (UINT64)rd32( buf + loc + 8 ) | ((UINT64)rd32( buf + loc + 12 ) << 32);
            if (z64_off + 56 <= total && rd32( buf + z64_off ) == 0x06064b50)
            {
                n_entries = rd32( buf + z64_off + 32 );
                cd_size = rd32( buf + z64_off + 40 );
                cd_off = rd32( buf + z64_off + 48 );
            }
        }
    }
    if ((SIZE_T)cd_off + cd_size > total) { TRACE( "bad CD off=%u sz=%u total=%Iu\n", cd_off, cd_size, total ); free( buf ); return APPX_E_MISSING_REQUIRED_FILE; }

    z = calloc( 1, sizeof(*z) );
    if (!z) { free( buf ); return E_OUTOFMEMORY; }
    z->data = buf;
    z->size = total;
    z->entries = calloc( n_entries ? n_entries : 1, sizeof(*z->entries) );
    if (!z->entries) { zip_free( z ); return E_OUTOFMEMORY; }

    pos = cd_off;
    for (i = 0; i < n_entries && pos + 46 <= total; i++)
    {
        UINT16 fn_len, ex_len, cm_len, wlen;
        const char *fn;
        if (rd32( buf + pos ) != 0x02014b50) break;
        z->entries[i].method = rd16( buf + pos + 10 );
        z->entries[i].comp_size = rd32( buf + pos + 20 );
        z->entries[i].uncomp_size = rd32( buf + pos + 24 );
        fn_len = rd16( buf + pos + 28 );
        ex_len = rd16( buf + pos + 30 );
        cm_len = rd16( buf + pos + 32 );
        z->entries[i].lfh_offset = rd32( buf + pos + 42 );
        if (pos + 46 + fn_len > total) break;
        fn = (const char *)(buf + pos + 46);
        wlen = MultiByteToWideChar( CP_UTF8, 0, fn, fn_len, NULL, 0 );
        z->entries[i].name = malloc( (wlen + 1) * sizeof(WCHAR) );
        if (z->entries[i].name)
        {
            UINT16 k;
            MultiByteToWideChar( CP_UTF8, 0, fn, fn_len, z->entries[i].name, wlen );
            z->entries[i].name[wlen] = 0;
            for (k = 0; k < wlen; k++)
                if (z->entries[i].name[k] == '\\') z->entries[i].name[k] = '/';
        }
        z->count++;
        pos += 46 + fn_len + ex_len + cm_len;
    }

    *out = z;
    return S_OK;
}

static const struct zip_entry *zip_find( const struct zip_archive *z, const WCHAR *name )
{
    WCHAR norm[MAX_PATH];
    SIZE_T i, len = wcslen( name );
    if (len >= MAX_PATH) len = MAX_PATH - 1;
    for (i = 0; i < len; i++) norm[i] = (name[i] == '\\') ? '/' : name[i];
    norm[len] = 0;
    for (i = 0; i < z->count; i++)
    {
        if (z->entries[i].name && !wcsicmp( z->entries[i].name, norm ))
            return &z->entries[i];
    }
    return NULL;
}

static void *z_alloc_fn( void *opaque, unsigned int items, unsigned int size )
{
    return calloc( items, size );
}

static void z_free_fn( void *opaque, void *address )
{
    free( address );
}

static HRESULT zip_extract( const struct zip_archive *z, const struct zip_entry *e, BYTE **out_buf, SIZE_T *out_len )
{
    SIZE_T lfh = (SIZE_T)e->lfh_offset;
    UINT16 fn_len, ex_len;
    SIZE_T data_off;
    BYTE *dst;

    *out_buf = NULL;
    *out_len = 0;
    TRACE( "method=%u comp=%u uncomp=%u lfh=%I64u zsize=%Iu\n", e->method, e->comp_size, e->uncomp_size, e->lfh_offset, z->size );
    if (lfh + 30 > z->size || rd32( z->data + lfh ) != 0x04034b50) return E_FAIL;
    fn_len = rd16( z->data + lfh + 26 );
    ex_len = rd16( z->data + lfh + 28 );
    data_off = lfh + 30 + fn_len + ex_len;
    if (data_off + e->comp_size > z->size) return E_FAIL;

    dst = malloc( e->uncomp_size ? e->uncomp_size : 1 );
    if (!dst) return E_OUTOFMEMORY;

    if (e->method == 0)
    {
        if (e->comp_size < e->uncomp_size) { free( dst ); return E_FAIL; }
        memcpy( dst, z->data + data_off, e->uncomp_size );
    }
    else if (e->method == 8)
    {
        z_stream zs;
        int ret;
        memset( &zs, 0, sizeof(zs) );
        zs.zalloc = z_alloc_fn;
        zs.zfree = z_free_fn;
        zs.next_in = z->data + data_off;
        zs.avail_in = e->comp_size;
        zs.next_out = dst;
        zs.avail_out = e->uncomp_size;
        if (inflateInit2( &zs, -MAX_WBITS ) != Z_OK) { TRACE( "inflateInit2 failed\n" ); free( dst ); return E_FAIL; }
        ret = inflate( &zs, Z_FINISH );
        inflateEnd( &zs );
        if (ret != Z_STREAM_END && ret != Z_OK) { TRACE( "inflate ret=%d\n", ret ); free( dst ); return E_FAIL; }
    }
    else
    {
        free( dst );
        return E_NOTIMPL;
    }

    *out_buf = dst;
    *out_len = e->uncomp_size;
    return S_OK;
}

static HRESULT make_mem_stream( const BYTE *buf, SIZE_T len, IStream **out )
{
    HGLOBAL hg;
    void *p;
    HRESULT hr;
    *out = NULL;
    hg = GlobalAlloc( GMEM_MOVEABLE, len ? len : 1 );
    if (!hg) return E_OUTOFMEMORY;
    p = GlobalLock( hg );
    if (len && p) memcpy( p, buf, len );
    GlobalUnlock( hg );
    hr = CreateStreamOnHGlobal( hg, TRUE, out );
    if (FAILED(hr)) GlobalFree( hg );
    return hr;
}

static LPWSTR co_strdupW( const WCHAR *s )
{
    SIZE_T sz = (wcslen( s ) + 1) * sizeof(WCHAR);
    LPWSTR p = CoTaskMemAlloc( sz );
    if (p) memcpy( p, s, sz );
    return p;
}

/* --- IAppxFile --- */

struct appx_file
{
    const void *lpVtbl;
    LONG ref;
    WCHAR *name;
    UINT32 comp_opt;
    BYTE *bytes;
    SIZE_T size;
};

static HRESULT WINAPI appx_file_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAppxFile ))
    {
        *out = iface;
        InterlockedIncrement( &((struct appx_file *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI appx_file_AddRef( void *iface )
{
    return InterlockedIncrement( &((struct appx_file *)iface)->ref );
}

static ULONG WINAPI appx_file_Release( void *iface )
{
    struct appx_file *impl = iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        free( impl->name );
        free( impl->bytes );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI appx_file_GetCompressionOption( void *iface, UINT32 *opt )
{
    struct appx_file *impl = iface;
    if (!opt) return E_POINTER;
    *opt = impl->comp_opt;
    return S_OK;
}

static HRESULT WINAPI appx_file_GetContentType( void *iface, LPWSTR *type )
{
    if (!type) return E_POINTER;
    *type = co_strdupW( L"application/octet-stream" );
    return *type ? S_OK : E_OUTOFMEMORY;
}

static HRESULT WINAPI appx_file_GetName( void *iface, LPWSTR *name )
{
    struct appx_file *impl = iface;
    if (!name) return E_POINTER;
    *name = co_strdupW( impl->name );
    return *name ? S_OK : E_OUTOFMEMORY;
}

static HRESULT WINAPI appx_file_GetSize( void *iface, UINT64 *size )
{
    struct appx_file *impl = iface;
    if (!size) return E_POINTER;
    *size = impl->size;
    return S_OK;
}

static HRESULT WINAPI appx_file_GetStream( void *iface, IStream **stream )
{
    struct appx_file *impl = iface;
    if (!stream) return E_POINTER;
    return make_mem_stream( impl->bytes, impl->size, stream );
}

static const void *appx_file_vtbl[] =
{
    appx_file_QueryInterface,
    appx_file_AddRef,
    appx_file_Release,
    appx_file_GetCompressionOption,
    appx_file_GetContentType,
    appx_file_GetName,
    appx_file_GetSize,
    appx_file_GetStream,
};

static HRESULT appx_file_create_from_entry( const struct zip_archive *z, const struct zip_entry *e, void **out )
{
    struct appx_file *impl;
    BYTE *buf = NULL;
    SIZE_T len = 0;
    HRESULT hr;

    *out = NULL;
    hr = zip_extract( z, e, &buf, &len );
    if (FAILED(hr)) return hr;

    impl = calloc( 1, sizeof(*impl) );
    if (!impl) { free( buf ); return E_OUTOFMEMORY; }
    impl->lpVtbl = appx_file_vtbl;
    impl->ref = 1;
    impl->name = wcsdup( e->name );
    impl->comp_opt = (e->method == 0) ? 0 : 1;
    impl->bytes = buf;
    impl->size = len;
    *out = impl;
    return S_OK;
}

/* --- IAppxManifestPackageId / IAppxManifestProperties / IAppxManifestReader --- */

struct appx_manifest
{
    const void *lpVtbl_reader;
    const void *lpVtbl_pkgid;
    const void *lpVtbl_props;
    LONG ref;
    BYTE *xml_bytes;
    SIZE_T xml_len;
    WCHAR name[256];
    WCHAR publisher[512];
    WCHAR arch[64];
    WCHAR resource_id[128];
    UINT64 version;
    WCHAR display_name[256];
    WCHAR publisher_display[256];
    WCHAR description[512];
};

static BOOL extract_xml_attr( const char *xml, const char *tag, const char *attr, WCHAR *out, SIZE_T out_cap )
{
    const char *t = strstr( xml, tag );
    const char *gt, *p, *q;
    char pat[128];
    if (!t) return FALSE;
    gt = strchr( t, '>' );
    if (!gt) return FALSE;
    snprintf( pat, sizeof(pat), "%s=\"", attr );
    p = strstr( t, pat );
    if (!p || p > gt) return FALSE;
    p += strlen( pat );
    q = strchr( p, '"' );
    if (!q || q > gt) return FALSE;
    MultiByteToWideChar( CP_UTF8, 0, p, (int)(q - p), out, (int)(out_cap - 1) );
    out[min((SIZE_T)(q - p), out_cap - 1)] = 0;
    return TRUE;
}

static UINT64 parse_version_str( const WCHAR *s )
{
    UINT64 a = 0, b = 0, c = 0, d = 0;
    swscanf( s, L"%I64u.%I64u.%I64u.%I64u", &a, &b, &c, &d );
    return (a << 48) | (b << 32) | (c << 16) | d;
}

static const GUID IID_IAppxManifestPackageId2 =
    { 0x2256999d, 0xd617, 0x42f1, { 0x88, 0x0e, 0x0b, 0xa4, 0x54, 0x23, 0x19, 0xd5 } };

static HRESULT WINAPI pkgid_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_pkgid));
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IAppxManifestPackageId ) ||
        IsEqualGUID( iid, &IID_IAppxManifestPackageId2 ))
    {
        *out = iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI pkgid_AddRef( void *iface )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_pkgid));
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI pkgid_Release( void *iface )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_pkgid));
    return ((ULONG (WINAPI *)(void *))((void **)impl->lpVtbl_reader)[2])( &impl->lpVtbl_reader );
}

static HRESULT WINAPI pkgid_GetName( void *iface, LPWSTR *name )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_pkgid));
    if (!name) return E_POINTER;
    *name = co_strdupW( impl->name );
    return *name ? S_OK : E_OUTOFMEMORY;
}

static HRESULT WINAPI pkgid_GetArchitecture( void *iface, UINT32 *arch )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_pkgid));
    if (!arch) return E_POINTER;
    if (!wcsicmp( impl->arch, L"x86" )) *arch = 0;
    else if (!wcsicmp( impl->arch, L"arm" )) *arch = 5;
    else if (!wcsicmp( impl->arch, L"x64" )) *arch = 9;
    else if (!wcsicmp( impl->arch, L"arm64" )) *arch = 12;
    else *arch = 11; /* neutral */
    return S_OK;
}

static HRESULT WINAPI pkgid_GetPublisher( void *iface, LPWSTR *pub )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_pkgid));
    if (!pub) return E_POINTER;
    *pub = co_strdupW( impl->publisher );
    return *pub ? S_OK : E_OUTOFMEMORY;
}

static HRESULT WINAPI pkgid_GetVersion( void *iface, UINT64 *ver )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_pkgid));
    if (!ver) return E_POINTER;
    *ver = impl->version;
    return S_OK;
}

static HRESULT WINAPI pkgid_GetResourceId( void *iface, LPWSTR *res )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_pkgid));
    if (!res) return E_POINTER;
    *res = impl->resource_id[0] ? co_strdupW( impl->resource_id ) : NULL;
    return S_OK;
}

static HRESULT WINAPI pkgid_ComparePublisher( void *iface, LPCWSTR other, BOOL *same )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_pkgid));
    if (!same) return E_POINTER;
    *same = other && !wcsicmp( impl->publisher, other );
    return S_OK;
}

static HRESULT WINAPI pkgid_GetPackageFullName( void *iface, LPWSTR *full )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_pkgid));
    WCHAR buf[512], pub_id[64];
    if (!full) return E_POINTER;
    if (!appx_derive_publisher_id( impl->publisher, pub_id, ARRAY_SIZE(pub_id) ))
        return HRESULT_FROM_WIN32( ERROR_INVALID_DATA );
    swprintf( buf, ARRAY_SIZE(buf), L"%s_%u.%u.%u.%u_%s_%s_%s",
              impl->name,
              (UINT)(impl->version >> 48), (UINT)((impl->version >> 32) & 0xffff),
              (UINT)((impl->version >> 16) & 0xffff), (UINT)(impl->version & 0xffff),
              impl->arch[0] ? impl->arch : L"neutral",
              impl->resource_id, pub_id );
    *full = co_strdupW( buf );
    return *full ? S_OK : E_OUTOFMEMORY;
}

static HRESULT WINAPI pkgid_GetPackageFamilyName( void *iface, LPWSTR *fam )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_pkgid));
    WCHAR buf[384], pub_id[64];
    if (!fam) return E_POINTER;
    if (!appx_derive_publisher_id( impl->publisher, pub_id, ARRAY_SIZE(pub_id) ))
        return HRESULT_FROM_WIN32( ERROR_INVALID_DATA );
    swprintf( buf, ARRAY_SIZE(buf), L"%s_%s", impl->name, pub_id );
    *fam = co_strdupW( buf );
    return *fam ? S_OK : E_OUTOFMEMORY;
}

static const void *appx_pkgid_vtbl[] =
{
    pkgid_QueryInterface,
    pkgid_AddRef,
    pkgid_Release,
    pkgid_GetName,
    pkgid_GetArchitecture,
    pkgid_GetPublisher,
    pkgid_GetVersion,
    pkgid_GetResourceId,
    pkgid_ComparePublisher,
    pkgid_GetPackageFullName,
    pkgid_GetPackageFamilyName,
    pkgid_GetArchitecture, /* IAppxManifestPackageId2::GetArchitecture2 */
};

static const GUID IID_IAppxManifestReader2 =
    { 0xd06f67bc, 0xb31d, 0x4eba, { 0xa8, 0xaf, 0x63, 0x8e, 0x73, 0xe7, 0x7b, 0x4d } };
static const GUID IID_IAppxManifestReader3 =
    { 0xc43825ab, 0x69b7, 0x400a, { 0x97, 0x09, 0xcc, 0x37, 0xf5, 0xa7, 0x2d, 0x24 } };

static HRESULT WINAPI manifest_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct appx_manifest *impl = iface;
    if (!out) return E_POINTER;
    TRACE( "iid %s\n", debugstr_guid( iid ) );
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IAppxManifestReader ) ||
        IsEqualGUID( iid, &IID_IAppxManifestReader2 ) ||
        IsEqualGUID( iid, &IID_IAppxManifestReader3 ))
    {
        *out = iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI manifest_AddRef( void *iface )
{
    struct appx_manifest *impl = iface;
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI manifest_Release( void *iface )
{
    struct appx_manifest *impl = iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        free( impl->xml_bytes );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI manifest_GetPackageId( void *iface, void **pkgid )
{
    struct appx_manifest *impl = iface;
    if (!pkgid) return E_POINTER;
    *pkgid = &impl->lpVtbl_pkgid;
    InterlockedIncrement( &impl->ref );
    return S_OK;
}

static BOOL extract_xml_elem( const BYTE *xml_bytes, SIZE_T xml_len, const char *elem, WCHAR *out, SIZE_T out_cap )
{
    char open_tag[128], close_tag[128];
    const char *xml = (const char *)xml_bytes;
    const char *start, *end, *p;
    int len;

    if (!xml || !xml_len || !elem || !out || !out_cap) return FALSE;
    out[0] = 0;
    snprintf( open_tag, sizeof(open_tag), "<%s>", elem );
    snprintf( close_tag, sizeof(close_tag), "</%s>", elem );
    start = strstr( xml, open_tag );
    if (!start) return FALSE;
    start += strlen( open_tag );
    end = strstr( start, close_tag );
    if (!end || end < start) return FALSE;
    p = start;
    len = MultiByteToWideChar( CP_UTF8, 0, p, (int)(end - p), out, (int)(out_cap - 1) );
    if (len < 0) len = 0;
    out[len] = 0;
    return TRUE;
}

static const GUID IID_IAppxManifestProperties =
    { 0x03faf64d, 0xf26f, 0x4b2c, { 0xaa, 0xf7, 0x8f, 0xe7, 0x78, 0x9b, 0x8b, 0xca } };

static HRESULT WINAPI props_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_props));
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAppxManifestProperties ))
    {
        *out = iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI props_AddRef( void *iface )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_props));
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI props_Release( void *iface )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_props));
    return ((ULONG (WINAPI *)(void *))((void **)impl->lpVtbl_reader)[2])( &impl->lpVtbl_reader );
}

static HRESULT WINAPI props_GetBoolValue( void *iface, LPCWSTR name, BOOL *value )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_props));
    char name_utf8[128];
    WCHAR val[64];

    if (!name || !value) return E_POINTER;
    *value = FALSE;
    WideCharToMultiByte( CP_UTF8, 0, name, -1, name_utf8, sizeof(name_utf8), NULL, NULL );
    if (extract_xml_elem( impl->xml_bytes, impl->xml_len, name_utf8, val, ARRAY_SIZE(val) ))
        *value = !wcsicmp( val, L"true" ) || !wcscmp( val, L"1" );
    return S_OK;
}

static HRESULT WINAPI props_GetStringValue( void *iface, LPCWSTR name, LPWSTR *value )
{
    struct appx_manifest *impl = (struct appx_manifest *)((BYTE *)iface - offsetof(struct appx_manifest, lpVtbl_props));
    char name_utf8[128];
    WCHAR val[512];

    if (!name || !value) return E_POINTER;
    *value = NULL;
    TRACE( "name %s\n", debugstr_w( name ) );
    WideCharToMultiByte( CP_UTF8, 0, name, -1, name_utf8, sizeof(name_utf8), NULL, NULL );
    if (extract_xml_elem( impl->xml_bytes, impl->xml_len, name_utf8, val, ARRAY_SIZE(val) ))
    {
        *value = co_strdupW( val );
        return *value ? S_OK : E_OUTOFMEMORY;
    }
    if (!wcscmp( name, L"Publisher" ) && impl->publisher[0])
    {
        *value = co_strdupW( impl->publisher );
        return *value ? S_OK : E_OUTOFMEMORY;
    }
    return S_OK;
}

static const void *appx_props_vtbl[] =
{
    props_QueryInterface,
    props_AddRef,
    props_Release,
    props_GetBoolValue,
    props_GetStringValue,
};

static HRESULT WINAPI empty_enum_QueryInterface( void *iface, REFIID iid, void **out )
{
    static const GUID IID_IAppxManifestPackageDependenciesEnumerator =
        { 0xb43bbcf9, 0x65a6, 0x42dd, { 0xba, 0xc0, 0x8c, 0x67, 0x41, 0xe7, 0xf5, 0xa4 } };
    static const GUID IID_IAppxManifestCapabilitiesEnumerator =
        { 0x11d22258, 0xf470, 0x42c1, { 0xb2, 0x91, 0x83, 0x61, 0xc5, 0x43, 0x7e, 0x41 } };
    static const GUID IID_IAppxManifestResourcesEnumerator =
        { 0xde4dfbbd, 0x881a, 0x48bb, { 0x85, 0x8c, 0xd6, 0xf2, 0xbb, 0xae, 0x6e, 0x2a } };
    static const GUID IID_IAppxManifestDeviceCapabilitiesEnumerator =
        { 0x30204541, 0x427b, 0x4a1c, { 0xba, 0xcf, 0x65, 0x5b, 0xf4, 0x63, 0xa5, 0x40 } };
    static const GUID IID_IAppxManifestApplicationsEnumerator =
        { 0x9eb8a55a, 0xf04b, 0x4d0d, { 0x80, 0x8d, 0x68, 0x61, 0x85, 0xd4, 0x84, 0x7a } };
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IAppxManifestPackageDependenciesEnumerator ) ||
        IsEqualGUID( iid, &IID_IAppxManifestCapabilitiesEnumerator ) ||
        IsEqualGUID( iid, &IID_IAppxManifestResourcesEnumerator ) ||
        IsEqualGUID( iid, &IID_IAppxManifestDeviceCapabilitiesEnumerator ) ||
        IsEqualGUID( iid, &IID_IAppxManifestApplicationsEnumerator ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI empty_enum_AddRef( void *iface ) { return 2; }
static ULONG WINAPI empty_enum_Release( void *iface ) { return 1; }
static HRESULT WINAPI empty_enum_GetCurrent( void *iface, void **cur ) { if (cur) *cur = NULL; return E_BOUNDS; }
static HRESULT WINAPI empty_enum_GetHasCurrent( void *iface, BOOL *has ) { if (has) *has = FALSE; return S_OK; }
static HRESULT WINAPI empty_enum_MoveNext( void *iface, BOOL *has ) { if (has) *has = FALSE; return S_OK; }

static const void *empty_enum_vtbl[] =
{
    empty_enum_QueryInterface,
    empty_enum_AddRef,
    empty_enum_Release,
    empty_enum_GetCurrent,
    empty_enum_GetHasCurrent,
    empty_enum_MoveNext,
};
static struct { const void *lpVtbl; } empty_enum_obj = { empty_enum_vtbl };

static HRESULT WINAPI manifest_GetProperties( void *iface, void **props )
{
    struct appx_manifest *impl = iface;
    if (!props) return E_POINTER;
    *props = &impl->lpVtbl_props;
    InterlockedIncrement( &impl->ref );
    return S_OK;
}

static HRESULT WINAPI manifest_GetPackageDependencies( void *iface, void **deps )
{
    if (!deps) return E_POINTER;
    *deps = &empty_enum_obj;
    return S_OK;
}

static HRESULT WINAPI manifest_GetCapabilities( void *iface, UINT32 *caps )
{
    if (caps) *caps = 0;
    return S_OK;
}

static HRESULT WINAPI manifest_GetResources( void *iface, void **res )
{
    if (!res) return E_POINTER;
    *res = &empty_enum_obj;
    return S_OK;
}

static HRESULT WINAPI manifest_GetDeviceCapabilities( void *iface, void **dc )
{
    if (!dc) return E_POINTER;
    *dc = &empty_enum_obj;
    return S_OK;
}

static HRESULT WINAPI manifest_GetPrerequisite( void *iface, LPCWSTR name, UINT64 *val )
{
    if (val) *val = 0;
    return S_OK;
}

static HRESULT WINAPI manifest_GetApplications( void *iface, void **apps )
{
    if (!apps) return E_POINTER;
    *apps = &empty_enum_obj;
    return S_OK;
}

static HRESULT WINAPI manifest_GetStream( void *iface, IStream **stream )
{
    struct appx_manifest *impl = iface;
    if (!stream) return E_POINTER;
    return make_mem_stream( impl->xml_bytes, impl->xml_len, stream );
}

static HRESULT WINAPI manifest_GetQualifiedResources( void *iface, void **res )
{
    if (!res) return E_POINTER;
    *res = &empty_enum_obj;
    return S_OK;
}

static HRESULT WINAPI manifest_GetTargetDeviceFamilies( void *iface, UINT32 filter, void **tdf )
{
    if (!tdf) return E_POINTER;
    *tdf = &empty_enum_obj;
    return S_OK;
}

static const void *appx_manifest_vtbl[] =
{
    manifest_QueryInterface,
    manifest_AddRef,
    manifest_Release,
    manifest_GetPackageId,
    manifest_GetProperties,
    manifest_GetPackageDependencies,
    manifest_GetCapabilities,
    manifest_GetResources,
    manifest_GetDeviceCapabilities,
    manifest_GetPrerequisite,
    manifest_GetApplications,
    manifest_GetStream,
    manifest_GetQualifiedResources,
    manifest_GetTargetDeviceFamilies,
};

/* --- IAppxPackageReader --- */

static const GUID IID_IAppxDigestProvider =
    { 0x9fe2702b, 0x7640, 0x4659, { 0x8e, 0x6c, 0x34, 0x9e, 0x43, 0xc4, 0xcd, 0xbd } };

struct appx_package_reader
{
    const void *lpVtbl;
    const void *lpVtbl_digest;
    LONG ref;
    struct zip_archive *zip;
};

static HRESULT WINAPI pkg_reader_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct appx_package_reader *impl = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAppxPackageReader ))
    {
        *out = &impl->lpVtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAppxDigestProvider ))
    {
        *out = &impl->lpVtbl_digest;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI pkg_reader_AddRef( void *iface )
{
    return InterlockedIncrement( &((struct appx_package_reader *)iface)->ref );
}

static ULONG WINAPI pkg_reader_Release( void *iface )
{
    struct appx_package_reader *impl = iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        zip_free( impl->zip );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI pkg_reader_GetBlockMap( void *iface, void **bm )
{
    FIXME( "GetBlockMap stub\n" );
    if (bm) *bm = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI pkg_reader_GetFootprintFile( void *iface, UINT32 type, void **file )
{
    struct appx_package_reader *impl = iface;
    const WCHAR *name = NULL;
    const struct zip_entry *e;

    TRACE( "type %u\n", type );
    if (!file) return E_POINTER;
    *file = NULL;
    switch (type)
    {
    case 0: name = L"AppxManifest.xml"; break;
    case 1: name = L"AppxBlockMap.xml"; break;
    case 2: name = L"AppxSignature.p7x"; break;
    case 3: name = L"AppxMetadata/CodeIntegrity.cat"; break;
    default: return E_INVALIDARG;
    }
    e = zip_find( impl->zip, name );
    if (!e) return APPX_E_MISSING_REQUIRED_FILE;
    return appx_file_create_from_entry( impl->zip, e, file );
}

static HRESULT WINAPI pkg_reader_GetPayloadFile( void *iface, LPCWSTR file_name, void **file )
{
    struct appx_package_reader *impl = iface;
    const struct zip_entry *e;

    TRACE( "file %s\n", debugstr_w( file_name ) );
    if (!file || !file_name) return E_INVALIDARG;
    *file = NULL;
    e = zip_find( impl->zip, file_name );
    if (!e) return HRESULT_FROM_WIN32( ERROR_FILE_NOT_FOUND );
    return appx_file_create_from_entry( impl->zip, e, file );
}

static HRESULT WINAPI pkg_reader_GetPayloadFiles( void *iface, void **enum_out )
{
    FIXME( "GetPayloadFiles stub\n" );
    if (enum_out) *enum_out = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI pkg_reader_GetManifest( void *iface, void **manifest_out )
{
    struct appx_package_reader *impl = iface;
    const struct zip_entry *e;
    BYTE *buf = NULL;
    SIZE_T len = 0;
    char *xml_str;
    struct appx_manifest *m;
    WCHAR ver_w[64] = { 0 };
    HRESULT hr;

    TRACE( "\n" );
    if (!manifest_out) return E_POINTER;
    *manifest_out = NULL;
    e = zip_find( impl->zip, L"AppxManifest.xml" );
    if (!e) return APPX_E_MISSING_REQUIRED_FILE;
    hr = zip_extract( impl->zip, e, &buf, &len );
    TRACE( "zip_extract AppxManifest.xml hr=%08lx len=%Iu\n", hr, len );
    if (FAILED(hr)) return hr;

    xml_str = malloc( len + 1 );
    if (!xml_str) { free( buf ); return E_OUTOFMEMORY; }
    memcpy( xml_str, buf, len );
    xml_str[len] = 0;

    m = calloc( 1, sizeof(*m) );
    if (!m) { free( xml_str ); free( buf ); return E_OUTOFMEMORY; }
    m->lpVtbl_reader = appx_manifest_vtbl;
    m->lpVtbl_pkgid = appx_pkgid_vtbl;
    m->lpVtbl_props = appx_props_vtbl;
    m->ref = 1;
    m->xml_bytes = buf;
    m->xml_len = len;
    extract_xml_attr( xml_str, "<Identity", "Name", m->name, ARRAY_SIZE(m->name) );
    extract_xml_attr( xml_str, "<Identity", "Publisher", m->publisher, ARRAY_SIZE(m->publisher) );
    extract_xml_attr( xml_str, "<Identity", "ProcessorArchitecture", m->arch, ARRAY_SIZE(m->arch) );
    extract_xml_attr( xml_str, "<Identity", "ResourceId", m->resource_id, ARRAY_SIZE(m->resource_id) );
    if (extract_xml_attr( xml_str, "<Identity", "Version", ver_w, ARRAY_SIZE(ver_w) ))
        m->version = parse_version_str( ver_w );

    free( xml_str );
    *manifest_out = &m->lpVtbl_reader;
    return S_OK;
}

static const void *appx_package_reader_vtbl[] =
{
    pkg_reader_QueryInterface,
    pkg_reader_AddRef,
    pkg_reader_Release,
    pkg_reader_GetBlockMap,
    pkg_reader_GetFootprintFile,
    pkg_reader_GetPayloadFile,
    pkg_reader_GetPayloadFiles,
    pkg_reader_GetManifest,
};

static HRESULT WINAPI pkg_digest_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct appx_package_reader *impl = (struct appx_package_reader *)((BYTE *)iface - offsetof(struct appx_package_reader, lpVtbl_digest));
    return pkg_reader_QueryInterface( impl, iid, out );
}

static ULONG WINAPI pkg_digest_AddRef( void *iface )
{
    struct appx_package_reader *impl = (struct appx_package_reader *)((BYTE *)iface - offsetof(struct appx_package_reader, lpVtbl_digest));
    return pkg_reader_AddRef( impl );
}

static ULONG WINAPI pkg_digest_Release( void *iface )
{
    struct appx_package_reader *impl = (struct appx_package_reader *)((BYTE *)iface - offsetof(struct appx_package_reader, lpVtbl_digest));
    return pkg_reader_Release( impl );
}

static HRESULT WINAPI pkg_digest_GetDigest( void *iface, LPWSTR *digest )
{
    if (!digest) return E_POINTER;
    *digest = co_strdupW( L"0000000000000000000000000000000000000000000000000000000000000000" );
    return *digest ? S_OK : E_OUTOFMEMORY;
}

static const void *appx_digest_vtbl[] =
{
    pkg_digest_QueryInterface,
    pkg_digest_AddRef,
    pkg_digest_Release,
    pkg_digest_GetDigest,
};

/* --- IAppxFactory --- */

static HRESULT WINAPI appx_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAppxFactory ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI appx_factory_AddRef( void *iface ) { return 2; }
static ULONG WINAPI appx_factory_Release( void *iface ) { return 1; }
static HRESULT WINAPI appx_factory_CreatePackageWriter( void *iface, IStream *s, void *settings, void **w )
{
    FIXME( "stub\n" );
    if (w) *w = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI appx_factory_CreatePackageReader( void *iface, IStream *stream, void **reader_out )
{
    struct zip_archive *z = NULL;
    struct appx_package_reader *r;
    HRESULT hr;

    TRACE( "stream %p\n", stream );
    if (!reader_out) return E_POINTER;
    *reader_out = NULL;
    hr = zip_open_stream( stream, &z );
    if (FAILED(hr)) { TRACE( "zip_open_stream failed %08lx\n", hr ); return hr; }
    TRACE( "zip entries=%u has_manifest=%d\n", z->count, !!zip_find( z, L"AppxManifest.xml" ) );
    if (!zip_find( z, L"AppxManifest.xml" ))
    {
        zip_free( z );
        return APPX_E_MISSING_REQUIRED_FILE;
    }
    r = calloc( 1, sizeof(*r) );
    if (!r) { zip_free( z ); return E_OUTOFMEMORY; }
    r->lpVtbl = appx_package_reader_vtbl;
    r->lpVtbl_digest = appx_digest_vtbl;
    r->ref = 1;
    r->zip = z;
    *reader_out = r;
    return S_OK;
}
static HRESULT WINAPI appx_factory_CreateManifestReader( void *iface, IStream *s, void **m )
{
    FIXME( "stub\n" );
    if (m) *m = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI appx_factory_CreateBlockMapReader( void *iface, IStream *s, void **bm )
{
    FIXME( "stub\n" );
    if (bm) *bm = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI appx_factory_CreateValidatedBlockMapReader( void *iface, IStream *s, LPCWSTR sig, void **bm )
{
    FIXME( "stub\n" );
    if (bm) *bm = NULL;
    return E_NOTIMPL;
}

static const void *appx_factory_vtbl[] =
{
    appx_factory_QueryInterface,
    appx_factory_AddRef,
    appx_factory_Release,
    appx_factory_CreatePackageWriter,
    appx_factory_CreatePackageReader,
    appx_factory_CreateManifestReader,
    appx_factory_CreateBlockMapReader,
    appx_factory_CreateValidatedBlockMapReader,
};
static const void *appx_factory_obj = appx_factory_vtbl;

/* --- IAppxBundleFactory --- */

static HRESULT WINAPI bundle_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAppxBundleFactory ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI bundle_factory_AddRef( void *iface ) { return 2; }
static ULONG WINAPI bundle_factory_Release( void *iface ) { return 1; }
static HRESULT WINAPI bundle_factory_CreateBundleWriter( void *iface, IStream *s, UINT64 ver, void **w )
{
    FIXME( "stub\n" );
    if (w) *w = NULL;
    return E_NOTIMPL;
}
/* --- IAppxBundleReader / IAppxBundleManifestReader --- */

struct bundle_pkg_info
{
    const void *lpVtbl;
    const void *lpVtbl_pkgid;
    LONG ref;
    UINT32 pkg_type; /* 0 = APPLICATION, 1 = RESOURCE */
    WCHAR name[256];
    WCHAR publisher[512];
    WCHAR arch[64];
    WCHAR resource_id[128];
    WCHAR file_name[512];
    UINT64 version;
    UINT64 offset;
    UINT64 size;
};

struct bundle_pkg_enum
{
    const void *lpVtbl;
    LONG ref;
    struct bundle_pkg_info **items;
    UINT32 count;
    UINT32 index;
};

struct bundle_manifest
{
    const void *lpVtbl;
    const void *lpVtbl_pkgid;
    LONG ref;
    BYTE *xml_bytes;
    SIZE_T xml_len;
    WCHAR name[256];
    WCHAR publisher[512];
    WCHAR arch[64];
    WCHAR resource_id[128];
    UINT64 version;
    struct bundle_pkg_info **pkgs;
    UINT32 pkg_count;
};

struct bundle_reader
{
    const void *lpVtbl;
    const void *lpVtbl_digest;
    LONG ref;
    struct zip_archive *zip;
    struct bundle_manifest *manifest;
};

static inline struct bundle_pkg_info *bpi_from_pkgid( void *iface )
{
    return (struct bundle_pkg_info *)((BYTE *)iface - offsetof(struct bundle_pkg_info, lpVtbl_pkgid));
}

static HRESULT WINAPI bpi_pkgid_QI( void *iface, REFIID iid, void **out )
{
    struct bundle_pkg_info *impl = bpi_from_pkgid( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAppxManifestPackageId ) ||
        IsEqualGUID( iid, &IID_IAppxManifestPackageId2 ))
    {
        *out = iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI bpi_pkgid_AddRef( void *iface )
{
    return InterlockedIncrement( &bpi_from_pkgid( iface )->ref );
}
static ULONG WINAPI bpi_pkgid_Release( void *iface )
{
    struct bundle_pkg_info *impl = bpi_from_pkgid( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}
static HRESULT WINAPI bpi_pkgid_GetName( void *iface, LPWSTR *name )
{
    if (!name) return E_POINTER;
    *name = co_strdupW( bpi_from_pkgid( iface )->name );
    return *name ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI bpi_pkgid_GetArchitecture( void *iface, UINT32 *arch )
{
    const WCHAR *a = bpi_from_pkgid( iface )->arch;
    if (!arch) return E_POINTER;
    if (!wcsicmp( a, L"x86" )) *arch = 0;
    else if (!wcsicmp( a, L"arm" )) *arch = 5;
    else if (!wcsicmp( a, L"x64" )) *arch = 9;
    else if (!wcsicmp( a, L"arm64" )) *arch = 12;
    else *arch = 11;
    return S_OK;
}
static HRESULT WINAPI bpi_pkgid_GetPublisher( void *iface, LPWSTR *pub )
{
    if (!pub) return E_POINTER;
    *pub = co_strdupW( bpi_from_pkgid( iface )->publisher );
    return *pub ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI bpi_pkgid_GetVersion( void *iface, UINT64 *ver )
{
    if (!ver) return E_POINTER;
    *ver = bpi_from_pkgid( iface )->version;
    return S_OK;
}
static HRESULT WINAPI bpi_pkgid_GetResourceId( void *iface, LPWSTR *res )
{
    if (!res) return E_POINTER;
    *res = co_strdupW( bpi_from_pkgid( iface )->resource_id );
    return *res ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI bpi_pkgid_ComparePublisher( void *iface, LPCWSTR other, BOOL *same )
{
    if (!same) return E_POINTER;
    *same = other && !wcscmp( bpi_from_pkgid( iface )->publisher, other );
    return S_OK;
}
static HRESULT WINAPI bpi_pkgid_GetPackageFullName( void *iface, LPWSTR *full )
{
    struct bundle_pkg_info *impl = bpi_from_pkgid( iface );
    WCHAR buf[512], pub_id[64];
    if (!full) return E_POINTER;
    if (!appx_derive_publisher_id( impl->publisher, pub_id, ARRAY_SIZE(pub_id) ))
        return HRESULT_FROM_WIN32( ERROR_INVALID_DATA );
    swprintf( buf, ARRAY_SIZE(buf), L"%s_%u.%u.%u.%u_%s_%s_%s",
              impl->name,
              (UINT)(impl->version >> 48), (UINT)((impl->version >> 32) & 0xffff),
              (UINT)((impl->version >> 16) & 0xffff), (UINT)(impl->version & 0xffff),
              impl->arch[0] ? impl->arch : L"neutral",
              impl->resource_id, pub_id );
    *full = co_strdupW( buf );
    return *full ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI bpi_pkgid_GetPackageFamilyName( void *iface, LPWSTR *fam )
{
    struct bundle_pkg_info *impl = bpi_from_pkgid( iface );
    WCHAR buf[384], pub_id[64];
    if (!fam) return E_POINTER;
    if (!appx_derive_publisher_id( impl->publisher, pub_id, ARRAY_SIZE(pub_id) ))
        return HRESULT_FROM_WIN32( ERROR_INVALID_DATA );
    swprintf( buf, ARRAY_SIZE(buf), L"%s_%s", impl->name, pub_id );
    *fam = co_strdupW( buf );
    return *fam ? S_OK : E_OUTOFMEMORY;
}
static const void *bpi_pkgid_vtbl[] =
{
    bpi_pkgid_QI,
    bpi_pkgid_AddRef,
    bpi_pkgid_Release,
    bpi_pkgid_GetName,
    bpi_pkgid_GetArchitecture,
    bpi_pkgid_GetPublisher,
    bpi_pkgid_GetVersion,
    bpi_pkgid_GetResourceId,
    bpi_pkgid_ComparePublisher,
    bpi_pkgid_GetPackageFullName,
    bpi_pkgid_GetPackageFamilyName,
    bpi_pkgid_GetArchitecture, /* IAppxManifestPackageId2::GetArchitecture2 */
};

static HRESULT WINAPI bpi_QI( void *iface, REFIID iid, void **out )
{
    struct bundle_pkg_info *impl = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAppxBundleManifestPackageInfo ))
    {
        *out = iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI bpi_AddRef( void *iface )
{
    return InterlockedIncrement( &((struct bundle_pkg_info *)iface)->ref );
}
static ULONG WINAPI bpi_Release( void *iface )
{
    struct bundle_pkg_info *impl = iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}
static HRESULT WINAPI bpi_GetPackageType( void *iface, UINT32 *pkg_type )
{
    if (!pkg_type) return E_POINTER;
    *pkg_type = ((struct bundle_pkg_info *)iface)->pkg_type;
    return S_OK;
}
static HRESULT WINAPI bpi_GetPackageId( void *iface, void **pkgid )
{
    struct bundle_pkg_info *impl = iface;
    if (!pkgid) return E_POINTER;
    *pkgid = &impl->lpVtbl_pkgid;
    InterlockedIncrement( &impl->ref );
    return S_OK;
}
static HRESULT WINAPI bpi_GetFileName( void *iface, LPWSTR *file_name )
{
    if (!file_name) return E_POINTER;
    *file_name = co_strdupW( ((struct bundle_pkg_info *)iface)->file_name );
    return *file_name ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI bpi_GetOffset( void *iface, UINT64 *offset )
{
    if (!offset) return E_POINTER;
    *offset = ((struct bundle_pkg_info *)iface)->offset;
    return S_OK;
}
static HRESULT WINAPI bpi_GetSize( void *iface, UINT64 *size )
{
    if (!size) return E_POINTER;
    *size = ((struct bundle_pkg_info *)iface)->size;
    return S_OK;
}
static HRESULT WINAPI bpi_GetResources( void *iface, void **res )
{
    FIXME( "stub\n" );
    if (res) *res = NULL;
    return E_NOTIMPL;
}
static const void *bundle_pkg_info_vtbl[] =
{
    bpi_QI,
    bpi_AddRef,
    bpi_Release,
    bpi_GetPackageType,
    bpi_GetPackageId,
    bpi_GetFileName,
    bpi_GetOffset,
    bpi_GetSize,
    bpi_GetResources,
};

static HRESULT WINAPI bpe_QI( void *iface, REFIID iid, void **out )
{
    struct bundle_pkg_enum *impl = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAppxBundleManifestPackageInfoEnumerator ))
    {
        *out = iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI bpe_AddRef( void *iface )
{
    return InterlockedIncrement( &((struct bundle_pkg_enum *)iface)->ref );
}
static ULONG WINAPI bpe_Release( void *iface )
{
    struct bundle_pkg_enum *impl = iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        UINT32 i;
        for (i = 0; i < impl->count; i++) bpi_Release( impl->items[i] );
        free( impl->items );
        free( impl );
    }
    return ref;
}
static HRESULT WINAPI bpe_GetCurrent( void *iface, void **info )
{
    struct bundle_pkg_enum *impl = iface;
    if (!info) return E_POINTER;
    if (impl->index >= impl->count) { *info = NULL; return E_BOUNDS; }
    *info = impl->items[impl->index];
    bpi_AddRef( *info );
    return S_OK;
}
static HRESULT WINAPI bpe_GetHasCurrent( void *iface, BOOL *has )
{
    struct bundle_pkg_enum *impl = iface;
    if (!has) return E_POINTER;
    *has = impl->index < impl->count;
    return S_OK;
}
static HRESULT WINAPI bpe_MoveNext( void *iface, BOOL *has )
{
    struct bundle_pkg_enum *impl = iface;
    if (impl->index < impl->count) impl->index++;
    if (has) *has = impl->index < impl->count;
    return S_OK;
}
static const void *bundle_pkg_enum_vtbl[] =
{
    bpe_QI,
    bpe_AddRef,
    bpe_Release,
    bpe_GetCurrent,
    bpe_GetHasCurrent,
    bpe_MoveNext,
};

static inline struct bundle_manifest *bm_from_pkgid( void *iface )
{
    return (struct bundle_manifest *)((BYTE *)iface - offsetof(struct bundle_manifest, lpVtbl_pkgid));
}
static HRESULT WINAPI bm_pkgid_QI( void *iface, REFIID iid, void **out )
{
    struct bundle_manifest *impl = bm_from_pkgid( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAppxManifestPackageId ) ||
        IsEqualGUID( iid, &IID_IAppxManifestPackageId2 ))
    {
        *out = iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI bm_pkgid_AddRef( void *iface )
{
    return InterlockedIncrement( &bm_from_pkgid( iface )->ref );
}
static ULONG WINAPI bm_pkgid_Release( void *iface )
{
    struct bundle_manifest *impl = bm_from_pkgid( iface );
    return ((ULONG (WINAPI *)(void *))((void **)impl->lpVtbl)[2])( impl );
}
static HRESULT WINAPI bm_pkgid_GetName( void *iface, LPWSTR *name )
{
    if (!name) return E_POINTER;
    *name = co_strdupW( bm_from_pkgid( iface )->name );
    return *name ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI bm_pkgid_GetArchitecture( void *iface, UINT32 *arch )
{
    if (!arch) return E_POINTER;
    *arch = 11; /* neutral */
    return S_OK;
}
static HRESULT WINAPI bm_pkgid_GetPublisher( void *iface, LPWSTR *pub )
{
    if (!pub) return E_POINTER;
    *pub = co_strdupW( bm_from_pkgid( iface )->publisher );
    return *pub ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI bm_pkgid_GetVersion( void *iface, UINT64 *ver )
{
    if (!ver) return E_POINTER;
    *ver = bm_from_pkgid( iface )->version;
    return S_OK;
}
static HRESULT WINAPI bm_pkgid_GetResourceId( void *iface, LPWSTR *res )
{
    if (!res) return E_POINTER;
    *res = co_strdupW( L"" );
    return *res ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI bm_pkgid_ComparePublisher( void *iface, LPCWSTR other, BOOL *same )
{
    if (!same) return E_POINTER;
    *same = other && !wcscmp( bm_from_pkgid( iface )->publisher, other );
    return S_OK;
}
static HRESULT WINAPI bm_pkgid_GetPackageFullName( void *iface, LPWSTR *full )
{
    struct bundle_manifest *impl = bm_from_pkgid( iface );
    WCHAR buf[512], pub_id[64];
    if (!full) return E_POINTER;
    if (!appx_derive_publisher_id( impl->publisher, pub_id, ARRAY_SIZE(pub_id) ))
        return HRESULT_FROM_WIN32( ERROR_INVALID_DATA );
    swprintf( buf, ARRAY_SIZE(buf), L"%s_%u.%u.%u.%u_neutral_~_%s",
              impl->name,
              (UINT)(impl->version >> 48), (UINT)((impl->version >> 32) & 0xffff),
              (UINT)((impl->version >> 16) & 0xffff), (UINT)(impl->version & 0xffff),
              pub_id );
    *full = co_strdupW( buf );
    return *full ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI bm_pkgid_GetPackageFamilyName( void *iface, LPWSTR *fam )
{
    struct bundle_manifest *impl = bm_from_pkgid( iface );
    WCHAR buf[384], pub_id[64];
    if (!fam) return E_POINTER;
    if (!appx_derive_publisher_id( impl->publisher, pub_id, ARRAY_SIZE(pub_id) ))
        return HRESULT_FROM_WIN32( ERROR_INVALID_DATA );
    swprintf( buf, ARRAY_SIZE(buf), L"%s_%s", impl->name, pub_id );
    *fam = co_strdupW( buf );
    return *fam ? S_OK : E_OUTOFMEMORY;
}
static const void *bm_pkgid_vtbl[] =
{
    bm_pkgid_QI,
    bm_pkgid_AddRef,
    bm_pkgid_Release,
    bm_pkgid_GetName,
    bm_pkgid_GetArchitecture,
    bm_pkgid_GetPublisher,
    bm_pkgid_GetVersion,
    bm_pkgid_GetResourceId,
    bm_pkgid_ComparePublisher,
    bm_pkgid_GetPackageFullName,
    bm_pkgid_GetPackageFamilyName,
    bm_pkgid_GetArchitecture, /* IAppxManifestPackageId2::GetArchitecture2 */
};

static HRESULT WINAPI bm_QI( void *iface, REFIID iid, void **out )
{
    struct bundle_manifest *impl = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAppxBundleManifestReader ))
    {
        *out = iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI bm_AddRef( void *iface )
{
    return InterlockedIncrement( &((struct bundle_manifest *)iface)->ref );
}
static ULONG WINAPI bm_Release( void *iface )
{
    struct bundle_manifest *impl = iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        UINT32 i;
        for (i = 0; i < impl->pkg_count; i++) bpi_Release( impl->pkgs[i] );
        free( impl->pkgs );
        free( impl->xml_bytes );
        free( impl );
    }
    return ref;
}
static HRESULT WINAPI bm_GetPackageId( void *iface, void **pkgid )
{
    struct bundle_manifest *impl = iface;
    if (!pkgid) return E_POINTER;
    *pkgid = &impl->lpVtbl_pkgid;
    InterlockedIncrement( &impl->ref );
    return S_OK;
}
static HRESULT WINAPI bm_GetPackageInfoItems( void *iface, void **items_out )
{
    struct bundle_manifest *impl = iface;
    struct bundle_pkg_enum *en;
    UINT32 i;
    if (!items_out) return E_POINTER;
    en = calloc( 1, sizeof(*en) );
    if (!en) return E_OUTOFMEMORY;
    en->lpVtbl = bundle_pkg_enum_vtbl;
    en->ref = 1;
    en->count = impl->pkg_count;
    if (en->count)
    {
        en->items = malloc( en->count * sizeof(*en->items) );
        if (!en->items) { free( en ); return E_OUTOFMEMORY; }
        for (i = 0; i < en->count; i++)
        {
            en->items[i] = impl->pkgs[i];
            bpi_AddRef( en->items[i] );
        }
    }
    *items_out = en;
    return S_OK;
}
static HRESULT WINAPI bm_GetStream( void *iface, IStream **stream )
{
    struct bundle_manifest *impl = iface;
    HGLOBAL hmem;
    void *ptr;
    if (!stream) return E_POINTER;
    hmem = GlobalAlloc( GMEM_MOVEABLE, impl->xml_len );
    if (!hmem) return E_OUTOFMEMORY;
    ptr = GlobalLock( hmem );
    memcpy( ptr, impl->xml_bytes, impl->xml_len );
    GlobalUnlock( hmem );
    return CreateStreamOnHGlobal( hmem, TRUE, stream );
}
static const void *bundle_manifest_vtbl[] =
{
    bm_QI,
    bm_AddRef,
    bm_Release,
    bm_GetPackageId,
    bm_GetPackageInfoItems,
    bm_GetStream,
};

static struct bundle_manifest *bundle_manifest_parse( const BYTE *bytes, SIZE_T len )
{
    struct bundle_manifest *m = calloc( 1, sizeof(*m) );
    char *xml;
    WCHAR ver_str[64] = {0};
    const char *cur;
    UINT32 cap = 0;

    if (!m) return NULL;
    m->lpVtbl = bundle_manifest_vtbl;
    m->lpVtbl_pkgid = bm_pkgid_vtbl;
    m->ref = 1;
    m->xml_bytes = malloc( len );
    if (!m->xml_bytes) { free( m ); return NULL; }
    memcpy( m->xml_bytes, bytes, len );
    m->xml_len = len;

    xml = malloc( len + 1 );
    if (!xml) { bm_Release( m ); return NULL; }
    memcpy( xml, bytes, len );
    xml[len] = 0;

    extract_xml_attr( xml, "<Identity", "Name", m->name, ARRAY_SIZE(m->name) );
    extract_xml_attr( xml, "<Identity", "Publisher", m->publisher, ARRAY_SIZE(m->publisher) );
    if (extract_xml_attr( xml, "<Identity", "Version", ver_str, ARRAY_SIZE(ver_str) ))
        m->version = parse_version_str( ver_str );

    cur = xml;
    while ((cur = strstr( cur, "Package " )) != NULL)
    {
        const char *tag_start = cur;
        WCHAR type_w[32] = {0}, pver[64] = {0}, off_w[32] = {0}, sz_w[32] = {0};
        struct bundle_pkg_info *pi;
        while (tag_start > xml && *tag_start != '<') tag_start--;
        if (*tag_start != '<' || (tag_start[1] == '/')) { cur += 8; continue; }
        if (!strstr( tag_start, "FileName=\"" ) || strstr( tag_start, "FileName=\"" ) > strchr( tag_start, '>' ))
        {
            cur += 8;
            continue;
        }
        pi = calloc( 1, sizeof(*pi) );
        if (!pi) break;
        pi->lpVtbl = bundle_pkg_info_vtbl;
        pi->lpVtbl_pkgid = bpi_pkgid_vtbl;
        pi->ref = 1;
        lstrcpynW( pi->name, m->name, ARRAY_SIZE(pi->name) );
        lstrcpynW( pi->publisher, m->publisher, ARRAY_SIZE(pi->publisher) );
        extract_xml_attr( tag_start, "<", "Type", type_w, ARRAY_SIZE(type_w) );
        pi->pkg_type = !wcsicmp( type_w, L"resource" ) ? 1 : 0;
        if (extract_xml_attr( tag_start, "<", "Version", pver, ARRAY_SIZE(pver) ))
            pi->version = parse_version_str( pver );
        extract_xml_attr( tag_start, "<", "Architecture", pi->arch, ARRAY_SIZE(pi->arch) );
        extract_xml_attr( tag_start, "<", "ResourceId", pi->resource_id, ARRAY_SIZE(pi->resource_id) );
        extract_xml_attr( tag_start, "<", "FileName", pi->file_name, ARRAY_SIZE(pi->file_name) );
        if (extract_xml_attr( tag_start, "<", "Offset", off_w, ARRAY_SIZE(off_w) ))
            pi->offset = _wcstoui64( off_w, NULL, 10 );
        if (extract_xml_attr( tag_start, "<", "Size", sz_w, ARRAY_SIZE(sz_w) ))
            pi->size = _wcstoui64( sz_w, NULL, 10 );

        if (m->pkg_count == cap)
        {
            UINT32 ncap = cap ? cap * 2 : 16;
            struct bundle_pkg_info **np = realloc( m->pkgs, ncap * sizeof(*np) );
            if (!np) { bpi_Release( pi ); break; }
            m->pkgs = np;
            cap = ncap;
        }
        m->pkgs[m->pkg_count++] = pi;
        cur += 8;
    }

    free( xml );
    return m;
}

static HRESULT WINAPI bundle_reader_QI( void *iface, REFIID iid, void **out )
{
    struct bundle_reader *impl = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAppxBundleReader ))
    {
        *out = &impl->lpVtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAppxDigestProvider ))
    {
        *out = &impl->lpVtbl_digest;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI bundle_reader_AddRef( void *iface )
{
    return InterlockedIncrement( &((struct bundle_reader *)iface)->ref );
}
static ULONG WINAPI bundle_reader_Release( void *iface )
{
    struct bundle_reader *impl = iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        if (impl->manifest) bm_Release( impl->manifest );
        if (impl->zip) zip_free( impl->zip );
        free( impl );
    }
    return ref;
}
static HRESULT WINAPI bundle_reader_GetFootprintFile( void *iface, UINT32 file_type, void **file_out )
{
    struct bundle_reader *impl = iface;
    const WCHAR *name = NULL;
    const struct zip_entry *e;
    if (!file_out) return E_POINTER;
    *file_out = NULL;
    if (file_type == 0) name = L"AppxMetadata/AppxBundleManifest.xml";
    else if (file_type == 1) name = L"AppxBlockMap.xml";
    else if (file_type == 2) name = L"AppxSignature.p7x";
    if (!name) return E_INVALIDARG;
    e = zip_find( impl->zip, name );
    if (!e) return APPX_E_MISSING_REQUIRED_FILE;
    return appx_file_create_from_entry( impl->zip, e, file_out );
}
static HRESULT WINAPI bundle_reader_GetBlockMap( void *iface, void **bm )
{
    FIXME( "stub\n" );
    if (bm) *bm = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI bundle_reader_GetManifest( void *iface, void **manifest_out )
{
    struct bundle_reader *impl = iface;
    if (!manifest_out) return E_POINTER;
    *manifest_out = impl->manifest;
    bm_AddRef( impl->manifest );
    return S_OK;
}
static HRESULT WINAPI bundle_reader_GetPayloadPackages( void *iface, void **enum_out )
{
    FIXME( "stub\n" );
    if (enum_out) *enum_out = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI bundle_reader_GetPayloadPackage( void *iface, LPCWSTR file_name, void **pkg_out )
{
    struct bundle_reader *impl = iface;
    const struct zip_entry *e;
    if (!pkg_out) return E_POINTER;
    *pkg_out = NULL;
    if (!file_name) return E_INVALIDARG;
    e = zip_find( impl->zip, file_name );
    if (!e) return HRESULT_FROM_WIN32( ERROR_FILE_NOT_FOUND );
    return appx_file_create_from_entry( impl->zip, e, pkg_out );
}
static const void *appx_bundle_reader_vtbl[] =
{
    bundle_reader_QI,
    bundle_reader_AddRef,
    bundle_reader_Release,
    bundle_reader_GetFootprintFile,
    bundle_reader_GetBlockMap,
    bundle_reader_GetManifest,
    bundle_reader_GetPayloadPackages,
    bundle_reader_GetPayloadPackage,
};

static HRESULT WINAPI bundle_digest_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct bundle_reader *impl = (struct bundle_reader *)((BYTE *)iface - offsetof(struct bundle_reader, lpVtbl_digest));
    return bundle_reader_QI( impl, iid, out );
}

static ULONG WINAPI bundle_digest_AddRef( void *iface )
{
    struct bundle_reader *impl = (struct bundle_reader *)((BYTE *)iface - offsetof(struct bundle_reader, lpVtbl_digest));
    return bundle_reader_AddRef( impl );
}

static ULONG WINAPI bundle_digest_Release( void *iface )
{
    struct bundle_reader *impl = (struct bundle_reader *)((BYTE *)iface - offsetof(struct bundle_reader, lpVtbl_digest));
    return bundle_reader_Release( impl );
}

static const void *bundle_digest_vtbl[] =
{
    bundle_digest_QueryInterface,
    bundle_digest_AddRef,
    bundle_digest_Release,
    pkg_digest_GetDigest,
};

static HRESULT WINAPI bundle_factory_CreateBundleReader( void *iface, IStream *stream, void **reader_out )
{
    struct zip_archive *z = NULL;
    const struct zip_entry *entry;
    BYTE *mbytes = NULL;
    SIZE_T mlen = 0;
    struct bundle_manifest *m;
    struct bundle_reader *r;
    HRESULT hr;

    TRACE( "stream %p\n", stream );
    if (!reader_out) return E_POINTER;
    *reader_out = NULL;
    hr = zip_open_stream( stream, &z );
    if (FAILED(hr)) return hr;
    entry = zip_find( z, L"AppxMetadata/AppxBundleManifest.xml" );
    if (!entry)
    {
        zip_free( z );
        return APPX_E_MISSING_REQUIRED_FILE;
    }
    hr = zip_extract( z, entry, &mbytes, &mlen );
    if (FAILED(hr)) { zip_free( z ); return hr; }
    m = bundle_manifest_parse( mbytes, mlen );
    free( mbytes );
    if (!m) { zip_free( z ); return E_OUTOFMEMORY; }
    r = calloc( 1, sizeof(*r) );
    if (!r) { bm_Release( m ); zip_free( z ); return E_OUTOFMEMORY; }
    r->lpVtbl = appx_bundle_reader_vtbl;
    r->lpVtbl_digest = bundle_digest_vtbl;
    r->ref = 1;
    r->zip = z;
    r->manifest = m;
    *reader_out = r;
    return S_OK;
}
static HRESULT WINAPI bundle_factory_CreateBundleManifestReader( void *iface, IStream *stream, void **manifest_out )
{
    BYTE *buf = NULL;
    SIZE_T len = 0, cap = 0;
    BYTE tmp[4096];
    ULONG rd = 0;
    STATSTG st;
    LARGE_INTEGER zero = {{0}};
    struct bundle_manifest *m;

    if (!manifest_out) return E_POINTER;
    *manifest_out = NULL;
    if (!stream) return E_INVALIDARG;
    IStream_Seek( stream, zero, STREAM_SEEK_SET, NULL );
    if (SUCCEEDED(IStream_Stat( stream, &st, STATFLAG_NONAME )) && st.cbSize.QuadPart > 0)
    {
        cap = (SIZE_T)st.cbSize.QuadPart;
        buf = malloc( cap );
    }
    while (SUCCEEDED(IStream_Read( stream, tmp, sizeof(tmp), &rd )) && rd > 0)
    {
        if (len + rd > cap)
        {
            SIZE_T ncap = max( cap * 2, len + rd );
            BYTE *nb = realloc( buf, ncap );
            if (!nb) { free( buf ); return E_OUTOFMEMORY; }
            buf = nb;
            cap = ncap;
        }
        memcpy( buf + len, tmp, rd );
        len += rd;
    }
    if (!buf || !len) { free( buf ); return E_FAIL; }
    m = bundle_manifest_parse( buf, len );
    free( buf );
    if (!m) return E_OUTOFMEMORY;
    *manifest_out = m;
    return S_OK;
}

static const void *appx_bundle_factory_vtbl[] =
{
    bundle_factory_QueryInterface,
    bundle_factory_AddRef,
    bundle_factory_Release,
    bundle_factory_CreateBundleWriter,
    bundle_factory_CreateBundleReader,
    bundle_factory_CreateBundleManifestReader,
};
static const void *appx_bundle_factory_obj = appx_bundle_factory_vtbl;

HRESULT appx_factory_create( REFIID riid, void **out )
{
    return appx_factory_QueryInterface( &appx_factory_obj, riid, out );
}

HRESULT appx_bundle_factory_create( REFIID riid, void **out )
{
    return bundle_factory_QueryInterface( &appx_bundle_factory_obj, riid, out );
}

static void mkdir_recursive( const WCHAR *dir )
{
    WCHAR tmp[1024], *p;
    lstrcpynW( tmp, dir, ARRAY_SIZE(tmp) );
    for (p = tmp; *p; p++)
    {
        if (*p == L'\\' || *p == L'/')
        {
            WCHAR c = *p;
            *p = 0;
            if (p > tmp && p[-1] != L':') CreateDirectoryW( tmp, NULL );
            *p = c;
        }
    }
    CreateDirectoryW( tmp, NULL );
}

static int hex_val( WCHAR c )
{
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'a' && c <= L'f') return c - L'a' + 10;
    if (c >= L'A' && c <= L'F') return c - L'A' + 10;
    return -1;
}

static void opc_decode_relpath( const WCHAR *in, WCHAR *out, SIZE_T out_cap )
{
    char utf8[1024 * 3];
    SIZE_T u = 0, i;

    for (i = 0; in[i] && u + 4 < sizeof(utf8); )
    {
        if (in[i] == L'%' && in[i + 1] && in[i + 2])
        {
            int h1 = hex_val( in[i + 1] ), h2 = hex_val( in[i + 2] );
            if (h1 >= 0 && h2 >= 0)
            {
                utf8[u++] = (char)((h1 << 4) | h2);
                i += 3;
                continue;
            }
        }
        if (in[i] < 0x80)
        {
            utf8[u++] = (char)(in[i] == L'/' ? '\\' : in[i]);
            i++;
        }
        else
        {
            int n = WideCharToMultiByte( CP_UTF8, 0, &in[i], 1, utf8 + u, (int)(sizeof(utf8) - u - 1), NULL, NULL );
            if (n > 0) u += (SIZE_T)n;
            i++;
        }
    }
    utf8[u] = 0;
    MultiByteToWideChar( CP_UTF8, 0, utf8, -1, out, (int)out_cap );
}

extern BOOL appx_derive_publisher_id( const WCHAR *publisher, WCHAR *out, DWORD cch );

static int bundle_arch_score( const WCHAR *arch )
{
    if (!arch || !arch[0]) return 0;
#ifdef _WIN64
    if (!wcsicmp( arch, L"x64" )) return 100;
    if (!wcsicmp( arch, L"neutral" )) return 80;
    if (!wcsicmp( arch, L"x86" )) return 60;
#else
    if (!wcsicmp( arch, L"x86" )) return 100;
    if (!wcsicmp( arch, L"neutral" )) return 80;
#endif
    return 0;
}

static const struct zip_entry *select_bundle_entry( const struct zip_archive *z )
{
    const struct zip_entry *bm_entry = zip_find( z, L"AppxMetadata/AppxBundleManifest.xml" );
    const struct zip_entry *best_pkg = NULL;
    int best_score = -1;
    UINT64 best_ver = 0;
    UINT32 best_size = 0, i;

    if (bm_entry)
    {
        BYTE *bmbuf = NULL;
        SIZE_T bmlen = 0;
        if (SUCCEEDED( zip_extract( z, bm_entry, &bmbuf, &bmlen ) ) && bmbuf && bmlen > 0)
        {
            char *bm = malloc( bmlen + 1 );
            if (bm)
            {
                const char *cur = bm;
                memcpy( bm, bmbuf, bmlen );
                bm[bmlen] = 0;
                while ((cur = strstr( cur, "<Package" )) != NULL)
                {
                    const char *gt = strchr( cur, '>' );
                    WCHAR type_w[64] = {0}, arch_w[32] = {0}, ver_w[64] = {0}, file_w[MAX_PATH] = {0}, res_w[64] = {0};
                    const struct zip_entry *e;
                    int sc;
                    UINT64 ver_val;

                    if (!gt) break;
                    /* ensure <Package ...> doesn't match <Packages> */
                    if (cur[8] != ' ' && cur[8] != '\t' && cur[8] != '\r' && cur[8] != '\n')
                    {
                        cur += 8;
                        continue;
                    }
                    extract_xml_attr( cur, "<Package", "Type", type_w, ARRAY_SIZE(type_w) );
                    extract_xml_attr( cur, "<Package", "Architecture", arch_w, ARRAY_SIZE(arch_w) );
                    extract_xml_attr( cur, "<Package", "Version", ver_w, ARRAY_SIZE(ver_w) );
                    extract_xml_attr( cur, "<Package", "FileName", file_w, ARRAY_SIZE(file_w) );
                    extract_xml_attr( cur, "<Package", "ResourceId", res_w, ARRAY_SIZE(res_w) );
                    cur = gt + 1;

                    if (type_w[0] && wcsicmp( type_w, L"application" )) continue;
                    if (res_w[0]) continue;
                    if (!file_w[0] || !(e = zip_find( z, file_w ))) continue;
                    sc = bundle_arch_score( arch_w );
                    if (!sc) continue;
                    ver_val = parse_version_str( ver_w );
                    if (!best_pkg || sc > best_score ||
                        (sc == best_score && (ver_val > best_ver ||
                         (ver_val == best_ver && e->uncomp_size > best_size))))
                    {
                        best_pkg = e;
                        best_score = sc;
                        best_ver = ver_val;
                        best_size = e->uncomp_size;
                    }
                }
                free( bm );
            }
            free( bmbuf );
        }
        if (best_pkg) return best_pkg;
    }

    for (i = 0; i < z->count; i++)
    {
        const WCHAR *en = z->entries[i].name;
        SIZE_T elen;
        int sc = 0;
        if (!en) continue;
        elen = wcslen( en );
        if ((elen < 5 || wcsicmp( en + elen - 5, L".msix" )) &&
            (elen < 5 || wcsicmp( en + elen - 5, L".appx" )))
            continue;
        if (wcsstr( en, L"scale-" ) || wcsstr( en, L"language-" ) || wcsstr( en, L".resources" ))
            sc = 1;
        else if (wcsstr( en, L"_arm" ) || wcsstr( en, L"_ARM" ))
            continue;
        else if (wcsstr( en, L"_x64" ) || wcsstr( en, L"x64" ))
            sc = 100;
        else if (wcsstr( en, L"_neutral" ) || wcsstr( en, L"neutral" ))
            sc = 80;
        else if (wcsstr( en, L"_x86" ) || wcsstr( en, L"x86" ) || wcsstr( en, L"Win32" ))
            sc = 60;
        else
            sc = 50;
        if (sc > best_score || (sc == best_score && z->entries[i].uncomp_size > best_size))
        {
            best_score = sc;
            best_size = z->entries[i].uncomp_size;
            best_pkg = &z->entries[i];
        }
    }
    return best_pkg;
}

HRESULT appx_extract_msix_to_windowsapps( const WCHAR *msix_path, WCHAR *out_dir, SIZE_T out_cap )
{
    HANDLE hfile;
    LARGE_INTEGER fsz;
    BYTE *fbuf;
    DWORD rd = 0;
    IStream *stream = NULL;
    struct zip_archive *z = NULL;
    const struct zip_entry *me;
    BYTE *mbuf = NULL;
    SIZE_T mlen = 0;
    char *mstr;
    WCHAR name[256] = { 0 }, pub[512] = { 0 }, pub_id[32] = { 0 }, arch[64] = { 0 }, res_id[128] = { 0 }, ver[64] = { 0 };
    UINT32 i;
    HRESULT hr;

    if (!msix_path || !out_dir || !out_cap) return E_INVALIDARG;
    out_dir[0] = 0;

    hfile = CreateFileW( msix_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
    if (hfile == INVALID_HANDLE_VALUE) return HRESULT_FROM_WIN32( GetLastError() );
    if (!GetFileSizeEx( hfile, &fsz ) || fsz.QuadPart < 22 || fsz.QuadPart > 0x7fffffff)
    {
        CloseHandle( hfile );
        return E_FAIL;
    }
    fbuf = malloc( (SIZE_T)fsz.QuadPart );
    if (!fbuf) { CloseHandle( hfile ); return E_OUTOFMEMORY; }
    if (!ReadFile( hfile, fbuf, (DWORD)fsz.QuadPart, &rd, NULL ) || rd != (DWORD)fsz.QuadPart)
    {
        free( fbuf );
        CloseHandle( hfile );
        return E_FAIL;
    }
    CloseHandle( hfile );

    hr = make_mem_stream( fbuf, rd, &stream );
    free( fbuf );
    if (FAILED(hr)) return hr;

    hr = zip_open_stream( stream, &z );
    IStream_Release( stream );
    if (FAILED(hr)) return hr;

    me = zip_find( z, L"AppxManifest.xml" );
    if (!me)
    {
        /* Bundle (.msixbundle / .appxbundle): select the best nested application package (x64 > neutral > x86). */
        const struct zip_entry *best_pkg = select_bundle_entry( z );
        if (best_pkg)
        {
            BYTE *pbuf = NULL;
            SIZE_T plen = 0;
            IStream *pstream = NULL;
            struct zip_archive *pz = NULL;
            if (SUCCEEDED( zip_extract( z, best_pkg, &pbuf, &plen ) ) && pbuf && plen > 22)
            {
                hr = make_mem_stream( pbuf, (ULONG)plen, &pstream );
                free( pbuf );
                if (SUCCEEDED( hr ))
                {
                    hr = zip_open_stream( pstream, &pz );
                    IStream_Release( pstream );
                    if (SUCCEEDED( hr ) && pz)
                    {
                        zip_free( z );
                        z = pz;
                        me = zip_find( z, L"AppxManifest.xml" );
                    }
                }
            }
            else free( pbuf );
        }
    }
    if (!me) { zip_free( z ); return APPX_E_MISSING_REQUIRED_FILE; }
    hr = zip_extract( z, me, &mbuf, &mlen );
    if (FAILED(hr)) { zip_free( z ); return hr; }

    mstr = malloc( mlen + 1 );
    if (!mstr) { free( mbuf ); zip_free( z ); return E_OUTOFMEMORY; }
    memcpy( mstr, mbuf, mlen );
    mstr[mlen] = 0;
    free( mbuf );

    extract_xml_attr( mstr, "<Identity", "Name", name, ARRAY_SIZE(name) );
    extract_xml_attr( mstr, "<Identity", "Publisher", pub, ARRAY_SIZE(pub) );
    extract_xml_attr( mstr, "<Identity", "Version", ver, ARRAY_SIZE(ver) );
    extract_xml_attr( mstr, "<Identity", "ProcessorArchitecture", arch, ARRAY_SIZE(arch) );
    extract_xml_attr( mstr, "<Identity", "ResourceId", res_id, ARRAY_SIZE(res_id) );
    free( mstr );

    if (!name[0] || !ver[0]) { zip_free( z ); return E_FAIL; }
    if (!appx_derive_publisher_id( pub, pub_id, ARRAY_SIZE(pub_id) ))
    {
        zip_free( z );
        return HRESULT_FROM_WIN32( ERROR_INVALID_DATA );
    }
    swprintf( out_dir, out_cap, L"C:\\Program Files\\WindowsApps\\%s_%s_%s_%s_%s",
              name, ver, arch[0] ? arch : L"neutral", res_id, pub_id );
    mkdir_recursive( out_dir );

    for (i = 0; i < z->count; i++)
    {
        const struct zip_entry *e = &z->entries[i];
        WCHAR rel[512], dest[1024], *slash;
        BYTE *ebuf = NULL;
        SIZE_T elen = 0;
        HANDLE out_h;
        DWORD wr = 0;

        if (!e->name || !e->name[0]) continue;
        if (e->name[wcslen(e->name) - 1] == L'/') continue;
        opc_decode_relpath( e->name, rel, ARRAY_SIZE(rel) );
        swprintf( dest, ARRAY_SIZE(dest), L"%s\\%s", out_dir, rel );
        slash = wcsrchr( dest, L'\\' );
        if (slash)
        {
            *slash = 0;
            mkdir_recursive( dest );
            *slash = L'\\';
        }
        if (SUCCEEDED( zip_extract( z, e, &ebuf, &elen ) ))
        {
            out_h = CreateFileW( dest, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
            if (out_h != INVALID_HANDLE_VALUE)
            {
                if (elen) WriteFile( out_h, ebuf, (DWORD)elen, &wr, NULL );
                CloseHandle( out_h );
            }
            free( ebuf );
        }
    }

    TRACE( "extracted %u entries from %s to %s\n", z->count, debugstr_w(msix_path), debugstr_w(out_dir) );
    zip_free( z );
    return S_OK;
}
