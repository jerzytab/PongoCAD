#include "RepeatsDialog.hpp"

#include "Translated.hpp"

#include <QEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <set>

namespace pongocad::ui {

namespace {

constexpr QSize kPicture{64, 48};

} // namespace

RepeatsDialog::RepeatsDialog(Drawing drawing, QWidget* parent) : QDialog{parent, Qt::Tool}, drawing_{std::move(drawing)} {
    setObjectName(QStringLiteral("repeatsDialog"));
    setWindowTitle(tl("Repeated Shapes"));
    resize(440, 440);
    auto* layout = new QVBoxLayout{this};
    auto* about = new QLabel{tl("Every ticked shape becomes a block, and inserts of it stand in all its places. Double-click a name to change it."), this};
    about->setWordWrap(true);
    layout->addWidget(about);

    list_ = new QTreeWidget{this};
    list_->setObjectName(QStringLiteral("repeats"));
    list_->setHeaderLabels({tl("Name of the block"), tl("Objects"), tl("Places")});
    list_->setRootIsDecorated(false);
    list_->setIconSize(kPicture);
    list_->setEditTriggers(QAbstractItemView::NoEditTriggers); // only the name; see below
    list_->header()->setStretchLastSection(false);
    list_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    list_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    layout->addWidget(list_, 1);

    summary_ = new QLabel{this};
    summary_->setObjectName(QStringLiteral("repeatsSummary"));
    summary_->setWordWrap(true);
    layout->addWidget(summary_);

    auto* buttons = new QHBoxLayout;
    replace_ = new QPushButton{tl("Replace with Blocks"), this};
    replace_->setObjectName(QStringLiteral("replaceRepeats"));
    replace_->setAutoDefault(false);
    auto* close = new QPushButton{tl("Close"), this};
    close->setAutoDefault(false);
    buttons->addStretch(1);
    buttons->addWidget(replace_);
    buttons->addWidget(close);
    layout->addLayout(buttons);

    connect(replace_, &QPushButton::clicked, this, &RepeatsDialog::replaceTicked);
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    connect(list_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* row, int column) {
        if (column == 0) {
            list_->editItem(row, 0);
        }
    });
    connect(list_, &QTreeWidget::itemChanged, this, [this] {
        if (!filling_) {
            updateSummary();
        }
    });
    connect(list_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* row) {
        if (!filling_ && row != nullptr) {
            const auto shown = repeats_[static_cast<std::size_t>(list_->indexOfTopLevelItem(row))];
            drawing_.show(shown);
        }
    });
    refresh();
}

void RepeatsDialog::changeEvent(QEvent* event) {
    QDialog::changeEvent(event);
    if (event->type() == QEvent::ActivationChange && isActiveWindow() && drawing_.state() != seen_) {
        refresh();
    }
}

void RepeatsDialog::refresh() {
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    repeats_ = drawing_.find();
    seen_ = drawing_.state();
    fill();
    QGuiApplication::restoreOverrideCursor();
}

void RepeatsDialog::fill() {
    filling_ = true;
    list_->clear();
    int number = 1;
    for (const auto& repeat : repeats_) {
        QString name;
        do {
            name = tl("Shape %1").arg(number++);
        } while (!drawing_.isNameFree(name));
        auto* row = new QTreeWidgetItem{list_, {name, QString::number(repeat.sample.size()), QString::number(repeat.copies.size() + 1)}};
        row->setFlags(row->flags() | Qt::ItemIsEditable | Qt::ItemIsUserCheckable);
        row->setCheckState(0, Qt::Checked);
        row->setIcon(0, QIcon{drawing_.picture(repeat, kPicture)});
    }
    filling_ = false;
    updateSummary();
}

void RepeatsDialog::updateSummary() {
    std::size_t before = 0;
    std::size_t after = 0;
    for (int i = 0; i < list_->topLevelItemCount(); ++i) {
        if (list_->topLevelItem(i)->checkState(0) == Qt::Checked) {
            const auto& repeat = repeats_[static_cast<std::size_t>(i)];
            after += repeat.copies.size() + 1;
            before += repeat.sample.size() * (repeat.copies.size() + 1);
        }
    }
    replace_->setEnabled(before > 0);
    if (repeats_.empty()) {
        summary_->setText(tl("No repeated shapes. To look for one that touches other objects, select it first and start the command again."));
    } else {
        summary_->setText(tl("%1 objects become %2 inserts.").arg(before).arg(after));
    }
}

void RepeatsDialog::replaceTicked() {
    std::vector<NamedRepeat> chosen;
    for (int i = 0; i < list_->topLevelItemCount(); ++i) {
        const auto* row = list_->topLevelItem(i);
        if (row->checkState(0) == Qt::Checked) {
            chosen.push_back({repeats_[static_cast<std::size_t>(i)], row->text(0).trimmed().toStdString()});
        }
    }
    if (drawing_.state() != seen_) { // what was found may be gone
        refresh();
        return;
    }
    if (const auto wrong = drawing_.replace(chosen); !wrong.isEmpty()) {
        summary_->setText(wrong);
        return;
    }
    refresh();
    if (repeats_.empty()) {
        close();
    }
}

} // namespace pongocad::ui
