#include <microcad/ui/LinetypeDialog.hpp>

#include "LineStyleWidgets.hpp"
#include "Translated.hpp"

#include <microcad/core/geometry/Tolerance.hpp>

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace microcad::ui {

LinetypeDialog::LinetypeDialog(const core::model::Document& document, QWidget* parent)
    : QDialog{parent}
    , initial_{document.lineSettings()} {
    setWindowTitle(tl("Linetypes"));
    resize(520, 420);
    auto* layout = new QVBoxLayout{this};

    table_ = new QTableWidget{0, 2, this};
    table_->setObjectName(QStringLiteral("linetypeTable"));
    table_->setHorizontalHeaderLabels({tl("Linetype"), tl("Description")});
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table_->verticalHeader()->hide();
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setIconSize(QSize{44, 14});
    connect(table_, &QTableWidget::cellDoubleClicked, this, &QDialog::accept);
    layout->addWidget(table_, 1);
    fill(document, initial_.linetype);
    auto* load = new QPushButton{tl("Load from File...")};
    load->setObjectName(QStringLiteral("linetypeLoad"));
    load->setToolTip(tl("Adds linetypes from an AutoCAD .lin file to this drawing"));
    load->setAutoDefault(false);
    connect(load, &QPushButton::clicked, this, &LinetypeDialog::loadRequested);
    layout->addWidget(load, 0, Qt::AlignLeft);

    auto* form = new QFormLayout;
    scale_ = new QDoubleSpinBox{this};
    scale_->setObjectName(QStringLiteral("linetypeScale"));
    scale_->setDecimals(4);
    scale_->setRange(0.0001, 1'000'000.0);
    scale_->setValue(initial_.linetypeScale);
    scale_->setToolTip(tl("A larger scale lengthens dashes and gaps in all objects of the drawing"));
    form->addRow(tl("Global pattern scale:"), scale_);
    layout->addLayout(form);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void LinetypeDialog::fill(const core::model::Document& document, core::model::LinetypeId choose) {
    table_->setRowCount(0);
    const auto addRow = [this, choose](const core::model::Linetype& linetype, const QString& name, const QString& description) {
        const int row = table_->rowCount();
        table_->insertRow(row);
        auto* item = new QTableWidgetItem{linetypeIcon(linetype), name};
        item->setData(Qt::UserRole, linetype.id.value);
        table_->setItem(row, 0, item);
        table_->setItem(row, 1, new QTableWidgetItem{description});
        if (linetype.id == choose) {
            table_->setCurrentCell(row, 0);
        }
    };
    addRow({}, tl("ByLayer"), tl("The one of the layer of the object"));
    for (const auto& linetype : document.linetypes()) {
        addRow(linetype, QString::fromStdString(linetype.name), QString::fromStdString(linetype.description));
    }
}

void LinetypeDialog::refresh(const core::model::Document& document, const std::string& choose) {
    const auto* chosen = document.findLinetypeByName(choose);
    fill(document, chosen != nullptr ? chosen->id : settings().linetype);
}

core::model::LineSettings LinetypeDialog::settings() const {
    auto settings = initial_;
    if (const auto* item = table_->item(table_->currentRow(), 0)) {
        settings.linetype = core::model::LinetypeId{item->data(Qt::UserRole).toUInt()};
    }
    // The box rounds: keep a finer scale from a file unless it was edited.
    if (!core::geometry::isClose(scale_->value(), initial_.linetypeScale, 1e-4)) {
        settings.linetypeScale = scale_->value();
    }
    return settings;
}

void LinetypeDialog::focusScale() {
    scale_->setFocus();
    scale_->selectAll();
}

} // namespace microcad::ui
