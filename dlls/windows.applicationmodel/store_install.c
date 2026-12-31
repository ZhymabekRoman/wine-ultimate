/* WinRT Windows.ApplicationModel Implementation - WinAppSDK Dynamic Dependencies
 *
 * Copyright (C) 2023 Mohamad Al-Jaf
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

#include "store_private.h"
#include "wine/winrt_tracker_face.h"

WINE_DEFAULT_DEBUG_CHANNEL(model);

static const GUID IID_IReferenceTrackerManager_local =
    { 0x3cf184b4, 0x7ccb, 0x4dda, { 0x84, 0x55, 0x7e, 0x39, 0x35, 0xe2, 0x37, 0xf3 } };

/* --- AppInstallOptions & AppUpdateOptions --- */
static const GUID IID_IAppInstallOptions =
    { 0xc9808300, 0x1cb8, 0x4eb6, { 0x8c, 0x9f, 0x6a, 0x30, 0xc6, 0x4a, 0x5b, 0x51 } };
static const GUID IID_IAppInstallOptions2 =
    { 0x8a04c0d7, 0xc94b, 0x425e, { 0x95, 0xb4, 0xbf, 0x27, 0xfa, 0xea, 0xee, 0x89 } };
static const GUID IID_IAppUpdateOptions =
    { 0x26f0b02f, 0xc2f3, 0x4aea, { 0xaf, 0x8c, 0x63, 0x08, 0xdd, 0x9d, 0xb8, 0x5f } };
static const GUID IID_IAppUpdateOptions2 =
    { 0xf4646e08, 0xed26, 0x4bf9, { 0x96, 0x79, 0x48, 0xf6, 0x28, 0xe5, 0x3d, 0xf8 } };

struct app_install_options_impl
{
    const void *vtbl1;
    const void *vtbl2;
    struct winrt_obj core;
    HSTRING catalog_id;
    HSTRING campaign_id;
    HSTRING ext_campaign_id;
    void *target_volume;
    boolean force_non_removable;
    boolean allow_forced_restart;
    boolean repair;
    boolean launch_after_install;
    boolean pin_desktop;
    boolean pin_start;
    boolean pin_taskbar;
    boolean install_all_users;
    boolean stage_only;
    UINT32 completed_toast_mode;
    UINT32 progress_toast_mode;
};

static void WINAPI aio_destroy( struct winrt_obj *obj )
{
    struct app_install_options_impl *impl = CONTAINING_RECORD( obj, struct app_install_options_impl, core );
    if (impl->catalog_id) WindowsDeleteString( impl->catalog_id );
    if (impl->campaign_id) WindowsDeleteString( impl->campaign_id );
    if (impl->ext_campaign_id) WindowsDeleteString( impl->ext_campaign_id );
    if (impl->target_volume) IUnknown_Release( (IUnknown *)impl->target_volume );
    free( impl );
}

static const struct winrt_flat_face_entry app_install_options_faces[] =
{
    { &IID_IAppInstallOptions, offsetof( struct app_install_options_impl, vtbl1 ) },
    { &IID_IAppInstallOptions2, offsetof( struct app_install_options_impl, vtbl2 ) },
};
static const GUID *const app_install_options_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerManager_local,
};
static const struct winrt_type app_install_options_type =
{
    "Windows.ApplicationModel.Store.Preview.InstallControl.AppInstallOptions",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, aio_destroy,
    app_install_options_reject_iids, ARRAY_SIZE( app_install_options_reject_iids ),
    app_install_options_faces, ARRAY_SIZE( app_install_options_faces ),
};

static inline struct app_install_options_impl *aio_from_vtbl1( void *iface )
{
    return CONTAINING_RECORD( iface, struct app_install_options_impl, vtbl1 );
}
static inline struct app_install_options_impl *aio_from_vtbl2( void *iface )
{
    return CONTAINING_RECORD( iface, struct app_install_options_impl, vtbl2 );
}

static HRESULT WINAPI aio_QI( void *iface, REFIID iid, void **out )
{
    struct app_install_options_impl *impl = aio_from_vtbl1( iface );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI aio_AddRef( void *iface ) { return winrt_obj_addref( &aio_from_vtbl1( iface )->core ); }
static ULONG WINAPI aio_Release( void *iface ) { return winrt_obj_release( &aio_from_vtbl1( iface )->core ); }
static HRESULT WINAPI aio2_QI( void *iface, REFIID iid, void **out ) { return aio_QI( &aio_from_vtbl2( iface )->vtbl1, iid, out ); }
static ULONG WINAPI aio2_AddRef( void *iface ) { return aio_AddRef( &aio_from_vtbl2( iface )->vtbl1 ); }
static ULONG WINAPI aio2_Release( void *iface ) { return aio_Release( &aio_from_vtbl2( iface )->vtbl1 ); }
static HRESULT WINAPI aio_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &app_install_options_type, c, i );
}
static HRESULT WINAPI aio_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.ApplicationModel.Store.Preview.InstallControl.AppInstallOptions";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI aio_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

static HRESULT aio_dup_hstr( HSTRING src, HSTRING *out )
{
    if (!out) return E_POINTER;
    if (src) return WindowsDuplicateString( src, out );
    return WindowsCreateString( L"", 0, out );
}
static HRESULT aio_set_hstr( HSTRING *dst, HSTRING src )
{
    if (*dst) { WindowsDeleteString( *dst ); *dst = NULL; }
    if (src) return WindowsDuplicateString( src, dst );
    return S_OK;
}

static HRESULT WINAPI aio_get_CatalogId( void *iface, HSTRING *v ) { return aio_dup_hstr( aio_from_vtbl1( iface )->catalog_id, v ); }
static HRESULT WINAPI aio_put_CatalogId( void *iface, HSTRING v ) { return aio_set_hstr( &aio_from_vtbl1( iface )->catalog_id, v ); }
static HRESULT WINAPI aio_get_ForceNonRemovable( void *iface, boolean *v ) { if (!v) return E_POINTER; *v = aio_from_vtbl1( iface )->force_non_removable; return S_OK; }
static HRESULT WINAPI aio_put_ForceNonRemovable( void *iface, boolean v ) { aio_from_vtbl1( iface )->force_non_removable = v; return S_OK; }
static HRESULT WINAPI aio_get_AllowForcedRestart( void *iface, boolean *v ) { if (!v) return E_POINTER; *v = aio_from_vtbl1( iface )->allow_forced_restart; return S_OK; }
static HRESULT WINAPI aio_put_AllowForcedRestart( void *iface, boolean v ) { aio_from_vtbl1( iface )->allow_forced_restart = v; return S_OK; }
static HRESULT WINAPI aio_get_Repair( void *iface, boolean *v ) { if (!v) return E_POINTER; *v = aio_from_vtbl1( iface )->repair; return S_OK; }
static HRESULT WINAPI aio_put_Repair( void *iface, boolean v ) { aio_from_vtbl1( iface )->repair = v; return S_OK; }
static HRESULT WINAPI aio_get_TargetVolume( void *iface, void **v )
{
    struct app_install_options_impl *impl = aio_from_vtbl1( iface );
    if (!v) return E_POINTER;
    *v = impl->target_volume;
    if (*v) IUnknown_AddRef( (IUnknown *)*v );
    return S_OK;
}
static HRESULT WINAPI aio_put_TargetVolume( void *iface, void *v )
{
    struct app_install_options_impl *impl = aio_from_vtbl1( iface );
    if (impl->target_volume) IUnknown_Release( (IUnknown *)impl->target_volume );
    impl->target_volume = v;
    if (v) IUnknown_AddRef( (IUnknown *)v );
    return S_OK;
}
static HRESULT WINAPI aio_get_LaunchAfterInstall( void *iface, boolean *v ) { if (!v) return E_POINTER; *v = aio_from_vtbl1( iface )->launch_after_install; return S_OK; }
static HRESULT WINAPI aio_put_LaunchAfterInstall( void *iface, boolean v ) { aio_from_vtbl1( iface )->launch_after_install = v; return S_OK; }

static HRESULT WINAPI aio2_get_PinDesktop( void *iface, boolean *v ) { if (!v) return E_POINTER; *v = aio_from_vtbl2( iface )->pin_desktop; return S_OK; }
static HRESULT WINAPI aio2_put_PinDesktop( void *iface, boolean v ) { aio_from_vtbl2( iface )->pin_desktop = v; return S_OK; }
static HRESULT WINAPI aio2_get_PinStart( void *iface, boolean *v ) { if (!v) return E_POINTER; *v = aio_from_vtbl2( iface )->pin_start; return S_OK; }
static HRESULT WINAPI aio2_put_PinStart( void *iface, boolean v ) { aio_from_vtbl2( iface )->pin_start = v; return S_OK; }
static HRESULT WINAPI aio2_get_PinTaskbar( void *iface, boolean *v ) { if (!v) return E_POINTER; *v = aio_from_vtbl2( iface )->pin_taskbar; return S_OK; }
static HRESULT WINAPI aio2_put_PinTaskbar( void *iface, boolean v ) { aio_from_vtbl2( iface )->pin_taskbar = v; return S_OK; }
static HRESULT WINAPI aio2_get_CompletedToast( void *iface, UINT32 *v ) { if (!v) return E_POINTER; *v = aio_from_vtbl2( iface )->completed_toast_mode; return S_OK; }
static HRESULT WINAPI aio2_put_CompletedToast( void *iface, UINT32 v ) { aio_from_vtbl2( iface )->completed_toast_mode = v; return S_OK; }
static HRESULT WINAPI aio2_get_ProgressToast( void *iface, UINT32 *v ) { if (!v) return E_POINTER; *v = aio_from_vtbl2( iface )->progress_toast_mode; return S_OK; }
static HRESULT WINAPI aio2_put_ProgressToast( void *iface, UINT32 v ) { aio_from_vtbl2( iface )->progress_toast_mode = v; return S_OK; }
static HRESULT WINAPI aio2_get_InstallAllUsers( void *iface, boolean *v ) { if (!v) return E_POINTER; *v = aio_from_vtbl2( iface )->install_all_users; return S_OK; }
static HRESULT WINAPI aio2_put_InstallAllUsers( void *iface, boolean v ) { aio_from_vtbl2( iface )->install_all_users = v; return S_OK; }
static HRESULT WINAPI aio2_get_StageOnly( void *iface, boolean *v ) { if (!v) return E_POINTER; *v = aio_from_vtbl2( iface )->stage_only; return S_OK; }
static HRESULT WINAPI aio2_put_StageOnly( void *iface, boolean v ) { aio_from_vtbl2( iface )->stage_only = v; return S_OK; }
static HRESULT WINAPI aio2_get_CampaignId( void *iface, HSTRING *v ) { return aio_dup_hstr( aio_from_vtbl2( iface )->campaign_id, v ); }
static HRESULT WINAPI aio2_put_CampaignId( void *iface, HSTRING v ) { return aio_set_hstr( &aio_from_vtbl2( iface )->campaign_id, v ); }
static HRESULT WINAPI aio2_get_ExtCampaignId( void *iface, HSTRING *v ) { return aio_dup_hstr( aio_from_vtbl2( iface )->ext_campaign_id, v ); }
static HRESULT WINAPI aio2_put_ExtCampaignId( void *iface, HSTRING v ) { return aio_set_hstr( &aio_from_vtbl2( iface )->ext_campaign_id, v ); }

static const void *app_install_options_vtbl1[] =
{
    aio_QI, aio_AddRef, aio_Release, aio_GetIids, aio_GetRuntimeClassName, aio_GetTrustLevel,
    aio_get_CatalogId, aio_put_CatalogId,
    aio_get_ForceNonRemovable, aio_put_ForceNonRemovable,
    aio_get_AllowForcedRestart, aio_put_AllowForcedRestart,
    aio_get_Repair, aio_put_Repair,
    aio_get_TargetVolume, aio_put_TargetVolume,
    aio_get_LaunchAfterInstall, aio_put_LaunchAfterInstall,
};
static const void *app_install_options_vtbl2[] =
{
    aio2_QI, aio2_AddRef, aio2_Release, aio_GetIids, aio_GetRuntimeClassName, aio_GetTrustLevel,
    aio2_get_PinDesktop, aio2_put_PinDesktop,
    aio2_get_PinStart, aio2_put_PinStart,
    aio2_get_PinTaskbar, aio2_put_PinTaskbar,
    aio2_get_CompletedToast, aio2_put_CompletedToast,
    aio2_get_ProgressToast, aio2_put_ProgressToast,
    aio2_get_InstallAllUsers, aio2_put_InstallAllUsers,
    aio2_get_StageOnly, aio2_put_StageOnly,
    aio2_get_CampaignId, aio2_put_CampaignId,
    aio2_get_ExtCampaignId, aio2_put_ExtCampaignId,
};

static HRESULT WINAPI aio_factory_ActivateInstance( void *iface, IInspectable **instance )
{
    struct app_install_options_impl *impl;
    if (!instance) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl1 = app_install_options_vtbl1;
    impl->vtbl2 = app_install_options_vtbl2;
    winrt_obj_init_flat( &impl->core, &app_install_options_type, &impl->vtbl1 );
    *instance = (IInspectable *)&impl->vtbl1;
    return S_OK;
}
static const void *app_install_options_factory_vtbl[] =
{
    winappsdk_factory_QueryInterface, winappsdk_AddRef, winappsdk_Release,
    winappsdk_GetIids, winappsdk_factory_GetRuntimeClassName, winappsdk_GetTrustLevel,
    aio_factory_ActivateInstance,
};
static struct winappsdk_class app_install_options_dummy_cls = { NULL, L"Windows.ApplicationModel.Store.Preview.InstallControl.AppInstallOptions" };
struct winappsdk_factory app_install_options_factory = { app_install_options_factory_vtbl, &app_install_options_dummy_cls };

struct app_update_options_impl
{
    const void *vtbl1;
    struct winrt_obj core;
    HSTRING catalog_id;
    boolean allow_forced_restart;
};

static void WINAPI auo_destroy( struct winrt_obj *obj )
{
    struct app_update_options_impl *impl = CONTAINING_RECORD( obj, struct app_update_options_impl, core );
    if (impl->catalog_id) WindowsDeleteString( impl->catalog_id );
    free( impl );
}

static const struct winrt_flat_face_entry app_update_options_faces[] =
{
    { &IID_IAppUpdateOptions, offsetof( struct app_update_options_impl, vtbl1 ) },
    { &IID_IAppUpdateOptions2, offsetof( struct app_update_options_impl, vtbl1 ) },
};
static const GUID *const app_update_options_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type app_update_options_type =
{
    "Windows.ApplicationModel.Store.Preview.InstallControl.AppUpdateOptions",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, auo_destroy,
    app_update_options_reject_iids, ARRAY_SIZE( app_update_options_reject_iids ),
    app_update_options_faces, ARRAY_SIZE( app_update_options_faces ),
};

static HRESULT WINAPI auo_QI( void *iface, REFIID iid, void **out )
{
    struct app_update_options_impl *impl = iface;
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI auo_AddRef( void *iface ) { return winrt_obj_addref( &((struct app_update_options_impl *)iface)->core ); }
static ULONG WINAPI auo_Release( void *iface ) { return winrt_obj_release( &((struct app_update_options_impl *)iface)->core ); }
static HRESULT WINAPI auo_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &app_update_options_type, c, i );
}
static HRESULT WINAPI auo_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.ApplicationModel.Store.Preview.InstallControl.AppUpdateOptions";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI auo_get_CatalogId( void *iface, HSTRING *v ) { return aio_dup_hstr( ((struct app_update_options_impl *)iface)->catalog_id, v ); }
static HRESULT WINAPI auo_put_CatalogId( void *iface, HSTRING v ) { return aio_set_hstr( &((struct app_update_options_impl *)iface)->catalog_id, v ); }
static HRESULT WINAPI auo_get_AllowForcedRestart( void *iface, boolean *v ) { if (!v) return E_POINTER; *v = ((struct app_update_options_impl *)iface)->allow_forced_restart; return S_OK; }
static HRESULT WINAPI auo_put_AllowForcedRestart( void *iface, boolean v ) { ((struct app_update_options_impl *)iface)->allow_forced_restart = v; return S_OK; }

static const void *app_update_options_vtbl[] =
{
    auo_QI, auo_AddRef, auo_Release, auo_GetIids, auo_GetRuntimeClassName, aio_GetTrustLevel,
    auo_get_CatalogId, auo_put_CatalogId,
    auo_get_AllowForcedRestart, auo_put_AllowForcedRestart,
};
static HRESULT WINAPI auo_factory_ActivateInstance( void *iface, IInspectable **instance )
{
    struct app_update_options_impl *impl;
    if (!instance) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl1 = app_update_options_vtbl;
    winrt_obj_init_flat( &impl->core, &app_update_options_type, &impl->vtbl1 );
    *instance = (IInspectable *)&impl->vtbl1;
    return S_OK;
}
static const void *app_update_options_factory_vtbl[] =
{
    winappsdk_factory_QueryInterface, winappsdk_AddRef, winappsdk_Release,
    winappsdk_GetIids, winappsdk_factory_GetRuntimeClassName, winappsdk_GetTrustLevel,
    auo_factory_ActivateInstance,
};
static struct winappsdk_class app_update_options_dummy_cls = { NULL, L"Windows.ApplicationModel.Store.Preview.InstallControl.AppUpdateOptions" };
struct winappsdk_factory app_update_options_factory = { app_update_options_factory_vtbl, &app_update_options_dummy_cls };

WINAPPSDK_CLASS( store_system_feature, "Windows.ApplicationModel.Store.Preview.StoreSystemFeature" );
WINAPPSDK_CLASS( web_auth_core_helper, "Windows.ApplicationModel.Store.Preview.WebAuthenticationCoreManagerHelper" );
WINAPPSDK_CLASS( license_manager, "Windows.ApplicationModel.Store.LicenseManagement.LicenseManager" );
/* =========================================================================
 * Store Support: StoreProduct, StorePrice, StoreAppLicense, StoreContext,
 * StoreConfiguration, AppInstallManager
 * ========================================================================= */

static const GUID IID_IAppInstallManager =
    { 0x9353e170, 0x8441, 0x4b45, { 0xbd, 0x72, 0x7c, 0x2f, 0xa9, 0x25, 0xbe, 0xee } };
static const GUID IID_IAppInstallManager2 =
    { 0x16937851, 0xed37, 0x480d, { 0x83, 0x14, 0x52, 0xe2, 0x7c, 0x03, 0xf0, 0x4a } };
static const GUID IID_IAppInstallManager3 =
    { 0x95b24b17, 0xe96a, 0x4d0e, { 0x84, 0xe1, 0xc8, 0xcb, 0x41, 0x7a, 0x01, 0x78 } };
static const GUID IID_IAppInstallManager4 =
    { 0x260a2a16, 0x5a9e, 0x4ebd, { 0xb9, 0x44, 0xf2, 0xba, 0x75, 0xc3, 0x11, 0x59 } };
static const GUID IID_IAppInstallManager5 =
    { 0x3cd7be4c, 0x1be9, 0x4f7f, { 0xb6, 0x75, 0xaa, 0x1d, 0x64, 0xa5, 0x29, 0xb2 } };
static const GUID IID_IAppInstallManager6 =
    { 0xc9e7d408, 0xf27a, 0x4471, { 0xb2, 0xf4, 0xe7, 0x6e, 0xfc, 0xbe, 0xbc, 0xca } };

static const GUID IID_IStoreConfigurationStatics =
    { 0x728f7fc0, 0x8628, 0x42ec, { 0x84, 0xa2, 0x07, 0x78, 0x0e, 0xb4, 0x4d, 0x8b } };
static const GUID IID_IStoreConfigurationStatics2 =
    { 0x657c4595, 0xc8b7, 0x4fe9, { 0x9f, 0x4c, 0x4d, 0x71, 0x02, 0x7d, 0x34, 0x7e } };
static const GUID IID_IStoreConfigurationStatics3 =
    { 0x6d45f57c, 0xf144, 0x4cb5, { 0x9d, 0x3f, 0x4e, 0xb0, 0x5e, 0x30, 0xb6, 0xd3 } };
static const GUID IID_IStoreConfigurationStatics4 =
    { 0x20ff56d2, 0x4ee3, 0x4cf0, { 0x9b, 0x12, 0x55, 0x2c, 0x03, 0x31, 0x0f, 0x75 } };

/* --- GetEntitlementResult --- */
static HRESULT WINAPI get_entitlement_result_get_Status( void *iface, UINT32 *status )
{
    if (status) *status = 0; /* Succeeded */
    return S_OK;
}
static const void *get_entitlement_result_vtbl[] =
{
    winappsdk_class_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    get_entitlement_result_get_Status,
};
static struct winappsdk_class get_entitlement_result_obj =
{
    get_entitlement_result_vtbl, L"Windows.ApplicationModel.Store.Preview.InstallControl.GetEntitlementResult",
};

/* --- AppInstallManager --- */
struct app_install_manager_impl
{
    const void *vtbl1; /* IAppInstallManager */
    const void *vtbl2; /* IAppInstallManager2 */
    const void *vtbl3; /* IAppInstallManager3 */
    const void *vtbl4; /* IAppInstallManager4 */
    const void *vtbl5; /* IAppInstallManager5 */
    const void *vtbl6; /* IAppInstallManager6 */
    const WCHAR *name;
    struct winrt_obj core;
};
static struct app_install_manager_impl app_install_mgr_instance;

static const struct winrt_flat_face_entry app_install_manager_faces[] =
{
    { &IID_IAppInstallManager, offsetof( struct app_install_manager_impl, vtbl1 ) },
    { &IID_IAppInstallManager2, offsetof( struct app_install_manager_impl, vtbl2 ) },
    { &IID_IAppInstallManager3, offsetof( struct app_install_manager_impl, vtbl3 ) },
    { &IID_IAppInstallManager4, offsetof( struct app_install_manager_impl, vtbl4 ) },
    { &IID_IAppInstallManager5, offsetof( struct app_install_manager_impl, vtbl5 ) },
    { &IID_IAppInstallManager6, offsetof( struct app_install_manager_impl, vtbl6 ) },
};
static const GUID *const app_install_manager_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerManager_local,
};
static const struct winrt_type app_install_manager_type =
{
    "Windows.ApplicationModel.Store.Preview.InstallControl.AppInstallManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL,
    app_install_manager_reject_iids, ARRAY_SIZE( app_install_manager_reject_iids ),
    app_install_manager_faces, ARRAY_SIZE( app_install_manager_faces ),
};

static HRESULT WINAPI app_install_mgr_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct app_install_manager_impl *mgr = &app_install_mgr_instance;

    TRACE( "AppInstallManager::QI iid=%s\n", debugstr_guid(iid) );

    if (!out) return E_INVALIDARG;
    return winrt_obj_qi( &mgr->core, mgr->core.base, iid, out );
}
static ULONG WINAPI app_install_mgr_AddRef( void *iface )
{
    return winrt_obj_addref( &app_install_mgr_instance.core );
}
static ULONG WINAPI app_install_mgr_Release( void *iface )
{
    return winrt_obj_release( &app_install_mgr_instance.core );
}
static HRESULT WINAPI app_install_mgr_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &app_install_manager_type, c, i );
}
static HRESULT WINAPI app_install_mgr_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.ApplicationModel.Store.Preview.InstallControl.AppInstallManager", 69, n );
}
static HRESULT WINAPI app_install_mgr_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust; return S_OK;
}

static const GUID IID_IAppInstallItem =
    { 0x49d3dfab, 0x168a, 0x4cbf, { 0xa9, 0x3a, 0x9e, 0x44, 0x8c, 0x82, 0x73, 0x7d } };
static const GUID IID_IAppInstallItem2 =
    { 0xd3972af8, 0x40c0, 0x4fd7, { 0xaa, 0x6c, 0x0a, 0xa1, 0x3c, 0xa6, 0x18, 0x8c } };
static const GUID IID_IAppInstallItem3 =
    { 0x6f3dc998, 0xdd47, 0x433c, { 0x92, 0x34, 0x56, 0x01, 0x72, 0xd6, 0x7a, 0x45 } };
static const GUID IID_IAppInstallItem4 =
    { 0x5510e7cc, 0x4076, 0x4a0b, { 0x94, 0x72, 0xc2, 0x1d, 0x9d, 0x38, 0x0e, 0x55 } };
static const GUID IID_IAppInstallStatus =
    { 0x936dccfa, 0x2450, 0x4126, { 0x88, 0xb1, 0x61, 0x27, 0xa6, 0x44, 0xdd, 0x5c } };
static const GUID IID_IAppInstallStatus2 =
    { 0x96e7818a, 0x5e92, 0x4aa9, { 0x8e, 0xdc, 0x58, 0xfe, 0xd4, 0xb8, 0x7e, 0x00 } };
static const GUID IID_IAppInstallManagerItemEventArgs =
    { 0xbc505743, 0x4674, 0x4dd1, { 0x95, 0x7e, 0xc2, 0x56, 0x82, 0x08, 0x6a, 0x14 } };

typedef HRESULT (WINAPI *typed_event_invoke_fn)( void *handler, void *sender, void *args );

#define APP_INSTALL_MAX_ITEMS    32

struct app_install_status_impl
{
    const void *vtbl1;
    const void *vtbl2;
    struct winrt_obj core;
    INT32 state;
    UINT64 download_size;
    UINT64 bytes_downloaded;
    double percent_complete;
    HRESULT error_code;
    boolean ready_for_launch;
};

static void WINAPI app_install_status_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct app_install_status_impl, core ) );
}

static const struct winrt_flat_face_entry app_install_status_faces[] =
{
    { &IID_IAppInstallStatus, offsetof( struct app_install_status_impl, vtbl1 ) },
    { &IID_IAppInstallStatus2, offsetof( struct app_install_status_impl, vtbl2 ) },
};
static const GUID *const app_install_status_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type app_install_status_type =
{
    "Windows.ApplicationModel.Store.Preview.InstallControl.AppInstallStatus",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, app_install_status_destroy,
    app_install_status_reject_iids, ARRAY_SIZE( app_install_status_reject_iids ),
    app_install_status_faces, ARRAY_SIZE( app_install_status_faces ),
};

struct app_install_mgr_item_event_args
{
    const void *vtbl;
    struct winrt_obj core;
    struct app_install_item_impl *item;
};

static void WINAPI app_install_event_args_destroy( struct winrt_obj *obj )
{
    struct app_install_mgr_item_event_args *impl = CONTAINING_RECORD( obj, struct app_install_mgr_item_event_args, core );
    if (impl->item) IUnknown_Release( (IUnknown *)&impl->item->vtbl1 );
    free( impl );
}

static const struct winrt_flat_face_entry app_install_event_args_faces[] =
{
    { &IID_IAppInstallManagerItemEventArgs, offsetof( struct app_install_mgr_item_event_args, vtbl ) },
};
static const GUID *const app_install_event_args_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type app_install_event_args_type =
{
    "Windows.ApplicationModel.Store.Preview.InstallControl.AppInstallManagerItemEventArgs",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, app_install_event_args_destroy,
    app_install_event_args_reject_iids, ARRAY_SIZE( app_install_event_args_reject_iids ),
    app_install_event_args_faces, ARRAY_SIZE( app_install_event_args_faces ),
};

CRITICAL_SECTION app_install_cs;
static CRITICAL_SECTION_DEBUG app_install_cs_debug =
{
    0, 0, &app_install_cs,
    { &app_install_cs_debug.ProcessLocksList, &app_install_cs_debug.ProcessLocksList },
      0, 0, { (DWORD_PTR)(__FILE__ ": app_install_cs") }
};
CRITICAL_SECTION app_install_cs = { &app_install_cs_debug, -1, 0, 0, 0, 0 };

static LONG64 app_install_next_token = 1;
static struct app_install_item_impl *app_install_active_items[APP_INSTALL_MAX_ITEMS];
static UINT32 app_install_active_count = 0;

/* Handler lists grow on demand and keep the registering thread's agile
 * reference so a worker-apartment callback is marshaled back to the
 * apartment that registered the handler.  The private.h inline slot arrays
 * stay in the item layout for ABI compatibility but are no longer used as
 * storage.  Keep the owner keys distinct: manager event lists live here and
 * item lists are keyed by their inline array address. */
static int app_install_mgr_completed_owner;
static int app_install_mgr_status_owner;

struct app_install_handler_entry
{
    INT64 token;
    IUnknown *handler;
    IAgileReference *agile;
    IID handler_iid;
    BOOL has_handler_iid;
    BOOL handler_is_agile;
    DWORD registering_thread;
};

struct app_install_handler_list
{
    void *owner;
    struct app_install_handler_entry *entries;
    SIZE_T count, capacity;
    struct app_install_handler_list *next;
};

static struct app_install_handler_list *app_install_handler_lists;

static struct app_install_handler_list *app_install_find_handler_list( void *owner )
{
    struct app_install_handler_list *list;

    for (list = app_install_handler_lists; list; list = list->next)
        if (list->owner == owner) return list;
    return NULL;
}

static HRESULT WINAPI app_install_status_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct app_install_status_impl *impl = iface;
    if (!out) return E_INVALIDARG;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static HRESULT WINAPI app_install_status2_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct app_install_status_impl *impl = (struct app_install_status_impl *)((char *)iface - offsetof(struct app_install_status_impl, vtbl2));
    return app_install_status_QueryInterface( &impl->vtbl1, iid, out );
}
static ULONG WINAPI app_install_status_AddRef( void *iface )
{
    struct app_install_status_impl *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI app_install_status2_AddRef( void *iface )
{
    struct app_install_status_impl *impl = (struct app_install_status_impl *)((char *)iface - offsetof(struct app_install_status_impl, vtbl2));
    return app_install_status_AddRef( &impl->vtbl1 );
}
static ULONG WINAPI app_install_status_Release( void *iface )
{
    struct app_install_status_impl *impl = iface;
    return winrt_obj_release( &impl->core );
}
static ULONG WINAPI app_install_status2_Release( void *iface )
{
    struct app_install_status_impl *impl = (struct app_install_status_impl *)((char *)iface - offsetof(struct app_install_status_impl, vtbl2));
    return app_install_status_Release( &impl->vtbl1 );
}
static HRESULT WINAPI app_install_status_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &app_install_status_type, c, i );
}
static HRESULT WINAPI app_install_status_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR name[] = L"Windows.ApplicationModel.Store.Preview.InstallControl.AppInstallStatus";
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, n );
}
static HRESULT WINAPI app_install_status_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI app_install_status_get_InstallState( void *iface, INT32 *value )
{
    struct app_install_status_impl *impl = iface;
    TRACE( "iface %p -> state %d\n", iface, impl->state );
    if (value) *value = impl->state;
    return S_OK;
}
static HRESULT WINAPI app_install_status_get_DownloadSizeInBytes( void *iface, UINT64 *value )
{
    struct app_install_status_impl *impl = iface;
    if (value) *value = impl->download_size;
    return S_OK;
}
static HRESULT WINAPI app_install_status_get_BytesDownloaded( void *iface, UINT64 *value )
{
    struct app_install_status_impl *impl = iface;
    if (value) *value = impl->bytes_downloaded;
    return S_OK;
}
static HRESULT WINAPI app_install_status_get_PercentComplete( void *iface, double *value )
{
    struct app_install_status_impl *impl = iface;
    if (value) *value = impl->percent_complete;
    return S_OK;
}
static HRESULT WINAPI app_install_status_get_ErrorCode( void *iface, HRESULT *value )
{
    struct app_install_status_impl *impl = iface;
    TRACE( "iface %p -> error 0x%08lx\n", iface, impl->error_code );
    if (value) *value = impl->error_code;
    return S_OK;
}
static HRESULT WINAPI app_install_status2_get_User( void *iface, void **value )
{
    if (value) *value = NULL;
    return S_OK;
}
static HRESULT WINAPI app_install_status2_get_ReadyForLaunch( void *iface, boolean *value )
{
    struct app_install_status_impl *impl = (struct app_install_status_impl *)((char *)iface - offsetof(struct app_install_status_impl, vtbl2));
    TRACE( "iface %p -> ready %d\n", iface, impl->ready_for_launch );
    if (value) *value = impl->ready_for_launch;
    return S_OK;
}

static const void *app_install_status_vtbl1[] =
{
    app_install_status_QueryInterface,
    app_install_status_AddRef,
    app_install_status_Release,
    app_install_status_GetIids,
    app_install_status_GetRuntimeClassName,
    app_install_status_GetTrustLevel,
    app_install_status_get_InstallState,
    app_install_status_get_DownloadSizeInBytes,
    app_install_status_get_BytesDownloaded,
    app_install_status_get_PercentComplete,
    app_install_status_get_ErrorCode,
};

static const void *app_install_status_vtbl2[] =
{
    app_install_status2_QueryInterface,
    app_install_status2_AddRef,
    app_install_status2_Release,
    app_install_status_GetIids,
    app_install_status_GetRuntimeClassName,
    app_install_status_GetTrustLevel,
    app_install_status2_get_User,
    app_install_status2_get_ReadyForLaunch,
};

static HRESULT WINAPI app_install_event_args_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct app_install_mgr_item_event_args *impl = iface;
    if (!out) return E_INVALIDARG;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI app_install_event_args_AddRef( void *iface )
{
    struct app_install_mgr_item_event_args *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI app_install_event_args_Release( void *iface )
{
    struct app_install_mgr_item_event_args *impl = iface;
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI app_install_event_args_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &app_install_event_args_type, c, i );
}
static HRESULT WINAPI app_install_event_args_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR name[] = L"Windows.ApplicationModel.Store.Preview.InstallControl.AppInstallManagerItemEventArgs";
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, n );
}
static HRESULT WINAPI app_install_event_args_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI app_install_event_args_get_Item( void *iface, void **value )
{
    struct app_install_mgr_item_event_args *impl = iface;
    if (!value) return E_INVALIDARG;
    if (!impl->item) { *value = NULL; return E_FAIL; }
    *value = &impl->item->vtbl1;
    IUnknown_AddRef( (IUnknown *)&impl->item->vtbl1 );
    return S_OK;
}

static const void *app_install_event_args_vtbl[] =
{
    app_install_event_args_QueryInterface,
    app_install_event_args_AddRef,
    app_install_event_args_Release,
    app_install_event_args_GetIids,
    app_install_event_args_GetRuntimeClassName,
    app_install_event_args_GetTrustLevel,
    app_install_event_args_get_Item,
};

static struct app_install_mgr_item_event_args *app_install_event_args_create( struct app_install_item_impl *item )
{
    struct app_install_mgr_item_event_args *args = calloc( 1, sizeof(*args) );
    if (!args) return NULL;
    args->vtbl = app_install_event_args_vtbl;
    winrt_obj_init_flat( &args->core, &app_install_event_args_type, &args->vtbl );
    args->item = item;
    if (item) IUnknown_AddRef( (IUnknown *)&item->vtbl1 );
    return args;
}

static struct app_install_status_impl *app_install_status_create( struct app_install_item_impl *item )
{
    struct app_install_status_impl *st;

    if (!(st = calloc( 1, sizeof(*st) ))) return NULL;
    st->vtbl1 = app_install_status_vtbl1;
    st->vtbl2 = app_install_status_vtbl2;
    winrt_obj_init_flat( &st->core, &app_install_status_type, &st->vtbl1 );
    EnterCriticalSection( &app_install_cs );
    st->state = item->state;
    st->download_size = item->download_size;
    st->bytes_downloaded = item->bytes_downloaded;
    st->percent_complete = item->percent_complete;
    st->error_code = item->error_code;
    st->ready_for_launch = item->ready_for_launch;
    LeaveCriticalSection( &app_install_cs );
    return st;
}

static BOOL app_install_handler_iid( IUnknown *handler, IID *out )
{
    IInspectable *inspectable = NULL;
    IID *iids = NULL;
    ULONG count = 0, i;
    BOOL found = FALSE;

    if (FAILED(IUnknown_QueryInterface( handler, &IID_IInspectable, (void **)&inspectable )))
        return FALSE;
    if (SUCCEEDED(IInspectable_GetIids( inspectable, &count, &iids )) && iids)
    {
        for (i = 0; i < count; i++)
        {
            if (IsEqualGUID( &iids[i], &IID_IUnknown ) ||
                IsEqualGUID( &iids[i], &IID_IInspectable ) ||
                IsEqualGUID( &iids[i], &IID_IAgileObject ) ||
                IsEqualGUID( &iids[i], &IID_IMarshal ))
                continue;
            *out = iids[i];
            found = TRUE;
            break;
        }
        CoTaskMemFree( iids );
    }
    IInspectable_Release( inspectable );
    return found;
}

static HRESULT app_install_add_handler( void *owner, void *handler, INT64 *token )
{
    struct app_install_handler_list *list;
    struct app_install_handler_entry *grown;
    IAgileReference *agile = NULL;
    IUnknown *agile_probe = NULL;
    IID handler_iid = {0};
    BOOL handler_is_agile = FALSE, created = FALSE, has_handler_iid = FALSE;
    SIZE_T new_cap;
    INT64 tok;
    HRESULT hr;

    if (token) *token = 0;
    tok = InterlockedIncrement64( &app_install_next_token );
    if (!handler)
    {
        if (token) *token = tok;
        return S_OK;
    }

    if (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)handler, &IID_IAgileObject, (void **)&agile_probe )))
    {
        IUnknown_Release( agile_probe );
        handler_is_agile = TRUE;
    }
    else if ((has_handler_iid = app_install_handler_iid( (IUnknown *)handler, &handler_iid )))
    {
        if (FAILED(hr = RoGetAgileReference( AGILEREFERENCE_DEFAULT, &handler_iid,
                                             (IUnknown *)handler, &agile )))
        {
            WARN( "handler %p cannot be marshaled across apartments hr=0x%08lx\n", handler, hr );
            agile = NULL;
            has_handler_iid = FALSE;
        }
    }
    else
        WARN( "handler %p exposes no inspectable delegate interface IID; "
              "cross-apartment delivery will be skipped\n", handler );

    EnterCriticalSection( &app_install_cs );
    list = app_install_find_handler_list( owner );
    if (!list)
    {
        if (!(list = calloc( 1, sizeof(*list) )))
        {
            LeaveCriticalSection( &app_install_cs );
            if (agile) IAgileReference_Release( agile );
            return E_OUTOFMEMORY;
        }
        list->owner = owner;
        created = TRUE;
    }
    if (list->count == list->capacity)
    {
        new_cap = list->capacity ? list->capacity * 2 : 4;
        if (!(grown = realloc( list->entries, new_cap * sizeof(*list->entries) )))
        {
            if (created) free( list );
            LeaveCriticalSection( &app_install_cs );
            if (agile) IAgileReference_Release( agile );
            return E_OUTOFMEMORY;
        }
        list->entries = grown;
        list->capacity = new_cap;
    }
    if (created)
    {
        list->next = app_install_handler_lists;
        app_install_handler_lists = list;
    }

    list->entries[list->count].token = tok;
    list->entries[list->count].handler = (IUnknown *)handler;
    IUnknown_AddRef( list->entries[list->count].handler );
    list->entries[list->count].agile = agile;
    list->entries[list->count].handler_iid = handler_iid;
    list->entries[list->count].has_handler_iid = has_handler_iid;
    list->entries[list->count].handler_is_agile = handler_is_agile;
    list->entries[list->count].registering_thread = GetCurrentThreadId();
    list->count++;
    LeaveCriticalSection( &app_install_cs );
    if (token) *token = tok;
    return S_OK;
}

static HRESULT app_install_remove_handler( void *owner, INT64 token )
{
    struct app_install_handler_list *list;
    IUnknown *release_handler = NULL;
    IAgileReference *release_agile = NULL;
    SIZE_T i;

    EnterCriticalSection( &app_install_cs );
    if ((list = app_install_find_handler_list( owner )))
    {
        for (i = 0; i < list->count; i++)
        {
            if (list->entries[i].token == token)
            {
                release_handler = list->entries[i].handler;
                release_agile = list->entries[i].agile;
                if (i + 1 < list->count)
                    memmove( &list->entries[i], &list->entries[i + 1],
                             (list->count - i - 1) * sizeof(list->entries[0]) );
                list->count--;
                break;
            }
        }
    }
    LeaveCriticalSection( &app_install_cs );
    if (release_handler) IUnknown_Release( release_handler );
    if (release_agile) IAgileReference_Release( release_agile );
    return S_OK;
}

static void app_install_destroy_handler_list( void *owner )
{
    struct app_install_handler_list *list = NULL, **link;
    SIZE_T i;

    EnterCriticalSection( &app_install_cs );
    for (link = &app_install_handler_lists; *link; link = &(*link)->next)
    {
        if ((*link)->owner == owner)
        {
            list = *link;
            *link = list->next;
            break;
        }
    }
    LeaveCriticalSection( &app_install_cs );
    if (list)
    {
        for (i = 0; i < list->count; i++)
        {
            if (list->entries[i].handler) IUnknown_Release( list->entries[i].handler );
            if (list->entries[i].agile) IAgileReference_Release( list->entries[i].agile );
        }
        free( list->entries );
        free( list );
    }
}

static void app_install_invoke( IUnknown *handler, void *sender, void *args )
{
    void **vtbl = *(void ***)handler;
    typed_event_invoke_fn invoke = (typed_event_invoke_fn)vtbl[3];

    if (invoke) invoke( handler, sender, args );
}

static void app_install_fire_handlers( void *owner, void *sender, void *args )
{
    struct app_install_handler_entry *snapshot;
    struct app_install_handler_list *list;
    SIZE_T i, count;

    EnterCriticalSection( &app_install_cs );
    list = app_install_find_handler_list( owner );
    count = list ? list->count : 0;
    if (!count)
    {
        LeaveCriticalSection( &app_install_cs );
        return;
    }
    if (!(snapshot = calloc( count, sizeof(*snapshot) )))
    {
        LeaveCriticalSection( &app_install_cs );
        WARN( "out of memory snapshotting %lu handlers\n", (UINT_PTR)count );
        return;
    }
    for (i = 0; i < count; i++)
    {
        snapshot[i] = list->entries[i];
        if (snapshot[i].handler) IUnknown_AddRef( snapshot[i].handler );
        if (snapshot[i].agile) IAgileReference_AddRef( snapshot[i].agile );
    }
    LeaveCriticalSection( &app_install_cs );

    for (i = 0; i < count; i++)
    {
        IUnknown *target = snapshot[i].handler, *proxy = NULL;
        BOOL cross_thread = GetCurrentThreadId() != snapshot[i].registering_thread;

        if (cross_thread && snapshot[i].agile && snapshot[i].has_handler_iid)
        {
            HRESULT hr = IAgileReference_Resolve( snapshot[i].agile, &snapshot[i].handler_iid, (void **)&proxy );
            if (SUCCEEDED(hr) && proxy) target = proxy;
            else proxy = NULL;
        }
        if (cross_thread && target == snapshot[i].handler && !snapshot[i].handler_is_agile)
        {
            WARN( "dropping handler %p registered on thread %lu; marshal to thread %lu failed\n",
                  snapshot[i].handler, snapshot[i].registering_thread, GetCurrentThreadId() );
        }
        else
        {
            app_install_invoke( target, sender, args );
        }
        if (proxy) IUnknown_Release( proxy );
        if (snapshot[i].handler) IUnknown_Release( snapshot[i].handler );
        if (snapshot[i].agile) IAgileReference_Release( snapshot[i].agile );
    }
    free( snapshot );
}

static void app_install_remove_active_item( struct app_install_item_impl *item )
{
    UINT32 i;
    if (!item) return;
    EnterCriticalSection( &app_install_cs );
    for (i = 0; i < app_install_active_count; i++)
    {
        if (app_install_active_items[i] == item)
        {
            memmove( &app_install_active_items[i], &app_install_active_items[i + 1],
                     (app_install_active_count - i - 1) * sizeof(app_install_active_items[0]) );
            app_install_active_count--;
            LeaveCriticalSection( &app_install_cs );
            IUnknown_Release( (IUnknown *)&item->vtbl1 );
            return;
        }
    }
    LeaveCriticalSection( &app_install_cs );
}

void app_install_notify_item_change( struct app_install_item_impl *item, BOOL completed )
{
    struct app_install_mgr_item_event_args *mgr_args;
    struct app_install_status_impl *status;
    void *item_args;

    status = app_install_status_create( item );
    item_args = status ? (void *)&status->vtbl1 : NULL;
    mgr_args = app_install_event_args_create( item );

    if (item_args)
    {
        app_install_fire_handlers( item->status_handlers, &item->vtbl1, item_args );
        if (completed)
            app_install_fire_handlers( item->completed_handlers, &item->vtbl1, item_args );
    }
    else
        WARN( "cannot allocate AppInstallStatus event args for item %p\n", item );

    if (mgr_args)
    {
        app_install_fire_handlers( &app_install_mgr_status_owner,
                                   &app_install_mgr_instance.vtbl1, &mgr_args->vtbl );
        if (completed)
            app_install_fire_handlers( &app_install_mgr_completed_owner,
                                       &app_install_mgr_instance.vtbl1, &mgr_args->vtbl );
    }
    else if (completed)
        WARN( "cannot allocate AppInstallManagerItemEventArgs for item %p\n", item );

    if (mgr_args) IUnknown_Release( (IUnknown *)&mgr_args->vtbl );
    if (status) IUnknown_Release( (IUnknown *)&status->vtbl1 );
    if (completed)
        app_install_remove_active_item( item );
}

static void WINAPI app_install_item_destroy( struct winrt_obj *obj )
{
    struct app_install_item_impl *impl = CONTAINING_RECORD( obj, struct app_install_item_impl, core );

    app_install_destroy_handler_list( impl->completed_handlers );
    app_install_destroy_handler_list( impl->status_handlers );
    if (impl->product_id) WindowsDeleteString( impl->product_id );
    if (impl->package_family_name) WindowsDeleteString( impl->package_family_name );
    free( impl );
}

static const struct winrt_flat_face_entry app_install_item_faces[] =
{
    { &IID_IAppInstallItem, offsetof( struct app_install_item_impl, vtbl1 ) },
    { &IID_IAppInstallItem2, offsetof( struct app_install_item_impl, vtbl2 ) },
    { &IID_IAppInstallItem3, offsetof( struct app_install_item_impl, vtbl3 ) },
    { &IID_IAppInstallItem4, offsetof( struct app_install_item_impl, vtbl4 ) },
};
static const GUID *const app_install_item_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type app_install_item_type =
{
    "Windows.ApplicationModel.Store.Preview.InstallControl.AppInstallItem",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, app_install_item_destroy,
    app_install_item_reject_iids, ARRAY_SIZE( app_install_item_reject_iids ),
    app_install_item_faces, ARRAY_SIZE( app_install_item_faces ),
};

static HRESULT WINAPI app_install_item_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct app_install_item_impl *impl = iface;
    if (!out) return E_INVALIDARG;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static HRESULT WINAPI app_install_item2_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct app_install_item_impl *impl = (struct app_install_item_impl *)((char *)iface - offsetof(struct app_install_item_impl, vtbl2));
    return app_install_item_QueryInterface( &impl->vtbl1, iid, out );
}
static HRESULT WINAPI app_install_item3_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct app_install_item_impl *impl = (struct app_install_item_impl *)((char *)iface - offsetof(struct app_install_item_impl, vtbl3));
    return app_install_item_QueryInterface( &impl->vtbl1, iid, out );
}
static ULONG WINAPI app_install_item_AddRef( void *iface )
{
    struct app_install_item_impl *impl = iface;
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI app_install_item2_AddRef( void *iface )
{
    struct app_install_item_impl *impl = (struct app_install_item_impl *)((char *)iface - offsetof(struct app_install_item_impl, vtbl2));
    return app_install_item_AddRef( &impl->vtbl1 );
}
static ULONG WINAPI app_install_item3_AddRef( void *iface )
{
    struct app_install_item_impl *impl = (struct app_install_item_impl *)((char *)iface - offsetof(struct app_install_item_impl, vtbl3));
    return app_install_item_AddRef( &impl->vtbl1 );
}
static ULONG WINAPI app_install_item_Release( void *iface )
{
    struct app_install_item_impl *impl = iface;
    return winrt_obj_release( &impl->core );
}
static ULONG WINAPI app_install_item2_Release( void *iface )
{
    struct app_install_item_impl *impl = (struct app_install_item_impl *)((char *)iface - offsetof(struct app_install_item_impl, vtbl2));
    return app_install_item_Release( &impl->vtbl1 );
}
static ULONG WINAPI app_install_item3_Release( void *iface )
{
    struct app_install_item_impl *impl = (struct app_install_item_impl *)((char *)iface - offsetof(struct app_install_item_impl, vtbl3));
    return app_install_item_Release( &impl->vtbl1 );
}
static HRESULT WINAPI app_install_item_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &app_install_item_type, c, i );
}
static HRESULT WINAPI app_install_item_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR name[] = L"Windows.ApplicationModel.Store.Preview.InstallControl.AppInstallItem";
    return WindowsCreateString( name, ARRAY_SIZE(name) - 1, n );
}
static HRESULT WINAPI app_install_item_GetTrustLevel( void *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI app_install_item_get_ProductId( void *iface, HSTRING *value )
{
    struct app_install_item_impl *impl = iface;
    TRACE( "item %p -> %s\n", iface, debugstr_hstring(impl->product_id) );
    if (!value) return E_INVALIDARG;
    return WindowsDuplicateString( impl->product_id, value );
}
static HRESULT WINAPI app_install_item_get_PackageFamilyName( void *iface, HSTRING *value )
{
    struct app_install_item_impl *impl = iface;
    int wait_ms = 0;
    HRESULT hr;
    if (!value) return E_INVALIDARG;
    while (wait_ms < 10000)
    {
        EnterCriticalSection( &app_install_cs );
        if (impl->package_family_name && WindowsGetStringLen( impl->package_family_name ) > 0)
        {
            LeaveCriticalSection( &app_install_cs );
            break;
        }
        if (impl->state >= APP_INSTALL_STATE_DOWNLOADING || impl->state == APP_INSTALL_STATE_ERROR || impl->state == APP_INSTALL_STATE_CANCELED)
        {
            LeaveCriticalSection( &app_install_cs );
            break;
        }
        LeaveCriticalSection( &app_install_cs );
        Sleep( 50 );
        wait_ms += 50;
    }
    EnterCriticalSection( &app_install_cs );
    if (!impl->package_family_name || WindowsGetStringLen( impl->package_family_name ) == 0)
    {
        if (impl->package_family_name) WindowsDeleteString( impl->package_family_name );
        WindowsCreateString( impl->product_id ? WindowsGetStringRawBuffer( impl->product_id, NULL ) : L"Unknown",
                             impl->product_id ? WindowsGetStringLen( impl->product_id ) : 7,
                             &impl->package_family_name );
    }
    TRACE( "item %p -> %s (waited %d ms)\n", iface, debugstr_hstring(impl->package_family_name), wait_ms );
    hr = WindowsDuplicateString( impl->package_family_name, value );
    LeaveCriticalSection( &app_install_cs );
    return hr;
}
static HRESULT WINAPI app_install_item_get_InstallType( void *iface, INT32 *value )
{
    struct app_install_item_impl *impl = iface;
    TRACE( "item %p -> %d\n", iface, impl->install_type );
    if (value) *value = impl->install_type;
    return S_OK;
}
static HRESULT WINAPI app_install_item_get_IsUserInitiated( void *iface, boolean *value )
{
    struct app_install_item_impl *impl = iface;
    TRACE( "item %p -> %d\n", iface, impl->is_user_initiated );
    if (value) *value = impl->is_user_initiated;
    return S_OK;
}
static HRESULT WINAPI app_install_item_GetCurrentStatus( void *iface, void **result )
{
    struct app_install_item_impl *impl = iface;
    struct app_install_status_impl *st;
    if (!result) return E_INVALIDARG;
    if (!(st = app_install_status_create( impl ))) return E_OUTOFMEMORY;
    TRACE( "item %p state=%d pct=%.1f ready=%d err=0x%08lx\n", iface, st->state, st->percent_complete, st->ready_for_launch, st->error_code );
    *result = &st->vtbl1;
    return S_OK;
}
static HRESULT WINAPI app_install_item_Cancel( void *iface )
{
    struct app_install_item_impl *impl = iface;
    EnterCriticalSection( &app_install_cs );
    impl->canceled = TRUE;
    impl->state = APP_INSTALL_STATE_CANCELED;
    LeaveCriticalSection( &app_install_cs );
    app_install_notify_item_change( impl, TRUE );
    return S_OK;
}
static HRESULT WINAPI app_install_item_Pause( void *iface )
{
    struct app_install_item_impl *impl = iface;
    EnterCriticalSection( &app_install_cs );
    impl->paused = TRUE;
    impl->state = APP_INSTALL_STATE_PAUSED;
    LeaveCriticalSection( &app_install_cs );
    app_install_notify_item_change( impl, FALSE );
    return S_OK;
}
static HRESULT WINAPI app_install_item_Restart( void *iface )
{
    struct app_install_item_impl *impl = iface;
    EnterCriticalSection( &app_install_cs );
    impl->paused = FALSE;
    if (impl->state == APP_INSTALL_STATE_PAUSED)
        impl->state = APP_INSTALL_STATE_DOWNLOADING;
    LeaveCriticalSection( &app_install_cs );
    app_install_notify_item_change( impl, FALSE );
    return S_OK;
}
static HRESULT WINAPI app_install_item_add_Completed( void *iface, void *handler, INT64 *token )
{
    struct app_install_item_impl *impl = iface;
    TRACE( "item %p handler %p state=%d\n", iface, handler, impl->state );
    return app_install_add_handler( impl->completed_handlers, handler, token );
}
static HRESULT WINAPI app_install_item_remove_Completed( void *iface, INT64 token )
{
    struct app_install_item_impl *impl = iface;
    return app_install_remove_handler( impl->completed_handlers, token );
}
static HRESULT WINAPI app_install_item_add_StatusChanged( void *iface, void *handler, INT64 *token )
{
    struct app_install_item_impl *impl = iface;
    TRACE( "item %p handler %p state=%d\n", iface, handler, impl->state );
    return app_install_add_handler( impl->status_handlers, handler, token );
}
static HRESULT WINAPI app_install_item_remove_StatusChanged( void *iface, INT64 token )
{
    struct app_install_item_impl *impl = iface;
    return app_install_remove_handler( impl->status_handlers, token );
}
static HRESULT WINAPI app_install_item2_CancelWithTelemetry( void *iface, HSTRING cv )
{
    struct app_install_item_impl *impl = (struct app_install_item_impl *)((char *)iface - offsetof(struct app_install_item_impl, vtbl2));
    return app_install_item_Cancel( &impl->vtbl1 );
}
static HRESULT WINAPI app_install_item2_PauseWithTelemetry( void *iface, HSTRING cv )
{
    struct app_install_item_impl *impl = (struct app_install_item_impl *)((char *)iface - offsetof(struct app_install_item_impl, vtbl2));
    return app_install_item_Pause( &impl->vtbl1 );
}
static HRESULT WINAPI app_install_item2_RestartWithTelemetry( void *iface, HSTRING cv )
{
    struct app_install_item_impl *impl = (struct app_install_item_impl *)((char *)iface - offsetof(struct app_install_item_impl, vtbl2));
    return app_install_item_Restart( &impl->vtbl1 );
}
static HRESULT WINAPI app_install_item3_get_Children( void *iface, void **value )
{
    if (value) *value = store_create_empty_app_install_item_vector_view();
    return S_OK;
}
static HRESULT WINAPI app_install_item3_get_ItemOperationsMightAffectOtherItems( void *iface, boolean *value )
{
    if (value) *value = FALSE;
    return S_OK;
}

static const void *app_install_item_vtbl1[] =
{
    app_install_item_QueryInterface,
    app_install_item_AddRef,
    app_install_item_Release,
    app_install_item_GetIids,
    app_install_item_GetRuntimeClassName,
    app_install_item_GetTrustLevel,
    app_install_item_get_ProductId,
    app_install_item_get_PackageFamilyName,
    app_install_item_get_InstallType,
    app_install_item_get_IsUserInitiated,
    app_install_item_GetCurrentStatus,
    app_install_item_Cancel,
    app_install_item_Pause,
    app_install_item_Restart,
    app_install_item_add_Completed,
    app_install_item_remove_Completed,
    app_install_item_add_StatusChanged,
    app_install_item_remove_StatusChanged,
};

static const void *app_install_item_vtbl2[] =
{
    app_install_item2_QueryInterface,
    app_install_item2_AddRef,
    app_install_item2_Release,
    app_install_item_GetIids,
    app_install_item_GetRuntimeClassName,
    app_install_item_GetTrustLevel,
    app_install_item2_CancelWithTelemetry,
    app_install_item2_PauseWithTelemetry,
    app_install_item2_RestartWithTelemetry,
};

static const void *app_install_item_vtbl3[] =
{
    app_install_item3_QueryInterface,
    app_install_item3_AddRef,
    app_install_item3_Release,
    app_install_item_GetIids,
    app_install_item_GetRuntimeClassName,
    app_install_item_GetTrustLevel,
    app_install_item3_get_Children,
    app_install_item3_get_ItemOperationsMightAffectOtherItems,
};

static HRESULT WINAPI app_install_item4_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct app_install_item_impl *impl = (struct app_install_item_impl *)((char *)iface - offsetof(struct app_install_item_impl, vtbl4));
    return app_install_item_QueryInterface( &impl->vtbl1, iid, out );
}
static ULONG WINAPI app_install_item4_AddRef( void *iface )
{
    struct app_install_item_impl *impl = (struct app_install_item_impl *)((char *)iface - offsetof(struct app_install_item_impl, vtbl4));
    return app_install_item_AddRef( &impl->vtbl1 );
}
static ULONG WINAPI app_install_item4_Release( void *iface )
{
    struct app_install_item_impl *impl = (struct app_install_item_impl *)((char *)iface - offsetof(struct app_install_item_impl, vtbl4));
    return app_install_item_Release( &impl->vtbl1 );
}
static HRESULT WINAPI app_install_item4_noop( void *iface, ... ) { return S_OK; }

static const void *app_install_item_vtbl4[32] =
{
    [0] = app_install_item4_QueryInterface,
    [1] = app_install_item4_AddRef,
    [2] = app_install_item4_Release,
    [3] = app_install_item_GetIids,
    [4] = app_install_item_GetRuntimeClassName,
    [5] = app_install_item_GetTrustLevel,
    [6 ... 31] = app_install_item4_noop,
};

static struct app_install_item_impl *app_install_start_item( HSTRING product_id, BOOL repair )
{
    struct app_install_item_impl *item = calloc( 1, sizeof(*item) );
    HANDLE thread;
    const WCHAR *raw;
    const WCHAR *slash;
    if (!item) return NULL;

    item->vtbl1 = app_install_item_vtbl1;
    item->vtbl2 = app_install_item_vtbl2;
    item->vtbl3 = app_install_item_vtbl3;
    item->vtbl4 = app_install_item_vtbl4;
    winrt_obj_init_flat( &item->core, &app_install_item_type, &item->vtbl1 );
    raw = product_id ? WindowsGetStringRawBuffer( product_id, NULL ) : NULL;
    slash = raw ? wcschr( raw, L'/' ) : NULL;
    if (slash)
        WindowsCreateString( raw, slash - raw, &item->product_id );
    else if (product_id)
        WindowsDuplicateString( product_id, &item->product_id );
    else
        WindowsCreateString( L"", 0, &item->product_id );
    WindowsCreateString( L"", 0, &item->package_family_name );
    item->install_type = repair ? 2 : 0;
    item->is_user_initiated = TRUE;
    item->state = APP_INSTALL_STATE_PENDING;
    item->download_size = 0;
    item->bytes_downloaded = 0;
    item->percent_complete = 0.0;
    item->error_code = S_OK;
    item->ready_for_launch = FALSE;

    EnterCriticalSection( &app_install_cs );
    if (app_install_active_count < APP_INSTALL_MAX_ITEMS)
    {
        app_install_active_items[app_install_active_count++] = item;
        winrt_obj_addref( &item->core );
    }
    LeaveCriticalSection( &app_install_cs );

    winrt_obj_addref( &item->core );
    thread = CreateThread( NULL, 0, app_install_worker_proc, item, 0, NULL );
    if (thread) CloseHandle( thread );
    else winrt_obj_release( &item->core );

    return item;
}

static void *app_install_create_active_vector_view( void )
{
    IInspectable *items[APP_INSTALL_MAX_ITEMS];
    UINT32 count, i;
    struct winrt_vector_view *vv;

    EnterCriticalSection( &app_install_cs );
    count = app_install_active_count;
    for (i = 0; i < count; i++)
        items[i] = (IInspectable *)&app_install_active_items[i]->vtbl1;
    vv = store_create_vector_view( count ? items : NULL, count,
        &IID_IVectorView_AppInstallItem, &IID_IIterable_AppInstallItem );
    LeaveCriticalSection( &app_install_cs );
    if (vv) vv->iterator_iid = IID_IIterator_AppInstallItem;
    return vv;
}

static struct app_install_item_impl *app_install_find_by_product( HSTRING prod )
{
    const WCHAR *target = WindowsGetStringRawBuffer( prod, NULL );
    const WCHAR *slash;
    SIZE_T target_len;
    struct app_install_item_impl *found = NULL;
    UINT32 i;
    if (!target) return NULL;
    slash = wcschr( target, L'/' );
    target_len = slash ? (SIZE_T)(slash - target) : wcslen( target );
    EnterCriticalSection( &app_install_cs );
    for (i = 0; i < app_install_active_count; i++)
    {
        const WCHAR *cur = WindowsGetStringRawBuffer( app_install_active_items[i]->product_id, NULL );
        if (cur && (!wcsncmp( cur, target, target_len ) && (!cur[target_len] || cur[target_len] == L'/')))
        {
            found = app_install_active_items[i];
            winrt_obj_addref( &found->core );
            break;
        }
    }
    LeaveCriticalSection( &app_install_cs );
    return found;
}

/* Face 1 methods */
static HRESULT WINAPI app_install_mgr_get_AppInstallItems( void *iface, void **value )
{
    TRACE( "active_count=%u\n", app_install_active_count );
    if (value) *value = app_install_create_active_vector_view();
    return S_OK;
}
static HRESULT WINAPI app_install_mgr_Cancel( void *iface, HSTRING prod )
{
    struct app_install_item_impl *item = app_install_find_by_product( prod );
    if (item)
    {
        app_install_item_Cancel( &item->vtbl1 );
        IUnknown_Release( (IUnknown *)&item->vtbl1 );
    }
    return S_OK;
}
static HRESULT WINAPI app_install_mgr_Pause( void *iface, HSTRING prod )
{
    struct app_install_item_impl *item = app_install_find_by_product( prod );
    if (item)
    {
        app_install_item_Pause( &item->vtbl1 );
        IUnknown_Release( (IUnknown *)&item->vtbl1 );
    }
    return S_OK;
}
static HRESULT WINAPI app_install_mgr_Restart( void *iface, HSTRING prod )
{
    struct app_install_item_impl *item = app_install_find_by_product( prod );
    if (item)
    {
        app_install_item_Restart( &item->vtbl1 );
        IUnknown_Release( (IUnknown *)&item->vtbl1 );
    }
    return S_OK;
}
static HRESULT WINAPI app_install_mgr_ItemCompleted( void *iface, void *handler, INT64 *token )
{
    TRACE( "handler %p\n", handler );
    return app_install_add_handler( &app_install_mgr_completed_owner, handler, token );
}
static HRESULT WINAPI app_install_mgr_remove_ItemCompleted( void *iface, INT64 token )
{
    return app_install_remove_handler( &app_install_mgr_completed_owner, token );
}
static HRESULT WINAPI app_install_mgr_ItemStatusChanged( void *iface, void *handler, INT64 *token )
{
    TRACE( "handler %p\n", handler );
    return app_install_add_handler( &app_install_mgr_status_owner, handler, token );
}
static HRESULT WINAPI app_install_mgr_remove_ItemStatusChanged( void *iface, INT64 token )
{
    return app_install_remove_handler( &app_install_mgr_status_owner, token );
}
static HRESULT WINAPI app_install_mgr_get_AutoUpdateSetting( void *iface, INT32 *setting )
{
    if (setting) *setting = 1; /* Enabled */
    return S_OK;
}
static HRESULT WINAPI app_install_mgr_put_AutoUpdateSetting( void *iface, INT32 setting ) { return S_OK; }
static HRESULT WINAPI app_install_mgr_get_AcquisitionIdentity( void *iface, HSTRING *value )
{
    if (value) WindowsCreateString( L"", 0, value );
    return S_OK;
}
static HRESULT WINAPI app_install_mgr_put_AcquisitionIdentity( void *iface, HSTRING value ) { return S_OK; }
static HRESULT WINAPI app_install_mgr_GetIsApplicableAsync( void *iface, HSTRING p, HSTRING s, void **op )
{
    return store_async_create( NULL, TRUE, TRUE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr_StartAppInstallAsync( void *iface, HSTRING p, HSTRING s, BOOL r, BOOL f, void **op )
{
    struct app_install_item_impl *item = app_install_start_item( p, r );
    WARN( "StartAppInstallAsync product=%s sku=%s repair=%d\n", debugstr_hstring(p), debugstr_hstring(s), r );
    return store_async_create( item ? &item->vtbl1 : NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr_UpdateAppByPackageFamilyNameAsync( void *iface, HSTRING p, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr_SearchForUpdatesAsync( void *iface, HSTRING p, HSTRING s, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr_SearchForAllUpdatesAsync( void *iface, void **op )
{
    return store_async_create( store_create_empty_app_install_item_vector_view(), FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr_IsStoreBlockedByPolicyAsync( void *iface, HSTRING n, HSTRING p, void **op )
{
    return store_async_create( NULL, TRUE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr_GetIsAppAllowedToInstallAsync( void *iface, HSTRING p, void **op )
{
    return store_async_create( NULL, TRUE, TRUE, S_OK, op );
}

static const void *app_install_manager_vtbl1[] =
{
    app_install_mgr_QueryInterface,
    app_install_mgr_AddRef,
    app_install_mgr_Release,
    app_install_mgr_GetIids,
    app_install_mgr_GetRuntimeClassName,
    app_install_mgr_GetTrustLevel,
    app_install_mgr_get_AppInstallItems,
    app_install_mgr_Cancel,
    app_install_mgr_Pause,
    app_install_mgr_Restart,
    app_install_mgr_ItemCompleted,
    app_install_mgr_remove_ItemCompleted,
    app_install_mgr_ItemStatusChanged,
    app_install_mgr_remove_ItemStatusChanged,
    app_install_mgr_get_AutoUpdateSetting,
    app_install_mgr_put_AutoUpdateSetting,
    app_install_mgr_get_AcquisitionIdentity,
    app_install_mgr_put_AcquisitionIdentity,
    app_install_mgr_GetIsApplicableAsync,
    app_install_mgr_StartAppInstallAsync,
    app_install_mgr_UpdateAppByPackageFamilyNameAsync,
    app_install_mgr_SearchForUpdatesAsync,
    app_install_mgr_SearchForAllUpdatesAsync,
    app_install_mgr_IsStoreBlockedByPolicyAsync,
    app_install_mgr_GetIsAppAllowedToInstallAsync,
};

/* Face 2 methods */
static HRESULT WINAPI app_install_mgr2_StartAppInstallWithTelemetryAsync( void *iface, HSTRING p, HSTRING s, BOOL r, BOOL f, HSTRING c, HSTRING b, HSTRING cv, void **op )
{
    struct app_install_item_impl *item = app_install_start_item( p, r );
    WARN( "StartAppInstallWithTelemetryAsync product=%s sku=%s repair=%d\n", debugstr_hstring(p), debugstr_hstring(s), r );
    return store_async_create( item ? &item->vtbl1 : NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr2_UpdateAppByPackageFamilyNameWithTelemetryAsync( void *iface, HSTRING p, HSTRING cv, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr2_SearchForUpdatesWithTelemetryAsync( void *iface, HSTRING p, HSTRING s, HSTRING c, HSTRING cv, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr2_SearchForAllUpdatesWithTelemetryAsync( void *iface, HSTRING cv, void **op )
{
    return store_async_create( store_create_empty_app_install_item_vector_view(), FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr2_GetIsAppAllowedToInstallWithTelemetryAsync( void *iface, HSTRING p, HSTRING s, HSTRING c, HSTRING cv, void **op )
{
    return store_async_create( NULL, TRUE, TRUE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr2_CancelWithTelemetry( void *iface, HSTRING p, HSTRING cv ) { return S_OK; }
static HRESULT WINAPI app_install_mgr2_PauseWithTelemetry( void *iface, HSTRING p, HSTRING cv ) { return S_OK; }
static HRESULT WINAPI app_install_mgr2_RestartWithTelemetry( void *iface, HSTRING p, HSTRING cv ) { return S_OK; }

static const void *app_install_manager_vtbl2[] =
{
    app_install_mgr_QueryInterface,
    app_install_mgr_AddRef,
    app_install_mgr_Release,
    app_install_mgr_GetIids,
    app_install_mgr_GetRuntimeClassName,
    app_install_mgr_GetTrustLevel,
    app_install_mgr2_StartAppInstallWithTelemetryAsync,
    app_install_mgr2_UpdateAppByPackageFamilyNameWithTelemetryAsync,
    app_install_mgr2_SearchForUpdatesWithTelemetryAsync,
    app_install_mgr2_SearchForAllUpdatesWithTelemetryAsync,
    app_install_mgr2_GetIsAppAllowedToInstallWithTelemetryAsync,
    app_install_mgr2_CancelWithTelemetry,
    app_install_mgr2_PauseWithTelemetry,
    app_install_mgr2_RestartWithTelemetry,
};

/* Face 3 methods */
static HRESULT WINAPI app_install_mgr3_StartProductInstallAsync( void *iface, HSTRING p, HSTRING cat, HSTRING fl, HSTRING cl, BOOL r, BOOL f, HSTRING cv, void *vol, void **op )
{
    struct app_install_item_impl *item = app_install_start_item( p, r );
    IInspectable *arr[1];
    struct winrt_vector_view *vv;

    WARN( "StartProductInstallAsync product=%s catalog=%s flight=%s client=%s\n",
          debugstr_hstring(p), debugstr_hstring(cat), debugstr_hstring(fl), debugstr_hstring(cl) );
    if (item)
    {
        arr[0] = (IInspectable *)&item->vtbl1;
        vv = store_create_vector_view( arr, 1, &IID_IVectorView_AppInstallItem, &IID_IIterable_AppInstallItem );
        if (vv) vv->iterator_iid = IID_IIterator_AppInstallItem;
        IUnknown_Release( (IUnknown *)&item->vtbl1 );
        return store_async_create( vv, FALSE, FALSE, S_OK, op );
    }
    return store_async_create( store_create_empty_app_install_item_vector_view(), FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr3_StartProductInstallForUserAsync( void *iface, void *u, HSTRING p, HSTRING cat, HSTRING fl, HSTRING cl, BOOL r, BOOL f, HSTRING cv, void *vol, void **op )
{
    struct app_install_item_impl *item = app_install_start_item( p, r );
    IInspectable *arr[1];
    struct winrt_vector_view *vv;

    WARN( "StartProductInstallForUserAsync user=%p product=%s catalog=%s flight=%s client=%s\n",
          u, debugstr_hstring(p), debugstr_hstring(cat), debugstr_hstring(fl), debugstr_hstring(cl) );
    if (item)
    {
        arr[0] = (IInspectable *)&item->vtbl1;
        vv = store_create_vector_view( arr, 1, &IID_IVectorView_AppInstallItem, &IID_IIterable_AppInstallItem );
        if (vv) vv->iterator_iid = IID_IIterator_AppInstallItem;
        IUnknown_Release( (IUnknown *)&item->vtbl1 );
        return store_async_create( vv, FALSE, FALSE, S_OK, op );
    }
    return store_async_create( store_create_empty_app_install_item_vector_view(), FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr3_UpdateAppByPackageFamilyNameForUserAsync( void *iface, void *u, HSTRING p, HSTRING cv, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr3_SearchForUpdatesForUserAsync( void *iface, void *u, HSTRING p, HSTRING s, HSTRING c, HSTRING cv, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr3_SearchForAllUpdatesForUserAsync( void *iface, void *u, HSTRING cv, void **op )
{
    return store_async_create( store_create_empty_app_install_item_vector_view(), FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr3_GetIsAppAllowedToInstallForUserAsync( void *iface, void *u, HSTRING p, HSTRING s, HSTRING c, HSTRING cv, void **op )
{
    return store_async_create( NULL, TRUE, TRUE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr3_GetIsApplicableForUserAsync( void *iface, void *u, HSTRING p, HSTRING s, void **op )
{
    return store_async_create( NULL, TRUE, TRUE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr3_MoveToFrontOfDownloadQueue( void *iface, HSTRING p, HSTRING cv ) { return S_OK; }

static const void *app_install_manager_vtbl3[] =
{
    app_install_mgr_QueryInterface,
    app_install_mgr_AddRef,
    app_install_mgr_Release,
    app_install_mgr_GetIids,
    app_install_mgr_GetRuntimeClassName,
    app_install_mgr_GetTrustLevel,
    app_install_mgr3_StartProductInstallAsync,
    app_install_mgr3_StartProductInstallForUserAsync,
    app_install_mgr3_UpdateAppByPackageFamilyNameForUserAsync,
    app_install_mgr3_SearchForUpdatesForUserAsync,
    app_install_mgr3_SearchForAllUpdatesForUserAsync,
    app_install_mgr3_GetIsAppAllowedToInstallForUserAsync,
    app_install_mgr3_GetIsApplicableForUserAsync,
    app_install_mgr3_MoveToFrontOfDownloadQueue,
};

/* Face 4 methods */
static HRESULT WINAPI app_install_mgr4_GetFreeUserEntitlementAsync( void *iface, HSTRING s, HSTRING c, HSTRING cv, void **op )
{
    WARN( "GetFreeUserEntitlementAsync storeId=%s campaign=%s cv=%s\n", debugstr_hstring(s), debugstr_hstring(c), debugstr_hstring(cv) );
    return store_async_create( &get_entitlement_result_obj, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr4_GetFreeUserEntitlementForUserAsync( void *iface, void *u, HSTRING s, HSTRING c, HSTRING cv, void **op )
{
    WARN( "GetFreeUserEntitlementForUserAsync user=%p storeId=%s campaign=%s cv=%s\n", u, debugstr_hstring(s), debugstr_hstring(c), debugstr_hstring(cv) );
    return store_async_create( &get_entitlement_result_obj, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr4_GetFreeDeviceEntitlementAsync( void *iface, HSTRING s, HSTRING c, HSTRING cv, void **op )
{
    WARN( "GetFreeDeviceEntitlementAsync storeId=%s campaign=%s cv=%s\n", debugstr_hstring(s), debugstr_hstring(c), debugstr_hstring(cv) );
    return store_async_create( &get_entitlement_result_obj, FALSE, FALSE, S_OK, op );
}

static const void *app_install_manager_vtbl4[] =
{
    app_install_mgr_QueryInterface,
    app_install_mgr_AddRef,
    app_install_mgr_Release,
    app_install_mgr_GetIids,
    app_install_mgr_GetRuntimeClassName,
    app_install_mgr_GetTrustLevel,
    app_install_mgr4_GetFreeUserEntitlementAsync,
    app_install_mgr4_GetFreeUserEntitlementForUserAsync,
    app_install_mgr4_GetFreeDeviceEntitlementAsync,
};

/* Face 5 methods */
static HRESULT WINAPI app_install_mgr5_get_AppInstallItemsWithGroupSupport( void *iface, void **value )
{
    TRACE( "active_count=%u\n", app_install_active_count );
    if (value) *value = app_install_create_active_vector_view();
    return S_OK;
}

static const void *app_install_manager_vtbl5[] =
{
    app_install_mgr_QueryInterface,
    app_install_mgr_AddRef,
    app_install_mgr_Release,
    app_install_mgr_GetIids,
    app_install_mgr_GetRuntimeClassName,
    app_install_mgr_GetTrustLevel,
    app_install_mgr5_get_AppInstallItemsWithGroupSupport,
};

/* Face 6 methods */
static HRESULT WINAPI app_install_mgr6_SearchForAllUpdatesWithOptionsAsync( void *iface, HSTRING cv, HSTRING client_id, void *opts, void **op )
{
    return store_async_create( store_create_empty_app_install_item_vector_view(), FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr6_SearchForAllUpdatesWithOptionsForUserAsync( void *iface, void *user, HSTRING cv, HSTRING client_id, void *opts, void **op )
{
    return store_async_create( store_create_empty_app_install_item_vector_view(), FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr6_SearchForUpdatesWithOptionsAsync( void *iface, HSTRING prod, HSTRING sku, HSTRING cv, HSTRING client_id, void *opts, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr6_SearchForUpdatesWithOptionsForUserAsync( void *iface, void *user, HSTRING prod, HSTRING sku, HSTRING cv, HSTRING client_id, void *opts, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr6_StartProductInstallWithOptionsAsync( void *iface, HSTRING p, HSTRING fl, HSTRING cl, HSTRING cv, void *opts, void **op )
{
    boolean repair = FALSE;
    struct app_install_item_impl *item;
    IInspectable *arr[1];
    struct winrt_vector_view *vv;

    if (opts)
    {
        void *aio_if = NULL;
        if (SUCCEEDED( IUnknown_QueryInterface( (IUnknown *)opts, &IID_IAppInstallOptions, &aio_if ) ) && aio_if)
        {
            aio_get_Repair( aio_if, &repair );
            IUnknown_Release( (IUnknown *)aio_if );
        }
    }
    WARN( "StartProductInstallWithOptionsAsync product=%s flight=%s client=%s repair=%d\n",
          debugstr_hstring(p), debugstr_hstring(fl), debugstr_hstring(cl), repair );
    item = app_install_start_item( p, repair );
    if (item)
    {
        arr[0] = (IInspectable *)&item->vtbl1;
        vv = store_create_vector_view( arr, 1, &IID_IVectorView_AppInstallItem, &IID_IIterable_AppInstallItem );
        if (vv) vv->iterator_iid = IID_IIterator_AppInstallItem;
        IUnknown_Release( (IUnknown *)&item->vtbl1 );
        return store_async_create( vv, FALSE, FALSE, S_OK, op );
    }
    return store_async_create( store_create_empty_app_install_item_vector_view(), FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI app_install_mgr6_StartProductInstallWithOptionsForUserAsync( void *iface, void *u, HSTRING p, HSTRING fl, HSTRING cl, HSTRING cv, void *opts, void **op )
{
    return app_install_mgr6_StartProductInstallWithOptionsAsync( iface, p, fl, cl, cv, opts, op );
}

static const void *app_install_manager_vtbl6[] =
{
    app_install_mgr_QueryInterface,
    app_install_mgr_AddRef,
    app_install_mgr_Release,
    app_install_mgr_GetIids,
    app_install_mgr_GetRuntimeClassName,
    app_install_mgr_GetTrustLevel,
    app_install_mgr6_SearchForAllUpdatesWithOptionsAsync,
    app_install_mgr6_SearchForAllUpdatesWithOptionsForUserAsync,
    app_install_mgr6_SearchForUpdatesWithOptionsAsync,
    app_install_mgr6_SearchForUpdatesWithOptionsForUserAsync,
    app_install_mgr6_StartProductInstallWithOptionsAsync,
    app_install_mgr6_StartProductInstallWithOptionsForUserAsync,
};

static struct app_install_manager_impl app_install_mgr_instance =
{
    app_install_manager_vtbl1,
    app_install_manager_vtbl2,
    app_install_manager_vtbl3,
    app_install_manager_vtbl4,
    app_install_manager_vtbl5,
    app_install_manager_vtbl6,
    L"Windows.ApplicationModel.Store.Preview.InstallControl.AppInstallManager",
};

static HRESULT WINAPI app_install_manager_factory_ActivateInstance( void *iface, IInspectable **instance )
{
    if (instance) *instance = (IInspectable *)&app_install_mgr_instance.vtbl1;
    return S_OK;
}
static const void *app_install_manager_custom_factory_vtbl[] =
{
    winappsdk_factory_QueryInterface,
    winappsdk_AddRef,
    winappsdk_Release,
    winappsdk_GetIids,
    winappsdk_factory_GetRuntimeClassName,
    winappsdk_GetTrustLevel,
    app_install_manager_factory_ActivateInstance,
};
struct winappsdk_factory app_install_manager_custom_factory =
{
    app_install_manager_custom_factory_vtbl, (struct winappsdk_class *)&app_install_mgr_instance
};

/* --- StoreConfiguration --- */
struct store_configuration_factory_impl store_cfg_factory_instance;

static const struct winrt_flat_face_entry store_cfg_faces[] =
{
    { &IID_IStoreConfigurationStatics, offsetof( struct store_configuration_factory_impl, vtbl1 ) },
    { &IID_IStoreConfigurationStatics2, offsetof( struct store_configuration_factory_impl, vtbl2 ) },
    { &IID_IStoreConfigurationStatics3, offsetof( struct store_configuration_factory_impl, vtbl3 ) },
    { &IID_IStoreConfigurationStatics4, offsetof( struct store_configuration_factory_impl, vtbl4 ) },
};
static const GUID *const store_cfg_reject_iids[] =
{
    &IID_IReferenceTracker_wine,
    &IID_IReferenceTrackerManager_local,
};
static const struct winrt_type store_cfg_type =
{
    "Windows.ApplicationModel.Store.Preview.StoreConfiguration",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL,
    store_cfg_reject_iids, ARRAY_SIZE( store_cfg_reject_iids ),
    store_cfg_faces, ARRAY_SIZE( store_cfg_faces ),
};

static HRESULT WINAPI store_cfg_any_face( struct winrt_obj *obj, REFIID iid, void **out )
{
    struct store_configuration_factory_impl *cfg = CONTAINING_RECORD( obj, struct store_configuration_factory_impl, core );
    if (out) *out = (void *)&cfg->vtbl1;
    winrt_obj_addref( obj );
    return S_OK;
}

static HRESULT WINAPI store_cfg_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct store_configuration_factory_impl *cfg = &store_cfg_factory_instance;

    TRACE( "StoreConfigurationFactory::QI iid=%s\n", debugstr_guid(iid) );

    if (!out) return E_INVALIDARG;
    return winrt_obj_qi( &cfg->core, cfg->core.base, iid, out );
}
static ULONG WINAPI store_cfg_AddRef( void *iface ) { return winrt_obj_addref( &store_cfg_factory_instance.core ); }
static ULONG WINAPI store_cfg_Release( void *iface ) { return winrt_obj_release( &store_cfg_factory_instance.core ); }
static HRESULT WINAPI store_cfg_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &store_cfg_type, c, i );
}
static HRESULT WINAPI store_cfg_GetRuntimeClassName( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.ApplicationModel.Store.Preview.StoreConfiguration", 55, n );
}
static HRESULT WINAPI store_cfg_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }

/* StoreHardwareManufacturerInfo ({F292DC08-C654-43AC-A21F-34801C9D3388}) */
static const GUID IID_IStoreHardwareManufacturerInfo =
    { 0xf292dc08, 0xc654, 0x43ac, { 0xa2, 0x1f, 0x34, 0x80, 0x1c, 0x9d, 0x33, 0x88 } };

struct store_hw_info
{
    const void *vtbl;
    struct winrt_obj core;
};

static void WINAPI store_hw_info_destroy( struct winrt_obj *obj )
{
    free( CONTAINING_RECORD( obj, struct store_hw_info, core ) );
}

static const struct winrt_flat_face_entry store_hw_info_faces[] =
{
    { &IID_IStoreHardwareManufacturerInfo, offsetof( struct store_hw_info, vtbl ) },
};
static const GUID *const store_hw_info_reject_iids[] = { &IID_IReferenceTracker_wine };
static const struct winrt_type store_hw_info_type =
{
    "Windows.ApplicationModel.Store.Preview.StoreHardwareManufacturerInfo",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, store_hw_info_destroy,
    store_hw_info_reject_iids, ARRAY_SIZE( store_hw_info_reject_iids ),
    store_hw_info_faces, ARRAY_SIZE( store_hw_info_faces ),
};

static HRESULT WINAPI store_hw_info_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct store_hw_info *impl = iface;
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, impl->core.base, iid, out );
}
static ULONG WINAPI store_hw_info_AddRef( void *iface ) { return winrt_obj_addref( &((struct store_hw_info *)iface)->core ); }
static ULONG WINAPI store_hw_info_Release( void *iface ) { return winrt_obj_release( &((struct store_hw_info *)iface)->core ); }
static HRESULT WINAPI store_hw_info_GetIids( void *iface, ULONG *c, IID **i )
{
    return winrt_obj_get_iids( &store_hw_info_type, c, i );
}
static HRESULT WINAPI store_hw_info_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.ApplicationModel.Store.Preview.StoreHardwareManufacturerInfo";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI store_hw_info_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI store_hw_info_get_HardwareManufacturerId( void *iface, HSTRING *val )
{
    if (!val) return E_POINTER;
    return WindowsCreateString( L"WinePC", 6, val );
}
static HRESULT WINAPI store_hw_info_get_StoreContentModifierId( void *iface, HSTRING *val )
{
    if (!val) return E_POINTER;
    return WindowsCreateString( L"", 0, val );
}
static HRESULT WINAPI store_hw_info_get_ModelName( void *iface, HSTRING *val )
{
    if (!val) return E_POINTER;
    return WindowsCreateString( L"Desktop", 7, val );
}
static HRESULT WINAPI store_hw_info_get_ManufacturerName( void *iface, HSTRING *val )
{
    if (!val) return E_POINTER;
    return WindowsCreateString( L"Wine", 4, val );
}
static const void *store_hw_info_vtbl[] =
{
    store_hw_info_QueryInterface,
    store_hw_info_AddRef,
    store_hw_info_Release,
    store_hw_info_GetIids,
    store_hw_info_GetRuntimeClassName,
    store_hw_info_GetTrustLevel,
    store_hw_info_get_HardwareManufacturerId,
    store_hw_info_get_StoreContentModifierId,
    store_hw_info_get_ModelName,
    store_hw_info_get_ManufacturerName,
};

/* Statics 1 ({728F7FC0-8628-42EC-84A2-07780EB44D8B}):
 *   slot 6:  SetSystemConfiguration
 *   slot 7:  SetMobileOperatorConfiguration
 *   slot 8:  SetStoreWebAccountId
 *   slot 9:  IsStoreWebAccountId
 *   slot 10: get_HardwareManufacturerInfo
 *   slot 11: FilterUnsupportedSystemFeaturesAsync */
static HRESULT WINAPI store_cfg1_SetSystemConfiguration( void *iface, HSTRING m, HSTRING mod, UINT64 exp, HSTRING d ) { return S_OK; }
static HRESULT WINAPI store_cfg1_SetMobileOperatorConfiguration( void *iface, HSTRING m, UINT32 a, UINT32 u ) { return S_OK; }
static HRESULT WINAPI store_cfg1_SetStoreWebAccountId( void *iface, HSTRING id ) { return S_OK; }
static HRESULT WINAPI store_cfg1_IsStoreWebAccountId( void *iface, HSTRING id, boolean *val )
{
    if (val) *val = FALSE;
    return S_OK;
}
static HRESULT WINAPI store_cfg1_get_HardwareManufacturerInfo( void *iface, void **val )
{
    struct store_hw_info *impl;
    if (!val) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->vtbl = store_hw_info_vtbl;
    winrt_obj_init_flat( &impl->core, &store_hw_info_type, &impl->vtbl );
    *val = impl;
    return S_OK;
}
static const GUID IID_IVectorView_StoreSystemFeature =
    { 0xc8f90757, 0xebcf, 0x5f2c, { 0xb9, 0x18, 0x64, 0x87, 0x10, 0x5b, 0x0c, 0xa1 } };
static const GUID IID_IIterable_StoreSystemFeature =
    { 0x98a8577a, 0xb128, 0x5400, { 0x8d, 0x3d, 0x58, 0x65, 0x4e, 0xaa, 0xf9, 0x57 } };
static const GUID IID_IIterator_StoreSystemFeature =
    { 0xd0455b2d, 0xd8aa, 0x557e, { 0x89, 0xa3, 0x63, 0xc3, 0x3e, 0x8c, 0xee, 0x99 } };

static HRESULT WINAPI store_cfg1_FilterUnsupportedSystemFeaturesAsync( void *iface, void *features, void **op )
{
    struct winrt_vector_view *vec = store_create_vector_view( NULL, 0,
        &IID_IVectorView_StoreSystemFeature, &IID_IIterable_StoreSystemFeature );
    if (vec) vec->iterator_iid = IID_IIterator_StoreSystemFeature;
    return store_async_create( vec, FALSE, FALSE, S_OK, op );
}

static const void *store_cfg_vtbl1[] =
{
    store_cfg_QueryInterface,
    store_cfg_AddRef,
    store_cfg_Release,
    store_cfg_GetIids,
    store_cfg_GetRuntimeClassName,
    store_cfg_GetTrustLevel,
    store_cfg1_SetSystemConfiguration,
    store_cfg1_SetMobileOperatorConfiguration,
    store_cfg1_SetStoreWebAccountId,
    store_cfg1_IsStoreWebAccountId,
    store_cfg1_get_HardwareManufacturerInfo,
    store_cfg1_FilterUnsupportedSystemFeaturesAsync,
};

/* Statics 2 */
static HRESULT WINAPI store_cfg2_get_PurchasePromptingPolicy( void *iface, void **val )
{
    if (val) *val = NULL;
    return S_OK;
}
static HRESULT WINAPI store_cfg2_put_PurchasePromptingPolicy( void *iface, void *val ) { return S_OK; }

static const void *store_cfg_vtbl2[] =
{
    store_cfg_QueryInterface,
    store_cfg_AddRef,
    store_cfg_Release,
    store_cfg_GetIids,
    store_cfg_GetRuntimeClassName,
    store_cfg_GetTrustLevel,
    store_cfg2_get_PurchasePromptingPolicy,
    store_cfg2_put_PurchasePromptingPolicy,
};

/* Statics 3 */
static HRESULT WINAPI store_cfg3_HasStoreWebAccount( void *iface, BOOL *val )
{
    if (val) *val = FALSE;
    return S_OK;
}
static HRESULT WINAPI store_cfg3_HasStoreWebAccountForUser( void *iface, void *u, BOOL *val )
{
    if (val) *val = FALSE;
    return S_OK;
}
static HRESULT WINAPI store_cfg3_GetStoreLogDataAsync( void *iface, UINT32 opt, void **op )
{
    return store_async_create( NULL, FALSE, FALSE, S_OK, op );
}
static HRESULT WINAPI store_cfg3_SetStoreWebAccountIdForUser( void *iface, void *u, HSTRING id ) { return S_OK; }
static HRESULT WINAPI store_cfg3_IsStoreWebAccountIdForUser( void *iface, void *u, HSTRING id, BOOL *val )
{
    if (val) *val = FALSE;
    return S_OK;
}
static HRESULT WINAPI store_cfg3_GetPurchasePromptingPolicyForUser( void *iface, void *u, void **val )
{
    if (val) *val = NULL;
    return S_OK;
}
static HRESULT WINAPI store_cfg3_SetPurchasePromptingPolicyForUser( void *iface, void *u, void *val ) { return S_OK; }

static const void *store_cfg_vtbl3[] =
{
    store_cfg_QueryInterface,
    store_cfg_AddRef,
    store_cfg_Release,
    store_cfg_GetIids,
    store_cfg_GetRuntimeClassName,
    store_cfg_GetTrustLevel,
    store_cfg3_HasStoreWebAccount,
    store_cfg3_HasStoreWebAccountForUser,
    store_cfg3_GetStoreLogDataAsync,
    store_cfg3_SetStoreWebAccountIdForUser,
    store_cfg3_IsStoreWebAccountIdForUser,
    store_cfg3_GetPurchasePromptingPolicyForUser,
    store_cfg3_SetPurchasePromptingPolicyForUser,
};

/* Statics 4 */
static HRESULT WINAPI store_cfg4_GetStoreWebAccountId( void *iface, HSTRING *val )
{
    if (val) *val = NULL;
    return S_OK;
}
static HRESULT WINAPI store_cfg4_GetStoreWebAccountIdForUser( void *iface, void *u, HSTRING *val )
{
    if (val) *val = NULL;
    return S_OK;
}
static HRESULT WINAPI store_cfg4_SetEnterpriseStoreWebAccountId( void *iface, HSTRING id ) { return S_OK; }

static const void *store_cfg_vtbl4[] =
{
    store_cfg_QueryInterface,
    store_cfg_AddRef,
    store_cfg_Release,
    store_cfg_GetIids,
    store_cfg_GetRuntimeClassName,
    store_cfg_GetTrustLevel,
    store_cfg4_GetStoreWebAccountId,
    store_cfg4_GetStoreWebAccountIdForUser,
    store_cfg4_SetEnterpriseStoreWebAccountId,
};

struct store_configuration_factory_impl store_cfg_factory_instance =
{
    store_cfg_vtbl1,
    store_cfg_vtbl2,
    store_cfg_vtbl3,
    store_cfg_vtbl4,
    L"Windows.ApplicationModel.Store.Preview.StoreConfiguration",
};

void store_install_object_init( void )
{
    winappsdk_class_object_init( &app_install_options_dummy_cls );
    winappsdk_factory_object_init( &app_install_options_factory );
    winappsdk_class_object_init( &app_update_options_dummy_cls );
    winappsdk_factory_object_init( &app_update_options_factory );
    store_system_feature_object_init();
    web_auth_core_helper_object_init();
    license_manager_object_init();
    winappsdk_class_object_init( &get_entitlement_result_obj );
    winappsdk_factory_object_init( &app_install_manager_custom_factory );
    winrt_obj_init_flat_refs( &app_install_mgr_instance.core, &app_install_manager_type,
                              &app_install_mgr_instance.vtbl1, 1 );
    winrt_obj_init_flat_refs( &store_cfg_factory_instance.core, &store_cfg_type,
                              &store_cfg_factory_instance.vtbl1, 1 );
    store_cfg_factory_instance.core.tracker_face = store_cfg_any_face;
}
