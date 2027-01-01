/* WinRT Windows.UI.Xaml Implementation
 *
 * Copyright (C) 2025 Mohamad Al-Jaf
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

#ifndef __WINE_WINDOWS_UI_XAML_PRIVATE_H
#define __WINE_WINDOWS_UI_XAML_PRIVATE_H

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define COBJMACROS
#include "windef.h"
#include "winbase.h"
#include "winstring.h"

#include "activation.h"
#include "roapi.h"
#include "windowscontracts.h"

#include "wine/debug.h"
#include "wine/winrt_tracker_face.h"

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#define WIDL_using_Windows_Devices_Input
#define WIDL_using_Windows_UI
#define WIDL_using_Windows_UI_Input
#define WIDL_using_Windows_UI_Core
#define WIDL_using_Windows_ApplicationModel_Core
#define WIDL_using_Windows_UI_Xaml
#define WIDL_using_Windows_UI_Xaml_Controls
#define WIDL_using_Windows_UI_Xaml_Interop

#include "windows.foundation.h"
#include "windows.devices.input.h"
#include "windows.ui.h"
#include "windows.applicationmodel.core.h"
#include "windows.ui.input.h"
#include "windows.ui.core.h"
#include "windows.ui.xaml.h"

#include "dxgi.h"
#include <dxgi1_2.h>
#include <d3d11.h>
#include <d2d1_1.h>
#include <dcomp.h>
#include "windows.ui.xaml.media.dxinterop.h"

/* Table-driven IID dispatch (wine/winrt_object.h).  Included after the WIDL
 * interface headers so objbase.h/unknwn.h declarations resolve against the
 * generated projections.  uwp_qi_events.c now takes the same bridge: its local
 * CoTaskMemAlloc declaration was dropped once objbase.h arrived through here. */
#include "wine/winrt_object.h"

extern IActivationFactory *color_helper_factory;
extern IActivationFactory *size_helper_factory;
void color_helper_objects_init( void );
void xbh_objects_init( void );
void fe_binding_objects_init( void );
void controls_page_objects_init( void );
void qi_events_objects_init( void );
void uwp_brush_objects_init( void );
void core_input_objects_init( void );
void text_grid_objects_init( void );
void frame_objects_init( void );
void application_objects_init( void );
void xaml_window_objects_init( void );
void winui_controls_objects_init( void );
void resource_dict_objects_init( void );
void swapchain_panel_objects_init( void );
void uwp_statics_objects_init( void );
void uwp_statics_controls_objects_init( void );
void dp_storyboard_objects_init( void );
void uwp_factories_objects_init( void );
void uwp_xaml_objects_init( void );
void uwp_depobj_objects_init( void );
void wv2_async_profile_objects_init( void );
/* Phase A4a: migrated storyboard/VSM static class factory vtbl slots.  The
 * shared act/comp tables are copied from uwp_cf_act/comp_vtbl in
 * dp_storyboard_objects_init() and their first six slots route the selected
 * fixed factories through winrt_object.h flat cores; remaining slots keep the
 * historical activation/composable callbacks. */
HRESULT WINAPI dp_cf_QI( IActivationFactory *iface, REFIID iid, void **out );
ULONG WINAPI dp_cf_AddRef( IActivationFactory *iface );
ULONG WINAPI dp_cf_Release( IActivationFactory *iface );
HRESULT WINAPI dp_cf_GetIids( IActivationFactory *iface, ULONG *cnt, IID **iids );
HRESULT WINAPI dp_cf_GetRuntimeClassName( IActivationFactory *iface, HSTRING *name );
HRESULT WINAPI dp_cf_GetTrustLevel( IActivationFactory *iface, TrustLevel *lvl );
extern const void *dp_static_factory_act_vtbl[16];
extern const void *dp_static_factory_comp_vtbl[64];
extern IActivationFactory *frame_factory;
extern IActivationFactory *page_factory;
extern IActivationFactory *grid_factory;
extern IActivationFactory *row_def_factory;
extern IActivationFactory *col_def_factory;
extern IActivationFactory *coll_factory;
extern IActivationFactory *swapchain_panel_factory;
extern IActivationFactory *application_factory;
extern IActivationFactory *window_factory;
extern IActivationFactory *property_metadata_factory;
extern IActivationFactory *dependency_property_factory;
extern IActivationFactory *webview2_factory;
extern IActivationFactory *cwv2_env_factory;
extern IActivationFactory *user_control_factory;
extern IActivationFactory *content_control_factory;
extern IActivationFactory *element_factory;
extern IActivationFactory *resource_dictionary_factory;
extern IActivationFactory *canvas_factory;

/* Dispatch-layer counters, dumped once at DLL detach through the xaml TRACE
 * channel.  Counts are plain increments: they only serve profiling runs and
 * are approximate under contention. */
struct xaml_dispatch_stats
{
    UINT64 set_member_calls;
    UINT64 set_member_obj_calls;
    UINT64 set_member_getmember_calls;
    UINT64 set_member_getmember_ok;
    UINT64 set_member_key_lookups;
    UINT64 set_member_key_unique;
    UINT64 set_member_plan_hits;
    UINT64 set_member_plan_misses;
    UINT64 xaml_qi_calls;
    UINT64 xaml_qi_inline_hits;
    UINT64 xaml_qi_generic_hits;
    UINT64 xaml_qi_misses;
    UINT64 xbf_push_object;
    UINT64 xbf_set_prop;
    UINT64 xbf_pop_object;
    UINT64 xbf_meta_ops;
    UINT64 xbf_op_counts[256];
    UINT64 rd_lookup_calls;
    UINT64 rd_lookup_hits;
    UINT64 rd_lookup_misses;
    UINT64 rd_bucket_find_calls;
    UINT64 rd_bucket_hash_matches;
    UINT64 rd_bucket_hash_skips;
    UINT64 rd_bucket_str_eqs;
    UINT64 dp_name_calls;
    UINT64 dp_name_hits;
    UINT64 dp_name_misses;
    UINT64 class_flags_plan_hits;
    UINT64 class_flags_plan_misses;
    UINT64 class_flags_plan_hash_skips;
    UINT64 class_flags_plan_str_eqs;
    UINT64 class_flags_plan_probe_calls;
    UINT64 class_flags_plan_probe_skips;
    UINT64 class_flags_plan_exact_calls;
    UINT64 class_flags_plan_exact_skips;
    UINT64 name_intern_calls;
    UINT64 name_intern_hits;
    UINT64 name_intern_misses;
    UINT64 name_intern_hash_skips;
    UINT64 name_intern_str_eqs;
    UINT64 find_name_calls;
    UINT64 find_name_id_skips;
    UINT64 find_name_str_eqs;
    UINT64 find_name_matches;
    UINT64 classify_plan_hits;
    UINT64 classify_plan_misses;
    UINT64 elem_create_plan_hits;
    UINT64 elem_create_plan_misses;
};
extern struct xaml_dispatch_stats xaml_dispatch_stats;
ULONGLONG uwp_class_name_hash64( const WCHAR *cls );
void xaml_dispatch_stats_note_set_key( const WCHAR *owner, const WCHAR *prop );
void xaml_dispatch_stats_dump( void );
void uwp_dp_dispatch_init( void );
int uwp_dp_name_id( const WCHAR *name );
HRESULT dependency_property_create( IPropertyMetadata *metadata, IDependencyProperty **out );
HRESULT xaml_create_page( void *type_name_ptr, IInspectable **out );
HRESULT xaml_create_dcomp_visual( IDCompositionVisual **out_visual );
HRESULT element_create_typed( const WCHAR *class_name, void **instance );
void xaml_layout_render( HWND hwnd, HDC hdc, int width, int height, IInspectable *content );
BOOL xaml_layout_render_gpu( HWND hwnd, int width, int height, IInspectable *content,
                             ID3D11Device *dev, ID3D11DeviceContext *ctx, IDXGISwapChain1 *swapchain );
void xaml_gpu_release_rtv( void );
void xaml_gpu_shutdown( void );
BOOL xaml_has_active_swapchain_panel( void );
BOOL xaml_gpu_begin_frame( ID3D11Device *dev, ID3D11DeviceContext *ctx, IDXGISwapChain1 *swapchain,
                           UINT width, UINT height, COLORREF clear_color );
void xaml_gpu_set_clip( const RECT *clip_rc );
void xaml_gpu_get_clip( BOOL *has_clip, RECT *clip_rc );
void xaml_gpu_push_rect( float x0, float y0, float x1, float y1, const RECT *clip_rc,
                         float radius, UINT32 fill_argb, UINT32 border_argb,
                         float border_thickness, float opacity );
void xaml_gpu_push_rect_radii( float x0, float y0, float x1, float y1, const RECT *clip_rc,
                               float r_tl, float r_tr, float r_br, float r_bl,
                               UINT32 fill_argb, UINT32 border_argb,
                               float border_thickness, float opacity );
void xaml_gpu_push_gradient_rect( float x0, float y0, float x1, float y1, const RECT *clip_rc,
                                  float radius, UINT32 color0_argb, UINT32 color1_argb,
                                  float start_x, float start_y, float end_x, float end_y,
                                  float stop0, float stop1, float opacity );
void xaml_gpu_push_ring( float x0, float y0, float x1, float y1, const RECT *clip_rc,
                         UINT32 color_argb, float thickness, BOOL arc_mode,
                         float start_angle, float sweep_angle );
extern volatile LONG g_xaml_has_active_progress_ring;
void xaml_gpu_push_text( ID3D11DeviceContext *ctx, const WCHAR *text, int font_height, int font_weight,
                         UINT dt_flags, const RECT *rc, const RECT *clip_rc, COLORREF color, float opacity );
void xaml_gpu_push_text_font( ID3D11DeviceContext *ctx, const WCHAR *text, const WCHAR *font_family,
                              int font_height, int font_weight, UINT dt_flags, const RECT *rc,
                              const RECT *clip_rc, COLORREF color, float opacity );
BOOL xaml_gpu_font_has_glyphs( const WCHAR *font_family, const WCHAR *text );
void xaml_gpu_push_image( ID3D11DeviceContext *ctx, UINT64 img_key, const BYTE *bgra_pixels,
                          UINT img_w, UINT img_h, const RECT *dst_rc, const RECT *clip_rc );
void xaml_gpu_push_image_uv( ID3D11DeviceContext *ctx, UINT64 img_key, const BYTE *bgra_pixels,
                             UINT img_w, UINT img_h, UINT frame_seq, const RECT *dst_rc,
                             const float uv_crop[4], const RECT *clip_rc );
void xaml_gpu_push_image_uv_rounded( ID3D11DeviceContext *ctx, UINT64 img_key, const BYTE *bgra_pixels,
                                     UINT img_w, UINT img_h, UINT frame_seq, const RECT *dst_rc,
                                     const float uv_crop[4], const RECT *clip_rc, float radius, float opacity );
void xaml_gpu_push_image_uv_pitched( ID3D11DeviceContext *ctx, UINT64 img_key, const BYTE *bgra_pixels,
                                     UINT row_pitch, UINT img_w, UINT img_h, UINT frame_seq,
                                     const RECT *dst_rc, const float uv_crop[4], const RECT *clip_rc );
BOOL xaml_gpu_end_frame( ID3D11DeviceContext *ctx, IDXGISwapChain1 *swapchain,
                         UINT *out_instances, UINT *out_hits, UINT *out_misses );
HRESULT xaml_window_present_current( void );
void xaml_mark_window_dirty( void );
void xaml_fire_all_loaded( void );
void xaml_register_loaded( void *handler, IInspectable *sender );
#define WM_APP_WV2_START (WM_APP + 0x57)
#define XAML_DEFAULT_CLIENT_SIZE ((SIZE){ 1024, 768 })
void xaml_get_layout_metrics( HWND hwnd, SIZE *client, float *scale );
HWND xaml_get_window_hwnd( void );
HWND xaml_find_core_window( void );
void xaml_package_warm( void );
IDCompositionVisual *xaml_get_dcomp_root_visual( void );
void xaml_dcomp_commit( void );
void xaml_wv2_on_window_ready( HWND hwnd, UINT width, UINT height );
void xaml_wv2_on_window_resize( HWND hwnd, UINT width, UINT height );
void xaml_wv2_handle_start_msg( LPARAM lparam );
IActivationFactory *xaml_get_ecp_factory( void );
IActivationFactory *xaml_get_comp_target_factory( void );
IActivationFactory *xaml_get_ceol_factory( void );
HRESULT xaml_dp_get_default_value( void *dp, IInspectable **out );
HRESULT WINAPI uwp_do_get_DispatcherQueue( void *iface, void **value );
/* Runtime app capabilities, probed from the running application's own
 * COM/WinRT surface (IXamlMetadataProvider QI), not from package-family tables. */
struct xaml_app_caps
{
    BOOL winui3;                 /* App answers IXamlMetadataProvider(WinUI3): Microsoft.UI.Xaml family */
};

BOOL xaml_is_builtin_dp( const void *dp );
const WCHAR *xaml_dp_get_name( const void *dp );
int xaml_dp_get_id( const void *dp );
void xaml_dp_addref( void *dp );
void xaml_dp_release( void *dp );
void xaml_dp_set_name( void *dp, const WCHAR *name );
IPropertyMetadata *xaml_dp_get_metadata( const void *dp );
IPropertyChangedCallback *xaml_pm_get_callback( IPropertyMetadata *pm );
IInspectable *xaml_pm_get_default_value( IPropertyMetadata *pm );

const struct xaml_app_caps *xaml_get_app_caps( void );
HRESULT xaml_metadata_cache_get_type_hstring( HSTRING full_name, void **out );
BOOL uwp_test_cached_xaml_type_qis( const WCHAR *full_name, REFIID iid );
void * WINAPI uwp_test_xaml_reflection_helper( UINT32 kind );
void uwp_test_xaml_reflection_stats( UINT64 *out );
void uwp_island_objects_init( void );
void * WINAPI uwp_test_xaml_island_helper( UINT32 kind );
BOOL WINAPI uwp_test_iid_canonical( unsigned int index, GUID *out );
void WINAPI uwp_test_xaml_baseline( UINT64 *out );
void * WINAPI uwp_test_fallback_dispatcher( void );
void * WINAPI uwp_test_xaml_window_helper( UINT32 kind );
void * WINAPI uwp_test_xaml_app_helper( UINT32 kind );
void * WINAPI uwp_test_xaml_frame_helper( UINT32 kind );
void * WINAPI uwp_test_xaml_rd_helper( UINT32 kind );
void * WINAPI uwp_test_xaml_swapchain_helper( UINT32 kind );
void * WINAPI uwp_test_xaml_cxrl_helper( UINT32 kind );
void * WINAPI uwp_test_fm_op( long succeeded );
ICoreWindow * WINAPI uwp_test_core_window_wrap( ICoreWindow *inner );
void * WINAPI uwp_test_class_factory_from_any( void *iface );
BOOL WINAPI uwp_test_class_factory_state( void *iface, UINT64 *out );
BOOL WINAPI uwp_test_class_factory_flags( const WCHAR *cls, UINT64 *out );
/* Phase D9 binding/NPC auxiliary cores and selector weak-callback lifecycle. */
void * WINAPI uwp_test_xaml_binding_helper( UINT32 kind );
void * WINAPI uwp_test_selector_obsvec_hook( void *iface, void *src, void *out_tok );
long WINAPI uwp_test_selector_weak_state( void *iface, UINT64 *out );
/* Phase D10a legacy element/weak-ref/async-action descriptors. */
void * WINAPI uwp_test_xaml_legacy_element_helper( UINT32 kind );
/* Phase D10b legacy controls-ext factory/XamlRoot weak helper descriptors. */
void * WINAPI uwp_test_xaml_controls_ext_helper( long kind );
/* Phase D10c WebView2 bridge/async-profile shell descriptors. */
void * WINAPI uwp_test_xaml_wv2_helper( long kind );
/* Phase D10d WebView2 event args/bridge + host STA cwv2_args descriptors. */
void * WINAPI uwp_test_xaml_wv2_events_helper( long kind, void *a, void *b );
void * WINAPI uwp_test_xaml_wv2_host_sta_helper( long kind );
/* Phase E1 QI map descriptor-table stats/inspection hooks. */
UINT32 WINAPI uwp_test_xaml_qi_map_stats( UINT64 *out );
BOOL WINAPI uwp_test_xaml_qi_map_slot( UINT32 ordinal, GUID *iid, UINT64 *meta );
BOOL WINAPI uwp_test_xaml_qi_map_lookup( const GUID *iid, UINT64 *meta );
BOOL WINAPI uwp_test_xaml_qi_extra_iid( UINT32 index, GUID *out );
BOOL xaml_winmd_get_base_type( const WCHAR *full_name, WCHAR *out, DWORD cch, BOOL *abstract );
struct uwp_element;
HRESULT uwp_vec_create( struct uwp_element *owner, IInspectable **out );
BOOL uwp_is_light_theme( struct uwp_element *scope_el );
void uwp_invalidate_window( void );
void uwp_invalidate_paint_only( void );
void uwp_debug_dump_root( IInspectable *root );
struct uwp_tls_prov_state
{
    struct uwp_element *first;
    struct uwp_element *uc;
};

void uwp_tls_provider_push( struct uwp_tls_prov_state *saved );
struct uwp_element *uwp_tls_provider_pop( const struct uwp_tls_prov_state *saved, struct uwp_element *direct_el );
void *uwp_get_app_outer( void );
HRESULT uwp_create_instance_from_provider( const WCHAR *full_name, void **out );
HRESULT uwp_create_instance_from_provider_el( const WCHAR *full_name, void **out, struct uwp_element **out_el );
HRESULT uwp_element_create( const WCHAR *class_name, IInspectable *outer, IInspectable **inner, void **instance );
HRESULT xaml_resource_dictionary_create_for_uwp( void **out );
HRESULT uwp_rd_lookup( void *rd_key, void *key_obj, void **out_val );
void uwp_fire_composition_target_rendering( void );
BOOL uwp_has_composition_target_rendering( void );
BOOL uwp_rd_haskey( void *rd_key, void *key_obj );
BOOL uwp_try_load_xbf_component( void *component, void *resourceLocator, void *app_outer );
void uwp_handle_overlay_mouse_input_decl( void );
BOOL uwp_hit_test_interactive_client( IInspectable *root_content, int x, int y );
BOOL uwp_handle_overlay_mouse_input( HWND hwnd, UINT msg, int x, int y, int wheel_delta,
                                     int width, int height, IInspectable *root_content );
BOOL uwp_handle_mouse_input( HWND hwnd, UINT msg, int x, int y, int width, int height, IInspectable *root_content );
HRESULT uwp_get_activation_factory( HSTRING classid, IActivationFactory **factory );
HRESULT uwp_get_dynamic_activation_factory( const WCHAR *buf, IActivationFactory **factory );
struct uwp_class_factory;
struct winrt_obj;
struct winrt_obj *uwp_dyn_factory_core( struct uwp_class_factory *factory );
BOOL xaml_is_winui3( void );
const WCHAR *xaml_dialect_window_class( void );
const WCHAR *xaml_dialect_resource_dict_class( void );
void xaml_dialect_dispatcher_queue_info( const WCHAR **class_name, const GUID **statics_iid );
BOOL xaml_dialect_is_app_overrides_iid( REFIID iid );
BOOL xaml_dialect_is_metadata_provider_iid( REFIID iid );
HRESULT uwp_qi_metadata_provider( void *app_outer, void **provider );
ICoreWindow *get_current_core_window( void );
BOOL uwp_pri_find_xbf( const WCHAR *uri_or_name, const BYTE **out_ptr, DWORD *out_sz );
void uwp_fire_loaded_content( IInspectable *content );
void uwp_mark_in_visual_tree( IInspectable *content );
void uwp_notify_swapchain_panel_resize( void *el, UINT w, UINT h );
IInspectable *uwp_dp_get_value_by_name( struct uwp_element *el, const WCHAR *name );
void uwp_core_disp_fire_accel_key( UINT msg, WPARAM wparam, LPARAM lparam );
HRESULT uwp_get_fallback_dispatcher( ICoreDispatcher **value );
HRESULT uwp_wrap_core_dispatcher( ICoreDispatcher *inner, ICoreDispatcher **value );
void uwp_nav_adopt_menu_selector( struct uwp_element *host );
void uwp_nav_view_materialize_host( struct uwp_element *nav, struct uwp_element *host );

/* Shared token-based WinRT event registry (twinapi bg_events pattern) */
struct xaml_event_entry
{
    void *handler;
    INT64 token;
};

struct xaml_event_registry
{
    struct xaml_event_entry *entries;
    UINT16 count;
    UINT16 cap;
    INT64 next_token;
};

HRESULT xaml_event_registry_add( struct xaml_event_registry *reg, void *handler, EventRegistrationToken *token );
HRESULT xaml_event_registry_remove( struct xaml_event_registry *reg, EventRegistrationToken token );
unsigned int xaml_event_registry_snapshot( struct xaml_event_registry *reg, void **out, unsigned int max_out );
unsigned int xaml_event_registry_snapshot_alloc( struct xaml_event_registry *reg, void ***out_handlers );
unsigned int xaml_event_registry_snapshot_after( struct xaml_event_registry *reg, INT64 after_tok,
                                                 void ***out_handlers, INT64 *out_max_tok );
void xaml_event_registry_clear( struct xaml_event_registry *reg );

/* Realloc-backed growable vector helper (grows capacity x2) */
static inline BOOL xaml_vec_grow( void **items, int *cap, int needed, size_t elem_sz, int init_cap )
{
    int ncap;
    void *nbuf;
    if (needed <= *cap) return TRUE;
    ncap = *cap > 0 ? *cap : (init_cap > 0 ? init_cap : 8);
    while (ncap < needed) ncap *= 2;
    nbuf = realloc( *items, (size_t)ncap * elem_sz );
    if (!nbuf) return FALSE;
    if (ncap > *cap)
        memset( (char *)nbuf + (size_t)(*cap) * elem_sz, 0, (size_t)(ncap - *cap) * elem_sz );
    *items = nbuf;
    *cap = ncap;
    return TRUE;
}

enum xaml_pointer_event_kind
{
    XAML_PTR_PRESSED = 0,
    XAML_PTR_MOVED,
    XAML_PTR_RELEASED,
    XAML_PTR_WHEEL,
    XAML_PTR_ENTERED,
    XAML_PTR_EXITED,
    XAML_PTR_CAPTURE_LOST,
};

struct xaml_pointer_info
{
    float x;
    float y;
    UINT32 pointer_id;
    UINT32 key_modifiers;
    INT32 wheel_delta;
    BOOL is_in_contact;
    BOOL is_in_window;
    BOOL is_left;
    BOOL is_right;
    BOOL is_middle;
    PointerUpdateKind update_kind;
};

IPointerPoint *xaml_pointer_point_create( const struct xaml_pointer_info *info, float rel_x, float rel_y );
__x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *xaml_core_pointer_args_create( const struct xaml_pointer_info *info );
void uwp_ciis_dispatch_pointer_event( enum xaml_pointer_event_kind kind, const struct xaml_pointer_info *info );
BOOL uwp_route_pointer_event( HWND hwnd, enum xaml_pointer_event_kind kind, const struct xaml_pointer_info *info,
                              int width, int height, IInspectable *root_content );
void xaml_winui_fire_size_changed( float old_w, float old_h, float new_w, float new_h );
void xaml_winui_fire_pointer_event( enum xaml_pointer_event_kind kind, const struct xaml_pointer_info *info );
void xaml_winui_fire_key_event( BOOL is_down, UINT32 vk, LPARAM lparam );
void xaml_winui_fire_focus_event( BOOL got_focus );
BOOL uwp_has_focused_textbox( void );
BOOL uwp_fire_key_bubble( BOOL is_down, UINT32 vk, LPARAM lparam );
BOOL uwp_fire_char_received( struct uwp_element *root_el, WCHAR ch, LPARAM lparam );
void uwp_set_island_root( struct uwp_element *root_el );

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

#endif
