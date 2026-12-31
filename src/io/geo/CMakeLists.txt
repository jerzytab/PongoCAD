# Files of maps: GeoPackage, SHP, GeoJSON and GML (no Qt; SQLite comes with PROJ).
add_library(pongocad_io_geo STATIC
    include/pongocad/io/geo/FeatureSet.hpp
    src/FeatureSet.cpp
    include/pongocad/io/geo/PlacedMap.hpp
    src/PlacedMap.cpp
    include/pongocad/io/geo/GeoPackage.hpp
    include/pongocad/io/geo/MapExport.hpp
    include/pongocad/io/geo/MapService.hpp
    include/pongocad/io/geo/Gml.hpp
    src/Arcs.cpp
    src/Arcs.hpp
    src/Binary.cpp
    src/Binary.hpp
    src/FieldKinds.cpp
    src/FieldKinds.hpp
    src/FieldNames.cpp
    src/FieldNames.hpp
    src/GeoJson.cpp
    src/GeoJsonWriter.cpp
    src/GeoPackage.cpp
    src/Gml.cpp
    src/Letters.cpp
    src/Letters.hpp
    src/MapExport.cpp
    src/MapService.cpp
    src/Rings.cpp
    src/Rings.hpp
    src/SamePoint.hpp
    src/ShapeFile.cpp
    src/SystemNames.cpp
    src/SystemNames.hpp
    src/ShapeFileWriter.cpp
    src/Xml.cpp
    src/Xml.hpp
)
add_library(PongoCAD::io_geo ALIAS pongocad_io_geo)
target_include_directories(pongocad_io_geo PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_link_libraries(pongocad_io_geo
    PUBLIC
        PongoCAD::core_model
    PRIVATE
        pongocad_sqlite
        pongocad_warnings
        pongocad_sanitizers
)
