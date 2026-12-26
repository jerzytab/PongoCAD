#pragma once

#include <Qt>

class QDockWidget;

namespace pongocad::ui {

/// Puts the panel at a side of its main window, as a tab beside the one that
/// is already there: half of the height each would be too little.
void dockAsTab(QDockWidget& panel, Qt::DockWidgetArea area);

} // namespace pongocad::ui
