add_library(opencad2d_core_geometry STATIC
    src/Vec2.cpp
    src/Primitives.cpp
    src/Intersections.cpp
    src/Ellipse.cpp
    src/Text.cpp
    src/Dashes.cpp
    src/Dimension.cpp
    src/Hatch.cpp
    src/RegionFinder.cpp
    src/Spline.cpp
)
add_library(OpenCAD2D::core_geometry ALIAS opencad2d_core_geometry)

target_include_directories(opencad2d_core_geometry
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(opencad2d_core_geometry
    PRIVATE
        opencad2d_warnings
        opencad2d_sanitizers
)
