add_library(microcad_ui STATIC
    include/microcad/ui/AboutDialog.hpp
    include/microcad/ui/CadIcons.hpp
    include/microcad/ui/CanvasWidget.hpp
    include/microcad/ui/CommandLineDock.hpp
    include/microcad/ui/CommandPrompt.hpp
    include/microcad/ui/DocumentFile.hpp
    include/microcad/ui/LayerCombo.hpp
    include/microcad/ui/CalculatorPanel.hpp
    include/microcad/ui/ChatPanel.hpp
    include/microcad/ui/LibraryPanel.hpp
    include/microcad/ui/MakePackageDialog.hpp
    include/microcad/ui/MarketClient.hpp
    include/microcad/ui/MarketplaceDialog.hpp
    include/microcad/ui/LayerManagerDialog.hpp
    include/microcad/ui/LayerStateDialog.hpp
    include/microcad/ui/LayerWalkDialog.hpp
    include/microcad/ui/DimensionStyleDialog.hpp
    include/microcad/ui/TextEditor.hpp
    include/microcad/ui/TextStyleDialog.hpp
    include/microcad/ui/EntityPainter.hpp
    include/microcad/ui/GlyphPainter.hpp
    include/microcad/ui/PageSetupDialog.hpp
    include/microcad/ui/Plot.hpp
    include/microcad/ui/PlotDialog.hpp
    include/microcad/ui/CanvasColors.hpp
    include/microcad/ui/GradientDialog.hpp
    include/microcad/ui/ObjectScaleDialog.hpp
    include/microcad/ui/ProjectDialog.hpp
    include/microcad/ui/HatchDialog.hpp
    include/microcad/ui/InsertBlockDialog.hpp
    include/microcad/ui/TableDialog.hpp
    include/microcad/ui/TableStyleDialog.hpp
    include/microcad/ui/StyleTableEdit.hpp
    include/microcad/ui/BlockChoiceDialog.hpp
    include/microcad/ui/BlockLooksDialog.hpp
    include/microcad/ui/BlockParametersDialog.hpp
    include/microcad/ui/BlockManagerDialog.hpp
    include/microcad/ui/ReferencesDialog.hpp
    include/microcad/ui/MakeBlockDialog.hpp
    include/microcad/ui/LinetypeDialog.hpp
    include/microcad/ui/UnitsDialog.hpp
    include/microcad/ui/PropertiesPanel.hpp
    include/microcad/ui/QuickSelectDialog.hpp
    include/microcad/ui/MainWindow.hpp
    include/microcad/ui/Theme.hpp
    include/microcad/ui/Viewport.hpp
    src/AboutDialog.cpp
    src/CadIcons.cpp
    src/CanvasWidget.cpp
    src/CanvasWidgetOverlays.cpp
    src/CanvasWidgetPaint.cpp
    src/CanvasWidgetTies.cpp
    src/Clipboard.cpp
    src/CommandLineDock.cpp
    src/CommandPrompt.cpp
    src/DocumentFile.cpp
    src/LayerCombo.cpp
    src/LayerIcons.cpp
    src/CalculatorPanel.cpp
    src/ChatInput.hpp
    src/ChatInput.cpp
    src/ChatMessageView.hpp
    src/ChatMessageView.cpp
    src/ChatPage.hpp
    src/ChatPage.cpp
    src/ChatPanel.cpp
    src/DockPlace.hpp
    src/DockPlace.cpp
    src/LibraryPanel.cpp
    src/MakePackageDialog.cpp
    src/MarketClient.cpp
    src/MarketplaceDialog.cpp
    src/LayerIcons.hpp
    src/LayerManagerDialog.cpp
    src/LayerStateDialog.cpp
    src/LayerWalkDialog.cpp
    src/DimensionStyleDialog.cpp
    src/TextStyleDialog.cpp
    src/EntityPainter.cpp
    src/GlyphPainter.cpp
    src/PageSetupDialog.cpp
    src/Plot.cpp
    src/PlotDialog.cpp
    src/CanvasColors.cpp
    include/microcad/ui/CanvasPreferences.hpp
    src/CanvasPreferences.cpp
    include/microcad/ui/ProgramSettings.hpp
    src/ProgramSettings.cpp
    include/microcad/ui/Shortcuts.hpp
    src/Shortcuts.cpp
    src/ShortcutsPage.hpp
    src/ShortcutsPage.cpp
    include/microcad/ui/SettingsPage.hpp
    src/SettingsPage.cpp
    src/MainWindowSettings.cpp
    src/MainWindowShortcuts.cpp
    src/MainWindowPatterns.cpp
    src/PatternChooser.hpp
    src/PatternChooser.cpp
    src/ColorCombo.hpp
    src/ColorCombo.cpp
    src/Translated.hpp
    src/Translated.cpp
    src/GradientDialog.cpp
    src/MainWindowProject.cpp
    src/ProjectDialog.cpp
    src/HatchDialog.cpp
    src/InsertBlockDialog.cpp
    src/TableDialog.cpp
    src/TableStyleDialog.cpp
    src/FractionObject.hpp
    src/TextEditor.cpp
    src/TextFormatBar.cpp
    src/TextFormatBar.hpp
    src/StyleBar.cpp
    src/StyleBar.hpp
    src/BlockChoiceDialog.cpp
    src/BlockLooksDialog.cpp
    src/LooksButton.cpp
    src/BlockParametersDialog.cpp
    src/BlockManagerDialog.cpp
    src/MakeBlockDialog.cpp
    src/MainWindowBlocks.cpp
    src/MainWindowBlockLooks.cpp
    src/MainWindowCalculator.cpp
    src/MainWindowChat.cpp
    src/MainWindowReferences.cpp
    src/ReferencesDialog.cpp
    include/microcad/ui/ImageStore.hpp
    include/microcad/ui/AttachImageDialog.hpp
    src/AttachImageDialog.cpp
    src/ImageStore.cpp
    src/MainWindowImages.cpp
    src/WorldFile.cpp
    src/ReadPicture.cpp
    src/LayoutTabButton.hpp
    src/LayoutTabButton.cpp
    src/LinetypeDialog.cpp
    src/MeasurePainter.hpp
    src/MeasurePainter.cpp
    src/UnitsDialog.cpp
    src/LineStyleWidgets.cpp
    src/LineStyleWidgets.hpp
    src/PropertiesPanel.cpp
    src/QuickSelectDialog.cpp
    src/MainWindow.cpp
    src/MainWindowDrawings.cpp
    src/MainWindowFile.cpp
    src/MainWindowAnnotations.cpp
    src/MainWindowLayouts.cpp
    src/ObjectScaleDialog.cpp
    src/MainWindowLibrary.cpp
    src/MainWindowMenus.cpp
    src/MainWindowShared.hpp
    src/MainWindowScripts.cpp
    src/MainWindowStartPage.cpp
    src/MainWindowStatusBar.cpp
    src/MainWindowToolbars.cpp
    src/Theme.cpp
    src/Viewport.cpp
)
add_library(MicroCAD::ui ALIAS microcad_ui)

set_target_properties(microcad_ui PROPERTIES
    AUTOMOC ON
)

target_include_directories(microcad_ui
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(microcad_ui
    PUBLIC
        MicroCAD::core_geometry
        MicroCAD::core_model
        MicroCAD::core_commands
        MicroCAD::core_snap
        MicroCAD::core_text
        MicroCAD::tools
        MicroCAD::io_native
        MicroCAD::io_dxf
        MicroCAD::io_package
        MicroCAD::io_patterns
        MicroCAD::assistant
        MicroCAD::automation
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::PrintSupport
        Qt6::Svg
    PRIVATE
        Qt6::Network
        microcad_warnings
        microcad_sanitizers
)

if(WIN32)
    target_link_libraries(microcad_ui PRIVATE windowscodecs ole32 uuid)
endif()

# Hand-drawn CAD icons (16 px grid, JetBrains New UI style), compiled in as
# Qt resources under :/icons/cad/. CadIcons falls back to painted icons for
# ids that have no SVG yet.
file(GLOB MICROCAD_CAD_ICON_FILES CONFIGURE_DEPENDS
    RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/icons/cad/*.svg"
)
qt_add_resources(microcad_ui "cad_icons"
    PREFIX "/"
    FILES ${MICROCAD_CAD_ICON_FILES}
)

# The logo of the program; the .ico of the executable has the same pictures.
qt_add_resources(microcad_ui "logo"
    PREFIX "/"
    FILES
        icons/logo/microcad_16.png
        icons/logo/microcad_24.png
        icons/logo/microcad_48.png
        icons/logo/microcad_256.png
)
