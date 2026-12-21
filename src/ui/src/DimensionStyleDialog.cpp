#include <opencad2d/ui/DimensionStyleDialog.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace opencad2d::ui {

using core::geometry::DimensionArrow;
using core::geometry::DimensionStyle;

DimensionStyleDialog::DimensionStyleDialog(const core::model::Document& document, QWidget* parent)
    : QDialog{parent}
    , styles_{document.dimensionStyles()} {
    setWindowTitle(QStringLiteral("Style wymiarowania"));
    auto* layout = new QVBoxLayout{this};

    auto* top = new QHBoxLayout;
    style_ = new QComboBox{this};
    style_->setObjectName(QStringLiteral("dimensionStyle"));
    auto* add = new QPushButton{QStringLiteral("Nowy..."), this};
    add->setAutoDefault(false);
    top->addWidget(new QLabel{QStringLiteral("Styl:"), this});
    top->addWidget(style_, 1);
    top->addWidget(add);
    layout->addLayout(top);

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

    auto* look = new QGroupBox{QStringLiteral("Wygląd (mm na wydruku)"), this};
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
    lookForm->addRow(QStringLiteral("Styl tekstu:"), textStyle_);
    addSize(lookForm, "textHeight", QStringLiteral("Wysokość tekstu:"), kSmallest, &DimensionStyle::textHeight)
        ->setToolTip(QStringLiteral("Nie działa, gdy styl tekstu ma stałą wysokość"));
    addSize(lookForm, "textGap", QStringLiteral("Odstęp tekstu od linii:"), 0.0, &DimensionStyle::textGap);
    arrow_ = new QComboBox{this};
    arrow_->setObjectName(QStringLiteral("arrow"));
    arrow_->addItems({QStringLiteral("Strzałka zamknięta"), QStringLiteral("Kreska ukośna")}); // as DimensionArrow
    lookForm->addRow(QStringLiteral("Grot:"), arrow_);
    addSize(lookForm, "arrowSize", QStringLiteral("Wielkość grotu:"), 0.0, &DimensionStyle::arrowSize);
    addSize(lookForm, "extensionOffset", QStringLiteral("Odsunięcie linii pomocniczej:"), 0.0, &DimensionStyle::extensionOffset);
    addSize(lookForm, "extensionBeyond", QStringLiteral("Wydłużenie za linię wymiarową:"), 0.0, &DimensionStyle::extensionBeyond);
    addSize(lookForm, "baselineSpacing", QStringLiteral("Odstęp linii w WYMBAZA:"), 0.0, &DimensionStyle::baselineSpacing);
    addSize(lookForm, "scale", QStringLiteral("Skala globalna:"), kSmallest, &DimensionStyle::scale)
        ->setToolTip(QStringLiteral("Mnoży wszystkie powyższe wielkości: dla wydruku 1:100 wpisz 100"));
    layout->addWidget(look);

    auto* units = new QGroupBox{QStringLiteral("Liczby"), this};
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
    decimals_ = addDecimals("decimals", QStringLiteral("Miejsca po przecinku:"), &DimensionStyle::decimals);
    angleDecimals_ = addDecimals("angleDecimals", QStringLiteral("Miejsca dla kątów:"), &DimensionStyle::angleDecimals);
    separator_ = new QComboBox{this};
    separator_->setObjectName(QStringLiteral("separator"));
    separator_->addItems({QStringLiteral("Przecinek (12,5)"), QStringLiteral("Kropka (12.5)")});
    unitsForm->addRow(QStringLiteral("Separator:"), separator_);
    trimZeros_ = new QCheckBox{QStringLiteral("Pomijaj końcowe zera"), this};
    trimZeros_->setObjectName(QStringLiteral("trimZeros"));
    unitsForm->addRow(QString{}, trimZeros_);
    addSize(unitsForm, "lengthFactor", QStringLiteral("Mnożnik długości:"), kSmallest, &DimensionStyle::lengthFactor)
        ->setToolTip(QStringLiteral("Np. 10, gdy rysujesz w centymetrach, a wymiary mają być w milimetrach"));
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
        QStringLiteral("Zmiana stylu obejmie wszystkie jego wymiary.\nWybrany styl stanie się bieżący."), this
    };
    layout->addWidget(hint);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Anuluj"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    for (const auto& style : styles_.styles) {
        style_->addItem(QString::fromStdString(style.name));
    }
    connect(style_, &QComboBox::currentIndexChanged, this, &DimensionStyleDialog::showStyle);
    connect(add, &QPushButton::clicked, this, &DimensionStyleDialog::askForNewStyle);
    style_->setCurrentIndex(static_cast<int>(styles_.current));
    showStyle(style_->currentIndex());
}

core::model::DimensionStyles DimensionStyleDialog::styles() const {
    return styles_;
}

DimensionStyle& DimensionStyleDialog::shown() {
    return styles_.styles[styles_.current];
}

void DimensionStyleDialog::showStyle(int index) {
    if (index < 0) {
        return;
    }
    styles_.current = static_cast<std::size_t>(index);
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
    const QString trimmed = name.trimmed();
    const bool taken = std::ranges::any_of(styles_.styles, [&](const DimensionStyle& s) {
        return QString::fromStdString(s.name).compare(trimmed, Qt::CaseInsensitive) == 0;
    });
    if (trimmed.isEmpty() || taken) {
        return false;
    }
    auto copy = shown();
    copy.name = trimmed.toStdString();
    styles_.styles.push_back(std::move(copy));
    style_->addItem(trimmed);
    style_->setCurrentIndex(style_->count() - 1);
    return true;
}

void DimensionStyleDialog::askForNewStyle() {
    bool accepted = false;
    const QString name = QInputDialog::getText(
        this, QStringLiteral("Nowy styl wymiarowania"), QStringLiteral("Nazwa (kopia stylu „%1”):").arg(style_->currentText()),
        QLineEdit::Normal, {}, &accepted
    );
    if (accepted && !addStyle(name)) {
        QMessageBox::warning(
            this, windowTitle(), QStringLiteral("Nazwa stylu nie może być pusta ani powtarzać istniejącej.")
        );
    }
}

} // namespace opencad2d::ui
