/* WinRT WinUI 3 Generic XAML Element & Control Factory Implementation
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

#include "private.h"
#include "weakreference.h"

#include "wine/exception.h"
#include "uwp_private.h"
#include "winui_private.h"
#include "frame_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

/* WinUI3 (Microsoft.UI.Xaml.Controls.Grid) interface versions asked by the
 * .NET 8 projection when casting RootVisual children to Grid / app views. */
static const GUID IID_IGrid_WinUI2 =
    { 0x94ea2b94, 0xe9cc, 0x49e0, { 0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90 } };
static const GUID IID_IView_IV1 =
    { 0x9e5f3ed0, 0xcf1c, 0x5d38, { 0x83, 0x2c, 0xac, 0xea, 0x61, 0x64, 0xbf, 0x5c } };
static const GUID IID_IView_IV2 =
    { 0x90c71c29, 0xa9b5, 0x5267, { 0xa5, 0xad, 0x8b, 0x75, 0x67, 0x36, 0x31, 0x7c } };
static const GUID IID_IUIElementProtected_WinUI3 =
    { 0x8f69b9e9, 0x1f00, 0x5834, { 0x9b, 0xf1, 0xa9, 0x25, 0x7b, 0xed, 0x39, 0xf0 } };
static const GUID IID_IImage =
    { 0x220d3d8d, 0x66de, 0x53a1, { 0xa2, 0x15, 0xba, 0x9c, 0x16, 0x55, 0x65, 0xab } };
static const GUID IID_IUIElementOverrides =
    { 0x9034f41e, 0xab7b, 0x59e7, { 0x81, 0x68, 0x50, 0xde, 0x6b, 0x68, 0x9d, 0xde } };
static const GUID IID_IFrameworkElementOverrides =
    { 0xffc6fd98, 0xf38c, 0x5904, { 0x9c, 0xe4, 0x97, 0xa3, 0x42, 0x7c, 0xf4, 0xba } };
static const GUID IID_IRectangle =
    { 0xbf7d30b9, 0x152c, 0x556e, { 0x9f, 0x10, 0xd0, 0xb7, 0xeb, 0xa4, 0xe5, 0x2f } };
static const GUID IID_IShape =
    { 0x9941aad3, 0x6af2, 0x5ba2, { 0x90, 0x85, 0x85, 0x06, 0xd5, 0xf2, 0x48, 0x5e } };
static const GUID IID_IViewbox =
    { 0x510683e8, 0xd0fe, 0x5ef4, { 0x85, 0xbd, 0xe1, 0x13, 0x10, 0x76, 0xac, 0x22 } };
static const GUID IID_ITextBlock =
    { 0x1ac8d84f, 0x392c, 0x5c7e, { 0x83, 0xf5, 0xa5, 0x3e, 0x3b, 0xf0, 0xab, 0xb0 } };
static const GUID IID_ISolidColorBrush_WinUI3 =
    { 0xb3865c31, 0x37c8, 0x55c1, { 0x8a, 0x72, 0xd4, 0x1c, 0x67, 0x64, 0x2e, 0x2a } };

/* Generic XAML control / element (Grid, RowDefinition, ColumnDefinition, ContentControl, Image, WebView2) */
static HRESULT WINAPI xaml_ConnectFromTrackerSource( void *iface, void *source );
static HRESULT WINAPI xaml_AddRefFromTrackerSource( void *iface );
static HRESULT WINAPI xaml_ReleaseFromTrackerSource( void *iface );

static const GUID IID_IWebView2_g =
    { 0x2b2c76c2, 0x997c, 0x5069, { 0xa8, 0xf0, 0x9b, 0x84, 0xcd, 0x7e, 0x62, 0x4b } };
static const GUID IID_IWebView22_g =
    { 0x560c5eed, 0x3e7a, 0x51e4, { 0xb1, 0x4f, 0x10, 0x7b, 0xa0, 0x2b, 0x89, 0xbe } };
static const GUID IID_IWebView2IV1_g =
    { 0xaf86e2e0, 0xb12d, 0x4c6a, { 0x9c, 0x5a, 0xd7, 0xaa, 0x65, 0x10, 0x1e, 0x90 } };


extern struct xaml_element *impl_from_element( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_element, IInspectable_iface );
}
static inline struct xaml_element *impl_from_IPanel( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_element, IPanel_iface );
}
extern struct xaml_element *impl_from_IDependencyObject( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_element, IDependencyObject_iface );
}

/* Face-safe GetRuntimeClassName mappers: a vtbl installed on a non-base
 * IInspectable member must map through that member, else impl_from_element
 * reads class_name past the struct end (WA ucrtbase+0x48cd8 wcslen(3) AV:
 * the app's C#/WinRT RCW called GetRuntimeClassName on the IUIElement face
 * and our raw slot 4 handed back a garbage pointer for wcslen). */
#define DEFINE_ELEMENT_FACE_RC( name, member ) \
    static HRESULT WINAPI name( IInspectable *iface, HSTRING *name_arg ) \
    { \
        struct xaml_element *impl = CONTAINING_RECORD( iface, struct xaml_element, member ); \
        return element_GetRuntimeClassName( &impl->IInspectable_iface, name_arg ); \
    }

DEFINE_ELEMENT_FACE_RC( element_grid_face_GetRuntimeClassName, IGrid_iface )
DEFINE_ELEMENT_FACE_RC( element_cc_face_GetRuntimeClassName, IContentControl_iface )
DEFINE_ELEMENT_FACE_RC( element_rowdef_face_GetRuntimeClassName, IRowDefinition_iface )
DEFINE_ELEMENT_FACE_RC( element_coldef_face_GetRuntimeClassName, IColumnDefinition_iface )

HRESULT WINAPI element_QueryInterface( IInspectable *iface, REFIID iid, void **out );
HRESULT WINAPI element_GetRuntimeClassName( IInspectable *iface, HSTRING *name );
ULONG WINAPI element_AddRef( IInspectable *iface );
ULONG WINAPI element_Release( IInspectable *iface );

static HRESULT WINAPI element_panel_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct xaml_element *impl = impl_from_IPanel( iface );
    return element_QueryInterface( &impl->IInspectable_iface, iid, out );
}
static ULONG WINAPI element_panel_AddRef( IInspectable *iface )
{
    struct xaml_element *impl = impl_from_IPanel( iface );
    return element_AddRef( &impl->IInspectable_iface );
}
static ULONG WINAPI element_panel_Release( IInspectable *iface )
{
    struct xaml_element *impl = impl_from_IPanel( iface );
    return element_Release( &impl->IInspectable_iface );
}

HRESULT WINAPI element_wv2_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct xaml_element *impl = impl_from_IWebView2( iface );
    return element_QueryInterface( &impl->IInspectable_iface, iid, out );
}
ULONG WINAPI element_wv2_AddRef( IInspectable *iface )
{
    struct xaml_element *impl = impl_from_IWebView2( iface );
    return element_AddRef( &impl->IInspectable_iface );
}
ULONG WINAPI element_wv2_Release( IInspectable *iface )
{
    struct xaml_element *impl = impl_from_IWebView2( iface );
    return element_Release( &impl->IInspectable_iface );
}

HRESULT WINAPI element_wv22_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct xaml_element *impl = impl_from_IWebView22( iface );
    return element_QueryInterface( &impl->IInspectable_iface, iid, out );
}
ULONG WINAPI element_wv22_AddRef( IInspectable *iface )
{
    struct xaml_element *impl = impl_from_IWebView22( iface );
    return element_AddRef( &impl->IInspectable_iface );
}
ULONG WINAPI element_wv22_Release( IInspectable *iface )
{
    struct xaml_element *impl = impl_from_IWebView22( iface );
    return element_Release( &impl->IInspectable_iface );
}

HRESULT WINAPI element_wv2_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    struct xaml_element *impl = impl_from_IWebView2( iface );
    return element_GetRuntimeClassName( &impl->IInspectable_iface, name );
}
HRESULT WINAPI element_wv22_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    struct xaml_element *impl = impl_from_IWebView22( iface );
    return element_GetRuntimeClassName( &impl->IInspectable_iface, name );
}

struct xaml_weak_ref
{
    IUnknown IWeakReference_iface;
    LONG ref;
    IInspectable *target;
};

/* Phase D10a: the weak-ref object runs QI/refcount through a trailing flat
 * winrt_object.h core behind the unchanged xaml_weak_ref layout.  The single
 * flat slot is IWeakReference at slot 0; the historical arms serve
 * IUnknown/IWeakReference/IAgileObject and decline IInspectable as well as
 * IReferenceTracker (no tracker arm, no combase resolver), so those two are
 * reject_iids and the object carries no tracker hook. */
struct xaml_weak_ref_ext
{
    struct xaml_weak_ref wr;
    struct winrt_obj core;
};

static void WINAPI weak_ref_destroy( struct winrt_obj *obj )
{
    struct xaml_weak_ref_ext *ext = CONTAINING_RECORD( obj, struct xaml_weak_ref_ext, core );
    free( ext );
}

static const GUID * const weak_ref_reject_iids[] =
{
    &IID_IInspectable,
    &IID_IReferenceTracker_wine,
};

static const struct winrt_flat_face_entry weak_ref_faces[] =
{
    { &IID_IWeakReference, offsetof( struct xaml_weak_ref, IWeakReference_iface ) },
};

static const struct winrt_type weak_ref_type =
{
    "Windows.UI.Xaml.WeakReference",
    NULL,   /* faces: unused for flat types */
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,   /* activate */
    weak_ref_destroy,
    weak_ref_reject_iids,
    ARRAY_SIZE( weak_ref_reject_iids ),
    weak_ref_faces,
    ARRAY_SIZE( weak_ref_faces ),
};

static inline struct xaml_weak_ref *impl_from_weak_ref( IUnknown *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_weak_ref, IWeakReference_iface );
}

static inline struct xaml_weak_ref_ext *weak_ref_ext_from_iface( IUnknown *iface )
{
    return CONTAINING_RECORD( impl_from_weak_ref( iface ), struct xaml_weak_ref_ext, wr );
}

static HRESULT WINAPI weak_ref_QueryInterface( IUnknown *iface, REFIID iid, void **out )
{
    struct xaml_weak_ref_ext *ext = weak_ref_ext_from_iface( iface );
    return winrt_obj_qi( &ext->core, iface, iid, out );
}

static ULONG WINAPI weak_ref_AddRef( IUnknown *iface )
{
    struct xaml_weak_ref_ext *ext = weak_ref_ext_from_iface( iface );
    return winrt_obj_addref( &ext->core );
}

static ULONG WINAPI weak_ref_Release( IUnknown *iface )
{
    struct xaml_weak_ref_ext *ext = weak_ref_ext_from_iface( iface );
    return winrt_obj_release( &ext->core );
}

static HRESULT WINAPI weak_ref_Resolve( IUnknown *iface, REFIID iid, IInspectable **out )
{
    struct xaml_weak_ref *w = impl_from_weak_ref( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (!w->target) return S_OK;
    return IInspectable_QueryInterface( w->target, iid, (void **)out );
}

static const void *weak_ref_vtbl[] =
{
    weak_ref_QueryInterface,
    weak_ref_AddRef,
    weak_ref_Release,
    weak_ref_Resolve,
};

static struct xaml_weak_ref_ext *weak_ref_create( IInspectable *target )
{
    struct xaml_weak_ref_ext *ext;

    if (!(ext = calloc( 1, sizeof(*ext) ))) return NULL;
    ext->wr.IWeakReference_iface.lpVtbl = (const IUnknownVtbl *)weak_ref_vtbl;
    ext->wr.ref = 1;
    ext->wr.target = target;
    winrt_obj_init_flat_refs( &ext->core, &weak_ref_type, &ext->wr, 1 );
    return ext;
}

static inline struct xaml_element *impl_from_weak_src( IUnknown *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_element, IWeakReferenceSource_iface );
}

static HRESULT WINAPI weak_src_QueryInterface( IUnknown *iface, REFIID iid, void **out )
{
    struct xaml_element *impl = impl_from_weak_src( iface );
    return element_QueryInterface( &impl->IInspectable_iface, iid, out );
}

static ULONG WINAPI weak_src_AddRef( IUnknown *iface )
{
    struct xaml_element *impl = impl_from_weak_src( iface );
    return element_AddRef( &impl->IInspectable_iface );
}

static ULONG WINAPI weak_src_Release( IUnknown *iface )
{
    struct xaml_element *impl = impl_from_weak_src( iface );
    return element_Release( &impl->IInspectable_iface );
}

static HRESULT WINAPI weak_src_GetWeakReference( IUnknown *iface, IUnknown **out )
{
    struct xaml_element *impl = impl_from_weak_src( iface );
    if (!out) return E_POINTER;
    if (!impl->weak_ref)
    {
        struct xaml_weak_ref_ext *ext =
            weak_ref_create( impl->outer ? impl->outer : &impl->IInspectable_iface );
        if (!ext) { *out = NULL; return E_OUTOFMEMORY; }
        if (InterlockedCompareExchangePointer( (void *volatile *)&impl->weak_ref, &ext->wr, NULL ) != NULL)
            free( ext );
    }
    *out = &impl->weak_ref->IWeakReference_iface;
    IUnknown_AddRef( *out );
    return S_OK;
}

const void *weak_src_vtbl[] =
{
    weak_src_QueryInterface,
    weak_src_AddRef,
    weak_src_Release,
    weak_src_GetWeakReference,
};

HRESULT WINAPI element_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct xaml_element *impl = impl_from_element( iface );

    if (!out) return E_POINTER;

    TRACE( "element_QueryInterface(%p vt=%p, %s, class=%s)\n", iface, iface->lpVtbl, debugstr_guid( iid ), debugstr_w( impl->class_name ) );

    if (IsEqualGUID( iid, &IID_IWeakReferenceSource ))
    {
        *out = &impl->IWeakReferenceSource_iface;
        element_AddRef( iface );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IDependencyObject_UWP ) ||
        IsEqualGUID( iid, &IID_IDependencyObject_WinUI ))
    {
        *out = &impl->IDependencyObject_iface;
        element_AddRef( iface );
        return S_OK;
    }

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }

    if (IsEqualGUID( iid, &IID_IReferenceTracker ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget_WinUI ) ||
        IsEqualGUID( iid, &IID_IMarshal ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }

    if (impl->is_webview)
    {
        if (IsEqualGUID( iid, &IID_IWebView2_g ))
        {
            /* WinUI3 WebView2 IV1/IV2: serve the real IWebView2 vtbl, not the
             * generic element slots (r100: get_double outs AV webview calls). */
            *out = &impl->IWebView2_iface;
            element_AddRef( iface );
            return S_OK;
        }
        if (IsEqualGUID( iid, &IID_IWebView22_g ) ||
            IsEqualGUID( iid, &IID_IWebView2IV1_g ))
        {
            *out = &impl->IWebView22_iface;
            element_AddRef( iface );
            return S_OK;
        }
    }

    if (IsEqualGUID( iid, &IID_IUIElement_UWP ) ||
        IsEqualGUID( iid, &IID_IUIElement_WinUI ) ||
        IsEqualGUID( iid, &IID_IUIElementProtected_WinUI3 ))
    {
        *out = &impl->IUIElement_iface;
        element_AddRef( &impl->IInspectable_iface );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPanel ))
    {
        *out = &impl->IPanel_iface;
        element_AddRef( &impl->IInspectable_iface );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IGrid ) ||
        IsEqualGUID( iid, &IID_IGrid_WinUI2 ) ||
        IsEqualGUID( iid, &IID_IView_IV1 ) ||
        IsEqualGUID( iid, &IID_IView_IV2 ) ||
        IsEqualGUID( iid, &IID_ICanvas ) ||
        IsEqualGUID( iid, &IID_IStackPanel ) ||
        IsEqualGUID( iid, &IID_IContentControl_UWP ) ||
        IsEqualGUID( iid, &IID_IContentControl_WinUI ) ||
        IsEqualGUID( iid, &IID_IUserControl ) ||
        IsEqualGUID( iid, &IID_IBorder ) ||
        IsEqualGUID( iid, &IID_IButton ) ||
        IsEqualGUID( iid, &IID_IButtonBase ) ||
        IsEqualGUID( iid, &IID_IRowDefinition ) ||
        IsEqualGUID( iid, &IID_IColumnDefinition ) ||
        IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IControl_g ) ||
        IsEqualGUID( iid, &IID_IControl_WinUI ) ||
        IsEqualGUID( iid, &IID_IDependencyObject_UWP ) ||
        IsEqualGUID( iid, &IID_IDependencyObject_WinUI ) ||
        IsEqualGUID( iid, &IID_IUIElementOverrides ) ||
        IsEqualGUID( iid, &IID_IFrameworkElementOverrides ) ||
        IsEqualGUID( iid, &IID_IImage ) ||
        IsEqualGUID( iid, &IID_IRectangle ) ||
        IsEqualGUID( iid, &IID_IShape ) ||
        IsEqualGUID( iid, &IID_IViewbox ) ||
        IsEqualGUID( iid, &IID_IDataTemplate_UWP ) ||
        IsEqualGUID( iid, &IID_IProgressRing ) ||
        IsEqualGUID( iid, &IID_IImage_WinUI ) ||
        IsEqualGUID( iid, &IID_IStyle ) ||
        IsEqualGUID( iid, &IID_IBrush_UWP ) ||
        IsEqualGUID( iid, &IID_ISolidColorBrush_UWP ) ||
        IsEqualGUID( iid, &IID_ISolidColorBrush_WinUI3 ) ||
        IsEqualGUID( iid, &IID_IRoutedEventArgs_WinUI3 ) ||
        IsEqualGUID( iid, &IID_IStyle_UWP ))
    {
        *out = &impl->IInspectable_iface;
        element_AddRef( &impl->IInspectable_iface );
        return S_OK;
    }

    {
        static const GUID IID_IStoryboard_WinUI3 =
            { 0x04d41bb3, 0x8721, 0x519e, { 0x8e, 0x53, 0xfb, 0x8b, 0x34, 0x92, 0x03, 0x05 } };
        static const GUID IID_IProgressBar_WinUI =
            { 0x87555c8c, 0x0aaf, 0x52c1, { 0x83, 0x90, 0x0d, 0xb1, 0x7f, 0x40, 0x43, 0x8e } };
        static const GUID IID_IListView_WinUI =
            { 0xf6015db1, 0xdf63, 0x52fd, { 0xa1, 0x64, 0x0d, 0xf4, 0x47, 0x15, 0xee, 0x0a } };
        static const GUID IID_IRun_WinUI =
            { 0x1f905239, 0x37cb, 0x590b, { 0x91, 0x32, 0x3f, 0xfb, 0x77, 0x41, 0x90, 0x6e } };
        static const GUID IID_IFlyout_WinUI =
            { 0xd4a1eb7d, 0x59b8, 0x5df9, { 0x87, 0xc3, 0xbd, 0x5e, 0x38, 0x56, 0x92, 0x3f } };
        static const GUID IID_IControl_UWP_compat =
            { 0xa8912263, 0x2951, 0x4f58, { 0xa9, 0xc5, 0x5a, 0x13, 0x4e, 0xaa, 0x7f, 0x07 } };
        static const GUID IID_IColumnDefinition_UWP_compat =
            { 0xf7f1b229, 0xf024, 0x467f, { 0x97, 0x0a, 0x7e, 0x70, 0x56, 0x15, 0xdb, 0x7b } };
        static const GUID IID_IRowDefinition_UWP_compat =
            { 0x4abae829, 0xd80c, 0x4a5e, { 0xa4, 0x8c, 0xf8, 0xb3, 0xd3, 0xb6, 0x53, 0x3d } };
        static const GUID IID_IGrid_WinUI3 =
            { 0xc4496219, 0x9014, 0x58a1, { 0xb4, 0xad, 0xc5, 0x04, 0x49, 0x13, 0xa5, 0xbb } };
        static const GUID IID_ICheckBox_WinUI =
            { 0xc5830000, 0x4c9d, 0x5fdd, { 0x93, 0x46, 0x67, 0x4c, 0x71, 0xcd, 0x80, 0xc5 } };
        static const GUID IID_IHyperlinkButton_WinUI =
            { 0x6dbee605, 0x8df0, 0x50cc, { 0x9a, 0x42, 0x25, 0x0e, 0xb1, 0x38, 0xf0, 0xc6 } };
        static const GUID IID_IScrollViewer_WinUI =
            { 0x1dc28c2e, 0x996c, 0x5394, { 0x89, 0xc3, 0x4d, 0xc6, 0x56, 0xb4, 0xad, 0x46 } };
        static const GUID IID_IBrush_WinUI =
            { 0x2de3cb83, 0x1329, 0x5679, { 0x88, 0xf8, 0xc8, 0x22, 0xbc, 0x54, 0x42, 0xcb } };
        static const GUID IID_IUserControl_WinUI =
            { 0xab8a0a51, 0x44cf, 0x5337, { 0xad, 0x77, 0x8e, 0xda, 0x17, 0x95, 0xe9, 0xf6 } };
        static const GUID IID_IWindow_WinUI =
            { 0x61f0ec79, 0x5d52, 0x56b5, { 0x86, 0xfb, 0x40, 0xfa, 0x4a, 0xf2, 0x88, 0xb0 } };
        static const GUID IID_IControlOverrides_WinUI =
            { 0x5c750339, 0x1789, 0x5095, { 0xa2, 0x14, 0xdd, 0x9d, 0x05, 0x64, 0xe5, 0x79 } };
        if (IsEqualGUID( iid, &IID_IStoryboard_WinUI3 ) ||
            IsEqualGUID( iid, &IID_IBrush_WinUI ) ||
            IsEqualGUID( iid, &IID_IProgressBar_WinUI ) ||
            IsEqualGUID( iid, &IID_IListView_WinUI ) ||
            IsEqualGUID( iid, &IID_IRun_WinUI ) ||
            IsEqualGUID( iid, &IID_IFlyout_WinUI ) ||
            IsEqualGUID( iid, &IID_IControl_UWP_compat ) ||
            IsEqualGUID( iid, &IID_IColumnDefinition_UWP_compat ) ||
            IsEqualGUID( iid, &IID_IRowDefinition_UWP_compat ) ||
            IsEqualGUID( iid, &IID_IGrid_WinUI3 ) ||
            IsEqualGUID( iid, &IID_ICheckBox_WinUI ) ||
            IsEqualGUID( iid, &IID_IHyperlinkButton_WinUI ) ||
            IsEqualGUID( iid, &IID_IScrollViewer_WinUI ) ||
            IsEqualGUID( iid, &IID_IUserControl_WinUI ) ||
            IsEqualGUID( iid, &IID_IWindow_WinUI ) ||
            IsEqualGUID( iid, &IID_IControlOverrides_WinUI ))
        {
            *out = &impl->IInspectable_iface;
            element_AddRef( &impl->IInspectable_iface );
            return S_OK;
        }
    }

    if (IsEqualGUID( iid, &IID_IFrameworkElement_UWP ) ||
        IsEqualGUID( iid, &IID_IFrameworkElement_WinUI ))
    {
        *out = &impl->IFrameworkElement_iface;
        element_AddRef( &impl->IInspectable_iface );
        return S_OK;
    }

    {
        static const GUID IID_IRichTextBlock_WinUI =
            { 0xd766e4db, 0xa684, 0x50b7, { 0xa2, 0x02, 0xc8, 0xe9, 0x1f, 0xa2, 0x6f, 0xf3 } };
        if (IsEqualGUID( iid, &IID_ITextBlock ) ||
            IsEqualGUID( iid, &IID_IRichTextBlock_WinUI ))
        {
            *out = &impl->ITextBlock_iface;
            element_AddRef( &impl->IInspectable_iface );
            return S_OK;
        }
    }

    if (IsEqualGUID( iid, &IID_IDCompositionVisual ) ||
        IsEqualGUID( iid, &IID_IDCompositionVisual2 ))
    {
        if (impl->visual)
        {
            *out = impl->visual;
            IDCompositionVisual_AddRef( impl->visual );
            return S_OK;
        }
    }

    if (IsEqualGUID( iid, &IID_IComponentConnector_WinUI ) ||
        IsEqualGUID( iid, &IID_IComponentConnector_UWP_g ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }

    TRACE( "element_QueryInterface %s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

ULONG WINAPI element_AddRef( IInspectable *iface )
{
    struct xaml_element *impl = impl_from_element( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "element_AddRef iface %p ref %lu\n", iface, ref );
    return ref;
}

ULONG WINAPI element_Release( IInspectable *iface )
{
    struct xaml_element *impl = impl_from_element( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        /* Leak-keep elements: the .NET 8 ComWrappers RCW caches the native
         * iface and QIs it after our ref drains (r100-r106 stale-iface AV in
         * element_QueryInterface via coreclr thunk). Tree is app-lifetime. */
        TRACE( "element_Release iface %p ref 0 (leak-kept)\n", iface );
        InterlockedIncrement( &impl->ref );
        return 1;
    }
    return ref;
}

HRESULT WINAPI element_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    /* w125: return the element's REAL face set.  .NET Native interop caches
     * RCW projected casts from IInspectable::GetIids; the old hardcoded
     * 3-IID stub {IReferenceTracker, IWeakReferenceSource, IGrid} made every
     * real projected cast fail E_NOINTERFACE without a single QI. */
    struct xaml_element *impl = impl_from_element( iface );
    static const GUID IID_IUIElementProtected_WinUI3 =
        { 0x8f69b9e9, 0x1f00, 0x5834, { 0x9b, 0xf1, 0xa9, 0x25, 0x7b, 0xed, 0x39, 0xf0 } };
    extern const GUID IID_IUIElement_WinUI;
    extern const GUID IID_IFrameworkElement_WinUI;
    extern const GUID IID_IControl_WinUI;
    IID *arr;
    ULONG filled = 0, j;
    GUID list[16];

    if (!count || !iids) return E_POINTER;
    *count = 0;
    *iids = NULL;

    list[filled++] = IID_IDependencyObject_UWP;
    list[filled++] = IID_IUIElement_UWP;
    list[filled++] = IID_IUIElement_WinUI;
    list[filled++] = IID_IUIElementProtected_WinUI3;
    list[filled++] = IID_IFrameworkElement_UWP;
    list[filled++] = IID_IFrameworkElement_WinUI;
    list[filled++] = IID_IControl_WinUI;
    list[filled++] = IID_IPanel;
    list[filled++] = IID_IGrid;
    list[filled++] = IID_IContentControl_UWP;
    list[filled++] = IID_IRowDefinition_UWP;
    list[filled++] = IID_IColumnDefinition_UWP;
    list[filled++] = IID_ITextBlock_UWP;
    list[filled++] = IID_IWeakReferenceSource;
    if (impl && impl->is_webview)
    {
        list[filled++] = IID_IWebView2_g;
        list[filled++] = IID_IWebView22_g;
    }

    arr = CoTaskMemAlloc( sizeof(IID) * filled );
    if (!arr) return E_OUTOFMEMORY;
    /* compact: skip dups (first wins) */
    {
        ULONG out = 0;
        for (ULONG i = 0; i < filled; i++)
        {
            BOOL dup = FALSE;
            for (j = 0; j < out; j++)
                if (IsEqualGUID( &arr[j], &list[i] )) { dup = TRUE; break; }
            if (!dup) arr[out++] = list[i];
        }
        filled = out;
    }
    TRACE( "element_GetIids %s count %lu\n", debugstr_w( impl ? impl->class_name : NULL ), (unsigned long)filled );
    *count = filled;
    *iids = arr;
    return S_OK;
}

HRESULT WINAPI element_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    struct xaml_element *impl = impl_from_element( iface );
    const WCHAR *str = (impl->class_name && *impl->class_name) ? impl->class_name
                          : L"Windows.UI.Xaml.FrameworkElement";
    TRACE( "element_GetRuntimeClassName on %p -> %s\n", iface, debugstr_w(str) );
    return WindowsCreateString( str, wcslen(str), name );
}

HRESULT WINAPI element_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    TRACE( "element_GetTrustLevel iface %p\n", iface );
    if (level) *level = BaseTrust;
    return S_OK;
}

HRESULT WINAPI element_generic_slot( void *iface, ... )
{
    TRACE( "element_generic_slot iface %p\n", iface );
    return S_OK;
}

/* slot-probe prototypes (definitions near wv2_vtbl below) */
static HRESULT WINAPI element_get_height_double( void *iface, double *val )
{
    struct xaml_element *impl = impl_from_element( (IInspectable *)iface );
    HWND hw = impl->parent_hwnd;
    SIZE sz;

    if (!hw || !IsWindow( hw )) hw = xaml_get_window_hwnd();
    if (val)
    {
        xaml_get_layout_metrics( hw, &sz, NULL );
        *val = (double)sz.cy;
    }
    return S_OK;
}

static HRESULT WINAPI element_put_double( void *iface, double val )
{
    (void)iface;
    (void)val;
    return S_OK;
}

/* IReferenceTracker slots 6-8 (WinUI3 tracked classes; .NET RCW calls
 * ConnectFromTrackerSource + AddRefFromTrackerSource after wrap). */
struct tracker_entry
{
    void *iface;
    void *source;
};
static SRWLOCK g_tracker_lock = SRWLOCK_INIT;
static struct tracker_entry *tracker_map;
static unsigned int tracker_cap;

static struct tracker_entry *tracker_lookup_locked( void *iface, int create )
{
    unsigned int i, free_idx = tracker_cap;
    for (i = 0; i < tracker_cap; i++)
    {
        if (tracker_map[i].iface == iface) return &tracker_map[i];
        if (!tracker_map[i].iface && free_idx == tracker_cap) free_idx = i;
    }
    if (!create) return NULL;
    if (free_idx == tracker_cap)
    {
        unsigned int old_cap = tracker_cap;
        int cap_i = (int)tracker_cap;
        if (!xaml_vec_grow( (void **)&tracker_map, &cap_i, (int)old_cap + 1, sizeof(*tracker_map), 128 ))
            return NULL;
        tracker_cap = (unsigned int)cap_i;
        memset( &tracker_map[old_cap], 0, (size_t)(tracker_cap - old_cap) * sizeof(*tracker_map) );
        free_idx = old_cap;
    }
    tracker_map[free_idx].iface = iface;
    return &tracker_map[free_idx];
}

static HRESULT WINAPI xaml_ConnectFromTrackerSource( void *iface, void *source )
{
    struct tracker_entry *e;
    AcquireSRWLockExclusive( &g_tracker_lock );
    e = tracker_lookup_locked( iface, 1 );
    TRACE( "xaml_ConnectFromTrackerSource iface %p source %p\n", iface, source );
    if (e && !e->source && source)
    {
        /* .NET RCW passes its own GCHandle as source, not a COM pointer.
         * Store only; do not AddRef. */
        e->source = source;
    }
    ReleaseSRWLockExclusive( &g_tracker_lock );
    return S_OK;
}
static HRESULT WINAPI xaml_AddRefFromTrackerSource( void *iface )
{
    struct tracker_entry *e;
    void *src;
    AcquireSRWLockShared( &g_tracker_lock );
    e = tracker_lookup_locked( iface, 0 );
    src = e ? e->source : NULL;
    ReleaseSRWLockShared( &g_tracker_lock );
    TRACE( "xaml_AddRefFromTrackerSource iface %p source %p\n", iface, src );
    return S_OK;
}

static HRESULT WINAPI xaml_ReleaseFromTrackerSource( void *iface )
{
    struct tracker_entry *e;
    AcquireSRWLockExclusive( &g_tracker_lock );
    e = tracker_lookup_locked( iface, 0 );
    if (e) memset( e, 0, sizeof(*e) );
    ReleaseSRWLockExclusive( &g_tracker_lock );
    return S_OK;
}

HRESULT WINAPI element_get_IsLoaded( void *iface, boolean *value )
{
    if (value) *value = TRUE;
    return S_OK;
}

float g_winui_actual_w = 0.0f;
float g_winui_actual_h = 0.0f;

HRESULT WINAPI element_get_ActualWidth( void *iface, double *value )
{
    SIZE sz = { 0, 0 };
    if (!value) return E_POINTER;
    if (g_winui_actual_w > 0.0f)
        *value = (double)g_winui_actual_w;
    else
    {
        xaml_get_layout_metrics( xaml_get_window_hwnd(), &sz, NULL );
        *value = (double)(sz.cx > 0 ? sz.cx : 0);
    }
    return S_OK;
}

HRESULT WINAPI element_get_ActualHeight( void *iface, double *value )
{
    SIZE sz = { 0, 0 };
    if (!value) return E_POINTER;
    if (g_winui_actual_h > 0.0f)
        *value = (double)g_winui_actual_h;
    else
    {
        xaml_get_layout_metrics( xaml_get_window_hwnd(), &sz, NULL );
        *value = (double)(sz.cy > 0 ? sz.cy : 0);
    }
    return S_OK;
}

HRESULT WINAPI element_add_event_generic( void *iface, void *handler, EventRegistrationToken *token )
{
    static LONG next_tok = 10;
    if (token) token->value = InterlockedIncrement( &next_tok );
    return S_OK;
}

HRESULT WINAPI element_remove_event_generic( void *iface, EventRegistrationToken token )
{
    return S_OK;
}

static LONG loaded_next_tok = 1;

HRESULT WINAPI element_add_Loaded( void *iface, void *handler, EventRegistrationToken *token )
{
    struct xaml_element *impl = impl_from_element( (IInspectable *)iface );
    TRACE( "element_add_Loaded iface %p, handler %p, token %p\n", iface, handler, token );
    if (token) token->value = InterlockedIncrement( &loaded_next_tok );
    impl->loaded_fn = handler;
    xaml_register_loaded( handler, (IInspectable *)iface );
    return S_OK;
}

struct loaded_reg { void *handler; IInspectable *sender; };
static struct loaded_reg *loaded_regs;
static int loaded_count;
static int loaded_cap;
static SRWLOCK loaded_regs_lock = SRWLOCK_INIT;

void xaml_register_loaded( void *handler, IInspectable *sender );
void xaml_register_loaded( void *handler, IInspectable *sender )
{
    int i;
    void *old_handler = NULL;
    if (handler) IUnknown_AddRef( (IUnknown *)handler );
    AcquireSRWLockExclusive( &loaded_regs_lock );
    for (i = 0; i < loaded_count; i++)
    {
        if (loaded_regs[i].sender == sender)
        {
            old_handler = loaded_regs[i].handler;
            loaded_regs[i].handler = handler;
            ReleaseSRWLockExclusive( &loaded_regs_lock );
            if (old_handler) IUnknown_Release( (IUnknown *)old_handler );
            return;
        }
    }
    if (xaml_vec_grow( (void **)&loaded_regs, &loaded_cap, loaded_count + 1, sizeof(*loaded_regs), 8 ))
    {
        loaded_regs[loaded_count].handler = handler;
        loaded_regs[loaded_count].sender = sender;
        loaded_count++;
        handler = NULL;
    }
    ReleaseSRWLockExclusive( &loaded_regs_lock );
    if (handler) IUnknown_Release( (IUnknown *)handler );
}

void xaml_fire_all_loaded( void );
void xaml_fire_all_loaded( void )
{
    int i, cnt;
    struct loaded_reg *snap = NULL;
    AcquireSRWLockExclusive( &loaded_regs_lock );
    cnt = loaded_count;
    if (cnt > 0)
    {
        snap = malloc( (size_t)cnt * sizeof(*snap) );
        if (snap)
        {
            memcpy( snap, loaded_regs, (size_t)cnt * sizeof(*snap) );
            for (i = 0; i < cnt; i++)
                if (snap[i].handler) IUnknown_AddRef( (IUnknown *)snap[i].handler );
        }
    }
    ReleaseSRWLockExclusive( &loaded_regs_lock );
    if (!snap) return;
    for (i = 0; i < cnt; i++)
    {
        struct abi_typed_event_handler *eh = (struct abi_typed_event_handler *)snap[i].handler;
        if (!eh) continue;
        TRACE( "firing Loaded on %p handler %p\n", (void *)snap[i].sender, snap[i].handler );
        __TRY { eh->lpVtbl->Invoke( snap[i].handler, (void *)snap[i].sender, NULL ); }
        __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
        __ENDTRY;
        IUnknown_Release( (IUnknown *)snap[i].handler );
    }
    free( snap );
}

HRESULT WINAPI element_remove_Loaded( void *iface, EventRegistrationToken token )
{
    int i;
    void *to_release = NULL;
    TRACE( "element_remove_Loaded iface %p, token %I64u\n", iface, token.value );
    AcquireSRWLockExclusive( &loaded_regs_lock );
    for (i = 0; i < loaded_count; i++)
    {
        if (loaded_regs[i].sender == (IInspectable *)iface)
        {
            to_release = loaded_regs[i].handler;
            loaded_regs[i] = loaded_regs[--loaded_count];
            break;
        }
    }
    ReleaseSRWLockExclusive( &loaded_regs_lock );
    if (to_release) IUnknown_Release( (IUnknown *)to_release );
    return S_OK;
}

static HRESULT WINAPI element_get_Content( void *iface, void **out )
{
    struct xaml_element *impl = impl_from_element( iface );
    TRACE( "TRACEROWS element_get_Content iface %p out %p content %p\n", iface, out, impl->content );
    if (!out) return E_POINTER;
    *out = impl->content;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

static HRESULT WINAPI element_put_Content( void *iface, void *val )
{
    struct xaml_element *impl = impl_from_element( iface );
    TRACE( "element_put_Content iface %p, val %p\n", iface, val );
    if (impl->content != (IInspectable *)val)
    {
        if (impl->content) IInspectable_Release( impl->content );
        impl->content = (IInspectable *)val;
        if (impl->content) IInspectable_AddRef( impl->content );
    }
    return S_OK;
}

static HRESULT WINAPI element_grid_get_RowDefinitions( void *iface, void **out )
{
    struct xaml_element *impl = impl_from_element( iface );
    TRACE( "TRACEROWS element_grid_get_RowDefinitions iface %p out %p\n", iface, out );
    if (!out) return E_POINTER;
    if (!impl->row_defs)
    {
        IInspectable *rd = NULL;
        collection_create( (void **)&impl->row_defs );
        element_create_typed( L"Windows.UI.Xaml.Controls.RowDefinition", (void **)&rd );
        if (rd)
        {
            IInspectable *rd2 = NULL;
            struct xaml_collection *c = impl_from_collection( (void *)impl->row_defs );
            element_create_typed( L"Windows.UI.Xaml.Controls.RowDefinition", (void **)&rd2 );
            collection_Append( (void *)impl->row_defs, rd );
            collection_Append( (void *)impl->row_defs, rd2 ? rd2 : rd );
            if (rd2) IInspectable_Release( rd2 );
            IInspectable_Release( rd );
            TRACE( "seeded fresh row_defs count %u\n", c->count );
        }
    }
    /* Slots are shared: IUIElement::set_Visibility(iface, int) can land on a
     * collection getter whose second param is the out pointer. Guard the store. */
    __TRY
    {
        *out = impl->row_defs;
        if (*out) IInspectable_AddRef( (IInspectable *)*out );
    }
    __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
    __ENDTRY;
    return S_OK;
}

/* WinUI3 Grid IV1 (c3c01020) slot 10: get_RowDefinitions(HSTRING count_in, IObservableVector** out) */
HRESULT WINAPI element_grid_get_RowDefinitions_abi3( void *iface, void *count, void **out )
{
    (void)count;
    return element_grid_get_RowDefinitions( iface, out );
}

static HRESULT WINAPI element_grid_get_ColumnDefinitions( void *iface, void **out )
{
    struct xaml_element *impl = impl_from_element( iface );
    TRACE( "element_grid_get_ColumnDefinitions iface %p, out %p\n", iface, out );
    if (!out) return E_POINTER;
    if (!impl->col_defs)
    {
        void *cd = NULL, *cd2 = NULL;
        collection_create( (void **)&impl->col_defs );
        element_create_typed( L"Windows.UI.Xaml.Controls.ColumnDefinition", (void **)&cd );
        element_create_typed( L"Windows.UI.Xaml.Controls.ColumnDefinition", (void **)&cd2 );
        if (cd) collection_Append( (void *)impl->col_defs, cd );
        if (cd2 || cd) collection_Append( (void *)impl->col_defs, cd2 ? cd2 : cd );
        if (cd2) IInspectable_Release( (IInspectable *)cd2 );
        if (cd) IInspectable_Release( (IInspectable *)cd );
        TRACE( "seeded fresh col_defs\n" );
    }
    __TRY
    {
        *out = impl->col_defs;
        if (*out) IInspectable_AddRef( (IInspectable *)*out );
    }
    __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
    __ENDTRY;
    return S_OK;
}

/* WinUI3 Grid IV2 (94ea2b94) slots 10/11: get_RowDefinitions / get_ColumnDefinitions (HSTRING in, out) */
static HRESULT WINAPI element_grid_get_ColumnDefinitions_abi3( void *iface, void *count, void **out )
{
    (void)count;
    return element_grid_get_ColumnDefinitions( iface, out );
}

static HRESULT WINAPI element_panel_get_Children( void *iface, void **out )
{
    struct xaml_element *impl = impl_from_IPanel( iface );
    TRACE( "element_panel_get_Children iface %p, out %p\n", iface, out );
    if (!out) return E_POINTER;
    if (!impl->children) collection_create( (void **)&impl->children );
    *out = impl->children;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

HRESULT WINAPI element_get_RequestedTheme( void *iface, int *theme )
{
    if (theme) *theme = 0;
    return S_OK;
}
HRESULT WINAPI element_put_RequestedTheme( void *iface, int theme )
{
    return S_OK;
}

const void *grid_vtbl[256] =
{
    [0] = element_QueryInterface,
    [1] = element_AddRef,
    [2] = element_Release,
    [3] = element_GetIids,
    [4] = element_grid_face_GetRuntimeClassName,
    [5] = element_GetTrustLevel,
    [6] = element_grid_get_RowDefinitions,
    [7] = element_grid_get_ColumnDefinitions,
    [8] = element_generic_slot,
    [9] = xaml_ConnectFromTrackerSource,
    [10] = element_grid_get_RowDefinitions_abi3,  /* IV2 94ea2b94 WinUI3 view: RowDefinitions(HSTRING, vec**) */
    [11] = element_grid_get_ColumnDefinitions_abi3,
    [12] = element_grid_get_ColumnDefinitions,
    [13] = element_get_ActualWidth, [14] = element_get_ActualHeight, [15] = wv2_probe59,
    [16] = element_get_Content, [17] = wv2_probe61, [18] = wv2_probe62,
    [19] = wv2_probe63,
    [20] = wv2_probe0,  [21] = wv2_probe1,  [22] = wv2_probe2,  [23] = wv2_probe3,
    [24] = wv2_probe4,  [25] = wv2_probe5,  [26] = wv2_probe6,  [27] = wv2_probe7,
    [28] = wv2_probe8,  [29] = wv2_probe9,  [30] = wv2_probe10, [31] = wv2_probe11,
    [32] = wv2_probe12, [33] = wv2_probe13, [34] = wv2_probe14, [35] = wv2_probe15,
    [36] = wv2_probe16, [37] = wv2_probe17, [38] = wv2_probe18, [39] = wv2_probe19,
    [40] = wv2_probe20, [41] = wv2_probe21, [42] = wv2_probe22, [43] = wv2_probe23,
    [44] = wv2_probe24, [45] = wv2_probe25, [46] = wv2_probe26, [47] = wv2_probe27,
    [48] = wv2_probe28, [49] = wv2_probe29, [50] = wv2_probe30, [51] = wv2_probe31,
    [52] = wv2_probe32, [53] = wv2_probe33, [54] = wv2_probe34, [55] = wv2_probe35,
    [56] = wv2_probe36, [57] = element_get_RequestedTheme, [58] = element_put_RequestedTheme, [59] = element_get_IsLoaded,
    [60] = wv2_probe40, [61] = element_add_Loaded, [62] = element_remove_Loaded,
    [63] = element_add_event_generic, [64] = element_remove_event_generic,
    [65] = element_add_event_generic, [66] = element_remove_event_generic,
    [67] = element_add_event_generic, [68] = element_remove_event_generic,
    [69] = element_add_event_generic, [70] = element_remove_event_generic,
    [71] = element_add_event_generic,
    [72] = element_add_Loaded,
    [73] = element_add_event_generic, [74] = element_remove_event_generic, /* ActualThemeChanged */
    [75] = element_add_event_generic, [76] = element_remove_event_generic, /* EffectiveViewportChanged */
    [77] = wv2_probe56,
    [78] = wv2_probe57, [79] = wv2_probe58, [80] = wv2_probe59, [81] = wv2_probe60,
    [82] = wv2_probe61, [83] = wv2_probe62, [84] = wv2_probe63,
    [85] = wv2_probe0,  [86] = wv2_probe1,  [87] = wv2_probe2,  [88] = wv2_probe3,
    [89] = wv2_probe4,  [90] = wv2_probe5,  [91] = wv2_probe6,  [92] = wv2_probe7,
    [93] = wv2_probe8,  [94] = wv2_probe9,  [95] = wv2_probe10, [96] = wv2_probe11,
    [97] = wv2_probe12, [98] = wv2_probe13, [99] = wv2_probe14, [100] = wv2_probe15,
    [101 ... 126] = element_generic_slot,
    [127] = element_get_Content,
    [128] = element_put_Content,
    [129 ... 255] = element_generic_slot,
};

static HRESULT WINAPI element_panel_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    struct xaml_element *impl = impl_from_IPanel( iface );
    return element_GetRuntimeClassName( &impl->IInspectable_iface, name );
}

const void *panel_vtbl[256] =
{
    [0] = element_panel_QueryInterface,
    [1] = element_panel_AddRef,
    [2] = element_panel_Release,
    [3] = element_GetIids,
    [4] = element_panel_GetRuntimeClassName,
    [5] = element_GetTrustLevel,
    [6] = element_panel_get_Children,
    [7] = xaml_AddRefFromTrackerSource,
    [8] = xaml_ReleaseFromTrackerSource,
    [9] = element_panel_get_Children,
    [10 ... 12] = element_generic_slot,
    [13] = element_panel_get_Children,
    [14 ... 74] = element_generic_slot,
    [75] = element_add_Loaded,
    [76] = element_remove_Loaded,
    [77 ... 129] = element_generic_slot,
    [130] = element_get_Content,
    [131] = element_put_Content,
    [132 ... 255] = element_generic_slot,
};

const void *content_control_vtbl[256] =
{
    [0] = element_QueryInterface,
    [1] = element_AddRef,
    [2] = element_Release,
    [3] = element_GetIids,
    [4] = element_cc_face_GetRuntimeClassName,
    [5] = element_GetTrustLevel,
    [6] = xaml_ConnectFromTrackerSource,
    [7] = xaml_AddRefFromTrackerSource,
    [8] = xaml_ReleaseFromTrackerSource,
    [9] = element_get_Content,
    [10] = element_put_Content,
    [11 ... 16] = element_generic_slot,
    [17] = element_add_Loaded,
    [18] = element_remove_Loaded,
    [19 ... 74] = element_generic_slot,
    [75] = element_add_Loaded,
    [76] = element_remove_Loaded,
    [77 ... 129] = element_generic_slot,
    [130] = element_get_Content,
    [131] = element_put_Content,
    [132 ... 255] = element_generic_slot,
};

/* WinUI3 IRowDefinition ABI: [6]get_Height(GridLength) [8]get_MaxHeight [10]get_MinHeight
 * [12]get_Priority. GridLength = { double value; GridUnitType unit(Star=2) }. */
struct xaml_grid_length { double value; unsigned int unit; };
static HRESULT WINAPI rowdef_get_Height( void *iface, void *out )
{
    struct xaml_grid_length gl = { 1.0, 2 };
    TRACE( "rowdef_get_Height iface %p out %p\n", iface, out );
    if (out) *(struct xaml_grid_length *)out = gl;
    return S_OK;
}
static HRESULT WINAPI rowdef_get_max( void *iface, double *out )
{
    if (out) *out = 1.7976931348623157e308;
    return S_OK;
}
static HRESULT WINAPI rowdef_get_min( void *iface, double *out )
{
    if (out) *out = 0.0;
    return S_OK;
}
static HRESULT WINAPI rowdef_get_actual( void *iface, double *out )
{
    if (out) *out = 0.0;
    return S_OK;
}
static HRESULT WINAPI rowdef_set_Height( void *iface, struct xaml_grid_length val )
{
    (void)val;
    return S_OK;
}
static HRESULT WINAPI rowdef_set_max( void *iface, double val )
{
    (void)val;
    return S_OK;
}
static HRESULT WINAPI rowdef_set_min( void *iface, double val )
{
    (void)val;
    return S_OK;
}

const void *row_def_vtbl[256] =
{
    [0] = element_QueryInterface,
    [1] = element_AddRef,
    [2] = element_Release,
    [3] = element_GetIids,
    [4] = element_rowdef_face_GetRuntimeClassName,
    [5] = element_GetTrustLevel,
    /* CsWinRT IRowDefinition: 6 ActualHeight, 7 get_Height, 8 set_Height,
     * 9 get_MaxHeight, 10 set_MaxHeight, 11 get_MinHeight, 12 set_MinHeight. */
    [6] = rowdef_get_actual,
    [7] = rowdef_get_Height,
    [8] = rowdef_set_Height,
    [9] = rowdef_get_max,
    [10] = rowdef_set_max,
    [11] = rowdef_get_min,
    [12] = rowdef_set_min,
    [13 ... 129] = element_generic_slot,
    [130] = element_get_Content,
    [131] = element_put_Content,
    [132 ... 255] = element_generic_slot,
};

const void *col_def_vtbl[256] =
{
    [0] = element_QueryInterface,
    [1] = element_AddRef,
    [2] = element_Release,
    [3] = element_GetIids,
    [4] = element_coldef_face_GetRuntimeClassName,
    [5] = element_GetTrustLevel,
    /* CsWinRT IColumnDefinition: 6 ActualWidth, 7 get_Width, 8 set_Width,
     * 9 get_MaxWidth, 10 set_MaxWidth, 11 get_MinWidth, 12 set_MinWidth. */
    [6] = rowdef_get_actual,
    [7] = rowdef_get_Height,
    [8] = rowdef_set_Height,
    [9] = rowdef_get_max,
    [10] = rowdef_set_max,
    [11] = rowdef_get_min,
    [12] = rowdef_set_min,
    [13 ... 129] = element_generic_slot,
    [130] = element_get_Content,
    [131] = element_put_Content,
    [132 ... 255] = element_generic_slot,
};

const void *element_vtbl[256] =
{
    [0] = element_QueryInterface,
    [1] = element_AddRef,
    [2] = element_Release,
    [3] = element_GetIids,
    [4] = element_GetRuntimeClassName,
    [5] = element_GetTrustLevel,
    [6] = xaml_ConnectFromTrackerSource,
    [7] = xaml_AddRefFromTrackerSource,
    [8] = xaml_ReleaseFromTrackerSource,
    [9] = element_get_Content,
    [10] = element_put_Content,
    [11] = element_get_double,
    [12] = element_put_double,
    [13] = element_get_height_double,
    [14] = element_put_double,
    [15] = element_get_double,
    [16] = element_put_double,
    [17] = element_get_double,
    [18] = element_put_double,
    [19] = element_get_height_double,
    [20] = element_put_double,
    [21 ... 74] = element_generic_slot,
    [75] = element_add_Loaded,
    [76] = element_remove_Loaded,
    [77 ... 129] = element_generic_slot,
    [130] = element_get_Content,
    [131] = element_put_Content,
    [132 ... 255] = element_generic_slot,
};


/* Phase D10a: the async action/info object runs QI/refcount through a
 * trailing flat winrt_object.h core behind the unchanged xaml_async_action
 * layout.  Slot offsets match the legacy IAsyncAction/IAsyncInfo members;
 * FLAT|AGILE serves IUnknown/IInspectable/IAgileObject on the IAsyncAction
 * identity.  The historical no-tracker arm is preserved by rejecting
 * IReferenceTracker_wine before the default resolver, and the destroy hook
 * releases the stored completion handler and frees the container. */
struct xaml_async_action_ext
{
    struct xaml_async_action action;
    struct winrt_obj core;
};

static inline struct xaml_async_action_ext *xaml_async_action_ext_from( struct xaml_async_action *impl )
{
    return CONTAINING_RECORD( impl, struct xaml_async_action_ext, action );
}

static const GUID * const xaml_async_action_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
};

static void WINAPI xaml_async_action_destroy( struct winrt_obj *obj )
{
    struct xaml_async_action_ext *ext = CONTAINING_RECORD( obj, struct xaml_async_action_ext, core );
    struct xaml_async_action *impl = &ext->action;

    if (impl->handler) IAsyncActionCompletedHandler_Release( impl->handler );
    free( ext );
}

static const struct winrt_flat_face_entry xaml_async_action_faces[] =
{
    { &IID_IAsyncAction, offsetof( struct xaml_async_action, IAsyncAction_iface ) },
    { &IID_IAsyncInfo,   offsetof( struct xaml_async_action, IAsyncInfo_iface ) },
};

static const struct winrt_type xaml_async_action_type =
{
    "Windows.Foundation.IAsyncAction",
    NULL,   /* faces: unused for flat types */
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,   /* activate */
    xaml_async_action_destroy,
    xaml_async_action_reject_iids,
    ARRAY_SIZE( xaml_async_action_reject_iids ),
    xaml_async_action_faces,
    ARRAY_SIZE( xaml_async_action_faces ),
};

static HRESULT WINAPI xaml_async_action_QueryInterface( IAsyncAction *iface, REFIID iid, void **out )
{
    struct xaml_async_action *impl = impl_from_async_action( iface );
    struct xaml_async_action_ext *ext = xaml_async_action_ext_from( impl );
    return winrt_obj_qi( &ext->core, iface, iid, out );
}
static ULONG WINAPI xaml_async_action_AddRef( IAsyncAction *iface )
{
    struct xaml_async_action *impl = impl_from_async_action( iface );
    return winrt_obj_addref( &xaml_async_action_ext_from( impl )->core );
}
static ULONG WINAPI xaml_async_action_Release( IAsyncAction *iface )
{
    struct xaml_async_action *impl = impl_from_async_action( iface );
    return winrt_obj_release( &xaml_async_action_ext_from( impl )->core );
}
static HRESULT WINAPI xaml_async_action_GetIids( IAsyncAction *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0; if (iids) *iids = NULL; return S_OK;
}
static HRESULT WINAPI xaml_async_action_GetRuntimeClassName( IAsyncAction *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.IAsyncAction", 31, name );
}
static HRESULT WINAPI xaml_async_action_GetTrustLevel( IAsyncAction *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust; return S_OK;
}
static HRESULT WINAPI xaml_async_action_put_Completed( IAsyncAction *iface, IAsyncActionCompletedHandler *handler )
{
    struct xaml_async_action *impl = impl_from_async_action( iface );
    if (impl->handler) IAsyncActionCompletedHandler_Release( impl->handler );
    impl->handler = handler;
    if (impl->handler)
    {
        IAsyncActionCompletedHandler_AddRef( impl->handler );
        if (impl->completed)
            IAsyncActionCompletedHandler_Invoke( impl->handler, iface, FAILED( impl->hr ) ? 3 /* Error */ : 1 /* Completed */ );
    }
    return S_OK;
}
static HRESULT WINAPI xaml_async_action_get_Completed( IAsyncAction *iface, IAsyncActionCompletedHandler **handler )
{
    struct xaml_async_action *impl = impl_from_async_action( iface );
    if (!handler) return E_POINTER;
    *handler = impl->handler;
    if (*handler) IAsyncActionCompletedHandler_AddRef( *handler );
    return S_OK;
}
static HRESULT WINAPI xaml_async_action_GetResults( IAsyncAction *iface ) { return S_OK; }

static const struct IAsyncActionVtbl xaml_async_action_vtbl =
{
    xaml_async_action_QueryInterface,
    xaml_async_action_AddRef,
    xaml_async_action_Release,
    xaml_async_action_GetIids,
    xaml_async_action_GetRuntimeClassName,
    xaml_async_action_GetTrustLevel,
    xaml_async_action_put_Completed,
    xaml_async_action_get_Completed,
    xaml_async_action_GetResults,
};

static HRESULT WINAPI xaml_async_info_QueryInterface( IAsyncInfo *iface, REFIID iid, void **out )
{
    return xaml_async_action_QueryInterface( &impl_from_async_info( iface )->IAsyncAction_iface, iid, out );
}
static ULONG WINAPI xaml_async_info_AddRef( IAsyncInfo *iface )
{
    return xaml_async_action_AddRef( &impl_from_async_info( iface )->IAsyncAction_iface );
}
static ULONG WINAPI xaml_async_info_Release( IAsyncInfo *iface )
{
    return xaml_async_action_Release( &impl_from_async_info( iface )->IAsyncAction_iface );
}
static HRESULT WINAPI xaml_async_info_GetIids( IAsyncInfo *iface, ULONG *count, IID **iids ) { return E_NOTIMPL; }
static HRESULT WINAPI xaml_async_info_GetRuntimeClassName( IAsyncInfo *iface, HSTRING *name ) { return E_NOTIMPL; }
static HRESULT WINAPI xaml_async_info_GetTrustLevel( IAsyncInfo *iface, TrustLevel *level ) { return E_NOTIMPL; }
static HRESULT WINAPI xaml_async_info_get_Id( IAsyncInfo *iface, unsigned int *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI xaml_async_info_get_Status( IAsyncInfo *iface, AsyncStatus *status )
{
    struct xaml_async_action *impl = impl_from_async_info( iface );
    if (status) *status = !impl->completed ? 0 /* Started */ : (FAILED( impl->hr ) ? 3 /* Error */ : 1 /* Completed */);
    return S_OK;
}
static HRESULT WINAPI xaml_async_info_get_ErrorCode( IAsyncInfo *iface, HRESULT *code )
{
    struct xaml_async_action *impl = impl_from_async_info( iface );
    if (code) *code = impl->hr;
    return S_OK;
}
static HRESULT WINAPI xaml_async_info_Cancel( IAsyncInfo *iface ) { return S_OK; }
static HRESULT WINAPI xaml_async_info_Close( IAsyncInfo *iface ) { return S_OK; }

static const struct IAsyncInfoVtbl xaml_async_info_vtbl =
{
    xaml_async_info_QueryInterface,
    xaml_async_info_AddRef,
    xaml_async_info_Release,
    xaml_async_info_GetIids,
    xaml_async_info_GetRuntimeClassName,
    xaml_async_info_GetTrustLevel,
    xaml_async_info_get_Id,
    xaml_async_info_get_Status,
    xaml_async_info_get_ErrorCode,
    xaml_async_info_Cancel,
    xaml_async_info_Close,
};

static HRESULT xaml_async_action_create_ex( BOOL completed, struct xaml_async_action **out_impl, IAsyncAction **out )
{
    struct xaml_async_action_ext *ext;
    struct xaml_async_action *impl;
    if (!out) return E_POINTER;
    if (!(ext = calloc( 1, sizeof(*ext) ))) return E_OUTOFMEMORY;
    impl = &ext->action;
    impl->IAsyncAction_iface.lpVtbl = &xaml_async_action_vtbl;
    impl->IAsyncInfo_iface.lpVtbl = &xaml_async_info_vtbl;
    impl->ref = 1;
    impl->completed = completed;
    impl->hr = S_OK;
    winrt_obj_init_flat_refs( &ext->core, &xaml_async_action_type,
                              (void *)&impl->IAsyncAction_iface, 1 );
    *out = &impl->IAsyncAction_iface;
    if (out_impl) *out_impl = impl;
    return S_OK;
}

HRESULT xaml_async_action_create( IAsyncAction **out )
{
    return xaml_async_action_create_ex( TRUE, NULL, out );
}

void * WINAPI uwp_test_xaml_legacy_element_helper( UINT32 kind )
{
    IAsyncAction *action = NULL;
    HRESULT hr;

    switch (kind)
    {
    case 0:
        hr = xaml_async_action_create_ex( TRUE, NULL, &action );
        return SUCCEEDED(hr) ? action : NULL;
    case 1:
        hr = xaml_async_action_create_ex( FALSE, NULL, &action );
        return SUCCEEDED(hr) ? action : NULL;
    case 2:
    {
        struct xaml_weak_ref_ext *ext = weak_ref_create( NULL );
        return ext ? (void *)&ext->wr.IWeakReference_iface : NULL;
    }
    default:
        return NULL;
    }
}

