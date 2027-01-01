#include "LinesSides.hpp"

#include <pongocad/ui/Theme.hpp>

#include <QHBoxLayout>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextBlock>

#include <algorithm>
#include <limits>
#include <memory>
#include <utility>

namespace pongocad::ui {

namespace {

constexpr int kAround = 6;

/// A row of one side: a line, or nothing beside a line of the other side.
struct Row {
    QString text{};
    int number{0}; ///< from 1; 0 without a line
    bool changed{false};
};

QColor seenThrough(QColor color) { // fits both themes
    constexpr int kAlpha = 60;
    color.setAlpha(kAlpha);
    return color;
}

} // namespace

class LinesSides::Side final : public QPlainTextEdit {
public:
    Side(const char* name, QColor changed, QWidget* parent) : QPlainTextEdit{parent}, changed_{seenThrough(changed)}, numbers_{new QWidget{this}} {
        setObjectName(QLatin1String{name});
        setReadOnly(true);
        setLineWrapMode(QPlainTextEdit::NoWrap);
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn); // as high on both sides
        setStyleSheet(Theme::css(QStringLiteral("QPlainTextEdit { font-family: 'Consolas', 'DejaVu Sans Mono', monospace; font-size: 13px; background-color: #1e1f22; color: #dfe1e5; }")));
        numbers_->installEventFilter(this);
        connect(this, &QPlainTextEdit::updateRequest, this, [this] { numbers_->update(); });
    }

    void fill(const std::vector<Row>& rows, std::optional<CodeLanguage> language) {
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
                format.setBackground(rows[i].number > 0 ? changed_ : seenThrough(CadPalette::kGray7));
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

    void showRow(int row) {
        setTextCursor(QTextCursor{document()->findBlockByNumber(row)});
        centerCursor();
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QPlainTextEdit::resizeEvent(event);
        fitMargin();
    }
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == numbers_ && event->type() == QEvent::Paint) {
            paintNumbers();
            return true;
        }
        return QPlainTextEdit::eventFilter(watched, event);
    }

private:
    void fitMargin() {
        const auto digits = std::max<qsizetype>(3, QString::number(rows_.size()).size());
        const int width = fontMetrics().horizontalAdvance(QString{digits, QLatin1Char{'0'}}) + 2 * kAround;
        setViewportMargins(width, 0, 0, 0);
        const auto inside = contentsRect();
        numbers_->setGeometry(inside.left(), inside.top(), width, inside.height());
        setTabStopDistance(4.0 * fontMetrics().horizontalAdvance(QLatin1Char{' '}));
    }

    void paintNumbers() {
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

    QColor changed_;
    QWidget* numbers_;
    std::vector<int> rows_{}; ///< numbers of lines
    std::unique_ptr<CodeColors> colors_{};
};

LinesSides::LinesSides(QWidget* parent) : QWidget{parent} {
    auto* layout = new QHBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(1);
    before_ = new Side{"linesBefore", CadPalette::kRed, this};
    now_ = new Side{"linesNow", CadPalette::kGreen, this};
    layout->addWidget(before_, 1);
    layout->addWidget(now_, 1);
    for (const auto& [from, to] : {std::pair{before_, now_}, std::pair{now_, before_}}) {
        connect(from->verticalScrollBar(), &QScrollBar::valueChanged, to->verticalScrollBar(), &QScrollBar::setValue);
        connect(from->horizontalScrollBar(), &QScrollBar::valueChanged, to->horizontalScrollBar(), &QScrollBar::setValue);
    }
}

void LinesSides::fill(const LinesDifference& difference, std::optional<CodeLanguage> language) {
    std::vector<Row> before;
    std::vector<Row> now;
    starts_.clear();
    const auto add = [](std::vector<Row>& rows, const QStringList& lines, int line, bool changed) {
        rows.push_back(line < lines.size() ? Row{lines[line], line + 1, changed} : Row{{}, 0, changed});
    };
    const auto addSame = [&](int nextBefore, int nextNow, int count) {
        for (int i = 0; i < count; ++i) {
            add(before, difference.before, nextBefore + i, false);
            add(now, difference.now, nextNow + i, false);
        }
    };
    int atBefore = 0;
    int atNow = 0;
    for (const auto& change : difference.changes) {
        addSame(atBefore, atNow, change.now - atNow);
        starts_.push_back(static_cast<int>(before.size()));
        for (int i = 0; i < std::max(change.removed, change.added); ++i) {
            constexpr int kNone = std::numeric_limits<int>::max();
            add(before, difference.before, i < change.removed ? change.before + i : kNone, true);
            add(now, difference.now, i < change.added ? change.now + i : kNone, true);
        }
        atBefore = change.before + change.removed;
        atNow = change.now + change.added;
    }
    addSame(atBefore, atNow, static_cast<int>(difference.now.size()) - atNow);
    before_->fill(before, language);
    now_->fill(now, language);
}

void LinesSides::showChange(int index) {
    const int row = starts_[static_cast<std::size_t>(index)];
    before_->showRow(row);
    now_->showRow(row);
}

} // namespace pongocad::ui
