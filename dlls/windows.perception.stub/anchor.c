/*
 * Copyright (C) 2025 Paul Gofman for CodeWeavers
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
#include "wine/debug.h"

#include "private.h"
#include "wine/debug.h"
#include "wine/winrt_tracker_face.h"

WINE_DEFAULT_DEBUG_CHANNEL(perception);

static const struct winrt_type exporter_type;   /* defined at the file tail */

struct exporter
{
    struct winrt_obj core;
    IActivationFactory IActivationFactory_iface;
    ISpatialAnchorExporterStatics ISpatialAnchorExporterStatics_iface;
};

static inline struct exporter *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct exporter, IActivationFactory_iface );
}

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct exporter *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct exporter *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct exporter *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &exporter_type, iid_count, iids );
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    /* LAW 2: caller-freed via WindowsDeleteString, so always a fresh string. */
    return WindowsCreateString( L"Windows.Perception.Spatial.SpatialAnchorExporter",
                                ARRAY_SIZE( L"Windows.Perception.Spatial.SpatialAnchorExporter" ) - 1, class_name );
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

DEFINE_IINSPECTABLE( exporter_statics, ISpatialAnchorExporterStatics, struct exporter, IActivationFactory_iface )

static HRESULT request_access_async( IUnknown *invoker, IUnknown *param, PROPVARIANT *result, BOOL called_async )
{
    result->vt = VT_UI4;
    result->ulVal = SpatialPerceptionAccessStatus_DeniedBySystem;
    return S_OK;
}

static HRESULT WINAPI exporter_statics_GetDefault( ISpatialAnchorExporterStatics *iface, ISpatialAnchorExporter **value )
{
    FIXME( "iface %p, value %p stub.\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI exporter_statics_RequestAccessAsync( ISpatialAnchorExporterStatics *iface, IAsyncOperation_SpatialPerceptionAccessStatus **result )
{
    TRACE( "iface %p, result %p stub.\n", iface, result );
    return async_operation_request_access_create( (IUnknown *)iface, NULL, request_access_async, result );
}

static const struct ISpatialAnchorExporterStaticsVtbl exporter_statics_vtbl =
{
    exporter_statics_QueryInterface,
    exporter_statics_AddRef,
    exporter_statics_Release,
    /* IInspectable methods */
    exporter_statics_GetIids,
    exporter_statics_GetRuntimeClassName,
    exporter_statics_GetTrustLevel,
    /* ISpatialAnchorExporterStatics methods */
    exporter_statics_GetDefault,
    exporter_statics_RequestAccessAsync,
};

static struct exporter exporter_statics =
{
    { NULL },
    {&factory_vtbl},
    {&exporter_statics_vtbl},
};

IActivationFactory *anchor_exporter_factory = &exporter_statics.IActivationFactory_iface;

/* Table-driven IID dispatch (wine/winrt_object.h). */
static const struct winrt_face_entry exporter_faces[] =
{
    { &IID_IActivationFactory, &exporter_statics.IActivationFactory_iface },
    { &IID_ISpatialAnchorExporterStatics, &exporter_statics.ISpatialAnchorExporterStatics_iface },
};

static const struct winrt_type exporter_type =
{
    "Windows.Perception.Spatial.SpatialAnchorExporter",
    exporter_faces,
    ARRAY_SIZE( exporter_faces ),
    WINRT_FLAG_AGILE,
    NULL,   /* activate */
    NULL,   /* destroy: static object, never freed */
};

void anchor_exporter_object_init(void)
{
    winrt_obj_init( &exporter_statics.core, &exporter_type );
}
