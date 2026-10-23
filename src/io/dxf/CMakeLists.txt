add_library(opencad2d_io_dxf STATIC
    src/DxfAdapter.cpp
)
add_library(OpenCAD2D::io_dxf ALIAS opencad2d_io_dxf)

target_include_directories(opencad2d_io_dxf
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(opencad2d_io_dxf
    PUBLIC
        OpenCAD2D::core_model
    PRIVATE
        opencad2d_warnings
        opencad2d_sanitizers
)
