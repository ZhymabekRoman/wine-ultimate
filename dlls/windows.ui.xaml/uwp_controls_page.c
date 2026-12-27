/* WinRT Windows.UI.Xaml UWP Visual Tree, PRI/XBF Loader, Layout & Input Host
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
#define WIDL_using_Windows_ApplicationModel
#define WIDL_using_Windows_Management_Deployment
#include "windows.management.deployment.h"
#define WIDL_using_Windows_UI_Composition
#include "windows.ui.composition.h"
#include "uwp_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static const GUID *const uwp_page_args_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};

HRESULT WINAPI uwp_frame2_get_BackStack( void *iface, IInspectable **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_nav_ext *nav;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl) return E_NOINTERFACE;
    nav = uwp_elem_ensure_nav( impl );
    if (!nav) return E_OUTOFMEMORY;
    if (!nav->back_stack)
    {
        uwp_vec_create( NULL, &nav->back_stack );
        if (nav->back_stack)
            CONTAINING_RECORD( nav->back_stack, struct uwp_vec_view, IInspectable_iface )->runtime_class =
                L"Windows.Foundation.Collections.IVector`1<Windows.UI.Xaml.Navigation.PageStackEntry>";
    }
    if (nav->back_stack)
    {
        *out = nav->back_stack;
        IInspectable_AddRef( *out );
    }
    return S_OK;
}
HRESULT WINAPI uwp_frame2_get_ForwardStack( void *iface, IInspectable **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_nav_ext *nav;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl) return E_NOINTERFACE;
    nav = uwp_elem_ensure_nav( impl );
    if (!nav) return E_OUTOFMEMORY;
    if (!nav->forward_stack)
    {
        uwp_vec_create( NULL, &nav->forward_stack );
        if (nav->forward_stack)
            CONTAINING_RECORD( nav->forward_stack, struct uwp_vec_view, IInspectable_iface )->runtime_class =
                L"Windows.Foundation.Collections.IVector`1<Windows.UI.Xaml.Navigation.PageStackEntry>";
    }
    if (nav->forward_stack)
    {
        *out = nav->forward_stack;
        IInspectable_AddRef( *out );
    }
    return S_OK;
}

HRESULT WINAPI uwp_frame_GoBack( void *iface );
static HRESULT WINAPI uwp_frame3_GoBack( void *iface, void *transitionInfo )
{
    (void)transitionInfo;
    return uwp_frame_GoBack( iface );
}
const void *uwp_frame3_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_frame3_GoBack,
    [7 ... 15] = uwp_generic_noop,
};

HRESULT WINAPI uwp_frame5_get_IsNavigationStackEnabled( void *iface, boolean *value )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (value) *value = (impl && impl->nav) ? impl->nav->nav_stack_enabled : TRUE;
    return S_OK;
}
HRESULT WINAPI uwp_frame5_put_IsNavigationStackEnabled( void *iface, boolean value )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
    if (nav) nav->nav_stack_enabled = value;
    return S_OK;
}
HRESULT WINAPI uwp_frame5_NavigateToType( void *iface, void *type_name_ptr, IInspectable *param,
                                          void *nav_options, boolean *result )
{
    return uwp_frame_navigate_impl( iface, type_name_ptr, param, nav_options, result );
}
const void *uwp_frame5_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_frame5_get_IsNavigationStackEnabled,
    [7] = uwp_frame5_put_IsNavigationStackEnabled,
    [8] = uwp_frame5_NavigateToType,
    [9 ... 15] = uwp_generic_noop,
};
const void *uwp_frame2_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_frame2_get_BackStack,
    [7] = uwp_frame2_get_ForwardStack,
    [8] = uwp_frame2_Navigate, /* Navigate(TypeName, param, transitionInfo, out bool) */
    [9 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_page_get_Frame( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_element *p;
    if (!out) return E_POINTER;
    *out = NULL;
    for (p = impl ? impl->parent : NULL; p; p = p->parent)
    {
        if (p->kind == UWP_KIND_FRAME)
        {
            *out = &p->IFrame_iface;
            uwp_sub_AddRef( &p->IFrame_iface );
            TRACE( "uwp_page_get_Frame(%s) -> %p (%s)\n",
                   debugstr_w(impl->class_name), *out, debugstr_w(p->name) );
            return S_OK;
        }
    }
    TRACE( "uwp_page_get_Frame(%s) -> NULL\n", impl ? debugstr_w(impl->class_name) : "(null)" );
    return S_OK;
}
static HRESULT WINAPI uwp_page_get_NavigationCacheMode( void *iface, INT32 *val )
{
    if (val) *val = 0;
    return S_OK;
}
static HRESULT WINAPI uwp_page_put_NavigationCacheMode( void *iface, INT32 val )
{
    return S_OK;
}
static HRESULT WINAPI uwp_page_get_NullOut( void *iface, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}
const void *uwp_page_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_page_get_Frame,
    [7] = uwp_page_get_NavigationCacheMode,
    [8] = uwp_page_put_NavigationCacheMode,
    [9] = uwp_page_get_NullOut,  /* get_TopAppBar */
    [10] = uwp_generic_noop,     /* put_TopAppBar */
    [11] = uwp_page_get_NullOut, /* get_BottomAppBar */
    [12 ... 15] = uwp_generic_noop,
};

static unsigned int uwp_sv_descendant_repeater_items_count( struct uwp_element *el, int depth )
{
    unsigned int best = 0, cnt;
    int i;
    if (!el || depth > 14) return 0;
    if (uwp_is_items_repeater( el ) &&
        !(el->name_flags & (UWP_NF_MENUITEMS_SUB | UWP_NF_FOOTER_MENUITEMS_SUB)))
    {
        for (i = 0; i < el->dp_cnt; i++)
        {
            if (el->dp_store[i].value)
            {
                cnt = uwp_winrt_vec_count( el->dp_store[i].value );
                if (cnt > 0)
                {
                    if (!el->children_coll ||
                        CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface )->count == 0)
                    {
                        el->last_measured_w = 0.0f;
                        el->last_measured_h = 0.0f;
                        g_layout_dirty = TRUE;
                        uwp_invalidate_window();
                    }
                    if (cnt > best) best = cnt;
                }
            }
        }
    }
    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el)
        {
            cnt = uwp_sv_descendant_repeater_items_count( ch, depth + 1 );
            if (cnt > best) best = cnt;
        }
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; v && k < v->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
            if (ch && ch != el)
            {
                cnt = uwp_sv_descendant_repeater_items_count( ch, depth + 1 );
                if (cnt > best) best = cnt;
            }
        }
    }
    return best;
}

static HRESULT WINAPI uwp_sv_get_zero_double( void *iface, double *out )
{
    if (out) *out = 0.0;
    return S_OK;
}
static HRESULT WINAPI uwp_sv_get_viewport_w( void *iface, double *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->actual_w > 0.0) ? impl->actual_w : 0.0;
    return S_OK;
}
static HRESULT WINAPI uwp_sv_get_viewport_h( void *iface, double *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->actual_h > 0.0) ? impl->actual_h : 0.0;
    return S_OK;
}
static HRESULT WINAPI uwp_sv_get_scrollable_h( void *iface, double *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    unsigned int rep_cnt = impl ? uwp_sv_descendant_repeater_items_count( impl, 0 ) : 0;
    if (out) *out = (rep_cnt >= 12) ? 500.0 : 0.0;
    return S_OK;
}
static HRESULT WINAPI uwp_sv_get_extent_h( void *iface, double *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    double vh = (impl && impl->actual_h > 0.0) ? impl->actual_h : 0.0;
    unsigned int rep_cnt = impl ? uwp_sv_descendant_repeater_items_count( impl, 0 ) : 0;
    if (out) *out = (rep_cnt >= 12) ? (vh + 500.0) : vh;
    return S_OK;
}
static HRESULT WINAPI uwp_sv_get_zoom( void *iface, float *out )
{
    if (out) *out = 1.0f;
    return S_OK;
}
static HRESULT WINAPI uwp_sv_get_collapsed( void *iface, int *out )
{
    if (out) *out = 1; /* Collapsed / Auto / Enabled */
    return S_OK;
}

const void *uwp_sv_vtbl[72] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_sv_get_collapsed,     /* get_HorizontalScrollMode (1 = Enabled) */
    [7] = uwp_generic_noop,         /* put_HorizontalScrollMode */
    [8] = uwp_sv_get_collapsed,     /* get_VerticalScrollMode (1 = Enabled) */
    [9 ... 23] = uwp_generic_noop,
    [24] = uwp_sv_get_collapsed,    /* get_HorizontalScrollBarVisibility (1 = Auto) */
    [25] = uwp_generic_noop,
    [26] = uwp_sv_get_collapsed,    /* get_VerticalScrollBarVisibility (1 = Auto) */
    [27 ... 39] = uwp_generic_noop,
    [40] = uwp_sv_get_zero_double,  /* get_HorizontalOffset */
    [41] = uwp_sv_get_viewport_w,   /* get_ViewportWidth */
    [42] = uwp_sv_get_zero_double,  /* get_ScrollableWidth */
    [43] = uwp_sv_get_collapsed,    /* get_ComputedHorizontalScrollBarVisibility */
    [44] = uwp_sv_get_viewport_w,   /* get_ExtentWidth */
    [45] = uwp_sv_get_zero_double,  /* get_VerticalOffset */
    [46] = uwp_sv_get_viewport_h,   /* get_ViewportHeight */
    [47] = uwp_sv_get_scrollable_h, /* get_ScrollableHeight */
    [48] = uwp_sv_get_collapsed,    /* get_ComputedVerticalScrollBarVisibility */
    [49] = uwp_sv_get_extent_h,     /* get_ExtentHeight */
    [50] = uwp_sv_get_zoom,         /* get_MinZoomFactor */
    [51] = uwp_generic_noop,        /* put_MinZoomFactor */
    [52] = uwp_sv_get_zoom,         /* get_MaxZoomFactor */
    [53] = uwp_generic_noop,        /* put_MaxZoomFactor */
    [54] = uwp_sv_get_zoom,         /* get_ZoomFactor */
    [55] = uwp_generic_noop,        /* get_ZoomSnapPoints */
    [56] = uwp_ui_event_add,        /* add_ViewChanged */
    [57] = uwp_generic_noop,        /* remove_ViewChanged */
    [58 ... 71] = uwp_generic_noop,
};

/* classify_uwp_class runs a chain of up to ~40 wcsstr/wcscmp probes on every
 * element create.  The result depends only on the class name, so memoize it
 * per class name using the same SRWLOCK/bucketed FNV-64 layout as the
 * class-flags plan cache in uwp_xaml.c. */
struct uwp_classify_plan
{
    struct uwp_classify_plan *next;
    ULONGLONG hash;
    WCHAR *cls;
    enum uwp_elem_kind kind;
};

#define UWP_CLASSIFY_BUCKETS 256
static SRWLOCK g_classify_lock = SRWLOCK_INIT;
static struct uwp_classify_plan *g_classify_plans[UWP_CLASSIFY_BUCKETS];

static enum uwp_elem_kind classify_uwp_class_compute( const WCHAR *cls )
{
    if (!cls) return UWP_KIND_GENERIC;
    if (uwp_wstr_substr( cls, L"Frame" ) && !uwp_wstr_substr( cls, L"Framework" )) return UWP_KIND_FRAME;
    if (uwp_wstr_substr( cls, L"Page" )) return UWP_KIND_PAGE;
    if (uwp_wstr_substr( cls, L"RowDefinition" )) return UWP_KIND_ROW_DEF;
    if (uwp_wstr_substr( cls, L"ColumnDefinition" )) return UWP_KIND_COL_DEF;
    if (uwp_wstr_substr( cls, L"StackPanel" )) return UWP_KIND_STACK_PANEL;
    if (uwp_wstr_substr( cls, L"WrapPanel" )) return UWP_KIND_WRAP_PANEL;
    if (uwp_wstr_equal( cls, L"Windows.UI.Xaml.Controls.Image" ) || uwp_wstr_equal( cls, L"Image" )) return UWP_KIND_IMAGE;
    if (uwp_wstr_substr( cls, L"ProgressRing" )) return UWP_KIND_PROGRESS_RING;
    if (uwp_wstr_substr( cls, L"Grid" ) || uwp_wstr_substr( cls, L"Panel" ) || uwp_wstr_substr( cls, L"Canvas" )) return UWP_KIND_GRID;
    if (uwp_wstr_substr( cls, L"Border" )) return UWP_KIND_BORDER;
    if (uwp_wstr_substr( cls, L"RadioButtons" )) return UWP_KIND_CONTENT_CONTROL;
    if (uwp_wstr_substr( cls, L"RadioButton" )) return UWP_KIND_TOGGLE_BUTTON;
    if (uwp_wstr_substr( cls, L"ToggleButton" )) return UWP_KIND_TOGGLE_BUTTON;
    if (uwp_wstr_substr( cls, L"Button" )) return UWP_KIND_BUTTON;
    if (uwp_wstr_substr( cls, L"TextBlock" )) return UWP_KIND_TEXT_BLOCK;
    if (uwp_wstr_substr( cls, L"ScrollViewer" )) return UWP_KIND_SCROLL_VIEWER;
    if (uwp_wstr_substr( cls, L"UserControl" )) return UWP_KIND_USER_CONTROL;
    if (uwp_wstr_substr( cls, L"ContentControl" ) || uwp_wstr_substr( cls, L"NavigationView" ) ||
        uwp_wstr_substr( cls, L"Pivot" ) || uwp_wstr_substr( cls, L"Viewbox" ) ||
        uwp_wstr_substr( cls, L"DesktopWindowXamlSource" )) return UWP_KIND_CONTENT_CONTROL;
    if (uwp_wstr_substr( cls, L"ResourceDictionary" ) || uwp_wstr_equal( cls, L"Microsoft.UI.Xaml.Controls.XamlControlsResources" ))
        return UWP_KIND_RESOURCE_DICT;
    if (uwp_wstr_equal( cls, L"Windows.UI.Color" )) return UWP_KIND_COLOR;
    if (uwp_wstr_substr( cls, L"Style" ) || uwp_wstr_substr( cls, L"Setter" ) || uwp_wstr_substr( cls, L"VisualState" )) return UWP_KIND_STYLE;
    if (uwp_wstr_substr( cls, L"Brush" )) return UWP_KIND_BRUSH;
    if (uwp_wstr_equal( cls, L"Windows.UI.Xaml.Controls.Flyout" ) ||
        uwp_wstr_equal( cls, L"Windows.UI.Xaml.Controls.MenuFlyout" ) ||
        uwp_wstr_equal( cls, L"Microsoft.UI.Xaml.Controls.CommandBarFlyout" ) ||
        uwp_wstr_equal( cls, L"Windows.UI.Xaml.Controls.Primitives.FlyoutBase" ) ||
        uwp_wstr_equal( cls, L"Flyout" ) || uwp_wstr_equal( cls, L"MenuFlyout" ))
        return UWP_KIND_FLYOUT;
    if (uwp_wstr_equal( cls, L"Windows.UI.Xaml.Controls.Primitives.Popup" ) ||
        uwp_wstr_equal( cls, L"Microsoft.UI.Xaml.Controls.Primitives.Popup" ))
        return UWP_KIND_POPUP;
    if (uwp_wstr_substr( cls, L"Accelerator" )) return UWP_KIND_ACCELERATOR;
    if (uwp_wstr_substr( cls, L"XamlUICommand" )) return UWP_KIND_XAML_COMMAND;
    return UWP_KIND_GENERIC;
}

static enum uwp_elem_kind classify_uwp_class_cached( const WCHAR *cls, BOOL *cached )
{
    ULONGLONG hash;
    unsigned int bucket;
    struct uwp_classify_plan *entry, *new_entry;
    WCHAR *cls_copy;
    enum uwp_elem_kind kind;

    if (!cls)
    {
        if (cached) *cached = FALSE;
        return UWP_KIND_GENERIC;
    }
    hash = uwp_class_name_hash64( cls );
    bucket = (unsigned int)(hash & (UWP_CLASSIFY_BUCKETS - 1));

    AcquireSRWLockShared( &g_classify_lock );
    for (entry = g_classify_plans[bucket]; entry; entry = entry->next)
        if (entry->hash == hash && uwp_wstr_equal( entry->cls, cls ))
        {
            xaml_dispatch_stats.classify_plan_hits++;
            ReleaseSRWLockShared( &g_classify_lock );
            if (cached) *cached = TRUE;
            return entry->kind;
        }
    ReleaseSRWLockShared( &g_classify_lock );

    xaml_dispatch_stats.classify_plan_misses++;
    kind = classify_uwp_class_compute( cls );
    if (cached) *cached = FALSE;

    /* A failed allocation just skips caching: the computed kind is still
     * returned and behavior is unchanged. */
    if (!(cls_copy = wcsdup( cls ))) return kind;
    if (!(new_entry = malloc( sizeof(*new_entry) )))
    {
        free( cls_copy );
        return kind;
    }
    new_entry->hash = hash;
    new_entry->cls = cls_copy;
    new_entry->kind = kind;

    AcquireSRWLockExclusive( &g_classify_lock );
    for (entry = g_classify_plans[bucket]; entry; entry = entry->next)
        if (entry->hash == hash && uwp_wstr_equal( entry->cls, cls ))
            break;
    if (!entry)
    {
        new_entry->next = g_classify_plans[bucket];
        g_classify_plans[bucket] = new_entry;
    }
    else
    {
        /* Another thread filled the slot after our shared miss. */
        kind = entry->kind;
        free( cls_copy );
        free( new_entry );
    }
    ReleaseSRWLockExclusive( &g_classify_lock );
    return kind;
}

enum uwp_elem_kind classify_uwp_class( const WCHAR *cls )
{
    return classify_uwp_class_cached( cls, NULL );
}

BOOL uwp_test_classify_cache_eval( const WCHAR *cls, UINT64 *out )
{
    BOOL cached = FALSE;
    enum uwp_elem_kind kind;

    if (!cls || !out) return FALSE;
    kind = classify_uwp_class_cached( cls, &cached );
    out[0] = (UINT64)kind;
    out[1] = cached ? 1 : 0;
    return TRUE;
}

void uwp_test_classify_cache_reset( void )
{
    struct uwp_classify_plan *entry, *next;
    unsigned int i;

    AcquireSRWLockExclusive( &g_classify_lock );
    for (i = 0; i < UWP_CLASSIFY_BUCKETS; i++)
    {
        for (entry = g_classify_plans[i]; entry; entry = next)
        {
            next = entry->next;
            free( entry->cls );
            free( entry );
        }
        g_classify_plans[i] = NULL;
    }
    xaml_dispatch_stats.classify_plan_hits = 0;
    xaml_dispatch_stats.classify_plan_misses = 0;
    ReleaseSRWLockExclusive( &g_classify_lock );
}

const struct IDispatchVtbl uwp_disp_vtbl =
{
    uwp_disp_QueryInterface,
    uwp_disp_AddRef,
    uwp_disp_Release,
    uwp_disp_GetTypeInfoCount,
    uwp_disp_GetTypeInfo,
    uwp_disp_GetIDsOfNames,
    uwp_disp_Invoke,
};

static HRESULT WINAPI uwp_dt_LoadContent( IInspectable *iface, IInspectable **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, IDataTemplate_iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (impl->template_xbf_data && impl->template_xbf_size)
    {
        *out = uwp_instantiate_xbf_substream( impl->template_xbf_data, impl->template_xbf_size,
                                              impl->template_sub_idx, impl->template_owner_comp );
        if (*out)
        {
            struct uwp_element *ce = uwp_elem_from_any( *out );
            WARN( "uwp_dt_LoadContent(%p) sub=%u -> %p (%s bc=%p clicks=%d)\n",
                  impl, (unsigned)impl->template_sub_idx, *out,
                  ce ? debugstr_w(ce->class_name) : "?",
                  ce ? ce->binding_connector : NULL, UWP_EV_CNT( ce, click_reg ) );
            return S_OK;
        }
    }
    if (impl->content)
    {
        *out = impl->content;
        IInspectable_AddRef( *out );
        return S_OK;
    }
    TRACE( "uwp_dt_LoadContent(%p) -> fallback Grid\n", impl );
    return uwp_element_create( L"Windows.UI.Xaml.Controls.Grid", NULL, NULL, (void **)out );
}

const void *uwp_data_template_vtbl[] =
{
    uwp_sub_QueryInterface, uwp_sub_AddRef, uwp_sub_Release,
    uwp_sub_GetIids, uwp_sub_GetRuntimeClassName, uwp_sub_GetTrustLevel,
    uwp_dt_LoadContent, /* slot 6: LoadContent */
};

static HRESULT WINAPI uwp_dts_SelectTemplate( IInspectable *iface, IInspectable *item, IInspectable *container, IInspectable **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, IDataTemplateSelector_iface );
    void *ovr = NULL;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl->outer) return S_OK;
    if (SUCCEEDED(IInspectable_QueryInterface( impl->outer, &IID_IDataTemplateSelectorOverrides_UWP, &ovr )) && ovr)
    {
        const struct abi_dts_overrides *adts = (const struct abi_dts_overrides *)ovr;
        if (adts->lpVtbl->SelectTemplateCore) adts->lpVtbl->SelectTemplateCore( ovr, item, container, (void **)out );
        IUnknown_Release( (IUnknown *)ovr );
    }
    if (!*out && SUCCEEDED(IInspectable_QueryInterface( impl->outer, &IID_IDataTemplateSelectorOverrides2_UWP, &ovr )) && ovr)
    {
        const struct abi_dts_overrides2 *adts2 = (const struct abi_dts_overrides2 *)ovr;
        if (adts2->lpVtbl->SelectTemplateForItemCore) adts2->lpVtbl->SelectTemplateForItemCore( ovr, item, (void **)out );
        IUnknown_Release( (IUnknown *)ovr );
    }
    return S_OK;
}

static HRESULT WINAPI uwp_dts2_SelectTemplateForItem( IInspectable *iface, IInspectable *item, IInspectable **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, IDataTemplateSelector2_iface );
    void *ovr = NULL;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl->outer) return S_OK;
    if (SUCCEEDED(IInspectable_QueryInterface( impl->outer, &IID_IDataTemplateSelectorOverrides2_UWP, &ovr )) && ovr)
    {
        const struct abi_dts_overrides2 *adts2 = (const struct abi_dts_overrides2 *)ovr;
        if (adts2->lpVtbl->SelectTemplateForItemCore) adts2->lpVtbl->SelectTemplateForItemCore( ovr, item, (void **)out );
        IUnknown_Release( (IUnknown *)ovr );
    }
    if (!*out && SUCCEEDED(IInspectable_QueryInterface( impl->outer, &IID_IDataTemplateSelectorOverrides_UWP, &ovr )) && ovr)
    {
        const struct abi_dts_overrides *adts = (const struct abi_dts_overrides *)ovr;
        if (adts->lpVtbl->SelectTemplateCore) adts->lpVtbl->SelectTemplateCore( ovr, item, NULL, (void **)out );
        IUnknown_Release( (IUnknown *)ovr );
    }
    return S_OK;
}

const void *uwp_dts_vtbl[] =
{
    uwp_sub_QueryInterface, uwp_sub_AddRef, uwp_sub_Release,
    uwp_sub_GetIids, uwp_sub_GetRuntimeClassName, uwp_sub_GetTrustLevel,
    uwp_dts_SelectTemplate, /* slot 6 */
};

const void *uwp_dts2_vtbl[] =
{
    uwp_sub_QueryInterface, uwp_sub_AddRef, uwp_sub_Release,
    uwp_sub_GetIids, uwp_sub_GetRuntimeClassName, uwp_sub_GetTrustLevel,
    uwp_dts2_SelectTemplateForItem, /* slot 6 */
};

struct uwp_evc_args
{
    IInspectable IInspectable_iface;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    float x, y, w, h;
    struct winrt_obj core;
};
static void WINAPI uwp_evc_args_destroy( struct winrt_obj *obj )
{
    struct uwp_evc_args *a = CONTAINING_RECORD( obj, struct uwp_evc_args, core );
    free( a );
}
static const struct winrt_flat_face_entry uwp_evc_args_faces[] =
{
    { &IID_IEffectiveViewportChangedEventArgs_UWP, offsetof( struct uwp_evc_args, IInspectable_iface ) },
};
static const struct winrt_type uwp_evc_args_type =
{
    "Windows.UI.Xaml.EffectiveViewportChangedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_evc_args_destroy,
    uwp_page_args_reject_iids, ARRAY_SIZE( uwp_page_args_reject_iids ),
    uwp_evc_args_faces, ARRAY_SIZE( uwp_evc_args_faces ),
};

static HRESULT WINAPI uwp_evc_args_QI( IInspectable *iface, REFIID iid, void **out )
{
    struct uwp_evc_args *a = CONTAINING_RECORD( iface, struct uwp_evc_args, IInspectable_iface );
    HRESULT hr = winrt_obj_qi( &a->core, iface, iid, out );
    if (hr != S_OK) WARN( "uwp_evc_args_QI: unmatched %s\n", debugstr_guid(iid) );
    return hr;
}
static ULONG WINAPI uwp_evc_args_AddRef( IInspectable *iface )
{
    struct uwp_evc_args *a = CONTAINING_RECORD( iface, struct uwp_evc_args, IInspectable_iface );
    return winrt_obj_addref( &a->core );
}
static ULONG WINAPI uwp_evc_args_Release( IInspectable *iface )
{
    struct uwp_evc_args *a = CONTAINING_RECORD( iface, struct uwp_evc_args, IInspectable_iface );
    return winrt_obj_release( &a->core );
}
static HRESULT WINAPI uwp_evc_args_GetIids( IInspectable *iface, ULONG *cnt, IID **iids )
{
    if (cnt) *cnt = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_evc_args_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.EffectiveViewportChangedEventArgs", 49, name );
}
static HRESULT WINAPI uwp_evc_args_GetTrustLevel( IInspectable *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI uwp_evc_args_get_EffectiveViewport( IInspectable *iface, float *rect )
{
    struct uwp_evc_args *a = CONTAINING_RECORD( iface, struct uwp_evc_args, IInspectable_iface );
    if (!rect) return E_POINTER;
    WARN( "uwp_evc_args_get_EffectiveViewport -> (%.0f,%.0f,%.0f,%.0f)\n", a->x, a->y, a->w, a->h );
    rect[0] = a->x; rect[1] = a->y; rect[2] = a->w; rect[3] = a->h;
    return S_OK;
}
static HRESULT WINAPI uwp_evc_args_get_MaxViewport( IInspectable *iface, float *rect )
{
    if (!rect) return E_POINTER;
    rect[0] = 0.0f; rect[1] = 0.0f; rect[2] = 1020.0f; rect[3] = 740.0f;
    return S_OK;
}
static HRESULT WINAPI uwp_evc_args_get_BringIntoViewDist( IInspectable *iface, double *val )
{
    if (val) *val = 0.0;
    return S_OK;
}
static const void *uwp_evc_args_vtbl[] =
{
    uwp_evc_args_QI, uwp_evc_args_AddRef, uwp_evc_args_Release,
    uwp_evc_args_GetIids, uwp_evc_args_GetRuntimeClassName, uwp_evc_args_GetTrustLevel,
    uwp_evc_args_get_EffectiveViewport,
    uwp_evc_args_get_MaxViewport,
    uwp_evc_args_get_BringIntoViewDist,
    uwp_evc_args_get_BringIntoViewDist,
};

static void uwp_fire_evc_one( struct uwp_element *impl, IInspectable *handler )
{
    struct uwp_evc_args *args;
    IInspectable *sender;
    struct xaml_event_handler *h = (struct xaml_event_handler *)handler;
    if (!impl || !handler) return;
    if (!(args = calloc( 1, sizeof(*args) ))) return;
    args->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_evc_args_vtbl;
    winrt_obj_init_flat_refs( &args->core, &uwp_evc_args_type, &args->IInspectable_iface, 1 );
    args->x = 0.0f;
    args->y = 0.0f;
    args->w = impl->actual_w > 10.0 ? (float)impl->actual_w : 960.0f;
    args->h = impl->actual_h > 10.0 ? (float)impl->actual_h : 650.0f;
    sender = impl->outer ? impl->outer : &impl->IFrameworkElement_iface;
    WARN( "EVC_BEFORE %s (%s) h=%p sender=%p rect=(%.0f,%.0f,%.0f,%.0f)\n",
          debugstr_w(impl->class_name), debugstr_w(impl->name), h, sender, args->x, args->y, args->w, args->h );
    __TRY
    {
        h->lpVtbl->Invoke( h, sender, &args->IInspectable_iface );
    }
    __EXCEPT_ALL
    {
        WARN( "EVC_EXCEPT %s (%s)\n", debugstr_w(impl->class_name), debugstr_w(impl->name) );
    }
    __ENDTRY;
    WARN( "EVC_AFTER %s (%s)\n", debugstr_w(impl->class_name), debugstr_w(impl->name) );
    IInspectable_Release( &args->IInspectable_iface );
}

void uwp_fire_evc_if_needed( struct uwp_element *impl )
{
    void **handlers = NULL;
    unsigned int i, count;
    if (!impl || UWP_EV_CNT( impl, evc_reg ) == 0 || impl->evc_fired) return;
    impl->evc_fired = TRUE;
    count = xaml_event_registry_snapshot_alloc( &impl->events->evc_reg, &handlers );
    for (i = 0; i < count; i++)
    {
        uwp_fire_evc_one( impl, (IInspectable *)handlers[i] );
        IUnknown_Release( (IUnknown *)handlers[i] );
    }
    free( handlers );
}

HRESULT WINAPI uwp_fe6_get_ActualTheme( IInspectable *iface, int *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    int theme;
    if (!impl) { if (val) *val = 1; return E_NOINTERFACE; }
    theme = uwp_is_light_theme( impl ) ? 1 : 2;
    TRACE( "uwp_fe6_get_ActualTheme(%s, %s) -> %d\n",
           debugstr_w(impl->class_name), debugstr_w(impl->name), theme );
    if (val) *val = theme;
    return S_OK;
}
HRESULT WINAPI uwp_fe6_add_ActualThemeChanged( IInspectable *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (tok) tok->value = 0;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->actual_theme_reg, handler, tok );
}
HRESULT WINAPI uwp_fe6_remove_ActualThemeChanged( IInspectable *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->actual_theme_reg, tok );
}
void uwp_fire_actual_theme_changed( struct uwp_element *el )
{
    if (!el || !el->events || el->events->actual_theme_reg.count == 0) return;
    uwp_fire_event_registry( &el->events->actual_theme_reg,
                             el->outer ? el->outer : &el->IInspectable_iface,
                             NULL, "FrameworkElement::ActualThemeChanged" );
}
const void *uwp_fe6_vtbl[12] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_fe6_get_ActualTheme,
    [7] = uwp_fe6_add_ActualThemeChanged,
    [8] = uwp_fe6_remove_ActualThemeChanged,
    [9 ... 11] = uwp_generic_noop,
};

HRESULT WINAPI uwp_fe7_get_IsLoaded( IInspectable *iface, boolean *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_element *p;
    BOOL loaded;
    if (!impl) { if (val) *val = FALSE; return E_NOINTERFACE; }
    loaded = impl->loaded_fired;
    for (p = impl->parent; !loaded && p; p = p->parent)
        if (p->loaded_fired) loaded = TRUE;
    TRACE( "uwp_fe7_get_IsLoaded(%s, %s) -> %d (w=%.0f h=%.0f)\n",
           debugstr_w(impl->class_name), debugstr_w(impl->name), loaded, impl->actual_w, impl->actual_h );
    if (val) *val = loaded ? TRUE : FALSE;
    return S_OK;
}
HRESULT WINAPI uwp_fe7_add_EffectiveViewportChanged( IInspectable *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    HRESULT hr;
    if (tok) tok->value = 0;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    hr = xaml_event_registry_add( &ev->evc_reg, handler, tok );
    if (SUCCEEDED(hr) && handler)
    {
        WARN( "EVC_ADD %s (%s) h=%p tok=%I64d\n", debugstr_w(impl->class_name), debugstr_w(impl->name),
              handler, tok ? tok->value : 0 );
        impl->evc_fired = FALSE;
        uwp_invalidate_window();
    }
    return hr;
}
HRESULT WINAPI uwp_fe7_remove_EffectiveViewportChanged( IInspectable *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    if (uwp_is_items_repeater( impl ))
        WARN( "EVC_REM %s (%s) tok=%lld\n", debugstr_w(impl->class_name), debugstr_w(impl->name), (long long)tok.value );
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->evc_reg, tok );
}
static HRESULT WINAPI uwp_fe7_InvalidateViewport( IInspectable *iface )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, IFrameworkElement7_iface );
    void **handlers = NULL;
    unsigned int i, count;
    if (!impl || !impl->events) return S_OK;
    count = xaml_event_registry_snapshot_alloc( &impl->events->evc_reg, &handlers );
    for (i = 0; i < count; i++)
    {
        uwp_fire_evc_one( impl, (IInspectable *)handlers[i] );
        IUnknown_Release( (IUnknown *)handlers[i] );
    }
    free( handlers );
    return S_OK;
}
const void *uwp_fe7_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_fe7_get_IsLoaded,                    /* slot 6: get_IsLoaded */
    [7] = uwp_fe7_add_EffectiveViewportChanged,    /* slot 7: add_EffectiveViewportChanged */
    [8] = uwp_fe7_remove_EffectiveViewportChanged, /* slot 8: remove_EffectiveViewportChanged */
    [9] = uwp_fe7_InvalidateViewport,              /* slot 9: InvalidateViewport */
    [10 ... 31] = uwp_generic_noop,
};
void uwp_mark_in_visual_tree( IInspectable *content )
{
    struct uwp_element *el = uwp_elem_from_any( content );
    if (el) el->in_visual_tree = TRUE;
}

void uwp_fire_loaded_content( IInspectable *content )
{
    struct uwp_element *el;
    if (!content) return;
    el = uwp_elem_from_any( content );
    if (el) uwp_fire_loaded_tree( el );
}

void uwp_realize_deferred_entry( struct uwp_defer_entry *de );
void uwp_vsm_invalidate_eval_chain( struct uwp_element *el );

void uwp_record_xbf_ref( struct uwp_element *root, const WCHAR *full_name,
                                const WCHAR *short_name, BOOL is_resource_path )
{
    int i;
    if (!root || !full_name || !full_name[0] || !short_name || !short_name[0]) return;
    for (i = 0; i < root->xbf_ref_cnt; i++)
    {
        if (!wcscmp( root->xbf_refs[i].full_name, full_name )) return;
    }
    if (!xaml_vec_grow( (void **)&root->xbf_refs, &root->xbf_ref_cap, root->xbf_ref_cnt + 1, sizeof(*root->xbf_refs), 32 ))
        return;
    lstrcpynW( root->xbf_refs[root->xbf_ref_cnt].full_name, full_name,
               ARRAY_SIZE(root->xbf_refs[0].full_name) );
    lstrcpynW( root->xbf_refs[root->xbf_ref_cnt].short_name, short_name,
               ARRAY_SIZE(root->xbf_refs[0].short_name) );
    root->xbf_refs[root->xbf_ref_cnt].is_resource_path = is_resource_path;
    root->xbf_refs[root->xbf_ref_cnt].instantiated = FALSE;
    root->xbf_ref_cnt++;
}

void uwp_mark_xbf_ref_instantiated( struct uwp_element *root, const WCHAR *cls_name )
{
    int i;
    if (!root || !cls_name || !cls_name[0]) return;
    for (i = 0; i < root->xbf_ref_cnt; i++)
    {
        if (uwp_wstr_equal( root->xbf_refs[i].full_name, cls_name ))
            root->xbf_refs[i].instantiated = TRUE;
    }
}

static BOOL uwp_tree_has_class( struct uwp_element *el, const WCHAR *full_name )
{
    struct uwp_vec_view *v;
    unsigned int k;
    const WCHAR *dot;
    if (!el || !full_name) return FALSE;
    if (el->class_name[0] && uwp_wstr_equal( el->class_name, full_name )) return TRUE;
    if (uwp_elem_default_style_key_name( el )[0] && uwp_wstr_equal( uwp_elem_default_style_key_name( el ), full_name )) return TRUE;
    dot = wcsrchr( full_name, L'.' );
    if ((el->kind == UWP_KIND_USER_CONTROL || el->kind == UWP_KIND_PAGE) &&
        el->name[0] && uwp_wstr_equal( el->name, dot ? dot + 1 : full_name ))
        return TRUE;
    if (el->outer && (el->kind == UWP_KIND_USER_CONTROL || el->kind == UWP_KIND_PAGE))
    {
        HSTRING hcls = NULL;
        if (SUCCEEDED(IInspectable_GetRuntimeClassName( el->outer, &hcls )) && hcls)
        {
            const WCHAR *rcls = WindowsGetStringRawBuffer( hcls, NULL );
            BOOL match = (rcls && uwp_wstr_equal( rcls, full_name ));
            WindowsDeleteString( hcls );
            if (match) return TRUE;
        }
    }
    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        if (ch && ch != el && uwp_tree_has_class( ch, full_name )) return TRUE;
    }
    if (el->children_coll)
    {
        v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        for (k = 0; k < v->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
            if (ch && ch != el && uwp_tree_has_class( ch, full_name )) return TRUE;
        }
    }
    return FALSE;
}

static struct uwp_element *uwp_find_empty_holder_border( struct uwp_element *el, const WCHAR *match_prefix, BOOL prefix_only )
{
    struct uwp_vec_view *v;
    unsigned int k;
    if (!el) return NULL;
    if (el->kind == UWP_KIND_BORDER && el->visibility == 0 && !el->children_coll && !el->content)
    {
        if (!prefix_only) return el;
        if (match_prefix && el->name[0])
        {
            WCHAR pfx[8];
            int plen = min( 4, (int)wcslen( match_prefix ) );
            if (plen >= 3)
            {
                lstrcpynW( pfx, match_prefix, plen + 1 );
                if (uwp_wstr_substr( el->name, pfx )) return el;
            }
        }
    }
    if (el->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( el->content );
        struct uwp_element *r;
        if (ch && ch != el && (r = uwp_find_empty_holder_border( ch, match_prefix, prefix_only ))) return r;
    }
    if (el->children_coll)
    {
        v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        for (k = 0; k < v->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
            struct uwp_element *r;
            if (ch && ch != el && (r = uwp_find_empty_holder_border( ch, match_prefix, prefix_only ))) return r;
        }
    }
    return NULL;
}


static BOOL uwp_instantiate_xbf_control_into( struct uwp_element *holder, const WCHAR *full_name,
                                              const WCHAR *short_name )
{
    void *inst = NULL;
    IInspectable *hold_raw = NULL;
    struct uwp_element *el = NULL;
    HRESULT hr;

    if (!holder || !full_name || !full_name[0]) return FALSE;

    hr = uwp_create_instance_from_provider_el( full_name, &inst, &el );
    if (!el && inst && SUCCEEDED(hr))
        el = uwp_elem_from_any( inst );

    if (!el)
    {
        IInspectable *raw = NULL;
        if (SUCCEEDED(uwp_element_create( full_name, NULL, NULL, (void **)&raw )) && raw)
        {
            el = uwp_elem_from_any( raw );
            if (el) hold_raw = raw;
            else IInspectable_Release( raw );
        }
    }
    if (!el) return FALSE;

    if (inst)
    {
        el->provider_inst = (IInspectable *)inst;
        uwp_elem_register_alias( el, inst );
    }
    {
        UINT64 base_cf = el->class_flags & ~(UWP_CF_WINUI_PREFIX | UWP_CF_UWP_PREFIX);
        UINT64 base_cf2 = el->class_flags2 & ~UWP_CF2_CLASS_NAME_PRED_MASK;
        lstrcpynW( el->class_name, full_name, ARRAY_SIZE(el->class_name) );
        uwp_elem_sync_class_flags( el );
        el->class_flags |= base_cf;
        el->class_flags2 |= base_cf2;
    }
    if (!el->children_coll && !el->content)
        uwp_populate_element_from_pri_xbf( el, short_name );

    if (!el->children_coll && !el->content)
    {
        TRACE( "uwp_instantiate_xbf_control_into: %s yielded empty tree\n", debugstr_w(full_name) );
        if (hold_raw) IInspectable_Release( hold_raw );
        return FALSE;
    }

    if (!holder->children_coll) uwp_vec_create( holder, &holder->children_coll );
    uwp_vec_Append( holder->children_coll, el->outer ? (void *)el->outer : (void *)&el->IInspectable_iface );
    el->parent = holder;
    el->in_visual_tree = TRUE;
    holder->in_visual_tree = TRUE;
    if (hold_raw) IInspectable_Release( hold_raw );
    uwp_vsm_invalidate_eval_chain( el );
    uwp_realize_empty_panel_defers( el );
    uwp_fire_loaded_tree( el );
    TRACE( "uwp_instantiate_xbf_control_into: hosted %s in %s\n",
           debugstr_w(el->class_name), debugstr_w(holder->name) );
    return TRUE;
}

BOOL uwp_populate_page_from_xbf_refs( struct uwp_element *page_el )
{
    int i;
    struct uwp_element *any_holder;

    if (!page_el || !page_el->xbf_parsed) return FALSE;

    uwp_realize_empty_panel_defers( page_el );

    /* Check if page already has populated content and no empty placeholder holders needing XBF controls */
    any_holder = uwp_find_empty_holder_border( page_el, NULL, FALSE );
    if (!any_holder)
        return page_el->children_coll != NULL || page_el->content != NULL;

    for (i = 0; i < page_el->xbf_ref_cnt; i++)
    {
        struct uwp_xbf_ref *ref = &page_el->xbf_refs[i];
        if (!ref->is_resource_path && uwp_tree_has_class( page_el, ref->full_name ))
        {
            ref->instantiated = TRUE;
            return TRUE;
        }
    }

    for (i = 0; i < page_el->xbf_ref_cnt; i++)
    {
        struct uwp_xbf_ref *ref = &page_el->xbf_refs[i];
        struct uwp_element *holder;

        if (ref->is_resource_path || ref->instantiated) continue;
        holder = uwp_find_empty_holder_border( page_el, ref->short_name, TRUE );
        if (!holder) holder = any_holder;
        if (holder && holder->parent && uwp_is_pivot_item( holder->parent ))
            continue;
        if (holder && uwp_instantiate_xbf_control_into( holder, ref->full_name, ref->short_name ))
        {
            ref->instantiated = TRUE;
            return TRUE;
        }
    }

    return page_el->children_coll != NULL || page_el->content != NULL;
}


struct uwp_element *g_focused_textbox = NULL;

static const GUID IID_INavigationEventArgs_UWP =
    { 0xb6aa9834, 0x6691, 0x44d1, { 0xbd, 0xf7, 0x58, 0x82, 0x0c, 0x27, 0xb0, 0xd0 } };
static const GUID IID_INavigationEventArgs2_UWP =
    { 0xdbff71d9, 0x979a, 0x4b2e, { 0xa4, 0x9b, 0x3b, 0xb1, 0x7f, 0xde, 0xf5, 0x74 } };
static const GUID IID_INavigationEventArgs_WinUI =
    { 0x876b70b4, 0x2923, 0x5785, { 0x9c, 0xea, 0x2e, 0x44, 0xaa, 0x07, 0x61, 0xbd } };
static const GUID IID_IPageStackEntry_UWP =
    { 0xef8814a6, 0x9388, 0x4aca, { 0x85, 0x72, 0x40, 0x51, 0x94, 0x06, 0x90, 0x80 } };

static const void *uwp_nea_vtbl[];
static const void *uwp_nea2_vtbl[];
static const void *uwp_pse_vtbl[];

static inline struct uwp_nav_event_args *impl_from_nav_args( void *iface )
{
    return CONTAINING_RECORD( iface, struct uwp_nav_event_args, INavigationEventArgs_iface );
}
static inline struct uwp_nav_event_args *impl_from_nav_args2( void *iface )
{
    return CONTAINING_RECORD( iface, struct uwp_nav_event_args, INavigationEventArgs2_iface );
}

/* Hidden tail wrapper: struct uwp_nav_event_args lives in the shared layout
 * header included by TUs that keep winrt_object.h out, so the control block
 * rides after the layout struct instead of inside it. */
struct uwp_nav_args_wrap
{
    struct uwp_nav_event_args args;
    struct winrt_obj core;
};
static struct winrt_obj *uwp_nav_args_core( struct uwp_nav_event_args *a )
{
    return &CONTAINING_RECORD( a, struct uwp_nav_args_wrap, args )->core;
}
static void WINAPI uwp_nav_event_args_destroy( struct winrt_obj *obj )
{
    struct uwp_nav_args_wrap *w = CONTAINING_RECORD( obj, struct uwp_nav_args_wrap, core );
    struct uwp_nav_event_args *a = &w->args;
    if (a->content) IInspectable_Release( a->content );
    if (a->parameter) IInspectable_Release( a->parameter );
    if (a->transition_info) IInspectable_Release( a->transition_info );
    if (a->uri) IInspectable_Release( a->uri );
    if (a->source_page_type.Name) WindowsDeleteString( a->source_page_type.Name );
    free( w );
}
static const struct winrt_flat_face_entry uwp_nea_faces[] =
{
    { &IID_INavigationEventArgs_UWP, offsetof( struct uwp_nav_event_args, INavigationEventArgs_iface ) },
    { &IID_INavigationEventArgs_WinUI, offsetof( struct uwp_nav_event_args, INavigationEventArgs_iface ) },
    { &IID_INavigationEventArgs2_UWP, offsetof( struct uwp_nav_event_args, INavigationEventArgs2_iface ) },
};
static const struct winrt_type uwp_nea_type =
{
    "Windows.UI.Xaml.Navigation.NavigationEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_nav_event_args_destroy,
    uwp_page_args_reject_iids, ARRAY_SIZE( uwp_page_args_reject_iids ),
    uwp_nea_faces, ARRAY_SIZE( uwp_nea_faces ),
};
static const struct winrt_flat_face_entry uwp_pse_faces[] =
{
    { &IID_IPageStackEntry_UWP, offsetof( struct uwp_nav_event_args, INavigationEventArgs_iface ) },
    { &IID_IDependencyObject, offsetof( struct uwp_nav_event_args, INavigationEventArgs_iface ) },
    { &IID_INavigationEventArgs_UWP, offsetof( struct uwp_nav_event_args, INavigationEventArgs_iface ) },
    { &IID_INavigationEventArgs2_UWP, offsetof( struct uwp_nav_event_args, INavigationEventArgs2_iface ) },
};
static const struct winrt_type uwp_pse_type =
{
    "Windows.UI.Xaml.Navigation.PageStackEntry",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_nav_event_args_destroy,
    uwp_page_args_reject_iids, ARRAY_SIZE( uwp_page_args_reject_iids ),
    uwp_pse_faces, ARRAY_SIZE( uwp_pse_faces ),
};

static HRESULT WINAPI uwp_nea_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_nav_event_args *a = impl_from_nav_args( iface );
    return winrt_obj_qi( uwp_nav_args_core( a ), iface, iid, out );
}
static ULONG WINAPI uwp_nea_AddRef( void *iface )
{
    struct uwp_nav_event_args *a = impl_from_nav_args( iface );
    return winrt_obj_addref( uwp_nav_args_core( a ) );
}
ULONG WINAPI uwp_nea_Release( void *iface )
{
    struct uwp_nav_event_args *a = impl_from_nav_args( iface );
    return winrt_obj_release( uwp_nav_args_core( a ) );
}
static HRESULT WINAPI uwp_nea_GetIids( void *iface, ULONG *cnt, IID **iids )
{
    IID *out = CoTaskMemAlloc( 2 * sizeof(IID) );
    if (!out) return E_OUTOFMEMORY;
    out[0] = IID_INavigationEventArgs_UWP;
    out[1] = IID_INavigationEventArgs2_UWP;
    *cnt = 2;
    *iids = out;
    return S_OK;
}
static HRESULT WINAPI uwp_nea_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR winui[] = L"Microsoft.UI.Xaml.Navigation.NavigationEventArgs";
    static const WCHAR uwp[] = L"Windows.UI.Xaml.Navigation.NavigationEventArgs";
    const WCHAR *cls = xaml_is_winui3() ? winui : uwp;
    return WindowsCreateString( cls, wcslen( cls ), name );
}
static HRESULT WINAPI uwp_nea_GetTrustLevel( void *iface, TrustLevel *lvl ) { if (lvl) *lvl = BaseTrust; return S_OK; }
static HRESULT WINAPI uwp_nea_get_Content( void *iface, IInspectable **val )
{
    struct uwp_nav_event_args *a = impl_from_nav_args( iface );
    if (!val) return E_POINTER;
    *val = a->content;
    if (*val) IInspectable_AddRef( *val );
    return S_OK;
}
static HRESULT WINAPI uwp_nea_get_Parameter( void *iface, IInspectable **val )
{
    struct uwp_nav_event_args *a = impl_from_nav_args( iface );
    TRACE( "uwp_nea_get_Parameter iface=%p param=%p\n", iface, a->parameter );
    if (!val) return E_POINTER;
    *val = a->parameter;
    if (*val) IInspectable_AddRef( *val );
    return S_OK;
}
static HRESULT WINAPI uwp_nea_get_SourcePageType( void *iface, TypeName *val )
{
    struct uwp_nav_event_args *a = impl_from_nav_args( iface );
    if (!val) return E_POINTER;
    val->Name = NULL;
    val->Kind = a->source_page_type.Kind;
    if (a->source_page_type.Name)
        WindowsDuplicateString( a->source_page_type.Name, &val->Name );
    return S_OK;
}
static HRESULT WINAPI uwp_nea_get_NavigationMode( void *iface, INT32 *val )
{
    struct uwp_nav_event_args *a = impl_from_nav_args( iface );
    if (val) *val = a->nav_mode;
    return S_OK;
}
static HRESULT WINAPI uwp_nea_get_Uri( void *iface, IInspectable **val )
{
    struct uwp_nav_event_args *a = impl_from_nav_args( iface );
    if (!val) return E_POINTER;
    *val = a->uri;
    if (*val) IInspectable_AddRef( *val );
    return S_OK;
}
static HRESULT WINAPI uwp_nea_put_Uri( void *iface, IInspectable *val )
{
    struct uwp_nav_event_args *a = impl_from_nav_args( iface );
    if (a->uri) IInspectable_Release( a->uri );
    a->uri = val;
    if (val) IInspectable_AddRef( val );
    return S_OK;
}

static HRESULT WINAPI uwp_nea2_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_nav_event_args *a = impl_from_nav_args2( iface );
    /* Preserve the historical PageStackEntry slot-1 quirk: its INavigationEventArgs2
     * face routes through uwp_nea_QI, which does not serve IPageStackEntry or
     * IDependencyObject (only the slot-0 pse face does). */
    if (a->INavigationEventArgs_iface.lpVtbl == (const struct IInspectableVtbl *)uwp_pse_vtbl)
    {
        struct winrt_obj *core = uwp_nav_args_core( a );
        if (!out) return E_POINTER;
        *out = NULL;
        if (IsEqualGUID( iid, &IID_IUnknown ) ||
            IsEqualGUID( iid, &IID_IInspectable ) ||
            IsEqualGUID( iid, &IID_IAgileObject ) ||
            IsEqualGUID( iid, &IID_INavigationEventArgs_UWP ) ||
            IsEqualGUID( iid, &IID_INavigationEventArgs_WinUI ))
        {
            *out = &a->INavigationEventArgs_iface;
            winrt_obj_addref( core );
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_INavigationEventArgs2_UWP ))
        {
            *out = &a->INavigationEventArgs2_iface;
            winrt_obj_addref( core );
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    return uwp_nea_QI( &a->INavigationEventArgs_iface, iid, out );
}
static ULONG WINAPI uwp_nea2_AddRef( void *iface ) { return uwp_nea_AddRef( &impl_from_nav_args2(iface)->INavigationEventArgs_iface ); }
ULONG WINAPI uwp_nea2_Release( void *iface ) { return uwp_nea_Release( &impl_from_nav_args2(iface)->INavigationEventArgs_iface ); }
static HRESULT WINAPI uwp_nea2_GetIids( void *iface, ULONG *cnt, IID **iids ) { return uwp_nea_GetIids( &impl_from_nav_args2(iface)->INavigationEventArgs_iface, cnt, iids ); }
static HRESULT WINAPI uwp_nea2_GetRuntimeClassName( void *iface, HSTRING *name ) { return uwp_nea_GetRuntimeClassName( &impl_from_nav_args2(iface)->INavigationEventArgs_iface, name ); }
static HRESULT WINAPI uwp_nea2_GetTrustLevel( void *iface, TrustLevel *lvl ) { return uwp_nea_GetTrustLevel( &impl_from_nav_args2(iface)->INavigationEventArgs_iface, lvl ); }
static HRESULT WINAPI uwp_nea2_get_NavigationTransitionInfo( void *iface, IInspectable **val )
{
    struct uwp_nav_event_args *a = impl_from_nav_args2( iface );
    if (!val) return E_POINTER;
    *val = a->transition_info;
    if (*val) IInspectable_AddRef( *val );
    return S_OK;
}

static const void *uwp_nea_vtbl[] =
{
    uwp_nea_QI, uwp_nea_AddRef, uwp_nea_Release,
    uwp_nea_GetIids, uwp_nea_GetRuntimeClassName, uwp_nea_GetTrustLevel,
    uwp_nea_get_Content,
    uwp_nea_get_Parameter,
    uwp_nea_get_SourcePageType,
    uwp_nea_get_NavigationMode,
    uwp_nea_get_Uri,
    uwp_nea_put_Uri,
};
static const void *uwp_nea2_vtbl[] =
{
    uwp_nea2_QI, uwp_nea2_AddRef, uwp_nea2_Release,
    uwp_nea2_GetIids, uwp_nea2_GetRuntimeClassName, uwp_nea2_GetTrustLevel,
    uwp_nea2_get_NavigationTransitionInfo,
};

static HRESULT WINAPI uwp_pse_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_nav_event_args *a = impl_from_nav_args( iface );
    return winrt_obj_qi( uwp_nav_args_core( a ), iface, iid, out );
}
static HRESULT WINAPI uwp_pse_GetIids( void *iface, ULONG *cnt, IID **iids )
{
    IID *out = CoTaskMemAlloc( sizeof(IID) );
    if (!out) return E_OUTOFMEMORY;
    out[0] = IID_IPageStackEntry_UWP;
    *cnt = 1;
    *iids = out;
    return S_OK;
}
static HRESULT WINAPI uwp_pse_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.UI.Xaml.Navigation.PageStackEntry";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}
static HRESULT WINAPI uwp_pse_get_NavigationTransitionInfo( void *iface, IInspectable **val )
{
    struct uwp_nav_event_args *a = impl_from_nav_args( iface );
    if (!val) return E_POINTER;
    *val = a->transition_info;
    if (*val) IInspectable_AddRef( *val );
    return S_OK;
}
static const void *uwp_pse_vtbl[] =
{
    uwp_pse_QI, uwp_nea_AddRef, uwp_nea_Release,
    uwp_pse_GetIids, uwp_pse_GetRuntimeClassName, uwp_nea_GetTrustLevel,
    uwp_nea_get_SourcePageType,
    uwp_nea_get_Parameter,
    uwp_pse_get_NavigationTransitionInfo,
};

struct uwp_nav_event_args *uwp_page_stack_entry_create( IInspectable *content, IInspectable *param,
                                                        const TypeName *type, IInspectable *transition_info )
{
    struct uwp_nav_event_args *a = uwp_nav_event_args_create( content, param, type, transition_info );
    if (a)
    {
        struct uwp_nav_args_wrap *w = CONTAINING_RECORD( a, struct uwp_nav_args_wrap, args );
        a->INavigationEventArgs_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_pse_vtbl;
        w->core.type = &uwp_pse_type;
    }
    return a;
}

struct uwp_nav_event_args *uwp_nav_event_args_create( IInspectable *content, IInspectable *param,
                                                             const TypeName *type, IInspectable *transition_info )
{
    struct uwp_nav_args_wrap *w = calloc( 1, sizeof(*w) );
    struct uwp_nav_event_args *a;
    if (!w) return NULL;
    a = &w->args;
    a->INavigationEventArgs_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_nea_vtbl;
    a->INavigationEventArgs2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_nea2_vtbl;
    a->ref = 1;
    winrt_obj_init_flat_refs( &w->core, &uwp_nea_type, &a->INavigationEventArgs_iface, 1 );
    a->content = content;
    if (content) IInspectable_AddRef( content );
    a->parameter = param;
    if (param) IInspectable_AddRef( param );
    a->transition_info = transition_info;
    if (transition_info) IInspectable_AddRef( transition_info );
    if (type)
    {
        a->source_page_type.Kind = type->Kind;
        if (type->Name) WindowsDuplicateString( type->Name, &a->source_page_type.Name );
    }
    a->nav_mode = 0; /* NavigationMode_New */
    return a;
}
const WCHAR *uwp_btype_to_class_name( WORD tid )
{
    WORD idx = tid & 0x7fff;

    if ((tid & 0x8000) && idx < ARRAY_SIZE( xbf_known_types ) && xbf_known_types[idx])
        return xbf_known_types[idx];

    FIXME( "Unknown XBF builtin type %#04x\n", tid );
    return L"Windows.UI.Xaml.Controls.ContentControl";
}

/* Set a custom XAML property (e.g. CalculatorButton.ButtonId = "Zero") via IXamlMetadataProvider */

void uwp_invoke_button( struct uwp_element *btn );

static BOOL uwp_btn_label_matches_key( const WCHAR *raw, const WCHAR *disp, const WCHAR *text )
{
    if (raw && raw[0] && !lstrcmpiW( raw, text )) return TRUE;
    if (disp && disp[0] && !lstrcmpiW( disp, text )) return TRUE;
    if (text && text[0] && !text[1])
    {
        WCHAR ch = text[0];
        const WCHAR *s = (raw && raw[0]) ? raw : disp;
        if (s && s[0] && !s[1])
        {
            WCHAR g = s[0];
            if (ch == L'*' && (g == 0x00d7 || g == 0xe947)) return TRUE;
            if (ch == L'/' && (g == 0x00f7 || g == 0xe94a)) return TRUE;
            if (ch == L'+' && g == 0xe948) return TRUE;
            if (ch == L'-' && g == 0xe949) return TRUE;
            if (ch == L'=' && g == 0xe94e) return TRUE;
            if (ch == L'\b' && (g == 0x232b || g == 0xe94f)) return TRUE;
        }
    }
    return FALSE;
}

struct uwp_element *uwp_find_button_by_text( struct uwp_element *el, const WCHAR *text )
{
    if (!el || el->visibility != 0 || !el->is_enabled) return NULL;

    if (el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        int k;
        for (k = (int)children->count - 1; k >= 0; k--)
        {
            struct uwp_element *hit = uwp_find_button_by_text( uwp_elem_from_any( children->items[k] ), text );
            if (hit) return hit;
        }
    }
    if (el->content)
    {
        struct uwp_element *hit = uwp_find_button_by_text( uwp_elem_from_any( el->content ), text );
        if (hit) return hit;
    }
    if (el->kind == UWP_KIND_BUTTON || el->kind == UWP_KIND_TOGGLE_BUTTON)
    {
        WCHAR tmp[64];
        const WCHAR *disp = uwp_has_text( el ) ? uwp_format_display_label( el, tmp, ARRAY_SIZE(tmp) ) : L"";
        if (uwp_btn_label_matches_key( uwp_elem_text( el ), disp, text ))
            return el;
        if (el->content)
        {
            struct uwp_element *ce = uwp_elem_from_any( el->content );
            if (ce && uwp_has_text( ce ))
            {
                const WCHAR *cdisp = uwp_format_display_label( ce, tmp, ARRAY_SIZE(tmp) );
                if (uwp_btn_label_matches_key( uwp_elem_text( ce ), cdisp, text ))
                    return el;
            }
        }
    }
    return NULL;
}

void uwp_fire_asb_recursive( struct uwp_element *el, const WCHAR *text, BOOL is_submit )
{
    if (!el) return;
    if (text && el->text != text && uwp_is_text_input( el ))
        uwp_elem_set_text( el, text );
    if (is_submit)
        uwp_asb_fire_query_submitted( el );
    else
        uwp_asb_fire_text_changed( el );
    if (el->content)
        uwp_fire_asb_recursive( uwp_elem_from_any( el->content ), text, is_submit );
    if (el->children_coll)
    {
        struct uwp_vec_view *children = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < children->count; k++)
            uwp_fire_asb_recursive( uwp_elem_from_any( children->items[k] ), text, is_submit );
    }
}


BOOL uwp_elem_is_descendant( struct uwp_element *ancestor, struct uwp_element *node )
{
    struct uwp_element *cur = node;
    int depth = 0;
    if (!ancestor || !node) return FALSE;
    while (cur && depth < 64)
    {
        if (cur == ancestor || cur->owner_component == ancestor) return TRUE;
        cur = cur->parent;
        depth++;
    }
    return FALSE;
}

struct uwp_element *g_pressed_btn = NULL;
struct uwp_element *g_pressed_tabview = NULL;
BOOL uwp_fire_element_pointer( struct uwp_element *target, enum xaml_pointer_event_kind kind,
                                      const struct xaml_pointer_info *info, BOOL bubble );

/* ============================================================================
 * 7c. Non-Blocking WinUI MenuFlyout / MenuBarItem Popup Window
 * ============================================================================ */



/* Hidden tail wrapper for struct uwp_dp_changed_args (shared header layout). */
struct uwp_dp_args_wrap
{
    struct uwp_dp_changed_args args;
    struct winrt_obj core;
};
static struct winrt_obj *dp_args_core( struct uwp_dp_changed_args *a )
{
    return &CONTAINING_RECORD( a, struct uwp_dp_args_wrap, args )->core;
}
static void WINAPI dp_args_destroy( struct winrt_obj *obj )
{
    struct uwp_dp_args_wrap *w = CONTAINING_RECORD( obj, struct uwp_dp_args_wrap, core );
    struct uwp_dp_changed_args *a = &w->args;
    if ((ULONG_PTR)a->dp >= 0x10000) IUnknown_Release( (IUnknown *)a->dp );
    if (a->old_val) IInspectable_Release( a->old_val );
    if (a->new_val) IInspectable_Release( a->new_val );
    free( w );
}
static const struct winrt_flat_face_entry dp_args_faces[] =
{
    { &IID_IDependencyPropertyChangedEventArgs_UWP, offsetof( struct uwp_dp_changed_args, vtbl ) },
    { &IID_IRoutedEventArgs_Clone_UWP, offsetof( struct uwp_dp_changed_args, vtbl ) },
};
static const struct winrt_type dp_args_type =
{
    "Windows.UI.Xaml.DependencyPropertyChangedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, dp_args_destroy,
    uwp_page_args_reject_iids, ARRAY_SIZE( uwp_page_args_reject_iids ),
    dp_args_faces, ARRAY_SIZE( dp_args_faces ),
};

HRESULT WINAPI dp_args_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_dp_changed_args *a = CONTAINING_RECORD( iface, struct uwp_dp_changed_args, vtbl );
    return winrt_obj_qi( dp_args_core( a ), iface, iid, out );
}
ULONG WINAPI dp_args_AddRef( void *iface )
{
    struct uwp_dp_changed_args *a = CONTAINING_RECORD( iface, struct uwp_dp_changed_args, vtbl );
    return winrt_obj_addref( dp_args_core( a ) );
}
ULONG WINAPI dp_args_Release( void *iface )
{
    struct uwp_dp_changed_args *a = CONTAINING_RECORD( iface, struct uwp_dp_changed_args, vtbl );
    return winrt_obj_release( dp_args_core( a ) );
}
HRESULT WINAPI dp_args_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
HRESULT WINAPI dp_args_GetRuntimeClassName( void *iface, HSTRING *name )
{
    const WCHAR *cls = L"Windows.UI.Xaml.DependencyPropertyChangedEventArgs";
    return WindowsCreateString( cls, wcslen(cls), name );
}
HRESULT WINAPI dp_args_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
HRESULT WINAPI dp_args_get_Property( void *iface, void **out )
{
    struct uwp_dp_changed_args *a = iface;
    if (!out) return E_POINTER;
    *out = a->dp;
    if (*out) IUnknown_AddRef( (IUnknown *)*out );
    return S_OK;
}
HRESULT WINAPI dp_args_get_OldValue( void *iface, IInspectable **out )
{
    struct uwp_dp_changed_args *a = iface;
    if (!out) return E_POINTER;
    *out = a->old_val;
    if (*out) IInspectable_AddRef( *out );
    return S_OK;
}
HRESULT WINAPI dp_args_get_NewValue( void *iface, IInspectable **out )
{
    struct uwp_dp_changed_args *a = iface;
    if (!out) return E_POINTER;
    *out = a->new_val;
    if (*out) IInspectable_AddRef( *out );
    return S_OK;
}

struct uwp_dp_changed_args *uwp_dp_changed_args_create( void )
{
    struct uwp_dp_args_wrap *w = calloc( 1, sizeof(*w) );
    if (!w) return NULL;
    w->args.vtbl = dp_changed_args_vtbl;
    w->args.ref = 1;
    winrt_obj_init_flat_refs( &w->core, &dp_args_type, (void *)&w->args.vtbl, 1 );
    return &w->args;
}

static struct uwp_dp_args_wrap g_dp_routed_args_fallback;

void controls_page_objects_init( void )
{
    g_dp_routed_args_fallback.args.vtbl = dp_changed_args_vtbl;
    g_dp_routed_args_fallback.args.ref = 0x100000;
    winrt_obj_init_flat_refs( &g_dp_routed_args_fallback.core, &dp_args_type,
                              (void *)&g_dp_routed_args_fallback.args.vtbl, 0x100000 );
}

void *uwp_dp_routed_args_fallback( void )
{
    return (void *)&g_dp_routed_args_fallback.args;
}

/* Test hook (Phase B2b): allocate one of the migrated page/nav argument
 * objects and return its canonical slot-0 face with refs 1.  kind 10 =
 * EffectiveViewportChangedEventArgs, 11 = NavigationEventArgs
 * (owned1=content, owned2=parameter, owned3=transition_info), 12 =
 * PageStackEntry (same ownership), 13 = NavigationEventArgs with
 * owned3 as uri, 14 = DependencyPropertyChangedEventArgs
 * (owned1=old_val, owned2=new_val), 15 = routed fallback static dp args. */
void * WINAPI uwp_test_page_args( long kind, void *owned1, void *owned2, void *owned3 )
{
    switch (kind)
    {
    case 10:
    {
        struct uwp_evc_args *a = calloc( 1, sizeof(*a) );
        if (!a) return NULL;
        a->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_evc_args_vtbl;
        winrt_obj_init_flat_refs( &a->core, &uwp_evc_args_type, &a->IInspectable_iface, 1 );
        a->x = 1.0f; a->y = 2.0f; a->w = 3.0f; a->h = 4.0f;
        return &a->IInspectable_iface;
    }
    case 11:
    {
        struct uwp_nav_event_args *a = uwp_nav_event_args_create( (IInspectable *)owned1,
                                                                   (IInspectable *)owned2, NULL,
                                                                   (IInspectable *)owned3 );
        return a ? &a->INavigationEventArgs_iface : NULL;
    }
    case 12:
    {
        struct uwp_nav_event_args *a = uwp_page_stack_entry_create( (IInspectable *)owned1,
                                                                     (IInspectable *)owned2, NULL,
                                                                     (IInspectable *)owned3 );
        return a ? &a->INavigationEventArgs_iface : NULL;
    }
    case 13:
    {
        struct uwp_nav_event_args *a = uwp_nav_event_args_create( NULL, NULL, NULL, NULL );
        if (!a) return NULL;
        if (owned3)
        {
            a->uri = (IInspectable *)owned3;
            IInspectable_AddRef( a->uri );
        }
        return &a->INavigationEventArgs_iface;
    }
    case 14:
    {
        struct uwp_dp_changed_args *a = uwp_dp_changed_args_create();
        if (!a) return NULL;
        if (owned1)
        {
            a->old_val = (IInspectable *)owned1;
            IInspectable_AddRef( a->old_val );
        }
        if (owned2)
        {
            a->new_val = (IInspectable *)owned2;
            IInspectable_AddRef( a->new_val );
        }
        return (void *)&a->vtbl;
    }
    case 15:
        return uwp_dp_routed_args_fallback();
    default:
        return NULL;
    }
}
