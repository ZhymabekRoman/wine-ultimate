/*
 * WinRT Windows.Storage.Pickers shared private declarations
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

#ifndef __WINE_WINDOWS_STORAGE_PICKERS_PRIVATE_H
#define __WINE_WINDOWS_STORAGE_PICKERS_PRIVATE_H

#include "private.h"

/* pickers_util.c - known-folder GUIDs */
extern const GUID kfid_Documents;
extern const GUID kfid_Desktop;
extern const GUID kfid_Downloads;
extern const GUID kfid_Music;
extern const GUID kfid_Pictures;
extern const GUID kfid_Videos;
extern const GUID kfid_Objects3D;

/* {3e68d4bd-7135-4d10-8018-9fb6d9f33fa1} */
extern const GUID IID_IInitializeWithWindow_local;

typedef struct IInitializeWithWindowLocal IInitializeWithWindowLocal;
typedef struct IInitializeWithWindowLocalVtbl
{
    HRESULT (WINAPI *QueryInterface)( IInitializeWithWindowLocal *This, REFIID riid, void **ppv );
    ULONG (WINAPI *AddRef)( IInitializeWithWindowLocal *This );
    ULONG (WINAPI *Release)( IInitializeWithWindowLocal *This );
    HRESULT (WINAPI *Initialize)( IInitializeWithWindowLocal *This, HWND hwnd );
} IInitializeWithWindowLocalVtbl;

struct IInitializeWithWindowLocal
{
    const IInitializeWithWindowLocalVtbl *lpVtbl;
};

/* pickers_util.c - UTF helpers */
char *wide_to_utf8( const WCHAR *str );
char *hstring_to_utf8( HSTRING str );
HRESULT duplicate_hstring_out( HSTRING src, HSTRING *out );
HRESULT replace_hstring( HSTRING *dst, HSTRING src );

/* pickers_hstring_vector.c */
struct hstring_vector
{
    __FIVector_1_HSTRING __FIVector_1_HSTRING_iface;
    __FIVectorView_1_HSTRING __FIVectorView_1_HSTRING_iface;
    __FIIterable_1_HSTRING __FIIterable_1_HSTRING_iface;
    struct winrt_obj core;
    CRITICAL_SECTION cs;
    HSTRING *items;
    UINT32 count;
    UINT32 capacity;
};

struct hstring_vector *hstring_vector_create( void );

/* pickers_choices_map.c */
struct choices_entry
{
    HSTRING key;
    __FIVector_1_HSTRING *value;
};

struct choices_map
{
    __FIMap_2_HSTRING___FIVector_1_HSTRING __FIMap_2_HSTRING___FIVector_1_HSTRING_iface;
    __FIMapView_2_HSTRING___FIVector_1_HSTRING __FIMapView_2_HSTRING___FIVector_1_HSTRING_iface;
    __FIIterable_1___FIKeyValuePair_2_HSTRING___FIVector_1_HSTRING __FIIterable_iface;
    struct winrt_obj core;
    CRITICAL_SECTION cs;
    struct choices_entry *entries;
    UINT32 count;
    UINT32 capacity;
};

struct choices_map *choices_map_create( void );

/* pickers_backend.c */
char *build_portal_filters_from_vector( struct hstring_vector *vec );
char *build_portal_filters_from_map( struct choices_map *map );
WCHAR *build_win32_filter_from_vector( struct hstring_vector *vec );
WCHAR *build_win32_filter_from_map_wide( struct choices_map *map );
BOOL try_portal_pick( int mode, const WCHAR *title_w, HSTRING accept_label_h,
                      HSTRING current_name_h, PickerLocationId start_loc,
                      const char *filters, WCHAR ***out_paths, UINT32 *out_count );
void free_dos_paths( WCHAR **paths, UINT32 count );
void win32_pick_files( HWND owner, BOOL multi, BOOL save, PickerLocationId start_loc,
                       HSTRING suggested_name, HSTRING def_ext, HSTRING title,
                       const WCHAR *filter, WCHAR ***out_paths, UINT32 *out_count );
WCHAR *win32_pick_folder( HWND owner );

/* pickers_async.c */
enum picker_task_kind
{
    PICKER_TASK_OPEN_SINGLE,
    PICKER_TASK_OPEN_MULTIPLE,
    PICKER_TASK_SAVE,
    PICKER_TASK_FOLDER,
};

struct picker_async_op;

struct picker_task
{
    struct picker_async_op *op;
    enum picker_task_kind kind;
    HWND owner;
    PickerLocationId start_location;
    HSTRING title;
    HSTRING suggested_name;
    HSTRING default_ext;
    char *portal_filters;
    WCHAR *win32_filter;
};

HSTRING duplicate_hstring( HSTRING src );
HRESULT picker_task_start( const GUID *iid, const WCHAR *class_name,
                           struct picker_task *task, void **operation );

/* pickers_classes.c */
struct file_open_picker
{
    IFileOpenPicker IFileOpenPicker_iface;
    IInitializeWithWindowLocal IInitializeWithWindow_iface;
    struct winrt_obj core;
    HWND owner;
    PickerViewMode view_mode;
    PickerLocationId start_location;
    HSTRING settings_id;
    HSTRING commit_button_text;
    struct hstring_vector *filters;
};

struct file_save_picker
{
    IFileSavePicker IFileSavePicker_iface;
    IInitializeWithWindowLocal IInitializeWithWindow_iface;
    struct winrt_obj core;
    HWND owner;
    PickerLocationId start_location;
    HSTRING settings_id;
    HSTRING commit_button_text;
    HSTRING default_ext;
    HSTRING suggested_name;
    IStorageFile *suggested_file;
    struct choices_map *choices;
};

struct folder_picker
{
    IFolderPicker IFolderPicker_iface;
    IInitializeWithWindowLocal IInitializeWithWindow_iface;
    struct winrt_obj core;
    HWND owner;
    PickerViewMode view_mode;
    PickerLocationId start_location;
    HSTRING settings_id;
    HSTRING commit_button_text;
    struct hstring_vector *filters;
};

extern const struct winrt_type file_open_picker_type;
extern const struct winrt_type file_save_picker_type;
extern const struct winrt_type folder_picker_type;
extern const struct IFileOpenPickerVtbl file_open_picker_vtbl;
extern const struct IFileSavePickerVtbl file_save_picker_vtbl;
extern const struct IFolderPickerVtbl folder_picker_vtbl;
extern const IInitializeWithWindowLocalVtbl open_init_window_vtbl;
extern const IInitializeWithWindowLocalVtbl save_init_window_vtbl;
extern const IInitializeWithWindowLocalVtbl folder_init_window_vtbl;

#endif
