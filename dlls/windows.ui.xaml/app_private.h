/* WinRT Windows.UI.Xaml Application family: shared internals for
 * application.c, resource_dict.c, xaml_window.c, core_input.c,
 * core_window_wrap.c and app_identity.c.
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

#ifndef __WINE_WINDOWS_UI_XAML_APP_PRIVATE_H
#define __WINE_WINDOWS_UI_XAML_APP_PRIVATE_H

#include "private.h"
#include "uwp_guids.h"

/* ---- Application object (application.c) ---- */
struct application
{
    IApplication IApplication_iface;
    IInspectable inner_iface;
    IInspectable ms_IApplication_iface;
    IInspectable overrides_uwp_iface;
    IInspectable metadata_provider_iface;
    LONG ref;
    IInspectable *outer;
    IInspectable *resources;   /* lazy Windows.Foundation.Collections.PropertySet for the Resources QI set */
    struct xaml_event_registry unhandled_exception_reg;
    struct xaml_event_registry suspending_reg;
    struct xaml_event_registry resuming_reg;
};
extern struct application *current_application;

/* ---- ICoreWindowInterop (not in the generated headers) ---- */
typedef struct ICoreWindowInterop ICoreWindowInterop;
typedef struct ICoreWindowInteropVtbl
{
    HRESULT (WINAPI *QueryInterface)( ICoreWindowInterop *This, REFIID riid, void **ppvObject );
    ULONG (WINAPI *AddRef)( ICoreWindowInterop *This );
    ULONG (WINAPI *Release)( ICoreWindowInterop *This );
    HRESULT (WINAPI *GetWindowHandle)( ICoreWindowInterop *This, HWND *hwnd );
    HRESULT (WINAPI *SetMessageHandled)( ICoreWindowInterop *This, boolean value );
} ICoreWindowInteropVtbl;
struct ICoreWindowInterop { const ICoreWindowInteropVtbl *lpVtbl; };

/* ---- CoreWindow wrapper (core_window_wrap.c) ---- */
struct xaml_core_window
{
    ICoreWindow ICoreWindow_iface;
    ICoreWindowInterop ICoreWindowInterop_iface;
    LONG ref;
    ICoreWindow *inner;
    HWND hwnd;
    POINT last_pos;
    BOOL has_pos;
    BOOL pointer_inside;
    BOOL has_capture;
    struct xaml_event_registry pointer_pressed;
    struct xaml_event_registry pointer_moved;
    struct xaml_event_registry pointer_released;
    struct xaml_event_registry pointer_wheel_changed;
    struct xaml_event_registry pointer_entered;
    struct xaml_event_registry pointer_exited;
    struct xaml_event_registry pointer_capture_lost;
    struct xaml_event_registry key_down;
    struct xaml_event_registry key_up;
    struct xaml_event_registry character_received;
    EventRegistrationToken key_down_inner_tokens[64];
    EventRegistrationToken key_up_inner_tokens[64];
    EventRegistrationToken character_received_inner_tokens[64];
};

struct xaml_core_window *as_xaml_core_window( ICoreWindow *cw );
ICoreWindow *wrap_core_window( ICoreWindow *inner );

/* ---- Input event plumbing (core_input.c) ---- */
extern CRITICAL_SECTION xaml_event_cs;
BOOL xaml_cw_fire_key_event( struct xaml_core_window *cw, UINT msg, WPARAM wparam, LPARAM lparam );
void xaml_cw_fire_pointer_event( struct xaml_core_window *cw, enum xaml_pointer_event_kind kind,
                                 const struct xaml_pointer_info *info );
HRESULT notify_inner_core_window_key( HWND hwnd, UINT msg, WPARAM wparam );
extern const GUID IID_ICoreWindowInterop;

/* ---- Package identity (app_identity.c) ---- */
void xaml_apply_window_icon( HWND top );
const WCHAR *xaml_package_display_name( void );
extern const void *app_meta_provider_vtbl[];

/* ---- ResourceDictionary (resource_dict.c) ---- */
#ifndef IID_IPropertySet
#define IID_IPropertySet IID___x_ABI_CWindows_CFoundation_CCollections_CIPropertySet
#endif
HRESULT xaml_resource_dictionary_create( void **out );

/* ---- XAML Window (xaml_window.c) ---- */
typedef struct IWindowNative IWindowNative;
typedef struct IWindowNativeVtbl
{
    HRESULT (WINAPI *QueryInterface)( IWindowNative *This, REFIID riid, void **ppvObject );
    ULONG (WINAPI *AddRef)( IWindowNative *This );
    ULONG (WINAPI *Release)( IWindowNative *This );
    HRESULT (WINAPI *GetWindowHandle)( IWindowNative *This, HWND *hwnd );
} IWindowNativeVtbl;
struct IWindowNative { const IWindowNativeVtbl *lpVtbl; };

/* WinUI3 XamlRoot private face (dxaml idl microsoft.ui.xaml.xamlroot.idl):
 * DXAML elements forward QI(IXamlRootNative) to their XamlRoot, and the
 * WebView2 control consumes HostWindow to place its browser controller
 * window.  Served by the shared root singleton below (xaml_window.c). */
typedef struct IXamlRootNative IXamlRootNative;
typedef struct IXamlRootNativeVtbl
{
    HRESULT (WINAPI *QueryInterface)( IXamlRootNative *This, REFIID riid, void **ppvObject );
    ULONG (WINAPI *AddRef)( IXamlRootNative *This );
    ULONG (WINAPI *Release)( IXamlRootNative *This );
    HRESULT (WINAPI *GetHostWindow)( IXamlRootNative *This, HWND *hwnd );
} IXamlRootNativeVtbl;
struct IXamlRootNative { const IXamlRootNativeVtbl *lpVtbl; };
extern const GUID IID_IXamlRootNative;
extern struct IXamlRootNative xamlroot_native_iface;

struct xaml_window
{
    IInspectable IInspectable_iface;
    IInspectable IWindow2_iface;
    IInspectable uwp_IWindow2_iface;
    IInspectable IWindow3_iface;
    IInspectable IWindowPrivate_iface;
    IInspectable ms_IWindow_iface;
    IInspectable ms_IWindow2_iface;
    IWindowNative IWindowNative_iface;
    const void **IWeakReferenceSource_iface;
    LONG ref;
    IInspectable *content;
    ICoreWindow *core_window;
    IDCompositionDesktopDevice *dcomp_device;
    IDCompositionTarget *dcomp_target;
    IDCompositionVisual2 *dcomp_root_visual;
    IDCompositionVisual2 *dcomp_overlay_visual;
    IDXGISwapChain1 *swapchain;
    BOOL swapchain_is_composition;
    BOOL scp_timer_armed;
    ID3D11Device *d3d11_dev;
    ID3D11DeviceContext *d3d11_ctx;
    HWND target_hwnd;
    UINT width, height;
    HDC retained_dc;
    HBITMAP retained_bmp;
    HBITMAP retained_old_bmp;
    void *retained_bits;
    UINT retained_width;
    UINT retained_height;
    BOOL retained_valid;
    BOOL gpu_active;
    BOOL gpu_rendered_once;
    RECT dirty_rect;
    BOOL has_dirty_rect;
    BOOL core_window_subscribed;
    void *activated_handlers[8];
    int activated_handler_count;
    void *visibility_handlers[8];
    int visibility_handler_count;
    BOOL is_active;
    struct
    {
        const void **vtbl;
        struct xaml_window *win;
    } weakref;
};

#define XAML_SCP_DIRTY_TIMER_ID 0x58534350

extern struct xaml_window global_xaml_window;
extern struct xaml_window *xaml_window_get_current( void );
extern volatile LONG g_xaml_window_dirty;
extern __thread BOOL g_in_xaml_present;
extern WCHAR xaml_explicit_title[128];
extern IActivationFactory *win_factory;
extern const GUID IID_IWindowStatics;
extern const GUID IID_IWindowStatics2;
extern const GUID IID_IWindowStatics_WinUI;
extern const GUID IID_IWindowFactory_WinUI;
extern const GUID IID_IWindow_Mcg;
extern const GUID IID_IApplicationOverrides_WinUI;
extern const GUID IID_IApplicationOverrides_UWP;
ICoreWindow *ensure_core_window( struct xaml_window *impl );
void xaml_window_ensure_subclass( struct xaml_window *impl, HWND hwnd );
void xaml_window_subscribe_core_window( struct xaml_window *impl );
HRESULT xaml_window_present( struct xaml_window *impl );
void xaml_window_refresh_present( HWND hwnd );
void xaml_present_on_paint( HWND top, const RECT *rc );
void xaml_get_layout_metrics( HWND hwnd, SIZE *client, float *scale );
void xaml_get_host_window_size( UINT *out_w, UINT *out_h );
void xaml_set_active_swapchain_panel( void *el, void *sc );
HRESULT xaml_attach_swapchain_panel_content( IUnknown *content, IDCompositionVisual2 **slot );
HRESULT xaml_attach_swapchain_panel_handle( HANDLE h, IDCompositionVisual2 **slot );

/* ---- CoreApplication-view implicit window content binding ---- */
void xbf_coreview_root_store( struct uwp_element *el );
void xbf_coreview_root_store_inst( void *inst );
IInspectable *xbf_coreview_root_take( void );
void xaml_window_bind_coreview_root( void );

#endif /* __WINE_WINDOWS_UI_XAML_APP_PRIVATE_H */
