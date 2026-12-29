#pragma once

// Multilines in the pictures of dialogs. Internal to the ui module.

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/model/Multiline.hpp>

#include <QColor>
#include <QRectF>

#include <span>

class QPainter;

namespace pongocad::ui {

/// `world` fitted into the middle of `area`; elements "ByLayer" get the colour `line`.
void drawMultilines(
    QPainter& painter, std::span<const core::model::Multiline> lines, const core::geometry::BoundingBox& world, const QRectF& area,
    const QColor& line
);

} // namespace pongocad::ui
