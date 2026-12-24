/* WinRT Windows.ApplicationModel Implementation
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

#ifndef __WINE_WINDOWS_APPLICATIONMODEL_PRIVATE_H
#define __WINE_WINDOWS_APPLICATIONMODEL_PRIVATE_H

#include <stdarg.h>

#define COBJMACROS
#include "windef.h"
#include "winbase.h"
#include "winstring.h"

#include "activation.h"
#include "roapi.h"

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#include "windows.foundation.h"
#define WIDL_using_Windows_ApplicationModel
#define WIDL_using_Windows_Storage
#define WIDL_using_Windows_Storage_Streams
#define WIDL_using_Windows_System
#include "windows.applicationmodel.h"

#include "wine/winrt_object.h"

/* static-singleton winrt_obj initialisers, called from DllMain */
void designmode_object_init( void );
void holographic_object_init( void );
void notes_preview_object_init( void );
void appxactivation_object_init( void );
void appservice_object_init( void );
void main_object_init( void );
void appinfo_object_init( void );
void appextensions_object_init( void );
void package_object_init( void );
void store_collections_object_init( void );
void store_context_object_init( void );
void store_fe3_object_init( void );
void store_install_object_init( void );
void winappsdk_dd_object_init( void );

/* appextensions.c */
extern IActivationFactory *app_extension_catalog_factory;

extern IActivationFactory *package_factory;
extern IActivationFactory *design_mode_factory;
extern IActivationFactory *appinfo_factory;

HRESULT create_package_instance( IPackage **out );
HRESULT appservice_get_activation_factory( const WCHAR *class_name, IActivationFactory **factory );
BOOL package_get_reg_str( const WCHAR *prop_name, WCHAR *buf, DWORD cch );
extern const WCHAR appmodel_reg_key[];

/* ---- main.c: shared WindowsAppSDK static-class surface ------------------- *
 * Every WinAppSDK/Store class below is a singleton: its activation factory
 * hands out the one object, which reports its own class name and answers every
 * method slot past IInspectable with a zeroed out-param. main.c owns the two
 * shared vtbls and the IInspectable method bodies; winappsdk_dd.c and
 * store_install.c instantiate classes from them with the macros here.        */
struct winappsdk_class
{
    const void *vtbl;
    const WCHAR *name;
    struct winrt_obj core;
};

struct winappsdk_factory
{
    const void *vtbl;
    struct winappsdk_class *obj;
    struct winrt_obj core;
};

extern const void *winappsdk_class_vtbl[];
extern const void *winappsdk_factory_vtbl[];

HRESULT WINAPI winappsdk_class_any_face( struct winrt_obj *obj, REFIID iid, void **out );
void winappsdk_class_flat_init( struct winappsdk_class *cls, const struct winrt_type *type, LONG refs );
void winappsdk_class_object_init( struct winappsdk_class *cls );
void winappsdk_factory_object_init( struct winappsdk_factory *factory );

HRESULT WINAPI winappsdk_class_QueryInterface( void *iface, REFIID iid, void **out );
HRESULT WINAPI winappsdk_QueryInterface( void *iface, REFIID iid, void **out );
ULONG WINAPI winappsdk_AddRef( void *iface );
ULONG WINAPI winappsdk_Release( void *iface );
HRESULT WINAPI winappsdk_GetIids( void *iface, ULONG *count, IID **iids );
HRESULT WINAPI winappsdk_GetRuntimeClassName( void *iface, HSTRING *name );
HRESULT WINAPI winappsdk_GetTrustLevel( void *iface, TrustLevel *level );
HRESULT WINAPI winappsdk_zero_out( void *iface, void *out );
HRESULT WINAPI winappsdk_factory_QueryInterface( void *iface, REFIID iid, void **out );
HRESULT WINAPI winappsdk_factory_ActivateInstance( void *iface, IInspectable **instance );
HRESULT WINAPI winappsdk_factory_GetRuntimeClassName( void *iface, HSTRING *name );

#define WINAPPSDK_CLASS( ident, classname ) \
    struct winappsdk_class ident##_obj = { winappsdk_class_vtbl, L##classname }; \
    struct winappsdk_factory ident##_factory = { winappsdk_factory_vtbl, &ident##_obj }; \
    static void ident##_object_init( void ) \
    { winappsdk_class_object_init( &ident##_obj ); winappsdk_factory_object_init( &ident##_factory ); }

#define WINAPPSDK_CLASS_V( ident, vtbl, classname ) \
    struct winappsdk_class ident##_obj = { vtbl, L##classname }; \
    struct winappsdk_factory ident##_factory = { winappsdk_factory_vtbl, &ident##_obj }; \
    static void ident##_object_init( void ) \
    { winappsdk_class_object_init( &ident##_obj ); winappsdk_factory_object_init( &ident##_factory ); }

/* ---- winappsdk_dd.c: WinAppSDK Dynamic Dependencies ---------------------- */
extern struct winappsdk_factory deployment_manager_factory;
extern struct winappsdk_factory deployment_init_options_factory;
extern struct winappsdk_factory deployment_result_factory;
extern struct winappsdk_factory package_dependency_factory;
extern struct winappsdk_factory package_dependency_context_factory;
extern struct winappsdk_factory add_package_dependency_options_factory;
extern struct winappsdk_factory create_package_dependency_options_factory;
extern struct winappsdk_factory package_dependency_rank_factory;
extern struct winappsdk_factory environment_manager_factory;

/* ---- store_install.c: Store, AppInstallManager, StoreContext -------------- */
struct store_configuration_factory_impl
{
    const void *vtbl1;
    const void *vtbl2;
    const void *vtbl3;
    const void *vtbl4;
    const WCHAR *name;
    struct winrt_obj core;
};

extern struct store_configuration_factory_impl store_cfg_factory_instance;
extern struct winappsdk_factory app_install_manager_custom_factory;
extern struct winappsdk_factory app_install_options_factory;
extern struct winappsdk_factory app_update_options_factory;
extern struct winappsdk_factory store_system_feature_factory;
extern struct winappsdk_factory web_auth_core_helper_factory;
extern struct winappsdk_factory license_manager_factory;
extern struct winappsdk_factory store_context_custom_factory;

/* ---- store_install.c / store_fe3.c: AppInstallManager + FE3 download ----- */
#define APP_INSTALL_MAX_HANDLERS 16

struct app_install_handler_slot
{
    INT64 token;
    IUnknown *handler;
};

enum app_install_state_val
{
    APP_INSTALL_STATE_PENDING = 0,
    APP_INSTALL_STATE_STARTING = 1,
    APP_INSTALL_STATE_ACQUIRING_LICENSE = 2,
    APP_INSTALL_STATE_DOWNLOADING = 3,
    APP_INSTALL_STATE_RESTORING_DATA = 4,
    APP_INSTALL_STATE_INSTALLING = 5,
    APP_INSTALL_STATE_COMPLETED = 6,
    APP_INSTALL_STATE_CANCELED = 7,
    APP_INSTALL_STATE_PAUSED = 8,
    APP_INSTALL_STATE_ERROR = 9,
};

struct app_install_item_impl
{
    const void *vtbl1;
    const void *vtbl2;
    const void *vtbl3;
    const void *vtbl4;
    struct winrt_obj core;
    HSTRING product_id;
    HSTRING package_family_name;
    INT32 install_type;
    boolean is_user_initiated;
    INT32 state;
    UINT64 download_size;
    UINT64 bytes_downloaded;
    double percent_complete;
    HRESULT error_code;
    boolean ready_for_launch;
    BOOL canceled;
    BOOL paused;
    struct app_install_handler_slot completed_handlers[APP_INSTALL_MAX_HANDLERS];
    struct app_install_handler_slot status_handlers[APP_INSTALL_MAX_HANDLERS];
};

extern CRITICAL_SECTION app_install_cs;
void app_install_notify_item_change( struct app_install_item_impl *item, BOOL completed );
DWORD WINAPI app_install_worker_proc( void *param );

#define DEFINE_IINSPECTABLE_( pfx, iface_type, impl_type, impl_from, iface_mem, expr )             \
    static inline impl_type *impl_from( iface_type *iface )                                        \
    {                                                                                              \
        return CONTAINING_RECORD( iface, impl_type, iface_mem );                                   \
    }                                                                                              \
    static HRESULT WINAPI pfx##_QueryInterface( iface_type *iface, REFIID iid, void **out )        \
    {                                                                                              \
        impl_type *impl = impl_from( iface );                                                      \
        return IInspectable_QueryInterface( (IInspectable *)(expr), iid, out );                    \
    }                                                                                              \
    static ULONG WINAPI pfx##_AddRef( iface_type *iface )                                          \
    {                                                                                              \
        impl_type *impl = impl_from( iface );                                                      \
        return IInspectable_AddRef( (IInspectable *)(expr) );                                      \
    }                                                                                              \
    static ULONG WINAPI pfx##_Release( iface_type *iface )                                         \
    {                                                                                              \
        impl_type *impl = impl_from( iface );                                                      \
        return IInspectable_Release( (IInspectable *)(expr) );                                     \
    }                                                                                              \
    static HRESULT WINAPI pfx##_GetIids( iface_type *iface, ULONG *iid_count, IID **iids )         \
    {                                                                                              \
        impl_type *impl = impl_from( iface );                                                      \
        return IInspectable_GetIids( (IInspectable *)(expr), iid_count, iids );                    \
    }                                                                                              \
    static HRESULT WINAPI pfx##_GetRuntimeClassName( iface_type *iface, HSTRING *class_name )      \
    {                                                                                              \
        impl_type *impl = impl_from( iface );                                                      \
        return IInspectable_GetRuntimeClassName( (IInspectable *)(expr), class_name );             \
    }                                                                                              \
    static HRESULT WINAPI pfx##_GetTrustLevel( iface_type *iface, TrustLevel *trust_level )        \
    {                                                                                              \
        impl_type *impl = impl_from( iface );                                                      \
        return IInspectable_GetTrustLevel( (IInspectable *)(expr), trust_level );                  \
    }
#define DEFINE_IINSPECTABLE( pfx, iface_type, impl_type, base_iface )                              \
    DEFINE_IINSPECTABLE_( pfx, iface_type, impl_type, impl_from_##iface_type, iface_type##_iface, &impl->base_iface )

extern IActivationFactory *notes_preview_factory;
extern IActivationFactory *holographic_preview_factory;
extern IActivationFactory *notes_show_options_factory;

#endif

HRESULT WINAPI appmodel_DllGetClassObject( REFCLSID clsid, REFIID riid, void **out );
