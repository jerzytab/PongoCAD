#include <microcad/ui/QuickSelectDialog.hpp>

#include <microcad/ui/CadIcons.hpp>

#include "MainWindowShared.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

namespace microcad::ui {

namespace {

QComboBox* makeOperatorCombo(QWidget* parent) {
    auto* combo = new QComboBox{parent};
    combo->addItem(QStringLiteral("="));
    combo->addItem(QStringLiteral("≠"));
    combo->setFixedWidth(52);
    return combo;
}

QWidget* pair(QWidget* parent, QWidget* op, QWidget* value) {
    auto* row = new QWidget{parent};
    auto* layout = new QHBoxLayout{row};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(op);
    layout->addWidget(value, 1);
    return row;
}

} // namespace

QuickSelectDialog::QuickSelectDialog(const core::model::Document& document, bool hasSelection, QWidget* parent)
    : QDialog{parent} {
    setWindowTitle(QStringLiteral("Szybki wybór"));
    setMinimumWidth(380);

    auto* layout = new QVBoxLayout{this};
    auto* form = new QFormLayout;
    layout->addLayout(form);

    type_ = new QComboBox{this};
    type_->setObjectName(QStringLiteral("qselectType"));
    type_->addItem(QStringLiteral("Wszystkie obiekty"), static_cast<int>(tools::QuickSelectType::Any));
    type_->addItem(QStringLiteral("Linia"), static_cast<int>(tools::QuickSelectType::Line));
    type_->addItem(QStringLiteral("Prosta"), static_cast<int>(tools::QuickSelectType::ConstructionLine));
    type_->addItem(QStringLiteral("Półprosta"), static_cast<int>(tools::QuickSelectType::Ray));
    type_->addItem(QStringLiteral("Okrąg"), static_cast<int>(tools::QuickSelectType::Circle));
    type_->addItem(QStringLiteral("Łuk"), static_cast<int>(tools::QuickSelectType::Arc));
    type_->addItem(QStringLiteral("Polilinia"), static_cast<int>(tools::QuickSelectType::Polyline));
    type_->addItem(QStringLiteral("Punkt"), static_cast<int>(tools::QuickSelectType::Point));
    type_->addItem(QStringLiteral("Elipsa"), static_cast<int>(tools::QuickSelectType::Ellipse));
    type_->addItem(QStringLiteral("Splajn"), static_cast<int>(tools::QuickSelectType::Spline));
    type_->addItem(QStringLiteral("Tekst"), static_cast<int>(tools::QuickSelectType::Text));
    type_->addItem(QStringLiteral("Wymiar"), static_cast<int>(tools::QuickSelectType::Dimension));
    type_->addItem(QStringLiteral("Linia odniesienia"), static_cast<int>(tools::QuickSelectType::Leader));
    type_->addItem(QStringLiteral("Tabela"), static_cast<int>(tools::QuickSelectType::Table));
    type_->addItem(QStringLiteral("Kreskowanie"), static_cast<int>(tools::QuickSelectType::Hatch));
    type_->addItem(QStringLiteral("Region"), static_cast<int>(tools::QuickSelectType::Region));
    type_->addItem(QStringLiteral("Blok"), static_cast<int>(tools::QuickSelectType::Insert));
    type_->addItem(QStringLiteral("Obraz"), static_cast<int>(tools::QuickSelectType::Image));
    form->addRow(QStringLiteral("Typ obiektu:"), type_);

    layerOp_ = makeOperatorCombo(this);
    layer_ = new QComboBox{this};
    layer_->setObjectName(QStringLiteral("qselectLayer"));
    layer_->addItem(QStringLiteral("Dowolna"));
    for (const auto& layer : document.layers()) {
        layer_->addItem(
            CadIcons::colorSwatchIcon(QColor{layer.color.r, layer.color.g, layer.color.b}),
            QString::fromStdString(layer.name),
            QVariant::fromValue(layer.id.value)
        );
    }
    form->addRow(QStringLiteral("Warstwa:"), pair(this, layerOp_, layer_));

    colorOp_ = makeOperatorCombo(this);
    color_ = new QComboBox{this};
    color_->setObjectName(QStringLiteral("qselectColor"));
    color_->addItem(QStringLiteral("Dowolny"));
    const QStringList colorNames{
        QStringLiteral("JakWarstwa"), QStringLiteral("JakBlok"),    QStringLiteral("1 Czerwony"),
        QStringLiteral("2 Żółty"),    QStringLiteral("3 Zielony"),  QStringLiteral("4 Cyjan"),
        QStringLiteral("5 Niebieski"), QStringLiteral("6 Magenta"), QStringLiteral("7 Biały"),
    };
    for (int i = 0; i < colorNames.size(); ++i) {
        const auto rgb = colorForComboIndex(i);
        color_->addItem(CadIcons::colorSwatchIcon(QColor{rgb.r, rgb.g, rgb.b}), colorNames[i], i);
    }
    form->addRow(QStringLiteral("Kolor:"), pair(this, colorOp_, color_));

    withinSelection_ = new QCheckBox{QStringLiteral("Szukaj tylko w bieżącym wyborze"), this};
    withinSelection_->setEnabled(hasSelection);
    layout->addWidget(withinSelection_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Wybierz"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Anuluj"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

tools::QuickSelectQuery QuickSelectDialog::query() const {
    tools::QuickSelectQuery q;
    q.type = static_cast<tools::QuickSelectType>(type_->currentData().toInt());
    if (const QVariant data = layer_->currentData(); data.isValid()) {
        q.layer = core::model::LayerId{data.value<std::uint64_t>()};
        q.layerNot = layerOp_->currentIndex() == 1;
    }
    if (const QVariant data = color_->currentData(); data.isValid()) {
        q.color = colorForComboIndex(data.toInt());
        q.colorNot = colorOp_->currentIndex() == 1;
    }
    q.withinSelection = withinSelection_->isEnabled() && withinSelection_->isChecked();
    return q;
}

} // namespace microcad::ui
