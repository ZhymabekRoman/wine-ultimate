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
#include <math.h>
#include <excpt.h>
#include "wine/exception.h"
#include "private.h"
#include "wine/winrt_tracker_face.h"
#include "app_private.h"
#include "xbf_known_types.h"
#include "weakreference.h"
#define WIDL_using_Windows_ApplicationModel
#define WIDL_using_Windows_Management_Deployment
#include "windows.management.deployment.h"
#define WIDL_using_Windows_UI_Composition
#include "windows.ui.composition.h"
#include "uwp_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);


enum uwp_qi_guard
{
    QI_GUARD_NONE = 0,
    QI_GUARD_TOGGLE_MENU_ITEM,
    QI_GUARD_NOT_TEMPLATE_SELECTOR,
    QI_GUARD_MENU_FLYOUT_SUB_ITEM,
    QI_GUARD_MENU_FLYOUT_ITEM,
    QI_GUARD_AUTOSUGGEST_ALT,
    QI_GUARD_FRAME,
    QI_GUARD_MEDIA_PLAYER,
    QI_GUARD_NAV_TRANSITION,
    QI_GUARD_FLYOUT_ALT,
    QI_GUARD_IMAGE,
    QI_GUARD_EASE,
    QI_GUARD_NAVVIEW_ALT,
    QI_GUARD_NAVVIEW_ITEM,
    QI_GUARD_SCROLL_VIEWER,
    QI_GUARD_NOT_FRAME,
    QI_GUARD_TABVIEW,
    QI_GUARD_NOT_LOADED_SURFACE,
    QI_GUARD_TOGGLE_SWITCH,
    QI_GUARD_COLLECTION,
    QI_GUARD_TWOPANE,
    QI_GUARD_ANIM_ICON,
    QI_GUARD_ANIM_VISUAL_SOURCE,
};

#define UWP_QI_MAP_SIZE 512
#define UWP_QI_FLAG_OCCUPIED 1
#define UWP_QI_FLAG_PARTIAL  2

struct uwp_qi_slot
{
    GUID iid;
    UINT16 off;
    UINT16 alt_off;
    BYTE guard;
    BYTE flags;
};

/* Phase E1: readable static QI descriptor table.  Entries are registered in
 * the exact historical order into the same hash/linear-probe map, preserving
 * first-wins duplicate precedence, partial Data1-3 matching and guards. */
struct uwp_qi_desc
{
    const GUID *iid;
    UINT16 off;
    UINT16 alt_off;
    BYTE guard;
    BYTE flags;
};

#define UWP_QI_D( g, field ) \
    { &(g), (UINT16)offsetof( struct uwp_element, field ), 0, QI_GUARD_NONE, 0 }
#define UWP_QI_DG( g, field, grd ) \
    { &(g), (UINT16)offsetof( struct uwp_element, field ), 0, (grd), 0 }
#define UWP_QI_DA( g, field, alt_field, grd ) \
    { &(g), (UINT16)offsetof( struct uwp_element, field ), \
      (UINT16)offsetof( struct uwp_element, alt_field ), (grd), 0 }
#define UWP_QI_DP( g, field ) \
    { &(g), (UINT16)offsetof( struct uwp_element, field ), 0, QI_GUARD_NONE, UWP_QI_FLAG_PARTIAL }

static struct uwp_qi_slot g_qi_map[UWP_QI_MAP_SIZE];
static INIT_ONCE g_qi_map_once = INIT_ONCE_STATIC_INIT;
static UINT32 g_qi_desc_total;
static UINT32 g_qi_extra_total;
static UINT32 g_qi_firstwins_skipped;

static inline UINT32 uwp_qi_hash( UINT32 data1 )
{
    return (data1 * 2654435761u) >> 23; /* 9 bits -> [0..511] */
}

static void qi_map_put( const GUID *iid, size_t off, size_t alt_off, BYTE guard, BYTE extra_flags )
{
    UINT32 idx = uwp_qi_hash( iid->Data1 ) & (UWP_QI_MAP_SIZE - 1);
    for (;;)
    {
        struct uwp_qi_slot *s = &g_qi_map[idx];
        if (!(s->flags & UWP_QI_FLAG_OCCUPIED))
        {
            s->iid = *iid;
            s->off = (UINT16)off;
            s->alt_off = (UINT16)alt_off;
            s->guard = guard;
            s->flags = (BYTE)(UWP_QI_FLAG_OCCUPIED | extra_flags);
            return;
        }
        /* First registration wins (preserves original if/else precedence) */
        /* First registration wins (preserves original if/else precedence) */
        if ((s->flags & UWP_QI_FLAG_PARTIAL)
            ? (s->iid.Data1 == iid->Data1 && s->iid.Data2 == iid->Data2 && s->iid.Data3 == iid->Data3)
            : IsEqualGUID( &s->iid, iid ))
        {
            g_qi_firstwins_skipped++;
            return;
        }
        idx = (idx + 1) & (UWP_QI_MAP_SIZE - 1);
    }
}

static HRESULT WINAPI uwp_progress_ring_get_IsActive( void *iface, boolean *val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!val) return E_POINTER;
    *val = (impl && impl->is_active) ? TRUE : FALSE;
    return S_OK;
}

static HRESULT WINAPI uwp_progress_ring_put_IsActive( void *iface, boolean val )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (impl)
    {
        BYTE na = val ? 1 : 0;
        impl->local_prop_mask |= UWP_LP_IS_ACTIVE;
        if (impl->is_active != na)
        {
            impl->is_active = na;
            uwp_invalidate_window();
        }
    }
    return S_OK;
}

static const GUID IID_UWP_ELEM_SELF =
    { 0x7a1b2c3d, 0x4e5f, 0x4678, { 0x9a, 0xbc, 0xde, 0xf0, 0x12, 0x34, 0x56, 0x79 } };

const void *uwp_progress_ring_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_progress_ring_get_IsActive,
    [7] = uwp_progress_ring_put_IsActive,
    [8 ... 15] = uwp_generic_noop,
};

/* IViewbox (Microsoft.UI.Xaml.Controls, {510683e8-d0fe-5ef4-85bd-e1131076ac22}):
 * Child first, Stretch second.  Child shares the ContentControl content
 * storage so the XAML executor's tree walk sees the same child; Stretch has
 * no storage behind it yet (accessors are no-ops until a caller needs it). */
static HRESULT WINAPI uwp_vb_get_Child( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (impl && impl->content)
    {
        struct uwp_element *ch = uwp_elem_from_any( impl->content );
        if (ch && ch->outer)
        {
            *out = ch->outer;
            IInspectable_AddRef( (IInspectable *)*out );
            return S_OK;
        }
        *out = impl->content;
        IInspectable_AddRef( (IInspectable *)*out );
    }
    return S_OK;
}

static HRESULT WINAPI uwp_vb_put_Child( void *iface, void *val )
{
    return uwp_cc_put_Content( iface, val );
}

const void *uwp_vb_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_vb_get_Child,
    [7] = uwp_vb_put_Child,
    [8 ... 15] = uwp_generic_noop,
};

static BOOL CALLBACK init_qi_map( INIT_ONCE *once, void *param, void **ctx )
{
    static const GUID IID_IXamlCompositionBrushBaseProtected_UWP =
        { 0x1513f3d8, 0x0457, 0x4e1c, { 0xad, 0x77, 0x11, 0xc1, 0xd9, 0x87, 0x97, 0x43 } };
    static const GUID IID_IXamlCompositionBrushBase_UWP =
        { 0x03e432d9, 0xb35c, 0x4a79, { 0x81, 0x1c, 0xc5, 0x65, 0x20, 0x04, 0xda, 0x0e } };
    static const GUID IID_ILoadedImageSurface_UWP =
        { 0x050c8313, 0x6737, 0x45ba, { 0x85, 0x31, 0x33, 0x09, 0x4f, 0xeb, 0xef, 0x55 } };
    static const GUID IID_ICompositionSurface_UWP =
        { 0x1527540d, 0x42c7, 0x47a6, { 0xa4, 0x08, 0x66, 0x8f, 0x79, 0xa9, 0x0d, 0xfb } };
    static const GUID IID_IListViewBase_UWP =
        { 0x3d0813ba, 0x6890, 0x4537, { 0xbf, 0xe5, 0x79, 0x6d, 0x94, 0x58, 0xed, 0xd6 } };
    static const GUID IID_ISelector_UWP =
        { 0xe30eb3a5, 0xb36b, 0x42dc, { 0x85, 0x27, 0xcd, 0x25, 0x13, 0x6c, 0x08, 0x3c } };
    static const GUID IID_IComboBox_UWP =
        { 0xb9a8d05c, 0xac97, 0x47f1, { 0xa5, 0xf4, 0x3f, 0x9f, 0x4d, 0x4b, 0x11, 0x6c } };
    static const GUID IID_IItemsControl_UWP =
        { 0xf4a91dd8, 0xd979, 0x4381, { 0x86, 0x52, 0xbd, 0xa0, 0x34, 0x2a, 0x76, 0x5e } };
    static const GUID IID_IItemsControl_UWP2 =
        { 0xf4a91dd8, 0xd979, 0x4381, { 0x86, 0x52, 0xbd, 0xa0, 0x34, 0x2a, 0x76, 0x5e } };
    static const GUID IID_IListViewBase2_UWP =
        { 0xd1c2a4f7, 0x78a3, 0x4491, { 0x86, 0xe0, 0x2d, 0xde, 0xbc, 0x00, 0x7a, 0xc5 } };
    static const GUID IID_IListViewBase4_UWP =
        { 0x18b7792b, 0x11dc, 0x4eb6, { 0xa7, 0xbc, 0x74, 0x1a, 0xdb, 0x3e, 0xeb, 0x79 } };
    static const GUID IID_IListView_UWP =
        { 0xf6ce8c6d, 0xfe96, 0x41ad, { 0xa6, 0x4a, 0xc2, 0xb8, 0x1c, 0x4a, 0xf7, 0xf8 } };
    static const GUID IID_IShape_UWP =
        { 0x786f2b75, 0x9aa0, 0x454d, { 0xae, 0x06, 0xa2, 0x46, 0x6e, 0x37, 0xc8, 0x32 } };
    static const GUID IID_IScrollViewer3_Real_UWP =
        { 0x74e9be21, 0x5de2, 0x595e, { 0xbc, 0x08, 0xdb, 0xd3, 0xc5, 0x77, 0x49, 0x2c } };
    static const GUID IID_IScrollAnchorProvider_UWP =
        { 0x6ae99a0f, 0x478c, 0x5440, { 0xb2, 0xc6, 0xea, 0xd4, 0x37, 0x8e, 0xf8, 0xe4 } };
    static const GUID IID_IStateTrigger_UWP =
        { 0x67adef2e, 0xd8d9, 0x49f7, { 0xa1, 0xfd, 0x2e, 0x35, 0xee, 0xdd, 0x23, 0xcd } };
    static const GUID IID_IAdaptiveTrigger_UWP =
        { 0xa5f04119, 0x0cd9, 0x49f1, { 0xa2, 0x3f, 0x44, 0xe5, 0x47, 0xab, 0x9f, 0x1a } };
    static const GUID IID_IBitmapImage_UWP =
        { 0x31af3271, 0xe3b4, 0x442d, { 0xa3, 0x41, 0x4c, 0x02, 0x26, 0xb2, 0x72, 0x5b } };
    static const GUID IID_IBitmapImage_WinUI =
        { 0x5cc29916, 0xa411, 0x5bc2, { 0xa3, 0xc5, 0xa0, 0x0d, 0x99, 0xa5, 0x9d, 0xa8 } };
    static const GUID IID_IBitmapImage2_UWP =
        { 0x1069c1b6, 0x8c9b, 0x4762, { 0xbe, 0x3d, 0x75, 0x9f, 0x56, 0x98, 0xf2, 0xb3 } };
    static const GUID IID_IBitmapImage2_Real_UWP =
        { 0x1069c1b6, 0x8c9b, 0x4762, { 0xbe, 0x3d, 0x75, 0x9f, 0x56, 0x98, 0xf2, 0xb3 } };
    static const GUID IID_IBitmapImage3_UWP =
        { 0xf1de6f26, 0x3c73, 0x453f, { 0xa7, 0xba, 0x9b, 0x85, 0xc1, 0x8b, 0x37, 0x33 } };
    static const GUID IID_IBitmapSource_UWP =
        { 0x23d86411, 0x202f, 0x41b2, { 0x8c, 0x5b, 0xa8, 0xa3, 0xb3, 0x33, 0x80, 0x0b } };
    static const GUID IID_IImageSource_WinUI =
        { 0x6c2038f6, 0xd6d5, 0x55e9, { 0x9b, 0x9e, 0x08, 0x2f, 0x12, 0xdb, 0xff, 0x60 } };
    static const GUID IID_IImageSource_Real_WinUI =
        { 0x8424269d, 0x9b82, 0x534f, { 0x8f, 0xea, 0xaf, 0x5b, 0x5e, 0xf9, 0x6b, 0xf2 } };
    static const GUID IID_IAnimatedVisualPlayer_WinUI =
        { 0xbf7f8865, 0x7b79, 0x5354, { 0x97, 0x88, 0xc2, 0x1e, 0x52, 0x35, 0x91, 0xea } };
    static const GUID IID_IObservableVector_DO =
        { 0xfac6f4d2, 0x96fd, 0x5ceb, { 0x80, 0xbf, 0x46, 0xac, 0x65, 0x29, 0xfc, 0x65 } };
    static const GUID IID_IObservableVector_ICBE =
        { 0xd5644006, 0x717d, 0x512d, { 0x87, 0x85, 0xb4, 0x8c, 0x17, 0xe7, 0x34, 0x68 } };
    static const GUID IID_IVector_DO =
        { 0x771b857e, 0xab5c, 0x5db8, { 0xa0, 0x21, 0x39, 0x7c, 0x92, 0xcd, 0xc4, 0x4c } };
    static const GUID IID_IVector_MBI =
        { 0xef83f4ba, 0x0b73, 0x51d5, { 0xb1, 0x3b, 0x89, 0xa2, 0xb1, 0x56, 0xad, 0x9a } };
    static const GUID IID_IVector_MFIB =
        { 0xf7f1c37b, 0xb4df, 0x5128, { 0xa4, 0x76, 0xfc, 0x83, 0x99, 0xbc, 0x10, 0xaf } };
    static const GUID IID_IVector_Transition_UWP =
        { 0xe798571f, 0x7e3e, 0x5e1a, { 0xaa, 0x55, 0xcb, 0xc9, 0x3b, 0x83, 0xf8, 0x21 } };
    static const GUID IID_IIterable_DO =
        { 0xf66c6bd3, 0x55b4, 0x5bbb, { 0xb8, 0x2a, 0x6d, 0x9c, 0xe3, 0x83, 0x09, 0x1a } };
    static const GUID IID_IVectorView_DO =
        { 0xfe750d77, 0x1307, 0x5df2, { 0xa0, 0x21, 0x1c, 0x7a, 0x8d, 0x6b, 0x80, 0xad } };
    static const GUID IID_IRichTextBlock_Real  = { 0xe5fff9e2, 0xb968, 0x49e7, { 0x97, 0xd4, 0x8c, 0xca, 0x2a, 0xc3, 0xae, 0x7c } };
    static const GUID IID_IRichTextBlock2_Real = { 0x3f209013, 0x03e7, 0x4508, { 0x96, 0x4a, 0x91, 0xae, 0xda, 0xb3, 0xd1, 0x1e } };
    static const GUID p_ITextBlock6            = { 0xce5eb4c8, 0x2f10, 0x4b88, { 0 } };
    static const GUID p_IRichTextBlock6        = { 0x394b0030, 0x9f4e, 0x41e6, { 0 } };
    static const GUID IID_IStoryboard_UWP2     = { 0x0bc465dc, 0xbe4d, 0x4d0d, { 0x95, 0x49, 0x22, 0x08, 0xb7, 0x15, 0xf4, 0x0d } };
    static const GUID IID_IStoryboard3_WinUI   = { 0x04d41bb3, 0x8721, 0x519e, { 0x8e, 0x53, 0xfb, 0x8b, 0x34, 0x92, 0x03, 0x05 } };
    static const GUID IID_IStoryboard_Real_UWP =
        { 0xd45c1e6e, 0x3594, 0x460e, { 0x98, 0x1a, 0x32, 0x27, 0x1b, 0xd3, 0xaa, 0x06 } };
    static const GUID IID_IParagraph_Real      = { 0xf83ef59a, 0xfa61, 0x4bef, { 0xae, 0x33, 0x0b, 0x0a, 0xd7, 0x56, 0xa8, 0x4d } };
    static const GUID IID_ISpan_Real           = { 0x54f03373, 0xc273, 0x4f3b, { 0xb3, 0x71, 0x6e, 0x2b, 0x4b, 0x2a, 0x96, 0x91 } };
    static const GUID IID_ISpanUWP_Real        = { 0x9839d4a9, 0x02af, 0x4811, { 0xaa, 0x15, 0x6b, 0xef, 0x3a, 0xca, 0xc9, 0x7a } };
    static const GUID IID_IRun_Real            = { 0x59553c83, 0x0e14, 0x49bd, { 0xb8, 0x4b, 0xc5, 0x26, 0xf3, 0x03, 0x43, 0x49 } };
    static const GUID IID_IBinding_Real        = { 0x3f7a0c6b, 0xd00f, 0x4730, { 0x8c, 0x1d, 0x48, 0xe1, 0x6c, 0x46, 0xf9, 0xca } };
    static const GUID IID_IPropertyPath_Real   = { 0x300e5d8a, 0x1ff3, 0x4d2c, { 0x95, 0xec, 0x27, 0xf8, 0x1d, 0xeb, 0xac, 0xb8 } };
    size_t k, i;

    static const GUID IID_IControlBg23_UWP =
        { 0x997b1b17, 0x3bf8, 0x432b, { 0x8f, 0xd9, 0x68, 0xc7, 0xba, 0xb2, 0x1f, 0x9d } };
    static const GUID IID_ITextElement_UWP =
        { 0xe83b0062, 0xd776, 0x4f92, { 0xba, 0xea, 0x40, 0xe7, 0x7d, 0x47, 0x91, 0xd5 } };
    static const GUID IID_ISymbolIcon_UWP =
        { 0x7a4774c9, 0xa6a3, 0x4b30, { 0x8f, 0xf1, 0x90, 0x81, 0xd7, 0x0e, 0x9a, 0x5c } };
    static const GUID IID_IClosable_UWP =
        { 0x30d5a829, 0x7fa4, 0x4026, { 0x83, 0xbb, 0xd7, 0x5b, 0xae, 0x4e, 0xa9, 0x9e } };
    static const GUID IID_IPath_UWP =
        { 0x78883609, 0x3d57, 0x4f3c, { 0xb8, 0xa5, 0x6c, 0xab, 0xca, 0xc9, 0x71, 0x1f } };
    static const GUID IID_IScrollBar_UWP =
        { 0xf57ae6ca, 0xd1a6, 0x4b90, { 0xa4, 0xe9, 0x54, 0xdf, 0x1b, 0xa8, 0xd2, 0xec } };
    static const GUID IID_IBitmapIconSource_UWP =
        { 0xc8e33dc7, 0xd4ae, 0x4a87, { 0x94, 0x7f, 0xac, 0x4d, 0x0b, 0xcf, 0x5a, 0xf4 } };
    static const GUID IID_ILineBreak_UWP =
        { 0x645589c4, 0xf769, 0x41ed, { 0x89, 0x5b, 0x8a, 0x1b, 0x2f, 0xb3, 0x15, 0x62 } };
    static const GUID IID_ISelectorItem_Real_UWP =
        { 0x541c8d6c, 0x0283, 0x4581, { 0xb9, 0x45, 0x2a, 0x64, 0xc2, 0x8a, 0x06, 0x46 } };
    /* {9d9a089e-f954-4ede-b07f-6b069a9c0180}: guid_v<IContentDialog3> in
     * TerminalApp.dll — WinUI-era IContentDialog3 fork (ShowAsync at slot 6),
     * NOT IItemContainerMapping (that is {53c9f23a-f25d-446a-99b8-c7aeb839050f}). */
    static const GUID IID_IContentDialog3_UWP =
        { 0x9d9a089e, 0xf954, 0x4ede, { 0xb0, 0x7f, 0x6b, 0x06, 0x9a, 0x9c, 0x01, 0x80 } };
    static const GUID IID_ISwapChainPanel_WinUI =
        { 0x08844f85, 0xaa1b, 0x540d, { 0xbe, 0xf2, 0xb2, 0xbb, 0x7b, 0x25, 0x7f, 0x8c } };
    static const GUID IID_ISwapChainPanelNative_WinUI =
        { 0x63aad0b8, 0x7c24, 0x40ff, { 0x85, 0xa8, 0x64, 0x0d, 0x94, 0x4c, 0xc3, 0x25 } };
    static const GUID IID_ISwapChainPanelNative2_IDL =
        { 0xd2521730, 0x6d90, 0x4ae7, { 0xaf, 0x63, 0x40, 0x09, 0x49, 0xbf, 0x6b, 0x9d } };
    static const GUID IID_IRichEditBox_UWP =
        { 0x90a57a40, 0x80b6, 0x4fce, { 0xb1, 0xec, 0xe3, 0xc6, 0x16, 0x28, 0x4b, 0x6a } };
    static const GUID IID_IRichEditBox2_UWP =
        { 0xbbea6ead, 0xe805, 0x47a4, { 0xbb, 0xe7, 0x47, 0xe5, 0x9b, 0x8f, 0x74, 0xa7 } };
    static const GUID IID_IInkCanvas_UWP =
        { 0x29443c28, 0x8e48, 0x4fc8, { 0xa4, 0x73, 0x35, 0xb0, 0xba, 0x12, 0xac, 0xea } };
    /* Second IInfoBar_WinUI spelling ({aadfe3ce...}) historically defined in a
     * later sibling block; renamed to keep both distinct GUIDs in one scope. */
    static const GUID IID_IInfoBar_WinUI_B =
        { 0xaadfe3ce, 0x1411, 0x6c05, { 0x50, 0x08, 0x85, 0x9d, 0xf3, 0x66, 0xdf, 0x48 } };
    static const GUID IID_IInputScope_UWP =
        { 0x5c0f85f3, 0xf9d8, 0x4220, { 0xb6, 0x66, 0x04, 0x5d, 0x07, 0x4d, 0x9b, 0xfa } };
    static const GUID IID_IInputScopeName_UWP =
        { 0xfd3e6997, 0x08fb, 0x4cba, { 0xa0, 0x21, 0x79, 0x2d, 0x75, 0x89, 0xfd, 0x5a } };
    static const GUID IID_IXamlRoot_WinUI3 =
        { 0x60cb215a, 0xad15, 0x520a, { 0x8b, 0x01, 0x44, 0x16, 0x82, 0x4f, 0x04, 0x41 } };
    static const struct uwp_qi_desc uwp_qi_descriptors[] =
    {
        UWP_QI_D( IID_IDependencyObject2_UWP, IDependencyObject2_iface ),
        UWP_QI_D( IID_IFrameworkElement2_UWP, IFrameworkElement2_iface ),
        UWP_QI_D( IID_IFrameworkElement3_UWP, IFrameworkElement3_iface ),
        UWP_QI_D( IID_IControl_UWP, IControl_iface ),
        UWP_QI_D( IID_ITextElement_UWP, IControl_iface ),
        UWP_QI_D( IID_IControlBg23_UWP, IControlBg_iface ),
        UWP_QI_D( IID_ISymbolIcon_UWP, IStyle_iface ),
        UWP_QI_D( IID_IClosable_UWP, IStyle_iface ),
        UWP_QI_D( IID_IPath_UWP, IStyle_iface ),
        UWP_QI_D( IID_IScrollBar_UWP, IStyle_iface ),
        UWP_QI_D( IID_IBitmapIconSource_UWP, IStyle_iface ),
        UWP_QI_D( IID_ILineBreak_UWP, IStyle_iface ),
        UWP_QI_D( IID_ISelectorItem_Real_UWP, IStyle_iface ),
        UWP_QI_D( IID_IContentDialog3_UWP, IContentDialog3_iface ),
        UWP_QI_D( IID_IControlProtected_UWP, IControlProtected_iface ),
        UWP_QI_D( IID_IContentControl_UWP, IContentControl_iface ),
        UWP_QI_DA( IID_INavigationView_UWP, IStyle_iface, IContentControl_iface, QI_GUARD_NAVVIEW_ALT ),
        UWP_QI_D( IID_INavigationView2_UWP, IContentControl_iface ),
        UWP_QI_D( IID_IDesktopWindowXamlSource_UWP, IContentControl_iface ),
        UWP_QI_D( IID_IDesktopWindowXamlSourceNative_UWP, IDesktopWindowXamlSourceNative_iface ),
        UWP_QI_D( IID_IDesktopWindowXamlSourceNative2_UWP, IDesktopWindowXamlSourceNative_iface ),
        UWP_QI_D( IID_IUserControl_UWP, IUserControl_iface ),
        UWP_QI_D( IID_IPage_UWP, IPage_iface ),
        UWP_QI_D( IID_IFrame_UWP, IFrame_iface ),
        UWP_QI_D( IID_INavigate_UWP, IFrame_iface ),
        UWP_QI_D( IID_IButtonBase_UWP, IButtonBase_iface ),
        UWP_QI_D( IID_IHyperlinkButton_UWP, IButtonBase_iface ),
        UWP_QI_D( IID_IToggleButton_UWP, IToggleButton_iface ),
        UWP_QI_D( IID_IRadioButton_UWP, IToggleButton_iface ),
        UWP_QI_DG( IID_IToggleSwitch_UWP, IToggleButton_iface, QI_GUARD_TOGGLE_SWITCH ),
        UWP_QI_DG( IID_IToggleMenuFlyoutItem_UWP, IToggleMenuFlyoutItem_iface, QI_GUARD_TOGGLE_MENU_ITEM ),
        UWP_QI_D( IID_IRadioButtons_WinUI, IStyle_iface ),
        UWP_QI_DG( IID_IDataTemplate_UWP, IDataTemplate_iface, QI_GUARD_NOT_TEMPLATE_SELECTOR ),
        UWP_QI_D( IID_IDataTemplateSelector_UWP, IDataTemplateSelector_iface ),
        UWP_QI_D( IID_IDataTemplateSelector2_UWP, IDataTemplateSelector2_iface ),
        UWP_QI_D( IID_IPanel_UWP, IPanel_iface ),
        UWP_QI_D( IID_IStackPanel_UWP, IPanel_iface ),
        UWP_QI_D( IID_IStackPanel_UWP2, IPanel_iface ),
        UWP_QI_D( IID_IStackPanel2_Real_UWP, IPanel_iface ),
        UWP_QI_D( IID_IMenuBar_WinUI, IPanel_iface ),
        UWP_QI_DG( IID_IMenuFlyoutSubItem_UWP, IMenuFlyoutSubItem_iface, QI_GUARD_MENU_FLYOUT_SUB_ITEM ),
        UWP_QI_D( IID_IUIElement4_Real_UWP, IUIElement4_iface ),
        UWP_QI_D( IID_IUIElement4_UWP, IUIElement4_iface ),
        UWP_QI_D( IID_IUIElement5_Real_UWP, IUIElement5_iface ),
        UWP_QI_D( IID_IUIElement5_UWP, IUIElement5_iface ),
        UWP_QI_D( IID_IButtonWithFlyout_Real_UWP, IButtonWithFlyout_iface ),
        UWP_QI_D( IID_IButtonWithFlyout_UWP, IButtonWithFlyout_iface ),
        UWP_QI_D( IID_IUIElement7_UWP, IUIElement7_iface ),
        UWP_QI_D( IID_IKeyboardAccelerator_UWP, IKeyboardAccelerator_iface ),
        UWP_QI_D( IID_IXamlUICommand_UWP, IXamlUICommand_iface ),
        UWP_QI_D( IID_ICommand_UWP, ICommand_iface ),
        UWP_QI_D( IID_ICommand_UWP2, ICommand_iface ),
        UWP_QI_DG( IID_IMenuFlyoutItem_UWP, IMenuFlyoutItem_iface, QI_GUARD_MENU_FLYOUT_ITEM ),
        UWP_QI_DG( IID_IMenuFlyoutItem3_UWP, IMenuFlyoutItem3_iface, QI_GUARD_MENU_FLYOUT_ITEM ),
        UWP_QI_D( IID_IMenuFlyout2_Real_UWP, IMenuFlyout2_iface ),
        UWP_QI_D( IID_IAutoSuggestBox_Real_UWP, IItemsControl_iface ),
        UWP_QI_DA( IID_IAutoSuggestBox2_Real_UWP, IAutoSuggestBox2_iface, ITextBlock_iface, QI_GUARD_AUTOSUGGEST_ALT ),
        UWP_QI_DA( IID_IContentDialog_UWP, IAutoSuggestBox_iface, IContentDialog_iface, QI_GUARD_AUTOSUGGEST_ALT ),
        UWP_QI_DA( IID_IContentDialog_UWP_Alt, IAutoSuggestBox_iface, IContentDialog_iface, QI_GUARD_AUTOSUGGEST_ALT ),
        UWP_QI_D( IID_IContentDialog2_UWP, IContentDialog2_iface ),
        UWP_QI_D( IID_ISwapChainPanel_UWP, ISwapChainPanel_iface ),
        UWP_QI_D( IID_ISwapChainPanelNative_UWP, ISwapChainPanelNative2_iface ),
        UWP_QI_D( IID_ISwapChainPanelNative2_UWP, ISwapChainPanelNative2_iface ),
        UWP_QI_D( IID_ISwapChainPanel_WinUI, ISwapChainPanel_iface ),
        UWP_QI_D( IID_ISwapChainPanelNative_WinUI, ISwapChainPanelNative2_iface ),
        UWP_QI_D( IID_ISwapChainPanelNative2_IDL, ISwapChainPanelNative2_iface ),
        UWP_QI_D( IID_ITeachingTip_WinUI, ITeachingTip_iface ),
        UWP_QI_D( IID_IGrid_UWP, IGrid_iface ),
        UWP_QI_D( IID_IGrid_UWP2, IGrid_iface ),
        UWP_QI_D( IID_IGrid3_UWP_Alt, IGrid3_iface ),
        UWP_QI_D( IID_IGrid3_UWP, IGrid3_iface ),
        UWP_QI_D( IID_IBorder_UWP, IBorder_iface ),
        UWP_QI_D( IID_IBorder2_UWP_Alt, IBorder_iface ),
        UWP_QI_D( IID_ITextBlock_UWP, ITextBlock_iface ),
        UWP_QI_D( IID_IRichTextBlock_Real, IRichTextBlock_iface ),
        UWP_QI_D( IID_ITextBlock2_UWP, ITextBlock2_iface ),
        UWP_QI_D( IID_IRichTextBlock2_Real, ITextBlock2_iface ),
        UWP_QI_D( IID_ITextBlock6_UWP, ITextBlock6_iface ),
        UWP_QI_DP( p_ITextBlock6, ITextBlock6_iface ),
        UWP_QI_DP( p_IRichTextBlock6, ITextBlock6_iface ),
        UWP_QI_D( IID_IStoryboard_Real_UWP, IStoryboard_iface ),
        UWP_QI_D( IID_IStoryboard_UWP2, IStoryboard_iface ),
        UWP_QI_D( IID_IStoryboard3_WinUI, IStoryboard_iface ),
        UWP_QI_D( IID_IParagraph_Real, IParagraph_iface ),
        UWP_QI_D( IID_ISpan_Real, IParagraph_iface ),
        UWP_QI_D( IID_ISpanUWP_Real, IParagraph_iface ),
        UWP_QI_D( IID_IRun_Real, IRun_iface ),
        UWP_QI_D( IID_IBinding_Real, IBinding_iface ),
        UWP_QI_D( IID_IPropertyPath_Real, IPropertyPath_iface ),
        UWP_QI_D( IID_IRowDefinition_UWP, IRowDefinition_iface ),
        UWP_QI_D( IID_IColumnDefinition_UWP, IColumnDefinition_iface ),
        UWP_QI_D( IID_IScrollViewer_UWP, IScrollViewer_iface ),
        UWP_QI_D( IID_IScrollViewer2_UWP, IScrollViewer_iface ),
        UWP_QI_D( IID_IScrollViewer3_UWP, IScrollViewer_iface ),
        UWP_QI_D( IID_IFrameworkElement7_UWP, IFrameworkElement7_iface ),
        UWP_QI_D( IID_IFrameworkElement7_Proj, IFrameworkElement7_iface ),

        UWP_QI_D( IID_IUIElement2_UWP, IStyle_iface ),
        UWP_QI_D( IID_IUIElement3_UWP, IStyle_iface ),
        UWP_QI_D( IID_IUIElementOverrides_UWP, IStyle_iface ),
        UWP_QI_D( IID_IUIElement_UWP_Alt2, IStyle_iface ),
        UWP_QI_D( IID_IFrameworkElement4_UWP, IStyle_iface ),
        UWP_QI_DG( IID_IFrameworkElement6_UWP, ILoadedImageSurface_iface, QI_GUARD_NOT_LOADED_SURFACE ),
        UWP_QI_D( IID_IFrameworkElementOverrides_UWP, IStyle_iface ),
        UWP_QI_D( IID_IFrameworkElementOverrides2_UWP, IStyle_iface ),
        UWP_QI_D( IID_IControl2_UWP, IStyle_iface ),
        UWP_QI_D( IID_IControl3_UWP, IStyle_iface ),
        UWP_QI_D( IID_IControl4_UWP, IStyle_iface ),
        UWP_QI_D( IID_IControl5_UWP, IStyle_iface ),
        UWP_QI_D( IID_IControlOverrides_UWP, IStyle_iface ),
        UWP_QI_D( IID_IContentControl2_UWP, IStyle_iface ),
        UWP_QI_D( IID_IContentControlOverrides_UWP, IStyle_iface ),
        UWP_QI_D( IID_IContentControlOvr_UWP_Alt, IStyle_iface ),
        UWP_QI_D( IID_IPageOverrides_UWP, IStyle_iface ),
        UWP_QI_D( IID_IButton_UWP, IStyle_iface ),
        UWP_QI_D( IID_IToggleButtonOverrides_UWP, IStyle_iface ),
        UWP_QI_D( IID_ITextBlock3_UWP, IStyle_iface ),
        UWP_QI_D( IID_ITextBlock_UWP_Alt2, IStyle_iface ),
        UWP_QI_D( IID_ITextBlock_UWP_Alt3, IStyle_iface ),
        UWP_QI_D( IID_ITextBlock_UWP_Alt4, IStyle_iface ),
        UWP_QI_D( IID_IStyle_UWP, IStyle_iface ),
        UWP_QI_D( IID_ISetter_UWP, IStyle_iface ),
        UWP_QI_D( IID_ISetterBase_UWP, IStyle_iface ),
        UWP_QI_D( IID_IVisualStateGroup_UWP, IStyle_iface ),
        UWP_QI_D( IID_IVisualState_UWP, IStyle_iface ),

        UWP_QI_D( IID_IPopup_UWP, IPopup_iface ),
        UWP_QI_D( IID_IPopup_WinUI, IPopup_iface ),
        UWP_QI_D( IID_IPopup2_UWP, IPopup2_iface ),
        UWP_QI_D( IID_IPopup2_WinUI, IPopup2_iface ),
        UWP_QI_D( IID_IPopup3_UWP, IPopup3_iface ),
        UWP_QI_D( IID_IPopup3_WinUI, IPopup3_iface ),
        UWP_QI_D( IID_IBrush_UWP, IBrush_iface ),
        UWP_QI_D( IID_ISolidColorBrush_UWP, ISolidColorBrush_iface ),
        UWP_QI_D( IID_IFontFamily_UWP, IFontFamily_iface ),
        UWP_QI_D( IID_IFontIcon_UWP, IFontIcon_iface ),
        UWP_QI_D( IID_IImageBrush_UWP, IImageBrush_iface ),
        UWP_QI_D( IID_ITileBrush_UWP, ITileBrush_iface ),
        UWP_QI_D( IID_ITileBrush_UWP_Alt, ITileBrush_iface ),
        UWP_QI_D( IID_IGradientBrush_UWP, IGradientBrush_iface ),
        UWP_QI_D( IID_ILinearGradientBrush_UWP, ILinearGradientBrush_iface ),
        UWP_QI_D( IID_IGradientStop_UWP, IGradientStop_iface ),
        UWP_QI_D( IID_IPathGeometry_UWP, IPathGeometry_iface ),
        UWP_QI_D( IID_IPathGeometry_UWP_Alt, IPathFigure_iface ),
        UWP_QI_D( IID_IXamlCompositionBrushBaseProtected_UWP, IXamlCompositionBrushBaseProtected_iface ),
        UWP_QI_D( IID_IXamlCompositionBrushBase_UWP, IStyle_iface ),
        UWP_QI_D( IID_ILoadedImageSurface_UWP, ILoadedImageSurface_iface ),
        UWP_QI_D( IID_ICompositionSurface_UWP, IInspectable_iface ),

        UWP_QI_D( IID_IRoutedEventArgs_QI_UWP, IInspectable_iface ),
        UWP_QI_D( IID_IRoutedEventArgs_Clone_UWP, IInspectable_iface ),
        UWP_QI_D( IID_IRoutedEventArgs2_UWP, IInspectable_iface ),
        UWP_QI_D( IID_IRoutedEventArgs_WinUI3, IInspectable_iface ),
        UWP_QI_D( IID_ISplitView_UWP, ISplitView_iface ),
        UWP_QI_D( IID_ISplitView2_UWP, ISplitView2_iface ),
        UWP_QI_D( IID_IItemsRepeater_UWP, IPanel_iface ),
        UWP_QI_D( IID_IItemsRepeaterSizingTarget_UWP, IPanel_iface ),
        UWP_QI_D( IID_IContentPresenter_UWP, IContentControl_iface ),
        UWP_QI_DG( IID_IFrameProj_UWP, IFrame2_iface, QI_GUARD_FRAME ),
        UWP_QI_DG( IID_IFrame3_UWP, IFrame3_iface, QI_GUARD_FRAME ),
        UWP_QI_DG( IID_IFrame5_UWP, IFrame5_iface, QI_GUARD_FRAME ),
        UWP_QI_DG( IID_IItemContainerMapping_UWP, IFrame2_iface, QI_GUARD_NOT_FRAME ),
        UWP_QI_DG( IID_IScaleTransform_UWP, IFrame3_iface, QI_GUARD_NOT_FRAME ),
        UWP_QI_DG( IID_ITransform_UWP, IStyle_iface, QI_GUARD_NOT_FRAME ),
        UWP_QI_DG( IID_IMediaPlayerElement_UWP, IMediaPlayerElement_iface, QI_GUARD_MEDIA_PLAYER ),
        UWP_QI_DG( IID_INavigationTransitionInfo_UWP, IStyle_iface, QI_GUARD_NAV_TRANSITION ),
        UWP_QI_DG( IID_IEntranceNavigationTransitionInfo_UWP, IStyle_iface, QI_GUARD_NAV_TRANSITION ),
        UWP_QI_D( IID_INavigationThemeTransition_UWP, IStyle_iface ),
        UWP_QI_DA( IID_IFlyoutBase5_UWP, IFlyout5_iface, IStyle_iface, QI_GUARD_FLYOUT_ALT ),
        UWP_QI_D( IID_IFlyout_UWP, IContentControl_iface ),
        UWP_QI_D( IID_IRichEditBox_UWP, IStyle_iface ),
        UWP_QI_D( IID_IRichEditBox2_UWP, IBorder_iface ),
        UWP_QI_D( IID_IInkCanvas_UWP, IBorder_iface ),
    };
    g_qi_desc_total = ARRAY_SIZE(uwp_qi_descriptors);
    for (i = 0; i < ARRAY_SIZE(uwp_qi_descriptors); i++)
    {
        const struct uwp_qi_desc *d = &uwp_qi_descriptors[i];
        qi_map_put( d->iid, d->off, d->alt_off, d->guard, d->flags );
    }
    {
        static const GUID IID_IFlyout_WinUI =
            { 0xd4a1eb7d, 0x59b8, 0x5df9, { 0x87, 0xc3, 0xbd, 0x5e, 0x38, 0x56, 0x92, 0x3f } };
        static const GUID IID_IRun_WinUI =
            { 0x1f905239, 0x37cb, 0x590b, { 0x91, 0x32, 0x3f, 0xfb, 0x77, 0x41, 0x90, 0x6e } };
        static const GUID IID_IProgressBar_WinUI =
            { 0x87555c8c, 0x0aaf, 0x52c1, { 0x83, 0x90, 0x0d, 0xb1, 0x7f, 0x40, 0x43, 0x8e } };
        static const GUID IID_IGrid_WinUI3 =
            { 0xc4496219, 0x9014, 0x58a1, { 0xb4, 0xad, 0xc5, 0x04, 0x49, 0x13, 0xa5, 0xbb } };
        static const GUID IID_ICheckBox_WinUI =
            { 0xc5830000, 0x4c9d, 0x5fdd, { 0x93, 0x46, 0x67, 0x4c, 0x71, 0xcd, 0x80, 0xc5 } };
        static const GUID IID_IHyperlinkButton_WinUI =
            { 0x6dbee605, 0x8df0, 0x50cc, { 0x9a, 0x42, 0x25, 0x0e, 0xb1, 0x38, 0xf0, 0xc6 } };
        static const GUID IID_IScrollViewer_WinUI =
            { 0x1dc28c2e, 0x996c, 0x5394, { 0x89, 0xc3, 0x4d, 0xc6, 0x56, 0xb4, 0xad, 0x46 } };
        static const GUID IID_IStackPanel_WinUI =
            { 0x493ab00b, 0x3a6a, 0x5e4a, { 0x94, 0x52, 0x40, 0x7c, 0xd5, 0x19, 0x74, 0x06 } };
        static const GUID IID_IButton_WinUI =
            { 0x216c183d, 0xd07a, 0x5aa5, { 0xb8, 0xa4, 0x03, 0x00, 0xa2, 0x68, 0x3e, 0x87 } };
        static const GUID IID_IRepeatButton_WinUI =
            { 0x97f4c728, 0x4a94, 0x56b5, { 0x91, 0xe4, 0xe7, 0xc6, 0xf6, 0xa1, 0x25, 0x1a } };
        static const GUID IID_IImage_WinUI =
            { 0x220d3d8d, 0x66de, 0x53a1, { 0xa2, 0x15, 0xba, 0x9c, 0x16, 0x55, 0x65, 0xab } };
        static const GUID IID_ITextBlock_WinUI =
            { 0x1ac8d84f, 0x392c, 0x5c7e, { 0x83, 0xf5, 0xa5, 0x3e, 0x3b, 0xf0, 0xab, 0xb0 } };
        static const GUID IID_IRichTextBlock_WinUI =
            { 0xd766e4db, 0xa684, 0x50b7, { 0xa2, 0x02, 0xc8, 0xe9, 0x1f, 0xa2, 0x6f, 0xf3 } };
        static const GUID IID_IContentControl_WinUI =
            { 0x07e81761, 0x11b2, 0x52ae, { 0x8f, 0x8b, 0x4d, 0x53, 0xd2, 0xb5, 0x90, 0x0a } };
        static const GUID IID_IBrush_WinUI =
            { 0x2de3cb83, 0x1329, 0x5679, { 0x88, 0xf8, 0xc8, 0x22, 0xbc, 0x54, 0x42, 0xcb } };
        static const GUID IID_IBorder_WinUI =
            { 0x1ca13b47, 0xff5c, 0x5abc, { 0xa4, 0x11, 0xa1, 0x77, 0xdf, 0x94, 0x82, 0xa9 } };
        static const GUID IID_IButtonBase_WinUI =
            { 0x65714269, 0x2473, 0x5327, { 0xa6, 0x52, 0x0e, 0xa6, 0xbc, 0xe7, 0xf4, 0x03 } };
        static const GUID IID_IContentControl_WinUI2 =
            { 0xe7beaee7, 0x160e, 0x50f7, { 0x87, 0x89, 0xd6, 0x34, 0x63, 0xf9, 0x79, 0xfa } };
        static const GUID IID_IListView_WinUI =
            { 0xf6015db1, 0xdf63, 0x52fd, { 0xa1, 0x64, 0x0d, 0xf4, 0x47, 0x15, 0xee, 0x0a } };
        static const GUID IID_IUserControl_WinUI =
            { 0xab8a0a51, 0x44cf, 0x5337, { 0xad, 0x77, 0x8e, 0xda, 0x17, 0x95, 0xe9, 0xf6 } };
        static const GUID IID_IFrame_WinUI =
            { 0xe6d50443, 0x621e, 0x5360, { 0x85, 0x6a, 0x75, 0xb0, 0x1e, 0x1f, 0xcd, 0x22 } };
        static const GUID IID_INavigate_WinUI =
            { 0xdd06f030, 0x5d47, 0x533c, { 0x95, 0xcf, 0xde, 0x25, 0x6a, 0x0f, 0x37, 0x3a } };
        static const GUID IID_IPanel_WinUI =
            { 0x27a1b418, 0x56f3, 0x525e, { 0xb8, 0x83, 0xce, 0xfe, 0xd9, 0x05, 0xee, 0xd3 } };
        static const GUID IID_IControlProtected_WinUI =
            { 0x5c750339, 0x1789, 0x5095, { 0xa2, 0x14, 0xdd, 0x9d, 0x05, 0x64, 0xe5, 0x79 } };
        static const GUID IID_IContentControlOverrides_WinUI =
            { 0x2504174a, 0x017e, 0x5a2d, { 0x9c, 0x28, 0xd9, 0x7c, 0x66, 0xae, 0x99, 0x37 } };
        static const GUID IID_IFrameworkElementOverrides_WinUI =
            { 0xffc6fd98, 0xf38c, 0x5904, { 0x9c, 0xe4, 0x97, 0xa3, 0x42, 0x7c, 0xf4, 0xba } };
        static const GUID IID_IUIElementOverrides_WinUI =
            { 0x9034f41e, 0xab7b, 0x59e7, { 0x81, 0x68, 0x50, 0xde, 0x6b, 0x68, 0x9d, 0xde } };
        static const GUID IID_IItemsControl_WinUI =
            { 0xbf1ccb54, 0x83e2, 0x5b98, { 0xac, 0xbc, 0x73, 0x6f, 0x87, 0x6c, 0x3d, 0x35 } };
        static const GUID IID_IToggleButton_WinUI =
            { 0x686fbaa4, 0xc866, 0x568b, { 0x8f, 0x75, 0x48, 0x1d, 0x8d, 0x54, 0x52, 0x91 } };
        static const GUID IID_IDropDownButton_WinUI =
            { 0xc1e9fa91, 0x4f95, 0x5796, { 0x8a, 0x7b, 0x3b, 0x75, 0x94, 0xa1, 0x2c, 0x69 } };
        static const GUID IID_IImageIcon_WinUI =
            { 0x78a7b526, 0xe635, 0x59c6, { 0x93, 0xa1, 0xd7, 0xe3, 0xc2, 0xfa, 0xc6, 0xd5 } };
        static const GUID IID_IFontIconSource_WinUI =
            { 0xb89d614c, 0xe9b5, 0x5b6a, { 0x9b, 0xec, 0xad, 0x78, 0xb1, 0xa1, 0x4b, 0x74 } };
        static const GUID IID_IIconSource_WinUI =
            { 0x39e6b320, 0xa2af, 0x5ee3, { 0xb7, 0xe9, 0x4b, 0xa4, 0xaa, 0x80, 0x54, 0x1a } };
        static const GUID IID_IBitmapIconSource_WinUI =
            { 0xa6b6cccc, 0xea8f, 0x53ca, { 0x83, 0x1f, 0x2a, 0xbe, 0x85, 0xcd, 0x6d, 0x8c } };
        static const GUID IID_ISymbolIconSource_WinUI =
            { 0x45120d6b, 0xe868, 0x59f2, { 0xa3, 0x0a, 0xb1, 0x91, 0x5c, 0xe3, 0x74, 0xbd } };
        /* WinUI 2.8 (Microsoft.UI.Xaml 2.8 winmd GuidAttribute) spellings of the
         * same icon-source default interfaces; Terminal's ListViewItem.IconSource
         * property-changed path casts the new value to both. */
        static const GUID IID_IFontIconSource_WinUI2 =
            { 0xddf34704, 0xc53d, 0x571c, { 0x89, 0x0f, 0x3b, 0x5e, 0x30, 0x5d, 0xdc, 0x69 } };
        static const GUID IID_ISymbolIconSource_WinUI2 =
            { 0x1f8098d4, 0xf3ea, 0x5360, { 0xb0, 0xaa, 0x80, 0x65, 0xbb, 0x72, 0x26, 0xae } };
        static const GUID IID_IImageIconSource_WinUI =
            { 0x67f75be0, 0xc84d, 0x57ff, { 0x9f, 0x68, 0x03, 0x9c, 0x81, 0xea, 0x78, 0x96 } };
        static const GUID IID_IPathIconSource_WinUI =
            { 0x7acdc6a5, 0xf9aa, 0x5d7e, { 0x86, 0x45, 0x3c, 0x48, 0x98, 0x94, 0x33, 0xa0 } };
        static const GUID IID_IAnimatedIconSource_WinUI =
            { 0x2846a198, 0x731b, 0x5379, { 0x85, 0xac, 0x8f, 0x28, 0x02, 0x7f, 0x71, 0x83 } };
        static const GUID IID_IIconSourceElement_WinUI =
            { 0xab6f4473, 0x1f6b, 0x5b24, { 0x82, 0x59, 0x1d, 0x38, 0xe9, 0x0a, 0x11, 0x0a } };
        static const GUID IID_INavigationView_WinUI3 =
            { 0xe77a4b36, 0x3dd1, 0x53d9, { 0x9f, 0x97, 0x65, 0xdc, 0xca, 0xa7, 0x4a, 0x5c } };
        static const GUID IID_INavigationView2_WinUI =
            { 0x05b428cf, 0x014c, 0x56dd, { 0x89, 0x6a, 0xa3, 0xe7, 0x08, 0x9d, 0x73, 0xb5 } };
        static const GUID IID_IRelativePanel_WinUI =
            { 0xc432fcc4, 0x88f2, 0x59d8, { 0x9d, 0x0e, 0xa2, 0x37, 0xbe, 0xae, 0xb0, 0x7f } };
        static const GUID IID_IFrameNavigationOptions_WinUI =
            { 0x390de593, 0x14cf, 0x5312, { 0xaf, 0x99, 0x6c, 0xd8, 0xd5, 0x9e, 0xc5, 0xd5 } };
        static const GUID IID_IKeyboardAccelerator_WinUI =
            { 0x6f8bf1e2, 0x4e91, 0x5cf9, { 0xa6, 0xbe, 0x47, 0x70, 0xca, 0xf3, 0xd7, 0x70 } };
        static const GUID IID_IIterable_MenuFlyoutItemBase_WinUI =
            { 0xe7f6d650, 0x84ad, 0x5559, { 0xad, 0x9d, 0x69, 0x2c, 0xec, 0xad, 0xdf, 0x59 } };
        static const GUID IID_IFlyoutBase_WinUI =
            { 0xbb6603bf, 0x744d, 0x5c31, { 0xa8, 0x7d, 0x74, 0x43, 0x94, 0x63, 0x4d, 0x77 } };
        static const GUID IID_IRadioMenuFlyoutItem_WinUI =
            { 0x9d6f45f5, 0x5532, 0x5669, { 0x8f, 0x02, 0x05, 0x73, 0x59, 0x53, 0x02, 0x6a } };
        static const GUID IID_IFontFamily_WinUI =
            { 0x18fa5bc1, 0x7294, 0x527c, { 0xbb, 0x02, 0xb2, 0x13, 0xe0, 0xb3, 0xa2, 0xa3 } };
        static const GUID IID_IDataTemplate_WinUI =
            { 0x08fa70fa, 0xee75, 0x5e92, { 0xa1, 0x01, 0xf5, 0x2d, 0x0e, 0x1e, 0x9f, 0xab } };
        static const GUID IID_IItemsRepeater_WinUI =
            { 0x9dabac84, 0xfe81, 0x53d1, { 0xa0, 0x41, 0x7a, 0x3b, 0xef, 0xea, 0x50, 0x5f } };
        static const GUID IID_INavigationViewItem_WinUI =
            { 0x3ab3d503, 0xa37c, 0x5836, { 0x8a, 0xdb, 0x28, 0x82, 0x06, 0x2e, 0x73, 0xa1 } };
        /* The clock (Microsoft.WindowsAlarms, Microsoft.WinUI 2.x metadata)
         * derives pinterface IID {143324cb-bb4c-5261-ad98-a31b4b57a0cc} for
         * INavigationViewItem — cycle-66: HomePage's cast threw
         * InvalidCastException 80004002 when this QI missed. */
        static const GUID IID_INavigationViewItem_WinUI2 =
            { 0x143324cb, 0xbb4c, 0x5261, { 0xad, 0x98, 0xa3, 0x1b, 0x4b, 0x57, 0xa0, 0xcc } };
        /* {d94ee683-d437-5523-9c5c-11d4804e471e}: harvested live on the clock
         * gate (cycle-117) — the app casts our NavigationViewItem wrapper to
         * this interface (EETypeRva 0x47558, a generic-instantiated interface
         * per its EEType flags) and the QI miss threw InvalidCastException
         * 80004002 right at the cast.  The binder interface set lists
         * INavigationViewItem2/3, Base2 and Factory; the computed-GUID
         * derivation is app-internal, so the IID is served as harvested. */
        static const GUID IID_INavigationViewItem_cast2 =
            { 0xd94ee683, 0xd437, 0x5523, { 0x9c, 0x5c, 0x11, 0xd4, 0x80, 0x4e, 0x47, 0x1e } };
        /* The clock's HomePage XBF types (cycle-68): the app's Microsoft.WinUI
         * metadata derives these pinterface IIDs — each miss failfasted the
         * app with InvalidCastException 80004002. */
        static const GUID IID_ITwoPaneView_WinUI =
            { 0x85edc585, 0x1481, 0x5477, { 0xbb, 0x12, 0x2a, 0x18, 0xa3, 0x2b, 0x83, 0x4e } };
        static const GUID IID_IAnimatedIcon_WinUI =
            { 0xf705dfda, 0x8196, 0x56d0, { 0x8d, 0xcf, 0x2b, 0x66, 0xc2, 0xae, 0xd7, 0x91 } };
        static const GUID IID_IAnimatedVisualSource_WinUI =
            { 0x1a3b53a7, 0xa8fe, 0x59a1, { 0xb5, 0x44, 0x43, 0xa4, 0xd9, 0xc8, 0x1e, 0xf2 } };
        static const GUID IID_INavigationViewItemBase_WinUI =
            { 0x33586494, 0xaf48, 0x513f, { 0xbe, 0x4d, 0xf6, 0x45, 0xe8, 0xc8, 0x90, 0x05 } };
        static const GUID IID_INavigationViewItemSeparator_WinUI =
            { 0xe3c35630, 0x1d5f, 0x5689, { 0xa0, 0xcb, 0x87, 0x94, 0x48, 0x5c, 0xaa, 0xcf } };
        static const GUID IID_IVisualState_WinUI =
            { 0x4bb32ae8, 0x0e28, 0x5521, { 0xa7, 0xf5, 0x66, 0xb6, 0x61, 0x37, 0x29, 0x94 } };
        static const GUID IID_IStateTrigger_WinUI =
            { 0x7b098126, 0x1dab, 0x5b58, { 0xac, 0xa7, 0xf2, 0xb7, 0xde, 0x2e, 0x10, 0x33 } };
        static const GUID IID_IStateTriggerBase_WinUI =
            { 0xf07b0f7b, 0x5b94, 0x58ae, { 0x87, 0x17, 0x22, 0xab, 0x09, 0x3b, 0xc1, 0x31 } };
        static const GUID IID_IAdaptiveTrigger_WinUI =
            { 0xb2b18ae8, 0x48d9, 0x5a1d, { 0xa5, 0x55, 0x66, 0x85, 0xdd, 0xd4, 0xda, 0x80 } };
        static const GUID IID_ISetter_WinUI =
            { 0xbbd6074d, 0x686f, 0x5ae1, { 0xb8, 0xde, 0x5f, 0x16, 0xaa, 0x30, 0xb8, 0x0a } };
        static const GUID IID_ISetterBase_WinUI =
            { 0x5a7c1347, 0xcda3, 0x55be, { 0xbf, 0xef, 0x5c, 0x75, 0x82, 0x21, 0x39, 0x80 } };
        static const GUID IID_IStyle_WinUI =
            { 0x65e1d164, 0x572f, 0x5b0e, { 0xa8, 0x0f, 0x9c, 0x02, 0x44, 0x1f, 0xac, 0x49 } };
        static const GUID IID_IInfoBar_WinUI =
            { 0xc1c3a438, 0xdd79, 0x5d22, { 0x9e, 0x42, 0x5a, 0x3c, 0xdf, 0x81, 0x13, 0xa9 } };
        static const GUID IID_IExpander_WinUI =
            { 0xca633942, 0xe584, 0x55c2, { 0xb7, 0xee, 0xcf, 0xfc, 0x73, 0xc8, 0x12, 0x7a } };
        static const GUID IID_ICommandBar_WinUI =
            { 0xb7ca8ee3, 0xa07a, 0x5f69, { 0x8a, 0xb8, 0xbe, 0x4e, 0x3e, 0x4c, 0xf0, 0xc8 } };
        static const GUID IID_ICommandBar_WinUI2 =
            { 0x3d8c2927, 0x5ac5, 0x51bb, { 0x8b, 0xec, 0x13, 0xff, 0x4c, 0x1b, 0xd6, 0xc8 } };
        static const GUID IID_ISvgImageSource_WinUI =
            { 0x393779bf, 0xb9c0, 0x4ffb, { 0xa5, 0x7f, 0x58, 0xe7, 0x35, 0x6e, 0x42, 0x5f } };
        static const GUID IID_IColumnDefinition_WinUI =
            { 0x454cea14, 0x87ec, 0x5890, { 0xbb, 0x62, 0xf1, 0xd8, 0x2a, 0x94, 0x75, 0x8e } };
        static const GUID IID_IRowDefinition_WinUI =
            { 0xfe870f2f, 0x89ef, 0x5dac, { 0x9f, 0x33, 0x96, 0x8d, 0x0d, 0xc5, 0x77, 0xc3 } };
        static const GUID IID_IAppBarElementContainer_WinUI =
            { 0x55d90715, 0x70bc, 0x5b2b, { 0xbd, 0x12, 0xa9, 0x40, 0x29, 0x7f, 0x93, 0x5f } };
        static const GUID IID_IAppBarSeparator_WinUI =
            { 0x57bb94a3, 0x1e56, 0x5ebe, { 0x8a, 0x57, 0x3a, 0x24, 0x3c, 0x49, 0x1d, 0x67 } };
        static const GUID IID_IFontIcon_WinUI =
            { 0x6eba5ed9, 0xd233, 0x5f5e, { 0x91, 0xa8, 0xf5, 0x13, 0x42, 0x92, 0x65, 0x8a } };
        static const GUID IID_ITextBox_WinUI =
            { 0x873af7c2, 0xab89, 0x5d76, { 0x8d, 0xbe, 0x3d, 0x63, 0x25, 0x66, 0x9d, 0xf5 } };
        static const GUID IID_IAppBarButton_WinUI =
            { 0x8ab0e278, 0xb6ae, 0x569e, { 0x8d, 0xcd, 0xd2, 0x93, 0x55, 0x2f, 0xe4, 0xd5 } };
        static const GUID IID_IVisualStateGroup_WinUI =
            { 0x8dfd691b, 0x710c, 0x5d6d, { 0xb7, 0x1a, 0x7a, 0x7f, 0x5e, 0xd5, 0x4a, 0xc7 } };
        static const GUID IID_IBitmapIcon_WinUI =
            { 0xc370bc29, 0x805b, 0x5bad, { 0xb6, 0x15, 0xec, 0x64, 0x0e, 0x57, 0x9d, 0xbb } };
        static const GUID IID_ICommandBarFlyout_WinUI =
            { 0x18e2cc40, 0x09cb, 0x5f20, { 0xa7, 0x15, 0xf0, 0xb2, 0x03, 0x9c, 0x5e, 0x18 } };
        static const GUID IID_IMatrixTransform_WinUI =
            { 0xf03138e1, 0xaddd, 0x59fa, { 0xb9, 0x93, 0x3e, 0xa6, 0x9b, 0x88, 0x8a, 0xce } };
        static const GUID IID_ITransformGroup_WinUI =
            { 0x17c55f3b, 0x899c, 0x588f, { 0x8b, 0xd4, 0x40, 0xfa, 0x3a, 0x5f, 0xcb, 0x04 } };
        static const GUID IID_ITransform_WinUI =
            { 0x92a8dee5, 0x1413, 0x56b9, { 0x8c, 0xca, 0x3c, 0x46, 0x91, 0x8f, 0xde, 0x1b } };
        static const GUID IID_IRectangleGeometry_WinUI =
            { 0xb6143890, 0xa5f5, 0x54e0, { 0xab, 0x42, 0xd8, 0x8b, 0xab, 0x45, 0x1f, 0x04 } };
        static const GUID IID_IRectangle_WinUI =
            { 0xbf7d30b9, 0x152c, 0x556e, { 0x9f, 0x10, 0xd0, 0xb7, 0xeb, 0xa4, 0xe5, 0x2f } };
        static const GUID IID_IMenuFlyout_WinUI =
            { 0xf4c77c6c, 0x1fa5, 0x5d85, { 0x85, 0x59, 0x5d, 0x02, 0xb7, 0xd4, 0xe5, 0xe7 } };
        static const GUID IID_IMenuFlyoutItem_WinUI =
            { 0x4252df5a, 0x44f9, 0x5ee8, { 0xb1, 0xcc, 0x53, 0xde, 0x9a, 0xaa, 0x40, 0x95 } };
        static const GUID IID_IMenuFlyoutItemBase_WinUI =
            { 0x4bee2715, 0x44a1, 0x5f94, { 0x86, 0xe8, 0x02, 0xdd, 0xbe, 0x3d, 0xc6, 0xb9 } };
        static const GUID IID_IMenuFlyoutSeparator_WinUI =
            { 0x3eaf5fd5, 0x935e, 0x5ed7, { 0x8d, 0x05, 0xf6, 0xba, 0xfa, 0x93, 0x6d, 0x25 } };
        static const GUID IID_IMenuFlyoutSubItem_WinUI =
            { 0x6b0688c1, 0x47b0, 0x53b5, { 0xb6, 0xf9, 0x5e, 0xc5, 0xd6, 0x62, 0x3b, 0x84 } };
        size_t bi;
        static const struct uwp_qi_desc block_descs[] =
        {
            UWP_QI_D( IID_IFlyout_WinUI, IContentControl_iface ),
            UWP_QI_D( IID_IRun_WinUI, IRun_iface ),
            UWP_QI_D( IID_IContentControl_WinUI, IContentControl_iface ),
            UWP_QI_D( IID_IProgressBar_WinUI, IProgressRing_iface ),
            UWP_QI_D( IID_IGrid_WinUI3, IGrid_iface ),
            UWP_QI_D( IID_ICheckBox_WinUI, IToggleButton_iface ),
            UWP_QI_D( IID_IHyperlinkButton_WinUI, IButtonBase_iface ),
            UWP_QI_D( IID_IScrollViewer_WinUI, IScrollViewer_iface ),
            UWP_QI_D( IID_IStackPanel_WinUI, IGrid_iface ),
            UWP_QI_D( IID_IButton_WinUI, IButtonBase_iface ),
            UWP_QI_D( IID_IRepeatButton_WinUI, IButtonBase_iface ),
            UWP_QI_D( IID_IImage_WinUI, IImage_iface ),
            UWP_QI_D( IID_ITextBlock_WinUI, ITextBlock_iface ),
            UWP_QI_D( IID_IRichTextBlock_WinUI, IRichTextBlock_iface ),
            UWP_QI_D( IID_IBrush_WinUI, IBrush_iface ),
            UWP_QI_D( IID_IBorder_WinUI, IBorder_iface ),
            UWP_QI_D( IID_IButtonBase_WinUI, IButtonBase_iface ),
            UWP_QI_D( IID_IContentControl_WinUI2, IContentControl_iface ),
            UWP_QI_D( IID_IListView_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IUserControl_WinUI, IUserControl_iface ),
            UWP_QI_D( IID_IPage_WinUI, IPage_iface ),
            UWP_QI_D( IID_IPageOverrides_WinUI, IStyle_iface ),
            UWP_QI_DG( IID_IFrame_WinUI, IFrame3_iface, QI_GUARD_FRAME ),
            UWP_QI_D( IID_INavigate_WinUI, IFrame_iface ),
            UWP_QI_D( IID_IPanel_WinUI, IPanel_iface ),
            UWP_QI_D( IID_IControlProtected_WinUI, IControlProtected_iface ),
            UWP_QI_D( IID_IContentControlOverrides_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IFrameworkElementOverrides_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IUIElementOverrides_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IItemsControl_WinUI, IItemsControl_iface ),
            UWP_QI_D( IID_IToggleButton_WinUI, IToggleButton_iface ),
            UWP_QI_D( IID_IDropDownButton_WinUI, IButtonBase_iface ),
            UWP_QI_D( IID_IImageIcon_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IFontIconSource_WinUI, IFontIcon_iface ),
            UWP_QI_D( IID_IFontIconSource_WinUI2, IFontIcon_iface ),
            UWP_QI_D( IID_IIconSource_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IBitmapIconSource_WinUI, IStyle_iface ),
            UWP_QI_D( IID_ISymbolIconSource_WinUI, IStyle_iface ),
            UWP_QI_D( IID_ISymbolIconSource_WinUI2, IStyle_iface ),
            UWP_QI_D( IID_IImageIconSource_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IPathIconSource_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IAnimatedIconSource_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IIconSourceElement_WinUI, IStyle_iface ),
            UWP_QI_DA( IID_INavigationView_WinUI3, IStyle_iface, IContentControl_iface, QI_GUARD_NAVVIEW_ALT ),
            UWP_QI_DA( IID_INavigationView2_WinUI, IStyle_iface, IContentControl_iface, QI_GUARD_NAVVIEW_ALT ),
            UWP_QI_D( IID_IRelativePanel_WinUI, IPanel_iface ),
            UWP_QI_D( IID_IFrameNavigationOptions_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IKeyboardAccelerator_WinUI, IKeyboardAccelerator_iface ),
            UWP_QI_D( IID_IIterable_MenuFlyoutItemBase_WinUI, IIterable_iface ),
            UWP_QI_D( IID_IFlyoutBase_WinUI, IFlyout_iface ),
            UWP_QI_DG( IID_IRadioMenuFlyoutItem_WinUI, IMenuFlyoutItem_iface, QI_GUARD_MENU_FLYOUT_ITEM ),
            UWP_QI_D( IID_IFontFamily_WinUI, IFontFamily_iface ),
            UWP_QI_DG( IID_IDataTemplate_WinUI, IDataTemplate_iface, QI_GUARD_NOT_TEMPLATE_SELECTOR ),
            UWP_QI_D( IID_IItemsRepeater_WinUI, IPanel_iface ),
            UWP_QI_D( IID_INavigationViewItem_WinUI, IStyle_iface ),
            UWP_QI_DG( IID_INavigationViewItem_WinUI2, IStyle_iface, QI_GUARD_NAVVIEW_ITEM ),
            UWP_QI_DG( IID_INavigationViewItem_cast2, IStyle_iface, QI_GUARD_NAVVIEW_ITEM ),
            UWP_QI_DG( IID_ITwoPaneView_WinUI, IStyle_iface, QI_GUARD_TWOPANE ),
            UWP_QI_DG( IID_IAnimatedIcon_WinUI, IStyle_iface, QI_GUARD_ANIM_ICON ),
            UWP_QI_DG( IID_IAnimatedVisualSource_WinUI, IStyle_iface, QI_GUARD_ANIM_VISUAL_SOURCE ),
            UWP_QI_D( IID_INavigationViewItemBase_WinUI, IStyle_iface ),
            UWP_QI_D( IID_INavigationViewItemSeparator_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IVisualState_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IStateTrigger_WinUI, IStateTriggerPub_iface ),
            UWP_QI_D( IID_IStateTriggerBase_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IAdaptiveTrigger_WinUI, IStateTriggerPub_iface ),
            UWP_QI_D( IID_ISetter_WinUI, IStyle_iface ),
            UWP_QI_D( IID_ISetterBase_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IStyle_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IInfoBar_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IExpander_WinUI, IContentControl_iface ),
            UWP_QI_D( IID_ICommandBar_WinUI, IStyle_iface ),
            UWP_QI_D( IID_ICommandBar_WinUI2, IStyle_iface ),
            UWP_QI_D( IID_ISvgImageSource_WinUI, IImage_iface ),
            UWP_QI_D( IID_IColumnDefinition_WinUI, IColumnDefinition_iface ),
            UWP_QI_D( IID_IRowDefinition_WinUI, IRowDefinition_iface ),
            UWP_QI_D( IID_IAppBarElementContainer_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IAppBarSeparator_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IFontIcon_WinUI, IFontIcon_iface ),
            UWP_QI_D( IID_ITextBox_WinUI, ITextBlock_iface ),
            UWP_QI_D( IID_IAppBarButton_WinUI, IButtonBase_iface ),
            UWP_QI_D( IID_IVisualStateGroup_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IBitmapIcon_WinUI, IStyle_iface ),
            UWP_QI_D( IID_ICommandBarFlyout_WinUI, IMenuFlyout_iface ),
            UWP_QI_D( IID_IMatrixTransform_WinUI, IFrame3_iface ),
            UWP_QI_D( IID_ITransformGroup_WinUI, IFrame3_iface ),
            UWP_QI_D( IID_ITransform_WinUI, IFrame3_iface ),
            UWP_QI_D( IID_IRectangleGeometry_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IRectangle_WinUI, IStyle_iface ),
            UWP_QI_D( IID_IMenuFlyout_WinUI, IMenuFlyout_iface ),
            UWP_QI_DG( IID_IMenuFlyoutItem_WinUI, IMenuFlyoutItem_iface, QI_GUARD_MENU_FLYOUT_ITEM ),
            UWP_QI_D( IID_IMenuFlyoutItemBase_WinUI, IFlyout_iface ),
            UWP_QI_D( IID_IMenuFlyoutSeparator_WinUI, IFlyout_iface ),
            UWP_QI_DG( IID_IMenuFlyoutSubItem_WinUI, IMenuFlyoutSubItem_iface, QI_GUARD_MENU_FLYOUT_SUB_ITEM ),
        };
        g_qi_desc_total += ARRAY_SIZE(block_descs);
        for (bi = 0; bi < ARRAY_SIZE(block_descs); bi++)
        {
            const struct uwp_qi_desc *d = &block_descs[bi];
            qi_map_put( d->iid, d->off, d->alt_off, d->guard, d->flags );
        }
    }
    {
    static const struct uwp_qi_desc uwp_qi_descriptors_tail[] =
    {
        UWP_QI_D( IID_IProgressRing_UWP, IProgressRing_iface ),
        UWP_QI_D( IID_IProgressRing_WinUI, IProgressRing_iface ),
        UWP_QI_D( IID_IInfoBar_WinUI_B, IStyle_iface ),
        UWP_QI_DG( IID_IImage2_UWP, IImage_iface, QI_GUARD_IMAGE ),
        UWP_QI_DG( IID_IEasingFunctionBase_UWP, IEasingFunctionBase_iface, QI_GUARD_EASE ),
        UWP_QI_DG( IID_INavigationViewItem_UWP, IStyle_iface, QI_GUARD_NAVVIEW_ITEM ),
        UWP_QI_D( IID_IFlyoutBase_UWP, IFlyout_iface ),
        UWP_QI_D( IID_IFlyoutBase3_UWP, IFlyout_iface ),
        UWP_QI_D( IID_IMenuFlyout_UWP, IMenuFlyout_iface ),
        UWP_QI_D( IID_IMenuFlyout_UWP2, IMenuFlyout_iface ),
        UWP_QI_D( IID_IMenuFlyoutItemBase_UWP, IFlyout_iface ),
        UWP_QI_D( IID_IMenuFlyoutItemBase_UWP2, IFlyout_iface ),
        UWP_QI_D( IID_IMenuBarItem_WinUI, IMenuBarItem_iface ),
        UWP_QI_DG( IID_ITabView_WinUI, IFlyout_iface, QI_GUARD_TABVIEW ),

        UWP_QI_D( IID_IListViewBase_UWP, IFlyout_iface ),
        UWP_QI_D( IID_IBitmapImage_UWP, IBitmapImage_iface ),
        UWP_QI_D( IID_IBitmapImage_WinUI, IBitmapImage_iface ),
        UWP_QI_D( IID_IBitmapSource_UWP, IBitmapSource_iface ),
        UWP_QI_D( IID_IImageSource_WinUI, IBitmapSource_iface ),
        UWP_QI_D( IID_IImageSource_Real_WinUI, IBitmapSource_iface ),
        UWP_QI_D( IID_IStateTrigger_UWP, IStateTriggerPub_iface ),
        UWP_QI_D( IID_IAdaptiveTrigger_UWP, IStateTriggerPub_iface ),
        UWP_QI_D( IID_IShape_UWP, IShape_iface ),
        UWP_QI_D( IID_IListViewBase2_UWP, IStyle_iface ),
        UWP_QI_D( IID_IListViewBase4_UWP, IStyle_iface ),
        UWP_QI_D( IID_IListView_UWP, IStyle_iface ),
        UWP_QI_D( IID_IScrollViewer3_Real_UWP, IStyle_iface ),
        UWP_QI_DG( IID_IScrollAnchorProvider_UWP, IStyle_iface, QI_GUARD_SCROLL_VIEWER ),
        UWP_QI_D( IID_IBitmapImage2_UWP, IStyle_iface ),
        UWP_QI_D( IID_IBitmapImage2_Real_UWP, IStyle_iface ),
        UWP_QI_D( IID_IBitmapImage3_UWP, IStyle_iface ),
        UWP_QI_D( IID_IAnimatedVisualPlayer_WinUI, IStyle_iface ),
        UWP_QI_D( IID_ISelector_UWP, ISelector_iface ),
        UWP_QI_D( IID_IComboBox_UWP, IComboBox_iface ),
        UWP_QI_D( IID_IComboBox6_UWP, ISplitView2_iface ),
        UWP_QI_D( IID_IPivot_UWP, IComboBox_iface ),
        UWP_QI_D( IID_IPivotItem_UWP, IComboBox_iface ),
        UWP_QI_D( IID_ICalendarDatePicker_UWP, IComboBox_iface ),
        UWP_QI_D( IID_IItemsControl_UWP, IItemsControl_iface ),
        UWP_QI_D( IID_IItemsControl_UWP2, IItemsControl_iface ),

        UWP_QI_D( IID_IDispatcherTimer_UWP, IInspectable_iface ),
        UWP_QI_D( IID_IStateTriggerBase_UWP, IStyle_iface ),
        UWP_QI_D( IID_IMarkupExtension_UWP, IStyle_iface ),
        UWP_QI_D( IID_IStateTriggerBaseProtected_UWP, IStateTrigger_iface ),
        UWP_QI_D( IID_IUIElement10_UWP, IUIElement10_iface ),
        UWP_QI_D( IID_IInputScope_UWP, IInputScope_iface ),
        UWP_QI_D( IID_IInputScopeName_UWP, IInputScopeName_iface ),
        UWP_QI_D( IID_IXamlRoot_UWP, IXamlRoot_iface ),
        UWP_QI_D( IID_IXamlRoot_WinUI3, IXamlRoot_WinUI_iface ),
        UWP_QI_DG( IID_IObservableVector_DO, IObservableVector_iface, QI_GUARD_COLLECTION ),
        UWP_QI_DG( IID_IObservableVector_ICBE, IObservableVector_iface, QI_GUARD_COLLECTION ),
        UWP_QI_DG( IID_IVector_DO, IVector_iface, QI_GUARD_COLLECTION ),
        UWP_QI_DG( IID_IVector_IInspectable_UWP, IVector_iface, QI_GUARD_COLLECTION ),
        UWP_QI_DG( IID_IVector_MBI, IVector_iface, QI_GUARD_COLLECTION ),
        UWP_QI_DG( IID_IVector_MFIB, IVector_iface, QI_GUARD_COLLECTION ),
        UWP_QI_DG( IID_IVector_Transition_UWP, IVector_iface, QI_GUARD_COLLECTION ),
        UWP_QI_DG( IID_IVector_GradientStop_UWP, IVector_iface, QI_GUARD_COLLECTION ),
        UWP_QI_DG( IID_IIterable_DO, IIterable_iface, QI_GUARD_COLLECTION ),
        UWP_QI_DG( IID_IIterable_GradientStop_UWP, IIterable_iface, QI_GUARD_COLLECTION ),
        UWP_QI_DG( IID_IVectorView_DO, IVectorView_iface, QI_GUARD_COLLECTION ),
        UWP_QI_DG( IID_IVectorView_GradientStop_UWP, IVectorView_iface, QI_GUARD_COLLECTION ),
    };
    g_qi_desc_total += ARRAY_SIZE(uwp_qi_descriptors_tail);
    for (i = 0; i < ARRAY_SIZE(uwp_qi_descriptors_tail); i++)
    {
        const struct uwp_qi_desc *d = &uwp_qi_descriptors_tail[i];
        qi_map_put( d->iid, d->off, d->alt_off, d->guard, d->flags );
    }
    }
    for (k = 0; k < ARRAY_SIZE(IID_IUIE_Extra); k++)
        qi_map_put( &IID_IUIE_Extra[k], offsetof( struct uwp_element, IStyle_iface ), 0,
                    QI_GUARD_NONE, 0 );
    g_qi_extra_total = ARRAY_SIZE(IID_IUIE_Extra);
    return TRUE;
}

/* Phase E1 test hooks: inspect the initialized QI map without mutating it.
 * out slots: [0] occupied slots, [1] empty slots, [2] partial slots,
 * [3] guarded slots, [4] static descriptor count, [5] IUIE_Extra expansion
 * count, [6] first-wins duplicate registrations skipped, [7] total probe
 * steps for all occupied slots, [8] max probe distance, [9] registry size. */
UINT32 WINAPI uwp_test_xaml_qi_map_stats( UINT64 *out )
{
    UINT32 idx, occupied = 0, partial = 0, guarded = 0;
    UINT64 probe_sum = 0, probe_max = 0;

    InitOnceExecuteOnce( &g_qi_map_once, init_qi_map, NULL, NULL );
    if (!out) return 0;
    for (idx = 0; idx < UWP_QI_MAP_SIZE; idx++)
    {
        const struct uwp_qi_slot *s = &g_qi_map[idx];
        UINT32 h, probes = 1;

        if (!(s->flags & UWP_QI_FLAG_OCCUPIED)) continue;
        occupied++;
        if (s->flags & UWP_QI_FLAG_PARTIAL) partial++;
        if (s->guard != QI_GUARD_NONE) guarded++;
        h = uwp_qi_hash( s->iid.Data1 ) & (UWP_QI_MAP_SIZE - 1);
        while (h != idx && probes <= UWP_QI_MAP_SIZE) { probes++; h = (h + 1) & (UWP_QI_MAP_SIZE - 1); }
        probe_sum += probes;
        if (probes > probe_max) probe_max = probes;
    }
    out[0] = occupied;
    out[1] = UWP_QI_MAP_SIZE - occupied;
    out[2] = partial;
    out[3] = guarded;
    out[4] = g_qi_desc_total;
    out[5] = g_qi_extra_total;
    out[6] = g_qi_firstwins_skipped;
    out[7] = probe_sum;
    out[8] = probe_max;
    out[9] = UWP_QI_MAP_SIZE;
    return 10;
}

/* Dump occupied slot ordinal (in map index order).  meta: [0] slot index,
 * [1] off, [2] alt_off, [3] guard, [4] flags, [5] probe distance. */
BOOL WINAPI uwp_test_xaml_qi_map_slot( UINT32 ordinal, GUID *iid, UINT64 *meta )
{
    UINT32 idx, seen = 0;

    InitOnceExecuteOnce( &g_qi_map_once, init_qi_map, NULL, NULL );
    for (idx = 0; idx < UWP_QI_MAP_SIZE; idx++)
    {
        const struct uwp_qi_slot *s = &g_qi_map[idx];
        UINT32 h, probes = 1;

        if (!(s->flags & UWP_QI_FLAG_OCCUPIED)) continue;
        if (seen++ != ordinal) continue;
        if (iid) *iid = s->iid;
        if (meta)
        {
            h = uwp_qi_hash( s->iid.Data1 ) & (UWP_QI_MAP_SIZE - 1);
            while (h != idx && probes <= UWP_QI_MAP_SIZE) { probes++; h = (h + 1) & (UWP_QI_MAP_SIZE - 1); }
            meta[0] = idx;
            meta[1] = s->off;
            meta[2] = s->alt_off;
            meta[3] = s->guard;
            meta[4] = s->flags;
            meta[5] = probes;
        }
        return TRUE;
    }
    return FALSE;
}

/* Raw map lookup probe (same hash/partial/linear-probe semantics as QI).
 * meta (optional): [0] slot index, [1] off, [2] alt_off, [3] guard,
 * [4] flags, [5] probe distance.  Returns TRUE when an occupied slot matches. */
BOOL WINAPI uwp_test_xaml_qi_map_lookup( const GUID *iid, UINT64 *meta )
{
    UINT32 idx, probes = 1;

    InitOnceExecuteOnce( &g_qi_map_once, init_qi_map, NULL, NULL );
    if (!iid) return FALSE;
    idx = uwp_qi_hash( iid->Data1 ) & (UWP_QI_MAP_SIZE - 1);
    for (;;)
    {
        const struct uwp_qi_slot *s = &g_qi_map[idx];
        if (!(s->flags & UWP_QI_FLAG_OCCUPIED)) return FALSE;
        if ((s->flags & UWP_QI_FLAG_PARTIAL)
            ? (s->iid.Data1 == iid->Data1 && s->iid.Data2 == iid->Data2 && s->iid.Data3 == iid->Data3)
            : IsEqualGUID( &s->iid, iid ))
        {
            if (meta)
            {
                meta[0] = idx;
                meta[1] = s->off;
                meta[2] = s->alt_off;
                meta[3] = s->guard;
                meta[4] = s->flags;
                meta[5] = probes;
            }
            return TRUE;
        }
        probes++;
        idx = (idx + 1) & (UWP_QI_MAP_SIZE - 1);
        if (probes > UWP_QI_MAP_SIZE) return FALSE;
    }
}

/* IID_IUIE_Extra expansion entry (all historically map to IStyle_iface). */
BOOL WINAPI uwp_test_xaml_qi_extra_iid( UINT32 index, GUID *out )
{
    if (index >= ARRAY_SIZE(IID_IUIE_Extra)) return FALSE;
    if (out) *out = IID_IUIE_Extra[index];
    return TRUE;
}

/* Evaluate a QI map slot's class guard against an element.  Shared between
 * uwp_nondelegating_QueryInterface and uwp_element_get_iids_impl so GetIids
 * lists exactly the faces QI would serve.  *chosen_off receives the face
 * offset (alt_off when the guard selects the alternate face). */
static BOOL uwp_qi_slot_serves( const struct uwp_qi_slot *s, struct uwp_element *impl, UINT16 *chosen_off )
{
    BOOL ok = TRUE;
    UINT16 off = s->off;

    switch (s->guard)
    {
    case QI_GUARD_NONE:
        break;
    case QI_GUARD_TOGGLE_MENU_ITEM:
        ok = (impl->class_flags & (UWP_CF_TOGGLE_MENU_ITEM | UWP_CF_RADIO_MENU_ITEM)) != 0;
        break;
    case QI_GUARD_NOT_TEMPLATE_SELECTOR:
        ok = !(impl->class_flags2 & UWP_CF2_TEMPLATE_SELECTOR);
        break;
    case QI_GUARD_MENU_FLYOUT_SUB_ITEM:
        ok = (impl->class_flags & UWP_CF_MENU_FLYOUT_SUB_ITEM) != 0;
        break;
    case QI_GUARD_MENU_FLYOUT_ITEM:
        ok = (impl->class_flags & UWP_CF_MENU_FLYOUT_ITEM) != 0;
        break;
    case QI_GUARD_AUTOSUGGEST_ALT:
        if (!uwp_is_autosuggest( impl )) off = s->alt_off;
        break;
    case QI_GUARD_FRAME:
        ok = (impl->class_flags2 & UWP_CF2_FRAME) != 0;
        break;
    case QI_GUARD_MEDIA_PLAYER:
        ok = (impl->class_flags & UWP_CF_MEDIA_PLAYER) != 0;
        break;
    case QI_GUARD_NAV_TRANSITION:
        ok = (impl->class_flags2 & UWP_CF2_NAV_TRANSITION) != 0;
        break;
    case QI_GUARD_FLYOUT_ALT:
        if (!uwp_is_flyout( impl )) off = s->alt_off;
        break;
    case QI_GUARD_IMAGE:
        ok = (impl->class_flags2 & UWP_CF2_IMAGE) != 0;
        break;
    case QI_GUARD_EASE:
        ok = (impl->class_flags2 & UWP_CF2_EASE) != 0;
        break;
    case QI_GUARD_NAVVIEW_ALT:
        if (!(impl->class_flags2 & UWP_CF2_NAVVIEW_WINUI))
            off = s->alt_off;
        break;
    case QI_GUARD_NAVVIEW_ITEM:
        ok = (impl->class_flags2 & UWP_CF2_NAVVIEW_ITEM_WINUI) != 0;
        break;
    case QI_GUARD_TWOPANE:
        ok = (impl->class_flags2 & UWP_CF2_TWOPANEVIEW_WINUI) != 0;
        break;
    case QI_GUARD_ANIM_ICON:
        ok = (impl->class_flags2 & UWP_CF2_ANIMATED_ICON_WINUI) != 0;
        break;
    case QI_GUARD_ANIM_VISUAL_SOURCE:
        ok = (impl->class_flags2 & UWP_CF2_ANIM_VISUAL_SOURCE) != 0;
        break;
    case QI_GUARD_SCROLL_VIEWER:
        ok = (impl->kind == UWP_KIND_SCROLL_VIEWER || uwp_is_scroll_viewer( impl ));
        break;
    case QI_GUARD_NOT_FRAME:
        ok = !(impl->class_flags2 & UWP_CF2_FRAME);
        break;
    case QI_GUARD_TABVIEW:
        ok = uwp_is_tabview( impl );
        break;
    case QI_GUARD_NOT_LOADED_SURFACE:
        ok = !uwp_wstr_substr( impl->class_name, L"LoadedImageSurface" );
        break;
    case QI_GUARD_TOGGLE_SWITCH:
        ok = uwp_is_toggle_switch( impl );
        break;
    case QI_GUARD_COLLECTION:
        ok = !impl->delegating || (impl->class_flags2 & UWP_CF2_COLLECTION) != 0 ||
             (impl->class_flags & UWP_CF_LISTVIEW) != 0;
        break;
    }
    *chosen_off = off;
    return ok;
}

/* w125: element_GetIids must return the element's REAL served-face list.
 * .NET Native interop caches RCW projected casts from IInspectable::GetIids;
 * the old hardcoded 3-IID stub {IReferenceTracker, IWeakReferenceSource, IGrid}
 * made every real projected cast fail E_NOINTERFACE without a single QI
 * reaching us (media-player CFrameImpl content-host failfast, deterministic,
 * rip family 0x608918353b74).  Enumerate the QI map (same guards as QI) plus
 * the fixed pre-map faces. */
HRESULT uwp_element_get_iids_impl( struct uwp_element *impl, ULONG *count, IID **iids )
{
    extern const GUID IID_IUIElement_WinUI;
    extern const GUID IID_IFrameworkElement_WinUI;
    extern const GUID IID_IControl_WinUI;
    static const GUID IID_IUIElementProtected_WinUI3 =
        { 0x8f69b9e9, 0x1f00, 0x5834, { 0x9b, 0xf1, 0xa9, 0x25, 0x7b, 0xed, 0x39, 0xf0 } };
    static const GUID *fixed[12];
    UINT32 nfixed = 0;
    IID *arr;
    ULONG total = 0, filled = 0, i, j;
    UINT32 idx;

    fixed[nfixed++] = &IID_IDependencyObject_UWP;
    fixed[nfixed++] = &IID_IDependencyObject_WinUI;
    fixed[nfixed++] = &IID_IUIElement_UWP;
    fixed[nfixed++] = &IID_IUIElement_WinUI;
    fixed[nfixed++] = &IID_IUIElementProtected_WinUI3;
    fixed[nfixed++] = &IID_IFrameworkElement_UWP;
    fixed[nfixed++] = &IID_IFrameworkElement_WinUI;
    fixed[nfixed++] = &IID_IControl_WinUI;
    fixed[nfixed++] = &IID_IWeakReferenceSource_local;
    fixed[nfixed++] = &IID_IReferenceTracker_wine;
    fixed[nfixed++] = &IID_IXamlRootNative;

    if (!count || !iids) return E_POINTER;
    *count = 0;
    *iids = NULL;

    InitOnceExecuteOnce( &g_qi_map_once, init_qi_map, NULL, NULL );

    /* pass 1: count */
    total += ARRAY_SIZE( fixed );
    for (idx = 0; idx < UWP_QI_MAP_SIZE; idx++)
    {
        const struct uwp_qi_slot *s = &g_qi_map[idx];
        UINT16 chosen_off;
        if (!(s->flags & UWP_QI_FLAG_OCCUPIED)) continue;
        if (uwp_qi_slot_serves( s, impl, &chosen_off )) total++;
    }
    if (impl->class_flags2 & UWP_CF2_THEME_SHADOW_EXACT) total++;
    if (impl->class_flags2 & UWP_CF2_VIEWBOX_SUB) total++;
    if (impl->visual) total += 2; /* IDCompositionVisual + IDCompositionVisual2 */

    arr = CoTaskMemAlloc( sizeof(IID) * total );
    if (!arr) return E_OUTOFMEMORY;

    /* pass 2: fill with dedupe (nfixed slots assigned, not ARRAY_SIZE) */
    for (i = 0; i < nfixed; i++)
    {
        BOOL dup = FALSE;
        for (j = 0; j < filled; j++)
            if (IsEqualGUID( &arr[j], fixed[i] )) { dup = TRUE; break; }
        if (!dup) arr[filled++] = *fixed[i];
    }
    for (idx = 0; idx < UWP_QI_MAP_SIZE; idx++)
    {
        const struct uwp_qi_slot *s = &g_qi_map[idx];
        UINT16 chosen_off;
        BOOL dup = FALSE;
        if (!(s->flags & UWP_QI_FLAG_OCCUPIED)) continue;
        if (!uwp_qi_slot_serves( s, impl, &chosen_off )) continue;
        for (j = 0; j < filled; j++)
            if (IsEqualGUID( &arr[j], &s->iid )) { dup = TRUE; break; }
        if (!dup) arr[filled++] = s->iid;
    }
    if (impl->class_flags2 & UWP_CF2_THEME_SHADOW_EXACT)
    {
        static const GUID IID_IThemeShadow_local =
            { 0x3eccad09, 0x7985, 0x5f39, { 0x8b, 0x62, 0x6c, 0x10, 0x69, 0x6d, 0xca, 0x6f } };
        BOOL dup = FALSE;
        for (j = 0; j < filled; j++)
            if (IsEqualGUID( &arr[j], &IID_IThemeShadow_local )) { dup = TRUE; break; }
        if (!dup) arr[filled++] = IID_IThemeShadow_local;
    }
    if (impl->class_flags2 & UWP_CF2_VIEWBOX_SUB)
    {
        static const GUID IID_IViewbox_local =
            { 0x510683e8, 0xd0fe, 0x5ef4, { 0x85, 0xbd, 0xe1, 0x13, 0x10, 0x76, 0xac, 0x22 } };
        BOOL dup = FALSE;
        for (j = 0; j < filled; j++)
            if (IsEqualGUID( &arr[j], &IID_IViewbox_local )) { dup = TRUE; break; }
        if (!dup) arr[filled++] = IID_IViewbox_local;
    }
    if (impl->visual)
    {
        BOOL dup1 = FALSE, dup2 = FALSE;
        for (j = 0; j < filled; j++)
        {
            if (IsEqualGUID( &arr[j], &IID_IDCompositionVisual )) dup1 = TRUE;
            if (IsEqualGUID( &arr[j], &IID_IDCompositionVisual2 )) dup2 = TRUE;
        }
        if (!dup1) arr[filled++] = IID_IDCompositionVisual;
        if (!dup2) arr[filled++] = IID_IDCompositionVisual2;
    }

    *count = filled;
    *iids = arr;
    TRACE( "uwp_element_get_iids_impl %s -> %lu iids\n", debugstr_w( impl->class_name ), (unsigned long)filled );
    return S_OK;
}

/* Fixed pre-map element QI arms, kept in descriptor form so the hot path stays
 * a single table walk.  Behaviour is identical to the historical if/else chain:
 * eight exact IIDs map to their inline interface slots; ThemeShadow is the one
 * conditional face after the table. */
struct uwp_qi_fixed_arm
{
    const GUID *iid;
    size_t offset;
};

static void *uwp_qi_fixed_arm_lookup( struct uwp_element *impl, REFIID iid )
{
    extern const GUID IID_IUIElement_WinUI;
    extern const GUID IID_IFrameworkElement_WinUI;
    extern const GUID IID_IControl_WinUI;
    static const GUID IID_IUIElementProtected_WinUI3 =
        { 0x8f69b9e9, 0x1f00, 0x5834, { 0x9b, 0xf1, 0xa9, 0x25, 0x7b, 0xed, 0x39, 0xf0 } };
    static const GUID IID_IThemeShadow_local =
        { 0x3eccad09, 0x7985, 0x5f39, { 0x8b, 0x62, 0x6c, 0x10, 0x69, 0x6d, 0xca, 0x6f } };
    static const struct uwp_qi_fixed_arm arms[] =
    {
        { &IID_IDependencyObject_UWP,       offsetof( struct uwp_element, IDependencyObject_iface ) },
        { &IID_IDependencyObject_WinUI,     offsetof( struct uwp_element, IDependencyObject_WinUI_iface ) },
        { &IID_IUIElement_UWP,              offsetof( struct uwp_element, IUIElement_iface ) },
        { &IID_IUIElement_WinUI,            offsetof( struct uwp_element, IUIElement_WinUI_iface ) },
        { &IID_IFrameworkElement_UWP,       offsetof( struct uwp_element, IFrameworkElement_iface ) },
        { &IID_IFrameworkElement_WinUI,     offsetof( struct uwp_element, IFrameworkElement_WinUI_iface ) },
        { &IID_IControl_WinUI,              offsetof( struct uwp_element, IControl_iface ) },
        { &IID_IUIElementProtected_WinUI3,  offsetof( struct uwp_element, IUIElementProtected_iface ) },
    };
    size_t i;

    for (i = 0; i < ARRAY_SIZE( arms ); i++)
        if (IsEqualGUID( iid, arms[i].iid ))
            return (BYTE *)impl + arms[i].offset;
    if ((impl->class_flags2 & UWP_CF2_THEME_SHADOW_EXACT) &&
        IsEqualGUID( iid, &IID_IThemeShadow_local ))
        return &impl->IStyle_iface;
    return NULL;
}

HRESULT WINAPI uwp_nondelegating_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, nondelegating_iface );
    UINT32 idx;
    static const GUID IID_IViewbox_local =
        { 0x510683e8, 0xd0fe, 0x5ef4, { 0x85, 0xbd, 0xe1, 0x13, 0x10, 0x76, 0xac, 0x22 } };
    if (!out) return E_POINTER;
    xaml_dispatch_stats.xaml_qi_calls++;
    *out = NULL;

    /* Inline fast-paths for hottest IIDs */
    /* NOTE: do NOT serve IReferenceTrackerTarget here.  Accepting it changes
     * the .NET ComWrappers RCW-creation flow (tracker dance through
     * GetStrongValue) and AVs inside ComWrappers.TryGetOrCreateObjectForComInstanceInternal
     * at Microsoft.UI.Xaml.Controls.Grid..ctor (WhatsApp MainWindow); leaving
     * it rejected keeps the fallback wrapper path the runtime handles fine. */
    if (IsEqualGUID( iid, &IID_IViewbox_local ) &&
        (impl->class_flags2 & UWP_CF2_VIEWBOX_SUB))
    {
        *out = &impl->IViewbox_iface;
        InterlockedIncrement( &impl->ref );
        xaml_dispatch_stats.xaml_qi_inline_hits++;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_UWP_ELEM_SELF ) ||
        IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ))
    {
        *out = &impl->nondelegating_iface;
        InterlockedIncrement( &impl->ref );
        xaml_dispatch_stats.xaml_qi_inline_hits++;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IDispatch ))
    {
        *out = &impl->IDispatch_iface;
        InterlockedIncrement( &impl->ref );
        xaml_dispatch_stats.xaml_qi_inline_hits++;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IMarshal ))
    {
        /* WinRT objects are agile: the projection asks the instance for
         * IMarshal right after activation (TrayIconManager builds the
         * BitmapImage on a worker thread) and falls back to a proxied
         * channel that fails with RPC_E_WRONG_THREAD (0x8001010e) when
         * the instance refuses.  Serve the free-threaded marshaler the
         * same way the class factories (uwp_cf_QI) do. */
        IUnknown *ftm = impl->ftm_marshal;
        if (!ftm)
        {
            IUnknown *created = NULL;
            if (SUCCEEDED( CoCreateFreeThreadedMarshaler( (IUnknown *)&impl->IInspectable_iface, &created ) ))
            {
                if (InterlockedCompareExchangePointer( (void **)&impl->ftm_marshal, created, NULL ))
                    IUnknown_Release( created ); /* lost the race */
                ftm = impl->ftm_marshal;
            }
        }
        if (!ftm) return E_OUTOFMEMORY;
        return IUnknown_QueryInterface( ftm, &IID_IMarshal, out );
    }
    if (IsEqualGUID( iid, &IID_IAgileObject ))
    {
        if (impl->delegating && impl->outer)
        {
            *out = &impl->IInspectable_iface;
            IInspectable_AddRef( impl->outer );
            xaml_dispatch_stats.xaml_qi_inline_hits++;
            return S_OK;
        }
        *out = &impl->nondelegating_iface;
        InterlockedIncrement( &impl->ref );
        xaml_dispatch_stats.xaml_qi_inline_hits++;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        *out = &impl->IReferenceTracker_iface;
        InterlockedIncrement( &impl->ref );
        xaml_dispatch_stats.xaml_qi_inline_hits++;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IWeakReferenceSource_local ))
    {
        *out = &impl->IWeakReferenceSource_iface;
        InterlockedIncrement( &impl->ref );
        xaml_dispatch_stats.xaml_qi_inline_hits++;
        return S_OK;
    }

    if (!*out)
        *out = uwp_qi_fixed_arm_lookup( impl, iid );
    if (!*out)
    {
        InitOnceExecuteOnce( &g_qi_map_once, init_qi_map, NULL, NULL );
        idx = uwp_qi_hash( iid->Data1 ) & (UWP_QI_MAP_SIZE - 1);
        for (;;)
        {
            const struct uwp_qi_slot *s = &g_qi_map[idx];
            if (!(s->flags & UWP_QI_FLAG_OCCUPIED)) break;
            if ((s->flags & UWP_QI_FLAG_PARTIAL)
                ? (s->iid.Data1 == iid->Data1 && s->iid.Data2 == iid->Data2 && s->iid.Data3 == iid->Data3)
                : IsEqualGUID( &s->iid, iid ))
            {
                UINT16 chosen_off;
                if (uwp_qi_slot_serves( s, impl, &chosen_off ))
                    *out = (char *)impl + chosen_off;
                break;
            }
            idx = (idx + 1) & (UWP_QI_MAP_SIZE - 1);
        }
    }

    if (!*out && (IsEqualGUID( iid, &IID_IDCompositionVisual ) ||
                  IsEqualGUID( iid, &IID_IDCompositionVisual2 )))
    {
        if (impl->visual)
        {
            *out = impl->visual;
            IDCompositionVisual_AddRef( impl->visual );
            xaml_dispatch_stats.xaml_qi_generic_hits++;
            return S_OK;
        }
    }

    if (!*out && IsEqualGUID( iid, &IID_IXamlRootNative ))
    {
        /* WinUI3 DXAML elements forward the XamlRoot private face to the root;
         * the WebView2 control consumes it for the browser host window. */
        *out = &xamlroot_native_iface;
        xaml_dispatch_stats.xaml_qi_generic_hits++;
        TRACE( "uwp_nondelegating_QI: %s -> IXamlRootNative on %s\n", debugstr_guid(iid), debugstr_w(impl->class_name) );
        return S_OK;
    }

    if (*out)
    {
        TRACE( "uwp_nondelegating_QI: matched %s -> %p on %s\n", debugstr_guid(iid), *out, debugstr_w(impl->class_name) );
        if (impl->delegating && impl->outer)
            IInspectable_AddRef( impl->outer );
        else
            InterlockedIncrement( &impl->ref );
        xaml_dispatch_stats.xaml_qi_generic_hits++;
        return S_OK;
    }

    xaml_dispatch_stats.xaml_qi_misses++;
    TRACE( "uwp_nondelegating_QI: %s not matched on %s\n", debugstr_guid(iid), debugstr_w(impl->class_name) );
    return E_NOINTERFACE;
}

void uwp_event_bag_destroy( struct uwp_event_bag *ev )
{
    if (!ev) return;
    xaml_event_registry_clear( &ev->xaml_root_changed_reg );
    xaml_event_registry_clear( &ev->tbtn_checked_reg );
    xaml_event_registry_clear( &ev->tbtn_unchecked_reg );
    xaml_event_registry_clear( &ev->popup_opened_reg );
    xaml_event_registry_clear( &ev->popup_closed_reg );
    xaml_event_registry_clear( &ev->sel_changed_reg );
    xaml_event_registry_clear( &ev->cb_opened_reg );
    xaml_event_registry_clear( &ev->cb_closed_reg );
    xaml_event_registry_clear( &ev->ptr_pressed_reg );
    xaml_event_registry_clear( &ev->ptr_moved_reg );
    xaml_event_registry_clear( &ev->ptr_released_reg );
    xaml_event_registry_clear( &ev->ptr_entered_reg );
    xaml_event_registry_clear( &ev->ptr_exited_reg );
    xaml_event_registry_clear( &ev->ptr_capture_lost_reg );
    xaml_event_registry_clear( &ev->tapped_reg );
    xaml_event_registry_clear( &ev->ptr_canceled_reg );
    xaml_event_registry_clear( &ev->ptr_wheel_reg );
    xaml_event_registry_clear( &ev->got_focus_reg );
    xaml_event_registry_clear( &ev->lost_focus_reg );
    xaml_event_registry_clear( &ev->nav_sel_changed_reg );
    xaml_event_registry_clear( &ev->nav_item_invoked_reg );
    xaml_event_registry_clear( &ev->frame_navigated_reg );
    xaml_event_registry_clear( &ev->preview_keydown_reg );
    xaml_event_registry_clear( &ev->keydown_reg );
    xaml_event_registry_clear( &ev->keyup_reg );
    xaml_event_registry_clear( &ev->char_received_reg );
    xaml_event_registry_clear( &ev->asb_text_changed_reg );
    xaml_event_registry_clear( &ev->asb_query_submitted_reg );
    xaml_event_registry_clear( &ev->asb_suggestion_chosen_reg );
    xaml_event_registry_clear( &ev->obsvec_changed_reg );
    xaml_event_registry_clear( &ev->timer_tick_reg );
    xaml_event_registry_clear( &ev->img_opened_reg );
    xaml_event_registry_clear( &ev->loaded_reg );
    xaml_event_registry_clear( &ev->evc_reg );
    xaml_event_registry_clear( &ev->size_changed_reg );
    xaml_event_registry_clear( &ev->layout_updated_reg );
    xaml_event_registry_clear( &ev->click_reg );
    xaml_event_registry_clear( &ev->dc_reg );
    xaml_event_registry_clear( &ev->loading_reg );
    xaml_event_registry_clear( &ev->tab_add_reg );
    xaml_event_registry_clear( &ev->tab_close_reg );
    xaml_event_registry_clear( &ev->accel_invoked_reg );
    xaml_event_registry_clear( &ev->exec_req_reg );
    xaml_event_registry_clear( &ev->tip_closing_reg );
    xaml_event_registry_clear( &ev->tip_closed_reg );
    xaml_event_registry_clear( &ev->flyout_opening_reg );
    xaml_event_registry_clear( &ev->flyout_closed_reg );
    xaml_event_registry_clear( &ev->cdp_date_changed_reg );
    xaml_event_registry_clear( &ev->pivot_item_loading_reg );
    xaml_event_registry_clear( &ev->pivot_item_loaded_reg );
    xaml_event_registry_clear( &ev->sv_pane_closing_reg );
    xaml_event_registry_clear( &ev->sv_pane_closed_reg );
    xaml_event_registry_clear( &ev->sv_pane_opening_reg );
    xaml_event_registry_clear( &ev->sv_pane_opened_reg );
    xaml_event_registry_clear( &ev->actual_theme_reg );
    free( ev );
}

/* ============================================================================
 * 5. DataContext Propagation, Loaded & OnApplyTemplate Dispatch, Frame Navigate
 * ============================================================================ */


static const GUID *const uwp_event_args_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};

static const GUID IID_IContainerContentChangingEventArgs_g =
    { 0x13922481, 0x41f3, 0x4e20, { 0xb6, 0x3a, 0x3f, 0x53, 0x63, 0x2e, 0x10, 0x85 } };

static void WINAPI uwp_ccc_args_destroy( struct winrt_obj *obj )
{
    struct uwp_ccc_args *a = CONTAINING_RECORD( obj, struct uwp_ccc_args, core );
    if (a->item) IInspectable_Release( a->item );
    if (a->item_container) IInspectable_Release( a->item_container );
    free( a );
}
static const struct winrt_flat_face_entry uwp_ccc_faces[] =
{
    { &IID_IContainerContentChangingEventArgs_g, offsetof( struct uwp_ccc_args, vtbl ) },
};
static const struct winrt_type uwp_ccc_type =
{
    "Windows.UI.Xaml.Controls.ContainerContentChangingEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_ccc_args_destroy,
    uwp_event_args_reject_iids, ARRAY_SIZE( uwp_event_args_reject_iids ),
    uwp_ccc_faces, ARRAY_SIZE( uwp_ccc_faces ),
};

static HRESULT WINAPI uwp_ccc_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct uwp_ccc_args *a = CONTAINING_RECORD( iface, struct uwp_ccc_args, vtbl );
    return winrt_obj_qi( &a->core, iface, iid, out );
}

static ULONG WINAPI uwp_ccc_AddRef( void *iface )
{
    struct uwp_ccc_args *a = CONTAINING_RECORD( iface, struct uwp_ccc_args, vtbl );
    return winrt_obj_addref( &a->core );
}

ULONG WINAPI uwp_ccc_Release( void *iface )
{
    struct uwp_ccc_args *a = CONTAINING_RECORD( iface, struct uwp_ccc_args, vtbl );
    return winrt_obj_release( &a->core );
}

static HRESULT WINAPI uwp_ccc_GetIids( void *iface, ULONG *cnt, IID **iids )
{
    if (cnt) *cnt = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI uwp_ccc_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Controls.ContainerContentChangingEventArgs", 58, name );
}

static HRESULT WINAPI uwp_ccc_GetTrustLevel( void *iface, TrustLevel *tl )
{
    if (tl) *tl = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI uwp_ccc_get_ItemContainer( void *iface, void **out )
{
    struct uwp_ccc_args *a = (struct uwp_ccc_args *)iface;
    if (!out) return E_POINTER;
    *out = a->item_container;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static HRESULT WINAPI uwp_ccc_get_InRecycleQueue( void *iface, boolean *out ) { if (out) *out = ((struct uwp_ccc_args *)iface)->in_recycle; return S_OK; }
static HRESULT WINAPI uwp_ccc_get_ItemIndex( void *iface, INT32 *out ) { if (out) *out = 0; return S_OK; }
static HRESULT WINAPI uwp_ccc_get_Item( void *iface, IInspectable **out )
{
    struct uwp_ccc_args *a = (struct uwp_ccc_args *)iface;
    if (!out) return E_POINTER;
    *out = a->item;
    if (*out) IInspectable_AddRef( *out );
    return S_OK;
}
static HRESULT WINAPI uwp_ccc_get_Phase( void *iface, UINT32 *out ) { if (out) *out = ((struct uwp_ccc_args *)iface)->phase; return S_OK; }
static HRESULT WINAPI uwp_ccc_put_Handled( void *iface, boolean v ) { ((struct uwp_ccc_args *)iface)->handled = v; return S_OK; }
static HRESULT WINAPI uwp_ccc_get_Handled( void *iface, boolean *out ) { if (out) *out = ((struct uwp_ccc_args *)iface)->handled; return S_OK; }
static HRESULT WINAPI uwp_ccc_RegisterUpdateCallback( void *iface, void *cb ) { return S_OK; }
static HRESULT WINAPI uwp_ccc_RegisterUpdateCallbackWithPhase( void *iface, UINT32 p, void *cb ) { return S_OK; }

const void *uwp_ccc_vtbl[] =
{
    uwp_ccc_QueryInterface,
    uwp_ccc_AddRef,
    uwp_ccc_Release,
    uwp_ccc_GetIids,
    uwp_ccc_GetRuntimeClassName,
    uwp_ccc_GetTrustLevel,
    uwp_ccc_get_ItemContainer,
    uwp_ccc_get_InRecycleQueue,
    uwp_ccc_get_ItemIndex,
    uwp_ccc_get_Item,
    uwp_ccc_get_Phase,
    uwp_ccc_put_Handled,
    uwp_ccc_get_Handled,
    uwp_ccc_RegisterUpdateCallback,
    uwp_ccc_RegisterUpdateCallbackWithPhase,
};

struct uwp_ccc_args *uwp_ccc_args_create( void )
{
    struct uwp_ccc_args *a = calloc( 1, sizeof(*a) );
    if (!a) return NULL;
    a->vtbl = uwp_ccc_vtbl;
    a->ref = 1;
    winrt_obj_init_flat_refs( &a->core, &uwp_ccc_type, (void *)&a->vtbl, 1 );
    return a;
}


/* Loaded/Click/Navigation callbacks receive this: McgMarshal ComInterfaceToObject
 * calls GetRuntimeClassName on it, so it must be an element face naming
 * RoutedEventArgs. */
struct uwp_element *g_routed_args_el = NULL;
struct uwp_routed_args
{
    IInspectable IInspectable_iface;
    LONG ref;
    IInspectable *orig_source;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry uwp_routed_args_faces[] =
{
    { &IID_IRoutedEventArgs_QI_UWP, offsetof( struct uwp_routed_args, IInspectable_iface ) },
    { &IID_IRoutedEventArgs_Clone_UWP, offsetof( struct uwp_routed_args, IInspectable_iface ) },
    { &IID_IRoutedEventArgs2_UWP, offsetof( struct uwp_routed_args, IInspectable_iface ) },
    { &IID_IRoutedEventArgs_WinUI3, offsetof( struct uwp_routed_args, IInspectable_iface ) },
};
static void WINAPI uwp_routed_args_destroy( struct winrt_obj *obj )
{
    struct uwp_routed_args *a = CONTAINING_RECORD( obj, struct uwp_routed_args, core );
    if (a->orig_source) IInspectable_Release( a->orig_source );
    free( a );
}
static const struct winrt_type uwp_routed_args_type =
{
    "Windows.UI.Xaml.RoutedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_routed_args_destroy,
    uwp_event_args_reject_iids, ARRAY_SIZE( uwp_event_args_reject_iids ),
    uwp_routed_args_faces, ARRAY_SIZE( uwp_routed_args_faces ),
};
static HRESULT WINAPI uwp_routed_args_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_routed_args *a = CONTAINING_RECORD( iface, struct uwp_routed_args, IInspectable_iface );
    return winrt_obj_qi( &a->core, iface, iid, out );
}
static ULONG WINAPI uwp_routed_args_AddRef( void *iface )
{
    struct uwp_routed_args *a = CONTAINING_RECORD( iface, struct uwp_routed_args, IInspectable_iface );
    return winrt_obj_addref( &a->core );
}
static ULONG WINAPI uwp_routed_args_Release( void *iface )
{
    struct uwp_routed_args *a = CONTAINING_RECORD( iface, struct uwp_routed_args, IInspectable_iface );
    return winrt_obj_release( &a->core );
}
static HRESULT WINAPI uwp_routed_args_GetIids( IInspectable *iface, ULONG *c, IID **i )
{
    if (c) *c = 0;
    if (i) *i = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_routed_args_GetRuntimeClassName( IInspectable *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.UI.Xaml.RoutedEventArgs";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI uwp_routed_args_GetTrustLevel( IInspectable *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI uwp_routed_args_get_OriginalSource( void *iface, IInspectable **out )
{
    struct uwp_routed_args *a = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_routed_args, IInspectable_iface );
    if (!out) return E_POINTER;
    if (a && a->orig_source)
    {
        IInspectable_AddRef( a->orig_source );
        *out = a->orig_source;
    }
    else if (g_routed_args_el)
    {
        IInspectable *src = g_routed_args_el->outer ? g_routed_args_el->outer : &g_routed_args_el->IInspectable_iface;
        IInspectable_AddRef( src );
        *out = src;
    }
    else
    {
        *out = NULL;
    }
    return S_OK;
}
static const void *const uwp_routed_args_vtbl[16] =
{
    uwp_routed_args_QI,
    uwp_routed_args_AddRef,
    uwp_routed_args_Release,
    uwp_routed_args_GetIids,
    uwp_routed_args_GetRuntimeClassName,
    uwp_routed_args_GetTrustLevel,
    uwp_routed_args_get_OriginalSource,
    [7 ... 15] = uwp_generic_noop,
};

static struct uwp_routed_args *uwp_routed_args_alloc( IInspectable *orig_source )
{
    struct uwp_routed_args *a = malloc( sizeof(*a) );
    if (!a) return NULL;
    a->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_routed_args_vtbl;
    a->ref = 1;
    a->orig_source = orig_source;
    if (orig_source) IInspectable_AddRef( orig_source );
    winrt_obj_init_flat_refs( &a->core, &uwp_routed_args_type,
                              (void *)&a->IInspectable_iface, 1 );
    return a;
}

/* McgMarshal caches the RCW (__ComObject) per IUnknown pointer and pins its
 * interop type at the first crossing.  Handlers registered on one element
 * often use distinct delegate args types (RoutedEventArgs vs RoutedEventArgs2),
 * so each fire allocates its own lightweight args object to keep cached RCW types matching. */
void *g_routed_args_for( struct uwp_element *el )
{
    IInspectable *orig_source = el ? (el->outer ? el->outer : &el->IInspectable_iface) : NULL;
    struct uwp_routed_args *a = uwp_routed_args_alloc( orig_source );

    if (!a) return uwp_dp_routed_args_fallback();
    return &a->IInspectable_iface;
}

void *g_routed_args(void)
{
    return g_routed_args_for( g_routed_args_el );
}
#define g_dummy_routed_args g_routed_args()


static const GUID IID_ISizeChangedEventArgs_UWP =
    { 0xd5312e60, 0x5cc1, 0x42a1, { 0x92, 0x0c, 0x1a, 0xf4, 0x6b, 0xe2, 0xf9, 0x86 } };

static const struct winrt_flat_face_entry uwp_sc_args_faces[] =
{
    { &IID_ISizeChangedEventArgs_UWP, offsetof( struct uwp_sc_args_obj, vtbl ) },
    { &IID_IRoutedEventArgs_QI_UWP, offsetof( struct uwp_sc_args_obj, vtbl ) },
};
static const struct winrt_type uwp_sc_args_type =
{
    "Windows.UI.Xaml.SizeChangedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL, NULL,
    uwp_event_args_reject_iids, ARRAY_SIZE( uwp_event_args_reject_iids ),
    uwp_sc_args_faces, ARRAY_SIZE( uwp_sc_args_faces ),
};
static HRESULT WINAPI uwp_sc_args_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_sc_args_obj *a = CONTAINING_RECORD( iface, struct uwp_sc_args_obj, vtbl );
    return winrt_obj_qi( &a->core, iface, iid, out );
}
static ULONG WINAPI uwp_sc_args_AddRef( void *iface )
{
    struct uwp_sc_args_obj *a = CONTAINING_RECORD( iface, struct uwp_sc_args_obj, vtbl );
    return winrt_obj_addref( &a->core );
}
static ULONG WINAPI uwp_sc_args_Release( void *iface )
{
    struct uwp_sc_args_obj *a = CONTAINING_RECORD( iface, struct uwp_sc_args_obj, vtbl );
    return winrt_obj_release( &a->core );
}
static HRESULT WINAPI uwp_sc_args_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI uwp_sc_args_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.UI.Xaml.SizeChangedEventArgs";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI uwp_sc_args_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI uwp_sc_args_get_PreviousSize( void *iface, Size *sz )
{
    if (sz) { sz->Width = 0.0f; sz->Height = 0.0f; }
    return S_OK;
}
float g_sc_new_w = 1272.0f, g_sc_new_h = 990.0f;
static HRESULT WINAPI uwp_sc_args_get_NewSize( void *iface, Size *sz )
{
    if (sz) { sz->Width = g_sc_new_w > 0.0f ? g_sc_new_w : 1272.0f; sz->Height = g_sc_new_h > 0.0f ? g_sc_new_h : 990.0f; }
    return S_OK;
}
static const void *const uwp_sc_args_vtbl[] =
{
    uwp_sc_args_QI, uwp_sc_args_AddRef, uwp_sc_args_Release,
    uwp_sc_args_GetIids, uwp_sc_args_GetRuntimeClassName, uwp_sc_args_GetTrustLevel,
    uwp_sc_args_get_PreviousSize,
    uwp_sc_args_get_NewSize,
};
struct uwp_sc_args_obj uwp_sc_args_obj = { uwp_sc_args_vtbl };

void qi_events_objects_init( void )
{
    winrt_obj_init_flat_refs( &uwp_sc_args_obj.core, &uwp_sc_args_type,
                              (void *)&uwp_sc_args_obj.vtbl, 1 );
}


static const GUID IID_ITappedRoutedEventArgs_UWP =
    { 0xa099e6be, 0xe624, 0x459a, { 0xbb, 0x1d, 0xe0, 0x5c, 0x73, 0xe2, 0xcc, 0x66 } };

static const struct winrt_flat_face_entry uwp_tap_faces[] =
{
    { &IID_ITappedRoutedEventArgs_UWP, offsetof( struct uwp_tapped_args, ITappedRoutedEventArgs_iface ) },
    { &IID_IRoutedEventArgs_QI_UWP, offsetof( struct uwp_tapped_args, IRoutedEventArgs_iface ) },
};
static void WINAPI uwp_tap_destroy( struct winrt_obj *obj )
{
    struct uwp_tapped_args *a = CONTAINING_RECORD( obj, struct uwp_tapped_args, core );
    if (a->orig_source) IInspectable_Release( a->orig_source );
    free( a );
}
static const struct winrt_type uwp_tap_type =
{
    "Windows.UI.Xaml.Input.TappedRoutedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_tap_destroy,
    uwp_event_args_reject_iids, ARRAY_SIZE( uwp_event_args_reject_iids ),
    uwp_tap_faces, ARRAY_SIZE( uwp_tap_faces ),
};

static inline struct uwp_tapped_args *impl_from_tap( void *iface )
{
    return CONTAINING_RECORD( iface, struct uwp_tapped_args, ITappedRoutedEventArgs_iface );
}
static inline struct uwp_tapped_args *impl_from_tap_routed( void *iface )
{
    return CONTAINING_RECORD( iface, struct uwp_tapped_args, IRoutedEventArgs_iface );
}
static HRESULT WINAPI uwp_tap_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_tapped_args *a = impl_from_tap( iface );
    return winrt_obj_qi( &a->core, iface, iid, out );
}
static ULONG WINAPI uwp_tap_AddRef( void *iface ) { return winrt_obj_addref( &impl_from_tap( iface )->core ); }
ULONG WINAPI uwp_tap_Release( void *iface )
{
    struct uwp_tapped_args *a = impl_from_tap( iface );
    return winrt_obj_release( &a->core );
}
static HRESULT WINAPI uwp_tap_GetIids( void *iface, ULONG *cnt, IID **iids ) { *cnt = 0; *iids = NULL; return S_OK; }
static HRESULT WINAPI uwp_tap_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.UI.Xaml.Input.TappedRoutedEventArgs";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI uwp_tap_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI uwp_tap_get_PointerDeviceType( void *iface, INT32 *v ) { if (v) *v = 2; return S_OK; } /* Mouse */
static HRESULT WINAPI uwp_tap_get_Handled( void *iface, boolean *v ) { if (v) *v = impl_from_tap( iface )->handled; return S_OK; }
static HRESULT WINAPI uwp_tap_put_Handled( void *iface, boolean v ) { impl_from_tap( iface )->handled = v; return S_OK; }
static HRESULT WINAPI uwp_tap_GetPosition( void *iface, void *rel, Point *pt )
{
    struct uwp_tapped_args *a = impl_from_tap( iface );
    if (pt) { pt->X = a->x; pt->Y = a->y; }
    return S_OK;
}
static HRESULT WINAPI uwp_tap_routed_QI( void *iface, REFIID iid, void **out ) { return uwp_tap_QI( &impl_from_tap_routed(iface)->ITappedRoutedEventArgs_iface, iid, out ); }
static ULONG WINAPI uwp_tap_routed_AddRef( void *iface ) { return uwp_tap_AddRef( &impl_from_tap_routed(iface)->ITappedRoutedEventArgs_iface ); }
static ULONG WINAPI uwp_tap_routed_Release( void *iface ) { return uwp_tap_Release( &impl_from_tap_routed(iface)->ITappedRoutedEventArgs_iface ); }
static HRESULT WINAPI uwp_tap_routed_GetIids( void *iface, ULONG *c, IID **i ) { return uwp_tap_GetIids( &impl_from_tap_routed(iface)->ITappedRoutedEventArgs_iface, c, i ); }
static HRESULT WINAPI uwp_tap_routed_GetRuntimeClassName( void *iface, HSTRING *n ) { return uwp_tap_GetRuntimeClassName( &impl_from_tap_routed(iface)->ITappedRoutedEventArgs_iface, n ); }
static HRESULT WINAPI uwp_tap_routed_GetTrustLevel( void *iface, TrustLevel *l ) { return uwp_tap_GetTrustLevel( &impl_from_tap_routed(iface)->ITappedRoutedEventArgs_iface, l ); }
static HRESULT WINAPI uwp_tap_routed_get_OriginalSource( void *iface, IInspectable **out )
{
    struct uwp_tapped_args *a = impl_from_tap_routed( iface );
    if (!out) return E_POINTER;
    *out = a->orig_source;
    if (*out) IInspectable_AddRef( *out );
    return S_OK;
}
const void *uwp_tap_vtbl[] =
{
    uwp_tap_QI, uwp_tap_AddRef, uwp_tap_Release,
    uwp_tap_GetIids, uwp_tap_GetRuntimeClassName, uwp_tap_GetTrustLevel,
    uwp_tap_get_PointerDeviceType, uwp_tap_get_Handled, uwp_tap_put_Handled, uwp_tap_GetPosition,
};
const void *uwp_tap_routed_vtbl[] =
{
    uwp_tap_routed_QI, uwp_tap_routed_AddRef, uwp_tap_routed_Release,
    uwp_tap_routed_GetIids, uwp_tap_routed_GetRuntimeClassName, uwp_tap_routed_GetTrustLevel,
    uwp_tap_routed_get_OriginalSource,
};

struct uwp_tapped_args *uwp_tapped_args_create( IInspectable *orig_source, float x, float y )
{
    struct uwp_tapped_args *a = calloc( 1, sizeof(*a) );
    if (!a) return NULL;
    a->ITappedRoutedEventArgs_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_tap_vtbl;
    a->IRoutedEventArgs_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_tap_routed_vtbl;
    a->ref = 1;
    a->orig_source = orig_source;
    if (orig_source) IInspectable_AddRef( orig_source );
    a->x = x;
    a->y = y;
    winrt_obj_init_flat_refs( &a->core, &uwp_tap_type,
                              (void *)&a->ITappedRoutedEventArgs_iface, 1 );
    return a;
}


/* ============================================================================
 * 7b. Generic Pointer Hit-Testing, Capture, Bubbling & PointerRoutedEventArgs
 * ============================================================================ */

static const GUID IID_IPointerRoutedEventArgs_UWP =
    { 0xda628f0a, 0x9752, 0x49e2, { 0xbd, 0xe2, 0x49, 0xec, 0xca, 0xb9, 0x19, 0x4d } };
static const GUID IID_IPointer_UWP =
    { 0x5ee8f39f, 0x747d, 0x4171, { 0x90, 0xe6, 0xcd, 0x37, 0xa9, 0xdf, 0xfb, 0x11 } };

struct uwp_pointer
{
    const void **lpVtbl;
    LONG ref;
    UINT32 pointer_id;
    BOOL is_in_contact;
    BOOL is_in_range;
    struct winrt_obj core;
};

static void WINAPI uwp_ptr_destroy( struct winrt_obj *obj )
{
    struct uwp_pointer *p = CONTAINING_RECORD( obj, struct uwp_pointer, core );
    free( p );
}
static const struct winrt_flat_face_entry uwp_ptr_faces[] =
{
    { &IID_IPointer_UWP, offsetof( struct uwp_pointer, lpVtbl ) },
};
static const struct winrt_type uwp_ptr_type =
{
    "Windows.UI.Xaml.Input.Pointer",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_ptr_destroy,
    uwp_event_args_reject_iids, ARRAY_SIZE( uwp_event_args_reject_iids ),
    uwp_ptr_faces, ARRAY_SIZE( uwp_ptr_faces ),
};

static HRESULT WINAPI uwp_ptr_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_pointer *p = CONTAINING_RECORD( iface, struct uwp_pointer, lpVtbl );
    return winrt_obj_qi( &p->core, iface, iid, out );
}
static ULONG WINAPI uwp_ptr_AddRef( void *iface )
{
    struct uwp_pointer *p = CONTAINING_RECORD( iface, struct uwp_pointer, lpVtbl );
    return winrt_obj_addref( &p->core );
}
static ULONG WINAPI uwp_ptr_Release( void *iface )
{
    struct uwp_pointer *p = CONTAINING_RECORD( iface, struct uwp_pointer, lpVtbl );
    return winrt_obj_release( &p->core );
}
static HRESULT WINAPI uwp_ptr_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Input.Pointer", 29, name );
}
static HRESULT WINAPI uwp_ptr_get_PointerId( void *iface, UINT32 *val )
{
    if (!val) return E_POINTER;
    *val = ((struct uwp_pointer *)iface)->pointer_id;
    return S_OK;
}
static HRESULT WINAPI uwp_ptr_get_PointerDeviceType( void *iface, PointerDeviceType *val )
{
    if (!val) return E_POINTER;
    *val = PointerDeviceType_Mouse;
    return S_OK;
}
static HRESULT WINAPI uwp_ptr_get_IsInContact( void *iface, boolean *val )
{
    if (!val) return E_POINTER;
    *val = ((struct uwp_pointer *)iface)->is_in_contact ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_ptr_get_IsInRange( void *iface, boolean *val )
{
    if (!val) return E_POINTER;
    *val = ((struct uwp_pointer *)iface)->is_in_range ? TRUE : FALSE;
    return S_OK;
}
static const void *uwp_ptr_vtbl[] =
{
    uwp_ptr_QI,
    uwp_ptr_AddRef,
    uwp_ptr_Release,
    uwp_sub_GetIids,
    uwp_ptr_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    uwp_ptr_get_PointerId,
    uwp_ptr_get_PointerDeviceType,
    uwp_ptr_get_IsInContact,
    uwp_ptr_get_IsInRange,
};

static struct uwp_pointer *uwp_pointer_create_with( UINT32 pointer_id, BOOL is_in_contact,
                                                    BOOL is_in_range )
{
    struct uwp_pointer *p = calloc( 1, sizeof(*p) );
    if (!p) return NULL;
    p->lpVtbl = uwp_ptr_vtbl;
    p->ref = 1;
    p->pointer_id = pointer_id ? pointer_id : 1;
    p->is_in_contact = is_in_contact;
    p->is_in_range = is_in_range;
    winrt_obj_init_flat_refs( &p->core, &uwp_ptr_type, (void *)&p->lpVtbl, 1 );
    return p;
}


static inline struct uwp_pointer_routed_args *pra_from_routed( void *iface )
{
    return CONTAINING_RECORD( iface, struct uwp_pointer_routed_args, IRoutedEventArgs_vtbl );
}

static const struct winrt_flat_face_entry pra_faces[] =
{
    { &IID_IPointerRoutedEventArgs_UWP, offsetof( struct uwp_pointer_routed_args, IPointerRoutedEventArgs_vtbl ) },
    { &IID_IRoutedEventArgs_QI_UWP, offsetof( struct uwp_pointer_routed_args, IRoutedEventArgs_vtbl ) },
};
static void WINAPI pra_destroy( struct winrt_obj *obj )
{
    struct uwp_pointer_routed_args *a = CONTAINING_RECORD( obj, struct uwp_pointer_routed_args, core );
    if (a->orig_source) IInspectable_Release( a->orig_source );
    if (a->pointer) uwp_ptr_Release( a->pointer );
    free( a );
}
static const struct winrt_type pra_type =
{
    "Windows.UI.Xaml.Input.PointerRoutedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, pra_destroy,
    uwp_event_args_reject_iids, ARRAY_SIZE( uwp_event_args_reject_iids ),
    pra_faces, ARRAY_SIZE( pra_faces ),
};

static HRESULT WINAPI pra_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_pointer_routed_args *a = CONTAINING_RECORD( iface, struct uwp_pointer_routed_args, IPointerRoutedEventArgs_vtbl );
    return winrt_obj_qi( &a->core, iface, iid, out );
}
static ULONG WINAPI pra_AddRef( void *iface )
{
    struct uwp_pointer_routed_args *a = CONTAINING_RECORD( iface, struct uwp_pointer_routed_args, IPointerRoutedEventArgs_vtbl );
    return winrt_obj_addref( &a->core );
}
ULONG WINAPI pra_Release( void *iface )
{
    struct uwp_pointer_routed_args *a = CONTAINING_RECORD( iface, struct uwp_pointer_routed_args, IPointerRoutedEventArgs_vtbl );
    return winrt_obj_release( &a->core );
}
static HRESULT WINAPI pra_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Input.PointerRoutedEventArgs", 44, name );
}
static HRESULT WINAPI pra_get_Pointer( void *iface, void **value )
{
    struct uwp_pointer_routed_args *a = iface;
    if (!value) return E_POINTER;
    if (!a->pointer)
        a->pointer = uwp_pointer_create_with( a->info.pointer_id, a->info.is_in_contact,
                                              a->info.is_in_window );
    *value = a->pointer;
    if (*value) uwp_ptr_AddRef( *value );
    return S_OK;
}
static HRESULT WINAPI pra_get_KeyModifiers( void *iface, UINT32 *value )
{
    struct uwp_pointer_routed_args *a = iface;
    if (!value) return E_POINTER;
    *value = a->info.key_modifiers;
    return S_OK;
}
static HRESULT WINAPI pra_get_Handled( void *iface, boolean *value )
{
    struct uwp_pointer_routed_args *a = iface;
    if (!value) return E_POINTER;
    *value = a->handled;
    return S_OK;
}
static HRESULT WINAPI pra_put_Handled( void *iface, boolean value )
{
    struct uwp_pointer_routed_args *a = iface;
    a->handled = value;
    return S_OK;
}
static HRESULT WINAPI pra_GetCurrentPoint( void *iface, void *relative_to, IPointerPoint **value )
{
    struct uwp_pointer_routed_args *a = iface;
    float rx = a->info.x, ry = a->info.y;
    struct uwp_element *rel;

    if (!value) return E_POINTER;
    if (relative_to && (rel = uwp_elem_from_any( relative_to )) != NULL && rel->has_bounds)
    {
        rx -= (float)rel->bounds.left;
        ry -= (float)rel->bounds.top;
    }
    *value = xaml_pointer_point_create( &a->info, rx, ry );
    return *value ? S_OK : E_OUTOFMEMORY;
}
static HRESULT WINAPI pra_GetIntermediatePoints( void *iface, void *relative_to, void **value )
{
    if (!value) return E_POINTER;
    *value = NULL;
    return S_OK;
}

static const void *pra_vtbl[] =
{
    pra_QI,
    pra_AddRef,
    pra_Release,
    uwp_sub_GetIids,
    pra_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    pra_get_Pointer,
    pra_get_KeyModifiers,
    pra_get_Handled,
    pra_put_Handled,
    pra_GetCurrentPoint,
    pra_GetIntermediatePoints,
};

static HRESULT WINAPI pra_routed_QI( void *iface, REFIID iid, void **out )
{
    return pra_QI( pra_from_routed( iface ), iid, out );
}
static ULONG WINAPI pra_routed_AddRef( void *iface )
{
    return pra_AddRef( pra_from_routed( iface ) );
}
static ULONG WINAPI pra_routed_Release( void *iface )
{
    return pra_Release( pra_from_routed( iface ) );
}
static HRESULT WINAPI pra_routed_get_OriginalSource( void *iface, IInspectable **value )
{
    struct uwp_pointer_routed_args *a = pra_from_routed( iface );
    if (!value) return E_POINTER;
    *value = a->orig_source;
    if (*value) IInspectable_AddRef( *value );
    return S_OK;
}
static const void *pra_routed_vtbl[] =
{
    pra_routed_QI,
    pra_routed_AddRef,
    pra_routed_Release,
    uwp_sub_GetIids,
    pra_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    pra_routed_get_OriginalSource,
};

struct uwp_pointer_routed_args *uwp_pointer_routed_args_create( const struct xaml_pointer_info *info,
                                                                      IInspectable *orig_source )
{
    struct uwp_pointer_routed_args *a = calloc( 1, sizeof(*a) );
    if (!a) return NULL;
    a->IPointerRoutedEventArgs_vtbl = pra_vtbl;
    a->IRoutedEventArgs_vtbl = pra_routed_vtbl;
    a->ref = 1;
    if (info) a->info = *info;
    a->orig_source = orig_source;
    if (orig_source) IInspectable_AddRef( orig_source );
    winrt_obj_init_flat_refs( &a->core, &pra_type,
                              (void *)&a->IPointerRoutedEventArgs_vtbl, 1 );
    return a;
}

/* Test hook (Phase B3): allocate one of the migrated element event-args
 * objects and return its canonical slot-0 face.  kind 0 = ContainerContent-
 * ChangingEventArgs (owned1=item, owned2=item_container), 1 = RoutedEventArgs
 * (owned1=orig_source), 2 = fixed SizeChangedEventArgs singleton, 3 =
 * TappedRoutedEventArgs (owned1=orig_source), 4 = Pointer, 5 =
 * PointerRoutedEventArgs (owned1=orig_source). */
void * WINAPI uwp_test_event_args( long kind, void *owned1, void *owned2 )
{
    switch (kind)
    {
    case 0:
    {
        struct uwp_ccc_args *a = uwp_ccc_args_create();
        if (!a) return NULL;
        if (owned1)
        {
            a->item = (IInspectable *)owned1;
            IInspectable_AddRef( a->item );
        }
        if (owned2)
        {
            a->item_container = (IInspectable *)owned2;
            IInspectable_AddRef( a->item_container );
        }
        return (void *)&a->vtbl;
    }
    case 1:
    {
        struct uwp_routed_args *a = uwp_routed_args_alloc( (IInspectable *)owned1 );
        if (!a) return NULL;
        return (void *)&a->IInspectable_iface;
    }
    case 2:
        return (void *)&uwp_sc_args_obj;
    case 3:
    {
        struct uwp_tapped_args *a = uwp_tapped_args_create( (IInspectable *)owned1, 12.0f, 34.0f );
        if (!a) return NULL;
        return (void *)&a->ITappedRoutedEventArgs_iface;
    }
    case 4:
    {
        struct uwp_pointer *p = uwp_pointer_create_with( 7, TRUE, FALSE );
        if (!p) return NULL;
        return (void *)p;
    }
    case 5:
    {
        struct xaml_pointer_info info;
        struct uwp_pointer_routed_args *a;
        memset( &info, 0, sizeof(info) );
        info.pointer_id = 9;
        info.key_modifiers = 17;
        info.is_in_contact = TRUE;
        info.is_in_window = TRUE;
        a = uwp_pointer_routed_args_create( &info, (IInspectable *)owned1 );
        if (!a) return NULL;
        return (void *)&a->IPointerRoutedEventArgs_vtbl;
    }
    default:
        return NULL;
    }
}


struct xaml_event_registry *uwp_elem_ptr_registry( struct uwp_element *el, enum xaml_pointer_event_kind kind )
{
    if (!el || !el->events) return NULL;
    switch (kind)
    {
    case XAML_PTR_PRESSED:      return &el->events->ptr_pressed_reg;
    case XAML_PTR_MOVED:        return &el->events->ptr_moved_reg;
    case XAML_PTR_RELEASED:     return &el->events->ptr_released_reg;
    case XAML_PTR_WHEEL:        return &el->events->ptr_wheel_reg;
    case XAML_PTR_ENTERED:      return &el->events->ptr_entered_reg;
    case XAML_PTR_EXITED:       return &el->events->ptr_exited_reg;
    case XAML_PTR_CAPTURE_LOST: return &el->events->ptr_capture_lost_reg;
    }
    return NULL;
}



BOOL uwp_route_pointer_event( HWND hwnd, enum xaml_pointer_event_kind kind, const struct xaml_pointer_info *info,
                              int width, int height, IInspectable *root_content )
{
    static struct uwp_element *last_root = NULL;
    static int last_w = 0, last_h = 0;
    struct uwp_element *root_el = uwp_elem_from_any( root_content );
    struct uwp_element *target = NULL;
    BOOL fired = FALSE;

    if (!info) return FALSE;
    if (!root_el && g_navigated_page_el) root_el = g_navigated_page_el;
    if (!root_el) return FALSE;
    if (root_el->kind == UWP_KIND_FRAME && !uwp_elem_from_any( root_el->content ) && g_navigated_page_el)
        root_el = g_navigated_page_el;

    if (width > 0 && height > 0 &&
        (!root_el->has_bounds || g_layout_dirty || root_el != last_root || width != last_w || height != last_h))
    {
        RECT rc = { 0, 0, width, height };
        g_layout_dirty = FALSE;
        uwp_arrange_element( root_el, rc );
        last_root = root_el;
        last_w = width;
        last_h = height;
    }

    if (kind == XAML_PTR_EXITED)
    {
        if (g_hovered_elem)
        {
            g_hovered_elem->is_hovered = FALSE;
            uwp_fire_element_pointer( g_hovered_elem, XAML_PTR_EXITED, info, FALSE );
            g_hovered_elem = NULL;
        }
        return TRUE;
    }

    if (kind == XAML_PTR_CAPTURE_LOST)
    {
        if (g_captured_elem)
        {
            struct uwp_element *cap = g_captured_elem;
            g_captured_elem = NULL;
            uwp_fire_element_pointer( cap, XAML_PTR_CAPTURE_LOST, info, FALSE );
        }
        return TRUE;
    }

    target = g_captured_elem ? g_captured_elem : uwp_hit_test_element( root_el, (int)info->x, (int)info->y );

    if (!g_captured_elem && target != g_hovered_elem)
    {
        if (g_hovered_elem)
        {
            g_hovered_elem->is_hovered = FALSE;
            uwp_fire_element_pointer( g_hovered_elem, XAML_PTR_EXITED, info, FALSE );
        }
        g_hovered_elem = target;
        if (target)
        {
            target->is_hovered = TRUE;
            uwp_fire_element_pointer( target, XAML_PTR_ENTERED, info, FALSE );
        }
    }

    if (!target) return FALSE;

    if (kind == XAML_PTR_PRESSED)
    {
        g_captured_elem = target;
        TRACE( "pointer: pressed routed to element %p (%s / %s) at (%d,%d)\n",
               target, debugstr_w(target->class_name), debugstr_w(target->name), (int)info->x, (int)info->y );
        fired = uwp_fire_element_pointer( target, XAML_PTR_PRESSED, info, TRUE );
    }
    else if (kind == XAML_PTR_MOVED)
    {
        fired = uwp_fire_element_pointer( target, XAML_PTR_MOVED, info, TRUE );
    }
    else if (kind == XAML_PTR_RELEASED)
    {
        struct uwp_element *nvi = NULL, *cur;
        for (cur = target; cur; cur = cur->parent)
        {
            if (cur->parent &&
                (cur->parent->name_flags & (UWP_NF_MENU_ITEMS_HOST | UWP_NF_FOOTER_MENU_ITEMS_HOST)) &&
                !uwp_is_nav_header( cur ) && !uwp_is_nav_separator( cur ))
            {
                nvi = cur;
                break;
            }
        }
        fired = uwp_fire_element_pointer( target, XAML_PTR_RELEASED, info, TRUE );
        if (nvi)
        {
            uwp_nav_select_item( NULL, nvi );
            fired = TRUE;
        }
        g_captured_elem = NULL;
    }
    else if (kind == XAML_PTR_WHEEL)
    {
        fired = uwp_fire_element_pointer( target, XAML_PTR_WHEEL, info, TRUE );
    }

    return fired || (kind == XAML_PTR_PRESSED);
}

