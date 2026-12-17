/* WinRT Windows.Globalization implementation
 *
 * Copyright 2021 Rémi Bernon for CodeWeavers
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

#include <string.h>

#include "private.h"
#include "objbase.h"

WINE_DEFAULT_DEBUG_CHANNEL(locale);

struct geographic_region
{
    struct winrt_obj core;
    IGeographicRegion IGeographicRegion_iface;
};

static inline struct geographic_region *impl_from_IGeographicRegion( IGeographicRegion *iface )
{
    return CONTAINING_RECORD( iface, struct geographic_region, IGeographicRegion_iface );
}

static const struct winrt_type geographic_region_type;   /* defined at the file tail */

static HRESULT WINAPI geographic_region_QueryInterface( IGeographicRegion *iface, REFIID iid, void **out )
{
    struct geographic_region *impl = impl_from_IGeographicRegion( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI geographic_region_AddRef( IGeographicRegion *iface )
{
    struct geographic_region *impl = impl_from_IGeographicRegion( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p, ref %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI geographic_region_Release( IGeographicRegion *iface )
{
    struct geographic_region *impl = impl_from_IGeographicRegion( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p, ref %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI geographic_region_GetIids( IGeographicRegion *iface, ULONG *iid_count, IID **iids )
{
    IID instance_iids[] =
    {
        IID_IGeographicRegion,
    };
    IID *array = CoTaskMemAlloc( sizeof(instance_iids) );

    TRACE( "iface %p, iid_count %p, iids %p.\n", iface, iid_count, iids );

    if (!array) return E_OUTOFMEMORY;
    memcpy( array, instance_iids, sizeof(instance_iids) );
    *iid_count = ARRAY_SIZE(instance_iids);
    *iids = array;
    return S_OK;
}

static HRESULT WINAPI geographic_region_GetRuntimeClassName( IGeographicRegion *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI geographic_region_GetTrustLevel( IGeographicRegion *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI geographic_region_get_CodeTwoLetter( IGeographicRegion *iface, HSTRING *value )
{
    WCHAR buffer[LOCALE_NAME_MAX_LENGTH];

    TRACE( "iface %p, value %p\n", iface, value );

    if (!GetLocaleInfoEx( LOCALE_NAME_USER_DEFAULT, LOCALE_SISO3166CTRYNAME, buffer, ARRAY_SIZE(buffer) ))
        lstrcpyW( buffer, L"US" );
    return WindowsCreateString( buffer, wcslen( buffer ), value );
}

static HRESULT WINAPI geographic_region_get_Code( IGeographicRegion *iface, HSTRING *value )
{
    return geographic_region_get_CodeTwoLetter( iface, value );
}

static HRESULT WINAPI geographic_region_get_CodeThreeLetter( IGeographicRegion *iface, HSTRING *value )
{
    WCHAR buffer[LOCALE_NAME_MAX_LENGTH];

    TRACE( "iface %p, value %p\n", iface, value );

    if (!GetLocaleInfoEx( LOCALE_NAME_USER_DEFAULT, LOCALE_SISO3166CTRYNAME2, buffer, ARRAY_SIZE(buffer) ))
        lstrcpyW( buffer, L"USA" );
    return WindowsCreateString( buffer, wcslen( buffer ), value );
}

static HRESULT WINAPI geographic_region_get_CodeThreeDigit( IGeographicRegion *iface, HSTRING *value )
{
    WCHAR buffer[LOCALE_NAME_MAX_LENGTH];

    TRACE( "iface %p, value %p\n", iface, value );

    lstrcpyW( buffer, L"840" );
    return WindowsCreateString( buffer, wcslen( buffer ), value );
}

static HRESULT WINAPI geographic_region_get_DisplayName( IGeographicRegion *iface, HSTRING *value )
{
    WCHAR buffer[LOCALE_NAME_MAX_LENGTH];

    TRACE( "iface %p, value %p\n", iface, value );

    if (!GetLocaleInfoEx( LOCALE_NAME_USER_DEFAULT, LOCALE_SENGLISHCOUNTRYNAME, buffer, ARRAY_SIZE(buffer) ))
        lstrcpyW( buffer, L"United States" );
    return WindowsCreateString( buffer, wcslen( buffer ), value );
}

static HRESULT WINAPI geographic_region_get_NativeName( IGeographicRegion *iface, HSTRING *value )
{
    WCHAR buffer[LOCALE_NAME_MAX_LENGTH];

    TRACE( "iface %p, value %p\n", iface, value );

    if (!GetLocaleInfoEx( LOCALE_NAME_USER_DEFAULT, LOCALE_SNATIVECTRYNAME, buffer, ARRAY_SIZE(buffer) ))
        lstrcpyW( buffer, L"United States" );
    return WindowsCreateString( buffer, wcslen( buffer ), value );
}

static HRESULT WINAPI geographic_region_get_CurrenciesInUse( IGeographicRegion *iface, IVectorView_HSTRING **value )
{
    WCHAR currency[LOCALE_NAME_MAX_LENGTH];
    HSTRING str;
    HRESULT hr;

    TRACE( "iface %p, value %p\n", iface, value );

    if (!value) return E_POINTER;
    if (!GetLocaleInfoEx( LOCALE_NAME_USER_DEFAULT, LOCALE_SINTLSYMBOL, currency, ARRAY_SIZE(currency) ))
        lstrcpyW( currency, L"USD" );

    if (FAILED( hr = WindowsCreateString( currency, wcslen( currency ), &str ) )) return hr;
    return hstring_vector_create( &str, 1, value );
}

static const struct IGeographicRegionVtbl geographic_region_vtbl =
{
    geographic_region_QueryInterface,
    geographic_region_AddRef,
    geographic_region_Release,
    /* IInspectable methods */
    geographic_region_GetIids,
    geographic_region_GetRuntimeClassName,
    geographic_region_GetTrustLevel,
    /* IGeographicRegion methods */
    geographic_region_get_Code,
    geographic_region_get_CodeTwoLetter,
    geographic_region_get_CodeThreeLetter,
    geographic_region_get_CodeThreeDigit,
    geographic_region_get_DisplayName,
    geographic_region_get_NativeName,
    geographic_region_get_CurrenciesInUse,
};

struct geographic_region_factory
{
    struct winrt_obj core;
    IActivationFactory IActivationFactory_iface;
    IGeographicRegionFactory IGeographicRegionFactory_iface;
    IGeographicRegion IGeographicRegion_iface;
};

static inline struct geographic_region_factory *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct geographic_region_factory, IActivationFactory_iface );
}

static HRESULT WINAPI activation_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct geographic_region_factory *factory = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    return winrt_obj_qi( &factory->core, iface, iid, out );
}

static ULONG WINAPI activation_factory_AddRef( IActivationFactory *iface )
{
    struct geographic_region_factory *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p, ref %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI activation_factory_Release( IActivationFactory *iface )
{
    struct geographic_region_factory *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p, ref %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI activation_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    IID factory_iids[] =
    {
        IID_IActivationFactory,
        IID_IGeographicRegionFactory,
        IID_IGeographicRegion,
    };
    IID *array = CoTaskMemAlloc( sizeof(factory_iids) );

    TRACE( "iface %p, iid_count %p, iids %p.\n", iface, iid_count, iids );

    if (!array) return E_OUTOFMEMORY;
    memcpy( array, factory_iids, sizeof(factory_iids) );
    *iid_count = ARRAY_SIZE(factory_iids);
    *iids = array;
    return S_OK;
}

static HRESULT WINAPI activation_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.Globalization.GeographicRegion";

    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, class_name );
}

static HRESULT WINAPI activation_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    *trust_level = FullTrust;
    return S_OK;
}

static HRESULT WINAPI activation_factory_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    struct geographic_region *region;

    TRACE( "iface %p, out %p.\n", iface, out );

    if (!(region = calloc( 1, sizeof(*region) ))) return E_OUTOFMEMORY;
    region->IGeographicRegion_iface.lpVtbl = &geographic_region_vtbl;
    winrt_obj_init( &region->core, &geographic_region_type );

    *out = (IInspectable *)&region->IGeographicRegion_iface;
    return S_OK;
}

static const struct IActivationFactoryVtbl activation_factory_vtbl =
{
    activation_factory_QueryInterface,
    activation_factory_AddRef,
    activation_factory_Release,
    /* IInspectable methods */
    activation_factory_GetIids,
    activation_factory_GetRuntimeClassName,
    activation_factory_GetTrustLevel,
    /* IActivationFactory methods */
    activation_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( geographic_region_factory, IGeographicRegionFactory, struct geographic_region_factory, IActivationFactory_iface )

static HRESULT WINAPI geographic_region_factory_CreateGeographicRegion( IGeographicRegionFactory *iface, HSTRING code,
                                                                        IGeographicRegion **value )
{
    FIXME( "iface %p, code %p, value %p stub!\n", iface, code, value );
    return E_NOTIMPL;
}

static const struct IGeographicRegionFactoryVtbl geographic_region_factory_vtbl =
{
    geographic_region_factory_QueryInterface,
    geographic_region_factory_AddRef,
    geographic_region_factory_Release,
    /* IInspectable methods */
    geographic_region_factory_GetIids,
    geographic_region_factory_GetRuntimeClassName,
    geographic_region_factory_GetTrustLevel,
    /* IGeographicRegionFactory methods */
    geographic_region_factory_CreateGeographicRegion,
};

/*
 * Windows aggregates the class default interface (IGeographicRegion) on the
 * factory object: QI for IID_IGeographicRegion on the factory succeeds
 * (CsWinRT probes the factory for the class interfaces). The factory is not an
 * instance; instance method calls fail.
 */
DEFINE_IINSPECTABLE_( activation_factory_def, IGeographicRegion, struct geographic_region_factory,
                      impl_from_IGeographicRegion_factory, IGeographicRegion_iface,
                      &impl->IActivationFactory_iface )

#define GEOGRAPHIC_REGION_FACTORY_STUB( name, proto ) \
    static HRESULT WINAPI activation_factory_def_##name proto { return E_FAIL; }

GEOGRAPHIC_REGION_FACTORY_STUB( get_Code, ( IGeographicRegion *iface, HSTRING *value ) )
GEOGRAPHIC_REGION_FACTORY_STUB( get_CodeTwoLetter, ( IGeographicRegion *iface, HSTRING *value ) )
GEOGRAPHIC_REGION_FACTORY_STUB( get_CodeThreeLetter, ( IGeographicRegion *iface, HSTRING *value ) )
GEOGRAPHIC_REGION_FACTORY_STUB( get_CodeThreeDigit, ( IGeographicRegion *iface, HSTRING *value ) )
GEOGRAPHIC_REGION_FACTORY_STUB( get_DisplayName, ( IGeographicRegion *iface, HSTRING *value ) )
GEOGRAPHIC_REGION_FACTORY_STUB( get_NativeName, ( IGeographicRegion *iface, HSTRING *value ) )
GEOGRAPHIC_REGION_FACTORY_STUB( get_CurrenciesInUse, ( IGeographicRegion *iface, __FIVectorView_1_HSTRING **value ) )

static const struct IGeographicRegionVtbl activation_factory_def_vtbl =
{
    activation_factory_def_QueryInterface,
    activation_factory_def_AddRef,
    activation_factory_def_Release,
    activation_factory_def_GetIids,
    activation_factory_def_GetRuntimeClassName,
    activation_factory_def_GetTrustLevel,
    activation_factory_def_get_Code,
    activation_factory_def_get_CodeTwoLetter,
    activation_factory_def_get_CodeThreeLetter,
    activation_factory_def_get_CodeThreeDigit,
    activation_factory_def_get_DisplayName,
    activation_factory_def_get_NativeName,
    activation_factory_def_get_CurrenciesInUse,
};

static struct geographic_region_factory factory =
{
    { NULL },
    {&activation_factory_vtbl},
    {&geographic_region_factory_vtbl},
    {&activation_factory_def_vtbl},
};

IActivationFactory *geographic_region_factory = &factory.IActivationFactory_iface;

/* Table-driven IID dispatch (wine/winrt_object.h). */
static void WINAPI geographic_region_destroy( struct winrt_obj *obj )
{
    struct geographic_region *impl = CONTAINING_RECORD( obj, struct geographic_region, core );
    free( impl );
}

static const struct winrt_face_entry geographic_region_faces[] =
{
    { &IID_IGeographicRegion, NULL },   /* NULL = the queried face itself (dynamic instance) */
};

static const struct winrt_type geographic_region_type =
{
    "Windows.Globalization.GeographicRegion",
    geographic_region_faces,
    ARRAY_SIZE( geographic_region_faces ),
    WINRT_FLAG_AGILE,
    NULL,               /* activate */
    geographic_region_destroy,
};

static const struct winrt_face_entry geographic_region_factory_faces[] =
{
    { &IID_IActivationFactory, &factory.IActivationFactory_iface },
    { &IID_IGeographicRegionFactory, &factory.IGeographicRegionFactory_iface },
    /* Windows aggregates the class default interface (IGeographicRegion) on
     * the factory object (CsWinRT probes the factory for the class
     * interfaces); the factory is not an instance, instance calls fail. */
    { &IID_IGeographicRegion, &factory.IGeographicRegion_iface },
};

static const struct winrt_type geographic_region_factory_type =
{
    "Windows.Globalization.GeographicRegion (factory)",
    geographic_region_factory_faces,
    ARRAY_SIZE( geographic_region_factory_faces ),
    WINRT_FLAG_AGILE,
    NULL,   /* activate */
    NULL,   /* destroy: static object, never freed */
};

void geographic_region_object_init(void)
{
    winrt_obj_init( &factory.core, &geographic_region_factory_type );
}
