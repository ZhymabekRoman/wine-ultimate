/*
 * Windows.Devices.Input.PenDevice activation factory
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

WINE_DEFAULT_DEBUG_CHANNEL(devicesinput);

/*
 * Windows.Devices.Input.PenDevice: the app input stack resolves the class on its pointer/pen
 * path (gate50: one 'Failed to find library' line from client 0468; the probe retry-loops on the
 * REGDB_E_CLASSNOTREG answer combase gives for an unregistered class).
 *
 * Metadata (windows-rs projection, crates/libs/windows/src/Windows/Devices/Input/mod.rs):
 *   :118 IPenDeviceStatics {9dfbbe01-0966-5180-bcb4-b85060e39479}, one slot after the
 *        IInspectable prologue: GetFromPointerId(uint32 pointerid, PenDevice**) (:127) - the
 *        lookup is synchronous; there is no async statics surface on this class, and the
 *        GetPointerDeviceForPen / GetPointerDeviceForHidEndpointId spellings some callers use
 *        are not in the metadata, so no IAsyncOperation is fabricated here.
 *   :93  IPenDevice {31856eba-a738-5a8c-b8f6-f97ef68d18ef}, one property: PenId -> GUID (:102).
 *   :104 IPenDevice2 {0207d327-7fb8-5566-8c34-f8342037b7f9}, SimpleHapticsController (:114).
 *   :547 runtime class name "Windows.Devices.Input.PenDevice".
 *
 * Documented contract of the implemented member (learn.microsoft.com "Pen Device. Get From
 * Pointer Id(UInt32) Method", Windows.Devices.Input): "Obtains a PenDevice object associated
 * with the specified pointer, if available."  /  "Returns null if the pointer input does not
 * correspond to the pen input, or if the pen does not support a unique ID."
 *
 * A Wine prefix has no pen HID stack to enumerate, so every pointer id is a pointer input that
 * "does not correspond to the pen input": the documented answer is a null PenDevice, returned
 * with S_OK.  Returning S_OK + null is also the no-throw answer the app stack expects from this
 * probe; an E_FAIL here would originate a WinRT language exception on the caller's thread, which
 * is exactly the failfast class of failure this work avoids.
 *
 * Not implemented, with reason:
 *   - IPenDevice (PenId) as an object: an instance only exists as the result of a successful
 *     GetFromPointerId, which always yields null here, so there is nothing to hand out.  The
 *     statics factory answers E_NOINTERFACE for the instance interface, the honest answer.
 *   - IPenDevice2 (SimpleHapticsController): its retval type is the Windows.Devices.Haptics
 *     surface, which this tree has no idl for, and the class is not probed.
 *   - Windows.Devices.Input.PenIlbrInformation: the fetched windows-rs projection of this
 *     namespace has no PenIlbr entry at all, so its interface IID cannot be verified here; the
 *     class is left unimplemented rather than guessed (IID rule: never from memory).
 */

struct pen_device_statics
{
    struct winrt_obj core;
    IActivationFactory IActivationFactory_iface;
    IPenDeviceStatics IPenDeviceStatics_iface;
};

static const struct winrt_type pen_device_type;   /* defined at the file tail */

static inline struct pen_device_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct pen_device_statics, IActivationFactory_iface );
}

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct pen_device_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct pen_device_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_addref( &impl->core );

    TRACE( "iface %p, ref %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct pen_device_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_release( &impl->core );

    TRACE( "iface %p, ref %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &pen_device_type, iid_count, iids );
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    if (!class_name) return E_POINTER;
    return WindowsCreateString( RuntimeClass_Windows_Devices_Input_PenDevice,
                                lstrlenW( RuntimeClass_Windows_Devices_Input_PenDevice ), class_name );
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    /* LAW 6: every kernel-served object reports BaseTrust. */
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    TRACE( "iface %p, instance %p.\n", iface, instance );

    if (!instance) return E_POINTER;
    *instance = NULL;

    /* PenDevice has no activatable constructor in the metadata; instances come from
     * IPenDeviceStatics::GetFromPointerId only. */
    return CLASS_E_CLASSNOTAVAILABLE;
}

static const struct IActivationFactoryVtbl factory_vtbl =
{
    factory_QueryInterface,
    factory_AddRef,
    factory_Release,
    factory_GetIids,
    factory_GetRuntimeClassName,
    factory_GetTrustLevel,
    factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( statics, IPenDeviceStatics, struct pen_device_statics, IActivationFactory_iface )

static HRESULT WINAPI statics_GetFromPointerId( IPenDeviceStatics *iface, UINT32 pointer_id, IPenDevice **result )
{
    TRACE( "iface %p, pointer_id %u, result %p.\n", iface, pointer_id, result );

    if (!result) return E_POINTER;

    /* No pen HID stack in the prefix: the documented answer for a pointer that does not
     * correspond to pen input is a null PenDevice with a success code. */
    *result = NULL;
    return S_OK;
}

static const struct IPenDeviceStaticsVtbl statics_vtbl =
{
    statics_QueryInterface,
    statics_AddRef,
    statics_Release,
    statics_GetIids,
    statics_GetRuntimeClassName,
    statics_GetTrustLevel,
    statics_GetFromPointerId,
};

static struct pen_device_statics pen_device_statics =
{
    { NULL },
    { &factory_vtbl },
    { &statics_vtbl },
};

/* Table-driven IID dispatch (wine/winrt_object.h). */
static const struct winrt_face_entry pen_device_faces[] =
{
    { &IID_IActivationFactory, &pen_device_statics.IActivationFactory_iface },
    { &IID_IPenDeviceStatics, &pen_device_statics.IPenDeviceStatics_iface },
};

static const struct winrt_type pen_device_type =
{
    "Windows.Devices.Input.PenDevice",
    pen_device_faces,
    ARRAY_SIZE( pen_device_faces ),
    WINRT_FLAG_AGILE,
    NULL,   /* activate */
    NULL,   /* destroy: static object, never freed */
};

void pen_device_object_init(void)
{
    winrt_obj_init( &pen_device_statics.core, &pen_device_type );
}

static const GUID IID_IKeyboardCapabilities =
    {0x3a3f9b56, 0x6798, 0x4bbc, {0x83, 0x3e, 0x0f, 0x34, 0xb1, 0x7c, 0x65, 0xff}};

struct caps_object
{
    const void **vtbl;
    struct winrt_obj core;
};
struct caps_factory_object
{
    const void **vtbl;
    struct winrt_obj core;
};
static const struct winrt_type kbd_caps_type;
static const struct winrt_type touch_caps_type;
static const struct winrt_type mouse_caps_type;
static const struct winrt_type kbd_caps_factory_type;
static const struct winrt_type touch_caps_factory_type;
static const struct winrt_type mouse_caps_factory_type;

static HRESULT WINAPI kbd_caps_QI( void *iface, REFIID riid, void **out )
{
    struct caps_object *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, riid, out );
}
static ULONG WINAPI kbd_caps_AddRef( void *iface )
{
    return winrt_obj_addref( &((struct caps_object *)iface)->core );
}
static ULONG WINAPI kbd_caps_Release( void *iface )
{
    return winrt_obj_release( &((struct caps_object *)iface)->core );
}

/* LAW 1: GetIids hands a caller-freed (CoTaskMemAlloc) array of exactly the
 * IIDs the object serves. */
static HRESULT WINAPI kbd_caps_GetIids( void *iface, ULONG *count, IID **iids )
{
    struct caps_object *impl = iface;
    return winrt_obj_get_iids( impl->core.type, count, iids );
}
static HRESULT WINAPI kbd_caps_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Devices.Input.KeyboardCapabilities", 42, name );
}
static HRESULT WINAPI kbd_caps_GetTrustLevel( void *iface, TrustLevel *level )
{
    *level = BaseTrust; return S_OK;
}
static HRESULT WINAPI kbd_caps_get_KeyboardPresent( void *iface, INT32 *value )
{
    if (!value) return E_POINTER;
    *value = 1;
    return S_OK;
}
static const void *kbd_caps_vtbl[] =
{
    kbd_caps_QI, kbd_caps_AddRef, kbd_caps_Release,
    kbd_caps_GetIids, kbd_caps_GetRuntimeClassName, kbd_caps_GetTrustLevel,
    kbd_caps_get_KeyboardPresent,
};
static struct caps_object kbd_caps_obj = { kbd_caps_vtbl };

static HRESULT WINAPI kbd_caps_factory_QI( void *iface, REFIID riid, void **out )
{
    struct caps_factory_object *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, riid, out );
}
static HRESULT WINAPI kbd_caps_factory_GetIids( void *iface, ULONG *count, IID **iids )
{
    struct caps_factory_object *impl = iface;
    return winrt_obj_get_iids( impl->core.type, count, iids );
}
static HRESULT WINAPI kbd_caps_factory_ActivateInstance( void *iface, IInspectable **out )
{
    if (!out) return E_POINTER;
    *out = (IInspectable *)&kbd_caps_obj;
    return S_OK;
}
static const void *kbd_caps_factory_vtbl[] =
{
    kbd_caps_factory_QI, kbd_caps_AddRef, kbd_caps_Release,
    kbd_caps_factory_GetIids, kbd_caps_GetRuntimeClassName, kbd_caps_GetTrustLevel,
    kbd_caps_factory_ActivateInstance,
};
static struct caps_factory_object kbd_caps_factory_obj = { kbd_caps_factory_vtbl };

static const GUID IID_ITouchCapabilities =
    {0x20dd55f9, 0x13f1, 0x46c8, {0x92, 0x85, 0x2c, 0x05, 0xfa, 0x3e, 0xda, 0x6f}};

static HRESULT WINAPI touch_caps_QI( void *iface, REFIID riid, void **out )
{
    struct caps_object *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, riid, out );
}
static HRESULT WINAPI touch_caps_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Devices.Input.TouchCapabilities", 39, name );
}
static HRESULT WINAPI touch_caps_GetIids( void *iface, ULONG *count, IID **iids )
{
    struct caps_object *impl = iface;
    return winrt_obj_get_iids( impl->core.type, count, iids );
}
static HRESULT WINAPI touch_caps_get_TouchPresent( void *iface, INT32 *value )
{
    if (!value) return E_POINTER;
    *value = 0;
    return S_OK;
}
static HRESULT WINAPI touch_caps_get_Contacts( void *iface, UINT32 *value )
{
    if (!value) return E_POINTER;
    *value = 0;
    return S_OK;
}
static const void *touch_caps_vtbl[] =
{
    touch_caps_QI, kbd_caps_AddRef, kbd_caps_Release,
    touch_caps_GetIids, touch_caps_GetRuntimeClassName, kbd_caps_GetTrustLevel,
    touch_caps_get_TouchPresent, touch_caps_get_Contacts,
};
static struct caps_object touch_caps_obj = { touch_caps_vtbl };

static HRESULT WINAPI touch_caps_factory_ActivateInstance( void *iface, IInspectable **out )
{
    if (!out) return E_POINTER;
    *out = (IInspectable *)&touch_caps_obj;
    return S_OK;
}
static const void *touch_caps_factory_vtbl[] =
{
    kbd_caps_factory_QI, kbd_caps_AddRef, kbd_caps_Release,
    kbd_caps_factory_GetIids, touch_caps_GetRuntimeClassName, kbd_caps_GetTrustLevel,
    touch_caps_factory_ActivateInstance,
};
static struct caps_factory_object touch_caps_factory_obj = { touch_caps_factory_vtbl };

static const GUID IID_IMouseCapabilities =
    {0xbca5e023, 0x7dd9, 0x4b6b, {0x9a, 0x92, 0x55, 0xd4, 0x3c, 0xb3, 0x8f, 0x73}};

static HRESULT WINAPI mouse_caps_QI( void *iface, REFIID riid, void **out )
{
    struct caps_object *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, riid, out );
}
static HRESULT WINAPI mouse_caps_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Devices.Input.MouseCapabilities", 39, name );
}
static HRESULT WINAPI mouse_caps_GetIids( void *iface, ULONG *count, IID **iids )
{
    struct caps_object *impl = iface;
    return winrt_obj_get_iids( impl->core.type, count, iids );
}
static HRESULT WINAPI mouse_caps_get_one( void *iface, INT32 *value )
{
    if (!value) return E_POINTER;
    *value = 1;
    return S_OK;
}
static HRESULT WINAPI mouse_caps_get_zero( void *iface, INT32 *value )
{
    if (!value) return E_POINTER;
    *value = 0;
    return S_OK;
}
static HRESULT WINAPI mouse_caps_get_NumberOfButtons( void *iface, UINT32 *value )
{
    if (!value) return E_POINTER;
    *value = 3;
    return S_OK;
}
static const void *mouse_caps_vtbl[] =
{
    mouse_caps_QI, kbd_caps_AddRef, kbd_caps_Release,
    mouse_caps_GetIids, mouse_caps_GetRuntimeClassName, kbd_caps_GetTrustLevel,
    mouse_caps_get_one,  /* MousePresent */
    mouse_caps_get_one,  /* VerticalWheelPresent */
    mouse_caps_get_zero, /* HorizontalWheelPresent */
    mouse_caps_get_zero, /* SwapButtons */
    mouse_caps_get_NumberOfButtons,
};
static struct caps_object mouse_caps_obj = { mouse_caps_vtbl };

static HRESULT WINAPI mouse_caps_factory_ActivateInstance( void *iface, IInspectable **out )
{
    if (!out) return E_POINTER;
    *out = (IInspectable *)&mouse_caps_obj;
    return S_OK;
}
static const void *mouse_caps_factory_vtbl[] =
{
    kbd_caps_factory_QI, kbd_caps_AddRef, kbd_caps_Release,
    kbd_caps_factory_GetIids, mouse_caps_GetRuntimeClassName, kbd_caps_GetTrustLevel,
    mouse_caps_factory_ActivateInstance,
};
static struct caps_factory_object mouse_caps_factory_obj = { mouse_caps_factory_vtbl };

static const struct winrt_flat_face_entry kbd_caps_faces[] =
{
    { &IID_IKeyboardCapabilities, offsetof( struct caps_object, vtbl ) },
};
static const struct winrt_type kbd_caps_type =
{
    "Windows.Devices.Input.KeyboardCapabilities",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    kbd_caps_faces, ARRAY_SIZE( kbd_caps_faces ),
};

static const struct winrt_flat_face_entry touch_caps_faces[] =
{
    { &IID_ITouchCapabilities, offsetof( struct caps_object, vtbl ) },
};
static const struct winrt_type touch_caps_type =
{
    "Windows.Devices.Input.TouchCapabilities",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    touch_caps_faces, ARRAY_SIZE( touch_caps_faces ),
};

static const struct winrt_flat_face_entry mouse_caps_faces[] =
{
    { &IID_IMouseCapabilities, offsetof( struct caps_object, vtbl ) },
};
static const struct winrt_type mouse_caps_type =
{
    "Windows.Devices.Input.MouseCapabilities",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    mouse_caps_faces, ARRAY_SIZE( mouse_caps_faces ),
};

static const struct winrt_flat_face_entry caps_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct caps_factory_object, vtbl ) },
};
static const struct winrt_type kbd_caps_factory_type =
{
    "Windows.Devices.Input.KeyboardCapabilities",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    caps_factory_faces, ARRAY_SIZE( caps_factory_faces ),
};
static const struct winrt_type touch_caps_factory_type =
{
    "Windows.Devices.Input.TouchCapabilities",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    caps_factory_faces, ARRAY_SIZE( caps_factory_faces ),
};
static const struct winrt_type mouse_caps_factory_type =
{
    "Windows.Devices.Input.MouseCapabilities",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    caps_factory_faces, ARRAY_SIZE( caps_factory_faces ),
};

BOOL WINAPI DllMain( HINSTANCE instance, DWORD reason, void *reserved )
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        pen_device_object_init();
        winrt_obj_init_flat( &kbd_caps_obj.core, &kbd_caps_type, &kbd_caps_obj.vtbl );
        winrt_obj_init_flat( &touch_caps_obj.core, &touch_caps_type, &touch_caps_obj.vtbl );
        winrt_obj_init_flat( &mouse_caps_obj.core, &mouse_caps_type, &mouse_caps_obj.vtbl );
        winrt_obj_init_flat( &kbd_caps_factory_obj.core, &kbd_caps_factory_type,
                            &kbd_caps_factory_obj.vtbl );
        winrt_obj_init_flat( &touch_caps_factory_obj.core, &touch_caps_factory_type,
                            &touch_caps_factory_obj.vtbl );
        winrt_obj_init_flat( &mouse_caps_factory_obj.core, &mouse_caps_factory_type,
                            &mouse_caps_factory_obj.vtbl );
    }
    return TRUE;
}

HRESULT WINAPI DllGetActivationFactory( HSTRING classid, IActivationFactory **factory )
{
    const WCHAR *name = WindowsGetStringRawBuffer( classid, NULL );

    TRACE( "classid %s, factory %p.\n", debugstr_hstring( classid ), factory );

    if (!factory) return E_POINTER;
    *factory = NULL;

    if (!wcscmp( name, RuntimeClass_Windows_Devices_Input_PenDevice ))
        IActivationFactory_QueryInterface( &pen_device_statics.IActivationFactory_iface,
                                           &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( name, L"Windows.Devices.Input.KeyboardCapabilities" ))
        *factory = (IActivationFactory *)&kbd_caps_factory_obj;
    else if (!wcscmp( name, L"Windows.Devices.Input.TouchCapabilities" ))
        *factory = (IActivationFactory *)&touch_caps_factory_obj;
    else if (!wcscmp( name, L"Windows.Devices.Input.MouseCapabilities" ))
        *factory = (IActivationFactory *)&mouse_caps_factory_obj;

    if (*factory) return S_OK;
    return E_NOINTERFACE;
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
