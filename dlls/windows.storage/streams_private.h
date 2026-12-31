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

/* Shared InMemoryRandomAccessStream internals used by DataReader/DataWriter fast paths. */
struct in_memory_content
{
    LONG ref;
    CRITICAL_SECTION cs;
    BYTE *buffer;
    UINT64 size;
    UINT64 capacity;

    /* Backing file for streams opened from a StorageFile. Writes are buffered in
     * memory and flushed back to the file on FlushAsync()/Close() (Windows semantics). */
    WCHAR backing_path[STORAGE_MAX_PATH];
    WCHAR content_type[64];
    BOOL dirty;
};

struct in_memory_stream
{
    IRandomAccessStream IRandomAccessStream_iface;
    IRandomAccessStreamWithContentType IRandomAccessStreamWithContentType_iface;
    IInputStream IInputStream_iface;
    IOutputStream IOutputStream_iface;
    IContentTypeProvider IContentTypeProvider_iface;
    IClosable IClosable_iface;
    struct winrt_obj core;

    /* Windows InMemoryRandomAccessStream.Clone()/GetInputStreamAt() semantics: the
     * clone shares the underlying content (writes are visible to both) and carries its
     * own independent position. The content block is reference counted, the position and
     * closed flags are per-stream. */
    struct in_memory_content *content;
    UINT64 position;
    BOOL closed;
    BOOL read_only;
};

extern const struct IInputStreamVtbl in_memory_stream_input_vtbl;
extern const struct IOutputStreamVtbl in_memory_stream_output_vtbl;
HRESULT in_memory_stream_write_raw( struct in_memory_stream *impl, const BYTE *src, UINT32 len );

static inline struct in_memory_stream *in_memory_stream_from_input( IInputStream *iface )
{
    return CONTAINING_RECORD( iface, struct in_memory_stream, IInputStream_iface );
}

static inline struct in_memory_stream *in_memory_stream_from_output( IOutputStream *iface )
{
    return CONTAINING_RECORD( iface, struct in_memory_stream, IOutputStream_iface );
}

void in_memory_stream_factory_init( void );
void data_reader_statics_init( void );
void data_writer_factory_init( void );
void stream_ref_statics_init( void );
void ras_statics_init( void );

#endif /* __WINE_WINDOWS_STORAGE_STREAMS_PRIVATE_H */
