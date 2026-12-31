/*
 * WinRT Windows.Storage.Pickers Portal and Win32 Backend
 *
 * Copyright 2026 Wine Project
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
#include <wchar.h>

#include "ntstatus.h"
#include "pickers_private.h"
#include "unixlib.h"
#include "wine/unixlib.h"

#include "commdlg.h"
#include "shlobj.h"
#include "objbase.h"

/* =========================================================================
 * Picker Location + Filter Builders + Portal/Win32 Invocation
 * ========================================================================= */

static WCHAR *resolve_start_location_w( PickerLocationId loc )
{
    const KNOWNFOLDERID *fid = NULL;
    PWSTR path = NULL;
    WCHAR *copy = NULL;

    switch (loc)
    {
    case PickerLocationId_DocumentsLibrary: fid = &kfid_Documents; break;
    case PickerLocationId_Desktop:          fid = &kfid_Desktop; break;
    case PickerLocationId_Downloads:        fid = &kfid_Downloads; break;
    case PickerLocationId_MusicLibrary:     fid = &kfid_Music; break;
    case PickerLocationId_PicturesLibrary:  fid = &kfid_Pictures; break;
    case PickerLocationId_VideosLibrary:    fid = &kfid_Videos; break;
    case PickerLocationId_Objects3D:        fid = &kfid_Objects3D; break;
    default: return NULL;
    }

    if (SUCCEEDED(SHGetKnownFolderPath( fid, 0, NULL, &path )) && path)
    {
        copy = wcsdup( path );
        CoTaskMemFree( path );
    }
    return copy;
}

char *build_portal_filters_from_vector( struct hstring_vector *vec )
{
    size_t cap = 256, pos = 0;
    char *buf;
    UINT32 i;
    static const char label[] = "Files";

    if (!vec || !vec->count) return NULL;
    if (!(buf = malloc( cap ))) return NULL;

    memcpy( buf, label, sizeof(label) );
    pos = sizeof(label);

    EnterCriticalSection( &vec->cs );
    for (i = 0; i < vec->count; ++i)
    {
        char *ext = hstring_to_utf8( vec->items[i] );
        size_t need;
        if (!ext || !*ext) { free( ext ); continue; }

        /* ".png" -> "*.png", "*" -> "*" */
        need = strlen( ext ) + 4;
        if (pos + need + 4 >= cap)
        {
            char *grown;
            cap = (pos + need + 64) * 2;
            grown = realloc( buf, cap );
            if (!grown) { free( ext ); LeaveCriticalSection( &vec->cs ); free( buf ); return NULL; }
            buf = grown;
        }
        if (i > 0 && pos > sizeof(label)) buf[pos++] = ';';
        if (ext[0] == '.') buf[pos++] = '*';
        memcpy( buf + pos, ext, strlen( ext ) );
        pos += strlen( ext );
        free( ext );
    }
    LeaveCriticalSection( &vec->cs );

    if (pos == sizeof(label)) { free( buf ); return NULL; }
    buf[pos++] = '\0';
    buf[pos++] = '\0';
    return buf;
}

char *build_portal_filters_from_map( struct choices_map *map )
{
    size_t cap = 512, pos = 0;
    char *buf;
    UINT32 i;

    if (!map || !map->count) return NULL;
    if (!(buf = malloc( cap ))) return NULL;

    EnterCriticalSection( &map->cs );
    for (i = 0; i < map->count; ++i)
    {
        char *label = hstring_to_utf8( map->entries[i].key );
        __FIVector_1_HSTRING *exts = map->entries[i].value;
        UINT32 count = 0, j;
        size_t l_len;

        if (!label || !*label || !exts) { free( label ); continue; }
        __FIVector_1_HSTRING_get_Size( exts, &count );
        if (!count) { free( label ); continue; }

        l_len = strlen( label ) + 1;
        if (pos + l_len + 64 >= cap)
        {
            char *grown;
            cap = (pos + l_len + 128) * 2;
            grown = realloc( buf, cap );
            if (!grown) { free( label ); LeaveCriticalSection( &map->cs ); free( buf ); return NULL; }
            buf = grown;
        }
        memcpy( buf + pos, label, l_len );
        pos += l_len;
        free( label );

        for (j = 0; j < count; ++j)
        {
            HSTRING h_ext = NULL;
            char *ext;
            size_t need;
            if (FAILED(__FIVector_1_HSTRING_GetAt( exts, j, &h_ext ))) continue;
            ext = hstring_to_utf8( h_ext );
            WindowsDeleteString( h_ext );
            if (!ext || !*ext) { free( ext ); continue; }
            need = strlen( ext ) + 4;
            if (pos + need + 4 >= cap)
            {
                char *grown;
                cap = (pos + need + 64) * 2;
                grown = realloc( buf, cap );
                if (!grown) { free( ext ); LeaveCriticalSection( &map->cs ); free( buf ); return NULL; }
                buf = grown;
            }
            if (j > 0) buf[pos++] = ';';
            if (ext[0] == '.') buf[pos++] = '*';
            memcpy( buf + pos, ext, strlen( ext ) );
            pos += strlen( ext );
            free( ext );
        }
        buf[pos++] = '\0';
    }
    LeaveCriticalSection( &map->cs );

    if (!pos) { free( buf ); return NULL; }
    buf[pos++] = '\0';
    return buf;
}

/* --- wide (UTF-16) builder for OPENFILENAMEW.lpstrFilter --- */

struct wstr
{
    WCHAR *s;
    size_t cap;
    size_t pos;   /* chars used, s[pos] always NUL */
};

static BOOL wstr_append( struct wstr *w, const WCHAR *str, size_t len )
{
    if (w->pos + len + 1 > w->cap)
    {
        size_t cap = (w->pos + len + 1) * 2;
        WCHAR *grown = realloc( w->s, cap * sizeof(*grown) );
        if (!grown) return FALSE;
        w->s = grown;
        w->cap = cap;
    }
    wmemcpy( w->s + w->pos, str, len );
    w->pos += len;
    w->s[w->pos] = 0;
    return TRUE;
}

/* Append one glob pattern (".png" -> "*.png", "*" -> "*"), ';'-separated. */
static BOOL wstr_append_ext( struct wstr *w, const WCHAR *ext, BOOL *first )
{
    if (!ext || !*ext) return TRUE;
    if (!*first && !wstr_append( w, L";", 1 )) return FALSE;
    *first = FALSE;
    if (ext[0] == '*' && !ext[1]) return wstr_append( w, L"*", 1 );
    if (!wstr_append( w, L"*", 1 )) return FALSE;
    if (ext[0] != '.' && !wstr_append( w, L".", 1 )) return FALSE;
    return wstr_append( w, ext, wcslen( ext ) );
}

static const WCHAR win32_all_files_filter[] = L"All Files (*.*)\0*.*\0";

WCHAR *build_win32_filter_from_vector( struct hstring_vector *vec )
{
    struct wstr w = { 0 }, pat = { 0 };
    BOOL first = TRUE;
    UINT32 i;

    if (!vec) return NULL;
    EnterCriticalSection( &vec->cs );
    for (i = 0; i < vec->count; ++i)
    {
        const WCHAR *ext = WindowsGetStringRawBuffer( vec->items[i], NULL );
        wstr_append_ext( &pat, ext, &first );
    }
    LeaveCriticalSection( &vec->cs );

    if (first) { free( pat.s ); return NULL; }  /* empty filter -> default */
    wstr_append( &w, L"Files", 5 );
    wstr_append( &w, pat.s ? pat.s : L"", pat.pos );
    free( pat.s );
    wstr_append( &w, L"All Files (*.*)", 14 );
    wstr_append( &w, L"*.*", 3 );
    return w.s;
}

WCHAR *build_win32_filter_from_map_wide( struct choices_map *map )
{
    struct wstr w = { 0 };
    UINT32 i;

    if (!map) return NULL;
    EnterCriticalSection( &map->cs );
    for (i = 0; i < map->count; ++i)
    {
        const WCHAR *label = WindowsGetStringRawBuffer( map->entries[i].key, NULL );
        __FIVector_1_HSTRING *exts = map->entries[i].value;
        struct wstr pat = { 0 };
        BOOL first = TRUE;
        UINT32 j, count = 0;

        if (!label || !*label || !exts) continue;
        __FIVector_1_HSTRING_get_Size( exts, &count );
        for (j = 0; j < count; ++j)
        {
            HSTRING h = NULL;
            const WCHAR *ext;
            if (FAILED(__FIVector_1_HSTRING_GetAt( exts, j, &h ))) continue;
            ext = WindowsGetStringRawBuffer( h, NULL );
            wstr_append_ext( &pat, ext, &first );
            WindowsDeleteString( h );
        }
        if (!first)
        {
            wstr_append( &w, label, wcslen( label ) );
            wstr_append( &w, pat.s ? pat.s : L"", pat.pos );
        }
        free( pat.s );
    }
    LeaveCriticalSection( &map->cs );

    if (!w.pos) { free( w.s ); return NULL; }
    wstr_append( &w, L"All Files (*.*)", 14 );
    wstr_append( &w, L"*.*", 3 );
    return w.s;
}

BOOL try_portal_pick( int mode, const WCHAR *title_w, HSTRING accept_label_h,
                      HSTRING current_name_h, PickerLocationId start_loc,
                      const char *filters, WCHAR ***out_paths, UINT32 *out_count )
{
    struct portal_pick_params params;
    char out_buf[16384];
    char *accept_utf8 = NULL, *name_utf8 = NULL, *folder_utf8 = NULL, *title_utf8 = NULL;
    WCHAR *start_w = NULL;
    WCHAR env_w[8];
    NTSTATUS status;

    *out_paths = NULL;
    *out_count = 0;

    if (GetEnvironmentVariableW( L"WINE_USE_PORTAL_PICKER", env_w, ARRAY_SIZE(env_w) ) == 1 && env_w[0] == '0')
        return FALSE;

    if (__wine_init_unix_call()) return FALSE;
    if (WINE_UNIX_CALL( unix_portal_is_enabled, NULL ) != STATUS_SUCCESS) return FALSE;

    title_utf8 = wide_to_utf8( title_w );
    accept_utf8 = hstring_to_utf8( accept_label_h );
    name_utf8 = hstring_to_utf8( current_name_h );
    if ((start_w = resolve_start_location_w( start_loc )))
    {
        folder_utf8 = wine_get_unix_file_name( start_w );
        free( start_w );
    }

    memset( &params, 0, sizeof(params) );
    params.mode = mode;
    params.title = title_utf8;
    params.accept_label = accept_utf8;
    params.current_name = name_utf8;
    params.current_folder = folder_utf8;
    params.filters = filters;
    params.out_paths = out_buf;
    params.out_size = sizeof(out_buf);

    status = WINE_UNIX_CALL( unix_portal_pick, &params );

    free( title_utf8 );
    free( accept_utf8 );
    free( name_utf8 );
    if (folder_utf8) HeapFree( GetProcessHeap(), 0, folder_utf8 );

    if (status == STATUS_CANCELLED)
        return TRUE; /* handled by portal, user cancelled */

    if (status != STATUS_SUCCESS || !params.out_count)
        return FALSE; /* fall back to Win32 dialog if portal failed/unavailable */

    {
        WCHAR **dos_paths = calloc( params.out_count, sizeof(*dos_paths) );
        UINT32 n = 0;
        const char *p = out_buf;

        if (!dos_paths) return TRUE;
        while (*p && n < params.out_count)
        {
            WCHAR *dos = wine_get_dos_file_name( p );
            if (dos)
            {
                dos_paths[n++] = wcsdup( dos );
                HeapFree( GetProcessHeap(), 0, dos );
            }
            p += strlen( p ) + 1;
        }
        *out_paths = dos_paths;
        *out_count = n;
    }
    return TRUE;
}

void free_dos_paths( WCHAR **paths, UINT32 count )
{
    UINT32 i;
    if (!paths) return;
    for (i = 0; i < count; ++i) free( paths[i] );
    free( paths );
}

void win32_pick_files( HWND owner, BOOL multi, BOOL save, PickerLocationId start_loc,
                       HSTRING suggested_name, HSTRING def_ext, HSTRING title,
                       const WCHAR *filter, WCHAR ***out_paths, UINT32 *out_count )
{
    WCHAR buf[4096];
    OPENFILENAMEW ofn;
    WCHAR *init_dir = resolve_start_location_w( start_loc );
    BOOL ok;

    *out_paths = NULL;
    *out_count = 0;
    buf[0] = 0;

    if (save && suggested_name)
    {
        const WCHAR *raw = WindowsGetStringRawBuffer( suggested_name, NULL );
        if (raw) lstrcpynW( buf, raw, ARRAY_SIZE(buf) );
    }

    memset( &ofn, 0, sizeof(ofn) );
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter ? filter : win32_all_files_filter;
    if (title)
    {
        const WCHAR *raw = WindowsGetStringRawBuffer( title, NULL );
        if (raw && *raw) ofn.lpstrTitle = (WCHAR *)raw;
    }
    if (save && def_ext)
    {
        const WCHAR *raw = WindowsGetStringRawBuffer( def_ext, NULL );
        if (raw && *raw) ofn.lpstrDefExt = (WCHAR *)(raw[0] == '.' ? raw + 1 : raw);
    }
    ofn.lpstrFile = buf;
    ofn.nMaxFile = ARRAY_SIZE(buf);
    ofn.lpstrInitialDir = init_dir;
    ofn.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
    if (save) ofn.Flags |= OFN_OVERWRITEPROMPT;
    else ofn.Flags |= OFN_FILEMUSTEXIST | (multi ? (OFN_ALLOWMULTISELECT | OFN_EXPLORER) : 0);

    ok = save ? GetSaveFileNameW( &ofn ) : GetOpenFileNameW( &ofn );
    free( init_dir );
    if (!ok) return;

    if (!multi)
    {
        WCHAR **arr = calloc( 1, sizeof(*arr) );
        if (arr) { arr[0] = wcsdup( buf ); *out_paths = arr; *out_count = 1; }
    }
    else
    {
        size_t dir_len = wcslen( buf );
        const WCHAR *p = buf + dir_len + 1;
        if (!*p)
        {
            WCHAR **arr = calloc( 1, sizeof(*arr) );
            if (arr) { arr[0] = wcsdup( buf ); *out_paths = arr; *out_count = 1; }
        }
        else
        {
            UINT32 count = 0, cap = 8;
            WCHAR **arr = calloc( cap, sizeof(*arr) );
            while (*p && arr)
            {
                size_t name_len = wcslen( p );
                WCHAR *full = malloc( (dir_len + 1 + name_len + 1) * sizeof(WCHAR) );
                if (full)
                {
                    swprintf( full, dir_len + 1 + name_len + 1, L"%s\\%s", buf, p );
                    if (count == cap)
                    {
                        WCHAR **tmp;
                        cap *= 2;
                        if (!(tmp = realloc( arr, cap * sizeof(*arr) )))
                        {
                            free( full );
                            free_dos_paths( arr, count );
                            arr = NULL;
                            count = 0;
                            break;
                        }
                        arr = tmp;
                    }
                    arr[count++] = full;
                }
                p += name_len + 1;
            }
            *out_paths = arr;
            *out_count = count;
        }
    }
}

WCHAR *win32_pick_folder( HWND owner )
{
    BROWSEINFOW bi;
    PIDLIST_ABSOLUTE pidl;
    WCHAR path[MAX_PATH];

    memset( &bi, 0, sizeof(bi) );
    bi.hwndOwner = owner;
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    pidl = SHBrowseForFolderW( &bi );
    if (!pidl) return NULL;
    if (SHGetPathFromIDListW( pidl, path ))
    {
        CoTaskMemFree( pidl );
        return wcsdup( path );
    }
    CoTaskMemFree( pidl );
    return NULL;
}
