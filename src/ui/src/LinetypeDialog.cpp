#include <opencad2d/ui/LinetypeDialog.hpp>

#include "LineStyleWidgets.hpp"

#include <opencad2d/core/geometry/Tolerance.hpp>

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace opencad2d::ui {

LinetypeDialog::LinetypeDialog(const core::model::Document& document, QWidget* parent)
    : QDialog{parent}
    , initial_{document.lineSettings()} {
    setWindowTitle(QStringLiteral("Rodzaje linii"));
    resize(520, 420);
    auto* layout = new QVBoxLayout{this};

    table_ = new QTableWidget{0, 2, this};
    table_->setObjectName(QStringLiteral("linetypeTable"));
    table_->setHorizontalHeaderLabels({QStringLiteral("Rodzaj linii"), QStringLiteral("Opis")});
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table_->verticalHeader()->hide();
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setIconSize(QSize{44, 14});
    const auto addRow = [this](const core::model::Linetype& linetype, const QString& name, const QString& description) {
        const int row = table_->rowCount();
        table_->insertRow(row);
        auto* item = new QTableWidgetItem{linetypeIcon(linetype), name};
        item->setData(Qt::UserRole, linetype.id.value);
        table_->setItem(row, 0, item);
        table_->setItem(row, 1, new QTableWidgetItem{description});
        if (linetype.id == initial_.linetype) {
            table_->setCurrentCell(row, 0);
        }
    };
    addRow({}, QStringLiteral("JakWarstwa"), QStringLiteral("Taki, jaki ma warstwa obiektu"));
    for (const auto& linetype : document.linetypes()) {
        addRow(linetype, QString::fromStdString(linetype.name), QString::fromStdString(linetype.description));
    }
    connect(table_, &QTableWidget::cellDoubleClicked, this, &QDialog::accept);
    layout->addWidget(table_, 1);

    auto* form = new QFormLayout;
    scale_ = new QDoubleSpinBox{this};
    scale_->setObjectName(QStringLiteral("linetypeScale"));
    scale_->setDecimals(4);
    scale_->setRange(0.0001, 1'000'000.0);
    scale_->setValue(initial_.linetypeScale);
    scale_->setToolTip(QStringLiteral("Większa skala wydłuża kreski i przerwy we wszystkich obiektach rysunku"));
    form->addRow(QStringLiteral("Globalna skala wzoru:"), scale_);
    layout->addLayout(form);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Anuluj"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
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

} // namespace opencad2d::ui
