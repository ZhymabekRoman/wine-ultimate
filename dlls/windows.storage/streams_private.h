/*
 * Internal Windows.Storage.Streams helpers shared across split source files.
 *
 * Copyright (C) 2026 Wine Ultimate
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 */

#ifndef __WINE_WINDOWS_STORAGE_STREAMS_PRIVATE_H
#define __WINE_WINDOWS_STORAGE_STREAMS_PRIVATE_H

#include "private.h"

struct buffer
{
    IBuffer IBuffer_iface;
    IBufferByteAccess IBufferByteAccess_iface;
    struct winrt_obj core;

    UINT32 capacity;
    UINT32 length;
    BYTE *data;
};

HRESULT buffer_create_raw( UINT32 capacity, BOOL zero_init, struct buffer **out );
HRESULT buffer_ensure_capacity( struct buffer *impl, UINT32 needed );
void buffer_statics_init( void );

#endif /* __WINE_WINDOWS_STORAGE_STREAMS_PRIVATE_H */
