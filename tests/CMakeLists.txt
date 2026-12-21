add_executable(opencad2d_tests
    core/test_geometry_smoke.cpp
    core/geometry/test_ellipse_text.cpp
    core/geometry/test_dashes.cpp
    core/geometry/test_dimension.cpp
    core/geometry/test_hatch.cpp
    core/geometry/test_spline.cpp
    core/model/test_annotation_geometry.cpp
    core/model/test_dimension_model.cpp
    core/model/test_hatch_model.cpp
    core/model/test_spline_model.cpp
    core/model/test_text_style.cpp
    core/model/test_blocks.cpp
    core/model/test_layouts.cpp
    core/model/test_document.cpp
    core/model/test_edit_geometry.cpp
    core/model/test_line_style.cpp
    core/model/test_selection_set.cpp
    core/commands/test_commands.cpp
    core/snap/test_snap_engine.cpp
    core/snap/test_tracking.cpp
    core/index/test_spatial_index.cpp
    tools/test_command_catalog.cpp
    tools/test_tools.cpp
    tools/test_annotation_tools.cpp
    tools/test_dimension_tools.cpp
    tools/test_block_tools.cpp
    tools/test_layout_tools.cpp
    tools/test_hatch_tool.cpp
    tools/test_spline_tool.cpp
    tools/test_entity_properties.cpp
)

target_link_libraries(opencad2d_tests
    PRIVATE
        OpenCAD2D::core_geometry
        OpenCAD2D::core_model
        OpenCAD2D::core_commands
        OpenCAD2D::core_index
        OpenCAD2D::core_snap
        OpenCAD2D::tools
        Catch2::Catch2WithMain
        opencad2d_warnings
        opencad2d_sanitizers
)

catch_discover_tests(opencad2d_tests)

# UI tests: Qt Core only, no QApplication. Built when the GUI is built.
if(TARGET OpenCAD2D::ui)
    add_executable(opencad2d_ui_tests
        ui/main.cpp
        ui/test_canvas_render.cpp
        ui/test_dimension_style.cpp
        ui/test_text_style.cpp
        ui/test_block_ui.cpp
        ui/test_layout_ui.cpp
        ui/test_hatch_ui.cpp
        ui/test_document_file.cpp
        ui/test_honest_ui.cpp
        ui/test_properties_panel.cpp
        ui/test_viewport.cpp
    )
    target_link_libraries(opencad2d_ui_tests
        PRIVATE
            OpenCAD2D::ui
            Catch2::Catch2
            opencad2d_warnings
            opencad2d_sanitizers
    )
    # Next to the app so the Qt DLLs it deploys are found on Windows.
    set_target_properties(opencad2d_ui_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
    if(TARGET opencad2d_app)
        add_dependencies(opencad2d_ui_tests opencad2d_app)
    endif()
    catch_discover_tests(opencad2d_ui_tests DISCOVERY_MODE PRE_TEST)

    # Rendering benchmarks; run manually from a Release build.
    add_executable(opencad2d_ui_benchmarks
        benchmarks/bench_render.cpp
    )
    target_link_libraries(opencad2d_ui_benchmarks
        PRIVATE
            OpenCAD2D::ui
            Catch2::Catch2
            opencad2d_warnings
    )
    set_target_properties(opencad2d_ui_benchmarks PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
    if(TARGET opencad2d_app)
        add_dependencies(opencad2d_ui_benchmarks opencad2d_app)
    endif()
endif()

# Performance benchmarks: built with the tests, run manually (not part of CTest).
add_executable(opencad2d_benchmarks
    benchmarks/bench_core.cpp
)

target_link_libraries(opencad2d_benchmarks
    PRIVATE
        OpenCAD2D::core_geometry
        OpenCAD2D::core_model
        OpenCAD2D::core_commands
        OpenCAD2D::core_snap
        Catch2::Catch2WithMain
        opencad2d_warnings
)

# Developer tool: UI screenshots for visual review (not a test).
if(TARGET OpenCAD2D::ui)
    add_executable(opencad2d_ui_snapshot snapshot/ui_snapshot.cpp)
    target_link_libraries(opencad2d_ui_snapshot PRIVATE OpenCAD2D::ui opencad2d_warnings)
    set_target_properties(opencad2d_ui_snapshot PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    if(TARGET opencad2d_app)
        add_dependencies(opencad2d_ui_snapshot opencad2d_app)
    endif()
endif()

# File format tests (native JSON and DXF). Built with the GUI because the io
# modules use Qt Core.
if(TARGET OpenCAD2D::io_native)
    add_executable(opencad2d_io_tests
        io/native/test_native_serializer.cpp
        io/dxf/test_aci_colors.cpp
        io/dxf/test_dxf.cpp
        io/dxf/test_dxf_text.cpp
    )
    target_link_libraries(opencad2d_io_tests
        PRIVATE
            OpenCAD2D::io_native
            OpenCAD2D::io_dxf
            Catch2::Catch2WithMain
            opencad2d_warnings
            opencad2d_sanitizers
    )
    set_target_properties(opencad2d_io_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
    if(TARGET opencad2d_app)
        add_dependencies(opencad2d_io_tests opencad2d_app)
    endif()
    catch_discover_tests(opencad2d_io_tests DISCOVERY_MODE PRE_TEST)
endif()
