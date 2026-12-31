/* WinRT Windows.UI.Xaml UWP Keyboard Accelerators, Commands, MenuFlyout,
 * ContentDialog, AutoSuggestBox, SplitView & TeachingTip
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

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <excpt.h>
#include "wine/exception.h"
#include "private.h"
#include "uwp_private.h"
#include "wine/winrt_tracker_face.h"
#include "controls_nav_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static const GUID *const uwp_dialog_args_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};

struct uwp_ka_args_wrap
{
    struct uwp_ka_invoked_args args;
    struct winrt_obj core;
};
static struct winrt_obj *uwp_ka_args_core( struct uwp_ka_invoked_args *a )
{
    return &CONTAINING_RECORD( a, struct uwp_ka_args_wrap, args )->core;
}
static void WINAPI uwp_ka_args_destroy( struct winrt_obj *obj )
{
    struct uwp_ka_args_wrap *w = CONTAINING_RECORD( obj, struct uwp_ka_args_wrap, core );
    if (w->args.element) IInspectable_Release( w->args.element );
    free( w );
}
static const struct winrt_flat_face_entry uwp_ka_args_faces[] =
{
    { &IID_IKeyboardAcceleratorInvokedEventArgs_UWP, offsetof( struct uwp_ka_invoked_args, IInspectable_iface ) },
};
static const struct winrt_type uwp_ka_args_type =
{
    "Windows.UI.Xaml.Input.KeyboardAcceleratorInvokedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_ka_args_destroy,
    uwp_dialog_args_reject_iids, ARRAY_SIZE( uwp_dialog_args_reject_iids ),
    uwp_ka_args_faces, ARRAY_SIZE( uwp_ka_args_faces ),
};
static HRESULT WINAPI uwp_ka_args_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_ka_invoked_args *a = CONTAINING_RECORD( iface, struct uwp_ka_invoked_args, IInspectable_iface );
    return winrt_obj_qi( uwp_ka_args_core( a ), iface, iid, out );
}
static ULONG WINAPI uwp_ka_args_AddRef( void *iface )
{
    struct uwp_ka_invoked_args *a = CONTAINING_RECORD( iface, struct uwp_ka_invoked_args, IInspectable_iface );
    return winrt_obj_addref( uwp_ka_args_core( a ) );
}
ULONG WINAPI uwp_ka_args_Release( void *iface )
{
    struct uwp_ka_invoked_args *a = CONTAINING_RECORD( iface, struct uwp_ka_invoked_args, IInspectable_iface );
    return winrt_obj_release( uwp_ka_args_core( a ) );
}
static HRESULT WINAPI uwp_ka_args_get_Handled( void *iface, boolean *out )
{
    if (out) *out = ((struct uwp_ka_invoked_args *)iface)->handled;
    return S_OK;
}
static HRESULT WINAPI uwp_ka_args_put_Handled( void *iface, boolean val )
{
    ((struct uwp_ka_invoked_args *)iface)->handled = val ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_ka_args_get_Element( void *iface, void **out )
{
    struct uwp_ka_invoked_args *a = (struct uwp_ka_invoked_args *)iface;
    if (!out) return E_POINTER;
    *out = a->element;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
const void *uwp_ka_args_vtbl[16] =
{
    [0] = uwp_ka_args_QI,
    [1] = uwp_ka_args_AddRef,
    [2] = uwp_ka_args_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_ka_args_get_Handled,
    [7] = uwp_ka_args_put_Handled,
    [8] = uwp_ka_args_get_Element,
    [9 ... 15] = uwp_generic_noop,
};

struct uwp_ka_invoked_args *uwp_ka_args_create( void )
{
    struct uwp_ka_args_wrap *w = calloc( 1, sizeof(*w) );
    if (!w) return NULL;
    w->args.IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ka_args_vtbl;
    winrt_obj_init_flat_refs( &w->core, &uwp_ka_args_type, &w->args.IInspectable_iface, 1 );
    return &w->args;
}

static HRESULT WINAPI uwp_ka_get_Key( void *iface, UINT *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = impl ? impl->accel_key : 0;
    return S_OK;
}
static HRESULT WINAPI uwp_ka_put_Key( void *iface, UINT val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl)
    {
        impl->accel_key = val;
        uwp_accel_register( impl, impl->accel_target, impl->accel_key, impl->accel_mods, impl->accel_enabled );
    }
    return S_OK;
}
static HRESULT WINAPI uwp_ka_get_Modifiers( void *iface, UINT *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = impl ? impl->accel_mods : 0;
    return S_OK;
}
static HRESULT WINAPI uwp_ka_put_Modifiers( void *iface, UINT val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl)
    {
        impl->accel_mods = val;
        uwp_accel_register( impl, impl->accel_target, impl->accel_key, impl->accel_mods, impl->accel_enabled );
    }
    return S_OK;
}
static HRESULT WINAPI uwp_ka_get_IsEnabled( void *iface, boolean *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = impl ? (impl->accel_enabled ? TRUE : FALSE) : TRUE;
    return S_OK;
}
static HRESULT WINAPI uwp_ka_put_IsEnabled( void *iface, boolean val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl)
    {
        impl->accel_enabled = val ? TRUE : FALSE;
        uwp_accel_register( impl, impl->accel_target, impl->accel_key, impl->accel_mods, impl->accel_enabled );
    }
    return S_OK;
}
static HRESULT WINAPI uwp_ka_get_ScopeOwner( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->accel_scope_owner : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static HRESULT WINAPI uwp_ka_put_ScopeOwner( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    if (impl->accel_scope_owner) IInspectable_Release( impl->accel_scope_owner );
    impl->accel_scope_owner = (IInspectable *)val;
    if (impl->accel_scope_owner) IInspectable_AddRef( impl->accel_scope_owner );
    return S_OK;
}
static HRESULT WINAPI uwp_ka_add_Invoked( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (tok) tok->value = 0;
    if (!impl || !handler) return S_OK;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->accel_invoked_reg, handler, tok );
}
static HRESULT WINAPI uwp_ka_remove_Invoked( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->accel_invoked_reg, tok );
}
const void *uwp_ka_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_ka_get_Key,
    [7] = uwp_ka_put_Key,
    [8] = uwp_ka_get_Modifiers,
    [9] = uwp_ka_put_Modifiers,
    [10] = uwp_ka_get_IsEnabled,
    [11] = uwp_ka_put_IsEnabled,
    [12] = uwp_ka_get_ScopeOwner,
    [13] = uwp_ka_put_ScopeOwner,
    [14] = uwp_ka_add_Invoked,
    [15] = uwp_ka_remove_Invoked,
    [16 ... 31] = uwp_generic_noop,
};

struct uwp_exec_req_args
{
    IInspectable IInspectable_iface;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    IInspectable *param;
    struct winrt_obj core;
};
static void WINAPI uwp_exec_args_destroy( struct winrt_obj *obj )
{
    struct uwp_exec_req_args *a = CONTAINING_RECORD( obj, struct uwp_exec_req_args, core );
    if (a->param) IInspectable_Release( a->param );
    free( a );
}
static const struct winrt_flat_face_entry uwp_exec_args_faces[] =
{
    { &IID_IExecuteRequestedEventArgs_UWP, offsetof( struct uwp_exec_req_args, IInspectable_iface ) },
};
static const struct winrt_type uwp_exec_args_type =
{
    "Windows.UI.Xaml.Input.ExecuteRequestedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_exec_args_destroy,
    uwp_dialog_args_reject_iids, ARRAY_SIZE( uwp_dialog_args_reject_iids ),
    uwp_exec_args_faces, ARRAY_SIZE( uwp_exec_args_faces ),
};
static HRESULT WINAPI uwp_exec_args_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_exec_req_args *a = CONTAINING_RECORD( iface, struct uwp_exec_req_args, IInspectable_iface );
    return winrt_obj_qi( &a->core, iface, iid, out );
}
static ULONG WINAPI uwp_exec_args_AddRef( void *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct uwp_exec_req_args, IInspectable_iface )->core );
}
static ULONG WINAPI uwp_exec_args_Release( void *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct uwp_exec_req_args, IInspectable_iface )->core );
}
static HRESULT WINAPI uwp_exec_args_get_Parameter( void *iface, void **out )
{
    struct uwp_exec_req_args *a = (struct uwp_exec_req_args *)iface;
    if (!out) return E_POINTER;
    *out = a->param;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static const void *uwp_exec_args_vtbl[16] =
{
    [0] = uwp_exec_args_QI,
    [1] = uwp_exec_args_AddRef,
    [2] = uwp_exec_args_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_exec_args_get_Parameter,
    [7 ... 15] = uwp_generic_noop,
};

static void uwp_exec_args_init( struct uwp_exec_req_args *args )
{
    args->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_exec_args_vtbl;
    winrt_obj_init_flat_refs( &args->core, &uwp_exec_args_type, &args->IInspectable_iface, 1 );
}

static HRESULT WINAPI uwp_xaml_cmd_add_ExecuteRequested( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (tok) tok->value = 0;
    if (!impl || !handler) return S_OK;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->exec_req_reg, handler, tok );
}
static HRESULT WINAPI uwp_xaml_cmd_remove_ExecuteRequested( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->exec_req_reg, tok );
}
const void *uwp_xaml_cmd_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6 ... 9] = uwp_generic_noop,
    [10] = uwp_ui7_get_KeyboardAccelerators,
    [11 ... 14] = uwp_generic_noop,
    [15] = uwp_btn_get_Command,
    [16] = uwp_btn_put_Command,
    [17] = uwp_xaml_cmd_add_ExecuteRequested,
    [18] = uwp_xaml_cmd_remove_ExecuteRequested,
    [19 ... 31] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_icmd_CanExecute( void *iface, void *param, boolean *out )
{
    if (out) *out = TRUE;
    return S_OK;
}
static HRESULT WINAPI uwp_icmd_Execute( void *iface, void *param )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_exec_req_args *args;
    IInspectable *sender;
    if (!impl) return S_OK;
    if (impl->command)
    {
        void *sub_cmd = NULL;
        if ((SUCCEEDED(IInspectable_QueryInterface( impl->command, &IID_ICommand_UWP, &sub_cmd )) ||
             SUCCEEDED(IInspectable_QueryInterface( impl->command, &IID_ICommand_UWP2, &sub_cmd ))) && sub_cmd)
        {
            struct command_iface *cmd = (struct command_iface *)sub_cmd;
            if (cmd->lpVtbl->Execute) cmd->lpVtbl->Execute( cmd, param );
            IUnknown_Release( (IUnknown *)sub_cmd );
        }
    }
    if (UWP_EV_CNT( impl, exec_req_reg ) > 0)
    {
        args = calloc( 1, sizeof(*args) );
        if (!args) return E_OUTOFMEMORY;
        uwp_exec_args_init( args );
        args->param = (IInspectable *)param;
        if (args->param) IInspectable_AddRef( args->param );
        sender = impl->outer ? impl->outer : &impl->IXamlUICommand_iface;
        uwp_fire_event_registry( &impl->events->exec_req_reg, sender, &args->IInspectable_iface, "ExecuteRequested" );
        uwp_exec_args_Release( &args->IInspectable_iface );
    }
    return S_OK;
}
const void *uwp_icmd_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6 ... 7] = uwp_generic_noop,
    [8] = uwp_icmd_CanExecute,
    [9] = uwp_icmd_Execute,
    [10 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_mfi_get_Text( void *iface, HSTRING *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *txt = uwp_elem_text( impl );
    if (!out) return E_POINTER;
    return WindowsCreateString( txt, (UINT32)wcslen( txt ), out );
}
static HRESULT WINAPI uwp_mfi_put_Text( void *iface, HSTRING val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *raw = val ? WindowsGetStringRawBuffer( val, NULL ) : L"";
    if (impl && raw) uwp_elem_set_text( impl, raw );
    return S_OK;
}
const void *uwp_mfi_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_mfi_get_Text,
    [7] = uwp_mfi_put_Text,
    [8] = uwp_btn_get_Command,
    [9] = uwp_btn_put_Command,
    [10] = uwp_btn_get_CommandParameter,
    [11] = uwp_btn_put_CommandParameter,
    [12] = uwp_btn_add_Click,
    [13] = uwp_btn_remove_Click,
    [14 ... 31] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_mfi3_get_AccelText( void *iface, HSTRING *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *txt = uwp_elem_accel_text( impl );
    if (!out) return E_POINTER;
    return WindowsCreateString( txt, wcslen( txt ), out );
}
static HRESULT WINAPI uwp_mfi3_put_AccelText( void *iface, HSTRING val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *raw = val ? WindowsGetStringRawBuffer( val, NULL ) : L"";
    if (impl && raw) uwp_elem_set_accel_text( impl, raw );
    return S_OK;
}
const void *uwp_mfi3_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_mfi3_get_AccelText,
    [7] = uwp_mfi3_put_AccelText,
    [8 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_tmfi_get_IsChecked( void *iface, boolean *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = (impl && impl->is_checked == 1) ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_tmfi_put_IsChecked( void *iface, boolean val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl)
    {
        impl->is_checked = val ? 1 : 0;
        if (val && (impl->class_flags & UWP_CF_RADIO_MENU_ITEM) && impl->parent && impl->parent->children_coll)
        {
            struct uwp_vec_view *children = CONTAINING_RECORD( impl->parent->children_coll, struct uwp_vec_view, IInspectable_iface );
            int idx = -1, j;
            for (j = 0; j < (int)children->count; j++)
                if (uwp_elem_from_any( children->items[j] ) == impl) { idx = j; break; }
            if (idx >= 0)
            {
                for (j = idx - 1; j >= 0; j--)
                {
                    struct uwp_element *sib = uwp_elem_from_any( children->items[j] );
                    if (!sib) continue;
                    if (uwp_is_separator( sib )) break;
                    if (sib->class_flags & UWP_CF_RADIO_MENU_ITEM) sib->is_checked = 0;
                }
                for (j = idx + 1; j < (int)children->count; j++)
                {
                    struct uwp_element *sib = uwp_elem_from_any( children->items[j] );
                    if (!sib) continue;
                    if (uwp_is_separator( sib )) break;
                    if (sib->class_flags & UWP_CF_RADIO_MENU_ITEM) sib->is_checked = 0;
                }
            }
        }
    }
    return S_OK;
}
const void *uwp_tmfi_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_tmfi_get_IsChecked,
    [7] = uwp_tmfi_put_IsChecked,
    [8 ... 15] = uwp_generic_noop,
};

const void *uwp_mfsi_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_panel_get_Children,
    [7] = uwp_mfi_get_Text,
    [8] = uwp_mfi_put_Text,
    [9 ... 15] = uwp_generic_noop,
};

HRESULT WINAPI uwp_mf2_ShowAt( void *iface, void *target, UINT64 pt_raw )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_element *target_el = uwp_elem_from_any( target );
    float fx = 0.0f, fy = 0.0f;
    HWND owner = NULL;
    POINT spt;
    UINT dpi;

    if (!impl) return S_OK;
    memcpy( &fx, &pt_raw, sizeof(float) );
    memcpy( &fy, (const char *)&pt_raw + sizeof(float), sizeof(float) );

    if (target_el && target_el->island_hwnd)
        owner = GetAncestor( target_el->island_hwnd, GA_ROOT );
    if (!owner) owner = GetActiveWindow();
    if (!owner) owner = GetForegroundWindow();
    if (!owner)
    {
        HWND ih = uwp_island_first_hwnd();
        if (ih) owner = GetAncestor( ih, GA_ROOT );
    }

    dpi = owner ? GetDpiForWindow( owner ) : 96;
    if (!dpi) dpi = 96;
    spt.x = MulDiv( (int)(fx + 0.5f), dpi, 96 );
    spt.y = MulDiv( (int)(fy + 0.5f), dpi, 96 );
    if (owner && IsWindow( owner ))
        ClientToScreen( owner, &spt );
    else
        GetCursorPos( &spt );

    TRACE( "IMenuFlyout2::ShowAt(%s, pt=%.1f,%.1f -> screen=%ld,%ld, owner=%p)\n",
           debugstr_w(impl->class_name), fx, fy, spt.x, spt.y, owner );

    if (UWP_EV_CNT( impl, flyout_opening_reg ) > 0)
    {
        IInspectable *sender = impl->outer ? impl->outer : &impl->IFlyout_iface;
        uwp_fire_event_registry( &impl->events->flyout_opening_reg, sender, NULL, "Flyout::Opening" );
    }

    uwp_show_flyout_popup( impl, owner, spt.x, spt.y );
    return S_OK;
}

static HRESULT WINAPI uwp_mf2_ShowAtWithOptions( void *iface, void *target, void *opts )
{
    POINT pt;
    UINT64 raw = 0;
    float fx, fy;
    HWND owner = GetActiveWindow();
    (void)opts;
    GetCursorPos( &pt );
    if (owner && IsWindow( owner )) ScreenToClient( owner, &pt );
    fx = (float)pt.x;
    fy = (float)pt.y;
    memcpy( &raw, &fx, sizeof(float) );
    memcpy( (char *)&raw + sizeof(float), &fy, sizeof(float) );
    return uwp_mf2_ShowAt( iface, target, raw );
}

const void *uwp_mf2_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_mf2_ShowAt,
    [7] = uwp_mf2_ShowAtWithOptions,
    [8 ... 15] = uwp_generic_noop,
};

/* --- IContentDialog, IContentDialog2, IContentDialogClosedEventArgs --- */
struct uwp_cd_closed_args
{
    const void *vtbl;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    int result;
    struct winrt_obj core;
};
static void WINAPI cd_closed_args_destroy( struct winrt_obj *obj )
{
    struct uwp_cd_closed_args *a = CONTAINING_RECORD( obj, struct uwp_cd_closed_args, core );
    free( a );
}
static const struct winrt_flat_face_entry cd_closed_args_faces[] =
{
    { &IID_IContentDialogClosedEventArgs_UWP, offsetof( struct uwp_cd_closed_args, vtbl ) },
};
static const struct winrt_type cd_closed_args_type =
{
    "Windows.UI.Xaml.Controls.ContentDialogClosedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, cd_closed_args_destroy,
    uwp_dialog_args_reject_iids, ARRAY_SIZE( uwp_dialog_args_reject_iids ),
    cd_closed_args_faces, ARRAY_SIZE( cd_closed_args_faces ),
};
static HRESULT WINAPI cd_closed_args_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_cd_closed_args *a = CONTAINING_RECORD( iface, struct uwp_cd_closed_args, vtbl );
    return winrt_obj_qi( &a->core, iface, iid, out );
}
static ULONG WINAPI cd_closed_args_AddRef( void *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct uwp_cd_closed_args, vtbl )->core );
}
static ULONG WINAPI cd_closed_args_Release( void *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct uwp_cd_closed_args, vtbl )->core );
}
static HRESULT WINAPI cd_closed_args_get_Result( void *iface, int *out )
{
    struct uwp_cd_closed_args *a = iface;
    if (out) *out = a ? a->result : 0;
    return S_OK;
}
static const void *uwp_cd_closed_args_vtbl[8] =
{
    cd_closed_args_QI,
    cd_closed_args_AddRef,
    cd_closed_args_Release,
    uwp_sub_GetIids,
    uwp_sub_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    cd_closed_args_get_Result,
    uwp_generic_noop,
};
static void cd_closed_args_init( struct uwp_cd_closed_args *args )
{
    args->vtbl = uwp_cd_closed_args_vtbl;
    winrt_obj_init_flat_refs( &args->core, &cd_closed_args_type, &args->vtbl, 1 );
}

struct cd_async_op
{
    const void *lpVtbl_op;
    const void *lpVtbl_info;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    void *handler;
    INT32 result;
    UINT32 status;
    struct winrt_obj core;
};

static void cd_op_complete( struct cd_async_op *op, INT32 result );
static ULONG WINAPI cd_op_Release( void *iface );

static void uwp_cd_fire_closed( struct uwp_element *impl, int result )
{
    struct uwp_cd_closed_args *args;
    IInspectable *sender;
    if (!impl) return;
    if (impl->dialog && impl->dialog->dialog_hwnd && IsWindow( impl->dialog->dialog_hwnd ))
    {
        HWND dh = impl->dialog->dialog_hwnd;
        impl->dialog->dialog_hwnd = NULL;
        DestroyWindow( dh );
    }
    if (impl->dialog && impl->dialog->dialog_op)
    {
        struct cd_async_op *op = (struct cd_async_op *)impl->dialog->dialog_op;
        impl->dialog->dialog_op = NULL;
        cd_op_complete( op, result );
        cd_op_Release( &op->lpVtbl_op );
    }
    if (UWP_EV_CNT( impl, flyout_closed_reg ) > 0)
    {
        args = calloc( 1, sizeof(*args) );
        if (!args) return;
        cd_closed_args_init( args );
        args->result = result;
        sender = impl->outer ? impl->outer : &impl->IContentDialog_iface;
        uwp_fire_event_registry( &impl->events->flyout_closed_reg, sender, (IInspectable *)args, "ContentDialog::Closed" );
        cd_closed_args_Release( args );
    }
    {
        HWND ih = uwp_island_first_hwnd();
        HWND root = ih ? GetAncestor( ih, GA_ROOT ) : NULL;
        if (root && IsWindow( root ))
        {
            RedrawWindow( root, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN );
            PostMessageW( root, WM_NULL, 0, 0 );
        }
    }
    uwp_invalidate_window();
}

static LRESULT CALLBACK uwp_cd_popup_wndproc( HWND hwnd, UINT msg, WPARAM wp, LPARAM lp )
{
    struct uwp_element *impl = (struct uwp_element *)GetWindowLongPtrW( hwnd, GWLP_USERDATA );
    if (msg == WM_NCCREATE)
    {
        CREATESTRUCTW *cs = (CREATESTRUCTW *)lp;
        SetWindowLongPtrW( hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams );
        return DefWindowProcW( hwnd, msg, wp, lp );
    }
    if (msg == WM_DESTROY)
    {
        if (impl && impl->dialog && impl->dialog->dialog_hwnd == hwnd)
        {
            impl->dialog->dialog_hwnd = NULL;
            if (impl->dialog->dialog_op)
            {
                struct cd_async_op *op = (struct cd_async_op *)impl->dialog->dialog_op;
                impl->dialog->dialog_op = NULL;
                cd_op_complete( op, 0 );
                cd_op_Release( &op->lpVtbl_op );
            }
        }
        return 0;
    }
    if (msg == WM_ERASEBKGND)
        return 1;
    if (msg == WM_APP + 1)
    {
        if (IsWindow( hwnd ) && IsWindowVisible( hwnd ))
            SetFocus( hwnd );
        return 0;
    }
    if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && impl)
    {
        if (wp == VK_ESCAPE)
        {
            uwp_cd_fire_closed( impl, 0 );
            return 0;
        }
        if (wp == VK_RETURN)
        {
            int def_btn = impl->dialog ? impl->dialog->dialog_default_btn : 0;
            int res = (def_btn == 1) ? 1 : ((def_btn == 2) ? 2 : 0);
            uwp_cd_fire_closed( impl, res );
            return 0;
        }
    }
    if (msg == WM_LBUTTONUP && impl)
    {
        RECT rc;
        int mx = (short)LOWORD( lp ), my = (short)HIWORD( lp );
        GetClientRect( hwnd, &rc );
        if (my >= rc.bottom - 52 && my <= rc.bottom - 14)
        {
            int btn_w = (rc.right - rc.left - 36) / 3;
            const WCHAR *ptxt = impl->dialog ? impl->dialog->dialog_primary_text : L"";
            const WCHAR *stxt = impl->dialog ? impl->dialog->dialog_secondary_text : L"";
            if (mx >= rc.left + 12 && mx < rc.left + 12 + btn_w && ptxt[0])
                uwp_cd_fire_closed( impl, 1 );
            else if (mx >= rc.left + 18 + btn_w && mx < rc.left + 18 + 2 * btn_w && stxt[0])
                uwp_cd_fire_closed( impl, 2 );
            else if (mx >= rc.left + 24 + 2 * btn_w)
                uwp_cd_fire_closed( impl, 0 );
        }
        return 0;
    }
    if (msg == WM_PAINT && impl)
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint( hwnd, &ps );
        if (hdc)
        {
            const WCHAR *dtitle = impl->dialog ? impl->dialog->dialog_title : L"";
            const WCHAR *ptxt = impl->dialog ? impl->dialog->dialog_primary_text : L"";
            const WCHAR *stxt = impl->dialog ? impl->dialog->dialog_secondary_text : L"";
            const WCHAR *ctxt = impl->dialog ? impl->dialog->dialog_close_text : L"";
            BOOL light = uwp_is_light_theme( impl );
            COLORREF bg_cr = light ? RGB( 243, 243, 243 ) : RGB( 43, 43, 43 );
            COLORREF bd_cr = light ? RGB( 200, 200, 200 ) : RGB( 80, 80, 80 );
            COLORREF fg_cr = light ? RGB( 26, 26, 26 ) : RGB( 255, 255, 255 );
            COLORREF s_cr  = light ? RGB( 225, 225, 225 ) : RGB( 60, 60, 60 );
            RECT rc, trc, brc;
            HBRUSH bg_br = CreateSolidBrush( bg_cr );
            HBRUSH bd_br = CreateSolidBrush( bd_cr );
            HBRUSH p_br  = CreateSolidBrush( RGB( 0, 120, 212 ) );
            HBRUSH s_br  = CreateSolidBrush( s_cr );
            HFONT f_title = CreateFontW( -18, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                         CLEARTYPE_QUALITY, FF_SWISS, L"Segoe UI" );
            HFONT f_body  = CreateFontW( -14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                         CLEARTYPE_QUALITY, FF_SWISS, L"Segoe UI" );
            HGDIOBJ old_f = SelectObject( hdc, f_title );
            struct uwp_element *content_el = impl->content ? uwp_elem_from_any( impl->content ) : NULL;
            int btn_w, body_top;

            GetClientRect( hwnd, &rc );
            FillRect( hdc, &rc, bg_br );
            FrameRect( hdc, &rc, bd_br );
            SetBkMode( hdc, TRANSPARENT );
            SetTextColor( hdc, fg_cr );

            if (dtitle[0])
            {
                SetRect( &trc, 20, 16, rc.right - 20, 46 );
                DrawTextW( hdc, dtitle, -1, &trc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS );
                body_top = 52;
            }
            else
            {
                body_top = 18;
            }

            SelectObject( hdc, f_body );
            SetRect( &brc, 20, body_top, rc.right - 20, rc.bottom - 62 );
            if (content_el && content_el != impl)
            {
                if (!content_el->parent) content_el->parent = impl;
                if (impl->data_context && !content_el->data_context)
                    uwp_propagate_data_context( content_el, impl->data_context );
                uwp_gdi_paint_subtree( hdc, content_el, &brc, bg_cr );
            }
            else if (impl->template_root && impl->template_root != impl)
            {
                if (impl->data_context && !impl->template_root->data_context)
                    uwp_propagate_data_context( impl->template_root, impl->data_context );
                uwp_gdi_paint_subtree( hdc, impl->template_root, &brc, bg_cr );
            }
            else
            {
                DrawTextW( hdc, uwp_elem_text( impl ), -1, &brc, DT_LEFT | DT_WORDBREAK );
            }

            SetBkMode( hdc, TRANSPARENT );
            SelectObject( hdc, f_body );
            btn_w = (rc.right - rc.left - 36) / 3;
            if (ptxt[0])
            {
                RECT r1 = { 12, rc.bottom - 46, 12 + btn_w, rc.bottom - 14 };
                FillRect( hdc, &r1, p_br );
                SetTextColor( hdc, RGB( 255, 255, 255 ) );
                DrawTextW( hdc, ptxt, -1, &r1, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS );
            }
            SetTextColor( hdc, fg_cr );
            if (stxt[0])
            {
                RECT r2 = { 18 + btn_w, rc.bottom - 46, 18 + 2 * btn_w, rc.bottom - 14 };
                FillRect( hdc, &r2, s_br );
                DrawTextW( hdc, stxt, -1, &r2, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS );
            }
            {
                RECT r3 = { 24 + 2 * btn_w, rc.bottom - 46, rc.right - 12, rc.bottom - 14 };
                FillRect( hdc, &r3, s_br );
                DrawTextW( hdc, ctxt[0] ? ctxt : L"Cancel", -1, &r3,
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS );
            }

            SelectObject( hdc, old_f );
            DeleteObject( f_body );
            DeleteObject( f_title );
            DeleteObject( s_br );
            DeleteObject( p_br );
            DeleteObject( bd_br );
            DeleteObject( bg_br );
        }
        EndPaint( hwnd, &ps );
        return 0;
    }
    return DefWindowProcW( hwnd, msg, wp, lp );
}

static HRESULT WINAPI uwp_cd_get_Title( void *iface, IInspectable **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = (impl && impl->dialog) ? impl->dialog->dialog_title_obj : NULL;
    if (*out) IInspectable_AddRef( *out );
    return S_OK;
}
static HRESULT WINAPI uwp_cd_put_Title( void *iface, IInspectable *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_dialog_ext *d = uwp_elem_ensure_dialog( impl );
    if (!d) return S_OK;
    if (val) IInspectable_AddRef( val );
    if (d->dialog_title_obj) IInspectable_Release( d->dialog_title_obj );
    d->dialog_title_obj = val;
    d->dialog_title[0] = 0;
    if (val && !uwp_unbox_string( val, d->dialog_title, ARRAY_SIZE(d->dialog_title) ))
    {
        struct uwp_element *tel = uwp_elem_from_any( val );
        if (tel) uwp_paint_first_subtree_text( tel, d->dialog_title, ARRAY_SIZE(d->dialog_title), 0 );
    }
    return S_OK;
}
static HRESULT WINAPI uwp_cd_get_NullOut( void *iface, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_cd_get_BoolFalse( void *iface, boolean *out )
{
    if (out) *out = FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_cd_get_BoolTrue( void *iface, boolean *out )
{
    if (out) *out = TRUE;
    return S_OK;
}
static HRESULT WINAPI uwp_cd_get_PrimaryButtonText( void *iface, HSTRING *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *txt = (impl && impl->dialog) ? impl->dialog->dialog_primary_text : L"";
    if (!out) return E_POINTER;
    return WindowsCreateString( txt, wcslen( txt ), out );
}
static HRESULT WINAPI uwp_cd_put_PrimaryButtonText( void *iface, HSTRING val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *raw = val ? WindowsGetStringRawBuffer( val, NULL ) : L"";
    struct uwp_dialog_ext *d = uwp_elem_ensure_dialog( impl );
    if (d) lstrcpynW( d->dialog_primary_text, raw ? raw : L"", ARRAY_SIZE(d->dialog_primary_text) );
    return S_OK;
}
static HRESULT WINAPI uwp_cd_get_SecondaryButtonText( void *iface, HSTRING *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *txt = (impl && impl->dialog) ? impl->dialog->dialog_secondary_text : L"";
    if (!out) return E_POINTER;
    return WindowsCreateString( txt, wcslen( txt ), out );
}
static HRESULT WINAPI uwp_cd_put_SecondaryButtonText( void *iface, HSTRING val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *raw = val ? WindowsGetStringRawBuffer( val, NULL ) : L"";
    struct uwp_dialog_ext *d = uwp_elem_ensure_dialog( impl );
    if (d) lstrcpynW( d->dialog_secondary_text, raw ? raw : L"", ARRAY_SIZE(d->dialog_secondary_text) );
    return S_OK;
}
static HRESULT WINAPI uwp_cd_Hide( void *iface )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) uwp_cd_fire_closed( impl, 0 );
    return S_OK;
}
static const GUID IID_IAsyncOperation_ContentDialogResult_UWP =
    { 0x1f23bdd1, 0x06dc, 0x5be9, { 0x9a, 0x60, 0x0b, 0x4d, 0x94, 0xd4, 0xd7, 0x2c } };
static const GUID IID_IAsyncInfo_cd =
    { 0x00000036, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

static void WINAPI cd_op_destroy( struct winrt_obj *obj )
{
    struct cd_async_op *impl = CONTAINING_RECORD( obj, struct cd_async_op, core );
    if (impl->handler) IUnknown_Release( (IUnknown *)impl->handler );
    free( impl );
}
static const struct winrt_flat_face_entry cd_op_faces[] =
{
    { &IID_IAsyncOperation_ContentDialogResult_UWP, offsetof( struct cd_async_op, lpVtbl_op ) },
    { &IID_IAsyncInfo_cd, offsetof( struct cd_async_op, lpVtbl_info ) },
};
static const struct winrt_type cd_op_type =
{
    "Windows.Foundation.IAsyncOperation`1<Windows.UI.Xaml.Controls.ContentDialogResult>",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, cd_op_destroy,
    uwp_dialog_args_reject_iids, ARRAY_SIZE( uwp_dialog_args_reject_iids ),
    cd_op_faces, ARRAY_SIZE( cd_op_faces ),
};
static HRESULT WINAPI cd_op_QI( void *iface, REFIID iid, void **out )
{
    struct cd_async_op *impl = CONTAINING_RECORD( iface, struct cd_async_op, lpVtbl_op );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI cd_op_AddRef( void *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct cd_async_op, lpVtbl_op )->core );
}
static ULONG WINAPI cd_op_Release( void *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct cd_async_op, lpVtbl_op )->core );
}
static void cd_op_complete( struct cd_async_op *op, INT32 result )
{
    if (!op || op->status != 0) return;
    op->result = result;
    op->status = 1;
    if (op->handler)
    {
        const struct abi_async_op_completed_handler *ah = (const struct abi_async_op_completed_handler *)op->handler;
        ah->lpVtbl->Invoke( op->handler, &op->lpVtbl_op, 1 /* Completed */ );
    }
}
static HRESULT WINAPI cd_op_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI cd_op_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.IAsyncOperation`1<Windows.UI.Xaml.Controls.ContentDialogResult>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI cd_op_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI cd_op_put_Completed( void *iface, void *handler )
{
    struct cd_async_op *impl = CONTAINING_RECORD( iface, struct cd_async_op, lpVtbl_op );
    if (impl->handler) IUnknown_Release( (IUnknown *)impl->handler );
    impl->handler = handler;
    if (handler)
    {
        IUnknown_AddRef( (IUnknown *)handler );
        if (impl->status != 0)
        {
            const struct abi_async_op_completed_handler *ah = (const struct abi_async_op_completed_handler *)handler;
            ah->lpVtbl->Invoke( handler, &impl->lpVtbl_op, impl->status );
        }
    }
    return S_OK;
}
static HRESULT WINAPI cd_op_get_Completed( void *iface, void **out )
{
    struct cd_async_op *impl = CONTAINING_RECORD( iface, struct cd_async_op, lpVtbl_op );
    if (!out) return E_POINTER;
    *out = impl->handler;
    if (*out) IUnknown_AddRef( (IUnknown *)*out );
    return S_OK;
}
static HRESULT WINAPI cd_op_GetResults( void *iface, INT32 *res )
{
    struct cd_async_op *impl = CONTAINING_RECORD( iface, struct cd_async_op, lpVtbl_op );
    if (res) *res = impl->result;
    return S_OK;
}
static HRESULT WINAPI cd_info_QI( void *iface, REFIID iid, void **out )
{
    return cd_op_QI( &CONTAINING_RECORD( iface, struct cd_async_op, lpVtbl_info )->lpVtbl_op, iid, out );
}
static ULONG WINAPI cd_info_AddRef( void *iface )
{
    return cd_op_AddRef( &CONTAINING_RECORD( iface, struct cd_async_op, lpVtbl_info )->lpVtbl_op );
}
static ULONG WINAPI cd_info_Release( void *iface )
{
    return cd_op_Release( &CONTAINING_RECORD( iface, struct cd_async_op, lpVtbl_info )->lpVtbl_op );
}
static HRESULT WINAPI cd_info_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI cd_info_get_Status( void *iface, UINT32 *st )
{
    struct cd_async_op *impl = CONTAINING_RECORD( iface, struct cd_async_op, lpVtbl_info );
    if (st) *st = impl->status;
    return S_OK;
}
static HRESULT WINAPI cd_info_get_ErrorCode( void *iface, HRESULT *hr ) { if (hr) *hr = S_OK; return S_OK; }
static HRESULT WINAPI cd_info_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI cd_info_Close( void *iface ) { return S_OK; }

static const void * const cd_op_vtbl[] =
{
    cd_op_QI, cd_op_AddRef, cd_op_Release, cd_op_GetIids, cd_op_GetRuntimeClassName, cd_op_GetTrustLevel,
    cd_op_put_Completed, cd_op_get_Completed, cd_op_GetResults,
};
static const void * const cd_info_vtbl[] =
{
    cd_info_QI, cd_info_AddRef, cd_info_Release, cd_op_GetIids, cd_op_GetRuntimeClassName, cd_op_GetTrustLevel,
    cd_info_get_Id, cd_info_get_Status, cd_info_get_ErrorCode, cd_info_Cancel, cd_info_Close,
};

static HRESULT WINAPI uwp_cd_ShowAsync( void *iface, void **out )
{
    static BOOL cls_reg = FALSE;
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_element *content_el;
    struct cd_async_op *op = NULL;
    HWND owner = NULL;
    RECT orc = { 100, 100, 900, 700 };
    int dw = 420, dh = 220, dx, dy, max_w, max_h;

    if ((op = calloc( 1, sizeof(*op) )))
    {
        op->lpVtbl_op = cd_op_vtbl;
        op->lpVtbl_info = cd_info_vtbl;
        winrt_obj_init_flat_refs( &op->core, &cd_op_type, &op->lpVtbl_op, 1 );
        op->status = 0; /* Started */
        op->result = 0;
    }
    if (out)
    {
        if (op)
        {
            cd_op_AddRef( &op->lpVtbl_op );
            *out = &op->lpVtbl_op;
        }
        else *out = NULL;
    }
    if (!impl)
    {
        if (op) { cd_op_complete( op, 0 ); cd_op_Release( &op->lpVtbl_op ); }
        return S_OK;
    }

    uwp_fire_loaded_tree( impl );

    {
        HWND ih = uwp_island_first_hwnd();
        if (ih) owner = GetAncestor( ih, GA_ROOT );
    }
    if (!owner) owner = GetActiveWindow();
    if (owner && IsWindow( owner ))
        GetWindowRect( owner, &orc );
    max_w = max( 380, (int)(orc.right - orc.left) - 48 );
    max_h = max( 180, (int)(orc.bottom - orc.top) - 48 );

    content_el = impl->content ? uwp_elem_from_any( impl->content ) : NULL;
    if (content_el && content_el != impl)
    {
        double nw, nh;
        if (!content_el->parent) content_el->parent = impl;
        if (impl->data_context && !content_el->data_context)
            uwp_propagate_data_context( content_el, impl->data_context );
        nw = uwp_measure_natural_width( content_el, 0 );
        if (nw > 40.0) dw = max( dw, min( max_w, (int)(nw + 48.0) ) );
        nh = uwp_measure_natural_height( content_el, max( 200, dw - 40 ), 0 );
        if (nh > 20.0) dh = max( dh, min( max_h, (int)(nh + 128.0) ) );
    }
    dx = (orc.left + orc.right - dw) / 2;
    dy = (orc.top + orc.bottom - dh) / 2;

    if (!cls_reg)
    {
        WNDCLASSEXW wc = { .cbSize = sizeof(wc) };
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = uwp_cd_popup_wndproc;
        wc.hInstance = GetModuleHandleW( NULL );
        wc.hCursor = LoadCursorW( NULL, (LPCWSTR)IDC_ARROW );
        wc.lpszClassName = L"WineUwpContentDialogPopup";
        RegisterClassExW( &wc );
        cls_reg = TRUE;
    }
    {
        struct uwp_dialog_ext *d = uwp_elem_ensure_dialog( impl );
        if (d)
        {
            if (d->dialog_op)
            {
                struct cd_async_op *old_op = (struct cd_async_op *)d->dialog_op;
                d->dialog_op = NULL;
                cd_op_complete( old_op, 0 );
                cd_op_Release( &old_op->lpVtbl_op );
            }
            if (d->dialog_hwnd && IsWindow( d->dialog_hwnd ))
            {
                HWND old_hw = d->dialog_hwnd;
                d->dialog_hwnd = NULL;
                DestroyWindow( old_hw );
            }
            d->dialog_op = op;
            d->dialog_hwnd = CreateWindowExW( WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                                              L"WineUwpContentDialogPopup", L"",
                                              WS_POPUP | WS_VISIBLE,
                                              dx, dy, dw, dh,
                                              owner, NULL, GetModuleHandleW( NULL ), impl );
            if (d->dialog_hwnd)
            {
                InvalidateRect( d->dialog_hwnd, NULL, FALSE );
                UpdateWindow( d->dialog_hwnd );
                PostMessageW( d->dialog_hwnd, WM_APP + 1, 0, 0 );
            }
            else if (d->dialog_op)
            {
                struct cd_async_op *cur_op = (struct cd_async_op *)d->dialog_op;
                d->dialog_op = NULL;
                cd_op_complete( cur_op, 0 );
                cd_op_Release( &cur_op->lpVtbl_op );
            }
        }
        else if (op)
        {
            cd_op_complete( op, 0 );
            cd_op_Release( &op->lpVtbl_op );
        }
    }
    return S_OK;
}

const void *uwp_cd_vtbl[48] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_cd_get_Title,
    [7] = uwp_cd_put_Title,
    [8] = uwp_cd_get_NullOut,
    [9] = uwp_generic_noop,
    [10] = uwp_cd_get_BoolFalse,
    [11] = uwp_generic_noop,
    [12] = uwp_cd_get_PrimaryButtonText,
    [13] = uwp_cd_put_PrimaryButtonText,
    [14] = uwp_cd_get_SecondaryButtonText,
    [15] = uwp_cd_put_SecondaryButtonText,
    [16] = uwp_cd_get_NullOut,
    [17] = uwp_generic_noop,
    [18] = uwp_cd_get_NullOut,
    [19] = uwp_generic_noop,
    [20] = uwp_cd_get_NullOut,
    [21] = uwp_generic_noop,
    [22] = uwp_cd_get_NullOut,
    [23] = uwp_generic_noop,
    [24] = uwp_cd_get_BoolTrue,
    [25] = uwp_generic_noop,
    [26] = uwp_cd_get_BoolTrue,
    [27] = uwp_generic_noop,
    [28] = uwp_ui_event_add,
    [29] = uwp_generic_noop,
    [30] = uwp_flyout_add_Closed,
    [31] = uwp_flyout_remove_Closed,
    [32] = uwp_ui_event_add,
    [33] = uwp_generic_noop,
    [34] = uwp_ui_event_add,
    [35] = uwp_generic_noop,
    [36] = uwp_ui_event_add,
    [37] = uwp_generic_noop,
    [38] = uwp_cd_Hide,
    [39] = uwp_cd_ShowAsync,
    [40 ... 47] = uwp_generic_noop,
};

/* Windows.UI.Xaml.Controls.IContentDialog3 {9d9a089e-f954-4ede-b07f-6b069a9c0180}
 * (guid_v<IContentDialog3> in TerminalApp.dll): WinUI-era fork with ShowAsync as
 * the first member — vtable slot 6, ABI HRESULT f(this, placement, out). */
static HRESULT WINAPI uwp_cd3_ShowAsync( void *iface, INT32 placement, void **out )
{
    (void)placement;
    return uwp_cd_ShowAsync( iface, out );
}

const void *uwp_cd3_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_cd3_ShowAsync,    /* ShowAsync */
    [7 ... 15] = uwp_generic_noop,
};

static const GUID IID_IAutoSuggestBoxTextChangedEventArgs_UWP =
    { 0x3a6f7254, 0x1ed5, 0x4bc5, { 0xa0, 0x60, 0x65, 0x55, 0x30, 0xbc, 0xa6, 0xba } };
static const GUID IID_IAutoSuggestBoxTextChangedEventArgs_Alt_UWP =
    { 0x38c5e3a3, 0x5f44, 0x47f4, { 0xa4, 0x50, 0x1c, 0x5e, 0x1f, 0x4d, 0x4b, 0x9f } };
static const GUID IID_IAutoSuggestBoxQuerySubmittedEventArgs_UWP =
    { 0x78dcb116, 0x818a, 0x4cb5, { 0xbc, 0xa7, 0x38, 0x2c, 0xe6, 0xdd, 0xc9, 0x0d } };
static const GUID IID_IAutoSuggestBoxQuerySubmittedEventArgs_Alt_UWP =
    { 0xd5f5b0d0, 0x7d72, 0x4c76, { 0x9e, 0x77, 0x28, 0xa3, 0xd5, 0xa2, 0xe7, 0x11 } };
static const GUID IID_IAutoSuggestBoxSuggestionChosenEventArgs_UWP =
    { 0x396f7254, 0x1ed5, 0x4bc5, { 0xa0, 0x60, 0x65, 0x55, 0x30, 0xbc, 0xa6, 0xba } };

struct asb_tc_args
{
    const void **lpVtbl;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    INT32 reason;
    struct winrt_obj core;
};
static void WINAPI asb_tc_args_destroy( struct winrt_obj *obj )
{
    struct asb_tc_args *a = CONTAINING_RECORD( obj, struct asb_tc_args, core );
    free( a );
}
static const struct winrt_flat_face_entry asb_tc_args_faces[] =
{
    { &IID_IAutoSuggestBoxTextChangedEventArgs_UWP, offsetof( struct asb_tc_args, lpVtbl ) },
    { &IID_IAutoSuggestBoxTextChangedEventArgs_Alt_UWP, offsetof( struct asb_tc_args, lpVtbl ) },
};
static const struct winrt_type asb_tc_args_type =
{
    "Windows.UI.Xaml.Controls.AutoSuggestBoxTextChangedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, asb_tc_args_destroy,
    uwp_dialog_args_reject_iids, ARRAY_SIZE( uwp_dialog_args_reject_iids ),
    asb_tc_args_faces, ARRAY_SIZE( asb_tc_args_faces ),
};
static HRESULT WINAPI asb_tc_QI( void *iface, REFIID iid, void **out )
{
    struct asb_tc_args *a = CONTAINING_RECORD( iface, struct asb_tc_args, lpVtbl );
    HRESULT hr;
    if (!out) return E_POINTER;
    hr = winrt_obj_qi( &a->core, iface, iid, out );
    if (hr != S_OK && !IsEqualGUID( iid, &IID_IReferenceTracker ))
        FIXME( "asb_tc_args unsupported iid %s\n", debugstr_guid( iid ) );
    return hr;
}
static ULONG WINAPI asb_tc_AddRef( void *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct asb_tc_args, lpVtbl )->core );
}
static ULONG WINAPI asb_tc_Release( void *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct asb_tc_args, lpVtbl )->core );
}
static HRESULT WINAPI asb_tc_GetIids( void *iface, ULONG *cnt, IID **iids )
{
    IID *out;
    if (!cnt || !iids) return E_POINTER;
    out = CoTaskMemAlloc( sizeof(IID) );
    if (!out) return E_OUTOFMEMORY;
    out[0] = IID_IAutoSuggestBoxTextChangedEventArgs_UWP;
    *cnt = 1;
    *iids = out;
    return S_OK;
}
static HRESULT WINAPI asb_tc_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.UI.Xaml.Controls.AutoSuggestBoxTextChangedEventArgs";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}
static HRESULT WINAPI asb_tc_GetTrustLevel( void *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI asb_tc_get_Reason( void *iface, INT32 *val )
{
    struct asb_tc_args *a = iface;
    if (val) *val = a->reason;
    return S_OK;
}
static HRESULT WINAPI asb_tc_put_Reason( void *iface, INT32 val )
{
    struct asb_tc_args *a = iface;
    a->reason = val;
    return S_OK;
}
static HRESULT WINAPI asb_tc_CheckCurrent( void *iface, boolean *val )
{
    if (val) *val = TRUE;
    return S_OK;
}
static const void *asb_tc_vtbl[] =
{
    asb_tc_QI, asb_tc_AddRef, asb_tc_Release,
    asb_tc_GetIids, asb_tc_GetRuntimeClassName, asb_tc_GetTrustLevel,
    asb_tc_get_Reason, asb_tc_put_Reason, asb_tc_CheckCurrent,
};
static void asb_tc_args_init( struct asb_tc_args *args )
{
    args->lpVtbl = asb_tc_vtbl;
    winrt_obj_init_flat_refs( &args->core, &asb_tc_args_type, &args->lpVtbl, 1 );
}

struct asb_qs_args
{
    const void **lpVtbl;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    HSTRING query_text;
    IInspectable *chosen_suggestion;
    struct winrt_obj core;
};
static void WINAPI asb_qs_args_destroy( struct winrt_obj *obj )
{
    struct asb_qs_args *a = CONTAINING_RECORD( obj, struct asb_qs_args, core );
    if (a->query_text) WindowsDeleteString( a->query_text );
    if (a->chosen_suggestion) IInspectable_Release( a->chosen_suggestion );
    free( a );
}
static const struct winrt_flat_face_entry asb_qs_args_faces[] =
{
    { &IID_IAutoSuggestBoxQuerySubmittedEventArgs_UWP, offsetof( struct asb_qs_args, lpVtbl ) },
    { &IID_IAutoSuggestBoxQuerySubmittedEventArgs_Alt_UWP, offsetof( struct asb_qs_args, lpVtbl ) },
};
static const struct winrt_type asb_qs_args_type =
{
    "Windows.UI.Xaml.Controls.AutoSuggestBoxQuerySubmittedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, asb_qs_args_destroy,
    uwp_dialog_args_reject_iids, ARRAY_SIZE( uwp_dialog_args_reject_iids ),
    asb_qs_args_faces, ARRAY_SIZE( asb_qs_args_faces ),
};
static HRESULT WINAPI asb_qs_QI( void *iface, REFIID iid, void **out )
{
    struct asb_qs_args *a = CONTAINING_RECORD( iface, struct asb_qs_args, lpVtbl );
    HRESULT hr;
    if (!out) return E_POINTER;
    hr = winrt_obj_qi( &a->core, iface, iid, out );
    if (hr != S_OK && !IsEqualGUID( iid, &IID_IReferenceTracker ))
        FIXME( "asb_qs_args unsupported iid %s\n", debugstr_guid( iid ) );
    return hr;
}
static ULONG WINAPI asb_qs_AddRef( void *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct asb_qs_args, lpVtbl )->core );
}
static ULONG WINAPI asb_qs_Release( void *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct asb_qs_args, lpVtbl )->core );
}
static HRESULT WINAPI asb_qs_GetIids( void *iface, ULONG *cnt, IID **iids )
{
    IID *out;
    if (!cnt || !iids) return E_POINTER;
    out = CoTaskMemAlloc( sizeof(IID) );
    if (!out) return E_OUTOFMEMORY;
    out[0] = IID_IAutoSuggestBoxQuerySubmittedEventArgs_UWP;
    *cnt = 1;
    *iids = out;
    return S_OK;
}
static HRESULT WINAPI asb_qs_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.UI.Xaml.Controls.AutoSuggestBoxQuerySubmittedEventArgs";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}
static HRESULT WINAPI asb_qs_GetTrustLevel( void *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI asb_qs_get_QueryText( void *iface, HSTRING *val )
{
    struct asb_qs_args *a = iface;
    if (!val) return E_POINTER;
    return WindowsDuplicateString( a->query_text, val );
}
static HRESULT WINAPI asb_qs_get_ChosenSuggestion( void *iface, IInspectable **val )
{
    struct asb_qs_args *a = iface;
    if (!val) return E_POINTER;
    *val = a->chosen_suggestion;
    if (*val) IInspectable_AddRef( *val );
    return S_OK;
}
static const void *asb_qs_vtbl[] =
{
    asb_qs_QI, asb_qs_AddRef, asb_qs_Release,
    asb_qs_GetIids, asb_qs_GetRuntimeClassName, asb_qs_GetTrustLevel,
    asb_qs_get_QueryText, asb_qs_get_ChosenSuggestion,
};
static void asb_qs_args_init( struct asb_qs_args *args )
{
    args->lpVtbl = asb_qs_vtbl;
    winrt_obj_init_flat_refs( &args->core, &asb_qs_args_type, &args->lpVtbl, 1 );
}

struct asb_sc_args
{
    const void **lpVtbl;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    IInspectable *selected_item;
    struct winrt_obj core;
};
static void WINAPI asb_sc_args_destroy( struct winrt_obj *obj )
{
    struct asb_sc_args *a = CONTAINING_RECORD( obj, struct asb_sc_args, core );
    if (a->selected_item) IInspectable_Release( a->selected_item );
    free( a );
}
static const struct winrt_flat_face_entry asb_sc_args_faces[] =
{
    { &IID_IAutoSuggestBoxSuggestionChosenEventArgs_UWP, offsetof( struct asb_sc_args, lpVtbl ) },
};
static const struct winrt_type asb_sc_args_type =
{
    "Windows.UI.Xaml.Controls.AutoSuggestBoxSuggestionChosenEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, asb_sc_args_destroy,
    uwp_dialog_args_reject_iids, ARRAY_SIZE( uwp_dialog_args_reject_iids ),
    asb_sc_args_faces, ARRAY_SIZE( asb_sc_args_faces ),
};
static HRESULT WINAPI asb_sc_QI( void *iface, REFIID iid, void **out )
{
    struct asb_sc_args *a = CONTAINING_RECORD( iface, struct asb_sc_args, lpVtbl );
    return winrt_obj_qi( &a->core, iface, iid, out );
}
static ULONG WINAPI asb_sc_AddRef( void *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct asb_sc_args, lpVtbl )->core );
}
static ULONG WINAPI asb_sc_Release( void *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct asb_sc_args, lpVtbl )->core );
}
static HRESULT WINAPI asb_sc_GetIids( void *iface, ULONG *cnt, IID **iids )
{
    IID *out;
    if (!cnt || !iids) return E_POINTER;
    out = CoTaskMemAlloc( sizeof(IID) );
    if (!out) return E_OUTOFMEMORY;
    out[0] = IID_IAutoSuggestBoxSuggestionChosenEventArgs_UWP;
    *cnt = 1;
    *iids = out;
    return S_OK;
}
static HRESULT WINAPI asb_sc_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.UI.Xaml.Controls.AutoSuggestBoxSuggestionChosenEventArgs";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}
static HRESULT WINAPI asb_sc_get_SelectedItem( void *iface, IInspectable **val )
{
    struct asb_sc_args *a = iface;
    if (!val) return E_POINTER;
    *val = a->selected_item;
    if (*val) IInspectable_AddRef( *val );
    return S_OK;
}
static const void *asb_sc_vtbl[] =
{
    asb_sc_QI, asb_sc_AddRef, asb_sc_Release,
    asb_sc_GetIids, asb_sc_GetRuntimeClassName, asb_qs_GetTrustLevel,
    asb_sc_get_SelectedItem,
};
static void asb_sc_args_init( struct asb_sc_args *args )
{
    args->lpVtbl = asb_sc_vtbl;
    winrt_obj_init_flat_refs( &args->core, &asb_sc_args_type, &args->lpVtbl, 1 );
}

static HRESULT WINAPI uwp_asb_add_SuggestionChosen( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->asb_suggestion_chosen_reg, handler, tok );
}
static HRESULT WINAPI uwp_asb_remove_SuggestionChosen( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->asb_suggestion_chosen_reg, tok );
}
static HRESULT WINAPI uwp_asb_add_TextChanged( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    TRACE( "uwp_asb_add_TextChanged on %s (%s) handler=%p\n", debugstr_w(impl->class_name), debugstr_w(impl->name), handler );
    return xaml_event_registry_add( &ev->asb_text_changed_reg, handler, tok );
}
static HRESULT WINAPI uwp_asb_remove_TextChanged( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->asb_text_changed_reg, tok );
}
static HRESULT WINAPI uwp_asb_add_QuerySubmitted( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    TRACE( "uwp_asb_add_QuerySubmitted on %s (%s) handler=%p\n", debugstr_w(impl->class_name), debugstr_w(impl->name), handler );
    return xaml_event_registry_add( &ev->asb_query_submitted_reg, handler, tok );
}
static HRESULT WINAPI uwp_asb_remove_QuerySubmitted( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->asb_query_submitted_reg, tok );
}

void uwp_asb_fire_text_changed( struct uwp_element *el )
{
    void **handlers = NULL;
    unsigned int cnt, i;
    struct asb_tc_args *args;
    IInspectable *sender;

    if (!el) return;
    if (el->dp_cb_cnt > 0)
    {
        struct xaml_event_handler *cbs_snap[32];
        void *dps_snap[32];
        int snap_cnt = 0, ci;

        AcquireSRWLockShared( &el->dp_lock );
        for (ci = 0; ci < el->dp_cb_cnt && snap_cnt < (int)ARRAY_SIZE(cbs_snap); ci++)
        {
            if (el->dp_cbs[ci].callback)
            {
                cbs_snap[snap_cnt] = (struct xaml_event_handler *)el->dp_cbs[ci].callback;
                dps_snap[snap_cnt] = el->dp_cbs[ci].dp;
                IUnknown_AddRef( (IUnknown *)cbs_snap[snap_cnt] );
                snap_cnt++;
            }
        }
        ReleaseSRWLockShared( &el->dp_lock );

        for (ci = 0; ci < snap_cnt; ci++)
        {
            void *dp_sender = el->outer ? (void *)el->outer : (void *)&el->IDependencyObject_iface;
            struct xaml_event_handler *h = cbs_snap[ci];
            __TRY { h->lpVtbl->Invoke( h, dp_sender, dps_snap[ci] ); }
            __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
            __ENDTRY;
            IUnknown_Release( (IUnknown *)h );
        }
    }
    cnt = el->events ? xaml_event_registry_snapshot_alloc( &el->events->asb_text_changed_reg, &handlers ) : 0;
    if (!cnt) return;
    args = calloc( 1, sizeof(*args) );
    if (!args)
    {
        for (i = 0; i < cnt; i++) IUnknown_Release( (IUnknown *)handlers[i] );
        free( handlers );
        return;
    }
    asb_tc_args_init( args );
    args->reason = 0; /* UserInput */
    sender = el->outer ? el->outer : &el->IInspectable_iface;
    for (i = 0; i < cnt; i++)
    {
        struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[i];
        __TRY { h->lpVtbl->Invoke( h, sender, (IInspectable *)args ); }
        __EXCEPT_ALL { TRACE( "uwp_asb_fire_text_changed handler %u faulted\n", i ); }
        __ENDTRY;
        IUnknown_Release( (IUnknown *)h );
    }
    free( handlers );
    asb_tc_Release( args );
}

void uwp_asb_fire_suggestion_chosen( struct uwp_element *el, IInspectable *chosen )
{
    void **handlers = NULL;
    unsigned int cnt, i;
    struct asb_sc_args *args;
    IInspectable *sender;

    if (!el || !chosen) return;
    cnt = el->events ? xaml_event_registry_snapshot_alloc( &el->events->asb_suggestion_chosen_reg, &handlers ) : 0;
    if (!cnt) return;
    args = calloc( 1, sizeof(*args) );
    if (!args)
    {
        for (i = 0; i < cnt; i++) IUnknown_Release( (IUnknown *)handlers[i] );
        free( handlers );
        return;
    }
    asb_sc_args_init( args );
    args->selected_item = chosen;
    IInspectable_AddRef( chosen );
    sender = el->outer ? el->outer : &el->IInspectable_iface;
    for (i = 0; i < cnt; i++)
    {
        struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[i];
        __TRY { h->lpVtbl->Invoke( h, sender, (IInspectable *)args ); }
        __EXCEPT_ALL { TRACE( "uwp_asb_fire_suggestion_chosen handler %u faulted\n", i ); }
        __ENDTRY;
        IUnknown_Release( (IUnknown *)h );
    }
    free( handlers );
    asb_sc_Release( args );
}

void uwp_asb_fire_query_submitted_ex( struct uwp_element *el, IInspectable *chosen )
{
    void **handlers = NULL;
    unsigned int cnt, i;
    struct asb_qs_args *args;
    IInspectable *sender;

    if (!el) return;
    cnt = el->events ? xaml_event_registry_snapshot_alloc( &el->events->asb_query_submitted_reg, &handlers ) : 0;
    if (!cnt) return;
    args = calloc( 1, sizeof(*args) );
    if (!args)
    {
        for (i = 0; i < cnt; i++) IUnknown_Release( (IUnknown *)handlers[i] );
        free( handlers );
        return;
    }
    asb_qs_args_init( args );
    {
        const WCHAR *qt = uwp_elem_text( el );
        WindowsCreateString( qt, (UINT32)wcslen( qt ), &args->query_text );
    }
    if (chosen)
    {
        args->chosen_suggestion = chosen;
        IInspectable_AddRef( chosen );
    }
    sender = el->outer ? el->outer : &el->IInspectable_iface;
    TRACE( "uwp_asb_fire_query_submitted on %s (%s) query=%s chosen=%p handlers=%u\n",
           debugstr_w(el->class_name), debugstr_w(el->name), debugstr_w(uwp_elem_text( el )), chosen, cnt );
    for (i = 0; i < cnt; i++)
    {
        struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[i];
        __TRY { h->lpVtbl->Invoke( h, sender, (IInspectable *)args ); }
        __EXCEPT_ALL { TRACE( "uwp_asb_fire_query_submitted handler %u faulted\n", i ); }
        __ENDTRY;
        IUnknown_Release( (IUnknown *)h );
    }
    free( handlers );
    asb_qs_Release( args );
}

void uwp_asb_fire_query_submitted( struct uwp_element *el )
{
    uwp_asb_fire_query_submitted_ex( el, NULL );
}

int uwp_asb_get_suggestions( struct uwp_element *asb, IInspectable **out_items, int max_items )
{
    int count = 0;
    if (!asb || !out_items || max_items <= 0) return 0;
    if (!uwp_is_autosuggest( asb )) return 0;
    if (asb->items_source)
        count = (int)uwp_winrt_vec_snapshot( asb->items_source, out_items, (unsigned int)max_items );
    if (count == 0 && asb->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( asb->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int i;
        for (i = 0; v && i < v->count && count < max_items; i++)
        {
            if (v->items[i])
            {
                out_items[count] = v->items[i];
                IInspectable_AddRef( out_items[count] );
                count++;
            }
        }
    }
    return count;
}

BOOL uwp_asb_compute_popup_rect( const struct uwp_element *asb, int count, int win_w, int win_h,
                                 RECT *out_rc, int *out_item_h, int *out_vis_cnt, int *out_pad_y )
{
    float sc = (g_layout_scale > 0.25f) ? g_layout_scale : 1.0f;
    int item_h = max( 32, (int)(38.0f * sc + 0.5f) );
    int pad_y = max( 4, (int)(6.0f * sc + 0.5f) );
    int vis_cnt, pop_w, pop_h, x0, y0, bw;

    if (!asb || !asb->has_bounds || asb->visibility != 0 || count <= 0 || !out_rc) return FALSE;
    vis_cnt = min( count, 8 );
    bw = asb->bounds.right - asb->bounds.left;
    if (bw >= 560)
    {
        pop_w = 560;
        x0 = asb->bounds.left + (bw - pop_w) / 2;
    }
    else
    {
        pop_w = max( bw, (int)(320.0f * sc + 0.5f) );
        x0 = asb->bounds.left;
    }
    pop_h = pad_y * 2 + vis_cnt * item_h;
    if (win_w > 0 && x0 + pop_w > win_w - 4) x0 = max( 4, win_w - 4 - pop_w );
    y0 = asb->bounds.bottom + 2;
    if (win_h > 0 && y0 + pop_h > win_h - 4)
        pop_h = max( item_h + pad_y * 2, win_h - 4 - y0 );
    SetRect( out_rc, x0, y0, x0 + pop_w, y0 + pop_h );
    if (out_item_h) *out_item_h = item_h;
    if (out_vis_cnt) *out_vis_cnt = vis_cnt;
    if (out_pad_y) *out_pad_y = pad_y;
    return TRUE;
}

static void uwp_asb_collect_el_texts( const struct uwp_element *el, WCHAR *out_p, size_t max_p,
                                      WCHAR *out_s, size_t max_s, int depth )
{
    WCHAR rich_buf[512];
    const WCHAR *txt;
    if (!el || depth > 8 || el->visibility != 0) return;
    txt = uwp_elem_text( el );
    if (!txt[0] && el->inlines_coll && uwp_flatten_inlines_text( el, rich_buf, ARRAY_SIZE(rich_buf) ) > 0)
        txt = rich_buf;
    if (!txt[0] && uwp_elem_automation_name( el )[0])
        txt = uwp_elem_automation_name( el );
    if (txt[0] && !uwp_is_font_icon( el ) && !(wcslen( txt ) == 1 && (UINT)txt[0] >= 0xE000))
    {
        if (!out_p[0])
            lstrcpynW( out_p, txt, (int)max_p );
        else if (out_s && max_s > 0 && !out_s[0] && wcscmp( out_p, txt ) != 0)
            lstrcpynW( out_s, txt, (int)max_s );
    }
    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el) uwp_asb_collect_el_texts( ch, out_p, max_p, out_s, max_s, depth + 1 );
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int i;
        for (i = 0; v && i < v->count; i++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[i] );
            if (ch && ch != el) uwp_asb_collect_el_texts( ch, out_p, max_p, out_s, max_s, depth + 1 );
        }
    }
}

void uwp_asb_get_item_label( struct uwp_element *asb, int idx, IInspectable *item,
                             WCHAR *out_primary, size_t max_primary,
                             WCHAR *out_secondary, size_t max_secondary )
{
    static const WCHAR *const prim_props[] =
        { L"Title", L"DisplayTitle", L"DisplayText", L"QueryText",
          L"Term", L"SuggestedTerm", L"SuggestionText", L"Text", L"Name", L"Label", L"Header" };
    static const WCHAR *const sec_props[] =
        { L"Category", L"Subtitle", L"SubTitle", L"MediaType" };
    struct uwp_element *item_el;

    if (out_primary && max_primary > 0) out_primary[0] = 0;
    if (out_secondary && max_secondary > 0) out_secondary[0] = 0;
    if (!out_primary || max_primary == 0) return;

    if (asb && asb->children_coll && idx >= 0)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( asb->children_coll, struct uwp_vec_view, IInspectable_iface );
        if (v && (unsigned int)idx < v->count)
        {
            struct uwp_element *cel = uwp_elem_from_any( v->items[idx] );
            if (cel)
                uwp_asb_collect_el_texts( cel, out_primary, max_primary, out_secondary, max_secondary, 0 );
        }
    }
    item_el = uwp_elem_from_any( item );
    if (!out_primary[0] && item_el)
        uwp_asb_collect_el_texts( item_el, out_primary, max_primary, out_secondary, max_secondary, 0 );
    if (!out_primary[0] && item)
    {
        uwp_vm_query_string_prop_depth( item, prim_props, ARRAY_SIZE(prim_props), out_primary, max_primary, 2 );
        if (out_secondary && max_secondary > 0 && !out_secondary[0])
            uwp_vm_query_string_prop_depth( item, sec_props, ARRAY_SIZE(sec_props), out_secondary, max_secondary, 2 );
    }
    if (!out_primary[0] && item)
        uwp_inspectable_to_string( item, out_primary, max_primary );
}

static HRESULT WINAPI uwp_asb_get_IsSuggestionListOpen( void *iface, boolean *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = impl ? (boolean)impl->is_open : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_asb_put_IsSuggestionListOpen( void *iface, boolean val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl)
    {
        impl->is_open = (val != 0);
        uwp_invalidate_window();
    }
    return S_OK;
}

const void *uwp_asb_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6 ... 7] = uwp_generic_noop,
    [8] = uwp_asb_get_IsSuggestionListOpen,
    [9] = uwp_asb_put_IsSuggestionListOpen,
    [10] = uwp_tb_get_Text,
    [11] = uwp_generic_noop,
    [12] = uwp_tb_get_Text,
    [13] = uwp_tb_put_Text,
    [14] = uwp_cd_get_BoolTrue,
    [15] = uwp_generic_noop,
    [16] = uwp_tb_get_Text,
    [17] = uwp_generic_noop,
    [18] = uwp_cd_get_NullOut,
    [19] = uwp_generic_noop,
    [20] = uwp_cd_get_BoolTrue,
    [21] = uwp_generic_noop,
    [22] = uwp_cd_get_NullOut,
    [23] = uwp_generic_noop,
    [24] = uwp_asb_add_SuggestionChosen,
    [25] = uwp_asb_remove_SuggestionChosen,
    [26] = uwp_asb_add_TextChanged,
    [27] = uwp_asb_remove_TextChanged,
    [28] = uwp_asb_add_QuerySubmitted,
    [29] = uwp_asb_remove_QuerySubmitted,
    [30 ... 31] = uwp_generic_noop,
};

const void *uwp_asb2_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_cd_get_NullOut,
    [7] = uwp_generic_noop,
    [8] = uwp_asb_add_QuerySubmitted,
    [9] = uwp_asb_remove_QuerySubmitted,
    [10 ... 15] = uwp_generic_noop,
};

struct uwp_sv_closing_args
{
    IInspectable IInspectable_iface;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    boolean cancel;
    struct winrt_obj core;
};
static HRESULT WINAPI sv_closing_decline_tracker( struct winrt_obj *obj, REFIID iid, void **out )
{
    (void)obj; (void)iid; (void)out;
    return E_NOINTERFACE;
}
static void WINAPI uwp_sv_closing_destroy( struct winrt_obj *obj )
{
    struct uwp_sv_closing_args *a = CONTAINING_RECORD( obj, struct uwp_sv_closing_args, core );
    free( a );
}
static const struct winrt_flat_face_entry uwp_sv_closing_faces[] =
{
    { NULL, offsetof( struct uwp_sv_closing_args, IInspectable_iface ) },
};
static const struct winrt_type uwp_sv_closing_type =
{
    "Windows.UI.Xaml.Controls.SplitViewPaneClosingEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_sv_closing_destroy,
    NULL, 0,
    uwp_sv_closing_faces, ARRAY_SIZE( uwp_sv_closing_faces ),
};
static HRESULT WINAPI uwp_sv_closing_QI( IInspectable *iface, REFIID iid, void **out )
{
    struct uwp_sv_closing_args *a = CONTAINING_RECORD( iface, struct uwp_sv_closing_args, IInspectable_iface );
    HRESULT hr;
    if (!out) return E_POINTER;
    hr = winrt_obj_qi( &a->core, iface, iid, out );
    if (hr == E_NOINTERFACE)
    {
        *out = iface;
        winrt_obj_addref( &a->core );
        return S_OK;
    }
    return hr;
}
static ULONG WINAPI uwp_sv_closing_AddRef( IInspectable *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct uwp_sv_closing_args, IInspectable_iface )->core );
}
static ULONG WINAPI uwp_sv_closing_Release( IInspectable *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct uwp_sv_closing_args, IInspectable_iface )->core );
}
static HRESULT WINAPI uwp_sv_closing_get_Cancel( void *iface, boolean *val )
{
    struct uwp_sv_closing_args *a = CONTAINING_RECORD( iface, struct uwp_sv_closing_args, IInspectable_iface );
    if (val) *val = a->cancel;
    return S_OK;
}
static HRESULT WINAPI uwp_sv_closing_put_Cancel( void *iface, boolean val )
{
    struct uwp_sv_closing_args *a = CONTAINING_RECORD( iface, struct uwp_sv_closing_args, IInspectable_iface );
    a->cancel = (val != 0);
    return S_OK;
}
static const void *uwp_sv_closing_vtbl[10] =
{
    [0] = uwp_sv_closing_QI,
    [1] = uwp_sv_closing_AddRef,
    [2] = uwp_sv_closing_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_sv_closing_get_Cancel,
    [7] = uwp_sv_closing_put_Cancel,
    [8 ... 9] = uwp_generic_noop,
};
static void uwp_sv_closing_args_init( struct uwp_sv_closing_args *args )
{
    args->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_sv_closing_vtbl;
    winrt_obj_init_flat_refs( &args->core, &uwp_sv_closing_type, &args->IInspectable_iface, 1 );
    args->core.tracker_face = sv_closing_decline_tracker;
}

void uwp_sv_set_pane_open( struct uwp_element *sv, BOOL open )
{
    BOOL prev;
    IInspectable *sender;
    if (!sv) return;
    prev = sv->is_open ? TRUE : FALSE;
    open = open ? TRUE : FALSE;
    if (prev == open) return;
    sender = sv->outer ? sv->outer : &sv->IInspectable_iface;
    if (!open)
    {
        if (UWP_EV_ANY( sv, sv_pane_closing_reg ))
        {
            struct uwp_sv_closing_args *args = calloc( 1, sizeof(*args) );
            if (args)
            {
                uwp_sv_closing_args_init( args );
                uwp_fire_event_registry( &sv->events->sv_pane_closing_reg, sender,
                                         &args->IInspectable_iface, "SplitView.PaneClosing" );
                if (args->cancel)
                {
                    IInspectable_Release( &args->IInspectable_iface );
                    return;
                }
                IInspectable_Release( &args->IInspectable_iface );
            }
        }
        sv->is_open = FALSE;
        if (UWP_EV_ANY( sv, sv_pane_closed_reg ))
            uwp_fire_event_registry( &sv->events->sv_pane_closed_reg, sender, NULL, "SplitView.PaneClosed" );
    }
    else
    {
        if (UWP_EV_ANY( sv, sv_pane_opening_reg ))
            uwp_fire_event_registry( &sv->events->sv_pane_opening_reg, sender, NULL, "SplitView.PaneOpening" );
        sv->is_open = TRUE;
        if (UWP_EV_ANY( sv, sv_pane_opened_reg ))
            uwp_fire_event_registry( &sv->events->sv_pane_opened_reg, sender, NULL, "SplitView.PaneOpened" );
    }
}

static HRESULT WINAPI uwp_sv_add_PaneClosing( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->sv_pane_closing_reg, handler, tok );
}
static HRESULT WINAPI uwp_sv_remove_PaneClosing( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->sv_pane_closing_reg, tok );
}
static HRESULT WINAPI uwp_sv_add_PaneClosed( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->sv_pane_closed_reg, handler, tok );
}
static HRESULT WINAPI uwp_sv_remove_PaneClosed( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->sv_pane_closed_reg, tok );
}
static HRESULT WINAPI uwp_sv_add_PaneOpening( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->sv_pane_opening_reg, handler, tok );
}
static HRESULT WINAPI uwp_sv_remove_PaneOpening( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->sv_pane_opening_reg, tok );
}
static HRESULT WINAPI uwp_sv_add_PaneOpened( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->sv_pane_opened_reg, handler, tok );
}
static HRESULT WINAPI uwp_sv_remove_PaneOpened( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->sv_pane_opened_reg, tok );
}

static HRESULT WINAPI uwp_sv_get_IsPaneOpen( void *iface, boolean *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = impl ? (boolean)impl->is_open : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_sv_put_IsPaneOpen( void *iface, boolean val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) uwp_sv_set_pane_open( impl, val != 0 );
    return S_OK;
}
static HRESULT WINAPI uwp_sv_get_OpenPaneLength( void *iface, double *val )
{
    if (val) *val = 320.0;
    return S_OK;
}
static HRESULT WINAPI uwp_sv_get_CompactPaneLength( void *iface, double *val )
{
    if (val) *val = 48.0;
    return S_OK;
}
static HRESULT WINAPI uwp_sv_get_IntZero( void *iface, INT32 *val )
{
    if (val) *val = 0;
    return S_OK;
}
static HRESULT WINAPI uwp_sv_get_DisplayMode( void *iface, INT32 *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = (impl && impl->orientation >= 0) ? impl->orientation : 0; /* Overlay by default unless set */
    return S_OK;
}
static HRESULT WINAPI uwp_sv_put_DisplayMode( void *iface, INT32 val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) impl->orientation = val;
    return S_OK;
}

static BOOL uwp_sv_would_cycle( struct uwp_element *parent, struct uwp_element *child )
{
    int guard = 0;
    struct uwp_element *cur = parent;
    if (!child || !parent) return FALSE;
    while (cur && guard++ < 64)
    {
        if (cur == child) return TRUE;
        cur = cur->parent;
    }
    return guard >= 64;
}

static HRESULT WINAPI uwp_sv_get_Content( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->content : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static HRESULT WINAPI uwp_sv_put_Content( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_element *ch;
    if (!impl) return S_OK;
    ch = uwp_elem_from_any( val );
    TRACE( "uwp_sv_put_Content impl=%p(%s) val=%p(%s)\n",
         impl, debugstr_w(impl->class_name), val, ch ? debugstr_w(ch->class_name) : "?" );
    if (ch && uwp_sv_would_cycle( impl, ch ))
    {
        WARN( "uwp_sv_put_Content: cycle detected, skipping\n" );
        return S_OK;
    }
    if (impl->content) IInspectable_Release( impl->content );
    impl->content = (IInspectable *)val;
    if (impl->content) IInspectable_AddRef( impl->content );
    impl->probe_flags = 0;
    if (ch) ch->parent = impl;
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}
static HRESULT WINAPI uwp_sv_get_Pane( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->pane : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static HRESULT WINAPI uwp_sv_put_Pane( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_element *ch;
    if (!impl) return S_OK;
    if (impl->pane) IInspectable_Release( impl->pane );
    impl->pane = (IInspectable *)val;
    if (impl->pane) IInspectable_AddRef( impl->pane );
    if ((ch = uwp_elem_from_any( val )) != NULL) ch->parent = impl;
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}

const void *uwp_splitview_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_sv_get_Content,        /* get_Content */
    [7] = uwp_sv_put_Content,        /* put_Content */
    [8] = uwp_sv_get_Pane,           /* get_Pane */
    [9] = uwp_sv_put_Pane,           /* put_Pane */
    [10] = uwp_sv_get_IsPaneOpen,    /* get_IsPaneOpen */
    [11] = uwp_sv_put_IsPaneOpen,    /* put_IsPaneOpen */
    [12] = uwp_sv_get_OpenPaneLength,/* get_OpenPaneLength */
    [13] = uwp_generic_noop,         /* put_OpenPaneLength */
    [14] = uwp_sv_get_CompactPaneLength, /* get_CompactPaneLength */
    [15] = uwp_generic_noop,         /* put_CompactPaneLength */
    [16] = uwp_sv_get_IntZero,       /* get_PanePlacement */
    [17] = uwp_generic_noop,         /* put_PanePlacement */
    [18] = uwp_sv_get_DisplayMode,   /* get_DisplayMode */
    [19] = uwp_sv_put_DisplayMode,   /* put_DisplayMode */
    [20] = uwp_cd_get_NullOut,       /* get_TemplateSettings */
    [21] = uwp_cd_get_NullOut,       /* get_PaneBackground */
    [22] = uwp_generic_noop,         /* put_PaneBackground */
    [23] = uwp_sv_add_PaneClosing,   /* add_PaneClosing */
    [24] = uwp_sv_remove_PaneClosing,/* remove_PaneClosing */
    [25] = uwp_sv_add_PaneClosed,    /* add_PaneClosed */
    [26] = uwp_sv_remove_PaneClosed, /* remove_PaneClosed */
    [27 ... 31] = uwp_generic_noop,
};

const void *uwp_splitview2_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_sv_add_PaneOpening,    /* ISplitView3::add_PaneOpening */
    [7] = uwp_sv_remove_PaneOpening, /* ISplitView3::remove_PaneOpening */
    [8] = uwp_sv_add_PaneOpened,     /* ISplitView3::add_PaneOpened */
    [9] = uwp_sv_remove_PaneOpened,  /* ISplitView3::remove_PaneOpened */
    [10 ... 15] = uwp_generic_noop,
};

const void *uwp_cd2_vtbl[24] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_cd2_get_CloseButtonText,
    [7] = uwp_cd2_put_CloseButtonText,
    [8] = uwp_cd_get_NullOut,
    [9] = uwp_generic_noop,
    [10] = uwp_cd_get_NullOut,
    [11] = uwp_generic_noop,
    [12] = uwp_cd_get_BoolTrue,
    [13] = uwp_generic_noop,
    [14] = uwp_ui_event_add,
    [15] = uwp_generic_noop,
    [16] = uwp_cd_get_NullOut,
    [17] = uwp_generic_noop,
    [18] = uwp_cd2_get_DefaultButton,
    [19] = uwp_cd2_put_DefaultButton,
    [20 ... 23] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_tt_get_IsOpen( void *iface, boolean *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->is_open) ? TRUE : FALSE;
    return S_OK;
}
BOOL uwp_has_open_teachingtip( struct uwp_element *el )
{
    if (!el) return FALSE;
    if (uwp_is_teaching_tip( el ) && el->is_open) return TRUE;
    if (el->content && uwp_has_open_teachingtip( uwp_elem_from_any( el->content ) )) return TRUE;
    if (el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < children->count; k++)
            if (uwp_has_open_teachingtip( uwp_elem_from_any( children->items[k] ) )) return TRUE;
    }
    return FALSE;
}

struct uwp_tt_event_args
{
    const void **vtbl;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    boolean cancel;
    struct winrt_obj core;
};
static const GUID *const uwp_tt_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static void WINAPI uwp_tt_args_destroy( struct winrt_obj *obj )
{
    struct uwp_tt_event_args *a = CONTAINING_RECORD( obj, struct uwp_tt_event_args, core );
    free( a );
}
static const struct winrt_flat_face_entry uwp_tt_args_faces[] =
{
    { NULL, offsetof( struct uwp_tt_event_args, vtbl ) },
};
static const struct winrt_type uwp_tt_args_type =
{
    "Windows.UI.Xaml.Controls.TeachingTipClosingEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_tt_args_destroy,
    uwp_tt_reject_iids, ARRAY_SIZE( uwp_tt_reject_iids ),
    uwp_tt_args_faces, ARRAY_SIZE( uwp_tt_args_faces ),
};
static HRESULT WINAPI uwp_tt_args_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_tt_event_args *a = CONTAINING_RECORD( iface, struct uwp_tt_event_args, vtbl );
    size_t i;
    HRESULT hr;
    if (!out) return E_POINTER;
    for (i = 0; i < ARRAY_SIZE( uwp_tt_reject_iids ); i++)
    {
        if (IsEqualGUID( iid, uwp_tt_reject_iids[i] ))
        {
            *out = NULL;
            return E_NOINTERFACE;
        }
    }
    hr = winrt_obj_qi( &a->core, iface, iid, out );
    if (hr == E_NOINTERFACE)
    {
        *out = iface;
        winrt_obj_addref( &a->core );
        return S_OK;
    }
    return hr;
}
static ULONG WINAPI uwp_tt_args_AddRef( void *iface )
{
    return winrt_obj_addref( &CONTAINING_RECORD( iface, struct uwp_tt_event_args, vtbl )->core );
}
static ULONG WINAPI uwp_tt_args_Release( void *iface )
{
    return winrt_obj_release( &CONTAINING_RECORD( iface, struct uwp_tt_event_args, vtbl )->core );
}
static HRESULT WINAPI uwp_tt_args_get_Cancel( void *iface, boolean *val )
{
    struct uwp_tt_event_args *a = iface;
    if (val) *val = a->cancel;
    return S_OK;
}
static HRESULT WINAPI uwp_tt_args_put_Cancel( void *iface, boolean val )
{
    struct uwp_tt_event_args *a = iface;
    a->cancel = val;
    return S_OK;
}
static HRESULT WINAPI uwp_tt_args_get_Reason( void *iface, int *val )
{
    if (val) *val = 0;
    return S_OK;
}
static const void *uwp_tt_closing_args_vtbl[16] =
{
    [0] = uwp_tt_args_QI,
    [1] = uwp_tt_args_AddRef,
    [2] = uwp_tt_args_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_tt_args_get_Reason,
    [7] = uwp_tt_args_get_Cancel,
    [8] = uwp_tt_args_put_Cancel,
    [9 ... 15] = uwp_generic_noop,
};
static const void *uwp_tt_closed_args_vtbl[16] =
{
    [0] = uwp_tt_args_QI,
    [1] = uwp_tt_args_AddRef,
    [2] = uwp_tt_args_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_tt_args_get_Reason,
    [7 ... 15] = uwp_generic_noop,
};
static void uwp_tt_args_init( struct uwp_tt_event_args *args, const void *vtbl )
{
    args->vtbl = vtbl;
    winrt_obj_init_flat_refs( &args->core, &uwp_tt_args_type, &args->vtbl, 1 );
    args->core.tracker_face = sv_closing_decline_tracker;
}

static HRESULT WINAPI uwp_tt_put_IsOpen( void *iface, boolean val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    BOOL prev;
    if (!impl) return S_OK;
    prev = impl->is_open;
    impl->is_open = val ? TRUE : FALSE;
    g_layout_dirty = TRUE;
    TRACE( "ITeachingTip::put_IsOpen on %s (%s) -> %d (prev %d)\n",
           debugstr_w(impl->class_name), debugstr_w(impl->name), impl->is_open, prev );
    if (impl->is_open)
    {
        HWND *list = NULL;
        int ii, cnt = uwp_island_hwnd_snapshot( &list );
        for (ii = 0; ii < cnt; ii++)
        {
            HWND ih = list[ii];
            struct uwp_element *isl = ih ? (struct uwp_element *)GetWindowLongPtrW( ih, GWLP_USERDATA ) : NULL;
            struct uwp_element *root_el = (isl && isl->content) ? uwp_elem_from_any( isl->content ) : NULL;
            if (root_el && (root_el == impl || uwp_elem_is_descendant( root_el, impl )))
                SetWindowPos( ih, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW );
        }
        free( list );
    }
    if (prev && !impl->is_open && (UWP_EV_CNT( impl, tip_closing_reg ) > 0 || UWP_EV_CNT( impl, tip_closed_reg ) > 0))
    {
        IInspectable *sender = impl->outer ? impl->outer : &impl->ITeachingTip_iface;
        struct uwp_tt_event_args *closing_args = calloc( 1, sizeof(*closing_args) );
        struct uwp_tt_event_args *closed_args = calloc( 1, sizeof(*closed_args) );
        if (closing_args)
        {
            uwp_tt_args_init( closing_args, uwp_tt_closing_args_vtbl );
            uwp_fire_event_registry( &impl->events->tip_closing_reg, sender, (IInspectable *)closing_args, "TeachingTip::Closing" );
            uwp_tt_args_Release( closing_args );
        }
        if (closed_args)
        {
            uwp_tt_args_init( closed_args, uwp_tt_closed_args_vtbl );
            uwp_fire_event_registry( &impl->events->tip_closed_reg, sender, (IInspectable *)closed_args, "TeachingTip::Closed" );
            uwp_tt_args_Release( closed_args );
        }
    }
    uwp_invalidate_window();
    return S_OK;
}
static HRESULT WINAPI uwp_tt_add_Closing( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (tok) tok->value = 0;
    if (!impl || !handler) return S_OK;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->tip_closing_reg, handler, tok );
}
static HRESULT WINAPI uwp_tt_remove_Closing( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->tip_closing_reg, tok );
}
static HRESULT WINAPI uwp_tt_add_Closed( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (tok) tok->value = 0;
    if (!impl || !handler) return S_OK;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->tip_closed_reg, handler, tok );
}
static HRESULT WINAPI uwp_tt_remove_Closed( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->tip_closed_reg, tok );
}
const void *uwp_teachingtip_vtbl[64] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6 ... 9] = uwp_generic_noop,
    [10] = uwp_tt_get_IsOpen,
    [11] = uwp_tt_put_IsOpen,
    [12 ... 50] = uwp_generic_noop,
    [51] = uwp_tt_add_Closing,
    [52] = uwp_tt_remove_Closing,
    [53] = uwp_tt_add_Closed,
    [54] = uwp_tt_remove_Closed,
    [55 ... 63] = uwp_generic_noop,
};

/* Test hook (Phase B2a): allocate one of the migrated dialog/command argument
 * objects and return its canonical slot-0 face with refs 1.  kind 0 = KA
 * invoked args (owned1=element), 1 = ExecuteRequested args (owned1=param),
 * 2 = ContentDialogClosed args, 3 = cd_async_op (owned1=Completed handler),
 * 4 = SplitViewPaneClosing args, 5 = TeachingTip Closing args, 6 = TeachingTip
 * Closed args, 7 = ASB TextChanged args, 8 = ASB QuerySubmitted args
 * (owned1=chosen suggestion), 9 = ASB SuggestionChosen args (owned1=item). */
void * WINAPI uwp_test_dialog_args( long kind, void *owned1, void *owned2 )
{
    (void)owned2;
    switch (kind)
    {
    case 0:
    {
        struct uwp_ka_invoked_args *a = uwp_ka_args_create();
        if (!a) return NULL;
        a->element = (IInspectable *)owned1;
        if (a->element) IInspectable_AddRef( a->element );
        return &a->IInspectable_iface;
    }
    case 1:
    {
        struct uwp_exec_req_args *a = calloc( 1, sizeof(*a) );
        if (!a) return NULL;
        uwp_exec_args_init( a );
        a->param = (IInspectable *)owned1;
        if (a->param) IInspectable_AddRef( a->param );
        return &a->IInspectable_iface;
    }
    case 2:
    {
        struct uwp_cd_closed_args *a = calloc( 1, sizeof(*a) );
        if (!a) return NULL;
        cd_closed_args_init( a );
        return &a->vtbl;
    }
    case 3:
    {
        struct cd_async_op *op = calloc( 1, sizeof(*op) );
        if (!op) return NULL;
        op->lpVtbl_op = cd_op_vtbl;
        op->lpVtbl_info = cd_info_vtbl;
        winrt_obj_init_flat_refs( &op->core, &cd_op_type, &op->lpVtbl_op, 1 );
        if (owned1)
        {
            op->handler = owned1;
            IUnknown_AddRef( (IUnknown *)owned1 );
        }
        return &op->lpVtbl_op;
    }
    case 4:
    {
        struct uwp_sv_closing_args *a = calloc( 1, sizeof(*a) );
        if (!a) return NULL;
        uwp_sv_closing_args_init( a );
        return &a->IInspectable_iface;
    }
    case 5:
    case 6:
    {
        struct uwp_tt_event_args *a = calloc( 1, sizeof(*a) );
        if (!a) return NULL;
        uwp_tt_args_init( a, kind == 5 ? uwp_tt_closing_args_vtbl : uwp_tt_closed_args_vtbl );
        return &a->vtbl;
    }
    case 7:
    {
        struct asb_tc_args *a = calloc( 1, sizeof(*a) );
        if (!a) return NULL;
        asb_tc_args_init( a );
        return &a->lpVtbl;
    }
    case 8:
    {
        struct asb_qs_args *a = calloc( 1, sizeof(*a) );
        if (!a) return NULL;
        asb_qs_args_init( a );
        WindowsCreateString( L"query", 5, &a->query_text );
        a->chosen_suggestion = (IInspectable *)owned1;
        if (a->chosen_suggestion) IInspectable_AddRef( a->chosen_suggestion );
        return &a->lpVtbl;
    }
    case 9:
    {
        struct asb_sc_args *a = calloc( 1, sizeof(*a) );
        if (!a) return NULL;
        asb_sc_args_init( a );
        a->selected_item = (IInspectable *)owned1;
        if (a->selected_item) IInspectable_AddRef( a->selected_item );
        return &a->lpVtbl;
    }
    default:
        return NULL;
    }
}
