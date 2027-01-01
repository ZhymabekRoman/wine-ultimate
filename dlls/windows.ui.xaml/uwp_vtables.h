/* WinRT Windows.UI.Xaml shared vtable and singleton factory declarations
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

#ifndef __WINE_WINDOWS_UI_XAML_UWP_VTABLES_H
#define __WINE_WINDOWS_UI_XAML_UWP_VTABLES_H

#include "uwp_types.h"
#include "uwp_vsm_rd.h"

struct xbh_factory_obj_s;

/* Typed vtable structs */
struct uwp_binding_vtbl
{
    HRESULT (WINAPI *QueryInterface)( IInspectable *iface, REFIID iid, void **out );
    ULONG (WINAPI *AddRef)( IInspectable *iface );
    ULONG (WINAPI *Release)( IInspectable *iface );
    HRESULT (WINAPI *GetIids)( IInspectable *iface, ULONG *count, IID **iids );
    HRESULT (WINAPI *GetRuntimeClassName)( IInspectable *iface, HSTRING *name );
    HRESULT (WINAPI *GetTrustLevel)( IInspectable *iface, TrustLevel *level );
    HRESULT (WINAPI *get_Path)( void *iface, IInspectable **out );
    HRESULT (WINAPI *put_Path)( void *iface, IInspectable *val );
    HRESULT (WINAPI *get_Mode)( void *iface, INT32 *out );
    HRESULT (WINAPI *put_Mode)( void *iface, INT32 val );
    HRESULT (WINAPI *get_Source)( void *iface, IInspectable **out );
    HRESULT (WINAPI *put_Source)( void *iface, IInspectable *val );
    HRESULT (WINAPI *pad12_13[2])( void *iface, ... );
    HRESULT (WINAPI *get_ElementName)( void *iface, HSTRING *out );
    HRESULT (WINAPI *put_ElementName)( void *iface, HSTRING val );
    HRESULT (WINAPI *get_Converter)( void *iface, IInspectable **out );
    HRESULT (WINAPI *put_Converter)( void *iface, IInspectable *val );
    HRESULT (WINAPI *get_ConverterParameter)( void *iface, IInspectable **out );
    HRESULT (WINAPI *put_ConverterParameter)( void *iface, IInspectable *val );
    HRESULT (WINAPI *get_ConverterLanguage)( void *iface, HSTRING *out );
    HRESULT (WINAPI *put_ConverterLanguage)( void *iface, HSTRING val );
    HRESULT (WINAPI *pad22_31[10])( void *iface, ... );
};

struct uwp_pp_vtbl
{
    HRESULT (WINAPI *QueryInterface)( IInspectable *iface, REFIID iid, void **out );
    ULONG (WINAPI *AddRef)( IInspectable *iface );
    ULONG (WINAPI *Release)( IInspectable *iface );
    HRESULT (WINAPI *GetIids)( IInspectable *iface, ULONG *count, IID **iids );
    HRESULT (WINAPI *GetRuntimeClassName)( IInspectable *iface, HSTRING *name );
    HRESULT (WINAPI *GetTrustLevel)( IInspectable *iface, TrustLevel *level );
    HRESULT (WINAPI *get_Path)( void *iface, HSTRING *out );
    HRESULT (WINAPI *pad7_15[9])( void *iface, ... );
};

struct uwp_state_trigger_vtbl
{
    HRESULT (WINAPI *QueryInterface)( IInspectable *iface, REFIID iid, void **out );
    ULONG (WINAPI *AddRef)( IInspectable *iface );
    ULONG (WINAPI *Release)( IInspectable *iface );
    HRESULT (WINAPI *GetIids)( IInspectable *iface, ULONG *count, IID **iids );
    HRESULT (WINAPI *GetRuntimeClassName)( IInspectable *iface, HSTRING *name );
    HRESULT (WINAPI *GetTrustLevel)( IInspectable *iface, TrustLevel *level );
    HRESULT (WINAPI *SetActive)( void *iface, boolean is_active );
    HRESULT (WINAPI *pad7_15[9])( void *iface, ... );
};

struct uwp_state_trigger_pub_vtbl
{
    HRESULT (WINAPI *QueryInterface)( IInspectable *iface, REFIID iid, void **out );
    ULONG (WINAPI *AddRef)( IInspectable *iface );
    ULONG (WINAPI *Release)( IInspectable *iface );
    HRESULT (WINAPI *GetIids)( IInspectable *iface, ULONG *count, IID **iids );
    HRESULT (WINAPI *GetRuntimeClassName)( IInspectable *iface, HSTRING *name );
    HRESULT (WINAPI *GetTrustLevel)( IInspectable *iface, TrustLevel *level );
    HRESULT (WINAPI *get_IsActive)( void *iface, boolean *out );
    HRESULT (WINAPI *put_IsActive)( void *iface, boolean is_active );
    HRESULT (WINAPI *pad8_15[8])( void *iface, ... );
};

/* DependencyObject / UIElement / FrameworkElement / VSM / Noop vtables */
extern const void *dp_changed_args_vtbl[];
extern const void *dc_args_vtbl[];
extern const void *uwp_ccc_vtbl[];
extern const void *uwp_tap_vtbl[];
extern const void *uwp_tap_routed_vtbl[];
extern const void *uwp_do_vtbl[16];
extern const void *uwp_do_winui_vtbl[16];
extern const void *uwp_do2_vtbl[16];
extern const void *uwp_ui_vtbl[256];
extern const void *uwp_ui_winui_vtbl[256];
extern const void *uwp_uiep_protected_vtbl[8];
extern const void *uwp_fe_vtbl[112];
extern const void *uwp_fe_winui_vtbl[80];
extern const void *uwp_xaml_root_winui_vtbl[16];
extern const void *uwp_fe2_vtbl[16];
extern const void *uwp_fe3_vtbl[16];
extern const void *uwp_fe6_vtbl[12];
extern const void *uwp_fe7_vtbl[32];
extern const void *uwp_visual_state_vtbl[32];
extern const void *uwp_noop_vtbl[128];
extern const void *uwp_richedit_vtbl[48];
extern const void *uwp_richedit2_vtbl[48];
extern const void *uwp_inkcanvas_vtbl[16];
extern const void *uwp_winui_navview_vtbl[128];

HRESULT WINAPI uwp_uie10_get_ActualOffset( void *iface, void *out_ptr );
HRESULT WINAPI uwp_uie10_get_ActualSize( void *iface, void *out_ptr );
HRESULT WINAPI uwp_uie10_get_XamlRoot( void *iface, void **out );
HRESULT WINAPI uwp_uie10_put_XamlRoot( void *iface, void *val );
HRESULT WINAPI uwp_uie10_get_Shadow( void *iface, void **out );
HRESULT WINAPI uwp_uie10_put_Shadow( void *iface, void *val );
HRESULT WINAPI uwp_fe6_get_ActualTheme( IInspectable *iface, int *val );
HRESULT WINAPI uwp_fe6_add_ActualThemeChanged( IInspectable *iface, void *handler, EventRegistrationToken *tok );
HRESULT WINAPI uwp_fe6_remove_ActualThemeChanged( IInspectable *iface, EventRegistrationToken tok );
HRESULT WINAPI uwp_fe7_get_IsLoaded( IInspectable *iface, boolean *val );
HRESULT WINAPI uwp_fe7_add_EffectiveViewportChanged( IInspectable *iface, void *handler, EventRegistrationToken *tok );
HRESULT WINAPI uwp_fe7_remove_EffectiveViewportChanged( IInspectable *iface, EventRegistrationToken tok );
HRESULT WINAPI uwp_fe3_add_DataContextChanged( void *iface, void *handler, EventRegistrationToken *tok );
HRESULT WINAPI uwp_fe3_remove_DataContextChanged( void *iface, EventRegistrationToken tok );
HRESULT WINAPI uwp_fe3_add_Loading( void *iface, void *handler, EventRegistrationToken *tok );
HRESULT WINAPI uwp_fe3_remove_Loading( void *iface, EventRegistrationToken tok );
HRESULT WINAPI uwp_fe2_get_RequestedTheme( void *iface, int *out );
HRESULT WINAPI uwp_fe2_put_RequestedTheme( void *iface, int val );

/* Class factory & statics vtables */
extern const void *uwp_cf_act_vtbl[16];
extern const void *uwp_cf_comp_vtbl[64];
extern const void *uwp_cf_comp_act_vtbl[64];
extern const void *uwp_font_family_comp_act_vtbl[64];
extern const void *uwp_cf_statics_vtbl[64];
extern const void *uwp_dp_statics_vtbl[32];
extern const void *uwp_bitmap_image_factory_vtbl[16];
extern const void *uwp_font_family_factory_vtbl[16];

/* Control vtables */
extern const void *uwp_asb_vtbl[32];
extern const void *uwp_asb2_vtbl[16];
extern const void *uwp_splitview_vtbl[32];
extern const void *uwp_splitview2_vtbl[16];
extern const void *uwp_cd2_vtbl[24];
extern const void *uwp_cd_vtbl[48];
extern const void *uwp_cd3_vtbl[16];
extern const void *uwp_ctrl_prot_vtbl[16];
extern const void *uwp_ctrl_vtbl[64];
extern const void *uwp_ctrl_bg23_vtbl[32];
extern const void *uwp_bis_vtbl[16];
extern const void *uwp_symbol_icon_vtbl[16];
extern const void *uwp_dwxs_native_vtbl[16];
extern const void *uwp_flyout_vtbl[128];
extern const void *uwp_tabview_vtbl[128];
extern const void *uwp_tabview_vtbl_uwp2[128];
HRESULT WINAPI uwp_items_ctrl_get_ItemsSource( void *iface, void **out );
HRESULT WINAPI uwp_items_ctrl_put_ItemsSource( void *iface, void *src );
extern const void *uwp_flyout5_vtbl[16];
extern const void *uwp_menu_flyout_vtbl[16];
extern const void *uwp_menubar_item_vtbl[16];
extern const void *uwp_input_scope_vtbl[12];
extern const void *uwp_input_scope_name_vtbl[12];
extern const void *uwp_input_scope_name_factory_vtbl[16];
extern const void *uwp_grid_vtbl[32];
extern const void *uwp_grid3_vtbl[16];
extern const void *uwp_icmd_vtbl[16];
extern const void *uwp_icm_vtbl[12];
extern const void *uwp_scale_transform_vtbl[16];
extern const void *uwp_transform_group_vtbl[16];
extern const void *uwp_matrix_transform_vtbl[16];
extern const void *uwp_items_ctrl_vtbl[32];
extern const void *uwp_items_repeater_vtbl[32];
extern const void *uwp_ka_args_vtbl[16];
extern const void *uwp_ka_vtbl[32];
extern const void *uwp_key_args_vtbl[16];
extern const void *uwp_mf2_vtbl[16];
extern const void *uwp_mfi3_vtbl[16];
extern const void *uwp_mfi_vtbl[32];
extern const void *uwp_mfsi_vtbl[16];
extern const void *uwp_navview_vtbl[112];
extern const void *uwp_progress_ring_vtbl[16];
extern const void *uwp_rowcol_vtbl[32];
extern const void *uwp_selector_vtbl[20];
extern const void *uwp_combobox_vtbl[24];
extern const void *uwp_combobox6_vtbl[24];
extern const void *uwp_pivot_vtbl[32];
extern const void *uwp_pivot_item_vtbl[12];
extern const void *uwp_cdp_vtbl[64];
extern const void *uwp_uie10_vtbl[16];
extern const void *uwp_xaml_root_vtbl[16];
extern const void *uwp_tb_vtbl[128];
extern const void *uwp_tb2_vtbl[24];
extern const void *uwp_tb6_vtbl[16];
extern const void *uwp_rtb_vtbl[64];
extern const void *uwp_sb_vtbl[24];
extern const void *uwp_paragraph_vtbl[64];
extern const void *uwp_run_vtbl[16];
extern const void *uwp_teachingtip_vtbl[64];
extern const void *uwp_timer_vtbl[19];
extern const void *uwp_tmfi_vtbl[16];
extern const void *uwp_xaml_cmd_vtbl[32];
extern const void *uwp_cc_vtbl[128];
extern const void *uwp_vb_vtbl[16];
extern const void *uwp_border_vtbl[32];
extern const void *uwp_btn_vtbl[32];
extern const void *uwp_tbtn_vtbl[32];
extern const void *uwp_toggle_switch_vtbl[24];
extern const void *uwp_popup_vtbl[32];
extern const void *uwp_popup2_vtbl[16];
extern const void *uwp_popup3_vtbl[16];
extern const void *uwp_panel_vtbl[32];
extern const void *uwp_ui7_vtbl[32];
extern const void *uwp_frame_vtbl[48];
extern const void *uwp_scp_vtbl[16];
extern const void *uwp_scp_native_vtbl[8];
extern const void *uwp_ui4_vtbl[32];
extern const void *uwp_ui5_vtbl[36];
extern const void *uwp_button_flyout_vtbl[8];
extern const void *uwp_frame3_vtbl[16];
extern const void *uwp_frame5_vtbl[16];
extern const void *uwp_frame_winui_vtbl[48];
extern const void *uwp_cf_comp_vtbl[64];
extern const void *uwp_cf_comp_act_vtbl[64];
extern const void *uwp_font_family_comp_act_vtbl[64];
HRESULT WINAPI uwp_frame2_get_BackStack( void *iface, IInspectable **out );
HRESULT WINAPI uwp_frame2_get_ForwardStack( void *iface, IInspectable **out );
HRESULT WINAPI uwp_frame5_get_IsNavigationStackEnabled( void *iface, boolean *value );
HRESULT WINAPI uwp_frame5_put_IsNavigationStackEnabled( void *iface, boolean value );
HRESULT WINAPI uwp_frame5_NavigateToType( void *iface, void *type_name_ptr, IInspectable *param, void *nav_options, boolean *result );
extern const void *uwp_frame2_vtbl[16];
extern const void *uwp_page_vtbl[16];
extern const void *uwp_sv_vtbl[72];
extern const void *uwp_data_template_vtbl[];
extern const void *uwp_dts_vtbl[];
extern const void *uwp_dts2_vtbl[];
extern const void *uwp_el_obsvec_vtbl[16];
extern const void *uwp_el_vec_vtbl[24];
extern const void *uwp_el_vecview_vtbl[16];
extern const void *uwp_el_iterable_vtbl[16];
extern const ITypeInfoVtbl uwp_disp_ti_vtbl;
extern const struct IDispatchVtbl uwp_disp_vtbl;

/* Binding & PropertyPath vtables */
extern const struct uwp_binding_vtbl uwp_binding_vtbl;
extern const struct uwp_pp_vtbl uwp_pp_vtbl;

/* Brush / media / font / geometry / StateTrigger vtables */
extern const void *uwp_brush_vtbl[16];
extern const void *uwp_font_family_vtbl[16];
extern const void *uwp_font_icon_vtbl[24];
extern const void *uwp_image_brush_vtbl[16];
extern const void *uwp_tile_brush_vtbl[16];
extern const void *uwp_grad_brush_vtbl[16];
extern const void *uwp_lgb_vtbl[16];
extern const void *uwp_grad_stop_vtbl[16];
extern const void *uwp_path_geom_vtbl[16];
extern const void *uwp_path_geom_f2_vtbl[16];
extern const void *uwp_mpe_vtbl[24];
extern const void *uwp_bi_vtbl[24];
extern const void *uwp_bs_vtbl[16];
extern const void *uwp_img_vtbl[24];
extern const void *uwp_shape_vtbl[32];
extern const void *uwp_rect_vtbl[16];
extern const void *uwp_xcbb_prot_vtbl[16];
extern const void *uwp_lis_vtbl[16];
extern const void *uwp_scb_vtbl[16];
extern const struct uwp_state_trigger_vtbl uwp_state_trigger_vtbl;
extern const struct uwp_state_trigger_pub_vtbl uwp_state_trigger_pub_vtbl;
extern const void *uwp_adaptive_trigger_vtbl[16];

/* WebView2 vtables */
extern const void *wv22_vtbl[256];
extern const void *wv2_do_vtbl[64];
extern const void *wv2_vtbl[256];

/* Singleton class-factory objects and statics vtables */
extern const void *uwp_buttonbase_statics_vtbl[16];
extern const void *uwp_selector_statics_vtbl[16];
extern const void *uwp_uielement_statics_vtbl[128];
extern const void *uwp_uielement_routed_statics_vtbl[32];
extern const void *uwp_grid_statics_vtbl[24];
extern const void *winui_grid_statics_vtbl[24];
extern const void *uwp_focus_manager_statics_vtbl[16];
extern const void *binding_ops_statics_vtbl[8];
extern const void *thickness_helper_statics_vtbl[8];
extern const void *xaml_markup_helper_statics_vtbl[16];
extern const void *uwp_cf_scp_native_vtbl[8];
extern struct uwp_class_factory scb_factory_obj;
extern struct uwp_class_factory vsm_factory_obj;
extern struct uwp_class_factory sb_factory_obj;
extern struct uwp_class_factory sb_factory_winui3_obj;
extern struct uwp_class_factory auto_props_factory_obj;
extern struct uwp_class_factory vth_factory_obj;
extern struct uwp_class_factory ap_factory_obj;
extern struct uwp_class_factory feap_factory_obj;
extern struct uwp_class_factory th_factory_obj;
extern struct uwp_class_factory akm_factory_obj;
extern struct uwp_class_factory dt_factory_obj;
extern struct xbh_factory_obj_s xbh_factory_obj;

/* Shared statics helpers across uwp_statics.c and uwp_statics_controls.c */
struct uwp_class_factory *uwp_cf_from_any( void *iface );
extern const void *comp_target_statics_obj;
struct uwp_fm4_statics_s { const void **vtbl; };
extern struct uwp_fm4_statics_s uwp_fm4_statics_obj;
extern struct uwp_fm4_statics_s uwp_fm6_statics_obj;
__x_ABI_CWindows_CUI_CComposition_CICompositor *ecp_get_compositor( void );
ULONG WINAPI ecp_AddRef( void *iface );
ULONG WINAPI ecp_Release( void *iface );
HRESULT WINAPI ecp_GetIids( void *iface, ULONG *c, IID **i );
HRESULT WINAPI ecp_GetRuntimeClassName( void *iface, HSTRING *n );
HRESULT WINAPI ecp_GetTrustLevel( void *iface, TrustLevel *l );
HRESULT WINAPI uwp_cf_dp_prop( void *iface, void **out );
HRESULT WINAPI vsm_get_CustomVisualStateManagerProperty( void *iface, void **out );
struct uwp_element *uwp_vsm_find_target( struct uwp_element *scope, const WCHAR *name );

/* Shared helpers/slots across uwp_framework_element.c and uwp_fe_events.c */
const WCHAR *uwp_tpl_part_class( const WCHAR *nm );
BOOL uwp_tpl_part_collapsed( const WCHAR *nm );
void uwp_element_add_named( struct uwp_element *owner, struct uwp_element *el );
HRESULT WINAPI uwp_do2_UnregisterPropertyChangedCallback( void *iface, void *dp, INT64 token );
HRESULT WINAPI uwp_ui_get_DesiredSize( void *iface, Size *sz );
HRESULT WINAPI uwp_ui_get_Visibility( void *iface, int *vis );
HRESULT WINAPI uwp_ui_put_Visibility( void *iface, int vis );
HRESULT WINAPI uwp_ui_get_RenderSize( void *iface, Size *sz );
HRESULT WINAPI uwp_ui_get_IsHitTestVisible( void *iface, boolean *val );
HRESULT WINAPI uwp_ui_put_IsHitTestVisible( void *iface, boolean val );
HRESULT WINAPI uwp_ui_CapturePointer( void *iface, void *pointer, boolean *ret );
HRESULT WINAPI uwp_ui_ReleasePointerCapture( void *iface, void *pointer );
HRESULT WINAPI uwp_ui_ReleasePointerCaptures( void *iface );
HRESULT WINAPI uwp_fe_get_Style( void *iface, IInspectable **out );
HRESULT WINAPI uwp_fe_get_MinWidth( void *iface, double *val );
HRESULT WINAPI uwp_fe_put_MinWidth( void *iface, double val );
HRESULT WINAPI uwp_fe_get_MaxWidth( void *iface, double *val );
HRESULT WINAPI uwp_fe_put_MaxWidth( void *iface, double val );
HRESULT WINAPI uwp_fe_get_MinHeight( void *iface, double *val );
HRESULT WINAPI uwp_fe_put_MinHeight( void *iface, double val );
HRESULT WINAPI uwp_fe_get_MaxHeight( void *iface, double *val );
HRESULT WINAPI uwp_fe_put_MaxHeight( void *iface, double val );
HRESULT WINAPI uwp_fe_add_SizeChanged( void *iface, void *handler, EventRegistrationToken *tok );
HRESULT WINAPI uwp_fe_remove_SizeChanged( void *iface, EventRegistrationToken tok );
HRESULT WINAPI uwp_fe_add_LayoutUpdated( void *iface, void *handler, EventRegistrationToken *tok );
HRESULT WINAPI uwp_fe_remove_LayoutUpdated( void *iface, EventRegistrationToken tok );
HRESULT WINAPI uwp_fe_remove_Unloaded( void *iface, EventRegistrationToken tok );
#define UWP_UI_PTR_EVENT_DECL( name ) \
    HRESULT WINAPI uwp_ui_add_##name( void *iface, void *handler, EventRegistrationToken *tok ); \
    HRESULT WINAPI uwp_ui_remove_##name( void *iface, EventRegistrationToken tok )
UWP_UI_PTR_EVENT_DECL( PointerPressed );
UWP_UI_PTR_EVENT_DECL( PointerMoved );
UWP_UI_PTR_EVENT_DECL( PointerReleased );
UWP_UI_PTR_EVENT_DECL( PointerEntered );
UWP_UI_PTR_EVENT_DECL( PointerExited );
UWP_UI_PTR_EVENT_DECL( PointerCaptureLost );
UWP_UI_PTR_EVENT_DECL( Tapped );
UWP_UI_PTR_EVENT_DECL( PointerCanceled );
UWP_UI_PTR_EVENT_DECL( PointerWheelChanged );
#undef UWP_UI_PTR_EVENT_DECL

#endif /* __WINE_WINDOWS_UI_XAML_UWP_VTABLES_H */
