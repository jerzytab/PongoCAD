#pragma once

// What the tools that make dimensions share.

#include <pongocad/core/geometry/Dimension.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Ucs.hpp>

namespace pongocad::tools::detail {

[[nodiscard]] core::geometry::Angle directionOf(const core::model::Ucs& ucs, bool vertical);
/// Along the X or the Y axis, whichever way the cursor left the box of the points.
[[nodiscard]] core::geometry::Angle directionTowards(
    const core::model::Ucs& ucs, const core::geometry::Vec2& first, const core::geometry::Vec2& second, const core::geometry::Vec2& at
);
/// With the current style, scale and coordinate system.
[[nodiscard]] core::geometry::Dimension measured(const core::model::Document& document, core::geometry::Dimension d);
/// Between dimension lines one above another.
[[nodiscard]] double baselineStep(const core::geometry::Dimension& d);

} // namespace pongocad::tools::detail
