/* WinRT Windows.UI Implementation
 *
 * Copyright (C) 2024 Vijay Kiran Kamuju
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
#include "initguid.h"
#include "uiviewsettingsinterop.h"

#include "wine/debug.h"
#include "wine/winrt_tracker_face.h"

WINE_DEFAULT_DEBUG_CHANNEL(ui);

struct uiviewsettings
{
    IUIViewSettings IUIViewSettings_iface;
    struct winrt_obj core;
};

static void WINAPI uiviewsettings_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct uiviewsettings, core ) );
}

static const struct winrt_flat_face_entry uiviewsettings_faces[] =
{
    { &IID_IUIViewSettings, offsetof( struct uiviewsettings, IUIViewSettings_iface ) },
};
static const struct winrt_type uiviewsettings_type =
{
    "Windows.UI.ViewManagement.UIViewSettings",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uiviewsettings_destroy, NULL, 0,
    uiviewsettings_faces, ARRAY_SIZE( uiviewsettings_faces ),
};

static inline struct uiviewsettings *impl_from_IUIViewSettings( IUIViewSettings *iface )
{
    return CONTAINING_RECORD( iface, struct uiviewsettings, IUIViewSettings_iface );
}

static HRESULT WINAPI uiviewsettings_QueryInterface( IUIViewSettings *iface, REFIID iid, void **out )
{
    struct uiviewsettings *impl = impl_from_IUIViewSettings( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI uiviewsettings_AddRef( IUIViewSettings *iface )
{
    struct uiviewsettings *impl = impl_from_IUIViewSettings( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p, ref %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI uiviewsettings_Release( IUIViewSettings *iface )
{
    struct uiviewsettings *impl = impl_from_IUIViewSettings( iface );
    ULONG ref = winrt_obj_release( &impl->core );

    TRACE( "iface %p, ref %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI uiviewsettings_GetIids( IUIViewSettings *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &uiviewsettings_type, iid_count, iids );
}

static HRESULT WINAPI uiviewsettings_GetRuntimeClassName( IUIViewSettings *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI uiviewsettings_GetTrustLevel( IUIViewSettings *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI uiviewsettings_get_UserInteractionMode( IUIViewSettings *iface, enum UserInteractionMode *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = UserInteractionMode_Mouse;
    return S_OK;
}

static const struct IUIViewSettingsVtbl uiviewsettings_vtbl =
{
    uiviewsettings_QueryInterface,
    uiviewsettings_AddRef,
    uiviewsettings_Release,

    /* IInspectable methods */
    uiviewsettings_GetIids,
    uiviewsettings_GetRuntimeClassName,
    uiviewsettings_GetTrustLevel,

    /* IUIViewSettings methods */
    uiviewsettings_get_UserInteractionMode,
};

struct uiviewsettings_statics
{
    IActivationFactory IActivationFactory_iface;
    IUIViewSettingsInterop IUIViewSettingsInterop_iface;
    IUIViewSettingsStatics IUIViewSettingsStatics_iface;
    IUIViewSettings IUIViewSettings_iface;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry uiviewsettings_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct uiviewsettings_statics, IActivationFactory_iface ) },
    { &IID_IUIViewSettingsStatics, offsetof( struct uiviewsettings_statics, IUIViewSettingsStatics_iface ) },
    { &IID_IUIViewSettingsInterop, offsetof( struct uiviewsettings_statics, IUIViewSettingsInterop_iface ) },
    { &IID_IUIViewSettings, offsetof( struct uiviewsettings_statics, IUIViewSettings_iface ) },
};
static const struct winrt_type uiviewsettings_statics_type =
{
    "Windows.UI.ViewManagement.UIViewSettings",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    uiviewsettings_statics_faces, ARRAY_SIZE( uiviewsettings_statics_faces ),
};

static inline struct uiviewsettings_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct uiviewsettings_statics, IActivationFactory_iface );
}

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct uiviewsettings_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct uiviewsettings_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p, ref %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct uiviewsettings_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p, ref %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &uiviewsettings_statics_type, iid_count, iids );
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_UI_ViewManagement_UIViewSettings, lstrlenW( RuntimeClass_Windows_UI_ViewManagement_UIViewSettings ), class_name );
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    *trust_level = FullTrust;
    return S_OK;
}

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    struct uiviewsettings *impl;

    TRACE( "iface %p, instance %p.\n", iface, instance );

    if (!(impl = calloc( 1, sizeof(*impl) )))
    {
        *instance = NULL;
        return E_OUTOFMEMORY;
    }

    impl->IUIViewSettings_iface.lpVtbl = &uiviewsettings_vtbl;
    winrt_obj_init_flat( &impl->core, &uiviewsettings_type, &impl->IUIViewSettings_iface );

    *instance = (IInspectable *)&impl->IUIViewSettings_iface;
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

DEFINE_IINSPECTABLE( ui_viewsettings_interop, IUIViewSettingsInterop, struct uiviewsettings_statics, IActivationFactory_iface );

static HRESULT WINAPI ui_viewsettings_interop_GetForWindow( IUIViewSettingsInterop *iface, HWND window, REFIID riid, void **uiviewsettings )
{
    struct uiviewsettings_statics *impl = impl_from_IUIViewSettingsInterop( iface );

    TRACE( "(window %p, riid %s, uiviewsettings %p)\n", window, debugstr_guid( riid ), uiviewsettings );

    factory_ActivateInstance( &impl->IActivationFactory_iface, (IInspectable **)uiviewsettings );
    return S_OK;
}

static const struct IUIViewSettingsInteropVtbl ui_viewsettings_interop_vtbl =
{
    ui_viewsettings_interop_QueryInterface,
    ui_viewsettings_interop_AddRef,
    ui_viewsettings_interop_Release,

    /* IInspectable methods */
    ui_viewsettings_interop_GetIids,
    ui_viewsettings_interop_GetRuntimeClassName,
    ui_viewsettings_interop_GetTrustLevel,

    /* IUIViewSettingsInterop methods */
    ui_viewsettings_interop_GetForWindow,
};

DEFINE_IINSPECTABLE( ui_viewsettings_statics, IUIViewSettingsStatics, struct uiviewsettings_statics, IActivationFactory_iface );

static HRESULT WINAPI ui_viewsettings_statics_GetForCurrentView( IUIViewSettingsStatics *iface, IUIViewSettings **uiviewsettings )
{
    struct uiviewsettings_statics *impl = impl_from_IUIViewSettingsStatics( iface );

    TRACE( "(uiviewsettings %p)\n", uiviewsettings );

    factory_ActivateInstance( &impl->IActivationFactory_iface, (IInspectable **)uiviewsettings );
    return S_OK;
}

static const struct IUIViewSettingsStaticsVtbl ui_viewsettings_statics_vtbl =
{
    ui_viewsettings_statics_QueryInterface,
    ui_viewsettings_statics_AddRef,
    ui_viewsettings_statics_Release,

    /* IInspectable methods */
    ui_viewsettings_statics_GetIids,
    ui_viewsettings_statics_GetRuntimeClassName,
    ui_viewsettings_statics_GetTrustLevel,

    /* IUIViewSettingsStatics methods */
    ui_viewsettings_statics_GetForCurrentView,
};


/* Windows aggregates the class default interface (IUIViewSettings) on the factory object;
 * the factory is not an instance: method calls fail. */
DEFINE_IINSPECTABLE_( factory_def, IUIViewSettings, struct uiviewsettings_statics, impl_from_IUIViewSettings_factory_def,
                      IUIViewSettings_iface, &impl->IActivationFactory_iface )

static HRESULT WINAPI factory_def_get_UserInteractionMode( IUIViewSettings *iface, UserInteractionMode *value ) { return E_FAIL; }

static const struct IUIViewSettingsVtbl factory_def_vtbl =
{
    factory_def_QueryInterface,
    factory_def_AddRef,
    factory_def_Release,
    factory_def_GetIids,
    factory_def_GetRuntimeClassName,
    factory_def_GetTrustLevel,
    factory_def_get_UserInteractionMode,
};

static struct uiviewsettings_statics uiviewsettings_statics =
{
    {&factory_vtbl},
    {&ui_viewsettings_interop_vtbl},
    {&ui_viewsettings_statics_vtbl},
    {&factory_def_vtbl},
};

void uiviewsettings_object_init( void )
{
    winrt_obj_init_flat_refs( &uiviewsettings_statics.core, &uiviewsettings_statics_type,
                              &uiviewsettings_statics.IActivationFactory_iface, 1 );
}

IActivationFactory *uiviewsettings_factory = &uiviewsettings_statics.IActivationFactory_iface;
