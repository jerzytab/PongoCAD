// MainWindow: the tab with the settings (OPTIONS) and what they change.

#include <pongocad/ui/MainWindow.hpp>

#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/ChatPanel.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/SettingsPage.hpp>

#include <QStackedWidget>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>

#include <chrono>
#include <utility>

#include "Translated.hpp"

namespace pongocad::ui {

void MainWindow::setupSettings() {
    commandHandlers_.insert_or_assign("OPTIONS", [this] { openSettings(); });
    commandHandlers_.insert_or_assign("SHORTCUTS", [this] { openShortcuts(); });
    commandHandlers_.insert_or_assign("HELP", [this] { toggleHelp(); }); // before the toolbars, which grey out the rest
    commandHandlers_.insert_or_assign("SEARCH", [this] { openSearch(); });
    commandHandlers_.insert_or_assign("CLEANSCREENON", [this] { toggleCleanScreen(); });
    commandHandlers_.insert_or_assign("COMMANDLINE", [this] { commandDock_->setVisible(commandDock_->isHidden()); });
    commandHandlers_.insert_or_assign("OSNAP", [this] { openObjectSnap(); });
    commandHandlers_.insert_or_assign("-OSNAP", [this] { canvasWidget_->startDrawTool(ActiveDrawTool::ObjectSnap); });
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
        if (sideCanvas_ != nullptr) {
            sideCanvas_->setPreferences(now);
        }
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

void MainWindow::addStatusToggle(
    QToolButton* button, const QString& action, const QString& title, std::function<bool(const CanvasPreferences&)> isOn
) {
    button->setChecked(isOn(savedPreferences_));
    statusToggles_.push_back({button, std::move(isOn)});
    keyHandlers_.emplace(action, [button] { button->toggle(); });
    followKeys(action, [button, title, tip = button->toolTip()](const QString& keys) {
        button->setToolTip(QString{tip}.replace(title + QStringLiteral("</div>"), withKeys(title, keys).toHtmlEscaped() + QStringLiteral("</div>")));
    });
}

SettingsPage& MainWindow::settingsPage() {
    if (settingsPage_ == nullptr) {
        settingsPage_ = new SettingsPage{*chatServices_, centralStack_};
        centralStack_->addWidget(settingsPage_);
        connect(settingsPage_, &SettingsPage::preferencesEdited, canvasWidget_, &CanvasWidget::setPreferences);
        connect(settingsPage_, &SettingsPage::programEdited, this, &MainWindow::applyProgramSettings);
        connect(settingsPage_, &SettingsPage::chatKeyChanged, chatPanel_, &ChatPanel::refresh);
        connect(settingsPage_, &SettingsPage::forgetChatsRequested, chatPanel_, &ChatPanel::forgetAllChats);
        settingsPage_->setValues(savedPreferences_, program_);
    }
    return *settingsPage_;
}

void MainWindow::openSettings() {
    canvasWidget_->cancelActiveTool();
    settingsPage().setKeyActions(keyActionRows());
    settingsOpen_ = true;
    switchToSettingsTab();
}

void MainWindow::openShortcuts() {
    openSettings();
    settingsPage_->showShortcuts();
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
    const bool keysChanged = program_.shortcuts != program.shortcuts;
    program_ = program;
    program_.save();
    if (keysChanged) {
        applyShortcuts();
    }
    chatPanel_->setChoice(program_.chatChoice);
    chatPanel_->setOn(program_.chat);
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

} // namespace pongocad::ui
