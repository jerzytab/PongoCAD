#pragma once

// Multilines in the pictures of dialogs. Internal to the ui module.

#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/model/Multiline.hpp>

#include <QColor>
#include <QRectF>

#include <span>

class QPainter;

namespace microcad::ui {

/// `world` fitted into the middle of `area`; elements "ByLayer" get the colour `line`.
void drawMultilines(
    QPainter& painter, std::span<const core::model::Multiline> lines, const core::geometry::BoundingBox& world, const QRectF& area,
    const QColor& line
);

} // namespace microcad::ui
