add_library(microcad_io_patterns STATIC
    src/PatternFile.cpp
    src/ShapeFile.cpp
)
add_library(MicroCAD::io_patterns ALIAS microcad_io_patterns)

target_include_directories(microcad_io_patterns
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(microcad_io_patterns
    PUBLIC
        MicroCAD::core_model
    PRIVATE
        microcad_warnings
        microcad_sanitizers
)
