#pragma once

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/model/Units.hpp>

#include <QDoubleSpinBox>

#include <cmath>
#include <optional>

namespace microcad::ui {

/// Shows and reads an angle in the units of the drawing. value() stays in
/// degrees, counterclockwise.
class AngleSpinBox final : public QDoubleSpinBox {
public:
    enum class Kind { Direction, Turn };

    AngleSpinBox(const core::model::DrawingUnits& units, Kind kind, QWidget* parent)
        : QDoubleSpinBox{parent}, units_{units}, kind_{kind} {
        setDecimals(8); // the text has as many as the units say
        setRange(-360.0, 360.0);
        setMinimumWidth(110);
    }

    [[nodiscard]] QString textFromValue(double value) const override {
        const double radians = value * core::geometry::kPi / 180.0;
        return QString::fromStdString(
            kind_ == Kind::Turn ? core::model::formatTurn(units_, radians) : core::model::formatDirection(units_, radians)
        );
    }
    [[nodiscard]] double valueFromText(const QString& text) const override {
        return std::fmod(parsed(text).value_or(0.0) * 180.0 / core::geometry::kPi, 360.0);
    }
    [[nodiscard]] QValidator::State validate(QString& text, int& /*position*/) const override {
        return parsed(text) ? QValidator::Acceptable : QValidator::Intermediate;
    }
    void stepBy(int steps) override {
        QDoubleSpinBox::stepBy(units_.clockwise ? -steps : steps);
    }

private:
    [[nodiscard]] std::optional<double> parsed(QString text) const {
        const auto plain = text.replace(QLatin1Char{','}, QLatin1Char{'.'}).toStdString();
        return kind_ == Kind::Turn ? core::model::parseTurn(units_, plain) : core::model::parseDirection(units_, plain);
    }

    core::model::DrawingUnits units_;
    Kind kind_;
};

} // namespace microcad::ui
