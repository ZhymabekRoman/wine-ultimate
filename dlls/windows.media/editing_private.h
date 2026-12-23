/* WinRT Windows.Media.Editing Implementation
 *
 * Copyright (C) 2026 Wine Developers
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

#ifndef __WINE_WINDOWS_MEDIA_EDITING_PRIVATE_H
#define __WINE_WINDOWS_MEDIA_EDITING_PRIVATE_H

#include "private.h"
#include "objbase.h"
#include "robuffer.h"
#include "wine/debug.h"

#ifndef AsyncStatus_Completed
#define AsyncStatus_Completed Completed
#endif

struct media_raw_factory
{
    const void *lpVtbl;
    struct winrt_obj core;
};

void editing_clip_init( void );
void editing_composition_init( void );

HRESULT create_thumbnail_async_op( void **out );
HRESULT create_media_clip_vector( void **out );

#endif
