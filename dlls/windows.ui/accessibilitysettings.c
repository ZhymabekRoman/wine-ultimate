/* WinRT Windows.UI.ViewManagement.AccessibilitySettings Implementation
 *
 * Copyright 2025 Zhiyi Zhang for CodeWeavers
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
#include "weakref.h"
#include "wine/debug.h"
#include "wine/winrt_tracker_face.h"
#include "wine/list.h"

WINE_DEFAULT_DEBUG_CHANNEL(ui);

struct accessibility_event_entry
{
    struct list entry;
    INT64 token;
    ITypedEventHandler_AccessibilitySettings_IInspectable *handler;
};

struct accessibilitysettings
{
    IAccessibilitySettings IAccessibilitySettings_iface;
    struct weak_reference_source weak_reference_source;
    SRWLOCK lock;
    struct list high_contrast_changed;
    struct winrt_obj core;
};

static void WINAPI accessibilitysettings_destroy( struct winrt_obj *obj )
{
    struct accessibilitysettings *impl = CONTAINING_RECORD( obj, struct accessibilitysettings, core );
    struct accessibility_event_entry *entry, *tmp;

    LIST_FOR_EACH_ENTRY_SAFE(entry, tmp, &impl->high_contrast_changed, struct accessibility_event_entry, entry)
    {
        list_remove(&entry->entry);
        ITypedEventHandler_AccessibilitySettings_IInspectable_Release(entry->handler);
        free(entry);
    }
    weak_reference_source_clear( &impl->weak_reference_source );
    free( impl );
}

static const struct winrt_flat_face_entry accessibilitysettings_faces[] =
{
    { &IID_IAccessibilitySettings, offsetof( struct accessibilitysettings, IAccessibilitySettings_iface ) },
    { &IID_IWeakReferenceSource, offsetof( struct accessibilitysettings, weak_reference_source ) },
};
static const struct winrt_type accessibilitysettings_type =
{
    "Windows.UI.ViewManagement.AccessibilitySettings",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, accessibilitysettings_destroy, NULL, 0,
    accessibilitysettings_faces, ARRAY_SIZE( accessibilitysettings_faces ),
};

static inline struct accessibilitysettings *impl_from_IAccessibilitySettings(IAccessibilitySettings *iface)
{
    return CONTAINING_RECORD(iface, struct accessibilitysettings, IAccessibilitySettings_iface);
}

static HRESULT WINAPI accessibilitysettings_QueryInterface(IAccessibilitySettings *iface,
                                                           REFIID iid, void **out)
{
    struct accessibilitysettings *impl = impl_from_IAccessibilitySettings(iface);

    TRACE("iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out);

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI accessibilitysettings_AddRef(IAccessibilitySettings *iface)
{
    struct accessibilitysettings *impl = impl_from_IAccessibilitySettings(iface);
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static ULONG WINAPI accessibilitysettings_Release(IAccessibilitySettings *iface)
{
    struct accessibilitysettings *impl = impl_from_IAccessibilitySettings(iface);
    ULONG ref = winrt_obj_release( &impl->core );

    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static HRESULT WINAPI accessibilitysettings_GetIids(IAccessibilitySettings *iface, ULONG *iid_count,
                                                    IID **iids)
{
    return winrt_obj_get_iids( &accessibilitysettings_type, iid_count, iids );
}

static HRESULT WINAPI accessibilitysettings_GetRuntimeClassName(IAccessibilitySettings *iface,
                                                                HSTRING *class_name)
{
    FIXME("iface %p, class_name %p stub!\n", iface, class_name);
    return E_NOTIMPL;
}

static HRESULT WINAPI accessibilitysettings_GetTrustLevel(IAccessibilitySettings *iface,
                                                          TrustLevel *trust_level)
{
    FIXME("iface %p, trust_level %p stub!\n", iface, trust_level);
    return E_NOTIMPL;
}

static HRESULT WINAPI accessibilitysettings_get_HighContrast(IAccessibilitySettings *iface,
                                                             boolean *value)
{
    HIGHCONTRASTW high_contrast = {.cbSize = sizeof(high_contrast)};

    TRACE("iface %p, value %p.\n", iface, value);

    if (!SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(high_contrast), &high_contrast, 0))
        return E_FAIL;

    *value = !!(high_contrast.dwFlags & HCF_HIGHCONTRASTON);
    return S_OK;
}

static HRESULT WINAPI accessibilitysettings_get_HighContrastScheme(IAccessibilitySettings *iface,
                                                                   HSTRING *value)
{
    FIXME("iface %p, value %p stub!\n", iface, value);
    return E_NOTIMPL;
}

static HRESULT WINAPI accessibilitysettings_add_HighContrastChanged(IAccessibilitySettings *iface,
                                                                    ITypedEventHandler_AccessibilitySettings_IInspectable *handler,
                                                                    EventRegistrationToken *cookie)
{
    struct accessibilitysettings *impl = impl_from_IAccessibilitySettings(iface);
    static LONG64 next_token;
    struct accessibility_event_entry *entry;
    INT64 token;

    TRACE("iface %p, handler %p, cookie %p.\n", iface, handler, cookie);

    if (!cookie) return E_POINTER;
    cookie->value = 0;
    if (!handler) return E_INVALIDARG;

    if (!(entry = malloc(sizeof(*entry))))
        return E_OUTOFMEMORY;

    token = InterlockedIncrement64(&next_token);
    ITypedEventHandler_AccessibilitySettings_IInspectable_AddRef(handler);
    entry->token = token;
    entry->handler = handler;

    AcquireSRWLockExclusive(&impl->lock);
    list_add_tail(&impl->high_contrast_changed, &entry->entry);
    ReleaseSRWLockExclusive(&impl->lock);

    cookie->value = token;
    return S_OK;
}

static HRESULT WINAPI accessibilitysettings_remove_HighContrastChanged(IAccessibilitySettings *iface,
                                                                       EventRegistrationToken cookie)
{
    struct accessibilitysettings *impl = impl_from_IAccessibilitySettings(iface);
    ITypedEventHandler_AccessibilitySettings_IInspectable *removed = NULL;
    struct accessibility_event_entry *entry, *tmp;

    TRACE("iface %p, cookie %#I64x.\n", iface, cookie.value);

    if (!cookie.value) return S_OK;

    AcquireSRWLockExclusive(&impl->lock);
    LIST_FOR_EACH_ENTRY_SAFE(entry, tmp, &impl->high_contrast_changed, struct accessibility_event_entry, entry)
    {
        if (entry->token == cookie.value)
        {
            list_remove(&entry->entry);
            removed = entry->handler;
            free(entry);
            break;
        }
    }
    ReleaseSRWLockExclusive(&impl->lock);

    if (removed)
        ITypedEventHandler_AccessibilitySettings_IInspectable_Release(removed);
    return S_OK;
}

static const struct IAccessibilitySettingsVtbl accessibilitysettings_vtbl =
{
    accessibilitysettings_QueryInterface,
    accessibilitysettings_AddRef,
    accessibilitysettings_Release,
    /* IInspectable methods */
    accessibilitysettings_GetIids,
    accessibilitysettings_GetRuntimeClassName,
    accessibilitysettings_GetTrustLevel,
    /* IAccessibilitySettings methods */
    accessibilitysettings_get_HighContrast,
    accessibilitysettings_get_HighContrastScheme,
    accessibilitysettings_add_HighContrastChanged,
    accessibilitysettings_remove_HighContrastChanged,
};

struct factory
{
    IActivationFactory IActivationFactory_iface;
    IAccessibilitySettings IAccessibilitySettings_iface;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct factory, IActivationFactory_iface ) },
};
static const struct winrt_type factory_type =
{
    "Windows.UI.ViewManagement.AccessibilitySettings",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    factory_faces, ARRAY_SIZE( factory_faces ),
};

static inline struct factory *impl_from_IActivationFactory(IActivationFactory *iface)
{
    return CONTAINING_RECORD(iface, struct factory, IActivationFactory_iface);
}

static HRESULT WINAPI factory_QueryInterface(IActivationFactory *iface, REFIID iid, void **out)
{
    struct factory *impl = impl_from_IActivationFactory(iface);

    TRACE("iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out);

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI factory_AddRef(IActivationFactory *iface)
{
    struct factory *impl = impl_from_IActivationFactory(iface);
    ULONG ref = winrt_obj_addref(&impl->core);
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static ULONG WINAPI factory_Release(IActivationFactory *iface)
{
    struct factory *impl = impl_from_IActivationFactory(iface);
    ULONG ref = winrt_obj_release(&impl->core);
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static HRESULT WINAPI factory_GetIids(IActivationFactory *iface, ULONG *iid_count, IID **iids)
{
    IID factory_iids[] =
    {
        IID_IActivationFactory,
        IID_IAccessibilitySettings,
    };
    IID *array;

    if (!iid_count || !iids) return E_POINTER;
    if (!(array = CoTaskMemAlloc( sizeof(factory_iids) ))) return E_OUTOFMEMORY;
    memcpy( array, factory_iids, sizeof(factory_iids) );
    *iid_count = ARRAY_SIZE(factory_iids);
    *iids = array;
    return S_OK;
}

static HRESULT WINAPI factory_GetRuntimeClassName(IActivationFactory *iface, HSTRING *class_name)
{
    return WindowsCreateString( RuntimeClass_Windows_UI_ViewManagement_AccessibilitySettings, lstrlenW( RuntimeClass_Windows_UI_ViewManagement_AccessibilitySettings ), class_name );
}

static HRESULT WINAPI factory_GetTrustLevel(IActivationFactory *iface, TrustLevel *trust_level)
{
    *trust_level = FullTrust;
    return S_OK;
}

static HRESULT WINAPI factory_ActivateInstance(IActivationFactory *iface, IInspectable **instance)
{
    struct accessibilitysettings *impl;
    HRESULT hr;

    TRACE("iface %p, instance %p.\n", iface, instance);

    if (!(impl = calloc(1, sizeof(*impl))))
    {
        *instance = NULL;
        return E_OUTOFMEMORY;
    }

    impl->IAccessibilitySettings_iface.lpVtbl = &accessibilitysettings_vtbl;
    InitializeSRWLock(&impl->lock);
    list_init(&impl->high_contrast_changed);
    winrt_obj_init_flat( &impl->core, &accessibilitysettings_type, &impl->IAccessibilitySettings_iface );
    if (FAILED(hr = weak_reference_source_init(&impl->weak_reference_source,
                                               (IUnknown *)&impl->IAccessibilitySettings_iface,
                                               &impl->core)))
    {
        *instance = NULL;
        free(impl);
        return hr;
    }

    *instance = (IInspectable *)&impl->IAccessibilitySettings_iface;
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


/* Windows aggregates the class default interface (IAccessibilitySettings) on the factory object;
 * the factory is not an instance: method calls fail. */
DEFINE_IINSPECTABLE_( factory_def, IAccessibilitySettings, struct factory, impl_from_IAccessibilitySettings_factory_def,
                      IAccessibilitySettings_iface, &impl->IActivationFactory_iface )

static HRESULT WINAPI factory_def_get_HighContrast( IAccessibilitySettings *iface, boolean *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_HighContrastScheme( IAccessibilitySettings *iface, HSTRING *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_add_HighContrastChanged( IAccessibilitySettings *iface, __FITypedEventHandler_2_Windows__CUI__CViewManagement__CAccessibilitySettings_IInspectable *handler, EventRegistrationToken *cookie ) { return E_FAIL; }
static HRESULT WINAPI factory_def_remove_HighContrastChanged( IAccessibilitySettings *iface, EventRegistrationToken cookie ) { return E_FAIL; }

static const struct IAccessibilitySettingsVtbl factory_def_vtbl =
{
    factory_def_QueryInterface,
    factory_def_AddRef,
    factory_def_Release,
    factory_def_GetIids,
    factory_def_GetRuntimeClassName,
    factory_def_GetTrustLevel,
    factory_def_get_HighContrast,
    factory_def_get_HighContrastScheme,
    factory_def_add_HighContrastChanged,
    factory_def_remove_HighContrastChanged,
};

static struct factory factory =
{
    {&factory_vtbl},
    {&factory_def_vtbl},
};

void accessibilitysettings_object_init( void )
{
    winrt_obj_init_flat_refs( &factory.core, &factory_type, &factory.IActivationFactory_iface, 1 );
}

IActivationFactory *accessibilitysettings_factory = &factory.IActivationFactory_iface;
