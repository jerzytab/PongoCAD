#include "CodeEdit.hpp"

#include <pongocad/ui/Theme.hpp>

#include <QToolTip>
#include <QTimer>
#include <QHelpEvent>
#include <QFont>
#include <QKeyEvent>
#include <QPainter>
#include <QTextBlock>

#include <algorithm>
#include <chrono>
#include <utility>
#include <optional>

namespace pongocad::ui {

namespace {

constexpr int kAround = 8; ///< of the numbers
constexpr Shade kLineBack{0xff26282b};
constexpr Shade kErrorBack{0xff45322b};

std::optional<CodeEdit::Wish> wishOf(const QKeyEvent& event) {
    using Wish = CodeEdit::Wish;
    const auto modifiers = event.modifiers() & ~Qt::KeypadModifier;
    const bool shift = modifiers == (Qt::ControlModifier | Qt::ShiftModifier);
    if (modifiers == Qt::ControlModifier || shift) {
        switch (event.key()) {
            case Qt::Key_S: return shift ? Wish::SaveAs : Wish::Save;
            case Qt::Key_N: return shift ? std::nullopt : std::optional{Wish::New};
            case Qt::Key_O: return shift ? std::nullopt : std::optional{Wish::Open};
            case Qt::Key_W: return shift ? std::nullopt : std::optional{Wish::Close};
            case Qt::Key_F: return shift ? std::nullopt : std::optional{Wish::Find};
            default: return std::nullopt;
        }
    }
    if (event.key() == Qt::Key_F3) {
        return modifiers == Qt::ShiftModifier ? Wish::FindPrevious : Wish::FindNext;
    }
    if (modifiers != Qt::NoModifier) {
        return std::nullopt;
    }
    return event.key() == Qt::Key_F5 ? std::optional{Wish::Run} : event.key() == Qt::Key_Escape ? std::optional{Wish::Leave} : std::nullopt;
}

bool isCommentKey(const QKeyEvent& event) { return event.key() == Qt::Key_Slash && (event.modifiers() & ~Qt::KeypadModifier) == Qt::ControlModifier; }

} // namespace

CodeEdit::CodeEdit(CodeLanguage language, QWidget* parent)
    : QPlainTextEdit{parent}, colors_{new CodeColors{document(), language}}, numbers_{new QWidget{this}} {
    setObjectName(QStringLiteral("codeEdit"));
    setFrameShape(QFrame::NoFrame);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setStyleSheet(Theme::css(QStringLiteral("QPlainTextEdit { font-family: 'Consolas', 'DejaVu Sans Mono', monospace; font-size: 13px; border: none; padding: 0px; background-color: #1e1f22; color: #dfe1e5; }")));
    numbers_->installEventFilter(this);
    connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeEdit::fitMargin);
    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect& area, int scrolled) {
        if (scrolled != 0) {
            numbers_->scroll(0, scrolled);
        } else {
            numbers_->update(0, area.y(), numbers_->width(), area.height());
        }
    });
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &CodeEdit::markLines);
    connect(document(), &QTextDocument::contentsChange, this, [this](int, int removed, int added) {
        if (errorLine_ > 0 && (removed != added)) { // colouring tells of changes too, which change nothing
            errorLine_ = 0;
            markLines();
        }
    });
    wait_ = new QTimer{this};
    wait_->setSingleShot(true);
    wait_->setInterval(std::chrono::milliseconds{200});
    connect(wait_, &QTimer::timeout, this, &CodeEdit::findChanges);
    connect(this, &QPlainTextEdit::textChanged, this, [this] {
        if (committed_) {
            wait_->start();
        }
    });
    fitMargin();
    markLines();
}

void CodeEdit::compareWith(std::optional<QStringList> committed) {
    committed_ = std::move(committed);
    findChanges();
}

void CodeEdit::findChanges() {
    changes_ = committed_ ? differentLines(*committed_, linesOf(toPlainText())) : std::vector<LineChange>{};
    numbers_->update();
    emit changesFound();
}

void CodeEdit::fitMargin() {
    const auto digits = std::max<qsizetype>(3, QString::number(blockCount()).size());
    const int width = fontMetrics().horizontalAdvance(QString{digits, QLatin1Char{'0'}}) + 2 * kAround;
    setViewportMargins(width, 0, 0, 0);
    const auto inside = contentsRect();
    numbers_->setGeometry(inside.left(), inside.top(), width, inside.height());
    setTabStopDistance(4.0 * fontMetrics().horizontalAdvance(QLatin1Char{' '}));
}

void CodeEdit::resizeEvent(QResizeEvent* event) {
    QPlainTextEdit::resizeEvent(event);
    fitMargin();
}
void CodeEdit::changeEvent(QEvent* event) {
    QPlainTextEdit::changeEvent(event);
    if (event->type() == QEvent::FontChange && numbers_ != nullptr) {
        fitMargin();
    }
}

bool CodeEdit::eventFilter(QObject* watched, QEvent* event) {
    if (watched == numbers_ && event->type() == QEvent::Paint) {
        paintNumbers();
        return true;
    }
    if (watched == numbers_ && event->type() == QEvent::ToolTip) {
        const auto* help = static_cast<QHelpEvent*>(event);
        const auto before = textBefore(help->pos().y());
        if (before.isEmpty()) {
            QToolTip::hideText();
        } else {
            QToolTip::showText(help->globalPos(), QStringLiteral("<pre>%1</pre>").arg(before.toHtmlEscaped()), numbers_);
        }
        return true;
    }
    return QPlainTextEdit::eventFilter(watched, event);
}

void CodeEdit::paintNumbers() {
    QPainter p{numbers_};
    p.fillRect(numbers_->rect(), CadPalette::kGray1);
    p.setFont(font());
    const int current = textCursor().blockNumber();
    auto block = firstVisibleBlock();
    auto area = blockBoundingGeometry(block).translated(contentOffset());
    while (block.isValid() && area.top() <= numbers_->height()) {
        const int line = block.blockNumber() + 1;
        p.setPen(line == errorLine_ ? QColor{CadPalette::kRed} : line - 1 == current ? QColor{CadPalette::kGray11} : QColor{CadPalette::kGray7});
        p.drawText(QRectF{0.0, area.top(), numbers_->width() - kAround * 1.0, area.height()}, static_cast<int>(Qt::AlignRight | Qt::AlignVCenter), QString::number(line));
        block = block.next();
        area = blockBoundingGeometry(block).translated(contentOffset());
    }
    paintChanges(p);
}

void CodeEdit::paintChanges(QPainter& p) {
    constexpr int kWide = 3;
    const int left = numbers_->width() - kWide - 1;
    const auto topOf = [&](int line) { // of the end, when there is no such line
        const auto block = document()->findBlockByNumber(std::min(line, blockCount() - 1));
        const auto area = blockBoundingGeometry(block).translated(contentOffset());
        return line < blockCount() ? area.top() : area.bottom();
    };
    const int firstSeen = firstVisibleBlock().blockNumber();
    for (const auto& change : changes_) {
        if (change.now + change.added < firstSeen) {
            continue;
        }
        const auto top = topOf(change.now);
        if (top > numbers_->height()) {
            return;
        }
        if (change.added == 0) {
            p.fillRect(QRectF{left - 4.0, top - 1.0, kWide + 4.0, 3.0}, QColor{CadPalette::kRed});
        } else {
            p.fillRect(QRectF{left * 1.0, top, kWide * 1.0, topOf(change.now + change.added) - top}, QColor{change.removed == 0 ? CadPalette::kGreen : CadPalette::kBlue});
        }
    }
}

QString CodeEdit::textBefore(int y) const {
    const auto line = cursorForPosition({0, y}).blockNumber();
    constexpr int kMost = 20;
    for (const auto& change : changes_) {
        const bool here = line >= change.now && line < change.now + change.added;
        const bool between = change.added == 0 && (line == change.now || line == change.now - 1);
        if (change.removed > 0 && (here || between)) {
            auto lines = committed_->mid(change.before, std::min(change.removed, kMost));
            if (change.removed > kMost) {
                lines << QStringLiteral("…");
            }
            return lines.join(QLatin1Char{'\n'});
        }
    }
    return {};
}

void CodeEdit::markLines() {
    QList<QTextEdit::ExtraSelection> marks;
    const auto whole = [&](const QTextCursor& at, const QColor& color) {
        QTextEdit::ExtraSelection mark;
        mark.cursor = at;
        mark.cursor.clearSelection();
        mark.format.setBackground(color);
        mark.format.setProperty(QTextFormat::FullWidthSelection, true);
        marks.append(mark);
    };
    whole(textCursor(), kLineBack);
    if (const auto block = document()->findBlockByNumber(errorLine_ - 1); errorLine_ > 0 && block.isValid()) {
        whole(QTextCursor{block}, kErrorBack);
    }
    constexpr int kLongest = 1'000'000; // going through all of it with every move of the cursor would take too long
    const int at = textCursor().position();
    const auto isBracketAt = [&](int place) { return place >= 0 && QStringLiteral("()[]{}").contains(document()->characterAt(place)); };
    if (const int place = isBracketAt(at - 1) ? at - 1 : at; isBracketAt(place) && document()->characterCount() < kLongest) {
        if (const int mate = matchingBracket(*document(), place, language()); mate >= 0) {
            for (const int one : {place, mate}) {
                QTextEdit::ExtraSelection mark;
                mark.cursor = QTextCursor{document()};
                mark.cursor.setPosition(one);
                mark.cursor.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
                mark.format.setBackground(QColor{CadPalette::kGray5});
                marks.append(mark);
            }
        }
    }
    setExtraSelections(marks);
    numbers_->update();
}

void CodeEdit::markError(int line) {
    errorLine_ = line > 0 && line <= blockCount() ? line : 0;
    if (errorLine_ > 0) {
        setTextCursor(QTextCursor{document()->findBlockByNumber(errorLine_ - 1)});
        centerCursor();
    }
    markLines();
}

bool CodeEdit::event(QEvent* event) {
    if (event->type() == QEvent::ShortcutOverride) {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (wishOf(*key) || isCommentKey(*key)) {
            event->accept(); // else Ctrl+S would save the drawing
            return true;
        }
    }
    return QPlainTextEdit::event(event);
}

void CodeEdit::keyPressEvent(QKeyEvent* event) {
    if (const auto wish = wishOf(*event)) {
        emit wished(*wish);
        return;
    }
    if (isCommentKey(*event)) {
        toggleComment();
        return;
    }
    const auto modifiers = event->modifiers() & ~Qt::KeypadModifier;
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && modifiers == Qt::NoModifier) {
        newLine();
        return;
    }
    if (event->key() == Qt::Key_Backtab || (event->key() == Qt::Key_Tab && modifiers == Qt::NoModifier)) {
        indentLines(event->key() == Qt::Key_Tab);
        return;
    }
    QPlainTextEdit::keyPressEvent(event);
}

void CodeEdit::newLine() {
    auto cursor = textCursor();
    cursor.beginEditBlock();
    cursor.removeSelectedText();
    const int indent = indentAfter(*document(), cursor.position(), language());
    cursor.insertText(QLatin1Char{'\n'} + QString{indent, QLatin1Char{' '}});
    cursor.endEditBlock();
    setTextCursor(cursor);
    ensureCursorVisible();
}

template <typename Change>
void CodeEdit::eachChosenLine(Change change) {
    auto cursor = textCursor();
    const int from = cursor.selectionStart();
    const int to = cursor.selectionEnd();
    const int first = document()->findBlock(from).blockNumber();
    const auto last = document()->findBlock(to);
    const int end = last.blockNumber() - (to > from && last.position() == to ? 1 : 0); // chosen up to its beginning is not chosen
    cursor.beginEditBlock();
    for (int line = first; line <= end; ++line) {
        change(QTextCursor{document()->findBlockByNumber(line)});
    }
    cursor.endEditBlock();
}

void CodeEdit::indentLines(bool more) {
    const int step = language() == CodeLanguage::Lisp ? 2 : 4;
    if (more && !textCursor().hasSelection()) {
        insertPlainText(QString{step - textCursor().positionInBlock() % step, QLatin1Char{' '}});
        return;
    }
    eachChosenLine([&](QTextCursor line) {
        const auto text = line.block().text();
        if (more) {
            if (!text.trimmed().isEmpty()) {
                line.insertText(QString{step, QLatin1Char{' '}});
            }
            return;
        }
        for (int i = 0; i < step && i < text.size() && text[i].isSpace(); ++i) {
            line.deleteChar();
        }
    });
}

void CodeEdit::toggleComment() {
    const auto mark = language() == CodeLanguage::Lisp ? QStringLiteral(";") : QStringLiteral("#");
    bool all = true;
    eachChosenLine([&](const QTextCursor& line) {
        const auto text = line.block().text().trimmed();
        all = all && (text.isEmpty() || text.startsWith(mark));
    });
    eachChosenLine([&](QTextCursor line) {
        const auto text = line.block().text();
        if (text.trimmed().isEmpty()) {
            return;
        }
        if (!all) {
            line.insertText(mark + QLatin1Char{' '});
            return;
        }
        const auto at = static_cast<int>(text.indexOf(mark));
        line.setPosition(line.block().position() + at);
        line.deleteChar();
        if (at + 1 < text.size() && text[at + 1] == QLatin1Char{' '}) {
            line.deleteChar();
        }
    });
}

} // namespace pongocad::ui
