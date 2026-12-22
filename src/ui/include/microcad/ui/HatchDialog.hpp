#pragma once

#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/tools/Tool.hpp>

#include <QColor>
#include <QDialog>
#include <QPixmap>
#include <QSize>

class QDoubleSpinBox;
class QListWidget;

namespace microcad::ui {

/// A sample of the pattern as it comes out at scale 1.
[[nodiscard]] QPixmap hatchSwatch(
    const core::geometry::HatchPattern& pattern, const QSize& size, qreal devicePixelRatio, const QColor& color
);

/// KRESKOWANIE: pattern, scale and angle, before the areas are picked.
class HatchDialog final : public QDialog {
    Q_OBJECT

public:
    explicit HatchDialog(
        const tools::ToolSettings& settings, QWidget* parent = nullptr, const core::model::DrawingUnits& units = {}
    );

    /// The settings given, with the values chosen here.
    [[nodiscard]] tools::ToolSettings settings() const;

private:
    tools::ToolSettings settings_;
    QListWidget* patterns_{nullptr};
    QDoubleSpinBox* scale_{nullptr};
    QDoubleSpinBox* rotation_{nullptr};
};

} // namespace microcad::ui
