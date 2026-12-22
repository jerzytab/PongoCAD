add_library(microcad_core_index STATIC
    src/SpatialIndex.cpp
)
add_library(MicroCAD::core_index ALIAS microcad_core_index)

target_include_directories(microcad_core_index
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

# Depends only on geometry: core_model owns an index (see docs/adr/0002).
target_link_libraries(microcad_core_index
    PUBLIC
        MicroCAD::core_geometry
    PRIVATE
        microcad_warnings
        microcad_sanitizers
)
