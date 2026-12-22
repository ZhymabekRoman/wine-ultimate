/* WinRT Windows.Security.Authentication.Web.Core provider and request objects
 *
 * Copyright 2026 Wine Developers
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

#include "private.h"

WINE_DEFAULT_DEBUG_CHANNEL(webauthcore);

static HRESULT create_class_name( const WCHAR *name, HSTRING *class_name )
{
    if (!class_name) return E_POINTER;
    return WindowsCreateString( name, lstrlenW( name ), class_name );
}

static HRESULT dup_empty_string( HSTRING *value )
{
    if (!value) return E_POINTER;
    return WindowsCreateString( L"", 0, value );
}

/*
 * WebAccountProvider stand-in for the system providers an app asks for by id
 * (FindAccountProviderAsync and friends).  There is no Web Account Manager
 * service in a prefix, so the provider carries no identity: an empty id, no
 * display name and no icon.  The object exists so the async result is a real,
 * QI-able provider instead of a null pointer the projection would throw on.
 */

static const GUID IID_IWebAccountProvider2_local =
    { 0x4a01eb05, 0x4e42, 0x41d4, { 0xb5, 0x18, 0xe0, 0x08, 0xa5, 0x16, 0x36, 0x14 } };

struct web_account_provider
{
    const void *provider_vtbl;
    const void *provider2_vtbl;
    LONG ref;
    HSTRING id;
    HSTRING authority;
};

static const void *web_account_provider2_vtbl[];

static inline struct web_account_provider *impl_from_provider( const void *iface )
{
    return (struct web_account_provider *)iface;
}

static inline struct web_account_provider *impl_from_provider2( const void *iface )
{
    return CONTAINING_RECORD( iface, struct web_account_provider, provider2_vtbl );
}

static HRESULT WINAPI provider_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct web_account_provider *impl = impl_from_provider( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    *out = NULL;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IWebAccountProvider ))
    {
        *out = &impl->provider_vtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IWebAccountProvider2_local ))
    {
        *out = &impl->provider2_vtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }
    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    return E_NOINTERFACE;
}

static ULONG WINAPI provider_AddRef( const void *iface )
{
    struct web_account_provider *impl = impl_from_provider( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI provider_Release( const void *iface )
{
    struct web_account_provider *impl = impl_from_provider( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        if (impl->id) WindowsDeleteString( impl->id );
        if (impl->authority) WindowsDeleteString( impl->authority );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI provider_GetIids( const void *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI provider_GetRuntimeClassName( const void *iface, HSTRING *class_name )
{
    return create_class_name( L"Windows.Security.Credentials.WebAccountProvider", class_name );
}

static HRESULT WINAPI provider_GetTrustLevel( const void *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI provider_get_Id( const void *iface, HSTRING *value )
{
    struct web_account_provider *impl = impl_from_provider( iface );
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    if (impl->id) return WindowsDuplicateString( impl->id, value );
    return dup_empty_string( value );
}

static HRESULT WINAPI provider_get_DisplayName( const void *iface, HSTRING *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    return dup_empty_string( value );
}

static HRESULT WINAPI provider_get_IconUri( const void *iface, __x_ABI_CWindows_CFoundation_CUri **value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = NULL;
    return S_OK;
}

static const void *web_account_provider_vtbl[] =
{
    provider_QueryInterface,
    provider_AddRef,
    provider_Release,
    provider_GetIids,
    provider_GetRuntimeClassName,
    provider_GetTrustLevel,
    provider_get_Id,
    provider_get_DisplayName,
    provider_get_IconUri,
};

static HRESULT WINAPI provider2_QueryInterface( const void *iface, REFIID iid, void **out )
{
    return provider_QueryInterface( &impl_from_provider2( iface )->provider_vtbl, iid, out );
}
static ULONG WINAPI provider2_AddRef( const void *iface )
{
    return provider_AddRef( &impl_from_provider2( iface )->provider_vtbl );
}
static ULONG WINAPI provider2_Release( const void *iface )
{
    return provider_Release( &impl_from_provider2( iface )->provider_vtbl );
}
static HRESULT WINAPI provider2_GetIids( const void *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}
static HRESULT WINAPI provider2_GetRuntimeClassName( const void *iface, HSTRING *name )
{
    return create_class_name( L"Windows.Security.Credentials.WebAccountProvider", name );
}
static HRESULT WINAPI provider2_GetTrustLevel( const void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI provider2_get_DisplayPurpose( const void *iface, HSTRING *value )
{
    return dup_empty_string( value );
}
static HRESULT WINAPI provider2_get_Authority( const void *iface, HSTRING *value )
{
    struct web_account_provider *impl = impl_from_provider2( iface );
    if (!value) return E_POINTER;
    if (impl->authority) return WindowsDuplicateString( impl->authority, value );
    return dup_empty_string( value );
}

static const void *web_account_provider2_vtbl[] =
{
    provider2_QueryInterface,
    provider2_AddRef,
    provider2_Release,
    provider2_GetIids,
    provider2_GetRuntimeClassName,
    provider2_GetTrustLevel,
    provider2_get_DisplayPurpose,
    provider2_get_Authority,
};

IInspectable *create_web_account_provider_ex( HSTRING id, HSTRING authority )
{
    struct web_account_provider *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->provider_vtbl = web_account_provider_vtbl;
    impl->provider2_vtbl = web_account_provider2_vtbl;
    impl->ref = 1;
    if (id) WindowsDuplicateString( id, &impl->id );
    if (authority) WindowsDuplicateString( authority, &impl->authority );

    TRACE( "created WebAccountProvider %p id=%s authority=%s.\n", impl,
           debugstr_hstring( impl->id ), debugstr_hstring( impl->authority ) );
    return (IInspectable *)impl;
}

IInspectable *create_web_account_provider( void )
{
    return create_web_account_provider_ex( NULL, NULL );
}

/* WebAccount implementation with optional provider, user name, id, and state. */

static const GUID IID_IWebAccount2_local =
    { 0x7b56d6f8, 0x990b, 0x4eb5, { 0x94, 0xa7, 0x56, 0x21, 0xf3, 0xa8, 0xb8, 0x24 } };

struct web_account
{
    const void *account_vtbl;
    const void *account2_vtbl;
    LONG ref;
    IInspectable *provider;
    HSTRING user_name;
    HSTRING id;
    WebAccountState state;
};

static const void *web_account2_vtbl[];

static inline struct web_account *impl_from_account( const void *iface )
{
    return (struct web_account *)iface;
}

static inline struct web_account *impl_from_account2( const void *iface )
{
    return CONTAINING_RECORD( iface, struct web_account, account2_vtbl );
}

static HRESULT WINAPI account_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct web_account *impl = impl_from_account( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    *out = NULL;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IWebAccount ))
    {
        *out = &impl->account_vtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IWebAccount2_local ))
    {
        *out = &impl->account2_vtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }
    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    return E_NOINTERFACE;
}

static ULONG WINAPI account_AddRef( const void *iface )
{
    struct web_account *impl = impl_from_account( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI account_Release( const void *iface )
{
    struct web_account *impl = impl_from_account( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        if (impl->provider) IInspectable_Release( impl->provider );
        if (impl->user_name) WindowsDeleteString( impl->user_name );
        if (impl->id) WindowsDeleteString( impl->id );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI account_GetIids( const void *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI account_GetRuntimeClassName( const void *iface, HSTRING *class_name )
{
    return create_class_name( L"Windows.Security.Credentials.WebAccount", class_name );
}

static HRESULT WINAPI account_GetTrustLevel( const void *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI account_get_WebAccountProvider( const void *iface,
                                                      __x_ABI_CWindows_CSecurity_CCredentials_CWebAccountProvider **value )
{
    struct web_account *impl = impl_from_account( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = NULL;
    if (impl->provider)
    {
        IInspectable_AddRef( impl->provider );
        *value = (__x_ABI_CWindows_CSecurity_CCredentials_CWebAccountProvider *)impl->provider;
    }
    return S_OK;
}

static HRESULT WINAPI account_get_UserName( const void *iface, HSTRING *value )
{
    struct web_account *impl = impl_from_account( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    if (impl->user_name) return WindowsDuplicateString( impl->user_name, value );
    return dup_empty_string( value );
}

static HRESULT WINAPI account_get_State( const void *iface, WebAccountState *value )
{
    struct web_account *impl = impl_from_account( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->state;
    return S_OK;
}

static const void *web_account_vtbl[] =
{
    account_QueryInterface,
    account_AddRef,
    account_Release,
    account_GetIids,
    account_GetRuntimeClassName,
    account_GetTrustLevel,
    account_get_WebAccountProvider,
    account_get_UserName,
    account_get_State,
};

static HRESULT WINAPI account2_QueryInterface( const void *iface, REFIID iid, void **out )
{
    return account_QueryInterface( &impl_from_account2( iface )->account_vtbl, iid, out );
}

static ULONG WINAPI account2_AddRef( const void *iface )
{
    return account_AddRef( &impl_from_account2( iface )->account_vtbl );
}

static ULONG WINAPI account2_Release( const void *iface )
{
    return account_Release( &impl_from_account2( iface )->account_vtbl );
}

static HRESULT WINAPI account2_GetIids( const void *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}

static HRESULT WINAPI account2_GetRuntimeClassName( const void *iface, HSTRING *name )
{
    return create_class_name( L"Windows.Security.Credentials.WebAccount", name );
}

static HRESULT WINAPI account2_GetTrustLevel( const void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI account2_get_Id( const void *iface, HSTRING *value )
{
    struct web_account *impl = impl_from_account2( iface );

    if (!value) return E_POINTER;
    if (impl->id) return WindowsDuplicateString( impl->id, value );
    return dup_empty_string( value );
}

static HRESULT WINAPI account2_get_Properties( const void *iface, IMapView_HSTRING_HSTRING **value )
{
    if (!value) return E_POINTER;
    *value = NULL;
    return S_OK;
}

static const void *web_account2_vtbl[] =
{
    account2_QueryInterface,
    account2_AddRef,
    account2_Release,
    account2_GetIids,
    account2_GetRuntimeClassName,
    account2_GetTrustLevel,
    account2_get_Id,
    account2_get_Properties,
};

IInspectable *create_web_account_ex( IInspectable *provider, const WCHAR *user_name,
                                     const WCHAR *id, WebAccountState state )
{
    struct web_account *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->account_vtbl = web_account_vtbl;
    impl->account2_vtbl = web_account2_vtbl;
    impl->ref = 1;
    impl->state = state;
    if (provider)
    {
        impl->provider = provider;
        IInspectable_AddRef( provider );
    }
    if (user_name && *user_name)
        WindowsCreateString( user_name, lstrlenW( user_name ), &impl->user_name );
    if (id && *id)
        WindowsCreateString( id, lstrlenW( id ), &impl->id );

    TRACE( "created WebAccount %p user=%s id=%s state=%u.\n", impl,
           debugstr_w( user_name ), debugstr_w( id ), state );
    return (IInspectable *)impl;
}

IInspectable *create_web_account( void )
{
    return create_web_account_ex( NULL, NULL, NULL, WebAccountState_None );
}

/*
 * WebTokenRequest stand-in, created when an app activates the class.  The
 * request properties are read-only in the projection (the values are set
 * through the creation factory), so they read back empty here; the request
 * still round-trips through the token request APIs.
 */

struct web_token_request
{
    const void *request_vtbl;
    LONG ref;
    __x_ABI_CWindows_CSecurity_CCredentials_CIWebAccountProvider *provider;
    HSTRING scope;
    HSTRING client_id;
};

static inline struct web_token_request *impl_from_request( const void *iface )
{
    return (struct web_token_request *)iface;
}

static HRESULT WINAPI request_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct web_token_request *impl = impl_from_request( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    *out = NULL;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IWebTokenRequest ))
    {
        *out = (void *)impl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }
    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    return E_NOINTERFACE;
}

static ULONG WINAPI request_AddRef( const void *iface )
{
    struct web_token_request *impl = impl_from_request( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI request_Release( const void *iface )
{
    struct web_token_request *impl = impl_from_request( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        if (impl->provider) __x_ABI_CWindows_CSecurity_CCredentials_CIWebAccountProvider_Release( impl->provider );
        if (impl->scope) WindowsDeleteString( impl->scope );
        if (impl->client_id) WindowsDeleteString( impl->client_id );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI request_GetIids( const void *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI request_GetRuntimeClassName( const void *iface, HSTRING *class_name )
{
    return create_class_name( L"Windows.Security.Authentication.Web.Core.WebTokenRequest", class_name );
}

static HRESULT WINAPI request_GetTrustLevel( const void *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI request_get_WebAccountProvider( const void *iface,
                                                      __x_ABI_CWindows_CSecurity_CCredentials_CWebAccountProvider **value )
{
    struct web_token_request *impl = impl_from_request( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = (void *)impl->provider;
    if (*value) __x_ABI_CWindows_CSecurity_CCredentials_CIWebAccountProvider_AddRef( impl->provider );
    return S_OK;
}

static HRESULT WINAPI request_get_Scope( const void *iface, HSTRING *value )
{
    struct web_token_request *impl = impl_from_request( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    if (!impl->scope) return dup_empty_string( value );
    return WindowsDuplicateString( impl->scope, value );
}

static HRESULT WINAPI request_get_ClientId( const void *iface, HSTRING *value )
{
    struct web_token_request *impl = impl_from_request( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    if (!impl->client_id) return dup_empty_string( value );
    return WindowsDuplicateString( impl->client_id, value );
}

static HRESULT WINAPI request_get_PromptType( const void *iface, WebTokenRequestPromptType *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = WebTokenRequestPromptType_Default;
    return S_OK;
}

static HRESULT WINAPI request_get_Properties( const void *iface, IMap_HSTRING_HSTRING **value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = NULL;
    return S_OK;
}

static const void *web_token_request_vtbl[] =
{
    request_QueryInterface,
    request_AddRef,
    request_Release,
    request_GetIids,
    request_GetRuntimeClassName,
    request_GetTrustLevel,
    request_get_WebAccountProvider,
    request_get_Scope,
    request_get_ClientId,
    request_get_PromptType,
    request_get_Properties,
};

IInspectable *create_web_token_request( void )
{
    struct web_token_request *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->request_vtbl = web_token_request_vtbl;
    impl->ref = 1;

    TRACE( "created WebTokenRequest %p.\n", impl );
    return (IInspectable *)impl;
}

/* Join the requested scopes into the single space-separated Scope string the
 * IWebTokenRequest surface carries.  The typed IVectorView<HSTRING> is what
 * the projection hands the factory; there is no separate scopes property. */
static HRESULT web_token_request_scopes_join( IVectorView_HSTRING *scopes, HSTRING *joined )
{
    UINT32 count = 0, size_len = 0, i;
    HRESULT hr;
    WCHAR *buf;
    SIZE_T len = 0;

    if (!joined) return E_POINTER;
    *joined = NULL;
    if (!scopes) return dup_empty_string( joined );

    if (FAILED( hr = IVectorView_HSTRING_get_Size( scopes, &count ) )) return hr;
    if (!count) return dup_empty_string( joined );

    for (i = 0; i < count; i++)
    {
        HSTRING s;
        if (SUCCEEDED( IVectorView_HSTRING_GetAt( scopes, i, &s ) ))
        {
            size_len += WindowsGetStringLen( s );
            if (i) size_len += 1;
        }
    }
    if (!(buf = malloc( (size_len + 1) * sizeof(WCHAR) ))) return E_OUTOFMEMORY;

    for (i = 0; i < count; i++)
    {
        HSTRING s = NULL;
        UINT32 slen;
        const WCHAR *sbuf;
        if (i) buf[len++] = ' ';
        if (FAILED( IVectorView_HSTRING_GetAt( scopes, i, &s ) )) continue;
        slen = WindowsGetStringLen( s );
        sbuf = WindowsGetStringRawBuffer( s, NULL );
        memcpy( buf + len, sbuf, slen * sizeof(WCHAR) );
        len += slen;
    }
    buf[len] = 0;
    hr = WindowsCreateString( buf, (UINT32)len, joined );
    free( buf );
    return hr;
}

IInspectable *create_web_token_request_full( __x_ABI_CWindows_CSecurity_CCredentials_CIWebAccountProvider *provider,
                                             IVectorView_HSTRING *scopes, HSTRING client_id )
{
    struct web_token_request *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->request_vtbl = web_token_request_vtbl;
    impl->ref = 1;
    if (provider)
    {
        impl->provider = provider;
        __x_ABI_CWindows_CSecurity_CCredentials_CIWebAccountProvider_AddRef( provider );
    }
    if (FAILED( web_token_request_scopes_join( scopes, &impl->scope ) )) impl->scope = NULL;
    if (client_id && FAILED( WindowsDuplicateString( client_id, &impl->client_id ) )) impl->client_id = NULL;

    TRACE( "created WebTokenRequest %p provider %p.\n", impl, provider );
    return (IInspectable *)impl;
}

/*
 * IWebTokenRequestFactory: the factory interface CoreRT projections request
 * from RoGetActivationFactory for the parameterized WebTokenRequest
 * constructors (provider / provider+scopes / provider+scopes+clientId).
 * Windows.Security.Authentication.Web.Core has no activatable default
 * constructor, so the projection only ever reaches this module through this
 * interface.
 */

static const GUID IID_IWebTokenRequestFactory_local =
    { 0x6cf2141c, 0x0ff0, 0x4c67, { 0xb8, 0x4f, 0x99, 0xdd, 0xbe, 0x4a, 0x72, 0xc9 } };

typedef struct IWebTokenRequestFactory IWebTokenRequestFactory;
typedef struct IWebTokenRequestFactoryVtbl IWebTokenRequestFactoryVtbl;
struct IWebTokenRequestFactory { const IWebTokenRequestFactoryVtbl *lpVtbl; };
struct IWebTokenRequestFactoryVtbl
{
    HRESULT (WINAPI *QueryInterface)( IWebTokenRequestFactory *This, REFIID iid, void **out );
    ULONG (WINAPI *AddRef)( IWebTokenRequestFactory *This );
    ULONG (WINAPI *Release)( IWebTokenRequestFactory *This );
    HRESULT (WINAPI *GetIids)( IWebTokenRequestFactory *This, ULONG *iid_count, IID **iids );
    HRESULT (WINAPI *GetRuntimeClassName)( IWebTokenRequestFactory *This, HSTRING *class_name );
    HRESULT (WINAPI *GetTrustLevel)( IWebTokenRequestFactory *This, TrustLevel *trust_level );
    HRESULT (WINAPI *CreateInstance)( IWebTokenRequestFactory *This,
            __x_ABI_CWindows_CSecurity_CCredentials_CIWebAccountProvider *provider, IInspectable **request );
    HRESULT (WINAPI *CreateInstanceWithScopes)( IWebTokenRequestFactory *This,
            __x_ABI_CWindows_CSecurity_CCredentials_CIWebAccountProvider *provider, IVectorView_HSTRING *scopes,
            IInspectable **request );
    HRESULT (WINAPI *CreateInstanceWithScopesAndClientId)( IWebTokenRequestFactory *This,
            __x_ABI_CWindows_CSecurity_CCredentials_CIWebAccountProvider *provider, IVectorView_HSTRING *scopes,
            HSTRING client_id, IInspectable **request );
};

struct web_token_request_factory
{
    IActivationFactory IActivationFactory_iface;
    IWebTokenRequestFactory IWebTokenRequestFactory_iface;
    LONG ref;
};

static inline struct web_token_request_factory *token_request_factory_from_activation( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct web_token_request_factory, IActivationFactory_iface );
}
static inline struct web_token_request_factory *token_request_factory_from_iface( IWebTokenRequestFactory *iface )
{
    return CONTAINING_RECORD( iface, struct web_token_request_factory, IWebTokenRequestFactory_iface );
}

static HRESULT WINAPI token_request_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct web_token_request_factory *impl = token_request_factory_from_activation( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    *out = NULL;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &impl->IActivationFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IWebTokenRequestFactory_local ))
    {
        *out = &impl->IWebTokenRequestFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }
    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    return E_NOINTERFACE;
}

static HRESULT WINAPI token_request_factory_iface_QueryInterface( IWebTokenRequestFactory *iface, REFIID iid, void **out )
{
    return token_request_factory_QueryInterface( &token_request_factory_from_iface( iface )->IActivationFactory_iface, iid, out );
}
static ULONG WINAPI token_request_factory_iface_AddRef( IWebTokenRequestFactory *iface )
{
    struct web_token_request_factory *impl = token_request_factory_from_iface( iface );
    return InterlockedIncrement( &impl->ref );
}
static ULONG WINAPI token_request_factory_iface_Release( IWebTokenRequestFactory *iface )
{
    struct web_token_request_factory *impl = token_request_factory_from_iface( iface );
    return InterlockedDecrement( &impl->ref );
}
static ULONG WINAPI token_request_factory_AddRef( IActivationFactory *iface )
{
    struct web_token_request_factory *impl = token_request_factory_from_activation( iface );
    return InterlockedIncrement( &impl->ref );
}
static ULONG WINAPI token_request_factory_Release( IActivationFactory *iface )
{
    struct web_token_request_factory *impl = token_request_factory_from_activation( iface );
    return InterlockedDecrement( &impl->ref );
}
static HRESULT WINAPI token_request_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    if (iid_count) *iid_count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI token_request_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return create_class_name( L"Windows.Security.Authentication.Web.Core.WebTokenRequest", class_name );
}
static HRESULT WINAPI token_request_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI token_request_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    TRACE( "iface %p, instance %p.\n", iface, instance );
    if (!instance) return E_POINTER;
    if (!(*instance = create_web_token_request())) return E_OUTOFMEMORY;
    return S_OK;
}

static HRESULT WINAPI token_request_factory_CreateInstance( IWebTokenRequestFactory *iface,
        __x_ABI_CWindows_CSecurity_CCredentials_CIWebAccountProvider *provider, IInspectable **request )
{
    TRACE( "iface %p, provider %p, request %p.\n", iface, provider, request );
    if (!request) return E_POINTER;
    if (!(*request = create_web_token_request_full( provider, NULL, NULL ))) return E_OUTOFMEMORY;
    return S_OK;
}

static HRESULT WINAPI token_request_factory_CreateInstanceWithScopes( IWebTokenRequestFactory *iface,
        __x_ABI_CWindows_CSecurity_CCredentials_CIWebAccountProvider *provider, IVectorView_HSTRING *scopes,
        IInspectable **request )
{
    TRACE( "iface %p, provider %p, scopes %p, request %p.\n", iface, provider, scopes, request );
    if (!request) return E_POINTER;
    if (!(*request = create_web_token_request_full( provider, scopes, NULL ))) return E_OUTOFMEMORY;
    return S_OK;
}

static HRESULT WINAPI token_request_factory_CreateInstanceWithScopesAndClientId( IWebTokenRequestFactory *iface,
        __x_ABI_CWindows_CSecurity_CCredentials_CIWebAccountProvider *provider, IVectorView_HSTRING *scopes,
        HSTRING client_id, IInspectable **request )
{
    TRACE( "iface %p, provider %p, scopes %p, client_id %s, request %p.\n", iface, provider, scopes,
           debugstr_hstring( client_id ), request );
    if (!request) return E_POINTER;
    if (!(*request = create_web_token_request_full( provider, scopes, client_id ))) return E_OUTOFMEMORY;
    return S_OK;
}

static const struct IActivationFactoryVtbl token_request_activation_vtbl =
{
    token_request_factory_QueryInterface,
    token_request_factory_AddRef,
    token_request_factory_Release,
    token_request_factory_GetIids,
    token_request_factory_GetRuntimeClassName,
    token_request_factory_GetTrustLevel,
    token_request_factory_ActivateInstance,
};

static HRESULT WINAPI token_request_factory_iface_GetIids( IWebTokenRequestFactory *iface, ULONG *iid_count, IID **iids )
{
    return token_request_factory_GetIids( &token_request_factory_from_iface( iface )->IActivationFactory_iface, iid_count, iids );
}
static HRESULT WINAPI token_request_factory_iface_GetRuntimeClassName( IWebTokenRequestFactory *iface, HSTRING *class_name )
{
    return token_request_factory_GetRuntimeClassName( &token_request_factory_from_iface( iface )->IActivationFactory_iface, class_name );
}
static HRESULT WINAPI token_request_factory_iface_GetTrustLevel( IWebTokenRequestFactory *iface, TrustLevel *trust_level )
{
    return token_request_factory_GetTrustLevel( &token_request_factory_from_iface( iface )->IActivationFactory_iface, trust_level );
}

static const IWebTokenRequestFactoryVtbl token_request_factory_vtbl =
{
    token_request_factory_iface_QueryInterface,
    token_request_factory_iface_AddRef,
    token_request_factory_iface_Release,
    token_request_factory_iface_GetIids,
    token_request_factory_iface_GetRuntimeClassName,
    token_request_factory_iface_GetTrustLevel,
    token_request_factory_CreateInstance,
    token_request_factory_CreateInstanceWithScopes,
    token_request_factory_CreateInstanceWithScopesAndClientId,
};

static struct web_token_request_factory web_token_request_factory_obj =
{
    { &token_request_activation_vtbl },
    { &token_request_factory_vtbl },
    1,
};

IActivationFactory *webauthcore_token_request_factory = &web_token_request_factory_obj.IActivationFactory_iface;
