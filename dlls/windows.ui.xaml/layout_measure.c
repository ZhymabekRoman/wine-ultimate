/* WinRT Windows.UI.Xaml Pure Measure Pass & Natural Sizing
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

BOOL uwp_is_bg_pid( WORD pid )
{
    return pid == XBF_PROP_CONTROL_BACKGROUND || pid == XBF_PROP_PANEL_BACKGROUND || pid == XBF_PROP_BORDER_BACKGROUND || pid == XBF_PROP_SHAPE_FILL;
}

BOOL uwp_is_fg_pid( WORD pid )
{
    return pid == XBF_PROP_CONTROL_FOREGROUND || pid == XBF_PROP_TEXTBLOCK_FOREGROUND || pid == XBF_PROP_ICONELEMENT_FOREGROUND || pid == XBF_PROP_TEXTELEMENT_FOREGROUND;
}

BOOL uwp_is_border_pid( WORD pid )
{
    return pid == XBF_PROP_CONTROL_BORDER_BRUSH || pid == XBF_PROP_BORDER_BRUSH ||
           pid == XBF_PROP_GRID_BORDER_BRUSH || pid == XBF_PROP_SHAPE_STROKE ||
           pid == XBF_PROP_STACKPANEL_BORDER_BRUSH;
}

size_t uwp_flatten_inlines_text( const struct uwp_element *el, WCHAR *out_buf, size_t out_cap )
{
    struct uwp_vec_view *v;
    unsigned int i, j;
    size_t pos = 0;

    if (!out_buf || out_cap < 2) return 0;
    out_buf[0] = 0;
    if (!el || !el->inlines_coll) return 0;

    v = CONTAINING_RECORD( el->inlines_coll, struct uwp_vec_view, IInspectable_iface );
    for (i = 0; v && i < v->count && pos + 2 < out_cap; i++)
    {
        struct uwp_element *blk = uwp_elem_from_any( v->items[i] );
        BOOL is_para;
        if (!blk) continue;
        is_para = (blk->class_flags & (UWP_CF_PARAGRAPH | UWP_CF_LINE_BREAK)) != 0;
        if (uwp_has_text( blk ))
        {
            if (is_para && pos > 0 && out_buf[pos - 1] != '\n') out_buf[pos++] = '\n';
            lstrcpynW( out_buf + pos, uwp_elem_text( blk ), (int)(out_cap - pos) );
            pos += wcslen( out_buf + pos );
        }
        else if (blk->class_flags & UWP_CF_LINE_BREAK)
        {
            if (pos > 0 && out_buf[pos - 1] != '\n') out_buf[pos++] = '\n';
        }
        else if (blk->inlines_coll)
        {
            struct uwp_vec_view *iv = CONTAINING_RECORD( blk->inlines_coll, struct uwp_vec_view, IInspectable_iface );
            if (is_para && pos > 0 && out_buf[pos - 1] != '\n') out_buf[pos++] = '\n';
            for (j = 0; iv && j < iv->count && pos + 2 < out_cap; j++)
            {
                struct uwp_element *inl = uwp_elem_from_any( iv->items[j] );
                if (!inl && iv->items[j])
                {
                    static const GUID IID_IRun_g =
                        { 0x59553c83, 0x0e14, 0x49bd, { 0xb8, 0x4b, 0xc5, 0x26, 0xf3, 0x03, 0x43, 0x49 } };
                    void *run_iface = NULL;
                    if (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)iv->items[j], &IID_IRun_g, &run_iface )) && run_iface)
                    {
                        const struct abi_run *arun = (const struct abi_run *)run_iface;
                        HSTRING htxt = NULL;
                        if (arun->lpVtbl->get_Text && SUCCEEDED(arun->lpVtbl->get_Text( run_iface, &htxt )) && htxt)
                        {
                            const WCHAR *s = WindowsGetStringRawBuffer( htxt, NULL );
                            if (s && s[0])
                            {
                                lstrcpynW( out_buf + pos, s, (int)(out_cap - pos) );
                                pos += wcslen( out_buf + pos );
                            }
                            WindowsDeleteString( htxt );
                        }
                        IUnknown_Release( (IUnknown *)run_iface );
                    }
                    else
                    {
                        static const GUID IID_ISpan_g =
                            { 0x54f03373, 0xc273, 0x4f3b, { 0xb3, 0x71, 0x6e, 0x2b, 0x4b, 0x2a, 0x96, 0x91 } };
                        static const GUID IID_ISpan_uwp =
                            { 0x9839d4a9, 0x02af, 0x4811, { 0xaa, 0x1d, 0x69, 0x6a, 0x68, 0x2a, 0x45, 0x26 } };
                        void *span_iface = NULL;
                        if ((SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)iv->items[j], &IID_ISpan_g, &span_iface )) && span_iface) ||
                            (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)iv->items[j], &IID_ISpan_uwp, &span_iface )) && span_iface))
                        {
                            const struct abi_span *aspan = (const struct abi_span *)span_iface;
                            void *sub_inlines = NULL;
                            if (aspan->lpVtbl->get_Inlines && SUCCEEDED(aspan->lpVtbl->get_Inlines( span_iface, &sub_inlines )) && sub_inlines)
                            {
                                struct uwp_vec_view *sv = CONTAINING_RECORD( sub_inlines, struct uwp_vec_view, IInspectable_iface );
                                unsigned int k;
                                for (k = 0; sv && k < sv->count && pos + 2 < out_cap; k++)
                                {
                                    struct uwp_element *sub = uwp_elem_from_any( sv->items[k] );
                                    if (uwp_has_text( sub ))
                                    {
                                        lstrcpynW( out_buf + pos, uwp_elem_text( sub ), (int)(out_cap - pos) );
                                        pos += wcslen( out_buf + pos );
                                    }
                                }
                                IInspectable_Release( (IInspectable *)sub_inlines );
                            }
                            IUnknown_Release( (IUnknown *)span_iface );
                        }
                    }
                }
                else if (uwp_has_text( inl ))
                {
                    lstrcpynW( out_buf + pos, uwp_elem_text( inl ), (int)(out_cap - pos) );
                    pos += wcslen( out_buf + pos );
                }
                else if (inl && inl->inlines_coll)
                {
                    struct uwp_vec_view *sv = CONTAINING_RECORD( inl->inlines_coll, struct uwp_vec_view, IInspectable_iface );
                    unsigned int k;
                    for (k = 0; sv && k < sv->count && pos + 2 < out_cap; k++)
                    {
                        struct uwp_element *sub = uwp_elem_from_any( sv->items[k] );
                        if (uwp_has_text( sub ))
                        {
                            lstrcpynW( out_buf + pos, uwp_elem_text( sub ), (int)(out_cap - pos) );
                            pos += wcslen( out_buf + pos );
                        }
                    }
                }
            }
        }
    }
    return pos;
}

void uwp_invoke_winui_measure_arrange( struct uwp_element *el, int w, int h )
{
    static const GUID IID_IFrameworkElementOverrides_WinUI =
        { 0xffc6fd98, 0xf38c, 0x5904, { 0x9c, 0xe4, 0x97, 0xa3, 0x42, 0x7c, 0xf4, 0xba } };
    void *fe_ovr = NULL;
    struct uwp_size_f avail, desired = {0}, arranged = {0};
    HRESULT hr;
    BOOL is_repeater;

    if (!el || !el->outer || el->in_measure_arrange || w <= 0) return;
    is_repeater = uwp_is_items_repeater( el );
    if (is_repeater)
    {
        if (h <= 0) h = 204;
        if (el->last_measured_w == (float)w && el->last_measured_h == (float)h &&
            el->children_coll &&
            CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface )->count > 0)
            return;
    }
    else
    {
        if (h <= 0) return;
        if (el->last_measured_w == (float)w && el->last_measured_h == (float)h)
            return;
    }

    el->in_measure_arrange = TRUE;
    el->last_measured_w = (float)w;
    el->last_measured_h = (float)h;
    avail.width = (float)w;
    avail.height = (float)h;

    if ((xaml_is_winui3() && SUCCEEDED(IInspectable_QueryInterface( el->outer, &IID_IFrameworkElementOverrides_WinUI, &fe_ovr )) && fe_ovr) ||
        (SUCCEEDED(IInspectable_QueryInterface( el->outer, &IID_IFrameworkElementOverrides_UWP, &fe_ovr )) && fe_ovr))
    {
        if (fe_ovr != (void *)&el->IStyle_iface)
        {
            const struct abi_fe_overrides *afo = (const struct abi_fe_overrides *)fe_ovr;
            HRESULT (WINAPI *measure_ovr)(void *, struct uwp_size_f, struct uwp_size_f *) = afo->lpVtbl->MeasureOverride;
            HRESULT (WINAPI *arrange_ovr)(void *, struct uwp_size_f, struct uwp_size_f *) = afo->lpVtbl->ArrangeOverride;
            __TRY
            {
                if (measure_ovr)
                {
                    hr = measure_ovr( fe_ovr, avail, &desired );
                    if (is_repeater &&
                        ((desired.width <= 1.5f && desired.height <= 1.5f && UWP_EV_CNT( el, evc_reg ) > 0) ||
                         (UWP_EV_CNT( el, evc_reg ) > 0 && !el->evc_fired)))
                    {
                        el->evc_fired = FALSE;
                        if (el->actual_w <= 10.0) el->actual_w = (double)w;
                        if (el->actual_h <= 10.0) el->actual_h = (double)h;
                        uwp_fire_evc_if_needed( el );
                        hr = measure_ovr( fe_ovr, avail, &desired );
                    }
                    TRACE( "MeasureOverride(%s %s %dx%d) -> hr %#lx desired=(%.0f,%.0f)\n",
                           debugstr_w(el->class_name), debugstr_w(el->name), w, h, hr,
                           desired.width, desired.height );
                }
                if (arrange_ovr)
                {
                    hr = arrange_ovr( fe_ovr, avail, &arranged );
                    TRACE( "ArrangeOverride(%s %s %dx%d) -> hr %#lx arranged=(%.0f,%.0f)\n",
                           debugstr_w(el->class_name), debugstr_w(el->name), w, h, hr, arranged.width, arranged.height );
                }
            }
            __EXCEPT_ALL
            {
                WARN( "Measure/ArrangeOverride exception on %s (%s)\n", debugstr_w(el->class_name), debugstr_w(el->name) );
            }
            __ENDTRY;
        }
        IUnknown_Release( (IUnknown *)fe_ovr );
    }
    el->in_measure_arrange = FALSE;

    if (el->loaded_fired && el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            if (ch && ch != el && uwp_loaded_needs_fire( ch ))
                uwp_fire_loaded_tree( ch );
        }
    }
}

#define UWP_MEMO_SHIMMER_VALID   0x01
#define UWP_MEMO_SHIMMER_VAL     0x02
#define UWP_MEMO_SCROLL_VALID    0x10
#define UWP_MEMO_SCROLL_VAL      0x20

static BOOL uwp_has_shimmer_descendant_ex( struct uwp_element *el, int depth, BOOL *trunc )
{
    BOOL res = FALSE, child_trunc = FALSE;
    if (!el) return FALSE;
    if (depth > 8) { if (trunc) *trunc = TRUE; return FALSE; }
    if (el->content_flags_gen == g_layout_gen && (el->cached_content_flags & UWP_MEMO_SHIMMER_VALID))
        return (el->cached_content_flags & UWP_MEMO_SHIMMER_VAL) != 0;
    if (!res && el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el && uwp_has_shimmer_descendant_ex( ch, depth + 1, &child_trunc )) res = TRUE;
    }
    if (!res && el->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int i;
        for (i = 0; i < v->count; i++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[i] );
            if (ch && ch != el && uwp_has_shimmer_descendant_ex( ch, depth + 1, &child_trunc )) { res = TRUE; break; }
        }
    }
    if (res || !child_trunc)
    {
        if (el->content_flags_gen != g_layout_gen)
        {
            el->content_flags_gen = g_layout_gen;
            el->cached_content_flags = 0;
        }
        el->cached_content_flags |= UWP_MEMO_SHIMMER_VALID | (res ? UWP_MEMO_SHIMMER_VAL : 0);
    }
    else if (trunc)
        *trunc = TRUE;
    return res;
}

static BOOL uwp_subtree_has_rich_control( const struct uwp_element *el, int depth )
{
    if (!el || depth > 5 || el->visibility != 0) return FALSE;
    if (el->kind == UWP_KIND_IMAGE || el->kind == UWP_KIND_BUTTON || el->kind == UWP_KIND_TOGGLE_BUTTON ||
        el->kind == UWP_KIND_SCROLL_VIEWER || uwp_is_scroll_viewer( el ) || uwp_is_items_repeater( el ) ||
        uwp_is_text_input( el ) || uwp_is_combobox( el ) ||
        (el->class_flags & (UWP_CF_MEDIA_PLAYER | UWP_CF_LISTVIEW | UWP_CF_GRIDVIEW)))
        return TRUE;
    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el && uwp_subtree_has_rich_control( ch, depth + 1 )) return TRUE;
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int i;
        for (i = 0; v && i < v->count; i++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[i] );
            if (ch && ch != el && uwp_subtree_has_rich_control( ch, depth + 1 )) return TRUE;
        }
    }
    return FALSE;
}

BOOL uwp_is_scroll_overlay_header( const struct uwp_element *ch, const struct uwp_element *sv_child )
{
    if (!ch || !sv_child || ch == sv_child || ch->visibility != 0) return FALSE;
    if (ch->grid_row != sv_child->grid_row || ch->grid_col != sv_child->grid_col) return FALSE;
    if (ch->has_bg || ch->bg_brush) return FALSE;
    if (uwp_subtree_has_rich_control( ch, 0 )) return FALSE;
    return uwp_paint_btn_child_has_text( ch, 0 );
}

static BOOL uwp_scroll_child_has_content_ex( struct uwp_element *el, int depth, BOOL *trunc )
{
    BOOL res = FALSE, child_trunc = FALSE;
    if (!el || el->visibility != 0) return FALSE;
    if (depth > 24) { if (trunc) *trunc = TRUE; return FALSE; }
    if (el->content_flags_gen == g_layout_gen && (el->cached_content_flags & UWP_MEMO_SCROLL_VALID))
        return (el->cached_content_flags & UWP_MEMO_SCROLL_VAL) != 0;
    if (uwp_has_shimmer_descendant_ex( el, 0, &child_trunc ) && el->kind == UWP_KIND_BORDER)
        res = FALSE;
    else if (uwp_has_text( el ) || el->inlines_coll || (el->media && (el->media->img_pixels || el->media->img_loaded)))
        res = TRUE;
    else if (uwp_is_items_repeater( el ))
    {
        int di;
        if (el->children_coll)
        {
            struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
            if (v->count > 0) res = TRUE;
        }
        for (di = 0; !res && di < el->dp_cnt; di++)
        {
            if (el->dp_store[di].value && uwp_winrt_vec_count( el->dp_store[di].value ) > 0)
                res = TRUE;
        }
    }
    else
    {
        if (el->content)
        {
            struct uwp_element *ch = uwp_elem_from_any( el->content );
            if (ch && ch != el && uwp_scroll_child_has_content_ex( ch, depth + 1, &child_trunc )) res = TRUE;
        }
        if (!res && el->children_coll)
        {
            struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
            unsigned int i;
            for (i = 0; i < v->count; i++)
            {
                struct uwp_element *ch = uwp_elem_from_any( v->items[i] );
                if (ch && ch != el && uwp_scroll_child_has_content_ex( ch, depth + 1, &child_trunc )) { res = TRUE; break; }
            }
        }
    }
    if (res || !child_trunc)
    {
        if (el->content_flags_gen != g_layout_gen)
        {
            el->content_flags_gen = g_layout_gen;
            el->cached_content_flags = 0;
        }
        el->cached_content_flags |= UWP_MEMO_SCROLL_VALID | (res ? UWP_MEMO_SCROLL_VAL : 0);
    }
    else if (trunc)
        *trunc = TRUE;
    return res;
}

BOOL uwp_scroll_child_has_content( struct uwp_element *el, int depth )
{
    return uwp_scroll_child_has_content_ex( el, depth, NULL );
}

BOOL uwp_subtree_has_content( struct uwp_element *el )
{
    if (++g_layout_gen == 0) g_layout_gen = 1;
    return uwp_scroll_child_has_content_ex( el, 0, NULL );
}

double uwp_clamp_top_margin( double mt )
{
    double cap = 180.0 * g_layout_scale;
    if (mt > cap) return 44.0 * g_layout_scale;
    return max( 0.0, mt );
}

static double uwp_estimate_repeater_height( struct uwp_element *el )
{
    double best = 0.0;
    int aw = 960;
    const struct uwp_element *anc;

    if (el->min_height > 0.0 && !isnan( el->min_height ))
        best = el->min_height;
    for (anc = el->parent; anc; anc = anc->parent)
    {
        if (anc->actual_w > 200.0) { aw = (int)anc->actual_w; break; }
        if (anc->width > 200.0 && !isnan( anc->width )) { aw = (int)anc->width; break; }
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k, vis_cnt = 0;
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            if (ch && ch->visibility == 0)
                vis_cnt++;
        }
        if (vis_cnt > 0)
        {
            int cols = max( 1, (aw - 12) / 270 );
            int rows_cnt = ((int)vis_cnt + cols - 1) / cols;
            double rh = (double)(24 + rows_cnt * 96 + max( 0, rows_cnt - 1 ) * 12) * g_layout_scale;
            if (rh > best) best = rh;
        }
    }
    if (best <= 0.0)
    {
        int di;
        for (di = 0; di < el->dp_cnt; di++)
        {
            if (el->dp_store[di].value && uwp_winrt_vec_count( el->dp_store[di].value ) > 0)
            {
                best = 120.0 * g_layout_scale;
                break;
            }
        }
    }
    return best + uwp_clamp_top_margin( el->margin_t ) + max( 0.0, el->margin_b );
}

static double uwp_estimate_text_height( struct uwp_element *el )
{
    double fs = (el->font_size > 0.0 ? el->font_size : 14.0) * g_layout_scale;
    double line_h = max( 18.0 * g_layout_scale, fs * 1.42 );
    int lines = 1;
    WCHAR rich_buf[2048];
    const WCHAR *txt = uwp_elem_text( el );

    if (!txt[0] && el->inlines_coll && uwp_flatten_inlines_text( el, rich_buf, ARRAY_SIZE(rich_buf) ) > 0)
        txt = rich_buf;
    if (txt[0])
    {
        const WCHAR *p;
        int nl_lines = 1;
        for (p = txt; *p; p++) if (*p == L'\n') nl_lines++;
        lines = nl_lines;
        if (el->text_wrapping >= 2 || nl_lines > 1 || wcslen( txt ) > 64)
        {
            double max_w = 540.0 * g_layout_scale;
            const struct uwp_element *anc;
            for (anc = el->parent; anc; anc = anc->parent)
            {
                if (anc->actual_w > 48.0) { max_w = anc->actual_w; break; }
                if (anc->width > 48.0 && !isnan( anc->width )) { max_w = anc->width; break; }
            }
            if (el->max_width > 32.0 && el->max_width < max_w) max_w = el->max_width;
            if (max_w > 32.0)
            {
                int total_wrapped = 0;
                const WCHAR *seg = txt;
                while (*seg)
                {
                    const WCHAR *nl = uwp_wstr_chr( seg, L'\n' );
                    size_t slen = nl ? (size_t)(nl - seg) : wcslen( seg );
                    if (slen > 0 && slen * fs * 0.58 > max_w)
                        total_wrapped += (int)ceil( ((double)slen * fs * 0.58) / max_w );
                    else
                        total_wrapped += 1;
                    if (!nl) break;
                    seg = nl + 1;
                }
                if (total_wrapped > lines) lines = total_wrapped;
            }
        }
    }
    if (el->max_lines > 0 && lines > el->max_lines)
        lines = el->max_lines;
    if (lines > 120) lines = 120;
    return line_h * lines + 4.0;
}

static double uwp_estimate_grid_height( struct uwp_element *el, int depth )
{
    struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    struct uwp_vec_view *rows = el->row_defs_coll ? CONTAINING_RECORD( el->row_defs_coll, struct uwp_vec_view, IInspectable_iface ) : NULL;
    int nrows = (rows && rows->count > 0) ? min( (int)rows->count, 32 ) : 1;
    double sum_h = 0.0;
    int r;
    unsigned int k;

    for (r = 0; r < nrows; r++)
    {
        struct uwp_element *rd = (rows && (unsigned)r < rows->count) ? uwp_elem_from_any( rows->items[r] ) : NULL;
        double rh = 0.0;
        BOOL r_vis = FALSE;
        if (rd && rd->grid_len_type == 1)
        {
            rh = rd->grid_len_val;
        }
        else
        {
            for (k = 0; k < children->count; k++)
            {
                struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
                if (ch && ch != el && ch->visibility == 0 && ch->grid_row == r && ch->grid_row_span == 1)
                {
                    double ch_h = uwp_estimate_auto_height( ch, depth + 1 );
                    if (ch_h > 0.0) r_vis = TRUE;
                    if (ch_h > rh) rh = ch_h;
                }
            }
            if (r_vis && rh < 24.0 * g_layout_scale) rh = 24.0 * g_layout_scale;
        }
        sum_h += rh;
    }
    return sum_h;
}

static double uwp_estimate_panel_children_height( struct uwp_element *el, int depth )
{
    struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    unsigned int k, vis = 0;
    BOOL is_stack = (el->kind == UWP_KIND_STACK_PANEL);
    BOOL is_vert_list = (!is_stack && (el->class_flags & (UWP_CF_LISTVIEW | UWP_CF_HAS_ITEM)) == UWP_CF_LISTVIEW &&
                         el->orientation == 0 && el->item_template != NULL);
    double acc = 0.0, best = 0.0;

    for (k = 0; k < children->count; k++)
    {
        struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
        if (ch && ch != el && ch->visibility == 0)
        {
            double ch_h = uwp_estimate_auto_height( ch, depth + 1 );
            if (is_stack)
            {
                if (ch_h <= 0.0 && (ch->kind == UWP_KIND_BUTTON || ch->kind == UWP_KIND_TEXT_BLOCK))
                    ch_h = 36.0 * g_layout_scale;
                if (el->orientation == 1) { if (ch_h > acc) acc = ch_h; }
                else acc += ch_h;
            }
            else if (is_vert_list && ch_h > 0.0)
            {
                acc += ch_h + (vis > 0 ? 12.0 * g_layout_scale : 0.0);
                vis++;
            }
            else if (ch_h > best)
                best = ch_h;
        }
    }
    return (is_stack || is_vert_list) ? max( best, acc ) : best;
}

static double uwp_estimate_auto_height_uncached( struct uwp_element *el, int depth )
{
    double best = 0.0;
    if (!el || depth > 24 || el->visibility != 0) return 0.0;
    if (el->kind == UWP_KIND_STYLE || el->kind == UWP_KIND_BRUSH ||
        el->kind == UWP_KIND_FLYOUT || el->kind == UWP_KIND_POPUP || el->kind == UWP_KIND_RESOURCE_DICT ||
        el->kind == UWP_KIND_COLOR || el->kind == UWP_KIND_ACCELERATOR || el->kind == UWP_KIND_XAML_COMMAND)
        return 0.0;
    if (el->height > 0.0 && !isnan( el->height ))
        return el->height + uwp_clamp_top_margin( el->margin_t ) + max( 0.0, el->margin_b );
    if (el->min_height > 0.0 && !isnan( el->min_height ))
        best = el->min_height;
    if (uwp_is_items_repeater( el ) &&
        !(el->name_flags & (UWP_NF_MENUITEMS_SUB | UWP_NF_FOOTER_MENUITEMS_SUB)))
        return uwp_estimate_repeater_height( el );
    if (el->kind == UWP_KIND_TEXT_BLOCK)
    {
        double th = uwp_estimate_text_height( el );
        if (th > best) best = th;
    }
    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el)
        {
            double ch_h = uwp_estimate_auto_height( ch, depth + 1 );
            if (ch_h > best) best = ch_h;
        }
    }
    if (el->kind == UWP_KIND_GRID && el->children_coll)
    {
        double gh = uwp_estimate_grid_height( el, depth );
        if (gh > best) best = gh;
    }
    else if (el->children_coll)
    {
        double ph = uwp_estimate_panel_children_height( el, depth );
        if (ph > best) best = ph;
    }
    if ((el->kind == UWP_KIND_BUTTON || el->kind == UWP_KIND_TOGGLE_BUTTON) &&
        best < 36.0 * g_layout_scale)
        best = 36.0 * g_layout_scale;
    if (el->max_height > 0.0 && !isnan( el->max_height ) && best > el->max_height)
        best = el->max_height;
    if (best > 0.0)
        best += uwp_clamp_top_margin( el->margin_t ) + max( 0.0, el->margin_b );
    return best;
}

static BOOL g_auto_h_trunc = FALSE;

double uwp_estimate_auto_height( struct uwp_element *el, int depth )
{
    double res;
    BOOL saved_trunc;
    if (!el || el->visibility != 0) return 0.0;
    if (depth > 24) { g_auto_h_trunc = TRUE; return 0.0; }
    if (el->auto_h_gen == g_layout_gen)
        return el->cached_auto_h;
    saved_trunc = g_auto_h_trunc;
    g_auto_h_trunc = FALSE;
    res = uwp_estimate_auto_height_uncached( el, depth );
    if (!g_auto_h_trunc)
    {
        el->cached_auto_h = res;
        el->auto_h_gen = g_layout_gen;
    }
    g_auto_h_trunc = saved_trunc || g_auto_h_trunc;
    return res;
}

BOOL uwp_apply_margins_clamped( const struct uwp_element *el, RECT *rc )
{
    int orig_h = rc->bottom - rc->top;
    int mt = (int)el->margin_t;
    int mb = (int)el->margin_b;
    BOOL clamped = FALSE;

    if (mt > (int)(180.0 * g_layout_scale))
    {
        mt = (int)(44.0 * g_layout_scale);
        clamped = TRUE;
    }
    else if (orig_h >= 200 && mt > 200 && mt + mb >= orig_h)
    {
        mt = orig_h / 3;
        clamped = TRUE;
    }
    rc->left   += (int)el->margin_l;
    rc->top    += mt;
    rc->right  -= (int)el->margin_r;
    rc->bottom -= mb;
    if (rc->right < rc->left) rc->right = rc->left;
    if (rc->bottom < rc->top) rc->bottom = rc->top;
    return clamped;
}

int uwp_nav_effective_display_mode( const struct uwp_element *nav, int avail_w )
{
    double scale, w_dip;
    int pmode;
    double compact_th, expanded_th;
    BOOL is_open;
    if (!nav) return 1;
    pmode = nav->nav ? nav->nav->nav_pane_display_mode : 0;
    compact_th = nav->nav ? nav->nav->nav_compact_threshold : 641.0;
    expanded_th = nav->nav ? nav->nav->nav_expanded_threshold : 1008.0;
    is_open = uwp_elem_nav_is_pane_open( nav );
    switch (pmode)
    {
    case 4: /* LeftMinimal */
    case 2: /* Top */
        return 0; /* Minimal (no left rail when closed) */
    case 3: /* LeftCompact */
        return 1; /* Compact */
    case 1: /* Left */
        scale = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0f;
        w_dip = (double)avail_w / scale;
        return (w_dip >= expanded_th) ? 2 : 1;
    default: /* 0 = Auto */
        if (avail_w <= 0)
            return (nav->nav && nav->nav->nav_display_mode_set) ? nav->nav->nav_display_mode : 1;
        scale = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0f;
        w_dip = (double)avail_w / scale;
        if (w_dip < compact_th) return 0;
        if (w_dip < expanded_th) return 1;
        return is_open ? 2 : 1;
    }
}

BOOL uwp_nav_is_overlay_open( const struct uwp_element *nav )
{
    if (!nav || !uwp_is_nav_view( nav ) || !uwp_elem_nav_is_pane_open( nav )) return FALSE;
    return uwp_nav_effective_display_mode( nav, nav->bounds.right - nav->bounds.left ) != 2;
}

void uwp_clear_bounds_tree( struct uwp_element *el )
{
    if (!el) return;
    el->has_bounds = FALSE;
    SetRectEmpty( &el->bounds );
    if (el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            if (ch && ch != el && ch->parent == el) uwp_clear_bounds_tree( ch );
        }
    }
    if (el->template_root && el->template_root != el && el->template_root->parent == el)
        uwp_clear_bounds_tree( el->template_root );
    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el && ch->parent == el) uwp_clear_bounds_tree( ch );
    }
}

struct uwp_element *uwp_visual_content_child( const struct uwp_element *el )
{
    if (!el) return NULL;
    if (el->template_root && el->template_root != el &&
        !uwp_is_combobox( el ) && !uwp_is_expander( el ) && !uwp_is_nav_view( el ) &&
        !uwp_is_tabview( el ) && !uwp_is_toggle_switch( el ))
        return el->template_root;
    return el->content ? uwp_elem_from_any( el->content ) : NULL;
}

static double uwp_measure_text_natural_width( const struct uwp_element *el )
{
    WCHAR rich_buf[2048];
    const WCHAR *txt = uwp_elem_text( el );
    double raw_fs = (el->font_size > 0.0 ? el->font_size : 14.0);
    int eff_fw = el->font_weight;
    BOOL is_sec_hdr = FALSE;
    const struct uwp_element *anc;
    int hop;
    double fs, cw_factor;
    size_t len = 0;

    for (anc = el->parent, hop = 0; anc && hop < 3; anc = anc->parent, hop++)
    {
        if (anc->kind == UWP_KIND_BUTTON || anc->kind == UWP_KIND_TOGGLE_BUTTON || anc->kind == UWP_KIND_CONTENT_CONTROL)
        {
            if (!el->has_font_size && anc->has_font_size && anc->font_size > 0.0)
                raw_fs = anc->font_size;
            if (eff_fw <= 0 && anc->font_weight > 0)
                eff_fw = anc->font_weight;
            if (anc->kind == UWP_KIND_BUTTON && !anc->has_bg && !anc->bg_brush && !anc->has_border &&
                !anc->is_accent_style && anc->h_align != 1 &&
                (raw_fs >= 18.0 || eff_fw >= FW_SEMIBOLD))
                is_sec_hdr = TRUE;
            break;
        }
    }
    if (!is_sec_hdr && raw_fs >= 18.0 && eff_fw >= FW_SEMIBOLD)
        is_sec_hdr = TRUE;
    if (is_sec_hdr)
    {
        if (raw_fs < 18.0) raw_fs = 18.0;
        if (eff_fw < FW_SEMIBOLD) eff_fw = FW_SEMIBOLD;
    }
    cw_factor = (eff_fw >= FW_SEMIBOLD) ? 0.66 : 0.60;
    if (!txt[0] && el->inlines_coll && uwp_flatten_inlines_text( el, rich_buf, ARRAY_SIZE(rich_buf) ) > 0)
    {
        struct uwp_vec_view *iv = CONTAINING_RECORD( el->inlines_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int ik;
        txt = rich_buf;
        for (ik = 0; iv && ik < iv->count; ik++)
        {
            struct uwp_element *inl = uwp_elem_from_any( iv->items[ik] );
            if (inl && inl->has_font_size && inl->font_size > raw_fs)
                raw_fs = inl->font_size;
        }
    }
    fs = raw_fs * g_layout_scale;
    {
        const WCHAR *p = txt;
        size_t cur = 0;
        while (*p)
        {
            if (*p == '\n' || *p == '\r')
            {
                if (cur > len) len = cur;
                cur = 0;
            }
            else
                cur++;
            p++;
        }
        if (cur > len) len = cur;
    }
    return (len > 0) ? ((double)len * fs * cw_factor + (is_sec_hdr ? 44.0 : 20.0)) : 0.0;
}

static double uwp_measure_button_natural_width( const struct uwp_element *el, int depth )
{
    double best = 0.0;
    struct uwp_element *ch = uwp_visual_content_child( el );

    if (ch && ch != el)
    {
        double cw = uwp_measure_natural_width( ch, depth + 1 );
        if (cw > 0.0)
            best = cw + ((ch == el->template_root) ? 0.0 : (el->padding_l + el->padding_r + 16.0));
    }
    if (best <= 0.0 && el->media && el->media->img_w > 0 && el->media->img_h > 0)
    {
        double th = (el->height > 0.0 && !isnan( el->height )) ? el->height : min( 160.0 * g_layout_scale, (double)el->media->img_h );
        best = max( 120.0 * g_layout_scale, min( 320.0 * g_layout_scale, th * (double)el->media->img_w / (double)el->media->img_h ) );
    }
    if (best <= 0.0)
    {
        double fs = (el->font_size > 0.0 ? el->font_size : 14.0) * g_layout_scale;
        size_t len = wcslen( uwp_elem_text( el ) );
        if (uwp_is_hyperlink_button( el ))
            best = max( 40.0 * g_layout_scale, (double)len * fs * 0.54 + el->padding_l + el->padding_r + 8.0 );
        else
            best = max( 80.0 * g_layout_scale, (double)len * fs * 0.64 + 32.0 + el->padding_l + el->padding_r );
    }
    return best;
}

static double uwp_measure_stack_natural_width( const struct uwp_element *el, int depth )
{
    struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    unsigned int k, vis = 0;
    double acc = 0.0;

    for (k = 0; k < children->count; k++)
    {
        struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
        double cw;
        if (!ch || ch == el || ch->visibility != 0) continue;
        cw = uwp_measure_natural_width( ch, depth + 1 );
        if (cw > 0.0)
        {
            cw += max( 0.0, ch->margin_l ) + max( 0.0, ch->margin_r );
            if (el->orientation == 1) acc += cw;
            else if (cw > acc) acc = cw;
            vis++;
        }
    }
    if (el->orientation == 1 && vis > 0 && el->spacing > 0.0)
    {
        struct uwp_element *ch0 = (children->count > 0) ? uwp_elem_from_any( children->items[0] ) : NULL;
        unsigned int gaps = (vis > 1) ? (vis - 1) : 0;
        if (ch0 && ch0 != el && ch0->visibility != 0)
            gaps++;
        acc += (double)gaps * el->spacing;
    }
    return acc;
}

static double uwp_measure_grid_natural_width( const struct uwp_element *el, int depth )
{
    struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
    unsigned int k, vis = 0;
    double best = 0.0;
    BOOL sum_horiz = (el->class_flags & (UWP_CF_LISTBOX | UWP_CF_ITEMS_CONTROL | UWP_CF_RADIO_BUTTON)) != 0;

    if (el->kind == UWP_KIND_GRID && el->col_defs_coll && !sum_horiz)
    {
        struct uwp_vec_view *cols = CONTAINING_RECORD( el->col_defs_coll, struct uwp_vec_view, IInspectable_iface );
        int ncols = (cols && cols->count > 0) ? min( (int)cols->count, 30 ) : 1;
        double col_w[32] = {0};
        double col_sp = (el->style_anim && el->style_anim->grid_col_spacing > 0.0)
            ? el->style_anim->grid_col_spacing * g_layout_scale : 0.0;
        int c, vis_cols = 0;
        for (c = 0; c < ncols; c++)
        {
            struct uwp_element *cd = (cols && (unsigned)c < cols->count) ? uwp_elem_from_any( cols->items[c] ) : NULL;
            if (cd && cd->grid_len_type == 1 && cd->grid_len_val > 0.0)
                col_w[c] = cd->grid_len_val;
        }
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            double cw;
            int cc;
            if (!ch || ch == el || ch->visibility != 0 || (ch->class_flags & UWP_CF_TEMPLATE) || ch->grid_col_span > 1)
                continue;
            cc = (ch->grid_col >= 0 && ch->grid_col < ncols) ? ch->grid_col : 0;
            cw = uwp_measure_natural_width( ch, depth + 1 );
            if (cw > 0.0) cw += max( 0.0, ch->margin_l ) + max( 0.0, ch->margin_r );
            if (cw > col_w[cc]) col_w[cc] = cw;
        }
        for (c = 0; c < ncols; c++)
        {
            if (col_w[c] > 0.0) { best += col_w[c]; vis_cols++; }
        }
        if (vis_cols > 1 && col_sp > 0.0)
            best += (double)(vis_cols - 1) * col_sp;
    }
    else
    {
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            double cw = (ch && ch != el && !(ch->class_flags & UWP_CF_TEMPLATE)) ? uwp_measure_natural_width( ch, depth + 1 ) : 0.0;
            if (cw > 0.0)
            {
                cw += max( 0.0, ch->margin_l ) + max( 0.0, ch->margin_r );
                if (sum_horiz)
                {
                    best += cw + (vis > 0 ? 12.0 : 0.0);
                    vis++;
                }
                else if (cw > best) best = cw;
            }
        }
    }
    if (el->padding_l > 0.0) best += el->padding_l;
    if (el->padding_r > 0.0) best += el->padding_r;
    return best;
}

static double uwp_measure_natural_width_uncached( const struct uwp_element *el, int depth )
{
    double best = 0.0;
    int i;
    (void)i;
    if (!el || depth > 10 || el->visibility != 0) return 0.0;
    if (el->kind == UWP_KIND_STYLE || el->kind == UWP_KIND_BRUSH ||
        el->kind == UWP_KIND_FLYOUT || el->kind == UWP_KIND_POPUP || el->kind == UWP_KIND_RESOURCE_DICT ||
        el->kind == UWP_KIND_COLOR || el->kind == UWP_KIND_ACCELERATOR || el->kind == UWP_KIND_XAML_COMMAND)
        return 0.0;
    if (el->kind == UWP_KIND_DEFERRED && !el->content && !el->children_coll)
        return 0.0;
    if (el->kind == UWP_KIND_DEFERRED && el->content)
    {
        struct uwp_element *de = uwp_elem_from_any( el->content );
        if (de && de != el) return uwp_measure_natural_width( de, depth + 1 );
    }
    if (el->width > 0.0 && !isnan( el->width ))
        best = el->width;
    else if (el->kind == UWP_KIND_TEXT_BLOCK)
        best = uwp_measure_text_natural_width( el );
    else if (uwp_is_toggle_switch( el ))
        best = 44.0 * g_layout_scale;
    else if ((el->class_flags2 & UWP_CF2_TABVIEW_ANY_SUB) &&
             !(el->class_flags2 & UWP_CF2_TABVIEW_ITEM_SUB) &&
             !(el->class_flags2 & UWP_CF2_TABVIEW_LISTVIEW_SUB))
    {
        IInspectable *items[64];
        int n = uwp_tabview_get_items( (struct uwp_element *)el, items, (int)ARRAY_SIZE(items) ), k;
        for (k = 0; k < n; k++) IInspectable_Release( items[k] );
        best = (n > 0 ? n * 220 + 44 : 88) * (double)g_layout_scale;
    }
    else if (el->kind == UWP_KIND_BUTTON || el->kind == UWP_KIND_TOGGLE_BUTTON)
        best = uwp_measure_button_natural_width( el, depth );
    else if (uwp_is_combobox( el ))
        best = 160.0 * g_layout_scale;
    else if (uwp_is_calendar_date_picker( el ))
        best = 200.0 * g_layout_scale;
    else if (el->kind == UWP_KIND_IMAGE)
    {
        if (el->media && el->media->img_w > 0) best = (double)el->media->img_w;
    }
    else if (el->kind == UWP_KIND_STACK_PANEL && el->children_coll)
        best = uwp_measure_stack_natural_width( el, depth );
    else if ((el->kind == UWP_KIND_BORDER || el->kind == UWP_KIND_CONTENT_CONTROL || el->kind == UWP_KIND_USER_CONTROL) &&
             !(el->class_flags & UWP_CF_RADIO_BUTTON))
    {
        struct uwp_element *ch = uwp_visual_content_child( el );
        if (ch && ch != el)
        {
            double cw = uwp_measure_natural_width( ch, depth + 1 );
            if (cw > 0.0)
                best = cw + ((ch == el->template_root) ? 0.0 : (el->padding_l + el->padding_r));
        }
        if (best <= 0.0 && uwp_has_text( el ))
        {
            double fs = (el->font_size > 0.0 ? el->font_size : 14.0) * g_layout_scale;
            best = (double)wcslen( uwp_elem_text( el ) ) * fs * 0.56 + 24.0 + el->padding_l + el->padding_r;
        }
        if (best <= 0.0 && el->content && !uwp_elem_from_any( el->content ))
        {
            /* Content is a hosted native control (no mirrored element, e.g. a
             * XAML Islands TabView).  Reserve a neutral strip width so the
             * host can lay its own children out inside the presenter cell. */
            best = 320.0 * g_layout_scale;
        }
    }
    else if (el->kind == UWP_KIND_WRAP_PANEL && el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k, vis = 0;
        double acc = 0.0;
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            double cw;
            if (!ch || ch == el || ch->visibility != 0 || ch->kind == UWP_KIND_DEFERRED) continue;
            cw = uwp_measure_natural_width( ch, depth + 1 );
            if (cw > 0.0)
            {
                acc += cw + max( 0.0, ch->margin_l ) + max( 0.0, ch->margin_r );
                vis++;
            }
        }
        if (vis > 1 && el->spacing > 0.0) acc += (double)(vis - 1) * el->spacing;
        best = acc;
    }
    else if ((el->kind == UWP_KIND_GRID || el->kind == UWP_KIND_GENERIC || (el->class_flags & UWP_CF_RADIO_BUTTON)) && el->children_coll)
        best = uwp_measure_grid_natural_width( el, depth );
    else if (uwp_is_font_icon( el ))
    {
        double fs = (el->has_font_size ? el->font_size : 16.0) * g_layout_scale;
        best = max( 20.0 * g_layout_scale, fs + 8.0 );
    }
    else if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el)
            best = uwp_measure_natural_width( ch, depth + 1 );
    }
    else if (el->template_root && el->template_root != el)
    {
        best = uwp_measure_natural_width( el->template_root, depth + 1 );
    }
    if (best <= 0.0 && el->content && !uwp_elem_from_any( el->content ) &&
        el->width <= 0.0)
    {
        /* Content is a hosted native control (no mirrored element, e.g. a
         * XAML Islands TabView).  Reserve a neutral strip width so the host
         * can lay its own children out inside the presenter cell. */
        best = 320.0 * g_layout_scale;
    }
    if (best <= 0.0 && el->named_cnt > 0)
    {
        /* Control-as-root XAML (custom controls like TabRowControl): the XBF
         * attaches the root visual tree as named children, not children_coll.
         * Measure from the named root so presenters hosting the control get a
         * non-zero natural width. */
        for (i = 0; i < el->named_cnt; i++)
        {
            struct uwp_element *ne = el->named_elems[i];
            double nw;
            if (!ne || ne->visibility != 0 || (ne->parent && ne->parent != el)) continue;
            nw = uwp_measure_natural_width( ne, depth + 1 );
            if (nw > best) best = nw;
        }
    }
    if (el->min_width > 0.0 && !isnan( el->min_width ) && best < el->min_width)
        best = el->min_width;
    if (el->max_width > 0.0 && !isnan( el->max_width ) && best > el->max_width)
        best = el->max_width;
    if ((el->name_flags & (UWP_NF_CONTENT_ROOT | UWP_NF_TAB_ROW)) ||
        uwp_wstr_equal( el->class_name, L"TerminalApp.TabRowControl" ))
        {
            int q;
            TRACE( "natw %s (%s) best=%g content=%p tpl=%p kids=%p depth=%d\n",
                   debugstr_w(el->class_name), debugstr_w(el->name), best,
                   (void *)el->content, (void *)el->template_root, (void *)el->children_coll, depth );
            for (q = 0; q < el->named_cnt; q++)
                if (el->named_elems[q])
                    TRACE( "natw-child %d: %s (%s) parent=%p\n", q, debugstr_w(el->named_elems[q]->class_name),
                           debugstr_w(el->named_elems[q]->name), (void *)el->named_elems[q]->parent );
        }
    return best;
}

static BOOL g_nat_w_trunc = FALSE;

double uwp_measure_natural_width( const struct uwp_element *el, int depth )
{
    struct uwp_element *mel = (struct uwp_element *)el;
    double res;
    BOOL saved_trunc;
    if (!el || el->visibility != 0) return 0.0;
    if (depth > 10) { g_nat_w_trunc = TRUE; return 0.0; }
    if (mel->nat_w_gen == g_layout_gen)
        return mel->cached_nat_w;
    saved_trunc = g_nat_w_trunc;
    g_nat_w_trunc = FALSE;
    res = uwp_measure_natural_width_uncached( el, depth );
    if (!g_nat_w_trunc)
    {
        mel->cached_nat_w = res;
        mel->nat_w_gen = g_layout_gen;
    }
    g_nat_w_trunc = saved_trunc || g_nat_w_trunc;
    return res;
}

BOOL uwp_is_horiz_listview( const struct uwp_element *el )
{
    if (!el) return FALSE;
    if ((el->class_flags & (UWP_CF_GRIDVIEW | UWP_CF_HAS_ITEM)) == UWP_CF_GRIDVIEW)
        return TRUE;
    if ((el->class_flags & (UWP_CF_LISTVIEW | UWP_CF_HAS_ITEM)) == UWP_CF_LISTVIEW)
    {
        if (el->orientation == 1) return TRUE;
        if (el->item_template) return FALSE;
        if (el->children_coll)
        {
            struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
            unsigned int k;
            for (k = 0; v && k < v->count; k++)
            {
                struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
                if (!ch || ch->visibility != 0 || (ch->class_flags & UWP_CF_TEMPLATE)) continue;
                if (ch->kind == UWP_KIND_USER_CONTROL)
                    return FALSE;
                break;
            }
        }
        return TRUE;
    }
    return FALSE;
}

BOOL uwp_horiz_listview_is_card_strip( const struct uwp_element *el )
{
    if (!el) return FALSE;
    if (el->class_flags & UWP_CF_GRIDVIEW) return TRUE;
    if (el->items_source) return TRUE;
    if (el->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; v && k < v->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
            if (!ch || ch->visibility != 0) continue;
            if (ch->kind == UWP_KIND_IMAGE) return TRUE;
        }
    }
    return FALSE;
}

BOOL uwp_has_horiz_listview_child( const struct uwp_element *el, int depth )
{
    if (!el || depth > 2 || el->visibility != 0) return FALSE;
    if (uwp_is_horiz_listview( el ) && uwp_horiz_listview_is_card_strip( el ))
        return TRUE;
    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el && uwp_has_horiz_listview_child( ch, depth + 1 )) return TRUE;
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; v && k < v->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
            if (ch && ch != el && uwp_has_horiz_listview_child( ch, depth + 1 )) return TRUE;
        }
    }
    return FALSE;
}

static double uwp_measure_natural_height_uncached( const struct uwp_element *el, int avail_w, int depth )
{
    double best = 0.0;
    if (!el || depth > 28 || el->visibility != 0) return 0.0;
    if (el->kind == UWP_KIND_STYLE || el->kind == UWP_KIND_BRUSH ||
        el->kind == UWP_KIND_FLYOUT || el->kind == UWP_KIND_POPUP || el->kind == UWP_KIND_RESOURCE_DICT ||
        el->kind == UWP_KIND_COLOR || el->kind == UWP_KIND_ACCELERATOR || el->kind == UWP_KIND_XAML_COMMAND ||
        (el->class_flags & UWP_CF_TEMPLATE) != 0)
        return 0.0;
    if (el->kind == UWP_KIND_DEFERRED && !el->content && !el->children_coll)
        return 0.0;
    if (el->kind == UWP_KIND_DEFERRED && el->content)
    {
        struct uwp_element *de = uwp_elem_from_any( el->content );
        if (de && de != el) return uwp_measure_natural_height( de, avail_w, depth + 1 );
    }
    if ((el->class_flags2 & UWP_CF2_TABVIEW_ANY_SUB) &&
        !(el->class_flags2 & UWP_CF2_TABVIEW_ITEM_SUB) &&
        !(el->class_flags2 & UWP_CF2_TABVIEW_LISTVIEW_SUB))
    {
        double nh = 40.0 * g_layout_scale;
        if (el->children_coll && depth < 28)
        {
            struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
            unsigned int k;
            for (k = 0; k < v->count; k++)
            {
                struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
                double ch_h;
                if (!ch || ch == el || ch->visibility != 0) continue;
                ch_h = uwp_measure_natural_height( ch, avail_w, depth + 1 );
                if (ch_h + 40.0 * g_layout_scale > nh) nh = ch_h + 40.0 * g_layout_scale;
            }
        }
        return nh;
    }
    if (!el->template_inflated && !el->content && !el->children_coll)
        uwp_inflate_control_template( (struct uwp_element *)el );
    if (el->items_source && !uwp_is_combobox( el ) && !uwp_panel_has_concrete_child( (struct uwp_element *)el ))
        uwp_items_ctrl_materialize_source( (struct uwp_element *)el, el->items_source );
    if (avail_w >= 480 && uwp_has_horiz_listview_child( el, 0 ))
        return 148.0 * g_layout_scale;
    if (el->height > 0.0 && !isnan( el->height ))
        return el->height;
    if (uwp_is_horiz_listview( el ) && !uwp_horiz_listview_is_card_strip( el ) && el->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k, vis_cnt = 0;
        double max_h = 0.0;
        for (k = 0; v && k < v->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
            if (ch && ch->visibility == 0 && !(ch->class_flags & UWP_CF_TEMPLATE)) vis_cnt++;
        }
        if (vis_cnt > 0)
        {
            int cw = max( 64, avail_w / (int)vis_cnt );
            for (k = 0; v && k < v->count; k++)
            {
                struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
                double ch_h;
                if (!ch || ch->visibility != 0 || (ch->class_flags & UWP_CF_TEMPLATE)) continue;
                ch_h = uwp_measure_natural_height_uncached( ch, cw, depth + 1 );
                if (ch_h > max_h) max_h = ch_h;
            }
            return max( 36.0 * g_layout_scale, max_h + 8.0 * g_layout_scale );
        }
    }
    if ((el->class_flags & UWP_CF_CONSTRAINED_BOX) && avail_w > 0 && avail_w <= 320)
        return (double)avail_w;
    if (uwp_is_items_repeater( el ) &&
        !(el->name_flags & (UWP_NF_MENUITEMS_SUB | UWP_NF_FOOTER_MENUITEMS_SUB)))
    {
        if (!el->children_coll && avail_w >= 400)
        {
            if (uwp_loaded_needs_fire( el ))
                uwp_fire_loaded_tree( (struct uwp_element *)el );
            uwp_invoke_winui_measure_arrange( (struct uwp_element *)el, avail_w, 204 );
        }
        if (el->children_coll && avail_w >= 400)
        {
            struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
            unsigned int k, vis_cnt = 0;
            struct uwp_element *ch0 = NULL;
            for (k = 0; k < children->count; k++)
            {
                struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
                if (ch && ch->visibility == 0)
                {
                    if (!ch0) ch0 = ch;
                    vis_cnt++;
                }
            }
            if (vis_cnt > 0)
            {
                int cols = max( 1, (avail_w - 12) / 270 );
                int rows_cnt = ((int)vis_cnt + cols - 1) / cols;
                int row_h = 124;
                int pad = 12;
                if (!el->items_source && ch0)
                {
                    double mh = uwp_measure_natural_height_uncached( ch0, max( 120, avail_w / cols ), depth + 1 );
                    row_h = max( 36, min( 124, (int)(mh + 8.0 * g_layout_scale + 0.5) ) );
                    pad = 4;
                }
                return (double)(pad * 2 + rows_cnt * row_h + max( 0, rows_cnt - 1 ) * pad) * g_layout_scale;
            }
        }
        return 0.0;
    }
    if (el->kind == UWP_KIND_TEXT_BLOCK)
    {
        double fs = (el->font_size > 0.0 ? el->font_size : 14.0) * g_layout_scale;
        double line_h = max( 20.0 * g_layout_scale, fs * 1.45 );
        int lines = 1;
        WCHAR rich_buf[2048];
        const WCHAR *txt = uwp_elem_text( el );
        if (!txt[0] && el->inlines_coll && uwp_flatten_inlines_text( el, rich_buf, ARRAY_SIZE(rich_buf) ) > 0)
            txt = rich_buf;
        if (txt[0])
        {
            const WCHAR *p;
            int nl_lines = 1;
            for (p = txt; *p; p++) if (*p == L'\n') nl_lines++;
            lines = nl_lines;
            if ((el->text_wrapping >= 2 || nl_lines > 1 || wcslen( txt ) > 64) && avail_w > 32)
            {
                double max_w = (double)avail_w - 16.0;
                if (el->max_width > 0.0 && el->max_width < max_w) max_w = el->max_width;
                if (max_w > 32.0)
                {
                    int total_wrapped = 0;
                    const WCHAR *seg = txt;
                    while (*seg)
                    {
                        const WCHAR *nl = uwp_wstr_chr( seg, L'\n' );
                        size_t slen = nl ? (size_t)(nl - seg) : wcslen( seg );
                        if (slen > 0 && slen * fs * 0.58 > max_w)
                            total_wrapped += (int)ceil( ((double)slen * fs * 0.58) / max_w );
                        else
                            total_wrapped += 1;
                        if (!nl) break;
                        seg = nl + 1;
                    }
                    if (total_wrapped > lines) lines = total_wrapped;
                }
            }
        }
        if (el->max_lines > 0 && lines > el->max_lines)
            lines = el->max_lines;
        if (lines > 120) lines = 120;
        best = line_h * lines + 4.0;
    }
    else if (uwp_is_toggle_switch( el ))
    {
        best = 24.0 * g_layout_scale;
    }
    else if (el->kind == UWP_KIND_BUTTON || el->kind == UWP_KIND_TOGGLE_BUTTON)
    {
        if (el->media && el->media->img_w > 0 && el->media->img_h > 0)
        {
            double aw = (avail_w > 0) ? (double)avail_w : 240.0 * g_layout_scale;
            best = min( 180.0 * g_layout_scale, max( 96.0 * g_layout_scale, aw * (double)el->media->img_h / (double)el->media->img_w ) );
        }
        else if (uwp_elem_image_src( el )[0])
        {
            best = 140.0 * g_layout_scale;
        }
        else
        {
            struct uwp_element *ch = uwp_visual_content_child( el );
            if (ch && ch != el)
            {
                double ch_h = uwp_measure_natural_height( ch, avail_w, depth + 1 );
                if (ch_h > 0.0)
                    best = ch_h + ((ch == el->template_root) ? 0.0 : (max( 0.0, el->padding_t ) + max( 0.0, el->padding_b )));
            }
        }
        if (best <= 0.0)
        {
            double pad_v = max( 0.0, el->padding_t ) + max( 0.0, el->padding_b );
            double fs = (el->font_size > 0.0 ? el->font_size : 14.0) * g_layout_scale;
            if (uwp_is_hyperlink_button( el ))
                best = max( 28.0 * g_layout_scale, fs * 1.4 + pad_v + 2.0 * g_layout_scale );
            else
                best = max( 38.0 * g_layout_scale, fs * 1.4 + pad_v + 12.0 * g_layout_scale );
        }
    }
    else if (uwp_is_combobox( el ))
    {
        best = 36.0 * g_layout_scale;
    }
    else if (uwp_is_calendar_date_picker( el ))
    {
        BOOL has_hdr = (el->nav && el->nav->cdp_header[0]);
        best = (has_hdr ? 58.0 : 36.0) * g_layout_scale;
    }
    else if (uwp_is_expander( el ))
    {
        double hdr_h = 64.0 * g_layout_scale;
        if (el->pane)
        {
            struct uwp_element *he = uwp_elem_from_any( el->pane );
            double mh = (he && he != el) ? uwp_measure_natural_height( he, max( 120, avail_w - 64 ), depth + 1 ) : 0.0;
            if (mh + 20.0 * g_layout_scale > hdr_h) hdr_h = mh + 20.0 * g_layout_scale;
        }
        best = hdr_h;
        if (el->is_open && el->content)
        {
            struct uwp_element *be = uwp_elem_from_any( el->content );
            double bh = (be && be != el) ? uwp_measure_natural_height( be, max( 120, avail_w - 32 ), depth + 1 ) : 0.0;
            if (bh <= 0.0) bh = 80.0 * g_layout_scale;
            best += bh + 20.0 * g_layout_scale;
        }
    }
    else if (el->kind == UWP_KIND_IMAGE)
    {
        if (el->media && el->media->img_h > 0) best = (double)el->media->img_h;
    }
    else if ((el->kind == UWP_KIND_STACK_PANEL ||
              (el->kind == UWP_KIND_GENERIC && (el->class_flags2 & UWP_CF2_PANEL_SUB)) ||
              ((el->class_flags & UWP_CF_RADIO_BUTTON) && el->kind != UWP_KIND_TOGGLE_BUTTON)) && el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k, vis = 0;
        double acc = 0.0;
        int inner_w = avail_w;
        if (el->width > 0.0 && !isnan( el->width ) && (int)el->width < inner_w)
            inner_w = (int)el->width;
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            double ch_h;
            if (!ch || ch == el || ch->visibility != 0 || ch->kind == UWP_KIND_DEFERRED ||
                ch->kind == UWP_KIND_ACCELERATOR || ch->kind == UWP_KIND_XAML_COMMAND ||
                uwp_is_teaching_tip( ch ) || uwp_is_zero_layout_anchor( ch ))
                continue;
            ch_h = uwp_measure_natural_height( ch, inner_w, depth + 1 );
            if (ch_h <= 0.0)
                ch_h = uwp_estimate_auto_height( ch, depth + 1 );
            if (ch_h <= 0.0) continue;
            ch_h += uwp_clamp_top_margin( ch->margin_t ) + max( 0.0, ch->margin_b );
            if (el->orientation == 1)
            {
                if (ch_h > acc) acc = ch_h;
            }
            else
            {
                acc += ch_h;
            }
            vis++;
        }
        if (el->orientation == 0 && vis > 1 && el->spacing > 0.0)
            acc += (double)(vis - 1) * el->spacing;
        best = acc;
    }
    else if (el->kind == UWP_KIND_WRAP_PANEL && el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        double cur_x = 0.0, row_h = 0.0, total_h = 0.0;
        double lim_w = (avail_w > 0) ? (double)avail_w : 600.0;
        double sp = (el->spacing > 0.0) ? el->spacing : 4.0;
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            double cw, ch_h;
            if (!ch || ch == el || ch->visibility != 0 || ch->kind == UWP_KIND_DEFERRED) continue;
            cw = uwp_measure_natural_width( ch, depth + 1 );
            if (cw <= 0.0) cw = 80.0;
            cw += max( 0.0, ch->margin_l ) + max( 0.0, ch->margin_r );
            ch_h = uwp_measure_natural_height( ch, (int)cw, depth + 1 );
            if (ch_h <= 0.0) ch_h = 32.0;
            ch_h += max( 0.0, ch->margin_t ) + max( 0.0, ch->margin_b );
            if (cur_x > 0.0 && cur_x + cw > lim_w)
            {
                total_h += row_h + sp;
                cur_x = 0.0;
                row_h = 0.0;
            }
            cur_x += cw + sp;
            if (ch_h > row_h) row_h = ch_h;
        }
        total_h += row_h;
        best = total_h;
    }
    else if (el->kind == UWP_KIND_GRID && el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        struct uwp_vec_view *rows = el->row_defs_coll ? CONTAINING_RECORD( el->row_defs_coll, struct uwp_vec_view, IInspectable_iface ) : NULL;
        int nrows = (rows && rows->count > 0) ? min( (int)rows->count, 30 ) : 1;
        double row_h[32] = {0};
        BOOL row_vis[32] = {0};
        double max_span_h = 0.0;
        unsigned int k;
        int r;
        if (rows)
        {
            for (r = 0; r < nrows; r++)
            {
                struct uwp_element *rd = uwp_elem_from_any( rows->items[r] );
                if (rd && rd->grid_len_type == 1 && rd->grid_len_val > 0.0)
                    row_h[r] = rd->grid_len_val;
            }
        }
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            struct uwp_element *rd;
            double ch_h;
            int cr;
            if (!ch || ch == el || ch->visibility != 0 || ch->kind == UWP_KIND_DEFERRED ||
                ch->kind == UWP_KIND_STYLE || ch->kind == UWP_KIND_BRUSH ||
                ch->kind == UWP_KIND_FLYOUT || ch->kind == UWP_KIND_POPUP ||
                ch->kind == UWP_KIND_ACCELERATOR || ch->kind == UWP_KIND_XAML_COMMAND)
                continue;
            cr = (ch->grid_row >= 0 && ch->grid_row < nrows) ? ch->grid_row : 0;
            rd = (rows && (unsigned)cr < rows->count) ? uwp_elem_from_any( rows->items[cr] ) : NULL;
            ch_h = uwp_measure_natural_height( ch, avail_w, depth + 1 );
            if (ch_h > 0.0)
                ch_h += uwp_clamp_top_margin( ch->margin_t ) + max( 0.0, ch->margin_b );
            if (rd && rd->grid_len_type == 0)
            {
                double est_h = uwp_estimate_auto_height( ch, depth + 1 );
                if (est_h > ch_h) ch_h = est_h;
            }
            if (ch_h > 0.0) row_vis[cr] = TRUE;
            if (ch->grid_row_span > 1 && nrows > 1)
            {
                if (ch_h > max_span_h) max_span_h = ch_h;
                continue;
            }
            if (ch_h > row_h[cr]) row_h[cr] = ch_h;
        }
        for (r = 0; r < nrows; r++)
        {
            struct uwp_element *rd = (rows && (unsigned)r < rows->count) ? uwp_elem_from_any( rows->items[r] ) : NULL;
            if (rd && rd->grid_len_type == 0 && row_vis[r] && row_h[r] > 0.0 && row_h[r] < 24.0 * g_layout_scale)
                row_h[r] = 24.0 * g_layout_scale;
            if (rd && rd->max_height > 0.0 && row_h[r] > rd->max_height) row_h[r] = rd->max_height;
            if (rd && rd->min_height > 0.0 && row_h[r] < rd->min_height) row_h[r] = rd->min_height;
            best += row_h[r];
        }
        if (max_span_h > best) best = max_span_h;
        {
            double row_sp = (el->style_anim && el->style_anim->grid_row_spacing > 0.0)
                ? el->style_anim->grid_row_spacing * g_layout_scale : 0.0;
            int vis_rows = 0;
            for (r = 0; r < nrows; r++)
                if (row_h[r] > 0.0) vis_rows++;
            if (vis_rows > 1 && row_sp > 0.0)
                best += (double)(vis_rows - 1) * row_sp;
        }
        best += max( 0.0, el->padding_t ) + max( 0.0, el->padding_b );
    }
    else if (el->content || el->template_root || el->children_coll)
    {
        struct uwp_element *ch = uwp_visual_content_child( el );
        if (ch && ch != el)
        {
            double ch_h = uwp_measure_natural_height( ch, avail_w, depth + 1 );
            if (ch_h > 0.0)
                best = ch_h + ((ch == el->template_root) ? 0.0 : (el->padding_t + el->padding_b));
        }
        if (best <= 0.0 && el->children_coll && !uwp_is_autosuggest( el ))
        {
            struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
            unsigned int k, vis = 0;
            BOOL is_vert_list = ((el->class_flags & (UWP_CF_LISTVIEW | UWP_CF_HAS_ITEM)) == UWP_CF_LISTVIEW &&
                                 !uwp_is_horiz_listview( el ));
            double acc = 0.0;
            for (k = 0; k < children->count; k++)
            {
                struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
                double ch_h;
                if (!ch || ch == el || ch->visibility != 0 || ch->kind == UWP_KIND_DEFERRED ||
                    (ch->class_flags & UWP_CF_TEMPLATE)) continue;
                ch_h = uwp_measure_natural_height( ch, avail_w, depth + 1 );
                if (ch_h > 0.0)
                {
                    ch_h += uwp_clamp_top_margin( ch->margin_t ) + max( 0.0, ch->margin_b );
                    if (is_vert_list)
                    {
                        acc += ch_h + (vis > 0 ? 12.0 * g_layout_scale : 0.0);
                        vis++;
                    }
                    else if (ch_h > best) best = ch_h;
                }
            }
            if (is_vert_list && acc > best) best = acc;
            if (best > 0.0) best += el->padding_t + el->padding_b;
        }
    }
    if (el->min_height > 0.0 && !isnan( el->min_height ) && best < el->min_height)
        best = el->min_height;
    if (el->max_height > 0.0 && !isnan( el->max_height ) && best > el->max_height)
        best = el->max_height;
    return best;
}

static BOOL g_nat_h_trunc = FALSE;

double uwp_measure_natural_height( const struct uwp_element *el, int avail_w, int depth )
{
    struct uwp_element *mel = (struct uwp_element *)el;
    double res;
    BOOL saved_trunc;
    if (!el || el->visibility != 0) return 0.0;
    if (depth > 28) { g_nat_h_trunc = TRUE; return 0.0; }
    if (mel->nat_h_gen == g_layout_gen && mel->cached_nat_h_avail_w == avail_w)
        return mel->cached_nat_h;
    saved_trunc = g_nat_h_trunc;
    g_nat_h_trunc = FALSE;
    res = uwp_measure_natural_height_uncached( el, avail_w, depth );
    if (!g_nat_h_trunc)
    {
        mel->cached_nat_h = res;
        mel->cached_nat_h_avail_w = avail_w;
        mel->nat_h_gen = g_layout_gen;
    }
    g_nat_h_trunc = saved_trunc || g_nat_h_trunc;
    return res;
}
