/*
 * Internal declarations for Extensible Storage Engine (esent.dll)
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

#ifndef __WINE_ESENT_PRIVATE_H
#define __WINE_ESENT_PRIVATE_H

#include <stdarg.h>
#include "windef.h"
#include "winbase.h"

typedef LONG JET_ERR;
typedef ULONG_PTR JET_INSTANCE;
typedef ULONG_PTR JET_SESID;
typedef unsigned long JET_DBID;
typedef ULONG_PTR JET_TABLEID;
typedef unsigned long JET_COLUMNID;
typedef unsigned long JET_COLTYP;
typedef unsigned long JET_GRBIT;

typedef struct
{
    unsigned long cbStruct;
    JET_COLUMNID  columnid;
    JET_COLTYP    coltyp;
    unsigned short wCountry;
    unsigned short langid;
    unsigned short cp;
    unsigned short wCollate;
    unsigned long cbMax;
    JET_GRBIT     grbit;
} JET_COLUMNDEF;

typedef struct
{
    unsigned long cbStruct;
    JET_COLUMNID  columnid;
    JET_COLTYP    coltyp;
    unsigned short wCountry;
    unsigned short langid;
    unsigned short cp;
    unsigned short wCollate;
    unsigned long cbMax;
    JET_GRBIT     grbit;
    WCHAR         szBaseTableName[65];
    WCHAR         szBaseColumnName[65];
} JET_COLUMNBASE_W;

typedef struct
{
    unsigned long cbStruct;
    unsigned long objtyp;
    double        dtCreate;
    double        dtUpdate;
    JET_GRBIT     grbit;
    unsigned long flags;
    unsigned long cRecord;
    unsigned long cPage;
} JET_OBJECTINFO;

typedef struct
{
    JET_COLUMNID  columnid;
    const void   *pvData;
    unsigned long cbData;
    JET_GRBIT     grbit;
    unsigned long ibLongValue;
    unsigned long itagSequence;
    JET_ERR       err;
} JET_SETCOLUMN;

typedef struct
{
    JET_COLUMNID  columnid;
    void         *pvData;
    unsigned long cbData;
    unsigned long cbActual;
    JET_GRBIT     grbit;
    unsigned long ibLongValue;
    unsigned long itagSequence;
    JET_COLUMNID  columnidNextTagged;
    JET_ERR       err;
} JET_RETRIEVECOLUMN;

typedef struct
{
    unsigned long cbStruct;
    unsigned long ibLongValue;
    unsigned long itagSequence;
    JET_COLUMNID  columnidNextTagged;
} JET_RETINFO;

typedef struct
{
    unsigned long cbStruct;
    unsigned long ibLongValue;
    unsigned long itagSequence;
} JET_SETINFO;

typedef struct
{
    unsigned long cbStruct;
    unsigned long centriesLT;
    unsigned long centriesInRange;
    unsigned long centriesTotal;
} JET_RECPOS;

typedef struct
{
    unsigned long cbStruct;
    JET_TABLEID   tableid;
    unsigned long cRecord;
    JET_COLUMNID  columnidindexname;
    JET_COLUMNID  columnidgrbitIndex;
    JET_COLUMNID  columnidcKey;
    JET_COLUMNID  columnidcEntry;
    JET_COLUMNID  columnidcPage;
    JET_COLUMNID  columnidcColumn;
    JET_COLUMNID  columnidiColumn;
    JET_COLUMNID  columnidcolumnid;
    JET_COLUMNID  columnidcoltyp;
    JET_COLUMNID  columnidCountry;
    JET_COLUMNID  columnidLangid;
    JET_COLUMNID  columnidCp;
    JET_COLUMNID  columnidCollate;
    JET_COLUMNID  columnidgrbitColumn;
    JET_COLUMNID  columnidcolumnname;
    JET_COLUMNID  columnidLCMapFlags;
} JET_INDEXLIST;

typedef struct
{
    unsigned long cbStruct;
    JET_TABLEID   tableid;
    unsigned long cRecord;
    JET_COLUMNID  columnidPresentationOrder;
    JET_COLUMNID  columnidcolumnname;
    JET_COLUMNID  columnidcolumnid;
    JET_COLUMNID  columnidcoltyp;
    JET_COLUMNID  columnidCountry;
    JET_COLUMNID  columnidLangid;
    JET_COLUMNID  columnidCp;
    JET_COLUMNID  columnidCollate;
    JET_COLUMNID  columnidcbMax;
    JET_COLUMNID  columnidgrbit;
    JET_COLUMNID  columnidDefault;
    JET_COLUMNID  columnidBaseTableName;
    JET_COLUMNID  columnidBaseColumnName;
    JET_COLUMNID  columnidDefinitionName;
} JET_COLUMNLIST;

#define JET_errSuccess                0
#define JET_errFeatureNotAvailable    (-1)
#define JET_wrnColumnNull             1004
#define JET_wrnBufferTruncated        1006
#define JET_wrnSeekNotEqual           1039
#define JET_wrnColumnSetNull          1068
#define JET_errInvalidParameter       (-1003)
#define JET_errInvalidDatabaseId      (-1010)
#define JET_errOutOfMemory            (-1011)
#define JET_errNotInitialized         (-1029)
#define JET_errBufferTooSmall         (-1038)
#define JET_errInvalidSesid           (-1104)
#define JET_errInvalidInstance        (-1115)
#define JET_errTableDuplicate         (-1303)
#define JET_errObjectNotFound         (-1305)
#define JET_errInvalidTableId         (-1310)
#define JET_errIndexNotFound          (-1404)
#define JET_errColumnNoChunk          (-1502)
#define JET_errColumnNotFound         (-1507)
#define JET_errNoCurrentIndex         (-1515)
#define JET_errRecordNotFound         (-1601)
#define JET_errNoCurrentRecord        (-1603)
#define JET_errKeyDuplicate           (-1605)
#define JET_errAlreadyPrepared        (-1607)
#define JET_errKeyNotMade             (-1608)
#define JET_errUpdateNotPrepared      (-1609)
#define JET_errFileNotFound           (-1811)

#define JET_bitColumnFixed            0x00000001
#define JET_bitColumnTagged           0x00000002
#define JET_bitColumnNotNULL          0x00000004
#define JET_bitColumnAutoincrement    0x00000010
#define JET_bitColumnMultiValued      0x00000400

#define JET_bitSetAppendLV            0x00000001
#define JET_bitSetOverwriteLV         0x00000004
#define JET_bitSetSizeLV              0x00000008
#define JET_bitSetZeroLength          0x00000020
#define JET_bitSetRevertToDefault     0x00000200

#define JET_bitRetrieveCopy           0x00000001
#define JET_bitRetrieveIgnoreDefault  0x00000020

#define JET_bitIndexUnique            0x00000001
#define JET_bitIndexPrimary           0x00000002
#define JET_bitIndexSortNullsHigh     0x00000400

#define JET_bitNewKey                 0x00000001
#define JET_bitStrLimit               0x00000002
#define JET_bitSubStrLimit            0x00000004
#define JET_bitKeyDataZeroLength      0x00000010
#define JET_bitFullColumnStartLimit   0x00000100
#define JET_bitFullColumnEndLimit     0x00000200
#define JET_bitPartialColumnStartLimit 0x00000400
#define JET_bitPartialColumnEndLimit  0x00000800

#define JET_bitSeekEQ                 0x00000001
#define JET_bitSeekLT                 0x00000002
#define JET_bitSeekLE                 0x00000004
#define JET_bitSeekGE                 0x00000008
#define JET_bitSeekGT                 0x00000010
#define JET_bitSetIndexRange          0x00000020

#define JET_bitRangeInclusive         0x00000001
#define JET_bitRangeUpperLimit        0x00000002
#define JET_bitRangeInstantDuration   0x00000004
#define JET_bitRangeRemove            0x00000008

#define JET_coltypBit                 1
#define JET_coltypUnsignedByte        2
#define JET_coltypShort               3
#define JET_coltypLong                4
#define JET_coltypCurrency            5
#define JET_coltypIEEESingle          6
#define JET_coltypIEEEDouble          7
#define JET_coltypDateTime            8
#define JET_coltypBinary              9
#define JET_coltypText                10
#define JET_coltypLongBinary          11
#define JET_coltypLongText            12
#define JET_coltypUnsignedLong        14
#define JET_coltypLongLong            15
#define JET_coltypGUID                16
#define JET_coltypUnsignedShort       17

#define JET_MAX_KEY_SEGS              12

#define JET_prepInsert                0
#define JET_prepReplace               2
#define JET_prepCancel                3
#define JET_MoveFirst                 ((LONG)0x80000000)
#define JET_MovePrevious              (-1)
#define JET_MoveNext                  1
#define JET_MoveLast                  0x7fffffff

typedef struct
{
    unsigned long cbStruct;
    WCHAR        *szColumnName;
    JET_COLTYP    coltyp;
    unsigned long cbMax;
    JET_GRBIT     grbit;
    void         *pvDefault;
    unsigned long cbDefault;
    unsigned long cp;
    JET_COLUMNID  columnid;
    JET_ERR       err;
} JET_COLUMNCREATE_W;

typedef struct
{
    unsigned long lcid;
    unsigned long dwMapFlags;
} JET_UNICODEINDEX;

typedef struct
{
    unsigned long chLengthMin;
    unsigned long chLengthMax;
    unsigned long chToIndexMax;
    unsigned long cchIncrement;
    unsigned long ichStart;
} JET_TUPLELIMITS;

typedef struct
{
    unsigned long cbStruct;
    WCHAR        *szColumnName;
    JET_GRBIT     grbit;
} JET_CONDITIONALCOLUMN_W;

typedef struct
{
    unsigned long cbStruct;
    WCHAR        *szIndexName;
    WCHAR        *szKey;
    unsigned long cbKey;
    JET_GRBIT     grbit;
    unsigned long ulDensity;
    union {
        unsigned long     lcid;
        JET_UNICODEINDEX *pidxunicode;
    } u1;
    union {
        unsigned long     cbVarSegMac;
        JET_TUPLELIMITS  *ptuplelimits;
    } u2;
    JET_CONDITIONALCOLUMN_W *rgconditionalcolumn;
    unsigned long cConditionalColumn;
    JET_ERR       err;
    unsigned long cbKeyMost;
} JET_INDEXCREATE_W;

typedef struct
{
    unsigned long cbStruct;
    WCHAR        *szIndexName;
    WCHAR        *szKey;
    unsigned long cbKey;
    JET_GRBIT     grbit;
    unsigned long ulDensity;
    union {
        unsigned long     lcid;
        JET_UNICODEINDEX *pidxunicode;
    } u1;
    union {
        unsigned long     cbVarSegMac;
        JET_TUPLELIMITS  *ptuplelimits;
    } u2;
    JET_CONDITIONALCOLUMN_W *rgconditionalcolumn;
    unsigned long cConditionalColumn;
    JET_ERR       err;
    unsigned long cbKeyMost;
    void         *pSpacehints;
} JET_INDEXCREATE3_W;

typedef struct
{
    unsigned long cbStruct;
    WCHAR        *szTableName;
    WCHAR        *szTemplateTableName;
    unsigned long ulPages;
    unsigned long ulDensity;
    JET_COLUMNCREATE_W *rgcolumncreate;
    unsigned long cColumns;
    JET_INDEXCREATE_W  *rgindexcreate;
    unsigned long cIndexes;
    JET_GRBIT     grbit;
    JET_TABLEID   tableid;
    unsigned long cCreated;
} JET_TABLECREATE_W;

typedef struct
{
    unsigned long cbStruct;
    WCHAR        *szTableName;
    WCHAR        *szTemplateTableName;
    unsigned long ulPages;
    unsigned long ulDensity;
    JET_COLUMNCREATE_W *rgcolumncreate;
    unsigned long cColumns;
    JET_INDEXCREATE_W  *rgindexcreate;
    unsigned long cIndexes;
    WCHAR        *szCallback;
    unsigned long cbtyp;
    JET_GRBIT     grbit;
    JET_TABLEID   tableid;
    unsigned long cCreated;
} JET_TABLECREATE2_W;

typedef struct
{
    unsigned long cbStruct;
    WCHAR        *szTableName;
    WCHAR        *szTemplateTableName;
    unsigned long ulPages;
    unsigned long ulDensity;
    JET_COLUMNCREATE_W *rgcolumncreate;
    unsigned long cColumns;
    JET_INDEXCREATE3_W *rgindexcreate;
    unsigned long cIndexes;
    WCHAR        *szCallback;
    unsigned long cbtyp;
    JET_GRBIT     grbit;
    void         *pSeqSpacehints;
    void         *pLVSpacehints;
    unsigned long cbSeparateLV;
    JET_TABLEID   tableid;
    unsigned long cCreated;
} JET_TABLECREATE4_W;

typedef struct
{
    unsigned long        cbStruct;
    const JET_COLUMNDEF *prgcolumndef;
    unsigned long        ccolumn;
    JET_UNICODEINDEX    *pidxunicode;
    JET_GRBIT            grbit;
    JET_COLUMNID        *prgcolumnid;
    unsigned long        cbKeyMost;
    unsigned long        cbVarSegMac;
    JET_TABLEID          tableid;
} JET_OPENTEMPORARYTABLE;

#define JET_MAX_OBJECTS 64
#define JET_MAX_TABLES  64
#define JET_MAX_COLS    64
#define JET_MAX_INDEXES 16
#define JET_MAX_CURSORS 256

struct esent_cell
{
    JET_COLUMNID  colid;
    BYTE         *data;
    unsigned long len;
    BOOL          non_null;
};

struct esent_row
{
    BOOL               used;
    unsigned long      bookmark;
    struct esent_cell  cells[JET_MAX_COLS];
    unsigned long      cell_cnt;
};

struct esent_col
{
    WCHAR          name[65];
    JET_COLUMNID   id;
    JET_COLTYP     coltyp;
    unsigned short cp;
    unsigned long  cbMax;
    JET_GRBIT      grbit;
    BYTE          *def_val;
    unsigned long  def_len;
};

struct esent_key_seg
{
    JET_COLUMNID colid;
    BOOL         desc;
};

struct esent_index
{
    WCHAR                name[65];
    JET_GRBIT            grbit;
    struct esent_key_seg segs[JET_MAX_KEY_SEGS];
    unsigned long        seg_cnt;
};

struct esent_table
{
    BOOL               used;
    WCHAR              name[65];
    struct esent_col   cols[JET_MAX_COLS];
    unsigned long      col_cnt;
    JET_COLUMNID       next_colid;
    struct esent_index indexes[JET_MAX_INDEXES];
    unsigned long      idx_cnt;
    LONG               next_autoinc;
    struct esent_row  *rows;
    unsigned long      row_cnt;
    unsigned long      row_cap;
    unsigned long      next_bookmark;
    unsigned long      cursor_ref;
};

struct esent_search_seg
{
    BYTE         *data;
    unsigned long len;
    BOOL          is_null;
    JET_GRBIT     grbit;
};

struct esent_search_key
{
    struct esent_search_seg segs[JET_MAX_KEY_SEGS];
    unsigned long           seg_cnt;
    BOOL                    valid;
};

struct esent_cursor
{
    BOOL                    used;
    int                     db_idx;
    int                     tbl_idx;
    WCHAR                   cur_index[65];
    int                     cur_row;
    unsigned long           cur_bookmark;
    int                     prep_mode;
    struct esent_row        staging;
    struct esent_search_key key;
    struct esent_search_key range_key;
    BOOL                    range_active;
    BOOL                    range_upper;
    BOOL                    range_inclusive;
    BOOL                    range_instant;
};

struct esent_db
{
    BOOL               used;
    BOOL               attached;
    unsigned long      open_ref;
    WCHAR              path[MAX_PATH];
    struct esent_table tables[JET_MAX_TABLES];
};

extern CRITICAL_SECTION g_esent_cs;
struct esent_table *esent_get_cursor_table( JET_TABLEID tableid, struct esent_cursor **out_cur );
void esent_free_row( struct esent_row *row );
void esent_free_search_key( struct esent_search_key *sk );
JET_ERR WINAPI JetPrepareUpdate( JET_SESID sesid, JET_TABLEID tableid, unsigned long prep );
JET_ERR WINAPI JetSetColumn( JET_SESID sesid, JET_TABLEID tableid, JET_COLUMNID columnid,
                             const void *pv_data, unsigned long cb_data, JET_GRBIT grbit, JET_SETINFO *setinfo );
JET_ERR WINAPI JetUpdate( JET_SESID sesid, JET_TABLEID tableid, void *bookmark,
                          unsigned long cb_bookmark, unsigned long *cb_actual );
JET_ERR WINAPI JetOpenTempTable3( JET_SESID sesid, const JET_COLUMNDEF *columndefs, unsigned long count,
                                  JET_UNICODEINDEX *idx_unicode, JET_GRBIT grbit,
                                  JET_TABLEID *tableid, JET_COLUMNID *columnids );

#endif
