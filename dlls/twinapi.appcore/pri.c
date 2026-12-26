/*
 * PRI v2 ("mrm_pri2") reader for twinapi.appcore.
 *
 * Copyright (C) 2026 Wine Developers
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
#include <string.h>
#include "windef.h"
#include "winbase.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(resources);

#include "wine/winrt_pri.h"

pri_index *pri_load( const WCHAR *path )
{
    return winrt_pri_load( path );
}

void pri_release( pri_index *index )
{
    winrt_pri_release( index );
}

UINT32 pri_top_count( pri_index *index )
{
    return winrt_pri_top_count( index );
}

BOOL pri_top_name( pri_index *index, UINT32 index_, WCHAR *buffer, DWORD len )
{
    return winrt_pri_top_name( index, index_, buffer, len );
}

UINT32 pri_name_count( pri_index *index )
{
    return winrt_pri_name_count( index );
}

BOOL pri_name( pri_index *index, UINT32 index_, WCHAR *buffer, DWORD len )
{
    return winrt_pri_name( index, index_, buffer, len );
}

UINT32 pri_map_count( pri_index *index, const WCHAR *prefix )
{
    return winrt_pri_map_count( index, prefix );
}

BOOL pri_map_fullname( pri_index *index, const WCHAR *prefix, UINT32 i, WCHAR *buffer, DWORD len )
{
    return winrt_pri_map_fullname( index, prefix, i, buffer, len );
}

BOOL pri_map_get( pri_index *index, const WCHAR *prefix, UINT32 i, const pri_qual *ctx, UINT32 ctxcount,
                  WCHAR *name_buf, DWORD name_len, WCHAR **value_out, pri_qual **quals_out, UINT32 *qcount_out )
{
    return winrt_pri_map_get( index, prefix, i, ctx, ctxcount, name_buf, name_len, value_out, quals_out, qcount_out );
}

BOOL pri_lookup( pri_index *index, const WCHAR *key, const pri_qual *ctx, UINT32 ctxcount,
                 WCHAR *name_buf, DWORD name_len, WCHAR **value_out, pri_qual **quals_out, UINT32 *qcount_out )
{
    return winrt_pri_lookup( index, key, ctx, ctxcount, name_buf, name_len, value_out, quals_out, qcount_out );
}

void pri_free_result( WCHAR *value, pri_qual *quals )
{
    winrt_pri_free_result( value, quals );
}

INT WINAPI WINE_twinapi_test_pri_qual_score( const WCHAR *type, const WCHAR *value,
                                             const WCHAR *ctx_name, const WCHAR *ctx_value )
{
    pri_qual ctx[1];
    UINT32 ctxcount = 0;

    if (ctx_name && ctx_name[0])
    {
        ctx[0].name = (WCHAR *)ctx_name;
        ctx[0].value = (WCHAR *)ctx_value;
        ctxcount = 1;
    }
    return winrt_pri_qualifier_score( ctx, ctxcount, type, value );
}

BOOL WINAPI WINE_twinapi_test_pri_pick( const WCHAR *ctx_lang, const WCHAR *ctx_altform,
                                        DWORD *new_best, DWORD *old_best )
{
    static struct winrt_pri_qualinfo quals[4] =
    {
        { L"Language", L"en-US", 0 },
        { L"Language", L"en",    0 },
        { L"AltForm",  L"long",  1 },
        { L"Language", L"fr",    0 },
    };
    static WORD idx_tbl[4] = { 0, 1, 2, 3 };
    static WORD qset_first[4] = { 0, 1, 2, 3 };
    static WORD qset_n[4] = { 1, 1, 1, 1 };
    static WORD dec_first[1] = { 0 };
    static WORD dec_n[1] = { 4 };
    struct pri_index idx = { 0 };
    pri_qual ctx[2];
    UINT32 nctx = 0, best = 0xffffffff, best_qs = 0xffffffff, j, old = 0xffffffff;

    idx.quals = quals;
    idx.qual_count = 4;
    idx.idx_tbl = idx_tbl;
    idx.qset_first = qset_first;
    idx.qset_n = qset_n;
    idx.qset_count = 4;
    idx.dec_first = dec_first;
    idx.dec_n = dec_n;
    idx.dec_count = 1;
    idx.cand_count = 4;

    if (ctx_lang && ctx_lang[0])
    {
        ctx[nctx].name = (WCHAR *)L"Language";
        ctx[nctx].value = (WCHAR *)ctx_lang;
        nctx++;
    }
    if (ctx_altform && ctx_altform[0])
    {
        ctx[nctx].name = (WCHAR *)L"AltForm";
        ctx[nctx].value = (WCHAR *)ctx_altform;
        nctx++;
    }

    for (j = 0; j < dec_n[0]; j++)
    {
        WORD qs_idx = idx_tbl[dec_first[0] + j];
        if (best == 0xffffffff || winrt_pri_better_cand( &idx, (WORD)best_qs, qs_idx, ctx, nctx ))
        {
            best = j;
            best_qs = qs_idx;
        }
    }
    old = best;
    best = winrt_pri_pick_candidate( &idx, 0, 0, ctx, nctx );
    if (new_best) *new_best = best;
    if (old_best) *old_best = old;
    return best == old;
}
