/* WinRT Windows.UI.Xaml Frame Navigation & SwapChainPanel / CoreIndependentInputSource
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
#include "xbf_known_types.h"
#include "weakreference.h"
#include "uwp_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

HRESULT uwp_frame_navigate_impl( void *iface, void *type_name_ptr, void *param, void *transition_info, boolean *result );

static HRESULT WINAPI uwp_frame_Navigate( void *iface, void *type_name_ptr, boolean *result )
{
    return uwp_frame_navigate_impl( iface, type_name_ptr, NULL, NULL, result );
}

HRESULT WINAPI uwp_frame2_Navigate( void *iface, void *type_name_ptr, void *param, void *transition_info, boolean *result )
{
    return uwp_frame_navigate_impl( iface, type_name_ptr, param, transition_info, result );
}

static HRESULT WINAPI uwp_frame_add_Navigated( void *iface, void *handler, EventRegistrationToken *token )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    TRACE( "uwp_frame_add_Navigated on %s (%s) handler=%p\n",
           debugstr_w(impl->class_name), debugstr_w(impl->name), handler );
    return xaml_event_registry_add( &ev->frame_navigated_reg, handler, token );
}

static HRESULT WINAPI uwp_frame_remove_Navigated( void *iface, EventRegistrationToken token )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->frame_navigated_reg, token );
}

static HRESULT WINAPI uwp_frame_get_CacheSize( void *iface, INT32 *out )
{
    if (out) *out = 10;
    return S_OK;
}

static HRESULT WINAPI uwp_frame_get_CanGoBack( void *iface, boolean *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    unsigned int sz = 0;
    if (impl && impl->nav && impl->nav->back_stack) uwp_vec_get_Size( impl->nav->back_stack, &sz );
    if (out) *out = sz > 0 ? TRUE : FALSE;
    return S_OK;
}

static HRESULT WINAPI uwp_frame_get_CanGoForward( void *iface, boolean *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    unsigned int sz = 0;
    if (impl && impl->nav && impl->nav->forward_stack) uwp_vec_get_Size( impl->nav->forward_stack, &sz );
    if (out) *out = sz > 0 ? TRUE : FALSE;
    return S_OK;
}

static HRESULT WINAPI uwp_frame_get_SourcePageType( void *iface, TypeName *out )
{
    if (out) { out->Name = NULL; out->Kind = 0; }
    return S_OK;
}

static HRESULT WINAPI uwp_frame_get_BackStackDepth( void *iface, INT32 *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    unsigned int sz = 0;
    if (impl && impl->nav && impl->nav->back_stack) uwp_vec_get_Size( impl->nav->back_stack, &sz );
    if (out) *out = (INT32)sz;
    return S_OK;
}

HRESULT WINAPI uwp_frame_GoBack( void *iface )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_vec_view *v;
    IInspectable *prev_entry;
    struct uwp_nav_event_args *prev_nea;
    IInspectable *prev_page = NULL;
    struct uwp_element *page_el;

    if (!impl || !impl->nav || !impl->nav->back_stack) return S_OK;
    v = CONTAINING_RECORD( impl->nav->back_stack, struct uwp_vec_view, IInspectable_iface );
    TRACE( "uwp_frame_GoBack: impl=%p (%s) count=%u\n", impl, debugstr_w(impl->name), v->count );
    if (v->count == 0) return S_OK;

    prev_entry = v->items[v->count - 1];
    v->items[--v->count] = NULL;
    if (!prev_entry) return S_OK;

    prev_nea = CONTAINING_RECORD( prev_entry, struct uwp_nav_event_args, INavigationEventArgs_iface );
    prev_page = prev_nea->content;
    if (prev_page)
    {
        struct uwp_nav_event_args *back_nea = uwp_nav_event_args_create(
            prev_nea->content, prev_nea->parameter, &prev_nea->source_page_type, prev_nea->transition_info );
        if (back_nea) back_nea->nav_mode = 1; /* NavigationMode_Back */
        if (impl->nav->nav_args_item) uwp_nea_Release( impl->nav->nav_args_item );
        impl->nav->nav_args_item = back_nea ? &back_nea->INavigationEventArgs_iface : NULL;
        if (impl->nav->nav_args_item) IInspectable_AddRef( impl->nav->nav_args_item );
        if (impl->content) IInspectable_Release( impl->content );
        impl->content = prev_page;
        IInspectable_AddRef( prev_page );
        impl->in_visual_tree = TRUE;
        page_el = uwp_elem_from_any( prev_page );
        if (page_el)
        {
            page_el->parent = impl;
            page_el->in_visual_tree = TRUE;
            g_navigated_page_el = page_el;
        }
        if (page_el && page_el->outer && back_nea)
        {
            void *page_ovr = NULL;
            const GUID *po_first = xaml_is_winui3() ? &IID_IPageOverrides_WinUI : &IID_IPageOverrides_UWP;
            const GUID *po_second = xaml_is_winui3() ? &IID_IPageOverrides_UWP : &IID_IPageOverrides_WinUI;
            if ((SUCCEEDED(IInspectable_QueryInterface( page_el->outer, po_first, &page_ovr )) ||
                 SUCCEEDED(IInspectable_QueryInterface( page_el->outer, po_second, &page_ovr ))) && page_ovr)
            {
                const struct abi_page_overrides *po = (const struct abi_page_overrides *)page_ovr;
                __TRY { if (po->lpVtbl->OnNavigatedTo) po->lpVtbl->OnNavigatedTo( page_ovr, &back_nea->INavigationEventArgs_iface ); }
                __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
                __ENDTRY;
                IUnknown_Release( (IUnknown *)page_ovr );
            }
        }
        if (UWP_EV_ANY( impl, frame_navigated_reg ) && back_nea)
        {
            IInspectable *sender = impl->outer ? impl->outer : &impl->IInspectable_iface;
            uwp_fire_event_registry( &impl->events->frame_navigated_reg, sender,
                                     &back_nea->INavigationEventArgs_iface, "Frame::GoBack" );
        }
        if (back_nea) uwp_nea_Release( &back_nea->INavigationEventArgs_iface );
        g_layout_dirty = TRUE;
        xaml_window_present_current();
    }
    uwp_nea_Release( prev_entry );
    return S_OK;
}

static HRESULT WINAPI uwp_frame_NavigateWithParam( void *iface, void *type_name_ptr, void *param, boolean *result )
{
    return uwp_frame_navigate_impl( iface, type_name_ptr, param, NULL, result );
}

const void *uwp_frame_vtbl[48] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_frame_get_CacheSize,
    [7] = uwp_generic_noop,        /* put_CacheSize */
    [8] = uwp_frame_get_CanGoBack,
    [9] = uwp_frame_get_CanGoForward,
    [10] = uwp_frame_get_SourcePageType, /* get_CurrentSourcePageType */
    [11] = uwp_frame_get_SourcePageType, /* get_SourcePageType */
    [12] = uwp_generic_noop,       /* put_SourcePageType */
    [13] = uwp_frame_get_BackStackDepth,
    [14] = uwp_frame_add_Navigated,
    [15] = uwp_frame_remove_Navigated,
    [16] = uwp_ui_event_add,       /* add_Navigating */
    [17] = uwp_generic_noop,       /* remove_Navigating */
    [18] = uwp_ui_event_add,       /* add_NavigationFailed */
    [19] = uwp_generic_noop,       /* remove_NavigationFailed */
    [20] = uwp_ui_event_add,       /* add_NavigationStopped */
    [21] = uwp_generic_noop,       /* remove_NavigationStopped */
    [22] = uwp_frame_GoBack,       /* GoBack */
    [23] = uwp_frame_Navigate,
    [24] = uwp_frame_NavigateWithParam,
    [25 ... 47] = uwp_generic_noop,
};

const void *uwp_frame_winui_vtbl[48] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_frame_get_CacheSize,
    [7] = uwp_generic_noop,
    [8] = uwp_frame_get_CanGoBack,
    [9] = uwp_frame_get_CanGoForward,
    [10] = uwp_frame_get_SourcePageType,
    [11] = uwp_frame_get_SourcePageType,
    [12] = uwp_generic_noop,
    [13] = uwp_frame_get_BackStackDepth,
    [14] = uwp_frame2_get_BackStack,
    [15] = uwp_frame2_get_ForwardStack,
    [16] = uwp_frame5_get_IsNavigationStackEnabled,
    [17] = uwp_frame5_put_IsNavigationStackEnabled,
    [18] = uwp_frame_add_Navigated,
    [19] = uwp_frame_remove_Navigated,
    [20] = uwp_ui_event_add,
    [21] = uwp_generic_noop,
    [22] = uwp_ui_event_add,
    [23] = uwp_generic_noop,
    [24] = uwp_ui_event_add,
    [25] = uwp_generic_noop,
    [26] = uwp_frame_GoBack,
    [27] = uwp_frame_GoBack,
    [28] = uwp_generic_noop,
    [29] = uwp_frame_NavigateWithParam,
    [30] = uwp_frame2_Navigate,
    [31] = uwp_frame5_NavigateToType,
    [32 ... 47] = uwp_generic_noop,
};

HRESULT uwp_frame_navigate_impl( void *iface, void *type_name_ptr, void *param, void *transition_info, boolean *result )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    TypeName *type = (TypeName *)type_name_ptr;
    const WCHAR *name = (type && type->Name) ? WindowsGetStringRawBuffer( type->Name, NULL ) : NULL;

    WARN( "uwp_frame_navigate_impl iface=%p (%s) type=%s param=%p trans=%p\n",
          iface, impl ? debugstr_w(impl->name) : "\"?\"", debugstr_w(name), param, transition_info );
    if (result) *result = TRUE;
    if (!impl || !name) return S_OK;

    {
        IInspectable *page = NULL;
        HRESULT hr = xaml_create_page( type_name_ptr, &page );
        TRACE( "xaml_create_page(%s) -> hr %#lx, page %p\n", debugstr_w(name), hr, page );
        if (SUCCEEDED(hr) && page)
        {
            struct uwp_element *page_el = uwp_elem_from_any( page );
            struct uwp_element *last_page = __atomic_load_n( &g_last_created_page, __ATOMIC_ACQUIRE );
            TRACE( "NAVIGATE probe: page=%p g_last_created_page=%p kind=%d\n",
                   page, last_page, last_page ? last_page->kind : -1 );
            if (!page_el && last_page)
            {
                page_el = last_page;
                TRACE( "uwp_frame_navigate_impl: RCW page unresolvable, using last PAGE element %p\n", page_el );
            }
            TRACE( "uwp_frame_navigate_impl page_el=%p outer=%p\n", page_el, page_el ? page_el->outer : NULL );
            if (page_el)
            {
                const WCHAR *comma = wcschr( name, ',' );
                size_t len = comma ? (size_t)(comma - name) : wcslen( name );
                IInspectable *new_content;
                if (len && len < ARRAY_SIZE( page_el->class_name ))
                {
                    lstrcpynW( page_el->class_name, name, (int)len + 1 );
                    page_el->class_name[len] = 0;
                    uwp_elem_sync_class_flags( page_el );
                }
                new_content = page_el->outer ? page_el->outer : &page_el->IInspectable_iface;
                IInspectable_AddRef( new_content );
                {
                    struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
                    if (impl->content && nav && nav->nav_stack_enabled)
                    {
                        if (!nav->back_stack)
                        {
                            uwp_vec_create( NULL, &nav->back_stack );
                            if (nav->back_stack)
                                CONTAINING_RECORD( nav->back_stack, struct uwp_vec_view, IInspectable_iface )->runtime_class =
                                    L"Windows.Foundation.Collections.IVector`1<Windows.UI.Xaml.Navigation.PageStackEntry>";
                        }
                        if (nav->back_stack && nav->nav_args_item)
                        {
                            struct uwp_nav_event_args *prev_nea =
                                CONTAINING_RECORD( nav->nav_args_item, struct uwp_nav_event_args, INavigationEventArgs_iface );
                            struct uwp_nav_event_args *pse = uwp_page_stack_entry_create(
                                prev_nea->content, prev_nea->parameter, &prev_nea->source_page_type, prev_nea->transition_info );
                            if (pse)
                            {
                                uwp_vec_Append( nav->back_stack, &pse->INavigationEventArgs_iface );
                                uwp_nea_Release( &pse->INavigationEventArgs_iface );
                            }
                        }
                    }
                }
                if (impl->content) IInspectable_Release( impl->content );
                impl->content = new_content;
                impl->in_visual_tree = TRUE;
                if ((!impl->parent && !wcsstr( name, L"Skeleton" )) || !g_navigated_page_el)
                    g_navigated_page_el = page_el;
                page_el->parent = impl;
                page_el->in_visual_tree = TRUE;
                page_el->scroll_y = 0;

                {
                    struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
                    struct uwp_nav_event_args *nea = uwp_nav_event_args_create(
                        new_content, (IInspectable *)param, type, (IInspectable *)transition_info );
                    if (nav)
                    {
                        if (nav->nav_args_item) uwp_nea_Release( nav->nav_args_item );
                        nav->nav_args_item = nea ? &nea->INavigationEventArgs_iface : NULL;
                        if (nav->nav_args_item) IInspectable_AddRef( nav->nav_args_item );
                    }

                    if (page_el->outer)
                    {
                        void *page_ovr = NULL;
                        const GUID *po_first = xaml_is_winui3() ? &IID_IPageOverrides_WinUI : &IID_IPageOverrides_UWP;
                        const GUID *po_second = xaml_is_winui3() ? &IID_IPageOverrides_UWP : &IID_IPageOverrides_WinUI;
                        HRESULT qi_hr = IInspectable_QueryInterface( page_el->outer, po_first, &page_ovr );
                        if (FAILED(qi_hr) || !page_ovr)
                            qi_hr = IInspectable_QueryInterface( page_el->outer, po_second, &page_ovr );
                        TRACE( "uwp_frame_navigate_impl QI IPageOverrides -> hr %#lx ptr %p\n", qi_hr, page_ovr );
                        if (SUCCEEDED(qi_hr) && page_ovr)
                        {
                            const struct abi_page_overrides *po = (const struct abi_page_overrides *)page_ovr;
                            HRESULT nav_hr = S_OK;
                            IInspectable *fallback_args = nea ? NULL : (IInspectable *)g_routed_args();
                            __TRY
                            {
                                nav_hr = po->lpVtbl->OnNavigatedTo ? po->lpVtbl->OnNavigatedTo( page_ovr, nea ? (void *)&nea->INavigationEventArgs_iface : (void *)fallback_args ) : S_OK;
                            }
                            __EXCEPT_ALL { nav_hr = E_FAIL; }
                            __ENDTRY;
                            if (fallback_args) IInspectable_Release( fallback_args );
                            TRACE( "uwp_frame_navigate_impl OnNavigatedTo -> hr %#lx\n", nav_hr );
                            IUnknown_Release( (IUnknown *)page_ovr );
                        }
                    }

                    if (UWP_EV_ANY( impl, frame_navigated_reg ))
                    {
                        void **handlers = NULL;
                        unsigned int cnt = xaml_event_registry_snapshot_alloc( &impl->events->frame_navigated_reg, &handlers );
                        IInspectable *sender = impl->outer ? impl->outer : &impl->IInspectable_iface;
                        unsigned int hi;
                        for (hi = 0; hi < cnt; hi++)
                        {
                            struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[hi];
                            IInspectable *fallback_args = nea ? NULL : (IInspectable *)g_routed_args();
                            TRACE( "uwp_frame_navigate_impl firing Navigated[%u] on %s (%s)\n",
                                   hi, debugstr_w(impl->class_name), debugstr_w(impl->name) );
                            __TRY
                            {
                                h->lpVtbl->Invoke( h, sender, nea ? &nea->INavigationEventArgs_iface : fallback_args );
                            }
                            __EXCEPT_ALL { WARN( "Frame::Navigated[%u] threw\n", hi ); }
                            __ENDTRY;
                            if (fallback_args) IInspectable_Release( fallback_args );
                            IUnknown_Release( (IUnknown *)handlers[hi] );
                        }
                        free( handlers );
                    }
                    if (nea) uwp_nea_Release( &nea->INavigationEventArgs_iface );
                }
                uwp_fire_loaded_tree( page_el );
                uwp_populate_page_from_xbf_refs( page_el );
            }
            else
            {
                if (impl->content) IInspectable_Release( impl->content );
                impl->content = page;
            }
            xaml_window_present_current();
        }
    }
    return S_OK;
}

static HRESULT WINAPI uwp_scp_get_CompositionScaleX( void *iface, float *val )
{
    if (val) *val = 1.0f;
    return S_OK;
}
static HRESULT WINAPI uwp_scp_get_CompositionScaleY( void *iface, float *val )
{
    if (val) *val = 1.0f;
    return S_OK;
}
static const GUID IID_ICoreInputSourceBase_UWP =
    { 0x9f488807, 0x4580, 0x4be8, { 0xbe, 0x68, 0x92, 0xa9, 0x31, 0x17, 0x13, 0xbb } };
static const GUID IID_ICorePointerInputSource_UWP =
    { 0xbbf1bb18, 0xe47a, 0x48eb, { 0x88, 0x07, 0xf8, 0xf8, 0xd3, 0xea, 0x45, 0x51 } };
static const GUID IID_ICorePointerInputSource2_UWP =
    { 0xd70370ba, 0x1953, 0x4271, { 0xb8, 0x65, 0x72, 0x77, 0x0c, 0x92, 0x7d, 0x03 } };

#define CIIS_MAX_HANDLERS 16
#define CIIS_MAX_SOURCES  16

struct core_ind_input_source
{
    const void **lpVtbl_base;
    const void **lpVtbl_ptr;
    const void **lpVtbl_ptr2;
    LONG ref;
    LONG next_token;
    boolean input_enabled;
    boolean has_capture;
    float last_x;
    float last_y;
    void *handlers[7][CIIS_MAX_HANDLERS];
    INT64 tokens[7][CIIS_MAX_HANDLERS];
    struct winrt_obj core;
};

static CRITICAL_SECTION g_ciis_cs = { NULL, -1, 0, 0, 0, 0 };
static struct core_ind_input_source *g_ciis_sources[CIIS_MAX_SOURCES];

static const GUID *const ciis_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static void WINAPI ciis_destroy( struct winrt_obj *obj )
{
    struct core_ind_input_source *impl = CONTAINING_RECORD( obj, struct core_ind_input_source, core );
    int i, k;
    EnterCriticalSection( &g_ciis_cs );
    for (i = 0; i < CIIS_MAX_SOURCES; i++)
        if (g_ciis_sources[i] == impl) g_ciis_sources[i] = NULL;
    LeaveCriticalSection( &g_ciis_cs );
    for (k = 0; k < 7; k++)
        for (i = 0; i < CIIS_MAX_HANDLERS; i++)
            if (impl->handlers[k][i]) IUnknown_Release( (IUnknown *)impl->handlers[k][i] );
    free( impl );
}
static const struct winrt_flat_face_entry ciis_faces[] =
{
    { &IID_ICoreInputSourceBase_UWP, offsetof( struct core_ind_input_source, lpVtbl_base ) },
    { &IID_ICorePointerInputSource_UWP, offsetof( struct core_ind_input_source, lpVtbl_ptr ) },
    { &IID_ICorePointerInputSource2_UWP, offsetof( struct core_ind_input_source, lpVtbl_ptr2 ) },
};
static const struct winrt_type ciis_type =
{
    "Windows.UI.Core.CoreIndependentInputSource",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, ciis_destroy,
    ciis_reject_iids, ARRAY_SIZE( ciis_reject_iids ),
    ciis_faces, ARRAY_SIZE( ciis_faces ),
};

static inline struct core_ind_input_source *ciis_from_base( void *iface )
{ return CONTAINING_RECORD( iface, struct core_ind_input_source, lpVtbl_base ); }
static inline struct core_ind_input_source *ciis_from_ptr( void *iface )
{ return CONTAINING_RECORD( iface, struct core_ind_input_source, lpVtbl_ptr ); }
static inline struct core_ind_input_source *ciis_from_ptr2( void *iface )
{ return CONTAINING_RECORD( iface, struct core_ind_input_source, lpVtbl_ptr2 ); }

static HRESULT WINAPI ciis_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct core_ind_input_source *impl = ciis_from_base( iface );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI ciis_AddRef( void *iface )
{
    struct core_ind_input_source *impl = ciis_from_base( iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI ciis_Release( void *iface )
{
    struct core_ind_input_source *impl = ciis_from_base( iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI ciis_GetIids( void *iface, ULONG *cnt, IID **iids )
{ if (cnt) *cnt = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI ciis_GetRuntimeClassName( void *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.UI.Core.CoreIndependentInputSource", 42, name ); }
static HRESULT WINAPI ciis_GetTrustLevel( void *iface, TrustLevel *lvl )
{ if (lvl) *lvl = BaseTrust; return S_OK; }

static HRESULT WINAPI ciis_get_Dispatcher( void *iface, ICoreDispatcher **out )
{
    return uwp_do_get_Dispatcher( iface, (void **)out );
}
static HRESULT WINAPI ciis_get_IsInputEnabled( void *iface, boolean *val )
{ if (val) *val = ciis_from_base( iface )->input_enabled; return S_OK; }
static HRESULT WINAPI ciis_put_IsInputEnabled( void *iface, boolean val )
{ ciis_from_base( iface )->input_enabled = val; return S_OK; }
static HRESULT WINAPI ciis_event_add( void *iface, void *handler, EventRegistrationToken *token )
{ if (token) token->value = 1; return S_OK; }
static HRESULT WINAPI ciis_event_remove( void *iface, EventRegistrationToken token )
{ return S_OK; }

static HRESULT ciis_ptr_add_kind( void *iface, int kind, void *handler, EventRegistrationToken *token )
{
    struct core_ind_input_source *impl = ciis_from_ptr( iface );
    int i;
    if (!handler) return E_POINTER;
    EnterCriticalSection( &g_ciis_cs );
    for (i = 0; i < CIIS_MAX_HANDLERS; i++)
    {
        if (!impl->handlers[kind][i])
        {
            INT64 tok = InterlockedIncrement( &impl->next_token );
            IUnknown_AddRef( (IUnknown *)handler );
            impl->handlers[kind][i] = handler;
            impl->tokens[kind][i] = tok;
            if (token) token->value = tok;
            LeaveCriticalSection( &g_ciis_cs );
            TRACE( "ciis_ptr_add_kind kind=%d handler=%p tok=%lld\n", kind, handler, (long long)tok );
            return S_OK;
        }
    }
    LeaveCriticalSection( &g_ciis_cs );
    return E_OUTOFMEMORY;
}

static HRESULT ciis_ptr_remove_kind( void *iface, int kind, EventRegistrationToken token )
{
    struct core_ind_input_source *impl = ciis_from_ptr( iface );
    int i;
    EnterCriticalSection( &g_ciis_cs );
    for (i = 0; i < CIIS_MAX_HANDLERS; i++)
    {
        if (impl->handlers[kind][i] && impl->tokens[kind][i] == token.value)
        {
            void *h = impl->handlers[kind][i];
            impl->handlers[kind][i] = NULL;
            impl->tokens[kind][i] = 0;
            LeaveCriticalSection( &g_ciis_cs );
            IUnknown_Release( (IUnknown *)h );
            return S_OK;
        }
    }
    LeaveCriticalSection( &g_ciis_cs );
    return S_OK;
}

#define CIIS_PTR_EV( name, kind ) \
static HRESULT WINAPI ciis_add_##name( void *iface, void *h, EventRegistrationToken *t ) \
{ return ciis_ptr_add_kind( iface, kind, h, t ); } \
static HRESULT WINAPI ciis_remove_##name( void *iface, EventRegistrationToken t ) \
{ return ciis_ptr_remove_kind( iface, kind, t ); }

CIIS_PTR_EV( PointerPressed,      XAML_PTR_PRESSED )
CIIS_PTR_EV( PointerMoved,        XAML_PTR_MOVED )
CIIS_PTR_EV( PointerReleased,     XAML_PTR_RELEASED )
CIIS_PTR_EV( PointerWheelChanged, XAML_PTR_WHEEL )
CIIS_PTR_EV( PointerEntered,      XAML_PTR_ENTERED )
CIIS_PTR_EV( PointerExited,       XAML_PTR_EXITED )
CIIS_PTR_EV( PointerCaptureLost,  XAML_PTR_CAPTURE_LOST )

void uwp_ciis_dispatch_pointer_event( enum xaml_pointer_event_kind kind, const struct xaml_pointer_info *info )
{
    struct core_ind_input_source *srcs[CIIS_MAX_SOURCES];
    void *handlers[CIIS_MAX_HANDLERS];
    int n_srcs = 0, i, k;
    __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *args = NULL;

    if ((unsigned int)kind >= 7 || !info) return;

    EnterCriticalSection( &g_ciis_cs );
    for (i = 0; i < CIIS_MAX_SOURCES; i++)
    {
        if (g_ciis_sources[i] && g_ciis_sources[i]->input_enabled)
        {
            winrt_obj_addref( &g_ciis_sources[i]->core );
            srcs[n_srcs++] = g_ciis_sources[i];
        }
    }
    LeaveCriticalSection( &g_ciis_cs );

    if (!n_srcs) return;
    if (kind == XAML_PTR_PRESSED || kind == XAML_PTR_WHEEL)
        TRACE( "uwp_ciis_dispatch_pointer_event kind=%d pos=(%.1f,%.1f) R=%d L=%d wheel=%d srcs=%d\n",
               kind, info->x, info->y, info->is_right, info->is_left, info->wheel_delta, n_srcs );
    args = xaml_core_pointer_args_create( info );
    if (!args)
    {
        for (i = 0; i < n_srcs; i++) ciis_Release( &srcs[i]->lpVtbl_base );
        return;
    }

    for (i = 0; i < n_srcs; i++)
    {
        struct core_ind_input_source *src = srcs[i];
        int n_h = 0;
        src->last_x = info->x;
        src->last_y = info->y;
        EnterCriticalSection( &g_ciis_cs );
        for (k = 0; k < CIIS_MAX_HANDLERS; k++)
        {
            if (src->handlers[kind][k])
            {
                IUnknown_AddRef( (IUnknown *)src->handlers[kind][k] );
                handlers[n_h++] = src->handlers[kind][k];
            }
        }
        LeaveCriticalSection( &g_ciis_cs );
        for (k = 0; k < n_h; k++)
        {
            struct abi_typed_event_handler *eh = (struct abi_typed_event_handler *)handlers[k];
            __TRY
            {
                eh->lpVtbl->Invoke( eh, &src->lpVtbl_ptr, args );
            }
            __EXCEPT_ALL
            {
                WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() );
            }
            __ENDTRY;
            IUnknown_Release( (IUnknown *)handlers[k] );
        }
        ciis_Release( &src->lpVtbl_base );
    }
    __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs_Release( args );
}

static const void *ciis_base_vtbl[] =
{
    ciis_QueryInterface,
    ciis_AddRef,
    ciis_Release,
    ciis_GetIids,
    ciis_GetRuntimeClassName,
    ciis_GetTrustLevel,
    ciis_get_Dispatcher,
    ciis_get_IsInputEnabled,
    ciis_put_IsInputEnabled,
    ciis_event_add,
    ciis_event_remove,
};

static HRESULT WINAPI ciis_ptr_QI( void *iface, REFIID iid, void **out )
{
    struct core_ind_input_source *impl = ciis_from_ptr( iface );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI ciis_ptr_AddRef( void *iface )
{
    struct core_ind_input_source *impl = ciis_from_ptr( iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI ciis_ptr_Release( void *iface )
{
    struct core_ind_input_source *impl = ciis_from_ptr( iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI ciis_ptr_ReleaseCapture( void *iface )
{ ciis_from_ptr( iface )->has_capture = FALSE; return S_OK; }
static HRESULT WINAPI ciis_ptr_SetCapture( void *iface )
{ ciis_from_ptr( iface )->has_capture = TRUE; return S_OK; }
static HRESULT WINAPI ciis_ptr_get_HasCapture( void *iface, boolean *val )
{ if (val) *val = ciis_from_ptr( iface )->has_capture; return S_OK; }
static HRESULT WINAPI ciis_ptr_get_PointerPosition( void *iface, Point *pt )
{
    struct core_ind_input_source *impl = ciis_from_ptr( iface );
    if (pt) { pt->X = impl->last_x; pt->Y = impl->last_y; }
    return S_OK;
}
static HRESULT WINAPI ciis_ptr_get_PointerCursor( void *iface, void **out )
{ if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI ciis_ptr_put_PointerCursor( void *iface, void *cursor )
{ return S_OK; }

static const void *ciis_ptr_vtbl[] =
{
    ciis_ptr_QI,
    ciis_ptr_AddRef,
    ciis_ptr_Release,
    ciis_GetIids,
    ciis_GetRuntimeClassName,
    ciis_GetTrustLevel,
    ciis_ptr_ReleaseCapture,
    ciis_ptr_SetCapture,
    ciis_ptr_get_HasCapture,
    ciis_ptr_get_PointerPosition,
    ciis_ptr_get_PointerCursor,
    ciis_ptr_put_PointerCursor,
    ciis_add_PointerCaptureLost,
    ciis_remove_PointerCaptureLost,
    ciis_add_PointerEntered,
    ciis_remove_PointerEntered,
    ciis_add_PointerExited,
    ciis_remove_PointerExited,
    ciis_add_PointerMoved,
    ciis_remove_PointerMoved,
    ciis_add_PointerPressed,
    ciis_remove_PointerPressed,
    ciis_add_PointerReleased,
    ciis_remove_PointerReleased,
    ciis_add_PointerWheelChanged,
    ciis_remove_PointerWheelChanged,
};

static HRESULT WINAPI ciis_ptr2_QI( void *iface, REFIID iid, void **out )
{
    struct core_ind_input_source *impl = ciis_from_ptr2( iface );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI ciis_ptr2_AddRef( void *iface )
{
    struct core_ind_input_source *impl = ciis_from_ptr2( iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI ciis_ptr2_Release( void *iface )
{
    struct core_ind_input_source *impl = ciis_from_ptr2( iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI ciis_ptr2_get_DispatcherQueue( void *iface, void **out )
{ return uwp_do_get_DispatcherQueue( NULL, out ); }

static const void *ciis_ptr2_vtbl[] =
{
    ciis_ptr2_QI,
    ciis_ptr2_AddRef,
    ciis_ptr2_Release,
    ciis_GetIids,
    ciis_GetRuntimeClassName,
    ciis_GetTrustLevel,
    ciis_ptr2_get_DispatcherQueue,
};

static HRESULT WINAPI uwp_scp_CreateCoreIndependentInputSource( void *iface, UINT32 device_types, void **out )
{
    struct core_ind_input_source *src;
    int i;
    TRACE( "uwp_scp_CreateCoreIndependentInputSource dev=%#x\n", device_types );
    if (!out) return E_POINTER;
    if (!(src = calloc( 1, sizeof(*src) ))) return E_OUTOFMEMORY;
    src->lpVtbl_base = ciis_base_vtbl;
    src->lpVtbl_ptr = ciis_ptr_vtbl;
    src->lpVtbl_ptr2 = ciis_ptr2_vtbl;
    src->ref = 1;
    src->input_enabled = TRUE;
    winrt_obj_init_flat_refs( &src->core, &ciis_type, (void *)&src->lpVtbl_base, 1 );
    EnterCriticalSection( &g_ciis_cs );
    for (i = 0; i < CIIS_MAX_SOURCES; i++)
    {
        if (!g_ciis_sources[i])
        {
            g_ciis_sources[i] = src;
            break;
        }
    }
    LeaveCriticalSection( &g_ciis_cs );
    *out = &src->lpVtbl_base;
    return S_OK;
}

/* Test hooks (Phase B4): create/count registered core independent input
 * sources and dispatch one pointer event through the registry. */
void * WINAPI uwp_test_ciis_source( void )
{
    void *out = NULL;
    HRESULT hr = uwp_scp_CreateCoreIndependentInputSource( NULL, 3, &out );

    return SUCCEEDED( hr ) ? out : NULL;
}
long WINAPI uwp_test_ciis_source_count( void )
{
    int i, count = 0;
    EnterCriticalSection( &g_ciis_cs );
    for (i = 0; i < CIIS_MAX_SOURCES; i++)
        if (g_ciis_sources[i]) count++;
    LeaveCriticalSection( &g_ciis_cs );
    return count;
}
void WINAPI uwp_test_ciis_dispatch( long kind )
{
    struct xaml_pointer_info info;

    memset( &info, 0, sizeof(info) );
    info.x = 21.0f;
    info.y = 43.0f;
    info.pointer_id = 5;
    info.is_in_contact = TRUE;
    info.is_left = TRUE;
    uwp_ciis_dispatch_pointer_event( (enum xaml_pointer_event_kind)kind, &info );
}

const void *uwp_scp_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_scp_get_CompositionScaleX,
    [7] = uwp_scp_get_CompositionScaleY,
    [8] = uwp_ui_event_add,
    [9] = uwp_generic_noop,
    [10] = uwp_scp_CreateCoreIndependentInputSource,
    [11 ... 15] = uwp_generic_noop,
};

void uwp_notify_swapchain_panel_resize( void *el_ptr, UINT w, UINT h )
{
    struct uwp_element *impl = (struct uwp_element *)el_ptr;
    if (!impl || w <= 1 || h <= 1) return;
    impl->actual_w = (double)w;
    impl->actual_h = (double)h;
    uwp_fire_size_and_layout_changed( impl );
}

static HRESULT WINAPI uwp_scp_native_SetSwapChain( void *iface, void *sc )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, ISwapChainPanelNative2_iface );
    HRESULT hr;
    TRACE( "uwp_scp_native_SetSwapChain iface=%p sc=%p\n", iface, sc );
    xaml_set_active_swapchain_panel( impl, sc );
    if (impl->scp_swapchain) IDXGISwapChain_Release( impl->scp_swapchain );
    impl->scp_swapchain = sc;
    if (sc) IDXGISwapChain_AddRef( sc );
    hr = xaml_attach_swapchain_panel_content( (IUnknown *)sc, &impl->scp_visual );
    if (sc)
    {
        UINT w = 0, h = 0;
        xaml_get_host_window_size( &w, &h );
        if (w > 1 && h > 1)
        {
            impl->actual_w = (double)w;
            impl->actual_h = (double)h;
            TRACE( "uwp_scp_native_SetSwapChain firing SizeChanged %ux%u (handlers=%d)\n",
                   w, h, UWP_EV_CNT( impl, size_changed_reg ) );
            uwp_fire_size_and_layout_changed( impl );
        }
    }
    return hr;
}

static HRESULT WINAPI uwp_scp_native_SetSwapChainHandle( void *iface, HANDLE h )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, ISwapChainPanelNative2_iface );
    typedef IDXGISwapChain1 * (CDECL *fn_lookup)( HANDLE );
    HMODULE hdxgi = GetModuleHandleW( L"dxgi.dll" );
    fn_lookup lookup = hdxgi ? (fn_lookup)GetProcAddress( hdxgi, "wine_dxgi_lookup_composition_swapchain" ) : NULL;
    IDXGISwapChain1 *sc1 = (lookup && h) ? lookup( h ) : NULL;

    TRACE( "uwp_scp_native_SetSwapChainHandle iface=%p h=%p sc1=%p\n", iface, h, sc1 );
    if (impl->scp_swapchain)
    {
        IDXGISwapChain_Release( impl->scp_swapchain );
        impl->scp_swapchain = NULL;
    }
    if (sc1)
    {
        impl->scp_swapchain = (IDXGISwapChain *)sc1;
        g_layout_dirty = TRUE;
    }
    return xaml_attach_swapchain_panel_handle( h, &impl->scp_visual );
}

const void *uwp_scp_native_vtbl[8] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_scp_native_SetSwapChain,
    [4] = uwp_scp_native_SetSwapChainHandle,
    [5 ... 7] = uwp_generic_noop,
};
