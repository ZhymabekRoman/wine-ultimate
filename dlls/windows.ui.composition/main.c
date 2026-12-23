/* WinRT Windows.UI.Composition Implementation
 *
 * Copyright 2026 wine-ultimate contributors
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

WINE_DEFAULT_DEBUG_CHANNEL(composition);

extern IActivationFactory *compositor_factory_get( void );

static const GUID IID_ICompositionEffectSourceParameterFactory_local =
    { 0xb3d9f276, 0xaba3, 0x4724, { 0xac, 0xf3, 0xd0, 0x39, 0x74, 0x64, 0xdb, 0x1c } };
static const GUID IID_ICompositionEffectSourceParameter_local =
    { 0x859e13ec, 0x6952, 0x4d48, { 0x96, 0x47, 0x3f, 0x7e, 0x8e, 0x5d, 0x06, 0x7c } };
static const GUID IID_IGraphicsEffectSource_local =
    { 0x2d8f9ddc, 0x4339, 0x4eb9, { 0x92, 0x16, 0xf9, 0xde, 0xb7, 0x56, 0x58, 0xa2 } };
static const GUID IID_ICompositionPathFactory_local =
    { 0x9c1e8c6a, 0x0f33, 0x4751, { 0x94, 0x37, 0xeb, 0x3f, 0xb9, 0xd3, 0xab, 0x07 } };
static const GUID IID_ICompositionPath_local =
    { 0x66da1d5f, 0x2e10, 0x4f22, { 0x8a, 0x06, 0x0a, 0x81, 0x51, 0x91, 0x9e, 0x60 } };
static const GUID IID_IGeometrySource2D_local =
    { 0xcaff7902, 0x670c, 0x4181, { 0xa6, 0x24, 0xda, 0x97, 0x72, 0x03, 0xb8, 0x45 } };

struct cesp_obj
{
    const void *vtbl;
    struct winrt_obj core;
    HSTRING name;
};

static void WINAPI cesp_destroy( struct winrt_obj *obj );

static const struct winrt_flat_face_entry cesp_faces[] =
{
    { &IID_ICompositionEffectSourceParameter_local, offsetof( struct cesp_obj, vtbl ) },
    { &IID_IGraphicsEffectSource_local, offsetof( struct cesp_obj, vtbl ) },
};
static const struct winrt_type cesp_type =
{
    "Windows.UI.Composition.CompositionEffectSourceParameter",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, cesp_destroy, NULL, 0,
    cesp_faces, ARRAY_SIZE( cesp_faces ),
};

static inline struct cesp_obj *impl_from_cesp( void *iface )
{
    return CONTAINING_RECORD( iface, struct cesp_obj, vtbl );
}

static void WINAPI cesp_destroy( struct winrt_obj *obj )
{
    struct cesp_obj *impl = CONTAINING_RECORD( obj, struct cesp_obj, core );

    if (impl->name) WindowsDeleteString( impl->name );
    free( impl );
}

static HRESULT WINAPI cesp_QI( void *iface, REFIID iid, void **out )
{
    struct cesp_obj *obj = impl_from_cesp( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &obj->core, iface, iid, out );
}
static ULONG WINAPI cesp_AddRef( void *iface ) { return winrt_obj_addref( &impl_from_cesp( iface )->core ); }
static ULONG WINAPI cesp_Release( void *iface ) { return winrt_obj_release( &impl_from_cesp( iface )->core ); }
static HRESULT WINAPI cesp_GetIids( void *iface, ULONG *cnt, IID **iids )
{
    return winrt_obj_get_iids( &cesp_type, cnt, iids );
}
static HRESULT WINAPI cesp_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Composition.CompositionEffectSourceParameter", 55, name );
}
static HRESULT WINAPI cesp_GetTrustLevel( void *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI cesp_get_Name( void *iface, HSTRING *name )
{
    struct cesp_obj *obj = impl_from_cesp( iface );
    if (!name) return E_POINTER;
    return WindowsDuplicateString( obj->name, name );
}
static const void *cesp_vtbl[] =
{
    cesp_QI, cesp_AddRef, cesp_Release,
    cesp_GetIids, cesp_GetRuntimeClassName, cesp_GetTrustLevel,
    cesp_get_Name,
};

struct comp_static_factory
{
    const void **vtbl;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry cesp_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct comp_static_factory, vtbl ) },
    { &IID_ICompositionEffectSourceParameterFactory_local, offsetof( struct comp_static_factory, vtbl ) },
};
static const struct winrt_type cesp_factory_type =
{
    "Windows.UI.Composition.CompositionEffectSourceParameter",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    cesp_factory_faces, ARRAY_SIZE( cesp_factory_faces ),
};

static inline struct comp_static_factory *impl_from_static_factory( void *iface )
{
    return CONTAINING_RECORD( iface, struct comp_static_factory, vtbl );
}

static HRESULT WINAPI cesp_factory_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    struct comp_static_factory *obj = impl_from_static_factory( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &obj->core, iface, iid, out );
}
static ULONG WINAPI cesp_factory_AddRef( IActivationFactory *iface ) { return winrt_obj_addref( &impl_from_static_factory( iface )->core ); }
static ULONG WINAPI cesp_factory_Release( IActivationFactory *iface ) { return winrt_obj_release( &impl_from_static_factory( iface )->core ); }
static HRESULT WINAPI cesp_factory_GetIids( IActivationFactory *iface, ULONG *cnt, IID **iids )
{
    return winrt_obj_get_iids( &cesp_factory_type, cnt, iids );
}
static HRESULT WINAPI cesp_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Composition.CompositionEffectSourceParameter", 55, name );
}
static HRESULT WINAPI cesp_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI cesp_factory_Create( IActivationFactory *iface, HSTRING name, void **out )
{
    struct cesp_obj *obj;
    if (!out) return E_POINTER;
    obj = calloc( 1, sizeof(*obj) );
    if (!obj) return E_OUTOFMEMORY;
    obj->vtbl = cesp_vtbl;
    winrt_obj_init_flat( &obj->core, &cesp_type, &obj->vtbl );
    if (name) WindowsDuplicateString( name, &obj->name );
    *out = obj;
    return S_OK;
}
static const void *cesp_factory_vtbl[] =
{
    cesp_factory_QI, cesp_factory_AddRef, cesp_factory_Release,
    cesp_factory_GetIids, cesp_factory_GetRuntimeClassName, cesp_factory_GetTrustLevel,
    cesp_factory_Create,
};
static struct comp_static_factory cesp_factory_obj = { cesp_factory_vtbl };

struct cpath_obj
{
    const void *vtbl;
    struct winrt_obj core;
    IUnknown *source;
};

static void WINAPI cpath_destroy( struct winrt_obj *obj );
static const GUID *const cpath_reject_iids[] = { &IID_IMarshal };
static const struct winrt_flat_face_entry cpath_faces[] =
{
    { &IID_ICompositionPath_local, offsetof( struct cpath_obj, vtbl ) },
    { &IID_IGeometrySource2D_local, offsetof( struct cpath_obj, vtbl ) },
};
static const struct winrt_type cpath_type =
{
    "Windows.UI.Composition.CompositionPath",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, cpath_destroy, cpath_reject_iids, ARRAY_SIZE( cpath_reject_iids ),
    cpath_faces, ARRAY_SIZE( cpath_faces ),
};

static inline struct cpath_obj *impl_from_cpath( void *iface )
{
    return CONTAINING_RECORD( iface, struct cpath_obj, vtbl );
}

static void WINAPI cpath_destroy( struct winrt_obj *obj )
{
    struct cpath_obj *impl = CONTAINING_RECORD( obj, struct cpath_obj, core );

    if (impl->source) IUnknown_Release( impl->source );
    free( impl );
}

static HRESULT WINAPI cpath_QI( void *iface, REFIID iid, void **out )
{
    struct cpath_obj *obj = impl_from_cpath( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &obj->core, iface, iid, out );
}
static ULONG WINAPI cpath_AddRef( void *iface ) { return winrt_obj_addref( &impl_from_cpath( iface )->core ); }
static ULONG WINAPI cpath_Release( void *iface ) { return winrt_obj_release( &impl_from_cpath( iface )->core ); }
static HRESULT WINAPI cpath_GetIids( void *iface, ULONG *cnt, IID **iids )
{
    return winrt_obj_get_iids( &cpath_type, cnt, iids );
}
static HRESULT WINAPI cpath_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Composition.CompositionPath", 38, name );
}
static HRESULT WINAPI cpath_GetTrustLevel( void *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}
static const void *cpath_vtbl[] =
{
    cpath_QI, cpath_AddRef, cpath_Release,
    cpath_GetIids, cpath_GetRuntimeClassName, cpath_GetTrustLevel,
};

static const struct winrt_flat_face_entry cpath_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct comp_static_factory, vtbl ) },
    { &IID_ICompositionPathFactory_local, offsetof( struct comp_static_factory, vtbl ) },
};
static const struct winrt_type cpath_factory_type =
{
    "Windows.UI.Composition.CompositionPath",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    cpath_factory_faces, ARRAY_SIZE( cpath_factory_faces ),
};

static HRESULT WINAPI cpath_factory_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    struct comp_static_factory *obj = impl_from_static_factory( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &obj->core, iface, iid, out );
}
static ULONG WINAPI cpath_factory_AddRef( IActivationFactory *iface ) { return winrt_obj_addref( &impl_from_static_factory( iface )->core ); }
static ULONG WINAPI cpath_factory_Release( IActivationFactory *iface ) { return winrt_obj_release( &impl_from_static_factory( iface )->core ); }
static HRESULT WINAPI cpath_factory_GetIids( IActivationFactory *iface, ULONG *cnt, IID **iids )
{
    return winrt_obj_get_iids( &cpath_factory_type, cnt, iids );
}
static HRESULT WINAPI cpath_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Composition.CompositionPath", 38, name );
}
static HRESULT WINAPI cpath_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI cpath_factory_Create( IActivationFactory *iface, IUnknown *source, void **out )
{
    struct cpath_obj *obj;
    if (!out) return E_POINTER;
    if (!(obj = calloc( 1, sizeof(*obj) ))) return E_OUTOFMEMORY;
    obj->vtbl = cpath_vtbl;
    winrt_obj_init_flat( &obj->core, &cpath_type, &obj->vtbl );
    if (source)
    {
        obj->source = source;
        IUnknown_AddRef( source );
    }
    *out = obj;
    return S_OK;
}
static const void *cpath_factory_vtbl[] =
{
    cpath_factory_QI, cpath_factory_AddRef, cpath_factory_Release,
    cpath_factory_GetIids, cpath_factory_GetRuntimeClassName, cpath_factory_GetTrustLevel,
    cpath_factory_Create,
};
static struct comp_static_factory cpath_factory_obj = { cpath_factory_vtbl };

static const GUID IID_ICompositionCapabilitiesStatics =
    {0xf7b7a86e, 0x6416, 0x49e5, {0x8d,0xdf,0xaf,0xe9,0x49,0xe2,0x05,0x62}};
static const GUID IID_ICompositionCapabilities =
    {0x57070939, 0x67a0, 0x4169, {0x9f,0x7e,0x48,0x20,0x47,0x71,0x79,0xf0}};

static const struct winrt_flat_face_entry ccaps_faces[] =
{
    { &IID_ICompositionCapabilities, offsetof( struct comp_static_factory, vtbl ) },
};
static const struct winrt_type ccaps_type =
{
    "Windows.UI.Composition.CompositionCapabilities",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    ccaps_faces, ARRAY_SIZE( ccaps_faces ),
};

static HRESULT WINAPI ccaps_QI( void *iface, REFIID riid, void **out )
{
    struct comp_static_factory *obj = impl_from_static_factory( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &obj->core, iface, riid, out );
}
static ULONG WINAPI ccaps_AddRef( void *iface ) { return winrt_obj_addref( &impl_from_static_factory( iface )->core ); }
static ULONG WINAPI ccaps_Release( void *iface ) { return winrt_obj_release( &impl_from_static_factory( iface )->core ); }
static HRESULT WINAPI ccaps_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &ccaps_type, count, iids );
}
static HRESULT WINAPI ccaps_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Composition.CompositionCapabilities", 46, name );
}
static HRESULT WINAPI ccaps_GetTrustLevel( void *iface, TrustLevel *level )
{
    *level = BaseTrust; return S_OK;
}
static HRESULT WINAPI ccaps_AreEffectsSupported( void *iface, boolean *result )
{
    if (result) *result = FALSE;
    return S_OK;
}
static HRESULT WINAPI ccaps_AreEffectsFast( void *iface, boolean *result )
{
    if (result) *result = FALSE;
    return S_OK;
}
static HRESULT WINAPI ccaps_add_Changed( void *iface, void *handler, EventRegistrationToken *token )
{
    if (token) token->value = 1;
    return S_OK;
}
static HRESULT WINAPI ccaps_remove_Changed( void *iface, EventRegistrationToken token )
{
    return S_OK;
}
static const void *ccaps_vtbl[] =
{
    ccaps_QI, ccaps_AddRef, ccaps_Release,
    ccaps_GetIids, ccaps_GetRuntimeClassName, ccaps_GetTrustLevel,
    ccaps_AreEffectsSupported, ccaps_AreEffectsFast,
    ccaps_add_Changed, ccaps_remove_Changed,
};
static struct comp_static_factory ccaps_obj = { ccaps_vtbl };

static const struct winrt_flat_face_entry ccaps_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct comp_static_factory, vtbl ) },
    { &IID_ICompositionCapabilitiesStatics, offsetof( struct comp_static_factory, vtbl ) },
};
static const struct winrt_type ccaps_factory_type =
{
    "Windows.UI.Composition.CompositionCapabilities",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    ccaps_factory_faces, ARRAY_SIZE( ccaps_factory_faces ),
};

static HRESULT WINAPI ccaps_factory_QI( void *iface, REFIID riid, void **out )
{
    struct comp_static_factory *obj = impl_from_static_factory( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &obj->core, iface, riid, out );
}
static HRESULT WINAPI ccaps_factory_GetForCurrentView( void *iface, void **out )
{
    if (!out) return E_POINTER;
    *out = &ccaps_obj;
    return S_OK;
}
static HRESULT WINAPI ccaps_factory_GetIids( void *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &ccaps_factory_type, count, iids );
}
static const void *ccaps_factory_vtbl[] =
{
    ccaps_factory_QI, ccaps_AddRef, ccaps_Release,
    ccaps_factory_GetIids, ccaps_GetRuntimeClassName, ccaps_GetTrustLevel,
    ccaps_factory_GetForCurrentView,
};
static struct comp_static_factory ccaps_factory_obj = { ccaps_factory_vtbl };

static void main_static_init( void )
{
    winrt_obj_init_flat( &cesp_factory_obj.core, &cesp_factory_type, &cesp_factory_obj.vtbl );
    winrt_obj_init_flat( &cpath_factory_obj.core, &cpath_factory_type, &cpath_factory_obj.vtbl );
    winrt_obj_init_flat( &ccaps_factory_obj.core, &ccaps_factory_type, &ccaps_factory_obj.vtbl );
    winrt_obj_init_flat( &ccaps_obj.core, &ccaps_type, &ccaps_obj.vtbl );
}

BOOL WINAPI DllMain( HINSTANCE instance, DWORD reason, void *reserved )
{
    TRACE( "instance %p, reason %lu, reserved %p.\n", instance, reason, reserved );

    if (reason == DLL_PROCESS_ATTACH)
    {
        main_static_init();
        composition_objects_static_init();
        compositor_factory_static_init();
    }
    return TRUE;
}

HRESULT WINAPI DllCanUnloadNow( void )
{
    return S_FALSE;
}

HRESULT WINAPI DllGetClassObject( REFCLSID clsid, REFIID riid, void **out )
{
    FIXME( "clsid %s, riid %s, out %p stub!\n", debugstr_guid( clsid ), debugstr_guid( riid ), out );
    return CLASS_E_CLASSNOTAVAILABLE;
}

HRESULT WINAPI DllGetActivationFactory( HSTRING classid, IActivationFactory **factory )
{
    const WCHAR *name = WindowsGetStringRawBuffer( classid, NULL );

    TRACE( "class %s, factory %p.\n", debugstr_hstring( classid ), factory );

    *factory = NULL;

    if (name && !wcscmp( name, RuntimeClass_Windows_UI_Composition_Compositor ))
        IActivationFactory_QueryInterface( compositor_factory_get(), &IID_IActivationFactory,
                (void **)factory );
    else if (name && !wcscmp( name, L"Windows.UI.Composition.CompositionEffectSourceParameter" ))
        *factory = (IActivationFactory *)&cesp_factory_obj;
    else if (name && !wcscmp( name, L"Windows.UI.Composition.CompositionPath" ))
        *factory = (IActivationFactory *)&cpath_factory_obj;
    else if (name && !wcscmp( name, L"Windows.UI.Composition.CompositionCapabilities" ))
        *factory = (IActivationFactory *)&ccaps_factory_obj;

    if (*factory) return S_OK;

    /*
     * The remaining Windows.UI.Composition classes are not activatable (they are
     * created through the Compositor factory). Report E_NOINTERFACE, matching the
     * value generated C++/WinRT factories report for classes they do not implement:
     * the Windows App SDK chains its activation probes and only falls through to
     * its own factories on E_NOINTERFACE.
     */
    return E_NOINTERFACE;
}

HRESULT WINAPI DllRegisterServer( void )
{
    static const struct
    {
        const WCHAR *class_name;
        const WCHAR *dll_path;
    }
    classes[] =
    {
        { L"Windows.UI.Composition.Compositor", L"system32\\windows.ui.composition.dll" },
    };
    unsigned int i;

    for (i = 0; i < ARRAYSIZE( classes ); i++)
    {
        HKEY hkey;
        LONG ret;

        ret = RegCreateKeyExW( HKEY_LOCAL_MACHINE,
                L"Software\\Microsoft\\WindowsRuntime\\ActivatableClassId", 0, NULL,
                REG_OPTION_NON_VOLATILE, KEY_WRITE, NULL, &hkey, NULL );
        if (ret) return HRESULT_FROM_WIN32( ret );
        ret = RegCreateKeyExW( hkey, classes[i].class_name, 0, NULL, REG_OPTION_NON_VOLATILE,
                KEY_WRITE, NULL, &hkey, NULL );
        RegCloseKey( hkey );
        if (ret) return HRESULT_FROM_WIN32( ret );
        ret = RegSetValueExW( hkey, L"DllPath", 0, REG_EXPAND_SZ, (const BYTE *)classes[i].dll_path,
                (lstrlenW( classes[i].dll_path ) + 1) * sizeof(WCHAR) );
        RegCloseKey( hkey );
        if (ret) return HRESULT_FROM_WIN32( ret );
    }
    return S_OK;
}

HRESULT WINAPI DllUnregisterServer( void )
{
    static const WCHAR path[] = L"Software\\Microsoft\\WindowsRuntime\\ActivatableClassId\\Windows.UI.Composition.Compositor";

    return HRESULT_FROM_WIN32( RegDeleteKeyW( HKEY_LOCAL_MACHINE, path ) );
}
