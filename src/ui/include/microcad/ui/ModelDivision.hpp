#pragma once

#include <microcad/ui/CanvasWidget.hpp>

#include <QRectF>

#include <vector>

namespace microcad::ui {

/// The parts of the screen the model is shown in, kept while another drawing is shown.
struct ModelDivision {
    /// In shares of the whole, from the upper left corner; that of the canvas first.
    std::vector<QRectF> frames{QRectF{0.0, 0.0, 1.0, 1.0}};
    std::vector<CanvasWidget::OtherView> others{}; ///< what is seen in the other frames
};

} // namespace microcad::ui
