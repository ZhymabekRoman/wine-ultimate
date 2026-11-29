/* WinRT Windows.Management.Deployment.PackageManager Implementation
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


#include "appx_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(appx);

static const GUID IID_IWeakReference_local =
    { 0x00000037, 0x0000, 0x0000, {0xc0,0x00,0x00,0x00,0x00,0x00,0x00,0x46} };
static const GUID IID_IWeakReferenceSource_local =
    { 0x00000038, 0x0000, 0x0000, {0xc0,0x00,0x00,0x00,0x00,0x00,0x00,0x46} };

struct package_catalog_event
{
    IUnknown *handler;
    LONG64 token;
};

struct pkg_cat_weak_ref
{
    IWeakReference IWeakReference_iface;
    IUnknown *object;
    LONG ref_strong;
    LONG ref_weak;
};

struct package_catalog
{
    IPackageCatalog IPackageCatalog_iface;
    IPackageCatalog2 IPackageCatalog2_iface;
    IPackageCatalog3 IPackageCatalog3_iface;
    IWeakReferenceSource IWeakReferenceSource_iface;
    struct pkg_cat_weak_ref *weak_ref;
    LONG ref;
    IPackage *package;
    CRITICAL_SECTION cs;
    struct package_catalog_event *events;
    ULONG event_count;
    ULONG event_capacity;
};

static inline struct pkg_cat_weak_ref *weak_from_iface( IWeakReference *iface )
{
    return CONTAINING_RECORD( iface, struct pkg_cat_weak_ref, IWeakReference_iface );
}

static HRESULT WINAPI pkg_cat_weak_QueryInterface( IWeakReference *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IWeakReference_local ))
    {
        *out = iface;
        IWeakReference_AddRef( iface );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI pkg_cat_weak_AddRef( IWeakReference *iface )
{
    return InterlockedIncrement( &weak_from_iface( iface )->ref_weak );
}

static ULONG WINAPI pkg_cat_weak_Release( IWeakReference *iface )
{
    struct pkg_cat_weak_ref *impl = weak_from_iface( iface );
    ULONG ref = InterlockedDecrement( &impl->ref_weak );
    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI pkg_cat_weak_Resolve( IWeakReference *iface, REFIID iid, IInspectable **out )
{
    struct pkg_cat_weak_ref *impl = weak_from_iface( iface );
    HRESULT hr;
    LONG ref;

    *out = NULL;
    do
    {
        if (!(ref = ReadNoFence( &impl->ref_strong ))) return S_OK;
    } while (ref != InterlockedCompareExchange( &impl->ref_strong, ref + 1, ref ));

    hr = IUnknown_QueryInterface( impl->object, iid, (void **)out );
    IUnknown_Release( impl->object );
    return hr;
}

static const struct IWeakReferenceVtbl pkg_cat_weak_vtbl =
{
    pkg_cat_weak_QueryInterface,
    pkg_cat_weak_AddRef,
    pkg_cat_weak_Release,
    pkg_cat_weak_Resolve,
};

static inline struct package_catalog *impl_from_IPackageCatalog( IPackageCatalog *iface )
{
    return CONTAINING_RECORD( iface, struct package_catalog, IPackageCatalog_iface );
}

static HRESULT WINAPI package_catalog_QueryInterface( IPackageCatalog *iface, REFIID iid, void **out )
{
    struct package_catalog *impl = impl_from_IPackageCatalog( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IPackageCatalog ))
    {
        *out = &impl->IPackageCatalog_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPackageCatalog2 ))
    {
        *out = &impl->IPackageCatalog2_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPackageCatalog3 ))
    {
        *out = &impl->IPackageCatalog3_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IWeakReferenceSource_local ))
    {
        *out = &impl->IWeakReferenceSource_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_catalog_AddRef( IPackageCatalog *iface )
{
    struct package_catalog *impl = impl_from_IPackageCatalog( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    if (impl->weak_ref) InterlockedIncrement( &impl->weak_ref->ref_strong );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI package_catalog_Release( IPackageCatalog *iface )
{
    struct package_catalog *impl = impl_from_IPackageCatalog( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (impl->weak_ref)
    {
        if (!InterlockedDecrement( &impl->weak_ref->ref_strong ))
            IWeakReference_Release( &impl->weak_ref->IWeakReference_iface );
    }
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    if (!ref)
    {
        EnterCriticalSection( &impl->cs );
        for (ULONG i = 0; i < impl->event_count; i++) IUnknown_Release( impl->events[i].handler );
        free( impl->events );
        LeaveCriticalSection( &impl->cs );
        DeleteCriticalSection( &impl->cs );
        if (impl->package) IPackage_Release( impl->package );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI package_catalog_GetIids( IPackageCatalog *iface, ULONG *iid_count, IID **iids )
{
    static const IID *const iids_pc[] = { &IID_IPackageCatalog, &IID_IPackageCatalog2, &IID_IPackageCatalog3 };

    TRACE( "iface %p, iid_count %p, iids %p.\n", iface, iid_count, iids );
    if (!iid_count || !iids) return E_INVALIDARG;
    *iid_count = ARRAY_SIZE(iids_pc);
    if (!(*iids = CoTaskMemAlloc( *iid_count * sizeof(IID) )))
    {
        *iid_count = 0;
        return E_OUTOFMEMORY;
    }
    for (ULONG i = 0; i < *iid_count; i++) *(*iids + i) = *iids_pc[i];
    return S_OK;
}

static HRESULT WINAPI package_catalog_GetRuntimeClassName( IPackageCatalog *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_ApplicationModel_PackageCatalog,
                                wcslen( RuntimeClass_Windows_ApplicationModel_PackageCatalog ),
                                class_name );
}

static HRESULT WINAPI package_catalog_GetTrustLevel( IPackageCatalog *iface, TrustLevel *trust_level )
{
    *trust_level = BaseTrust;
    return S_OK;
}

static LONG64 package_catalog_event_token;

/*
 * Event registration: every add_ records (handler, token) on the catalog,
 * keeps the handler alive, and hands back the token the caller passes to
 * remove_; remove_ of an unknown token is E_INVALIDARG, what Windows answers.
 */
static HRESULT package_catalog_add_event( struct package_catalog *impl, void *handler,
                                          EventRegistrationToken *token )
{
    if (!handler || !token) return E_INVALIDARG;

    EnterCriticalSection( &impl->cs );
    if (impl->event_count == impl->event_capacity)
    {
        ULONG new_cap = impl->event_capacity ? impl->event_capacity * 2 : 16;
        struct package_catalog_event *new_events = realloc( impl->events, new_cap * sizeof(*new_events) );
        if (!new_events)
        {
            LeaveCriticalSection( &impl->cs );
            return E_OUTOFMEMORY;
        }
        impl->events = new_events;
        impl->event_capacity = new_cap;
    }

    IUnknown_AddRef( (IUnknown *)handler );
    impl->events[impl->event_count].handler = (IUnknown *)handler;
    impl->events[impl->event_count].token = InterlockedIncrement64( &package_catalog_event_token );
    token->value = impl->events[impl->event_count].token;
    impl->event_count++;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT package_catalog_remove_event( struct package_catalog *impl, EventRegistrationToken token )
{
    IUnknown *handler = NULL;
    ULONG i;

    EnterCriticalSection( &impl->cs );
    for (i = 0; i < impl->event_count; i++)
    {
        if (impl->events[i].token != token.value) continue;
        handler = impl->events[i].handler;
        impl->events[i] = impl->events[impl->event_count - 1];
        impl->event_count--;
        break;
    }
    LeaveCriticalSection( &impl->cs );
    if (!handler) return E_INVALIDARG;
    IUnknown_Release( handler );
    return S_OK;
}

static HRESULT WINAPI package_catalog_add_PackageStaging( IPackageCatalog *iface, void *handler,
                                                          EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );
    return package_catalog_add_event( impl_from_IPackageCatalog( iface ), handler, token );
}

static HRESULT WINAPI package_catalog_remove_PackageStaging( IPackageCatalog *iface, EventRegistrationToken token )
{
    TRACE( "iface %p, token %#I64x.\n", iface, token.value );
    return package_catalog_remove_event( impl_from_IPackageCatalog( iface ), token );
}

static HRESULT WINAPI package_catalog_add_PackageInstalling( IPackageCatalog *iface, void *handler,
                                                             EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );
    return package_catalog_add_event( impl_from_IPackageCatalog( iface ), handler, token );
}

static HRESULT WINAPI package_catalog_remove_PackageInstalling( IPackageCatalog *iface, EventRegistrationToken token )
{
    TRACE( "iface %p, token %#I64x.\n", iface, token.value );
    return package_catalog_remove_event( impl_from_IPackageCatalog( iface ), token );
}

static HRESULT WINAPI package_catalog_add_PackageUpdating( IPackageCatalog *iface, void *handler,
                                                           EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );
    return package_catalog_add_event( impl_from_IPackageCatalog( iface ), handler, token );
}

static HRESULT WINAPI package_catalog_remove_PackageUpdating( IPackageCatalog *iface, EventRegistrationToken token )
{
    TRACE( "iface %p, token %#I64x.\n", iface, token.value );
    return package_catalog_remove_event( impl_from_IPackageCatalog( iface ), token );
}

static HRESULT WINAPI package_catalog_add_PackageUninstalling( IPackageCatalog *iface, void *handler,
                                                               EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );
    return package_catalog_add_event( impl_from_IPackageCatalog( iface ), handler, token );
}

static HRESULT WINAPI package_catalog_remove_PackageUninstalling( IPackageCatalog *iface, EventRegistrationToken token )
{
    TRACE( "iface %p, token %#I64x.\n", iface, token.value );
    return package_catalog_remove_event( impl_from_IPackageCatalog( iface ), token );
}

static HRESULT WINAPI package_catalog_add_PackageStatusChanged( IPackageCatalog *iface, void *handler,
                                                                EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );
    return package_catalog_add_event( impl_from_IPackageCatalog( iface ), handler, token );
}

static HRESULT WINAPI package_catalog_remove_PackageStatusChanged( IPackageCatalog *iface, EventRegistrationToken token )
{
    TRACE( "iface %p, token %#I64x.\n", iface, token.value );
    return package_catalog_remove_event( impl_from_IPackageCatalog( iface ), token );
}

static const struct IPackageCatalogVtbl package_catalog_vtbl =
{
    package_catalog_QueryInterface,
    package_catalog_AddRef,
    package_catalog_Release,
    /* IInspectable methods */
    package_catalog_GetIids,
    package_catalog_GetRuntimeClassName,
    package_catalog_GetTrustLevel,
    /* IPackageCatalog methods */
    package_catalog_add_PackageStaging,
    package_catalog_remove_PackageStaging,
    package_catalog_add_PackageInstalling,
    package_catalog_remove_PackageInstalling,
    package_catalog_add_PackageUpdating,
    package_catalog_remove_PackageUpdating,
    package_catalog_add_PackageUninstalling,
    package_catalog_remove_PackageUninstalling,
    package_catalog_add_PackageStatusChanged,
    package_catalog_remove_PackageStatusChanged,
};

DEFINE_IINSPECTABLE( package_catalog2, IPackageCatalog2, struct package_catalog, IPackageCatalog_iface );

static HRESULT WINAPI package_catalog2_add_PackageContentGroupStaging( IPackageCatalog2 *iface, void *handler,
                                                                       EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );
    return package_catalog_add_event( CONTAINING_RECORD( iface, struct package_catalog, IPackageCatalog2_iface ),
                                      handler, token );
}

static HRESULT WINAPI package_catalog2_remove_PackageContentGroupStaging( IPackageCatalog2 *iface, EventRegistrationToken token )
{
    TRACE( "iface %p, token %#I64x.\n", iface, token.value );
    return package_catalog_remove_event( CONTAINING_RECORD( iface, struct package_catalog, IPackageCatalog2_iface ),
                                         token );
}

static HRESULT WINAPI package_catalog2_AddOptionalPackageAsync( IPackageCatalog2 *iface, HSTRING name, void **operation )
{
    FIXME( "iface %p, name %s, operation %p stub!\n", iface, debugstr_hstring(name), operation );
    if (!operation) return E_NOTIMPL;
    return create_empty_vectorview_async( operation );
}

static const struct IPackageCatalog2Vtbl package_catalog2_vtbl =
{
    package_catalog2_QueryInterface,
    package_catalog2_AddRef,
    package_catalog2_Release,
    /* IInspectable methods */
    package_catalog2_GetIids,
    package_catalog2_GetRuntimeClassName,
    package_catalog2_GetTrustLevel,
    /* IPackageCatalog2 methods */
    package_catalog2_add_PackageContentGroupStaging,
    package_catalog2_remove_PackageContentGroupStaging,
    package_catalog2_AddOptionalPackageAsync,
};

DEFINE_IINSPECTABLE( package_catalog3, IPackageCatalog3, struct package_catalog, IPackageCatalog_iface );

static HRESULT WINAPI package_catalog3_RemoveOptionalPackagesAsync( IPackageCatalog3 *iface, void *names, void **operation )
{
    FIXME( "iface %p, names %p, operation %p stub!\n", iface, names, operation );
    if (!operation) return E_NOTIMPL;
    return create_empty_vectorview_async( operation );
}

static const struct IPackageCatalog3Vtbl package_catalog3_vtbl =
{
    package_catalog3_QueryInterface,
    package_catalog3_AddRef,
    package_catalog3_Release,
    /* IInspectable methods */
    package_catalog3_GetIids,
    package_catalog3_GetRuntimeClassName,
    package_catalog3_GetTrustLevel,
    /* IPackageCatalog3 methods */
    package_catalog3_RemoveOptionalPackagesAsync,
};

static HRESULT WINAPI pkg_cat_wrs_QueryInterface( IWeakReferenceSource *iface, REFIID iid, void **out )
{
    struct package_catalog *impl = CONTAINING_RECORD( iface, struct package_catalog, IWeakReferenceSource_iface );
    return package_catalog_QueryInterface( &impl->IPackageCatalog_iface, iid, out );
}
static ULONG WINAPI pkg_cat_wrs_AddRef( IWeakReferenceSource *iface )
{
    struct package_catalog *impl = CONTAINING_RECORD( iface, struct package_catalog, IWeakReferenceSource_iface );
    return package_catalog_AddRef( &impl->IPackageCatalog_iface );
}
static ULONG WINAPI pkg_cat_wrs_Release( IWeakReferenceSource *iface )
{
    struct package_catalog *impl = CONTAINING_RECORD( iface, struct package_catalog, IWeakReferenceSource_iface );
    return package_catalog_Release( &impl->IPackageCatalog_iface );
}
static HRESULT WINAPI pkg_cat_wrs_GetWeakReference( IWeakReferenceSource *iface, IWeakReference **weak_ref )
{
    struct package_catalog *impl = CONTAINING_RECORD( iface, struct package_catalog, IWeakReferenceSource_iface );
    *weak_ref = &impl->weak_ref->IWeakReference_iface;
    IWeakReference_AddRef( *weak_ref );
    return S_OK;
}
static const struct IWeakReferenceSourceVtbl pkg_cat_wrs_vtbl =
{
    pkg_cat_wrs_QueryInterface,
    pkg_cat_wrs_AddRef,
    pkg_cat_wrs_Release,
    pkg_cat_wrs_GetWeakReference,
};

static HRESULT package_catalog_create( IPackage *package, IPackageCatalog **out )
{
    struct package_catalog *impl;

    if (!out) return E_INVALIDARG;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    if (!(impl->weak_ref = calloc( 1, sizeof(*impl->weak_ref) )))
    {
        free( impl );
        return E_OUTOFMEMORY;
    }
    impl->weak_ref->IWeakReference_iface.lpVtbl = &pkg_cat_weak_vtbl;
    impl->weak_ref->object = (IUnknown *)&impl->IPackageCatalog_iface;
    impl->weak_ref->ref_strong = 1;
    impl->weak_ref->ref_weak = 1;
    if (!(impl->events = calloc( 16, sizeof(*impl->events) )))
    {
        free( impl->weak_ref );
        free( impl );
        return E_OUTOFMEMORY;
    }
    impl->event_capacity = 16;
    InitializeCriticalSection( &impl->cs );

    impl->IPackageCatalog_iface.lpVtbl = &package_catalog_vtbl;
    impl->IPackageCatalog2_iface.lpVtbl = &package_catalog2_vtbl;
    impl->IPackageCatalog3_iface.lpVtbl = &package_catalog3_vtbl;
    impl->IWeakReferenceSource_iface.lpVtbl = &pkg_cat_wrs_vtbl;
    impl->ref = 1;
    if (package)
    {
        impl->package = package;
        IPackage_AddRef( package );
    }

    *out = &impl->IPackageCatalog_iface;
    return S_OK;
}

struct package_catalog_statics
{
    IActivationFactory IActivationFactory_iface;
    IPackageCatalogStatics IPackageCatalogStatics_iface;
    IPackageCatalogStatics2 IPackageCatalogStatics2_iface;
    LONG ref;
};

static inline struct package_catalog_statics *impl_catalog_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct package_catalog_statics, IActivationFactory_iface );
}

static HRESULT WINAPI package_catalog_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct package_catalog_statics *impl = impl_catalog_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &impl->IActivationFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPackageCatalogStatics ))
    {
        *out = &impl->IPackageCatalogStatics_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPackageCatalogStatics2 ))
    {
        *out = &impl->IPackageCatalogStatics2_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_catalog_factory_AddRef( IActivationFactory *iface )
{
    struct package_catalog_statics *impl = impl_catalog_from_IActivationFactory( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI package_catalog_factory_Release( IActivationFactory *iface )
{
    struct package_catalog_statics *impl = impl_catalog_from_IActivationFactory( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI package_catalog_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI package_catalog_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI package_catalog_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI package_catalog_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    IPackageCatalog *catalog;
    HRESULT hr;

    TRACE( "iface %p, instance %p.\n", iface, instance );

    if (FAILED( (hr = package_catalog_create( NULL, &catalog )) ))
    {
        *instance = NULL;
        return hr;
    }
    *instance = (IInspectable *)catalog;
    return S_OK;
}

static const struct IActivationFactoryVtbl package_catalog_factory_vtbl =
{
    package_catalog_factory_QueryInterface,
    package_catalog_factory_AddRef,
    package_catalog_factory_Release,
    /* IInspectable methods */
    package_catalog_factory_GetIids,
    package_catalog_factory_GetRuntimeClassName,
    package_catalog_factory_GetTrustLevel,
    /* IActivationFactory methods */
    package_catalog_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( package_catalog_statics, IPackageCatalogStatics, struct package_catalog_statics, IActivationFactory_iface );

static HRESULT WINAPI package_catalog_statics_OpenForCurrentPackage( IPackageCatalogStatics *iface, IPackageCatalog **catalog )
{
    WCHAR full[PACKAGE_FULL_NAME_MAX_LENGTH + 1];
    UINT32 len = ARRAY_SIZE(full);
    IPackage *package = NULL;
    HRESULT hr;

    TRACE( "iface %p, catalog %p.\n", iface, catalog );

    if (!catalog) return E_INVALIDARG;
    /* the catalog is scoped to the running package: kernelbase's identity
     * API names it, and its registration is the record the catalog carries.
     * An unpackaged process has no identity and gets the scope-less catalog. */
    if (!GetCurrentPackageFullName( &len, full ))
        find_package_by_full_name( full, &package );
    hr = package_catalog_create( package, catalog );
    if (package) IPackage_Release( package );
    return hr;
}

static HRESULT WINAPI package_catalog_statics_OpenForCurrentUser( IPackageCatalogStatics *iface, IPackageCatalog **catalog )
{
    TRACE( "iface %p, catalog %p.\n", iface, catalog );
    return package_catalog_create( NULL, catalog );
}

static HRESULT WINAPI package_catalog_statics_OpenForPackage( IPackageCatalogStatics *iface, IPackage *package, IPackageCatalog **catalog )
{
    TRACE( "iface %p, package %p, catalog %p.\n", iface, package, catalog );
    return package_catalog_create( package, catalog );
}

static const struct IPackageCatalogStaticsVtbl package_catalog_statics_vtbl =
{
    package_catalog_statics_QueryInterface,
    package_catalog_statics_AddRef,
    package_catalog_statics_Release,
    /* IInspectable methods */
    package_catalog_statics_GetIids,
    package_catalog_statics_GetRuntimeClassName,
    package_catalog_statics_GetTrustLevel,
    /* IPackageCatalogStatics methods */
    package_catalog_statics_OpenForCurrentPackage,
    package_catalog_statics_OpenForCurrentUser,
    package_catalog_statics_OpenForPackage,
};

DEFINE_IINSPECTABLE( package_catalog_statics2, IPackageCatalogStatics2, struct package_catalog_statics, IActivationFactory_iface );

static HRESULT WINAPI package_catalog_statics2_OpenForPackage( IPackageCatalogStatics2 *iface, IPackage *package, IPackageCatalog **catalog )
{
    TRACE( "iface %p, package %p, catalog %p.\n", iface, package, catalog );
    return package_catalog_create( package, catalog );
}

static const struct IPackageCatalogStatics2Vtbl package_catalog_statics2_vtbl =
{
    package_catalog_statics2_QueryInterface,
    package_catalog_statics2_AddRef,
    package_catalog_statics2_Release,
    /* IInspectable methods */
    package_catalog_statics2_GetIids,
    package_catalog_statics2_GetRuntimeClassName,
    package_catalog_statics2_GetTrustLevel,
    /* IPackageCatalogStatics2 methods */
    package_catalog_statics2_OpenForPackage,
};

static struct package_catalog_statics package_catalog_statics =
{
    {&package_catalog_factory_vtbl},
    {&package_catalog_statics_vtbl},
    {&package_catalog_statics2_vtbl},
    1,
};

IActivationFactory *package_catalog_factory = &package_catalog_statics.IActivationFactory_iface;
