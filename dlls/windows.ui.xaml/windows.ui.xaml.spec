@ stub CreateString
@ stub CreateXamlUIPresenter
@ stub DeleteString
@ stub DisableDeferredInvoke
@ stdcall -private DllCanUnloadNow()
@ stdcall -private DllGetActivationFactory(ptr ptr)
@ stdcall -private DllMain(long long ptr)
@ stub GetDependencyObjectAddress
@ stub GetErrorContextIndex
@ stub GetGlobalModuleParams
@ stub GetStringLen
@ stub GetStringRawBuffer
@ stub InitializeXamlDiagnosticsEx
@ stub OverrideXamlMetadataProvider
@ stub OverrideXamlResourcePropertyBag

# test hooks (wine test module drives the custom-member routing directly)
@ stdcall uwp_set_custom_xaml_member(ptr ptr ptr ptr ptr)
@ stdcall uwp_set_custom_xaml_member_obj(ptr ptr ptr ptr ptr)
@ stdcall uwp_add_custom_xaml_collection_item(ptr ptr ptr ptr ptr)
# test hook: route a known-bprop object value on an app-owned type through IXamlMember::SetValue
@ stdcall uwp_xbf_route_known_prop(ptr ptr long ptr ptr)
# test hook: record the XBF-declared app class name on an element (root-replacement mirror)
@ stdcall uwp_xbf_record_app_class(ptr ptr)
# test hook: winui element creation for face-vtbl tests (drives element_create_typed directly)
@ stdcall element_create_typed(ptr ptr)
# test hook: UWP-system element creation for face-vtbl tests (uwp_element_create)
@ stdcall uwp_element_create_typed(ptr ptr)
# test hook: read a TwoPaneView pane slot ("Pane1"/"Pane2") filled by the obj-member dispatch
@ stdcall uwp_two_pane_slot(ptr ptr ptr)
# test hook: probe the app+theme resource fallback chain (NULL start, app then theme sentinel)
@ stdcall uwp_rd_probe_key(ptr long ptr)
# test hook: arm the CoreApplication-view implicit-window-content candidate
# (the executor's op-0x17 capture runs only inside real app XBF parses)
@ stdcall xbf_coreview_root_store_inst(ptr)
# test hook: drive a root arrange pass on a wine-side element (SizeChanged/first-size tests)
@ stdcall uwp_test_arrange_root(ptr ptr)
# test hook: QI the cached IXamlType for a type name with a caller-supplied IID
@ stdcall uwp_test_cached_xaml_type_qis(ptr ptr)
# test hook: read the canonical IIDs of the former fabricated-GUID collisions
@ stdcall uwp_test_iid_canonical(long ptr)
# test hooks: class-flags plan cache evaluation, element flag sync, cache reset
@ stdcall uwp_test_class_flags_eval(wstr wstr ptr)
@ stdcall uwp_test_element_class_flags(ptr ptr)
@ stdcall uwp_test_class_flags_cache_reset()
@ stdcall uwp_test_class_flags_stats(ptr)
# test hooks: class-name classify cache and element-create plan cache evaluation/reset
@ stdcall uwp_test_classify_cache_eval(wstr ptr)
@ stdcall uwp_test_classify_cache_reset()
@ stdcall uwp_test_elem_create_plan_eval(wstr ptr)
@ stdcall uwp_test_elem_create_plan_reset()
@ stdcall uwp_test_xaml_name_cache_stats(ptr)
# test hooks: resource-dictionary bucket insert/find and hash-filter counters
@ stdcall uwp_test_rd_bucket_upsert(ptr wstr)
@ stdcall uwp_test_rd_bucket_find(ptr wstr)
@ stdcall uwp_test_rd_bucket_stats(ptr)
# test hooks: property-name dispatch id map and lookup counters
@ stdcall uwp_test_dp_name_id(wstr)
@ stdcall uwp_test_dp_name_stats(ptr)
# test hooks: element-name intern map, FindName scan counters, named-child setup
@ stdcall uwp_test_name_intern_id(wstr)
@ stdcall uwp_test_name_intern_stats(ptr)
@ stdcall uwp_test_name_intern_reset()
@ stdcall uwp_test_findname_eval(ptr wstr ptr)
@ stdcall uwp_test_setup_named_child(ptr ptr wstr)
# test hooks: cached element name predicate bitmask, raw name refresh, predicate probe
@ stdcall uwp_test_elem_name_flags(ptr ptr)
# test hook: baseline lock of element layout offsets and dispatch QI counters
@ stdcall uwp_test_xaml_baseline(ptr)
@ stdcall uwp_test_elem_set_name_raw(ptr wstr)
@ stdcall uwp_test_elem_predicates(ptr ptr)
@ stdcall uwp_test_binding_npc_handler()
@ stdcall uwp_test_lis_args_object()
@ stdcall uwp_test_mouse_pointer_device()
# test hook: fallback CoreDispatcher auxiliary (Phase C4)
@ stdcall uwp_test_fallback_dispatcher()
@ stdcall uwp_test_uwp_tdoc_object()
@ stdcall uwp_test_xaml_dp_token()
@ stdcall uwp_test_frame_factory()
@ stdcall uwp_test_page_factory()
@ stdcall uwp_test_canvas_factory()
@ stdcall uwp_test_rd_factory()
@ stdcall uwp_test_rd_empty_iter()
@ stdcall uwp_test_swapchain_panel_factory()
@ stdcall uwp_test_box_thickness_value(ptr long)
@ stdcall uwp_test_box_color_value(long)
@ stdcall uwp_test_static_factory_count()
@ stdcall uwp_test_static_factory_entry(long)
@ stdcall uwp_test_static_factory_name(long)
# test hooks: dynamic activation-factory registry (Phase A4e)
@ stdcall uwp_test_static_factory_lookup(wstr)
@ stdcall uwp_test_dynamic_factory_lookup(wstr ptr)
@ stdcall uwp_test_get_activation_factory_raw(wstr ptr)
@ stdcall uwp_test_dyn_factory_excluded(wstr)
@ stdcall uwp_test_winui3_class_allowed(wstr)
@ stdcall uwp_test_activation_registry_stats(ptr)
@ stdcall uwp_test_dynamic_factory_core_info(ptr ptr)
@ stdcall uwp_test_statics_object(long)
@ stdcall uwp_test_statics_controls_object(long)
@ stdcall uwp_test_ceol_instance(ptr)
# test hook: WinUI event-args objects (Phase B1)
@ stdcall uwp_test_winui_event_args(long)
# test hooks: dialog/nav/selector argument objects (Phase B2a)
@ stdcall uwp_test_dialog_args(long ptr ptr)
@ stdcall uwp_test_nav_args(long ptr ptr)
@ stdcall uwp_test_selector_args(long ptr ptr)
# test hooks: page/framework/transform/binding/ink argument objects (Phase B2b)
@ stdcall uwp_test_page_args(long ptr ptr ptr)
@ stdcall uwp_test_framework_args(long ptr)
@ stdcall uwp_test_general_transform_args(long long)
@ stdcall uwp_test_cmd_handler(ptr)
@ stdcall uwp_test_ink_presenter_args(ptr ptr)
# test hook: element event-args objects (Phase B3)
@ stdcall uwp_test_event_args(long ptr ptr)
# test hooks: pointer/core argument objects and core independent input source (Phase B4)
@ stdcall uwp_test_pointer_objects(long)
@ stdcall uwp_test_ciis_source()
@ stdcall uwp_test_ciis_source_count()
@ stdcall uwp_test_ciis_dispatch(long)
# test hooks: collection/parameterized objects and legacy WinUI collections (Phase B5)
@ stdcall uwp_test_collection_objects(long long long)
@ stdcall uwp_test_winui_collection(long ptr ptr)
@ stdcall uwp_test_winui_collection_append(ptr ptr)
# test hooks: storyboard runtime aux objects and legacy factory/root helpers (Phase B6)
@ stdcall uwp_test_storyboard_aux_objects(long ptr ptr)
@ stdcall uwp_test_legacy_ext_object(long)
# test hook: Window dummy/root helper objects (Phase D1)
@ stdcall uwp_test_xaml_window_helper(long)
