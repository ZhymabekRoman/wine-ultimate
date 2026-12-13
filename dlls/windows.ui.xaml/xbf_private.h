/* Internal XBF v2 parser / direct single-pass interpreter declarations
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

#ifndef __WINE_XBF_PRIVATE_H
#define __WINE_XBF_PRIVATE_H

#include "uwp_private.h"

/* pri.c */
BOOL uwp_pri_lookup_string( const WCHAR *res_name, WCHAR *out_buf, int out_chars );
void uwp_pri_enum_uid_props( const WCHAR *uid,
                             void (*cb)( const WCHAR *prop_rel, const WCHAR *val, void *user ),
                             void *user );

/* xbf_decode.c */
BOOL xbf_read_uleb( const BYTE *buf, DWORD *io_p, DWORD end_p, DWORD *out_val );
BOOL xbf_get_substream_bounds( const struct xbf_ctx *ctx, DWORD sub_idx,
                               DWORD *out_start, DWORD *out_end, DWORD *out_size );
void uwp_rd_store_stack_val( struct uwp_rd_bucket *b, const WCHAR *key, struct xbf_stack_val *sv );
BOOL xbf_read_value( struct xbf_ctx *ctx, const BYTE *nd, DWORD *io_p, DWORD end_p,
                     int *out_vt, double *out_num, WCHAR *out_str, int out_str_cap, double out_vec4[4] );
void xbf_apply_property( struct xbf_ctx *ctx, struct uwp_element *el, struct xbf_stack_val *sv,
                         WORD pid, int vt, double num, const WCHAR *sval,
                         const double vec4[4], BOOL is_res_ref );
BOOL xbf_read_vsm_defer_header( const BYTE *nodes, DWORD *io_p, DWORD end_p,
                                DWORD def_sub_sz, int *io_prop_sp );
BOOL xbf_read_style_defer_table( struct xbf_ctx *ctx, DWORD *io_p, DWORD end_p,
                                 DWORD def_sub, DWORD def_sub_sz,
                                 struct xbf_stack_val *style_sv, int *io_prop_sp );
BOOL xbf_read_rd_defer_header( const BYTE *nodes, DWORD *io_p, DWORD end_p,
                               DWORD def_sub_sz, struct xbf_rd_table *tbl, int *io_prop_sp );

/* xbf_instantiate.c / xbf_templates.c */
struct xbf_sub_span
{
    DWORD start;
    DWORD end;
    DWORD sz;
};

struct xbf_parsed_ref
{
    WCHAR full_name[128];
    WCHAR short_name[128];
    BOOL  is_resource_path;
};

struct xbf_parsed_hdr
{
    const BYTE *xbf;
    DWORD xbf_sz;
    BOOL  is_uwp_conn;
    BOOL  cached;

    DWORD meta_sz;
    DWORD node_sz;
    const BYTE *nodes;
    DWORD sub_cnt;
    DWORD sub_base;

    WCHAR *str_pool;
    WCHAR **strs;
    DWORD str_cnt;

    struct xbf_type_info *types;
    DWORD type_cnt;

    struct xbf_prop_info *props;
    DWORD prop_cnt;

    struct xbf_sub_span *subs;

    struct xbf_parsed_ref *refs;
    DWORD ref_cnt;
    const WCHAR **res_uris;
    DWORD res_uri_cnt;
    BOOL  refs_scanned;

    LONG   ref;
    UINT64 last_used;

    WCHAR *strs_stk[64];
    struct xbf_type_info types_stk[64];
    struct xbf_prop_info props_stk[64];
    struct xbf_sub_span subs_stk[64];
};

struct xbf_deferred_res
{
    struct uwp_element *el;
    IInspectable *raw;
    WORD pid;
    int vt;
    double num;
    double vec4[4];
    WCHAR sval[128];
    BOOL is_res_ref;
};

struct xbf_exec_ctx
{
    struct xbf_parsed_hdr *hdr;
    struct xbf_ctx ctx;
    struct uwp_element **out_created;
    BOOL reuse_root;
    BOOL winui3_rd_only;
    BOOL refs_applied;
    void *root_binding;
    void *dt_binding;
    int start_defer_cnt;

    BOOL *sub_done;
    BOOL sub_done_stk[64];

    struct xbf_deferred_res *def_res;
    int def_res_cnt;
    int def_res_cap;
    BOOL def_res_heap;
    struct xbf_deferred_res def_res_stk[64];

    struct uwp_element **active_trigs;
    int active_trig_cnt;
    int active_trig_cap;
    BOOL active_trigs_heap;
    struct uwp_element *active_trigs_stk[64];
};

struct xbf_sub_state
{
    struct xbf_exec_ctx *ec;
    struct xbf_ctx *ctx;
    int sub_idx;
    DWORD sub_start;
    DWORD end_p;
    DWORD sub_sz;
    DWORD p;
    const struct xbf_rd_table *rd_tbl;
    struct uwp_element *active_rd_el;
    BOOL vsm_collect;

    struct xbf_stack_val *val_stack;
    DWORD *start_off_stack;
    BOOL *is_rd_stack;
    int val_cap;
    struct xbf_stack_val val_stack_stk[64];
    DWORD start_off_stk[64];
    BOOL is_rd_stk[64];
    int obj_sp;
    int base_sp;
    WORD *prop_stack;
    int prop_cap;
    WORD prop_stack_stk[64];
    int prop_sp;

    struct xbf_stack_val last_popped;
    DWORD last_popped_off;
    BOOL last_popped_is_rd;
    BOOL has_last_popped;
    BOOL root_replaced;   /* op 0x17 already consumed as the root continuation */
};

void xbf_parsed_hdr_release( struct xbf_parsed_hdr *h );
struct xbf_parsed_hdr *xbf_acquire_parsed_hdr( const BYTE *xbf, DWORD xbf_sz,
                                               BOOL is_uwp_conn, BOOL cache_it,
                                               struct xbf_parsed_hdr *stack_hdr );
BOOL xbf_hdr_substream_bounds( const struct xbf_parsed_hdr *h, DWORD sub_idx,
                               DWORD *out_start, DWORD *out_end, DWORD *out_size );
BOOL xbf_sub_seek_next_rd_entry( struct xbf_sub_state *st, DWORD cur_rel_off );
void xbf_exec_apply_root_refs( struct xbf_exec_ctx *ec );
BOOL xbf_exec_push_object( struct xbf_sub_state *st, BYTE op, DWORD cur_rel_off );
BOOL xbf_exec_set_prop( struct xbf_sub_state *st, BYTE op );
void xbf_exec_pop_object( struct xbf_sub_state *st );
BOOL xbf_exec_attach_ops( struct xbf_sub_state *st, BYTE op );
int xbf_exec_meta_ops( struct xbf_sub_state *st, BYTE op, DWORD cur_rel_off );
void xbf_exec_substream( struct xbf_exec_ctx *ec, int sub_idx, BOOL has_initial_root,
                         const struct xbf_rd_table *rd_tbl, struct uwp_element *active_rd_el,
                         BOOL vsm_collect );

#endif /* __WINE_XBF_PRIVATE_H */
