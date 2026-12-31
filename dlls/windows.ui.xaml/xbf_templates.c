/* WinRT Windows.UI.Xaml XBF v2 Substream Execution, Templates & Deferred Realization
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

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>
#include <excpt.h>
#include "wine/exception.h"
#include "private.h"
#include "xbf_known_types.h"
#include "weakreference.h"
#include "uwp_private.h"
#include "xbf_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static BOOL xbf_exec_defer_substream( struct xbf_sub_state *st, DWORD cur_rel_off )
{
    struct xbf_ctx *ctx = st->ctx;
    DWORD def_sub = 0, def_sub_sz = 0;
    BYTE def_kind;

    if (!xbf_read_uleb( ctx->nodes, &st->p, st->end_p, &def_sub ) || st->end_p - st->p < 3) return FALSE;
    if (!xbf_hdr_substream_bounds( st->ec->hdr, def_sub, NULL, NULL, &def_sub_sz )) return FALSE;
    def_kind = ctx->nodes[st->p + 2];
    st->p += 3;

    if (def_kind == 0x09)
    {
        WORD nsid;
        const WCHAR *dname;
        struct uwp_element *ppanel_el;
        if (st->end_p - st->p < 4) return FALSE;
        nsid = *(const WORD *)(ctx->nodes + st->p);
        dname = (nsid < ctx->str_cnt && ctx->strs[nsid]) ? ctx->strs[nsid] : L"";
        ppanel_el = (st->obj_sp >= 2 && st->val_stack[st->obj_sp - 2].el)
            ? st->val_stack[st->obj_sp - 2].el : ctx->root_el;
        st->p += 4;
        if (ctx->root_el &&
            xaml_vec_grow( (void **)&ctx->root_el->defer_entries, &ctx->root_el->defer_cap,
                           ctx->root_el->defer_cnt + 1, sizeof(*ctx->root_el->defer_entries), 16 ))
        {
            struct uwp_defer_entry *de = &ctx->root_el->defer_entries[ctx->root_el->defer_cnt++];
            lstrcpynW( de->name, dname, ARRAY_SIZE(de->name) );
            de->sub_idx = (int)def_sub;
            de->parent_panel = ppanel_el;
            de->xbf_data = ctx->xbf;
            de->xbf_size = ctx->xbf_sz;
            de->root_component = ctx->root_comp;
            de->owner = ctx->root_el;
            de->realized = FALSE;
        }
        else if (!ctx->rd_only && def_sub > 0)
        {
            xbf_exec_substream( st->ec, (int)def_sub, FALSE, NULL, st->active_rd_el, FALSE );
        }
        return TRUE;
    }
    if (def_kind == 0x05)
    {
        if (!xbf_read_vsm_defer_header( ctx->nodes, &st->p, st->end_p, def_sub_sz, &st->prop_sp ))
            return FALSE;
        if (!ctx->rd_only)
        {
            BOOL has_root_slot = (ctx->root_el != NULL || ctx->root_comp != NULL);
            BOOL vsm_collect = (st->sub_idx == 0);
            struct uwp_element *vsm_root = NULL;

            /* ControlTemplate VSM substreams (sub_idx > 0) previously ran with
             * ctx->root_el NULL and vsm_collect FALSE, so template VSM groups
             * (CheckStates/CommonStates and adaptive triggers) were instantiated
             * as inert elements and never attached to the template root.  Use
             * the template's first created element as the VSM scope root. */
            if (st->sub_idx > 0 && !ctx->root_el && st->ec->out_created && *st->ec->out_created)
            {
                vsm_root = *st->ec->out_created;
                if (!vsm_root->rd_bucket) vsm_root->rd_bucket = ctx->target_rd;
                ctx->root_el = vsm_root;
                has_root_slot = TRUE;
                vsm_collect = TRUE;
            }
            xbf_exec_substream( st->ec, (int)def_sub, has_root_slot, NULL, st->active_rd_el, vsm_collect );
            if (vsm_root) ctx->root_el = NULL;
        }
        else if (st->ec->sub_done && def_sub < st->ec->hdr->sub_cnt)
            st->ec->sub_done[def_sub] = TRUE;
        return TRUE;
    }
    if (def_kind == 0x08)
    {
        struct xbf_stack_val *style_sv = (st->obj_sp > 0) ? &st->val_stack[st->obj_sp - 1] : NULL;
        if (st->ec->sub_done && def_sub < st->ec->hdr->sub_cnt)
            st->ec->sub_done[def_sub] = TRUE;
        return xbf_read_style_defer_table( ctx, &st->p, st->end_p, def_sub, def_sub_sz, style_sv, &st->prop_sp );
    }
    if (def_kind == 0x0a)
    {
        struct xbf_rd_table tbl = {0};
        struct uwp_element *sub_rd_el = (st->obj_sp > 0 && st->val_stack[st->obj_sp - 1].el)
            ? st->val_stack[st->obj_sp - 1].el : st->active_rd_el;
        BOOL prev_rd_only;
        if (!xbf_read_rd_defer_header( ctx->nodes, &st->p, st->end_p, def_sub_sz, &tbl, &st->prop_sp ))
        {
            if (tbl.heap_owned) free( tbl.items );
            return FALSE;
        }
        prev_rd_only = ctx->rd_only;
        ctx->rd_only = TRUE;
        xbf_exec_substream( st->ec, (int)def_sub, FALSE, &tbl, sub_rd_el, st->vsm_collect );
        ctx->rd_only = prev_rd_only;
        if (tbl.heap_owned) free( tbl.items );
        return TRUE;
    }

    if (def_kind == 0x0b)
    {
        if (!ctx->rd_only && def_sub > 0)
            xbf_exec_substream( st->ec, (int)def_sub, FALSE, NULL, st->active_rd_el, FALSE );
        if (xbf_sub_seek_next_rd_entry( st, cur_rel_off )) return TRUE;
        return TRUE;
    }

    if (st->obj_sp > 0 && (st->val_stack[st->obj_sp - 1].tid == XBF_TYPE_DATA_TEMPLATE ||
                           st->val_stack[st->obj_sp - 1].tid == XBF_TYPE_CONTROL_TEMPLATE))
    {
        struct xbf_stack_val *tsv = &st->val_stack[st->obj_sp - 1];
        tsv->template_xbf_data = ctx->xbf;
        tsv->template_xbf_size = ctx->xbf_sz;
        tsv->template_sub_idx = def_sub;
        tsv->template_owner_comp = ctx->root_comp;
        if (tsv->el)
        {
            tsv->el->template_xbf_data = ctx->xbf;
            tsv->el->template_xbf_size = ctx->xbf_sz;
            tsv->el->template_sub_idx = def_sub;
            uwp_set_template_owner( &tsv->el->template_owner_comp, ctx->root_comp );
        }
        if (st->ec->sub_done && def_sub < st->ec->hdr->sub_cnt)
            st->ec->sub_done[def_sub] = TRUE;
        TRACE( "XBF DataTemplate captured deferred substream %u (kind=%#x)\n", (unsigned)def_sub, def_kind );
    }
    if (xbf_sub_seek_next_rd_entry( st, cur_rel_off )) return TRUE;
    TRACE( "XBF unknown DeferSubstream kind=%#x at %lu/%lu\n", def_kind, (unsigned long)st->p, (unsigned long)st->end_p );
    return FALSE;
}

void xbf_exec_substream( struct xbf_exec_ctx *ec, int sub_idx, BOOL has_initial_root,
                         const struct xbf_rd_table *rd_tbl, struct uwp_element *active_rd_el,
                         BOOL vsm_collect )
{
    struct xbf_ctx *ctx = &ec->ctx;
    struct xbf_sub_state st;

    memset( &st, 0, sizeof(st) );
    st.ec = ec;
    st.ctx = ctx;
    st.sub_idx = sub_idx;
    st.rd_tbl = rd_tbl;
    st.active_rd_el = active_rd_el;
    st.vsm_collect = vsm_collect;
    st.root_replaced = FALSE;
    st.val_stack = st.val_stack_stk;
    st.start_off_stack = st.start_off_stk;
    st.is_rd_stack = st.is_rd_stk;
    st.val_cap = ARRAY_SIZE(st.val_stack_stk);
    st.prop_stack = st.prop_stack_stk;
    st.prop_cap = ARRAY_SIZE(st.prop_stack_stk);

    if (sub_idx < 0 || !xbf_hdr_substream_bounds( ec->hdr, (DWORD)sub_idx, &st.sub_start, &st.end_p, &st.sub_sz ))
        return;
    if (ec->sub_done)
    {
        if (ec->sub_done[sub_idx]) return;
        ec->sub_done[sub_idx] = TRUE;
    }

    st.p = st.sub_start;
    if (has_initial_root && (ctx->root_el || ctx->root_comp))
    {
        st.val_stack[0].el = ctx->root_el;
        st.val_stack[0].raw = ctx->root_comp ? ctx->root_comp
            : (ctx->root_el->outer ? ctx->root_el->outer : &ctx->root_el->IInspectable_iface);
        st.val_stack[0].opacity = 1.0;
        st.obj_sp = 1;
        st.base_sp = 1;
    }

    while (st.p < st.end_p)
    {
        DWORD cur_rel_off = st.p - st.sub_start;
        BYTE op = ctx->nodes[st.p++];
        int meta_rc;

        if (op == 0x17 || op == 0x14 || op == 0x15 || op == 0x16)
        {
            if (!xbf_exec_push_object( &st, op, cur_rel_off )) break;
        }
        else if ((op >= 0x1a && op <= 0x1c) || op == 0x1e || op == 0x24)
        {
            if (!xbf_exec_set_prop( &st, op )) break;
        }
        else if (op == 0x21)
        {
            xbf_exec_pop_object( &st );
        }
        else if (op == 0x0a || op == 0x08 || op == 0x07 || op == 0x20 || op == 0x09)
        {
            if (!xbf_exec_attach_ops( &st, op )) break;
        }
        else if (op == 0x0f)
        {
            if (!xbf_exec_defer_substream( &st, cur_rel_off )) break;
        }
        else if ((meta_rc = xbf_exec_meta_ops( &st, op, cur_rel_off )) >= 0)
        {
            if (meta_rc == 0) break;
        }
        else
        {
            TRACE( "XBF unknown op=%#x at %lu/%lu (sub %d) top_tid=%#x next=[%02x %02x %02x %02x]\n",
                   op, (unsigned long)cur_rel_off, (unsigned long)st.sub_sz, sub_idx,
                   st.obj_sp > 0 ? st.val_stack[st.obj_sp - 1].tid : 0,
                   st.p < st.end_p ? ctx->nodes[st.p] : 0, st.p + 1 < st.end_p ? ctx->nodes[st.p + 1] : 0,
                   st.p + 2 < st.end_p ? ctx->nodes[st.p + 2] : 0, st.p + 3 < st.end_p ? ctx->nodes[st.p + 3] : 0 );
            if (xbf_sub_seek_next_rd_entry( &st, cur_rel_off )) continue;
            TRACE( "XBF unrecognized op=%#x at %lu/%lu (sub %d), scanning forward\n",
                   op, (unsigned long)cur_rel_off, (unsigned long)st.end_p, sub_idx );
            while (st.p < st.end_p)
            {
                if (ctx->nodes[st.p] == 0x21 || ctx->nodes[st.p] == 0x07 || ctx->nodes[st.p] == 0x08 ||
                    ctx->nodes[st.p] == 0x14 || ctx->nodes[st.p] == 0x15)
                    break;
                st.p++;
            }
            if (st.p >= st.end_p) break;
        }
    }

    while (st.obj_sp > st.base_sp)
    {
        st.obj_sp--;
        free( st.val_stack[st.obj_sp].setters );
    }
    if (st.base_sp > 0) free( st.val_stack[0].setters );
    free( st.last_popped.setters );
    if (st.val_stack != st.val_stack_stk) free( st.val_stack );
    if (st.start_off_stack != st.start_off_stk) free( st.start_off_stack );
    if (st.is_rd_stack != st.is_rd_stk) free( st.is_rd_stack );
    if (st.prop_stack != st.prop_stack_stk) free( st.prop_stack );
}

void uwp_parse_xbf_internal( const BYTE *xbf, DWORD xbf_sz, IInspectable *component,
                             void *connector, BOOL is_uwp_conn, void *app_outer,
                             int only_sub_idx, struct uwp_element *attach_root,
                             struct uwp_element **out_created,
                             const char *base_xbf_path, struct uwp_rd_bucket *target_rd,
                             BOOL rd_only )
{
    struct xbf_parsed_hdr local_hdr;
    struct xbf_parsed_hdr *hdr;
    struct xbf_exec_ctx ec = {0};
    struct uwp_element *root_el_pre;
    BOOL is_template = (out_created != NULL && attach_root == NULL);
    LARGE_INTEGER t0 = {0}, t1 = {0}, freq = {0};
    DWORD i;

    if (out_created) *out_created = NULL;
    if (!xbf || xbf_sz < 0x50 || memcmp( xbf, "XBF\0", 4 ) != 0) return;

    root_el_pre = attach_root ? attach_root : uwp_elem_from_any( component );
    if (root_el_pre) root_el_pre->xbf_parsed = TRUE;

    if (!rd_only)
    {
        QueryPerformanceFrequency( &freq );
        QueryPerformanceCounter( &t0 );
    }

    hdr = xbf_acquire_parsed_hdr( xbf, xbf_sz, is_uwp_conn, (!rd_only && only_sub_idx < 0), &local_hdr );
    if (!hdr) return;

    ec.hdr = hdr;
    ec.out_created = out_created;
    ec.reuse_root = (!is_template && (root_el_pre != NULL || (component != NULL && !target_rd)));
    ec.start_defer_cnt = root_el_pre ? root_el_pre->defer_cnt : 0;

    ec.ctx.xbf = xbf;
    ec.ctx.xbf_sz = xbf_sz;
    ec.ctx.meta_sz = hdr->meta_sz;
    ec.ctx.node_sz = hdr->node_sz;
    ec.ctx.strs = hdr->strs;
    ec.ctx.str_cnt = hdr->str_cnt;
    ec.ctx.types = hdr->types;
    ec.ctx.type_cnt = hdr->type_cnt;
    ec.ctx.props = hdr->props;
    ec.ctx.prop_cnt = hdr->prop_cnt;
    ec.ctx.nodes = hdr->nodes;
    ec.ctx.sub_cnt = hdr->sub_cnt;
    ec.ctx.sub_base = hdr->sub_base;
    ec.ctx.app_outer = app_outer;
    ec.ctx.connector = connector;
    ec.ctx.is_uwp_conn = is_uwp_conn;
    ec.ctx.root_el = root_el_pre;
    ec.ctx.root_comp = component;
    ec.ctx.target_rd = target_rd;
    ec.ctx.rd_only = rd_only;
    ec.ctx.is_template = is_template;

    if (base_xbf_path && base_xbf_path[0])
    {
        const char *slash = strrchr( base_xbf_path, '/' );
        if (slash)
        {
            size_t dlen = min( (size_t)(slash - base_xbf_path + 1), sizeof(ec.ctx.base_xbf_dir) - 1 );
            memcpy( ec.ctx.base_xbf_dir, base_xbf_path, dlen );
            ec.ctx.base_xbf_dir[dlen] = 0;
        }
    }

    if (rd_only && target_rd)
    {
        for (i = 0; i < hdr->str_cnt; i++)
        {
            const WCHAR *s = hdr->strs[i];
            size_t slen = s ? wcslen( s ) : 0;
            if (slen >= 5 && (!wcsicmp( s + slen - 5, L".xaml" ) || !wcsicmp( s + slen - 4, L".xbf" )) &&
                (uwp_wstr_substr( s, L"Resource" ) || uwp_wstr_substr( s, L"Themes/" ) || uwp_wstr_substr( s, L"Generic" ) ||
                 uwp_wstr_substr( s, L"Dark" ) || uwp_wstr_substr( s, L"Dictionary" )))
            {
                struct uwp_rd_bucket *child = get_rd_bucket( (void *)(ULONG_PTR)(0x70000000u + (unsigned int)i + (unsigned int)g_loaded_res_xbf_cnt), TRUE );
                if (child)
                {
                    uwp_load_res_xbf_into_bucket( ec.ctx.base_xbf_dir, s, child );
                    if (uwp_wstr_substr( s, L"Dark" )) uwp_rd_link_theme( target_rd, L"Dark", child );
                    else if (!uwp_wstr_substr( s, L"Light" ) && !uwp_wstr_substr( s, L"HighContrast" ))
                        uwp_rd_link_merged( target_rd, child );
                }
            }
        }
    }

    if (hdr->sub_cnt > 0)
    {
        if (hdr->sub_cnt <= ARRAY_SIZE(ec.sub_done_stk))
        {
            ec.sub_done = ec.sub_done_stk;
            memset( ec.sub_done, 0, hdr->sub_cnt * sizeof(BOOL) );
        }
        else
            ec.sub_done = calloc( hdr->sub_cnt, sizeof(BOOL) );

        if (only_sub_idx >= 0)
        {
            xbf_exec_substream( &ec, only_sub_idx, FALSE, NULL, NULL, FALSE );
        }
        else if (rd_only)
        {
            xbf_exec_substream( &ec, 0, FALSE, NULL, NULL, FALSE );
        }
        else
        {
            xbf_exec_substream( &ec, 0, TRUE, NULL, NULL, FALSE );
            if (!ec.refs_applied) xbf_exec_apply_root_refs( &ec );
            for (i = 1; i < hdr->sub_cnt; i++)
            {
                BOOL is_lazy = FALSE;
                if (root_el_pre)
                {
                    int d;
                    for (d = ec.start_defer_cnt; d < root_el_pre->defer_cnt; d++)
                        if (root_el_pre->defer_entries[d].sub_idx == (int)i) { is_lazy = TRUE; break; }
                }
                if (!is_lazy)
                    xbf_exec_substream( &ec, (int)i, FALSE, NULL, NULL, FALSE );
            }
        }
        if (ec.sub_done != ec.sub_done_stk) free( ec.sub_done );
    }

    /* Retry deferred resource-ref properties once all substreams & local RDs are populated */
    if (ec.def_res_cnt > 0)
    {
        int d;
        struct uwp_rd_bucket *hint_rd = ec.ctx.root_el ? ec.ctx.root_el->rd_bucket : ec.ctx.target_rd;
        for (d = 0; d < ec.def_res_cnt; d++)
        {
            const struct xbf_deferred_res *dr = &ec.def_res[d];
            if (dr->el || dr->raw)
            {
                struct xbf_stack_val tmp_sv = {0};
                struct uwp_rd_entry *re = NULL;
                struct uwp_rd_bucket *found_b = NULL;
                tmp_sv.raw = dr->raw;
                if (dr->sval[0] && uwp_rd_find_entry( hint_rd, dr->el, dr->sval, 0, &re, &found_b ) && re)
                {
                    ec.ctx.res_cache_key = dr->sval;
                    ec.ctx.res_cache_start_b = hint_rd;
                    ec.ctx.res_cache_scope_el = dr->el;
                    ec.ctx.res_cache_entry = re;
                    ec.ctx.res_cache_bucket = found_b;
                    ec.ctx.res_cache_valid = TRUE;
                }
                xbf_apply_property( &ec.ctx, dr->el, dr->el ? NULL : &tmp_sv, dr->pid, dr->vt,
                                    dr->num, dr->sval, dr->vec4, dr->is_res_ref );
                ec.ctx.res_cache_valid = FALSE;
            }
        }
    }

    /* Evaluate any active StateTriggers collected during instantiation */
    if (ec.active_trig_cnt > 0)
    {
        int ti;
        for (ti = 0; ti < ec.active_trig_cnt; ti++)
        {
            struct uwp_element *trig = ec.active_trigs[ti], *p;
            if (!trig || !trig->state_trigger_active) continue;
            for (p = trig->parent; p; p = p->parent)
            {
                if ((p->class_flags2 & UWP_CF2_VISUAL_STATE) && p->name[0])
                {
                    struct uwp_element *scope = p->owner_component ? p->owner_component : root_el_pre;
                    if (scope) uwp_vsm_goto_state_on_tree( scope, p->name );
                    break;
                }
            }
        }
    }

    if (!rd_only)
    {
        double us;
        QueryPerformanceCounter( &t1 );
        us = freq.QuadPart ? ((double)(t1.QuadPart - t0.QuadPart) * 1000000.0 / (double)freq.QuadPart) : 0.0;
        TRACE( "XBF EXEC (%s, sub=%d, %lu xbf, %lu subs, hdr=%s) in %.1f us\n",
               debugstr_w(root_el_pre ? root_el_pre->class_name : L""),
               only_sub_idx, (unsigned long)xbf_sz, (unsigned long)hdr->sub_cnt,
               hdr->cached ? "cached" : "local", us );
    }

    if (ec.root_binding) IUnknown_Release( (IUnknown *)ec.root_binding );
    if (ec.dt_binding) IUnknown_Release( (IUnknown *)ec.dt_binding );
    if (ec.def_res_heap) free( ec.def_res );
    if (ec.active_trigs_heap) free( ec.active_trigs );
    xbf_parsed_hdr_release( hdr );
}

void uwp_parse_xbf_into_rd( const BYTE *xbf, DWORD xbf_sz, const char *base_xbf_path,
                            struct uwp_rd_bucket *target_rd )
{
    uwp_parse_xbf_internal( xbf, xbf_sz, NULL, NULL, !xaml_is_winui3(), NULL, -1, NULL, NULL,
                            base_xbf_path, target_rd, TRUE );
}

void uwp_parse_and_build_xbf( const BYTE *xbf, DWORD xbf_sz, IInspectable *component,
                              void *connector, BOOL is_uwp_conn, void *app_outer,
                              int only_sub_idx, struct uwp_element *attach_root,
                              struct uwp_element **out_created )
{
    uwp_ensure_app_resources_loaded();
    uwp_parse_xbf_internal( xbf, xbf_sz, component, connector, is_uwp_conn, app_outer,
                            only_sub_idx, attach_root, out_created, NULL, NULL, FALSE );
}

void uwp_realize_deferred_entry( struct uwp_defer_entry *de )
{
    void *conn = NULL;
    struct uwp_element *created = NULL;
    BOOL is_uwp_conn = TRUE;
    if (!de || de->realized || !de->xbf_data || !de->root_component) return;
    de->realized = TRUE;

    TRACE( "Realizing deferred substream %d for '%s'\n", de->sub_idx, debugstr_w(de->name) );
    uwp_qi_component_connector( de->root_component, &conn, &is_uwp_conn );
    uwp_parse_and_build_xbf( de->xbf_data, de->xbf_size, de->root_component,
                             conn, is_uwp_conn, uwp_get_app_outer(),
                             de->sub_idx, uwp_elem_from_any( de->root_component ), &created );
    if (conn) IUnknown_Release( (IUnknown *)conn );

    if (created)
    {
        struct uwp_element *root_el = uwp_elem_from_any( de->root_component );
        if (root_el && !created->owner_component)
            created->owner_component = root_el;
        if (!created->name[0] && de->name[0])
        {
            uwp_elem_set_name( created, de->name );
            if (root_el &&
                xaml_vec_grow( (void **)&root_el->named_elems, &root_el->named_cap,
                               root_el->named_cnt + 1, sizeof(*root_el->named_elems), 32 ))
            {
                root_el->named_elems[root_el->named_cnt++] = created;
            }
        }
    }
    if (created)
        de->created = created;
    if (created && !de->parent_panel && de->owner && de->owner != created && !created->parent)
    {
        /* DataTemplate / phase-2 root (e.g. a TabView tab container): the
         * realized tree has no named panel target, so attach it to the scope
         * element that queued the deferred substream. */
        IInspectable *ch_iface = created->outer ? created->outer : &created->IInspectable_iface;
        created->parent = de->owner;
        if (!de->owner->children_coll)
            uwp_vec_create( de->owner, &de->owner->children_coll );
        uwp_vec_Append( de->owner->children_coll, ch_iface );
        if (de->owner->data_context && !created->data_context)
            uwp_propagate_data_context( created, de->owner->data_context );
        uwp_vsm_invalidate_eval_chain( created );
        uwp_invalidate_window();
    }
    if (created && de->parent_panel)
    {
        IInspectable *ch_iface = created->outer ? created->outer : &created->IInspectable_iface;
        created->parent = de->parent_panel;
        if (!de->parent_panel->children_coll)
            uwp_vec_create( de->parent_panel, &de->parent_panel->children_coll );
        uwp_vec_Append( de->parent_panel->children_coll, ch_iface );
        if (de->parent_panel->data_context && !created->data_context)
            uwp_propagate_data_context( created, de->parent_panel->data_context );
        uwp_vsm_invalidate_eval_chain( created );
        {
            struct uwp_element *root_el = uwp_elem_from_any( de->root_component );
            if (root_el && root_el->loaded_fired)
            {
                if (UWP_EV_CNT( root_el, loading_reg ) > 0)
                {
                    IInspectable *sender = root_el->outer ? root_el->outer : &root_el->IInspectable_iface;
                    uwp_fire_event_registry( &root_el->events->loading_reg, sender, NULL, "Loading(defer)" );
                }
                uwp_fire_loaded_tree( created );
            }
        }
        uwp_invalidate_window();
    }
}

IInspectable *uwp_instantiate_xbf_substream_rd( const BYTE *xbf_data, DWORD xbf_size, DWORD sub_idx,
                                                IInspectable *owner_comp, struct uwp_rd_bucket *rd_bucket )
{
    struct uwp_element *created = NULL;
    void *conn = NULL;
    BOOL is_uwp_conn = TRUE;
    if (!xbf_data || !xbf_size) return NULL;
    if (owner_comp)
        uwp_qi_component_connector( owner_comp, &conn, &is_uwp_conn );
    uwp_ensure_app_resources_loaded();
    uwp_parse_xbf_internal( xbf_data, xbf_size, owner_comp, conn, is_uwp_conn, uwp_get_app_outer(),
                            (int)sub_idx, NULL, &created, NULL, rd_bucket, FALSE );
    if (conn) IUnknown_Release( (IUnknown *)conn );
    if (!created) return NULL;
    {
        IInspectable *ret = created->outer ? created->outer : &created->IInspectable_iface;
        IInspectable_AddRef( ret );
        return ret;
    }
}

IInspectable *uwp_instantiate_xbf_substream( const BYTE *xbf_data, DWORD xbf_size, DWORD sub_idx, IInspectable *owner_comp )
{
    return uwp_instantiate_xbf_substream_rd( xbf_data, xbf_size, sub_idx, owner_comp, NULL );
}

BOOL uwp_try_load_xbf_component( void *component, void *resourceLocator, void *app_outer )
{
    static int depth = 0;
    void *conn = NULL;
    void *uri_rt = NULL;
    WCHAR uri_str[MAX_PATH] = {0};
    char resolved_path[256] = {0};
    const BYTE *xbf = NULL;
    DWORD xbf_sz = 0;
    BOOL is_uwp_conn = TRUE;

    if (!component || !resourceLocator) return FALSE;
    if (!uwp_qi_component_connector( (IInspectable *)component, &conn, &is_uwp_conn ))
        return FALSE;

    if (SUCCEEDED(IInspectable_QueryInterface( (IInspectable *)resourceLocator, &IID_IUriRuntimeClass_g, &uri_rt )) && uri_rt)
    {
        HSTRING hraw = NULL;
        if (SUCCEEDED(IUriRuntimeClass_get_AbsoluteUri( (IUriRuntimeClass *)uri_rt, &hraw )) && hraw)
        {
            const WCHAR *s = WindowsGetStringRawBuffer( hraw, NULL );
            if (s) lstrcpynW( uri_str, s, MAX_PATH );
            WindowsDeleteString( hraw );
        }
        IInspectable_Release( (IInspectable *)uri_rt );
    }

    if (!uri_str[0] || !uwp_pri_find_xbf_rel( NULL, uri_str, &xbf, &xbf_sz, resolved_path, sizeof(resolved_path) ))
    {
        IUnknown_Release( (IUnknown *)conn );
        return FALSE;
    }

    if (depth > 8)
    {
        IUnknown_Release( (IUnknown *)conn );
        return TRUE;
    }
    depth++;

    TRACE( "uwp_try_load_xbf_component: %s (%lu bytes) on %p (uwp=%d depth=%d)\n",
           debugstr_w(uri_str), (unsigned long)xbf_sz, component, is_uwp_conn, depth );

    if (is_uwp_conn) uwp_ensure_app_resources_loaded();
    uwp_parse_xbf_internal( xbf, xbf_sz, (IInspectable *)component, conn, is_uwp_conn, app_outer,
                            -1, NULL, NULL, resolved_path[0] ? resolved_path : NULL, NULL, FALSE );

    if (is_uwp_conn)
    {
        struct uwp_element *comp_el = uwp_elem_from_any( component );
        if (comp_el)
            uwp_realize_empty_panel_defers( comp_el );
    }

    IUnknown_Release( (IUnknown *)conn );
    depth--;
    return TRUE;
}

float g_layout_scale = 1.0f;
