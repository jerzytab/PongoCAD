#pragma once

// Geometry behind the everyday editing commands: TRIM, EXTEND, BREAK, JOIN,
// FILLET and CHAMFER. Pure functions on EntityGeometry; the tools turn the
// results into undoable commands.

#include <opencad2d/core/geometry/Primitives.hpp>
#include <opencad2d/core/geometry/Vec2.hpp>
#include <opencad2d/core/model/Entity.hpp>

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace opencad2d::core::model {

/// Why an edit could not be made, for the command line (Polish).
struct EditError {
    std::string message;
};

/// Points where two objects cross or touch.
[[nodiscard]] std::vector<geometry::Vec2> intersectGeometries(const EntityGeometry& a, const EntityGeometry& b);

/// TRIM: removes the piece of `target` around `pick` that lies between the
/// nearest crossings with `cutters` (or between a crossing and the end).
/// Returns what is left: nothing, one or two objects. A circle becomes an arc,
/// a closed polyline an open one.
[[nodiscard]] std::expected<std::vector<EntityGeometry>, EditError> trimGeometry(
    const EntityGeometry& target,
    std::span<const EntityGeometry> cutters,
    const geometry::Vec2& pick
);

/// EXTEND: lengthens the end of a line, arc or open polyline nearest `pick`
/// to the first boundary it meets.
[[nodiscard]] std::expected<EntityGeometry, EditError> extendGeometry(
    const EntityGeometry& target,
    std::span<const EntityGeometry> boundaries,
    const geometry::Vec2& pick
);

/// BREAK: removes the part between `first` and `second` (both projected onto
/// the object). The same point twice splits an open object in two. On a
/// circle the part from `first` counter-clockwise to `second` goes.
[[nodiscard]] std::expected<std::vector<EntityGeometry>, EditError> breakGeometry(
    const EntityGeometry& target,
    const geometry::Vec2& first,
    const geometry::Vec2& second
);

/// FILLET / CHAMFER result: the two lines cut back or extended to the corner,
/// and the arc or bevel that joins them (none for a sharp corner).
struct CornerEdit {
    geometry::LineSegment first;
    geometry::LineSegment second;
    std::optional<EntityGeometry> bridge;
};

/// FILLET of two lines with an arc of `radius` (0 = sharp corner). The picks
/// say which side of the corner each line keeps.
[[nodiscard]] std::expected<CornerEdit, EditError> filletLines(
    const geometry::LineSegment& first,
    const geometry::Vec2& firstPick,
    const geometry::LineSegment& second,
    const geometry::Vec2& secondPick,
    double radius
);

/// CHAMFER of two lines, `firstDistance` along the first line and
/// `secondDistance` along the second, measured from the corner.
[[nodiscard]] std::expected<CornerEdit, EditError> chamferLines(
    const geometry::LineSegment& first,
    const geometry::Vec2& firstPick,
    const geometry::LineSegment& second,
    const geometry::Vec2& secondPick,
    double firstDistance,
    double secondDistance
);

/// One JOIN result: the new object and which inputs it replaces.
struct JoinedChain {
    EntityGeometry geometry;
    std::vector<std::size_t> sources;
};

/// JOIN: links lines, arcs and open polylines whose ends meet (within
/// `tolerance`). Collinear lines become one line, arcs of one circle one arc,
/// anything else a polyline (closed when the chain closes). Inputs that join
/// nothing are not in the result.
[[nodiscard]] std::vector<JoinedChain> joinGeometries(
    std::span<const EntityGeometry> pieces,
    double tolerance = 1e-6
);

/// FILLET of any two of line, arc and circle. Lines and arcs are trimmed or
/// extended to the tangent points, keeping the picked side; a circle is left
/// whole (as in AutoCAD). Radius 0 meets the two at their crossing.
struct CurveCornerEdit {
    EntityGeometry first;
    EntityGeometry second;
    std::optional<EntityGeometry> bridge;
};

[[nodiscard]] std::expected<CurveCornerEdit, EditError> filletCurves(
    const EntityGeometry& first,
    const geometry::Vec2& firstPick,
    const EntityGeometry& second,
    const geometry::Vec2& secondPick,
    double radius
);

/// FILLET / CHAMFER option "Polilinia": every corner between two straight
/// segments that has room for it. `corners` = how many were changed.
struct PolylineCornerResult {
    geometry::Polyline polyline;
    std::size_t corners{0};
    std::size_t skipped{0}; ///< corners too short for the radius / distances
};

[[nodiscard]] std::expected<PolylineCornerResult, EditError> filletPolyline(
    const geometry::Polyline& polyline,
    double radius
);

[[nodiscard]] std::expected<PolylineCornerResult, EditError> chamferPolyline(
    const geometry::Polyline& polyline,
    double firstDistance,
    double secondDistance
);

} // namespace opencad2d::core::model
