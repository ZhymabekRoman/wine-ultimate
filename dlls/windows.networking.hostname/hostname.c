/* WinRT Windows.Networking.Hostname Hostname Implementation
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

#include <string.h>

#include "private.h"
#include "objbase.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(hostname);

struct hostname_statics
{
    struct winrt_obj core;
    IActivationFactory IActivationFactory_iface;
    IHostNameFactory IHostNameFactory_iface;
    IHostName IHostName_iface;
};

static inline struct hostname_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct hostname_statics, IActivationFactory_iface );
}

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct hostname_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct hostname_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct hostname_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    IID factory_iids[] =
    {
        IID_IActivationFactory,
        IID_IHostNameFactory,
        IID_IHostName,
    };
    IID *array = CoTaskMemAlloc( sizeof(factory_iids) );

    if (!array) return E_OUTOFMEMORY;
    memcpy( array, factory_iids, sizeof(factory_iids) );
    *iid_count = ARRAY_SIZE(factory_iids);
    *iids = array;
    return S_OK;
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_Networking_HostName, lstrlenW( RuntimeClass_Windows_Networking_HostName ), class_name );
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    /* LAW 6: every kernel-served object reports BaseTrust. */
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "iface %p, instance %p stub!\n", iface, instance );
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl factory_vtbl =
{
    factory_QueryInterface,
    factory_AddRef,
    factory_Release,
    /* IInspectable methods */
    factory_GetIids,
    factory_GetRuntimeClassName,
    factory_GetTrustLevel,
    /* IActivationFactory methods */
    factory_ActivateInstance,
};

struct hostname
{
    struct winrt_obj core;
    IHostName IHostName_iface;

    HSTRING raw_name;
};

static inline struct hostname *impl_from_IHostName( IHostName *iface )
{
    return CONTAINING_RECORD( iface, struct hostname, IHostName_iface );
}

static HRESULT WINAPI hostname_QueryInterface( IHostName *iface, REFIID iid, void **out )
{
    struct hostname *impl = impl_from_IHostName( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI hostname_AddRef( IHostName *iface )
{
    struct hostname *impl = impl_from_IHostName( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI hostname_Release( IHostName *iface )
{
    struct hostname *impl = impl_from_IHostName( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI hostname_GetIids( IHostName *iface, ULONG *iid_count, IID **iids )
{
    IID iid_array[] =
    {
        IID_IHostName,
    };
    IID *array = CoTaskMemAlloc( sizeof(iid_array) );

    if (!array) return E_OUTOFMEMORY;
    memcpy( array, iid_array, sizeof(iid_array) );
    *iid_count = ARRAY_SIZE(iid_array);
    *iids = array;
    return S_OK;
}

static HRESULT WINAPI hostname_GetRuntimeClassName( IHostName *iface, HSTRING *class_name )
{
    /* LAW 2: the caller WindowsDeleteString()s the result, so it must be a
     * fresh WindowsCreateString allocation, never a static buffer pointer. */
    return WindowsCreateString( RuntimeClass_Windows_Networking_HostName,
                                lstrlenW( RuntimeClass_Windows_Networking_HostName ), class_name );
}

static HRESULT WINAPI hostname_GetTrustLevel( IHostName *iface, TrustLevel *trust_level )
{
    /* LAW 6: every kernel-served object reports BaseTrust. */
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI hostname_get_IPInformation( IHostName *iface, IIPInformation **value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI hostname_get_RawName( IHostName *iface, HSTRING *value )
{
    struct hostname *impl = impl_from_IHostName( iface );

    TRACE( "iface %p, value %p.\n", iface, value );

    if (!value) return E_INVALIDARG;
    return WindowsDuplicateString( impl->raw_name, value );
}

static HRESULT WINAPI hostname_get_DisplayName( IHostName *iface, HSTRING *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI hostname_get_CanonicalName( IHostName *iface, HSTRING *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI hostname_get_Type( IHostName *iface, HostNameType *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI hostname_IsEqual( IHostName *iface, IHostName *name, boolean *equal )
{
    FIXME( "iface %p, name %p, equal %p stub!\n", iface, name, equal );
    return E_NOTIMPL;
}

static const struct IHostNameVtbl hostname_vtbl =
{
    hostname_QueryInterface,
    hostname_AddRef,
    hostname_Release,
    /* IInspectable methods */
    hostname_GetIids,
    hostname_GetRuntimeClassName,
    hostname_GetTrustLevel,
    /* IHostName methods */
    hostname_get_IPInformation,
    hostname_get_RawName,
    hostname_get_DisplayName,
    hostname_get_CanonicalName,
    hostname_get_Type,
    hostname_IsEqual,
};

DEFINE_IINSPECTABLE( hostname_factory, IHostNameFactory, struct hostname_statics, IActivationFactory_iface )

static const struct winrt_type hostname_type;   /* defined at the file tail */

static HRESULT WINAPI hostname_factory_CreateHostName( IHostNameFactory *iface, HSTRING name, IHostName **value )
{
    struct hostname *impl;
    HRESULT hr;

    TRACE( "iface %p, name %s, value %p\n", iface, debugstr_hstring(name), value );

    if (!value) return E_POINTER;
    if (!name) return E_INVALIDARG;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;

    impl->IHostName_iface.lpVtbl = &hostname_vtbl;
    winrt_obj_init( &impl->core, &hostname_type );
    if (FAILED(hr = WindowsDuplicateString( name, &impl->raw_name )))
    {
        free( impl );
        return hr;
    }

    *value = &impl->IHostName_iface;
    TRACE( "created IHostName %p.\n", *value );
    return S_OK;
}

static const struct IHostNameFactoryVtbl hostname_factory_vtbl =
{
    hostname_factory_QueryInterface,
    hostname_factory_AddRef,
    hostname_factory_Release,
    /* IInspectable methods */
    hostname_factory_GetIids,
    hostname_factory_GetRuntimeClassName,
    hostname_factory_GetTrustLevel,
    /* IHostNameFactory methods */
    hostname_factory_CreateHostName,
};


/* Windows aggregates the class default interface (IHostName) on the factory object;
 * the factory is not an instance: method calls fail. */
DEFINE_IINSPECTABLE_( hn_def, IHostName, struct hostname_statics, impl_from_IHostName_hn_def,
                      IHostName_iface, &impl->IActivationFactory_iface )

static HRESULT WINAPI hn_def_get_IPInformation( IHostName *iface, IIPInformation **value ) { return E_FAIL; }
static HRESULT WINAPI hn_def_get_RawName( IHostName *iface, HSTRING *value ) { return E_FAIL; }
static HRESULT WINAPI hn_def_get_DisplayName( IHostName *iface, HSTRING *value ) { return E_FAIL; }
static HRESULT WINAPI hn_def_get_CanonicalName( IHostName *iface, HSTRING *value ) { return E_FAIL; }
static HRESULT WINAPI hn_def_get_Type( IHostName *iface, HostNameType *value ) { return E_FAIL; }
static HRESULT WINAPI hn_def_IsEqual( IHostName *iface, IHostName *name, boolean *equal ) { return E_FAIL; }

static const struct IHostNameVtbl hn_def_v =
{
    hn_def_QueryInterface,
    hn_def_AddRef,
    hn_def_Release,
    hn_def_GetIids,
    hn_def_GetRuntimeClassName,
    hn_def_GetTrustLevel,
    hn_def_get_IPInformation,
    hn_def_get_RawName,
    hn_def_get_DisplayName,
    hn_def_get_CanonicalName,
    hn_def_get_Type,
    hn_def_IsEqual,
};

static struct hostname_statics hostname_statics =
{
    { NULL },
    {&factory_vtbl},
    {&hostname_factory_vtbl},
    {&hn_def_v},
};

IActivationFactory *hostname_factory = &hostname_statics.IActivationFactory_iface;

/* Table-driven IID dispatch (wine/winrt_object.h). */
static void WINAPI hostname_destroy( struct winrt_obj *obj )
{
    struct hostname *impl = CONTAINING_RECORD( obj, struct hostname, core );
    WindowsDeleteString( impl->raw_name );
    free( impl );
}

static const struct winrt_face_entry hostname_faces[] =
{
    { &IID_IHostName, NULL },   /* NULL = the queried face itself (dynamic instance) */
};

static const struct winrt_type hostname_type =
{
    "Windows.Networking.HostName",
    hostname_faces,
    ARRAY_SIZE( hostname_faces ),
    WINRT_FLAG_AGILE,
    NULL,            /* activate */
    hostname_destroy,
};

static const struct winrt_face_entry hostname_statics_faces[] =
{
    { &IID_IActivationFactory, &hostname_statics.IActivationFactory_iface },
    { &IID_IHostNameFactory, &hostname_statics.IHostNameFactory_iface },
    /* Windows aggregates the class default interface (IHostName) on the factory
     * object (CsWinRT probes the factory for the class interfaces). The factory
     * is not an instance; instance method calls fail. */
    { &IID_IHostName, &hostname_statics.IHostName_iface },
};

static const struct winrt_type hostname_statics_type =
{
    "Windows.Networking.HostName (factory)",
    hostname_statics_faces,
    ARRAY_SIZE( hostname_statics_faces ),
    WINRT_FLAG_AGILE,
    NULL,   /* activate */
    NULL,   /* destroy: static object, never freed */
};

void hostname_object_init(void)
{
    winrt_obj_init( &hostname_statics.core, &hostname_statics_type );
}
