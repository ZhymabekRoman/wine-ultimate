/* WinRT Windows.UI.Xaml DependencyObject2, UIElement, FrameworkElement & Control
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
#include <math.h>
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

/* IDependencyPropertyChangedEventArgs implementation (slots 6=NewValue, 7=OldValue, 8=Property) */

HRESULT WINAPI uwp_do2_RegisterPropertyChangedCallback( void *iface, void *dp, void *cb, INT64 *token )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (token) *token = 1;
    if (!impl || !cb) return S_OK;
    AcquireSRWLockExclusive( &impl->dp_lock );
    if (xaml_vec_grow( (void **)&impl->dp_cbs, &impl->dp_cb_cap, impl->dp_cb_cnt + 1, sizeof(*impl->dp_cbs), 16 ))
    {
        int idx = impl->dp_cb_cnt++;
        INT64 tok = ++impl->dp_cb_next_token;
        impl->dp_cbs[idx].dp = dp;
        impl->dp_cbs[idx].callback = (IInspectable *)cb;
        impl->dp_cbs[idx].token = tok;
        if ((ULONG_PTR)dp >= 0x10000) IUnknown_AddRef( (IUnknown *)dp );
        IUnknown_AddRef( (IUnknown *)cb );
        if (token) *token = tok;
    }
    ReleaseSRWLockExclusive( &impl->dp_lock );
    return S_OK;
}

HRESULT WINAPI uwp_do2_UnregisterPropertyChangedCallback( void *iface, void *dp, INT64 token )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    IInspectable *old_cb = NULL;
    void *old_dp = NULL;
    int i;
    if (!impl) return S_OK;
    AcquireSRWLockExclusive( &impl->dp_lock );
    for (i = 0; i < impl->dp_cb_cnt; i++)
    {
        if (impl->dp_cbs[i].dp == dp && impl->dp_cbs[i].token == token)
        {
            old_cb = impl->dp_cbs[i].callback;
            old_dp = impl->dp_cbs[i].dp;
            impl->dp_cbs[i] = impl->dp_cbs[--impl->dp_cb_cnt];
            break;
        }
    }
    ReleaseSRWLockExclusive( &impl->dp_lock );
    if (old_cb) IUnknown_Release( (IUnknown *)old_cb );
    if ((ULONG_PTR)old_dp >= 0x10000) IUnknown_Release( (IUnknown *)old_dp );
    return S_OK;
}

/* --- IUIElement (slots 6=get_DesiredSize, 21=get_Visibility, 22=put_Visibility, 23=get_RenderSize, ...) --- */
HRESULT WINAPI uwp_ui_get_DesiredSize( void *iface, Size *sz )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (sz)
    {
        if (impl && impl->kind == UWP_KIND_TEXT_BLOCK && uwp_has_text( impl ))
        {
            double fs = (impl->font_size > 0.0) ? impl->font_size : 14.0;
            size_t len = wcslen( uwp_elem_text( impl ) );
            sz->Width = (FLOAT)max( 4.0, (double)len * fs * 0.58 + 8.0 );
            sz->Height = (FLOAT)max( 12.0, fs * 1.35 );
        }
        else
        {
            sz->Width = (impl && impl->actual_w > 0) ? (FLOAT)impl->actual_w : 100.0f;
            sz->Height = (impl && impl->actual_h > 0) ? (FLOAT)impl->actual_h : 40.0f;
        }
    }
    return S_OK;
}

HRESULT WINAPI uwp_ui_get_Visibility( void *iface, int *vis )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (vis) *vis = impl ? impl->visibility : 0;
    return S_OK;
}

HRESULT WINAPI uwp_ui_put_Visibility( void *iface, int vis )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl)
        TRACE( "uwp_ui_put_Visibility %s (%s) %d -> %d\n",
               debugstr_w(impl->class_name), debugstr_w(impl->name), impl->visibility, vis );
    if (impl && impl->visibility != vis)
    {
        impl->visibility = vis;
        if (vis == 0 && impl->media && impl->media->video_wake_event)
            SetEvent( impl->media->video_wake_event );
        if (impl->templated_parent)
            uwp_sync_all_template_presenters( impl->templated_parent );
        g_layout_dirty = TRUE;
        uwp_invalidate_window();
    }
    return S_OK;
}

HRESULT WINAPI uwp_ui_get_RenderSize( void *iface, Size *sz )
{
    return uwp_ui_get_DesiredSize( iface, sz );
}

HRESULT WINAPI uwp_ui_event_add( void *iface, void *handler, EventRegistrationToken *tok )
{
    if (tok) tok->value = 1;
    return S_OK;
}

HRESULT WINAPI uwp_ui_event_remove( void *iface, EventRegistrationToken tok )
{
    return S_OK;
}

HRESULT WINAPI uwp_ui_get_IsHitTestVisible( void *iface, boolean *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = (impl && impl->is_hit_test_visible) ? TRUE : FALSE;
    return S_OK;
}
HRESULT WINAPI uwp_ui_put_IsHitTestVisible( void *iface, boolean val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) impl->is_hit_test_visible = val ? TRUE : FALSE;
    return S_OK;
}

static const WCHAR *uwp_elem_name_w( struct uwp_element *el ) { return el ? el->name : L"?"; }

#define UWP_UI_PTR_EVENT_IMPL( linkage, name, field ) \
linkage HRESULT WINAPI uwp_ui_add_##name( void *iface, void *handler, EventRegistrationToken *tok ) \
{ \
    struct uwp_element *impl = uwp_elem_from_any( iface ); \
    struct uwp_event_bag *ev; \
    if (!impl) { if (tok) tok->value = 0; return E_INVALIDARG; } \
    ev = uwp_elem_ensure_events( impl ); \
    if (!ev) { if (tok) tok->value = 0; return E_OUTOFMEMORY; } \
    TRACE( "add_" #name " on %s (%s) handler=%p\n", debugstr_w( impl->class_name ), debugstr_w( uwp_elem_name_w( impl ) ), handler ); \
    return xaml_event_registry_add( &ev->field, handler, tok ); \
} \
linkage HRESULT WINAPI uwp_ui_remove_##name( void *iface, EventRegistrationToken tok ) \
{ \
    struct uwp_element *impl = uwp_elem_from_any( iface ); \
    if (!impl) return E_INVALIDARG; \
    if (!impl->events) return S_OK; \
    return xaml_event_registry_remove( &impl->events->field, tok ); \
}

#define UWP_UI_PTR_EVENT( name, field ) UWP_UI_PTR_EVENT_IMPL( , name, field )
#define UWP_UI_PTR_EVENT_STATIC( name, field ) UWP_UI_PTR_EVENT_IMPL( static, name, field )

UWP_UI_PTR_EVENT( PointerPressed, ptr_pressed_reg )
UWP_UI_PTR_EVENT( PointerMoved, ptr_moved_reg )
UWP_UI_PTR_EVENT( PointerReleased, ptr_released_reg )
UWP_UI_PTR_EVENT( PointerEntered, ptr_entered_reg )
UWP_UI_PTR_EVENT( PointerExited, ptr_exited_reg )
UWP_UI_PTR_EVENT( PointerCaptureLost, ptr_capture_lost_reg )
UWP_UI_PTR_EVENT( Tapped, tapped_reg )
UWP_UI_PTR_EVENT( PointerCanceled, ptr_canceled_reg )
UWP_UI_PTR_EVENT( PointerWheelChanged, ptr_wheel_reg )
UWP_UI_PTR_EVENT( SelectionChanged, nav_sel_changed_reg )
UWP_UI_PTR_EVENT( ItemInvoked, nav_item_invoked_reg )

/* INavigationViewSelectionChangedEventArgs / INavigationViewItemInvokedEventArgs
 * projected face (singleton, like g_sel_changed_args).  ABI after the 6
 * IInspectable slots: 6 = get_SelectedItem / get_InvokedItem, 7 = get_IsSelected
 * / get_IsSettingsInvoked, 8 = get_IsSettingsSelected, 9 = get_SelectedItemOverride.
 * The item slots serve the value in g_nav_args_item set by uwp_nav_fire(). */
HRESULT WINAPI uwp_nav_args_QI( void *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    *out = iface;
    IUnknown_AddRef( (IUnknown *)*out );
    return S_OK;
}
HRESULT WINAPI uwp_ui_CapturePointer( void *iface, void *pointer, boolean *ret )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) g_captured_elem = impl;
    if (ret) *ret = impl != NULL;
    return S_OK;
}
HRESULT WINAPI uwp_ui_ReleasePointerCapture( void *iface, void *pointer )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl && g_captured_elem == impl) g_captured_elem = NULL;
    return S_OK;
}
HRESULT WINAPI uwp_ui_ReleasePointerCaptures( void *iface )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl && g_captured_elem == impl) g_captured_elem = NULL;
    return S_OK;
}

/* --- IFrameworkElement --- */
HRESULT WINAPI uwp_fe_get_Resources( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl) return S_OK;
    if (!impl->resources_rd)
        xaml_resource_dictionary_create_for_uwp( (void **)&impl->resources_rd );
    if (impl->resources_rd && !impl->rd_bucket)
    {
        impl->rd_bucket = get_rd_bucket( impl->resources_rd, TRUE );
        if (impl->rd_bucket) impl->rd_bucket->owner_el = impl;
    }
    *out = impl->resources_rd;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

HRESULT WINAPI uwp_fe_put_Resources( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    if (impl->resources_rd) IInspectable_Release( impl->resources_rd );
    impl->resources_rd = (IInspectable *)val;
    impl->rd_bucket = NULL;
    if (impl->resources_rd)
    {
        IInspectable_AddRef( impl->resources_rd );
        impl->rd_bucket = get_rd_bucket( impl->resources_rd, TRUE );
        if (impl->rd_bucket) impl->rd_bucket->owner_el = impl;
    }
    return S_OK;
}

HRESULT WINAPI uwp_fe_get_Tag( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->tag : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    TRACE( "uwp_fe_get_Tag on %s (%s) -> %p\n",
           impl ? debugstr_w(impl->class_name) : "?", impl ? debugstr_w(impl->name) : "", *out );
    return S_OK;
}

HRESULT WINAPI uwp_fe_put_Tag( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    TRACE( "uwp_fe_put_Tag on %s (%s) -> %p\n",
           debugstr_w(impl->class_name), debugstr_w(impl->name), val );
    if (impl->tag) IInspectable_Release( impl->tag );
    impl->tag = (IInspectable *)val;
    if (impl->tag) IInspectable_AddRef( impl->tag );
    uwp_sync_all_template_presenters( impl );
    return S_OK;
}

HRESULT WINAPI uwp_fe_get_Style( void *iface, IInspectable **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = (impl && impl->style_anim) ? impl->style_anim->style_obj : NULL;
    if (*out) IInspectable_AddRef( *out );
    return S_OK;
}

static void uwp_apply_runtime_style_setters( struct uwp_element *target_el, const struct uwp_style_setter *setters, int cnt )
{
    void *app_outer = uwp_get_app_outer();
    IInspectable *target = target_el->outer ? target_el->outer : &target_el->IInspectable_iface;
    int i;
    for (i = 0; i < cnt; i++)
    {
        const struct uwp_style_setter *st = &setters[i];
        WARN( "  setter[%d] pid=%#x prop=%s owner=%s res=%d vt=%d str=%s\n",
              i, st->pid, debugstr_w(st->prop_name), debugstr_w(st->owner_cls), st->is_res_ref, st->vt, debugstr_w(st->str) );
        if (st->pid & 0x8000)
        {
            xbf_apply_property( NULL, target_el, NULL, st->pid, st->vt, st->num, st->str, st->vec4, st->is_res_ref );
            continue;
        }
        if (!st->prop_name[0] || !st->owner_cls[0]) continue;
        if (uwp_wstr_prefix_equal( st->owner_cls, L"Windows.UI.Xaml.", 16 ))
        {
            xbf_apply_property( NULL, target_el, NULL, st->pid, st->vt, st->num, st->str, st->vec4, st->is_res_ref );
            continue;
        }
        if (!app_outer) continue;
        if (st->is_res_ref && st->str[0])
        {
            struct uwp_rd_entry *re = NULL;
            struct uwp_rd_bucket *found_b = NULL;
            if (uwp_rd_find_entry( NULL, target_el, st->str, 0, &re, &found_b ) && re)
            {
                if (re->kind == UWP_RD_DOUBLE)
                {
                    WCHAR nbuf[64];
                    swprintf( nbuf, ARRAY_SIZE(nbuf), L"%g", re->dval );
                    uwp_set_custom_xaml_member( app_outer, st->owner_cls, st->prop_name, target, nbuf );
                }
                else
                {
                    IInspectable *res_val = uwp_rd_materialize_entry( found_b, re );
                    WARN( "apply_style_setter %s.%s <- res %s (val=%p)\n",
                          debugstr_w(st->owner_cls), debugstr_w(st->prop_name), debugstr_w(st->str), res_val );
                    if (res_val)
                        uwp_set_custom_xaml_member_obj( app_outer, st->owner_cls, st->prop_name, target, res_val );
                }
            }
        }
        else if (st->vt == 0x01 || st->vt == 0x02)
        {
            uwp_set_custom_xaml_member( app_outer, st->owner_cls, st->prop_name, target,
                                        (st->vt == 0x02) ? L"True" : L"False" );
        }
        else if (st->str[0])
        {
            uwp_set_custom_xaml_member( app_outer, st->owner_cls, st->prop_name, target, st->str );
        }
    }
}

static void uwp_apply_runtime_style_by_name( struct uwp_element *target_el, const WCHAR *key, int depth )
{
    struct uwp_rd_entry *se = NULL;
    struct uwp_rd_bucket *sb = NULL;
    if (!target_el || !key || !key[0] || depth > 8) return;
    if (uwp_style_is_accent_name( key ))
        target_el->is_accent_style = TRUE;
    if (uwp_rd_find_entry( NULL, target_el, key, 0, &se, &sb ) && se && se->kind == UWP_RD_STYLE)
    {
        if (se->str_val[0])
            uwp_apply_runtime_style_by_name( target_el, se->str_val, depth + 1 );
        if (se->setter_cnt > 0 && se->setters)
            uwp_apply_runtime_style_setters( target_el, se->setters, se->setter_cnt );
    }
}

HRESULT WINAPI uwp_fe_put_Style( void *iface, IInspectable *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_element *st_el;
    struct uwp_style_anim_ext *sa;
    if (!impl) return S_OK;
    if (val) IInspectable_AddRef( val );
    sa = uwp_elem_ensure_style_anim( impl );
    if (sa)
    {
        if (sa->style_obj) IInspectable_Release( sa->style_obj );
        sa->style_obj = val;
    }
    else if (val) IInspectable_Release( val );
    if (val) impl->is_accent_style = FALSE;
    st_el = uwp_elem_from_any( val );
    if (impl->class_flags & UWP_CF_RESP_ITEMS_REPEATER_LIST)
        WARN( "uwp_fe_put_Style on %s (%s) val=%p st_el=%p name=%s based_on=%s cnt=%d\n",
              debugstr_w(impl->class_name), debugstr_w(impl->name), val, st_el,
              st_el ? debugstr_w(st_el->name) : "\"-\"",
              (st_el && st_el->style_anim) ? debugstr_w(st_el->style_anim->style_based_on) : "\"-\"",
              (st_el && st_el->style_anim) ? st_el->style_anim->style_setter_cnt : -1 );
    if (st_el)
    {
        if (st_el->name[0] && uwp_style_is_accent_name( st_el->name ))
            impl->is_accent_style = TRUE;
        if (st_el->style_anim && st_el->style_anim->style_based_on[0])
            uwp_apply_runtime_style_by_name( impl, st_el->style_anim->style_based_on, 0 );
        if (st_el->template_xbf_data && st_el->template_xbf_size)
        {
            impl->template_xbf_data = st_el->template_xbf_data;
            impl->template_xbf_size = st_el->template_xbf_size;
            impl->template_sub_idx = st_el->template_sub_idx;
        }
        if (st_el->style_anim && st_el->style_anim->style_setter_cnt > 0 && st_el->style_anim->style_setters)
            uwp_apply_runtime_style_setters( impl, st_el->style_anim->style_setters, st_el->style_anim->style_setter_cnt );
    }
    uwp_invalidate_window();
    return S_OK;
}

HRESULT WINAPI uwp_fe_get_ActualWidth( void *iface, double *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val)
    {
        if (impl && impl->kind == UWP_KIND_TEXT_BLOCK && uwp_has_text( impl ) &&
            impl->parent && uwp_is_scroll_viewer( impl->parent ))
        {
            double fs = (impl->font_size > 0.0) ? impl->font_size : 14.0;
            *val = max( 4.0, (double)wcslen( uwp_elem_text( impl ) ) * fs * 0.58 + 8.0 );
        }
        else
            *val = (impl && impl->actual_w > 0) ? impl->actual_w : 0.0;
    }
    return S_OK;
}

HRESULT WINAPI uwp_fe_get_ActualHeight( void *iface, double *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = (impl && impl->actual_h > 0) ? impl->actual_h : 0.0;
    return S_OK;
}

HRESULT WINAPI uwp_fe_get_Width( void *iface, double *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = impl ? impl->width : 0.0;
    return S_OK;
}
HRESULT WINAPI uwp_fe_put_Width( void *iface, double val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) { impl->width = val; g_layout_dirty = TRUE; }
    return S_OK;
}
HRESULT WINAPI uwp_fe_get_Height( void *iface, double *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = impl ? impl->height : 0.0;
    return S_OK;
}
HRESULT WINAPI uwp_fe_put_Height( void *iface, double val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) { impl->height = val; g_layout_dirty = TRUE; }
    return S_OK;
}
HRESULT WINAPI uwp_fe_get_MinWidth( void *iface, double *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = impl ? impl->min_width : 0.0;
    return S_OK;
}
HRESULT WINAPI uwp_fe_put_MinWidth( void *iface, double val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) impl->min_width = val;
    return S_OK;
}
HRESULT WINAPI uwp_fe_get_MaxWidth( void *iface, double *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = impl ? impl->max_width : 1e9;
    return S_OK;
}
HRESULT WINAPI uwp_fe_put_MaxWidth( void *iface, double val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) impl->max_width = val;
    return S_OK;
}
HRESULT WINAPI uwp_fe_get_MinHeight( void *iface, double *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = impl ? impl->min_height : 0.0;
    return S_OK;
}
HRESULT WINAPI uwp_fe_put_MinHeight( void *iface, double val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) impl->min_height = val;
    return S_OK;
}
HRESULT WINAPI uwp_fe_get_MaxHeight( void *iface, double *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = impl ? impl->max_height : 1e9;
    return S_OK;
}
HRESULT WINAPI uwp_fe_put_MaxHeight( void *iface, double val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) impl->max_height = val;
    return S_OK;
}


HRESULT WINAPI uwp_fe_get_Margin( void *iface, struct uwp_thickness *t )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (t)
    {
        t->Left = impl ? impl->margin_l : 0;
        t->Top = impl ? impl->margin_t : 0;
        t->Right = impl ? impl->margin_r : 0;
        t->Bottom = impl ? impl->margin_b : 0;
    }
    return S_OK;
}

HRESULT WINAPI uwp_fe_put_Margin( void *iface, struct uwp_thickness *t )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl && t)
    {
        impl->margin_l = t->Left;
        impl->margin_t = t->Top;
        impl->margin_r = t->Right;
        impl->margin_b = t->Bottom;
        g_layout_dirty = TRUE;
    }
    return S_OK;
}

HRESULT WINAPI uwp_fe_get_Name( void *iface, HSTRING *name )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *s = impl ? impl->name : L"";
    return WindowsCreateString( s, wcslen(s), name );
}

HRESULT WINAPI uwp_fe_put_Name( void *iface, HSTRING name )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *s = WindowsGetStringRawBuffer( name, NULL );
    if (impl && s) uwp_elem_set_name( impl, s );
    return S_OK;
}

HRESULT WINAPI uwp_fe_get_Parent( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    WARN( "uwp_fe_get_Parent: iface=%p impl=%p (%s) parent=%p (%s)\n", iface, impl,
          impl ? debugstr_w(impl->class_name) : "?", impl ? impl->parent : NULL,
          (impl && impl->parent) ? debugstr_w(impl->parent->class_name) : "?" );
    if (!out) return E_POINTER;
    *out = NULL;
    if (impl && impl->parent)
    {
        *out = impl->parent->outer ? impl->parent->outer : &impl->parent->IInspectable_iface;
        IInspectable_AddRef( (IInspectable *)*out );
    }
    return S_OK;
}

/* DataContextChangedEventArgs (slot 6 = get_NewValue, slot 7 = get_Handled, slot 8 = put_Handled) */
struct uwp_dc_args_wrap
{
    struct uwp_dc_args args;
    struct winrt_obj core;
};
static const GUID *const dc_args_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static struct winrt_obj *dc_args_core( struct uwp_dc_args *a )
{
    return &CONTAINING_RECORD( a, struct uwp_dc_args_wrap, args )->core;
}
static void WINAPI dc_args_destroy( struct winrt_obj *obj )
{
    struct uwp_dc_args_wrap *w = CONTAINING_RECORD( obj, struct uwp_dc_args_wrap, core );
    struct uwp_dc_args *a = &w->args;
    if (a->new_val) IInspectable_Release( a->new_val );
    free( w );
}
static const struct winrt_flat_face_entry dc_args_faces[] =
{
    { &IID_IDataContextChangedEventArgs_UWP, offsetof( struct uwp_dc_args, vtbl ) },
};
static const struct winrt_type dc_args_type =
{
    "Windows.UI.Xaml.DataContextChangedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, dc_args_destroy,
    dc_args_reject_iids, ARRAY_SIZE( dc_args_reject_iids ),
    dc_args_faces, ARRAY_SIZE( dc_args_faces ),
};
static HRESULT WINAPI dc_args_get_NewValue( void *iface, IInspectable **out )
{
    struct uwp_dc_args *a = iface;
    if (!out) return E_POINTER;
    *out = a->new_val;
    if (*out) IInspectable_AddRef( *out );
    return S_OK;
}
static HRESULT WINAPI dc_args_get_Handled( void *iface, boolean *h )
{
    struct uwp_dc_args *a = iface;
    if (h) *h = a->handled;
    return S_OK;
}
static HRESULT WINAPI dc_args_put_Handled( void *iface, boolean h )
{
    struct uwp_dc_args *a = iface;
    a->handled = h;
    return S_OK;
}
static HRESULT WINAPI dc_args_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_dc_args *a = CONTAINING_RECORD( iface, struct uwp_dc_args, vtbl );
    return winrt_obj_qi( dc_args_core( a ), iface, iid, out );
}
static ULONG WINAPI dc_args_AddRef( void *iface )
{
    struct uwp_dc_args *a = CONTAINING_RECORD( iface, struct uwp_dc_args, vtbl );
    return winrt_obj_addref( dc_args_core( a ) );
}
ULONG WINAPI dc_args_Release( void *iface )
{
    struct uwp_dc_args *a = CONTAINING_RECORD( iface, struct uwp_dc_args, vtbl );
    return winrt_obj_release( dc_args_core( a ) );
}
static HRESULT WINAPI dc_args_GetRuntimeClassName( void *iface, HSTRING *name )
{
    const WCHAR *cls = L"Windows.UI.Xaml.DataContextChangedEventArgs";
    return WindowsCreateString( cls, wcslen(cls), name );
}
const void *dc_args_vtbl[] =
{
    dc_args_QI,
    dc_args_AddRef,
    dc_args_Release,
    dp_args_GetIids,
    dc_args_GetRuntimeClassName,
    dp_args_GetTrustLevel,
    dc_args_get_NewValue,
    dc_args_get_Handled,
    dc_args_put_Handled,
};

struct uwp_dc_args *uwp_dc_args_create( void )
{
    struct uwp_dc_args_wrap *w = calloc( 1, sizeof(*w) );
    if (!w) return NULL;
    w->args.vtbl = dc_args_vtbl;
    w->args.ref = 1;
    winrt_obj_init_flat_refs( &w->core, &dc_args_type, (void *)&w->args.vtbl, 1 );
    return &w->args;
}

void * WINAPI uwp_test_framework_args( long kind, void *owned1 )
{
    switch (kind)
    {
    case 0:
    {
        struct uwp_dc_args *a = uwp_dc_args_create();
        if (!a) return NULL;
        if (owned1)
        {
            a->new_val = (IInspectable *)owned1;
            IInspectable_AddRef( a->new_val );
        }
        return (void *)&a->vtbl;
    }
    default:
        return NULL;
    }
}

HRESULT WINAPI uwp_fe_get_DataContext( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_element *cur = impl;
    if (!out) return E_POINTER;
    *out = NULL;
    while (cur)
    {
        if (cur->data_context)
        {
            *out = cur->data_context;
            IInspectable_AddRef( (IInspectable *)*out );
            TRACE( "uwp_fe_get_DataContext on %s (%s) -> %p (from %s)\n",
                   debugstr_w(impl->class_name), debugstr_w(impl->name), *out, debugstr_w(cur->class_name) );
            return S_OK;
        }
        cur = cur->parent;
    }
    TRACE( "uwp_fe_get_DataContext on %s (%s) -> NULL\n",
           impl ? debugstr_w(impl->class_name) : "?", impl ? debugstr_w(impl->name) : "" );
    return S_OK;
}

HRESULT WINAPI uwp_fe_put_DataContext( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    TRACE( "uwp_fe_put_DataContext on %s (%s) -> %p\n",
           debugstr_w(impl->class_name), debugstr_w(impl->name), val );
    uwp_propagate_data_context( impl, (IInspectable *)val );
    return S_OK;
}

static void uwp_restore_deferred_element( struct uwp_element *scope, struct uwp_element *nel )
{
    IInspectable *raw;
    if (!nel || nel->visibility != 1) return;
    nel->visibility = 0;
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    if (!scope || nel->conn_id <= 0) return;
    raw = nel->outer ? nel->outer : &nel->IInspectable_iface;
    {
        IInspectable *comp = scope->outer ? scope->outer : &scope->IInspectable_iface;
        void *conn = NULL;
        if (SUCCEEDED(IInspectable_QueryInterface( comp, &IID_IComponentConnector_UWP_g, &conn )) && conn)
        {
            const struct abi_component_connector *acc = (const struct abi_component_connector *)conn;
            if (acc->lpVtbl->Connect) acc->lpVtbl->Connect( conn, nel->conn_id, raw );
            IUnknown_Release( (IUnknown *)conn );
        }
        else if (SUCCEEDED(IInspectable_QueryInterface( comp, &IID_IComponentConnector_WinUI, &conn )) && conn)
        {
            const struct abi_component_connector *acc = (const struct abi_component_connector *)conn;
            if (acc->lpVtbl->Connect) acc->lpVtbl->Connect( conn, nel->conn_id, raw );
            IUnknown_Release( (IUnknown *)conn );
        }
    }
    if (scope->binding_connector)
    {
        const struct abi_component_connector *bcc = (const struct abi_component_connector *)scope->binding_connector;
        if (bcc->lpVtbl->Connect) bcc->lpVtbl->Connect( scope->binding_connector, nel->conn_id, raw );
    }
}

void uwp_attach_deferred_root( struct uwp_element *nel, struct uwp_defer_entry *de )
{
    struct uwp_element *created;
    if (!nel || !de || !de->realized) return;
    created = de->created;
    if (!created || created == nel || nel->content) return;
    nel->content = created->outer ? created->outer : &created->IInspectable_iface;
    created->parent = nel;
    if (!created->data_context && nel->data_context)
        uwp_propagate_data_context( created, nel->data_context );
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
}

/* Name interning table: FindName compared every candidate element's name with
 * wcscmp on every lookup (linear scan across the named table and the global
 * element list).  Resolve each element's stored name to a stable id once at
 * assignment; a lookup interns-hash-checks the wanted string and then compares
 * ids, falling back to an inline string compare only for un-interned names.
 * Keyed on the exact (case-sensitive, truncated) stored name string. */
struct uwp_name_intern_entry
{
    struct uwp_name_intern_entry *next;
    ULONGLONG hash;
    WCHAR *name;
    UINT32 id;
};

#define UWP_NAME_INTERN_BUCKETS 256
static SRWLOCK g_name_intern_lock = SRWLOCK_INIT;
static struct uwp_name_intern_entry *g_name_intern_buckets[UWP_NAME_INTERN_BUCKETS];
static UINT32 g_name_intern_next_id = 1;

static inline ULONGLONG uwp_elem_name_hash64( const WCHAR *s )
{
    ULONGLONG h = 14695981039346656037ULL;
    for (; s && *s; s++)
    {
        h ^= (ULONGLONG)(UINT16)*s;
        h *= 1099511628211ULL;
    }
    return h;
}

static UINT32 uwp_name_intern_core( const WCHAR *name, BOOL insert )
{
    ULONGLONG hash;
    unsigned int bucket;
    struct uwp_name_intern_entry *entry, *new_entry;
    WCHAR *copy;
    UINT32 id;

    if (!name || !name[0]) return 0;
    hash = uwp_elem_name_hash64( name );
    bucket = (unsigned int)(hash & (UWP_NAME_INTERN_BUCKETS - 1));
    xaml_dispatch_stats.name_intern_calls++;

    AcquireSRWLockShared( &g_name_intern_lock );
    for (entry = g_name_intern_buckets[bucket]; entry; entry = entry->next)
    {
        if (entry->hash != hash)
        {
            xaml_dispatch_stats.name_intern_hash_skips++;
            continue;
        }
        xaml_dispatch_stats.name_intern_str_eqs++;
        if (uwp_wstr_equal( entry->name, name ))
        {
            xaml_dispatch_stats.name_intern_hits++;
            id = entry->id;
            ReleaseSRWLockShared( &g_name_intern_lock );
            return id;
        }
    }
    ReleaseSRWLockShared( &g_name_intern_lock );
    xaml_dispatch_stats.name_intern_misses++;
    if (!insert) return 0;

    if (!(copy = wcsdup( name ))) return 0;
    if (!(new_entry = malloc( sizeof(*new_entry) )))
    {
        free( copy );
        return 0;
    }
    new_entry->hash = hash;
    new_entry->name = copy;

    AcquireSRWLockExclusive( &g_name_intern_lock );
    for (entry = g_name_intern_buckets[bucket]; entry; entry = entry->next)
    {
        if (entry->hash != hash)
        {
            xaml_dispatch_stats.name_intern_hash_skips++;
            continue;
        }
        xaml_dispatch_stats.name_intern_str_eqs++;
        if (uwp_wstr_equal( entry->name, name ))
            break;
    }
    if (entry)
    {
        /* Another thread interned the name after our shared lookup miss. */
        id = entry->id;
        free( copy );
        free( new_entry );
    }
    else
    {
        id = g_name_intern_next_id++;
        new_entry->id = id;
        new_entry->next = g_name_intern_buckets[bucket];
        g_name_intern_buckets[bucket] = new_entry;
    }
    ReleaseSRWLockExclusive( &g_name_intern_lock );
    return id;
}

UINT64 uwp_name_flags_for( const WCHAR *name )
{
    UINT32 flags = 0;

    if (name && name[0])
    {
        if (uwp_wstr_equal( name, L"SettingsItem" )) flags |= UWP_NF_SETTINGS_ITEM;
        if (uwp_wstr_substr( name, L"SearchBox" )) flags |= UWP_NF_SEARCHBOX;
        if (uwp_wstr_substr( name, L"SuggestBox" )) flags |= UWP_NF_SUGGESTBOX;
        if (uwp_wstr_equal( name, L"TogglePaneButton" )) flags |= UWP_NF_TOGGLE_PANE_BTN;
        if (uwp_wstr_equal( name, L"CloseButton" )) flags |= UWP_NF_CLOSE_BTN;
        if (uwp_wstr_equal( name, L"MenuItemsHost" )) flags |= UWP_NF_MENU_ITEMS_HOST;
        if (uwp_wstr_equal( name, L"FooterMenuItemsHost" )) flags |= UWP_NF_FOOTER_MENU_ITEMS_HOST;
        if (uwp_wstr_substr( name, L"MenuItems" )) flags |= UWP_NF_MENUITEMS_SUB;
        if (uwp_wstr_substr( name, L"FooterMenuItems" )) flags |= UWP_NF_FOOTER_MENUITEMS_SUB;
        if (uwp_wstr_equal( name, L"ContentRoot" )) flags |= UWP_NF_CONTENT_ROOT;
        if (uwp_wstr_equal( name, L"TabRow" )) flags |= UWP_NF_TAB_ROW;
        if (uwp_wstr_equal( name, L"InitialsTextBlock" )) flags |= UWP_NF_INITIALS_TEXT_BLOCK;
        if (uwp_wstr_equal( name, L"RootSplitView" )) flags |= UWP_NF_ROOT_SPLITVIEW;
        if (uwp_wstr_equal( name, L"ContentRootGrid" )) flags |= UWP_NF_CONTENT_ROOT_GRID;
        if (uwp_wstr_equal( name, L"RootGrid" )) flags |= UWP_NF_ROOT_GRID;
        if (uwp_wstr_equal( name, L"DialogSpace" )) flags |= UWP_NF_DIALOG_SPACE;
        if (uwp_wstr_equal( name, L"CommandSpace" )) flags |= UWP_NF_COMMAND_SPACE;
        if (uwp_wstr_equal( name, L"PrimaryButton" )) flags |= UWP_NF_PRIMARY_BUTTON;
        if (uwp_wstr_equal( name, L"SecondaryButton" )) flags |= UWP_NF_SECONDARY_BUTTON;
        if (uwp_wstr_equal( name, L"TabListView" )) flags |= UWP_NF_TAB_LIST_VIEW;
    }
    return flags;
}

void uwp_elem_set_name( struct uwp_element *el, const WCHAR *name )
{
    if (!el) return;
    if (!name) name = L"";
    lstrcpynW( el->name, name, ARRAY_SIZE(el->name) );
    el->name_id = el->name[0] ? uwp_name_intern_core( el->name, TRUE ) : 0;
    el->name_flags = (UINT32)uwp_name_flags_for( el->name );
}

UINT32 uwp_name_lookup_id( const WCHAR *name )
{
    return uwp_name_intern_core( name, FALSE );
}

static inline BOOL uwp_findname_name_match( struct uwp_element *nel,
                                            const WCHAR *want, UINT32 want_id )
{
    if (!nel || !nel->name[0]) return FALSE;
    if (nel->name_id)
    {
        if (!want_id || nel->name_id != want_id)
        {
            xaml_dispatch_stats.find_name_id_skips++;
            return FALSE;
        }
        return TRUE;
    }
    xaml_dispatch_stats.find_name_str_eqs++;
    return uwp_wstr_equal( nel->name, want );
}

HRESULT WINAPI uwp_fe_FindName( void *iface, HSTRING name, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_element *root;
    struct uwp_element *el;
    const WCHAR *want = WindowsGetStringRawBuffer( name, NULL );
    UINT32 want_id;
    int i;

    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl || !want || !want[0]) return S_OK;

    root = impl->owner_component ? impl->owner_component : impl;
    xaml_dispatch_stats.find_name_calls++;
    want_id = uwp_name_intern_core( want, FALSE );
    TRACE( "uwp_fe_FindName(%s) on %s (root=%s)\n",
           debugstr_w(want), debugstr_w(impl->class_name), debugstr_w(root->class_name) );

    /* 1. Check deferred entries on root and impl */
    {
        BOOL is_defer = FALSE;
        struct uwp_element *defer_scope = NULL;
        struct uwp_defer_entry *defer_hit = NULL;
        if (root->defer_entries)
        {
            for (i = 0; i < root->defer_cnt; i++)
            {
                xaml_dispatch_stats.find_name_str_eqs++;
                if (uwp_wstr_equal( root->defer_entries[i].name, want ))
                {
                    is_defer = TRUE;
                    defer_scope = root;
                    defer_hit = &root->defer_entries[i];
                    if (!root->defer_entries[i].realized)
                        uwp_realize_deferred_entry( &root->defer_entries[i] );
                }
            }
        }
        if (impl != root && impl->defer_entries)
        {
            for (i = 0; i < impl->defer_cnt; i++)
            {
                xaml_dispatch_stats.find_name_str_eqs++;
                if (uwp_wstr_equal( impl->defer_entries[i].name, want ))
                {
                    is_defer = TRUE;
                    defer_scope = impl;
                    defer_hit = &impl->defer_entries[i];
                    if (!impl->defer_entries[i].realized)
                        uwp_realize_deferred_entry( &impl->defer_entries[i] );
                }
            }
        }

        /* 2. Search named elements in impl, root, and global list */
        for (i = 0; i < impl->named_cnt; i++)
        {
            struct uwp_element *nel = impl->named_elems[i];
            if (uwp_findname_name_match( nel, want, want_id ))
            {
                if (is_defer)
                {
                    uwp_restore_deferred_element( defer_scope ? defer_scope : impl, nel );
                    uwp_attach_deferred_root( nel, defer_hit );
                }
                xaml_dispatch_stats.find_name_matches++;
                *out = nel->outer ? nel->outer : &nel->IInspectable_iface;
                IInspectable_AddRef( (IInspectable *)*out );
                return S_OK;
            }
        }
        if (root != impl)
        {
            for (i = 0; i < root->named_cnt; i++)
            {
                struct uwp_element *nel = root->named_elems[i];
                if (uwp_findname_name_match( nel, want, want_id ))
                {
                    if (is_defer)
                    {
                        uwp_restore_deferred_element( defer_scope ? defer_scope : root, nel );
                        uwp_attach_deferred_root( nel, defer_hit );
                    }
                    xaml_dispatch_stats.find_name_matches++;
                    *out = nel->outer ? nel->outer : &nel->IInspectable_iface;
                    IInspectable_AddRef( (IInspectable *)*out );
                    return S_OK;
                }
            }
        }
    }
    AcquireSRWLockExclusive( &g_all_uwp_elems_lock );
    for (el = g_all_uwp_elems_head; el; el = el->next_reg)
    {
        if (uwp_findname_name_match( el, want, want_id ) &&
            (!el->owner_component || el->owner_component == root || el->owner_component == impl))
        {
            xaml_dispatch_stats.find_name_matches++;
            *out = el->outer ? el->outer : &el->IInspectable_iface;
            break;
        }
    }
    ReleaseSRWLockExclusive( &g_all_uwp_elems_lock );
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

/* Test hooks for the name intern table and FindName scan counters. */
UINT32 uwp_test_name_intern_id( const WCHAR *name )
{
    return uwp_name_intern_core( name, TRUE );
}

void uwp_test_name_intern_stats( UINT64 *out )
{
    if (!out) return;
    out[0] = xaml_dispatch_stats.name_intern_calls;
    out[1] = xaml_dispatch_stats.name_intern_hits;
    out[2] = xaml_dispatch_stats.name_intern_misses;
    out[3] = xaml_dispatch_stats.name_intern_hash_skips;
    out[4] = xaml_dispatch_stats.name_intern_str_eqs;
    out[5] = xaml_dispatch_stats.find_name_calls;
    out[6] = xaml_dispatch_stats.find_name_id_skips;
    out[7] = xaml_dispatch_stats.find_name_str_eqs;
    out[8] = xaml_dispatch_stats.find_name_matches;
}

void uwp_test_name_intern_reset( void )
{
    struct uwp_name_intern_entry *entry, *next;
    struct uwp_element *el;
    unsigned int i;

    AcquireSRWLockExclusive( &g_name_intern_lock );
    for (i = 0; i < UWP_NAME_INTERN_BUCKETS; i++)
    {
        for (entry = g_name_intern_buckets[i]; entry; entry = next)
        {
            next = entry->next;
            free( entry->name );
            free( entry );
        }
        g_name_intern_buckets[i] = NULL;
    }
    g_name_intern_next_id = 1;
    xaml_dispatch_stats.name_intern_calls = 0;
    xaml_dispatch_stats.name_intern_hits = 0;
    xaml_dispatch_stats.name_intern_misses = 0;
    xaml_dispatch_stats.name_intern_hash_skips = 0;
    xaml_dispatch_stats.name_intern_str_eqs = 0;
    xaml_dispatch_stats.find_name_calls = 0;
    xaml_dispatch_stats.find_name_id_skips = 0;
    xaml_dispatch_stats.find_name_str_eqs = 0;
    xaml_dispatch_stats.find_name_matches = 0;
    ReleaseSRWLockExclusive( &g_name_intern_lock );

    AcquireSRWLockExclusive( &g_all_uwp_elems_lock );
    for (el = g_all_uwp_elems_head; el; el = el->next_reg) el->name_id = 0;
    ReleaseSRWLockExclusive( &g_all_uwp_elems_lock );
}

BOOL uwp_test_findname_eval( void *raw, const WCHAR *want, void **out )
{
    struct uwp_element *el = uwp_elem_from_any( raw );
    HSTRING h;
    HRESULT hr;

    if (!el || !want || !out) return FALSE;
    *out = NULL;
    if (FAILED(WindowsCreateString( want, (UINT32)wcslen( want ), &h ))) return FALSE;
    hr = uwp_fe_FindName( &el->IFrameworkElement_iface, h, out );
    WindowsDeleteString( h );
    return SUCCEEDED(hr) && *out != NULL;
}

BOOL uwp_test_elem_name_flags( void *raw, UINT64 *out )
{
    struct uwp_element *el = uwp_elem_from_any( raw );

    if (!el || !out) return FALSE;
    out[0] = el->name_id;
    out[1] = el->name_flags;
    return TRUE;
}

BOOL uwp_test_elem_set_name_raw( void *raw, const WCHAR *name )
{
    struct uwp_element *el = uwp_elem_from_any( raw );

    if (!el || !name) return FALSE;
    uwp_elem_set_name( el, name );
    return TRUE;
}

BOOL uwp_test_elem_predicates( void *raw, UINT64 *out )
{
    struct uwp_element *el = uwp_elem_from_any( raw );

    if (!el || !out) return FALSE;
    out[0] = uwp_is_two_pane_view( el ) ? 1 : 0;
    out[1] = uwp_is_text_input( el ) ? 1 : 0;
    out[2] = uwp_is_animated_icon( el ) ? 1 : 0;
    out[3] = uwp_is_nav_settings_item( el ) ? 1 : 0;
    out[4] = (el->class_flags & UWP_CF_TABVIEW) ? 1 : 0;
    out[5] = el->name_flags;
    return TRUE;
}

BOOL uwp_test_setup_named_child( void *owner_raw, void *child_raw, const WCHAR *name )
{
    struct uwp_element *owner = uwp_elem_from_any( owner_raw );
    struct uwp_element *child = uwp_elem_from_any( child_raw );

    if (!owner || !child || !name || !name[0]) return FALSE;
    uwp_elem_set_name( child, name );
    child->parent = owner;
    uwp_element_add_named( owner, child );
    return TRUE;
}

HRESULT WINAPI uwp_fe_add_Loaded( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (tok) tok->value = 0;
    if (!impl || !handler) return S_OK;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    TRACE( "add_Loaded on %s (%s) handler=%p\n", debugstr_w( impl->class_name ), debugstr_w( impl->name ), handler );
    return xaml_event_registry_add( &ev->loaded_reg, handler, tok );
}

HRESULT WINAPI uwp_fe_remove_Loaded( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->loaded_reg, tok );
}

HRESULT WINAPI uwp_fe_add_SizeChanged( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (tok) tok->value = 0;
    if (!impl || !handler) return S_OK;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    TRACE( "add_SizeChanged on %s (%s) handler=%p\n", debugstr_w( impl->class_name ), debugstr_w( impl->name ), handler );
    return xaml_event_registry_add( &ev->size_changed_reg, handler, tok );
}

HRESULT WINAPI uwp_fe_remove_SizeChanged( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->size_changed_reg, tok );
}

HRESULT WINAPI uwp_fe_add_LayoutUpdated( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (tok) tok->value = 0;
    if (!impl || !handler) return S_OK;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    TRACE( "add_LayoutUpdated on %s (%s) handler=%p\n", debugstr_w( impl->class_name ), debugstr_w( impl->name ), handler );
    return xaml_event_registry_add( &ev->layout_updated_reg, handler, tok );
}

HRESULT WINAPI uwp_fe_remove_LayoutUpdated( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    TRACE( "remove_LayoutUpdated on %s tok=%I64d\n", impl ? debugstr_w( impl->class_name ) : "?", tok.value );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->layout_updated_reg, tok );
}

HRESULT WINAPI uwp_fe_remove_Unloaded( void *iface, EventRegistrationToken tok )
{
    return S_OK;
}

HRESULT WINAPI uwp_fe3_add_DataContextChanged( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    HRESULT hr;
    if (tok) tok->value = 0;
    if (!impl || !handler) return S_OK;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    hr = xaml_event_registry_add( &ev->dc_reg, handler, tok );
    if (SUCCEEDED(hr))
    {
        /* If DataContext is already available, fire immediately */
        void *cur_dc = NULL;
        uwp_fe_get_DataContext( iface, &cur_dc );
        if (cur_dc)
        {
            struct uwp_dc_args *args = uwp_dc_args_create();
            if (args)
            {
                IInspectable *sender = impl->outer ? impl->outer : &impl->IInspectable_iface;
                struct xaml_event_handler *h = (struct xaml_event_handler *)handler;
                args->new_val = (IInspectable *)cur_dc;
                __TRY
                {
                    h->lpVtbl->Invoke( h, sender, args );
                }
                __EXCEPT_ALL
                {
                    WARN( "uwp_fe3_add_DataContextChanged Invoke threw\n" );
                }
                __ENDTRY;
                dc_args_Release( args );
            }
            else IInspectable_Release( (IInspectable *)cur_dc );
        }
    }
    return hr;
}

HRESULT WINAPI uwp_fe3_remove_DataContextChanged( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->dc_reg, tok );
}

HRESULT WINAPI uwp_fe3_add_Loading( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (tok) tok->value = 0;
    if (!impl || !handler) return S_OK;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->loading_reg, handler, tok );
}

HRESULT WINAPI uwp_fe3_remove_Loading( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->loading_reg, tok );
}

/* --- IFrameworkElement2 RequestedTheme, IControl & IControlProtected --- */
HRESULT WINAPI uwp_fe2_get_RequestedTheme( void *iface, int *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = impl ? impl->requested_theme : 0;
    return S_OK;
}
HRESULT WINAPI uwp_fe2_put_RequestedTheme( void *iface, int val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    TRACE( "IFrameworkElement2::put_RequestedTheme on %s (%s) %d -> %d\n",
           impl ? debugstr_w(impl->class_name) : "(null)",
           impl ? debugstr_w(impl->name) : "",
           impl ? impl->requested_theme : -1, val );
    if (impl && impl->requested_theme != val)
    {
        impl->requested_theme = val;
        uwp_refresh_theme_tree( impl );
        g_layout_dirty = TRUE;
        uwp_invalidate_window();
    }
    return S_OK;
}
HRESULT WINAPI uwp_ctrl_get_FontFamily( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    HRESULT hr;
    if (!out) return E_POINTER;
    *out = NULL;
    hr = uwp_element_create( L"Windows.UI.Xaml.Media.FontFamily", NULL, NULL, out );
    if (SUCCEEDED(hr) && *out)
    {
        struct uwp_element *ff = uwp_elem_from_any( *out );
        if (ff)
        {
            const WCHAR *src_ff = uwp_elem_font_family( impl );
            uwp_elem_set_font_family( ff, src_ff[0] ? src_ff : L"Segoe UI" );
        }
    }
    return hr;
}
HRESULT WINAPI uwp_ctrl_put_FontFamily( void *iface, IInspectable *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    WCHAR raw[128] = {0}, face[64] = {0};
    if (!impl) return S_OK;
    if (val)
    {
        struct uwp_element *ff = uwp_elem_from_any( val );
        const WCHAR *ff_str = uwp_elem_font_family( ff );
        if (ff && ff_str[0])
        {
            lstrcpynW( raw, ff_str, ARRAY_SIZE(raw) );
        }
        else
        {
            void *iff = NULL;
            if (SUCCEEDED(IInspectable_QueryInterface( val, &IID_IFontFamily_UWP, &iff )) && iff)
            {
                const struct abi_font_family *aff = (const struct abi_font_family *)iff;
                HSTRING hs = NULL;
                if (aff->lpVtbl->get_Source && SUCCEEDED(aff->lpVtbl->get_Source( iff, &hs )) && hs)
                {
                    const WCHAR *s = WindowsGetStringRawBuffer( hs, NULL );
                    if (s) lstrcpynW( raw, s, ARRAY_SIZE(raw) );
                    WindowsDeleteString( hs );
                }
                IUnknown_Release( (IUnknown *)iff );
            }
            else
            {
                uwp_unbox_string( val, raw, ARRAY_SIZE(raw) );
            }
        }
    }
    uwp_elem_set_font_family( impl, raw );
    if (raw[0]) uwp_resolve_font_family( raw, face, ARRAY_SIZE(face) );
    uwp_invalidate_window();
    return S_OK;
}
HRESULT WINAPI uwp_ctrl_get_FontSize( void *iface, double *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = (impl && impl->font_size > 0) ? impl->font_size : 14.0;
    return S_OK;
}
HRESULT WINAPI uwp_ctrl_put_FontSize( void *iface, double val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl && val > 0) { impl->font_size = val; impl->has_font_size = TRUE; }
    return S_OK;
}
HRESULT WINAPI uwp_ctrl_get_IsEnabled( void *iface, boolean *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = impl ? impl->is_enabled : TRUE;
    return S_OK;
}
HRESULT WINAPI uwp_ctrl_put_IsEnabled( void *iface, boolean val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl && impl->is_enabled != val)
    {
        impl->is_enabled = val;
        uwp_invalidate_window();
    }
    return S_OK;
}
HRESULT WINAPI uwp_ctrl_prot_get_DefaultStyleKey( void *iface, IInspectable **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->default_style_key : NULL;
    if (*out) IInspectable_AddRef( *out );
    return S_OK;
}
HRESULT WINAPI uwp_ctrl_prot_put_DefaultStyleKey( void *iface, IInspectable *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    if (impl->default_style_key != val)
    {
        if (impl->default_style_key) IInspectable_Release( impl->default_style_key );
        impl->default_style_key = val;
        if (val) IInspectable_AddRef( val );
    }
    {
        WCHAR dsk_buf[128] = {0};
        if (val)
        {
            if (!uwp_unbox_string( val, dsk_buf, ARRAY_SIZE(dsk_buf) ))
            {
                static const GUID IID_IReference_TypeName =
                    { 0x3830ad99, 0xd8da, 0x53f3, { 0x98, 0x9b, 0xfc, 0x92, 0xad, 0x22, 0x27, 0x78 } };
                void *iref = NULL;
                if (SUCCEEDED(IInspectable_QueryInterface( val, &IID_IReference_TypeName, &iref )) && iref)
                {
                    const struct abi_iref_typename *air = (const struct abi_iref_typename *)iref;
                    TypeName tn = { NULL, 0 };
                    if (air->lpVtbl->get_Value && SUCCEEDED(air->lpVtbl->get_Value( iref, &tn )) && tn.Name)
                    {
                        const WCHAR *s = WindowsGetStringRawBuffer( tn.Name, NULL );
                        if (s) lstrcpynW( dsk_buf, s, ARRAY_SIZE(dsk_buf) );
                        WindowsDeleteString( tn.Name );
                    }
                    IUnknown_Release( (IUnknown *)iref );
                }
                else
                    uwp_inspectable_to_string( val, dsk_buf, ARRAY_SIZE(dsk_buf) );
            }
            /* Strip assembly-qualified suffix (e.g. "Ns.Type, Assembly, Version=...") */
            {
                WCHAR *comma = (WCHAR *)uwp_wstr_chr( dsk_buf, L',' );
                if (comma) *comma = 0;
            }
        }
        uwp_elem_set_default_style_key_name( impl, dsk_buf );
    }
    if (uwp_wstr_substr( uwp_elem_default_style_key_name( impl ), L"RadioButtons" ))
        impl->kind = UWP_KIND_CONTENT_CONTROL;
    uwp_elem_sync_class_flags( impl );
    TRACE( "IControlProtected::put_DefaultStyleKey on %s -> %s\n",
           debugstr_w(impl->class_name), debugstr_w(uwp_elem_default_style_key_name( impl )) );
    return S_OK;
}

static void uwp_collect_template_names( struct uwp_element *owner, struct uwp_element *node, int depth )
{
    if (!owner || !node || depth > 24) return;
    node->templated_parent = owner;
    if (node->name[0])
    {
        int i;
        BOOL exists = FALSE;
        for (i = 0; i < owner->named_cnt; i++)
            if (owner->named_elems[i] && uwp_wstr_equal( owner->named_elems[i]->name, node->name )) { exists = TRUE; break; }
        if (!exists && xaml_vec_grow( (void **)&owner->named_elems, &owner->named_cap,
                                      owner->named_cnt + 1, sizeof(*owner->named_elems), 16 ))
            owner->named_elems[owner->named_cnt++] = node;
    }
    if (node->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( node->content );
        if (ch && ch != node) uwp_collect_template_names( owner, ch, depth + 1 );
    }
    if (node->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( node->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < v->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
            if (ch && ch != node) uwp_collect_template_names( owner, ch, depth + 1 );
        }
    }
}

static struct uwp_element *uwp_find_content_presenter( struct uwp_element *node, int depth )
{
    if (!node || depth > 16) return NULL;
    if (node->class_flags & UWP_CF_CONTENT_PRESENTER) return node;
    if (node->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( node->content );
        struct uwp_element *hit = (ch && ch != node) ? uwp_find_content_presenter( ch, depth + 1 ) : NULL;
        if (hit) return hit;
    }
    if (node->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( node->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; k < v->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
            struct uwp_element *hit = (ch && ch != node) ? uwp_find_content_presenter( ch, depth + 1 ) : NULL;
            if (hit) return hit;
        }
    }
    return NULL;
}

BOOL uwp_inflate_control_template( struct uwp_element *el )
{
    static volatile LONG inflate_depth = 0;
    struct uwp_rd_entry *se = NULL;
    struct uwp_rd_bucket *sb = NULL;
    const WCHAR *key = NULL;

    if (!el || el->template_inflated) return el && el->template_root != NULL;
    if (uwp_is_exact_autosuggest( el ))
        return FALSE;
    if (InterlockedIncrement( &inflate_depth ) > 8)
    {
        InterlockedDecrement( &inflate_depth );
        return FALSE;
    }

    if (!el->template_xbf_data || !el->template_xbf_size)
    {
        uwp_ensure_app_resources_loaded();
        if (uwp_elem_default_style_key_name( el )[0])
            key = uwp_elem_default_style_key_name( el );
        else if (el->class_name[0] &&
                 !(el->class_flags & (UWP_CF_UWP_PREFIX | UWP_CF_WINUI_PREFIX)))
            key = el->class_name;

        if (key && key[0])
        {
            if (!uwp_rd_find_entry( NULL, el, key, 0, &se, &sb ) || !se || se->kind != UWP_RD_STYLE)
            {
                const WCHAR *dot = wcsrchr( key, L'.' );
                se = NULL; sb = NULL;
                if (dot && dot[1])
                    uwp_rd_find_entry( NULL, el, dot + 1, 0, &se, &sb );
            }
            if ((!se || se->kind != UWP_RD_STYLE) && el->class_name[0] && !uwp_wstr_equal( key, el->class_name ))
            {
                se = NULL; sb = NULL;
                if (!uwp_rd_find_entry( NULL, el, el->class_name, 0, &se, &sb ) || !se || se->kind != UWP_RD_STYLE)
                {
                    const WCHAR *dot = wcsrchr( el->class_name, L'.' );
                    se = NULL; sb = NULL;
                    if (dot && dot[1])
                        uwp_rd_find_entry( NULL, el, dot + 1, 0, &se, &sb );
                }
            }
            if (se && se->kind == UWP_RD_STYLE)
            {
                uwp_apply_style_entry( NULL, el, sb, se, 0 );
                if (se->template_xbf_data && se->template_xbf_size)
                {
                    el->template_xbf_data = se->template_xbf_data;
                    el->template_xbf_size = se->template_xbf_size;
                    el->template_sub_idx = se->template_sub_idx;
                }
            }
        }
    }

    if (el->template_xbf_data && el->template_xbf_size)
    {
        IInspectable *tpl_obj;
        struct uwp_rd_bucket *tpl_rd = el->template_rd_bucket ? el->template_rd_bucket : sb;
        if (!tpl_rd)
        {
            struct uwp_element *anc;
            for (anc = el; anc; anc = anc->parent)
            {
                if (anc->rd_bucket) { tpl_rd = anc->rd_bucket; break; }
            }
            if (!tpl_rd && el->owner_component && el->owner_component->rd_bucket)
                tpl_rd = el->owner_component->rd_bucket;
        }
        el->template_inflated = TRUE;
        tpl_obj = uwp_instantiate_xbf_substream_rd( el->template_xbf_data, el->template_xbf_size,
                                                    el->template_sub_idx, NULL, tpl_rd );
        if (tpl_obj)
        {
            struct uwp_element *tpl_root = uwp_elem_from_any( tpl_obj );
            if (tpl_root)
            {
                el->template_root = tpl_root;
                {
                    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( el );
                    if (sa && sa->template_root_obj != tpl_obj)
                    {
                        if (sa->template_root_obj) IInspectable_Release( sa->template_root_obj );
                        sa->template_root_obj = tpl_obj;
                        IInspectable_AddRef( tpl_obj );
                    }
                }
                el->in_visual_tree = TRUE;
                tpl_root->parent = el;
                tpl_root->in_visual_tree = TRUE;
                uwp_collect_template_names( el, tpl_root, 0 );
                uwp_sync_all_template_presenters( el );
                uwp_vsm_sync_control_state( el );
                if (el->content)
                {
                    struct uwp_element *cp = uwp_find_content_presenter( tpl_root, 0 );
                    if (cp && !cp->content)
                    {
                        cp->content = el->content;
                        IInspectable_AddRef( el->content );
                        {
                            struct uwp_element *ce = uwp_elem_from_any( el->content );
                            if (ce) ce->parent = cp;
                        }
                    }
                }
                TRACE( "uwp_inflate_control_template(%s %s): inflated sub=%u -> %s named_cnt=%d\n",
                       debugstr_w(el->class_name), debugstr_w(el->name),
                       (unsigned)el->template_sub_idx, debugstr_w(tpl_root->class_name), el->named_cnt );
            }
            IInspectable_Release( tpl_obj );
        }
    }

    InterlockedDecrement( &inflate_depth );
    return el->template_root != NULL;
}

HRESULT WINAPI uwp_ctrl_ApplyTemplate( void *iface, boolean *ret )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    BOOL inflated = impl ? uwp_inflate_control_template( impl ) : FALSE;
    if (impl && !impl->template_applied)
        uwp_apply_template_force( impl );
    if (ret) *ret = (inflated || (impl && impl->template_applied)) ? TRUE : FALSE;
    return S_OK;
}
HRESULT WINAPI uwp_ctrl_Focus( void *iface, int state, boolean *ret )
{
    if (ret) *ret = TRUE;
    return S_OK;
}

/* Named template parts synthesised for WinUI templated controls that ship a
 * rich ControlTemplate we do not fully model.  Keyed by part name so the
 * mapping is generic (no per-app shims).  Collapsed parts keep their slots
 * without stealing layout space from the visible pane/content. */
const WCHAR *uwp_tpl_part_class( const WCHAR *nm )
{
    static const struct { const WCHAR *name, *cls; } map[] =
    {
        { L"RootSplitView", L"Microsoft.UI.Xaml.Controls.SplitView" },
        { L"MenuItemsHost", L"Microsoft.UI.Xaml.Controls.ItemsRepeater" },
        { L"TopNavMenuItemsHost", L"Microsoft.UI.Xaml.Controls.ItemsRepeater" },
        { L"TopNavMenuItemsOverflowHost", L"Microsoft.UI.Xaml.Controls.ItemsRepeater" },
        { L"FooterMenuItemsHost", L"Microsoft.UI.Xaml.Controls.ItemsRepeater" },
        { L"TopFooterMenuItemsHost", L"Microsoft.UI.Xaml.Controls.ItemsRepeater" },
        { L"TopNavOverflowButton", L"Microsoft.UI.Xaml.Controls.Button" },
        { L"TogglePaneButton", L"Microsoft.UI.Xaml.Controls.Button" },
        { L"PaneAutoSuggestButton", L"Microsoft.UI.Xaml.Controls.Button" },
        { L"NavigationViewBackButton", L"Windows.UI.Xaml.Controls.Button" },
        { L"NavigationViewCloseButton", L"Windows.UI.Xaml.Controls.Button" },
        { L"AddButton", L"Windows.UI.Xaml.Controls.Button" },
        { L"TabContainerGrid", L"Windows.UI.Xaml.Controls.Grid" },
        { L"TabContentPresenter", L"Windows.UI.Xaml.Controls.ContentPresenter" },
        { L"RightContentPresenter", L"Windows.UI.Xaml.Controls.ContentPresenter" },
        { L"Popup", L"Windows.UI.Xaml.Controls.Primitives.Popup" },
        { L"PopupContent", L"Windows.UI.Xaml.Controls.Grid" },
        { L"ExpandCollapseButton", L"Windows.UI.Xaml.Controls.Primitives.ToggleButton" },
        { L"PaneAutoSuggestBoxPresenter", L"Microsoft.UI.Xaml.Controls.ContentPresenter" },
        { L"TopPaneAutoSuggestBoxPresenter", L"Microsoft.UI.Xaml.Controls.ContentPresenter" },
        { L"PaneHeaderOnTopPane", L"Microsoft.UI.Xaml.Controls.ContentPresenter" },
        { L"PaneTitleOnTopPane", L"Microsoft.UI.Xaml.Controls.ContentPresenter" },
        { L"PaneCustomContentOnTopPane", L"Microsoft.UI.Xaml.Controls.ContentPresenter" },
        { L"PaneFooterOnTopPane", L"Microsoft.UI.Xaml.Controls.ContentPresenter" },
        { L"PaneTitlePresenter", L"Microsoft.UI.Xaml.Controls.ContentPresenter" },
        { L"PaneTitleTextBlock", L"Windows.UI.Xaml.Controls.TextBlock" },
        { L"PaneContentGrid", L"Windows.UI.Xaml.Controls.Grid" },
        { L"ContentGrid", L"Windows.UI.Xaml.Controls.Grid" },
        { L"TopNavGrid", L"Windows.UI.Xaml.Controls.Grid" },
        { L"TopNavContentOverlayAreaGrid", L"Windows.UI.Xaml.Controls.Grid" },
        { L"ItemsContainerGrid", L"Windows.UI.Xaml.Controls.Grid" },
        { L"MenuItemsScrollViewer", L"Windows.UI.Xaml.Controls.ScrollViewer" },
        { L"FooterItemsScrollViewer", L"Windows.UI.Xaml.Controls.ScrollViewer" },
        { L"Shape", L"Windows.UI.Xaml.Controls.Border" },
        { L"OldElement", L"Windows.UI.Xaml.Controls.ContentPresenter" },
        { L"NewElement", L"Windows.UI.Xaml.Controls.ContentPresenter" },
    };
    size_t i;
    for (i = 0; i < ARRAY_SIZE(map); i++)
        if (uwp_wstr_equal( nm, map[i].name )) return map[i].cls;
    return NULL;
}

BOOL uwp_tpl_part_collapsed( const WCHAR *nm )
{
    static const WCHAR *const cols[] =
    {
        L"TopNavMenuItemsHost", L"TopNavMenuItemsOverflowHost", L"TopFooterMenuItemsHost",
        L"TopNavOverflowButton", L"TopNavGrid", L"TopNavContentOverlayAreaGrid",
        L"PaneAutoSuggestBoxPresenter", L"TopPaneAutoSuggestBoxPresenter",
        L"PaneAutoSuggestButton", L"NavigationViewBackButton", L"NavigationViewCloseButton",
        L"PaneHeaderOnTopPane", L"PaneTitleOnTopPane", L"PaneCustomContentOnTopPane",
        L"PaneFooterOnTopPane",
    };
    size_t i;
    for (i = 0; i < ARRAY_SIZE(cols); i++)
        if (uwp_wstr_equal( nm, cols[i] )) return TRUE;
    return FALSE;
}

void uwp_element_add_named( struct uwp_element *owner, struct uwp_element *el )
{
    if (!owner || !el) return;
    if (xaml_vec_grow( (void **)&owner->named_elems, &owner->named_cap,
                      owner->named_cnt + 1, sizeof(*owner->named_elems), 8 ))
        owner->named_elems[owner->named_cnt++] = el;
}

