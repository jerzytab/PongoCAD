#include "SuggestionBar.hpp"

#include "CanvasOverlay.hpp"
#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <pongocad/tools/CommandCatalog.hpp>
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/Theme.hpp>

#include <QContextMenuEvent>
#include <QHBoxLayout>
#include <QMenu>
#include <QToolButton>

#include <algorithm>

namespace pongocad::ui {

SuggestionBar::SuggestionBar(QWidget* canvas) : QFrame{canvas} {
    setObjectName(QStringLiteral("suggestionBar"));
    setStyleSheet(Theme::css(QStringLiteral("#suggestionBar { background: %1; border: 1px solid %2; border-radius: 6px; }")
                      .arg(CadPalette::kWindowBg.name(), CadPalette::kGray5.name())));
    setCursor(Qt::ArrowCursor); // the canvas hides it
    setFocusPolicy(Qt::NoFocus);
    row_ = new QHBoxLayout{this};
    row_->setContentsMargins(3, 3, 3, 3);
    row_->setSpacing(1);
    hide();
}

void SuggestionBar::setCommands(const std::vector<std::string_view>& commands) {
    if (commands == commands_) {
        return;
    }
    commands_ = commands;
    while (auto* item = row_->takeAt(0)) {
        item->widget()->hide();
        item->widget()->deleteLater(); // its click may have led here
        delete item;
    }
    for (const auto name : commands_) {
        const auto* info = tools::findCommand(tools::standardCommands(), name);
        if (info == nullptr) {
            continue;
        }
        const auto command = QString::fromLatin1(name.data(), static_cast<qsizetype>(name.size()));
        auto* button = new QToolButton{this};
        button->setObjectName(QStringLiteral("suggest") + command);
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setIconSize({18, 18});
        button->setIcon(CadIcons::icon(commandIcon(name), 18));
        button->setToolTip(QStringLiteral("%1 (%2)").arg(QString::fromStdString(tools::shownTitle(*info)), shownCommand(*info)));
        connect(button, &QToolButton::clicked, this, [this, command] { emit chosen(command); });
        row_->addWidget(button);
    }
    adjustSize();
}

void SuggestionBar::showBy(const QRect& objects) {
    constexpr int kGap = 18; // grips stay free
    const auto room = parentWidget()->size() - size();
    const int above = objects.top() - kGap - height();
    const int y = above >= 0 ? above : objects.bottom() + kGap;
    move(
        std::clamp(objects.center().x() - width() / 2, 0, std::max(room.width(), 0)),
        std::clamp(y, 0, std::max(room.height(), 0))
    );
    show();
    raise();
}

bool SuggestionBar::event(QEvent* event) {
    const bool done = QFrame::event(event);
    return keepFromCanvas(*event) || done;
}

void SuggestionBar::contextMenuEvent(QContextMenuEvent* event) {
    QMenu menu{this};
    menu.addAction(tl("Do Not Show Suggested Commands"), this, &SuggestionBar::unwanted);
    menu.exec(event->globalPos());
}

} // namespace pongocad::ui
