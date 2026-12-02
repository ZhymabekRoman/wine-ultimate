/*
 * Unit tests for esent.dll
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

#include <stdarg.h>
#include <string.h>

#include "windef.h"
#include "winbase.h"
#include "wine/test.h"
#include "../esent_private.h"

static JET_ERR (WINAPI *pJetCreateInstanceW)( JET_INSTANCE *, const WCHAR * );
static JET_ERR (WINAPI *pJetInit)( JET_INSTANCE * );
static JET_ERR (WINAPI *pJetTerm)( JET_INSTANCE );
static JET_ERR (WINAPI *pJetBeginSessionW)( JET_INSTANCE, JET_SESID *, const WCHAR *, const WCHAR * );
static JET_ERR (WINAPI *pJetEndSession)( JET_SESID, JET_GRBIT );
static JET_ERR (WINAPI *pJetCreateDatabase2W)( JET_SESID, const WCHAR *, unsigned long, JET_DBID *, JET_GRBIT );
static JET_ERR (WINAPI *pJetOpenDatabaseW)( JET_SESID, const WCHAR *, const WCHAR *, JET_DBID *, JET_GRBIT );
static JET_ERR (WINAPI *pJetCloseDatabase)( JET_SESID, JET_DBID, JET_GRBIT );
static JET_ERR (WINAPI *pJetDetachDatabaseW)( JET_SESID, const WCHAR * );
static JET_ERR (WINAPI *pJetCreateTableW)( JET_SESID, JET_DBID, const WCHAR *, unsigned long, unsigned long, JET_TABLEID * );
static JET_ERR (WINAPI *pJetOpenTableW)( JET_SESID, JET_DBID, const WCHAR *, const void *, unsigned long, JET_GRBIT, JET_TABLEID * );
static JET_ERR (WINAPI *pJetCloseTable)( JET_SESID, JET_TABLEID );
static JET_ERR (WINAPI *pJetAddColumnW)( JET_SESID, JET_TABLEID, const WCHAR *, const JET_COLUMNDEF *, const void *, unsigned long, JET_COLUMNID * );
static JET_ERR (WINAPI *pJetDeleteColumn2W)( JET_SESID, JET_TABLEID, const WCHAR *, JET_GRBIT );
static JET_ERR (WINAPI *pJetGetTableColumnInfoW)( JET_SESID, JET_TABLEID, const WCHAR *, void *, unsigned long, unsigned long );
static JET_ERR (WINAPI *pJetGetTableIndexInfoW)( JET_SESID, JET_TABLEID, const WCHAR *, void *, unsigned long, unsigned long );
static JET_ERR (WINAPI *pJetDupCursor)( JET_SESID, JET_TABLEID, JET_TABLEID *, JET_GRBIT );
static JET_ERR (WINAPI *pJetCreateIndex2W)( JET_SESID, JET_TABLEID, void *, unsigned long );
static JET_ERR (WINAPI *pJetSetCurrentIndex2W)( JET_SESID, JET_TABLEID, const WCHAR *, JET_GRBIT );
static JET_ERR (WINAPI *pJetCreateTableColumnIndex4W)( JET_SESID, JET_DBID, JET_TABLECREATE4_W * );
static JET_ERR (WINAPI *pJetOpenTempTable3)( JET_SESID, const JET_COLUMNDEF *, unsigned long, JET_UNICODEINDEX *, JET_GRBIT, JET_TABLEID *, JET_COLUMNID * );
static JET_ERR (WINAPI *pJetPrepareUpdate)( JET_SESID, JET_TABLEID, unsigned long );
static JET_ERR (WINAPI *pJetSetColumn)( JET_SESID, JET_TABLEID, JET_COLUMNID, const void *, unsigned long, JET_GRBIT, JET_SETINFO * );
static JET_ERR (WINAPI *pJetUpdate)( JET_SESID, JET_TABLEID, void *, unsigned long, unsigned long * );
static JET_ERR (WINAPI *pJetRetrieveColumn)( JET_SESID, JET_TABLEID, JET_COLUMNID, void *, unsigned long, unsigned long *, JET_GRBIT, JET_RETINFO * );
static JET_ERR (WINAPI *pJetMove)( JET_SESID, JET_TABLEID, LONG, JET_GRBIT );
static JET_ERR (WINAPI *pJetMakeKey)( JET_SESID, JET_TABLEID, const void *, unsigned long, JET_GRBIT );
static JET_ERR (WINAPI *pJetSeek)( JET_SESID, JET_TABLEID, JET_GRBIT );
static JET_ERR (WINAPI *pJetSetIndexRange)( JET_SESID, JET_TABLEID, JET_GRBIT );
static JET_ERR (WINAPI *pJetGetBookmark)( JET_SESID, JET_TABLEID, void *, unsigned long, unsigned long * );
static JET_ERR (WINAPI *pJetGotoBookmark)( JET_SESID, JET_TABLEID, void *, unsigned long );

static BOOL init_procs(void)
{
    HMODULE mod = LoadLibraryA( "esent.dll" );
    if (!mod) return FALSE;
#define LOAD_PROC(x) p##x = (void *)GetProcAddress( mod, #x ); ok( p##x != NULL, "missing " #x "\n" )
    LOAD_PROC( JetCreateInstanceW );
    LOAD_PROC( JetInit );
    LOAD_PROC( JetTerm );
    LOAD_PROC( JetBeginSessionW );
    LOAD_PROC( JetEndSession );
    LOAD_PROC( JetCreateDatabase2W );
    LOAD_PROC( JetOpenDatabaseW );
    LOAD_PROC( JetCloseDatabase );
    LOAD_PROC( JetDetachDatabaseW );
    LOAD_PROC( JetCreateTableW );
    LOAD_PROC( JetOpenTableW );
    LOAD_PROC( JetCloseTable );
    LOAD_PROC( JetAddColumnW );
    LOAD_PROC( JetDeleteColumn2W );
    LOAD_PROC( JetGetTableColumnInfoW );
    LOAD_PROC( JetGetTableIndexInfoW );
    LOAD_PROC( JetDupCursor );
    LOAD_PROC( JetCreateIndex2W );
    LOAD_PROC( JetSetCurrentIndex2W );
    LOAD_PROC( JetCreateTableColumnIndex4W );
    LOAD_PROC( JetOpenTempTable3 );
    LOAD_PROC( JetPrepareUpdate );
    LOAD_PROC( JetSetColumn );
    LOAD_PROC( JetUpdate );
    LOAD_PROC( JetRetrieveColumn );
    LOAD_PROC( JetMove );
    LOAD_PROC( JetMakeKey );
    LOAD_PROC( JetSeek );
    LOAD_PROC( JetSetIndexRange );
    LOAD_PROC( JetGetBookmark );
    LOAD_PROC( JetGotoBookmark );
#undef LOAD_PROC
    return pJetCreateInstanceW && pJetInit && pJetTerm && pJetBeginSessionW && pJetEndSession &&
           pJetCreateDatabase2W && pJetOpenDatabaseW && pJetCloseDatabase && pJetDetachDatabaseW &&
           pJetCreateTableW && pJetOpenTableW && pJetCloseTable && pJetAddColumnW &&
           pJetDeleteColumn2W && pJetGetTableColumnInfoW && pJetGetTableIndexInfoW &&
           pJetDupCursor && pJetCreateIndex2W && pJetSetCurrentIndex2W && pJetCreateTableColumnIndex4W &&
           pJetOpenTempTable3 && pJetPrepareUpdate && pJetSetColumn && pJetUpdate &&
           pJetRetrieveColumn && pJetMove && pJetMakeKey && pJetSeek && pJetSetIndexRange &&
           pJetGetBookmark && pJetGotoBookmark;
}

static void test_lifecycle(void)
{
    static const WCHAR inst_name[] = L"test_inst";
    static const WCHAR db_path[] = L"C:\\test_esent_lifecycle.edb";
    static const WCHAR tbl_name[] = L"t1";
    JET_INSTANCE inst = 0;
    JET_SESID sesid = 0;
    JET_DBID dbid = 0;
    JET_TABLEID tblid = 0;
    JET_ERR err;

    err = pJetCreateInstanceW( &inst, inst_name );
    ok( err == JET_errSuccess, "JetCreateInstanceW got %d\n", (int)err );
    err = pJetInit( &inst );
    ok( err == JET_errSuccess, "JetInit got %d\n", (int)err );
    err = pJetBeginSessionW( inst, &sesid, NULL, NULL );
    ok( err == JET_errSuccess, "JetBeginSessionW got %d\n", (int)err );

    err = pJetCreateDatabase2W( sesid, db_path, 0, &dbid, 0 );
    ok( err == JET_errSuccess, "JetCreateDatabase2W got %d\n", (int)err );
    err = pJetCreateTableW( sesid, dbid, tbl_name, 0, 0, &tblid );
    ok( err == JET_errSuccess, "JetCreateTableW got %d\n", (int)err );

    err = pJetCloseTable( sesid, tblid );
    ok( err == JET_errSuccess, "JetCloseTable got %d\n", (int)err );
    err = pJetCloseTable( sesid, tblid );
    ok( err == JET_errInvalidTableId, "double JetCloseTable got %d\n", (int)err );

    err = pJetCloseDatabase( sesid, dbid, 0 );
    ok( err == JET_errSuccess, "JetCloseDatabase got %d\n", (int)err );
    err = pJetCloseDatabase( sesid, dbid, 0 );
    ok( err == JET_errInvalidDatabaseId, "double JetCloseDatabase got %d\n", (int)err );

    err = pJetOpenTableW( sesid, dbid, tbl_name, NULL, 0, 0, &tblid );
    ok( err == JET_errInvalidDatabaseId, "JetOpenTableW on closed db got %d\n", (int)err );

    err = pJetDetachDatabaseW( sesid, db_path );
    ok( err == JET_errSuccess, "JetDetachDatabaseW got %d\n", (int)err );
    err = pJetOpenDatabaseW( sesid, db_path, NULL, &dbid, 0 );
    ok( err == JET_errFileNotFound, "JetOpenDatabaseW after detach got %d\n", (int)err );

    err = pJetEndSession( sesid, 0 );
    ok( err == JET_errSuccess, "JetEndSession got %d\n", (int)err );
    err = pJetEndSession( sesid, 0 );
    ok( err == JET_errInvalidSesid, "double JetEndSession got %d\n", (int)err );

    err = pJetTerm( inst );
    ok( err == JET_errSuccess, "JetTerm got %d\n", (int)err );
}

static void test_schema_and_rollback(void)
{
    static const WCHAR db_path[] = L"C:\\test_esent_schema.edb";
    static const WCHAR bad_tbl[] = L"bad_tbl";
    static const WCHAR good_tbl[] = L"good_tbl";
    static const WCHAR col_id[] = L"id";
    static const WCHAR col_val[] = L"val";
    static const WCHAR col_def[] = L"defcol";
    static const WCHAR idx_bad[] = L"bad_idx";
    static const WCHAR key_bad[] = L"+nonexistent\0";
    JET_INSTANCE inst = 0;
    JET_SESID sesid = 0;
    JET_DBID dbid = 0;
    JET_TABLEID tblid = 0;
    JET_COLUMNDEF cdef;
    JET_COLUMNID cid_id = 0, cid_val = 0, cid_def = 0;
    JET_COLUMNBASE_W cbase;
    JET_INDEXLIST ilist;
    JET_COLUMNCREATE_W cols[1];
    JET_INDEXCREATE3_W idxs[1];
    JET_TABLECREATE4_W tc;
    DWORD def_dword = 42, out_dword = 0;
    unsigned long cb_actual = 0;
    JET_ERR err;

    err = pJetCreateInstanceW( &inst, L"schema_inst" );
    ok( err == JET_errSuccess, "JetCreateInstanceW got %d\n", (int)err );
    err = pJetInit( &inst );
    ok( err == JET_errSuccess, "JetInit got %d\n", (int)err );
    err = pJetBeginSessionW( inst, &sesid, NULL, NULL );
    ok( err == JET_errSuccess, "JetBeginSessionW got %d\n", (int)err );
    err = pJetCreateDatabase2W( sesid, db_path, 0, &dbid, 0 );
    ok( err == JET_errSuccess, "JetCreateDatabase2W got %d\n", (int)err );

    /* Verify JetCreateTableColumnIndex4W rolls back table on bad index */
    memset( cols, 0, sizeof(cols) );
    cols[0].cbStruct = sizeof(cols[0]);
    cols[0].szColumnName = (WCHAR *)col_id;
    cols[0].coltyp = JET_coltypLong;
    cols[0].cbMax = 4;

    memset( idxs, 0, sizeof(idxs) );
    idxs[0].cbStruct = sizeof(idxs[0]);
    idxs[0].szIndexName = (WCHAR *)idx_bad;
    idxs[0].szKey = (WCHAR *)key_bad;
    idxs[0].cbKey = sizeof(key_bad);

    memset( &tc, 0, sizeof(tc) );
    tc.cbStruct = sizeof(tc);
    tc.szTableName = (WCHAR *)bad_tbl;
    tc.rgcolumncreate = cols;
    tc.cColumns = 1;
    tc.rgindexcreate = idxs;
    tc.cIndexes = 1;

    err = pJetCreateTableColumnIndex4W( sesid, dbid, &tc );
    ok( err == JET_errColumnNotFound, "JetCreateTableColumnIndex4W bad index got %d\n", (int)err );
    err = pJetOpenTableW( sesid, dbid, bad_tbl, NULL, 0, 0, &tblid );
    ok( err == JET_errObjectNotFound, "rolled-back table still exists: %d\n", (int)err );

    /* Normal table, default value, column/index info buffer checks, column deletion */
    err = pJetCreateTableW( sesid, dbid, good_tbl, 0, 0, &tblid );
    ok( err == JET_errSuccess, "JetCreateTableW got %d\n", (int)err );

    memset( &cdef, 0, sizeof(cdef) );
    cdef.cbStruct = sizeof(cdef);
    cdef.coltyp = JET_coltypLong;
    cdef.cbMax = 4;
    cdef.grbit = JET_bitColumnAutoincrement;
    err = pJetAddColumnW( sesid, tblid, col_id, &cdef, NULL, 0, &cid_id );
    ok( err == JET_errSuccess, "JetAddColumnW id got %d\n", (int)err );

    memset( &cdef, 0, sizeof(cdef) );
    cdef.cbStruct = sizeof(cdef);
    cdef.coltyp = JET_coltypLong;
    cdef.cbMax = 4;
    err = pJetAddColumnW( sesid, tblid, col_val, &cdef, NULL, 0, &cid_val );
    ok( err == JET_errSuccess, "JetAddColumnW val got %d\n", (int)err );

    err = pJetAddColumnW( sesid, tblid, col_def, &cdef, &def_dword, sizeof(def_dword), &cid_def );
    ok( err == JET_errSuccess, "JetAddColumnW def got %d\n", (int)err );

    /* Buffer too small checks */
    err = pJetGetTableColumnInfoW( sesid, tblid, col_def, &cbase, 4, 4 );
    ok( err == JET_errBufferTooSmall, "JetGetTableColumnInfoW small buf got %d\n", (int)err );
    err = pJetGetTableIndexInfoW( sesid, tblid, NULL, &ilist, 4, 1 );
    ok( err == JET_errBufferTooSmall, "JetGetTableIndexInfoW small buf got %d\n", (int)err );

    /* Insert row, verify default + autoinc, then delete column and verify purge */
    err = pJetPrepareUpdate( sesid, tblid, JET_prepInsert );
    ok( err == JET_errSuccess, "JetPrepareUpdate got %d\n", (int)err );
    err = pJetSetColumn( sesid, tblid, cid_val, &def_dword, sizeof(def_dword), 0, NULL );
    ok( err == JET_errSuccess, "JetSetColumn val got %d\n", (int)err );
    err = pJetUpdate( sesid, tblid, NULL, 0, NULL );
    ok( err == JET_errSuccess, "JetUpdate got %d\n", (int)err );

    err = pJetMove( sesid, tblid, JET_MoveFirst, 0 );
    ok( err == JET_errSuccess, "JetMove first got %d\n", (int)err );
    err = pJetRetrieveColumn( sesid, tblid, cid_def, &out_dword, sizeof(out_dword), &cb_actual, 0, NULL );
    ok( err == JET_errSuccess && out_dword == 42 && cb_actual == 4,
        "default value got err=%d val=%lu cb=%lu\n", (int)err, (unsigned long)out_dword, cb_actual );

    err = pJetDeleteColumn2W( sesid, tblid, col_val, 0 );
    ok( err == JET_errSuccess, "JetDeleteColumn2W got %d\n", (int)err );
    err = pJetRetrieveColumn( sesid, tblid, cid_val, &out_dword, sizeof(out_dword), &cb_actual, 0, NULL );
    ok( err == JET_errColumnNotFound, "deleted column retrieve got %d\n", (int)err );

    pJetCloseTable( sesid, tblid );
    pJetCloseDatabase( sesid, dbid, 0 );
    pJetDetachDatabaseW( sesid, db_path );
    pJetEndSession( sesid, 0 );
    pJetTerm( inst );
}

static void test_cursor_seek_range_and_lv(void)
{
    static const WCHAR db_path[] = L"C:\\test_esent_cursor.edb";
    static const WCHAR tbl_name[] = L"items";
    static const WCHAR idx_pk[] = L"pk";
    static const WCHAR key_pk[] = L"+k\0";
    JET_INSTANCE inst = 0;
    JET_SESID sesid = 0;
    JET_DBID dbid = 0;
    JET_TABLEID tblid = 0;
    JET_COLUMNDEF cdef;
    JET_COLUMNID cid_auto = 0, cid_k = 0, cid_lv = 0;
    JET_INDEXCREATE_W idx;
    JET_SETINFO setinfo;
    BYTE lv_buf[16];
    BYTE bk[16];
    unsigned long cb_bk = 0, cb_actual = 0;
    LONG i, k_val, auto_val = 0;
    JET_ERR err;

    err = pJetCreateInstanceW( &inst, L"cursor_inst" );
    ok( err == JET_errSuccess, "JetCreateInstanceW got %d\n", (int)err );
    err = pJetInit( &inst );
    ok( err == JET_errSuccess, "JetInit got %d\n", (int)err );
    err = pJetBeginSessionW( inst, &sesid, NULL, NULL );
    ok( err == JET_errSuccess, "JetBeginSessionW got %d\n", (int)err );
    err = pJetCreateDatabase2W( sesid, db_path, 0, &dbid, 0 );
    ok( err == JET_errSuccess, "JetCreateDatabase2W got %d\n", (int)err );
    err = pJetCreateTableW( sesid, dbid, tbl_name, 0, 0, &tblid );
    ok( err == JET_errSuccess, "JetCreateTableW got %d\n", (int)err );

    memset( &cdef, 0, sizeof(cdef) );
    cdef.cbStruct = sizeof(cdef);
    cdef.coltyp = JET_coltypLong;
    cdef.cbMax = 4;
    cdef.grbit = JET_bitColumnAutoincrement;
    err = pJetAddColumnW( sesid, tblid, L"auto", &cdef, NULL, 0, &cid_auto );
    ok( err == JET_errSuccess, "add auto got %d\n", (int)err );

    cdef.grbit = 0;
    err = pJetAddColumnW( sesid, tblid, L"k", &cdef, NULL, 0, &cid_k );
    ok( err == JET_errSuccess, "add k got %d\n", (int)err );

    cdef.coltyp = JET_coltypLongBinary;
    cdef.cbMax = 0;
    err = pJetAddColumnW( sesid, tblid, L"lv", &cdef, NULL, 0, &cid_lv );
    ok( err == JET_errSuccess, "add lv got %d\n", (int)err );

    memset( &idx, 0, sizeof(idx) );
    idx.cbStruct = sizeof(idx);
    idx.szIndexName = (WCHAR *)idx_pk;
    idx.szKey = (WCHAR *)key_pk;
    idx.cbKey = sizeof(key_pk);
    idx.grbit = JET_bitIndexUnique | JET_bitIndexPrimary;
    err = pJetCreateIndex2W( sesid, tblid, &idx, 1 );
    ok( err == JET_errSuccess, "JetCreateIndex2W got %d\n", (int)err );

    /* Cancelled insert must not advance autoincrement */
    err = pJetPrepareUpdate( sesid, tblid, JET_prepInsert );
    ok( err == JET_errSuccess, "JetPrepareUpdate got %d\n", (int)err );
    err = pJetPrepareUpdate( sesid, tblid, JET_prepCancel );
    ok( err == JET_errSuccess, "JetPrepareUpdate cancel got %d\n", (int)err );

    /* Insert k = 10, 20, 30, 40 */
    for (i = 1; i <= 4; i++)
    {
        k_val = i * 10;
        err = pJetPrepareUpdate( sesid, tblid, JET_prepInsert );
        ok( err == JET_errSuccess, "prep %ld got %d\n", i, (int)err );
        err = pJetSetColumn( sesid, tblid, cid_k, &k_val, sizeof(k_val), 0, NULL );
        ok( err == JET_errSuccess, "set k %ld got %d\n", i, (int)err );
        err = pJetUpdate( sesid, tblid, bk, sizeof(bk), &cb_bk );
        ok( err == JET_errSuccess, "update %ld got %d\n", i, (int)err );
    }

    /* Duplicate key on unique index */
    k_val = 20;
    err = pJetPrepareUpdate( sesid, tblid, JET_prepInsert );
    ok( err == JET_errSuccess, "dup prep got %d\n", (int)err );
    err = pJetSetColumn( sesid, tblid, cid_k, &k_val, sizeof(k_val), 0, NULL );
    ok( err == JET_errSuccess, "dup set got %d\n", (int)err );
    err = pJetUpdate( sesid, tblid, NULL, 0, NULL );
    ok( err == JET_errKeyDuplicate, "duplicate unique key got %d\n", (int)err );
    pJetPrepareUpdate( sesid, tblid, JET_prepCancel );

    /* Verify autoinc started at 1 for first committed row */
    err = pJetSetCurrentIndex2W( sesid, tblid, idx_pk, 0 );
    ok( err == JET_errSuccess, "JetSetCurrentIndex2W got %d\n", (int)err );
    err = pJetMove( sesid, tblid, JET_MoveFirst, 0 );
    ok( err == JET_errSuccess, "MoveFirst got %d\n", (int)err );
    err = pJetRetrieveColumn( sesid, tblid, cid_auto, &auto_val, sizeof(auto_val), &cb_actual, 0, NULL );
    ok( err == JET_errSuccess && auto_val == 1, "first autoinc got err=%d val=%ld\n", (int)err, auto_val );

    /* LV append and overwrite */
    err = pJetPrepareUpdate( sesid, tblid, JET_prepReplace );
    ok( err == JET_errSuccess, "prepReplace got %d\n", (int)err );
    err = pJetSetColumn( sesid, tblid, cid_lv, "ABCD", 4, 0, NULL );
    ok( err == JET_errSuccess, "set LV got %d\n", (int)err );
    err = pJetSetColumn( sesid, tblid, cid_lv, "EFGH", 4, JET_bitSetAppendLV, NULL );
    ok( err == JET_errSuccess, "append LV got %d\n", (int)err );
    memset( &setinfo, 0, sizeof(setinfo) );
    setinfo.cbStruct = sizeof(setinfo);
    setinfo.ibLongValue = 2;
    err = pJetSetColumn( sesid, tblid, cid_lv, "XY", 2, JET_bitSetOverwriteLV, &setinfo );
    ok( err == JET_errSuccess, "overwrite LV got %d\n", (int)err );
    err = pJetUpdate( sesid, tblid, NULL, 0, NULL );
    ok( err == JET_errSuccess, "LV update got %d\n", (int)err );

    memset( lv_buf, 0, sizeof(lv_buf) );
    err = pJetRetrieveColumn( sesid, tblid, cid_lv, lv_buf, sizeof(lv_buf), &cb_actual, 0, NULL );
    ok( err == JET_errSuccess && cb_actual == 8 && memcmp( lv_buf, "ABXYEFGH", 8 ) == 0,
        "LV read got err=%d cb=%lu\n", (int)err, cb_actual );

    /* Bookmark small buffer & GotoBookmark */
    err = pJetGetBookmark( sesid, tblid, bk, 1, &cb_bk );
    ok( err == JET_errBufferTooSmall && cb_bk == sizeof(unsigned long),
        "small bookmark got err=%d cb=%lu\n", (int)err, cb_bk );
    err = pJetGetBookmark( sesid, tblid, bk, sizeof(bk), &cb_bk );
    ok( err == JET_errSuccess, "JetGetBookmark got %d\n", (int)err );

    /* Seek GE 20 + IndexRange <= 30 */
    k_val = 20;
    err = pJetMakeKey( sesid, tblid, &k_val, sizeof(k_val), JET_bitNewKey );
    ok( err == JET_errSuccess, "MakeKey 20 got %d\n", (int)err );
    err = pJetSeek( sesid, tblid, JET_bitSeekGE );
    ok( err == JET_errSuccess, "SeekGE 20 got %d\n", (int)err );

    k_val = 30;
    err = pJetMakeKey( sesid, tblid, &k_val, sizeof(k_val), JET_bitNewKey );
    ok( err == JET_errSuccess, "MakeKey 30 got %d\n", (int)err );
    err = pJetSetIndexRange( sesid, tblid, JET_bitRangeInclusive | JET_bitRangeUpperLimit );
    ok( err == JET_errSuccess, "JetSetIndexRange got %d\n", (int)err );

    err = pJetMove( sesid, tblid, JET_MoveNext, 0 );
    ok( err == JET_errSuccess, "MoveNext inside range got %d\n", (int)err );
    err = pJetRetrieveColumn( sesid, tblid, cid_k, &k_val, sizeof(k_val), &cb_actual, 0, NULL );
    ok( err == JET_errSuccess && k_val == 30, "range row got err=%d k=%ld\n", (int)err, k_val );

    err = pJetMove( sesid, tblid, JET_MoveNext, 0 );
    ok( err == JET_errNoCurrentRecord, "MoveNext past range got %d\n", (int)err );

    /* GotoBookmark back to k=10 */
    err = pJetGotoBookmark( sesid, tblid, bk, cb_bk );
    ok( err == JET_errSuccess, "JetGotoBookmark got %d\n", (int)err );
    err = pJetRetrieveColumn( sesid, tblid, cid_k, &k_val, sizeof(k_val), &cb_actual, 0, NULL );
    ok( err == JET_errSuccess && k_val == 10, "bookmark row got err=%d k=%ld\n", (int)err, k_val );

    pJetCloseTable( sesid, tblid );
    pJetCloseDatabase( sesid, dbid, 0 );
    pJetDetachDatabaseW( sesid, db_path );
    pJetEndSession( sesid, 0 );
    pJetTerm( inst );
}

static void test_temp_table_refcount(void)
{
    JET_INSTANCE inst = 0;
    JET_SESID sesid = 0;
    JET_TABLEID t1 = 0, t2 = 0;
    JET_COLUMNDEF cdef;
    JET_COLUMNID cid = 0;
    LONG val = 777, out_val = 0;
    unsigned long cb_actual = 0;
    JET_ERR err;

    err = pJetCreateInstanceW( &inst, L"temp_inst" );
    ok( err == JET_errSuccess, "JetCreateInstanceW got %d\n", (int)err );
    err = pJetInit( &inst );
    ok( err == JET_errSuccess, "JetInit got %d\n", (int)err );
    err = pJetBeginSessionW( inst, &sesid, NULL, NULL );
    ok( err == JET_errSuccess, "JetBeginSessionW got %d\n", (int)err );

    memset( &cdef, 0, sizeof(cdef) );
    cdef.cbStruct = sizeof(cdef);
    cdef.coltyp = JET_coltypLong;
    cdef.cbMax = 4;
    err = pJetOpenTempTable3( sesid, &cdef, 1, NULL, 0, &t1, &cid );
    ok( err == JET_errSuccess, "JetOpenTempTable3 got %d\n", (int)err );

    err = pJetPrepareUpdate( sesid, t1, JET_prepInsert );
    ok( err == JET_errSuccess, "prep got %d\n", (int)err );
    err = pJetSetColumn( sesid, t1, cid, &val, sizeof(val), 0, NULL );
    ok( err == JET_errSuccess, "set got %d\n", (int)err );
    err = pJetUpdate( sesid, t1, NULL, 0, NULL );
    ok( err == JET_errSuccess, "update got %d\n", (int)err );

    err = pJetDupCursor( sesid, t1, &t2, 0 );
    ok( err == JET_errSuccess, "JetDupCursor got %d\n", (int)err );
    err = pJetCloseTable( sesid, t1 );
    ok( err == JET_errSuccess, "close t1 got %d\n", (int)err );

    /* t2 must remain valid after t1 is closed */
    err = pJetMove( sesid, t2, JET_MoveFirst, 0 );
    ok( err == JET_errSuccess, "MoveFirst on dup temp cursor got %d\n", (int)err );
    err = pJetRetrieveColumn( sesid, t2, cid, &out_val, sizeof(out_val), &cb_actual, 0, NULL );
    ok( err == JET_errSuccess && out_val == 777, "dup temp cursor read got err=%d val=%ld\n", (int)err, out_val );

    err = pJetCloseTable( sesid, t2 );
    ok( err == JET_errSuccess, "close t2 got %d\n", (int)err );

    pJetEndSession( sesid, 0 );
    pJetTerm( inst );
}

static void test_multi_session_db_open_ref(void)
{
    WCHAR db_path[MAX_PATH];
    JET_INSTANCE inst = 0;
    JET_SESID ses1 = 0, ses2 = 0;
    JET_DBID db1 = 0, db2 = 0;
    JET_TABLEID tbl1 = 0, tbl2 = 0;
    JET_ERR err;

    GetTempPathW( ARRAY_SIZE(db_path), db_path );
    lstrcatW( db_path, L"esent_ref_test.edb" );
    err = pJetCreateInstanceW( &inst, L"ref_inst" );
    ok( err == JET_errSuccess, "JetCreateInstanceW got %d\n", (int)err );
    err = pJetInit( &inst );
    ok( err == JET_errSuccess, "JetInit got %d\n", (int)err );
    err = pJetBeginSessionW( inst, &ses1, NULL, NULL );
    ok( err == JET_errSuccess, "BeginSession 1 got %d\n", (int)err );
    err = pJetBeginSessionW( inst, &ses2, NULL, NULL );
    ok( err == JET_errSuccess, "BeginSession 2 got %d\n", (int)err );

    err = pJetCreateDatabase2W( ses1, db_path, 0, &db1, 0 );
    ok( err == JET_errSuccess, "CreateDatabase2W got %d\n", (int)err );
    err = pJetOpenDatabaseW( ses2, db_path, NULL, &db2, 0 );
    ok( err == JET_errSuccess, "OpenDatabase ses2 got %d\n", (int)err );

    err = pJetCreateTableW( ses2, db2, L"tblStatus", 1, 80, &tbl2 );
    ok( err == JET_errSuccess, "CreateTable ses2 got %d\n", (int)err );
    pJetCloseTable( ses2, tbl2 );

    /* Closing db2 on ses2 must not invalidate db1 on ses1 */
    err = pJetCloseDatabase( ses2, db2, 0 );
    ok( err == JET_errSuccess, "CloseDatabase ses2 got %d\n", (int)err );
    pJetEndSession( ses2, 0 );

    err = pJetOpenTableW( ses1, db1, L"tblStatus", NULL, 0, 0, &tbl1 );
    ok( err == JET_errSuccess, "OpenTable ses1 after ses2 close got %d\n", (int)err );
    if (err == JET_errSuccess) pJetCloseTable( ses1, tbl1 );

    err = pJetCloseDatabase( ses1, db1, 0 );
    ok( err == JET_errSuccess, "CloseDatabase ses1 got %d\n", (int)err );
    pJetDetachDatabaseW( ses1, db_path );
    pJetEndSession( ses1, 0 );
    pJetTerm( inst );
    DeleteFileW( db_path );
}

START_TEST(esent)
{
    if (!init_procs())
    {
        skip( "esent.dll procs unavailable\n" );
        return;
    }
    test_lifecycle();
    test_schema_and_rollback();
    test_cursor_seek_range_and_lv();
    test_temp_table_refcount();
    test_multi_session_db_open_ref();
}
