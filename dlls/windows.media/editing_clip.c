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

#include "editing_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(media);

static const struct winrt_type media_clip_type;
static const struct winrt_type clip_async_op_type;
static const struct winrt_type media_clip_factory_type;
static const struct winrt_type media_clip_vector_type;

static struct media_raw_factory clip_factory_obj;

static const GUID guid_IMediaClipStatics        = {0xfa402b68, 0x928f, 0x43c4, {0xbc, 0x6e, 0x78, 0x3a, 0x1a, 0x35, 0x96, 0x56}};
static const GUID guid_IMediaClip               = {0x53f25366, 0x5fba, 0x3ea4, {0x86, 0x93, 0x24, 0x76, 0x18, 0x11, 0x14, 0x0a}};
static const GUID guid_IVector_MediaClip        = {0x3197feb8, 0x95e9, 0x3649, {0x8e, 0xcd, 0x87, 0x81, 0x7e, 0x62, 0x88, 0x87}};
static const GUID guid_IIterable_MediaClip      = {0xd82d8d58, 0xe60d, 0x3dd3, {0x83, 0xb1, 0x4f, 0x93, 0x06, 0x75, 0x08, 0x0d}};
static const GUID guid_IAsyncOperation_MediaClip= {0xef90faea, 0x21a9, 0x36fa, {0xaf, 0x79, 0xd5, 0xfe, 0x59, 0x15, 0xfe, 0xb7}};

/* --- MediaClip --- */

struct media_clip
{
    const void *vtbl;
    struct winrt_obj core;
    IStorageFile *file;
};

static void WINAPI media_clip_destroy( struct winrt_obj *obj )
{
    struct media_clip *impl = CONTAINING_RECORD( obj, struct media_clip, core );

    if (impl->file) IStorageFile_Release( impl->file );
    free( impl );
}

static HRESULT WINAPI clip_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct media_clip *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI clip_AddRef( void *iface )
{
    struct media_clip *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI clip_Release( void *iface )
{
    struct media_clip *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI clip_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &media_clip_type, c, i );
}
static HRESULT WINAPI clip_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Media.Editing.MediaClip", 31, n );
}
static HRESULT WINAPI clip_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT WINAPI clip_Clone( void *iface, void **result ) { if (result) *result = iface; clip_AddRef( iface ); return S_OK; }
static HRESULT WINAPI clip_GetVideoEncodingProperties( void *iface, void **result ) { if (result) *result = NULL; return S_OK; }
static HRESULT WINAPI clip_get_AudioEffectDefinitions( void *iface, void **result ) { if (result) *result = NULL; return S_OK; }
static HRESULT WINAPI clip_get_EmbeddedAudioTracks( void *iface, void **result ) { if (result) *result = NULL; return S_OK; }
static HRESULT WINAPI clip_get_EndTimeInComposition( void *iface, TimeSpan *result ) { if (result) result->Duration = 0; return S_OK; }
static HRESULT WINAPI clip_get_OriginalDuration( void *iface, TimeSpan *result ) { if (result) result->Duration = 0; return S_OK; }
static HRESULT WINAPI clip_get_SelectedEmbeddedAudioTrackIndex( void *iface, UINT32 *result ) { if (result) *result = 0; return S_OK; }
static HRESULT WINAPI clip_set_SelectedEmbeddedAudioTrackIndex( void *iface, UINT32 value ) { return S_OK; }
static HRESULT WINAPI clip_get_StartTimeInComposition( void *iface, TimeSpan *result ) { if (result) result->Duration = 0; return S_OK; }
static HRESULT WINAPI clip_get_TrimTimeFromEnd( void *iface, TimeSpan *result ) { if (result) result->Duration = 0; return S_OK; }
static HRESULT WINAPI clip_set_TrimTimeFromEnd( void *iface, TimeSpan value ) { return S_OK; }
static HRESULT WINAPI clip_get_TrimTimeFromStart( void *iface, TimeSpan *result ) { if (result) result->Duration = 0; return S_OK; }
static HRESULT WINAPI clip_set_TrimTimeFromStart( void *iface, TimeSpan value ) { return S_OK; }
static HRESULT WINAPI clip_get_TrimmedDuration( void *iface, TimeSpan *result ) { if (result) result->Duration = 0; return S_OK; }
static HRESULT WINAPI clip_get_UserData( void *iface, void **result ) { if (result) *result = NULL; return S_OK; }
static HRESULT WINAPI clip_get_VideoEffectDefinitions( void *iface, void **result ) { if (result) *result = NULL; return S_OK; }
static HRESULT WINAPI clip_get_Volume( void *iface, DOUBLE *result ) { if (result) *result = 1.0; return S_OK; }
static HRESULT WINAPI clip_set_Volume( void *iface, DOUBLE value ) { return S_OK; }

static const void *media_clip_vtbl[] =
{
    clip_QueryInterface,
    clip_AddRef,
    clip_Release,
    clip_GetIids,
    clip_GetRuntimeClassName,
    clip_GetTrustLevel,
    clip_Clone,
    clip_GetVideoEncodingProperties,
    clip_get_AudioEffectDefinitions,
    clip_get_EmbeddedAudioTracks,
    clip_get_EndTimeInComposition,
    clip_get_OriginalDuration,
    clip_get_SelectedEmbeddedAudioTrackIndex,
    clip_set_SelectedEmbeddedAudioTrackIndex,
    clip_get_StartTimeInComposition,
    clip_get_TrimTimeFromEnd,
    clip_set_TrimTimeFromEnd,
    clip_get_TrimTimeFromStart,
    clip_set_TrimTimeFromStart,
    clip_get_TrimmedDuration,
    clip_get_UserData,
    clip_get_VideoEffectDefinitions,
    clip_get_Volume,
    clip_set_Volume,
};

static HRESULT create_media_clip( IStorageFile *file, void **out )
{
    struct media_clip *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->vtbl = media_clip_vtbl;
    winrt_obj_init_flat( &impl->core, &media_clip_type, &impl->vtbl );
    impl->file = file;
    if (file) IStorageFile_AddRef( file );
    *out = impl;
    return S_OK;
}

/* --- clip_async_op (IAsyncOperation<MediaClip*>) --- */

struct clip_async_op
{
    const void *vtbl_op;
    const void *vtbl_info;
    struct winrt_obj core;
    void *clip;
};

static HRESULT WINAPI clip_op_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct clip_async_op *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI clip_op_AddRef( void *iface )
{
    struct clip_async_op *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI clip_op_Release( void *iface )
{
    struct clip_async_op *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI clip_op_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &clip_async_op_type, c, i );
}
static HRESULT WINAPI clip_op_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.IAsyncOperation`1<Windows.Media.Editing.MediaClip>", 66, n );
}
static HRESULT WINAPI clip_op_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI clip_op_put_Completed( void *iface, void *handler )
{
    if (handler)
    {
        void **vtbl = *(void ***)handler;
        HRESULT (STDMETHODCALLTYPE *invoke)(void *, void *, UINT32) = (void *)vtbl[3];
        if (invoke) invoke( handler, iface, AsyncStatus_Completed );
    }
    return S_OK;
}
static HRESULT WINAPI clip_op_get_Completed( void *iface, void **handler ) { if (handler) *handler = NULL; return S_OK; }
static HRESULT WINAPI clip_op_GetResults( void *iface, void **results )
{
    struct clip_async_op *impl = iface;
    if (results) *results = impl->clip;
    return S_OK;
}

static const void *clip_op_vtbl[] =
{
    clip_op_QueryInterface,
    clip_op_AddRef,
    clip_op_Release,
    clip_op_GetIids,
    clip_op_GetRuntimeClassName,
    clip_op_GetTrustLevel,
    clip_op_put_Completed,
    clip_op_get_Completed,
    clip_op_GetResults,
};

static HRESULT WINAPI clip_info_QueryInterface( void *iface, REFIID iid, void **out )
{
    void *op = (void *)((BYTE *)iface - sizeof(void *));
    return clip_op_QueryInterface( op, iid, out );
}
static ULONG WINAPI clip_info_AddRef( void *iface )
{
    struct clip_async_op *impl = (struct clip_async_op *)((BYTE *)iface - sizeof(void *));
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI clip_info_Release( void *iface )
{
    struct clip_async_op *impl = (struct clip_async_op *)((BYTE *)iface - sizeof(void *));
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI clip_info_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &clip_async_op_type, c, i );
}
static HRESULT WINAPI clip_info_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.IAsyncInfo", 29, n );
}
static HRESULT WINAPI clip_info_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI clip_info_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI clip_info_get_Status( void *iface, UINT32 *st ) { if (st) *st = AsyncStatus_Completed; return S_OK; }
static HRESULT WINAPI clip_info_get_ErrorCode( void *iface, HRESULT *ec ) { if (ec) *ec = S_OK; return S_OK; }
static HRESULT WINAPI clip_info_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI clip_info_Close( void *iface ) { return S_OK; }

static const void *clip_info_vtbl[] =
{
    clip_info_QueryInterface,
    clip_info_AddRef,
    clip_info_Release,
    clip_info_GetIids,
    clip_info_GetRuntimeClassName,
    clip_info_GetTrustLevel,
    clip_info_get_Id,
    clip_info_get_Status,
    clip_info_get_ErrorCode,
    clip_info_Cancel,
    clip_info_Close,
};

static HRESULT create_clip_async_op( IStorageFile *file, void **out )
{
    struct clip_async_op *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->vtbl_op = clip_op_vtbl;
    impl->vtbl_info = clip_info_vtbl;
    winrt_obj_init_flat( &impl->core, &clip_async_op_type, &impl->vtbl_op );
    create_media_clip( file, &impl->clip );
    *out = impl;
    return S_OK;
}

/* --- MediaClip Statics & Factory --- */

static HRESULT WINAPI clip_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct media_raw_factory *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI clip_factory_AddRef( void *iface )
{
    struct media_raw_factory *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI clip_factory_Release( void *iface )
{
    struct media_raw_factory *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI clip_factory_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &media_clip_factory_type, c, i );
}
static HRESULT WINAPI clip_factory_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Media.Editing.MediaClip", 31, n );
}
static HRESULT WINAPI clip_factory_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT WINAPI clip_factory_ActivateInstance( void *iface, IInspectable **instance )
{
    return create_media_clip( NULL, (void **)instance );
}

static HRESULT WINAPI clip_statics_CreateFromColor( void *iface, struct { BYTE A, R, G, B; } color, TimeSpan duration, void **result )
{
    return create_media_clip( NULL, result );
}

static HRESULT WINAPI clip_statics_CreateFromFileAsync( void *iface, IStorageFile *file, void **operation )
{
    TRACE( "iface %p, file %p, operation %p\n", iface, file, operation );
    return create_clip_async_op( file, operation );
}

static HRESULT WINAPI clip_statics_CreateFromImageFileAsync( void *iface, IStorageFile *file, TimeSpan duration, void **operation )
{
    TRACE( "iface %p, file %p, operation %p\n", iface, file, operation );
    return create_clip_async_op( file, operation );
}

static const void *media_clip_factory_vtbl[] =
{
    clip_factory_QueryInterface,
    clip_factory_AddRef,
    clip_factory_Release,
    clip_factory_GetIids,
    clip_factory_GetRuntimeClassName,
    clip_factory_GetTrustLevel,
    clip_factory_ActivateInstance,
    clip_statics_CreateFromColor,
    clip_statics_CreateFromFileAsync,
    clip_statics_CreateFromImageFileAsync,
};

IActivationFactory *media_clip_factory = (IActivationFactory *)&clip_factory_obj.lpVtbl;

/* --- media_clip_vector (IVector<MediaClip*>) --- */

struct media_clip_vector
{
    const void *vtbl;
    struct winrt_obj core;
    void **items;
    UINT32 count;
    UINT32 capacity;
};

static void WINAPI media_clip_vector_destroy( struct winrt_obj *obj )
{
    struct media_clip_vector *impl = CONTAINING_RECORD( obj, struct media_clip_vector, core );
    UINT32 i;

    for (i = 0; i < impl->count; i++)
        if (impl->items[i]) IUnknown_Release( (IUnknown *)impl->items[i] );
    free( impl->items );
    free( impl );
}

static HRESULT WINAPI vector_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct media_clip_vector *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI vector_AddRef( void *iface )
{
    struct media_clip_vector *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI vector_Release( void *iface )
{
    struct media_clip_vector *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI vector_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &media_clip_vector_type, c, i );
}
static HRESULT WINAPI vector_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IVector`1<Windows.Media.Editing.MediaClip>", 71, n );
}
static HRESULT WINAPI vector_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT WINAPI vector_GetAt( void *iface, UINT32 index, void **item )
{
    struct media_clip_vector *impl = iface;
    if (index >= impl->count) return E_BOUNDS;
    if (item)
    {
        *item = impl->items[index];
        if (*item) IUnknown_AddRef( (IUnknown *)*item );
    }
    return S_OK;
}

static HRESULT WINAPI vector_get_Size( void *iface, UINT32 *size )
{
    struct media_clip_vector *impl = iface;
    if (size) *size = impl->count;
    return S_OK;
}

static HRESULT WINAPI vector_GetView( void *iface, void **view )
{
    if (view)
    {
        *view = iface;
        vector_AddRef( iface );
    }
    return S_OK;
}

static HRESULT WINAPI vector_IndexOf( void *iface, void *item, UINT32 *index, boolean *found )
{
    struct media_clip_vector *impl = iface;
    UINT32 i;
    for (i = 0; i < impl->count; i++)
    {
        if (impl->items[i] == item)
        {
            if (index) *index = i;
            if (found) *found = TRUE;
            return S_OK;
        }
    }
    if (index) *index = 0;
    if (found) *found = FALSE;
    return S_OK;
}

static HRESULT WINAPI vector_SetAt( void *iface, UINT32 index, void *item )
{
    struct media_clip_vector *impl = iface;
    if (index >= impl->count) return E_BOUNDS;
    if (impl->items[index]) IUnknown_Release( (IUnknown *)impl->items[index] );
    impl->items[index] = item;
    if (item) IUnknown_AddRef( (IUnknown *)item );
    return S_OK;
}

static HRESULT WINAPI vector_InsertAt( void *iface, UINT32 index, void *item )
{
    struct media_clip_vector *impl = iface;
    if (index > impl->count) return E_BOUNDS;
    if (impl->count >= impl->capacity)
    {
        UINT32 cap = max( 8, impl->capacity * 2 );
        void **new_items = realloc( impl->items, cap * sizeof(void *) );
        if (!new_items) return E_OUTOFMEMORY;
        impl->items = new_items;
        impl->capacity = cap;
    }
    memmove( &impl->items[index + 1], &impl->items[index], (impl->count - index) * sizeof(void *) );
    impl->items[index] = item;
    if (item) IUnknown_AddRef( (IUnknown *)item );
    impl->count++;
    return S_OK;
}

static HRESULT WINAPI vector_RemoveAt( void *iface, UINT32 index )
{
    struct media_clip_vector *impl = iface;
    if (index >= impl->count) return E_BOUNDS;
    if (impl->items[index]) IUnknown_Release( (IUnknown *)impl->items[index] );
    memmove( &impl->items[index], &impl->items[index + 1], (impl->count - index - 1) * sizeof(void *) );
    impl->count--;
    return S_OK;
}

static HRESULT WINAPI vector_Append( void *iface, void *item )
{
    struct media_clip_vector *impl = iface;
    return vector_InsertAt( iface, impl->count, item );
}

static HRESULT WINAPI vector_RemoveAtEnd( void *iface )
{
    struct media_clip_vector *impl = iface;
    if (!impl->count) return E_BOUNDS;
    return vector_RemoveAt( iface, impl->count - 1 );
}

static HRESULT WINAPI vector_Clear( void *iface )
{
    struct media_clip_vector *impl = iface;
    UINT32 i;
    for (i = 0; i < impl->count; i++)
        if (impl->items[i]) IUnknown_Release( (IUnknown *)impl->items[i] );
    impl->count = 0;
    return S_OK;
}

static HRESULT WINAPI vector_GetMany( void *iface, UINT32 start, UINT32 capacity, void **items, UINT32 *actual )
{
    struct media_clip_vector *impl = iface;
    UINT32 i, to_copy;
    if (start >= impl->count) { if (actual) *actual = 0; return S_OK; }
    to_copy = min( capacity, impl->count - start );
    for (i = 0; i < to_copy; i++)
    {
        items[i] = impl->items[start + i];
        if (items[i]) IUnknown_AddRef( (IUnknown *)items[i] );
    }
    if (actual) *actual = to_copy;
    return S_OK;
}

static HRESULT WINAPI vector_ReplaceAll( void *iface, UINT32 count, void **items )
{
    vector_Clear( iface );
    while (count--) vector_Append( iface, *items++ );
    return S_OK;
}

static HRESULT WINAPI vector_First( void *iface, void **iterator )
{
    FIXME( "iterator stub\n" );
    if (iterator) *iterator = NULL;
    return S_OK;
}

static const void *media_clip_vector_vtbl[] =
{
    vector_QueryInterface,
    vector_AddRef,
    vector_Release,
    vector_GetIids,
    vector_GetRuntimeClassName,
    vector_GetTrustLevel,
    vector_GetAt,
    vector_get_Size,
    vector_GetView,
    vector_IndexOf,
    vector_SetAt,
    vector_InsertAt,
    vector_RemoveAt,
    vector_Append,
    vector_RemoveAtEnd,
    vector_Clear,
    vector_GetMany,
    vector_ReplaceAll,
    vector_First,
};

HRESULT create_media_clip_vector( void **out )
{
    struct media_clip_vector *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->vtbl = media_clip_vector_vtbl;
    winrt_obj_init_flat( &impl->core, &media_clip_vector_type, &impl->vtbl );
    *out = impl;
    return S_OK;
}

static const struct winrt_flat_face_entry media_clip_faces[] =
{
    { &guid_IMediaClip, offsetof( struct media_clip, vtbl ) },
};
static const struct winrt_type media_clip_type =
{
    "Windows.Media.Editing.MediaClip",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, media_clip_destroy, NULL, 0,
    media_clip_faces, ARRAY_SIZE( media_clip_faces ),
};

static const struct winrt_flat_face_entry clip_async_op_faces[] =
{
    { &guid_IAsyncOperation_MediaClip, offsetof( struct clip_async_op, vtbl_op ) },
    { &IID_IAsyncInfo, offsetof( struct clip_async_op, vtbl_info ) },
};
static const struct winrt_type clip_async_op_type =
{
    "Windows.Foundation.IAsyncOperation`1<Windows.Media.Editing.MediaClip>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    clip_async_op_faces, ARRAY_SIZE( clip_async_op_faces ),
};

static const struct winrt_flat_face_entry media_clip_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct media_raw_factory, lpVtbl ) },
    { &guid_IMediaClipStatics, offsetof( struct media_raw_factory, lpVtbl ) },
};
static const struct winrt_type media_clip_factory_type =
{
    "Windows.Media.Editing.MediaClip",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    media_clip_factory_faces, ARRAY_SIZE( media_clip_factory_faces ),
};

static const struct winrt_flat_face_entry media_clip_vector_faces[] =
{
    { &guid_IVector_MediaClip, offsetof( struct media_clip_vector, vtbl ) },
    { &guid_IIterable_MediaClip, offsetof( struct media_clip_vector, vtbl ) },
};
static const struct winrt_type media_clip_vector_type =
{
    "Windows.Foundation.Collections.IVector`1<Windows.Media.Editing.MediaClip>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, media_clip_vector_destroy, NULL, 0,
    media_clip_vector_faces, ARRAY_SIZE( media_clip_vector_faces ),
};

void editing_clip_init( void )
{
    clip_factory_obj.lpVtbl = media_clip_factory_vtbl;
    winrt_obj_init_flat( &clip_factory_obj.core, &media_clip_factory_type,
                         &clip_factory_obj.lpVtbl );
}
