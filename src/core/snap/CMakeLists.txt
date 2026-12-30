add_library(pongocad_core_snap STATIC
    src/PageLines.cpp
    src/SnapEngine.cpp
    src/TouchingCircle.cpp
    src/TouchingLine.cpp
    src/Tracking.cpp
)
add_library(PongoCAD::core_snap ALIAS pongocad_core_snap)

target_include_directories(pongocad_core_snap
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(pongocad_core_snap
    PUBLIC
        PongoCAD::core_model
        PongoCAD::core_index
    PRIVATE
        pongocad_warnings
        pongocad_sanitizers
)
