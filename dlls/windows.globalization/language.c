/* WinRT Windows.Globalization.Language, GlobalizationPreferences, and Fonts implementation
 *
 * Copyright 2021 Rémi Bernon for CodeWeavers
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

WINE_DEFAULT_DEBUG_CHANNEL(locale);

struct windows_globalization
{
    struct winrt_obj core;
    IActivationFactory IActivationFactory_iface;
    IGlobalizationPreferencesStatics IGlobalizationPreferencesStatics_iface;
};

struct language_factory
{
    struct winrt_obj core;
    IActivationFactory IActivationFactory_iface;
    ILanguageFactory ILanguageFactory_iface;
    ILanguageStatics ILanguageStatics_iface;
};

struct language
{
    struct winrt_obj core;
    ILanguage ILanguage_iface;
    ILanguage2 ILanguage2_iface;
    void *lang_faces[2];   /* instance face array for the winrt kernel */
    WCHAR name[LOCALE_NAME_MAX_LENGTH];
};

static inline struct windows_globalization *impl_from_IActivationFactory(IActivationFactory *iface)
{
    return CONTAINING_RECORD(iface, struct windows_globalization, IActivationFactory_iface);
}

static const struct winrt_type language_type;   /* defined at the file tail */

static inline struct language_factory *impl_language_factory_from_IActivationFactory(IActivationFactory *iface)
{
    return CONTAINING_RECORD(iface, struct language_factory, IActivationFactory_iface);
}

static inline struct windows_globalization *impl_from_IGlobalizationPreferencesStatics(IGlobalizationPreferencesStatics *iface)
{
    return CONTAINING_RECORD(iface, struct windows_globalization, IGlobalizationPreferencesStatics_iface);
}

static inline struct language_factory *impl_from_ILanguageFactory(ILanguageFactory *iface)
{
    return CONTAINING_RECORD(iface, struct language_factory, ILanguageFactory_iface);
}

static inline struct language_factory *impl_from_ILanguageStatics(ILanguageStatics *iface)
{
    return CONTAINING_RECORD(iface, struct language_factory, ILanguageStatics_iface);
}

static inline struct language *impl_from_ILanguage(ILanguage *iface)
{
    return CONTAINING_RECORD(iface, struct language, ILanguage_iface);
}

static HRESULT STDMETHODCALLTYPE language_QueryInterface(
        ILanguage *iface, REFIID iid, void **out)
{
    struct language *language = impl_from_ILanguage(iface);

    TRACE("iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out);
    return winrt_obj_qi( &language->core, iface, iid, out );
}

static ULONG STDMETHODCALLTYPE language_AddRef(
        ILanguage *iface)
{
    struct language *language = impl_from_ILanguage(iface);
    ULONG ref = winrt_obj_addref( &language->core );
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static ULONG STDMETHODCALLTYPE language_Release(
        ILanguage *iface)
{
    struct language *language = impl_from_ILanguage(iface);
    ULONG ref = winrt_obj_release( &language->core );
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static HRESULT STDMETHODCALLTYPE language_GetIids(
        ILanguage *iface, ULONG *iid_count, IID **iids)
{
    FIXME("iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE language_GetRuntimeClassName(
        ILanguage *iface, HSTRING *class_name)
{
    FIXME("iface %p, class_name %p stub!\n", iface, class_name);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE language_GetTrustLevel(
        ILanguage *iface, TrustLevel *trust_level)
{
    FIXME("iface %p, trust_level %p stub!\n", iface, trust_level);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE language_get_LanguageTag(
        ILanguage *iface, HSTRING *value)
{
    struct language *language = impl_from_ILanguage(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return WindowsCreateString(language->name, wcslen(language->name), value);
}

static HRESULT STDMETHODCALLTYPE language_get_DisplayName(
        ILanguage *iface, HSTRING *value)
{
    struct language *language = impl_from_ILanguage(iface);
    WCHAR buffer[LOCALE_NAME_MAX_LENGTH];

    TRACE("iface %p, value %p\n", iface, value);
    if (!value) return E_POINTER;

    if (!GetLocaleInfoEx(language->name, LOCALE_SLOCALIZEDDISPLAYNAME, buffer, ARRAY_SIZE(buffer)))
        wcscpy(buffer, language->name);

    return WindowsCreateString(buffer, wcslen(buffer), value);
}

static HRESULT STDMETHODCALLTYPE language_get_NativeName(
        ILanguage *iface, HSTRING *value)
{
    struct language *language = impl_from_ILanguage(iface);
    WCHAR buffer[LOCALE_NAME_MAX_LENGTH];

    TRACE("iface %p, value %p\n", iface, value);
    if (!value) return E_POINTER;

    if (!GetLocaleInfoEx(language->name, LOCALE_SNATIVEDISPLAYNAME, buffer, ARRAY_SIZE(buffer)))
        wcscpy(buffer, language->name);

    return WindowsCreateString(buffer, wcslen(buffer), value);
}

static HRESULT STDMETHODCALLTYPE language_get_Script(
        ILanguage *iface, HSTRING *value)
{
    struct language *language = impl_from_ILanguage(iface);
    WCHAR buffer[LOCALE_NAME_MAX_LENGTH];

    TRACE("iface %p, value %p\n", iface, value);
    if (!value) return E_POINTER;

    if (!GetLocaleInfoEx(language->name, LOCALE_SSCRIPTS, buffer, ARRAY_SIZE(buffer)))
        wcscpy(buffer, L"Latn");

    return WindowsCreateString(buffer, wcslen(buffer), value);
}

static const struct ILanguageVtbl language_vtbl =
{
    language_QueryInterface,
    language_AddRef,
    language_Release,
    /* IInspectable methods */
    language_GetIids,
    language_GetRuntimeClassName,
    language_GetTrustLevel,
    /* ILanguage methods */
    language_get_LanguageTag,
    language_get_DisplayName,
    language_get_NativeName,
    language_get_Script,
};

DEFINE_IINSPECTABLE(language2, ILanguage2, struct language, ILanguage_iface)

static HRESULT STDMETHODCALLTYPE language2_get_LayoutDirection(ILanguage2 *iface, enum LanguageLayoutDirection *value)
{
    struct language *language = impl_from_ILanguage2(iface);
    DWORD reading_layout;

    TRACE("iface %p, value %p.\n", iface, value);

    if (!GetLocaleInfoEx(language->name, LOCALE_IREADINGLAYOUT | LOCALE_RETURN_NUMBER,
            (void *)&reading_layout, sizeof(reading_layout)))
         return E_FAIL;

    *value = (enum LanguageLayoutDirection)reading_layout;
    return S_OK;
}

static const struct ILanguage2Vtbl language2_vtbl =
{
    language2_QueryInterface,
    language2_AddRef,
    language2_Release,
    /* IInspectable methods */
    language2_GetIids,
    language2_GetRuntimeClassName,
    language2_GetTrustLevel,
    /* ILanguage2 methods */
    language2_get_LayoutDirection,
};

static HRESULT STDMETHODCALLTYPE windows_globalization_QueryInterface(
        IActivationFactory *iface, REFIID iid, void **out)
{
    struct windows_globalization *impl = impl_from_IActivationFactory(iface);
    TRACE("iface %p, iid %s, out %p stub!\n", iface, debugstr_guid(iid), out);
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG STDMETHODCALLTYPE windows_globalization_AddRef(
        IActivationFactory *iface)
{
    struct windows_globalization *impl = impl_from_IActivationFactory(iface);
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static ULONG STDMETHODCALLTYPE windows_globalization_Release(
        IActivationFactory *iface)
{
    struct windows_globalization *impl = impl_from_IActivationFactory(iface);
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static HRESULT STDMETHODCALLTYPE windows_globalization_GetIids(
        IActivationFactory *iface, ULONG *iid_count, IID **iids)
{
    FIXME("iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE windows_globalization_GetRuntimeClassName(
        IActivationFactory *iface, HSTRING *class_name)
{
    FIXME("iface %p, class_name %p stub!\n", iface, class_name);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE windows_globalization_GetTrustLevel(
        IActivationFactory *iface, TrustLevel *trust_level)
{
    FIXME("iface %p, trust_level %p stub!\n", iface, trust_level);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE windows_globalization_ActivateInstance(
        IActivationFactory *iface, IInspectable **instance)
{
    FIXME("iface %p, instance %p stub!\n", iface, instance);
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl activation_factory_vtbl =
{
    windows_globalization_QueryInterface,
    windows_globalization_AddRef,
    windows_globalization_Release,
    /* IInspectable methods */
    windows_globalization_GetIids,
    windows_globalization_GetRuntimeClassName,
    windows_globalization_GetTrustLevel,
    /* IActivationFactory methods */
    windows_globalization_ActivateInstance,
};

static HRESULT STDMETHODCALLTYPE globalization_preferences_QueryInterface(
        IGlobalizationPreferencesStatics *iface, REFIID iid, void **object)
{
    struct windows_globalization *impl = impl_from_IGlobalizationPreferencesStatics(iface);
    return windows_globalization_QueryInterface(&impl->IActivationFactory_iface, iid, object);
}

static ULONG STDMETHODCALLTYPE globalization_preferences_AddRef(
        IGlobalizationPreferencesStatics *iface)
{
    struct windows_globalization *impl = impl_from_IGlobalizationPreferencesStatics(iface);
    return windows_globalization_AddRef(&impl->IActivationFactory_iface);
}

static ULONG STDMETHODCALLTYPE globalization_preferences_Release(
        IGlobalizationPreferencesStatics *iface)
{
    struct windows_globalization *impl = impl_from_IGlobalizationPreferencesStatics(iface);
    return windows_globalization_Release(&impl->IActivationFactory_iface);
}

static HRESULT STDMETHODCALLTYPE globalization_preferences_GetIids(
        IGlobalizationPreferencesStatics *iface, ULONG *iid_count, IID **iids)
{
    FIXME("iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE globalization_preferences_GetRuntimeClassName(
        IGlobalizationPreferencesStatics *iface, HSTRING *class_name)
{
    FIXME("iface %p, class_name %p stub!\n", iface, class_name);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE globalization_preferences_GetTrustLevel(
        IGlobalizationPreferencesStatics *iface, TrustLevel *trust_level)
{
    FIXME("iface %p, trust_level %p stub!\n", iface, trust_level);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE globalization_preferences_get_Calendars(
        IGlobalizationPreferencesStatics *iface, IVectorView_HSTRING **out)
{
    FIXME("iface %p, out %p stub!\n", iface, out);
    return hstring_vector_create(NULL, 0, out);
}

static HRESULT STDMETHODCALLTYPE globalization_preferences_get_Clocks(
        IGlobalizationPreferencesStatics *iface, IVectorView_HSTRING **out)
{
    FIXME("iface %p, out %p stub!\n", iface, out);
    return hstring_vector_create(NULL, 0, out);
}

static HRESULT STDMETHODCALLTYPE globalization_preferences_get_Currencies(
        IGlobalizationPreferencesStatics *iface, IVectorView_HSTRING **out)
{
    WCHAR currency[LOCALE_NAME_MAX_LENGTH];
    HSTRING hstring;
    HRESULT hr;

    TRACE("iface %p, out %p.\n", iface, out);

    if (!out) return E_POINTER;

    if (!GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SINTLSYMBOL, currency, ARRAY_SIZE(currency)) ||
        !currency[0])
        wcscpy(currency, L"USD");

    TRACE("returning currency %s\n", debugstr_w(currency));

    if (FAILED(hr = WindowsCreateString(currency, wcslen(currency), &hstring)))
        return hr;

    return hstring_vector_create(&hstring, 1, out);
}

static HRESULT STDMETHODCALLTYPE globalization_preferences_get_Languages(
        IGlobalizationPreferencesStatics *iface, IVectorView_HSTRING **out)
{
    HSTRING hstring;
    HRESULT hr;
    WCHAR locale[LOCALE_NAME_MAX_LENGTH];

    TRACE("iface %p, out %p.\n", iface, out);

    if (!GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH))
        return E_FAIL;

    TRACE("returning language %s\n", debugstr_w(locale));

    if (FAILED(hr = WindowsCreateString(locale, wcslen(locale), &hstring)))
        return hr;

    return hstring_vector_create(&hstring, 1, out);
}

static HRESULT STDMETHODCALLTYPE globalization_preferences_get_HomeGeographicRegion(
        IGlobalizationPreferencesStatics *iface, HSTRING* out)
{
    WCHAR country[16];

    TRACE("iface %p, out %p.\n", iface, out);

    if (!GetUserDefaultGeoName(country, 16))
        return E_FAIL;

    TRACE("returning country %s\n", debugstr_w(country));

    return WindowsCreateString(country, wcslen(country), out);
}

static HRESULT STDMETHODCALLTYPE globalization_preferences_get_WeekStartsOn(
        IGlobalizationPreferencesStatics *iface, enum DayOfWeek* out)
{
    FIXME("iface %p, out %p stub!\n", iface, out);
    return E_NOTIMPL;
}

static const struct IGlobalizationPreferencesStaticsVtbl globalization_preferences_vtbl =
{
    globalization_preferences_QueryInterface,
    globalization_preferences_AddRef,
    globalization_preferences_Release,
    /* IInspectable methods */
    globalization_preferences_GetIids,
    globalization_preferences_GetRuntimeClassName,
    globalization_preferences_GetTrustLevel,
    /* IGlobalizationPreferencesStatics methods */
    globalization_preferences_get_Calendars,
    globalization_preferences_get_Clocks,
    globalization_preferences_get_Currencies,
    globalization_preferences_get_Languages,
    globalization_preferences_get_HomeGeographicRegion,
    globalization_preferences_get_WeekStartsOn,
};

static struct windows_globalization userprofile_preferences =
{
    { NULL },
    {&activation_factory_vtbl},
    {&globalization_preferences_vtbl},
};

IActivationFactory *userprofile_preferences_factory = &userprofile_preferences.IActivationFactory_iface;

/* Table-driven IID dispatch (wine/winrt_object.h). */
static const struct winrt_face_entry userprofile_faces[] =
{
    { &IID_IActivationFactory, &userprofile_preferences.IActivationFactory_iface },
    { &IID_IGlobalizationPreferencesStatics, &userprofile_preferences.IGlobalizationPreferencesStatics_iface },
};

static const struct winrt_type userprofile_type =
{
    "Windows.Globalization.GlobalizationPreferences (statics)",
    userprofile_faces,
    ARRAY_SIZE( userprofile_faces ),
    WINRT_FLAG_AGILE,
    NULL,   /* activate */
    NULL,   /* destroy: static object, never freed */
};

void userprofile_object_init(void)
{
    winrt_obj_init_refs( &userprofile_preferences.core, &userprofile_type, 0 );
}

static HRESULT STDMETHODCALLTYPE windows_globalization_language_factory_QueryInterface(
        IActivationFactory *iface, REFIID iid, void **out)
{
    struct language_factory *factory = impl_language_factory_from_IActivationFactory(iface);

    TRACE("iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out);
    return winrt_obj_qi( &factory->core, iface, iid, out );
}

static ULONG STDMETHODCALLTYPE windows_globalization_language_factory_AddRef(IActivationFactory *iface)
{
    struct language_factory *factory = impl_language_factory_from_IActivationFactory(iface);
    return winrt_obj_addref( &factory->core );
}

static ULONG STDMETHODCALLTYPE windows_globalization_language_factory_Release(IActivationFactory *iface)
{
    struct language_factory *factory = impl_language_factory_from_IActivationFactory(iface);
    return winrt_obj_release( &factory->core );
}

static const struct IActivationFactoryVtbl activation_factory_language_vtbl =
{
    windows_globalization_language_factory_QueryInterface,
    windows_globalization_language_factory_AddRef,
    windows_globalization_language_factory_Release,
    /* IInspectable methods */
    windows_globalization_GetIids,
    windows_globalization_GetRuntimeClassName,
    windows_globalization_GetTrustLevel,
    /* IActivationFactory methods */
    windows_globalization_ActivateInstance,
};

static HRESULT STDMETHODCALLTYPE language_factory_QueryInterface(
        ILanguageFactory *iface, REFIID iid, void **object)
{
    struct language_factory *factory = impl_from_ILanguageFactory(iface);
    return IActivationFactory_QueryInterface(&factory->IActivationFactory_iface, iid, object);
}

static ULONG STDMETHODCALLTYPE language_factory_AddRef(
        ILanguageFactory *iface)
{
    struct language_factory *factory = impl_from_ILanguageFactory(iface);
    return IActivationFactory_AddRef(&factory->IActivationFactory_iface);
}

static ULONG STDMETHODCALLTYPE language_factory_Release(
        ILanguageFactory *iface)
{
    struct language_factory *factory = impl_from_ILanguageFactory(iface);
    return IActivationFactory_Release(&factory->IActivationFactory_iface);
}

static HRESULT STDMETHODCALLTYPE language_factory_GetIids(
        ILanguageFactory *iface, ULONG *iid_count, IID **iids)
{
    FIXME("iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE language_factory_GetRuntimeClassName(
        ILanguageFactory *iface, HSTRING *class_name)
{
    FIXME("iface %p, class_name %p stub!\n", iface, class_name);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE language_factory_GetTrustLevel(
        ILanguageFactory *iface, TrustLevel *trust_level)
{
    FIXME("iface %p, trust_level %p stub!\n", iface, trust_level);
    return E_NOTIMPL;
}

static BOOLEAN is_well_formed_bcp47(const WCHAR *tag)
{
    const WCHAR *p = tag;
    unsigned int len = 0;

    if (!tag || !*tag) return FALSE;

    /* Primary language subtag: 2 or 3 ASCII letters (BCP-47). */
    while ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z'))
    {
        len++;
        p++;
    }
    if (len < 2 || len > 3) return FALSE;

    /* Subsequent subtags: '-' followed by 1..8 ASCII alphanumerics. */
    while (*p)
    {
        if (*p != '-') return FALSE;
        p++;
        len = 0;
        while ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9'))
        {
            len++;
            p++;
        }
        if (len < 1 || len > 8) return FALSE;
    }
    return TRUE;
}

static HRESULT STDMETHODCALLTYPE language_factory_CreateLanguage(
        ILanguageFactory *iface, HSTRING tag, ILanguage **value)
{
    const WCHAR *name = WindowsGetStringRawBuffer(tag, NULL);
    WCHAR buffer[LOCALE_NAME_MAX_LENGTH];
    struct language *language;

    TRACE("iface %p, tag %p, value %p.\n", iface, tag, value);
    if (!value) return E_POINTER;
    *value = NULL;

    if (!GetLocaleInfoEx(name, LOCALE_SNAME, buffer, ARRAY_SIZE(buffer)))
    {
        if (!is_well_formed_bcp47(name) || wcslen(name) >= ARRAY_SIZE(buffer))
            return E_INVALIDARG;
        wcscpy(buffer, name);
    }

    if (!(language = calloc(1, sizeof(*language))))
        return E_OUTOFMEMORY;

    language->ILanguage_iface.lpVtbl = &language_vtbl;
    language->ILanguage2_iface.lpVtbl = &language2_vtbl;
    winrt_obj_init_faces( &language->core, &language_type, language->lang_faces );
    language->lang_faces[0] = &language->ILanguage_iface;
    language->lang_faces[1] = &language->ILanguage2_iface;
    wcscpy(language->name, buffer);

    *value = &language->ILanguage_iface;

    return S_OK;
}

static const struct ILanguageFactoryVtbl language_factory_vtbl =
{
    language_factory_QueryInterface,
    language_factory_AddRef,
    language_factory_Release,
    /* IInspectable methods */
    language_factory_GetIids,
    language_factory_GetRuntimeClassName,
    language_factory_GetTrustLevel,
    /* ILanguageFactory methods */
    language_factory_CreateLanguage,
};

static HRESULT STDMETHODCALLTYPE language_statics_QueryInterface(
        ILanguageStatics *iface, REFIID iid, void **object)
{
    struct language_factory *factory = impl_from_ILanguageStatics(iface);
    return IActivationFactory_QueryInterface(&factory->IActivationFactory_iface, iid, object);
}

static ULONG STDMETHODCALLTYPE language_statics_AddRef(ILanguageStatics *iface)
{
    struct language_factory *factory = impl_from_ILanguageStatics(iface);
    return IActivationFactory_AddRef(&factory->IActivationFactory_iface);
}

static ULONG STDMETHODCALLTYPE language_statics_Release(ILanguageStatics *iface)
{
    struct language_factory *factory = impl_from_ILanguageStatics(iface);
    return IActivationFactory_Release(&factory->IActivationFactory_iface);
}

static HRESULT STDMETHODCALLTYPE language_statics_GetIids(
        ILanguageStatics *iface, ULONG *iid_count, IID **iids)
{
    FIXME("iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE language_statics_GetRuntimeClassName(
        ILanguageStatics *iface, HSTRING *class_name)
{
    return WindowsCreateString(L"Windows.Globalization.Language", 30, class_name);
}

static HRESULT STDMETHODCALLTYPE language_statics_GetTrustLevel(
        ILanguageStatics *iface, TrustLevel *trust_level)
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE language_statics_IsWellFormed(
        ILanguageStatics *iface, HSTRING tag, BOOLEAN *result)
{
    const WCHAR *name = WindowsGetStringRawBuffer(tag, NULL);
    TRACE("iface %p, tag %s, result %p.\n", iface, debugstr_hstring(tag), result);
    if (!result) return E_POINTER;
    *result = is_well_formed_bcp47(name);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE language_statics_get_CurrentInputMethodLanguageTag(
        ILanguageStatics *iface, HSTRING *value)
{
    WCHAR locale[LOCALE_NAME_MAX_LENGTH];
    TRACE("iface %p, value %p.\n", iface, value);
    if (!value) return E_POINTER;
    if (!GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH))
        wcscpy(locale, L"en-US");
    return WindowsCreateString(locale, wcslen(locale), value);
}

static const struct ILanguageStaticsVtbl language_statics_vtbl =
{
    language_statics_QueryInterface,
    language_statics_AddRef,
    language_statics_Release,
    language_statics_GetIids,
    language_statics_GetRuntimeClassName,
    language_statics_GetTrustLevel,
    language_statics_IsWellFormed,
    language_statics_get_CurrentInputMethodLanguageTag,
};

static struct language_factory language_factory =
{
    { NULL },
    {&activation_factory_language_vtbl},
    {&language_factory_vtbl},
    {&language_statics_vtbl},
};

IActivationFactory *language_activation_factory = &language_factory.IActivationFactory_iface;

static void WINAPI language_destroy( struct winrt_obj *obj )
{
    struct language *language = CONTAINING_RECORD( obj, struct language, core );
    free( language );
}

static const struct winrt_face_entry language_factory_faces[] =
{
    { &IID_IActivationFactory, &language_factory.IActivationFactory_iface },
    { &IID_ILanguageFactory, &language_factory.ILanguageFactory_iface },
    { &IID_ILanguageStatics, &language_factory.ILanguageStatics_iface },
};

static const struct winrt_type language_factory_type =
{
    "Windows.Globalization.Language (factory)",
    language_factory_faces,
    ARRAY_SIZE( language_factory_faces ),
    WINRT_FLAG_AGILE,
    NULL,   /* activate */
    NULL,   /* destroy: static object, never freed */
};

void language_factory_object_init(void)
{
    winrt_obj_init_refs( &language_factory.core, &language_factory_type, 0 );
}

static const struct winrt_face_entry language_faces[] =
{
    { &IID_ILanguage, NULL },    /* instance slot 0: the primary face */
    { &IID_ILanguage2, NULL },   /* instance slot 1 */
};

static const struct winrt_type language_type =
{
    "Windows.Globalization.Language",
    language_faces,
    ARRAY_SIZE( language_faces ),
    WINRT_FLAG_AGILE,
    NULL,               /* activate */
    language_destroy,
};

/* LanguageFont implementation */
static HRESULT WINAPI language_font_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IMarshal ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget_glob ) ||
        IsEqualGUID( iid, &IID_IReferenceTracker_glob ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    *out = iface;
    return S_OK;
}
static ULONG WINAPI language_font_AddRef( void *iface ) { return 2; }
static ULONG WINAPI language_font_Release( void *iface ) { return 1; }
static HRESULT WINAPI language_font_GetIids( void *iface, ULONG *c, IID **i ) { return E_NOTIMPL; }
static HRESULT WINAPI language_font_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Globalization.Fonts.LanguageFont", 40, n );
}
static HRESULT WINAPI language_font_GetTrustLevel( void *iface, TrustLevel *t )
{
    if (t) *t = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI language_font_get_FontFamily( void *iface, HSTRING *value )
{
    if (!value) return E_POINTER;
    return WindowsCreateString( L"Segoe UI", 8, value );
}
static HRESULT WINAPI language_font_get_FontWeight( void *iface, void *weight )
{
    if (!weight) return E_POINTER;
    *(UINT16 *)weight = 400;
    return S_OK;
}
static HRESULT WINAPI language_font_get_FontStretch( void *iface, INT32 *stretch )
{
    if (!stretch) return E_POINTER;
    *stretch = 5;
    return S_OK;
}
static HRESULT WINAPI language_font_get_FontStyle( void *iface, INT32 *style )
{
    if (!style) return E_POINTER;
    *style = 0;
    return S_OK;
}
static HRESULT WINAPI language_font_get_ScaleFactor( void *iface, double *factor )
{
    if (!factor) return E_POINTER;
    *factor = 100.0;
    return S_OK;
}

static const void *language_font_vtbl[] =
{
    language_font_QueryInterface,
    language_font_AddRef,
    language_font_Release,
    language_font_GetIids,
    language_font_GetRuntimeClassName,
    language_font_GetTrustLevel,
    language_font_get_FontFamily,
    language_font_get_FontWeight,
    language_font_get_FontStretch,
    language_font_get_FontStyle,
    language_font_get_ScaleFactor,
};
static struct { const void **vtbl; } language_font_obj = { language_font_vtbl };

/* LanguageFontGroup implementation */
static HRESULT WINAPI language_font_group_QueryInterface( void *iface, REFIID iid, void **out )
{
    return language_font_QueryInterface( iface, iid, out );
}
static ULONG WINAPI language_font_group_AddRef( void *iface ) { return 2; }
static ULONG WINAPI language_font_group_Release( void *iface ) { return 1; }
static HRESULT WINAPI language_font_group_GetIids( void *iface, ULONG *c, IID **i ) { return E_NOTIMPL; }
static HRESULT WINAPI language_font_group_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Globalization.Fonts.LanguageFontGroup", 45, n );
}
static HRESULT WINAPI language_font_group_GetTrustLevel( void *iface, TrustLevel *t )
{
    if (t) *t = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI language_font_group_get_Font( void *iface, void **value )
{
    if (!value) return E_POINTER;
    *value = &language_font_obj;
    return S_OK;
}

static const void *language_font_group_vtbl[] =
{
    language_font_group_QueryInterface,
    language_font_group_AddRef,
    language_font_group_Release,
    language_font_group_GetIids,
    language_font_group_GetRuntimeClassName,
    language_font_group_GetTrustLevel,
    language_font_group_get_Font, /* 6: UITextFont */
    language_font_group_get_Font, /* 7: UIHeadingFont */
    language_font_group_get_Font, /* 8: UITitleFont */
    language_font_group_get_Font, /* 9: UICaptionFont */
    language_font_group_get_Font, /* 10: UINotificationHeadingFont */
    language_font_group_get_Font, /* 11: TraditionalDocumentFont */
    language_font_group_get_Font, /* 12: ModernDocumentFont */
    language_font_group_get_Font, /* 13: DocumentHeadingFont */
    language_font_group_get_Font, /* 14: FixedWidthTextFont */
    language_font_group_get_Font, /* 15: DocumentAlternate1Font */
    language_font_group_get_Font, /* 16: DocumentAlternate2Font */
};
static struct { const void **vtbl; } language_font_group_obj = { language_font_group_vtbl };

/* LanguageFontGroupFactory implementation */
static HRESULT WINAPI font_group_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    return language_font_QueryInterface( iface, iid, out );
}
static ULONG WINAPI font_group_factory_AddRef( void *iface ) { return 2; }
static ULONG WINAPI font_group_factory_Release( void *iface ) { return 1; }
static HRESULT WINAPI font_group_factory_GetIids( void *iface, ULONG *c, IID **i ) { return E_NOTIMPL; }
static HRESULT WINAPI font_group_factory_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Globalization.Fonts.LanguageFontGroup", 45, n );
}
static HRESULT WINAPI font_group_factory_GetTrustLevel( void *iface, TrustLevel *t )
{
    if (t) *t = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI font_group_factory_CreateLanguageFontGroup( void *iface, HSTRING languageTag, void **value )
{
    TRACE( "iface %p, languageTag %s, value %p\n", iface, debugstr_hstring(languageTag), value );
    if (!value) return E_POINTER;
    *value = &language_font_group_obj;
    return S_OK;
}
static const void *font_group_factory_vtbl[] =
{
    font_group_factory_QueryInterface,
    font_group_factory_AddRef,
    font_group_factory_Release,
    font_group_factory_GetIids,
    font_group_factory_GetRuntimeClassName,
    font_group_factory_GetTrustLevel,
    font_group_factory_CreateLanguageFontGroup, /* slot 6 */
};
static struct { const void **vtbl; } font_group_factory_obj = { font_group_factory_vtbl };

IActivationFactory *font_group_factory = (IActivationFactory *)&font_group_factory_obj;

/* Windows.Globalization.Collation.CharacterGroupings */
static const GUID IID_ICharacterGrouping = {0xfae761bb, 0x805d, 0x4bb0, {0x95, 0xbb, 0xc1, 0xf7, 0xc3, 0xe8, 0xeb, 0x8e}};
static const GUID IID_ICharacterGroupings = {0xb8d20a75, 0xd4cf, 0x4055, {0x80, 0xe5, 0xce, 0x16, 0x9c, 0x22, 0x64, 0x96}};
static const GUID IID_ICharacterGroupingsFactory = {0x99ea9fd9, 0x886d, 0x4401, {0x9f, 0x98, 0x69, 0xc8, 0x2d, 0x4c, 0x2f, 0x78}};
static const GUID IID_IVectorView_CharacterGrouping = {0xf7cf5a4a, 0x2b7a, 0x5bc9, {0xa0, 0xc4, 0x9d, 0xce, 0x07, 0xff, 0x61, 0xc9}};
static const GUID IID_IIterable_CharacterGrouping = {0x82e3abf0, 0x06e3, 0x5609, {0xba, 0x39, 0xc5, 0x1e, 0xb2, 0xf5, 0xfa, 0xe6}};
static const GUID IID_IIterator_CharacterGrouping = {0x57e89bbc, 0x9220, 0x5df2, {0x84, 0x4b, 0xdd, 0xfe, 0x66, 0x05, 0xdb, 0x5f}};

static const WCHAR *const cg_labels[] =
{
    L"#", L"A", L"B", L"C", L"D", L"E", L"F", L"G", L"H", L"I", L"J", L"K", L"L",
    L"M", L"N", L"O", L"P", L"Q", L"R", L"S", L"T", L"U", L"V", L"W", L"X", L"Y", L"Z"
};

struct char_grouping
{
    const void **vtbl;
    LONG ref;
    UINT32 index;
};

static HRESULT WINAPI cg_item_QI( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_ICharacterGrouping ))
    {
        *out = iface;
        InterlockedIncrement( &((struct char_grouping *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI cg_item_AddRef( void *iface ) { return InterlockedIncrement( &((struct char_grouping *)iface)->ref ); }
static ULONG WINAPI cg_item_Release( void *iface )
{
    struct char_grouping *impl = iface;
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r) free( impl );
    return r;
}
static HRESULT WINAPI cg_item_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI cg_item_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Globalization.Collation.CharacterGrouping", 48, n ); }
static HRESULT WINAPI cg_item_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI cg_item_get_First( void *iface, HSTRING *v )
{
    struct char_grouping *impl = iface;
    const WCHAR *s = (impl->index == 0) ? L"0" : cg_labels[impl->index];
    return WindowsCreateString( s, wcslen( s ), v );
}
static HRESULT WINAPI cg_item_get_Label( void *iface, HSTRING *v )
{
    struct char_grouping *impl = iface;
    const WCHAR *s = cg_labels[impl->index];
    return WindowsCreateString( s, wcslen( s ), v );
}
static const void *cg_item_vtbl[] =
{
    cg_item_QI, cg_item_AddRef, cg_item_Release,
    cg_item_GetIids, cg_item_GetRCN, cg_item_GetTL,
    cg_item_get_First, cg_item_get_Label,
};

static void *cg_item_create( UINT32 index )
{
    struct char_grouping *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->vtbl = cg_item_vtbl;
    impl->ref = 1;
    impl->index = index;
    return impl;
}

struct cg_iterator
{
    const void **vtbl;
    LONG ref;
    UINT32 index;
};

static HRESULT WINAPI cg_iter_QI( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IIterator_CharacterGrouping ))
    {
        *out = iface;
        InterlockedIncrement( &((struct cg_iterator *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI cg_iter_AddRef( void *iface ) { return InterlockedIncrement( &((struct cg_iterator *)iface)->ref ); }
static ULONG WINAPI cg_iter_Release( void *iface )
{
    struct cg_iterator *impl = iface;
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r) free( impl );
    return r;
}
static HRESULT WINAPI cg_iter_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI cg_iter_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Foundation.Collections.IIterator`1<Windows.Globalization.Collation.CharacterGrouping>", 93, n ); }
static HRESULT WINAPI cg_iter_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI cg_iter_get_Current( void *iface, void **v )
{
    struct cg_iterator *impl = iface;
    if (!v) return E_POINTER;
    if (impl->index >= ARRAY_SIZE(cg_labels)) { *v = NULL; return E_BOUNDS; }
    *v = cg_item_create( impl->index );
    return *v ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI cg_iter_get_HasCurrent( void *iface, boolean *v )
{
    struct cg_iterator *impl = iface;
    if (v) *v = (impl->index < ARRAY_SIZE(cg_labels));
    return S_OK;
}
static HRESULT WINAPI cg_iter_MoveNext( void *iface, boolean *v )
{
    struct cg_iterator *impl = iface;
    if (impl->index < ARRAY_SIZE(cg_labels)) impl->index++;
    if (v) *v = (impl->index < ARRAY_SIZE(cg_labels));
    return S_OK;
}
static HRESULT WINAPI cg_iter_GetMany( void *iface, UINT32 cap, void **items, UINT32 *actual )
{
    struct cg_iterator *impl = iface;
    UINT32 i = 0;
    if (!actual) return E_POINTER;
    while (i < cap && impl->index < ARRAY_SIZE(cg_labels))
        items[i++] = cg_item_create( impl->index++ );
    *actual = i;
    return S_OK;
}
static const void *cg_iter_vtbl[] =
{
    cg_iter_QI, cg_iter_AddRef, cg_iter_Release,
    cg_iter_GetIids, cg_iter_GetRCN, cg_iter_GetTL,
    cg_iter_get_Current, cg_iter_get_HasCurrent, cg_iter_MoveNext, cg_iter_GetMany,
};

struct char_groupings
{
    const void **vtbl_cg;
    const void **vtbl_vv;
    const void **vtbl_it;
    LONG ref;
};

static const void *cg_vtbl[];
static const void *cg_vv_vtbl[];
static const void *cg_it_vtbl[];

static struct char_groupings *cg_from_iface( void *iface )
{
    const void **vt = *(const void ***)iface;
    if (vt == cg_vtbl) return CONTAINING_RECORD( iface, struct char_groupings, vtbl_cg );
    if (vt == cg_vv_vtbl) return CONTAINING_RECORD( iface, struct char_groupings, vtbl_vv );
    return CONTAINING_RECORD( iface, struct char_groupings, vtbl_it );
}

static HRESULT WINAPI cg_QI( void *iface, REFIID iid, void **out )
{
    struct char_groupings *impl = cg_from_iface( iface );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_ICharacterGroupings ))
        *out = &impl->vtbl_cg;
    else if (IsEqualGUID( iid, &IID_IVectorView_CharacterGrouping ))
        *out = &impl->vtbl_vv;
    else if (IsEqualGUID( iid, &IID_IIterable_CharacterGrouping ))
        *out = &impl->vtbl_it;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement( &impl->ref );
    return S_OK;
}
static ULONG WINAPI cg_AddRef( void *iface ) { return InterlockedIncrement( &cg_from_iface( iface )->ref ); }
static ULONG WINAPI cg_Release( void *iface )
{
    struct char_groupings *impl = cg_from_iface( iface );
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r) free( impl );
    return r;
}
static HRESULT WINAPI cg_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI cg_GetRCN( void *iface, HSTRING *n ) { return WindowsCreateString( L"Windows.Globalization.Collation.CharacterGroupings", 50, n ); }
static HRESULT WINAPI cg_GetTL( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT WINAPI cg_Lookup( void *iface, HSTRING text, HSTRING *result )
{
    const WCHAR *raw = WindowsGetStringRawBuffer( text, NULL );
    WCHAR ch = raw ? raw[0] : 0;
    WCHAR buf[2] = {0, 0};
    if (!result) return E_POINTER;
    if (ch >= 'a' && ch <= 'z') ch -= ('a' - 'A');
    if (ch >= 'A' && ch <= 'Z') { buf[0] = ch; return WindowsCreateString( buf, 1, result ); }
    if (ch >= '0' && ch <= '9') return WindowsCreateString( L"#", 1, result );
    return WindowsCreateString( L"...", 3, result );
}

static HRESULT WINAPI cg_vv_GetAt( void *iface, UINT32 index, void **value )
{
    if (!value) return E_POINTER;
    if (index >= ARRAY_SIZE(cg_labels)) { *value = NULL; return E_BOUNDS; }
    *value = cg_item_create( index );
    return *value ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI cg_vv_get_Size( void *iface, UINT32 *size )
{
    if (!size) return E_POINTER;
    *size = ARRAY_SIZE(cg_labels);
    return S_OK;
}
static HRESULT WINAPI cg_vv_IndexOf( void *iface, void *value, UINT32 *index, boolean *found )
{
    if (index) *index = 0;
    if (found) *found = FALSE;
    return S_OK;
}
static HRESULT WINAPI cg_vv_GetMany( void *iface, UINT32 start, UINT32 cap, void **items, UINT32 *actual )
{
    UINT32 i = 0;
    if (!actual) return E_POINTER;
    while (i < cap && start + i < ARRAY_SIZE(cg_labels))
    {
        items[i] = cg_item_create( start + i );
        i++;
    }
    *actual = i;
    return S_OK;
}
static HRESULT WINAPI cg_it_First( void *iface, void **first )
{
    struct cg_iterator *it;
    if (!first) return E_POINTER;
    if (!(it = calloc( 1, sizeof(*it) ))) return E_OUTOFMEMORY;
    it->vtbl = cg_iter_vtbl;
    it->ref = 1;
    *first = it;
    return S_OK;
}

static const void *cg_vtbl[] =
{
    cg_QI, cg_AddRef, cg_Release, cg_GetIids, cg_GetRCN, cg_GetTL,
    cg_Lookup,
};
static const void *cg_vv_vtbl[] =
{
    cg_QI, cg_AddRef, cg_Release, cg_GetIids, cg_GetRCN, cg_GetTL,
    cg_vv_GetAt, cg_vv_get_Size, cg_vv_IndexOf, cg_vv_GetMany,
};
static const void *cg_it_vtbl[] =
{
    cg_QI, cg_AddRef, cg_Release, cg_GetIids, cg_GetRCN, cg_GetTL,
    cg_it_First,
};

static struct char_groupings *cg_create( void )
{
    struct char_groupings *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->vtbl_cg = cg_vtbl;
    impl->vtbl_vv = cg_vv_vtbl;
    impl->vtbl_it = cg_it_vtbl;
    impl->ref = 1;
    return impl;
}

struct cg_factory { const void **vtbl_act; const void **vtbl_fac; };
static struct cg_factory cg_factory_obj;
static HRESULT WINAPI cg_factory_QI( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IActivationFactory ))
        *out = &cg_factory_obj.vtbl_act;
    else if (IsEqualGUID( iid, &IID_ICharacterGroupingsFactory ))
        *out = &cg_factory_obj.vtbl_fac;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    return S_OK;
}
static ULONG WINAPI cg_factory_AddRef( void *iface ) { return 2; }
static ULONG WINAPI cg_factory_Release( void *iface ) { return 1; }
static HRESULT WINAPI cg_factory_ActivateInstance( void *iface, IInspectable **out )
{
    struct char_groupings *impl;
    if (!out) return E_POINTER;
    if (!(impl = cg_create())) return E_OUTOFMEMORY;
    *out = (IInspectable *)&impl->vtbl_cg;
    return S_OK;
}
static HRESULT WINAPI cg_factory_Create( void *iface, HSTRING lang, void **out )
{
    struct char_groupings *impl;
    if (!out) return E_POINTER;
    if (!(impl = cg_create())) return E_OUTOFMEMORY;
    *out = &impl->vtbl_cg;
    return S_OK;
}
static const void *cg_factory_act_vtbl[] =
{
    cg_factory_QI, cg_factory_AddRef, cg_factory_Release,
    cg_GetIids, cg_GetRCN, cg_GetTL,
    cg_factory_ActivateInstance,
};
static const void *cg_factory_fac_vtbl[] =
{
    cg_factory_QI, cg_factory_AddRef, cg_factory_Release,
    cg_GetIids, cg_GetRCN, cg_GetTL,
    cg_factory_Create,
};
static struct cg_factory cg_factory_obj = { cg_factory_act_vtbl, cg_factory_fac_vtbl };
IActivationFactory *character_groupings_factory = (IActivationFactory *)&cg_factory_obj.vtbl_act;
