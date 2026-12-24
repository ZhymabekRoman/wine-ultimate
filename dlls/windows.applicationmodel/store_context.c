/* WinRT Windows.Services.Store Context & Product Implementation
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

#include "store_private.h"
#include "wine/winrt_tracker_face.h"

WINE_DEFAULT_DEBUG_CHANNEL(model);

static const GUID IID_IReferenceTrackerManager =
    { 0x3cf184b4, 0x7ccb, 0x4dda, { 0x84, 0x55, 0x7e, 0x39, 0x35, 0xe2, 0x37, 0xf3 } };
static const GUID IID_IReferenceTrackerTarget =
    { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };

/* Instantiated collection IIDs for Store types */
static const GUID IID_IVectorView_StoreImage =
    { 0x7e1ceace, 0x82bd, 0x5db3, { 0x8f, 0x35, 0x9b, 0xf0, 0xc8, 0x8e, 0xf8, 0x39 } };
static const GUID IID_IIterable_StoreImage =
    { 0xb2da6de8, 0xad55, 0x56ce, { 0x87, 0x54, 0x2c, 0x96, 0xf4, 0xfe, 0x1c, 0x2e } };

static const GUID IID_IMapView_StoreProduct =
    { 0x3074efe6, 0x0cd8, 0x5fb7, { 0xae, 0xe3, 0x60, 0xbd, 0xa3, 0xc2, 0xf6, 0x7e } };
static const GUID IID_IIterable_StoreProductKeyValuePair =
    { 0xb9663fb7, 0x1c5f, 0x59a4, { 0x90, 0xc7, 0x36, 0x34, 0xfd, 0xd3, 0xf2, 0xf4 } };
static const GUID IID_IKeyValuePair_StoreProduct =
    { 0x0e89a311, 0x437a, 0x5957, { 0x95, 0x93, 0x8e, 0xd6, 0x45, 0x11, 0x54, 0x5b } };

static const GUID IID_IStoreContextStatics =
    { 0x9c06ee5f, 0x15c0, 0x4e72, { 0x93, 0x30, 0xd6, 0x19, 0x1c, 0xeb, 0xd1, 0x9c } };
static const GUID IID_IStoreContext =
    { 0xac98b6be, 0xf4fd, 0x4912, { 0xba, 0xbd, 0x50, 0x35, 0xe5, 0xe8, 0xbc, 0xab } };
static const GUID IID_IStoreContext2 =
    { 0x18bc54da, 0x7bd9, 0x452c, { 0x91, 0x16, 0x3b, 0xbd, 0x06, 0xff, 0xc6, 0x3a } };

/* --- Genuine WinRT Store Data Models --- */
static const GUID IID_IStorePrice =
    { 0x55ba94c4, 0x15f1, 0x407c, { 0x8f, 0x06, 0x00, 0x63, 0x80, 0xf4, 0xdf, 0x0b } };
static const GUID IID_IStoreImage =
    { 0x081fd248, 0xadb4, 0x4b64, { 0xa9, 0x93, 0x78, 0x47, 0x89, 0x92, 0x6e, 0xd5 } };
static const GUID IID_IStoreProduct =
    { 0x320e2c52, 0xd760, 0x450a, { 0xa4, 0x2b, 0x67, 0xd1, 0xe9, 0x01, 0xac, 0x90 } };
static const GUID IID_IStoreProductQueryResult =
    { 0xd805e6c5, 0xd456, 0x4ff6, { 0x80, 0x49, 0x90, 0x76, 0xd5, 0x16, 0x5f, 0x73 } };
static const GUID IID_IStoreProductPagedQueryResult =
    { 0xc92718c5, 0x4dd5, 0x4869, { 0xa4, 0x62, 0xec, 0xc6, 0x87, 0x2e, 0x43, 0xc5 } };
static const GUID IID_IStoreProductResult =
    { 0xb7674f73, 0x3c87, 0x4ee1, { 0x82, 0x01, 0xf4, 0x28, 0x35, 0x9b, 0xd3, 0xaf } };

static IInspectable *create_uri( const WCHAR *uri_str )
{
    IActivationFactory *af = NULL;
    IUriRuntimeClassFactory *factory = NULL;
    IUriRuntimeClass *uri = NULL;
    HSTRING class_name = NULL, uri_hstr = NULL;
    HRESULT hr;

    if (!uri_str) return NULL;
    if (FAILED( WindowsCreateString( L"Windows.Foundation.Uri", 22, &class_name ) )) return NULL;
    if (FAILED( WindowsCreateString( uri_str, wcslen(uri_str), &uri_hstr ) ))
    {
        WindowsDeleteString( class_name );
        return NULL;
    }

    hr = RoGetActivationFactory( class_name, &IID_IActivationFactory, (void **)&af );
    if (SUCCEEDED(hr) && af)
    {
        hr = IActivationFactory_QueryInterface( af, &IID_IUriRuntimeClassFactory, (void **)&factory );
        if (SUCCEEDED(hr) && factory)
        {
            IUriRuntimeClassFactory_CreateUri( factory, uri_hstr, &uri );
            IUriRuntimeClassFactory_Release( factory );
        }
        IActivationFactory_Release( af );
    }
    WindowsDeleteString( uri_hstr );
    WindowsDeleteString( class_name );
    return (IInspectable *)uri;
}

struct store_price
{
    const void *vtbl;
    struct winrt_obj core;
    HSTRING base_price;
    HSTRING price;
    boolean is_on_sale;
    INT64 sale_end_date;
    HSTRING currency;
    HSTRING recurrence;
};

static void WINAPI store_price_destroy( struct winrt_obj *obj )
{
    struct store_price *impl = CONTAINING_RECORD( obj, struct store_price, core );
    WindowsDeleteString( impl->base_price );
    WindowsDeleteString( impl->price );
    WindowsDeleteString( impl->currency );
    WindowsDeleteString( impl->recurrence );
    free( impl );
}

static const struct winrt_flat_face_entry store_price_faces[] =
{
    { &IID_IStorePrice, offsetof( struct store_price, vtbl ) },
};
static const GUID *const store_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerManager,
    &IID_IReferenceTrackerTarget,
};
static const struct winrt_type store_price_type =
{
    "Windows.Services.Store.StorePrice",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, store_price_destroy,
    store_reject_iids, ARRAY_SIZE( store_reject_iids ),
    store_price_faces, ARRAY_SIZE( store_price_faces ),
};

static inline struct store_price *impl_from_store_price( void *iface )
{
    return (struct store_price *)iface;
}
static HRESULT WINAPI store_price_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct store_price *impl = impl_from_store_price( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI store_price_AddRef( void *iface )
{
    return winrt_obj_addref( &impl_from_store_price( iface )->core );
}
static ULONG WINAPI store_price_Release( void *iface )
{
    return winrt_obj_release( &impl_from_store_price( iface )->core );
}
static HRESULT WINAPI store_price_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &store_price_type, count, iids );
}
static HRESULT WINAPI store_price_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Services.Store.StorePrice";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}
static HRESULT WINAPI store_price_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust; return S_OK;
}
static HRESULT WINAPI store_price_get_FormattedBasePrice( void *iface, HSTRING *value )
{
    struct store_price *impl = impl_from_store_price( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->base_price, value );
}
static HRESULT WINAPI store_price_get_FormattedPrice( void *iface, HSTRING *value )
{
    struct store_price *impl = impl_from_store_price( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->price, value );
}
static HRESULT WINAPI store_price_get_IsOnSale( void *iface, boolean *value )
{
    struct store_price *impl = impl_from_store_price( iface );
    if (!value) return E_POINTER;
    *value = impl->is_on_sale;
    return S_OK;
}
static HRESULT WINAPI store_price_get_SaleEndDate( void *iface, void *value )
{
    struct store_price *impl = impl_from_store_price( iface );
    if (!value) return E_POINTER;
    memcpy( value, &impl->sale_end_date, sizeof(INT64) );
    return S_OK;
}
static HRESULT WINAPI store_price_get_CurrencyCode( void *iface, HSTRING *value )
{
    struct store_price *impl = impl_from_store_price( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->currency, value );
}
static HRESULT WINAPI store_price_get_FormattedRecurrencePrice( void *iface, HSTRING *value )
{
    struct store_price *impl = impl_from_store_price( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->recurrence, value );
}
static const void *store_price_vtbl[] =
{
    store_price_QueryInterface,
    store_price_AddRef,
    store_price_Release,
    store_price_GetIids,
    store_price_GetRuntimeClassName,
    store_price_GetTrustLevel,
    store_price_get_FormattedBasePrice,
    store_price_get_FormattedPrice,
    store_price_get_IsOnSale,
    store_price_get_SaleEndDate,
    store_price_get_CurrencyCode,
    store_price_get_FormattedRecurrencePrice,
};

static struct store_price *store_price_create( const WCHAR *base, const WCHAR *price, const WCHAR *currency )
{
    struct store_price *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->vtbl = store_price_vtbl;
    winrt_obj_init_flat( &impl->core, &store_price_type, &impl->vtbl );
    if (base) WindowsCreateString( base, wcslen(base), &impl->base_price );
    if (price) WindowsCreateString( price, wcslen(price), &impl->price );
    if (currency) WindowsCreateString( currency, wcslen(currency), &impl->currency );
    WindowsCreateString( L"", 0, &impl->recurrence );
    return impl;
}

struct store_image
{
    const void *vtbl;
    struct winrt_obj core;
    IInspectable *uri;
    HSTRING tag;
    UINT32 width;
    UINT32 height;
    HSTRING caption;
};

static void WINAPI store_image_destroy( struct winrt_obj *obj )
{
    struct store_image *impl = CONTAINING_RECORD( obj, struct store_image, core );
    if (impl->uri) IInspectable_Release( impl->uri );
    WindowsDeleteString( impl->tag );
    WindowsDeleteString( impl->caption );
    free( impl );
}

static const struct winrt_flat_face_entry store_image_faces[] =
{
    { &IID_IStoreImage, offsetof( struct store_image, vtbl ) },
};
static const struct winrt_type store_image_type =
{
    "Windows.Services.Store.StoreImage",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, store_image_destroy,
    store_reject_iids, ARRAY_SIZE( store_reject_iids ),
    store_image_faces, ARRAY_SIZE( store_image_faces ),
};

static inline struct store_image *impl_from_store_image( void *iface )
{
    return (struct store_image *)iface;
}
static HRESULT WINAPI store_image_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct store_image *impl = impl_from_store_image( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI store_image_AddRef( void *iface )
{
    return winrt_obj_addref( &impl_from_store_image( iface )->core );
}
static ULONG WINAPI store_image_Release( void *iface )
{
    return winrt_obj_release( &impl_from_store_image( iface )->core );
}
static HRESULT WINAPI store_image_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &store_image_type, count, iids );
}
static HRESULT WINAPI store_image_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Services.Store.StoreImage";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}
static HRESULT WINAPI store_image_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust; return S_OK;
}
static HRESULT WINAPI store_image_get_Uri( void *iface, void **value )
{
    struct store_image *impl = impl_from_store_image( iface );
    if (!value) return E_POINTER;
    *value = impl->uri;
    if (*value) IInspectable_AddRef( impl->uri );
    return S_OK;
}
static HRESULT WINAPI store_image_get_ImagePurposeTag( void *iface, HSTRING *value )
{
    struct store_image *impl = impl_from_store_image( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->tag, value );
}
static HRESULT WINAPI store_image_get_Width( void *iface, UINT32 *value )
{
    struct store_image *impl = impl_from_store_image( iface );
    if (!value) return E_POINTER;
    *value = impl->width;
    return S_OK;
}
static HRESULT WINAPI store_image_get_Height( void *iface, UINT32 *value )
{
    struct store_image *impl = impl_from_store_image( iface );
    if (!value) return E_POINTER;
    *value = impl->height;
    return S_OK;
}
static HRESULT WINAPI store_image_get_Caption( void *iface, HSTRING *value )
{
    struct store_image *impl = impl_from_store_image( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->caption, value );
}
static const void *store_image_vtbl[] =
{
    store_image_QueryInterface,
    store_image_AddRef,
    store_image_Release,
    store_image_GetIids,
    store_image_GetRuntimeClassName,
    store_image_GetTrustLevel,
    store_image_get_Uri,
    store_image_get_ImagePurposeTag,
    store_image_get_Width,
    store_image_get_Height,
    store_image_get_Caption,
};

static struct store_image *store_image_create( const WCHAR *uri_str, const WCHAR *tag, UINT32 w, UINT32 h, const WCHAR *caption )
{
    struct store_image *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->vtbl = store_image_vtbl;
    winrt_obj_init_flat( &impl->core, &store_image_type, &impl->vtbl );
    if (uri_str) impl->uri = create_uri( uri_str );
    if (tag) WindowsCreateString( tag, wcslen(tag), &impl->tag );
    impl->width = w;
    impl->height = h;
    if (caption) WindowsCreateString( caption, wcslen(caption), &impl->caption );
    return impl;
}

struct store_product
{
    const void *vtbl;
    struct winrt_obj core;
    HSTRING store_id;
    HSTRING language;
    HSTRING title;
    HSTRING description;
    HSTRING product_kind;
    boolean has_digital_download;
    boolean is_in_user_collection;
    struct store_price *price;
    HSTRING extended_json_data;
    HSTRING in_app_offer_token;
    IInspectable *images;
    IInspectable *keywords;
    IInspectable *skus;
    IInspectable *videos;
    IInspectable *link_uri;
};

static void WINAPI store_product_destroy( struct winrt_obj *obj )
{
    struct store_product *impl = CONTAINING_RECORD( obj, struct store_product, core );
    WindowsDeleteString( impl->store_id );
    WindowsDeleteString( impl->language );
    WindowsDeleteString( impl->title );
    WindowsDeleteString( impl->description );
    WindowsDeleteString( impl->product_kind );
    WindowsDeleteString( impl->extended_json_data );
    WindowsDeleteString( impl->in_app_offer_token );
    if (impl->price) store_price_Release( &impl->price->vtbl );
    if (impl->images) IInspectable_Release( impl->images );
    if (impl->keywords) IInspectable_Release( impl->keywords );
    if (impl->skus) IInspectable_Release( impl->skus );
    if (impl->videos) IInspectable_Release( impl->videos );
    if (impl->link_uri) IInspectable_Release( impl->link_uri );
    free( impl );
}

static const struct winrt_flat_face_entry store_product_faces[] =
{
    { &IID_IStoreProduct, offsetof( struct store_product, vtbl ) },
};
static const struct winrt_type store_product_type =
{
    "Windows.Services.Store.StoreProduct",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, store_product_destroy,
    store_reject_iids, ARRAY_SIZE( store_reject_iids ),
    store_product_faces, ARRAY_SIZE( store_product_faces ),
};

static inline struct store_product *impl_from_store_product( void *iface )
{
    return (struct store_product *)iface;
}
static HRESULT WINAPI store_product_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI store_product_AddRef( void *iface )
{
    return winrt_obj_addref( &impl_from_store_product( iface )->core );
}
static ULONG WINAPI store_product_Release( void *iface )
{
    return winrt_obj_release( &impl_from_store_product( iface )->core );
}
static HRESULT WINAPI store_product_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &store_product_type, count, iids );
}
static HRESULT WINAPI store_product_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Services.Store.StoreProduct";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}
static HRESULT WINAPI store_product_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust; return S_OK;
}
static HRESULT WINAPI store_product_get_StoreId( void *iface, HSTRING *value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->store_id, value );
}
static HRESULT WINAPI store_product_get_Language( void *iface, HSTRING *value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->language, value );
}
static HRESULT WINAPI store_product_get_Title( void *iface, HSTRING *value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->title, value );
}
static HRESULT WINAPI store_product_get_Description( void *iface, HSTRING *value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->description, value );
}
static HRESULT WINAPI store_product_get_ProductKind( void *iface, HSTRING *value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->product_kind, value );
}
static HRESULT WINAPI store_product_get_HasDigitalDownload( void *iface, boolean *value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    *value = impl->has_digital_download;
    return S_OK;
}
static HRESULT WINAPI store_product_get_Keywords( void *iface, void **value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    *value = impl->keywords;
    if (*value) IInspectable_AddRef( impl->keywords );
    return S_OK;
}
static HRESULT WINAPI store_product_get_Images( void *iface, void **value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    *value = impl->images;
    if (*value) IInspectable_AddRef( impl->images );
    return S_OK;
}
static HRESULT WINAPI store_product_get_Videos( void *iface, void **value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    *value = impl->videos;
    if (*value) IInspectable_AddRef( impl->videos );
    return S_OK;
}
static HRESULT WINAPI store_product_get_Skus( void *iface, void **value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    *value = impl->skus;
    if (*value) IInspectable_AddRef( impl->skus );
    return S_OK;
}
static HRESULT WINAPI store_product_get_IsInUserCollection( void *iface, boolean *value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    *value = impl->is_in_user_collection;
    return S_OK;
}
static HRESULT WINAPI store_product_get_Price( void *iface, void **value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    *value = impl->price;
    if (*value) store_price_AddRef( &impl->price->vtbl );
    return S_OK;
}
static HRESULT WINAPI store_product_get_ExtendedJsonData( void *iface, HSTRING *value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->extended_json_data, value );
}
static HRESULT WINAPI store_product_get_LinkUri( void *iface, void **value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    *value = impl->link_uri;
    if (*value) IInspectable_AddRef( impl->link_uri );
    return S_OK;
}
static HRESULT WINAPI store_product_GetIsAnySkuInstalledAsync( void *iface, void **op )
{
    return store_async_create( NULL, TRUE, TRUE, S_OK, op );
}
static HRESULT WINAPI store_product_RequestPurchaseAsync( void *iface, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_product_RequestPurchaseWithPropertiesAsync( void *iface, void *props, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_product_get_InAppOfferToken( void *iface, HSTRING *value )
{
    struct store_product *impl = impl_from_store_product( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->in_app_offer_token, value );
}
static const void *store_product_vtbl[] =
{
    store_product_QueryInterface,
    store_product_AddRef,
    store_product_Release,
    store_product_GetIids,
    store_product_GetRuntimeClassName,
    store_product_GetTrustLevel,
    store_product_get_StoreId,
    store_product_get_Language,
    store_product_get_Title,
    store_product_get_Description,
    store_product_get_ProductKind,
    store_product_get_HasDigitalDownload,
    store_product_get_Keywords,
    store_product_get_Images,
    store_product_get_Videos,
    store_product_get_Skus,
    store_product_get_IsInUserCollection,
    store_product_get_Price,
    store_product_get_ExtendedJsonData,
    store_product_get_LinkUri,
    store_product_GetIsAnySkuInstalledAsync,
    store_product_RequestPurchaseAsync,
    store_product_RequestPurchaseWithPropertiesAsync,
    store_product_get_InAppOfferToken,
};

static struct store_product *store_product_create( const WCHAR *id, const WCHAR *title, const WCHAR *desc, const WCHAR *kind )
{
    struct store_product *impl = calloc( 1, sizeof(*impl) );
    struct store_image *img;
    IInspectable *images_arr[3];
    struct winrt_vector_view *vv;
    UINT32 img_count = 0;

    if (!impl) return NULL;
    impl->vtbl = store_product_vtbl;
    winrt_obj_init_flat( &impl->core, &store_product_type, &impl->vtbl );

    if (id) WindowsCreateString( id, wcslen(id), &impl->store_id );
    WindowsCreateString( L"en-us", 5, &impl->language );
    if (title) WindowsCreateString( title, wcslen(title), &impl->title );
    if (desc) WindowsCreateString( desc, wcslen(desc), &impl->description );
    if (kind) WindowsCreateString( kind, wcslen(kind), &impl->product_kind );
    WindowsCreateString( L"{}", 2, &impl->extended_json_data );
    WindowsCreateString( L"", 0, &impl->in_app_offer_token );

    impl->has_digital_download = TRUE;
    impl->is_in_user_collection = TRUE;
    impl->price = store_price_create( L"Free", L"Free", L"USD" );
    impl->link_uri = create_uri( L"https://apps.microsoft.com" );

    img = store_image_create( L"ms-appx:///Assets/StoreLogo.png", L"Logo", 150, 150, L"Logo" );
    if (img) images_arr[img_count++] = (IInspectable *)&img->vtbl;
    img = store_image_create( L"ms-appx:///Assets/Square150x150Logo.png", L"Poster", 300, 300, L"Poster" );
    if (img) images_arr[img_count++] = (IInspectable *)&img->vtbl;
    img = store_image_create( L"ms-appx:///Assets/Square44x44Logo.png", L"Icon", 44, 44, L"Icon" );
    if (img) images_arr[img_count++] = (IInspectable *)&img->vtbl;

    vv = store_create_vector_view( images_arr, img_count, &IID_IVectorView_StoreImage, &IID_IIterable_StoreImage );
    impl->images = vv ? (IInspectable *)&vv->vtbl_vector : NULL;
    for (UINT32 i = 0; i < img_count; i++) store_image_Release( images_arr[i] );

    vv = store_create_vector_view( NULL, 0, &IID_IVectorView_HSTRING, &IID_IIterable_HSTRING );
    impl->keywords = vv ? (IInspectable *)&vv->vtbl_vector : NULL;
    vv = store_create_vector_view( NULL, 0, &IID_IVectorView_Object, &IID_IIterable_Object );
    impl->skus = vv ? (IInspectable *)&vv->vtbl_vector : NULL;
    vv = store_create_vector_view( NULL, 0, &IID_IVectorView_Object, &IID_IIterable_Object );
    impl->videos = vv ? (IInspectable *)&vv->vtbl_vector : NULL;

    return impl;
}

struct store_product_query_result
{
    const void *vtbl;
    struct winrt_obj core;
    IInspectable *products;
    HRESULT error_code;
};

static void WINAPI product_query_result_destroy( struct winrt_obj *obj )
{
    struct store_product_query_result *impl = CONTAINING_RECORD( obj, struct store_product_query_result, core );
    if (impl->products) IInspectable_Release( impl->products );
    free( impl );
}

static const struct winrt_flat_face_entry product_query_result_faces[] =
{
    { &IID_IStoreProductQueryResult, offsetof( struct store_product_query_result, vtbl ) },
};
static const struct winrt_type product_query_result_type =
{
    "Windows.Services.Store.StoreProductQueryResult",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, product_query_result_destroy,
    store_reject_iids, ARRAY_SIZE( store_reject_iids ),
    product_query_result_faces, ARRAY_SIZE( product_query_result_faces ),
};

static inline struct store_product_query_result *impl_from_product_query_result( void *iface )
{
    return (struct store_product_query_result *)iface;
}
static HRESULT WINAPI product_query_result_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct store_product_query_result *impl = impl_from_product_query_result( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI product_query_result_AddRef( void *iface )
{
    return winrt_obj_addref( &impl_from_product_query_result( iface )->core );
}
static ULONG WINAPI product_query_result_Release( void *iface )
{
    return winrt_obj_release( &impl_from_product_query_result( iface )->core );
}
static HRESULT WINAPI product_query_result_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &product_query_result_type, count, iids );
}
static HRESULT WINAPI product_query_result_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Services.Store.StoreProductQueryResult";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}
static HRESULT WINAPI product_query_result_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust; return S_OK;
}
static HRESULT WINAPI product_query_result_get_Products( void *iface, void **value )
{
    struct store_product_query_result *impl = impl_from_product_query_result( iface );
    if (!value) return E_POINTER;
    *value = impl->products;
    if (*value) IInspectable_AddRef( impl->products );
    return S_OK;
}
static HRESULT WINAPI product_query_result_get_ExtendedError( void *iface, HRESULT *value )
{
    struct store_product_query_result *impl = impl_from_product_query_result( iface );
    if (!value) return E_POINTER;
    *value = impl->error_code;
    return S_OK;
}
static const void *store_product_query_result_vtbl[] =
{
    product_query_result_QueryInterface,
    product_query_result_AddRef,
    product_query_result_Release,
    product_query_result_GetIids,
    product_query_result_GetRuntimeClassName,
    product_query_result_GetTrustLevel,
    product_query_result_get_Products,
    product_query_result_get_ExtendedError,
};

static struct store_product_query_result *store_product_query_result_create( void *map )
{
    struct store_product_query_result *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->vtbl = store_product_query_result_vtbl;
    winrt_obj_init_flat( &impl->core, &product_query_result_type, &impl->vtbl );
    impl->products = map;
    if (impl->products) IInspectable_AddRef( impl->products );
    impl->error_code = S_OK;
    return impl;
}

struct store_product_paged_query_result
{
    const void *vtbl;
    struct winrt_obj core;
    IInspectable *products;
    boolean has_more_results;
    HRESULT error_code;
};

static void WINAPI product_paged_query_result_destroy( struct winrt_obj *obj )
{
    struct store_product_paged_query_result *impl = CONTAINING_RECORD( obj, struct store_product_paged_query_result, core );
    if (impl->products) IInspectable_Release( impl->products );
    free( impl );
}

static const struct winrt_flat_face_entry product_paged_query_result_faces[] =
{
    { &IID_IStoreProductPagedQueryResult, offsetof( struct store_product_paged_query_result, vtbl ) },
};
static const struct winrt_type product_paged_query_result_type =
{
    "Windows.Services.Store.StoreProductPagedQueryResult",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, product_paged_query_result_destroy,
    store_reject_iids, ARRAY_SIZE( store_reject_iids ),
    product_paged_query_result_faces, ARRAY_SIZE( product_paged_query_result_faces ),
};

static HRESULT WINAPI product_paged_query_result_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &product_paged_query_result_type, count, iids );
}

static inline struct store_product_paged_query_result *impl_from_product_paged_query_result( void *iface )
{
    return (struct store_product_paged_query_result *)iface;
}
static HRESULT WINAPI product_paged_query_result_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct store_product_paged_query_result *impl = impl_from_product_paged_query_result( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI product_paged_query_result_AddRef( void *iface )
{
    return winrt_obj_addref( &impl_from_product_paged_query_result( iface )->core );
}
static ULONG WINAPI product_paged_query_result_Release( void *iface )
{
    return winrt_obj_release( &impl_from_product_paged_query_result( iface )->core );
}
static HRESULT WINAPI product_paged_query_result_GetNextAsync( void *iface, void **op )
{
    struct store_product_paged_query_result *impl = impl_from_product_paged_query_result( iface );
    return store_async_create( impl, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI product_paged_query_result_get_HasMoreResults( void *iface, boolean *val )
{
    struct store_product_paged_query_result *impl = impl_from_product_paged_query_result( iface );
    if (!val) return E_POINTER;
    *val = impl->has_more_results;
    return S_OK;
}
static const void *store_product_paged_query_result_vtbl[] =
{
    product_paged_query_result_QueryInterface,
    product_paged_query_result_AddRef,
    product_paged_query_result_Release,
    product_paged_query_result_GetIids,
    product_query_result_GetRuntimeClassName,
    product_query_result_GetTrustLevel,
    product_query_result_get_Products,
    product_paged_query_result_get_HasMoreResults,
    product_query_result_get_ExtendedError,
    product_paged_query_result_GetNextAsync,
};

static struct store_product_paged_query_result *store_product_paged_query_result_create( void *map )
{
    struct store_product_paged_query_result *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->vtbl = store_product_paged_query_result_vtbl;
    winrt_obj_init_flat( &impl->core, &product_paged_query_result_type, &impl->vtbl );
    impl->products = map;
    if (impl->products) IInspectable_AddRef( impl->products );
    impl->has_more_results = FALSE;
    impl->error_code = S_OK;
    return impl;
}

struct store_product_result
{
    const void *vtbl;
    struct winrt_obj core;
    struct store_product *product;
    HRESULT error_code;
};

static void WINAPI product_result_destroy( struct winrt_obj *obj )
{
    struct store_product_result *impl = CONTAINING_RECORD( obj, struct store_product_result, core );
    if (impl->product) store_product_Release( &impl->product->vtbl );
    free( impl );
}

static const struct winrt_flat_face_entry product_result_faces[] =
{
    { &IID_IStoreProductResult, offsetof( struct store_product_result, vtbl ) },
};
static const struct winrt_type product_result_type =
{
    "Windows.Services.Store.StoreProductResult",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, product_result_destroy,
    store_reject_iids, ARRAY_SIZE( store_reject_iids ),
    product_result_faces, ARRAY_SIZE( product_result_faces ),
};

static inline struct store_product_result *impl_from_product_result( void *iface )
{
    return (struct store_product_result *)iface;
}
static HRESULT WINAPI product_result_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct store_product_result *impl = impl_from_product_result( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI product_result_AddRef( void *iface )
{
    return winrt_obj_addref( &impl_from_product_result( iface )->core );
}
static ULONG WINAPI product_result_Release( void *iface )
{
    return winrt_obj_release( &impl_from_product_result( iface )->core );
}
static HRESULT WINAPI product_result_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &product_result_type, count, iids );
}
static HRESULT WINAPI product_result_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Services.Store.StoreProductResult";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}
static HRESULT WINAPI product_result_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust; return S_OK;
}
static HRESULT WINAPI product_result_get_Product( void *iface, void **value )
{
    struct store_product_result *impl = impl_from_product_result( iface );
    if (!value) return E_POINTER;
    *value = impl->product;
    if (*value) store_product_AddRef( &impl->product->vtbl );
    return S_OK;
}
static HRESULT WINAPI product_result_get_ExtendedError( void *iface, HRESULT *value )
{
    struct store_product_result *impl = impl_from_product_result( iface );
    if (!value) return E_POINTER;
    *value = impl->error_code;
    return S_OK;
}
static const void *store_product_result_vtbl[] =
{
    product_result_QueryInterface,
    product_result_AddRef,
    product_result_Release,
    product_result_GetIids,
    product_result_GetRuntimeClassName,
    product_result_GetTrustLevel,
    product_result_get_Product,
    product_result_get_ExtendedError,
};

static struct store_product_result *store_product_result_create( struct store_product *prod )
{
    struct store_product_result *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->vtbl = store_product_result_vtbl;
    winrt_obj_init_flat( &impl->core, &product_result_type, &impl->vtbl );
    impl->product = prod;
    if (impl->product) store_product_AddRef( &impl->product->vtbl );
    impl->error_code = S_OK;
    return impl;
}

/* --- StoreAppLicense --- */
static HRESULT WINAPI store_app_license_get_IsActive( void *iface, BOOL *value )
{
    if (value) *value = TRUE;
    return S_OK;
}
static HRESULT WINAPI store_app_license_get_IsTrial( void *iface, BOOL *value )
{
    if (value) *value = FALSE;
    return S_OK;
}
static HRESULT WINAPI store_app_license_get_AddOnLicenses( void *iface, void **value )
{
    if (value) *value = store_create_empty_map_view();
    return S_OK;
}
static const void *store_app_license_vtbl[] =
{
    winappsdk_class_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    winappsdk_zero_out,              /* SkuStoreId */
    store_app_license_get_IsActive,  /* IsActive */
    store_app_license_get_IsTrial,   /* IsTrial */
    winappsdk_zero_out,              /* ExpirationDate */
    winappsdk_zero_out,              /* ExtendedJsonData */
    store_app_license_get_AddOnLicenses, /* AddOnLicenses */
    winappsdk_zero_out,              /* TrialTimeRemaining */
    winappsdk_zero_out,              /* IsTrialOwnedByThisUser */
    winappsdk_zero_out,              /* TrialUniqueId */
};
static struct winappsdk_class store_app_license_obj =
{
    store_app_license_vtbl, L"Windows.Services.Store.StoreAppLicense",
};

/* --- StoreContext --- */
static const struct winrt_flat_face_entry store_context_faces[] =
{
    { &IID_IStoreContext, offsetof( struct winappsdk_class, vtbl ) },
    { &IID_IStoreContext2, offsetof( struct winappsdk_class, vtbl ) },
};
static const struct winrt_type store_context_type =
{
    "Windows.Services.Store.StoreContext",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL,
    store_reject_iids, ARRAY_SIZE( store_reject_iids ),
    store_context_faces, ARRAY_SIZE( store_context_faces ),
};

static HRESULT WINAPI store_context_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winappsdk_class *cls = iface;

    TRACE( "StoreContext::QI iid=%s\n", debugstr_guid(iid) );

    if (!out) return E_INVALIDARG;
    return winrt_obj_qi( &cls->core, cls->core.base, iid, out );
}

static HRESULT WINAPI store_ctx_get_User( void *iface, void **value )
{
    if (value) *value = NULL;
    return S_OK;
}
static HRESULT WINAPI store_ctx_add_OfflineLicensesChanged( void *iface, void *h, INT64 *token )
{
    if (token) *token = 1;
    return S_OK;
}
static HRESULT WINAPI store_ctx_remove_OfflineLicensesChanged( void *iface, INT64 token ) { return S_OK; }
static HRESULT WINAPI store_ctx_GetCustomerPurchaseIdAsync( void *iface, HSTRING st, HSTRING pu, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_ctx_GetCustomerCollectionsIdAsync( void *iface, HSTRING st, HSTRING pu, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_ctx_GetAppLicenseAsync( void *iface, void **op )
{
    return store_async_create( &store_app_license_obj, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_ctx_GetStoreProductForCurrentAppAsync( void *iface, void **op )
{
    WCHAR buf[MAX_PATH];
    const WCHAR *pkg_id = L"9WZDNCRFJBMP";
    struct store_product *prod;
    struct store_product_result *res;

    if (package_get_reg_str( L"PackageName", buf, ARRAY_SIZE(buf) ))
        pkg_id = buf;

    prod = store_product_create( pkg_id, L"Microsoft Store", L"Microsoft Store", L"Application" );
    res = store_product_result_create( prod );
    if (prod) store_product_Release( &prod->vtbl );
    return store_async_create( res, FALSE, FALSE, S_OK, op );
}
static void get_app_store_products( const WCHAR *req_id, HSTRING *keys, IInspectable **vals, UINT32 max_count, UINT32 *actual_count )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    WCHAR subkey[512], name[MAX_PATH], family[MAX_PATH], title[MAX_PATH];
    HKEY pkgs_key, key;
    DWORD index = 0, name_len, type, size, framework;
    UINT32 count = 0;
    SIZE_T r;

    if (req_id)
    {
        struct store_product *prod = store_product_create( req_id, req_id, req_id, L"Application" );
        if (prod && count < max_count)
        {
            WindowsCreateString( req_id, wcslen(req_id), &keys[count] );
            vals[count] = (IInspectable *)&prod->vtbl;
            count++;
        }
        *actual_count = count;
        return;
    }

    for (r = 0; r < ARRAY_SIZE(roots) && count < max_count; r++)
    {
        swprintf( subkey, ARRAY_SIZE(subkey), L"%s\\Packages", appmodel_reg_key );
        if (RegOpenKeyExW( roots[r], subkey, 0, KEY_READ, &pkgs_key )) continue;

        index = 0;
        name_len = ARRAY_SIZE(name);
        while (!RegEnumKeyExW( pkgs_key, index++, name, &name_len, NULL, NULL, NULL, NULL ) && count < max_count)
        {
            if (!RegOpenKeyExW( pkgs_key, name, 0, KEY_READ, &key ))
            {
                framework = 0;
                size = sizeof(framework);
                RegQueryValueExW( key, L"Framework", 0, &type, (BYTE *)&framework, &size );

                if (!framework)
                {
                    WCHAR *underscore;
                    const WCHAR *p = name;
                    family[0] = 0;
                    size = sizeof(family);
                    RegQueryValueExW( key, L"PackageFamilyName", 0, &type, (BYTE *)family, &size );

                    if (!wcsncmp( p, L"Microsoft.", 10 )) p += 10;
                    lstrcpynW( title, p, ARRAY_SIZE(title) );
                    underscore = wcschr( title, '_' );
                    if (underscore) *underscore = 0;

                    if (wcslen(title) > 0)
                    {
                        const WCHAR *id_str = family[0] ? family : name;
                        struct store_product *prod = store_product_create( id_str, title, title, L"Application" );
                        if (prod)
                        {
                            WindowsCreateString( id_str, wcslen(id_str), &keys[count] );
                            vals[count] = (IInspectable *)&prod->vtbl;
                            count++;
                        }
                    }
                }
                RegCloseKey( key );
            }
            name_len = ARRAY_SIZE(name);
        }
        RegCloseKey( pkgs_key );
    }

    if (!count)
    {
        WCHAR buf[MAX_PATH], disp[MAX_PATH];
        UINT32 len = ARRAY_SIZE(buf);

        if ((GetCurrentPackageFullName( &len, buf ) == ERROR_SUCCESS && buf[0]) ||
            package_get_reg_str( L"PackageName", buf, ARRAY_SIZE(buf) ))
        {
            const WCHAR *title = (package_get_reg_str( L"DisplayName", disp, ARRAY_SIZE(disp) ) && disp[0]) ? disp : buf;
            struct store_product *prod = store_product_create( buf, title, title, L"Application" );
            if (prod)
            {
                WindowsCreateString( buf, wcslen(buf), &keys[count] );
                vals[count] = (IInspectable *)&prod->vtbl;
                count++;
            }
        }
    }

    *actual_count = count;
}

static HRESULT WINAPI store_ctx_GetStoreProductsAsync( void *iface, void *pk, void *si, void **op )
{
    struct winrt_map_view *map;
    struct store_product_query_result *res;
    HSTRING keys[16];
    IInspectable *vals[16];
    UINT32 count = 0;

    if (si)
    {
        void *iter_unk = NULL;
        void **vtbl = *(void ***)si;
        HRESULT (WINAPI *pFirst)(void *, void **) = (void *)vtbl[6];
        if (SUCCEEDED(pFirst( si, &iter_unk )) && iter_unk)
        {
            void **iter_vtbl = *(void ***)iter_unk;
            HRESULT (WINAPI *pHasCurrent)(void *, boolean *) = (void *)iter_vtbl[7];
            HRESULT (WINAPI *pCurrent)(void *, HSTRING *) = (void *)iter_vtbl[6];
            HRESULT (WINAPI *pMoveNext)(void *, boolean *) = (void *)iter_vtbl[8];
            ULONG (WINAPI *pRelease)(void *) = (void *)iter_vtbl[2];
            boolean has = FALSE;

            if (SUCCEEDED(pHasCurrent( iter_unk, &has )))
            {
                while (has && count < ARRAY_SIZE(keys))
                {
                    HSTRING cur_id = NULL;
                    if (SUCCEEDED(pCurrent( iter_unk, &cur_id )) && cur_id)
                    {
                        const WCHAR *raw_id = WindowsGetStringRawBuffer( cur_id, NULL );
                        UINT32 added = 0;
                        get_app_store_products( raw_id, &keys[count], &vals[count], 1, &added );
                        count += added;
                        WindowsDeleteString( cur_id );
                    }
                    if (FAILED(pMoveNext( iter_unk, &has ))) break;
                }
            }
            pRelease( iter_unk );
        }
    }

    if (!count)
    {
        get_app_store_products( NULL, keys, vals, ARRAY_SIZE(keys), &count );
    }

    map = store_create_map_view( keys, vals, count, &IID_IMapView_StoreProduct, &IID_IIterable_StoreProductKeyValuePair, &IID_IKeyValuePair_StoreProduct );
    for (UINT32 i = 0; i < count; i++)
    {
        WindowsDeleteString( keys[i] );
        IInspectable_Release( vals[i] );
    }

    res = store_product_query_result_create( (void *)map );
    if (map) map_view_Release( &map->vtbl_map );
    return store_async_create( res, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_ctx_GetAssociatedStoreProductsAsync( void *iface, void *pk, void **op )
{
    return store_ctx_GetStoreProductsAsync( iface, pk, NULL, op );
}
static HRESULT WINAPI store_ctx_GetAssociatedStoreProductsWithPagingAsync( void *iface, void *pk, UINT32 m, void **op )
{
    struct winrt_map_view *map;
    struct store_product_paged_query_result *res;
    HSTRING keys[16];
    IInspectable *vals[16];
    UINT32 count = 0;

    get_app_store_products( NULL, keys, vals, ARRAY_SIZE(keys), &count );

    map = store_create_map_view( keys, vals, count, &IID_IMapView_StoreProduct, &IID_IIterable_StoreProductKeyValuePair, &IID_IKeyValuePair_StoreProduct );
    for (UINT32 i = 0; i < count; i++)
    {
        WindowsDeleteString( keys[i] );
        IInspectable_Release( vals[i] );
    }

    res = store_product_paged_query_result_create( (void *)map );
    if (map) map_view_Release( &map->vtbl_map );
    return store_async_create( res, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_ctx_GetUserCollectionAsync( void *iface, void *pk, void **op )
{
    return store_ctx_GetStoreProductsAsync( iface, pk, NULL, op );
}
static HRESULT WINAPI store_ctx_GetUserCollectionWithPagingAsync( void *iface, void *pk, UINT32 m, void **op )
{
    return store_ctx_GetAssociatedStoreProductsWithPagingAsync( iface, pk, m, op );
}
static HRESULT WINAPI store_ctx_ReportConsumableFulfillmentAsync( void *iface, HSTRING id, UINT32 q, GUID t, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_ctx_GetConsumableBalanceRemainingAsync( void *iface, HSTRING id, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_ctx_AcquireStoreLicenseForOptionalPackageAsync( void *iface, void *pkg, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_ctx_RequestPurchaseAsync( void *iface, HSTRING id, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_ctx_RequestPurchaseWithPropertiesAsync( void *iface, HSTRING id, void *props, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static const GUID IID_IVectorView_StorePackageUpdate =
    { 0x971c3ea6, 0x4388, 0x5a38, { 0xae, 0x13, 0x49, 0x29, 0xb6, 0xd6, 0xd7, 0x80 } };
static const GUID IID_IIterable_StorePackageUpdate =
    { 0x6b076c51, 0x849e, 0x5ec5, { 0xae, 0xd5, 0x9b, 0x05, 0x85, 0x59, 0x19, 0x02 } };
static const GUID IID_IIterator_StorePackageUpdate =
    { 0xb75dd77b, 0x87ca, 0x5956, { 0x89, 0x02, 0x84, 0xe9, 0xff, 0xc9, 0x7d, 0x83 } };

static HRESULT WINAPI store_ctx_GetAppAndOptionalStorePackageUpdatesAsync( void *iface, void **op )
{
    struct winrt_vector_view *vv = store_create_vector_view( NULL, 0,
        &IID_IVectorView_StorePackageUpdate, &IID_IIterable_StorePackageUpdate );
    HRESULT hr;
    if (vv) vv->iterator_iid = IID_IIterator_StorePackageUpdate;
    hr = store_async_create( vv, FALSE, FALSE, S_OK, op );
    if (vv) vector_view_Release( &vv->vtbl_vector );
    return hr;
}
static HRESULT WINAPI store_ctx_RequestDownloadStorePackageUpdatesAsync( void *iface, void *upd, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_ctx_RequestDownloadAndInstallStorePackageUpdatesAsync( void *iface, void *upd, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_ctx_RequestDownloadAndInstallStorePackagesAsync( void *iface, void *ids, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_ctx_FindStoreProductForPackageAsync( void *iface, void *pk, void *pkg, void **op )
{
    return store_ctx_GetStoreProductForCurrentAppAsync( iface, op );
}

static const void *store_context_custom_vtbl[] =
{
    store_context_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    store_ctx_get_User,
    store_ctx_add_OfflineLicensesChanged,
    store_ctx_remove_OfflineLicensesChanged,
    store_ctx_GetCustomerPurchaseIdAsync,
    store_ctx_GetCustomerCollectionsIdAsync,
    store_ctx_GetAppLicenseAsync,
    store_ctx_GetStoreProductForCurrentAppAsync,
    store_ctx_GetStoreProductsAsync,
    store_ctx_GetAssociatedStoreProductsAsync,
    store_ctx_GetAssociatedStoreProductsWithPagingAsync,
    store_ctx_GetUserCollectionAsync,
    store_ctx_GetUserCollectionWithPagingAsync,
    store_ctx_ReportConsumableFulfillmentAsync,
    store_ctx_GetConsumableBalanceRemainingAsync,
    store_ctx_AcquireStoreLicenseForOptionalPackageAsync,
    store_ctx_RequestPurchaseAsync,
    store_ctx_RequestPurchaseWithPropertiesAsync,
    store_ctx_GetAppAndOptionalStorePackageUpdatesAsync,
    store_ctx_RequestDownloadStorePackageUpdatesAsync,
    store_ctx_RequestDownloadAndInstallStorePackageUpdatesAsync,
    store_ctx_RequestDownloadAndInstallStorePackagesAsync,
    store_ctx_FindStoreProductForPackageAsync,
};
static struct winappsdk_class store_context_custom_obj =
{
    store_context_custom_vtbl, L"Windows.Services.Store.StoreContext",
};

static HRESULT WINAPI store_context_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winappsdk_factory *factory = iface;

    TRACE( "StoreContextFactory::QI iid=%s\n", debugstr_guid(iid) );

    if (!out) return E_INVALIDARG;
    return winrt_obj_qi( &factory->core, factory->core.base, iid, out );
}
static HRESULT WINAPI store_context_factory_GetDefault( void *iface, void **context )
{
    if (context) *context = &store_context_custom_obj;
    return S_OK;
}
static HRESULT WINAPI store_context_factory_GetForUser( void *iface, void *user, void **context )
{
    if (context) *context = &store_context_custom_obj;
    return S_OK;
}
static const void *store_context_custom_factory_vtbl[] =
{
    store_context_factory_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_factory_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    store_context_factory_GetDefault,
    store_context_factory_GetForUser,
};
struct winappsdk_factory store_context_custom_factory =
{
    store_context_custom_factory_vtbl, &store_context_custom_obj
};

void store_context_object_init( void )
{
    winappsdk_class_object_init( &store_app_license_obj );
    winrt_obj_init_flat_refs( &store_context_custom_obj.core, &store_context_type,
                              &store_context_custom_obj.vtbl, 1 );
    winappsdk_factory_object_init( &store_context_custom_factory );
}
