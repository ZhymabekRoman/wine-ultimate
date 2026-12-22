/* WinRT Windows.UI Implementation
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

#include "initguid.h"
#include "private.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(ui);

HRESULT WINAPI DllGetClassObject( REFCLSID clsid, REFIID riid, void **out )
{
    FIXME( "clsid %s, riid %s, out %p stub!\n", debugstr_guid(clsid), debugstr_guid(riid), out );
    return CLASS_E_CLASSNOTAVAILABLE;
}

/* Windows.UI.Colors */
struct colors_obj { const void **vtbl; };
static struct colors_obj colors_statics_obj;
static struct colors_obj colors_factory_obj;
static HRESULT WINAPI colors_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    TRACE( "iface %p, iid %s, out %p\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IColorsStatics ))
    {
        *out = &colors_statics_obj;
        IActivationFactory_AddRef( iface );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = iface;
        IActivationFactory_AddRef( iface );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI colors_factory_AddRef( IActivationFactory *iface ) { return 2; }
static ULONG WINAPI colors_factory_Release( IActivationFactory *iface ) { return 1; }
static HRESULT WINAPI colors_factory_GetIids( IActivationFactory *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI colors_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Colors", 17, name );
}
static HRESULT WINAPI colors_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI colors_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    if (instance) *instance = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI colors_get_color( void *iface, struct Color *value )
{
    if (!value) return E_POINTER;
    value->A = 255;
    value->R = 0;
    value->G = 0;
    value->B = 0;
    return S_OK;
}
static HRESULT WINAPI colors_statics_QueryInterface( void *iface, REFIID iid, void **out )
{
    return colors_factory_QueryInterface( (IActivationFactory *)&colors_factory_obj, iid, out );
}
static const void *colors_statics_vtbl[] =
{
    colors_statics_QueryInterface,
    colors_factory_AddRef,
    colors_factory_Release,
    colors_factory_GetIids,
    colors_factory_GetRuntimeClassName,
    colors_factory_GetTrustLevel,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
    colors_get_color, colors_get_color, colors_get_color, colors_get_color,
};
static struct colors_obj colors_statics_obj = { colors_statics_vtbl };
static const void *colors_factory_vtbl[] =
{
    colors_factory_QueryInterface,
    colors_factory_AddRef,
    colors_factory_Release,
    colors_factory_GetIids,
    colors_factory_GetRuntimeClassName,
    colors_factory_GetTrustLevel,
    colors_factory_ActivateInstance,
};
static struct colors_obj colors_factory_obj = { colors_factory_vtbl };
static IActivationFactory *colors_factory = (IActivationFactory *)&colors_factory_obj;

/* Windows.UI.Core.Preview.SystemNavigationManagerPreview */
static const GUID IID_ISystemNavigationManagerPreviewStatics = {0x0e971360, 0xdf74, 0x4bce, {0x84, 0xcb, 0xbd, 0x11, 0x81, 0xac, 0x0a, 0x71}};
static const GUID IID_ISystemNavigationManagerPreview = {0xec5f0488, 0x6425, 0x4777, {0xa5, 0x36, 0xcb, 0x56, 0x34, 0x42, 0x7f, 0x0d}};

static HRESULT WINAPI sys_nav_preview_QueryInterface( void *iface, REFIID iid, void **out )
{
    TRACE( "iface %p, iid %s, out %p\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_ISystemNavigationManagerPreview ))
    {
        *out = iface;
        IUnknown_AddRef( (IUnknown *)*out );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI sys_nav_preview_AddRef( void *iface ) { return 2; }
static ULONG WINAPI sys_nav_preview_Release( void *iface ) { return 1; }
static HRESULT WINAPI sys_nav_preview_GetIids( void *iface, ULONG *count, IID **iids )
{
    IID *array;
    if (!count || !iids) return E_POINTER;
    array = CoTaskMemAlloc( sizeof(IID) );
    if (!array) return E_OUTOFMEMORY;
    array[0] = IID_ISystemNavigationManagerPreview;
    *count = 1;
    *iids = array;
    return S_OK;
}
static HRESULT WINAPI sys_nav_preview_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Core.Preview.SystemNavigationManagerPreview", 54, name );
}
static HRESULT WINAPI sys_nav_preview_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI sys_nav_preview_add_CloseRequested( void *iface, void *handler, UINT64 *token )
{
    TRACE( "iface %p, handler %p, token %p\n", iface, handler, token );
    if (token) *token = 1;
    return S_OK;
}
static HRESULT WINAPI sys_nav_preview_remove_CloseRequested( void *iface, UINT64 token )
{
    TRACE( "iface %p, token %s\n", iface, wine_dbgstr_longlong(token) );
    return S_OK;
}
static const void *sys_nav_preview_vtbl[] =
{
    sys_nav_preview_QueryInterface,
    sys_nav_preview_AddRef,
    sys_nav_preview_Release,
    sys_nav_preview_GetIids,
    sys_nav_preview_GetRuntimeClassName,
    sys_nav_preview_GetTrustLevel,
    sys_nav_preview_add_CloseRequested,
    sys_nav_preview_remove_CloseRequested,
};
static struct { const void **vtbl; } sys_nav_preview_obj = { sys_nav_preview_vtbl };

static HRESULT WINAPI sys_nav_preview_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    TRACE( "iface %p, iid %s, out %p\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ) ||
        IsEqualGUID( iid, &IID_ISystemNavigationManagerPreviewStatics ))
    {
        *out = iface;
        IActivationFactory_AddRef( iface );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ISystemNavigationManagerPreview ))
    {
        *out = &sys_nav_preview_obj;
        IUnknown_AddRef( (IUnknown *)*out );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI sys_nav_preview_factory_AddRef( IActivationFactory *iface ) { return 2; }
static ULONG WINAPI sys_nav_preview_factory_Release( IActivationFactory *iface ) { return 1; }
static HRESULT WINAPI sys_nav_preview_factory_GetIids( IActivationFactory *iface, ULONG *count, IID **iids )
{
    IID *array;
    if (!count || !iids) return E_POINTER;
    array = CoTaskMemAlloc( sizeof(IID) );
    if (!array) return E_OUTOFMEMORY;
    array[0] = IID_ISystemNavigationManagerPreviewStatics;
    *count = 1;
    *iids = array;
    return S_OK;
}
static HRESULT WINAPI sys_nav_preview_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Core.Preview.SystemNavigationManagerPreview", 54, name );
}
static HRESULT WINAPI sys_nav_preview_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI sys_nav_preview_factory_GetForCurrentView( void *iface, void **out )
{
    TRACE( "iface %p, out %p\n", iface, out );
    if (!out) return E_POINTER;
    *out = &sys_nav_preview_obj;
    return S_OK;
}
static const void *sys_nav_preview_factory_vtbl[] =
{
    sys_nav_preview_factory_QueryInterface,
    sys_nav_preview_factory_AddRef,
    sys_nav_preview_factory_Release,
    sys_nav_preview_factory_GetIids,
    sys_nav_preview_factory_GetRuntimeClassName,
    sys_nav_preview_factory_GetTrustLevel,
    sys_nav_preview_factory_GetForCurrentView, /* slot 6: ActivateInstance / GetForCurrentView */
    sys_nav_preview_factory_GetForCurrentView, /* slot 7 */
};
static struct { const void **vtbl; } sys_nav_preview_factory_obj = { sys_nav_preview_factory_vtbl };
static IActivationFactory *sys_nav_preview_factory = (IActivationFactory *)&sys_nav_preview_factory_obj;

/* Windows.UI.Core.SystemNavigationManager */
static const GUID IID_ISystemNavigationManagerStatics = {0xdc52b5ce, 0xbee0, 0x4305, {0x8c, 0x54, 0x68, 0x22, 0x8e, 0xd6, 0x83, 0xb5}};
static const GUID IID_ISystemNavigationManager = {0x93023118, 0xcf50, 0x42a6, {0x97, 0x06, 0x69, 0x10, 0x7f, 0xa1, 0x22, 0xe1}};
static const GUID IID_ISystemNavigationManager2 = {0x8c510401, 0x67be, 0x49ae, {0x95, 0x09, 0x67, 0x1c, 0x1e, 0x54, 0xa3, 0x89}};

struct sys_nav
{
    const void **vtbl1;
    const void **vtbl2;
};

static struct sys_nav sys_nav_obj;

static HRESULT WINAPI sys_nav_QueryInterface( void *iface, REFIID iid, void **out )
{
    TRACE( "iface %p, iid %s, out %p\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_ISystemNavigationManager ))
    {
        *out = &sys_nav_obj.vtbl1;
        IUnknown_AddRef( (IUnknown *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ISystemNavigationManager2 ))
    {
        *out = &sys_nav_obj.vtbl2;
        IUnknown_AddRef( (IUnknown *)*out );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI sys_nav_AddRef( void *iface ) { return 2; }
static ULONG WINAPI sys_nav_Release( void *iface ) { return 1; }
static HRESULT WINAPI sys_nav_GetIids( void *iface, ULONG *count, IID **iids )
{
    IID *array;
    if (!count || !iids) return E_POINTER;
    array = CoTaskMemAlloc( sizeof(IID) * 2 );
    if (!array) return E_OUTOFMEMORY;
    array[0] = IID_ISystemNavigationManager;
    array[1] = IID_ISystemNavigationManager2;
    *count = 2;
    *iids = array;
    return S_OK;
}
static HRESULT WINAPI sys_nav_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Core.SystemNavigationManager", 39, name );
}
static HRESULT WINAPI sys_nav_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI sys_nav_add_BackRequested( void *iface, void *handler, UINT64 *token )
{
    TRACE( "iface %p, handler %p, token %p\n", iface, handler, token );
    if (token) *token = 1;
    return S_OK;
}
static HRESULT WINAPI sys_nav_remove_BackRequested( void *iface, UINT64 token )
{
    TRACE( "iface %p, token %s\n", iface, wine_dbgstr_longlong(token) );
    return S_OK;
}
static HRESULT WINAPI sys_nav2_get_AppViewBackButtonVisibility( void *iface, int *value )
{
    TRACE( "iface %p, value %p\n", iface, value );
    if (value) *value = 1; /* Collapsed */
    return S_OK;
}
static HRESULT WINAPI sys_nav2_put_AppViewBackButtonVisibility( void *iface, int value )
{
    TRACE( "iface %p, value %d\n", iface, value );
    return S_OK;
}
static const void *sys_nav1_vtbl[] =
{
    sys_nav_QueryInterface,
    sys_nav_AddRef,
    sys_nav_Release,
    sys_nav_GetIids,
    sys_nav_GetRuntimeClassName,
    sys_nav_GetTrustLevel,
    sys_nav_add_BackRequested,
    sys_nav_remove_BackRequested,
};
static const void *sys_nav2_vtbl[] =
{
    sys_nav_QueryInterface,
    sys_nav_AddRef,
    sys_nav_Release,
    sys_nav_GetIids,
    sys_nav_GetRuntimeClassName,
    sys_nav_GetTrustLevel,
    sys_nav2_get_AppViewBackButtonVisibility,
    sys_nav2_put_AppViewBackButtonVisibility,
};
static struct sys_nav sys_nav_obj = { sys_nav1_vtbl, sys_nav2_vtbl };

static HRESULT WINAPI sys_nav_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    TRACE( "iface %p, iid %s, out %p\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ) ||
        IsEqualGUID( iid, &IID_ISystemNavigationManagerStatics ))
    {
        *out = iface;
        IActivationFactory_AddRef( iface );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ISystemNavigationManager ))
    {
        *out = &sys_nav_obj.vtbl1;
        IUnknown_AddRef( (IUnknown *)*out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ISystemNavigationManager2 ))
    {
        *out = &sys_nav_obj.vtbl2;
        IUnknown_AddRef( (IUnknown *)*out );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI sys_nav_factory_AddRef( IActivationFactory *iface ) { return 2; }
static ULONG WINAPI sys_nav_factory_Release( IActivationFactory *iface ) { return 1; }
static HRESULT WINAPI sys_nav_factory_GetIids( IActivationFactory *iface, ULONG *count, IID **iids )
{
    IID *array;
    if (!count || !iids) return E_POINTER;
    array = CoTaskMemAlloc( sizeof(IID) );
    if (!array) return E_OUTOFMEMORY;
    array[0] = IID_ISystemNavigationManagerStatics;
    *count = 1;
    *iids = array;
    return S_OK;
}
static HRESULT WINAPI sys_nav_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Core.SystemNavigationManager", 39, name );
}
static HRESULT WINAPI sys_nav_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI sys_nav_factory_GetForCurrentView( void *iface, void **out )
{
    TRACE( "iface %p, out %p\n", iface, out );
    if (!out) return E_POINTER;
    *out = &sys_nav_obj.vtbl1;
    return S_OK;
}
static const void *sys_nav_factory_vtbl[] =
{
    sys_nav_factory_QueryInterface,
    sys_nav_factory_AddRef,
    sys_nav_factory_Release,
    sys_nav_factory_GetIids,
    sys_nav_factory_GetRuntimeClassName,
    sys_nav_factory_GetTrustLevel,
    sys_nav_factory_GetForCurrentView, /* slot 6 */
    sys_nav_factory_GetForCurrentView, /* slot 7 */
};
static struct { const void **vtbl; } sys_nav_factory_obj = { sys_nav_factory_vtbl };
static IActivationFactory *sys_nav_factory = (IActivationFactory *)&sys_nav_factory_obj;

/* Windows.UI.ApplicationSettings.SettingsCommand */
static const GUID IID_ISettingsCommandFactory_local =
    { 0x68e15b33, 0x1c83, 0x433a, { 0xaa, 0x5a, 0xce, 0xee, 0xa5, 0xbd, 0x47, 0x64 } };
static const GUID IID_ISettingsCommandStatics_local =
    { 0x749ae954, 0x2f69, 0x4b17, { 0x8a, 0xba, 0xd0, 0x5c, 0xe5, 0x77, 0x8e, 0x46 } };
static const GUID IID_IUICommand_local =
    { 0x4ff93a75, 0x4145, 0x47ff, { 0xac, 0x7f, 0xdf, 0xf1, 0xc1, 0xfa, 0x5b, 0x0f } };

struct settings_cmd_obj
{
    const void **vtbl;
    LONG ref;
    HSTRING label;
    IInspectable *id;
    IUnknown *handler;
};

static HRESULT WINAPI settings_cmd_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct settings_cmd_obj *impl = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IUICommand_local ))
    {
        InterlockedIncrement( &impl->ref );
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI settings_cmd_AddRef( void *iface )
{
    struct settings_cmd_obj *impl = iface;
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI settings_cmd_Release( void *iface )
{
    struct settings_cmd_obj *impl = iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        if (impl->label) WindowsDeleteString( impl->label );
        if (impl->id) IInspectable_Release( impl->id );
        if (impl->handler) IUnknown_Release( impl->handler );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI settings_cmd_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI settings_cmd_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.ApplicationSettings.SettingsCommand", 46, name );
}

static HRESULT WINAPI settings_cmd_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI settings_cmd_get_Label( void *iface, HSTRING *value )
{
    struct settings_cmd_obj *impl = iface;
    return WindowsDuplicateString( impl->label, value );
}

static HRESULT WINAPI settings_cmd_put_Label( void *iface, HSTRING value )
{
    struct settings_cmd_obj *impl = iface;
    if (impl->label) WindowsDeleteString( impl->label );
    impl->label = NULL;
    return value ? WindowsDuplicateString( value, &impl->label ) : S_OK;
}

static HRESULT WINAPI settings_cmd_get_Invoked( void *iface, IUnknown **value )
{
    struct settings_cmd_obj *impl = iface;
    if (!value) return E_POINTER;
    *value = impl->handler;
    if (*value) IUnknown_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI settings_cmd_put_Invoked( void *iface, IUnknown *value )
{
    struct settings_cmd_obj *impl = iface;
    if (impl->handler) IUnknown_Release( impl->handler );
    impl->handler = value;
    if (value) IUnknown_AddRef( value );
    return S_OK;
}

static HRESULT WINAPI settings_cmd_get_Id( void *iface, IInspectable **value )
{
    struct settings_cmd_obj *impl = iface;
    if (!value) return E_POINTER;
    *value = impl->id;
    if (*value) IInspectable_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI settings_cmd_put_Id( void *iface, IInspectable *value )
{
    struct settings_cmd_obj *impl = iface;
    if (impl->id) IInspectable_Release( impl->id );
    impl->id = value;
    if (value) IInspectable_AddRef( value );
    return S_OK;
}

static const void *settings_cmd_vtbl[] =
{
    settings_cmd_QueryInterface,
    settings_cmd_AddRef,
    settings_cmd_Release,
    settings_cmd_GetIids,
    settings_cmd_GetRuntimeClassName,
    settings_cmd_GetTrustLevel,
    settings_cmd_get_Label,
    settings_cmd_put_Label,
    settings_cmd_get_Invoked,
    settings_cmd_put_Invoked,
    settings_cmd_get_Id,
    settings_cmd_put_Id,
};

static HRESULT settings_cmd_create( IInspectable *id, HSTRING label, IUnknown *handler, void **out )
{
    struct settings_cmd_obj *obj;
    if (!out) return E_POINTER;
    if (!(obj = calloc( 1, sizeof(*obj) ))) return E_OUTOFMEMORY;
    obj->vtbl = settings_cmd_vtbl;
    obj->ref = 1;
    if (label) WindowsDuplicateString( label, &obj->label );
    if (id) { obj->id = id; IInspectable_AddRef( id ); }
    if (handler) { obj->handler = handler; IUnknown_AddRef( handler ); }
    *out = obj;
    return S_OK;
}

/* Windows.UI.Shell.TaskbarManager */
static const GUID IID_ITaskbarManagerStatics_local =
    { 0xdb32ab74, 0xde52, 0x4fe6, { 0xb7, 0xb6, 0x95, 0xff, 0x9f, 0x83, 0x95, 0xdf } };
static const GUID IID_ITaskbarManager_local =
    { 0x87490a19, 0x1ad9, 0x49f4, { 0xb2, 0xe8, 0x86, 0x73, 0x8d, 0xc5, 0xac, 0x40 } };

struct taskbar_mgr_obj { const void **vtbl; LONG ref; };
static const void *taskbar_mgr_vtbl[];

static HRESULT WINAPI taskbar_mgr_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_ITaskbarManager_local ))
    {
        *out = iface;
        InterlockedIncrement( &((struct taskbar_mgr_obj *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI taskbar_mgr_AddRef( void *iface ) { return InterlockedIncrement( &((struct taskbar_mgr_obj *)iface)->ref ); }
static ULONG WINAPI taskbar_mgr_Release( void *iface )
{
    struct taskbar_mgr_obj *obj = iface;
    ULONG r = InterlockedDecrement( &obj->ref );
    if (!r) free( obj );
    return r;
}
static HRESULT WINAPI taskbar_mgr_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI taskbar_mgr_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.Shell.TaskbarManager", 31, n );
}
static HRESULT WINAPI taskbar_mgr_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT WINAPI taskbar_mgr_get_IsSupported( void *iface, boolean *val ) { if (val) *val = FALSE; return S_OK; }
static HRESULT WINAPI taskbar_mgr_get_IsPinningAllowed( void *iface, boolean *val ) { if (val) *val = FALSE; return S_OK; }
static HRESULT WINAPI taskbar_mgr_stub_async( void *iface, void **op ) { if (op) *op = NULL; return E_NOTIMPL; }
static HRESULT WINAPI taskbar_mgr_stub_entry_async( void *iface, void *entry, void **op ) { if (op) *op = NULL; return E_NOTIMPL; }

static const void *taskbar_mgr_vtbl[] =
{
    taskbar_mgr_QI,
    taskbar_mgr_AddRef,
    taskbar_mgr_Release,
    taskbar_mgr_GetIids,
    taskbar_mgr_GetRuntimeClassName,
    taskbar_mgr_GetTrustLevel,
    taskbar_mgr_get_IsSupported,
    taskbar_mgr_get_IsPinningAllowed,
    taskbar_mgr_stub_async,
    taskbar_mgr_stub_entry_async,
    taskbar_mgr_stub_async,
    taskbar_mgr_stub_entry_async,
};

static HRESULT taskbar_mgr_create( void **out )
{
    struct taskbar_mgr_obj *obj;
    if (!out) return E_POINTER;
    if (!(obj = calloc( 1, sizeof(*obj) ))) return E_OUTOFMEMORY;
    obj->vtbl = taskbar_mgr_vtbl;
    obj->ref = 1;
    *out = obj;
    return S_OK;
}

static HRESULT WINAPI taskbar_mgr_factory_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ) ||
        IsEqualGUID( iid, &IID_ITaskbarManagerStatics_local ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI taskbar_mgr_factory_AddRef( IActivationFactory *iface ) { return 2; }
static ULONG WINAPI taskbar_mgr_factory_Release( IActivationFactory *iface ) { return 1; }
static HRESULT WINAPI taskbar_mgr_factory_GetIids( IActivationFactory *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI taskbar_mgr_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.Shell.TaskbarManager", 31, n );
}
static HRESULT WINAPI taskbar_mgr_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI taskbar_mgr_factory_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    return taskbar_mgr_create( (void **)out );
}
static HRESULT WINAPI taskbar_mgr_factory_GetDefault( IActivationFactory *iface, void **mgr )
{
    return taskbar_mgr_create( mgr );
}

static const void *taskbar_mgr_factory_vtbl[] =
{
    taskbar_mgr_factory_QI,
    taskbar_mgr_factory_AddRef,
    taskbar_mgr_factory_Release,
    taskbar_mgr_factory_GetIids,
    taskbar_mgr_factory_GetRuntimeClassName,
    taskbar_mgr_factory_GetTrustLevel,
    taskbar_mgr_factory_ActivateInstance,
    taskbar_mgr_factory_GetDefault,
};
static struct { const void **vtbl; } taskbar_mgr_factory_obj = { taskbar_mgr_factory_vtbl };
static IActivationFactory *taskbar_mgr_factory = (IActivationFactory *)&taskbar_mgr_factory_obj;

/* Windows.UI.Shell.FocusSessionManager & Windows.UI.Shell.FocusSession */
static const GUID IID_IFocusSessionManagerStatics_local =
    { 0x834df764, 0xcb9a, 0x5d0a, { 0xaa, 0x9f, 0x73, 0xdf, 0x4f, 0x24, 0x93, 0x95 } };
static const GUID IID_IFocusSessionManager_local =
    { 0xe7ffbaa9, 0xd8be, 0x5dbf, { 0xba, 0xc6, 0x49, 0x36, 0x48, 0x42, 0xe3, 0x7e } };
static const GUID IID_IFocusSession_local =
    { 0x069fbab8, 0x0e84, 0x5f2f, { 0x86, 0x14, 0x9b, 0x65, 0x44, 0x32, 0x62, 0x77 } };

struct focus_session_mgr_obj
{
    const void **vtbl;
    LONG ref;
    boolean active;
    LONG next_id;
    struct focus_session_obj *current;
};

struct focus_session_obj
{
    const void **vtbl;
    LONG ref;
    WCHAR id[64];
    struct focus_session_mgr_obj *mgr;
};

static const void *focus_session_vtbl[];
static const void *focus_session_mgr_vtbl[];

static HRESULT WINAPI focus_session_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IFocusSession_local ))
    {
        *out = iface;
        InterlockedIncrement( &((struct focus_session_obj *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI focus_session_AddRef( void *iface )
{
    return InterlockedIncrement( &((struct focus_session_obj *)iface)->ref );
}
static ULONG WINAPI focus_session_Release( void *iface )
{
    struct focus_session_obj *obj = iface;
    ULONG r = InterlockedDecrement( &obj->ref );
    if (!r)
    {
        if (obj->mgr) InterlockedDecrement( &obj->mgr->ref );
        free( obj );
    }
    return r;
}
static HRESULT WINAPI focus_session_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.Shell.FocusSession", 29, n );
}
static HRESULT WINAPI focus_session_get_Id( void *iface, HSTRING *id )
{
    struct focus_session_obj *obj = iface;
    if (!id) return E_POINTER;
    return WindowsCreateString( obj->id, lstrlenW( obj->id ), id );
}
static HRESULT WINAPI focus_session_End( void *iface )
{
    struct focus_session_obj *obj = iface;
    if (obj->mgr) obj->mgr->active = FALSE;
    return S_OK;
}
static const void *focus_session_vtbl[] =
{
    focus_session_QI,
    focus_session_AddRef,
    focus_session_Release,
    taskbar_mgr_GetIids,
    focus_session_GetRuntimeClassName,
    taskbar_mgr_GetTrustLevel,
    focus_session_get_Id,
    focus_session_End,
};

static struct focus_session_obj *focus_session_create( struct focus_session_mgr_obj *mgr, const WCHAR *id )
{
    struct focus_session_obj *obj = calloc( 1, sizeof(*obj) );
    if (!obj) return NULL;
    obj->vtbl = focus_session_vtbl;
    obj->ref = 1;
    lstrcpynW( obj->id, id, ARRAY_SIZE(obj->id) );
    obj->mgr = mgr;
    if (mgr) InterlockedIncrement( &mgr->ref );
    return obj;
}

static HRESULT WINAPI focus_mgr_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IFocusSessionManager_local ))
    {
        *out = iface;
        InterlockedIncrement( &((struct focus_session_mgr_obj *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI focus_mgr_AddRef( void *iface )
{
    return InterlockedIncrement( &((struct focus_session_mgr_obj *)iface)->ref );
}
static ULONG WINAPI focus_mgr_Release( void *iface )
{
    struct focus_session_mgr_obj *obj = iface;
    ULONG r = InterlockedDecrement( &obj->ref );
    if (!r) free( obj );
    return r;
}
static HRESULT WINAPI focus_mgr_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.Shell.FocusSessionManager", 36, n );
}
static HRESULT WINAPI focus_mgr_get_IsFocusActive( void *iface, boolean *val )
{
    struct focus_session_mgr_obj *obj = iface;
    if (!val) return E_POINTER;
    *val = obj->active;
    return S_OK;
}
static HRESULT WINAPI focus_mgr_GetSession( void *iface, HSTRING id, void **out )
{
    struct focus_session_mgr_obj *obj = iface;
    const WCHAR *buf = WindowsGetStringRawBuffer( id, NULL );
    if (!out) return E_POINTER;
    *out = focus_session_create( obj, buf ? buf : L"focus-1" );
    return *out ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI focus_mgr_TryStartFocusSession( void *iface, void **out )
{
    struct focus_session_mgr_obj *obj = iface;
    WCHAR id[64];
    if (!out) return E_POINTER;
    obj->active = TRUE;
    swprintf( id, ARRAY_SIZE(id), L"focus-%ld", InterlockedIncrement( &obj->next_id ) );
    *out = focus_session_create( obj, id );
    return *out ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI focus_mgr_TryStartFocusSession2( void *iface, DateTime end_time, void **out )
{
    (void)end_time;
    return focus_mgr_TryStartFocusSession( iface, out );
}
static HRESULT WINAPI focus_mgr_DeactivateFocus( void *iface )
{
    struct focus_session_mgr_obj *obj = iface;
    obj->active = FALSE;
    return S_OK;
}
static HRESULT WINAPI focus_mgr_add_IsFocusActiveChanged( void *iface, void *handler, EventRegistrationToken *tok )
{
    (void)iface; (void)handler;
    if (!tok) return E_POINTER;
    tok->value = 1;
    return S_OK;
}
static HRESULT WINAPI focus_mgr_remove_IsFocusActiveChanged( void *iface, EventRegistrationToken tok )
{
    (void)iface; (void)tok;
    return S_OK;
}
static const void *focus_session_mgr_vtbl[] =
{
    focus_mgr_QI,
    focus_mgr_AddRef,
    focus_mgr_Release,
    taskbar_mgr_GetIids,
    focus_mgr_GetRuntimeClassName,
    taskbar_mgr_GetTrustLevel,
    focus_mgr_get_IsFocusActive,
    focus_mgr_GetSession,
    focus_mgr_TryStartFocusSession,
    focus_mgr_TryStartFocusSession2,
    focus_mgr_DeactivateFocus,
    focus_mgr_add_IsFocusActiveChanged,
    focus_mgr_remove_IsFocusActiveChanged,
};

static struct focus_session_mgr_obj focus_session_mgr_singleton = { focus_session_mgr_vtbl, 1, FALSE, 0, NULL };

static struct focus_mgr_factory_impl { const void **vtbl_act; const void **vtbl_stat; } focus_mgr_factory_obj;

static HRESULT WINAPI focus_mgr_factory_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &focus_mgr_factory_obj.vtbl_act;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IFocusSessionManagerStatics_local ))
    {
        *out = &focus_mgr_factory_obj.vtbl_stat;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI focus_mgr_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.Shell.FocusSessionManager", 36, n );
}
static HRESULT WINAPI focus_mgr_factory_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    if (!out) return E_POINTER;
    InterlockedIncrement( &focus_session_mgr_singleton.ref );
    *out = (IInspectable *)&focus_session_mgr_singleton;
    return S_OK;
}
static HRESULT WINAPI focus_mgr_statics_GetDefault( void *iface, void **out )
{
    if (!out) return E_POINTER;
    InterlockedIncrement( &focus_session_mgr_singleton.ref );
    *out = &focus_session_mgr_singleton;
    return S_OK;
}
static HRESULT WINAPI focus_mgr_statics_IsSupported( void *iface, boolean *val )
{
    if (!val) return E_POINTER;
    *val = TRUE;
    return S_OK;
}
static const void *focus_mgr_act_vtbl[] =
{
    focus_mgr_factory_QI,
    taskbar_mgr_factory_AddRef,
    taskbar_mgr_factory_Release,
    taskbar_mgr_factory_GetIids,
    focus_mgr_factory_GetRuntimeClassName,
    taskbar_mgr_factory_GetTrustLevel,
    focus_mgr_factory_ActivateInstance,
};
static const void *focus_mgr_stat_vtbl[] =
{
    focus_mgr_factory_QI,
    taskbar_mgr_factory_AddRef,
    taskbar_mgr_factory_Release,
    taskbar_mgr_factory_GetIids,
    focus_mgr_factory_GetRuntimeClassName,
    taskbar_mgr_factory_GetTrustLevel,
    focus_mgr_statics_GetDefault,
    focus_mgr_statics_IsSupported,
};
static struct focus_mgr_factory_impl focus_mgr_factory_obj = { focus_mgr_act_vtbl, focus_mgr_stat_vtbl };
static IActivationFactory *focus_mgr_factory = (IActivationFactory *)&focus_mgr_factory_obj.vtbl_act;

/* Windows.UI.StartScreen.JumpList */
static const GUID IID_IJumpListStatics_local =
    { 0xa7e0c681, 0xe67e, 0x4b74, { 0x82, 0x50, 0x3f, 0x32, 0x2c, 0x4d, 0x92, 0xc3 } };

static const void *jumplist_act_vtbl[];
static const void *jumplist_stat_vtbl[];
static struct { const void **vtbl_act; const void **vtbl_stat; } jumplist_factory_obj =
    { jumplist_act_vtbl, jumplist_stat_vtbl };

static HRESULT WINAPI jumplist_factory_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &jumplist_factory_obj.vtbl_act;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IJumpListStatics_local ))
    {
        *out = &jumplist_factory_obj.vtbl_stat;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI jumplist_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.StartScreen.JumpList", 31, n );
}
static HRESULT WINAPI jumplist_ActivateInstance( void *iface, IInspectable **out )
{
    if (out) *out = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI jumplist_LoadCurrentAsync( void *iface, void **op )
{
    if (op) *op = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI jumplist_IsSupported( void *iface, boolean *result )
{
    if (result) *result = FALSE;
    return S_OK;
}
static const void *jumplist_act_vtbl[] =
{
    jumplist_factory_QI,
    taskbar_mgr_factory_AddRef,
    taskbar_mgr_factory_Release,
    taskbar_mgr_factory_GetIids,
    jumplist_GetRuntimeClassName,
    taskbar_mgr_factory_GetTrustLevel,
    jumplist_ActivateInstance,
};
static const void *jumplist_stat_vtbl[] =
{
    jumplist_factory_QI,
    taskbar_mgr_factory_AddRef,
    taskbar_mgr_factory_Release,
    taskbar_mgr_factory_GetIids,
    jumplist_GetRuntimeClassName,
    taskbar_mgr_factory_GetTrustLevel,
    jumplist_LoadCurrentAsync,
    jumplist_IsSupported,
};
static IActivationFactory *jumplist_factory = (IActivationFactory *)&jumplist_factory_obj.vtbl_act;

static const void *sc_act_vtbl[];
static const void *sc_fac_vtbl[];
static const void *sc_stat_vtbl[];
static struct {
    const void **vtbl_act;
    const void **vtbl_fac;
    const void **vtbl_stat;
} settings_cmd_factory_obj = { sc_act_vtbl, sc_fac_vtbl, sc_stat_vtbl };

static HRESULT WINAPI sc_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &settings_cmd_factory_obj.vtbl_act;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ISettingsCommandFactory_local ))
    {
        *out = &settings_cmd_factory_obj.vtbl_fac;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ISettingsCommandStatics_local ))
    {
        *out = &settings_cmd_factory_obj.vtbl_stat;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI sc_factory_AddRef( void *iface ) { return 2; }
static ULONG WINAPI sc_factory_Release( void *iface ) { return 1; }
static HRESULT WINAPI sc_factory_ActivateInstance( void *iface, IInspectable **out )
{
    return settings_cmd_create( NULL, NULL, NULL, (void **)out );
}
static HRESULT WINAPI sc_factory_CreateSettingsCommand( void *iface, IInspectable *id, HSTRING label, IUnknown *handler, void **out )
{
    return settings_cmd_create( id, label, handler, out );
}
static HRESULT WINAPI sc_statics_get_AccountsCommand( void *iface, void **out )
{
    HSTRING lbl = NULL;
    HRESULT hr;
    WindowsCreateString( L"Accounts", 8, &lbl );
    hr = settings_cmd_create( NULL, lbl, NULL, out );
    if (lbl) WindowsDeleteString( lbl );
    return hr;
}

static const void *sc_act_vtbl[] =
{
    sc_factory_QueryInterface,
    sc_factory_AddRef,
    sc_factory_Release,
    settings_cmd_GetIids,
    settings_cmd_GetRuntimeClassName,
    settings_cmd_GetTrustLevel,
    sc_factory_ActivateInstance,
};
static const void *sc_fac_vtbl[] =
{
    sc_factory_QueryInterface,
    sc_factory_AddRef,
    sc_factory_Release,
    settings_cmd_GetIids,
    settings_cmd_GetRuntimeClassName,
    settings_cmd_GetTrustLevel,
    sc_factory_CreateSettingsCommand,
};
static const void *sc_stat_vtbl[] =
{
    sc_factory_QueryInterface,
    sc_factory_AddRef,
    sc_factory_Release,
    settings_cmd_GetIids,
    settings_cmd_GetRuntimeClassName,
    settings_cmd_GetTrustLevel,
    sc_statics_get_AccountsCommand,
};
static IActivationFactory *settings_cmd_factory = (IActivationFactory *)&settings_cmd_factory_obj.vtbl_act;

/* Windows.UI.ApplicationSettings.WebAccountProviderCommand: the command object
 * apps put on the AccountsSettingsPane command vectors to expose a web account
 * provider.  The projection reaches it through IWebAccountProviderCommandFactory
 * (the parameterized-constructor factory interface), not IActivationFactory. */
static const GUID IID_IWebAccountProviderCommandFactory_local =
    { 0xd5658a1b, 0xb176, 0x4776, { 0x84, 0x69, 0xa9, 0xd3, 0xff, 0x0b, 0x3f, 0x59 } };

struct wapc_obj
{
    const void **vtbl;
    LONG ref;
    IInspectable *provider;
    IUnknown *handler;
};

static HRESULT WINAPI wapc_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct wapc_obj *impl = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ))
    {
        InterlockedIncrement( &impl->ref );
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI wapc_AddRef( void *iface )
{
    struct wapc_obj *impl = iface;
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI wapc_Release( void *iface )
{
    struct wapc_obj *impl = iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        if (impl->provider) IInspectable_Release( impl->provider );
        if (impl->handler) IUnknown_Release( impl->handler );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI wapc_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI wapc_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.ApplicationSettings.WebAccountProviderCommand", 54, name );
}

static HRESULT WINAPI wapc_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI wapc_get_WebAccountProvider( void *iface, IInspectable **value )
{
    struct wapc_obj *impl = iface;
    if (!value) return E_POINTER;
    *value = impl->provider;
    if (*value) IInspectable_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI wapc_get_Invoked( void *iface, IUnknown **value )
{
    struct wapc_obj *impl = iface;
    if (!value) return E_POINTER;
    *value = impl->handler;
    if (*value) IUnknown_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI wapc_put_Invoked( void *iface, IUnknown *value )
{
    struct wapc_obj *impl = iface;
    if (impl->handler) IUnknown_Release( impl->handler );
    impl->handler = value;
    if (value) IUnknown_AddRef( value );
    return S_OK;
}

static const void *wapc_vtbl[] =
{
    wapc_QueryInterface,
    wapc_AddRef,
    wapc_Release,
    wapc_GetIids,
    wapc_GetRuntimeClassName,
    wapc_GetTrustLevel,
    wapc_get_WebAccountProvider,
    wapc_get_Invoked,
    wapc_put_Invoked,
};

static HRESULT wapc_create( IInspectable *provider, IUnknown *handler, void **out )
{
    struct wapc_obj *obj;
    if (!out) return E_POINTER;
    if (!(obj = calloc( 1, sizeof(*obj) ))) return E_OUTOFMEMORY;
    obj->vtbl = wapc_vtbl;
    obj->ref = 1;
    if (provider) { obj->provider = provider; IInspectable_AddRef( provider ); }
    if (handler) { obj->handler = handler; IUnknown_AddRef( handler ); }
    *out = obj;
    return S_OK;
}

static const void *wapc_act_vtbl[];
static const void *wapc_fac_vtbl[];
static struct {
    const void **vtbl_act;
    const void **vtbl_fac;
} wapc_factory_obj = { wapc_act_vtbl, wapc_fac_vtbl };
static IActivationFactory *wapc_factory = (IActivationFactory *)&wapc_factory_obj.vtbl_act;

static HRESULT WINAPI wapc_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = iface;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IWebAccountProviderCommandFactory_local ))
    {
        *out = (void *)&wapc_factory_obj.vtbl_fac;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI wapc_factory_AddRef( IActivationFactory *iface ) { return 2; }
static ULONG WINAPI wapc_factory_Release( IActivationFactory *iface ) { return 1; }
static HRESULT WINAPI wapc_factory_GetIids( IActivationFactory *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}
static HRESULT WINAPI wapc_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.ApplicationSettings.WebAccountProviderCommand", 54, n );
}
static HRESULT WINAPI wapc_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI wapc_factory_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    return wapc_create( NULL, NULL, (void **)out );
}
static HRESULT WINAPI wapc_factory_CreateInstance( IActivationFactory *iface, IInspectable *provider,
                                                   IUnknown *invoked, void **out )
{
    return wapc_create( provider, invoked, out );
}

static const void *wapc_act_vtbl[] =
{
    wapc_factory_QueryInterface,
    wapc_factory_AddRef,
    wapc_factory_Release,
    wapc_GetIids,
    wapc_GetRuntimeClassName,
    wapc_GetTrustLevel,
    wapc_factory_ActivateInstance,
};
static const void *wapc_fac_vtbl[] =
{
    wapc_factory_QueryInterface,
    wapc_factory_AddRef,
    wapc_factory_Release,
    wapc_GetIids,
    wapc_GetRuntimeClassName,
    wapc_GetTrustLevel,
    wapc_factory_CreateInstance,
};

/* Windows.UI.ApplicationSettings.AccountsSettingsPane */
static const GUID IID_IAccountsSettingsPane_local =
    { 0x81ea942c, 0x4f09, 0x4406, { 0xa5, 0x38, 0x83, 0x8d, 0x9b, 0x14, 0xb7, 0xe6 } };
static const GUID IID_IAccountsSettingsPaneStatics_local =
    { 0x561f8b60, 0xb0ec, 0x4150, { 0xa8, 0xdc, 0x20, 0x8e, 0xe4, 0x4b, 0x06, 0x8a } };
static const GUID IID_IAccountsSettingsPaneStatics2_local =
    { 0xd21df7c2, 0xce0d, 0x484f, { 0xb8, 0xe8, 0xe8, 0x23, 0xc2, 0x15, 0x76, 0x5e } };
static const GUID IID_IAccountsSettingsPaneStatics3_local =
    { 0x08410458, 0xa2ba, 0x4c6f, { 0xb4, 0xac, 0x48, 0xf5, 0x14, 0x33, 0x12, 0x16 } };
static const GUID IID_IAccountsSettingsPaneCommandsRequestedEventArgs_local =
    { 0x3b68c099, 0xdb19, 0x45d0, { 0x9a, 0xbf, 0x95, 0xd3, 0x77, 0x3c, 0x93, 0x30 } };
static const GUID IID_IAccountsSettingsPaneEventDeferral_local =
    { 0xcbf25d3f, 0xe5ba, 0x40ef, { 0x93, 0xda, 0x65, 0xe0, 0x96, 0xe5, 0xfb, 0x04 } };
static const GUID IID_IVector_WebAccountProviderCommand_local =
    { 0xd376abf3, 0xf0c1, 0x5233, { 0x9f, 0x42, 0xde, 0x53, 0x18, 0x84, 0x96, 0x3e } };
static const GUID IID_IVector_WebAccountCommand_local =
    { 0x64e864c8, 0x7fef, 0x5df5, { 0xa6, 0x24, 0x50, 0xb5, 0x77, 0xf4, 0x85, 0x54 } };
static const GUID IID_IVector_CredentialCommand_local =
    { 0xb6af1cb5, 0xf60e, 0x5b08, { 0xb3, 0x12, 0x2e, 0xb5, 0x11, 0x35, 0xcf, 0xc6 } };
static const GUID IID_IVector_SettingsCommand_local =
    { 0x10bd9cdd, 0x3767, 0x5e96, { 0x90, 0x22, 0xf0, 0x0f, 0x9c, 0xbd, 0x62, 0x41 } };

struct asp_async_action
{
    IAsyncAction IAsyncAction_iface;
    IAsyncInfo IAsyncInfo_iface;
    LONG ref;
    AsyncStatus status;
    IAsyncActionCompletedHandler *handler;
};

static inline struct asp_async_action *asp_action_from_IAsyncAction( IAsyncAction *iface )
{
    return CONTAINING_RECORD( iface, struct asp_async_action, IAsyncAction_iface );
}

static inline struct asp_async_action *asp_action_from_IAsyncInfo( IAsyncInfo *iface )
{
    return CONTAINING_RECORD( iface, struct asp_async_action, IAsyncInfo_iface );
}

static HRESULT WINAPI asp_action_QueryInterface( IAsyncAction *iface, REFIID iid, void **out )
{
    struct asp_async_action *This = asp_action_from_IAsyncAction( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IAsyncAction ))
    {
        *out = &This->IAsyncAction_iface;
        IAsyncAction_AddRef( &This->IAsyncAction_iface );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAsyncInfo ))
    {
        *out = &This->IAsyncInfo_iface;
        IAsyncAction_AddRef( &This->IAsyncAction_iface );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI asp_action_AddRef( IAsyncAction *iface )
{
    struct asp_async_action *This = asp_action_from_IAsyncAction( iface );
    return InterlockedIncrement( &This->ref );
}

static ULONG WINAPI asp_action_Release( IAsyncAction *iface )
{
    struct asp_async_action *This = asp_action_from_IAsyncAction( iface );
    ULONG ref = InterlockedDecrement( &This->ref );
    if (!ref)
    {
        if (This->handler) IAsyncActionCompletedHandler_Release( This->handler );
        free( This );
    }
    return ref;
}

static HRESULT WINAPI asp_action_GetIids( IAsyncAction *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI asp_action_GetRuntimeClassName( IAsyncAction *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.IAsyncAction", 31, name );
}

static HRESULT WINAPI asp_action_GetTrustLevel( IAsyncAction *iface, TrustLevel *trust )
{
    *trust = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI asp_action_put_Completed( IAsyncAction *iface, IAsyncActionCompletedHandler *handler )
{
    struct asp_async_action *This = asp_action_from_IAsyncAction( iface );
    if (This->handler) IAsyncActionCompletedHandler_Release( This->handler );
    This->handler = handler;
    if (handler)
    {
        IAsyncActionCompletedHandler_AddRef( handler );
        IAsyncActionCompletedHandler_Invoke( handler, iface, This->status );
    }
    return S_OK;
}

static HRESULT WINAPI asp_action_get_Completed( IAsyncAction *iface, IAsyncActionCompletedHandler **handler )
{
    struct asp_async_action *This = asp_action_from_IAsyncAction( iface );
    if (!handler) return E_POINTER;
    *handler = This->handler;
    if (*handler) IAsyncActionCompletedHandler_AddRef( *handler );
    return S_OK;
}

static HRESULT WINAPI asp_action_GetResults( IAsyncAction *iface )
{
    return S_OK;
}

static const IAsyncActionVtbl asp_action_vtbl =
{
    asp_action_QueryInterface,
    asp_action_AddRef,
    asp_action_Release,
    asp_action_GetIids,
    asp_action_GetRuntimeClassName,
    asp_action_GetTrustLevel,
    asp_action_put_Completed,
    asp_action_get_Completed,
    asp_action_GetResults,
};

static HRESULT WINAPI asp_action_info_QueryInterface( IAsyncInfo *iface, REFIID iid, void **out )
{
    return asp_action_QueryInterface( &asp_action_from_IAsyncInfo( iface )->IAsyncAction_iface, iid, out );
}
static ULONG WINAPI asp_action_info_AddRef( IAsyncInfo *iface )
{
    return asp_action_AddRef( &asp_action_from_IAsyncInfo( iface )->IAsyncAction_iface );
}
static ULONG WINAPI asp_action_info_Release( IAsyncInfo *iface )
{
    return asp_action_Release( &asp_action_from_IAsyncInfo( iface )->IAsyncAction_iface );
}
static HRESULT WINAPI asp_action_info_GetIids( IAsyncInfo *iface, ULONG *count, IID **iids )
{
    *count = 0; *iids = NULL; return S_OK;
}
static HRESULT WINAPI asp_action_info_GetRuntimeClassName( IAsyncInfo *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.IAsyncAction", 31, name );
}
static HRESULT WINAPI asp_action_info_GetTrustLevel( IAsyncInfo *iface, TrustLevel *trust )
{
    *trust = BaseTrust; return S_OK;
}
static HRESULT WINAPI asp_action_info_get_Id( IAsyncInfo *iface, UINT32 *id )
{
    if (id) *id = 1;
    return S_OK;
}
static HRESULT WINAPI asp_action_info_get_Status( IAsyncInfo *iface, AsyncStatus *status )
{
    struct asp_async_action *This = asp_action_from_IAsyncInfo( iface );
    if (status) *status = This->status;
    return S_OK;
}
static HRESULT WINAPI asp_action_info_get_ErrorCode( IAsyncInfo *iface, HRESULT *error )
{
    if (error) *error = S_OK;
    return S_OK;
}
static HRESULT WINAPI asp_action_info_Cancel( IAsyncInfo *iface )
{
    return S_OK;
}
static HRESULT WINAPI asp_action_info_Close( IAsyncInfo *iface )
{
    struct asp_async_action *This = asp_action_from_IAsyncInfo( iface );
    This->status = AsyncStatus_Closed;
    return S_OK;
}

static const IAsyncInfoVtbl asp_action_info_vtbl =
{
    asp_action_info_QueryInterface,
    asp_action_info_AddRef,
    asp_action_info_Release,
    asp_action_info_GetIids,
    asp_action_info_GetRuntimeClassName,
    asp_action_info_GetTrustLevel,
    asp_action_info_get_Id,
    asp_action_info_get_Status,
    asp_action_info_get_ErrorCode,
    asp_action_info_Cancel,
    asp_action_info_Close,
};

static HRESULT asp_create_completed_action( IAsyncAction **out )
{
    struct asp_async_action *act;
    if (!out) return E_POINTER;
    act = calloc( 1, sizeof(*act) );
    if (!act) return E_OUTOFMEMORY;
    act->IAsyncAction_iface.lpVtbl = &asp_action_vtbl;
    act->IAsyncInfo_iface.lpVtbl = &asp_action_info_vtbl;
    act->ref = 1;
    act->status = Completed;
    *out = &act->IAsyncAction_iface;
    return S_OK;
}

struct asp_vector
{
    const void **vtbl;
    LONG ref;
    GUID iid;
    IUnknown **items;
    UINT32 count;
    UINT32 cap;
};

static HRESULT WINAPI asp_vector_QI( void *iface, REFIID iid, void **out )
{
    struct asp_vector *This = (struct asp_vector *)iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &This->iid ))
    {
        *out = This;
        InterlockedIncrement( &This->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI asp_vector_AddRef( void *iface )
{
    struct asp_vector *This = (struct asp_vector *)iface;
    return InterlockedIncrement( &This->ref );
}

static ULONG WINAPI asp_vector_Release( void *iface )
{
    struct asp_vector *This = (struct asp_vector *)iface;
    ULONG ref = InterlockedDecrement( &This->ref );
    if (!ref)
    {
        UINT32 i;
        for (i = 0; i < This->count; i++)
            if (This->items[i]) IUnknown_Release( This->items[i] );
        free( This->items );
        free( This );
    }
    return ref;
}

static HRESULT WINAPI asp_vector_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI asp_vector_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IVector`1", 40, name );
}

static HRESULT WINAPI asp_vector_GetTrustLevel( void *iface, TrustLevel *trust )
{
    if (trust) *trust = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI asp_vector_GetAt( void *iface, UINT32 index, IUnknown **item )
{
    struct asp_vector *This = (struct asp_vector *)iface;
    if (!item) return E_POINTER;
    if (index >= This->count) return E_BOUNDS;
    *item = This->items[index];
    if (*item) IUnknown_AddRef( *item );
    return S_OK;
}

static HRESULT WINAPI asp_vector_get_Size( void *iface, UINT32 *size )
{
    struct asp_vector *This = (struct asp_vector *)iface;
    if (!size) return E_POINTER;
    *size = This->count;
    return S_OK;
}

static HRESULT WINAPI asp_vector_GetView( void *iface, void **view )
{
    if (!view) return E_POINTER;
    *view = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI asp_vector_IndexOf( void *iface, IUnknown *value, UINT32 *index, boolean *found )
{
    struct asp_vector *This = (struct asp_vector *)iface;
    UINT32 i;
    if (index) *index = 0;
    if (found) *found = FALSE;
    for (i = 0; i < This->count; i++)
    {
        if (This->items[i] == value)
        {
            if (index) *index = i;
            if (found) *found = TRUE;
            return S_OK;
        }
    }
    return S_OK;
}

static HRESULT WINAPI asp_vector_SetAt( void *iface, UINT32 index, IUnknown *item )
{
    struct asp_vector *This = (struct asp_vector *)iface;
    if (index >= This->count) return E_BOUNDS;
    if (item) IUnknown_AddRef( item );
    if (This->items[index]) IUnknown_Release( This->items[index] );
    This->items[index] = item;
    return S_OK;
}

static HRESULT WINAPI asp_vector_InsertAt( void *iface, UINT32 index, IUnknown *item )
{
    struct asp_vector *This = (struct asp_vector *)iface;
    if (index > This->count) return E_BOUNDS;
    if (This->count == This->cap)
    {
        UINT32 new_cap = This->cap ? This->cap * 2 : 8;
        IUnknown **tmp = realloc( This->items, new_cap * sizeof(*tmp) );
        if (!tmp) return E_OUTOFMEMORY;
        This->items = tmp;
        This->cap = new_cap;
    }
    if (index < This->count)
        memmove( &This->items[index + 1], &This->items[index], (This->count - index) * sizeof(*This->items) );
    if (item) IUnknown_AddRef( item );
    This->items[index] = item;
    This->count++;
    return S_OK;
}

static HRESULT WINAPI asp_vector_RemoveAt( void *iface, UINT32 index )
{
    struct asp_vector *This = (struct asp_vector *)iface;
    if (index >= This->count) return E_BOUNDS;
    if (This->items[index]) IUnknown_Release( This->items[index] );
    if (index + 1 < This->count)
        memmove( &This->items[index], &This->items[index + 1], (This->count - index - 1) * sizeof(*This->items) );
    This->count--;
    return S_OK;
}

static HRESULT WINAPI asp_vector_Append( void *iface, IUnknown *item )
{
    struct asp_vector *This = (struct asp_vector *)iface;
    return asp_vector_InsertAt( iface, This->count, item );
}

static HRESULT WINAPI asp_vector_RemoveAtEnd( void *iface )
{
    struct asp_vector *This = (struct asp_vector *)iface;
    if (!This->count) return E_BOUNDS;
    return asp_vector_RemoveAt( iface, This->count - 1 );
}

static HRESULT WINAPI asp_vector_Clear( void *iface )
{
    struct asp_vector *This = (struct asp_vector *)iface;
    UINT32 i;
    for (i = 0; i < This->count; i++)
        if (This->items[i]) IUnknown_Release( This->items[i] );
    This->count = 0;
    return S_OK;
}

static HRESULT WINAPI asp_vector_GetMany( void *iface, UINT32 start, UINT32 cap, IUnknown **items, UINT32 *actual )
{
    struct asp_vector *This = (struct asp_vector *)iface;
    UINT32 i, n = 0;
    if (start < This->count && items)
    {
        n = This->count - start;
        if (n > cap) n = cap;
        for (i = 0; i < n; i++)
        {
            items[i] = This->items[start + i];
            if (items[i]) IUnknown_AddRef( items[i] );
        }
    }
    if (actual) *actual = n;
    return S_OK;
}

static HRESULT WINAPI asp_vector_ReplaceAll( void *iface, UINT32 count, IUnknown **items )
{
    UINT32 i;
    HRESULT hr;
    asp_vector_Clear( iface );
    for (i = 0; i < count; i++)
    {
        if (FAILED(hr = asp_vector_Append( iface, items ? items[i] : NULL )))
            return hr;
    }
    return S_OK;
}

static const void *asp_vector_vtbl[] =
{
    asp_vector_QI,
    asp_vector_AddRef,
    asp_vector_Release,
    asp_vector_GetIids,
    asp_vector_GetRuntimeClassName,
    asp_vector_GetTrustLevel,
    asp_vector_GetAt,
    asp_vector_get_Size,
    asp_vector_GetView,
    asp_vector_IndexOf,
    asp_vector_SetAt,
    asp_vector_InsertAt,
    asp_vector_RemoveAt,
    asp_vector_Append,
    asp_vector_RemoveAtEnd,
    asp_vector_Clear,
    asp_vector_GetMany,
    asp_vector_ReplaceAll,
};

static struct asp_vector *asp_create_vector( REFIID iid )
{
    struct asp_vector *vec = calloc( 1, sizeof(*vec) );
    if (!vec) return NULL;
    vec->vtbl = asp_vector_vtbl;
    vec->ref = 1;
    vec->iid = *iid;
    return vec;
}

struct asp_deferral
{
    const void **vtbl;
    LONG ref;
};

static HRESULT WINAPI asp_deferral_QI( void *iface, REFIID iid, void **out )
{
    struct asp_deferral *This = (struct asp_deferral *)iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IAccountsSettingsPaneEventDeferral_local ))
    {
        *out = This;
        InterlockedIncrement( &This->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI asp_deferral_AddRef( void *iface )
{
    struct asp_deferral *This = (struct asp_deferral *)iface;
    return InterlockedIncrement( &This->ref );
}

static ULONG WINAPI asp_deferral_Release( void *iface )
{
    struct asp_deferral *This = (struct asp_deferral *)iface;
    ULONG ref = InterlockedDecrement( &This->ref );
    if (!ref) free( This );
    return ref;
}

static HRESULT WINAPI asp_deferral_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI asp_deferral_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.ApplicationSettings.AccountsSettingsPaneEventDeferral", 64, name );
}

static HRESULT WINAPI asp_deferral_GetTrustLevel( void *iface, TrustLevel *trust )
{
    if (trust) *trust = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI asp_deferral_Complete( void *iface )
{
    TRACE( "iface %p.\n", iface );
    return S_OK;
}

static const void *asp_deferral_vtbl[] =
{
    asp_deferral_QI,
    asp_deferral_AddRef,
    asp_deferral_Release,
    asp_deferral_GetIids,
    asp_deferral_GetRuntimeClassName,
    asp_deferral_GetTrustLevel,
    asp_deferral_Complete,
};

struct asp_commands_args
{
    const void **vtbl;
    LONG ref;
    struct asp_vector *provider_commands;
    struct asp_vector *account_commands;
    struct asp_vector *credential_commands;
    struct asp_vector *commands;
    HSTRING header_text;
};

static HRESULT WINAPI asp_args_QI( void *iface, REFIID iid, void **out )
{
    struct asp_commands_args *This = (struct asp_commands_args *)iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IAccountsSettingsPaneCommandsRequestedEventArgs_local ))
    {
        *out = This;
        InterlockedIncrement( &This->ref );
        return S_OK;
    }
    WARN( "AccountsSettingsPaneCommandsRequestedEventArgs unsupported iid %s\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI asp_args_AddRef( void *iface )
{
    struct asp_commands_args *This = (struct asp_commands_args *)iface;
    return InterlockedIncrement( &This->ref );
}

static ULONG WINAPI asp_args_Release( void *iface )
{
    struct asp_commands_args *This = (struct asp_commands_args *)iface;
    ULONG ref = InterlockedDecrement( &This->ref );
    if (!ref)
    {
        if (This->provider_commands) asp_vector_Release( This->provider_commands );
        if (This->account_commands) asp_vector_Release( This->account_commands );
        if (This->credential_commands) asp_vector_Release( This->credential_commands );
        if (This->commands) asp_vector_Release( This->commands );
        if (This->header_text) WindowsDeleteString( This->header_text );
        free( This );
    }
    return ref;
}

static HRESULT WINAPI asp_args_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI asp_args_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.ApplicationSettings.AccountsSettingsPaneCommandsRequestedEventArgs", 77, name );
}

static HRESULT WINAPI asp_args_GetTrustLevel( void *iface, TrustLevel *trust )
{
    if (trust) *trust = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI asp_args_get_WebAccountProviderCommands( void *iface, void **value )
{
    struct asp_commands_args *This = (struct asp_commands_args *)iface;
    if (!value) return E_POINTER;
    *value = This->provider_commands;
    if (*value) asp_vector_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI asp_args_get_WebAccountCommands( void *iface, void **value )
{
    struct asp_commands_args *This = (struct asp_commands_args *)iface;
    if (!value) return E_POINTER;
    *value = This->account_commands;
    if (*value) asp_vector_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI asp_args_get_CredentialCommands( void *iface, void **value )
{
    struct asp_commands_args *This = (struct asp_commands_args *)iface;
    if (!value) return E_POINTER;
    *value = This->credential_commands;
    if (*value) asp_vector_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI asp_args_get_Commands( void *iface, void **value )
{
    struct asp_commands_args *This = (struct asp_commands_args *)iface;
    if (!value) return E_POINTER;
    *value = This->commands;
    if (*value) asp_vector_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI asp_args_get_HeaderText( void *iface, HSTRING *value )
{
    struct asp_commands_args *This = (struct asp_commands_args *)iface;
    if (!value) return E_POINTER;
    return WindowsDuplicateString( This->header_text, value );
}

static HRESULT WINAPI asp_args_put_HeaderText( void *iface, HSTRING value )
{
    struct asp_commands_args *This = (struct asp_commands_args *)iface;
    HSTRING dup = NULL;
    HRESULT hr = WindowsDuplicateString( value, &dup );
    if (FAILED(hr)) return hr;
    if (This->header_text) WindowsDeleteString( This->header_text );
    This->header_text = dup;
    return S_OK;
}

static HRESULT WINAPI asp_args_GetDeferral( void *iface, void **value )
{
    struct asp_deferral *def;
    if (!value) return E_POINTER;
    def = calloc( 1, sizeof(*def) );
    if (!def) return E_OUTOFMEMORY;
    def->vtbl = asp_deferral_vtbl;
    def->ref = 1;
    *value = def;
    return S_OK;
}

static const void *asp_args_vtbl[] =
{
    asp_args_QI,
    asp_args_AddRef,
    asp_args_Release,
    asp_args_GetIids,
    asp_args_GetRuntimeClassName,
    asp_args_GetTrustLevel,
    asp_args_get_WebAccountProviderCommands,
    asp_args_get_WebAccountCommands,
    asp_args_get_CredentialCommands,
    asp_args_get_Commands,
    asp_args_get_HeaderText,
    asp_args_put_HeaderText,
    asp_args_GetDeferral,
};

static struct asp_commands_args *asp_create_commands_args( void )
{
    struct asp_commands_args *args = calloc( 1, sizeof(*args) );
    if (!args) return NULL;
    args->vtbl = asp_args_vtbl;
    args->ref = 1;
    args->provider_commands = asp_create_vector( &IID_IVector_WebAccountProviderCommand_local );
    args->account_commands = asp_create_vector( &IID_IVector_WebAccountCommand_local );
    args->credential_commands = asp_create_vector( &IID_IVector_CredentialCommand_local );
    args->commands = asp_create_vector( &IID_IVector_SettingsCommand_local );
    if (!args->provider_commands || !args->account_commands ||
        !args->credential_commands || !args->commands)
    {
        asp_args_Release( args );
        return NULL;
    }
    return args;
}

struct asp_typed_handler_vtbl
{
    HRESULT (WINAPI *QueryInterface)( void *iface, REFIID iid, void **out );
    ULONG (WINAPI *AddRef)( void *iface );
    ULONG (WINAPI *Release)( void *iface );
    HRESULT (WINAPI *Invoke)( void *iface, void *sender, void *args );
};

struct asp_handler_entry
{
    IUnknown *handler;
    INT64 cookie;
};

static SRWLOCK asp_handlers_lock = SRWLOCK_INIT;
static struct asp_handler_entry asp_handlers[32];
static UINT32 asp_handler_count = 0;

static const void *asp_pane_vtbl[];
static struct { const void **vtbl; } asp_pane_singleton = { asp_pane_vtbl };
static LONG asp_next_cookie = 1;

static void asp_fire_commands_requested( void )
{
    IUnknown *snapshot[32];
    UINT32 count = 0, i;
    struct asp_commands_args *args;

    AcquireSRWLockShared( &asp_handlers_lock );
    for (i = 0; i < asp_handler_count && i < ARRAY_SIZE(snapshot); i++)
    {
        snapshot[count] = asp_handlers[i].handler;
        if (snapshot[count])
        {
            IUnknown_AddRef( snapshot[count] );
            count++;
        }
    }
    ReleaseSRWLockShared( &asp_handlers_lock );

    if (!count) return;
    args = asp_create_commands_args();
    if (!args)
    {
        for (i = 0; i < count; i++) IUnknown_Release( snapshot[i] );
        return;
    }

    for (i = 0; i < count; i++)
    {
        const struct asp_typed_handler_vtbl *vtbl = *(const struct asp_typed_handler_vtbl **)snapshot[i];
        TRACE( "invoking AccountCommandsRequested handler %p with args %p.\n", snapshot[i], args );
        vtbl->Invoke( snapshot[i], &asp_pane_singleton, args );
        IUnknown_Release( snapshot[i] );
    }
    asp_args_Release( args );
}

static HRESULT WINAPI asp_pane_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IAccountsSettingsPane_local ))
    {
        *out = &asp_pane_singleton;
        return S_OK;
    }
    WARN( "AccountsSettingsPane unsupported iid %s\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI asp_pane_AddRef( void *iface ) { return 2; }
static ULONG WINAPI asp_pane_Release( void *iface ) { return 1; }
static HRESULT WINAPI asp_pane_GetIids( void *iface, ULONG *count, IID **iids )
{
    *count = 0; *iids = NULL; return S_OK;
}
static HRESULT WINAPI asp_pane_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.ApplicationSettings.AccountsSettingsPane", 51, name );
}
static HRESULT WINAPI asp_pane_GetTrustLevel( void *iface, TrustLevel *trust )
{
    *trust = BaseTrust; return S_OK;
}
static HRESULT WINAPI asp_pane_add_AccountCommandsRequested( void *iface, void *handler, EventRegistrationToken *cookie )
{
    INT64 token;
    TRACE( "iface %p, handler %p, cookie %p.\n", iface, handler, cookie );
    if (!handler || !cookie) return E_POINTER;
    token = InterlockedIncrement( &asp_next_cookie );
    AcquireSRWLockExclusive( &asp_handlers_lock );
    if (asp_handler_count < ARRAY_SIZE(asp_handlers))
    {
        IUnknown_AddRef( (IUnknown *)handler );
        asp_handlers[asp_handler_count].handler = (IUnknown *)handler;
        asp_handlers[asp_handler_count].cookie = token;
        asp_handler_count++;
    }
    ReleaseSRWLockExclusive( &asp_handlers_lock );
    cookie->value = token;
    return S_OK;
}
static HRESULT WINAPI asp_pane_remove_AccountCommandsRequested( void *iface, EventRegistrationToken cookie )
{
    IUnknown *removed = NULL;
    UINT32 i;
    TRACE( "iface %p, cookie %I64d.\n", iface, cookie.value );
    AcquireSRWLockExclusive( &asp_handlers_lock );
    for (i = 0; i < asp_handler_count; i++)
    {
        if (asp_handlers[i].cookie == cookie.value)
        {
            removed = asp_handlers[i].handler;
            asp_handler_count--;
            if (i < asp_handler_count)
                asp_handlers[i] = asp_handlers[asp_handler_count];
            break;
        }
    }
    ReleaseSRWLockExclusive( &asp_handlers_lock );
    if (removed) IUnknown_Release( removed );
    return S_OK;
}

static const void *asp_pane_vtbl[] =
{
    asp_pane_QI,
    asp_pane_AddRef,
    asp_pane_Release,
    asp_pane_GetIids,
    asp_pane_GetRuntimeClassName,
    asp_pane_GetTrustLevel,
    asp_pane_add_AccountCommandsRequested,
    asp_pane_remove_AccountCommandsRequested,
};

static const void *asp_act_vtbl[];
static const void *asp_stat1_vtbl[];
static const void *asp_stat2_vtbl[];
static const void *asp_stat3_vtbl[];
static struct {
    const void **vtbl_act;
    const void **vtbl_stat1;
    const void **vtbl_stat2;
    const void **vtbl_stat3;
} asp_factory_obj = { asp_act_vtbl, asp_stat1_vtbl, asp_stat2_vtbl, asp_stat3_vtbl };

static HRESULT WINAPI asp_factory_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &asp_factory_obj.vtbl_act;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAccountsSettingsPaneStatics_local ))
    {
        *out = &asp_factory_obj.vtbl_stat1;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAccountsSettingsPaneStatics2_local ))
    {
        *out = &asp_factory_obj.vtbl_stat2;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAccountsSettingsPaneStatics3_local ))
    {
        *out = &asp_factory_obj.vtbl_stat3;
        return S_OK;
    }
    WARN( "AccountsSettingsPane factory unsupported iid %s\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}
static HRESULT WINAPI asp_factory_ActivateInstance( void *iface, IInspectable **out )
{
    if (!out) return E_POINTER;
    *out = (IInspectable *)&asp_pane_singleton;
    return S_OK;
}
static HRESULT WINAPI asp_stat1_GetForCurrentView( void *iface, void **out )
{
    TRACE( "iface %p, out %p.\n", iface, out );
    if (!out) return E_POINTER;
    *out = &asp_pane_singleton;
    return S_OK;
}
static HRESULT WINAPI asp_stat1_Show( void *iface )
{
    TRACE( "iface %p.\n", iface );
    asp_fire_commands_requested();
    return S_OK;
}
static HRESULT WINAPI asp_stat2_ShowManageAccountsAsync( void *iface, IAsyncAction **out )
{
    TRACE( "iface %p, out %p.\n", iface, out );
    asp_fire_commands_requested();
    return asp_create_completed_action( out );
}
static HRESULT WINAPI asp_stat2_ShowAddAccountAsync( void *iface, IAsyncAction **out )
{
    TRACE( "iface %p, out %p.\n", iface, out );
    asp_fire_commands_requested();
    return asp_create_completed_action( out );
}
static HRESULT WINAPI asp_stat3_ShowManageAccountsForUserAsync( void *iface, void *user, IAsyncAction **out )
{
    TRACE( "iface %p, user %p, out %p.\n", iface, user, out );
    asp_fire_commands_requested();
    return asp_create_completed_action( out );
}
static HRESULT WINAPI asp_stat3_ShowAddAccountForUserAsync( void *iface, void *user, IAsyncAction **out )
{
    TRACE( "iface %p, user %p, out %p.\n", iface, user, out );
    asp_fire_commands_requested();
    return asp_create_completed_action( out );
}

static const void *asp_act_vtbl[] =
{
    asp_factory_QI,
    asp_pane_AddRef,
    asp_pane_Release,
    asp_pane_GetIids,
    asp_pane_GetRuntimeClassName,
    asp_pane_GetTrustLevel,
    asp_factory_ActivateInstance,
};
static const void *asp_stat1_vtbl[] =
{
    asp_factory_QI,
    asp_pane_AddRef,
    asp_pane_Release,
    asp_pane_GetIids,
    asp_pane_GetRuntimeClassName,
    asp_pane_GetTrustLevel,
    asp_stat1_GetForCurrentView,
    asp_stat1_Show,
};
static const void *asp_stat2_vtbl[] =
{
    asp_factory_QI,
    asp_pane_AddRef,
    asp_pane_Release,
    asp_pane_GetIids,
    asp_pane_GetRuntimeClassName,
    asp_pane_GetTrustLevel,
    asp_stat2_ShowManageAccountsAsync,
    asp_stat2_ShowAddAccountAsync,
};
static const void *asp_stat3_vtbl[] =
{
    asp_factory_QI,
    asp_pane_AddRef,
    asp_pane_Release,
    asp_pane_GetIids,
    asp_pane_GetRuntimeClassName,
    asp_pane_GetTrustLevel,
    asp_stat3_ShowManageAccountsForUserAsync,
    asp_stat3_ShowAddAccountForUserAsync,
};
static IActivationFactory *accounts_settings_pane_factory = (IActivationFactory *)&asp_factory_obj.vtbl_act;

/* ---- Windows.UI.Input.Inking.InkDrawingAttributes ---- */
static const GUID IID_IInkDrawingAttributes = {0x97a2176c, 0x6774, 0x48ad, {0x84, 0xf0, 0x48, 0xf5, 0xa9, 0xbe, 0x74, 0xf9}};
static const GUID IID_IInkDrawingAttributes2 = {0x7cab6508, 0x8ec4, 0x42fd, {0xa5, 0xa5, 0xe4, 0xb7, 0xd1, 0xd5, 0x31, 0x6d}};
static const GUID IID_IInkDrawingAttributes3 = {0x72020002, 0x7d5b, 0x4690, {0x8a, 0xf4, 0xe6, 0x64, 0xcb, 0xe2, 0xb7, 0x4f}};
static const GUID IID_IInkDrawingAttributes4 = {0xef65dc25, 0x9f19, 0x456d, {0x91, 0xa3, 0xbc, 0x3a, 0x3d, 0x91, 0xc5, 0xfb}};
static const GUID IID_IInkDrawingAttributesStatics = {0xf734117e, 0x4821, 0x48d8, {0xb4, 0x30, 0x6b, 0x4d, 0x47, 0xb0, 0x5f, 0x18}};
static const GUID IID_IInkDrawingAttributesPencilProperties = {0x4f2534cb, 0x2d86, 0x41bb, {0xb0, 0xe8, 0xe4, 0xc2, 0xa0, 0x25, 0x3c, 0x52}};

struct ink_size { FLOAT Width; FLOAT Height; };
struct ink_mat3x2 { FLOAT M11, M12, M21, M22, M31, M32; };
struct ink_color { BYTE A, R, G, B; };

struct ink_pencil_props
{
    const void *vtbl;
    LONG ref;
    DOUBLE opacity;
};

static HRESULT WINAPI ink_pencil_QI( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IInkDrawingAttributesPencilProperties ))
    {
        *out = iface;
        InterlockedIncrement( &((struct ink_pencil_props *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI ink_pencil_AddRef( void *iface ) { return InterlockedIncrement( &((struct ink_pencil_props *)iface)->ref ); }
static ULONG WINAPI ink_pencil_Release( void *iface )
{
    struct ink_pencil_props *p = iface;
    ULONG r = InterlockedDecrement( &p->ref );
    if (!r) free( p );
    return r;
}
static HRESULT WINAPI ink_pencil_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI ink_pencil_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.UI.Input.Inking.InkDrawingAttributesPencilProperties", 60, n ); }
static HRESULT WINAPI ink_pencil_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI ink_pencil_get_Opacity( void *iface, DOUBLE *v ) { if (v) *v = ((struct ink_pencil_props *)iface)->opacity; return S_OK; }
static HRESULT WINAPI ink_pencil_put_Opacity( void *iface, DOUBLE v ) { ((struct ink_pencil_props *)iface)->opacity = v; return S_OK; }
static const void *ink_pencil_vtbl[] =
{
    ink_pencil_QI, ink_pencil_AddRef, ink_pencil_Release,
    ink_pencil_GetIids, ink_pencil_GetRCN, ink_pencil_GetTL,
    ink_pencil_get_Opacity, ink_pencil_put_Opacity,
};

struct ink_drawing_attrs
{
    const void *vtbl1;
    const void *vtbl2;
    const void *vtbl3;
    const void *vtbl4;
    LONG ref;
    struct ink_color color;
    INT32 pen_tip;
    struct ink_size size;
    boolean ignore_pressure;
    boolean fit_to_curve;
    struct ink_mat3x2 transform;
    boolean highlighter;
    INT32 kind;
    boolean ignore_tilt;
    struct ink_pencil_props *pencil;
};

static const void *ink_da1_vtbl[];
static const void *ink_da2_vtbl[];
static const void *ink_da3_vtbl[];
static const void *ink_da4_vtbl[];

static struct ink_drawing_attrs *ink_da_from_iface( void *iface )
{
    const void *vt = *(const void **)iface;
    if (vt == ink_da1_vtbl) return CONTAINING_RECORD( iface, struct ink_drawing_attrs, vtbl1 );
    if (vt == ink_da2_vtbl) return CONTAINING_RECORD( iface, struct ink_drawing_attrs, vtbl2 );
    if (vt == ink_da3_vtbl) return CONTAINING_RECORD( iface, struct ink_drawing_attrs, vtbl3 );
    return CONTAINING_RECORD( iface, struct ink_drawing_attrs, vtbl4 );
}

static HRESULT WINAPI ink_da_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct ink_drawing_attrs *impl = ink_da_from_iface( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IInkDrawingAttributes ))
        *out = &impl->vtbl1;
    else if (IsEqualGUID( iid, &IID_IInkDrawingAttributes2 ))
        *out = &impl->vtbl2;
    else if (IsEqualGUID( iid, &IID_IInkDrawingAttributes3 ))
        *out = &impl->vtbl3;
    else if (IsEqualGUID( iid, &IID_IInkDrawingAttributes4 ))
        *out = &impl->vtbl4;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement( &impl->ref );
    return S_OK;
}
static ULONG WINAPI ink_da_AddRef( void *iface ) { return InterlockedIncrement( &ink_da_from_iface( iface )->ref ); }
static ULONG WINAPI ink_da_Release( void *iface )
{
    struct ink_drawing_attrs *impl = ink_da_from_iface( iface );
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r)
    {
        if (impl->pencil) ink_pencil_Release( impl->pencil );
        free( impl );
    }
    return r;
}
static HRESULT WINAPI ink_da_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI ink_da_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.UI.Input.Inking.InkDrawingAttributes", 44, n ); }
static HRESULT WINAPI ink_da_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT WINAPI ink_da_get_Color( void *iface, struct ink_color *v ) { if (v) *v = ink_da_from_iface( iface )->color; return S_OK; }
static HRESULT WINAPI ink_da_put_Color( void *iface, struct ink_color v ) { ink_da_from_iface( iface )->color = v; return S_OK; }
static HRESULT WINAPI ink_da_get_PenTip( void *iface, INT32 *v ) { if (v) *v = ink_da_from_iface( iface )->pen_tip; return S_OK; }
static HRESULT WINAPI ink_da_put_PenTip( void *iface, INT32 v ) { ink_da_from_iface( iface )->pen_tip = v; return S_OK; }
static HRESULT WINAPI ink_da_get_Size( void *iface, struct ink_size *v ) { if (v) *v = ink_da_from_iface( iface )->size; return S_OK; }
static HRESULT WINAPI ink_da_put_Size( void *iface, struct ink_size v ) { ink_da_from_iface( iface )->size = v; return S_OK; }
static HRESULT WINAPI ink_da_get_IgnorePressure( void *iface, boolean *v ) { if (v) *v = ink_da_from_iface( iface )->ignore_pressure; return S_OK; }
static HRESULT WINAPI ink_da_put_IgnorePressure( void *iface, boolean v ) { ink_da_from_iface( iface )->ignore_pressure = v; return S_OK; }
static HRESULT WINAPI ink_da_get_FitToCurve( void *iface, boolean *v ) { if (v) *v = ink_da_from_iface( iface )->fit_to_curve; return S_OK; }
static HRESULT WINAPI ink_da_put_FitToCurve( void *iface, boolean v ) { ink_da_from_iface( iface )->fit_to_curve = v; return S_OK; }

static HRESULT WINAPI ink_da_get_PenTipTransform( void *iface, struct ink_mat3x2 *v ) { if (v) *v = ink_da_from_iface( iface )->transform; return S_OK; }
static HRESULT WINAPI ink_da_put_PenTipTransform( void *iface, const struct ink_mat3x2 *v ) { if (v) ink_da_from_iface( iface )->transform = *v; return S_OK; }
static HRESULT WINAPI ink_da_get_DrawAsHighlighter( void *iface, boolean *v ) { if (v) *v = ink_da_from_iface( iface )->highlighter; return S_OK; }
static HRESULT WINAPI ink_da_put_DrawAsHighlighter( void *iface, boolean v ) { ink_da_from_iface( iface )->highlighter = v; return S_OK; }

static HRESULT WINAPI ink_da_get_Kind( void *iface, INT32 *v ) { if (v) *v = ink_da_from_iface( iface )->kind; return S_OK; }
static HRESULT WINAPI ink_da_get_PencilProperties( void *iface, void **v )
{
    struct ink_drawing_attrs *impl = ink_da_from_iface( iface );
    struct ink_pencil_props *pencil;
    if (!v) return E_POINTER;
    pencil = impl->pencil;
    if (!pencil)
    {
        struct ink_pencil_props *created = calloc( 1, sizeof(*created) );
        if (!created) return E_OUTOFMEMORY;
        created->vtbl = ink_pencil_vtbl;
        created->ref = 1;
        created->opacity = 1.0;
        pencil = InterlockedCompareExchangePointer( (void **)&impl->pencil, created, NULL );
        if (pencil)
            free( created );
        else
            pencil = created;
    }
    InterlockedIncrement( &pencil->ref );
    *v = pencil;
    return S_OK;
}

static HRESULT WINAPI ink_da_get_IgnoreTilt( void *iface, boolean *v ) { if (v) *v = ink_da_from_iface( iface )->ignore_tilt; return S_OK; }
static HRESULT WINAPI ink_da_put_IgnoreTilt( void *iface, boolean v ) { ink_da_from_iface( iface )->ignore_tilt = v; return S_OK; }

static const void *ink_da1_vtbl[] =
{
    ink_da_QueryInterface, ink_da_AddRef, ink_da_Release,
    ink_da_GetIids, ink_da_GetRCN, ink_da_GetTL,
    ink_da_get_Color, ink_da_put_Color, ink_da_get_PenTip, ink_da_put_PenTip,
    ink_da_get_Size, ink_da_put_Size, ink_da_get_IgnorePressure, ink_da_put_IgnorePressure,
    ink_da_get_FitToCurve, ink_da_put_FitToCurve,
};
static const void *ink_da2_vtbl[] =
{
    ink_da_QueryInterface, ink_da_AddRef, ink_da_Release,
    ink_da_GetIids, ink_da_GetRCN, ink_da_GetTL,
    ink_da_get_PenTipTransform, ink_da_put_PenTipTransform,
    ink_da_get_DrawAsHighlighter, ink_da_put_DrawAsHighlighter,
};
static const void *ink_da3_vtbl[] =
{
    ink_da_QueryInterface, ink_da_AddRef, ink_da_Release,
    ink_da_GetIids, ink_da_GetRCN, ink_da_GetTL,
    ink_da_get_Kind, ink_da_get_PencilProperties,
};
static const void *ink_da4_vtbl[] =
{
    ink_da_QueryInterface, ink_da_AddRef, ink_da_Release,
    ink_da_GetIids, ink_da_GetRCN, ink_da_GetTL,
    ink_da_get_IgnoreTilt, ink_da_put_IgnoreTilt,
};

static struct ink_drawing_attrs *ink_da_create( INT32 kind )
{
    struct ink_drawing_attrs *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->vtbl1 = ink_da1_vtbl;
    impl->vtbl2 = ink_da2_vtbl;
    impl->vtbl3 = ink_da3_vtbl;
    impl->vtbl4 = ink_da4_vtbl;
    impl->ref = 1;
    impl->color.A = 255;
    impl->size.Width = 2.0f;
    impl->size.Height = 2.0f;
    impl->transform.M11 = 1.0f;
    impl->transform.M22 = 1.0f;
    impl->kind = kind;
    return impl;
}

struct ink_da_factory { const void *vtbl_act; const void *vtbl_stat; };
static struct ink_da_factory ink_da_factory_obj;
static HRESULT WINAPI ink_da_factory_QI( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IActivationFactory ))
        *out = &ink_da_factory_obj.vtbl_act;
    else if (IsEqualGUID( iid, &IID_IInkDrawingAttributesStatics ))
        *out = &ink_da_factory_obj.vtbl_stat;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    return S_OK;
}
static ULONG WINAPI ink_da_factory_AddRef( void *iface ) { return 2; }
static ULONG WINAPI ink_da_factory_Release( void *iface ) { return 1; }
static HRESULT WINAPI ink_da_factory_ActivateInstance( void *iface, IInspectable **out )
{
    struct ink_drawing_attrs *impl;
    if (!out) return E_POINTER;
    if (!(impl = ink_da_create( 0 ))) return E_OUTOFMEMORY;
    *out = (IInspectable *)&impl->vtbl1;
    return S_OK;
}
static HRESULT WINAPI ink_da_stat_CreateForPencil( void *iface, void **out )
{
    struct ink_drawing_attrs *impl;
    if (!out) return E_POINTER;
    if (!(impl = ink_da_create( 1 ))) return E_OUTOFMEMORY;
    *out = &impl->vtbl1;
    return S_OK;
}
static const void *ink_da_factory_act_vtbl[] =
{
    ink_da_factory_QI, ink_da_factory_AddRef, ink_da_factory_Release,
    ink_da_GetIids, ink_da_GetRCN, ink_da_GetTL,
    ink_da_factory_ActivateInstance,
};
static const void *ink_da_factory_stat_vtbl[] =
{
    ink_da_factory_QI, ink_da_factory_AddRef, ink_da_factory_Release,
    ink_da_GetIids, ink_da_GetRCN, ink_da_GetTL,
    ink_da_stat_CreateForPencil,
};
static struct ink_da_factory ink_da_factory_obj =
{
    ink_da_factory_act_vtbl, ink_da_factory_stat_vtbl
};
static IActivationFactory *ink_drawing_attrs_factory = (IActivationFactory *)&ink_da_factory_obj.vtbl_act;

/* ---- Windows.UI.Input.Inking.InkPoint, InkStroke, InkStrokeBuilder, InkStrokeContainer, InkManager, InkAnalyzer ---- */
static const GUID IID_IInkPoint = {0x9f87272b, 0x858c, 0x46a5, {0x9b, 0x41, 0xd1, 0x95, 0x97, 0x04, 0x59, 0xfd}};
static const GUID IID_IInkPoint2 = {0xfba9c3f7, 0xae56, 0x4d5c, {0xbd, 0x2f, 0x0a, 0xc4, 0x5f, 0x5e, 0x4a, 0xf9}};
static const GUID IID_IInkPointFactory = {0x29e5d51c, 0xc98f, 0x405d, {0x9f, 0x3b, 0xe5, 0x3e, 0x31, 0x06, 0x8d, 0x4d}};
static const GUID IID_IInkPointFactory2 = {0xe0145e85, 0xdaff, 0x45f2, {0xad, 0x69, 0x05, 0x0d, 0x82, 0x56, 0xa2, 0x09}};
static const GUID IID_IInkStroke = {0x15144d60, 0xcce3, 0x4fcf, {0x9d, 0x52, 0x11, 0x51, 0x8a, 0xb6, 0xaf, 0xd4}};
static const GUID IID_IInkStroke2 = {0x5db9e4f4, 0xbafa, 0x4de1, {0x89, 0xd3, 0x20, 0x1b, 0x1e, 0xd7, 0xd8, 0x9b}};
static const GUID IID_IInkStroke3 = {0x4a807374, 0x9499, 0x411d, {0xa1, 0xc4, 0x68, 0x85, 0x5d, 0x03, 0xd6, 0x5f}};
static const GUID IID_IInkStrokeBuilder = {0x82bbd1dc, 0x1c63, 0x41dc, {0x9e, 0x07, 0x4b, 0x4a, 0x70, 0xce, 0xd8, 0x01}};
static const GUID IID_IInkStrokeBuilder2 = {0xbd82bc27, 0x731f, 0x4cbc, {0xbb, 0xbf, 0x6d, 0x46, 0x80, 0x44, 0xf1, 0xe5}};
static const GUID IID_IInkStrokeBuilder3 = {0xb2c71fcd, 0x5472, 0x46b1, {0xa8, 0x1d, 0xc3, 0x7a, 0x3d, 0x16, 0x94, 0x41}};
static const GUID IID_IInkStrokeContainer = {0x22accbc6, 0xfaa9, 0x4f14, {0xb6, 0x8c, 0xf6, 0xce, 0xe6, 0x70, 0xae, 0x16}};
static const GUID IID_IInkStrokeContainer2 = {0x8901d364, 0xda36, 0x4bcf, {0x9e, 0x5c, 0xd1, 0x95, 0x82, 0x59, 0x95, 0xb4}};
static const GUID IID_IInkStrokeContainer3 = {0x3d07bea5, 0xbaea, 0x4c82, {0xa7, 0x19, 0x7b, 0x83, 0xda, 0x10, 0x67, 0xd2}};
static const GUID IID_IInkManager = {0x4744737d, 0x671b, 0x4163, {0x9c, 0x95, 0x4e, 0x8d, 0x7a, 0x03, 0x5f, 0xe1}};
static const GUID IID_IInkAnalyzer = {0xf12b8f95, 0x0866, 0x4dc5, {0x8c, 0x77, 0xf8, 0x86, 0x14, 0xdf, 0xe3, 0x8c}};
static const GUID IID_IInkAnalyzerFactory = {0x29138686, 0x1963, 0x49d8, {0x95, 0x89, 0xe1, 0x43, 0x84, 0xc7, 0x69, 0xe3}};
static const GUID IID_IInkAnalysisNode = {0x30831f05, 0x5f64, 0x4a2c, {0xba, 0x37, 0x4f, 0x48, 0x87, 0x87, 0x95, 0x74}};
static const GUID IID_IInkAnalysisRoot = {0x3fb6a3c4, 0x2fde, 0x4061, {0x85, 0x02, 0xa9, 0x0f, 0x32, 0x54, 0x5b, 0x84}};

struct ink_point_f { FLOAT X, Y; };
struct ink_rect_f { FLOAT X, Y, Width, Height; };

/* Empty WinRT IVectorView<T> + IIterable<T> + IIterator<T> */
struct ink_empty_vec
{
    const void *vtbl_vv;
    const void *vtbl_it;
    LONG ref;
};
static const void *ink_empty_vv_vtbl[];
static const void *ink_empty_it_vtbl[];

struct ink_empty_iter
{
    const void *vtbl;
    LONG ref;
};

static HRESULT WINAPI ink_iter_QI( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ))
    {
        *out = iface;
        InterlockedIncrement( &((struct ink_empty_iter *)iface)->ref );
        return S_OK;
    }
    *out = iface;
    InterlockedIncrement( &((struct ink_empty_iter *)iface)->ref );
    return S_OK;
}
static ULONG WINAPI ink_iter_AddRef( void *iface ) { return InterlockedIncrement( &((struct ink_empty_iter *)iface)->ref ); }
static ULONG WINAPI ink_iter_Release( void *iface )
{
    struct ink_empty_iter *it = iface;
    ULONG r = InterlockedDecrement( &it->ref );
    if (!r) free( it );
    return r;
}
static HRESULT WINAPI ink_iter_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI ink_iter_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Foundation.Collections.IIterator", 40, n ); }
static HRESULT WINAPI ink_iter_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI ink_iter_get_Current( void *iface, void **v ) { if (v) *v = NULL; return E_BOUNDS; }
static HRESULT WINAPI ink_iter_get_HasCurrent( void *iface, boolean *v ) { if (v) *v = FALSE; return S_OK; }
static HRESULT WINAPI ink_iter_MoveNext( void *iface, boolean *v ) { if (v) *v = FALSE; return S_OK; }
static HRESULT WINAPI ink_iter_GetMany( void *iface, UINT32 cap, void *items, UINT32 *actual ) { if (actual) *actual = 0; return S_OK; }
static const void *ink_empty_iter_vtbl[] =
{
    ink_iter_QI, ink_iter_AddRef, ink_iter_Release,
    ink_iter_GetIids, ink_iter_GetRCN, ink_iter_GetTL,
    ink_iter_get_Current, ink_iter_get_HasCurrent, ink_iter_MoveNext, ink_iter_GetMany,
};

static struct ink_empty_vec *ink_empty_vec_from_iface( void *iface )
{
    if (*(const void **)iface == ink_empty_vv_vtbl) return CONTAINING_RECORD( iface, struct ink_empty_vec, vtbl_vv );
    return CONTAINING_RECORD( iface, struct ink_empty_vec, vtbl_it );
}
static HRESULT WINAPI ink_vec_QI( void *iface, REFIID iid, void **out )
{
    struct ink_empty_vec *v = ink_empty_vec_from_iface( iface );
    /* Parameterized IVectorView<T>/IIterable<T> UUIDs vary by T; return vtbl_it for IIterable or vtbl_vv otherwise */
    static const GUID IID_IIterable_InkStroke = {0x9cb16245, 0x0c7f, 0x5069, {0xbe, 0xc3, 0x16, 0xd8, 0xc8, 0x99, 0x52, 0x0c}};
    static const GUID IID_IIterable_InkPoint  = {0x9d9c2b2c, 0x5f4e, 0x5d8d, {0x8b, 0x89, 0x2c, 0x62, 0x45, 0xc1, 0x3b, 0xb2}};
    static const GUID IID_IIterable_InkNode   = {0xd74736c8, 0xb183, 0x521d, {0xa8, 0x66, 0x4f, 0x31, 0x28, 0xa8, 0x8e, 0xb8}};
    if (IsEqualGUID( iid, &IID_IIterable_InkStroke ) || IsEqualGUID( iid, &IID_IIterable_InkPoint ) ||
        IsEqualGUID( iid, &IID_IIterable_InkNode ))
        *out = &v->vtbl_it;
    else
        *out = &v->vtbl_vv;
    InterlockedIncrement( &v->ref );
    return S_OK;
}
static ULONG WINAPI ink_vec_AddRef( void *iface ) { return InterlockedIncrement( &ink_empty_vec_from_iface( iface )->ref ); }
static ULONG WINAPI ink_vec_Release( void *iface )
{
    struct ink_empty_vec *v = ink_empty_vec_from_iface( iface );
    ULONG r = InterlockedDecrement( &v->ref );
    if (!r) free( v );
    return r;
}
static HRESULT WINAPI ink_vec_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI ink_vec_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Foundation.Collections.IVectorView", 42, n ); }
static HRESULT WINAPI ink_vec_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI ink_vv_GetAt( void *iface, UINT32 idx, void **out ) { if (out) *out = NULL; return E_BOUNDS; }
static HRESULT WINAPI ink_vv_get_Size( void *iface, UINT32 *out ) { if (out) *out = 0; return S_OK; }
static HRESULT WINAPI ink_vv_IndexOf( void *iface, void *item, UINT32 *idx, boolean *found ) { if (idx) *idx = 0; if (found) *found = FALSE; return S_OK; }
static HRESULT WINAPI ink_vv_GetMany( void *iface, UINT32 start, UINT32 cap, void *items, UINT32 *actual ) { if (actual) *actual = 0; return S_OK; }
static HRESULT WINAPI ink_it_First( void *iface, void **out )
{
    struct ink_empty_iter *it;
    if (!out) return E_POINTER;
    if (!(it = calloc( 1, sizeof(*it) ))) return E_OUTOFMEMORY;
    it->vtbl = ink_empty_iter_vtbl;
    it->ref = 1;
    *out = it;
    return S_OK;
}
static const void *ink_empty_vv_vtbl[] =
{
    ink_vec_QI, ink_vec_AddRef, ink_vec_Release,
    ink_vec_GetIids, ink_vec_GetRCN, ink_vec_GetTL,
    ink_vv_GetAt, ink_vv_get_Size, ink_vv_IndexOf, ink_vv_GetMany,
};
static const void *ink_empty_it_vtbl[] =
{
    ink_vec_QI, ink_vec_AddRef, ink_vec_Release,
    ink_vec_GetIids, ink_vec_GetRCN, ink_vec_GetTL,
    ink_it_First,
};
static HRESULT ink_create_empty_vec( void **out )
{
    struct ink_empty_vec *v;
    if (!out) return E_POINTER;
    if (!(v = calloc( 1, sizeof(*v) ))) return E_OUTOFMEMORY;
    v->vtbl_vv = ink_empty_vv_vtbl;
    v->vtbl_it = ink_empty_it_vtbl;
    v->ref = 1;
    *out = &v->vtbl_vv;
    return S_OK;
}

/* InkPoint */
struct ink_point_obj
{
    const void *vtbl1;
    const void *vtbl2;
    LONG ref;
    struct ink_point_f pos;
    FLOAT pressure;
    FLOAT tilt_x, tilt_y;
    UINT64 timestamp;
};
static const void *ink_point1_vtbl[];
static const void *ink_point2_vtbl[];
static struct ink_point_obj *ink_point_from_iface( void *iface )
{
    if (*(const void **)iface == ink_point1_vtbl) return CONTAINING_RECORD( iface, struct ink_point_obj, vtbl1 );
    return CONTAINING_RECORD( iface, struct ink_point_obj, vtbl2 );
}
static HRESULT WINAPI ink_point_QI( void *iface, REFIID iid, void **out )
{
    struct ink_point_obj *p = ink_point_from_iface( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IInkPoint ))
        *out = &p->vtbl1;
    else if (IsEqualGUID( iid, &IID_IInkPoint2 ))
        *out = &p->vtbl2;
    else { *out = NULL; return E_NOINTERFACE; }
    InterlockedIncrement( &p->ref );
    return S_OK;
}
static ULONG WINAPI ink_point_AddRef( void *iface ) { return InterlockedIncrement( &ink_point_from_iface( iface )->ref ); }
static ULONG WINAPI ink_point_Release( void *iface )
{
    struct ink_point_obj *p = ink_point_from_iface( iface );
    ULONG r = InterlockedDecrement( &p->ref );
    if (!r) free( p );
    return r;
}
static HRESULT WINAPI ink_point_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI ink_point_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.UI.Input.Inking.InkPoint", 32, n ); }
static HRESULT WINAPI ink_point_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI ink_point_get_Position( void *iface, struct ink_point_f *v ) { if (v) *v = ink_point_from_iface( iface )->pos; return S_OK; }
static HRESULT WINAPI ink_point_get_Pressure( void *iface, FLOAT *v ) { if (v) *v = ink_point_from_iface( iface )->pressure; return S_OK; }
static HRESULT WINAPI ink_point_get_TiltX( void *iface, FLOAT *v ) { if (v) *v = ink_point_from_iface( iface )->tilt_x; return S_OK; }
static HRESULT WINAPI ink_point_get_TiltY( void *iface, FLOAT *v ) { if (v) *v = ink_point_from_iface( iface )->tilt_y; return S_OK; }
static HRESULT WINAPI ink_point_get_Timestamp( void *iface, UINT64 *v ) { if (v) *v = ink_point_from_iface( iface )->timestamp; return S_OK; }
static const void *ink_point1_vtbl[] =
{
    ink_point_QI, ink_point_AddRef, ink_point_Release,
    ink_point_GetIids, ink_point_GetRCN, ink_point_GetTL,
    ink_point_get_Position, ink_point_get_Pressure,
};
static const void *ink_point2_vtbl[] =
{
    ink_point_QI, ink_point_AddRef, ink_point_Release,
    ink_point_GetIids, ink_point_GetRCN, ink_point_GetTL,
    ink_point_get_TiltX, ink_point_get_TiltY, ink_point_get_Timestamp,
};
struct ink_point_factory_obj { const void *vtbl1; const void *vtbl2; };
static struct ink_point_factory_obj ink_point_factory_inst;
static HRESULT WINAPI ink_point_factory_QI( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IActivationFactory ) ||
        IsEqualGUID( iid, &IID_IInkPointFactory ))
        *out = &ink_point_factory_inst.vtbl1;
    else if (IsEqualGUID( iid, &IID_IInkPointFactory2 ))
        *out = &ink_point_factory_inst.vtbl2;
    else { *out = NULL; return E_NOINTERFACE; }
    return S_OK;
}
static HRESULT WINAPI ink_point_factory_Create( void *iface, struct ink_point_f pos, FLOAT pressure, void **out )
{
    struct ink_point_obj *p;
    if (!out) return E_POINTER;
    if (!(p = calloc( 1, sizeof(*p) ))) return E_OUTOFMEMORY;
    p->vtbl1 = ink_point1_vtbl;
    p->vtbl2 = ink_point2_vtbl;
    p->ref = 1;
    p->pos = pos;
    p->pressure = pressure;
    *out = &p->vtbl1;
    return S_OK;
}
static HRESULT WINAPI ink_point_factory_Create2( void *iface, struct ink_point_f pos, FLOAT pressure, FLOAT tx, FLOAT ty, UINT64 ts, void **out )
{
    struct ink_point_obj *p;
    if (!out) return E_POINTER;
    if (!(p = calloc( 1, sizeof(*p) ))) return E_OUTOFMEMORY;
    p->vtbl1 = ink_point1_vtbl;
    p->vtbl2 = ink_point2_vtbl;
    p->ref = 1;
    p->pos = pos;
    p->pressure = pressure;
    p->tilt_x = tx;
    p->tilt_y = ty;
    p->timestamp = ts;
    *out = &p->vtbl1;
    return S_OK;
}
static const void *ink_point_factory1_vtbl[] =
{
    ink_point_factory_QI, ink_da_factory_AddRef, ink_da_factory_Release,
    ink_point_GetIids, ink_point_GetRCN, ink_point_GetTL,
    ink_point_factory_Create,
};
static const void *ink_point_factory2_vtbl[] =
{
    ink_point_factory_QI, ink_da_factory_AddRef, ink_da_factory_Release,
    ink_point_GetIids, ink_point_GetRCN, ink_point_GetTL,
    ink_point_factory_Create2,
};
static struct ink_point_factory_obj ink_point_factory_inst = { ink_point_factory1_vtbl, ink_point_factory2_vtbl };
static IActivationFactory *ink_point_factory = (IActivationFactory *)&ink_point_factory_inst.vtbl1;

/* InkStroke */
static LONG ink_next_stroke_id = 1;
struct ink_stroke_obj
{
    const void *vtbl1;
    const void *vtbl2;
    const void *vtbl3;
    LONG ref;
    UINT32 id;
    struct ink_drawing_attrs *attrs;
    struct ink_rect_f bbox;
    struct ink_mat3x2 transform;
    boolean selected;
    boolean recognized;
};
static const void *ink_stroke1_vtbl[];
static const void *ink_stroke2_vtbl[];
static const void *ink_stroke3_vtbl[];
static struct ink_stroke_obj *ink_stroke_from_iface( void *iface )
{
    const void *vt = *(const void **)iface;
    if (vt == ink_stroke1_vtbl) return CONTAINING_RECORD( iface, struct ink_stroke_obj, vtbl1 );
    if (vt == ink_stroke2_vtbl) return CONTAINING_RECORD( iface, struct ink_stroke_obj, vtbl2 );
    return CONTAINING_RECORD( iface, struct ink_stroke_obj, vtbl3 );
}
static HRESULT WINAPI ink_stroke_QI( void *iface, REFIID iid, void **out )
{
    struct ink_stroke_obj *s = ink_stroke_from_iface( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IInkStroke ))
        *out = &s->vtbl1;
    else if (IsEqualGUID( iid, &IID_IInkStroke2 ))
        *out = &s->vtbl2;
    else if (IsEqualGUID( iid, &IID_IInkStroke3 ))
        *out = &s->vtbl3;
    else { *out = NULL; return E_NOINTERFACE; }
    InterlockedIncrement( &s->ref );
    return S_OK;
}
static ULONG WINAPI ink_stroke_AddRef( void *iface ) { return InterlockedIncrement( &ink_stroke_from_iface( iface )->ref ); }
static ULONG WINAPI ink_stroke_Release( void *iface )
{
    struct ink_stroke_obj *s = ink_stroke_from_iface( iface );
    ULONG r = InterlockedDecrement( &s->ref );
    if (!r)
    {
        if (s->attrs) ink_da_Release( &s->attrs->vtbl1 );
        free( s );
    }
    return r;
}
static HRESULT WINAPI ink_stroke_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI ink_stroke_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.UI.Input.Inking.InkStroke", 33, n ); }
static HRESULT WINAPI ink_stroke_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI ink_stroke_get_DrawingAttributes( void *iface, void **out )
{
    struct ink_stroke_obj *s = ink_stroke_from_iface( iface );
    if (!out) return E_POINTER;
    if (!s->attrs) s->attrs = ink_da_create( 0 );
    if (!s->attrs) return E_OUTOFMEMORY;
    InterlockedIncrement( &s->attrs->ref );
    *out = &s->attrs->vtbl1;
    return S_OK;
}
static HRESULT WINAPI ink_stroke_put_DrawingAttributes( void *iface, void *val )
{
    struct ink_stroke_obj *s = ink_stroke_from_iface( iface );
    struct ink_drawing_attrs *da = val ? ink_da_from_iface( val ) : NULL;
    if (da) InterlockedIncrement( &da->ref );
    if (s->attrs) ink_da_Release( &s->attrs->vtbl1 );
    s->attrs = da;
    return S_OK;
}
static HRESULT WINAPI ink_stroke_get_BoundingRect( void *iface, struct ink_rect_f *r ) { if (r) *r = ink_stroke_from_iface( iface )->bbox; return S_OK; }
static HRESULT WINAPI ink_stroke_get_Selected( void *iface, boolean *v ) { if (v) *v = ink_stroke_from_iface( iface )->selected; return S_OK; }
static HRESULT WINAPI ink_stroke_put_Selected( void *iface, boolean v ) { ink_stroke_from_iface( iface )->selected = v; return S_OK; }
static HRESULT WINAPI ink_stroke_get_Recognized( void *iface, boolean *v ) { if (v) *v = ink_stroke_from_iface( iface )->recognized; return S_OK; }
static HRESULT WINAPI ink_stroke_GetRenderingSegments( void *iface, void **out ) { return ink_create_empty_vec( out ); }
static struct ink_stroke_obj *ink_stroke_create( void )
{
    struct ink_stroke_obj *s = calloc( 1, sizeof(*s) );
    if (!s) return NULL;
    s->vtbl1 = ink_stroke1_vtbl;
    s->vtbl2 = ink_stroke2_vtbl;
    s->vtbl3 = ink_stroke3_vtbl;
    s->ref = 1;
    s->id = (UINT32)InterlockedIncrement( &ink_next_stroke_id );
    s->transform.M11 = 1.0f;
    s->transform.M22 = 1.0f;
    return s;
}
static HRESULT WINAPI ink_stroke_Clone( void *iface, void **out )
{
    struct ink_stroke_obj *s = ink_stroke_create();
    if (!out) return E_POINTER;
    if (!s) return E_OUTOFMEMORY;
    *out = &s->vtbl1;
    return S_OK;
}
static HRESULT WINAPI ink_stroke_get_PointTransform( void *iface, struct ink_mat3x2 *m ) { if (m) *m = ink_stroke_from_iface( iface )->transform; return S_OK; }
static HRESULT WINAPI ink_stroke_put_PointTransform( void *iface, const struct ink_mat3x2 *m ) { if (m) ink_stroke_from_iface( iface )->transform = *m; return S_OK; }
static HRESULT WINAPI ink_stroke_GetInkPoints( void *iface, void **out ) { return ink_create_empty_vec( out ); }
static HRESULT WINAPI ink_stroke_get_Id( void *iface, UINT32 *id ) { if (id) *id = ink_stroke_from_iface( iface )->id; return S_OK; }
static HRESULT WINAPI ink_stroke_get_NullPtr( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI ink_stroke_put_NullPtr( void *iface, void *val ) { return S_OK; }
static const void *ink_stroke1_vtbl[] =
{
    ink_stroke_QI, ink_stroke_AddRef, ink_stroke_Release,
    ink_stroke_GetIids, ink_stroke_GetRCN, ink_stroke_GetTL,
    ink_stroke_get_DrawingAttributes, ink_stroke_put_DrawingAttributes,
    ink_stroke_get_BoundingRect, ink_stroke_get_Selected, ink_stroke_put_Selected,
    ink_stroke_get_Recognized, ink_stroke_GetRenderingSegments, ink_stroke_Clone,
};
static const void *ink_stroke2_vtbl[] =
{
    ink_stroke_QI, ink_stroke_AddRef, ink_stroke_Release,
    ink_stroke_GetIids, ink_stroke_GetRCN, ink_stroke_GetTL,
    ink_stroke_get_PointTransform, ink_stroke_put_PointTransform, ink_stroke_GetInkPoints,
};
static const void *ink_stroke3_vtbl[] =
{
    ink_stroke_QI, ink_stroke_AddRef, ink_stroke_Release,
    ink_stroke_GetIids, ink_stroke_GetRCN, ink_stroke_GetTL,
    ink_stroke_get_Id, ink_stroke_get_NullPtr, ink_stroke_put_NullPtr,
    ink_stroke_get_NullPtr, ink_stroke_put_NullPtr,
};

/* InkStrokeBuilder */
struct ink_builder_obj
{
    const void *vtbl1;
    const void *vtbl2;
    const void *vtbl3;
    LONG ref;
};
static const void *ink_builder1_vtbl[];
static const void *ink_builder2_vtbl[];
static const void *ink_builder3_vtbl[];
static struct ink_builder_obj *ink_builder_from_iface( void *iface )
{
    const void *vt = *(const void **)iface;
    if (vt == ink_builder1_vtbl) return CONTAINING_RECORD( iface, struct ink_builder_obj, vtbl1 );
    if (vt == ink_builder2_vtbl) return CONTAINING_RECORD( iface, struct ink_builder_obj, vtbl2 );
    return CONTAINING_RECORD( iface, struct ink_builder_obj, vtbl3 );
}
static HRESULT WINAPI ink_builder_QI( void *iface, REFIID iid, void **out )
{
    struct ink_builder_obj *b = ink_builder_from_iface( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IInkStrokeBuilder ))
        *out = &b->vtbl1;
    else if (IsEqualGUID( iid, &IID_IInkStrokeBuilder2 ))
        *out = &b->vtbl2;
    else if (IsEqualGUID( iid, &IID_IInkStrokeBuilder3 ))
        *out = &b->vtbl3;
    else { *out = NULL; return E_NOINTERFACE; }
    InterlockedIncrement( &b->ref );
    return S_OK;
}
static ULONG WINAPI ink_builder_AddRef( void *iface ) { return InterlockedIncrement( &ink_builder_from_iface( iface )->ref ); }
static ULONG WINAPI ink_builder_Release( void *iface )
{
    struct ink_builder_obj *b = ink_builder_from_iface( iface );
    ULONG r = InterlockedDecrement( &b->ref );
    if (!r) free( b );
    return r;
}
static HRESULT WINAPI ink_builder_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.UI.Input.Inking.InkStrokeBuilder", 40, n ); }
static HRESULT WINAPI ink_builder_BeginStroke( void *iface, void *pt ) { return S_OK; }
static HRESULT WINAPI ink_builder_AppendToStroke( void *iface, void *pt, void **prev ) { if (prev) *prev = NULL; return S_OK; }
static HRESULT WINAPI ink_builder_EndStroke( void *iface, void *pt, void **stroke )
{
    struct ink_stroke_obj *s = ink_stroke_create();
    if (!stroke) return E_POINTER;
    if (!s) return E_OUTOFMEMORY;
    *stroke = &s->vtbl1;
    return S_OK;
}
static HRESULT WINAPI ink_builder_CreateStroke( void *iface, void *pts, void **stroke )
{
    struct ink_stroke_obj *s = ink_stroke_create();
    if (!stroke) return E_POINTER;
    if (!s) return E_OUTOFMEMORY;
    *stroke = &s->vtbl1;
    return S_OK;
}
static HRESULT WINAPI ink_builder_SetDefaultDrawingAttributes( void *iface, void *da ) { return S_OK; }
static HRESULT WINAPI ink_builder_CreateStrokeFromInkPoints( void *iface, void *pts, const struct ink_mat3x2 *m, void **stroke )
{
    struct ink_stroke_obj *s = ink_stroke_create();
    if (!stroke) return E_POINTER;
    if (!s) return E_OUTOFMEMORY;
    *stroke = &s->vtbl1;
    return S_OK;
}
static HRESULT WINAPI ink_builder_CreateStrokeFromInkPoints3( void *iface, void *pts, const struct ink_mat3x2 *m, void *t0, void *dur, void **stroke )
{
    struct ink_stroke_obj *s = ink_stroke_create();
    if (!stroke) return E_POINTER;
    if (!s) return E_OUTOFMEMORY;
    *stroke = &s->vtbl1;
    return S_OK;
}
static const void *ink_builder1_vtbl[] =
{
    ink_builder_QI, ink_builder_AddRef, ink_builder_Release,
    ink_stroke_GetIids, ink_builder_GetRCN, ink_stroke_GetTL,
    ink_builder_BeginStroke, ink_builder_AppendToStroke, ink_builder_EndStroke,
    ink_builder_CreateStroke, ink_builder_SetDefaultDrawingAttributes,
};
static const void *ink_builder2_vtbl[] =
{
    ink_builder_QI, ink_builder_AddRef, ink_builder_Release,
    ink_stroke_GetIids, ink_builder_GetRCN, ink_stroke_GetTL,
    ink_builder_CreateStrokeFromInkPoints,
};
static const void *ink_builder3_vtbl[] =
{
    ink_builder_QI, ink_builder_AddRef, ink_builder_Release,
    ink_stroke_GetIids, ink_builder_GetRCN, ink_stroke_GetTL,
    ink_builder_CreateStrokeFromInkPoints3,
};
static HRESULT WINAPI ink_builder_factory_QI( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IActivationFactory ))
    { *out = iface; return S_OK; }
    *out = NULL; return E_NOINTERFACE;
}
static HRESULT WINAPI ink_builder_factory_ActivateInstance( void *iface, IInspectable **out )
{
    struct ink_builder_obj *b;
    if (!out) return E_POINTER;
    if (!(b = calloc( 1, sizeof(*b) ))) return E_OUTOFMEMORY;
    b->vtbl1 = ink_builder1_vtbl;
    b->vtbl2 = ink_builder2_vtbl;
    b->vtbl3 = ink_builder3_vtbl;
    b->ref = 1;
    *out = (IInspectable *)&b->vtbl1;
    return S_OK;
}
static const void *ink_builder_factory_vtbl[] =
{
    ink_builder_factory_QI, ink_da_factory_AddRef, ink_da_factory_Release,
    ink_stroke_GetIids, ink_builder_GetRCN, ink_stroke_GetTL,
    ink_builder_factory_ActivateInstance,
};
static const void *ink_builder_factory_obj = ink_builder_factory_vtbl;
static IActivationFactory *ink_stroke_builder_factory = (IActivationFactory *)&ink_builder_factory_obj;

/* InkStrokeContainer + InkManager */
struct ink_container_obj
{
    const void *vtbl1;
    const void *vtbl2;
    const void *vtbl3;
    const void *vtbl_mgr;
    LONG ref;
    BOOL is_manager;
};
static const void *ink_cont1_vtbl[];
static const void *ink_cont2_vtbl[];
static const void *ink_cont3_vtbl[];
static const void *ink_mgr_vtbl[];
static struct ink_container_obj *ink_cont_from_iface( void *iface )
{
    const void *vt = *(const void **)iface;
    if (vt == ink_cont1_vtbl) return CONTAINING_RECORD( iface, struct ink_container_obj, vtbl1 );
    if (vt == ink_cont2_vtbl) return CONTAINING_RECORD( iface, struct ink_container_obj, vtbl2 );
    if (vt == ink_cont3_vtbl) return CONTAINING_RECORD( iface, struct ink_container_obj, vtbl3 );
    return CONTAINING_RECORD( iface, struct ink_container_obj, vtbl_mgr );
}
static HRESULT WINAPI ink_cont_QI( void *iface, REFIID iid, void **out )
{
    struct ink_container_obj *c = ink_cont_from_iface( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IInkStrokeContainer ))
        *out = &c->vtbl1;
    else if (IsEqualGUID( iid, &IID_IInkStrokeContainer2 ))
        *out = &c->vtbl2;
    else if (IsEqualGUID( iid, &IID_IInkStrokeContainer3 ))
        *out = &c->vtbl3;
    else if (c->is_manager && IsEqualGUID( iid, &IID_IInkManager ))
        *out = &c->vtbl_mgr;
    else { *out = NULL; return E_NOINTERFACE; }
    InterlockedIncrement( &c->ref );
    return S_OK;
}
static ULONG WINAPI ink_cont_AddRef( void *iface ) { return InterlockedIncrement( &ink_cont_from_iface( iface )->ref ); }
static ULONG WINAPI ink_cont_Release( void *iface )
{
    struct ink_container_obj *c = ink_cont_from_iface( iface );
    ULONG r = InterlockedDecrement( &c->ref );
    if (!r) free( c );
    return r;
}
static HRESULT WINAPI ink_cont_GetRCN( void *iface, HSTRING *n )
{
    return ink_cont_from_iface( iface )->is_manager
        ? WindowsCreateString( L"Windows.UI.Input.Inking.InkManager", 34, n )
        : WindowsCreateString( L"Windows.UI.Input.Inking.InkStrokeContainer", 42, n );
}
static HRESULT WINAPI ink_cont_get_BoundingRect( void *iface, struct ink_rect_f *r ) { if (r) memset( r, 0, sizeof(*r) ); return S_OK; }
static HRESULT WINAPI ink_cont_AddStroke( void *iface, void *s ) { return S_OK; }
static HRESULT WINAPI ink_cont_RetRect( void *iface, struct ink_rect_f *r ) { if (r) memset( r, 0, sizeof(*r) ); return S_OK; }
static HRESULT WINAPI ink_cont_RetRect1( void *iface, struct ink_point_f a, struct ink_rect_f *r ) { if (r) memset( r, 0, sizeof(*r) ); return S_OK; }
static HRESULT WINAPI ink_cont_RetRect2( void *iface, struct ink_point_f a, struct ink_point_f b, struct ink_rect_f *r ) { if (r) memset( r, 0, sizeof(*r) ); return S_OK; }
static HRESULT WINAPI ink_cont_SelectWithPoly( void *iface, void *p, struct ink_rect_f *r ) { if (r) memset( r, 0, sizeof(*r) ); return S_OK; }
static HRESULT WINAPI ink_cont_Noop( void *iface ) { return S_OK; }
static HRESULT WINAPI ink_cont_CanPaste( void *iface, boolean *b ) { if (b) *b = FALSE; return S_OK; }
static HRESULT WINAPI ink_cont_AsyncOut( void *iface, void *stream, void **op ) { if (op) *op = NULL; return E_NOTIMPL; }
static HRESULT WINAPI ink_cont_UpdateRec( void *iface, void *res ) { return S_OK; }
static HRESULT WINAPI ink_cont_GetStrokes( void *iface, void **out ) { return ink_create_empty_vec( out ); }
static HRESULT WINAPI ink_cont_GetRecResults( void *iface, void **out ) { return ink_create_empty_vec( out ); }
static HRESULT WINAPI ink_cont_AddStrokes( void *iface, void *strokes ) { return S_OK; }
static HRESULT WINAPI ink_cont_SaveWithFormat( void *iface, void *stream, INT32 fmt, void **op ) { if (op) *op = NULL; return E_NOTIMPL; }
static HRESULT WINAPI ink_cont_GetStrokeById( void *iface, UINT32 id, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI ink_mgr_get_Mode( void *iface, INT32 *m ) { if (m) *m = 0; return S_OK; }
static HRESULT WINAPI ink_mgr_put_Mode( void *iface, INT32 m ) { return S_OK; }
static HRESULT WINAPI ink_mgr_ProcessPointer( void *iface, void *pt, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI ink_mgr_SetDefaultDA( void *iface, void *da ) { return S_OK; }
static HRESULT WINAPI ink_mgr_RecognizeAsync( void *iface, INT32 tgt, void **op ) { if (op) *op = NULL; return E_NOTIMPL; }
static const void *ink_cont1_vtbl[] =
{
    ink_cont_QI, ink_cont_AddRef, ink_cont_Release,
    ink_stroke_GetIids, ink_cont_GetRCN, ink_stroke_GetTL,
    ink_cont_get_BoundingRect, ink_cont_AddStroke, ink_cont_RetRect, ink_cont_RetRect1,
    ink_cont_SelectWithPoly, ink_cont_RetRect2, ink_cont_Noop, ink_cont_RetRect1,
    ink_cont_CanPaste, ink_cont_AsyncOut, ink_cont_AsyncOut, ink_cont_UpdateRec,
    ink_cont_GetStrokes, ink_cont_GetRecResults,
};
static const void *ink_cont2_vtbl[] =
{
    ink_cont_QI, ink_cont_AddRef, ink_cont_Release,
    ink_stroke_GetIids, ink_cont_GetRCN, ink_stroke_GetTL,
    ink_cont_AddStrokes, ink_cont_Noop,
};
static const void *ink_cont3_vtbl[] =
{
    ink_cont_QI, ink_cont_AddRef, ink_cont_Release,
    ink_stroke_GetIids, ink_cont_GetRCN, ink_stroke_GetTL,
    ink_cont_SaveWithFormat, ink_cont_GetStrokeById,
};
static const void *ink_mgr_vtbl[] =
{
    ink_cont_QI, ink_cont_AddRef, ink_cont_Release,
    ink_stroke_GetIids, ink_cont_GetRCN, ink_stroke_GetTL,
    ink_mgr_get_Mode, ink_mgr_put_Mode, ink_mgr_ProcessPointer, ink_mgr_ProcessPointer,
    ink_mgr_ProcessPointer, ink_mgr_SetDefaultDA, ink_mgr_RecognizeAsync,
};
static HRESULT WINAPI ink_cont_factory_ActivateInstance( void *iface, IInspectable **out )
{
    struct ink_container_obj *c;
    if (!out) return E_POINTER;
    if (!(c = calloc( 1, sizeof(*c) ))) return E_OUTOFMEMORY;
    c->vtbl1 = ink_cont1_vtbl;
    c->vtbl2 = ink_cont2_vtbl;
    c->vtbl3 = ink_cont3_vtbl;
    c->vtbl_mgr = ink_mgr_vtbl;
    c->ref = 1;
    *out = (IInspectable *)&c->vtbl1;
    return S_OK;
}
static HRESULT WINAPI ink_mgr_factory_ActivateInstance( void *iface, IInspectable **out )
{
    struct ink_container_obj *c;
    if (!out) return E_POINTER;
    if (!(c = calloc( 1, sizeof(*c) ))) return E_OUTOFMEMORY;
    c->vtbl1 = ink_cont1_vtbl;
    c->vtbl2 = ink_cont2_vtbl;
    c->vtbl3 = ink_cont3_vtbl;
    c->vtbl_mgr = ink_mgr_vtbl;
    c->ref = 1;
    c->is_manager = TRUE;
    *out = (IInspectable *)&c->vtbl_mgr;
    return S_OK;
}
static const void *ink_cont_factory_vtbl[] =
{
    ink_builder_factory_QI, ink_da_factory_AddRef, ink_da_factory_Release,
    ink_stroke_GetIids, ink_cont_GetRCN, ink_stroke_GetTL,
    ink_cont_factory_ActivateInstance,
};
static const void *ink_mgr_factory_vtbl[] =
{
    ink_builder_factory_QI, ink_da_factory_AddRef, ink_da_factory_Release,
    ink_stroke_GetIids, ink_cont_GetRCN, ink_stroke_GetTL,
    ink_mgr_factory_ActivateInstance,
};
static const void *ink_cont_factory_obj = ink_cont_factory_vtbl;
static const void *ink_mgr_factory_obj = ink_mgr_factory_vtbl;
static IActivationFactory *ink_stroke_container_factory = (IActivationFactory *)&ink_cont_factory_obj;
static IActivationFactory *ink_manager_factory = (IActivationFactory *)&ink_mgr_factory_obj;

/* InkAnalyzer */
struct ink_analysis_root_obj
{
    const void *vtbl_root;
    const void *vtbl_node;
    LONG ref;
};
static const void *ink_aroot_vtbl[];
static const void *ink_anode_vtbl[];
static struct ink_analysis_root_obj *ink_aroot_from_iface( void *iface )
{
    if (*(const void **)iface == ink_aroot_vtbl) return CONTAINING_RECORD( iface, struct ink_analysis_root_obj, vtbl_root );
    return CONTAINING_RECORD( iface, struct ink_analysis_root_obj, vtbl_node );
}
static HRESULT WINAPI ink_aroot_QI( void *iface, REFIID iid, void **out )
{
    struct ink_analysis_root_obj *r = ink_aroot_from_iface( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IInkAnalysisRoot ))
        *out = &r->vtbl_root;
    else if (IsEqualGUID( iid, &IID_IInkAnalysisNode ))
        *out = &r->vtbl_node;
    else { *out = NULL; return E_NOINTERFACE; }
    InterlockedIncrement( &r->ref );
    return S_OK;
}
static ULONG WINAPI ink_aroot_AddRef( void *iface ) { return InterlockedIncrement( &ink_aroot_from_iface( iface )->ref ); }
static ULONG WINAPI ink_aroot_Release( void *iface )
{
    struct ink_analysis_root_obj *r = ink_aroot_from_iface( iface );
    ULONG c = InterlockedDecrement( &r->ref );
    if (!c) free( r );
    return c;
}
static HRESULT WINAPI ink_aroot_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.UI.Input.Inking.Analysis.InkAnalysisRoot", 49, n ); }
static HRESULT WINAPI ink_aroot_get_RecognizedText( void *iface, HSTRING *n ) { return WindowsCreateString( L"", 0, n ); }
static HRESULT WINAPI ink_aroot_FindNodes( void *iface, INT32 kind, void **out ) { return ink_create_empty_vec( out ); }
static HRESULT WINAPI ink_anode_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI ink_anode_get_Kind( void *iface, INT32 *k ) { if (k) *k = 1; return S_OK; }
static HRESULT WINAPI ink_anode_get_BoundingRect( void *iface, struct ink_rect_f *r ) { if (r) memset( r, 0, sizeof(*r) ); return S_OK; }
static HRESULT WINAPI ink_anode_get_RotatedBoundingRect( void *iface, void **out ) { return ink_create_empty_vec( out ); }
static HRESULT WINAPI ink_anode_get_Children( void *iface, void **out ) { return ink_create_empty_vec( out ); }
static HRESULT WINAPI ink_anode_get_Parent( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI ink_anode_GetStrokeIds( void *iface, void **out ) { return ink_create_empty_vec( out ); }
static const void *ink_aroot_vtbl[] =
{
    ink_aroot_QI, ink_aroot_AddRef, ink_aroot_Release,
    ink_stroke_GetIids, ink_aroot_GetRCN, ink_stroke_GetTL,
    ink_aroot_get_RecognizedText, ink_aroot_FindNodes,
};
static const void *ink_anode_vtbl[] =
{
    ink_aroot_QI, ink_aroot_AddRef, ink_aroot_Release,
    ink_stroke_GetIids, ink_aroot_GetRCN, ink_stroke_GetTL,
    ink_anode_get_Id, ink_anode_get_Kind, ink_anode_get_BoundingRect,
    ink_anode_get_RotatedBoundingRect, ink_anode_get_Children, ink_anode_get_Parent,
    ink_anode_GetStrokeIds,
};

struct ink_analyzer_obj
{
    const void *vtbl;
    LONG ref;
    struct ink_analysis_root_obj *root;
};
static HRESULT WINAPI ink_analyzer_QI( void *iface, REFIID iid, void **out )
{
    struct ink_analyzer_obj *a = iface;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IInkAnalyzer ))
    {
        *out = a;
        InterlockedIncrement( &a->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI ink_analyzer_AddRef( void *iface ) { return InterlockedIncrement( &((struct ink_analyzer_obj *)iface)->ref ); }
static ULONG WINAPI ink_analyzer_Release( void *iface )
{
    struct ink_analyzer_obj *a = iface;
    ULONG r = InterlockedDecrement( &a->ref );
    if (!r)
    {
        if (a->root) ink_aroot_Release( &a->root->vtbl_root );
        free( a );
    }
    return r;
}
static HRESULT WINAPI ink_analyzer_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.UI.Input.Inking.Analysis.InkAnalyzer", 44, n ); }
static HRESULT WINAPI ink_analyzer_get_AnalysisRoot( void *iface, void **out )
{
    struct ink_analyzer_obj *a = iface;
    if (!out) return E_POINTER;
    if (!a->root)
    {
        if (!(a->root = calloc( 1, sizeof(*a->root) ))) return E_OUTOFMEMORY;
        a->root->vtbl_root = ink_aroot_vtbl;
        a->root->vtbl_node = ink_anode_vtbl;
        a->root->ref = 1;
    }
    InterlockedIncrement( &a->root->ref );
    *out = &a->root->vtbl_root;
    return S_OK;
}
static HRESULT WINAPI ink_analyzer_get_IsAnalyzing( void *iface, boolean *v ) { if (v) *v = FALSE; return S_OK; }
static HRESULT WINAPI ink_analyzer_OneArg( void *iface, void *p ) { return S_OK; }
static HRESULT WINAPI ink_analyzer_NoArg( void *iface ) { return S_OK; }
static HRESULT WINAPI ink_analyzer_RemId( void *iface, UINT32 id ) { return S_OK; }
static HRESULT WINAPI ink_analyzer_SetKind( void *iface, UINT32 id, INT32 k ) { return S_OK; }
static HRESULT WINAPI ink_analyzer_AnalyzeAsync( void *iface, void **op ) { if (op) *op = NULL; return E_NOTIMPL; }
static const void *ink_analyzer_vtbl[] =
{
    ink_analyzer_QI, ink_analyzer_AddRef, ink_analyzer_Release,
    ink_stroke_GetIids, ink_analyzer_GetRCN, ink_stroke_GetTL,
    ink_analyzer_get_AnalysisRoot, ink_analyzer_get_IsAnalyzing,
    ink_analyzer_OneArg, ink_analyzer_OneArg, ink_analyzer_NoArg,
    ink_analyzer_RemId, ink_analyzer_OneArg, ink_analyzer_OneArg,
    ink_analyzer_SetKind, ink_analyzer_AnalyzeAsync,
};
static HRESULT WINAPI ink_analyzer_factory_QI( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IActivationFactory ) ||
        IsEqualGUID( iid, &IID_IInkAnalyzerFactory ))
    { *out = iface; return S_OK; }
    *out = NULL; return E_NOINTERFACE;
}
static HRESULT WINAPI ink_analyzer_factory_Create( void *iface, IInspectable **out )
{
    struct ink_analyzer_obj *a;
    if (!out) return E_POINTER;
    if (!(a = calloc( 1, sizeof(*a) ))) return E_OUTOFMEMORY;
    a->vtbl = ink_analyzer_vtbl;
    a->ref = 1;
    *out = (IInspectable *)a;
    return S_OK;
}
static const void *ink_analyzer_factory_vtbl[] =
{
    ink_analyzer_factory_QI, ink_da_factory_AddRef, ink_da_factory_Release,
    ink_stroke_GetIids, ink_analyzer_GetRCN, ink_stroke_GetTL,
    ink_analyzer_factory_Create,
};
static const void *ink_analyzer_factory_obj = ink_analyzer_factory_vtbl;
static IActivationFactory *ink_analyzer_factory = (IActivationFactory *)&ink_analyzer_factory_obj;

HRESULT WINAPI DllGetActivationFactory( HSTRING classid, IActivationFactory **factory )
{
    const WCHAR *buffer = WindowsGetStringRawBuffer( classid, NULL );

    TRACE( "class %s, factory %p.\n", debugstr_hstring(classid), factory );

    *factory = NULL;

    if (!wcscmp( buffer, RuntimeClass_Windows_UI_ViewManagement_AccessibilitySettings ))
        IActivationFactory_QueryInterface( accessibilitysettings_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, RuntimeClass_Windows_UI_ViewManagement_UISettings ))
        IActivationFactory_QueryInterface( uisettings_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, RuntimeClass_Windows_UI_ViewManagement_UIViewSettings ))
        IActivationFactory_QueryInterface( uiviewsettings_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, RuntimeClass_Windows_UI_ViewManagement_InputPane ))
        IActivationFactory_QueryInterface( inputpane_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, RuntimeClass_Windows_UI_Core_CoreWindow ))
        IActivationFactory_QueryInterface( corewindow_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Core.CoreCursor" ))
        IActivationFactory_QueryInterface( core_cursor_factory, &IID_IActivationFactory, (void **)factory );

    /*
     * Windows App SDK types the XAML parser activates by class id; no framework
     * module has them in its activation table (the WinAppSDK modules answer
     * CLASS_E_CLASSNOTAVAILABLE for FontWeights), so the registry routes them here.
     */
    if (!wcscmp( buffer, RuntimeClass_Microsoft_UI_Text_FontWeights ) ||
        !wcscmp( buffer, L"Windows.UI.Text.FontWeights" ))
        IActivationFactory_QueryInterface( fontweights_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.Foundation.IReference`1<Windows.UI.Text.FontWeight>" ))
        IActivationFactory_QueryInterface( fontweight_reference_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Colors" ))
        IActivationFactory_QueryInterface( colors_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, RuntimeClass_Windows_UI_Input_GestureRecognizer ))
        IActivationFactory_QueryInterface( gesturerecognizer_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Input.Inking.InkDrawingAttributes" ))
        IActivationFactory_QueryInterface( ink_drawing_attrs_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Input.Inking.InkPoint" ))
        IActivationFactory_QueryInterface( ink_point_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Input.Inking.InkStrokeBuilder" ))
        IActivationFactory_QueryInterface( ink_stroke_builder_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Input.Inking.InkStrokeContainer" ))
        IActivationFactory_QueryInterface( ink_stroke_container_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Input.Inking.InkManager" ))
        IActivationFactory_QueryInterface( ink_manager_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Input.Inking.Analysis.InkAnalyzer" ))
        IActivationFactory_QueryInterface( ink_analyzer_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Core.Preview.SystemNavigationManagerPreview" ))
        IActivationFactory_QueryInterface( sys_nav_preview_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Microsoft.UI.Windowing.AppWindow" ))
        IActivationFactory_QueryInterface( appwindow_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.WindowManagement.AppWindow" ))
        IActivationFactory_QueryInterface( uwp_appwindow_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.WindowManagement.Preview.WindowManagementPreview" ))
        IActivationFactory_QueryInterface( wm_preview_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Core.SystemNavigationManager" ))
        IActivationFactory_QueryInterface( sys_nav_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.ApplicationSettings.SettingsCommand" ))
        IActivationFactory_QueryInterface( settings_cmd_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.ApplicationSettings.WebAccountProviderCommand" ))
        IActivationFactory_QueryInterface( wapc_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.ApplicationSettings.AccountsSettingsPane" ))
        IActivationFactory_QueryInterface( accounts_settings_pane_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Shell.TaskbarManager" ))
        IActivationFactory_QueryInterface( taskbar_mgr_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Shell.FocusSessionManager" ))
        IActivationFactory_QueryInterface( focus_mgr_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.StartScreen.JumpList" ))
        IActivationFactory_QueryInterface( jumplist_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Popups.MessageDialog" ) ||
        !wcscmp( buffer, L"Windows.UI.Popups.UICommand" ))
        IActivationFactory_QueryInterface( popup_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Popups.UICommandSeparator" ))
        IActivationFactory_QueryInterface( uicmd_separator_factory, &IID_IActivationFactory, (void **)factory );

    if (!wcscmp( buffer, L"Windows.UI.Popups.PopupMenu" ))
        IActivationFactory_QueryInterface( popupmenu_factory, &IID_IActivationFactory, (void **)factory );

    if (*factory) return S_OK;
    /* This module is reached through the ext-ms-win-windowing-internal-l1-1-0 apiset as
     * Windowing_DllGetActivationFactory, and the Windows App SDK chains that probe to its own
     * activation factories only on E_NOINTERFACE - the value the generated C++/WinRT factories
     * of the system modules report for classes they do not implement. */
    return E_NOINTERFACE;
}
