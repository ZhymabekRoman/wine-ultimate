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
 */

#ifndef __WINE_DXGI_PRIVATE_H
#define __WINE_DXGI_PRIVATE_H

#include "wine/debug.h"

#include <assert.h>

#define COBJMACROS
#include "winbase.h"
#include "wingdi.h"
#include "winuser.h"
#include "objbase.h"
#include "winnls.h"

#include "dxgi1_6.h"
#include "d3d10_1.h"
#include "d3d11_4.h"
#include "d3d12.h"
#ifdef DXGI_INIT_GUID
#include "initguid.h"
#endif
#include "wine/wined3d.h"
#include "wine/winedxgi.h"

enum dxgi_frame_latency
{
    DXGI_FRAME_LATENCY_MAX     = 16,
};

/* Layered device */
enum dxgi_device_layer_id
{
    DXGI_DEVICE_LAYER_DEBUG1        = 0x8,
    DXGI_DEVICE_LAYER_THREAD_SAFE   = 0x10,
    DXGI_DEVICE_LAYER_DEBUG2        = 0x20,
    DXGI_DEVICE_LAYER_SWITCH_TO_REF = 0x30,
    DXGI_DEVICE_LAYER_D3D10_DEVICE  = 0xffffffff,
};

struct layer_get_size_args
{
    DWORD unknown0;
    DWORD unknown1;
    DWORD *unknown2;
    DWORD *unknown3;
    IDXGIAdapter *adapter;
    WORD interface_major;
    WORD interface_minor;
    WORD version_build;
    WORD version_revision;
};

struct dxgi_device_layer
{
    enum dxgi_device_layer_id id;
    HRESULT (WINAPI *init)(enum dxgi_device_layer_id id, DWORD *count, DWORD *values);
    UINT (WINAPI *get_size)(enum dxgi_device_layer_id id, struct layer_get_size_args *args, DWORD unknown0);
    HRESULT (WINAPI *create)(enum dxgi_device_layer_id id, void **layer_base, DWORD unknown0,
            void *device_object, REFIID riid, void **device_layer);
};

/* TRACE helper functions */
const char *debug_dxgi_format(DXGI_FORMAT format);
const char *debug_dxgi_mode(const DXGI_MODE_DESC *desc);
const char *debug_dxgi_mode1(const DXGI_MODE_DESC1 *desc);
void dump_feature_levels(const D3D_FEATURE_LEVEL *feature_levels, unsigned int level_count);

DXGI_FORMAT dxgi_format_from_wined3dformat(enum wined3d_format_id format);
enum wined3d_format_id wined3dformat_from_dxgi_format(DXGI_FORMAT format);
void dxgi_sample_desc_from_wined3d(DXGI_SAMPLE_DESC *desc,
        enum wined3d_multisample_type wined3d_type, unsigned int wined3d_quality);
void wined3d_sample_desc_from_dxgi(enum wined3d_multisample_type *wined3d_type,
        unsigned int *wined3d_quality, const DXGI_SAMPLE_DESC *dxgi_desc);
void wined3d_display_mode_from_dxgi(struct wined3d_display_mode *wined3d_mode,
        const DXGI_MODE_DESC *mode);
void wined3d_display_mode_from_dxgi1(struct wined3d_display_mode *wined3d_mode,
        const DXGI_MODE_DESC1 *mode);
DXGI_USAGE dxgi_usage_from_wined3d_bind_flags(unsigned int wined3d_bind_flags);
unsigned int wined3d_bind_flags_from_dxgi_usage(DXGI_USAGE usage);
unsigned int dxgi_swapchain_flags_from_wined3d(unsigned int wined3d_flags);
unsigned int wined3d_swapchain_flags_from_dxgi(unsigned int flags);
HRESULT dxgi_get_output_from_window(IWineDXGIFactory *factory, HWND window, IDXGIOutput **dxgi_output)
       ;
HRESULT wined3d_swapchain_desc_from_dxgi(struct wined3d_swapchain_desc *wined3d_desc,
        IDXGIOutput *dxgi_containing_output, HWND window, const DXGI_SWAP_CHAIN_DESC1 *dxgi_desc,
        const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *dxgi_fullscreen_desc);

HRESULT dxgi_get_private_data(struct wined3d_private_store *store,
        REFGUID guid, UINT *data_size, void *data);
HRESULT dxgi_set_private_data(struct wined3d_private_store *store,
        REFGUID guid, UINT data_size, const void *data);
HRESULT dxgi_set_private_data_interface(struct wined3d_private_store *store,
        REFGUID guid, const IUnknown *object);

/* IDXGIFactory */
struct dxgi_occlusion_registration;

struct dxgi_factory
{
    IWineDXGIFactory IWineDXGIFactory_iface;
    IDXGIFactoryMedia IDXGIFactoryMedia_iface;
    LONG refcount;
    struct wined3d_private_store private_store;
    struct wined3d *wined3d;
    BOOL extended;
    HWND device_window;
    CRITICAL_SECTION occlusion_cs;
    struct dxgi_occlusion_registration *occlusion_registrations;
    DWORD next_occlusion_cookie;
};

HRESULT dxgi_factory_create(REFIID riid, void **factory, BOOL extended);
HWND dxgi_factory_get_device_window(struct dxgi_factory *factory);

extern HMODULE dxgi_module;
struct dxgi_factory *unsafe_impl_from_IDXGIFactory(IDXGIFactory *iface);

/* IDXGIDevice */
struct dxgi_device
{
    IWineDXGIDevice IWineDXGIDevice_iface;
    IWineDXGISwapChainFactory IWineDXGISwapChainFactory_iface;
    IUnknown *child_layer;
    LONG refcount;
    struct wined3d_private_store private_store;
    struct wined3d_device *wined3d_device;
    struct wined3d_swapchain *implicit_swapchain;
    IWineDXGIAdapter *adapter;
};

HRESULT dxgi_device_init(struct dxgi_device *device, struct dxgi_device_layer *layer,
        IDXGIFactory *factory, IDXGIAdapter *adapter, unsigned int flags,
        const D3D_FEATURE_LEVEL *feature_levels, unsigned int level_count);

/* IDXGIOutput */
struct dxgi_output
{
    IDXGIOutput6 IDXGIOutput6_iface;
    LONG refcount;
    struct wined3d_output *wined3d_output;
    struct wined3d_private_store private_store;
    struct dxgi_adapter *adapter;
};

HRESULT dxgi_output_create(struct dxgi_adapter *adapter, unsigned int output_idx,
        struct dxgi_output **output);
struct dxgi_output *unsafe_impl_from_IDXGIOutput(IDXGIOutput *iface);

struct dxgi_output_duplication
{
    IDXGIOutputDuplication IDXGIOutputDuplication_iface;
    LONG refcount;
    struct dxgi_output *output;
    IUnknown *device;
    ID3D11Device *d3d11_device;
    ID3D11DeviceContext *device_context;
    ID3D11Texture2D *desktop_texture;
    IDXGIResource *desktop_resource;
    DXGI_OUTDUPL_DESC desc;
    struct wined3d_private_store private_store;
    RECT desktop_rect;
    unsigned int width;
    unsigned int height;
    BOOL frame_locked;
    LARGE_INTEGER last_present_time;
    HDC capture_dc;
    HBITMAP capture_bitmap;
    HGDIOBJ capture_old_object;
    void *capture_bits;
};

HRESULT dxgi_output_duplication_create(struct dxgi_output *output, IUnknown *device,
        REFIID riid, void **duplication);

/* IDXGIAdapter */
struct dxgi_adapter
{
    IWineDXGIAdapter IWineDXGIAdapter_iface;
    LONG refcount;
    struct wined3d_adapter *wined3d_adapter;
    struct wined3d_private_store private_store;
    UINT ordinal;
    struct dxgi_factory *factory;
};

HRESULT dxgi_adapter_create(struct dxgi_factory *factory, UINT ordinal,
        struct dxgi_adapter **adapter);
struct dxgi_adapter *unsafe_impl_from_IDXGIAdapter(IDXGIAdapter *iface);

/* IDXGISwapChain */
struct d3d11_swapchain
{
    IDXGISwapChain4 IDXGISwapChain4_iface;
    IUnknown IDXGISwapChainPartner_iface;
    LONG refcount;
    struct wined3d_private_store private_store;
    struct wined3d_swapchain *wined3d_swapchain;
    struct wined3d_swapchain_state_parent state_parent;
    IWineDXGIDevice *device;
    IWineDXGIFactory *factory;

    DXGI_SWAP_CHAIN_FULLSCREEN_DESC fullscreen_desc;
    IDXGIOutput *target;
    LONG present_count;
    LONG in_set_fullscreen_state;

    DXGI_SWAP_EFFECT swap_effect;
    UINT buffer_count;
    UINT dxgi_flags;
    UINT front_buffer_index;
    UINT back_buffer_index;
    UINT present_interval;
    BOOL flip_model;
    BOOL is_composition_surface;

    HANDLE shm_kmt_handle;
    HANDLE shm_map;
    void *shm_ptr;
    SIZE_T shm_size;
    struct wined3d_texture *shm_staging;
    UINT shm_width;
    UINT shm_height;
    struct wined3d_texture *zc_tex;
    HANDLE zc_nt_handle;
    UINT64 zc_vk_image;
    UINT64 zc_vk_memory;
    UINT64 zc_alloc_size;
    UINT zc_width;
    UINT zc_height;
    UINT zc_gen;
    BOOL zc_failed;
    DXGI_MATRIX_3X2_F matrix_transform;
    SRWLOCK snap_lock;
    ID3D11Texture2D *snap_tex[3];
    UINT snap_front;
    UINT snap_width;
    UINT snap_height;
    DXGI_FORMAT snap_format;
    BOOL snap_valid;
};

HRESULT d3d11_swapchain_init(struct d3d11_swapchain *swapchain, struct dxgi_device *device,
        struct wined3d_swapchain_desc *desc, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *fullscreen_desc, UINT dxgi_flags);
void d3d11_swapchain_mark_composition(IDXGISwapChain1 *iface);

HRESULT d3d12_swapchain_create(IWineDXGIFactory *factory, ID3D12CommandQueue *queue, HWND window,
        const DXGI_SWAP_CHAIN_DESC1 *swapchain_desc, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *fullscreen_desc,
        IDXGISwapChain1 **swapchain);

BOOL dxgi_validate_swapchain_desc(const DXGI_SWAP_CHAIN_DESC1 *desc);
BOOL dxgi_validate_swapchain_fullscreen_desc(const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *desc);

struct dxgi_runtime_desc
{
    UINT size;
    UINT version;
    UINT width;
    UINT height;
    DXGI_FORMAT format;
    UINT unknown_0;
    UINT unknown_1;
    UINT keyed_mutex;
    UINT mutex_handle;
    UINT sync_handle;
    UINT nt_shared;
    UINT unknown_2;
    UINT unknown_3;
    UINT unknown_4;
};

struct d3d11_runtime_desc
{
    struct dxgi_runtime_desc dxgi;
    D3D11_RESOURCE_DIMENSION dimension;
    union
    {
        D3D10_BUFFER_DESC d3d10_buf;
        D3D10_TEXTURE1D_DESC d3d10_1d;
        D3D10_TEXTURE2D_DESC d3d10_2d;
        D3D10_TEXTURE3D_DESC d3d10_3d;
        D3D11_BUFFER_DESC d3d11_buf;
        D3D11_TEXTURE1D_DESC d3d11_1d;
        D3D11_TEXTURE2D_DESC d3d11_2d;
        D3D11_TEXTURE3D_DESC d3d11_3d;
    };
    UINT owner_pid;
    UINT64 owner_resource;
};

HRESULT dxgi_resource_create_composition_handle(IDXGIResource1 *iface, HANDLE *handle);
HANDLE dxgi_resource_get_existing_kmt_handle(IDXGIResource1 *iface);

static inline BOOL is_kmt_handle(HANDLE h)
{
    return ((ULONG_PTR)h & 0xc0000000) != 0;
}

/* IDXGISurface/IDXGIResource */
struct dxgi_resource
{
    IDXGISurface2 IDXGISurface2_iface;
    IDXGIResource1 IDXGIResource1_iface;
    IUnknown IUnknown_iface;
    IUnknown *outer_unknown;
    LONG refcount;
    struct wined3d_private_store private_store;
    IDXGIDevice *device;
    IDXGIResource1 *parent_resource;
    struct wined3d_resource *wined3d_resource;
    unsigned int subresource_idx;
    HDC dc;
    UINT kmt_handle;
    HANDLE nt_handle;
};

HRESULT dxgi_resource_init(struct dxgi_resource *resource, IDXGIDevice *device,
        IUnknown *outer, BOOL needs_surface, struct wined3d_resource *wined3d_resource,
        IDXGIResource1 *parent_resource, unsigned int subresource_index);

#endif /* __WINE_DXGI_PRIVATE_H */
