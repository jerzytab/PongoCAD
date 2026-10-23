add_executable(opencad2d_tests
    core/test_geometry_smoke.cpp
)

target_link_libraries(opencad2d_tests
    PRIVATE
        OpenCAD2D::core_geometry
        OpenCAD2D::core_model
        OpenCAD2D::core_commands
        OpenCAD2D::core_index
        OpenCAD2D::core_snap
        Catch2::Catch2WithMain
        opencad2d_warnings
        opencad2d_sanitizers
)

catch_discover_tests(opencad2d_tests)
