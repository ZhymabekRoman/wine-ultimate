/*
 * WinRT Windows.Storage.Pickers Picker Objects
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

#include "pickers_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(storage);

/* =========================================================================
 * FileOpenPicker
 * ========================================================================= */

static void WINAPI file_open_picker_destroy( struct winrt_obj *obj )
{
    struct file_open_picker *impl = CONTAINING_RECORD( obj, struct file_open_picker, core );
    WindowsDeleteString( impl->settings_id );
    WindowsDeleteString( impl->commit_button_text );
    if (impl->filters) __FIVector_1_HSTRING_Release( &impl->filters->__FIVector_1_HSTRING_iface );
    free( impl );
}
static const struct winrt_flat_face_entry file_open_picker_faces[] =
{
    { &IID_IFileOpenPicker, offsetof( struct file_open_picker, IFileOpenPicker_iface ) },
    { &IID_IInitializeWithWindow_local, offsetof( struct file_open_picker, IInitializeWithWindow_iface ) },
};
static const GUID *const file_open_picker_reject_iids[] = { &IID_IReferenceTracker_wine };
const struct winrt_type file_open_picker_type =
{
    "Windows.Storage.Pickers.FileOpenPicker",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, file_open_picker_destroy,
    file_open_picker_reject_iids, ARRAY_SIZE( file_open_picker_reject_iids ),
    file_open_picker_faces, ARRAY_SIZE( file_open_picker_faces ),
};

static inline struct file_open_picker *impl_from_IFileOpenPicker( IFileOpenPicker *iface )
{
    return CONTAINING_RECORD( iface, struct file_open_picker, IFileOpenPicker_iface );
}

static inline struct file_open_picker *impl_from_open_init_window( IInitializeWithWindowLocal *iface )
{
    return CONTAINING_RECORD( iface, struct file_open_picker, IInitializeWithWindow_iface );
}

static HRESULT WINAPI file_open_picker_QueryInterface( IFileOpenPicker *iface, REFIID iid, void **out )
{
    struct file_open_picker *impl = impl_from_IFileOpenPicker( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI file_open_picker_AddRef( IFileOpenPicker *iface )
{
    return winrt_obj_addref( &impl_from_IFileOpenPicker( iface )->core );
}

static ULONG WINAPI file_open_picker_Release( IFileOpenPicker *iface )
{
    return winrt_obj_release( &impl_from_IFileOpenPicker( iface )->core );
}

static HRESULT WINAPI file_open_picker_GetIids( IFileOpenPicker *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &file_open_picker_type, count, iids );
}

static HRESULT WINAPI file_open_picker_GetRuntimeClassName( IFileOpenPicker *iface, HSTRING *name )
{
    if (!name) return E_POINTER;
    return WindowsCreateString( RuntimeClass_Windows_Storage_Pickers_FileOpenPicker,
                                ARRAY_SIZE(RuntimeClass_Windows_Storage_Pickers_FileOpenPicker) - 1, name );
}

static HRESULT WINAPI file_open_picker_GetTrustLevel( IFileOpenPicker *iface, TrustLevel *level )
{
    if (!level) return E_POINTER;
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI file_open_picker_get_ViewMode( IFileOpenPicker *iface, PickerViewMode *value )
{
    if (!value) return E_POINTER;
    *value = impl_from_IFileOpenPicker( iface )->view_mode;
    return S_OK;
}

static HRESULT WINAPI file_open_picker_put_ViewMode( IFileOpenPicker *iface, PickerViewMode value )
{
    impl_from_IFileOpenPicker( iface )->view_mode = value;
    return S_OK;
}

static HRESULT WINAPI file_open_picker_get_SettingsIdentifier( IFileOpenPicker *iface, HSTRING *value )
{
    return duplicate_hstring_out( impl_from_IFileOpenPicker( iface )->settings_id, value );
}

static HRESULT WINAPI file_open_picker_put_SettingsIdentifier( IFileOpenPicker *iface, HSTRING value )
{
    return replace_hstring( &impl_from_IFileOpenPicker( iface )->settings_id, value );
}

static HRESULT WINAPI file_open_picker_get_SuggestedStartLocation( IFileOpenPicker *iface, PickerLocationId *value )
{
    if (!value) return E_POINTER;
    *value = impl_from_IFileOpenPicker( iface )->start_location;
    return S_OK;
}

static HRESULT WINAPI file_open_picker_put_SuggestedStartLocation( IFileOpenPicker *iface, PickerLocationId value )
{
    impl_from_IFileOpenPicker( iface )->start_location = value;
    return S_OK;
}

static HRESULT WINAPI file_open_picker_get_CommitButtonText( IFileOpenPicker *iface, HSTRING *value )
{
    return duplicate_hstring_out( impl_from_IFileOpenPicker( iface )->commit_button_text, value );
}

static HRESULT WINAPI file_open_picker_put_CommitButtonText( IFileOpenPicker *iface, HSTRING value )
{
    return replace_hstring( &impl_from_IFileOpenPicker( iface )->commit_button_text, value );
}

static HRESULT WINAPI file_open_picker_get_FileTypeFilter( IFileOpenPicker *iface, __FIVector_1_HSTRING **value )
{
    struct file_open_picker *impl = impl_from_IFileOpenPicker( iface );
    if (!value) return E_POINTER;
    *value = &impl->filters->__FIVector_1_HSTRING_iface;
    __FIVector_1_HSTRING_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI file_open_picker_PickSingleFileAsync( IFileOpenPicker *iface, IAsyncOperation_StorageFile **operation )
{
    struct file_open_picker *impl = impl_from_IFileOpenPicker( iface );
    struct picker_task *task;
    HRESULT hr;

    TRACE( "iface %p, operation %p.\n", iface, operation );
    if (!operation) return E_POINTER;
    *operation = NULL;

    if (!(task = calloc( 1, sizeof(*task) ))) return E_OUTOFMEMORY;
    task->kind = PICKER_TASK_OPEN_SINGLE;
    task->owner = impl->owner;
    task->start_location = impl->start_location;
    task->title = duplicate_hstring( impl->commit_button_text );
    task->portal_filters = build_portal_filters_from_vector( impl->filters );
    task->win32_filter = build_win32_filter_from_vector( impl->filters );

    hr = picker_task_start( &IID_IAsyncOperation_StorageFile,
                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFile>",
                            task, (void **)operation );
    return hr;
}

static HRESULT WINAPI file_open_picker_PickMultipleFilesAsync( IFileOpenPicker *iface,
                                                               IAsyncOperation_IVectorView_StorageFile **operation )
{
    struct file_open_picker *impl = impl_from_IFileOpenPicker( iface );
    struct picker_task *task;
    HRESULT hr;

    TRACE( "iface %p, operation %p.\n", iface, operation );
    if (!operation) return E_POINTER;
    *operation = NULL;

    if (!(task = calloc( 1, sizeof(*task) ))) return E_OUTOFMEMORY;
    task->kind = PICKER_TASK_OPEN_MULTIPLE;
    task->owner = impl->owner;
    task->start_location = impl->start_location;
    task->title = duplicate_hstring( impl->commit_button_text );
    task->portal_filters = build_portal_filters_from_vector( impl->filters );
    task->win32_filter = build_win32_filter_from_vector( impl->filters );

    hr = picker_task_start( &IID_IAsyncOperation_IVectorView_StorageFile,
                            L"Windows.Foundation.IAsyncOperation`1<Windows.Foundation.Collections.IVectorView`1<Windows.Storage.StorageFile>>",
                            task, (void **)operation );
    return hr;
}

const struct IFileOpenPickerVtbl file_open_picker_vtbl =
{
    file_open_picker_QueryInterface,
    file_open_picker_AddRef,
    file_open_picker_Release,
    file_open_picker_GetIids,
    file_open_picker_GetRuntimeClassName,
    file_open_picker_GetTrustLevel,
    file_open_picker_get_ViewMode,
    file_open_picker_put_ViewMode,
    file_open_picker_get_SettingsIdentifier,
    file_open_picker_put_SettingsIdentifier,
    file_open_picker_get_SuggestedStartLocation,
    file_open_picker_put_SuggestedStartLocation,
    file_open_picker_get_CommitButtonText,
    file_open_picker_put_CommitButtonText,
    file_open_picker_get_FileTypeFilter,
    file_open_picker_PickSingleFileAsync,
    file_open_picker_PickMultipleFilesAsync,
};

static HRESULT WINAPI open_init_window_QueryInterface( IInitializeWithWindowLocal *iface, REFIID iid, void **out )
{
    return file_open_picker_QueryInterface( &impl_from_open_init_window( iface )->IFileOpenPicker_iface, iid, out );
}
static ULONG WINAPI open_init_window_AddRef( IInitializeWithWindowLocal *iface )
{
    return file_open_picker_AddRef( &impl_from_open_init_window( iface )->IFileOpenPicker_iface );
}
static ULONG WINAPI open_init_window_Release( IInitializeWithWindowLocal *iface )
{
    return file_open_picker_Release( &impl_from_open_init_window( iface )->IFileOpenPicker_iface );
}
static HRESULT WINAPI open_init_window_Initialize( IInitializeWithWindowLocal *iface, HWND hwnd )
{
    impl_from_open_init_window( iface )->owner = hwnd;
    return S_OK;
}

const IInitializeWithWindowLocalVtbl open_init_window_vtbl =
{
    open_init_window_QueryInterface,
    open_init_window_AddRef,
    open_init_window_Release,
    open_init_window_Initialize,
};

/* =========================================================================
 * FileSavePicker
 * ========================================================================= */

static void WINAPI file_save_picker_destroy( struct winrt_obj *obj )
{
    struct file_save_picker *impl = CONTAINING_RECORD( obj, struct file_save_picker, core );
    WindowsDeleteString( impl->settings_id );
    WindowsDeleteString( impl->commit_button_text );
    WindowsDeleteString( impl->default_ext );
    WindowsDeleteString( impl->suggested_name );
    if (impl->suggested_file) IStorageFile_Release( impl->suggested_file );
    if (impl->choices) __FIMap_2_HSTRING___FIVector_1_HSTRING_Release( &impl->choices->__FIMap_2_HSTRING___FIVector_1_HSTRING_iface );
    free( impl );
}
static const struct winrt_flat_face_entry file_save_picker_faces[] =
{
    { &IID_IFileSavePicker, offsetof( struct file_save_picker, IFileSavePicker_iface ) },
    { &IID_IInitializeWithWindow_local, offsetof( struct file_save_picker, IInitializeWithWindow_iface ) },
};
static const GUID *const file_save_picker_reject_iids[] = { &IID_IReferenceTracker_wine };
const struct winrt_type file_save_picker_type =
{
    "Windows.Storage.Pickers.FileSavePicker",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, file_save_picker_destroy,
    file_save_picker_reject_iids, ARRAY_SIZE( file_save_picker_reject_iids ),
    file_save_picker_faces, ARRAY_SIZE( file_save_picker_faces ),
};

static inline struct file_save_picker *impl_from_IFileSavePicker( IFileSavePicker *iface )
{
    return CONTAINING_RECORD( iface, struct file_save_picker, IFileSavePicker_iface );
}

static inline struct file_save_picker *impl_from_save_init_window( IInitializeWithWindowLocal *iface )
{
    return CONTAINING_RECORD( iface, struct file_save_picker, IInitializeWithWindow_iface );
}

static HRESULT WINAPI file_save_picker_QueryInterface( IFileSavePicker *iface, REFIID iid, void **out )
{
    struct file_save_picker *impl = impl_from_IFileSavePicker( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI file_save_picker_AddRef( IFileSavePicker *iface )
{
    return winrt_obj_addref( &impl_from_IFileSavePicker( iface )->core );
}

static ULONG WINAPI file_save_picker_Release( IFileSavePicker *iface )
{
    return winrt_obj_release( &impl_from_IFileSavePicker( iface )->core );
}

static HRESULT WINAPI file_save_picker_GetIids( IFileSavePicker *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &file_save_picker_type, count, iids );
}

static HRESULT WINAPI file_save_picker_GetRuntimeClassName( IFileSavePicker *iface, HSTRING *name )
{
    if (!name) return E_POINTER;
    return WindowsCreateString( RuntimeClass_Windows_Storage_Pickers_FileSavePicker,
                                ARRAY_SIZE(RuntimeClass_Windows_Storage_Pickers_FileSavePicker) - 1, name );
}

static HRESULT WINAPI file_save_picker_GetTrustLevel( IFileSavePicker *iface, TrustLevel *level )
{
    if (!level) return E_POINTER;
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI file_save_picker_get_SettingsIdentifier( IFileSavePicker *iface, HSTRING *value )
{
    return duplicate_hstring_out( impl_from_IFileSavePicker( iface )->settings_id, value );
}

static HRESULT WINAPI file_save_picker_put_SettingsIdentifier( IFileSavePicker *iface, HSTRING value )
{
    return replace_hstring( &impl_from_IFileSavePicker( iface )->settings_id, value );
}

static HRESULT WINAPI file_save_picker_get_SuggestedStartLocation( IFileSavePicker *iface, PickerLocationId *value )
{
    if (!value) return E_POINTER;
    *value = impl_from_IFileSavePicker( iface )->start_location;
    return S_OK;
}

static HRESULT WINAPI file_save_picker_put_SuggestedStartLocation( IFileSavePicker *iface, PickerLocationId value )
{
    impl_from_IFileSavePicker( iface )->start_location = value;
    return S_OK;
}

static HRESULT WINAPI file_save_picker_get_CommitButtonText( IFileSavePicker *iface, HSTRING *value )
{
    return duplicate_hstring_out( impl_from_IFileSavePicker( iface )->commit_button_text, value );
}

static HRESULT WINAPI file_save_picker_put_CommitButtonText( IFileSavePicker *iface, HSTRING value )
{
    return replace_hstring( &impl_from_IFileSavePicker( iface )->commit_button_text, value );
}

static HRESULT WINAPI file_save_picker_get_FileTypeChoices( IFileSavePicker *iface,
                                                            __FIMap_2_HSTRING___FIVector_1_HSTRING **value )
{
    struct file_save_picker *impl = impl_from_IFileSavePicker( iface );
    if (!value) return E_POINTER;
    *value = &impl->choices->__FIMap_2_HSTRING___FIVector_1_HSTRING_iface;
    __FIMap_2_HSTRING___FIVector_1_HSTRING_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI file_save_picker_get_DefaultFileExtension( IFileSavePicker *iface, HSTRING *value )
{
    return duplicate_hstring_out( impl_from_IFileSavePicker( iface )->default_ext, value );
}

static HRESULT WINAPI file_save_picker_put_DefaultFileExtension( IFileSavePicker *iface, HSTRING value )
{
    return replace_hstring( &impl_from_IFileSavePicker( iface )->default_ext, value );
}

static HRESULT WINAPI file_save_picker_get_SuggestedSaveFile( IFileSavePicker *iface, IStorageFile **value )
{
    struct file_save_picker *impl = impl_from_IFileSavePicker( iface );
    if (!value) return E_POINTER;
    *value = impl->suggested_file;
    if (*value) IStorageFile_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI file_save_picker_put_SuggestedSaveFile( IFileSavePicker *iface, IStorageFile *value )
{
    struct file_save_picker *impl = impl_from_IFileSavePicker( iface );
    if (value) IStorageFile_AddRef( value );
    if (impl->suggested_file) IStorageFile_Release( impl->suggested_file );
    impl->suggested_file = value;
    return S_OK;
}

static HRESULT WINAPI file_save_picker_get_SuggestedFileName( IFileSavePicker *iface, HSTRING *value )
{
    return duplicate_hstring_out( impl_from_IFileSavePicker( iface )->suggested_name, value );
}

static HRESULT WINAPI file_save_picker_put_SuggestedFileName( IFileSavePicker *iface, HSTRING value )
{
    return replace_hstring( &impl_from_IFileSavePicker( iface )->suggested_name, value );
}

static HRESULT WINAPI file_save_picker_PickSaveFileAsync( IFileSavePicker *iface, IAsyncOperation_StorageFile **operation )
{
    struct file_save_picker *impl = impl_from_IFileSavePicker( iface );
    struct picker_task *task;
    HRESULT hr;

    TRACE( "iface %p, operation %p.\n", iface, operation );
    if (!operation) return E_POINTER;
    *operation = NULL;

    if (!(task = calloc( 1, sizeof(*task) ))) return E_OUTOFMEMORY;
    task->kind = PICKER_TASK_SAVE;
    task->owner = impl->owner;
    task->start_location = impl->start_location;
    task->title = duplicate_hstring( impl->commit_button_text );
    task->suggested_name = duplicate_hstring( impl->suggested_name );
    task->default_ext = duplicate_hstring( impl->default_ext );
    task->portal_filters = build_portal_filters_from_map( impl->choices );
    task->win32_filter = build_win32_filter_from_map_wide( impl->choices );

    hr = picker_task_start( &IID_IAsyncOperation_StorageFile,
                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFile>",
                            task, (void **)operation );
    return hr;
}

const struct IFileSavePickerVtbl file_save_picker_vtbl =
{
    file_save_picker_QueryInterface,
    file_save_picker_AddRef,
    file_save_picker_Release,
    file_save_picker_GetIids,
    file_save_picker_GetRuntimeClassName,
    file_save_picker_GetTrustLevel,
    file_save_picker_get_SettingsIdentifier,
    file_save_picker_put_SettingsIdentifier,
    file_save_picker_get_SuggestedStartLocation,
    file_save_picker_put_SuggestedStartLocation,
    file_save_picker_get_CommitButtonText,
    file_save_picker_put_CommitButtonText,
    file_save_picker_get_FileTypeChoices,
    file_save_picker_get_DefaultFileExtension,
    file_save_picker_put_DefaultFileExtension,
    file_save_picker_get_SuggestedSaveFile,
    file_save_picker_put_SuggestedSaveFile,
    file_save_picker_get_SuggestedFileName,
    file_save_picker_put_SuggestedFileName,
    file_save_picker_PickSaveFileAsync,
};

static HRESULT WINAPI save_init_window_QueryInterface( IInitializeWithWindowLocal *iface, REFIID iid, void **out )
{
    return file_save_picker_QueryInterface( &impl_from_save_init_window( iface )->IFileSavePicker_iface, iid, out );
}
static ULONG WINAPI save_init_window_AddRef( IInitializeWithWindowLocal *iface )
{
    return file_save_picker_AddRef( &impl_from_save_init_window( iface )->IFileSavePicker_iface );
}
static ULONG WINAPI save_init_window_Release( IInitializeWithWindowLocal *iface )
{
    return file_save_picker_Release( &impl_from_save_init_window( iface )->IFileSavePicker_iface );
}
static HRESULT WINAPI save_init_window_Initialize( IInitializeWithWindowLocal *iface, HWND hwnd )
{
    impl_from_save_init_window( iface )->owner = hwnd;
    return S_OK;
}

const IInitializeWithWindowLocalVtbl save_init_window_vtbl =
{
    save_init_window_QueryInterface,
    save_init_window_AddRef,
    save_init_window_Release,
    save_init_window_Initialize,
};

/* =========================================================================
 * FolderPicker
 * ========================================================================= */

static void WINAPI folder_picker_destroy( struct winrt_obj *obj )
{
    struct folder_picker *impl = CONTAINING_RECORD( obj, struct folder_picker, core );
    WindowsDeleteString( impl->settings_id );
    WindowsDeleteString( impl->commit_button_text );
    if (impl->filters) __FIVector_1_HSTRING_Release( &impl->filters->__FIVector_1_HSTRING_iface );
    free( impl );
}
static const struct winrt_flat_face_entry folder_picker_faces[] =
{
    { &IID_IFolderPicker, offsetof( struct folder_picker, IFolderPicker_iface ) },
    { &IID_IInitializeWithWindow_local, offsetof( struct folder_picker, IInitializeWithWindow_iface ) },
};
static const GUID *const folder_picker_reject_iids[] = { &IID_IReferenceTracker_wine };
const struct winrt_type folder_picker_type =
{
    "Windows.Storage.Pickers.FolderPicker",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, folder_picker_destroy,
    folder_picker_reject_iids, ARRAY_SIZE( folder_picker_reject_iids ),
    folder_picker_faces, ARRAY_SIZE( folder_picker_faces ),
};

static inline struct folder_picker *impl_from_IFolderPicker( IFolderPicker *iface )
{
    return CONTAINING_RECORD( iface, struct folder_picker, IFolderPicker_iface );
}

static inline struct folder_picker *impl_from_folder_init_window( IInitializeWithWindowLocal *iface )
{
    return CONTAINING_RECORD( iface, struct folder_picker, IInitializeWithWindow_iface );
}

static HRESULT WINAPI folder_picker_QueryInterface( IFolderPicker *iface, REFIID iid, void **out )
{
    struct folder_picker *impl = impl_from_IFolderPicker( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI folder_picker_AddRef( IFolderPicker *iface )
{
    return winrt_obj_addref( &impl_from_IFolderPicker( iface )->core );
}

static ULONG WINAPI folder_picker_Release( IFolderPicker *iface )
{
    return winrt_obj_release( &impl_from_IFolderPicker( iface )->core );
}

static HRESULT WINAPI folder_picker_GetIids( IFolderPicker *iface, ULONG *count, IID **iids )
{
    return winrt_obj_get_iids( &folder_picker_type, count, iids );
}

static HRESULT WINAPI folder_picker_GetRuntimeClassName( IFolderPicker *iface, HSTRING *name )
{
    if (!name) return E_POINTER;
    return WindowsCreateString( RuntimeClass_Windows_Storage_Pickers_FolderPicker,
                                ARRAY_SIZE(RuntimeClass_Windows_Storage_Pickers_FolderPicker) - 1, name );
}

static HRESULT WINAPI folder_picker_GetTrustLevel( IFolderPicker *iface, TrustLevel *level )
{
    if (!level) return E_POINTER;
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI folder_picker_get_ViewMode( IFolderPicker *iface, PickerViewMode *value )
{
    if (!value) return E_POINTER;
    *value = impl_from_IFolderPicker( iface )->view_mode;
    return S_OK;
}

static HRESULT WINAPI folder_picker_put_ViewMode( IFolderPicker *iface, PickerViewMode value )
{
    impl_from_IFolderPicker( iface )->view_mode = value;
    return S_OK;
}

static HRESULT WINAPI folder_picker_get_SettingsIdentifier( IFolderPicker *iface, HSTRING *value )
{
    return duplicate_hstring_out( impl_from_IFolderPicker( iface )->settings_id, value );
}

static HRESULT WINAPI folder_picker_put_SettingsIdentifier( IFolderPicker *iface, HSTRING value )
{
    return replace_hstring( &impl_from_IFolderPicker( iface )->settings_id, value );
}

static HRESULT WINAPI folder_picker_get_SuggestedStartLocation( IFolderPicker *iface, PickerLocationId *value )
{
    if (!value) return E_POINTER;
    *value = impl_from_IFolderPicker( iface )->start_location;
    return S_OK;
}

static HRESULT WINAPI folder_picker_put_SuggestedStartLocation( IFolderPicker *iface, PickerLocationId value )
{
    impl_from_IFolderPicker( iface )->start_location = value;
    return S_OK;
}

static HRESULT WINAPI folder_picker_get_CommitButtonText( IFolderPicker *iface, HSTRING *value )
{
    return duplicate_hstring_out( impl_from_IFolderPicker( iface )->commit_button_text, value );
}

static HRESULT WINAPI folder_picker_put_CommitButtonText( IFolderPicker *iface, HSTRING value )
{
    return replace_hstring( &impl_from_IFolderPicker( iface )->commit_button_text, value );
}

static HRESULT WINAPI folder_picker_get_FileTypeFilter( IFolderPicker *iface, __FIVector_1_HSTRING **value )
{
    struct folder_picker *impl = impl_from_IFolderPicker( iface );
    if (!value) return E_POINTER;
    *value = &impl->filters->__FIVector_1_HSTRING_iface;
    __FIVector_1_HSTRING_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI folder_picker_PickSingleFolderAsync( IFolderPicker *iface, IAsyncOperation_StorageFolder **operation )
{
    struct folder_picker *impl = impl_from_IFolderPicker( iface );
    struct picker_task *task;
    HRESULT hr;

    TRACE( "iface %p, operation %p.\n", iface, operation );
    if (!operation) return E_POINTER;
    *operation = NULL;

    if (!(task = calloc( 1, sizeof(*task) ))) return E_OUTOFMEMORY;
    task->kind = PICKER_TASK_FOLDER;
    task->owner = impl->owner;
    task->start_location = impl->start_location;
    task->title = duplicate_hstring( impl->commit_button_text );

    hr = picker_task_start( &IID_IAsyncOperation_StorageFolder,
                            L"Windows.Foundation.IAsyncOperation`1<Windows.Storage.StorageFolder>",
                            task, (void **)operation );
    return hr;
}

const struct IFolderPickerVtbl folder_picker_vtbl =
{
    folder_picker_QueryInterface,
    folder_picker_AddRef,
    folder_picker_Release,
    folder_picker_GetIids,
    folder_picker_GetRuntimeClassName,
    folder_picker_GetTrustLevel,
    folder_picker_get_ViewMode,
    folder_picker_put_ViewMode,
    folder_picker_get_SettingsIdentifier,
    folder_picker_put_SettingsIdentifier,
    folder_picker_get_SuggestedStartLocation,
    folder_picker_put_SuggestedStartLocation,
    folder_picker_get_CommitButtonText,
    folder_picker_put_CommitButtonText,
    folder_picker_get_FileTypeFilter,
    folder_picker_PickSingleFolderAsync,
};

static HRESULT WINAPI folder_init_window_QueryInterface( IInitializeWithWindowLocal *iface, REFIID iid, void **out )
{
    return folder_picker_QueryInterface( &impl_from_folder_init_window( iface )->IFolderPicker_iface, iid, out );
}
static ULONG WINAPI folder_init_window_AddRef( IInitializeWithWindowLocal *iface )
{
    return folder_picker_AddRef( &impl_from_folder_init_window( iface )->IFolderPicker_iface );
}
static ULONG WINAPI folder_init_window_Release( IInitializeWithWindowLocal *iface )
{
    return folder_picker_Release( &impl_from_folder_init_window( iface )->IFolderPicker_iface );
}
static HRESULT WINAPI folder_init_window_Initialize( IInitializeWithWindowLocal *iface, HWND hwnd )
{
    impl_from_folder_init_window( iface )->owner = hwnd;
    return S_OK;
}

const IInitializeWithWindowLocalVtbl folder_init_window_vtbl =
{
    folder_init_window_QueryInterface,
    folder_init_window_AddRef,
    folder_init_window_Release,
    folder_init_window_Initialize,
};
