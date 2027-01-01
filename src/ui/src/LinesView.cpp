#include "LinesView.hpp"

#include <pongocad/ui/Theme.hpp>

#include <QPainter>
#include <QScrollBar>
#include <QTextBlock>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

namespace {

constexpr int kAround = 6;
constexpr auto kFollows = "followsAnother"; ///< a scroll bar moved by another one

QColor seenThrough(QColor color) { // fits both themes
    constexpr int kAlpha = 60;
    color.setAlpha(kAlpha);
    return color;
}

} // namespace

LinesView::LinesView(const char* name, QColor changed, QWidget* parent) : QPlainTextEdit{parent}, changed_{seenThrough(changed)}, numbers_{new QWidget{this}} {
    setObjectName(QLatin1String{name});
    setReadOnly(true);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn); // as high on both sides
    setStyleSheet(Theme::css(QStringLiteral("QPlainTextEdit { font-family: 'Consolas', 'DejaVu Sans Mono', monospace; font-size: 13px; background-color: #1e1f22; color: #dfe1e5; }")));
    numbers_->installEventFilter(this);
    connect(this, &QPlainTextEdit::updateRequest, this, [this] { numbers_->update(); });
}

void LinesView::fill(const std::vector<LinesRow>& rows, std::optional<CodeLanguage> language) {
    colors_.reset();
    QStringList lines;
    rows_.clear();
    for (const auto& row : rows) {
        lines << row.text;
        rows_.push_back(row.number);
    }
    setPlainText(lines.join(QLatin1Char{'\n'}));
    QTextCursor cursor{document()};
    cursor.beginEditBlock();
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].changed) {
            QTextBlockFormat format;
            format.setBackground(rows[i].number != 0 ? changed_ : seenThrough(CadPalette::kGray7));
            cursor.setPosition(document()->findBlockByNumber(static_cast<int>(i)).position());
            cursor.setBlockFormat(format);
        }
    }
    cursor.endEditBlock();
    if (language) {
        colors_ = std::make_unique<CodeColors>(document(), *language);
    }
    fitMargin();
}

void LinesView::showRow(int row) {
    setTextCursor(QTextCursor{document()->findBlockByNumber(row)});
    centerCursor();
}

void LinesView::resizeEvent(QResizeEvent* event) {
    QPlainTextEdit::resizeEvent(event);
    fitMargin();
}

bool LinesView::eventFilter(QObject* watched, QEvent* event) {
    if (watched == numbers_ && event->type() == QEvent::Paint) {
        paintNumbers();
        return true;
    }
    return QPlainTextEdit::eventFilter(watched, event);
}

void LinesView::fitMargin() {
    const auto digits = std::max<qsizetype>(3, QString::number(rows_.size()).size());
    const int width = fontMetrics().horizontalAdvance(QString{digits, QLatin1Char{'0'}}) + 2 * kAround;
    setViewportMargins(width, 0, 0, 0);
    const auto inside = contentsRect();
    numbers_->setGeometry(inside.left(), inside.top(), width, inside.height());
    setTabStopDistance(4.0 * fontMetrics().horizontalAdvance(QLatin1Char{' '}));
}

void LinesView::paintNumbers() {
    QPainter p{numbers_};
    p.fillRect(numbers_->rect(), CadPalette::kGray1);
    p.setFont(font());
    p.setPen(CadPalette::kGray7);
    for (auto block = firstVisibleBlock(); block.isValid(); block = block.next()) {
        const auto area = blockBoundingGeometry(block).translated(contentOffset());
        const auto row = static_cast<std::size_t>(block.blockNumber());
        if (area.top() > numbers_->height() || row >= rows_.size()) {
            break;
        }
        if (rows_[row] > 0) {
            p.drawText(QRectF{0.0, area.top(), numbers_->width() - kAround * 1.0, area.height()}, static_cast<int>(Qt::AlignRight | Qt::AlignVCenter), QString::number(rows_[row]));
        }
    }
}

void scrollTogether(std::span<LinesView* const> views) {
    const auto tie = [](QScrollBar* from, QScrollBar* to) {
        // A shorter one stops at its end, and must not pull the others back there.
        QObject::connect(from, &QScrollBar::valueChanged, to, [from, to](int value) {
            if (from->property(kFollows).toBool()) {
                return;
            }
            to->setProperty(kFollows, true);
            to->setValue(value);
            to->setProperty(kFollows, false);
        });
    };
    for (auto* from : views) {
        for (auto* to : views) {
            if (from != to) {
                tie(from->verticalScrollBar(), to->verticalScrollBar());
                tie(from->horizontalScrollBar(), to->horizontalScrollBar());
            }
        }
    }
}

} // namespace pongocad::ui
