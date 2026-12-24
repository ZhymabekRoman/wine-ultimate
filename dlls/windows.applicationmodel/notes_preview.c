/* WinRT Windows.ApplicationModel.Preview.Notes Implementation
 *
 * Copyright (C) 2026 Wine project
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

#include "private.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(appmodel);

static const GUID IID_INotesWindowManagerPreviewStatics =
    { 0x6668cc88, 0x0a8e, 0x4127, { 0xa3, 0x8e, 0x99, 0x54, 0x45, 0x86, 0x8a, 0x78 } };
static const GUID IID_INotesWindowManagerPreview =
    { 0xdc2ac23e, 0x4850, 0x4f13, { 0x9c, 0xc7, 0xff, 0x48, 0x7e, 0xfd, 0xfc, 0xde } };
static const GUID IID_INotesWindowManagerPreview2 =
    { 0xedfe864a, 0x1f54, 0x4b09, { 0x98, 0x23, 0xff, 0x47, 0x7f, 0x6f, 0xa3, 0xbc } };
static const GUID IID_INotesWindowManagerPreviewShowNoteOptions =
    { 0x886b09d6, 0xa6ae, 0x4007, { 0xa5, 0x6d, 0x1c, 0xa7, 0x0c, 0x84, 0xc0, 0xd2 } };
static const GUID IID_IAsyncAction_notes =
    { 0x5a648006, 0x843a, 0x4da9, { 0x86, 0x5b, 0x9d, 0x26, 0xe5, 0xdf, 0xad, 0x7b } };
static const GUID IID_IAsyncInfo_local =
    { 0x00000036, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

struct notes_async_action
{
    const void *vtbl;
    const void *vt_info;
    struct winrt_obj core;
    IUnknown *handler;
};

static void WINAPI notes_async_action_destroy( struct winrt_obj *obj )
{
    struct notes_async_action *impl = CONTAINING_RECORD( obj, struct notes_async_action, core );
    if (impl->handler) IUnknown_Release( impl->handler );
    HeapFree( GetProcessHeap(), 0, impl );
}

static const struct winrt_flat_face_entry notes_async_action_faces[] =
{
    { &IID_IAsyncAction_notes, offsetof( struct notes_async_action, vtbl ) },
    { &IID_IAsyncInfo_local, offsetof( struct notes_async_action, vt_info ) },
};
static const GUID *const notes_async_action_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type notes_async_action_type =
{
    "Windows.Foundation.IAsyncAction",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, notes_async_action_destroy,
    notes_async_action_reject_iids, ARRAY_SIZE( notes_async_action_reject_iids ),
    notes_async_action_faces, ARRAY_SIZE( notes_async_action_faces ),
};

static inline struct notes_async_action *naa_from_vt( void *iface )
{
    return CONTAINING_RECORD( iface, struct notes_async_action, vtbl );
}
static inline struct notes_async_action *naa_from_info( void *iface )
{
    return CONTAINING_RECORD( iface, struct notes_async_action, vt_info );
}

static HRESULT WINAPI naa_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct notes_async_action *impl = naa_from_vt( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI naa_AddRef( void *iface ) { return winrt_obj_addref( &naa_from_vt( iface )->core ); }
static ULONG WINAPI naa_Release( void *iface ) { return winrt_obj_release( &naa_from_vt( iface )->core ); }
static HRESULT WINAPI naa_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &notes_async_action_type, c, i );
}
static HRESULT WINAPI naa_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Foundation.IAsyncAction", 31, n );
}
static HRESULT WINAPI naa_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

typedef HRESULT (WINAPI *naa_handler_invoke_fn)( IUnknown *handler, void *async_info, AsyncStatus status );

static HRESULT WINAPI naa_put_Completed( void *iface, IUnknown *handler )
{
    struct notes_async_action *impl = naa_from_vt( iface );
    IUnknown *old;
    if (handler) IUnknown_AddRef( handler );
    old = InterlockedExchangePointer( (void **)&impl->handler, handler );
    if (old) IUnknown_Release( old );
    if (handler)
    {
        naa_handler_invoke_fn invoke;
        invoke = (naa_handler_invoke_fn)((void **)handler->lpVtbl)[3];
        invoke( handler, &impl->vtbl, Completed );
    }
    return S_OK;
}
static HRESULT WINAPI naa_get_Completed( void *iface, IUnknown **handler )
{
    struct notes_async_action *impl = naa_from_vt( iface );
    if (!handler) return E_POINTER;
    *handler = impl->handler;
    if (*handler) IUnknown_AddRef( *handler );
    return S_OK;
}
static HRESULT WINAPI naa_GetResults( void *iface ) { return S_OK; }

static const void *naa_vtbl[] =
{
    naa_QueryInterface, naa_AddRef, naa_Release,
    naa_GetIids, naa_GetRuntimeClassName, naa_GetTrustLevel,
    naa_put_Completed, naa_get_Completed, naa_GetResults,
};

static HRESULT WINAPI naa_info_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct notes_async_action *impl = naa_from_info( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI naa_info_AddRef( void *iface ) { return winrt_obj_addref( &naa_from_info( iface )->core ); }
static ULONG WINAPI naa_info_Release( void *iface ) { return winrt_obj_release( &naa_from_info( iface )->core ); }
static HRESULT WINAPI naa_info_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI naa_info_get_Status( void *iface, AsyncStatus *s ) { if (s) *s = Completed; return S_OK; }
static HRESULT WINAPI naa_info_get_ErrorCode( void *iface, HRESULT *hr ) { if (hr) *hr = S_OK; return S_OK; }
static HRESULT WINAPI naa_info_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI naa_info_Close( void *iface ) { return S_OK; }

static const void *naa_info_vtbl[] =
{
    naa_info_QueryInterface, naa_info_AddRef, naa_info_Release,
    naa_GetIids, naa_GetRuntimeClassName, naa_GetTrustLevel,
    naa_info_get_Id, naa_info_get_Status, naa_info_get_ErrorCode,
    naa_info_Cancel, naa_info_Close,
};

static HRESULT notes_async_action_create( void **out )
{
    struct notes_async_action *op;
    if (!out) return E_POINTER;
    *out = NULL;
    op = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*op) );
    if (!op) return E_OUTOFMEMORY;
    op->vtbl = naa_vtbl;
    op->vt_info = naa_info_vtbl;
    winrt_obj_init_flat( &op->core, &notes_async_action_type, &op->vtbl );
    *out = &op->vtbl;
    return S_OK;
}

struct notes_manager
{
    const void *vtbl;
    const void *vtbl2;
    struct winrt_obj core;
    LONG next_token;
};

static const struct winrt_flat_face_entry notes_manager_faces[] =
{
    { &IID_INotesWindowManagerPreview, offsetof( struct notes_manager, vtbl ) },
    { &IID_INotesWindowManagerPreview2, offsetof( struct notes_manager, vtbl2 ) },
};
static const GUID *const notes_manager_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type notes_manager_type =
{
    "Windows.ApplicationModel.Preview.Notes.NotesWindowManagerPreview",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, notes_manager_reject_iids, ARRAY_SIZE( notes_manager_reject_iids ),
    notes_manager_faces, ARRAY_SIZE( notes_manager_faces ),
};

static struct notes_manager notes_manager_singleton;

static HRESULT WINAPI nm_QueryInterface( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    return winrt_obj_qi( &notes_manager_singleton.core, notes_manager_singleton.core.base, iid, out );
}
static ULONG WINAPI nm_AddRef( void *iface ) { return winrt_obj_addref( &notes_manager_singleton.core ); }
static ULONG WINAPI nm_Release( void *iface ) { return winrt_obj_release( &notes_manager_singleton.core ); }
static HRESULT WINAPI nm_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &notes_manager_type, c, i );
}
static HRESULT WINAPI nm_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.ApplicationModel.Preview.Notes.NotesWindowManagerPreview", 64, n );
}
static HRESULT WINAPI nm_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT WINAPI nm_get_IsScreenLocked( void *iface, boolean *out ) { if (out) *out = FALSE; return S_OK; }
static HRESULT WINAPI nm_ShowNote( void *iface, INT32 view_id ) { return S_OK; }
static HRESULT WINAPI nm_ShowNoteRelativeTo( void *iface, INT32 view_id, INT32 anchor_id ) { return S_OK; }
static HRESULT WINAPI nm_ShowNoteWithPlacement( void *iface, INT32 view_id, void *buf ) { return S_OK; }
static HRESULT WINAPI nm_HideNote( void *iface, INT32 view_id ) { return S_OK; }
static HRESULT WINAPI nm_GetNotePlacement( void *iface, INT32 view_id, void **buf ) { if (buf) *buf = NULL; return S_OK; }
static HRESULT WINAPI nm_TrySetNoteSize( void *iface, INT32 view_id, Size sz, boolean *out )
{
    if (out) *out = TRUE;
    return S_OK;
}
static HRESULT WINAPI nm_SetFocusToNextView( void *iface ) { return S_OK; }
static HRESULT WINAPI nm_SetNotesThumbnailAsync( void *iface, void *buf, void **out )
{
    return notes_async_action_create( out );
}
static HRESULT WINAPI nm_add_event( void *iface, void *handler, INT64 *token )
{
    if (token) *token = InterlockedIncrement( &notes_manager_singleton.next_token );
    return S_OK;
}
static HRESULT WINAPI nm_remove_event( void *iface, INT64 token ) { return S_OK; }

static const void *nm_vtbl[] =
{
    nm_QueryInterface, nm_AddRef, nm_Release,
    nm_GetIids, nm_GetRuntimeClassName, nm_GetTrustLevel,
    nm_get_IsScreenLocked,
    nm_ShowNote,
    nm_ShowNoteRelativeTo,
    nm_ShowNoteWithPlacement,
    nm_HideNote,
    nm_GetNotePlacement,
    nm_TrySetNoteSize,
    nm_SetFocusToNextView,
    nm_SetNotesThumbnailAsync,
    nm_add_event, nm_remove_event,
    nm_add_event, nm_remove_event,
    nm_add_event, nm_remove_event,
};

static HRESULT WINAPI nm2_ShowNoteRelativeToWithOptions( void *iface, INT32 view_id, INT32 anchor_id, void *opts ) { return S_OK; }
static HRESULT WINAPI nm2_ShowNoteWithPlacementWithOptions( void *iface, INT32 view_id, void *buf, void *opts ) { return S_OK; }
static HRESULT WINAPI nm2_SetFocusToPreviousView( void *iface ) { return S_OK; }
static HRESULT WINAPI nm2_SetThumbnailImageForTaskSwitcherAsync( void *iface, void *bmp, void **out )
{
    return notes_async_action_create( out );
}

static const void *nm2_vtbl[] =
{
    nm_QueryInterface, nm_AddRef, nm_Release,
    nm_GetIids, nm_GetRuntimeClassName, nm_GetTrustLevel,
    nm2_ShowNoteRelativeToWithOptions,
    nm2_ShowNoteWithPlacementWithOptions,
    nm2_SetFocusToPreviousView,
    nm2_SetThumbnailImageForTaskSwitcherAsync,
};

static struct notes_manager notes_manager_singleton =
{
    nm_vtbl,
    nm2_vtbl,
};

struct notes_factory
{
    IActivationFactory IActivationFactory_iface;
    const void *vt_statics;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry notes_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct notes_factory, IActivationFactory_iface ) },
    { &IID_INotesWindowManagerPreviewStatics, offsetof( struct notes_factory, vt_statics ) },
};
static const GUID *const notes_factory_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type notes_factory_type =
{
    "Windows.ApplicationModel.Preview.Notes.NotesWindowManagerPreview",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, notes_factory_reject_iids, ARRAY_SIZE( notes_factory_reject_iids ),
    notes_factory_faces, ARRAY_SIZE( notes_factory_faces ),
};

static struct notes_factory *nf_from_act( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct notes_factory, IActivationFactory_iface );
}
static struct notes_factory *nf_from_stat( void *iface )
{
    return CONTAINING_RECORD( iface, struct notes_factory, vt_statics );
}

static HRESULT WINAPI nf_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct notes_factory *impl = nf_from_act( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI nf_AddRef( IActivationFactory *iface ) { return winrt_obj_addref( &nf_from_act( iface )->core ); }
static ULONG WINAPI nf_Release( IActivationFactory *iface ) { return winrt_obj_release( &nf_from_act( iface )->core ); }
static HRESULT WINAPI nf_GetIids( IActivationFactory *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &notes_factory_type, c, i );
}
static HRESULT WINAPI nf_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.ApplicationModel.Preview.Notes.NotesWindowManagerPreview", 64, n );
}
static HRESULT WINAPI nf_GetTrustLevel( IActivationFactory *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI nf_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    if (out) *out = NULL;
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl nf_vtbl =
{
    nf_QueryInterface, nf_AddRef, nf_Release,
    nf_GetIids, nf_GetRuntimeClassName, nf_GetTrustLevel,
    nf_ActivateInstance,
};

static HRESULT WINAPI ns_QueryInterface( void *iface, REFIID iid, void **out )
{
    return nf_QueryInterface( &nf_from_stat( iface )->IActivationFactory_iface, iid, out );
}
static ULONG WINAPI ns_AddRef( void *iface ) { return nf_AddRef( &nf_from_stat( iface )->IActivationFactory_iface ); }
static ULONG WINAPI ns_Release( void *iface ) { return nf_Release( &nf_from_stat( iface )->IActivationFactory_iface ); }
static HRESULT WINAPI ns_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &notes_factory_type, c, i );
}
static HRESULT WINAPI ns_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.ApplicationModel.Preview.Notes.NotesWindowManagerPreview", 64, n );
}
static HRESULT WINAPI ns_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT WINAPI ns_GetForCurrentApp( void *iface, void **out )
{
    if (!out) return E_POINTER;
    *out = &notes_manager_singleton.vtbl;
    winrt_obj_addref( &notes_manager_singleton.core );
    return S_OK;
}

static const void *ns_vtbl[] =
{
    ns_QueryInterface, ns_AddRef, ns_Release,
    ns_GetIids, ns_GetRuntimeClassName, ns_GetTrustLevel,
    ns_GetForCurrentApp,
};

static struct notes_factory notes_factory_inst =
{
    { &nf_vtbl },
    ns_vtbl,
};
IActivationFactory *notes_preview_factory = &notes_factory_inst.IActivationFactory_iface;

/* NotesWindowManagerPreviewShowNoteOptions */
struct notes_show_options
{
    const void *vtbl;
    struct winrt_obj core;
    boolean show_with_focus;
};

static void WINAPI notes_show_options_destroy( struct winrt_obj *obj )
{
    HeapFree( GetProcessHeap(), 0, CONTAINING_RECORD( obj, struct notes_show_options, core ) );
}

static const struct winrt_flat_face_entry notes_show_options_faces[] =
{
    { &IID_INotesWindowManagerPreviewShowNoteOptions, offsetof( struct notes_show_options, vtbl ) },
};
static const GUID *const notes_show_options_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type notes_show_options_type =
{
    "Windows.ApplicationModel.Preview.Notes.NotesWindowManagerPreviewShowNoteOptions",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, notes_show_options_destroy,
    notes_show_options_reject_iids, ARRAY_SIZE( notes_show_options_reject_iids ),
    notes_show_options_faces, ARRAY_SIZE( notes_show_options_faces ),
};

static inline struct notes_show_options *nso_from_vt( void *iface )
{
    return CONTAINING_RECORD( iface, struct notes_show_options, vtbl );
}

static HRESULT WINAPI nso_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct notes_show_options *impl = nso_from_vt( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI nso_AddRef( void *iface ) { return winrt_obj_addref( &nso_from_vt( iface )->core ); }
static ULONG WINAPI nso_Release( void *iface ) { return winrt_obj_release( &nso_from_vt( iface )->core ); }
static HRESULT WINAPI nso_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &notes_show_options_type, c, i );
}
static HRESULT WINAPI nso_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.ApplicationModel.Preview.Notes.NotesWindowManagerPreviewShowNoteOptions", 79, n );
}
static HRESULT WINAPI nso_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI nso_get_ShowWithFocus( void *iface, boolean *out )
{
    if (out) *out = nso_from_vt( iface )->show_with_focus;
    return S_OK;
}
static HRESULT WINAPI nso_put_ShowWithFocus( void *iface, boolean val )
{
    nso_from_vt( iface )->show_with_focus = val;
    return S_OK;
}

static const void *nso_vtbl[] =
{
    nso_QueryInterface, nso_AddRef, nso_Release,
    nso_GetIids, nso_GetRuntimeClassName, nso_GetTrustLevel,
    nso_get_ShowWithFocus, nso_put_ShowWithFocus,
};

struct notes_show_options_factory_obj
{
    const void *vtbl;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry notes_show_options_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct notes_show_options_factory_obj, vtbl ) },
};
static const GUID *const notes_show_options_factory_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type notes_show_options_factory_type =
{
    "Windows.ApplicationModel.Preview.Notes.NotesWindowManagerPreviewShowNoteOptions",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL,
    notes_show_options_factory_reject_iids, ARRAY_SIZE( notes_show_options_factory_reject_iids ),
    notes_show_options_factory_faces, ARRAY_SIZE( notes_show_options_factory_faces ),
};

static struct notes_show_options_factory_obj nsof_obj;

static HRESULT WINAPI nsof_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct notes_show_options_factory_obj *impl = CONTAINING_RECORD( iface,
                                                                   struct notes_show_options_factory_obj,
                                                                   vtbl );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI nsof_AddRef( IActivationFactory *iface ) { return winrt_obj_addref( &nsof_obj.core ); }
static ULONG WINAPI nsof_Release( IActivationFactory *iface ) { return winrt_obj_release( &nsof_obj.core ); }
static HRESULT WINAPI nsof_GetIids( IActivationFactory *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &notes_show_options_factory_type, c, i );
}
static HRESULT WINAPI nsof_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.ApplicationModel.Preview.Notes.NotesWindowManagerPreviewShowNoteOptions", 79, n );
}
static HRESULT WINAPI nsof_GetTrustLevel( IActivationFactory *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI nsof_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    struct notes_show_options *impl;
    if (!out) return E_POINTER;
    *out = NULL;
    impl = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    impl->vtbl = nso_vtbl;
    winrt_obj_init_flat( &impl->core, &notes_show_options_type, &impl->vtbl );
    *out = (IInspectable *)&impl->vtbl;
    return S_OK;
}

static const struct IActivationFactoryVtbl nsof_vtbl =
{
    nsof_QueryInterface, nsof_AddRef, nsof_Release,
    nsof_GetIids, nsof_GetRuntimeClassName, nsof_GetTrustLevel,
    nsof_ActivateInstance,
};
IActivationFactory *notes_show_options_factory = (IActivationFactory *)&nsof_obj;

void notes_preview_object_init( void )
{
    notes_manager_singleton.next_token = 1;
    winrt_obj_init_flat_refs( &notes_manager_singleton.core, &notes_manager_type,
                              &notes_manager_singleton.vtbl, 1 );
    winrt_obj_init_flat_refs( &notes_factory_inst.core, &notes_factory_type,
                              &notes_factory_inst.IActivationFactory_iface, 1 );
    nsof_obj.vtbl = &nsof_vtbl;
    winrt_obj_init_flat_refs( &nsof_obj.core, &notes_show_options_factory_type, &nsof_obj.vtbl, 1 );
}
