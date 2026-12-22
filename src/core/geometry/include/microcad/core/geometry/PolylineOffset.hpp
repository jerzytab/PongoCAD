#pragma once

#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Vec2.hpp>

#include <vector>

namespace microcad::core::geometry {

/// The polyline at `distance` on the side where `sidePoint` lies, as AutoCAD
/// makes it. Neighbours are lengthened until they meet, or joined by an arc
/// around the corner if they never do. Whatever would come nearer than
/// `distance` is left out, so there may be none or several.
[[nodiscard]] std::vector<Polyline> offsetPolyline(const Polyline& line, double distance, const Vec2& sidePoint);

/// Whether the point is on the left of the line: all that offsetPolyline() asks
/// about it.
[[nodiscard]] bool isLeftOf(const Polyline& line, const Vec2& point);

} // namespace microcad::core::geometry
