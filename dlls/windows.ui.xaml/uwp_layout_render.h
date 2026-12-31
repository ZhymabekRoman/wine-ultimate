/* WinRT Windows.UI.Xaml layout, rendering, island hosting, input, controls & WebView2 declarations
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

#ifndef __WINE_WINDOWS_UI_XAML_UWP_LAYOUT_RENDER_H
#define __WINE_WINDOWS_UI_XAML_UWP_LAYOUT_RENDER_H

#include "uwp_types.h"

struct uwp_pointer;

struct uwp_popup_item
{
    struct uwp_element *el;
    WCHAR text[128];
    WCHAR accel[64];
    BOOL is_sep;
    BOOL enabled;
    BOOL checked;
    BOOL has_sub;
    int y;
    int h;
};

struct uwp_popup_state
{
    HWND hwnd;
    HWND owner_hwnd;
    HWND parent_popup;
    HWND child_popup;
    struct uwp_element *flyout;
    struct uwp_element *root_flyout;
    int hover_idx;
    int item_cnt;
    struct uwp_popup_item items[64];
};

struct uwp_island_state
{
    HDC dc;
    HBITMAP bmp;
    HBITMAP old_bmp;
    int w;
    int h;
    BOOL valid;
    IDXGISwapChain1 *swapchain;
    int gpu_w;
    int gpu_h;
    BOOL gpu_failed;
    /* WS_CHILD islands have no X11 whole_window, so an HWND swap chain lands on an
     * offscreen dummy parent.  Render into an offscreen render target instead and
     * blit the CPU-readable staging copy onto the child window's DC. */
    ID3D11Texture2D *rt_tex;
    ID3D11RenderTargetView *rtv;
    ID3D11Texture2D *staging_tex;
    void *bits;                 /* DIB pixel block backing dc/bmp */
    BOOL is_child;
};

struct uwp_accel_entry
{
    struct uwp_element *accel_el;
    struct uwp_element *target_el;
    struct uwp_element *page_el;
    UINT vk;
    UINT mods;
    BOOL enabled;
};

struct uwp_key_routed_args
{
    IInspectable IInspectable_iface;
    LONG ref;                    /* layout slot kept; wrapper tail owns lifetime */
    UINT vk;
    boolean handled;
    struct { UINT32 RepeatCount; UINT32 ScanCode; boolean IsExtendedKey; boolean IsMenuKeyDown; boolean WasKeyDown; boolean IsKeyReleased; } status;
};

struct uwp_ka_invoked_args
{
    IInspectable IInspectable_iface;
    LONG ref;                    /* layout slot kept; wrapper tail owns lifetime */
    boolean handled;
    IInspectable *element;
};

struct uwp_vec_view
{
    IInspectable IInspectable_iface;
    IInspectable IIterable_iface;
    LONG ref;                    /* layout slot kept; wrapper tail owns lifetime */
    IInspectable **items;
    unsigned int count;
    int cap;
    struct uwp_element *owner;
    const WCHAR *runtime_class;
    struct winrt_obj core;
};

struct uwp_rtt_target_vtbl
{
    IInspectableVtbl base;
    HRESULT (WINAPI *AddRefToTracker)( IInspectable * );
    HRESULT (WINAPI *ReleaseToTracker)( IInspectable * );
    HRESULT (WINAPI *GetStrongValue)( IInspectable *, IInspectable ** );
};

struct cwv2_pending_op
{
    struct cwv2_pending_op *next;
    enum cwv2_pending_kind kind;
    int arg_int;
    BOOL arg_bool;
    WCHAR *str1;
    WCHAR *str2;
    void *obj;
    const void **avtbl;
    const GUID *aiid;
};

struct uwp_ccc_args
{
    const void *vtbl;
    LONG ref;
    IInspectable *item;
    IInspectable *item_container;
    UINT32 phase;
    boolean in_recycle;
    boolean handled;
    struct winrt_obj core;
};

struct uwp_tapped_args
{
    IInspectable ITappedRoutedEventArgs_iface;
    IInspectable IRoutedEventArgs_iface;
    LONG ref;
    IInspectable *orig_source;
    boolean handled;
    float x, y;
    struct winrt_obj core;
};

struct uwp_pointer_routed_args
{
    const void **IPointerRoutedEventArgs_vtbl;
    const void **IRoutedEventArgs_vtbl;
    LONG ref;
    struct xaml_pointer_info info;
    IInspectable *orig_source;
    struct uwp_pointer *pointer;
    boolean handled;
    struct winrt_obj core;
};

struct uwp_sc_args_obj { const void *const *vtbl; struct winrt_obj core; };

struct uwp_nav_event_args
{
    IInspectable INavigationEventArgs_iface;
    IInspectable INavigationEventArgs2_iface;
    LONG ref;
    IInspectable *content;
    IInspectable *parameter;
    IInspectable *transition_info;
    IInspectable *uri;
    TypeName source_page_type;
    INT32 nav_mode;
};

/* Layout, paint, island, input, popup & WebView2 globals */
extern int g_accel_cnt;
extern struct uwp_accel_entry *g_accel_entries;
extern struct xaml_element *g_active_wv2_impl;
extern struct uwp_element *g_captured_elem;
extern struct uwp_element *g_focused_textbox;
extern struct uwp_element *g_hovered_elem;
extern ID3D11DeviceContext *g_island_d3d11_ctx;
extern ID3D11Device *g_island_d3d11_dev;
extern BOOL g_island_d3d11_failed;
void uwp_island_hwnd_add( HWND hwnd );
void uwp_island_hwnd_remove( HWND hwnd );
HWND uwp_island_first_hwnd( void );
int uwp_island_hwnd_snapshot( HWND **out );
extern struct uwp_element *g_last_closed_flyout;
extern DWORD g_last_closed_tick;
extern BOOL g_layout_dirty;
extern BOOL g_paint_dirty;
extern UINT32 g_layout_gen;
extern float g_layout_scale;
extern struct uwp_element *g_open_overlay_nav;
extern __thread struct uwp_element *g_navigated_page_el;
extern struct uwp_element *g_open_combobox;
extern struct uwp_element *g_open_cdp;
extern __thread COLORREF g_paint_page_bg;
extern HWND g_popup_hwnd;
extern struct uwp_element *g_popup_owner_el;
extern IDependencyProperty *g_routed_event_ptr_pressed;
extern IDependencyProperty *g_routed_event_ptr_released;
extern IDependencyProperty *g_routed_event_tapped;
extern IDependencyProperty *g_routed_event_other;
extern HWND g_sub_popup_hwnd;
extern HWND g_wv2_core_hwnd;
extern HWND g_wv2_host_hwnd;
extern IDependencyProperty *wv2_source_dp;
extern struct uwp_sc_args_obj uwp_sc_args_obj;
extern struct uwp_element *g_routed_args_el;
extern struct uwp_element *g_pressed_btn;
extern struct uwp_element *g_pressed_tabview;
extern float g_sc_new_w;
extern float g_sc_new_h;
extern BOOL g_in_tap_diag;

/* Color, font, brush, image & media helpers */
COLORREF argb_to_colorref( UINT32 argb );
UINT32 apply_opacity_to_argb( UINT32 argb, double opacity );
COLORREF blend_argb_over( UINT32 fg_argb, COLORREF bg_cr );
void uwp_el_set_bg_argb( struct uwp_element *el, UINT32 argb );
void uwp_el_set_border_argb( struct uwp_element *el, UINT32 argb );
void uwp_el_set_fg_argb( struct uwp_element *el, UINT32 argb );
COLORREF uwp_paint_resolve_color( struct uwp_element *el, const WCHAR *key,
                                  COLORREF fallback, COLORREF surface_bg );
void uwp_resolve_font_family( const WCHAR *raw_spec, WCHAR *out_face, size_t cap );
void uwp_resolve_font_family_for_text( const WCHAR *raw_spec, const WCHAR *text, WCHAR *out_face, size_t cap );
BOOL uwp_is_bundled_font_face( const WCHAR *face );
const WCHAR *uwp_resolve_elem_font_family( const struct uwp_element *el, WCHAR *buf, size_t cap );
void uwp_load_image_asset( struct uwp_element *el );
void uwp_http_img_remove_waiter( struct uwp_element *el );
void uwp_on_image_loaded( struct uwp_element *el );
void uwp_resolve_and_load_image( struct uwp_element *el );
UINT32 uwp_cr_to_argb( COLORREF cr );
BOOL uwp_is_nav_settings_item( const struct uwp_element *el );
BOOL uwp_is_skeleton_subtree( const struct uwp_element *el, int depth );
BOOL uwp_subtree_has_content( struct uwp_element *el );
BOOL uwp_is_zero_layout_anchor( const struct uwp_element *el );
BOOL uwp_paint_is_invisible_shortcut_button( const struct uwp_element *el );
BOOL uwp_paint_is_nav_toggle_item( const struct uwp_element *el );
BOOL uwp_paint_pivot_item_is_selected( const struct uwp_element *el );
void uwp_paint_resolve_pivot_item_style( struct uwp_element *el, COLORREF surface_bg,
                                         BOOL *out_selected, int *out_fh,
                                         COLORREF *out_fg, COLORREF *out_accent );
void uwp_paint_resolve_progress_ring_colors( struct uwp_element *el, COLORREF surface_bg,
                                             COLORREF *out_track, COLORREF *out_arc );
void uwp_paint_resolve_teaching_tip_colors( struct uwp_element *el, COLORREF surface_bg,
                                            COLORREF *out_bg, COLORREF *out_bd );
void uwp_paint_resolve_searchbox_style( struct uwp_element *el, COLORREF surface_bg,
                                        BOOL focused, const WCHAR *cur_txt,
                                        COLORREF *out_bg, COLORREF *out_bd, COLORREF *out_fg,
                                        WCHAR *disp, size_t disp_cap );
void uwp_paint_resolve_button_style( struct uwp_element *el, COLORREF surface_bg, const WCHAR *label,
                                     BOOL *out_draw_bg, BOOL *out_draw_bd,
                                     COLORREF *out_bg, COLORREF *out_fg, COLORREF *out_bd,
                                     UINT32 *out_bg_argb, UINT32 *out_bd_argb );
void uwp_paint_resolve_eval_size( HWND hwnd, int width, int height, double *out_w, double *out_h );
COLORREF uwp_paint_resolve_page_bg( struct uwp_element *root_el, struct uwp_element **out_bg_scope );
void uwp_compute_uniform_to_fill_uv( int dst_w, int dst_h, int src_w, int src_h, float uv_crop[4] );
void uwp_compute_uniform_fit_rect( const RECT *rc, int src_w, int src_h, RECT *out_dst );
extern const void *uwp_wxm_statics_obj;
extern const void *uwp_wxm_statics_winui3_obj;
extern __thread int g_paint_win_w, g_paint_win_h;
BOOL uwp_is_animated_icon( const struct uwp_element *el );
void uwp_gpu_paint_element( ID3D11DeviceContext *ctx, struct uwp_element *el );
void paint_gpu_image( ID3D11DeviceContext *ctx, struct uwp_element *el );
void paint_gpu_media( ID3D11DeviceContext *ctx, struct uwp_element *el );
void paint_gpu_combobox( ID3D11DeviceContext *ctx, struct uwp_element *el, COLORREF surface_bg );
void paint_gpu_shape( ID3D11DeviceContext *ctx, struct uwp_element *el );
void paint_gpu_font_icon( ID3D11DeviceContext *ctx, struct uwp_element *el, COLORREF surface_bg );
void paint_gpu_progress_ring( struct uwp_element *el, COLORREF surface_bg );
void paint_gpu_progress_bar( struct uwp_element *el, COLORREF surface_bg );
void paint_gpu_searchbox( ID3D11DeviceContext *ctx, struct uwp_element *el, COLORREF surface_bg );
void paint_gpu_animated_icon( ID3D11DeviceContext *ctx, struct uwp_element *el, COLORREF surface_bg );
BOOL paint_gpu_container( ID3D11DeviceContext *ctx, struct uwp_element *el, COLORREF surface_bg );
void paint_gpu_button( ID3D11DeviceContext *ctx, struct uwp_element *el, COLORREF surface_bg );
BOOL paint_gpu_text( ID3D11DeviceContext *ctx, struct uwp_element *el, COLORREF surface_bg );
void paint_gpu_nav_item( ID3D11DeviceContext *ctx, struct uwp_element *el );
void paint_gpu_content_control_vm( ID3D11DeviceContext *ctx, struct uwp_element *el, COLORREF surface_bg );
void paint_gpu_vm_card( ID3D11DeviceContext *ctx, struct uwp_element *el );
void uwp_paint_first_subtree_text( const struct uwp_element *el, WCHAR *buf, size_t cap, int depth );
struct uwp_element *uwp_paint_find_inner_search_textbox( struct uwp_element *el, int depth );
BOOL uwp_paint_btn_child_has_text( const struct uwp_element *el, int depth );
BOOL uwp_paint_nav_tree_has_checked_item( const struct uwp_element *el, int depth );
BOOL uwp_paint_nav_is_first_selectable_item( const struct uwp_element *el );
BOOL uwp_paint_is_clr_type_name( const WCHAR *s );
IInspectable *uwp_paint_vm_unwrap_one( IInspectable *vm, const WCHAR *const *props, unsigned int count );
void uwp_media_ensure_started( struct uwp_element *el );
BOOL uwp_extract_comp_brush_image_src( IInspectable *brush, WCHAR *out_uri, size_t cap );
BOOL uwp_extract_visual_image_src( IInspectable *visual, WCHAR *out_uri, size_t cap );
void uwp_xcbb_ensure_connected( IInspectable *brush );

/* Layout, GPU/offscreen render-target & SwapChainPanel hosting */
void uwp_arrange_element( struct uwp_element *el, RECT rc );
void uwp_gdi_paint_subtree( HDC hdc, struct uwp_element *el, const RECT *bounds, COLORREF bg_color );
HRESULT WINAPI uwp_cc_put_Content( void *iface, void *val );
/* Offscreen render-target frame pair + layout pass for WS_CHILD islands. */
BOOL xaml_gpu_begin_frame_rtv( ID3D11Device *dev, ID3D11DeviceContext *ctx, ID3D11RenderTargetView *rtv,
                               UINT width, UINT height, COLORREF clear_color );
BOOL xaml_gpu_end_frame_rtv( ID3D11DeviceContext *ctx, UINT *out_instances, UINT *out_hits, UINT *out_misses );
BOOL xaml_layout_render_gpu_rtv( HWND hwnd, int width, int height, IInspectable *content,
                                 ID3D11Device *dev, ID3D11DeviceContext *ctx, ID3D11RenderTargetView *rtv );
HRESULT xaml_attach_swapchain_panel_content( IUnknown *content, IDCompositionVisual2 **slot );
HRESULT xaml_attach_swapchain_panel_handle( HANDLE h, IDCompositionVisual2 **slot );
void xaml_get_host_window_size( UINT *out_w, UINT *out_h );
void xaml_set_active_swapchain_panel( void *el, void *sc );
void xaml_clear_active_swapchain_panel_elem( void *el );

/* Controls, navigation, selectors, TabView, ComboBox, TextBlock, Grid, Panel, Popups & Flyouts */
size_t uwp_flatten_inlines_text( const struct uwp_element *el, WCHAR *out_buf, size_t out_cap );
const WCHAR *uwp_format_display_label( const struct uwp_element *el, WCHAR *tmp, size_t tmp_len );
void uwp_asb_fire_text_changed( struct uwp_element *el );
void uwp_asb_fire_query_submitted( struct uwp_element *el );
void uwp_asb_fire_query_submitted_ex( struct uwp_element *el, IInspectable *chosen );
void uwp_asb_fire_suggestion_chosen( struct uwp_element *el, IInspectable *chosen );
int  uwp_asb_get_suggestions( struct uwp_element *asb, IInspectable **out_items, int max_items );
BOOL uwp_asb_compute_popup_rect( const struct uwp_element *asb, int count, int win_w, int win_h,
                                 RECT *out_rc, int *out_item_h, int *out_vis_cnt, int *out_pad_y );
void uwp_asb_get_item_label( struct uwp_element *asb, int idx, IInspectable *item,
                             WCHAR *out_primary, size_t max_primary,
                             WCHAR *out_secondary, size_t max_secondary );
void uwp_fire_asb_recursive( struct uwp_element *el, const WCHAR *text, BOOL is_submit );
int uwp_tabview_get_items( struct uwp_element *tv, IInspectable **out_items, int max_items );
void uwp_tabview_get_item_title( IInspectable *item, WCHAR *buf, int buf_len );
void uwp_tabview_compute_rects( const RECT *trc, int count, int idx, RECT *pill_rc, RECT *close_rc, RECT *add_rc );
void uwp_tabview_fire_add_tab( struct uwp_element *tv );
void uwp_tabview_fire_close_tab( struct uwp_element *tv, IInspectable *item );
void uwp_tabview_select_item( struct uwp_element *tv, IInspectable *item );
void uwp_tabview_sync_containers( struct uwp_element *tv );
void uwp_tabview_set_items( struct uwp_element *tv, IInspectable *items );
void uwp_apply_template_force( struct uwp_element *el );
HRESULT WINAPI uwp_btn_add_Click( void *iface, void *handler, EventRegistrationToken *tok );
HRESULT WINAPI uwp_btn_remove_Click( void *iface, EventRegistrationToken tok );
HRESULT WINAPI uwp_btn_get_Command( void *iface, void **out );
HRESULT WINAPI uwp_btn_get_CommandParameter( void *iface, void **out );
HRESULT WINAPI uwp_btn_put_Command( void *iface, void *val );
HRESULT WINAPI uwp_btn_put_CommandParameter( void *iface, void *val );
void uwp_invoke_button( struct uwp_element *btn );
HRESULT WINAPI uwp_cd2_get_CloseButtonText( void *iface, HSTRING *out );
HRESULT WINAPI uwp_cd2_get_DefaultButton( void *iface, int *out );
HRESULT WINAPI uwp_cd2_put_CloseButtonText( void *iface, HSTRING val );
HRESULT WINAPI uwp_cd2_put_DefaultButton( void *iface, int val );
HRESULT WINAPI uwp_ctrl_ApplyTemplate( void *iface, boolean *ret );
HRESULT WINAPI uwp_ctrl_Focus( void *iface, int state, boolean *ret );
HRESULT WINAPI uwp_ctrl_get_FontFamily( void *iface, void **out );
HRESULT WINAPI uwp_ctrl_put_FontFamily( void *iface, IInspectable *val );
HRESULT WINAPI uwp_ctrl_get_FontSize( void *iface, double *val );
HRESULT WINAPI uwp_ctrl_get_IsEnabled( void *iface, boolean *val );
HRESULT WINAPI uwp_ctrl_prot_get_DefaultStyleKey( void *iface, IInspectable **out );
HRESULT WINAPI uwp_ctrl_prot_put_DefaultStyleKey( void *iface, IInspectable *val );
HRESULT WINAPI uwp_ctrl_prot_GetTemplateChild( void *iface, HSTRING child_name, void **out );
BOOL uwp_inflate_control_template( struct uwp_element *el );
HRESULT WINAPI uwp_ctrl_put_FontSize( void *iface, double val );
HRESULT WINAPI uwp_ctrl_put_IsEnabled( void *iface, boolean val );
HRESULT WINAPI uwp_grid_get_ColumnDefinitions( void *iface, void **out );
HRESULT WINAPI uwp_grid_get_RowDefinitions( void *iface, void **out );
HRESULT WINAPI uwp_panel_get_Children( void *iface, void **out );
HRESULT WINAPI uwp_mf2_ShowAt( void *iface, void *target, UINT64 pt_raw );
HRESULT WINAPI uwp_rowcol_get_Length( void *iface, struct uwp_grid_length *gl );
HRESULT WINAPI uwp_rowcol_put_Length( void *iface, struct uwp_grid_length *gl );
HRESULT WINAPI uwp_tb_get_Text( void *iface, HSTRING *out );
HRESULT WINAPI uwp_tb_get_Inlines( void *iface, void **out );
HRESULT WINAPI uwp_tb_put_Text( void *iface, HSTRING val );
BOOL uwp_has_open_teachingtip( struct uwp_element *el );
void uwp_items_ctrl_materialize_source( struct uwp_element *impl, IInspectable *src );
ULONG WINAPI uwp_ccc_Release( void *iface );
HRESULT WINAPI uwp_nav_args_QI( void *iface, REFIID iid, void **out );
struct uwp_element *uwp_nav_find_item( struct uwp_element *el, int depth );
void uwp_nav_fire( struct uwp_element *el, struct xaml_event_registry *reg,
                   IInspectable *item );
HRESULT WINAPI uwp_nav_get_FooterMenuItems( void *iface, void **out );
HRESULT WINAPI uwp_nav_get_IsPaneOpen( void *iface, boolean *open );
HRESULT WINAPI uwp_nav_put_IsPaneOpen( void *iface, boolean open );
void uwp_sv_set_pane_open( struct uwp_element *sv, BOOL open );
void uwp_nav_set_pane_open( struct uwp_element *nav, BOOL open );
void uwp_nav_track_open_state( struct uwp_element *nav );
void uwp_nav_select_item( struct uwp_element *nav, struct uwp_element *nvi );
int uwp_nav_effective_display_mode( const struct uwp_element *nav, int avail_w );
BOOL uwp_nav_is_overlay_open( const struct uwp_element *nav );
int uwp_selector_get_items( struct uwp_element *el, IInspectable **out_items, int max_items );
void uwp_selector_set_selection( struct uwp_element *impl, INT32 new_idx, IInspectable *new_item, BOOL by_index, BOOL fire_event );
void uwp_combobox_set_open( struct uwp_element *cb, BOOL open );
void uwp_combobox_get_item_label( struct uwp_element *cb, IInspectable *item, WCHAR *buf, int buf_len );
BOOL uwp_combobox_compute_popup_rect( struct uwp_element *cb, int item_cnt, int win_w, int win_h,
                                      RECT *out_rc, int *out_item_h, int *out_vis_cnt, int *out_pad_y );
void uwp_cdp_set_open( struct uwp_element *cdp, BOOL open );
void uwp_cdp_set_date( struct uwp_element *cdp, INT64 ticks, BOOL has_date, BOOL fire_event );
void uwp_cdp_format_date( struct uwp_element *cdp, WCHAR *buf, int buf_len );
void uwp_cdp_ticks_to_ymd( INT64 ticks, int *y, int *m, int *d );
INT64 uwp_cdp_ymd_to_ticks( int y, int m, int d );
int uwp_cdp_days_in_month( int y, int m );
int uwp_cdp_first_dow( int y, int m );
BOOL uwp_cdp_compute_popup_rect( struct uwp_element *cdp, int win_w, int win_h, RECT *out_rc );
HRESULT WINAPI uwp_ui_add_SelectionChanged( void *iface, void *handler, EventRegistrationToken *tok );
HRESULT WINAPI uwp_ui_remove_SelectionChanged( void *iface, EventRegistrationToken tok );
HRESULT WINAPI uwp_ui_add_ItemInvoked( void *iface, void *handler, EventRegistrationToken *tok );
HRESULT WINAPI uwp_ui_remove_ItemInvoked( void *iface, EventRegistrationToken tok );
HRESULT WINAPI uwp_frame2_Navigate( void *iface, void *type_name_ptr, void *param, void *transition_info, boolean *result );
HRESULT uwp_frame_navigate_impl( void *iface, void *type_name_ptr, void *param, void *transition_info, boolean *result );
struct uwp_nav_event_args *uwp_nav_event_args_create( IInspectable *content, IInspectable *param,
                                                      const TypeName *type, IInspectable *transition_info );
struct uwp_nav_event_args *uwp_page_stack_entry_create( IInspectable *content, IInspectable *param,
                                                        const TypeName *type, IInspectable *transition_info );
ULONG WINAPI uwp_nea_Release( void *iface );
void uwp_close_flyout_popup( BOOL fire_closed );
BOOL uwp_popup_handle_escape( void );
BOOL uwp_popup_is_open_for( struct uwp_element *flyout );
void uwp_show_flyout_popup( struct uwp_element *flyout, HWND owner_hwnd, int screen_x, int screen_y );

/* Vector / collection helpers */
HRESULT WINAPI uwp_vec_Append( void *iface, void *item );
HRESULT WINAPI uwp_vec_Clear( void *iface );
HRESULT WINAPI uwp_vec_RemoveAt( void *iface, unsigned int idx );
HRESULT WINAPI uwp_vec_GetAt( void *iface, unsigned int idx, void **item );
HRESULT WINAPI uwp_vec_get_Size( void *iface, unsigned int *sz );
void uwp_vec_detach_owner( IInspectable *vec, struct uwp_element *owner );
unsigned int uwp_winrt_vec_snapshot( IInspectable *coll, IInspectable **out_items, unsigned int max_items );
unsigned int uwp_winrt_vec_count( IInspectable *coll );
void uwp_sync_command_can_execute( struct uwp_element *btn );
void uwp_items_ctrl_hook_source( struct uwp_element *impl, IInspectable *src );
double uwp_measure_natural_width( const struct uwp_element *el, int depth );
double uwp_measure_natural_height( const struct uwp_element *el, int avail_w, int depth );
void uwp_invoke_winui_measure_arrange( struct uwp_element *el, int w, int h );
BOOL uwp_is_scroll_overlay_header( const struct uwp_element *ch, const struct uwp_element *sv_child );
BOOL uwp_scroll_child_has_content( struct uwp_element *el, int depth );
double uwp_clamp_top_margin( double mt );
double uwp_estimate_auto_height( struct uwp_element *el, int depth );
BOOL uwp_apply_margins_clamped( const struct uwp_element *el, RECT *rc );
void uwp_clear_bounds_tree( struct uwp_element *el );
struct uwp_element *uwp_visual_content_child( const struct uwp_element *el );
BOOL uwp_is_horiz_listview( const struct uwp_element *el );
BOOL uwp_horiz_listview_is_card_strip( const struct uwp_element *el );
BOOL uwp_has_horiz_listview_child( const struct uwp_element *el, int depth );
IInspectable *uwp_invoke_value_converter( struct uwp_element *bel, IInspectable *val,
                                          const WCHAR *dp_name, BOOL convert_back );
void uwp_apply_template_force( struct uwp_element *el );

/* Input, keyboard accelerators, routed/pointer args & hit-testing */
void uwp_accel_register( struct uwp_element *accel_el, struct uwp_element *target_el,
                         UINT vk, UINT mods, BOOL enabled );
BOOL uwp_invoke_accel_entry( const struct uwp_accel_entry *e );
struct uwp_ka_invoked_args *uwp_ka_args_create( void );
struct uwp_key_routed_args *uwp_key_args_create( void );
ULONG WINAPI uwp_ka_args_Release( void *iface );
ULONG WINAPI uwp_key_args_Release( void *iface );
HRESULT WINAPI uwp_ui7_get_KeyboardAccelerators( void *iface, void **out );
HRESULT WINAPI uwp_ui7_add_PreviewKeyDown( void *iface, void *handler, EventRegistrationToken *tok );
HRESULT WINAPI uwp_ui7_remove_PreviewKeyDown( void *iface, EventRegistrationToken tok );
UINT uwp_parse_vk_string( const WCHAR *s );
void uwp_keyboard_press_char( WCHAR ch );
BOOL uwp_dispatch_keydown( HWND hwnd, UINT vk, LPARAM lparam, void *island_root_ptr );
BOOL uwp_fire_preview_keydown_tree( struct uwp_element *el, struct uwp_key_routed_args *args );
BOOL uwp_handle_overlay_mouse_input( HWND hwnd, UINT msg, int x, int y, int wheel_delta, int width, int height, IInspectable *root_content );
/* Routed/pointer args helpers (uwp_xaml.c). */
void *g_routed_args( void );
void *g_routed_args_for( struct uwp_element *el );
struct uwp_pointer_routed_args *uwp_pointer_routed_args_create( const struct xaml_pointer_info *info,
                                                                IInspectable *orig_source );
ULONG WINAPI pra_Release( void *iface );
ULONG WINAPI uwp_tap_Release( void *iface );
struct uwp_ccc_args *uwp_ccc_args_create( void );
struct uwp_tapped_args *uwp_tapped_args_create( IInspectable *orig_source, float x, float y );
struct xaml_event_registry *uwp_elem_ptr_registry( struct uwp_element *el, enum xaml_pointer_event_kind kind );
/* Unified hit-testing & helpers shared between uwp_xaml.c and uwp_input.c. */
struct uwp_element *uwp_hit_test_deepest( struct uwp_element *root, int x, int y );
struct uwp_element *uwp_hit_test_element( struct uwp_element *el, int x, int y );
struct uwp_element *uwp_find_button_by_text( struct uwp_element *el, const WCHAR *text );
/* Pointer/tapped dispatch (uwp_input.c, called back from uwp_xaml.c). */
BOOL uwp_fire_tapped_bubble( struct uwp_element *target, int x, int y );
BOOL uwp_fire_element_pointer( struct uwp_element *target, enum xaml_pointer_event_kind kind,
                               const struct xaml_pointer_info *info, BOOL bubble );

/* WebView2 bridge & vtable probe slots */
void wv2_ensure_host_subclass( HWND parent );
void wv2_arm_shared_graft( void );
HWND wv2_get_controller_parent( void );
void wv2_start_browser( struct xaml_element *impl );
HRESULT WINAPI wv2_statics_get_SourceProperty( void *iface, void **value );
HRESULT WINAPI wv2_statics_get_prop( void *iface, void **value );
void wv2_sync_child_hwnds( HWND parent, UINT width, UINT height );
HRESULT WINAPI wv2_probe0( void *iface, ... );
HRESULT WINAPI wv2_probe1( void *iface, ... );
HRESULT WINAPI wv2_probe2( void *iface, ... );
HRESULT WINAPI wv2_probe3( void *iface, ... );
HRESULT WINAPI wv2_probe4( void *iface, ... );
HRESULT WINAPI wv2_probe5( void *iface, ... );
HRESULT WINAPI wv2_probe6( void *iface, ... );
HRESULT WINAPI wv2_probe7( void *iface, ... );
HRESULT WINAPI wv2_probe8( void *iface, ... );
HRESULT WINAPI wv2_probe9( void *iface, ... );
HRESULT WINAPI wv2_probe10( void *iface, ... );
HRESULT WINAPI wv2_probe11( void *iface, ... );
HRESULT WINAPI wv2_probe12( void *iface, ... );
HRESULT WINAPI wv2_probe13( void *iface, ... );
HRESULT WINAPI wv2_probe14( void *iface, ... );
HRESULT WINAPI wv2_probe15( void *iface, ... );
HRESULT WINAPI wv2_probe16( void *iface, ... );
HRESULT WINAPI wv2_probe17( void *iface, ... );
HRESULT WINAPI wv2_probe18( void *iface, ... );
HRESULT WINAPI wv2_probe19( void *iface, ... );
HRESULT WINAPI wv2_probe20( void *iface, ... );
HRESULT WINAPI wv2_probe21( void *iface, ... );
HRESULT WINAPI wv2_probe22( void *iface, ... );
HRESULT WINAPI wv2_probe23( void *iface, ... );
HRESULT WINAPI wv2_probe24( void *iface, ... );
HRESULT WINAPI wv2_probe25( void *iface, ... );
HRESULT WINAPI wv2_probe26( void *iface, ... );
HRESULT WINAPI wv2_probe27( void *iface, ... );
HRESULT WINAPI wv2_probe28( void *iface, ... );
HRESULT WINAPI wv2_probe29( void *iface, ... );
HRESULT WINAPI wv2_probe30( void *iface, ... );
HRESULT WINAPI wv2_probe31( void *iface, ... );
HRESULT WINAPI wv2_probe32( void *iface, ... );
HRESULT WINAPI wv2_probe33( void *iface, ... );
HRESULT WINAPI wv2_probe34( void *iface, ... );
HRESULT WINAPI wv2_probe35( void *iface, ... );
HRESULT WINAPI wv2_probe36( void *iface, ... );
HRESULT WINAPI wv2_probe37( void *iface, ... );
HRESULT WINAPI wv2_probe38( void *iface, ... );
HRESULT WINAPI wv2_probe39( void *iface, ... );
HRESULT WINAPI wv2_probe40( void *iface, ... );
HRESULT WINAPI wv2_probe41( void *iface, ... );
HRESULT WINAPI wv2_probe42( void *iface, ... );
HRESULT WINAPI wv2_probe43( void *iface, ... );
HRESULT WINAPI wv2_probe44( void *iface, ... );
HRESULT WINAPI wv2_probe45( void *iface, ... );
HRESULT WINAPI wv2_probe46( void *iface, ... );
HRESULT WINAPI wv2_probe47( void *iface, ... );
HRESULT WINAPI wv2_probe48( void *iface, ... );
HRESULT WINAPI wv2_probe49( void *iface, ... );
HRESULT WINAPI wv2_probe50( void *iface, ... );
HRESULT WINAPI wv2_probe51( void *iface, ... );
HRESULT WINAPI wv2_probe52( void *iface, ... );
HRESULT WINAPI wv2_probe53( void *iface, ... );
HRESULT WINAPI wv2_probe54( void *iface, ... );
HRESULT WINAPI wv2_probe55( void *iface, ... );
HRESULT WINAPI wv2_probe56( void *iface, ... );
HRESULT WINAPI wv2_probe57( void *iface, ... );
HRESULT WINAPI wv2_probe58( void *iface, ... );
HRESULT WINAPI wv2_probe59( void *iface, ... );
HRESULT WINAPI wv2_probe60( void *iface, ... );
HRESULT WINAPI wv2_probe61( void *iface, ... );
HRESULT WINAPI wv2_probe62( void *iface, ... );
HRESULT WINAPI wv2_probe63( void *iface, ... );

#endif /* __WINE_WINDOWS_UI_XAML_UWP_LAYOUT_RENDER_H */
