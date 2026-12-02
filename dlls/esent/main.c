/*
 * Extensible Storage Engine (esent.dll) stubs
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

#include <string.h>
#include "esent_private.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(esent);

struct esent_session
{
    BOOL         used;
    JET_INSTANCE instance;
    int          tx_depth;
};

static CRITICAL_SECTION_DEBUG g_esent_cs_debug =
{
    0, 0, &g_esent_cs,
    { &g_esent_cs_debug.ProcessLocksList, &g_esent_cs_debug.ProcessLocksList },
    0, 0, { (DWORD_PTR)(__FILE__ ": g_esent_cs") }
};
CRITICAL_SECTION g_esent_cs = { &g_esent_cs_debug, -1, 0, 0, 0, 0 };

static ULONG g_next_instance = 1;
static ULONG g_active_instances = 0;
static struct esent_session g_sessions[JET_MAX_OBJECTS];
static struct esent_db g_dbs[JET_MAX_OBJECTS];
static struct esent_db g_temp_db;
static struct esent_cursor g_cursors[JET_MAX_CURSORS];

static void free_table_data( struct esent_table *tbl )
{
    unsigned long i;
    if (!tbl || !tbl->used) return;
    for (i = 0; i < tbl->col_cnt; i++)
        HeapFree( GetProcessHeap(), 0, tbl->cols[i].def_val );
    for (i = 0; i < tbl->row_cnt; i++)
        esent_free_row( &tbl->rows[i] );
    HeapFree( GetProcessHeap(), 0, tbl->rows );
    memset( tbl, 0, sizeof(*tbl) );
}

static void free_db_data( struct esent_db *db )
{
    int i;
    if (!db) return;
    for (i = 0; i < JET_MAX_TABLES; i++)
        free_table_data( &db->tables[i] );
    memset( db, 0, sizeof(*db) );
}

static int find_db_by_path( const WCHAR *path )
{
    int i;
    if (!path || !path[0]) return -1;
    for (i = 0; i < JET_MAX_OBJECTS; i++)
        if (g_dbs[i].used && !wcsicmp( g_dbs[i].path, path )) return i;
    return -1;
}

JET_ERR WINAPI JetCreateInstance2W( JET_INSTANCE *instance, const WCHAR *name, const WCHAR *display_name, JET_GRBIT grbit )
{
    TRACE( "instance %p, name %s, display_name %s, grbit %#lx\n",
           instance, debugstr_w(name), debugstr_w(display_name), grbit );
    if (!instance) return JET_errInvalidParameter;
    EnterCriticalSection( &g_esent_cs );
    *instance = g_next_instance++;
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetCreateInstanceW( JET_INSTANCE *instance, const WCHAR *name )
{
    return JetCreateInstance2W( instance, name, NULL, 0 );
}

JET_ERR WINAPI JetSetSystemParameterW( JET_INSTANCE *instance, JET_SESID sesid, unsigned long paramid,
                                       ULONG_PTR param_val, const WCHAR *param_str )
{
    TRACE( "instance %p, sesid %Iu, paramid %lu, val %Iu, str %s\n",
           instance, sesid, paramid, param_val, debugstr_w(param_str) );
    return JET_errSuccess;
}

JET_ERR WINAPI JetInit3W( JET_INSTANCE *instance, void *rstinfo, JET_GRBIT grbit )
{
    TRACE( "instance %p, rstinfo %p, grbit %#lx\n", instance, rstinfo, grbit );
    EnterCriticalSection( &g_esent_cs );
    if (instance && !*instance)
        *instance = g_next_instance++;
    g_active_instances++;
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetInit2( JET_INSTANCE *instance, JET_GRBIT grbit )
{
    return JetInit3W( instance, NULL, grbit );
}

JET_ERR WINAPI JetInit( JET_INSTANCE *instance )
{
    return JetInit3W( instance, NULL, 0 );
}

JET_ERR WINAPI JetTerm2( JET_INSTANCE instance, JET_GRBIT grbit )
{
    int i;
    TRACE( "instance %Iu, grbit %#lx\n", instance, grbit );
    EnterCriticalSection( &g_esent_cs );
    if (g_active_instances > 0)
        g_active_instances--;
    if (g_active_instances == 0)
    {
        for (i = 0; i < JET_MAX_CURSORS; i++)
        {
            if (g_cursors[i].used)
            {
                esent_free_row( &g_cursors[i].staging );
                esent_free_search_key( &g_cursors[i].key );
                esent_free_search_key( &g_cursors[i].range_key );
                memset( &g_cursors[i], 0, sizeof(g_cursors[i]) );
            }
        }
        for (i = 0; i < JET_MAX_OBJECTS; i++)
        {
            if (g_dbs[i].used) free_db_data( &g_dbs[i] );
            g_sessions[i].used = FALSE;
        }
        free_db_data( &g_temp_db );
    }
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetTerm( JET_INSTANCE instance )
{
    return JetTerm2( instance, 0 );
}

JET_ERR WINAPI JetStopServiceInstance2( JET_INSTANCE instance, JET_GRBIT grbit )
{
    TRACE( "instance %Iu, grbit %#lx\n", instance, grbit );
    return JET_errSuccess;
}

JET_ERR WINAPI JetBeginSessionW( JET_INSTANCE instance, JET_SESID *sesid, const WCHAR *user, const WCHAR *password )
{
    int i;
    TRACE( "instance %Iu, sesid %p, user %s\n", instance, sesid, debugstr_w(user) );
    if (!sesid) return JET_errInvalidParameter;
    *sesid = 0;
    EnterCriticalSection( &g_esent_cs );
    for (i = 0; i < JET_MAX_OBJECTS; i++)
    {
        if (!g_sessions[i].used)
        {
            g_sessions[i].used = TRUE;
            g_sessions[i].instance = instance ? instance : 1;
            *sesid = (JET_SESID)(i + 1);
            LeaveCriticalSection( &g_esent_cs );
            return JET_errSuccess;
        }
    }
    LeaveCriticalSection( &g_esent_cs );
    return JET_errOutOfMemory;
}

JET_ERR WINAPI JetEndSession( JET_SESID sesid, JET_GRBIT grbit )
{
    int idx = (int)sesid - 1;
    TRACE( "sesid %Iu, grbit %#lx\n", sesid, grbit );
    EnterCriticalSection( &g_esent_cs );
    if (idx < 0 || idx >= JET_MAX_OBJECTS || !g_sessions[idx].used)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidSesid;
    }
    g_sessions[idx].used = FALSE;
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetCreateDatabase2W( JET_SESID sesid, const WCHAR *filename, unsigned long max_pages,
                                    JET_DBID *dbid, JET_GRBIT grbit )
{
    int i;
    HANDLE h;

    TRACE( "sesid %Iu, filename %s, max_pages %lu, dbid %p, grbit %#lx\n",
           sesid, debugstr_w(filename), max_pages, dbid, grbit );
    if (!filename || !filename[0] || !dbid) return JET_errInvalidParameter;
    *dbid = 0;

    h = CreateFileW( filename, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CREATE_ALWAYS, 0, NULL );
    if (h != INVALID_HANDLE_VALUE) CloseHandle( h );

    EnterCriticalSection( &g_esent_cs );
    i = find_db_by_path( filename );
    if (i >= 0)
    {
        free_db_data( &g_dbs[i] );
    }
    else
    {
        for (i = 0; i < JET_MAX_OBJECTS; i++)
            if (!g_dbs[i].used) break;
    }
    if (i >= JET_MAX_OBJECTS)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errOutOfMemory;
    }
    memset( &g_dbs[i], 0, sizeof(g_dbs[i]) );
    g_dbs[i].used = TRUE;
    g_dbs[i].attached = TRUE;
    g_dbs[i].open_ref = 1;
    lstrcpynW( g_dbs[i].path, filename, ARRAY_SIZE(g_dbs[i].path) );
    *dbid = (JET_DBID)(i + 1);
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetCreateDatabaseW( JET_SESID sesid, const WCHAR *filename, const WCHAR *connect,
                                   JET_DBID *dbid, JET_GRBIT grbit )
{
    return JetCreateDatabase2W( sesid, filename, 0, dbid, grbit );
}

JET_ERR WINAPI JetAttachDatabase2W( JET_SESID sesid, const WCHAR *filename, unsigned long max_pages, JET_GRBIT grbit )
{
    int i;
    TRACE( "sesid %Iu, filename %s, max_pages %lu, grbit %#lx\n",
           sesid, debugstr_w(filename), max_pages, grbit );
    if (!filename || !filename[0]) return JET_errInvalidParameter;
    EnterCriticalSection( &g_esent_cs );
    i = find_db_by_path( filename );
    if (i < 0)
    {
        if (GetFileAttributesW( filename ) == INVALID_FILE_ATTRIBUTES)
        {
            LeaveCriticalSection( &g_esent_cs );
            return JET_errFileNotFound;
        }
        for (i = 0; i < JET_MAX_OBJECTS; i++)
            if (!g_dbs[i].used) break;
        if (i >= JET_MAX_OBJECTS)
        {
            LeaveCriticalSection( &g_esent_cs );
            return JET_errOutOfMemory;
        }
        g_dbs[i].used = TRUE;
        lstrcpynW( g_dbs[i].path, filename, ARRAY_SIZE(g_dbs[i].path) );
    }
    g_dbs[i].attached = TRUE;
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetAttachDatabaseW( JET_SESID sesid, const WCHAR *filename, JET_GRBIT grbit )
{
    return JetAttachDatabase2W( sesid, filename, 0, grbit );
}

JET_ERR WINAPI JetOpenDatabaseW( JET_SESID sesid, const WCHAR *filename, const WCHAR *connect,
                                 JET_DBID *dbid, JET_GRBIT grbit )
{
    int i;
    TRACE( "sesid %Iu, filename %s, dbid %p, grbit %#lx\n",
           sesid, debugstr_w(filename), dbid, grbit );
    if (!filename || !filename[0] || !dbid) return JET_errInvalidParameter;
    *dbid = 0;
    EnterCriticalSection( &g_esent_cs );
    i = find_db_by_path( filename );
    if (i < 0 || !g_dbs[i].attached)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errFileNotFound;
    }
    g_dbs[i].open_ref++;
    *dbid = (JET_DBID)(i + 1);
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetCloseDatabase( JET_SESID sesid, JET_DBID dbid, JET_GRBIT grbit )
{
    int idx = (int)dbid - 1;
    TRACE( "sesid %Iu, dbid %lu, grbit %#lx\n", sesid, dbid, grbit );
    EnterCriticalSection( &g_esent_cs );
    if (idx < 0 || idx >= JET_MAX_OBJECTS || !g_dbs[idx].used || !g_dbs[idx].open_ref)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidDatabaseId;
    }
    if (--g_dbs[idx].open_ref == 0 && !g_dbs[idx].attached)
        free_db_data( &g_dbs[idx] );
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetDetachDatabaseW( JET_SESID sesid, const WCHAR *filename )
{
    int i;
    TRACE( "sesid %Iu, filename %s\n", sesid, debugstr_w(filename) );
    EnterCriticalSection( &g_esent_cs );
    i = find_db_by_path( filename );
    if (i >= 0)
    {
        g_dbs[i].attached = FALSE;
        if (!g_dbs[i].open_ref)
            free_db_data( &g_dbs[i] );
    }
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetGetVersion( JET_SESID sesid, unsigned long *version )
{
    TRACE( "sesid %Iu, version %p\n", sesid, version );
    if (!version) return JET_errInvalidParameter;
    *version = 0x060223f0;
    return JET_errSuccess;
}

static int find_table_in_db( int db_idx, const WCHAR *name )
{
    int i;
    if (db_idx < 0 || db_idx >= JET_MAX_OBJECTS || !name || !name[0]) return -1;
    for (i = 0; i < JET_MAX_TABLES; i++)
        if (g_dbs[db_idx].tables[i].used && !wcsicmp( g_dbs[db_idx].tables[i].name, name )) return i;
    return -1;
}

struct esent_table *esent_get_cursor_table( JET_TABLEID tableid, struct esent_cursor **out_cur )
{
    int cidx = (int)tableid - 1;
    struct esent_cursor *c;
    struct esent_table *tbl;

    if (cidx < 0 || cidx >= JET_MAX_CURSORS || !g_cursors[cidx].used) return NULL;
    c = &g_cursors[cidx];
    if (c->tbl_idx < 0 || c->tbl_idx >= JET_MAX_TABLES) return NULL;
    if (c->db_idx < 0)
    {
        tbl = &g_temp_db.tables[c->tbl_idx];
    }
    else
    {
        if (c->db_idx >= JET_MAX_OBJECTS || !g_dbs[c->db_idx].used || !g_dbs[c->db_idx].open_ref)
            return NULL;
        tbl = &g_dbs[c->db_idx].tables[c->tbl_idx];
    }
    if (!tbl->used) return NULL;
    if (out_cur) *out_cur = c;
    return tbl;
}

JET_ERR WINAPI JetCreateTableW( JET_SESID sesid, JET_DBID dbid, const WCHAR *table_name,
                                unsigned long pages, unsigned long density, JET_TABLEID *tableid )
{
    int didx = (int)dbid - 1, tidx, cidx;
    TRACE( "sesid %Iu, dbid %lu, table %s, tableid %p\n", sesid, dbid, debugstr_w(table_name), tableid );
    if (!table_name || !table_name[0] || !tableid) return JET_errInvalidParameter;
    *tableid = 0;
    EnterCriticalSection( &g_esent_cs );
    if (didx < 0 || didx >= JET_MAX_OBJECTS || !g_dbs[didx].used || !g_dbs[didx].open_ref)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidDatabaseId;
    }
    if (find_table_in_db( didx, table_name ) >= 0)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errTableDuplicate;
    }
    for (tidx = 0; tidx < JET_MAX_TABLES; tidx++)
        if (!g_dbs[didx].tables[tidx].used) break;
    for (cidx = 0; cidx < JET_MAX_CURSORS; cidx++)
        if (!g_cursors[cidx].used) break;
    if (tidx >= JET_MAX_TABLES || cidx >= JET_MAX_CURSORS)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errOutOfMemory;
    }
    memset( &g_dbs[didx].tables[tidx], 0, sizeof(g_dbs[didx].tables[tidx]) );
    g_dbs[didx].tables[tidx].used = TRUE;
    g_dbs[didx].tables[tidx].next_colid = 1;
    g_dbs[didx].tables[tidx].next_autoinc = 1;
    g_dbs[didx].tables[tidx].cursor_ref = 1;
    lstrcpynW( g_dbs[didx].tables[tidx].name, table_name, ARRAY_SIZE(g_dbs[didx].tables[tidx].name) );
    memset( &g_cursors[cidx], 0, sizeof(g_cursors[cidx]) );
    g_cursors[cidx].used = TRUE;
    g_cursors[cidx].db_idx = didx;
    g_cursors[cidx].tbl_idx = tidx;
    g_cursors[cidx].cur_row = -1;
    g_cursors[cidx].prep_mode = -1;
    *tableid = (JET_TABLEID)(cidx + 1);
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetOpenTableW( JET_SESID sesid, JET_DBID dbid, const WCHAR *table_name,
                              const void *params, unsigned long cb_params, JET_GRBIT grbit, JET_TABLEID *tableid )
{
    int didx = (int)dbid - 1, tidx, cidx;
    TRACE( "sesid %Iu, dbid %lu, table %s, grbit %#lx\n", sesid, dbid, debugstr_w(table_name), grbit );
    if (!table_name || !table_name[0] || !tableid) return JET_errInvalidParameter;
    *tableid = 0;
    EnterCriticalSection( &g_esent_cs );
    if (didx < 0 || didx >= JET_MAX_OBJECTS || !g_dbs[didx].used || !g_dbs[didx].open_ref)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidDatabaseId;
    }
    tidx = find_table_in_db( didx, table_name );
    if (tidx < 0)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errObjectNotFound;
    }
    for (cidx = 0; cidx < JET_MAX_CURSORS; cidx++)
        if (!g_cursors[cidx].used) break;
    if (cidx >= JET_MAX_CURSORS)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errOutOfMemory;
    }
    memset( &g_cursors[cidx], 0, sizeof(g_cursors[cidx]) );
    g_cursors[cidx].used = TRUE;
    g_cursors[cidx].db_idx = didx;
    g_cursors[cidx].tbl_idx = tidx;
    g_cursors[cidx].cur_row = -1;
    g_cursors[cidx].prep_mode = -1;
    g_dbs[didx].tables[tidx].cursor_ref++;
    *tableid = (JET_TABLEID)(cidx + 1);
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetCloseTable( JET_SESID sesid, JET_TABLEID tableid )
{
    int cidx = (int)tableid - 1;
    struct esent_table *tbl;
    TRACE( "sesid %Iu, tableid %Iu\n", sesid, tableid );
    EnterCriticalSection( &g_esent_cs );
    if (cidx < 0 || cidx >= JET_MAX_CURSORS || !g_cursors[cidx].used)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    tbl = (g_cursors[cidx].db_idx < 0)
        ? &g_temp_db.tables[g_cursors[cidx].tbl_idx]
        : &g_dbs[g_cursors[cidx].db_idx].tables[g_cursors[cidx].tbl_idx];
    if (tbl->used && tbl->cursor_ref > 0)
        tbl->cursor_ref--;
    if (g_cursors[cidx].db_idx < 0 && tbl->cursor_ref == 0)
        free_table_data( tbl );
    esent_free_row( &g_cursors[cidx].staging );
    esent_free_search_key( &g_cursors[cidx].key );
    esent_free_search_key( &g_cursors[cidx].range_key );
    g_cursors[cidx].range_active = FALSE;
    g_cursors[cidx].used = FALSE;
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetDeleteTableW( JET_SESID sesid, JET_DBID dbid, const WCHAR *table_name )
{
    int didx = (int)dbid - 1, tidx;
    unsigned long i;
    TRACE( "sesid %Iu, dbid %lu, table %s\n", sesid, dbid, debugstr_w(table_name) );
    EnterCriticalSection( &g_esent_cs );
    if (didx < 0 || didx >= JET_MAX_OBJECTS || !g_dbs[didx].used || !g_dbs[didx].open_ref)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidDatabaseId;
    }
    tidx = find_table_in_db( didx, table_name );
    if (tidx < 0)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errObjectNotFound;
    }
    for (i = 0; i < g_dbs[didx].tables[tidx].col_cnt; i++)
        HeapFree( GetProcessHeap(), 0, g_dbs[didx].tables[tidx].cols[i].def_val );
    for (i = 0; i < g_dbs[didx].tables[tidx].row_cnt; i++)
        esent_free_row( &g_dbs[didx].tables[tidx].rows[i] );
    HeapFree( GetProcessHeap(), 0, g_dbs[didx].tables[tidx].rows );
    g_dbs[didx].tables[tidx].rows = NULL;
    g_dbs[didx].tables[tidx].used = FALSE;
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetAddColumnW( JET_SESID sesid, JET_TABLEID tableid, const WCHAR *col_name,
                              const JET_COLUMNDEF *columndef, const void *def_val, unsigned long cb_def,
                              JET_COLUMNID *columnid )
{
    struct esent_table *tbl;
    struct esent_col *col;
    unsigned long i;

    TRACE( "sesid %Iu, tableid %Iu, col %s\n", sesid, tableid, debugstr_w(col_name) );
    if (!col_name || !col_name[0] || !columndef) return JET_errInvalidParameter;
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, NULL );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    for (i = 0; i < tbl->col_cnt; i++)
    {
        if (!wcsicmp( tbl->cols[i].name, col_name ))
        {
            if (columnid) *columnid = tbl->cols[i].id;
            LeaveCriticalSection( &g_esent_cs );
            return JET_errSuccess;
        }
    }
    if (tbl->col_cnt >= JET_MAX_COLS)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errOutOfMemory;
    }
    col = &tbl->cols[tbl->col_cnt];
    memset( col, 0, sizeof(*col) );
    if (def_val && cb_def)
    {
        col->def_val = HeapAlloc( GetProcessHeap(), 0, cb_def );
        if (!col->def_val)
        {
            LeaveCriticalSection( &g_esent_cs );
            return JET_errOutOfMemory;
        }
        memcpy( col->def_val, def_val, cb_def );
        col->def_len = cb_def;
    }
    tbl->col_cnt++;
    lstrcpynW( col->name, col_name, ARRAY_SIZE(col->name) );
    col->id = tbl->next_colid++;
    col->coltyp = columndef->coltyp;
    col->cp = columndef->cp;
    col->cbMax = columndef->cbMax;
    col->grbit = columndef->grbit;
    if (columnid) *columnid = col->id;
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

static JET_ERR get_column_info_from_table( JET_SESID sesid, struct esent_table *tbl, const WCHAR *col_name,
                                          void *pv_result, unsigned long cb_max, unsigned long info_level )
{
    unsigned long i, base_level = info_level & 0x0fffffff;

    if (base_level == 1 || base_level == 5 || base_level == 7)
    {
        JET_COLUMNDEF defs[14];
        JET_COLUMNID cids[14];
        JET_TABLEID temp_tid = 0;
        JET_COLUMNLIST *cl = pv_result;
        JET_ERR err;
        struct esent_col col_copy[JET_MAX_COLS];
        BYTE def_copy[JET_MAX_COLS][255];
        unsigned long def_lens[JET_MAX_COLS];
        WCHAR tbl_name[65];
        unsigned long col_cnt;

        if (cb_max < sizeof(JET_COLUMNLIST))
        {
            LeaveCriticalSection( &g_esent_cs );
            return JET_errBufferTooSmall;
        }
        col_cnt = tbl->col_cnt;
        lstrcpynW( tbl_name, tbl->name, ARRAY_SIZE(tbl_name) );
        for (i = 0; i < col_cnt; i++)
        {
            col_copy[i] = tbl->cols[i];
            col_copy[i].def_val = NULL;
            def_lens[i] = 0;
            if (tbl->cols[i].def_val && tbl->cols[i].def_len)
            {
                unsigned long clen = tbl->cols[i].def_len < 255 ? tbl->cols[i].def_len : 255;
                memcpy( def_copy[i], tbl->cols[i].def_val, clen );
                def_lens[i] = clen;
            }
        }
        LeaveCriticalSection( &g_esent_cs );

        memset( defs, 0, sizeof(defs) );
        for (i = 0; i < 14; i++)
        {
            defs[i].cbStruct = sizeof(defs[i]);
            if (i == 1 || i == 11 || i == 12 || i == 13)
            {
                defs[i].coltyp = JET_coltypText;
                defs[i].cp = 1200;
                defs[i].cbMax = 130;
            }
            else if (i >= 4 && i <= 7)
            {
                defs[i].coltyp = JET_coltypShort;
                defs[i].cbMax = 2;
            }
            else if (i == 10)
            {
                defs[i].coltyp = JET_coltypLongBinary;
                defs[i].cbMax = 255;
            }
            else
            {
                defs[i].coltyp = JET_coltypLong;
                defs[i].cbMax = 4;
            }
        }
        err = JetOpenTempTable3( sesid, defs, 14, NULL, 0, &temp_tid, cids );
        if (err != JET_errSuccess) return err;

        for (i = 0; i < col_cnt; i++)
        {
            err = JetPrepareUpdate( sesid, temp_tid, JET_prepInsert );
            if (err != JET_errSuccess)
            {
                JetCloseTable( sesid, temp_tid );
                return err;
            }
            {
                unsigned short zero16 = 0;
                JetSetColumn( sesid, temp_tid, cids[0], &i, sizeof(i), 0, NULL );
                JetSetColumn( sesid, temp_tid, cids[1], col_copy[i].name, (lstrlenW(col_copy[i].name) + 1) * sizeof(WCHAR), 0, NULL );
                JetSetColumn( sesid, temp_tid, cids[2], &col_copy[i].id, sizeof(col_copy[i].id), 0, NULL );
                JetSetColumn( sesid, temp_tid, cids[3], &col_copy[i].coltyp, sizeof(col_copy[i].coltyp), 0, NULL );
                JetSetColumn( sesid, temp_tid, cids[4], &zero16, sizeof(zero16), 0, NULL );
                JetSetColumn( sesid, temp_tid, cids[5], &zero16, sizeof(zero16), 0, NULL );
                JetSetColumn( sesid, temp_tid, cids[6], &col_copy[i].cp, sizeof(col_copy[i].cp), 0, NULL );
                JetSetColumn( sesid, temp_tid, cids[7], &zero16, sizeof(zero16), 0, NULL );
                JetSetColumn( sesid, temp_tid, cids[8], &col_copy[i].cbMax, sizeof(col_copy[i].cbMax), 0, NULL );
                JetSetColumn( sesid, temp_tid, cids[9], &col_copy[i].grbit, sizeof(col_copy[i].grbit), 0, NULL );
                if (def_lens[i] > 0)
                    JetSetColumn( sesid, temp_tid, cids[10], def_copy[i], def_lens[i], 0, NULL );
                JetSetColumn( sesid, temp_tid, cids[11], tbl_name, (lstrlenW(tbl_name) + 1) * sizeof(WCHAR), 0, NULL );
                JetSetColumn( sesid, temp_tid, cids[12], col_copy[i].name, (lstrlenW(col_copy[i].name) + 1) * sizeof(WCHAR), 0, NULL );
                JetSetColumn( sesid, temp_tid, cids[13], tbl_name, (lstrlenW(tbl_name) + 1) * sizeof(WCHAR), 0, NULL );
                err = JetUpdate( sesid, temp_tid, NULL, 0, NULL );
                if (err != JET_errSuccess)
                {
                    JetCloseTable( sesid, temp_tid );
                    return err;
                }
            }
        }
        memset( cl, 0, sizeof(*cl) );
        cl->cbStruct = sizeof(*cl);
        cl->tableid = temp_tid;
        cl->cRecord = col_cnt;
        cl->columnidPresentationOrder = cids[0];
        cl->columnidcolumnname = cids[1];
        cl->columnidcolumnid = cids[2];
        cl->columnidcoltyp = cids[3];
        cl->columnidCountry = cids[4];
        cl->columnidLangid = cids[5];
        cl->columnidCp = cids[6];
        cl->columnidCollate = cids[7];
        cl->columnidcbMax = cids[8];
        cl->columnidgrbit = cids[9];
        cl->columnidDefault = cids[10];
        cl->columnidBaseTableName = cids[11];
        cl->columnidBaseColumnName = cids[12];
        cl->columnidDefinitionName = cids[13];
        return JET_errSuccess;
    }

    for (i = 0; i < tbl->col_cnt; i++)
    {
        BOOL match = FALSE;
        if ((base_level == 6 || base_level == 8) && col_name)
            match = (tbl->cols[i].id == *(const JET_COLUMNID *)col_name);
        else if (col_name)
            match = !wcsicmp( tbl->cols[i].name, col_name );

        if (match)
        {
            if (base_level == 4 || base_level == 8)
            {
                JET_COLUMNBASE_W *cb = pv_result;
                if (cb_max < sizeof(JET_COLUMNBASE_W))
                {
                    LeaveCriticalSection( &g_esent_cs );
                    return JET_errBufferTooSmall;
                }
                memset( cb, 0, sizeof(*cb) );
                cb->cbStruct = sizeof(*cb);
                cb->columnid = tbl->cols[i].id;
                cb->coltyp = tbl->cols[i].coltyp;
                cb->cp = tbl->cols[i].cp;
                cb->cbMax = tbl->cols[i].cbMax;
                cb->grbit = tbl->cols[i].grbit;
                lstrcpynW( cb->szBaseTableName, tbl->name, ARRAY_SIZE(cb->szBaseTableName) );
                lstrcpynW( cb->szBaseColumnName, tbl->cols[i].name, ARRAY_SIZE(cb->szBaseColumnName) );
            }
            else
            {
                JET_COLUMNDEF *cd = pv_result;
                if (cb_max < sizeof(JET_COLUMNDEF))
                {
                    LeaveCriticalSection( &g_esent_cs );
                    return JET_errBufferTooSmall;
                }
                memset( cd, 0, sizeof(*cd) );
                cd->cbStruct = sizeof(*cd);
                cd->columnid = tbl->cols[i].id;
                cd->coltyp = tbl->cols[i].coltyp;
                cd->cp = tbl->cols[i].cp;
                cd->cbMax = tbl->cols[i].cbMax;
                cd->grbit = tbl->cols[i].grbit;
            }
            LeaveCriticalSection( &g_esent_cs );
            return JET_errSuccess;
        }
    }
    LeaveCriticalSection( &g_esent_cs );
    return JET_errColumnNotFound;
}

JET_ERR WINAPI JetGetColumnInfoW( JET_SESID sesid, JET_DBID dbid, const WCHAR *table_name,
                                  const WCHAR *col_name, void *pv_result, unsigned long cb_max, unsigned long info_level )
{
    int didx = (int)dbid - 1, tidx;

    TRACE( "sesid %Iu, dbid %lu, table %s, col %s, level %lu\n",
           sesid, dbid, debugstr_w(table_name), debugstr_w(col_name), info_level );
    if (!pv_result) return JET_errInvalidParameter;

    EnterCriticalSection( &g_esent_cs );
    if (didx < 0 || didx >= JET_MAX_OBJECTS || !g_dbs[didx].used || !g_dbs[didx].open_ref)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidDatabaseId;
    }
    tidx = find_table_in_db( didx, table_name );
    if (tidx < 0)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errObjectNotFound;
    }
    return get_column_info_from_table( sesid, &g_dbs[didx].tables[tidx], col_name, pv_result, cb_max, info_level );
}

JET_ERR WINAPI JetGetTableColumnInfoW( JET_SESID sesid, JET_TABLEID tableid, const WCHAR *col_name,
                                       void *pv_result, unsigned long cb_max, unsigned long info_level )
{
    struct esent_table *tbl;

    if (!pv_result) return JET_errInvalidParameter;
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, NULL );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    return get_column_info_from_table( sesid, tbl, col_name, pv_result, cb_max, info_level );
}

JET_ERR WINAPI JetDupCursor( JET_SESID sesid, JET_TABLEID tableid, JET_TABLEID *new_tableid, JET_GRBIT grbit )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;
    int cidx;

    if (!new_tableid) return JET_errInvalidParameter;
    *new_tableid = 0;
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    for (cidx = 0; cidx < JET_MAX_CURSORS; cidx++)
        if (!g_cursors[cidx].used) break;
    if (cidx >= JET_MAX_CURSORS)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errOutOfMemory;
    }
    memset( &g_cursors[cidx], 0, sizeof(g_cursors[cidx]) );
    g_cursors[cidx].used = TRUE;
    g_cursors[cidx].db_idx = cur->db_idx;
    g_cursors[cidx].tbl_idx = cur->tbl_idx;
    g_cursors[cidx].cur_row = cur->cur_row;
    g_cursors[cidx].cur_bookmark = cur->cur_bookmark;
    g_cursors[cidx].prep_mode = -1;
    lstrcpynW( g_cursors[cidx].cur_index, cur->cur_index, ARRAY_SIZE(g_cursors[cidx].cur_index) );
    tbl->cursor_ref++;
    *new_tableid = (JET_TABLEID)(cidx + 1);
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

static JET_ERR parse_index_key( const struct esent_table *tbl, const WCHAR *sz_key,
                                unsigned long cb_key, struct esent_index *idx )
{
    const WCHAR *p = sz_key;
    const WCHAR *end = cb_key ? (sz_key + cb_key / sizeof(WCHAR)) : NULL;

    idx->seg_cnt = 0;
    if (!sz_key || !sz_key[0]) return JET_errInvalidParameter;

    while (p && (!end || p < end) && *p)
    {
        BOOL desc = FALSE;
        const WCHAR *start;
        WCHAR col_name[65];
        unsigned long len = 0, c;
        BOOL found = FALSE;

        if (idx->seg_cnt >= JET_MAX_KEY_SEGS) return JET_errInvalidParameter;
        if (*p == '+') { desc = FALSE; p++; }
        else if (*p == '-') { desc = TRUE; p++; }
        else return JET_errInvalidParameter;

        start = p;
        while ((!end || p < end) && *p) { p++; len++; }
        if (!len || len >= ARRAY_SIZE(col_name))
            return JET_errInvalidParameter;
        memcpy( col_name, start, len * sizeof(WCHAR) );
        col_name[len] = 0;
        for (c = 0; c < tbl->col_cnt; c++)
        {
            if (!wcsicmp( tbl->cols[c].name, col_name ))
            {
                idx->segs[idx->seg_cnt].colid = tbl->cols[c].id;
                idx->segs[idx->seg_cnt].desc = desc;
                idx->seg_cnt++;
                found = TRUE;
                break;
            }
        }
        if (!found) return JET_errColumnNotFound;
        if (!end || p < end) p++;
    }
    return idx->seg_cnt ? JET_errSuccess : JET_errInvalidParameter;
}

static JET_ERR create_indexes_strided( JET_SESID sesid, JET_TABLEID tableid, void *index_create,
                                       unsigned long count, unsigned long default_stride )
{
    struct esent_table *tbl;
    unsigned long i, stride;
    BYTE *base = index_create;
    JET_ERR err = JET_errSuccess;

    TRACE( "sesid %Iu, tableid %Iu, count %lu\n", sesid, tableid, count );
    if (!index_create && count) return JET_errInvalidParameter;
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, NULL );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    stride = (count && *(unsigned long *)base >= sizeof(JET_INDEXCREATE_W))
        ? *(unsigned long *)base : default_stride;
    for (i = 0; i < count; i++)
    {
        JET_INDEXCREATE_W *ic = (JET_INDEXCREATE_W *)(base + i * stride);
        struct esent_index *idx;
        JET_ERR kerr;

        if (!ic->szIndexName || !ic->szIndexName[0])
        {
            ic->err = JET_errInvalidParameter;
            err = ic->err;
            break;
        }
        if (tbl->idx_cnt >= JET_MAX_INDEXES)
        {
            ic->err = JET_errOutOfMemory;
            err = ic->err;
            break;
        }
        idx = &tbl->indexes[tbl->idx_cnt];
        memset( idx, 0, sizeof(*idx) );
        lstrcpynW( idx->name, ic->szIndexName, ARRAY_SIZE(idx->name) );
        idx->grbit = ic->grbit;
        kerr = parse_index_key( tbl, ic->szKey, ic->cbKey, idx );
        if (kerr != JET_errSuccess)
        {
            memset( idx, 0, sizeof(*idx) );
            ic->err = kerr;
            err = kerr;
            break;
        }
        tbl->idx_cnt++;
        ic->err = JET_errSuccess;
    }
    LeaveCriticalSection( &g_esent_cs );
    return err;
}

JET_ERR WINAPI JetCreateIndex2W( JET_SESID sesid, JET_TABLEID tableid, void *index_create, unsigned long count )
{
    return create_indexes_strided( sesid, tableid, index_create, count, sizeof(JET_INDEXCREATE_W) );
}

JET_ERR WINAPI JetSetCurrentIndex2W( JET_SESID sesid, JET_TABLEID tableid, const WCHAR *index_name, JET_GRBIT grbit )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;
    unsigned long i;

    TRACE( "sesid %Iu, tableid %Iu, index %s, grbit %#lx\n", sesid, tableid, debugstr_w(index_name), grbit );
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    if (!index_name || !index_name[0])
    {
        cur->cur_index[0] = 0;
        cur->range_active = FALSE;
        LeaveCriticalSection( &g_esent_cs );
        return JET_errSuccess;
    }
    for (i = 0; i < tbl->idx_cnt; i++)
    {
        if (!wcsicmp( tbl->indexes[i].name, index_name ))
        {
            lstrcpynW( cur->cur_index, index_name, ARRAY_SIZE(cur->cur_index) );
            cur->range_active = FALSE;
            LeaveCriticalSection( &g_esent_cs );
            return JET_errSuccess;
        }
    }
    LeaveCriticalSection( &g_esent_cs );
    return JET_errIndexNotFound;
}

JET_ERR WINAPI JetSetCurrentIndexW( JET_SESID sesid, JET_TABLEID tableid, const WCHAR *index_name )
{
    return JetSetCurrentIndex2W( sesid, tableid, index_name, 0 );
}

JET_ERR WINAPI JetGetCurrentIndexW( JET_SESID sesid, JET_TABLEID tableid, WCHAR *index_name, unsigned long cb_max )
{
    struct esent_cursor *cur = NULL;
    TRACE( "sesid %Iu, tableid %Iu, cb_max %lu\n", sesid, tableid, cb_max );
    EnterCriticalSection( &g_esent_cs );
    if (!esent_get_cursor_table( tableid, &cur ))
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    if (index_name && cb_max >= sizeof(WCHAR))
        lstrcpynW( index_name, cur->cur_index, cb_max / sizeof(WCHAR) );
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetGetTableInfoW( JET_SESID sesid, JET_TABLEID tableid, void *pv_result, unsigned long cb_max, unsigned long info_level )
{
    struct esent_cursor *cur = NULL;
    struct esent_table *tbl;

    TRACE( "sesid %Iu, tableid %Iu, level %lu, cb_max %lu\n", sesid, tableid, info_level, cb_max );
    if (!pv_result) return JET_errInvalidParameter;
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, &cur );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    if (info_level == 0 && cb_max >= sizeof(JET_OBJECTINFO))
    {
        JET_OBJECTINFO *oi = pv_result;
        unsigned long i, live = 0;
        for (i = 0; i < tbl->row_cnt; i++)
            if (tbl->rows[i].used) live++;
        memset( oi, 0, sizeof(*oi) );
        oi->cbStruct = sizeof(*oi);
        oi->objtyp = 1;
        oi->cRecord = live;
        oi->cPage = 1;
    }
    else if (info_level == 1 && cb_max >= sizeof(WCHAR))
    {
        lstrcpynW( pv_result, tbl->name, cb_max / sizeof(WCHAR) );
    }
    else if (info_level == 2 && cb_max >= sizeof(JET_DBID))
    {
        *(JET_DBID *)pv_result = (JET_DBID)(cur->db_idx + 1);
    }
    else if (cb_max)
    {
        memset( pv_result, 0, cb_max );
    }
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetGetDatabaseFileInfoW( const WCHAR *db_name, void *pv_result, unsigned long cb_max, unsigned long info_level )
{
    TRACE( "db %s, level %lu, cb_max %lu\n", debugstr_w(db_name), info_level, cb_max );
    if (!pv_result) return JET_errInvalidParameter;
    if (info_level == 17 && cb_max >= sizeof(unsigned long))
        *(unsigned long *)pv_result = 4096;
    else if (cb_max)
        memset( pv_result, 0, cb_max );
    return JET_errSuccess;
}

JET_ERR WINAPI JetBeginTransaction2( JET_SESID sesid, JET_GRBIT grbit )
{
    int idx = (int)sesid - 1;
    TRACE( "sesid %Iu, grbit %#lx\n", sesid, grbit );
    EnterCriticalSection( &g_esent_cs );
    if (idx >= 0 && idx < JET_MAX_OBJECTS && g_sessions[idx].used) g_sessions[idx].tx_depth++;
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetBeginTransaction( JET_SESID sesid )
{
    return JetBeginTransaction2( sesid, 0 );
}

JET_ERR WINAPI JetCommitTransaction( JET_SESID sesid, JET_GRBIT grbit )
{
    int idx = (int)sesid - 1;
    TRACE( "sesid %Iu, grbit %#lx\n", sesid, grbit );
    EnterCriticalSection( &g_esent_cs );
    if (idx >= 0 && idx < JET_MAX_OBJECTS && g_sessions[idx].used && g_sessions[idx].tx_depth > 0)
        g_sessions[idx].tx_depth--;
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetRollback( JET_SESID sesid, JET_GRBIT grbit )
{
    int idx = (int)sesid - 1;
    TRACE( "sesid %Iu, grbit %#lx\n", sesid, grbit );
    EnterCriticalSection( &g_esent_cs );
    if (idx >= 0 && idx < JET_MAX_OBJECTS && g_sessions[idx].used && g_sessions[idx].tx_depth > 0)
        g_sessions[idx].tx_depth--;
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetDefragmentW( JET_SESID sesid, JET_DBID dbid, const WCHAR *table_name,
                               unsigned long *passes, unsigned long *seconds, JET_GRBIT grbit )
{
    TRACE( "sesid %Iu, dbid %lu, table %s, grbit %#lx\n", sesid, dbid, debugstr_w(table_name), grbit );
    return JET_errSuccess;
}

JET_ERR WINAPI JetGetErrorInfoW( void *context, void *pv_result, unsigned long cb_max,
                                 unsigned long info_level, unsigned long err_type )
{
    TRACE( "context %p, pv_result %p, cb_max %lu, info_level %lu\n",
           context, pv_result, cb_max, info_level );
    if (pv_result && cb_max) memset( pv_result, 0, cb_max );
    return JET_errSuccess;
}

static JET_ERR create_table_col_idx_common( JET_SESID sesid, JET_DBID dbid, const WCHAR *table_name,
                                            unsigned long pages, unsigned long density,
                                            JET_COLUMNCREATE_W *cols, unsigned long c_cols,
                                            void *idxs, unsigned long c_idxs, unsigned long idx_stride,
                                            JET_TABLEID *out_tid, unsigned long *out_created )
{
    JET_TABLEID tid = 0;
    JET_ERR err;
    unsigned long i, created = 0;

    if (!table_name || !table_name[0]) return JET_errInvalidParameter;
    err = JetCreateTableW( sesid, dbid, table_name, pages, density, &tid );
    if (err != JET_errSuccess) return err;
    created = 1;

    for (i = 0; i < c_cols && cols; i++)
    {
        JET_COLUMNDEF cd;
        memset( &cd, 0, sizeof(cd) );
        cd.cbStruct = sizeof(cd);
        cd.coltyp = cols[i].coltyp;
        cd.cbMax = cols[i].cbMax;
        cd.grbit = cols[i].grbit;
        cd.cp = (unsigned short)cols[i].cp;
        cols[i].err = JetAddColumnW( sesid, tid, cols[i].szColumnName, &cd,
                                     cols[i].pvDefault, cols[i].cbDefault, &cols[i].columnid );
        if (cols[i].err != JET_errSuccess)
        {
            JetCloseTable( sesid, tid );
            JetDeleteTableW( sesid, dbid, table_name );
            return cols[i].err;
        }
        created++;
    }

    if (c_idxs && idxs)
    {
        err = create_indexes_strided( sesid, tid, idxs, c_idxs, idx_stride );
        if (err != JET_errSuccess)
        {
            JetCloseTable( sesid, tid );
            JetDeleteTableW( sesid, dbid, table_name );
            return err;
        }
        created += c_idxs;
    }

    if (out_tid) *out_tid = tid;
    if (out_created) *out_created = created;
    return JET_errSuccess;
}

JET_ERR WINAPI JetCreateTableColumnIndexW( JET_SESID sesid, JET_DBID dbid, JET_TABLECREATE_W *tc )
{
    TRACE( "sesid %Iu, dbid %lu, tc %p\n", sesid, dbid, tc );
    if (!tc) return JET_errInvalidParameter;
    return create_table_col_idx_common( sesid, dbid, tc->szTableName, tc->ulPages, tc->ulDensity,
                                        tc->rgcolumncreate, tc->cColumns, tc->rgindexcreate, tc->cIndexes,
                                        sizeof(JET_INDEXCREATE_W), &tc->tableid, &tc->cCreated );
}

JET_ERR WINAPI JetCreateTableColumnIndex2W( JET_SESID sesid, JET_DBID dbid, JET_TABLECREATE2_W *tc )
{
    TRACE( "sesid %Iu, dbid %lu, tc %p\n", sesid, dbid, tc );
    if (!tc) return JET_errInvalidParameter;
    return create_table_col_idx_common( sesid, dbid, tc->szTableName, tc->ulPages, tc->ulDensity,
                                        tc->rgcolumncreate, tc->cColumns, tc->rgindexcreate, tc->cIndexes,
                                        sizeof(JET_INDEXCREATE_W), &tc->tableid, &tc->cCreated );
}

JET_ERR WINAPI JetOpenTempTable3( JET_SESID sesid, const JET_COLUMNDEF *columndefs, unsigned long count,
                                  JET_UNICODEINDEX *idx_unicode, JET_GRBIT grbit,
                                  JET_TABLEID *tableid, JET_COLUMNID *columnids )
{
    int tidx, cidx;
    unsigned long i;
    struct esent_table *tbl;

    TRACE( "sesid %Iu, count %lu, grbit %#lx\n", sesid, count, grbit );
    if (!tableid || (count && !columndefs)) return JET_errInvalidParameter;
    *tableid = 0;

    EnterCriticalSection( &g_esent_cs );
    for (tidx = 0; tidx < JET_MAX_TABLES; tidx++)
        if (!g_temp_db.tables[tidx].used) break;
    for (cidx = 0; cidx < JET_MAX_CURSORS; cidx++)
        if (!g_cursors[cidx].used) break;
    if (tidx >= JET_MAX_TABLES || cidx >= JET_MAX_CURSORS || count > JET_MAX_COLS)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errOutOfMemory;
    }

    tbl = &g_temp_db.tables[tidx];
    memset( tbl, 0, sizeof(*tbl) );
    tbl->used = TRUE;
    tbl->next_colid = 1;
    tbl->next_autoinc = 1;
    tbl->cursor_ref = 1;
    for (i = 0; i < count; i++)
    {
        struct esent_col *col = &tbl->cols[tbl->col_cnt++];
        col->id = tbl->next_colid++;
        col->coltyp = columndefs[i].coltyp;
        col->cp = columndefs[i].cp;
        col->cbMax = columndefs[i].cbMax;
        col->grbit = columndefs[i].grbit;
        if (columnids) columnids[i] = col->id;
    }

    memset( &g_cursors[cidx], 0, sizeof(g_cursors[cidx]) );
    g_cursors[cidx].used = TRUE;
    g_cursors[cidx].db_idx = -1;
    g_cursors[cidx].tbl_idx = tidx;
    g_cursors[cidx].cur_row = -1;
    g_cursors[cidx].prep_mode = -1;
    *tableid = (JET_TABLEID)(cidx + 1);
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetOpenTempTable2( JET_SESID sesid, const JET_COLUMNDEF *columndefs, unsigned long count,
                                  unsigned long lcid, JET_GRBIT grbit,
                                  JET_TABLEID *tableid, JET_COLUMNID *columnids )
{
    return JetOpenTempTable3( sesid, columndefs, count, NULL, grbit, tableid, columnids );
}

JET_ERR WINAPI JetOpenTempTable( JET_SESID sesid, const JET_COLUMNDEF *columndefs, unsigned long count,
                                 JET_GRBIT grbit, JET_TABLEID *tableid, JET_COLUMNID *columnids )
{
    return JetOpenTempTable3( sesid, columndefs, count, NULL, grbit, tableid, columnids );
}

JET_ERR WINAPI JetDetachDatabase2W( JET_SESID sesid, const WCHAR *filename, JET_GRBIT grbit )
{
    return JetDetachDatabaseW( sesid, filename );
}

JET_ERR WINAPI JetBeginTransaction3( JET_SESID sesid, __int64 trxid, JET_GRBIT grbit )
{
    return JetBeginTransaction2( sesid, grbit );
}

JET_ERR WINAPI JetCreateIndex4W( JET_SESID sesid, JET_TABLEID tableid, JET_INDEXCREATE3_W *index_create, unsigned long count )
{
    return create_indexes_strided( sesid, tableid, index_create, count, sizeof(JET_INDEXCREATE3_W) );
}

JET_ERR WINAPI JetCreateTableColumnIndex4W( JET_SESID sesid, JET_DBID dbid, JET_TABLECREATE4_W *tc )
{
    TRACE( "sesid %Iu, dbid %lu, tc %p\n", sesid, dbid, tc );
    if (!tc) return JET_errInvalidParameter;
    return create_table_col_idx_common( sesid, dbid, tc->szTableName, tc->ulPages, tc->ulDensity,
                                        tc->rgcolumncreate, tc->cColumns, tc->rgindexcreate, tc->cIndexes,
                                        sizeof(JET_INDEXCREATE3_W), &tc->tableid, &tc->cCreated );
}

JET_ERR WINAPI JetSetCurrentIndex4W( JET_SESID sesid, JET_TABLEID tableid, const WCHAR *index_name,
                                     void *indexid, JET_GRBIT grbit, unsigned long itag )
{
    return JetSetCurrentIndex2W( sesid, tableid, index_name, grbit );
}

JET_ERR WINAPI JetDeleteColumn2W( JET_SESID sesid, JET_TABLEID tableid, const WCHAR *col_name, JET_GRBIT grbit )
{
    struct esent_table *tbl;
    unsigned long i, r, c;

    TRACE( "sesid %Iu, tableid %Iu, col %s, grbit %#lx\n", sesid, tableid, debugstr_w(col_name), grbit );
    if (!col_name || !col_name[0]) return JET_errInvalidParameter;
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, NULL );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    for (i = 0; i < tbl->col_cnt; i++)
    {
        if (!wcsicmp( tbl->cols[i].name, col_name ))
        {
            JET_COLUMNID del_id = tbl->cols[i].id;
            HeapFree( GetProcessHeap(), 0, tbl->cols[i].def_val );
            if (i + 1 < tbl->col_cnt)
                memmove( &tbl->cols[i], &tbl->cols[i + 1], (tbl->col_cnt - i - 1) * sizeof(tbl->cols[0]) );
            tbl->col_cnt--;
            for (r = 0; r < tbl->row_cnt; r++)
            {
                if (!tbl->rows[r].used) continue;
                for (c = 0; c < tbl->rows[r].cell_cnt; c++)
                {
                    if (tbl->rows[r].cells[c].colid == del_id)
                    {
                        HeapFree( GetProcessHeap(), 0, tbl->rows[r].cells[c].data );
                        if (c + 1 < tbl->rows[r].cell_cnt)
                            memmove( &tbl->rows[r].cells[c], &tbl->rows[r].cells[c + 1],
                                     (tbl->rows[r].cell_cnt - c - 1) * sizeof(tbl->rows[r].cells[0]) );
                        tbl->rows[r].cell_cnt--;
                        break;
                    }
                }
            }
            LeaveCriticalSection( &g_esent_cs );
            return JET_errSuccess;
        }
    }
    LeaveCriticalSection( &g_esent_cs );
    return JET_errColumnNotFound;
}

JET_ERR WINAPI JetRenameColumnW( JET_SESID sesid, JET_TABLEID tableid, const WCHAR *name,
                                 const WCHAR *new_name, JET_GRBIT grbit )
{
    struct esent_table *tbl;
    unsigned long i;

    TRACE( "sesid %Iu, tableid %Iu, %s -> %s\n", sesid, tableid, debugstr_w(name), debugstr_w(new_name) );
    if (!name || !new_name) return JET_errInvalidParameter;
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, NULL );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    for (i = 0; i < tbl->col_cnt; i++)
    {
        if (!wcsicmp( tbl->cols[i].name, name ))
        {
            lstrcpynW( tbl->cols[i].name, new_name, ARRAY_SIZE(tbl->cols[i].name) );
            LeaveCriticalSection( &g_esent_cs );
            return JET_errSuccess;
        }
    }
    LeaveCriticalSection( &g_esent_cs );
    return JET_errColumnNotFound;
}

JET_ERR WINAPI JetDeleteIndexW( JET_SESID sesid, JET_TABLEID tableid, const WCHAR *index_name )
{
    struct esent_table *tbl;
    unsigned long i;

    TRACE( "sesid %Iu, tableid %Iu, index %s\n", sesid, tableid, debugstr_w(index_name) );
    if (!index_name || !index_name[0]) return JET_errInvalidParameter;
    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, NULL );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    for (i = 0; i < tbl->idx_cnt; i++)
    {
        if (!wcsicmp( tbl->indexes[i].name, index_name ))
        {
            if (i + 1 < tbl->idx_cnt)
                memmove( &tbl->indexes[i], &tbl->indexes[i + 1], (tbl->idx_cnt - i - 1) * sizeof(tbl->indexes[0]) );
            tbl->idx_cnt--;
            LeaveCriticalSection( &g_esent_cs );
            return JET_errSuccess;
        }
    }
    LeaveCriticalSection( &g_esent_cs );
    return JET_errIndexNotFound;
}

JET_ERR WINAPI JetGetObjectInfoW( JET_SESID sesid, JET_DBID dbid, unsigned long objtyp,
                                  const WCHAR *container_name, const WCHAR *object_name,
                                  void *pv_result, unsigned long cb_max, unsigned long info_level )
{
    int didx = (int)dbid - 1, tidx;
    TRACE( "sesid %Iu, dbid %lu, objtyp %lu, obj %s, level %lu\n",
           sesid, dbid, objtyp, debugstr_w(object_name), info_level );
    if (!pv_result) return JET_errInvalidParameter;
    EnterCriticalSection( &g_esent_cs );
    if (didx < 0 || didx >= JET_MAX_OBJECTS || !g_dbs[didx].used || !g_dbs[didx].open_ref)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidDatabaseId;
    }
    tidx = find_table_in_db( didx, object_name );
    if (tidx < 0)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errObjectNotFound;
    }
    if (info_level == 0 && cb_max >= sizeof(JET_OBJECTINFO))
    {
        JET_OBJECTINFO *oi = pv_result;
        struct esent_table *tbl = &g_dbs[didx].tables[tidx];
        unsigned long i, live = 0;
        for (i = 0; i < tbl->row_cnt; i++)
            if (tbl->rows[i].used) live++;
        memset( oi, 0, sizeof(*oi) );
        oi->cbStruct = sizeof(*oi);
        oi->objtyp = 1;
        oi->cRecord = live;
        oi->cPage = 1;
    }
    else if (cb_max)
    {
        memset( pv_result, 0, cb_max );
    }
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetGetTableIndexInfoW( JET_SESID sesid, JET_TABLEID tableid, const WCHAR *index_name,
                                      void *pv_result, unsigned long cb_max, unsigned long info_level )
{
    struct esent_table *tbl;
    unsigned long i, s;

    TRACE( "sesid %Iu, tableid %Iu, index %s, level %lu\n", sesid, tableid, debugstr_w(index_name), info_level );
    if (!pv_result) return JET_errInvalidParameter;

    if (info_level == 0 || info_level == 1)
    {
        JET_COLUMNDEF defs[16];
        JET_COLUMNID cids[16];
        JET_TABLEID temp_tid = 0;
        JET_INDEXLIST *il = pv_result;
        JET_ERR err;
        struct esent_index idx_copy[JET_MAX_INDEXES];
        struct esent_col col_copy[JET_MAX_COLS];
        unsigned long idx_cnt = 0, col_cnt = 0, recs = 0;

        if (cb_max < sizeof(JET_INDEXLIST))
            return JET_errBufferTooSmall;

        EnterCriticalSection( &g_esent_cs );
        tbl = esent_get_cursor_table( tableid, NULL );
        if (!tbl)
        {
            LeaveCriticalSection( &g_esent_cs );
            return JET_errInvalidTableId;
        }
        idx_cnt = tbl->idx_cnt;
        col_cnt = tbl->col_cnt;
        memcpy( idx_copy, tbl->indexes, idx_cnt * sizeof(idx_copy[0]) );
        memcpy( col_copy, tbl->cols, col_cnt * sizeof(col_copy[0]) );
        LeaveCriticalSection( &g_esent_cs );

        memset( defs, 0, sizeof(defs) );
        for (i = 0; i < 16; i++)
        {
            defs[i].cbStruct = sizeof(defs[i]);
            defs[i].coltyp = (i == 0 || i == 14) ? JET_coltypText : JET_coltypLong;
            defs[i].cp = (i == 0 || i == 14) ? 1200 : 0;
            defs[i].cbMax = (i == 0 || i == 14) ? 130 : 4;
        }
        err = JetOpenTempTable3( sesid, defs, 16, NULL, 0, &temp_tid, cids );
        if (err != JET_errSuccess) return err;

        for (i = 0; i < idx_cnt; i++)
        {
            unsigned long segs = idx_copy[i].seg_cnt ? idx_copy[i].seg_cnt : 1;
            if (index_name && index_name[0] && wcsicmp( idx_copy[i].name, index_name )) continue;
            for (s = 0; s < segs; s++)
            {
                unsigned long col_idx;
                JET_COLUMNID cid = idx_copy[i].seg_cnt ? idx_copy[i].segs[s].colid : 0;
                JET_COLTYP ctyp = 0;
                JET_GRBIT cgrbit = 0;
                const WCHAR *cname = L"";
                for (col_idx = 0; col_idx < col_cnt; col_idx++)
                {
                    if (col_copy[col_idx].id == cid)
                    {
                        ctyp = col_copy[col_idx].coltyp;
                        cgrbit = col_copy[col_idx].grbit;
                        cname = col_copy[col_idx].name;
                        break;
                    }
                }
                err = JetPrepareUpdate( sesid, temp_tid, JET_prepInsert );
                if (err != JET_errSuccess)
                {
                    JetCloseTable( sesid, temp_tid );
                    return err;
                }
                {
                    JetSetColumn( sesid, temp_tid, cids[0], idx_copy[i].name, (lstrlenW(idx_copy[i].name) + 1) * sizeof(WCHAR), 0, NULL );
                    JetSetColumn( sesid, temp_tid, cids[1], &idx_copy[i].grbit, sizeof(idx_copy[i].grbit), 0, NULL );
                    JetSetColumn( sesid, temp_tid, cids[5], &segs, sizeof(segs), 0, NULL );
                    JetSetColumn( sesid, temp_tid, cids[6], &s, sizeof(s), 0, NULL );
                    JetSetColumn( sesid, temp_tid, cids[7], &cid, sizeof(cid), 0, NULL );
                    JetSetColumn( sesid, temp_tid, cids[8], &ctyp, sizeof(ctyp), 0, NULL );
                    JetSetColumn( sesid, temp_tid, cids[13], &cgrbit, sizeof(cgrbit), 0, NULL );
                    JetSetColumn( sesid, temp_tid, cids[14], cname, (lstrlenW(cname) + 1) * sizeof(WCHAR), 0, NULL );
                    err = JetUpdate( sesid, temp_tid, NULL, 0, NULL );
                    if (err != JET_errSuccess)
                    {
                        JetCloseTable( sesid, temp_tid );
                        return err;
                    }
                    recs++;
                }
            }
        }
        memset( il, 0, sizeof(*il) );
        il->cbStruct = sizeof(*il);
        il->tableid = temp_tid;
        il->cRecord = recs;
        il->columnidindexname = cids[0];
        il->columnidgrbitIndex = cids[1];
        il->columnidcKey = cids[2];
        il->columnidcEntry = cids[3];
        il->columnidcPage = cids[4];
        il->columnidcColumn = cids[5];
        il->columnidiColumn = cids[6];
        il->columnidcolumnid = cids[7];
        il->columnidcoltyp = cids[8];
        il->columnidCountry = cids[9];
        il->columnidLangid = cids[10];
        il->columnidCp = cids[11];
        il->columnidCollate = cids[12];
        il->columnidgrbitColumn = cids[13];
        il->columnidcolumnname = cids[14];
        il->columnidLCMapFlags = cids[15];
        return JET_errSuccess;
    }

    EnterCriticalSection( &g_esent_cs );
    tbl = esent_get_cursor_table( tableid, NULL );
    if (!tbl)
    {
        LeaveCriticalSection( &g_esent_cs );
        return JET_errInvalidTableId;
    }
    if (index_name && index_name[0])
    {
        for (i = 0; i < tbl->idx_cnt; i++)
            if (!wcsicmp( tbl->indexes[i].name, index_name )) break;
        if (i >= tbl->idx_cnt)
        {
            LeaveCriticalSection( &g_esent_cs );
            return JET_errIndexNotFound;
        }
    }
    if (cb_max) memset( pv_result, 0, cb_max );
    LeaveCriticalSection( &g_esent_cs );
    return JET_errSuccess;
}

JET_ERR WINAPI JetSetTableSequential( JET_SESID sesid, JET_TABLEID tableid, JET_GRBIT grbit )
{
    TRACE( "sesid %Iu, tableid %Iu, grbit %#lx\n", sesid, tableid, grbit );
    return JET_errSuccess;
}

JET_ERR WINAPI JetResetTableSequential( JET_SESID sesid, JET_TABLEID tableid, JET_GRBIT grbit )
{
    TRACE( "sesid %Iu, tableid %Iu, grbit %#lx\n", sesid, tableid, grbit );
    return JET_errSuccess;
}

JET_ERR WINAPI JetOpenTemporaryTable( JET_SESID sesid, JET_OPENTEMPORARYTABLE *ott )
{
    TRACE( "sesid %Iu, ott %p\n", sesid, ott );
    if (!ott) return JET_errInvalidParameter;
    return JetOpenTempTable3( sesid, ott->prgcolumndef, ott->ccolumn, ott->pidxunicode,
                              ott->grbit, &ott->tableid, ott->prgcolumnid );
}
