add_library(opencad2d_ui STATIC
    include/opencad2d/ui/CadIcons.hpp
    include/opencad2d/ui/CanvasWidget.hpp
    include/opencad2d/ui/CommandLineDock.hpp
    include/opencad2d/ui/MainWindow.hpp
    include/opencad2d/ui/Theme.hpp
    include/opencad2d/ui/Viewport.hpp
    src/CadIcons.cpp
    src/CanvasWidget.cpp
    src/CanvasWidgetOverlays.cpp
    src/CanvasWidgetPaint.cpp
    src/CommandLineDock.cpp
    src/MainWindow.cpp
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
    PRIVATE
        opencad2d_warnings
        opencad2d_sanitizers
)
