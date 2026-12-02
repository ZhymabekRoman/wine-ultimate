/*
 * Extensible Storage Engine (esent.dll) cursor & record operations
 *
 * Copyright 2026 Wine project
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

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "esent_private.h"
#include "winnls.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(esent);

void esent_free_row( struct esent_row *row )
{
    unsigned long i;
    if (!row) return;
    for (i = 0; i < row->cell_cnt; i++)
        HeapFree( GetProcessHeap(), 0, row->cells[i].data );
    memset( row, 0, sizeof(*row) );
}

static BOOL copy_row( struct esent_row *dst, const struct esent_row *src )
{
    unsigned long i;
    memset( dst, 0, sizeof(*dst) );
    dst->used = src->used;
    dst->bookmark = src->bookmark;
    dst->cell_cnt = src->cell_cnt;
    for (i = 0; i < src->cell_cnt; i++)
    {
        dst->cells[i].colid = src->cells[i].colid;
        dst->cells[i].len = src->cells[i].len;
        dst->cells[i].non_null = src->cells[i].non_null;
        if (src->cells[i].data && src->cells[i].len)
        {
            dst->cells[i].data = HeapAlloc( GetProcessHeap(), 0, src->cells[i].len );
            if (!dst->cells[i].data)
            {
                esent_free_row( dst );
                return FALSE;
            }
            memcpy( dst->cells[i].data, src->cells[i].data, src->cells[i].len );
        }
    }
    return TRUE;
}

static struct esent_cell *find_cell( struct esent_row *row, JET_COLUMNID colid )
{
    unsigned long i;
    for (i = 0; i < row->cell_cnt; i++)
        if (row->cells[i].colid == colid) return &row->cells[i];
    return NULL;
}

static int find_next_live_row( const struct esent_table *tbl, int start, int dir )
{
    int idx = start;
    while (idx >= 0 && idx < (int)tbl->row_cnt)
    {
        if (tbl->rows[idx].used) return idx;
        idx += dir;
    }
    return -1;
}

JET_ERR WINAPI JetPrepareUpdate( JET_SESID sesid, JET_TABLEID tableid, unsigned long prep )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;

    TRACE( "sesid %Iu, tableid %Iu, prep %lu\n", sesid, tableid, prep );
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    esent_free_row( &cur->staging );
    if (prep == JET_prepCancel)
    {
        cur->prep_mode = -1;
        LeaveCriticalSection( &g_esent_cs );
        return JET_errSuccess;
    }
    if (prep == JET_prepReplace)
    {
        if (cur->cur_row < 0 || cur->cur_row >= (int)tbl->row_cnt || !tbl->rows[cur->cur_row].used)
        {
            cur->prep_mode = -1;
            LeaveCriticalSection( &g_esent_cs );
            return JET_errNoCurrentRecord;
        }
        if (!copy_row( &cur->staging, &tbl->rows[cur->cur_row] ))
        {
            cur->prep_mode = -1;
            LeaveCriticalSection( &g_esent_cs );
            return JET_errOutOfMemory;
        }
    }
    else
    {
        unsigned long i;
        cur->staging.used = TRUE;
        for (i = 0; i < tbl->col_cnt; i++)
        {
            if (tbl->cols[i].grbit & JET_bitColumnAutoincrement)
            {
                LONG val = tbl->next_autoinc;
                struct esent_cell *c = &cur->staging.cells[cur->staging.cell_cnt++];
                c->colid = tbl->cols[i].id;
                c->data = HeapAlloc( GetProcessHeap(), 0, sizeof(val) );
                if (!c->data)
                {
                    esent_free_row( &cur->staging );
                    cur->prep_mode = -1;
                    LeaveCriticalSection( &g_esent_cs );
                    return JET_errOutOfMemory;
                }
                memcpy( c->data, &val, sizeof(val) );
                c->len = sizeof(val);
                c->non_null = TRUE;
            }
            else if (tbl->cols[i].def_val && tbl->cols[i].def_len)
            {
                struct esent_cell *c = &cur->staging.cells[cur->staging.cell_cnt++];
                c->colid = tbl->cols[i].id;
                c->data = HeapAlloc( GetProcessHeap(), 0, tbl->cols[i].def_len );
                if (!c->data)
                {
                    esent_free_row( &cur->staging );
                    cur->prep_mode = -1;
                    LeaveCriticalSection( &g_esent_cs );
                    return JET_errOutOfMemory;
                }
                memcpy( c->data, tbl->cols[i].def_val, tbl->cols[i].def_len );
                c->len = tbl->cols[i].def_len;
                c->non_null = TRUE;
            }
        }
    }
    cur->prep_mode = (int)prep;
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

static JET_ERR jet_set_column_locked( struct esent_table *tbl, struct esent_cursor *cur, JET_COLUMNID columnid,
                                      const void *pv_data, unsigned long cb_data, JET_GRBIT grbit, const JET_SETINFO *setinfo )
{
    struct esent_cell *cell;
    unsigned long ib_lv = setinfo ? setinfo->ibLongValue : 0;
    BYTE *buf = NULL;

    if (cur->prep_mode < 0) return JET_errUpdateNotPrepared;
    cell = find_cell( &cur->staging, columnid );
    if (!cell)
    {
        if (cur->staging.cell_cnt >= JET_MAX_COLS) return JET_errOutOfMemory;
        cell = &cur->staging.cells[cur->staging.cell_cnt++];
        memset( cell, 0, sizeof(*cell) );
        cell->colid = columnid;
    }

    if (grbit & JET_bitSetSizeLV)
    {
        unsigned long new_len = 0;
        if (!pv_data || cb_data < sizeof(unsigned long)) return JET_errInvalidParameter;
        memcpy( &new_len, pv_data, sizeof(new_len) );
        if (new_len == 0)
        {
            HeapFree( GetProcessHeap(), 0, cell->data );
            cell->data = NULL;
            cell->len = 0;
            cell->non_null = TRUE;
        }
        else
        {
            buf = cell->data
                ? HeapReAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, cell->data, new_len )
                : HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, new_len );
            if (!buf) return JET_errOutOfMemory;
            cell->data = buf;
            cell->len = new_len;
            cell->non_null = TRUE;
        }
        return JET_errSuccess;
    }

    if (grbit & JET_bitSetAppendLV)
    {
        if (pv_data && cb_data)
        {
            unsigned long new_len;
            if (cb_data > ULONG_MAX - cell->len) return JET_errOutOfMemory;
            new_len = cell->len + cb_data;
            buf = cell->data
                ? HeapReAlloc( GetProcessHeap(), 0, cell->data, new_len )
                : HeapAlloc( GetProcessHeap(), 0, new_len );
            if (!buf) return JET_errOutOfMemory;
            memcpy( buf + cell->len, pv_data, cb_data );
            cell->data = buf;
            cell->len = new_len;
            cell->non_null = TRUE;
        }
        return JET_errSuccess;
    }

    if (grbit & JET_bitSetOverwriteLV)
    {
        if (ib_lv > cell->len) return JET_errColumnNoChunk;
        if (pv_data && cb_data)
        {
            unsigned long end_pos;
            if (cb_data > ULONG_MAX - ib_lv) return JET_errOutOfMemory;
            end_pos = ib_lv + cb_data;
            if (end_pos > cell->len)
            {
                buf = cell->data
                    ? HeapReAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, cell->data, end_pos )
                    : HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, end_pos );
                if (!buf) return JET_errOutOfMemory;
                cell->data = buf;
                cell->len = end_pos;
            }
            memcpy( cell->data + ib_lv, pv_data, cb_data );
            cell->non_null = TRUE;
        }
        return JET_errSuccess;
    }

    if (grbit & JET_bitSetRevertToDefault)
    {
        unsigned long i;
        HeapFree( GetProcessHeap(), 0, cell->data );
        cell->data = NULL;
        cell->len = 0;
        cell->non_null = FALSE;
        for (i = 0; i < tbl->col_cnt; i++)
        {
            if (tbl->cols[i].id == columnid && tbl->cols[i].def_val && tbl->cols[i].def_len)
            {
                cell->data = HeapAlloc( GetProcessHeap(), 0, tbl->cols[i].def_len );
                if (!cell->data) return JET_errOutOfMemory;
                memcpy( cell->data, tbl->cols[i].def_val, tbl->cols[i].def_len );
                cell->len = tbl->cols[i].def_len;
                cell->non_null = TRUE;
                break;
            }
        }
        return JET_errSuccess;
    }

    if (pv_data && cb_data)
    {
        buf = HeapAlloc( GetProcessHeap(), 0, cb_data );
        if (!buf) return JET_errOutOfMemory;
        memcpy( buf, pv_data, cb_data );
    }
    HeapFree( GetProcessHeap(), 0, cell->data );
    cell->data = buf;
    cell->len = buf ? cb_data : 0;
    cell->non_null = (buf != NULL) || ((grbit & JET_bitSetZeroLength) != 0);
    return JET_errSuccess;
}

JET_ERR WINAPI JetSetColumn( JET_SESID sesid, JET_TABLEID tableid, JET_COLUMNID columnid,
                             const void *pv_data, unsigned long cb_data, JET_GRBIT grbit, JET_SETINFO *setinfo )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;
    JET_ERR err;

    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    err = tbl ? jet_set_column_locked( tbl, cur, columnid, pv_data, cb_data, grbit, setinfo ) : JET_errInvalidTableId;
    LeaveCriticalSection( &g_esent_cs );
    return err;
}

JET_ERR WINAPI JetSetColumns( JET_SESID sesid, JET_TABLEID tableid, JET_SETCOLUMN *cols, unsigned long count )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;
    unsigned long i;
    JET_ERR err = JET_errSuccess;

    if (!cols && count) return JET_errInvalidParameter;
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    for (i = 0; i < count; i++)
    {
        JET_SETINFO si = { sizeof(si), cols[i].ibLongValue, cols[i].itagSequence };
        cols[i].err = jet_set_column_locked( tbl, cur, cols[i].columnid, cols[i].pvData,
                                             cols[i].cbData, cols[i].grbit, &si );
        if (cols[i].err < 0 && err == JET_errSuccess) err = cols[i].err;
    }
    LeaveCriticalSection( &g_esent_cs );
    return err;
}

static BOOL check_unique_key_duplicate( const struct esent_table *tbl, const struct esent_row *cand, int skip_row );

JET_ERR WINAPI JetUpdate( JET_SESID sesid, JET_TABLEID tableid, void *bookmark,
                          unsigned long cb_bookmark, unsigned long *cb_actual )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;
    unsigned long bm;
    int skip_row = -1;

    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    if (cur->prep_mode < 0)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errUpdateNotPrepared;
    }
    if (bookmark && cb_bookmark < sizeof(bm))
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errBufferTooSmall;
    }
    if (cur->prep_mode == JET_prepReplace && cur->cur_row >= 0 && cur->cur_row < (int)tbl->row_cnt)
        skip_row = cur->cur_row;
    if (check_unique_key_duplicate( tbl, &cur->staging, skip_row ))
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errKeyDuplicate;
    }
    if (skip_row >= 0)
    {
        bm = tbl->rows[skip_row].bookmark;
        esent_free_row( &tbl->rows[skip_row] );
        tbl->rows[skip_row] = cur->staging;
        tbl->rows[skip_row].bookmark = bm;
        tbl->rows[skip_row].used = TRUE;
    }
    else
    {
        unsigned long i;
        if (tbl->row_cnt >= tbl->row_cap)
        {
            unsigned long new_cap = tbl->row_cap ? tbl->row_cap * 2 : 32;
            struct esent_row *nr = tbl->rows
                ? HeapReAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, tbl->rows, new_cap * sizeof(*nr) )
                : HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, new_cap * sizeof(*nr) );
            if (!nr)
            {
                LeaveCriticalSection( &g_esent_cs );
                return JET_errOutOfMemory;
            }
            tbl->rows = nr;
            tbl->row_cap = new_cap;
        }
        for (i = 0; i < tbl->col_cnt; i++)
        {
            if (tbl->cols[i].grbit & JET_bitColumnAutoincrement)
            {
                struct esent_cell *ac = find_cell( &cur->staging, tbl->cols[i].id );
                if (ac && ac->data && ac->len == sizeof(LONG))
                {
                    LONG v = tbl->next_autoinc++;
                    memcpy( ac->data, &v, sizeof(v) );
                }
            }
        }
        bm = ++tbl->next_bookmark;
        cur->staging.bookmark = bm;
        cur->staging.used = TRUE;
        tbl->rows[tbl->row_cnt] = cur->staging;
        cur->cur_row = (int)tbl->row_cnt;
        tbl->row_cnt++;
    }
    cur->cur_bookmark = bm;
    memset( &cur->staging, 0, sizeof(cur->staging) );
    cur->prep_mode = -1;
    if (cb_actual) *cb_actual = sizeof(bm);
    if (bookmark) memcpy( bookmark, &bm, sizeof(bm) );
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetUpdate2( JET_SESID sesid, JET_TABLEID tableid, void *bookmark,
                           unsigned long cb_bookmark, unsigned long *cb_actual, JET_GRBIT grbit )
{
    return JetUpdate( sesid, tableid, bookmark, cb_bookmark, cb_actual );
}

JET_ERR WINAPI JetDelete( JET_SESID sesid, JET_TABLEID tableid )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;

    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    if (cur->cur_row < 0 || cur->cur_row >= (int)tbl->row_cnt || !tbl->rows[cur->cur_row].used)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errNoCurrentRecord;
    }
    esent_free_row( &tbl->rows[cur->cur_row] );
    cur->cur_row = find_next_live_row( tbl, cur->cur_row + 1, 1 );
    cur->cur_bookmark = (cur->cur_row >= 0) ? tbl->rows[cur->cur_row].bookmark : 0;
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

static JET_ERR jet_retrieve_column_locked( struct esent_table *tbl, struct esent_cursor *cur, JET_COLUMNID columnid,
                                           void *pv_data, unsigned long cb_data, unsigned long *cb_actual,
                                           JET_GRBIT grbit, const JET_RETINFO *retinfo )
{
    struct esent_row *row;
    struct esent_cell *cell;
    const BYTE *src_data = NULL;
    unsigned long src_len = 0;
    unsigned long off, rem, copy_len, i;
    BOOL col_found = FALSE;

    if (cb_actual) *cb_actual = 0;
    for (i = 0; i < tbl->col_cnt; i++)
    {
        if (tbl->cols[i].id == columnid)
        {
            col_found = TRUE;
            break;
        }
    }
    if (!col_found) return JET_errColumnNotFound;
    if ((grbit & JET_bitRetrieveCopy) && cur->prep_mode >= 0)
    {
        row = &cur->staging;
    }
    else
    {
        if (cur->cur_row < 0 || cur->cur_row >= (int)tbl->row_cnt || !tbl->rows[cur->cur_row].used)
            return JET_errNoCurrentRecord;
        row = &tbl->rows[cur->cur_row];
    }
    cell = find_cell( row, columnid );
    if (cell && cell->non_null)
    {
        src_data = cell->data;
        src_len = cell->len;
    }
    else if (!cell && !(grbit & JET_bitRetrieveIgnoreDefault))
    {
        if (tbl->cols[i].def_val && tbl->cols[i].def_len)
        {
            src_data = tbl->cols[i].def_val;
            src_len = tbl->cols[i].def_len;
        }
        if (!src_data) return JET_wrnColumnNull;
    }
    else
    {
        return JET_wrnColumnNull;
    }

    off = retinfo ? retinfo->ibLongValue : 0;
    rem = (off < src_len) ? (src_len - off) : 0;
    if (cb_actual) *cb_actual = rem;
    copy_len = rem < cb_data ? rem : cb_data;
    if (pv_data && src_data && copy_len) memcpy( pv_data, src_data + off, copy_len );
    return (rem > cb_data) ? JET_wrnBufferTruncated : JET_errSuccess;
}

JET_ERR WINAPI JetRetrieveColumn( JET_SESID sesid, JET_TABLEID tableid, JET_COLUMNID columnid,
                                  void *pv_data, unsigned long cb_data, unsigned long *cb_actual,
                                  JET_GRBIT grbit, JET_RETINFO *retinfo )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;
    JET_ERR err;

    if (cb_actual) *cb_actual = 0;
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    err = tbl ? jet_retrieve_column_locked( tbl, cur, columnid, pv_data, cb_data, cb_actual, grbit, retinfo )
              : JET_errInvalidTableId;
    LeaveCriticalSection( &g_esent_cs );
    TRACE( "sesid %Iu, tableid %Iu, col %lu, cb %lu -> err %ld\n", sesid, tableid, columnid, cb_data, err );
    return err;
}

JET_ERR WINAPI JetRetrieveColumns( JET_SESID sesid, JET_TABLEID tableid, JET_RETRIEVECOLUMN *cols, unsigned long count )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;
    unsigned long i;
    JET_ERR err = JET_errSuccess;

    if (!cols && count) return JET_errInvalidParameter;
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    for (i = 0; i < count; i++)
    {
        JET_RETINFO ri = { sizeof(ri), cols[i].ibLongValue, cols[i].itagSequence, 0 };
        cols[i].err = jet_retrieve_column_locked( tbl, cur, cols[i].columnid, cols[i].pvData,
                                                  cols[i].cbData, &cols[i].cbActual, cols[i].grbit, &ri );
        if (cols[i].err < 0 && err >= 0) err = cols[i].err;
        else if (cols[i].err > 0 && err == JET_errSuccess) err = cols[i].err;
    }
    LeaveCriticalSection( &g_esent_cs );
    return err;
}

void esent_free_search_key( struct esent_search_key *sk )
{
    unsigned long i;
    if (!sk) return;
    for (i = 0; i < sk->seg_cnt; i++)
        HeapFree( GetProcessHeap(), 0, sk->segs[i].data );
    memset( sk, 0, sizeof(*sk) );
}

static BOOL copy_search_key( struct esent_search_key *dst, const struct esent_search_key *src )
{
    unsigned long i;
    esent_free_search_key( dst );
    dst->seg_cnt = src->seg_cnt;
    dst->valid = src->valid;
    for (i = 0; i < src->seg_cnt; i++)
    {
        dst->segs[i].len = src->segs[i].len;
        dst->segs[i].is_null = src->segs[i].is_null;
        dst->segs[i].grbit = src->segs[i].grbit;
        if (src->segs[i].data && src->segs[i].len)
        {
            dst->segs[i].data = HeapAlloc( GetProcessHeap(), 0, src->segs[i].len );
            if (!dst->segs[i].data)
            {
                esent_free_search_key( dst );
                return FALSE;
            }
            memcpy( dst->segs[i].data, src->segs[i].data, src->segs[i].len );
        }
    }
    return TRUE;
}

static const struct esent_col *find_col_def( const struct esent_table *tbl, JET_COLUMNID colid )
{
    unsigned long i;
    for (i = 0; i < tbl->col_cnt; i++)
        if (tbl->cols[i].id == colid) return &tbl->cols[i];
    return NULL;
}

static const struct esent_index *get_cursor_index( const struct esent_table *tbl, const struct esent_cursor *cur )
{
    unsigned long i;
    if (cur->cur_index[0])
    {
        for (i = 0; i < tbl->idx_cnt; i++)
            if (!wcsicmp( tbl->indexes[i].name, cur->cur_index )) return &tbl->indexes[i];
    }
    for (i = 0; i < tbl->idx_cnt; i++)
        if (tbl->indexes[i].grbit & JET_bitIndexPrimary) return &tbl->indexes[i];
    return tbl->idx_cnt ? &tbl->indexes[0] : NULL;
}

static int compare_typed( const struct esent_col *col,
                          const BYTE *a, unsigned long alen, BOOL anull,
                          const BYTE *b, unsigned long blen, BOOL bnull,
                          BOOL nulls_high, BOOL prefix )
{
    int cmp;
    if (anull && bnull) return 0;
    if (anull) return nulls_high ? 1 : -1;
    if (bnull) return nulls_high ? -1 : 1;

    switch (col ? col->coltyp : JET_coltypBinary)
    {
    case JET_coltypBit:
    case JET_coltypUnsignedByte:
    {
        BYTE va = (alen >= 1 && a) ? a[0] : 0;
        BYTE vb = (blen >= 1 && b) ? b[0] : 0;
        return (va > vb) - (va < vb);
    }
    case JET_coltypShort:
    {
        SHORT va = 0, vb = 0;
        if (alen >= 2 && a) memcpy( &va, a, 2 );
        if (blen >= 2 && b) memcpy( &vb, b, 2 );
        return (va > vb) - (va < vb);
    }
    case JET_coltypUnsignedShort:
    {
        USHORT va = 0, vb = 0;
        if (alen >= 2 && a) memcpy( &va, a, 2 );
        if (blen >= 2 && b) memcpy( &vb, b, 2 );
        return (va > vb) - (va < vb);
    }
    case JET_coltypLong:
    {
        LONG va = 0, vb = 0;
        if (alen >= 4 && a) memcpy( &va, a, 4 );
        if (blen >= 4 && b) memcpy( &vb, b, 4 );
        return (va > vb) - (va < vb);
    }
    case JET_coltypUnsignedLong:
    {
        ULONG va = 0, vb = 0;
        if (alen >= 4 && a) memcpy( &va, a, 4 );
        if (blen >= 4 && b) memcpy( &vb, b, 4 );
        return (va > vb) - (va < vb);
    }
    case JET_coltypCurrency:
    case JET_coltypLongLong:
    {
        LONGLONG va = 0, vb = 0;
        if (alen >= 8 && a) memcpy( &va, a, 8 );
        if (blen >= 8 && b) memcpy( &vb, b, 8 );
        return (va > vb) - (va < vb);
    }
    case JET_coltypIEEESingle:
    {
        float va = 0.0f, vb = 0.0f;
        if (alen >= 4 && a) memcpy( &va, a, 4 );
        if (blen >= 4 && b) memcpy( &vb, b, 4 );
        return (va > vb) - (va < vb);
    }
    case JET_coltypIEEEDouble:
    case JET_coltypDateTime:
    {
        double va = 0.0, vb = 0.0;
        if (alen >= 8 && a) memcpy( &va, a, 8 );
        if (blen >= 8 && b) memcpy( &vb, b, 8 );
        return (va > vb) - (va < vb);
    }
    case JET_coltypText:
    case JET_coltypLongText:
        if (col->cp == 1200)
        {
            unsigned long ac = alen / sizeof(WCHAR), bc = blen / sizeof(WCHAR), mc;
            const WCHAR *wa = (const WCHAR *)a, *wb = (const WCHAR *)b;
            while (ac > 0 && wa && wa[ac - 1] == 0) ac--;
            while (bc > 0 && wb && wb[bc - 1] == 0) bc--;
            mc = ac < bc ? ac : bc;
            if (mc > 0)
            {
                cmp = CompareStringOrdinal( wa, (int)mc, wb, (int)mc, TRUE ) - CSTR_EQUAL;
                if (cmp != 0) return cmp;
            }
            if (prefix && ac >= bc) return 0;
            return (ac > bc) - (ac < bc);
        }
        else
        {
            unsigned long ac = alen, bc = blen, mc;
            const char *sa = (const char *)a, *sb = (const char *)b;
            while (ac > 0 && sa && sa[ac - 1] == 0) ac--;
            while (bc > 0 && sb && sb[bc - 1] == 0) bc--;
            mc = ac < bc ? ac : bc;
            if (mc > 0)
            {
                cmp = _strnicmp( sa, sb, mc );
                if (cmp != 0) return cmp;
            }
            if (prefix && ac >= bc) return 0;
            return (ac > bc) - (ac < bc);
        }
    default:
    {
        unsigned long ml = alen < blen ? alen : blen;
        if (ml > 0)
        {
            cmp = memcmp( a, b, ml );
            if (cmp != 0) return cmp;
        }
        if (prefix && alen >= blen) return 0;
        return (alen > blen) - (alen < blen);
    }
    }
}

static void get_row_col( const struct esent_table *tbl, const struct esent_row *row,
                         JET_COLUMNID colid, const BYTE **data, unsigned long *len, BOOL *is_null )
{
    unsigned long i;
    for (i = 0; i < row->cell_cnt; i++)
    {
        if (row->cells[i].colid == colid)
        {
            *data = row->cells[i].data;
            *len = row->cells[i].len;
            *is_null = !row->cells[i].non_null;
            return;
        }
    }
    for (i = 0; i < tbl->col_cnt; i++)
    {
        if (tbl->cols[i].id == colid && tbl->cols[i].def_val && tbl->cols[i].def_len)
        {
            *data = tbl->cols[i].def_val;
            *len = tbl->cols[i].def_len;
            *is_null = FALSE;
            return;
        }
    }
    *data = NULL;
    *len = 0;
    *is_null = TRUE;
}

static int compare_row_ptrs_by_index( const struct esent_table *tbl, const struct esent_index *idx,
                                      const struct esent_row *ra, const struct esent_row *rb )
{
    if (idx && idx->seg_cnt > 0)
    {
        unsigned long i;
        BOOL nh = (idx->grbit & JET_bitIndexSortNullsHigh) != 0;
        for (i = 0; i < idx->seg_cnt; i++)
        {
            const struct esent_col *col = find_col_def( tbl, idx->segs[i].colid );
            const BYTE *da, *db;
            unsigned long la, lb;
            BOOL na, nb;
            int cmp;
            get_row_col( tbl, ra, idx->segs[i].colid, &da, &la, &na );
            get_row_col( tbl, rb, idx->segs[i].colid, &db, &lb, &nb );
            cmp = compare_typed( col, da, la, na, db, lb, nb, nh, FALSE );
            if (idx->segs[i].desc) cmp = -cmp;
            if (cmp != 0) return cmp;
        }
    }
    return 0;
}

static int compare_rows_by_index( const struct esent_table *tbl, const struct esent_index *idx,
                                  int ra, int rb )
{
    int cmp = compare_row_ptrs_by_index( tbl, idx, &tbl->rows[ra], &tbl->rows[rb] );
    if (cmp != 0) return cmp;
    return (tbl->rows[ra].bookmark > tbl->rows[rb].bookmark) - (tbl->rows[ra].bookmark < tbl->rows[rb].bookmark);
}

static BOOL check_unique_key_duplicate( const struct esent_table *tbl, const struct esent_row *cand, int skip_row )
{
    unsigned long i, r;
    for (i = 0; i < tbl->idx_cnt; i++)
    {
        const struct esent_index *idx = &tbl->indexes[i];
        if (!(idx->grbit & (JET_bitIndexUnique | JET_bitIndexPrimary)) || !idx->seg_cnt) continue;
        for (r = 0; r < tbl->row_cnt; r++)
        {
            if ((int)r == skip_row || !tbl->rows[r].used) continue;
            if (compare_row_ptrs_by_index( tbl, idx, cand, &tbl->rows[r] ) == 0)
                return TRUE;
        }
    }
    return FALSE;
}

static int compare_row_to_key( const struct esent_table *tbl, const struct esent_index *idx,
                               int row_idx, const struct esent_search_key *sk )
{
    unsigned long i, limit;
    BOOL nh;

    if (!sk || !sk->seg_cnt) return 0;
    if (!idx || !idx->seg_cnt)
    {
        /* Fallback when no index segments are defined: compare first cell */
        const struct esent_row *r = &tbl->rows[row_idx];
        const BYTE *da = (r->cell_cnt > 0) ? r->cells[0].data : NULL;
        unsigned long la = (r->cell_cnt > 0) ? r->cells[0].len : 0;
        BOOL na = (r->cell_cnt == 0) || !r->cells[0].non_null;
        return compare_typed( NULL, da, la, na, sk->segs[0].data, sk->segs[0].len, sk->segs[0].is_null, FALSE, FALSE );
    }

    nh = (idx->grbit & JET_bitIndexSortNullsHigh) != 0;
    limit = sk->seg_cnt < idx->seg_cnt ? sk->seg_cnt : idx->seg_cnt;
    for (i = 0; i < limit; i++)
    {
        const struct esent_col *col = find_col_def( tbl, idx->segs[i].colid );
        const BYTE *da;
        unsigned long la;
        BOOL na;
        JET_GRBIT kg = sk->segs[i].grbit;
        BOOL prefix = (kg & (JET_bitStrLimit | JET_bitSubStrLimit |
                             JET_bitPartialColumnStartLimit | JET_bitPartialColumnEndLimit)) != 0;
        int cmp;

        get_row_col( tbl, &tbl->rows[row_idx], idx->segs[i].colid, &da, &la, &na );
        cmp = compare_typed( col, da, la, na, sk->segs[i].data, sk->segs[i].len, sk->segs[i].is_null, nh, prefix );
        if (idx->segs[i].desc) cmp = -cmp;
        if (cmp != 0) return cmp;

        if (i + 1 == limit)
        {
            if ((kg & (JET_bitFullColumnEndLimit | JET_bitPartialColumnEndLimit | JET_bitStrLimit | JET_bitSubStrLimit)) &&
                (sk->seg_cnt < idx->seg_cnt || prefix))
                return -1;
            if ((kg & (JET_bitFullColumnStartLimit | JET_bitPartialColumnStartLimit)) &&
                (sk->seg_cnt < idx->seg_cnt || prefix))
                return 1;
        }
    }
    return 0;
}

static void sort_view_idx( const struct esent_table *tbl, const struct esent_index *idx, int *view, int lo, int hi )
{
    int i = lo, j = hi, pivot = view[(lo + hi) / 2];
    while (i <= j)
    {
        while (compare_rows_by_index( tbl, idx, view[i], pivot ) < 0) i++;
        while (compare_rows_by_index( tbl, idx, view[j], pivot ) > 0) j--;
        if (i <= j)
        {
            int tmp = view[i];
            view[i] = view[j];
            view[j] = tmp;
            i++;
            j--;
        }
    }
    if (lo < j) sort_view_idx( tbl, idx, view, lo, j );
    if (i < hi) sort_view_idx( tbl, idx, view, i, hi );
}

static int *build_index_view( const struct esent_table *tbl, const struct esent_index *idx, unsigned long *out_cnt )
{
    int *view;
    unsigned long i, cnt = 0;

    *out_cnt = 0;
    if (!tbl->row_cnt) return NULL;
    view = HeapAlloc( GetProcessHeap(), 0, tbl->row_cnt * sizeof(int) );
    if (!view) return NULL;
    for (i = 0; i < tbl->row_cnt; i++)
        if (tbl->rows[i].used) view[cnt++] = (int)i;
    if (cnt > 1)
        sort_view_idx( tbl, idx, view, 0, (int)cnt - 1 );
    *out_cnt = cnt;
    return view;
}

static BOOL row_in_cursor_range( const struct esent_table *tbl, const struct esent_cursor *cur, int row_idx )
{
    const struct esent_index *idx;
    int cmp;

    if (!cur->range_active || !cur->range_key.valid) return TRUE;
    idx = get_cursor_index( tbl, cur );
    cmp = compare_row_to_key( tbl, idx, row_idx, &cur->range_key );
    if (cur->range_upper)
        return cur->range_inclusive ? (cmp <= 0) : (cmp < 0);
    return cur->range_inclusive ? (cmp >= 0) : (cmp > 0);
}

JET_ERR WINAPI JetMove( JET_SESID sesid, JET_TABLEID tableid, LONG c_row, JET_GRBIT grbit )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;
    const struct esent_index *idx;
    int *view;
    unsigned long cnt = 0, i;
    int pos = -1, target_pos = -1, target_row = -1;

    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    idx = get_cursor_index( tbl, cur );
    view = build_index_view( tbl, idx, &cnt );
    if (view && cur->range_active)
    {
        unsigned long rcnt = 0;
        for (i = 0; i < cnt; i++)
            if (row_in_cursor_range( tbl, cur, view[i] ))
                view[rcnt++] = view[i];
        cnt = rcnt;
    }
    if (!view || !cnt)
    {
        HeapFree( GetProcessHeap(), 0, view );
        cur->cur_row = -1;
        cur->cur_bookmark = 0;
        if (cur->range_instant) cur->range_active = FALSE;
        LeaveCriticalSection( &g_esent_cs );
        return JET_errNoCurrentRecord;
    }
    for (i = 0; i < cnt; i++)
    {
        if (view[i] == cur->cur_row && tbl->rows[view[i]].used) { pos = (int)i; break; }
    }
    if (pos < 0 && cur->cur_row >= 0 && !tbl->rows[cur->cur_row].used && cur->cur_bookmark)
    {
        int next_idx = (int)cnt;
        for (i = 0; i < cnt; i++)
        {
            if (tbl->rows[view[i]].bookmark > cur->cur_bookmark)
            {
                next_idx = (int)i;
                break;
            }
        }
        if (c_row == JET_MoveFirst) target_pos = 0;
        else if (c_row == JET_MoveLast) target_pos = (int)cnt - 1;
        else if (c_row > 0) target_pos = next_idx + (int)(c_row - 1);
        else if (c_row < 0) target_pos = next_idx + (int)c_row;
        else target_pos = -1;
    }
    else
    {
        if (c_row == JET_MoveFirst) target_pos = 0;
        else if (c_row == JET_MoveLast) target_pos = (int)cnt - 1;
        else if (c_row == 0) target_pos = pos;
        else if (c_row > 0) target_pos = (pos < 0) ? (int)(c_row - 1) : (pos + (int)c_row);
        else target_pos = (pos < 0) ? ((int)cnt + (int)c_row) : (pos + (int)c_row);
    }

    if (target_pos >= 0 && target_pos < (int)cnt)
        target_row = view[target_pos];
    else if (cur->range_instant)
        cur->range_active = FALSE;

    HeapFree( GetProcessHeap(), 0, view );
    cur->cur_row = target_row;
    cur->cur_bookmark = (target_row >= 0) ? tbl->rows[target_row].bookmark : 0;
    LeaveCriticalSection( &g_esent_cs );
    TRACE( "sesid %Iu, tableid %Iu, c_row %ld -> row %d\n", sesid, tableid, c_row, target_row );
    return (target_row >= 0) ? JET_errSuccess : JET_errNoCurrentRecord;
}

JET_ERR WINAPI JetMakeKey( JET_SESID sesid, JET_TABLEID tableid, const void *data, unsigned long cb_data, JET_GRBIT grbit )
{
    struct esent_cursor *cur = NULL;
    struct esent_search_seg *seg;

    EnterCriticalSection( &g_esent_cs );
    if (!esent_get_cursor_table( tableid, &cur ))
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    if (grbit & JET_bitNewKey)
        esent_free_search_key( &cur->key );
    if (cur->key.seg_cnt >= JET_MAX_KEY_SEGS)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errOutOfMemory;
    }
    seg = &cur->key.segs[cur->key.seg_cnt++];
    memset( seg, 0, sizeof(*seg) );
    seg->grbit = grbit;
    if (!data && cb_data == 0)
    {
        seg->is_null = !(grbit & JET_bitKeyDataZeroLength);
    }
    else if (data && cb_data > 0)
    {
        seg->data = HeapAlloc( GetProcessHeap(), 0, cb_data );
        if (!seg->data)
        {
            cur->key.seg_cnt--;
            LeaveCriticalSection( &g_esent_cs );
            return JET_errOutOfMemory;
        }
        memcpy( seg->data, data, cb_data );
        seg->len = cb_data;
        seg->is_null = FALSE;
    }
    else
    {
        seg->is_null = FALSE;
    }
    cur->key.valid = TRUE;
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetSeek( JET_SESID sesid, JET_TABLEID tableid, JET_GRBIT grbit )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;
    const struct esent_index *idx;
    int *view;
    unsigned long cnt = 0, i;
    int found = -1, found_cmp = 0;
    JET_ERR err = JET_errRecordNotFound;
    JET_GRBIT seek_bits = grbit & (JET_bitSeekEQ | JET_bitSeekLT | JET_bitSeekLE | JET_bitSeekGE | JET_bitSeekGT);

    if (!seek_bits || (seek_bits & (seek_bits - 1)))
        return JET_errInvalidParameter;

    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    if (!cur->key.valid)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errKeyNotMade;
    }
    cur->range_active = FALSE;
    cur->range_instant = FALSE;
    idx = get_cursor_index( tbl, cur );
    view = build_index_view( tbl, idx, &cnt );
    if (view && cnt)
    {
        if (grbit & JET_bitSeekEQ)
        {
            for (i = 0; i < cnt; i++)
            {
                if (compare_row_to_key( tbl, idx, view[i], &cur->key ) == 0)
                {
                    found = view[i];
                    err = JET_errSuccess;
                    break;
                }
            }
        }
        else if (grbit & JET_bitSeekGE)
        {
            for (i = 0; i < cnt; i++)
            {
                int cmp = compare_row_to_key( tbl, idx, view[i], &cur->key );
                if (cmp >= 0)
                {
                    found = view[i];
                    found_cmp = cmp;
                    err = (cmp == 0) ? JET_errSuccess : JET_wrnSeekNotEqual;
                    break;
                }
            }
        }
        else if (grbit & JET_bitSeekGT)
        {
            for (i = 0; i < cnt; i++)
            {
                if (compare_row_to_key( tbl, idx, view[i], &cur->key ) > 0)
                {
                    found = view[i];
                    err = JET_errSuccess;
                    break;
                }
            }
        }
        else if (grbit & JET_bitSeekLE)
        {
            for (i = cnt; i > 0; i--)
            {
                int cmp = compare_row_to_key( tbl, idx, view[i - 1], &cur->key );
                if (cmp <= 0)
                {
                    found = view[i - 1];
                    found_cmp = cmp;
                    err = (cmp == 0) ? JET_errSuccess : JET_wrnSeekNotEqual;
                    break;
                }
            }
        }
        else if (grbit & JET_bitSeekLT)
        {
            for (i = cnt; i > 0; i--)
            {
                if (compare_row_to_key( tbl, idx, view[i - 1], &cur->key ) < 0)
                {
                    found = view[i - 1];
                    err = JET_errSuccess;
                    break;
                }
            }
        }
    }
    (void)found_cmp;
    HeapFree( GetProcessHeap(), 0, view );
    cur->cur_row = found;
    cur->cur_bookmark = (found >= 0) ? tbl->rows[found].bookmark : 0;
    if (found >= 0 && (grbit & JET_bitSetIndexRange))
    {
        if (!copy_search_key( &cur->range_key, &cur->key ))
        {
            LeaveCriticalSection( &g_esent_cs );
            return JET_errOutOfMemory;
        }
        cur->range_active = TRUE;
        cur->range_inclusive = TRUE;
        cur->range_upper = (grbit & (JET_bitSeekGE | JET_bitSeekGT | JET_bitSeekEQ)) != 0;
        cur->range_instant = FALSE;
    }
    LeaveCriticalSection( &g_esent_cs );
    TRACE( "sesid %Iu, tableid %Iu, grbit %#lx -> row %d, err %ld\n", sesid, tableid, grbit, found, err );
    return err;
}

JET_ERR WINAPI JetSetIndexRange( JET_SESID sesid, JET_TABLEID tableid, JET_GRBIT grbit )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;

    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    if (grbit & JET_bitRangeRemove)
    {
        cur->range_active = FALSE;
        cur->range_instant = FALSE;
        esent_free_search_key( &cur->range_key );
        LeaveCriticalSection( &g_esent_cs );
        return JET_errSuccess;
    }
    if (!cur->key.valid)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errKeyNotMade;
    }
    if (!copy_search_key( &cur->range_key, &cur->key ))
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errOutOfMemory;
    }
    cur->range_active = TRUE;
    cur->range_upper = (grbit & JET_bitRangeUpperLimit) != 0;
    cur->range_inclusive = (grbit & JET_bitRangeInclusive) != 0;
    cur->range_instant = (grbit & JET_bitRangeInstantDuration) != 0;
    if (cur->cur_row < 0 || cur->cur_row >= (int)tbl->row_cnt || !tbl->rows[cur->cur_row].used ||
        !row_in_cursor_range( tbl, cur, cur->cur_row ))
    {
        cur->cur_row = -1;
        cur->cur_bookmark = 0;
        cur->range_active = FALSE;
        cur->range_instant = FALSE;
        LeaveCriticalSection( &g_esent_cs );
        return JET_errNoCurrentRecord;
    }
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetGetBookmark( JET_SESID sesid, JET_TABLEID tableid, void *bookmark,
                               unsigned long cb_max, unsigned long *cb_actual )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;

    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    if (cur->cur_row < 0 || cur->cur_row >= (int)tbl->row_cnt || !tbl->rows[cur->cur_row].used)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errNoCurrentRecord;
    }
    if (cb_actual) *cb_actual = sizeof(unsigned long);
    if (bookmark && cb_max < sizeof(unsigned long))
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errBufferTooSmall;
    }
    if (bookmark)
        memcpy( bookmark, &tbl->rows[cur->cur_row].bookmark, sizeof(unsigned long) );
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetGotoBookmark( JET_SESID sesid, JET_TABLEID tableid, void *bookmark, unsigned long cb_bookmark )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;
    unsigned long bm, i;

    if (!bookmark || cb_bookmark < sizeof(unsigned long)) return JET_errInvalidParameter;
    memcpy( &bm, bookmark, sizeof(bm) );
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    for (i = 0; i < tbl->row_cnt; i++)
    {
        if (tbl->rows[i].used && tbl->rows[i].bookmark == bm)
        {
            cur->cur_row = (int)i;
            cur->cur_bookmark = bm;
            LeaveCriticalSection( &g_esent_cs );
            return JET_errSuccess;
        }
    }
    LeaveCriticalSection( &g_esent_cs );
    return JET_errRecordNotFound;
}

JET_ERR WINAPI JetGetRecordPosition( JET_SESID sesid, JET_TABLEID tableid, JET_RECPOS *recpos, unsigned long cb_recpos )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;
    unsigned long total = 0, lt = 0, i;

    if (!recpos || cb_recpos < sizeof(*recpos)) return JET_errInvalidParameter;
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    for (i = 0; i < tbl->row_cnt; i++)
    {
        if (!tbl->rows[i].used) continue;
        if (cur->cur_row >= 0 && (int)i < cur->cur_row) lt++;
        total++;
    }
    memset( recpos, 0, sizeof(*recpos) );
    recpos->cbStruct = sizeof(*recpos);
    recpos->centriesLT = lt;
    recpos->centriesInRange = 1;
    recpos->centriesTotal = total;
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}
