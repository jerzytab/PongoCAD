#include <microcad/ui/QuickSelectDialog.hpp>

#include <microcad/ui/CadIcons.hpp>

#include "MainWindowShared.hpp"
#include "Translated.hpp"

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
    setWindowTitle(tl("Szybki wybór"));
    setMinimumWidth(380);

    auto* layout = new QVBoxLayout{this};
    auto* form = new QFormLayout;
    layout->addLayout(form);

    type_ = new QComboBox{this};
    type_->setObjectName(QStringLiteral("qselectType"));
    type_->addItem(tl("Wszystkie obiekty"), static_cast<int>(tools::QuickSelectType::Any));
    type_->addItem(tl("Linia"), static_cast<int>(tools::QuickSelectType::Line));
    type_->addItem(tl("Prosta"), static_cast<int>(tools::QuickSelectType::ConstructionLine));
    type_->addItem(tl("Półprosta"), static_cast<int>(tools::QuickSelectType::Ray));
    type_->addItem(tl("Okrąg"), static_cast<int>(tools::QuickSelectType::Circle));
    type_->addItem(tl("Łuk"), static_cast<int>(tools::QuickSelectType::Arc));
    type_->addItem(tl("Polilinia"), static_cast<int>(tools::QuickSelectType::Polyline));
    type_->addItem(tl("Punkt"), static_cast<int>(tools::QuickSelectType::Point));
    type_->addItem(tl("Elipsa"), static_cast<int>(tools::QuickSelectType::Ellipse));
    type_->addItem(tl("Splajn"), static_cast<int>(tools::QuickSelectType::Spline));
    type_->addItem(tl("Tekst"), static_cast<int>(tools::QuickSelectType::Text));
    type_->addItem(tl("Wymiar"), static_cast<int>(tools::QuickSelectType::Dimension));
    type_->addItem(tl("Linia odniesienia"), static_cast<int>(tools::QuickSelectType::Leader));
    type_->addItem(tl("Tabela"), static_cast<int>(tools::QuickSelectType::Table));
    type_->addItem(tl("Kreskowanie"), static_cast<int>(tools::QuickSelectType::Hatch));
    type_->addItem(QStringLiteral("Region"), static_cast<int>(tools::QuickSelectType::Region));
    type_->addItem(tl("Blok"), static_cast<int>(tools::QuickSelectType::Insert));
    type_->addItem(tl("Obraz"), static_cast<int>(tools::QuickSelectType::Image));
    form->addRow(tl("Typ obiektu:"), type_);

    layerOp_ = makeOperatorCombo(this);
    layer_ = new QComboBox{this};
    layer_->setObjectName(QStringLiteral("qselectLayer"));
    layer_->addItem(tl("Dowolna"));
    for (const auto& layer : document.layers()) {
        layer_->addItem(
            CadIcons::colorSwatchIcon(QColor{layer.color.r, layer.color.g, layer.color.b}),
            QString::fromStdString(layer.name),
            QVariant::fromValue(layer.id.value)
        );
    }
    form->addRow(tl("Warstwa:"), pair(this, layerOp_, layer_));

    colorOp_ = makeOperatorCombo(this);
    color_ = new QComboBox{this};
    color_->setObjectName(QStringLiteral("qselectColor"));
    color_->addItem(tl("Dowolny"));
    const QStringList colorNames{
        tl("JakWarstwa"), tl("JakBlok"),    tl("1 Czerwony"),
        tl("2 Żółty"),    tl("3 Zielony"),  tl("4 Cyjan"),
        tl("5 Niebieski"), QStringLiteral("6 Magenta"), tl("7 Biały"),
    };
    for (int i = 0; i < colorNames.size(); ++i) {
        const auto rgb = colorForComboIndex(i);
        color_->addItem(CadIcons::colorSwatchIcon(QColor{rgb.r, rgb.g, rgb.b}), colorNames[i], i);
    }
    form->addRow(tl("Kolor:"), pair(this, colorOp_, color_));

    withinSelection_ = new QCheckBox{tl("Szukaj tylko w bieżącym wyborze"), this};
    withinSelection_->setEnabled(hasSelection);
    layout->addWidget(withinSelection_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Ok)->setText(tl("Wybierz"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Anuluj"));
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
