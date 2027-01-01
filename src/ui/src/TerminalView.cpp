#include "TerminalView.hpp"

#include "Translated.hpp"

#include <pongocad/ui/Theme.hpp>

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFontMetricsF>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace pongocad::ui {

namespace {

constexpr int kAround = 6;

/// The sixteen colours that programs choose by a number.
QColor namedColor(int number) {
    static constexpr std::array<QRgb, 16> kOnDark{
        0xff43454a, 0xffe06c6c, 0xff6ab872, 0xffd3a64f, 0xff5c92f7, 0xffb884d8, 0xff3fb5b0, 0xffced0d6,
        0xff868a91, 0xfff28b8b, 0xff8bd192, 0xffe8c273, 0xff86b0ff, 0xffd0a5ea, 0xff6ed3ce, 0xffffffff,
    };
    static constexpr std::array<QRgb, 16> kOnLight{
        0xff1e1f22, 0xffc42b2b, 0xff2b7d33, 0xff8f6200, 0xff2a5fd0, 0xff8a3fb5, 0xff0d7a80, 0xff6f737a,
        0xff5a5d63, 0xffd93a3a, 0xff35913e, 0xffa87400, 0xff3574f0, 0xff9f55c9, 0xff17909a, 0xff868a91,
    };
    return QColor{(Theme::look() == Theme::Look::Dark ? kOnDark : kOnLight)[static_cast<std::size_t>(number)]};
}

QColor colorOf(int color, const QColor& usual) {
    constexpr int kNamed = 16;
    constexpr int kGreys = 232;
    constexpr int kSteps = 6;
    if (color < 0) {
        return usual;
    }
    if (color >= TerminalScreen::kRgb) {
        return QColor{static_cast<QRgb>(0xff000000U | static_cast<unsigned>(color & 0xffffff))};
    }
    if (color < kNamed) {
        return namedColor(color);
    }
    if (color >= kGreys) {
        const int grey = 8 + (color - kGreys) * 10;
        return {grey, grey, grey};
    }
    const int inCube = color - kNamed;
    const auto part = [](int step) { return step == 0 ? 0 : 55 + step * 40; };
    return {part(inCube / (kSteps * kSteps)), part(inCube / kSteps % kSteps), part(inCube % kSteps)};
}

/// What xterm sends for keys that are not letters; empty for others.
QByteArray codeOf(const QKeyEvent& event, bool arrowsForProgram) {
    const auto modifiers = event.modifiers();
    const int with = 1 + (modifiers.testFlag(Qt::ShiftModifier) ? 1 : 0) + (modifiers.testFlag(Qt::AltModifier) ? 2 : 0) + (modifiers.testFlag(Qt::ControlModifier) ? 4 : 0);
    const auto arrow = [&](char last) {
        return with > 1 ? "\x1b[1;" + QByteArray::number(with) + last : QByteArray{arrowsForProgram ? "\x1bO" : "\x1b["} + last;
    };
    const auto numbered = [&](int number) { return "\x1b[" + QByteArray::number(number) + (with > 1 ? ';' + QByteArray::number(with) : QByteArray{}) + '~'; };
    switch (event.key()) {
        case Qt::Key_Up: return arrow('A');
        case Qt::Key_Down: return arrow('B');
        case Qt::Key_Right: return arrow('C');
        case Qt::Key_Left: return arrow('D');
        case Qt::Key_Home: return arrow('H');
        case Qt::Key_End: return arrow('F');
        case Qt::Key_Insert: return numbered(2);
        case Qt::Key_Delete: return numbered(3);
        case Qt::Key_PageUp: return numbered(5);
        case Qt::Key_PageDown: return numbered(6);
        case Qt::Key_Return:
        case Qt::Key_Enter: return "\r";
        case Qt::Key_Escape: return "\x1b";
        case Qt::Key_Backtab: return "\x1b[Z";
        case Qt::Key_Tab: return "\t";
        case Qt::Key_Backspace: return modifiers.testFlag(Qt::ControlModifier) ? "\b" : "\x7f";
        case Qt::Key_F1: return "\x1bOP";
        case Qt::Key_F2: return "\x1bOQ";
        case Qt::Key_F3: return "\x1bOR";
        case Qt::Key_F4: return "\x1bOS";
        case Qt::Key_F5: return numbered(15);
        case Qt::Key_F6: return numbered(17);
        case Qt::Key_F7: return numbered(18);
        case Qt::Key_F8: return numbered(19);
        case Qt::Key_F9: return numbered(20);
        case Qt::Key_F10: return numbered(21);
        case Qt::Key_F11: return numbered(23);
        case Qt::Key_F12: return numbered(24);
        default: return {};
    }
}

} // namespace

TerminalView::TerminalView(QWidget* parent) : QAbstractScrollArea{parent}, screen_{80, 24} {
    setObjectName(QStringLiteral("terminalView"));
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_InputMethodEnabled);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn); // else the first line going up would change the width
    viewport()->setCursor(Qt::IBeamCursor);
    QFont font;
    font.setFamilies({QStringLiteral("Consolas"), QStringLiteral("DejaVu Sans Mono"), QStringLiteral("monospace")});
    font.setStyleHint(QFont::Monospace);
    font.setFixedPitch(true);
    constexpr int kPixels = 13;
    font.setPixelSize(kPixels);
    setFont(font);
    const QFontMetricsF metrics{font};
    letterWidth_ = metrics.horizontalAdvance(QLatin1Char{'M'});
    lineHeight_ = std::ceil(metrics.height());
}

void TerminalView::feed(const QByteArray& bytes) {
    const bool atEnd = verticalScrollBar()->value() == verticalScrollBar()->maximum();
    const auto forgotten = screen_.forgotten();
    screen_.feed(bytes);
    if (const auto answer = screen_.takeAnswer(); !answer.isEmpty()) {
        emit typed(answer);
    }
    if (!atEnd) { // the lines that are being read stay in their place
        verticalScrollBar()->setValue(verticalScrollBar()->value() - static_cast<int>(screen_.forgotten() - forgotten));
    }
    showBar(atEnd);
    viewport()->update();
}

void TerminalView::clear() {
    screen_ = TerminalScreen{screen_.columns(), screen_.rows()};
    pressed_ = {};
    reached_ = {};
    showBar(true);
    viewport()->update();
}

QString TerminalView::text() const {
    QStringList lines;
    for (int i = 0; i < screen_.lineCount(); ++i) {
        lines << screen_.text(i);
    }
    while (!lines.isEmpty() && lines.back().isEmpty()) {
        lines.removeLast();
    }
    return lines.join(QLatin1Char{'\n'});
}

void TerminalView::fit() {
    const int columns = std::max(10, static_cast<int>((viewport()->width() - 2 * kAround) / letterWidth_));
    const int rows = std::max(2, static_cast<int>((viewport()->height() - kAround) / lineHeight_));
    if (columns == screen_.columns() && rows == screen_.rows()) {
        return;
    }
    screen_.resize(columns, rows);
    showBar(true);
    emit resized(columns, rows);
}

void TerminalView::showBar(bool toEnd) {
    auto* bar = verticalScrollBar();
    bar->setPageStep(screen_.rows());
    bar->setRange(0, screen_.lineCount() - screen_.rows());
    if (toEnd) {
        bar->setValue(bar->maximum());
    }
}

void TerminalView::send(const QByteArray& bytes) {
    pressed_ = {};
    reached_ = {};
    verticalScrollBar()->setValue(verticalScrollBar()->maximum());
    viewport()->update();
    emit typed(bytes);
}

// ---------------------------------------------------------------------------
// The keyboard
// ---------------------------------------------------------------------------

bool TerminalView::event(QEvent* event) {
    if (event->type() == QEvent::ShortcutOverride) {
        const auto* key = static_cast<QKeyEvent*>(event);
        const bool toEditor = key->key() == Qt::Key_F12 && key->modifiers() == Qt::AltModifier;
        const bool toTabs = key->modifiers().testFlag(Qt::ControlModifier) && (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab);
        if (!toEditor && !toTabs) {
            event->accept(); // Ctrl+S and the like are for the program in the terminal
            return true;
        }
    }
    return QAbstractScrollArea::event(event);
}

void TerminalView::keyPressEvent(QKeyEvent* event) {
    const auto modifiers = event->modifiers() & ~Qt::KeypadModifier;
    const bool control = modifiers.testFlag(Qt::ControlModifier) && !modifiers.testFlag(Qt::AltModifier);
    event->accept();
    if (control && event->key() == Qt::Key_C && (modifiers.testFlag(Qt::ShiftModifier) || chosen())) {
        copy();
        pressed_ = reached_ = {}; // the next one stops the program
        viewport()->update();
        return;
    }
    if ((control && event->key() == Qt::Key_V) || (modifiers == Qt::ShiftModifier && event->key() == Qt::Key_Insert)) {
        paste();
        return;
    }
    if (modifiers == Qt::ShiftModifier && (event->key() == Qt::Key_PageUp || event->key() == Qt::Key_PageDown)) {
        verticalScrollBar()->triggerAction(event->key() == Qt::Key_PageUp ? QAbstractSlider::SliderPageStepSub : QAbstractSlider::SliderPageStepAdd);
        return;
    }
    if (const auto code = codeOf(*event, screen_.arrowsForProgram()); !code.isEmpty()) {
        send(code);
        return;
    }
    const auto text = event->text();
    if (text.isEmpty()) {
        return; // Shift alone
    }
    // With AltGr, which is Ctrl+Alt on Windows, the text is the letter itself.
    send((modifiers == Qt::AltModifier ? QByteArray{"\x1b"} : QByteArray{}) + text.toUtf8());
}

void TerminalView::inputMethodEvent(QInputMethodEvent* event) {
    if (!event->commitString().isEmpty()) {
        send(event->commitString().toUtf8());
    }
    event->accept();
}

QVariant TerminalView::inputMethodQuery(Qt::InputMethodQuery query) const {
    if (query == Qt::ImCursorRectangle) {
        const int row = screen_.cursorLine() - verticalScrollBar()->value();
        return QRectF{kAround + screen_.cursorColumn() * letterWidth_, kAround + row * lineHeight_, letterWidth_, lineHeight_}.toRect();
    }
    return QAbstractScrollArea::inputMethodQuery(query);
}

void TerminalView::copy() const {
    if (const auto text = chosenText(); !text.isEmpty()) {
        QApplication::clipboard()->setText(text);
    }
}

void TerminalView::paste() {
    auto text = QApplication::clipboard()->text();
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char{'\n'}, QLatin1Char{'\r'});
    // Codes hidden in a text from elsewhere could press keys, or end the mark below.
    text.removeIf([](QChar c) { return (c < u' ' && c != u'\r' && c != u'\t') || (c >= u'\x7f' && c <= u'\x9f'); });
    if (!text.isEmpty()) {
        send(screen_.marksPasted() ? "\x1b[200~" + text.toUtf8() + "\x1b[201~" : text.toUtf8());
    }
}

// ---------------------------------------------------------------------------
// Looks
// ---------------------------------------------------------------------------

void TerminalView::paintEvent(QPaintEvent* /*event*/) {
    QPainter p{viewport()};
    p.fillRect(viewport()->rect(), CadPalette::kCanvasBg);
    p.setFont(font());
    const int first = verticalScrollBar()->value();
    for (int row = 0; row < screen_.rows() && first + row < screen_.lineCount(); ++row) {
        paintLine(p, first + row, kAround + row * lineHeight_);
    }
    const int row = screen_.cursorLine() - first;
    if (!screen_.cursorShown() || row >= screen_.rows()) {
        return;
    }
    const QRectF cursor{kAround + screen_.cursorColumn() * letterWidth_, kAround + row * lineHeight_, letterWidth_, lineHeight_};
    if (hasFocus()) {
        QColor color{CadPalette::kTextPrimary};
        color.setAlpha(140);
        p.fillRect(cursor, color);
    } else {
        p.setPen(QColor{CadPalette::kTextMuted});
        p.drawRect(cursor.adjusted(0.5, 0.5, -0.5, -0.5));
    }
}

void TerminalView::paintLine(QPainter& p, int index, double top) const {
    const auto& line = screen_.line(index);
    const auto marked = chosen();
    const qint64 number = screen_.forgotten() + index;
    for (std::size_t from = 0; from < line.size();) {
        const auto isMarked = [&](std::size_t column) {
            const Place at{number, static_cast<int>(column)};
            return marked && at >= marked->from && at < marked->to;
        };
        // Letters that look the same go together; those of other fonts alone, as they may be wider.
        const auto isPlain = [&](std::size_t column) { return line[column].letter >= 0x20 && line[column].letter < 0x250; };
        std::size_t to = from + 1;
        while (to < line.size() && line[to].look == line[from].look && isMarked(to) == isMarked(from) && (line[to].letter == 0 || (isPlain(from) && isPlain(to)))) {
            ++to;
        }
        const auto& look = line[from].look;
        QColor ink = colorOf(look.ink, CadPalette::kTextPrimary);
        QColor back = colorOf(look.back, CadPalette::kCanvasBg);
        if (look.inverse) {
            std::swap(ink, back);
        }
        if (look.faint) {
            ink.setAlpha(150);
        }
        if (isMarked(from)) {
            back = CadPalette::kSelection;
            ink = CadPalette::kTextPrimary;
        }
        const QRectF place{kAround + static_cast<double>(from) * letterWidth_, top, static_cast<double>(to - from) * letterWidth_, lineHeight_};
        if (look.back >= 0 || look.inverse || isMarked(from)) {
            p.fillRect(place, back);
        }
        QString text;
        for (std::size_t i = from; i < to; ++i) {
            if (line[i].letter != 0) {
                text += QChar::fromUcs4(line[i].letter);
            }
        }
        if (look.underlined || !text.trimmed().isEmpty()) {
            auto font = p.font();
            font.setBold(look.bold);
            font.setItalic(look.italic);
            font.setUnderline(look.underlined);
            p.setFont(font);
            p.setPen(ink);
            p.drawText(QPointF{place.left(), top + QFontMetricsF{font}.ascent()}, text);
        }
        from = to;
    }
}

void TerminalView::resizeEvent(QResizeEvent* event) {
    QAbstractScrollArea::resizeEvent(event);
    fit();
}

void TerminalView::focusInEvent(QFocusEvent* event) {
    QAbstractScrollArea::focusInEvent(event);
    viewport()->update();
}
void TerminalView::focusOutEvent(QFocusEvent* event) {
    QAbstractScrollArea::focusOutEvent(event);
    viewport()->update();
}

// ---------------------------------------------------------------------------
// The mouse
// ---------------------------------------------------------------------------

TerminalView::Place TerminalView::placeAt(const QPointF& at) const {
    const auto row = std::clamp(static_cast<int>((at.y() - kAround) / lineHeight_), 0, screen_.rows() - 1);
    const auto column = std::clamp(static_cast<int>(std::lround((at.x() - kAround) / letterWidth_)), 0, screen_.columns());
    return {screen_.forgotten() + verticalScrollBar()->value() + row, column};
}

std::optional<TerminalView::Chosen> TerminalView::chosen() const {
    return pressed_ == reached_ ? std::nullopt : std::optional{Chosen{std::min(pressed_, reached_), std::max(pressed_, reached_)}};
}

QString TerminalView::chosenText() const {
    const auto marked = chosen();
    if (!marked) {
        return {};
    }
    QStringList lines;
    for (qint64 number = std::max(marked->from.line, screen_.forgotten()); number <= marked->to.line; ++number) {
        const auto index = number - screen_.forgotten();
        if (index >= screen_.lineCount()) {
            break;
        }
        const auto& line = screen_.line(static_cast<int>(index));
        const auto from = number == marked->from.line ? static_cast<std::size_t>(marked->from.column) : 0;
        const auto to = std::min(line.size(), number == marked->to.line ? static_cast<std::size_t>(marked->to.column) : line.size());
        QString text;
        for (std::size_t i = from; i < to; ++i) {
            if (line[i].letter != 0) {
                text += QChar::fromUcs4(line[i].letter);
            }
        }
        while (text.endsWith(QLatin1Char{' '})) {
            text.chop(1);
        }
        lines << text;
    }
    return lines.join(QLatin1Char{'\n'});
}

void TerminalView::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        pressed_ = placeAt(event->position());
        reached_ = pressed_;
        viewport()->update();
    }
}

void TerminalView::mouseMoveEvent(QMouseEvent* event) {
    if (event->buttons().testFlag(Qt::LeftButton)) {
        reached_ = placeAt(event->position());
        viewport()->update();
    }
}

void TerminalView::mouseDoubleClickEvent(QMouseEvent* event) {
    const auto at = placeAt(event->position() - QPointF{letterWidth_ / 2.0, 0.0});
    const auto& line = screen_.line(static_cast<int>(at.line - screen_.forgotten()));
    const auto isWord = [&](int column) { return column >= 0 && column < static_cast<int>(line.size()) && line[static_cast<std::size_t>(column)].letter != U' '; };
    int from = at.column;
    int to = at.column;
    while (isWord(from - 1) && isWord(at.column)) {
        --from;
    }
    while (isWord(to)) {
        ++to;
    }
    pressed_ = {at.line, from};
    reached_ = {at.line, to};
    viewport()->update();
}

void TerminalView::wheelEvent(QWheelEvent* event) {
    if (!screen_.isWhole()) {
        QAbstractScrollArea::wheelEvent(event);
        return;
    }
    constexpr int kLines = 3;
    const bool up = event->angleDelta().y() > 0;
    emit typed(QByteArray{screen_.arrowsForProgram() ? (up ? "\x1bOA" : "\x1bOB") : (up ? "\x1b[A" : "\x1b[B")}.repeated(event->angleDelta().y() != 0 ? kLines : 0));
    event->accept();
}

void TerminalView::contextMenuEvent(QContextMenuEvent* event) {
    QMenu menu{this};
    auto* copyIt = menu.addAction(tl("Copy"), this, [this] { copy(); });
    copyIt->setEnabled(chosen().has_value());
    menu.addAction(tl("Paste"), this, [this] { paste(); });
    menu.exec(event->globalPos());
}

} // namespace pongocad::ui
