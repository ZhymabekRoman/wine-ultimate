/*
 * WinRT Windows.Storage.Pickers Deferred Async Operations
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
#include <wchar.h>

#include "pickers_private.h"
#include "unixlib.h"

#include "objbase.h"

/* =========================================================================
 * Deferred picker async operations
 *
 * Picker dialogs and portals are modal and must not run on the caller's STA
 * thread. Each Pick*Async call snapshots the picker configuration and runs
 * the dialog/portal on a dedicated worker thread, completing a pending
 * IAsyncOperation through the standard Completed/GetResults/Status contract.
 * ========================================================================= */

struct picker_async_op
{
    IInspectable IInspectable_iface;
    IAsyncInfo IAsyncInfo_iface;
    struct winrt_obj core;
    IID iid;
    const WCHAR *class_name;
    CRITICAL_SECTION cs;
    AsyncStatus status;
    HRESULT hr;
    IInspectable *result;
    void *completed_handler;
    BOOL cancel_requested;
    unsigned int id;
};

static inline struct picker_async_op *impl_from_IInspectable_PickerAsync( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct picker_async_op, IInspectable_iface );
}

static inline struct picker_async_op *impl_from_IAsyncInfo_PickerAsync( IAsyncInfo *iface )
{
    return CONTAINING_RECORD( iface, struct picker_async_op, IAsyncInfo_iface );
}

static void WINAPI picker_async_op_destroy( struct winrt_obj *obj )
{
    struct picker_async_op *impl = CONTAINING_RECORD( obj, struct picker_async_op, core );

    if (impl->completed_handler) IUnknown_Release( (IUnknown *)impl->completed_handler );
    if (impl->result) IInspectable_Release( impl->result );
    DeleteCriticalSection( &impl->cs );
    free( impl );
}
static const struct winrt_flat_face_entry picker_async_op_faces[] =
{
    { NULL, offsetof( struct picker_async_op, IInspectable_iface ) },
    { &IID_IAsyncInfo, offsetof( struct picker_async_op, IAsyncInfo_iface ) },
};
static const struct winrt_type picker_async_op_type =
{
    "Windows.Foundation.IAsyncOperation", NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, picker_async_op_destroy, NULL, 0,
    picker_async_op_faces, ARRAY_SIZE( picker_async_op_faces ),
};
static HRESULT WINAPI picker_async_op_dynamic_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct picker_async_op *impl = CONTAINING_RECORD( obj, struct picker_async_op, core );

    if (IsEqualGUID( iid, &impl->iid ))
    {
        *out = &impl->IInspectable_iface;
        winrt_obj_addref( obj );
        return S_OK;
    }
    if (out) *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI picker_async_op_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct picker_async_op *impl = impl_from_IInspectable_PickerAsync( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI picker_async_op_AddRef( IInspectable *iface )
{
    return winrt_obj_addref( &impl_from_IInspectable_PickerAsync( iface )->core );
}

static ULONG WINAPI picker_async_op_Release( IInspectable *iface )
{
    return winrt_obj_release( &impl_from_IInspectable_PickerAsync( iface )->core );
}

static HRESULT WINAPI picker_async_op_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    struct picker_async_op *impl = impl_from_IInspectable_PickerAsync( iface );
    IID *array;

    if (!count || !iids) return E_INVALIDARG;
    if (!(array = CoTaskMemAlloc( 2 * sizeof(*array) ))) return E_OUTOFMEMORY;
    array[0] = impl->iid;
    array[1] = IID_IAsyncInfo;
    *count = 2;
    *iids = array;
    return S_OK;
}

static HRESULT WINAPI picker_async_op_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    struct picker_async_op *impl = impl_from_IInspectable_PickerAsync( iface );
    return WindowsCreateString( impl->class_name, wcslen( impl->class_name ), name );
}

static HRESULT WINAPI picker_async_op_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    if (!level) return E_POINTER;
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI picker_async_op_put_Completed( IInspectable *iface, void *handler )
{
    struct picker_async_op *impl = impl_from_IInspectable_PickerAsync( iface );
    IUnknown *h = (IUnknown *)handler;
    AsyncStatus status;
    BOOL invoke;

    EnterCriticalSection( &impl->cs );
    if (impl->completed_handler)
    {
        IUnknown_Release( (IUnknown *)impl->completed_handler );
        impl->completed_handler = NULL;
    }
    if (h)
    {
        impl->completed_handler = h;
        IUnknown_AddRef( h );
    }
    status = impl->status;
    invoke = h && status != Started;
    if (invoke)
    {
        IUnknown_AddRef( h );
        winrt_obj_addref( &impl->core );
    }
    LeaveCriticalSection( &impl->cs );

    if (invoke)
    {
        IAsyncActionCompletedHandler_Invoke( (IAsyncActionCompletedHandler *)h,
                                             (IAsyncAction *)&impl->IInspectable_iface, status );
        winrt_obj_release( &impl->core );
        IUnknown_Release( h );
    }
    return S_OK;
}

static HRESULT WINAPI picker_async_op_get_Completed( IInspectable *iface, void **handler )
{
    struct picker_async_op *impl = impl_from_IInspectable_PickerAsync( iface );
    if (!handler) return E_POINTER;
    EnterCriticalSection( &impl->cs );
    *handler = impl->completed_handler;
    if (*handler) IUnknown_AddRef( (IUnknown *)*handler );
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT WINAPI picker_async_op_GetResults( IInspectable *iface, IInspectable **results )
{
    struct picker_async_op *impl = impl_from_IInspectable_PickerAsync( iface );
    HRESULT hr;

    if (!results) return E_POINTER;
    *results = NULL;
    EnterCriticalSection( &impl->cs );
    if (impl->status == Started)
    {
        hr = E_PENDING;
    }
    else
    {
        hr = impl->hr;
        if (SUCCEEDED(hr) && impl->result)
        {
            *results = impl->result;
            IInspectable_AddRef( impl->result );
        }
    }
    LeaveCriticalSection( &impl->cs );
    return hr;
}

static const void *picker_async_op_vtbl[] =
{
    picker_async_op_QueryInterface,
    picker_async_op_AddRef,
    picker_async_op_Release,
    picker_async_op_GetIids,
    picker_async_op_GetRuntimeClassName,
    picker_async_op_GetTrustLevel,
    picker_async_op_put_Completed,
    picker_async_op_get_Completed,
    picker_async_op_GetResults,
};

/* IAsyncInfo implementation */
static HRESULT WINAPI picker_async_info_QueryInterface( IAsyncInfo *iface, REFIID iid, void **out )
{
    return picker_async_op_QueryInterface( &impl_from_IAsyncInfo_PickerAsync( iface )->IInspectable_iface,
                                           iid, out );
}
static ULONG WINAPI picker_async_info_AddRef( IAsyncInfo *iface )
{
    return picker_async_op_AddRef( &impl_from_IAsyncInfo_PickerAsync( iface )->IInspectable_iface );
}
static ULONG WINAPI picker_async_info_Release( IAsyncInfo *iface )
{
    return picker_async_op_Release( &impl_from_IAsyncInfo_PickerAsync( iface )->IInspectable_iface );
}
static HRESULT WINAPI picker_async_info_GetIids( IAsyncInfo *iface, ULONG *count, IID **iids )
{
    return picker_async_op_GetIids( &impl_from_IAsyncInfo_PickerAsync( iface )->IInspectable_iface,
                                    count, iids );
}
static HRESULT WINAPI picker_async_info_GetRuntimeClassName( IAsyncInfo *iface, HSTRING *name )
{
    return picker_async_op_GetRuntimeClassName( &impl_from_IAsyncInfo_PickerAsync( iface )->IInspectable_iface,
                                                name );
}
static HRESULT WINAPI picker_async_info_GetTrustLevel( IAsyncInfo *iface, TrustLevel *level )
{
    return picker_async_op_GetTrustLevel( &impl_from_IAsyncInfo_PickerAsync( iface )->IInspectable_iface,
                                          level );
}
static HRESULT WINAPI picker_async_info_get_Id( IAsyncInfo *iface, unsigned int *id )
{
    struct picker_async_op *impl = impl_from_IAsyncInfo_PickerAsync( iface );
    if (!id) return E_POINTER;
    *id = impl->id;
    return S_OK;
}
static HRESULT WINAPI picker_async_info_get_Status( IAsyncInfo *iface, AsyncStatus *status )
{
    struct picker_async_op *impl = impl_from_IAsyncInfo_PickerAsync( iface );
    if (!status) return E_POINTER;
    EnterCriticalSection( &impl->cs );
    *status = impl->status;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}
static HRESULT WINAPI picker_async_info_get_ErrorCode( IAsyncInfo *iface, HRESULT *error_code )
{
    struct picker_async_op *impl = impl_from_IAsyncInfo_PickerAsync( iface );
    if (!error_code) return E_POINTER;
    EnterCriticalSection( &impl->cs );
    *error_code = impl->hr;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}
static HRESULT WINAPI picker_async_info_Cancel( IAsyncInfo *iface )
{
    struct picker_async_op *impl = impl_from_IAsyncInfo_PickerAsync( iface );
    EnterCriticalSection( &impl->cs );
    if (impl->status == Started) impl->cancel_requested = TRUE;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}
static HRESULT WINAPI picker_async_info_Close( IAsyncInfo *iface )
{
    return S_OK;
}

static const struct IAsyncInfoVtbl picker_async_info_vtbl =
{
    picker_async_info_QueryInterface,
    picker_async_info_AddRef,
    picker_async_info_Release,
    picker_async_info_GetIids,
    picker_async_info_GetRuntimeClassName,
    picker_async_info_GetTrustLevel,
    picker_async_info_get_Id,
    picker_async_info_get_Status,
    picker_async_info_get_ErrorCode,
    picker_async_info_Cancel,
    picker_async_info_Close,
};

static unsigned int picker_async_op_next_id( void )
{
    static LONG seq;
    return (unsigned int)InterlockedIncrement( &seq );
}

static HRESULT picker_async_op_create( const GUID *iid, const WCHAR *class_name,
                                       struct picker_async_op **out )
{
    struct picker_async_op *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IInspectable_iface.lpVtbl = (const IInspectableVtbl *)picker_async_op_vtbl;
    impl->IAsyncInfo_iface.lpVtbl = &picker_async_info_vtbl;
    winrt_obj_init_flat( &impl->core, &picker_async_op_type, &impl->IInspectable_iface );
    impl->core.tracker_face = picker_async_op_dynamic_face;
    impl->iid = *iid;
    impl->class_name = class_name;
    impl->status = Started;
    impl->hr = S_OK;
    impl->id = picker_async_op_next_id();
    InitializeCriticalSection( &impl->cs );
    *out = impl;
    return S_OK;
}

static void picker_async_op_complete( struct picker_async_op *op, HRESULT hr,
                                      IInspectable *result )
{
    void *handler = NULL;
    AsyncStatus status;
    BOOL invoke = FALSE;
    BOOL canceled = FALSE;

    EnterCriticalSection( &op->cs );
    if (op->status != Started)
    {
        LeaveCriticalSection( &op->cs );
        if (result) IInspectable_Release( result );
        return;
    }
    if (op->cancel_requested)
    {
        canceled = TRUE;
        hr = HRESULT_FROM_WIN32( ERROR_CANCELLED );
        if (result) IInspectable_Release( result );
        result = NULL;
    }

    op->hr = FAILED(hr) ? hr : S_OK;
    op->result = SUCCEEDED(hr) ? result : NULL;
    if (canceled || hr == HRESULT_FROM_WIN32( ERROR_CANCELLED )) op->status = Canceled;
    else if (FAILED(hr)) op->status = Error;
    else op->status = Completed;

    status = op->status;
    if (op->completed_handler)
    {
        handler = op->completed_handler;
        IUnknown_AddRef( (IUnknown *)handler );
        winrt_obj_addref( &op->core );
        invoke = TRUE;
    }
    LeaveCriticalSection( &op->cs );

    if (invoke)
    {
        IAsyncActionCompletedHandler_Invoke( (IAsyncActionCompletedHandler *)handler,
                                             (IAsyncAction *)&op->IInspectable_iface, status );
        winrt_obj_release( &op->core );
        IUnknown_Release( (IUnknown *)handler );
    }
}

HSTRING duplicate_hstring( HSTRING src )
{
    HSTRING out = NULL;
    if (src && FAILED(WindowsDuplicateString( src, &out ))) return NULL;
    return out;
}

static void picker_task_free( struct picker_task *task )
{
    if (task->title) WindowsDeleteString( task->title );
    if (task->suggested_name) WindowsDeleteString( task->suggested_name );
    if (task->default_ext) WindowsDeleteString( task->default_ext );
    free( task->portal_filters );
    free( task->win32_filter );
    if (task->op) picker_async_op_Release( &task->op->IInspectable_iface );
    free( task );
}

static HRESULT picker_task_run( struct picker_task *task, IInspectable **result )
{
    WCHAR **paths = NULL;
    UINT32 count = 0;
    HRESULT hr = S_OK;

    *result = NULL;

    switch (task->kind)
    {
    case PICKER_TASK_OPEN_SINGLE:
        if (!try_portal_pick( PORTAL_PICKER_OPEN_SINGLE, L"Open File", task->title, NULL,
                              task->start_location, task->portal_filters, &paths, &count ))
            win32_pick_files( task->owner, FALSE, FALSE, task->start_location, NULL, NULL,
                              task->title, task->win32_filter, &paths, &count );
        if (count && paths && paths[0])
        {
            IStorageFile *file = NULL;
            hr = storage_file_create( paths[0], &file );
            *result = (IInspectable *)file;
        }
        free_dos_paths( paths, count );
        break;

    case PICKER_TASK_OPEN_MULTIPLE:
        if (!try_portal_pick( PORTAL_PICKER_OPEN_MULTIPLE, L"Open Files", task->title, NULL,
                              task->start_location, task->portal_filters, &paths, &count ))
            win32_pick_files( task->owner, TRUE, FALSE, task->start_location, NULL, NULL,
                              task->title, task->win32_filter, &paths, &count );
        if (count && paths)
        {
            IStorageFile **files = calloc( count, sizeof(*files) );
            IVectorView_StorageFile *view = NULL;
            UINT32 i, valid = 0;

            if (!files)
            {
                hr = E_OUTOFMEMORY;
                free_dos_paths( paths, count );
                break;
            }
            for (i = 0; i < count; ++i)
            {
                if (paths[i] && SUCCEEDED(storage_file_create( paths[i], &files[valid] )))
                    ++valid;
            }
            hr = file_vector_view_create( files, valid, &view );
            if (SUCCEEDED(hr)) *result = (IInspectable *)view;
        }
        free_dos_paths( paths, count );
        break;

    case PICKER_TASK_SAVE:
        if (!try_portal_pick( PORTAL_PICKER_SAVE, L"Save File", task->title, task->suggested_name,
                              task->start_location, task->portal_filters, &paths, &count ))
            win32_pick_files( task->owner, FALSE, TRUE, task->start_location, task->suggested_name,
                              task->default_ext, task->title, task->win32_filter, &paths, &count );
        if (count && paths && paths[0])
        {
            IStorageFile *file = NULL;
            hr = storage_file_create( paths[0], &file );
            *result = (IInspectable *)file;
        }
        free_dos_paths( paths, count );
        break;

    case PICKER_TASK_FOLDER:
        if (try_portal_pick( PORTAL_PICKER_FOLDER, L"Select Folder", task->title, NULL,
                             task->start_location, NULL, &paths, &count ))
        {
            if (count && paths && paths[0])
            {
                IStorageFolder *folder = NULL;
                hr = storage_folder_create( paths[0], &folder );
                *result = (IInspectable *)folder;
            }
            free_dos_paths( paths, count );
        }
        else
        {
            WCHAR *dir = win32_pick_folder( task->owner );
            if (dir)
            {
                IStorageFolder *folder = NULL;
                hr = storage_folder_create( dir, &folder );
                *result = (IInspectable *)folder;
                free( dir );
            }
        }
        break;
    }
    return hr;
}

static DWORD WINAPI picker_task_thread_proc( LPVOID arg )
{
    struct picker_task *task = arg;
    struct picker_async_op *op = task->op;
    IInspectable *result = NULL;
    HRESULT hr, init_hr;

    init_hr = CoInitializeEx( NULL, COINIT_APARTMENTTHREADED );
    hr = picker_task_run( task, &result );
    if (SUCCEEDED(init_hr)) CoUninitialize();

    picker_async_op_complete( op, hr, result );
    picker_task_free( task );
    return 0;
}

static HRESULT picker_async_op_start( struct picker_task *task )
{
    HANDLE thread;

    picker_async_op_AddRef( &task->op->IInspectable_iface );
    thread = CreateThread( NULL, 0, picker_task_thread_proc, task, 0, NULL );
    if (!thread)
    {
        HRESULT hr = HRESULT_FROM_WIN32( GetLastError() );
        picker_task_free( task );
        return hr;
    }
    CloseHandle( thread );
    return S_OK;
}

HRESULT picker_task_start( const GUID *iid, const WCHAR *class_name,
                           struct picker_task *task, void **operation )
{
    struct picker_async_op *op;
    HRESULT hr;

    if (FAILED(hr = picker_async_op_create( iid, class_name, &op )))
    {
        picker_task_free( task );
        return hr;
    }
    task->op = op;
    if (FAILED(hr = picker_async_op_start( task )))
    {
        /* picker_task_free already dropped the worker reference; release caller ref */
        picker_async_op_Release( &op->IInspectable_iface );
        return hr;
    }
    *operation = &op->IInspectable_iface;
    return S_OK;
}
