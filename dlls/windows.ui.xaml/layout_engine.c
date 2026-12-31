/* WinRT Windows.UI.Xaml Pure Measure & Arrange Layout Engine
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
#include <math.h>
#include <excpt.h>
#include "wine/exception.h"
#include "private.h"
#include "xbf_known_types.h"
#include "weakreference.h"
#include "uwp_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static void uwp_arrange_element_inner( struct uwp_element *el, RECT rc );

/* test hook: drive a root arrange pass on a wine-side element so size/loaded
 * event semantics can be asserted without a window (see tests/xaml.c) */
void uwp_test_arrange_root( void *raw, const RECT *rc )
{
    struct uwp_element *el = raw ? uwp_elem_from_any( raw ) : NULL;
    if (!el || !rc) return;
    uwp_arrange_element( el, *rc );
}

void uwp_arrange_element( struct uwp_element *el, RECT rc )
{
    static int depth = 0;
    if (!el || depth >= 48) return;
    if (depth == 0)
    {
        if (++g_layout_gen == 0) g_layout_gen = 1;
        TRACE( "arrange_root %s (%s) rect %ld,%ld-%ldx%ld gen %u\n",
               debugstr_w( el->class_name ), debugstr_w( el->name ),
               (long)rc.left, (long)rc.top, (long)(rc.right - rc.left), (long)(rc.bottom - rc.top),
               g_layout_gen );
    }
    depth++;
    uwp_arrange_element_inner( el, rc );
    depth--;
    if (depth == 0)
    {
        struct uwp_element *pops[16];
        int pcnt = uwp_get_open_popups( pops, ARRAY_SIZE(pops) ), pi;
        int root_w = rc.right - rc.left;
        int root_h = rc.bottom - rc.top;
        for (pi = 0; pi < pcnt && root_w > 64 && root_h > 64; pi++)
        {
            struct uwp_element *pop = pops[pi];
            struct uwp_element *ch = uwp_elem_from_any( pop->content );
            struct uwp_vec_view *pkids = pop->children_coll
                ? CONTAINING_RECORD( pop->children_coll, struct uwp_vec_view, IInspectable_iface ) : NULL;
            struct uwp_element *size_el = NULL;
            if (pkids && pkids->count > 0)
            {
                unsigned int k;
                for (k = 0; k < pkids->count; k++)
                {
                    struct uwp_element *kc = uwp_elem_from_any( pkids->items[k] );
                    if (kc && kc->kind != UWP_KIND_DEFERRED && kc->visibility == 0)
                    {
                        size_el = kc;
                        break;
                    }
                }
            }
            if (!size_el) size_el = ch;
            if (!size_el) continue;
            {
                double sc = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0;
                double cw = (size_el->width > 40.0) ? size_el->width * sc
                          : ((size_el->max_width > 40.0) ? min( (double)root_w - 64.0, size_el->max_width * sc )
                          : min( 760.0 * sc, (double)root_w - 96.0 ));
                double nat_h = uwp_measure_natural_height( size_el, (int)cw, 0 );
                double ch_h = (size_el->height > 40.0) ? size_el->height * sc
                            : ((nat_h > 40.0) ? min( (double)root_h - 80.0, nat_h + 32.0 * sc )
                            : min( 540.0 * sc, (double)root_h - 96.0 ));
                int pw, ph, px, py;
                RECT prc;
                if (size_el->max_height > 40.0 && ch_h > size_el->max_height * sc)
                    ch_h = size_el->max_height * sc;
                pw = max( 160, min( root_w - 32, (int)(cw + 0.5) ) );
                ph = max( 100, min( root_h - 32, (int)(ch_h + 0.5) ) );
                if (pop->popup_h_offset > 0.0 || pop->popup_v_offset > 0.0)
                {
                    px = (int)(pop->popup_h_offset * sc + 0.5);
                    py = (int)(pop->popup_v_offset * sc + 0.5);
                    if (px + pw > rc.right - 16) px = max( (int)rc.left + 16, (int)rc.right - pw - 16 );
                    if (py + ph > rc.bottom - 16) py = max( (int)rc.top + 40, (int)rc.bottom - ph - 16 );
                    if (px < rc.left + 16) px = rc.left + 16;
                    if (py < rc.top + 40) py = rc.top + 40;
                }
                else
                {
                    px = rc.left + (root_w - pw) / 2;
                    py = rc.top + (root_h - ph) / 2;
                }
                SetRect( &prc, px, py, px + pw, py + ph );
                pop->bounds = prc;
                pop->has_bounds = TRUE;
                depth++;
                if (ch) uwp_arrange_element_inner( ch, prc );
                if (pkids)
                {
                    unsigned int k;
                    for (k = 0; k < pkids->count; k++)
                    {
                        struct uwp_element *kc = uwp_elem_from_any( pkids->items[k] );
                        if (kc && kc != ch) uwp_arrange_element_inner( kc, prc );
                    }
                }
                depth--;
            }
        }
    }
}

static int uwp_align_axis( LONG *start, LONG *end, double explicit_size, int align )
{
    int span = *end - *start;
    if (explicit_size > 0.0 && !isnan( explicit_size ))
    {
        int es = (int)(explicit_size + 0.5);
        if (es < span)
        {
            if (align == 1 || align == 3) *start += (span - es) / 2;
            else if (align == 2) *start = *end - es;
            *end = *start + es;
            return es;
        }
    }
    return span;
}

static void arrange_grid_compute_tracks( struct uwp_element *el, struct uwp_vec_view *children,
                                         RECT rc, int w, int h,
                                         int *out_nrows, int *out_ncols,
                                         int row_start[32], int row_end[32],
                                         int col_start[32], int col_end[32] )
{
    struct uwp_vec_view *rows = el->row_defs_coll ? CONTAINING_RECORD( el->row_defs_coll, struct uwp_vec_view, IInspectable_iface ) : NULL;
    struct uwp_vec_view *cols = el->col_defs_coll ? CONTAINING_RECORD( el->col_defs_coll, struct uwp_vec_view, IInspectable_iface ) : NULL;
    int nrows = (rows && rows->count > 0) ? (int)rows->count : 1;
    int ncols = (cols && cols->count > 0) ? (int)cols->count : 1;
    double r_type[32], r_val[32], c_type[32], c_val[32];
    double r_fixed = 0, r_stars = 0, c_fixed = 0, c_stars = 0;
    double col_sp = (el->style_anim && el->style_anim->grid_col_spacing > 0.0)
        ? el->style_anim->grid_col_spacing * g_layout_scale : 0.0;
    double row_sp = (el->style_anim && el->style_anim->grid_row_spacing > 0.0)
        ? el->style_anim->grid_row_spacing * g_layout_scale : 0.0;
    int active_cols = 0, active_rows = 0;
    double col_gaps = 0.0, row_gaps = 0.0;
    BOOL has_star_row = FALSE;
    unsigned int k;
    int i;

    if (nrows > 30) nrows = 30;
    if (ncols > 30) ncols = 30;

    for (i = 0; i < ncols; i++)
    {
        struct uwp_element *cd = (cols && (unsigned)i < cols->count) ? uwp_elem_from_any( cols->items[i] ) : NULL;
        c_type[i] = cd ? cd->grid_len_type : 2;
        c_val[i]  = cd ? cd->grid_len_val  : 1.0;
        if (c_type[i] == 2 && c_val[i] <= 0.001) { c_type[i] = 1; c_val[i] = 0; }
        if (c_type[i] == 0)
        {
            double auto_w = 0.0;
            for (k = 0; k < children->count; k++)
            {
                struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
                if (ch && ch->visibility == 0 && ch->kind != UWP_KIND_DEFERRED &&
                    ch->kind != UWP_KIND_STYLE && ch->kind != UWP_KIND_BRUSH &&
                    ch->kind != UWP_KIND_FLYOUT && ch->kind != UWP_KIND_POPUP &&
                    ch->grid_col == i && ch->grid_col_span == 1)
                {
                    double cw = uwp_measure_natural_width( ch, 0 );
                    if (cw > 0.0) cw += max( 0.0, ch->margin_l ) + max( 0.0, ch->margin_r );
                    else cw = (ch->min_width > 0.0 ? ch->min_width : 0.0);
                    if (cw > auto_w) auto_w = cw;
                }
            }
            c_type[i] = 1;
            c_val[i] = min( auto_w, (double)w );
        }
        if (c_type[i] == 1)
        {
            if (cd && cd->max_width > 0.0 && c_val[i] > cd->max_width) c_val[i] = cd->max_width;
            if (cd && cd->min_width > 0.0 && c_val[i] < cd->min_width) c_val[i] = cd->min_width;
            c_fixed += c_val[i];
        }
        else c_stars += (c_val[i] > 0 ? c_val[i] : 1.0);
        if (c_type[i] != 1 || c_val[i] > 0.0) active_cols++;
    }
    if (active_cols > 1 && col_sp > 0.0)
        col_gaps = (double)(active_cols - 1) * col_sp;

    if (c_stars > 0)
    {
        double rem_w = max( 0.0, (double)w - c_fixed - col_gaps );
        for (i = 0; i < ncols; i++)
        {
            struct uwp_element *cd = (cols && (unsigned)i < cols->count) ? uwp_elem_from_any( cols->items[i] ) : NULL;
            if (c_type[i] != 1 && cd && cd->max_width > 0.0 && c_stars > 0)
            {
                double st = (c_val[i] > 0 ? c_val[i] : 1.0);
                if (rem_w * (st / c_stars) > cd->max_width)
                {
                    c_type[i] = 1; c_val[i] = cd->max_width;
                    c_fixed += cd->max_width; c_stars -= st;
                    rem_w = max( 0.0, (double)w - c_fixed - col_gaps );
                }
            }
        }
    }

    {
        double rem_w = max( 0.0, (double)w - c_fixed - col_gaps ), cur_x = (double)rc.left;
        BOOL prev_active = FALSE;
        for (i = 0; i < ncols; i++)
        {
            BOOL act = (c_type[i] != 1 || c_val[i] > 0.0);
            double cw = (c_type[i] == 1) ? c_val[i] : (c_stars > 0 ? rem_w * (c_val[i] / c_stars) : 0.0);
            if (act && prev_active && col_sp > 0.0) cur_x += col_sp;
            col_start[i] = (int)(cur_x + 0.5);
            cur_x += cw;
            col_end[i] = (int)(cur_x + 0.5);
            if (act) prev_active = TRUE;
        }
        if (c_stars > 0 && ncols > 0 && (c_type[ncols - 1] != 1 || c_val[ncols - 1] > 0.0))
            col_end[ncols - 1] = rc.right;
    }

    for (i = 0; i < nrows; i++)
    {
        struct uwp_element *rd = (rows && (unsigned)i < rows->count) ? uwp_elem_from_any( rows->items[i] ) : NULL;
        int rt = rd ? rd->grid_len_type : 2;
        double rv = rd ? rd->grid_len_val : 1.0;
        if (rt == 2 && rv > 0.001) { has_star_row = TRUE; break; }
    }
    for (i = 0; i < nrows; i++)
    {
        struct uwp_element *rd = (rows && (unsigned)i < rows->count) ? uwp_elem_from_any( rows->items[i] ) : NULL;
        BOOL has_vis = FALSE;
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            if (ch && ch->visibility == 0 && ch->kind != UWP_KIND_DEFERRED &&
                ch->kind != UWP_KIND_STYLE && ch->kind != UWP_KIND_BRUSH &&
                ch->kind != UWP_KIND_FLYOUT && ch->kind != UWP_KIND_POPUP &&
                ch->grid_row <= i && i < ch->grid_row + ch->grid_row_span)
            {
                int c0 = max( 0, min( ncols - 1, ch->grid_col ) );
                int c1 = max( c0 + 1, min( ncols, c0 + ch->grid_col_span ) );
                if (col_end[c1 - 1] > col_start[c0]) { has_vis = TRUE; break; }
            }
        }
        r_type[i] = rd ? rd->grid_len_type : 2;
        r_val[i]  = rd ? rd->grid_len_val  : 1.0;
        if (r_type[i] == 2 && (r_val[i] <= 0.001 || (i > 0 && !has_vis && !(rd && rd->min_height > 0.0))))
        { r_type[i] = 1; r_val[i] = 0; }
        if (r_type[i] == 0)
        {
            double auto_h = 0.0;
            if (has_vis)
            {
                for (k = 0; k < children->count; k++)
                {
                    struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
                    if (ch && ch->visibility == 0 && ch->kind != UWP_KIND_DEFERRED &&
                        ch->kind != UWP_KIND_STYLE && ch->kind != UWP_KIND_BRUSH &&
                        ch->kind != UWP_KIND_FLYOUT && ch->kind != UWP_KIND_POPUP &&
                        ch->grid_row == i && ch->grid_row_span == 1)
                    {
                        double ch_h = uwp_estimate_auto_height( ch, 0 );
                        double nat_ch_h = uwp_measure_natural_height( ch, w, 0 );
                        if (nat_ch_h > 0.0)
                            nat_ch_h += uwp_clamp_top_margin( ch->margin_t ) + max( 0.0, ch->margin_b );
                        if (nat_ch_h > ch_h) ch_h = nat_ch_h;
                        if (ch_h > auto_h) auto_h = ch_h;
                    }
                }
                if (auto_h > 0.0 && auto_h < 24.0 * g_layout_scale) auto_h = 24.0 * g_layout_scale;
                if (rd && rd->max_height > 0.0 && auto_h > rd->max_height) auto_h = rd->max_height;
                if (rd && rd->min_height > 0.0 && auto_h < rd->min_height) auto_h = rd->min_height;
                if (has_star_row && h >= 400 && auto_h > min( (double)h * 0.35, 320.0 ))
                    auto_h = min( (double)h * 0.35, 320.0 );
            }
            r_type[i] = 1; r_val[i] = auto_h;
        }
        if (r_type[i] == 1)
        {
            if (rd && rd->max_height > 0.0 && r_val[i] > rd->max_height) r_val[i] = rd->max_height;
            if (rd && rd->min_height > 0.0 && r_val[i] < rd->min_height) r_val[i] = rd->min_height;
            r_fixed += r_val[i];
        }
        else r_stars += (r_val[i] > 0 ? r_val[i] : 1.0);
        if (r_type[i] != 1 || r_val[i] > 0.0) active_rows++;
    }
    if (active_rows > 1 && row_sp > 0.0)
        row_gaps = (double)(active_rows - 1) * row_sp;

    if (r_stars > 0)
    {
        double rem_h = max( 0.0, (double)h - r_fixed - row_gaps );
        for (i = 0; i < nrows; i++)
        {
            struct uwp_element *rd = (rows && (unsigned)i < rows->count) ? uwp_elem_from_any( rows->items[i] ) : NULL;
            if (r_type[i] != 1 && rd && r_stars > 0)
            {
                double st = (r_val[i] > 0 ? r_val[i] : 1.0);
                double alloc_h = rem_h * (st / r_stars);
                if (rd->min_height > 0.0 && alloc_h < rd->min_height)
                {
                    r_type[i] = 1; r_val[i] = rd->min_height;
                    r_fixed += rd->min_height; r_stars -= st;
                    rem_h = max( 0.0, (double)h - r_fixed - row_gaps );
                }
                else if (rd->max_height > 0.0 && alloc_h > rd->max_height)
                {
                    r_type[i] = 1; r_val[i] = rd->max_height;
                    r_fixed += rd->max_height; r_stars -= st;
                    rem_h = max( 0.0, (double)h - r_fixed - row_gaps );
                }
            }
        }
    }

    {
        double rem_h = max( 0.0, (double)h - r_fixed - row_gaps ), cur_y = (double)rc.top;
        BOOL prev_active = FALSE;
        for (i = 0; i < nrows; i++)
        {
            BOOL act = (r_type[i] != 1 || r_val[i] > 0.0);
            double rh = (r_type[i] == 1) ? r_val[i] : (r_stars > 0 ? rem_h * (r_val[i] / r_stars) : 0.0);
            if (act && prev_active && row_sp > 0.0) cur_y += row_sp;
            row_start[i] = (int)(cur_y + 0.5);
            cur_y += rh;
            row_end[i] = (int)(cur_y + 0.5);
            if (act) prev_active = TRUE;
        }
        if (r_stars > 0 && nrows > 0 && (r_type[nrows - 1] != 1 || r_val[nrows - 1] > 0.0))
            row_end[nrows - 1] = rc.bottom;
    }
    *out_nrows = nrows;
    *out_ncols = ncols;
}

static void arrange_grid( struct uwp_element *el, RECT rc, int w, int h )
{
    struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    int nrows = 1, ncols = 1;
    int row_start[32], row_end[32], col_start[32], col_end[32];
    struct uwp_element *sv_child = NULL;
    BOOL has_hydrated_child = FALSE;
    unsigned int k;

    if (el->padding_l > 0.0 || el->padding_t > 0.0 || el->padding_r > 0.0 || el->padding_b > 0.0)
    {
        rc.left += (int)(max( 0.0, el->padding_l ) * g_layout_scale + 0.5);
        rc.top += (int)(max( 0.0, el->padding_t ) * g_layout_scale + 0.5);
        rc.right = max( rc.left, rc.right - (int)(max( 0.0, el->padding_r ) * g_layout_scale + 0.5) );
        rc.bottom = max( rc.top, rc.bottom - (int)(max( 0.0, el->padding_b ) * g_layout_scale + 0.5) );
        w = rc.right - rc.left;
        h = rc.bottom - rc.top;
    }

    arrange_grid_compute_tracks( el, children, rc, w, h, &nrows, &ncols, row_start, row_end, col_start, col_end );

    for (k = 0; k < children->count; k++)
    {
        struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
        if (!ch || ch->visibility != 0) continue;
        if (!sv_child && uwp_is_scroll_viewer( ch )) sv_child = ch;
        if (!uwp_is_skeleton_subtree( ch, 0 ) && uwp_scroll_child_has_content( ch, 0 ))
            has_hydrated_child = TRUE;
    }
    for (k = 0; k < children->count; k++)
    {
        struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
        int r0, r1, c0, c1;
        RECT crc;
        if (!ch) continue;
        if (sv_child && uwp_is_scroll_overlay_header( ch, sv_child ))
        {
            uwp_clear_bounds_tree( ch );
            continue;
        }
        if (has_hydrated_child && uwp_is_skeleton_subtree( ch, 0 ))
        {
            uwp_clear_bounds_tree( ch );
            continue;
        }
        r0 = max( 0, min( nrows - 1, ch->grid_row ) );
        r1 = max( r0 + 1, min( nrows, r0 + ch->grid_row_span ) );
        c0 = max( 0, min( ncols - 1, ch->grid_col ) );
        c1 = max( c0 + 1, min( ncols, c0 + ch->grid_col_span ) );
        SetRect( &crc, col_start[c0], row_start[r0], col_end[c1 - 1], row_end[r1 - 1] );
        uwp_arrange_element( ch, crc );
    }
}

static BOOL stack_child_is_layout_active( const struct uwp_element *ch )
{
    return ch && ch->visibility == 0 && ch->kind != UWP_KIND_DEFERRED &&
           ch->kind != UWP_KIND_ACCELERATOR && ch->kind != UWP_KIND_XAML_COMMAND &&
           !uwp_is_teaching_tip( ch ) && !uwp_is_zero_layout_anchor( ch );
}

static BOOL stack_child_active_in_strip( const struct uwp_element *ch, BOOL strip_band )
{
    if (ch && ch->kind == UWP_KIND_DEFERRED)
        return strip_band && ch->visibility == 0 && !uwp_is_zero_layout_anchor( ch );
    return stack_child_is_layout_active( ch );
}

static void arrange_stack_panel( struct uwp_element *el, RECT rc, int w, int h )
{
    struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    unsigned int k, vis_cnt = 0;
    int fixed_h = 0, auto_cnt = 0;
    int spacing_px = (el->spacing > 0.0 && !isnan( el->spacing )) ? (int)(el->spacing + 0.5) : 0;
    BOOL use_horiz_flow = FALSE;
    BOOL strip_band = FALSE;
    double horiz_total_nw = 0.0;
    int horiz_unmeasured_cnt = 0;


    /* Tab strip panel hosted by a WinUI TabViewListView: the native host hands
     * it a zero-height rect and leaves Orientation at the default.  Give it
     * the 40px strip band and lay containers side-by-side. */
    strip_band = !el->orientation && rc.bottom - rc.top <= 1 && rc.top >= 36 && rc.top <= 48 &&
                 (el->class_flags2 & UWP_CF2_PANEL_SUB);
    if (strip_band)
    {
        float sc = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0f;
        el->orientation = 1;
        el->height = 40.0 * sc;
        rc.bottom = rc.top + (int)(40 * sc);
        h = rc.bottom - rc.top;
    }

    for (k = 0; k < children->count; k++)
    {
        struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
        if (!stack_child_active_in_strip( ch, strip_band )) continue;
        vis_cnt++;
        if (el->orientation == 1)
        {
            double nw = uwp_measure_natural_width( ch, 0 );
            if (nw > 0.0 || (ch->width > 0.0 && !isnan( ch->width )) ||
                ch->kind == UWP_KIND_IMAGE || ch->kind == UWP_KIND_TEXT_BLOCK ||
                ch->kind == UWP_KIND_BUTTON || ch->kind == UWP_KIND_TOGGLE_BUTTON ||
                ch->kind == UWP_KIND_CONTENT_CONTROL || ch->kind == UWP_KIND_BORDER ||
                ch->kind == UWP_KIND_USER_CONTROL || uwp_is_combobox( ch ))
                use_horiz_flow = TRUE;
            if (nw > 0.0) horiz_total_nw += nw + max( 0.0, ch->margin_l ) + max( 0.0, ch->margin_r );
            else horiz_unmeasured_cnt++;
        }
        else
        {
            double nh = uwp_measure_natural_height( ch, w, 0 );
            if (nh > 0.0) fixed_h += (int)(nh + uwp_clamp_top_margin( ch->margin_t ) + max( 0.0, ch->margin_b ) + 0.5);
            else auto_cnt++;
        }
    }
    if (vis_cnt > 1 && el->orientation == 0) fixed_h += (int)(vis_cnt - 1) * spacing_px;
    if (vis_cnt > 0 && el->orientation == 1)
    {
        struct uwp_element *ch0 = (children->count > 0) ? uwp_elem_from_any( children->items[0] ) : NULL;
        unsigned int gaps = (vis_cnt > 1) ? (vis_cnt - 1) : 0;
        if (ch0 && ch0 != el && ch0->visibility != 0) gaps++;
        horiz_total_nw += (double)gaps * spacing_px;
    }

    if (vis_cnt > 0)
    {
        int idx = 0, auto_idx = 0, cur_y = rc.top, cur_x = rc.left;
        int auto_total_h = max( 0, h - fixed_h );
        double horiz_scale = (el->orientation == 1 && horiz_unmeasured_cnt == 0 && horiz_total_nw > (double)w && w > 0)
            ? ((double)w / horiz_total_nw) : 1.0;
        BOOL in_scroll = FALSE, is_top_scroll_panel = TRUE;
        struct uwp_element *sv = NULL;

        if (el->orientation == 1 && use_horiz_flow && spacing_px > 0 && children->count > 1)
        {
            struct uwp_element *ch0 = uwp_elem_from_any( children->items[0] );
            if (ch0 && ch0 != el && ch0->visibility != 0)
                cur_x += (int)(spacing_px * horiz_scale + 0.5);
        }
        if (el->orientation == 0)
        {
            struct uwp_element *p;
            int hop;
            for (p = el->parent, hop = 0; p && hop < 5; p = p->parent, hop++)
            {
                if (p->kind == UWP_KIND_STACK_PANEL && p->orientation == 0) is_top_scroll_panel = FALSE;
                if (uwp_is_scroll_viewer( p )) { sv = p; in_scroll = TRUE; break; }
            }
        }
        if (in_scroll && sv && is_top_scroll_panel)
        {
            sv->scroll_extent_h = 0;
            cur_y = rc.top - sv->scroll_y;
        }
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            RECT crc = rc;
            if (!stack_child_active_in_strip( ch, strip_band )) continue;
            if (el->orientation == 1)
            {
                if (use_horiz_flow)
                {
                    double nw = uwp_measure_natural_width( ch, 0 );
                    int slot_w = (nw > 0.0)
                        ? max( 16, (int)((nw + max( 0.0, ch->margin_l ) + max( 0.0, ch->margin_r )) * horiz_scale + 0.5) )
                        : max( 32, (rc.right - cur_x) / max( 1, (int)vis_cnt - idx ) );
                    crc.left = cur_x;
                    crc.right = min( (int)rc.right, cur_x + slot_w );
                    cur_x = crc.right + (int)(spacing_px * horiz_scale + 0.5);
                }
                else
                {
                    crc.left  = rc.left + (w * idx) / (int)vis_cnt;
                    crc.right = rc.left + (w * (idx + 1)) / (int)vis_cnt;
                }
            }
            else if (in_scroll)
            {
                if (ch->height > 0.0 && !isnan( ch->height ) && !uwp_has_horiz_listview_child( ch, 0 ))
                {
                    int slot_h = (int)(ch->height + uwp_clamp_top_margin( ch->margin_t ) + max( 0.0, ch->margin_b ) + 0.5);
                    crc.top = cur_y; crc.bottom = cur_y + slot_h;
                    cur_y = crc.bottom + spacing_px;
                }
                else
                {
                    double mh = uwp_measure_natural_height( ch, w, 0 );
                    int nat_h;
                    if (mh > 0.0)
                        nat_h = max( 24, (int)(mh + uwp_clamp_top_margin( ch->margin_t ) + max( 0.0, ch->margin_b ) + 0.5) );
                    else nat_h = uwp_scroll_child_has_content( ch, 0 ) ? 168 : 4;
                    crc.top = cur_y; crc.bottom = cur_y + nat_h;
                    cur_y = crc.bottom + (nat_h > 24 ? 8 : 0);
                    auto_idx++;
                }
            }
            else
            {
                double nh = uwp_measure_natural_height( ch, w, 0 );
                if (nh > 0.0)
                {
                    int slot_h = (int)(nh + uwp_clamp_top_margin( ch->margin_t ) + max( 0.0, ch->margin_b ) + 0.5);
                    crc.top = cur_y; crc.bottom = min( (int)rc.bottom, cur_y + slot_h );
                    cur_y = crc.bottom + spacing_px;
                }
                else
                {
                    int slice = (auto_cnt > 0)
                        ? ((auto_total_h * (auto_idx + 1)) / auto_cnt - (auto_total_h * auto_idx) / auto_cnt) : 0;
                    crc.top = cur_y; crc.bottom = min( (int)rc.bottom, cur_y + slice );
                    cur_y = crc.bottom + spacing_px;
                    auto_idx++;
                }
            }
            idx++;
            uwp_arrange_element( ch, crc );
        }
        if (in_scroll && sv)
        {
            int virt_ext = (cur_y + sv->scroll_y) - sv->bounds.top;
            int vp_h = max( 1, (int)(sv->bounds.bottom - sv->bounds.top) );
            if (virt_ext > sv->scroll_extent_h) sv->scroll_extent_h = virt_ext;
            if (is_top_scroll_panel && sv->scroll_y > max( 0, sv->scroll_extent_h - vp_h ))
                sv->scroll_y = max( 0, sv->scroll_extent_h - vp_h );
        }
    }
    if (h >= 60)
    {
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            if (ch && ch->visibility == 0 && uwp_is_teaching_tip( ch ) && ch->is_open)
                uwp_arrange_element( ch, rc );
        }
    }
}

static void arrange_menu_bar( struct uwp_element *el, RECT rc )
{
    if (el->outer && (!el->children_coll ||
        CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface )->count == 0))
    {
        void *mb = NULL;
        if (SUCCEEDED(IInspectable_QueryInterface( el->outer, &IID_IMenuBar_WinUI, &mb )) && mb)
        {
            const struct abi_menu_bar *amb = (const struct abi_menu_bar *)mb;
            void *vec = NULL;
            if (amb->lpVtbl->get_Items && SUCCEEDED(amb->lpVtbl->get_Items( mb, &vec )) && vec)
            {
                const struct abi_winrt_vector *avec = (const struct abi_winrt_vector *)vec;
                UINT32 cnt = 0, k;
                if (avec->lpVtbl->get_Size && SUCCEEDED(avec->lpVtbl->get_Size( vec, &cnt )) && cnt > 0)
                {
                    if (!el->children_coll) uwp_vec_create( el, &el->children_coll );
                    for (k = 0; k < cnt; k++)
                    {
                        void *item = NULL;
                        if (avec->lpVtbl->GetAt && SUCCEEDED(avec->lpVtbl->GetAt( vec, k, &item )) && item)
                        {
                            if (el->children_coll) uwp_vec_Append( el->children_coll, item );
                            IUnknown_Release( (IUnknown *)item );
                        }
                    }
                }
                IUnknown_Release( (IUnknown *)vec );
            }
            IUnknown_Release( (IUnknown *)mb );
        }
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k, idx = 0;
        int item_w = (int)(56 * g_layout_scale);
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            RECT crc;
            if (!ch || ch->visibility != 0 || uwp_is_accelerator( ch )) continue;
            ch->parent = el;
            if (!uwp_is_menubar_item( ch ))
            {
                lstrcpynW( ch->class_name, L"Microsoft.UI.Xaml.Controls.MenuBarItem", ARRAY_SIZE(ch->class_name) );
                uwp_elem_sync_class_flags( ch );
            }
            SetRect( &crc, rc.left + 8 + (int)idx * item_w, rc.top,
                     min( (int)rc.right, (int)rc.left + 8 + (int)(idx + 1) * item_w ), rc.bottom );
            ch->bounds = crc;
            ch->has_bounds = (crc.right > crc.left && crc.bottom > crc.top);
            ch->actual_w = (double)(crc.right - crc.left);
            ch->actual_h = (double)(crc.bottom - crc.top);
            if (ch->kind == UWP_KIND_GENERIC && uwp_has_text( ch )) ch->kind = UWP_KIND_TEXT_BLOCK;
            idx++;
        }
    }
}

static void arrange_pivot( struct uwp_element *el, RECT rc, int h )
{
    struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    unsigned int k;
    int tab_w = (int)(84 * g_layout_scale);
    int tab_h = min( h, (int)(36 * g_layout_scale) );
    RECT body_rc;
    SetRect( &body_rc, rc.left, min( (int)rc.bottom, (int)rc.top + 8 + tab_h + 4 ), rc.right, rc.bottom );
    for (k = 0; k < children->count; k++)
    {
        struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
        struct uwp_element *body;
        RECT crc;
        if (!ch || ch->visibility != 0) continue;
        ch->margin_t = 0;
        SetRect( &crc, rc.left + 16 + (int)k * tab_w, rc.top + 8,
                 min( (int)rc.right, (int)rc.left + 16 + (int)(k + 1) * tab_w ), rc.top + 8 + tab_h );
        ch->bounds = crc;
        ch->has_bounds = (crc.right > crc.left && crc.bottom > crc.top);
        ch->actual_w = (double)(crc.right - crc.left);
        ch->actual_h = (double)(crc.bottom - crc.top);
        body = ch->content ? uwp_elem_from_any( ch->content ) : NULL;
        if (body && body != ch)
        {
            if (uwp_paint_pivot_item_is_selected( ch ) && body_rc.bottom > body_rc.top && body_rc.right > body_rc.left)
                uwp_arrange_element( body, body_rc );
            else
                uwp_clear_bounds_tree( body );
        }
    }
}

static void arrange_nav_view( struct uwp_element *el, RECT rc )
{
    struct uwp_nav_ext *ne = uwp_elem_ensure_nav( el );
    float sc = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0f;
    int avail_w = rc.right - rc.left;
    int eff_mode = uwp_nav_effective_display_mode( el, avail_w );
    double compact_len = ne ? ne->nav_compact_pane_length : 68.0;
    double open_len = ne ? ne->nav_open_pane_length : 280.0;
    BOOL is_pane_open = ne ? ne->nav_is_pane_open : FALSE;
    BOOL is_settings_vis = ne ? ne->nav_is_settings_visible : TRUE;
    BOOL is_toggle_vis = ne ? ne->nav_is_pane_toggle_visible : TRUE;
    int closed_rail_w = (eff_mode == 1) ? (int)(max( 48.0, compact_len ) * sc + 0.5) : 0;
    int open_pane_w = (int)(max( 48.0, min( 340.0, open_len > 0.0 ? open_len : 280.0 ) ) * sc + 0.5);
    BOOL pane_visible = is_pane_open || (eff_mode != 0);
    int pane_w = min( avail_w, is_pane_open ? open_pane_w : closed_rail_w );
    int content_left = rc.left + ((eff_mode == 2 && is_pane_open) ? open_pane_w : closed_rail_w);
    BOOL show_toggle = is_toggle_vis && (eff_mode != 2);

    if (ne)
    {
        if (pane_visible && pane_w > 0)
            SetRect( &ne->nav_pane_bounds, rc.left, rc.top, min( (int)rc.right, (int)rc.left + pane_w ), rc.bottom );
        else
            SetRectEmpty( &ne->nav_pane_bounds );
    }

    if (el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        int menu_top = rc.top + (show_toggle ? (int)(48 * sc + 0.5f) : (int)(12 * sc + 0.5f));
        int footer_vis_cnt = 0, footer_h = 0, footer_top;
        BOOL has_footer_host = FALSE, wide_pane = (pane_w >= (int)(130 * sc));

        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            if (ch && (ch->name_flags & UWP_NF_FOOTER_MENU_ITEMS_HOST))
            {
                has_footer_host = TRUE;
                if (ch->children_coll)
                {
                    struct uwp_vec_view *fv = CONTAINING_RECORD( ch->children_coll, struct uwp_vec_view, IInspectable_iface );
                    unsigned int fk;
                    for (fk = 0; fk < fv->count; fk++)
                    {
                        struct uwp_element *fch = uwp_elem_from_any( fv->items[fk] );
                        if (!fch) continue;
                        if (uwp_is_nav_settings_item( fch ))
                        {
                            if (is_settings_vis && wide_pane) footer_vis_cnt++;
                        }
                        else if (!wide_pane && (uwp_is_nav_header( fch ) || uwp_is_nav_separator( fch )))
                            continue;
                        else if (fch->visibility == 0)
                            footer_vis_cnt++;
                    }
                }
            }
        }
        if (footer_vis_cnt > 0)
            footer_h = wide_pane
                ? min( (int)(160 * sc), footer_vis_cnt * (int)(40 * sc) + (int)(12 * sc) )
                : min( (int)(180 * sc), footer_vis_cnt * (int)(58 * sc) + (int)(26 * sc) );
        else if (has_footer_host && pane_visible && pane_w > 0)
            footer_h = wide_pane ? (is_settings_vis ? (int)(46 * sc) : (int)(40 * sc)) : (int)(124 * sc);
        footer_top = max( menu_top + (int)(60 * sc), (int)rc.bottom - footer_h - 4 );

        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            RECT crc;
            if (!ch) continue;
            if (ch->name_flags & UWP_NF_TOGGLE_PANE_BTN)
            {
                if (!show_toggle || ch->visibility != 0) { uwp_clear_bounds_tree( ch ); continue; }
                SetRect( &crc, rc.left + (int)(6 * sc + 0.5f), rc.top + (int)(6 * sc + 0.5f),
                         rc.left + (int)(44 * sc + 0.5f), rc.top + (int)(42 * sc + 0.5f) );
                ch->bounds = crc;
                ch->has_bounds = (crc.right > crc.left && crc.bottom > crc.top);
                ch->actual_w = (double)(crc.right - crc.left);
                ch->actual_h = (double)(crc.bottom - crc.top);
                continue;
            }
            if (ch->name_flags & UWP_NF_MENU_ITEMS_HOST)
            {
                if (!pane_visible || pane_w <= 0 || ch->visibility != 0)
                {
                    unsigned int mcnt = ch->children_coll
                        ? CONTAINING_RECORD( ch->children_coll, struct uwp_vec_view, IInspectable_iface )->count : 0;
                    if (ch->visibility == 0 && mcnt == 0 && UWP_EV_CNT( ch, evc_reg ) > 0)
                    {
                        /* Pre-realize NavigationView ItemsRepeater while closed so first open does not auto-close. */
                        RECT vrc;
                        SetRect( &vrc, rc.left, menu_top, rc.left + max( 240, open_pane_w ), footer_top );
                        ch->bounds = vrc;
                        ch->actual_w = (double)(vrc.right - vrc.left);
                        ch->actual_h = (double)(vrc.bottom - vrc.top);
                        uwp_fire_evc_if_needed( ch );
                        uwp_invoke_winui_measure_arrange( ch, vrc.right - vrc.left, vrc.bottom - vrc.top );
                    }
                    uwp_clear_bounds_tree( ch );
                    continue;
                }
                SetRect( &crc, rc.left, menu_top, min( (int)rc.right, (int)rc.left + pane_w ), footer_top );
                uwp_arrange_element( ch, crc );
                continue;
            }
            if (ch->name_flags & UWP_NF_FOOTER_MENU_ITEMS_HOST)
            {
                if (!pane_visible || pane_w <= 0 || footer_h <= 0 || ch->visibility != 0)
                {
                    unsigned int fcnt = ch->children_coll
                        ? CONTAINING_RECORD( ch->children_coll, struct uwp_vec_view, IInspectable_iface )->count : 0;
                    if (ch->visibility == 0 && fcnt == 0 && UWP_EV_CNT( ch, evc_reg ) > 0)
                    {
                        RECT vrc;
                        SetRect( &vrc, rc.left, footer_top, rc.left + max( 240, open_pane_w ), rc.bottom - 4 );
                        ch->bounds = vrc;
                        ch->actual_w = (double)(vrc.right - vrc.left);
                        ch->actual_h = (double)(vrc.bottom - vrc.top);
                        uwp_fire_evc_if_needed( ch );
                        uwp_invoke_winui_measure_arrange( ch, vrc.right - vrc.left, vrc.bottom - vrc.top );
                    }
                    uwp_clear_bounds_tree( ch );
                    continue;
                }
                SetRect( &crc, rc.left, footer_top, min( (int)rc.right, (int)rc.left + pane_w ), rc.bottom - 4 );
                uwp_arrange_element( ch, crc );
                continue;
            }
            if (ch->visibility != 0) continue;
            uwp_arrange_element( ch, rc );
        }
    }
    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el)
        {
            RECT content_rc;
            SetRect( &content_rc, content_left, rc.top, rc.right, rc.bottom );
            uwp_arrange_element( ch, content_rc );
        }
    }
}

static void arrange_items_repeater( struct uwp_element *el, RECT rc )
{
    struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    unsigned int k;
    BOOL is_nav_rail = (el->name_flags & (UWP_NF_MENU_ITEMS_HOST | UWP_NF_FOOTER_MENU_ITEMS_HOST)) != 0;
    int avail_w = rc.right - rc.left;
    float sc = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0f;

    if (!is_nav_rail && avail_w >= 480)
    {
        struct uwp_element *ch0_peek = (children->count > 0) ? uwp_elem_from_any( children->items[0] ) : NULL;
        int pad = 12, gap = 12;
        int cols = max( 1, (avail_w - pad) / 270 );
        int card_w = (avail_w - pad * 2 - gap * (cols - 1)) / cols;
        int card_h = 124;
        int idx = 0;
        if (!el->items_source && ch0_peek)
        {
            double mh = uwp_measure_natural_height( ch0_peek, card_w, 0 );
            card_h = max( 36, min( 124, (int)(mh + 8.0 * sc + 0.5) ) );
            pad = 4;
            gap = 8;
            card_w = (avail_w - pad * 2 - gap * (cols - 1)) / cols;
        }

        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            int col, row, x0, y0;
            RECT crc;
            if (!ch || ch->visibility != 0) continue;
            col = idx % cols; row = idx / cols;
            x0 = rc.left + pad + col * (card_w + gap);
            y0 = rc.top + pad + row * (card_h + gap);
            if (y0 >= rc.bottom) { ch->has_bounds = FALSE; idx++; continue; }
            SetRect( &crc, x0, y0, x0 + card_w, min( (int)rc.bottom, y0 + card_h ) );
            uwp_arrange_element( ch, crc );
            idx++;
        }
        return;
    }

    if (is_nav_rail && avail_w >= (int)(130 * sc))
    {
        struct uwp_element *nav = el->parent;
        BOOL is_footer = (el->name_flags & UWP_NF_FOOTER_MENU_ITEMS_HOST) != 0;
        int scroll_y = (!is_footer && nav && uwp_is_nav_view( nav ) && nav->nav) ? nav->nav->nav_scroll_y : 0;
        int cur_y = rc.top - scroll_y;
        BOOL rev = FALSE;
        if (!is_footer && children->count > 1)
        {
            struct uwp_element *last_ch = uwp_elem_from_any( children->items[children->count - 1] );
            if (last_ch && uwp_wstr_equal( uwp_elem_text( last_ch ), L"Home" )) rev = TRUE;
        }
        for (k = 0; k < children->count; k++)
        {
            unsigned int idx = rev ? (children->count - 1 - k) : k;
            struct uwp_element *ch = uwp_elem_from_any( children->items[idx] );
            BOOL is_settings_item;
            int row_h;
            RECT crc;
            if (!ch) continue;
            is_settings_item = uwp_is_nav_settings_item( ch );
            if (is_settings_item)
            {
                if (!nav || !uwp_elem_nav_is_settings_visible( nav )) { uwp_clear_bounds_tree( ch ); continue; }
                if (!uwp_has_text( ch )) uwp_elem_set_text( ch, L"Settings" );
                ch->visibility = 0;
            }
            else if (ch->visibility != 0) { uwp_clear_bounds_tree( ch ); continue; }
            if (uwp_is_nav_header( ch )) { if (k > 0) cur_y += (int)(6 * sc + 0.5f); row_h = (int)(30 * sc + 0.5f); }
            else if (uwp_is_nav_separator( ch )) row_h = (int)(11 * sc + 0.5f);
            else row_h = (int)(36 * sc + 0.5f);
            if (cur_y + row_h <= rc.top || cur_y >= rc.bottom)
                uwp_clear_bounds_tree( ch );
            else
            {
                SetRect( &crc, rc.left + (int)(6 * sc + 0.5f), max( (int)rc.top, cur_y ),
                         rc.right - (int)(6 * sc + 0.5f), min( (int)rc.bottom, cur_y + row_h ) );
                uwp_arrange_element( ch, crc );
            }
            cur_y += row_h + 2;
        }
        return;
    }

    {
        int cur_y = rc.top, item_h = is_nav_rail ? 54 : 80;
        BOOL rev = FALSE;
        if (is_nav_rail && children->count > 1)
        {
            struct uwp_element *last_ch = uwp_elem_from_any( children->items[children->count - 1] );
            if (last_ch && uwp_wstr_equal( uwp_elem_text( last_ch ), L"Home" )) rev = TRUE;
        }
        for (k = 0; k < children->count; k++)
        {
            unsigned int idx = rev ? (children->count - 1 - k) : k;
            struct uwp_element *ch = uwp_elem_from_any( children->items[idx] );
            RECT crc;
            if (!ch || ch->visibility != 0) continue;
            if (is_nav_rail && (uwp_is_nav_header( ch ) || uwp_is_nav_separator( ch ) || uwp_is_nav_settings_item( ch )))
            {
                uwp_clear_bounds_tree( ch );
                continue;
            }
            SetRect( &crc, rc.left + 4, cur_y, rc.right - 4, min( (int)rc.bottom, cur_y + item_h ) );
            uwp_arrange_element( ch, crc );
            cur_y += item_h + 4;
        }
    }
}

static struct uwp_element *uwp_two_pane_get_pane( struct uwp_element *el, const WCHAR *dp_name )
{
    int i;
    int want_id;
    if (!el || !dp_name) return NULL;
    want_id = uwp_dp_name_id( dp_name );
    for (i = 0; i < el->dp_cnt; i++)
    {
        if (el->dp_store[i].value &&
            (want_id ? xaml_dp_get_id( el->dp_store[i].dp ) == want_id
                     : uwp_wstr_equal( xaml_dp_get_name( el->dp_store[i].dp ), dp_name )))
            return uwp_elem_from_any( el->dp_store[i].value );
    }
    /* Fallback to the element slots the XBF obj-member dispatch fills when
     * the app binder's SetValue owns the member (framework DPs like
     * TwoPaneView.Pane1/Pane2 never reach dp_store): Pane1 mirrors the
     * content slot, Pane2 the pane slot, matching arrange_two_pane_view. */
    if (want_id == UWP_DPID_Pane1)
        return uwp_elem_from_any( el->content );
    if (want_id == UWP_DPID_Pane2)
        return uwp_elem_from_any( el->pane );
    return NULL;
}

/* Test hook: read a TwoPaneView pane slot ("Pane1"/"Pane2") as stored by the
 * XBF obj-member dispatch. */
HRESULT WINAPI uwp_two_pane_slot( void *el_raw, const WCHAR *name, void **out )
{
    struct uwp_element *el = uwp_elem_from_any( el_raw );
    IInspectable *raw;

    if (!el || !name || !out) return E_POINTER;
    *out = NULL;
    {
        int name_id = uwp_dp_name_id( name );
        if (name_id == UWP_DPID_Pane1) raw = el->content;
        else if (name_id == UWP_DPID_Pane2) raw = el->pane;
        else return E_INVALIDARG;
    }
    if (!raw) return S_FALSE;
    *out = raw;
    IInspectable_AddRef( raw );
    return S_OK;
}

static void arrange_two_pane_view( struct uwp_element *el, RECT rc )
{
    struct uwp_element *p1 = uwp_two_pane_get_pane( el, L"Pane1" );
    struct uwp_element *p2 = uwp_two_pane_get_pane( el, L"Pane2" );
    double min_wide = 641.0, min_tall = 641.0;
    int w = max( 0, rc.right - rc.left );
    int h = max( 0, rc.bottom - rc.top );
    int i;

    for (i = 0; i < el->dp_cnt; i++)
    {
        int dp_id = xaml_dp_get_id( el->dp_store[i].dp );
        double v;
        if (!dp_id || !el->dp_store[i].value) continue;
        if (dp_id == UWP_DPID_MinWideModeWidth && uwp_unbox_double( el->dp_store[i].value, &v ))
            min_wide = v;
        else if (dp_id == UWP_DPID_MinTallModeHeight && uwp_unbox_double( el->dp_store[i].value, &v ))
            min_tall = v;
    }

    if (p1 && p1 != el)
    {
        p1->parent = el;
        if (!el->content)
        {
            el->content = p1->outer ? p1->outer : &p1->IInspectable_iface;
            IInspectable_AddRef( el->content );
        }
    }
    if (p2 && p2 != el)
    {
        p2->parent = el;
        if (!el->pane)
        {
            el->pane = p2->outer ? p2->outer : &p2->IInspectable_iface;
            IInspectable_AddRef( el->pane );
        }
    }

    if (p1 && p1 != el && p2 && p2 != el && (double)w >= min_wide)
    {
        RECT r1 = rc, r2 = rc;
        r1.right = rc.left + w / 2;
        r2.left = r1.right;
        uwp_arrange_element( p1, r1 );
        uwp_arrange_element( p2, r2 );
    }
    else if (p1 && p1 != el && p2 && p2 != el && (double)h >= min_tall)
    {
        RECT r1 = rc, r2 = rc;
        r1.bottom = rc.top + h / 2;
        r2.top = r1.bottom;
        uwp_arrange_element( p1, r1 );
        uwp_arrange_element( p2, r2 );
    }
    else
    {
        if (p1 && p1 != el) uwp_arrange_element( p1, rc );
        if (p2 && p2 != el) { p2->has_bounds = FALSE; SetRectEmpty( &p2->bounds ); }
    }
}

static BOOL arrange_list_or_grid_view( struct uwp_element *el, RECT rc )
{
    struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    unsigned int k;
    int avail_w = rc.right - rc.left, avail_h = rc.bottom - rc.top;


    if (!uwp_is_horiz_listview( el ))
    {
        int cur_y = rc.top, gap = (int)(12.0f * g_layout_scale + 0.5f);
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            double nh;
            int item_h;
            RECT crc;
            if (!ch || ch->visibility != 0 || (ch->class_flags & UWP_CF_TEMPLATE)) continue;
            nh = uwp_measure_natural_height( ch, avail_w, 0 );
            if (nh <= 0.0) nh = uwp_estimate_auto_height( ch, 0 );
            if (nh <= 0.0) nh = 110.0 * g_layout_scale;
            item_h = max( 48, (int)(nh + uwp_clamp_top_margin( ch->margin_t ) + max( 0.0, ch->margin_b ) + 0.5) );
            SetRect( &crc, rc.left, cur_y, rc.right, cur_y + item_h );
            if (!ch->parent) ch->parent = el;
            uwp_arrange_element( ch, crc );
            cur_y += item_h + gap;
        }
        return TRUE;
    }
    if (avail_w > 0 && avail_h > 0 && avail_h <= 400)
    {
        if (avail_w >= 480 && uwp_horiz_listview_is_card_strip( el ))
        {
            int pad = 8, gap = 12, idx = 0;
            int item_h = max( 64, avail_h - pad );
            int item_w = max( 180, min( 320, (item_h * 16) / 9 ) );
            for (k = 0; k < children->count; k++)
            {
                struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
                int x0;
                RECT crc;
                if (!ch || ch->visibility != 0 || (ch->class_flags & UWP_CF_TEMPLATE)) continue;
                x0 = rc.left + pad + idx * (item_w + gap);
                if (x0 >= rc.right) { ch->has_bounds = FALSE; idx++; continue; }
                SetRect( &crc, x0, rc.top + pad / 2,
                         min( (int)rc.right, x0 + item_w ),
                         min( (int)rc.bottom, rc.top + pad / 2 + item_h ) );
                if (!ch->parent) ch->parent = el;
                uwp_arrange_element( ch, crc );
                idx++;
            }
            return TRUE;
        }
        else if (!uwp_horiz_listview_is_card_strip( el ))
        {
            int x0 = rc.left + 4, gap = 8;
            for (k = 0; k < children->count; k++)
            {
                struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
                double nw, nh;
                int item_w, item_h, top_y;
                RECT crc;
                if (!ch || ch->visibility != 0 || (ch->class_flags & UWP_CF_TEMPLATE)) continue;
                nw = uwp_measure_natural_width( ch, 0 );
                item_w = max( 140, min( avail_w, (int)(nw > 0.0 ? nw + 28.0 * g_layout_scale : 160.0 * g_layout_scale) ) );
                nh = uwp_measure_natural_height( ch, item_w, 0 );
                item_h = max( 32, min( avail_h, (int)(nh > 0.0 ? nh + 4.0 * g_layout_scale : (double)avail_h) ) );
                if (x0 >= rc.right) { ch->has_bounds = FALSE; continue; }
                top_y = rc.top + max( 0, (avail_h - item_h) / 2 );
                SetRect( &crc, x0, top_y, min( (int)rc.right, x0 + item_w ), min( (int)rc.bottom, top_y + item_h ) );
                if (!ch->parent) ch->parent = el;
                uwp_arrange_element( ch, crc );
                x0 += item_w + gap;
            }
            return TRUE;
        }
    }
    return FALSE;
}

static void arrange_wrap_panel( struct uwp_element *el, RECT rc )
{
    struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    int cur_x = rc.left, cur_y = rc.top, row_h = 0;
    int sp = (el->spacing > 0.0) ? (int)(el->spacing + 0.5) : 4;
    unsigned int k;
    for (k = 0; k < children->count; k++)
    {
        struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
        double nw, nh;
        int cw, ch_h;
        RECT crc;
        if (!ch || ch == el || ch->visibility != 0 || ch->kind == UWP_KIND_DEFERRED ||
            ch->kind == UWP_KIND_ACCELERATOR || ch->kind == UWP_KIND_XAML_COMMAND)
            continue;
        nw = uwp_measure_natural_width( ch, 0 );
        if (nw <= 0.0) nw = 80.0;
        cw = max( 16, (int)(nw + max( 0.0, ch->margin_l ) + max( 0.0, ch->margin_r ) + 0.5) );
        nh = uwp_measure_natural_height( ch, cw, 0 );
        if (nh <= 0.0) nh = 32.0;
        ch_h = max( 16, (int)(nh + max( 0.0, ch->margin_t ) + max( 0.0, ch->margin_b ) + 0.5) );
        if (cur_x > rc.left && cur_x + cw > rc.right)
        {
            cur_x = rc.left; cur_y += row_h + sp; row_h = 0;
        }
        crc.left = cur_x; crc.top = cur_y;
        crc.right = min( (int)rc.right, cur_x + cw );
        crc.bottom = min( (int)rc.bottom, cur_y + ch_h );
        uwp_arrange_element( ch, crc );
        cur_x = crc.right + sp;
        if (ch_h > row_h) row_h = ch_h;
    }
}

static void arrange_generic_children( struct uwp_element *el, RECT rc )
{
    struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    unsigned int k;
    BOOL is_radio_group = ((el->class_flags & UWP_CF_RADIO_BUTTON) != 0) && el->kind != UWP_KIND_TOGGLE_BUTTON;
    BOOL is_horiz_list = ((el->class_flags & (UWP_CF_LISTBOX | UWP_CF_ITEMS_CONTROL | UWP_CF_RADIO_BUTTON)) != 0) &&
                         (rc.bottom - rc.top) <= (int)(64 * g_layout_scale);
    int cur_x = rc.left, cur_y = rc.top;
    for (k = 0; k < children->count; k++)
    {
        struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
        if (!ch || ch == el || (ch->class_flags & UWP_CF_TEMPLATE)) continue;
        if (is_horiz_list && ch->visibility == 0)
        {
            double nw = uwp_measure_natural_width( ch, 0 );
            int cw = (nw > 0.0) ? (int)(nw + max( 0.0, ch->margin_l ) + max( 0.0, ch->margin_r ) + 0.5) : (rc.right - cur_x);
            RECT crc = { cur_x, rc.top, min( (int)rc.right, cur_x + cw ), rc.bottom };
            uwp_arrange_element( ch, crc );
            cur_x = crc.right + (int)(12 * g_layout_scale);
        }
        else if (is_radio_group && ch->visibility == 0)
        {
            double nh = uwp_measure_natural_height( ch, max( 80, (int)(rc.right - rc.left) ), 0 );
            int ch_h = (nh > 0.0) ? (int)(nh + 0.5) : (int)(32 * g_layout_scale + 0.5f);
            RECT crc = { rc.left, cur_y, rc.right, min( (int)rc.bottom, cur_y + ch_h ) };
            uwp_arrange_element( ch, crc );
            cur_y = crc.bottom + (int)(6 * g_layout_scale);
        }
        else
            uwp_arrange_element( ch, rc );
    }
}

/* TabView: items are TabViewItem containers (or materialized ItemTemplate
 * presenters).  The tab strip occupies a fixed 40px band at the top; every
 * container hosts its item content in the pane below (WinUI shows only the
 * selected container, so keep all containers in the same pane rect). */
/* A tab strip lays its containers out side-by-side.  XAML Islands strips
 * arrive as a panel (StackPanel / VirtualizingStackPanel) mirrored from the
 * native template; force the horizontal orientation flag so the generic
 * stack arrange produces a horizontal pill row. */
static struct uwp_element *uwp_tab_strip_find( struct uwp_element *el, int depth )
{
    struct uwp_vec_view *children;
    unsigned int i;

    if (!el || depth > 3) return NULL;
    if (el->kind == UWP_KIND_STACK_PANEL || el->kind == UWP_KIND_WRAP_PANEL ||
        (depth > 0 && (el->class_flags2 & UWP_CF2_LISTVIEW_SUB)))
        return el;
    if (!el->children_coll) return NULL;
    children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    for (i = 0; i < children->count; i++)
    {
        struct uwp_element *ch = uwp_elem_from_any( children->items[i] );
        struct uwp_element *hit;
        if (!ch || ch == el || (ch->visibility != 0 && ch->visibility != 1)) continue;
        if ((hit = uwp_tab_strip_find( ch, depth + 1 ))) return hit;
    }
    return NULL;
}

static void uwp_tab_strip_force_horizontal( struct uwp_element *el, int depth )
{
    struct uwp_vec_view *children;
    unsigned int i;

    if (!el || depth > 3) return;
    if (el->kind == UWP_KIND_STACK_PANEL)
    {
        el->orientation = 1;
        return;
    }
    if (!el->children_coll) return;
    children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    for (i = 0; i < children->count; i++)
    {
        struct uwp_element *ch = uwp_elem_from_any( children->items[i] );
        if (ch && ch != el && ch->visibility == 0)
            uwp_tab_strip_force_horizontal( ch, depth + 1 );
    }
}

/* After the native (framework package) TabViewListView arranges itself, its
 * item containers keep the zero-width rects the native panel gave them.
 * Re-place the realized containers side-by-side inside the strip panel. */
static void uwp_tab_strip_relayout( struct uwp_element *el, int depth )
{
    struct uwp_vec_view *children;
    unsigned int i;
    int cur_x;

    if (!el || depth > 3 || !el->children_coll) return;
    children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    if (el->kind == UWP_KIND_STACK_PANEL && children->count)
    {
        RECT rc = el->bounds;
        float sc = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0f;
        cur_x = rc.left;
        el->orientation = 1;
        for (i = 0; i < children->count; i++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[i] );
            double nw;
            int slot_w;
            if (!ch || ch == el || (ch->visibility != 0 && ch->visibility != 1)) continue;
            nw = uwp_measure_natural_width( ch, 0 );
            slot_w = (int)((nw > 0.0 ? nw : 140.0 * sc) + max( 0.0, ch->margin_l ) + max( 0.0, ch->margin_r ) + 0.5);
            rc.top = el->bounds.top;
            rc.bottom = el->bounds.bottom;
            rc.left = cur_x;
            rc.right = min( el->bounds.right, cur_x + slot_w );
            if (rc.right <= rc.left) break;
            uwp_arrange_element_inner( ch, rc );
            cur_x = rc.right;
        }
        return;
    }
    for (i = 0; i < children->count; i++)
    {
        struct uwp_element *ch = uwp_elem_from_any( children->items[i] );
        if (ch && ch != el && ch->visibility == 0) uwp_tab_strip_relayout( ch, depth + 1 );
    }
}

static void arrange_tab_view( struct uwp_element *el, RECT rc, int h )
{
    float sc = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0f;
    RECT pane_rc = rc;
    struct uwp_vec_view *children;
    struct uwp_element *strip_el;
    unsigned int i;
    int cur_x = rc.left;
    BOOL band_used = FALSE;

    pane_rc.top += (int)(40 * sc);
    if (pane_rc.top >= pane_rc.bottom) pane_rc.top = rc.bottom;

    children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    /* The tab strip is the first panel (ItemsPanel host: StackPanel /
     * VirtualizingStackPanel / WrapPanel, possibly inside the template root
     * grid).  It occupies the 40px band; remaining children are selected-tab
     * content shown in the pane below. */
    strip_el = uwp_tab_strip_find( el, 0 );
    for (i = 0; children && i < children->count; i++)
    {
        struct uwp_element *ch = uwp_elem_from_any( children->items[i] );
        BOOL in_strip = FALSE;
        if (!ch || ch == el) continue;
        if (ch->visibility != 0 && ch->visibility != 1) continue;
        if (!band_used && strip_el && (ch == strip_el || uwp_tab_strip_find( ch, 1 ) == strip_el))
        {
            RECT band = rc;
            band.bottom = min( rc.bottom, rc.top + (int)(40 * sc) );
            uwp_tab_strip_force_horizontal( strip_el, 0 );
            uwp_arrange_element_inner( ch, band );
            band_used = TRUE;
            in_strip = TRUE;
        }
        if (in_strip) continue;
        if (ch->kind == UWP_KIND_DEFERRED || (ch->class_flags2 & UWP_CF2_TABVIEW_ITEM_SUB))
        {
            /* Realized tab container: place it side-by-side in the strip band. */
            RECT band = rc;
            double nw = uwp_measure_natural_width( ch, 0 );
            band.bottom = min( rc.bottom, rc.top + (int)(40 * sc) );
            band.left = cur_x;
            band.right = min( rc.right, cur_x + (int)(nw > 0.0 ? nw : 200 * sc) );
            uwp_arrange_element_inner( ch, band );
            cur_x = band.right;
            band_used = TRUE;
            continue;
        }
        uwp_arrange_element_inner( ch, pane_rc );
    }
    if (el->content || el->template_root)
    {
        struct uwp_element *ch = el->content ? uwp_elem_from_any( el->content ) : el->template_root;
        if (ch && ch != el)
        {
            if (!band_used && (!children || !children->count))
            {
                /* Template-only TabView (XAML Islands): the whole template
                 * occupies the control rect; make the strip panel lay its
                 * containers out as a horizontal pill row. */
                struct uwp_element *inner = uwp_tab_strip_find( ch, 1 );
                if (inner) uwp_tab_strip_force_horizontal( inner, 0 );
                uwp_arrange_element_inner( ch, rc );
            }
            else uwp_arrange_element_inner( ch, pane_rc );
        }
    }
    (void)h;
}

static void uwp_arrange_element_inner( struct uwp_element *el, RECT rc )
{
    int w, h;
    double eff_w, eff_h, prev_w, prev_h;
    BOOL margin_clamped;

    if (!el) return;
    if (el->visibility != 0 || el->kind == UWP_KIND_STYLE || el->kind == UWP_KIND_BRUSH ||
        el->kind == UWP_KIND_FLYOUT || el->kind == UWP_KIND_POPUP ||
        el->kind == UWP_KIND_RESOURCE_DICT || el->kind == UWP_KIND_COLOR ||
        el->kind == UWP_KIND_ACCELERATOR || el->kind == UWP_KIND_XAML_COMMAND ||
        ((uwp_is_teaching_tip( el ) || (el->class_flags & UWP_CF_TOOLTIP) || (el->class_flags2 & UWP_CF2_CONTENT_DIALOG)) && !el->is_open) ||
        uwp_is_zero_layout_anchor( el ))
    {
        uwp_clear_bounds_tree( el );
        return;
    }
    if (!el->template_inflated && el->template_xbf_data && el->template_xbf_size)
        uwp_inflate_control_template( el );

    /* Windows applies the child's Margin at the parent's arrange slot: every
     * panel track (grid tracks, stack slots, wrap cells) already reserves
     * margin space when sizing its cells, so inset the arrange cell by the
     * element's own margins here — generically, not per-panel.  Plain inset
     * (no clamping): legit large margins must be honored. */
    rc.left   += (int)el->margin_l;
    rc.top    += (int)el->margin_t;
    rc.right  -= (int)el->margin_r;
    rc.bottom -= (int)el->margin_b;
    if (rc.right < rc.left) rc.right = rc.left;
    if (rc.bottom < rc.top) rc.bottom = rc.top;
    margin_clamped = FALSE;
    eff_w = el->width;
    /* Presenters seeded with a literal Width=0 (TabView's TabWidthMode binding
     * default, ContentPresenter template defaults) mean "auto": fall back to
     * the natural width of the realized content, else fill the parent cell. */
    if (eff_w == 0.0 && (el->kind == UWP_KIND_GENERIC || el->kind == UWP_KIND_CONTENT_CONTROL ||
                         el->kind == UWP_KIND_DEFERRED || el->kind == UWP_KIND_USER_CONTROL))
        eff_w = -1.0;
    if ((eff_w <= 0.0 || isnan( eff_w )) && el->h_align != 3 &&
        (el->kind == UWP_KIND_STACK_PANEL || el->kind == UWP_KIND_BORDER ||
         el->kind == UWP_KIND_GRID || el->kind == UWP_KIND_USER_CONTROL ||
         el->kind == UWP_KIND_CONTENT_CONTROL ||
         el->kind == UWP_KIND_BUTTON || el->kind == UWP_KIND_TOGGLE_BUTTON ||
         el->kind == UWP_KIND_GENERIC || el->kind == UWP_KIND_WRAP_PANEL ||
         el->kind == UWP_KIND_DEFERRED || uwp_is_combobox( el ) ||
         (el->class_flags2 & UWP_CF2_TABVIEW_ANY_SUB)))
    {
        double nw = uwp_measure_natural_width( el, 0 );
        if (nw > 0.0) eff_w = nw;
    }
    if (el->max_width > 0.0 && !isnan( el->max_width ) && (eff_w <= 0.0 || eff_w > el->max_width) &&
        rc.right - rc.left > (LONG)el->max_width)
        eff_w = el->max_width;
    w = uwp_align_axis( &rc.left, &rc.right, eff_w, el->h_align );

    eff_h = el->height;
    if (eff_h > 148.0 * g_layout_scale && w >= 480 && uwp_has_horiz_listview_child( el, 0 ))
        eff_h = 148.0 * g_layout_scale;
    if ((eff_h <= 0.0 || isnan( eff_h )) && (el->class_flags & UWP_CF_CONSTRAINED_BOX) && w > 0 && w < (rc.bottom - rc.top))
    {
        eff_h = (double)w;
        rc.bottom = rc.top + w;
    }
    if ((eff_h <= 0.0 || isnan( eff_h )) && el->v_align != 3 &&
        (el->kind == UWP_KIND_STACK_PANEL || el->kind == UWP_KIND_TEXT_BLOCK ||
         el->kind == UWP_KIND_GRID ||
         el->kind == UWP_KIND_BUTTON || el->kind == UWP_KIND_TOGGLE_BUTTON ||
         el->kind == UWP_KIND_BORDER || uwp_is_combobox( el )))
    {
        double nh = uwp_measure_natural_height( el, w, 0 );
        if (nh > 0.0) eff_h = nh;
    }
    if (el->max_height > 0.0 && !isnan( el->max_height ) && (eff_h <= 0.0 || eff_h > el->max_height) &&
        rc.bottom - rc.top > (LONG)el->max_height)
        eff_h = el->max_height;
    h = uwp_align_axis( &rc.top, &rc.bottom, eff_h, el->v_align );

    prev_w = el->actual_w; prev_h = el->actual_h;
    el->bounds = rc;
    el->has_bounds = (w > 0 && h > 0);
    el->actual_w = (double)w;
    el->actual_h = (double)h;
    if (uwp_loaded_needs_fire( el )) uwp_fire_loaded_tree( el );
    if (!margin_clamped && w > 0 && h > 0 &&
        (prev_w != el->actual_w || prev_h != el->actual_h || el->last_sc_w == 0.0f || UWP_EV_CNT( el, layout_updated_reg ) > 0))
        uwp_fire_size_and_layout_changed( el );

    uwp_invoke_winui_measure_arrange( el, w, h );
    if ((el->class_flags2 & UWP_CF2_TABVIEW_LISTVIEW_SUB) && el->children_coll)
        uwp_tab_strip_relayout( el, 0 );
    uwp_fire_evc_if_needed( el );
    if (el->kind == UWP_KIND_IMAGE) uwp_resolve_and_load_image( el );
    if (el->media && el->media->img_pixels) uwp_on_image_loaded( el );
    if (el->items_source && !uwp_panel_has_concrete_child( el ))
        uwp_items_ctrl_materialize_source( el, el->items_source );

    if (!el->children_coll && !el->content && !el->template_root && el->named_cnt > 0 && w > 0 && h > 0)
    {
        /* Control-as-root XAML (custom controls like TabRowControl): the XBF
         * attaches the visual tree as named children, not children_coll.
         * Lay them out filling the control rect. */
        int ni;
        for (ni = 0; ni < el->named_cnt; ni++)
        {
            struct uwp_element *ne = el->named_elems[ni];
            if (ne && ne != el && (!ne->parent || ne->parent == el) && ne->visibility == 0)
                uwp_arrange_element_inner( ne, rc );
        }
    }
    if (el->kind == UWP_KIND_GRID && el->children_coll) arrange_grid( el, rc, w, h );
    else if (el->kind == UWP_KIND_STACK_PANEL && el->children_coll) arrange_stack_panel( el, rc, w, h );
    else if (uwp_is_menubar( el )) { arrange_menu_bar( el, rc ); return; }
    else if (uwp_is_pivot( el ) && el->children_coll) { arrange_pivot( el, rc, h ); return; }
    else if ((el->class_flags2 & UWP_CF2_TABVIEW_ANY_SUB) &&
             !(el->class_flags2 & UWP_CF2_TABVIEW_LISTVIEW_SUB) &&
              (el->children_coll || el->content || el->template_root)) { arrange_tab_view( el, rc, h ); return; }

    if (uwp_is_nav_view( el )) { arrange_nav_view( el, rc ); return; }
    if (uwp_is_two_pane_view( el )) { arrange_two_pane_view( el, rc ); return; }
    if (uwp_is_items_repeater( el ) && el->children_coll) { arrange_items_repeater( el, rc ); return; }
    if ((el->class_flags & (UWP_CF_LISTVIEW | UWP_CF_GRIDVIEW)) && el->children_coll && arrange_list_or_grid_view( el, rc ))
        return;

    if (uwp_is_expander( el ))
    {
        float sc = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0f;
        int hdr_h = (int)(64 * sc + 0.5f);
        struct uwp_element *he = el->pane ? uwp_elem_from_any( el->pane ) : NULL;
        struct uwp_element *be = el->content ? uwp_elem_from_any( el->content ) : NULL;
        if (he && he != el)
        {
            RECT hrc;
            double mh;
            he->parent = el;
            mh = uwp_measure_natural_height( he, max( 120, w - (int)(64 * sc) ), 0 );
            if (mh + 20.0 * sc > hdr_h) hdr_h = (int)(mh + 20.0 * sc + 0.5f);
            if (hdr_h > h && !el->is_open) hdr_h = h;
            SetRect( &hrc, rc.left + (int)(16 * sc), rc.top + (int)(10 * sc),
                     max( rc.left + (int)(16 * sc), rc.right - (int)(48 * sc) ),
                     min( rc.bottom, rc.top + hdr_h - (int)(10 * sc) ) );
            uwp_arrange_element( he, hrc );
        }
        else if (!uwp_has_text( el ) && be && be != el)
        {
            RECT hrc;
            SetRect( &hrc, rc.left + (int)(16 * sc), rc.top + (int)(10 * sc),
                     max( rc.left + (int)(16 * sc), rc.right - (int)(16 * sc) ),
                     max( rc.top + (int)(10 * sc), rc.bottom - (int)(10 * sc) ) );
            uwp_arrange_element( be, hrc );
            return;
        }
        if (be && be != el)
        {
            if (el->is_open && rc.top + hdr_h < rc.bottom)
            {
                RECT brc;
                SetRect( &brc, rc.left + (int)(16 * sc), rc.top + hdr_h + (int)(8 * sc),
                         max( rc.left + (int)(16 * sc), rc.right - (int)(16 * sc) ),
                         max( rc.top + hdr_h + (int)(8 * sc), rc.bottom - (int)(10 * sc) ) );
                uwp_arrange_element( be, brc );
            }
            else
            {
                uwp_clear_bounds_tree( be );
            }
        }
        return;
    }

    {
        struct uwp_element *ch = uwp_visual_content_child( el );
        if (ch && ch != el) uwp_arrange_element( ch, rc );
    }
    if (el->kind == UWP_KIND_WRAP_PANEL && el->children_coll) { arrange_wrap_panel( el, rc ); return; }
    if (el->kind == UWP_KIND_GENERIC && (el->class_flags2 & UWP_CF2_PANEL_SUB) && el->children_coll)
    {
        arrange_stack_panel( el, rc, w, h );
        return;
    }
    if (el->kind != UWP_KIND_GRID && el->kind != UWP_KIND_STACK_PANEL && el->kind != UWP_KIND_WRAP_PANEL &&
        !uwp_is_combobox( el ) && !uwp_is_autosuggest( el ) && el->children_coll)
        arrange_generic_children( el, rc );
}
