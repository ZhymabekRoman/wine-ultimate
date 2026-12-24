/* WinRT Windows.ApplicationModel.Preview.Holographic Implementation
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

#include "private.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(appmodel);

/* ZuneMusic (Media Player) gates holographic-shell behavior on
 * HolographicApplicationPreview.IsCurrentViewPresentedOnHolographicDisplay().
 * ApiInformation.IsMethodPresent() reports the method present, so the app's
 * generated helper (GetActivationFactoryByPCWSTR with statics IID
 * {FE038691-45A9-4A3A-A2ED-08A2F3191969}, then vtbl slot 6) runs and
 * fail-fasts (RoFailFastWithErrorContext c0000602) when the class cannot be
 * activated.  Real desktop Windows keeps the class activatable and the method
 * simply returns FALSE there, so serve that semantics. */
static const GUID IID_IHolographicApplicationPreviewStatics =
    { 0xfe038691, 0x45a9, 0x4a3a, { 0xa2, 0xed, 0x08, 0xa2, 0xf3, 0x19, 0x19, 0x69 } };

static const WCHAR cls_name_w[] =
    L"Windows.ApplicationModel.Preview.Holographic.HolographicApplicationPreview";

struct holographic_factory
{
    IActivationFactory IActivationFactory_iface;
    const void *statics;   /* the statics face object: &this member */
    struct winrt_obj core;
};

static const struct winrt_flat_face_entry holographic_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct holographic_factory, IActivationFactory_iface ) },
    { &IID_IHolographicApplicationPreviewStatics, offsetof( struct holographic_factory, statics ) },
};
static const GUID *const holographic_factory_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type holographic_factory_type =
{
    "Windows.ApplicationModel.Preview.Holographic.HolographicApplicationPreview",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, holographic_factory_reject_iids, ARRAY_SIZE( holographic_factory_reject_iids ),
    holographic_factory_faces, ARRAY_SIZE( holographic_factory_faces ),
};

static struct holographic_factory hp_factory_inst;

static inline struct holographic_factory *hp_from_act( void *iface )
{
    return CONTAINING_RECORD( iface, struct holographic_factory, IActivationFactory_iface );
}
static inline struct holographic_factory *hp_from_stat( void *iface )
{
    return CONTAINING_RECORD( iface, struct holographic_factory, statics );
}

static HRESULT WINAPI hp_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct holographic_factory *impl = hp_from_act( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI hp_AddRef( IActivationFactory *iface ) { return winrt_obj_addref( &hp_factory_inst.core ); }
static ULONG WINAPI hp_Release( IActivationFactory *iface ) { return winrt_obj_release( &hp_factory_inst.core ); }
static HRESULT WINAPI hp_GetIids( IActivationFactory *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &holographic_factory_type, c, i ); }
static HRESULT WINAPI hp_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    return WindowsCreateString( cls_name_w, ARRAY_SIZE( cls_name_w ) - 1, n );
}
static HRESULT WINAPI hp_GetTrustLevel( IActivationFactory *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI hp_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    if (out) *out = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI hps_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct holographic_factory *impl = hp_from_stat( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI hps_AddRef( void *iface ) { return winrt_obj_addref( &hp_factory_inst.core ); }
static ULONG WINAPI hps_Release( void *iface ) { return winrt_obj_release( &hp_factory_inst.core ); }
static HRESULT WINAPI hps_GetIids( void *iface, ULONG *c, IID **i ) { return winrt_obj_get_iids( &holographic_factory_type, c, i ); }
static HRESULT WINAPI hps_GetRuntimeClassName( void *iface, HSTRING *n ) { return hp_GetRuntimeClassName( NULL, n ); }
static HRESULT WINAPI hps_GetTrustLevel( void *iface, TrustLevel *l ) { return hp_GetTrustLevel( NULL, l ); }

/* IHolographicApplicationPreviewStatics slot 6: the app's C++/CX helper calls
 * vtbl+48 with a single boolean* out param. */
static HRESULT WINAPI hps_IsCurrentViewPresentedOnHolographicDisplay( void *iface, boolean *value )
{
    TRACE( "returning FALSE (desktop session).\n" );
    if (value) *value = FALSE;
    return S_OK;
}

static const struct IActivationFactoryVtbl hp_vtbl =
{
    hp_QueryInterface, hp_AddRef, hp_Release,
    hp_GetIids, hp_GetRuntimeClassName, hp_GetTrustLevel,
    hp_ActivateInstance,
};

static const void *hp_statics_vtbl[] =
{
    hps_QueryInterface, hps_AddRef, hps_Release,
    hps_GetIids, hps_GetRuntimeClassName, hps_GetTrustLevel,
    hps_IsCurrentViewPresentedOnHolographicDisplay,
};

static struct holographic_factory hp_factory_inst =
{
    { &hp_vtbl },
    hp_statics_vtbl,
};

void holographic_object_init( void )
{
    winrt_obj_init_flat_refs( &hp_factory_inst.core, &holographic_factory_type,
                              &hp_factory_inst.IActivationFactory_iface, 1 );
}

IActivationFactory *holographic_preview_factory = &hp_factory_inst.IActivationFactory_iface;
