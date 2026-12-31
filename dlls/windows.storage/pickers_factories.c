/*
 * WinRT Windows.Storage.Pickers Activation Factories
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

/* =========================================================================
 * Activation Factories
 * ========================================================================= */

struct picker_factory_obj
{
    IActivationFactory IActivationFactory_iface;
    struct winrt_obj core;
    const WCHAR *class_name;
};

static const struct winrt_flat_face_entry picker_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct picker_factory_obj, IActivationFactory_iface ) },
};
static const GUID *const picker_factory_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type picker_factory_type =
{
    "Windows.Storage.Pickers",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL,
    picker_factory_reject_iids, ARRAY_SIZE( picker_factory_reject_iids ),
    picker_factory_faces, ARRAY_SIZE( picker_factory_faces ),
};

static HRESULT WINAPI picker_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct picker_factory_obj *impl = CONTAINING_RECORD( iface, struct picker_factory_obj, IActivationFactory_iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI picker_factory_AddRef( IActivationFactory *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct picker_factory_obj, IActivationFactory_iface )->core );
}
static ULONG WINAPI picker_factory_Release( IActivationFactory *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct picker_factory_obj, IActivationFactory_iface )->core );
}
static HRESULT WINAPI picker_factory_GetIids( IActivationFactory *iface, ULONG *c, IID **iids )
{
    return winrt_obj_get_iids( &picker_factory_type, c, iids );
}
static HRESULT WINAPI picker_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    struct picker_factory_obj *impl = CONTAINING_RECORD( iface, struct picker_factory_obj, IActivationFactory_iface );
    if (!n) return E_POINTER;
    return WindowsCreateString( impl->class_name, wcslen( impl->class_name ), n );
}
static HRESULT WINAPI picker_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *l )
{
    if (!l) return E_POINTER;
    *l = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI open_picker_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    struct file_open_picker *impl;
    if (!instance) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    if (!(impl->filters = hstring_vector_create())) { free( impl ); return E_OUTOFMEMORY; }
    impl->IFileOpenPicker_iface.lpVtbl = &file_open_picker_vtbl;
    impl->IInitializeWithWindow_iface.lpVtbl = &open_init_window_vtbl;
    winrt_obj_init_flat( &impl->core, &file_open_picker_type, &impl->IFileOpenPicker_iface );
    impl->view_mode = PickerViewMode_List;
    impl->start_location = PickerLocationId_DocumentsLibrary;
    *instance = (IInspectable *)&impl->IFileOpenPicker_iface;
    return S_OK;
}

static HRESULT WINAPI save_picker_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    struct file_save_picker *impl;
    if (!instance) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    if (!(impl->choices = choices_map_create())) { free( impl ); return E_OUTOFMEMORY; }
    impl->IFileSavePicker_iface.lpVtbl = &file_save_picker_vtbl;
    impl->IInitializeWithWindow_iface.lpVtbl = &save_init_window_vtbl;
    winrt_obj_init_flat( &impl->core, &file_save_picker_type, &impl->IFileSavePicker_iface );
    impl->start_location = PickerLocationId_DocumentsLibrary;
    *instance = (IInspectable *)&impl->IFileSavePicker_iface;
    return S_OK;
}

static HRESULT WINAPI folder_picker_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    struct folder_picker *impl;
    if (!instance) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    if (!(impl->filters = hstring_vector_create())) { free( impl ); return E_OUTOFMEMORY; }
    impl->IFolderPicker_iface.lpVtbl = &folder_picker_vtbl;
    impl->IInitializeWithWindow_iface.lpVtbl = &folder_init_window_vtbl;
    winrt_obj_init_flat( &impl->core, &folder_picker_type, &impl->IFolderPicker_iface );
    impl->view_mode = PickerViewMode_List;
    impl->start_location = PickerLocationId_DocumentsLibrary;
    *instance = (IInspectable *)&impl->IFolderPicker_iface;
    return S_OK;
}

static const struct IActivationFactoryVtbl open_picker_factory_vtbl =
{
    picker_factory_QueryInterface,
    picker_factory_AddRef,
    picker_factory_Release,
    picker_factory_GetIids,
    picker_factory_GetRuntimeClassName,
    picker_factory_GetTrustLevel,
    open_picker_factory_ActivateInstance,
};

static const struct IActivationFactoryVtbl save_picker_factory_vtbl =
{
    picker_factory_QueryInterface,
    picker_factory_AddRef,
    picker_factory_Release,
    picker_factory_GetIids,
    picker_factory_GetRuntimeClassName,
    picker_factory_GetTrustLevel,
    save_picker_factory_ActivateInstance,
};

static const struct IActivationFactoryVtbl folder_picker_factory_vtbl =
{
    picker_factory_QueryInterface,
    picker_factory_AddRef,
    picker_factory_Release,
    picker_factory_GetIids,
    picker_factory_GetRuntimeClassName,
    picker_factory_GetTrustLevel,
    folder_picker_factory_ActivateInstance,
};

static struct picker_factory_obj open_picker_factory_obj;
static struct picker_factory_obj save_picker_factory_obj;
static struct picker_factory_obj folder_picker_factory_obj;

IActivationFactory *file_open_picker_factory = &open_picker_factory_obj.IActivationFactory_iface;
IActivationFactory *file_save_picker_factory = &save_picker_factory_obj.IActivationFactory_iface;
IActivationFactory *folder_picker_factory = &folder_picker_factory_obj.IActivationFactory_iface;

void pickers_object_init( void )
{
    open_picker_factory_obj.IActivationFactory_iface.lpVtbl = &open_picker_factory_vtbl;
    open_picker_factory_obj.class_name = RuntimeClass_Windows_Storage_Pickers_FileOpenPicker;
    winrt_obj_init_flat_refs( &open_picker_factory_obj.core, &picker_factory_type,
                              &open_picker_factory_obj.IActivationFactory_iface, 1 );

    save_picker_factory_obj.IActivationFactory_iface.lpVtbl = &save_picker_factory_vtbl;
    save_picker_factory_obj.class_name = RuntimeClass_Windows_Storage_Pickers_FileSavePicker;
    winrt_obj_init_flat_refs( &save_picker_factory_obj.core, &picker_factory_type,
                              &save_picker_factory_obj.IActivationFactory_iface, 1 );

    folder_picker_factory_obj.IActivationFactory_iface.lpVtbl = &folder_picker_factory_vtbl;
    folder_picker_factory_obj.class_name = RuntimeClass_Windows_Storage_Pickers_FolderPicker;
    winrt_obj_init_flat_refs( &folder_picker_factory_obj.core, &picker_factory_type,
                              &folder_picker_factory_obj.IActivationFactory_iface, 1 );
}
