// MainWindow: HELP, about the command the user is in.

#include <pongocad/ui/MainWindow.hpp>

#include "DockTitle.hpp"
#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/HelpView.hpp>
#include <pongocad/ui/SettingsPage.hpp>

#include <QAction>
#include <QDialog>
#include <QDockWidget>
#include <QMenu>
#include <QVBoxLayout>

#include <utility>

namespace pongocad::ui {

namespace {

constexpr QSize kUsualSize{420, 520}; ///< over a dialog

} // namespace

void MainWindow::setupHelp() {
    helpPanel_ = new QDockWidget{tl("Help"), this};
    helpPanel_->setObjectName(QStringLiteral("HelpPanel"));
    helpPanel_->setTitleBarWidget(new DockTitle{*helpPanel_});
    helpPanel_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    helpPanel_->setMinimumWidth(280);
    helpView_ = createHelpView(helpPanel_);
    helpPanel_->setWidget(helpView_);
    addDockWidget(Qt::RightDockWidgetArea, helpPanel_);
    helpPanel_->hide();
    connect(helpView_, &HelpView::leftWithEscape, this, [this] {
        activateWindow();
        giveKeyboardToDrawing();
    });
}

HelpView* MainWindow::createHelpView(QWidget* parent) {
    return new HelpView{
        {
            [this](const QString& command) {
                HelpView::Place out;
                out.keys = program_.shortcuts.text(command);
                if (const auto* action = menuActionOf(command)) {
                    out.menu = titleInMenu(*action, *qobject_cast<QMenu*>(action->parent()));
                    out.icon = action->icon();
                }
                return out;
            },
            [this] {
                std::vector<std::pair<QString, QString>> out;
                for (const auto& row : keyActionRows()) {
                    if (const QString keys = program_.shortcuts.text(row.action); !keys.isEmpty()) {
                        out.emplace_back(keys, row.title);
                    }
                }
                return out;
            }
        },
        parent
    };
}

QString MainWindow::commandForHelp() const {
    if (!startingCommand_.isEmpty()) {
        return startingCommand_;
    }
    if (!toolCommand_.isEmpty()) {
        return toolCommand_;
    }
    const auto typed = canvasWidget_->suggestedCommands();
    const auto* info = typed.isEmpty() ? nullptr : tools::findTypedCommand(tools::standardCommands(), typed.front().toStdString());
    return info != nullptr && info->name != "HELP" ? QString::fromLatin1(info->name.data(), static_cast<qsizetype>(info->name.size())) : QString{};
}

void MainWindow::showHelpPanel() {
    showPanel(*helpPanel_);
}

void MainWindow::toggleHelp() {
    const QString command = commandForHelp();
    const bool shown = !helpPanel_->isHidden() && !isBehindTab(helpPanel_);
    if (shown && (command.isEmpty() || helpView_->command() == command)) {
        helpPanel_->hide();
        giveKeyboardToDrawing();
        return;
    }
    if (command.isEmpty()) {
        helpView_->showContents();
    } else {
        helpView_->showCommand(command);
    }
    showHelpPanel();
    if (command.isEmpty()) {
        helpView_->focusSearch();
    } else {
        giveKeyboardToDrawing(); // the keys are for the running command
    }
}

void MainWindow::searchHelp(const QString& text) {
    helpView_->search(text);
    showHelpPanel();
    helpView_->focusSearch();
}

void MainWindow::toggleHelpOver(QWidget& dialog, QString command) {
    const QString name = QStringLiteral("HelpWindow");
    if (dialog.objectName() == name) {
        dialog.close();
        return;
    }
    if (auto* open = dialog.findChild<QDialog*>(name, Qt::FindDirectChildrenOnly)) {
        open->close();
        return;
    }
    auto* window = new QDialog{&dialog};
    window->setObjectName(name);
    window->setAttribute(Qt::WA_DeleteOnClose);
    window->setWindowTitle(tl("Help"));
    auto* layout = new QVBoxLayout{window};
    layout->setContentsMargins(0, 0, 0, 0);
    auto* view = createHelpView(window);
    layout->addWidget(view);
    connect(view, &HelpView::leftWithEscape, window, &QWidget::close);
    if (command.isEmpty()) {
        command = commandForHelp();
    }
    if (!command.isEmpty()) {
        view->showCommand(command);
    }
    window->resize(kUsualSize);
    window->show();
}

} // namespace pongocad::ui
