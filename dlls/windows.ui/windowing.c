/* Windows App SDK windowing identifiers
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

#include "windows.h"
#include "wingdi.h"
#include "winuser.h"
#include "winerror.h"

#include "private.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(ui);

/* Identifiers handed to and from the Windows App SDK through the
 * ext-ms-win-windowing-internal-l1-1-0 apiset.  They are opaque values that the caller only
 * round-trips, so Wine returns the window and icon handles themselves - both live in a single
 * process wide handle table - and derives display identifiers from the display monitor
 * enumeration order of a host presenting one display adapter. */

typedef struct
{
    UINT64 value;
} WINWINDOWID;

typedef struct
{
    UINT64 value;
} WINICONID;

typedef struct
{
    LUID luid;
    UINT64 target_id;
} WINDISPLAYID;

static const LUID wine_display_adapter_luid = { 1, 0 };

HRESULT WINAPI Windowing_GetWindowIdFromWindow( HWND hwnd, WINWINDOWID *id )
{
    TRACE( "hwnd %p, id %p.\n", hwnd, id );

    if (!id)
        return E_INVALIDARG;
    if (!hwnd || !IsWindow( hwnd ))
        return HRESULT_FROM_WIN32( ERROR_INVALID_WINDOW_HANDLE );

    id->value = (UINT64)(UINT_PTR)hwnd;
    return S_OK;
}

HRESULT WINAPI Windowing_GetWindowFromWindowId( WINWINDOWID id, HWND *hwnd )
{
    TRACE( "id %s, hwnd %p.\n", wine_dbgstr_longlong( id.value ), hwnd );

    if (!hwnd)
        return E_INVALIDARG;

    *hwnd = NULL;

    if (!id.value || !IsWindow( (HWND)(UINT_PTR)id.value ))
        return HRESULT_FROM_WIN32( ERROR_INVALID_WINDOW_HANDLE );

    *hwnd = (HWND)(UINT_PTR)id.value;
    return S_OK;
}

HRESULT WINAPI Windowing_GetIconIdFromIcon( HICON icon, WINICONID *id )
{
    ICONINFO info;

    TRACE( "icon %p, id %p.\n", icon, id );

    if (!id)
        return E_INVALIDARG;
    if (!icon || !GetIconInfo( icon, &info ))
        return HRESULT_FROM_WIN32( ERROR_INVALID_HANDLE );

    if (info.hbmMask)
        DeleteObject( info.hbmMask );
    if (info.hbmColor)
        DeleteObject( info.hbmColor );

    id->value = (UINT64)(UINT_PTR)icon;
    return S_OK;
}

HRESULT WINAPI Windowing_GetIconFromIconId( WINICONID id, HICON *icon )
{
    ICONINFO info;

    TRACE( "id %s, icon %p.\n", wine_dbgstr_longlong( id.value ), icon );

    if (!icon)
        return E_INVALIDARG;

    *icon = NULL;

    if (!id.value || !GetIconInfo( (HICON)(UINT_PTR)id.value, &info ))
        return HRESULT_FROM_WIN32( ERROR_INVALID_HANDLE );

    if (info.hbmMask)
        DeleteObject( info.hbmMask );
    if (info.hbmColor)
        DeleteObject( info.hbmColor );

    *icon = (HICON)(UINT_PTR)id.value;
    return S_OK;
}

struct monitor_index_info
{
    HMONITOR monitor;
    UINT64 index;
    BOOL found;
};

static BOOL CALLBACK find_monitor_index( HMONITOR monitor, HDC dc, RECT *rect, LPARAM lparam )
{
    struct monitor_index_info *info = (void *)lparam;

    if (info->monitor == monitor)
    {
        info->found = TRUE;
        return FALSE;
    }

    info->index++;
    return TRUE;
}

HRESULT WINAPI Windowing_GetDisplayIdFromMonitor( HMONITOR monitor, WINDISPLAYID *id )
{
    struct monitor_index_info info = { monitor, 0, FALSE };

    TRACE( "monitor %p, id %p.\n", monitor, id );

    if (!id)
        return E_INVALIDARG;
    if (!monitor)
        return E_INVALIDARG;

    EnumDisplayMonitors( NULL, NULL, find_monitor_index, (LPARAM)&info );
    if (!info.found)
        return HRESULT_FROM_WIN32( ERROR_INVALID_MONITOR_HANDLE );

    id->luid = wine_display_adapter_luid;
    id->target_id = info.index + 1;
    return S_OK;
}

struct index_monitor_info
{
    UINT64 index;
    HMONITOR monitor;
};

static BOOL CALLBACK find_index_monitor( HMONITOR monitor, HDC dc, RECT *rect, LPARAM lparam )
{
    struct index_monitor_info *info = (void *)lparam;

    if (info->index)
    {
        info->index--;
        return TRUE;
    }

    info->monitor = monitor;
    return FALSE;
}

HRESULT WINAPI Windowing_GetMonitorFromDisplayId( const WINDISPLAYID *id, HMONITOR *monitor )
{
    struct index_monitor_info info = { 0, NULL };

    TRACE( "id %s, monitor %p.\n", id ? wine_dbgstr_longlong( id->target_id ) : "(nil)", monitor );

    if (!id || !monitor)
        return E_INVALIDARG;
    if (!id->target_id)
        return E_INVALIDARG;

    *monitor = NULL;

    if (id->luid.HighPart != wine_display_adapter_luid.HighPart || id->luid.LowPart != wine_display_adapter_luid.LowPart)
        return HRESULT_FROM_WIN32( ERROR_INVALID_MONITOR_HANDLE );

    info.index = id->target_id - 1;
    EnumDisplayMonitors( NULL, NULL, find_index_monitor, (LPARAM)&info );
    if (!info.monitor)
        return HRESULT_FROM_WIN32( ERROR_INVALID_MONITOR_HANDLE );

    *monitor = info.monitor;
    return S_OK;
}

/* Microsoft.UI.Windowing.AppWindow */
static const GUID IID_IAppWindowStatics =
    { 0x3c315c24, 0xd540, 0x5d72, { 0xb5, 0x18, 0xb2, 0x26, 0xb8, 0x36, 0x27, 0xcb } };
static const GUID IID_IAppWindowStatics2 =
    { 0x386d3cf5, 0x40f1, 0x5b97, { 0xa2, 0x43, 0x4e, 0x05, 0xcd, 0xfe, 0x25, 0x57 } };
static const GUID IID_IAppWindow =
    { 0xcfa788b3, 0x643b, 0x5c5e, { 0xad, 0x4e, 0x32, 0x1d, 0x48, 0xa8, 0x2a, 0x23 } };
static const GUID IID_IAppWindow_v2 =
    { 0xcfa788b3, 0x643b, 0x5c5e, { 0xad, 0x4e, 0x32, 0x1d, 0x48, 0xa8, 0x2a, 0xcd } };
static const GUID IID_IAppWindow2_WinUI =
    { 0x6cd41292, 0x794c, 0x5cac, { 0x89, 0x61, 0x21, 0x0d, 0x01, 0x2c, 0x6e, 0xbc } };
static const GUID IID_IAppWindow2 =
    { 0x6b89d91f, 0xd8d8, 0x5d5f, { 0xb9, 0x27, 0x4e, 0x9a, 0xc6, 0xc8, 0xc5, 0x7b } };
static const GUID IID_IAppWindowTitleBar =
    { 0x5574efa2, 0xc91c, 0x5700, { 0xa3, 0x63, 0x53, 0x9c, 0x71, 0xa7, 0xaa, 0xf4 } };
static const GUID IID_IAppWindowTitleBar2 =
    { 0x86faed38, 0x748a, 0x5b4b, { 0x9c, 0xcf, 0x3b, 0xa0, 0x49, 0x6c, 0x90, 0x41 } };

struct app_window_titlebar
{
    const void *vtbl;
    const void *vtbl2;
    struct winrt_obj core;
    HWND hwnd;
    boolean extends_content;
    INT32 height;
};

static void WINAPI titlebar_destroy( struct winrt_obj *obj )
{
    HeapFree( GetProcessHeap(), 0, CONTAINING_RECORD( obj, struct app_window_titlebar, core ) );
}

static const struct winrt_flat_face_entry titlebar_faces[] =
{
    { &IID_IAppWindowTitleBar, offsetof( struct app_window_titlebar, vtbl ) },
    { &IID_IAppWindowTitleBar2, offsetof( struct app_window_titlebar, vtbl2 ) },
};
static const GUID *const titlebar_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type titlebar_type =
{
    "Microsoft.UI.Windowing.AppWindowTitleBar",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, titlebar_destroy, titlebar_reject_iids, ARRAY_SIZE( titlebar_reject_iids ),
    titlebar_faces, ARRAY_SIZE( titlebar_faces ),
};

static inline struct app_window_titlebar *titlebar_from_vt1( void *iface )
{
    return CONTAINING_RECORD( iface, struct app_window_titlebar, vtbl );
}

static inline struct app_window_titlebar *titlebar_from_vt2( void *iface )
{
    return CONTAINING_RECORD( iface, struct app_window_titlebar, vtbl2 );
}

static HRESULT WINAPI titlebar_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct app_window_titlebar *impl = titlebar_from_vt1( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI titlebar_AddRef( void *iface )
{
    return winrt_obj_addref( &titlebar_from_vt1( iface )->core );
}

static ULONG WINAPI titlebar_Release( void *iface )
{
    return winrt_obj_release( &titlebar_from_vt1( iface )->core );
}

static HRESULT WINAPI titlebar_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI titlebar_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Microsoft.UI.Windowing.AppWindowTitleBar", 40, name );
}

static HRESULT WINAPI titlebar_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI titlebar_get_Color( void *iface, void *value ) { if (value) memset( value, 0, 8 ); return S_OK; }
static HRESULT WINAPI titlebar_put_Color( void *iface, void *value ) { return S_OK; }
static HRESULT WINAPI titlebar_get_ExtendsContentIntoTitleBar( void *iface, boolean *value )
{
    struct app_window_titlebar *impl = titlebar_from_vt1( iface );
    if (value) *value = impl->extends_content;
    return S_OK;
}
static HRESULT WINAPI titlebar_put_ExtendsContentIntoTitleBar( void *iface, boolean value )
{
    struct app_window_titlebar *impl = titlebar_from_vt1( iface );
    impl->extends_content = value;
    return S_OK;
}
static HRESULT WINAPI titlebar_get_Height( void *iface, INT32 *value )
{
    struct app_window_titlebar *impl = titlebar_from_vt1( iface );
    if (value) *value = impl->height;
    return S_OK;
}
static HRESULT WINAPI titlebar_get_IconShowOptions( void *iface, INT32 *value ) { if (value) *value = 0; return S_OK; }
static HRESULT WINAPI titlebar_put_IconShowOptions( void *iface, INT32 value ) { return S_OK; }
static HRESULT WINAPI titlebar_get_LeftInset( void *iface, INT32 *value ) { if (value) *value = 0; return S_OK; }
static HRESULT WINAPI titlebar_get_RightInset( void *iface, INT32 *value ) { if (value) *value = 0; return S_OK; }
static HRESULT WINAPI titlebar_ResetToDefault( void *iface ) { return S_OK; }
static HRESULT WINAPI titlebar_SetDragRectangles( void *iface, UINT32 count, void *rects ) { return S_OK; }
static HRESULT WINAPI titlebar_get_PreferredHeightOption( void *iface, INT32 *value ) { if (value) *value = 0; return S_OK; }
static HRESULT WINAPI titlebar_put_PreferredHeightOption( void *iface, INT32 value ) { return S_OK; }

static const void *titlebar_vtbl[] =
{
    titlebar_QueryInterface,                        /* 0 */
    titlebar_AddRef,                                /* 1 */
    titlebar_Release,                               /* 2 */
    titlebar_GetIids,                               /* 3 */
    titlebar_GetRuntimeClassName,                   /* 4 */
    titlebar_GetTrustLevel,                         /* 5 */
    titlebar_get_Color,                             /* 6: BackgroundColor */
    titlebar_put_Color,                             /* 7: BackgroundColor */
    titlebar_get_Color,                             /* 8: ButtonBackgroundColor */
    titlebar_put_Color,                             /* 9 */
    titlebar_get_Color,                             /* 10: ButtonForegroundColor */
    titlebar_put_Color,                             /* 11 */
    titlebar_get_Color,                             /* 12: ButtonHoverBackgroundColor */
    titlebar_put_Color,                             /* 13 */
    titlebar_get_Color,                             /* 14: ButtonHoverForegroundColor */
    titlebar_put_Color,                             /* 15 */
    titlebar_get_Color,                             /* 16: ButtonInactiveBackgroundColor */
    titlebar_put_Color,                             /* 17 */
    titlebar_get_Color,                             /* 18: ButtonInactiveForegroundColor */
    titlebar_put_Color,                             /* 19 */
    titlebar_get_Color,                             /* 20: ButtonPressedBackgroundColor */
    titlebar_put_Color,                             /* 21 */
    titlebar_get_Color,                             /* 22: ButtonPressedForegroundColor */
    titlebar_put_Color,                             /* 23 */
    titlebar_get_ExtendsContentIntoTitleBar,        /* 24 */
    titlebar_put_ExtendsContentIntoTitleBar,        /* 25 */
    titlebar_get_Color,                             /* 26: ForegroundColor */
    titlebar_put_Color,                             /* 27 */
    titlebar_get_Height,                            /* 28 */
    titlebar_get_IconShowOptions,                   /* 29 */
    titlebar_put_IconShowOptions,                   /* 30 */
    titlebar_get_Color,                             /* 31: InactiveBackgroundColor */
    titlebar_put_Color,                             /* 32 */
    titlebar_get_Color,                             /* 33: InactiveForegroundColor */
    titlebar_put_Color,                             /* 34 */
    titlebar_get_LeftInset,                         /* 35 */
    titlebar_get_RightInset,                        /* 36 */
    titlebar_ResetToDefault,                        /* 37 */
    titlebar_SetDragRectangles,                     /* 38 */
};

static HRESULT WINAPI titlebar2_QueryInterface( void *iface, REFIID iid, void **out )
{
    return titlebar_QueryInterface( &titlebar_from_vt2( iface )->vtbl, iid, out );
}
static ULONG WINAPI titlebar2_AddRef( void *iface ) { return titlebar_AddRef( &titlebar_from_vt2( iface )->vtbl ); }
static ULONG WINAPI titlebar2_Release( void *iface ) { return titlebar_Release( &titlebar_from_vt2( iface )->vtbl ); }
static HRESULT WINAPI titlebar2_get_PreferredHeightOption( void *iface, INT32 *value ) { return titlebar_get_PreferredHeightOption( &titlebar_from_vt2( iface )->vtbl, value ); }
static HRESULT WINAPI titlebar2_put_PreferredHeightOption( void *iface, INT32 value ) { return titlebar_put_PreferredHeightOption( &titlebar_from_vt2( iface )->vtbl, value ); }

static const void *titlebar2_vtbl[] =
{
    titlebar2_QueryInterface,                       /* 0 */
    titlebar2_AddRef,                               /* 1 */
    titlebar2_Release,                              /* 2 */
    titlebar_GetIids,                               /* 3 */
    titlebar_GetRuntimeClassName,                   /* 4 */
    titlebar_GetTrustLevel,                         /* 5 */
    titlebar2_get_PreferredHeightOption,            /* 6 */
    titlebar2_put_PreferredHeightOption,            /* 7 */
};

static const GUID IID_IAppWindowPresenter =
    { 0x5ae9ed73, 0xe1fd, 0x5317, { 0xad, 0x78, 0x5a, 0x3e, 0xf2, 0x71, 0xbb, 0xde } };
static const GUID IID_IOverlappedPresenter =
    { 0x21693970, 0x4f4c, 0x5172, { 0x9e, 0x9d, 0x68, 0x2a, 0x2d, 0x17, 0x48, 0x84 } };
static const GUID IID_IOverlappedPresenter2 =
    { 0x5c6447fa, 0xe04c, 0x5f63, { 0x91, 0x9b, 0x3e, 0x0d, 0x62, 0x72, 0xe3, 0x1d } };
static const GUID IID_IOverlappedPresenter2_WinUI =
    { 0x55d26138, 0x4c38, 0x57e7, { 0xa0, 0xc1, 0xd4, 0x67, 0xb7, 0x74, 0xdb, 0x8c } };

struct overlapped_presenter
{
    const void *vt_base;
    const void *vt_overlapped;
    const void *vt_overlapped2;
    struct winrt_obj core;
    HWND hwnd;
    boolean has_border;
    boolean has_titlebar;
    boolean is_always_on_top;
    boolean is_maximizable;
    boolean is_minimizable;
    boolean is_modal;
    boolean is_resizable;
};

static void WINAPI pres_destroy( struct winrt_obj *obj )
{
    HeapFree( GetProcessHeap(), 0, CONTAINING_RECORD( obj, struct overlapped_presenter, core ) );
}

static const struct winrt_flat_face_entry pres_faces[] =
{
    { &IID_IAppWindowPresenter, offsetof( struct overlapped_presenter, vt_base ) },
    { &IID_IOverlappedPresenter, offsetof( struct overlapped_presenter, vt_overlapped ) },
    { &IID_IOverlappedPresenter2, offsetof( struct overlapped_presenter, vt_overlapped2 ) },
    { &IID_IOverlappedPresenter2_WinUI, offsetof( struct overlapped_presenter, vt_overlapped2 ) },
};
static const GUID *const pres_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type pres_type =
{
    "Microsoft.UI.Windowing.OverlappedPresenter",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, pres_destroy, pres_reject_iids, ARRAY_SIZE( pres_reject_iids ),
    pres_faces, ARRAY_SIZE( pres_faces ),
};

static inline struct overlapped_presenter *pres_from_base( void *iface )
{
    return CONTAINING_RECORD( iface, struct overlapped_presenter, vt_base );
}
static inline struct overlapped_presenter *pres_from_ov( void *iface )
{
    return CONTAINING_RECORD( iface, struct overlapped_presenter, vt_overlapped );
}
static inline struct overlapped_presenter *pres_from_ov2( void *iface )
{
    return CONTAINING_RECORD( iface, struct overlapped_presenter, vt_overlapped2 );
}

static HRESULT WINAPI pres_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct overlapped_presenter *impl = pres_from_base( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI pres_AddRef( void *iface ) { return winrt_obj_addref( &pres_from_base( iface )->core ); }
static ULONG WINAPI pres_Release( void *iface )
{
    return winrt_obj_release( &pres_from_base( iface )->core );
}
static HRESULT WINAPI pres_GetIids( void *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}
static HRESULT WINAPI pres_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Microsoft.UI.Windowing.OverlappedPresenter", 42, n );
}
static HRESULT WINAPI pres_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI pres_get_Kind( void *iface, INT32 *kind )
{
    if (kind) *kind = 2; /* AppWindowPresenterKind_Overlapped */
    return S_OK;
}
static const void *pres_base_vtbl[] =
{
    pres_QueryInterface, pres_AddRef, pres_Release,
    pres_GetIids, pres_GetRuntimeClassName, pres_GetTrustLevel,
    pres_get_Kind,
};

static HRESULT WINAPI ov_QueryInterface( void *iface, REFIID iid, void **out )
{
    return pres_QueryInterface( &pres_from_ov( iface )->vt_base, iid, out );
}
static ULONG WINAPI ov_AddRef( void *iface ) { return pres_AddRef( &pres_from_ov( iface )->vt_base ); }
static ULONG WINAPI ov_Release( void *iface ) { return pres_Release( &pres_from_ov( iface )->vt_base ); }
static HRESULT WINAPI ov_get_HasBorder( void *iface, boolean *v ) { if (v) *v = pres_from_ov( iface )->has_border; return S_OK; }
static HRESULT WINAPI ov_get_HasTitleBar( void *iface, boolean *v ) { if (v) *v = pres_from_ov( iface )->has_titlebar; return S_OK; }
static HRESULT WINAPI ov_get_IsAlwaysOnTop( void *iface, boolean *v ) { if (v) *v = pres_from_ov( iface )->is_always_on_top; return S_OK; }
static HRESULT WINAPI ov_put_IsAlwaysOnTop( void *iface, boolean v ) { pres_from_ov( iface )->is_always_on_top = v; return S_OK; }
static HRESULT WINAPI ov_get_IsMaximizable( void *iface, boolean *v ) { if (v) *v = pres_from_ov( iface )->is_maximizable; return S_OK; }
static HRESULT WINAPI ov_put_IsMaximizable( void *iface, boolean v ) { pres_from_ov( iface )->is_maximizable = v; return S_OK; }
static HRESULT WINAPI ov_get_IsMinimizable( void *iface, boolean *v ) { if (v) *v = pres_from_ov( iface )->is_minimizable; return S_OK; }
static HRESULT WINAPI ov_put_IsMinimizable( void *iface, boolean v ) { pres_from_ov( iface )->is_minimizable = v; return S_OK; }
static HRESULT WINAPI ov_get_IsModal( void *iface, boolean *v ) { if (v) *v = pres_from_ov( iface )->is_modal; return S_OK; }
static HRESULT WINAPI ov_put_IsModal( void *iface, boolean v ) { pres_from_ov( iface )->is_modal = v; return S_OK; }
static HRESULT WINAPI ov_get_IsResizable( void *iface, boolean *v ) { if (v) *v = pres_from_ov( iface )->is_resizable; return S_OK; }
static HRESULT WINAPI ov_put_IsResizable( void *iface, boolean v ) { pres_from_ov( iface )->is_resizable = v; return S_OK; }
static HRESULT WINAPI ov_get_State( void *iface, INT32 *v )
{
    HWND hwnd = pres_from_ov( iface )->hwnd;
    if (v) *v = (hwnd && IsZoomed( hwnd )) ? 0 : (hwnd && IsIconic( hwnd )) ? 1 : 2; /* Restored=2 */
    return S_OK;
}
static HRESULT WINAPI ov_Maximize( void *iface )
{
    HWND hwnd = pres_from_ov( iface )->hwnd;
    if (hwnd) ShowWindow( hwnd, SW_MAXIMIZE );
    return S_OK;
}
static HRESULT WINAPI ov_Minimize( void *iface )
{
    HWND hwnd = pres_from_ov( iface )->hwnd;
    if (hwnd) ShowWindow( hwnd, SW_MINIMIZE );
    return S_OK;
}
static HRESULT WINAPI ov_Restore( void *iface )
{
    HWND hwnd = pres_from_ov( iface )->hwnd;
    if (hwnd) ShowWindow( hwnd, SW_RESTORE );
    return S_OK;
}
static HRESULT WINAPI ov_SetBorderAndTitleBar( void *iface, boolean border, boolean titlebar )
{
    struct overlapped_presenter *impl = pres_from_ov( iface );
    impl->has_border = border;
    impl->has_titlebar = titlebar;
    return S_OK;
}
static const void *pres_ov_vtbl[] =
{
    ov_QueryInterface, ov_AddRef, ov_Release,
    pres_GetIids, pres_GetRuntimeClassName, pres_GetTrustLevel,
    ov_get_HasBorder, ov_get_HasTitleBar,
    ov_get_IsAlwaysOnTop, ov_put_IsAlwaysOnTop,
    ov_get_IsMaximizable, ov_put_IsMaximizable,
    ov_get_IsMinimizable, ov_put_IsMinimizable,
    ov_get_IsModal, ov_put_IsModal,
    ov_get_IsResizable, ov_put_IsResizable,
    ov_get_State, ov_Maximize, ov_Minimize, ov_Restore, ov_SetBorderAndTitleBar,
};

static HRESULT WINAPI ov2_QueryInterface( void *iface, REFIID iid, void **out )
{
    return pres_QueryInterface( &pres_from_ov2( iface )->vt_base, iid, out );
}
static ULONG WINAPI ov2_AddRef( void *iface ) { return pres_AddRef( &pres_from_ov2( iface )->vt_base ); }
static ULONG WINAPI ov2_Release( void *iface ) { return pres_Release( &pres_from_ov2( iface )->vt_base ); }
static HRESULT WINAPI ov2_get_OptSize( void *iface, void **v ) { if (v) *v = NULL; return S_OK; }
static HRESULT WINAPI ov2_put_OptSize( void *iface, void *v ) { return S_OK; }
static HRESULT WINAPI ov2_MinimizeWithActivation( void *iface, boolean activate )
{
    return ov_Minimize( &pres_from_ov2( iface )->vt_overlapped );
}
static HRESULT WINAPI ov2_RestoreWithActivation( void *iface, boolean activate )
{
    return ov_Restore( &pres_from_ov2( iface )->vt_overlapped );
}
static const void *pres_ov2_vtbl[] =
{
    ov2_QueryInterface, ov2_AddRef, ov2_Release,
    pres_GetIids, pres_GetRuntimeClassName, pres_GetTrustLevel,
    ov2_MinimizeWithActivation, ov2_RestoreWithActivation,
    ov2_get_OptSize, ov2_put_OptSize,
    ov2_get_OptSize, ov2_put_OptSize,
    ov2_get_OptSize, ov2_put_OptSize,
};

struct app_window
{
    const void *vt_app_window;
    const void *vt_app_window2;
    struct winrt_obj core;
    HWND hwnd;
    struct app_window_titlebar *titlebar;
    struct overlapped_presenter *presenter;
};

static void WINAPI appwin_destroy( struct winrt_obj *obj )
{
    struct app_window *impl = CONTAINING_RECORD( obj, struct app_window, core );

    if (impl->titlebar) titlebar_Release( impl->titlebar );
    if (impl->presenter) pres_Release( impl->presenter );
    HeapFree( GetProcessHeap(), 0, impl );
}

static const struct winrt_flat_face_entry app_window_faces[] =
{
    { &IID_IAppWindow, offsetof( struct app_window, vt_app_window ) },
    { &IID_IAppWindow_v2, offsetof( struct app_window, vt_app_window ) },
    { &IID_IAppWindow2, offsetof( struct app_window, vt_app_window2 ) },
    { &IID_IAppWindow2_WinUI, offsetof( struct app_window, vt_app_window2 ) },
};
static const GUID *const app_window_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type app_window_type =
{
    "Microsoft.UI.Windowing.AppWindow",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, appwin_destroy, app_window_reject_iids, ARRAY_SIZE( app_window_reject_iids ),
    app_window_faces, ARRAY_SIZE( app_window_faces ),
};

static inline struct app_window *appwin_from_vt1( void *iface )
{
    return CONTAINING_RECORD( iface, struct app_window, vt_app_window );
}

static inline struct app_window *appwin_from_vt2( void *iface )
{
    return CONTAINING_RECORD( iface, struct app_window, vt_app_window2 );
}

static HRESULT WINAPI appwin_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct app_window *impl = appwin_from_vt1( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI appwin_AddRef( void *iface )
{
    return winrt_obj_addref( &appwin_from_vt1( iface )->core );
}

static ULONG WINAPI appwin_Release( void *iface )
{
    return winrt_obj_release( &appwin_from_vt1( iface )->core );
}

static HRESULT WINAPI appwin_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI appwin_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Microsoft.UI.Windowing.AppWindow", 32, name );
}

static HRESULT WINAPI appwin_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI appwin_get_Id( void *iface, WINWINDOWID *value )
{
    struct app_window *impl = appwin_from_vt1( iface );
    if (!value) return E_POINTER;
    value->value = (UINT64)(UINT_PTR)impl->hwnd;
    return S_OK;
}
static HRESULT WINAPI appwin_get_IsShownInSwitchers( void *iface, boolean *value ) { if (value) *value = TRUE; return S_OK; }
static HRESULT WINAPI appwin_put_IsShownInSwitchers( void *iface, boolean value ) { return S_OK; }
static HRESULT WINAPI appwin_get_IsVisible( void *iface, boolean *value )
{
    struct app_window *impl = appwin_from_vt1( iface );
    if (value) *value = impl->hwnd ? IsWindowVisible( impl->hwnd ) : FALSE;
    return S_OK;
}
static HRESULT WINAPI appwin_get_OwnerWindowId( void *iface, WINWINDOWID *value ) { if (value) value->value = 0; return S_OK; }
static HRESULT WINAPI appwin_get_Position( void *iface, POINT *value )
{
    struct app_window *impl = appwin_from_vt1( iface );
    RECT rc = {0};
    if (!value) return E_POINTER;
    if (impl->hwnd) GetWindowRect( impl->hwnd, &rc );
    value->x = rc.left;
    value->y = rc.top;
    return S_OK;
}
static HRESULT WINAPI appwin_get_Presenter( void *iface, void **value )
{
    struct app_window *impl = appwin_from_vt1( iface );
    struct overlapped_presenter *pres;
    if (!value) return E_POINTER;
    pres = InterlockedCompareExchangePointer( (void **)&impl->presenter, NULL, NULL );
    if (!pres)
    {
        struct overlapped_presenter *new_pres = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*new_pres) );
        if (!new_pres) return E_OUTOFMEMORY;
        new_pres->vt_base = pres_base_vtbl;
        new_pres->vt_overlapped = pres_ov_vtbl;
        new_pres->vt_overlapped2 = pres_ov2_vtbl;
        winrt_obj_init_flat( &new_pres->core, &pres_type, &new_pres->vt_base );
        new_pres->hwnd = impl->hwnd;
        new_pres->has_border = TRUE;
        new_pres->has_titlebar = TRUE;
        new_pres->is_maximizable = TRUE;
        new_pres->is_minimizable = TRUE;
        new_pres->is_resizable = TRUE;
        pres = InterlockedCompareExchangePointer( (void **)&impl->presenter, new_pres, NULL );
        if (pres) HeapFree( GetProcessHeap(), 0, new_pres );
        else pres = new_pres;
    }
    *value = &pres->vt_base;
    pres_AddRef( &pres->vt_base );
    return S_OK;
}
static HRESULT WINAPI appwin_get_Size( void *iface, SIZE *value )
{
    struct app_window *impl = appwin_from_vt1( iface );
    RECT rc = {0};
    if (!value) return E_POINTER;
    if (impl->hwnd) GetWindowRect( impl->hwnd, &rc );
    value->cx = rc.right - rc.left;
    value->cy = rc.bottom - rc.top;
    return S_OK;
}
static HRESULT WINAPI appwin_get_Title( void *iface, HSTRING *value )
{
    struct app_window *impl = appwin_from_vt1( iface );
    WCHAR buf[256];
    int len = impl->hwnd ? GetWindowTextW( impl->hwnd, buf, ARRAY_SIZE( buf ) ) : 0;
    return WindowsCreateString( buf, len, value );
}
static HRESULT WINAPI appwin_put_Title( void *iface, HSTRING value )
{
    struct app_window *impl = appwin_from_vt1( iface );
    const WCHAR *buf = WindowsGetStringRawBuffer( value, NULL );
    if (impl->hwnd && buf) SetWindowTextW( impl->hwnd, buf );
    return S_OK;
}
static HRESULT WINAPI appwin_get_TitleBar( void *iface, void **value )
{
    struct app_window *impl = appwin_from_vt1( iface );
    struct app_window_titlebar *tb;
    if (!value) return E_POINTER;
    tb = InterlockedCompareExchangePointer( (void **)&impl->titlebar, NULL, NULL );
    if (!tb)
    {
        struct app_window_titlebar *new_tb = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*new_tb) );
        if (!new_tb) return E_OUTOFMEMORY;
        new_tb->vtbl = titlebar_vtbl;
        new_tb->vtbl2 = titlebar2_vtbl;
        winrt_obj_init_flat( &new_tb->core, &titlebar_type, &new_tb->vtbl );
        new_tb->hwnd = impl->hwnd;
        new_tb->height = 32;
        tb = InterlockedCompareExchangePointer( (void **)&impl->titlebar, new_tb, NULL );
        if (tb) HeapFree( GetProcessHeap(), 0, new_tb );
        else tb = new_tb;
    }
    *value = tb;
    titlebar_AddRef( tb );
    return S_OK;
}
static HRESULT WINAPI appwin_Destroy( void *iface )
{
    struct app_window *impl = appwin_from_vt1( iface );
    if (impl->hwnd) DestroyWindow( impl->hwnd );
    return S_OK;
}
static HRESULT WINAPI appwin_Hide( void *iface )
{
    struct app_window *impl = appwin_from_vt1( iface );
    if (impl->hwnd) ShowWindow( impl->hwnd, SW_HIDE );
    return S_OK;
}
static HRESULT WINAPI appwin_Move( void *iface, POINT pos )
{
    struct app_window *impl = appwin_from_vt1( iface );
    if (impl->hwnd) SetWindowPos( impl->hwnd, NULL, pos.x, pos.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE );
    return S_OK;
}
static HRESULT WINAPI appwin_MoveAndResize( void *iface, RECT rc )
{
    struct app_window *impl = appwin_from_vt1( iface );
    if (impl->hwnd) SetWindowPos( impl->hwnd, NULL, rc.left, rc.top, rc.right, rc.bottom, SWP_NOZORDER | SWP_NOACTIVATE );
    return S_OK;
}
static HRESULT WINAPI appwin_MoveAndResizeWithDisplayArea( void *iface, RECT rc, void *area )
{
    return appwin_MoveAndResize( iface, rc );
}
static HRESULT WINAPI appwin_Resize( void *iface, SIZE sz )
{
    struct app_window *impl = appwin_from_vt1( iface );
    if (impl->hwnd) SetWindowPos( impl->hwnd, NULL, 0, 0, sz.cx, sz.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE );
    return S_OK;
}
static HRESULT WINAPI appwin_SetIcon( void *iface, HSTRING path ) { return S_OK; }
static HRESULT WINAPI appwin_SetIconWithIconId( void *iface, WINICONID id ) { return S_OK; }
static HRESULT WINAPI appwin_SetPresenter( void *iface, void *presenter ) { return S_OK; }
static HRESULT WINAPI appwin_SetPresenterByKind( void *iface, INT32 kind ) { return S_OK; }
static HRESULT WINAPI appwin_Show( void *iface )
{
    struct app_window *impl = appwin_from_vt1( iface );
    if (impl->hwnd) ShowWindow( impl->hwnd, SW_SHOW );
    return S_OK;
}
static HRESULT WINAPI appwin_ShowWithActivation( void *iface, boolean activate )
{
    struct app_window *impl = appwin_from_vt1( iface );
    if (impl->hwnd) ShowWindow( impl->hwnd, activate ? SW_SHOW : SW_SHOWNOACTIVATE );
    return S_OK;
}
static HRESULT WINAPI appwin_add_event( void *iface, void *handler, EventRegistrationToken *token )
{
    if (token) token->value = 1;
    return S_OK;
}
static HRESULT WINAPI appwin_remove_event( void *iface, EventRegistrationToken token ) { return S_OK; }

static HRESULT WINAPI appwin2_QueryInterface( void *iface, REFIID iid, void **out )
{
    return appwin_QueryInterface( &appwin_from_vt2( iface )->vt_app_window, iid, out );
}
static ULONG WINAPI appwin2_AddRef( void *iface ) { return appwin_AddRef( &appwin_from_vt2( iface )->vt_app_window ); }
static ULONG WINAPI appwin2_Release( void *iface ) { return appwin_Release( &appwin_from_vt2( iface )->vt_app_window ); }
static HRESULT WINAPI appwin2_get_ClientSize( void *iface, SIZE *value )
{
    struct app_window *impl = appwin_from_vt2( iface );
    RECT rc = {0};
    if (!value) return E_POINTER;
    if (impl->hwnd) GetClientRect( impl->hwnd, &rc );
    value->cx = rc.right - rc.left;
    value->cy = rc.bottom - rc.top;
    return S_OK;
}
static HRESULT WINAPI appwin2_ResizeClient( void *iface, SIZE sz )
{
    return appwin_Resize( &appwin_from_vt2( iface )->vt_app_window, sz );
}

static const void *app_window_vtbl[] =
{
    appwin_QueryInterface,                  /* 0 */
    appwin_AddRef,                          /* 1 */
    appwin_Release,                         /* 2 */
    appwin_GetIids,                         /* 3 */
    appwin_GetRuntimeClassName,             /* 4 */
    appwin_GetTrustLevel,                   /* 5 */
    appwin_get_Id,                          /* 6 */
    appwin_get_IsShownInSwitchers,          /* 7 */
    appwin_put_IsShownInSwitchers,          /* 8 */
    appwin_get_IsVisible,                   /* 9 */
    appwin_get_OwnerWindowId,               /* 10 */
    appwin_get_Position,                    /* 11 */
    appwin_get_Presenter,                   /* 12 */
    appwin_get_Size,                        /* 13 */
    appwin_get_Title,                       /* 14 */
    appwin_put_Title,                       /* 15 */
    appwin_get_TitleBar,                    /* 16 */
    appwin_Destroy,                         /* 17 */
    appwin_Hide,                            /* 18 */
    appwin_Move,                            /* 19 */
    appwin_MoveAndResize,                   /* 20 */
    appwin_MoveAndResizeWithDisplayArea,    /* 21 */
    appwin_Resize,                          /* 22 */
    appwin_SetIcon,                         /* 23 */
    appwin_SetIconWithIconId,               /* 24 */
    appwin_SetPresenter,                    /* 25 */
    appwin_SetPresenterByKind,              /* 26 */
    appwin_Show,                            /* 27 */
    appwin_ShowWithActivation,              /* 28 */
    appwin_add_event,                       /* 29: add_Changed */
    appwin_remove_event,                    /* 30: remove_Changed */
    appwin_add_event,                       /* 31: add_Closing */
    appwin_remove_event,                    /* 32: remove_Closing */
    appwin_add_event,                       /* 33: add_Destroying */
    appwin_remove_event,                    /* 34: remove_Destroying */
};

static HRESULT WINAPI appwin2_noop( void *iface ) { return S_OK; }
static HRESULT WINAPI appwin2_noop_arg( void *iface, void *arg ) { return S_OK; }
static HRESULT WINAPI appwin2_ShowOnce( void *iface, boolean requested )
{
    return appwin_Show( &appwin_from_vt2( iface )->vt_app_window );
}

static const void *app_window2_vtbl[] =
{
    appwin2_QueryInterface,                 /* 0 */
    appwin2_AddRef,                         /* 1 */
    appwin2_Release,                        /* 2 */
    appwin_GetIids,                         /* 3 */
    appwin_GetRuntimeClassName,             /* 4 */
    appwin_GetTrustLevel,                   /* 5 */
    appwin2_get_ClientSize,                 /* 6 */
    appwin2_noop,                           /* 7: MoveInZOrderAtBottom */
    appwin2_noop,                           /* 8: MoveInZOrderAtTop */
    appwin2_noop_arg,                       /* 9: MoveInZOrderBelow */
    appwin2_ResizeClient,                   /* 10: ResizeClient */
    appwin2_ShowOnce,                       /* 11: ShowOnceWithRequestedStartupState */
};

struct app_window_factory
{
    IActivationFactory IActivationFactory_iface;
    const void *vt_statics;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry app_window_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct app_window_factory, IActivationFactory_iface ) },
    { &IID_IAppWindowStatics, offsetof( struct app_window_factory, vt_statics ) },
    { &IID_IAppWindowStatics2, offsetof( struct app_window_factory, vt_statics ) },
};
static const GUID *const app_window_factory_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type app_window_factory_type =
{
    "Microsoft.UI.Windowing.AppWindow",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, app_window_factory_reject_iids, ARRAY_SIZE( app_window_factory_reject_iids ),
    app_window_factory_faces, ARRAY_SIZE( app_window_factory_faces ),
};

static struct app_window_factory *awf_from_act( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct app_window_factory, IActivationFactory_iface );
}

static struct app_window_factory *awf_from_stat( void *iface )
{
    return CONTAINING_RECORD( iface, struct app_window_factory, vt_statics );
}

static HRESULT WINAPI awf_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct app_window_factory *impl = awf_from_act( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI awf_AddRef( IActivationFactory *iface )
{
    return winrt_obj_addref( &awf_from_act( iface )->core );
}

static ULONG WINAPI awf_Release( IActivationFactory *iface )
{
    return winrt_obj_release( &awf_from_act( iface )->core );
}

static HRESULT WINAPI awf_GetIids( IActivationFactory *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI awf_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    return WindowsCreateString( L"Microsoft.UI.Windowing.AppWindow", 32, name );
}

static HRESULT WINAPI awf_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI awf_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl awf_vtbl =
{
    awf_QueryInterface, awf_AddRef, awf_Release,
    awf_GetIids, awf_GetRuntimeClassName, awf_GetTrustLevel,
    awf_ActivateInstance,
};

static HRESULT WINAPI aws_QueryInterface( void *iface, REFIID iid, void **out )
{
    return awf_QueryInterface( &awf_from_stat( iface )->IActivationFactory_iface, iid, out );
}

static ULONG WINAPI aws_AddRef( void *iface )
{
    return awf_AddRef( &awf_from_stat( iface )->IActivationFactory_iface );
}

static ULONG WINAPI aws_Release( void *iface )
{
    return awf_Release( &awf_from_stat( iface )->IActivationFactory_iface );
}

static HRESULT WINAPI aws_GetIids( void *iface, ULONG *count, IID **iids )
{
    return awf_GetIids( &awf_from_stat( iface )->IActivationFactory_iface, count, iids );
}

static HRESULT WINAPI aws_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return awf_GetRuntimeClassName( &awf_from_stat( iface )->IActivationFactory_iface, name );
}

static HRESULT WINAPI aws_GetTrustLevel( void *iface, TrustLevel *level )
{
    return awf_GetTrustLevel( &awf_from_stat( iface )->IActivationFactory_iface, level );
}

static HRESULT appwin_create_for_hwnd( HWND hwnd, void **out )
{
    struct app_window *aw;
    if (!out) return E_POINTER;
    *out = NULL;
    aw = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*aw) );
    if (!aw) return E_OUTOFMEMORY;
    aw->vt_app_window = app_window_vtbl;
    aw->vt_app_window2 = app_window2_vtbl;
    winrt_obj_init_flat( &aw->core, &app_window_type, &aw->vt_app_window );
    aw->hwnd = hwnd;
    *out = &aw->vt_app_window;
    return S_OK;
}

static HRESULT WINAPI aws_Create( void *iface, void **out ) { return appwin_create_for_hwnd( NULL, out ); }
static HRESULT WINAPI aws_CreateWithPresenter( void *iface, void *presenter, void **out ) { return appwin_create_for_hwnd( NULL, out ); }
static HRESULT WINAPI aws_CreateWithPresenterAndOwner( void *iface, void *presenter, WINWINDOWID owner, void **out ) { return appwin_create_for_hwnd( NULL, out ); }
static HRESULT WINAPI aws_GetFromWindowId( void *iface, WINWINDOWID id, void **out )
{
    TRACE( "iface %p, id %s, out %p\n", iface, wine_dbgstr_longlong( id.value ), out );
    return appwin_create_for_hwnd( (HWND)(UINT_PTR)id.value, out );
}

static const void *aws_vtbl[] =
{
    aws_QueryInterface, aws_AddRef, aws_Release,
    aws_GetIids, aws_GetRuntimeClassName, aws_GetTrustLevel,
    aws_Create,
    aws_CreateWithPresenter,
    aws_CreateWithPresenterAndOwner,
    aws_GetFromWindowId,
};

static struct app_window_factory app_window_factory_inst =
{
    { &awf_vtbl },
    aws_vtbl,
};

IActivationFactory *appwindow_factory = &app_window_factory_inst.IActivationFactory_iface;

/* Windows.UI.WindowManagement.AppWindow */
static const GUID IID_IWM_AppWindowStatics =
    { 0xff1f3ea3, 0xb769, 0x50ef, { 0x98, 0x73, 0x10, 0x8c, 0xd0, 0xe8, 0x97, 0x46 } };
static const GUID IID_IWM_AppWindow =
    { 0x663014a6, 0xb75e, 0x5dbd, { 0x99, 0x5c, 0xf0, 0x11, 0x7f, 0xa3, 0xfb, 0x61 } };
static const GUID IID_IWM_AppWindowTitleBar =
    { 0x6e932c84, 0xf644, 0x541d, { 0xa2, 0xd7, 0x0c, 0x26, 0x24, 0x37, 0x84, 0x2d } };
static const GUID IID_IWM_AppWindowFrame =
    { 0x9ee22601, 0x7e5d, 0x52af, { 0x84, 0x6b, 0x01, 0xdc, 0x6c, 0x29, 0x65, 0x67 } };
static const GUID IID_IWM_AppWindowFrameStyle =
    { 0xac412946, 0xe1ac, 0x5230, { 0x94, 0x4a, 0xc6, 0x08, 0x73, 0xdc, 0xf4, 0xa9 } };
static const GUID IID_IWM_AppWindowPresenter =
    { 0x5ae9ed73, 0xe1fd, 0x5317, { 0xad, 0x78, 0x5a, 0x3e, 0xd2, 0x71, 0xbb, 0xde } };
static const GUID IID_IWM_AppWindowPlacement =
    { 0x03dc815e, 0xe7a9, 0x5857, { 0x9c, 0x03, 0x7d, 0x67, 0x05, 0x94, 0x41, 0x0e } };
static const GUID IID_IWM_WindowManagementPreviewStatics =
    { 0x0f9725c6, 0xc004, 0x5a23, { 0x8f, 0xd2, 0x8d, 0x09, 0x2c, 0xe2, 0x70, 0x4a } };
static const GUID IID_IAsyncOperation_WMAppWindow =
    { 0x4167727a, 0x5df0, 0x5ed3, { 0xb6, 0x24, 0x16, 0x7c, 0x81, 0xbe, 0xff, 0x6b } };
static const GUID IID_IAsyncOperation_boolean_WM =
    { 0xcdb5efb3, 0x5788, 0x509d, { 0x9b, 0xe1, 0x71, 0xcc, 0xb8, 0xa3, 0x36, 0x2a } };
static const GUID IID_IAsyncAction_WM =
    { 0x5a648006, 0x843a, 0x4da9, { 0x86, 0x5b, 0x9d, 0x26, 0xe5, 0xdf, 0xad, 0x7b } };
static const GUID IID_IAsyncInfo_WM =
    { 0x00000036, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

enum wm_async_kind
{
    WM_ASYNC_ACTION = 0,
    WM_ASYNC_BOOL = 1,
    WM_ASYNC_APPWINDOW = 2,
};

struct wm_async_op
{
    const void *vtbl;
    const void *vt_info;
    struct winrt_obj core;
    enum wm_async_kind kind;
    IUnknown *handler;
    void *obj_result;
    boolean bool_result;
};

static void WINAPI wm_op_destroy( struct winrt_obj *obj )
{
    struct wm_async_op *impl = CONTAINING_RECORD( obj, struct wm_async_op, core );

    if (impl->handler) IUnknown_Release( impl->handler );
    if (impl->obj_result) IUnknown_Release( (IUnknown *)impl->obj_result );
    HeapFree( GetProcessHeap(), 0, impl );
}

static const struct winrt_flat_face_entry wm_op_faces[] =
{
    { NULL, offsetof( struct wm_async_op, vtbl ) },
    { &IID_IAsyncInfo_WM, offsetof( struct wm_async_op, vt_info ) },
};
static const struct winrt_type wm_op_type =
{
    "Windows.Foundation.IAsyncInfo",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, wm_op_destroy, NULL, 0,
    wm_op_faces, ARRAY_SIZE( wm_op_faces ),
};

static inline struct wm_async_op *wm_op_from_vt( void *iface )
{
    return CONTAINING_RECORD( iface, struct wm_async_op, vtbl );
}

static inline struct wm_async_op *wm_op_from_info( void *iface )
{
    return CONTAINING_RECORD( iface, struct wm_async_op, vt_info );
}

/* The kind-specific async result interface is chosen per instance; decline
 * every other interface including the tracker face (the legacy QI had no arm). */
static HRESULT WINAPI wm_op_extra_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct wm_async_op *impl = CONTAINING_RECORD( obj, struct wm_async_op, core );

    if ((impl->kind == WM_ASYNC_ACTION && IsEqualGUID( iid, &IID_IAsyncAction_WM )) ||
        (impl->kind == WM_ASYNC_BOOL && IsEqualGUID( iid, &IID_IAsyncOperation_boolean_WM )) ||
        (impl->kind == WM_ASYNC_APPWINDOW && IsEqualGUID( iid, &IID_IAsyncOperation_WMAppWindow )))
    {
        *out = (void *)&impl->vtbl;
        winrt_obj_addref( obj );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static HRESULT WINAPI wm_op_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct wm_async_op *impl = wm_op_from_vt( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI wm_op_AddRef( void *iface ) { return winrt_obj_addref( &wm_op_from_vt( iface )->core ); }

static ULONG WINAPI wm_op_Release( void *iface )
{
    return winrt_obj_release( &wm_op_from_vt( iface )->core );
}

static HRESULT WINAPI wm_op_GetIids( void *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}

static HRESULT WINAPI wm_op_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.IAsyncInfo", 29, name );
}

static HRESULT WINAPI wm_op_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

typedef HRESULT (WINAPI *wm_async_handler_invoke_fn)( IUnknown *handler, void *async_info, AsyncStatus status );

static HRESULT WINAPI wm_op_put_Completed( void *iface, IUnknown *handler )
{
    struct wm_async_op *impl = wm_op_from_vt( iface );
    IUnknown *old;
    if (handler) IUnknown_AddRef( handler );
    old = InterlockedExchangePointer( (void **)&impl->handler, handler );
    if (old) IUnknown_Release( old );
    if (handler)
    {
        wm_async_handler_invoke_fn invoke;
        invoke = (wm_async_handler_invoke_fn)((void **)handler->lpVtbl)[3];
        invoke( handler, &impl->vtbl, Completed );
    }
    return S_OK;
}

static HRESULT WINAPI wm_op_get_Completed( void *iface, IUnknown **handler )
{
    struct wm_async_op *impl = wm_op_from_vt( iface );
    if (!handler) return E_POINTER;
    *handler = impl->handler;
    if (*handler) IUnknown_AddRef( *handler );
    return S_OK;
}

static HRESULT WINAPI wm_op_GetResults_action( void *iface ) { return S_OK; }

static HRESULT WINAPI wm_op_GetResults_bool( void *iface, boolean *out )
{
    struct wm_async_op *impl = wm_op_from_vt( iface );
    if (out) *out = impl->bool_result;
    return S_OK;
}

static HRESULT WINAPI wm_op_GetResults_obj( void *iface, void **out )
{
    struct wm_async_op *impl = wm_op_from_vt( iface );
    if (!out) return E_POINTER;
    *out = impl->obj_result;
    if (*out) IUnknown_AddRef( (IUnknown *)*out );
    return S_OK;
}

static const void *wm_op_action_vtbl[] =
{
    wm_op_QueryInterface, wm_op_AddRef, wm_op_Release,
    wm_op_GetIids, wm_op_GetRuntimeClassName, wm_op_GetTrustLevel,
    wm_op_put_Completed, wm_op_get_Completed, wm_op_GetResults_action,
};

static const void *wm_op_bool_vtbl[] =
{
    wm_op_QueryInterface, wm_op_AddRef, wm_op_Release,
    wm_op_GetIids, wm_op_GetRuntimeClassName, wm_op_GetTrustLevel,
    wm_op_put_Completed, wm_op_get_Completed, wm_op_GetResults_bool,
};

static const void *wm_op_obj_vtbl[] =
{
    wm_op_QueryInterface, wm_op_AddRef, wm_op_Release,
    wm_op_GetIids, wm_op_GetRuntimeClassName, wm_op_GetTrustLevel,
    wm_op_put_Completed, wm_op_get_Completed, wm_op_GetResults_obj,
};

static HRESULT WINAPI wm_info_QueryInterface( void *iface, REFIID iid, void **out )
{
    return wm_op_QueryInterface( &wm_op_from_info( iface )->vtbl, iid, out );
}
static ULONG WINAPI wm_info_AddRef( void *iface ) { return wm_op_AddRef( &wm_op_from_info( iface )->vtbl ); }
static ULONG WINAPI wm_info_Release( void *iface ) { return wm_op_Release( &wm_op_from_info( iface )->vtbl ); }
static HRESULT WINAPI wm_info_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI wm_info_get_Status( void *iface, AsyncStatus *status ) { if (status) *status = Completed; return S_OK; }
static HRESULT WINAPI wm_info_get_ErrorCode( void *iface, HRESULT *hr ) { if (hr) *hr = S_OK; return S_OK; }
static HRESULT WINAPI wm_info_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI wm_info_Close( void *iface ) { return S_OK; }

static const void *wm_info_vtbl[] =
{
    wm_info_QueryInterface, wm_info_AddRef, wm_info_Release,
    wm_op_GetIids, wm_op_GetRuntimeClassName, wm_op_GetTrustLevel,
    wm_info_get_Id, wm_info_get_Status, wm_info_get_ErrorCode,
    wm_info_Cancel, wm_info_Close,
};

static HRESULT wm_async_create( enum wm_async_kind kind, void *obj_result, boolean bool_result, void **out )
{
    struct wm_async_op *op;
    if (!out) return E_POINTER;
    *out = NULL;
    op = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*op) );
    if (!op) return E_OUTOFMEMORY;
    op->vtbl = (kind == WM_ASYNC_ACTION) ? wm_op_action_vtbl :
               (kind == WM_ASYNC_BOOL)   ? wm_op_bool_vtbl   : wm_op_obj_vtbl;
    op->vt_info = wm_info_vtbl;
    winrt_obj_init_flat( &op->core, &wm_op_type, &op->vtbl );
    op->core.tracker_face = wm_op_extra_face;
    op->kind = kind;
    op->obj_result = obj_result;
    if (obj_result) IUnknown_AddRef( (IUnknown *)obj_result );
    op->bool_result = bool_result;
    *out = &op->vtbl;
    return S_OK;
}

struct wm_sub_obj
{
    const void *vtbl;
    const void *vtbl2;
    struct winrt_obj core;
    HWND hwnd;
    boolean extends_content;
    INT32 frame_style;
    Size size;
    Point offset;
};

static void WINAPI wm_sub_destroy( struct winrt_obj *obj )
{
    HeapFree( GetProcessHeap(), 0, CONTAINING_RECORD( obj, struct wm_sub_obj, core ) );
}

static const struct winrt_flat_face_entry wm_tb_faces[] =
{
    { &IID_IWM_AppWindowTitleBar, offsetof( struct wm_sub_obj, vtbl ) },
};
static const GUID *const wm_sub_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type wm_tb_type =
{
    "Windows.UI.WindowManagement.AppWindowTitleBar",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, wm_sub_destroy, wm_sub_reject_iids, ARRAY_SIZE( wm_sub_reject_iids ),
    wm_tb_faces, ARRAY_SIZE( wm_tb_faces ),
};

static const struct winrt_flat_face_entry wm_frame_faces[] =
{
    { &IID_IWM_AppWindowFrame, offsetof( struct wm_sub_obj, vtbl ) },
    { &IID_IWM_AppWindowFrameStyle, offsetof( struct wm_sub_obj, vtbl2 ) },
};
static const struct winrt_type wm_frame_type =
{
    "Windows.UI.WindowManagement.AppWindowFrame",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, wm_sub_destroy, wm_sub_reject_iids, ARRAY_SIZE( wm_sub_reject_iids ),
    wm_frame_faces, ARRAY_SIZE( wm_frame_faces ),
};

static const struct winrt_flat_face_entry wm_pres_faces[] =
{
    { &IID_IWM_AppWindowPresenter, offsetof( struct wm_sub_obj, vtbl ) },
};
static const struct winrt_type wm_pres_type =
{
    "Windows.UI.WindowManagement.AppWindowPresenter",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, wm_sub_destroy, wm_sub_reject_iids, ARRAY_SIZE( wm_sub_reject_iids ),
    wm_pres_faces, ARRAY_SIZE( wm_pres_faces ),
};

static const struct winrt_flat_face_entry wm_place_faces[] =
{
    { &IID_IWM_AppWindowPlacement, offsetof( struct wm_sub_obj, vtbl ) },
};
static const struct winrt_type wm_place_type =
{
    "Windows.UI.WindowManagement.AppWindowPlacement",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, wm_sub_destroy, wm_sub_reject_iids, ARRAY_SIZE( wm_sub_reject_iids ),
    wm_place_faces, ARRAY_SIZE( wm_place_faces ),
};

static inline struct wm_sub_obj *wm_sub_from_vt1( void *iface )
{
    return CONTAINING_RECORD( iface, struct wm_sub_obj, vtbl );
}

static inline struct wm_sub_obj *wm_sub_from_vt2( void *iface )
{
    return CONTAINING_RECORD( iface, struct wm_sub_obj, vtbl2 );
}

static HRESULT WINAPI wm_tb_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct wm_sub_obj *impl = wm_sub_from_vt1( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI wm_sub_AddRef( void *iface ) { return winrt_obj_addref( &wm_sub_from_vt1( iface )->core ); }
static ULONG WINAPI wm_sub_Release( void *iface )
{
    return winrt_obj_release( &wm_sub_from_vt1( iface )->core );
}
static HRESULT WINAPI wm_sub_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI wm_sub_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.WindowManagement.AppWindowTitleBar", 45, n );
}
static HRESULT WINAPI wm_sub_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT WINAPI wm_tb_get_Color( void *iface, void *val ) { if (val) *(void **)val = NULL; return S_OK; }
static HRESULT WINAPI wm_tb_put_Color( void *iface, void *val ) { return S_OK; }
static HRESULT WINAPI wm_tb_get_Extends( void *iface, boolean *val )
{
    if (val) *val = wm_sub_from_vt1( iface )->extends_content;
    return S_OK;
}
static HRESULT WINAPI wm_tb_put_Extends( void *iface, boolean val )
{
    wm_sub_from_vt1( iface )->extends_content = val;
    return S_OK;
}
static HRESULT WINAPI wm_tb_get_IsVisible( void *iface, boolean *val ) { if (val) *val = TRUE; return S_OK; }
static HRESULT WINAPI wm_tb_GetOcclusions( void *iface, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}

static const void *wm_tb_vtbl[] =
{
    wm_tb_QueryInterface, wm_sub_AddRef, wm_sub_Release,
    wm_sub_GetIids, wm_sub_GetRuntimeClassName, wm_sub_GetTrustLevel,
    wm_tb_get_Color, wm_tb_put_Color,
    wm_tb_get_Color, wm_tb_put_Color,
    wm_tb_get_Color, wm_tb_put_Color,
    wm_tb_get_Color, wm_tb_put_Color,
    wm_tb_get_Color, wm_tb_put_Color,
    wm_tb_get_Color, wm_tb_put_Color,
    wm_tb_get_Color, wm_tb_put_Color,
    wm_tb_get_Color, wm_tb_put_Color,
    wm_tb_get_Color, wm_tb_put_Color,
    wm_tb_get_Extends, wm_tb_put_Extends,
    wm_tb_get_Color, wm_tb_put_Color,
    wm_tb_get_Color, wm_tb_put_Color,
    wm_tb_get_Color, wm_tb_put_Color,
    wm_tb_get_IsVisible,
    wm_tb_GetOcclusions,
};

static HRESULT WINAPI wm_frame_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct wm_sub_obj *impl = wm_sub_from_vt1( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static HRESULT WINAPI wm_frame_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.WindowManagement.AppWindowFrame", 42, n );
}
static HRESULT WINAPI wm_frame_get_DragRegionVisuals( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static const void *wm_frame_vtbl[] =
{
    wm_frame_QueryInterface, wm_sub_AddRef, wm_sub_Release,
    wm_sub_GetIids, wm_frame_GetRuntimeClassName, wm_sub_GetTrustLevel,
    wm_frame_get_DragRegionVisuals,
};
static HRESULT WINAPI wm_fs_QueryInterface( void *iface, REFIID iid, void **out )
{
    return wm_frame_QueryInterface( &wm_sub_from_vt2( iface )->vtbl, iid, out );
}
static ULONG WINAPI wm_fs_AddRef( void *iface ) { return wm_sub_AddRef( &wm_sub_from_vt2( iface )->vtbl ); }
static ULONG WINAPI wm_fs_Release( void *iface ) { return wm_sub_Release( &wm_sub_from_vt2( iface )->vtbl ); }
static HRESULT WINAPI wm_fs_GetFrameStyle( void *iface, INT32 *style )
{
    if (style) *style = wm_sub_from_vt2( iface )->frame_style;
    return S_OK;
}
static HRESULT WINAPI wm_fs_SetFrameStyle( void *iface, INT32 style )
{
    wm_sub_from_vt2( iface )->frame_style = style;
    return S_OK;
}
static const void *wm_frame_style_vtbl[] =
{
    wm_fs_QueryInterface, wm_fs_AddRef, wm_fs_Release,
    wm_sub_GetIids, wm_frame_GetRuntimeClassName, wm_sub_GetTrustLevel,
    wm_fs_GetFrameStyle, wm_fs_SetFrameStyle,
};

static HRESULT WINAPI wm_pres_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct wm_sub_obj *impl = wm_sub_from_vt1( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static HRESULT WINAPI wm_pres_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.WindowManagement.AppWindowPresenter", 46, n );
}
static HRESULT WINAPI wm_pres_GetConfiguration( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI wm_pres_IsSupported( void *iface, INT32 kind, boolean *out ) { if (out) *out = TRUE; return S_OK; }
static HRESULT WINAPI wm_pres_RequestPresentation( void *iface, void *cfg, boolean *out ) { if (out) *out = TRUE; return S_OK; }
static HRESULT WINAPI wm_pres_RequestPresentationByKind( void *iface, INT32 kind, boolean *out ) { if (out) *out = TRUE; return S_OK; }
static const void *wm_pres_vtbl[] =
{
    wm_pres_QueryInterface, wm_sub_AddRef, wm_sub_Release,
    wm_sub_GetIids, wm_pres_GetRuntimeClassName, wm_sub_GetTrustLevel,
    wm_pres_GetConfiguration, wm_pres_IsSupported, wm_pres_RequestPresentation, wm_pres_RequestPresentationByKind,
};

static HRESULT WINAPI wm_place_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct wm_sub_obj *impl = wm_sub_from_vt1( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static HRESULT WINAPI wm_place_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.WindowManagement.AppWindowPlacement", 46, n );
}
static HRESULT WINAPI wm_place_get_DisplayRegion( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI wm_place_get_Offset( void *iface, Point *pt )
{
    if (pt) *pt = wm_sub_from_vt1( iface )->offset;
    return S_OK;
}
static HRESULT WINAPI wm_place_get_Size( void *iface, Size *sz )
{
    if (sz) *sz = wm_sub_from_vt1( iface )->size;
    return S_OK;
}
static const void *wm_place_vtbl[] =
{
    wm_place_QueryInterface, wm_sub_AddRef, wm_sub_Release,
    wm_sub_GetIids, wm_place_GetRuntimeClassName, wm_sub_GetTrustLevel,
    wm_place_get_DisplayRegion, wm_place_get_Offset, wm_place_get_Size,
};

struct wm_app_window
{
    const void *vtbl;
    struct winrt_obj core;
    HWND hwnd;
    HSTRING persisted_id;
    SRWLOCK persisted_lock;
    struct wm_sub_obj *titlebar;
    struct wm_sub_obj *frame;
    struct wm_sub_obj *presenter;
    LONG next_token;
};

static void WINAPI wm_aw_destroy( struct winrt_obj *obj )
{
    struct wm_app_window *impl = CONTAINING_RECORD( obj, struct wm_app_window, core );

    if (impl->persisted_id) WindowsDeleteString( impl->persisted_id );
    if (impl->titlebar) wm_sub_Release( &impl->titlebar->vtbl );
    if (impl->frame) wm_sub_Release( &impl->frame->vtbl );
    if (impl->presenter) wm_sub_Release( &impl->presenter->vtbl );
    if (impl->hwnd && IsWindow( impl->hwnd )) DestroyWindow( impl->hwnd );
    HeapFree( GetProcessHeap(), 0, impl );
}

static const struct winrt_flat_face_entry wm_app_window_faces[] =
{
    { &IID_IWM_AppWindow, offsetof( struct wm_app_window, vtbl ) },
};
static const GUID *const wm_app_window_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type wm_app_window_type =
{
    "Windows.UI.WindowManagement.AppWindow",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, wm_aw_destroy, wm_app_window_reject_iids, ARRAY_SIZE( wm_app_window_reject_iids ),
    wm_app_window_faces, ARRAY_SIZE( wm_app_window_faces ),
};

static inline struct wm_app_window *wm_aw_from_vt( void *iface )
{
    return CONTAINING_RECORD( iface, struct wm_app_window, vtbl );
}

static HRESULT WINAPI wm_aw_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct wm_app_window *impl = wm_aw_from_vt( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}

static ULONG WINAPI wm_aw_AddRef( void *iface ) { return winrt_obj_addref( &wm_aw_from_vt( iface )->core ); }

static ULONG WINAPI wm_aw_Release( void *iface )
{
    return winrt_obj_release( &wm_aw_from_vt( iface )->core );
}

static HRESULT WINAPI wm_aw_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI wm_aw_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.WindowManagement.AppWindow", 37, n );
}
static HRESULT WINAPI wm_aw_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI wm_aw_get_Content( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI wm_aw_get_DispatcherQueue( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }

static HRESULT WINAPI wm_aw_get_Frame( void *iface, void **out )
{
    struct wm_app_window *impl = wm_aw_from_vt( iface );
    struct wm_sub_obj *frame;
    if (!out) return E_POINTER;
    frame = impl->frame;
    if (!frame)
    {
        struct wm_sub_obj *created = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*created) );
        if (!created) return E_OUTOFMEMORY;
        created->vtbl = wm_frame_vtbl;
        created->vtbl2 = wm_frame_style_vtbl;
        winrt_obj_init_flat( &created->core, &wm_frame_type, &created->vtbl );
        created->hwnd = impl->hwnd;
        frame = InterlockedCompareExchangePointer( (void **)&impl->frame, created, NULL );
        if (frame)
            HeapFree( GetProcessHeap(), 0, created );
        else
            frame = created;
    }
    *out = &frame->vtbl;
    wm_sub_AddRef( &frame->vtbl );
    return S_OK;
}

static HRESULT WINAPI wm_aw_get_IsVisible( void *iface, boolean *out )
{
    struct wm_app_window *impl = wm_aw_from_vt( iface );
    if (out) *out = impl->hwnd ? IsWindowVisible( impl->hwnd ) : FALSE;
    return S_OK;
}

static HRESULT WINAPI wm_aw_get_PersistedStateId( void *iface, HSTRING *out )
{
    struct wm_app_window *impl = wm_aw_from_vt( iface );
    HRESULT hr;
    AcquireSRWLockShared( &impl->persisted_lock );
    hr = WindowsDuplicateString( impl->persisted_id, out );
    ReleaseSRWLockShared( &impl->persisted_lock );
    return hr;
}

static HRESULT WINAPI wm_aw_put_PersistedStateId( void *iface, HSTRING val )
{
    struct wm_app_window *impl = wm_aw_from_vt( iface );
    HSTRING copy = NULL, old;
    HRESULT hr = WindowsDuplicateString( val, &copy );
    if (FAILED( hr )) return hr;
    AcquireSRWLockExclusive( &impl->persisted_lock );
    old = impl->persisted_id;
    impl->persisted_id = copy;
    ReleaseSRWLockExclusive( &impl->persisted_lock );
    if (old) WindowsDeleteString( old );
    return S_OK;
}

static HRESULT WINAPI wm_aw_get_Presenter( void *iface, void **out )
{
    struct wm_app_window *impl = wm_aw_from_vt( iface );
    struct wm_sub_obj *presenter;
    if (!out) return E_POINTER;
    presenter = impl->presenter;
    if (!presenter)
    {
        struct wm_sub_obj *created = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*created) );
        if (!created) return E_OUTOFMEMORY;
        created->vtbl = wm_pres_vtbl;
        winrt_obj_init_flat( &created->core, &wm_pres_type, &created->vtbl );
        created->hwnd = impl->hwnd;
        presenter = InterlockedCompareExchangePointer( (void **)&impl->presenter, created, NULL );
        if (presenter)
            HeapFree( GetProcessHeap(), 0, created );
        else
            presenter = created;
    }
    *out = &presenter->vtbl;
    wm_sub_AddRef( &presenter->vtbl );
    return S_OK;
}

static HRESULT WINAPI wm_aw_get_Title( void *iface, HSTRING *out )
{
    struct wm_app_window *impl = wm_aw_from_vt( iface );
    WCHAR buf[256] = {0};
    int len = impl->hwnd ? GetWindowTextW( impl->hwnd, buf, ARRAYSIZE(buf) ) : 0;
    return WindowsCreateString( buf, len, out );
}

static HRESULT WINAPI wm_aw_put_Title( void *iface, HSTRING val )
{
    struct wm_app_window *impl = wm_aw_from_vt( iface );
    if (impl->hwnd)
    {
        const WCHAR *str = WindowsGetStringRawBuffer( val, NULL );
        SetWindowTextW( impl->hwnd, str ? str : L"" );
    }
    return S_OK;
}

static HRESULT WINAPI wm_aw_get_TitleBar( void *iface, void **out )
{
    struct wm_app_window *impl = wm_aw_from_vt( iface );
    struct wm_sub_obj *titlebar;
    if (!out) return E_POINTER;
    titlebar = impl->titlebar;
    if (!titlebar)
    {
        struct wm_sub_obj *created = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*created) );
        if (!created) return E_OUTOFMEMORY;
        created->vtbl = wm_tb_vtbl;
        winrt_obj_init_flat( &created->core, &wm_tb_type, &created->vtbl );
        created->hwnd = impl->hwnd;
        titlebar = InterlockedCompareExchangePointer( (void **)&impl->titlebar, created, NULL );
        if (titlebar)
            HeapFree( GetProcessHeap(), 0, created );
        else
            titlebar = created;
    }
    *out = &titlebar->vtbl;
    wm_sub_AddRef( &titlebar->vtbl );
    return S_OK;
}

static HRESULT WINAPI wm_aw_get_UIContext( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI wm_aw_get_WindowingEnvironment( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }

static HRESULT WINAPI wm_aw_CloseAsync( void *iface, void **out )
{
    struct wm_app_window *impl = wm_aw_from_vt( iface );
    if (impl->hwnd && IsWindow( impl->hwnd ))
    {
        DestroyWindow( impl->hwnd );
        impl->hwnd = NULL;
    }
    return wm_async_create( WM_ASYNC_ACTION, NULL, FALSE, out );
}

static HRESULT WINAPI wm_aw_GetPlacement( void *iface, void **out )
{
    struct wm_app_window *impl = wm_aw_from_vt( iface );
    struct wm_sub_obj *pl;
    RECT rc = { 0, 0, 400, 400 };
    if (!out) return E_POINTER;
    pl = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*pl) );
    if (!pl) return E_OUTOFMEMORY;
    pl->vtbl = wm_place_vtbl;
    winrt_obj_init_flat( &pl->core, &wm_place_type, &pl->vtbl );
    if (impl->hwnd) GetWindowRect( impl->hwnd, &rc );
    pl->offset.X = (float)rc.left;
    pl->offset.Y = (float)rc.top;
    pl->size.Width = (float)(rc.right - rc.left);
    pl->size.Height = (float)(rc.bottom - rc.top);
    *out = &pl->vtbl;
    return S_OK;
}

static HRESULT WINAPI wm_aw_GetDisplayRegions( void *iface, void **out ) { if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI wm_aw_RequestMoveToDisplayRegion( void *iface, void *dr ) { return S_OK; }
static HRESULT WINAPI wm_aw_RequestMoveAdjCur( void *iface ) { return S_OK; }
static HRESULT WINAPI wm_aw_RequestMoveAdjWin( void *iface, void *w ) { return S_OK; }
static HRESULT WINAPI wm_aw_RequestMoveRelWin( void *iface, void *w, Point pt ) { return S_OK; }
static HRESULT WINAPI wm_aw_RequestMoveRelCur( void *iface, Point pt ) { return S_OK; }
static HRESULT WINAPI wm_aw_RequestMoveRelDR( void *iface, void *dr, Point pt ) { return S_OK; }

static HRESULT WINAPI wm_aw_RequestSize( void *iface, Size sz )
{
    struct wm_app_window *impl = wm_aw_from_vt( iface );
    if (impl->hwnd)
        SetWindowPos( impl->hwnd, NULL, 0, 0, (int)sz.Width, (int)sz.Height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE );
    return S_OK;
}

static HRESULT WINAPI wm_aw_TryShowAsync( void *iface, void **out )
{
    struct wm_app_window *impl = wm_aw_from_vt( iface );
    if (impl->hwnd) ShowWindow( impl->hwnd, SW_SHOW );
    return wm_async_create( WM_ASYNC_BOOL, NULL, TRUE, out );
}

static HRESULT WINAPI wm_aw_add_event( void *iface, void *handler, INT64 *token )
{
    struct wm_app_window *impl = wm_aw_from_vt( iface );
    if (token) *token = InterlockedIncrement( &impl->next_token );
    return S_OK;
}
static HRESULT WINAPI wm_aw_remove_event( void *iface, INT64 token ) { return S_OK; }

static const void *wm_app_window_vtbl[] =
{
    wm_aw_QueryInterface, wm_aw_AddRef, wm_aw_Release,
    wm_aw_GetIids, wm_aw_GetRuntimeClassName, wm_aw_GetTrustLevel,
    wm_aw_get_Content,
    wm_aw_get_DispatcherQueue,
    wm_aw_get_Frame,
    wm_aw_get_IsVisible,
    wm_aw_get_PersistedStateId,
    wm_aw_put_PersistedStateId,
    wm_aw_get_Presenter,
    wm_aw_get_Title,
    wm_aw_put_Title,
    wm_aw_get_TitleBar,
    wm_aw_get_UIContext,
    wm_aw_get_WindowingEnvironment,
    wm_aw_CloseAsync,
    wm_aw_GetPlacement,
    wm_aw_GetDisplayRegions,
    wm_aw_RequestMoveToDisplayRegion,
    wm_aw_RequestMoveAdjCur,
    wm_aw_RequestMoveAdjWin,
    wm_aw_RequestMoveRelWin,
    wm_aw_RequestMoveRelCur,
    wm_aw_RequestMoveRelDR,
    wm_aw_RequestSize,
    wm_aw_TryShowAsync,
    wm_aw_add_event, wm_aw_remove_event,
    wm_aw_add_event, wm_aw_remove_event,
    wm_aw_add_event, wm_aw_remove_event,
};

static LRESULT CALLBACK wm_aw_wndproc( HWND hwnd, UINT msg, WPARAM wp, LPARAM lp )
{
    return DefWindowProcW( hwnd, msg, wp, lp );
}

static void wm_aw_ensure_class( void )
{
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    BOOL pending = FALSE;
    WNDCLASSEXW wc = { sizeof(wc) };
    if (InitOnceBeginInitialize( &once, 0, &pending, NULL ) && pending)
    {
        wc.lpfnWndProc = wm_aw_wndproc;
        wc.hInstance = GetModuleHandleW( NULL );
        wc.lpszClassName = L"WineAppWindowClass";
        RegisterClassExW( &wc );
        InitOnceComplete( &once, 0, NULL );
    }
}

struct wm_app_window_factory
{
    IActivationFactory IActivationFactory_iface;
    const void *vt_statics;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry wm_app_window_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct wm_app_window_factory, IActivationFactory_iface ) },
    { &IID_IWM_AppWindowStatics, offsetof( struct wm_app_window_factory, vt_statics ) },
};
static const GUID *const wm_app_window_factory_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type wm_app_window_factory_type =
{
    "Windows.UI.WindowManagement.AppWindow",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL,
    wm_app_window_factory_reject_iids, ARRAY_SIZE( wm_app_window_factory_reject_iids ),
    wm_app_window_factory_faces, ARRAY_SIZE( wm_app_window_factory_faces ),
};

static struct wm_app_window_factory *wm_awf_from_act( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct wm_app_window_factory, IActivationFactory_iface );
}
static struct wm_app_window_factory *wm_awf_from_stat( void *iface )
{
    return CONTAINING_RECORD( iface, struct wm_app_window_factory, vt_statics );
}

static HRESULT WINAPI wm_awf_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct wm_app_window_factory *impl = wm_awf_from_act( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI wm_awf_AddRef( IActivationFactory *iface ) { return winrt_obj_addref( &wm_awf_from_act( iface )->core ); }
static ULONG WINAPI wm_awf_Release( IActivationFactory *iface ) { return winrt_obj_release( &wm_awf_from_act( iface )->core ); }
static HRESULT WINAPI wm_awf_GetIids( IActivationFactory *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI wm_awf_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.WindowManagement.AppWindow", 37, n );
}
static HRESULT WINAPI wm_awf_GetTrustLevel( IActivationFactory *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI wm_awf_ActivateInstance( IActivationFactory *iface, IInspectable **out ) { return E_NOTIMPL; }

static const struct IActivationFactoryVtbl wm_awf_vtbl =
{
    wm_awf_QueryInterface, wm_awf_AddRef, wm_awf_Release,
    wm_awf_GetIids, wm_awf_GetRuntimeClassName, wm_awf_GetTrustLevel,
    wm_awf_ActivateInstance,
};

static HRESULT WINAPI wm_aws_QueryInterface( void *iface, REFIID iid, void **out )
{
    return wm_awf_QueryInterface( &wm_awf_from_stat( iface )->IActivationFactory_iface, iid, out );
}
static ULONG WINAPI wm_aws_AddRef( void *iface ) { return wm_awf_AddRef( &wm_awf_from_stat( iface )->IActivationFactory_iface ); }
static ULONG WINAPI wm_aws_Release( void *iface ) { return wm_awf_Release( &wm_awf_from_stat( iface )->IActivationFactory_iface ); }
static HRESULT WINAPI wm_aws_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI wm_aws_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.WindowManagement.AppWindow", 37, n );
}
static HRESULT WINAPI wm_aws_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT WINAPI wm_aws_TryCreateAsync( void *iface, void **out )
{
    struct wm_app_window *aw;
    HRESULT hr;
    TRACE( "iface %p, out %p\n", iface, out );
    if (!out) return E_POINTER;
    *out = NULL;
    wm_aw_ensure_class();
    aw = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*aw) );
    if (!aw) return E_OUTOFMEMORY;
    aw->vtbl = wm_app_window_vtbl;
    winrt_obj_init_flat( &aw->core, &wm_app_window_type, &aw->vtbl );
    aw->hwnd = CreateWindowExW( 0, L"WineAppWindowClass", L"", WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, 400, 400,
                                NULL, NULL, GetModuleHandleW( NULL ), NULL );
    hr = wm_async_create( WM_ASYNC_APPWINDOW, &aw->vtbl, FALSE, out );
    wm_aw_Release( &aw->vtbl );
    return hr;
}
static HRESULT WINAPI wm_aws_ClearAllPersistedState( void *iface ) { return S_OK; }
static HRESULT WINAPI wm_aws_ClearPersistedState( void *iface, HSTRING key ) { return S_OK; }

static const void *wm_aws_vtbl[] =
{
    wm_aws_QueryInterface, wm_aws_AddRef, wm_aws_Release,
    wm_aws_GetIids, wm_aws_GetRuntimeClassName, wm_aws_GetTrustLevel,
    wm_aws_TryCreateAsync,
    wm_aws_ClearAllPersistedState,
    wm_aws_ClearPersistedState,
};

static struct wm_app_window_factory wm_app_window_factory_inst =
{
    { &wm_awf_vtbl },
    wm_aws_vtbl,
};
IActivationFactory *uwp_appwindow_factory = &wm_app_window_factory_inst.IActivationFactory_iface;

/* Windows.UI.WindowManagement.Preview.WindowManagementPreview */
struct wm_preview_factory_obj
{
    IActivationFactory IActivationFactory_iface;
    const void *vt_statics;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry wm_preview_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct wm_preview_factory_obj, IActivationFactory_iface ) },
    { &IID_IWM_WindowManagementPreviewStatics, offsetof( struct wm_preview_factory_obj, vt_statics ) },
};
static const GUID *const wm_preview_factory_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type wm_preview_factory_type =
{
    "Windows.UI.WindowManagement.Preview.WindowManagementPreview",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL,
    wm_preview_factory_reject_iids, ARRAY_SIZE( wm_preview_factory_reject_iids ),
    wm_preview_factory_faces, ARRAY_SIZE( wm_preview_factory_faces ),
};

static struct wm_preview_factory_obj *wmp_from_act( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct wm_preview_factory_obj, IActivationFactory_iface );
}
static struct wm_preview_factory_obj *wmp_from_stat( void *iface )
{
    return CONTAINING_RECORD( iface, struct wm_preview_factory_obj, vt_statics );
}

static HRESULT WINAPI wmp_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct wm_preview_factory_obj *impl = wmp_from_act( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI wmp_AddRef( IActivationFactory *iface ) { return winrt_obj_addref( &wmp_from_act( iface )->core ); }
static ULONG WINAPI wmp_Release( IActivationFactory *iface ) { return winrt_obj_release( &wmp_from_act( iface )->core ); }
static HRESULT WINAPI wmp_GetIids( IActivationFactory *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI wmp_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.WindowManagement.Preview.WindowManagementPreview", 59, n );
}
static HRESULT WINAPI wmp_GetTrustLevel( IActivationFactory *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI wmp_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    if (out) *out = NULL;
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl wmp_act_vtbl =
{
    wmp_QueryInterface, wmp_AddRef, wmp_Release,
    wmp_GetIids, wmp_GetRuntimeClassName, wmp_GetTrustLevel,
    wmp_ActivateInstance,
};

static HRESULT WINAPI wmp_stat_QueryInterface( void *iface, REFIID iid, void **out )
{
    return wmp_QueryInterface( &wmp_from_stat( iface )->IActivationFactory_iface, iid, out );
}
static ULONG WINAPI wmp_stat_AddRef( void *iface ) { return winrt_obj_addref( &wmp_from_stat( iface )->core ); }
static ULONG WINAPI wmp_stat_Release( void *iface ) { return winrt_obj_release( &wmp_from_stat( iface )->core ); }
static HRESULT WINAPI wmp_stat_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI wmp_stat_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.WindowManagement.Preview.WindowManagementPreview", 59, n );
}
static HRESULT WINAPI wmp_stat_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI wmp_SetPreferredMinSize( void *iface, void *window, Size min_size ) { return S_OK; }

static const void *wmp_vtbl[] =
{
    wmp_stat_QueryInterface, wmp_stat_AddRef, wmp_stat_Release,
    wmp_stat_GetIids, wmp_stat_GetRuntimeClassName, wmp_stat_GetTrustLevel,
    wmp_SetPreferredMinSize,
};
static struct wm_preview_factory_obj wmp_factory_inst =
{
    { &wmp_act_vtbl },
    wmp_vtbl,
};
IActivationFactory *wm_preview_factory = &wmp_factory_inst.IActivationFactory_iface;

void windowing_object_init( void )
{
    winrt_obj_init_flat_refs( &app_window_factory_inst.core, &app_window_factory_type,
                              &app_window_factory_inst.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &wm_app_window_factory_inst.core, &wm_app_window_factory_type,
                              &wm_app_window_factory_inst.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &wmp_factory_inst.core, &wm_preview_factory_type,
                              &wmp_factory_inst.IActivationFactory_iface, 1 );
}
