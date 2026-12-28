/* WinRT Windows.UI.Xaml XamlIsland Host, DispatcherTimer & IDispatch Bridge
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <excpt.h>
#include "wine/exception.h"
#include "private.h"
#include "weakreference.h"
#include "uwp_private.h"
WINE_DEFAULT_DEBUG_CHANNEL(xaml);

/* Ensure the w x h 32bpp top-down BGRA DIB backing st->dc exists, (re)allocating
 * it on size change.  Shared by the CPU renderer and the GPU readback blit. */
static BOOL uwp_island_ensure_dib( struct uwp_island_state *st, HDC hdc, int w, int h )
{
    BITMAPINFO bmi;
    void *bits = NULL;

    if (st->dc && st->bmp && st->w == w && st->h == h) return TRUE;

    if (st->dc)
    {
        if (st->old_bmp) SelectObject( st->dc, st->old_bmp );
        if (st->bmp) DeleteObject( st->bmp );
        DeleteDC( st->dc );
        st->dc = NULL;
        st->bmp = NULL;
        st->old_bmp = NULL;
        st->bits = NULL;
    }
    st->dc = CreateCompatibleDC( hdc );
    memset( &bmi, 0, sizeof(bmi) );
    bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    st->bmp = CreateDIBSection( st->dc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0 );
    st->bits = bits;
    st->old_bmp = st->bmp ? (HBITMAP)SelectObject( st->dc, st->bmp ) : NULL;
    st->w = w;
    st->h = h;
    return st->dc && st->bmp;
}

/* WS_CHILD islands live under the X11 dummy parent, so their HWND swap chain
 * presents offscreen.  Render them into a w x h render-target texture and keep a
 * staging copy around for the CPU readback that feeds the child window's DC. */
static BOOL uwp_island_ensure_offscreen( struct uwp_island_state *st, int w, int h )
{
    D3D11_TEXTURE2D_DESC desc = {0};
    HRESULT hr;

    if (st->rt_tex && st->rtv && st->staging_tex && st->gpu_w == w && st->gpu_h == h)
        return TRUE;

    xaml_gpu_release_rtv();
    if (st->rtv) { ID3D11RenderTargetView_Release( st->rtv ); st->rtv = NULL; }
    if (st->rt_tex) { ID3D11Texture2D_Release( st->rt_tex ); st->rt_tex = NULL; }
    if (st->staging_tex) { ID3D11Texture2D_Release( st->staging_tex ); st->staging_tex = NULL; }

    desc.Width = (UINT)w;
    desc.Height = (UINT)h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    hr = ID3D11Device_CreateTexture2D( g_island_d3d11_dev, &desc, NULL, &st->rt_tex );
    if (FAILED(hr) || !st->rt_tex)
    {
        WARN( "uwp_island_ensure_offscreen: RT texture %dx%d failed hr=%#lx\n", w, h, hr );
        st->gpu_failed = TRUE;
        return FALSE;
    }
    hr = ID3D11Device_CreateRenderTargetView( g_island_d3d11_dev, (ID3D11Resource *)st->rt_tex, NULL, &st->rtv );
    if (FAILED(hr) || !st->rtv)
    {
        WARN( "uwp_island_ensure_offscreen: RTV failed hr=%#lx\n", hr );
        st->gpu_failed = TRUE;
        return FALSE;
    }
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    hr = ID3D11Device_CreateTexture2D( g_island_d3d11_dev, &desc, NULL, &st->staging_tex );
    if (FAILED(hr) || !st->staging_tex)
    {
        WARN( "uwp_island_ensure_offscreen: staging texture failed hr=%#lx\n", hr );
        st->gpu_failed = TRUE;
        return FALSE;
    }
    st->gpu_w = w;
    st->gpu_h = h;
    return TRUE;
}

/* RT -> staging -> st->bits, ready for the caller's BitBlt onto the child DC. */
static BOOL uwp_island_download_gpu( struct uwp_island_state *st, HDC hdc, int w, int h )
{
    D3D11_MAPPED_SUBRESOURCE mapped;
    HRESULT hr;

    if (!st->staging_tex || !st->rt_tex || !g_island_d3d11_ctx) return FALSE;
    if (!uwp_island_ensure_dib( st, hdc, w, h )) return FALSE;

    ID3D11DeviceContext_CopyResource( g_island_d3d11_ctx, (ID3D11Resource *)st->staging_tex,
                                      (ID3D11Resource *)st->rt_tex );
    hr = ID3D11DeviceContext_Map( g_island_d3d11_ctx, (ID3D11Resource *)st->staging_tex,
                                  0, D3D11_MAP_READ, 0, &mapped );
    if (FAILED(hr))
    {
        WARN( "uwp_island_download_gpu: Map failed hr=%#lx\n", hr );
        return FALSE;
    }
    if (mapped.RowPitch >= (UINT)(w * 4))
    {
        const BYTE *src = (const BYTE *)mapped.pData;
        BYTE *dst = (BYTE *)st->bits;
        int y;
        for (y = 0; y < h; y++)
            memcpy( dst + (size_t)y * w * 4, src + (size_t)y * mapped.RowPitch, (size_t)w * 4 );
    }
    ID3D11DeviceContext_Unmap( g_island_d3d11_ctx, (ID3D11Resource *)st->staging_tex, 0 );
    return TRUE;
}

static BOOL uwp_island_ensure_gpu( HWND hwnd, struct uwp_island_state *st, int w, int h )
{
    static const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    IDXGIDevice *dxgi_dev = NULL;
    IDXGIAdapter *dxgi_adapter = NULL;
    IDXGIFactory2 *dxgi_factory = NULL;
    HRESULT hr;

    if (st->gpu_failed || g_island_d3d11_failed || w <= 0 || h <= 0) return FALSE;
    st->is_child = (GetWindowLongW( hwnd, GWL_STYLE ) & WS_CHILD) != 0;
    if (!g_island_d3d11_dev)
    {
        D3D_FEATURE_LEVEL fl;
        hr = D3D11CreateDevice( NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                levels, ARRAY_SIZE(levels), D3D11_SDK_VERSION,
                                &g_island_d3d11_dev, &fl, &g_island_d3d11_ctx );
        if (FAILED(hr))
        {
            hr = D3D11CreateDevice( NULL, D3D_DRIVER_TYPE_WARP, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                    levels, ARRAY_SIZE(levels), D3D11_SDK_VERSION,
                                    &g_island_d3d11_dev, &fl, &g_island_d3d11_ctx );
        }
        if (FAILED(hr) || !g_island_d3d11_dev || !g_island_d3d11_ctx)
        {
            g_island_d3d11_failed = TRUE;
            return FALSE;
        }
    }
    if (st->is_child) return uwp_island_ensure_offscreen( st, w, h );
    if (!st->swapchain)
    {
        DXGI_SWAP_CHAIN_DESC1 desc = {0};
        desc.Width = (UINT)w;
        desc.Height = (UINT)h;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 1;
        desc.Scaling = DXGI_SCALING_STRETCH;
        desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        desc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;

        hr = ID3D11Device_QueryInterface( g_island_d3d11_dev, &IID_IDXGIDevice, (void **)&dxgi_dev );
        if (SUCCEEDED(hr) && dxgi_dev)
        {
            hr = IDXGIDevice_GetAdapter( dxgi_dev, &dxgi_adapter );
            if (SUCCEEDED(hr) && dxgi_adapter)
            {
                hr = IDXGIAdapter_GetParent( dxgi_adapter, &IID_IDXGIFactory2, (void **)&dxgi_factory );
                if (SUCCEEDED(hr) && dxgi_factory)
                {
                    hr = IDXGIFactory2_CreateSwapChainForHwnd( dxgi_factory, (IUnknown *)g_island_d3d11_dev,
                                                               hwnd, &desc, NULL, NULL, &st->swapchain );
                    IDXGIFactory2_Release( dxgi_factory );
                }
                IDXGIAdapter_Release( dxgi_adapter );
            }
            IDXGIDevice_Release( dxgi_dev );
        }
        if (!st->swapchain)
        {
            st->gpu_failed = TRUE;
            return FALSE;
        }
        st->gpu_w = w;
        st->gpu_h = h;
    }
    else if (st->gpu_w != w || st->gpu_h != h)
    {
        xaml_gpu_release_rtv();
        if (SUCCEEDED(IDXGISwapChain1_ResizeBuffers( st->swapchain, 0, (UINT)w, (UINT)h, DXGI_FORMAT_UNKNOWN, 0 )))
        {
            st->gpu_w = w;
            st->gpu_h = h;
        }
    }
    return st->swapchain != NULL;
}

static void uwp_debug_dump_tree( struct uwp_element *el, int depth, int *rem )
{
    int kids = 0;
    if (!el || depth > 48 || *rem <= 0) return;
    if (el->children_coll)
        kids = (int)CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface )->count;
    else if (el->inlines_coll)
        kids = (int)CONTAINING_RECORD( el->inlines_coll, struct uwp_vec_view, IInspectable_iface )->count;
    (*rem)--;
    TRACE( "%*s%s (%s) rc=(%ld,%ld,%ld,%ld) hb=%d vis=%d op=%.2f kids=%d w=%.0f h=%.0f txt=%s img=%s\n",
         depth * 2, "", debugstr_w(el->class_name), debugstr_w(el->name),
         el->bounds.left, el->bounds.top, el->bounds.right, el->bounds.bottom,
         el->has_bounds, el->visibility, el->opacity, kids,
         el->width, el->height,
         uwp_has_text( el ) ? debugstr_w(uwp_elem_text( el )) : "\"\"",
         uwp_elem_image_src( el )[0] ? debugstr_w(uwp_elem_image_src( el )) : "\"\"" );
    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el) uwp_debug_dump_tree( ch, depth + 1, rem );
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int i;
        for (i = 0; i < v->count && *rem > 0; i++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[i] );
            if (ch && ch != el) uwp_debug_dump_tree( ch, depth + 1, rem );
        }
    }
}

void uwp_debug_dump_root( IInspectable *root )
{
    int rem = 2500;
    if (root) uwp_debug_dump_tree( uwp_elem_from_any( root ), 0, &rem );
}

static void uwp_ensure_island_core_window( void )
{
    static BOOL done = FALSE;
    HMODULE hwui;
    typedef HRESULT (WINAPI *fn_pccw)( DWORD, const WCHAR *, int, int, UINT, UINT, DWORD, void *, void *, void ** );
    if (done) return;
    done = TRUE;
    hwui = GetModuleHandleW( L"windows.ui.dll" );
    if (!hwui) hwui = LoadLibraryW( L"windows.ui.dll" );
    if (hwui)
    {
        static const GUID IID_ICoreWindowStatic_UWP =
            { 0x4d239005, 0x3c2a, 0x41b1, { 0x90, 0x22, 0x53, 0x6b, 0xb9, 0xcf, 0x93, 0xb1 } };
        ICoreWindowStatic *cws = NULL;
        HSTRING hs = NULL;
        if (SUCCEEDED(WindowsCreateString( L"Windows.UI.Core.CoreWindow", 26, &hs )))
        {
            if (SUCCEEDED(RoGetActivationFactory( hs, &IID_ICoreWindowStatic_UWP, (void **)&cws )) && cws)
            {
                ICoreWindow *cw = NULL;
                if (SUCCEEDED(ICoreWindowStatic_GetForCurrentThread( cws, &cw )) && !cw)
                {
                    fn_pccw pccw = (fn_pccw)GetProcAddress( hwui, (LPCSTR)1500 );
                    void *new_cw = NULL;
                    if (pccw && SUCCEEDED(pccw( 1, L"", -32000, -32000, 1, 1, 0, NULL, NULL, &new_cw )) && new_cw)
                    {
                        static const GUID IID_ICoreWindowInterop_UWP =
                            { 0x45d64a29, 0xa63e, 0x4cb6, { 0xb4, 0x98, 0x57, 0x81, 0xd2, 0x98, 0xcb, 0x4f } };
                        IUnknown *interop = NULL;
                        if (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)new_cw, &IID_ICoreWindowInterop_UWP, (void **)&interop )) && interop)
                        {
                            typedef HRESULT (WINAPI *fn_get_hwnd)( IUnknown *, HWND * );
                            HWND cw_hwnd = NULL;
                            fn_get_hwnd get_hwnd = ((fn_get_hwnd **)interop)[0][3];
                            if (get_hwnd && SUCCEEDED(get_hwnd( interop, &cw_hwnd )) && cw_hwnd)
                                ShowWindow( cw_hwnd, SW_HIDE );
                            IUnknown_Release( interop );
                        }
                    }
                }
                else if (cw)
                    ICoreWindow_Release( cw );
                ICoreWindowStatic_Release( cws );
            }
            WindowsDeleteString( hs );
        }
    }
}

static LRESULT CALLBACK uwp_island_wndproc( HWND hwnd, UINT msg, WPARAM wp, LPARAM lp )
{
    struct uwp_element *impl = (struct uwp_element *)GetWindowLongPtrW( hwnd, GWLP_USERDATA );
    struct uwp_island_state *st = (struct uwp_island_state *)GetPropW( hwnd, L"UWP_ISLAND_STATE" );
    if (msg == WM_NCCREATE)
    {
        CREATESTRUCTW *cs = (CREATESTRUCTW *)lp;
        SetWindowLongPtrW( hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams );
        st = calloc( 1, sizeof(*st) );
        if (st) SetPropW( hwnd, L"UWP_ISLAND_STATE", (HANDLE)st );
        return DefWindowProcW( hwnd, msg, wp, lp );
    }
    if (msg == WM_NCDESTROY)
    {
        if (st)
        {
            RemovePropW( hwnd, L"UWP_ISLAND_STATE" );
            if (st->swapchain)
            {
                xaml_gpu_release_rtv();
                IDXGISwapChain1_Release( st->swapchain );
            }
            if (st->rtv)
            {
                if (st->is_child) xaml_gpu_release_rtv();
                ID3D11RenderTargetView_Release( st->rtv );
                st->rtv = NULL;
            }
            if (st->rt_tex) { ID3D11Texture2D_Release( st->rt_tex ); st->rt_tex = NULL; }
            if (st->staging_tex) { ID3D11Texture2D_Release( st->staging_tex ); st->staging_tex = NULL; }
            if (st->dc)
            {
                if (st->old_bmp) SelectObject( st->dc, st->old_bmp );
                if (st->bmp) DeleteObject( st->bmp );
                DeleteDC( st->dc );
            }
            free( st );
        }
        return DefWindowProcW( hwnd, msg, wp, lp );
    }
    if (msg == WM_ERASEBKGND)
        return 1;
    if (msg == WM_WINDOWPOSCHANGING && lp && impl && impl->content)
    {
        WINDOWPOS *pos = (WINDOWPOS *)lp;
        if (!(pos->flags & SWP_NOZORDER) && pos->hwndInsertAfter == HWND_BOTTOM &&
            uwp_has_open_teachingtip( uwp_elem_from_any( impl->content ) ))
            pos->hwndInsertAfter = HWND_TOP;
    }
    if (msg == WM_SIZE)
    {
        if (st) st->valid = FALSE;
        if (IsWindowVisible( hwnd ))
        {
            SetTimer( hwnd, 99, 100, NULL );
            InvalidateRect( hwnd, NULL, FALSE );
        }
        else
            PostMessageW( hwnd, WM_APP + 10, 0, 0 );
        return 0;
    }
    if (msg == WM_TIMER && wp == 99 && impl && impl->content && IsWindowVisible( hwnd ))
    {
        if (st) st->valid = FALSE;
        InvalidateRect( hwnd, NULL, FALSE );
        return 0;
    }
    if (msg == WM_APP + 10 && impl && impl->content && !IsWindowVisible( hwnd ))
    {
        RECT rc;
        int w, h;
        GetClientRect( hwnd, &rc );
        w = rc.right - rc.left;
        h = rc.bottom - rc.top;
        if (w > 0 && h > 0)
        {
            if (st && uwp_island_ensure_gpu( hwnd, st, w, h ) && st->is_child)
            {
                xaml_layout_render_gpu_rtv( hwnd, w, h, impl->content,
                                            g_island_d3d11_dev, g_island_d3d11_ctx, st->rtv );
                st->valid = TRUE;
            }
            else
            {
                HDC hdc = GetDC( hwnd );
                if (hdc)
                {
                    xaml_layout_render( hwnd, hdc, w, h, impl->content );
                    ReleaseDC( hwnd, hdc );
                }
            }
        }
        return 0;
    }
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint( hwnd, &ps );
        SetTimer( hwnd, 99, 100, NULL );
        if (hdc && impl && impl->content)
        {
            RECT rc;
            int w, h;
            GetClientRect( hwnd, &rc );
            w = rc.right - rc.left;
            h = rc.bottom - rc.top;
            if (w > 0 && h > 0)
            {
                BOOL gpu_ok = FALSE;
                BOOL is_child = FALSE;

                if (st && uwp_island_ensure_gpu( hwnd, st, w, h ))
                {
                    is_child = st->is_child;
                    if (!is_child)
                    {
                        if (g_layout_dirty || g_paint_dirty || !st->valid || w != st->w || h != st->h)
                        {
                            gpu_ok = xaml_layout_render_gpu( hwnd, w, h, impl->content,
                                                             g_island_d3d11_dev, g_island_d3d11_ctx, st->swapchain );
                            if (gpu_ok) { st->w = w; st->h = h; }
                        }
                        else
                        {
                            /* Swapchain front buffer is unchanged: skip redundant GPU render. */
                            gpu_ok = TRUE;
                        }
                    }
                    else if (g_layout_dirty || g_paint_dirty || !st->valid || w != st->w || h != st->h)
                    {
                        /* Offscreen GPU frame -> staging -> DIB -> BitBlt below. */
                        gpu_ok = xaml_layout_render_gpu_rtv( hwnd, w, h, impl->content,
                                                             g_island_d3d11_dev, g_island_d3d11_ctx, st->rtv )
                                 && uwp_island_download_gpu( st, hdc, w, h );
                    }
                    else
                    {
                        /* Static frame: reuse the DIB, skip D3D11 entirely. */
                        gpu_ok = TRUE;
                    }
                    if (gpu_ok)
                    {
                        st->valid = TRUE;
                        if (is_child && st->dc)
                            BitBlt( hdc, 0, 0, w, h, st->dc, 0, 0, SRCCOPY );
                    }
                    else
                    {
                        st->gpu_failed = TRUE;
                    }
                }
                if (!gpu_ok)
                {
                    if (st && (g_layout_dirty || g_paint_dirty || !st->valid || w != st->w || h != st->h))
                    {
                        if (uwp_island_ensure_dib( st, hdc, w, h ))
                        {
                            g_layout_dirty = FALSE;
                            g_paint_dirty = FALSE;
                            xaml_layout_render( hwnd, st->dc, w, h, impl->content );
                            st->valid = TRUE;
                        }
                    }
                    if (st && st->valid && st->dc)
                        BitBlt( hdc, 0, 0, w, h, st->dc, 0, 0, SRCCOPY );
                    else
                        xaml_layout_render( hwnd, hdc, w, h, impl->content );
                }
            }
        }
        EndPaint( hwnd, &ps );
        return 0;
    }
    if (msg == WM_MOUSELEAVE)
    {
        if (g_hovered_elem)
        {
            g_hovered_elem->is_hovered = FALSE;
            g_hovered_elem = NULL;
            g_paint_dirty = TRUE;
            InvalidateRect( hwnd, NULL, FALSE );
        }
        return 0;
    }
    if ((msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP || msg == WM_MOUSEMOVE) && impl && impl->content)
    {
        RECT rc;
        GetClientRect( hwnd, &rc );
        if (msg == WM_MOUSEMOVE)
        {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent( &tme );
        }
        if (msg == WM_LBUTTONDOWN)
            TRACE( "uwp_island_wndproc: LBUTTONDOWN hwnd=%p (%d,%d) size=%dx%d\n",
                   hwnd, (short)LOWORD(lp), (short)HIWORD(lp),
                   (int)(rc.right - rc.left), (int)(rc.bottom - rc.top) );
        uwp_handle_mouse_input( hwnd, msg, (short)LOWORD(lp), (short)HIWORD(lp),
                                rc.right - rc.left, rc.bottom - rc.top, impl->content );
        return 0;
    }
    if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && wp == VK_F12 && impl && impl->content)
    {
        int rem = 500;
        struct uwp_element *root_el = uwp_elem_from_any( impl->content );
        RECT rc;
        if (root_el && GetClientRect( hwnd, &rc ) && rc.right > rc.left && rc.bottom > rc.top &&
            (g_layout_dirty || !root_el->has_bounds))
        {
            g_layout_dirty = FALSE;
            uwp_arrange_element( root_el, rc );
            g_paint_dirty = TRUE;
            InvalidateRect( hwnd, NULL, FALSE );
        }
        uwp_debug_dump_tree( root_el, 0, &rem );
        return 0;
    }
    if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && wp == VK_ESCAPE && uwp_popup_handle_escape())
        return 0;
    if (msg == WM_CHAR && g_focused_textbox && !(GetKeyState( VK_CONTROL ) & 0x8000) && !(GetKeyState( VK_MENU ) & 0x8000))
    {
        uwp_keyboard_press_char( (WCHAR)wp );
        if (hwnd) InvalidateRect( hwnd, NULL, FALSE );
        return 0;
    }
    if (msg == WM_CHAR && impl && impl->content)
    {
        struct uwp_element *root_el = uwp_elem_from_any( impl->content );
        uwp_ensure_island_core_window();
        uwp_set_island_root( root_el );
        if (uwp_fire_char_received( root_el, (WCHAR)wp, lp ))
            return 0;
    }
    if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && impl && impl->content)
    {
        struct uwp_element *root_el = uwp_elem_from_any( impl->content );
        uwp_ensure_island_core_window();
        uwp_set_island_root( root_el );
        if (uwp_dispatch_keydown( hwnd, (UINT)wp, lp, root_el ) ||
            uwp_fire_key_bubble( TRUE, (UINT)wp, lp ))
        {
            InvalidateRect( hwnd, NULL, FALSE );
            uwp_invalidate_window();
            return 0;
        }
    }
    if ((msg == WM_KEYUP || msg == WM_SYSKEYUP) && impl && impl->content)
    {
        struct uwp_element *root_el = uwp_elem_from_any( impl->content );
        uwp_set_island_root( root_el );
        if (uwp_fire_key_bubble( FALSE, (UINT)wp, lp ))
            return 0;
    }
    return DefWindowProcW( hwnd, msg, wp, lp );
}

static HRESULT WINAPI uwp_dwxs_AttachToWindow( void *iface, HWND parent_wnd )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    static BOOL cls_reg = FALSE;
    if (!impl) return E_NOINTERFACE;
    if (!cls_reg)
    {
        WNDCLASSEXW wc = { .cbSize = sizeof(wc) };
        wc.lpfnWndProc = uwp_island_wndproc;
        wc.hInstance = GetModuleHandleW( NULL );
        wc.hCursor = LoadCursorW( NULL, (LPCWSTR)IDC_ARROW );
        wc.lpszClassName = L"DesktopWindowXamlSourceWindow";
        RegisterClassExW( &wc );
        cls_reg = TRUE;
    }
    impl->in_visual_tree = TRUE;
    if (!impl->island_hwnd && parent_wnd)
    {
        impl->island_hwnd = CreateWindowExW( 0, L"DesktopWindowXamlSourceWindow", L"",
                                             WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                                             0, 0, 800, 40, parent_wnd, NULL, GetModuleHandleW( NULL ), impl );
        if (impl->island_hwnd && g_island_hwnd_cnt < (int)ARRAY_SIZE(g_island_hwnds))
            g_island_hwnds[g_island_hwnd_cnt++] = impl->island_hwnd;
        TRACE( "uwp_dwxs_AttachToWindow: parent=%p -> island_hwnd=%p\n", parent_wnd, impl->island_hwnd );
    }
    return S_OK;
}

static HRESULT WINAPI uwp_dwxs_get_WindowHandle( void *iface, HWND *out_hwnd )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out_hwnd) return E_POINTER;
    *out_hwnd = impl ? impl->island_hwnd : NULL;
    return S_OK;
}

static HRESULT WINAPI uwp_dwxs_PreTranslateMessage( void *iface, const MSG *msg, BOOL *result )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    BOOL handled = FALSE;

    if (msg && (msg->message == WM_KEYDOWN || msg->message == WM_SYSKEYDOWN) &&
        msg->wParam == VK_ESCAPE && uwp_popup_handle_escape())
    {
        if (result) *result = TRUE;
        return S_OK;
    }

    if (msg && (msg->message == WM_KEYDOWN || msg->message == WM_SYSKEYDOWN) && impl && impl->content)
    {
        if (impl->island_hwnd &&
            (msg->hwnd == impl->island_hwnd || IsChild( impl->island_hwnd, msg->hwnd )))
        {
            struct uwp_element *root_el = uwp_elem_from_any( impl->content );
            handled = uwp_dispatch_keydown( msg->hwnd ? msg->hwnd : impl->island_hwnd,
                                            (UINT)msg->wParam, msg->lParam, root_el );
            if (handled)
            {
                if (impl->island_hwnd) InvalidateRect( impl->island_hwnd, NULL, FALSE );
                uwp_invalidate_window();
            }
        }
    }
    if (result) *result = handled;
    return S_OK;
}

const void *uwp_dwxs_native_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_dwxs_AttachToWindow,
    [4] = uwp_dwxs_get_WindowHandle,
    [5] = uwp_dwxs_PreTranslateMessage,
    [6 ... 15] = uwp_generic_noop,
};

#define MAX_ACTIVE_DISPATCHER_TIMERS 64
static struct uwp_element *g_active_timers[MAX_ACTIVE_DISPATCHER_TIMERS];

static void CALLBACK uwp_dispatcher_timer_proc( HWND hwnd, UINT msg, UINT_PTR id, DWORD time )
{
    struct uwp_element *impl = NULL;
    unsigned int i, count;
    void **handlers = NULL;

    for (i = 0; i < MAX_ACTIVE_DISPATCHER_TIMERS; i++)
    {
        if (g_active_timers[i] && g_active_timers[i]->timer_win32_id == id)
        {
            impl = g_active_timers[i];
            break;
        }
    }
    if (!impl || !impl->timer_enabled) return;

    uwp_sub_AddRef( &impl->IInspectable_iface );
    count = impl->events ? xaml_event_registry_snapshot_alloc( &impl->events->timer_tick_reg, &handlers ) : 0;
    TRACE( "uwp_dispatcher_timer_proc id=%Iu impl=%p handlers=%u\n", id, impl, count );
    for (i = 0; i < count; i++)
    {
        struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[i];
        IInspectable *sender = impl->outer ? impl->outer : &impl->IInspectable_iface;
        __TRY
        {
            h->lpVtbl->Invoke( h, sender, NULL );
        }
        __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
        __ENDTRY;
        IUnknown_Release( (IUnknown *)handlers[i] );
    }
    free( handlers );
    uwp_sub_Release( &impl->IInspectable_iface );
}

static HRESULT WINAPI uwp_timer_get_Interval( void *iface, INT64 *value )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (value) *value = impl ? impl->timer_interval_100ns : 0;
    return S_OK;
}
static HRESULT WINAPI uwp_timer_put_Interval( void *iface, INT64 value )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) impl->timer_interval_100ns = value;
    TRACE( "uwp_timer_put_Interval impl=%p interval_100ns=%s\n", impl, wine_dbgstr_longlong( value ) );
    return S_OK;
}
static HRESULT WINAPI uwp_timer_get_IsEnabled( void *iface, boolean *value )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (value) *value = (impl && impl->timer_enabled) ? TRUE : FALSE;
    return S_OK;
}
/* get_IsRunning: slot 10 of the dispatcher-timer projection the Clock app
 * drives (Interval, IsRepeating, IsRunning, Start, Stop, Tick).  It must be a
 * plain getter: the projected interface dispatch stub calls this slot with a
 * single argument, so a Start() here would receive the method pointer in the
 * handler register on the next add_Tick and the out value would stay
 * unwritten. */
static HRESULT WINAPI uwp_timer_get_IsRunning( void *iface, boolean *value )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (value) *value = (impl && impl->timer_enabled) ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_timer_Start( void *iface );
static HRESULT WINAPI uwp_timer_Stop( void *iface );
static HRESULT WINAPI uwp_timer_put_IsEnabled( void *iface, boolean value )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    TRACE( "uwp_timer_put_IsEnabled impl=%p value %d\n", impl, value );
    return value ? uwp_timer_Start( iface ) : uwp_timer_Stop( iface );
}
static HRESULT WINAPI uwp_timer_add_Tick( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    TRACE( "uwp_timer_add_Tick impl=%p handler=%p\n", impl, handler );
    {
        HRESULT add_hr = xaml_event_registry_add( &ev->timer_tick_reg, handler, tok );
        TRACE( "uwp_timer_add_Tick done impl=%p handler=%p -> hr %#lx\n", impl, handler, add_hr );
        return add_hr;
    }
}
static HRESULT WINAPI uwp_timer_remove_Tick( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->timer_tick_reg, tok );
}
static HRESULT WINAPI uwp_timer_Start( void *iface )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    UINT ms;
    int i, slot = -1;
    if (!impl) return S_OK;
    if (impl->timer_enabled && impl->timer_win32_id) return S_OK;
    ms = (impl->timer_interval_100ns > 150000) ? (UINT)(impl->timer_interval_100ns / 10000) : 15;
    if (ms > 60000) ms = 60000;
    for (i = 0; i < MAX_ACTIVE_DISPATCHER_TIMERS; i++)
    {
        if (g_active_timers[i] == impl) { slot = i; break; }
        if (!g_active_timers[i] && slot < 0) slot = i;
    }
    if (slot < 0) return S_OK;
    impl->timer_win32_id = SetTimer( NULL, 0, ms, uwp_dispatcher_timer_proc );
    if (impl->timer_win32_id)
    {
        if (g_active_timers[slot] != impl)
        {
            g_active_timers[slot] = impl;
            uwp_sub_AddRef( &impl->IInspectable_iface );
        }
        impl->timer_enabled = TRUE;
    }
    TRACE( "uwp_timer_Start impl=%p ms=%u win32_id=%Iu\n", impl, ms, impl->timer_win32_id );
    return S_OK;
}
static HRESULT WINAPI uwp_timer_Stop( void *iface )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    int i;
    if (!impl) return S_OK;
    if (impl->timer_win32_id)
    {
        KillTimer( NULL, impl->timer_win32_id );
        impl->timer_win32_id = 0;
    }
    impl->timer_enabled = FALSE;
    for (i = 0; i < MAX_ACTIVE_DISPATCHER_TIMERS; i++)
    {
        if (g_active_timers[i] == impl)
        {
            g_active_timers[i] = NULL;
            uwp_sub_Release( &impl->IInspectable_iface );
            break;
        }
    }
    TRACE( "uwp_timer_Stop impl=%p\n", impl );
    return S_OK;
}

const void *uwp_timer_vtbl[19] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_timer_get_Interval,
    [7] = uwp_timer_put_Interval,
    [8] = uwp_timer_get_IsEnabled,
    [9] = uwp_timer_put_IsEnabled,
    [10] = uwp_timer_Start,
    [11] = uwp_timer_Stop,
    /* Live projection layout, pinned against the Clock app's generated
     * dispatch stubs (Time.dll interface cache slot calls vtbl[k] with a
     * single argument): Interval(6,7), IsRepeating/IsEnabled bool pair(8,9),
     * IsRunning getter(10), Start(11), Stop(12), add_Tick(13),
     * remove_Tick(14).  Slots 10-12 were previously Start/Stop/add_Tick,
     * which routed the app's Stop() into add_Tick with the method pointer
     * as the handler and dropped every real Tick registration on slot 13. */
    [10] = uwp_timer_get_IsRunning,
    [11] = uwp_timer_Start,
    [12] = uwp_timer_Stop,
    [13] = uwp_timer_add_Tick,
    [14] = uwp_timer_remove_Tick,
    [15 ... 18] = uwp_generic_noop,
};

/* CoreRT's McgMarshal.ComInterfaceToObject wraps a projected IInspectable in a
 * __ComObject, QI-ing IDispatch in the process.  WinUI XAML types are never
 * late-bound, so an empty dispatch surface is enough to answer the cast. */
/* CoreRT's ComInterfaceToObject() recognises a projected object as "dual"
 * (interface + IDispatch) and only wraps it when GetTypeInfo() hands back a
 * usable ITypeInfo.  A single self-describing type entry is enough. */
static const TYPEATTR uwp_disp_typeattr =
{
    .guid = { 0xc82e1a4c, 0x91a4, 0x4d16, { 0xa7, 0x9f, 0x3a, 0xf4, 0x1d, 0x6c, 0x9b, 0x21 } },
    .lcid = 0x0409,
    .memidConstructor = DISPID_CONSTRUCTOR,
    .memidDestructor = DISPID_DESTRUCTOR,
    .cbSizeInstance = 0,
    .typekind = TKIND_INTERFACE,
    .cFuncs = 1,
    .cImplTypes = 1,
    .cbSizeVft = sizeof(void *),
};
static HRESULT WINAPI uwp_disp_ti_GetTypeAttr( ITypeInfo *iface, TYPEATTR **attr )
{
    if (attr) *attr = (TYPEATTR *)&uwp_disp_typeattr;
    return S_OK;
}
static HRESULT WINAPI uwp_disp_ti_GetTypeComp( ITypeInfo *iface, ITypeComp **tcomp )
{
    if (tcomp) *tcomp = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI uwp_disp_ti_GetFuncDesc( ITypeInfo *iface, UINT idx, FUNCDESC **desc )
{
    if (desc) *desc = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI uwp_disp_ti_GetVarDesc( ITypeInfo *iface, UINT idx, VARDESC **desc )
{
    if (desc) *desc = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI uwp_disp_ti_GetNames( ITypeInfo *iface, MEMBERID mid, BSTR *names, UINT max_names, UINT *count )
{
    if (count) *count = 0;
    return E_NOTIMPL;
}
const ITypeInfoVtbl uwp_disp_ti_vtbl;
static ITypeInfo uwp_disp_typeinfo = { &uwp_disp_ti_vtbl };
static HRESULT WINAPI uwp_disp_ti_GetRefTypeOfImplType( ITypeInfo *iface, UINT idx, HREFTYPE *href )
{
    WARN( "TI-GetRefTypeOfImplType idx=%u\n", idx );
    if (href) *href = 1;
    return idx ? DISP_E_BADINDEX : S_OK;
}
static HRESULT WINAPI uwp_disp_ti_GetImplTypeFlags( ITypeInfo *iface, UINT idx, INT *flags )
{
    if (flags) *flags = 0;
    return E_NOTIMPL;
}
static HRESULT WINAPI uwp_disp_ti_GetIDsOfNames( ITypeInfo *iface, LPOLESTR *names, UINT count, MEMBERID *ids )
{
    UINT i;
    if (ids)
        for (i = 0; i < count; i++) ids[i] = DISPID_UNKNOWN;
    return E_NOTIMPL;
}
static HRESULT WINAPI uwp_disp_ti_Invoke( ITypeInfo *iface, void *inst, MEMBERID mid, WORD flags,
        DISPPARAMS *params, VARIANT *result, EXCEPINFO *excep, UINT *argerr )
{
    if (result) V_VT( result ) = VT_EMPTY;
    return E_NOTIMPL;
}
static HRESULT WINAPI uwp_disp_ti_GetRefTypeInfo( ITypeInfo *iface, HREFTYPE href, ITypeInfo **info )
{
    struct uwp_element *impl = uwp_elem_from_any( (IInspectable *)iface );
    if (!info) return E_POINTER;
    *info = impl ? &impl->ITypeInfo_iface : (ITypeInfo *)&uwp_disp_typeinfo;
    ITypeInfo_AddRef( *info );
    return S_OK;
}
static BSTR uwp_sys_alloc_string( const WCHAR *s )
{
    typedef BSTR (WINAPI *p_SysAllocString)( const OLECHAR * );
    static p_SysAllocString fn;
    p_SysAllocString f = __atomic_load_n( &fn, __ATOMIC_ACQUIRE );

    if (!f)
    {
        HMODULE mod = LoadLibraryW( L"oleaut32.dll" );
        if (mod)
        {
            f = (p_SysAllocString)GetProcAddress( mod, "SysAllocString" );
            if (f) __atomic_store_n( &fn, f, __ATOMIC_RELEASE );
        }
    }
    return f ? f( s ) : NULL;
}

static HRESULT WINAPI uwp_disp_ti_GetDocumentation( ITypeInfo *iface, MEMBERID mid,
        BSTR *name, BSTR *docstr, DWORD *hcontext, BSTR *helpfile )
{
    struct uwp_element *impl = uwp_elem_from_any( (IInspectable *)iface );
    const WCHAR *cls = (impl && impl->class_name[0]) ? impl->class_name : L"Windows.UI.Xaml.DependencyObject";
    if (name)
    {
        *name = uwp_sys_alloc_string( cls );
        if (!*name) return E_OUTOFMEMORY;
    }
    if (docstr) *docstr = NULL;
    if (hcontext) *hcontext = 0;
    if (helpfile) *helpfile = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_disp_ti_GetContainingTypeLib( ITypeInfo *iface, ITypeLib **tlib, UINT *idx )
{
    if (tlib) *tlib = NULL;
    if (idx) *idx = 0;
    return E_NOTIMPL;
}
static void WINAPI uwp_disp_ti_ReleaseTypeAttr( ITypeInfo *iface, TYPEATTR *attr ) {}
static void WINAPI uwp_disp_ti_ReleaseFuncDesc( ITypeInfo *iface, FUNCDESC *desc ) {}
static void WINAPI uwp_disp_ti_ReleaseVarDesc( ITypeInfo *iface, VARDESC *desc ) {}
static HRESULT WINAPI uwp_disp_ti_QI( ITypeInfo *iface, REFIID iid, void **out )
{
    return uwp_sub_QueryInterface( (IInspectable *)iface, iid, out );
}
static ULONG WINAPI uwp_disp_ti_AddRef( ITypeInfo *iface ) { return uwp_sub_AddRef( (IInspectable *)iface ); }
static ULONG WINAPI uwp_disp_ti_Release( ITypeInfo *iface ) { return uwp_sub_Release( (IInspectable *)iface ); }
const ITypeInfoVtbl uwp_disp_ti_vtbl =
{
    .QueryInterface = uwp_disp_ti_QI,
    .AddRef = uwp_disp_ti_AddRef,
    .Release = uwp_disp_ti_Release,
    .GetTypeAttr = uwp_disp_ti_GetTypeAttr,
    .GetTypeComp = uwp_disp_ti_GetTypeComp,
    .GetFuncDesc = uwp_disp_ti_GetFuncDesc,
    .GetVarDesc = uwp_disp_ti_GetVarDesc,
    .GetNames = uwp_disp_ti_GetNames,
    .GetRefTypeOfImplType = uwp_disp_ti_GetRefTypeOfImplType,
    .GetImplTypeFlags = uwp_disp_ti_GetImplTypeFlags,
    .GetIDsOfNames = uwp_disp_ti_GetIDsOfNames,
    .Invoke = uwp_disp_ti_Invoke,
    .GetDocumentation = uwp_disp_ti_GetDocumentation,
    .GetContainingTypeLib = uwp_disp_ti_GetContainingTypeLib,
    .GetRefTypeInfo = uwp_disp_ti_GetRefTypeInfo,
    .ReleaseTypeAttr = uwp_disp_ti_ReleaseTypeAttr,
    .ReleaseFuncDesc = uwp_disp_ti_ReleaseFuncDesc,
    .ReleaseVarDesc = uwp_disp_ti_ReleaseVarDesc,
};

HRESULT WINAPI uwp_disp_GetTypeInfoCount( IDispatch *iface, UINT *count )
{
    if (count) *count = 1;
    return S_OK;
}
HRESULT WINAPI uwp_disp_GetTypeInfo( IDispatch *iface, UINT idx, LCID lcid, ITypeInfo **info )
{
    struct uwp_element *impl;
    if (!info) return E_POINTER;
    if (idx) return DISP_E_BADINDEX;
    impl = uwp_elem_from_any( (IInspectable *)iface );
    *info = impl ? &impl->ITypeInfo_iface : (ITypeInfo *)&uwp_disp_typeinfo;
    ITypeInfo_AddRef( *info );
    return S_OK;
}
HRESULT WINAPI uwp_disp_GetIDsOfNames( IDispatch *iface, REFIID riid, LPOLESTR *names,
        UINT count, LCID lcid, DISPID *ids )
{
    UINT i;
    for (i = 0; i < count; i++) if (ids) ids[i] = DISPID_UNKNOWN;
    return DISP_E_UNKNOWNNAME;
}
HRESULT WINAPI uwp_disp_Invoke( IDispatch *iface, DISPID id, REFIID riid, LCID lcid,
        WORD flags, DISPPARAMS *params, VARIANT *result, EXCEPINFO *excep, UINT *argerr )
{
    if (result) V_VT( result ) = VT_EMPTY;
    return S_OK;
}
HRESULT WINAPI uwp_disp_QueryInterface( IDispatch *iface, REFIID iid, void **out )
{
    return uwp_sub_QueryInterface( (IInspectable *)iface, iid, out );
}
ULONG WINAPI uwp_disp_AddRef( IDispatch *iface )
{
    return uwp_sub_AddRef( (IInspectable *)iface );
}
ULONG WINAPI uwp_disp_Release( IDispatch *iface )
{
    return uwp_sub_Release( (IInspectable *)iface );
}

BOOL uwp_dispatch_keydown( HWND hwnd, UINT vk, LPARAM lparam, void *island_root_ptr )
{
    struct uwp_element *island_root = island_root_ptr ? uwp_elem_from_any( island_root_ptr ) : NULL;
    struct uwp_element *active_page = NULL;
    UINT mods = 0;
    int pass, i;

    (void)hwnd;
    if (!vk || vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
        vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU ||
        vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ||
        vk == VK_LWIN || vk == VK_RWIN)
        return FALSE;

    if (GetKeyState( VK_CONTROL ) & 0x8000) mods |= 1;
    if (GetKeyState( VK_MENU ) & 0x8000)    mods |= 2;
    if (GetKeyState( VK_SHIFT ) & 0x8000)   mods |= 4;
    if ((GetKeyState( VK_LWIN ) & 0x8000) || (GetKeyState( VK_RWIN ) & 0x8000)) mods |= 8;

    /* 1. Route PreviewKeyDown on the target island or navigated page first */
    {
        struct uwp_element *pk_root = island_root ? island_root : g_navigated_page_el;
        if (pk_root)
        {
            struct uwp_key_routed_args *kargs = uwp_key_args_create();
            if (kargs)
            {
                BOOL pk_handled;
                kargs->vk = vk;
                kargs->handled = FALSE;
                kargs->status.RepeatCount = (UINT32)(lparam & 0xffff) ? (UINT32)(lparam & 0xffff) : 1;
                kargs->status.ScanCode = ((lparam >> 16) & 0xff) ? (UINT32)((lparam >> 16) & 0xff) : 1;
                kargs->status.IsExtendedKey = ((lparam >> 24) & 1) ? TRUE : FALSE;
                kargs->status.IsMenuKeyDown = (mods & 2) ? TRUE : FALSE;
                pk_handled = uwp_fire_preview_keydown_tree( pk_root, kargs );
                uwp_key_args_Release( &kargs->IInspectable_iface );
                if (pk_handled) return TRUE;
            }
        }
    }

    /* 2. Walk accelerator registry (innermost / last registered page wins) */
    if (g_focused_textbox && !(mods & 3))
        return FALSE;
    active_page = island_root ? uwp_find_owning_page( island_root )
                              : (g_navigated_page_el ? g_navigated_page_el : __atomic_load_n( &g_last_created_page, __ATOMIC_ACQUIRE ));

    for (pass = 0; pass < 2; pass++)
    {
        struct uwp_accel_entry matched = {0};
        BOOL found = FALSE;

        AcquireSRWLockExclusive( &g_all_uwp_elems_lock );
        for (i = g_accel_cnt - 1; i >= 0; i--)
        {
            const struct uwp_accel_entry *e = &g_accel_entries[i];
            if (!e->enabled || e->vk != vk || e->mods != mods) continue;
            if (e->target_el && !e->target_el->is_enabled) continue;
            if (pass == 0)
            {
                if (active_page && e->page_el == active_page)
                {
                    matched = *e;
                    found = TRUE;
                    break;
                }
                if (island_root && e->target_el && uwp_elem_is_descendant( island_root, e->target_el ))
                {
                    matched = *e;
                    found = TRUE;
                    break;
                }
            }
            else
            {
                matched = *e;
                found = TRUE;
                break;
            }
        }
        ReleaseSRWLockExclusive( &g_all_uwp_elems_lock );

        if (found)
            return uwp_invoke_accel_entry( &matched );
    }

    return FALSE;
}

static const GUID IID_IWindowsXamlManager_UWP =
    { 0x56096c31, 0x1aa0, 0x5288, { 0x88, 0x18, 0x6e, 0x74, 0xa2, 0xdc, 0xaf, 0xf5 } };
static const GUID IID_IWindowsXamlManagerStatics_UWP =
    { 0x28258a12, 0x7d82, 0x505b, { 0xb2, 0x10, 0x71, 0x2b, 0x04, 0xa5, 0x88, 0x82 } };
static const GUID IID_IClosable_wxm =
    { 0x30d5a829, 0x7fa4, 0x4026, { 0x83, 0xbb, 0xd7, 0x5b, 0xae, 0x4e, 0xa9, 0x9e } };

struct uwp_wxm_obj
{
    const void *lpVtbl;
    const void *lpVtbl_closable;
    LONG ref;
    BOOL is_winui3;
    IUnknown *dq_controller;
};

/* Phase D8: the standalone WindowsXamlManager objects run through trailing
 * winrt_object.h flat cores behind the unchanged uwp_wxm_obj layout.  The two
 * raw vtbl slots keep their historical offsets (primary manager face at 0,
 * closable face at 8); the core lives after the struct, so no field offset or
 * RCN dialect read moves. */
struct uwp_wxm_object
{
    struct uwp_wxm_obj obj;
    struct winrt_obj core;
};

static HRESULT WINAPI wxm_decline_tracker( struct winrt_obj *obj, REFIID iid, void **out )
{
    (void)obj; (void)iid; (void)out;
    return E_NOINTERFACE;
}

static const struct winrt_flat_face_entry uwp_wxm_faces[] =
{
    { &IID_IWindowsXamlManager_UWP, offsetof( struct uwp_wxm_obj, lpVtbl ) },
    { &IID_IClosable_wxm, offsetof( struct uwp_wxm_obj, lpVtbl_closable ) },
};

static void WINAPI wxm_object_destroy( struct winrt_obj *obj )
{
    struct uwp_wxm_object *o = CONTAINING_RECORD( obj, struct uwp_wxm_object, core );
    if (o->obj.dq_controller) IUnknown_Release( o->obj.dq_controller );
    free( o );
}

static const struct winrt_type uwp_wxm_type =
{
    "Windows.UI.Xaml.Hosting.WindowsXamlManager",
    NULL, 0, /* faces unused for flat types */
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, /* activate */
    wxm_object_destroy,
    NULL, 0, /* reject_iids: tracker_face decline covers every tracker arm */
    uwp_wxm_faces, ARRAY_SIZE( uwp_wxm_faces ),
};

static inline struct uwp_wxm_obj *wxm_from_closable( void *iface )
{
    return CONTAINING_RECORD( iface, struct uwp_wxm_obj, lpVtbl_closable );
}

static inline struct winrt_obj *wxm_core_from_obj( struct uwp_wxm_obj *impl )
{
    return &CONTAINING_RECORD( impl, struct uwp_wxm_object, obj )->core;
}

static HRESULT WINAPI uwp_wxm_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_wxm_obj *impl = CONTAINING_RECORD( iface, struct uwp_wxm_obj, lpVtbl );
    return winrt_obj_qi( wxm_core_from_obj( impl ), iface, iid, out );
}
static ULONG WINAPI uwp_wxm_AddRef( void *iface )
{
    struct uwp_wxm_obj *impl = CONTAINING_RECORD( iface, struct uwp_wxm_obj, lpVtbl );
    return winrt_obj_addref( wxm_core_from_obj( impl ) );
}
static ULONG WINAPI uwp_wxm_Release( void *iface )
{
    struct uwp_wxm_obj *impl = CONTAINING_RECORD( iface, struct uwp_wxm_obj, lpVtbl );
    return winrt_obj_release( wxm_core_from_obj( impl ) );
}
static HRESULT WINAPI uwp_wxm_GetIids( void *iface, ULONG *cnt, IID **iids )
{
    if (cnt) *cnt = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_wxm_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Hosting.WindowsXamlManager", 42, name );
}

/* instance slot: uwp_wxm_obj carries the dialect flag (the statics vtbls share
 * uwp_wxm_GetRuntimeClassName and must not re-interpret their iface) */
static HRESULT WINAPI uwp_wxm_instance_GetRuntimeClassName( void *iface, HSTRING *name )
{
    struct uwp_wxm_obj *impl = CONTAINING_RECORD( iface, struct uwp_wxm_obj, lpVtbl );
    if (impl->is_winui3)
        return WindowsCreateString( L"Microsoft.UI.Xaml.Hosting.WindowsXamlManager", 44, name );
    return WindowsCreateString( L"Windows.UI.Xaml.Hosting.WindowsXamlManager", 42, name );
}
static HRESULT WINAPI uwp_wxm_GetTrustLevel( void *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI uwp_wxm_closable_QI( void *iface, REFIID iid, void **out )
{
    return uwp_wxm_QI( wxm_from_closable( iface ), iid, out );
}
static ULONG WINAPI uwp_wxm_closable_AddRef( void *iface )
{
    return uwp_wxm_AddRef( wxm_from_closable( iface ) );
}
static ULONG WINAPI uwp_wxm_closable_Release( void *iface )
{
    return uwp_wxm_Release( wxm_from_closable( iface ) );
}
static HRESULT WINAPI uwp_wxm_closable_Close( void *iface )
{
    return S_OK;
}
static const void *uwp_wxm_vtbl[] =
{
    uwp_wxm_QI, uwp_wxm_AddRef, uwp_wxm_Release,
    uwp_wxm_GetIids, uwp_wxm_instance_GetRuntimeClassName, uwp_wxm_GetTrustLevel,
};
static const void *uwp_wxm_closable_vtbl[] =
{
    uwp_wxm_closable_QI, uwp_wxm_closable_AddRef, uwp_wxm_closable_Release,
    uwp_wxm_GetIids, uwp_wxm_GetRuntimeClassName, uwp_wxm_GetTrustLevel,
    uwp_wxm_closable_Close,
};

static struct uwp_wxm_object *wxm_object_alloc( BOOL is_winui3 )
{
    struct uwp_wxm_object *o = calloc( 1, sizeof(*o) );
    if (!o) return NULL;
    o->obj.lpVtbl = uwp_wxm_vtbl;
    o->obj.lpVtbl_closable = uwp_wxm_closable_vtbl;
    o->obj.ref = 1;
    o->obj.is_winui3 = is_winui3;
    winrt_obj_init_flat_refs( &o->core, &uwp_wxm_type, (void *)&o->obj.lpVtbl, 1 );
    o->core.tracker_face = wxm_decline_tracker;
    return o;
}

/* Phase D8: the two fixed WindowsXamlManager statics singletons keep their
 * historical raw vtbl-pointer slot variables at offset 0 and run through
 * flat cores (FLAT|AGILE|FIXED, AddRef 2 / Release 1).  Both share the legacy
 * statics QI contract: the UWP statics IID is the only face arm, and the
 * combase tracker face is declined rather than resolved. */
static struct winrt_obj uwp_wxm_statics_core;
static struct winrt_obj uwp_wxm_statics_winui3_core;
static const struct winrt_flat_face_entry uwp_wxm_statics_faces[] =
{
    { &IID_IWindowsXamlManagerStatics_UWP, 0 },
};
static const struct winrt_type uwp_wxm_statics_type =
{
    "Windows.UI.Xaml.Hosting.WindowsXamlManager statics",
    NULL, 0, /* faces unused for flat types */
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, /* activate */
    NULL, /* destroy: fixed singleton never freed */
    NULL, 0, /* reject_iids */
    uwp_wxm_statics_faces, ARRAY_SIZE( uwp_wxm_statics_faces ),
};

static HRESULT WINAPI uwp_wxm_statics_QI( void *iface, REFIID iid, void **out )
{
    return winrt_obj_qi( &uwp_wxm_statics_core, iface, iid, out );
}
static ULONG WINAPI uwp_wxm_statics_AddRef( void *iface )
{
    return winrt_obj_addref( &uwp_wxm_statics_core );
}
static ULONG WINAPI uwp_wxm_statics_Release( void *iface )
{
    return winrt_obj_release( &uwp_wxm_statics_core );
}
static HRESULT WINAPI uwp_wxm_statics_InitializeForCurrentThread( void *iface, void **out )
{
    struct uwp_wxm_object *o;
    struct uwp_wxm_obj *impl;
    HMODULE cm;
    if (!out) return E_POINTER;
    *out = NULL;
    o = wxm_object_alloc( FALSE );
    if (!o) return E_OUTOFMEMORY;
    impl = &o->obj;
    cm = LoadLibraryW( L"coremessaging.dll" );
    if (cm)
    {
        struct dq_opts { DWORD size; int thread_type; int apt_type; } opts = { sizeof(opts), 2, 2 };
        typedef HRESULT (WINAPI *pCreateDQ)( struct dq_opts, void ** );
        pCreateDQ pfn = (pCreateDQ)GetProcAddress( cm, "CreateDispatcherQueueController" );
        if (pfn) pfn( opts, (void **)&impl->dq_controller );
    }
    *out = &impl->lpVtbl;
    TRACE( "wxm InitializeForCurrentThread iface %p -> manager %p\n", iface, *out );
    return S_OK;
}
static const void *uwp_wxm_statics_vtbl[] =
{
    uwp_wxm_statics_QI, uwp_wxm_statics_AddRef, uwp_wxm_statics_Release,
    uwp_wxm_GetIids, uwp_wxm_GetRuntimeClassName, uwp_wxm_GetTrustLevel,
    uwp_wxm_statics_InitializeForCurrentThread,
};
const void *uwp_wxm_statics_obj = uwp_wxm_statics_vtbl;

/* WinUI3 (Microsoft.UI.Xaml.Hosting.WindowsXamlManager) dialect: the Windows
 * App SDK projection serves IWindowsXamlManagerStatics
 * {56cb591d-de97-539f-881d-8ccdc44fa6c4} (GUID proven against PaintUI.dll's
 * .rdata blob next to the 44-char class name; its generated factory wrapper
 * failfasts when the activation factory refuses this QI). The statics add
 * UninitializeForCurrentThread at slot 7. */

static HRESULT WINAPI uwp_wxm_statics_GetRuntimeClassName_WinUI3( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Microsoft.UI.Xaml.Hosting.WindowsXamlManager", 44, name );
}

static HRESULT WINAPI uwp_wxm_statics_UninitializeForCurrentThread_WinUI3( void *iface )
{
    /* The WinUI3 statics tear down the thread's DispatcherQueueController. The
     * controllers this layer hands out are owned by the caller through the
     * manager object (released in uwp_wxm_Release), so nothing to unwind here;
     * return S_OK the way the runtime does for a thread with no live manager. */
    return S_OK;
}

/* thin wrapper so the manager object reports the WinUI3 dialect runtime name */
static HRESULT WINAPI uwp_wxm_statics_InitializeForCurrentThread_WinUI3( void *iface, void **out )
{
    struct uwp_wxm_obj *impl;
    HRESULT hr = uwp_wxm_statics_InitializeForCurrentThread( iface, out );
    if (SUCCEEDED(hr) && *out)
    {
        impl = CONTAINING_RECORD( *out, struct uwp_wxm_obj, lpVtbl );
        impl->is_winui3 = TRUE;
    }
    return hr;
}

static HRESULT WINAPI uwp_wxm_statics_winui3_QI( void *iface, REFIID iid, void **out )
{
    return winrt_obj_qi( &uwp_wxm_statics_winui3_core, iface, iid, out );
}
static ULONG WINAPI uwp_wxm_statics_winui3_AddRef( void *iface )
{
    return winrt_obj_addref( &uwp_wxm_statics_winui3_core );
}
static ULONG WINAPI uwp_wxm_statics_winui3_Release( void *iface )
{
    return winrt_obj_release( &uwp_wxm_statics_winui3_core );
}

static const void *uwp_wxm_statics_winui3_vtbl[] =
{
    uwp_wxm_statics_winui3_QI, uwp_wxm_statics_winui3_AddRef, uwp_wxm_statics_winui3_Release,
    uwp_wxm_GetIids, uwp_wxm_statics_GetRuntimeClassName_WinUI3, uwp_wxm_GetTrustLevel,
    uwp_wxm_statics_InitializeForCurrentThread_WinUI3,
    uwp_wxm_statics_UninitializeForCurrentThread_WinUI3,
};
const void *uwp_wxm_statics_winui3_obj = uwp_wxm_statics_winui3_vtbl;

/* Phase D8: initialize the fixed WindowsXamlManager statics flat cores.  Both
 * historical statics QI chains never consulted the combase tracker face, so
 * they install the decline hook. */
void uwp_island_objects_init( void )
{
    winrt_obj_init_flat_refs( &uwp_wxm_statics_core, &uwp_wxm_statics_type,
                              (void *)&uwp_wxm_statics_obj, 1 );
    uwp_wxm_statics_core.tracker_face = wxm_decline_tracker;
    winrt_obj_init_flat_refs( &uwp_wxm_statics_winui3_core, &uwp_wxm_statics_type,
                              (void *)&uwp_wxm_statics_winui3_obj, 1 );
    uwp_wxm_statics_winui3_core.tracker_face = wxm_decline_tracker;
}

/* Phase D8 test hook: kind 0/1 allocate fresh UWP/WinUI3 dialect manager
 * objects with one caller-owned core ref (final Release destroys/tears down
 * dq_controller); kind 2/3 return the fixed UWP/WinUI3 statics objects. */
void * WINAPI uwp_test_xaml_island_helper( UINT32 kind )
{
    switch (kind)
    {
    case 0:
    case 1:
    {
        struct uwp_wxm_object *o = wxm_object_alloc( kind == 1 );
        return o ? (void *)&o->obj.lpVtbl : NULL;
    }
    case 2: return (void *)&uwp_wxm_statics_obj;
    case 3: return (void *)&uwp_wxm_statics_winui3_obj;
    default: return NULL;
    }
}
