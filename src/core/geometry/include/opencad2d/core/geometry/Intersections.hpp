#pragma once

#include <opencad2d/core/geometry/Primitives.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/core/geometry/Vec2.hpp>

#include <optional>
#include <vector>

namespace opencad2d::core::geometry {

/// Intersection of two infinite lines (a1 -> a2) and (b1 -> b2).
/// Returns std::nullopt if lines are parallel or degenerate.
[[nodiscard]] std::optional<Vec2> intersectInfiniteLines(
    const Vec2& a1,
    const Vec2& a2,
    const Vec2& b1,
    const Vec2& b2,
    double eps = kDefaultEps
) noexcept;

/// Intersection points of two finite line segments.
[[nodiscard]] std::vector<Vec2> intersectSegments(
    const LineSegment& a,
    const LineSegment& b,
    double eps = kDefaultEps
);

/// Intersection points of an infinite line (lineA -> lineB) with a Circle.
[[nodiscard]] std::vector<Vec2> intersectLineCircle(
    const Vec2& lineA,
    const Vec2& lineB,
    const Circle& circle,
    double eps = kDefaultEps
);

/// Intersection points of a finite LineSegment with a Circle.
[[nodiscard]] std::vector<Vec2> intersectSegmentCircle(
    const LineSegment& segment,
    const Circle& circle,
    double eps = kDefaultEps
);

/// Intersection points of a finite LineSegment with a circular Arc.
[[nodiscard]] std::vector<Vec2> intersectSegmentArc(
    const LineSegment& segment,
    const Arc& arc,
    double eps = kDefaultEps
);

/// Intersection points of two Circles (0, 1 tangent, or 2 points).
[[nodiscard]] std::vector<Vec2> intersectCircleCircle(
    const Circle& c1,
    const Circle& c2,
    double eps = kDefaultEps
);

/// Intersection points of a Circle and a circular Arc.
[[nodiscard]] std::vector<Vec2> intersectCircleArc(
    const Circle& circle,
    const Arc& arc,
    double eps = kDefaultEps
);

/// Intersection points of two circular Arcs.
[[nodiscard]] std::vector<Vec2> intersectArcArc(
    const Arc& a1,
    const Arc& a2,
    double eps = kDefaultEps
);

} // namespace opencad2d::core::geometry
