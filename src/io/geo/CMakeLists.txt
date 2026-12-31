# Files of maps: SHP and GeoJSON (no Qt, no other libraries).
add_library(pongocad_io_geo STATIC
    include/pongocad/io/geo/FeatureSet.hpp
    src/FeatureSet.cpp
    include/pongocad/io/geo/PlacedMap.hpp
    src/PlacedMap.cpp
    src/GeoJson.cpp
    src/Letters.cpp
    src/Letters.hpp
    src/SamePoint.hpp
    src/ShapeFile.cpp
)
add_library(PongoCAD::io_geo ALIAS pongocad_io_geo)
target_include_directories(pongocad_io_geo PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_link_libraries(pongocad_io_geo
    PUBLIC
        PongoCAD::core_model
    PRIVATE
        pongocad_warnings
        pongocad_sanitizers
)
