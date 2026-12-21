#pragma once

#include <opencad2d/core/geometry/Angle.hpp>
#include <opencad2d/core/geometry/BoundingBox.hpp>
#include <opencad2d/core/geometry/Primitives.hpp>
#include <opencad2d/core/geometry/Vec2.hpp>

#include <array>
#include <vector>

namespace opencad2d::core::geometry {

/// Ellipse or elliptical arc, as in DXF: the point at parameter t is
/// center + majorAxis * cos t + minorAxis() * sin t. The arc runs
/// counter-clockwise from startParam to endParam; equal parameters mean the
/// whole ellipse. Parameters are not the geometric angles seen from the centre.
struct Ellipse {
    Vec2 center{};
    Vec2 majorAxis{1.0, 0.0}; ///< from the centre to the end of the major axis
    double ratio{1.0};        ///< minor / major, in (0, 1]
    Angle startParam{};
    Angle endParam{};

    [[nodiscard]] Vec2 minorAxis() const noexcept;
    [[nodiscard]] double majorRadius() const noexcept;
    [[nodiscard]] double minorRadius() const noexcept;
    [[nodiscard]] double area() const noexcept; ///< of the whole ellipse

    [[nodiscard]] bool isFull() const noexcept;
    /// (0, 2π]
    [[nodiscard]] double sweepRadians() const noexcept;
    [[nodiscard]] Vec2 pointAt(Angle param) const noexcept;
    [[nodiscard]] Vec2 startPoint() const noexcept;
    [[nodiscard]] Vec2 endPoint() const noexcept;
    /// Parameter of the ellipse point in the direction of p from the centre.
    [[nodiscard]] Angle paramTowards(const Vec2& p) const noexcept;
    [[nodiscard]] bool containsParam(Angle param, double eps = kDefaultEps) const noexcept;
    /// The same curve with ratio <= 1 (axes swapped when needed).
    [[nodiscard]] Ellipse normalized() const noexcept;

    /// Ends of both axes, counter-clockwise from the major one.
    [[nodiscard]] std::array<Vec2, 4> axisEnds() const noexcept;
    /// `segments` + 1 points along the curve, evenly spaced in parameter.
    [[nodiscard]] std::vector<Vec2> flattened(int segments) const;

    [[nodiscard]] BoundingBox boundingBox() const noexcept;
    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const noexcept;

    /// Points whose normal / tangent passes through `from`.
    [[nodiscard]] std::vector<Vec2> perpendicularPointsFrom(const Vec2& from) const;
    [[nodiscard]] std::vector<Vec2> tangentPointsFrom(const Vec2& from) const;
};

[[nodiscard]] std::vector<Vec2> intersectSegmentEllipse(const LineSegment& segment, const Ellipse& ellipse);
/// The infinite line through a and b.
[[nodiscard]] std::vector<Vec2> intersectLineEllipse(const Vec2& a, const Vec2& b, const Ellipse& ellipse);
/// Crossings only: a curve that merely touches the ellipse is not reported.
[[nodiscard]] std::vector<Vec2> intersectCircleEllipse(const Circle& circle, const Ellipse& ellipse);
[[nodiscard]] std::vector<Vec2> intersectArcEllipse(const Arc& arc, const Ellipse& ellipse);
[[nodiscard]] std::vector<Vec2> intersectEllipseEllipse(const Ellipse& a, const Ellipse& b);

} // namespace opencad2d::core::geometry
