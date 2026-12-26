#include <pongocad/ui/GroupsDialog.hpp>

#include "Translated.hpp"

#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Names.hpp>

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

namespace {

namespace model = core::model;

enum Column { kName, kDescription, kObjects, kColumns };

} // namespace

GroupsDialog::GroupsDialog(const model::Document& document, Use use, QWidget* parent) : QDialog{parent}, use_{use} {
    for (auto& group : model::groupsOf(document)) {
        const bool isHere = std::ranges::any_of(group.objects, [&](auto id) { return document.findEntity(id)->space == document.currentSpace(); });
        auto now = *group.group;
        groups_.push_back({std::move(group), std::move(now), isHere});
    }
    setWindowTitle(tl("Groups"));
    resize(520, 320);
    auto* layout = new QVBoxLayout{this};

    table_ = new QTableWidget{0, kColumns, this};
    table_->setObjectName(QStringLiteral("groups"));
    table_->setHorizontalHeaderLabels({tl("Name"), tl("Description"), tl("Objects")});
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->verticalHeader()->hide();
    table_->horizontalHeader()->setSectionResizeMode(kDescription, QHeaderView::Stretch);
    table_->setColumnWidth(kName, 170);
    table_->setColumnWidth(kObjects, 80);
    layout->addWidget(table_, 1);

    message_ = new QLabel{this};
    message_->setObjectName(QStringLiteral("groupMessage"));
    message_->setWordWrap(true);
    layout->addWidget(message_);

    auto* buttons = new QDialogButtonBox{this};
    if (use == Use::Edit) {
        table_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
        connect(table_, &QTableWidget::cellChanged, this, &GroupsDialog::onEdited);
        takeApart_ = buttons->addButton(tl("Take Apart"), QDialogButtonBox::ActionRole);
        takeApart_->setObjectName(QStringLiteral("groupTakeApart"));
        takeApart_->setToolTip(tl("Takes the selected group apart; its objects stay"));
        takeApart_->setAutoDefault(false);
        connect(takeApart_, &QPushButton::clicked, this, &GroupsDialog::takeApart);
    } else {
        table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        connect(table_, &QTableWidget::cellDoubleClicked, this, &GroupsDialog::choose);
    }
    select_ = buttons->addButton(tl("Select"), QDialogButtonBox::ActionRole);
    select_->setObjectName(QStringLiteral("groupSelect"));
    select_->setToolTip(tl("Selects the objects of the group in the drawing"));
    select_->setDefault(true);
    connect(select_, &QPushButton::clicked, this, &GroupsDialog::choose);
    auto* close = buttons->addButton(tl("Close"), QDialogButtonBox::RejectRole);
    close->setAutoDefault(false);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(table_, &QTableWidget::itemSelectionChanged, this, &GroupsDialog::onSelectionChanged);
    fill(0);
}

std::vector<core::commands::GroupChange> GroupsDialog::changes() const {
    std::vector<core::commands::GroupChange> out;
    for (const auto& group : groups_) {
        if (group.takenApart) {
            out.push_back({group.was.group, nullptr});
        } else if (group.now != *group.was.group) {
            out.push_back({group.was.group, std::make_shared<const model::ObjectGroup>(group.now)});
        }
    }
    return out;
}

std::optional<std::size_t> GroupsDialog::selected() const {
    const auto rows = table_->selectionModel()->selectedRows();
    return rows.isEmpty() ? std::nullopt : std::optional{rows_[static_cast<std::size_t>(rows.front().row())]};
}

bool GroupsDialog::isTaken(const std::string& name, std::size_t except) const {
    for (std::size_t i = 0; i < groups_.size(); ++i) { // those of other spaces too
        if (i != except && !groups_[i].takenApart && model::sameName(groups_[i].now.name, name)) {
            return true;
        }
    }
    return false;
}

void GroupsDialog::fill(std::size_t selected) {
    filling_ = true;
    rows_.clear();
    table_->setRowCount(0);
    int row = 0;
    for (std::size_t i = 0; i < groups_.size(); ++i) {
        const auto& group = groups_[i];
        if (!group.isHere || group.takenApart) {
            continue;
        }
        const int at = table_->rowCount();
        rows_.push_back(i);
        table_->insertRow(at);
        auto* name = new QTableWidgetItem{QString::fromStdString(group.now.name)};
        if (group.now.name.empty() && use_ == Use::ChooseOnly) {
            name->setText(tl("Unnamed"));
        }
        table_->setItem(at, kName, name);
        table_->setItem(at, kDescription, new QTableWidgetItem{QString::fromStdString(group.now.description)});
        auto* count = new QTableWidgetItem{QString::number(group.was.objects.size())};
        count->setFlags(count->flags() & ~Qt::ItemIsEditable);
        count->setTextAlignment(Qt::AlignCenter);
        table_->setItem(at, kObjects, count);
        row = i <= selected ? at : row;
    }
    filling_ = false;
    if (!rows_.empty()) {
        table_->selectRow(row);
    }
    onSelectionChanged();
}

void GroupsDialog::onSelectionChanged() {
    const bool any = selected().has_value();
    select_->setEnabled(any);
    if (takeApart_ != nullptr) {
        takeApart_->setEnabled(any);
    }
    if (rows_.empty()) {
        message_->setText(tl("There are no groups here. The Group command makes them."));
    } else {
        message_->setText(use_ == Use::Edit ? tl("Double-click a name or a description to change it.") : QString{});
    }
}

void GroupsDialog::onEdited(int row, int column) {
    if (filling_ || column == kObjects || row < 0 || std::cmp_greater_equal(row, rows_.size())) {
        return;
    }
    const auto at = rows_[static_cast<std::size_t>(row)];
    auto& group = groups_[at].now;
    const auto text = table_->item(row, column)->text().trimmed();
    const auto typed = text.toStdString();
    if (column == kDescription) {
        group.description = typed;
        return;
    }
    const bool wrong = !typed.empty() && !model::isValidBlockName(typed);
    if (wrong || (!typed.empty() && isTaken(typed, at))) {
        filling_ = true;
        table_->item(row, column)->setText(QString::fromStdString(group.name));
        filling_ = false;
        message_->setText(
            wrong ? tl("A name cannot have the characters %1").arg(QStringLiteral("< > / \\ \" : ; ? * | , = `"))
                  : tl("Group “%1” already exists.").arg(text)
        );
        return;
    }
    group.name = typed;
}

void GroupsDialog::takeApart() {
    if (const auto at = selected()) {
        groups_[*at].takenApart = true;
        fill(*at);
    }
}

void GroupsDialog::choose() {
    if (const auto at = selected()) {
        chosen_ = groups_[*at].was.objects;
        accept();
    }
}

} // namespace pongocad::ui
