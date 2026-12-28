/* WinRT Windows.UI.Xaml Implementation
 *
 * Copyright (C) 2025 Mohamad Al-Jaf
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

#include "initguid.h"
#include "private.h"
#include "wine/winrt_tracker_face.h"
#include "wine/exception.h"
#include "wine/winrt_tracker_face.h"
#include "uwp_guids.h"
#include "uwp_abi_vtbls.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static inline BOOL main_wstr_equal( const WCHAR *a, const WCHAR *b )
{
    if (!a || !b) return a == b;
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static inline BOOL main_wstr_prefix_equal( const WCHAR *s, const WCHAR *lit, UINT32 len )
{
    if (!s) return FALSE;
    while (len--)
    {
        if (!*s || *s != *lit) return FALSE;
        s++;
        lit++;
    }
    return TRUE;
}

/* Phase A4c: main.c factories/statics/inner event args run through
 * winrt_object.h flat cores.  Objects that historically answered unknown IIDs
 * with E_NOINTERFACE without consulting the combase tracker resolver keep this
 * decline hook so the core's tracker arm stays silent. */
static HRESULT WINAPI main_decline_tracker( struct winrt_obj *obj, REFIID iid, void **out )
{
    (void)obj;
    (void)iid;
    (void)out;
    return E_NOINTERFACE;
}

/* Windows.UI.Xaml.PropertyMetadata */
static const GUID IID_IPropertyMetadata_WinUI =
    { 0xb3644425, 0x9464, 0x5434, { 0xb0, 0xae, 0xaf, 0xf8, 0xd3, 0x15, 0x9f, 0xe1 } };

struct property_metadata
{
    IPropertyMetadata IPropertyMetadata_iface;
    LONG ref;
    IInspectable *default_value;
    IPropertyChangedCallback *callback;
};

static inline struct property_metadata *impl_from_IPropertyMetadata( IPropertyMetadata *iface )
{
    return CONTAINING_RECORD( iface, struct property_metadata, IPropertyMetadata_iface );
}

static HRESULT WINAPI property_metadata_QueryInterface( IPropertyMetadata *iface, REFIID iid, void **out )
{
    struct property_metadata *impl = impl_from_IPropertyMetadata( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IPropertyMetadata ) ||
        IsEqualGUID( iid, &IID_IPropertyMetadata_WinUI ))
    {
        *out = &impl->IPropertyMetadata_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI property_metadata_AddRef( IPropertyMetadata *iface )
{
    struct property_metadata *impl = impl_from_IPropertyMetadata( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p ref %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI property_metadata_Release( IPropertyMetadata *iface )
{
    struct property_metadata *impl = impl_from_IPropertyMetadata( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p ref %lu.\n", iface, ref );
    if (!ref)
    {
        if (impl->default_value) IInspectable_Release( impl->default_value );
        if (impl->callback) IPropertyChangedCallback_Release( impl->callback );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI property_metadata_GetIids( IPropertyMetadata *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI property_metadata_GetRuntimeClassName( IPropertyMetadata *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.PropertyMetadata", 32, name );
}

static HRESULT WINAPI property_metadata_GetTrustLevel( IPropertyMetadata *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI property_metadata_get_DefaultValue( IPropertyMetadata *iface, IInspectable **value )
{
    struct property_metadata *impl = impl_from_IPropertyMetadata( iface );
    TRACE( "iface %p, value %p\n", iface, value );
    if (value)
    {
        *value = impl->default_value;
        if (*value) IInspectable_AddRef( *value );
    }
    return S_OK;
}

static HRESULT WINAPI property_metadata_get_CreateDefaultValueCallback( IPropertyMetadata *iface, ICreateDefaultValueCallback **value )
{
    if (value) *value = NULL;
    return S_OK;
}

static const struct __x_ABI_CWindows_CUI_CXaml_CIPropertyMetadataVtbl property_metadata_vtbl =
{
    property_metadata_QueryInterface,
    property_metadata_AddRef,
    property_metadata_Release,
    property_metadata_GetIids,
    property_metadata_GetRuntimeClassName,
    property_metadata_GetTrustLevel,
    property_metadata_get_DefaultValue,
    property_metadata_get_CreateDefaultValueCallback,
};

static BOOL xaml_is_builtin_pm( const void *pm )
{
    BOOL ok = FALSE;
    if (!pm || (ULONG_PTR)pm < 0x10000) return FALSE;
    __TRY
    {
        ok = (*(const void *const *)pm == &property_metadata_vtbl);
    }
    __EXCEPT_ALL
    {
        ok = FALSE;
    }
    __ENDTRY;
    return ok;
}

IPropertyChangedCallback *xaml_pm_get_callback( IPropertyMetadata *pm )
{
    if (!xaml_is_builtin_pm( pm )) return NULL;
    return impl_from_IPropertyMetadata( pm )->callback;
}

IInspectable *xaml_pm_get_default_value( IPropertyMetadata *pm )
{
    if (!xaml_is_builtin_pm( pm )) return NULL;
    return impl_from_IPropertyMetadata( pm )->default_value;
}

static HRESULT property_metadata_create( IInspectable *default_value, IPropertyChangedCallback *callback, IPropertyMetadata **out )
{
    struct property_metadata *impl;

    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IPropertyMetadata_iface.lpVtbl = &property_metadata_vtbl;
    impl->ref = 1;
    impl->default_value = default_value;
    if (default_value) IInspectable_AddRef( default_value );
    impl->callback = callback;
    if (callback) IPropertyChangedCallback_AddRef( callback );
    *out = &impl->IPropertyMetadata_iface;
    return S_OK;
}

static const GUID IID_IPropertyMetadataFactory_WinUI =
    { 0x9f420906, 0x111a, 0x5465, { 0x91, 0xee, 0xbe, 0xd1, 0x4b, 0x3e, 0x7f, 0xec } };
static const GUID IID_IPropertyMetadataStatics_WinUI =
    { 0x37b8add4, 0x7a4a, 0x5cf7, { 0xa1, 0x74, 0x23, 0x51, 0x82, 0xcd, 0x08, 0x2e } };
static const GUID IID_IDependencyPropertyStatics_WinUI =
    { 0x61ddc651, 0x0383, 0x5d6f, { 0x98, 0xce, 0x5c, 0x04, 0x6a, 0xaa, 0xaa, 0x8f } };

struct factory_rt
{
    const void **vtbl;
    IActivationFactory *outer;
};

struct property_metadata_factory
{
    IActivationFactory IActivationFactory_iface;
    IPropertyMetadataFactory IPropertyMetadataFactory_iface;
    IPropertyMetadataStatics IPropertyMetadataStatics_iface;
    struct factory_rt IReferenceTracker_iface;
    struct winrt_obj core;
};

static struct property_metadata_factory property_metadata_factory_obj;

static inline struct property_metadata_factory *impl_from_pm_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct property_metadata_factory, IActivationFactory_iface );
}


static HRESULT WINAPI factory_rt_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct factory_rt *rt = iface;
    return IActivationFactory_QueryInterface( rt->outer, iid, out );
}
static ULONG WINAPI factory_rt_AddRef( void *iface )
{
    struct factory_rt *rt = iface;
    return IActivationFactory_AddRef( rt->outer );
}
static ULONG WINAPI factory_rt_Release( void *iface )
{
    struct factory_rt *rt = iface;
    return IActivationFactory_Release( rt->outer );
}
static HRESULT WINAPI factory_rt_ok( void *iface ) { return S_OK; }
static HRESULT WINAPI factory_rt_find( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI factory_rt_mgr( void *iface, void **out ) { if (out) *out = NULL; return E_NOTIMPL; }
static const void *factory_rt_vtbl[] =
{
    factory_rt_QueryInterface,
    factory_rt_AddRef,
    factory_rt_Release,
    factory_rt_ok, /* ConnectFromTrackerSource */
    factory_rt_ok, /* DisconnectFromTrackerSource */
    factory_rt_find, /* FindTrackerTargets */
    factory_rt_mgr, /* GetReferenceTrackerManager */
    factory_rt_ok, /* AddRefFromTrackerSource */
    factory_rt_ok, /* ReleaseFromTrackerSource */
    factory_rt_ok, /* PegFromTrackerSource */
};

static const struct winrt_flat_face_entry pm_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct property_metadata_factory, IActivationFactory_iface ) },
    { &IID_IPropertyMetadataFactory, offsetof( struct property_metadata_factory, IPropertyMetadataFactory_iface ) },
    { &IID_IPropertyMetadataFactory_WinUI, offsetof( struct property_metadata_factory, IPropertyMetadataFactory_iface ) },
    { &IID_IPropertyMetadataStatics, offsetof( struct property_metadata_factory, IPropertyMetadataStatics_iface ) },
    { &IID_IPropertyMetadataStatics_WinUI, offsetof( struct property_metadata_factory, IPropertyMetadataStatics_iface ) },
    { &IID_IReferenceTracker_wine, offsetof( struct property_metadata_factory, IReferenceTracker_iface ) },
};
static const struct winrt_type pm_factory_type =
{
    "Windows.UI.Xaml.PropertyMetadata",
    NULL, 0, /* faces unused for flat types */
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, /* activation/destroy remain in the legacy vtbl callbacks */
    NULL, 0, /* tracker decline hook is set after init */
    pm_factory_faces, ARRAY_SIZE( pm_factory_faces ),
};

static struct winrt_obj *pm_factory_core( void *iface )
{
    if (iface == (void *)&property_metadata_factory_obj.IActivationFactory_iface ||
        iface == (void *)&property_metadata_factory_obj.IPropertyMetadataFactory_iface ||
        iface == (void *)&property_metadata_factory_obj.IPropertyMetadataStatics_iface)
        return &property_metadata_factory_obj.core;
    return NULL;
}

static HRESULT WINAPI pm_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct winrt_obj *core = pm_factory_core( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!core)
    {
        if (out) *out = NULL;
        return E_NOINTERFACE;
    }
    return winrt_obj_qi( core, iface, iid, out );
}

static ULONG WINAPI pm_factory_AddRef( IActivationFactory *iface )
{
    struct winrt_obj *core = pm_factory_core( iface );
    ULONG ref = core ? winrt_obj_addref( core ) : 2;
    TRACE( "iface %p ref %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI pm_factory_Release( IActivationFactory *iface )
{
    struct winrt_obj *core = pm_factory_core( iface );
    ULONG ref = core ? winrt_obj_release( core ) : 1;
    TRACE( "iface %p ref %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI pm_factory_GetIids( IActivationFactory *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI pm_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.PropertyMetadata", 32, name );
}

static HRESULT WINAPI pm_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI pm_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    IPropertyMetadata *pm = NULL;
    HRESULT hr = property_metadata_create( NULL, NULL, &pm );
    if (SUCCEEDED(hr)) *instance = (IInspectable *)pm;
    return hr;
}

static const struct IActivationFactoryVtbl pm_factory_vtbl =
{
    pm_factory_QueryInterface,
    pm_factory_AddRef,
    pm_factory_Release,
    pm_factory_GetIids,
    pm_factory_GetRuntimeClassName,
    pm_factory_GetTrustLevel,
    pm_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( pm_metadata_factory, IPropertyMetadataFactory, struct property_metadata_factory, IActivationFactory_iface )

static HRESULT WINAPI pm_metadata_factory_CreateInstanceWithDefaultValue(
    IPropertyMetadataFactory *iface,
    IInspectable *default_value,
    IInspectable *base_interface,
    IInspectable **inner_interface,
    IPropertyMetadata **value )
{
    HRESULT hr = property_metadata_create( default_value, NULL, value );
    if (SUCCEEDED(hr) && inner_interface && value && *value)
    {
        *inner_interface = (IInspectable *)*value;
        IInspectable_AddRef( *inner_interface );
    }
    return hr;
}

static HRESULT WINAPI pm_metadata_factory_CreateInstanceWithDefaultValueAndCallback(
    IPropertyMetadataFactory *iface,
    IInspectable *default_value,
    IPropertyChangedCallback *property_changed_callback,
    IInspectable *base_interface,
    IInspectable **inner_interface,
    IPropertyMetadata **value )
{
    HRESULT hr = property_metadata_create( default_value, property_changed_callback, value );
    if (SUCCEEDED(hr) && inner_interface && value && *value)
    {
        *inner_interface = (IInspectable *)*value;
        IInspectable_AddRef( *inner_interface );
    }
    return hr;
}

static const struct __x_ABI_CWindows_CUI_CXaml_CIPropertyMetadataFactoryVtbl pm_metadata_factory_vtbl =
{
    pm_metadata_factory_QueryInterface,
    pm_metadata_factory_AddRef,
    pm_metadata_factory_Release,
    pm_metadata_factory_GetIids,
    pm_metadata_factory_GetRuntimeClassName,
    pm_metadata_factory_GetTrustLevel,
    pm_metadata_factory_CreateInstanceWithDefaultValue,
    pm_metadata_factory_CreateInstanceWithDefaultValueAndCallback,
};

DEFINE_IINSPECTABLE( pm_metadata_statics, IPropertyMetadataStatics, struct property_metadata_factory, IActivationFactory_iface )

static HRESULT WINAPI pm_metadata_statics_CreateWithDefaultValue(
    IPropertyMetadataStatics *iface,
    IInspectable *default_value,
    IPropertyMetadata **result )
{
    return property_metadata_create( default_value, NULL, result );
}

static HRESULT WINAPI pm_metadata_statics_CreateWithDefaultValueAndCallback(
    IPropertyMetadataStatics *iface,
    IInspectable *default_value,
    IPropertyChangedCallback *property_changed_callback,
    IPropertyMetadata **result )
{
    return property_metadata_create( default_value, property_changed_callback, result );
}

static HRESULT WINAPI pm_metadata_statics_CreateWithFactory(
    IPropertyMetadataStatics *iface,
    ICreateDefaultValueCallback *create_default_value_callback,
    IPropertyMetadata **result )
{
    return property_metadata_create( NULL, NULL, result );
}

static HRESULT WINAPI pm_metadata_statics_CreateWithFactoryAndCallback(
    IPropertyMetadataStatics *iface,
    ICreateDefaultValueCallback *create_default_value_callback,
    IPropertyChangedCallback *property_changed_callback,
    IPropertyMetadata **result )
{
    return property_metadata_create( NULL, property_changed_callback, result );
}

static const struct __x_ABI_CWindows_CUI_CXaml_CIPropertyMetadataStaticsVtbl pm_metadata_statics_vtbl =
{
    pm_metadata_statics_QueryInterface,
    pm_metadata_statics_AddRef,
    pm_metadata_statics_Release,
    pm_metadata_statics_GetIids,
    pm_metadata_statics_GetRuntimeClassName,
    pm_metadata_statics_GetTrustLevel,
    pm_metadata_statics_CreateWithDefaultValue,
    pm_metadata_statics_CreateWithDefaultValueAndCallback,
    pm_metadata_statics_CreateWithFactory,
    pm_metadata_statics_CreateWithFactoryAndCallback,
};

static struct property_metadata_factory property_metadata_factory_obj =
{
    {&pm_factory_vtbl},
    {&pm_metadata_factory_vtbl},
    {&pm_metadata_statics_vtbl},
    {factory_rt_vtbl, &property_metadata_factory_obj.IActivationFactory_iface},
};
IActivationFactory *property_metadata_factory = &property_metadata_factory_obj.IActivationFactory_iface;

/* Windows.UI.Xaml.DependencyProperty */
struct dependency_property
{
    IDependencyProperty IDependencyProperty_iface;
    LONG ref;
    IPropertyMetadata *metadata;
    int dp_id;
    WCHAR name[64];
};

static const GUID IID_IDependencyProperty_WinUI =
    { 0x960eab49, 0x9672, 0x58a0, { 0x99, 0x5b, 0x3a, 0x42, 0xe5, 0xea, 0x62, 0x78 } };

static inline struct dependency_property *impl_from_IDependencyProperty( IDependencyProperty *iface )
{
    return CONTAINING_RECORD( iface, struct dependency_property, IDependencyProperty_iface );
}

static HRESULT WINAPI dep_prop_QueryInterface( IDependencyProperty *iface, REFIID iid, void **out )
{
    static const GUID IID_IRoutedEvent_UWP =
        { 0xa6b25818, 0x43c1, 0x4c70, { 0x86, 0x5c, 0x7b, 0xdd, 0x5a, 0x32, 0xe3, 0x27 } };
    struct dependency_property *impl = impl_from_IDependencyProperty( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IDependencyProperty ) ||
        IsEqualGUID( iid, &IID_IDependencyProperty_WinUI ) ||
        IsEqualGUID( iid, &IID_IRoutedEvent_UWP ))
    {
        *out = &impl->IDependencyProperty_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI dep_prop_AddRef( IDependencyProperty *iface )
{
    struct dependency_property *impl = impl_from_IDependencyProperty( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p ref %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI dep_prop_Release( IDependencyProperty *iface )
{
    struct dependency_property *impl = impl_from_IDependencyProperty( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p ref %lu.\n", iface, ref );
    if (!ref)
    {
        if (impl->metadata) IPropertyMetadata_Release( impl->metadata );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI dep_prop_GetIids( IDependencyProperty *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI dep_prop_GetRuntimeClassName( IDependencyProperty *iface, HSTRING *name )
{
    return WindowsCreateString( L"Microsoft.UI.Xaml.DependencyProperty", 36, name );
}

static HRESULT WINAPI dep_prop_GetTrustLevel( IDependencyProperty *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI dep_prop_GetMetadata( IDependencyProperty *iface, TypeName type, IPropertyMetadata **result )
{
    struct dependency_property *impl = impl_from_IDependencyProperty( iface );
    TRACE( "iface %p, result %p\n", iface, result );
    if (result)
    {
        *result = impl->metadata;
        if (*result) IPropertyMetadata_AddRef( *result );
    }
    return S_OK;
}

static const struct __x_ABI_CWindows_CUI_CXaml_CIDependencyPropertyVtbl dep_prop_vtbl =
{
    dep_prop_QueryInterface,
    dep_prop_AddRef,
    dep_prop_Release,
    dep_prop_GetIids,
    dep_prop_GetRuntimeClassName,
    dep_prop_GetTrustLevel,
    dep_prop_GetMetadata,
};

BOOL xaml_is_builtin_dp( const void *dp )
{
    BOOL ok = FALSE;
    if (!dp || (ULONG_PTR)dp < 0x10000) return FALSE;
    __TRY
    {
        ok = (*(const void *const *)dp == &dep_prop_vtbl);
    }
    __EXCEPT_ALL
    {
        ok = FALSE;
    }
    __ENDTRY;
    return ok;
}

const WCHAR *xaml_dp_get_name( const void *dp )
{
    if (!xaml_is_builtin_dp( dp )) return L"";
    return impl_from_IDependencyProperty( (IDependencyProperty *)dp )->name;
}

int xaml_dp_get_id( const void *dp )
{
    if (!xaml_is_builtin_dp( dp )) return 0;
    return impl_from_IDependencyProperty( (IDependencyProperty *)dp )->dp_id;
}

void xaml_dp_addref( void *dp )
{
    if (xaml_is_builtin_dp( dp ))
        IUnknown_AddRef( (IUnknown *)dp );
}

void xaml_dp_release( void *dp )
{
    if (xaml_is_builtin_dp( dp ))
        IUnknown_Release( (IUnknown *)dp );
}

void xaml_dp_set_name( void *dp, const WCHAR *name )
{
    struct dependency_property *impl;
    if (!xaml_is_builtin_dp( dp ) || !name) return;
    impl = impl_from_IDependencyProperty( (IDependencyProperty *)dp );
    lstrcpynW( impl->name, name, ARRAY_SIZE(impl->name) );
    impl->dp_id = uwp_dp_name_id( impl->name );
}

IPropertyMetadata *xaml_dp_get_metadata( const void *dp )
{
    if (!xaml_is_builtin_dp( dp )) return NULL;
    return impl_from_IDependencyProperty( (IDependencyProperty *)dp )->metadata;
}

HRESULT dependency_property_create( IPropertyMetadata *metadata, IDependencyProperty **out )
{
    struct dependency_property *impl;

    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IDependencyProperty_iface.lpVtbl = &dep_prop_vtbl;
    impl->ref = 1;
    impl->metadata = metadata;
    if (metadata) IPropertyMetadata_AddRef( metadata );
    *out = &impl->IDependencyProperty_iface;
    return S_OK;
}

struct dependency_property_factory
{
    IActivationFactory IActivationFactory_iface;
    IDependencyPropertyStatics IDependencyPropertyStatics_iface;
    struct factory_rt IReferenceTracker_iface;
    struct winrt_obj core;
};

static struct dependency_property_factory dependency_property_factory_obj;

static inline struct dependency_property_factory *impl_from_dp_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct dependency_property_factory, IActivationFactory_iface );
}

static const struct winrt_flat_face_entry dp_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct dependency_property_factory, IActivationFactory_iface ) },
    { &IID_IDependencyPropertyStatics, offsetof( struct dependency_property_factory, IDependencyPropertyStatics_iface ) },
    { &IID_IDependencyPropertyStatics_WinUI, offsetof( struct dependency_property_factory, IDependencyPropertyStatics_iface ) },
    { &IID_IReferenceTracker_wine, offsetof( struct dependency_property_factory, IReferenceTracker_iface ) },
};
static const struct winrt_type dp_factory_type =
{
    "Microsoft.UI.Xaml.DependencyProperty",
    NULL, 0, /* faces unused for flat types */
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, /* activation/destroy remain in the legacy vtbl callbacks */
    NULL, 0, /* tracker decline hook is set after init */
    dp_factory_faces, ARRAY_SIZE( dp_factory_faces ),
};

static struct winrt_obj *dp_factory_core( void *iface )
{
    if (iface == (void *)&dependency_property_factory_obj.IActivationFactory_iface ||
        iface == (void *)&dependency_property_factory_obj.IDependencyPropertyStatics_iface)
        return &dependency_property_factory_obj.core;
    return NULL;
}

static HRESULT WINAPI dp_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct winrt_obj *core = dp_factory_core( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!core)
    {
        if (out) *out = NULL;
        return E_NOINTERFACE;
    }
    return winrt_obj_qi( core, iface, iid, out );
}

static ULONG WINAPI dp_factory_AddRef( IActivationFactory *iface )
{
    struct winrt_obj *core = dp_factory_core( iface );
    return core ? winrt_obj_addref( core ) : 2;
}

static ULONG WINAPI dp_factory_Release( IActivationFactory *iface )
{
    struct winrt_obj *core = dp_factory_core( iface );
    return core ? winrt_obj_release( core ) : 1;
}

static HRESULT WINAPI dp_factory_GetIids( IActivationFactory *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI dp_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    return WindowsCreateString( L"Microsoft.UI.Xaml.DependencyProperty", 36, name );
}

static HRESULT WINAPI dp_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI dp_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl dp_factory_vtbl =
{
    dp_factory_QueryInterface,
    dp_factory_AddRef,
    dp_factory_Release,
    dp_factory_GetIids,
    dp_factory_GetRuntimeClassName,
    dp_factory_GetTrustLevel,
    dp_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( dp_statics, IDependencyPropertyStatics, struct dependency_property_factory, IActivationFactory_iface )

static HRESULT WINAPI dp_statics_get_UnsetValue( IDependencyPropertyStatics *iface, IInspectable **value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (value) *value = NULL;
    return S_OK;
}

enum dp_primitive_kind
{
    DP_PRIM_NONE = 0,
    DP_PRIM_BOOL,
    DP_PRIM_INT32,
    DP_PRIM_UINT32,
    DP_PRIM_INT64,
    DP_PRIM_UINT64,
    DP_PRIM_SINGLE,
    DP_PRIM_DOUBLE,
};

static enum dp_primitive_kind dp_primitive_kind_lookup( const WCHAR *tname )
{
    if (!tname || !tname[0]) return DP_PRIM_NONE;
    switch (tname[0])
    {
    case L'B':
        if (main_wstr_equal( tname, L"Boolean" )) return DP_PRIM_BOOL;
        break;
    case L'I':
        if (main_wstr_equal( tname, L"Int32" )) return DP_PRIM_INT32;
        if (main_wstr_equal( tname, L"Int64" )) return DP_PRIM_INT64;
        break;
    case L'U':
        if (main_wstr_equal( tname, L"UInt32" )) return DP_PRIM_UINT32;
        if (main_wstr_equal( tname, L"UInt64" )) return DP_PRIM_UINT64;
        break;
    case L'S':
        if (main_wstr_equal( tname, L"Single" )) return DP_PRIM_SINGLE;
        break;
    case L'D':
        if (main_wstr_equal( tname, L"Double" )) return DP_PRIM_DOUBLE;
        break;
    default:
        break;
    }
    return DP_PRIM_NONE;
}

static IInspectable *dp_create_primitive_default( HSTRING type_name )
{
    static const GUID IID_IPropertyValueStatics_local =
        { 0x629bdbc8, 0xd932, 0x4ff4, { 0x96, 0xb9, 0x8d, 0x96, 0xc5, 0xc1, 0xe8, 0x58 } };
    const WCHAR *tname;
    enum dp_primitive_kind kind;
    HSTRING hcls = NULL;
    void *pvs = NULL;
    IInspectable *ret = NULL;

    if ((ULONG_PTR)type_name < 0x10000) return NULL;
    tname = WindowsGetStringRawBuffer( type_name, NULL );
    if (!tname || !tname[0]) return NULL;
    kind = dp_primitive_kind_lookup( tname );
    if (kind == DP_PRIM_NONE) return NULL;

    if (SUCCEEDED(WindowsCreateString( L"Windows.Foundation.PropertyValue", 32, &hcls )) && hcls)
    {
        if (SUCCEEDED(RoGetActivationFactory( hcls, &IID_IPropertyValueStatics_local, &pvs )) && pvs)
        {
            const struct abi_property_value_statics *apv = (const struct abi_property_value_statics *)pvs;
            switch (kind)
            {
            case DP_PRIM_BOOL:   apv->lpVtbl->CreateBoolean( pvs, FALSE, &ret ); break;
            case DP_PRIM_INT32:  apv->lpVtbl->CreateInt32( pvs, 0, &ret ); break;
            case DP_PRIM_UINT32: apv->lpVtbl->CreateUInt32( pvs, 0, &ret ); break;
            case DP_PRIM_INT64:  apv->lpVtbl->CreateInt64( pvs, 0, &ret ); break;
            case DP_PRIM_UINT64: apv->lpVtbl->CreateUInt64( pvs, 0, &ret ); break;
            case DP_PRIM_SINGLE: apv->lpVtbl->CreateSingle( pvs, 0.0f, &ret ); break;
            case DP_PRIM_DOUBLE: apv->lpVtbl->CreateDouble( pvs, 0.0, &ret ); break;
            default: break;
            }
            IUnknown_Release( (IUnknown *)pvs );
        }
        WindowsDeleteString( hcls );
    }
    return ret;
}

static HRESULT dp_register_common( HSTRING name, TypeName property_type,
                                   IPropertyMetadata *type_metadata, IDependencyProperty **result )
{
    IPropertyMetadata *synth_meta = NULL;
    IInspectable *prim_def = NULL;
    HRESULT hr;

    if (!type_metadata)
    {
        if ((prim_def = dp_create_primitive_default( property_type.Name )))
        {
            if (SUCCEEDED(property_metadata_create( prim_def, NULL, &synth_meta )))
                type_metadata = synth_meta;
            IInspectable_Release( prim_def );
        }
    }
    else if (type_metadata->lpVtbl == &property_metadata_vtbl)
    {
        struct property_metadata *pm = impl_from_IPropertyMetadata( type_metadata );
        if (!pm->default_value && (prim_def = dp_create_primitive_default( property_type.Name )))
            pm->default_value = prim_def; /* transfers ref */
    }

    hr = dependency_property_create( type_metadata, result );
    if (synth_meta) IPropertyMetadata_Release( synth_meta );
    if (SUCCEEDED(hr) && result && *result && (ULONG_PTR)name >= 0x10000)
    {
        const WCHAR *raw = WindowsGetStringRawBuffer( name, NULL );
        if (raw) lstrcpynW( impl_from_IDependencyProperty( *result )->name, raw, 64 );
    }
    return hr;
}

static HRESULT WINAPI dp_statics_Register(
    IDependencyPropertyStatics *iface,
    HSTRING name,
    TypeName property_type,
    TypeName owner_type,
    IPropertyMetadata *type_metadata,
    IDependencyProperty **result )
{
    TRACE( "iface %p, name %s, type %s, metadata %p, result %p\n",
           iface, debugstr_hstring( name ), debugstr_hstring( property_type.Name ), type_metadata, result );
    return dp_register_common( name, property_type, type_metadata, result );
}

static HRESULT WINAPI dp_statics_RegisterAttached(
    IDependencyPropertyStatics *iface,
    HSTRING name,
    TypeName property_type,
    TypeName owner_type,
    IPropertyMetadata *default_metadata,
    IDependencyProperty **result )
{
    TRACE( "iface %p, name %s, type %s, metadata %p, result %p\n",
           iface, debugstr_hstring( name ), debugstr_hstring( property_type.Name ), default_metadata, result );
    return dp_register_common( name, property_type, default_metadata, result );
}

static const struct __x_ABI_CWindows_CUI_CXaml_CIDependencyPropertyStaticsVtbl dp_statics_vtbl =
{
    dp_statics_QueryInterface,
    dp_statics_AddRef,
    dp_statics_Release,
    dp_statics_GetIids,
    dp_statics_GetRuntimeClassName,
    dp_statics_GetTrustLevel,
    dp_statics_get_UnsetValue,
    dp_statics_Register,
    dp_statics_RegisterAttached,
};

static struct dependency_property_factory dependency_property_factory_obj =
{
    {&dp_factory_vtbl},
    {&dp_statics_vtbl},
    {factory_rt_vtbl, &dependency_property_factory_obj.IActivationFactory_iface},
};
IActivationFactory *dependency_property_factory = &dependency_property_factory_obj.IActivationFactory_iface;

/* Microsoft.UI.Xaml.Data.CollectionViewSource / Windows.UI.Xaml.Data.CollectionViewSource */
static const GUID IID_ICollectionViewSource =
    { 0xa45e3b3a, 0xf31e, 0x5bbb, { 0x8a, 0x7c, 0x70, 0xcf, 0x5c, 0x64, 0xbc, 0x3f } };
static const GUID IID_ICollectionViewSourceStatics =
    { 0xe282f10f, 0xd4b1, 0x5769, { 0x8a, 0x11, 0x30, 0xf7, 0x39, 0xe6, 0x11, 0x3b } };

struct collection_view_source
{
    IInspectable IInspectable_iface;
    LONG ref;
    IInspectable *source;
};

static HRESULT WINAPI cvs_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct collection_view_source *impl = (struct collection_view_source *)iface;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_ICollectionViewSource ) ||
        IsEqualGUID( iid, &IID_IDependencyObject_WinUI ))
    {
        *out = iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    FIXME( "%s not implemented\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI cvs_AddRef( IInspectable *iface )
{
    struct collection_view_source *impl = (struct collection_view_source *)iface;
    return InterlockedIncrement( &impl->ref );
}
static ULONG WINAPI cvs_Release( IInspectable *iface )
{
    struct collection_view_source *impl = (struct collection_view_source *)iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        if (impl->source) IInspectable_Release( impl->source );
        free( impl );
    }
    return ref;
}
static HRESULT WINAPI cvs_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI cvs_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return WindowsCreateString( L"Microsoft.UI.Xaml.Data.CollectionViewSource", 42, name );
}
static HRESULT WINAPI cvs_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI cvs_get_Source( void *iface, void **value )
{
    struct collection_view_source *impl = (struct collection_view_source *)iface;
    if (!value) return E_POINTER;
    *value = impl->source;
    if (impl->source) IInspectable_AddRef( impl->source );
    return S_OK;
}
static HRESULT WINAPI cvs_set_Source( void *iface, void *value )
{
    struct collection_view_source *impl = (struct collection_view_source *)iface;
    if (impl->source) IInspectable_Release( impl->source );
    impl->source = (IInspectable *)value;
    if (impl->source) IInspectable_AddRef( impl->source );
    return S_OK;
}
static HRESULT WINAPI cvs_stub_zero( void *iface, void *a2, void *a3 )
{
    if (a3) *(void **)a3 = NULL;
    else if (a2) *(void **)a2 = NULL;
    return S_OK;
}
static HRESULT WINAPI cvs_stub_ok( void *iface )
{
    return S_OK;
}

static const void *cvs_vtbl[] =
{
    cvs_QueryInterface,           /* 0 */
    cvs_AddRef,                   /* 1 */
    cvs_Release,                  /* 2 */
    cvs_GetIids,                  /* 3 */
    cvs_GetRuntimeClassName,      /* 4 */
    cvs_GetTrustLevel,            /* 5 */
    cvs_get_Source,               /* 6: get_Source */
    cvs_set_Source,               /* 7: set_Source */
    cvs_stub_zero,                /* 8: get_View */
    cvs_stub_zero,                /* 9: get_IsSourceGrouped */
    cvs_stub_ok,                  /* 10: set_IsSourceGrouped */
    cvs_stub_zero,                /* 11: get_ItemsPath */
    cvs_stub_ok,                  /* 12: set_ItemsPath */
    cvs_stub_zero, cvs_stub_zero, cvs_stub_zero, cvs_stub_zero, /* 13..16 */
    cvs_stub_zero, cvs_stub_zero, cvs_stub_zero, cvs_stub_zero, /* 17..20 */
};

/* CollectionViewSource factory */
struct cvs_factory_s
{
    IActivationFactory factory_iface;
    IActivationFactory statics_iface;
    struct winrt_obj core;
};
static struct cvs_factory_s cvs_factory_obj;

static const struct winrt_flat_face_entry cvs_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct cvs_factory_s, factory_iface ) },
    { &IID_ICollectionViewSourceStatics, offsetof( struct cvs_factory_s, statics_iface ) },
};
static const struct winrt_type cvs_factory_type =
{
    "Microsoft.UI.Xaml.Data.CollectionViewSource",
    NULL, 0, /* faces unused for flat types */
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL,
    NULL, 0,
    cvs_factory_faces, ARRAY_SIZE( cvs_factory_faces ),
};

static struct winrt_obj *cvs_factory_core( void *iface )
{
    if (iface == (void *)&cvs_factory_obj.factory_iface ||
        iface == (void *)&cvs_factory_obj.statics_iface)
        return &cvs_factory_obj.core;
    return NULL;
}

static HRESULT WINAPI cvs_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct winrt_obj *core = cvs_factory_core( iface );
    if (!core)
    {
        if (out) *out = NULL;
        return E_NOINTERFACE;
    }
    return winrt_obj_qi( core, iface, iid, out );
}
static ULONG WINAPI cvs_factory_AddRef( IActivationFactory *iface )
{
    struct winrt_obj *core = cvs_factory_core( iface );
    return core ? winrt_obj_addref( core ) : 2;
}
static ULONG WINAPI cvs_factory_Release( IActivationFactory *iface )
{
    struct winrt_obj *core = cvs_factory_core( iface );
    return core ? winrt_obj_release( core ) : 1;
}
static HRESULT WINAPI cvs_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    struct collection_view_source *obj;
    if (!instance) return E_POINTER;
    if (!(obj = calloc( 1, sizeof(*obj) ))) return E_OUTOFMEMORY;
    obj->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)cvs_vtbl;
    obj->ref = 1;
    *instance = &obj->IInspectable_iface;
    return S_OK;
}

static const struct IActivationFactoryVtbl cvs_factory_vtbl =
{
    cvs_factory_QueryInterface,
    cvs_factory_AddRef,
    cvs_factory_Release,
    (void *)cvs_GetIids,
    (void *)cvs_GetRuntimeClassName,
    (void *)cvs_GetTrustLevel,
    cvs_factory_ActivateInstance,
};

static const void *cvs_statics_vtbl[] =
{
    cvs_factory_QueryInterface,
    cvs_factory_AddRef,
    cvs_factory_Release,
    cvs_GetIids,
    cvs_GetRuntimeClassName,
    cvs_GetTrustLevel,
    cvs_stub_zero, /* 6: get_SourceProperty */
    cvs_stub_zero, /* 7: get_ViewProperty */
    cvs_stub_zero, /* 8: get_IsSourceGroupedProperty */
    cvs_stub_zero, /* 9: get_ItemsPathProperty */
};

static struct cvs_factory_s cvs_factory_obj =
{
    {&cvs_factory_vtbl},
    {(const struct IActivationFactoryVtbl *)cvs_statics_vtbl},
    /* core initialized in main_factory_objects_init() */
};
IActivationFactory *collection_view_source_factory = &cvs_factory_obj.factory_iface;

/* Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider */
struct meta_provider_s
{
    const void *vtbl;
    struct winrt_obj core;
};
static struct meta_provider_s meta_provider_obj;

static const struct winrt_flat_face_entry meta_provider_faces[] =
{
    { &IID_IXamlMetadataProvider_WinUI, offsetof( struct meta_provider_s, vtbl ) },
    { &IID_IXamlMetadataProvider_UWP, offsetof( struct meta_provider_s, vtbl ) },
};
static const struct winrt_type meta_provider_type =
{
    "Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider",
    NULL, 0, /* faces unused for flat types */
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL,
    NULL, 0,
    meta_provider_faces, ARRAY_SIZE( meta_provider_faces ),
};

static struct winrt_obj *meta_provider_core( void *iface )
{
    if (iface == (void *)&meta_provider_obj.vtbl)
        return &meta_provider_obj.core;
    return NULL;
}

static HRESULT WINAPI meta_provider_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winrt_obj *core = meta_provider_core( iface );
    if (!core)
    {
        if (out) *out = NULL;
        return E_NOINTERFACE;
    }
    return winrt_obj_qi( core, iface, iid, out );
}
static ULONG WINAPI meta_provider_AddRef( void *iface )
{
    struct winrt_obj *core = meta_provider_core( iface );
    return core ? winrt_obj_addref( core ) : 2;
}
static ULONG WINAPI meta_provider_Release( void *iface )
{
    struct winrt_obj *core = meta_provider_core( iface );
    return core ? winrt_obj_release( core ) : 1;
}
static HRESULT WINAPI meta_provider_GetIids( void *iface, ULONG *count, IID **iids )
{ if (count) *count = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI meta_provider_GetRuntimeClassName( void *iface, HSTRING *name )
{ return WindowsCreateString( L"Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider", 63, name ); }
static HRESULT WINAPI meta_provider_GetTrustLevel( void *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }
static BOOL meta_provider_owns_type( HSTRING name )
{
    const WCHAR *raw;
    if (!name) return FALSE;
    raw = WindowsGetStringRawBuffer( name, NULL );
    if (!raw || !raw[0]) return FALSE;
    return main_wstr_prefix_equal( raw, L"Microsoft.UI.Xaml.", 18 ) ||
           main_wstr_prefix_equal( raw, L"Windows.UI.Xaml.", 16 );
}
static HRESULT WINAPI meta_provider_GetXamlType( void *iface, TypeName type_name, void **out )
{
    if (!out) return E_POINTER;
    *out = NULL;
    if (!meta_provider_owns_type( type_name.Name )) return S_OK;
    return xaml_metadata_cache_get_type_hstring( type_name.Name, out );
}
static HRESULT WINAPI meta_provider_GetXamlTypeByFullName( void *iface, HSTRING name, void **out )
{
    if (!out) return E_POINTER;
    *out = NULL;
    if (!meta_provider_owns_type( name )) return S_OK;
    return xaml_metadata_cache_get_type_hstring( name, out );
}
static HRESULT WINAPI meta_provider_GetXmlnsDefinitions( void *iface, ULONG *count, void ***out )
{ if (count) *count = 0; if (out) *out = NULL; return S_OK; }

static const void *meta_provider_vtbl[] =
{
    meta_provider_QueryInterface,
    meta_provider_AddRef,
    meta_provider_Release,
    meta_provider_GetIids,
    meta_provider_GetRuntimeClassName,
    meta_provider_GetTrustLevel,
    meta_provider_GetXamlType,           /* 6: GetXamlType */
    meta_provider_GetXamlTypeByFullName, /* 7: GetXamlTypeByFullName */
    meta_provider_GetXmlnsDefinitions,   /* 8: GetXmlnsDefinitions */
};

static struct meta_provider_s meta_provider_obj = { meta_provider_vtbl };

struct meta_provider_factory_s
{
    const struct IActivationFactoryVtbl *vtbl;
    struct winrt_obj core;
};
static struct meta_provider_factory_s meta_provider_factory_obj;

static const struct winrt_flat_face_entry meta_provider_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct meta_provider_factory_s, vtbl ) },
};
static const GUID *const meta_provider_factory_reject_iids[] =
{
    &IID_IXamlMetadataProvider_WinUI,
    &IID_IXamlMetadataProvider_UWP,
};
static const struct winrt_type meta_provider_factory_type =
{
    "Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider",
    NULL, 0, /* faces unused for flat types */
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL,
    meta_provider_factory_reject_iids, ARRAY_SIZE( meta_provider_factory_reject_iids ),
    meta_provider_factory_faces, ARRAY_SIZE( meta_provider_factory_faces ),
};

static struct winrt_obj *meta_provider_factory_core( void *iface )
{
    if (iface == (void *)&meta_provider_factory_obj.vtbl)
        return &meta_provider_factory_obj.core;
    return NULL;
}

static HRESULT WINAPI meta_provider_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct winrt_obj *core = meta_provider_factory_core( iface );
    HRESULT hr;

    if (!core)
    {
        if (out) *out = NULL;
        return E_NOINTERFACE;
    }
    hr = winrt_obj_qi( core, iface, iid, out );
    if (hr != E_NOINTERFACE) return hr;
    /* The provider IIDs map to the shared metadata provider instance (the
       fixed factory forwards them without touching the factory core). */
    if (IsEqualGUID( iid, &IID_IXamlMetadataProvider_WinUI ) ||
        IsEqualGUID( iid, &IID_IXamlMetadataProvider_UWP ))
    {
        *out = &meta_provider_obj;
        return S_OK;
    }
    if (out) *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI meta_provider_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    *instance = (IInspectable *)&meta_provider_obj;
    return S_OK;
}

static const struct IActivationFactoryVtbl meta_provider_factory_vtbl =
{
    meta_provider_factory_QueryInterface,
    cvs_factory_AddRef,
    cvs_factory_Release,
    (void *)cvs_GetIids,
    (void *)cvs_GetRuntimeClassName,
    (void *)cvs_GetTrustLevel,
    meta_provider_factory_ActivateInstance,
};

static struct meta_provider_factory_s meta_provider_factory_obj = { &meta_provider_factory_vtbl };
static IActivationFactory *meta_provider_factory = (IActivationFactory *)&meta_provider_factory_obj;

/* Microsoft.UI.Xaml.PropertyPath / Windows.UI.Xaml.PropertyPath */
static const GUID IID_IPropertyPath =
    { 0x8b0712f6, 0x9e57, 0x53b0, { 0x80, 0xb1, 0x96, 0x6a, 0x79, 0xf6, 0x0b, 0x96 } };
static const GUID IID_IPropertyPathFactory =
    { 0x08a8ccab, 0x7ff8, 0x5cec, { 0xbd, 0x3c, 0x72, 0xc9, 0x88, 0x04, 0xd9, 0x89 } };

struct property_path
{
    IInspectable IInspectable_iface;
    LONG ref;
    HSTRING path;
};

static HRESULT WINAPI pp_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct property_path *impl = (struct property_path *)iface;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IPropertyPath ) ||
        IsEqualGUID( iid, &IID_IPropertyPath_UWP ) ||
        IsEqualGUID( iid, &IID_IDependencyObject_WinUI ))
    {
        *out = iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    FIXME( "%s not implemented\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI pp_AddRef( IInspectable *iface )
{
    struct property_path *impl = (struct property_path *)iface;
    return InterlockedIncrement( &impl->ref );
}
static ULONG WINAPI pp_Release( IInspectable *iface )
{
    struct property_path *impl = (struct property_path *)iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        if (impl->path) WindowsDeleteString( impl->path );
        free( impl );
    }
    return ref;
}
static HRESULT WINAPI pp_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI pp_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return WindowsCreateString( L"Microsoft.UI.Xaml.PropertyPath", 30, name );
}
static HRESULT WINAPI pp_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI pp_get_Path( void *iface, HSTRING *value )
{
    struct property_path *impl = (struct property_path *)iface;
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->path, value );
}

static const void *pp_vtbl[] =
{
    pp_QueryInterface,           /* 0 */
    pp_AddRef,                   /* 1 */
    pp_Release,                  /* 2 */
    pp_GetIids,                  /* 3 */
    pp_GetRuntimeClassName,      /* 4 */
    pp_GetTrustLevel,            /* 5 */
    pp_get_Path,                 /* 6: get_Path */
    cvs_stub_zero, cvs_stub_zero, cvs_stub_zero, cvs_stub_zero, /* 7..10 */
    cvs_stub_zero, cvs_stub_zero, cvs_stub_zero, cvs_stub_zero, /* 11..14 */
};

/* PropertyPath factory */
static HRESULT WINAPI pp_factory_CreateInstance( void *iface, HSTRING path, void **instance )
{
    struct property_path *obj;
    if (!instance) return E_POINTER;
    if (!(obj = calloc( 1, sizeof(*obj) ))) return E_OUTOFMEMORY;
    obj->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)pp_vtbl;
    obj->ref = 1;
    if (path) WindowsDuplicateString( path, &obj->path );
    *instance = &obj->IInspectable_iface;
    return S_OK;
}

struct property_path_factory_s
{
    IActivationFactory iface;
    struct winrt_obj core;
};
static struct property_path_factory_s pp_factory_obj;

static const struct winrt_flat_face_entry pp_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct property_path_factory_s, iface ) },
    { &IID_IPropertyPathFactory, offsetof( struct property_path_factory_s, iface ) },
    { &IID_IPropertyPathFactory_UWP, offsetof( struct property_path_factory_s, iface ) },
};
static const struct winrt_type pp_factory_type =
{
    "Microsoft.UI.Xaml.PropertyPath",
    NULL, 0, /* faces unused for flat types */
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL,
    NULL, 0,
    pp_factory_faces, ARRAY_SIZE( pp_factory_faces ),
};

static struct winrt_obj *pp_factory_core( void *iface )
{
    if (iface == (void *)&pp_factory_obj.iface)
        return &pp_factory_obj.core;
    return NULL;
}

static HRESULT WINAPI pp_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct winrt_obj *core = pp_factory_core( iface );
    if (!core)
    {
        if (out) *out = NULL;
        return E_NOINTERFACE;
    }
    return winrt_obj_qi( core, iface, iid, out );
}
static ULONG WINAPI pp_factory_AddRef( IActivationFactory *iface )
{
    struct winrt_obj *core = pp_factory_core( iface );
    return core ? winrt_obj_addref( core ) : 2;
}
static ULONG WINAPI pp_factory_Release( IActivationFactory *iface )
{
    struct winrt_obj *core = pp_factory_core( iface );
    return core ? winrt_obj_release( core ) : 1;
}

static const void *pp_factory_vtbl[] =
{
    pp_factory_QueryInterface,
    pp_factory_AddRef,
    pp_factory_Release,
    pp_GetIids,
    pp_GetRuntimeClassName,
    pp_GetTrustLevel,
    pp_factory_CreateInstance, /* slot 6: CreateInstance */
};

static struct property_path_factory_s pp_factory_obj =
{
    {(const struct IActivationFactoryVtbl *)pp_factory_vtbl}
};
IActivationFactory *property_path_factory = &pp_factory_obj.iface;

/* Windows.UI.Xaml.Data.PropertyChangedEventArgs / Microsoft.UI.Xaml.Data.PropertyChangedEventArgs */
static const GUID IID_IPropertyChangedEventArgsFactory =
    { 0x6dcc9c03, 0xe0c7, 0x4eee, { 0x8e, 0xa9, 0x37, 0xe3, 0x40, 0x6e, 0xeb, 0x1c } };
static const GUID IID_IPropertyChangedEventArgsFactory_WinUI =
    { 0x7c0c27a8, 0x0b41, 0x5070, { 0xb1, 0x60, 0xfc, 0x9a, 0xe9, 0x60, 0xa3, 0x6c } };

struct property_changed_event_args
{
    const void *vtbl;
    const void *inner_vtbl;
    LONG ref;
    IInspectable *outer;
    HSTRING property_name;
    struct winrt_obj core;
};

static inline struct property_changed_event_args *impl_from_property_changed_args( void *iface )
{
    return CONTAINING_RECORD( iface, struct property_changed_event_args, vtbl );
}
static inline struct property_changed_event_args *impl_from_property_changed_inner( void *iface )
{
    return CONTAINING_RECORD( iface, struct property_changed_event_args, inner_vtbl );
}

static const struct winrt_flat_face_entry pcea_inner_faces[] =
{
    /* canonical identity is the non-delegating inner face at slot 1 */
    { NULL, offsetof( struct property_changed_event_args, inner_vtbl ) },
    { &IID_IPropertyChangedEventArgs_UWP, offsetof( struct property_changed_event_args, vtbl ) },
    { &IID_IPropertyChangedEventArgs_WinUI, offsetof( struct property_changed_event_args, vtbl ) },
};
static const GUID *const pcea_inner_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP2,
};
static void WINAPI pcea_inner_destroy( struct winrt_obj *obj );
static const struct winrt_type pcea_inner_type =
{
    "Windows.UI.Xaml.Data.PropertyChangedEventArgs",
    NULL, 0, /* faces unused for flat types */
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, pcea_inner_destroy,
    pcea_inner_reject_iids, ARRAY_SIZE( pcea_inner_reject_iids ),
    pcea_inner_faces, ARRAY_SIZE( pcea_inner_faces ),
};

static void WINAPI pcea_inner_destroy( struct winrt_obj *obj )
{
    struct property_changed_event_args *impl = CONTAINING_RECORD( obj,
        struct property_changed_event_args, core );
    WindowsDeleteString( impl->property_name );
    free( impl );
}

static HRESULT WINAPI pcea_inner_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct property_changed_event_args *impl = impl_from_property_changed_inner( iface );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI pcea_inner_AddRef( void *iface )
{
    struct property_changed_event_args *impl = impl_from_property_changed_inner( iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI pcea_inner_Release( void *iface )
{
    struct property_changed_event_args *impl = impl_from_property_changed_inner( iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI pcea_GetIids( void *iface, ULONG *count, IID **iids )
{ if (count) *count = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI pcea_GetRuntimeClassName( void *iface, HSTRING *name )
{
    const WCHAR *cls = xaml_is_winui3() ? L"Microsoft.UI.Xaml.Data.PropertyChangedEventArgs"
                                        : L"Windows.UI.Xaml.Data.PropertyChangedEventArgs";
    return WindowsCreateString( cls, wcslen( cls ), name );
}
static HRESULT WINAPI pcea_GetTrustLevel( void *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }
static const void *pcea_inner_vtbl[] =
{
    pcea_inner_QueryInterface,
    pcea_inner_AddRef,
    pcea_inner_Release,
    pcea_GetIids,
    pcea_GetRuntimeClassName,
    pcea_GetTrustLevel,
};
static HRESULT WINAPI pcea_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct property_changed_event_args *impl = impl_from_property_changed_args( iface );
    if (impl->outer) return IInspectable_QueryInterface( impl->outer, iid, out );
    return winrt_obj_qi( &impl->core, (void *)&impl->inner_vtbl, iid, out );
}
static ULONG WINAPI pcea_AddRef( void *iface )
{
    struct property_changed_event_args *impl = impl_from_property_changed_args( iface );
    if (impl->outer) return IInspectable_AddRef( impl->outer );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI pcea_Release( void *iface )
{
    struct property_changed_event_args *impl = impl_from_property_changed_args( iface );
    if (impl->outer) return IInspectable_Release( impl->outer );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI pcea_get_PropertyName( void *iface, HSTRING *value )
{
    struct property_changed_event_args *impl = impl_from_property_changed_args( iface );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->property_name, value );
}

static const void *property_changed_event_args_vtbl[] =
{
    pcea_QueryInterface,
    pcea_AddRef,
    pcea_Release,
    pcea_GetIids,
    pcea_GetRuntimeClassName,
    pcea_GetTrustLevel,
    pcea_get_PropertyName,
};

static HRESULT property_changed_args_create( HSTRING name, IInspectable *outer, IInspectable **inner, void **out )
{
    struct property_changed_event_args *impl;
    if (!out) return E_POINTER;
    if (outer && !inner) return E_INVALIDARG;
    impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->vtbl = property_changed_event_args_vtbl;
    impl->inner_vtbl = pcea_inner_vtbl;
    impl->ref = 1;
    impl->outer = outer;
    if (name) WindowsDuplicateString( name, &impl->property_name );
    winrt_obj_init_flat_refs( &impl->core, &pcea_inner_type, (void *)&impl->vtbl, 1 );
    impl->core.tracker_face = main_decline_tracker;
    if (inner)
    {
        *inner = (IInspectable *)&impl->inner_vtbl;
        if (!outer)
            winrt_obj_addref( &impl->core );
    }
    *out = &impl->vtbl;
    return S_OK;
}

/* PropertyChangedEventArgs Factory */
struct pcea_factory_impl
{
    const void *vtbl_activation;
    const void *vtbl_factory;
    struct winrt_obj core;
};
static struct pcea_factory_impl property_changed_factory_inst;

static inline struct pcea_factory_impl *impl_from_pcea_act( void *iface )
{
    return (struct pcea_factory_impl *)iface;
}
static inline struct pcea_factory_impl *impl_from_pcea_fac( void *iface )
{
    return (struct pcea_factory_impl *)((char *)iface - sizeof(void *));
}

static const struct winrt_flat_face_entry pcea_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct pcea_factory_impl, vtbl_activation ) },
    { &IID_IPropertyChangedEventArgsFactory, offsetof( struct pcea_factory_impl, vtbl_factory ) },
    { &IID_IPropertyChangedEventArgsFactory_WinUI, offsetof( struct pcea_factory_impl, vtbl_factory ) },
};
static const struct winrt_type pcea_factory_type =
{
    "Windows.UI.Xaml.Data.PropertyChangedEventArgs",
    NULL, 0, /* faces unused for flat types */
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL,
    NULL, 0,
    pcea_factory_faces, ARRAY_SIZE( pcea_factory_faces ),
};

static struct winrt_obj *pcea_factory_core( void *iface )
{
    struct pcea_factory_impl *impl = impl_from_pcea_act( iface );
    if (impl != &property_changed_factory_inst)
    {
        impl = impl_from_pcea_fac( iface );
        if (impl != &property_changed_factory_inst) return NULL;
    }
    return &impl->core;
}

static HRESULT WINAPI pcea_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct winrt_obj *core = pcea_factory_core( iface );
    if (!out) return E_POINTER;
    if (!core)
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    return winrt_obj_qi( core, iface, iid, out );
}
static ULONG WINAPI pcea_factory_AddRef( void *iface )
{
    struct winrt_obj *core = pcea_factory_core( iface );
    return core ? winrt_obj_addref( core ) : 2;
}
static ULONG WINAPI pcea_factory_Release( void *iface )
{
    struct winrt_obj *core = pcea_factory_core( iface );
    return core ? winrt_obj_release( core ) : 1;
}
static HRESULT WINAPI pcea_factory_GetIids( void *iface, ULONG *count, IID **iids )
{ if (count) *count = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI pcea_factory_GetRuntimeClassName( void *iface, HSTRING *name )
{
    const WCHAR *cls = xaml_is_winui3() ? L"Microsoft.UI.Xaml.Data.PropertyChangedEventArgs"
                                        : L"Windows.UI.Xaml.Data.PropertyChangedEventArgs";
    return WindowsCreateString( cls, wcslen( cls ), name );
}
static HRESULT WINAPI pcea_factory_GetTrustLevel( void *iface, TrustLevel *level )
{ if (level) *level = BaseTrust; return S_OK; }
static HRESULT WINAPI pcea_factory_ActivateInstance( void *iface, IInspectable **instance )
{
    return property_changed_args_create( NULL, NULL, NULL, (void **)instance );
}

static const void *pcea_activation_vtbl[] =
{
    pcea_factory_QueryInterface,
    pcea_factory_AddRef,
    pcea_factory_Release,
    pcea_factory_GetIids,
    pcea_factory_GetRuntimeClassName,
    pcea_factory_GetTrustLevel,
    pcea_factory_ActivateInstance,
};

static HRESULT WINAPI pcea_factory2_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct pcea_factory_impl *impl = impl_from_pcea_fac( iface );
    return pcea_factory_QueryInterface( (void *)&impl->vtbl_activation, iid, out );
}
static ULONG WINAPI pcea_factory2_AddRef( void *iface )
{
    return pcea_factory_AddRef( (void *)&impl_from_pcea_fac( iface )->vtbl_activation );
}
static ULONG WINAPI pcea_factory2_Release( void *iface )
{
    return pcea_factory_Release( (void *)&impl_from_pcea_fac( iface )->vtbl_activation );
}
static HRESULT WINAPI pcea_factory_CreateInstance( void *iface, HSTRING name, void *outer, void **inner, void **instance )
{
    if (!instance) return E_POINTER;
    if (inner) *inner = NULL;
    *instance = NULL;
    return property_changed_args_create( name, (IInspectable *)outer, (IInspectable **)inner, instance );
}

static const void *pcea_factory_vtbl[] =
{
    pcea_factory2_QueryInterface,
    pcea_factory2_AddRef,
    pcea_factory2_Release,
    pcea_factory_GetIids,
    pcea_factory_GetRuntimeClassName,
    pcea_factory_GetTrustLevel,
    pcea_factory_CreateInstance, /* slot 6: CreateInstance on IPropertyChangedEventArgsFactory */
};

static struct pcea_factory_impl property_changed_factory_inst =
{
    pcea_activation_vtbl,
    pcea_factory_vtbl,
    /* core initialized in main_factory_objects_init() */
};
static IActivationFactory *property_changed_factory = (IActivationFactory *)&property_changed_factory_inst.vtbl_activation;

/* Windows.UI.Xaml.Interop.NotifyCollectionChangedEventArgs */
static const GUID IID_INotifyCollectionChangedEventArgs_UWP =
    { 0x4cf68d33, 0xe3f2, 0x4964, { 0xb8, 0x5e, 0x94, 0x5b, 0x4f, 0x7e, 0x2f, 0x21 } };
static const GUID IID_INotifyCollectionChangedEventArgs_WinUI =
    { 0xda049ff2, 0xd2e0, 0x5fe8, { 0x8c, 0x7b, 0xf8, 0x7f, 0x26, 0x06, 0x0b, 0x6f } };
static const GUID IID_INotifyCollectionChangedEventArgsFactory_UWP =
    { 0xb30c3e3a, 0xdf8d, 0x44a5, { 0x9a, 0x38, 0x7a, 0xc0, 0xd0, 0x8c, 0xe6, 0x3d } };
static const GUID IID_INotifyCollectionChangedEventArgsFactory_WinUI =
    { 0x5108eba4, 0x4892, 0x5a20, { 0x83, 0x74, 0xa9, 0x68, 0x15, 0xe0, 0xfd, 0x27 } };

struct nccea_impl
{
    const void *vtbl;
    const void *inner_vtbl;
    LONG ref;
    IInspectable *outer;
    INT32 action;
    IUnknown *new_items;
    IUnknown *old_items;
    INT32 new_index;
    INT32 old_index;
    struct winrt_obj core;
};

static inline struct nccea_impl *impl_from_nccea( void *iface )
{
    return CONTAINING_RECORD( iface, struct nccea_impl, vtbl );
}

static inline struct nccea_impl *impl_from_nccea_inner( void *iface )
{
    return CONTAINING_RECORD( iface, struct nccea_impl, inner_vtbl );
}

static const struct winrt_flat_face_entry nccea_inner_faces[] =
{
    /* canonical identity is the non-delegating inner face at slot 1 */
    { NULL, offsetof( struct nccea_impl, inner_vtbl ) },
    { &IID_INotifyCollectionChangedEventArgs_UWP, offsetof( struct nccea_impl, vtbl ) },
    { &IID_INotifyCollectionChangedEventArgs_WinUI, offsetof( struct nccea_impl, vtbl ) },
};
static void WINAPI nccea_inner_destroy( struct winrt_obj *obj );
static const struct winrt_type nccea_inner_type =
{
    "Windows.UI.Xaml.Interop.NotifyCollectionChangedEventArgs",
    NULL, 0, /* faces unused for flat types */
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, nccea_inner_destroy,
    NULL, 0,
    nccea_inner_faces, ARRAY_SIZE( nccea_inner_faces ),
};

static void WINAPI nccea_inner_destroy( struct winrt_obj *obj )
{
    struct nccea_impl *impl = CONTAINING_RECORD( obj, struct nccea_impl, core );
    if (impl->new_items) IUnknown_Release( impl->new_items );
    if (impl->old_items) IUnknown_Release( impl->old_items );
    free( impl );
}

static HRESULT WINAPI nccea_inner_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct nccea_impl *impl = impl_from_nccea_inner( iface );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI nccea_inner_AddRef( void *iface )
{
    struct nccea_impl *impl = impl_from_nccea_inner( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI nccea_inner_Release( void *iface )
{
    struct nccea_impl *impl = impl_from_nccea_inner( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI nccea_GetIids( void *iface, ULONG *count, IID **iids )
{
    IID *out;
    if (!count || !iids) return E_POINTER;
    out = CoTaskMemAlloc( sizeof(IID) );
    if (!out) return E_OUTOFMEMORY;
    out[0] = IID_INotifyCollectionChangedEventArgs_UWP;
    *count = 1;
    *iids = out;
    return S_OK;
}

static HRESULT WINAPI nccea_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.UI.Xaml.Interop.NotifyCollectionChangedEventArgs";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}

static HRESULT WINAPI nccea_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (!level) return E_POINTER;
    *level = BaseTrust;
    return S_OK;
}

static const void *nccea_inner_vtbl[] =
{
    nccea_inner_QueryInterface,
    nccea_inner_AddRef,
    nccea_inner_Release,
    nccea_GetIids,
    nccea_GetRuntimeClassName,
    nccea_GetTrustLevel,
};

static HRESULT WINAPI nccea_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct nccea_impl *impl = impl_from_nccea( iface );
    if (impl->outer) return IInspectable_QueryInterface( impl->outer, iid, out );
    return winrt_obj_qi( &impl->core, (void *)&impl->inner_vtbl, iid, out );
}

static ULONG WINAPI nccea_AddRef( void *iface )
{
    struct nccea_impl *impl = impl_from_nccea( iface );
    if (impl->outer) return IInspectable_AddRef( impl->outer );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI nccea_Release( void *iface )
{
    struct nccea_impl *impl = impl_from_nccea( iface );
    if (impl->outer) return IInspectable_Release( impl->outer );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI nccea_get_Action( void *iface, INT32 *value )
{
    struct nccea_impl *impl = impl_from_nccea( iface );
    if (!value) return E_POINTER;
    *value = impl->action;
    return S_OK;
}

static HRESULT WINAPI nccea_get_NewItems( void *iface, void **value )
{
    struct nccea_impl *impl = impl_from_nccea( iface );
    if (!value) return E_POINTER;
    *value = impl->new_items;
    if (impl->new_items) IUnknown_AddRef( impl->new_items );
    return S_OK;
}

static HRESULT WINAPI nccea_get_OldItems( void *iface, void **value )
{
    struct nccea_impl *impl = impl_from_nccea( iface );
    if (!value) return E_POINTER;
    *value = impl->old_items;
    if (impl->old_items) IUnknown_AddRef( impl->old_items );
    return S_OK;
}

static HRESULT WINAPI nccea_get_NewStartingIndex( void *iface, INT32 *value )
{
    struct nccea_impl *impl = impl_from_nccea( iface );
    if (!value) return E_POINTER;
    *value = impl->new_index;
    return S_OK;
}

static HRESULT WINAPI nccea_get_OldStartingIndex( void *iface, INT32 *value )
{
    struct nccea_impl *impl = impl_from_nccea( iface );
    if (!value) return E_POINTER;
    *value = impl->old_index;
    return S_OK;
}

static const void *nccea_vtbl[] =
{
    nccea_QueryInterface,
    nccea_AddRef,
    nccea_Release,
    nccea_GetIids,
    nccea_GetRuntimeClassName,
    nccea_GetTrustLevel,
    nccea_get_Action,
    nccea_get_NewItems,
    nccea_get_OldItems,
    nccea_get_NewStartingIndex,
    nccea_get_OldStartingIndex,
};

struct nccea_factory_impl
{
    const void *vtbl_activation;
    const void *vtbl_factory;
    struct winrt_obj core;
};
static struct nccea_factory_impl notify_collection_changed_factory_inst;

static inline struct nccea_factory_impl *impl_from_nccea_act( void *iface )
{
    return CONTAINING_RECORD( iface, struct nccea_factory_impl, vtbl_activation );
}

static inline struct nccea_factory_impl *impl_from_nccea_fac( void *iface )
{
    return CONTAINING_RECORD( iface, struct nccea_factory_impl, vtbl_factory );
}

static const struct winrt_flat_face_entry nccea_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct nccea_factory_impl, vtbl_activation ) },
    { &IID_INotifyCollectionChangedEventArgsFactory_UWP, offsetof( struct nccea_factory_impl, vtbl_factory ) },
    { &IID_INotifyCollectionChangedEventArgsFactory_WinUI, offsetof( struct nccea_factory_impl, vtbl_factory ) },
};
static const struct winrt_type nccea_factory_type =
{
    "Windows.UI.Xaml.Interop.NotifyCollectionChangedEventArgs",
    NULL, 0, /* faces unused for flat types */
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL,
    NULL, 0,
    nccea_factory_faces, ARRAY_SIZE( nccea_factory_faces ),
};

static struct winrt_obj *nccea_factory_core( void *iface )
{
    struct nccea_factory_impl *impl = impl_from_nccea_act( iface );
    if (impl != &notify_collection_changed_factory_inst)
    {
        impl = impl_from_nccea_fac( iface );
        if (impl != &notify_collection_changed_factory_inst) return NULL;
    }
    return &impl->core;
}

static HRESULT WINAPI nccea_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct nccea_factory_impl *impl = impl_from_nccea_act( iface );

    if (!out) return E_POINTER;
    if (impl != &notify_collection_changed_factory_inst)
    {
        impl = impl_from_nccea_fac( iface );
        if (impl != &notify_collection_changed_factory_inst)
        {
            *out = NULL;
            return E_NOINTERFACE;
        }
        /* Preserve the historical activation-slot owner for tracker queries. */
        iface = (void *)&impl->vtbl_activation;
    }
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI nccea_factory_AddRef( void *iface )
{
    struct winrt_obj *core = nccea_factory_core( iface );
    return core ? winrt_obj_addref( core ) : 2;
}

static ULONG WINAPI nccea_factory_Release( void *iface )
{
    struct winrt_obj *core = nccea_factory_core( iface );
    return core ? winrt_obj_release( core ) : 1;
}

static HRESULT WINAPI nccea_factory_GetIids( void *iface, ULONG *count, IID **iids )
{
    IID *out;
    if (!count || !iids) return E_POINTER;
    out = CoTaskMemAlloc( 2 * sizeof(IID) );
    if (!out) return E_OUTOFMEMORY;
    out[0] = IID_IActivationFactory;
    out[1] = IID_INotifyCollectionChangedEventArgsFactory_UWP;
    *count = 2;
    *iids = out;
    return S_OK;
}

static HRESULT WINAPI nccea_factory_ActivateInstance( void *iface, IInspectable **instance )
{
    if (!instance) return E_POINTER;
    *instance = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI nccea_factory2_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct nccea_factory_impl *impl = impl_from_nccea_fac( iface );
    return nccea_factory_QueryInterface( &impl->vtbl_activation, iid, out );
}

static HRESULT WINAPI nccea_factory_CreateInstanceWithAllParameters(
    void *iface, INT32 action, IUnknown *new_items, IUnknown *old_items,
    INT32 new_index, INT32 old_index, IInspectable *outer,
    IInspectable **inner, void **value )
{
    struct nccea_impl *impl;

    TRACE( "action=%d new_items=%p old_items=%p new_idx=%d old_idx=%d outer=%p inner=%p value=%p\n",
           action, new_items, old_items, new_index, old_index, outer, inner, value );

    if (!value) return E_POINTER;
    if (inner) *inner = NULL;
    *value = NULL;

    impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;

    impl->vtbl = nccea_vtbl;
    impl->inner_vtbl = nccea_inner_vtbl;
    impl->ref = 1;
    impl->outer = outer;
    impl->action = action;
    impl->new_items = new_items;
    if (new_items) IUnknown_AddRef( new_items );
    impl->old_items = old_items;
    if (old_items) IUnknown_AddRef( old_items );
    impl->new_index = new_index;
    impl->old_index = old_index;
    winrt_obj_init_flat_refs( &impl->core, &nccea_inner_type, (void *)&impl->vtbl, 1 );
    impl->core.tracker_face = main_decline_tracker;

    if (outer)
    {
        if (inner) *inner = (IInspectable *)&impl->inner_vtbl;
        IInspectable_AddRef( outer );
        *value = &impl->vtbl;
    }
    else
    {
        if (inner)
        {
            *inner = (IInspectable *)&impl->inner_vtbl;
            winrt_obj_addref( &impl->core );
        }
        *value = &impl->vtbl;
    }
    return S_OK;
}

static const void *nccea_activation_vtbl[] =
{
    nccea_factory_QueryInterface,
    nccea_factory_AddRef,
    nccea_factory_Release,
    nccea_factory_GetIids,
    nccea_GetRuntimeClassName,
    nccea_GetTrustLevel,
    nccea_factory_ActivateInstance,
};

static const void *nccea_factory_vtbl[] =
{
    nccea_factory2_QueryInterface,
    nccea_factory_AddRef,
    nccea_factory_Release,
    nccea_factory_GetIids,
    nccea_GetRuntimeClassName,
    nccea_GetTrustLevel,
    nccea_factory_CreateInstanceWithAllParameters,
};

static struct nccea_factory_impl notify_collection_changed_factory_inst =
{
    nccea_activation_vtbl,
    nccea_factory_vtbl,
    /* core initialized in main_factory_objects_init() */
};
static IActivationFactory *notify_collection_changed_factory = (IActivationFactory *)&notify_collection_changed_factory_inst.vtbl_activation;

enum xaml_activation_token
{
    XAT_NONE = 0,
    XAT_NOTIFY_ARGS,
    XAT_PROP_METADATA,
    XAT_DEP_PROPERTY,
    XAT_COLOR_HELPER,
    XAT_SWAPCHAIN_PANEL,
    XAT_APPLICATION,
    XAT_WINDOW,
    XAT_COLLECTION_VIEW_SOURCE,
    XAT_RESOURCE_DICTIONARY,
    XAT_PROPERTY_CHANGED_ARGS,
    XAT_PROPERTY_PATH,
    XAT_SIZE_HELPER,
    XAT_FRAME,
    XAT_PAGE_WINDOWS,
    XAT_PAGE_MICROSOFT,
    XAT_DEF_COLLECTION,
    XAT_ROW_DEFINITION,
    XAT_COL_DEFINITION,
    XAT_WEBVIEW2,
    XAT_CORE_WEBVIEW2,
    XAT_USER_CONTROL,
    XAT_META_PROVIDER,
    XAT_CANVAS,
    XAT_GRID_FAMILY,
    XAT_CONTENT_CONTROL_FAMILY,
    XAT_ELEMENT_FAMILY,
    XAT_ECP_PREVIEW,
    XAT_COMPOSITION_TARGET,
    XAT_CONTENT_EXTERNAL_OUTPUT_LINK,
    XAT_XAML_READER,
    XAT_ROUTED_ARGS,
};

struct xaml_activation_entry
{
    const WCHAR *name;
    int token;
};

static const struct xaml_activation_entry xaml_activation_entries[] =
{
#define ACT(n, t) { L##n, t }
    ACT("Windows.UI.Xaml.Interop.NotifyCollectionChangedEventArgs", XAT_NOTIFY_ARGS),
    ACT("Microsoft.UI.Xaml.Interop.NotifyCollectionChangedEventArgs", XAT_NOTIFY_ARGS),
    ACT("Windows.UI.Xaml.PropertyMetadata", XAT_PROP_METADATA),
    ACT("Microsoft.UI.Xaml.PropertyMetadata", XAT_PROP_METADATA),
    ACT("Windows.UI.Xaml.DependencyProperty", XAT_DEP_PROPERTY),
    ACT("Microsoft.UI.Xaml.DependencyProperty", XAT_DEP_PROPERTY),
    ACT("Windows.UI.ColorHelper", XAT_COLOR_HELPER),
    ACT("Microsoft.UI.ColorHelper", XAT_COLOR_HELPER),
    ACT("Windows.UI.Xaml.Controls.SwapChainPanel", XAT_SWAPCHAIN_PANEL),
    ACT("Microsoft.UI.Xaml.Controls.SwapChainPanel", XAT_SWAPCHAIN_PANEL),
    ACT("Windows.UI.Xaml.Application", XAT_APPLICATION),
    ACT("Microsoft.UI.Xaml.Application", XAT_APPLICATION),
    ACT("Windows.UI.Xaml.Window", XAT_WINDOW),
    ACT("Microsoft.UI.Xaml.Window", XAT_WINDOW),
    ACT("Windows.UI.Xaml.Data.CollectionViewSource", XAT_COLLECTION_VIEW_SOURCE),
    ACT("Microsoft.UI.Xaml.Data.CollectionViewSource", XAT_COLLECTION_VIEW_SOURCE),
    ACT("Windows.UI.Xaml.ResourceDictionary", XAT_RESOURCE_DICTIONARY),
    ACT("Microsoft.UI.Xaml.ResourceDictionary", XAT_RESOURCE_DICTIONARY),
    ACT("Windows.UI.Xaml.Data.PropertyChangedEventArgs", XAT_PROPERTY_CHANGED_ARGS),
    ACT("Microsoft.UI.Xaml.Data.PropertyChangedEventArgs", XAT_PROPERTY_CHANGED_ARGS),
    ACT("Windows.UI.Xaml.PropertyPath", XAT_PROPERTY_PATH),
    ACT("Microsoft.UI.Xaml.PropertyPath", XAT_PROPERTY_PATH),
    ACT("Windows.UI.Xaml.SizeHelper", XAT_SIZE_HELPER),
    ACT("Microsoft.UI.Xaml.SizeHelper", XAT_SIZE_HELPER),
    ACT("Windows.UI.Xaml.Controls.Frame", XAT_FRAME),
    ACT("Microsoft.UI.Xaml.Controls.Frame", XAT_FRAME),
    ACT("Windows.UI.Xaml.Controls.Page", XAT_PAGE_WINDOWS),
    ACT("Microsoft.UI.Xaml.Controls.Page", XAT_PAGE_MICROSOFT),
    ACT("Windows.UI.Xaml.Controls.RowDefinitionCollection", XAT_DEF_COLLECTION),
    ACT("Microsoft.UI.Xaml.Controls.RowDefinitionCollection", XAT_DEF_COLLECTION),
    ACT("Windows.UI.Xaml.Controls.ColumnDefinitionCollection", XAT_DEF_COLLECTION),
    ACT("Microsoft.UI.Xaml.Controls.ColumnDefinitionCollection", XAT_DEF_COLLECTION),
    ACT("Windows.UI.Xaml.Controls.RowDefinition", XAT_ROW_DEFINITION),
    ACT("Microsoft.UI.Xaml.Controls.RowDefinition", XAT_ROW_DEFINITION),
    ACT("Windows.UI.Xaml.Controls.ColumnDefinition", XAT_COL_DEFINITION),
    ACT("Microsoft.UI.Xaml.Controls.ColumnDefinition", XAT_COL_DEFINITION),
    ACT("Windows.UI.Xaml.Controls.WebView2", XAT_WEBVIEW2),
    ACT("Microsoft.UI.Xaml.Controls.WebView2", XAT_WEBVIEW2),
    ACT("Microsoft.Web.WebView2.Core.CoreWebView2Environment", XAT_CORE_WEBVIEW2),
    ACT("Windows.UI.Xaml.Controls.UserControl", XAT_USER_CONTROL),
    ACT("Microsoft.UI.Xaml.Controls.UserControl", XAT_USER_CONTROL),
    ACT("Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider", XAT_META_PROVIDER),
    ACT("Windows.UI.Xaml.Controls.Canvas", XAT_CANVAS),
    ACT("Microsoft.UI.Xaml.Controls.Canvas", XAT_CANVAS),
    ACT("Windows.UI.Xaml.Controls.Grid", XAT_GRID_FAMILY),
    ACT("Microsoft.UI.Xaml.Controls.Grid", XAT_GRID_FAMILY),
    ACT("Windows.UI.Xaml.Controls.Panel", XAT_GRID_FAMILY),
    ACT("Microsoft.UI.Xaml.Controls.Panel", XAT_GRID_FAMILY),
    ACT("Windows.UI.Xaml.Controls.StackPanel", XAT_GRID_FAMILY),
    ACT("Microsoft.UI.Xaml.Controls.StackPanel", XAT_GRID_FAMILY),
    ACT("Windows.UI.Xaml.Controls.ContentControl", XAT_CONTENT_CONTROL_FAMILY),
    ACT("Microsoft.UI.Xaml.Controls.ContentControl", XAT_CONTENT_CONTROL_FAMILY),
    ACT("Windows.UI.Xaml.Controls.Control", XAT_CONTENT_CONTROL_FAMILY),
    ACT("Microsoft.UI.Xaml.Controls.Control", XAT_CONTENT_CONTROL_FAMILY),
    ACT("Windows.UI.Xaml.FrameworkElement", XAT_CONTENT_CONTROL_FAMILY),
    ACT("Microsoft.UI.Xaml.FrameworkElement", XAT_CONTENT_CONTROL_FAMILY),
    ACT("Windows.UI.Xaml.UIElement", XAT_CONTENT_CONTROL_FAMILY),
    ACT("Microsoft.UI.Xaml.UIElement", XAT_CONTENT_CONTROL_FAMILY),
    ACT("Windows.UI.Xaml.Controls.Button", XAT_CONTENT_CONTROL_FAMILY),
    ACT("Microsoft.UI.Xaml.Controls.Button", XAT_CONTENT_CONTROL_FAMILY),
    ACT("Windows.UI.Xaml.Controls.Border", XAT_CONTENT_CONTROL_FAMILY),
    ACT("Microsoft.UI.Xaml.Controls.Border", XAT_CONTENT_CONTROL_FAMILY),
    ACT("Windows.UI.Xaml.Controls.TextBlock", XAT_ELEMENT_FAMILY),
    ACT("Microsoft.UI.Xaml.Controls.TextBlock", XAT_ELEMENT_FAMILY),
    ACT("Windows.UI.Xaml.Shapes.Rectangle", XAT_ELEMENT_FAMILY),
    ACT("Microsoft.UI.Xaml.Shapes.Rectangle", XAT_ELEMENT_FAMILY),
    ACT("Windows.UI.Xaml.Controls.Image", XAT_ELEMENT_FAMILY),
    ACT("Microsoft.UI.Xaml.Controls.Image", XAT_ELEMENT_FAMILY),
    ACT("Windows.UI.Xaml.Controls.Viewbox", XAT_ELEMENT_FAMILY),
    ACT("Microsoft.UI.Xaml.Controls.Viewbox", XAT_ELEMENT_FAMILY),
    ACT("Windows.UI.Xaml.Style", XAT_ELEMENT_FAMILY),
    ACT("Microsoft.UI.Xaml.Style", XAT_ELEMENT_FAMILY),
    ACT("Windows.UI.Xaml.DataTemplate", XAT_ELEMENT_FAMILY),
    ACT("Windows.UI.Xaml.FrameworkTemplate", XAT_ELEMENT_FAMILY),
    ACT("Microsoft.UI.Xaml.FrameworkTemplate", XAT_ELEMENT_FAMILY),
    ACT("Windows.UI.Xaml.Controls.ProgressRing", XAT_ELEMENT_FAMILY),
    ACT("Microsoft.UI.Xaml.Controls.ProgressRing", XAT_ELEMENT_FAMILY),
    ACT("Windows.UI.Xaml.Media.SolidColorBrush", XAT_ELEMENT_FAMILY),
    ACT("Microsoft.UI.Xaml.Media.SolidColorBrush", XAT_ELEMENT_FAMILY),
    ACT("Windows.UI.Xaml.Hosting.ElementCompositionPreview", XAT_ECP_PREVIEW),
    ACT("Microsoft.UI.Xaml.Hosting.ElementCompositionPreview", XAT_ECP_PREVIEW),
    ACT("Windows.UI.Xaml.Media.CompositionTarget", XAT_COMPOSITION_TARGET),
    ACT("Microsoft.UI.Xaml.Media.CompositionTarget", XAT_COMPOSITION_TARGET),
    ACT("Microsoft.UI.Content.ContentExternalOutputLink", XAT_CONTENT_EXTERNAL_OUTPUT_LINK),
    ACT("Windows.UI.Xaml.Markup.XamlReader", XAT_XAML_READER),
    ACT("Microsoft.UI.Xaml.Markup.XamlReader", XAT_XAML_READER),
    ACT("Windows.UI.Xaml.RoutedEventArgs", XAT_ROUTED_ARGS),
    ACT("Microsoft.UI.Xaml.RoutedEventArgs", XAT_ROUTED_ARGS),
#undef ACT
};

#define XAML_ACT_HASH_SIZE 256
static UINT32 g_xaml_act_hash[XAML_ACT_HASH_SIZE];
static INIT_ONCE g_xaml_act_once = INIT_ONCE_STATIC_INIT;

static UINT32 main_act_fnv( const WCHAR *s )
{
    UINT32 h = 2166136261u;
    for (; s && *s; s++) { h ^= (UINT32)*s; h *= 16777619u; }
    return h;
}

static BOOL WINAPI init_xaml_act_hash( INIT_ONCE *once, void *param, void **ctx )
{
    size_t i;

    for (i = 0; i < ARRAY_SIZE(xaml_activation_entries); i++)
    {
        UINT32 h = main_act_fnv( xaml_activation_entries[i].name ) & (XAML_ACT_HASH_SIZE - 1);
        while (g_xaml_act_hash[h])
            h = (h + 1) & (XAML_ACT_HASH_SIZE - 1);
        g_xaml_act_hash[h] = (UINT32)i + 1;
    }
    return TRUE;
}

static int xaml_activation_token_lookup( const WCHAR *name )
{
    const struct xaml_activation_entry *e;
    UINT32 h;

    if (!name || !name[0]) return XAT_NONE;
    InitOnceExecuteOnce( &g_xaml_act_once, init_xaml_act_hash, NULL, NULL );
    h = main_act_fnv( name ) & (XAML_ACT_HASH_SIZE - 1);
    while (g_xaml_act_hash[h])
    {
        e = &xaml_activation_entries[g_xaml_act_hash[h] - 1];
        if (main_wstr_equal( e->name, name )) return e->token;
        h = (h + 1) & (XAML_ACT_HASH_SIZE - 1);
    }
    return XAT_NONE;
}

HRESULT WINAPI DllGetActivationFactory( HSTRING classid, IActivationFactory **factory )
{
    const WCHAR *buffer = WindowsGetStringRawBuffer( classid, NULL );
    int token;

    TRACE( "class %s, factory %p.\n", debugstr_hstring(classid), factory );

    *factory = NULL;
    token = xaml_activation_token_lookup( buffer );

    switch (token)
    {
    case XAT_NOTIFY_ARGS:
        return IActivationFactory_QueryInterface( notify_collection_changed_factory, &IID_IActivationFactory, (void **)factory );
    case XAT_PROP_METADATA:
        return IActivationFactory_QueryInterface( property_metadata_factory, &IID_IActivationFactory, (void **)factory );
    case XAT_DEP_PROPERTY:
        return IActivationFactory_QueryInterface( dependency_property_factory, &IID_IActivationFactory, (void **)factory );
    default:
        break;
    }

    if (SUCCEEDED(uwp_get_activation_factory( classid, factory )) && *factory)
        return S_OK;

    switch (token)
    {
    case XAT_COLOR_HELPER:
        IActivationFactory_QueryInterface( color_helper_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_SWAPCHAIN_PANEL:
        IActivationFactory_QueryInterface( swapchain_panel_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_APPLICATION:
        IActivationFactory_QueryInterface( application_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_WINDOW:
        IActivationFactory_QueryInterface( window_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_COLLECTION_VIEW_SOURCE:
        IActivationFactory_QueryInterface( collection_view_source_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_RESOURCE_DICTIONARY:
        IActivationFactory_QueryInterface( resource_dictionary_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_PROPERTY_CHANGED_ARGS:
        IActivationFactory_QueryInterface( property_changed_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_PROPERTY_PATH:
        IActivationFactory_QueryInterface( property_path_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_SIZE_HELPER:
        IActivationFactory_QueryInterface( size_helper_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_FRAME:
        IActivationFactory_QueryInterface( frame_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_PAGE_WINDOWS:
        IActivationFactory_QueryInterface( page_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_PAGE_MICROSOFT:
        if (!xaml_get_app_caps()->winui3)
            IActivationFactory_QueryInterface( page_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_DEF_COLLECTION:
        IActivationFactory_QueryInterface( coll_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_ROW_DEFINITION:
        IActivationFactory_QueryInterface( row_def_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_COL_DEFINITION:
        IActivationFactory_QueryInterface( col_def_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_WEBVIEW2:
        IActivationFactory_QueryInterface( webview2_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_CORE_WEBVIEW2:
        IActivationFactory_QueryInterface( cwv2_env_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_USER_CONTROL:
        IActivationFactory_QueryInterface( user_control_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_META_PROVIDER:
        IActivationFactory_QueryInterface( meta_provider_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_CANVAS:
        IActivationFactory_QueryInterface( canvas_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_GRID_FAMILY:
        IActivationFactory_QueryInterface( grid_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_CONTENT_CONTROL_FAMILY:
        IActivationFactory_QueryInterface( content_control_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_ELEMENT_FAMILY:
        IActivationFactory_QueryInterface( element_factory, &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_ECP_PREVIEW:
        IActivationFactory_QueryInterface( xaml_get_ecp_factory(), &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_COMPOSITION_TARGET:
        IActivationFactory_QueryInterface( xaml_get_comp_target_factory(), &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_CONTENT_EXTERNAL_OUTPUT_LINK:
        IActivationFactory_QueryInterface( xaml_get_ceol_factory(), &IID_IActivationFactory, (void **)factory );
        break;
    case XAT_XAML_READER:
        return uwp_get_activation_factory( classid, factory );
    case XAT_ROUTED_ARGS:
        IActivationFactory_QueryInterface( element_factory, &IID_IActivationFactory, (void **)factory );
        break;
    default:
        break;
    }

    if (!*factory && SUCCEEDED(uwp_get_dynamic_activation_factory( buffer, factory )) && *factory)
        return S_OK;

    if (*factory) return S_OK;
    return E_NOINTERFACE;
}

struct xaml_dispatch_stats xaml_dispatch_stats;

static void xaml_dispatch_stats_dump_impl( void )
{
    unsigned int i;

    TRACE( "xaml dispatch stats: set_member=%llu set_member_obj=%llu getmember=%llu ok=%llu "
           "key_lookups=%llu key_unique=%llu plan_hit=%llu plan_miss=%llu qi=%llu qi_inline=%llu qi_generic=%llu qi_miss=%llu "
           "xbf_push=%llu xbf_set=%llu xbf_pop=%llu xbf_meta=%llu rd_lookup=%llu rd_hit=%llu rd_miss=%llu "
           "rd_bucket_calls=%llu rd_hash_match=%llu rd_hash_skip=%llu rd_str_eq=%llu "
           "dp_name_calls=%llu dp_name_hit=%llu dp_name_miss=%llu "
           "class_flags_hit=%llu class_flags_miss=%llu class_flags_hash_skip=%llu class_flags_str_eq=%llu "
           "class_flags_probe=%llu class_flags_probe_skip=%llu class_flags_exact=%llu class_flags_exact_skip=%llu "
           "name_intern=%llu name_intern_hit=%llu name_intern_miss=%llu name_intern_hash_skip=%llu name_intern_str_eq=%llu "
           "findname=%llu findname_id_skip=%llu findname_str_eq=%llu findname_match=%llu "
           "classify_hit=%llu classify_miss=%llu "
           "elem_plan_hit=%llu elem_plan_miss=%llu\n",
           (unsigned long long)xaml_dispatch_stats.set_member_calls,
           (unsigned long long)xaml_dispatch_stats.set_member_obj_calls,
           (unsigned long long)xaml_dispatch_stats.set_member_getmember_calls,
           (unsigned long long)xaml_dispatch_stats.set_member_getmember_ok,
           (unsigned long long)xaml_dispatch_stats.set_member_key_lookups,
           (unsigned long long)xaml_dispatch_stats.set_member_key_unique,
           (unsigned long long)xaml_dispatch_stats.set_member_plan_hits,
           (unsigned long long)xaml_dispatch_stats.set_member_plan_misses,
           (unsigned long long)xaml_dispatch_stats.xaml_qi_calls,
           (unsigned long long)xaml_dispatch_stats.xaml_qi_inline_hits,
           (unsigned long long)xaml_dispatch_stats.xaml_qi_generic_hits,
           (unsigned long long)xaml_dispatch_stats.xaml_qi_misses,
           (unsigned long long)xaml_dispatch_stats.xbf_push_object,
           (unsigned long long)xaml_dispatch_stats.xbf_set_prop,
           (unsigned long long)xaml_dispatch_stats.xbf_pop_object,
           (unsigned long long)xaml_dispatch_stats.xbf_meta_ops,
           (unsigned long long)xaml_dispatch_stats.rd_lookup_calls,
           (unsigned long long)xaml_dispatch_stats.rd_lookup_hits,
           (unsigned long long)xaml_dispatch_stats.rd_lookup_misses,
           (unsigned long long)xaml_dispatch_stats.rd_bucket_find_calls,
           (unsigned long long)xaml_dispatch_stats.rd_bucket_hash_matches,
           (unsigned long long)xaml_dispatch_stats.rd_bucket_hash_skips,
           (unsigned long long)xaml_dispatch_stats.rd_bucket_str_eqs,
           (unsigned long long)xaml_dispatch_stats.dp_name_calls,
           (unsigned long long)xaml_dispatch_stats.dp_name_hits,
           (unsigned long long)xaml_dispatch_stats.dp_name_misses,
           (unsigned long long)xaml_dispatch_stats.class_flags_plan_hits,
           (unsigned long long)xaml_dispatch_stats.class_flags_plan_misses,
           (unsigned long long)xaml_dispatch_stats.class_flags_plan_hash_skips,
           (unsigned long long)xaml_dispatch_stats.class_flags_plan_str_eqs,
           (unsigned long long)xaml_dispatch_stats.class_flags_plan_probe_calls,
           (unsigned long long)xaml_dispatch_stats.class_flags_plan_probe_skips,
           (unsigned long long)xaml_dispatch_stats.class_flags_plan_exact_calls,
           (unsigned long long)xaml_dispatch_stats.class_flags_plan_exact_skips,
           (unsigned long long)xaml_dispatch_stats.name_intern_calls,
           (unsigned long long)xaml_dispatch_stats.name_intern_hits,
           (unsigned long long)xaml_dispatch_stats.name_intern_misses,
           (unsigned long long)xaml_dispatch_stats.name_intern_hash_skips,
           (unsigned long long)xaml_dispatch_stats.name_intern_str_eqs,
           (unsigned long long)xaml_dispatch_stats.find_name_calls,
           (unsigned long long)xaml_dispatch_stats.find_name_id_skips,
           (unsigned long long)xaml_dispatch_stats.find_name_str_eqs,
           (unsigned long long)xaml_dispatch_stats.find_name_matches,
           (unsigned long long)xaml_dispatch_stats.classify_plan_hits,
           (unsigned long long)xaml_dispatch_stats.classify_plan_misses,
           (unsigned long long)xaml_dispatch_stats.elem_create_plan_hits,
           (unsigned long long)xaml_dispatch_stats.elem_create_plan_misses );

    for (i = 0; i < ARRAY_SIZE(xaml_dispatch_stats.xbf_op_counts); i++)
        if (xaml_dispatch_stats.xbf_op_counts[i])
            TRACE( "xaml dispatch op 0x%02x: %llu\n", i,
                   (unsigned long long)xaml_dispatch_stats.xbf_op_counts[i] );
}

void xaml_dispatch_stats_dump( void )
{
    if (TRACE_ON(xaml)) xaml_dispatch_stats_dump_impl();
}

static void main_factory_objects_init( void )
{
    winrt_obj_init_flat_refs( &property_metadata_factory_obj.core, &pm_factory_type,
                              (void *)&property_metadata_factory_obj.IActivationFactory_iface, 1 );
    property_metadata_factory_obj.core.tracker_face = main_decline_tracker;

    winrt_obj_init_flat_refs( &dependency_property_factory_obj.core, &dp_factory_type,
                              (void *)&dependency_property_factory_obj.IActivationFactory_iface, 1 );
    dependency_property_factory_obj.core.tracker_face = main_decline_tracker;

    winrt_obj_init_flat_refs( &cvs_factory_obj.core, &cvs_factory_type,
                              (void *)&cvs_factory_obj.factory_iface, 1 );
    cvs_factory_obj.core.tracker_face = main_decline_tracker;

    winrt_obj_init_flat_refs( &meta_provider_obj.core, &meta_provider_type,
                              (void *)&meta_provider_obj.vtbl, 1 );
    meta_provider_obj.core.tracker_face = main_decline_tracker;

    winrt_obj_init_flat_refs( &meta_provider_factory_obj.core, &meta_provider_factory_type,
                              (void *)&meta_provider_factory_obj.vtbl, 1 );
    meta_provider_factory_obj.core.tracker_face = main_decline_tracker;

    winrt_obj_init_flat_refs( &pp_factory_obj.core, &pp_factory_type,
                              (void *)&pp_factory_obj.iface, 1 );
    pp_factory_obj.core.tracker_face = main_decline_tracker;

    winrt_obj_init_flat_refs( &property_changed_factory_inst.core, &pcea_factory_type,
                              (void *)&property_changed_factory_inst.vtbl_activation, 1 );
    property_changed_factory_inst.core.tracker_face = main_decline_tracker;

    winrt_obj_init_flat_refs( &notify_collection_changed_factory_inst.core, &nccea_factory_type,
                              (void *)&notify_collection_changed_factory_inst.vtbl_activation, 1 );
    /* notify_collection_changed_factory keeps its historical combase tracker arm. */
}

BOOL WINAPI DllMain( HINSTANCE inst, DWORD reason, LPVOID reserved )
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        /* Resolve + seed the package identity (DisplayName -> ApplicationShortName
         * registry value) before the first CoreWindow is created, so windows.ui
         * names the window class (and WM_CLASS) with the package short name. */
        xaml_package_warm();
        uwp_dp_dispatch_init();
        color_helper_objects_init();
        xbh_objects_init();
        fe_binding_objects_init();
        controls_page_objects_init();
        qi_events_objects_init();
        uwp_brush_objects_init();
        core_input_objects_init();
        text_grid_objects_init();
        frame_objects_init();
        application_objects_init();
        xaml_window_objects_init();
        winui_controls_objects_init();
        resource_dict_objects_init();
        swapchain_panel_objects_init();
        uwp_statics_objects_init();
        uwp_statics_controls_objects_init();
        uwp_island_objects_init();
        dp_storyboard_objects_init();
        uwp_factories_objects_init();
        wv2_async_profile_objects_init();
        main_factory_objects_init();
        uwp_xaml_objects_init();
        uwp_depobj_objects_init();
    }
    else if (reason == DLL_PROCESS_DETACH)
        xaml_dispatch_stats_dump();
    return TRUE;
}
