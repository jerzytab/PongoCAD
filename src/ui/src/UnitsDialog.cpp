#include <microcad/ui/UnitsDialog.hpp>

#include "Translated.hpp"

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

#include <array>
#include <cmath>

namespace microcad::ui {

namespace {

namespace model = core::model;
using core::geometry::isClose;

constexpr double kRadians = core::geometry::kPi / 180.0;

struct Side {
    const char* name;
    double degrees;
};
constexpr std::array kSides{
    Side{"East", 0.0}, Side{"North", 90.0}, Side{"West", 180.0}, Side{"South", 270.0}
};

/// What a precision looks like, as in the lists of AutoCAD.
QString lengthSample(model::DrawingUnits units) {
    const int precision = units.lengthPrecision;
    const auto zero = [&](model::LengthFormat format) {
        units.length = format;
        return QString::fromStdString(model::formatLength(units, 0.0));
    };
    const QString part = precision == 0 ? QString{} : QStringLiteral(" 1/%1").arg(1 << precision);
    switch (units.length) {
        case model::LengthFormat::Engineering:
            return QStringLiteral("0'-%1\"").arg(zero(model::LengthFormat::Decimal));
        case model::LengthFormat::Architectural:
            return QStringLiteral("0'-0%1\"").arg(part);
        case model::LengthFormat::Fractional:
            return QStringLiteral("0%1").arg(part);
        case model::LengthFormat::Scientific:
        case model::LengthFormat::Decimal:
            break;
    }
    return zero(units.length);
}

QString angleSample(const model::DrawingUnits& units) {
    const auto text = QString::fromStdString(model::formatSpan(units, 0.0));
    return units.angle == model::AngleFormat::Surveyors ? QStringLiteral("N %1 E").arg(text) : text;
}

QComboBox* addCombo(QGridLayout* grid, int row, const QString& label, const char* name) {
    auto* text = new QLabel{label};
    auto* combo = new QComboBox;
    combo->setObjectName(QString::fromLatin1(name));
    text->setBuddy(combo);
    grid->addWidget(text, row, 0);
    grid->addWidget(combo, row + 1, 0);
    return combo;
}

void choose(QComboBox* combo, int data) {
    combo->setCurrentIndex(std::max(0, combo->findData(data)));
}

} // namespace

QString directionName(const model::DrawingUnits& units) {
    for (const auto& side : kSides) {
        if (isClose(units.zeroDirection, side.degrees, 1e-9)) {
            return tl(side.name);
        }
    }
    auto plain = units;
    plain.zeroDirection = 0.0;
    return tl("%1 from east")
        .arg(QString::fromStdString(model::formatDirection(plain, units.zeroDirection * kRadians)));
}

UnitsDialog::UnitsDialog(const model::DrawingUnits& units, QWidget* parent)
    : QDialog{parent}, zeroDirection_{units.zeroDirection} {
    setWindowTitle(tl("Drawing Units"));
    auto* layout = new QVBoxLayout{this};

    auto* top = new QHBoxLayout;
    auto* lengthGroup = new QGroupBox{tl("Length"), this};
    auto* lengthGrid = new QGridLayout{lengthGroup};
    length_ = addCombo(lengthGrid, 0, tl("&Type:"), "lengthFormat");
    using Length = model::LengthFormat;
    for (const auto& [name, format] : {
             std::pair{"Architectural", Length::Architectural}, std::pair{"Decimal", Length::Decimal},
             std::pair{"Engineering", Length::Engineering}, std::pair{"Scientific", Length::Scientific},
             std::pair{"Fractional", Length::Fractional},
         }) {
        length_->addItem(tl(name), static_cast<int>(format));
    }
    lengthPrecision_ = addCombo(lengthGrid, 2, tl("&Precision:"), "lengthPrecision");
    lengthGrid->setRowStretch(4, 1);
    top->addWidget(lengthGroup, 1);

    auto* angleGroup = new QGroupBox{tl("Angle"), this};
    auto* angleGrid = new QGridLayout{angleGroup};
    angle_ = addCombo(angleGrid, 0, tl("T&ype:"), "angleFormat");
    using Angle = model::AngleFormat;
    for (const auto& [name, format] : {
             std::pair{"Decimal Degrees", Angle::DecimalDegrees},
             std::pair{"Deg/Min/Sec", Angle::DegreesMinutesSeconds}, std::pair{"Grads", Angle::Grads},
             std::pair{"Radians", Angle::Radians}, std::pair{"Surveyor's Units", Angle::Surveyors},
         }) {
        angle_->addItem(tl(name), static_cast<int>(format));
    }
    anglePrecision_ = addCombo(angleGrid, 2, tl("Preci&sion:"), "anglePrecision");
    clockwise_ = new QCheckBox{tl("&Clockwise"), angleGroup};
    clockwise_->setObjectName(QStringLiteral("anglesClockwise"));
    angleGrid->addWidget(clockwise_, 4, 0);
    top->addWidget(angleGroup, 1);
    layout->addLayout(top);

    auto* insertGroup = new QGroupBox{tl("Insertion scale"), this};
    auto* insertGrid = new QGridLayout{insertGroup};
    insert_ = addCombo(insertGrid, 0, tl("&Units to scale inserted content:"), "insertUnit");
    insert_->setToolTip(tl(
        "Objects pasted from a drawing in other units are converted.\nThe change does not scale what is already in the drawing."
    ));
    int index = 0;
    for (const auto& unit : model::insertUnits()) {
        insert_->addItem(tl(unit.name), index++);
    }
    layout->addWidget(insertGroup);

    auto* sampleGroup = new QGroupBox{tl("Sample output"), this};
    auto* sampleLayout = new QVBoxLayout{sampleGroup};
    sample_ = new QLabel{sampleGroup};
    sample_->setObjectName(QStringLiteral("unitsSample"));
    sampleLayout->addWidget(sample_);
    layout->addWidget(sampleGroup);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    auto* direction = buttons->addButton(tl("&Direction..."), QDialogButtonBox::ActionRole);
    direction->setObjectName(QStringLiteral("zeroDirection"));
    direction->setAutoDefault(false);
    layout->addWidget(buttons);

    choose(length_, static_cast<int>(units.length));
    choose(angle_, static_cast<int>(units.angle));
    clockwise_->setChecked(units.clockwise);
    choose(insert_, units.insertUnit);
    // The lists of precisions start from the values given.
    lengthPrecision_->addItem(QString{}, units.lengthPrecision);
    anglePrecision_->addItem(QString{}, units.anglePrecision);
    fillPrecisions();
    refresh();

    for (auto* combo : {length_, angle_}) {
        connect(combo, &QComboBox::currentIndexChanged, this, [this] {
            fillPrecisions();
            refresh();
        });
    }
    for (auto* combo : {lengthPrecision_, anglePrecision_, insert_}) {
        connect(combo, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
    }
    connect(clockwise_, &QCheckBox::toggled, this, [this] { refresh(); });
    connect(direction, &QPushButton::clicked, this, [this] { chooseDirection(); });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

model::DrawingUnits UnitsDialog::units() const {
    return {
        static_cast<model::LengthFormat>(length_->currentData().toInt()),
        lengthPrecision_->currentData().toInt(),
        static_cast<model::AngleFormat>(angle_->currentData().toInt()),
        anglePrecision_->currentData().toInt(),
        clockwise_->isChecked(),
        zeroDirection_,
        insert_->currentData().toInt(),
    };
}

void UnitsDialog::fillPrecisions() {
    const auto fill = [](QComboBox* combo, model::DrawingUnits sample, int model::DrawingUnits::*precision, auto text) {
        const QSignalBlocker blocker{combo};
        const int before = sample.*precision;
        const QString chosen = text(sample);
        combo->clear();
        for (int i = 0; i <= model::DrawingUnits::kMostPrecision; ++i) {
            // Of precisions that look the same (minutes) one is enough.
            sample.*precision = i;
            const QString shown = text(sample);
            if (combo->findText(shown) < 0) {
                combo->addItem(shown, shown == chosen ? before : i);
            }
        }
        combo->setCurrentText(chosen);
    };
    fill(lengthPrecision_, units(), &model::DrawingUnits::lengthPrecision, lengthSample);
    fill(anglePrecision_, units(), &model::DrawingUnits::anglePrecision, angleSample);
}

void UnitsDialog::refresh() {
    const auto shown = units();
    const auto length = [&](double value) {
        return QString::fromStdString(model::formatLength(shown, value, model::Zeros::Trim));
    };
    sample_->setText(
        tl("%1,%2\n%3<%4\nAngle 0 points: %5")
            .arg(length(1.5), length(2.0039), length(3.0))
            .arg(QString::fromStdString(model::formatDirection(shown, 45.0 * kRadians, model::Zeros::Trim)))
            .arg(directionName(shown))
    );
}

void UnitsDialog::chooseDirection() {
    ZeroDirectionDialog dialog{units(), this};
    const int result = dialog.exec();
    if (result == kPickDirection) {
        done(kPickDirection);
    } else if (result == Accepted) {
        zeroDirection_ = dialog.direction().value_or(zeroDirection_);
        refresh();
    }
}

ZeroDirectionDialog::ZeroDirectionDialog(const model::DrawingUnits& units, QWidget* parent)
    : QDialog{parent}, plain_{units}, initial_{units.zeroDirection} {
    plain_.zeroDirection = 0.0;
    setWindowTitle(tl("Direction"));
    auto* layout = new QVBoxLayout{this};
    auto* group = new QGroupBox{tl("Direction of angle 0"), this};
    auto* grid = new QGridLayout{group};
    sides_ = new QButtonGroup{this};
    const auto shown = [&](double degrees) {
        return QString::fromStdString(model::formatDirection(plain_, degrees * kRadians, model::Zeros::Trim));
    };
    int row = 0;
    for (const auto& side : kSides) {
        auto* button = new QRadioButton{tl(side.name), group};
        button->setObjectName(QStringLiteral("side%1").arg(row));
        sides_->addButton(button, row);
        button->setChecked(isClose(initial_, side.degrees, 1e-9));
        grid->addWidget(button, row, 0, 1, 2);
        grid->addWidget(new QLabel{shown(side.degrees), group}, row, 2);
        ++row;
    }
    auto* other = new QRadioButton{tl("Other"), group};
    other->setObjectName(QStringLiteral("sideOther"));
    sides_->addButton(other, row);
    other->setChecked(sides_->checkedId() < 0);
    grid->addWidget(other, row, 0, 1, 2);
    grid->addWidget(new QLabel{tl("Pick/Type"), group}, row, 2);
    auto* pick = new QPushButton{tl("Pick in Drawing"), group};
    pick->setObjectName(QStringLiteral("pickDirection"));
    pick->setAutoDefault(false);
    grid->addWidget(pick, row + 1, 0);
    grid->addWidget(new QLabel{tl("Angle:"), group}, row + 1, 1);
    auto exact = plain_;
    exact.anglePrecision = std::max(exact.anglePrecision, 4);
    angle_ = new QLineEdit{
        QString::fromStdString(model::formatDirection(exact, initial_ * kRadians, model::Zeros::Trim)), group
    };
    angle_->setObjectName(QStringLiteral("zeroAngle"));
    grid->addWidget(angle_, row + 1, 2);
    layout->addWidget(group);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    auto* ok = buttons->button(QDialogButtonBox::Ok);
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    layout->addWidget(buttons);

    const auto refresh = [this, other, pick, ok] {
        angle_->setEnabled(other->isChecked());
        pick->setEnabled(other->isChecked());
        ok->setEnabled(direction().has_value());
    };
    connect(sides_, &QButtonGroup::idToggled, this, refresh);
    connect(angle_, &QLineEdit::textChanged, this, refresh);
    connect(pick, &QPushButton::clicked, this, [this] { done(UnitsDialog::kPickDirection); });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    refresh();
}

std::optional<double> ZeroDirectionDialog::direction() const {
    const int id = sides_->checkedId();
    if (id >= 0 && static_cast<std::size_t>(id) < kSides.size()) {
        return kSides[static_cast<std::size_t>(id)].degrees;
    }
    if (!angle_->isModified()) {
        return initial_; // the text may show less of it
    }
    const auto text = angle_->text().replace(QLatin1Char{','}, QLatin1Char{'.'}).toStdString();
    return model::parseDirection(plain_, text).transform([](double radians) {
        const double degrees = std::fmod(radians / kRadians, 360.0);
        return degrees < 0.0 ? degrees + 360.0 : degrees;
    });
}

} // namespace microcad::ui
