#include <pongocad/ui/CompareDialog.hpp>

#include "DifferenceList.hpp"
#include "Translated.hpp"

#include <QComboBox>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <chrono>
#include <iterator>
#include <set>
#include <utility>
#include <variant>

namespace pongocad::ui {

namespace {

using core::commands::Difference;
namespace geo = core::geometry;

} // namespace

CompareDialog::CompareDialog(Drawing drawing, QWidget* parent) : QDialog{parent, Qt::Tool}, drawing_{std::move(drawing)} {
    setObjectName(QStringLiteral("compareDialog"));
    setWindowTitle(tl("Compare Drawings"));
    resize(560, 480);
    auto* layout = new QVBoxLayout{this};

    auto* form = new QFormLayout;
    auto* file = new QHBoxLayout;
    name_ = new QLabel{this};
    name_->setObjectName(QStringLiteral("comparedName"));
    name_->setTextFormat(Qt::PlainText);
    file->addWidget(name_, 1);
    auto* choose = new QPushButton{tl("Choose File..."), this};
    choose->setObjectName(QStringLiteral("chooseCompared"));
    choose->setAutoDefault(false);
    file->addWidget(choose);
    form->addRow(tl("Compared with:"), file);
    age_ = new QComboBox{this};
    age_->setObjectName(QStringLiteral("comparedAge"));
    age_->addItems({tl("newer than this drawing"), tl("older than this drawing")});
    age_->setToolTip(tl("Decides what counts as added and what as removed."));
    form->addRow(tl("That file is:"), age_);
    layout->addLayout(form);

    list_ = new QTreeWidget{this};
    list_->setObjectName(QStringLiteral("differences"));
    setUpDifferences(*list_);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    layout->addWidget(list_, 1);

    summary_ = new QLabel{this};
    summary_->setObjectName(QStringLiteral("compareSummary"));
    summary_->setWordWrap(true);
    layout->addWidget(summary_);

    auto* buttons = new QHBoxLayout;
    const auto addButton = [&](const QString& text, const char* name) {
        auto* button = new QPushButton{text, this};
        button->setObjectName(QLatin1String{name});
        button->setAutoDefault(false);
        buttons->addWidget(button);
        return button;
    };
    take_ = addButton({}, "takeSelected");
    takeAll_ = addButton({}, "takeAll");
    buttons->addStretch(1);
    auto* close = addButton(tl("Close"), "closeCompare");
    layout->addLayout(buttons);

    wait_ = new QTimer{this}; // comparing takes a while in large drawings
    wait_->setSingleShot(true);
    wait_->setInterval(std::chrono::milliseconds{300});

    connect(wait_, &QTimer::timeout, this, &CompareDialog::refresh);
    connect(choose, &QPushButton::clicked, this, [this] { drawing_.chooseOther(); });
    connect(age_, &QComboBox::currentIndexChanged, this, [this] {
        fill();
        showLook();
    });
    connect(take_, &QPushButton::clicked, this, &CompareDialog::takeSelected);
    connect(takeAll_, &QPushButton::clicked, this, &CompareDialog::takeAll);
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    connect(list_, &QTreeWidget::itemSelectionChanged, this, &CompareDialog::updateButtons);
    connect(list_, &QTreeWidget::currentItemChanged, this, [this](const QTreeWidgetItem* row) {
        const auto at = row != nullptr && !filling_ ? row->data(0, kChangeRole) : QVariant{};
        if (at.isValid()) {
            drawing_.show(comparison_.changes[static_cast<std::size_t>(at.toInt())]);
        }
    });
}

void CompareDialog::compareWith(Other other) {
    other_ = std::move(other);
    number_ = drawing_.number();
    name_->setText(other_->name);
    {
        const QSignalBlocker quiet{age_};
        age_->setCurrentIndex(other_->newer ? 0 : 1);
    }
    refresh();
}

void CompareDialog::drawingChanged() {
    if (!isVisible() || !other_) {
        return;
    }
    if (drawing_.number() != number_) {
        close();
        return;
    }
    wait_->start();
}

void CompareDialog::hideEvent(QHideEvent* event) {
    QDialog::hideEvent(event);
    if (!event->spontaneous()) { // closed, not only minimized
        wait_->stop();
        drawing_.look(std::nullopt);
        other_.reset();
        comparison_ = {};
    }
}

void CompareDialog::refresh() {
    wait_->stop();
    if (!other_) {
        return;
    }
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    comparison_ = core::commands::compareDrawings(drawing_.document(), other_->document);
    QGuiApplication::restoreOverrideCursor();
    fill();
    showLook();
}

bool CompareDialog::isNewer() const { return age_->currentIndex() == 0; }

void CompareDialog::fill() {
    filling_ = true;
    fillDifferences(*list_, {
        .here = drawing_.document(),
        .comparison = comparison_,
        .otherIsNewer = isNewer(),
        .length = drawing_.length,
        .nameOfSpace = drawing_.nameOfSpace,
    });
    filling_ = false;
    summary_->setText(summary());
    take_->setText(isNewer() ? tl("Take Over Selected") : tl("Restore Selected"));
    takeAll_->setText(isNewer() ? tl("Take Over All") : tl("Restore All"));
    const QString about = isNewer() ? tl("Makes the changes of that file in this drawing.") : tl("Brings back what is in that file.");
    take_->setToolTip(about);
    takeAll_->setToolTip(about);
    updateButtons();
}

QString CompareDialog::summary() const {
    QStringList lines;
    lines << (comparison_.changes.empty() ? tl("The objects of both drawings are the same.")
                                          : tl("Differences: %1. Click one to see it in the drawing.").arg(comparison_.changes.size()));
    lines << otherDifferences(comparison_);
    return lines.join(QLatin1Char{'\n'});
}

void CompareDialog::showLook() {
    ComparedLook look{.other = comparison_.other, .otherIsNewer = isNewer()};
    for (const auto& change : comparison_.changes) {
        const bool changed = change.kind == Difference::Changed;
        const auto* mine = changed && change.shape ? drawing_.document().findEntity(change.here) : nullptr;
        if (mine != nullptr && std::holds_alternative<geo::Text>(mine->geometry)) { // two texts in one place could not be read
            if (isNewer()) {
                look.changedThere.push_back(change.there);
            } else {
                look.changedHere.push_back(change.here);
            }
            continue;
        }
        if (change.here.value != 0) {
            (changed ? look.changedHere : look.onlyHere).push_back(change.here);
        }
        if (change.there.value != 0) {
            (changed ? look.changedThere : look.onlyThere).push_back(change.there);
        }
    }
    drawing_.look(std::move(look));
}

void CompareDialog::takeSelected() {
    std::set<std::size_t> chosen;
    for (const auto* row : list_->selectedItems()) {
        if (const auto at = row->data(0, kChangeRole); at.isValid()) {
            chosen.insert(static_cast<std::size_t>(at.toInt()));
            continue;
        }
        const auto kind = static_cast<Difference>(row->data(0, kDifferenceRole).toInt());
        for (std::size_t i = 0; i < comparison_.changes.size(); ++i) {
            if (comparison_.changes[i].kind == kind) {
                chosen.insert(i);
            }
        }
    }
    std::vector<Change> changes;
    std::ranges::transform(chosen, std::back_inserter(changes), [&](std::size_t at) { return comparison_.changes[at]; });
    take(changes);
}

void CompareDialog::takeAll() { take(std::vector{comparison_.changes}); }

void CompareDialog::take(std::span<const Change> chosen) {
    if (wait_->isActive()) {
        refresh(); // what was chosen may not be there any more
        return;
    }
    drawing_.takeOver(comparison_, chosen);
    refresh();
}

void CompareDialog::updateButtons() {
    const bool any = std::ranges::any_of(comparison_.changes, [](const Change& change) { return !change.locked; });
    take_->setEnabled(any && !list_->selectedItems().isEmpty());
    takeAll_->setEnabled(any);
}

} // namespace pongocad::ui
