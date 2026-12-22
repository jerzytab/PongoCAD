#pragma once

#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Vec2.hpp>

#include <vector>

namespace microcad::core::geometry {

/// An edge of a slope, as straight pieces.
struct SlopeEdge {
    std::vector<Vec2> points; ///< a closed one does not repeat the first
    bool closed{false};
};

/// More would be a mistake in the edges, not a drawing.
inline constexpr std::size_t kMostSlopeStrokes = 5000;

/// The strokes by which a map shows a slope: across it from its top, one to
/// the foot and the next one halfway, half the mean width of the slope apart.
///
/// The edges may run in opposite directions and may meet at their ends. Where
/// they do not, the first and the last stroke join the ends. Empty when there
/// is no room for strokes or there would be more than kMostSlopeStrokes.
[[nodiscard]] std::vector<LineSegment> slopeStrokes(const SlopeEdge& top, const SlopeEdge& foot);

} // namespace microcad::core::geometry
