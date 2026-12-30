#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/ui/CanvasWidget.hpp>

#include <QString>

namespace pongocad::ui {

/// What a version of the drawing changed, to be seen over the drawing.
struct PastChange {
    ComparedLook look{};
    QString layout{}; ///< empty for the model
    core::geometry::BoundingBox area{};
};

} // namespace pongocad::ui
