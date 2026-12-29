#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/geometry/Vec2.hpp>

#include <span>

namespace pongocad::core::geometry {

// Outlines: corners joined by straight sides, the last one with the first.

/// Whether it encloses something and no side crosses or touches another one.
[[nodiscard]] bool isSimpleOutline(std::span<const Vec2> outline) noexcept;

/// Points on a side are inside.
[[nodiscard]] bool isInsideOutline(std::span<const Vec2> outline, const Vec2& point, double eps = kDefaultEps) noexcept;

/// Whether any of the box lies inside.
[[nodiscard]] bool outlineTouchesBox(std::span<const Vec2> outline, const BoundingBox& box) noexcept;

} // namespace pongocad::core::geometry
