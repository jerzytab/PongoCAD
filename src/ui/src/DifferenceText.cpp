#include "DifferenceText.hpp"

#include "Translated.hpp"

#include <pongocad/ui/Theme.hpp>

#include <QTextBlock>
#include <QTextCursor>

#include <algorithm>

namespace pongocad::ui {

namespace {

constexpr int kAround = 2;       ///< lines that stay, before and after a change
constexpr int kMostLines = 5000; ///< the rest is for the editor

/// Seen through, so that they fit both themes.
QColor withAlpha(QColor color) {
    constexpr int kAlpha = 60;
    color.setAlpha(kAlpha);
    return color;
}

} // namespace

DifferenceText::DifferenceText(QWidget* parent) : QPlainTextEdit{parent} {
    setReadOnly(true);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setStyleSheet(Theme::css(QStringLiteral("QPlainTextEdit { font-family: 'Consolas', 'DejaVu Sans Mono', monospace; font-size: 12px; background-color: #1e1f22; color: #dfe1e5; }")));
}

void DifferenceText::fill(const QStringList& before, const QStringList& now, const std::vector<LineChange>& changes) {
    clear();
    QTextCursor cursor{document()};
    cursor.beginEditBlock();
    int written = 0;
    const auto write = [&](const QString& text, const QColor& back, const QColor& ink) {
        if (written > kMostLines) {
            return;
        }
        if (written > 0) {
            cursor.insertBlock();
        }
        ++written;
        QTextBlockFormat block;
        if (back.isValid()) {
            block.setBackground(back);
        }
        cursor.setBlockFormat(block);
        QTextCharFormat letters;
        letters.setForeground(ink);
        cursor.insertText(written > kMostLines ? QStringLiteral("…") : text, letters);
    };
    const QColor plain{CadPalette::kTextPrimary};
    int shown = 0; // lines of `now` written or passed by
    for (std::size_t i = 0; i < changes.size(); ++i) {
        const auto& change = changes[i];
        const int from = std::max(shown, change.now - kAround);
        if (i == 0 || from > shown) {
            write(tl("Line %1").arg(from + 1), {}, CadPalette::kTextMuted);
        }
        for (int line = from; line < change.now; ++line) {
            write(QStringLiteral("  ") + now[line], {}, plain);
        }
        for (int line = 0; line < change.removed; ++line) {
            write(QStringLiteral("- ") + before[change.before + line], withAlpha(CadPalette::kRed), plain);
        }
        for (int line = 0; line < change.added; ++line) {
            write(QStringLiteral("+ ") + now[change.now + line], withAlpha(CadPalette::kGreen), plain);
        }
        shown = change.now + change.added;
        const int end = std::min({static_cast<int>(now.size()), shown + kAround, i + 1 < changes.size() ? changes[i + 1].now : static_cast<int>(now.size())});
        for (; shown < end; ++shown) {
            write(QStringLiteral("  ") + now[shown], {}, plain);
        }
    }
    cursor.endEditBlock();
    moveCursor(QTextCursor::Start);
}

} // namespace pongocad::ui
