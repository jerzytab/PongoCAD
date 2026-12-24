// MainWindow: what the keys start, and where they are shown.

#include <microcad/ui/MainWindow.hpp>

#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/CommandLineDock.hpp>
#include <microcad/ui/CalculatorPanel.hpp>
#include <microcad/ui/ChatPanel.hpp>
#include <microcad/ui/LibraryPanel.hpp>
#include <microcad/ui/PropertiesPanel.hpp>
#include <microcad/ui/SettingsPage.hpp>

#include <QAction>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QShortcut>
#include <QStackedWidget>
#include <QToolBar>

#include <algorithm>
#include <array>
#include <tuple>
#include <utility>

#include "MainWindowShared.hpp"
#include "Translated.hpp"

namespace microcad::ui {

namespace {

const char* const kCommandProperty = "mcadCommand";

/// These work on the start page and in the settings too, like their menus.
bool worksEverywhere(const QString& action) {
    static constexpr std::array kNames{
        "NEW", "OPEN", "QSAVE", "SAVEAS", "CLOSE", "CLOSEALL", "PRINT", "EXPORTPDF", "PAGESETUP", "DWGPROPS",
        "QUIT", "ABOUT", "SCRIPT", "MARKETPLACE", "OPTIONS", "HELP", "go.nextDrawing", "go.previousDrawing"
    };
    return std::ranges::any_of(kNames, [&](const char* name) { return action == QLatin1String{name}; });
}

} // namespace

QString titleInMenu(const QAction& action, const QMenu& menu) {
    const QString title = plainTitle(action.text());
    return menu.title().isEmpty() ? title : plainTitle(menu.title()) + QStringLiteral(" › ") + title;
}

void MainWindow::setupShortcuts() {
    const auto on = [this](const char* action, std::function<void()> handler) {
        keyHandlers_.emplace(QString::fromLatin1(action), std::move(handler));
    };
    on("show.console", [this] {
        commandDock_->show();
        consoleTall_ = !consoleTall_;
        const int height = consoleTall_ ? 320 : 84;
        if (commandDock_->isFloating()) {
            commandDock_->resize(commandDock_->width(), height);
        } else {
            resizeDocks({commandDock_}, {height}, Qt::Vertical);
        }
    });
    on("show.coordinates", [this] {
        sbShowCoords_ = !sbShowCoords_;
        statusCoordsGroup_->setVisible(sbShowCoords_);
    });
    on("show.palettes", [this] { togglePalettes(); });
    on("go.nextLayout", [this] { switchToLayoutTab(activeLayoutTabIndex_ + 1); });
    on("go.previousLayout", [this] { switchToLayoutTab(activeLayoutTabIndex_ - 1); });
    on("tool.cancel", [this] {
        commandDock_->input()->clear();
        giveKeyboardToDrawing();
        QKeyEvent escape{QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier};
        canvasWidget_->handleDynamicKeyPress(&escape);
    });
    canvasWidget_->setCommandKeys([this](const QString& command) { return program_.shortcuts.text(command); });
    applyShortcuts();
}

void MainWindow::applyShortcuts() {
    qDeleteAll(std::exchange(shortcuts_, {}));
    for (const auto& [action, keys] : program_.shortcuts.all()) {
        for (const auto& one : keys) {
            auto* shortcut = new QShortcut{one, this};
            shortcut->setAutoRepeat(!keyHandlers_.contains(action)); // a mode would flicker
            connect(shortcut, &QShortcut::activated, this, [this, action] { runShortcut(action); });
            shortcuts_.append(shortcut);
        }
    }
    for (auto* action : findChildren<QAction*>()) {
        showKeys(action);
    }
    for (const auto& [action, show] : keyFollowers_) {
        show(program_.shortcuts.text(action));
    }
}

void MainWindow::runShortcut(const QString& action) {
    if (!worksEverywhere(action) && centralStack_->currentWidget() != drawingPageWidget_) {
        return;
    }
    if (const auto handler = keyHandlers_.find(action); handler != keyHandlers_.end()) {
        handler->second();
    } else if (isCommandUsable(action)) {
        recordCommand(action);
    }
}

void MainWindow::followKeys(const QString& action, std::function<void(const QString& keys)> show) {
    show(program_.shortcuts.text(action));
    keyFollowers_.emplace_back(action, std::move(show));
}

void MainWindow::showKeys(QAction* action) {
    const QString command = action->property(kCommandProperty).toString();
    if (command.isEmpty() || qobject_cast<QMenu*>(action->parent()) == nullptr || !isCommandAvailable(command)) {
        return;
    }
    // Only to be read there: a QShortcut does the work, and two would be ambiguous.
    action->setShortcutContext(Qt::WidgetShortcut);
    action->setShortcut(program_.shortcuts.of(command).value(0));
}

std::vector<KeyActionRow> MainWindow::keyActionRows() const {
    std::vector<KeyActionRow> rows;
    for (const auto& action : keyActions()) {
        rows.push_back({QString::fromLatin1(action.id), tl(action.title), {}});
    }
    const auto modes = static_cast<std::ptrdiff_t>(rows.size());

    std::map<QString, QString> titles;
    for (const auto* action : findChildren<QAction*>()) {
        if (const auto* menu = qobject_cast<QMenu*>(action->parent())) {
            titles.try_emplace(action->property(kCommandProperty).toString(), titleInMenu(*action, *menu));
        }
    }
    for (const auto& info : tools::standardCommands()) {
        const QString name = QString::fromLatin1(info.name.data(), static_cast<qsizetype>(info.name.size()));
        if (isCommandAvailable(name)) {
            const auto title = titles.find(name);
            rows.push_back({name, title != titles.end() ? title->second : shownCommand(info), shownCommand(info)});
        }
    }
    for (const auto& command : scripts_->commands()) {
        rows.push_back({command.name, command.title.isEmpty() ? command.name : command.title, command.name});
    }
    // Those that have keys first.
    std::ranges::stable_sort(rows.begin() + modes, rows.end(), [&](const KeyActionRow& a, const KeyActionRow& b) {
        const bool without = program_.shortcuts.of(a.action).isEmpty();
        const bool otherWithout = program_.shortcuts.of(b.action).isEmpty();
        return without != otherWithout ? otherWithout : a.title.localeAwareCompare(b.title) < 0;
    });
    return rows;
}

const QAction* MainWindow::menuActionOf(const QString& command) const {
    const auto actions = findChildren<QAction*>();
    const auto found = std::ranges::find_if(actions, [&](const QAction* action) {
        return action->property(kCommandProperty).toString() == command && qobject_cast<QMenu*>(action->parent()) != nullptr;
    });
    return found != actions.end() ? *found : nullptr;
}

void MainWindow::toggleCleanScreen() {
    cleanScreen_ = !cleanScreen_;
    if (!cleanScreen_) {
        for (auto* widget : std::exchange(hiddenByCleanScreen_, {})) {
            widget->show();
        }
        return;
    }
    QList<QWidget*> hidden{propertiesPanel_, libraryPanel_, calculatorPanel_, chatPanel_};
    for (auto* bar : findChildren<QToolBar*>(Qt::FindDirectChildrenOnly)) {
        hidden.append(bar);
    }
    hidden.removeIf([](const QWidget* widget) { return widget->isHidden(); });
    for (auto* widget : hidden) {
        widget->hide();
    }
    hiddenByCleanScreen_ = hidden;
}

void MainWindow::togglePalettes() {
    QList<QWidget*> shown{propertiesPanel_, libraryPanel_, calculatorPanel_, chatPanel_};
    shown.removeIf([](const QWidget* widget) { return widget->isHidden(); });
    if (shown.isEmpty()) {
        for (auto* widget : std::exchange(hiddenPalettes_, {})) {
            widget->show();
        }
        return;
    }
    for (auto* widget : shown) {
        widget->hide();
    }
    hiddenPalettes_ = shown;
}

} // namespace microcad::ui
