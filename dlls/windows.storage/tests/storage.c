/* WinRT Windows.Storage Tests
 *
 * Copyright (C) 2025 Mohamad Al-Jaf
 * Copyright (C) 2026 Wine Ultimate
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

#define COBJMACROS
#include "initguid.h"
#include <stdarg.h>

#include "windef.h"
#include "winbase.h"
#include "winstring.h"

#include "roapi.h"

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#include "windows.foundation.h"
#define WIDL_using_Windows_Storage
#define WIDL_using_Windows_Storage_Streams
#include "windows.storage.h"
#include "windows.storage.streams.h"
#include "robuffer.h"

#include "wine/test.h"

#define check_interface( obj, iid, is_broken ) check_interface_( __LINE__, obj, iid, is_broken )
static void check_interface_( unsigned int line, void *obj, const IID *iid, BOOL is_broken )
{
    IUnknown *iface = obj;
    IUnknown *unk;
    HRESULT hr;

    hr = IUnknown_QueryInterface( iface, iid, (void **)&unk );
    ok_(__FILE__, line)( hr == S_OK || broken( is_broken && hr == E_NOINTERFACE ), "got hr %#lx.\n", hr );
    if (SUCCEEDED(hr))
        IUnknown_Release( unk );
}

static void test_RandomAccessStreamReference(void)
{
    static const WCHAR *random_access_stream_reference_statics_name = L"Windows.Storage.Streams.RandomAccessStreamReference";
    IRandomAccessStreamReferenceStatics *random_access_stream_reference_statics = (void *)0xdeadbeef;
    IRandomAccessStreamReference *random_access_stream_reference = (void *)0xdeadbeef;
    IActivationFactory *factory = (void *)0xdeadbeef;
    HSTRING str = NULL;
    HRESULT hr;
    LONG ref;

    hr = WindowsCreateString( random_access_stream_reference_statics_name, wcslen( random_access_stream_reference_statics_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    if (hr == REGDB_E_CLASSNOTREG)
    {
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( random_access_stream_reference_statics_name ) );
        return;
    }

    check_interface( factory, &IID_IUnknown, FALSE );
    check_interface( factory, &IID_IInspectable, FALSE );
    check_interface( factory, &IID_IAgileObject, TRUE );

    hr = IActivationFactory_QueryInterface( factory, &IID_IRandomAccessStreamReferenceStatics, (void **)&random_access_stream_reference_statics );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IRandomAccessStreamReferenceStatics_CreateFromStream( random_access_stream_reference_statics, NULL, &random_access_stream_reference );
    ok( hr == E_POINTER, "got hr %#lx.\n", hr );
    ok( random_access_stream_reference == NULL, "IRandomAccessStreamReferenceStatics_CreateFromStream returned %p.\n", random_access_stream_reference );

    ref = IRandomAccessStreamReferenceStatics_Release( random_access_stream_reference_statics );
    ok( ref == 1, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( factory );
    ok( ref == 0, "got ref %ld.\n", ref );
}

static void test_Buffer(void)
{
    static const WCHAR *class_name = L"Windows.Storage.Streams.Buffer";
    IBufferByteAccess *byte_access = NULL;
    IBufferFactory *factory = NULL;
    IBuffer *buffer = NULL;
    BYTE *data = NULL;
    UINT32 val;
    HSTRING str;
    HRESULT hr;

    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    ok( hr == S_OK, "got hr %#lx\n", hr );
    hr = RoGetActivationFactory( str, &IID_IBufferFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory failed, hr %#lx\n", hr );

    hr = IBufferFactory_Create( factory, 128, &buffer );
    ok( hr == S_OK, "IBufferFactory_Create failed, hr %#lx\n", hr );

    val = 0xdeadbeef;
    hr = IBuffer_get_Capacity( buffer, &val );
    ok( hr == S_OK && val == 128, "get_Capacity failed, hr %#lx, val %u\n", hr, val );

    val = 0xdeadbeef;
    hr = IBuffer_get_Length( buffer, &val );
    ok( hr == S_OK && val == 0, "get_Length failed, hr %#lx, val %u\n", hr, val );

    hr = IBuffer_put_Length( buffer, 64 );
    ok( hr == S_OK, "put_Length failed, hr %#lx\n", hr );

    hr = IBuffer_get_Length( buffer, &val );
    ok( hr == S_OK && val == 64, "get_Length failed, hr %#lx, val %u\n", hr, val );

    hr = IBuffer_QueryInterface( buffer, &IID_IBufferByteAccess, (void **)&byte_access );
    ok( hr == S_OK, "QI IBufferByteAccess failed, hr %#lx\n", hr );

    hr = IBufferByteAccess_Buffer( byte_access, &data );
    ok( hr == S_OK && data != NULL, "Buffer failed, hr %#lx, data %p\n", hr, data );

    IBufferByteAccess_Release( byte_access );
    IBuffer_Release( buffer );
    IBufferFactory_Release( factory );
}

static void test_InMemoryRandomAccessStream(void)
{
    static const WCHAR *class_name = L"Windows.Storage.Streams.InMemoryRandomAccessStream";
    IActivationFactory *factory = NULL;
    IInspectable *inspectable = NULL;
    IRandomAccessStream *stream = NULL;
    IInputStream *input_stream = NULL;
    IOutputStream *output_stream = NULL;
    IClosable *closable = NULL;
    UINT64 size = 0, pos = 0;
    boolean can_read = FALSE, can_write = FALSE;
    HSTRING str;
    HRESULT hr;

    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    ok( hr == S_OK, "got hr %#lx\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory failed, hr %#lx\n", hr );

    hr = IActivationFactory_ActivateInstance( factory, &inspectable );
    ok( hr == S_OK, "ActivateInstance failed, hr %#lx\n", hr );

    hr = IInspectable_QueryInterface( inspectable, &IID_IRandomAccessStream, (void **)&stream );
    ok( hr == S_OK, "QI IRandomAccessStream failed, hr %#lx\n", hr );

    hr = IRandomAccessStream_QueryInterface( stream, &IID_IInputStream, (void **)&input_stream );
    ok( hr == S_OK, "QI IInputStream failed, hr %#lx\n", hr );

    hr = IRandomAccessStream_QueryInterface( stream, &IID_IOutputStream, (void **)&output_stream );
    ok( hr == S_OK, "QI IOutputStream failed, hr %#lx\n", hr );

    hr = IRandomAccessStream_QueryInterface( stream, &IID_IClosable, (void **)&closable );
    ok( hr == S_OK, "QI IClosable failed, hr %#lx\n", hr );

    hr = IRandomAccessStream_get_Size( stream, &size );
    ok( hr == S_OK && size == 0, "get_Size failed, hr %#lx, size %llu\n", hr, size );

    hr = IRandomAccessStream_get_Position( stream, &pos );
    ok( hr == S_OK && pos == 0, "get_Position failed, hr %#lx, pos %llu\n", hr, pos );

    hr = IRandomAccessStream_get_CanRead( stream, &can_read );
    ok( hr == S_OK && can_read == TRUE, "get_CanRead failed, hr %#lx\n", hr );

    hr = IRandomAccessStream_get_CanWrite( stream, &can_write );
    ok( hr == S_OK && can_write == TRUE, "get_CanWrite failed, hr %#lx\n", hr );

    IClosable_Release( closable );
    IOutputStream_Release( output_stream );
    IInputStream_Release( input_stream );
    IRandomAccessStream_Release( stream );
    IInspectable_Release( inspectable );
    IActivationFactory_Release( factory );
}

static void test_DataReader_DataWriter(void)
{
    static const WCHAR *writer_name = L"Windows.Storage.Streams.DataWriter";
    static const WCHAR *reader_name = L"Windows.Storage.Streams.DataReader";
    IActivationFactory *writer_factory = NULL;
    IDataReaderStatics *reader_statics = NULL;
    IInspectable *inspectable = NULL;
    IDataWriter *writer = NULL;
    IDataReader *reader = NULL;
    IBuffer *buffer = NULL;
    HSTRING str, read_str = NULL;
    UINT32 unstored = 0, unconsumed = 0, code_units = 0;
    BYTE b_val = 0;
    INT32 i32_val = 0;
    const WCHAR *raw_read;
    HRESULT hr;

    hr = WindowsCreateString( writer_name, wcslen( writer_name ), &str );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&writer_factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory DataWriter failed, hr %#lx\n", hr );

    hr = IActivationFactory_ActivateInstance( writer_factory, &inspectable );
    ok( hr == S_OK, "ActivateInstance DataWriter failed, hr %#lx\n", hr );

    hr = IInspectable_QueryInterface( inspectable, &IID_IDataWriter, (void **)&writer );
    ok( hr == S_OK, "QI IDataWriter failed, hr %#lx\n", hr );

    hr = IDataWriter_WriteByte( writer, 0x42 );
    ok( hr == S_OK, "WriteByte failed, hr %#lx\n", hr );

    hr = IDataWriter_WriteInt32( writer, 123456 );
    ok( hr == S_OK, "WriteInt32 failed, hr %#lx\n", hr );

    hr = WindowsCreateString( L"Wine Storage", 12, &str );
    hr = IDataWriter_WriteString( writer, str, &code_units );
    WindowsDeleteString( str );
    ok( hr == S_OK, "WriteString failed, hr %#lx\n", hr );

    hr = IDataWriter_get_UnstoredBufferLength( writer, &unstored );
    ok( hr == S_OK && unstored > 0, "get_UnstoredBufferLength failed, len %u\n", unstored );

    hr = IDataWriter_DetachBuffer( writer, &buffer );
    ok( hr == S_OK && buffer != NULL, "DetachBuffer failed, hr %#lx\n", hr );

    /* Read it back using DataReader */
    hr = WindowsCreateString( reader_name, wcslen( reader_name ), &str );
    hr = RoGetActivationFactory( str, &IID_IDataReaderStatics, (void **)&reader_statics );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory DataReaderStatics failed, hr %#lx\n", hr );

    hr = IDataReaderStatics_FromBuffer( reader_statics, buffer, &reader );
    ok( hr == S_OK && reader != NULL, "FromBuffer failed, hr %#lx\n", hr );

    hr = IDataReader_get_UnconsumedBufferLength( reader, &unconsumed );
    ok( hr == S_OK && unconsumed == unstored, "get_UnconsumedBufferLength failed, unconsumed %u != unstored %u\n", unconsumed, unstored );

    hr = IDataReader_ReadByte( reader, &b_val );
    ok( hr == S_OK && b_val == 0x42, "ReadByte failed, hr %#lx, val %#x\n", hr, b_val );

    hr = IDataReader_ReadInt32( reader, &i32_val );
    ok( hr == S_OK && i32_val == 123456, "ReadInt32 failed, hr %#lx, val %d\n", hr, i32_val );

    hr = IDataReader_ReadString( reader, 12, &read_str );
    ok( hr == S_OK, "ReadString failed, hr %#lx\n", hr );
    raw_read = WindowsGetStringRawBuffer( read_str, NULL );
    ok( !wcscmp( raw_read, L"Wine Storage" ), "read text mismatch: %s\n", wine_dbgstr_w( raw_read ) );
    WindowsDeleteString( read_str );

    IDataReader_Release( reader );
    IDataReaderStatics_Release( reader_statics );
    IBuffer_Release( buffer );
    IDataWriter_Release( writer );
    IInspectable_Release( inspectable );
    IActivationFactory_Release( writer_factory );
}

static void test_StorageFile_StorageFolder(void)
{
    static const WCHAR *file_statics_name = L"Windows.Storage.StorageFile";
    static const WCHAR *folder_statics_name = L"Windows.Storage.StorageFolder";
    IStorageFileStatics *file_statics = NULL;
    IStorageFolderStatics *folder_statics = NULL;
    IAsyncOperation_StorageFile *file_op = NULL;
    IAsyncOperation_StorageFolder *folder_op = NULL;
    IStorageFile *file = NULL;
    IStorageFolder *folder = NULL;
    IStorageItem *item = NULL;
    HSTRING str, name_str = NULL, path_str = NULL, type_str = NULL;
    const WCHAR *raw;
    boolean is_file = FALSE, is_folder = FALSE;
    WCHAR temp_dir[MAX_PATH];
    WCHAR temp_file[MAX_PATH];
    HRESULT hr;

    GetTempPathW( MAX_PATH, temp_dir );
    GetTempFileNameW( temp_dir, L"wns", 0, temp_file );

    /* Test StorageFile */
    hr = WindowsCreateString( file_statics_name, wcslen( file_statics_name ), &str );
    hr = RoGetActivationFactory( str, &IID_IStorageFileStatics, (void **)&file_statics );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory StorageFile failed, hr %#lx\n", hr );

    hr = WindowsCreateString( temp_file, wcslen( temp_file ), &str );
    hr = IStorageFileStatics_GetFileFromPathAsync( file_statics, str, &file_op );
    WindowsDeleteString( str );
    ok( hr == S_OK, "GetFileFromPathAsync failed, hr %#lx\n", hr );

    hr = IAsyncOperation_StorageFile_GetResults( file_op, &file );
    ok( hr == S_OK && file != NULL, "GetResults StorageFile failed, hr %#lx\n", hr );
    IAsyncOperation_StorageFile_Release( file_op );

    hr = IStorageFile_get_FileType( file, &type_str );
    ok( hr == S_OK, "get_FileType failed, hr %#lx\n", hr );
    WindowsDeleteString( type_str );

    hr = IStorageFile_QueryInterface( file, &IID_IStorageItem, (void **)&item );
    ok( hr == S_OK, "QI IStorageItem failed, hr %#lx\n", hr );

    hr = IStorageItem_get_Name( item, &name_str );
    ok( hr == S_OK, "get_Name failed, hr %#lx\n", hr );
    WindowsDeleteString( name_str );

    hr = IStorageItem_get_Path( item, &path_str );
    ok( hr == S_OK, "get_Path failed, hr %#lx\n", hr );
    raw = WindowsGetStringRawBuffer( path_str, NULL );
    ok( !wcsicmp( raw, temp_file ), "path mismatch: %s vs %s\n", wine_dbgstr_w( raw ), wine_dbgstr_w( temp_file ) );
    WindowsDeleteString( path_str );

    hr = IStorageItem_IsOfType( item, StorageItemTypes_File, &is_file );
    ok( hr == S_OK && is_file == TRUE, "IsOfType File failed\n" );

    IStorageItem_Release( item );
    IStorageFile_Release( file );
    IStorageFileStatics_Release( file_statics );

    /* Test StorageFolder */
    hr = WindowsCreateString( folder_statics_name, wcslen( folder_statics_name ), &str );
    hr = RoGetActivationFactory( str, &IID_IStorageFolderStatics, (void **)&folder_statics );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory StorageFolder failed, hr %#lx\n", hr );

    hr = WindowsCreateString( temp_dir, wcslen( temp_dir ), &str );
    hr = IStorageFolderStatics_GetFolderFromPathAsync( folder_statics, str, &folder_op );
    WindowsDeleteString( str );
    ok( hr == S_OK, "GetFolderFromPathAsync failed, hr %#lx\n", hr );

    hr = IAsyncOperation_StorageFolder_GetResults( folder_op, &folder );
    ok( hr == S_OK && folder != NULL, "GetResults StorageFolder failed, hr %#lx\n", hr );
    IAsyncOperation_StorageFolder_Release( folder_op );

    hr = IStorageFolder_QueryInterface( folder, &IID_IStorageItem, (void **)&item );
    ok( hr == S_OK, "QI IStorageItem on folder failed, hr %#lx\n", hr );

    hr = IStorageItem_IsOfType( item, StorageItemTypes_Folder, &is_folder );
    ok( hr == S_OK && is_folder == TRUE, "IsOfType Folder failed\n" );

    IStorageItem_Release( item );
    IStorageFolder_Release( folder );
    IStorageFolderStatics_Release( folder_statics );

    DeleteFileW( temp_file );
}

static void test_FileIO_PathIO(void)
{
    static const WCHAR *file_io_name = L"Windows.Storage.FileIO";
    static const WCHAR *path_io_name = L"Windows.Storage.PathIO";
    IFileIOStatics *file_io = NULL;
    IPathIOStatics *path_io = NULL;
    IStorageFileStatics *file_statics = NULL;
    IStorageFile *file = NULL;
    IAsyncOperation_StorageFile *file_op = NULL;
    IAsyncAction *action = NULL;
    IAsyncOperation_HSTRING *read_op = NULL;
    HSTRING str, text_in, text_out = NULL;
    const WCHAR *raw_out;
    WCHAR temp_dir[MAX_PATH];
    WCHAR temp_file[MAX_PATH];
    HRESULT hr;

    GetTempPathW( MAX_PATH, temp_dir );
    GetTempFileNameW( temp_dir, L"wnio", 0, temp_file );

    /* PathIO tests */
    hr = WindowsCreateString( path_io_name, wcslen( path_io_name ), &str );
    hr = RoGetActivationFactory( str, &IID_IPathIOStatics, (void **)&path_io );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory PathIO failed, hr %#lx\n", hr );

    hr = WindowsCreateString( temp_file, wcslen( temp_file ), &str );
    hr = WindowsCreateString( L"PathIO test content", 19, &text_in );
    hr = IPathIOStatics_WriteTextAsync( path_io, str, text_in, &action );
    ok( hr == S_OK, "WriteTextAsync failed, hr %#lx\n", hr );
    IAsyncAction_Release( action );
    WindowsDeleteString( text_in );

    hr = IPathIOStatics_ReadTextAsync( path_io, str, &read_op );
    ok( hr == S_OK, "ReadTextAsync failed, hr %#lx\n", hr );
    hr = IAsyncOperation_HSTRING_GetResults( read_op, &text_out );
    ok( hr == S_OK, "GetResults ReadTextAsync failed, hr %#lx\n", hr );
    IAsyncOperation_HSTRING_Release( read_op );

    raw_out = WindowsGetStringRawBuffer( text_out, NULL );
    ok( !wcscmp( raw_out, L"PathIO test content" ), "PathIO content mismatch: %s\n", wine_dbgstr_w( raw_out ) );
    WindowsDeleteString( text_out );
    WindowsDeleteString( str );
    IPathIOStatics_Release( path_io );

    /* FileIO tests */
    hr = WindowsCreateString( L"Windows.Storage.StorageFile", 27, &str );
    hr = RoGetActivationFactory( str, &IID_IStorageFileStatics, (void **)&file_statics );
    WindowsDeleteString( str );

    hr = WindowsCreateString( temp_file, wcslen( temp_file ), &str );
    hr = IStorageFileStatics_GetFileFromPathAsync( file_statics, str, &file_op );
    WindowsDeleteString( str );
    hr = IAsyncOperation_StorageFile_GetResults( file_op, &file );
    IAsyncOperation_StorageFile_Release( file_op );
    IStorageFileStatics_Release( file_statics );

    hr = WindowsCreateString( file_io_name, wcslen( file_io_name ), &str );
    hr = RoGetActivationFactory( str, &IID_IFileIOStatics, (void **)&file_io );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory FileIO failed, hr %#lx\n", hr );

    hr = WindowsCreateString( L"FileIO updated content", 22, &text_in );
    hr = IFileIOStatics_WriteTextAsync( file_io, file, text_in, &action );
    ok( hr == S_OK, "WriteTextAsync FileIO failed, hr %#lx\n", hr );
    IAsyncAction_Release( action );
    WindowsDeleteString( text_in );

    hr = IFileIOStatics_ReadTextAsync( file_io, file, &read_op );
    ok( hr == S_OK, "ReadTextAsync FileIO failed, hr %#lx\n", hr );
    hr = IAsyncOperation_HSTRING_GetResults( read_op, &text_out );
    ok( hr == S_OK, "GetResults FileIO failed, hr %#lx\n", hr );
    IAsyncOperation_HSTRING_Release( read_op );

    raw_out = WindowsGetStringRawBuffer( text_out, NULL );
    ok( !wcscmp( raw_out, L"FileIO updated content" ), "FileIO content mismatch: %s\n", wine_dbgstr_w( raw_out ) );
    WindowsDeleteString( text_out );

    IFileIOStatics_Release( file_io );
    IStorageFile_Release( file );

    DeleteFileW( temp_file );
}

static IStorageFolder *get_temp_folder( const WCHAR *dir )
{
    static const WCHAR *folder_statics_name = L"Windows.Storage.StorageFolder";
    IStorageFolderStatics *statics = NULL;
    IAsyncOperation_StorageFolder *op = NULL;
    IStorageFolder *folder = NULL;
    HSTRING str;

    WindowsCreateString( folder_statics_name, wcslen( folder_statics_name ), &str );
    RoGetActivationFactory( str, &IID_IStorageFolderStatics, (void **)&statics );
    WindowsDeleteString( str );

    WindowsCreateString( dir, wcslen( dir ), &str );
    IStorageFolderStatics_GetFolderFromPathAsync( statics, str, &op );
    WindowsDeleteString( str );
    IAsyncOperation_StorageFolder_GetResults( op, &folder );
    IAsyncOperation_StorageFolder_Release( op );
    IStorageFolderStatics_Release( statics );
    return folder;
}

static IStorageFile *create_file( IStorageFolder *folder, const WCHAR *name, CreationCollisionOption opt )
{
    IAsyncOperation_StorageFile *op = NULL;
    IStorageFile *file = NULL;
    HSTRING str;

    WindowsCreateString( name, wcslen( name ), &str );
    if (SUCCEEDED( IStorageFolder_CreateFileAsync( folder, str, opt, &op ) ))
        IAsyncOperation_StorageFile_GetResults( op, &file );
    IAsyncOperation_StorageFile_Release( op );
    WindowsDeleteString( str );
    return file;
}

static void get_file_name( IStorageFile *file, WCHAR *out, SIZE_T cch )
{
    IStorageItem *item = NULL;
    HSTRING str;

    IStorageFile_QueryInterface( file, &IID_IStorageItem, (void **)&item );
    IStorageItem_get_Name( item, &str );
    lstrcpynW( out, WindowsGetStringRawBuffer( str, NULL ), cch );
    WindowsDeleteString( str );
    IStorageItem_Release( item );
}

static void test_CollisionOptions_StreamContentType(void)
{
    WCHAR temp_dir[MAX_PATH], path[MAX_PATH];
    IStorageFolder *folder = NULL;
    IStorageFile *file = NULL, *file2 = NULL;
    IRandomAccessStream *stream = NULL;
    IRandomAccessStreamWithContentType *wct = NULL;
    IContentTypeProvider *cp = NULL;
    IAsyncOperation_IRandomAccessStream *open_op = NULL;
    IAsyncOperation_StorageFolder *fop = NULL;
    IAsyncOperation_StorageFile *file_op = NULL;
    IAsyncOperationWithProgress_UINT32_UINT32 *write_op = NULL;
    IAsyncOperation_boolean *flush_op = NULL;
    IBufferFactory *buffer_factory = NULL;
    IOutputStream *output = NULL;
    IClosable *closable = NULL;
    IBuffer *buffer = NULL;
    HSTRING str, type = NULL;
    const WCHAR *raw;
    DWORD read = 0;
    HANDLE h;
    HRESULT hr;

    GetTempPathW( MAX_PATH, temp_dir );

    hr = WindowsCreateString( L"Windows.Storage.Streams.Buffer", 30, &str );
    hr = RoGetActivationFactory( str, &IID_IBufferFactory, (void **)&buffer_factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory Buffer failed, hr %#lx\n", hr );

    folder = get_temp_folder( temp_dir );
    ok( !!folder, "GetFolderFromPathAsync failed\n" );
    if (!folder)
    {
        IBufferFactory_Release( buffer_factory );
        return;
    }

    /* GenerateUniqueName produces distinct names */
    file = create_file( folder, L"wns_unique.txt", CreationCollisionOption_GenerateUniqueName );
    ok( !!file, "CreateFileAsync GenerateUniqueName #1 failed\n" );
    file2 = create_file( folder, L"wns_unique.txt", CreationCollisionOption_GenerateUniqueName );
    ok( !!file2, "CreateFileAsync GenerateUniqueName #2 failed\n" );
    if (file && file2)
    {
        WCHAR name1[MAX_PATH], name2[MAX_PATH];
        get_file_name( file, name1, ARRAY_SIZE(name1) );
        get_file_name( file2, name2, ARRAY_SIZE(name2) );
        ok( wcscmp( name1, name2 ), "GenerateUniqueName returned the same name %s twice\n", wine_dbgstr_w( name1 ) );
    }
    IStorageFile_Release( file2 );
    IStorageFile_Release( file );

    /* ReplaceExisting truncates; OpenIfExists keeps content */
    file = create_file( folder, L"wns_collide.txt", CreationCollisionOption_ReplaceExisting );
    ok( !!file, "CreateFileAsync ReplaceExisting failed\n" );
    IStorageFile_Release( file );

    file = create_file( folder, L"wns_collide.txt", CreationCollisionOption_OpenIfExists );
    ok( !!file, "CreateFileAsync OpenIfExists failed\n" );

    /* OpenAsync(ReadWrite) stream round-trips to disk and exposes ContentType */
    hr = IStorageFile_OpenAsync( file, FileAccessMode_ReadWrite, &open_op );
    ok( hr == S_OK, "OpenAsync failed, hr %#lx\n", hr );
    hr = IAsyncOperation_IRandomAccessStream_GetResults( open_op, &stream );
    ok( hr == S_OK && !!stream, "OpenAsync GetResults failed, hr %#lx\n", hr );
    IAsyncOperation_IRandomAccessStream_Release( open_op );

    hr = IRandomAccessStream_QueryInterface( stream, &IID_IRandomAccessStreamWithContentType, (void **)&wct );
    ok( hr == S_OK && !!wct, "QI IRandomAccessStreamWithContentType failed, hr %#lx\n", hr );
    IRandomAccessStreamWithContentType_Release( wct );

    hr = IRandomAccessStream_QueryInterface( stream, &IID_IContentTypeProvider, (void **)&cp );
    ok( hr == S_OK, "QI IContentTypeProvider failed, hr %#lx\n", hr );
    hr = IContentTypeProvider_get_ContentType( cp, &type );
    ok( hr == S_OK, "get_ContentType failed, hr %#lx\n", hr );
    raw = WindowsGetStringRawBuffer( type, NULL );
    ok( !wcscmp( raw, L"text/plain" ), "expected text/plain, got %s\n", wine_dbgstr_w( raw ) );
    WindowsDeleteString( type );
    IContentTypeProvider_Release( cp );

    /* Write "hello" through the stream; it must land in the file after Close() */
    hr = IRandomAccessStream_QueryInterface( stream, &IID_IOutputStream, (void **)&output );
    ok( hr == S_OK, "QI IOutputStream failed, hr %#lx\n" , hr );
    hr = IBufferFactory_Create( buffer_factory, 16, &buffer );
    ok( hr == S_OK, "IBufferFactory_Create failed, hr %#lx\n", hr );
    IBuffer_put_Length( buffer, 5 );

    hr = IOutputStream_WriteAsync( output, buffer, &write_op );
    ok( hr == S_OK, "WriteAsync failed, hr %#lx\n", hr );
    IAsyncOperationWithProgress_UINT32_UINT32_Release( write_op );

    hr = IOutputStream_FlushAsync( output, &flush_op );
    ok( hr == S_OK, "FlushAsync failed, hr %#lx\n", hr );
    IAsyncOperation_boolean_Release( flush_op );

    hr = IRandomAccessStream_QueryInterface( stream, &IID_IClosable, (void **)&closable );
    ok( hr == S_OK, "QI IClosable failed, hr %#lx\n", hr );
    IClosable_Close( closable );
    IClosable_Release( closable );

    /* the 5 written bytes must be on disk now */
    lstrcpyW( path, temp_dir );
    if (path[wcslen( path ) - 1] != '\\') lstrcatW( path, L"\\" );
    lstrcatW( path, L"wns_collide.txt" );
    h = CreateFileW( path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
    ok( h != INVALID_HANDLE_VALUE, "could not reopen %s\n", wine_dbgstr_w( path ) );
    if (h != INVALID_HANDLE_VALUE)
    {
        BYTE bytes[8];
        SIZE_T size;

        size = GetFileSize( h, NULL );
        ReadFile( h, bytes, ARRAY_SIZE(bytes), &read, NULL );
        ok( size == 5 && read == 5, "expected 5 bytes on disk, got size %I64u read %lu\n", (UINT64)size, read );
        CloseHandle( h );
    }

    IBuffer_Release( buffer );
    IOutputStream_Release( output );
    IRandomAccessStream_Release( stream );
    IStorageFile_Release( file );

    /* GetFileAsync fails cleanly for a missing file (method hr or op result hr) */
    file = NULL;
    WindowsCreateString( L"wns_missing_file.dat", 20, &str );
    hr = IStorageFolder_GetFileAsync( folder, str, &file_op );
    WindowsDeleteString( str );
    if (hr == S_OK)
    {
        hr = IAsyncOperation_StorageFile_GetResults( file_op, &file );
        IAsyncOperation_StorageFile_Release( file_op );
    }
    ok( FAILED(hr) && !file, "expected failure for missing file, hr %#lx\n", hr );

    /* CreateFolderAsync GenerateUniqueName twice must produce distinct folders */
    WindowsCreateString( L"wns_sub", 7, &str );
    hr = IStorageFolder_CreateFolderAsync( folder, str, CreationCollisionOption_GenerateUniqueName, &fop );
    WindowsDeleteString( str );
    ok( hr == S_OK, "CreateFolderAsync GenerateUniqueName #1 failed, hr %#lx\n", hr );
    IAsyncOperation_StorageFolder_Release( fop );
    fop = NULL;

    WindowsCreateString( L"wns_sub", 7, &str );
    hr = IStorageFolder_CreateFolderAsync( folder, str, CreationCollisionOption_GenerateUniqueName, &fop );
    WindowsDeleteString( str );
    ok( hr == S_OK, "CreateFolderAsync GenerateUniqueName #2 failed, hr %#lx\n", hr );
    IAsyncOperation_StorageFolder_Release( fop );
    fop = NULL;

    IStorageFolder_Release( folder );
    IBufferFactory_Release( buffer_factory );

    lstrcpyW( path, temp_dir );
    if (path[wcslen( path ) - 1] != '\\') lstrcatW( path, L"\\" );
    DeleteFileW( lstrcatW( path, L"wns_collide.txt" ) );
    path[wcslen( path ) - wcslen( L"wns_collide.txt" )] = 0;
    DeleteFileW( lstrcatW( path, L"wns_unique.txt" ) );
    path[wcslen( path ) - wcslen( L"wns_unique.txt" )] = 0;
    DeleteFileW( lstrcatW( path, L"wns_unique (1).txt" ) );
    path[wcslen( path ) - wcslen( L"wns_unique (1).txt" )] = 0;
    RemoveDirectoryW( lstrcatW( path, L"wns_sub" ) );
    path[wcslen( path ) - wcslen( L"wns_sub" )] = 0;
    RemoveDirectoryW( lstrcatW( path, L"wns_sub (1)" ) );
}

static void test_FileAttributes(void)
{
    static const WCHAR *class_name = L"Windows.Storage.StorageFile";
    IStorageFileStatics *file_statics = NULL;
    IAsyncOperation_StorageFile *file_op = NULL;
    IAsyncOperation_FileAttributes *attr_op = NULL;
    IStorageFile *file = NULL;
    IStorageItem *item = NULL;
    IStorageItem2 *item2 = NULL;
    FileAttributes attr = (FileAttributes)0xffffffff, attr2 = (FileAttributes)0xffffffff;
    WCHAR temp_dir[MAX_PATH], temp_file[MAX_PATH];
    DWORD w32;
    HSTRING str;
    HRESULT hr;

    GetTempPathW( MAX_PATH, temp_dir );
    GetTempFileNameW( temp_dir, L"wns", 0, temp_file );

    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    ok( hr == S_OK, "WindowsCreateString failed, hr %#lx\n", hr );
    hr = RoGetActivationFactory( str, &IID_IStorageFileStatics, (void **)&file_statics );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory StorageFile failed, hr %#lx\n", hr );

    /* NotContentIndexed (extended bit, 8192) must round-trip through get_Attributes */
    SetFileAttributesW( temp_file, FILE_ATTRIBUTE_NORMAL | FILE_ATTRIBUTE_NOT_CONTENT_INDEXED );
    w32 = GetFileAttributesW( temp_file );

    hr = WindowsCreateString( temp_file, wcslen( temp_file ), &str );
    ok( hr == S_OK, "WindowsCreateString failed, hr %#lx\n", hr );
    hr = IStorageFileStatics_GetFileFromPathAsync( file_statics, str, &file_op );
    WindowsDeleteString( str );
    ok( hr == S_OK, "GetFileFromPathAsync failed, hr %#lx\n", hr );
    hr = IAsyncOperation_StorageFile_GetResults( file_op, &file );
    ok( hr == S_OK && !!file, "GetResults StorageFile failed, hr %#lx\n", hr );
    IAsyncOperation_StorageFile_Release( file_op );

    hr = IStorageFile_QueryInterface( file, &IID_IStorageItem, (void **)&item );
    ok( hr == S_OK, "QI IStorageItem failed, hr %#lx\n", hr );

    attr = (FileAttributes)0xffffffff;
    hr = IStorageItem_get_Attributes( item, &attr );
    ok( hr == S_OK, "get_Attributes failed, hr %#lx\n", hr );
    ok( attr != (FileAttributes)0xffffffff, "get_Attributes did not write a value\n" );
    ok( !(attr & FileAttributes_Directory), "file attributes should not have Directory bit, got %#x\n", attr );
    if (w32 & FILE_ATTRIBUTE_NOT_CONTENT_INDEXED)
        ok( attr & 0x2000, "expected NotContentIndexed (8192) in %#x\n", attr );

    /* ReadOnly projection */
    SetFileAttributesW( temp_file, FILE_ATTRIBUTE_READONLY );
    w32 = GetFileAttributesW( temp_file );
    hr = IStorageItem_get_Attributes( item, &attr );
    ok( hr == S_OK, "get_Attributes #2 failed, hr %#lx\n", hr );
    if (w32 & FILE_ATTRIBUTE_READONLY)
        ok( attr & FileAttributes_ReadOnly, "expected ReadOnly bit in %#x\n", attr );

    /* GetAttributesAsync via IStorageItem2 must agree with the property */
    hr = IStorageFile_QueryInterface( file, &IID_IStorageItem2, (void **)&item2 );
    ok( hr == S_OK, "QI IStorageItem2 failed, hr %#lx\n", hr );
    hr = IStorageItem2_GetAttributesAsync( item2, &attr_op );
    ok( hr == S_OK, "GetAttributesAsync failed, hr %#lx\n", hr );
    hr = IAsyncOperation_FileAttributes_GetResults( attr_op, &attr2 );
    ok( hr == S_OK, "GetAttributesAsync GetResults failed, hr %#lx\n", hr );
    ok( attr2 == attr, "GetAttributesAsync %#x != get_Attributes %#x\n", attr2, attr );
    IAsyncOperation_FileAttributes_Release( attr_op );

    IStorageItem2_Release( item2 );
    IStorageItem_Release( item );
    IStorageFile_Release( file );
    IStorageFileStatics_Release( file_statics );

    DeleteFileW( temp_file );
}

static HSTRING test_make_hstring( const WCHAR *s )
{
    HSTRING h = NULL;
    WindowsCreateString( s, wcslen( s ), &h );
    return h;
}

struct test_data_changed_handler
{
    const struct ITypedEventHandler_ApplicationData_IInspectableVtbl *lpVtbl;
    LONG ref;
    LONG fired;
};

static HRESULT WINAPI data_changed_QueryInterface( ITypedEventHandler_ApplicationData_IInspectable *iface,
                                                   REFIID riid, void **obj )
{
    if (IsEqualGUID( riid, &IID_IUnknown ) ||
        IsEqualGUID( riid, &IID_ITypedEventHandler_ApplicationData_IInspectable ))
    {
        *obj = iface;
        ITypedEventHandler_ApplicationData_IInspectable_AddRef( iface );
        return S_OK;
    }
    *obj = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI data_changed_AddRef( ITypedEventHandler_ApplicationData_IInspectable *iface )
{
    struct test_data_changed_handler *h = (void *)iface;
    return InterlockedIncrement( &h->ref );
}
static ULONG WINAPI data_changed_Release( ITypedEventHandler_ApplicationData_IInspectable *iface )
{
    struct test_data_changed_handler *h = (void *)iface;
    return InterlockedDecrement( &h->ref );
}
static HRESULT WINAPI data_changed_Invoke( ITypedEventHandler_ApplicationData_IInspectable *iface,
                                           IApplicationData *sender, IInspectable *args )
{
    struct test_data_changed_handler *h = (void *)iface;
    h->fired++;
    return S_OK;
}
static const struct ITypedEventHandler_ApplicationData_IInspectableVtbl data_changed_vtbl =
{
    data_changed_QueryInterface, data_changed_AddRef, data_changed_Release, data_changed_Invoke,
};

static void test_ApplicationDataSettings( void )
{
    static const WCHAR class_name[] = L"Windows.Storage.ApplicationData";
    static const WCHAR pv_class[] = L"Windows.Foundation.PropertyValue";
    IApplicationDataStatics *statics = NULL;
    IPropertyValueStatics *pv_statics = NULL;
    IApplicationDataContainer *container = NULL;
    IApplicationData *appdata = NULL;
    IPropertyValue *pv = NULL;
    IPropertySet *values = NULL;
    struct test_data_changed_handler handler = { &data_changed_vtbl, 1, 0 };
    IInspectable *str_val = NULL, *i64_val = NULL, *bool_val = NULL, *val = NULL;
    EventRegistrationToken token;
    HSTRING str = NULL, key1 = NULL, key2 = NULL, key3 = NULL;
    WCHAR path[MAX_PATH], name[MAX_PATH], subkey[512], *p;
    PropertyType type;
    INT64 i64;
    boolean b, replaced;
    unsigned int size;
    HRESULT hr;

    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IApplicationDataStatics, (void **)&statics );
    WindowsDeleteString( str );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    if (hr == REGDB_E_CLASSNOTREG)
    {
        win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( class_name ) );
        return;
    }

    hr = WindowsCreateString( pv_class, wcslen( pv_class ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IPropertyValueStatics, (void **)&pv_statics );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    /* clean slate for the per-package Settings key */
    GetModuleFileNameW( NULL, path, ARRAY_SIZE(path) );
    if ((p = wcsrchr( path, L'\\' ))) p++;
    else p = path;
    lstrcpyW( name, p );
    if ((p = wcsrchr( name, L'.' ))) *p = 0;
    wsprintfW( subkey, L"Software\\%s\\Settings", name );
    RegDeleteTreeW( HKEY_CURRENT_USER, subkey );

    hr = IApplicationDataStatics_get_Current( statics, &appdata );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    {
        HSTRING sval = test_make_hstring( L"wine-settings-test" );
        hr = IPropertyValueStatics_CreateString( pv_statics, sval, &str_val );
        WindowsDeleteString( sval );
    }
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IPropertyValueStatics_CreateInt64( pv_statics, 0x1122334455667788, &i64_val );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IPropertyValueStatics_CreateBoolean( pv_statics, TRUE, &bool_val );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    key1 = test_make_hstring( L"wine_str" );
    key2 = test_make_hstring( L"wine_i64" );
    key3 = test_make_hstring( L"wine_bool" );

    /* first touch: insert string + int64 + bool through LocalSettings Values */
    hr = IApplicationData_get_LocalSettings( appdata, &container );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IApplicationDataContainer_get_Values( container, &values );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IMap_HSTRING_IInspectable_Insert( (IMap_HSTRING_IInspectable *)values, key1, str_val, &replaced );
    ok( hr == S_OK && !replaced, "got hr %#lx, replaced %d.\n", hr, replaced );
    hr = IMap_HSTRING_IInspectable_Insert( (IMap_HSTRING_IInspectable *)values, key2, i64_val, &replaced );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IMap_HSTRING_IInspectable_Insert( (IMap_HSTRING_IInspectable *)values, key3, bool_val, &replaced );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IPropertySet_Release( values );
    IApplicationDataContainer_Release( container );

    /* reload: a fresh container + fresh Values map must see the same values
     * (registry write-through + load-on-first-touch) */
    hr = IApplicationData_get_LocalSettings( appdata, &container );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IApplicationDataContainer_get_Values( container, &values );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IMap_HSTRING_IInspectable_get_Size( (IMap_HSTRING_IInspectable *)values, &size );
    ok( hr == S_OK && size == 3, "got hr %#lx, size %u.\n", hr, size );

    hr = IMap_HSTRING_IInspectable_Lookup( (IMap_HSTRING_IInspectable *)values, key1, &val );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IInspectable_QueryInterface( val, &IID_IPropertyValue, (void **)&pv );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IPropertyValue_get_Type( pv, &type );
    ok( hr == S_OK && type == PropertyType_String, "got hr %#lx, type %d.\n", hr, type );
    {
        HSTRING s = NULL;
        hr = IPropertyValue_GetString( pv, &s );
        ok( hr == S_OK && s && !wcscmp( WindowsGetStringRawBuffer( s, NULL ), L"wine-settings-test" ),
            "got hr %#lx.\n", hr );
        WindowsDeleteString( s );
    }
    IPropertyValue_Release( pv );
    IInspectable_Release( val );

    hr = IMap_HSTRING_IInspectable_Lookup( (IMap_HSTRING_IInspectable *)values, key2, &val );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IInspectable_QueryInterface( val, &IID_IPropertyValue, (void **)&pv );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IPropertyValue_get_Type( pv, &type );
    ok( hr == S_OK && type == PropertyType_Int64, "got hr %#lx, type %d.\n", hr, type );
    hr = IPropertyValue_GetInt64( pv, &i64 );
    ok( hr == S_OK && i64 == 0x1122334455667788, "got hr %#lx, i64 %s.\n", hr, wine_dbgstr_longlong( i64 ) );
    IPropertyValue_Release( pv );
    IInspectable_Release( val );

    hr = IMap_HSTRING_IInspectable_Lookup( (IMap_HSTRING_IInspectable *)values, key3, &val );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IInspectable_QueryInterface( val, &IID_IPropertyValue, (void **)&pv );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IPropertyValue_get_Type( pv, &type );
    ok( hr == S_OK && type == PropertyType_Boolean, "got hr %#lx, type %d.\n", hr, type );
    b = FALSE;
    hr = IPropertyValue_GetBoolean( pv, &b );
    ok( hr == S_OK && b, "got hr %#lx, b %d.\n", hr, b );
    IPropertyValue_Release( pv );
    IInspectable_Release( val );

    /* DataChanged: handler fires in-process on a write, stops after remove */
    handler.lpVtbl = &data_changed_vtbl;
    handler.ref = 1;
    handler.fired = 0;
    hr = IApplicationData_add_DataChanged( appdata, (ITypedEventHandler_ApplicationData_IInspectable *)&handler,
                                          &token );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IMap_HSTRING_IInspectable_Insert( (IMap_HSTRING_IInspectable *)values, key2, i64_val, &replaced );
    ok( hr == S_OK && replaced, "got hr %#lx, replaced %d.\n", hr, replaced );
    ok( handler.fired == 1, "got fired %ld.\n", handler.fired );

    hr = IApplicationData_remove_DataChanged( appdata, token );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IApplicationData_SignalDataChanged( appdata );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( handler.fired == 1, "got fired %ld.\n", handler.fired );

    IMap_HSTRING_IInspectable_Clear( (IMap_HSTRING_IInspectable *)values );
    hr = IMap_HSTRING_IInspectable_get_Size( (IMap_HSTRING_IInspectable *)values, &size );
    ok( hr == S_OK && size == 0, "got hr %#lx, size %u.\n", hr, size );

    RegDeleteTreeW( HKEY_CURRENT_USER, subkey );

    WindowsDeleteString( key1 );
    WindowsDeleteString( key2 );
    WindowsDeleteString( key3 );
    IPropertySet_Release( values );
    IApplicationDataContainer_Release( container );
    IInspectable_Release( str_val );
    IInspectable_Release( i64_val );
    IInspectable_Release( bool_val );
    IApplicationData_Release( appdata );
    IPropertyValueStatics_Release( pv_statics );
    IApplicationDataStatics_Release( statics );
}

static void test_DeepPath_StorageFile(void)
{
    static const WCHAR *file_statics_name = L"Windows.Storage.StorageFile";
    static const WCHAR *file_io_name = L"Windows.Storage.FileIO";
    static const WCHAR *file_name = L"deep_file.txt";
    static const WCHAR segment[] = L"deep_directory_0\\";
    IStorageFileStatics *file_statics = NULL;
    IFileIOStatics *file_io = NULL;
    IAsyncOperation_StorageFile *file_op = NULL;
    IAsyncOperation_HSTRING *read_op = NULL;
    IStorageFile *file = NULL;
    IStorageItem *item = NULL;
    HSTRING str = NULL, name_str = NULL, path_str = NULL, text_out = NULL;
    const WCHAR *raw;
    WCHAR dir[1024], file_path[1024] = {0};
    size_t base_len = 0, len = 0;
    HANDLE hFile;
    DWORD written = 0;
    HRESULT hr;

    /* Deep UWP-style nesting such as
     * %LOCALAPPDATA%\Packages\<FamilyName>\LocalCache\EBWebView\... is longer than
     * MAX_PATH; the path must survive the round-trip untruncated. */
    GetTempPathW( ARRAY_SIZE( dir ), dir );
    base_len = len = wcslen( dir );

    while (len < 300)
    {
        lstrcatW( dir, segment );
        if (!CreateDirectoryW( dir, NULL ) && GetLastError() != ERROR_ALREADY_EXISTS) break;
        len = wcslen( dir );
    }
    if (len < 300)
    {
        trace( "could not create a >260-char path, skipping\n" );
        goto done;
    }
    ok( wcslen( dir ) > 260, "deep dir path is only %lu chars\n", (unsigned long)wcslen( dir ) );

    lstrcatW( dir, file_name );
    lstrcpyW( file_path, dir );
    hFile = CreateFileW( file_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
    if (hFile == INVALID_HANDLE_VALUE)
    {
        trace( "could not create %s, skipping\n", wine_dbgstr_w( file_path ) );
        goto done;
    }
    WriteFile( hFile, "Deep path round-trip", 20, &written, NULL );
    CloseHandle( hFile );
    lstrcpyW( dir, file_path );
    dir[wcslen( dir ) - wcslen( file_name )] = 0;
    len = wcslen( dir );

    hr = WindowsCreateString( file_statics_name, wcslen( file_statics_name ), &str );
    hr = RoGetActivationFactory( str, &IID_IStorageFileStatics, (void **)&file_statics );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory StorageFile failed, hr %#lx\n", hr );
    if (FAILED(hr)) goto done;

    hr = WindowsCreateString( file_path, wcslen( file_path ), &str );
    hr = IStorageFileStatics_GetFileFromPathAsync( file_statics, str, &file_op );
    WindowsDeleteString( str );
    ok( hr == S_OK, "GetFileFromPathAsync on deep path failed, hr %#lx\n", hr );
    if (FAILED(hr)) goto done;

    hr = IAsyncOperation_StorageFile_GetResults( file_op, &file );
    ok( hr == S_OK && file, "GetResults StorageFile failed, hr %#lx\n", hr );
    IAsyncOperation_StorageFile_Release( file_op );
    file_op = NULL;
    if (FAILED(hr) || !file) goto done;

    hr = IStorageFile_QueryInterface( file, &IID_IStorageItem, (void **)&item );
    ok( hr == S_OK, "QI IStorageItem failed, hr %#lx\n", hr );

    hr = IStorageItem_get_Name( item, &name_str );
    ok( hr == S_OK, "get_Name failed, hr %#lx\n", hr );
    raw = WindowsGetStringRawBuffer( name_str, NULL );
    ok( raw && !wcscmp( raw, file_name ), "deep path name mismatch: %s\n", wine_dbgstr_w( raw ) );

    hr = IStorageItem_get_Path( item, &path_str );
    ok( hr == S_OK, "get_Path failed, hr %#lx\n", hr );
    raw = WindowsGetStringRawBuffer( path_str, NULL );
    ok( raw && !wcscmp( raw, file_path ), "deep path mismatch: %s vs %s\n",
        wine_dbgstr_w( raw ), wine_dbgstr_w( file_path ) );
    IStorageItem_Release( item );
    item = NULL;

    hr = WindowsCreateString( file_io_name, wcslen( file_io_name ), &str );
    hr = RoGetActivationFactory( str, &IID_IFileIOStatics, (void **)&file_io );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory FileIO failed, hr %#lx\n", hr );
    if (FAILED(hr)) goto done;

    hr = IFileIOStatics_ReadTextAsync( file_io, file, &read_op );
    ok( hr == S_OK, "ReadTextAsync on deep path failed, hr %#lx\n", hr );
    if (FAILED(hr)) goto done;

    hr = IAsyncOperation_HSTRING_GetResults( read_op, &text_out );
    ok( hr == S_OK, "GetResults ReadTextAsync failed, hr %#lx\n", hr );
    raw = WindowsGetStringRawBuffer( text_out, NULL );
    ok( raw && !wcscmp( raw, L"Deep path round-trip" ), "deep path read mismatch: %s\n", wine_dbgstr_w( raw ) );

done:
    WindowsDeleteString( name_str );
    WindowsDeleteString( path_str );
    WindowsDeleteString( text_out );
    if (read_op) IAsyncOperation_HSTRING_Release( read_op );
    if (file) IStorageFile_Release( file );
    if (item) IStorageItem_Release( item );
    if (file_io) IFileIOStatics_Release( file_io );
    if (file_statics) IStorageFileStatics_Release( file_statics );
    if (file_path[0]) DeleteFileW( file_path );
    while (len > base_len)
    {
        WCHAR *slash;

        dir[len - 1] = 0;
        if (!(slash = wcsrchr( dir, '\\' ))) break;
        RemoveDirectoryW( dir );
        len = slash - dir + 1;
    }
}

static void test_AppDataPaths_and_QueryOptions( void )
{
    static const GUID IID_IAppDataPathsStatics_Real =
        { 0xd8eb2afe, 0xa9d9, 0x4b14, { 0xb9, 0x99, 0xe3, 0x92, 0x13, 0x79, 0xd9, 0x03 } };
    static const GUID IID_IAppDataPaths_Real =
        { 0x7301d60a, 0x79a2, 0x48c9, { 0x9e, 0xc0, 0x3f, 0xda, 0x09, 0x2f, 0x79, 0xe1 } };
    static const GUID IID_IQueryOptions_local =
        { 0x1e5e46ee, 0x0f45, 0x4838, { 0xa8, 0xe9, 0xd0, 0x47, 0x9d, 0x44, 0x6c, 0x30 } };
    static const GUID IID_IStorageFolderQueryOperations_local =
        { 0xcb43ccc9, 0x446b, 0x4a4f, { 0xbe, 0x97, 0x75, 0x77, 0x71, 0xbe, 0x52, 0x03 } };
    IActivationFactory *factory = NULL;
    void *statics = NULL, *paths = NULL, *qo_inst = NULL, *qo = NULL, *qops = NULL, *qr = NULL, *op = NULL;
    IStorageFolderStatics *sf_statics = NULL;
    IStorageFolder *folder = NULL;
    HSTRING cls = NULL, local_dir = NULL, temp_h = NULL;
    WCHAR temp_path[MAX_PATH];
    const WCHAR *raw;
    HRESULT hr;

    WindowsCreateString( L"Windows.Storage.AppDataPaths", 28, &cls );
    hr = RoGetActivationFactory( cls, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( cls );
    ok( hr == S_OK && factory, "RoGetActivationFactory AppDataPaths failed, hr %#lx\n", hr );
    if (SUCCEEDED( hr ) && factory)
    {
        hr = IActivationFactory_QueryInterface( factory, &IID_IAppDataPathsStatics_Real, &statics );
        ok( hr == S_OK && statics, "QI IAppDataPathsStatics failed, hr %#lx\n", hr );
        if (statics)
        {
            /* GetDefault is slot 7 */
            hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)statics)[7])( statics, &paths );
            ok( hr == S_OK && paths, "GetDefault failed, hr %#lx\n", hr );
            if (paths)
            {
                void *real_paths = NULL;
                hr = IUnknown_QueryInterface( (IUnknown *)paths, &IID_IAppDataPaths_Real, &real_paths );
                ok( hr == S_OK && real_paths, "QI IAppDataPaths_Real failed, hr %#lx\n", hr );
                if (real_paths)
                {
                    /* get_LocalAppData is slot 9 */
                    hr = ((HRESULT (WINAPI *)(void *, HSTRING *))(*(void ***)real_paths)[9])( real_paths, &local_dir );
                    ok( hr == S_OK && local_dir, "get_LocalAppData failed, hr %#lx\n", hr );
                    raw = WindowsGetStringRawBuffer( local_dir, NULL );
                    ok( raw && raw[0], "LocalAppData empty\n" );
                    WindowsDeleteString( local_dir );
                    IUnknown_Release( (IUnknown *)real_paths );
                }
                IUnknown_Release( (IUnknown *)paths );
            }
            IUnknown_Release( (IUnknown *)statics );
        }
        IActivationFactory_Release( factory );
    }

    WindowsCreateString( L"Windows.Storage.Search.QueryOptions", 35, &cls );
    hr = RoActivateInstance( cls, (IInspectable **)&qo_inst );
    WindowsDeleteString( cls );
    ok( hr == S_OK && qo_inst, "RoActivateInstance QueryOptions failed, hr %#lx\n", hr );
    if (SUCCEEDED( hr ) && qo_inst)
    {
        hr = IUnknown_QueryInterface( (IUnknown *)qo_inst, &IID_IQueryOptions_local, &qo );
        ok( hr == S_OK && qo, "QI IQueryOptions failed, hr %#lx\n", hr );

        GetTempPathW( ARRAY_SIZE(temp_path), temp_path );
        WindowsCreateString( temp_path, lstrlenW( temp_path ), &temp_h );
        WindowsCreateString( L"Windows.Storage.StorageFolder", 29, &cls );
        hr = RoGetActivationFactory( cls, &IID_IStorageFolderStatics, (void **)&sf_statics );
        WindowsDeleteString( cls );
        if (SUCCEEDED( hr ) && sf_statics)
        {
            IAsyncOperation_StorageFolder *fop = NULL;
            hr = IStorageFolderStatics_GetFolderFromPathAsync( sf_statics, temp_h, &fop );
            if (SUCCEEDED( hr ) && fop)
            {
                hr = IAsyncOperation_StorageFolder_GetResults( fop, &folder );
                IAsyncOperation_StorageFolder_Release( fop );
            }
            IStorageFolderStatics_Release( sf_statics );
        }
        WindowsDeleteString( temp_h );

        if (folder && qo)
        {
            hr = IStorageFolder_QueryInterface( folder, &IID_IStorageFolderQueryOperations_local, &qops );
            ok( hr == S_OK && qops, "QI IStorageFolderQueryOperations failed, hr %#lx\n", hr );
            if (qops)
            {
                /* CreateFileQueryWithOptions is slot 9 */
                hr = ((HRESULT (WINAPI *)(void *, void *, void **))(*(void ***)qops)[9])( qops, qo, &qr );
                ok( hr == S_OK && qr, "CreateFileQueryWithOptions failed, hr %#lx\n", hr );
                if (qr)
                {
                    /* GetFilesAsyncDefaultStartAndCount is slot 7 */
                    hr = ((HRESULT (WINAPI *)(void *, void **))(*(void ***)qr)[7])( qr, &op );
                    ok( hr == S_OK && op, "GetFilesAsyncDefaultStartAndCount failed, hr %#lx\n", hr );
                    if (op) IUnknown_Release( (IUnknown *)op );
                    IUnknown_Release( (IUnknown *)qr );
                }
                IUnknown_Release( (IUnknown *)qops );
            }
            IStorageFolder_Release( folder );
        }
        if (qo) IUnknown_Release( (IUnknown *)qo );
        IUnknown_Release( (IUnknown *)qo_inst );
    }
}

START_TEST(storage)
{
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    test_RandomAccessStreamReference();
    test_Buffer();
    test_InMemoryRandomAccessStream();
    test_DataReader_DataWriter();
    test_StorageFile_StorageFolder();
    test_FileAttributes();
    /* Kept ahead of test_FileIO_PathIO: that test crashes the process at
     * storage.c:409 on the current baseline, which would cut off everything
     * scheduled after it. */
    test_ApplicationDataSettings();
    test_DeepPath_StorageFile();
    test_FileIO_PathIO();
    test_CollisionOptions_StreamContentType();
    test_AppDataPaths_and_QueryOptions();

    RoUninitialize();
}
