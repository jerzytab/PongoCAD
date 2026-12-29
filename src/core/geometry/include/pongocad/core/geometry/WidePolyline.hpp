#pragma once

// Polylines drawn as wide strips. The width is a length in the drawing, unlike
// a lineweight; it changes evenly along a segment. That of the last vertex of
// an open polyline means nothing.

#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Vec2.hpp>

#include <optional>
#include <vector>

namespace pongocad::core::geometry {

[[nodiscard]] bool isWide(const Polyline& line) noexcept;
/// Of all the segments, from end to end; nullopt when it varies.
[[nodiscard]] std::optional<double> commonWidth(const Polyline& line) noexcept;
void setWidth(Polyline& line, double width) noexcept;

/// What is filled: outlines that may overlap, all counterclockwise. Sides are
/// flat at the ends and meet in a point at corners that are not too sharp.
[[nodiscard]] std::vector<std::vector<Vec2>> wideOutlines(const Polyline& line, double chordError);

/// From one distance along the line to another; past the end of a closed one
/// it goes on from the beginning.
[[nodiscard]] Polyline pieceOf(const Polyline& line, double from, double to);

/// 0 on the strip.
[[nodiscard]] double distanceToWide(const Polyline& line, const Vec2& point) noexcept;

} // namespace pongocad::core::geometry
