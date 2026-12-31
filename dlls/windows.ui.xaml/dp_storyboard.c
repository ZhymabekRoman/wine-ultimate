/* WinRT Windows.UI.Xaml VisualStateManager, Storyboard, VisualTreeHelper & Static Factories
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

#include <stdlib.h>
#include <string.h>
#include "private.h"
#include "weakreference.h"
#include "uwp_private.h"
#include "wine/winrt_tracker_face.h"
WINE_DEFAULT_DEBUG_CHANNEL(xaml);

static HRESULT WINAPI sb_get_hstr_empty( void *iface, void *elem, HSTRING *out )
{
    if (out) *out = NULL;
    return S_OK;
}
static HRESULT WINAPI sb_SetTargetProperty( void *iface, void *elem, HSTRING path )
{
    struct uwp_element *anim = uwp_elem_from_any( elem );
    const WCHAR *s = WindowsGetStringRawBuffer( path, NULL );
    if (anim && s && s[0])
    {
        struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( anim );
        if (sa) vsm_clean_prop_name( s, sa->anim_target_prop, ARRAY_SIZE(sa->anim_target_prop) );
    }
    return S_OK;
}
static HRESULT WINAPI sb_SetTargetName( void *iface, void *elem, HSTRING name )
{
    struct uwp_element *anim = uwp_elem_from_any( elem );
    const WCHAR *s = WindowsGetStringRawBuffer( name, NULL );
    if (anim && s && s[0])
    {
        struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( anim );
        if (sa) lstrcpynW( sa->anim_target_name, s, ARRAY_SIZE(sa->anim_target_name) );
    }
    return S_OK;
}
static HRESULT WINAPI sb_SetTarget( void *iface, void *elem, void *target )
{
    struct uwp_element *anim = uwp_elem_from_any( elem );
    struct uwp_element *tel = uwp_elem_from_any( target );
    if (anim && tel)
    {
        struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( anim );
        if (sa) sa->anim_target_el = tel;
    }
    return S_OK;
}

static HRESULT WINAPI uwp_sb_get_Children( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl) return S_OK;
    if (!impl->children_coll) uwp_vec_create( impl, &impl->children_coll );
    *out = impl->children_coll;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}

static HRESULT WINAPI uwp_sb_Begin( void *iface )
{
    struct uwp_element *sb = uwp_elem_from_any( iface );
    struct uwp_vec_view *v;
    unsigned int i;
    BOOL changed = FALSE;

    if (!sb || !sb->children_coll) return S_OK;
    v = CONTAINING_RECORD( sb->children_coll, struct uwp_vec_view, IInspectable_iface );
    for (i = 0; v && i < v->count; i++)
    {
        struct uwp_element *anim = uwp_elem_from_any( v->items[i] );
        struct uwp_element *target;
        const WCHAR *prop;
        if (!anim || !anim->style_anim || !anim->style_anim->anim_has_to) continue;
        target = anim->style_anim->anim_target_el;
        if (!target && anim->style_anim->anim_target_name[0])
        {
            struct uwp_element *scope = anim->owner_component ? anim->owner_component : sb->owner_component;
            target = uwp_vsm_find_target( scope, anim->style_anim->anim_target_name );
        }
        if (!target) continue;
        prop = anim->style_anim->anim_target_prop;
        if (!prop[0] || wcsstr( prop, L"Opacity" ))
        {
            target->opacity = anim->style_anim->anim_to;
            changed = TRUE;
        }
        else if (!wcscmp( prop, L"Width" ) || wcsstr( prop, L".Width" ))
        {
            target->width = anim->style_anim->anim_to;
            changed = TRUE;
        }
        else if (!wcscmp( prop, L"Height" ) || wcsstr( prop, L".Height" ))
        {
            target->height = anim->style_anim->anim_to;
            changed = TRUE;
        }
        TRACE( "IStoryboard::Begin applied %s.%s = %g\n",
               debugstr_w(target->name[0] ? target->name : target->class_name),
               debugstr_w(prop), anim->style_anim->anim_to );
    }
    if (changed)
    {
        g_layout_dirty = TRUE;
        uwp_invalidate_window();
    }
    return S_OK;
}



static HRESULT WINAPI uwp_sb_add_Completed( void *iface, void *handler, EventRegistrationToken *tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IStoryboard_iface );
    struct uwp_event_bag *ev;
    if (!impl || !handler) { if (tok) tok->value = 1; return S_OK; }
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    TRACE( "Storyboard::add_Completed on %s (%s) handler=%p\n",
           debugstr_w(impl->class_name), debugstr_w(impl->name), handler );
    return xaml_event_registry_add( &ev->storyboard_completed_reg, handler, tok );
}
static HRESULT WINAPI uwp_sb_remove_Completed( void *iface, EventRegistrationToken tok )
{
    struct uwp_element *impl = CONTAINING_RECORD( (IInspectable *)iface, struct uwp_element, IStoryboard_iface );
    if (!impl || !impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->storyboard_completed_reg, tok );
}

const void *uwp_sb_vtbl[24] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_sb_get_Children, /* get_Children */
    [7] = uwp_generic_noop,    /* Seek */
    [8] = uwp_generic_noop,    /* Stop */
    [9] = uwp_sb_Begin,        /* Begin */
    [10] = uwp_generic_noop,   /* Pause */
    [11] = uwp_generic_noop,   /* Resume */
    [12] = uwp_generic_noop,   /* GetCurrentState */
    [13] = uwp_generic_noop,   /* GetCurrentTime */
    [14] = uwp_generic_noop,   /* SeekAlignedToLastTick */
    [15] = uwp_sb_Begin,       /* SkipToFill */
    [16] = uwp_generic_noop,   /* ITimeline get_RepeatBehavior */
    [17] = uwp_generic_noop,   /* ITimeline put_RepeatBehavior */
    [18] = uwp_sb_add_Completed,    /* ITimeline add_Completed */
    [19] = uwp_sb_remove_Completed, /* ITimeline remove_Completed */
    [20 ... 23] = uwp_generic_noop,
};

/* IStoryboardStatics ({d82f07d8-73d5-4379-bd48-7e05184a8bad}):
 *   slot 6:  get_TargetPropertyProperty
 *   slot 7:  GetTargetProperty
 *   slot 8:  SetTargetProperty
 *   slot 9:  get_TargetNameProperty
 *   slot 10: GetTargetName
 *   slot 11: SetTargetName
 *   slot 12: SetTarget */
static const void *sb_statics_vtbl[16] =
{
    [0] = dp_cf_QI,
    [1] = dp_cf_AddRef,
    [2] = dp_cf_Release,
    [3] = dp_cf_GetIids,
    [4] = dp_cf_GetRuntimeClassName,
    [5] = dp_cf_GetTrustLevel,
    [6] = vsm_get_CustomVisualStateManagerProperty,
    [7] = sb_get_hstr_empty,
    [8] = sb_SetTargetProperty,
    [9] = vsm_get_CustomVisualStateManagerProperty,
    [10] = sb_get_hstr_empty,
    [11] = sb_SetTargetName,
    [12] = sb_SetTarget,
    [13 ... 15] = uwp_generic_noop,
};
struct uwp_class_factory sb_factory_obj =
    { {(const struct IActivationFactoryVtbl *)dp_static_factory_act_vtbl}, {(const struct IInspectableVtbl *)dp_static_factory_comp_vtbl}, { NULL }, {(const struct IInspectableVtbl *)sb_statics_vtbl}, L"Windows.UI.Xaml.Media.Animation.Storyboard", { NULL } };
struct uwp_class_factory sb_factory_winui3_obj =
    { {(const struct IActivationFactoryVtbl *)dp_static_factory_act_vtbl}, {(const struct IInspectableVtbl *)dp_static_factory_comp_vtbl}, { NULL }, {(const struct IInspectableVtbl *)sb_statics_vtbl}, L"Microsoft.UI.Xaml.Media.Animation.Storyboard", { NULL } };

    /* VisualTreeHelperStatics */
static HRESULT WINAPI vth_FindPoint( void *iface, Point pt, void *subtree, void **out )
{
    (void)pt; (void)subtree;
    return uwp_vec_create( NULL, (IInspectable **)out );
}
static HRESULT WINAPI vth_FindRect( void *iface, const Rect *rc, void *subtree, void **out )
{
    (void)rc; (void)subtree;
    return uwp_vec_create( NULL, (IInspectable **)out );
}
static HRESULT WINAPI vth_FindPointSub( void *iface, Point pt, void *subtree, boolean all, void **out )
{
    (void)pt; (void)subtree; (void)all;
    return uwp_vec_create( NULL, (IInspectable **)out );
}
static HRESULT WINAPI vth_FindRectSub( void *iface, const Rect *rc, void *subtree, boolean all, void **out )
{
    (void)rc; (void)subtree; (void)all;
    return uwp_vec_create( NULL, (IInspectable **)out );
}
static HRESULT WINAPI vth2_GetOpenPopups( void *iface, void *window, void **out )
{
    IInspectable *vec = NULL;
    struct uwp_element *pops[32];
    int cnt, i;
    HRESULT hr;
    (void)window;
    if (!out) return E_POINTER;
    hr = uwp_vec_create( NULL, &vec );
    if (FAILED(hr) || !vec) { *out = NULL; return hr; }
    cnt = uwp_get_open_popups( pops, ARRAY_SIZE(pops) );
    for (i = 0; i < cnt; i++)
        uwp_vec_Append( vec, pops[i]->outer ? pops[i]->outer : &pops[i]->IInspectable_iface );
    *out = vec;
    return S_OK;
}
static HRESULT WINAPI vth_GetChild( void *iface, void *ref, INT32 idx, void **out )
{
    struct uwp_element *el = uwp_elem_from_any( ref );
    if (!out) return E_POINTER;
    *out = NULL;
    if (!el || idx < 0) return S_OK;
    if (el->children_coll)
    {
        void *item = NULL;
        HRESULT hr = uwp_vec_GetAt( el->children_coll, (unsigned int)idx, &item );
        if (SUCCEEDED( hr ) && item)
        {
            HRESULT qhr = IInspectable_QueryInterface( (IInspectable *)item, &IID_IDependencyObject, out );
            IInspectable_Release( (IInspectable *)item );
            return SUCCEEDED( qhr ) ? S_OK : S_OK;
        }
        return hr;
    }
    if (el->content && idx == 0)
    {
        if (FAILED( IInspectable_QueryInterface( (IInspectable *)el->content, &IID_IDependencyObject, out ) ))
            *out = NULL;
    }
    return S_OK;
}
static HRESULT WINAPI vth_GetChildrenCount( void *iface, void *ref, INT32 *count )
{
    struct uwp_element *el = uwp_elem_from_any( ref );
    if (!count) return E_POINTER;
    *count = 0;
    if (!el) return S_OK;
    if (el->children_coll)
    {
        unsigned int sz = 0;
        uwp_vec_get_Size( el->children_coll, &sz );
        *count = (INT32)sz;
    }
    else if (el->content)
    {
        void *dep = NULL;
        if (SUCCEEDED( IInspectable_QueryInterface( (IInspectable *)el->content, &IID_IDependencyObject, &dep ) ) && dep)
        {
            IInspectable_Release( (IInspectable *)dep );
            *count = 1;
        }
    }
    return S_OK;
}
static HRESULT WINAPI vth_GetParent( void *iface, void *ref, void **out )
{
    struct uwp_element *el = uwp_elem_from_any( ref );
    WARN( "vth_GetParent: ref=%p el=%p (%s) parent=%p (%s)\n", ref, el, el ? debugstr_w(el->class_name) : "?",
          el ? el->parent : NULL, (el && el->parent) ? debugstr_w(el->parent->class_name) : "?" );
    if (!out) return E_POINTER;
    *out = NULL;
    if (el && el->parent)
    {
        IInspectable *p = el->parent->outer ? el->parent->outer : &el->parent->IInspectable_iface;
        if (FAILED( IInspectable_QueryInterface( p, &IID_IDependencyObject, out ) ))
            *out = NULL;
    }
    return S_OK;
}
static HRESULT WINAPI vth_DisconnectChildren( void *iface, void *el )
{
    return S_OK;
}
static HRESULT WINAPI vth_QI( IActivationFactory *iface, REFIID iid, void **out );
static const void *vth2_vtbl[16] =
{
    [0] = vth_QI,
    [1] = uwp_cf_AddRef,
    [2] = uwp_cf_Release,
    [3] = uwp_cf_GetIids,
    [4] = uwp_cf_GetRuntimeClassName,
    [5] = uwp_cf_GetTrustLevel,
    [6] = vth2_GetOpenPopups,
    [7 ... 15] = uwp_generic_noop,
};
static struct { const void * const *lpVtbl; } vth2_obj = { vth2_vtbl };

/* Phase A4a: VisualTreeHelper factory fixed-singleton core.  The historical
 * vth_QI rejected IMarshal/tracker/target IIDs and otherwise echoed the
 * static face (or the vth2 helper object); the flat core serves canonical
 * arms at the IStatics slot and the wrapper preserves the catch-all. */
static struct winrt_obj vth_factory_core;
static const GUID *const vth_factory_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry vth_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct uwp_class_factory, IStatics_iface ) },
    { &IID_IInspectable, offsetof( struct uwp_class_factory, IStatics_iface ) },
};
static const struct winrt_type vth_factory_type =
{
    "Windows.UI.Xaml.Media.VisualTreeHelper",
    NULL,   /* faces: unused for flat types */
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,   /* activate */
    NULL,   /* destroy: static singleton stays allocated */
    vth_factory_reject_iids,
    ARRAY_SIZE( vth_factory_reject_iids ),
    vth_factory_faces,
    ARRAY_SIZE( vth_factory_faces ),
};

static HRESULT WINAPI vth_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    static const GUID IID_IVisualTreeHelperStatics2_UWP =
        { 0x07bcd176, 0x869f, 0x44a7, { 0x87, 0x97, 0x21, 0x03, 0xa4, 0xc3, 0xe4, 0x7a } };
    static const GUID IID_IVisualTreeHelperStatics2_WinUI =
        { 0x629bdbc8, 0xd932, 0x4ff4, { 0x96, 0xb9, 0x8d, 0x96, 0xc5, 0xc1, 0xe8, 0x58 } };
    static const GUID IID_IVisualTreeHelperStatics2_Alt =
        { 0x05af3c36, 0x3990, 0x445e, { 0xb9, 0x22, 0xe7, 0x3b, 0x22, 0x89, 0x79, 0x87 } };
    HRESULT hr;

    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IVisualTreeHelperStatics2_UWP ) ||
        IsEqualGUID( iid, &IID_IVisualTreeHelperStatics2_WinUI ) ||
        IsEqualGUID( iid, &IID_IVisualTreeHelperStatics2_Alt ))
    {
        *out = &vth2_obj;
        return S_OK;
    }
    hr = winrt_obj_qi( &vth_factory_core, iface, iid, out );
    if (hr == E_NOINTERFACE &&
        !IsEqualGUID( iid, &IID_IMarshal ) &&
        !IsEqualGUID( iid, &IID_IReferenceTracker_wine ) &&
        !IsEqualGUID( iid, &IID_IReferenceTrackerTarget_UWP ) &&
        !IsEqualGUID( iid, &IID_IReferenceTrackerTarget_UWP2 ))
    {
        /* Preserved historical catch-all: every other IID echoed the static
         * face pointer. */
        *out = &vth_factory_obj.IStatics_iface;
        return S_OK;
    }
    return hr;
}
static const void *vth_vtbl[16] =
{
    [0] = vth_QI,
    [1] = dp_cf_AddRef,
    [2] = dp_cf_Release,
    [3] = dp_cf_GetIids,
    [4] = dp_cf_GetRuntimeClassName,
    [5] = dp_cf_GetTrustLevel,
    [6] = vth_FindPoint,
    [7] = vth_FindRect,
    [8] = vth_FindPointSub,
    [9] = vth_FindRectSub,
    [10] = vth_GetChild,
    [11] = vth_GetChildrenCount,
    [12] = vth_GetParent,
    [13] = vth_DisconnectChildren,
    [14 ... 15] = uwp_generic_noop,
};
struct uwp_class_factory vth_factory_obj =
    { {(const struct IActivationFactoryVtbl *)vth_vtbl}, {(const struct IInspectableVtbl *)dp_static_factory_comp_vtbl}, { NULL }, {(const struct IInspectableVtbl *)vth_vtbl}, L"Windows.UI.Xaml.Media.VisualTreeHelper", { NULL } };

/* AutomationProperties / ToolTipService / GridStatics attached property helpers */
static HRESULT WINAPI attached_prop_get_dp( void *iface, void **out )
{
    return dependency_property_create( NULL, (IDependencyProperty **)out );
}
static HRESULT WINAPI auto_props_GetName( void *iface, void *elem, HSTRING *out )
{
    struct uwp_element *el = uwp_elem_from_any( elem );
    const WCHAR *aname = uwp_elem_automation_name( el );
    if (!out) return E_POINTER;
    if (aname[0])
        return WindowsCreateString( aname, (UINT32)wcslen( aname ), out );
    *out = NULL;
    return S_OK;
}
static HRESULT WINAPI auto_props_SetName( void *iface, void *elem, HSTRING val )
{
    struct uwp_element *el = uwp_elem_from_any( elem );
    const WCHAR *raw = val ? WindowsGetStringRawBuffer( val, NULL ) : NULL;
    if (el)
        uwp_elem_set_automation_name( el, raw ? raw : L"" );
    return S_OK;
}

void uwp_vsm_free_groups( struct uwp_element *el )
{
    int g, s, k;
    if (!el || !el->vsm_groups) return;
    for (g = 0; g < el->vsm_group_cnt; g++)
    {
        struct uwp_vsm_group *grp = &el->vsm_groups[g];
        for (s = 0; s < grp->state_cnt; s++)
        {
            free( grp->states[s].setters );
            if (grp->states[s].storyboard)
                IInspectable_Release( grp->states[s].storyboard );
        }
        free( grp->states );
        for (k = 0; k < grp->snapshot_cnt; k++)
            if (grp->snapshots[k].old_obj) IInspectable_Release( grp->snapshots[k].old_obj );
        free( grp->snapshots );
    }
    free( el->vsm_groups );
    el->vsm_groups = NULL;
    el->vsm_group_cnt = 0;
    el->vsm_group_cap = 0;
}
static const void *attached_statics_vtbl[128] =
{
    [0] = dp_cf_QI,
    [1] = dp_cf_AddRef,
    [2] = dp_cf_Release,
    [3] = dp_cf_GetIids,
    [4] = dp_cf_GetRuntimeClassName,
    [5] = dp_cf_GetTrustLevel,
    [6] = attached_prop_get_dp,
    [7 ... 8] = uwp_generic_noop,
    [9] = attached_prop_get_dp,
    [10 ... 11] = uwp_generic_noop,
    [12] = attached_prop_get_dp,
    [13 ... 14] = uwp_generic_noop,
    [15] = attached_prop_get_dp,
    [16 ... 17] = uwp_generic_noop,
    [18] = attached_prop_get_dp,
    [19 ... 20] = uwp_generic_noop,
    [21] = attached_prop_get_dp,
    [22 ... 23] = uwp_generic_noop,
    [24] = attached_prop_get_dp,
    [25 ... 26] = uwp_generic_noop,
    [27] = attached_prop_get_dp,
    [28 ... 29] = uwp_generic_noop,
    [30] = attached_prop_get_dp,
    [31] = auto_props_GetName,
    [32] = auto_props_SetName,
    [33 ... 127] = uwp_generic_noop,
};
struct uwp_class_factory auto_props_factory_obj =
    { {(const struct IActivationFactoryVtbl *)attached_statics_vtbl}, {(const struct IInspectableVtbl *)attached_statics_vtbl}, { NULL }, {(const struct IInspectableVtbl *)attached_statics_vtbl}, L"Windows.UI.Xaml.Automation.AutomationProperties", { NULL } };

struct uwp_auto_peer
{
    const void **lpVtbl;
    const void **lpVtbl_invoke;
    const void **lpVtbl_peer7;
    const void **lpVtbl_feap;
    LONG ref;
    struct uwp_element *target;
    struct winrt_obj core;
};

static const GUID IID_IAutomationPeer_UWP =
    { 0x35aac87a, 0x62ee, 0x4d3e, { 0xa2, 0x4c, 0x2b, 0xc8, 0x43, 0x2d, 0x68, 0xb7 } };
static const GUID IID_IAutomationPeer_UWP_ALT =
    { 0x37f929b9, 0x08a5, 0x4439, { 0x90, 0x17, 0x63, 0xa9, 0x35, 0x35, 0x69, 0x0c } };
static const GUID IID_IAutomationPeer7_UWP =
    { 0x796b3287, 0xe642, 0x48ab, { 0xb2, 0x23, 0x52, 0x08, 0xb4, 0x1d, 0xa9, 0xd6 } };
static const GUID IID_IFrameworkElementAutomationPeer_UWP =
    { 0xb90ad781, 0xbfeb, 0x4451, { 0xbd, 0x47, 0x9f, 0x3a, 0x63, 0xeb, 0xd2, 0x4a } };
static const GUID IID_IInvokeProvider_UWP =
    { 0xf7d1a187, 0xb13c, 0x4540, { 0xb0, 0x9e, 0x67, 0x78, 0xe2, 0xdc, 0x9b, 0xa5 } };

/* Phase B6: peer faces run through a flat winrt core (four raw vtbl slots)
 * with the historical tracker/weak/property rejections. */
static const GUID *const uwp_peer_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
    &IID_IWeakReferenceSource_local,
    &IID_IPropertyValue_g,
};
static const struct winrt_flat_face_entry uwp_peer_faces[] =
{
    { &IID_IAutomationPeer_UWP, offsetof( struct uwp_auto_peer, lpVtbl ) },
    { &IID_IAutomationPeer_UWP_ALT, offsetof( struct uwp_auto_peer, lpVtbl ) },
    { &IID_IInvokeProvider_UWP, offsetof( struct uwp_auto_peer, lpVtbl_invoke ) },
    { &IID_IAutomationPeer7_UWP, offsetof( struct uwp_auto_peer, lpVtbl_peer7 ) },
    { &IID_IFrameworkElementAutomationPeer_UWP, offsetof( struct uwp_auto_peer, lpVtbl_feap ) },
};
static void WINAPI uwp_peer_destroy( struct winrt_obj *obj )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( obj, struct uwp_auto_peer, core );
    if (p->target) IInspectable_Release( &p->target->IInspectable_iface );
    free( p );
}
static const struct winrt_type uwp_peer_type =
{
    "Windows.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,
    uwp_peer_destroy,
    uwp_peer_reject_iids,
    ARRAY_SIZE( uwp_peer_reject_iids ),
    uwp_peer_faces,
    ARRAY_SIZE( uwp_peer_faces ),
};

static HRESULT WINAPI uwp_peer_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl );
    HRESULT hr = winrt_obj_qi( &p->core, iface, iid, out );
    if (hr == E_NOINTERFACE &&
        !IsEqualGUID( iid, &IID_IMarshal ) &&
        !IsEqualGUID( iid, &IID_IReferenceTracker_wine ) &&
        !IsEqualGUID( iid, &IID_IReferenceTrackerTarget_UWP ) &&
        !IsEqualGUID( iid, &IID_IReferenceTrackerTarget_UWP2 ) &&
        !IsEqualGUID( iid, &IID_IWeakReferenceSource_local ) &&
        !IsEqualGUID( iid, &IID_IPropertyValue_g ))
    {
        TRACE( "uwp_peer_QI: peer=%p unsupported iid %s\n", p, debugstr_guid(iid) );
    }
    return hr;
}
static ULONG WINAPI uwp_peer_AddRef( void *iface )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl );
    return winrt_obj_addref( &p->core );
}
static ULONG WINAPI uwp_peer_Release( void *iface )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl );
    return winrt_obj_release( &p->core );
}
static HRESULT WINAPI uwp_peer_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer", 63, name );
}
static HRESULT WINAPI uwp_peer_GetPattern( void *iface, int pattern, void **out )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl );
    if (!out) return E_POINTER;
    if (pattern == 0 /* PatternInterface_Invoke */)
    {
        *out = &p->lpVtbl_invoke;
        winrt_obj_addref( &p->core );
        return S_OK;
    }
    *out = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_peer_invoke_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl_invoke );
    return uwp_peer_QI( &p->lpVtbl, iid, out );
}
static ULONG WINAPI uwp_peer_invoke_AddRef( void *iface )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl_invoke );
    return winrt_obj_addref( &p->core );
}
static ULONG WINAPI uwp_peer_invoke_Release( void *iface )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl_invoke );
    return winrt_obj_release( &p->core );
}
static HRESULT WINAPI uwp_peer_Invoke( void *iface )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl_invoke );
    if (p->target) uwp_invoke_button( p->target );
    return S_OK;
}
static HRESULT WINAPI uwp_peer7_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl_peer7 );
    return uwp_peer_QI( &p->lpVtbl, iid, out );
}
static ULONG WINAPI uwp_peer7_AddRef( void *iface )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl_peer7 );
    return winrt_obj_addref( &p->core );
}
static ULONG WINAPI uwp_peer7_Release( void *iface )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl_peer7 );
    return winrt_obj_release( &p->core );
}
static HRESULT WINAPI uwp_peer7_RaiseNotificationEvent( void *iface, int kind, int processing,
        HSTRING display_string, HSTRING activity_id )
{
    return S_OK;
}
static HRESULT WINAPI uwp_feap_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl_feap );
    return uwp_peer_QI( &p->lpVtbl, iid, out );
}
static ULONG WINAPI uwp_feap_AddRef( void *iface )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl_feap );
    return winrt_obj_addref( &p->core );
}
static ULONG WINAPI uwp_feap_Release( void *iface )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl_feap );
    return winrt_obj_release( &p->core );
}
static HRESULT WINAPI uwp_feap_get_Owner( void *iface, void **out )
{
    struct uwp_auto_peer *p = CONTAINING_RECORD( iface, struct uwp_auto_peer, lpVtbl_feap );
    if (!out) return E_POINTER;
    *out = p->target ? (p->target->outer ? p->target->outer : &p->target->IInspectable_iface) : NULL;
    if (*out) IInspectable_AddRef( (IInspectable *)*out );
    return S_OK;
}
static const void *uwp_peer_vtbl[40] =
{
    [0] = uwp_peer_QI,
    [1] = uwp_peer_AddRef,
    [2] = uwp_peer_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_peer_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_peer_GetPattern,
    [7 ... 39] = uwp_generic_noop,
};
static const void *uwp_peer_invoke_vtbl[8] =
{
    [0] = uwp_peer_invoke_QI,
    [1] = uwp_peer_invoke_AddRef,
    [2] = uwp_peer_invoke_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_peer_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_peer_Invoke,
    [7] = uwp_generic_noop,
};
static const void *uwp_peer7_vtbl[8] =
{
    [0] = uwp_peer7_QI,
    [1] = uwp_peer7_AddRef,
    [2] = uwp_peer7_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_peer_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_peer7_RaiseNotificationEvent,
    [7] = uwp_generic_noop,
};
static const void *uwp_feap_vtbl[8] =
{
    [0] = uwp_feap_QI,
    [1] = uwp_feap_AddRef,
    [2] = uwp_feap_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_peer_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_feap_get_Owner,
    [7] = uwp_generic_noop,
};

static IDependencyProperty *g_auto_peer_dp;

static IDependencyProperty *uwp_get_auto_peer_dp( void )
{
    if (!g_auto_peer_dp)
    {
        IDependencyProperty *dp = NULL;
        if (SUCCEEDED( dependency_property_create( NULL, &dp ) ) && dp)
        {
            xaml_dp_set_name( dp, L"__AutomationPeer" );
            if (InterlockedCompareExchangePointer( (void * volatile *)&g_auto_peer_dp, dp, NULL ) != NULL)
                IDependencyProperty_Release( dp );
        }
    }
    return g_auto_peer_dp;
}

static void *uwp_get_cached_auto_peer( struct uwp_element *target )
{
    IDependencyProperty *dp = g_auto_peer_dp;
    void *res = NULL;
    int i;
    if (!target || !dp) return NULL;
    AcquireSRWLockShared( &target->dp_lock );
    for (i = 0; i < target->dp_cnt; i++)
    {
        if (target->dp_store[i].dp == dp && target->dp_store[i].value)
        {
            res = target->dp_store[i].value;
            IInspectable_AddRef( (IInspectable *)res );
            break;
        }
    }
    ReleaseSRWLockShared( &target->dp_lock );
    return res;
}

static struct uwp_auto_peer *uwp_auto_peer_create( struct uwp_element *target )
{
    struct uwp_auto_peer *peer = calloc( 1, sizeof(*peer) );
    if (!peer) return NULL;
    peer->lpVtbl = uwp_peer_vtbl;
    peer->lpVtbl_invoke = uwp_peer_invoke_vtbl;
    peer->lpVtbl_peer7 = uwp_peer7_vtbl;
    peer->lpVtbl_feap = uwp_feap_vtbl;
    peer->ref = 1;
    peer->target = target;
    winrt_obj_init_flat_refs( &peer->core, &uwp_peer_type, &peer->lpVtbl, 1 );
    if (target) IInspectable_AddRef( &target->IInspectable_iface );
    return peer;
}

static HRESULT WINAPI feap_CreatePeerForElement( void *iface, void *el, void **out )
{
    struct uwp_element *target = uwp_elem_from_any( el );
    struct uwp_auto_peer *peer;
    IDependencyProperty *dp = NULL;
    void *cached;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!el) return E_INVALIDARG;
    if (target)
    {
        if ((cached = uwp_get_cached_auto_peer( target )))
        {
            *out = cached;
            return S_OK;
        }
        dp = uwp_get_auto_peer_dp();
        if (target->outer)
        {
            IInspectable *ov = NULL;
            HRESULT qhr = IInspectable_QueryInterface( target->outer, &IID_IUIElementOverrides_UWP, (void **)&ov );
            if (SUCCEEDED( qhr ) && ov)
            {
                BOOL is_inner = ((ULONG_PTR)ov >= (ULONG_PTR)target && (ULONG_PTR)ov < (ULONG_PTR)(target + 1));
                if (!is_inner)
                {
                    typedef HRESULT (WINAPI *fn_on_create_peer)(void *iface, void **out);
                    fn_on_create_peer *vt = *(fn_on_create_peer **)ov;
                    void *custom_peer = NULL;
                    HRESULT hr = vt[6]( ov, &custom_peer );
                    IInspectable_Release( ov );
                    if (SUCCEEDED( hr ) && custom_peer)
                    {
                        if (dp) uwp_do_SetValue( &target->IDependencyObject_iface, dp, (IInspectable *)custom_peer );
                        *out = custom_peer;
                        return S_OK;
                    }
                }
                else
                {
                    IInspectable_Release( ov );
                }
            }
        }
    }
    peer = uwp_auto_peer_create( target );
    if (!peer) return E_OUTOFMEMORY;
    if (dp && target)
        uwp_do_SetValue( &target->IDependencyObject_iface, dp, (IInspectable *)&peer->lpVtbl );
    *out = &peer->lpVtbl;
    return S_OK;
}
static HRESULT WINAPI feap_FromElement( void *iface, void *el, void **out )
{
    struct uwp_element *target = uwp_elem_from_any( el );
    if (!out) return E_POINTER;
    *out = uwp_get_cached_auto_peer( target );
    return S_OK;
}
static HRESULT WINAPI feap_CreateInstanceWithOwner( void *iface, void *owner, IInspectable *outer,
        IInspectable **inner, void **instance )
{
    return uwp_element_create( L"Windows.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer",
                               outer, inner, instance );
}
static const void *feap_factory_vtbl[16] =
{
    [0] = dp_cf_QI,
    [1] = dp_cf_AddRef,
    [2] = dp_cf_Release,
    [3] = dp_cf_GetIids,
    [4] = dp_cf_GetRuntimeClassName,
    [5] = dp_cf_GetTrustLevel,
    [6] = feap_CreateInstanceWithOwner,
    [7 ... 15] = uwp_generic_noop,
};
static const void *feap_statics_vtbl[16] =
{
    [0] = dp_cf_QI,
    [1] = dp_cf_AddRef,
    [2] = dp_cf_Release,
    [3] = dp_cf_GetIids,
    [4] = dp_cf_GetRuntimeClassName,
    [5] = dp_cf_GetTrustLevel,
    [6] = feap_CreatePeerForElement,
    [7] = feap_FromElement,
    [8 ... 15] = uwp_generic_noop,
};
struct uwp_class_factory feap_factory_obj =
    { {(const struct IActivationFactoryVtbl *)feap_statics_vtbl}, {(const struct IInspectableVtbl *)feap_factory_vtbl}, { NULL }, {(const struct IInspectableVtbl *)feap_statics_vtbl}, L"Windows.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer", { NULL } };

static HRESULT WINAPI th_FromLengths( void *iface, double left, double top, double right, double bottom, double *out )
{
    if (!out) return E_POINTER;
    out[0] = left;
    out[1] = top;
    out[2] = right;
    out[3] = bottom;
    return S_OK;
}
static HRESULT WINAPI th_FromUniformLength( void *iface, double uniform, double *out )
{
    if (!out) return E_POINTER;
    out[0] = out[1] = out[2] = out[3] = uniform;
    return S_OK;
}
static const void *th_statics_vtbl[16] =
{
    [0] = dp_cf_QI,
    [1] = dp_cf_AddRef,
    [2] = dp_cf_Release,
    [3] = dp_cf_GetIids,
    [4] = dp_cf_GetRuntimeClassName,
    [5] = dp_cf_GetTrustLevel,
    [6] = th_FromLengths,
    [7] = th_FromUniformLength,
    [8 ... 15] = uwp_generic_noop,
};
struct uwp_class_factory th_factory_obj =
    { {(const struct IActivationFactoryVtbl *)th_statics_vtbl}, {(const struct IInspectableVtbl *)th_statics_vtbl}, { NULL }, {(const struct IInspectableVtbl *)th_statics_vtbl}, L"Windows.UI.Xaml.ThicknessHelper", { NULL } };

/*
 * Static class -> factory map for the UWP/XAML activation factory.  The classes below
 * resolve to a fixed singleton factory object; the lookup used to be a linear chain of
 * wcscmp over every name, re-run on every activation.  A 32-bucket FNV-1a index over the
 * same (name, factory) pairs turns that into a hash probe.  The index is built once
 * (InitOnceExecuteOnce) from this table, then read-only, so it needs no lock after the
 * first call.  Behavior is identical to the old chain: the first matching name wins, and
 * each entry hands out exactly the factory object the old wcscmp branch returned.
 */

static HRESULT WINAPI ap_ListenerExists( void *iface, int ev_id, boolean *out )
{
    if (!out) return E_POINTER;
    *out = FALSE;
    return S_OK;
}
static const void *ap_statics_vtbl[16] =
{
    [0] = dp_cf_QI,
    [1] = dp_cf_AddRef,
    [2] = dp_cf_Release,
    [3] = dp_cf_GetIids,
    [4] = dp_cf_GetRuntimeClassName,
    [5] = dp_cf_GetTrustLevel,
    [6] = ap_ListenerExists,
    [7 ... 15] = uwp_generic_noop,
};
struct uwp_class_factory ap_factory_obj =
    { {(const struct IActivationFactoryVtbl *)ap_statics_vtbl}, {(const struct IInspectableVtbl *)ap_statics_vtbl}, { NULL }, {(const struct IInspectableVtbl *)ap_statics_vtbl}, L"Windows.UI.Xaml.Automation.Peers.AutomationPeer", { NULL } };

static HRESULT WINAPI akm_get_IsDisplayModeEnabled( void *iface, boolean *val )
{
    if (!val) return E_POINTER;
    *val = FALSE;
    return S_OK;
}
static HRESULT WINAPI akm_add_IsDisplayModeEnabledChanged( void *iface, void *handler, EventRegistrationToken *tok )
{
    if (tok) tok->value = 1;
    return S_OK;
}
static HRESULT WINAPI akm_remove_IsDisplayModeEnabledChanged( void *iface, EventRegistrationToken tok )
{
    return S_OK;
}
static HRESULT WINAPI akm_ExitDisplayMode( void *iface )
{
    return S_OK;
}
static const void *akm_statics_vtbl[16] =
{
    [0] = dp_cf_QI,
    [1] = dp_cf_AddRef,
    [2] = dp_cf_Release,
    [3] = dp_cf_GetIids,
    [4] = dp_cf_GetRuntimeClassName,
    [5] = dp_cf_GetTrustLevel,
    [6] = akm_get_IsDisplayModeEnabled,
    [7] = akm_add_IsDisplayModeEnabledChanged,
    [8] = akm_remove_IsDisplayModeEnabledChanged,
    [9] = akm_ExitDisplayMode,
    [10 ... 15] = uwp_generic_noop,
};
struct uwp_class_factory akm_factory_obj =
    { {(const struct IActivationFactoryVtbl *)akm_statics_vtbl}, {(const struct IInspectableVtbl *)akm_statics_vtbl}, { NULL }, {(const struct IInspectableVtbl *)akm_statics_vtbl}, L"Windows.UI.Xaml.Input.AccessKeyManager", { NULL } };

static IDependencyProperty *g_dt_dp_ext = NULL;
static HRESULT WINAPI dt_get_ExtensionInstanceProperty( void *iface, void **out )
{
    IDependencyProperty *dp;
    if (!out) return E_POINTER;
    dp = InterlockedCompareExchangePointer( (void **)&g_dt_dp_ext, NULL, NULL );
    if (!dp)
    {
        IDependencyProperty *new_dp = NULL;
        HRESULT hr = dependency_property_create( NULL, &new_dp );
        if (FAILED(hr) || !new_dp) { *out = NULL; return hr; }
        xaml_dp_set_name( new_dp, L"ExtensionInstance" );
        dp = InterlockedCompareExchangePointer( (void **)&g_dt_dp_ext, new_dp, NULL );
        if (dp) IDependencyProperty_Release( new_dp );
        else dp = new_dp;
    }
    *out = dp;
    IDependencyProperty_AddRef( dp );
    return S_OK;
}
static HRESULT WINAPI dt_GetExtensionInstance( void *iface, void *element, void **out )
{
    struct uwp_element *el = uwp_elem_from_any( element );
    IDependencyProperty *dp = NULL;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!el) return S_OK;
    if (SUCCEEDED(dt_get_ExtensionInstanceProperty( iface, (void **)&dp )) && dp)
    {
        uwp_do_GetValue( &el->IDependencyObject_iface, dp, (IInspectable **)out );
        IDependencyProperty_Release( dp );
    }
    return S_OK;
}
static HRESULT WINAPI dt_SetExtensionInstance( void *iface, void *element, void *val )
{
    struct uwp_element *el = uwp_elem_from_any( element );
    IDependencyProperty *dp = NULL;
    if (!el) return S_OK;
    if (SUCCEEDED(dt_get_ExtensionInstanceProperty( iface, (void **)&dp )) && dp)
    {
        uwp_do_SetValue( &el->IDependencyObject_iface, dp, (IInspectable *)val );
        IDependencyProperty_Release( dp );
    }
    return S_OK;
}
static const void *dt_statics_vtbl[16] =
{
    [0] = dp_cf_QI,
    [1] = dp_cf_AddRef,
    [2] = dp_cf_Release,
    [3] = dp_cf_GetIids,
    [4] = dp_cf_GetRuntimeClassName,
    [5] = dp_cf_GetTrustLevel,
    [6] = dt_get_ExtensionInstanceProperty,
    [7] = dt_GetExtensionInstance,
    [8] = dt_SetExtensionInstance,
    [9 ... 15] = uwp_generic_noop,
};
struct uwp_class_factory dt_factory_obj =
    { {(const struct IActivationFactoryVtbl *)dt_statics_vtbl}, {(const struct IInspectableVtbl *)dp_static_factory_comp_vtbl}, { NULL }, {(const struct IInspectableVtbl *)dt_statics_vtbl}, L"Windows.UI.Xaml.DataTemplate", { NULL } };

static const GUID IID_IXamlOptionalChangesStatics =
    { 0xedb65323, 0x1884, 0x51c9, { 0x8b, 0x79, 0x71, 0x95, 0x54, 0xde, 0x4d, 0xd9 } };

struct xoc_factory
{
    IActivationFactory IActivationFactory_iface;
    const void *vt_statics;
    struct winrt_obj core;
};

static struct xoc_factory xoc_factory_inst;

/* Phase B6: XamlOptionalChanges factory singleton on a flat winrt core
 * (FLAT|AGILE|FIXED): identity at slot 0, statics slot at vt_statics, and the
 * historical tracker/marshal declines. */
static const GUID *const xoc_factory_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry xoc_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct xoc_factory, IActivationFactory_iface ) },
    { &IID_IXamlOptionalChangesStatics, offsetof( struct xoc_factory, vt_statics ) },
};
static const struct winrt_type xoc_factory_type =
{
    "Microsoft.UI.Xaml.Settings.XamlOptionalChanges",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    xoc_factory_reject_iids,
    ARRAY_SIZE( xoc_factory_reject_iids ),
    xoc_factory_faces,
    ARRAY_SIZE( xoc_factory_faces ),
};

static HRESULT WINAPI xoc_act_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct xoc_factory *impl = CONTAINING_RECORD( iface, struct xoc_factory, IActivationFactory_iface );
    HRESULT hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr == E_NOINTERFACE) TRACE( "%s not implemented\n", debugstr_guid( iid ) );
    return hr;
}
static ULONG WINAPI xoc_act_AddRef( IActivationFactory *iface )
{
    struct xoc_factory *impl = CONTAINING_RECORD( iface, struct xoc_factory, IActivationFactory_iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI xoc_act_Release( IActivationFactory *iface )
{
    struct xoc_factory *impl = CONTAINING_RECORD( iface, struct xoc_factory, IActivationFactory_iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI xoc_act_GetIids( IActivationFactory *iface, ULONG *c, IID **i )
{
    if (!c || !i) return E_POINTER;
    *c = 0; *i = NULL; return S_OK;
}
static HRESULT WINAPI xoc_act_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    return WindowsCreateString( L"Microsoft.UI.Xaml.Settings.XamlOptionalChanges", 46, n );
}
static HRESULT WINAPI xoc_act_GetTrustLevel( IActivationFactory *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI xoc_act_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    if (out) *out = NULL;
    return E_NOTIMPL;
}
static const struct IActivationFactoryVtbl xoc_act_vtbl =
{
    xoc_act_QueryInterface, xoc_act_AddRef, xoc_act_Release,
    xoc_act_GetIids, xoc_act_GetRuntimeClassName, xoc_act_GetTrustLevel,
    xoc_act_ActivateInstance,
};

static HRESULT WINAPI xoc_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct xoc_factory *impl = CONTAINING_RECORD( iface, struct xoc_factory, vt_statics );
    HRESULT hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr == E_NOINTERFACE) TRACE( "%s not implemented\n", debugstr_guid( iid ) );
    return hr;
}
static ULONG WINAPI xoc_AddRef( void *iface )
{
    struct xoc_factory *impl = CONTAINING_RECORD( iface, struct xoc_factory, vt_statics );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI xoc_Release( void *iface )
{
    struct xoc_factory *impl = CONTAINING_RECORD( iface, struct xoc_factory, vt_statics );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI xoc_GetIids( void *iface, ULONG *c, IID **i )
{
    if (!c || !i) return E_POINTER;
    *c = 0; *i = NULL; return S_OK;
}
static HRESULT WINAPI xoc_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Microsoft.UI.Xaml.Settings.XamlOptionalChanges", 46, n );
}
static HRESULT WINAPI xoc_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI xoc_IsEnabled( void *iface, INT32 change_id, boolean *enabled )
{
    if (enabled) *enabled = TRUE;
    return S_OK;
}
static const void *xoc_vtbl[] =
{
    xoc_QueryInterface, xoc_AddRef, xoc_Release,
    xoc_GetIids, xoc_GetRuntimeClassName, xoc_GetTrustLevel,
    xoc_IsEnabled,
};
static struct xoc_factory xoc_factory_inst = { { &xoc_act_vtbl }, xoc_vtbl };
static const GUID IID_IMicaBackdropFactory =
    { 0x774379ce, 0x74bd, 0x59d4, { 0x84, 0x9d, 0xd9, 0x9c, 0x41, 0x84, 0xd8, 0x38 } };
static const GUID IID_IMicaBackdrop =
    { 0x2f9d505e, 0xf386, 0x548d, { 0x98, 0x11, 0x7e, 0xbf, 0xd2, 0x73, 0xf2, 0x91 } };
static const GUID IID_ISystemBackdrop_WinUI =
    { 0x5aeed5c4, 0x37ac, 0x5852, { 0xb7, 0x3f, 0x1b, 0x76, 0xeb, 0xc3, 0x20, 0x5f } };

struct mica_backdrop_obj
{
    const void *vtbl;
    LONG ref;
    INT32 kind;
    struct winrt_obj core;
};

/* Phase B6: MicaBackdrop dynamic object on a flat winrt core (FLAT|AGILE),
 * destroy hook frees the heap allocation; faces echo the single vtbl slot. */
static const GUID *const mica_backdrop_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry mica_backdrop_faces[] =
{
    { &IID_IMicaBackdrop, offsetof( struct mica_backdrop_obj, vtbl ) },
    { &IID_ISystemBackdrop_WinUI, offsetof( struct mica_backdrop_obj, vtbl ) },
};
static void WINAPI mica_backdrop_destroy( struct winrt_obj *obj )
{
    struct mica_backdrop_obj *impl = CONTAINING_RECORD( obj, struct mica_backdrop_obj, core );
    HeapFree( GetProcessHeap(), 0, impl );
}
static const struct winrt_type mica_backdrop_type =
{
    "Microsoft.UI.Xaml.Media.MicaBackdrop",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,
    mica_backdrop_destroy,
    mica_backdrop_reject_iids,
    ARRAY_SIZE( mica_backdrop_reject_iids ),
    mica_backdrop_faces,
    ARRAY_SIZE( mica_backdrop_faces ),
};

static HRESULT WINAPI mica_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct mica_backdrop_obj *impl = CONTAINING_RECORD( iface, struct mica_backdrop_obj, vtbl );
    HRESULT hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr == E_NOINTERFACE) TRACE( "%s not implemented\n", debugstr_guid( iid ) );
    return hr;
}
static ULONG WINAPI mica_AddRef( void *iface )
{
    struct mica_backdrop_obj *impl = CONTAINING_RECORD( iface, struct mica_backdrop_obj, vtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI mica_Release( void *iface )
{
    struct mica_backdrop_obj *impl = CONTAINING_RECORD( iface, struct mica_backdrop_obj, vtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI mica_GetIids( void *iface, ULONG *c, IID **i )
{
    if (!c || !i) return E_POINTER;
    *c = 0; *i = NULL; return S_OK;
}
static HRESULT WINAPI mica_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Microsoft.UI.Xaml.Media.MicaBackdrop", 36, n );
}
static HRESULT WINAPI mica_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI mica_get_Kind( void *iface, INT32 *kind )
{
    struct mica_backdrop_obj *impl = CONTAINING_RECORD( iface, struct mica_backdrop_obj, vtbl );
    if (kind) *kind = impl->kind;
    return S_OK;
}
static HRESULT WINAPI mica_put_Kind( void *iface, INT32 kind )
{
    struct mica_backdrop_obj *impl = CONTAINING_RECORD( iface, struct mica_backdrop_obj, vtbl );
    impl->kind = kind;
    return S_OK;
}
static const void *mica_vtbl[] =
{
    mica_QueryInterface, mica_AddRef, mica_Release,
    mica_GetIids, mica_GetRuntimeClassName, mica_GetTrustLevel,
    mica_get_Kind, mica_put_Kind,
};

struct mica_factory
{
    IActivationFactory IActivationFactory_iface;
    const void *vt_factory;
    struct winrt_obj core;
};

static struct mica_factory mica_factory_inst;

static const GUID *const mica_factory_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry mica_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct mica_factory, IActivationFactory_iface ) },
    { &IID_IMicaBackdropFactory, offsetof( struct mica_factory, vt_factory ) },
};
static const struct winrt_type mica_factory_type =
{
    "Microsoft.UI.Xaml.Media.MicaBackdrop",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    mica_factory_reject_iids,
    ARRAY_SIZE( mica_factory_reject_iids ),
    mica_factory_faces,
    ARRAY_SIZE( mica_factory_faces ),
};

static HRESULT WINAPI mica_act_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct mica_factory *impl = CONTAINING_RECORD( iface, struct mica_factory, IActivationFactory_iface );
    HRESULT hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr == E_NOINTERFACE) TRACE( "%s not implemented\n", debugstr_guid( iid ) );
    return hr;
}
static HRESULT WINAPI mica_act_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    struct mica_backdrop_obj *obj;
    if (!out) return E_POINTER;
    obj = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*obj) );
    if (!obj) return E_OUTOFMEMORY;
    obj->vtbl = mica_vtbl;
    obj->ref = 1;
    winrt_obj_init_flat_refs( &obj->core, &mica_backdrop_type, (void *)&obj->vtbl, 1 );
    *out = (IInspectable *)obj;
    return S_OK;
}
static ULONG WINAPI mica_act_AddRef( IActivationFactory *iface )
{
    struct mica_factory *impl = CONTAINING_RECORD( iface, struct mica_factory, IActivationFactory_iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI mica_act_Release( IActivationFactory *iface )
{
    struct mica_factory *impl = CONTAINING_RECORD( iface, struct mica_factory, IActivationFactory_iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI mica_act_GetIids( IActivationFactory *iface, ULONG *c, IID **i )
{
    if (!c || !i) return E_POINTER;
    *c = 0; *i = NULL; return S_OK;
}
static HRESULT WINAPI mica_act_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    return mica_GetRuntimeClassName( iface, n );
}
static HRESULT WINAPI mica_act_GetTrustLevel( IActivationFactory *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static const struct IActivationFactoryVtbl mica_act_vtbl =
{
    mica_act_QueryInterface, mica_act_AddRef, mica_act_Release,
    mica_act_GetIids, mica_act_GetRuntimeClassName, mica_act_GetTrustLevel,
    mica_act_ActivateInstance,
};

static HRESULT WINAPI mica_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct mica_factory *impl = CONTAINING_RECORD( iface, struct mica_factory, vt_factory );
    HRESULT hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr == E_NOINTERFACE) TRACE( "%s not implemented\n", debugstr_guid( iid ) );
    return hr;
}
static ULONG WINAPI mica_factory_AddRef( void *iface )
{
    struct mica_factory *impl = CONTAINING_RECORD( iface, struct mica_factory, vt_factory );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI mica_factory_Release( void *iface )
{
    struct mica_factory *impl = CONTAINING_RECORD( iface, struct mica_factory, vt_factory );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI mica_factory_CreateInstance( void *iface, void *base, void **inner, void **out )
{
    HRESULT hr;
    if (!out) return E_POINTER;
    if (base) FIXME( "non-NULL base %p\n", base );
    hr = mica_act_ActivateInstance( &mica_factory_inst.IActivationFactory_iface, (IInspectable **)out );
    if (SUCCEEDED( hr ) && inner)
    {
        *inner = *out;
        mica_AddRef( *out );
    }
    return hr;
}
static const void *mica_factory_vtbl[] =
{
    mica_factory_QueryInterface, mica_factory_AddRef, mica_factory_Release,
    xoc_GetIids, mica_GetRuntimeClassName, xoc_GetTrustLevel,
    mica_factory_CreateInstance,
};
static struct mica_factory mica_factory_inst = { { &mica_act_vtbl }, mica_factory_vtbl };
static const GUID IID_IPrintDocumentFactory_WinUI =
    { 0xc4c1bc12, 0x84d1, 0x539c, { 0xb4, 0x16, 0xd7, 0xe5, 0x4c, 0x45, 0xab, 0x58 } };
static const GUID IID_IPrintDocument_WinUI =
    { 0x1e4d1282, 0xf345, 0x5fc9, { 0xa4, 0x8b, 0xe1, 0xeb, 0xac, 0x28, 0x56, 0x21 } };

struct print_doc_obj
{
    const void *vtbl;
    const void *vt_weak_src;
    const void *vt_weak_ref;
    LONG ref;
    struct winrt_obj core;
};

static inline struct print_doc_obj *pdoc_from_ws( void *iface )
{
    return CONTAINING_RECORD( iface, struct print_doc_obj, vt_weak_src );
}
static inline struct print_doc_obj *pdoc_from_wr( void *iface )
{
    return CONTAINING_RECORD( iface, struct print_doc_obj, vt_weak_ref );
}

/* Phase B6: PrintDocument object keeps its leading vtbl/weak slot layout;
 * the winrt core sits at the tail.  Faces cover the primary document slot,
 * IWeakReferenceSource and IWeakReference (weak slot offsets preserved). */
static const GUID *const print_doc_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry print_doc_faces[] =
{
    { &IID_IPrintDocument_WinUI, offsetof( struct print_doc_obj, vtbl ) },
    { &IID_IWeakReferenceSource, offsetof( struct print_doc_obj, vt_weak_src ) },
    { &IID_IWeakReference, offsetof( struct print_doc_obj, vt_weak_ref ) },
};
static void WINAPI print_doc_destroy( struct winrt_obj *obj )
{
    struct print_doc_obj *impl = CONTAINING_RECORD( obj, struct print_doc_obj, core );
    HeapFree( GetProcessHeap(), 0, impl );
}
static const struct winrt_type print_doc_type =
{
    "Microsoft.UI.Xaml.Printing.PrintDocument",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,
    print_doc_destroy,
    print_doc_reject_iids,
    ARRAY_SIZE( print_doc_reject_iids ),
    print_doc_faces,
    ARRAY_SIZE( print_doc_faces ),
};

static HRESULT WINAPI pdoc_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct print_doc_obj *impl = CONTAINING_RECORD( iface, struct print_doc_obj, vtbl );
    HRESULT hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr == E_NOINTERFACE) TRACE( "%s not implemented\n", debugstr_guid( iid ) );
    return hr;
}
static ULONG WINAPI pdoc_AddRef( void *iface )
{
    struct print_doc_obj *impl = CONTAINING_RECORD( iface, struct print_doc_obj, vtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI pdoc_Release( void *iface )
{
    struct print_doc_obj *impl = CONTAINING_RECORD( iface, struct print_doc_obj, vtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI pdoc_ws_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct print_doc_obj *impl = pdoc_from_ws( iface );
    HRESULT hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr == E_NOINTERFACE) TRACE( "%s not implemented\n", debugstr_guid( iid ) );
    return hr;
}
static ULONG WINAPI pdoc_ws_AddRef( void *iface )
{
    return winrt_obj_addref( &pdoc_from_ws( iface )->core );
}
static ULONG WINAPI pdoc_ws_Release( void *iface )
{
    return winrt_obj_release( &pdoc_from_ws( iface )->core );
}
static HRESULT WINAPI pdoc_ws_GetWeakReference( void *iface, void **out )
{
    struct print_doc_obj *impl = pdoc_from_ws( iface );
    if (!out) return E_POINTER;
    *out = &impl->vt_weak_ref;
    winrt_obj_addref( &impl->core );
    return S_OK;
}
static const void *pdoc_ws_vtbl[] =
{
    pdoc_ws_QueryInterface, pdoc_ws_AddRef, pdoc_ws_Release, pdoc_ws_GetWeakReference,
};
static HRESULT WINAPI pdoc_wr_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct print_doc_obj *impl = pdoc_from_wr( iface );
    HRESULT hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr == E_NOINTERFACE) TRACE( "%s not implemented\n", debugstr_guid( iid ) );
    return hr;
}
static ULONG WINAPI pdoc_wr_AddRef( void *iface )
{
    return winrt_obj_addref( &pdoc_from_wr( iface )->core );
}
static ULONG WINAPI pdoc_wr_Release( void *iface )
{
    return winrt_obj_release( &pdoc_from_wr( iface )->core );
}
static HRESULT WINAPI pdoc_wr_Resolve( void *iface, REFIID iid, void **out )
{
    struct print_doc_obj *impl = pdoc_from_wr( iface );
    return winrt_obj_qi( &impl->core, &impl->vtbl, iid, out );
}
static const void *pdoc_wr_vtbl[] =
{
    pdoc_wr_QueryInterface, pdoc_wr_AddRef, pdoc_wr_Release, pdoc_wr_Resolve,
};
static HRESULT WINAPI pdoc_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Microsoft.UI.Xaml.Printing.PrintDocument", 40, n );
}
static HRESULT WINAPI pdoc_get_DocumentSource( void *iface, void **out )
{
    if (out) *out = NULL;
    return S_OK;
}
static HRESULT WINAPI pdoc_add_event( void *iface, void *h, EventRegistrationToken *t )
{
    if (t) t->value = 1;
    return S_OK;
}
static HRESULT WINAPI pdoc_remove_event( void *iface, EventRegistrationToken t ) { return S_OK; }
static HRESULT WINAPI pdoc_AddPage( void *iface, void *page ) { return S_OK; }
static HRESULT WINAPI pdoc_AddPagesComplete( void *iface ) { return S_OK; }
static HRESULT WINAPI pdoc_SetPreviewPageCount( void *iface, INT32 count, INT32 type ) { return S_OK; }
static HRESULT WINAPI pdoc_SetPreviewPage( void *iface, INT32 num, void *page ) { return S_OK; }
static HRESULT WINAPI pdoc_InvalidatePreview( void *iface ) { return S_OK; }
static const void *pdoc_vtbl[] =
{
    pdoc_QueryInterface, pdoc_AddRef, pdoc_Release,
    xoc_GetIids, pdoc_GetRuntimeClassName, xoc_GetTrustLevel,
    pdoc_get_DocumentSource,
    pdoc_add_event, pdoc_remove_event, /* Paginate */
    pdoc_add_event, pdoc_remove_event, /* GetPreviewPage */
    pdoc_add_event, pdoc_remove_event, /* AddPages */
    pdoc_AddPage, pdoc_AddPagesComplete, pdoc_SetPreviewPageCount, pdoc_SetPreviewPage, pdoc_InvalidatePreview,
};

struct pdoc_factory
{
    IActivationFactory IActivationFactory_iface;
    const void *vt_factory;
    struct winrt_obj core;
};

static struct pdoc_factory pdoc_factory_inst;

static const GUID *const pdoc_factory_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry pdoc_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct pdoc_factory, IActivationFactory_iface ) },
    { &IID_IPrintDocumentFactory_WinUI, offsetof( struct pdoc_factory, vt_factory ) },
};
static const struct winrt_type pdoc_factory_type =
{
    "Microsoft.UI.Xaml.Printing.PrintDocument",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    pdoc_factory_reject_iids,
    ARRAY_SIZE( pdoc_factory_reject_iids ),
    pdoc_factory_faces,
    ARRAY_SIZE( pdoc_factory_faces ),
};

static HRESULT WINAPI pdoc_act_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct pdoc_factory *impl = CONTAINING_RECORD( iface, struct pdoc_factory, IActivationFactory_iface );
    HRESULT hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr == E_NOINTERFACE) TRACE( "%s not implemented\n", debugstr_guid( iid ) );
    return hr;
}
static HRESULT WINAPI pdoc_act_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    struct print_doc_obj *obj;
    if (!out) return E_POINTER;
    obj = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*obj) );
    if (!obj) return E_OUTOFMEMORY;
    obj->vtbl = pdoc_vtbl;
    obj->vt_weak_src = pdoc_ws_vtbl;
    obj->vt_weak_ref = pdoc_wr_vtbl;
    obj->ref = 1;
    winrt_obj_init_flat_refs( &obj->core, &print_doc_type, (void *)&obj->vtbl, 1 );
    *out = (IInspectable *)obj;
    return S_OK;
}
static ULONG WINAPI pdoc_act_AddRef( IActivationFactory *iface )
{
    struct pdoc_factory *impl = CONTAINING_RECORD( iface, struct pdoc_factory, IActivationFactory_iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI pdoc_act_Release( IActivationFactory *iface )
{
    struct pdoc_factory *impl = CONTAINING_RECORD( iface, struct pdoc_factory, IActivationFactory_iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI pdoc_act_GetIids( IActivationFactory *iface, ULONG *c, IID **i )
{
    if (!c || !i) return E_POINTER;
    *c = 0; *i = NULL; return S_OK;
}
static HRESULT WINAPI pdoc_act_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    return pdoc_GetRuntimeClassName( iface, n );
}
static HRESULT WINAPI pdoc_act_GetTrustLevel( IActivationFactory *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static const struct IActivationFactoryVtbl pdoc_act_vtbl =
{
    pdoc_act_QueryInterface, pdoc_act_AddRef, pdoc_act_Release,
    pdoc_act_GetIids, pdoc_act_GetRuntimeClassName, pdoc_act_GetTrustLevel,
    pdoc_act_ActivateInstance,
};

static HRESULT WINAPI pdoc_factory_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct pdoc_factory *impl = CONTAINING_RECORD( iface, struct pdoc_factory, vt_factory );
    HRESULT hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr == E_NOINTERFACE) TRACE( "%s not implemented\n", debugstr_guid( iid ) );
    return hr;
}
static ULONG WINAPI pdoc_factory_AddRef( void *iface )
{
    struct pdoc_factory *impl = CONTAINING_RECORD( iface, struct pdoc_factory, vt_factory );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI pdoc_factory_Release( void *iface )
{
    struct pdoc_factory *impl = CONTAINING_RECORD( iface, struct pdoc_factory, vt_factory );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI pdoc_factory_CreateInstance( void *iface, void *base, void **inner, void **out )
{
    HRESULT hr;
    if (!out) return E_POINTER;
    if (base) FIXME( "non-NULL base %p\n", base );
    hr = pdoc_act_ActivateInstance( &pdoc_factory_inst.IActivationFactory_iface, (IInspectable **)out );
    if (SUCCEEDED( hr ) && inner)
    {
        *inner = *out;
        pdoc_AddRef( *out );
    }
    return hr;
}
static const void *pdoc_factory_vtbl[] =
{
    pdoc_factory_QueryInterface, pdoc_factory_AddRef, pdoc_factory_Release,
    xoc_GetIids, pdoc_GetRuntimeClassName, xoc_GetTrustLevel,
    pdoc_factory_CreateInstance,
};
static struct pdoc_factory pdoc_factory_inst = { { &pdoc_act_vtbl }, pdoc_factory_vtbl };

static const GUID IID_IMatrixHelperStatics_WinUI =
    { 0x5762cf6b, 0x4fb0, 0x532f, { 0x83, 0x68, 0xde, 0x96, 0x00, 0x42, 0x70, 0x1f } };

/* Phase A4a: MatrixHelper fixed-singleton factory migrated to a flat winrt
 * core.  Every served arm echoed the single interface slot; tracker/target
 * and unknown IIDs were declined without touching the combase resolver. */
struct mh_factory_obj_s
{
    IActivationFactory IActivationFactory_iface;
    struct winrt_obj core;
};
static struct mh_factory_obj_s mh_factory_obj;
static const GUID *const mh_factory_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry mh_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct mh_factory_obj_s, IActivationFactory_iface ) },
    { &IID_IInspectable, offsetof( struct mh_factory_obj_s, IActivationFactory_iface ) },
    { &IID_IMatrixHelperStatics_WinUI, offsetof( struct mh_factory_obj_s, IActivationFactory_iface ) },
};
static const struct winrt_type mh_factory_type =
{
    "Windows.UI.Xaml.Media.MatrixHelper",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    mh_factory_reject_iids,
    ARRAY_SIZE( mh_factory_reject_iids ),
    mh_factory_faces,
    ARRAY_SIZE( mh_factory_faces ),
};
static inline struct mh_factory_obj_s *mh_impl_from_iface( void *iface )
{
    return CONTAINING_RECORD( iface, struct mh_factory_obj_s, IActivationFactory_iface );
}
static HRESULT WINAPI mh_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct mh_factory_obj_s *impl = mh_impl_from_iface( iface );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI mh_AddRef( void *iface )
{
    struct mh_factory_obj_s *impl = mh_impl_from_iface( iface );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI mh_Release( void *iface )
{
    struct mh_factory_obj_s *impl = mh_impl_from_iface( iface );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI mh_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI mh_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Microsoft.UI.Xaml.Media.MatrixHelper", 36, n );
}
static HRESULT WINAPI mh_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI mh_get_Identity( void *iface, double *out )
{
    if (!out) return E_POINTER;
    out[0] = 1.0; out[1] = 0.0; out[2] = 0.0; out[3] = 1.0; out[4] = 0.0; out[5] = 0.0;
    return S_OK;
}
static HRESULT WINAPI mh_FromElements( void *iface, double m11, double m12, double m21, double m22, double ox, double oy, double *out )
{
    if (!out) return E_POINTER;
    out[0] = m11; out[1] = m12; out[2] = m21; out[3] = m22; out[4] = ox; out[5] = oy;
    return S_OK;
}
static const void *mh_statics_vtbl[8] =
{
    mh_QueryInterface, mh_AddRef, mh_Release,
    mh_GetIids, mh_GetRuntimeClassName, mh_GetTrustLevel,
    mh_get_Identity, mh_FromElements,
};
static struct mh_factory_obj_s mh_factory_obj =
{
    { (const struct IActivationFactoryVtbl *)mh_statics_vtbl },
};

/* Phase A4a: the storyboard/VSM/automation static factory singletons migrated
 * to winrt_object.h flat cores.  The cores keep FLAT|AGILE|FIXED semantics
 * (AddRef 2 / Release 1), serve the canonical activation identity through the
 * flat face table, decline Marshal/tracker IIDs in the core, and fall back to
 * uwp_cf_QI for the historical per-class statics/composable arms and tracker
 * resolver ordering.  The shared act/comp tables below copy uwp_cf_act_vtbl /
 * uwp_cf_comp_vtbl's trailing slots so activation/composable methods stay
 * identical; vth_QI keeps its catch-all statics arm. */
static struct winrt_obj sb_factory_core;
static struct winrt_obj sb_factory_winui3_core;
static struct winrt_obj auto_props_factory_core;
static struct winrt_obj feap_factory_core;
static struct winrt_obj th_factory_core;
static struct winrt_obj ap_factory_core;
static struct winrt_obj akm_factory_core;
static struct winrt_obj dt_factory_core;
static struct winrt_obj vsm_factory_core;

struct dp_factory_core_entry
{
    struct uwp_class_factory *factory;
    struct winrt_obj *core;
};
static const struct dp_factory_core_entry dp_factory_cores[] =
{
    { &sb_factory_obj, &sb_factory_core },
    { &sb_factory_winui3_obj, &sb_factory_winui3_core },
    { &auto_props_factory_obj, &auto_props_factory_core },
    { &vth_factory_obj, &vth_factory_core },
    { &feap_factory_obj, &feap_factory_core },
    { &th_factory_obj, &th_factory_core },
    { &ap_factory_obj, &ap_factory_core },
    { &akm_factory_obj, &akm_factory_core },
    { &dt_factory_obj, &dt_factory_core },
    { &vsm_factory_obj, &vsm_factory_core },
};

static const GUID *const dp_factory_reject_iids[] =
{
    &IID_IMarshal,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static const struct winrt_flat_face_entry dp_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct uwp_class_factory, IActivationFactory_iface ) },
};
static const struct winrt_type dp_factory_type =
{
    "Windows.UI.Xaml.StaticFactory",
    NULL,   /* faces: unused for flat types */
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,   /* activate */
    NULL,   /* destroy: static singleton stays allocated */
    dp_factory_reject_iids,
    ARRAY_SIZE( dp_factory_reject_iids ),
    dp_factory_faces,
    ARRAY_SIZE( dp_factory_faces ),
};

static struct winrt_obj *dp_factory_core( struct uwp_class_factory *f )
{
    size_t i;
    if (!f) return NULL;
    for (i = 0; i < ARRAY_SIZE(dp_factory_cores); i++)
        if (dp_factory_cores[i].factory == f) return dp_factory_cores[i].core;
    return NULL;
}

HRESULT WINAPI dp_cf_QI( IActivationFactory *iface, REFIID iid, void **out )
{
    struct uwp_class_factory *f = uwp_cf_from_any( iface );
    struct winrt_obj *core = dp_factory_core( f );
    HRESULT hr;

    if (!out) return E_POINTER;
    /* The composable/act-composable faces of VisualTreeHelper keep the
       historical uwp_cf_QI dispatch (canonical identity at the activation
       slot); only its activation/statics vth_vtbl faces use the flat core. */
    if (f == &vth_factory_obj &&
        ((void *)iface == (void *)&f->IComposableFactory_iface ||
         (void *)iface == (void *)&f->IComposableFactoryAct_iface))
        return uwp_cf_QI( iface, iid, out );
    if (!core) return uwp_cf_QI( iface, iid, out );
    hr = winrt_obj_qi( core, iface, iid, out );
    if (hr != E_NOINTERFACE) return hr;
    return uwp_cf_QI( iface, iid, out );
}

ULONG WINAPI dp_cf_AddRef( IActivationFactory *iface )
{
    struct winrt_obj *core = dp_factory_core( uwp_cf_from_any( iface ) );
    if (!core) return uwp_cf_AddRef( iface );
    return winrt_obj_addref( core );
}

ULONG WINAPI dp_cf_Release( IActivationFactory *iface )
{
    struct winrt_obj *core = dp_factory_core( uwp_cf_from_any( iface ) );
    if (!core) return uwp_cf_Release( iface );
    return winrt_obj_release( core );
}

HRESULT WINAPI dp_cf_GetIids( IActivationFactory *iface, ULONG *cnt, IID **iids )
{
    if (cnt) *cnt = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

HRESULT WINAPI dp_cf_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name )
{
    struct uwp_class_factory *f = uwp_cf_from_any( iface );
    const WCHAR *cls = f ? f->class_name : L"Windows.UI.Xaml.FrameworkElement";
    return WindowsCreateString( cls, wcslen(cls), name );
}

HRESULT WINAPI dp_cf_GetTrustLevel( IActivationFactory *iface, TrustLevel *lvl )
{
    if (lvl) *lvl = BaseTrust;
    return S_OK;
}

const void *dp_static_factory_act_vtbl[16];
const void *dp_static_factory_comp_vtbl[64];

void dp_storyboard_objects_init( void )
{
    memcpy( dp_static_factory_act_vtbl, uwp_cf_act_vtbl, sizeof(dp_static_factory_act_vtbl) );
    dp_static_factory_act_vtbl[0] = dp_cf_QI;
    dp_static_factory_act_vtbl[1] = dp_cf_AddRef;
    dp_static_factory_act_vtbl[2] = dp_cf_Release;
    dp_static_factory_act_vtbl[3] = dp_cf_GetIids;
    dp_static_factory_act_vtbl[4] = dp_cf_GetRuntimeClassName;
    dp_static_factory_act_vtbl[5] = dp_cf_GetTrustLevel;

    memcpy( dp_static_factory_comp_vtbl, uwp_cf_comp_vtbl, sizeof(dp_static_factory_comp_vtbl) );
    dp_static_factory_comp_vtbl[0] = dp_cf_QI;
    dp_static_factory_comp_vtbl[1] = dp_cf_AddRef;
    dp_static_factory_comp_vtbl[2] = dp_cf_Release;
    dp_static_factory_comp_vtbl[3] = dp_cf_GetIids;
    dp_static_factory_comp_vtbl[4] = dp_cf_GetRuntimeClassName;
    dp_static_factory_comp_vtbl[5] = dp_cf_GetTrustLevel;

    winrt_obj_init_flat_refs( &sb_factory_core, &dp_factory_type,
                              (void *)&sb_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &sb_factory_winui3_core, &dp_factory_type,
                              (void *)&sb_factory_winui3_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &auto_props_factory_core, &dp_factory_type,
                              (void *)&auto_props_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &feap_factory_core, &dp_factory_type,
                              (void *)&feap_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &th_factory_core, &dp_factory_type,
                              (void *)&th_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &ap_factory_core, &dp_factory_type,
                              (void *)&ap_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &akm_factory_core, &dp_factory_type,
                              (void *)&akm_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &dt_factory_core, &dp_factory_type,
                              (void *)&dt_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &vsm_factory_core, &dp_factory_type,
                              (void *)&vsm_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &vth_factory_core, &vth_factory_type,
                              (void *)&vth_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &mh_factory_obj.core, &mh_factory_type,
                              (void *)&mh_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &xoc_factory_inst.core, &xoc_factory_type,
                              (void *)&xoc_factory_inst.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &mica_factory_inst.core, &mica_factory_type,
                              (void *)&mica_factory_inst.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &pdoc_factory_inst.core, &pdoc_factory_type,
                              (void *)&pdoc_factory_inst.IActivationFactory_iface, 1 );
}

/* Phase B6 test hook: expose runtime auxiliary objects for QI/lifetime tests.
 * kind 0 peer (arg1 optional target element), 1 mica instance, 2 printdoc
 * instance, 3 xoc factory, 4 mica factory, 5 printdoc factory. */
void * WINAPI uwp_test_storyboard_aux_objects( long kind, void *arg1, void *arg2 )
{
    (void)arg2;
    switch (kind)
    {
    case 0:
        {
            struct uwp_auto_peer *peer = uwp_auto_peer_create( (struct uwp_element *)arg1 );
            return peer ? (void *)&peer->lpVtbl : NULL;
        }
    case 1:
        {
            IInspectable *inst = NULL;
            if (FAILED( mica_act_ActivateInstance( &mica_factory_inst.IActivationFactory_iface, &inst ) )) return NULL;
            return inst;
        }
    case 2:
        {
            IInspectable *inst = NULL;
            if (FAILED( pdoc_act_ActivateInstance( &pdoc_factory_inst.IActivationFactory_iface, &inst ) )) return NULL;
            return inst;
        }
    case 3: return &xoc_factory_inst.IActivationFactory_iface;
    case 4: return &mica_factory_inst.IActivationFactory_iface;
    case 5: return &pdoc_factory_inst.IActivationFactory_iface;
    default: return NULL;
    }
}

/* Phase E4 close-out: static factory table entries and pointer-range identity
 * remain unchanged; DllGetActivationFactory token dispatch is descriptor
 * driven in main.c and preserves every arm/alias/WinUI3 gate. */
const struct xaml_static_factory xaml_static_factories[] =
{
    { L"Windows.UI.Xaml.ThicknessHelper",                                (IActivationFactory *)&th_factory_obj.IActivationFactory_iface },
    { L"Microsoft.UI.Xaml.ThicknessHelper",                              (IActivationFactory *)&th_factory_obj.IActivationFactory_iface },
    { L"Windows.UI.Xaml.Media.MatrixHelper",                             (IActivationFactory *)&mh_factory_obj.IActivationFactory_iface },
    { L"Microsoft.UI.Xaml.Media.MatrixHelper",                           (IActivationFactory *)&mh_factory_obj.IActivationFactory_iface },
    { L"Windows.UI.Xaml.Automation.Peers.AutomationPeer",                (IActivationFactory *)&ap_factory_obj.IActivationFactory_iface },
    { L"Microsoft.UI.Xaml.Automation.Peers.AutomationPeer",              (IActivationFactory *)&ap_factory_obj.IActivationFactory_iface },
    { L"Windows.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer",(IActivationFactory *)&feap_factory_obj.IActivationFactory_iface },
    { L"Microsoft.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer",(IActivationFactory *)&feap_factory_obj.IActivationFactory_iface },
    { L"Windows.UI.Xaml.Media.SolidColorBrush",                          (IActivationFactory *)&scb_factory_obj.IActivationFactory_iface },
    { L"Microsoft.UI.Xaml.Media.SolidColorBrush",                        (IActivationFactory *)&scb_factory_obj.IActivationFactory_iface },
    { L"Windows.UI.Xaml.Markup.XamlBindingHelper",                       (IActivationFactory *)&xbh_factory_obj },
    { L"Microsoft.UI.Xaml.Markup.XamlBindingHelper",                     (IActivationFactory *)&xbh_factory_obj },
    { L"Windows.UI.Xaml.Markup.XamlReader",                              (IActivationFactory *)&xbh_factory_obj },
    { L"Microsoft.UI.Xaml.Markup.XamlReader",                            (IActivationFactory *)&xbh_factory_obj },
    { L"Windows.UI.Xaml.VisualStateManager",                             (IActivationFactory *)&vsm_factory_obj.IActivationFactory_iface },
    { L"Microsoft.UI.Xaml.VisualStateManager",                           (IActivationFactory *)&vsm_factory_obj.IActivationFactory_iface },
    { L"Microsoft.UI.Xaml.Settings.XamlOptionalChanges",                 &xoc_factory_inst.IActivationFactory_iface },
    { L"Microsoft.UI.Xaml.Media.MicaBackdrop",                           &mica_factory_inst.IActivationFactory_iface },
    { L"Microsoft.UI.Xaml.Printing.PrintDocument",                       &pdoc_factory_inst.IActivationFactory_iface },
    { L"Windows.UI.Xaml.Media.VisualTreeHelper",                         (IActivationFactory *)&vth_factory_obj.IActivationFactory_iface },
    { L"Microsoft.UI.Xaml.Media.VisualTreeHelper",                       (IActivationFactory *)&vth_factory_obj.IActivationFactory_iface },
    { L"Windows.UI.Xaml.Automation.AutomationProperties",                (IActivationFactory *)&auto_props_factory_obj.IActivationFactory_iface },
    { L"Microsoft.UI.Xaml.Automation.AutomationProperties",              (IActivationFactory *)&auto_props_factory_obj.IActivationFactory_iface },
    { L"Windows.UI.Xaml.Controls.ToolTipService",                        (IActivationFactory *)&auto_props_factory_obj.IActivationFactory_iface },
    { L"Windows.UI.Xaml.Media.Animation.Storyboard",                     (IActivationFactory *)&sb_factory_obj.IActivationFactory_iface },
    { L"Microsoft.UI.Xaml.Media.Animation.Storyboard",                   (IActivationFactory *)&sb_factory_winui3_obj.IActivationFactory_iface },
    { L"Windows.UI.Xaml.Input.AccessKeyManager",                         (IActivationFactory *)&akm_factory_obj.IActivationFactory_iface },
    { L"Microsoft.UI.Xaml.Input.AccessKeyManager",                       (IActivationFactory *)&akm_factory_obj.IActivationFactory_iface },
    { L"Windows.UI.Xaml.DataTemplate",                                   (IActivationFactory *)&dt_factory_obj.IActivationFactory_iface },
    { L"Microsoft.UI.Xaml.DataTemplate",                                 (IActivationFactory *)&dt_factory_obj.IActivationFactory_iface },
};
const size_t xaml_static_factories_count = ARRAY_SIZE( xaml_static_factories );


const struct xaml_static_factory *xaml_factory_hash[XAML_FACTORY_HASH_SIZE];
INIT_ONCE xaml_factory_hash_once = INIT_ONCE_STATIC_INIT;

UINT32 WINAPI uwp_test_static_factory_count( void )
{
    return (UINT32)xaml_static_factories_count;
}

IActivationFactory * WINAPI uwp_test_static_factory_entry( UINT32 index )
{
    if (index >= xaml_static_factories_count) return NULL;
    return xaml_static_factories[index].factory;
}

const WCHAR * WINAPI uwp_test_static_factory_name( UINT32 index )
{
    if (index >= xaml_static_factories_count) return NULL;
    return xaml_static_factories[index].name;
}
