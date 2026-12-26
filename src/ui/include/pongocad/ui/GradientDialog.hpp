#pragma once

#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/tools/Tool.hpp>

#include <QDialog>
#include <QPixmap>
#include <QSize>

class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QPushButton;

namespace pongocad::ui {

/// A rectangle filled with the gradient.
[[nodiscard]] QPixmap gradientSwatch(
    const core::geometry::HatchGradient& gradient, double degrees, const QSize& size, qreal devicePixelRatio
);

/// GRADIENT: shape, colours and angle, before the areas are picked.
class GradientDialog final : public QDialog {
    Q_OBJECT

public:
    explicit GradientDialog(
        const tools::ToolSettings& settings, QWidget* parent = nullptr, const core::model::DrawingUnits& units = {}
    );

    /// The settings given, with the values chosen here.
    [[nodiscard]] tools::ToolSettings settings() const;
    /// Those already drawn are to be changed.
    void setEditing();
    void setColors(const core::geometry::Rgb& first, const core::geometry::Rgb& second);

private:
    QLabel* hint_{nullptr};
    QPushButton* ok_{nullptr};
    void chooseColor(core::geometry::Rgb& color);
    /// Draws the samples again with the values chosen.
    void refresh();

    tools::ToolSettings settings_;
    QListWidget* shapes_{nullptr};
    QPushButton* first_{nullptr};
    QPushButton* second_{nullptr};
    QDoubleSpinBox* rotation_{nullptr};
    QCheckBox* centered_{nullptr};
};

} // namespace pongocad::ui
