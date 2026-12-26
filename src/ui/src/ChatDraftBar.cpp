#include "ChatDraftBar.hpp"

#include "Translated.hpp"

#include <pongocad/ui/ChatTools.hpp>
#include <pongocad/ui/Theme.hpp>

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace pongocad::ui {

ChatDraftBar::ChatDraftBar(ChatTools& tools, QWidget* parent) : QFrame{parent}, tools_{tools} {
    setObjectName(QStringLiteral("chatDraft"));
    setStyleSheet(Theme::css(QStringLiteral("#chatDraft { background-color: #25324d; border-radius: 8px; }")));
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(10, 8, 10, 8);
    text_ = new QLabel{this};
    text_->setObjectName(QStringLiteral("chatDraftText"));
    text_->setTextFormat(Qt::PlainText);
    text_->setWordWrap(true);
    layout->addWidget(text_);
    auto* row = new QHBoxLayout;
    const auto add = [&](const char* name, const QString& title, void (ChatTools::*act)()) {
        auto* button = new QPushButton{title, this};
        button->setObjectName(QString::fromLatin1(name));
        button->setFocusPolicy(Qt::NoFocus);
        connect(button, &QPushButton::clicked, &tools_, act);
        row->addWidget(button);
        return button;
    };
    apply_ = add("chatDraftApply", tl("Apply"), &ChatTools::apply);
    apply_->setStyleSheet(Theme::css(QStringLiteral("QPushButton:enabled { background-color: #3574f0; border-color: #3574f0; color: white; }")));
    apply_->setToolTip(tl("Puts the changes into the drawing. One undo takes them all back."));
    discard_ = add("chatDraftDiscard", tl("Discard"), &ChatTools::discard);
    row->addStretch();
    add("chatDraftShow", tl("Find"), &ChatTools::show)->setToolTip(tl("Moves the view to what is to be drawn"));
    layout->addLayout(row);
    hide();
}

void ChatDraftBar::showWaiting(bool answering) {
    const auto waiting = tools_.waiting();
    text_->setText(waiting);
    apply_->setEnabled(!answering && tools_.canApply());
    discard_->setEnabled(!answering);
    setVisible(!waiting.isEmpty());
}

} // namespace pongocad::ui
