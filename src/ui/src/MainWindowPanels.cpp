// The panels at the sides of the window: where they stand and how they are shown.

#include "DockPlace.hpp"

#include <microcad/ui/CalculatorPanel.hpp>
#include <microcad/ui/ChatPanel.hpp>
#include <microcad/ui/LibraryPanel.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/PropertiesPanel.hpp>

#include <algorithm>

namespace microcad::ui {

namespace {

constexpr int kPanelWidth = 360; ///< the names of all tabs fit; one for all, so that changing the tab does not move the drawing

} // namespace

void MainWindow::arrangePanels() {
    // Panels take the whole height, the command line only the width of the drawing.
    setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);
    for (QDockWidget* panel : std::initializer_list<QDockWidget*>{propertiesPanel_, libraryPanel_, calculatorPanel_, helpPanel_, chatPanel_}) {
        dockAsTab(*panel, dockWidgetArea(panel));
    }
}

void MainWindow::showPanel(QDockWidget& panel) {
    const auto area = dockWidgetArea(&panel);
    if (!panel.isFloating() && !sizedPanelAreas_.testFlag(area)) {
        sizedPanelAreas_.setFlag(area); // later the width is the user's
        panel.show();
        resizeDocks({&panel}, {kPanelWidth}, Qt::Horizontal);
    }
    panel.show();
    panel.raise();
}

bool MainWindow::isBehindTab(QDockWidget* panel) const {
    return isVisible() && !panel->isHidden() && !tabifiedDockWidgets(panel).isEmpty() && panel->visibleRegion().isEmpty();
}

} // namespace microcad::ui
