#pragma once

// Lengths and areas of objects, and points at even distances along them.

#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Entity.hpp>

#include <optional>
#include <vector>

namespace microcad::core::model {

/// nullopt for objects that are no curve or have no end.
[[nodiscard]] std::optional<double> curveLength(const EntityGeometry& geometry);

struct AreaMeasure {
    double area{0.0};
    double length{0.0}; ///< of all the outlines; without the closing line of an open curve
    bool closed{true};
};
/// An open curve is closed with a straight line. nullopt for objects that
/// bound nothing, single lines among them.
[[nodiscard]] std::optional<AreaMeasure> measureArea(const EntityGeometry& geometry);

struct CurvePoint {
    geometry::Vec2 point;
    geometry::Vec2 direction; ///< unit; the way the curve runs
};

/// Both ends of a line or a curve; nullopt when it is closed or no curve.
[[nodiscard]] std::optional<std::pair<geometry::Vec2, geometry::Vec2>> openEnds(const EntityGeometry& geometry);

/// The point of the curve nearest to `point`; nullopt when it is no curve.
[[nodiscard]] std::optional<CurvePoint> nearestOn(const EntityGeometry& geometry, const geometry::Vec2& point);

/// The points that divide the curve into `parts` of the same length; for a
/// closed curve the first is where it starts, for an open one its ends are
/// left out. Empty when it is no curve.
[[nodiscard]] std::vector<CurvePoint> dividedAt(const EntityGeometry& geometry, int parts);

/// The points `step` apart, counted from the end of the curve nearer to
/// `from`. Circles, ellipses and closed splines are always counted from their start.
[[nodiscard]] std::vector<CurvePoint> measuredAt(
    const EntityGeometry& geometry, double step, const geometry::Vec2& from
);

} // namespace microcad::core::model
