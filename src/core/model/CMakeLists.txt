add_library(opencad2d_core_model STATIC
    src/Block.cpp
    src/Document.cpp
    src/EditGeometry.cpp
    src/HatchBoundary.cpp
    src/Layout.cpp
    src/Names.hpp
    src/SelectionSet.cpp
)
add_library(OpenCAD2D::core_model ALIAS opencad2d_core_model)

target_include_directories(opencad2d_core_model
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(opencad2d_core_model
    PUBLIC
        OpenCAD2D::core_geometry
        OpenCAD2D::core_index
    PRIVATE
        opencad2d_warnings
        opencad2d_sanitizers
)
