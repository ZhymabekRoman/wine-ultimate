/* WinRT Windows.UI.Xaml Brushes, Gradients, ImageSources, Shapes, Triggers & Geometry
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <excpt.h>
#include "wine/exception.h"
#include "private.h"
#include "weakreference.h"
#define WIDL_using_Windows_ApplicationModel
#define WIDL_using_Windows_Management_Deployment
#include "windows.management.deployment.h"
#define WIDL_using_Windows_UI_Composition
#include "windows.ui.composition.h"
#include "uwp_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

void uwp_extract_uri_string( IInspectable *uri_obj, WCHAR *out, size_t cap )
{
    IUriRuntimeClass *uri_rt = NULL;
    HSTRING hstr = NULL;
    if (!out || !cap) return;
    out[0] = 0;
    if (!uri_obj) return;
    if (SUCCEEDED(IInspectable_QueryInterface( uri_obj, &IID_IUriRuntimeClass_g, (void **)&uri_rt )) && uri_rt)
    {
        if (FAILED(IUriRuntimeClass_get_AbsoluteUri( uri_rt, &hstr )) || !hstr)
            IUriRuntimeClass_get_RawUri( uri_rt, &hstr );
        if (hstr)
        {
            const WCHAR *raw = WindowsGetStringRawBuffer( hstr, NULL );
            if (raw) lstrcpynW( out, raw, cap );
            WindowsDeleteString( hstr );
        }
        IUriRuntimeClass_Release( uri_rt );
    }
}

static HRESULT WINAPI uwp_bitmap_image_factory_CreateInstanceWithUriSource( void *iface, IInspectable *uri_source, void **value )
{
    HRESULT hr;
    if (!value) return E_POINTER;
    *value = NULL;
    hr = uwp_element_create( L"Windows.UI.Xaml.Media.Imaging.BitmapImage", NULL, NULL, value );
    if (SUCCEEDED(hr) && *value && uri_source)
    {
        struct uwp_element *bi_el = uwp_elem_from_any( *value );
        struct uwp_media_ext *m = uwp_elem_ensure_media( bi_el );
        if (m)
        {
            uwp_extract_uri_string( uri_source, m->image_src, ARRAY_SIZE(m->image_src) );
            TRACE( "BitmapImage::CreateInstanceWithUriSource uri=%s -> %p\n",
                   debugstr_w(m->image_src), *value );
        }
    }
    return hr;
}

const void *uwp_bitmap_image_factory_vtbl[16] =
{
    [0] = uwp_cf_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = uwp_bitmap_image_factory_CreateInstanceWithUriSource,
    [7 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_bi_get_CreateOptions( void *iface, int *out )
{
    if (out) *out = 0;
    return S_OK;
}
static HRESULT WINAPI uwp_bi_put_CreateOptions( void *iface, int val )
{
    return S_OK;
}
static HRESULT WINAPI uwp_bi_get_UriSource( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *img_src = uwp_elem_image_src( impl );
    if (!out) return E_POINTER;
    *out = NULL;
    if (img_src[0])
    {
        HSTRING h_cls = NULL;
        IActivationFactory *ufac = NULL;
        if (SUCCEEDED(WindowsCreateString( L"Windows.Foundation.Uri", 22, &h_cls )) && h_cls)
        {
            if (SUCCEEDED(RoGetActivationFactory( h_cls, &IID_IUriRuntimeClassFactory, (void **)&ufac )) && ufac)
            {
                HSTRING h_uri = NULL;
                if (SUCCEEDED(WindowsCreateString( img_src, wcslen(img_src), &h_uri )) && h_uri)
                {
                    IUriRuntimeClassFactory_CreateUri( (IUriRuntimeClassFactory *)ufac, h_uri, (IUriRuntimeClass **)out );
                    WindowsDeleteString( h_uri );
                }
                IActivationFactory_Release( ufac );
            }
            WindowsDeleteString( h_cls );
        }
    }
    return S_OK;
}
static HRESULT WINAPI uwp_bi_put_UriSource( void *iface, IInspectable *uri )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_media_ext *m = uwp_elem_ensure_media( impl );
    if (!m) return S_OK;
    if (uri)
        uwp_extract_uri_string( uri, m->image_src, ARRAY_SIZE(m->image_src) );
    else
        m->image_src[0] = 0;
    m->img_loaded = FALSE;
    InterlockedExchange( &m->img_loading, 0 );
    uwp_invalidate_window();
    return S_OK;
}
static HRESULT WINAPI uwp_bi_get_int_zero( void *iface, INT32 *out )
{
    if (out) *out = 0;
    return S_OK;
}
static HRESULT WINAPI uwp_bi_put_int_noop( void *iface, INT32 val )
{
    return S_OK;
}
static HRESULT WINAPI uwp_img_add_ImageOpened( void *iface, void *handler, EventRegistrationToken *tok );
static HRESULT WINAPI uwp_img_remove_ImageOpened( void *iface, EventRegistrationToken tok );
const void *uwp_bi_vtbl[24] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_bi_get_CreateOptions,
    [7] = uwp_bi_put_CreateOptions,
    [8] = uwp_bi_get_UriSource,
    [9] = uwp_bi_put_UriSource,
    [10] = uwp_bi_get_int_zero,  /* get_DecodePixelWidth */
    [11] = uwp_bi_put_int_noop,  /* put_DecodePixelWidth */
    [12] = uwp_bi_get_int_zero,  /* get_DecodePixelHeight */
    [13] = uwp_bi_put_int_noop,  /* put_DecodePixelHeight */
    [14] = uwp_ui_event_add,     /* add_DownloadProgress */
    [15] = uwp_generic_noop,     /* remove_DownloadProgress */
    [16] = uwp_img_add_ImageOpened,    /* add_ImageOpened */
    [17] = uwp_img_remove_ImageOpened, /* remove_ImageOpened */
    [18] = uwp_ui_event_add,     /* add_ImageFailed */
    [19] = uwp_generic_noop,     /* remove_ImageFailed */
    [20 ... 23] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_bs_get_PixelWidth( void *iface, INT32 *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->media) ? (INT32)impl->media->img_w : 0;
    return S_OK;
}
static HRESULT WINAPI uwp_bs_get_PixelHeight( void *iface, INT32 *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->media) ? (INT32)impl->media->img_h : 0;
    return S_OK;
}
static HRESULT WINAPI uwp_bs_SetSourceAsync( void *iface, void *stream, void **op )
{
    if (op) *op = NULL;
    return S_OK;
}
const void *uwp_bs_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_bs_get_PixelWidth,
    [7] = uwp_bs_get_PixelHeight,
    [8] = uwp_generic_noop,      /* SetSource */
    [9] = uwp_bs_SetSourceAsync, /* SetSourceAsync */
    [10 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_img_get_Source( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = (impl && impl->media) ? impl->media->img_source : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static HRESULT WINAPI uwp_img_put_Source( void *iface, IInspectable *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_media_ext *m = uwp_elem_ensure_media( impl );
    if (!m) return S_OK;
    if (m->img_source != val)
    {
        if (m->img_source) IInspectable_Release( m->img_source );
        m->img_source = val;
        if (m->img_source) IInspectable_AddRef( m->img_source );
    }
    m->image_src[0] = 0;
    if (val)
    {
        struct uwp_element *src_el = uwp_elem_from_any( val );
        const WCHAR *src_str = uwp_elem_image_src( src_el );
        if (src_str[0])
            lstrcpynW( m->image_src, src_str, ARRAY_SIZE(m->image_src) );
        else
            uwp_extract_uri_string( val, m->image_src, ARRAY_SIZE(m->image_src) );
    }
    m->img_loaded = FALSE;
    InterlockedExchange( &m->img_loading, 0 );
    uwp_invalidate_window();
    return S_OK;
}
static HRESULT WINAPI uwp_img_get_Stretch( void *iface, int *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = uwp_elem_media_stretch( impl );
    return S_OK;
}
static HRESULT WINAPI uwp_img_put_Stretch( void *iface, int val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_media_ext *m = uwp_elem_ensure_media( impl );
    if (m) m->media_stretch = val;
    return S_OK;
}
static HRESULT WINAPI uwp_st_SetActive( void *iface, boolean is_active )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    boolean was_active;
    if (!impl) return S_OK;
    was_active = impl->state_trigger_active;
    impl->state_trigger_active = is_active;
    if (is_active != was_active)
    {
        struct uwp_element *p;
        for (p = impl->parent; p; p = p->parent)
        {
            if ((p->class_flags2 & UWP_CF2_VISUAL_STATE) && p->name[0])
            {
                struct uwp_element *scope = p->owner_component ? p->owner_component : impl->owner_component;
                if (scope)
                {
                    TRACE( "StateTrigger %s (%s) is_active=%d -> state=%s on scope=%s (%s)\n",
                           debugstr_w(impl->class_name), debugstr_w(impl->name), is_active,
                           debugstr_w(p->name), debugstr_w(scope->class_name), debugstr_w(scope->name) );
                    if (is_active)
                        uwp_vsm_goto_state_on_tree( scope, p->name );
                    else
                        uwp_vsm_leave_state_on_tree( scope, p->name );
                    g_layout_dirty = TRUE;
                }
                break;
            }
        }
    }
    return S_OK;
}
static HRESULT WINAPI uwp_st_get_IsActive( void *iface, boolean *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = impl ? impl->state_trigger_active : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_st_put_IsActive( void *iface, boolean is_active )
{
    return uwp_st_SetActive( iface, is_active );
}
const struct uwp_state_trigger_vtbl uwp_state_trigger_vtbl =
{
    uwp_sub_QueryInterface,
    uwp_sub_AddRef,
    uwp_sub_Release,
    uwp_sub_GetIids,
    uwp_sub_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    uwp_st_SetActive,
    { [0 ... 8] = uwp_generic_noop },
};
const struct uwp_state_trigger_pub_vtbl uwp_state_trigger_pub_vtbl =
{
    uwp_sub_QueryInterface,
    uwp_sub_AddRef,
    uwp_sub_Release,
    uwp_sub_GetIids,
    uwp_sub_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    uwp_st_get_IsActive,
    uwp_st_put_IsActive,
    { [0 ... 7] = uwp_generic_noop },
};

static HRESULT WINAPI uwp_at_get_MinWindowWidth( void *iface, double *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->width == impl->width && impl->width >= 0.0) ? impl->width : -1.0;
    return S_OK;
}
static HRESULT WINAPI uwp_at_put_MinWindowWidth( void *iface, double val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) impl->width = val;
    return S_OK;
}
static HRESULT WINAPI uwp_at_get_MinWindowHeight( void *iface, double *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->height == impl->height && impl->height >= 0.0) ? impl->height : -1.0;
    return S_OK;
}
static HRESULT WINAPI uwp_at_put_MinWindowHeight( void *iface, double val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl) impl->height = val;
    return S_OK;
}
const void *uwp_adaptive_trigger_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_at_get_MinWindowWidth,
    [7] = uwp_at_put_MinWindowWidth,
    [8] = uwp_at_get_MinWindowHeight,
    [9] = uwp_at_put_MinWindowHeight,
    [10 ... 15] = uwp_generic_noop,
};

static struct uwp_element *uwp_elem_find_top_root( struct uwp_element *el )
{
    int guard = 0;
    while (el && el->parent && guard++ < 64)
        el = el->parent;
    return el;
}

HRESULT WINAPI uwp_uie10_get_ActualOffset( void *iface, void *out_ptr )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    float *out = (float *)out_ptr;
    if (!out) return E_POINTER;
    if (impl && impl->has_bounds)
    {
        int px = (impl->parent && impl->parent->has_bounds) ? impl->parent->bounds.left : 0;
        int py = (impl->parent && impl->parent->has_bounds) ? impl->parent->bounds.top : 0;
        out[0] = (float)(impl->bounds.left - px);
        out[1] = (float)(impl->bounds.top - py);
        out[2] = 0.0f;
    }
    else
    {
        out[0] = 0.0f;
        out[1] = 0.0f;
        out[2] = 0.0f;
    }
    return S_OK;
}

HRESULT WINAPI uwp_uie10_get_ActualSize( void *iface, void *out_ptr )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    float *out = (float *)out_ptr;
    if (!out) return E_POINTER;
    if (impl && impl->has_bounds)
    {
        out[0] = (float)(impl->bounds.right - impl->bounds.left);
        out[1] = (float)(impl->bounds.bottom - impl->bounds.top);
    }
    else if (impl)
    {
        out[0] = (float)((impl->actual_w > 0) ? impl->actual_w : ((impl->width > 0 && impl->width == impl->width) ? impl->width : 0.0));
        out[1] = (float)((impl->actual_h > 0) ? impl->actual_h : ((impl->height > 0 && impl->height == impl->height) ? impl->height : 0.0));
    }
    else
    {
        out[0] = 0.0f;
        out[1] = 0.0f;
    }
    return S_OK;
}

static HRESULT WINAPI uwp_uie10_get_UIContext( void *iface, void **out )
{
    (void)iface;
    if (!out) return E_POINTER;
    *out = NULL;
    return S_OK;
}

HRESULT WINAPI uwp_uie10_get_Shadow( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->xaml_root_shadow : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

HRESULT WINAPI uwp_uie10_put_Shadow( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    if (impl->xaml_root_shadow == (IInspectable *)val) return S_OK;
    if (impl->xaml_root_shadow) IInspectable_Release( impl->xaml_root_shadow );
    impl->xaml_root_shadow = (IInspectable *)val;
    if (impl->xaml_root_shadow) IInspectable_AddRef( impl->xaml_root_shadow );
    return S_OK;
}

HRESULT WINAPI uwp_uie10_get_XamlRoot( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_element *root;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl) return S_OK;
    if (impl->xaml_root_override)
    {
        *out = impl->xaml_root_override;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }
    root = uwp_elem_find_top_root( impl );
    if (!root) root = impl;
    *out = (iface == &impl->IUIElement_WinUI_iface) ? &root->IXamlRoot_WinUI_iface : &root->IXamlRoot_iface;
    uwp_sub_AddRef( (IInspectable *)*out );
    return S_OK;
}

HRESULT WINAPI uwp_uie10_put_XamlRoot( void *iface, void *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    if (impl->xaml_root_override == (IInspectable *)val) return S_OK;
    if (impl->xaml_root_override) IInspectable_Release( impl->xaml_root_override );
    impl->xaml_root_override = (IInspectable *)val;
    if (impl->xaml_root_override) IInspectable_AddRef( impl->xaml_root_override );
    return S_OK;
}

const void *uwp_uie10_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_uie10_get_ActualOffset,
    [7] = uwp_uie10_get_ActualSize,
    [8] = uwp_uie10_get_XamlRoot,
    [9] = uwp_uie10_put_XamlRoot,
    [10] = uwp_uie10_get_UIContext,
    [11] = uwp_uie10_get_Shadow,
    [12] = uwp_uie10_put_Shadow,
    [13 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_xr_get_Content( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_element *root, *target = NULL;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl) return S_OK;
    root = uwp_elem_find_top_root( impl );
    if (!root) root = impl;
    if ((root->class_flags2 & UWP_CF2_DWS_HOST) && root->content)
    {
        struct uwp_element *ce = uwp_elem_from_any( root->content );
        if (ce) target = ce;
        else
        {
            if (FAILED(IInspectable_QueryInterface( root->content, &IID_IUIElement_UWP, out )))
            {
                *out = root->content;
                IInspectable_AddRef( (IInspectable *)*out );
            }
            return S_OK;
        }
    }
    else if (root->kind == UWP_KIND_FRAME && g_navigated_page_el)
        target = g_navigated_page_el;
    else
        target = root;
    if (target)
    {
        if (target->outer && SUCCEEDED(IInspectable_QueryInterface( target->outer, &IID_IUIElement_UWP, out )) && *out)
            return S_OK;
        *out = &target->IUIElement_iface;
        uwp_sub_AddRef( (IInspectable *)*out );
    }
    return S_OK;
}

static HRESULT WINAPI uwp_xr_get_Size( void *iface, Size *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    SIZE sz = { 1280, 800 };
    if (!out) return E_POINTER;
    if (impl && impl->actual_w > 0.0 && impl->actual_h > 0.0)
    {
        out->Width = (float)impl->actual_w;
        out->Height = (float)impl->actual_h;
        return S_OK;
    }
    xaml_get_layout_metrics( (impl && impl->island_hwnd) ? impl->island_hwnd : xaml_get_window_hwnd(), &sz, NULL );
    out->Width = (float)(sz.cx > 0 ? sz.cx : 1280);
    out->Height = (float)(sz.cy > 0 ? sz.cy : 800);
    return S_OK;
}

static HRESULT WINAPI uwp_xr_get_RasterizationScale( void *iface, double *out )
{
    if (out) *out = (double)(g_layout_scale > 0.25f ? g_layout_scale : 1.0f);
    return S_OK;
}

static HRESULT WINAPI uwp_xr_get_IsHostVisible( void *iface, boolean *out )
{
    if (out) *out = TRUE;
    return S_OK;
}

static HRESULT WINAPI uwp_xr_add_Changed( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl || !handler) { if (tok) tok->value = 1; return S_OK; }
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->xaml_root_changed_reg, handler, tok );
}

static HRESULT WINAPI uwp_xr_remove_Changed( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->xaml_root_changed_reg, tok );
}

const void *uwp_xaml_root_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_xr_get_Content,
    [7] = uwp_xr_get_Size,
    [8] = uwp_xr_get_RasterizationScale,
    [9] = uwp_xr_get_IsHostVisible,
    [10] = uwp_uie10_get_UIContext,
    [11] = uwp_xr_add_Changed,
    [12] = uwp_xr_remove_Changed,
    [13 ... 15] = uwp_generic_noop,
};

const void *uwp_xaml_root_winui_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_xr_get_Content,
    [7] = uwp_xr_get_Size,
    [8] = uwp_xr_get_RasterizationScale,
    [9] = uwp_xr_get_IsHostVisible,
    [10] = uwp_xr_add_Changed,
    [11] = uwp_xr_remove_Changed,
    [12 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_img_add_ImageOpened( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl || !handler) { if (tok) tok->value = 1; return S_OK; }
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    return xaml_event_registry_add( &ev->img_opened_reg, handler, tok );
}

static HRESULT WINAPI uwp_img_remove_ImageOpened( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->img_opened_reg, tok );
}

const void *uwp_img_vtbl[24] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_img_get_Source,
    [7] = uwp_img_put_Source,
    [8] = uwp_img_get_Stretch,
    [9] = uwp_img_put_Stretch,
    [10] = uwp_ui_event_add,         /* add_ImageFailed */
    [11] = uwp_generic_noop,         /* remove_ImageFailed */
    [12] = uwp_img_add_ImageOpened,  /* add_ImageOpened */
    [13] = uwp_img_remove_ImageOpened, /* remove_ImageOpened */
    [14 ... 23] = uwp_generic_noop,
};

static BOOL uwp_extract_comp_brush_image_src_depth( IInspectable *brush, WCHAR *out_uri, size_t cap, int depth )
{
    static const GUID IID_ICompositionSurfaceBrush_UWP =
        { 0xad016d79, 0x1e4c, 0x4c0d, { 0x9c, 0x29, 0x83, 0x33, 0x8c, 0x87, 0xc1, 0x62 } };
    static const GUID IID_ICompositionMaskBrush_UWP =
        { 0x522cf09e, 0xbe6b, 0x4f41, { 0xbe, 0x49, 0xf9, 0x22, 0x6d, 0x47, 0x1b, 0x4a } };
    void *sb = NULL, *mb = NULL;

    if (!brush || !out_uri || cap == 0 || depth > 8) return FALSE;
    if (SUCCEEDED(IInspectable_QueryInterface( brush, &IID_ICompositionSurfaceBrush_UWP, &sb )) && sb)
    {
        const struct abi_comp_surface_brush *csb = (const struct abi_comp_surface_brush *)sb;
        IInspectable *surf = NULL;
        if (csb->lpVtbl && csb->lpVtbl->get_Surface && SUCCEEDED(csb->lpVtbl->get_Surface( sb, &surf )) && surf)
        {
            struct uwp_element *surf_el = uwp_elem_from_any( surf );
            const WCHAR *surf_src = uwp_elem_image_src( surf_el );
            BOOL ok = FALSE;
            if (surf_src[0])
            {
                lstrcpynW( out_uri, surf_src, cap );
                ok = TRUE;
            }
            IInspectable_Release( surf );
            IUnknown_Release( (IUnknown *)sb );
            return ok;
        }
        IUnknown_Release( (IUnknown *)sb );
    }
    if (SUCCEEDED(IInspectable_QueryInterface( brush, &IID_ICompositionMaskBrush_UWP, &mb )) && mb)
    {
        const struct abi_comp_mask_brush *cmb = (const struct abi_comp_mask_brush *)mb;
        IInspectable *src_brush = NULL;
        if (cmb->lpVtbl && cmb->lpVtbl->get_Source && SUCCEEDED(cmb->lpVtbl->get_Source( mb, &src_brush )) && src_brush)
        {
            BOOL ok = uwp_extract_comp_brush_image_src_depth( src_brush, out_uri, cap, depth + 1 );
            IInspectable_Release( src_brush );
            IUnknown_Release( (IUnknown *)mb );
            return ok;
        }
        IUnknown_Release( (IUnknown *)mb );
    }
    return FALSE;
}

BOOL uwp_extract_comp_brush_image_src( IInspectable *brush, WCHAR *out_uri, size_t cap )
{
    return uwp_extract_comp_brush_image_src_depth( brush, out_uri, cap, 0 );
}

void uwp_xcbb_ensure_connected( IInspectable *brush )
{
    static const GUID IID_IXamlCompositionBrushBaseOverrides_UWP =
        { 0xd19127f1, 0x38b4, 0x4ea1, { 0x8f, 0x33, 0x84, 0x96, 0x29, 0xa4, 0xc9, 0xc1 } };
    struct uwp_element *b_el;
    IUnknown *target;
    void *ov = NULL;

    if (!brush) return;
    b_el = uwp_elem_from_any( brush );
    if (b_el && ((b_el->style_anim && b_el->style_anim->xcbb_connected) || b_el->comp_brush)) return;
    if (b_el && (b_el->class_flags & (UWP_CF_UWP_PREFIX | UWP_CF_WINUI_PREFIX)))
        return;
    target = (b_el && b_el->outer_unk) ? (IUnknown *)b_el->outer_unk : (IUnknown *)brush;
    if (SUCCEEDED(IUnknown_QueryInterface( target, &IID_IXamlCompositionBrushBaseOverrides_UWP, &ov )) && ov)
    {
        const struct abi_xcbb_overrides *xo = (const struct abi_xcbb_overrides *)ov;
        if (b_el)
        {
            struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( b_el );
            if (sa) sa->xcbb_connected = TRUE;
        }
        if (xo->lpVtbl && xo->lpVtbl->OnConnected)
        {
            HRESULT hr = xo->lpVtbl->OnConnected( ov );
            TRACE( "uwp_xcbb_ensure_connected(%s): OnConnected hr=%#lx\n",
                   b_el ? debugstr_w(b_el->class_name) : "?", hr );
        }
        IUnknown_Release( (IUnknown *)ov );
    }
}

static BOOL uwp_extract_visual_image_src_depth( IInspectable *visual, WCHAR *out_uri, size_t cap, int depth )
{
    static const GUID IID_ISpriteVisual_UWP =
        { 0x08e05581, 0x1ad1, 0x4f97, { 0x97, 0x57, 0x40, 0x2d, 0x76, 0xe4, 0x23, 0x3b } };
    static const GUID IID_IContainerVisual_UWP =
        { 0x02f6bc74, 0xed20, 0x4773, { 0xaf, 0xe6, 0xd4, 0x9b, 0x4a, 0x93, 0xdb, 0x32 } };
    static const GUID IID_IIterable_Visual_UWP =
        { 0x4eed7dce, 0xe4ac, 0x5891, { 0x9b, 0x52, 0x79, 0x9d, 0x70, 0xdf, 0x47, 0xfe } };
    void *sv = NULL, *cv = NULL;

    if (!visual || !out_uri || cap == 0 || depth > 8) return FALSE;
    if (SUCCEEDED(IInspectable_QueryInterface( visual, &IID_ISpriteVisual_UWP, &sv )) && sv)
    {
        const struct abi_sprite_visual *asv = (const struct abi_sprite_visual *)sv;
        IInspectable *brush = NULL;
        if (asv->lpVtbl && asv->lpVtbl->get_Brush && SUCCEEDED(asv->lpVtbl->get_Brush( sv, &brush )) && brush)
        {
            BOOL ok = uwp_extract_comp_brush_image_src( brush, out_uri, cap );
            IInspectable_Release( brush );
            IUnknown_Release( (IUnknown *)sv );
            if (ok) return TRUE;
        }
        else
        {
            IUnknown_Release( (IUnknown *)sv );
        }
    }
    if (SUCCEEDED(IInspectable_QueryInterface( visual, &IID_IContainerVisual_UWP, &cv )) && cv)
    {
        const struct abi_container_visual *acv = (const struct abi_container_visual *)cv;
        IInspectable *children = NULL;
        BOOL found = FALSE;
        if (acv->lpVtbl && acv->lpVtbl->get_Children && SUCCEEDED(acv->lpVtbl->get_Children( cv, &children )) && children)
        {
            void *iterable = NULL;
            if (SUCCEEDED(IInspectable_QueryInterface( children, &IID_IIterable_Visual_UWP, &iterable )) && iterable)
            {
                const struct abi_winrt_iterable *ait = (const struct abi_winrt_iterable *)iterable;
                void *iter = NULL;
                if (ait->lpVtbl && ait->lpVtbl->First && SUCCEEDED(ait->lpVtbl->First( iterable, &iter )) && iter)
                {
                    const struct abi_winrt_iterator *aiv = (const struct abi_winrt_iterator *)iter;
                    boolean has = FALSE;
                    int guard = 0;
                    if (aiv->lpVtbl && aiv->lpVtbl->get_HasCurrent && SUCCEEDED(aiv->lpVtbl->get_HasCurrent( iter, &has )))
                    {
                        while (has && guard++ < 64)
                        {
                            void *child = NULL;
                            if (aiv->lpVtbl->get_Current && SUCCEEDED(aiv->lpVtbl->get_Current( iter, &child )) && child)
                            {
                                found = uwp_extract_visual_image_src_depth( (IInspectable *)child, out_uri, cap, depth + 1 );
                                IInspectable_Release( (IInspectable *)child );
                                if (found) break;
                            }
                            has = FALSE;
                            if (!aiv->lpVtbl->MoveNext || FAILED(aiv->lpVtbl->MoveNext( iter, &has ))) break;
                        }
                    }
                    IUnknown_Release( (IUnknown *)iter );
                }
                IUnknown_Release( (IUnknown *)iterable );
            }
            IInspectable_Release( children );
        }
        IUnknown_Release( (IUnknown *)cv );
        if (found) return TRUE;
    }
    return FALSE;
}

BOOL uwp_extract_visual_image_src( IInspectable *visual, WCHAR *out_uri, size_t cap )
{
    return uwp_extract_visual_image_src_depth( visual, out_uri, cap, 0 );
}

static HRESULT WINAPI uwp_shape_get_Fill( void *iface, IInspectable **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->fill_brush : NULL;
    if (*out) IInspectable_AddRef( *out );
    return S_OK;
}
static HRESULT WINAPI uwp_shape_put_Fill( void *iface, IInspectable *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    if (impl->fill_brush != val)
    {
        if (impl->fill_brush) IInspectable_Release( impl->fill_brush );
        impl->fill_brush = val;
        if (impl->fill_brush) IInspectable_AddRef( impl->fill_brush );
    }
    if (val)
    {
        struct uwp_element *b_el;
        uwp_xcbb_ensure_connected( val );
        b_el = uwp_elem_from_any( val );
        if (b_el)
        {
            const WCHAR *b_src = uwp_elem_image_src( b_el );
            if (b_src[0])
            {
                struct uwp_media_ext *m = uwp_elem_ensure_media( impl );
                if (m)
                {
                    lstrcpynW( m->image_src, b_src, ARRAY_SIZE(m->image_src) );
                    m->img_loaded = FALSE;
                    InterlockedExchange( &m->img_loading, 0 );
                    TRACE( "uwp_shape_put_Fill(%s %s): uri=%s\n", debugstr_w(impl->class_name), debugstr_w(impl->name), debugstr_w(m->image_src) );
                }
            }
            else if (b_el->comp_brush)
            {
                WCHAR tmp_uri[512] = {0};
                if (uwp_extract_comp_brush_image_src( b_el->comp_brush, tmp_uri, ARRAY_SIZE(tmp_uri) ))
                {
                    struct uwp_media_ext *m = uwp_elem_ensure_media( impl );
                    if (m)
                    {
                        lstrcpynW( m->image_src, tmp_uri, ARRAY_SIZE(m->image_src) );
                        m->img_loaded = FALSE;
                        InterlockedExchange( &m->img_loading, 0 );
                        TRACE( "uwp_shape_put_Fill(%s %s): comp_brush uri=%s\n", debugstr_w(impl->class_name), debugstr_w(impl->name), debugstr_w(m->image_src) );
                    }
                }
            }
            if (b_el->has_bg)
            {
                impl->bg_argb = b_el->bg_argb;
                impl->bg_alpha = b_el->bg_alpha;
                impl->has_bg = TRUE;
            }
        }
    }
    uwp_invalidate_window();
    return S_OK;
}
static HRESULT WINAPI uwp_shape_get_Stroke( void *iface, IInspectable **out )
{
    if (out) *out = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_shape_put_Stroke( void *iface, IInspectable *val )
{
    return S_OK;
}
const void *uwp_shape_vtbl[32] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_shape_get_Fill,
    [7] = uwp_shape_put_Fill,
    [8] = uwp_shape_get_Stroke,
    [9] = uwp_shape_put_Stroke,
    [10 ... 31] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_rect_get_Radius( void *iface, double *val )
{
    if (val) *val = 0.0;
    return S_OK;
}
static HRESULT WINAPI uwp_rect_put_Radius( void *iface, double val )
{
    return S_OK;
}
const void *uwp_rect_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_rect_get_Radius,
    [7] = uwp_rect_put_Radius,
    [8] = uwp_rect_get_Radius,
    [9] = uwp_rect_put_Radius,
    [10 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_xcbb_get_CompositionBrush( void *iface, IInspectable **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = impl ? impl->comp_brush : NULL;
    if (*out) IInspectable_AddRef( *out );
    return S_OK;
}
static HRESULT WINAPI uwp_xcbb_put_CompositionBrush( void *iface, IInspectable *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return S_OK;
    if (impl->comp_brush != val)
    {
        if (impl->comp_brush) IInspectable_Release( impl->comp_brush );
        impl->comp_brush = val;
        if (impl->comp_brush) IInspectable_AddRef( impl->comp_brush );
    }
    if (val)
    {
        WCHAR tmp_uri[512] = {0};
        if (uwp_extract_comp_brush_image_src( val, tmp_uri, ARRAY_SIZE(tmp_uri) ))
        {
            struct uwp_media_ext *m = uwp_elem_ensure_media( impl );
            if (m)
            {
                lstrcpynW( m->image_src, tmp_uri, ARRAY_SIZE(m->image_src) );
                TRACE( "uwp_xcbb_put_CompositionBrush(%s): extracted uri=%s\n",
                       debugstr_w(impl->class_name), debugstr_w(m->image_src) );
                m->img_loaded = FALSE;
                InterlockedExchange( &m->img_loading, 0 );
                uwp_load_image_asset( impl );
            }
        }
    }
    uwp_invalidate_window();
    return S_OK;
}
const void *uwp_xcbb_prot_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_xcbb_get_CompositionBrush,
    [7] = uwp_xcbb_put_CompositionBrush,
    [8 ... 15] = uwp_generic_noop,
};

/* Table-driven IID dispatch (wine/winrt_object.h).  The fixed singleton
 * LoadCompleted event args object keeps AddRef 2 / Release 1, its single
 * IID face at slot 0, the empty GetIids stub and declined tracker face. */
static const GUID IID_ILoadedImageSourceLoadCompletedEventArgs_UWP =
    { 0x1ac60b1e, 0x7837, 0x4489, { 0xb3, 0xe5, 0xd0, 0xd5, 0xad, 0x0a, 0x56, 0xc4 } };

struct uwp_lis_args_obj_s
{
    const void *vtbl;
    struct winrt_obj core;
};
static const struct winrt_flat_face_entry uwp_lis_args_faces[] =
{
    { &IID_ILoadedImageSourceLoadCompletedEventArgs_UWP,
      offsetof( struct uwp_lis_args_obj_s, vtbl ) },
};
static const GUID *const uwp_lis_args_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
};
static const struct winrt_type uwp_lis_args_type =
{
    "Windows.UI.Xaml.Media.LoadedImageSourceLoadCompletedEventArgs",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,   /* activate */
    NULL,   /* destroy: static singleton stays allocated */
    uwp_lis_args_reject_iids,
    ARRAY_SIZE( uwp_lis_args_reject_iids ),
    uwp_lis_args_faces,
    ARRAY_SIZE( uwp_lis_args_faces ),
};

static HRESULT WINAPI uwp_lis_args_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_lis_args_obj_s *impl = CONTAINING_RECORD( iface, struct uwp_lis_args_obj_s, vtbl );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI uwp_lis_args_AddRef( void *iface )
{
    struct uwp_lis_args_obj_s *impl = CONTAINING_RECORD( iface, struct uwp_lis_args_obj_s, vtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI uwp_lis_args_Release( void *iface )
{
    struct uwp_lis_args_obj_s *impl = CONTAINING_RECORD( iface, struct uwp_lis_args_obj_s, vtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI uwp_lis_args_GetIids( void *iface, ULONG *cnt, IID **iids )
{
    if (cnt) *cnt = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_lis_args_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Media.LoadedImageSourceLoadCompletedEventArgs", 61, n );
}
static HRESULT WINAPI uwp_lis_args_GetTrustLevel( void *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI uwp_lis_args_get_Status( void *iface, int *status )
{
    if (status) *status = 0;
    return S_OK;
}
static const void *uwp_lis_args_vtbl[] =
{
    uwp_lis_args_QI, uwp_lis_args_AddRef, uwp_lis_args_Release,
    uwp_lis_args_GetIids, uwp_lis_args_GetRuntimeClassName, uwp_lis_args_GetTrustLevel,
    uwp_lis_args_get_Status,
};
static struct uwp_lis_args_obj_s uwp_lis_args_obj = { uwp_lis_args_vtbl };

void uwp_brush_objects_init( void )
{
    winrt_obj_init_flat_refs( &uwp_lis_args_obj.core, &uwp_lis_args_type,
                              &uwp_lis_args_obj.vtbl, 1 );
}

void * WINAPI uwp_test_lis_args_object( void )
{
    return &uwp_lis_args_obj.vtbl;
}

static HRESULT WINAPI uwp_lis_add_LoadCompleted( void *iface, IInspectable *handler, EventRegistrationToken *tok )
{
    static LONG next_tok = 1;
    if (tok) tok->value = InterlockedIncrement( &next_tok );
    if (handler)
    {
        const struct abi_typed_event_handler *eh = (const struct abi_typed_event_handler *)handler;
        if (eh->lpVtbl && eh->lpVtbl->Invoke)
            eh->lpVtbl->Invoke( handler, iface, (void *)&uwp_lis_args_obj.vtbl );
    }
    return S_OK;
}

static HRESULT WINAPI uwp_lis_get_Size( void *iface, struct __x_ABI_CWindows_CFoundation_CSize *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    out->Width = (impl && impl->media && impl->media->img_w) ? (float)impl->media->img_w : 0.0f;
    out->Height = (impl && impl->media && impl->media->img_h) ? (float)impl->media->img_h : 0.0f;
    return S_OK;
}
const void *uwp_lis_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_lis_get_Size,          /* get_DecodedPhysicalSize */
    [7] = uwp_lis_get_Size,          /* get_DecodedSize */
    [8] = uwp_lis_get_Size,          /* get_NaturalSize */
    [9] = uwp_lis_add_LoadCompleted, /* add_LoadCompleted */
    [10] = uwp_generic_noop,         /* remove_LoadCompleted */
    [11 ... 15] = uwp_generic_noop,
};
static HRESULT WINAPI uwp_scb_get_Color( void *iface, Color *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    UINT32 argb = uwp_elem_has_brush_argb( impl ) ? uwp_elem_brush_argb( impl ) : 0;
    if (!out) return E_POINTER;
    out->A = (BYTE)((argb >> 24) & 0xff);
    out->R = (BYTE)((argb >> 16) & 0xff);
    out->G = (BYTE)((argb >> 8) & 0xff);
    out->B = (BYTE)(argb & 0xff);
    return S_OK;
}
static HRESULT WINAPI uwp_scb_put_Color( void *iface, Color val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa)
    {
        sa->brush_argb = ((UINT32)val.A << 24) | ((UINT32)val.R << 16) | ((UINT32)val.G << 8) | val.B;
        sa->has_brush_argb = TRUE;
    }
    return S_OK;
}
const void *uwp_scb_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_scb_get_Color,
    [7] = uwp_scb_put_Color,
    [8 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_brush_get_Opacity( void *iface, double *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (val) *val = uwp_elem_brush_opacity( impl );
    return S_OK;
}
static HRESULT WINAPI uwp_brush_put_Opacity( void *iface, double val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) sa->brush_opacity = val;
    return S_OK;
}
const void *uwp_brush_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_brush_get_Opacity,
    [7] = uwp_brush_put_Opacity,
    [8 ... 15] = uwp_generic_noop,
};

const void *uwp_image_brush_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_img_get_Source,        /* get_ImageSource */
    [7] = uwp_img_put_Source,        /* put_ImageSource */
    [8] = uwp_ui_event_add,          /* add_ImageFailed */
    [9] = uwp_generic_noop,          /* remove_ImageFailed */
    [10] = uwp_img_add_ImageOpened,    /* add_ImageOpened */
    [11] = uwp_img_remove_ImageOpened, /* remove_ImageOpened */
    [12 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_tile_get_AlignmentX( void *iface, int *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->style_anim) ? impl->style_anim->tile_align_x : 1;
    return S_OK;
}
static HRESULT WINAPI uwp_tile_put_AlignmentX( void *iface, int val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) sa->tile_align_x = val;
    return S_OK;
}
static HRESULT WINAPI uwp_tile_get_AlignmentY( void *iface, int *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->style_anim) ? impl->style_anim->tile_align_y : 1;
    return S_OK;
}
static HRESULT WINAPI uwp_tile_put_AlignmentY( void *iface, int val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) sa->tile_align_y = val;
    return S_OK;
}
const void *uwp_tile_brush_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_tile_get_AlignmentX,
    [7] = uwp_tile_put_AlignmentX,
    [8] = uwp_tile_get_AlignmentY,
    [9] = uwp_tile_put_AlignmentY,
    [10] = uwp_img_get_Stretch,
    [11] = uwp_img_put_Stretch,
    [12 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_gb_get_SpreadMethod( void *iface, int *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->style_anim) ? impl->style_anim->grad_spread_method : 0;
    return S_OK;
}
static HRESULT WINAPI uwp_gb_put_SpreadMethod( void *iface, int val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) sa->grad_spread_method = val;
    return S_OK;
}
static HRESULT WINAPI uwp_gb_get_MappingMode( void *iface, int *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->style_anim) ? impl->style_anim->grad_mapping_mode : 1;
    return S_OK;
}
static HRESULT WINAPI uwp_gb_put_MappingMode( void *iface, int val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) sa->grad_mapping_mode = val;
    return S_OK;
}
static HRESULT WINAPI uwp_gb_get_ColorInterpolationMode( void *iface, int *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->style_anim) ? impl->style_anim->grad_color_interp : 1;
    return S_OK;
}
static HRESULT WINAPI uwp_gb_put_ColorInterpolationMode( void *iface, int val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) sa->grad_color_interp = val;
    return S_OK;
}
static HRESULT WINAPI uwp_gb_get_GradientStops( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl) return S_OK;
    sa = uwp_elem_ensure_style_anim( impl );
    if (!sa) return E_OUTOFMEMORY;
    if (!sa->gradient_stops_coll)
    {
        uwp_vec_create( impl, &sa->gradient_stops_coll );
        if (sa->gradient_stops_coll)
        {
            struct uwp_vec_view *v = CONTAINING_RECORD( sa->gradient_stops_coll, struct uwp_vec_view, IInspectable_iface );
            v->runtime_class = L"Windows.UI.Xaml.Media.GradientStopCollection";
        }
    }
    *out = sa->gradient_stops_coll;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static HRESULT WINAPI uwp_gb_put_GradientStops( void *iface, IInspectable *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (!sa) return S_OK;
    if (sa->gradient_stops_coll != val)
    {
        if (sa->gradient_stops_coll) IInspectable_Release( sa->gradient_stops_coll );
        sa->gradient_stops_coll = val;
        if (val) IInspectable_AddRef( val );
    }
    uwp_invalidate_window();
    return S_OK;
}
const void *uwp_grad_brush_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_gb_get_SpreadMethod,
    [7] = uwp_gb_put_SpreadMethod,
    [8] = uwp_gb_get_MappingMode,
    [9] = uwp_gb_put_MappingMode,
    [10] = uwp_gb_get_ColorInterpolationMode,
    [11] = uwp_gb_put_ColorInterpolationMode,
    [12] = uwp_gb_get_GradientStops,
    [13] = uwp_gb_put_GradientStops,
    [14 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_lgb_get_StartPoint( void *iface, struct __x_ABI_CWindows_CFoundation_CPoint *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    out->X = (impl && impl->style_anim) ? impl->style_anim->grad_start_x : 0.0f;
    out->Y = (impl && impl->style_anim) ? impl->style_anim->grad_start_y : 0.0f;
    return S_OK;
}
static HRESULT WINAPI uwp_lgb_put_StartPoint( void *iface, struct __x_ABI_CWindows_CFoundation_CPoint val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) { sa->grad_start_x = val.X; sa->grad_start_y = val.Y; uwp_invalidate_window(); }
    return S_OK;
}
static HRESULT WINAPI uwp_lgb_get_EndPoint( void *iface, struct __x_ABI_CWindows_CFoundation_CPoint *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    out->X = (impl && impl->style_anim) ? impl->style_anim->grad_end_x : 1.0f;
    out->Y = (impl && impl->style_anim) ? impl->style_anim->grad_end_y : 1.0f;
    return S_OK;
}
static HRESULT WINAPI uwp_lgb_put_EndPoint( void *iface, struct __x_ABI_CWindows_CFoundation_CPoint val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) { sa->grad_end_x = val.X; sa->grad_end_y = val.Y; uwp_invalidate_window(); }
    return S_OK;
}
const void *uwp_lgb_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_lgb_get_StartPoint,
    [7] = uwp_lgb_put_StartPoint,
    [8] = uwp_lgb_get_EndPoint,
    [9] = uwp_lgb_put_EndPoint,
    [10 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_gs_get_Offset( void *iface, double *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->style_anim) ? impl->style_anim->grad_stop_offset : 0.0;
    return S_OK;
}
static HRESULT WINAPI uwp_gs_put_Offset( void *iface, double val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) { sa->grad_stop_offset = val; uwp_invalidate_window(); }
    return S_OK;
}
const void *uwp_grad_stop_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_scb_get_Color,
    [7] = uwp_scb_put_Color,
    [8] = uwp_gs_get_Offset,
    [9] = uwp_gs_put_Offset,
    [10 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_pg_get_FillRule( void *iface, int *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (out) *out = (impl && impl->style_anim) ? impl->style_anim->fill_rule : 0;
    return S_OK;
}
static HRESULT WINAPI uwp_pg_put_FillRule( void *iface, int val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) sa->fill_rule = val;
    return S_OK;
}
static HRESULT WINAPI uwp_pg_get_Figures( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl) return S_OK;
    sa = uwp_elem_ensure_style_anim( impl );
    if (!sa) return E_OUTOFMEMORY;
    if (!sa->figures_coll)
    {
        uwp_vec_create( impl, &sa->figures_coll );
        if (sa->figures_coll)
        {
            struct uwp_vec_view *v = CONTAINING_RECORD( sa->figures_coll, struct uwp_vec_view, IInspectable_iface );
            v->runtime_class = L"Windows.UI.Xaml.Media.PathFigureCollection";
        }
    }
    *out = sa->figures_coll;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static HRESULT WINAPI uwp_pg_put_Figures( void *iface, IInspectable *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (!sa) return S_OK;
    if (sa->figures_coll != val)
    {
        if (sa->figures_coll) IInspectable_Release( sa->figures_coll );
        sa->figures_coll = val;
        if (val) IInspectable_AddRef( val );
    }
    return S_OK;
}
const void *uwp_path_geom_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_pg_get_FillRule,
    [7] = uwp_pg_put_FillRule,
    [8] = uwp_pg_get_Figures,
    [9] = uwp_pg_put_Figures,
    [10 ... 15] = uwp_generic_noop,
};
const void *uwp_path_geom_f2_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_pg_get_Figures,
    [7] = uwp_pg_put_Figures,
    [8] = uwp_pg_get_FillRule,
    [9] = uwp_pg_put_FillRule,
    [10 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_scale_get_CenterX( void *iface, double *val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFrame3_iface );
    if (!val) return E_POINTER;
    *val = (impl && impl->style_anim) ? impl->style_anim->center_x : 0.0;
    return S_OK;
}
static HRESULT WINAPI uwp_scale_put_CenterX( void *iface, double val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFrame3_iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) sa->center_x = val;
    return S_OK;
}
static HRESULT WINAPI uwp_scale_get_CenterY( void *iface, double *val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFrame3_iface );
    if (!val) return E_POINTER;
    *val = (impl && impl->style_anim) ? impl->style_anim->center_y : 0.0;
    return S_OK;
}
static HRESULT WINAPI uwp_scale_put_CenterY( void *iface, double val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFrame3_iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) sa->center_y = val;
    return S_OK;
}
static HRESULT WINAPI uwp_scale_get_ScaleX( void *iface, double *val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFrame3_iface );
    if (!val) return E_POINTER;
    *val = (impl && impl->style_anim) ? impl->style_anim->scale_x : 1.0;
    return S_OK;
}
static HRESULT WINAPI uwp_scale_put_ScaleX( void *iface, double val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFrame3_iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) sa->scale_x = val;
    return S_OK;
}
static HRESULT WINAPI uwp_scale_get_ScaleY( void *iface, double *val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFrame3_iface );
    if (!val) return E_POINTER;
    *val = (impl && impl->style_anim) ? impl->style_anim->scale_y : 1.0;
    return S_OK;
}
static HRESULT WINAPI uwp_scale_put_ScaleY( void *iface, double val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFrame3_iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) sa->scale_y = val;
    return S_OK;
}
const void *uwp_scale_transform_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_scale_get_CenterX,
    [7] = uwp_scale_put_CenterX,
    [8] = uwp_scale_get_CenterY,
    [9] = uwp_scale_put_CenterY,
    [10] = uwp_scale_get_ScaleX,
    [11] = uwp_scale_put_ScaleX,
    [12] = uwp_scale_get_ScaleY,
    [13] = uwp_scale_put_ScaleY,
    [14 ... 15] = uwp_generic_noop,
};

struct uwp_xaml_matrix
{
    double m11, m12, m21, m22, offset_x, offset_y;
};

static HRESULT WINAPI uwp_tg_get_Value( void *iface, struct uwp_xaml_matrix *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFrame3_iface );
    struct uwp_xaml_matrix m = { 1.0, 0.0, 0.0, 1.0, 0.0, 0.0 };

    if (!out) return E_POINTER;
    if (impl && impl->children_coll)
    {
        typedef HRESULT (WINAPI *fn_get_Size)(void *, UINT32 *);
        typedef HRESULT (WINAPI *fn_GetAt)(void *, UINT32, IInspectable **);
        void **vt = *(void ***)impl->children_coll;
        UINT32 count = 0, i;
        if (SUCCEEDED(((fn_get_Size)vt[7])( impl->children_coll, &count )))
        {
            for (i = 0; i < count; i++)
            {
                IInspectable *item = NULL;
                if (SUCCEEDED(((fn_GetAt)vt[6])( impl->children_coll, i, &item )) && item)
                {
                    struct uwp_element *ch = uwp_elem_from_any( item );
                    if (ch && ch->style_anim && ch->style_anim->has_matrix)
                    {
                        const double *b = ch->style_anim->matrix;
                        struct uwp_xaml_matrix next;
                        next.m11 = m.m11 * b[0] + m.m12 * b[2];
                        next.m12 = m.m11 * b[1] + m.m12 * b[3];
                        next.m21 = m.m21 * b[0] + m.m22 * b[2];
                        next.m22 = m.m21 * b[1] + m.m22 * b[3];
                        next.offset_x = m.offset_x * b[0] + m.offset_y * b[2] + b[4];
                        next.offset_y = m.offset_x * b[1] + m.offset_y * b[3] + b[5];
                        m = next;
                    }
                    IInspectable_Release( item );
                }
            }
        }
    }
    *out = m;
    return S_OK;
}

const void *uwp_transform_group_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_panel_get_Children,
    [7] = uwp_tg_get_Value,
    [8] = uwp_tg_get_Value,
    [9 ... 15] = uwp_generic_noop,
};

static HRESULT WINAPI uwp_mt_get_Matrix( void *iface, struct uwp_xaml_matrix *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFrame3_iface );
    if (!out) return E_POINTER;
    if (impl && impl->style_anim && impl->style_anim->has_matrix)
    {
        out->m11 = impl->style_anim->matrix[0];
        out->m12 = impl->style_anim->matrix[1];
        out->m21 = impl->style_anim->matrix[2];
        out->m22 = impl->style_anim->matrix[3];
        out->offset_x = impl->style_anim->matrix[4];
        out->offset_y = impl->style_anim->matrix[5];
    }
    else
    {
        out->m11 = 1.0; out->m12 = 0.0;
        out->m21 = 0.0; out->m22 = 1.0;
        out->offset_x = 0.0; out->offset_y = 0.0;
    }
    return S_OK;
}

static HRESULT WINAPI uwp_mt_put_Matrix( void *iface, const struct uwp_xaml_matrix *val )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IFrame3_iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa && val)
    {
        sa->matrix[0] = val->m11;
        sa->matrix[1] = val->m12;
        sa->matrix[2] = val->m21;
        sa->matrix[3] = val->m22;
        sa->matrix[4] = val->offset_x;
        sa->matrix[5] = val->offset_y;
        sa->has_matrix = TRUE;
    }
    return S_OK;
}

const void *uwp_matrix_transform_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_mt_get_Matrix,
    [7] = uwp_mt_put_Matrix,
    [8 ... 15] = uwp_generic_noop,
};
