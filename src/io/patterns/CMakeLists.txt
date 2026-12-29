add_library(pongocad_io_patterns STATIC
    src/PatternFile.cpp
    src/ShapeFile.cpp
)
add_library(PongoCAD::io_patterns ALIAS pongocad_io_patterns)

target_include_directories(pongocad_io_patterns
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(pongocad_io_patterns
    PUBLIC
        PongoCAD::core_model
    PRIVATE
        pongocad_warnings
        pongocad_sanitizers
)
