add_library(opencad2d_core_snap STATIC
    src/SnapEngine.cpp
    src/Tracking.cpp
)
add_library(OpenCAD2D::core_snap ALIAS opencad2d_core_snap)

target_include_directories(opencad2d_core_snap
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(opencad2d_core_snap
    PUBLIC
        OpenCAD2D::core_model
        OpenCAD2D::core_index
    PRIVATE
        opencad2d_warnings
        opencad2d_sanitizers
)
