add_library(microcad_tools STATIC
    src/CommandCatalog.cpp
    src/BuiltinTools.hpp
    src/DrawOrderTool.cpp
    src/DrawTools.cpp
    src/EntityProperties.cpp
    src/EditTools.cpp
    src/TextTools.cpp
    src/DimensionTools.cpp
    src/LeaderTool.cpp
    src/TableTool.cpp
    src/BlockTools.cpp
    src/BoundaryTool.cpp
    src/ArrayTool.cpp
    src/ClipboardTools.cpp
    src/DivideTool.cpp
    src/InquiryTools.cpp
    src/PickDirectionTool.cpp
    src/QuickMeasureTool.cpp
    src/RegionTools.cpp
    src/ConstructionLineTool.cpp
    src/RevisionCloudTool.cpp
    src/StretchTools.cpp
    src/SheetViewTool.cpp
    src/HatchTool.cpp
    src/MeasureGeometryTool.cpp
    src/ModifyTools.cpp
    src/Tool.cpp
    src/ToolInput.cpp
)
add_library(MicroCAD::tools ALIAS microcad_tools)

target_include_directories(microcad_tools
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(microcad_tools
    PUBLIC
        MicroCAD::core_geometry
        MicroCAD::core_model
        MicroCAD::core_commands
        MicroCAD::core_snap
    PRIVATE
        microcad_warnings
        microcad_sanitizers
)
