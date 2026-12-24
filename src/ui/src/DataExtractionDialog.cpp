#include <microcad/ui/DataExtractionDialog.hpp>

#include "Translated.hpp"

#include <microcad/core/model/Units.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace microcad::ui {

using Role = tools::DataColumn::Role;
using Kind = tools::DataOptions::Kind;

DataExtractionDialog::DataExtractionDialog(
    const core::model::Document& document, std::span<const core::model::EntityId> selection, QWidget* parent
)
    : QDialog{parent}, document_{document} {
    for (const auto& entity : document.entities()) {
        if (entity.space == document.currentSpace()) {
            all_.push_back(&entity);
            if (std::ranges::contains(selection, entity.id)) {
                selected_.push_back(&entity);
            }
        }
    }
    setWindowTitle(tl("Data Extraction"));
    resize(620, 560);
    auto* layout = new QVBoxLayout{this};
    auto* form = new QFormLayout;
    kind_ = new QComboBox{this};
    kind_->setObjectName(QStringLiteral("dataKind"));
    kind_->addItem(tl("Blocks: how many of each"), static_cast<int>(Kind::Blocks));
    kind_->addItem(tl("Lengths and areas by layers"), static_cast<int>(Kind::Quantities));
    form->addRow(tl("List:"), kind_);
    const auto addBox = [&](const char* name, const QString& text, bool on, const QString& toolTip = {}) {
        auto* box = new QCheckBox{text, this};
        box->setObjectName(QLatin1String{name});
        box->setChecked(on);
        box->setToolTip(toolTip);
        form->addRow(QString{}, box);
        connect(box, &QCheckBox::toggled, this, &DataExtractionDialog::refresh);
        return box;
    };
    onlySelected_ = addBox("dataSelected", tl("Only the selected objects (%1)").arg(selected_.size()), !selected_.empty());
    onlySelected_->setEnabled(!selected_.empty());
    values_ = addBox(
        "dataValues", tl("With attributes and sizes"), true, tl("Blocks with other attributes or sizes get rows of their own")
    );
    layers_ = addBox("dataLayers", tl("Each layer separately"), false);
    objects_ = addBox("dataObjects", tl("Each kind of objects separately"), true);
    const double millimetres = core::model::insertUnits()[static_cast<std::size_t>(document.units().insertUnit)].millimetres;
    meters_ = addBox(
        "dataMeters", tl("In meters and square meters"), millimetres > 0.0, tl("Otherwise in the units of the drawing")
    );
    meters_->setEnabled(millimetres > 0.0);
    total_ = addBox(
        "dataTotal", tl("Total in the last row"), true, tl("An area with a hatch in it counts twice: as an outline and as a hatch")
    );
    decimals_ = new QSpinBox{this};
    decimals_->setObjectName(QStringLiteral("dataDecimals"));
    decimals_->setRange(0, 8);
    decimals_->setValue(2);
    form->addRow(tl("Decimal places:"), decimals_);
    layout->addLayout(form);

    preview_ = new QTableWidget{this};
    preview_->setObjectName(QStringLiteral("dataPreview"));
    preview_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    preview_->setSelectionMode(QAbstractItemView::NoSelection);
    preview_->verticalHeader()->hide();
    layout->addWidget(preview_, 1);
    message_ = new QLabel{this};
    message_->setObjectName(QStringLiteral("dataMessage"));
    message_->setWordWrap(true);
    layout->addWidget(message_);

    auto* buttons = new QDialogButtonBox{this};
    insert_ = buttons->addButton(tl("Insert Table"), QDialogButtonBox::AcceptRole);
    insert_->setObjectName(QStringLiteral("dataInsert"));
    save_ = buttons->addButton(tl("Save CSV File..."), QDialogButtonBox::ActionRole);
    save_->setObjectName(QStringLiteral("dataSave"));
    save_->setToolTip(tl("Opens in Excel and other spreadsheets"));
    buttons->addButton(tl("Cancel"), QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(save_, &QPushButton::clicked, this, [this] { done(kSaveFile); });
    layout->addWidget(buttons);

    connect(kind_, &QComboBox::currentIndexChanged, this, &DataExtractionDialog::refresh);
    connect(decimals_, &QSpinBox::valueChanged, this, &DataExtractionDialog::refresh);
    refresh();
}

QString DataExtractionDialog::nameOf(const tools::DataColumn& column) const {
    switch (column.role) {
        case Role::Block: return tl("Block");
        case Role::Layer: return tl("Layer");
        case Role::Value: return QString::fromStdString(column.name);
        case Role::Object: return tl("Object");
        case Role::Count: return tl("Quantity");
        case Role::Length: return meters_->isChecked() ? tl("Length [m]") : tl("Length");
        case Role::Area: return meters_->isChecked() ? tl("Area [m²]") : tl("Area");
    }
    return {};
}

std::string DataExtractionDialog::textOf(const tools::DataColumn& column, const tools::DataCell& cell) const {
    if (const auto* text = std::get_if<std::string>(&cell)) {
        return column.role == Role::Object ? tl(*text).toStdString() : *text;
    }
    const auto* number = std::get_if<double>(&cell);
    return number != nullptr ? tools::dataNumber(*number, decimals_->value(), document_.currentTableStyle().decimalSeparator)
                             : std::string{};
}

void DataExtractionDialog::refresh() {
    tools::DataOptions options;
    options.kind = static_cast<Kind>(kind_->currentData().toInt());
    const bool blocks = options.kind == Kind::Blocks;
    values_->setVisible(blocks);
    layers_->setVisible(blocks);
    objects_->setVisible(!blocks);
    meters_->setVisible(!blocks);
    options.layers = layers_->isChecked();
    options.values = values_->isChecked();
    options.objects = objects_->isChecked();
    options.total = total_->isChecked();
    if (meters_->isChecked()) {
        options.unit = core::model::insertUnits()[static_cast<std::size_t>(document_.units().insertUnit)].millimetres / 1000.0;
    }
    const auto sheet = tools::extractData(document_, onlySelected_->isChecked() ? selected_ : all_, options);

    texts_ = {};
    for (const auto& column : sheet.columns) {
        texts_.names.push_back(nameOf(column).toStdString());
    }
    for (const auto& row : sheet.rows) {
        auto& cells = texts_.rows.emplace_back();
        for (std::size_t i = 0; i < row.size(); ++i) {
            cells.push_back(textOf(sheet.columns[i], row[i]));
        }
    }
    if (sheet.total) {
        texts_.rows.back().front() = tl("Total").toStdString();
    }

    preview_->clear();
    preview_->setColumnCount(static_cast<int>(texts_.names.size()));
    preview_->setRowCount(static_cast<int>(texts_.rows.size()));
    for (int column = 0; column < preview_->columnCount(); ++column) {
        preview_->setHorizontalHeaderItem(
            column, new QTableWidgetItem{QString::fromStdString(texts_.names[static_cast<std::size_t>(column)])}
        );
        for (int row = 0; row < preview_->rowCount(); ++row) {
            const auto& cell = texts_.rows[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)];
            preview_->setItem(row, column, new QTableWidgetItem{QString::fromStdString(cell)});
        }
    }
    preview_->resizeColumnsToContents();
    const bool any = !texts_.rows.empty();
    message_->setText(
        any ? tl("The list tells how things are now. After changes in the drawing make a new one.")
            : tl("There is nothing to list here.")
    );
    insert_->setEnabled(any);
    save_->setEnabled(any);
}

core::geometry::Table DataExtractionDialog::table(double textHeight) const {
    const auto& style = document_.currentTableStyle();
    const bool blocks = static_cast<Kind>(kind_->currentData().toInt()) == Kind::Blocks;
    const auto title = blocks ? tl("List of blocks") : tl("Lengths and areas");
    return tools::dataTable(texts_, title.toStdString(), style, textHeight / style.dataHeight);
}

std::string DataExtractionDialog::csv() const {
    return tools::dataCsv(texts_, document_.currentTableStyle().decimalSeparator);
}

} // namespace microcad::ui
