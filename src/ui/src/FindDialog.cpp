#include <pongocad/ui/Theme.hpp>

#include <pongocad/ui/FindDialog.hpp>

#include "Translated.hpp"

#include <QCheckBox>
#include <QColor>
#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace pongocad::ui {

namespace {

using core::commands::TextMatch;
using core::commands::TextPlace;

constexpr int kMostRows = 1000;

/// The words around the place, in one line.
QString partOf(const TextMatch& match) {
    constexpr qsizetype kBefore = 25;
    constexpr qsizetype kAfter = 60;
    const auto bytes = QByteArray::fromStdString(match.content);
    const auto from = static_cast<qsizetype>(match.from);
    QString before = QString::fromUtf8(bytes.first(from));
    QString rest = QString::fromUtf8(bytes.sliced(from));
    if (before.size() > kBefore) {
        before = QStringLiteral("…") + before.last(kBefore);
    }
    if (rest.size() > kAfter) {
        rest = rest.first(kAfter) + QStringLiteral("…");
    }
    return (before + rest).replace(u'\n', u' ');
}

} // namespace

FindDialog::FindDialog(Drawing drawing, QWidget* parent) : QDialog{parent, Qt::Tool}, drawing_{std::move(drawing)} {
    setObjectName(QStringLiteral("findDialog"));
    setWindowTitle(tl("Find and Replace"));
    resize(460, 420);
    auto* layout = new QVBoxLayout{this};

    auto* form = new QFormLayout;
    what_ = new QLineEdit{this};
    what_->setObjectName(QStringLiteral("findWhat"));
    what_->setClearButtonEnabled(true);
    form->addRow(tl("Find:"), what_);
    with_ = new QLineEdit{this};
    with_->setObjectName(QStringLiteral("replaceWith"));
    form->addRow(tl("Replace with:"), with_);
    layout->addLayout(form);

    auto* options = new QHBoxLayout;
    matchCase_ = new QCheckBox{tl("Match case"), this};
    matchCase_->setObjectName(QStringLiteral("matchCase"));
    wholeWords_ = new QCheckBox{tl("Whole words only"), this};
    wholeWords_->setObjectName(QStringLiteral("wholeWords"));
    wildcards_ = new QCheckBox{tl("Wildcards"), this};
    wildcards_->setObjectName(QStringLiteral("wildcards"));
    wildcards_->setToolTip(tl("* stands for any characters, ? for one character, # for one digit. DN* finds DN50 and DN100."));
    options->addWidget(matchCase_);
    options->addWidget(wholeWords_);
    options->addWidget(wildcards_);
    options->addStretch(1);
    layout->addLayout(options);
    onlySelected_ = new QCheckBox{this};
    onlySelected_->setObjectName(QStringLiteral("onlySelected"));
    layout->addWidget(onlySelected_);
    setScope({});

    list_ = new QTreeWidget{this};
    list_->setObjectName(QStringLiteral("found"));
    list_->setHeaderLabels({tl("Text"), tl("Kind"), tl("Space")});
    list_->setRootIsDecorated(false);
    list_->setUniformRowHeights(true);
    list_->header()->setStretchLastSection(false);
    list_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    list_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    layout->addWidget(list_, 1);

    summary_ = new QLabel{this};
    summary_->setObjectName(QStringLiteral("findSummary"));
    summary_->setWordWrap(true);
    layout->addWidget(summary_);

    auto* buttons = new QHBoxLayout;
    const auto addButton = [&](const QString& text, const char* name, void (FindDialog::*act)()) {
        auto* button = new QPushButton{text, this};
        button->setObjectName(QLatin1String{name});
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, act);
        buttons->addWidget(button);
        return button;
    };
    next_ = addButton(tl("Next"), "findNext", &FindDialog::next);
    replace_ = addButton(tl("Replace"), "replaceOne", &FindDialog::replaceCurrent);
    replaceAll_ = addButton(tl("Replace All"), "replaceAll", &FindDialog::replaceAll);
    buttons->addStretch(1);
    connect(addButton(tl("Close"), "closeFind", &FindDialog::updateButtons), &QPushButton::clicked, this, &QDialog::close);
    layout->addLayout(buttons);

    connect(what_, &QLineEdit::textChanged, this, &FindDialog::refresh);
    connect(what_, &QLineEdit::returnPressed, this, &FindDialog::next);
    connect(with_, &QLineEdit::returnPressed, this, &FindDialog::replaceCurrent);
    connect(matchCase_, &QCheckBox::toggled, this, &FindDialog::refresh);
    connect(wholeWords_, &QCheckBox::toggled, this, &FindDialog::refresh);
    connect(wildcards_, &QCheckBox::toggled, this, &FindDialog::refresh);
    connect(onlySelected_, &QCheckBox::toggled, this, &FindDialog::refresh);
    connect(list_, &QTreeWidget::currentItemChanged, this, [this] {
        if (!filling_ && currentRow() >= 0) {
            const auto match = matches_[static_cast<std::size_t>(currentRow())];
            shown_ = match.entity;
            drawing_.show(match);
        }
        updateButtons();
    });
    refresh();
}

void FindDialog::startTyping() {
    what_->setFocus();
    what_->selectAll();
}

void FindDialog::changeEvent(QEvent* event) {
    QDialog::changeEvent(event);
    if (event->type() == QEvent::ActivationChange && isActiveWindow() && drawing_.state() != seen_) {
        refresh();
    }
}

void FindDialog::hideEvent(QHideEvent* event) {
    QDialog::hideEvent(event);
    onlySelected_->setChecked(false); // or the next search would miss places
}

void FindDialog::setScope(std::vector<core::model::EntityId> ids) {
    scope_ = std::move(ids);
    onlySelected_->setText(tl("Only the selected objects (%1)").arg(scope_.size()));
    onlySelected_->setEnabled(!scope_.empty());
}

void FindDialog::setSelected(std::span<const core::model::EntityId> ids) {
    if (drawing_.state().first != seen_.first) {
        refresh(); // another drawing
    }
    if (shown_ && ids.size() == 1 && ids.front() == *shown_) {
        return;
    }
    shown_.reset();
    if (std::ranges::equal(ids, scope_) || (ids.empty() && onlySelected_->isChecked())) {
        return;
    }
    setScope({ids.begin(), ids.end()});
    if (onlySelected_->isChecked()) {
        refresh();
    }
}

int FindDialog::currentRow() const {
    return list_->indexOfTopLevelItem(list_->currentItem());
}

void FindDialog::choose(int row) {
    list_->setCurrentItem(list_->topLevelItem(row));
}

void FindDialog::refresh() {
    if (drawing_.state().first != seen_.first) { // these are objects of another drawing
        const QSignalBlocker quiet{onlySelected_};
        onlySelected_->setChecked(false);
        shown_.reset();
        setScope({});
    }
    matches_ = drawing_.find({
        .text = what_->text().toStdString(), .matchCase = matchCase_->isChecked(), .wholeWords = wholeWords_->isChecked(),
        .wildcards = wildcards_->isChecked(), .within = onlySelected_->isChecked() ? std::optional{scope_} : std::nullopt
    });
    seen_ = drawing_.state();
    fill();
    updateButtons();
}

QString FindDialog::placeOf(const TextMatch& match) const {
    switch (match.place) {
        case TextPlace::Text: return tl("Text");
        case TextPlace::TableCell: return tl("Table");
        case TextPlace::Dimension: return tl("Dimension");
        case TextPlace::Leader: return tl("Leader");
        case TextPlace::Attribute: return tl("Attribute");
        case TextPlace::Block: return tl("Block");
    }
    return {};
}

void FindDialog::fill() {
    filling_ = true;
    list_->clear();
    QList<QTreeWidgetItem*> rows;
    for (const auto& match : matches_) {
        if (rows.size() == kMostRows) {
            break;
        }
        rows << new QTreeWidgetItem{{partOf(match), placeOf(match), drawing_.nameOfSpace(match.space)}};
        if (!match.replaceable) {
            rows.back()->setForeground(0, QColor{Shade{0xff6f737a}}); // like what is greyed out
            rows.back()->setToolTip(0, tl("This cannot be replaced here: it is calculated, inside a block or on a locked layer."));
        }
    }
    list_->addTopLevelItems(rows);
    filling_ = false;

    const auto fixed = std::ranges::count(matches_, false, &TextMatch::replaceable);
    if (what_->text().isEmpty()) {
        summary_->setText(tl("Looks through texts, tables, dimensions, leaders and blocks, in the model and in all layouts."));
    } else if (matches_.empty()) {
        summary_->setText(tl("Nothing found."));
    } else if (fixed == 0) {
        summary_->setText(tl("Found: %1").arg(matches_.size()));
    } else {
        summary_->setText(tl("Found: %1, of which %2 cannot be replaced").arg(matches_.size()).arg(fixed));
    }
}

void FindDialog::updateButtons() {
    const int row = currentRow();
    next_->setEnabled(!matches_.empty());
    const bool any = std::ranges::any_of(matches_, &TextMatch::replaceable);
    replace_->setEnabled(any && (row < 0 || matches_[static_cast<std::size_t>(row)].replaceable));
    replaceAll_->setEnabled(any);
}

void FindDialog::next() {
    if (drawing_.state() != seen_) {
        refresh();
    }
    if (const int rows = list_->topLevelItemCount(); rows > 0) {
        choose((currentRow() + 1) % rows);
    }
}

void FindDialog::replaceCurrent() {
    const int row = currentRow();
    if (row < 0 || drawing_.state() != seen_) {
        next(); // first to be seen
        return;
    }
    const auto match = matches_[static_cast<std::size_t>(row)];
    if (!match.replaceable) {
        return;
    }
    const auto with = with_->text().toStdString();
    drawing_.replace(std::span{&match, 1}, with);
    refresh();
    // What was put there may have the text again: "door" in "front door".
    const auto after = std::find_if_not(matches_.begin() + std::min<std::ptrdiff_t>(row, std::ssize(matches_)), matches_.end(), [&](const TextMatch& next) {
        return next.isSamePart(match) && next.from >= match.from && next.from < match.from + with.size();
    });
    if (const int rows = list_->topLevelItemCount(); rows > 0) {
        choose(static_cast<int>(after - matches_.begin()) % rows);
    }
}

void FindDialog::replaceAll() {
    if (drawing_.state() != seen_) {
        refresh();
    }
    const auto count = std::ranges::count(matches_, true, &TextMatch::replaceable);
    drawing_.replace(matches_, with_->text().toStdString());
    refresh();
    summary_->setText(tl("Replaced: %1. UNDO brings the old texts back.").arg(count));
}

} // namespace pongocad::ui
