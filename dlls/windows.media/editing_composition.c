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

static const struct winrt_type media_composition_type;
static const struct winrt_type media_composition_factory_type;

static struct media_raw_factory composition_factory_obj;

static const GUID guid_IMediaCompositionStatics = {0x87a08f04, 0xe32a, 0x45ce, {0x8f, 0x66, 0xa3, 0x0d, 0xf0, 0x76, 0x62, 0x24}};
static const GUID guid_IMediaComposition        = {0x2e06e605, 0xdc71, 0x41d6, {0xb8, 0x37, 0x2d, 0xb1, 0x4a, 0x29, 0x47}};
static const GUID guid_IMediaComposition2       = {0xa59e5372, 0x2366, 0x492c, {0xbe, 0xc8, 0xe6, 0xdf, 0xba, 0x6d, 0x02, 0x81}};

/* --- MediaComposition --- */

struct media_composition
{
    const void *vtbl_comp;
    const void *vtbl_comp2;
    struct winrt_obj core;
    void *clips;
};

static void WINAPI media_composition_destroy( struct winrt_obj *obj )
{
    struct media_composition *impl = CONTAINING_RECORD( obj, struct media_composition, core );

    if (impl->clips) IUnknown_Release( (IUnknown *)impl->clips );
    free( impl );
}

static inline struct media_composition *impl_from_IMediaComposition2( void *iface )
{
    return (struct media_composition *)((BYTE *)iface - sizeof(void *));
}

static HRESULT WINAPI comp_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct media_composition *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI comp_AddRef( void *iface )
{
    struct media_composition *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI comp_Release( void *iface )
{
    struct media_composition *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI comp_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &media_composition_type, c, i );
}
static HRESULT WINAPI comp_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Media.Editing.MediaComposition", 38, n );
}
static HRESULT WINAPI comp_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT WINAPI comp_Clone( void *iface, void **result ) { if (result) *result = iface; comp_AddRef( iface ); return S_OK; }
static HRESULT WINAPI comp_SaveAsync( void *iface, IStorageFile *file, void **op ) { return E_NOTIMPL; }
static HRESULT WINAPI comp_GetThumbnailAsync( void *iface, TimeSpan timeFromStart, INT32 scaledWidth, INT32 scaledHeight, UINT32 framePrecision, void **operation )
{
    TRACE( "iface %p, time %I64d, w %d, h %d, prec %u, op %p\n", iface, timeFromStart.Duration, scaledWidth, scaledHeight, framePrecision, operation );
    return create_thumbnail_async_op( operation );
}
static HRESULT WINAPI comp_GetThumbnailsAsync( void *iface, void *times, INT32 scaledWidth, INT32 scaledHeight, UINT32 framePrecision, void **operation )
{
    return create_thumbnail_async_op( operation );
}
static HRESULT WINAPI comp_RenderToFileAsync( void *iface, IStorageFile *destination, void **op ) { return S_OK; }
static HRESULT WINAPI comp_RenderToFileAsync2( void *iface, IStorageFile *destination, UINT32 trimmingPreference, void **op ) { return S_OK; }
static HRESULT WINAPI comp_RenderToFileAsync3( void *iface, IStorageFile *destination, UINT32 trimmingPreference, void *encodingProfile, void **op ) { return S_OK; }
static HRESULT WINAPI comp_CreateDefaultEncodingProfile( void *iface, void **profile ) { if (profile) *profile = NULL; return S_OK; }
static HRESULT WINAPI comp_GenerateMediaStreamSource( void *iface, void **source ) { if (source) *source = NULL; return S_OK; }
static HRESULT WINAPI comp_GenerateMediaStreamSource2( void *iface, void *encodingProfile, void **source ) { if (source) *source = NULL; return S_OK; }
static HRESULT WINAPI comp_GeneratePreviewMediaStreamSource( void *iface, INT32 scaledWidth, INT32 scaledHeight, void **source ) { if (source) *source = NULL; return S_OK; }
static HRESULT WINAPI comp_get_BackgroundAudioTracks( void *iface, void **value ) { if (value) *value = NULL; return S_OK; }

static HRESULT WINAPI comp_get_Clips( void *iface, void **value )
{
    struct media_composition *impl = iface;
    TRACE( "iface %p, value %p\n", iface, value );
    if (value)
    {
        *value = impl->clips;
        if (*value) IUnknown_AddRef( (IUnknown *)*value );
    }
    return S_OK;
}

static HRESULT WINAPI comp_get_Duration( void *iface, TimeSpan *value ) { if (value) value->Duration = 0; return S_OK; }
static HRESULT WINAPI comp_get_UserData( void *iface, void **value ) { if (value) *value = NULL; return S_OK; }

static const void *media_composition_vtbl[] =
{
    comp_QueryInterface,
    comp_AddRef,
    comp_Release,
    comp_GetIids,
    comp_GetRuntimeClassName,
    comp_GetTrustLevel,
    comp_Clone,
    comp_SaveAsync,
    comp_GetThumbnailAsync,
    comp_GetThumbnailsAsync,
    comp_RenderToFileAsync,
    comp_RenderToFileAsync2,
    comp_RenderToFileAsync3,
    comp_CreateDefaultEncodingProfile,
    comp_GenerateMediaStreamSource,
    comp_GenerateMediaStreamSource2,
    comp_GeneratePreviewMediaStreamSource,
    comp_get_BackgroundAudioTracks,
    comp_get_Clips,
    comp_get_Duration,
    comp_get_UserData,
};

static HRESULT WINAPI comp2_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct media_composition *impl = impl_from_IMediaComposition2( iface );
    return comp_QueryInterface( impl, iid, out );
}
static ULONG WINAPI comp2_AddRef( void *iface )
{
    struct media_composition *impl = impl_from_IMediaComposition2( iface );
    return comp_AddRef( impl );
}
static ULONG WINAPI comp2_Release( void *iface )
{
    struct media_composition *impl = impl_from_IMediaComposition2( iface );
    return comp_Release( impl );
}
static HRESULT WINAPI comp2_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &media_composition_type, c, i );
}
static HRESULT WINAPI comp2_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Media.Editing.MediaComposition", 38, n );
}
static HRESULT WINAPI comp2_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI comp2_get_OverlayLayers( void *iface, void **value ) { if (value) *value = NULL; return S_OK; }

static const void *media_composition2_vtbl[] =
{
    comp2_QueryInterface,
    comp2_AddRef,
    comp2_Release,
    comp2_GetIids,
    comp2_GetRuntimeClassName,
    comp2_GetTrustLevel,
    comp2_get_OverlayLayers,
};

static HRESULT create_media_composition( void **out )
{
    struct media_composition *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->vtbl_comp = media_composition_vtbl;
    impl->vtbl_comp2 = media_composition2_vtbl;
    winrt_obj_init_flat( &impl->core, &media_composition_type, &impl->vtbl_comp );
    create_media_clip_vector( &impl->clips );
    *out = impl;
    return S_OK;
}

/* --- MediaComposition Statics & Factory --- */

static HRESULT WINAPI comp_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct media_raw_factory *impl = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI comp_factory_AddRef( void *iface )
{
    struct media_raw_factory *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI comp_factory_Release( void *iface )
{
    struct media_raw_factory *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI comp_factory_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &media_composition_factory_type, c, i );
}
static HRESULT WINAPI comp_factory_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Media.Editing.MediaComposition", 38, n );
}
static HRESULT WINAPI comp_factory_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT WINAPI comp_factory_ActivateInstance( void *iface, IInspectable **instance )
{
    return create_media_composition( (void **)instance );
}

static HRESULT WINAPI comp_statics_LoadAsync( void *iface, IStorageFile *file, void **op )
{
    return E_NOTIMPL;
}

static const void *media_composition_factory_vtbl[] =
{
    comp_factory_QueryInterface,
    comp_factory_AddRef,
    comp_factory_Release,
    comp_factory_GetIids,
    comp_factory_GetRuntimeClassName,
    comp_factory_GetTrustLevel,
    comp_factory_ActivateInstance,
    comp_statics_LoadAsync,
};

IActivationFactory *media_composition_factory = (IActivationFactory *)&composition_factory_obj.lpVtbl;

static const struct winrt_flat_face_entry media_composition_faces[] =
{
    { &guid_IMediaComposition, offsetof( struct media_composition, vtbl_comp ) },
    { &guid_IMediaComposition2, offsetof( struct media_composition, vtbl_comp2 ) },
};
static const struct winrt_type media_composition_type =
{
    "Windows.Media.Editing.MediaComposition",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, media_composition_destroy, NULL, 0,
    media_composition_faces, ARRAY_SIZE( media_composition_faces ),
};

static const struct winrt_flat_face_entry media_composition_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct media_raw_factory, lpVtbl ) },
    { &guid_IMediaCompositionStatics, offsetof( struct media_raw_factory, lpVtbl ) },
};
static const struct winrt_type media_composition_factory_type =
{
    "Windows.Media.Editing.MediaComposition",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL, NULL, 0,
    media_composition_factory_faces, ARRAY_SIZE( media_composition_factory_faces ),
};

void editing_composition_init( void )
{
    composition_factory_obj.lpVtbl = media_composition_factory_vtbl;
    winrt_obj_init_flat( &composition_factory_obj.core, &media_composition_factory_type,
                         &composition_factory_obj.lpVtbl );
}

void editing_object_init( void )
{
    editing_clip_init();
    editing_composition_init();
}
