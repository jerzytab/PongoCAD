#pragma once

// The lines drawn on a page of a PDF, for snapping to them (ADR 0146). Pictures
// of pages come from another library, which does not tell where the lines are.

#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Spline.hpp>

#include <optional>
#include <string_view>
#include <variant>
#include <vector>

namespace pongocad::io::pdf {

using PageShape = std::variant<
    core::geometry::LineSegment,
    core::geometry::Circle,
    core::geometry::Arc,
    core::geometry::Spline
>;

/// In points of the page as it is seen, from its lower left corner.
struct PageDrawing {
    double width{0.0};
    double height{0.0};
    std::vector<PageShape> shapes;
};

/// The outlines of all that is drawn or filled on a page (from 1), without
/// texts, pictures and switched off layers. Nothing when the content is not a
/// PDF, is encrypted, or has no such page.
[[nodiscard]] std::optional<PageDrawing> readPageDrawing(std::string_view content, int page);

} // namespace pongocad::io::pdf
