/* WinRT Windows.UI.Xaml VisualStateManager, Storyboard, VisualTreeHelper & Static Factories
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
#include "weakreference.h"
#include "uwp_private.h"
WINE_DEFAULT_DEBUG_CHANNEL(xaml);


void uwp_vsm_invalidate_eval_chain( struct uwp_element *el )
{
    int depth = 0;
    while (el && depth++ < 32)
    {
        el->vsm_eval_valid = FALSE;
        if (el->owner_component && el->owner_component != el)
            el->owner_component->vsm_eval_valid = FALSE;
        if (el->parent == el) break;
        el = el->parent;
    }
}

struct uwp_vsm_group *uwp_vsm_add_group( struct uwp_element *el, const WCHAR *name )
{
    struct uwp_vsm_group *g;
    if (!el) return NULL;
    if (el->vsm_group_cnt >= el->vsm_group_cap)
    {
        int ncap = el->vsm_group_cap ? el->vsm_group_cap * 2 : 4;
        struct uwp_vsm_group *ng = realloc( el->vsm_groups, (size_t)ncap * sizeof(*ng) );
        if (!ng) return NULL;
        el->vsm_groups = ng;
        el->vsm_group_cap = ncap;
    }
    g = &el->vsm_groups[el->vsm_group_cnt++];
    memset( g, 0, sizeof(*g) );
    g->active_state_idx = -1;
    if (name && name[0]) lstrcpynW( g->name, name, ARRAY_SIZE(g->name) );
    uwp_vsm_invalidate_eval_chain( el );
    return g;
}

struct uwp_vsm_state *uwp_vsm_add_state( struct uwp_vsm_group *g, const WCHAR *name )
{
    struct uwp_vsm_state *st;
    if (!g) return NULL;
    if (g->state_cnt >= g->state_cap)
    {
        int ncap = g->state_cap ? g->state_cap * 2 : 8;
        struct uwp_vsm_state *ns = realloc( g->states, (size_t)ncap * sizeof(*ns) );
        if (!ns) return NULL;
        g->states = ns;
        g->state_cap = ncap;
    }
    st = &g->states[g->state_cnt++];
    memset( st, 0, sizeof(*st) );
    if (name && name[0]) lstrcpynW( st->name, name, ARRAY_SIZE(st->name) );
    return st;
}

void uwp_vsm_state_add_setter( struct uwp_vsm_state *st, const WCHAR *target, const WCHAR *prop,
                                      const WCHAR *val_str, int vt, double num, BOOL is_res_ref )
{
    struct uwp_vsm_setter *s;
    if (!st || !target || !target[0] || !prop || !prop[0]) return;
    if (st->setter_cnt >= st->setter_cap)
    {
        int ncap = st->setter_cap ? st->setter_cap * 2 : 8;
        struct uwp_vsm_setter *ns = realloc( st->setters, (size_t)ncap * sizeof(*ns) );
        if (!ns) return;
        st->setters = ns;
        st->setter_cap = ncap;
    }
    s = &st->setters[st->setter_cnt++];
    memset( s, 0, sizeof(*s) );
    lstrcpynW( s->target, target, ARRAY_SIZE(s->target) );
    lstrcpynW( s->property, prop, ARRAY_SIZE(s->property) );
    if (val_str && val_str[0]) lstrcpynW( s->val_str, val_str, ARRAY_SIZE(s->val_str) );
    s->vt = vt;
    s->num = num;
    s->is_res_ref = is_res_ref;
}

void vsm_clean_prop_name( const WCHAR *raw, WCHAR *out_prop, size_t max_prop )
{
    const WCHAR *p = raw;
    size_t len;
    if (!out_prop || !max_prop) return;
    out_prop[0] = 0;
    if (!p) return;
    while (*p == L' ' || *p == L'(') p++;
    len = wcslen( p );
    while (len > 0 && (p[len - 1] == L')' || p[len - 1] == L' ')) len--;
    if (len >= max_prop) len = max_prop - 1;
    memcpy( out_prop, p, len * sizeof(WCHAR) );
    out_prop[len] = 0;
}

void vsm_split_setter_target( const WCHAR *spec, WCHAR *out_target, size_t max_target,
                                     WCHAR *out_prop, size_t max_prop )
{
    const WCHAR *dot;
    size_t tlen;
    if (out_target && max_target) out_target[0] = 0;
    if (out_prop && max_prop) out_prop[0] = 0;
    if (!spec || !spec[0]) return;
    dot = uwp_wstr_chr( spec, L'.' );
    if (!dot) return;
    tlen = (size_t)(dot - spec);
    if (out_target && max_target)
    {
        if (tlen >= max_target) tlen = max_target - 1;
        memcpy( out_target, spec, tlen * sizeof(WCHAR) );
        out_target[tlen] = 0;
    }
    vsm_clean_prop_name( dot + 1, out_prop, max_prop );
}

void uwp_apply_style_by_name( struct xbf_ctx *ctx, struct uwp_element *el, const WCHAR *style_key )
{
    WCHAR key[128] = {0};
    struct uwp_rd_entry *se = NULL;
    struct uwp_rd_bucket *sb = NULL;
    if (!el || !style_key || !style_key[0]) return;
    uwp_extract_resource_key( style_key, key, ARRAY_SIZE(key) );
    if (!key[0]) return;
    if (uwp_style_is_accent_name( key ))
        el->is_accent_style = TRUE;
    uwp_ensure_app_resources_loaded();
    if (ctx && ctx->res_cache_valid && ctx->res_cache_scope_el == el &&
        ctx->res_cache_key && uwp_wstr_equal( ctx->res_cache_key, style_key ))
    {
        if (ctx->res_cache_entry && ctx->res_cache_entry->kind == UWP_RD_STYLE)
        {
            uwp_apply_style_entry( ctx, el, ctx->res_cache_bucket, ctx->res_cache_entry, 0 );
            return;
        }
    }
    else if (uwp_rd_find_entry( ctx ? ctx->target_rd : NULL, el, key, 0, &se, &sb ) && se && se->kind == UWP_RD_STYLE)
    {
        uwp_apply_style_entry( ctx, el, sb, se, 0 );
        return;
    }
    /* Standard UWP generic.xaml TextBlock typography styles */
    if (uwp_wstr_equal( key, L"HeaderTextBlockStyle" ))
    {
        if (!el->has_font_size) el->font_size = 46.0;
        if (!el->font_weight) el->font_weight = FW_LIGHT;
    }
    else if (uwp_wstr_equal( key, L"SubheaderTextBlockStyle" ))
    {
        if (!el->has_font_size) el->font_size = 34.0;
        if (!el->font_weight) el->font_weight = FW_LIGHT;
    }
    else if (uwp_wstr_equal( key, L"TitleTextBlockStyle" ))
    {
        if (!el->has_font_size) el->font_size = 24.0;
        if (!el->font_weight) el->font_weight = FW_LIGHT;
    }
    else if (uwp_wstr_equal( key, L"SubtitleTextBlockStyle" ))
    {
        if (!el->has_font_size) el->font_size = 20.0;
        if (!el->font_weight) el->font_weight = FW_NORMAL;
    }
    else if (uwp_wstr_equal( key, L"BaseTextBlockStyle" ))
    {
        if (!el->has_font_size) el->font_size = 14.0;
        if (!el->font_weight) el->font_weight = FW_SEMIBOLD;
    }
    else if (uwp_wstr_equal( key, L"BodyTextBlockStyle" ))
    {
        if (!el->has_font_size) el->font_size = 14.0;
        if (!el->font_weight) el->font_weight = FW_NORMAL;
    }
    else if (uwp_wstr_equal( key, L"CaptionTextBlockStyle" ))
    {
        if (!el->has_font_size) el->font_size = 12.0;
        if (!el->font_weight) el->font_weight = FW_NORMAL;
    }
}

static inline BOOL vsm_elem_name_matches( const struct uwp_element *el, const WCHAR *name, UINT32 want_id )
{
    if (!el || !el->name[0]) return FALSE;
    if (el->name_id && want_id) return el->name_id == want_id;
    return uwp_wstr_equal( el->name, name );
}

static struct uwp_element *uwp_vsm_find_target_in_tree( struct uwp_element *root, const WCHAR *name,
                                                        UINT32 want_id )
{
    unsigned int k;
    struct uwp_element *hit;
    if (!root || !name || !name[0]) return NULL;
    if (vsm_elem_name_matches( root, name, want_id )) return root;

    if (root->row_defs_coll)
    {
        struct uwp_vec_view *rows = CONTAINING_RECORD( root->row_defs_coll, struct uwp_vec_view, IInspectable_iface );
        for (k = 0; k < rows->count; k++)
        {
            struct uwp_element *rd = uwp_elem_from_any( rows->items[k] );
            if (rd && vsm_elem_name_matches( rd, name, want_id )) return rd;
        }
    }
    if (root->col_defs_coll)
    {
        struct uwp_vec_view *cols = CONTAINING_RECORD( root->col_defs_coll, struct uwp_vec_view, IInspectable_iface );
        for (k = 0; k < cols->count; k++)
        {
            struct uwp_element *cd = uwp_elem_from_any( cols->items[k] );
            if (cd && vsm_elem_name_matches( cd, name, want_id )) return cd;
        }
    }
    if (root->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( root->content );
        if (ch && ch != root && (hit = uwp_vsm_find_target_in_tree( ch, name, want_id )) != NULL)
            return hit;
    }
    if (root->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( root->children_coll, struct uwp_vec_view, IInspectable_iface );
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            if (ch && ch != root && (hit = uwp_vsm_find_target_in_tree( ch, name, want_id )) != NULL)
                return hit;
        }
    }
    return NULL;
}

struct uwp_element *uwp_vsm_find_target( struct uwp_element *scope, const WCHAR *name )
{
    int i;
    struct uwp_element *hit;
    UINT32 want_id;
    if (!scope || !name || !name[0]) return NULL;
    want_id = uwp_name_lookup_id( name );
    for (i = 0; i < scope->named_cnt; i++)
    {
        if (scope->named_elems[i] && vsm_elem_name_matches( scope->named_elems[i], name, want_id ))
            return scope->named_elems[i];
    }
    if (scope->owner_component && scope->owner_component != scope)
    {
        struct uwp_element *own = scope->owner_component;
        for (i = 0; i < own->named_cnt; i++)
        {
            if (own->named_elems[i] && vsm_elem_name_matches( own->named_elems[i], name, want_id ))
                return own->named_elems[i];
        }
    }
    hit = uwp_vsm_find_target_in_tree( scope, name, want_id );
    if (hit) return hit;
    if (scope->owner_component && scope->owner_component != scope)
        return uwp_vsm_find_target_in_tree( scope->owner_component, name, want_id );
    return NULL;
}

static void uwp_vsm_parse_grid_length( struct uwp_element *scope, const struct uwp_vsm_setter *s,
                                       int *out_type, double *out_val )
{
    if (s->val_str[0])
    {
        const WCHAR *str = s->val_str;
        const WCHAR *star = uwp_wstr_chr( str, L'*' );
        if (!wcsicmp( str, L"Auto" ))
        {
            *out_type = 0;
            *out_val = 0.0;
            return;
        }
        if (star)
        {
            double v = (star == str) ? 1.0 : wcstod( str, NULL );
            *out_type = 2;
            *out_val = v;
            return;
        }
        if ((str[0] >= L'0' && str[0] <= L'9') || str[0] == L'-' || str[0] == L'+')
        {
            *out_type = 1;
            *out_val = wcstod( str, NULL );
            return;
        }
        {
            struct uwp_rd_entry *de = NULL;
            if (uwp_rd_find_entry( NULL, scope, str, 0, &de, NULL ) && de && de->kind == UWP_RD_DOUBLE)
            {
                *out_type = 1;
                *out_val = de->dval;
                return;
            }
        }
    }
    if (s->vt == 0x07)
    {
        *out_type = 1;
        *out_val = s->num;
        return;
    }
    *out_type = 1;
    *out_val = s->num;
}

static double uwp_vsm_parse_double( struct uwp_element *scope, const struct uwp_vsm_setter *s )
{
    if (s->val_str[0])
    {
        const WCHAR *str = s->val_str;
        if ((str[0] >= L'0' && str[0] <= L'9') || str[0] == L'-' || str[0] == L'+')
            return wcstod( str, NULL );
        {
            struct uwp_rd_entry *de = NULL;
            if (uwp_rd_find_entry( NULL, scope, str, 0, &de, NULL ) && de && de->kind == UWP_RD_DOUBLE)
                return de->dval;
        }
    }
    return s->num;
}

static void uwp_vsm_record_snapshot( struct uwp_vsm_group *grp, struct uwp_element *target,
                                     enum uwp_vsm_prop_kind prop_kind )
{
    int i;
    struct uwp_vsm_snapshot_entry *e;
    if (!grp || !target || prop_kind == UWP_VSM_PROP_NONE) return;

    /* First-wins for current state entry */
    for (i = 0; i < grp->snapshot_cnt; i++)
    {
        if (grp->snapshots[i].target == target && grp->snapshots[i].prop_kind == prop_kind)
            return;
    }

    if (!xaml_vec_grow( (void **)&grp->snapshots, &grp->snapshot_cap, grp->snapshot_cnt + 1,
                        sizeof(*grp->snapshots), 16 ))
        return;

    e = &grp->snapshots[grp->snapshot_cnt++];
    memset( e, 0, sizeof(*e) );
    e->target = target;
    e->prop_kind = prop_kind;
    switch (prop_kind)
    {
    case UWP_VSM_PROP_GRID_LEN:
        e->old_int = target->grid_len_type;
        e->old_num = target->grid_len_val;
        break;
    case UWP_VSM_PROP_WIDTH:         e->old_num = target->width; break;
    case UWP_VSM_PROP_HEIGHT:        e->old_num = target->height; break;
    case UWP_VSM_PROP_MIN_WIDTH:     e->old_num = target->min_width; break;
    case UWP_VSM_PROP_MAX_WIDTH:     e->old_num = target->max_width; break;
    case UWP_VSM_PROP_MIN_HEIGHT:    e->old_num = target->min_height; break;
    case UWP_VSM_PROP_MAX_HEIGHT:    e->old_num = target->max_height; break;
    case UWP_VSM_PROP_VISIBILITY:    e->old_int = target->visibility; break;
    case UWP_VSM_PROP_IS_ENABLED:    e->old_int = target->is_enabled; break;
    case UWP_VSM_PROP_GRID_ROW:      e->old_int = target->grid_row; break;
    case UWP_VSM_PROP_GRID_ROW_SPAN: e->old_int = target->grid_row_span; break;
    case UWP_VSM_PROP_GRID_COL:      e->old_int = target->grid_col; break;
    case UWP_VSM_PROP_GRID_COL_SPAN: e->old_int = target->grid_col_span; break;
    case UWP_VSM_PROP_FONT_SIZE:     e->old_num = target->font_size; break;
    case UWP_VSM_PROP_OPACITY:       e->old_num = target->opacity; break;
    case UWP_VSM_PROP_MARGIN:
        e->old_vec4[0] = target->margin_l; e->old_vec4[1] = target->margin_t;
        e->old_vec4[2] = target->margin_r; e->old_vec4[3] = target->margin_b;
        break;
    case UWP_VSM_PROP_PADDING:
        e->old_vec4[0] = target->padding_l; e->old_vec4[1] = target->padding_t;
        e->old_vec4[2] = target->padding_r; e->old_vec4[3] = target->padding_b;
        break;
    case UWP_VSM_PROP_H_ALIGN:       e->old_int = target->h_align; break;
    case UWP_VSM_PROP_V_ALIGN:       e->old_int = target->v_align; break;
    case UWP_VSM_PROP_TEXT_ALIGN:
        e->old_int = target->text_align;
        e->old_flag = target->has_text_align;
        break;
    case UWP_VSM_PROP_MAX_LINES:     e->old_int = target->max_lines; break;
    case UWP_VSM_PROP_BG:
        e->old_flag = target->has_bg; e->old_cr = target->bg_color;
        e->old_argb = target->bg_argb; e->old_alpha = target->bg_alpha;
        break;
    case UWP_VSM_PROP_FG:
        e->old_flag = target->has_fg; e->old_cr = target->fg_color;
        e->old_argb = target->fg_argb; e->old_alpha = target->fg_alpha;
        break;
    case UWP_VSM_PROP_ORIENTATION:   e->old_int = target->orientation; break;
    case UWP_VSM_PROP_ITEM_TPL_SEL:
        e->old_obj = target->item_template_selector;
        if (e->old_obj) IInspectable_AddRef( e->old_obj );
        break;
    case UWP_VSM_PROP_ITEM_TPL:
        e->old_obj = target->item_template;
        if (e->old_obj) IInspectable_AddRef( e->old_obj );
        break;
    default: break;
    }
}

static void uwp_vsm_restore_snapshots( struct uwp_vsm_group *grp )
{
    int i;
    if (!grp) return;
    for (i = grp->snapshot_cnt - 1; i >= 0; i--)
    {
        const struct uwp_vsm_snapshot_entry *e = &grp->snapshots[i];
        struct uwp_element *target = e->target;
        if (!target) continue;
        switch (e->prop_kind)
        {
        case UWP_VSM_PROP_GRID_LEN:
            target->grid_len_type = e->old_int;
            target->grid_len_val  = e->old_num;
            break;
        case UWP_VSM_PROP_WIDTH:         target->width          = e->old_num; break;
        case UWP_VSM_PROP_HEIGHT:        target->height         = e->old_num; break;
        case UWP_VSM_PROP_MIN_WIDTH:     target->min_width      = e->old_num; break;
        case UWP_VSM_PROP_MAX_WIDTH:     target->max_width      = e->old_num; break;
        case UWP_VSM_PROP_MIN_HEIGHT:    target->min_height     = e->old_num; break;
        case UWP_VSM_PROP_MAX_HEIGHT:    target->max_height     = e->old_num; break;
        case UWP_VSM_PROP_VISIBILITY:    target->visibility     = e->old_int; break;
        case UWP_VSM_PROP_IS_ENABLED:    target->is_enabled     = (boolean)e->old_int; break;
        case UWP_VSM_PROP_GRID_ROW:      target->grid_row       = e->old_int; break;
        case UWP_VSM_PROP_GRID_ROW_SPAN: target->grid_row_span  = e->old_int; break;
        case UWP_VSM_PROP_GRID_COL:      target->grid_col       = e->old_int; break;
        case UWP_VSM_PROP_GRID_COL_SPAN: target->grid_col_span  = e->old_int; break;
        case UWP_VSM_PROP_FONT_SIZE:     target->font_size      = e->old_num; break;
        case UWP_VSM_PROP_OPACITY:       target->opacity        = e->old_num; break;
        case UWP_VSM_PROP_MARGIN:
            target->margin_l = e->old_vec4[0]; target->margin_t = e->old_vec4[1];
            target->margin_r = e->old_vec4[2]; target->margin_b = e->old_vec4[3];
            break;
        case UWP_VSM_PROP_PADDING:
            target->padding_l = e->old_vec4[0]; target->padding_t = e->old_vec4[1];
            target->padding_r = e->old_vec4[2]; target->padding_b = e->old_vec4[3];
            break;
        case UWP_VSM_PROP_H_ALIGN:       target->h_align        = e->old_int; break;
        case UWP_VSM_PROP_V_ALIGN:       target->v_align        = e->old_int; break;
        case UWP_VSM_PROP_TEXT_ALIGN:
            target->text_align = e->old_int;
            target->has_text_align = e->old_flag;
            break;
        case UWP_VSM_PROP_MAX_LINES:     target->max_lines      = e->old_int; break;
        case UWP_VSM_PROP_BG:
            target->has_bg = e->old_flag; target->bg_color = e->old_cr;
            target->bg_argb = e->old_argb; target->bg_alpha = e->old_alpha;
            break;
        case UWP_VSM_PROP_FG:
            target->has_fg = e->old_flag; target->fg_color = e->old_cr;
            target->fg_argb = e->old_argb; target->fg_alpha = e->old_alpha;
            break;
        case UWP_VSM_PROP_ORIENTATION:   target->orientation    = e->old_int; break;
        case UWP_VSM_PROP_ITEM_TPL_SEL:
            if (target->item_template_selector) IInspectable_Release( target->item_template_selector );
            target->item_template_selector = e->old_obj;
            break;
        case UWP_VSM_PROP_ITEM_TPL:
            if (target->item_template) IInspectable_Release( target->item_template );
            target->item_template = e->old_obj;
            break;
        default: break;
        }
    }
    grp->snapshot_cnt = 0;
}

static BOOL uwp_vsm_parse_thickness( struct uwp_element *scope, const struct uwp_vsm_setter *s, double out[4] )
{
    if (s->val_str[0])
    {
        struct uwp_rd_entry *te = NULL;
        if (s->is_res_ref && uwp_rd_find_entry( NULL, scope, s->val_str, 0, &te, NULL ) && te && te->kind == UWP_RD_THICKNESS)
        {
            memcpy( out, te->vec4, 4 * sizeof(double) );
            return TRUE;
        }
        {
            double v[4] = {0};
            int cnt = 0;
            const WCHAR *p = s->val_str;
            while (*p && cnt < 4)
            {
                WCHAR *endp = NULL;
                while (*p == L' ' || *p == L',') p++;
                if (!*p) break;
                v[cnt++] = wcstod( p, &endp );
                if (!endp || endp == p) break;
                p = endp;
            }
            if (cnt == 1) { out[0] = out[1] = out[2] = out[3] = v[0]; return TRUE; }
            if (cnt == 2) { out[0] = out[2] = v[0]; out[1] = out[3] = v[1]; return TRUE; }
            if (cnt == 4) { memcpy( out, v, 4 * sizeof(double) ); return TRUE; }
        }
    }
    return FALSE;
}

static void uwp_vsm_apply_setter( struct uwp_element *scope, struct uwp_vsm_group *grp,
                                  const struct uwp_vsm_setter *s )
{
    struct uwp_element *target = uwp_vsm_find_target( scope, s->target );
    const WCHAR *prop = s->property;
    int prop_id;
    if (!target || !prop[0]) return;
    prop_id = uwp_dp_name_id( prop );

    if (prop_id == UWP_DPID_Width || uwp_wstr_substr( prop, L".Width" ))
    {
        if (target->kind == UWP_KIND_COL_DEF || target->kind == UWP_KIND_ROW_DEF)
        {
            uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_GRID_LEN );
            uwp_vsm_parse_grid_length( scope, s, &target->grid_len_type, &target->grid_len_val );
        }
        else
        {
            uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_WIDTH );
            target->width = uwp_vsm_parse_double( scope, s );
        }
    }
    else if (prop_id == UWP_DPID_Height || uwp_wstr_substr( prop, L".Height" ))
    {
        if (target->kind == UWP_KIND_ROW_DEF || target->kind == UWP_KIND_COL_DEF)
        {
            uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_GRID_LEN );
            uwp_vsm_parse_grid_length( scope, s, &target->grid_len_type, &target->grid_len_val );
        }
        else
        {
            uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_HEIGHT );
            target->height = uwp_vsm_parse_double( scope, s );
        }
    }
    else if (prop_id == UWP_DPID_MinWidth || uwp_wstr_substr( prop, L".MinWidth" ))
    {
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_MIN_WIDTH );
        target->min_width = uwp_vsm_parse_double( scope, s );
    }
    else if (prop_id == UWP_DPID_MaxWidth || uwp_wstr_substr( prop, L".MaxWidth" ))
    {
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_MAX_WIDTH );
        target->max_width = uwp_vsm_parse_double( scope, s );
    }
    else if (prop_id == UWP_DPID_MinHeight || uwp_wstr_substr( prop, L".MinHeight" ))
    {
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_MIN_HEIGHT );
        target->min_height = uwp_vsm_parse_double( scope, s );
    }
    else if (prop_id == UWP_DPID_MaxHeight || uwp_wstr_substr( prop, L".MaxHeight" ))
    {
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_MAX_HEIGHT );
        target->max_height = uwp_vsm_parse_double( scope, s );
    }
    else if (prop_id == UWP_DPID_Visibility || uwp_wstr_substr( prop, L"Visibility" ))
    {
        int vis = target->visibility;
        if (s->val_str[0])
        {
            if (!wcsicmp( s->val_str, L"Collapsed" ) || uwp_wstr_equal( s->val_str, L"1" )) vis = 1;
            else if (!wcsicmp( s->val_str, L"Visible" ) || uwp_wstr_equal( s->val_str, L"0" )) vis = 0;
        }
        else
        {
            vis = ((int)s->num != 0) ? 1 : 0;
        }
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_VISIBILITY );
        target->visibility = vis;
    }
    else if (prop_id == UWP_DPID_IsEnabled || uwp_wstr_substr( prop, L"IsEnabled" ))
    {
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_IS_ENABLED );
        if (s->val_str[0])
            target->is_enabled = (!wcsicmp( s->val_str, L"True" ) || uwp_wstr_equal( s->val_str, L"1" )) ? TRUE : FALSE;
        else
            target->is_enabled = ((int)s->num != 0) ? TRUE : FALSE;
    }
    else if (uwp_wstr_substr( prop, L"Grid.RowSpan" ))
    {
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_GRID_ROW_SPAN );
        target->grid_row_span = max( 1, (int)uwp_vsm_parse_double( scope, s ) );
    }
    else if (uwp_wstr_substr( prop, L"Grid.Row" ))
    {
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_GRID_ROW );
        target->grid_row = (int)uwp_vsm_parse_double( scope, s );
    }
    else if (uwp_wstr_substr( prop, L"Grid.ColumnSpan" ))
    {
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_GRID_COL_SPAN );
        target->grid_col_span = max( 1, (int)uwp_vsm_parse_double( scope, s ) );
    }
    else if (uwp_wstr_substr( prop, L"Grid.Column" ))
    {
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_GRID_COL );
        target->grid_col = (int)uwp_vsm_parse_double( scope, s );
    }
    else if (prop_id == UWP_DPID_FontSize || uwp_wstr_substr( prop, L"FontSize" ))
    {
        double fs = uwp_vsm_parse_double( scope, s );
        if (fs > 0.0)
        {
            uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_FONT_SIZE );
            target->font_size = fs;
            target->has_font_size = TRUE;
            if (prop_id != UWP_DPID_FontSize && target->class_name[0] &&
                !(target->class_flags & (UWP_CF_UWP_PREFIX | UWP_CF_WINUI_PREFIX)) &&
                uwp_get_app_outer())
            {
                WCHAR nbuf[64];
                IInspectable *tobj = target->outer ? target->outer : &target->IInspectable_iface;
                swprintf( nbuf, ARRAY_SIZE(nbuf), L"%g", fs );
                uwp_set_custom_xaml_member( uwp_get_app_outer(), target->class_name, prop, tobj, nbuf );
            }
        }
    }
    else if (prop_id == UWP_DPID_FontWeight || uwp_wstr_substr( prop, L"FontWeight" ))
    {
        int fw = 0;
        if (s->val_str[0])
        {
            if (!wcsicmp( s->val_str, L"Thin" )) fw = FW_THIN;
            else if (!wcsicmp( s->val_str, L"ExtraLight" )) fw = FW_EXTRALIGHT;
            else if (!wcsicmp( s->val_str, L"Light" )) fw = FW_LIGHT;
            else if (!wcsicmp( s->val_str, L"SemiLight" )) fw = 350;
            else if (!wcsicmp( s->val_str, L"Normal" )) fw = FW_NORMAL;
            else if (!wcsicmp( s->val_str, L"Medium" )) fw = FW_MEDIUM;
            else if (!wcsicmp( s->val_str, L"SemiBold" )) fw = FW_SEMIBOLD;
            else if (!wcsicmp( s->val_str, L"Bold" )) fw = FW_BOLD;
            else if (!wcsicmp( s->val_str, L"ExtraBold" )) fw = FW_EXTRABOLD;
            else if (!wcsicmp( s->val_str, L"Black" )) fw = FW_HEAVY;
        }
        else if (s->num >= 100.0 && s->num <= 900.0)
            fw = (int)s->num;
        if (fw > 0) target->font_weight = fw;
    }
    else if (prop_id == UWP_DPID_Opacity || uwp_wstr_substr( prop, L"Opacity" ))
    {
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_OPACITY );
        target->opacity = uwp_vsm_parse_double( scope, s );
    }
    else if (uwp_wstr_substr( prop, L"Margin" ))
    {
        double v[4];
        if (uwp_vsm_parse_thickness( scope, s, v ))
        {
            uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_MARGIN );
            target->margin_l = v[0]; target->margin_t = v[1];
            target->margin_r = v[2]; target->margin_b = v[3];
        }
    }
    else if (prop_id == UWP_DPID_Padding || uwp_wstr_substr( prop, L"Padding" ))
    {
        double v[4];
        if (uwp_vsm_parse_thickness( scope, s, v ))
        {
            uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_PADDING );
            target->padding_l = v[0]; target->padding_t = v[1];
            target->padding_r = v[2]; target->padding_b = v[3];
        }
    }
    else if (prop_id == UWP_DPID_HorizontalAlignment || uwp_wstr_substr( prop, L"HorizontalAlignment" ))
    {
        int ha = target->h_align;
        if (s->val_str[0])
        {
            if (!wcsicmp( s->val_str, L"Left" )) ha = 0;
            else if (!wcsicmp( s->val_str, L"Center" )) ha = 1;
            else if (!wcsicmp( s->val_str, L"Right" )) ha = 2;
            else if (!wcsicmp( s->val_str, L"Stretch" )) ha = 3;
        }
        else ha = (int)s->num;
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_H_ALIGN );
        target->h_align = ha;
    }
    else if (prop_id == UWP_DPID_VerticalAlignment || uwp_wstr_substr( prop, L"VerticalAlignment" ))
    {
        int va = target->v_align;
        if (s->val_str[0])
        {
            if (!wcsicmp( s->val_str, L"Top" )) va = 0;
            else if (!wcsicmp( s->val_str, L"Center" )) va = 1;
            else if (!wcsicmp( s->val_str, L"Bottom" )) va = 2;
            else if (!wcsicmp( s->val_str, L"Stretch" )) va = 3;
        }
        else va = (int)s->num;
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_V_ALIGN );
        target->v_align = va;
    }
    else if (prop_id == UWP_DPID_TextAlignment || uwp_wstr_substr( prop, L"TextAlignment" ) ||
             uwp_wstr_substr( prop, L"HorizontalTextAlignment" ))
    {
        int ta = target->text_align;
        if (s->val_str[0])
        {
            if (!wcsicmp( s->val_str, L"Center" )) ta = 0;
            else if (!wcsicmp( s->val_str, L"Left" )) ta = 1;
            else if (!wcsicmp( s->val_str, L"Right" )) ta = 2;
            else if (!wcsicmp( s->val_str, L"Justify" )) ta = 3;
        }
        else ta = (int)s->num;
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_TEXT_ALIGN );
        target->text_align = ta;
        target->has_text_align = TRUE;
    }
    else if (prop_id == UWP_DPID_MaxLines || uwp_wstr_substr( prop, L"MaxLines" ))
    {
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_MAX_LINES );
        target->max_lines = max( 0, (int)uwp_vsm_parse_double( scope, s ) );
    }
    else if (uwp_wstr_substr( prop, L"Orientation" ))
    {
        int ori = target->orientation;
        if (s->val_str[0])
        {
            if (!wcsicmp( s->val_str, L"Horizontal" )) ori = 1;
            else if (!wcsicmp( s->val_str, L"Vertical" )) ori = 0;
        }
        else ori = (int)s->num;
        uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_ORIENTATION );
        target->orientation = ori;
    }
    else if (prop_id == UWP_DPID_Background || prop_id == UWP_DPID_Foreground ||
             uwp_wstr_substr( prop, L"Background" ) || uwp_wstr_substr( prop, L"Foreground" ))
    {
        UINT32 argb = 0;
        BOOL is_bg = prop_id == UWP_DPID_Background || uwp_wstr_substr( prop, L"Background" ) != NULL;
        if (s->val_str[0] && uwp_resolve_brush_or_color( scope ? scope->rd_bucket : NULL, target, s->val_str, 0, &argb ))
        {
            uwp_vsm_record_snapshot( grp, target, is_bg ? UWP_VSM_PROP_BG : UWP_VSM_PROP_FG );
            if (is_bg)
            {
                target->has_bg = TRUE;
                target->bg_argb = argb;
                target->bg_alpha = (BYTE)((argb >> 24) & 0xff);
                target->bg_color = RGB( (argb >> 16) & 0xff, (argb >> 8) & 0xff, argb & 0xff );
            }
            else
            {
                target->has_fg = TRUE;
                target->fg_argb = argb;
                target->fg_alpha = (BYTE)((argb >> 24) & 0xff);
                target->fg_color = RGB( (argb >> 16) & 0xff, (argb >> 8) & 0xff, argb & 0xff );
            }
        }
    }
    else if ((prop_id == UWP_DPID_Style || uwp_wstr_substr( prop, L"Style" )) && s->val_str[0])
    {
        uwp_apply_style_by_name( NULL, target, s->val_str );
    }
    else if ((prop_id == UWP_DPID_ItemTemplateSelector || prop_id == UWP_DPID_ItemTemplate ||
              uwp_wstr_substr( prop, L"ItemTemplateSelector" ) || uwp_wstr_substr( prop, L"ItemTemplate" ) ||
              uwp_wstr_substr( prop, L"ItemsPanel" )) && s->val_str[0])
    {
        struct uwp_rd_entry *re = NULL;
        struct uwp_rd_bucket *fb = NULL;
        if (uwp_rd_find_entry( scope ? scope->rd_bucket : NULL, target, s->val_str, 0, &re, &fb ) && re)
        {
            IInspectable *res_val = uwp_rd_materialize_entry( fb, re );
            if (res_val)
            {
                if (prop_id == UWP_DPID_ItemTemplateSelector || uwp_wstr_substr( prop, L"ItemTemplateSelector" ))
                {
                    uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_ITEM_TPL_SEL );
                    if (target->item_template_selector) IInspectable_Release( target->item_template_selector );
                    target->item_template_selector = res_val;
                    IInspectable_AddRef( res_val );
                }
                else if (prop_id == UWP_DPID_ItemTemplate || uwp_wstr_substr( prop, L"ItemTemplate" ))
                {
                    uwp_vsm_record_snapshot( grp, target, UWP_VSM_PROP_ITEM_TPL );
                    if (target->item_template) IInspectable_Release( target->item_template );
                    target->item_template = res_val;
                    IInspectable_AddRef( res_val );
                }
                IInspectable_Release( res_val );
            }
        }
    }
}

static void uwp_vsm_transition_group( struct uwp_element *scope, struct uwp_vsm_group *grp, int new_idx )
{
    int k;
    if (!scope || !grp || new_idx < -1 || new_idx >= grp->state_cnt) return;
    if (grp->active_state_idx == new_idx) return;

    if (grp->active_state_idx >= 0 && grp->active_state_idx < grp->state_cnt)
        uwp_vsm_restore_snapshots( grp );

    grp->active_state_idx = new_idx;
    if (new_idx >= 0)
    {
        struct uwp_vsm_state *new_st = &grp->states[new_idx];
        lstrcpynW( grp->current_state, new_st->name, ARRAY_SIZE(grp->current_state) );
        for (k = 0; k < new_st->setter_cnt; k++)
            uwp_vsm_apply_setter( scope, grp, &new_st->setters[k] );
        if (new_st->storyboard)
        {
            struct uwp_element *sb_el = uwp_elem_from_any( new_st->storyboard );
            if (sb_el && sb_el->events && sb_el->events->storyboard_completed_reg.count)
            {
                TRACE( "VSM state '%s' firing Storyboard.Completed (%u handlers)\n",
                       debugstr_w(new_st->name),
                       sb_el->events->storyboard_completed_reg.count );
                uwp_fire_event_registry( &sb_el->events->storyboard_completed_reg,
                                         new_st->storyboard, NULL, "Storyboard.Completed" );
            }
        }
        TRACE( "VSM group '%s' on %s (%s) -> state '%s' (%d setters)\n",
               debugstr_w(grp->name), debugstr_w(scope->class_name), debugstr_w(scope->name),
               debugstr_w(new_st->name), new_st->setter_cnt );
    }
    else
    {
        grp->current_state[0] = 0;
    }
    g_layout_dirty = TRUE;
}

void uwp_vsm_evaluate_tree( struct uwp_element *el, double win_w, double win_h )
{
    static int vsm_depth = 0;
    int g, s, i, j;
    unsigned int k;
    if (!el || vsm_depth >= 64) return;
    if (el->vsm_eval_valid && el->vsm_eval_width == win_w && el->vsm_eval_height == win_h)
        return;
    vsm_depth++;

    el->vsm_eval_width = win_w;
    el->vsm_eval_height = win_h;
    el->vsm_eval_valid = TRUE;

    for (g = 0; g < el->vsm_group_cnt; g++)
    {
        struct uwp_vsm_group *grp = &el->vsm_groups[g];
        int order[64];
        int n_trig = 0;
        int matched = -1;
        for (s = 0; s < grp->state_cnt && n_trig < (int)ARRAY_SIZE(order); s++)
        {
            if (grp->states[s].has_trigger)
                order[n_trig++] = s;
        }
        if (!n_trig) continue;

        /* Sort trigger states in ascending MinWindowWidth (then MinWindowHeight);
         * on equal trigger thresholds, place later-declared first so the LAST match
         * in ascending order resolves stable ties to the first-declared state. */
        for (i = 1; i < n_trig; i++)
        {
            int cur = order[i];
            const struct uwp_vsm_state *st_cur = &grp->states[cur];
            j = i - 1;
            while (j >= 0)
            {
                int prev = order[j];
                const struct uwp_vsm_state *st_prev = &grp->states[prev];
                BOOL swap = FALSE;
                if (st_cur->min_window_width < st_prev->min_window_width)
                    swap = TRUE;
                else if (st_cur->min_window_width == st_prev->min_window_width)
                {
                    if (st_cur->min_window_height < st_prev->min_window_height)
                        swap = TRUE;
                    else if (st_cur->min_window_height == st_prev->min_window_height && cur > prev)
                        swap = TRUE;
                }
                if (!swap) break;
                order[j + 1] = order[j];
                j--;
            }
            order[j + 1] = cur;
        }

        for (i = 0; i < n_trig; i++)
        {
            int idx = order[i];
            const struct uwp_vsm_state *st = &grp->states[idx];
            if (win_w >= st->min_window_width && win_h >= st->min_window_height)
                matched = idx;
        }
        if (matched < 0 && grp->state_cnt > 0)
            matched = 0;
        uwp_vsm_transition_group( el, grp, matched );
    }

    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el) uwp_vsm_evaluate_tree( ch, win_w, win_h );
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            if (ch && ch != el) uwp_vsm_evaluate_tree( ch, win_w, win_h );
        }
    }
    vsm_depth--;
}

BOOL uwp_vsm_leave_state_on_tree( struct uwp_element *el, const WCHAR *state_name )
{
    int g, s;
    unsigned int k;
    BOOL found = FALSE;
    if (!el || !state_name || !state_name[0]) return FALSE;
    for (g = 0; g < el->vsm_group_cnt; g++)
    {
        struct uwp_vsm_group *grp = &el->vsm_groups[g];
        for (s = 0; s < grp->state_cnt; s++)
        {
            if (uwp_wstr_equal( grp->states[s].name, state_name ))
            {
                if (grp->active_state_idx == s)
                    uwp_vsm_transition_group( el, grp, -1 );
                found = TRUE;
                break;
            }
        }
    }
    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el && uwp_vsm_leave_state_on_tree( ch, state_name ))
            found = TRUE;
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            if (ch && ch != el && uwp_vsm_leave_state_on_tree( ch, state_name ))
                found = TRUE;
        }
    }
    return found;
}

BOOL uwp_vsm_goto_state_on_tree( struct uwp_element *el, const WCHAR *state_name )
{
    int g, s;
    unsigned int k;
    BOOL found = FALSE;
    if (!el || !state_name || !state_name[0]) return FALSE;

    for (g = 0; g < el->vsm_group_cnt; g++)
    {
        struct uwp_vsm_group *grp = &el->vsm_groups[g];
        for (s = 0; s < grp->state_cnt; s++)
        {
            if (uwp_wstr_equal( grp->states[s].name, state_name ))
            {
                uwp_vsm_transition_group( el, grp, s );
                found = TRUE;
                break;
            }
        }
    }
    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el && uwp_vsm_goto_state_on_tree( ch, state_name ))
            found = TRUE;
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            if (ch && ch != el && uwp_vsm_goto_state_on_tree( ch, state_name ))
                found = TRUE;
        }
    }
    return found;
}

static void uwp_vsm_sync_control_state_walk( struct uwp_element *el, BOOL checked, int depth )
{
    int g, s, target;
    unsigned int k;

    if (!el || depth > 24) return;
    for (g = 0; g < el->vsm_group_cnt; g++)
    {
        struct uwp_vsm_group *grp = &el->vsm_groups[g];
        BOOL is_check_group = FALSE;
        BOOL has_trigger = FALSE;

        for (s = 0; s < grp->state_cnt; s++)
        {
            const WCHAR *sn = grp->states[s].name;
            if (uwp_wstr_equal( sn, L"Checked" ) || uwp_wstr_equal( sn, L"Unchecked" ) ||
                uwp_wstr_equal( sn, L"Indeterminate" ) ||
                uwp_wstr_prefix_equal( sn, L"CheckedPointer", 13 ) ||
                uwp_wstr_prefix_equal( sn, L"CheckedPressed", 13 ) ||
                uwp_wstr_prefix_equal( sn, L"CheckedDisabled", 14 ))
                is_check_group = TRUE;
            if (grp->states[s].has_trigger) has_trigger = TRUE;
        }
        if (!is_check_group || has_trigger) continue;

        target = -1;
        if (checked)
        {
            for (s = 0; s < grp->state_cnt; s++)
                if (uwp_wstr_equal( grp->states[s].name, L"Checked" )) { target = s; break; }
            if (target < 0)
                for (s = 0; s < grp->state_cnt; s++)
                    if (uwp_wstr_prefix_equal( grp->states[s].name, L"Checked", 7 )) { target = s; break; }
        }
        else
        {
            for (s = 0; s < grp->state_cnt; s++)
                if (uwp_wstr_equal( grp->states[s].name, L"Unchecked" )) { target = s; break; }
            if (target < 0)
                for (s = 0; s < grp->state_cnt; s++)
                    if (uwp_wstr_equal( grp->states[s].name, L"Normal" )) { target = s; break; }
        }
        if (target >= 0)
            uwp_vsm_transition_group( el, grp, target );
        else if (grp->active_state_idx >= 0 && grp->active_state_idx < grp->state_cnt &&
                 uwp_wstr_prefix_equal( grp->states[grp->active_state_idx].name, L"Checked", 7 ))
            uwp_vsm_transition_group( el, grp, -1 );
    }
    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el)
            uwp_vsm_sync_control_state_walk( ch, ch->is_checked == 1 ? TRUE : FALSE, depth + 1 );
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        for (k = 0; k < children->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( children->items[k] );
            if (ch && ch != el)
                uwp_vsm_sync_control_state_walk( ch, ch->is_checked == 1 ? TRUE : FALSE, depth + 1 );
        }
    }
    if (el->template_root && el->template_root != el)
        uwp_vsm_sync_control_state_walk( el->template_root, checked, depth + 1 );
}

void uwp_vsm_sync_control_state( struct uwp_element *el )
{
    if (!el) return;
    uwp_vsm_sync_control_state_walk( el, el->is_checked == 1 ? TRUE : FALSE, 0 );
}

static HRESULT WINAPI vsm_GoToState( void *iface, void *ctrl, HSTRING state, boolean use_trans, boolean *ret )
{
    struct uwp_element *el = uwp_elem_from_any( ctrl );
    const WCHAR *state_str = WindowsGetStringRawBuffer( state, NULL );
    (void)iface; (void)use_trans;
    if (el && state_str && state_str[0])
    {
        if (!uwp_vsm_goto_state_on_tree( el, state_str ) && el->owner_component && el->owner_component != el)
            uwp_vsm_goto_state_on_tree( el->owner_component, state_str );
        uwp_invalidate_window();
    }
    if (ret) *ret = TRUE;
    return S_OK;
}
static HRESULT WINAPI vsm_GetVisualStateGroups( void *iface, void *obj, void **out )
{
    return uwp_vec_create( NULL, (IInspectable **)out );
}
HRESULT WINAPI vsm_get_CustomVisualStateManagerProperty( void *iface, void **out )
{
    (void)iface;
    return dependency_property_create( NULL, (IDependencyProperty **)out );
}
static HRESULT WINAPI vsm_GetCustomVisualStateManager( void *iface, void *obj, void **out )
{
    (void)iface; (void)obj;
    if (!out) return E_POINTER;
    *out = NULL;
    return S_OK;
}
static HRESULT WINAPI vsm_SetCustomVisualStateManager( void *iface, void *obj, void *val )
{
    (void)iface; (void)obj; (void)val;
    return S_OK;
}
/* IVisualStateManagerStatics ({01d0e9e0-d713-414e-a74e-e63ec7ac8c3d}):
 *   slot 6:  GetVisualStateGroups
 *   slot 7:  get_CustomVisualStateManagerProperty
 *   slot 8:  GetCustomVisualStateManager
 *   slot 9:  SetCustomVisualStateManager
 *   slot 10: GoToState */
static const void *vsm_vtbl[16] =
{
    [0] = dp_cf_QI,
    [1] = dp_cf_AddRef,
    [2] = dp_cf_Release,
    [3] = dp_cf_GetIids,
    [4] = dp_cf_GetRuntimeClassName,
    [5] = dp_cf_GetTrustLevel,
    [6] = vsm_GetVisualStateGroups,
    [7] = vsm_get_CustomVisualStateManagerProperty,
    [8] = vsm_GetCustomVisualStateManager,
    [9] = vsm_SetCustomVisualStateManager,
    [10] = vsm_GoToState,
    [11 ... 15] = uwp_generic_noop,
};
struct uwp_class_factory vsm_factory_obj =
    { {(const struct IActivationFactoryVtbl *)vsm_vtbl}, {(const struct IInspectableVtbl *)dp_static_factory_comp_vtbl}, { NULL }, {(const struct IInspectableVtbl *)vsm_vtbl}, L"Windows.UI.Xaml.VisualStateManager", { NULL } };

