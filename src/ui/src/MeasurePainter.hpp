#pragma once

#include <microcad/tools/Tool.hpp>

#include <QPointF>
#include <QRectF>

#include <functional>
#include <span>

class QColor;
class QPainter;

namespace microcad::ui {

/// Draws the sizes MEASUREGEOM shows, in the manner of AutoCAD: dotted
/// dimensions with dots at the ends, and numbers in gaps of the lines. Numbers
/// keep to the part of a line that is in `view` and do not cover one another.
void drawMeasures(
    QPainter& painter,
    std::span<const tools::PreviewMeasure> measures,
    const std::function<QPointF(const core::geometry::Vec2&)>& toScreen,
    const QRectF& view,
    const QColor& background
);

} // namespace microcad::ui
