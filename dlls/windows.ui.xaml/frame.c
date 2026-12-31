/* WinRT Windows.UI.Xaml.Controls.Frame Implementation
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

const GUID IID_IReferenceTrackerTarget_WinUI = IID_IReferenceTracker_wine;
const GUID IID_IReferenceTracker = IID_IReferenceTracker_wine;

/* Windows.UI.Xaml.Controls.Frame interface GUIDs */
static const GUID IID_IGridFactory =
    { 0xb16bf561, 0xfc6c, 0x57c6, { 0x8e, 0xbc, 0x0b, 0x06, 0xce, 0x45, 0x13, 0xaa } };
static const GUID IID_IContentControlFactory =
    { 0x3dea958e, 0x5acd, 0x5f80, { 0x89, 0x38, 0x38, 0x63, 0x4f, 0x51, 0x49, 0x3a } };
static const GUID IID_IGridStatics =
    { 0xef9cf81d, 0xa431, 0x50f4, { 0xab, 0xf5, 0x30, 0x23, 0xfe, 0x44, 0x77, 0x04 } };
static const GUID IID_IStackPanelFactory_UWP =
    { 0x63d8248a, 0x8b34, 0x445a, { 0x80, 0x8f, 0xb6, 0xec, 0xd6, 0x2a, 0x27, 0xd9 } };
static const GUID IID_IStackPanelFactory_WinUI =
    { 0x64c1d388, 0x47a2, 0x5a74, { 0xa7, 0x5b, 0x55, 0x9d, 0x15, 0x1e, 0xe5, 0xac } };
const GUID IID_IControl_g =
    { 0xedf04eb1, 0x37d1, 0x471f, { 0x85, 0x70, 0x38, 0x29, 0xee, 0x5b, 0x2b, 0xc6 } };
const GUID IID_IGrid =
    { 0xc4496219, 0x9014, 0x58a1, { 0xb4, 0xad, 0xc5, 0x04, 0x49, 0x13, 0xa5, 0xbb } };
const GUID IID_IPanel =
    { 0x27a1b418, 0x56f3, 0x525e, { 0xb8, 0x83, 0xce, 0xfe, 0xd9, 0x05, 0xee, 0xd3 } };
const GUID IID_IRowDefinition =
    { 0xfe870f2f, 0x89ef, 0x5dac, { 0x9f, 0x33, 0x96, 0x8d, 0x0d, 0xc5, 0x77, 0xc3 } };
static const GUID IID_IRowDefinitionStatics =
    { 0x7317c7c5, 0xfd6f, 0x58d9, { 0x9b, 0x53, 0x49, 0x78, 0xdb, 0xac, 0xde, 0x23 } };
const GUID IID_IColumnDefinition =
    { 0x454cea14, 0x87ec, 0x5890, { 0xbb, 0x62, 0xf1, 0xd8, 0x2a, 0x94, 0x75, 0x8e } };
static const GUID IID_IColumnDefinitionStatics =
    { 0xaba4b755, 0xca63, 0x5ed7, { 0xae, 0x31, 0x45, 0xf9, 0xf9, 0x19, 0x20, 0xb0 } };
const GUID IID_IReferenceTrackerTarget =
    { 0x5c13e51c, 0x4f32, 0x4726, { 0xa3, 0xfd, 0xf3, 0xed, 0xd6, 0x3d, 0xa3, 0xa0 } };
const GUID IID_IWeakReferenceSource =
    { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
const GUID IID_IWeakReference =
    { 0x00000037, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
const GUID IID_IUIElement_WinUI =
    { 0xc3c01020, 0x320c, 0x5cf6, { 0x9d, 0x24, 0xd3, 0x96, 0xbb, 0xfa, 0x4d, 0x8b } };
const GUID IID_IFrameworkElement_WinUI =
    { 0xfe08f13d, 0xdc6a, 0x5495, { 0xad, 0x44, 0xc2, 0xd8, 0xd2, 0x18, 0x63, 0xb0 } };
const GUID IID_IControl_WinUI =
    { 0x857d6e8a, 0xd45a, 0x5c69, { 0xa9, 0x9c, 0xbf, 0x6a, 0x5c, 0x54, 0xfb, 0x38 } };
const GUID IID_IContentControl_WinUI =
    { 0x07e81761, 0x11b2, 0x52ae, { 0x8f, 0x8b, 0x4d, 0x53, 0xd2, 0xb5, 0x90, 0x0a } };
static const GUID IID_IWebView2Factory =
    { 0xfb4ec2ce, 0x3074, 0x5c42, { 0xb6, 0x55, 0x64, 0xfa, 0x72, 0x45, 0xb1, 0xc6 } };
static const GUID IID_IWebView2Factory2 =
    { 0xfb4ec2ce, 0x3074, 0x5c42, { 0xb6, 0x55, 0x64, 0xfb, 0x81, 0xfb, 0xd0, 0x40 } };
static const GUID IID_IWebView2Statics =
    { 0x7f3226d0, 0xf6d5, 0x5aa7, { 0xb1, 0x75, 0x64, 0x54, 0x51, 0xca, 0x3c, 0x85 } };
static const GUID IID_IPanelFactory_WinUI3 =
    { 0xf5e7e21c, 0x4c97, 0x5d20, { 0xbe, 0xe6, 0x3e, 0x4f, 0xc6, 0xab, 0x14, 0xe9 } };
static const GUID IID_IUIElementStatics_WinUI3 =
    { 0xd2921d87, 0x3584, 0x5e22, { 0x8a, 0x3a, 0xc2, 0xc7, 0x8d, 0xab, 0x4f, 0x6e } };
static const GUID IID_ISolidColorBrushFactory_WinUI3 =
    { 0x7b559384, 0x4daa, 0x54f4, { 0x91, 0xef, 0x33, 0xa2, 0x3f, 0xd8, 0x16, 0xca } };

static HRESULT WINAPI scb_factory_CreateInstanceWithColor( void *iface, UINT32 color, void **out )
{
    if (!out) return E_POINTER;
    return element_create_typed( L"Microsoft.UI.Xaml.Media.SolidColorBrush", out );
}

static HRESULT WINAPI xaml_dp_token_GetIids( IInspectable *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI xaml_dp_token_GetName( IInspectable *iface, HSTRING *n ) { return WindowsCreateString( L"Microsoft.UI.Xaml.DependencyProperty", 36, n ); }
static HRESULT WINAPI xaml_dp_token_GetTrust( IInspectable *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

/* Phase A4d: the UIElement-statics and SolidColorBrush-factory stub
 * singletons run through winrt_object.h flat cores.  Both keep the
 * historical catch-all echo (unknown IIDs answer S_OK with the querying
 * face) and decline the combase tracker face; empty GetIids and the
 * DependencyProperty RCN quirk stay in the legacy GetName callback. */
struct xaml_uielem_statics_obj_s
{
    IInspectable IInspectable_iface;
    struct winrt_obj core;
};
static const struct winrt_flat_face_entry xaml_uielem_statics_faces[] =
{
    { &IID_IUIElementStatics_WinUI3, offsetof( struct xaml_uielem_statics_obj_s, IInspectable_iface ) },
};
static const GUID *const xaml_uielem_statics_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
};
static const struct winrt_type xaml_uielem_statics_type =
{
    "Windows.UI.Xaml.UIElement",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    xaml_uielem_statics_reject_iids,
    ARRAY_SIZE( xaml_uielem_statics_reject_iids ),
    xaml_uielem_statics_faces,
    ARRAY_SIZE( xaml_uielem_statics_faces ),
};

struct winui_scb_factory_obj_s
{
    IInspectable IInspectable_iface;
    struct winrt_obj core;
};
static const struct winrt_flat_face_entry winui_scb_factory_faces[] =
{
    { &IID_ISolidColorBrushFactory_WinUI3, offsetof( struct winui_scb_factory_obj_s, IInspectable_iface ) },
};
static const GUID *const winui_scb_factory_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
};
static const struct winrt_type winui_scb_factory_type =
{
    "Microsoft.UI.Xaml.Media.SolidColorBrush",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    winui_scb_factory_reject_iids,
    ARRAY_SIZE( winui_scb_factory_reject_iids ),
    winui_scb_factory_faces,
    ARRAY_SIZE( winui_scb_factory_faces ),
};

static HRESULT WINAPI xaml_uielem_statics_obj_QI( IInspectable *iface, REFIID iid, void **out )
{
    struct xaml_uielem_statics_obj_s *impl = CONTAINING_RECORD( iface, struct xaml_uielem_statics_obj_s, IInspectable_iface );
    HRESULT hr;

    if (!out) return E_POINTER;
    hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr == E_NOINTERFACE && !IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        *out = iface;
        return S_OK;
    }
    return hr;
}
static ULONG WINAPI xaml_uielem_statics_obj_AddRef( IInspectable *iface )
{
    struct xaml_uielem_statics_obj_s *impl = CONTAINING_RECORD( iface, struct xaml_uielem_statics_obj_s, IInspectable_iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI xaml_uielem_statics_obj_Release( IInspectable *iface )
{
    struct xaml_uielem_statics_obj_s *impl = CONTAINING_RECORD( iface, struct xaml_uielem_statics_obj_s, IInspectable_iface );
    return winrt_obj_release( &impl->core );
}

static HRESULT WINAPI winui_scb_factory_obj_QI( IInspectable *iface, REFIID iid, void **out )
{
    struct winui_scb_factory_obj_s *impl = CONTAINING_RECORD( iface, struct winui_scb_factory_obj_s, IInspectable_iface );
    HRESULT hr;

    if (!out) return E_POINTER;
    hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr == E_NOINTERFACE && !IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        *out = iface;
        return S_OK;
    }
    return hr;
}
static ULONG WINAPI winui_scb_factory_obj_AddRef( IInspectable *iface )
{
    struct winui_scb_factory_obj_s *impl = CONTAINING_RECORD( iface, struct winui_scb_factory_obj_s, IInspectable_iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI winui_scb_factory_obj_Release( IInspectable *iface )
{
    struct winui_scb_factory_obj_s *impl = CONTAINING_RECORD( iface, struct winui_scb_factory_obj_s, IInspectable_iface );
    return winrt_obj_release( &impl->core );
}

/* The fixed singleton dependency-property token gets its own winrt_object core. */
struct xaml_dp_token_obj_s
{
    IInspectable IInspectable_iface;
    struct winrt_obj core;
};
static const struct winrt_flat_face_entry xaml_dp_token_faces[] =
{
    { &IID_IInspectable, offsetof( struct xaml_dp_token_obj_s, IInspectable_iface ) },
};
static const GUID *const xaml_dp_token_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
};
static const struct winrt_type xaml_dp_token_type =
{
    "Microsoft.UI.Xaml.DependencyProperty",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,   /* activate */
    NULL,   /* destroy: static singleton stays allocated */
    xaml_dp_token_reject_iids,
    ARRAY_SIZE( xaml_dp_token_reject_iids ),
    xaml_dp_token_faces,
    ARRAY_SIZE( xaml_dp_token_faces ),
};

static HRESULT WINAPI xaml_dp_token_obj_QI( IInspectable *iface, REFIID iid, void **out )
{
    struct xaml_dp_token_obj_s *impl = CONTAINING_RECORD( iface, struct xaml_dp_token_obj_s, IInspectable_iface );
    HRESULT hr;

    if (!out) return E_POINTER;
    hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr == E_NOINTERFACE && !IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        /* Preserved historical catch-all: the stub accepted any other IID and
         * echoed the interface pointer. */
        *out = iface;
        return S_OK;
    }
    return hr;
}
static ULONG WINAPI xaml_dp_token_obj_AddRef( IInspectable *iface )
{
    struct xaml_dp_token_obj_s *impl = CONTAINING_RECORD( iface, struct xaml_dp_token_obj_s, IInspectable_iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI xaml_dp_token_obj_Release( IInspectable *iface )
{
    struct xaml_dp_token_obj_s *impl = CONTAINING_RECORD( iface, struct xaml_dp_token_obj_s, IInspectable_iface );
    return winrt_obj_release( &impl->core );
}

static const void *xaml_dp_token_vtbl[] =
{
    xaml_dp_token_obj_QI, xaml_dp_token_obj_AddRef, xaml_dp_token_obj_Release,
    xaml_dp_token_GetIids, xaml_dp_token_GetName, xaml_dp_token_GetTrust,
};
static struct xaml_dp_token_obj_s xaml_dp_token_obj =
    { { (const IInspectableVtbl *)xaml_dp_token_vtbl } };

void * WINAPI uwp_test_xaml_dp_token( void )
{
    return &xaml_dp_token_obj.IInspectable_iface;
}

static HRESULT WINAPI xaml_uielem_statics_getter( void *iface, void **out )
{
    if (out) *out = &xaml_dp_token_obj.IInspectable_iface;
    return S_OK;
}
static HRESULT WINAPI xaml_uielem_statics_noop( void *iface, void *arg )
{
    return S_OK;
}
static const void *xaml_uielem_statics_vtbl[128] =
{
    [0] = xaml_uielem_statics_obj_QI,
    [1] = xaml_uielem_statics_obj_AddRef,
    [2] = xaml_uielem_statics_obj_Release,
    [3] = xaml_dp_token_GetIids,
    [4] = xaml_dp_token_GetName,
    [5] = xaml_dp_token_GetTrust,
    [6 ... 85] = xaml_uielem_statics_getter,
    [86 ... 127] = xaml_uielem_statics_noop,
};
static struct xaml_uielem_statics_obj_s xaml_uielem_statics_obj =
    { { (const IInspectableVtbl *)xaml_uielem_statics_vtbl } };

static const void *scb_factory_vtbl[] =
{
    winui_scb_factory_obj_QI, winui_scb_factory_obj_AddRef, winui_scb_factory_obj_Release,
    xaml_dp_token_GetIids, xaml_dp_token_GetName, xaml_dp_token_GetTrust,
    scb_factory_CreateInstanceWithColor,
};
static struct winui_scb_factory_obj_s winui_scb_factory_obj =
    { { (const IInspectableVtbl *)scb_factory_vtbl } };

static const GUID IID_IUserControlFactory =
    { 0x61ac9074, 0xaab3, 0x50b8, { 0x8b, 0x18, 0xd4, 0xd2, 0x57, 0x3a, 0x52, 0x35 } };
static const GUID IID_IUserControlStatics =
    { 0x575e8fa1, 0x2e2d, 0x5857, { 0x9a, 0x93, 0x6b, 0x11, 0xe5, 0x43, 0x16, 0xba } };
const GUID IID_IUserControl =
    { 0xab8a0a51, 0x44cf, 0x5337, { 0xad, 0x77, 0x8e, 0xda, 0x17, 0x95, 0xe9, 0xf6 } };
const GUID IID_IBorder =
    { 0x1ca13b47, 0xff5c, 0x5abc, { 0xa4, 0x11, 0xa1, 0x77, 0xdf, 0x94, 0x82, 0xa9 } };
const GUID IID_IStackPanel =
    { 0x493ab00b, 0x3a6a, 0x5e4a, { 0x94, 0x52, 0x40, 0x7c, 0xd5, 0x19, 0x74, 0x06 } };
static const GUID IID_IButtonFactory =
    { 0xfe393422, 0xd91c, 0x57b1, { 0x9a, 0x9c, 0x2c, 0x7e, 0x3f, 0x41, 0xf7, 0x7c } };
const GUID IID_IButton =
    { 0x216c183d, 0xd07a, 0x5aa5, { 0xb8, 0xa4, 0x03, 0x00, 0xa2, 0x68, 0x3e, 0x87 } };
const GUID IID_IButtonBase =
    { 0x65714269, 0x2473, 0x5327, { 0xa6, 0x52, 0x0e, 0xa6, 0xbc, 0xe7, 0xf4, 0x03 } };
const GUID IID_IStyle =
    { 0x65e1d164, 0x572f, 0x5b0e, { 0xa8, 0x0f, 0x9c, 0x02, 0x44, 0x1f, 0xac, 0x49 } };
const GUID IID_ICanvas =
    { 0x70e05ac4, 0xd38d, 0x4bab, { 0x83, 0x1f, 0x4a, 0x22, 0xef, 0x52, 0xac, 0x86 } };
const GUID IID_IProgressRing =
    { 0x2670d03f, 0xe28c, 0x5652, { 0xbe, 0xe2, 0xb5, 0x21, 0x2e, 0xbd, 0xf7, 0xff } };
const GUID IID_IImage_WinUI =
    { 0x495b7402, 0x9af3, 0x4e50, { 0xaa, 0x90, 0x03, 0x38, 0x8f, 0x30, 0x86, 0xd2 } };



static inline struct xaml_frame *impl_from_frame( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_frame, IInspectable_iface );
}

/* Phase D3: the frozen struct xaml_frame layout stays untouched; the dynamic
 * frame instances run their QI/refcount through a trailing winrt_object.h flat
 * core inside a file-local container.  Slot 0 is the canonical IInspectable
 * face, the DependencyObject helper slot is served at its raw vtbl-pointer
 * field offset, and the combase tracker arm keeps serving the wine tracker IID
 * while tracker target, weak source and IMarshal stay rejected. */
struct xaml_frame_ext
{
    struct xaml_frame frame;
    struct winrt_obj core;
};

static inline struct xaml_frame_ext *frame_ext_from_frame( struct xaml_frame *impl )
{
    return CONTAINING_RECORD( impl, struct xaml_frame_ext, frame );
}

static void WINAPI frame_destroy( struct winrt_obj *obj )
{
    struct xaml_frame_ext *ext = CONTAINING_RECORD( obj, struct xaml_frame_ext, core );
    struct xaml_frame *impl = &ext->frame;
    int i;

    for (i = 0; i < impl->prop_count; i++)
        if (impl->props[i].value) IInspectable_Release( impl->props[i].value );
    if (impl->visual) IDCompositionVisual_Release( impl->visual );
    if (impl->content) IInspectable_Release( impl->content );
    free( ext );
}

static const struct winrt_flat_face_entry frame_faces[] =
{
    { &IID_IFrame_UWP, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_INavigate_UWP, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IUIElement_UWP, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IUIElement_WinUI, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IFrameworkElement_UWP, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IFrameworkElement_WinUI, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IContentControl_UWP, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IContentControl_WinUI, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IUserControl, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IControl_g, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IControl_WinUI, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IGrid, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IPanel, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_ICanvas, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IStackPanel, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IBorder, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IButton, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IButtonBase, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IRowDefinition, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IColumnDefinition, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IDataTemplate_UWP, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IProgressRing, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IImage_WinUI, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IStyle, offsetof( struct xaml_frame, IInspectable_iface ) },
    { &IID_IDependencyObject_UWP, offsetof( struct xaml_frame, IDependencyObject_iface ) },
    { &IID_IDependencyObject_WinUI, offsetof( struct xaml_frame, IDependencyObject_iface ) },
};
static const GUID *const frame_reject_iids[] =
{
    &IID_IReferenceTrackerTarget,
    &IID_IWeakReferenceSource,
    &IID_IMarshal,
};
static const struct winrt_type frame_type =
{
    "Windows.UI.Xaml.Controls.Frame",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,
    frame_destroy,
    frame_reject_iids,
    ARRAY_SIZE( frame_reject_iids ),
    frame_faces,
    ARRAY_SIZE( frame_faces ),
};

static HRESULT WINAPI frame_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct xaml_frame *impl = impl_from_frame( iface );
    struct xaml_frame_ext *ext = frame_ext_from_frame( impl );
    HRESULT hr;

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    hr = winrt_obj_qi( &ext->core, iface, iid, out );
    if (hr == E_NOINTERFACE &&
        (IsEqualGUID( iid, &IID_IDCompositionVisual ) ||
         IsEqualGUID( iid, &IID_IDCompositionVisual2 )) &&
        impl->visual)
    {
        *out = impl->visual;
        IDCompositionVisual_AddRef( impl->visual );
        return S_OK;
    }
    return hr;
}

static ULONG WINAPI frame_AddRef( IInspectable *iface )
{
    struct xaml_frame *impl = impl_from_frame( iface );
    struct xaml_frame_ext *ext = frame_ext_from_frame( impl );
    ULONG ref = winrt_obj_addref( &ext->core );
    TRACE( "iface %p ref %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI frame_Release( IInspectable *iface )
{
    struct xaml_frame *impl = impl_from_frame( iface );
    struct xaml_frame_ext *ext = frame_ext_from_frame( impl );
    ULONG ref = winrt_obj_release( &ext->core );
    TRACE( "iface %p ref %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI frame_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI frame_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Controls.Frame", 30, name );
}

static HRESULT WINAPI frame_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI frame_get_Content( void *iface, void **value )
{
    struct xaml_frame *impl = impl_from_frame( iface );
    TRACE( "iface %p, value %p\n", iface, value );
    if (!value) return E_POINTER;
    *value = impl->content;
    if (*value) IInspectable_AddRef( (IInspectable *)*value );
    return S_OK;
}

static HRESULT WINAPI frame_put_Content( void *iface, void *value )
{
    struct xaml_frame *impl = impl_from_frame( iface );
    TRACE( "iface %p, value %p\n", iface, value );
    if (impl->content)
    {
        if (impl->visual) IDCompositionVisual_RemoveAllVisuals( impl->visual );
        IInspectable_Release( impl->content );
    }
    impl->content = (IInspectable *)value;
    if (impl->content)
    {
        IInspectable_AddRef( impl->content );
        if (impl->visual)
        {
            IDCompositionVisual *child_visual = NULL;
            if (SUCCEEDED(IInspectable_QueryInterface( impl->content, &IID_IDCompositionVisual, (void **)&child_visual )))
            {
                IDCompositionVisual_AddVisual( impl->visual, child_visual, TRUE, NULL );
                IDCompositionVisual_Release( child_visual );
            }
        }
    }
    return S_OK;
}

static HRESULT WINAPI frame_stub_zero32( void *iface, INT32 *out )
{
    if (out) *out = 0;
    return S_OK;
}

static HRESULT WINAPI frame_stub_zero_bool( void *iface, boolean *out )
{
    if (out) *out = FALSE;
    return S_OK;
}

static HRESULT WINAPI frame_stub_zero_typename( void *iface, TypeName *out )
{
    if (out)
    {
        out->Name = NULL;
        out->Kind = 0;
    }
    return S_OK;
}

static HRESULT WINAPI frame_stub_zero_hstring( void *iface, HSTRING *out )
{
    if (out) *out = NULL;
    return S_OK;
}

static HRESULT WINAPI frame_stub_ok( void *iface, ... )
{
    return S_OK;
}

static HRESULT WINAPI frame_event_add( void *iface, void *handler, EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p\n", iface, handler, token );
    if (token) token->value = 1;
    return S_OK;
}

static HRESULT WINAPI frame_event_remove( void *iface, EventRegistrationToken token )
{
    return S_OK;
}

static HRESULT WINAPI frame_NavigateWithParam( void *iface, void *type_name_ptr, void *param, boolean *result )
{
    struct xaml_frame *impl = impl_from_frame( iface );
    TypeName *type = (TypeName *)type_name_ptr;
    const WCHAR *name = NULL;

    if (type && type->Name) name = WindowsGetStringRawBuffer( type->Name, NULL );
    TRACE( "iface %p, type %s, param %p, result %p\n",
           iface, debugstr_w( name ), param, result );

    if (name && !impl->content)
    {
        HRESULT hr = xaml_create_page( type_name_ptr, &impl->content );
        TRACE( "xaml_create_page(%s) returned hr %#lx, content %p\n", debugstr_w( name ), hr, impl->content );
        if (SUCCEEDED(hr) && impl->content && impl->visual)
        {
            IDCompositionVisual *page_visual = NULL;
            if (SUCCEEDED(IInspectable_QueryInterface( impl->content, &IID_IDCompositionVisual, (void **)&page_visual )))
            {
                IDCompositionVisual_AddVisual( impl->visual, page_visual, TRUE, NULL );
                IDCompositionVisual_Release( page_visual );
            }
        }
        xaml_window_present_current();
    }

    if (result) *result = TRUE;
    return S_OK;
}

static HRESULT WINAPI frame_Navigate( void *iface, void *type_name_ptr, boolean *result )
{
    return frame_NavigateWithParam( iface, type_name_ptr, NULL, result );
}

HRESULT WINAPI frame_generic_slot( void *iface, ... )
{
    TRACE( "frame generic slot called on %p\n", iface );
    return S_OK;
}

static const void *frame_vtbl[] =
{
    frame_QueryInterface,         /* 0: QI */
    frame_AddRef,                 /* 1: AddRef */
    frame_Release,                /* 2: Release */
    frame_GetIids,                /* 3: GetIids */
    frame_GetRuntimeClassName,    /* 4: GetRuntimeClassName */
    frame_GetTrustLevel,          /* 5: GetTrustLevel */
    frame_get_Content,            /* 6: get_Content */
    frame_put_Content,            /* 7: put_Content */
    frame_stub_zero32,            /* 8: get_CacheSize */
    frame_stub_ok,                /* 9: put_CacheSize */
    frame_stub_zero_bool,         /* 10: get_CanGoBack */
    frame_stub_zero_bool,         /* 11: get_CanGoForward */
    frame_event_add,              /* 12: add_Navigated */
    frame_event_remove,           /* 13: remove_Navigated */
    frame_event_add,              /* 14: add_Navigating */
    frame_event_remove,           /* 15: remove_Navigating */
    frame_event_add,              /* 16: add_NavigationFailed */
    frame_event_remove,           /* 17: remove_NavigationFailed */
    frame_event_add,              /* 18: add_NavigationStopped */
    frame_event_remove,           /* 19: remove_NavigationStopped */
    frame_stub_zero_typename,     /* 20: get_SourcePageType */
    frame_stub_ok,                /* 21: put_SourcePageType */
    frame_stub_zero_typename,     /* 22: get_CurrentSourcePageType */
    frame_Navigate,               /* 23: Navigate */
    frame_NavigateWithParam,      /* 24: NavigateWithParam */
    frame_stub_ok,                /* 25: GoBack */
    frame_stub_ok,                /* 26: GoForward */
    frame_stub_zero_hstring,      /* 27: GetNavigationState */
    frame_stub_ok,                /* 28: SetNavigationState */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
};

static inline struct xaml_frame *impl_from_depobj( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_frame, IDependencyObject_iface );
}

static HRESULT WINAPI frame_do_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct xaml_frame *impl = impl_from_depobj( iface );
    return frame_QueryInterface( &impl->IInspectable_iface, iid, out );
}

static ULONG WINAPI frame_do_AddRef( void *iface )
{
    struct xaml_frame *impl = impl_from_depobj( iface );
    return frame_AddRef( &impl->IInspectable_iface );
}

static ULONG WINAPI frame_do_Release( void *iface )
{
    struct xaml_frame *impl = impl_from_depobj( iface );
    return frame_Release( &impl->IInspectable_iface );
}

static HRESULT WINAPI frame_do_GetIids( void *iface, ULONG *count, IID **iids )
{
    return frame_GetIids( NULL, count, iids );
}

static HRESULT WINAPI frame_do_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return frame_GetRuntimeClassName( NULL, name );
}

static HRESULT WINAPI frame_do_GetTrustLevel( void *iface, TrustLevel *level )
{
    return frame_GetTrustLevel( NULL, level );
}

static HRESULT WINAPI frame_do_GetValue( void *iface, void *dp, IInspectable **value )
{
    struct xaml_frame *impl = impl_from_depobj( iface );
    int i;

    TRACE( "iface %p, dp %p, value %p.\n", iface, dp, value );
    if (!value) return E_POINTER;
    *value = NULL;
    for (i = 0; i < impl->prop_count; i++)
    {
        if (impl->props[i].dp == dp)
        {
            *value = impl->props[i].value;
            if (*value) IInspectable_AddRef( *value );
            return S_OK;
        }
    }
    return S_OK;
}

static HRESULT WINAPI frame_do_SetValue( void *iface, void *dp, IInspectable *value )
{
    struct xaml_frame *impl = impl_from_depobj( iface );
    int i;

    TRACE( "iface %p, dp %p, value %p.\n", iface, dp, value );
    for (i = 0; i < impl->prop_count; i++)
    {
        if (impl->props[i].dp == dp)
        {
            if (impl->props[i].value) IInspectable_Release( impl->props[i].value );
            impl->props[i].value = value;
            if (value) IInspectable_AddRef( value );
            return S_OK;
        }
    }
    if (impl->prop_count < (int)ARRAY_SIZE(impl->props))
    {
        impl->props[impl->prop_count].dp = dp;
        impl->props[impl->prop_count].value = value;
        if (value) IInspectable_AddRef( value );
        impl->prop_count++;
    }
    return S_OK;
}

static HRESULT WINAPI frame_do_ClearValue( void *iface, void *dp )
{
    return frame_do_SetValue( iface, dp, NULL );
}

static HRESULT WINAPI frame_do_GetAnimationBaseValue( void *iface, void *dp, IInspectable **value )
{
    return frame_do_GetValue( iface, dp, value );
}

static HRESULT WINAPI frame_do_get_Dispatcher( void *iface, void **value )
{
    return uwp_do_get_Dispatcher( iface, value );
}

static HRESULT WINAPI frame_do_RegisterPropertyChangedCallback( void *iface, void *dp, void *cb, INT64 *token )
{
    if (token) *token = 1;
    return S_OK;
}

static HRESULT WINAPI frame_do_UnregisterPropertyChangedCallback( void *iface, void *dp, INT64 token )
{
    return S_OK;
}

static const void *frame_depobj_vtbl[] =
{
    frame_do_QueryInterface,
    frame_do_AddRef,
    frame_do_Release,
    frame_do_GetIids,
    frame_do_GetRuntimeClassName,
    frame_do_GetTrustLevel,
    frame_do_GetValue,
    frame_do_SetValue,
    frame_do_ClearValue,
    frame_do_GetValue, /* ReadLocalValue */
    frame_do_GetAnimationBaseValue,
    frame_do_get_Dispatcher,
    frame_do_RegisterPropertyChangedCallback,
    frame_do_UnregisterPropertyChangedCallback,
};

static HRESULT frame_create( IInspectable *outer, IInspectable **inner, void **instance )
{
    struct xaml_frame_ext *ext;
    struct xaml_frame *impl;

    if (!instance) return E_POINTER;
    if (!(ext = calloc( 1, sizeof(*ext) ))) return E_OUTOFMEMORY;
    impl = &ext->frame;

    impl->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)frame_vtbl;
    impl->IDependencyObject_iface = frame_depobj_vtbl;
    impl->ref = 1;
    impl->outer = outer;
    winrt_obj_init_flat_refs( &ext->core, &frame_type, &impl->IInspectable_iface, 1 );
    xaml_create_dcomp_visual( &impl->visual );

    if (inner)
    {
        *inner = &impl->IInspectable_iface;
        IInspectable_AddRef( *inner );
    }
    *instance = &impl->IInspectable_iface;
    return S_OK;
}

/* Frame factory */
IDependencyProperty *wv2_source_dp;

/* Phase A4d: the Frame/Page singleton factories run through winrt_object.h
 * flat cores (FLAT|AGILE|FIXED, refs 2/1).  The legacy frame_factory helpers
 * stay live for the sibling class factories in winui_controls_ext.c that
 * embed the same struct; only the frame.c-owned singletons take the core
 * path.  Tracker targets, weak sources and IMarshal stay declined while the
 * combase tracker arm is served by the default resolver, and the legacy
 * arms (statics/scb objects, composable aliases) remain in the fallback. */
static struct frame_factory frame_factory_obj;
static struct winrt_obj frame_factory_core;
static const GUID IID_ITextBlockStatics_WinUI =
    { 0x3187104b, 0x65c2, 0x5e53, { 0xb8, 0x89, 0xc8, 0x27, 0x2b, 0x13, 0x14, 0xcd } };
static const GUID IID_IControlFactory_WinUI =
    { 0x25159233, 0x9438, 0x5534, { 0xae, 0xb9, 0x00, 0xeb, 0x05, 0x9c, 0xf7, 0x3f } };
static const GUID IID_IFrameworkElementFactory_WinUI =
    { 0x894e2704, 0x14e7, 0x569a, { 0xb2, 0x1e, 0xaf, 0xc7, 0xdf, 0x71, 0x45, 0xa1 } };
static const struct winrt_flat_face_entry frame_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IGridStatics, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IRowDefinitionStatics, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IColumnDefinitionStatics, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IWebView2Statics, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IUserControlStatics, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_ITextBlockStatics_WinUI, offsetof( struct frame_factory, IActivationFactory_iface ) },
    { &IID_IFrameFactory_UWP, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IPageFactory_UWP, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IGridFactory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IStackPanelFactory_UWP, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IStackPanelFactory_WinUI, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IPanelFactory_UWP, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IPanelFactory_UWP2, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IPanelFactory_WinUI3, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IRoutedEventArgsFactory_WinUI3, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IContentControlFactory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IWebView2Factory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IWebView2Factory2, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IUserControlFactory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IButtonFactory, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IControlFactory_WinUI, offsetof( struct frame_factory, IComposableFactory_iface ) },
    { &IID_IFrameworkElementFactory_WinUI, offsetof( struct frame_factory, IComposableFactory_iface ) },
};
static const GUID *const frame_factory_reject_iids[] =
{
    &IID_IReferenceTrackerTarget,
    &IID_IWeakReferenceSource,
    &IID_IMarshal,
};
static const struct winrt_type frame_factory_type =
{
    "Windows.UI.Xaml.Controls.Frame",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    frame_factory_reject_iids,
    ARRAY_SIZE( frame_factory_reject_iids ),
    frame_factory_faces,
    ARRAY_SIZE( frame_factory_faces ),
};

static inline struct frame_factory *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct frame_factory, IActivationFactory_iface );
}

static inline struct frame_factory *impl_from_IComposableFactory( void *iface )
{
    return CONTAINING_RECORD( iface, struct frame_factory, IComposableFactory_iface );
}

static inline struct frame_factory *impl_from_IStatics( void *iface )
{
    return CONTAINING_RECORD( iface, struct frame_factory, IStatics_iface );
}

HRESULT WINAPI statics_factory_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct frame_factory *impl = impl_from_IStatics( iface );
    return frame_factory_QueryInterface( &impl->IActivationFactory_iface, iid, out );
}
ULONG WINAPI statics_factory_AddRef( IInspectable *iface )
{
    struct frame_factory *impl = impl_from_IStatics( iface );
    return frame_factory_AddRef( &impl->IActivationFactory_iface );
}
ULONG WINAPI statics_factory_Release( IInspectable *iface )
{
    struct frame_factory *impl = impl_from_IStatics( iface );
    return frame_factory_Release( &impl->IActivationFactory_iface );
}

HRESULT WINAPI composable_factory_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct frame_factory *impl = impl_from_IComposableFactory( iface );
    return frame_factory_QueryInterface( &impl->IActivationFactory_iface, iid, out );
}
ULONG WINAPI composable_factory_AddRef( IInspectable *iface )
{
    struct frame_factory *impl = impl_from_IComposableFactory( iface );
    return frame_factory_AddRef( &impl->IActivationFactory_iface );
}
ULONG WINAPI composable_factory_Release( IInspectable *iface )
{
    struct frame_factory *impl = impl_from_IComposableFactory( iface );
    return frame_factory_Release( &impl->IActivationFactory_iface );
}

HRESULT WINAPI frame_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct frame_factory *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (impl == &frame_factory_obj)
    {
        HRESULT hr = winrt_obj_qi( &frame_factory_core, iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }
    else if (impl->core.type)
    {
        HRESULT hr = winrt_obj_qi( &impl->core, iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }

    if (!out) return E_POINTER;

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }

    if (IsEqualGUID( iid, &IID_IReferenceTracker ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget_WinUI ) ||
        IsEqualGUID( iid, &IID_IWeakReferenceSource ) ||
        IsEqualGUID( iid, &IID_IMarshal ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }

    if (IsEqualGUID( iid, &IID_IWebView2Statics ) && impl->IStatics_iface.lpVtbl)
    {
        *out = &impl->IStatics_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ) ||
        IsEqualGUID( iid, &IID_IGridStatics ) ||
        IsEqualGUID( iid, &IID_IRowDefinitionStatics ) ||
        IsEqualGUID( iid, &IID_IColumnDefinitionStatics ) ||
        IsEqualGUID( iid, &IID_IWebView2Statics ) ||
        IsEqualGUID( iid, &IID_IUserControlStatics ))
    {
        *out = &impl->IActivationFactory_iface;
        IActivationFactory_AddRef( iface );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ITextBlockStatics_WinUI ))
    {
        *out = &impl->IActivationFactory_iface;
        IActivationFactory_AddRef( iface );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IReferenceTracker ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }

    if (IsEqualGUID( iid, &IID_IUIElementStatics_WinUI3 ))
    {
        *out = &xaml_uielem_statics_obj.IInspectable_iface;
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_ISolidColorBrushFactory_WinUI3 ))
    {
        *out = &winui_scb_factory_obj.IInspectable_iface;
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IFrameFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IPageFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IGridFactory ) ||
        IsEqualGUID( iid, &IID_IStackPanelFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IStackPanelFactory_WinUI ) ||
        IsEqualGUID( iid, &IID_IPanelFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IPanelFactory_UWP2 ) ||
        IsEqualGUID( iid, &IID_IPanelFactory_WinUI3 ) ||
        IsEqualGUID( iid, &IID_IRoutedEventArgsFactory_WinUI3 ) ||
        IsEqualGUID( iid, &IID_IContentControlFactory ) ||
        IsEqualGUID( iid, &IID_IWebView2Factory ) ||
        IsEqualGUID( iid, &IID_IWebView2Factory2 ) ||
        IsEqualGUID( iid, &IID_IUserControlFactory ) ||
        IsEqualGUID( iid, &IID_IButtonFactory ))
    {
        *out = &impl->IComposableFactory_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IControlFactory_WinUI ) ||
        IsEqualGUID( iid, &IID_IFrameworkElementFactory_WinUI ))
    {
        *out = &impl->IComposableFactory_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }
    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

ULONG WINAPI frame_factory_AddRef( IActivationFactory *iface )
{
    struct frame_factory *impl = impl_from_IActivationFactory( iface );
    if (impl == &frame_factory_obj)
        return winrt_obj_addref( &frame_factory_core );
    if (impl->core.type)
        return winrt_obj_addref( &impl->core );
    return InterlockedIncrement( &impl->ref );
}

ULONG WINAPI frame_factory_Release( IActivationFactory *iface )
{
    struct frame_factory *impl = impl_from_IActivationFactory( iface );
    if (impl == &frame_factory_obj)
        return winrt_obj_release( &frame_factory_core );
    if (impl->core.type)
        return winrt_obj_release( &impl->core );
    return InterlockedDecrement( &impl->ref );
}

HRESULT WINAPI frame_factory_GetIids( IActivationFactory *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

HRESULT WINAPI frame_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Controls.Frame", 30, name );
}

HRESULT WINAPI frame_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI frame_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    return frame_create( NULL, NULL, (void **)instance );
}

static HRESULT WINAPI frame_factory_CreateInstance( void *iface, void *outer, void **inner, void **instance )
{
    TRACE( "iface %p, outer %p, inner %p, instance %p\n", iface, outer, inner, instance );
    return frame_create( (IInspectable *)outer, (IInspectable **)inner, instance );
}

static const void *frame_factory_vtbl[] =
{
    frame_factory_QueryInterface,
    frame_factory_AddRef,
    frame_factory_Release,
    frame_factory_GetIids,
    frame_factory_GetRuntimeClassName,
    frame_factory_GetTrustLevel,
    frame_factory_ActivateInstance,  /* slot 6: ActivateInstance */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot,
};

static const void *composable_factory_vtbl[] =
{
    composable_factory_QueryInterface,     /* 0: QI */
    composable_factory_AddRef,             /* 1: AddRef */
    composable_factory_Release,            /* 2: Release */
    frame_factory_GetIids,                 /* 3: GetIids */
    frame_factory_GetRuntimeClassName,     /* 4: GetRuntimeClassName */
    frame_factory_GetTrustLevel,           /* 5: GetTrustLevel */
    frame_factory_CreateInstance,          /* 6: CreateInstance(outer, inner, instance) */
    frame_factory_CreateInstance,          /* 7 */
    frame_factory_CreateInstance,          /* 8 */
    frame_factory_CreateInstance,          /* 9 */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot,
};

static struct frame_factory frame_factory_obj =
{
    {(const struct IActivationFactoryVtbl *)frame_factory_vtbl},
    {(const struct IInspectableVtbl *)composable_factory_vtbl},
    1,
    { NULL }, { 0 } }; /* Phase B6: fill trailing flat core per-object */

IActivationFactory *frame_factory = &frame_factory_obj.IActivationFactory_iface;

/* Windows.UI.Xaml.Controls.Page */
struct xaml_page
{
    IInspectable IInspectable_iface;
    const void *IDependencyObject_iface;
    IWeakReferenceSource IWeakReferenceSource_iface;
    IWeakReference IWeakReference_iface;
    LONG ref;
    IInspectable *outer;
    IInspectable *content;
    IDCompositionVisual *visual;
    struct xaml_frame_prop props[32];
    int prop_count;
};

/* Phase D3: struct xaml_page keeps its frozen layout; heap page instances run
 * through a trailing winrt_object.h flat core in a file-local container.
 * Slot 0 is the canonical IInspectable face, IDependencyObject_iface and the
 * embedded weak-source face are served at their frozen field offsets, and the
 * wine tracker IID / tracker target / IMarshal stay rejected (no tracker arm
 * on Page).  page_ws/page_wr keep their custom WeakReference vtbls and outer
 * Resolve forwarding, now sharing the winrt core refcount. */
struct xaml_page_ext
{
    struct xaml_page page;
    struct winrt_obj core;
};

static inline struct xaml_page_ext *page_ext_from_page( struct xaml_page *impl )
{
    return CONTAINING_RECORD( impl, struct xaml_page_ext, page );
}

static void WINAPI page_destroy( struct winrt_obj *obj )
{
    struct xaml_page_ext *ext = CONTAINING_RECORD( obj, struct xaml_page_ext, core );
    struct xaml_page *impl = &ext->page;
    int i;

    for (i = 0; i < impl->prop_count; i++)
        if (impl->props[i].value) IInspectable_Release( impl->props[i].value );
    if (impl->visual) IDCompositionVisual_Release( impl->visual );
    if (impl->content) IInspectable_Release( impl->content );
    free( ext );
}

static const struct winrt_flat_face_entry page_faces[] =
{
    { &IID_IFrame_UWP, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_INavigate_UWP, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IUIElement_UWP, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IUIElement_WinUI, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IFrameworkElement_UWP, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IFrameworkElement_WinUI, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IContentControl_UWP, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IContentControl_WinUI, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IUserControl, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IControl_g, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IControl_WinUI, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IGrid, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IPanel, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_ICanvas, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IStackPanel, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IBorder, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IButton, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IButtonBase, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IRowDefinition, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IColumnDefinition, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IDataTemplate_UWP, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IProgressRing, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IImage_WinUI, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IStyle, offsetof( struct xaml_page, IInspectable_iface ) },
    { &IID_IDependencyObject_UWP, offsetof( struct xaml_page, IDependencyObject_iface ) },
    { &IID_IDependencyObject_WinUI, offsetof( struct xaml_page, IDependencyObject_iface ) },
    { &IID_IWeakReferenceSource, offsetof( struct xaml_page, IWeakReferenceSource_iface ) },
};
static const GUID *const page_reject_iids[] =
{
    &IID_IReferenceTracker,
    &IID_IReferenceTrackerTarget,
    &IID_IReferenceTrackerTarget_WinUI,
    &IID_IMarshal,
};
static const struct winrt_type page_type =
{
    "Windows.UI.Xaml.Controls.Page",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,
    page_destroy,
    page_reject_iids,
    ARRAY_SIZE( page_reject_iids ),
    page_faces,
    ARRAY_SIZE( page_faces ),
};

static inline struct xaml_page *impl_from_page( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_page, IInspectable_iface );
}

static inline struct xaml_page *impl_from_page_depobj( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_page, IDependencyObject_iface );
}

static HRESULT WINAPI page_QueryInterface( IInspectable *iface, REFIID iid, void **out );
static ULONG WINAPI page_AddRef( IInspectable *iface );
static ULONG WINAPI page_Release( IInspectable *iface );
static HRESULT WINAPI page_GetIids( IInspectable *iface, ULONG *count, IID **iids );
static HRESULT WINAPI page_GetRuntimeClassName( IInspectable *iface, HSTRING *name );
static HRESULT WINAPI page_GetTrustLevel( IInspectable *iface, TrustLevel *level );

static HRESULT WINAPI page_do_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct xaml_page *impl = impl_from_page_depobj( iface );
    return page_QueryInterface( &impl->IInspectable_iface, iid, out );
}

static ULONG WINAPI page_do_AddRef( void *iface )
{
    struct xaml_page *impl = impl_from_page_depobj( iface );
    return page_AddRef( &impl->IInspectable_iface );
}

static ULONG WINAPI page_do_Release( void *iface )
{
    struct xaml_page *impl = impl_from_page_depobj( iface );
    return page_Release( &impl->IInspectable_iface );
}

static HRESULT WINAPI page_do_GetIids( void *iface, ULONG *count, IID **iids )
{
    return page_GetIids( NULL, count, iids );
}

static HRESULT WINAPI page_do_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return page_GetRuntimeClassName( NULL, name );
}

static HRESULT WINAPI page_do_GetTrustLevel( void *iface, TrustLevel *level )
{
    return page_GetTrustLevel( NULL, level );
}

static HRESULT WINAPI page_do_GetValue( void *iface, void *dp, IInspectable **value )
{
    struct xaml_page *impl = impl_from_page_depobj( iface );
    int i;

    TRACE( "iface %p, dp %p, value %p.\n", iface, dp, value );
    if (!value) return E_POINTER;
    *value = NULL;
    for (i = 0; i < impl->prop_count; i++)
    {
        if (impl->props[i].dp == dp)
        {
            *value = impl->props[i].value;
            if (*value) IInspectable_AddRef( *value );
            return S_OK;
        }
    }
    return S_OK;
}

static HRESULT WINAPI page_do_SetValue( void *iface, void *dp, IInspectable *value )
{
    struct xaml_page *impl = impl_from_page_depobj( iface );
    int i;

    TRACE( "iface %p, dp %p, value %p.\n", iface, dp, value );
    for (i = 0; i < impl->prop_count; i++)
    {
        if (impl->props[i].dp == dp)
        {
            if (impl->props[i].value) IInspectable_Release( impl->props[i].value );
            impl->props[i].value = value;
            if (value) IInspectable_AddRef( value );
            return S_OK;
        }
    }
    if (impl->prop_count < (int)ARRAY_SIZE(impl->props))
    {
        impl->props[impl->prop_count].dp = dp;
        impl->props[impl->prop_count].value = value;
        if (value) IInspectable_AddRef( value );
        impl->prop_count++;
    }
    return S_OK;
}

static HRESULT WINAPI page_do_ClearValue( void *iface, void *dp )
{
    return page_do_SetValue( iface, dp, NULL );
}

static HRESULT WINAPI page_do_GetAnimationBaseValue( void *iface, void *dp, IInspectable **value )
{
    return page_do_GetValue( iface, dp, value );
}

static HRESULT WINAPI page_do_get_Dispatcher( void *iface, void **value )
{
    return uwp_do_get_Dispatcher( iface, value );
}

static HRESULT WINAPI page_do_RegisterPropertyChangedCallback( void *iface, void *dp, void *cb, INT64 *token )
{
    if (token) *token = 1;
    return S_OK;
}

static HRESULT WINAPI page_do_UnregisterPropertyChangedCallback( void *iface, void *dp, INT64 token )
{
    return S_OK;
}

static const void *page_depobj_vtbl[] =
{
    page_do_QueryInterface,
    page_do_AddRef,
    page_do_Release,
    page_do_GetIids,
    page_do_GetRuntimeClassName,
    page_do_GetTrustLevel,
    page_do_GetValue,
    page_do_SetValue,
    page_do_ClearValue,
    page_do_GetValue, /* ReadLocalValue */
    page_do_GetAnimationBaseValue,
    page_do_get_Dispatcher,
    page_do_RegisterPropertyChangedCallback,
    page_do_UnregisterPropertyChangedCallback,
};

static HRESULT WINAPI page_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct xaml_page *impl = impl_from_page( iface );
    struct xaml_page_ext *ext = page_ext_from_page( impl );
    HRESULT hr;

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    hr = winrt_obj_qi( &ext->core, iface, iid, out );
    if (hr == E_NOINTERFACE &&
        (IsEqualGUID( iid, &IID_IDCompositionVisual ) ||
         IsEqualGUID( iid, &IID_IDCompositionVisual2 )) &&
        impl->visual)
    {
        *out = impl->visual;
        IDCompositionVisual_AddRef( impl->visual );
        return S_OK;
    }
    return hr;
}

static ULONG WINAPI page_AddRef( IInspectable *iface )
{
    struct xaml_page *impl = impl_from_page( iface );
    struct xaml_page_ext *ext = page_ext_from_page( impl );
    return winrt_obj_addref( &ext->core );
}

static ULONG WINAPI page_Release( IInspectable *iface )
{
    struct xaml_page *impl = impl_from_page( iface );
    struct xaml_page_ext *ext = page_ext_from_page( impl );
    return winrt_obj_release( &ext->core );
}

static HRESULT WINAPI page_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI page_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Controls.Page", 29, name );
}

static HRESULT WINAPI page_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static const void *page_vtbl[] =
{
    page_QueryInterface,         /* 0: QI */
    page_AddRef,                 /* 1: AddRef */
    page_Release,                /* 2: Release */
    page_GetIids,                /* 3: GetIids */
    page_GetRuntimeClassName,    /* 4: GetRuntimeClassName */
    page_GetTrustLevel,          /* 5: GetTrustLevel */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
};

static inline struct xaml_page *impl_from_page_ws( IWeakReferenceSource *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_page, IWeakReferenceSource_iface );
}
static HRESULT WINAPI page_ws_QueryInterface( IWeakReferenceSource *iface, REFIID iid, void **out )
{
    return page_QueryInterface( &impl_from_page_ws( iface )->IInspectable_iface, iid, out );
}
static ULONG WINAPI page_ws_AddRef( IWeakReferenceSource *iface ) { return page_AddRef( &impl_from_page_ws( iface )->IInspectable_iface ); }
static ULONG WINAPI page_ws_Release( IWeakReferenceSource *iface ) { return page_Release( &impl_from_page_ws( iface )->IInspectable_iface ); }
static HRESULT WINAPI page_ws_GetWeakReference( IWeakReferenceSource *iface, IWeakReference **out )
{
    struct xaml_page *impl = impl_from_page_ws( iface );
    if (!out) return E_POINTER;
    *out = &impl->IWeakReference_iface;
    IWeakReference_AddRef( *out );
    return S_OK;
}
static const IWeakReferenceSourceVtbl page_ws_vtbl =
{
    page_ws_QueryInterface, page_ws_AddRef, page_ws_Release, page_ws_GetWeakReference,
};

static inline struct xaml_page *impl_from_page_wr( IWeakReference *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_page, IWeakReference_iface );
}
static HRESULT WINAPI page_wr_QueryInterface( IWeakReference *iface, REFIID iid, void **out )
{
    struct xaml_page *impl = impl_from_page_wr( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IWeakReference ))
    {
        *out = iface;
        page_AddRef( &impl->IInspectable_iface );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI page_wr_AddRef( IWeakReference *iface ) { return page_AddRef( &impl_from_page_wr( iface )->IInspectable_iface ); }
static ULONG WINAPI page_wr_Release( IWeakReference *iface ) { return page_Release( &impl_from_page_wr( iface )->IInspectable_iface ); }
static HRESULT WINAPI page_wr_Resolve( IWeakReference *iface, REFIID iid, IInspectable **out )
{
    struct xaml_page *impl = impl_from_page_wr( iface );
    if (impl->outer) return IInspectable_QueryInterface( impl->outer, iid, (void **)out );
    return page_QueryInterface( &impl->IInspectable_iface, iid, (void **)out );
}
static const IWeakReferenceVtbl page_wr_vtbl =
{
    page_wr_QueryInterface, page_wr_AddRef, page_wr_Release, page_wr_Resolve,
};

static HRESULT page_create( IInspectable *outer, IInspectable **inner, void **instance )
{
    struct xaml_page_ext *ext;
    struct xaml_page *impl;

    if (!instance) return E_POINTER;
    if (!(ext = calloc( 1, sizeof(*ext) ))) return E_OUTOFMEMORY;
    impl = &ext->page;

    impl->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)page_vtbl;
    impl->IDependencyObject_iface = page_depobj_vtbl;
    impl->IWeakReferenceSource_iface.lpVtbl = &page_ws_vtbl;
    impl->IWeakReference_iface.lpVtbl = &page_wr_vtbl;
    impl->ref = 1;
    impl->outer = outer;
    winrt_obj_init_flat_refs( &ext->core, &page_type, &impl->IInspectable_iface, 1 );
    xaml_create_dcomp_visual( &impl->visual );

    if (inner)
    {
        *inner = &impl->IInspectable_iface;
        IInspectable_AddRef( *inner );
    }
    *instance = &impl->IInspectable_iface;
    return S_OK;
}

/* Page factory */
struct page_factory
{
    IActivationFactory IActivationFactory_iface;
    LONG ref;
};

static inline struct page_factory *impl_from_page_factory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct page_factory, IActivationFactory_iface );
}

static const GUID IID_IPageFactory_WinUI =
    { 0xff4357d5, 0xddcd, 0x5129, { 0x9d, 0x0f, 0xd8, 0xae, 0xd2, 0xad, 0xc1, 0xa9 } };

/* Phase A4d: page_factory_obj flat core.  The UWP/WinUI factory aliases all
 * echo the activation slot as before; tracker targets, weak sources and
 * IMarshal stay declined while the combase tracker arm keeps its resolver. */
static struct page_factory page_factory_obj;
static struct winrt_obj page_factory_core;
static const struct winrt_flat_face_entry page_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct page_factory, IActivationFactory_iface ) },
    { &IID_IPageFactory_UWP, offsetof( struct page_factory, IActivationFactory_iface ) },
    { &IID_IPageFactory_WinUI, offsetof( struct page_factory, IActivationFactory_iface ) },
};
static const GUID *const page_factory_reject_iids[] =
{
    &IID_IReferenceTrackerTarget,
    &IID_IWeakReferenceSource,
    &IID_IMarshal,
};
static const struct winrt_type page_factory_type =
{
    "Windows.UI.Xaml.Controls.Page",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    page_factory_reject_iids,
    ARRAY_SIZE( page_factory_reject_iids ),
    page_factory_faces,
    ARRAY_SIZE( page_factory_faces ),
};

static HRESULT WINAPI page_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct page_factory *impl = impl_from_page_factory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (impl == &page_factory_obj)
    {
        HRESULT hr = winrt_obj_qi( &page_factory_core, iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }

    if (!out) return E_POINTER;

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }

    if (IsEqualGUID( iid, &IID_IReferenceTracker ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget_WinUI ) ||
        IsEqualGUID( iid, &IID_IWeakReferenceSource ) ||
        IsEqualGUID( iid, &IID_IMarshal ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ) ||
        IsEqualGUID( iid, &IID_IPageFactory_UWP ) ||
        IsEqualGUID( iid, &IID_IPageFactory_WinUI ))
    {
        *out = &impl->IActivationFactory_iface;
        IActivationFactory_AddRef( iface );
        return S_OK;
    }

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }
    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI page_factory_AddRef( IActivationFactory *iface )
{
    struct page_factory *impl = impl_from_page_factory( iface );
    if (impl == &page_factory_obj)
        return winrt_obj_addref( &page_factory_core );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI page_factory_Release( IActivationFactory *iface )
{
    struct page_factory *impl = impl_from_page_factory( iface );
    if (impl == &page_factory_obj)
        return winrt_obj_release( &page_factory_core );
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI page_factory_GetIids( IActivationFactory *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI page_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Controls.Page", 29, name );
}

static HRESULT WINAPI page_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI page_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    return page_create( NULL, NULL, (void **)instance );
}

static HRESULT WINAPI page_factory_CreateInstance( void *iface, void *outer, void **inner, void **instance )
{
    TRACE( "iface %p, outer %p, inner %p, instance %p\n", iface, outer, inner, instance );
    return page_create( (IInspectable *)outer, (IInspectable **)inner, instance );
}

static const void *page_factory_vtbl[] =
{
    page_factory_QueryInterface,
    page_factory_AddRef,
    page_factory_Release,
    page_factory_GetIids,
    page_factory_GetRuntimeClassName,
    page_factory_GetTrustLevel,
    page_factory_CreateInstance,    /* slot 6: CreateInstance */
    page_factory_CreateInstance,    /* slot 7 */
    page_factory_ActivateInstance,  /* slot 8: ActivateInstance */
    page_factory_CreateInstance,    /* slot 9 */
    page_factory_CreateInstance,    /* slot 10 */
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot, frame_generic_slot, frame_generic_slot, frame_generic_slot,
    frame_generic_slot,
};

static struct page_factory page_factory_obj =
{
    {(const struct IActivationFactoryVtbl *)page_factory_vtbl},
    1,
};

IActivationFactory *page_factory = &page_factory_obj.IActivationFactory_iface;

/* Phase D3 test hook: exposes fresh Frame/Page instances for face-QI parity
 * tests.  kind 0 creates a Frame, kind 1 a Page, kind 2 a Page aggregated
 * onto the static DependencyProperty token object as its outer. */
void * WINAPI uwp_test_xaml_frame_helper( UINT32 kind )
{
    IInspectable *inst = NULL;
    HRESULT hr;

    switch (kind)
    {
    case 0:
        hr = frame_create( NULL, NULL, (void **)&inst );
        break;
    case 1:
        hr = page_create( NULL, NULL, (void **)&inst );
        break;
    case 2:
        hr = page_create( &xaml_dp_token_obj.IInspectable_iface, NULL, (void **)&inst );
        break;
    default:
        return NULL;
    }
    return SUCCEEDED(hr) ? inst : NULL;
}

/* Phase A4d: initialize the frame/page/statics flat cores. */
void frame_objects_init( void )
{
    winrt_obj_init_flat_refs( &xaml_dp_token_obj.core, &xaml_dp_token_type,
                              &xaml_dp_token_obj.IInspectable_iface, 1 );
    winrt_obj_init_flat_refs( &frame_factory_core, &frame_factory_type,
                              &frame_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &page_factory_core, &page_factory_type,
                              &page_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &xaml_uielem_statics_obj.core, &xaml_uielem_statics_type,
                              &xaml_uielem_statics_obj.IInspectable_iface, 1 );
    winrt_obj_init_flat_refs( &winui_scb_factory_obj.core, &winui_scb_factory_type,
                              &winui_scb_factory_obj.IInspectable_iface, 1 );
}

void * WINAPI uwp_test_frame_factory( void )
{
    return &frame_factory_obj.IActivationFactory_iface;
}

void * WINAPI uwp_test_page_factory( void )
{
    return &page_factory_obj.IActivationFactory_iface;
}
