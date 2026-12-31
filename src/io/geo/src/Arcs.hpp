#pragma once

#include <pongocad/core/geometry/Vec2.hpp>

#include <optional>
#include <vector>

namespace pongocad::io::geo {

/// Of the circle through three points; nullopt when they lie on one line, or nearly.
[[nodiscard]] std::optional<core::geometry::Vec2> centerOf(const core::geometry::Vec2& a, const core::geometry::Vec2& b, const core::geometry::Vec2& c) noexcept;

/// Many short lines from the first point through the second one to the third one; the first point is not added. When the ends
/// are the same it is a whole circle, and `through` lies on its other side.
void addArc(std::vector<core::geometry::Vec2>& out, const core::geometry::Vec2& from, const core::geometry::Vec2& through, const core::geometry::Vec2& to);

} // namespace pongocad::io::geo
