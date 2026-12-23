// AICHAT: the chat with a language model beside the drawing.

#include <microcad/ui/MainWindow.hpp>

#include "DockPlace.hpp"
#include "Translated.hpp"

#include <microcad/assistant/ClaudeClient.hpp>
#include <microcad/assistant/GeminiClient.hpp>
#include <microcad/assistant/OllamaClient.hpp>
#include <microcad/assistant/OpenAiClient.hpp>
#include <microcad/tools/CommandCatalog.hpp>
#include <microcad/ui/ChatPanel.hpp>
#include <microcad/ui/SettingsPage.hpp>

#include <QSettings>

#include <utility>

namespace microcad::ui {

namespace {

const QString kAreaKey = QStringLiteral("chat/area");
constexpr int kUsualWidth = 380;

/// The names of the commands are given, or the model would make them up.
QString chatInstructions() {
    QStringList commands;
    for (const auto& command : tools::standardCommands()) {
        if (command.suggested) {
            commands.append(shownCommand(command));
        }
    }
    const bool polish = core::text::language() == core::text::Language::Polish;
    return QStringLiteral(
               "You are the assistant of MicroCAD, a 2D CAD program for Windows whose commands work much like those of AutoCAD. "
               "The user is drawing and asks you in a narrow panel beside the drawing, so keep answers short and to the point.\n\n"
               "You cannot see the drawing or change it, and you have no access to files. "
               "When asked to draw something, say so and describe how to draw it with the commands of the program.\n\n"
               "The program is in %1. Its commands, as they are typed, with their short names: %2. "
               "Mention only these commands; when you are not sure how one of them works in MicroCAD, say that you are not sure. "
               "MicroCAD is not AutoCAD and lacks many of its functions.\n\n"
               "Answer in the language of the question. Do not use LaTeX: write formulas as plain text."
    ).arg(polish ? QStringLiteral("Polish") : QStringLiteral("English"), commands.join(QStringLiteral(", ")));
}

} // namespace

void MainWindow::setupChat() {
    std::vector<std::shared_ptr<assistant::ChatProvider>> providers{
        std::make_shared<assistant::ClaudeClient>(), std::make_shared<assistant::GeminiClient>(), std::make_shared<assistant::OpenAiClient>(),
        std::make_shared<assistant::OllamaClient>()
    };
    chatServices_ = std::make_unique<ChatServices>(
        std::move(providers), assistant::systemKeyStore(), assistant::ChatHistory{assistant::ChatHistory::usualFolder()}
    );
    chatPanel_ = new ChatPanel{*chatServices_, &chatInstructions, this};
    const bool left = QSettings{}.value(kAreaKey).toInt() == Qt::LeftDockWidgetArea;
    addDockWidget(left ? Qt::LeftDockWidgetArea : Qt::RightDockWidgetArea, chatPanel_);
    chatPanel_->hide();
    chatPanel_->setChoice(program_.chatChoice);
    chatPanel_->setOn(program_.chat);
    connect(chatPanel_, &QDockWidget::dockLocationChanged, this, [](Qt::DockWidgetArea area) {
        if (area != Qt::NoDockWidgetArea) {
            QSettings{}.setValue(kAreaKey, static_cast<int>(area));
        }
    });
    connect(chatPanel_, &ChatPanel::choiceMade, this, [this](const assistant::ChatChoice& choice) {
        auto program = program_;
        program.chatChoice = choice;
        applyProgramSettings(program);
    });
    connect(chatPanel_, &ChatPanel::settingsRequested, this, [this] {
        openSettings();
        settingsPage_->showChat();
    });
    connect(chatPanel_, &ChatPanel::leftWithEscape, this, [this] {
        activateWindow();
        giveKeyboardToDrawing();
    });
}

void MainWindow::toggleChat() {
    if (!chatPanel_->isHidden() && !isBehindTab(chatPanel_)) {
        chatPanel_->hide();
        giveKeyboardToDrawing();
        return;
    }
    const bool first = !std::exchange(chatWasShown_, true);
    if (first) {
        dockAsTab(*chatPanel_, dockWidgetArea(chatPanel_)); // now it is known what else is there
    }
    chatPanel_->show();
    if (first) {
        resizeDocks({chatPanel_}, {kUsualWidth}, Qt::Horizontal);
    }
    chatPanel_->raise();
    chatPanel_->focusInput();
}

} // namespace microcad::ui
