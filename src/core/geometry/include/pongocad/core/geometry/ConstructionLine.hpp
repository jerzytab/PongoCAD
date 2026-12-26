#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Vec2.hpp>

#include <optional>
#include <vector>

namespace pongocad::core::geometry {

/// A line without an end: both ways from `base` (XLINE), or only along
/// `direction` (RAY).
struct ConstructionLine {
    Vec2 base{};
    Vec2 direction{1.0, 0.0}; ///< unit
    bool ray{false};

    /// nullopt when the points are one.
    [[nodiscard]] static std::optional<ConstructionLine> through(const Vec2& base, const Vec2& point, bool ray = false);

    [[nodiscard]] Vec2 pointAt(double along) const noexcept { return base + direction * along; }
    /// How far from the base the foot of `point` is; below 0 is behind it.
    [[nodiscard]] double along(const Vec2& point) const noexcept { return (point - base).dot(direction); }

    /// Empty: such a line does not count towards the size of a drawing.
    [[nodiscard]] BoundingBox boundingBox() const noexcept { return {}; }
    /// All it reaches, with infinite sides.
    [[nodiscard]] BoundingBox reach() const noexcept;

    /// The part in the box.
    [[nodiscard]] std::optional<LineSegment> within(const BoundingBox& box) const noexcept;
    /// The same with some room around, to look for what it has in common with
    /// something in the box.
    [[nodiscard]] std::optional<LineSegment> near(const BoundingBox& box) const noexcept;

    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const noexcept;
};

/// nullopt when parallel, or when a ray does not get there.
[[nodiscard]] std::optional<Vec2> intersect(const ConstructionLine& a, const ConstructionLine& b) noexcept;

} // namespace pongocad::core::geometry
