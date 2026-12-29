#pragma once

#include <pongocad/core/model/Units.hpp>

#include <QDialog>

#include <functional>
#include <optional>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace pongocad::ui {

/// UNITS: how the drawing shows and reads lengths and angles.
class UnitsDialog final : public QDialog {
    Q_OBJECT

public:
    /// Result of exec(): the user wants to show the zero direction in the drawing.
    static constexpr int kPickDirection = 2;

    explicit UnitsDialog(const core::model::DrawingUnits& units, QWidget* parent = nullptr);

    [[nodiscard]] core::model::DrawingUnits units() const;

private:
    void fillPrecisions();
    void refresh();
    void chooseDirection();

    double zeroDirection_;
    QComboBox* length_{nullptr};
    QComboBox* lengthPrecision_{nullptr};
    QComboBox* angle_{nullptr};
    QComboBox* anglePrecision_{nullptr};
    QCheckBox* clockwise_{nullptr};
    QComboBox* insert_{nullptr};
    QLabel* sample_{nullptr};
};

/// "Direction": where angle 0 points.
class ZeroDirectionDialog final : public QDialog {
    Q_OBJECT

public:
    explicit ZeroDirectionDialog(const core::model::DrawingUnits& units, QWidget* parent = nullptr);

    /// Degrees counterclockwise from the X axis; nullopt while the typed angle makes no sense.
    [[nodiscard]] std::optional<double> direction() const;

private:
    core::model::DrawingUnits plain_; ///< the units with angle 0 in the East
    double initial_;
    QButtonGroup* sides_{nullptr};
    QLineEdit* angle_{nullptr};
};

/// "North", or the angle from the East.
[[nodiscard]] QString directionName(const core::model::DrawingUnits& units);

} // namespace pongocad::ui
