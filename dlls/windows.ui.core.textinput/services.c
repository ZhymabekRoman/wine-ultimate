/*
 * Copyright 2026 Alistair Leslie-Hughes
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

WINE_DEFAULT_DEBUG_CHANNEL(coreinputview);

extern const struct ICoreTextEditContextVtbl core_text_edit_context_vtbl;

struct core_text_services_manager_statics
{
    IActivationFactory IActivationFactory_iface;
    ICoreTextServicesManagerStatics ICoreTextServicesManagerStatics_iface;
    struct winrt_obj core;
};

struct core_text_services_manager
{
    ICoreTextServicesManager ICoreTextServicesManager_iface;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry core_text_services_manager_statics_faces[] =
{
    { &IID_IActivationFactory,
      offsetof( struct core_text_services_manager_statics, IActivationFactory_iface ) },
    { &IID_ICoreTextServicesManagerStatics,
      offsetof( struct core_text_services_manager_statics, ICoreTextServicesManagerStatics_iface ) },
};
static const struct winrt_type core_text_services_manager_statics_type =
{
    "Windows.UI.Text.Core.CoreTextServicesManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    core_text_services_manager_statics_faces,
    ARRAY_SIZE( core_text_services_manager_statics_faces ),
};

static void WINAPI core_text_services_manager_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct core_text_services_manager, core ) );
}

static const struct winrt_flat_face_entry core_text_services_manager_faces[] =
{
    { &IID_ICoreTextServicesManager,
      offsetof( struct core_text_services_manager, ICoreTextServicesManager_iface ) },
};
static const struct winrt_type core_text_services_manager_type =
{
    "Windows.UI.Text.Core.CoreTextServicesManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, core_text_services_manager_destroy, NULL, 0,
    core_text_services_manager_faces, ARRAY_SIZE( core_text_services_manager_faces ),
};

static struct core_text_services_manager_statics core_text_services_manager_statics;

static inline struct core_text_services_manager_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct core_text_services_manager_statics, IActivationFactory_iface );
}

static inline struct core_text_services_manager *impl_from_ICoreTextServicesManager( ICoreTextServicesManager *iface )
{
    return CONTAINING_RECORD( iface, struct core_text_services_manager, ICoreTextServicesManager_iface );
}


static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    TRACE( "xiface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &core_text_services_manager_statics.core, iface, iid, out );
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    ULONG ref = winrt_obj_addref( &core_text_services_manager_statics.core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    ULONG ref = winrt_obj_release( &core_text_services_manager_statics.core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &core_text_services_manager_statics_type, iid_count, iids );
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_UI_Text_Core_CoreTextServicesManager,
                               wcslen( RuntimeClass_Windows_UI_Text_Core_CoreTextServicesManager ),
                               class_name );
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    FIXME( "iface %p, instance %p stub!\n", iface, instance );
    return S_OK;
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



static HRESULT WINAPI core_text_services_manager_QueryInterface( ICoreTextServicesManager *iface, REFIID iid, void **out )
{
    struct core_text_services_manager *impl = impl_from_ICoreTextServicesManager( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI core_text_services_manager_AddRef( ICoreTextServicesManager *iface )
{
    struct core_text_services_manager *impl = impl_from_ICoreTextServicesManager( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI core_text_services_manager_Release( ICoreTextServicesManager *iface )
{
    struct core_text_services_manager *impl = impl_from_ICoreTextServicesManager( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI core_text_services_manager_GetIids( ICoreTextServicesManager *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &core_text_services_manager_type, iid_count, iids );
}

static HRESULT WINAPI core_text_services_manager_GetRuntimeClassName( ICoreTextServicesManager *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_UI_Text_Core_CoreTextServicesManager,
                               wcslen( RuntimeClass_Windows_UI_Text_Core_CoreTextServicesManager ),
                               class_name );
}

static HRESULT WINAPI core_text_services_manager_GetTrustLevel( ICoreTextServicesManager *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p not stub!\n", iface, trust_level );
    *trust_level = FullTrust;
    return S_OK;
}
static HRESULT WINAPI core_text_services_manager_get_InputLanguage( ICoreTextServicesManager *iface, ILanguage **value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI core_text_services_manager_add_InputLanguageChanged( ICoreTextServicesManager *iface, ITypedEventHandler_CoreTextServicesManager_IInspectable *handler, EventRegistrationToken* cookie )
{
    FIXME( "iface %p, handler %p, cookie %p stub!\n", iface, handler, cookie );
    return E_NOTIMPL;
}

static HRESULT WINAPI core_text_services_manager_remove_InputLanguageChanged( ICoreTextServicesManager *iface, EventRegistrationToken cookie )
{
    FIXME( "iface %p stub!\n", iface );
    return E_NOTIMPL;
}

static HRESULT WINAPI core_text_services_manager_CreateEditContext( ICoreTextServicesManager *iface, ICoreTextEditContext **value )
{
    TRACE( "iface %p out %p\n", iface, value );
    return core_text_edit_context_create( value );
}

static const struct ICoreTextServicesManagerVtbl core_text_services_manager_vtbl =
{
    core_text_services_manager_QueryInterface,
    core_text_services_manager_AddRef,
    core_text_services_manager_Release,
    /* IInspectable methods */
    core_text_services_manager_GetIids,
    core_text_services_manager_GetRuntimeClassName,
    core_text_services_manager_GetTrustLevel,
    /* ICoreTextServicesManager methods */
    core_text_services_manager_get_InputLanguage,
    core_text_services_manager_add_InputLanguageChanged,
    core_text_services_manager_remove_InputLanguageChanged,
    core_text_services_manager_CreateEditContext
};

DEFINE_IINSPECTABLE( core_text_services_manager_statics, ICoreTextServicesManagerStatics, struct core_text_services_manager_statics, IActivationFactory_iface )

static HRESULT WINAPI core_text_services_manager_statics_GetForCurrentView( ICoreTextServicesManagerStatics *iface, ICoreTextServicesManager **out )
{
    struct core_text_services_manager *manager;

    TRACE( "iface %p out %p\n", iface, out );

    if (!(manager = calloc( 1, sizeof(*manager) ))) return E_OUTOFMEMORY;

    manager->ICoreTextServicesManager_iface.lpVtbl = &core_text_services_manager_vtbl;
    winrt_obj_init_flat( &manager->core, &core_text_services_manager_type,
                         &manager->ICoreTextServicesManager_iface );

    *out = &manager->ICoreTextServicesManager_iface;

    return S_OK;
}

static const struct ICoreTextServicesManagerStaticsVtbl core_text_services_manager_statics_vtbl =
{
    core_text_services_manager_statics_QueryInterface,
    core_text_services_manager_statics_AddRef,
    core_text_services_manager_statics_Release,
    /* IInspectable methods */
    core_text_services_manager_statics_GetIids,
    core_text_services_manager_statics_GetRuntimeClassName,
    core_text_services_manager_statics_GetTrustLevel,
    /* ICoreTextServicesManagerStatics methods */
    core_text_services_manager_statics_GetForCurrentView
};

static struct core_text_services_manager_statics core_text_services_manager_statics =
{
    {&factory_vtbl},
    {&core_text_services_manager_statics_vtbl},
};

void core_text_services_object_init( void )
{
    winrt_obj_init_flat( &core_text_services_manager_statics.core,
                         &core_text_services_manager_statics_type,
                         &core_text_services_manager_statics.IActivationFactory_iface );
}

IActivationFactory *core_text_services_manager_factory = &core_text_services_manager_statics.IActivationFactory_iface;
