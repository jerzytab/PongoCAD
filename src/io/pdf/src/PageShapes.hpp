#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/io/pdf/PageDrawing.hpp>

#include <array>
#include <vector>

namespace pongocad::io::pdf {

/// A straight side or a Bezier curve of a path.
struct Side {
    bool curved{false};
    std::array<core::geometry::Vec2, 4> points{}; ///< of a straight one the first two

    [[nodiscard]] const core::geometry::Vec2& start() const noexcept { return points[0]; }
    [[nodiscard]] const core::geometry::Vec2& end() const noexcept { return curved ? points[3] : points[1]; }
};
using SubPath = std::vector<Side>;

/// Adds the lines of the path that lie in `seen`. Lines are cut at its edges;
/// curves that go around a point become arcs and circles again.
void addShapes(const SubPath& path, const core::geometry::BoundingBox& seen, std::vector<PageShape>& out);

} // namespace pongocad::io::pdf
