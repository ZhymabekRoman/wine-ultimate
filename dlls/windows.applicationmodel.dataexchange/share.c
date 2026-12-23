/* WinRT DataTransferManager, HtmlFormatHelper, ShareProvider, share options,
 * DragDrop.Core CoreDragDropManager
 *
 * Copyright 2026 Wine Developers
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

/* The DragDrop.Core family (CoreDragDropManager at the end of this file) is
 * declared in include/windows.applicationmodel.datatransfer.dragdrop.core.idl
 * and its window entry point in include/dragdropinterop.idl; the GUIDs are
 * defined in main.c, which owns the dll's WinRT GUID set. */
#define WIDL_using_Windows_Graphics_Imaging
#define WIDL_using_Windows_ApplicationModel_DataTransfer_DragDrop
#define WIDL_using_Windows_ApplicationModel_DataTransfer_DragDrop_Core
#include "windows.graphics.imaging.h"
#include "windows.applicationmodel.datatransfer.dragdrop.h"
#include "windows.applicationmodel.datatransfer.dragdrop.core.h"
#include "dragdropinterop.h"

WINE_DEFAULT_DEBUG_CHANNEL(dataexchange);

/*
 * The share-UI surface of the namespace, which the RoGetActivationFactory
 * route in combase sends here together with the DataPackage/Clipboard
 * classes.  There is no share broker in a prefix, so the manager hands out
 * a manager object whose event points accept registrations, the statics
 * answer S_OK (the share click completes instead of throwing), HtmlFormatHelper
 * round-trips the html-fragment format, and the small activatable option/
 * provider classes keep their fields in memory.
 */

static LONG next_share_token;

static HRESULT share_add_event( EventRegistrationToken *token )
{
    if (!token) return E_POINTER;
    token->value = InterlockedIncrement( &next_share_token );
    return S_OK;
}

/* ------------------------------------------------ DataTransferManager -- */

static const GUID IID_IWeakReference_local =
    { 0x00000037, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const GUID IID_IWeakReferenceSource_local =
    { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

struct dt_manager;

struct dt_manager_weak
{
    const void *vtbl;
    SRWLOCK lock;
    struct winrt_obj core;
    struct dt_manager *target;
};

static void WINAPI dt_manager_weak_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct dt_manager_weak, core ) );
}

static const struct winrt_flat_face_entry dt_manager_weak_faces[] =
{
    { &IID_IWeakReference_local, offsetof( struct dt_manager_weak, vtbl ) },
};
static const struct winrt_type dt_manager_weak_type =
{
    "Windows.Foundation.IWeakReference",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, dt_manager_weak_destroy, NULL, 0,
    dt_manager_weak_faces, ARRAY_SIZE( dt_manager_weak_faces ),
};

struct dt_manager
{
    const void *manager_vtbl;     /* IDataTransferManager at offset 0 */
    const void *manager2_vtbl;    /* IDataTransferManager2 at offset 1 pointer */
    const void *weak_source_vtbl; /* IWeakReferenceSource at offset 2 pointers */
    struct winrt_obj core;
    struct dt_manager_weak *weak;
};

static void WINAPI dt_manager_destroy( struct winrt_obj *obj )
{
    struct dt_manager *impl = CONTAINING_RECORD( obj, struct dt_manager, core );
    struct dt_manager_weak *weak = impl->weak;

    if (weak)
    {
        AcquireSRWLockExclusive( &weak->lock );
        weak->target = NULL;
        ReleaseSRWLockExclusive( &weak->lock );
        winrt_obj_release( &weak->core );
    }
    free( impl );
}

static const struct winrt_flat_face_entry dt_manager_faces[] =
{
    { &IID_IDataTransferManager, offsetof( struct dt_manager, manager_vtbl ) },
    { &IID_IDataTransferManager2, offsetof( struct dt_manager, manager2_vtbl ) },
    { &IID_IWeakReferenceSource_local, offsetof( struct dt_manager, weak_source_vtbl ) },
};
static const struct winrt_type dt_manager_type =
{
    "Windows.ApplicationModel.DataTransfer.DataTransferManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, dt_manager_destroy, NULL, 0,
    dt_manager_faces, ARRAY_SIZE( dt_manager_faces ),
};

static const void *dt_manager_vtbl[];
static const void *dt_manager2_vtbl[];
static const void *dt_manager_weak_source_vtbl[];
static const void *dt_manager_weak_vtbl[];

/* Every interface group of the object shares the IUnknown/entry-point
 * implementations; resolve the object from the group's vtable pointer so one
 * set of method bodies serves every group at its own field offset. */
static struct dt_manager *impl_from_manager_any( const void *iface )
{
    static const void *groups[] = { dt_manager_vtbl, dt_manager2_vtbl, dt_manager_weak_source_vtbl };
    static const int offsets[] = { 0, 1, 2 };
    const void *vtbl = *(const void *const *)iface;
    int i;

    for (i = 0; i < (int)ARRAY_SIZE( groups ); i++)
        if (vtbl == groups[i])
            return (struct dt_manager *)((const BYTE *)iface - offsets[i] * sizeof(void *));
    return (struct dt_manager *)iface;
}

static const WCHAR dt_manager_class[] = L"Windows.ApplicationModel.DataTransfer.DataTransferManager";

static HRESULT WINAPI manager_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct dt_manager *impl = impl_from_manager_any( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, (void *)iface, iid, out );
}

static ULONG WINAPI manager_AddRef( const void *iface )
{
    struct dt_manager *impl = impl_from_manager_any( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI manager_Release( const void *iface )
{
    struct dt_manager *impl = impl_from_manager_any( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI dt_weak_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct dt_manager_weak *weak = iface;

    if (!out) return E_POINTER;
    return winrt_obj_qi( &weak->core, (void *)iface, iid, out );
}

static ULONG WINAPI dt_weak_AddRef( void *iface )
{
    struct dt_manager_weak *weak = iface;
    return winrt_obj_addref( &weak->core );
}

static ULONG WINAPI dt_weak_Release( void *iface )
{
    struct dt_manager_weak *weak = iface;
    return winrt_obj_release( &weak->core );
}

static HRESULT WINAPI dt_weak_Resolve( void *iface, REFIID iid, void **out )
{
    struct dt_manager_weak *weak = iface;
    struct dt_manager *target = NULL;
    HRESULT hr = S_OK;

    if (!out) return E_POINTER;
    *out = NULL;

    AcquireSRWLockShared( &weak->lock );
    if (weak->target)
    {
        LONG cur = weak->target->core.refs;
        while (cur > 0)
        {
            LONG prev = InterlockedCompareExchange( &weak->target->core.refs, cur + 1, cur );
            if (prev == cur)
            {
                target = weak->target;
                break;
            }
            cur = prev;
        }
    }
    ReleaseSRWLockShared( &weak->lock );

    if (target)
    {
        hr = manager_QueryInterface( target, iid, out );
        manager_Release( target );
    }
    return hr;
}

static const void *dt_manager_weak_vtbl[] =
{
    dt_weak_QueryInterface,
    dt_weak_AddRef,
    dt_weak_Release,
    dt_weak_Resolve,
};

static HRESULT WINAPI manager_GetWeakReference( const void *iface, void **weak_ref )
{
    struct dt_manager *impl = impl_from_manager_any( iface );
    struct dt_manager_weak *weak;

    if (!weak_ref) return E_POINTER;
    *weak_ref = NULL;

    weak = impl->weak;
    if (!weak)
    {
        struct dt_manager_weak *created = calloc( 1, sizeof(*created) );
        if (!created) return E_OUTOFMEMORY;
        created->vtbl = dt_manager_weak_vtbl;
        InitializeSRWLock( &created->lock );
        winrt_obj_init_flat( &created->core, &dt_manager_weak_type, &created->vtbl ); /* held by impl */
        created->target = impl;
        weak = InterlockedCompareExchangePointer( (void *volatile *)&impl->weak, created, NULL );
        if (weak) free( created );
        else weak = created;
    }

    winrt_obj_addref( &weak->core );
    *weak_ref = weak;
    return S_OK;
}

static const void *dt_manager_weak_source_vtbl[] =
{
    manager_QueryInterface,
    manager_AddRef,
    manager_Release,
    manager_GetWeakReference,
};

static HRESULT WINAPI manager_GetIids( const void *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &dt_manager_type, iid_count, iids );
}

static HRESULT WINAPI manager_GetRuntimeClassName( const void *iface, HSTRING *class_name )
{
    if (!class_name) return E_POINTER;
    return WindowsCreateString( dt_manager_class, lstrlenW( dt_manager_class ), class_name );
}

static HRESULT WINAPI manager_GetTrustLevel( const void *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

#define MANAGER_EVENT( pfx, name )                                                                   \
    static HRESULT WINAPI pfx##_add_##name( const void *iface, void *handler, EventRegistrationToken *token ) \
    {                                                                                               \
        TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );                        \
        return share_add_event( token );                                                            \
    }                                                                                               \
    static HRESULT WINAPI pfx##_remove_##name( const void *iface, EventRegistrationToken token )    \
    {                                                                                               \
        TRACE( "iface %p, token %s.\n", iface, wine_dbgstr_longlong( token.value ) );               \
        return S_OK;                                                                                \
    }

MANAGER_EVENT( manager, DataRequested )
MANAGER_EVENT( manager, TargetApplicationChosen )
MANAGER_EVENT( manager2, ShareProvidersRequested )

static const void *dt_manager_vtbl[] =
{
    manager_QueryInterface,
    manager_AddRef,
    manager_Release,
    manager_GetIids,
    manager_GetRuntimeClassName,
    manager_GetTrustLevel,
    manager_add_DataRequested,
    manager_remove_DataRequested,
    manager_add_TargetApplicationChosen,
    manager_remove_TargetApplicationChosen,
};

static HRESULT WINAPI manager2_QueryInterface( const void *iface, REFIID iid, void **out )
{
    return manager_QueryInterface( (void *)impl_from_manager_any( iface ), iid, out );
}

static ULONG WINAPI manager2_AddRef( const void *iface )
{
    return manager_AddRef( (void *)impl_from_manager_any( iface ) );
}

static ULONG WINAPI manager2_Release( const void *iface )
{
    return manager_Release( (void *)impl_from_manager_any( iface ) );
}

static const void *dt_manager2_vtbl[] =
{
    manager2_QueryInterface,
    manager2_AddRef,
    manager2_Release,
    manager_GetIids,
    manager_GetRuntimeClassName,
    manager_GetTrustLevel,
    manager2_add_ShareProvidersRequested,
    manager2_remove_ShareProvidersRequested,
};

static struct dt_manager *create_dt_manager( void )
{
    struct dt_manager *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->manager_vtbl = dt_manager_vtbl;
    impl->manager2_vtbl = dt_manager2_vtbl;
    impl->weak_source_vtbl = dt_manager_weak_source_vtbl;
    winrt_obj_init_flat( &impl->core, &dt_manager_type, &impl->manager_vtbl );
    return impl;
}

struct dt_manager_statics
{
    const void *factory_vtbl;   /* IActivationFactory at offset 0 */
    const void *statics_vtbl;   /* IDataTransferManagerStatics at offset 1 pointer */
    const void *statics2_vtbl;  /* IDataTransferManagerStatics2 at offset 2 pointers */
    const void *statics3_vtbl;  /* IDataTransferManagerStatics3 at offset 3 pointers */
    const void *interop_vtbl;   /* IDataTransferManagerInterop at offset 4 pointers */
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry dt_manager_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct dt_manager_statics, factory_vtbl ) },
    { &IID_IDataTransferManagerStatics, offsetof( struct dt_manager_statics, statics_vtbl ) },
    { &IID_IDataTransferManagerStatics2, offsetof( struct dt_manager_statics, statics2_vtbl ) },
    { &IID_IDataTransferManagerStatics3, offsetof( struct dt_manager_statics, statics3_vtbl ) },
    { &IID_IDataTransferManagerInterop, offsetof( struct dt_manager_statics, interop_vtbl ) },
};
static const struct winrt_type dt_manager_statics_type =
{
    "Windows.ApplicationModel.DataTransfer.DataTransferManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    dt_manager_statics_faces, ARRAY_SIZE( dt_manager_statics_faces ),
};

static const void *dt_manager_factory_vtbl[];
static const void *dt_manager_statics_vtbl[];
static const void *dt_manager_statics2_vtbl[];
static const void *dt_manager_statics3_vtbl[];
static const void *dt_manager_interop_vtbl[];

/* Every interface group of the object shares the IUnknown/entry-point
 * implementations; resolve the object from the group's vtable pointer so one
 * set of method bodies serves every group at its own field offset. */
static struct dt_manager_statics *impl_from_dtstatics_any( const void *iface )
{
    static const void *groups[] = { dt_manager_factory_vtbl, dt_manager_statics_vtbl, dt_manager_statics2_vtbl, dt_manager_statics3_vtbl, dt_manager_interop_vtbl };
    static const int offsets[] = { 0, 1, 2, 3, 4 };
    const void *vtbl = *(const void *const *)iface;
    int i;

    for (i = 0; i < (int)ARRAY_SIZE( groups ); i++)
        if (vtbl == groups[i])
            return (struct dt_manager_statics *)((const BYTE *)iface - offsets[i] * sizeof(void *));
    return (struct dt_manager_statics *)iface;
}

static HRESULT WINAPI dtstatics_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct dt_manager_statics *impl = impl_from_dtstatics_any( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, (void *)iface, iid, out );
}

static ULONG WINAPI dtstatics_AddRef( const void *iface )
{
    struct dt_manager_statics *impl = impl_from_dtstatics_any( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI dtstatics_Release( const void *iface )
{
    struct dt_manager_statics *impl = impl_from_dtstatics_any( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI dtstatics_GetIids( const void *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &dt_manager_statics_type, iid_count, iids );
}

static HRESULT WINAPI dtstatics_GetRuntimeClassName( const void *iface, HSTRING *class_name )
{
    if (!class_name) return E_POINTER;
    return WindowsCreateString( dt_manager_class, lstrlenW( dt_manager_class ), class_name );
}

static HRESULT WINAPI dtstatics_GetTrustLevel( const void *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI dtstatics_ActivateInstance( const void *iface, void **instance )
{
    TRACE( "iface %p, instance %p.\n", iface, instance );
    return E_FAIL;
}

static const void *dt_manager_factory_vtbl[] =
{
    dtstatics_QueryInterface,
    dtstatics_AddRef,
    dtstatics_Release,
    dtstatics_GetIids,
    dtstatics_GetRuntimeClassName,
    dtstatics_GetTrustLevel,
    dtstatics_ActivateInstance,
};

static HRESULT WINAPI dts1_QueryInterface( const void *iface, REFIID iid, void **out )
{
    return dtstatics_QueryInterface( (void *)impl_from_dtstatics_any( iface ), iid, out );
}

static ULONG WINAPI dts1_AddRef( const void *iface )
{
    return dtstatics_AddRef( (void *)impl_from_dtstatics_any( iface ) );
}

static ULONG WINAPI dts1_Release( const void *iface )
{
    return dtstatics_Release( (void *)impl_from_dtstatics_any( iface ) );
}

static HRESULT WINAPI dts2_QueryInterface( const void *iface, REFIID iid, void **out )
{
    return dtstatics_QueryInterface( (void *)impl_from_dtstatics_any( iface ), iid, out );
}

static ULONG WINAPI dts2_AddRef( const void *iface )
{
    return dtstatics_AddRef( (void *)impl_from_dtstatics_any( iface ) );
}

static ULONG WINAPI dts2_Release( const void *iface )
{
    return dtstatics_Release( (void *)impl_from_dtstatics_any( iface ) );
}

static HRESULT WINAPI dts3_QueryInterface( const void *iface, REFIID iid, void **out )
{
    return dtstatics_QueryInterface( (void *)impl_from_dtstatics_any( iface ), iid, out );
}

static ULONG WINAPI dts3_AddRef( const void *iface )
{
    return dtstatics_AddRef( (void *)impl_from_dtstatics_any( iface ) );
}

static ULONG WINAPI dts3_Release( const void *iface )
{
    return dtstatics_Release( (void *)impl_from_dtstatics_any( iface ) );
}

static HRESULT WINAPI dti_QueryInterface( const void *iface, REFIID iid, void **out )
{
    return dtstatics_QueryInterface( (void *)impl_from_dtstatics_any( iface ), iid, out );
}

static ULONG WINAPI dti_AddRef( const void *iface )
{
    return dtstatics_AddRef( (void *)impl_from_dtstatics_any( iface ) );
}

static ULONG WINAPI dti_Release( const void *iface )
{
    return dtstatics_Release( (void *)impl_from_dtstatics_any( iface ) );
}

static HRESULT WINAPI dtstatics_ShowShareUI( const void *iface )
{
    /* No share broker: the click completes without a flyout, so the app's
     * share path returns from ShowShareUI normally instead of throwing. */
    TRACE( "iface %p.\n", iface );
    return S_OK;
}

static HRESULT WINAPI dtstatics_GetForCurrentView( const void *iface, void **result )
{
    struct dt_manager *manager;

    TRACE( "iface %p, result %p.\n", iface, result );

    if (!result) return E_POINTER;
    if (!(manager = create_dt_manager() )) return E_OUTOFMEMORY;
    *result = (void *)manager;
    return S_OK;
}

static const void *dt_manager_statics_vtbl[] =
{
    dts1_QueryInterface,
    dts1_AddRef,
    dts1_Release,
    dtstatics_GetIids,
    dtstatics_GetRuntimeClassName,
    dtstatics_GetTrustLevel,
    dtstatics_ShowShareUI,
    dtstatics_GetForCurrentView,
};

static HRESULT WINAPI dtstatics2_IsSupported( const void *iface, BOOLEAN *result )
{
    TRACE( "iface %p, result %p.\n", iface, result );

    if (!result) return E_POINTER;
    *result = TRUE;
    return S_OK;
}

static const void *dt_manager_statics2_vtbl[] =
{
    dts2_QueryInterface,
    dts2_AddRef,
    dts2_Release,
    dtstatics_GetIids,
    dtstatics_GetRuntimeClassName,
    dtstatics_GetTrustLevel,
    dtstatics2_IsSupported,
};

static HRESULT WINAPI dtstatics3_ShowShareUIWithOptions( const void *iface, void *options )
{
    TRACE( "iface %p, options %p.\n", iface, options );
    return S_OK;
}

static const void *dt_manager_statics3_vtbl[] =
{
    dts3_QueryInterface,
    dts3_AddRef,
    dts3_Release,
    dtstatics_GetIids,
    dtstatics_GetRuntimeClassName,
    dtstatics_GetTrustLevel,
    dtstatics3_ShowShareUIWithOptions,
};

static HRESULT WINAPI dtinterop_GetForWindow( const void *iface, HWND app_window, REFIID iid, void **result )
{
    struct dt_manager *manager;
    HRESULT hr;

    TRACE( "iface %p, app_window %p, iid %s, result %p.\n", iface, app_window, debugstr_guid( iid ), result );

    if (!result) return E_POINTER;
    if (!(manager = create_dt_manager() )) return E_OUTOFMEMORY;
    hr = manager_QueryInterface( (void *)manager, iid, result );
    manager_Release( (void *)manager );
    return hr;
}

static HRESULT WINAPI dtinterop_ShowShareUIForWindow( const void *iface, HWND app_window )
{
    TRACE( "iface %p, app_window %p.\n", iface, app_window );
    return S_OK;
}

static const void *dt_manager_interop_vtbl[] =
{
    dti_QueryInterface,
    dti_AddRef,
    dti_Release,
    dtinterop_GetForWindow,
    dtinterop_ShowShareUIForWindow,
};

static struct dt_manager_statics dt_manager_statics =
{
    .factory_vtbl = dt_manager_factory_vtbl,
    .statics_vtbl = dt_manager_statics_vtbl,
    .statics2_vtbl = dt_manager_statics2_vtbl,
    .statics3_vtbl = dt_manager_statics3_vtbl,
    .interop_vtbl = dt_manager_interop_vtbl,
};

IActivationFactory *data_transfer_manager_factory = (IActivationFactory *)&dt_manager_statics;

/* -------------------------------------------------- HtmlFormatHelper --- */

/*
 * CreateHtmlFormat wraps the fragment into the canonical html-format string
 * (the Location/Version/offset header plus the html body, with the
 * StartFragment/EndFragment offsets pointing at the fragment text itself);
 * GetStaticFragment reads those offsets back, so the pair round-trips.
 */

static const WCHAR html_format_prefix[] =
    L"Location: data:text/html,<span id=\"selection\">&#x000A;</span><br>\r\n"
    L"Version:1.0\r\nStartHTML:0000000070\r\nEndHTML:%010u\r\nStartFragment:%010u\r\nEndFragment:%010u\r\n";
static const WCHAR html_body_prefix[] = L"<html><body><!--StartFragment-->";
static const WCHAR html_body_suffix[] = L"<!--EndFragment--></body></html>";

struct html_helper_statics
{
    const void *factory_vtbl;
    const void *statics_vtbl;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry html_helper_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct html_helper_statics, factory_vtbl ) },
    { &IID_IHtmlFormatHelperStatics, offsetof( struct html_helper_statics, statics_vtbl ) },
};
static const struct winrt_type html_helper_statics_type =
{
    "Windows.ApplicationModel.DataTransfer.HtmlFormatHelper",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    html_helper_statics_faces, ARRAY_SIZE( html_helper_statics_faces ),
};

static inline struct html_helper_statics *impl_from_html_factory( const void *iface )
{
    return (struct html_helper_statics *)iface;
}

static const WCHAR html_helper_class[] = L"Windows.ApplicationModel.DataTransfer.HtmlFormatHelper";

static HRESULT WINAPI htmlstatics_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct html_helper_statics *impl = impl_from_html_factory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, (void *)iface, iid, out );
}

static ULONG WINAPI htmlstatics_AddRef( const void *iface )
{
    struct html_helper_statics *impl = impl_from_html_factory( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI htmlstatics_Release( const void *iface )
{
    struct html_helper_statics *impl = impl_from_html_factory( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI htmlstatics_GetIids( const void *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &html_helper_statics_type, iid_count, iids );
}

static HRESULT WINAPI htmlstatics_GetRuntimeClassName( const void *iface, HSTRING *class_name )
{
    if (!class_name) return E_POINTER;
    return WindowsCreateString( html_helper_class, lstrlenW( html_helper_class ), class_name );
}

static HRESULT WINAPI htmlstatics_GetTrustLevel( const void *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI htmlstatics_ActivateInstance( const void *iface, void **instance )
{
    TRACE( "iface %p, instance %p.\n", iface, instance );
    return E_FAIL;
}

static const void *html_helper_factory_vtbl[] =
{
    htmlstatics_QueryInterface,
    htmlstatics_AddRef,
    htmlstatics_Release,
    htmlstatics_GetIids,
    htmlstatics_GetRuntimeClassName,
    htmlstatics_GetTrustLevel,
    htmlstatics_ActivateInstance,
};

static HRESULT WINAPI htmls_QueryInterface( const void *iface, REFIID iid, void **out )
{
    return htmlstatics_QueryInterface( (void *)((const BYTE *)iface - sizeof(void *)), iid, out );
}

static ULONG WINAPI htmls_AddRef( const void *iface )
{
    return htmlstatics_AddRef( (void *)((const BYTE *)iface - sizeof(void *)) );
}

static ULONG WINAPI htmls_Release( const void *iface )
{
    return htmlstatics_Release( (void *)((const BYTE *)iface - sizeof(void *)) );
}

static HRESULT WINAPI htmlstatics_GetStaticFragment( const void *iface, HSTRING html_format,
                                                     HSTRING *html_fragment )
{
    static const WCHAR start_marker[] = L"StartFragment:";
    static const WCHAR end_marker[] = L"EndFragment:";
    const WCHAR *raw = WindowsGetStringRawBuffer( html_format, NULL );
    const WCHAR *start, *end;
    UINT32 start_offset = 0, end_offset = 0, len;
    ULONG i;

    TRACE( "iface %p, html_format %s, html_fragment %p.\n", iface, debugstr_hstring( html_format ), html_fragment );

    if (!html_fragment) return E_POINTER;
    if (!raw) return E_INVALIDARG;

    len = lstrlenW( raw );

    if ((start = wcsstr( raw, start_marker )) && (end = wcsstr( raw, end_marker )) && start < end)
    {
        start += ARRAY_SIZE( start_marker ) - 1;
        end += ARRAY_SIZE( end_marker ) - 1;
        for (i = 0; i < 10 && start[i] >= L'0' && start[i] <= L'9'; i++)
            start_offset = start_offset * 10 + (start[i] - L'0');
        for (i = 0; i < 10 && end[i] >= L'0' && end[i] <= L'9'; i++)
            end_offset = end_offset * 10 + (end[i] - L'0');
    }

    if (!end_offset || start_offset >= end_offset || end_offset > len)
        return WindowsCreateString( raw, len, html_fragment ); /* foreign input: hand it back */

    return WindowsCreateString( raw + start_offset, end_offset - start_offset, html_fragment );
}

static HRESULT WINAPI htmlstatics_CreateHtmlFormat( const void *iface, HSTRING html_fragment,
                                                    HSTRING *html_format )
{
    const WCHAR *fragment = WindowsGetStringRawBuffer( html_fragment, NULL );
    WCHAR header[512], *buffer;
    UINT32 header_len, fragment_len, start_fragment, end_fragment, end_html;
    HRESULT hr;

    TRACE( "iface %p, html_fragment %s, html_format %p.\n", iface, debugstr_hstring( html_fragment ), html_format );

    if (!html_format) return E_POINTER;
    *html_format = NULL;
    if (!fragment) return E_INVALIDARG;

    /* Format once with zero offsets: every placeholder renders ten digits,
     * so the header length is stable and the real offsets can be computed. */
    swprintf( header, ARRAY_SIZE( header ), html_format_prefix, 0u, 0u, 0u );
    header_len = lstrlenW( header );
    fragment_len = lstrlenW( fragment );
    start_fragment = header_len + (UINT32)lstrlenW( html_body_prefix );
    end_fragment = start_fragment + fragment_len;
    end_html = end_fragment + (UINT32)lstrlenW( html_body_suffix );

    swprintf( header, ARRAY_SIZE( header ), html_format_prefix, end_html, start_fragment, end_fragment );
    if (lstrlenW( header ) != header_len) return E_UNEXPECTED;

    if (!(buffer = calloc( header_len + end_html + 1, sizeof(WCHAR) ))) return E_OUTOFMEMORY;

    wcscpy( buffer, header );
    wcscpy( buffer + header_len, html_body_prefix );
    wcscpy( buffer + header_len + (UINT32)lstrlenW( html_body_prefix ), fragment );
    wcscpy( buffer + end_fragment, html_body_suffix );

    hr = WindowsCreateString( buffer, end_html, html_format );
    free( buffer );
    return hr;
}

static const void *html_helper_statics_vtbl[] =
{
    htmls_QueryInterface,
    htmls_AddRef,
    htmls_Release,
    htmlstatics_GetIids,
    htmlstatics_GetRuntimeClassName,
    htmlstatics_GetTrustLevel,
    htmlstatics_GetStaticFragment,
    htmlstatics_CreateHtmlFormat,
};

static struct html_helper_statics html_helper_statics =
{
    .factory_vtbl = html_helper_factory_vtbl,
    .statics_vtbl = html_helper_statics_vtbl,
};

IActivationFactory *html_format_helper_factory = (IActivationFactory *)&html_helper_statics;

/* ------------------------------------------------------ ShareProvider -- */

struct share_provider
{
    const void *provider_vtbl;
    struct winrt_obj core;
    HSTRING title;
    void *display_icon;
    __x_ABI_CWindows_CUI_CColor background_color;
    IInspectable *tag;
};

static void WINAPI share_provider_destroy( struct winrt_obj *obj )
{
    struct share_provider *impl = CONTAINING_RECORD( obj, struct share_provider, core );

    WindowsDeleteString( impl->title );
    if (impl->display_icon) IUnknown_Release( (IUnknown *)impl->display_icon );
    if (impl->tag) IInspectable_Release( impl->tag );
    free( impl );
}

static const struct winrt_flat_face_entry share_provider_faces[] =
{
    { &IID_IShareProvider, offsetof( struct share_provider, provider_vtbl ) },
};
static const struct winrt_type share_provider_type =
{
    "Windows.ApplicationModel.DataTransfer.ShareProvider",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, share_provider_destroy, NULL, 0,
    share_provider_faces, ARRAY_SIZE( share_provider_faces ),
};

static inline struct share_provider *impl_from_provider( const void *iface )
{
    return (struct share_provider *)iface;
}

static const WCHAR share_provider_class[] = L"Windows.ApplicationModel.DataTransfer.ShareProvider";

static HRESULT WINAPI provider_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct share_provider *impl = impl_from_provider( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, (void *)iface, iid, out );
}

static ULONG WINAPI provider_AddRef( const void *iface )
{
    struct share_provider *impl = impl_from_provider( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI provider_Release( const void *iface )
{
    struct share_provider *impl = impl_from_provider( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI provider_GetIids( const void *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &share_provider_type, iid_count, iids );
}

static HRESULT WINAPI provider_GetRuntimeClassName( const void *iface, HSTRING *class_name )
{
    if (!class_name) return E_POINTER;
    return WindowsCreateString( share_provider_class, lstrlenW( share_provider_class ), class_name );
}

static HRESULT WINAPI provider_GetTrustLevel( const void *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI provider_get_Title( const void *iface, HSTRING *value )
{
    struct share_provider *impl = impl_from_provider( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->title, value );
}

static HRESULT WINAPI provider_get_DisplayIcon( const void *iface, void **value )
{
    struct share_provider *impl = impl_from_provider( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->display_icon;
    if (*value) IUnknown_AddRef( (IUnknown *)*value );
    return S_OK;
}

static HRESULT WINAPI provider_get_BackgroundColor( const void *iface, __x_ABI_CWindows_CUI_CColor *value )
{
    struct share_provider *impl = impl_from_provider( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->background_color;
    return S_OK;
}

static HRESULT WINAPI provider_get_Tag( const void *iface, void **value )
{
    struct share_provider *impl = impl_from_provider( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->tag;
    if (*value) IInspectable_AddRef( *value );
    return S_OK;
}

static HRESULT WINAPI provider_put_Tag( const void *iface, void *value )
{
    struct share_provider *impl = impl_from_provider( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (value) IInspectable_AddRef( (IInspectable *)value );
    if (impl->tag) IInspectable_Release( impl->tag );
    impl->tag = (IInspectable *)value;
    return S_OK;
}

static const void *share_provider_vtbl[] =
{
    provider_QueryInterface,
    provider_AddRef,
    provider_Release,
    provider_GetIids,
    provider_GetRuntimeClassName,
    provider_GetTrustLevel,
    provider_get_Title,
    provider_get_DisplayIcon,
    provider_get_BackgroundColor,
    provider_get_Tag,
    provider_put_Tag,
};

struct share_provider_factory
{
    const void *factory_vtbl;
    const void *provider_factory_vtbl;   /* IShareProviderFactory at offset 1 pointer */
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry share_provider_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct share_provider_factory, factory_vtbl ) },
    { &IID_IShareProviderFactory, offsetof( struct share_provider_factory, provider_factory_vtbl ) },
};
static const struct winrt_type share_provider_factory_type =
{
    "Windows.ApplicationModel.DataTransfer.ShareProvider",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    share_provider_factory_faces, ARRAY_SIZE( share_provider_factory_faces ),
};

static inline struct share_provider_factory *impl_from_sp_factory( const void *iface )
{
    return (struct share_provider_factory *)iface;
}

static HRESULT WINAPI spfactory_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct share_provider_factory *impl = impl_from_sp_factory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, (void *)iface, iid, out );
}

static ULONG WINAPI spfactory_AddRef( const void *iface )
{
    struct share_provider_factory *impl = impl_from_sp_factory( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI spfactory_Release( const void *iface )
{
    struct share_provider_factory *impl = impl_from_sp_factory( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI spfactory_GetIids( const void *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &share_provider_factory_type, iid_count, iids );
}

static HRESULT WINAPI spfactory_GetRuntimeClassName( const void *iface, HSTRING *class_name )
{
    if (!class_name) return E_POINTER;
    return WindowsCreateString( share_provider_class, lstrlenW( share_provider_class ), class_name );
}

static HRESULT WINAPI spfactory_GetTrustLevel( const void *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI spfactory_ActivateInstance( const void *iface, void **instance )
{
    TRACE( "iface %p, instance %p.\n", iface, instance );
    return E_FAIL;
}

static const void *share_provider_factory_vtbl[] =
{
    spfactory_QueryInterface,
    spfactory_AddRef,
    spfactory_Release,
    spfactory_GetIids,
    spfactory_GetRuntimeClassName,
    spfactory_GetTrustLevel,
    spfactory_ActivateInstance,
};

static HRESULT WINAPI spf_QueryInterface( const void *iface, REFIID iid, void **out )
{
    return spfactory_QueryInterface( (void *)((const BYTE *)iface - sizeof(void *)), iid, out );
}

static ULONG WINAPI spf_AddRef( const void *iface )
{
    return spfactory_AddRef( (void *)((const BYTE *)iface - sizeof(void *)) );
}

static ULONG WINAPI spf_Release( const void *iface )
{
    return spfactory_Release( (void *)((const BYTE *)iface - sizeof(void *)) );
}

static HRESULT WINAPI spfactory_Create( const void *iface, HSTRING title, void *display_icon,
                                        __x_ABI_CWindows_CUI_CColor background_color, void *handler, void **result )
{
    struct share_provider *impl;

    TRACE( "iface %p, title %s, display_icon %p, handler %p, result %p.\n", iface, debugstr_hstring( title ),
           display_icon, handler, result );

    if (!result) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;

    impl->provider_vtbl = share_provider_vtbl;
    winrt_obj_init_flat( &impl->core, &share_provider_type, &impl->provider_vtbl );
    impl->background_color = background_color;
    if (title) WindowsDuplicateString( title, &impl->title );
    if (display_icon) IUnknown_AddRef( (IUnknown *)display_icon );
    impl->display_icon = display_icon;

    *result = (void *)impl;
    return S_OK;
}

static const void *share_provider_factory_provider_vtbl[] =
{
    spf_QueryInterface,
    spf_AddRef,
    spf_Release,
    spfactory_Create,
};

static struct share_provider_factory the_share_provider_factory =
{
    .factory_vtbl = share_provider_factory_vtbl,
    .provider_factory_vtbl = share_provider_factory_provider_vtbl,
};

IActivationFactory *share_provider_factory = (IActivationFactory *)&the_share_provider_factory;

/* ------------------------------------------------------ ShareUIOptions,
 * --------------------------------------------------- ClipboardContentOptions */

struct simple_options
{
    const void *vtable;
    struct winrt_obj core;
    const WCHAR *class_name;
    BOOL is_share_ui;
    union
    {
        struct
        {
            ShareUITheme theme;
        } share_ui;
        struct
        {
            BOOLEAN roamable, history;
            struct dataexchange_vector *roaming_formats, *history_formats;
        } clipboard;
    } u;
};

static void WINAPI simple_options_destroy( struct winrt_obj *obj )
{
    struct simple_options *impl = CONTAINING_RECORD( obj, struct simple_options, core );

    if (impl->u.clipboard.roaming_formats) vector_release( impl->u.clipboard.roaming_formats );
    if (impl->u.clipboard.history_formats) vector_release( impl->u.clipboard.history_formats );
    free( impl );
}

static const struct winrt_flat_face_entry simple_options_faces[] =
{
    { NULL, offsetof( struct simple_options, vtable ) },
};
static const struct winrt_type simple_options_type =
{
    "Windows.ApplicationModel.DataTransfer.Options",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, simple_options_destroy, NULL, 0,
    simple_options_faces, ARRAY_SIZE( simple_options_faces ),
};

static inline struct simple_options *impl_from_options( const void *iface )
{
    return (struct simple_options *)iface;
}

static const WCHAR share_ui_options_class[] = L"Windows.ApplicationModel.DataTransfer.ShareUIOptions";
static const WCHAR clipboard_options_class[] = L"Windows.ApplicationModel.DataTransfer.ClipboardContentOptions";

static HRESULT WINAPI options_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct simple_options *impl = impl_from_options( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;

    if (impl->is_share_ui ? IsEqualGUID( iid, &IID_IShareUIOptions )
                          : IsEqualGUID( iid, &IID_IClipboardContentOptions ))
    {
        *out = (void *)impl;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }

    return winrt_obj_qi( &impl->core, (void *)iface, iid, out );
}

static ULONG WINAPI options_AddRef( const void *iface )
{
    struct simple_options *impl = impl_from_options( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI options_Release( const void *iface )
{
    struct simple_options *impl = impl_from_options( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI options_GetIids( const void *iface, ULONG *iid_count, IID **iids )
{
    struct simple_options *impl = impl_from_options( iface );
    const IID *id = impl->is_share_ui ? &IID_IShareUIOptions : &IID_IClipboardContentOptions;
    IID *array;

    if (!iid_count || !iids) return E_POINTER;
    *iid_count = 0;
    *iids = NULL;
    if (!(array = CoTaskMemAlloc( sizeof(*array) ))) return E_OUTOFMEMORY;
    array[0] = *id;
    *iid_count = 1;
    *iids = array;
    return S_OK;
}

static HRESULT WINAPI options_GetRuntimeClassName( const void *iface, HSTRING *class_name )
{
    struct simple_options *impl = impl_from_options( iface );

    if (!class_name) return E_POINTER;
    return WindowsCreateString( impl->class_name, lstrlenW( impl->class_name ), class_name );
}

static HRESULT WINAPI options_GetTrustLevel( const void *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI options_get_Theme( const void *iface, ShareUITheme *value )
{
    struct simple_options *impl = impl_from_options( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->u.share_ui.theme;
    return S_OK;
}

static HRESULT WINAPI options_put_Theme( const void *iface, ShareUITheme value )
{
    struct simple_options *impl = impl_from_options( iface );

    TRACE( "iface %p, value %u.\n", iface, value );
    impl->u.share_ui.theme = value;
    return S_OK;
}

static const void *share_ui_options_vtbl[] =
{
    options_QueryInterface,
    options_AddRef,
    options_Release,
    options_GetIids,
    options_GetRuntimeClassName,
    options_GetTrustLevel,
    options_get_Theme,
    options_put_Theme,
};

static HRESULT WINAPI coptions_get_IsRoamable( const void *iface, BOOLEAN *value )
{
    struct simple_options *impl = impl_from_options( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->u.clipboard.roamable;
    return S_OK;
}

static HRESULT WINAPI coptions_put_IsRoamable( const void *iface, BOOLEAN value )
{
    struct simple_options *impl = impl_from_options( iface );

    TRACE( "iface %p, value %d.\n", iface, value );
    impl->u.clipboard.roamable = value;
    return S_OK;
}

static HRESULT WINAPI coptions_get_IsAllowedInHistory( const void *iface, BOOLEAN *value )
{
    struct simple_options *impl = impl_from_options( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->u.clipboard.history;
    return S_OK;
}

static HRESULT WINAPI coptions_put_IsAllowedInHistory( const void *iface, BOOLEAN value )
{
    struct simple_options *impl = impl_from_options( iface );

    TRACE( "iface %p, value %d.\n", iface, value );
    impl->u.clipboard.history = value;
    return S_OK;
}

static HRESULT WINAPI coptions_get_RoamingFormats( const void *iface, void **value )
{
    struct simple_options *impl = impl_from_options( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = vector_iface( impl->u.clipboard.roaming_formats );
    vector_add_ref( impl->u.clipboard.roaming_formats );
    return S_OK;
}

static HRESULT WINAPI coptions_get_HistoryFormats( const void *iface, void **value )
{
    struct simple_options *impl = impl_from_options( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = vector_iface( impl->u.clipboard.history_formats );
    vector_add_ref( impl->u.clipboard.history_formats );
    return S_OK;
}

static const void *clipboard_content_options_vtbl[] =
{
    options_QueryInterface,
    options_AddRef,
    options_Release,
    options_GetIids,
    options_GetRuntimeClassName,
    options_GetTrustLevel,
    coptions_get_IsRoamable,
    coptions_put_IsRoamable,
    coptions_get_IsAllowedInHistory,
    coptions_put_IsAllowedInHistory,
    coptions_get_RoamingFormats,
    coptions_get_HistoryFormats,
};


/* --------------------------------------------------------- DragDrop.Core -- */

/*
 * CoreDragDropManager, the class of the Windows.ApplicationModel.DataTransfer.
 * DragDrop.Core namespace that this dll hosts.  The WinAppSDK client
 * (Microsoft.UI.Input.dll, with Microsoft.ui.xaml.dll for the statics)
 * activates the class and queries the *factory* for
 * ICoreDragDropManagerStatics (0x9542fdca-da12-4c1c-8d06-041db29733c3,
 * GetForCurrentView) and for IDragDropManagerInterop
 * (0x5ad8cba7-4c01-4dac-9074-827894292d63, GetForWindow) - the packed IIDs of
 * all three of ICoreDragDropManager (0x7d56d344-8464-4faf-aa49-37ea6e2d7bd1),
 * IDragDropManagerInterop and ICoreDropOperationTarget are present in
 * Microsoft.UI.Input.dll, the statics IID in Microsoft.ui.xaml.dll - and
 * queries the manager it gets back for ICoreDragDropManager to register its
 * TargetRequested handler.  The previous stand-in answered none of that: its
 * QueryInterface ended in E_NOINTERFACE (0x80004002), which is exactly the
 * code the .NET Native projection hands to RaiseFailFastException at startup.
 *
 * Everything below is the shape include/windows.applicationmodel.datatransfer.
 * dragdrop.core.idl and include/dragdropinterop.idl declare.  The contract
 * The statics answer GetForCurrentView and GetForCoreWindow (the WinUI
 * desktop route; the CoreWindow parameter is not recorded, the manager
 * answers for the window it was created for) and the manager hands out one
 * CoreDragDropTarget, an ICoreDropOperationTarget whose session methods
 * complete synchronously with DataPackageOperation_Copy.  The window entry
 * point IDragDropManagerInterop::GetForWindow takes the HWND.
 * ICoreDropOperationTarget, its event args,
 * CoreDragInfo and CoreDragUIOverride stay E_NOINTERFACE on the manager, as
 * Windows answers them: those objects only take part in a live drag session,
 * which has no orchestrator in a prefix, and in the TargetRequested flow the
 * target is the client's own object, handed to us.
 *
 * The event points store the delegate and produce an increasing, never-zero
 * EventRegistrationToken; remove accepts any token and is idempotent, as the
 * projections tolerate.
 */

static LONG next_core_ddm_token = 1;   /* InterlockedIncrement: first token 2, never 0 */

#define CORE_DDM_MAX_HANDLERS 8

struct core_dd_target;
static ULONG WINAPI cddt_Release( const void *iface );

struct core_ddm_registration
{
    IUnknown *handler;                 /* owned; NULL = free slot */
    EventRegistrationToken token;
};

struct core_ddm
{
    const void *manager_vtbl;   /* ICoreDragDropManager at offset 0 */
    struct winrt_obj core;
    HWND hwnd;                  /* the window GetForWindow created this manager for */
    BOOLEAN concurrent;         /* AreConcurrentOperationsEnabled, TRUE as on Windows */
    struct core_ddm_registration handlers[CORE_DDM_MAX_HANDLERS];
    struct core_dd_target *target;      /* the CoreDragDropTarget get_Target hands out, owned */
};

static void WINAPI core_ddm_destroy( struct winrt_obj *obj )
{
    struct core_ddm *impl = CONTAINING_RECORD( obj, struct core_ddm, core );

    if (impl->target) cddt_Release( (const void *)impl->target );
    free( impl );
}

static const struct winrt_flat_face_entry core_ddm_faces[] =
{
    { &IID_ICoreDragDropManager, offsetof( struct core_ddm, manager_vtbl ) },
};
static const struct winrt_type core_ddm_type =
{
    "Windows.ApplicationModel.DataTransfer.DragDrop.Core.CoreDragDropManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, core_ddm_destroy, NULL, 0,
    core_ddm_faces, ARRAY_SIZE( core_ddm_faces ),
};

/* IInspectable::GetIids answers a CoTaskMemAlloc-allocated array; every
 * GetIids point of the module fills its real interface set this way. */
static HRESULT fill_iids( const IID *const *list, ULONG count, ULONG *out_count, IID **out_iids )
{
    IID *arr;
    ULONG i;

    if (!out_count || !out_iids) return E_POINTER;
    if (!(arr = CoTaskMemAlloc( count * sizeof(*arr) ))) return E_OUTOFMEMORY;
    for (i = 0; i < count; i++) arr[i] = *list[i];
    *out_count = count;
    *out_iids = arr;
    return S_OK;
}

static inline struct core_ddm *impl_from_core_ddm( const void *iface ) { return (struct core_ddm *)iface; }

static HRESULT core_ddm_add_handler( struct core_ddm *impl, IUnknown *handler, EventRegistrationToken *token )
{
    ULONG i;

    if (!token) return E_POINTER;
    if (!handler) return E_POINTER;
    token->value = 0;

    IUnknown_AddRef( handler );
    for (i = 0; i < ARRAY_SIZE( impl->handlers ); i++)
    {
        if (!impl->handlers[i].handler &&
            InterlockedCompareExchangePointer( (void **)&impl->handlers[i].handler, handler, NULL ) == NULL)
        {
            /* The token is published after the slot is claimed, so a remove
             * racing with this add can only miss the token (and is accepted
             * as a no-op), never release a delegate still registered. */
            impl->handlers[i].token.value = InterlockedIncrement( &next_core_ddm_token );
            *token = impl->handlers[i].token;
            return S_OK;
        }
    }
    IUnknown_Release( handler );
    return E_OUTOFMEMORY;   /* table full; Windows appends, 8 registrations is ample here */
}

static HRESULT core_ddm_remove_handler( struct core_ddm *impl, EventRegistrationToken token )
{
    ULONG i;

    if (!token.value) return S_OK;
    for (i = 0; i < ARRAY_SIZE( impl->handlers ); i++)
    {
        if (impl->handlers[i].handler && impl->handlers[i].token.value == token.value)
        {
            IUnknown *handler = InterlockedExchangePointer( (void **)&impl->handlers[i].handler, NULL );
            impl->handlers[i].token.value = 0;
            if (handler) IUnknown_Release( handler );
        }
    }
    return S_OK;   /* unknown tokens accepted: remove is idempotent */
}

static HRESULT WINAPI cddm_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct core_ddm *impl = impl_from_core_ddm( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, (void *)iface, iid, out );
}

static ULONG WINAPI cddm_AddRef( const void *iface )
{
    return winrt_obj_addref( &impl_from_core_ddm( iface )->core );
}
static ULONG WINAPI cddm_Release( const void *iface )
{
    struct core_ddm *impl = impl_from_core_ddm( iface );
    return winrt_obj_release( &impl->core );
}

static const WCHAR core_ddm_class[] = L"Windows.ApplicationModel.DataTransfer.DragDrop.Core.CoreDragDropManager";

static HRESULT WINAPI cddm_GetIids( const void *iface, ULONG *count, IID **iids )
{
    static const IID *const list[] =
    {
        &IID_ICoreDragDropManager,
        &IID_ITypedEventHandler_CoreDragDropManager_CoreDropOperationTargetRequestedEventArgs,
    };

    return fill_iids( list, ARRAY_SIZE( list ), count, iids );
}

static HRESULT WINAPI cddm_GetRuntimeClassName( const void *iface, HSTRING *name )
{
    if (!name) return E_POINTER;
    return WindowsCreateString( core_ddm_class, lstrlenW( core_ddm_class ), name );
}

static HRESULT WINAPI cddm_GetTrustLevel( const void *iface, TrustLevel *trust )
{
    if (!trust) return E_POINTER;
    *trust = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI cddm_add_TargetRequested( const void *iface, void *handler, EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );
    return core_ddm_add_handler( impl_from_core_ddm( iface ), (IUnknown *)handler, token );
}

static HRESULT WINAPI cddm_remove_TargetRequested( const void *iface, EventRegistrationToken token )
{
    TRACE( "iface %p, token %s.\n", iface, wine_dbgstr_longlong( token.value ) );
    return core_ddm_remove_handler( impl_from_core_ddm( iface ), token );
}

static HRESULT WINAPI cddm_get_AreConcurrentOperationsEnabled( const void *iface, BOOLEAN *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl_from_core_ddm( iface )->concurrent;
    return S_OK;
}

static HRESULT WINAPI cddm_put_AreConcurrentOperationsEnabled( const void *iface, BOOLEAN value )
{
    TRACE( "iface %p, value %d.\n", iface, value );
    impl_from_core_ddm( iface )->concurrent = value;
    return S_OK;
}

#ifndef AsyncStatus_Completed
#define AsyncStatus_Completed Completed   /* widl emits unprefixed enum values */
#endif

/*
 * The completed-async pair (IAsyncOperation<DataPackageOperation> and
 * IAsyncAction) that the CoreDragDropTarget session methods hand back.  A
 * prefix has no drag orchestrator, so every session call is already over
 * when it returns: the operation reports AsyncStatus_Completed,
 * GetResults answers DataPackageOperation_Copy, and put_Completed invokes
 * the handler synchronously, as Windows does for completed operations.
 * One object answers both groups; IAsyncAction sits at offset 1 pointer.
 */

struct cdd_async
{
    const void *op_vtbl;        /* IAsyncOperation<DataPackageOperation> at offset 0 */
    const void *action_vtbl;    /* IAsyncAction at offset 1 pointer */
    struct winrt_obj core;
};

static void WINAPI cdd_async_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct cdd_async, core ) );
}

static const struct winrt_flat_face_entry cdd_async_faces[] =
{
    { &IID_IAsyncOperation_DataPackageOperation, offsetof( struct cdd_async, op_vtbl ) },
    { &IID_IAsyncInfo, offsetof( struct cdd_async, op_vtbl ) },
    { &IID_IAsyncAction, offsetof( struct cdd_async, action_vtbl ) },
};
static const struct winrt_type cdd_async_type =
{
    "Windows.Foundation.IAsyncOperation`1<DataPackageOperation>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, cdd_async_destroy, NULL, 0,
    cdd_async_faces, ARRAY_SIZE( cdd_async_faces ),
};

static inline struct cdd_async *impl_from_cdd_async( const void *iface ) { return (struct cdd_async *)iface; }

static HRESULT WINAPI cdda_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct cdd_async *impl = impl_from_cdd_async( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, (void *)iface, iid, out );
}

static ULONG WINAPI cdda_AddRef( const void *iface )
{
    return winrt_obj_addref( &impl_from_cdd_async( iface )->core );
}
static ULONG WINAPI cdda_Release( const void *iface )
{
    struct cdd_async *impl = impl_from_cdd_async( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI cdda_GetIids( const void *iface, ULONG *count, IID **iids )
{
    static const IID *const list[] = { &IID_IAsyncOperation_DataPackageOperation, &IID_IAsyncAction };
    return fill_iids( list, ARRAY_SIZE( list ), count, iids );
}

static HRESULT WINAPI cdda_GetRuntimeClassName( const void *iface, HSTRING *name )
{
    static const WCHAR class[] = L"Windows.Foundation.IAsyncOperation`1<Windows.ApplicationModel.DataTransfer.DataPackageOperation>";
    if (!name) return E_POINTER;
    return WindowsCreateString( class, ARRAY_SIZE( class ) - 1, name );
}

static HRESULT WINAPI cdda_GetTrustLevel( const void *iface, TrustLevel *trust )
{
    if (!trust) return E_POINTER;
    *trust = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI cdda_get_Id( const void *iface, UINT32 *id )
{
    if (!id) return E_POINTER;
    *id = 1;
    return S_OK;
}

static HRESULT WINAPI cdda_get_Status( const void *iface, AsyncStatus *status )
{
    if (!status) return E_POINTER;
    *status = AsyncStatus_Completed;
    return S_OK;
}

static HRESULT WINAPI cdda_Cancel( const void *iface ) { return S_OK; }
static HRESULT WINAPI cdda_Close( const void *iface ) { return S_OK; }

static HRESULT WINAPI cdda_op_put_Completed( const void *iface, IAsyncOperationCompletedHandler_DataPackageOperation *handler )
{
    if (handler)
    {
        IAsyncOperationCompletedHandler_DataPackageOperation_Invoke( (IAsyncOperationCompletedHandler_DataPackageOperation *)handler,
                                                                     (IAsyncOperation_DataPackageOperation *)iface, S_OK );
        IAsyncOperationCompletedHandler_DataPackageOperation_Release( handler );
    }
    return S_OK;
}

static HRESULT WINAPI cdda_op_get_Completed( const void *iface, IAsyncOperationCompletedHandler_DataPackageOperation **handler )
{
    if (!handler) return E_POINTER;
    *handler = NULL;
    return S_OK;
}

static HRESULT WINAPI cdda_op_GetResults( const void *iface, DataPackageOperation *result )
{
    if (!result) return E_POINTER;
    *result = DataPackageOperation_Copy;
    return S_OK;
}

static HRESULT WINAPI cdda_action_put_Completed( const void *iface, IAsyncActionCompletedHandler *handler )
{
    if (handler)
    {
        IAsyncActionCompletedHandler_Invoke( handler, (IAsyncAction *)iface, S_OK );
        IAsyncActionCompletedHandler_Release( handler );
    }
    return S_OK;
}

static HRESULT WINAPI cdda_action_GetResults( const void *iface ) { return S_OK; }

static const void *cdd_async_op_vtbl[] =
{
    cdda_QueryInterface,
    cdda_AddRef,
    cdda_Release,
    cdda_GetIids,
    cdda_GetRuntimeClassName,
    cdda_GetTrustLevel,
    cdda_get_Id,
    cdda_get_Status,
    cdda_Cancel,
    cdda_Close,
    cdda_op_put_Completed,
    cdda_op_get_Completed,
    cdda_op_GetResults,
};

static const void *cdd_async_action_vtbl[] =
{
    cdda_QueryInterface,
    cdda_AddRef,
    cdda_Release,
    cdda_GetIids,
    cdda_GetRuntimeClassName,
    cdda_GetTrustLevel,
    cdda_get_Id,
    cdda_get_Status,
    cdda_Cancel,
    cdda_Close,
    cdda_action_put_Completed,
    cdda_action_GetResults,
};

static struct cdd_async *create_cdd_async( void )
{
    struct cdd_async *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->op_vtbl = cdd_async_op_vtbl;
    impl->action_vtbl = cdd_async_action_vtbl;
    winrt_obj_init_flat( &impl->core, &cdd_async_type, &impl->op_vtbl );
    return impl;
}

/*
 * CoreDragDropTarget, the ICoreDropOperationTarget the manager's Target
 * property hands out.  A prefix has no drag session, so each method returns
 * a completed operation reporting DataPackageOperation_Copy.
 */

struct core_dd_target
{
    const void *target_vtbl;    /* ICoreDropOperationTarget at offset 0 */
    struct winrt_obj core;
};

static void WINAPI core_dd_target_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct core_dd_target, core ) );
}

static const struct winrt_flat_face_entry core_dd_target_faces[] =
{
    { &IID_ICoreDropOperationTarget, offsetof( struct core_dd_target, target_vtbl ) },
};
static const struct winrt_type core_dd_target_type =
{
    "Windows.ApplicationModel.DataTransfer.DragDrop.Core.CoreDragDropTarget",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, core_dd_target_destroy, NULL, 0,
    core_dd_target_faces, ARRAY_SIZE( core_dd_target_faces ),
};

static inline struct core_dd_target *impl_from_core_dd_target( const void *iface ) { return (struct core_dd_target *)iface; }

static HRESULT WINAPI cddt_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct core_dd_target *impl = impl_from_core_dd_target( iface );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, (void *)iface, iid, out );
}

static ULONG WINAPI cddt_AddRef( const void *iface )
{
    return winrt_obj_addref( &impl_from_core_dd_target( iface )->core );
}
static ULONG WINAPI cddt_Release( const void *iface )
{
    struct core_dd_target *impl = impl_from_core_dd_target( iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI cddt_GetIids( const void *iface, ULONG *count, IID **iids )
{
    static const IID *const list[] = { &IID_ICoreDropOperationTarget };
    return fill_iids( list, ARRAY_SIZE( list ), count, iids );
}

static HRESULT WINAPI cddt_GetRuntimeClassName( const void *iface, HSTRING *name )
{
    static const WCHAR class[] = L"Windows.ApplicationModel.DataTransfer.DragDrop.Core.CoreDragDropTarget";
    if (!name) return E_POINTER;
    return WindowsCreateString( class, ARRAY_SIZE( class ) - 1, name );
}

static HRESULT WINAPI cddt_GetTrustLevel( const void *iface, TrustLevel *trust )
{
    if (!trust) return E_POINTER;
    *trust = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI cddt_EnterAsync( const void *iface, void *info, void *override,
                                       IAsyncOperation_DataPackageOperation **value )
{
    struct cdd_async *impl;
    TRACE( "iface %p, info %p, override %p, value %p.\n", iface, info, override, value );
    if (!value) return E_POINTER;
    *value = NULL;
    if (!(impl = create_cdd_async())) return E_OUTOFMEMORY;
    *value = (IAsyncOperation_DataPackageOperation *)impl;
    return S_OK;
}

static HRESULT WINAPI cddt_OverAsync( const void *iface, void *info, void *override,
                                      IAsyncOperation_DataPackageOperation **value )
{
    return cddt_EnterAsync( iface, info, override, value );
}

static HRESULT WINAPI cddt_LeaveAsync( const void *iface, void *info, IAsyncAction **value )
{
    struct cdd_async *impl;
    TRACE( "iface %p, info %p, value %p.\n", iface, info, value );
    if (!value) return E_POINTER;
    *value = NULL;
    if (!(impl = create_cdd_async())) return E_OUTOFMEMORY;
    *value = (IAsyncAction *)(void **)(void *)impl + 1;
    return S_OK;
}

static HRESULT WINAPI cddt_DropAsync( const void *iface, void *info, IAsyncOperation_DataPackageOperation **value )
{
    return cddt_EnterAsync( iface, info, NULL, value );
}

static const void *core_dd_target_vtbl[] =
{
    cddt_QueryInterface,
    cddt_AddRef,
    cddt_Release,
    cddt_GetIids,
    cddt_GetRuntimeClassName,
    cddt_GetTrustLevel,
    cddt_EnterAsync,
    cddt_OverAsync,
    cddt_LeaveAsync,
    cddt_DropAsync,
};

static struct core_dd_target *create_core_dd_target( void )
{
    struct core_dd_target *impl = calloc( 1, sizeof(*impl) );
    if (!impl) return NULL;
    impl->target_vtbl = core_dd_target_vtbl;
    winrt_obj_init_flat( &impl->core, &core_dd_target_type, &impl->target_vtbl );
    return impl;
}

static HRESULT WINAPI cddm_get_Target( const void *iface, ICoreDropOperationTarget **value )
{
    struct core_ddm *impl = impl_from_core_ddm( iface );

    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = NULL;
    if (!impl->target && !(impl->target = create_core_dd_target())) return E_OUTOFMEMORY;
    *value = (ICoreDropOperationTarget *)impl->target;
    winrt_obj_addref( &impl->target->core );
    return S_OK;
}

static const void *core_ddm_vtbl[] =
{
    cddm_QueryInterface,
    cddm_AddRef,
    cddm_Release,
    cddm_GetIids,
    cddm_GetRuntimeClassName,
    cddm_GetTrustLevel,
    cddm_add_TargetRequested,
    cddm_remove_TargetRequested,
    cddm_get_AreConcurrentOperationsEnabled,
    cddm_put_AreConcurrentOperationsEnabled,
    cddm_get_Target,
};

static struct core_ddm *create_core_ddm( HWND hwnd )
{
    struct core_ddm *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->manager_vtbl = core_ddm_vtbl;
    winrt_obj_init_flat( &impl->core, &core_ddm_type, &impl->manager_vtbl );
    impl->hwnd = hwnd;
    impl->concurrent = TRUE;
    return impl;
}

/* The class factory is the object the projection reaches the statics and the
 * window interop through, so it carries the three interface groups of the
 * class: IActivationFactory, ICoreDragDropManagerStatics and
 * IDragDropManagerInterop. */
struct core_ddm_factory
{
    const void *factory_vtbl;   /* IActivationFactory at offset 0 */
    const void *statics_vtbl;   /* ICoreDragDropManagerStatics at offset 1 pointer */
    const void *interop_vtbl;   /* IDragDropManagerInterop at offset 2 pointers */
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry core_ddm_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct core_ddm_factory, factory_vtbl ) },
    { &IID_ICoreDragDropManagerStatics, offsetof( struct core_ddm_factory, statics_vtbl ) },
    { &IID_IDragDropManagerInterop, offsetof( struct core_ddm_factory, interop_vtbl ) },
};
static const struct winrt_type core_ddm_factory_type =
{
    "Windows.ApplicationModel.DataTransfer.DragDrop.Core.CoreDragDropManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    core_ddm_factory_faces, ARRAY_SIZE( core_ddm_factory_faces ),
};

static const void *core_ddm_factory_vtbl[];
static const void *core_ddm_statics_vtbl[];
static const void *core_ddm_interop_vtbl[];

/* Every interface group of the object shares the IUnknown/entry-point
 * implementations; resolve the object from the group's vtable pointer so one
 * set of method bodies serves every group at its own field offset. */
static struct core_ddm_factory *impl_from_core_ddm_factory( const void *iface )
{
    static const void *groups[] = { core_ddm_factory_vtbl, core_ddm_statics_vtbl, core_ddm_interop_vtbl };
    static const int offsets[] = { 0, 1, 2 };
    const void *vtbl = *(const void *const *)iface;
    int i;

    for (i = 0; i < (int)ARRAY_SIZE( groups ); i++)
        if (vtbl == groups[i])
            return (struct core_ddm_factory *)((const BYTE *)iface - offsets[i] * sizeof(void *));
    return (struct core_ddm_factory *)iface;
}

static HRESULT WINAPI cddf_QueryInterface( const void *iface, REFIID iid, void **out )
{
    struct core_ddm_factory *impl = impl_from_core_ddm_factory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, (void *)iface, iid, out );
}

static ULONG WINAPI cddf_AddRef( const void *iface )
{
    return winrt_obj_addref( &impl_from_core_ddm_factory( iface )->core );
}

static ULONG WINAPI cddf_Release( const void *iface )
{
    return winrt_obj_release( &impl_from_core_ddm_factory( iface )->core );
}

static HRESULT WINAPI cddf_GetIids( const void *iface, ULONG *count, IID **iids )
{
    static const IID *const list[] =
    {
        &IID_ICoreDragDropManagerStatics,
        &IID_IDragDropManagerInterop,
    };

    return fill_iids( list, ARRAY_SIZE( list ), count, iids );
}

static HRESULT WINAPI cddf_GetRuntimeClassName( const void *iface, HSTRING *name )
{
    if (!name) return E_POINTER;
    return WindowsCreateString( core_ddm_class, lstrlenW( core_ddm_class ), name );
}

static HRESULT WINAPI cddf_GetTrustLevel( const void *iface, TrustLevel *trust )
{
    if (!trust) return E_POINTER;
    *trust = 0; /* TrustLevel_Base */
    return S_OK;
}

static HRESULT WINAPI cddf_ActivateInstance( const void *iface, IInspectable **instance )
{
    struct core_ddm *impl;

    TRACE( "iface %p, instance %p.\n", iface, instance );

    if (!instance) return E_POINTER;
    *instance = NULL;
    if (!(impl = create_core_ddm( 0 ))) return E_OUTOFMEMORY;
    *instance = (IInspectable *)impl;
    return S_OK;
}

static const void *core_ddm_factory_vtbl[] =
{
    cddf_QueryInterface,
    cddf_AddRef,
    cddf_Release,
    cddf_GetIids,
    cddf_GetRuntimeClassName,
    cddf_GetTrustLevel,
    cddf_ActivateInstance,
};

static HRESULT WINAPI cddfs_QueryInterface( const void *iface, REFIID iid, void **out )
{
    return cddf_QueryInterface( (void *)impl_from_core_ddm_factory( iface ), iid, out );
}

static ULONG WINAPI cddfs_AddRef( const void *iface )
{
    return cddf_AddRef( (void *)impl_from_core_ddm_factory( iface ) );
}

static ULONG WINAPI cddfs_Release( const void *iface )
{
    return cddf_Release( (void *)impl_from_core_ddm_factory( iface ) );
}

static HRESULT WINAPI cddfs_GetForCurrentView( const void *iface, ICoreDragDropManager **value )
{
    struct core_ddm *impl;

    TRACE( "iface %p, value %p.\n", iface, value );

    if (!value) return E_POINTER;
    *value = NULL;
    if (!(impl = create_core_ddm( 0 ))) return E_OUTOFMEMORY;
    *value = (ICoreDragDropManager *)impl;   /* the manager group sits at offset 0 */
    return S_OK;
}

/* WinUI desktop (Microsoft.ui.xaml.dll) activates the class through the
 * statics' GetForCoreWindow; the CoreWindow is not recorded, the manager
 * answers for the window the session runs on. */
static HRESULT WINAPI cddfs_GetForCoreWindow( const void *iface, void *window, ICoreDragDropManager **value )
{
    struct core_ddm *impl;

    TRACE( "iface %p, window %p, value %p.\n", iface, window, value );

    if (!value) return E_POINTER;
    *value = NULL;
    if (!(impl = create_core_ddm( 0 ))) return E_OUTOFMEMORY;
    *value = (ICoreDragDropManager *)impl;   /* the manager group sits at offset 0 */
    return S_OK;
}

static const void *core_ddm_statics_vtbl[] =
{
    cddfs_QueryInterface,
    cddfs_AddRef,
    cddfs_Release,
    cddf_GetIids,
    cddf_GetRuntimeClassName,
    cddf_GetTrustLevel,
    cddfs_GetForCurrentView,
    cddfs_GetForCoreWindow,
};

static HRESULT WINAPI cddfi_QueryInterface( const void *iface, REFIID iid, void **out )
{
    return cddf_QueryInterface( (void *)impl_from_core_ddm_factory( iface ), iid, out );
}

static ULONG WINAPI cddfi_AddRef( const void *iface )
{
    return cddf_AddRef( (void *)impl_from_core_ddm_factory( iface ) );
}

static ULONG WINAPI cddfi_Release( const void *iface )
{
    return cddf_Release( (void *)impl_from_core_ddm_factory( iface ) );
}

/* include/dragdropinterop.idl: the window entry point of the class hands out
 * the manager for the requested interface; the window is recorded on the
 * manager (the contract's window parameter is the HWND, not an object). */
static HRESULT WINAPI cddfi_GetForWindow( const void *iface, HWND hwnd, REFIID riid, void **out )
{
    struct core_ddm *impl;
    HRESULT hr;

    TRACE( "iface %p, hwnd %p, iid %s, out %p.\n", iface, hwnd, debugstr_guid( riid ), out );

    if (!out) return E_POINTER;
    *out = NULL;
    if (!(impl = create_core_ddm( hwnd ))) return E_OUTOFMEMORY;
    hr = cddm_QueryInterface( (void *)impl, riid, out );
    cddm_Release( (void *)impl );
    return hr;
}

/* IDragDropManagerInterop derives from IInspectable (include/dragdropinterop.idl),
 * so its group carries the full IInspectable prefix before GetForWindow. */
static const void *core_ddm_interop_vtbl[] =
{
    cddfi_QueryInterface,
    cddfi_AddRef,
    cddfi_Release,
    cddf_GetIids,
    cddf_GetRuntimeClassName,
    cddf_GetTrustLevel,
    cddfi_GetForWindow,
};

static struct core_ddm_factory the_core_ddm_factory =
{
    .factory_vtbl = core_ddm_factory_vtbl,
    .statics_vtbl = core_ddm_statics_vtbl,
    .interop_vtbl = core_ddm_interop_vtbl,
};

void share_object_init( void )
{
    winrt_obj_init_flat( &dt_manager_statics.core, &dt_manager_statics_type,
                         &dt_manager_statics.factory_vtbl );
    winrt_obj_init_flat( &html_helper_statics.core, &html_helper_statics_type,
                         &html_helper_statics.factory_vtbl );
    winrt_obj_init_flat( &the_share_provider_factory.core, &share_provider_factory_type,
                         &the_share_provider_factory.factory_vtbl );
    winrt_obj_init_flat( &the_core_ddm_factory.core, &core_ddm_factory_type,
                         &the_core_ddm_factory.factory_vtbl );
}

IActivationFactory *core_drag_drop_manager_factory = (IActivationFactory *)&the_core_ddm_factory;

IInspectable *create_share_ui_options( void )
{
    struct simple_options *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->vtable = share_ui_options_vtbl;
    winrt_obj_init_flat( &impl->core, &simple_options_type, &impl->vtable );
    impl->class_name = share_ui_options_class;
    impl->is_share_ui = TRUE;
    impl->u.share_ui.theme = ShareUITheme_Default;
    return (IInspectable *)impl;
}

IInspectable *create_clipboard_content_options( void )
{
    struct simple_options *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->vtable = clipboard_content_options_vtbl;
    winrt_obj_init_flat( &impl->core, &simple_options_type, &impl->vtable );
    impl->class_name = clipboard_options_class;
    impl->is_share_ui = FALSE;
    impl->u.clipboard.roamable = TRUE;
    impl->u.clipboard.history = TRUE;
    impl->u.clipboard.roaming_formats = create_vector( &IID___FIVector_1_HSTRING, &IID___FIVectorView_1_HSTRING,
                                                       &IID___FIIterable_1_HSTRING, &IID___FIIterator_1_HSTRING,
                                                       ELEM_STRING,
                                                       L"Windows.Foundation.Collections.IVector`1<HSTRING>" );
    impl->u.clipboard.history_formats = create_vector( &IID___FIVector_1_HSTRING, &IID___FIVectorView_1_HSTRING,
                                                       &IID___FIIterable_1_HSTRING, &IID___FIIterator_1_HSTRING,
                                                       ELEM_STRING,
                                                       L"Windows.Foundation.Collections.IVector`1<HSTRING>" );
    if (!impl->u.clipboard.roaming_formats || !impl->u.clipboard.history_formats)
    {
        options_Release( (void *)impl );
        return NULL;
    }
    return (IInspectable *)impl;
}
