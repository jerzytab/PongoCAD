#pragma once

// Circles tangent to lines and circles, for CIRCLE. Lines count as endless and
// arcs as whole circles, as in AutoCAD.

#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/snap/Tracking.hpp>

#include <optional>

namespace pongocad::core::snap {

/// Of several circles, both take the one that touches the curves nearest to where
/// they were pointed at. None when there is no such circle.
[[nodiscard]] std::optional<geometry::Circle> touchingCircle(const HeldCurve& a, const HeldCurve& b, double radius);
[[nodiscard]] std::optional<geometry::Circle> touchingCircle(const HeldCurve& a, const HeldCurve& b, const HeldCurve& c);

} // namespace pongocad::core::snap
