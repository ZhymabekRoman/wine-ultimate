/*
 * WinRT Windows.Storage.Pickers Utility Helpers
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

const GUID kfid_Documents = { 0xfdd39ad0, 0x238f, 0x46af, { 0xad,0xb4, 0x6c,0x85,0x48,0x03,0x69,0xc7 } };
const GUID kfid_Desktop   = { 0xb4bfcc3a, 0xdb2c, 0x424c, { 0xb0,0x29, 0x7f,0xe9,0x9a,0x87,0xc6,0x41 } };
const GUID kfid_Downloads = { 0x374de290, 0x123f, 0x4565, { 0x91,0x64, 0x39,0xc4,0x92,0x5e,0x46,0x7b } };
const GUID kfid_Music     = { 0x4bd8d571, 0x6d19, 0x48d3, { 0xbe,0x97, 0x42,0x22,0x20,0x08,0x0e,0x43 } };
const GUID kfid_Pictures  = { 0x33e28130, 0x4e1e, 0x4676, { 0x83,0x5a, 0x98,0x39,0x5c,0x3b,0xc3,0xbb } };
const GUID kfid_Videos    = { 0x18989b1d, 0x99b5, 0x455b, { 0x84,0x1c, 0xab,0x7c,0x74,0xe4,0xdd,0xfc } };
const GUID kfid_Objects3D = { 0x31c0dd25, 0x9439, 0x4f12, { 0xbf,0x41, 0x7f,0xf4,0xee,0xd3,0x87,0xab } };

/* {3e68d4bd-7135-4d10-8018-9fb6d9f33fa1} */
const GUID IID_IInitializeWithWindow_local =
{
    0x3e68d4bd, 0x7135, 0x4d10, { 0x80, 0x18, 0x9f, 0xb6, 0xd9, 0xf3, 0x3f, 0xa1 }
};

char *wide_to_utf8( const WCHAR *str )
{
    int len;
    char *ret;

    if (!str || !*str) return NULL;
    len = WideCharToMultiByte( CP_UTF8, 0, str, -1, NULL, 0, NULL, NULL );
    if (len <= 0) return NULL;
    if (!(ret = malloc( len ))) return NULL;
    WideCharToMultiByte( CP_UTF8, 0, str, -1, ret, len, NULL, NULL );
    return ret;
}

char *hstring_to_utf8( HSTRING str )
{
    if (!str) return NULL;
    return wide_to_utf8( WindowsGetStringRawBuffer( str, NULL ) );
}

HRESULT duplicate_hstring_out( HSTRING src, HSTRING *out )
{
    if (!out) return E_POINTER;
    if (!src)
    {
        *out = NULL;
        return S_OK;
    }
    return WindowsDuplicateString( src, out );
}

HRESULT replace_hstring( HSTRING *dst, HSTRING src )
{
    HSTRING copy = NULL;
    HRESULT hr;

    if (src && FAILED(hr = WindowsDuplicateString( src, &copy ))) return hr;
    if (*dst) WindowsDeleteString( *dst );
    *dst = copy;
    return S_OK;
}
