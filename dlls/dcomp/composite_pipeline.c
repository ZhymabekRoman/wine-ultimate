/*
 * Copyright 2020 Nikolay Sivov for CodeWeavers
 * Copyright 2023 Zhiyi Zhang for CodeWeavers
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
#include <math.h>
#include <stdarg.h>
#include <string.h>

#define COBJMACROS
#include "windef.h"
#include "winbase.h"
#include "wingdi.h"
#include "winternl.h"
#include "objidl.h"
#include "dcomp_private.h"
#include "dxgi.h"
#include "d3d11_4.h"
#include "dcomp_shaders.h"
#include "wine/wined3d.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(dcomp);

struct composite_vs_data
{
    D3DMATRIX transform;
};

/*
 * Constant buffer for the composite blit pixel shader: premultiplied-alpha
 * opacity applied to the sampled pixel, and the visual's rectangle clip in
 * device-pixel coordinates (pixels whose centre falls outside are discarded).
 */
struct composite_blit_data
{
    FLOAT opacity;
    FLOAT replace_popup_black;
    FLOAT backdrop_radius;
    FLOAT pad;
    FLOAT clip_rect[4];         /* left, top, right, bottom */
    FLOAT backdrop_rect[4];     /* left, top, right, bottom in device pixels (0 if unused) */
    FLOAT popup_bg_color[4];    /* theme-aware popup backdrop color (RGB + 1.0) */
};

/*
 * Per-target zero-copy presentation swapchain. Its back buffer is the wined3d
 * texture that owns the target window's drawable; content is sampled into it
 * on the GPU and wined3d_swapchain_present() blits the drawable to the window
 * on the command stream thread, with no CPU staging readback. Recreated when
 * the producing device or the content size changes.
 */
static HRESULT ensure_composite_swapchain(struct composition_target *target,
        ID3D11Device *device, UINT width, UINT height)
{
    static IDXGIFactory2 *factory;
    DXGI_SWAP_CHAIN_DESC1 desc;
    HRESULT hr;

    if (width < 1)
        width = 1;
    if (height < 1)
        height = 1;

    if (target->composite_swapchain && target->composite_device == device
            && target->composite_width == width && target->composite_height == height)
        return S_OK;

    if (target->composite_context)
    {
        ID3D11DeviceContext_OMSetRenderTargets(target->composite_context, 0, NULL, NULL);
        ID3D11DeviceContext_Flush(target->composite_context);
    }
    if (device)
    {
        ID3D11DeviceContext *imm_ctx = NULL;
        ID3D11Device_GetImmediateContext(device, &imm_ctx);
        if (imm_ctx)
        {
            ID3D11DeviceContext_OMSetRenderTargets(imm_ctx, 0, NULL, NULL);
            ID3D11DeviceContext_Flush(imm_ctx);
            ID3D11DeviceContext_Release(imm_ctx);
        }
    }
    if (target->composite_rtv)
    {
        ID3D11RenderTargetView_Release(target->composite_rtv);
        target->composite_rtv = NULL;
    }
    if (target->composite_swapchain && target->composite_device == device)
    {
        hr = IDXGISwapChain1_ResizeBuffers(target->composite_swapchain, 0, width, height,
                DXGI_FORMAT_B8G8R8A8_UNORM, 0);
        if (SUCCEEDED(hr))
        {
            target->composite_width = width;
            target->composite_height = height;
            if (target->composite_hwnd && IsWindow(target->composite_hwnd))
                SetWindowPos(target->composite_hwnd, target->topmost ? HWND_TOP : HWND_BOTTOM, 0, 0, (int)width, (int)height,
                        SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_ASYNCWINDOWPOS);
            return S_OK;
        }
    }
    if (target->composite_swapchain)
    {
        IDXGISwapChain1_Release(target->composite_swapchain);
        target->composite_swapchain = NULL;
        ID3D11Device_Release(target->composite_device);
        target->composite_device = NULL;
    }

    if (!factory && FAILED(hr = CreateDXGIFactory1(&IID_IDXGIFactory2, (void **)&factory)))
    {
        ERR("Failed to create DXGI factory, hr %#lx.\n", hr);
        return hr;
    }

    if (target->composite_hwnd && IsWindow(target->composite_hwnd))
        SetWindowPos(target->composite_hwnd, target->topmost ? HWND_TOP : HWND_BOTTOM, 0, 0, (int)width, (int)height,
                SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_ASYNCWINDOWPOS);

    memset(&desc, 0, sizeof(desc));
    desc.Width = width;
    desc.Height = height;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferCount = 2;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.Flags = 0;
    hr = IDXGIFactory2_CreateSwapChainForHwnd(factory, (IUnknown *)device,
            target->composite_hwnd ? target->composite_hwnd : target->hwnd,
            &desc, NULL, NULL, &target->composite_swapchain);
    if (FAILED(hr))
    {
        ERR("Failed to create composite swapchain, hr %#lx.\n", hr);
        return hr;
    }

    ID3D11Device_AddRef(device);
    target->composite_device = device;
    target->composite_width = width;
    target->composite_height = height;
    return S_OK;
}

static HRESULT ensure_composite_pipeline(struct composition_target *target,
        ID3D11Device1 *d3d11_device)
{
    static const struct
    {
        struct { float x, y; } position;
        struct { float x, y; } texcoord;
    }
    quad[] =
    {
        {{-1.0f,  1.0f}, {0.0f, 0.0f}},   /* Top-Left */
        {{ 1.0f,  1.0f}, {1.0f, 0.0f}},   /* Top-Right */
        {{-1.0f, -1.0f}, {0.0f, 1.0f}},   /* Bottom-Left */
        {{ 1.0f, -1.0f}, {1.0f, 1.0f}},   /* Bottom-Right */
    };
    static const D3D11_INPUT_ELEMENT_DESC layout_desc[] =
    {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    D3D11_SUBRESOURCE_DATA resource_data;
    D3D11_BUFFER_DESC buffer_desc;
    D3D11_RASTERIZER_DESC rs_desc;
    D3D11_SAMPLER_DESC sampler_desc;
    HRESULT hr;

    if (target->composite_vs)
        return S_OK;

    if (FAILED(hr = ID3D11Device1_CreateVertexShader(d3d11_device, dcomp_composite_vs_dxbc,
            sizeof(dcomp_composite_vs_dxbc), NULL, &target->composite_vs)))
        return hr;
    if (FAILED(hr = ID3D11Device1_CreatePixelShader(d3d11_device, dcomp_composite_ps_dxbc,
            sizeof(dcomp_composite_ps_dxbc), NULL, &target->composite_ps)))
        return hr;
    if (FAILED(hr = ID3D11Device1_CreateInputLayout(d3d11_device, layout_desc, ARRAY_SIZE(layout_desc),
            dcomp_composite_vs_dxbc, sizeof(dcomp_composite_vs_dxbc),
            &target->composite_input_layout)))
        return hr;

    memset(&buffer_desc, 0, sizeof(buffer_desc));
    buffer_desc.ByteWidth = sizeof(struct composite_vs_data);
    buffer_desc.Usage = D3D11_USAGE_DEFAULT;
    buffer_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(hr = ID3D11Device1_CreateBuffer(d3d11_device, &buffer_desc, NULL, &target->composite_vs_cb)))
        return hr;

    buffer_desc.ByteWidth = sizeof(struct composite_blit_data);
    if (FAILED(hr = ID3D11Device1_CreateBuffer(d3d11_device, &buffer_desc, NULL, &target->composite_ps_cb)))
        return hr;

    buffer_desc.ByteWidth = sizeof(quad);
    buffer_desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    resource_data.pSysMem = quad;
    resource_data.SysMemPitch = 0;
    resource_data.SysMemSlicePitch = 0;
    if (FAILED(hr = ID3D11Device1_CreateBuffer(d3d11_device, &buffer_desc, &resource_data, &target->composite_vb)))
        return hr;

    memset(&rs_desc, 0, sizeof(rs_desc));
    rs_desc.FillMode = D3D11_FILL_SOLID;
    rs_desc.CullMode = D3D11_CULL_NONE;
    rs_desc.DepthClipEnable = TRUE;
    if (FAILED(hr = ID3D11Device1_CreateRasterizerState(d3d11_device, &rs_desc, &target->composite_rs)))
        return hr;

    {
        D3D11_BLEND_DESC blend_desc;
        memset(&blend_desc, 0, sizeof(blend_desc));
        blend_desc.RenderTarget[0].BlendEnable = TRUE;
        blend_desc.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
        blend_desc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        blend_desc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        blend_desc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        blend_desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        blend_desc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        blend_desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(hr = ID3D11Device1_CreateBlendState(d3d11_device, &blend_desc, &target->composite_bs)))
            return hr;
    }

    memset(&sampler_desc, 0, sizeof(sampler_desc));
    sampler_desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler_desc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_desc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler_desc.MinLOD = 0;
    sampler_desc.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(hr = ID3D11Device1_CreateSamplerState(d3d11_device, &sampler_desc, &target->composite_sampler)))
        return hr;

    return S_OK;
}

static ID3D11ShaderResourceView *get_or_create_visual_srv(struct composition_visual *visual,
        ID3D11Device1 *d3d11_device, ID3D11DeviceContext *d3d11_device_context,
        ID3D11Texture2D *src_texture)
{
    struct composition_surface *surf = NULL;
    ID3D11ShaderResourceView *srv = NULL;
    D3D11_TEXTURE2D_DESC src_desc;
    HRESULT hr;

    if (visual && visual->content && dcomp_is_equal_guid(&visual->content_iid, &IID_IDCompositionSurface))
    {
        surf = unsafe_impl_from_IDCompositionSurface((IDCompositionSurface *)visual->content);
        if (surf && surf->cached_srv && surf->cached_srv_device == (ID3D11Device *)d3d11_device)
        {
            ID3D11ShaderResourceView_AddRef(surf->cached_srv);
            return surf->cached_srv;
        }
    }

    ID3D11Texture2D_GetDesc(src_texture, &src_desc);
    if ((src_desc.BindFlags & D3D11_BIND_SHADER_RESOURCE) && src_desc.SampleDesc.Count <= 1)
    {
        hr = ID3D11Device1_CreateShaderResourceView(d3d11_device, (ID3D11Resource *)src_texture, NULL, &srv);
        if (SUCCEEDED(hr))
        {
            if (surf)
            {
                if (surf->cached_srv)
                    ID3D11ShaderResourceView_Release(surf->cached_srv);
                if (surf->cached_srv_device)
                    ID3D11Device_Release(surf->cached_srv_device);
                surf->cached_srv = srv;
                ID3D11ShaderResourceView_AddRef(srv);
                surf->cached_srv_device = (ID3D11Device *)d3d11_device;
                ID3D11Device_AddRef(surf->cached_srv_device);
            }
            return srv;
        }
    }

    /* Foreign swapchain/surface without D3D11_BIND_SHADER_RESOURCE (or MSAA):
     * maintain a single persistent SRV-capable texture on the visual instead of
     * allocating and destroying a staging texture or falling back to raw copy. */
    if (!visual)
        return NULL;

    if (!visual->cached_copy_tex || visual->cached_copy_device != (ID3D11Device *)d3d11_device
            || visual->cached_copy_width != src_desc.Width
            || visual->cached_copy_height != src_desc.Height
            || visual->cached_copy_format != src_desc.Format)
    {
        D3D11_TEXTURE2D_DESC copy_desc;

        if (visual->cached_copy_srv)
        {
            ID3D11ShaderResourceView_Release(visual->cached_copy_srv);
            visual->cached_copy_srv = NULL;
        }
        if (visual->cached_copy_tex)
        {
            ID3D11Texture2D_Release(visual->cached_copy_tex);
            visual->cached_copy_tex = NULL;
        }
        if (visual->cached_copy_device)
        {
            ID3D11Device_Release(visual->cached_copy_device);
            visual->cached_copy_device = NULL;
        }

        memset(&copy_desc, 0, sizeof(copy_desc));
        copy_desc.Width = src_desc.Width;
        copy_desc.Height = src_desc.Height;
        copy_desc.MipLevels = 1;
        copy_desc.ArraySize = 1;
        copy_desc.Format = src_desc.Format;
        copy_desc.SampleDesc.Count = 1;
        copy_desc.Usage = D3D11_USAGE_DEFAULT;
        copy_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        hr = ID3D11Device1_CreateTexture2D(d3d11_device, &copy_desc, NULL, &visual->cached_copy_tex);
        if (FAILED(hr))
            return NULL;

        hr = ID3D11Device1_CreateShaderResourceView(d3d11_device,
                (ID3D11Resource *)visual->cached_copy_tex, NULL, &visual->cached_copy_srv);
        if (FAILED(hr))
        {
            ID3D11Texture2D_Release(visual->cached_copy_tex);
            visual->cached_copy_tex = NULL;
            return NULL;
        }

        visual->cached_copy_device = (ID3D11Device *)d3d11_device;
        ID3D11Device_AddRef(visual->cached_copy_device);
        visual->cached_copy_width = src_desc.Width;
        visual->cached_copy_height = src_desc.Height;
        visual->cached_copy_format = src_desc.Format;
    }

    if (src_desc.SampleDesc.Count > 1)
        ID3D11DeviceContext_ResolveSubresource(d3d11_device_context,
                (ID3D11Resource *)visual->cached_copy_tex, 0,
                (ID3D11Resource *)src_texture, 0, src_desc.Format);
    else
        ID3D11DeviceContext_CopySubresourceRegion(d3d11_device_context,
                (ID3D11Resource *)visual->cached_copy_tex, 0, 0, 0, 0,
                (ID3D11Resource *)src_texture, 0, NULL);

    ID3D11ShaderResourceView_AddRef(visual->cached_copy_srv);
    return visual->cached_copy_srv;
}

/*
 * One GPU pass: sample 'src_texture' (any 32-bit format; the output merger
 * converts to the back buffer's B8G8R8A8) into the composite swapchain back
 * buffer, multiplying by the visual opacity and discarding pixels outside the
 * visual's rectangle clip. Falls back to a plain GPU CopySubresourceRegion
 * only when even a cached SRV copy texture cannot be created.
 */
BOOL apps_use_light_theme(void)
{
    static LONG cached = -1;
    LONG val = InterlockedCompareExchange(&cached, -1, -1);
    HANDLE hkcu, hkey;
    OBJECT_ATTRIBUTES attr;
    UNICODE_STRING subkey, name;
    char buf[sizeof(KEY_VALUE_PARTIAL_INFORMATION) + sizeof(DWORD)];
    KEY_VALUE_PARTIAL_INFORMATION *info = (KEY_VALUE_PARTIAL_INFORMATION *)buf;
    ULONG len = 0;
    BOOL light = TRUE;

    if (val != -1)
        return val != 0;

    if (!RtlOpenCurrentUser(KEY_READ, &hkcu))
    {
        RtlInitUnicodeString(&subkey, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize");
        InitializeObjectAttributes(&attr, &subkey, OBJ_CASE_INSENSITIVE, hkcu, NULL);
        if (!NtOpenKey(&hkey, KEY_READ, &attr))
        {
            RtlInitUnicodeString(&name, L"AppsUseLightTheme");
            if (!NtQueryValueKey(hkey, &name, KeyValuePartialInformation, buf, sizeof(buf), &len)
                    && info->Type == REG_DWORD && info->DataLength == sizeof(DWORD))
            {
                DWORD dword_val = *(const DWORD *)info->Data;
                light = (dword_val != 0);
            }
            NtClose(hkey);
        }
        NtClose(hkcu);
    }

    InterlockedExchange(&cached, light ? 1 : 0);
    return light;
}

static HRESULT composite_surface_to_backbuffer(struct composition_target *target,
        struct composition_visual *visual,
        ID3D11Device1 *d3d11_device, ID3D11DeviceContext *d3d11_device_context,
        ID3D11Texture2D *src_texture, UINT src_width, UINT src_height,
        UINT dst_width, UINT dst_height, const D3DMATRIX *proj_matrix,
        float opacity, const D2D_RECT_F *clip_rect,
        BOOL has_backdrop_clip, const D2D_RECT_F *backdrop_clip, float backdrop_radius,
        BOOL clear, POINT copy_off)
{
    static const float transparent_clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    static const float dark_clear[4] = {0.125f, 0.125f, 0.125f, 1.0f};
    static const float light_clear[4] = {0.953f, 0.953f, 0.953f, 1.0f};
    DWORD ex_style = target->hwnd ? GetWindowLongW(target->hwnd, GWL_EXSTYLE) : 0;
    DWORD style = target->hwnd ? GetWindowLongW(target->hwnd, GWL_STYLE) : 0;
    const float *clear_color = ((ex_style & WS_EX_NOREDIRECTIONBITMAP) && (style & WS_POPUP))
            ? transparent_clear : (apps_use_light_theme() ? light_clear : dark_clear);
    struct composite_vs_data vs_data;
    struct composite_blit_data blit_data;
    ID3D11ShaderResourceView *srv = NULL;
    ID3D11RenderTargetView *rtv = NULL;
    ID3D11Texture2D *backbuffer = NULL;
    D3D11_VIEWPORT viewport;
    unsigned int stride = sizeof(float) * 4, offset = 0;
    IDXGISwapChain1 *swapchain;
    HRESULT hr;

    swapchain = target->composite_swapchain;
    if (!swapchain)
        return E_FAIL;

    if (target->composite_rtv)
    {
        rtv = target->composite_rtv;
        ID3D11RenderTargetView_AddRef(rtv);
    }
    else
    {
        if (FAILED(hr = IDXGISwapChain1_GetBuffer(swapchain, 0, &IID_ID3D11Texture2D, (void **)&backbuffer)))
        {
            ERR("Failed to get composite back buffer, hr %#lx.\n", hr);
            return hr;
        }
        hr = ID3D11Device1_CreateRenderTargetView(d3d11_device, (ID3D11Resource *)backbuffer, NULL, &rtv);
        ID3D11Texture2D_Release(backbuffer);
        if (FAILED(hr))
        {
            ERR("Failed to create composite render target view, hr %#lx.\n", hr);
            return hr;
        }
        target->composite_rtv = rtv;
        ID3D11RenderTargetView_AddRef(rtv);
    }

    if ((srv = get_or_create_visual_srv(visual, d3d11_device, d3d11_device_context, src_texture))
            && SUCCEEDED(hr = ensure_composite_pipeline(target, d3d11_device)))
    {
        vs_data.transform = *proj_matrix;
        blit_data.opacity = opacity;
        blit_data.replace_popup_black = ((ex_style & WS_EX_NOREDIRECTIONBITMAP) && (style & WS_POPUP)) ? 1.0f : 0.0f;
        blit_data.backdrop_radius = has_backdrop_clip ? backdrop_radius : 0.0f;
        blit_data.pad = 0.0f;
        blit_data.clip_rect[0] = clip_rect ? clip_rect->left : 0.0f;
        blit_data.clip_rect[1] = clip_rect ? clip_rect->top : 0.0f;
        blit_data.clip_rect[2] = clip_rect ? clip_rect->right : (FLOAT)dst_width;
        blit_data.clip_rect[3] = clip_rect ? clip_rect->bottom : (FLOAT)dst_height;
        if ((ex_style & WS_EX_NOREDIRECTIONBITMAP) && (style & WS_POPUP) && has_backdrop_clip && backdrop_clip)
        {
            blit_data.backdrop_rect[0] = backdrop_clip->left;
            blit_data.backdrop_rect[1] = backdrop_clip->top;
            blit_data.backdrop_rect[2] = backdrop_clip->right;
            blit_data.backdrop_rect[3] = backdrop_clip->bottom;
        }
        else
        {
            blit_data.backdrop_rect[0] = blit_data.backdrop_rect[1] = 0.0f;
            blit_data.backdrop_rect[2] = blit_data.backdrop_rect[3] = 0.0f;
        }
        if ((ex_style & WS_EX_NOREDIRECTIONBITMAP) && (style & WS_POPUP))
            TRACE("DCOMP: popup blit hwnd %p style %#lx ex %#lx has_bd %u bd=(%.1f,%.1f)-(%.1f,%.1f) r=%.1f\n",
                    target->hwnd, style, ex_style, has_backdrop_clip,
                    blit_data.backdrop_rect[0], blit_data.backdrop_rect[1],
                    blit_data.backdrop_rect[2], blit_data.backdrop_rect[3],
                    blit_data.backdrop_radius);
        if (apps_use_light_theme())
        {
            blit_data.popup_bg_color[0] = 0.976f;
            blit_data.popup_bg_color[1] = 0.976f;
            blit_data.popup_bg_color[2] = 0.976f;
            blit_data.popup_bg_color[3] = 1.0f;
        }
        else
        {
            blit_data.popup_bg_color[0] = 0.173f;
            blit_data.popup_bg_color[1] = 0.173f;
            blit_data.popup_bg_color[2] = 0.173f;
            blit_data.popup_bg_color[3] = 1.0f;
        }

        ID3D11DeviceContext_UpdateSubresource(d3d11_device_context,
                (ID3D11Resource *)target->composite_vs_cb, 0, NULL, &vs_data, 0, 0);
        ID3D11DeviceContext_UpdateSubresource(d3d11_device_context,
                (ID3D11Resource *)target->composite_ps_cb, 0, NULL, &blit_data, 0, 0);

        ID3D11DeviceContext_OMSetRenderTargets(d3d11_device_context, 1, &rtv, NULL);
        if (clear)
            ID3D11DeviceContext_ClearRenderTargetView(d3d11_device_context, rtv, clear_color);
        if (target->composite_bs && (!visual || !visual->is_shared_proxy))
            ID3D11DeviceContext_OMSetBlendState(d3d11_device_context, target->composite_bs, NULL, 0xffffffff);
        else
            ID3D11DeviceContext_OMSetBlendState(d3d11_device_context, NULL, NULL, 0xffffffff);
        ID3D11DeviceContext_RSSetState(d3d11_device_context, target->composite_rs);
        ID3D11DeviceContext_PSSetShaderResources(d3d11_device_context, 0, 1, &srv);
        ID3D11DeviceContext_PSSetSamplers(d3d11_device_context, 0, 1, &target->composite_sampler);
        ID3D11DeviceContext_VSSetConstantBuffers(d3d11_device_context, 0, 1, &target->composite_vs_cb);
        ID3D11DeviceContext_PSSetConstantBuffers(d3d11_device_context, 0, 1, &target->composite_ps_cb);
        ID3D11DeviceContext_IASetInputLayout(d3d11_device_context, target->composite_input_layout);
        ID3D11DeviceContext_IASetPrimitiveTopology(d3d11_device_context, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        ID3D11DeviceContext_IASetVertexBuffers(d3d11_device_context, 0, 1, &target->composite_vb, &stride, &offset);
        ID3D11DeviceContext_VSSetShader(d3d11_device_context, target->composite_vs, NULL, 0);
        ID3D11DeviceContext_PSSetShader(d3d11_device_context, target->composite_ps, NULL, 0);
        viewport.TopLeftX = 0;
        viewport.TopLeftY = 0;
        viewport.Width = dst_width;
        viewport.Height = dst_height;
        viewport.MinDepth = 0;
        viewport.MaxDepth = 1;
        ID3D11DeviceContext_RSSetViewports(d3d11_device_context, 1, &viewport);
        ID3D11DeviceContext_Draw(d3d11_device_context, 4, 0);
        {
            ID3D11ShaderResourceView *null_srv = NULL;
            ID3D11DeviceContext_PSSetShaderResources(d3d11_device_context, 0, 1, &null_srv);
            ID3D11DeviceContext_OMSetRenderTargets(d3d11_device_context, 0, NULL, NULL);
            ID3D11DeviceContext_Flush(d3d11_device_context);
        }
        hr = S_OK;
        goto done;
    }

    /* Source not sampleable: one GPU copy, opacity/transform not applied. */
    hr = IDXGISwapChain1_GetBuffer(swapchain, 0, &IID_ID3D11Texture2D, (void **)&backbuffer);
    if (FAILED(hr))
    {
        ERR("Failed to get composite back buffer, hr %#lx.\n", hr);
        goto done;
    }
    {
        D3D11_BOX box = {0, 0, 0, min(src_width, dst_width), min(src_height, dst_height), 1};
        ID3D11DeviceContext_CopySubresourceRegion(d3d11_device_context, (ID3D11Resource *)backbuffer,
                0, copy_off.x, copy_off.y, 0, (ID3D11Resource *)src_texture, 0, &box);
    }
    ID3D11Texture2D_Release(backbuffer);
    hr = S_OK;

done:
    if (srv)
        ID3D11ShaderResourceView_Release(srv);
    if (rtv)
        ID3D11RenderTargetView_Release(rtv);
    return hr;
}

/*
 * Renders one frame into the window of 'target'. Must be called with dcomp_cs
 * released: it enters Direct3D and the window manager. The visual's opacity
 * (from its effect group) and rectangle clip are applied by the composite
 * pixel shader; 'pt' is the already accumulated visual offset chain, so each
 * visual of a composition tree updates only its own region of the window
 * instead of clobbering the whole drawable.
 */
BOOL do_composite_dxgi_surface(struct composition_target *target,
        struct composition_visual *visual,
        HWND target_hwnd, POINT pt,
        IDXGISurface *dxgi_surface,
        float opacity, const D2D_RECT_F *clip_rect,
        BOOL has_backdrop_clip, const D2D_RECT_F *backdrop_clip,
        float backdrop_radius,
        BOOL has_transform, const D3DMATRIX *world_transform,
        BOOL *out_culled)
{
    LARGE_INTEGER qpc_start, qpc_end, qpc_freq;
    ID3DDeviceContextState *state = NULL, *old_state = NULL;
    ID3D11DeviceContext1 *d3d11_device_context1 = NULL;
    ID3D11DeviceContext *d3d11_device_context = NULL;
    ID3D11Multithread *multithread = NULL;
    IDXGIKeyedMutex *keyed_mutex = NULL;
    struct wined3d_swapchain *wined3d_swapchain;
    DXGI_SURFACE_DESC surface_desc;
    ID3D11Device1 *d3d11_device = NULL;
    ID3D11Texture2D *texture = NULL;
    HWND root_hwnd = NULL;
    POINT win_off = {0, 0};
    LONG dst_x, dst_y;
    UINT dst_w, dst_h;
    D3DMATRIX proj_matrix;
    D2D_RECT_F adjusted_clip;
    const D2D_RECT_F *effective_clip = NULL;
    BOOL use_proj_path;
    BOOL ok = FALSE;
    HRESULT hr;
    /* Single-pass mode: the back buffer covers the whole target window and
     * composite_target_end() presents it once for all visuals of this tick. */
    BOOL batch = target->composite_batch_active;
    UINT buf_w, buf_h;
    RECT root_client = {0, 0, 0, 0};

    static const D3D_FEATURE_LEVEL feature_levels[] =
    {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0,
    };

    if (out_culled)
        *out_culled = FALSE;

    QueryPerformanceCounter(&qpc_start);

    hr = IDXGISurface_GetDevice(dxgi_surface, &IID_ID3D11Device1, (void **)&d3d11_device);
    if (FAILED(hr))
    {
        ERR("Failed to get device, hr %#lx.\n", hr);
        goto done;
    }

    ID3D11Device1_GetImmediateContext(d3d11_device, &d3d11_device_context);
    if (FAILED(hr = ID3D11DeviceContext_QueryInterface(d3d11_device_context, &IID_ID3D11DeviceContext1,
                                                       (void **)&d3d11_device_context1)))
    {
        ERR("Failed to query ID3D11DeviceContext1, hr %#lx.\n", hr);
        goto done;
    }

    /* Use ID3D11Multithread to avoid conflicts with rendering in an another thread with the same
     * immediate ID3D11DeviceContext */
    hr = ID3D11DeviceContext_QueryInterface(d3d11_device_context, &IID_ID3D11Multithread, (void **)&multithread);
    if (FAILED(hr))
    {
        ERR("Failed to query ID3D11Multithread, hr %#lx.\n", hr);
        goto done;
    }

    if (SUCCEEDED(IDXGISurface_QueryInterface(dxgi_surface, &IID_IDXGIKeyedMutex, (void **)&keyed_mutex)))
    {
        hr = IDXGIKeyedMutex_AcquireSync(keyed_mutex, 0, 0);
        if (hr == (HRESULT)WAIT_TIMEOUT)
            hr = IDXGIKeyedMutex_AcquireSync(keyed_mutex, 1, 0);
        if (hr == (HRESULT)WAIT_TIMEOUT)
        {
            /* GPU producer is still rendering into the surface; skip composite tick without stalling CPU */
            IDXGIKeyedMutex_Release(keyed_mutex);
            keyed_mutex = NULL;
            goto done;
        }
    }

    ID3D11Multithread_SetMultithreadProtected(multithread, TRUE);
    ID3D11Multithread_Enter(multithread);

    /* Is this really necessary? anyway, just to be safe. The context state is
     * cached on the target: one per composite device, reused by every visual
     * of every frame. Creating it per visual allocates a full wined3d_state
     * object (and the driver state that goes with it) each time. */
    if (target->composite_state_device != d3d11_device)
    {
        if (target->composite_sampler)
            ID3D11SamplerState_Release(target->composite_sampler);
        if (target->composite_rs)
            ID3D11RasterizerState_Release(target->composite_rs);
        if (target->composite_vb)
            ID3D11Buffer_Release(target->composite_vb);
        if (target->composite_ps_cb)
            ID3D11Buffer_Release(target->composite_ps_cb);
        if (target->composite_vs_cb)
            ID3D11Buffer_Release(target->composite_vs_cb);
        if (target->composite_input_layout)
            ID3D11InputLayout_Release(target->composite_input_layout);
        if (target->composite_ps)
            ID3D11PixelShader_Release(target->composite_ps);
        if (target->composite_vs)
            ID3D11VertexShader_Release(target->composite_vs);
        target->composite_sampler = NULL;
        target->composite_rs = NULL;
        target->composite_vb = NULL;
        target->composite_ps_cb = NULL;
        target->composite_vs_cb = NULL;
        target->composite_input_layout = NULL;
        target->composite_ps = NULL;
        target->composite_vs = NULL;
        if (target->composite_state)
            ID3DDeviceContextState_Release(target->composite_state);
        if (target->composite_context1)
            ID3D11DeviceContext1_Release(target->composite_context1);
        if (target->composite_context)
            ID3D11DeviceContext_Release(target->composite_context);
        if (target->composite_state_device)
            ID3D11Device1_Release(target->composite_state_device);
        target->composite_state = NULL;
        target->composite_context1 = NULL;
        target->composite_context = NULL;
        ID3D11Device1_AddRef(d3d11_device);
        target->composite_state_device = d3d11_device;
    }
    if (!target->composite_state)
    {
        if (FAILED(hr = ID3D11Device1_CreateDeviceContextState(d3d11_device, 0, feature_levels,
                                                               ARRAY_SIZE(feature_levels), D3D11_SDK_VERSION,
                                                               &IID_ID3D11Device1, NULL, &target->composite_state)))
        {
            ERR("Failed to create device context state, hr %#lx.\n", hr);
            goto done;
        }
        ID3D11DeviceContext_AddRef(d3d11_device_context);
        target->composite_context = d3d11_device_context;
        ID3D11DeviceContext1_AddRef(d3d11_device_context1);
        target->composite_context1 = d3d11_device_context1;
    }
    state = target->composite_state;
    ID3DDeviceContextState_AddRef(state);
    ID3D11DeviceContext1_SwapDeviceContextState(d3d11_device_context1, state, &old_state);

    if (FAILED(hr = IDXGISurface_GetDesc(dxgi_surface, &surface_desc)))
    {
        ERR("Failed to get the dxgi surface description, hr %#lx.\n", hr);
        goto done;
    }

    if (!target_hwnd || !IsWindow(target_hwnd) || !IsWindowVisible(target_hwnd))
        goto done;

    {
        WCHAR class_name[64];
        RealGetWindowClassW(target_hwnd, class_name, ARRAY_SIZE(class_name));
        if (wcscmp(class_name, L"static") != 0)
        {
            root_hwnd = GetAncestor(target_hwnd, GA_ROOT);
            if (!root_hwnd)
                root_hwnd = target_hwnd;

            if (root_hwnd != target_hwnd)
            {
                MapWindowPoints(target_hwnd, root_hwnd, &win_off, 1);
                if (win_off.x <= -2000 || win_off.y <= -2000)
                    win_off.x = win_off.y = 0;
            }
        }
    }

    if (!root_hwnd || !IsWindow(root_hwnd))
        goto done;

    /* Batch mode: the back buffer is the size of the window client, the pixel
     * space the visual's projection matrix and clip rectangle are expressed
     * in. The per-visual (non-batch) path keeps the visual-sized back buffer. */
    if (batch)
    {
        GetClientRect(root_hwnd, &root_client);
        buf_w = root_client.right > 0 ? (UINT)root_client.right : surface_desc.Width;
        buf_h = root_client.bottom > 0 ? (UINT)root_client.bottom : surface_desc.Height;
    }
    else
    {
        buf_w = dst_w = surface_desc.Width;
        buf_h = dst_h = surface_desc.Height;
    }

    hr = IDXGISurface_QueryInterface(dxgi_surface, &IID_ID3D11Texture2D, (void **)&texture);
    if (FAILED(hr))
    {
        ERR("Failed to get a ID3D11Texture2D, hr %#lx.\n", hr);
        goto done;
    }

    use_proj_path = has_transform || clip_rect != NULL || pt.x < 0 || pt.y < 0
            || (world_transform && (world_transform->m[3][0] != (float)pt.x
                || world_transform->m[3][1] != (float)pt.y));

    if (use_proj_path)
    {
        D3DMATRIX win_shift, base_world, root_m;
        float corners_x[4] = {0.0f, (float)surface_desc.Width, 0.0f, (float)surface_desc.Width};
        float corners_y[4] = {0.0f, 0.0f, (float)surface_desc.Height, (float)surface_desc.Height};
        float min_x = 0.0f, min_y = 0.0f, max_x = 0.0f, max_y = 0.0f;
        BOOL valid_bounds = TRUE;
        RECT client_rect;
        int i;

        if (world_transform)
            base_world = *world_transform;
        else
        {
            dcomp_matrix_identity(&base_world);
            base_world.m[3][0] = (float)pt.x;
            base_world.m[3][1] = (float)pt.y;
        }

        dcomp_matrix_identity(&win_shift);
        win_shift.m[3][0] = (float)win_off.x;
        win_shift.m[3][1] = (float)win_off.y;
        dcomp_matrix_multiply(&root_m, &base_world, &win_shift);

        for (i = 0; i < 4; i++)
        {
            float cx = corners_x[i];
            float cy = corners_y[i];
            float x = cx * root_m.m[0][0] + cy * root_m.m[1][0] + root_m.m[3][0];
            float y = cx * root_m.m[0][1] + cy * root_m.m[1][1] + root_m.m[3][1];
            float w = cx * root_m.m[0][3] + cy * root_m.m[1][3] + root_m.m[3][3];
            if (w <= 1e-4f)
            {
                valid_bounds = FALSE;
                break;
            }
            x /= w;
            y /= w;
            if (i == 0 || x < min_x) min_x = x;
            if (i == 0 || y < min_y) min_y = y;
            if (i == 0 || x > max_x) max_x = x;
            if (i == 0 || y > max_y) max_y = y;
        }

        if (valid_bounds)
        {
            LONG left = (LONG)floorf(min_x);
            LONG top = (LONG)floorf(min_y);
            LONG right = (LONG)ceilf(max_x);
            LONG bottom = (LONG)ceilf(max_y);

            if (GetClientRect(root_hwnd, &client_rect) && client_rect.right > 0 && client_rect.bottom > 0)
            {
                if (left < 0) left = 0;
                if (top < 0) top = 0;
                if (right > client_rect.right) right = client_rect.right;
                if (bottom > client_rect.bottom) bottom = client_rect.bottom;
            }
            if (clip_rect)
            {
                LONG cl = (LONG)floorf(clip_rect->left + (float)win_off.x);
                LONG ct = (LONG)floorf(clip_rect->top + (float)win_off.y);
                LONG cr = (LONG)ceilf(clip_rect->right + (float)win_off.x);
                LONG cb = (LONG)ceilf(clip_rect->bottom + (float)win_off.y);
                if (left < cl) left = cl;
                if (top < ct) top = ct;
                if (right > cr) right = cr;
                if (bottom > cb) bottom = cb;
            }
            if (right <= left || bottom <= top)
            {
                if (out_culled)
                    *out_culled = TRUE;
                goto done;
            }

            dst_x = left;
            dst_y = top;
            dst_w = (UINT)(right - left);
            dst_h = (UINT)(bottom - top);
            if (dst_w > 4096) dst_w = 4096;
            if (dst_h > 4096) dst_h = 4096;
        }
        else
        {
            dst_x = pt.x + win_off.x;
            dst_y = pt.y + win_off.y;
            dst_w = surface_desc.Width;
            dst_h = surface_desc.Height;
        }

        if (clip_rect)
        {
            /* Batch: clip rectangle in window-client pixels. Per-visual: the
             * back buffer starts at the visual's region, so subtract it. */
            float off_x = (float)win_off.x - (batch ? 0.0f : (float)dst_x);
            float off_y = (float)win_off.y - (batch ? 0.0f : (float)dst_y);
            adjusted_clip.left = clip_rect->left + off_x;
            adjusted_clip.top = clip_rect->top + off_y;
            adjusted_clip.right = clip_rect->right + off_x;
            adjusted_clip.bottom = clip_rect->bottom + off_y;
            effective_clip = &adjusted_clip;
        }

        visual_get_transform_3d(visual, surface_desc.Width, surface_desc.Height, &root_m,
                batch ? 0.0f : (float)dst_x, batch ? 0.0f : (float)dst_y,
                (float)buf_w, (float)buf_h, &proj_matrix);
    }
    else
    {
        dst_x = pt.x + win_off.x;
        dst_y = pt.y + win_off.y;
        dst_w = surface_desc.Width;
        dst_h = surface_desc.Height;
        if (batch)
        {
            /* Pixel space is the whole window: bake the accumulated offset
             * into the world matrix (local transform, then shift to the
             * visual's window position) and map through the window-sized
             * viewport. */
            D3DMATRIX local_m, shift_m, world_m;
            visual_get_local_transform_3d(visual, &local_m);
            dcomp_matrix_identity(&shift_m);
            shift_m.m[3][0] = (float)dst_x;
            shift_m.m[3][1] = (float)dst_y;
            dcomp_matrix_multiply(&world_m, &local_m, &shift_m);
            visual_get_transform_3d(visual, surface_desc.Width, surface_desc.Height, &world_m,
                    0.0f, 0.0f, (float)buf_w, (float)buf_h, &proj_matrix);
        }
        else
            visual_get_transform_3d(visual, surface_desc.Width, surface_desc.Height, NULL,
                    0.0f, 0.0f, (float)dst_w, (float)dst_h, &proj_matrix);
    }

    if (batch && target->composite_batch_cleared && target->composite_device
            && target->composite_device != (ID3D11Device *)d3d11_device)
    {
        /* Cross-device visual in the same batch (e.g. XAML overlay on its own D3D11 device
         * composited over a SwapChainPanel 3D device): copy via staging into target->composite_device
         * so we preserve the already-drawn lower visuals in target->composite_swapchain. */
        D3D11_TEXTURE2D_DESC src_desc, stg_desc, dst_desc;
        ID3D11Texture2D *staging = NULL, *comp_tex = NULL;
        ID3D11Device1 *comp_dev1 = NULL;
        ID3D11DeviceContext *comp_ctx = NULL;
        D3D11_MAPPED_SUBRESOURCE mapped;

        ID3D11Texture2D_GetDesc(texture, &src_desc);
        stg_desc = src_desc;
        stg_desc.Usage = D3D11_USAGE_STAGING;
        stg_desc.BindFlags = 0;
        stg_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        stg_desc.MiscFlags = 0;
        stg_desc.MipLevels = 1;
        stg_desc.ArraySize = 1;
        stg_desc.SampleDesc.Count = 1;
        stg_desc.SampleDesc.Quality = 0;

        if (SUCCEEDED(ID3D11Device1_CreateTexture2D(d3d11_device, &stg_desc, NULL, &staging)))
        {
            ID3D11DeviceContext_CopySubresourceRegion(d3d11_device_context, (ID3D11Resource *)staging, 0,
                    0, 0, 0, (ID3D11Resource *)texture, 0, NULL);
            if (SUCCEEDED(ID3D11DeviceContext_Map(d3d11_device_context, (ID3D11Resource *)staging, 0,
                    D3D11_MAP_READ, 0, &mapped)))
            {
                D3D11_SUBRESOURCE_DATA init_data = { mapped.pData, mapped.RowPitch, mapped.DepthPitch };
                dst_desc = stg_desc;
                dst_desc.Usage = D3D11_USAGE_DEFAULT;
                dst_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                dst_desc.CPUAccessFlags = 0;
                if (SUCCEEDED(ID3D11Device_CreateTexture2D(target->composite_device, &dst_desc, &init_data, &comp_tex)))
                {
                    if (SUCCEEDED(ID3D11Device_QueryInterface(target->composite_device, &IID_ID3D11Device1, (void **)&comp_dev1)))
                    {
                        ID3D11Device_GetImmediateContext(target->composite_device, &comp_ctx);
                        hr = composite_surface_to_backbuffer(target, NULL, comp_dev1, comp_ctx,
                                comp_tex, surface_desc.Width, surface_desc.Height, buf_w, buf_h,
                                &proj_matrix, opacity, effective_clip,
                                has_backdrop_clip, backdrop_clip, backdrop_radius,
                                FALSE, (POINT){dst_x, dst_y});
                        if (comp_ctx) ID3D11DeviceContext_Release(comp_ctx);
                        ID3D11Device1_Release(comp_dev1);
                    }
                    ID3D11Texture2D_Release(comp_tex);
                }
                ID3D11DeviceContext_Unmap(d3d11_device_context, (ID3D11Resource *)staging, 0);
            }
            ID3D11Texture2D_Release(staging);
        }
        if (SUCCEEDED(hr))
        {
            RECT r;
            SetRect(&r, dst_x, dst_y, dst_x + (LONG)dst_w, dst_y + (LONG)dst_h);
            UnionRect(&target->composite_batch_rect, &target->composite_batch_rect, &r);
            target->composite_root_hwnd = root_hwnd;
            ok = TRUE;
        }
        goto done;
    }

    if (FAILED(hr = ensure_composite_swapchain(target, (ID3D11Device *)d3d11_device,
            batch ? buf_w : dst_w, batch ? buf_h : dst_h)))
    {
        ERR("Failed to ensure composite swapchain, hr %#lx.\n", hr);
        goto done;
    }

    if (FAILED(hr = composite_surface_to_backbuffer(target, visual, d3d11_device, d3d11_device_context,
            texture, surface_desc.Width, surface_desc.Height, batch ? buf_w : dst_w,
            batch ? buf_h : dst_h, &proj_matrix, opacity, effective_clip,
            has_backdrop_clip, backdrop_clip, backdrop_radius,
            !batch || !target->composite_batch_cleared,
            batch ? (POINT){dst_x, dst_y} : (POINT){0, 0})))
    {
        ERR("Failed to blit surface to back buffer, hr %#lx.\n", hr);
        goto done;
    }

    if (batch)
    {
        /* Queue this visual's quad into the shared back buffer; the flush and
         * the single present for the whole target happen in
         * composite_target_end(). Track the union of the drawn regions. */
        RECT r;

        SetRect(&r, dst_x, dst_y, dst_x + (LONG)dst_w, dst_y + (LONG)dst_h);
        if (TRACE_ON(dcomp) && shared_proxy_probe_due())
        {
            /* Same time-gated probe budget as the shared-proxy surface hash:
             * classify the PRESENT-SIDE source surface (is the app's own
             * present path carrying Chromium pixels?) and stamp the tick so
             * the classification aligns with gate screenshots. */
            IDXGISurface *probe_surface;

            if (SUCCEEDED(IUnknown_QueryInterface(texture, &IID_IDXGISurface,
                    (void **)&probe_surface)))
            {
                unsigned long long probe = shared_proxy_probe_hash(probe_surface);

                TRACE("DCOMP: batch-draw source tick %u hash %08x dims %ux%u\n",
                        GetTickCount(), (unsigned)(probe >> 32),
                        (unsigned)(probe >> 16) & 0xffff, (unsigned)probe & 0xffff);
                IDXGISurface_Release(probe_surface);
            }
        }
        TRACE("DCOMP: batch-draw dst %ld,%ld %ux%u buf %ux%u use_proj %u m=[%.3f %.3f %.3f %.3f]\n",
                dst_x, dst_y, dst_w, dst_h, buf_w, buf_h, use_proj_path,
                world_transform ? world_transform->m[0][0] : 1.0f,
                world_transform ? world_transform->m[1][1] : 1.0f,
                world_transform ? world_transform->m[3][0] : 0.0f,
                world_transform ? world_transform->m[3][1] : 0.0f);
        UnionRect(&target->composite_batch_rect, &target->composite_batch_rect, &r);
        target->composite_batch_cleared = TRUE;
        target->composite_root_hwnd = root_hwnd;
        ok = TRUE;
        goto done;
    }

    ID3D11DeviceContext_Flush(d3d11_device_context);

    /* Present the back buffer region onto the window's drawable: the wined3d
     * command stream thread blits it on the GPU. dst_rect is this visual's
     * accumulated region so child visuals do not clobber each other. */
    if ((wined3d_swapchain = dxgi_get_wined3d_swapchain((struct IDXGISwapChain *)target->composite_swapchain)))
    {
        RECT src_rect, dst_rect;

        SetRect(&src_rect, 0, 0, (LONG)dst_w, (LONG)dst_h);
        SetRect(&dst_rect, dst_x, dst_y, dst_x + (LONG)dst_w, dst_y + (LONG)dst_h);
        wined3d_swapchain_present(wined3d_swapchain, &src_rect, &dst_rect, root_hwnd, 0, 0);
        TRACE("DCOMP: presented frame %ux%u (src %ux%u) to root_hwnd %p (target hwnd %p at %ld,%ld)\n",
                dst_w, dst_h, surface_desc.Width, surface_desc.Height, root_hwnd, target_hwnd, dst_x, dst_y);
        ok = TRUE;
    }
    else
    {
        ERR("Failed to get wined3d swapchain for composite swapchain\n");
    }

done:
    if (texture)
        ID3D11Texture2D_Release(texture);
    if (d3d11_device_context1 && old_state)
    {
        ID3D11DeviceContext1_SwapDeviceContextState(d3d11_device_context1, old_state, NULL);
        ID3DDeviceContextState_Release(old_state);
    }
    if (state)
        ID3DDeviceContextState_Release(state);
    if (multithread)
    {
        ID3D11Multithread_Leave(multithread);
        ID3D11Multithread_Release(multithread);
    }
    if (d3d11_device_context1)
        ID3D11DeviceContext1_Release(d3d11_device_context1);
    if (d3d11_device_context)
        ID3D11DeviceContext_Release(d3d11_device_context);
    if (d3d11_device)
        ID3D11Device1_Release(d3d11_device);
    if (keyed_mutex)
    {
        IDXGIKeyedMutex_ReleaseSync(keyed_mutex, 0);
        IDXGIKeyedMutex_Release(keyed_mutex);
    }
    if (ok && TRACE_ON(dcomp))
    {
        QueryPerformanceCounter(&qpc_end);
        QueryPerformanceFrequency(&qpc_freq);
        if (qpc_freq.QuadPart)
            TRACE("DCOMP: do_composite_dxgi_surface %llu us\n",
                    (unsigned long long)((qpc_end.QuadPart - qpc_start.QuadPart) * 1000000ULL / qpc_freq.QuadPart));
    }
    return ok;
}
