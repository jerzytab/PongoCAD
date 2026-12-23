add_library(microcad_io_native STATIC
    src/NativeSerializer.cpp
)
add_library(MicroCAD::io_native ALIAS microcad_io_native)

target_include_directories(microcad_io_native
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(microcad_io_native
    PUBLIC
        MicroCAD::core_model
        Qt6::Core
    PRIVATE
        MicroCAD::core_text
        microcad_warnings
        microcad_sanitizers
)
