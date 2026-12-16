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

#include "private.h"
#include "ntstatus.h"
#include "weakreference.h"
#include "winternl.h"
#include "pathcch.h"

WINE_DEFAULT_DEBUG_CHANNEL(wintypes);

static const struct IActivationFactoryVtbl property_value_statics_factory_vtbl;
static const struct IPropertyValueStaticsVtbl property_value_statics_vtbl;

struct property_value_statics
{
    IActivationFactory IActivationFactory_iface;
    IPropertyValueStatics IPropertyValueStatics_iface;
    LONG ref;
    struct com_interface_entry *iids_cache; /* stable GetIids pair array, see factory_GetIids */
    ULONG iids_count;
};

static inline struct property_value_statics *impl_pvs_from_IActivationFactory(IActivationFactory *iface)
{
    return CONTAINING_RECORD(iface, struct property_value_statics, IActivationFactory_iface);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_factory_QueryInterface(IActivationFactory *iface, REFIID iid,
        void **out)
{
    struct property_value_statics *impl = impl_pvs_from_IActivationFactory(iface);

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

    if (IsEqualGUID(iid, &IID_IPropertyValueStatics))
    {
        IUnknown_AddRef(iface);
        *out = &impl->IPropertyValueStatics_iface;
        return S_OK;
    }

    WARN("%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid(iid));
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE property_value_statics_factory_AddRef(IActivationFactory *iface)
{
    struct property_value_statics *impl = impl_pvs_from_IActivationFactory(iface);
    ULONG ref = InterlockedIncrement(&impl->ref);
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static ULONG STDMETHODCALLTYPE property_value_statics_factory_Release(IActivationFactory *iface)
{
    struct property_value_statics *impl = impl_pvs_from_IActivationFactory(iface);
    ULONG ref = InterlockedDecrement(&impl->ref);
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static HRESULT STDMETHODCALLTYPE property_value_statics_factory_GetIids(IActivationFactory *iface, ULONG *iid_count,
        IID **iids)
{
    /* Pair-array contract, cached per singleton; see
     * api_information_statics_factory_GetIids. */
    struct property_value_statics *impl = impl_pvs_from_IActivationFactory(iface);
    TRACE("iface %p, iid_count %p, iids %p.\n", iface, iid_count, iids);

    if (iid_count) *iid_count = 2; /* filled on the (NULL, NULL) probe itself */
    if (!impl->iids_cache)
    {
        struct com_interface_entry entries[] =
        {
            { (void **)&property_value_statics_factory_vtbl, (IID *)&IID_IActivationFactory },
            { (void **)&property_value_statics_vtbl, (IID *)&IID_IPropertyValueStatics },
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

static HRESULT STDMETHODCALLTYPE property_value_statics_factory_GetRuntimeClassName(IActivationFactory *iface,
        HSTRING *class_name)
{
    static const WCHAR name[] = L"Windows.Foundation.PropertyValue";

    return WindowsCreateString(name, ARRAY_SIZE(name) - 1, class_name);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_factory_GetTrustLevel(IActivationFactory *iface,
        TrustLevel *trust_level)
{
    *trust_level = FullTrust;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE property_value_statics_factory_ActivateInstance(IActivationFactory *iface,
        IInspectable **instance)
{
    FIXME("iface %p, instance %p stub!\n", iface, instance);
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl property_value_statics_factory_vtbl =
{
    property_value_statics_factory_QueryInterface,
    property_value_statics_factory_AddRef,
    property_value_statics_factory_Release,
    /* IInspectable methods */
    property_value_statics_factory_GetIids,
    property_value_statics_factory_GetRuntimeClassName,
    property_value_statics_factory_GetTrustLevel,
    /* IActivationFactory methods */
    property_value_statics_factory_ActivateInstance,
};

struct iref_uint16_vtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *iface, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(void *iface);
    ULONG (STDMETHODCALLTYPE *Release)(void *iface);
    HRESULT (STDMETHODCALLTYPE *GetIids)(void *iface, ULONG *iid_count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(void *iface, HSTRING *class_name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(void *iface, TrustLevel *trust_level);
    HRESULT (STDMETHODCALLTYPE *get_Value)(void *iface, UINT16 *value);
};

struct iref_char16_vtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *iface, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(void *iface);
    ULONG (STDMETHODCALLTYPE *Release)(void *iface);
    HRESULT (STDMETHODCALLTYPE *GetIids)(void *iface, ULONG *iid_count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(void *iface, HSTRING *class_name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(void *iface, TrustLevel *trust_level);
    HRESULT (STDMETHODCALLTYPE *get_Value)(void *iface, WCHAR *value);
};

struct iref_array_vtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *iface, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(void *iface);
    ULONG (STDMETHODCALLTYPE *Release)(void *iface);
    HRESULT (STDMETHODCALLTYPE *GetIids)(void *iface, ULONG *iid_count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(void *iface, HSTRING *class_name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(void *iface, TrustLevel *trust_level);
    HRESULT (STDMETHODCALLTYPE *get_Value)(void *iface, UINT32 *value_size, void **value);
};

struct iref_uint16_iface { const struct iref_uint16_vtbl *lpVtbl; };
struct iref_char16_iface { const struct iref_char16_vtbl *lpVtbl; };
struct iref_array_iface { const struct iref_array_vtbl *lpVtbl; };

struct property_value;

struct property_value_weakref
{
    IWeakReference IWeakReference_iface;
    LONG ref;
    struct property_value *obj;
};

struct property_value
{
    IPropertyValue IPropertyValue_iface;
    IWeakReferenceSource IWeakReferenceSource_iface;
    union
    {
        IReference_BYTE byte_iface;
        IReference_INT16 int16_iface;
        struct iref_uint16_iface uint16_iface;
        IReference_INT32 int32_iface;
        IReference_UINT32 uint32_iface;
        IReference_INT64 int64_iface;
        IReference_UINT64 uint64_iface;
        IReference_boolean boolean_iface;
        IReference_FLOAT float_iface;
        IReference_DOUBLE double_iface;
        struct iref_char16_iface char16_iface;
        IReference_DateTime datetime_iface;
        IReference_TimeSpan timespan_iface;
        IReference_GUID guid_iface;
        IReference_Point point_iface;
        IReference_Size size_iface;
        IReference_Rect rect_iface;
        IReference_HSTRING hstring_iface;
        struct iref_array_iface array_iface;
    } irefs;
    PropertyType type;
    unsigned int value_size;
    void *value;
    struct property_value_weakref *weakref;
    IUnknown *ftm;
    LONG ref;
};

static inline struct property_value *impl_from_IPropertyValue(IPropertyValue *iface)
{
    return CONTAINING_RECORD(iface, struct property_value, IPropertyValue_iface);
}

static inline struct property_value *impl_from_IInspectable(IInspectable *iface)
{
    return CONTAINING_RECORD(iface, struct property_value, IPropertyValue_iface);
}

#define property_value_get_primitive(type) _property_value_get_primitive(iface, type, value, sizeof(*value))
static HRESULT _property_value_get_primitive(IPropertyValue *iface, PropertyType type, void *value, size_t size)
{
    struct property_value *impl = impl_from_IPropertyValue(iface);

    if (!value)
        return E_POINTER;

    if (impl->type != type)
        return TYPE_E_TYPEMISMATCH;

    memcpy(value, impl->value, size);
    return S_OK;
}

#define property_value_get_primitive_array(type) _property_value_get_primitive_array(iface, type, value_size, (void **)value)
static HRESULT _property_value_get_primitive_array(IPropertyValue *iface, PropertyType type, unsigned int *value_size, void **value)
{
    struct property_value *impl = impl_from_IPropertyValue(iface);

    if (!value_size || !value)
        return E_POINTER;

    if (impl->type != type)
        return TYPE_E_TYPEMISMATCH;

    *value_size = impl->value_size;
    *value = impl->value;
    return S_OK;
}

/*
 * The Single/Double IReference vtables are chosen dynamically in the QueryInterface below, so they
 * have to be visible there.  Keep them file-local, like every other vtable in this file.
 */
static const struct IReference_FLOATVtbl iref_float_vtbl;
static const struct IReference_DOUBLEVtbl iref_double_vtbl;
static const struct iref_uint16_vtbl iref_uint16_vtbl;
static const struct iref_char16_vtbl iref_char16_vtbl;
static const struct iref_array_vtbl iref_array_vtbl;

static CRITICAL_SECTION pv_weakref_cs;
static RTL_RUN_ONCE pv_weakref_cs_once = RTL_RUN_ONCE_INIT;

static DWORD WINAPI pv_weakref_cs_init(PRTL_RUN_ONCE once, PVOID param, PVOID *context)
{
    RtlInitializeCriticalSection(&pv_weakref_cs);
    return STATUS_SUCCESS;
}

static void pv_weakref_lock(void)
{
    RtlRunOnceExecuteOnce(&pv_weakref_cs_once, pv_weakref_cs_init, NULL, NULL);
    EnterCriticalSection(&pv_weakref_cs);
}

static void pv_weakref_unlock(void)
{
    LeaveCriticalSection(&pv_weakref_cs);
}

static inline struct property_value_weakref *impl_from_IWeakReference(IWeakReference *iface)
{
    return CONTAINING_RECORD(iface, struct property_value_weakref, IWeakReference_iface);
}

static HRESULT STDMETHODCALLTYPE pv_weakref_QueryInterface(IWeakReference *iface, REFIID iid, void **out)
{
    if (!out) return E_POINTER;
    if (IsEqualIID(iid, &IID_IUnknown) || IsEqualIID(iid, &IID_IWeakReference))
    {
        IWeakReference_AddRef(iface);
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE pv_weakref_AddRef(IWeakReference *iface)
{
    struct property_value_weakref *impl = impl_from_IWeakReference(iface);
    return InterlockedIncrement(&impl->ref);
}

static ULONG STDMETHODCALLTYPE pv_weakref_Release(IWeakReference *iface)
{
    struct property_value_weakref *impl = impl_from_IWeakReference(iface);
    ULONG ref = InterlockedDecrement(&impl->ref);
    if (!ref)
    {
        pv_weakref_lock();
        if (impl->obj) impl->obj->weakref = NULL;
        pv_weakref_unlock();
        free(impl);
    }
    return ref;
}

static HRESULT STDMETHODCALLTYPE pv_weakref_Resolve(IWeakReference *iface, REFIID riid, IInspectable **out)
{
    struct property_value_weakref *impl = impl_from_IWeakReference(iface);
    struct property_value *obj = NULL;
    HRESULT hr = S_OK;

    if (!out) return E_POINTER;
    *out = NULL;

    pv_weakref_lock();
    if (impl->obj)
    {
        LONG cur = impl->obj->ref;
        while (cur > 0)
        {
            LONG prev = InterlockedCompareExchange(&impl->obj->ref, cur + 1, cur);
            if (prev == cur)
            {
                obj = impl->obj;
                break;
            }
            cur = prev;
        }
    }
    pv_weakref_unlock();

    if (obj)
    {
        hr = IPropertyValue_QueryInterface(&obj->IPropertyValue_iface, riid, (void **)out);
        IPropertyValue_Release(&obj->IPropertyValue_iface);
    }
    return hr;
}

static const struct IWeakReferenceVtbl pv_weakref_vtbl =
{
    pv_weakref_QueryInterface,
    pv_weakref_AddRef,
    pv_weakref_Release,
    pv_weakref_Resolve,
};

static inline struct property_value *impl_from_IWeakReferenceSource(IWeakReferenceSource *iface)
{
    return CONTAINING_RECORD(iface, struct property_value, IWeakReferenceSource_iface);
}

static HRESULT STDMETHODCALLTYPE pv_weakref_source_QueryInterface(IWeakReferenceSource *iface, REFIID iid, void **out)
{
    struct property_value *impl = impl_from_IWeakReferenceSource(iface);
    return IPropertyValue_QueryInterface(&impl->IPropertyValue_iface, iid, out);
}

static ULONG STDMETHODCALLTYPE pv_weakref_source_AddRef(IWeakReferenceSource *iface)
{
    struct property_value *impl = impl_from_IWeakReferenceSource(iface);
    return IPropertyValue_AddRef(&impl->IPropertyValue_iface);
}

static ULONG STDMETHODCALLTYPE pv_weakref_source_Release(IWeakReferenceSource *iface)
{
    struct property_value *impl = impl_from_IWeakReferenceSource(iface);
    return IPropertyValue_Release(&impl->IPropertyValue_iface);
}

static HRESULT STDMETHODCALLTYPE pv_weakref_source_GetWeakReference(IWeakReferenceSource *iface, IWeakReference **weak_ref)
{
    struct property_value *impl = impl_from_IWeakReferenceSource(iface);
    struct property_value_weakref *wr;

    if (!weak_ref) return E_POINTER;

    pv_weakref_lock();
    if (!impl->weakref)
    {
        wr = calloc(1, sizeof(*wr));
        if (!wr)
        {
            pv_weakref_unlock();
            *weak_ref = NULL;
            return E_OUTOFMEMORY;
        }
        wr->IWeakReference_iface.lpVtbl = &pv_weakref_vtbl;
        wr->ref = 1;
        wr->obj = impl;
        impl->weakref = wr;
    }
    else
    {
        wr = impl->weakref;
        InterlockedIncrement(&wr->ref);
    }
    pv_weakref_unlock();

    *weak_ref = &wr->IWeakReference_iface;
    return S_OK;
}

static const struct IWeakReferenceSourceVtbl pv_weakref_source_vtbl =
{
    pv_weakref_source_QueryInterface,
    pv_weakref_source_AddRef,
    pv_weakref_source_Release,
    pv_weakref_source_GetWeakReference,
};

/* UUID5 pinterface IIDs for IReference<UInt16/Char16> and IReferenceArray<T> */
static const GUID IID_IReference_UINT16 =
    { 0x5ab7d2c3, 0x6b62, 0x5e71, { 0xa4, 0xb6, 0x2d, 0x49, 0xc4, 0xf2, 0x38, 0xfd } };
static const GUID IID_IReference_Char16 =
    { 0xfb393ef3, 0xbbac, 0x5bd5, { 0x91, 0x44, 0x84, 0xf2, 0x35, 0x76, 0xf4, 0x15 } };

static const struct
{
    PropertyType type;
    const GUID iid;
} iref_array_iids[] =
{
    { PropertyType_UInt8Array,       { 0x2af22683, 0x3734, 0x56d0, { 0xa6, 0x0e, 0x68, 0x8c, 0xc8, 0x5d, 0x16, 0x19 } } },
    { PropertyType_Int16Array,       { 0x912f8fd7, 0xadc0, 0x5d60, { 0xa8, 0x96, 0x7e, 0xd7, 0x60, 0x89, 0xcc, 0x5b } } },
    { PropertyType_UInt16Array,      { 0x6624a2dd, 0x83f7, 0x519c, { 0x9d, 0x55, 0xbb, 0x1f, 0x65, 0x60, 0x45, 0x6b } } },
    { PropertyType_Int32Array,       { 0xa6d080a5, 0xb087, 0x5bc2, { 0x9a, 0x9f, 0x5c, 0xd6, 0x87, 0xb4, 0xd1, 0xf7 } } },
    { PropertyType_UInt32Array,      { 0x97374b68, 0xeb87, 0x56cc, { 0xb1, 0x8e, 0x27, 0xef, 0x0f, 0x9c, 0xfc, 0x0c } } },
    { PropertyType_Int64Array,       { 0x6e333271, 0x2e2a, 0x5955, { 0x87, 0x90, 0x83, 0x6c, 0x76, 0xee, 0x53, 0xb6 } } },
    { PropertyType_UInt64Array,      { 0x38b60434, 0xd67c, 0x523e, { 0x9d, 0x0e, 0x24, 0xd6, 0x43, 0x41, 0x10, 0x73 } } },
    { PropertyType_SingleArray,      { 0x6ab1ea83, 0xcb41, 0x5f99, { 0x92, 0xcc, 0x23, 0xbd, 0x43, 0x36, 0xa1, 0xfb } } },
    { PropertyType_DoubleArray,      { 0xd301f253, 0xe0a3, 0x5d2b, { 0x9a, 0x41, 0xa4, 0xd6, 0x2b, 0xec, 0x46, 0x23 } } },
    { PropertyType_Char16Array,      { 0xa4095aab, 0xeb7d, 0x5782, { 0x8f, 0xad, 0x16, 0x09, 0xde, 0xa2, 0x49, 0xad } } },
    { PropertyType_BooleanArray,     { 0xe8e72666, 0x48cc, 0x593f, { 0xba, 0x85, 0x26, 0x63, 0x49, 0x69, 0x56, 0xe3 } } },
    { PropertyType_StringArray,      { 0x0385688e, 0xe3c7, 0x5c5e, { 0xa3, 0x89, 0x55, 0x24, 0xed, 0xe3, 0x49, 0xf1 } } },
    { PropertyType_InspectableArray, { 0x9cd7a84f, 0x0c80, 0x59c5, { 0xb4, 0x4e, 0x97, 0x78, 0x41, 0xbb, 0x43, 0xd9 } } },
    { PropertyType_GuidArray,        { 0xeecf9838, 0xc1c2, 0x5b4a, { 0x97, 0x6f, 0xce, 0xc2, 0x61, 0xae, 0x1d, 0x55 } } },
    { PropertyType_DateTimeArray,    { 0x1b8e9594, 0x588e, 0x5a07, { 0x9e, 0x65, 0x07, 0x31, 0xa4, 0xc9, 0xa2, 0xdb } } },
    { PropertyType_TimeSpanArray,    { 0xad73197d, 0x2cfa, 0x57a6, { 0x89, 0x93, 0x9f, 0xac, 0x40, 0xfe, 0xb7, 0x91 } } },
    { PropertyType_PointArray,       { 0x39313214, 0x5c7d, 0x599d, { 0xae, 0x5a, 0x17, 0xd9, 0xd6, 0x49, 0x22, 0x58 } } },
    { PropertyType_SizeArray,        { 0x3b40e9d4, 0xe0c3, 0x56f6, { 0xb8, 0x8b, 0xe5, 0x05, 0xeb, 0x73, 0x75, 0x7b } } },
    { PropertyType_RectArray,        { 0x8a444256, 0xd661, 0x5e9a, { 0xa7, 0x2b, 0xd8, 0xf1, 0xd7, 0x96, 0x2d, 0x0c } } },
};

/*
 * Known foreign interfaces routinely probed on Windows.Foundation.PropertyValue
 * instances by WinUI 3, UWP XAML, CoreCLR ComWrappers, and Wine's XAML runtime
 * as runtime type checks.  PropertyValue never implements these interfaces on
 * Windows, so return E_NOINTERFACE explicitly via TRACE without FIXME spam.
 */
static const GUID IID_IReferenceTracker                = {0x11d3b13a, 0x180e, 0x4789, {0xa8, 0xbe, 0x77, 0x12, 0x88, 0x28, 0x93, 0xe6}};
static const GUID IID_IReferenceTrackerTarget          = {0x64bd43f8, 0xbfee, 0x4ec4, {0xb7, 0xeb, 0x29, 0x35, 0x15, 0x8d, 0xae, 0x21}};
static const GUID IID_IReferenceTrackerInternal        = {0x02dd3ad0, 0xb9de, 0x4b55, {0xa0, 0xc3, 0x50, 0x72, 0x35, 0xea, 0xe8, 0xea}}; /* DirectUI::IReferenceTrackerInternal */
static const GUID IID_CoreCLR_TaggedImpl               = {0x5c13e51c, 0x4f32, 0x4726, {0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0}}; /* CoreCLR ComWrappers IID_TaggedImpl */
static const GUID IID_IDependencyObject_WinUI          = {0xe7beaee7, 0x160e, 0x50f7, {0x87, 0x89, 0xd6, 0x34, 0x63, 0xf9, 0x79, 0xfa}}; /* Microsoft.UI.Xaml.IDependencyObject */
static const GUID IID_DirectUI_DependencyObject        = {0x0c881986, 0x86e1, 0x40b3, {0x96, 0x42, 0x9e, 0x50, 0x90, 0xa8, 0xa6, 0xb0}}; /* DirectUI::DependencyObject */
static const GUID IID_DirectUI_ExternalObjectReference = {0xdc678962, 0x0653, 0x4c92, {0x92, 0xcd, 0x95, 0x94, 0x3d, 0x59, 0x39, 0x00}}; /* DirectUI::ExternalObjectReference */
static const GUID IID_DirectUI_IExpressionBase         = {0x1f8cc8ba, 0x0cc5, 0x4799, {0xa5, 0x05, 0xf3, 0x58, 0xc9, 0x88, 0x6d, 0x12}}; /* DirectUI::IExpressionBase */
static const GUID IID_DirectUI_IWeakInspectable        = {0xa7a1f8c9, 0xddd1, 0x4541, {0xac, 0x57, 0x3f, 0x0d, 0xc0, 0x2f, 0x4b, 0x89}}; /* DirectUI::IWeakInspectable */
static const GUID IID_IFrameworkElement_WinUI          = {0xfe08f13d, 0xdc6a, 0x5495, {0xad, 0x44, 0xc2, 0xd8, 0xd2, 0x18, 0x63, 0xb0}}; /* Microsoft.UI.Xaml.IFrameworkElement */
static const GUID IID_IToolTip_WinUI                   = {0x67e93d74, 0x5e93, 0x59a1, {0x91, 0xbf, 0x41, 0x3e, 0xfb, 0xeb, 0x90, 0x4c}}; /* Microsoft.UI.Xaml.Controls.IToolTip */
static const GUID IID_IDataTemplateKey_WinUI           = {0x6e704a95, 0x4b2f, 0x5ba8, {0xad, 0xa5, 0x12, 0x61, 0xc8, 0x32, 0xba, 0xed}}; /* Microsoft.UI.Xaml.IDataTemplateKey */
static const GUID IID_ISelectorItem_WinUI              = {0x5772c4de, 0x60ea, 0x5492, {0x8c, 0x5e, 0xb3, 0x32, 0x3d, 0x5a, 0x3c, 0xa6}}; /* Microsoft.UI.Xaml.Controls.Primitives.ISelectorItem */
static const GUID IID_IReference_TypeName              = {0x3830ad99, 0xd8da, 0x53f3, {0x98, 0x9b, 0xfc, 0x92, 0xad, 0x22, 0x27, 0x78}}; /* IReference<Windows.UI.Xaml.Interop.TypeName> */
static const GUID IID_IReference_Visibility_WinUI      = {0x5cfe6772, 0x5d4b, 0x5f4b, {0xbd, 0xb4, 0xf7, 0x68, 0x86, 0x59, 0xff, 0xe4}}; /* IReference<Microsoft.UI.Xaml.Visibility> */
static const GUID IID_ICustomPropertyProvider          = {0x7c925755, 0x3e48, 0x42b4, {0x86, 0x77, 0x76, 0x37, 0x22, 0x67, 0x03, 0x3f}}; /* Windows.UI.Xaml.Data.ICustomPropertyProvider */
static const GUID IID_UWP_ELEM_SELF                    = {0x7a1b2c3d, 0x4e5f, 0x4678, {0x9a, 0xbc, 0xde, 0xf0, 0x12, 0x34, 0x56, 0x79}}; /* Wine internal windows.ui.xaml element probe */

static BOOL property_value_is_known_negative_iid(REFIID riid)
{
    static const GUID *const negative_iids[] =
    {
        &IID_IReferenceTracker,
        &IID_IReferenceTrackerTarget,
        &IID_IReferenceTrackerInternal,
        &IID_CoreCLR_TaggedImpl,
        &IID_IDependencyObject_WinUI,
        &IID_DirectUI_DependencyObject,
        &IID_DirectUI_ExternalObjectReference,
        &IID_DirectUI_IExpressionBase,
        &IID_DirectUI_IWeakInspectable,
        &IID_IFrameworkElement_WinUI,
        &IID_IToolTip_WinUI,
        &IID_IDataTemplateKey_WinUI,
        &IID_ISelectorItem_WinUI,
        &IID_IReference_TypeName,
        &IID_IReference_Visibility_WinUI,
        &IID_ICustomPropertyProvider,
        &IID_UWP_ELEM_SELF,
        &IID_IUriRuntimeClass,
        &IID_IStringable,
        /* Built-in IReference<T> IIDs when queried against a mismatched PropertyType */
        &IID_IReference_BYTE,
        &IID_IReference_INT16,
        &IID_IReference_UINT16,
        &IID_IReference_INT32,
        &IID_IReference_UINT32,
        &IID_IReference_INT64,
        &IID_IReference_UINT64,
        &IID_IReference_boolean,
        &IID_IReference_FLOAT,
        &IID_IReference_DOUBLE,
        &IID_IReference_Char16,
        &IID_IReference_DateTime,
        &IID_IReference_TimeSpan,
        &IID_IReference_GUID,
        &IID_IReference_Point,
        &IID_IReference_Size,
        &IID_IReference_Rect,
        &IID_IReference_HSTRING,
    };
    unsigned int i;

    for (i = 0; i < ARRAY_SIZE(negative_iids); i++)
        if (IsEqualIID(riid, negative_iids[i])) return TRUE;
    for (i = 0; i < ARRAY_SIZE(iref_array_iids); i++)
        if (IsEqualIID(riid, &iref_array_iids[i].iid)) return TRUE;
    return FALSE;
}

static HRESULT property_value_query_ftm(struct property_value *impl, REFIID riid, void **out)
{
    IUnknown *ftm = impl->ftm;

    if (!ftm)
    {
        IUnknown *created = NULL;
        HRESULT hr = CoCreateFreeThreadedMarshaler((IUnknown *)&impl->IPropertyValue_iface, &created);
        if (FAILED(hr))
        {
            *out = NULL;
            return hr;
        }
        ftm = InterlockedCompareExchangePointer((void **)&impl->ftm, created, NULL);
        if (ftm)
            IUnknown_Release(created);
        else
            ftm = created;
    }
    return IUnknown_QueryInterface(ftm, riid, out);
}

static HRESULT STDMETHODCALLTYPE property_value_QueryInterface(IPropertyValue *iface, REFIID riid, void **out)
{
    struct property_value *impl = impl_from_IPropertyValue(iface);

    TRACE("%p, %s, %p\n", impl, debugstr_guid(riid), out);

    if (!out) return E_POINTER;

    if (IsEqualIID(riid, &IID_IUnknown)
        || IsEqualIID(riid, &IID_IInspectable)
        || IsEqualIID(riid, &IID_IAgileObject)
        || IsEqualIID(riid, &IID_IPropertyValue))
    {
        IPropertyValue_AddRef(iface);
        *out = &impl->IPropertyValue_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IMarshal))
    {
        return property_value_query_ftm(impl, riid, out);
    }
    else if (IsEqualIID(riid, &IID_IWeakReferenceSource))
    {
        IPropertyValue_AddRef(iface);
        *out = &impl->IWeakReferenceSource_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_BYTE) && impl->type == PropertyType_UInt8)
    {
        IReference_BYTE_AddRef(&impl->irefs.byte_iface);
        *out = &impl->irefs.byte_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_INT16) && impl->type == PropertyType_Int16)
    {
        IReference_INT16_AddRef(&impl->irefs.int16_iface);
        *out = &impl->irefs.int16_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_INT32) && impl->type == PropertyType_Int32)
    {
        IReference_INT32_AddRef(&impl->irefs.int32_iface);
        *out = &impl->irefs.int32_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_UINT32) && impl->type == PropertyType_UInt32)
    {
        IReference_UINT32_AddRef(&impl->irefs.uint32_iface);
        *out = &impl->irefs.uint32_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_INT64) && impl->type == PropertyType_Int64)
    {
        IReference_INT64_AddRef(&impl->irefs.int64_iface);
        *out = &impl->irefs.int64_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_UINT64) && impl->type == PropertyType_UInt64)
    {
        IReference_UINT64_AddRef(&impl->irefs.uint64_iface);
        *out = &impl->irefs.uint64_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_boolean) && impl->type == PropertyType_Boolean)
    {
        IReference_boolean_AddRef(&impl->irefs.boolean_iface);
        *out = &impl->irefs.boolean_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_FLOAT) && (impl->type == PropertyType_Single || impl->type == PropertyType_Double))
    {
        impl->irefs.float_iface.lpVtbl = (void *)&iref_float_vtbl;
        IReference_FLOAT_AddRef(&impl->irefs.float_iface);
        *out = &impl->irefs.float_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_DOUBLE) && (impl->type == PropertyType_Double || impl->type == PropertyType_Single))
    {
        impl->irefs.double_iface.lpVtbl = (void *)&iref_double_vtbl;
        IReference_DOUBLE_AddRef(&impl->irefs.double_iface);
        *out = &impl->irefs.double_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_DateTime) && impl->type == PropertyType_DateTime)
    {
        IReference_DateTime_AddRef(&impl->irefs.datetime_iface);
        *out = &impl->irefs.datetime_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_TimeSpan) && impl->type == PropertyType_TimeSpan)
    {
        IReference_TimeSpan_AddRef(&impl->irefs.timespan_iface);
        *out = &impl->irefs.timespan_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_GUID) && impl->type == PropertyType_Guid)
    {
        IReference_GUID_AddRef(&impl->irefs.guid_iface);
        *out = &impl->irefs.guid_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_Point) && impl->type == PropertyType_Point)
    {
        IReference_Point_AddRef(&impl->irefs.point_iface);
        *out = &impl->irefs.point_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_Size) && impl->type == PropertyType_Size)
    {
        IReference_Size_AddRef(&impl->irefs.size_iface);
        *out = &impl->irefs.size_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_Rect) && impl->type == PropertyType_Rect)
    {
        IReference_Rect_AddRef(&impl->irefs.rect_iface);
        *out = &impl->irefs.rect_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_HSTRING) && impl->type == PropertyType_String)
    {
        IReference_HSTRING_AddRef(&impl->irefs.hstring_iface);
        *out = &impl->irefs.hstring_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_UINT16) && impl->type == PropertyType_UInt16)
    {
        IPropertyValue_AddRef(iface);
        *out = &impl->irefs.uint16_iface;
        return S_OK;
    }
    else if (IsEqualIID(riid, &IID_IReference_Char16) && impl->type == PropertyType_Char16)
    {
        IPropertyValue_AddRef(iface);
        *out = &impl->irefs.char16_iface;
        return S_OK;
    }
    else if (impl->type >= PropertyType_UInt8Array && impl->type <= PropertyType_RectArray)
    {
        unsigned int i;
        for (i = 0; i < ARRAY_SIZE(iref_array_iids); i++)
        {
            if (iref_array_iids[i].type == impl->type && IsEqualIID(riid, &iref_array_iids[i].iid))
            {
                IPropertyValue_AddRef(iface);
                *out = &impl->irefs.array_iface;
                return S_OK;
            }
        }
    }

    {
        HRESULT hr = winrt_tracker_face_qi( iface, riid, out );
        if (hr != E_NOINTERFACE) return hr;
    }

    if (property_value_is_known_negative_iid(riid))
    {
        TRACE("PropertyValue (type %d) does not implement %s, returning E_NOINTERFACE.\n",
              impl->type, debugstr_guid(riid));
        *out = NULL;
        return E_NOINTERFACE;
    }

    FIXME("%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid(riid));
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE property_value_AddRef(IPropertyValue *iface)
{
    struct property_value *impl = impl_from_IPropertyValue(iface);
    ULONG refcount = InterlockedIncrement(&impl->ref);

    TRACE("%p, refcount %lu.\n", iface, refcount);

    return refcount;
}

static ULONG STDMETHODCALLTYPE property_value_Release(IPropertyValue *iface)
{
    struct property_value *impl = impl_from_IPropertyValue(iface);
    ULONG refcount = InterlockedDecrement(&impl->ref);

    TRACE("%p, refcount %lu.\n", iface, refcount);

    if (!refcount)
    {
        pv_weakref_lock();
        if (impl->weakref)
        {
            impl->weakref->obj = NULL;
            impl->weakref = NULL;
        }
        pv_weakref_unlock();

        if (impl->value)
        {
            if (impl->type == PropertyType_String)
            {
                WindowsDeleteString(*(HSTRING *)impl->value);
            }
            else if (impl->type == PropertyType_StringArray)
            {
                HSTRING *string_array = impl->value;
                unsigned int i;

                for (i = 0; i < impl->value_size; i++)
                    WindowsDeleteString(string_array[i]);
            }
            else if (impl->type == PropertyType_InspectableArray)
            {
                IInspectable **insp_array = impl->value;
                unsigned int i;

                for (i = 0; i < impl->value_size; i++)
                    if (insp_array[i]) IInspectable_Release(insp_array[i]);
            }
            free(impl->value);
        }
        if (impl->ftm)
            IUnknown_Release(impl->ftm);
        free(impl);
    }

    return refcount;
}

static HRESULT STDMETHODCALLTYPE property_value_GetIids(IPropertyValue *iface, ULONG *iid_count, IID **iids)
{
    IID *array;
    if (iid_count) *iid_count = 2;
    if (!iids) return S_OK;
    array = CoTaskMemAlloc(sizeof(IID) * 2);
    if (!array) return E_OUTOFMEMORY;
    array[0] = IID_IInspectable;
    array[1] = IID_IPropertyValue;
    *iids = array;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE property_value_GetRuntimeClassName(IPropertyValue *iface, HSTRING *class_name)
{
    struct property_value *impl = impl_from_IPropertyValue(iface);
    const WCHAR *name;

    TRACE("iface %p, class_name %p, type %d.\n", iface, class_name, impl->type);
    if (!class_name) return E_POINTER;

    switch (impl->type)
    {
    case PropertyType_Double:
        name = L"Windows.Foundation.IReference`1<Double>";
        break;
    case PropertyType_Single:
        name = L"Windows.Foundation.IReference`1<Single>";
        break;
    case PropertyType_Boolean:
        name = L"Windows.Foundation.IReference`1<Boolean>";
        break;
    case PropertyType_Int32:
        name = L"Windows.Foundation.IReference`1<Int32>";
        break;
    case PropertyType_UInt32:
        name = L"Windows.Foundation.IReference`1<UInt32>";
        break;
    case PropertyType_Int64:
        name = L"Windows.Foundation.IReference`1<Int64>";
        break;
    case PropertyType_UInt64:
        name = L"Windows.Foundation.IReference`1<UInt64>";
        break;
    case PropertyType_Int16:
        name = L"Windows.Foundation.IReference`1<Int16>";
        break;
    case PropertyType_UInt16:
        name = L"Windows.Foundation.IReference`1<UInt16>";
        break;
    case PropertyType_UInt8:
        name = L"Windows.Foundation.IReference`1<UInt8>";
        break;
    case PropertyType_Char16:
        name = L"Windows.Foundation.IReference`1<Char16>";
        break;
    case PropertyType_String:
        name = L"Windows.Foundation.IReference`1<String>";
        break;
    case PropertyType_Guid:
        name = L"Windows.Foundation.IReference`1<Guid>";
        break;
    case PropertyType_DateTime:
        name = L"Windows.Foundation.IReference`1<Windows.Foundation.DateTime>";
        break;
    case PropertyType_TimeSpan:
        name = L"Windows.Foundation.IReference`1<Windows.Foundation.TimeSpan>";
        break;
    case PropertyType_Point:
        name = L"Windows.Foundation.IReference`1<Windows.Foundation.Point>";
        break;
    case PropertyType_Size:
        name = L"Windows.Foundation.IReference`1<Windows.Foundation.Size>";
        break;
    case PropertyType_Rect:
        name = L"Windows.Foundation.IReference`1<Windows.Foundation.Rect>";
        break;
    case PropertyType_UInt8Array:
        name = L"Windows.Foundation.IReferenceArray`1<UInt8>";
        break;
    case PropertyType_Int16Array:
        name = L"Windows.Foundation.IReferenceArray`1<Int16>";
        break;
    case PropertyType_UInt16Array:
        name = L"Windows.Foundation.IReferenceArray`1<UInt16>";
        break;
    case PropertyType_Int32Array:
        name = L"Windows.Foundation.IReferenceArray`1<Int32>";
        break;
    case PropertyType_UInt32Array:
        name = L"Windows.Foundation.IReferenceArray`1<UInt32>";
        break;
    case PropertyType_Int64Array:
        name = L"Windows.Foundation.IReferenceArray`1<Int64>";
        break;
    case PropertyType_UInt64Array:
        name = L"Windows.Foundation.IReferenceArray`1<UInt64>";
        break;
    case PropertyType_SingleArray:
        name = L"Windows.Foundation.IReferenceArray`1<Single>";
        break;
    case PropertyType_DoubleArray:
        name = L"Windows.Foundation.IReferenceArray`1<Double>";
        break;
    case PropertyType_Char16Array:
        name = L"Windows.Foundation.IReferenceArray`1<Char16>";
        break;
    case PropertyType_BooleanArray:
        name = L"Windows.Foundation.IReferenceArray`1<Boolean>";
        break;
    case PropertyType_StringArray:
        name = L"Windows.Foundation.IReferenceArray`1<String>";
        break;
    case PropertyType_InspectableArray:
        name = L"Windows.Foundation.IReferenceArray`1<Object>";
        break;
    case PropertyType_GuidArray:
        name = L"Windows.Foundation.IReferenceArray`1<Guid>";
        break;
    case PropertyType_DateTimeArray:
        name = L"Windows.Foundation.IReferenceArray`1<Windows.Foundation.DateTime>";
        break;
    case PropertyType_TimeSpanArray:
        name = L"Windows.Foundation.IReferenceArray`1<Windows.Foundation.TimeSpan>";
        break;
    case PropertyType_PointArray:
        name = L"Windows.Foundation.IReferenceArray`1<Windows.Foundation.Point>";
        break;
    case PropertyType_SizeArray:
        name = L"Windows.Foundation.IReferenceArray`1<Windows.Foundation.Size>";
        break;
    case PropertyType_RectArray:
        name = L"Windows.Foundation.IReferenceArray`1<Windows.Foundation.Rect>";
        break;
    default:
        name = RuntimeClass_Windows_Foundation_PropertyValue;
        break;
    }

    return WindowsCreateString(name, wcslen(name), class_name);
}

static HRESULT STDMETHODCALLTYPE property_value_GetTrustLevel(IPropertyValue *iface, TrustLevel *trust_level)
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE property_value_get_Type(IPropertyValue *iface, enum PropertyType *type)
{
    struct property_value *impl = impl_from_IPropertyValue(iface);

    TRACE("iface %p, type %p.\n", iface, type);

    if (!type)
        return E_POINTER;

    *type = impl->type;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE property_value_get_IsNumericScalar(IPropertyValue *iface, boolean *value)
{
    TRACE("iface %p, value %p.\n", iface, value);

    *value = FALSE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE property_value_GetUInt8(IPropertyValue *iface, BYTE *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_UInt8);
}

static HRESULT STDMETHODCALLTYPE property_value_GetInt16(IPropertyValue *iface, INT16 *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_Int16);
}

static HRESULT STDMETHODCALLTYPE property_value_GetUInt16(IPropertyValue *iface, UINT16 *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_UInt16);
}

static HRESULT STDMETHODCALLTYPE property_value_GetInt32(IPropertyValue *iface, INT32 *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_Int32);
}

static HRESULT STDMETHODCALLTYPE property_value_GetUInt32(IPropertyValue *iface, UINT32 *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_UInt32);
}

static HRESULT STDMETHODCALLTYPE property_value_GetInt64(IPropertyValue *iface, INT64 *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_Int64);
}

static HRESULT STDMETHODCALLTYPE property_value_GetUInt64(IPropertyValue *iface, UINT64 *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_UInt64);
}

static HRESULT STDMETHODCALLTYPE property_value_GetSingle(IPropertyValue *iface, FLOAT *value)
{
    struct property_value *impl = impl_from_IPropertyValue(iface);
    TRACE("iface %p, value %p.\n", iface, value);
    if (!value) return E_POINTER;
    if (impl->type == PropertyType_Single)
    {
        *value = *(FLOAT *)impl->value;
        return S_OK;
    }
    if (impl->type == PropertyType_Double)
    {
        *value = (FLOAT)*(DOUBLE *)impl->value;
        return S_OK;
    }
    if (impl->type == PropertyType_Int32)
    {
        *value = (FLOAT)*(INT32 *)impl->value;
        return S_OK;
    }
    if (impl->type == PropertyType_UInt32)
    {
        *value = (FLOAT)*(UINT32 *)impl->value;
        return S_OK;
    }
    return property_value_get_primitive(PropertyType_Single);
}

static HRESULT STDMETHODCALLTYPE property_value_GetDouble(IPropertyValue *iface, DOUBLE *value)
{
    struct property_value *impl = impl_from_IPropertyValue(iface);
    TRACE("iface %p, value %p.\n", iface, value);
    if (!value) return E_POINTER;
    if (impl->type == PropertyType_Double)
    {
        *value = *(DOUBLE *)impl->value;
        return S_OK;
    }
    if (impl->type == PropertyType_Single)
    {
        *value = (DOUBLE)*(FLOAT *)impl->value;
        return S_OK;
    }
    if (impl->type == PropertyType_Int32)
    {
        *value = (DOUBLE)*(INT32 *)impl->value;
        return S_OK;
    }
    if (impl->type == PropertyType_UInt32)
    {
        *value = (DOUBLE)*(UINT32 *)impl->value;
        return S_OK;
    }
    return property_value_get_primitive(PropertyType_Double);
}

static HRESULT STDMETHODCALLTYPE property_value_GetChar16(IPropertyValue *iface, WCHAR *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_Char16);
}

static HRESULT STDMETHODCALLTYPE property_value_GetBoolean(IPropertyValue *iface, boolean *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_Boolean);
}

static HRESULT STDMETHODCALLTYPE property_value_GetString(IPropertyValue *iface, HSTRING *value)
{
    HRESULT hr;

    TRACE("iface %p, value %p.\n", iface, value);

    hr = property_value_get_primitive(PropertyType_String);
    if (SUCCEEDED(hr))
        WindowsDuplicateString(*value, value);
    return hr;
}

static HRESULT STDMETHODCALLTYPE property_value_GetGuid(IPropertyValue *iface, GUID *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_Guid);
}

static HRESULT STDMETHODCALLTYPE property_value_GetDateTime(IPropertyValue *iface,
                                                            struct DateTime *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_DateTime);
}

static HRESULT STDMETHODCALLTYPE property_value_GetTimeSpan(IPropertyValue *iface, struct TimeSpan *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_TimeSpan);
}

static HRESULT STDMETHODCALLTYPE property_value_GetPoint(IPropertyValue *iface, struct Point *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_Point);
}

static HRESULT STDMETHODCALLTYPE property_value_GetSize(IPropertyValue *iface, struct Size *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_Size);
}

static HRESULT STDMETHODCALLTYPE property_value_GetRect(IPropertyValue *iface, struct Rect *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return property_value_get_primitive(PropertyType_Rect);
}

static HRESULT STDMETHODCALLTYPE property_value_GetUInt8Array(IPropertyValue *iface, UINT32 *value_size, BYTE **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_UInt8Array);
}

static HRESULT STDMETHODCALLTYPE property_value_GetInt16Array(IPropertyValue *iface, UINT32 *value_size, INT16 **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_Int16Array);
}

static HRESULT STDMETHODCALLTYPE property_value_GetUInt16Array(IPropertyValue *iface, UINT32 *value_size, UINT16 **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_UInt16Array);
}

static HRESULT STDMETHODCALLTYPE property_value_GetInt32Array(IPropertyValue *iface, UINT32 *value_size, INT32 **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_Int32Array);
}

static HRESULT STDMETHODCALLTYPE property_value_GetUInt32Array(IPropertyValue *iface, UINT32 *value_size, UINT32 **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_UInt32Array);
}

static HRESULT STDMETHODCALLTYPE property_value_GetInt64Array(IPropertyValue *iface, UINT32 *value_size, INT64 **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_Int64Array);
}

static HRESULT STDMETHODCALLTYPE property_value_GetUInt64Array(IPropertyValue *iface, UINT32 *value_size, UINT64 **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_UInt64Array);
}

static HRESULT STDMETHODCALLTYPE property_value_GetSingleArray(IPropertyValue *iface, UINT32 *value_size, FLOAT **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_SingleArray);
}

static HRESULT STDMETHODCALLTYPE property_value_GetDoubleArray(IPropertyValue *iface, UINT32 *value_size, DOUBLE **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_DoubleArray);
}

static HRESULT STDMETHODCALLTYPE property_value_GetChar16Array(IPropertyValue *iface, UINT32 *value_size, WCHAR **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_Char16Array);
}

static HRESULT STDMETHODCALLTYPE property_value_GetBooleanArray(IPropertyValue *iface, UINT32 *value_size, boolean **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_BooleanArray);
}

static HRESULT STDMETHODCALLTYPE property_value_GetStringArray(IPropertyValue *iface, UINT32 *value_size, HSTRING **value)
{
    unsigned int i;
    HRESULT hr;

    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);

    hr = property_value_get_primitive_array(PropertyType_StringArray);
    if (SUCCEEDED(hr))
    {
        for (i = 0; i < *value_size; i++)
            WindowsDuplicateString((*value)[i], &(*value)[i]);
    }
    return hr;
}

static HRESULT STDMETHODCALLTYPE property_value_GetInspectableArray(IPropertyValue *iface, UINT32 *value_size, IInspectable ***value)
{
    struct property_value *impl = impl_from_IPropertyValue(iface);
    IInspectable **src, **dst;
    unsigned int i;

    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);

    if (!value_size || !value)
        return E_POINTER;

    if (impl->type != PropertyType_InspectableArray)
        return TYPE_E_TYPEMISMATCH;

    dst = CoTaskMemAlloc((impl->value_size ? impl->value_size : 1) * sizeof(IInspectable *));
    if (!dst)
        return E_OUTOFMEMORY;

    src = impl->value;
    for (i = 0; i < impl->value_size; i++)
    {
        dst[i] = src[i];
        if (dst[i]) IInspectable_AddRef(dst[i]);
    }

    *value_size = impl->value_size;
    *value = dst;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE property_value_GetGuidArray(IPropertyValue *iface, UINT32 *value_size, GUID **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_GuidArray);
}

static HRESULT STDMETHODCALLTYPE property_value_GetDateTimeArray(IPropertyValue *iface, UINT32 *value_size, struct DateTime **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_DateTimeArray);
}

static HRESULT STDMETHODCALLTYPE property_value_GetTimeSpanArray(IPropertyValue *iface, UINT32 *value_size, struct TimeSpan **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_TimeSpanArray);
}

static HRESULT STDMETHODCALLTYPE property_value_GetPointArray(IPropertyValue *iface, UINT32 *value_size, struct Point **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_PointArray);
}

static HRESULT STDMETHODCALLTYPE property_value_GetSizeArray(IPropertyValue *iface, UINT32 *value_size, struct Size **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_SizeArray);
}

static HRESULT STDMETHODCALLTYPE property_value_GetRectArray(IPropertyValue *iface, UINT32 *value_size, struct Rect **value)
{
    TRACE("iface %p, value_size %p, value %p.\n", iface, value_size, value);
    return property_value_get_primitive_array(PropertyType_RectArray);
}

static const struct IPropertyValueVtbl property_value_vtbl =
{
    property_value_QueryInterface,
    property_value_AddRef,
    property_value_Release,
    /* IInspectable methods */
    property_value_GetIids,
    property_value_GetRuntimeClassName,
    property_value_GetTrustLevel,
    /* IPropertyValue methods */
    property_value_get_Type,
    property_value_get_IsNumericScalar,
    property_value_GetUInt8,
    property_value_GetInt16,
    property_value_GetUInt16,
    property_value_GetInt32,
    property_value_GetUInt32,
    property_value_GetInt64,
    property_value_GetUInt64,
    property_value_GetSingle,
    property_value_GetDouble,
    property_value_GetChar16,
    property_value_GetBoolean,
    property_value_GetString,
    property_value_GetGuid,
    property_value_GetDateTime,
    property_value_GetTimeSpan,
    property_value_GetPoint,
    property_value_GetSize,
    property_value_GetRect,
    property_value_GetUInt8Array,
    property_value_GetInt16Array,
    property_value_GetUInt16Array,
    property_value_GetInt32Array,
    property_value_GetUInt32Array,
    property_value_GetInt64Array,
    property_value_GetUInt64Array,
    property_value_GetSingleArray,
    property_value_GetDoubleArray,
    property_value_GetChar16Array,
    property_value_GetBooleanArray,
    property_value_GetStringArray,
    property_value_GetInspectableArray,
    property_value_GetGuidArray,
    property_value_GetDateTimeArray,
    property_value_GetTimeSpanArray,
    property_value_GetPointArray,
    property_value_GetSizeArray,
    property_value_GetRectArray,
};

#define create_primitive_property_value(type) _create_primitive_property_value(type, &value, 1, sizeof(value), property_value)
#define create_primitive_property_value_array(type) _create_primitive_property_value(type, value, value_size, sizeof(*value), property_value)
static HRESULT _create_primitive_property_value(PropertyType type, void *value,
        unsigned int count, size_t unit_size, IInspectable **property_value)
{
    struct property_value *impl;

    if (!value || !property_value)
        return E_POINTER;

    impl = calloc(1, sizeof(*impl));
    if (!impl)
        return E_OUTOFMEMORY;

    impl->IPropertyValue_iface.lpVtbl = &property_value_vtbl;
    impl->IWeakReferenceSource_iface.lpVtbl = &pv_weakref_source_vtbl;
    impl->type = type;
    impl->ref = 1;
    if (type >= PropertyType_UInt8Array && type <= PropertyType_RectArray)
        impl->irefs.array_iface.lpVtbl = &iref_array_vtbl;
    if (type != PropertyType_Empty)
    {
        impl->value = malloc(count ? unit_size * count : 1);
        if (!impl->value)
        {
            free(impl);
            return E_OUTOFMEMORY;
        }
        if (count) memcpy(impl->value, value, unit_size * count);
        impl->value_size = count;
    }

    *property_value = (IInspectable *)&impl->IPropertyValue_iface;
    return S_OK;
}

#define create_primitive_property_value_iref(type, iref_vtbl, vtbl)                      \
    do                                                                                   \
    {                                                                                    \
        HRESULT hr = create_primitive_property_value(type);                              \
        if (hr == S_OK)                                                                  \
        {                                                                                \
            struct property_value *value_impl = impl_from_IInspectable(*property_value); \
            value_impl->iref_vtbl = &vtbl;                                               \
        }                                                                                \
        return hr;                                                                       \
    } while (0)

DEFINE_IINSPECTABLE_(iref_byte, IReference_BYTE, struct property_value,
                     impl_from_IReference_BYTE, irefs.byte_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_byte_get_Value(IReference_BYTE *iface, UINT8 *value)
{
    struct property_value *impl = impl_from_IReference_BYTE(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetUInt8(&impl->IPropertyValue_iface, value);
}

static const struct IReference_BYTEVtbl iref_byte_vtbl =
{
    iref_byte_QueryInterface,
    iref_byte_AddRef,
    iref_byte_Release,
    /* IInspectable methods */
    iref_byte_GetIids,
    iref_byte_GetRuntimeClassName,
    iref_byte_GetTrustLevel,
    /* IReference<BYTE> methods */
    iref_byte_get_Value,
};

DEFINE_IINSPECTABLE_(iref_int16, IReference_INT16, struct property_value,
                     impl_from_IReference_INT16, irefs.int16_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_int16_get_Value(IReference_INT16 *iface, INT16 *value)
{
    struct property_value *impl = impl_from_IReference_INT16(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetInt16(&impl->IPropertyValue_iface, value);
}

static const struct IReference_INT16Vtbl iref_int16_vtbl =
{
    iref_int16_QueryInterface,
    iref_int16_AddRef,
    iref_int16_Release,
    /* IInspectable methods */
    iref_int16_GetIids,
    iref_int16_GetRuntimeClassName,
    iref_int16_GetTrustLevel,
    /* IReference<INT16> methods */
    iref_int16_get_Value,
};

DEFINE_IINSPECTABLE_(iref_int32, IReference_INT32, struct property_value,
                     impl_from_IReference_INT32, irefs.int32_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_int32_get_Value(IReference_INT32 *iface, INT32 *value)
{
    struct property_value *impl = impl_from_IReference_INT32(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetInt32(&impl->IPropertyValue_iface, value);
}

static const struct IReference_INT32Vtbl iref_int32_vtbl =
{
    iref_int32_QueryInterface,
    iref_int32_AddRef,
    iref_int32_Release,
    /* IInspectable methods */
    iref_int32_GetIids,
    iref_int32_GetRuntimeClassName,
    iref_int32_GetTrustLevel,
    /* IReference<INT32> methods */
    iref_int32_get_Value,
};

DEFINE_IINSPECTABLE_(iref_uint32, IReference_UINT32, struct property_value,
                     impl_from_IReference_UINT32, irefs.uint32_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_uint32_get_Value(IReference_UINT32 *iface, UINT32 *value)
{
    struct property_value *impl = impl_from_IReference_UINT32(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetUInt32(&impl->IPropertyValue_iface, value);
}

static const struct IReference_UINT32Vtbl iref_uint32_vtbl =
{
    iref_uint32_QueryInterface,
    iref_uint32_AddRef,
    iref_uint32_Release,
    /* IInspectable methods */
    iref_uint32_GetIids,
    iref_uint32_GetRuntimeClassName,
    iref_uint32_GetTrustLevel,
    /* IReference<UINT32> methods */
    iref_uint32_get_Value,
};

DEFINE_IINSPECTABLE_(iref_int64, IReference_INT64, struct property_value,
                     impl_from_IReference_INT64, irefs.int64_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_int64_get_Value(IReference_INT64 *iface, INT64 *value)
{
    struct property_value *impl = impl_from_IReference_INT64(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetInt64(&impl->IPropertyValue_iface, value);
}

static const struct IReference_INT64Vtbl iref_int64_vtbl =
{
    iref_int64_QueryInterface,
    iref_int64_AddRef,
    iref_int64_Release,
    /* IInspectable methods */
    iref_int64_GetIids,
    iref_int64_GetRuntimeClassName,
    iref_int64_GetTrustLevel,
    /* IReference<INT64> methods */
    iref_int64_get_Value,
};

DEFINE_IINSPECTABLE_(iref_uint64, IReference_UINT64, struct property_value,
                     impl_from_IReference_UINT64, irefs.uint64_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_uint64_get_Value(IReference_UINT64 *iface, UINT64 *value)
{
    struct property_value *impl = impl_from_IReference_UINT64(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetUInt64(&impl->IPropertyValue_iface, value);
}

static const struct IReference_UINT64Vtbl iref_uint64_vtbl =
{
    iref_uint64_QueryInterface,
    iref_uint64_AddRef,
    iref_uint64_Release,
    /* IInspectable methods */
    iref_uint64_GetIids,
    iref_uint64_GetRuntimeClassName,
    iref_uint64_GetTrustLevel,
    /* IReference<UINT64> methods */
    iref_uint64_get_Value,
};

DEFINE_IINSPECTABLE_(iref_boolean, IReference_boolean, struct property_value,
                     impl_from_IReference_boolean, irefs.boolean_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_boolean_get_Value(IReference_boolean *iface, boolean *value)
{
    struct property_value *impl = impl_from_IReference_boolean(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetBoolean(&impl->IPropertyValue_iface, value);
}

static const struct IReference_booleanVtbl iref_boolean_vtbl =
{
    iref_boolean_QueryInterface,
    iref_boolean_AddRef,
    iref_boolean_Release,
    /* IInspectable methods */
    iref_boolean_GetIids,
    iref_boolean_GetRuntimeClassName,
    iref_boolean_GetTrustLevel,
    /* IReference<boolean> methods */
    iref_boolean_get_Value,
};

DEFINE_IINSPECTABLE_(iref_hstring, IReference_HSTRING, struct property_value,
                     impl_from_IReference_HSTRING, irefs.hstring_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_hstring_get_Value(IReference_HSTRING *iface, HSTRING *value)
{
    struct property_value *impl = impl_from_IReference_HSTRING(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetString(&impl->IPropertyValue_iface, value);
}

static const struct IReference_HSTRINGVtbl iref_hstring_vtbl =
{
    iref_hstring_QueryInterface,
    iref_hstring_AddRef,
    iref_hstring_Release,
    /* IInspectable methods */
    iref_hstring_GetIids,
    iref_hstring_GetRuntimeClassName,
    iref_hstring_GetTrustLevel,
    /* IReference<HSTRING> methods */
    iref_hstring_get_Value,
};

DEFINE_IINSPECTABLE_(iref_float, IReference_FLOAT, struct property_value,
                     impl_from_IReference_FLOAT, irefs.float_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_float_get_Value(IReference_FLOAT *iface, FLOAT *value)
{
    struct property_value *impl = impl_from_IReference_FLOAT(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetSingle(&impl->IPropertyValue_iface, value);
}

static const struct IReference_FLOATVtbl iref_float_vtbl =
{
    iref_float_QueryInterface,
    iref_float_AddRef,
    iref_float_Release,
    /* IInspectable methods */
    iref_float_GetIids,
    iref_float_GetRuntimeClassName,
    iref_float_GetTrustLevel,
    /* IReference<FLOAT> methods */
    iref_float_get_Value,
};

DEFINE_IINSPECTABLE_(iref_double, IReference_DOUBLE, struct property_value,
                     impl_from_IReference_DOUBLE, irefs.double_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_double_get_Value(IReference_DOUBLE *iface, DOUBLE *value)
{
    struct property_value *impl = impl_from_IReference_DOUBLE(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetDouble(&impl->IPropertyValue_iface, value);
}

static const struct IReference_DOUBLEVtbl iref_double_vtbl =
{
    iref_double_QueryInterface,
    iref_double_AddRef,
    iref_double_Release,
    /* IInspectable methods */
    iref_double_GetIids,
    iref_double_GetRuntimeClassName,
    iref_double_GetTrustLevel,
    /* IReference<DOUBLE> methods */
    iref_double_get_Value,
};

DEFINE_IINSPECTABLE_(iref_datetime, IReference_DateTime, struct property_value,
                     impl_from_IReference_DateTime, irefs.datetime_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_datetime_get_Value(IReference_DateTime *iface, DateTime *value)
{
    struct property_value *impl = impl_from_IReference_DateTime(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetDateTime(&impl->IPropertyValue_iface, value);
}

static const struct IReference_DateTimeVtbl iref_datetime_vtbl =
{
    iref_datetime_QueryInterface,
    iref_datetime_AddRef,
    iref_datetime_Release,
    /* IInspectable methods */
    iref_datetime_GetIids,
    iref_datetime_GetRuntimeClassName,
    iref_datetime_GetTrustLevel,
    /* IReference<DateTime> methods */
    iref_datetime_get_Value,
};

DEFINE_IINSPECTABLE_(iref_timespan, IReference_TimeSpan, struct property_value,
                     impl_from_IReference_TimeSpan, irefs.timespan_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_timespan_get_Value(IReference_TimeSpan *iface, TimeSpan *value)
{
    struct property_value *impl = impl_from_IReference_TimeSpan(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetTimeSpan(&impl->IPropertyValue_iface, value);
}

static const struct IReference_TimeSpanVtbl iref_timespan_vtbl =
{
    iref_timespan_QueryInterface,
    iref_timespan_AddRef,
    iref_timespan_Release,
    /* IInspectable methods */
    iref_timespan_GetIids,
    iref_timespan_GetRuntimeClassName,
    iref_timespan_GetTrustLevel,
    /* IReference<TimeSpan> methods */
    iref_timespan_get_Value,
};

DEFINE_IINSPECTABLE_(iref_guid, IReference_GUID, struct property_value,
                     impl_from_IReference_GUID, irefs.guid_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_guid_get_Value(IReference_GUID *iface, GUID *value)
{
    struct property_value *impl = impl_from_IReference_GUID(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetGuid(&impl->IPropertyValue_iface, value);
}

static const struct IReference_GUIDVtbl iref_guid_vtbl =
{
    iref_guid_QueryInterface,
    iref_guid_AddRef,
    iref_guid_Release,
    /* IInspectable methods */
    iref_guid_GetIids,
    iref_guid_GetRuntimeClassName,
    iref_guid_GetTrustLevel,
    /* IReference<GUID> methods */
    iref_guid_get_Value,
};

DEFINE_IINSPECTABLE_(iref_point, IReference_Point, struct property_value,
                     impl_from_IReference_Point, irefs.point_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_point_get_Value(IReference_Point *iface, Point *value)
{
    struct property_value *impl = impl_from_IReference_Point(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetPoint(&impl->IPropertyValue_iface, value);
}

static const struct IReference_PointVtbl iref_point_vtbl =
{
    iref_point_QueryInterface,
    iref_point_AddRef,
    iref_point_Release,
    /* IInspectable methods */
    iref_point_GetIids,
    iref_point_GetRuntimeClassName,
    iref_point_GetTrustLevel,
    /* IReference<Point> methods */
    iref_point_get_Value,
};

DEFINE_IINSPECTABLE_(iref_size, IReference_Size, struct property_value,
                     impl_from_IReference_Size, irefs.size_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_size_get_Value(IReference_Size *iface, Size *value)
{
    struct property_value *impl = impl_from_IReference_Size(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetSize(&impl->IPropertyValue_iface, value);
}

static const struct IReference_SizeVtbl iref_size_vtbl =
{
    iref_size_QueryInterface,
    iref_size_AddRef,
    iref_size_Release,
    /* IInspectable methods */
    iref_size_GetIids,
    iref_size_GetRuntimeClassName,
    iref_size_GetTrustLevel,
    /* IReference<Size> methods */
    iref_size_get_Value,
};

DEFINE_IINSPECTABLE_(iref_rect, IReference_Rect, struct property_value,
                     impl_from_IReference_Rect, irefs.rect_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_rect_get_Value(IReference_Rect *iface, Rect *value)
{
    struct property_value *impl = impl_from_IReference_Rect(iface);

    TRACE("iface %p, value %p.\n", iface, value);

    return property_value_GetRect(&impl->IPropertyValue_iface, value);
}

static const struct IReference_RectVtbl iref_rect_vtbl =
{
    iref_rect_QueryInterface,
    iref_rect_AddRef,
    iref_rect_Release,
    /* IInspectable methods */
    iref_rect_GetIids,
    iref_rect_GetRuntimeClassName,
    iref_rect_GetTrustLevel,
    /* IReference<Rect> methods */
    iref_rect_get_Value,
};

DEFINE_IINSPECTABLE_(iref_uint16, void, struct property_value,
                     impl_from_iref_uint16, irefs.uint16_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_uint16_get_Value(void *iface, UINT16 *value)
{
    struct property_value *impl = impl_from_iref_uint16(iface);
    return property_value_GetUInt16(&impl->IPropertyValue_iface, value);
}

static const struct iref_uint16_vtbl iref_uint16_vtbl =
{
    iref_uint16_QueryInterface,
    iref_uint16_AddRef,
    iref_uint16_Release,
    iref_uint16_GetIids,
    iref_uint16_GetRuntimeClassName,
    iref_uint16_GetTrustLevel,
    iref_uint16_get_Value,
};

DEFINE_IINSPECTABLE_(iref_char16, void, struct property_value,
                     impl_from_iref_char16, irefs.char16_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_char16_get_Value(void *iface, WCHAR *value)
{
    struct property_value *impl = impl_from_iref_char16(iface);
    return property_value_GetChar16(&impl->IPropertyValue_iface, value);
}

static const struct iref_char16_vtbl iref_char16_vtbl =
{
    iref_char16_QueryInterface,
    iref_char16_AddRef,
    iref_char16_Release,
    iref_char16_GetIids,
    iref_char16_GetRuntimeClassName,
    iref_char16_GetTrustLevel,
    iref_char16_get_Value,
};

DEFINE_IINSPECTABLE_(iref_array, void, struct property_value,
                     impl_from_iref_array, irefs.array_iface, &impl->IPropertyValue_iface);

static HRESULT STDMETHODCALLTYPE iref_array_get_Value(void *iface, UINT32 *value_size, void **value)
{
    struct property_value *impl = impl_from_iref_array(iface);

    TRACE("iface %p, value_size %p, value %p, type %d.\n", iface, value_size, value, impl->type);

    switch (impl->type)
    {
    case PropertyType_UInt8Array:
        return property_value_GetUInt8Array(&impl->IPropertyValue_iface, value_size, (BYTE **)value);
    case PropertyType_Int16Array:
        return property_value_GetInt16Array(&impl->IPropertyValue_iface, value_size, (INT16 **)value);
    case PropertyType_UInt16Array:
        return property_value_GetUInt16Array(&impl->IPropertyValue_iface, value_size, (UINT16 **)value);
    case PropertyType_Int32Array:
        return property_value_GetInt32Array(&impl->IPropertyValue_iface, value_size, (INT32 **)value);
    case PropertyType_UInt32Array:
        return property_value_GetUInt32Array(&impl->IPropertyValue_iface, value_size, (UINT32 **)value);
    case PropertyType_Int64Array:
        return property_value_GetInt64Array(&impl->IPropertyValue_iface, value_size, (INT64 **)value);
    case PropertyType_UInt64Array:
        return property_value_GetUInt64Array(&impl->IPropertyValue_iface, value_size, (UINT64 **)value);
    case PropertyType_SingleArray:
        return property_value_GetSingleArray(&impl->IPropertyValue_iface, value_size, (FLOAT **)value);
    case PropertyType_DoubleArray:
        return property_value_GetDoubleArray(&impl->IPropertyValue_iface, value_size, (DOUBLE **)value);
    case PropertyType_Char16Array:
        return property_value_GetChar16Array(&impl->IPropertyValue_iface, value_size, (WCHAR **)value);
    case PropertyType_BooleanArray:
        return property_value_GetBooleanArray(&impl->IPropertyValue_iface, value_size, (boolean **)value);
    case PropertyType_StringArray:
        return property_value_GetStringArray(&impl->IPropertyValue_iface, value_size, (HSTRING **)value);
    case PropertyType_InspectableArray:
        return property_value_GetInspectableArray(&impl->IPropertyValue_iface, value_size, (IInspectable ***)value);
    case PropertyType_GuidArray:
        return property_value_GetGuidArray(&impl->IPropertyValue_iface, value_size, (GUID **)value);
    case PropertyType_DateTimeArray:
        return property_value_GetDateTimeArray(&impl->IPropertyValue_iface, value_size, (DateTime **)value);
    case PropertyType_TimeSpanArray:
        return property_value_GetTimeSpanArray(&impl->IPropertyValue_iface, value_size, (TimeSpan **)value);
    case PropertyType_PointArray:
        return property_value_GetPointArray(&impl->IPropertyValue_iface, value_size, (Point **)value);
    case PropertyType_SizeArray:
        return property_value_GetSizeArray(&impl->IPropertyValue_iface, value_size, (Size **)value);
    case PropertyType_RectArray:
        return property_value_GetRectArray(&impl->IPropertyValue_iface, value_size, (Rect **)value);
    default:
        return TYPE_E_TYPEMISMATCH;
    }
}

static const struct iref_array_vtbl iref_array_vtbl =
{
    iref_array_QueryInterface,
    iref_array_AddRef,
    iref_array_Release,
    iref_array_GetIids,
    iref_array_GetRuntimeClassName,
    iref_array_GetTrustLevel,
    iref_array_get_Value,
};

DEFINE_IINSPECTABLE(property_value_statics, IPropertyValueStatics, struct property_value_statics, IActivationFactory_iface)

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateEmpty(IPropertyValueStatics *iface,
        IInspectable **property_value)
{
    TRACE("iface %p, property_value %p.\n", iface, property_value);

    if (!property_value)
        return E_POINTER;

    *property_value = NULL;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateUInt8(IPropertyValueStatics *iface,
        BYTE value, IInspectable **property_value)
{
    TRACE("iface %p, value %#x, property_value %p.\n", iface, value, property_value);
    create_primitive_property_value_iref(PropertyType_UInt8, irefs.byte_iface.lpVtbl, iref_byte_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateInt16(IPropertyValueStatics *iface,
        INT16 value, IInspectable **property_value)
{
    TRACE("iface %p, value %d, property_value %p.\n", iface, value, property_value);
    create_primitive_property_value_iref(PropertyType_Int16, irefs.int16_iface.lpVtbl, iref_int16_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateUInt16(IPropertyValueStatics *iface,
        UINT16 value, IInspectable **property_value)
{
    TRACE("iface %p, value %u, property_value %p.\n", iface, value, property_value);
    create_primitive_property_value_iref(PropertyType_UInt16, irefs.uint16_iface.lpVtbl, iref_uint16_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateInt32(IPropertyValueStatics *iface,
        INT32 value, IInspectable **property_value)
{
    TRACE("iface %p, value %d, property_value %p.\n", iface, value, property_value);
    create_primitive_property_value_iref(PropertyType_Int32, irefs.int32_iface.lpVtbl, iref_int32_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateUInt32(IPropertyValueStatics *iface,
        UINT32 value, IInspectable **property_value)
{
    TRACE("iface %p, value %u, property_value %p.\n", iface, value, property_value);
    create_primitive_property_value_iref(PropertyType_UInt32, irefs.uint32_iface.lpVtbl, iref_uint32_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateInt64(IPropertyValueStatics *iface,
        INT64 value, IInspectable **property_value)
{
    TRACE("iface %p, value %I64d, property_value %p.\n", iface, value, property_value);
    create_primitive_property_value_iref(PropertyType_Int64, irefs.int64_iface.lpVtbl, iref_int64_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateUInt64(IPropertyValueStatics *iface,
        UINT64 value, IInspectable **property_value)
{
    TRACE("iface %p, value %I64u, property_value %p.\n", iface, value, property_value);
    create_primitive_property_value_iref(PropertyType_UInt64, irefs.uint64_iface.lpVtbl, iref_uint64_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateSingle(IPropertyValueStatics *iface,
        FLOAT value, IInspectable **property_value)
{
    TRACE("iface %p, value %f, property_value %p.\n", iface, value, property_value);
    create_primitive_property_value_iref(PropertyType_Single, irefs.float_iface.lpVtbl, iref_float_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateDouble(IPropertyValueStatics *iface,
        DOUBLE value, IInspectable **property_value)
{
    TRACE("iface %p, value %f, property_value %p.\n", iface, value, property_value);
    create_primitive_property_value_iref(PropertyType_Double, irefs.double_iface.lpVtbl, iref_double_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateChar16(IPropertyValueStatics *iface,
        WCHAR value, IInspectable **property_value)
{
    TRACE("iface %p, value %s, property_value %p.\n", iface, wine_dbgstr_wn(&value, 1), property_value);
    create_primitive_property_value_iref(PropertyType_Char16, irefs.char16_iface.lpVtbl, iref_char16_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateBoolean(IPropertyValueStatics *iface,
        boolean value, IInspectable **property_value)
{
    TRACE("iface %p, value %d, property_value %p.\n", iface, value, property_value);
    create_primitive_property_value_iref(PropertyType_Boolean, irefs.boolean_iface.lpVtbl, iref_boolean_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateString(IPropertyValueStatics *iface,
        HSTRING value_str, IInspectable **property_value)
{
    HSTRING value;
    HRESULT hr;

    TRACE("iface %p, value %s, property_value %p.\n", iface, debugstr_hstring(value_str), property_value);

    if (!property_value)
        return E_POINTER;

    if (FAILED(hr = WindowsDuplicateString(value_str, &value)))
    {
        *property_value = NULL;
        return hr;
    }

    create_primitive_property_value_iref(PropertyType_String, irefs.hstring_iface.lpVtbl, iref_hstring_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateInspectable(IPropertyValueStatics *iface,
        IInspectable *value, IInspectable **property_value)
{
    TRACE("iface %p, value %p, property_value %p.\n", iface, value, property_value);

    if (!property_value)
        return E_POINTER;

    *property_value = value;
    if (value) IInspectable_AddRef(value);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateGuid(IPropertyValueStatics *iface,
        GUID value, IInspectable **property_value)
{
    TRACE("iface %p, value %s, property_value %p.\n", iface, wine_dbgstr_guid(&value), property_value);
    create_primitive_property_value_iref(PropertyType_Guid, irefs.guid_iface.lpVtbl, iref_guid_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateDateTime(IPropertyValueStatics *iface,
        DateTime value, IInspectable **property_value)
{
    TRACE("iface %p, value %I64d, property_value %p.\n", iface, value.UniversalTime, property_value);
    create_primitive_property_value_iref(PropertyType_DateTime, irefs.datetime_iface.lpVtbl, iref_datetime_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateTimeSpan(IPropertyValueStatics *iface,
        TimeSpan value, IInspectable **property_value)
{
    TRACE("iface %p, value %I64d, property_value %p.\n", iface, value.Duration, property_value);
    create_primitive_property_value_iref(PropertyType_TimeSpan, irefs.timespan_iface.lpVtbl, iref_timespan_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreatePoint(IPropertyValueStatics *iface,
        Point value, IInspectable **property_value)
{
    TRACE("iface %p, value (%f, %f), property_value %p.\n", iface, value.X, value.Y, property_value);
    create_primitive_property_value_iref(PropertyType_Point, irefs.point_iface.lpVtbl, iref_point_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateSize(IPropertyValueStatics *iface,
        Size value, IInspectable **property_value)
{
    TRACE("iface %p, value (%fx%f), property_value %p.\n", iface, value.Width, value.Height, property_value);
    create_primitive_property_value_iref(PropertyType_Size, irefs.size_iface.lpVtbl, iref_size_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateRect(IPropertyValueStatics *iface,
        Rect value, IInspectable **property_value)
{
    TRACE("iface %p, value (%f, %f %fx%f), property_value %p.\n", iface, value.X, value.Y,
            value.Width, value.Height, property_value);
    create_primitive_property_value_iref(PropertyType_Rect, irefs.rect_iface.lpVtbl, iref_rect_vtbl);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateUInt8Array(IPropertyValueStatics *iface,
        UINT32 value_size, BYTE *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_UInt8Array);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateInt16Array(IPropertyValueStatics *iface,
        UINT32 value_size, INT16 *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_Int16Array);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateUInt16Array(IPropertyValueStatics *iface,
        UINT32 value_size, UINT16 *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_UInt16Array);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateInt32Array(IPropertyValueStatics *iface,
        UINT32 value_size, INT32 *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_Int32Array);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateUInt32Array(IPropertyValueStatics *iface,
        UINT32 value_size, UINT32 *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_UInt32Array);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateInt64Array(IPropertyValueStatics *iface,
        UINT32 value_size, INT64 *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_Int64Array);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateUInt64Array(IPropertyValueStatics *iface,
        UINT32 value_size, UINT64 *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_UInt64Array);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateSingleArray(IPropertyValueStatics *iface,
        UINT32 value_size, FLOAT *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_SingleArray);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateDoubleArray(IPropertyValueStatics *iface,
        UINT32 value_size, DOUBLE *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_DoubleArray);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateChar16Array(IPropertyValueStatics *iface,
        UINT32 value_size, WCHAR *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_Char16Array);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateBooleanArray(IPropertyValueStatics *iface,
        UINT32 value_size, boolean *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_BooleanArray);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateStringArray(IPropertyValueStatics *iface,
        UINT32 value_size, HSTRING *value, IInspectable **property_value)
{
    struct property_value *impl;
    HSTRING *new_value;
    unsigned int i;

    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);

    if (!value || !property_value)
        return E_POINTER;

    impl = calloc(1, sizeof(*impl));
    if (!impl)
        return E_OUTOFMEMORY;

    new_value = calloc(value_size, sizeof(HSTRING));
    if (!new_value)
    {
        free(impl);
        return E_OUTOFMEMORY;
    }

    for (i = 0; i < value_size; i++)
        WindowsDuplicateString(value[i], &new_value[i]);

    impl->IPropertyValue_iface.lpVtbl = &property_value_vtbl;
    impl->IWeakReferenceSource_iface.lpVtbl = &pv_weakref_source_vtbl;
    impl->irefs.array_iface.lpVtbl = &iref_array_vtbl;
    impl->type = PropertyType_StringArray;
    impl->ref = 1;
    impl->value = new_value;
    impl->value_size = value_size;

    *property_value = (IInspectable *)&impl->IPropertyValue_iface;
    return S_OK;

}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateInspectableArray(IPropertyValueStatics *iface,
        UINT32 value_size, IInspectable **value, IInspectable **property_value)
{
    struct property_value *impl;
    IInspectable **new_value;
    unsigned int i;

    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);

    if (!value || !property_value)
        return E_POINTER;

    impl = calloc(1, sizeof(*impl));
    if (!impl)
        return E_OUTOFMEMORY;

    new_value = calloc(value_size ? value_size : 1, sizeof(IInspectable *));
    if (!new_value)
    {
        free(impl);
        return E_OUTOFMEMORY;
    }

    for (i = 0; i < value_size; i++)
    {
        new_value[i] = value[i];
        if (new_value[i]) IInspectable_AddRef(new_value[i]);
    }

    impl->IPropertyValue_iface.lpVtbl = &property_value_vtbl;
    impl->IWeakReferenceSource_iface.lpVtbl = &pv_weakref_source_vtbl;
    impl->irefs.array_iface.lpVtbl = &iref_array_vtbl;
    impl->type = PropertyType_InspectableArray;
    impl->ref = 1;
    impl->value = new_value;
    impl->value_size = value_size;

    *property_value = (IInspectable *)&impl->IPropertyValue_iface;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateGuidArray(IPropertyValueStatics *iface,
        UINT32 value_size, GUID *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_GuidArray);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateDateTimeArray(IPropertyValueStatics *iface,
        UINT32 value_size, DateTime *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_DateTimeArray);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateTimeSpanArray(IPropertyValueStatics *iface,
        UINT32 value_size, TimeSpan *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_TimeSpanArray);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreatePointArray(IPropertyValueStatics *iface,
        UINT32 value_size, Point *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_PointArray);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateSizeArray(IPropertyValueStatics *iface,
        UINT32 value_size, Size *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_SizeArray);
}

static HRESULT STDMETHODCALLTYPE property_value_statics_CreateRectArray(IPropertyValueStatics *iface,
        UINT32 value_size, Rect *value, IInspectable **property_value)
{
    TRACE("iface %p, value_size %u, value %p, property_value %p.\n", iface, value_size, value, property_value);
    return create_primitive_property_value_array(PropertyType_RectArray);
}

static const struct IPropertyValueStaticsVtbl property_value_statics_vtbl =
{
    property_value_statics_QueryInterface,
    property_value_statics_AddRef,
    property_value_statics_Release,
    /* IInspectable methods */
    property_value_statics_GetIids,
    property_value_statics_GetRuntimeClassName,
    property_value_statics_GetTrustLevel,
    /* IPropertyValueStatics methods */
    property_value_statics_CreateEmpty,
    property_value_statics_CreateUInt8,
    property_value_statics_CreateInt16,
    property_value_statics_CreateUInt16,
    property_value_statics_CreateInt32,
    property_value_statics_CreateUInt32,
    property_value_statics_CreateInt64,
    property_value_statics_CreateUInt64,
    property_value_statics_CreateSingle,
    property_value_statics_CreateDouble,
    property_value_statics_CreateChar16,
    property_value_statics_CreateBoolean,
    property_value_statics_CreateString,
    property_value_statics_CreateInspectable,
    property_value_statics_CreateGuid,
    property_value_statics_CreateDateTime,
    property_value_statics_CreateTimeSpan,
    property_value_statics_CreatePoint,
    property_value_statics_CreateSize,
    property_value_statics_CreateRect,
    property_value_statics_CreateUInt8Array,
    property_value_statics_CreateInt16Array,
    property_value_statics_CreateUInt16Array,
    property_value_statics_CreateInt32Array,
    property_value_statics_CreateUInt32Array,
    property_value_statics_CreateInt64Array,
    property_value_statics_CreateUInt64Array,
    property_value_statics_CreateSingleArray,
    property_value_statics_CreateDoubleArray,
    property_value_statics_CreateChar16Array,
    property_value_statics_CreateBooleanArray,
    property_value_statics_CreateStringArray,
    property_value_statics_CreateInspectableArray,
    property_value_statics_CreateGuidArray,
    property_value_statics_CreateDateTimeArray,
    property_value_statics_CreateTimeSpanArray,
    property_value_statics_CreatePointArray,
    property_value_statics_CreateSizeArray,
    property_value_statics_CreateRectArray,
};

static struct property_value_statics property_value_statics =
{
    {&property_value_statics_factory_vtbl},
    {&property_value_statics_vtbl},
    1
};

IActivationFactory *property_value_statics_factory = &property_value_statics.IActivationFactory_iface;

HRESULT create_double_property_value( double val, IInspectable **out )
{
    return property_value_statics_CreateDouble( &property_value_statics.IPropertyValueStatics_iface, val, out );
}

HRESULT create_boolean_property_value( boolean val, IInspectable **out )
{
    return property_value_statics_CreateBoolean( &property_value_statics.IPropertyValueStatics_iface, val, out );
}

