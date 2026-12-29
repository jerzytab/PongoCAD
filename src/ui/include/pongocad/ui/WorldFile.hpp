#pragma once

#include <pongocad/core/geometry/Vec2.hpp>

#include <QSize>
#include <QString>

#include <optional>

namespace pongocad::ui {

/// Where a scanned map lies, by its own coordinates.
struct PicturePlace {
    core::geometry::Vec2 position; ///< the lower left corner
    core::geometry::Vec2 u;        ///< the bottom side
    core::geometry::Vec2 v;        ///< the left side, upwards
    QString source;                ///< where it was found, for the user
};

/// From the file next to the picture (.tfw, .jgw, .pgw, .wld...), else from the
/// picture itself if it is a GeoTIFF. The coordinates are taken as they are.
[[nodiscard]] std::optional<PicturePlace> placeOfPicture(const QString& file, const QSize& pixels);

} // namespace pongocad::ui
