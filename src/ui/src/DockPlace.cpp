#include "DockPlace.hpp"

#include <QDockWidget>
#include <QMainWindow>

namespace microcad::ui {

void dockAsTab(QDockWidget& panel, Qt::DockWidgetArea area) {
    auto* window = qobject_cast<QMainWindow*>(panel.parentWidget());
    if (window == nullptr) {
        return;
    }
    const bool wasHidden = panel.isHidden();
    QDockWidget* beside = nullptr;
    for (auto* other : window->findChildren<QDockWidget*>(Qt::FindDirectChildrenOnly)) {
        // A hidden one may be shown later; one that is shown goes first.
        if (other != &panel && !other->isFloating() && window->dockWidgetArea(other) == area && (beside == nullptr || !other->isHidden())) {
            beside = other;
        }
    }
    panel.setFloating(false);
    if (beside != nullptr) {
        window->tabifyDockWidget(beside, &panel);
    } else {
        window->addDockWidget(area, &panel);
    }
    if (!wasHidden) {
        panel.show();
        panel.raise();
    }
}

} // namespace microcad::ui
