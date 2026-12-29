#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Ellipse.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Vec2.hpp>

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace pongocad::core::geometry {

/// How far apart the knots at the fit points are: by the distance between the
/// points, by its square root, or evenly.
enum class KnotSpacing { Chord, SquareRoot, Uniform };

/// NURBS curve, as in DXF. The curve runs over knots[degree] .. knots[n], n
/// being the number of control points. The functions below expect isValid().
struct Spline {
    static constexpr int kMaxDegree = 25;

    int degree{3};
    std::vector<Vec2> controls;
    std::vector<double> knots;   ///< controls + degree + 1, never decreasing
    std::vector<double> weights; ///< one per control point; empty: all equal
    /// The points it was drawn through; empty when shaped by control points.
    std::vector<Vec2> fitPoints;
    bool closed{false};

    /// The smooth cubic curve through the points, with free (natural) ends or
    /// closed without a corner. Repeated points are dropped; nullopt when
    /// fewer than 2 (closed: 3) are left.
    [[nodiscard]] static std::optional<Spline> throughPoints(
        std::span<const Vec2> points, bool closed, KnotSpacing spacing = KnotSpacing::Chord
    );
    /// Of a curve with fit points.
    [[nodiscard]] KnotSpacing knotSpacing() const noexcept;
    /// The cubic curve pulled by the points, of lower degree when they are few.
    [[nodiscard]] static std::optional<Spline> fromControls(std::span<const Vec2> points, bool closed);

    [[nodiscard]] bool isValid() const noexcept;

    [[nodiscard]] double startParam() const noexcept;
    [[nodiscard]] double endParam() const noexcept;
    [[nodiscard]] Vec2 pointAt(double param) const noexcept;
    /// Derivative by the parameter; its length is not 1.
    [[nodiscard]] Vec2 tangentAt(double param) const noexcept;
    [[nodiscard]] Vec2 startPoint() const noexcept;
    [[nodiscard]] Vec2 endPoint() const noexcept;

    [[nodiscard]] double length() const;
    /// Between the curve and the chord joining its ends.
    [[nodiscard]] double area() const;

    /// A line, and exactly the curve of an elliptical arc (or whole ellipse).
    [[nodiscard]] static Spline fromLine(const Vec2& start, const Vec2& end);
    [[nodiscard]] static Spline fromEllipse(const Ellipse& ellipse);
    /// One curve of open ones, each starting where the last one ends. It
    /// takes the highest degree; the shape does not change.
    [[nodiscard]] static std::optional<Spline> chained(std::span<const Spline> pieces);
    [[nodiscard]] Spline reversed() const;
    /// The curves at `distance` to the left (to the right when negative), as
    /// close as anyone can see. Parts nearer to this curve than that are left
    /// out, so there may be none or several; outer corners are rounded.
    [[nodiscard]] std::vector<Spline> offset(double distance) const;

    /// Points along the curve; the chords stay within `tolerance` of it.
    [[nodiscard]] std::vector<Vec2> flattened(double tolerance) const;
    /// A close chain of arcs, with vertices at the listed parameters too.
    [[nodiscard]] Polyline toArcs(std::span<const double> alsoAt = {}) const;
    /// The same, but within `tolerance` of the curve.
    [[nodiscard]] Polyline toArcsWithin(double tolerance, std::span<const double> alsoAt = {}) const;

    [[nodiscard]] BoundingBox boundingBox() const noexcept;
    [[nodiscard]] double closestParam(const Vec2& point) const noexcept;
    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const noexcept;

    /// Points whose normal / tangent passes through `from`.
    [[nodiscard]] std::vector<Vec2> perpendicularPointsFrom(const Vec2& from) const;
    [[nodiscard]] std::vector<Vec2> tangentPointsFrom(const Vec2& from) const;

    /// Exactly the same curve between two parameters. On a closed curve
    /// from > to runs through the seam. nullopt when nothing is left.
    [[nodiscard]] std::optional<Spline> part(double from, double to) const;

    /// The points that shape the curve: fit points or control points.
    [[nodiscard]] std::vector<Vec2> gripPoints() const;
    [[nodiscard]] Spline withGripMoved(std::size_t grip, const Vec2& to) const;

    /// Moves, rotations, mirroring and even scaling.
    template <typename Move>
    [[nodiscard]] Spline transformed(Move move) const {
        Spline result = *this;
        for (auto& p : result.controls) {
            p = move(p);
        }
        for (auto& p : result.fitPoints) {
            p = move(p);
        }
        return result;
    }
};

/// Adds parameters until arcs through the points at them (and half way between
/// them) stay within `tolerance` of the curve.
[[nodiscard]] std::vector<double> refinedForArcs(
    std::span<const double> params, double tolerance, const std::function<Vec2(double)>& pointAt
);

/// Arcs through the points of a curve at the parameters (and half way between
/// them), with vertices at the parameters `alsoAt` too. A closed curve that
/// ends where it starts gives a closed chain.
[[nodiscard]] Polyline arcChain(
    std::vector<double> params,
    std::span<const double> alsoAt,
    bool closed,
    const std::function<Vec2(double)>& pointAt
);

// Crossings only: a curve that merely touches the spline may not be reported.
[[nodiscard]] std::vector<Vec2> intersectSegmentSpline(const LineSegment& segment, const Spline& spline);
/// The infinite line through a and b.
[[nodiscard]] std::vector<Vec2> intersectLineSpline(const Vec2& a, const Vec2& b, const Spline& spline);
[[nodiscard]] std::vector<Vec2> intersectCircleSpline(const Circle& circle, const Spline& spline);
[[nodiscard]] std::vector<Vec2> intersectArcSpline(const Arc& arc, const Spline& spline);
[[nodiscard]] std::vector<Vec2> intersectEllipseSpline(const Ellipse& ellipse, const Spline& spline);
[[nodiscard]] std::vector<Vec2> intersectSplineSpline(const Spline& a, const Spline& b);

} // namespace pongocad::core::geometry
