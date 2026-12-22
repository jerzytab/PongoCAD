#pragma once

#include <microcad/core/geometry/Ellipse.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Spline.hpp>
#include <microcad/core/geometry/Vec2.hpp>

#include <vector>

namespace microcad::core::geometry {

// Points of a curve whose chords stay within `chordError` of it: tiny curves
// get a few of them, huge ones up to a limit.

/// Counter-clockwise from the start; `full` is the whole circle.
[[nodiscard]] std::vector<Vec2> flattened(const Arc& arc, double chordError, bool full = false);
[[nodiscard]] std::vector<Vec2> flattened(const Ellipse& ellipse, double chordError);
[[nodiscard]] std::vector<Vec2> flattened(const Spline& spline, double chordError);
/// From the first vertex to the last one, of a closed polyline back to the first.
[[nodiscard]] std::vector<Vec2> flattened(const Polyline& polyline, double chordError);
/// One segment, from its beginning to its end.
[[nodiscard]] std::vector<Vec2> flattenedSegment(const Polyline& polyline, std::size_t segment, double chordError);

} // namespace microcad::core::geometry
