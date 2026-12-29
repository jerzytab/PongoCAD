add_library(pongocad_core_index STATIC
    src/SpatialIndex.cpp
)
add_library(PongoCAD::core_index ALIAS pongocad_core_index)

target_include_directories(pongocad_core_index
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

# Depends only on geometry: core_model owns an index (see docs/adr/0002).
target_link_libraries(pongocad_core_index
    PUBLIC
        PongoCAD::core_geometry
    PRIVATE
        pongocad_warnings
        pongocad_sanitizers
)
