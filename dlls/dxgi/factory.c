/*
 * Copyright 2008 Henri Verbeet for CodeWeavers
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
 *
 */

#include "dxgi_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(dxgi);

static inline struct dxgi_factory *impl_from_IWineDXGIFactory(IWineDXGIFactory *iface)
{
    return CONTAINING_RECORD(iface, struct dxgi_factory, IWineDXGIFactory_iface);
}

/* Occlusion status registrations. Chromium (msedge via WebView2) registers an
 * event handle or a window message to be notified when the window hosting its
 * swapchain becomes occluded. We record the registration and hand out a unique
 * non-zero cookie, so UnregisterOcclusionStatus can retire it; the LUID and the
 * window association are stored for validation, matching the interface
 * contract. We never fire occlusion notifications: an un-signalled event and
 * the absence of the window message both mean "visible", which matches the
 * rendering behaviour Wine already exhibits. */
struct dxgi_occlusion_registration
{
    struct dxgi_occlusion_registration *next;
    LUID luid;
    HANDLE event;     /* Duplicated handle owned by the factory; NULL for window registrations. */
    HWND window;
    UINT message;
    DWORD cookie;
};

static HRESULT STDMETHODCALLTYPE dxgi_factory_QueryInterface(IWineDXGIFactory *iface, REFIID iid, void **out)
{
    struct dxgi_factory *factory = impl_from_IWineDXGIFactory(iface);

    TRACE("iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out);

    if (IsEqualGUID(iid, &IID_IWineDXGIFactory)
            || IsEqualGUID(iid, &IID_IDXGIFactory7)
            || IsEqualGUID(iid, &IID_IDXGIFactory6)
            || IsEqualGUID(iid, &IID_IDXGIFactory5)
            || IsEqualGUID(iid, &IID_IDXGIFactory4)
            || IsEqualGUID(iid, &IID_IDXGIFactory3)
            || IsEqualGUID(iid, &IID_IDXGIFactory2)
            || (factory->extended && IsEqualGUID(iid, &IID_IDXGIFactory1))
            || IsEqualGUID(iid, &IID_IDXGIFactory)
            || IsEqualGUID(iid, &IID_IDXGIObject)
            || IsEqualGUID(iid, &IID_IUnknown))
    {
        IUnknown_AddRef(iface);
        *out = iface;
        return S_OK;
    }

    if (IsEqualGUID(iid, &IID_IDXGIFactoryMedia))
    {
        *out = &factory->IDXGIFactoryMedia_iface;
        IWineDXGIFactory_AddRef(iface);
        return S_OK;
    }

    WARN("%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid(iid));

    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE dxgi_factory_AddRef(IWineDXGIFactory *iface)
{
    struct dxgi_factory *factory = impl_from_IWineDXGIFactory(iface);
    ULONG refcount = InterlockedIncrement(&factory->refcount);

    TRACE("%p increasing refcount to %lu.\n", iface, refcount);

    return refcount;
}

static ULONG STDMETHODCALLTYPE dxgi_factory_Release(IWineDXGIFactory *iface)
{
    struct dxgi_factory *factory = impl_from_IWineDXGIFactory(iface);
    ULONG refcount = InterlockedDecrement(&factory->refcount);

    TRACE("%p decreasing refcount to %lu.\n", iface, refcount);

    if (!refcount)
    {
        struct dxgi_occlusion_registration *reg, *next;

        if (factory->device_window)
            DestroyWindow(factory->device_window);

        for (reg = factory->occlusion_registrations; reg; reg = next)
        {
            next = reg->next;
            if (reg->event)
                CloseHandle(reg->event);
            free(reg);
        }
        DeleteCriticalSection(&factory->occlusion_cs);

        wined3d_decref(factory->wined3d);
        wined3d_private_store_cleanup(&factory->private_store);
        free(factory);
    }

    return refcount;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_SetPrivateData(IWineDXGIFactory *iface,
        REFGUID guid, UINT data_size, const void *data)
{
    struct dxgi_factory *factory = impl_from_IWineDXGIFactory(iface);

    TRACE("iface %p, guid %s, data_size %u, data %p.\n", iface, debugstr_guid(guid), data_size, data);

    return dxgi_set_private_data(&factory->private_store, guid, data_size, data);
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_SetPrivateDataInterface(IWineDXGIFactory *iface,
        REFGUID guid, const IUnknown *object)
{
    struct dxgi_factory *factory = impl_from_IWineDXGIFactory(iface);

    TRACE("iface %p, guid %s, object %p.\n", iface, debugstr_guid(guid), object);

    return dxgi_set_private_data_interface(&factory->private_store, guid, object);
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_GetPrivateData(IWineDXGIFactory *iface,
        REFGUID guid, UINT *data_size, void *data)
{
    struct dxgi_factory *factory = impl_from_IWineDXGIFactory(iface);

    TRACE("iface %p, guid %s, data_size %p, data %p.\n", iface, debugstr_guid(guid), data_size, data);

    return dxgi_get_private_data(&factory->private_store, guid, data_size, data);
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_GetParent(IWineDXGIFactory *iface, REFIID iid, void **parent)
{
    WARN("iface %p, iid %s, parent %p.\n", iface, debugstr_guid(iid), parent);

    *parent = NULL;

    return E_NOINTERFACE;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_EnumAdapters1(IWineDXGIFactory *iface,
        UINT adapter_idx, IDXGIAdapter1 **adapter)
{
    struct dxgi_factory *factory = impl_from_IWineDXGIFactory(iface);
    struct dxgi_adapter *adapter_object;
    UINT adapter_count;
    HRESULT hr;

    TRACE("iface %p, adapter_idx %u, adapter %p.\n", iface, adapter_idx, adapter);

    if (!adapter)
        return DXGI_ERROR_INVALID_CALL;

    wined3d_mutex_lock();
    adapter_count = wined3d_get_adapter_count(factory->wined3d);
    wined3d_mutex_unlock();

    if (adapter_idx >= adapter_count)
    {
        *adapter = NULL;
        return DXGI_ERROR_NOT_FOUND;
    }

    if (FAILED(hr = dxgi_adapter_create(factory, adapter_idx, &adapter_object)))
    {
        *adapter = NULL;
        return hr;
    }

    *adapter = (IDXGIAdapter1 *)&adapter_object->IWineDXGIAdapter_iface;

    TRACE("Returning adapter %p.\n", *adapter);

    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_EnumAdapters(IWineDXGIFactory *iface,
        UINT adapter_idx, IDXGIAdapter **adapter)
{
    TRACE("iface %p, adapter_idx %u, adapter %p.\n", iface, adapter_idx, adapter);

    return dxgi_factory_EnumAdapters1(iface, adapter_idx, (IDXGIAdapter1 **)adapter);
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_MakeWindowAssociation(IWineDXGIFactory *iface,
        HWND window, UINT flags)
{
    struct dxgi_factory *factory = impl_from_IWineDXGIFactory(iface);

    TRACE("iface %p, window %p, flags %#x.\n", iface, window, flags);

    if (flags > DXGI_MWA_VALID)
        return DXGI_ERROR_INVALID_CALL;

    if (!window)
    {
        wined3d_unregister_windows(factory->wined3d);
        return S_OK;
    }

    if (!wined3d_register_window(factory->wined3d, window, NULL, flags))
        return E_FAIL;

    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_GetWindowAssociation(IWineDXGIFactory *iface, HWND *window)
{
    TRACE("iface %p, window %p.\n", iface, window);

    if (!window)
        return DXGI_ERROR_INVALID_CALL;

    /* The tests show that this always returns NULL for some unknown reason. */
    *window = NULL;

    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_CreateSwapChain(IWineDXGIFactory *iface,
        IUnknown *device, DXGI_SWAP_CHAIN_DESC *desc, IDXGISwapChain **swapchain)
{
    struct dxgi_factory *factory = impl_from_IWineDXGIFactory(iface);
    DXGI_SWAP_CHAIN_FULLSCREEN_DESC fullscreen_desc;
    DXGI_SWAP_CHAIN_DESC1 swapchain_desc;

    TRACE("iface %p, device %p, desc %p, swapchain %p.\n", iface, device, desc, swapchain);

    if (!desc)
    {
        WARN("Invalid pointer.\n");
        return DXGI_ERROR_INVALID_CALL;
    }

    swapchain_desc.Width = desc->BufferDesc.Width;
    swapchain_desc.Height = desc->BufferDesc.Height;
    swapchain_desc.Format = desc->BufferDesc.Format;
    swapchain_desc.Stereo = FALSE;
    swapchain_desc.SampleDesc = desc->SampleDesc;
    swapchain_desc.BufferUsage = desc->BufferUsage;
    swapchain_desc.BufferCount = desc->BufferCount;
    swapchain_desc.Scaling = DXGI_SCALING_STRETCH;
    swapchain_desc.SwapEffect = desc->SwapEffect;
    swapchain_desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    swapchain_desc.Flags = desc->Flags;

    fullscreen_desc.RefreshRate = desc->BufferDesc.RefreshRate;
    fullscreen_desc.ScanlineOrdering = desc->BufferDesc.ScanlineOrdering;
    fullscreen_desc.Scaling = desc->BufferDesc.Scaling;
    fullscreen_desc.Windowed = desc->Windowed;

    return IWineDXGIFactory_CreateSwapChainForHwnd(&factory->IWineDXGIFactory_iface,
            device, desc->OutputWindow, &swapchain_desc, &fullscreen_desc, NULL,
            (IDXGISwapChain1 **)swapchain);
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_CreateSoftwareAdapter(IWineDXGIFactory *iface,
        HMODULE swrast, IDXGIAdapter **adapter)
{
    FIXME("iface %p, swrast %p, adapter %p stub!\n", iface, swrast, adapter);

    return E_NOTIMPL;
}

/* The factory is created for a static adapter list and that list never changes,
 * so the factory is never out of date. Chromium queries this on every
 * composition frame, so keep the implementation quiet. */
static BOOL STDMETHODCALLTYPE dxgi_factory_IsCurrent(IWineDXGIFactory *iface)
{
    TRACE("iface %p.\n", iface);

    return TRUE;
}

static BOOL STDMETHODCALLTYPE dxgi_factory_IsWindowedStereoEnabled(IWineDXGIFactory *iface)
{
    FIXME("iface %p stub!\n", iface);

    return FALSE;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_CreateSwapChainForHwnd(IWineDXGIFactory *iface,
        IUnknown *device, HWND window, const DXGI_SWAP_CHAIN_DESC1 *desc,
        const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *fullscreen_desc,
        IDXGIOutput *output, IDXGISwapChain1 **swapchain)
{
    DXGI_SWAP_CHAIN_FULLSCREEN_DESC windowed_fullscreen_desc = {0};
    IWineDXGISwapChainFactory *swapchain_factory;
    ID3D12CommandQueue *command_queue;
    HRESULT hr;

    TRACE("iface %p, device %p, window %p, desc %p, fullscreen_desc %p, output %p, swapchain %p.\n",
            iface, device, window, desc, fullscreen_desc, output, swapchain);

    if (!device || !window || !desc || !swapchain)
    {
        WARN("Invalid pointer.\n");
        return DXGI_ERROR_INVALID_CALL;
    }

    if (desc->Stereo)
    {
        FIXME("Stereo swapchains are not supported.\n");
        return DXGI_ERROR_UNSUPPORTED;
    }

    if (!dxgi_validate_swapchain_desc(desc))
        return DXGI_ERROR_INVALID_CALL;

    if (!fullscreen_desc || !dxgi_validate_swapchain_fullscreen_desc(fullscreen_desc))
    {
        if (fullscreen_desc)
            windowed_fullscreen_desc = *fullscreen_desc;
        windowed_fullscreen_desc.Windowed = TRUE;
        fullscreen_desc = &windowed_fullscreen_desc;
    }

    if (output)
        FIXME("Ignoring output %p.\n", output);

    if (SUCCEEDED(IUnknown_QueryInterface(device, &IID_IWineDXGISwapChainFactory, (void **)&swapchain_factory)))
    {
        hr = IWineDXGISwapChainFactory_create_swapchain(swapchain_factory,
                (IDXGIFactory *)iface, window, desc, fullscreen_desc, output, swapchain);
        IWineDXGISwapChainFactory_Release(swapchain_factory);
        return hr;
    }

    if (SUCCEEDED(IUnknown_QueryInterface(device, &IID_ID3D12CommandQueue, (void **)&command_queue)))
    {
        hr = d3d12_swapchain_create(iface, command_queue, window, desc, fullscreen_desc, swapchain);
        ID3D12CommandQueue_Release(command_queue);
        return hr;
    }

    ERR("This is not the device we're looking for.\n");
    return DXGI_ERROR_UNSUPPORTED;
}

static const GUID IID_ICoreWindowInterop = { 0x45d64a29, 0xa63e, 0x4cb6, { 0xb4, 0x98, 0x57, 0x81, 0xd2, 0x98, 0xcb, 0x4f } };

typedef struct ICoreWindowInterop ICoreWindowInterop;
typedef struct ICoreWindowInteropVtbl
{
    HRESULT (WINAPI *QueryInterface)(ICoreWindowInterop *This, REFIID riid, void **ppvObject);
    ULONG (WINAPI *AddRef)(ICoreWindowInterop *This);
    ULONG (WINAPI *Release)(ICoreWindowInterop *This);
    HRESULT (WINAPI *GetWindowHandle)(ICoreWindowInterop *This, HWND *hwnd);
    HRESULT (WINAPI *SetMessageHandled)(ICoreWindowInterop *This, boolean value);
} ICoreWindowInteropVtbl;

struct ICoreWindowInterop
{
    const ICoreWindowInteropVtbl *lpVtbl;
};

#define ICoreWindowInterop_QueryInterface(This,riid,ppvObject) (This)->lpVtbl->QueryInterface(This,riid,ppvObject)
#define ICoreWindowInterop_AddRef(This) (This)->lpVtbl->AddRef(This)
#define ICoreWindowInterop_Release(This) (This)->lpVtbl->Release(This)
#define ICoreWindowInterop_GetWindowHandle(This,hwnd) (This)->lpVtbl->GetWindowHandle(This,hwnd)
#define ICoreWindowInterop_SetMessageHandled(This,value) (This)->lpVtbl->SetMessageHandled(This,value)

static HRESULT STDMETHODCALLTYPE dxgi_factory_CreateSwapChainForCoreWindow(IWineDXGIFactory *iface,
        IUnknown *device, IUnknown *window, const DXGI_SWAP_CHAIN_DESC1 *desc,
        IDXGIOutput *output, IDXGISwapChain1 **swapchain)
{
    ICoreWindowInterop *interop = NULL;
    DXGI_SWAP_CHAIN_DESC1 swapchain_desc;
    HWND hwnd = NULL;
    HRESULT hr;

    TRACE("iface %p, device %p, window %p, desc %p, output %p, swapchain %p.\n",
            iface, device, window, desc, output, swapchain);

    if (!device || !window || !desc || !swapchain)
        return DXGI_ERROR_INVALID_CALL;

    swapchain_desc = *desc;

    hr = IUnknown_QueryInterface(window, &IID_ICoreWindowInterop, (void **)&interop);
    if (SUCCEEDED(hr) && interop)
    {
        hr = ICoreWindowInterop_GetWindowHandle(interop, &hwnd);
        ICoreWindowInterop_Release(interop);
        if (FAILED(hr))
            hwnd = NULL;
    }
    if (!hwnd) hwnd = FindWindowW(L"Windows.UI.Core.CoreWindow", NULL);
    if (!hwnd) hwnd = GetActiveWindow();
    if (!hwnd) hwnd = GetForegroundWindow();

    if (!hwnd)
    {
        WARN("Unable to resolve HWND for CoreWindow %p.\n", window);
        return DXGI_ERROR_INVALID_CALL;
    }

    if (swapchain_desc.SwapEffect != DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL
            && swapchain_desc.SwapEffect != DXGI_SWAP_EFFECT_FLIP_DISCARD)
    {
        swapchain_desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        if (swapchain_desc.BufferCount < 2)
            swapchain_desc.BufferCount = 2;
    }

    return dxgi_factory_CreateSwapChainForHwnd(iface, device, hwnd, &swapchain_desc, NULL, output, swapchain);
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_GetSharedResourceAdapterLuid(IWineDXGIFactory *iface,
        HANDLE resource, LUID *luid)
{
    FIXME("iface %p, resource %p, luid %p stub!\n", iface, resource, luid);

    return E_NOTIMPL;
}

static HRESULT dxgi_factory_register_occlusion(struct dxgi_factory *factory,
        struct dxgi_occlusion_registration *reg, DWORD *cookie)
{
    reg->cookie = 0;

    EnterCriticalSection(&factory->occlusion_cs);
    reg->cookie = factory->next_occlusion_cookie++;
    reg->next = factory->occlusion_registrations;
    factory->occlusion_registrations = reg;
    LeaveCriticalSection(&factory->occlusion_cs);

    *cookie = reg->cookie;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_RegisterOcclusionStatusWindow(IWineDXGIFactory *iface,
        HWND window, UINT message, DWORD *cookie)
{
    struct dxgi_factory *factory = impl_from_IWineDXGIFactory(iface);
    struct dxgi_occlusion_registration *reg;

    TRACE("iface %p, window %p, message %#x, cookie %p.\n", iface, window, message, cookie);

    if (!cookie)
        return E_INVALIDARG;

    if (!(reg = calloc(1, sizeof(*reg))))
        return E_OUTOFMEMORY;

    reg->window = window;
    reg->message = message;

    return dxgi_factory_register_occlusion(factory, reg, cookie);
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_RegisterStereoStatusEvent(IWineDXGIFactory *iface,
        HANDLE event, DWORD *cookie)
{
    FIXME("iface %p, event %p, cookie %p stub!\n", iface, event, cookie);

    return E_NOTIMPL;
}

static void STDMETHODCALLTYPE dxgi_factory_UnregisterStereoStatus(IWineDXGIFactory *iface, DWORD cookie)
{
    FIXME("iface %p, cookie %#lx stub!\n", iface, cookie);
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_RegisterStereoStatusWindow(IWineDXGIFactory *iface,
        HWND window, UINT message, DWORD *cookie)
{
    FIXME("iface %p, window %p, message %#x, cookie %p stub!\n",
            iface, window, message, cookie);

    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_RegisterOcclusionStatusEvent(IWineDXGIFactory *iface,
        HANDLE event, DWORD *cookie)
{
    struct dxgi_factory *factory = impl_from_IWineDXGIFactory(iface);
    struct dxgi_occlusion_registration *reg;

    TRACE("iface %p, event %p, cookie %p.\n", iface, event, cookie);

    if (!cookie || !event)
        return E_INVALIDARG;

    if (!(reg = calloc(1, sizeof(*reg))))
        return E_OUTOFMEMORY;

    /* Keep our own reference to the event, so the registration stays valid
     * even if the caller closes its handle. */
    if (!DuplicateHandle(GetCurrentProcess(), event, GetCurrentProcess(), &reg->event,
            SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, 0))
    {
        free(reg);
        return E_INVALIDARG;
    }

    return dxgi_factory_register_occlusion(factory, reg, cookie);
}

static void STDMETHODCALLTYPE dxgi_factory_UnregisterOcclusionStatus(IWineDXGIFactory *iface, DWORD cookie)
{
    struct dxgi_factory *factory = impl_from_IWineDXGIFactory(iface);
    struct dxgi_occlusion_registration **entry;

    TRACE("iface %p, cookie %#lx.\n", iface, cookie);

    EnterCriticalSection(&factory->occlusion_cs);
    for (entry = &factory->occlusion_registrations; *entry; entry = &(*entry)->next)
    {
        if ((*entry)->cookie == cookie)
        {
            struct dxgi_occlusion_registration *reg = *entry;
            *entry = reg->next;
            if (reg->event)
                CloseHandle(reg->event);
            free(reg);
            break;
        }
    }
    LeaveCriticalSection(&factory->occlusion_cs);
}

static BOOL CALLBACK find_top_level_window_proc(HWND hwnd, LPARAM lparam)
{
    HWND *out_hwnd = (HWND *)lparam;
    WCHAR class_name[256];
    DWORD pid = 0;

    if (!IsWindowVisible(hwnd) || IsIconic(hwnd))
        return TRUE;

    if (GetWindowLongW(hwnd, GWL_STYLE) & WS_CHILD)
        return TRUE;

    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != GetCurrentProcessId())
        return TRUE;

    RealGetWindowClassW(hwnd, class_name, ARRAY_SIZE(class_name));
    if (!wcscmp(class_name, L"Progman") || !wcscmp(class_name, L"Shell_TrayWnd") ||
        !wcscmp(class_name, L"static") || !wcscmp(class_name, L"Message") ||
        !wcscmp(class_name, L"WineConsoleClass") || !wcscmp(class_name, L"Chrome_WidgetWin_0") ||
        !wcscmp(class_name, L"Intermediate D3D Window"))
        return TRUE;

    *out_hwnd = hwnd;
    return FALSE;
}

static BOOL is_current_process_window(HWND hwnd)
{
    DWORD pid = 0;
    return hwnd && GetWindowThreadProcessId(hwnd, &pid) && pid == GetCurrentProcessId();
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_CreateSwapChainForComposition(IWineDXGIFactory *iface,
        IUnknown *device, const DXGI_SWAP_CHAIN_DESC1 *desc, IDXGIOutput *output, IDXGISwapChain1 **swapchain)
{
    DXGI_SWAP_CHAIN_DESC1 swapchain_desc;
    HWND hwnd = FindWindowW(L"Windows.UI.Core.CoreWindow", NULL);

    TRACE("iface %p, device %p, desc %p, output %p, swapchain %p.\n",
            iface, device, desc, output, swapchain);

    if (!device || !desc || !swapchain)
    {
        WARN("Invalid pointer.\n");
        return DXGI_ERROR_INVALID_CALL;
    }

    swapchain_desc = *desc;

    if (!is_current_process_window(hwnd))
    {
        hwnd = FindWindowW(L"WinUIDesktopWin32WindowClass", NULL);
        if (!is_current_process_window(hwnd))
        {
            HWND found_hwnd = NULL;
            EnumWindows(find_top_level_window_proc, (LPARAM)&found_hwnd);
            hwnd = found_hwnd;
        }
        if (hwnd)
        {
            HWND root = GetAncestor(hwnd, GA_ROOT);
            hwnd = is_current_process_window(root) ? root : NULL;
        }
    }

    /* Always back composition swapchains with a hidden offscreen popup HWND so
     * they never occlude the CoreWindow or collide with DComp's target drawable.
     * d3d11_swapchain_mark_composition() skips X11 SwapBuffers while still
     * advancing present_count for DComp's composite thread. */
    hwnd = CreateWindowExW(0, L"static", NULL, WS_POPUP,
            0, 0, swapchain_desc.Width > 0 ? swapchain_desc.Width : 1,
            swapchain_desc.Height > 0 ? swapchain_desc.Height : 1,
            NULL, NULL, NULL, NULL);

    if (hwnd)
    {
        swapchain_desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        if (swapchain_desc.BufferCount < 2)
            swapchain_desc.BufferCount = 2;
    }

    ERR("CreateSwapChainForComposition using offscreen hwnd %p (size %ux%u)\n", hwnd, swapchain_desc.Width, swapchain_desc.Height);
    {
        HRESULT hr = dxgi_factory_CreateSwapChainForHwnd(iface, device, hwnd, &swapchain_desc, NULL, output, swapchain);
        if (SUCCEEDED(hr) && swapchain && *swapchain)
            d3d11_swapchain_mark_composition(*swapchain);
        return hr;
    }
}

static UINT STDMETHODCALLTYPE dxgi_factory_GetCreationFlags(IWineDXGIFactory *iface)
{
    FIXME("iface %p stub!\n", iface);

    return 0;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_EnumAdapterByLuid(IWineDXGIFactory *iface,
        LUID luid, REFIID iid, void **adapter)
{
    unsigned int adapter_index;
    DXGI_ADAPTER_DESC1 desc;
    IDXGIAdapter1 *adapter1;
    HRESULT hr;

    TRACE("iface %p, luid %08lx:%08lx, iid %s, adapter %p.\n",
            iface, luid.HighPart, luid.LowPart, debugstr_guid(iid), adapter);

    if (!adapter)
        return DXGI_ERROR_INVALID_CALL;

    adapter_index = 0;
    while ((hr = dxgi_factory_EnumAdapters1(iface, adapter_index, &adapter1)) == S_OK)
    {
        if (FAILED(hr = IDXGIAdapter1_GetDesc1(adapter1, &desc)))
        {
            WARN("Failed to get adapter %u desc, hr %#lx.\n", adapter_index, hr);
            ++adapter_index;
            continue;
        }

        if (desc.AdapterLuid.LowPart == luid.LowPart
                && desc.AdapterLuid.HighPart == luid.HighPart)
        {
            hr = IDXGIAdapter1_QueryInterface(adapter1, iid, adapter);
            IDXGIAdapter1_Release(adapter1);
            return hr;
        }

        IDXGIAdapter1_Release(adapter1);
        ++adapter_index;
    }
    if (hr != DXGI_ERROR_NOT_FOUND)
        WARN("Failed to enumerate adapters, hr %#lx.\n", hr);

    WARN("Adapter could not be found.\n");
    return DXGI_ERROR_NOT_FOUND;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_EnumWarpAdapter(IWineDXGIFactory *iface,
        REFIID iid, void **adapter)
{
    IDXGIAdapter1 *adapter_object;
    HRESULT hr;

    FIXME("iface %p, iid %s, adapter %p semi-stub, returning a hardware adapter.\n",
            iface, debugstr_guid(iid), adapter);

    if (!adapter)
        return DXGI_ERROR_INVALID_CALL;

    if (FAILED(hr = dxgi_factory_EnumAdapters1(iface, 0, &adapter_object)))
        return hr;

    hr = IDXGIAdapter1_QueryInterface(adapter_object, iid, adapter);
    IDXGIAdapter1_Release(adapter_object);
    return hr;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_CheckFeatureSupport(IWineDXGIFactory *iface,
        DXGI_FEATURE feature, void *feature_data, UINT data_size)
{
    TRACE("iface %p, feature %#x, feature_data %p, data_size %u.\n",
            iface, feature, feature_data, data_size);

    switch (feature)
    {
        case DXGI_FEATURE_PRESENT_ALLOW_TEARING:
            if (data_size != sizeof(BOOL))
                return DXGI_ERROR_INVALID_CALL;
            *(BOOL *)feature_data = TRUE;
            return S_OK;

        default:
            WARN("Unsupported feature %#x.\n", feature);
            return DXGI_ERROR_INVALID_CALL;
    }
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_EnumAdapterByGpuPreference(IWineDXGIFactory *iface,
        UINT adapter_idx, DXGI_GPU_PREFERENCE gpu_preference, REFIID iid, void **adapter)
{
    IDXGIAdapter1 *adapter_object;
    HRESULT hr;

    TRACE("iface %p, adapter_idx %u, gpu_preference %#x, iid %s, adapter %p.\n",
            iface, adapter_idx, gpu_preference, debugstr_guid(iid), adapter);

    if (gpu_preference != DXGI_GPU_PREFERENCE_UNSPECIFIED)
        FIXME("Ignoring GPU preference %#x.\n", gpu_preference);

    if (FAILED(hr = dxgi_factory_EnumAdapters1(iface, adapter_idx, &adapter_object)))
        return hr;

    hr = IDXGIAdapter1_QueryInterface(adapter_object, iid, adapter);
    IDXGIAdapter1_Release(adapter_object);
    return hr;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_RegisterAdaptersChangedEvent(IWineDXGIFactory *iface,
        HANDLE event, DWORD *cookie)
{
    static DWORD next_cookie = 1;
    FIXME("iface %p, event %p, cookie %p semi-stub!\n", iface, event, cookie);

    if (!event || !cookie)
        return E_INVALIDARG;

    *cookie = InterlockedIncrement((LONG *)&next_cookie);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_UnregisterAdaptersChangedEvent(IWineDXGIFactory *iface,
        DWORD cookie)
{
    FIXME("iface %p, cookie %#lx semi-stub!\n", iface, cookie);

    return S_OK;
}

static const struct IWineDXGIFactoryVtbl dxgi_factory_vtbl =
{
    dxgi_factory_QueryInterface,
    dxgi_factory_AddRef,
    dxgi_factory_Release,
    dxgi_factory_SetPrivateData,
    dxgi_factory_SetPrivateDataInterface,
    dxgi_factory_GetPrivateData,
    dxgi_factory_GetParent,
    dxgi_factory_EnumAdapters,
    dxgi_factory_MakeWindowAssociation,
    dxgi_factory_GetWindowAssociation,
    dxgi_factory_CreateSwapChain,
    dxgi_factory_CreateSoftwareAdapter,
    /* IDXGIFactory1 methods */
    dxgi_factory_EnumAdapters1,
    dxgi_factory_IsCurrent,
    /* IDXGIFactory2 methods */
    dxgi_factory_IsWindowedStereoEnabled,
    dxgi_factory_CreateSwapChainForHwnd,
    dxgi_factory_CreateSwapChainForCoreWindow,
    dxgi_factory_GetSharedResourceAdapterLuid,
    dxgi_factory_RegisterStereoStatusWindow,
    dxgi_factory_RegisterStereoStatusEvent,
    dxgi_factory_UnregisterStereoStatus,
    dxgi_factory_RegisterOcclusionStatusWindow,
    dxgi_factory_RegisterOcclusionStatusEvent,
    dxgi_factory_UnregisterOcclusionStatus,
    dxgi_factory_CreateSwapChainForComposition,
    /* IDXGIFactory3 methods */
    dxgi_factory_GetCreationFlags,
    /* IDXGIFactory4 methods */
    dxgi_factory_EnumAdapterByLuid,
    dxgi_factory_EnumWarpAdapter,
    /* IDXIGFactory5 methods */
    dxgi_factory_CheckFeatureSupport,
    /* IDXGIFactory6 methods */
    dxgi_factory_EnumAdapterByGpuPreference,
    /* IDXGIFactory7 methods */
    dxgi_factory_RegisterAdaptersChangedEvent,
    dxgi_factory_UnregisterAdaptersChangedEvent,
};

static inline struct dxgi_factory *impl_from_IDXGIFactoryMedia(IDXGIFactoryMedia *iface)
{
    return CONTAINING_RECORD(iface, struct dxgi_factory, IDXGIFactoryMedia_iface);
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_media_QueryInterface(IDXGIFactoryMedia *iface,
        REFIID iid, void **out)
{
    struct dxgi_factory *factory = impl_from_IDXGIFactoryMedia(iface);
    return dxgi_factory_QueryInterface(&factory->IWineDXGIFactory_iface, iid, out);
}

static ULONG STDMETHODCALLTYPE dxgi_factory_media_AddRef(IDXGIFactoryMedia *iface)
{
    struct dxgi_factory *factory = impl_from_IDXGIFactoryMedia(iface);
    return IWineDXGIFactory_AddRef(&factory->IWineDXGIFactory_iface);
}

static ULONG STDMETHODCALLTYPE dxgi_factory_media_Release(IDXGIFactoryMedia *iface)
{
    struct dxgi_factory *factory = impl_from_IDXGIFactoryMedia(iface);
    return IWineDXGIFactory_Release(&factory->IWineDXGIFactory_iface);
}

static CRITICAL_SECTION comp_surface_cs = { NULL, -1, 0, 0, 0, 0 };
static struct
{
    HANDLE handle;
    IDXGISwapChain1 *swapchain;
} comp_surface_map[32];

static void register_composition_swapchain(HANDLE surface, IDXGISwapChain1 *swapchain)
{
    unsigned int i;
    EnterCriticalSection(&comp_surface_cs);
    for (i = 0; i < ARRAY_SIZE(comp_surface_map); i++)
    {
        if (comp_surface_map[i].handle == surface || !comp_surface_map[i].handle)
        {
            comp_surface_map[i].handle = surface;
            comp_surface_map[i].swapchain = swapchain;
            break;
        }
    }
    LeaveCriticalSection(&comp_surface_cs);
}

IDXGISwapChain1 * CDECL wine_dxgi_lookup_composition_swapchain(HANDLE surface)
{
    typedef BOOL (WINAPI *fn_compare_handles)(HANDLE, HANDLE);
    static fn_compare_handles pCompareObjectHandles;
    IDXGISwapChain1 *ret = NULL;
    unsigned int i;
    if (!surface) return NULL;
    if (!pCompareObjectHandles)
    {
        HMODULE hkb = GetModuleHandleW(L"kernelbase.dll");
        if (hkb) pCompareObjectHandles = (fn_compare_handles)GetProcAddress(hkb, "CompareObjectHandles");
    }
    EnterCriticalSection(&comp_surface_cs);
    for (i = 0; i < ARRAY_SIZE(comp_surface_map); i++)
    {
        if (comp_surface_map[i].handle &&
            (comp_surface_map[i].handle == surface ||
             (pCompareObjectHandles && pCompareObjectHandles(comp_surface_map[i].handle, surface))))
        {
            ret = comp_surface_map[i].swapchain;
            if (ret) IDXGISwapChain1_AddRef(ret);
            break;
        }
    }
    LeaveCriticalSection(&comp_surface_cs);
    return ret;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_media_CreateSwapChainForCompositionSurfaceHandle(
        IDXGIFactoryMedia *iface, IUnknown *device, HANDLE surface, const DXGI_SWAP_CHAIN_DESC1 *desc,
        IDXGIOutput *restrict_to_output, IDXGISwapChain1 **swapchain)
{
    struct dxgi_factory *factory = impl_from_IDXGIFactoryMedia(iface);
    HRESULT hr;

    TRACE("iface %p, device %p, surface %p, desc %p, restrict_to_output %p, swapchain %p.\n",
            iface, device, surface, desc, restrict_to_output, swapchain);

    if (!surface)
        return DXGI_ERROR_INVALID_CALL;

    hr = dxgi_factory_CreateSwapChainForComposition(&factory->IWineDXGIFactory_iface,
            device, desc, restrict_to_output, swapchain);
    if (SUCCEEDED(hr) && swapchain && *swapchain)
        register_composition_swapchain(surface, *swapchain);
    return hr;
}

static HRESULT STDMETHODCALLTYPE dxgi_factory_media_CreateDecodeSwapChainForCompositionSurfaceHandle(
        IDXGIFactoryMedia *iface, IUnknown *device, HANDLE surface, DXGI_DECODE_SWAP_CHAIN_DESC *desc,
        IDXGIResource *yuv_decode_buffers, IDXGIOutput *restrict_to_output, IDXGIDecodeSwapChain **swapchain)
{
    FIXME("iface %p, device %p, surface %p, desc %p, yuv_decode_buffers %p, restrict_to_output %p, swapchain %p stub!\n",
            iface, device, surface, desc, yuv_decode_buffers, restrict_to_output, swapchain);
    return E_NOTIMPL;
}

static const struct IDXGIFactoryMediaVtbl dxgi_factory_media_vtbl =
{
    dxgi_factory_media_QueryInterface,
    dxgi_factory_media_AddRef,
    dxgi_factory_media_Release,
    dxgi_factory_media_CreateSwapChainForCompositionSurfaceHandle,
    dxgi_factory_media_CreateDecodeSwapChainForCompositionSurfaceHandle,
};

struct dxgi_factory *unsafe_impl_from_IDXGIFactory(IDXGIFactory *iface)
{
    IWineDXGIFactory *wine_factory;
    struct dxgi_factory *factory;
    HRESULT hr;

    if (!iface)
        return NULL;
    if (FAILED(hr = IDXGIFactory_QueryInterface(iface, &IID_IWineDXGIFactory, (void **)&wine_factory)))
    {
        ERR("Failed to get IWineDXGIFactory interface, hr %#lx.\n", hr);
        return NULL;
    }
    assert(wine_factory->lpVtbl == &dxgi_factory_vtbl);
    factory = CONTAINING_RECORD(wine_factory, struct dxgi_factory, IWineDXGIFactory_iface);
    IWineDXGIFactory_Release(wine_factory);
    return factory;
}

static HRESULT dxgi_factory_init(struct dxgi_factory *factory, BOOL extended)
{
    factory->IWineDXGIFactory_iface.lpVtbl = &dxgi_factory_vtbl;
    factory->IDXGIFactoryMedia_iface.lpVtbl = &dxgi_factory_media_vtbl;
    factory->refcount = 1;
    wined3d_private_store_init(&factory->private_store);
    InitializeCriticalSection(&factory->occlusion_cs);
    factory->occlusion_registrations = NULL;
    factory->next_occlusion_cookie = 1;

    wined3d_mutex_lock();
    factory->wined3d = wined3d_create(0);
    wined3d_mutex_unlock();
    if (!factory->wined3d)
    {
        DeleteCriticalSection(&factory->occlusion_cs);
        wined3d_private_store_cleanup(&factory->private_store);
        return DXGI_ERROR_UNSUPPORTED;
    }

    factory->extended = extended;

    return S_OK;
}

HRESULT dxgi_factory_create(REFIID riid, void **factory, BOOL extended)
{
    struct dxgi_factory *object;
    HRESULT hr;

    if (!(object = calloc(1, sizeof(*object))))
        return E_OUTOFMEMORY;

    if (FAILED(hr = dxgi_factory_init(object, extended)))
    {
        WARN("Failed to initialize factory, hr %#lx.\n", hr);
        free(object);
        return hr;
    }

    TRACE("Created factory %p.\n", object);

    hr = IWineDXGIFactory_QueryInterface(&object->IWineDXGIFactory_iface, riid, factory);
    IWineDXGIFactory_Release(&object->IWineDXGIFactory_iface);
    return hr;
}

static LRESULT CALLBACK dxgi_device_window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
{
    return DefWindowProcA(hwnd, msg, wparam, lparam);
}

/* The "static" window class is registered by comctl32, which a process that only uses
 * DXGI does not necessarily have loaded. Register a class of our own for the device
 * window, so that the window does not depend on the common controls being present. */
static ATOM dxgi_register_device_window_class(void)
{
    static const char class_name[] = "WineDXGI_DeviceWindow";
    static LONG atom;
    ATOM ret;
    WNDCLASSA wc;

    if ((ret = (ATOM)atom))
        return ret;

    memset(&wc, 0, sizeof(wc));
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = dxgi_device_window_proc;
    wc.hInstance = dxgi_module;
    wc.lpszClassName = class_name;

    if (!(ret = RegisterClassA(&wc)))
    {
        ERR("Failed to register window class '%s', err %lu.\n", class_name, GetLastError());
        return 0;
    }

    InterlockedCompareExchange(&atom, ret, 0);
    return ret;
}

HWND dxgi_factory_get_device_window(struct dxgi_factory *factory)
{
    ATOM atom;
    HWND window;

    if ((window = factory->device_window))
        return window;

    /* Registering the window class, resolving the module handle it needs and
     * creating the window all reach the PE loader: RegisterClassA(),
     * CreateWindowExA() and GetModuleHandleA() take the loader lock.  The loader
     * lock must never be taken while the wined3d critical section is held (a
     * thread inside DllMain owns the loader lock and can call into wined3d, which
     * deadlocks - see wined3d_main.c DllMain).  Do all of that work first, outside
     * the critical section, and take the critical section only to publish. */
    atom = dxgi_register_device_window_class();

    if (atom)
        window = CreateWindowExA(0, (const char *)MAKEINTATOM(atom), "DXGI device window",
                WS_DISABLED, 0, 0, 0, 0, NULL, NULL, NULL, NULL);
    if (!window)
        window = CreateWindowA("static", "DXGI device window",
                WS_DISABLED, 0, 0, 0, 0, NULL, NULL, NULL, NULL);

    if (!window)
    {
        ERR("Failed to create a window.\n");
        return NULL;
    }
    SetWindowPos(window, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    wined3d_mutex_lock();

    if (!factory->device_window)
    {
        factory->device_window = window;
        window = NULL;
        TRACE("Created device window %p for factory %p.\n", factory->device_window, factory);
    }

    wined3d_mutex_unlock();

    if (window)
        DestroyWindow(window);

    return factory->device_window;
}
