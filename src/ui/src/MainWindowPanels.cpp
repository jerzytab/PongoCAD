// Where toolbars and panels stand, and how that is remembered.

#include "DockPlace.hpp"

#include <pongocad/ui/CalculatorPanel.hpp>
#include <pongocad/ui/ChatPanel.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/MapPanel.hpp>
#include <pongocad/ui/HistoryPanel.hpp>
#include <pongocad/ui/LibraryPanel.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/PropertiesPanel.hpp>
#include <pongocad/ui/ScriptEditorPage.hpp>

#include <QScreen>
#include <QSettings>
#include <QToolBar>

#include <utility>

namespace pongocad::ui {

namespace {

constexpr int kPanelWidth = 360; ///< the names of all tabs fit; one for all, so that changing the tab does not move the drawing

/// To be raised when toolbars or panels are added: an older arrangement would put them anywhere.
constexpr int kArrangementVersion = 4;

const QString kGeometryKey = QStringLiteral("window/geometry");
const QString kArrangementKey = QStringLiteral("window/arrangement");
const QString kSizedKey = QStringLiteral("window/sizedPanelAreas");

} // namespace

void MainWindow::arrangePanels() {
    // Panels take the whole height, the command line only the width of the drawing.
    setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);
    for (QDockWidget* panel : std::initializer_list<QDockWidget*>{propertiesPanel_, libraryPanel_, calculatorPanel_, helpPanel_, chatPanel_, commitPanel_, mapPanel_}) {
        dockAsTab(*panel, dockWidgetArea(panel));
    }
}

void MainWindow::showPanel(QDockWidget& panel) {
    const auto area = dockWidgetArea(&panel);
    if (area == Qt::BottomDockWidgetArea && !panel.isFloating()) {
        const bool hidden = panel.isHidden();
        const int commandHeight = commandDock_->height();
        if (hidden && isScriptShown() && scriptEditor_->bottom() != ScriptEditorPage::Bottom::None) { // there is one place
            historyHeight_ = scriptEditor_->bottomHeight();
            scriptEditor_->showBottom(ScriptEditorPage::Bottom::None);
        }
        panel.show();
        panel.raise();
        if (hidden) {
            resizeDocks({&panel}, {historyHeight_}, Qt::Vertical);
            keepCommandHeight(commandHeight);
        }
        return;
    }
    if (&panel == commitPanel_ && commitWithScripts_ && panel.isHidden() && !panel.isFloating()) {
        panel.show();
        resizeDocks({&panel}, {scriptCommitWidth_}, Qt::Horizontal);
        return;
    }
    if (!panel.isFloating() && !sizedPanelAreas_.testFlag(area)) {
        sizedPanelAreas_.setFlag(area); // later the width is the user's
        panel.show();
        resizeDocks({&panel}, {kPanelWidth}, Qt::Horizontal);
    }
    panel.show();
    panel.raise();
}

void MainWindow::keepCommandHeight(int height) {
    if (!commandDock_->isHidden() && !commandDock_->isFloating() && dockWidgetArea(commandDock_) == Qt::BottomDockWidgetArea) {
        resizeDocks({commandDock_}, {height}, Qt::Vertical);
    }
}

void MainWindow::showParts() {
    const auto wanted = isScriptShown() || isDifferenceShown() || isMergeShown() ? Parts::Script : !drawingShown_ ? Parts::NoDrawing : cleanScreen_ ? Parts::CleanScreen : Parts::All;
    if (wanted == parts_) {
        if (wanted == Parts::Script) {
            arrangeScriptPanels();
        }
        return;
    }
    if (commitWithScripts_) {
        rememberScriptCommit();
    }
    if (parts_ == Parts::Script || parts_ == Parts::All) {
        gitPanels_ = {!commitPanel_->isHidden(), !historyPanel_->isHidden()};
    }
    if (std::exchange(parts_, wanted) == Parts::All) {
        arrangement_ = saveState(kArrangementVersion);
        commitArea_ = dockWidgetArea(commitPanel_);
        if (defaultArrangement_.isEmpty()) {
            defaultArrangement_ = arrangement_; // the first time nobody has moved anything yet
        }
    } else {
        removeScriptBars();
        commitWithScripts_ = false;
        arrangeParts(arrangement_);
    }
    const auto showGitPanels = [this] {
        for (const auto& [panel, shown] : {std::pair<QDockWidget*, bool>{commitPanel_, gitPanels_ && gitPanels_->first}, {historyPanel_, gitPanels_ && gitPanels_->second}}) {
            if (shown == !panel->isHidden()) {
                continue;
            }
            if (shown) {
                showPanel(*panel);
            } else {
                panel->hide();
            }
        }
    };
    if (wanted == Parts::All) {
        if (gitPanels_) {
            showGitPanels();
        }
        return;
    }
    for (auto* bar : findChildren<QToolBar*>(Qt::FindDirectChildrenOnly)) {
        bar->hide();
    }
    for (QDockWidget* panel : std::initializer_list<QDockWidget*>{propertiesPanel_, libraryPanel_, calculatorPanel_, chatPanel_, historyPanel_, commitPanel_, mapPanel_}) {
        panel->hide();
    }
    if (wanted != Parts::CleanScreen) {
        commandDock_->hide();
    }
    if (wanted == Parts::Script) {
        arrangeScriptPanels();
        showGitPanels();
        arrangeScriptPanels(); // HISTORY may have come under the script
    }
}

void MainWindow::arrangeParts(const QByteArray& arrangement) {
    const bool helpShown = !helpPanel_->isHidden(); // the only one that is used without a drawing too
    if (!restoreState(arrangement, kArrangementVersion)) {
        restoreState(defaultArrangement_, kArrangementVersion);
    }
    helpPanel_->setVisible(helpShown);
    if (!libraryPanel_->isHidden()) {
        loadLibrary();
    }
}

void MainWindow::saveArrangement() const {
    QSettings settings;
    settings.setValue(kGeometryKey, saveGeometry());
    settings.setValue(kArrangementKey, parts_ == Parts::All ? saveState(kArrangementVersion) : arrangement_);
    settings.setValue(kSizedKey, sizedPanelAreas_.toInt());
}

void MainWindow::restoreArrangement() {
    const QSettings settings;
    if (!restoreGeometry(settings.value(kGeometryKey).toByteArray())) {
        constexpr int kTitleBar = 40;
        const auto room = screen()->availableSize();
        if (room.width() < width() || room.height() < height() + kTitleBar) {
            setWindowState(windowState() | Qt::WindowMaximized); // the console would be below a small screen
        }
    }
    if (const auto saved = settings.value(kArrangementKey).toByteArray(); !saved.isEmpty()) {
        arrangement_ = saved; // used with the first drawing: the start page has no toolbars
        gitPanels_.reset();
        sizedPanelAreas_ = Qt::DockWidgetAreas::fromInt(settings.value(kSizedKey).toUInt());
    }
}

void MainWindow::restoreDefaultArrangement() {
    sizedPanelAreas_ = {};
    gitPanels_.reset();
    if (parts_ == Parts::All) {
        arrangeParts(defaultArrangement_);
    } else {
        arrangement_ = defaultArrangement_;
    }
}

bool MainWindow::isBehindTab(QDockWidget* panel) const {
    return isVisible() && !panel->isHidden() && !tabifiedDockWidgets(panel).isEmpty() && panel->visibleRegion().isEmpty();
}

} // namespace pongocad::ui
