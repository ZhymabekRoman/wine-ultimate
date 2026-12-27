/* WinRT Windows.UI.Xaml FrameworkElement Data Binding & Command Helpers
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

static IInspectable *uwp_resolve_binding_path( IInspectable *src, const WCHAR *path )
{
    void *app_outer = uwp_get_app_outer();
    void *provider = NULL;
    IInspectable *cur = src;
    BOOL cur_owned = FALSE;
    const WCHAR *p = path;

    if (!src || !path || !path[0] || !app_outer) return NULL;
    if (FAILED(uwp_qi_metadata_provider( app_outer, &provider )) || !provider)
        return NULL;

    __TRY
    {
        while (cur && p && *p)
        {
            const WCHAR *dot = uwp_wstr_chr( p, L'.' );
            size_t seg_len = dot ? (size_t)(dot - p) : wcslen( p );
            HSTRING h_cls = NULL, h_prop = NULL;
            IInspectable *next = NULL;

            if (seg_len > 0 && SUCCEEDED(IInspectable_GetRuntimeClassName( cur, &h_cls )) && h_cls)
            {
                const WCHAR *cls_name = WindowsGetStringRawBuffer( h_cls, NULL );
                if (cls_name && cls_name[0])
                {
                    struct xaml_type *xt = uwp_provider_get_xaml_type_cached( (struct xaml_metadata_provider *)provider, cls_name );
                    if (xt && xt->lpVtbl->GetMember && SUCCEEDED(WindowsCreateString( p, (UINT32)seg_len, &h_prop )))
                    {
                        struct xaml_member *xm = NULL;
                        if (SUCCEEDED(xt->lpVtbl->GetMember( xt, h_prop, &xm )) && xm)
                        {
                            if (xm->lpVtbl->GetValue)
                                xm->lpVtbl->GetValue( xm, cur, &next );
                            IUnknown_Release( (IUnknown *)xm );
                        }
                        WindowsDeleteString( h_prop );
                        h_prop = NULL;
                    }
                }
                WindowsDeleteString( h_cls );
                h_cls = NULL;
            }
            if (!next && seg_len > 0)
            {
                void *cpp = NULL;
                if (SUCCEEDED(IInspectable_QueryInterface( cur, &IID_ICustomPropertyProvider_UWP, &cpp )) && cpp)
                {
                    const struct abi_custom_property_provider *acpp = (const struct abi_custom_property_provider *)cpp;
                    if (acpp->lpVtbl->GetCustomProperty && SUCCEEDED(WindowsCreateString( p, (UINT32)seg_len, &h_prop )) && h_prop)
                    {
                        void *cp = NULL;
                        if (SUCCEEDED(acpp->lpVtbl->GetCustomProperty( cpp, h_prop, &cp )) && cp)
                        {
                            const struct abi_custom_property *acp = (const struct abi_custom_property *)cp;
                            if (acp->lpVtbl->GetValue)
                                acp->lpVtbl->GetValue( cp, cur, &next );
                            IUnknown_Release( (IUnknown *)cp );
                        }
                        WindowsDeleteString( h_prop );
                        h_prop = NULL;
                    }
                    if (!next && acpp->lpVtbl->get_Type)
                    {
                        TypeName tn = {0};
                        if (SUCCEEDED(acpp->lpVtbl->get_Type( cpp, &tn )) && tn.Name)
                        {
                            WCHAR tcls[256] = {0};
                            WCHAR *comma;
                            const WCHAR *raw = WindowsGetStringRawBuffer( tn.Name, NULL );
                            if (raw) lstrcpynW( tcls, raw, ARRAY_SIZE(tcls) );
                            comma = uwp_wstr_chr( tcls, ',' );
                            if (comma) *comma = 0;
                            if (tcls[0])
                            {
                                struct xaml_type *xt = uwp_provider_get_xaml_type_cached( (struct xaml_metadata_provider *)provider, tcls );
                                if (xt && xt->lpVtbl->GetMember && SUCCEEDED(WindowsCreateString( p, (UINT32)seg_len, &h_prop )) && h_prop)
                                {
                                    struct xaml_member *xm = NULL;
                                    if (SUCCEEDED(xt->lpVtbl->GetMember( xt, h_prop, &xm )) && xm)
                                    {
                                        if (xm->lpVtbl->GetValue)
                                            xm->lpVtbl->GetValue( xm, cur, &next );
                                        IUnknown_Release( (IUnknown *)xm );
                                    }
                                    WindowsDeleteString( h_prop );
                                    h_prop = NULL;
                                }
                            }
                            WindowsDeleteString( tn.Name );
                        }
                    }
                    IUnknown_Release( (IUnknown *)cpp );
                }
            }
            if (cur_owned) IInspectable_Release( cur );
            cur = next;
            cur_owned = (cur != NULL);
            p = dot ? dot + 1 : NULL;
        }
    }
    __EXCEPT_ALL
    {
        if (cur_owned && cur) IInspectable_Release( cur );
        cur = NULL;
        cur_owned = FALSE;
    }
    __ENDTRY;

    IUnknown_Release( (IUnknown *)provider );
    return cur_owned ? cur : NULL;
}

void uwp_update_binding_source( IInspectable *src, const WCHAR *path, IInspectable *new_val )
{
    void *app_outer = uwp_get_app_outer();
    void *provider = NULL;
    IInspectable *cur = src;
    BOOL cur_owned = FALSE;
    const WCHAR *last_dot;
    const WCHAR *leaf = path;

    if (!src || !path || !path[0] || !app_outer) return;
    last_dot = wcsrchr( path, L'.' );
    if (last_dot)
    {
        WCHAR prefix[128] = {0};
        size_t plen = (size_t)(last_dot - path);
        if (plen >= ARRAY_SIZE(prefix)) plen = ARRAY_SIZE(prefix) - 1;
        memcpy( prefix, path, plen * sizeof(WCHAR) );
        prefix[plen] = 0;
        cur = uwp_resolve_binding_path( src, prefix );
        if (!cur) return;
        cur_owned = TRUE;
        leaf = last_dot + 1;
    }
    if (!leaf[0])
    {
        if (cur_owned && cur) IInspectable_Release( cur );
        return;
    }
    if (SUCCEEDED(uwp_qi_metadata_provider( app_outer, &provider )) && provider)
    {
        __TRY
        {
            HSTRING h_cls = NULL, h_prop = NULL;
            BOOL updated = FALSE;
            if (SUCCEEDED(IInspectable_GetRuntimeClassName( cur, &h_cls )) && h_cls)
            {
                const WCHAR *cls_name = WindowsGetStringRawBuffer( h_cls, NULL );
                if (cls_name && cls_name[0])
                {
                    struct xaml_type *xt = uwp_provider_get_xaml_type_cached( (struct xaml_metadata_provider *)provider, cls_name );
                    if (xt && xt->lpVtbl->GetMember && SUCCEEDED(WindowsCreateString( leaf, (UINT32)wcslen( leaf ), &h_prop )))
                    {
                        struct xaml_member *xm = NULL;
                        if (SUCCEEDED(xt->lpVtbl->GetMember( xt, h_prop, &xm )) && xm)
                        {
                            if (xm->lpVtbl->SetValue)
                            {
                                xm->lpVtbl->SetValue( xm, cur, new_val );
                                updated = TRUE;
                            }
                            IUnknown_Release( (IUnknown *)xm );
                        }
                        WindowsDeleteString( h_prop );
                        h_prop = NULL;
                    }
                }
                WindowsDeleteString( h_cls );
                h_cls = NULL;
            }
            if (!updated)
            {
                void *cpp = NULL;
                if (SUCCEEDED(IInspectable_QueryInterface( cur, &IID_ICustomPropertyProvider_UWP, &cpp )) && cpp)
                {
                    const struct abi_custom_property_provider *acpp = (const struct abi_custom_property_provider *)cpp;
                    if (acpp->lpVtbl->GetCustomProperty && SUCCEEDED(WindowsCreateString( leaf, (UINT32)wcslen( leaf ), &h_prop )) && h_prop)
                    {
                        void *cp = NULL;
                        if (SUCCEEDED(acpp->lpVtbl->GetCustomProperty( cpp, h_prop, &cp )) && cp)
                        {
                            const struct abi_custom_property *acp = (const struct abi_custom_property *)cp;
                            if (acp->lpVtbl->SetValue)
                            {
                                acp->lpVtbl->SetValue( cp, cur, new_val );
                                updated = TRUE;
                            }
                            IUnknown_Release( (IUnknown *)cp );
                        }
                        WindowsDeleteString( h_prop );
                        h_prop = NULL;
                    }
                    if (!updated && acpp->lpVtbl->get_Type)
                    {
                        TypeName tn = {0};
                        if (SUCCEEDED(acpp->lpVtbl->get_Type( cpp, &tn )) && tn.Name)
                        {
                            WCHAR tcls[256] = {0};
                            WCHAR *comma;
                            const WCHAR *raw = WindowsGetStringRawBuffer( tn.Name, NULL );
                            if (raw) lstrcpynW( tcls, raw, ARRAY_SIZE(tcls) );
                            comma = uwp_wstr_chr( tcls, ',' );
                            if (comma) *comma = 0;
                            if (tcls[0])
                            {
                                struct xaml_type *xt = uwp_provider_get_xaml_type_cached( (struct xaml_metadata_provider *)provider, tcls );
                                if (xt && xt->lpVtbl->GetMember && SUCCEEDED(WindowsCreateString( leaf, (UINT32)wcslen( leaf ), &h_prop )) && h_prop)
                                {
                                    struct xaml_member *xm = NULL;
                                    if (SUCCEEDED(xt->lpVtbl->GetMember( xt, h_prop, &xm )) && xm)
                                    {
                                        if (xm->lpVtbl->SetValue)
                                            xm->lpVtbl->SetValue( xm, cur, new_val );
                                        IUnknown_Release( (IUnknown *)xm );
                                    }
                                    WindowsDeleteString( h_prop );
                                    h_prop = NULL;
                                }
                            }
                            WindowsDeleteString( tn.Name );
                        }
                    }
                    IUnknown_Release( (IUnknown *)cpp );
                }
            }
        }
        __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
        __ENDTRY;
        IUnknown_Release( (IUnknown *)provider );
    }
    if (cur_owned && cur) IInspectable_Release( cur );
}

void uwp_refresh_element_bindings( struct uwp_element *el )
{
    int i;
    if (!el) return;
    for (i = 0; i < el->dc_bound_dp_cnt; i++)
    {
        if (el->dc_bound_dps[i].dp)
            uwp_apply_binding( el, el->dc_bound_dps[i].dp, el->dc_bound_dps[i].binding );
    }
    if (el->children_coll)
    {
        struct uwp_vec_view *v = CONTAINING_RECORD( el->children_coll, struct uwp_vec_view, IInspectable_iface );
        unsigned int k;
        for (k = 0; v && k < v->count; k++)
        {
            struct uwp_element *ch = uwp_elem_from_any( v->items[k] );
            if (ch && ch != el)
                uwp_refresh_element_bindings( ch );
        }
    }
}

void uwp_eval_xaml_binding( struct uwp_element *tel, const WCHAR *owner_cls,
                                   const WCHAR *prop_name, const WCHAR *path, IInspectable *src )
{
    IInspectable *target;
    void *app_outer = uwp_get_app_outer();
    if (!tel || !owner_cls || !owner_cls[0] || !prop_name || !prop_name[0] || !src || !app_outer) return;
    target = tel->outer ? tel->outer : &tel->IInspectable_iface;
    if (!path || !path[0])
    {
        uwp_set_custom_xaml_member_obj( app_outer, owner_cls, prop_name, target, src );
    }
    else
    {
        IInspectable *resolved = uwp_resolve_binding_path( src, path );
        if (resolved)
        {
            uwp_set_custom_xaml_member_obj( app_outer, owner_cls, prop_name, target, resolved );
            IInspectable_Release( resolved );
        }
    }
}

void uwp_add_xaml_binding( struct uwp_element *tel, const WCHAR *owner_cls,
                           const WCHAR *prop_name, struct uwp_element *bel )
{
    WCHAR path_buf[128] = { 0 };
    IInspectable *src = NULL;

    if (!tel || !owner_cls || !owner_cls[0] || !prop_name || !prop_name[0]) return;
    if (bel && bel->tag)
    {
        void *pp = NULL;
        if (SUCCEEDED(IInspectable_QueryInterface( bel->tag, &IID_IPropertyPath_UWP, &pp )) && pp)
        {
            const struct abi_property_path *app = (const struct abi_property_path *)pp;
            HSTRING h_path = NULL;
            if (app->lpVtbl->get_Path && SUCCEEDED(app->lpVtbl->get_Path( pp, &h_path )) && h_path)
            {
                const WCHAR *raw = WindowsGetStringRawBuffer( h_path, NULL );
                if (raw) lstrcpynW( path_buf, raw, ARRAY_SIZE(path_buf) );
                WindowsDeleteString( h_path );
            }
            IUnknown_Release( (IUnknown *)pp );
        }
    }
    if (!path_buf[0] && uwp_has_text( bel ))
        lstrcpynW( path_buf, uwp_elem_text( bel ), ARRAY_SIZE(path_buf) );

    if (bel && bel->data_context)
    {
        src = bel->data_context;
    }
    else
    {
        struct uwp_element *anc;
        if (xaml_vec_grow( (void **)&tel->xaml_bindings, &tel->xaml_binding_cap,
                           tel->xaml_binding_cnt + 1, sizeof(*tel->xaml_bindings), 8 ))
        {
            int idx = tel->xaml_binding_cnt++;
            lstrcpynW( tel->xaml_bindings[idx].owner_cls, owner_cls, ARRAY_SIZE(tel->xaml_bindings[idx].owner_cls) );
            lstrcpynW( tel->xaml_bindings[idx].prop_name, prop_name, ARRAY_SIZE(tel->xaml_bindings[idx].prop_name) );
            lstrcpynW( tel->xaml_bindings[idx].path, path_buf, ARRAY_SIZE(tel->xaml_bindings[idx].path) );
            tel->xaml_bindings[idx].source = NULL;
        }
        for (anc = tel; anc; anc = anc->parent)
            if (anc->data_context) { src = anc->data_context; break; }
    }

    if (src)
        uwp_eval_xaml_binding( tel, owner_cls, prop_name, path_buf, src );
}

struct uwp_binding_sub
{
    struct uwp_element *tel;
    void *dp;
    void *src_unk;
    IInspectable *src;
    WCHAR path[128];
};

struct uwp_npc_source
{
    void *src_unk;
    IInspectable *npc;
    EventRegistrationToken tok;
};

static struct uwp_binding_sub *g_binding_subs = NULL;
static int g_binding_sub_cnt = 0, g_binding_sub_cap = 0;
static struct uwp_npc_source *g_npc_sources = NULL;
static int g_npc_src_cnt = 0, g_npc_src_cap = 0;
static SRWLOCK g_binding_sub_lock = SRWLOCK_INIT;

static void *uwp_canonical_unk( IInspectable *obj )
{
    IUnknown *u = NULL;
    if (!obj) return NULL;
    if (SUCCEEDED(IInspectable_QueryInterface( obj, &IID_IUnknown, (void **)&u )) && u)
    {
        IUnknown_Release( u );
        return u;
    }
    return obj;
}

IInspectable *uwp_invoke_value_converter( struct uwp_element *bel, IInspectable *val,
                                          const WCHAR *dp_name, BOOL convert_back )
{
    static const GUID IID_IValueConverter_Real_UWP =
        { 0xe6f2fef0, 0x0712, 0x487f, { 0xb3, 0x13, 0xf3, 0x00, 0xb8, 0xd7, 0x9a, 0xa1 } };
    void *conv = NULL;
    IInspectable *res = NULL;
    TypeName tn = {0};
    HSTRING h_type = NULL, h_lang = NULL;
    const WCHAR *tname = L"Object";
    INT32 tkind = 0;

    if (!bel || !bel->style_anim || !bel->style_anim->converter) return NULL;
    if (FAILED(IInspectable_QueryInterface( bel->style_anim->converter, &IID_IValueConverter_Real_UWP, &conv )) || !conv)
    {
        if (FAILED(IInspectable_QueryInterface( bel->style_anim->converter, &IID_IValueConverter_UWP, &conv )) || !conv)
        {
            if (FAILED(IInspectable_QueryInterface( bel->style_anim->converter, &IID_IValueConverter_WinUI, &conv )) || !conv)
                return NULL;
        }
    }
    if (dp_name && dp_name[0])
    {
        switch (uwp_dp_name_id( dp_name ))
        {
        case UWP_DPID_Visibility:
            tname = L"Windows.UI.Xaml.Visibility"; tkind = 1;
            break;
        case UWP_DPID_IsEnabled:
        case UWP_DPID_IsChecked:
        case UWP_DPID_IsActive:
        case UWP_DPID_IsSelected:
            tname = L"Boolean"; tkind = 0;
            break;
        case UWP_DPID_Text:
            tname = L"String"; tkind = 0;
            break;
        default:
            break;
        }
    }
    WindowsCreateString( tname, (UINT32)wcslen( tname ), &h_type );
    tn.Name = h_type;
    tn.Kind = tkind;
    if (bel->style_anim->converter_lang[0])
        WindowsCreateString( bel->style_anim->converter_lang, (UINT32)wcslen( bel->style_anim->converter_lang ), &h_lang );

    __TRY
    {
        const struct abi_value_converter *avc = (const struct abi_value_converter *)conv;
        HRESULT hr = convert_back
            ? (avc->lpVtbl->ConvertBack ? avc->lpVtbl->ConvertBack( conv, val, tn, bel->style_anim->converter_param, h_lang, &res ) : E_NOTIMPL)
            : (avc->lpVtbl->Convert ? avc->lpVtbl->Convert( conv, val, tn, bel->style_anim->converter_param, h_lang, &res ) : E_NOTIMPL);
        if (FAILED(hr) && res) { IInspectable_Release( res ); res = NULL; }
    }
    __EXCEPT_ALL
    {
        res = NULL;
    }
    __ENDTRY;

    if (h_type) WindowsDeleteString( h_type );
    if (h_lang) WindowsDeleteString( h_lang );
    IUnknown_Release( (IUnknown *)conv );
    return res;
}

struct uwp_cmd_can_exec_handler
{
    const void *vtbl;
    LONG ref;                    /* layout slot kept; core.refs owns lifetime */
    IWeakReference *weak_btn;
    struct winrt_obj core;
};
static const GUID IID_EventHandler_UWP =
    { 0x9de1c535, 0x6ae1, 0x11e0, { 0x84, 0xe1, 0x18, 0xa9, 0x05, 0xbc, 0xc5, 0x3f } };
static const GUID *const cmd_ce_reject_iids[] =
{
    &IID_IInspectable,
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerTarget_UWP,
    &IID_IReferenceTrackerTarget_UWP2,
};
static void WINAPI cmd_ce_destroy( struct winrt_obj *obj )
{
    struct uwp_cmd_can_exec_handler *h = CONTAINING_RECORD( obj, struct uwp_cmd_can_exec_handler, core );
    if (h->weak_btn) IWeakReference_Release( h->weak_btn );
    free( h );
}
static const struct winrt_flat_face_entry cmd_ce_faces[] =
{
    { &IID_IEventHandler_IInspectable, offsetof( struct uwp_cmd_can_exec_handler, vtbl ) },
    { &IID_EventHandler_UWP, offsetof( struct uwp_cmd_can_exec_handler, vtbl ) },
};
static const struct winrt_type cmd_ce_type =
{
    "Windows.UI.Xaml.EventHandler",
    NULL, 0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, cmd_ce_destroy,
    cmd_ce_reject_iids, ARRAY_SIZE( cmd_ce_reject_iids ),
    cmd_ce_faces, ARRAY_SIZE( cmd_ce_faces ),
};
static HRESULT WINAPI cmd_ce_QI( void *iface, REFIID iid, void **out )
{
    struct uwp_cmd_can_exec_handler *h = CONTAINING_RECORD( iface, struct uwp_cmd_can_exec_handler, vtbl );
    return winrt_obj_qi( &h->core, iface, iid, out );
}
static ULONG WINAPI cmd_ce_AddRef( void *iface )
{
    struct uwp_cmd_can_exec_handler *h = CONTAINING_RECORD( iface, struct uwp_cmd_can_exec_handler, vtbl );
    return winrt_obj_addref( &h->core );
}
static ULONG WINAPI cmd_ce_Release( void *iface )
{
    struct uwp_cmd_can_exec_handler *h = CONTAINING_RECORD( iface, struct uwp_cmd_can_exec_handler, vtbl );
    return winrt_obj_release( &h->core );
}
static HRESULT WINAPI cmd_ce_Invoke( void *iface, void *sender, void *args )
{
    struct uwp_cmd_can_exec_handler *h = iface;
    IInspectable *obj = NULL;
    if (h && h->weak_btn && SUCCEEDED(IWeakReference_Resolve( h->weak_btn, &IID_IInspectable, &obj )) && obj)
    {
        struct uwp_element *btn = uwp_elem_from_any( obj );
        if (btn) uwp_sync_command_can_execute( btn );
        IInspectable_Release( obj );
    }
    return S_OK;
}
static const void *g_cmd_ce_vtbl[] = { cmd_ce_QI, cmd_ce_AddRef, cmd_ce_Release, cmd_ce_Invoke };

void * WINAPI uwp_test_cmd_handler( void *weak )
{
    struct uwp_cmd_can_exec_handler *h = calloc( 1, sizeof(*h) );
    if (!h) return NULL;
    h->vtbl = g_cmd_ce_vtbl;
    winrt_obj_init_flat_refs( &h->core, &cmd_ce_type, (void *)&h->vtbl, 1 );
    h->weak_btn = (IWeakReference *)weak;
    return (void *)h;
}

void uwp_sync_command_can_execute( struct uwp_element *btn )
{
    void *cmd_iface = NULL;
    HRESULT qhr;
    struct uwp_style_anim_ext *sa;
    if (!btn || !btn->command) return;
    qhr = IInspectable_QueryInterface( btn->command, &IID_ICommand_UWP, &cmd_iface );
    if (FAILED(qhr)) qhr = IInspectable_QueryInterface( btn->command, &IID_ICommand_UWP2, &cmd_iface );
    if (FAILED(qhr) || !cmd_iface) return;
    sa = uwp_elem_ensure_style_anim( btn );
    if (sa && !sa->cmd_can_exec_handler)
    {
        IWeakReference *wr = NULL;
        if (SUCCEEDED(btn->IWeakReferenceSource_iface.lpVtbl->GetWeakReference( &btn->IWeakReferenceSource_iface, &wr )) && wr)
        {
            struct uwp_cmd_can_exec_handler *h = calloc( 1, sizeof(*h) );
            if (h)
            {
                const struct abi_command_full *acf = (const struct abi_command_full *)cmd_iface;
                h->vtbl = g_cmd_ce_vtbl;
                winrt_obj_init_flat_refs( &h->core, &cmd_ce_type, (void *)&h->vtbl, 1 );
                h->weak_btn = wr;
                sa->cmd_can_exec_handler = (IInspectable *)h;
                if (acf->lpVtbl->add_CanExecuteChanged)
                {
                    __TRY { acf->lpVtbl->add_CanExecuteChanged( cmd_iface, h, &sa->cmd_can_exec_tok ); }
                    __EXCEPT_ALL {}
                    __ENDTRY;
                }
            }
            else
                IWeakReference_Release( wr );
        }
    }
    {
        const struct abi_command_full *acf = (const struct abi_command_full *)cmd_iface;
        boolean can = TRUE;
        HRESULT chr = E_FAIL;
        if (acf->lpVtbl->CanExecute)
        {
            __TRY { chr = acf->lpVtbl->CanExecute( cmd_iface, btn->command_param, &can ); }
            __EXCEPT_ALL { chr = E_FAIL; }
            __ENDTRY;
        }
        if (SUCCEEDED(chr))
        {
            boolean ne = can ? TRUE : FALSE;
            if (btn->is_enabled != ne)
            {
                btn->is_enabled = ne;
                uwp_invalidate_window();
            }
        }
    }
    IUnknown_Release( (IUnknown *)cmd_iface );
}

/* Table-driven IID dispatch (wine/winrt_object.h).  The fixed singleton
 * handler historically declined IInspectable and the combase tracker face;
 * both stay in reject_iids.  Fixed refs keep AddRef 2 / Release 1. */
struct binding_npc_handler_obj
{
    const void *vtbl;
    struct winrt_obj core;
};
static const struct winrt_flat_face_entry binding_npc_faces[] =
{
    { &IID_IPropertyChangedEventHandler_UWP, offsetof( struct binding_npc_handler_obj, vtbl ) },
    { &IID_IPropertyChangedEventHandler_WinUI, offsetof( struct binding_npc_handler_obj, vtbl ) },
};
static const GUID *const binding_npc_reject_iids[] =
{
    &IID_IInspectable,
    &IID_IReferenceTracker_wine,
};
static const struct winrt_type binding_npc_type =
{
    "Windows.UI.Xaml.Data.PropertyChangedEventHandler",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,   /* activate */
    NULL,   /* destroy: static singleton stays allocated */
    binding_npc_reject_iids,
    ARRAY_SIZE( binding_npc_reject_iids ),
    binding_npc_faces,
    ARRAY_SIZE( binding_npc_faces ),
};

static HRESULT WINAPI binding_npc_QI( void *iface, REFIID iid, void **out )
{
    struct binding_npc_handler_obj *impl = CONTAINING_RECORD( iface, struct binding_npc_handler_obj, vtbl );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI binding_npc_AddRef( void *iface )
{
    struct binding_npc_handler_obj *impl = CONTAINING_RECORD( iface, struct binding_npc_handler_obj, vtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI binding_npc_Release( void *iface )
{
    struct binding_npc_handler_obj *impl = CONTAINING_RECORD( iface, struct binding_npc_handler_obj, vtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI binding_npc_Invoke( void *iface, void *sender, void *args )
{
    static int reenter = 0;
    HSTRING hprop = NULL;
    const WCHAR *pname = L"";
    void *sender_unk;
    struct { struct uwp_element *tel; void *dp; IInspectable *src; WCHAR path[128]; } hits[32];
    int hit_cnt = 0, i;

    if (!sender || reenter >= 4) return S_OK;
    if (args)
    {
        void *pcea = NULL;
        if ((SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)args, &IID_IPropertyChangedEventArgs_UWP, &pcea )) ||
             SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)args, &IID_IPropertyChangedEventArgs_WinUI, &pcea ))) && pcea)
        {
            struct property_changed_args *pca = (struct property_changed_args *)pcea;
            if (pca->lpVtbl->get_PropertyName && SUCCEEDED(pca->lpVtbl->get_PropertyName( pca, &hprop )) && hprop)
                pname = WindowsGetStringRawBuffer( hprop, NULL );
            IUnknown_Release( (IUnknown *)pcea );
        }
    }
    sender_unk = uwp_canonical_unk( (IInspectable *)sender );

    AcquireSRWLockShared( &g_binding_sub_lock );
    for (i = 0; i < g_binding_sub_cnt && hit_cnt < (int)ARRAY_SIZE(hits); i++)
    {
        struct uwp_binding_sub *s = &g_binding_subs[i];
        if (s->src_unk != sender_unk) continue;
        if (pname[0] && !uwp_wstr_equal( s->path, pname ) && !uwp_wstr_substr( s->path, pname )) continue;
        hits[hit_cnt].tel = s->tel;
        hits[hit_cnt].dp = s->dp;
        hits[hit_cnt].src = s->src;
        lstrcpynW( hits[hit_cnt].path, s->path, ARRAY_SIZE(hits[hit_cnt].path) );
        IInspectable_AddRef( &s->tel->IInspectable_iface );
        hit_cnt++;
    }
    ReleaseSRWLockShared( &g_binding_sub_lock );

    reenter++;
    for (i = 0; i < hit_cnt; i++)
    {
        IInspectable *resolved = uwp_resolve_binding_path( hits[i].src, hits[i].path );
        if (resolved)
        {
            struct uwp_element *bel = NULL;
            IInspectable *final_val = resolved;
            int bi;
            for (bi = 0; bi < hits[i].tel->dc_bound_dp_cnt; bi++)
                if (hits[i].tel->dc_bound_dps[bi].dp == hits[i].dp)
                { bel = hits[i].tel->dc_bound_dps[bi].binding; break; }
            if (bel && bel->style_anim && bel->style_anim->converter)
            {
                IInspectable *conv_res = uwp_invoke_value_converter( bel, resolved, xaml_dp_get_name( hits[i].dp ), FALSE );
                if (conv_res) final_val = conv_res;
            }
            TRACE( "binding_npc_Invoke: %s.%s -> updating %s (%s)\n",
                   debugstr_w(pname), debugstr_w(hits[i].path),
                   debugstr_w(hits[i].tel->class_name), debugstr_w(hits[i].tel->name) );
            uwp_do_SetValue( &hits[i].tel->IDependencyObject_iface, hits[i].dp, final_val );
            if (final_val != resolved) IInspectable_Release( final_val );
            IInspectable_Release( resolved );
        }
        IInspectable_Release( &hits[i].tel->IInspectable_iface );
    }
    reenter--;
    if (hprop) WindowsDeleteString( hprop );
    return S_OK;
}
static const void *g_binding_npc_vtbl[] =
{
    binding_npc_QI,
    binding_npc_AddRef,
    binding_npc_Release,
    binding_npc_Invoke,
};
static struct binding_npc_handler_obj g_binding_npc_handler = { g_binding_npc_vtbl };

void fe_binding_objects_init( void )
{
    winrt_obj_init_flat_refs( &g_binding_npc_handler.core, &binding_npc_type,
                              &g_binding_npc_handler.vtbl, 1 );
}

void * WINAPI uwp_test_binding_npc_handler( void )
{
    return &g_binding_npc_handler;
}

static void uwp_binding_register_npc( struct uwp_element *tel, void *dp, IInspectable *src, const WCHAR *path )
{
    void *src_unk;
    BOOL have_src = FALSE;
    int i;
    if (!tel || !dp || !src || !path || !path[0]) return;
    src_unk = uwp_canonical_unk( src );

    AcquireSRWLockExclusive( &g_binding_sub_lock );
    for (i = 0; i < g_binding_sub_cnt; i++)
    {
        if (g_binding_subs[i].tel == tel && g_binding_subs[i].dp == dp)
        {
            g_binding_subs[i].src_unk = src_unk;
            g_binding_subs[i].src = src;
            lstrcpynW( g_binding_subs[i].path, path, ARRAY_SIZE(g_binding_subs[i].path) );
            break;
        }
    }
    if (i == g_binding_sub_cnt &&
        xaml_vec_grow( (void **)&g_binding_subs, &g_binding_sub_cap,
                       g_binding_sub_cnt + 1, sizeof(*g_binding_subs), 16 ))
    {
        struct uwp_binding_sub *s = &g_binding_subs[g_binding_sub_cnt++];
        s->tel = tel;
        s->dp = dp;
        s->src_unk = src_unk;
        s->src = src;
        lstrcpynW( s->path, path, ARRAY_SIZE(s->path) );
    }
    for (i = 0; i < g_npc_src_cnt; i++)
        if (g_npc_sources[i].src_unk == src_unk) { have_src = TRUE; break; }
    ReleaseSRWLockExclusive( &g_binding_sub_lock );

    if (!have_src)
    {
        void *npc = NULL;
        if ((SUCCEEDED(IInspectable_QueryInterface( src, &IID_INotifyPropertyChanged_UWP, &npc )) ||
             SUCCEEDED(IInspectable_QueryInterface( src, &IID_INotifyPropertyChanged_WinUI, &npc ))) && npc)
        {
            struct notify_property_changed *inpc = (struct notify_property_changed *)npc;
            EventRegistrationToken tok = {0};
            HRESULT hr = E_FAIL;
            if (inpc->lpVtbl->add_PropertyChanged)
            {
                __TRY { hr = inpc->lpVtbl->add_PropertyChanged( inpc, &g_binding_npc_handler, &tok ); }
                __EXCEPT_ALL { hr = E_FAIL; }
                __ENDTRY;
            }
            if (SUCCEEDED(hr))
            {
                AcquireSRWLockExclusive( &g_binding_sub_lock );
                if (xaml_vec_grow( (void **)&g_npc_sources, &g_npc_src_cap,
                                   g_npc_src_cnt + 1, sizeof(*g_npc_sources), 8 ))
                {
                    g_npc_sources[g_npc_src_cnt].src_unk = src_unk;
                    g_npc_sources[g_npc_src_cnt].npc = (IInspectable *)npc;
                    g_npc_sources[g_npc_src_cnt].tok = tok;
                    g_npc_src_cnt++;
                    npc = NULL;
                }
                ReleaseSRWLockExclusive( &g_binding_sub_lock );
            }
            if (npc) IUnknown_Release( (IUnknown *)npc );
        }
    }
}

void uwp_binding_unsubscribe_element( struct uwp_element *el )
{
    int i = 0;
    if (!el) return;
    AcquireSRWLockExclusive( &g_binding_sub_lock );
    while (i < g_binding_sub_cnt)
    {
        if (g_binding_subs[i].tel == el)
            g_binding_subs[i] = g_binding_subs[--g_binding_sub_cnt];
        else
            i++;
    }
    ReleaseSRWLockExclusive( &g_binding_sub_lock );
}

void uwp_apply_binding( struct uwp_element *tel, void *dp, struct uwp_element *bel )
{
    HSTRING h_path = NULL;
    const WCHAR *path_str = NULL;
    IInspectable *src = NULL;
    int i;

    if (!tel || !dp) return;

    if (bel && bel->tag)
    {
        void *pp = NULL;
        if (SUCCEEDED(IInspectable_QueryInterface( bel->tag, &IID_IPropertyPath_UWP, &pp )) && pp)
        {
            const struct abi_property_path *app = (const struct abi_property_path *)pp;
            if (app->lpVtbl->get_Path && SUCCEEDED(app->lpVtbl->get_Path( pp, &h_path )) && h_path)
                path_str = WindowsGetStringRawBuffer( h_path, NULL );
            IUnknown_Release( (IUnknown *)pp );
        }
    }
    if ((!path_str || !path_str[0]) && uwp_has_text( bel ))
        path_str = uwp_elem_text( bel );

    for (i = 0; i < tel->dc_bound_dp_cnt; i++)
        if (tel->dc_bound_dps[i].dp == dp) break;
    if (i == tel->dc_bound_dp_cnt &&
        xaml_vec_grow( (void **)&tel->dc_bound_dps, &tel->dc_bound_dp_cap,
                       tel->dc_bound_dp_cnt + 1, sizeof(*tel->dc_bound_dps), 8 ))
    {
        tel->dc_bound_dps[tel->dc_bound_dp_cnt].dp = dp;
        if ((ULONG_PTR)dp >= 0x10000) IUnknown_AddRef( (IUnknown *)dp );
        tel->dc_bound_dps[tel->dc_bound_dp_cnt].binding = bel;
        if (bel) IInspectable_AddRef( &bel->IInspectable_iface );
        tel->dc_bound_dp_cnt++;
    }
    else if (i < tel->dc_bound_dp_cnt && bel && tel->dc_bound_dps[i].binding != bel)
    {
        if (tel->dc_bound_dps[i].binding)
            IInspectable_Release( &tel->dc_bound_dps[i].binding->IInspectable_iface );
        tel->dc_bound_dps[i].binding = bel;
        IInspectable_AddRef( &bel->IInspectable_iface );
    }

    if (bel && bel->data_context)
    {
        src = bel->data_context;
    }
    else if (bel && uwp_elem_placeholder( bel )[0])
    {
        HSTRING h_en = NULL;
        const WCHAR *ename = uwp_elem_placeholder( bel );
        struct uwp_element *scope = tel->owner_component ? tel->owner_component : tel;
        if (SUCCEEDED(WindowsCreateString( ename, (UINT32)wcslen( ename ), &h_en )) && h_en)
        {
            void *found_obj = NULL;
            if (SUCCEEDED(uwp_fe_FindName( &scope->IFrameworkElement_iface, h_en, &found_obj )) && found_obj)
            {
                src = (IInspectable *)found_obj;
                IInspectable_Release( src );
            }
            WindowsDeleteString( h_en );
        }
    }
    if (!src)
    {
        struct uwp_element *anc;
        for (anc = tel; anc; anc = anc->parent)
            if (anc->data_context) { src = anc->data_context; break; }
    }

    if (src)
    {
        const WCHAR *dpn = xaml_dp_get_name( dp );
        if (!path_str || !path_str[0])
        {
            IInspectable *conv_res = (bel && bel->style_anim && bel->style_anim->converter)
                ? uwp_invoke_value_converter( bel, src, dpn, FALSE ) : NULL;
            uwp_do_SetValue( &tel->IDependencyObject_iface, dp, conv_res ? conv_res : src );
            if (conv_res) IInspectable_Release( conv_res );
        }
        else
        {
            IInspectable *resolved = uwp_resolve_binding_path( src, path_str );
            uwp_binding_register_npc( tel, dp, src, path_str );
            if (resolved)
            {
                IInspectable *conv_res = (bel && bel->style_anim && bel->style_anim->converter)
                    ? uwp_invoke_value_converter( bel, resolved, dpn, FALSE ) : NULL;
                uwp_do_SetValue( &tel->IDependencyObject_iface, dp, conv_res ? conv_res : resolved );
                if (conv_res) IInspectable_Release( conv_res );
                IInspectable_Release( resolved );
            }
        }
    }

    if (h_path) WindowsDeleteString( h_path );
}

void uwp_binding_notify_dp( struct uwp_element *src_el, const WCHAR *dpn )
{
    struct uwp_element *tels[32];
    void *dps[32];
    struct uwp_element *bels[32];
    int n = 0, i;
    void *src_unk;

    if (!src_el || !dpn || !dpn[0]) return;
    src_unk = uwp_canonical_unk( &src_el->IInspectable_iface );

    AcquireSRWLockShared( &g_binding_sub_lock );
    for (i = 0; i < g_binding_sub_cnt && n < (int)ARRAY_SIZE(tels); i++)
    {
        struct uwp_binding_sub *s = &g_binding_subs[i];
        if (s->src_unk == src_unk && s->tel && s->dp && uwp_wstr_equal( s->path, dpn ))
        {
            int j;
            tels[n] = s->tel;
            dps[n] = s->dp;
            bels[n] = NULL;
            for (j = 0; j < s->tel->dc_bound_dp_cnt; j++)
            {
                if (s->tel->dc_bound_dps[j].dp == s->dp)
                {
                    bels[n] = s->tel->dc_bound_dps[j].binding;
                    break;
                }
            }
            IInspectable_AddRef( &tels[n]->IInspectable_iface );
            if ((ULONG_PTR)dps[n] >= 0x10000) IUnknown_AddRef( (IUnknown *)dps[n] );
            if (bels[n]) IInspectable_AddRef( &bels[n]->IInspectable_iface );
            n++;
        }
    }
    ReleaseSRWLockShared( &g_binding_sub_lock );

    for (i = 0; i < n; i++)
    {
        uwp_apply_binding( tels[i], dps[i], bels[i] );
        if (bels[i]) IInspectable_Release( &bels[i]->IInspectable_iface );
        if ((ULONG_PTR)dps[i] >= 0x10000) IUnknown_Release( (IUnknown *)dps[i] );
        IInspectable_Release( &tels[i]->IInspectable_iface );
    }
}

HRESULT WINAPI uwp_fe_SetBinding( void *iface, void *dp, void *binding )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_element *bel = uwp_elem_from_any( binding );
    TRACE( "uwp_fe_SetBinding(%p, dp=%p, binding=%p)\n", impl, dp, binding );
    uwp_apply_binding( impl, dp, bel );
    return S_OK;
}
