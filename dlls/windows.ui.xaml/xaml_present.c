/* WinRT Windows.UI.Xaml.Window Visual Tree Composition & Frame Presentation
 *
 * Copyright (C) 2026 Wine project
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

#include <stdlib.h>
#include <string.h>

#include "private.h"
#include "app_private.h"
#include "uwp_abi_vtbls.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static IDCompositionDesktopDevice *global_dcomp_device;
static SRWLOCK g_dcomp_dev_lock = SRWLOCK_INIT;

static HRESULT xaml_get_or_create_dcomp_device( IDCompositionDesktopDevice **out_device )
{
    HRESULT hr = S_OK;
    AcquireSRWLockExclusive( &g_dcomp_dev_lock );
    /* IID_IDCompositionDevice2, NOT IID_IDCompositionDesktopDevice: the
     * {5f4633fe} QI now serves the real-Windows 10-slot ABI face for
     * external WinUI3 glue (cycle-65 clock crash: this in-tree caller got
     * the face and its fork-layout CreateVisual call landed on the face's
     * CheckDeviceState slot, writing TRUE into the visual slot).  The
     * IDCompositionDevice2 QI returns the same private object with the
     * fork's vtbl layout that every IDCompositionDesktopDevice-typed call
     * below expects. */
    if (!global_dcomp_device)
        hr = DCompositionCreateDevice2( NULL, &IID_IDCompositionDevice2, (void **)&global_dcomp_device );
    if (SUCCEEDED(hr) && global_dcomp_device && out_device)
    {
        *out_device = global_dcomp_device;
        IDCompositionDesktopDevice_AddRef( global_dcomp_device );
    }
    ReleaseSRWLockExclusive( &g_dcomp_dev_lock );
    return hr;
}

HRESULT xaml_create_dcomp_visual( IDCompositionVisual **out_visual )
{
    IDCompositionDesktopDevice *dev = NULL;
    HRESULT hr;

    if (!out_visual) return E_POINTER;
    *out_visual = NULL;

    hr = xaml_get_or_create_dcomp_device( &dev );
    if (FAILED(hr)) return hr;

    hr = IDCompositionDesktopDevice_CreateVisual( dev, (IDCompositionVisual2 **)out_visual );
    IDCompositionDesktopDevice_Release( dev );
    return hr;
}

volatile LONG g_xaml_window_dirty = 1;
__thread BOOL g_in_xaml_present;

static BOOL xaml_ensure_retained_surface( struct xaml_window *impl, UINT width, UINT height )
{
    BITMAPINFO bmi;
    HDC screen_dc;

    if (width == 0 || height == 0)
        return FALSE;
    if (impl->retained_dc && impl->retained_bmp &&
        impl->retained_width == width && impl->retained_height == height)
        return TRUE;

    if (impl->retained_dc)
    {
        if (impl->retained_old_bmp)
            SelectObject( impl->retained_dc, impl->retained_old_bmp );
        if (impl->retained_bmp)
            DeleteObject( impl->retained_bmp );
        DeleteDC( impl->retained_dc );
    }
    impl->retained_dc = NULL;
    impl->retained_bmp = NULL;
    impl->retained_old_bmp = NULL;
    impl->retained_bits = NULL;
    impl->retained_width = 0;
    impl->retained_height = 0;
    impl->retained_valid = FALSE;

    screen_dc = GetDC( NULL );
    impl->retained_dc = CreateCompatibleDC( screen_dc );
    if (screen_dc) ReleaseDC( NULL, screen_dc );
    if (!impl->retained_dc)
        return FALSE;

    memset( &bmi, 0, sizeof(bmi) );
    bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
    bmi.bmiHeader.biWidth = (LONG)width;
    bmi.bmiHeader.biHeight = -(LONG)height; /* top-down 32-bpp BGRA */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    impl->retained_bmp = CreateDIBSection( impl->retained_dc, &bmi, DIB_RGB_COLORS, &impl->retained_bits, NULL, 0 );
    if (!impl->retained_bmp || !impl->retained_bits)
    {
        if (impl->retained_bmp) DeleteObject( impl->retained_bmp );
        DeleteDC( impl->retained_dc );
        impl->retained_dc = NULL;
        impl->retained_bmp = NULL;
        impl->retained_bits = NULL;
        return FALSE;
    }
    impl->retained_old_bmp = (HBITMAP)SelectObject( impl->retained_dc, impl->retained_bmp );
    impl->retained_width = width;
    impl->retained_height = height;
    SetRect( &impl->dirty_rect, 0, 0, (int)width, (int)height );
    impl->has_dirty_rect = TRUE;
    return TRUE;
}

static void xaml_upload_retained_to_swapchain( struct xaml_window *impl, const RECT *dirty )
{
    ID3D11Texture2D *backbuf = NULL;
    D3D11_BOX box;
    UINT row_pitch;
    const BYTE *src;
    HRESULT hr;

    if (!impl->swapchain || !impl->d3d11_ctx || !impl->retained_bits || !impl->retained_valid)
        return;

    box.left = dirty && dirty->left >= 0 ? (UINT)dirty->left : 0;
    box.top = dirty && dirty->top >= 0 ? (UINT)dirty->top : 0;
    box.right = dirty && dirty->right > 0 && (UINT)dirty->right <= impl->retained_width ? (UINT)dirty->right : impl->retained_width;
    box.bottom = dirty && dirty->bottom > 0 && (UINT)dirty->bottom <= impl->retained_height ? (UINT)dirty->bottom : impl->retained_height;
    box.front = 0;
    box.back = 1;
    if (box.left >= box.right || box.top >= box.bottom)
        return;

    hr = IDXGISwapChain1_GetBuffer( impl->swapchain, 0, &IID_ID3D11Texture2D, (void **)&backbuf );
    if (SUCCEEDED(hr) && backbuf)
    {
        row_pitch = impl->retained_width * 4;
        src = (const BYTE *)impl->retained_bits + box.top * row_pitch + box.left * 4;
        ID3D11DeviceContext_UpdateSubresource( impl->d3d11_ctx, (ID3D11Resource *)backbuf, 0, &box, src, row_pitch, 0 );
        ID3D11Texture2D_Release( backbuf );
        IDXGISwapChain1_Present( impl->swapchain, 0, 0 );
    }
}

static BOOL xaml_render_retained_if_dirty( struct xaml_window *impl, HWND hwnd, UINT width, UINT height, RECT *out_dirty )
{
    BOOL dirty;
    BOOL size_changed;
    RECT upload_rc;

    if (width == 0 || height == 0)
        return FALSE;

    dirty = InterlockedExchange( &g_xaml_window_dirty, 0 ) != 0;
    size_changed = (!impl->retained_valid || impl->retained_width != width || impl->retained_height != height);
    if (!dirty && !size_changed)
    {
        if (out_dirty) SetRectEmpty( out_dirty );
        return FALSE;
    }

    if (!xaml_ensure_retained_surface( impl, width, height ))
        return FALSE;

    xaml_layout_render( hwnd, impl->retained_dc, (int)width, (int)height, impl->content );
    impl->retained_valid = TRUE;

    if (!size_changed && impl->has_dirty_rect && !IsRectEmpty( &impl->dirty_rect ))
    {
        upload_rc = impl->dirty_rect;
        if (upload_rc.left < 0) upload_rc.left = 0;
        if (upload_rc.top < 0) upload_rc.top = 0;
        if (upload_rc.right > (LONG)width) upload_rc.right = (LONG)width;
        if (upload_rc.bottom > (LONG)height) upload_rc.bottom = (LONG)height;
    }
    else
    {
        SetRect( &upload_rc, 0, 0, (int)width, (int)height );
    }
    impl->has_dirty_rect = FALSE;
    SetRectEmpty( &impl->dirty_rect );
    if (out_dirty) *out_dirty = upload_rc;
    return TRUE;
}

static SRWLOCK g_scp_lock = SRWLOCK_INIT;
static void *g_active_scp_elem = NULL;
static void *g_active_scp_swapchain = NULL;

void xaml_get_host_window_size( UINT *out_w, UINT *out_h )
{
    struct xaml_window *impl = xaml_window_get_current();
    UINT w = impl->width, h = impl->height;
    if (impl->target_hwnd && IsWindow( impl->target_hwnd ))
    {
        RECT rc;
        if (GetClientRect( impl->target_hwnd, &rc ) && rc.right > 0 && rc.bottom > 0)
        {
            w = (UINT)rc.right;
            h = (UINT)rc.bottom;
        }
    }
    if (w == 0) w = 1280;
    if (h == 0) h = 720;
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
}

BOOL xaml_has_active_swapchain_panel( void )
{
    return __atomic_load_n( &g_active_scp_swapchain, __ATOMIC_ACQUIRE ) != NULL;
}

void xaml_clear_active_swapchain_panel_elem( void *el )
{
    if (!el) return;
    AcquireSRWLockExclusive( &g_scp_lock );
    if (g_active_scp_elem == el)
    {
        g_active_scp_elem = NULL;
        __atomic_store_n( &g_active_scp_swapchain, NULL, __ATOMIC_RELEASE );
    }
    ReleaseSRWLockExclusive( &g_scp_lock );
}

void xaml_set_active_swapchain_panel( void *el, void *sc )
{
    struct xaml_window *impl = xaml_window_get_current();
    AcquireSRWLockExclusive( &g_scp_lock );
    g_active_scp_elem = sc ? el : NULL;
    __atomic_store_n( &g_active_scp_swapchain, sc, __ATOMIC_RELEASE );
    ReleaseSRWLockExclusive( &g_scp_lock );
    if (sc && impl->swapchain && !impl->swapchain_is_composition)
    {
        xaml_gpu_release_rtv();
        if (impl->d3d11_ctx)
            ID3D11DeviceContext_Flush( impl->d3d11_ctx );
        IDXGISwapChain1_Release( impl->swapchain );
        impl->swapchain = NULL;
        impl->gpu_active = FALSE;
        impl->gpu_rendered_once = FALSE;
        InterlockedExchange( &g_xaml_window_dirty, 1 );
        TRACE( "xaml_set_active_swapchain_panel: switched XAML swapchain to DComp overlay mode for sc=%p\n", sc );
    }
}

HRESULT xaml_attach_swapchain_panel_content( IUnknown *content, IDCompositionVisual2 **slot )
{
    struct xaml_window *impl = xaml_window_get_current();
    HRESULT hr;

    if (!slot) return E_POINTER;
    if (!impl->dcomp_device || !impl->dcomp_root_visual)
    {
        TRACE( "xaml_attach_swapchain_panel_content: dcomp not ready (dev=%p root=%p)\n",
               impl->dcomp_device, impl->dcomp_root_visual );
        return S_OK;
    }
    if (!impl->dcomp_target && impl->target_hwnd)
    {
        if (SUCCEEDED(IDCompositionDesktopDevice_CreateTargetForHwnd( impl->dcomp_device, impl->target_hwnd, TRUE, &impl->dcomp_target )) &&
            impl->dcomp_target)
        {
            IDCompositionTarget_SetRoot( impl->dcomp_target, (IDCompositionVisual *)impl->dcomp_root_visual );
        }
    }
    if (!*slot)
    {
        hr = IDCompositionDesktopDevice_CreateVisual( impl->dcomp_device, slot );
        if (FAILED(hr) || !*slot) return hr;
        /* Insert below all existing visuals (including XAML overlay visual) */
        IDCompositionVisual_AddVisual( (IDCompositionVisual *)impl->dcomp_root_visual,
                                       (IDCompositionVisual *)*slot, FALSE, NULL );
    }
    hr = IDCompositionVisual_SetContent( (IDCompositionVisual *)*slot, content );
    IDCompositionDesktopDevice_Commit( impl->dcomp_device );
    TRACE( "xaml_attach_swapchain_panel_content content=%p vis=%p hr=%#lx\n", content, *slot, hr );
    return hr;
}

HRESULT xaml_attach_swapchain_panel_handle( HANDLE h, IDCompositionVisual2 **slot )
{
    struct xaml_window *impl = xaml_window_get_current();
    IUnknown *surface = NULL;
    HRESULT hr;

    if (!slot) return E_POINTER;
    if (!impl->dcomp_device || !impl->dcomp_root_visual)
        return S_OK;
    if (h)
    {
        hr = IDCompositionDesktopDevice_CreateSurfaceFromHandle( impl->dcomp_device, h, &surface );
        if (FAILED(hr)) return hr;
    }
    hr = xaml_attach_swapchain_panel_content( surface, slot );
    if (surface) IUnknown_Release( surface );
    return hr;
}

void xaml_window_refresh_present( HWND hwnd )
{
    static LONG in_refresh;
    struct xaml_window *impl = xaml_window_get_current();
    UINT width, height;
    RECT rc;

    if (g_in_xaml_present || !impl->dcomp_device)
        return;
    if (InterlockedCompareExchange( &in_refresh, 1, 0 ) != 0)
        return;
    if (impl->swapchain && (!xaml_is_winui3() || impl->swapchain_is_composition))
    {
        HWND target = impl->target_hwnd && IsWindow( impl->target_hwnd ) ? impl->target_hwnd : hwnd;
        GetClientRect( target, &rc );
        width = rc.right > 0 ? (UINT)rc.right : impl->width;
        height = rc.bottom > 0 ? (UINT)rc.bottom : impl->height;
        if (width > 0 && height > 0)
        {
            if (impl->d3d11_dev && impl->d3d11_ctx &&
                xaml_layout_render_gpu( target, (int)width, (int)height, impl->content,
                                        impl->d3d11_dev, impl->d3d11_ctx, impl->swapchain ))
            {
                impl->gpu_active = TRUE;
                impl->gpu_rendered_once = TRUE;
            }
            else
            {
                RECT dirty_rc;
                if (xaml_render_retained_if_dirty( impl, target, width, height, &dirty_rc ))
                    xaml_upload_retained_to_swapchain( impl, &dirty_rc );
            }
        }
    }
    IDCompositionDesktopDevice_Commit( impl->dcomp_device );
    InterlockedExchange( &in_refresh, 0 );
}

void xaml_mark_window_dirty( void )
{
    struct xaml_window *impl = xaml_window_get_current();
    if (g_in_xaml_present) return;
    InterlockedExchange( &g_xaml_window_dirty, 1 );
    if (impl->target_hwnd && IsWindow( impl->target_hwnd ))
        InvalidateRect( impl->target_hwnd, NULL, FALSE );
}

void xaml_present_on_paint( HWND top, const RECT *rc )
{
    struct xaml_window *impl = xaml_window_get_current();
    RECT dirty_rc;
    if (!top || !rc || rc->right <= 0 || rc->bottom <= 0) return;

    if (impl->gpu_active && impl->swapchain &&
        impl->d3d11_dev && impl->d3d11_ctx)
    {
        if (!g_in_xaml_present && InterlockedExchange( &g_xaml_window_dirty, 0 ) != 0)
        {
            g_in_xaml_present = TRUE;
            if (xaml_layout_render_gpu( top, (int)rc->right, (int)rc->bottom, impl->content,
                                        impl->d3d11_dev, impl->d3d11_ctx,
                                        impl->swapchain ) &&
                impl->dcomp_device && impl->dcomp_target)
            {
                IDCompositionDesktopDevice_Commit( impl->dcomp_device );
            }
            InterlockedExchange( &g_xaml_window_dirty, 0 );
            g_in_xaml_present = FALSE;
        }
    }
    else
    {
        if (xaml_render_retained_if_dirty( impl, top, (UINT)rc->right, (UINT)rc->bottom, &dirty_rc ))
        {
            if (!g_in_xaml_present && impl->swapchain && impl->d3d11_ctx)
            {
                xaml_upload_retained_to_swapchain( impl, &dirty_rc );
                if (impl->dcomp_device)
                    IDCompositionDesktopDevice_Commit( impl->dcomp_device );
            }
        }
        if (impl->retained_valid && impl->retained_dc)
        {
            HDC hdc = GetDC( top );
            if (hdc)
            {
                BitBlt( hdc, 0, 0, rc->right, rc->bottom, impl->retained_dc, 0, 0, SRCCOPY );
                ReleaseDC( top, hdc );
            }
            if (impl->dcomp_device && impl->dcomp_target)
                IDCompositionDesktopDevice_Commit( impl->dcomp_device );
        }
    }
}

HRESULT xaml_window_present( struct xaml_window *impl )
{
    static __thread BOOL d3d11_create_failed;
    HWND hwnd = NULL;
    SIZE sz;
    float scale = 1.0f;
    UINT width, height, prev_width, prev_height;
    HRESULT hr;

    if (!impl) impl = xaml_window_get_current();
    if (g_in_xaml_present) return S_OK;
    g_in_xaml_present = TRUE;

    /* Late App.xbf roots (parsed inside OnLaunched, after the view was
     * already presented) bind here: content is still empty and the app
     * never assigns one itself. */
    if (!impl->content) xaml_window_bind_coreview_root();

    if (!impl->core_window) ensure_core_window( impl );
    if (impl->core_window)
    {
        ICoreWindowInterop *interop = NULL;
        if (SUCCEEDED(ICoreWindow_QueryInterface( impl->core_window, &IID_ICoreWindowInterop, (void **)&interop )))
        {
            interop->lpVtbl->GetWindowHandle( interop, &hwnd );
            interop->lpVtbl->Release( interop );
        }
    }
    if (!hwnd) hwnd = xaml_find_core_window();
    if (!hwnd) hwnd = GetActiveWindow();
    if (!hwnd) { g_in_xaml_present = FALSE; return S_FALSE; }

    TRACE( "xaml_window_present: hwnd=%p swapchain=%p dev=%p is_uwp=%d\n",
           hwnd, impl->swapchain, impl->d3d11_dev, !xaml_is_winui3() );

    xaml_window_ensure_subclass( impl, hwnd );

    if (!impl->target_hwnd)
    {
        HWND top = GetAncestor( hwnd, GA_ROOT );
        RECT wrc, drc;
        SIZE target_sz, def_sz = XAML_DEFAULT_CLIENT_SIZE;

        if (!top) top = hwnd;
        if (GetWindowRect( top, &wrc ) &&
            (wrc.right - wrc.left) == def_sz.cx &&
            (wrc.bottom - wrc.top) == def_sz.cy)
        {
            xaml_get_layout_metrics( NULL, &target_sz, NULL );
            SetWindowPos( top, 0, 0, 0, target_sz.cx, target_sz.cy,
                          SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE );
        }
        if (GetClientRect( GetDesktopWindow(), &drc ) && drc.right > 0 && drc.bottom > 0 &&
            GetWindowRect( top, &wrc ) &&
            ((wrc.right - wrc.left) > drc.right || (wrc.bottom - wrc.top) > drc.bottom))
        {
            SetWindowPos( top, 0, 0, 0, drc.right, drc.bottom,
                          SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED );
        }
        ShowWindow( hwnd, SW_SHOW );
        SetWindowPos( hwnd, 0, 0, 0, 0, 0, SWP_SHOWWINDOW | SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE );
    }
    else if (!IsWindowVisible( hwnd ))
    {
        ShowWindow( hwnd, SW_SHOW );
    }
    {
        HWND top = GetAncestor( hwnd, GA_ROOT );
        const WCHAR *title = xaml_explicit_title[0] ? xaml_explicit_title : xaml_package_display_name();
        if (!top) top = hwnd;
        if (title) SetWindowTextW( top, title );
        xaml_apply_window_icon( top );
    }
    TRACE( "xaml show: visible %u style %08lx exstyle %08lx\n", IsWindowVisible( hwnd ),
           GetWindowLongW( hwnd, GWL_STYLE ), GetWindowLongW( hwnd, GWL_EXSTYLE ) );
    {
        LONG style = GetWindowLongW( hwnd, GWL_STYLE );
        HWND top = GetAncestor( hwnd, GA_ROOT );
        if (!(style & WS_CLIPCHILDREN))
            SetWindowLongW( hwnd, GWL_STYLE, style | WS_CLIPCHILDREN );
        if (top && top != hwnd)
        {
            LONG top_style = GetWindowLongW( top, GWL_STYLE );
            if (!(top_style & WS_CLIPCHILDREN))
                SetWindowLongW( top, GWL_STYLE, top_style | WS_CLIPCHILDREN );
        }
    }

    if (impl->core_window) xaml_window_subscribe_core_window( impl );

    xaml_get_layout_metrics( hwnd, &sz, &scale );
    width = (UINT)sz.cx;
    height = (UINT)sz.cy;

    prev_width = impl->width;
    prev_height = impl->height;
    impl->target_hwnd = hwnd;
    impl->width = width;
    impl->height = height;

    /* 1. Ensure DComp desktop device */
    if (!impl->dcomp_device)
    {
        hr = xaml_get_or_create_dcomp_device( &impl->dcomp_device );
        if (FAILED(hr))
        {
            WARN( "xaml_get_or_create_dcomp_device failed hr %#lx\n", hr );
            g_in_xaml_present = FALSE;
            return hr;
        }
    }

    /* 2. Ensure DComp target for CoreWindow HWND */
    if (!impl->dcomp_target && (xaml_is_winui3() || g_active_scp_swapchain))
    {
        hr = IDCompositionDesktopDevice_CreateTargetForHwnd( impl->dcomp_device, hwnd, TRUE, &impl->dcomp_target );
        if (FAILED(hr))
        {
            WARN( "CreateTargetForHwnd failed hr %#lx\n", hr );
            g_in_xaml_present = FALSE;
            return hr;
        }
        if (impl->dcomp_root_visual)
            IDCompositionTarget_SetRoot( impl->dcomp_target, (IDCompositionVisual *)impl->dcomp_root_visual );
    }

    /* Proactively cache the UI thread's DispatcherQueue */
    {
        static LONG dq_warmed;
        if (InterlockedCompareExchange( &dq_warmed, 1, 0 ) == 0)
        {
            void *dq = NULL;
            if (SUCCEEDED(uwp_do_get_DispatcherQueue( NULL, &dq )) && dq)
                IInspectable_Release( (IInspectable *)dq );
        }
    }

    /* 3. Ensure DComp root visual */
    if (!impl->dcomp_root_visual)
    {
        hr = IDCompositionDesktopDevice_CreateVisual( impl->dcomp_device, &impl->dcomp_root_visual );
        if (FAILED(hr))
        {
            WARN( "CreateVisual failed hr %#lx\n", hr );
            g_in_xaml_present = FALSE;
            return hr;
        }
        if (impl->dcomp_target)
            IDCompositionTarget_SetRoot( impl->dcomp_target, (IDCompositionVisual *)impl->dcomp_root_visual );
    }
    if (impl->dcomp_root_visual)
    {
        RECT client_rc;
        if (hwnd && IsWindow( hwnd ) && !IsIconic( hwnd ) &&
            GetClientRect( hwnd, &client_rc ) && client_rc.right > 0 && client_rc.bottom > 0)
        {
            D2D_RECT_F clip = { 0.0f, 0.0f, (float)client_rc.right, (float)client_rc.bottom };
            IDCompositionVisual_SetClip( (IDCompositionVisual *)impl->dcomp_root_visual, &clip );
        }
    }

    /* 4. Connect Window.Current.Content visual to root visual */
    if (impl->content)
    {
        IDCompositionVisual *content_visual = NULL;
        if (SUCCEEDED(IInspectable_QueryInterface( impl->content, &IID_IDCompositionVisual, (void **)&content_visual )))
        {
            IDCompositionVisual_AddVisual( (IDCompositionVisual *)impl->dcomp_root_visual, content_visual, TRUE, NULL );
            IDCompositionVisual_Release( content_visual );
        }
    }

    /* 5. Ensure composition swapchain created via CreateSwapChainForComposition */
    if (impl->swapchain && (width != prev_width || height != prev_height))
    {
        xaml_gpu_release_rtv();
        hr = IDXGISwapChain1_ResizeBuffers( impl->swapchain, 0, width, height,
                                            DXGI_FORMAT_B8G8R8A8_UNORM, 0 );
        TRACE( "XAML: resized composition swapchain %p to %ux%u (hr %#lx)\n",
               impl->swapchain, width, height, hr );
        if (width > 1 && height > 1)
        {
            void *scp_el;
            AcquireSRWLockShared( &g_scp_lock );
            scp_el = g_active_scp_elem;
            if (scp_el)
                uwp_notify_swapchain_panel_resize( scp_el, width, height );
            ReleaseSRWLockShared( &g_scp_lock );
        }
    }
    if (!impl->swapchain && !d3d11_create_failed)
    {
        static const D3D_FEATURE_LEVEL feature_levels[] =
        {
            D3D_FEATURE_LEVEL_11_1,
            D3D_FEATURE_LEVEL_11_0,
            D3D_FEATURE_LEVEL_10_1,
            D3D_FEATURE_LEVEL_10_0,
        };
        D3D_FEATURE_LEVEL feature_level;
        IDXGIDevice *dxgi_dev = NULL;
        IDXGIAdapter *dxgi_adapter = NULL;
        IDXGIFactory2 *dxgi_factory = NULL;
        DXGI_SWAP_CHAIN_DESC1 desc = {0};

        desc.Width = width;
        desc.Height = height;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.Stereo = FALSE;
        desc.SampleDesc.Count = 1;
        desc.SampleDesc.Quality = 0;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 1;
        desc.Scaling = DXGI_SCALING_STRETCH;
        desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        desc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
        desc.Flags = 0;

        hr = D3D11CreateDevice( NULL, D3D_DRIVER_TYPE_HARDWARE, NULL,
                                D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                feature_levels, ARRAY_SIZE(feature_levels),
                                D3D11_SDK_VERSION, &impl->d3d11_dev, &feature_level, &impl->d3d11_ctx );
        if (FAILED(hr))
        {
            hr = D3D11CreateDevice( NULL, D3D_DRIVER_TYPE_WARP, NULL,
                                    D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                    feature_levels, ARRAY_SIZE(feature_levels),
                                    D3D11_SDK_VERSION, &impl->d3d11_dev, &feature_level, &impl->d3d11_ctx );
        }
        if (FAILED(hr) || !impl->d3d11_dev)
            d3d11_create_failed = TRUE;
        if (SUCCEEDED(hr) && impl->d3d11_dev)
        {
            hr = ID3D11Device_QueryInterface( impl->d3d11_dev, &IID_IDXGIDevice, (void **)&dxgi_dev );
            if (SUCCEEDED(hr))
            {
                hr = IDXGIDevice_GetAdapter( dxgi_dev, &dxgi_adapter );
                if (SUCCEEDED(hr))
                {
                    hr = IDXGIAdapter_GetParent( dxgi_adapter, &IID_IDXGIFactory2, (void **)&dxgi_factory );
                    if (SUCCEEDED(hr))
                    {
                        if (g_active_scp_swapchain || xaml_is_winui3())
                        {
                            desc.BufferCount = 2;
                            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_SHADER_INPUT;
                            desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
                            desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
                            hr = IDXGIFactory2_CreateSwapChainForComposition( dxgi_factory, (IUnknown *)impl->d3d11_dev,
                                                                              &desc, NULL, &impl->swapchain );
                            if (SUCCEEDED(hr) && impl->swapchain)
                            {
                                impl->swapchain_is_composition = TRUE;
                                if (impl->dcomp_device && impl->dcomp_root_visual)
                                {
                                    if (!impl->dcomp_overlay_visual)
                                    {
                                        if (SUCCEEDED(IDCompositionDesktopDevice_CreateVisual( impl->dcomp_device, &impl->dcomp_overlay_visual ))
                                            && impl->dcomp_overlay_visual)
                                        {
                                            IDCompositionVisual_AddVisual( (IDCompositionVisual *)impl->dcomp_root_visual,
                                                                           (IDCompositionVisual *)impl->dcomp_overlay_visual,
                                                                           xaml_is_winui3() ? FALSE : TRUE, NULL );
                                        }
                                    }
                                    if (impl->dcomp_overlay_visual)
                                    {
                                        IDCompositionVisual_SetContent( (IDCompositionVisual *)impl->dcomp_overlay_visual,
                                                                        (IUnknown *)impl->swapchain );
                                        IDCompositionDesktopDevice_Commit( impl->dcomp_device );
                                    }
                                }
                            }
                        }
                        else
                        {
                            hr = IDXGIFactory2_CreateSwapChainForHwnd( dxgi_factory, (IUnknown *)impl->d3d11_dev,
                                                                       hwnd, &desc, NULL, NULL, &impl->swapchain );
                            impl->swapchain_is_composition = FALSE;
                        }
                        IDXGIFactory2_Release( dxgi_factory );
                    }
                    IDXGIAdapter_Release( dxgi_adapter );
                }
                IDXGIDevice_Release( dxgi_dev );
            }
        }
    }

    /* 5b. Fire CompositionTarget.Rendering listeners before layout/render */
    uwp_fire_composition_target_rendering();

    /* 6. Render the XAML layout directly on GPU (Instanced SDF + Atlas) or fall back to retained DIB */
    {
        LARGE_INTEGER t0, t1, t2, freq;
        RECT dirty_rc;
        BOOL rendered = FALSE;
        BOOL gpu_ok = FALSE;

        QueryPerformanceFrequency( &freq );
        QueryPerformanceCounter( &t0 );
        if (impl->swapchain && impl->d3d11_dev && impl->d3d11_ctx)
        {
            BOOL dirty = InterlockedExchange( &g_xaml_window_dirty, 0 ) != 0;
            BOOL size_changed = (width != prev_width || height != prev_height || !impl->gpu_rendered_once);
            if (dirty || size_changed)
            {
                __atomic_store_n( &g_xaml_has_active_progress_ring, 0, __ATOMIC_RELEASE );
                gpu_ok = xaml_layout_render_gpu( hwnd, (int)width, (int)height, impl->content,
                                                 impl->d3d11_dev, impl->d3d11_ctx, impl->swapchain );
                if (gpu_ok)
                {
                    impl->gpu_active = TRUE;
                    impl->gpu_rendered_once = TRUE;
                    rendered = TRUE;
                    QueryPerformanceCounter( &t1 );
                    TRACE( "XAML perf (GPU): total_us=%lld (%ux%u)\n",
                           (long long)((t1.QuadPart - t0.QuadPart) * 1000000 / freq.QuadPart),
                           width, height );
                }
                else
                {
                    InterlockedExchange( &g_xaml_window_dirty, 1 );
                }
            }
            else if (impl->gpu_active)
            {
                gpu_ok = TRUE;
            }
        }
        if (!gpu_ok)
        {
            impl->gpu_active = FALSE;
            __atomic_store_n( &g_xaml_has_active_progress_ring, 0, __ATOMIC_RELEASE );
            rendered = xaml_render_retained_if_dirty( impl, hwnd, width, height, &dirty_rc );
            QueryPerformanceCounter( &t1 );
            if (rendered && impl->swapchain && impl->d3d11_ctx)
                xaml_upload_retained_to_swapchain( impl, &dirty_rc );
            QueryPerformanceCounter( &t2 );
            TRACE( "XAML perf (CPU): rendered=%d render_us=%lld upload_us=%lld dirty=(%ld,%ld-%ld,%ld)\n",
                   rendered,
                   (long long)((t1.QuadPart - t0.QuadPart) * 1000000 / freq.QuadPart),
                   (long long)((t2.QuadPart - t1.QuadPart) * 1000000 / freq.QuadPart),
                   dirty_rc.left, dirty_rc.top, dirty_rc.right, dirty_rc.bottom );
        }
    }

    /* 8. Commit the DirectComposition tree */
    if (!impl->gpu_active || g_active_scp_swapchain || impl->swapchain_is_composition)
        IDCompositionDesktopDevice_Commit( impl->dcomp_device );
    if (!impl->scp_timer_armed && IsWindow( hwnd ))
    {
        SetTimer( hwnd, XAML_SCP_DIRTY_TIMER_ID, 50, NULL );
        impl->scp_timer_armed = TRUE;
    }

    /* 9. Blit the retained DIB into the top-level window DC for UWP / non-DComp backing store */
    if (impl->retained_valid && impl->retained_dc && !g_active_scp_swapchain && !impl->swapchain_is_composition && (!xaml_is_winui3() || !impl->dcomp_device))
    {
        HWND root = GetAncestor( hwnd, GA_ROOT );
        HDC hdc = root ? GetDC( root ) : NULL;
        if (hdc)
        {
            RECT rc;
            UINT blit_w = width, blit_h = height;
            if (root != hwnd && GetClientRect( root, &rc ))
            {
                blit_w = rc.right > 0 ? (UINT)rc.right : width;
                blit_h = rc.bottom > 0 ? (UINT)rc.bottom : height;
            }
            BitBlt( hdc, 0, 0, blit_w, blit_h, impl->retained_dc, 0, 0, SRCCOPY );
            ReleaseDC( root, hdc );
            InvalidateRect( root, NULL, FALSE );
            UpdateWindow( root );
        }
    }

    TRACE( "XAML: composited and presented visual tree for hwnd %p (%ux%u scale %.2f)\n", hwnd, width, height, scale );
    TRACE( "xaml_window_present done: hwnd %p (%ux%u)\n", hwnd, width, height );
    InterlockedExchange( &g_xaml_window_dirty, 0 );
    {
        RECT client_rc;
        UINT wv2_w = width, wv2_h = height;
        if (hwnd && IsWindow( hwnd ) && !IsIconic( hwnd ) &&
            GetClientRect( hwnd, &client_rc ) && client_rc.right > 0 && client_rc.bottom > 0)
        {
            wv2_w = (UINT)client_rc.right;
            wv2_h = (UINT)client_rc.bottom;
        }
        xaml_wv2_on_window_ready( hwnd, wv2_w, wv2_h );
    }
    g_in_xaml_present = FALSE;
    return S_OK;
}

void xaml_get_layout_metrics( HWND hwnd, SIZE *client, float *scale )
{
    RECT rc;
    UINT dpi = 0;

    if (client)
    {
        if (hwnd && IsWindow( hwnd ) && GetClientRect( hwnd, &rc ) && rc.right > 0 && rc.bottom > 0)
        {
            UINT wdpi = GetDpiForWindow( hwnd );
            if (wdpi > 96)
            {
                client->cx = MulDiv( rc.right, 96, (int)wdpi );
                client->cy = MulDiv( rc.bottom, 96, (int)wdpi );
            }
            else
            {
                client->cx = rc.right;
                client->cy = rc.bottom;
            }
        }
        else
        {
            HMONITOR mon = (hwnd && IsWindow( hwnd ))
                ? MonitorFromWindow( hwnd, MONITOR_DEFAULTTOPRIMARY )
                : MonitorFromPoint( (POINT){ 0, 0 }, MONITOR_DEFAULTTOPRIMARY );
            MONITORINFO mi = { .cbSize = sizeof(mi) };
            LONG w = 0, h = 0;

            if (mon && GetMonitorInfoW( mon, &mi ))
            {
                w = mi.rcWork.right - mi.rcWork.left;
                h = mi.rcWork.bottom - mi.rcWork.top;
            }
            if (w <= 0 || h <= 0)
            {
                w = GetSystemMetrics( SM_CXSCREEN );
                h = GetSystemMetrics( SM_CYSCREEN );
            }
            if (w > 0 && h > 0)
            {
                LONG cw = (LONG)(w * 0.8f + 0.5f);
                LONG ch = (LONG)(h * 0.8f + 0.5f);

                if (cw < 800) cw = 800;
                if (cw > 1920) cw = 1920;
                if (ch < 600) ch = 600;
                if (ch > 1920) ch = 1920;
                client->cx = cw;
                client->cy = ch;
            }
            else
            {
                *client = XAML_DEFAULT_CLIENT_SIZE;
            }
        }
    }

    if (scale)
    {
        HWND target = (hwnd && IsWindow( hwnd )) ? hwnd : xaml_get_window_hwnd();
        if (target && IsWindow( target )) dpi = GetDpiForWindow( target );
        if (!dpi) dpi = GetDpiForSystem();
        *scale = dpi ? (float)dpi / 96.0f : 1.0f;
    }
}

void xaml_dcomp_commit( void )
{
    struct xaml_window *impl = xaml_window_get_current();
    if (impl->dcomp_device)
        IDCompositionDesktopDevice_Commit( impl->dcomp_device );
    else
    {
        IDCompositionDesktopDevice *dev = NULL;
        AcquireSRWLockShared( &g_dcomp_dev_lock );
        dev = global_dcomp_device;
        if (dev) IDCompositionDesktopDevice_AddRef( dev );
        ReleaseSRWLockShared( &g_dcomp_dev_lock );
        if (dev)
        {
            IDCompositionDesktopDevice_Commit( dev );
            IDCompositionDesktopDevice_Release( dev );
        }
    }
}
