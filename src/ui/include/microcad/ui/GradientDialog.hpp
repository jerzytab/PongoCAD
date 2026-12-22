#pragma once

#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/tools/Tool.hpp>

#include <QDialog>
#include <QPixmap>
#include <QSize>

class QCheckBox;
class QDoubleSpinBox;
class QListWidget;
class QPushButton;

namespace microcad::ui {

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
    void setColors(const core::geometry::Rgb& first, const core::geometry::Rgb& second);

private:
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

} // namespace microcad::ui
