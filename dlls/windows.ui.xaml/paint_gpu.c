/* WinRT Windows.UI.Xaml GPU Visual Tree Renderer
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
#include "private.h"
#include "uwp_private.h"
WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static inline UINT32 cr_to_argb( COLORREF cr )
{
    return uwp_cr_to_argb( cr );
}

static __thread struct uwp_element *g_paint_ancestors[48];
static __thread int g_paint_depth = 0;

static void uwp_gpu_paint_element_inner( ID3D11DeviceContext *ctx, struct uwp_element *el )
{
    COLORREF surface_bg = g_paint_page_bg;
    BOOL out_of_view = FALSE;
    TRACE( "paint-enter %s (%s) bounds=%d (%ld,%ld-%ld,%ld) bg=%d:%08x vis=%u kids=%p content=%p\n",
           debugstr_w(el ? el->class_name : L"?"), debugstr_w(el ? el->name : L"?"),
           el ? el->has_bounds : 0,
           el ? el->bounds.left : 0, el ? el->bounds.top : 0,
           el ? el->bounds.right : 0, el ? el->bounds.bottom : 0,
           el ? el->has_bg : 0, el ? el->bg_argb : 0,
           el ? el->visibility : 0xffff,
           (void *)(el ? el->children_coll : NULL), (void *)(el ? el->content : NULL) );
    if (!el || !el->has_bounds || el->visibility != 0 || el->opacity <= 0.005) return;
    if (el->kind == UWP_KIND_POPUP) return;
    if (!wcscmp( el->class_name, L"Windows.UI.Xaml.DeferredElement" ) && !el->content && !el->children_coll)
    {
        /* Tab container mirror: the native TabView virtualizes tab headers as
         * DeferredElement placeholders with no mirrored subtree.  Paint the
         * tab title (resolved from the owning TabView's item source) inside
         * the pill bounds so the strip shows its content. */
        struct uwp_element *strip = el->parent;
        struct uwp_element *tv = NULL;
        int idx = -1, i2;
        if (strip && strip->children_coll &&
            (wcsstr( strip->class_name, L"Panel" ) || wcsstr( strip->class_name, L"View" )))
        {
            struct uwp_vec_view *sv = CONTAINING_RECORD( strip->children_coll, struct uwp_vec_view, IInspectable_iface );
            unsigned int kk;
            for (kk = 0; kk < sv->count; kk++)
                if (uwp_elem_from_any( sv->items[kk] ) == el) { idx = (int)kk; break; }
        }
        if (idx >= 0)
        {
            /* Locate the TabView control: nearest ancestor-chain TabView via
             * the page scope's named tree. */
            struct uwp_element *scope = el->owner_component ? uwp_elem_from_any( el->owner_component ) : NULL;
            for (i2 = 0; i2 < 24 && scope && !tv; i2++)
            {
                int q;
                for (q = 0; q < scope->named_cnt; q++)
                {
                    struct uwp_element *ne = scope->named_elems[q];
                    if (ne && wcsstr( ne->class_name, L"TabView" ) &&
                        !wcsstr( ne->class_name, L"TabViewItem" ) && !wcsstr( ne->class_name, L"TabViewListView" ))
                    {
                        tv = ne;
                        break;
                    }
                }
                scope = scope->parent;
            }
        }
        if (tv && tv->has_bounds && (el->bounds.right - el->bounds.left) > 40 &&
            (el->bounds.bottom - el->bounds.top) >= 24)
        {
            IInspectable *items[64];
            int n = uwp_tabview_get_items( tv, items, (int)ARRAY_SIZE(items) );
            if (n > 0)
            {
                WCHAR title[128] = {0};
                RECT trc = el->bounds;
                BOOL light = uwp_is_light_theme( tv );
                COLORREF fg = light ? RGB( 26, 26, 26 ) : RGB( 255, 255, 255 );
                BOOL sel = FALSE;
                IInspectable *selected = tv->nav ? tv->nav->selected_item : NULL;
                if (idx < n && selected && items[idx] == selected) sel = TRUE;
                uwp_tabview_get_item_title( items[idx < n ? idx : n - 1], title, ARRAY_SIZE(title) );
                if (sel)
                {
                    COLORREF sel_bg = uwp_paint_resolve_color( tv, L"TabViewItemHeaderBackgroundSelected",
                                                               light ? RGB( 250, 250, 250 ) : RGB( 44, 44, 44 ),
                                                               RGB( 32, 32, 32 ) );
                    xaml_gpu_push_rect( (float)trc.left, (float)trc.top, (float)trc.right, (float)trc.bottom,
                                        NULL, 0.0f, cr_to_argb( sel_bg ), 0, 0.0f, 1.0f );
                }
                trc.left += 12;
                trc.right = max( trc.left, trc.right - 10 );
                xaml_gpu_push_text( ctx, title, 13, sel ? FW_SEMIBOLD : FW_NORMAL,
                                    DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                                    &trc, NULL, fg, 1.0f );
            }
            for (i2 = 0; i2 < n; i2++) IInspectable_Release( items[i2] );
        }
        return;
    }
    if ((el->class_flags & UWP_CF_TOOLTIP) && !el->is_open) return;
    if (el->ecp_host_visual)
    {
        IDCompositionVisual_SetOffsetX( el->ecp_host_visual, (float)el->bounds.left );
        IDCompositionVisual_SetOffsetY( el->ecp_host_visual, (float)el->bounds.top );
    }
    if ((el->class_flags & UWP_CF_INFO_BADGE) && !uwp_has_text( el )) return;
    if (UWP_EV_CNT( el, evc_reg ) > 0 && !el->evc_fired)
        uwp_fire_evc_if_needed( el );
    if (el->items_source && !uwp_panel_has_concrete_child( el ))
    {
        uwp_items_ctrl_materialize_source( el, el->items_source );
        if (el->children_coll)
        {
            g_layout_dirty = TRUE;
            uwp_invalidate_window();
        }
    }

    if (g_paint_win_w > 0 && g_paint_win_h > 0 &&
        el->bounds.right > el->bounds.left && el->bounds.bottom > el->bounds.top)
    {
        BOOL has_clip = FALSE;
        RECT vis_rc = { 0, 0, g_paint_win_w, g_paint_win_h }, clip_rc = { 0 };
        xaml_gpu_get_clip( &has_clip, &clip_rc );
        if (has_clip)
        {
            if (clip_rc.left > vis_rc.left) vis_rc.left = clip_rc.left;
            if (clip_rc.top > vis_rc.top) vis_rc.top = clip_rc.top;
            if (clip_rc.right < vis_rc.right) vis_rc.right = clip_rc.right;
            if (clip_rc.bottom < vis_rc.bottom) vis_rc.bottom = clip_rc.bottom;
        }
        if (el->bounds.right <= vis_rc.left || el->bounds.left >= vis_rc.right ||
            el->bounds.bottom <= vis_rc.top || el->bounds.top >= vis_rc.bottom)
        {
            out_of_view = TRUE;
            /* Leaf widgets, clipping ScrollViewers, and self-contained cards/buttons skip recursion too. */
            if ((!el->content && !el->children_coll) ||
                uwp_is_scroll_viewer( el ) ||
                el->kind == UWP_KIND_IMAGE ||
                el->kind == UWP_KIND_BUTTON ||
                el->kind == UWP_KIND_TOGGLE_BUTTON ||
                el->kind == UWP_KIND_TEXT_BLOCK ||
                el->kind == UWP_KIND_PROGRESS_RING ||
                uwp_is_combobox( el ) ||
                uwp_is_calendar_date_picker( el ) ||
                uwp_is_expander( el ) ||
                uwp_is_font_icon( el ) ||
                uwp_is_text_input( el ) ||
                (el->class_flags & (UWP_CF_MEDIA_PLAYER | UWP_CF_PROGRESS_BAR)) != 0)
                return;
        }
    }

    if (out_of_view) goto recurse_children;

    if (el->kind == UWP_KIND_IMAGE)
    {
        if (el->media && el->media->img_pixels) uwp_on_image_loaded( el );
        paint_gpu_image( ctx, el );
        return;
    }

    if (el->class_flags & UWP_CF_MEDIA_PLAYER)
    {
        paint_gpu_media( ctx, el );
        return;
    }

    if (el->scp_swapchain)
    {
        ID3D11Texture2D *src_tex = NULL;
        if (SUCCEEDED(IDXGISwapChain_GetBuffer( el->scp_swapchain, 0, &IID_ID3D11Texture2D, (void **)&src_tex )) && src_tex)
        {
            D3D11_TEXTURE2D_DESC sdesc;
            ID3D11Device *sdev = NULL;
            ID3D11DeviceContext *sctx = NULL;
            ID3D11Texture2D *staging = NULL;
            ID3D11Texture2D_GetDesc( src_tex, &sdesc );
            ID3D11Texture2D_GetDevice( src_tex, &sdev );
            if (sdev && sdesc.Width > 0 && sdesc.Height > 0)
            {
                D3D11_TEXTURE2D_DESC st_desc = sdesc;
                ID3D11Device_GetImmediateContext( sdev, &sctx );
                st_desc.Usage = D3D11_USAGE_STAGING;
                st_desc.BindFlags = 0;
                st_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                st_desc.MiscFlags = 0;
                st_desc.MipLevels = 1;
                st_desc.ArraySize = 1;
                st_desc.SampleDesc.Count = 1;
                st_desc.SampleDesc.Quality = 0;
                if (sctx && SUCCEEDED(ID3D11Device_CreateTexture2D( sdev, &st_desc, NULL, &staging )) && staging)
                {
                    D3D11_MAPPED_SUBRESOURCE mapped;
                    ID3D11DeviceContext_CopyResource( sctx, (ID3D11Resource *)staging, (ID3D11Resource *)src_tex );
                    if (SUCCEEDED(ID3D11DeviceContext_Map( sctx, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &mapped )))
                    {
                        BYTE *px = malloc( (size_t)sdesc.Width * sdesc.Height * 4 );
                        if (px)
                        {
                            UINT y;
                            float uv[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
                            for (y = 0; y < sdesc.Height; y++)
                            {
                                const BYTE *src_row = (const BYTE *)mapped.pData + y * mapped.RowPitch;
                                BYTE *dst_row = px + (size_t)y * sdesc.Width * 4;
                                memcpy( dst_row, src_row, sdesc.Width * 4 );
                            }
                            xaml_gpu_push_image_uv( ctx, (UINT64)(ULONG_PTR)el, px, sdesc.Width, sdesc.Height,
                                                    ++el->scp_seq, &el->bounds, uv, &el->bounds );
                            free( px );
                        }
                        ID3D11DeviceContext_Unmap( sctx, (ID3D11Resource *)staging, 0 );
                    }
                    ID3D11Texture2D_Release( staging );
                }
                if (sctx) ID3D11DeviceContext_Release( sctx );
            }
            if (sdev) ID3D11Device_Release( sdev );
            ID3D11Texture2D_Release( src_tex );
        }
    }

    if (uwp_is_combobox( el ))
    {
        paint_gpu_combobox( ctx, el, surface_bg );
        return;
    }

    if (uwp_is_calendar_date_picker( el ))
    {
        float sc = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0f;
        BOOL light = uwp_is_light_theme( el );
        RECT rc = el->bounds;
        RECT box_rc = rc;
        WCHAR date_buf[96] = {0};
        WCHAR cff_buf[64];
        UINT32 bg_c = light ? 0xf2ffffffu : 0x10ffffffu;
        UINT32 bd_c = el->is_dropdown_open
            ? cr_to_argb( uwp_paint_resolve_color( el, L"SystemAccentColor", RGB( 0, 120, 212 ), surface_bg ) )
            : (light ? 0x26000000u : 0x26ffffffu);
        COLORREF fg_c = light ? RGB( 28, 28, 28 ) : RGB( 245, 245, 245 );
        int fh = max( 12, (int)(14 * sc + 0.5f) );

        if (el->nav && el->nav->cdp_header[0])
        {
            RECT hrc = { rc.left, rc.top, rc.right, rc.top + (int)(22 * sc) };
            xaml_gpu_push_text( ctx, el->nav->cdp_header, max( 12, (int)(13 * sc + 0.5f) ), FW_NORMAL,
                                DT_LEFT | DT_VCENTER | DT_SINGLELINE, &hrc, NULL, fg_c, 1.0f );
            box_rc.top = min( rc.bottom - (int)(24 * sc), rc.top + (int)(24 * sc) );
        }
        xaml_gpu_push_rect( (float)box_rc.left, (float)box_rc.top, (float)box_rc.right, (float)box_rc.bottom,
                            NULL, 4.0f * sc, bg_c, bd_c, 1.0f, 1.0f );
        uwp_cdp_format_date( el, date_buf, ARRAY_SIZE(date_buf) );
        {
            RECT trc = { box_rc.left + (int)(10 * sc), box_rc.top, max( box_rc.left + (int)(10 * sc), box_rc.right - (int)(32 * sc) ), box_rc.bottom };
            xaml_gpu_push_text( ctx, date_buf, fh, FW_NORMAL, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                                &trc, NULL, fg_c, 1.0f );
        }
        {
            RECT irc = { max( box_rc.left, box_rc.right - (int)(30 * sc) ), box_rc.top, box_rc.right - (int)(6 * sc), box_rc.bottom };
            uwp_resolve_font_family( L"Segoe MDL2 Assets", cff_buf, ARRAY_SIZE(cff_buf) );
            xaml_gpu_push_text_font( ctx, L"\xE787", cff_buf[0] ? cff_buf : L"Segoe MDL2 Assets",
                                     max( 12, (int)(14 * sc + 0.5f) ), FW_NORMAL,
                                     DT_CENTER | DT_VCENTER | DT_SINGLELINE, &irc, NULL, fg_c, 1.0f );
        }
        return;
    }

    if (uwp_is_expander( el ))
    {
        float sc = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0f;
        BOOL light = uwp_is_light_theme( el );
        RECT rc = el->bounds;
        int hdr_h = (int)(64 * sc + 0.5f);
        struct uwp_element *he = el->pane ? uwp_elem_from_any( el->pane ) : NULL;
        struct uwp_element *be = el->content ? uwp_elem_from_any( el->content ) : NULL;
        UINT32 card_bg = light ? 0xb3ffffffu : 0x0dffffffu;
        UINT32 card_bd = light ? 0x18000000u : 0x18ffffffu;
        COLORREF fg_c = light ? RGB( 28, 28, 28 ) : RGB( 245, 245, 245 );
        WCHAR cff_buf[64];

        if (he && he != el && he->has_bounds && he->bounds.bottom + (int)(10 * sc) - rc.top > hdr_h)
            hdr_h = he->bounds.bottom + (int)(10 * sc) - rc.top;
        if (hdr_h > rc.bottom - rc.top) hdr_h = rc.bottom - rc.top;

        xaml_gpu_push_rect( (float)rc.left, (float)rc.top, (float)rc.right, (float)rc.bottom,
                            NULL, 4.0f * sc, card_bg, card_bd, 1.0f, 1.0f );
        if (he && he != el)
            uwp_gpu_paint_element( ctx, he );
        else if (!uwp_has_text( el ) && be && be != el)
        {
            uwp_gpu_paint_element( ctx, be );
            return;
        }
        else if (uwp_has_text( el ))
        {
            RECT trc = { rc.left + (int)(16 * sc), rc.top, rc.right - (int)(48 * sc), rc.top + hdr_h };
            xaml_gpu_push_text( ctx, uwp_elem_text( el ), max( 13, (int)(14 * sc + 0.5f) ), FW_NORMAL,
                                DT_LEFT | DT_VCENTER | DT_SINGLELINE, &trc, NULL, fg_c, 1.0f );
        }
        {
            RECT crc = { rc.right - (int)(40 * sc), rc.top, rc.right - (int)(12 * sc), rc.top + hdr_h };
            uwp_resolve_font_family( L"Segoe MDL2 Assets", cff_buf, ARRAY_SIZE(cff_buf) );
            xaml_gpu_push_text_font( ctx, el->is_open ? L"\xE70E" : L"\xE70D",
                                     cff_buf[0] ? cff_buf : L"Segoe MDL2 Assets",
                                     max( 11, (int)(12 * sc + 0.5f) ), FW_NORMAL,
                                     DT_CENTER | DT_VCENTER | DT_SINGLELINE, &crc, NULL, fg_c, 1.0f );
        }
        if (el->is_open && be && be != el)
        {
            xaml_gpu_push_rect( (float)rc.left, (float)(rc.top + hdr_h), (float)rc.right, (float)(rc.top + hdr_h + 1),
                                NULL, 0.0f, card_bd, 0, 0.0f, 1.0f );
            uwp_gpu_paint_element( ctx, be );
        }
        return;
    }

    if (el->fill_brush || el->ecp_visual || (el->class_flags & UWP_CF_RECTANGLE))
        paint_gpu_shape( ctx, el );

    if (uwp_is_font_icon( el ) && uwp_has_text( el ))
    {
        paint_gpu_font_icon( ctx, el, surface_bg );
        return;
    }

    if (uwp_is_animated_icon( el ) && !el->content && !el->children_coll)
    {
        paint_gpu_animated_icon( ctx, el, surface_bg );
        return;
    }

    if (el->kind == UWP_KIND_PROGRESS_RING)
    {
        paint_gpu_progress_ring( el, surface_bg );
        return;
    }

    if (el->class_flags & UWP_CF_PROGRESS_BAR)
    {
        paint_gpu_progress_bar( el, surface_bg );
        return;
    }

    if (el->class_flags & UWP_CF_APP_TITLE_BAR)
    {
        if (uwp_has_text( el ))
        {
            RECT rc = el->bounds;
            COLORREF tfg = uwp_paint_resolve_color( el, L"TextFillColorPrimaryBrush",
                                                    uwp_is_light_theme( el ) ? RGB( 26, 26, 26 ) : RGB( 255, 255, 255 ), surface_bg );
            RECT trc = { rc.left + 12, rc.top, rc.left + 200, rc.bottom };
            xaml_gpu_push_text( ctx, uwp_elem_text( el ), 13, FW_SEMIBOLD, DT_LEFT | DT_VCENTER | DT_SINGLELINE,
                                &trc, NULL, tfg, 1.0f );
        }
    }
    else if (uwp_is_text_input( el ))
    {
        paint_gpu_searchbox( ctx, el, surface_bg );
        return;
    }
    else if (uwp_is_teaching_tip( el ) && el->is_open)
    {
        RECT rc = el->bounds;
        COLORREF tbg, tbd;
        uwp_paint_resolve_teaching_tip_colors( el, surface_bg, &tbg, &tbd );
        xaml_gpu_push_rect( (float)rc.left, (float)rc.top, (float)rc.right, (float)rc.bottom, NULL,
                            4.0f, cr_to_argb( tbg ), cr_to_argb( tbd ), 1.0f, 1.0f );
    }
    else if (el->kind != UWP_KIND_BUTTON && el->kind != UWP_KIND_TOGGLE_BUTTON && el->kind != UWP_KIND_TEXT_BLOCK)
    {
        if (paint_gpu_container( ctx, el, surface_bg ))
            return;
    }

    if (uwp_is_toggle_switch( el ))
    {
        float sc = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0f;
        BOOL light = uwp_is_light_theme( el );
        BOOL on = (el->is_checked == 1);
        RECT rc = el->bounds;
        int cy = (rc.top + rc.bottom) / 2;
        int tw = (int)(40 * sc + 0.5f), th = (int)(20 * sc + 0.5f);
        int x0 = rc.left + max( 0, ((rc.right - rc.left) - tw) / 2 );
        int y0 = cy - th / 2;
        int kr = max( 5, (int)(6 * sc + 0.5f) );
        int kx = on ? (x0 + tw - (int)(10 * sc + 0.5f)) : (x0 + (int)(10 * sc + 0.5f));
        UINT32 acc_c = cr_to_argb( uwp_paint_resolve_color( el, L"SystemAccentColor",
                                                            light ? RGB( 0, 95, 184 ) : RGB( 96, 205, 255 ), surface_bg ) );
        UINT32 trk_bg = on ? acc_c : (el->is_hovered ? (light ? 0x10000000u : 0x16ffffffu) : 0x00000000u);
        UINT32 trk_bd = on ? acc_c : (light ? 0x99000000u : 0x99ffffffu);
        UINT32 knob_c = on ? (light ? 0xffffffffu : 0xff000000u) : (light ? 0xff5a5a5au : 0xffd0d0d0u);
        xaml_gpu_push_rect( (float)x0, (float)y0, (float)(x0 + tw), (float)(y0 + th), NULL,
                            (float)th * 0.5f, trk_bg, trk_bd, on ? 0.0f : 1.2f, 1.0f );
        xaml_gpu_push_rect( (float)(kx - kr), (float)(cy - kr), (float)(kx + kr), (float)(cy + kr), NULL,
                            (float)kr, knob_c, 0, 0.0f, 1.0f );
        return;
    }

    if ((el->kind == UWP_KIND_BUTTON || el->kind == UWP_KIND_TOGGLE_BUTTON) &&
        !((el->data_context || (el->content && !uwp_elem_from_any( el->content ) && el->content_kind != UWP_CONTENT_TEXT)) &&
          !(el->content && uwp_elem_from_any( el->content )) &&
          !el->template_root && !el->children_coll &&
          (el->bounds.right - el->bounds.left) >= 140 && (el->bounds.bottom - el->bounds.top) >= 56) &&
        !(el->kind == UWP_KIND_TOGGLE_BUTTON && (el->class_flags & UWP_CF_RADIO_BUTTON) && el->children_coll))
    {
        paint_gpu_button( ctx, el, surface_bg );
        return;
    }

    if (el->kind == UWP_KIND_TEXT_BLOCK)
    {
        if (paint_gpu_text( ctx, el, surface_bg ))
            return;
    }

    if (el->parent &&
        (!wcscmp( el->parent->name, L"MenuItemsHost" ) || !wcscmp( el->parent->name, L"FooterMenuItemsHost" )))
    {
        paint_gpu_nav_item( ctx, el );
        return;
    }

recurse_children:
    if (el->template_root && el->template_root != el &&
        !uwp_is_combobox( el ) && !uwp_is_expander( el ) && !uwp_is_nav_view( el ) &&
        !uwp_is_tabview( el ) && !uwp_is_toggle_switch( el ))
    {
        uwp_gpu_paint_element( ctx, el->template_root );
    }
    else if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el)
            uwp_gpu_paint_element( ctx, ch );
        else if (!out_of_view && el->kind == UWP_KIND_CONTENT_CONTROL &&
                 (!el->children_coll || CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface )->count == 0))
            paint_gpu_content_control_vm( ctx, el, surface_bg );
        if (uwp_is_two_pane_view( el ) && el->pane)
        {
            struct uwp_element *p2 = uwp_elem_from_any( el->pane );
            if (p2 && p2 != el && p2->has_bounds)
                uwp_gpu_paint_element( ctx, p2 );
        }
    }
    else if (!out_of_view && (el->class_flags & UWP_CF_CONTENT_PRESENTER) &&
             (!el->children_coll || CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface )->count == 0))
    {
        const WCHAR *cp_txt = uwp_has_text( el ) ? uwp_elem_text( el )
            : (el->templated_parent && !el->templated_parent->content && uwp_has_text( el->templated_parent )
               ? uwp_elem_text( el->templated_parent ) : L"");
        if (cp_txt[0])
        {
            struct uwp_element *ref_el = uwp_has_text( el ) ? el : el->templated_parent;
            WCHAR ff_buf[64];
            RECT trc = el->bounds;
            double fs = ref_el->has_font_size ? ref_el->font_size : 14.0;
            int fh = max( (int)(12 * g_layout_scale + 0.5f), min( (int)(26 * g_layout_scale + 0.5f), (int)(fs * g_layout_scale + 0.5f) ) );
            int fw = (ref_el->font_weight > 0) ? ref_el->font_weight : FW_SEMIBOLD;
            COLORREF tfg = (el->has_fg && el->fg_alpha > 0) ? blend_argb_over( el->fg_argb, surface_bg )
                : (ref_el->has_fg && ref_el->fg_alpha > 0 ? blend_argb_over( ref_el->fg_argb, surface_bg )
                   : uwp_paint_resolve_color( el, L"DefaultTextForegroundThemeBrush",
                                              uwp_is_light_theme( el ) ? RGB( 26, 26, 26 ) : RGB( 255, 255, 255 ), surface_bg ));
            xaml_gpu_push_text_font( ctx, cp_txt, uwp_resolve_elem_font_family( ref_el, ff_buf, ARRAY_SIZE(ff_buf) ),
                                     fh, fw, DT_SINGLELINE | DT_CENTER | DT_VCENTER, &trc, NULL, tfg, 1.0f );
        }
    }
    if (!out_of_view && !el->children_coll && !el->template_root &&
        el->kind != UWP_KIND_TEXT_BLOCK && el->kind != UWP_KIND_BORDER &&
        el->kind != UWP_KIND_TOGGLE_BUTTON &&
        (el->data_context || (el->content && !uwp_elem_from_any( el->content ))) &&
        !(el->content && uwp_elem_from_any( el->content )) &&
        (el->kind != UWP_KIND_CONTENT_CONTROL &&
         (el->kind != UWP_KIND_BUTTON || el->data_context || (el->content && el->content_kind != UWP_CONTENT_TEXT))) &&
        (el->bounds.right - el->bounds.left) >= 140 && (el->bounds.bottom - el->bounds.top) >= 56)
    {
        paint_gpu_vm_card( ctx, el );
    }
    if (!out_of_view && uwp_nav_is_overlay_open( el ) && el->nav && el->nav->nav_pane_bounds.right > el->nav->nav_pane_bounds.left)
    {
        RECT prc = el->nav->nav_pane_bounds;
        BOOL light = uwp_is_light_theme( el );
        UINT32 pane_bg = light ? 0xfff3f3f3u : 0xff27272bu;
        UINT32 pane_bd = light ? 0xffd4d4d8u : 0xff44444cu;
        xaml_gpu_push_rect( (float)prc.right, (float)prc.top, (float)(prc.right + 8), (float)prc.bottom, NULL,
                            0.0f, 0x38000000u, 0, 0.0f, 1.0f );
        xaml_gpu_push_rect( (float)prc.left, (float)prc.top, (float)prc.right, (float)prc.bottom, NULL,
                            0.0f, pane_bg, pane_bd, 1.0f, 1.0f );
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        BOOL has_hydrated = FALSE;
        if (children->count >= 2 && (el->kind == UWP_KIND_GRID || uwp_is_items_repeater( el )))
        {
            for (k = 0; k < children->count; k++)
            {
                struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
                if (ch && ch != el && ch->visibility == 0 &&
                    !uwp_is_skeleton_subtree( ch, 0 ) && uwp_subtree_has_content( ch ))
                {
                    has_hydrated = TRUE;
                    break;
                }
            }
        }
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            if (ch && ch != el)
            {
                if (has_hydrated && uwp_is_skeleton_subtree( ch, 0 ))
                    continue;
                uwp_gpu_paint_element( ctx, ch );
            }
        }
    }
    else if (el->named_cnt > 0 && !el->content && !el->template_root)
    {
        /* Control-as-root XAML: paint the named visual tree children. */
        int ni;
        for (ni = 0; ni < el->named_cnt; ni++)
        {
            struct uwp_element *ne = el->named_elems[ni];
            if (ne && ne != el && (!ne->parent || ne->parent == el))
                uwp_gpu_paint_element( ctx, ne );
        }
    }
}

void uwp_gpu_paint_element( ID3D11DeviceContext *ctx, struct uwp_element *el )
{
    BOOL pushed_clip = FALSE, prev_has_clip = FALSE;
    RECT prev_clip = { 0 };

    if (!el || g_paint_depth >= 48) return;
    if (el->has_bounds && uwp_is_scroll_viewer( el ) &&
        el->bounds.right > el->bounds.left && el->bounds.bottom > el->bounds.top)
    {
        RECT new_clip = el->bounds;
        xaml_gpu_get_clip( &prev_has_clip, &prev_clip );
        if (prev_has_clip)
        {
            if (new_clip.left < prev_clip.left) new_clip.left = prev_clip.left;
            if (new_clip.top < prev_clip.top) new_clip.top = prev_clip.top;
            if (new_clip.right > prev_clip.right) new_clip.right = prev_clip.right;
            if (new_clip.bottom > prev_clip.bottom) new_clip.bottom = prev_clip.bottom;
        }
        xaml_gpu_set_clip( &new_clip );
        pushed_clip = TRUE;
    }
    g_paint_ancestors[g_paint_depth++] = el;
    uwp_gpu_paint_element_inner( ctx, el );
    g_paint_depth--;
    if (pushed_clip)
    {
        int vp_h = el->bounds.bottom - el->bounds.top;
        if (el->scroll_extent_h > vp_h && vp_h > 24)
        {
            int track_h = vp_h - 8;
            int thumb_h = max( 24, (int)((INT64)track_h * vp_h / el->scroll_extent_h) );
            int max_scroll = el->scroll_extent_h - vp_h;
            int clamped_y = min( max( 0, el->scroll_y ), max_scroll );
            int thumb_y = el->bounds.top + 4 + (max_scroll > 0 ? (int)((INT64)(track_h - thumb_h) * clamped_y / max_scroll) : 0);
            BOOL light = uwp_is_light_theme( el );
            UINT32 thumb_argb = light ? 0x70606060u : 0x70a0a0a8u;
            xaml_gpu_push_rect( (float)(el->bounds.right - 7), (float)thumb_y,
                                (float)(el->bounds.right - 3), (float)(thumb_y + thumb_h),
                                &el->bounds, 2.0f, thumb_argb, 0, 0.0f, 1.0f );
        }
        xaml_gpu_set_clip( prev_has_clip ? &prev_clip : NULL );
    }
}

static void uwp_gpu_paint_cdp_popup( ID3D11DeviceContext *ctx, int width, int height )
{
    static const WCHAR * const months[12] = {
        L"January", L"February", L"March", L"April", L"May", L"June",
        L"July", L"August", L"September", L"October", L"November", L"December"
    };
    static const WCHAR * const dows[7] = { L"Su", L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa" };
    struct uwp_element *cdp = g_open_cdp;
    struct uwp_nav_ext *ne;
    RECT prc;
    float sc = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0f;
    BOOL light;
    UINT32 bg_c, bd_c, acc_c;
    COLORREF fg_c, dim_c, acc_fg;
    int vy, vm, sy = 0, sm = 0, sd = 0, fdow, dim, row, col, cell_w, cell_h, grid_top, hdr_h;
    WCHAR hdr_buf[64], cff_buf[64];

    if (!cdp || !cdp->is_dropdown_open || !cdp->has_bounds || cdp->visibility != 0) return;
    if (!uwp_cdp_compute_popup_rect( cdp, width, height, &prc )) return;
    ne = uwp_elem_ensure_nav( cdp );
    if (!ne) return;

    if (ne->cdp_has_date)
        uwp_cdp_ticks_to_ymd( ne->cdp_date_ticks, &sy, &sm, &sd );
    vy = (ne->cdp_view_year > 0) ? ne->cdp_view_year : (sy > 0 ? sy : 2026);
    vm = (ne->cdp_view_month >= 1 && ne->cdp_view_month <= 12) ? ne->cdp_view_month : (sm > 0 ? sm : 11);

    light = uwp_is_light_theme( cdp );
    bg_c = light ? 0xfff9f9f9u : 0xff2c2c2cu;
    bd_c = light ? 0x33000000u : 0x33ffffffu;
    acc_c = cr_to_argb( uwp_paint_resolve_color( cdp, L"SystemAccentColor", RGB( 0, 120, 212 ),
                                                 light ? RGB( 249, 249, 249 ) : RGB( 44, 44, 44 ) ) );
    fg_c = light ? RGB( 24, 24, 24 ) : RGB( 248, 248, 248 );
    dim_c = light ? RGB( 130, 130, 130 ) : RGB( 150, 150, 150 );
    acc_fg = RGB( 255, 255, 255 );

    xaml_gpu_push_rect( (float)prc.left, (float)prc.top, (float)prc.right, (float)prc.bottom,
                        NULL, 6.0f * sc, bg_c, bd_c, 1.0f, 1.0f );

    hdr_h = (int)(36 * sc + 0.5f);
    swprintf( hdr_buf, ARRAY_SIZE(hdr_buf), L"%s %d", months[vm - 1], vy );
    {
        RECT mrc = { prc.left + (int)(12 * sc), prc.top + (int)(4 * sc), prc.right - (int)(68 * sc), prc.top + hdr_h };
        xaml_gpu_push_text( ctx, hdr_buf, max( 12, (int)(14 * sc + 0.5f) ), FW_SEMIBOLD,
                            DT_LEFT | DT_VCENTER | DT_SINGLELINE, &mrc, NULL, fg_c, 1.0f );
    }
    uwp_resolve_font_family( L"Segoe MDL2 Assets", cff_buf, ARRAY_SIZE(cff_buf) );
    {
        RECT prev_rc = { prc.right - (int)(64 * sc), prc.top + (int)(4 * sc), prc.right - (int)(34 * sc), prc.top + hdr_h };
        RECT next_rc = { prc.right - (int)(34 * sc), prc.top + (int)(4 * sc), prc.right - (int)(4 * sc), prc.top + hdr_h };
        xaml_gpu_push_text_font( ctx, L"\xE76B", cff_buf[0] ? cff_buf : L"Segoe MDL2 Assets",
                                 max( 11, (int)(12 * sc + 0.5f) ), FW_NORMAL, DT_CENTER | DT_VCENTER | DT_SINGLELINE,
                                 &prev_rc, NULL, fg_c, 1.0f );
        xaml_gpu_push_text_font( ctx, L"\xE76C", cff_buf[0] ? cff_buf : L"Segoe MDL2 Assets",
                                 max( 11, (int)(12 * sc + 0.5f) ), FW_NORMAL, DT_CENTER | DT_VCENTER | DT_SINGLELINE,
                                 &next_rc, NULL, fg_c, 1.0f );
    }

    cell_w = (prc.right - prc.left - (int)(16 * sc)) / 7;
    cell_h = (int)(34 * sc + 0.5f);
    {
        int dow_top = prc.top + hdr_h + (int)(4 * sc);
        for (col = 0; col < 7; col++)
        {
            RECT drc = { prc.left + (int)(8 * sc) + col * cell_w, dow_top,
                         prc.left + (int)(8 * sc) + (col + 1) * cell_w, dow_top + (int)(24 * sc) };
            xaml_gpu_push_text( ctx, dows[col], max( 11, (int)(12 * sc + 0.5f) ), FW_SEMIBOLD,
                                DT_CENTER | DT_VCENTER | DT_SINGLELINE, &drc, NULL, dim_c, 1.0f );
        }
        grid_top = dow_top + (int)(26 * sc);
    }

    fdow = uwp_cdp_first_dow( vy, vm );
    dim = uwp_cdp_days_in_month( vy, vm );
    for (row = 0; row < 6; row++)
    {
        for (col = 0; col < 7; col++)
        {
            int day = row * 7 + col - fdow + 1;
            RECT crc;
            WCHAR dbuf[8];
            BOOL is_sel;
            if (day < 1 || day > dim) continue;
            SetRect( &crc, prc.left + (int)(8 * sc) + col * cell_w, grid_top + row * cell_h,
                     prc.left + (int)(8 * sc) + (col + 1) * cell_w, grid_top + (row + 1) * cell_h );
            is_sel = (ne->cdp_has_date && vy == sy && vm == sm && day == sd);
            if (is_sel)
                xaml_gpu_push_rect( (float)(crc.left + 2), (float)(crc.top + 2), (float)(crc.right - 2), (float)(crc.bottom - 2),
                                    NULL, (float)(min( cell_w, cell_h ) / 2), acc_c, 0, 0.0f, 1.0f );
            swprintf( dbuf, ARRAY_SIZE(dbuf), L"%d", day );
            xaml_gpu_push_text( ctx, dbuf, max( 11, (int)(13 * sc + 0.5f) ), is_sel ? FW_SEMIBOLD : FW_NORMAL,
                                DT_CENTER | DT_VCENTER | DT_SINGLELINE, &crc, NULL, is_sel ? acc_fg : fg_c, 1.0f );
        }
    }
}

static void uwp_gpu_paint_combobox_popup( ID3D11DeviceContext *ctx, int width, int height )
{
    struct uwp_element *cb = g_open_combobox;
    IInspectable *items[256];
    int count, i, item_h = 32, vis_cnt = 0, pad_y = 4;
    RECT prc;
    BOOL light;
    UINT32 bg_argb, bd_argb, sel_argb, hov_argb;
    COLORREF fg_cr, accent_cr;
    int fh;

    if (!cb || !cb->is_dropdown_open || !cb->has_bounds || cb->visibility != 0) return;
    count = uwp_selector_get_items( cb, items, ARRAY_SIZE(items) );
    if (count <= 0) return;
    if (!uwp_combobox_compute_popup_rect( cb, count, width, height, &prc, &item_h, &vis_cnt, &pad_y ))
    {
        for (i = 0; i < count; i++) IInspectable_Release( items[i] );
        return;
    }

    light = uwp_is_light_theme( cb );
    bg_argb = light ? 0xfff9f9f9u : 0xff2c2c30u;
    bd_argb = light ? 0xffceced4u : 0xff52525au;
    sel_argb = light ? 0xffe6e6ecu : 0xff3b3b42u;
    hov_argb = light ? 0xffededf2u : 0xff35353cu;
    fg_cr = light ? RGB( 24, 24, 28 ) : RGB( 245, 245, 248 );
    accent_cr = light ? RGB( 0, 103, 192 ) : RGB( 96, 205, 255 );
    fh = max( (int)(12 * g_layout_scale + 0.5f),
              min( (int)(16 * g_layout_scale + 0.5f),
                   (int)((cb->has_font_size ? cb->font_size : 14.0) * g_layout_scale + 0.5f) ) );

    /* Subtle drop shadow + rounded themed popup surface */
    xaml_gpu_push_rect( (float)(prc.left - 2), (float)(prc.top + 2), (float)(prc.right + 2), (float)(prc.bottom + 4),
                        NULL, 8.0f, 0x48000000u, 0, 0.0f, 1.0f );
    xaml_gpu_push_rect( (float)prc.left, (float)prc.top, (float)prc.right, (float)prc.bottom,
                        NULL, 6.0f, bg_argb, bd_argb, 1.0f, 1.0f );

    for (i = 0; i < vis_cnt && (cb->dropdown_scroll_offset + i) < count; i++)
    {
        int idx = cb->dropdown_scroll_offset + i;
        RECT rrc, trc;
        WCHAR label[128] = {0};
        IInspectable *sel = uwp_elem_selected_item( cb );
        BOOL is_sel = (idx == uwp_elem_selected_index( cb )) || (sel && items[idx] == sel);
        BOOL is_hov = (idx == cb->hovered_dropdown_idx);

        SetRect( &rrc, prc.left + 4, prc.top + pad_y + i * item_h, prc.right - 4, prc.top + pad_y + (i + 1) * item_h );
        if (is_sel || is_hov)
            xaml_gpu_push_rect( (float)rrc.left, (float)rrc.top, (float)rrc.right, (float)rrc.bottom,
                                &prc, 4.0f, is_sel ? sel_argb : hov_argb, 0, 0.0f, 1.0f );
        if (is_sel)
        {
            int ym = (rrc.top + rrc.bottom) / 2;
            xaml_gpu_push_rect( (float)rrc.left, (float)(ym - 8), (float)(rrc.left + 3), (float)(ym + 8),
                                &prc, 1.5f, cr_to_argb( accent_cr ), 0, 0.0f, 1.0f );
        }
        uwp_combobox_get_item_label( cb, items[idx], label, ARRAY_SIZE(label) );
        if (label[0])
        {
            SetRect( &trc, rrc.left + 12, rrc.top, rrc.right - 10, rrc.bottom );
            xaml_gpu_push_text( ctx, label, fh, is_sel ? FW_SEMIBOLD : FW_NORMAL,
                                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                                &trc, &prc, fg_cr, 1.0f );
        }
    }

    if (count > vis_cnt)
    {
        int track_h = max( 16, (prc.bottom - prc.top) - pad_y * 2 );
        int thumb_h = max( 18, (track_h * vis_cnt) / count );
        int max_scroll = max( 1, count - vis_cnt );
        int thumb_y = prc.top + pad_y + ((track_h - thumb_h) * cb->dropdown_scroll_offset) / max_scroll;
        xaml_gpu_push_rect( (float)(prc.right - 5), (float)thumb_y, (float)(prc.right - 2), (float)(thumb_y + thumb_h),
                            &prc, 1.5f, light ? 0x66000000u : 0x66ffffffu, 0, 0.0f, 1.0f );
    }

    for (i = 0; i < count; i++) IInspectable_Release( items[i] );
}

static void uwp_gpu_paint_asb_popup( ID3D11DeviceContext *ctx, int width, int height )
{
    struct uwp_element *asb = g_focused_textbox;
    IInspectable *items[32];
    int count, i, item_h = 38, vis_cnt = 0, pad_y = 6;
    RECT prc;
    BOOL light;
    UINT32 bg_argb, bd_argb, hov_argb;
    COLORREF fg_cr, sub_cr;
    int fh, sfh, icon_fh;

    if (!uwp_is_autosuggest( asb )) return;
    if (!asb->has_bounds || asb->visibility != 0) return;
    if (!asb->is_open) return;
    if (asb->items_source && !uwp_panel_has_concrete_child( asb ))
        uwp_items_ctrl_materialize_source( asb, asb->items_source );
    count = uwp_asb_get_suggestions( asb, items, ARRAY_SIZE(items) );
    if (count <= 0) return;
    if (!uwp_asb_compute_popup_rect( asb, count, width, height, &prc, &item_h, &vis_cnt, &pad_y ))
    {
        for (i = 0; i < count; i++) IInspectable_Release( items[i] );
        return;
    }

    light = uwp_is_light_theme( asb );
    bg_argb = light ? 0xfffcfcfcu : 0xff2c2c30u;
    bd_argb = light ? 0xffceced4u : 0xff52525au;
    hov_argb = light ? 0xffededf2u : 0xff383840u;
    fg_cr = light ? RGB( 24, 24, 28 ) : RGB( 245, 245, 248 );
    sub_cr = light ? RGB( 96, 96, 104 ) : RGB( 172, 172, 180 );
    fh = max( 12, (int)(14.0f * g_layout_scale + 0.5f) );
    sfh = max( 11, (int)(12.0f * g_layout_scale + 0.5f) );
    icon_fh = max( 12, (int)(14.0f * g_layout_scale + 0.5f) );

    xaml_gpu_push_rect( (float)(prc.left - 2), (float)(prc.top + 2), (float)(prc.right + 2), (float)(prc.bottom + 4),
                        NULL, 8.0f, 0x48000000u, 0, 0.0f, 1.0f );
    xaml_gpu_push_rect( (float)prc.left, (float)prc.top, (float)prc.right, (float)prc.bottom,
                        NULL, 6.0f, bg_argb, bd_argb, 1.0f, 1.0f );

    for (i = 0; i < vis_cnt && (asb->dropdown_scroll_offset + i) < count; i++)
    {
        int idx = asb->dropdown_scroll_offset + i;
        RECT rrc, irc, trc;
        WCHAR prim[128] = {0}, sec[128] = {0};
        BOOL is_hov = (idx == asb->hovered_dropdown_idx);

        SetRect( &rrc, prc.left + 4, prc.top + pad_y + i * item_h, prc.right - 4, prc.top + pad_y + (i + 1) * item_h );
        if (is_hov)
            xaml_gpu_push_rect( (float)rrc.left, (float)rrc.top, (float)rrc.right, (float)rrc.bottom,
                                &prc, 4.0f, hov_argb, 0, 0.0f, 1.0f );
        uwp_asb_get_item_label( asb, idx, items[idx], prim, ARRAY_SIZE(prim), sec, ARRAY_SIZE(sec) );
        SetRect( &irc, rrc.left + 8, rrc.top, rrc.left + 32, rrc.bottom );
        xaml_gpu_push_text_font( ctx, L"\xE721", L"Segoe MDL2 Assets", icon_fh, FW_NORMAL,
                                 DT_CENTER | DT_VCENTER | DT_SINGLELINE, &irc, &prc, sub_cr, 1.0f );
        if (prim[0])
        {
            if (sec[0])
            {
                RECT src_rc;
                int mid_y = (rrc.top + rrc.bottom) / 2;
                SetRect( &trc, rrc.left + 36, rrc.top + 2, rrc.right - 10, mid_y + 2 );
                SetRect( &src_rc, rrc.left + 36, mid_y, rrc.right - 10, rrc.bottom - 2 );
                xaml_gpu_push_text( ctx, prim, fh, FW_SEMIBOLD,
                                    DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                                    &trc, &prc, fg_cr, 1.0f );
                xaml_gpu_push_text( ctx, sec, sfh, FW_NORMAL,
                                    DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                                    &src_rc, &prc, sub_cr, 1.0f );
            }
            else
            {
                SetRect( &trc, rrc.left + 36, rrc.top, rrc.right - 10, rrc.bottom );
                xaml_gpu_push_text( ctx, prim, fh, FW_NORMAL,
                                    DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                                    &trc, &prc, fg_cr, 1.0f );
            }
        }
    }

    for (i = 0; i < count; i++) IInspectable_Release( items[i] );
}

static void uwp_gpu_paint_open_popups( ID3D11DeviceContext *ctx, int width, int height )
{
    struct uwp_element *pops[16];
    int pcnt = uwp_get_open_popups( pops, ARRAY_SIZE(pops) ), pi;
    for (pi = 0; pi < pcnt; pi++)
    {
        struct uwp_element *pop = pops[pi];
        struct uwp_element *ch = uwp_elem_from_any( pop->content );
        struct uwp_vec_view *pkids = pop->children_coll
            ? CONTAINING_RECORD( pop->children_coll, struct uwp_vec_view, IInspectable_iface ) : NULL;
        struct uwp_element *theme_el = ch;
        RECT prc;
        BOOL light;
        UINT32 bg_argb, bd_argb;
        if (!pop->has_bounds || (!ch && (!pkids || pkids->count == 0))) continue;
        if (!theme_el && pkids && pkids->count > 0) theme_el = uwp_elem_from_any( pkids->items[0] );
        prc = pop->bounds;
        light = uwp_is_light_theme( theme_el ? theme_el : pop );
        bg_argb = light ? 0xfffcfcfcu : 0xff2b2b30u;
        bd_argb = light ? 0xffceced4u : 0xff52525au;
        xaml_gpu_push_rect( 0.0f, 0.0f, (float)width, (float)height, NULL, 0.0f, 0x66000000u, 0, 0.0f, 1.0f );
        xaml_gpu_push_rect( (float)(prc.left - 3), (float)(prc.top + 3), (float)(prc.right + 3), (float)(prc.bottom + 5),
                            NULL, 10.0f, 0x55000000u, 0, 0.0f, 1.0f );
        xaml_gpu_push_rect( (float)prc.left, (float)prc.top, (float)prc.right, (float)prc.bottom,
                            NULL, 8.0f, bg_argb, bd_argb, 1.0f, 1.0f );
        if (ch) uwp_gpu_paint_element( ctx, ch );
        if (pkids)
        {
            unsigned int k;
            for (k = 0; k < pkids->count; k++)
            {
                struct uwp_element *kc = uwp_elem_from_any( pkids->items[k] );
                if (kc && kc != ch) uwp_gpu_paint_element( ctx, kc );
            }
        }
    }
}

static void uwp_gpu_paint_flyout_popup( ID3D11DeviceContext *ctx, int width, int height )
{
    struct uwp_element *owner = g_popup_owner_el;
    struct uwp_element *anchor;
    struct uwp_element *flyout;
    struct uwp_vec_view *children;
    struct uwp_element *items[32];
    int item_cnt = 0, i, cur_y = 6, max_w = 180;
    RECT orc, prc;
    BOOL light;
    UINT32 bg_argb, bd_argb, hov_argb, sep_argb;
    COLORREF fg_cr, accent_cr;
    int fh;

    if (!owner) return;
    if (g_popup_hwnd && IsWindow( g_popup_hwnd )) return;
    anchor = owner->has_bounds ? owner : owner->parent;
    if (!anchor || !anchor->has_bounds || anchor->visibility != 0) return;
    flyout = owner->flyout ? uwp_elem_from_any( owner->flyout ) : owner;
    if (!flyout) return;
    if (!flyout->children_coll && flyout->content)
    {
        struct uwp_element *fc = uwp_elem_from_any( flyout->content );
        if (fc)
        {
            int pw = (int)(fc->width > 0.0 ? fc->width * g_layout_scale : uwp_measure_natural_width( fc, 0 ));
            int ph = (int)(fc->height > 0.0 ? fc->height * g_layout_scale : uwp_measure_natural_height( fc, max( 240, pw ), 0 ));
            RECT orc = anchor->bounds, prc, crc;
            BOOL light = uwp_is_light_theme( owner );
            UINT32 bg_argb = light ? 0xfffcfcfcu : 0xff2c2c30u;
            UINT32 bd_argb = light ? 0xffceced4u : 0xff52525au;
            if (pw < 200) pw = 240;
            if (pw > width - 16) pw = max( 160, width - 16 );
            if (ph < 120) ph = 200;
            if (ph > height - 16) ph = max( 120, height - 16 );
            pw += 16; ph += 16;
            prc.left = orc.left;
            if (prc.left + pw > width - 8) prc.left = max( 8, orc.right - pw );
            if (prc.left + pw > width - 8) prc.left = max( 8, width - pw - 8 );
            prc.right = prc.left + pw;
            prc.top = orc.bottom + 4;
            if (prc.top + ph > height - 8) prc.top = max( 8, orc.top - ph - 4 );
            if (prc.top + ph > height - 8) prc.top = max( 8, height - ph - 8 );
            prc.bottom = prc.top + ph;
            flyout->bounds = prc;
            flyout->has_bounds = TRUE;
            xaml_gpu_push_rect( (float)(prc.left + 2), (float)(prc.top + 3), (float)(prc.right + 4), (float)(prc.bottom + 5), NULL,
                                8.0f, 0x30000000u, 0, 0.0f, 1.0f );
            xaml_gpu_push_rect( (float)prc.left, (float)prc.top, (float)prc.right, (float)prc.bottom, NULL,
                                8.0f, bg_argb, bd_argb, 1.0f, 1.0f );
            SetRect( &crc, prc.left + 8, prc.top + 8, prc.right - 8, prc.bottom - 8 );
            uwp_arrange_element( fc, crc );
            uwp_gpu_paint_element( ctx, fc );
        }
        return;
    }
    if (!flyout->children_coll) return;
    children = CONTAINING_RECORD( flyout->children_coll, struct uwp_vec_view, IInspectable_iface );
    for (i = 0; children && i < (int)children->count && item_cnt < (int)ARRAY_SIZE(items); i++)
    {
        struct uwp_element *ch = uwp_elem_from_any( children->items[i] );
        if (!ch || ch->visibility != 0 || uwp_is_accelerator( ch )) continue;
        if (!wcscmp( ch->class_name, L"Windows.UI.Xaml.DeferredElement" )) continue;
        if (uwp_is_separator( ch ))
        {
            if (item_cnt == 0 || uwp_is_separator( items[item_cnt - 1] )) continue;
            items[item_cnt++] = ch;
        }
        else
        {
            items[item_cnt++] = ch;
        }
    }
    while (item_cnt > 0 && uwp_is_separator( items[item_cnt - 1] ))
        item_cnt--;
    for (i = 0; i < item_cnt; i++)
    {
        struct uwp_element *ch = items[i];
        if (uwp_is_separator( ch ))
            cur_y += 9;
        else
        {
            int tw = (int)(wcslen( uwp_elem_text( ch ) ) * 8 * g_layout_scale) + 56;
            if (tw > max_w) max_w = min( 340, tw );
            cur_y += 32;
        }
    }
    if (item_cnt == 0) return;
    {
        int grp_first_radio = -1;
        BOOL grp_has_checked = FALSE;
        for (i = 0; i <= item_cnt; i++)
        {
            if (i == item_cnt || uwp_is_separator( items[i] ))
            {
                if (grp_first_radio >= 0 && !grp_has_checked)
                    items[grp_first_radio]->is_checked = 1;
                grp_first_radio = -1;
                grp_has_checked = FALSE;
            }
            else if (items[i]->class_flags & UWP_CF_RADIO_MENU_ITEM)
            {
                if (grp_first_radio < 0) grp_first_radio = i;
                if (items[i]->is_checked != 0) grp_has_checked = TRUE;
            }
        }
    }

    orc = anchor->bounds;
    prc.left = orc.right - max_w;
    if (prc.left < 8) prc.left = orc.left;
    if (prc.left + max_w > width - 8) prc.left = max( 8, width - max_w - 8 );
    prc.right = prc.left + max_w;
    prc.top = orc.bottom + 4;
    if (prc.top + cur_y + 6 > height - 8) prc.top = max( 8, orc.top - (cur_y + 6) - 4 );
    prc.bottom = prc.top + cur_y + 6;
    flyout->bounds = prc;
    flyout->has_bounds = TRUE;

    light = uwp_is_light_theme( owner );
    bg_argb = light ? 0xfffcfcfcu : 0xff2c2c30u;
    bd_argb = light ? 0xffceced4u : 0xff52525au;
    hov_argb = light ? 0xffededf2u : 0xff3b3b42u;
    sep_argb = light ? 0xffdcdce2u : 0xff46464eu;
    fg_cr = light ? RGB( 24, 24, 28 ) : RGB( 245, 245, 248 );
    accent_cr = light ? RGB( 0, 103, 192 ) : RGB( 96, 205, 255 );
    fh = max( 12, (int)(13.0f * g_layout_scale + 0.5f) );

    xaml_gpu_push_rect( (float)(prc.left - 2), (float)(prc.top + 2), (float)(prc.right + 2), (float)(prc.bottom + 4),
                        NULL, 8.0f, 0x48000000u, 0, 0.0f, 1.0f );
    xaml_gpu_push_rect( (float)prc.left, (float)prc.top, (float)prc.right, (float)prc.bottom,
                        NULL, 6.0f, bg_argb, bd_argb, 1.0f, 1.0f );

    cur_y = prc.top + 6;
    for (i = 0; i < item_cnt; i++)
    {
        struct uwp_element *ch = items[i];
        if (uwp_is_separator( ch ))
        {
            int sy = cur_y + 4;
            xaml_gpu_push_rect( (float)(prc.left + 10), (float)sy, (float)(prc.right - 10), (float)(sy + 1),
                                &prc, 0.0f, sep_argb, 0, 0.0f, 1.0f );
            SetRect( &ch->bounds, prc.left, cur_y, prc.right, cur_y + 9 );
            ch->has_bounds = TRUE;
            cur_y += 9;
        }
        else
        {
            RECT rrc = { prc.left + 4, cur_y, prc.right - 4, cur_y + 32 };
            RECT trc = { prc.left + 34, cur_y, prc.right - 12, cur_y + 32 };
            ch->bounds = rrc;
            ch->has_bounds = TRUE;
            if (ch->is_hovered)
                xaml_gpu_push_rect( (float)rrc.left, (float)rrc.top, (float)rrc.right, (float)rrc.bottom,
                                    &prc, 4.0f, hov_argb, 0, 0.0f, 1.0f );
            if (ch->is_checked != 0)
            {
                if (ch->class_flags & UWP_CF_RADIO_MENU_ITEM)
                {
                    int cx = prc.left + 19, cy = cur_y + 16;
                    xaml_gpu_push_rect( (float)(cx - 3), (float)(cy - 3), (float)(cx + 3), (float)(cy + 3),
                                        &prc, 3.0f, cr_to_argb( accent_cr ), 0, 0.0f, 1.0f );
                }
                else
                {
                    RECT crc = { prc.left + 8, cur_y, prc.left + 30, cur_y + 32 };
                    WCHAR cff_buf[64];
                    uwp_resolve_font_family( L"Segoe MDL2 Assets", cff_buf, ARRAY_SIZE(cff_buf) );
                    xaml_gpu_push_text_font( ctx, L"\xE73E", cff_buf[0] ? cff_buf : L"Segoe MDL2 Assets",
                                             max( 11, (int)(12 * g_layout_scale + 0.5f) ), FW_NORMAL,
                                             DT_CENTER | DT_VCENTER | DT_SINGLELINE, &crc, &prc, fg_cr, 1.0f );
                }
            }
            if (uwp_has_text( ch ))
                xaml_gpu_push_text( ctx, uwp_elem_text( ch ), fh, ch->is_checked ? FW_SEMIBOLD : FW_NORMAL,
                                    DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
                                    &trc, &prc, fg_cr, 1.0f );
            cur_y += 32;
        }
    }
}

static BOOL xaml_layout_render_gpu_target( HWND hwnd, int width, int height, IInspectable *content,
                                           ID3D11Device *dev, ID3D11DeviceContext *ctx,
                                           IDXGISwapChain1 *swapchain, ID3D11RenderTargetView *rtv )
{
    RECT rc;
    struct uwp_element *root_el, *bg_scope;
    COLORREF page_bg;
    double eval_w, eval_h;
    UINT inst_cnt = 0, hits = 0, misses = 0;

    if (width <= 0 || height <= 0 || !dev || !ctx || (!swapchain && !rtv)) return FALSE;
    uwp_ensure_app_resources_loaded();
    xaml_get_layout_metrics( hwnd, NULL, &g_layout_scale );
    SetRect( &rc, 0, 0, width, height );
    uwp_paint_resolve_eval_size( hwnd, width, height, &eval_w, &eval_h );
    root_el = uwp_elem_from_any( content );
    page_bg = uwp_paint_resolve_page_bg( root_el, &bg_scope );
    g_paint_page_bg = page_bg;
    g_paint_win_w = width;
    g_paint_win_h = height;

    if (rtv ? !xaml_gpu_begin_frame_rtv( dev, ctx, rtv, (UINT)width, (UINT)height, page_bg )
            : !xaml_gpu_begin_frame( dev, ctx, swapchain, (UINT)width, (UINT)height, page_bg ))
        return FALSE;

    {
        static __thread struct uwp_element *s_last_layout_root = NULL;
        static __thread int s_last_layout_w = 0, s_last_layout_h = 0;
        static __thread double s_last_eval_w = 0.0, s_last_eval_h = 0.0;
        struct uwp_element *target_el = NULL;

        if (root_el && root_el->kind == UWP_KIND_FRAME && root_el->content &&
            !uwp_elem_from_any( root_el->content ) && g_navigated_page_el)
            target_el = g_navigated_page_el;
        else if (root_el && (root_el->content || root_el->children_coll || root_el->xbf_parsed))
            target_el = root_el;

        g_paint_dirty = FALSE;
        if (target_el)
        {
            BOOL need_layout = g_layout_dirty || !target_el->has_bounds ||
                               target_el != s_last_layout_root ||
                               width != s_last_layout_w || height != s_last_layout_h ||
                               (eval_w - s_last_eval_w > 0.5) || (s_last_eval_w - eval_w > 0.5) ||
                               (eval_h - s_last_eval_h > 0.5) || (s_last_eval_h - eval_h > 0.5);
            if (need_layout)
            {
                uwp_vsm_evaluate_tree( target_el, eval_w, eval_h );
                g_layout_dirty = FALSE;
                uwp_arrange_element( target_el, rc );
                s_last_layout_root = target_el;
                s_last_layout_w = width;
                s_last_layout_h = height;
                s_last_eval_w = eval_w;
                s_last_eval_h = eval_h;
            }
            uwp_gpu_paint_element( ctx, target_el );
        }
    }

    uwp_gpu_paint_open_popups( ctx, width, height );
    uwp_gpu_paint_combobox_popup( ctx, width, height );
    uwp_gpu_paint_cdp_popup( ctx, width, height );
    uwp_gpu_paint_asb_popup( ctx, width, height );
    uwp_gpu_paint_flyout_popup( ctx, width, height );

    if (rtv ? !xaml_gpu_end_frame_rtv( ctx, &inst_cnt, &hits, &misses )
            : !xaml_gpu_end_frame( ctx, swapchain, &inst_cnt, &hits, &misses ))
        return FALSE;

    TRACE( "xaml_layout_render_gpu: %ux%u instances=%u atlas_hits=%u atlas_misses=%u\n",
           width, height, inst_cnt, hits, misses );
    if (TRACE_ON(xaml))
    {
        HDC probe = GetDC( hwnd );
        if (probe)
        {
            TRACE( "renderpost px(0,0)=%06lx px(200,200)=%06lx px(50,500)=%06lx page_bg=%06lx\n",
                   GetPixel( probe, 0, 0 ), GetPixel( probe, 200, 200 ), GetPixel( probe, 50, 500 ),
                   page_bg );
            ReleaseDC( hwnd, probe );
        }
    }
    return TRUE;
}

BOOL xaml_layout_render_gpu( HWND hwnd, int width, int height, IInspectable *content,
                             ID3D11Device *dev, ID3D11DeviceContext *ctx, IDXGISwapChain1 *swapchain )
{
    return xaml_layout_render_gpu_target( hwnd, width, height, content, dev, ctx, swapchain, NULL );
}

BOOL xaml_layout_render_gpu_rtv( HWND hwnd, int width, int height, IInspectable *content,
                                 ID3D11Device *dev, ID3D11DeviceContext *ctx, ID3D11RenderTargetView *rtv )
{
    return xaml_layout_render_gpu_target( hwnd, width, height, content, dev, ctx, NULL, rtv );
}
