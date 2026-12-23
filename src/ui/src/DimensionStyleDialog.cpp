#include <microcad/ui/DimensionStyleDialog.hpp>

#include "StyleBar.hpp"
#include "Translated.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace microcad::ui {

using core::geometry::DimensionArrow;
using core::geometry::DimensionStyle;

DimensionStyleDialog::DimensionStyleDialog(const core::model::Document& document, QWidget* parent, StyleNames names)
    : QDialog{parent}
    , edit_{
          document.dimensionStyles(),
          [&](const std::string& name) { return document.isDimensionStyleUsed(name); }, names
      } {
    setWindowTitle(tl("Style wymiarowania"));
    auto* layout = new QVBoxLayout{this};

    bar_ = new StyleBar{
        QStringLiteral("dimensionStyle"), tl("wymiarowania"),
        {.show =
             [this](int index) {
                 edit_.show(static_cast<std::size_t>(index));
                 showStyle();
             },
         .add = [this](const QString& name) { return addStyle(name); },
         .rename = [this](const QString& name) { return renameStyle(name); },
         .remove = [this] { return removeStyle(); }},
        this
    };
    layout->addWidget(bar_);

    const auto addSize = [this](QFormLayout* form, const char* name, const QString& label, double minimum,
                                double DimensionStyle::*size) {
        auto* box = new QDoubleSpinBox{this};
        box->setObjectName(QLatin1String{name});
        box->setDecimals(4);
        box->setRange(minimum, 1'000'000.0);
        sizes_.push_back(SizeBox{box, size});
        connect(box, &QDoubleSpinBox::valueChanged, this, [this, size](double value) {
            if (!filling_) {
                shown().*size = value;
            }
        });
        form->addRow(label, box);
        return box;
    };
    constexpr double kSmallest = 0.0001;

    auto* look = new QGroupBox{tl("Wygląd (mm na wydruku)"), this};
    auto* lookForm = new QFormLayout{look};
    textStyle_ = new QComboBox{this};
    textStyle_->setObjectName(QStringLiteral("textStyle"));
    for (const auto& style : document.textStyles().styles) {
        textStyle_->addItem(QString::fromStdString(style.name));
    }
    connect(textStyle_, &QComboBox::currentIndexChanged, this, [this, all = document.textStyles().styles](int index) {
        if (!filling_ && index >= 0) {
            shown().textStyle = all[static_cast<std::size_t>(index)];
        }
    });
    lookForm->addRow(tl("Styl tekstu:"), textStyle_);
    addSize(lookForm, "textHeight", tl("Wysokość tekstu:"), kSmallest, &DimensionStyle::textHeight)
        ->setToolTip(tl("Nie działa, gdy styl tekstu ma stałą wysokość"));
    addSize(lookForm, "textGap", tl("Odstęp tekstu od linii:"), 0.0, &DimensionStyle::textGap);
    arrow_ = new QComboBox{this};
    arrow_->setObjectName(QStringLiteral("arrow"));
    arrow_->addItems({tl("Strzałka zamknięta"), tl("Kreska ukośna")}); // as DimensionArrow
    lookForm->addRow(tl("Grot:"), arrow_);
    addSize(lookForm, "arrowSize", tl("Wielkość grotu:"), 0.0, &DimensionStyle::arrowSize);
    addSize(lookForm, "extensionOffset", tl("Odsunięcie linii pomocniczej:"), 0.0, &DimensionStyle::extensionOffset);
    addSize(lookForm, "extensionBeyond", tl("Wydłużenie za linię wymiarową:"), 0.0, &DimensionStyle::extensionBeyond);
    addSize(lookForm, "baselineSpacing", tl("Odstęp linii w WYMBAZA:"), 0.0, &DimensionStyle::baselineSpacing);
    addSize(lookForm, "scale", tl("Skala globalna:"), kSmallest, &DimensionStyle::scale)
        ->setToolTip(tl("Mnoży wszystkie powyższe wielkości: dla wydruku 1:100 wpisz 100"));
    layout->addWidget(look);

    auto* units = new QGroupBox{tl("Liczby"), this};
    auto* unitsForm = new QFormLayout{units};
    const auto addDecimals = [&](const char* name, const QString& label, int DimensionStyle::*count) {
        auto* box = new QSpinBox{this};
        box->setObjectName(QLatin1String{name});
        box->setRange(0, 8);
        connect(box, &QSpinBox::valueChanged, this, [this, count](int value) {
            if (!filling_) {
                shown().*count = value;
            }
        });
        unitsForm->addRow(label, box);
        return box;
    };
    decimals_ = addDecimals("decimals", tl("Miejsca po przecinku:"), &DimensionStyle::decimals);
    angleDecimals_ = addDecimals("angleDecimals", tl("Miejsca dla kątów:"), &DimensionStyle::angleDecimals);
    separator_ = new QComboBox{this};
    separator_->setObjectName(QStringLiteral("separator"));
    separator_->addItems({tl("Przecinek (12,5)"), tl("Kropka (12.5)")});
    unitsForm->addRow(tl("Separator:"), separator_);
    trimZeros_ = new QCheckBox{tl("Pomijaj końcowe zera"), this};
    trimZeros_->setObjectName(QStringLiteral("trimZeros"));
    unitsForm->addRow(QString{}, trimZeros_);
    addSize(unitsForm, "lengthFactor", tl("Mnożnik długości:"), kSmallest, &DimensionStyle::lengthFactor)
        ->setToolTip(tl("Np. 10, gdy rysujesz w centymetrach, a wymiary mają być w milimetrach"));
    layout->addWidget(units);

    connect(arrow_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (!filling_) {
            shown().arrow = static_cast<DimensionArrow>(index);
        }
    });
    connect(separator_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (!filling_) {
            shown().decimalSeparator = index == 0 ? ',' : '.';
        }
    });
    connect(trimZeros_, &QCheckBox::toggled, this, [this](bool on) {
        if (!filling_) {
            shown().trimZeros = on;
        }
    });

    auto* hint = new QLabel{
        tl("Zmiana stylu obejmie wszystkie jego wymiary.\nWybrany styl stanie się bieżący."), this
    };
    layout->addWidget(hint);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Anuluj"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    refreshBar();
    showStyle();
}

void DimensionStyleDialog::showStyle() {
    bar_->setObstacles(edit_.whyNotRename(), edit_.whyNotRemove());
    // Boxes round what they show; only what the user edits is stored back.
    filling_ = true;
    const auto& style = shown();
    for (const auto& [box, size] : sizes_) {
        box->setValue(style.*size);
    }
    decimals_->setValue(style.decimals);
    angleDecimals_->setValue(style.angleDecimals);
    arrow_->setCurrentIndex(static_cast<int>(style.arrow));
    textStyle_->setCurrentText(QString::fromStdString(style.textStyle.name));
    separator_->setCurrentIndex(style.decimalSeparator == ',' ? 0 : 1);
    trimZeros_->setChecked(style.trimZeros);
    filling_ = false;
}

bool DimensionStyleDialog::addStyle(const QString& name) {
    if (!edit_.add(name)) {
        return false;
    }
    refreshBar();
    showStyle();
    return true;
}

bool DimensionStyleDialog::renameStyle(const QString& name) {
    if (!edit_.rename(name)) {
        return false;
    }
    refreshBar();
    showStyle();
    return true;
}

bool DimensionStyleDialog::removeStyle() {
    if (!edit_.remove()) {
        return false;
    }
    refreshBar();
    showStyle();
    return true;
}

void DimensionStyleDialog::refreshBar() {
    bar_->setStyles(edit_.names(), static_cast<int>(edit_.table().current));
}

} // namespace microcad::ui
