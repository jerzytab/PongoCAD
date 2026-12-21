add_library(opencad2d_ui STATIC
    include/opencad2d/ui/CadIcons.hpp
    include/opencad2d/ui/CanvasWidget.hpp
    include/opencad2d/ui/CommandLineDock.hpp
    include/opencad2d/ui/DocumentFile.hpp
    include/opencad2d/ui/LayerManagerDialog.hpp
    include/opencad2d/ui/DimensionStyleDialog.hpp
    include/opencad2d/ui/TextStyleDialog.hpp
    include/opencad2d/ui/EntityPainter.hpp
    include/opencad2d/ui/GlyphPainter.hpp
    include/opencad2d/ui/PageSetupDialog.hpp
    include/opencad2d/ui/Plot.hpp
    include/opencad2d/ui/PlotDialog.hpp
    include/opencad2d/ui/HatchDialog.hpp
    include/opencad2d/ui/InsertBlockDialog.hpp
    include/opencad2d/ui/LinetypeDialog.hpp
    include/opencad2d/ui/PropertiesPanel.hpp
    include/opencad2d/ui/QuickSelectDialog.hpp
    include/opencad2d/ui/MainWindow.hpp
    include/opencad2d/ui/Theme.hpp
    include/opencad2d/ui/Viewport.hpp
    src/CadIcons.cpp
    src/CanvasWidget.cpp
    src/CanvasWidgetOverlays.cpp
    src/CanvasWidgetPaint.cpp
    src/CommandLineDock.cpp
    src/DocumentFile.cpp
    src/LayerManagerDialog.cpp
    src/DimensionStyleDialog.cpp
    src/TextStyleDialog.cpp
    src/EntityPainter.cpp
    src/GlyphPainter.cpp
    src/PageSetupDialog.cpp
    src/Plot.cpp
    src/PlotDialog.cpp
    src/HatchDialog.cpp
    src/InsertBlockDialog.cpp
    src/LinetypeDialog.cpp
    src/LineStyleWidgets.cpp
    src/LineStyleWidgets.hpp
    src/PropertiesPanel.cpp
    src/QuickSelectDialog.cpp
    src/MainWindow.cpp
    src/MainWindowFile.cpp
    src/MainWindowLayouts.cpp
    src/MainWindowMenus.cpp
    src/MainWindowShared.hpp
    src/MainWindowStartPage.cpp
    src/MainWindowStatusBar.cpp
    src/MainWindowToolbars.cpp
    src/Theme.cpp
    src/Viewport.cpp
)
add_library(OpenCAD2D::ui ALIAS opencad2d_ui)

set_target_properties(opencad2d_ui PROPERTIES
    AUTOMOC ON
)

target_include_directories(opencad2d_ui
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(opencad2d_ui
    PUBLIC
        OpenCAD2D::core_geometry
        OpenCAD2D::core_model
        OpenCAD2D::core_commands
        OpenCAD2D::core_snap
        OpenCAD2D::tools
        OpenCAD2D::io_native
        OpenCAD2D::io_dxf
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::PrintSupport
        Qt6::Svg
    PRIVATE
        opencad2d_warnings
        opencad2d_sanitizers
)

# Hand-drawn CAD icons (16 px grid, JetBrains New UI style), compiled in as
# Qt resources under :/icons/cad/. CadIcons falls back to painted icons for
# ids that have no SVG yet.
file(GLOB OPENCAD2D_CAD_ICON_FILES CONFIGURE_DEPENDS
    RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/icons/cad/*.svg"
)
qt_add_resources(opencad2d_ui "cad_icons"
    PREFIX "/"
    FILES ${OPENCAD2D_CAD_ICON_FILES}
)
