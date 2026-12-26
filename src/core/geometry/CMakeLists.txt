add_library(pongocad_core_geometry STATIC
    src/Annotation.cpp
    src/Vec2.cpp
    src/Primitives.cpp
    src/Intersections.cpp
    src/ConstructionLine.cpp
    src/Ellipse.cpp
    src/Text.cpp
    src/Dashes.cpp
    src/Dimension.cpp
    src/Flatten.cpp
    src/Leader.cpp
    src/Table.cpp
    src/TableFormula.cpp
    src/Hatch.cpp
    src/Outline.cpp
    src/PlanarGraph.cpp
    src/PolylineOffset.cpp
    src/Region.cpp
    src/RegionFinder.cpp
    src/RevisionCloud.cpp
    src/Slope.cpp
    src/Spline.cpp
    src/SplineOffset.cpp
    src/WidePolyline.cpp
)
add_library(PongoCAD::core_geometry ALIAS pongocad_core_geometry)

target_include_directories(pongocad_core_geometry
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(pongocad_core_geometry
    PRIVATE
        PongoCAD::core_text
        pongocad_warnings
        pongocad_sanitizers
)
