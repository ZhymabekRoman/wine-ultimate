/* WinRT Windows.Web.Http Implementation
 *
 * Copyright (C) 2026 Wine Developers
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


#include "http_private.h"
#include "wine/winrt_tracker_face.h"

/* --- Header Collections --- */

/* Parameterized (UUIDv5) face that WindowsPackageManager.dll (winget) queries on
 * the header *value* object returned by the header-collection Get accessor, and
 * on which it virtual-calls slot 15 (+0x78). */
static const GUID IID_http_headers_iterator =
    { 0xc312da8d, 0xc82f, 0x51c9, { 0xb7, 0x05, 0x5a, 0x26, 0xd5, 0x2f, 0xbe, 0xe6 } };
static const GUID IID_IMap_HSTRING_HSTRING_h =
    { 0xf6d1f700, 0x49c2, 0x52ae, { 0x81, 0x54, 0x82, 0x6f, 0x99, 0x08, 0x77, 0x3c } };
static const GUID IID_IIterable_KVP_HSTRING_HSTRING_h =
    { 0xe9bdaaf0, 0xcbf6, 0x5c72, { 0xbe, 0x90, 0x29, 0xcb, 0xf3, 0xa1, 0x31, 0x9b } };
static const GUID IID_IMapView_HSTRING_HSTRING_h =
    { 0xac7f26f2, 0xfeb7, 0x5b2a, { 0x8a, 0xc4, 0x34, 0x5b, 0xc6, 0x2c, 0xae, 0xde } };
static const GUID IID_IHttpCacheDirectiveHeaderValueCollection =
    { 0x9a586b89, 0xd5d0, 0x4fbe, { 0xbd, 0x9d, 0xb5, 0xb3, 0x63, 0x68, 0x11, 0xb4 } };
static const GUID IID_IKVP_HSTRING_HSTRING =
    { 0x60310303, 0x49c5, 0x52e6, { 0xab, 0xc6, 0xa9, 0xb3, 0x6e, 0xcc, 0xc7, 0x16 } };

static void WINAPI http_headers_destroy( struct winrt_obj *obj )
{
    struct http_headers *impl = CONTAINING_RECORD( obj, struct http_headers, core );
    UINT32 i;

    for (i = 0; i < impl->count; i++)
    {
        WindowsDeleteString( impl->pairs[i].k );
        WindowsDeleteString( impl->pairs[i].v );
    }
    WindowsDeleteString( impl->last_name );
    WindowsDeleteString( impl->last_value );
    free( impl->pairs );
    free( impl );
}

#define HEADER_COMMON_FACES \
    { &IID_http_headers_iterator, offsetof( struct http_headers, vtbl_headers ) }, \
    { &IID_IMap_HSTRING_HSTRING_h, offsetof( struct http_headers, vtbl_imap ) }, \
    { &IID_IIterable_KVP_HSTRING_HSTRING_h, offsetof( struct http_headers, vtbl_map ) }, \
    { &IID_IMapView_HSTRING_HSTRING_h, offsetof( struct http_headers, vtbl_map ) }
static const struct winrt_flat_face_entry headers_unknown_faces[] =
{
    HEADER_COMMON_FACES,
    { &IID_IHttpResponseHeaderCollection, offsetof( struct http_headers, vtbl_headers ) },
    { &IID_IHttpContentHeaderCollection, offsetof( struct http_headers, vtbl_headers ) },
    { &IID_IHttpRequestHeaderCollection, offsetof( struct http_headers, vtbl_req_headers ) },
};
static const struct winrt_flat_face_entry headers_response_faces[] =
{
    HEADER_COMMON_FACES,
    { &IID_IHttpResponseHeaderCollection, offsetof( struct http_headers, vtbl_headers ) },
};
static const struct winrt_flat_face_entry headers_content_faces[] =
{
    HEADER_COMMON_FACES,
    { &IID_IHttpContentHeaderCollection, offsetof( struct http_headers, vtbl_headers ) },
};
static const struct winrt_flat_face_entry headers_request_faces[] =
{
    HEADER_COMMON_FACES,
    { &IID_IHttpRequestHeaderCollection, offsetof( struct http_headers, vtbl_req_headers ) },
};
#define DEFINE_HEADERS_TYPE( name ) \
    { "Windows.Web.Http.Headers.HttpRequestHeaderCollection", \
      NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE, \
      NULL, http_headers_destroy, NULL, 0, \
      headers_##name##_faces, ARRAY_SIZE( headers_##name##_faces ) }
static const struct winrt_type headers_unknown_type = DEFINE_HEADERS_TYPE( unknown );
static const struct winrt_type headers_response_type = DEFINE_HEADERS_TYPE( response );
static const struct winrt_type headers_content_type = DEFINE_HEADERS_TYPE( content );
static const struct winrt_type headers_request_type = DEFINE_HEADERS_TYPE( request );
#undef DEFINE_HEADERS_TYPE

static struct http_headers *map_impl( void *iface )
{
    /* The IMapView/IIterable face is the vtbl_map member, not the struct base. */
    return (struct http_headers *)((char *)iface - offsetof( struct http_headers, vtbl_map ));
}

static struct http_headers *imap_impl( void *iface )
{
    return (struct http_headers *)((char *)iface - offsetof( struct http_headers, vtbl_imap ));
}

static struct http_headers *req_hdr_impl( void *iface )
{
    return (struct http_headers *)((char *)iface - offsetof( struct http_headers, vtbl_req_headers ));
}

static const void *const http_headers_imap_vtbl[];
static const void *const http_req_headers_vtbl[];
static HRESULT WINAPI headers_get_CacheControl( void *iface, void **out );

static HRESULT WINAPI headers_QueryInterface( IHttpHeaderCollection *This, REFIID iid, void **out )
{
    struct http_headers *impl = (struct http_headers *)This;
    WDBG( "headers_QI %s\n", debugstr_guid( iid ) );

    if (!out) return E_POINTER;
    if (!iid)
    {
        *out = NULL;
        return E_INVALIDARG;
    }
    if (IsEqualGUID( iid, &IID_IHttpCacheDirectiveHeaderValueCollection ))
        return headers_get_CacheControl( (void *)This, out );

    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI headers_AddRef( IHttpHeaderCollection *This )
{
    struct http_headers *impl = (struct http_headers *)This;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI headers_Release( IHttpHeaderCollection *This )
{
    struct http_headers *impl = (struct http_headers *)This;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI headers_GetIids( IHttpHeaderCollection *This, ULONG *c, IID **i )
{
    struct http_headers *impl = (struct http_headers *)This;

    return winrt_obj_get_iids( impl->core.type, c, i );
}
static HRESULT WINAPI headers_GetRuntimeClassName( IHttpHeaderCollection *This, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Web.Http.Headers.HttpRequestHeaderCollection";
    if (!n) return E_POINTER;
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI headers_GetTrustLevel( IHttpHeaderCollection *This, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

/* Standard IPropertyValue wrapper over an HSTRING (no VA tricks): the
 * header-collection Get accessors hand out the value as a
 * Windows.Foundation.IPropertyValue. */
static void WINAPI dstr_pv_destroy( struct winrt_obj *obj )
{
    struct dstr_pv *impl = CONTAINING_RECORD( obj, struct dstr_pv, core );

    WindowsDeleteString( impl->str );
    free( impl );
}
static const struct winrt_flat_face_entry dstr_pv_faces[] =
{
    { &IID_IPropertyValue, offsetof( struct dstr_pv, vtbl ) },
    { &IID_http_headers_iterator, offsetof( struct dstr_pv, vtbl_iter ) },
};
static const struct winrt_type dstr_pv_type =
{
    "Windows.Foundation.PropertyValue",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, dstr_pv_destroy, NULL, 0,
    dstr_pv_faces, ARRAY_SIZE( dstr_pv_faces ),
};

static HRESULT WINAPI pv_QueryInterface( IPropertyValue *This, REFIID iid, void **out )
{
    struct dstr_pv *impl = (struct dstr_pv *)This;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI pv_AddRef( IPropertyValue *This )
{
    struct dstr_pv *impl = (struct dstr_pv *)This;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI pv_Release( IPropertyValue *This )
{
    struct dstr_pv *impl = (struct dstr_pv *)This;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI pv_GetIids( IPropertyValue *This, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &dstr_pv_type, count, iids );
}
static HRESULT WINAPI pv_GetRuntimeClassName( IPropertyValue *This, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Foundation.PropertyValue";
    if (!name) return E_POINTER;
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}
static HRESULT WINAPI pv_GetTrustLevel( IPropertyValue *This, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI pv_get_Type( IPropertyValue *This, PropertyType *type )
{
    if (type) *type = PropertyType_String;
    return S_OK;
}
static HRESULT WINAPI pv_get_IsNumericScalar( IPropertyValue *This, boolean *has )
{
    if (has) *has = FALSE;
    return S_OK;
}
static HRESULT WINAPI pv_get_String( IPropertyValue *This, HSTRING *value )
{
    struct dstr_pv *impl = (struct dstr_pv *)This;
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->str, value );
}
/* every scalar getter hands back the stored string (WinRT does not
 * cross-convert here; consumers call GetString). */
static HRESULT WINAPI pv_get_scalar( IPropertyValue *This, void *value )
{
    struct dstr_pv *impl = (struct dstr_pv *)This;
    HSTRING *out = value;
    if (!out) return E_POINTER;
    return WindowsDuplicateString( impl->str, out );
}
static HRESULT WINAPI pv_get_array( IPropertyValue *This, UINT32 *size, void **value )
{
    if (size) *size = 0;
    if (value) *value = NULL;
    return S_OK;
}

#define PV_SCALAR(t) (HRESULT (STDMETHODCALLTYPE *)(IPropertyValue *, t *))pv_get_scalar
#define PV_ARRAY(t) (HRESULT (STDMETHODCALLTYPE *)(IPropertyValue *, UINT32 *, t **))pv_get_array

static const IPropertyValueVtbl dstr_pv_vtbl = {
    pv_QueryInterface,
    pv_AddRef,
    pv_Release,
    pv_GetIids,
    pv_GetRuntimeClassName,
    pv_GetTrustLevel,
    pv_get_Type,
    pv_get_IsNumericScalar,
    PV_SCALAR(BYTE),
    PV_SCALAR(INT16),
    PV_SCALAR(UINT16),
    PV_SCALAR(INT32),
    PV_SCALAR(UINT32),
    PV_SCALAR(INT64),
    PV_SCALAR(UINT64),
    PV_SCALAR(FLOAT),
    PV_SCALAR(DOUBLE),
    PV_SCALAR(WCHAR),
    PV_SCALAR(boolean),
    pv_get_String,
    PV_SCALAR(GUID),
    PV_SCALAR(DateTime),
    PV_SCALAR(TimeSpan),
    PV_SCALAR(Point),
    PV_SCALAR(Size),
    PV_SCALAR(Rect),
    PV_ARRAY(BYTE),
    PV_ARRAY(INT16),
    PV_ARRAY(UINT16),
    PV_ARRAY(INT32),
    PV_ARRAY(UINT32),
    PV_ARRAY(INT64),
    PV_ARRAY(UINT64),
    PV_ARRAY(FLOAT),
    PV_ARRAY(DOUBLE),
    PV_ARRAY(WCHAR),
    PV_ARRAY(boolean),
    PV_ARRAY(HSTRING),
    PV_ARRAY(IInspectable *),
    PV_ARRAY(GUID),
    PV_ARRAY(DateTime),
    PV_ARRAY(TimeSpan),
    PV_ARRAY(Point),
    PV_ARRAY(Size),
    PV_ARRAY(Rect),
};

/* Face served for IID_http_headers_iterator on the header value object.
 * WindowsPackageManager.dll QIs for it right after the Get accessor and then
 * virtual-calls slot 15 (+0x78); each slot logs so the live ABI is visible. */
static HRESULT WINAPI pv_iter_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct dstr_pv *impl = dstr_pv_from_iter( iface );
    TRACE( "pv_iter_QI %s\n", debugstr_guid( iid ) );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI pv_iter_AddRef( void *iface )
{
    return winrt_obj_addref( &dstr_pv_from_iter( iface )->core );
}
static ULONG WINAPI pv_iter_Release( void *iface )
{
    struct dstr_pv *impl = dstr_pv_from_iter( iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI pv_iter_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &dstr_pv_type, count, iids );
}
static HRESULT WINAPI pv_iter_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.Foundation.IPropertyValue";
    if (!name) return E_POINTER;
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}
static HRESULT WINAPI pv_iter_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

#define PV_ITER_STUB(n) \
static HRESULT WINAPI pv_iter_slot##n( void *iface, void *a, void *b, void *c, void *d ) \
{ \
    struct dstr_pv *impl = dstr_pv_from_iter( iface ); \
    TRACE( "pv_iter_slot%u this %p str %s a %s b %p c %p d %p\n", (n), impl, \
           debugstr_w( impl->str ? WindowsGetStringRawBuffer( impl->str, NULL ) : NULL ), \
           is_hstring( a ) ? debugstr_w( WindowsGetStringRawBuffer( (HSTRING)a, NULL ) ) : debugstr_a( "?" ), \
           b, c, d ); \
    return S_OK; \
}
PV_ITER_STUB(6)
PV_ITER_STUB(7)
PV_ITER_STUB(8)
PV_ITER_STUB(9)
PV_ITER_STUB(10)
PV_ITER_STUB(11)
PV_ITER_STUB(12)
PV_ITER_STUB(13)
PV_ITER_STUB(14)
/* Slot 15 (+0x78): keyed getter — (this, REFIID key, void **object, UINT32, UINT32).
 * WindowsPackageManager.dll (winget) virtual-calls it on the header value object right
 * after QI and hands the returned object on; the boxed header value is our
 * IPropertyValue face. */
static HRESULT WINAPI pv_iter_GetValue( void *iface, REFIID key, void **object )
{
    struct dstr_pv *impl = dstr_pv_from_iter( iface );
    TRACE( "pv_iter_GetValue key %s value %s\n", debugstr_guid( key ),
           debugstr_w( impl->str ? WindowsGetStringRawBuffer( impl->str, NULL ) : NULL ) );
    if (!object) return E_POINTER;
    *object = impl;
    winrt_obj_addref( &impl->core );
    return S_OK;
}
PV_ITER_STUB(16)
PV_ITER_STUB(17)
PV_ITER_STUB(18)
PV_ITER_STUB(19)
PV_ITER_STUB(20)
PV_ITER_STUB(21)
PV_ITER_STUB(22)

static const void *const pv_iter_vtbl[] =
{
    pv_iter_QueryInterface,   /* 0 */
    pv_iter_AddRef,           /* 1 */
    pv_iter_Release,          /* 2 */
    pv_iter_GetIids,          /* 3 */
    pv_iter_GetRuntimeClassName, /* 4 */
    pv_iter_GetTrustLevel,    /* 5 */
    pv_iter_slot6,  pv_iter_slot7,  pv_iter_slot8,  pv_iter_slot9,   /* 6-9  */
    pv_iter_slot10, pv_iter_slot11, pv_iter_slot12, pv_iter_slot13,  /* 10-13 */
    pv_iter_slot14, pv_iter_GetValue, pv_iter_slot16, pv_iter_slot17,  /* 14-17 */
    pv_iter_slot18, pv_iter_slot19, pv_iter_slot20, pv_iter_slot21,  /* 18-21 */
    pv_iter_slot22,           /* 22 */
};

static struct dstr_pv *create_dstr_pv( const WCHAR *str )
{
    struct dstr_pv *obj;

    if (!(obj = malloc( sizeof(*obj) ))) return NULL;
    if (FAILED( WindowsCreateString( str, lstrlenW( str ), &obj->str ) ))
    {
        free( obj );
        return NULL;
    }
    obj->vtbl = &dstr_pv_vtbl;
    obj->vtbl_iter = pv_iter_vtbl;
    winrt_obj_init_flat( &obj->core, &dstr_pv_type, &obj->vtbl );
    return obj;
}

/* last header appended by the consumer (the x-ms-meta-sourceversion probe),
 * per-instance so concurrent collections do not clobber each other. */
HRESULT WINAPI headers_Append( IHttpHeaderCollection *This, HSTRING name, HSTRING value )
{
    struct http_headers *impl = (struct http_headers *)This;
    TRACE( "name %s, value %s\n", debugstr_hstring( name ), debugstr_hstring( value ) );
    if (name && value)
    {
        WindowsDeleteString( impl->last_name );
        WindowsDeleteString( impl->last_value );
        WindowsDuplicateString( name, &impl->last_name );
        WindowsDuplicateString( value, &impl->last_value );
        if (impl->count == impl->cap)
        {
            struct hdr_pair *np;
            UINT32 cap = impl->cap ? impl->cap * 2 : 16;
            if (!(np = realloc( impl->pairs, cap * sizeof(*np) ))) return E_OUTOFMEMORY;
            impl->pairs = np;
            impl->cap = cap;
        }
        WindowsDuplicateString( name, &impl->pairs[impl->count].k );
        WindowsDuplicateString( value, &impl->pairs[impl->count].v );
        impl->count++;
    }
    return S_OK;
}
static HRESULT WINAPI headers_TryAppendWithoutValidation( IHttpHeaderCollection *This, HSTRING name, HSTRING value, boolean *succeeded )
{
    HRESULT hr = headers_Append( This, name, value );
    if (succeeded) *succeeded = SUCCEEDED( hr );
    return S_OK;
}
static HRESULT WINAPI headers_stub_ok( void *iface ) { TRACE( "headers_stub_ok\n" ); return S_OK; }

static const GUID header_val_coll_iids[] =
{
    { 0xe4f56c1d, 0x5142, 0x4e00, { 0x8e, 0x0f, 0x01, 0x95, 0x09, 0x33, 0x76, 0x29 } }, /* IHttpConnectionOptionHeaderValueCollection */
    { 0x7c0d753e, 0xe899, 0x4378, { 0xb5, 0xc8, 0x41, 0x2d, 0x82, 0x07, 0x11, 0xcc } }, /* IHttpContentCodingWithQualityHeaderValueCollection */
    { 0xf3f44350, 0x581e, 0x4ecc, { 0x9f, 0x59, 0xe5, 0x07, 0xd0, 0x4f, 0x06, 0xe6 } }, /* IHttpCookiePairHeaderValueCollection */
    { 0xe78521b3, 0xa0e2, 0x4ac4, { 0x9e, 0x66, 0x79, 0x70, 0x6c, 0xb9, 0xfd, 0x58 } }, /* IHttpExpectationHeaderValueCollection */
    { 0x885d5abd, 0x4b4f, 0x480a, { 0x89, 0xce, 0x8a, 0xed, 0xce, 0xe6, 0xe3, 0xa0 } }, /* IHttpLanguageRangeWithQualityHeaderValueCollection */
    { 0x3c0c6b73, 0x1342, 0x4587, { 0xa0, 0x56, 0x18, 0xd0, 0x2f, 0xf6, 0x71, 0x65 } }, /* IHttpMediaTypeWithQualityHeaderValueCollection */
    { 0x877df74a, 0xd69b, 0x44f8, { 0xad, 0x4f, 0x45, 0x3a, 0xf9, 0xc4, 0x2e, 0xd0 } }, /* IHttpProductInfoHeaderValueCollection */
    { 0x202c8c34, 0x2c03, 0x49b8, { 0x96, 0x65, 0x73, 0xe2, 0x7c, 0xb2, 0xfc, 0x79 } }, /* IHttpTransferCodingHeaderValueCollection */
};

struct header_subcol
{
    const void *lpVtbl;
    const void *lpVtbl_cache_dir;
    const WCHAR *cls_name;
    struct winrt_obj core;
};

static void WINAPI header_subcol_destroy( struct winrt_obj *obj )
{
    struct header_subcol *impl = CONTAINING_RECORD( obj, struct header_subcol, core );

    free( impl );
}
static const GUID *const header_subcol_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_flat_face_entry header_subcol_faces[] =
{
    { &header_val_coll_iids[0], offsetof( struct header_subcol, lpVtbl ) },
    { &header_val_coll_iids[1], offsetof( struct header_subcol, lpVtbl ) },
    { &header_val_coll_iids[2], offsetof( struct header_subcol, lpVtbl ) },
    { &header_val_coll_iids[3], offsetof( struct header_subcol, lpVtbl ) },
    { &header_val_coll_iids[4], offsetof( struct header_subcol, lpVtbl ) },
    { &header_val_coll_iids[5], offsetof( struct header_subcol, lpVtbl ) },
    { &header_val_coll_iids[6], offsetof( struct header_subcol, lpVtbl ) },
    { &header_val_coll_iids[7], offsetof( struct header_subcol, lpVtbl ) },
    { &IID_IHttpCacheDirectiveHeaderValueCollection, offsetof( struct header_subcol, lpVtbl_cache_dir ) },
};
static const struct winrt_type header_subcol_type =
{
    "Windows.Web.Http.Headers.HttpMediaTypeWithQualityHeaderValueCollection",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, header_subcol_destroy,
    header_subcol_reject_iids, ARRAY_SIZE( header_subcol_reject_iids ),
    header_subcol_faces, ARRAY_SIZE( header_subcol_faces ),
};

static inline struct header_subcol *subcol_from_cache_dir( void *iface )
{
    return (struct header_subcol *)((char *)iface - offsetof( struct header_subcol, lpVtbl_cache_dir ));
}

static HRESULT WINAPI subcol_QI( void *iface, REFIID iid, void **out );
static ULONG WINAPI subcol_AddRef( void *iface );
static ULONG WINAPI subcol_Release( void *iface );
static HRESULT WINAPI subcol_GetIids( void *iface, ULONG *c, IID **i );
static HRESULT WINAPI subcol_GetRuntimeClassName( void *iface, HSTRING *n );
static HRESULT WINAPI subcol_GetTrustLevel( void *iface, TrustLevel *l );

static HRESULT WINAPI cache_dir_QI( void *iface, REFIID iid, void **out )
{
    struct header_subcol *impl = subcol_from_cache_dir( iface );
    return subcol_QI( impl, iid, out );
}
static ULONG WINAPI cache_dir_AddRef( void *iface )
{
    return subcol_AddRef( subcol_from_cache_dir( iface ) );
}
static ULONG WINAPI cache_dir_Release( void *iface )
{
    return subcol_Release( subcol_from_cache_dir( iface ) );
}
static HRESULT WINAPI cache_dir_GetIids( void *iface, ULONG *c, IID **i )
{
    return subcol_GetIids( subcol_from_cache_dir( iface ), c, i );
}
static HRESULT WINAPI cache_dir_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return subcol_GetRuntimeClassName( subcol_from_cache_dir( iface ), n );
}
static HRESULT WINAPI cache_dir_GetTrustLevel( void *iface, TrustLevel *l )
{
    return subcol_GetTrustLevel( subcol_from_cache_dir( iface ), l );
}
static HRESULT WINAPI cache_dir_get_MaxAge( void *iface, void **val )
{
    if (val) *val = NULL;
    return S_OK;
}
static HRESULT WINAPI cache_dir_put_MaxAge( void *iface, void *val )
{
    return S_OK;
}
static HRESULT WINAPI cache_dir_get_MaxStale( void *iface, void **val )
{
    if (val) *val = NULL;
    return S_OK;
}
static HRESULT WINAPI cache_dir_put_MaxStale( void *iface, void *val )
{
    return S_OK;
}
static HRESULT WINAPI cache_dir_get_MinFresh( void *iface, void **val )
{
    if (val) *val = NULL;
    return S_OK;
}
static HRESULT WINAPI cache_dir_put_MinFresh( void *iface, void *val )
{
    return S_OK;
}
static HRESULT WINAPI cache_dir_get_SharedMaxAge( void *iface, void **val )
{
    if (val) *val = NULL;
    return S_OK;
}
static HRESULT WINAPI cache_dir_put_SharedMaxAge( void *iface, void *val )
{
    return S_OK;
}
static HRESULT WINAPI cache_dir_ParseAdd( void *iface, HSTRING input )
{
    return S_OK;
}
static HRESULT WINAPI cache_dir_TryParseAdd( void *iface, HSTRING input, boolean *succeeded )
{
    if (succeeded) *succeeded = TRUE;
    return S_OK;
}

static const void * const cache_dir_vtbl[16] =
{
    cache_dir_QI, cache_dir_AddRef, cache_dir_Release, cache_dir_GetIids, cache_dir_GetRuntimeClassName, cache_dir_GetTrustLevel,
    cache_dir_get_MaxAge,
    cache_dir_put_MaxAge,
    cache_dir_get_MaxStale,
    cache_dir_put_MaxStale,
    cache_dir_get_MinFresh,
    cache_dir_put_MinFresh,
    cache_dir_get_SharedMaxAge,
    cache_dir_put_SharedMaxAge,
    cache_dir_ParseAdd,
    cache_dir_TryParseAdd,
};

static HRESULT WINAPI subcol_QI( void *iface, REFIID iid, void **out )
{
    struct header_subcol *impl = iface;

    TRACE( "subcol_QI %s (%s)\n", debugstr_guid( iid ), debugstr_w( impl->cls_name ) );
    if (!out) return E_POINTER;
    if (!iid)
    {
        *out = NULL;
        return E_INVALIDARG;
    }
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI subcol_AddRef( void *iface ) { return winrt_obj_addref( &((struct header_subcol *)iface)->core ); }
static ULONG WINAPI subcol_Release( void *iface )
{
    struct header_subcol *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI subcol_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &header_subcol_type, c, i );
}
static HRESULT WINAPI subcol_GetRuntimeClassName( void *iface, HSTRING *n )
{
    struct header_subcol *impl = iface;
    const WCHAR *cls = impl->cls_name ? impl->cls_name : L"Windows.Web.Http.Headers.HttpMediaTypeWithQualityHeaderValueCollection";
    TRACE( "subcol_GetRuntimeClassName -> %s\n", debugstr_w( cls ) );
    return WindowsCreateString( cls, wcslen( cls ), n );
}
static HRESULT WINAPI subcol_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI subcol_ParseAdd( void *iface, HSTRING input )
{
    return S_OK;
}
static HRESULT WINAPI subcol_TryParseAdd( void *iface, HSTRING input, boolean *succeeded )
{
    if (succeeded) *succeeded = TRUE;
    return S_OK;
}
static HRESULT WINAPI subcol_GetAt( void *iface, UINT32 index, void **out )
{
    TRACE( "subcol_GetAt index=%u\n", index );
    if (out) *out = NULL;
    return E_BOUNDS;
}
static HRESULT WINAPI subcol_get_Size( void *iface, UINT32 *size )
{
    TRACE( "subcol_get_Size\n" );
    if (!size) return E_POINTER;
    *size = 0;
    return S_OK;
}
static HRESULT WINAPI subcol_GetView( void *iface, void **view )
{
    TRACE( "subcol_GetView\n" );
    if (view) *view = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI subcol_IndexOf( void *iface, void *value, UINT32 *index, boolean *found )
{
    TRACE( "subcol_IndexOf value=%p\n", value );
    if (index) *index = 0;
    if (found) *found = FALSE;
    return S_OK;
}
static HRESULT WINAPI subcol_SetAt( void *iface, UINT32 index, void *value )
{
    TRACE( "subcol_SetAt index=%u value=%p\n", index, value );
    return E_NOTIMPL;
}
static HRESULT WINAPI subcol_InsertAt( void *iface, UINT32 index, void *value )
{
    TRACE( "subcol_InsertAt index=%u value=%p\n", index, value );
    return E_NOTIMPL;
}
static HRESULT WINAPI subcol_RemoveAt( void *iface, UINT32 index )
{
    TRACE( "subcol_RemoveAt index=%u\n", index );
    return E_NOTIMPL;
}
static HRESULT WINAPI subcol_Append( void *iface, void *value )
{
    TRACE( "subcol_Append value=%p\n", value );
    return E_NOTIMPL;
}
static HRESULT WINAPI subcol_RemoveAtEnd( void *iface )
{
    TRACE( "subcol_RemoveAtEnd\n" );
    return E_NOTIMPL;
}
static HRESULT WINAPI subcol_Clear( void *iface )
{
    TRACE( "subcol_Clear\n" );
    return S_OK;
}
static HRESULT WINAPI subcol_GetMany( void *iface, UINT32 start_index, UINT32 capacity, void **items, UINT32 *actual )
{
    TRACE( "subcol_GetMany start=%u cap=%u\n", start_index, capacity );
    if (!actual) return E_POINTER;
    *actual = 0;
    return S_OK;
}
static HRESULT WINAPI subcol_ReplaceAll( void *iface, UINT32 count, void **items )
{
    TRACE( "subcol_ReplaceAll count=%u\n", count );
    return E_NOTIMPL;
}
static HRESULT WINAPI subcol_First( void *iface, void **out )
{
    TRACE( "subcol_First\n" );
    if (out) *out = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI subcol_notimpl( void *iface )
{
    TRACE( "subcol_notimpl\n" );
    return E_NOTIMPL;
}
static const void * const subcol_vtbl[24] =
{
    subcol_QI, subcol_AddRef, subcol_Release, subcol_GetIids, subcol_GetRuntimeClassName, subcol_GetTrustLevel,
    subcol_ParseAdd,   /* slot 6 */
    subcol_TryParseAdd, /* slot 7 */
    subcol_GetAt,
    subcol_get_Size,
    subcol_GetView,
    subcol_IndexOf,
    subcol_SetAt,
    subcol_InsertAt,
    subcol_RemoveAt,
    subcol_Append,
    subcol_RemoveAtEnd,
    subcol_Clear,
    subcol_GetMany,
    subcol_ReplaceAll,
    subcol_First,
    subcol_notimpl,
    subcol_notimpl,
    subcol_notimpl,
};

static HRESULT headers_make_subcol( const WCHAR *cls_name, void **out )
{
    struct header_subcol *sc;
    TRACE( "headers_make_subcol -> %s\n", debugstr_w( cls_name ) );
    if (!out) return E_POINTER;
    if (!(sc = calloc( 1, sizeof(*sc) ))) return E_OUTOFMEMORY;
    sc->lpVtbl = subcol_vtbl;
    sc->lpVtbl_cache_dir = cache_dir_vtbl;
    sc->cls_name = cls_name;
    winrt_obj_init_flat( &sc->core, &header_subcol_type, &sc->lpVtbl );
    *out = sc;
    return S_OK;
}

#define DEFINE_HDR_SUBCOL(name, cls) \
static HRESULT WINAPI headers_get_##name( void *iface, void **out ) \
{ \
    return headers_make_subcol( cls, out ); \
}

DEFINE_HDR_SUBCOL( Accept, L"Windows.Web.Http.Headers.HttpMediaTypeWithQualityHeaderValueCollection" )
DEFINE_HDR_SUBCOL( AcceptEncoding, L"Windows.Web.Http.Headers.HttpContentCodingWithQualityHeaderValueCollection" )
DEFINE_HDR_SUBCOL( AcceptLanguage, L"Windows.Web.Http.Headers.HttpLanguageRangeWithQualityHeaderValueCollection" )
DEFINE_HDR_SUBCOL( CacheControl, L"Windows.Web.Http.Headers.HttpCacheDirectiveHeaderValueCollection" )
DEFINE_HDR_SUBCOL( Connection, L"Windows.Web.Http.Headers.HttpConnectionOptionHeaderValueCollection" )
DEFINE_HDR_SUBCOL( Cookie, L"Windows.Web.Http.Headers.HttpCookiePairHeaderValueCollection" )
DEFINE_HDR_SUBCOL( Expect, L"Windows.Web.Http.Headers.HttpExpectationHeaderValueCollection" )
DEFINE_HDR_SUBCOL( Pragma, L"Windows.Web.Http.Headers.HttpNameValueHeaderValue" )
DEFINE_HDR_SUBCOL( TE, L"Windows.Web.Http.Headers.HttpTransferCodingHeaderValueCollection" )
DEFINE_HDR_SUBCOL( TransferEncoding, L"Windows.Web.Http.Headers.HttpTransferCodingHeaderValueCollection" )
DEFINE_HDR_SUBCOL( UserAgent, L"Windows.Web.Http.Headers.HttpProductInfoHeaderValueCollection" )
static HRESULT WINAPI headers_stub_null( void *iface, void **out )
{
    TRACE( "headers_stub_null -> NULL\n" );
    if (out) *out = NULL;
    return S_OK;
}

static HRESULT WINAPI headers_Get( void *iface, void **out )
{
    struct http_headers *impl = (struct http_headers *)iface;
    TRACE( "headers_Get\n" );
    if (out)
    {
        const WCHAR *val = impl->last_value ? WindowsGetStringRawBuffer( impl->last_value, NULL ) : NULL;
        struct dstr_pv *pv = create_dstr_pv( val ? val : L"1.0.0" );
        *out = pv;
        TRACE( "headers_Get -> %s\n", debugstr_w( val ? val : L"1.0.0" ) );
    }
    return S_OK;
}

const struct hdr_pair *http_headers_pairs( void *iface, UINT32 *count )
{
    struct http_headers *impl = (struct http_headers *)iface;
    if (count) *count = impl->count;
    return impl->pairs;
}

static HRESULT headers_set_named_value( struct http_headers *impl, const WCHAR *name, const WCHAR *value )
{
    HSTRING hname = NULL, hval = NULL;
    UINT32 i;
    HRESULT hr;

    if (FAILED( hr = WindowsCreateString( name, wcslen( name ), &hname ) ))
        return hr;

    for (i = 0; i < impl->count; i++)
    {
        const WCHAR *k = WindowsGetStringRawBuffer( impl->pairs[i].k, NULL );
        if (k && !_wcsicmp( k, name ))
        {
            if (!value)
            {
                WindowsDeleteString( impl->pairs[i].k );
                WindowsDeleteString( impl->pairs[i].v );
                if (i + 1 < impl->count)
                    memmove( &impl->pairs[i], &impl->pairs[i + 1], (impl->count - i - 1) * sizeof(*impl->pairs) );
                impl->count--;
                WindowsDeleteString( hname );
                return S_OK;
            }
            if (FAILED( hr = WindowsCreateString( value, wcslen( value ), &hval ) ))
            {
                WindowsDeleteString( hname );
                return hr;
            }
            WindowsDeleteString( impl->pairs[i].v );
            impl->pairs[i].v = hval;
            WindowsDeleteString( hname );
            return S_OK;
        }
    }

    if (!value)
    {
        WindowsDeleteString( hname );
        return S_OK;
    }
    if (FAILED( hr = WindowsCreateString( value, wcslen( value ), &hval ) ))
    {
        WindowsDeleteString( hname );
        return hr;
    }
    hr = headers_Append( (IHttpHeaderCollection *)impl, hname, hval );
    WindowsDeleteString( hname );
    WindowsDeleteString( hval );
    return hr;
}

static const GUID IID_IHttpCredentialsHeaderValue =
    { 0xc34cc3cb, 0x542e, 0x4177, { 0xa6, 0xc7, 0xb6, 0x74, 0xce, 0x19, 0x3f, 0xbf } };
static const GUID IID_IHttpCredentialsHeaderValueFactory =
    { 0xf21d9e91, 0x4d1c, 0x4182, { 0xbf, 0xd1, 0x34, 0x47, 0x0a, 0x62, 0xf9, 0x50 } };
static const GUID IID_IHttpCredentialsHeaderValueStatics =
    { 0xa69b2be6, 0xce8c, 0x4443, { 0xa3, 0x5a, 0x1b, 0x72, 0x7b, 0x13, 0x10, 0x36 } };
static const GUID IID_IStringable_local =
    { 0x96369f54, 0x8eb6, 0x48f0, { 0xab, 0xce, 0xc1, 0xb2, 0x11, 0xe6, 0x27, 0xc3 } };

struct http_cred_header
{
    const void *vtbl;
    const void *vtbl_str;
    HSTRING scheme;
    HSTRING token;
    struct winrt_obj core;
};

static void WINAPI http_cred_header_destroy( struct winrt_obj *obj )
{
    struct http_cred_header *impl = CONTAINING_RECORD( obj, struct http_cred_header, core );

    WindowsDeleteString( impl->scheme );
    WindowsDeleteString( impl->token );
    free( impl );
}
static const struct winrt_flat_face_entry http_cred_header_faces[] =
{
    { &IID_IHttpCredentialsHeaderValue, offsetof( struct http_cred_header, vtbl ) },
    { &IID_IStringable_local, offsetof( struct http_cred_header, vtbl_str ) },
};
static const struct winrt_type http_cred_header_type =
{
    "Windows.Web.Http.Headers.HttpCredentialsHeaderValue",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, http_cred_header_destroy, NULL, 0,
    http_cred_header_faces, ARRAY_SIZE( http_cred_header_faces ),
};

static inline struct http_cred_header *cred_from_str( void *iface )
{
    return (struct http_cred_header *)((char *)iface - offsetof( struct http_cred_header, vtbl_str ));
}

static HRESULT WINAPI cred_QI( void *iface, REFIID iid, void **out )
{
    struct http_cred_header *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI cred_AddRef( void *iface )
{
    struct http_cred_header *impl = iface;
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI cred_Release( void *iface )
{
    struct http_cred_header *impl = iface;
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI cred_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &http_cred_header_type, count, iids );
}

static HRESULT WINAPI cred_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.Web.Http.Headers.HttpCredentialsHeaderValue";
    if (!name) return E_POINTER;
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}

static HRESULT WINAPI cred_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI cred_get_Parameters( void *iface, void **value )
{
    return headers_make_subcol( L"Windows.Foundation.Collections.IVector`1<Windows.Web.Http.Headers.HttpNameValueHeaderValue>", value );
}

static HRESULT WINAPI cred_get_Scheme( void *iface, HSTRING *value )
{
    struct http_cred_header *impl = iface;
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->scheme, value );
}

static HRESULT WINAPI cred_get_Token( void *iface, HSTRING *value )
{
    struct http_cred_header *impl = iface;
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->token, value );
}

static const void *const cred_vtbl[] =
{
    cred_QI,
    cred_AddRef,
    cred_Release,
    cred_GetIids,
    cred_GetRuntimeClassName,
    cred_GetTrustLevel,
    cred_get_Parameters,
    cred_get_Scheme,
    cred_get_Token,
};

static HRESULT WINAPI cred_str_QI( void *iface, REFIID iid, void **out )
{
    return cred_QI( cred_from_str( iface ), iid, out );
}
static ULONG WINAPI cred_str_AddRef( void *iface ) { return cred_AddRef( cred_from_str( iface ) ); }
static ULONG WINAPI cred_str_Release( void *iface ) { return cred_Release( cred_from_str( iface ) ); }

static HRESULT WINAPI cred_str_ToString( void *iface, HSTRING *value )
{
    struct http_cred_header *impl = cred_from_str( iface );
    const WCHAR *sch, *tok;
    WCHAR *buf;
    SIZE_T slen, tlen;
    HRESULT hr;

    if (!value) return E_POINTER;
    sch = impl->scheme ? WindowsGetStringRawBuffer( impl->scheme, NULL ) : L"";
    tok = impl->token ? WindowsGetStringRawBuffer( impl->token, NULL ) : L"";
    slen = wcslen( sch );
    tlen = wcslen( tok );
    if (!tlen) return WindowsCreateString( sch, slen, value );
    if (!(buf = malloc( (slen + 1 + tlen + 1) * sizeof(WCHAR) ))) return E_OUTOFMEMORY;
    memcpy( buf, sch, slen * sizeof(WCHAR) );
    buf[slen] = ' ';
    memcpy( buf + slen + 1, tok, (tlen + 1) * sizeof(WCHAR) );
    hr = WindowsCreateString( buf, slen + 1 + tlen, value );
    free( buf );
    return hr;
}

static const void *const cred_str_vtbl[] =
{
    cred_str_QI,
    cred_str_AddRef,
    cred_str_Release,
    cred_GetIids,
    cred_GetRuntimeClassName,
    cred_GetTrustLevel,
    cred_str_ToString,
};

static HRESULT create_http_cred_header( HSTRING scheme, HSTRING token, void **out )
{
    struct http_cred_header *impl;
    const WCHAR *sch_w;

    if (!out) return E_POINTER;
    sch_w = scheme ? WindowsGetStringRawBuffer( scheme, NULL ) : L"";
    if (!sch_w || !sch_w[0]) return E_INVALIDARG;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl = cred_vtbl;
    impl->vtbl_str = cred_str_vtbl;
    winrt_obj_init_flat( &impl->core, &http_cred_header_type, &impl->vtbl );
    WindowsDuplicateString( scheme, &impl->scheme );
    if (token) WindowsDuplicateString( token, &impl->token );
    *out = &impl->vtbl;
    return S_OK;
}

static HRESULT parse_http_cred_header( const WCHAR *input, void **out )
{
    const WCHAR *p, *sp;
    HSTRING h_sch = NULL, h_tok = NULL;
    HRESULT hr;

    if (!out) return E_POINTER;
    *out = NULL;
    if (!input) return E_INVALIDARG;
    while (*input == ' ' || *input == '\t') input++;
    if (!*input) return E_INVALIDARG;

    p = input;
    sp = wcschr( p, ' ' );
    if (!sp)
    {
        if (FAILED( hr = WindowsCreateString( p, wcslen( p ), &h_sch ) )) return hr;
        hr = create_http_cred_header( h_sch, NULL, out );
        WindowsDeleteString( h_sch );
        return hr;
    }

    if (sp == p) return E_INVALIDARG;
    if (FAILED( hr = WindowsCreateString( p, (UINT32)(sp - p), &h_sch ) )) return hr;
    while (*sp == ' ' || *sp == '\t') sp++;
    if (*sp && FAILED( hr = WindowsCreateString( sp, wcslen( sp ), &h_tok ) ))
    {
        WindowsDeleteString( h_sch );
        return hr;
    }
    hr = create_http_cred_header( h_sch, h_tok, out );
    WindowsDeleteString( h_sch );
    if (h_tok) WindowsDeleteString( h_tok );
    return hr;
}

struct cred_factory_full
{
    IActivationFactory IActivationFactory_iface;
    const void *vtbl_factory;
    const void *vtbl_statics;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry cred_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct cred_factory_full, IActivationFactory_iface ) },
    { &IID_IHttpCredentialsHeaderValueFactory, offsetof( struct cred_factory_full, vtbl_factory ) },
    { &IID_IHttpCredentialsHeaderValueStatics, offsetof( struct cred_factory_full, vtbl_statics ) },
};
static const struct winrt_type cred_factory_type =
{
    "Windows.Web.Http.Headers.HttpCredentialsHeaderValue",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    cred_factory_faces, ARRAY_SIZE( cred_factory_faces ),
};

static inline struct cred_factory_full *cred_factory_from_statics( void *iface )
{
    return (struct cred_factory_full *)((char *)iface - offsetof( struct cred_factory_full, vtbl_statics ));
}

static ULONG WINAPI cred_factory_AddRef( IActivationFactory *iface )
{
    struct cred_factory_full *impl = (struct cred_factory_full *)iface;
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI cred_factory_Release( IActivationFactory *iface )
{
    struct cred_factory_full *impl = (struct cred_factory_full *)iface;
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI cred_factory_GetIids( IActivationFactory *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &cred_factory_type, count, iids );
}

static HRESULT WINAPI cred_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.Web.Http.Headers.HttpCredentialsHeaderValue";
    if (!name) return E_POINTER;
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}

static HRESULT WINAPI cred_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI cred_factory_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    return E_NOTIMPL;
}

static HRESULT WINAPI cred_factory_CreateFromScheme( IActivationFactory *iface, HSTRING scheme, void **out )
{
    return create_http_cred_header( scheme, NULL, out );
}

static HRESULT WINAPI cred_factory_CreateFromSchemeWithToken( IActivationFactory *iface, HSTRING scheme,
                                                              HSTRING token, void **out )
{
    return create_http_cred_header( scheme, token, out );
}

static HRESULT WINAPI cred_full_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    struct cred_factory_full *impl = (struct cred_factory_full *)iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static HRESULT WINAPI cred_f_QI( void *iface, REFIID iid, void **out )
{
    struct cred_factory_full *impl = (struct cred_factory_full *)((char *)iface - offsetof( struct cred_factory_full, vtbl_factory ));
    return cred_full_QI( &impl->IActivationFactory_iface, iid, out );
}
static ULONG WINAPI cred_f_AddRef( void *iface )
{
    struct cred_factory_full *impl = (struct cred_factory_full *)((char *)iface - offsetof( struct cred_factory_full, vtbl_factory ));
    return cred_factory_AddRef( &impl->IActivationFactory_iface );
}
static ULONG WINAPI cred_f_Release( void *iface )
{
    struct cred_factory_full *impl = (struct cred_factory_full *)((char *)iface - offsetof( struct cred_factory_full, vtbl_factory ));
    return cred_factory_Release( &impl->IActivationFactory_iface );
}

static const void *const cred_iface_factory_vtbl[] =
{
    cred_f_QI,
    cred_f_AddRef,
    cred_f_Release,
    cred_factory_GetIids,
    cred_factory_GetRuntimeClassName,
    cred_factory_GetTrustLevel,
    cred_factory_CreateFromScheme,
    cred_factory_CreateFromSchemeWithToken,
};

static HRESULT WINAPI cred_statics_QI( void *iface, REFIID iid, void **out )
{
    return cred_full_QI( &cred_factory_from_statics( iface )->IActivationFactory_iface, iid, out );
}
static ULONG WINAPI cred_statics_AddRef( void *iface )
{
    return cred_factory_AddRef( &cred_factory_from_statics( iface )->IActivationFactory_iface );
}
static ULONG WINAPI cred_statics_Release( void *iface )
{
    return cred_factory_Release( &cred_factory_from_statics( iface )->IActivationFactory_iface );
}
static HRESULT WINAPI cred_statics_Parse( void *iface, HSTRING input, void **out )
{
    const WCHAR *w = input ? WindowsGetStringRawBuffer( input, NULL ) : NULL;
    return parse_http_cred_header( w, out );
}
static HRESULT WINAPI cred_statics_TryParse( void *iface, HSTRING input, void **out, boolean *succeeded )
{
    const WCHAR *w = input ? WindowsGetStringRawBuffer( input, NULL ) : NULL;
    HRESULT hr = parse_http_cred_header( w, out );
    if (succeeded) *succeeded = SUCCEEDED( hr );
    return S_OK;
}

static const void *const cred_statics_vtbl[] =
{
    cred_statics_QI,
    cred_statics_AddRef,
    cred_statics_Release,
    cred_factory_GetIids,
    cred_factory_GetRuntimeClassName,
    cred_factory_GetTrustLevel,
    cred_statics_Parse,
    cred_statics_TryParse,
};

static const IActivationFactoryVtbl cred_full_activation_vtbl =
{
    cred_full_QI,
    cred_factory_AddRef,
    cred_factory_Release,
    cred_factory_GetIids,
    cred_factory_GetRuntimeClassName,
    cred_factory_GetTrustLevel,
    cred_factory_ActivateInstance,
};

static struct cred_factory_full cred_factory_obj;
IActivationFactory *http_credentials_header_value_factory;

void http_headers_object_init( void )
{
    cred_factory_obj.IActivationFactory_iface.lpVtbl = &cred_full_activation_vtbl;
    cred_factory_obj.vtbl_factory = cred_iface_factory_vtbl;
    cred_factory_obj.vtbl_statics = cred_statics_vtbl;
    winrt_obj_init_flat_refs( &cred_factory_obj.core, &cred_factory_type,
                              &cred_factory_obj.IActivationFactory_iface, 1 );
    http_credentials_header_value_factory = &cred_factory_obj.IActivationFactory_iface;
}

static HRESULT headers_get_auth_common( struct http_headers *impl, const WCHAR *name, void **out )
{
    UINT32 i;
    if (!out) return E_POINTER;
    *out = NULL;
    for (i = 0; i < impl->count; i++)
    {
        const WCHAR *k = WindowsGetStringRawBuffer( impl->pairs[i].k, NULL );
        if (k && !_wcsicmp( k, name ))
        {
            const WCHAR *v = WindowsGetStringRawBuffer( impl->pairs[i].v, NULL );
            if (v && v[0]) return parse_http_cred_header( v, out );
            return S_OK;
        }
    }
    return S_OK;
}

static HRESULT headers_put_auth_common( struct http_headers *impl, const WCHAR *name, void *val )
{
    void *str_iface = NULL;
    HSTRING h_full = NULL;
    const WCHAR *full_w;
    HRESULT hr;

    if (!val)
        return headers_set_named_value( impl, name, NULL );

    if (SUCCEEDED( IUnknown_QueryInterface( (IUnknown *)val, &IID_IStringable_local, &str_iface ) ) && str_iface)
    {
        HRESULT (WINAPI *to_str)( void *, HSTRING * ) = (void *)(*(void ***)str_iface)[6];
        hr = to_str( str_iface, &h_full );
        IUnknown_Release( (IUnknown *)str_iface );
        if (SUCCEEDED( hr ) && h_full)
        {
            full_w = WindowsGetStringRawBuffer( h_full, NULL );
            hr = headers_set_named_value( impl, name, full_w );
            WindowsDeleteString( h_full );
            return hr;
        }
    }
    else
    {
        void *cred_iface = NULL;
        if (SUCCEEDED( IUnknown_QueryInterface( (IUnknown *)val, &IID_IHttpCredentialsHeaderValue, &cred_iface ) ) && cred_iface)
        {
            HRESULT (WINAPI *get_sch)( void *, HSTRING * ) = (void *)(*(void ***)cred_iface)[7];
            HRESULT (WINAPI *get_tok)( void *, HSTRING * ) = (void *)(*(void ***)cred_iface)[8];
            HSTRING h_sch = NULL, h_tok = NULL;
            const WCHAR *sch_w, *tok_w;
            WCHAR *buf;
            SIZE_T slen, tlen;

            get_sch( cred_iface, &h_sch );
            get_tok( cred_iface, &h_tok );
            IUnknown_Release( (IUnknown *)cred_iface );
            sch_w = h_sch ? WindowsGetStringRawBuffer( h_sch, NULL ) : L"";
            tok_w = h_tok ? WindowsGetStringRawBuffer( h_tok, NULL ) : L"";
            slen = wcslen( sch_w );
            tlen = wcslen( tok_w );
            if (!tlen)
                hr = headers_set_named_value( impl, name, sch_w );
            else if ((buf = malloc( (slen + 1 + tlen + 1) * sizeof(WCHAR) )))
            {
                memcpy( buf, sch_w, slen * sizeof(WCHAR) );
                buf[slen] = ' ';
                memcpy( buf + slen + 1, tok_w, (tlen + 1) * sizeof(WCHAR) );
                hr = headers_set_named_value( impl, name, buf );
                free( buf );
            }
            else hr = E_OUTOFMEMORY;
            if (h_sch) WindowsDeleteString( h_sch );
            if (h_tok) WindowsDeleteString( h_tok );
            return hr;
        }
    }
    return E_INVALIDARG;
}

static HRESULT WINAPI headers_get_Authorization( void *iface, void **out )
{
    return headers_get_auth_common( (struct http_headers *)iface, L"Authorization", out );
}
static HRESULT WINAPI headers_put_Authorization( void *iface, void *val )
{
    return headers_put_auth_common( (struct http_headers *)iface, L"Authorization", val );
}
static HRESULT WINAPI headers_get_ProxyAuthorization( void *iface, void **out )
{
    return headers_get_auth_common( (struct http_headers *)iface, L"Proxy-Authorization", out );
}
static HRESULT WINAPI headers_put_ProxyAuthorization( void *iface, void *val )
{
    return headers_put_auth_common( (struct http_headers *)iface, L"Proxy-Authorization", val );
}

static HRESULT WINAPI req_hdr_get_Authorization( void *iface, void **out )
{
    return headers_get_auth_common( req_hdr_impl( iface ), L"Authorization", out );
}
static HRESULT WINAPI req_hdr_put_Authorization( void *iface, void *val )
{
    return headers_put_auth_common( req_hdr_impl( iface ), L"Authorization", val );
}
static HRESULT WINAPI req_hdr_get_ProxyAuthorization( void *iface, void **out )
{
    return headers_get_auth_common( req_hdr_impl( iface ), L"Proxy-Authorization", out );
}
static HRESULT WINAPI req_hdr_put_ProxyAuthorization( void *iface, void *val )
{
    return headers_put_auth_common( req_hdr_impl( iface ), L"Proxy-Authorization", val );
}

static const struct http_headers_vtbl http_headers_vtbl = {
  {
    headers_QueryInterface,
    headers_AddRef,
    headers_Release,
    headers_GetIids,
    headers_GetRuntimeClassName,
    headers_GetTrustLevel,
    headers_Append,
    headers_TryAppendWithoutValidation
  },
  {
    headers_get_Accept, /* 8: get_Accept */
    headers_get_AcceptEncoding, /* 9: get_AcceptEncoding */
    headers_get_AcceptLanguage, /* 10: get_AcceptLanguage */
    headers_get_Authorization,  /* 11: get_Authorization */
    headers_put_Authorization,  /* 12: put_Authorization */
    headers_get_CacheControl, /* 13: get_CacheControl */
    headers_get_Connection, /* 14: get_Connection */
    headers_get_Cookie, /* 15: get_Cookie */
    headers_stub_null,  /* 16: get_Date */
    headers_stub_ok,    /* 17: put_Date */
    headers_get_Expect, /* 18: get_Expect */
    headers_stub_null,  /* 19: get_From */
    headers_stub_ok,    /* 20: put_From */
    headers_stub_null,  /* 21: get_Host */
    headers_stub_ok,    /* 22: put_Host */
    headers_stub_null,  /* 23: get_IfModifiedSince */
    headers_stub_ok,    /* 24: put_IfModifiedSince */
    headers_stub_null,  /* 25: get_IfUnmodifiedSince */
    headers_stub_ok,    /* 26: put_IfUnmodifiedSince */
    headers_stub_null,  /* 27: get_MaxForwards */
    headers_stub_ok,    /* 28: put_MaxForwards */
    headers_get_Pragma, /* 29: get_Pragma */
    headers_get_ProxyAuthorization, /* 30: get_ProxyAuthorization */
    headers_put_ProxyAuthorization, /* 31: put_ProxyAuthorization */
    headers_stub_null,  /* 32: get_Referer */
    headers_Append,     /* 33: Append */
    headers_TryAppendWithoutValidation, /* 34: TryAppendWithoutValidation */
    headers_get_TransferEncoding, /* 35: get_TransferEncoding */
    headers_get_TE,     /* 36 */
    headers_get_UserAgent, /* 37 */
    headers_stub_null,
    headers_stub_null,
    headers_Get,
    headers_Get,
    headers_Get,
    headers_Get,
    headers_Get,
    headers_Get,
    headers_Get,
    headers_Get,
    headers_Get,
    headers_Get,
    headers_Get,
    headers_Get
  }
};

HRESULT create_http_headers( const GUID *collection_iid, void **out )
{
    struct http_headers *impl;
    const struct winrt_type *type = &headers_unknown_type;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl_headers = &http_headers_vtbl;
    impl->vtbl_map = &http_headers_map_vtbl;
    impl->vtbl_imap = http_headers_imap_vtbl;
    impl->vtbl_req_headers = http_req_headers_vtbl;
    impl->iid = *collection_iid;
    if (IsEqualGUID( collection_iid, &IID_IHttpResponseHeaderCollection ))
        type = &headers_response_type;
    else if (IsEqualGUID( collection_iid, &IID_IHttpContentHeaderCollection ))
        type = &headers_content_type;
    else if (IsEqualGUID( collection_iid, &IID_IHttpRequestHeaderCollection ))
        type = &headers_request_type;
    winrt_obj_init_flat( &impl->core, type, &impl->vtbl_headers );
    *out = impl;
    return S_OK;
}

/* IMapView`2<K,V> (Win11 22621 merged projection) over the header pairs:
 * 6 GetAt(key)->value, 7 HasKey, 8 Size, 9 Lookup(key,&value,&has), 10 Split. */
static HRESULT WINAPI map_HasKey( void *iface, HSTRING key, boolean *has )
{
    struct http_headers *impl = map_impl( iface );
    UINT32 i;
    WDBG( "map_HasKey\n" );
    if (!has) return E_POINTER;
    *has = false;
    for (i = 0; i < impl->count; i++)
    {
        INT32 cmp = 1;
        WindowsCompareStringOrdinal( impl->pairs[i].k, key, &cmp );
        if (!cmp) { *has = true; break; }
    }
    return S_OK;
}
static HRESULT WINAPI map_Size( void *iface, UINT32 *size )
{
    struct http_headers *impl = map_impl( iface );
    WDBG( "map_Size %u\n", impl->count );
    if (!size) return E_POINTER;
    *size = impl->count;
    return S_OK;
}
static HRESULT WINAPI map_Lookup( void *iface, HSTRING key, HSTRING *value, boolean *has )
{
    struct http_headers *impl = map_impl( iface );
    UINT32 i;
    WDBG( "map_Lookup\n" );
    if (!value || !has) return E_POINTER;
    *value = NULL;
    *has = false;
    for (i = 0; i < impl->count; i++)
    {
        INT32 cmp = 1;
        WindowsCompareStringOrdinal( impl->pairs[i].k, key, &cmp );
        if (!cmp)
        {
            *has = true;
            return WindowsDuplicateString( impl->pairs[i].v, value );
        }
    }
    return S_OK;
}
static HRESULT WINAPI map_Split( void *iface, void *split )
{
    WDBG( "map_Split\n" );
    return create_http_headers( &IID_IUnknown, (void **)split );
}

/* IIterable`1<IKeyValuePair<String,String>> view: slot 6 = First. */

static void WINAPI hdr_kvp_destroy( struct winrt_obj *obj )
{
    struct hdr_kvp *impl = CONTAINING_RECORD( obj, struct hdr_kvp, core );

    WindowsDeleteString( impl->k );
    WindowsDeleteString( impl->v );
    free( impl );
}
static const struct winrt_flat_face_entry hdr_kvp_faces[] =
{
    { &IID_IKVP_HSTRING_HSTRING, offsetof( struct hdr_kvp, vtbl ) },
};
static const struct winrt_type hdr_kvp_type =
{
    "Windows.Foundation.Collections.IKeyValuePair`2<System.String,System.String>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, hdr_kvp_destroy, NULL, 0,
    hdr_kvp_faces, ARRAY_SIZE( hdr_kvp_faces ),
};

static HRESULT WINAPI kvp_QI( IKeyValuePair_HSTRING_HSTRING *This, REFIID iid, void **out )
{
    struct hdr_kvp *impl = (struct hdr_kvp *)This;
    WDBG( "kvp_QI %s\n", debugstr_guid( iid ) );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI kvp_AddRef( IKeyValuePair_HSTRING_HSTRING *This )
{
    return winrt_obj_addref( &((struct hdr_kvp *)This)->core );
}
static ULONG WINAPI kvp_Release( IKeyValuePair_HSTRING_HSTRING *This )
{
    struct hdr_kvp *impl = (struct hdr_kvp *)This;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI kvp_Key( IKeyValuePair_HSTRING_HSTRING *This, HSTRING *out )
{
    struct hdr_kvp *impl = (struct hdr_kvp *)This;
    WDBG( "kvp_Key\n" );
    if (!out) return E_POINTER;
    return WindowsDuplicateString( impl->k, out );
}
static HRESULT WINAPI kvp_Value( IKeyValuePair_HSTRING_HSTRING *This, HSTRING *out )
{
    struct hdr_kvp *impl = (struct hdr_kvp *)This;
    WDBG( "kvp_Value\n" );
    if (!out) return E_POINTER;
    return WindowsDuplicateString( impl->v, out );
}
static HRESULT WINAPI kvp_GetIids( IKeyValuePair_HSTRING_HSTRING *This, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &hdr_kvp_type, count, iids );
}
static HRESULT WINAPI kvp_GetRuntimeClassName( IKeyValuePair_HSTRING_HSTRING *This, HSTRING *name )
{
    static const WCHAR nm[] = L"Windows.Foundation.Collections.IKeyValuePair`2<System.String,System.String>";
    if (!name) return E_POINTER;
    return WindowsCreateString( nm, ARRAY_SIZE(nm) - 1, name );
}
static HRESULT WINAPI kvp_GetTrustLevel( IKeyValuePair_HSTRING_HSTRING *This, TrustLevel *level )
{
    if (level) *level = 0 /* BaseTrust */;
    return S_OK;
}
static const IKeyValuePair_HSTRING_HSTRINGVtbl hdr_kvp_vtbl = {
    kvp_QI,
    kvp_AddRef,
    kvp_Release,
    kvp_GetIids,
    kvp_GetRuntimeClassName,
    kvp_GetTrustLevel,
    kvp_Key,
    /* 6 = IKeyValuePair::Key */
    kvp_Value,
    /* 7 = IKeyValuePair::Value */
};

static const GUID IID_IIterator_KVP_HSTRING_HSTRING =
    { 0x05eb86f1, 0x7140, 0x5517, { 0xb8, 0x8d, 0xcb, 0xae, 0xbe, 0x57, 0xe6, 0xb1 } };

static void WINAPI hdr_iter_destroy( struct winrt_obj *obj )
{
    struct hdr_iter *impl = CONTAINING_RECORD( obj, struct hdr_iter, core );

    IUnknown_Release( (IUnknown *)impl->owner );
    free( impl );
}
static const struct winrt_flat_face_entry hdr_iter_faces[] =
{
    { &IID_IIterator_KVP_HSTRING_HSTRING, offsetof( struct hdr_iter, vtbl ) },
};
static const struct winrt_type hdr_iter_type =
{
    "Windows.Foundation.Collections.IIterator`1<Windows.Foundation.Collections.IKeyValuePair`2<String,String>>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, hdr_iter_destroy, NULL, 0,
    hdr_iter_faces, ARRAY_SIZE( hdr_iter_faces ),
};

static HRESULT WINAPI iter_QI( IUnknown *iface, REFIID iid, void **out )
{
    struct hdr_iter *impl = (struct hdr_iter *)iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI iter_AddRef( IUnknown *iface )
{
    return winrt_obj_addref( &((struct hdr_iter *)iface)->core );
}
static ULONG WINAPI iter_Release( IUnknown *iface )
{
    struct hdr_iter *impl = (struct hdr_iter *)iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI iter_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &hdr_iter_type, count, iids );
}
static HRESULT WINAPI iter_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    static const WCHAR nm[] = L"Windows.Foundation.Collections.IIterator`1<Windows.Foundation.Collections.IKeyValuePair`2<String,String>>";
    if (!name) return E_POINTER;
    return WindowsCreateString( nm, ARRAY_SIZE(nm) - 1, name );
}
static HRESULT WINAPI iter_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI iter_MoveNext( void *iface, boolean *has )
{
    struct hdr_iter *impl = (struct hdr_iter *)iface;
    if (!has) return E_POINTER;
    if (impl->idx < impl->owner->count) impl->idx++;
    *has = (impl->idx < impl->owner->count);
    WDBG( "iter_MoveNext idx %u\n", impl->idx );
    return S_OK;
}
static HRESULT WINAPI iter_get_Current( void *iface, void **out )
{
    struct hdr_iter *impl = (struct hdr_iter *)iface;
    UINT32 i = impl->idx;
    struct hdr_kvp *kvp;
    WDBG( "iter_get_Current idx %u\n", i );
    if (!out) return E_POINTER;
    *out = NULL;
    if (i >= impl->owner->count) return E_BOUNDS;
    if (!(kvp = calloc( 1, sizeof(*kvp) ))) return E_OUTOFMEMORY;
    kvp->vtbl = &hdr_kvp_vtbl;
    winrt_obj_init_flat( &kvp->core, &hdr_kvp_type, &kvp->vtbl );
    WindowsDuplicateString( impl->owner->pairs[i].k, &kvp->k );
    WindowsDuplicateString( impl->owner->pairs[i].v, &kvp->v );
    *out = kvp;
    return S_OK;
}
static HRESULT WINAPI iter_HasCurrent( void *iface, boolean *has )
{
    struct hdr_iter *impl = (struct hdr_iter *)iface;
    if (!has) return E_POINTER;
    *has = (impl->idx < impl->owner->count);
    return S_OK;
}
static HRESULT WINAPI iter_GetMany( void *iface, UINT32 capacity, void **items, UINT32 *actual )
{
    struct hdr_iter *impl = (struct hdr_iter *)iface;
    UINT32 n = 0;
    if (!actual) return E_POINTER;
    if (capacity && !items) return E_POINTER;
    while (n < capacity && impl->idx < impl->owner->count)
    {
        if (FAILED( iter_get_Current( iface, &items[n] ) )) break;
        impl->idx++;
        n++;
    }
    *actual = n;
    return S_OK;
}
static const struct hdr_iter_vtbl hdr_iter_vtbl = {
  {
    iter_QI,
    iter_AddRef,
    iter_Release
  },
  {
    {
    iter_GetIids,
    iter_GetRuntimeClassName,
    iter_GetTrustLevel
    },
    iter_get_Current,
    iter_HasCurrent,
    iter_MoveNext,
    iter_GetMany
  }
};

static HRESULT WINAPI map_First( void *iface, void **out )
{
    struct http_headers *impl = map_impl( iface );
    struct hdr_iter *it;
    WDBG( "map_First count %u\n", impl->count );
    if (!out) return E_POINTER;
    if (!(it = calloc( 1, sizeof(*it) ))) return E_OUTOFMEMORY;
    it->vtbl = &hdr_iter_vtbl;
    winrt_obj_init_flat( &it->core, &hdr_iter_type, &it->vtbl );
    it->owner = impl;
    IUnknown_AddRef( (IUnknown *)impl );
    *out = it;
    return S_OK;
}
static HRESULT WINAPI map_QI( void *iface, REFIID iid, void **out )
{
    return headers_QueryInterface( (IHttpHeaderCollection *)map_impl( iface ), iid, out );
}
static HRESULT WINAPI map_GetIids( void *iface, ULONG *c, IID **i )
{
    struct http_headers *impl = map_impl( iface );

    return winrt_obj_get_iids( impl->core.type, c, i );
}
static ULONG WINAPI map_AddRef( void *iface )
{
    return headers_AddRef( (IHttpHeaderCollection *)map_impl( iface ) );
}
static ULONG WINAPI map_Release( void *iface )
{
    return headers_Release( (IHttpHeaderCollection *)map_impl( iface ) );
}

const struct http_headers_map_vtbl http_headers_map_vtbl = {
  {
    (HRESULT (STDMETHODCALLTYPE *)(IUnknown *, REFIID, void **))map_QI,
    (ULONG (STDMETHODCALLTYPE *)(IUnknown *))map_AddRef,
    (ULONG (STDMETHODCALLTYPE *)(IUnknown *))map_Release
  },
  {
    {
    (HRESULT (STDMETHODCALLTYPE *)(IInspectable *, ULONG *, IID **))map_GetIids,
    (HRESULT (STDMETHODCALLTYPE *)(IInspectable *, HSTRING *))headers_GetRuntimeClassName,
    (HRESULT (STDMETHODCALLTYPE *)(IInspectable *, TrustLevel *))headers_GetTrustLevel
    },
    map_First,
    map_HasKey,
    map_Size,
    map_Lookup,
    map_Split
  }
};

/* IMap<HSTRING, HSTRING> ({f6d1f700-49c2-52ae-8154-826f9908773c}) */
static HRESULT WINAPI imap_QI( void *iface, REFIID iid, void **out )
{
    return headers_QueryInterface( (IHttpHeaderCollection *)imap_impl( iface ), iid, out );
}
static HRESULT WINAPI imap_GetIids( void *iface, ULONG *c, IID **i )
{
    struct http_headers *impl = imap_impl( iface );

    return winrt_obj_get_iids( impl->core.type, c, i );
}
static ULONG WINAPI imap_AddRef( void *iface )
{
    return headers_AddRef( (IHttpHeaderCollection *)imap_impl( iface ) );
}
static ULONG WINAPI imap_Release( void *iface )
{
    return headers_Release( (IHttpHeaderCollection *)imap_impl( iface ) );
}
static HRESULT WINAPI imap_Lookup( void *iface, HSTRING key, HSTRING *value )
{
    struct http_headers *impl = imap_impl( iface );
    UINT32 i;
    if (!value) return E_POINTER;
    *value = NULL;
    for (i = 0; i < impl->count; i++)
    {
        INT32 cmp = 1;
        WindowsCompareStringOrdinal( impl->pairs[i].k, key, &cmp );
        if (!cmp) return WindowsDuplicateString( impl->pairs[i].v, value );
    }
    return E_BOUNDS;
}
static HRESULT WINAPI imap_get_Size( void *iface, UINT32 *size )
{
    struct http_headers *impl = imap_impl( iface );
    if (!size) return E_POINTER;
    *size = impl->count;
    return S_OK;
}
static HRESULT WINAPI imap_HasKey( void *iface, HSTRING key, boolean *found )
{
    struct http_headers *impl = imap_impl( iface );
    UINT32 i;
    if (!found) return E_POINTER;
    *found = FALSE;
    for (i = 0; i < impl->count; i++)
    {
        INT32 cmp = 1;
        WindowsCompareStringOrdinal( impl->pairs[i].k, key, &cmp );
        if (!cmp) { *found = TRUE; break; }
    }
    return S_OK;
}
static HRESULT WINAPI imap_GetView( void *iface, void **view )
{
    struct http_headers *impl = imap_impl( iface );
    if (!view) return E_POINTER;
    *view = &impl->vtbl_map;
    winrt_obj_addref( &impl->core );
    return S_OK;
}
static HRESULT WINAPI imap_Insert( void *iface, HSTRING key, HSTRING value, boolean *replaced )
{
    struct http_headers *impl = imap_impl( iface );
    UINT32 i;
    TRACE( "imap_Insert key %s, value %s\n", debugstr_hstring( key ), debugstr_hstring( value ) );
    if (replaced) *replaced = FALSE;
    for (i = 0; i < impl->count; i++)
    {
        INT32 cmp = 1;
        WindowsCompareStringOrdinal( impl->pairs[i].k, key, &cmp );
        if (!cmp)
        {
            WindowsDeleteString( impl->pairs[i].v );
            WindowsDuplicateString( value, &impl->pairs[i].v );
            if (replaced) *replaced = TRUE;
            return S_OK;
        }
    }
    return headers_Append( (IHttpHeaderCollection *)impl, key, value );
}
static HRESULT WINAPI imap_Remove( void *iface, HSTRING key )
{
    struct http_headers *impl = imap_impl( iface );
    UINT32 i;
    for (i = 0; i < impl->count; i++)
    {
        INT32 cmp = 1;
        WindowsCompareStringOrdinal( impl->pairs[i].k, key, &cmp );
        if (!cmp)
        {
            WindowsDeleteString( impl->pairs[i].k );
            WindowsDeleteString( impl->pairs[i].v );
            if (i + 1 < impl->count)
                memmove( &impl->pairs[i], &impl->pairs[i + 1], (impl->count - i - 1) * sizeof(*impl->pairs) );
            impl->count--;
            return S_OK;
        }
    }
    return E_BOUNDS;
}
static HRESULT WINAPI imap_Clear( void *iface )
{
    struct http_headers *impl = imap_impl( iface );
    UINT32 i;
    for (i = 0; i < impl->count; i++)
    {
        WindowsDeleteString( impl->pairs[i].k );
        WindowsDeleteString( impl->pairs[i].v );
    }
    impl->count = 0;
    return S_OK;
}
static const void *const http_headers_imap_vtbl[] =
{
    imap_QI,
    imap_AddRef,
    imap_Release,
    imap_GetIids,
    headers_GetRuntimeClassName,
    headers_GetTrustLevel,
    imap_Lookup,
    imap_get_Size,
    imap_HasKey,
    imap_GetView,
    imap_Insert,
    imap_Remove,
    imap_Clear,
};

/* Lightweight header value collection (Accept, AcceptEncoding, AcceptLanguage, UserAgent, etc.) */
struct hdr_val_coll
{
    const void *const *vtbl;
    struct http_headers *owner;
    const WCHAR *header_name;
    struct winrt_obj core;
};

static void WINAPI hdr_val_coll_destroy( struct winrt_obj *obj )
{
    struct hdr_val_coll *impl = CONTAINING_RECORD( obj, struct hdr_val_coll, core );

    if (impl->owner) headers_Release( (IHttpHeaderCollection *)impl->owner );
    free( impl );
}
static const struct winrt_flat_face_entry hdr_val_coll_faces[] =
{
    { &header_val_coll_iids[0], offsetof( struct hdr_val_coll, vtbl ) },
    { &header_val_coll_iids[1], offsetof( struct hdr_val_coll, vtbl ) },
    { &header_val_coll_iids[2], offsetof( struct hdr_val_coll, vtbl ) },
    { &header_val_coll_iids[3], offsetof( struct hdr_val_coll, vtbl ) },
    { &header_val_coll_iids[4], offsetof( struct hdr_val_coll, vtbl ) },
    { &header_val_coll_iids[5], offsetof( struct hdr_val_coll, vtbl ) },
    { &header_val_coll_iids[6], offsetof( struct hdr_val_coll, vtbl ) },
    { &header_val_coll_iids[7], offsetof( struct hdr_val_coll, vtbl ) },
    { &IID_IHttpCacheDirectiveHeaderValueCollection, offsetof( struct hdr_val_coll, vtbl ) },
};
static const struct winrt_type hdr_val_coll_type =
{
    "Windows.Web.Http.Headers.HttpMediaTypeWithQualityHeaderValueCollection",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, hdr_val_coll_destroy, NULL, 0,
    hdr_val_coll_faces, ARRAY_SIZE( hdr_val_coll_faces ),
};

static HRESULT WINAPI hdr_val_coll_QI( void *iface, REFIID iid, void **out )
{
    struct hdr_val_coll *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI hdr_val_coll_AddRef( void *iface )
{
    return winrt_obj_addref( &((struct hdr_val_coll *)iface)->core );
}
static ULONG WINAPI hdr_val_coll_Release( void *iface )
{
    struct hdr_val_coll *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI hdr_val_coll_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &hdr_val_coll_type, c, i );
}
static HRESULT WINAPI hdr_val_coll_ParseAdd( void *iface, HSTRING input )
{
    struct hdr_val_coll *impl = iface;
    HSTRING hname = NULL;
    TRACE( "hdr_val_coll_ParseAdd %s: %s\n", debugstr_w( impl->header_name ), debugstr_hstring( input ) );
    if (impl->owner && impl->header_name && input)
    {
        if (SUCCEEDED( WindowsCreateString( impl->header_name, lstrlenW( impl->header_name ), &hname ) ))
        {
            headers_Append( (IHttpHeaderCollection *)impl->owner, hname, input );
            WindowsDeleteString( hname );
        }
    }
    return S_OK;
}
static HRESULT WINAPI hdr_val_coll_TryParseAdd( void *iface, HSTRING input, boolean *succeeded )
{
    hdr_val_coll_ParseAdd( iface, input );
    if (succeeded) *succeeded = TRUE;
    return S_OK;
}
static HRESULT WINAPI hdr_val_coll_noop( void *iface ) { return S_OK; }

static const void *const hdr_val_coll_vtbl[] =
{
    hdr_val_coll_QI,
    hdr_val_coll_AddRef,
    hdr_val_coll_Release,
    hdr_val_coll_GetIids,
    headers_GetRuntimeClassName,
    headers_GetTrustLevel,
    hdr_val_coll_ParseAdd,
    hdr_val_coll_TryParseAdd,
    hdr_val_coll_noop,
    hdr_val_coll_noop,
    hdr_val_coll_noop,
    hdr_val_coll_noop,
    hdr_val_coll_noop,
    hdr_val_coll_noop,
    hdr_val_coll_noop,
    hdr_val_coll_noop,
};

static HRESULT create_hdr_val_coll( struct http_headers *owner, const WCHAR *header_name, void **out )
{
    struct hdr_val_coll *coll;
    if (!out) return E_POINTER;
    if (!(coll = calloc( 1, sizeof(*coll) ))) return E_OUTOFMEMORY;
    coll->vtbl = hdr_val_coll_vtbl;
    coll->owner = owner;
    coll->header_name = header_name;
    winrt_obj_init_flat( &coll->core, &hdr_val_coll_type, &coll->vtbl );
    if (owner) headers_AddRef( (IHttpHeaderCollection *)owner );
    *out = coll;
    return S_OK;
}

/* IHttpRequestHeaderCollection ({AF40329B-B544-469B-86B9-AC3D466FEA36}) */
static HRESULT WINAPI req_hdr_QI( void *iface, REFIID iid, void **out )
{
    return headers_QueryInterface( (IHttpHeaderCollection *)req_hdr_impl( iface ), iid, out );
}
static ULONG WINAPI req_hdr_AddRef( void *iface ) { return headers_AddRef( (IHttpHeaderCollection *)req_hdr_impl( iface ) ); }
static ULONG WINAPI req_hdr_Release( void *iface ) { return headers_Release( (IHttpHeaderCollection *)req_hdr_impl( iface ) ); }
static HRESULT WINAPI req_hdr_GetIids( void *iface, ULONG *c, IID **i )
{
    struct http_headers *impl = req_hdr_impl( iface );

    return winrt_obj_get_iids( impl->core.type, c, i );
}
static HRESULT WINAPI req_hdr_get_Accept( void *iface, void **out ) { return create_hdr_val_coll( req_hdr_impl( iface ), L"Accept", out ); }
static HRESULT WINAPI req_hdr_get_AcceptEncoding( void *iface, void **out ) { return create_hdr_val_coll( req_hdr_impl( iface ), L"Accept-Encoding", out ); }
static HRESULT WINAPI req_hdr_get_AcceptLanguage( void *iface, void **out ) { return create_hdr_val_coll( req_hdr_impl( iface ), L"Accept-Language", out ); }
static HRESULT WINAPI req_hdr_get_CacheControl( void *iface, void **out ) { return create_hdr_val_coll( req_hdr_impl( iface ), L"Cache-Control", out ); }
static HRESULT WINAPI req_hdr_get_Connection( void *iface, void **out ) { return create_hdr_val_coll( req_hdr_impl( iface ), L"Connection", out ); }
static HRESULT WINAPI req_hdr_get_Cookie( void *iface, void **out ) { return create_hdr_val_coll( req_hdr_impl( iface ), L"Cookie", out ); }
static HRESULT WINAPI req_hdr_get_Expect( void *iface, void **out ) { return create_hdr_val_coll( req_hdr_impl( iface ), L"Expect", out ); }
static HRESULT WINAPI req_hdr_get_TransferEncoding( void *iface, void **out ) { return create_hdr_val_coll( req_hdr_impl( iface ), L"Transfer-Encoding", out ); }
static HRESULT WINAPI req_hdr_get_UserAgent( void *iface, void **out ) { return create_hdr_val_coll( req_hdr_impl( iface ), L"User-Agent", out ); }
static HRESULT WINAPI req_hdr_Append( void *iface, HSTRING name, HSTRING value )
{
    return headers_Append( (IHttpHeaderCollection *)req_hdr_impl( iface ), name, value );
}
static HRESULT WINAPI req_hdr_TryAppendWithoutValidation( void *iface, HSTRING name, HSTRING value, boolean *succeeded )
{
    return headers_TryAppendWithoutValidation( (IHttpHeaderCollection *)req_hdr_impl( iface ), name, value, succeeded );
}

static const void *const http_req_headers_vtbl[] =
{
    req_hdr_QI,                         /* 0 */
    req_hdr_AddRef,                     /* 1 */
    req_hdr_Release,                    /* 2 */
    req_hdr_GetIids,                    /* 3 */
    headers_GetRuntimeClassName,        /* 4 */
    headers_GetTrustLevel,              /* 5 */
    req_hdr_get_Accept,                 /* 6 */
    req_hdr_get_AcceptEncoding,         /* 7 */
    req_hdr_get_AcceptLanguage,         /* 8 */
    req_hdr_get_Authorization,          /* 9: get_Authorization */
    req_hdr_put_Authorization,          /* 10: put_Authorization */
    req_hdr_get_CacheControl,           /* 11 */
    req_hdr_get_Connection,             /* 12 */
    req_hdr_get_Cookie,                 /* 13 */
    headers_stub_null,                  /* 14: get_Date */
    headers_stub_ok,                    /* 15: put_Date */
    req_hdr_get_Expect,                 /* 16 */
    headers_stub_null,                  /* 17: get_From */
    headers_stub_ok,                    /* 18: put_From */
    headers_stub_null,                  /* 19: get_Host */
    headers_stub_ok,                    /* 20: put_Host */
    headers_stub_null,                  /* 21: get_IfModifiedSince */
    headers_stub_ok,                    /* 22: put_IfModifiedSince */
    headers_stub_null,                  /* 23: get_IfUnmodifiedSince */
    headers_stub_ok,                    /* 24: put_IfUnmodifiedSince */
    headers_stub_null,                  /* 25: get_MaxForwards */
    headers_stub_ok,                    /* 26: put_MaxForwards */
    req_hdr_get_ProxyAuthorization,     /* 27: get_ProxyAuthorization */
    req_hdr_put_ProxyAuthorization,     /* 28: put_ProxyAuthorization */
    headers_stub_null,                  /* 29: get_Referer */
    headers_stub_ok,                    /* 30: put_Referer */
    req_hdr_get_TransferEncoding,       /* 31 */
    req_hdr_get_UserAgent,              /* 32 */
    req_hdr_Append,                     /* 33 */
    req_hdr_TryAppendWithoutValidation, /* 34 */
};
