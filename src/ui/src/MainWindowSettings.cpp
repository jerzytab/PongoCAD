// MainWindow: the tab with the settings (OPTIONS) and what they change.

#include <microcad/ui/MainWindow.hpp>

#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/SettingsPage.hpp>

#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>

#include <chrono>
#include <utility>

#include "Translated.hpp"

namespace microcad::ui {

void MainWindow::setupSettings() {
    commandHandlers_.insert_or_assign("OPTIONS", [this] { openSettings(); });
    commandHandlers_.insert_or_assign("ORTHO", [this] {
        canvasWidget_->setOrthoEnabled(!canvasWidget_->isOrthoEnabled());
        appendHistory(canvasWidget_->isOrthoEnabled() ? tl("ORTHO Enabled") : tl("ORTHO Off"));
    });
}

void MainWindow::connectPreferences() {
    savedPreferences_ = CanvasPreferences::load();
    canvasWidget_->setPreferences(savedPreferences_);
    connect(canvasWidget_, &CanvasWidget::preferencesChanged, this, [this] {
        const auto now = canvasWidget_->preferences();
        now.save(std::exchange(savedPreferences_, now));
        showPreferences();
    });
}

void MainWindow::showPreferences() {
    for (const auto& toggle : statusToggles_) {
        toggle.button->setChecked(toggle.isOn(savedPreferences_)); // the same as in the canvas: ends here
    }
    if (settingsPage_ != nullptr) {
        settingsPage_->setValues(savedPreferences_, program_);
    }
}

void MainWindow::addStatusToggle(QToolButton* button, Qt::Key key, std::function<bool(const CanvasPreferences&)> isOn) {
    button->setChecked(isOn(savedPreferences_));
    statusToggles_.push_back({button, std::move(isOn)});
    if (key == Qt::Key_unknown) {
        return;
    }
    connect(new QShortcut{QKeySequence{key}, this}, &QShortcut::activated, this, [this, button] {
        if (centralStack_->currentWidget() == drawingPageWidget_) {
            button->toggle();
        }
    });
}

void MainWindow::openSettings() {
    canvasWidget_->cancelActiveTool();
    if (settingsPage_ == nullptr) {
        settingsPage_ = new SettingsPage{centralStack_};
        centralStack_->addWidget(settingsPage_);
        connect(settingsPage_, &SettingsPage::preferencesEdited, canvasWidget_, &CanvasWidget::setPreferences);
        connect(settingsPage_, &SettingsPage::programEdited, this, &MainWindow::applyProgramSettings);
        settingsPage_->setValues(savedPreferences_, program_);
    }
    settingsOpen_ = true;
    switchToSettingsTab();
}

void MainWindow::switchToSettingsTab() {
    canvasWidget_->finishTextEditing();
    centralStack_->setCurrentWidget(settingsPage_);
    showDrawingControls(false);
    updateDocumentTitle();
}

bool MainWindow::isSettingsShown() const {
    return settingsPage_ != nullptr && centralStack_->currentWidget() == settingsPage_;
}

void MainWindow::closeSettings() {
    settingsOpen_ = false;
    if (!isSettingsShown()) {
        refreshDrawingTabs();
    } else if (activeDocTabIndex_ >= 0) {
        switchToDrawingTab(activeDocTabIndex_);
    } else {
        switchToStartTab();
    }
}

void MainWindow::applyProgramSettings(const ProgramSettings& program) {
    if (program_ == program) {
        return;
    }
    program_ = program;
    program_.save();
    startAutosave();
    showPreferences();
}

void MainWindow::startAutosave() {
    if (program_.autosaveMinutes > 0) {
        autosaveTimer_->start(std::chrono::minutes{program_.autosaveMinutes});
    } else {
        autosaveTimer_->stop();
    }
}

} // namespace microcad::ui
