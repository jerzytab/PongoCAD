#include "LinesSides.hpp"

#include "LinesView.hpp"

#include <pongocad/ui/Theme.hpp>

#include <QHBoxLayout>
#include <QScrollBar>

#include <algorithm>
#include <limits>
#include <utility>

namespace pongocad::ui {

LinesSides::LinesSides(QWidget* parent) : QWidget{parent} {
    auto* layout = new QHBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(1);
    before_ = new LinesView{"linesBefore", CadPalette::kRed, this};
    now_ = new LinesView{"linesNow", CadPalette::kGreen, this};
    layout->addWidget(before_, 1);
    layout->addWidget(now_, 1);
    for (const auto& [from, to] : {std::pair{before_, now_}, std::pair{now_, before_}}) {
        connect(from->verticalScrollBar(), &QScrollBar::valueChanged, to->verticalScrollBar(), &QScrollBar::setValue);
        connect(from->horizontalScrollBar(), &QScrollBar::valueChanged, to->horizontalScrollBar(), &QScrollBar::setValue);
    }
}

void LinesSides::fill(const LinesDifference& difference, std::optional<CodeLanguage> language) {
    std::vector<LinesRow> before;
    std::vector<LinesRow> now;
    starts_.clear();
    const auto add = [](std::vector<LinesRow>& rows, const QStringList& lines, int line, bool changed) {
        rows.push_back(line < lines.size() ? LinesRow{lines[line], line + 1, changed} : LinesRow{{}, 0, changed});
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
