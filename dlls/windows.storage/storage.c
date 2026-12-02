/* WinRT Windows.Storage Implementation
 *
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

#include <string.h>
#include <wchar.h>

#include "private.h"
#include "objbase.h"

/* Helper to read entire file content into allocated buffer */
HRESULT read_file_bytes( const WCHAR *path, BYTE **out_bytes, DWORD *out_size )
{
    HANDLE hFile;
    LARGE_INTEGER size;
    BYTE *buf;
    DWORD read = 0;

    *out_bytes = NULL;
    *out_size = 0;

    hFile = CreateFileW( path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL );
    if (hFile == INVALID_HANDLE_VALUE)
        return HRESULT_FROM_WIN32( GetLastError() );

    if (!GetFileSizeEx( hFile, &size ) || size.QuadPart > 0x7fffffff)
    {
        CloseHandle( hFile );
        return E_FAIL;
    }

    if (!size.LowPart)
    {
        CloseHandle( hFile );
        *out_bytes = calloc( 1, 1 );
        *out_size = 0;
        return S_OK;
    }

    if (!(buf = malloc( size.LowPart )))
    {
        CloseHandle( hFile );
        return E_OUTOFMEMORY;
    }

    {
        DWORD total = 0;

        while (total < size.LowPart)
        {
            if (!ReadFile( hFile, buf + total, size.LowPart - total, &read, NULL ))
            {
                free( buf );
                CloseHandle( hFile );
                return HRESULT_FROM_WIN32( GetLastError() );
            }
            if (!read) break;
            total += read;
        }
        read = total;
    }

    CloseHandle( hFile );
    *out_bytes = buf;
    *out_size = read;
    return S_OK;
}

/* Helper to write entire buffer to file */
HRESULT write_file_bytes( const WCHAR *path, const BYTE *bytes, DWORD size, BOOL append )
{
    HANDLE hFile;
    DWORD written = 0;

    hFile = CreateFileW( path, append ? FILE_APPEND_DATA : GENERIC_WRITE, FILE_SHARE_READ, NULL,
                         append ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
    if (hFile == INVALID_HANDLE_VALUE)
        return HRESULT_FROM_WIN32( GetLastError() );

    if (append)
        SetFilePointer( hFile, 0, NULL, FILE_END );

    if (size && !WriteFile( hFile, bytes, size, &written, NULL ))
    {
        CloseHandle( hFile );
        return HRESULT_FROM_WIN32( GetLastError() );
    }

    CloseHandle( hFile );
    return S_OK;
}


/*
 * Translate Win32 FILE_ATTRIBUTE_* bits into the WinRT FileAttributes projection.
 * ReadOnly/Directory/Archive/Temporary share values between the two enums; Hidden
 * and System have no WinRT counterpart and are dropped. Offline and
 * NotContentIndexed are passed through as extended bits.
 */
FileAttributes file_attributes_from_win32( DWORD attr )
{
    if (attr == INVALID_FILE_ATTRIBUTES) return FileAttributes_Normal;

    return (FileAttributes)(attr & (FileAttributes_ReadOnly | FileAttributes_Directory | FileAttributes_Archive
                                    | FileAttributes_Temporary | FILE_ATTRIBUTE_OFFLINE
                                    | FILE_ATTRIBUTE_NOT_CONTENT_INDEXED));
}
