#include "SearchWindow.hpp"

#include "SearchText.hpp"
#include "Translated.hpp"

#include <pongocad/ui/Theme.hpp>

#include <QCoreApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>
#include <utility>

namespace pongocad::ui {

namespace {

constexpr int kIconSide = 24;
constexpr int kRowHeight = 44;
constexpr QSize kSize{620, 460};
constexpr std::size_t kMost = 60; ///< more would not be read through

/// Lower is better; nullopt when it does not fit.
std::optional<int> rankOf(const SearchItem& item, const QString& typed, const QStringList& words) {
    const QStringList names = QStringList{item.title} + item.names;
    int best = 3;
    for (const auto& name : names) {
        const QString text = folded(name);
        best = std::min(best, text == typed ? 0 : text.startsWith(typed) ? 1 : text.contains(QLatin1Char{' '} + typed) ? 2 : 3);
    }
    if (best < 3) {
        return best;
    }
    const QString inNames = folded(names.join(QLatin1Char{' '}));
    if (hasAll(inNames, words)) {
        return 3;
    }
    // In a sentence only beginnings of words count: short ones are inside many.
    const QString about = QLatin1Char{' '} + folded(item.about);
    const bool fits = std::ranges::all_of(words, [&](const QString& word) {
        return inNames.contains(word) || about.contains(QLatin1Char{' '} + word);
    });
    return fits ? std::optional{4} : std::nullopt;
}

class RowDelegate final : public QStyledItemDelegate {
public:
    RowDelegate(const std::vector<SearchItem>& items, QObject* parent) : QStyledItemDelegate{parent}, items_{items} {}

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        const auto& item = items_[index.data(Qt::UserRole).value<std::size_t>()];
        painter->save();
        if (option.state.testFlag(QStyle::State_Selected)) {
            painter->fillRect(option.rect, QColor{CadPalette::kSelection});
        } else if (option.state.testFlag(QStyle::State_MouseOver)) {
            painter->fillRect(option.rect, QColor{CadPalette::kGray4});
        }
        const QRect icon{option.rect.left() + 10, option.rect.top() + (kRowHeight - kIconSide) / 2, kIconSide, kIconSide};
        (item.color.isValid() ? CadIcons::colorSwatchIcon(item.color) : CadIcons::icon(item.icon, kIconSide)).paint(painter, icon);

        QRect place = option.rect.adjusted(46, 4, -12, -4);
        painter->setFont(option.font);
        painter->setPen(QColor{CadPalette::kGray11});
        painter->drawText(place, Qt::AlignRight | Qt::AlignVCenter, item.keys);
        if (!item.keys.isEmpty()) {
            place.setRight(place.right() - option.fontMetrics.horizontalAdvance(item.keys) - 12);
        }
        const auto line = [&](const QString& text, Qt::Alignment where) {
            painter->drawText(place, static_cast<int>((where | Qt::AlignLeft).toInt()), option.fontMetrics.elidedText(text, Qt::ElideRight, place.width()));
        };
        line(item.about, Qt::AlignBottom);
        painter->setPen(QColor{CadPalette::kTextPrimary});
        line(item.title, item.about.isEmpty() ? Qt::AlignVCenter : Qt::AlignTop);
        painter->restore();
    }
    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override { return {100, kRowHeight}; }

private:
    const std::vector<SearchItem>& items_;
};

} // namespace

std::vector<std::size_t> foundItems(const std::vector<SearchItem>& items, const QString& typed) {
    const QString text = folded(typed.simplified());
    const QStringList words = text.split(QLatin1Char{' '}, Qt::SkipEmptyParts);
    std::vector<std::pair<int, std::size_t>> ranked;
    for (std::size_t i = 0; i < items.size() && !words.isEmpty(); ++i) {
        if (const auto rank = rankOf(items[i], text, words)) {
            ranked.emplace_back(*rank, i);
        }
    }
    std::ranges::sort(ranked);
    std::vector<std::size_t> out;
    for (const auto& [rank, at] : ranked) {
        out.push_back(at);
    }
    return out;
}

SearchWindow::SearchWindow(std::vector<SearchItem> items, std::size_t recent, QWidget* parent)
    : QDialog{parent, Qt::Popup | Qt::FramelessWindowHint}, items_{std::move(items)}, recent_{std::min(recent, items_.size())} {
    setObjectName(QStringLiteral("searchWindow"));
    setAttribute(Qt::WA_DeleteOnClose);
    setFixedSize(kSize);
    setStyleSheet(Theme::css(QStringLiteral(
        "#searchWindow { background-color: #2b2d30; border: 1px solid #5a5d63; }"
        "QListWidget { background-color: #2b2d30; border: none; outline: none; }"
    )));
    auto* down = new QVBoxLayout{this};
    down->setContentsMargins(8, 8, 8, 8);
    down->setSpacing(8);
    field_ = new QLineEdit{this};
    field_->setObjectName(QStringLiteral("searchField"));
    field_->setPlaceholderText(tl("Search commands, layers, settings and drawings"));
    field_->setFixedHeight(32);
    field_->setClearButtonEnabled(true);
    field_->installEventFilter(this);
    down->addWidget(field_);
    list_ = new QListWidget{this};
    list_->setObjectName(QStringLiteral("searchResults"));
    list_->setFocusPolicy(Qt::NoFocus);
    list_->setMouseTracking(true);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list_->setItemDelegate(new RowDelegate{items_, list_});
    down->addWidget(list_, 1);
    connect(field_, &QLineEdit::textChanged, this, &SearchWindow::showFound);
    connect(field_, &QLineEdit::returnPressed, this, &SearchWindow::runCurrent);
    connect(list_, &QListWidget::itemClicked, this, &SearchWindow::runCurrent);
    showFound({});
    field_->setFocus();
}

void SearchWindow::showFound(const QString& typed) {
    list_->clear();
    const auto add = [this](std::size_t at) {
        auto* row = new QListWidgetItem{items_[at].title, list_};
        row->setData(Qt::UserRole, QVariant::fromValue(at));
        row->setToolTip(items_[at].about);
    };
    if (typed.trimmed().isEmpty()) {
        for (std::size_t i = 0; i < recent_; ++i) {
            add(i);
        }
    } else {
        const auto found = foundItems(items_, typed);
        for (std::size_t i = 0; i < std::min(found.size(), kMost); ++i) {
            add(found[i]);
        }
        if (found.empty()) {
            auto* nothing = new QListWidgetItem{tl("Nothing was found. Try another word.")};
            nothing->setFlags(Qt::NoItemFlags);
            list_->addItem(nothing);
        }
    }
    list_->setCurrentRow(0);
}

void SearchWindow::runCurrent() {
    const auto* row = list_->currentItem();
    if (row == nullptr || !row->data(Qt::UserRole).isValid()) {
        return;
    }
    const auto run = items_[row->data(Qt::UserRole).value<std::size_t>()].run; // the window may be gone before it ends
    close();
    run();
}

bool SearchWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == field_ && event->type() == QEvent::KeyPress) {
        switch (static_cast<QKeyEvent*>(event)->key()) {
        case Qt::Key_Up:
        case Qt::Key_Down:
        case Qt::Key_PageUp:
        case Qt::Key_PageDown:
            QCoreApplication::sendEvent(list_, event);
            return true;
        default:
            break;
        }
    }
    return QDialog::eventFilter(watched, event);
}

} // namespace pongocad::ui
