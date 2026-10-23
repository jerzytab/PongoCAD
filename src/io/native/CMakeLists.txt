add_library(opencad2d_io_native STATIC
    src/NativeSerializer.cpp
)
add_library(OpenCAD2D::io_native ALIAS opencad2d_io_native)

target_include_directories(opencad2d_io_native
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(opencad2d_io_native
    PUBLIC
        OpenCAD2D::core_model
        Qt6::Core
    PRIVATE
        opencad2d_warnings
        opencad2d_sanitizers
)
