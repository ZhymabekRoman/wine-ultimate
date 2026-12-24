/* WinRT Windows.Storage Implementation
 *
 * Copyright (C) 2025 Mohamad Al-Jaf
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

#include "initguid.h"
#include "private.h"

WINE_DEFAULT_DEBUG_CHANNEL(storage);

BOOL WINAPI DllMain( HINSTANCE instance, DWORD reason, void *reserved )
{
    TRACE( "instance %p, reason %lu, reserved %p.\n", instance, reason, reserved );

    switch (reason)
    {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls( instance );
        catalog_object_init();
        pickers_object_init();
        storage_appdata_object_init();
        storage_file_object_init();
        storage_folder_object_init();
        storage_io_object_init();
        storage_library_object_init();
        storage_search_object_init();
        streams_object_init();
        break;
    }
    return TRUE;
}

HRESULT WINAPI DllGetClassObject( REFCLSID clsid, REFIID riid, void **out )
{
    if (is_windows_storage_catalog_clsid( clsid ))
        return windows_storage_catalog_get_class_object( clsid, riid, out );
    FIXME( "clsid %s, riid %s, out %p stub!\n", debugstr_guid( clsid ), debugstr_guid( riid ), out );
    return CLASS_E_CLASSNOTAVAILABLE;
}

HRESULT WINAPI DllGetActivationFactory( HSTRING classid, IActivationFactory **factory )
{
    const WCHAR *buffer = WindowsGetStringRawBuffer( classid, NULL );

    TRACE( "class %s, factory %p.\n", debugstr_hstring( classid ), factory );

    *factory = NULL;

    if (!wcscmp( buffer, RuntimeClass_Windows_Storage_AppDataPaths ))
        IActivationFactory_QueryInterface( app_data_paths_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_Storage_StorageFile ))
        IActivationFactory_QueryInterface( storage_file_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_Storage_StorageFolder ))
        IActivationFactory_QueryInterface( storage_folder_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, L"Windows.Storage.Search.QueryOptions" ))
        IActivationFactory_QueryInterface( query_options_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, L"Windows.Storage.KnownFolders" ))
        IActivationFactory_QueryInterface( known_folders_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, L"Windows.Storage.StorageLibrary" ))
        IActivationFactory_QueryInterface( storage_library_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_Storage_FileIO ))
        IActivationFactory_QueryInterface( file_io_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_Storage_PathIO ))
        IActivationFactory_QueryInterface( path_io_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_Storage_Streams_Buffer ))
        IActivationFactory_QueryInterface( buffer_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_Storage_Streams_DataReader ))
        IActivationFactory_QueryInterface( data_reader_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_Storage_Streams_DataWriter ))
        IActivationFactory_QueryInterface( data_writer_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_Storage_Streams_InMemoryRandomAccessStream ))
        IActivationFactory_QueryInterface( in_memory_random_access_stream_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_Storage_Streams_RandomAccessStream ))
        IActivationFactory_QueryInterface( random_access_stream_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_Storage_Streams_RandomAccessStreamReference ))
        IActivationFactory_QueryInterface( random_access_stream_reference_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_Storage_Pickers_FileOpenPicker ))
        IActivationFactory_QueryInterface( file_open_picker_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_Storage_Pickers_FileSavePicker ))
        IActivationFactory_QueryInterface( file_save_picker_factory, &IID_IActivationFactory, (void **)factory );
    else if (!wcscmp( buffer, RuntimeClass_Windows_Storage_Pickers_FolderPicker ))
        IActivationFactory_QueryInterface( folder_picker_factory, &IID_IActivationFactory, (void **)factory );

    if (*factory) return S_OK;
    WARN( "class %s not available, returning E_NOINTERFACE.\n", debugstr_hstring( classid ) );
    return E_NOINTERFACE;
}
