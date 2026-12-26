#pragma once

// What always holds between the objects of a block, however its dimensions
// change ("constraints").

#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Ids.hpp>

#include <cstdint>
#include <vector>

namespace pongocad::core::model {

enum class ConstraintSpot {
    Curve,  ///< the line, circle or arc itself
    Start,
    End,
    Middle, ///< of a line or an arc
    Centre  ///< of a circle, an arc or an ellipse; where a point, a text or an insert lies
};

/// An object of the block or a point of it.
struct ConstraintPlace {
    EntityId object{};
    std::uint32_t part{0}; ///< the number of a side of a polyline
    ConstraintSpot spot{ConstraintSpot::Curve};

    [[nodiscard]] bool operator==(const ConstraintPlace&) const noexcept = default;
};

enum class ConstraintKind {
    Coincident,    ///< two points, or a point and a curve that it lies on
    Collinear,     ///< two lines
    Parallel,
    Perpendicular,
    Horizontal,    ///< a line, or two points
    Vertical,
    Tangent,       ///< a line and a curve, or two curves
    Concentric,    ///< two circles or arcs
    Equal,         ///< lengths of two lines, or radii of two curves
    Fixed          ///< a point
};

struct BlockConstraint {
    ConstraintKind kind{ConstraintKind::Coincident};
    std::vector<ConstraintPlace> places{}; ///< one or two
    geometry::Vec2 at{};                   ///< of a fixed point

    [[nodiscard]] bool operator==(const BlockConstraint& other) const noexcept {
        return kind == other.kind && places == other.places && at.x == other.at.x && at.y == other.at.y;
    }
};

enum class MeasureKind {
    Distance,   ///< of two points, or of a point from a line
    Horizontal, ///< of two points, along X
    Vertical,
    Radius,
    Diameter,
    Angle       ///< of two lines
};

/// The dimension that a parameter of a block sets: its objects fit themselves
/// to the value.
struct BlockMeasure {
    MeasureKind kind{MeasureKind::Distance};
    std::vector<ConstraintPlace> places{}; ///< one or two
    double angle{0.0}; ///< as drawn, in radians, from the first line to the second

    [[nodiscard]] bool operator==(const BlockMeasure&) const noexcept = default;
};

} // namespace pongocad::core::model
