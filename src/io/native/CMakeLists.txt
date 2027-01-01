add_library(pongocad_io_native STATIC
    src/DrawingMerge.cpp
    src/DrawingNumbers.cpp
    src/JsonMerge.cpp
    src/NativeSerializer.cpp
)
add_library(PongoCAD::io_native ALIAS pongocad_io_native)

target_include_directories(pongocad_io_native
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(pongocad_io_native
    PUBLIC
        PongoCAD::core_model
        Qt6::Core
    PRIVATE
        PongoCAD::core_commands
        PongoCAD::core_text
        pongocad_warnings
        pongocad_sanitizers
)
