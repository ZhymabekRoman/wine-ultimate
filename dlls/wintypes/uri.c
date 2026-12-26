/* WinRT Windows.Foundation.Uri implementation
 *
 * Copyright 2026 Zhymabek Roman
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
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define COBJMACROS
#include "windef.h"
#include "winbase.h"
#include "winstring.h"
#include "oleauto.h"
#include "wine/debug.h"

#include "private.h"
#include "weakreference.h"

WINE_DEFAULT_DEBUG_CHANNEL(wintypes);

#define heap_alloc(size) malloc( size )
#define heap_calloc(num,size) calloc( num, size )
#define heap_strdup(str) wcsdup( str )
#define heap_free free

static const CHAR hex_chars[] = "0123456789ABCDEF";

static HRESULT hstr_dup( const WCHAR *str, HSTRING *out )
{
    return WindowsCreateString( str, lstrlenW( str ), out );
}

static WCHAR *heap_strndup( const WCHAR *str, SIZE_T len )
{
    WCHAR *ret = heap_alloc( (len + 1) * sizeof(WCHAR) );

    if (ret)
    {
        memcpy( ret, str, len * sizeof(WCHAR) );
        ret[len] = 0;
    }
    return ret;
}

static BOOL is_scheme_char( WCHAR c )
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
           || c == '+' || c == '.' || c == '-';
}

static BOOL uri_has_scheme( const WCHAR *str )
{
    const WCHAR *p = str;

    if (!(( *p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z'))) return FALSE;
    for (p++; *p && is_scheme_char(*p); p++);
    return *p == ':';
}

struct uri_weakref
{
    IWeakReference IWeakReference_iface;
    struct windows_uri *obj;
    LONG ref;
};

struct windows_uri
{
    IUriRuntimeClass IUriRuntimeClass_iface;
    IUriRuntimeClassWithAbsoluteCanonicalUri IUriRuntimeClassWithAbsoluteCanonicalUri_iface;
    IStringable IStringable_iface;
    IWeakReferenceSource IWeakReferenceSource_iface;
    struct uri_weakref *weakref;
    IUnknown *ftm;
    LONG ref;

    WCHAR *raw;
    WCHAR *scheme, *user, *password, *host, *path, *query, *fragment, *extension;
    SIZE_T absolute_len;
    INT32 port;
};

static SRWLOCK uri_weakref_lock = SRWLOCK_INIT;

static inline struct windows_uri *impl_from_IUriRuntimeClass( IUriRuntimeClass *iface )
{
    return CONTAINING_RECORD( iface, struct windows_uri, IUriRuntimeClass_iface );
}

static void windows_uri_destroy( struct windows_uri *impl )
{
    AcquireSRWLockExclusive( &uri_weakref_lock );
    if (impl->weakref)
    {
        impl->weakref->obj = NULL;
        impl->weakref = NULL;
    }
    ReleaseSRWLockExclusive( &uri_weakref_lock );

    if (impl->ftm)
        IUnknown_Release( impl->ftm );

    heap_free( impl->raw );
    heap_free( impl->scheme );
    heap_free( impl->user );
    heap_free( impl->password );
    heap_free( impl->host );
    heap_free( impl->path );
    heap_free( impl->query );
    heap_free( impl->fragment );
    heap_free( impl->extension );
    heap_free( impl );
}

static void uri_parse( struct windows_uri *impl )
{
    const WCHAR *raw = impl->raw, *p = raw, *scheme_end = NULL;
    WCHAR *rest, *fragment = NULL, *query = NULL, *path;

    impl->port = 80;

    /* fragment, then query: both keep their leading delimiter (Windows semantics) */
    {
        const WCHAR *hash = NULL, *quest = NULL, *scan;

        for (scan = raw; *scan && !(hash && quest); scan++)
        {
            if (*scan == '#' && !hash) hash = scan;
            else if (*scan == '?' && !quest) quest = scan;
        }
        impl->absolute_len = hash ? (SIZE_T)(hash - raw) : (SIZE_T)(scan - raw);

        if (hash)
        {
            fragment = heap_strdup( hash );
            if (quest && quest < hash) query = heap_strndup( quest, hash - quest );
            rest = heap_strndup( raw, (quest < hash ? quest : hash) - raw );
        }
        else if (quest)
        {
            query = heap_strdup( quest );
            rest = heap_strndup( raw, quest - raw );
        }
        else rest = heap_strdup( raw );
        p = rest;
    }

    for (scheme_end = p; is_scheme_char(*scheme_end); scheme_end++);
    if (scheme_end == p || *scheme_end != ':') scheme_end = NULL;
    else
    {
        SIZE_T n = scheme_end - p;
        impl->scheme = heap_strndup( p, n );
        impl->port = !wcsncmp( impl->scheme, L"https", 5 ) ? 443 : 80;
    }

    p = scheme_end ? scheme_end + 1 : p;
    if (p[0] == '/' && p[1] == '/')
    {
        if (impl->scheme && !wcsicmp( impl->scheme, L"file" ) &&
            ((p[2] >= 'A' && p[2] <= 'Z') || (p[2] >= 'a' && p[2] <= 'z')) && p[3] == ':')
        {
            WCHAR *norm;
            SIZE_T plen = lstrlenW( p + 2 ), k;
            impl->host = heap_strdup( L"" );
            norm = heap_alloc( (plen + 2) * sizeof(WCHAR) );
            if (norm)
            {
                norm[0] = '/';
                for (k = 0; k < plen; k++) norm[k + 1] = (p[2 + k] == '\\') ? '/' : p[2 + k];
                norm[plen + 1] = 0;
                impl->path = norm;
            }
            path = NULL;
        }
        else
        {
        const WCHAR *auth = p + 2, *aend = auth, *at = NULL, *colon = NULL, *host;
        SIZE_T host_len;

        while (*aend && *aend != '/') aend++;
        for (p = auth; p < aend; p++)
        {
            if (*p == '@') { at = p; break; }
            if (*p == ':' && !colon) colon = p;
        }
        host = at ? at + 1 : auth;
        if (at)
        {
            const WCHAR *sep = auth;
            while (sep < at && *sep != ':') sep++;
            impl->user = heap_strndup( auth, sep - auth );
            impl->password = sep < at ? heap_strdup( sep + 1 ) : heap_strdup( L"" );
        }
        if (*host == '[')
        {
            const WCHAR *close = host;
            while (close < aend && *close != ']') close++;
            host++;
            host_len = (close < aend ? close : aend) - host;
            colon = NULL;
        }
        else
        {
            const WCHAR *hstop = colon ? colon : aend;
            host_len = hstop - host;
        }
        impl->host = heap_strndup( host, host_len );
        if (colon)
        {
            INT32 value = 0;
            const WCHAR *q = colon + 1;
            while (*q >= '0' && *q <= '9') value = value * 10 + (*q++ - '0');
            impl->port = value;
        }
        path = *aend ? (WCHAR *)aend : NULL;
        }
    }
    else
    {
        impl->host = heap_strdup( L"" );
        path = (WCHAR *)p;
    }

    if (!impl->path)
        impl->path = path && *path ? heap_strdup( path ) : heap_strdup( L"/" );

    /* extension: last dotted suffix of the path */
    {
        const WCHAR *dot = NULL, *q;
        for (q = impl->path; *q; q++)
            if (*q == '.') dot = q;
            else if (*q == '/') dot = NULL;
        impl->extension = dot ? heap_strdup( dot ) : heap_strdup( L"" );
    }

    impl->scheme = impl->scheme ? impl->scheme : heap_strdup( L"" );
    impl->user = impl->user ? impl->user : heap_strdup( L"" );
    impl->password = impl->password ? impl->password : heap_strdup( L"" );
    impl->host = impl->host ? impl->host : heap_strdup( L"" );
    impl->query = query ? query : heap_strdup( L"" );
    impl->fragment = fragment ? fragment : heap_strdup( L"" );
    heap_free( rest );
}

static const IUriRuntimeClassVtbl uri_vtbl;
static const IUriRuntimeClassWithAbsoluteCanonicalUriVtbl uri_acu_vtbl;
static const IStringableVtbl uri_stringable_vtbl;
static const IWeakReferenceSourceVtbl uri_weakref_source_vtbl;

static inline struct uri_weakref *impl_from_uri_IWeakReference( IWeakReference *iface )
{
    return CONTAINING_RECORD( iface, struct uri_weakref, IWeakReference_iface );
}

static HRESULT WINAPI uri_weakref_QueryInterface( IWeakReference *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IWeakReference ) ||
        IsEqualGUID( iid, &IID_IAgileObject ))
    {
        IWeakReference_AddRef( iface );
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI uri_weakref_AddRef( IWeakReference *iface )
{
    struct uri_weakref *impl = impl_from_uri_IWeakReference( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI uri_weakref_Release( IWeakReference *iface )
{
    struct uri_weakref *impl = impl_from_uri_IWeakReference( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        AcquireSRWLockExclusive( &uri_weakref_lock );
        if (impl->obj) impl->obj->weakref = NULL;
        ReleaseSRWLockExclusive( &uri_weakref_lock );
        heap_free( impl );
    }
    return ref;
}

static HRESULT WINAPI uri_weakref_Resolve( IWeakReference *iface, REFIID iid, IInspectable **out )
{
    struct uri_weakref *impl = impl_from_uri_IWeakReference( iface );
    struct windows_uri *obj = NULL;
    HRESULT hr = S_OK;

    if (!out) return E_POINTER;
    *out = NULL;

    AcquireSRWLockExclusive( &uri_weakref_lock );
    if (impl->obj)
    {
        LONG cur = impl->obj->ref;
        while (cur > 0)
        {
            LONG prev = InterlockedCompareExchange( &impl->obj->ref, cur + 1, cur );
            if (prev == cur)
            {
                obj = impl->obj;
                break;
            }
            cur = prev;
        }
    }
    ReleaseSRWLockExclusive( &uri_weakref_lock );

    if (obj)
    {
        hr = IUriRuntimeClass_QueryInterface( &obj->IUriRuntimeClass_iface, iid, (void **)out );
        IUriRuntimeClass_Release( &obj->IUriRuntimeClass_iface );
    }
    return hr;
}

static const IWeakReferenceVtbl uri_weakref_vtbl =
{
    uri_weakref_QueryInterface,
    uri_weakref_AddRef,
    uri_weakref_Release,
    uri_weakref_Resolve,
};

static inline struct windows_uri *impl_from_uri_IWeakReferenceSource( IWeakReferenceSource *iface )
{
    return CONTAINING_RECORD( iface, struct windows_uri, IWeakReferenceSource_iface );
}

static HRESULT WINAPI uri_weakref_source_QueryInterface( IWeakReferenceSource *iface, REFIID iid, void **out )
{
    struct windows_uri *impl = impl_from_uri_IWeakReferenceSource( iface );
    return IUriRuntimeClass_QueryInterface( &impl->IUriRuntimeClass_iface, iid, out );
}

static ULONG WINAPI uri_weakref_source_AddRef( IWeakReferenceSource *iface )
{
    struct windows_uri *impl = impl_from_uri_IWeakReferenceSource( iface );
    return IUriRuntimeClass_AddRef( &impl->IUriRuntimeClass_iface );
}

static ULONG WINAPI uri_weakref_source_Release( IWeakReferenceSource *iface )
{
    struct windows_uri *impl = impl_from_uri_IWeakReferenceSource( iface );
    return IUriRuntimeClass_Release( &impl->IUriRuntimeClass_iface );
}

static HRESULT WINAPI uri_weakref_source_GetWeakReference( IWeakReferenceSource *iface, IWeakReference **out )
{
    struct windows_uri *impl = impl_from_uri_IWeakReferenceSource( iface );
    struct uri_weakref *wr;

    if (!out) return E_POINTER;

    AcquireSRWLockExclusive( &uri_weakref_lock );
    wr = impl->weakref;
    if (!wr)
    {
        wr = heap_calloc( 1, sizeof(*wr) );
        if (!wr)
        {
            ReleaseSRWLockExclusive( &uri_weakref_lock );
            *out = NULL;
            return E_OUTOFMEMORY;
        }
        wr->IWeakReference_iface.lpVtbl = &uri_weakref_vtbl;
        wr->obj = impl;
        wr->ref = 1;
        impl->weakref = wr;
    }
    else
    {
        InterlockedIncrement( &wr->ref );
    }
    ReleaseSRWLockExclusive( &uri_weakref_lock );

    *out = &wr->IWeakReference_iface;
    return S_OK;
}

static const IWeakReferenceSourceVtbl uri_weakref_source_vtbl =
{
    uri_weakref_source_QueryInterface,
    uri_weakref_source_AddRef,
    uri_weakref_source_Release,
    uri_weakref_source_GetWeakReference,
};

static HRESULT uri_query_ftm( IUnknown *outer, IUnknown **ftm_slot, REFIID iid, void **out )
{
    IUnknown *ftm = *ftm_slot;

    if (!ftm)
    {
        IUnknown *created = NULL;
        HRESULT hr = CoCreateFreeThreadedMarshaler( outer, &created );
        if (FAILED( hr ))
        {
            *out = NULL;
            return hr;
        }
        ftm = InterlockedCompareExchangePointer( (void **)ftm_slot, created, NULL );
        if (ftm)
            IUnknown_Release( created );
        else
            ftm = created;
    }
    return IUnknown_QueryInterface( ftm, iid, out );
}

/*
 * Known foreign interfaces routinely probed on Windows.Foundation.Uri instances
 * and factory by WinUI 3, UWP XAML, CoreCLR ComWrappers, and Wine's XAML runtime.
 * Uri does not implement these interfaces on Windows, so return E_NOINTERFACE
 * via TRACE without FIXME spam.
 */
static const GUID IID_IReferenceTrackerTarget   = {0x64bd43f8, 0xbfee, 0x4ec4, {0xb7, 0xeb, 0x29, 0x35, 0x15, 0x8d, 0xae, 0x21}}; /* IReferenceTrackerTarget */
static const GUID IID_IReferenceTrackerInternal = {0x02dd3ad0, 0xb9de, 0x4b55, {0xa0, 0xc3, 0x50, 0x72, 0x35, 0xea, 0xe8, 0xea}}; /* DirectUI::IReferenceTrackerInternal */
static const GUID IID_CoreCLR_TaggedImpl        = {0x5c13e51c, 0x4f32, 0x4726, {0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0}}; /* CoreCLR ComWrappers IID_TaggedImpl */
static const GUID IID_DirectUI_DependencyObject = {0x0c881986, 0x86e1, 0x40b3, {0x96, 0x42, 0x9e, 0x50, 0x90, 0xa8, 0xa6, 0xb0}}; /* DirectUI::DependencyObject */
static const GUID IID_IResourceDictionary_WinUI = {0x1b690975, 0xa710, 0x5783, {0xa6, 0xe1, 0x15, 0x83, 0x6f, 0x61, 0x86, 0xc2}}; /* Microsoft.UI.Xaml.IResourceDictionary */
static const GUID IID_IUIElement_UWP            = {0x676d0be9, 0xb65c, 0x41c6, {0xba, 0x40, 0x58, 0xcf, 0x87, 0xf2, 0x01, 0xc1}}; /* Windows.UI.Xaml.IUIElement */
static const GUID IID_UWP_ELEM_SELF             = {0x7a1b2c3d, 0x4e5f, 0x4678, {0x9a, 0xbc, 0xde, 0xf0, 0x12, 0x34, 0x56, 0x79}}; /* Wine internal windows.ui.xaml element probe */

static HRESULT windows_uri_create( const WCHAR *raw, struct windows_uri **out )
{
    struct windows_uri *impl = heap_calloc( 1, sizeof(*impl) );

    if (!impl) return E_OUTOFMEMORY;

    impl->IUriRuntimeClass_iface.lpVtbl = &uri_vtbl;
    impl->IUriRuntimeClassWithAbsoluteCanonicalUri_iface.lpVtbl = &uri_acu_vtbl;
    impl->IStringable_iface.lpVtbl = &uri_stringable_vtbl;
    impl->IWeakReferenceSource_iface.lpVtbl = &uri_weakref_source_vtbl;
    impl->ref = 1;
    if (((raw[0] >= 'A' && raw[0] <= 'Z') || (raw[0] >= 'a' && raw[0] <= 'z')) &&
        raw[1] == ':' && (raw[2] == '\\' || raw[2] == '/'))
    {
        SIZE_T len = lstrlenW( raw ), k;
        WCHAR *buf = heap_alloc( (8 + len + 1) * sizeof(WCHAR) );
        if (!buf)
        {
            heap_free( impl );
            return E_OUTOFMEMORY;
        }
        lstrcpyW( buf, L"file:///" );
        for (k = 0; k < len; k++) buf[8 + k] = (raw[k] == '\\') ? '/' : raw[k];
        buf[8 + len] = 0;
        impl->raw = buf;
    }
    else if (raw[0] == '\\' && raw[1] == '\\')
    {
        SIZE_T len = lstrlenW( raw + 2 ), k;
        WCHAR *buf = heap_alloc( (7 + len + 1) * sizeof(WCHAR) );
        if (!buf)
        {
            heap_free( impl );
            return E_OUTOFMEMORY;
        }
        lstrcpyW( buf, L"file://" );
        for (k = 0; k < len; k++) buf[7 + k] = (raw[2 + k] == '\\') ? '/' : raw[2 + k];
        buf[7 + len] = 0;
        impl->raw = buf;
    }
    else
    {
        impl->raw = heap_strdup( raw );
    }
    if (!impl->raw)
    {
        heap_free( impl );
        return E_OUTOFMEMORY;
    }
    uri_parse( impl );

    *out = impl;
    return S_OK;
}

static HRESULT WINAPI uri_QueryInterface( IUriRuntimeClass *iface, REFIID iid, void **out )
{
    struct windows_uri *impl = impl_from_IUriRuntimeClass( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IUriRuntimeClass ))
    {
        IInspectable_AddRef( (*out = &impl->IUriRuntimeClass_iface) );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IUriRuntimeClassWithAbsoluteCanonicalUri ))
    {
        IInspectable_AddRef( (*out = &impl->IUriRuntimeClassWithAbsoluteCanonicalUri_iface) );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IStringable ))
    {
        IInspectable_AddRef( (*out = &impl->IStringable_iface) );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IWeakReferenceSource ))
    {
        IWeakReferenceSource_AddRef( &impl->IWeakReferenceSource_iface );
        *out = &impl->IWeakReferenceSource_iface;
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IMarshal ))
    {
        return uri_query_ftm( (IUnknown *)&impl->IUriRuntimeClass_iface, &impl->ftm, iid, out );
    }

    if (IsEqualGUID( iid, &IID_IPropertyValue ) ||
        IsEqualGUID( iid, &IID_IUriRuntimeClassFactory ) ||
        IsEqualGUID( iid, &IID_IReferenceTracker_wine ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerInternal ) ||
        IsEqualGUID( iid, &IID_CoreCLR_TaggedImpl ) ||
        IsEqualGUID( iid, &IID_DirectUI_DependencyObject ) ||
        IsEqualGUID( iid, &IID_IResourceDictionary_WinUI ) ||
        IsEqualGUID( iid, &IID_IUIElement_UWP ) ||
        IsEqualGUID( iid, &IID_UWP_ELEM_SELF ))
    {
        TRACE( "Uri does not implement %s, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
        *out = NULL;
        return E_NOINTERFACE;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI uri_AddRef( IUriRuntimeClass *iface )
{
    struct windows_uri *impl = impl_from_IUriRuntimeClass( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI uri_Release( IUriRuntimeClass *iface )
{
    struct windows_uri *impl = impl_from_IUriRuntimeClass( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref) windows_uri_destroy( impl );
    return ref;
}

static HRESULT WINAPI uri_GetIids( IUriRuntimeClass *iface, ULONG *iid_count, IID **iids )
{
    IID instance_iids[] =
    {
        IID_IUriRuntimeClass,
        IID_IUriRuntimeClassWithAbsoluteCanonicalUri,
        IID_IStringable,
    };
    TRACE( "iface %p, iid_count %p, iids %p.\n", iface, iid_count, iids );

    if (iid_count) *iid_count = ARRAY_SIZE(instance_iids);
    if (iids)
    {
        IID *array = CoTaskMemAlloc( sizeof(instance_iids) );
        if (!array)
        {
            if (iid_count) *iid_count = 0;
            *iids = NULL;
            return E_OUTOFMEMORY;
        }
        memcpy( array, instance_iids, sizeof(instance_iids) );
        *iids = array;
    }
    return S_OK;
}

static HRESULT WINAPI uri_GetRuntimeClassName( IUriRuntimeClass *iface, HSTRING *class_name )
{
    return hstr_dup( L"Windows.Foundation.Uri", class_name );
}

static HRESULT WINAPI uri_GetTrustLevel( IUriRuntimeClass *iface, TrustLevel *trust_level )
{
    *trust_level = FullTrust;
    return S_OK;
}

#define URI_GETTER(name, field) \
    static HRESULT WINAPI uri_get_##name( IUriRuntimeClass *iface, HSTRING *value ) \
    { \
        struct windows_uri *impl = impl_from_IUriRuntimeClass( iface ); \
        return hstr_dup( impl->field, value ); \
    }

URI_GETTER( RawUri, raw )
URI_GETTER( DisplayUri, raw )
URI_GETTER( SchemeName, scheme )
URI_GETTER( UserName, user )
URI_GETTER( Password, password )
URI_GETTER( Host, host )
URI_GETTER( Domain, host )
URI_GETTER( Path, path )
URI_GETTER( Extension, extension )
URI_GETTER( Fragment, fragment )
URI_GETTER( Query, query )

static HRESULT WINAPI uri_get_AbsoluteUri( IUriRuntimeClass *iface, HSTRING *value )
{
    struct windows_uri *impl = impl_from_IUriRuntimeClass( iface );

    return WindowsCreateString( impl->raw, impl->absolute_len, value );
}

static HRESULT create_www_form_url_decoder( HSTRING query, IWwwFormUrlDecoderRuntimeClass **out );

static HRESULT WINAPI uri_get_QueryParsed( IUriRuntimeClass *iface, IWwwFormUrlDecoderRuntimeClass **decoder )
{
    HSTRING query = NULL;
    HRESULT hr;
    if (!decoder) return E_POINTER;
    hr = uri_get_Query( iface, &query );
    if (FAILED( hr )) return hr;
    hr = create_www_form_url_decoder( query, decoder );
    WindowsDeleteString( query );
    return hr;
}

static HRESULT WINAPI uri_get_Port( IUriRuntimeClass *iface, INT32 *value )
{
    struct windows_uri *impl = impl_from_IUriRuntimeClass( iface );
    *value = impl->port;
    return S_OK;
}

static HRESULT WINAPI uri_get_Suspicious( IUriRuntimeClass *iface, boolean *value )
{
    *value = false;
    return S_OK;
}

static HRESULT WINAPI uri_Equals( IUriRuntimeClass *iface, IUriRuntimeClass *uri, boolean *value )
{
    struct windows_uri *impl = impl_from_IUriRuntimeClass( iface );
    HSTRING other = NULL;
    const WCHAR *buffer;
    HRESULT hr;

    *value = false;
    if (!uri) return E_INVALIDARG;

    if (uri == iface)
    {
        *value = true;
        return S_OK;
    }

    hr = IUriRuntimeClass_get_RawUri( uri, &other );
    if (FAILED( hr )) return hr;

    buffer = WindowsGetStringRawBuffer( other, NULL );
    *value = !wcsicmp( impl->raw, buffer );
    WindowsDeleteString( other );
    return S_OK;
}

static HRESULT uri_combine( struct windows_uri *impl, const WCHAR *relative, struct windows_uri **out )
{
    WCHAR *combined;
    SIZE_T dir = 0, rel_len = lstrlenW( relative ), base_len = lstrlenW( impl->raw ), i;

    if (uri_has_scheme( relative )) return windows_uri_create( relative, out );

    /* cut base at query/fragment */
    for (i = 0; i < base_len; i++)
        if (impl->raw[i] == '#' || impl->raw[i] == '?') { base_len = i; break; }

    if (relative[0] == '/')
    {
        /* rooted: keep scheme://authority only */
        SIZE_T n = 0;

        for (i = 0; i + 2 < base_len; i++)
            if (impl->raw[i] == ':' && impl->raw[i + 1] == '/' && impl->raw[i + 2] == '/')
            {
                n = i + 3;
                break;
            }
        while (n < base_len && impl->raw[n] != '/') n++;
        dir = n;
    }
    else
    {
        /* relative: drop base path last segment */
        SIZE_T n = base_len;
        while (n && impl->raw[n - 1] != '/') n--;
        dir = n;
    }

    combined = heap_alloc( (dir + rel_len + 2) * sizeof(WCHAR) );
    if (!combined) return E_OUTOFMEMORY;
    memcpy( combined, impl->raw, dir * sizeof(WCHAR) );
    if (dir && combined[dir - 1] != '/' && relative[0] != '/') combined[dir++] = '/';
    memcpy( combined + dir, relative, (rel_len + 1) * sizeof(WCHAR) );

    {
        HRESULT hr = windows_uri_create( combined, out );
        heap_free( combined );
        return hr;
    }
}

static HRESULT WINAPI uri_CombineUri( IUriRuntimeClass *iface, HSTRING relative_uri,
                                      IUriRuntimeClass **instance )
{
    struct windows_uri *impl = impl_from_IUriRuntimeClass( iface );
    struct windows_uri *result;
    const WCHAR *buffer = WindowsGetStringRawBuffer( relative_uri, NULL );
    HRESULT hr;

    TRACE( "iface %p, relative_uri %s, instance %p.\n", iface, debugstr_hstring( relative_uri ), instance );

    *instance = NULL;
    hr = uri_combine( impl, buffer, &result );
    if (SUCCEEDED( hr )) *instance = &result->IUriRuntimeClass_iface;
    return hr;
}

static const IUriRuntimeClassVtbl uri_vtbl =
{
    uri_QueryInterface,
    uri_AddRef,
    uri_Release,
    uri_GetIids,
    uri_GetRuntimeClassName,
    uri_GetTrustLevel,
    uri_get_AbsoluteUri,
    uri_get_DisplayUri,
    uri_get_Domain,
    uri_get_Extension,
    uri_get_Fragment,
    uri_get_Host,
    uri_get_Password,
    uri_get_Path,
    uri_get_Query,
    uri_get_QueryParsed,
    uri_get_RawUri,
    uri_get_SchemeName,
    uri_get_UserName,
    uri_get_Port,
    uri_get_Suspicious,
    uri_Equals,
    uri_CombineUri,
};

static inline struct windows_uri *impl_from_IUriRuntimeClassWithAbsoluteCanonicalUri(
        IUriRuntimeClassWithAbsoluteCanonicalUri *iface );

DEFINE_IINSPECTABLE( uri_acu, IUriRuntimeClassWithAbsoluteCanonicalUri, struct windows_uri,
                     IUriRuntimeClass_iface )

static HRESULT WINAPI uri_acu_get_AbsoluteCanonicalUri( IUriRuntimeClassWithAbsoluteCanonicalUri *iface,
                                                        HSTRING *value )
{
    struct windows_uri *impl = impl_from_IUriRuntimeClassWithAbsoluteCanonicalUri( iface );
    return hstr_dup( impl->raw, value );
}

static HRESULT WINAPI uri_acu_get_DisplayIri( IUriRuntimeClassWithAbsoluteCanonicalUri *iface, HSTRING *value )
{
    struct windows_uri *impl = impl_from_IUriRuntimeClassWithAbsoluteCanonicalUri( iface );
    return hstr_dup( impl->raw, value );
}

static const IUriRuntimeClassWithAbsoluteCanonicalUriVtbl uri_acu_vtbl =
{
    uri_acu_QueryInterface,
    uri_acu_AddRef,
    uri_acu_Release,
    uri_acu_GetIids,
    uri_acu_GetRuntimeClassName,
    uri_acu_GetTrustLevel,
    uri_acu_get_AbsoluteCanonicalUri,
    uri_acu_get_DisplayIri,
};

DEFINE_IINSPECTABLE( uri_stringable, IStringable, struct windows_uri, IUriRuntimeClass_iface )

static HRESULT WINAPI uri_stringable_ToString( IStringable *iface, HSTRING *value )
{
    struct windows_uri *impl = impl_from_IStringable( iface );

    TRACE( "iface %p, value %p.\n", iface, value );

    return hstr_dup( impl->raw, value );
}

static const IStringableVtbl uri_stringable_vtbl =
{
    uri_stringable_QueryInterface,
    uri_stringable_AddRef,
    uri_stringable_Release,
    uri_stringable_GetIids,
    uri_stringable_GetRuntimeClassName,
    uri_stringable_GetTrustLevel,
    uri_stringable_ToString,
};

/* Defined further below; referenced by the cached GetIids pair array. */
static const IUriEscapeStaticsVtbl uri_escape_vtbl;
static const IUriRuntimeClassVtbl uri_statics_def_vtbl;
static const IUriRuntimeClassWithAbsoluteCanonicalUriVtbl uri_statics_acu_vtbl;
static const IStringableVtbl uri_statics_stringable_vtbl;

/* p205: publish the Uri factory face as one 64-byte-aligned static blob —
 * both vtable blocks and the ComInterfaceEntry pair array live in a single
 * allocation, so the ComWrappers shader's ComVirtualMethodData refetch
 * (coreclr+0x388c3e slot-7 deref, rax = arena base + entry-count tag) reads
 * built slots adjacent to the pair array instead of a half-built arena
 * block.  uri_statics_vtbl / uri_factory_vtbl alias into the blob. */
struct uri_factory_face
{
    IActivationFactoryVtbl actv;
    IUriRuntimeClassFactoryVtbl facv;
    struct com_interface_entry pairs[2];
};
static struct uri_factory_face uri_factory_face;
#define uri_statics_vtbl uri_factory_face.actv
#define uri_factory_vtbl uri_factory_face.facv

static HRESULT WINAPI uri_factory_CreateUri( IUriRuntimeClassFactory *iface, HSTRING uri,
                                             IUriRuntimeClass **instance );
static HRESULT WINAPI uri_factory_CreateWithRelativeUri( IUriRuntimeClassFactory *iface,
                                                         HSTRING base_uri, HSTRING relative_uri,
                                                         IUriRuntimeClass **instance );
static const IUriRuntimeClassVtbl uri_statics_def_vtbl;
static const IUriRuntimeClassWithAbsoluteCanonicalUriVtbl uri_statics_acu_vtbl;
static const IStringableVtbl uri_statics_stringable_vtbl;

struct uri_statics
{
    IActivationFactory IActivationFactory_iface;
    IUriRuntimeClassFactory IUriRuntimeClassFactory_iface;
    IUriEscapeStatics IUriEscapeStatics_iface;
    IUriRuntimeClass IUriRuntimeClass_iface;
    IUriRuntimeClassWithAbsoluteCanonicalUri IUriRuntimeClassWithAbsoluteCanonicalUri_iface;
    IStringable IStringable_iface;
    LONG ref;
    struct com_interface_entry *iids_cache; /* stable GetIids pair array, see uri_statics_GetIids */
    ULONG iids_count;
    IUnknown *ftm;
};

static inline struct uri_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct uri_statics, IActivationFactory_iface );
}

static HRESULT WINAPI uri_statics_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct uri_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        IInspectable_AddRef( (*out = &impl->IActivationFactory_iface) );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IUriRuntimeClassFactory ))
    {
        IInspectable_AddRef( (*out = &impl->IUriRuntimeClassFactory_iface) );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IUriEscapeStatics ))
    {
        IInspectable_AddRef( (*out = &impl->IUriEscapeStatics_iface) );
        return S_OK;
    }

    /*
     * Windows's class factory aggregates the runtime class default interface and
     * its implemented interfaces: QI for the default IID on the factory object
     * succeeds (CsWinRT probes the factory for the class interfaces to build its
     * ABI surface; RoGetActivationFactory("Windows.Foundation.Uri") +
     * IInspectable_QueryInterface(IID_IUriRuntimeClass) is the measured app path).
     */
    if (IsEqualGUID( iid, &IID_IUriRuntimeClass ))
    {
        IInspectable_AddRef( (*out = &impl->IUriRuntimeClass_iface) );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IUriRuntimeClassWithAbsoluteCanonicalUri ))
    {
        IInspectable_AddRef( (*out = &impl->IUriRuntimeClassWithAbsoluteCanonicalUri_iface) );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IStringable ))
    {
        IInspectable_AddRef( (*out = &impl->IStringable_iface) );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IMarshal ))
    {
        return uri_query_ftm( (IUnknown *)&impl->IActivationFactory_iface, &impl->ftm, iid, out );
    }

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }

    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerInternal ) ||
        IsEqualGUID( iid, &IID_CoreCLR_TaggedImpl ))
    {
        TRACE( "Uri factory does not implement %s, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
        *out = NULL;
        return E_NOINTERFACE;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI uri_statics_AddRef( IActivationFactory *iface )
{
    struct uri_statics *impl = impl_from_IActivationFactory( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI uri_statics_Release( IActivationFactory *iface )
{
    struct uri_statics *impl = impl_from_IActivationFactory( iface );
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI uri_statics_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    /* CoreCLR's ComWrappers shader consumes this as a ComInterfaceEntry pair
     * array (vtable-first, {real per-interface vtable; stable IID pointer});
     * RoGetActivationFactory("Windows.Foundation.Uri") builds the first RCW
     * faces in the process, so this list seeds its per-IID-set cache. One
     * stable pair array per singleton. */
    struct uri_statics *impl = impl_from_IActivationFactory( iface );
    TRACE( "iface %p, iid_count %p, iids %p.\n", iface, iid_count, iids );

    /* Tag-decode note (p203): the shader AVs at coreclr+0x388c3e with
     * rax = 0x6fff00000006 = vtable-arena base 0x6fff00000000 + tag, low bits
     * = ComVirtualMethodData entry count (.NET 8 ComWrappers shader). p204
     * discriminator: 6 -> 2 pairs here; if the AV tag follows 6 -> 2, this
     * Uri factory face is the seeding face. */
    if (iid_count) *iid_count = 2; /* filled on the (NULL, NULL) probe itself */
    if (!impl->iids_cache)
    {
        /* Pairs inside the single static face blob (canonical Uri factory
         * set): the shader caches (count, array) for the process lifetime;
         * CoTaskMem arrays lived in the wine shared heap (0x6fff00000000) and
         * got recycled mid-shader.  p205: vtable blocks sit in the same
         * 64-byte-aligned allocation as these pairs. */
        impl->iids_count = ARRAY_SIZE(uri_factory_face.pairs);
        InterlockedCompareExchangePointer( (void **)&impl->iids_cache, uri_factory_face.pairs, NULL );
    }

    if (iid_count) *iid_count = impl->iids_count;
    if (iids) *iids = (IID *)impl->iids_cache;
    return S_OK;
}

static HRESULT WINAPI uri_statics_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return hstr_dup( L"Windows.Foundation.Uri", class_name );
}

static HRESULT WINAPI uri_statics_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    *trust_level = FullTrust;
    return S_OK;
}

static HRESULT WINAPI uri_statics_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "iface %p, instance %p stub!\n", iface, instance );
    *instance = NULL;
    return E_FAIL;
}

/* uri_statics_vtbl is the actv field of the face blob below (p205). */

DEFINE_IINSPECTABLE_( uri_factory, IUriRuntimeClassFactory, struct uri_statics, impl_from_IUriRuntimeClassFactory,
                     IUriRuntimeClassFactory_iface, &impl->IActivationFactory_iface )

static HRESULT WINAPI uri_factory_CreateUri( IUriRuntimeClassFactory *iface, HSTRING uri,
                                             IUriRuntimeClass **instance )
{
    struct windows_uri *impl;
    const WCHAR *buffer = WindowsGetStringRawBuffer( uri, NULL );
    HRESULT hr;

    TRACE( "iface %p, uri %s, instance %p.\n", iface, debugstr_hstring( uri ), instance );

    *instance = NULL;
    if (!buffer) return E_INVALIDARG;
    hr = windows_uri_create( buffer, &impl );
    if (SUCCEEDED( hr )) *instance = &impl->IUriRuntimeClass_iface;
    return hr;
}

static HRESULT WINAPI uri_factory_CreateWithRelativeUri( IUriRuntimeClassFactory *iface, HSTRING base_uri,
                                                         HSTRING relative_uri,
                                                         IUriRuntimeClass **instance )
{
    struct windows_uri *base, *result;
    const WCHAR *buffer = WindowsGetStringRawBuffer( base_uri, NULL );
    const WCHAR *relative = WindowsGetStringRawBuffer( relative_uri, NULL );
    HRESULT hr;

    TRACE( "iface %p, base_uri %s, relative_uri %s, instance %p.\n", iface,
           debugstr_hstring( base_uri ), debugstr_hstring( relative_uri ), instance );

    *instance = NULL;
    if (!buffer || !relative) return E_INVALIDARG;
    hr = windows_uri_create( buffer, &base );
    if (FAILED( hr )) return hr;
    hr = uri_combine( base, relative, &result );
    IUriRuntimeClass_Release( &base->IUriRuntimeClass_iface );
    if (SUCCEEDED( hr )) *instance = &result->IUriRuntimeClass_iface;
    return hr;
}

/* p205: one 64-byte-aligned face blob — vtable blocks + ComInterfaceEntry
 * pair array in a single static allocation, so the ComWrappers shader's
 * ComVirtualMethodData refetch at pair+vtable offsets lands on built slots
 * (see uri_statics_GetIids tag-decode note). */
static struct uri_factory_face uri_factory_face __attribute__((aligned(64))) =
{
    {
        uri_statics_QueryInterface,
        uri_statics_AddRef,
        uri_statics_Release,
        uri_statics_GetIids,
        uri_statics_GetRuntimeClassName,
        uri_statics_GetTrustLevel,
        uri_statics_ActivateInstance,
    },
    {
        uri_factory_QueryInterface,
        uri_factory_AddRef,
        uri_factory_Release,
        uri_factory_GetIids,
        uri_factory_GetRuntimeClassName,
        uri_factory_GetTrustLevel,
        uri_factory_CreateUri,
        uri_factory_CreateWithRelativeUri,
    },
    {
        { (void **)&uri_factory_face.actv, (IID *)&IID_IActivationFactory },
        { (void **)&uri_factory_face.facv, (IID *)&IID_IUriRuntimeClassFactory },
    },
};

DEFINE_IINSPECTABLE_( uri_escape, IUriEscapeStatics, struct uri_statics, impl_from_IUriEscapeStatics,
                     IUriEscapeStatics_iface, &impl->IActivationFactory_iface )

static HRESULT WINAPI uri_escape_UnescapeComponent( IUriEscapeStatics *iface, HSTRING to_unescape,
                                                    HSTRING *value )
{
    const WCHAR *buffer = WindowsGetStringRawBuffer( to_unescape, NULL );
    CHAR *tmp;
    SIZE_T len, i, o = 0;
    HRESULT hr;

    TRACE( "iface %p, to_unescape %s, value %p.\n", iface, debugstr_hstring( to_unescape ), value );

    len = lstrlenW( buffer );
    if (!(tmp = heap_alloc( len + 1 ))) return E_OUTOFMEMORY;
    for (i = 0; i < len;)
    {
        if (buffer[i] == '%' && i + 2 < len + 1) 
        {
            WCHAR hex[3] = {buffer[i + 1], buffer[i + 2], 0};
            int v = 0, k;
            for (k = 0; k < 2; k++)
            {
                WCHAR c = hex[k];
                v <<= 4;
                if (c >= '0' && c <= '9') v += c - '0';
                else if (c >= 'a' && c <= 'f') v += c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') v += c - 'A' + 10;
            }
            tmp[o++] = (CHAR)v;
            i += 3;
        }
        else tmp[o++] = (CHAR)buffer[i++];
    }
    tmp[o] = 0;

    /* the byte sequence is UTF-8; decode it back to wide characters */
    {
        WCHAR *wide;
        INT wlen = MultiByteToWideChar( CP_UTF8, 0, tmp, o, NULL, 0 );

        if (wlen <= 0)
        {
            heap_free( tmp );
            return E_INVALIDARG;
        }
        wide = heap_alloc( wlen * sizeof(WCHAR) );
        if (!wide)
        {
            heap_free( tmp );
            return E_OUTOFMEMORY;
        }
        MultiByteToWideChar( CP_UTF8, 0, tmp, o, wide, wlen );
        hr = WindowsCreateString( wide, wlen, value );
        heap_free( wide );
    }
    heap_free( tmp );
    return hr;
}

static HRESULT WINAPI uri_escape_EscapeComponent( IUriEscapeStatics *iface, HSTRING to_escape, HSTRING *value )
{
    const WCHAR *buffer = WindowsGetStringRawBuffer( to_escape, NULL );
    SIZE_T len = lstrlenW( buffer ), i;
    WCHAR *tmp, *o;
    HRESULT hr;

    TRACE( "iface %p, to_escape %s, value %p.\n", iface, debugstr_hstring( to_escape ), value );

    tmp = heap_alloc( (len * 9 + 1) * sizeof(WCHAR) );
    if (!tmp) return E_OUTOFMEMORY;
    o = tmp;
    for (i = 0; i < len; i++)
    {
        WCHAR c = buffer[i];
        BOOL unreserved = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
                          || c == '-' || c == '.' || c == '_' || c == '~';
        if (unreserved)
        {
            *o++ = c;
        }
        else if (c <= 0x7f)
        {
            *o++ = '%';
            *o++ = hex_chars[c >> 4];
            *o++ = hex_chars[c & 0xf];
        }
        else
        {
            CHAR utf8[3];
            INT n = WideCharToMultiByte( CP_UTF8, 0, &c, 1, utf8, sizeof(utf8), NULL, NULL );
            INT k;
            for (k = 0; k < n; k++)
            {
                *o++ = '%';
                *o++ = hex_chars[(UCHAR)utf8[k] >> 4];
                *o++ = hex_chars[(UCHAR)utf8[k] & 0xf];
            }
        }
    }
    *o = 0;
    hr = WindowsCreateString( tmp, o - tmp, value );
    heap_free( tmp );
    return hr;
}

static const IUriEscapeStaticsVtbl uri_escape_vtbl =
{
    uri_escape_QueryInterface,
    uri_escape_AddRef,
    uri_escape_Release,
    uri_escape_GetIids,
    uri_escape_GetRuntimeClassName,
    uri_escape_GetTrustLevel,
    uri_escape_UnescapeComponent,
    uri_escape_EscapeComponent,
};

/*
 * The factory answers the class default interface and implemented interfaces
 * (Windows aggregates them on the factory object). The factory is not an
 * instance: QI, reference counting and the inspectable metadata probe surface
 * are live, instance method calls fail.
 */
DEFINE_IINSPECTABLE_( uri_statics_def, IUriRuntimeClass, struct uri_statics, impl_from_uri_statics_def,
                      IUriRuntimeClass_iface, &impl->IActivationFactory_iface )

#define URI_FACTORY_INSTANCE_STUB( name, proto ) \
    static HRESULT WINAPI uri_statics_def_##name proto { return E_FAIL; }

URI_FACTORY_INSTANCE_STUB( get_AbsoluteUri, ( IUriRuntimeClass *iface, HSTRING *value ) )
URI_FACTORY_INSTANCE_STUB( get_DisplayUri, ( IUriRuntimeClass *iface, HSTRING *value ) )
URI_FACTORY_INSTANCE_STUB( get_Domain, ( IUriRuntimeClass *iface, HSTRING *value ) )
URI_FACTORY_INSTANCE_STUB( get_Extension, ( IUriRuntimeClass *iface, HSTRING *value ) )
URI_FACTORY_INSTANCE_STUB( get_Fragment, ( IUriRuntimeClass *iface, HSTRING *value ) )
URI_FACTORY_INSTANCE_STUB( get_Host, ( IUriRuntimeClass *iface, HSTRING *value ) )
URI_FACTORY_INSTANCE_STUB( get_Password, ( IUriRuntimeClass *iface, HSTRING *value ) )
URI_FACTORY_INSTANCE_STUB( get_Path, ( IUriRuntimeClass *iface, HSTRING *value ) )
URI_FACTORY_INSTANCE_STUB( get_Query, ( IUriRuntimeClass *iface, HSTRING *value ) )
URI_FACTORY_INSTANCE_STUB( get_QueryParsed, ( IUriRuntimeClass *iface, IWwwFormUrlDecoderRuntimeClass **decoder ) )
URI_FACTORY_INSTANCE_STUB( get_RawUri, ( IUriRuntimeClass *iface, HSTRING *value ) )
URI_FACTORY_INSTANCE_STUB( get_SchemeName, ( IUriRuntimeClass *iface, HSTRING *value ) )
URI_FACTORY_INSTANCE_STUB( get_UserName, ( IUriRuntimeClass *iface, HSTRING *value ) )
URI_FACTORY_INSTANCE_STUB( get_Port, ( IUriRuntimeClass *iface, INT32 *value ) )
URI_FACTORY_INSTANCE_STUB( get_Suspicious, ( IUriRuntimeClass *iface, boolean *value ) )
URI_FACTORY_INSTANCE_STUB( Equals, ( IUriRuntimeClass *iface, IUriRuntimeClass *uri, boolean *value ) )
URI_FACTORY_INSTANCE_STUB( CombineUri, ( IUriRuntimeClass *iface, HSTRING relative_uri, IUriRuntimeClass **instance ) )

static const IUriRuntimeClassVtbl uri_statics_def_vtbl =
{
    uri_statics_def_QueryInterface,
    uri_statics_def_AddRef,
    uri_statics_def_Release,
    uri_statics_def_GetIids,
    uri_statics_def_GetRuntimeClassName,
    uri_statics_def_GetTrustLevel,
    uri_statics_def_get_AbsoluteUri,
    uri_statics_def_get_DisplayUri,
    uri_statics_def_get_Domain,
    uri_statics_def_get_Extension,
    uri_statics_def_get_Fragment,
    uri_statics_def_get_Host,
    uri_statics_def_get_Password,
    uri_statics_def_get_Path,
    uri_statics_def_get_Query,
    uri_statics_def_get_QueryParsed,
    uri_statics_def_get_RawUri,
    uri_statics_def_get_SchemeName,
    uri_statics_def_get_UserName,
    uri_statics_def_get_Port,
    uri_statics_def_get_Suspicious,
    uri_statics_def_Equals,
    uri_statics_def_CombineUri,
};

DEFINE_IINSPECTABLE_( uri_statics_acu, IUriRuntimeClassWithAbsoluteCanonicalUri, struct uri_statics,
                      impl_from_uri_statics_acu, IUriRuntimeClassWithAbsoluteCanonicalUri_iface,
                      &impl->IActivationFactory_iface )

URI_FACTORY_INSTANCE_STUB( acu_get_AbsoluteCanonicalUri,
                           ( IUriRuntimeClassWithAbsoluteCanonicalUri *iface, HSTRING *value ) )
URI_FACTORY_INSTANCE_STUB( acu_get_DisplayIri,
                           ( IUriRuntimeClassWithAbsoluteCanonicalUri *iface, HSTRING *value ) )

static const IUriRuntimeClassWithAbsoluteCanonicalUriVtbl uri_statics_acu_vtbl =
{
    uri_statics_acu_QueryInterface,
    uri_statics_acu_AddRef,
    uri_statics_acu_Release,
    uri_statics_acu_GetIids,
    uri_statics_acu_GetRuntimeClassName,
    uri_statics_acu_GetTrustLevel,
    uri_statics_def_acu_get_AbsoluteCanonicalUri,
    uri_statics_def_acu_get_DisplayIri,
};

DEFINE_IINSPECTABLE_( uri_statics_stringable, IStringable, struct uri_statics, impl_from_uri_statics_stringable,
                      IStringable_iface, &impl->IActivationFactory_iface )

URI_FACTORY_INSTANCE_STUB( stringable_ToString, ( IStringable *iface, HSTRING *value ) )

static const IStringableVtbl uri_statics_stringable_vtbl =
{
    uri_statics_stringable_QueryInterface,
    uri_statics_stringable_AddRef,
    uri_statics_stringable_Release,
    uri_statics_stringable_GetIids,
    uri_statics_stringable_GetRuntimeClassName,
    uri_statics_stringable_GetTrustLevel,
    uri_statics_def_stringable_ToString,
};

static struct uri_statics uri_statics =
{
    {&uri_statics_vtbl},
    {&uri_factory_vtbl},
    {&uri_escape_vtbl},
    {&uri_statics_def_vtbl},
    {&uri_statics_acu_vtbl},
    {&uri_statics_stringable_vtbl},
    1,
};

IActivationFactory *uri_activation_factory = &uri_statics.IActivationFactory_iface;

/* ============================================================================
 * Windows.Foundation.WwwFormUrlDecoder
 * ============================================================================ */

struct www_entry
{
    IWwwFormUrlDecoderEntry IWwwFormUrlDecoderEntry_iface;
    LONG ref;
    HSTRING name;
    HSTRING value;
};

static inline struct www_entry *www_entry_from_iface( IWwwFormUrlDecoderEntry *iface )
{
    return CONTAINING_RECORD( iface, struct www_entry, IWwwFormUrlDecoderEntry_iface );
}

static HRESULT WINAPI www_entry_QI( IWwwFormUrlDecoderEntry *iface, REFIID iid, void **out )
{
    struct www_entry *impl = www_entry_from_iface( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IWwwFormUrlDecoderEntry ))
    {
        *out = iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI www_entry_AddRef( IWwwFormUrlDecoderEntry *iface )
{
    return InterlockedIncrement( &www_entry_from_iface( iface )->ref );
}
static ULONG WINAPI www_entry_Release( IWwwFormUrlDecoderEntry *iface )
{
    struct www_entry *impl = www_entry_from_iface( iface );
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r)
    {
        WindowsDeleteString( impl->name );
        WindowsDeleteString( impl->value );
        free( impl );
    }
    return r;
}
static HRESULT WINAPI www_entry_GetIids( IWwwFormUrlDecoderEntry *iface, ULONG *c, IID **i )
{
    if (!c || !i) return E_POINTER;
    *i = CoTaskMemAlloc( sizeof(IID) );
    if (!*i) { *c = 0; return E_OUTOFMEMORY; }
    (*i)[0] = IID_IWwwFormUrlDecoderEntry;
    *c = 1;
    return S_OK;
}
static HRESULT WINAPI www_entry_GetRuntimeClassName( IWwwFormUrlDecoderEntry *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.WwwFormUrlDecoderEntry";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI www_entry_GetTrustLevel( IWwwFormUrlDecoderEntry *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI www_entry_get_Name( IWwwFormUrlDecoderEntry *iface, HSTRING *val )
{
    return WindowsDuplicateString( www_entry_from_iface( iface )->name, val );
}
static HRESULT WINAPI www_entry_get_Value( IWwwFormUrlDecoderEntry *iface, HSTRING *val )
{
    return WindowsDuplicateString( www_entry_from_iface( iface )->value, val );
}

static const IWwwFormUrlDecoderEntryVtbl www_entry_vtbl =
{
    www_entry_QI, www_entry_AddRef, www_entry_Release,
    www_entry_GetIids, www_entry_GetRuntimeClassName, www_entry_GetTrustLevel,
    www_entry_get_Name, www_entry_get_Value,
};

struct www_decoder
{
    IWwwFormUrlDecoderRuntimeClass IWwwFormUrlDecoderRuntimeClass_iface;
    IVectorView_IWwwFormUrlDecoderEntry IVectorView_iface;
    IIterable_IWwwFormUrlDecoderEntry IIterable_iface;
    LONG ref;
    struct www_entry **entries;
    UINT32 count;
};

struct www_iter
{
    IIterator_IWwwFormUrlDecoderEntry IIterator_iface;
    LONG ref;
    struct www_decoder *dec;
    UINT32 idx;
};

static inline struct www_iter *www_iter_from_iface( IIterator_IWwwFormUrlDecoderEntry *iface )
{
    return CONTAINING_RECORD( iface, struct www_iter, IIterator_iface );
}
static HRESULT WINAPI www_iter_QI( IIterator_IWwwFormUrlDecoderEntry *iface, REFIID iid, void **out )
{
    struct www_iter *impl = www_iter_from_iface( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IIterator_IWwwFormUrlDecoderEntry ))
    {
        *out = iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI www_iter_AddRef( IIterator_IWwwFormUrlDecoderEntry *iface )
{
    return InterlockedIncrement( &www_iter_from_iface( iface )->ref );
}
static ULONG WINAPI www_iter_Release( IIterator_IWwwFormUrlDecoderEntry *iface )
{
    struct www_iter *impl = www_iter_from_iface( iface );
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r)
    {
        IWwwFormUrlDecoderRuntimeClass_Release( &impl->dec->IWwwFormUrlDecoderRuntimeClass_iface );
        free( impl );
    }
    return r;
}
static HRESULT WINAPI www_iter_GetIids( IIterator_IWwwFormUrlDecoderEntry *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}
static HRESULT WINAPI www_iter_GetRuntimeClassName( IIterator_IWwwFormUrlDecoderEntry *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.Collections.IIterator`1<Windows.Foundation.IWwwFormUrlDecoderEntry>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI www_iter_GetTrustLevel( IIterator_IWwwFormUrlDecoderEntry *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI www_iter_get_Current( IIterator_IWwwFormUrlDecoderEntry *iface, IWwwFormUrlDecoderEntry **val )
{
    struct www_iter *impl = www_iter_from_iface( iface );
    if (!val) return E_POINTER;
    if (impl->idx >= impl->dec->count) { *val = NULL; return E_BOUNDS; }
    *val = &impl->dec->entries[impl->idx]->IWwwFormUrlDecoderEntry_iface;
    IWwwFormUrlDecoderEntry_AddRef( *val );
    return S_OK;
}
static HRESULT WINAPI www_iter_get_HasCurrent( IIterator_IWwwFormUrlDecoderEntry *iface, boolean *val )
{
    struct www_iter *impl = www_iter_from_iface( iface );
    if (!val) return E_POINTER;
    *val = impl->idx < impl->dec->count;
    return S_OK;
}
static HRESULT WINAPI www_iter_MoveNext( IIterator_IWwwFormUrlDecoderEntry *iface, boolean *val )
{
    struct www_iter *impl = www_iter_from_iface( iface );
    if (!val) return E_POINTER;
    if (impl->idx < impl->dec->count) impl->idx++;
    *val = impl->idx < impl->dec->count;
    return S_OK;
}
static HRESULT WINAPI www_iter_GetMany( IIterator_IWwwFormUrlDecoderEntry *iface, UINT32 cap,
                                        IWwwFormUrlDecoderEntry **items, UINT32 *actual )
{
    struct www_iter *impl = www_iter_from_iface( iface );
    UINT32 n = 0;
    if (!actual) return E_POINTER;
    while (n < cap && impl->idx < impl->dec->count)
    {
        items[n] = &impl->dec->entries[impl->idx++]->IWwwFormUrlDecoderEntry_iface;
        IWwwFormUrlDecoderEntry_AddRef( items[n] );
        n++;
    }
    *actual = n;
    return S_OK;
}
static const IIterator_IWwwFormUrlDecoderEntryVtbl www_iter_vtbl =
{
    www_iter_QI, www_iter_AddRef, www_iter_Release,
    www_iter_GetIids, www_iter_GetRuntimeClassName, www_iter_GetTrustLevel,
    www_iter_get_Current, www_iter_get_HasCurrent, www_iter_MoveNext, www_iter_GetMany,
};

static inline struct www_decoder *www_dec_from_iface( IWwwFormUrlDecoderRuntimeClass *iface )
{
    return CONTAINING_RECORD( iface, struct www_decoder, IWwwFormUrlDecoderRuntimeClass_iface );
}
static inline struct www_decoder *www_dec_from_vec( IVectorView_IWwwFormUrlDecoderEntry *iface )
{
    return CONTAINING_RECORD( iface, struct www_decoder, IVectorView_iface );
}
static inline struct www_decoder *www_dec_from_iter( IIterable_IWwwFormUrlDecoderEntry *iface )
{
    return CONTAINING_RECORD( iface, struct www_decoder, IIterable_iface );
}

static HRESULT www_dec_QI_impl( struct www_decoder *impl, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IWwwFormUrlDecoderRuntimeClass ))
    {
        *out = &impl->IWwwFormUrlDecoderRuntimeClass_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IVectorView_IWwwFormUrlDecoderEntry ))
    {
        *out = &impl->IVectorView_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IIterable_IWwwFormUrlDecoderEntry ))
    {
        *out = &impl->IIterable_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG www_dec_Release_impl( struct www_decoder *impl )
{
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r)
    {
        UINT32 i;
        for (i = 0; i < impl->count; i++)
            IWwwFormUrlDecoderEntry_Release( &impl->entries[i]->IWwwFormUrlDecoderEntry_iface );
        free( impl->entries );
        free( impl );
    }
    return r;
}

static HRESULT WINAPI www_dec_QI( IWwwFormUrlDecoderRuntimeClass *iface, REFIID iid, void **out )
{
    return www_dec_QI_impl( www_dec_from_iface( iface ), iid, out );
}
static ULONG WINAPI www_dec_AddRef( IWwwFormUrlDecoderRuntimeClass *iface )
{
    return InterlockedIncrement( &www_dec_from_iface( iface )->ref );
}
static ULONG WINAPI www_dec_Release( IWwwFormUrlDecoderRuntimeClass *iface )
{
    return www_dec_Release_impl( www_dec_from_iface( iface ) );
}
static HRESULT WINAPI www_dec_GetIids( IWwwFormUrlDecoderRuntimeClass *iface, ULONG *c, IID **i )
{
    if (!c || !i) return E_POINTER;
    *i = CoTaskMemAlloc( 3 * sizeof(IID) );
    if (!*i) { *c = 0; return E_OUTOFMEMORY; }
    (*i)[0] = IID_IWwwFormUrlDecoderRuntimeClass;
    (*i)[1] = IID_IVectorView_IWwwFormUrlDecoderEntry;
    (*i)[2] = IID_IIterable_IWwwFormUrlDecoderEntry;
    *c = 3;
    return S_OK;
}
static HRESULT WINAPI www_dec_GetRuntimeClassName( IWwwFormUrlDecoderRuntimeClass *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.WwwFormUrlDecoder";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI www_dec_GetTrustLevel( IWwwFormUrlDecoderRuntimeClass *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI www_dec_GetFirstValueByName( IWwwFormUrlDecoderRuntimeClass *iface, HSTRING name, HSTRING *val )
{
    struct www_decoder *impl = www_dec_from_iface( iface );
    const WCHAR *target = WindowsGetStringRawBuffer( name, NULL );
    UINT32 i;
    if (!val) return E_POINTER;
    *val = NULL;
    if (!target) return E_INVALIDARG;
    for (i = 0; i < impl->count; i++)
    {
        const WCHAR *en = WindowsGetStringRawBuffer( impl->entries[i]->name, NULL );
        if (en && !wcscmp( en, target ))
            return WindowsDuplicateString( impl->entries[i]->value, val );
    }
    return E_INVALIDARG;
}
static const IWwwFormUrlDecoderRuntimeClassVtbl www_dec_vtbl =
{
    www_dec_QI, www_dec_AddRef, www_dec_Release,
    www_dec_GetIids, www_dec_GetRuntimeClassName, www_dec_GetTrustLevel,
    www_dec_GetFirstValueByName,
};

static HRESULT WINAPI www_vec_QI( IVectorView_IWwwFormUrlDecoderEntry *iface, REFIID iid, void **out )
{
    return www_dec_QI_impl( www_dec_from_vec( iface ), iid, out );
}
static ULONG WINAPI www_vec_AddRef( IVectorView_IWwwFormUrlDecoderEntry *iface )
{
    return InterlockedIncrement( &www_dec_from_vec( iface )->ref );
}
static ULONG WINAPI www_vec_Release( IVectorView_IWwwFormUrlDecoderEntry *iface )
{
    return www_dec_Release_impl( www_dec_from_vec( iface ) );
}
static HRESULT WINAPI www_vec_GetIids( IVectorView_IWwwFormUrlDecoderEntry *iface, ULONG *c, IID **i )
{
    return www_dec_GetIids( &www_dec_from_vec( iface )->IWwwFormUrlDecoderRuntimeClass_iface, c, i );
}
static HRESULT WINAPI www_vec_GetRuntimeClassName( IVectorView_IWwwFormUrlDecoderEntry *iface, HSTRING *n )
{
    return www_dec_GetRuntimeClassName( &www_dec_from_vec( iface )->IWwwFormUrlDecoderRuntimeClass_iface, n );
}
static HRESULT WINAPI www_vec_GetTrustLevel( IVectorView_IWwwFormUrlDecoderEntry *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI www_vec_GetAt( IVectorView_IWwwFormUrlDecoderEntry *iface, UINT32 idx, IWwwFormUrlDecoderEntry **val )
{
    struct www_decoder *impl = www_dec_from_vec( iface );
    if (!val) return E_POINTER;
    if (idx >= impl->count) { *val = NULL; return E_BOUNDS; }
    *val = &impl->entries[idx]->IWwwFormUrlDecoderEntry_iface;
    IWwwFormUrlDecoderEntry_AddRef( *val );
    return S_OK;
}
static HRESULT WINAPI www_vec_get_Size( IVectorView_IWwwFormUrlDecoderEntry *iface, UINT32 *size )
{
    if (!size) return E_POINTER;
    *size = www_dec_from_vec( iface )->count;
    return S_OK;
}
static HRESULT WINAPI www_vec_IndexOf( IVectorView_IWwwFormUrlDecoderEntry *iface, IWwwFormUrlDecoderEntry *val,
                                       UINT32 *idx, boolean *found )
{
    struct www_decoder *impl = www_dec_from_vec( iface );
    UINT32 i;
    if (!found || !idx) return E_POINTER;
    for (i = 0; i < impl->count; i++)
    {
        if (&impl->entries[i]->IWwwFormUrlDecoderEntry_iface == val) { *idx = i; *found = TRUE; return S_OK; }
    }
    *idx = 0;
    *found = FALSE;
    return S_OK;
}
static HRESULT WINAPI www_vec_GetMany( IVectorView_IWwwFormUrlDecoderEntry *iface, UINT32 start, UINT32 cap,
                                       IWwwFormUrlDecoderEntry **items, UINT32 *actual )
{
    struct www_decoder *impl = www_dec_from_vec( iface );
    UINT32 n = 0;
    if (!actual) return E_POINTER;
    while (n < cap && start + n < impl->count)
    {
        items[n] = &impl->entries[start + n]->IWwwFormUrlDecoderEntry_iface;
        IWwwFormUrlDecoderEntry_AddRef( items[n] );
        n++;
    }
    *actual = n;
    return S_OK;
}
static const IVectorView_IWwwFormUrlDecoderEntryVtbl www_vec_vtbl =
{
    www_vec_QI, www_vec_AddRef, www_vec_Release,
    www_vec_GetIids, www_vec_GetRuntimeClassName, www_vec_GetTrustLevel,
    www_vec_GetAt, www_vec_get_Size, www_vec_IndexOf, www_vec_GetMany,
};

static HRESULT WINAPI www_it_QI( IIterable_IWwwFormUrlDecoderEntry *iface, REFIID iid, void **out )
{
    return www_dec_QI_impl( www_dec_from_iter( iface ), iid, out );
}
static ULONG WINAPI www_it_AddRef( IIterable_IWwwFormUrlDecoderEntry *iface )
{
    return InterlockedIncrement( &www_dec_from_iter( iface )->ref );
}
static ULONG WINAPI www_it_Release( IIterable_IWwwFormUrlDecoderEntry *iface )
{
    return www_dec_Release_impl( www_dec_from_iter( iface ) );
}
static HRESULT WINAPI www_it_GetIids( IIterable_IWwwFormUrlDecoderEntry *iface, ULONG *c, IID **i )
{
    return www_dec_GetIids( &www_dec_from_iter( iface )->IWwwFormUrlDecoderRuntimeClass_iface, c, i );
}
static HRESULT WINAPI www_it_GetRuntimeClassName( IIterable_IWwwFormUrlDecoderEntry *iface, HSTRING *n )
{
    return www_dec_GetRuntimeClassName( &www_dec_from_iter( iface )->IWwwFormUrlDecoderRuntimeClass_iface, n );
}
static HRESULT WINAPI www_it_GetTrustLevel( IIterable_IWwwFormUrlDecoderEntry *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI www_it_First( IIterable_IWwwFormUrlDecoderEntry *iface, IIterator_IWwwFormUrlDecoderEntry **first )
{
    struct www_decoder *dec = www_dec_from_iter( iface );
    struct www_iter *it;
    if (!first) return E_POINTER;
    if (!(it = calloc( 1, sizeof(*it) ))) return E_OUTOFMEMORY;
    it->IIterator_iface.lpVtbl = &www_iter_vtbl;
    it->ref = 1;
    it->dec = dec;
    InterlockedIncrement( &dec->ref );
    *first = &it->IIterator_iface;
    return S_OK;
}
static const IIterable_IWwwFormUrlDecoderEntryVtbl www_it_vtbl =
{
    www_it_QI, www_it_AddRef, www_it_Release,
    www_it_GetIids, www_it_GetRuntimeClassName, www_it_GetTrustLevel,
    www_it_First,
};

static int hex_val( WCHAR c )
{
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'a' && c <= L'f') return 10 + (c - L'a');
    if (c >= L'A' && c <= L'F') return 10 + (c - L'A');
    return -1;
}

static HSTRING url_decode_segment( const WCHAR *s, size_t len )
{
    char *utf8 = malloc( len * 3 + 1 );
    WCHAR *wbuf;
    size_t i = 0, o = 0;
    int wlen;
    HSTRING out = NULL;

    if (!utf8) return NULL;
    while (i < len)
    {
        if (s[i] == L'+')
        {
            utf8[o++] = ' ';
            i++;
        }
        else if (s[i] == L'%' && i + 2 < len && hex_val( s[i + 1] ) >= 0 && hex_val( s[i + 2] ) >= 0)
        {
            utf8[o++] = (char)((hex_val( s[i + 1] ) << 4) | hex_val( s[i + 2] ));
            i += 3;
        }
        else if (s[i] < 0x80)
        {
            utf8[o++] = (char)s[i++];
        }
        else
        {
            int n = WideCharToMultiByte( CP_UTF8, 0, &s[i], 1, utf8 + o, 4, NULL, NULL );
            if (n > 0) o += n;
            i++;
        }
    }
    if (o == 0)
    {
        free( utf8 );
        WindowsCreateString( L"", 0, &out );
        return out;
    }
    wlen = MultiByteToWideChar( CP_UTF8, 0, utf8, (int)o, NULL, 0 );
    wbuf = (wlen > 0) ? malloc( (wlen + 1) * sizeof(WCHAR) ) : NULL;
    if (wbuf)
    {
        MultiByteToWideChar( CP_UTF8, 0, utf8, (int)o, wbuf, wlen );
        WindowsCreateString( wbuf, wlen, &out );
        free( wbuf );
    }
    free( utf8 );
    return out;
}

static HRESULT create_www_form_url_decoder( HSTRING query, IWwwFormUrlDecoderRuntimeClass **out )
{
    const WCHAR *raw = WindowsGetStringRawBuffer( query, NULL );
    struct www_decoder *dec;
    UINT32 cap = 8;

    if (!out) return E_POINTER;
    *out = NULL;
    if (!(dec = calloc( 1, sizeof(*dec) ))) return E_OUTOFMEMORY;
    dec->IWwwFormUrlDecoderRuntimeClass_iface.lpVtbl = &www_dec_vtbl;
    dec->IVectorView_iface.lpVtbl = &www_vec_vtbl;
    dec->IIterable_iface.lpVtbl = &www_it_vtbl;
    dec->ref = 1;
    if (!(dec->entries = calloc( cap, sizeof(*dec->entries) )))
    {
        free( dec );
        return E_OUTOFMEMORY;
    }

    if (raw)
    {
        if (*raw == L'?') raw++;
        while (*raw)
        {
            const WCHAR *amp;
            size_t seg_len;

            for (amp = raw; *amp && *amp != L'&'; amp++);
            seg_len = (size_t)(amp - raw);
            if (!*amp) amp = NULL;
            if (seg_len > 0)
            {
                const WCHAR *eq = wmemchr( raw, L'=', seg_len );
                struct www_entry *e = calloc( 1, sizeof(*e) );
                if (!e)
                {
                    IWwwFormUrlDecoderRuntimeClass_Release( &dec->IWwwFormUrlDecoderRuntimeClass_iface );
                    return E_OUTOFMEMORY;
                }
                e->IWwwFormUrlDecoderEntry_iface.lpVtbl = &www_entry_vtbl;
                e->ref = 1;
                if (eq)
                {
                    e->name = url_decode_segment( raw, (size_t)(eq - raw) );
                    e->value = url_decode_segment( eq + 1, seg_len - (size_t)(eq - raw) - 1 );
                }
                else
                {
                    e->name = url_decode_segment( raw, seg_len );
                    WindowsCreateString( L"", 0, &e->value );
                }
                if (dec->count == cap)
                {
                    UINT32 ncap = cap * 2;
                    struct www_entry **new_entries = realloc( dec->entries, ncap * sizeof(*new_entries) );
                    if (!new_entries)
                    {
                        IWwwFormUrlDecoderEntry_Release( &e->IWwwFormUrlDecoderEntry_iface );
                        IWwwFormUrlDecoderRuntimeClass_Release( &dec->IWwwFormUrlDecoderRuntimeClass_iface );
                        return E_OUTOFMEMORY;
                    }
                    dec->entries = new_entries;
                    cap = ncap;
                }
                dec->entries[dec->count++] = e;
            }
            if (!amp) break;
            raw = amp + 1;
        }
    }
    *out = &dec->IWwwFormUrlDecoderRuntimeClass_iface;
    return S_OK;
}

struct www_factory
{
    IActivationFactory IActivationFactory_iface;
    IWwwFormUrlDecoderRuntimeClassFactory IWwwFormUrlDecoderRuntimeClassFactory_iface;
};
static struct www_factory www_factory_obj;

static HRESULT WINAPI www_fac_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &www_factory_obj.IActivationFactory_iface;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IWwwFormUrlDecoderRuntimeClassFactory ))
    {
        *out = &www_factory_obj.IWwwFormUrlDecoderRuntimeClassFactory_iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI www_fac_AddRef( IActivationFactory *iface ) { return 2; }
static ULONG WINAPI www_fac_Release( IActivationFactory *iface ) { return 1; }
static HRESULT WINAPI www_fac_GetIids( IActivationFactory *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI www_fac_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.WwwFormUrlDecoder";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI www_fac_GetTrustLevel( IActivationFactory *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI www_fac_ActivateInstance( IActivationFactory *iface, IInspectable **out ) { if (out) *out = NULL; return E_NOTIMPL; }

static HRESULT WINAPI www_cf_QI( IWwwFormUrlDecoderRuntimeClassFactory *iface, REFIID iid, void **out )
{
    return www_fac_QI( &www_factory_obj.IActivationFactory_iface, iid, out );
}
static ULONG WINAPI www_cf_AddRef( IWwwFormUrlDecoderRuntimeClassFactory *iface ) { return 2; }
static ULONG WINAPI www_cf_Release( IWwwFormUrlDecoderRuntimeClassFactory *iface ) { return 1; }
static HRESULT WINAPI www_cf_GetIids( IWwwFormUrlDecoderRuntimeClassFactory *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI www_cf_GetRuntimeClassName( IWwwFormUrlDecoderRuntimeClassFactory *iface, HSTRING *n )
{
    return www_fac_GetRuntimeClassName( &www_factory_obj.IActivationFactory_iface, n );
}
static HRESULT WINAPI www_cf_GetTrustLevel( IWwwFormUrlDecoderRuntimeClassFactory *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI www_cf_CreateWwwFormUrlDecoder( IWwwFormUrlDecoderRuntimeClassFactory *iface,
                                                      HSTRING query, IWwwFormUrlDecoderRuntimeClass **instance )
{
    return create_www_form_url_decoder( query, instance );
}

static const IActivationFactoryVtbl www_fac_vtbl =
{
    www_fac_QI, www_fac_AddRef, www_fac_Release,
    www_fac_GetIids, www_fac_GetRuntimeClassName, www_fac_GetTrustLevel,
    www_fac_ActivateInstance,
};
static const IWwwFormUrlDecoderRuntimeClassFactoryVtbl www_cf_vtbl =
{
    www_cf_QI, www_cf_AddRef, www_cf_Release,
    www_cf_GetIids, www_cf_GetRuntimeClassName, www_cf_GetTrustLevel,
    www_cf_CreateWwwFormUrlDecoder,
};
static struct www_factory www_factory_obj = { { &www_fac_vtbl }, { &www_cf_vtbl } };
IActivationFactory *www_form_url_decoder_factory = &www_factory_obj.IActivationFactory_iface;
