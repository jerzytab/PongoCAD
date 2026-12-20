add_library(opencad2d_core_index STATIC
    src/SpatialIndex.cpp
)
add_library(OpenCAD2D::core_index ALIAS opencad2d_core_index)

target_include_directories(opencad2d_core_index
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

# Depends only on geometry: core_model owns an index (see docs/adr/0002).
target_link_libraries(opencad2d_core_index
    PUBLIC
        OpenCAD2D::core_geometry
    PRIVATE
        opencad2d_warnings
        opencad2d_sanitizers
)
