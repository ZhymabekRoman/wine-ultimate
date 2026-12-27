/* WinRT Windows.UI.Xaml UWP Simple Vectors: UIElementCollection, Row/ColumnDefinitionCollection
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
#include "uwp_private.h"
#include "wine/winrt_tracker_face.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);

/* --- Simple UWP Vector (UIElementCollection / RowDefinitionCollection / ColumnDefinitionCollection) --- */
static const GUID IID_IIterable_PageStackEntry_UWP =
    { 0xdd2278a5, 0x4c14, 0x5967, { 0x8a, 0x41, 0x9a, 0x47, 0xc3, 0xc5, 0xc4, 0xa7 } };
static const GUID IID_IIterator_PageStackEntry_UWP =
    { 0xb89ca96c, 0xded1, 0x53bd, { 0x87, 0x44, 0xca, 0xa8, 0x4e, 0x87, 0xba, 0x87 } };
static const GUID IID_IIterator_IInspectable_UWP =
    { 0x44a94f2d, 0x04f8, 0x5091, { 0xb3, 0x36, 0xbe, 0x78, 0x92, 0xdd, 0x10, 0xbe } };
static const GUID IID_IIterable_UIElement_UWP =
    { 0x1d1f9d60, 0xd53b, 0x57f7, { 0xb1, 0x44, 0x8f, 0x7c, 0x48, 0x78, 0x46, 0xe8 } };
static const GUID IID_IIterator_UIElement_UWP =
    { 0x42614e61, 0xb0aa, 0x5e72, { 0x93, 0x54, 0x27, 0x71, 0xf4, 0x32, 0x90, 0x78 } };
static const GUID IID_IIterable_Block_UWP =
    { 0xf7023b9a, 0xe6d1, 0x5e2d, { 0x8f, 0x41, 0xb2, 0x8c, 0x33, 0x32, 0x3e, 0x04 } };
static const GUID IID_IIterator_Block_UWP =
    { 0x798d518e, 0xa9f8, 0x5fc7, { 0x8c, 0xcc, 0x2a, 0x49, 0x06, 0x9a, 0xba, 0x05 } };
static const GUID IID_IIterable_Inline_UWP =
    { 0x3017abfa, 0xa321, 0x5045, { 0x97, 0x44, 0x60, 0xaf, 0x42, 0xed, 0x71, 0x59 } };
static const GUID IID_IIterator_Inline_UWP =
    { 0x18bb3ba7, 0x67d6, 0x5d0d, { 0x90, 0x97, 0x24, 0xfc, 0x66, 0xbf, 0xb9, 0x01 } };
static const GUID IID_IIterable_RowDef_UWP =
    { 0x11fdab6b, 0x6769, 0x5c78, { 0x93, 0x21, 0x1c, 0x29, 0x30, 0x25, 0x38, 0x7d } };
static const GUID IID_IIterator_RowDef_UWP =
    { 0xd3d9ead4, 0x5e46, 0x54f7, { 0xa5, 0x27, 0x60, 0xde, 0xdd, 0x9f, 0x25, 0xc8 } };
static const GUID IID_IIterable_ColDef_UWP =
    { 0xb629d3fc, 0x513c, 0x5857, { 0x9b, 0xd5, 0xf9, 0xf7, 0x8f, 0xdc, 0xb1, 0xb9 } };
static const GUID IID_IIterator_ColDef_UWP =
    { 0x4159246b, 0x41be, 0x5bc2, { 0xa0, 0x7e, 0x9f, 0x26, 0xf1, 0xb9, 0x28, 0x71 } };
static const GUID IID_IIterable_DO_UWP =
    { 0x42e26ae1, 0xd357, 0x57e8, { 0xbb, 0x48, 0xf7, 0x5c, 0x9f, 0xf6, 0x9d, 0x91 } };
static const GUID IID_IIterable_Popup_UWP =
    { 0x0af05ce9, 0x3b0f, 0x5a6d, { 0xa0, 0x53, 0xd0, 0x1a, 0x1a, 0x55, 0x4f, 0x8c } };
static const GUID IID_IIterator_Popup_UWP =
    { 0x5bcb0970, 0x5472, 0x56e8, { 0xb1, 0x84, 0xd0, 0x1f, 0xb8, 0x1e, 0x40, 0x8a } };
static const GUID IID_IIterable_VisualState_UWP =
    { 0x1fb071a3, 0xa064, 0x5619, { 0xa9, 0x4e, 0x23, 0xc0, 0x1a, 0x4c, 0xbf, 0x3a } };
static const GUID IID_IIterator_VisualState_UWP =
    { 0xf20bd8bc, 0x6dda, 0x5c71, { 0xbd, 0x39, 0xc5, 0x71, 0x37, 0xc5, 0xa4, 0xed } };
static const GUID IID_IIterable_SetterBase_UWP =
    { 0xaafe70cb, 0x90a8, 0x5719, { 0xbd, 0x3e, 0xf0, 0xb0, 0x66, 0xed, 0x16, 0x26 } };
static const GUID IID_IIterator_SetterBase_UWP =
    { 0x3198322e, 0x2527, 0x58d1, { 0x8d, 0x92, 0x9d, 0x22, 0xb9, 0x77, 0xd2, 0x55 } };
static const GUID IID_IIterable_ResourceDictionary_UWP =
    { 0xeaf20635, 0xa462, 0x5397, { 0xbe, 0xe1, 0xf7, 0xa0, 0x95, 0x04, 0x65, 0x3b } };
static const GUID IID_IIterator_ResourceDictionary_UWP =
    { 0x849a2f3a, 0x2e5e, 0x58a8, { 0xb7, 0x6e, 0x73, 0x45, 0x0e, 0xa6, 0x80, 0xc0 } };
static const GUID IID_IIterable_StateTriggerBase_UWP =
    { 0x073325bc, 0x8f0f, 0x56d8, { 0xb5, 0x21, 0x6b, 0xe4, 0x76, 0x44, 0xc5, 0x54 } };
static const GUID IID_IIterator_StateTriggerBase_UWP =
    { 0xd78b9c25, 0x3214, 0x54c6, { 0x84, 0x05, 0x47, 0x93, 0x44, 0x30, 0x92, 0x77 } };
static const GUID IID_IIterable_MenuFlyoutItemBase_UWP =
    { 0xb4dfe3c8, 0xaa44, 0x5f82, { 0xa7, 0xd1, 0x07, 0x6e, 0x67, 0xd4, 0xc8, 0x8a } };
static const GUID IID_IIterable_MenuFlyoutItemBase_WinUI =
    { 0xe7f6d650, 0x84ad, 0x5559, { 0xad, 0x9d, 0x69, 0x2c, 0xec, 0xad, 0xdf, 0x59 } };
static const GUID IID_IIterator_MenuFlyoutItemBase_UWP =
    { 0x6ed3a5ad, 0x3a4c, 0x5f3b, { 0x81, 0x2d, 0xce, 0xeb, 0x46, 0x65, 0x8d, 0x66 } };
static const GUID IID_IIterator_MenuFlyoutItemBase_WinUI_UWP =
    { 0x64dc6e15, 0x7649, 0x563f, { 0x9a, 0xbc, 0x05, 0x3e, 0x01, 0x0b, 0xc9, 0xaf } };
static const GUID IID_IIterator_DO_UWP =
    { 0x9247b89e, 0xd40f, 0x54c3, { 0xa7, 0xfe, 0x14, 0xfe, 0xe9, 0x37, 0x61, 0xc5 } };

/* Phase B5: collection/parameterized objects migrated to winrt_object.h flat
 * slots.  The historical catch-all, <Object> branch, parameterized IID tables
 * and custom GetIids wrappers are preserved verbatim. */

static HRESULT WINAPI uwp_coll_decline_tracker( struct winrt_obj *obj, REFIID iid, void **out )
{
    (void)obj;
    (void)iid;
    if (out) *out = NULL;
    return E_NOINTERFACE;
}

static const GUID *const uwp_vec_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IPropertyValue_g,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
    &IID_IWeakReferenceSource_local,
};

static const struct winrt_flat_face_entry uwp_vec_faces[] =
{
    { NULL, offsetof( struct uwp_vec_view, IInspectable_iface ) },
    { &IID_IIterable_PageStackEntry_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_IInspectable_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_UIElement_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_Block_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_Inline_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IBindableIterable_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_RowDef_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_ColDef_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_DO_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_GradientStop_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_Popup_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_VisualState_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_SetterBase_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_ResourceDictionary_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_StateTriggerBase_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_MenuFlyoutItemBase_UWP, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IIterable_MenuFlyoutItemBase_WinUI, offsetof( struct uwp_vec_view, IIterable_iface ) },
    { &IID_IBindableObservableVector_UWP, offsetof( struct uwp_vec_view, IInspectable_iface ) },
    { &IID_INotifyCollectionChanged_UWP, offsetof( struct uwp_vec_view, IInspectable_iface ) },
    { &IID_IVector_Inline_UWP, offsetof( struct uwp_vec_view, IInspectable_iface ) },
    { &IID_IVector_IInspectable_UWP, offsetof( struct uwp_vec_view, IInspectable_iface ) },
    { &IID_IVectorView_Object_UWP, offsetof( struct uwp_vec_view, IInspectable_iface ) },
    { &IID_IVectorView_IInspectable_WinUI, offsetof( struct uwp_vec_view, IInspectable_iface ) },
    { &IID_IBindableVector_UWP, offsetof( struct uwp_vec_view, IInspectable_iface ) },
};

static void WINAPI uwp_vec_destroy( struct winrt_obj *obj )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( obj, struct uwp_vec_view, core );
    unsigned int i;

    if (v->owner)
    {
        v->core.refs = 1;
        return;
    }
    for (i = 0; i < v->count; i++)
        if (v->items[i]) IInspectable_Release( v->items[i] );
    free( v->items );
    free( v );
}

static const struct winrt_type uwp_vec_type =
{
    "Windows.UI.Xaml.UIElementCollection",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_vec_destroy,
    uwp_vec_reject_iids, ARRAY_SIZE( uwp_vec_reject_iids ),
    uwp_vec_faces, ARRAY_SIZE( uwp_vec_faces ),
};

static BOOL uwp_vec_obj_iid_allowed( REFIID iid )
{
    return IsEqualGUID( iid, &IID_IIterable_IInspectable_UWP ) ||
           IsEqualGUID( iid, &IID_IBindableIterable_UWP ) ||
           IsEqualGUID( iid, &IID_IUnknown ) ||
           IsEqualGUID( iid, &IID_IInspectable ) ||
           IsEqualGUID( iid, &IID_IAgileObject ) ||
           IsEqualGUID( iid, &IID_IVector_IInspectable_UWP ) ||
           IsEqualGUID( iid, &IID_IVectorView_Object_UWP ) ||
           IsEqualGUID( iid, &IID_IVectorView_IInspectable_WinUI ) ||
           IsEqualGUID( iid, &IID_IBindableVector_UWP ) ||
           IsEqualGUID( iid, &IID_IBindableObservableVector_UWP ) ||
           IsEqualGUID( iid, &IID_INotifyCollectionChanged_UWP );
}

static BOOL uwp_vec_is_reject_iid( REFIID iid )
{
    size_t i;
    for (i = 0; i < ARRAY_SIZE( uwp_vec_reject_iids ); i++)
        if (IsEqualGUID( iid, uwp_vec_reject_iids[i] )) return TRUE;
    return FALSE;
}

static HRESULT WINAPI uwp_vec_QI( IInspectable *iface, REFIID iid, void **out )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IInspectable_iface );
    BOOL is_obj_only = (v && v->runtime_class && wcsstr( v->runtime_class, L"<Object>" ) != NULL);
    HRESULT hr;

    if (!out) return E_POINTER;
    *out = NULL;
    if (is_obj_only)
    {
        if (!uwp_vec_obj_iid_allowed( iid )) return E_NOINTERFACE;
    }
    else if (uwp_vec_is_reject_iid( iid ))
        return E_NOINTERFACE;

    hr = winrt_obj_qi( &v->core, iface, iid, out );
    if (hr == E_NOINTERFACE && !is_obj_only)
    {
        *out = iface;
        winrt_obj_addref( &v->core );
        return S_OK;
    }
    return hr;
}
static HRESULT WINAPI uwp_vec_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IInspectable_iface );
    const WCHAR *cls = (v && v->runtime_class) ? v->runtime_class : L"Windows.UI.Xaml.Controls.UIElementCollection";
    return WindowsCreateString( cls, lstrlenW( cls ), name );
}
static ULONG WINAPI uwp_vec_AddRef( IInspectable *iface )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IInspectable_iface );
    return winrt_obj_addref( &v->core );
}
static ULONG WINAPI uwp_vec_Release( IInspectable *iface )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IInspectable_iface );
    return winrt_obj_release( &v->core );
}

void uwp_vec_detach_owner( IInspectable *vec, struct uwp_element *owner )
{
    struct uwp_vec_view *v;
    if (!vec) return;
    v = CONTAINING_RECORD( vec, struct uwp_vec_view, IInspectable_iface );
    if (v->owner == owner) v->owner = NULL;
}
HRESULT WINAPI uwp_vec_GetAt( void *iface, unsigned int idx, void **item )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IInspectable_iface );
    if (!item) return E_POINTER;
    if (idx >= v->count) { *item = NULL; return 0x8000000b; }
    *item = v->items[idx];
    if (*item) IInspectable_AddRef( (IInspectable *)*item );
    return S_OK;
}
HRESULT WINAPI uwp_vec_get_Size( void *iface, unsigned int *sz )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IInspectable_iface );
    if (sz) *sz = v->count;
    return S_OK;
}
static HRESULT WINAPI uwp_vec_GetView( void *iface, void **view )
{
    if (view) { *view = iface; IInspectable_AddRef( (IInspectable *)iface ); }
    return S_OK;
}
static HRESULT WINAPI uwp_vec_IndexOf( void *iface, void *item, unsigned int *idx, boolean *found )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IInspectable_iface );
    unsigned int i;
    struct uwp_element *want = uwp_elem_from_any( item );
    for (i = 0; i < v->count; i++)
    {
        if (v->items[i] == item || (want && uwp_elem_from_any( v->items[i] ) == want))
        {
            if (idx) *idx = i;
            if (found) *found = TRUE;
            return S_OK;
        }
    }
    if (idx) *idx = 0;
    if (found) *found = FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_vec_SetAt( void *iface, unsigned int idx, void *item )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IInspectable_iface );
    if (idx >= v->count) return 0x8000000b;
    if (v->items[idx]) IInspectable_Release( v->items[idx] );
    v->items[idx] = (IInspectable *)item;
    if (item) IInspectable_AddRef( (IInspectable *)item );
    return S_OK;
}
static HRESULT WINAPI uwp_vec_InsertAt( void *iface, unsigned int idx, void *item )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IInspectable_iface );
    struct uwp_element *child_el;
    if (v->owner && uwp_is_items_repeater( v->owner ) && idx == 0)
        idx = v->count;
    if (idx > v->count) return S_OK;
    if (!xaml_vec_grow( (void **)&v->items, &v->cap, (int)v->count + 1, sizeof(*v->items), 16 ))
        return E_OUTOFMEMORY;
    memmove( &v->items[idx + 1], &v->items[idx], (v->count - idx) * sizeof(void *) );
    v->items[idx] = (IInspectable *)item;
    if (item) IInspectable_AddRef( (IInspectable *)item );
    v->count++;
    if ((child_el = uwp_elem_from_any( item )) != NULL && v->owner)
    {
        v->owner->in_visual_tree = TRUE;
        child_el->in_visual_tree = TRUE;
        if (child_el->kind == UWP_KIND_ACCELERATOR || uwp_is_accelerator( child_el ))
        {
            child_el->accel_target = v->owner;
            uwp_accel_register( child_el, v->owner, child_el->accel_key, child_el->accel_mods, child_el->accel_enabled );
        }
        else
        {
            child_el->parent = v->owner;
            if (child_el->outer && !child_el->delegating && !child_el->outer_pinned)
            {
                child_el->outer_pinned = TRUE;
                IInspectable_AddRef( child_el->outer );
            }
            if (!child_el->data_context)
            {
                struct uwp_element *dp_anc;
                for (dp_anc = v->owner; dp_anc; dp_anc = dp_anc->parent)
                    if (dp_anc->data_context) { uwp_propagate_data_context( child_el, dp_anc->data_context ); break; }
            }
            if (!child_el->loaded_fired)
            {
                BOOL tree_loaded = FALSE;
                struct uwp_element *p;
                for (p = v->owner; p; p = p->parent)
                    if (p->loaded_fired) { tree_loaded = TRUE; break; }
                if (tree_loaded)
                    uwp_fire_loaded_tree( child_el );
            }
        }
    }
    if (v->owner)
    {
        struct uwp_element *p;
        int hop;
        for (p = v->owner, hop = 0; p && hop < 4; p = p->parent, hop++)
        {
            p->last_sc_w = 0.0f;
            p->last_sc_h = 0.0f;
        }
    }
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}
HRESULT WINAPI uwp_vec_RemoveAt( void *iface, unsigned int idx )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IInspectable_iface );
    if (idx >= v->count) return S_OK;
    if (v->items[idx])
    {
        struct uwp_element *ch = uwp_elem_from_any( v->items[idx] );
        if (ch && v->owner && ch->parent == v->owner) ch->parent = NULL;
        IInspectable_Release( v->items[idx] );
    }
    memmove( &v->items[idx], &v->items[idx + 1], (v->count - idx - 1) * sizeof(void *) );
    v->count--;
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}
HRESULT WINAPI uwp_vec_Append( void *iface, void *item )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IInspectable_iface );
    return uwp_vec_InsertAt( iface, v->count, item );
}
static HRESULT WINAPI uwp_vec_RemoveAtEnd( void *iface )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IInspectable_iface );
    if (v->count > 0) return uwp_vec_RemoveAt( iface, v->count - 1 );
    return S_OK;
}
HRESULT WINAPI uwp_vec_Clear( void *iface )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IInspectable_iface );
    unsigned int i;
    for (i = 0; i < v->count; i++)
    {
        if (v->items[i])
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[i] );
            if (ch && v->owner && ch->parent == v->owner) ch->parent = NULL;
            IInspectable_Release( v->items[i] );
        }
    }
    v->count = 0;
    g_layout_dirty = TRUE;
    uwp_invalidate_window();
    return S_OK;
}

static const void *uwp_vec_vtbl[32] =
{
    uwp_vec_QI,
    uwp_vec_AddRef,
    uwp_vec_Release,
    uwp_sub_GetIids,
    uwp_vec_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    uwp_vec_GetAt,
    uwp_vec_get_Size,
    uwp_vec_GetView,
    uwp_vec_IndexOf,
    uwp_vec_SetAt,
    uwp_vec_InsertAt,
    uwp_vec_RemoveAt,
    uwp_vec_Append,
    uwp_vec_RemoveAtEnd,
    uwp_vec_Clear,
    uwp_generic_noop,
    uwp_generic_noop,
};

struct uwp_vec_iter
{
    IInspectable IIterator_iface;
    LONG ref;
    struct uwp_vec_view *vec;
    unsigned int idx;
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry uwp_viter_faces[] =
{
    { NULL, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_PageStackEntry_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_IInspectable_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterable_UIElement_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_UIElement_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_Block_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_Inline_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_RowDef_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_ColDef_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_GradientStop_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_Popup_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_VisualState_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_SetterBase_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_ResourceDictionary_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_StateTriggerBase_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_MenuFlyoutItemBase_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
    { &IID_IIterator_MenuFlyoutItemBase_WinUI_UWP, offsetof( struct uwp_vec_iter, IIterator_iface ) },
};

static void WINAPI uwp_viter_destroy( struct winrt_obj *obj )
{
    struct uwp_vec_iter *it = CONTAINING_RECORD( obj, struct uwp_vec_iter, core );
    if (it->vec) IInspectable_Release( &it->vec->IInspectable_iface );
    free( it );
}

static const struct winrt_type uwp_viter_type =
{
    "Windows.Foundation.Collections.IIterator",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_viter_destroy,
    NULL, 0,
    uwp_viter_faces, ARRAY_SIZE( uwp_viter_faces ),
};

static HRESULT WINAPI uwp_viter_QI( IInspectable *iface, REFIID iid, void **out )
{
    struct uwp_vec_iter *it = CONTAINING_RECORD( iface, struct uwp_vec_iter, IIterator_iface );
    BOOL is_obj_only = (it->vec && it->vec->runtime_class && wcsstr( it->vec->runtime_class, L"<Object>" ) != NULL);

    if (!out) return E_POINTER;
    *out = NULL;
    if (is_obj_only)
    {
        if (!(IsEqualGUID( iid, &IID_IUnknown ) ||
              IsEqualGUID( iid, &IID_IInspectable ) ||
              IsEqualGUID( iid, &IID_IAgileObject ) ||
              IsEqualGUID( iid, &IID_IIterator_IInspectable_UWP )))
            return E_NOINTERFACE;
    }
    return winrt_obj_qi( &it->core, iface, iid, out );
}
static ULONG WINAPI uwp_viter_AddRef( IInspectable *iface )
{
    struct uwp_vec_iter *it = CONTAINING_RECORD( iface, struct uwp_vec_iter, IIterator_iface );
    return winrt_obj_addref( &it->core );
}
static ULONG WINAPI uwp_viter_Release( IInspectable *iface )
{
    struct uwp_vec_iter *it = CONTAINING_RECORD( iface, struct uwp_vec_iter, IIterator_iface );
    return winrt_obj_release( &it->core );
}
static HRESULT WINAPI uwp_viter_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.Foundation.Collections.IIterator";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}
static HRESULT WINAPI uwp_viter_get_Current( IInspectable *iface, IInspectable **out )
{
    struct uwp_vec_iter *it = CONTAINING_RECORD( iface, struct uwp_vec_iter, IIterator_iface );
    if (!out) return E_POINTER;
    if (!it->vec || it->idx >= it->vec->count) { *out = NULL; return E_BOUNDS; }
    *out = it->vec->items[it->idx];
    if (*out) IInspectable_AddRef( *out );
    return S_OK;
}
static HRESULT WINAPI uwp_viter_get_HasCurrent( IInspectable *iface, boolean *out )
{
    struct uwp_vec_iter *it = CONTAINING_RECORD( iface, struct uwp_vec_iter, IIterator_iface );
    if (!out) return E_POINTER;
    *out = (it->vec && it->idx < it->vec->count) ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_viter_MoveNext( IInspectable *iface, boolean *out )
{
    struct uwp_vec_iter *it = CONTAINING_RECORD( iface, struct uwp_vec_iter, IIterator_iface );
    if (it->vec && it->idx < it->vec->count) it->idx++;
    if (out) *out = (it->vec && it->idx < it->vec->count) ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_viter_GetMany( IInspectable *iface, UINT32 cap, IInspectable **items, UINT32 *actual )
{
    struct uwp_vec_iter *it = CONTAINING_RECORD( iface, struct uwp_vec_iter, IIterator_iface );
    UINT32 n = 0;
    if (actual) *actual = 0;
    if (!it->vec || !items) return S_OK;
    while (n < cap && it->idx < it->vec->count)
    {
        items[n] = it->vec->items[it->idx++];
        if (items[n]) IInspectable_AddRef( items[n] );
        n++;
    }
    if (actual) *actual = n;
    return S_OK;
}
static const void *uwp_viter_vtbl[] =
{
    uwp_viter_QI, uwp_viter_AddRef, uwp_viter_Release,
    uwp_sub_GetIids, uwp_viter_GetRuntimeClassName, uwp_sub_GetTrustLevel,
    uwp_viter_get_Current, uwp_viter_get_HasCurrent, uwp_viter_MoveNext, uwp_viter_GetMany,
};

static HRESULT WINAPI uwp_vec_iter_QI( IInspectable *iface, REFIID iid, void **out )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IIterable_iface );
    return uwp_vec_QI( &v->IInspectable_iface, iid, out );
}
static ULONG WINAPI uwp_vec_iter_AddRef( IInspectable *iface )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IIterable_iface );
    return uwp_vec_AddRef( &v->IInspectable_iface );
}
static ULONG WINAPI uwp_vec_iter_Release( IInspectable *iface )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IIterable_iface );
    return uwp_vec_Release( &v->IInspectable_iface );
}
static HRESULT WINAPI uwp_vec_iter_First( IInspectable *iface, IInspectable **out )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IIterable_iface );
    struct uwp_vec_iter *it;
    if (!out) return E_POINTER;
    it = calloc( 1, sizeof(*it) );
    if (!it) return E_OUTOFMEMORY;
    it->IIterator_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_viter_vtbl;
    winrt_obj_init_flat_refs( &it->core, &uwp_viter_type, &it->IIterator_iface, 1 );
    it->core.tracker_face = uwp_coll_decline_tracker;
    it->ref = 1;
    it->vec = v;
    IInspectable_AddRef( &v->IInspectable_iface );
    *out = &it->IIterator_iface;
    return S_OK;
}
static HRESULT WINAPI uwp_vec_iter_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    struct uwp_vec_view *v = CONTAINING_RECORD( iface, struct uwp_vec_view, IIterable_iface );
    return uwp_vec_GetRuntimeClassName( &v->IInspectable_iface, name );
}
static const void *uwp_vec_iterable_vtbl[] =
{
    uwp_vec_iter_QI, uwp_vec_iter_AddRef, uwp_vec_iter_Release,
    uwp_sub_GetIids, uwp_vec_iter_GetRuntimeClassName, uwp_sub_GetTrustLevel,
    uwp_vec_iter_First,
};

HRESULT uwp_vec_create( struct uwp_element *owner, IInspectable **out )
{
    struct uwp_vec_view *v = calloc( 1, sizeof(*v) );
    if (!v) return E_OUTOFMEMORY;
    v->IInspectable_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_vec_vtbl;
    v->IIterable_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_vec_iterable_vtbl;
    winrt_obj_init_flat_refs( &v->core, &uwp_vec_type, &v->IInspectable_iface, 1 );
    v->core.tracker_face = uwp_coll_decline_tracker;
    v->ref = 1;
    v->owner = owner;
    *out = &v->IInspectable_iface;
    return S_OK;
}

struct uwp_vec_changed_args
{
    IInspectable IVectorChangedEventArgs_iface;
    LONG ref;
    int change;
    unsigned int index;
    struct winrt_obj core;
};
static const GUID IID_IVectorChangedEventArgs_UWP =
    { 0x575933df, 0x34fe, 0x4480, { 0xaf, 0x15, 0x07, 0x69, 0x1f, 0x3d, 0x5d, 0x9b } };
static const void *uwp_vca_vtbl[8];
static const struct winrt_flat_face_entry uwp_vca_faces[] =
{
    { &IID_IVectorChangedEventArgs_UWP, offsetof( struct uwp_vec_changed_args, IVectorChangedEventArgs_iface ) },
};
static void WINAPI uwp_vca_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct uwp_vec_changed_args, core ) );
}
static const struct winrt_type uwp_vca_type =
{
    "Windows.Foundation.Collections.VectorChangedEventArgs",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_vca_destroy,
    NULL, 0,
    uwp_vca_faces, ARRAY_SIZE( uwp_vca_faces ),
};
static struct uwp_vec_changed_args *uwp_vec_changed_args_create( int change, unsigned int index )
{
    struct uwp_vec_changed_args *a = calloc( 1, sizeof(*a) );
    if (!a) return NULL;
    a->IVectorChangedEventArgs_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_vca_vtbl;
    winrt_obj_init_flat_refs( &a->core, &uwp_vca_type, &a->IVectorChangedEventArgs_iface, 1 );
    a->core.tracker_face = uwp_coll_decline_tracker;
    a->ref = 1;
    a->change = change;
    a->index = index;
    return a;
}
static HRESULT WINAPI uwp_vca_QI( IInspectable *iface, REFIID iid, void **out )
{
    struct uwp_vec_changed_args *a = CONTAINING_RECORD( iface, struct uwp_vec_changed_args, IVectorChangedEventArgs_iface );
    return winrt_obj_qi( &a->core, iface, iid, out );
}
static ULONG WINAPI uwp_vca_AddRef( IInspectable *iface )
{
    struct uwp_vec_changed_args *a = CONTAINING_RECORD( iface, struct uwp_vec_changed_args, IVectorChangedEventArgs_iface );
    return winrt_obj_addref( &a->core );
}
static ULONG WINAPI uwp_vca_Release( IInspectable *iface )
{
    struct uwp_vec_changed_args *a = CONTAINING_RECORD( iface, struct uwp_vec_changed_args, IVectorChangedEventArgs_iface );
    return winrt_obj_release( &a->core );
}
static HRESULT WINAPI uwp_vca_GetIids( IInspectable *iface, ULONG *cnt, IID **iids )
{
    if (cnt) *cnt = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_vca_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.VectorChangedEventArgs", 53, name );
}
static HRESULT WINAPI uwp_vca_GetTrustLevel( IInspectable *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI uwp_vca_get_CollectionChange( void *iface, int *out )
{
    struct uwp_vec_changed_args *a = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_vec_changed_args, IVectorChangedEventArgs_iface );
    if (out) *out = a->change;
    return S_OK;
}
static HRESULT WINAPI uwp_vca_get_Index( void *iface, unsigned int *out )
{
    struct uwp_vec_changed_args *a = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_vec_changed_args, IVectorChangedEventArgs_iface );
    if (out) *out = a->index;
    return S_OK;
}
static const void *uwp_vca_vtbl[] =
{
    uwp_vca_QI,
    uwp_vca_AddRef,
    uwp_vca_Release,
    uwp_vca_GetIids,
    uwp_vca_GetRuntimeClassName,
    uwp_vca_GetTrustLevel,
    uwp_vca_get_CollectionChange,
    uwp_vca_get_Index,
};

static void uwp_el_fire_vector_changed( struct uwp_element *impl, int change, unsigned int idx )
{
    void **handlers = NULL;
    unsigned int cnt, i;
    struct uwp_vec_changed_args *args;
    IInspectable *sender;
    if (!impl || !impl->events) return;
    cnt = xaml_event_registry_snapshot_alloc( &impl->events->obsvec_changed_reg, &handlers );
    if (!cnt) return;
    args = uwp_vec_changed_args_create( change, idx );
    if (!args)
    {
        for (i = 0; i < cnt; i++) IUnknown_Release( (IUnknown *)handlers[i] );
        free( handlers );
        return;
    }
    sender = impl->outer ? impl->outer : &impl->IObservableVector_iface;
    TRACE( "uwp_el_fire_vector_changed on %s change=%d idx=%u handlers=%u\n",
           debugstr_w(impl->class_name), change, idx, cnt );
    for (i = 0; i < cnt; i++)
    {
        struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[i];
        __TRY
        {
            h->lpVtbl->Invoke( h, sender, &args->IVectorChangedEventArgs_iface );
        }
        __EXCEPT_ALL
        {
            WARN( "uwp_el_fire_vector_changed handler[%u] threw exception\n", i );
        }
        __ENDTRY;
        IUnknown_Release( (IUnknown *)h );
    }
    free( handlers );
    IInspectable_Release( &args->IVectorChangedEventArgs_iface );
}

static HRESULT WINAPI uwp_el_obsvec_add( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    TRACE( "uwp_el_obsvec_add on %s handler=%p\n", debugstr_w(impl->class_name), handler );
    return xaml_event_registry_add( &ev->obsvec_changed_reg, handler, tok );
}
static HRESULT WINAPI uwp_el_obsvec_rem( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->obsvec_changed_reg, tok );
}
const void *uwp_el_obsvec_vtbl[16] =
{
    uwp_sub_QueryInterface,
    uwp_sub_AddRef,
    uwp_sub_Release,
    uwp_sub_GetIids,
    uwp_sub_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    uwp_el_obsvec_add,
    uwp_el_obsvec_rem,
    [8 ... 15] = uwp_generic_noop,
};

static struct uwp_vec_view *uwp_el_ensure_vec( void *iface )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return NULL;
    if (!impl->children_coll) uwp_vec_create( impl, &impl->children_coll );
    return impl->children_coll ? CONTAINING_RECORD( impl->children_coll, struct uwp_vec_view, IInspectable_iface ) : NULL;
}
static HRESULT WINAPI uwp_el_vec_GetAt( void *iface, unsigned int idx, void **item )
{
    struct uwp_vec_view *v = uwp_el_ensure_vec( iface );
    if (!v) { if (item) *item = NULL; return E_FAIL; }
    return uwp_vec_GetAt( &v->IInspectable_iface, idx, item );
}
static HRESULT WINAPI uwp_el_vec_get_Size( void *iface, unsigned int *sz )
{
    struct uwp_vec_view *v = uwp_el_ensure_vec( iface );
    if (sz) *sz = v ? v->count : 0;
    return S_OK;
}
static HRESULT WINAPI uwp_el_vec_GetView( void *iface, void **view )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!view) return E_POINTER;
    if (!impl) { *view = NULL; return E_FAIL; }
    *view = &impl->IVectorView_iface;
    IInspectable_AddRef( (IInspectable *)*view );
    return S_OK;
}
static HRESULT WINAPI uwp_el_vec_IndexOf( void *iface, void *item, unsigned int *idx, boolean *found )
{
    struct uwp_vec_view *v = uwp_el_ensure_vec( iface );
    if (!v) { if (idx) *idx = 0; if (found) *found = FALSE; return S_OK; }
    return uwp_vec_IndexOf( &v->IInspectable_iface, item, idx, found );
}
static HRESULT WINAPI uwp_el_vec_SetAt( void *iface, unsigned int idx, void *item )
{
    struct uwp_vec_view *v = uwp_el_ensure_vec( iface );
    HRESULT hr = v ? uwp_vec_SetAt( &v->IInspectable_iface, idx, item ) : S_OK;
    if (SUCCEEDED(hr) && v && v->owner) uwp_el_fire_vector_changed( v->owner, 3 /* ItemChanged */, idx );
    return hr;
}
static HRESULT WINAPI uwp_el_vec_InsertAt( void *iface, unsigned int idx, void *item )
{
    struct uwp_vec_view *v = uwp_el_ensure_vec( iface );
    HRESULT hr = v ? uwp_vec_InsertAt( &v->IInspectable_iface, idx, item ) : S_OK;
    if (SUCCEEDED(hr) && v && v->owner) uwp_el_fire_vector_changed( v->owner, 1 /* ItemInserted */, idx );
    return hr;
}
static HRESULT WINAPI uwp_el_vec_RemoveAt( void *iface, unsigned int idx )
{
    struct uwp_vec_view *v = uwp_el_ensure_vec( iface );
    HRESULT hr = v ? uwp_vec_RemoveAt( &v->IInspectable_iface, idx ) : S_OK;
    if (SUCCEEDED(hr) && v && v->owner) uwp_el_fire_vector_changed( v->owner, 2 /* ItemRemoved */, idx );
    return hr;
}
static HRESULT WINAPI uwp_el_vec_Append( void *iface, void *item )
{
    struct uwp_vec_view *v = uwp_el_ensure_vec( iface );
    unsigned int idx = v ? v->count : 0;
    HRESULT hr = v ? uwp_vec_Append( &v->IInspectable_iface, item ) : S_OK;
    if (SUCCEEDED(hr) && v && v->owner) uwp_el_fire_vector_changed( v->owner, 1 /* ItemInserted */, idx );
    return hr;
}
static HRESULT WINAPI uwp_el_vec_RemoveAtEnd( void *iface )
{
    struct uwp_vec_view *v = uwp_el_ensure_vec( iface );
    unsigned int idx = (v && v->count > 0) ? v->count - 1 : 0;
    HRESULT hr = v ? uwp_vec_RemoveAtEnd( &v->IInspectable_iface ) : S_OK;
    if (SUCCEEDED(hr) && v && v->owner) uwp_el_fire_vector_changed( v->owner, 2 /* ItemRemoved */, idx );
    return hr;
}
static HRESULT WINAPI uwp_el_vec_Clear( void *iface )
{
    struct uwp_vec_view *v = uwp_el_ensure_vec( iface );
    HRESULT hr = v ? uwp_vec_Clear( &v->IInspectable_iface ) : S_OK;
    if (SUCCEEDED(hr) && v && v->owner) uwp_el_fire_vector_changed( v->owner, 0 /* Reset */, 0 );
    return hr;
}
static HRESULT WINAPI uwp_el_vec_GetMany( void *iface, unsigned int start, unsigned int cap, void **items, unsigned int *actual )
{
    struct uwp_vec_view *v = uwp_el_ensure_vec( iface );
    unsigned int i = 0;
    if (v && start < v->count)
    {
        for (i = 0; i < cap && start + i < v->count; i++)
        {
            items[i] = v->items[start + i];
            if (items[i]) IInspectable_AddRef( (IInspectable *)items[i] );
        }
    }
    if (actual) *actual = i;
    return S_OK;
}
static HRESULT WINAPI uwp_el_vec_ReplaceAll( void *iface, unsigned int cnt, void **items )
{
    struct uwp_vec_view *v = uwp_el_ensure_vec( iface );
    unsigned int i;
    if (!v) return S_OK;
    uwp_vec_Clear( &v->IInspectable_iface );
    for (i = 0; i < cnt; i++)
        uwp_vec_Append( &v->IInspectable_iface, items[i] );
    return S_OK;
}
const void *uwp_el_vec_vtbl[24] =
{
    uwp_sub_QueryInterface,
    uwp_sub_AddRef,
    uwp_sub_Release,
    uwp_sub_GetIids,
    uwp_sub_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    uwp_el_vec_GetAt,
    uwp_el_vec_get_Size,
    uwp_el_vec_GetView,
    uwp_el_vec_IndexOf,
    uwp_el_vec_SetAt,
    uwp_el_vec_InsertAt,
    uwp_el_vec_RemoveAt,
    uwp_el_vec_Append,
    uwp_el_vec_RemoveAtEnd,
    uwp_el_vec_Clear,
    uwp_el_vec_GetMany,
    uwp_el_vec_ReplaceAll,
    [18 ... 23] = uwp_generic_noop,
};
const void *uwp_el_vecview_vtbl[16] =
{
    uwp_sub_QueryInterface,
    uwp_sub_AddRef,
    uwp_sub_Release,
    uwp_sub_GetIids,
    uwp_sub_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    uwp_el_vec_GetAt,
    uwp_el_vec_get_Size,
    uwp_el_vec_IndexOf,
    uwp_el_vec_GetMany,
    [10 ... 15] = uwp_generic_noop,
};
struct uwp_el_iter
{
    const void *vtbl;
    LONG ref;
    struct uwp_vec_view *v;
    unsigned int idx;
    struct winrt_obj core;
};
static const struct winrt_flat_face_entry uwp_el_iter_faces[] =
{
    { NULL, offsetof( struct uwp_el_iter, vtbl ) },
    { &IID_IIterator_DO_UWP, offsetof( struct uwp_el_iter, vtbl ) },
    { &IID_IIterator_GradientStop_UWP, offsetof( struct uwp_el_iter, vtbl ) },
    { &IID_IIterator_IInspectable_UWP, offsetof( struct uwp_el_iter, vtbl ) },
    { &IID_IIterator_UIElement_UWP, offsetof( struct uwp_el_iter, vtbl ) },
    { &IID_IIterator_MenuFlyoutItemBase_WinUI_UWP, offsetof( struct uwp_el_iter, vtbl ) },
};
static void WINAPI uwp_el_iter_destroy( struct winrt_obj *obj )
{
    struct uwp_el_iter *it = CONTAINING_RECORD( obj, struct uwp_el_iter, core );
    if (it->v) IInspectable_Release( &it->v->IInspectable_iface );
    free( it );
}
static const struct winrt_type uwp_el_iter_type =
{
    "Windows.Foundation.Collections.IIterator`1<Windows.UI.Xaml.DependencyObject>",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, uwp_el_iter_destroy,
    NULL, 0,
    uwp_el_iter_faces, ARRAY_SIZE( uwp_el_iter_faces ),
};
static HRESULT WINAPI uwp_el_iter_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_el_iter *it = CONTAINING_RECORD( iface, struct uwp_el_iter, vtbl );
    return winrt_obj_qi( &it->core, iface, iid, out );
}
static HRESULT WINAPI uwp_el_iter_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR cls[] = L"Windows.Foundation.Collections.IIterator`1<Windows.UI.Xaml.DependencyObject>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, name );
}
static ULONG WINAPI uwp_el_iter_AddRef( void *iface ) { return winrt_obj_addref( &((struct uwp_el_iter *)iface)->core ); }
static ULONG WINAPI uwp_el_iter_Release( void *iface )
{
    struct uwp_el_iter *it = iface;
    return winrt_obj_release( &it->core );
}
static HRESULT WINAPI uwp_el_iter_get_Current( void *iface, void **out )
{
    struct uwp_el_iter *it = iface;
    if (!out) return E_POINTER;
    if (!it->v || it->idx >= it->v->count) { *out = NULL; return 0x8000000b; }
    *out = it->v->items[it->idx];
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static HRESULT WINAPI uwp_el_iter_get_HasCurrent( void *iface, boolean *has )
{
    struct uwp_el_iter *it = iface;
    if (has) *has = (it->v && it->idx < it->v->count) ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_el_iter_MoveNext( void *iface, boolean *has )
{
    struct uwp_el_iter *it = iface;
    if (it->v && it->idx < it->v->count) it->idx++;
    if (has) *has = (it->v && it->idx < it->v->count) ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_el_iter_GetMany( void *iface, unsigned int cap, void **items, unsigned int *actual )
{
    struct uwp_el_iter *it = iface;
    unsigned int i = 0;
    if (it->v)
    {
        while (i < cap && it->idx < it->v->count)
        {
            items[i] = it->v->items[it->idx++];
            if (items[i]) IInspectable_AddRef( (IInspectable *)items[i] );
            i++;
        }
    }
    if (actual) *actual = i;
    return S_OK;
}
static const void *uwp_el_iter_vtbl[16] =
{
    uwp_el_iter_QI,
    uwp_el_iter_AddRef,
    uwp_el_iter_Release,
    uwp_sub_GetIids,
    uwp_el_iter_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    uwp_el_iter_get_Current,
    uwp_el_iter_get_HasCurrent,
    uwp_el_iter_MoveNext,
    uwp_el_iter_GetMany,
    [10 ... 15] = uwp_generic_noop,
};
static HRESULT WINAPI uwp_el_iterable_First( void *iface, void **out )
{
    struct uwp_vec_view *v = uwp_el_ensure_vec( iface );
    struct uwp_el_iter *it;
    if (!out) return E_POINTER;
    it = calloc( 1, sizeof(*it) );
    if (!it) return E_OUTOFMEMORY;
    it->vtbl = uwp_el_iter_vtbl;
    winrt_obj_init_flat_refs( &it->core, &uwp_el_iter_type, &it->vtbl, 1 );
    it->core.tracker_face = uwp_coll_decline_tracker;
    it->ref = 1;
    it->v = v;
    if (v) IInspectable_AddRef( &v->IInspectable_iface );
    *out = it;
    return S_OK;
}
const void *uwp_el_iterable_vtbl[16] =
{
    uwp_sub_QueryInterface,
    uwp_sub_AddRef,
    uwp_sub_Release,
    uwp_sub_GetIids,
    uwp_sub_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    uwp_el_iterable_First,
    [7 ... 15] = uwp_generic_noop,
};

unsigned int uwp_winrt_vec_snapshot( IInspectable *coll, IInspectable **out_items, unsigned int max_items )
{
    static const GUID *const vec_iids[] =
    {
        &IID_IVector_IInspectable_UWP,
        &IID_IVectorView_IInspectable_WinUI,
        &IID_IBindableVector_UWP,
        &IID_IVectorView_Object_UWP,
    };
    static const GUID *const iter_iids[] =
    {
        &IID_IIterable_IInspectable_UWP,
        &IID_IBindableIterable_UWP,
    };
    unsigned int count = 0, qi;
    void *vec = NULL;

    if (!coll || !out_items || !max_items) return 0;

    if (coll->lpVtbl == (const IInspectableVtbl *)uwp_vec_vtbl ||
        coll->lpVtbl == (const IInspectableVtbl *)uwp_vec_iterable_vtbl)
    {
        struct uwp_vec_view *v = (coll->lpVtbl == (const IInspectableVtbl *)uwp_vec_vtbl)
            ? CONTAINING_RECORD( coll, struct uwp_vec_view, IInspectable_iface )
            : CONTAINING_RECORD( coll, struct uwp_vec_view, IIterable_iface );
        unsigned int i;
        for (i = 0; i < v->count && count < max_items; i++)
        {
            if (v->items[i])
            {
                out_items[count] = v->items[i];
                IInspectable_AddRef( out_items[count] );
                count++;
            }
        }
        return count;
    }

    for (qi = 0; qi < ARRAY_SIZE(vec_iids); qi++)
    {
        if (SUCCEEDED(IInspectable_QueryInterface( coll, vec_iids[qi], &vec )) && vec)
            break;
        vec = NULL;
    }
    if (vec)
    {
        const struct abi_winrt_vector *avec = (const struct abi_winrt_vector *)vec;
        unsigned int sz = 0, i;
        if (avec->lpVtbl->get_Size && avec->lpVtbl->GetAt && SUCCEEDED(avec->lpVtbl->get_Size( vec, &sz )))
        {
            for (i = 0; i < sz && count < max_items; i++)
            {
                void *it = NULL;
                if (SUCCEEDED(avec->lpVtbl->GetAt( vec, i, &it )) && it)
                    out_items[count++] = (IInspectable *)it;
            }
        }
        IUnknown_Release( (IUnknown *)vec );
        return count;
    }

    for (qi = 0; qi < ARRAY_SIZE(iter_iids); qi++)
    {
        if (SUCCEEDED(IInspectable_QueryInterface( coll, iter_iids[qi], &vec )) && vec)
            break;
        vec = NULL;
    }
    if (vec)
    {
        const struct abi_winrt_iterable *ait = (const struct abi_winrt_iterable *)vec;
        void *iter = NULL;
        if (ait->lpVtbl->First && SUCCEEDED(ait->lpVtbl->First( vec, &iter )) && iter)
        {
            const struct abi_winrt_iterator *aiv = (const struct abi_winrt_iterator *)iter;
            boolean has = FALSE;
            if (aiv->lpVtbl->get_HasCurrent && SUCCEEDED(aiv->lpVtbl->get_HasCurrent( iter, &has )) && has)
            {
                while (has && count < max_items)
                {
                    void *it = NULL;
                    if (aiv->lpVtbl->get_Current && SUCCEEDED(aiv->lpVtbl->get_Current( iter, &it )) && it)
                        out_items[count++] = (IInspectable *)it;
                    has = FALSE;
                    if (!aiv->lpVtbl->MoveNext || FAILED(aiv->lpVtbl->MoveNext( iter, &has )) || !has) break;
                }
            }
            IUnknown_Release( (IUnknown *)iter );
        }
        IUnknown_Release( (IUnknown *)vec );
    }
    return count;
}

unsigned int uwp_winrt_vec_count( IInspectable *coll )
{
    static const GUID *const vec_iids[] =
    {
        &IID_IVectorView_Object_UWP,
        &IID_IVector_IInspectable_UWP,
        &IID_IVectorView_IInspectable_WinUI,
        &IID_IBindableVector_UWP,
    };
    unsigned int sz = 0, qi;
    void *vec = NULL;

    if (!coll) return 0;

    if (coll->lpVtbl == (const IInspectableVtbl *)uwp_vec_vtbl ||
        coll->lpVtbl == (const IInspectableVtbl *)uwp_vec_iterable_vtbl)
    {
        struct uwp_vec_view *v = (coll->lpVtbl == (const IInspectableVtbl *)uwp_vec_vtbl)
            ? CONTAINING_RECORD( coll, struct uwp_vec_view, IInspectable_iface )
            : CONTAINING_RECORD( coll, struct uwp_vec_view, IIterable_iface );
        return v->count;
    }

    for (qi = 0; qi < ARRAY_SIZE(vec_iids); qi++)
    {
        if (SUCCEEDED(IInspectable_QueryInterface( coll, vec_iids[qi], &vec )) && vec)
            break;
        vec = NULL;
    }
    if (vec)
    {
        const struct abi_winrt_vector *avec = (const struct abi_winrt_vector *)vec;
        if (avec->lpVtbl->get_Size && FAILED(avec->lpVtbl->get_Size( vec, &sz ))) sz = 0;
        IUnknown_Release( (IUnknown *)vec );
        return sz;
    }

    return 0;
}

/* Test hook (Phase B5): allocate migrated UWP collection objects and return
 * the canonical slot-0 face.  kind 0 = generic vector (runtime class NULL),
 * 1 = <Object> parameterized vector, 2 = named generic vector, 3 = vector
 * changed args (change=arg1, index=arg2), 4 = owner-backed vector (arg1
 * non-zero owner marker), 5 = standalone element iterator. */
void * WINAPI uwp_test_collection_objects( long kind, long arg1, long arg2 )
{
    IInspectable *ivec = NULL;
    struct uwp_vec_view *v;

    switch (kind)
    {
    case 0:
    case 1:
    case 2:
    case 4:
        if (FAILED( uwp_vec_create( NULL, &ivec )) || !ivec) return NULL;
        v = CONTAINING_RECORD( ivec, struct uwp_vec_view, IInspectable_iface );
        if (kind == 1)
            v->runtime_class = L"Windows.Foundation.Collections.IVector`1<Object>";
        else if (kind == 2)
            v->runtime_class = L"Windows.UI.Xaml.Controls.RowDefinitionCollection";
        else if (kind == 4)
            v->owner = (struct uwp_element *)(ULONG_PTR)(arg1 ? arg1 : 1);
        return (void *)ivec;
    case 3:
    {
        struct uwp_vec_changed_args *a = uwp_vec_changed_args_create( (int)arg1, (unsigned int)arg2 );
        return a ? (void *)&a->IVectorChangedEventArgs_iface : NULL;
    }
    case 5:
    {
        struct uwp_el_iter *it;
        if (FAILED( uwp_vec_create( NULL, &ivec )) || !ivec) return NULL;
        v = CONTAINING_RECORD( ivec, struct uwp_vec_view, IInspectable_iface );
        it = calloc( 1, sizeof(*it) );
        if (!it) { IInspectable_Release( ivec ); return NULL; }
        it->vtbl = uwp_el_iter_vtbl;
        winrt_obj_init_flat_refs( &it->core, &uwp_el_iter_type, &it->vtbl, 1 );
        it->core.tracker_face = uwp_coll_decline_tracker;
        it->ref = 1;
        it->v = v;
        IInspectable_AddRef( ivec );
        IInspectable_Release( ivec );
        return (void *)it;
    }
    default:
        return NULL;
    }
}

