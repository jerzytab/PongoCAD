include(Proj.cmake)

add_library(pongocad_geodesy STATIC
    include/pongocad/geodesy/CoordinateSystems.hpp
    src/CoordinateSystems.cpp
)
add_library(PongoCAD::geodesy ALIAS pongocad_geodesy)
target_include_directories(pongocad_geodesy PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_link_libraries(pongocad_geodesy
    PUBLIC
        PongoCAD::core_geometry
    PRIVATE
        PROJ::proj
        pongocad_warnings
        pongocad_sanitizers
)
