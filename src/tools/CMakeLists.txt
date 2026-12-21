add_library(opencad2d_tools STATIC
    src/CommandCatalog.cpp
    src/BuiltinTools.hpp
    src/DrawTools.cpp
    src/EntityProperties.cpp
    src/EditTools.cpp
    src/TextTools.cpp
    src/DimensionTools.cpp
    src/BlockTools.cpp
    src/SheetViewTool.cpp
    src/HatchTool.cpp
    src/ModifyTools.cpp
    src/Tool.cpp
    src/ToolInput.cpp
)
add_library(OpenCAD2D::tools ALIAS opencad2d_tools)

target_include_directories(opencad2d_tools
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(opencad2d_tools
    PUBLIC
        OpenCAD2D::core_geometry
        OpenCAD2D::core_model
        OpenCAD2D::core_commands
        OpenCAD2D::core_snap
    PRIVATE
        opencad2d_warnings
        opencad2d_sanitizers
)
