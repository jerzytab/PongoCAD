add_executable(microcad_tests
    core/test_geometry_smoke.cpp
    core/geometry/test_ellipse_text.cpp
    core/geometry/test_dashes.cpp
    core/geometry/test_dimension.cpp
    core/geometry/test_hatch.cpp
    core/geometry/test_region.cpp
    core/geometry/test_polyline_offset.cpp
    core/geometry/test_wide_polyline.cpp
    core/geometry/test_revision_cloud.cpp
    core/geometry/test_spline.cpp
    core/model/test_annotation_geometry.cpp
    core/model/test_annotations.cpp
    core/model/test_block_constraints.cpp
    core/model/test_drawing_constraints.cpp
    core/model/test_copied_constraints.cpp
    core/model/test_block_formulas.cpp
    core/model/test_block_lengths.cpp
    core/model/test_block_looks.cpp
    core/model/test_block_parameters.cpp
    core/model/test_dimension_model.cpp
    core/model/test_leader.cpp
    core/model/test_table.cpp
    core/model/test_associations.cpp
    core/model/test_insert_clip.cpp
    core/model/test_references.cpp
    core/model/test_more_followers.cpp
    core/model/test_slope_links.cpp
    core/model/test_seen_through.cpp
    core/model/test_curve_editing.cpp
    core/model/test_hatch_model.cpp
    core/model/test_spline_model.cpp
    core/model/test_stretch.cpp
    core/model/test_text_style.cpp
    core/model/test_measure.cpp
    core/model/test_units.cpp
    core/model/test_draw_order.cpp
    core/model/test_blocks.cpp
    core/model/test_calculator.cpp
    core/model/test_layer_states.cpp
    core/model/test_layouts.cpp
    core/model/test_document.cpp
    core/model/test_fields.cpp
    core/model/test_edit_geometry.cpp
    core/model/test_lengthen.cpp
    core/model/test_polyline_edit.cpp
    core/model/test_line_style.cpp
    core/model/test_selection_set.cpp
    core/commands/test_commands.cpp
    core/commands/test_line_text.cpp
    core/geometry/test_slope.cpp
    tools/test_object_snap_tool.cpp
    tools/test_opening_tool.cpp
    tools/test_polyline_edit_tool.cpp
    tools/test_slope_tool.cpp
    core/commands/test_paste.cpp
    core/commands/test_block_commands.cpp
    core/commands/test_block_attributes.cpp
    core/commands/test_audit.cpp
    core/commands/test_find_text.cpp
    core/commands/test_purge.cpp
    core/commands/test_format.cpp
    core/commands/test_style_names.cpp
    core/snap/test_snap_engine.cpp
    core/snap/test_touching_circle.cpp
    core/snap/test_touching_line.cpp
    core/snap/test_tracking.cpp
    core/index/test_spatial_index.cpp
    tools/test_command_catalog.cpp
    tools/test_tools.cpp
    tools/test_annotation_tools.cpp
    tools/test_annotative_tools.cpp
    tools/test_dimension_tools.cpp
    tools/test_data_extraction.cpp
    tools/test_donut_wipeout.cpp
    tools/test_special_dimensions.cpp
    tools/test_dimension_editing.cpp
    tools/test_modify_tools.cpp
    tools/test_groups.cpp
    tools/test_lasso.cpp
    tools/test_sight_and_touch.cpp
    tools/test_frames_and_leaders.cpp
    tools/test_array_form.cpp
    tools/test_command_options.cpp
    tools/test_multilines.cpp
    tools/test_blend.cpp
    tools/test_leader_tool.cpp
    tools/test_lengthen_tool.cpp
    tools/test_table_tool.cpp
    tools/test_block_length_tools.cpp
    tools/test_constraint_tools.cpp
    tools/test_block_tools.cpp
    tools/test_attributes.cpp
    tools/test_change_tools.cpp
    tools/test_revision_cloud.cpp
    tools/test_sign_tool.cpp
    tools/test_layout_tools.cpp
    tools/test_hatch_tool.cpp
    tools/test_region_tools.cpp
    tools/test_construction_lines.cpp
    tools/test_clip_tool.cpp
    tools/test_images.cpp
    tools/test_command_help.cpp
    tools/test_language.cpp
    tools/test_arc_tool.cpp
    tools/test_circle_tool.cpp
    tools/test_draw_order_tool.cpp
    tools/test_layer_content_tools.cpp
    tools/test_layer_tools.cpp
    tools/test_boundary_tool.cpp
    tools/test_spline_tool.cpp
    tools/test_entity_properties.cpp
    tools/test_object_filter.cpp
    tools/test_ucs.cpp
    tools/test_units_input.cpp
    tools/test_inquiry_tools.cpp
)

target_link_libraries(microcad_tests
    PRIVATE
        MicroCAD::core_geometry
        MicroCAD::core_model
        MicroCAD::core_commands
        MicroCAD::core_index
        MicroCAD::core_snap
        MicroCAD::tools
        Catch2::Catch2WithMain
        microcad_warnings
        microcad_sanitizers
)

target_compile_definitions(microcad_tests PRIVATE
    MICROCAD_SOURCE="${CMAKE_SOURCE_DIR}/src"
    MICROCAD_TOOLS_SOURCE="${CMAKE_SOURCE_DIR}/src/tools/src"
    MICROCAD_UI_HEADERS="${CMAKE_SOURCE_DIR}/src/ui/include/microcad/ui"
    MICROCAD_UI_SOURCE="${CMAKE_SOURCE_DIR}/src/ui/src"
)

catch_discover_tests(microcad_tests)

# UI tests: Qt Core only, no QApplication. Built when the GUI is built.
if(TARGET MicroCAD::ui)
    add_executable(microcad_ui_tests
        ui/main.cpp
        ui/test_annotations_ui.cpp
        ui/test_calculator_ui.cpp
        ui/test_arrangement.cpp
        ui/test_chat_ui.cpp
        ui/test_chat_drawing.cpp
        ui/test_canvas_render.cpp
        ui/test_dimension_style.cpp
        ui/test_text_style.cpp
        ui/test_command_line.cpp
        ui/test_point_fields.cpp
    ui/test_snap_once.cpp
        ui/test_drawing_tabs.cpp
        ui/test_application_menu.cpp
        ui/test_transmit.cpp
        ui/test_find.cpp
        ui/test_views.cpp
        ui/test_model_panes.cpp
        ui/test_format.cpp
        ui/test_tools_menu.cpp
        ui/test_draw_menu.cpp
        ui/test_dimension_menu.cpp
        ui/test_modify_menu.cpp
        ui/test_groups_ui.cpp
        ui/test_sight_ui.cpp
        ui/test_command_names.cpp
        ui/test_filter_dialog.cpp
        ui/test_quick_properties.cpp
        ui/test_multilines_ui.cpp
        ui/test_insert.cpp
        ui/test_scripts_ui.cpp
        ui/test_text_editor.cpp
        ui/test_layer_commands_ui.cpp
        ui/test_ucs_ui.cpp
        ui/test_units_ui.cpp
        ui/test_style_names.cpp
        ui/test_about.cpp
        ui/test_array_ui.cpp
        ui/test_splash.cpp
        ui/test_block_ui.cpp
        ui/test_table_ui.cpp
        ui/test_block_editor.cpp
        ui/test_block_lengths.cpp
        ui/test_block_looks.cpp
        ui/test_clipboard_ui.cpp
        ui/test_layout_ui.cpp
        ui/test_library_ui.cpp
        ui/test_marketplace_ui.cpp
        ui/test_references_ui.cpp
        ui/test_images_ui.cpp
        ui/test_project_ui.cpp
        ui/test_fields_ui.cpp
        ui/test_help.cpp
        ui/test_constraints_ui.cpp
        ui/test_settings_ui.cpp
        ui/test_shortcuts.cpp
        ui/test_patterns_ui.cpp
        ui/test_hatch_ui.cpp
        ui/test_document_file.cpp
        ui/test_honest_ui.cpp
        ui/test_properties_panel.cpp
        ui/test_viewport.cpp
    )
    target_link_libraries(microcad_ui_tests
        PRIVATE
            MicroCAD::ui
            Qt6::Network
            Catch2::Catch2
            microcad_warnings
            microcad_sanitizers
    )
    target_compile_definitions(microcad_ui_tests PRIVATE MICROCAD_PACKAGES="${CMAKE_SOURCE_DIR}/docs/paczki")
    # Next to the app so the Qt DLLs it deploys are found on Windows.
    set_target_properties(microcad_ui_tests PROPERTIES
        AUTOMOC ON # a slot in test_insert.cpp
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
    if(TARGET microcad_app)
        add_dependencies(microcad_ui_tests microcad_app)
    endif()
    # There is one system clipboard for all of them.
    catch_discover_tests(microcad_ui_tests DISCOVERY_MODE PRE_TEST TEST_SPEC "[clipboard]" PROPERTIES RESOURCE_LOCK clipboard)
    catch_discover_tests(microcad_ui_tests DISCOVERY_MODE PRE_TEST TEST_SPEC "~[clipboard]~[popup]")
    # An open list closes when a window of another test takes the focus, so these
    # stay off the desktop.
    catch_discover_tests(microcad_ui_tests DISCOVERY_MODE PRE_TEST TEST_SPEC "[popup]" PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

    # Rendering benchmarks; run manually from a Release build.
    add_executable(microcad_ui_benchmarks
        benchmarks/bench_render.cpp
        benchmarks/bench_window.cpp
    )
    target_link_libraries(microcad_ui_benchmarks
        PRIVATE
            MicroCAD::ui
            Catch2::Catch2
            microcad_warnings
    )
    set_target_properties(microcad_ui_benchmarks PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
    if(TARGET microcad_app)
        add_dependencies(microcad_ui_benchmarks microcad_app)
    endif()
endif()

# Performance benchmarks: built with the tests, run manually (not part of CTest).
add_executable(microcad_benchmarks
    benchmarks/bench_core.cpp
)

target_link_libraries(microcad_benchmarks
    PRIVATE
        MicroCAD::core_geometry
        MicroCAD::core_model
        MicroCAD::core_commands
        MicroCAD::core_snap
        Catch2::Catch2WithMain
        microcad_warnings
)

# Developer tool: UI screenshots for visual review (not a test).
if(TARGET MicroCAD::ui)
    add_executable(microcad_ui_snapshot snapshot/ui_snapshot.cpp)
    target_link_libraries(microcad_ui_snapshot PRIVATE MicroCAD::ui microcad_warnings)
    set_target_properties(microcad_ui_snapshot PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    if(TARGET microcad_app)
        add_dependencies(microcad_ui_snapshot microcad_app)
    endif()
endif()

# File format tests (native JSON and DXF). Built with the GUI because the io
# modules use Qt Core.
if(TARGET MicroCAD::io_native)
    add_executable(microcad_automation_tests
        automation/main.cpp
        automation/test_scripts.cpp
    )
    target_link_libraries(microcad_automation_tests
        PRIVATE
            MicroCAD::automation
            MicroCAD::core_text
            Catch2::Catch2
            microcad_warnings
            microcad_sanitizers
    )
    set_target_properties(microcad_automation_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
    if(TARGET microcad_app)
        add_dependencies(microcad_automation_tests microcad_app)
    endif()
    catch_discover_tests(microcad_automation_tests DISCOVERY_MODE PRE_TEST)

    add_executable(microcad_assistant_tests
        assistant/main.cpp
        assistant/Service.hpp
        assistant/test_claude.cpp
        assistant/test_history.cpp
        assistant/test_usage.cpp
        assistant/test_providers.cpp
    )
    target_link_libraries(microcad_assistant_tests
        PRIVATE
            MicroCAD::assistant
            MicroCAD::core_text
            Qt6::Network
            Catch2::Catch2
            microcad_warnings
            microcad_sanitizers
    )
    set_target_properties(microcad_assistant_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
    if(TARGET microcad_app)
        add_dependencies(microcad_assistant_tests microcad_app)
    endif()
    catch_discover_tests(microcad_assistant_tests DISCOVERY_MODE PRE_TEST)

    add_executable(microcad_io_tests
        io/test_annotations.cpp
        io/test_block_lengths.cpp
        io/test_images.cpp
        io/test_frames_and_leaders.cpp
        io/test_multilines.cpp
        io/test_groups.cpp
        io/test_solids.cpp
        io/test_followers.cpp
        io/native/test_native_serializer.cpp
        io/native/test_native_fields.cpp
        io/native/test_views.cpp
        io/dxf/test_aci_colors.cpp
        io/dxf/test_dxf.cpp
        io/dxf/test_dxf_constraints.cpp
        io/dxf/test_dxf_drawing_constraints.cpp
        io/dxf/test_dxf_text.cpp
        io/dxf/test_dxf_ucs.cpp
        io/dxf/test_dxf_regions.cpp
        io/dxf/test_dxf_wipeouts.cpp
        io/dxf/test_dxf_round_dimensions.cpp
        io/dxf/test_dxf_dimension_details.cpp
        io/package/test_package.cpp
        io/package/test_marketplace.cpp
        io/patterns/test_pattern_files.cpp
    )
    target_compile_definitions(microcad_io_tests PRIVATE
        MICROCAD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/io/dxf/data"
    )
    target_link_libraries(microcad_io_tests
        PRIVATE
            MicroCAD::io_native
            MicroCAD::core_commands
            MicroCAD::io_dxf
            MicroCAD::io_package
            MicroCAD::io_patterns
            MicroCAD::core_text
            Catch2::Catch2WithMain
            microcad_warnings
            microcad_sanitizers
    )
    set_target_properties(microcad_io_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
    if(TARGET microcad_app)
        add_dependencies(microcad_io_tests microcad_app)
    endif()
    catch_discover_tests(microcad_io_tests DISCOVERY_MODE PRE_TEST)
endif()
