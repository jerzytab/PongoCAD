#include <pongocad/ui/DataSetsDialog.hpp>

#include "Translated.hpp"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <utility>

namespace pongocad::ui {

namespace {

namespace model = core::model;
using core::commands::EditedDataSet;

enum Column { kName, kKind, kChoices, kColumns };

/// In the order of DataKind.
constexpr std::array kKinds{"Text", "Number", "Date", "List", "Yes or no"};
constexpr QChar kSeparator{u';'};

std::vector<std::string> optionsFrom(const QString& text) {
    std::vector<std::string> out;
    for (const auto& part : text.split(kSeparator)) {
        auto option = part.simplified().toStdString();
        if (!option.empty() && !std::ranges::contains(out, option)) {
            out.push_back(std::move(option));
        }
    }
    return out;
}

QString shownOptions(const std::vector<std::string>& options) {
    QStringList parts;
    std::ranges::for_each(options, [&](const auto& option) { parts << QString::fromStdString(option); });
    return parts.join(QStringLiteral("; "));
}

/// The first of "Name", "Name 2"... that is not there yet.
std::string freeName(const QString& base, const auto& isTaken) {
    auto name = base.toStdString();
    for (int i = 2; isTaken(name); ++i) {
        name = QStringLiteral("%1 %2").arg(base).arg(i).toStdString();
    }
    return name;
}

} // namespace

DataSetsDialog::DataSetsDialog(const std::vector<model::DataSet>& sets, QWidget* parent) : QDialog{parent} {
    for (const auto& set : sets) {
        auto& edited = sets_.emplace_back(set, set.name);
        std::ranges::for_each(set.fields, [&](const auto& field) { edited.fieldsWere.emplace_back(field.name); });
    }
    setWindowTitle(tl("Data Sets"));
    resize(680, 400);
    auto* layout = new QVBoxLayout{this};
    auto* about = new QLabel{
        tl("A set is a list of fields to fill in for objects, e.g. the number and the owner of a plot. Give it to objects in Properties."), this
    };
    about->setWordWrap(true);
    layout->addWidget(about);

    auto* columns = new QHBoxLayout;
    layout->addLayout(columns, 1);
    const auto button = [this](QHBoxLayout* row, const char* name, const QString& text, auto action) {
        auto* made = new QPushButton{text, this};
        made->setObjectName(QLatin1String{name});
        made->setAutoDefault(false);
        connect(made, &QPushButton::clicked, this, action);
        row->addWidget(made);
        return made;
    };

    auto* left = new QVBoxLayout;
    columns->addLayout(left, 2);
    list_ = new QListWidget{this};
    list_->setObjectName(QStringLiteral("dataSets"));
    left->addWidget(list_, 1);
    auto* setButtons = new QHBoxLayout;
    left->addLayout(setButtons);
    button(setButtons, "dataSetAdd", tl("Add Set"), [this] { addSet(); });
    removeSet_ = button(setButtons, "dataSetRemove", tl("Delete"), [this] { removeSet(); });
    setButtons->addStretch();

    auto* right = new QVBoxLayout;
    columns->addLayout(right, 5);
    table_ = new QTableWidget{0, kColumns, this};
    table_->setObjectName(QStringLiteral("dataFields"));
    table_->setHorizontalHeaderLabels({tl("Field"), tl("Kind"), tl("Items of the list")});
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->verticalHeader()->hide();
    table_->setColumnWidth(kName, 150);
    table_->setColumnWidth(kKind, 110);
    table_->horizontalHeader()->setSectionResizeMode(kChoices, QHeaderView::Stretch);
    right->addWidget(table_, 1);
    auto* fieldButtons = new QHBoxLayout;
    right->addLayout(fieldButtons);
    addField_ = button(fieldButtons, "dataFieldAdd", tl("Add Field"), [this] { addField(); });
    removeField_ = button(fieldButtons, "dataFieldRemove", tl("Delete"), [this] { removeField(); });
    up_ = button(fieldButtons, "dataFieldUp", tl("Move Up"), [this] { moveField(-1); });
    down_ = button(fieldButtons, "dataFieldDown", tl("Move Down"), [this] { moveField(1); });
    fieldButtons->addStretch();

    message_ = new QLabel{this};
    message_->setObjectName(QStringLiteral("dataMessage"));
    message_->setWordWrap(true);
    layout->addWidget(message_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &DataSetsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(list_, &QListWidget::currentRowChanged, this, [this] {
        if (!filling_) {
            fillFields(0);
        }
    });
    connect(list_, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) { onSetRenamed(list_->row(item)); });
    connect(table_, &QTableWidget::cellChanged, this, &DataSetsDialog::onFieldEdited);
    connect(table_, &QTableWidget::itemSelectionChanged, this, &DataSetsDialog::refresh);
    fillSets(0);
}

EditedDataSet* DataSetsDialog::current() {
    const int row = list_->currentRow();
    return row >= 0 && std::cmp_less(row, sets_.size()) ? &sets_[static_cast<std::size_t>(row)] : nullptr;
}

QString DataSetsDialog::nameError(const std::string& name, bool taken) const {
    if (taken) {
        return tl("The name “%1” is there twice.").arg(QString::fromStdString(name));
    }
    return model::isValidDataName(name) ? QString{} : tl("Every set and field needs a name of up to 200 letters.");
}

QString DataSetsDialog::findError() {
    for (std::size_t i = 0; i < sets_.size(); ++i) {
        const auto& set = sets_[i].now;
        const auto show = [&](std::size_t field) {
            list_->setCurrentRow(static_cast<int>(i));
            table_->selectRow(static_cast<int>(field));
        };
        if (const auto error = nameError(set.name, std::ranges::count(sets_, set.name, [](const auto& s) { return s.now.name; }) > 1); !error.isEmpty()) {
            show(0);
            return error;
        }
        for (std::size_t j = 0; j < set.fields.size(); ++j) {
            const auto& field = set.fields[j];
            auto error = nameError(field.name, std::ranges::count(set.fields, field.name, &model::DataField::name) > 1);
            if (error.isEmpty() && field.kind == model::DataKind::Choice && field.options.empty()) {
                error = tl("Give the items of the list “%1”, with semicolons between them.").arg(QString::fromStdString(field.name));
            }
            if (!error.isEmpty()) {
                show(j);
                return error;
            }
        }
    }
    return {};
}

void DataSetsDialog::accept() {
    if (const auto error = findError(); !error.isEmpty()) {
        warn(error);
        return;
    }
    QDialog::accept();
}

void DataSetsDialog::addSet() {
    const auto taken = [&](const std::string& name) { return std::ranges::any_of(sets_, [&](const auto& s) { return s.now.name == name; }); };
    sets_.push_back({{freeName(tl("New set"), taken), {}}, std::nullopt, {}});
    fillSets(static_cast<int>(sets_.size()) - 1);
    list_->editItem(list_->currentItem());
}

void DataSetsDialog::removeSet() {
    if (const auto* set = current()) {
        const auto row = set - sets_.data();
        sets_.erase(sets_.begin() + row);
        fillSets(static_cast<int>(row));
    }
}

void DataSetsDialog::addField() {
    if (auto* set = current()) {
        const auto taken = [&](const std::string& name) { return set->now.find(name) != nullptr; };
        set->now.fields.push_back({freeName(tl("New field"), taken), model::DataKind::Text, {}});
        set->fieldsWere.emplace_back();
        fillFields(static_cast<int>(set->now.fields.size()) - 1);
        table_->editItem(table_->item(table_->currentRow(), kName));
    }
}

void DataSetsDialog::removeField() {
    auto* set = current();
    const int row = table_->currentRow();
    if (set != nullptr && row >= 0) {
        set->now.fields.erase(set->now.fields.begin() + row);
        set->fieldsWere.erase(set->fieldsWere.begin() + row);
        fillFields(row);
    }
}

void DataSetsDialog::moveField(int by) {
    auto* set = current();
    const int row = table_->currentRow();
    const int to = row + by;
    if (set != nullptr && row >= 0 && to >= 0 && std::cmp_less(to, set->now.fields.size())) {
        const auto a = static_cast<std::size_t>(row);
        const auto b = static_cast<std::size_t>(to);
        std::swap(set->now.fields[a], set->now.fields[b]);
        std::swap(set->fieldsWere[a], set->fieldsWere[b]);
        fillFields(to);
    }
}

void DataSetsDialog::onSetRenamed(int row) {
    if (!filling_ && row >= 0 && std::cmp_less(row, sets_.size())) {
        sets_[static_cast<std::size_t>(row)].now.name = list_->item(row)->text().simplified().toStdString();
        refresh();
    }
}

void DataSetsDialog::onFieldEdited(int row, int column) {
    auto* set = current();
    if (filling_ || set == nullptr || row < 0 || std::cmp_greater_equal(row, set->now.fields.size())) {
        return;
    }
    auto& field = set->now.fields[static_cast<std::size_t>(row)];
    const auto text = table_->item(row, column)->text();
    if (column == kName) {
        field.name = text.simplified().toStdString();
    } else if (column == kChoices) {
        field.options = optionsFrom(text);
    }
    refresh();
}

void DataSetsDialog::fillSets(int selected) {
    filling_ = true;
    list_->clear();
    for (const auto& set : sets_) {
        auto* item = new QListWidgetItem{QString::fromStdString(set.now.name), list_};
        item->setFlags(item->flags() | Qt::ItemIsEditable);
    }
    list_->setCurrentRow(std::min(selected, list_->count() - 1));
    filling_ = false;
    fillFields(0);
}

void DataSetsDialog::fillFields(int selected) {
    filling_ = true;
    table_->setRowCount(0);
    if (const auto* set = current()) {
        table_->setRowCount(static_cast<int>(set->now.fields.size()));
        for (int row = 0; row < table_->rowCount(); ++row) {
            const auto& field = set->now.fields[static_cast<std::size_t>(row)];
            table_->setItem(row, kName, new QTableWidgetItem{QString::fromStdString(field.name)});
            auto* kinds = new QComboBox{table_};
            std::ranges::for_each(kKinds, [&](const char* kind) { kinds->addItem(tl(kind)); });
            kinds->setCurrentIndex(static_cast<int>(field.kind));
            connect(kinds, &QComboBox::activated, this, [this, row](int kind) {
                if (auto* its = current()) {
                    its->now.fields[static_cast<std::size_t>(row)].kind = static_cast<model::DataKind>(kind);
                    // Not from within the signal of a box that goes away.
                    QMetaObject::invokeMethod(this, [this, row] { fillFields(row); }, Qt::QueuedConnection);
                }
            });
            table_->setCellWidget(row, kKind, kinds);
            auto* options = new QTableWidgetItem;
            if (field.kind == model::DataKind::Choice) {
                options->setText(shownOptions(field.options));
                options->setToolTip(tl("Items with semicolons between them, e.g. field; forest; house"));
            } else {
                options->setFlags(Qt::ItemIsSelectable);
            }
            table_->setItem(row, kChoices, options);
        }
        table_->selectRow(std::min(selected, table_->rowCount() - 1));
    }
    filling_ = false;
    refresh();
}

void DataSetsDialog::refresh() {
    const auto* set = current();
    const int row = table_->currentRow();
    removeSet_->setEnabled(set != nullptr);
    addField_->setEnabled(set != nullptr);
    removeField_->setEnabled(row >= 0);
    up_->setEnabled(row > 0);
    down_->setEnabled(row >= 0 && row + 1 < table_->rowCount());
    message_->setText(
        set == nullptr              ? tl("There are no sets yet. Add the first one.")
        : set->now.fields.empty() ? tl("Add the fields that this set is to have.")
                                    : tl("Double-click a name to change it.")
    );
}

void DataSetsDialog::warn(const QString& text) {
    message_->setText(text);
}

} // namespace pongocad::ui
