/* WinRT Windows.ApplicationModel Store Private Declarations
 *
 * Copyright (C) 2023 Mohamad Al-Jaf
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

#ifndef __WINE_WINDOWS_APPLICATIONMODEL_STORE_PRIVATE_H
#define __WINE_WINDOWS_APPLICATIONMODEL_STORE_PRIVATE_H

#include <stdio.h>
#include <string.h>

#include "private.h"
#include "appmodel.h"
#include "winreg.h"
#include "objbase.h"

#include "wine/debug.h"

struct winrt_vector_view
{
    const void *vtbl_vector;
    const void *vtbl_iterable;
    struct winrt_obj core;
    GUID vector_iid;
    GUID iterable_iid;
    GUID iterator_iid;
    UINT32 count;
    IInspectable **items;
};

struct winrt_map_view
{
    const void *vtbl_map;
    const void *vtbl_iterable;
    struct winrt_obj core;
    GUID map_iid;
    GUID iterable_iid;
    GUID kv_iid;
    GUID iterator_iid;
    UINT32 count;
    HSTRING *keys;
    IInspectable **values;
};

extern const GUID IID_IVectorView_Object;
extern const GUID IID_IIterable_Object;
extern const GUID IID_IVectorView_AppInstallItem;
extern const GUID IID_IIterable_AppInstallItem;
extern const GUID IID_IIterator_AppInstallItem;

struct winrt_vector_view *store_create_vector_view( IInspectable **items, UINT32 count,
                                                    const GUID *vec_iid, const GUID *iter_iid );
ULONG WINAPI vector_view_Release( void *iface );
struct winrt_map_view *store_create_map_view( HSTRING *keys, IInspectable **values, UINT32 count,
                                              const GUID *map_iid, const GUID *iter_iid, const GUID *kv_iid );
ULONG WINAPI map_view_Release( void *iface );
void *store_create_empty_app_install_item_vector_view( void );
void *store_create_empty_map_view( void );
HRESULT store_async_create( void *result, BOOL is_bool, BOOL bool_result, HRESULT error_code, void **out );

#endif
