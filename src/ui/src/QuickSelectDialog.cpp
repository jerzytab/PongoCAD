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
    combo->setFixedWidth(60);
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
    setWindowTitle(tl("Quick Select"));
    setMinimumWidth(380);

    auto* layout = new QVBoxLayout{this};
    auto* form = new QFormLayout;
    layout->addLayout(form);

    type_ = new QComboBox{this};
    type_->setObjectName(QStringLiteral("qselectType"));
    type_->addItem(tl("All objects"), static_cast<int>(tools::QuickSelectType::Any));
    type_->addItem(tl("Line"), static_cast<int>(tools::QuickSelectType::Line));
    type_->addItem(tl("Construction line"), static_cast<int>(tools::QuickSelectType::ConstructionLine));
    type_->addItem(tl("Ray"), static_cast<int>(tools::QuickSelectType::Ray));
    type_->addItem(tl("Circle"), static_cast<int>(tools::QuickSelectType::Circle));
    type_->addItem(tl("Arc"), static_cast<int>(tools::QuickSelectType::Arc));
    type_->addItem(tl("Polyline"), static_cast<int>(tools::QuickSelectType::Polyline));
    type_->addItem(tl("Point"), static_cast<int>(tools::QuickSelectType::Point));
    type_->addItem(tl("Ellipse"), static_cast<int>(tools::QuickSelectType::Ellipse));
    type_->addItem(tl("Spline"), static_cast<int>(tools::QuickSelectType::Spline));
    type_->addItem(tl("Text"), static_cast<int>(tools::QuickSelectType::Text));
    type_->addItem(tl("Dimension"), static_cast<int>(tools::QuickSelectType::Dimension));
    type_->addItem(tl("Multiline"), static_cast<int>(tools::QuickSelectType::Multiline));
    type_->addItem(tl("Leader"), static_cast<int>(tools::QuickSelectType::Leader));
    type_->addItem(tl("Table"), static_cast<int>(tools::QuickSelectType::Table));
    type_->addItem(tl("Hatch"), static_cast<int>(tools::QuickSelectType::Hatch));
    type_->addItem(QStringLiteral("Region"), static_cast<int>(tools::QuickSelectType::Region));
    type_->addItem(tl("Block"), static_cast<int>(tools::QuickSelectType::Insert));
    type_->addItem(tl("Image"), static_cast<int>(tools::QuickSelectType::Image));
    form->addRow(tl("Object type:"), type_);

    layerOp_ = makeOperatorCombo(this);
    layer_ = new QComboBox{this};
    layer_->setObjectName(QStringLiteral("qselectLayer"));
    layer_->addItem(tl("Any"));
    for (const auto& layer : document.layers()) {
        layer_->addItem(
            CadIcons::colorSwatchIcon(QColor{layer.color.r, layer.color.g, layer.color.b}),
            QString::fromStdString(layer.name),
            QVariant::fromValue(layer.id.value)
        );
    }
    form->addRow(tl("Layer:"), pair(this, layerOp_, layer_));

    colorOp_ = makeOperatorCombo(this);
    color_ = new QComboBox{this};
    color_->setObjectName(QStringLiteral("qselectColor"));
    color_->addItem(tl("Any color"));
    const QStringList colorNames{
        tl("ByLayer"), tl("ByBlock"),    tl("1 Red"),
        tl("2 Yellow"),    tl("3 Green"),  tl("4 Cyan"),
        tl("5 Blue"), QStringLiteral("6 Magenta"), tl("7 White"),
    };
    for (int i = 0; i < colorNames.size(); ++i) {
        const auto rgb = colorForComboIndex(i);
        color_->addItem(CadIcons::colorSwatchIcon(QColor{rgb.r, rgb.g, rgb.b}), colorNames[i], i);
    }
    form->addRow(tl("Color:"), pair(this, colorOp_, color_));

    withinSelection_ = new QCheckBox{tl("Search only in the current selection"), this};
    withinSelection_->setEnabled(hasSelection);
    layout->addWidget(withinSelection_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Ok)->setText(tl("Select"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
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
