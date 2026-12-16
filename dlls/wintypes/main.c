/*
 * Copyright 2022-2025 Zhiyi Zhang for CodeWeavers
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

#include "initguid.h"
#include "private.h"
#include "ntstatus.h"
#include "weakreference.h"
#include "winternl.h"
#include "pathcch.h"
#include "rometadataresolution.h"
#include "rometadataapi.h"

WINE_DEFAULT_DEBUG_CHANNEL(wintypes);

static const struct
{
    const WCHAR *name;
    unsigned int max_major;
}
present_contracts[] =
{
    /*
     * ApiInformation reports the API surface this build implements.  Wine
     * carries the Windows App SDK surface that shipped through
     * UniversalApiContract 16 (Windows 11 24H2, build 26100): the composition
     * islands classes (Microsoft.UI.Content.ContentIsland, ContentSite,
     * DesktopChildSiteBridge), the Windows.UI.Composition tree over
     * DirectComposition, the Microsoft.UI.Windowing windowing-internal entry
     * points and the CoreMessaging dispatcher queue.  The Windows App SDK gates
     * its islands layer on this value: Microsoft.Internal.FrameworkUdk.dll
     * probes the contract downward from 17 and, below the threshold, publishes
     * E_NOTIMPL for the whole DCompPrivates islands entry set and never reaches
     * the compositor, which leaves the AppWindowTitleBar bridge uninitialised.
     */
    { L"Windows.Foundation.UniversalApiContract", 16, },
    { L"Windows.Foundation.FoundationContract", 4, },
};

static BOOLEAN is_api_contract_present( const HSTRING hname, unsigned int version )
{
    const WCHAR *name = WindowsGetStringRawBuffer( hname, NULL );
    unsigned int i;

    for (i = 0; i < ARRAY_SIZE(present_contracts); ++i)
        if (!wcsicmp( name, present_contracts[i].name )) return version <= present_contracts[i].max_major;

    return FALSE;
}

static const struct
{
    const WCHAR *type_name;
    const WCHAR *property_name;
    BOOLEAN present;
    BOOLEAN is_readonly;
}
known_properties[] =
{
    /* Windows.ApplicationModel.Package: Wine implements IPackage/IPackage2, not IPackage8. */
    { L"Windows.ApplicationModel.Package", L"SourceUriSchemeName", FALSE, FALSE },
    /* Windows.Devices.Enumeration.IDeviceWatcher (UniversalApiContract 1.0). */
    { L"Windows.Devices.Enumeration.IDeviceWatcher", L"Status", TRUE, TRUE },
    { L"Windows.Devices.Enumeration.IDeviceWatcher", L"Id", FALSE, FALSE },
};

static const struct
{
    const WCHAR *type_name;
    const WCHAR *method_name;
    UINT32 arity;
}
known_methods[] =
{
    { L"Windows.Foundation.Metadata.IApiInformationStatics", L"IsTypePresent", 1 },
};

static const WCHAR *const gc_pressure_amount_values[] =
{
    L"Low",
    L"Medium",
    L"High",
};

/* Windows.ApplicationModel.Store.Preview.StoreSystemFeature (UniversalApiContract 1.0-6.0). */
static const WCHAR *const store_system_feature_values[] =
{
    L"ArchitectureX86",
    L"ArchitectureX64",
    L"ArchitectureArm",
    L"DirectX9",
    L"DirectX10",
    L"DirectX11",
    L"D3D12HardwareFL11",
    L"D3D12HardwareFL12",
    L"Memory300MB",
    L"Memory750MB",
    L"Memory1GB",
    L"Memory2GB",
    L"CameraFront",
    L"CameraRear",
    L"Gyroscope",
    L"Hover",
    L"Magnetometer",
    L"Nfc",
    L"Resolution720P",
    L"ResolutionWvga",
    L"ResolutionWvgaOr720P",
    L"ResolutionWxga",
    L"ResolutionWvgaOrWxga",
    L"ResolutionWxgaOr720P",
    L"Memory4GB",
    L"Memory6GB",
    L"Memory8GB",
    L"Memory12GB",
    L"Memory16GB",
    L"Memory20GB",
    L"VideoMemory2GB",
    L"VideoMemory4GB",
    L"VideoMemory6GB",
    L"VideoMemory1GB",
    L"ArchitectureArm64",
};

static const struct
{
    const WCHAR *type_name;
    const WCHAR *const *values;
    unsigned int value_count;
}
known_enums[] =
{
    { L"Windows.Foundation.Metadata.GCPressureAmount", gc_pressure_amount_values, ARRAY_SIZE(gc_pressure_amount_values) },
    { L"Windows.ApplicationModel.Store.Preview.StoreSystemFeature", store_system_feature_values, ARRAY_SIZE(store_system_feature_values) },
};

/* Defined further below; referenced by the cached GetIids pair arrays. */
static const struct IActivationFactoryVtbl api_information_statics_factory_vtbl;
static const struct IApiInformationStaticsVtbl api_information_statics_vtbl;

struct api_information_statics
{
    IActivationFactory IActivationFactory_iface;
    IApiInformationStatics IApiInformationStatics_iface;
    LONG ref;
    struct com_interface_entry *iids_cache; /* stable GetIids pair array, see factory_GetIids */
    ULONG iids_count;
};

static inline struct api_information_statics *impl_ais_from_IActivationFactory(IActivationFactory *iface)
{
    return CONTAINING_RECORD(iface, struct api_information_statics, IActivationFactory_iface);
}

static HRESULT STDMETHODCALLTYPE api_information_statics_factory_QueryInterface(IActivationFactory *iface, REFIID iid,
        void **out)
{
    struct api_information_statics *impl = impl_ais_from_IActivationFactory(iface);

    TRACE("iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out);

    if (IsEqualGUID(iid, &IID_IUnknown)
            || IsEqualGUID(iid, &IID_IInspectable)
            || IsEqualGUID(iid, &IID_IAgileObject)
            || IsEqualGUID(iid, &IID_IActivationFactory))
    {
        IUnknown_AddRef(iface);
        *out = iface;
        return S_OK;
    }

    if (IsEqualGUID(iid, &IID_IApiInformationStatics))
    {
        IUnknown_AddRef(iface);
        *out = &impl->IApiInformationStatics_iface;
        return S_OK;
    }

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }
    WARN("%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid(iid));
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE api_information_statics_factory_AddRef(IActivationFactory *iface)
{
    struct api_information_statics *impl = impl_ais_from_IActivationFactory(iface);
    ULONG ref = InterlockedIncrement(&impl->ref);
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static ULONG STDMETHODCALLTYPE api_information_statics_factory_Release(IActivationFactory *iface)
{
    struct api_information_statics *impl = impl_ais_from_IActivationFactory(iface);
    ULONG ref = InterlockedDecrement(&impl->ref);
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static HRESULT STDMETHODCALLTYPE api_information_statics_factory_GetIids(IActivationFactory *iface, ULONG *iid_count,
        IID **iids)
{
    /* CoreCLR's ComWrappers shader consumes this as a ComInterfaceEntry pair
     * array (vtable-first). The activation factory face is the first RCW built
     * in the process; a bare IID array here seeds the shader's per-IID-set
     * cache with the wrong layout, flowing into later get_Values slot decodes.
     * One stable pair array per singleton (this object never dies). */
    struct api_information_statics *impl = impl_ais_from_IActivationFactory(iface);
    TRACE("iface %p, iid_count %p, iids %p.\n", iface, iid_count, iids);

    if (iid_count) *iid_count = 2; /* filled on the (NULL, NULL) probe itself */
    if (!impl->iids_cache)
    {
        struct com_interface_entry entries[] =
        {
            { (void **)&api_information_statics_factory_vtbl, (IID *)&IID_IActivationFactory },
            { (void **)&api_information_statics_vtbl, (IID *)&IID_IApiInformationStatics },
        };
        struct com_interface_entry *array = CoTaskMemAlloc(sizeof(entries));
        if (!array)
            return E_OUTOFMEMORY;
        memcpy(array, entries, sizeof(entries));
        impl->iids_cache = array;
        impl->iids_count = ARRAY_SIZE(entries);
    }

    if (iid_count) *iid_count = impl->iids_count;
    if (iids) *iids = (IID *)impl->iids_cache;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE api_information_statics_factory_GetRuntimeClassName(IActivationFactory *iface,
        HSTRING *class_name)
{
    static const WCHAR name[] = L"Windows.Foundation.Metadata.ApiInformation";

    return WindowsCreateString(name, ARRAY_SIZE(name) - 1, class_name);
}

static HRESULT STDMETHODCALLTYPE api_information_statics_factory_GetTrustLevel(IActivationFactory *iface,
        TrustLevel *trust_level)
{
    *trust_level = FullTrust;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE api_information_statics_factory_ActivateInstance(IActivationFactory *iface,
        IInspectable **instance)
{
    FIXME("iface %p, instance %p stub!\n", iface, instance);
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl api_information_statics_factory_vtbl =
{
    api_information_statics_factory_QueryInterface,
    api_information_statics_factory_AddRef,
    api_information_statics_factory_Release,
    /* IInspectable methods */
    api_information_statics_factory_GetIids,
    api_information_statics_factory_GetRuntimeClassName,
    api_information_statics_factory_GetTrustLevel,
    /* IActivationFactory methods */
    api_information_statics_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE(api_information_statics, IApiInformationStatics, struct api_information_statics, IActivationFactory_iface)

static BOOL winmd_open_type(HSTRING type_name, IMetaDataImport **import_out, mdTypeDef *td_out)
{
    const WCHAR *type_str = WindowsGetStringRawBuffer(type_name, NULL);
    IMetaDataImport *import = NULL;
    UINT32 token = 0;
    mdTypeDef td = 0;
    HRESULT hr;

    if (!type_str || !type_str[0])
        return FALSE;

    hr = RoGetMetaDataFile(type_name, NULL, NULL, (void **)&import, &token);
    if (FAILED(hr) || !import)
        return FALSE;

    if (FAILED(IMetaDataImport_FindTypeDefByName(import, type_str, mdTokenNil, &td)) || !td)
    {
        IMetaDataImport_Release(import);
        return FALSE;
    }

    *import_out = import;
    *td_out = td;
    return TRUE;
}

static BOOL winmd_sig_param_count(const COR_SIGNATURE *sig, ULONG sig_len, UINT32 *param_count)
{
    ULONG idx = 1;
    UINT32 count;

    if (!sig || sig_len < 2)
        return FALSE;

    /* Skip IMAGE_CEE_CS_CALLCONV_GENERIC type parameter count if present. */
    if ((sig[0] & 0x10) && idx < sig_len)
    {
        if (sig[idx] & 0x80)
            idx += (sig[idx] & 0x40) ? 4 : 2;
        else
            idx += 1;
    }
    if (idx >= sig_len)
        return FALSE;

    if ((sig[idx] & 0x80) == 0)
        count = sig[idx];
    else if ((sig[idx] & 0xc0) == 0x80 && idx + 1 < sig_len)
        count = ((sig[idx] & 0x3f) << 8) | sig[idx + 1];
    else if ((sig[idx] & 0xe0) == 0xc0 && idx + 3 < sig_len)
        count = ((sig[idx] & 0x1f) << 24) | (sig[idx + 1] << 16) | (sig[idx + 2] << 8) | sig[idx + 3];
    else
        return FALSE;

    *param_count = count;
    return TRUE;
}

static HRESULT STDMETHODCALLTYPE api_information_statics_IsTypePresent(
        IApiInformationStatics *iface, HSTRING type_name, BOOLEAN *value)
{
    const WCHAR *str = WindowsGetStringRawBuffer( type_name, NULL );
    IMetaDataImport *import;
    mdTypeDef td;

    if (!type_name || !value)
        return E_INVALIDARG;

    if (winmd_open_type(type_name, &import, &td))
    {
        IMetaDataImport_Release(import);
        *value = TRUE;
        return S_OK;
    }

    FIXME("iface %p, type_name %s, value %p stub!\n", iface, debugstr_hstring(type_name), value);

    if (str && !wcscmp( str, L"Windows.System.Profile.IWindowsIntegrityPolicyStatics" ))
    {
        *value = FALSE;
        return S_OK;
    }

    *value = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE api_information_statics_IsMethodPresent(
        IApiInformationStatics *iface, HSTRING type_name, HSTRING method_name, BOOLEAN *value)
{
    const WCHAR *method_str;
    IMetaDataImport *import;
    mdTypeDef td;

    if (!type_name || !value)
        return E_INVALIDARG;

    if (!method_name || WindowsIsStringEmpty(method_name))
    {
        *value = FALSE;
        return S_OK;
    }

    method_str = WindowsGetStringRawBuffer(method_name, NULL);

    if (winmd_open_type(type_name, &import, &td))
    {
        HCORENUM henum = NULL;
        mdMethodDef method = 0;
        ULONG count = 0;
        HRESULT hr = IMetaDataImport_EnumMethodsWithName(import, &henum, td, method_str, &method, 1, &count);
        if (henum) IMetaDataImport_CloseEnum(import, henum);
        IMetaDataImport_Release(import);
        *value = (SUCCEEDED(hr) && count > 0);
        return S_OK;
    }

    FIXME("iface %p, type_name %s, method_name %s, value %p stub!\n", iface,
            debugstr_hstring(type_name), debugstr_hstring(method_name), value);

    *value = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE api_information_statics_IsMethodPresentWithArity(
        IApiInformationStatics *iface, HSTRING type_name, HSTRING method_name,
        UINT32 input_parameter_count, BOOLEAN *value)
{
    const WCHAR *type_str, *method_str;
    IMetaDataImport *import;
    mdTypeDef td;
    unsigned int i;

    if (!type_name || !value)
        return E_INVALIDARG;

    if (!method_name || WindowsIsStringEmpty(method_name))
    {
        *value = FALSE;
        return S_OK;
    }

    type_str = WindowsGetStringRawBuffer(type_name, NULL);
    method_str = WindowsGetStringRawBuffer(method_name, NULL);

    if (winmd_open_type(type_name, &import, &td))
    {
        HCORENUM henum = NULL;
        mdMethodDef method = 0;
        ULONG count = 0;
        BOOLEAN found = FALSE;

        while (SUCCEEDED(IMetaDataImport_EnumMethodsWithName(import, &henum, td, method_str, &method, 1, &count)) && count > 0)
        {
            const COR_SIGNATURE *sig = NULL;
            ULONG sig_len = 0;
            UINT32 arity = 0;
            if (SUCCEEDED(IMetaDataImport_GetMethodProps(import, method, NULL, NULL, 0, NULL, NULL, &sig, &sig_len, NULL, NULL))
                    && winmd_sig_param_count(sig, sig_len, &arity) && arity == input_parameter_count)
            {
                found = TRUE;
                break;
            }
        }
        if (henum) IMetaDataImport_CloseEnum(import, henum);
        IMetaDataImport_Release(import);
        *value = found;
        return S_OK;
    }

    for (i = 0; i < ARRAY_SIZE(known_methods); ++i)
    {
        if (!wcscmp(type_str, known_methods[i].type_name) && !wcscmp(method_str, known_methods[i].method_name))
        {
            *value = (input_parameter_count == known_methods[i].arity);
            return S_OK;
        }
    }

    FIXME("iface %p, type_name %s, method_name %s, input_parameter_count %u, value %p stub!\n",
            iface, debugstr_hstring(type_name), debugstr_hstring(method_name),
            input_parameter_count, value);

    *value = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE api_information_statics_IsEventPresent(
        IApiInformationStatics *iface, HSTRING type_name, HSTRING event_name, BOOLEAN *value)
{
    const WCHAR *event_str;
    IMetaDataImport *import;
    mdTypeDef td;

    if (!type_name || !value)
        return E_INVALIDARG;

    if (!event_name || WindowsIsStringEmpty(event_name))
    {
        *value = FALSE;
        return S_OK;
    }

    event_str = WindowsGetStringRawBuffer(event_name, NULL);

    if (winmd_open_type(type_name, &import, &td))
    {
        HCORENUM henum = NULL;
        mdEvent ev = 0;
        ULONG count = 0;
        BOOLEAN found = FALSE;

        while (SUCCEEDED(IMetaDataImport_EnumEvents(import, &henum, td, &ev, 1, &count)) && count > 0)
        {
            WCHAR name[256];
            ULONG name_len = 0;
            if (SUCCEEDED(IMetaDataImport_GetEventProps(import, ev, NULL, name, ARRAY_SIZE(name), &name_len,
                    NULL, NULL, NULL, NULL, NULL, NULL, 0, NULL)) && !wcscmp(name, event_str))
            {
                found = TRUE;
                break;
            }
        }
        if (henum) IMetaDataImport_CloseEnum(import, henum);
        IMetaDataImport_Release(import);
        *value = found;
        return S_OK;
    }

    FIXME("iface %p, type_name %s, event_name %s, value %p stub!\n", iface,
            debugstr_hstring(type_name), debugstr_hstring(event_name), value);

    *value = TRUE;
    return S_OK;
}

static BOOL winmd_query_property(HSTRING type_name, const WCHAR *prop_str, BOOLEAN *present, BOOLEAN *has_get, BOOLEAN *has_set)
{
    IMetaDataImport *import;
    mdTypeDef td;
    HCORENUM henum = NULL;
    mdProperty prop = 0;
    ULONG count = 0;

    if (!winmd_open_type(type_name, &import, &td))
        return FALSE;

    *present = FALSE;
    *has_get = FALSE;
    *has_set = FALSE;

    while (SUCCEEDED(IMetaDataImport_EnumProperties(import, &henum, td, &prop, 1, &count)) && count > 0)
    {
        WCHAR name[256];
        ULONG name_len = 0;
        mdMethodDef set_method = mdMethodDefNil, get_method = mdMethodDefNil;

        if (SUCCEEDED(IMetaDataImport_GetPropertyProps(import, prop, NULL, name, ARRAY_SIZE(name), &name_len,
                NULL, NULL, NULL, NULL, NULL, NULL, &set_method, &get_method, NULL, 0, NULL))
                && !wcscmp(name, prop_str))
        {
            *present = TRUE;
            *has_get = (get_method != mdMethodDefNil && get_method != 0);
            *has_set = (set_method != mdMethodDefNil && set_method != 0);
            break;
        }
    }
    if (henum) IMetaDataImport_CloseEnum(import, henum);
    IMetaDataImport_Release(import);
    return TRUE;
}

static HRESULT STDMETHODCALLTYPE api_information_statics_IsPropertyPresent(
        IApiInformationStatics *iface, HSTRING type_name, HSTRING property_name, BOOLEAN *value)
{
    const WCHAR *type_str, *prop_str;
    BOOLEAN present, has_get, has_set;
    unsigned int i;

    if (!type_name || !value)
        return E_INVALIDARG;

    if (!property_name || WindowsIsStringEmpty( property_name ))
    {
        TRACE("iface %p, type_name %s, property_name %s -> FALSE.\n", iface,
                debugstr_hstring(type_name), debugstr_hstring(property_name));
        *value = FALSE;
        return S_OK;
    }

    type_str = WindowsGetStringRawBuffer( type_name, NULL );
    prop_str = WindowsGetStringRawBuffer( property_name, NULL );

    if (winmd_query_property(type_name, prop_str, &present, &has_get, &has_set))
    {
        *value = present;
        return S_OK;
    }

    for (i = 0; i < ARRAY_SIZE(known_properties); ++i)
    {
        if (!wcscmp( type_str, known_properties[i].type_name ) &&
            !wcscmp( prop_str, known_properties[i].property_name ))
        {
            *value = known_properties[i].present;
            TRACE("iface %p, type_name %s, property_name %s -> %u.\n", iface,
                    debugstr_hstring(type_name), debugstr_hstring(property_name), *value);
            return S_OK;
        }
    }

    FIXME("iface %p, type_name %s, property_name %s, value %p stub!\n", iface,
            debugstr_hstring(type_name), debugstr_hstring(property_name), value);

    *value = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE api_information_statics_IsReadOnlyPropertyPresent(
        IApiInformationStatics *iface, HSTRING type_name, HSTRING property_name,
        BOOLEAN *value)
{
    const WCHAR *type_str, *prop_str;
    BOOLEAN present, has_get, has_set;
    unsigned int i;

    if (!type_name || !value)
        return E_INVALIDARG;

    if (!property_name || WindowsIsStringEmpty(property_name))
    {
        *value = FALSE;
        return S_OK;
    }

    type_str = WindowsGetStringRawBuffer(type_name, NULL);
    prop_str = WindowsGetStringRawBuffer(property_name, NULL);

    if (winmd_query_property(type_name, prop_str, &present, &has_get, &has_set))
    {
        *value = present && has_get && !has_set;
        return S_OK;
    }

    for (i = 0; i < ARRAY_SIZE(known_properties); ++i)
    {
        if (!wcscmp(type_str, known_properties[i].type_name) &&
            !wcscmp(prop_str, known_properties[i].property_name))
        {
            *value = known_properties[i].present && known_properties[i].is_readonly;
            return S_OK;
        }
    }

    FIXME("iface %p, type_name %s, property_name %s, value %p stub!\n", iface,
            debugstr_hstring(type_name), debugstr_hstring(property_name), value);

    *value = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE api_information_statics_IsWriteablePropertyPresent(
        IApiInformationStatics *iface, HSTRING type_name, HSTRING property_name, BOOLEAN *value)
{
    const WCHAR *type_str, *prop_str;
    BOOLEAN present, has_get, has_set;
    unsigned int i;

    if (!type_name || !value)
        return E_INVALIDARG;

    if (!property_name || WindowsIsStringEmpty(property_name))
    {
        *value = FALSE;
        return S_OK;
    }

    type_str = WindowsGetStringRawBuffer(type_name, NULL);
    prop_str = WindowsGetStringRawBuffer(property_name, NULL);

    if (winmd_query_property(type_name, prop_str, &present, &has_get, &has_set))
    {
        *value = present && has_set;
        return S_OK;
    }

    for (i = 0; i < ARRAY_SIZE(known_properties); ++i)
    {
        if (!wcscmp(type_str, known_properties[i].type_name) &&
            !wcscmp(prop_str, known_properties[i].property_name))
        {
            *value = known_properties[i].present && !known_properties[i].is_readonly;
            return S_OK;
        }
    }

    FIXME("iface %p, type_name %s, property_name %s, value %p stub!\n", iface,
            debugstr_hstring(type_name), debugstr_hstring(property_name), value);

    *value = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE api_information_statics_IsEnumNamedValuePresent(
        IApiInformationStatics *iface, HSTRING enum_type_name, HSTRING value_name, BOOLEAN *value)
{
    const WCHAR *enum_str, *val_str;
    unsigned int i, j;

    if (!enum_type_name || !value)
        return E_INVALIDARG;

    if (!value_name || WindowsIsStringEmpty( value_name ))
    {
        TRACE("iface %p, enum_type_name %s, value_name %s -> FALSE.\n", iface,
                debugstr_hstring(enum_type_name), debugstr_hstring(value_name));
        *value = FALSE;
        return S_OK;
    }

    enum_str = WindowsGetStringRawBuffer( enum_type_name, NULL );
    val_str = WindowsGetStringRawBuffer( value_name, NULL );

    for (i = 0; i < ARRAY_SIZE(known_enums); ++i)
    {
        if (!wcscmp( enum_str, known_enums[i].type_name ))
        {
            *value = FALSE;
            for (j = 0; j < known_enums[i].value_count; ++j)
            {
                if (!wcscmp( val_str, known_enums[i].values[j] ))
                {
                    *value = TRUE;
                    break;
                }
            }
            TRACE("iface %p, enum_type_name %s, value_name %s -> %u.\n", iface,
                    debugstr_hstring(enum_type_name), debugstr_hstring(value_name), *value);
            return S_OK;
        }
    }

    if (wcschr( val_str, '.' ))
    {
        TRACE("iface %p, enum_type_name %s, value_name %s -> FALSE.\n", iface,
                debugstr_hstring(enum_type_name), debugstr_hstring(value_name));
        *value = FALSE;
        return S_OK;
    }

    FIXME("iface %p, enum_type_name %s, value_name %s, value %p stub!\n", iface,
            debugstr_hstring(enum_type_name), debugstr_hstring(value_name), value);

    *value = TRUE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE api_information_statics_IsApiContractPresentByMajor(
        IApiInformationStatics *iface, HSTRING contract_name, UINT16 major_version, BOOLEAN *value)
{
    TRACE("iface %p, contract_name %s, major_version %u, value %p.\n", iface,
            debugstr_hstring(contract_name), major_version, value);

    if (!contract_name || !value)
        return E_INVALIDARG;

    *value = is_api_contract_present( contract_name, major_version );
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE api_information_statics_IsApiContractPresentByMajorAndMinor(
        IApiInformationStatics *iface, HSTRING contract_name, UINT16 major_version,
        UINT16 minor_version, BOOLEAN *value)
{
    TRACE("iface %p, contract_name %s, major_version %u, minor_version %u, value %p\n", iface,
            debugstr_hstring(contract_name), major_version, minor_version, value);

    if (!contract_name || !value)
        return E_INVALIDARG;

    *value = is_api_contract_present( contract_name, major_version );
    return S_OK;
}

static const struct IApiInformationStaticsVtbl api_information_statics_vtbl =
{
    api_information_statics_QueryInterface,
    api_information_statics_AddRef,
    api_information_statics_Release,
    /* IInspectable methods */
    api_information_statics_GetIids,
    api_information_statics_GetRuntimeClassName,
    api_information_statics_GetTrustLevel,
    /* IApiInformationStatics methods */
    api_information_statics_IsTypePresent,
    api_information_statics_IsMethodPresent,
    api_information_statics_IsMethodPresentWithArity,
    api_information_statics_IsEventPresent,
    api_information_statics_IsPropertyPresent,
    api_information_statics_IsReadOnlyPropertyPresent,
    api_information_statics_IsWriteablePropertyPresent,
    api_information_statics_IsEnumNamedValuePresent,
    api_information_statics_IsApiContractPresentByMajor,
    api_information_statics_IsApiContractPresentByMajorAndMinor
};

static struct api_information_statics api_information_statics =
{
    {&api_information_statics_factory_vtbl},
    {&api_information_statics_vtbl},
    1
};


HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID riid, void **out)
{
    FIXME("clsid %s, riid %s, out %p stub!\n", debugstr_guid(clsid), debugstr_guid(riid), out);
    return CLASS_E_CLASSNOTAVAILABLE;
}

HRESULT WINAPI DllGetActivationFactory(HSTRING classid, IActivationFactory **factory)
{
    const WCHAR *buffer = WindowsGetStringRawBuffer(classid, NULL);

    TRACE("classid %s, factory %p.\n", debugstr_hstring(classid), factory);

    *factory = NULL;

    if (!wcscmp(buffer, L"Windows.Foundation.Metadata.ApiInformation"))
        IActivationFactory_AddRef((*factory = &api_information_statics.IActivationFactory_iface));
    if (!wcscmp(buffer, L"Windows.Foundation.PropertyValue"))
        IActivationFactory_AddRef((*factory = property_value_statics_factory));
    if (!wcscmp(buffer, L"Windows.Foundation.Collections.PropertySet") ||
        !wcscmp(buffer, L"Windows.Foundation.Collections.ValueSet"))
        IActivationFactory_AddRef((*factory = property_set_factory));
    if (!wcscmp(buffer, L"Windows.Foundation.Collections.StringMap"))
        IActivationFactory_AddRef((*factory = string_map_factory));
    if (!wcscmp(buffer, L"Windows.Storage.Streams.Buffer"))
        IActivationFactory_AddRef((*factory = buffer_activation_factory));
    if (!wcscmp(buffer, L"Windows.Storage.Streams.DataWriter"))
        IActivationFactory_AddRef((*factory = data_writer_activation_factory));
    if (!wcscmp(buffer, L"Windows.Foundation.Uri"))
        IActivationFactory_AddRef((*factory = uri_activation_factory));
    if (!wcscmp(buffer, L"Windows.Foundation.WwwFormUrlDecoder"))
        IActivationFactory_AddRef((*factory = www_form_url_decoder_factory));
    if (!*factory && SUCCEEDED(diagnostics_get_activation_factory( buffer, factory )))
        return S_OK;

    if (*factory) return S_OK;
    return E_NOINTERFACE;
}

