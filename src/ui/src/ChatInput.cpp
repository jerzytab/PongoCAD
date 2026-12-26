#include "ChatInput.hpp"

#include "ChatPictures.hpp"

#include <QKeyEvent>
#include <QMimeData>
#include <QTextBlock>
#include <QTextLayout>

#include <algorithm>

namespace pongocad::ui {

namespace {

constexpr int kLeastLines = 2;
constexpr int kMostLines = 10;

} // namespace

ChatInput::ChatInput(QWidget* parent) : QPlainTextEdit{parent} {
    setTabChangesFocus(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(this, &QPlainTextEdit::textChanged, this, &ChatInput::fitHeight);
    fitHeight();
}

void ChatInput::fitHeight() {
    int lines = 0;
    for (auto block = document()->begin(); block.isValid() && lines < kMostLines; block = block.next()) {
        lines += std::max(1, block.layout()->lineCount());
    }
    const int shown = std::clamp(lines, kLeastLines, kMostLines);
    setVerticalScrollBarPolicy(lines >= kMostLines ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
    const int around = static_cast<int>(2.0 * document()->documentMargin()) + contentsMargins().top() + contentsMargins().bottom();
    setFixedHeight(shown * fontMetrics().lineSpacing() + around + 2);
}

void ChatInput::keyPressEvent(QKeyEvent* event) {
    const bool enter = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
    if (enter && !(event->modifiers() & Qt::ShiftModifier)) {
        emit sent();
        return;
    }
    if (event->key() == Qt::Key_Escape) {
        emit escaped();
        return;
    }
    QPlainTextEdit::keyPressEvent(event);
}

void ChatInput::resizeEvent(QResizeEvent* event) {
    QPlainTextEdit::resizeEvent(event);
    fitHeight(); // the lines are broken elsewhere now
}

namespace {

/// Office programs give a picture of the text along with it. Files have a text too: their addresses.
bool isPicture(const QMimeData& data) { return hasPictures(data) && (data.hasUrls() || !data.hasText()); }

} // namespace

bool ChatInput::canInsertFromMimeData(const QMimeData* source) const {
    return isPicture(*source) || QPlainTextEdit::canInsertFromMimeData(source);
}

void ChatInput::insertFromMimeData(const QMimeData* source) {
    if (isPicture(*source)) {
        emit picturesGiven(*source);
    } else if (source->hasText()) {
        insertPlainText(source->text());
    }
}

} // namespace pongocad::ui
