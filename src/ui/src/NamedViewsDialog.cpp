#include <microcad/ui/NamedViewsDialog.hpp>

#include "Translated.hpp"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace microcad::ui {

namespace {

namespace model = core::model;

enum Column { kName, kSpace, kColumns };

} // namespace

NamedViewsDialog::NamedViewsDialog(
    std::vector<model::NamedView> views, model::NamedView now, std::function<QString(model::SpaceId)> nameOfSpace, QWidget* parent
)
    : QDialog{parent}, views_{std::move(views)}, now_{std::move(now)}, nameOfSpace_{std::move(nameOfSpace)} {
    setWindowTitle(tl("Named Views"));
    resize(480, 320);
    auto* layout = new QVBoxLayout{this};

    table_ = new QTableWidget{0, kColumns, this};
    table_->setObjectName(QStringLiteral("namedViews"));
    table_->setHorizontalHeaderLabels({tl("Name"), tl("Space")});
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    table_->verticalHeader()->hide();
    table_->horizontalHeader()->setSectionResizeMode(kName, QHeaderView::Stretch);
    table_->setColumnWidth(kSpace, 130);

    auto* side = new QVBoxLayout;
    const auto button = [&](const char* name, const QString& text, const QString& tip, auto action) {
        auto* b = new QPushButton{text, this};
        b->setObjectName(QLatin1String{name});
        b->setToolTip(tip);
        b->setAutoDefault(false);
        connect(b, &QPushButton::clicked, this, action);
        side->addWidget(b);
        return b;
    };
    button("viewNew", tl("New"), tl("Saves what is on the screen now as a new view"), &NamedViewsDialog::add);
    update_ = button("viewUpdate", tl("Update"), tl("Puts what is on the screen now in place of the selected view"), &NamedViewsDialog::replaceSelected);
    remove_ = button("viewRemove", tl("Delete"), tl("Deletes the selected view; the drawing does not change"), &NamedViewsDialog::remove);
    side->addStretch();
    auto* top = new QHBoxLayout;
    top->addWidget(table_, 1);
    top->addLayout(side);
    layout->addLayout(top, 1);

    message_ = new QLabel{this};
    message_->setObjectName(QStringLiteral("viewMessage"));
    layout->addWidget(message_);

    auto* buttons = new QDialogButtonBox{this};
    show_ = buttons->addButton(tl("Show View"), QDialogButtonBox::ActionRole);
    show_->setObjectName(QStringLiteral("viewShow"));
    show_->setDefault(true);
    connect(show_, &QPushButton::clicked, this, &NamedViewsDialog::choose);
    auto* close = buttons->addButton(tl("Close"), QDialogButtonBox::RejectRole);
    close->setAutoDefault(false);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(table_, &QTableWidget::itemSelectionChanged, this, &NamedViewsDialog::onSelectionChanged);
    connect(table_, &QTableWidget::cellChanged, this, &NamedViewsDialog::onEdited);
    fill(0);
}

std::optional<std::size_t> NamedViewsDialog::selected() const {
    const auto rows = table_->selectionModel()->selectedRows();
    return rows.isEmpty() ? std::nullopt : std::optional{rows_[static_cast<std::size_t>(rows.front().row())]};
}

bool NamedViewsDialog::isTaken(const QString& name, std::optional<std::size_t> except) const {
    for (std::size_t i = 0; i < views_.size(); ++i) {
        if (i != except && QString::fromStdString(views_[i].name).compare(name, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

void NamedViewsDialog::fill(std::optional<std::size_t> selected) {
    filling_ = true;
    rows_.clear();
    table_->setRowCount(0);
    int row = -1;
    for (std::size_t i = 0; i < views_.size(); ++i) {
        const auto space = nameOfSpace_(views_[i].space);
        if (space.isEmpty()) {
            continue;
        }
        const int at = table_->rowCount();
        rows_.push_back(i);
        table_->insertRow(at);
        table_->setItem(at, kName, new QTableWidgetItem{QString::fromStdString(views_[i].name)});
        auto* where = new QTableWidgetItem{space};
        where->setFlags(where->flags() & ~Qt::ItemIsEditable);
        table_->setItem(at, kSpace, where);
        row = selected && i <= *selected ? at : row;
    }
    filling_ = false;
    if (!rows_.empty()) {
        table_->selectRow(std::max(row, 0));
    }
    onSelectionChanged();
}

void NamedViewsDialog::onSelectionChanged() {
    const bool any = selected().has_value();
    update_->setEnabled(any);
    remove_->setEnabled(any);
    show_->setEnabled(any);
    message_->setText(
        rows_.empty() ? tl("The drawing has no saved views. “New” saves what is on the screen.") : tl("Double-click a name to change it.")
    );
}

void NamedViewsDialog::onEdited(int row, int column) {
    if (filling_ || column != kName || row < 0 || std::cmp_greater_equal(row, rows_.size())) {
        return;
    }
    const auto at = rows_[static_cast<std::size_t>(row)];
    const auto text = table_->item(row, column)->text().trimmed();
    if (text.isEmpty() || isTaken(text, at)) {
        filling_ = true;
        table_->item(row, column)->setText(QString::fromStdString(views_[at].name));
        filling_ = false;
        message_->setText(text.isEmpty() ? tl("A view needs a name.") : tl("View “%1” already exists.").arg(text));
        return;
    }
    views_[at].name = text.toStdString();
}

void NamedViewsDialog::add() {
    int number = 1;
    while (isTaken(tl("View %1").arg(number), std::nullopt)) {
        ++number;
    }
    auto view = now_;
    view.name = tl("View %1").arg(number).toStdString();
    views_.push_back(std::move(view));
    fill(views_.size() - 1);
    table_->setFocus();
    table_->editItem(table_->item(table_->rowCount() - 1, kName)); // to be named at once
}

void NamedViewsDialog::replaceSelected() {
    if (const auto at = selected()) {
        views_[*at].space = now_.space;
        views_[*at].area = now_.area;
        fill(at);
        message_->setText(tl("View “%1” is what is on the screen now.").arg(QString::fromStdString(views_[*at].name)));
    }
}

void NamedViewsDialog::remove() {
    if (const auto at = selected()) {
        views_.erase(views_.begin() + static_cast<std::ptrdiff_t>(*at));
        fill(at);
    }
}

void NamedViewsDialog::choose() {
    if (const auto at = selected()) {
        chosen_ = views_[*at];
        accept();
    }
}

} // namespace microcad::ui
