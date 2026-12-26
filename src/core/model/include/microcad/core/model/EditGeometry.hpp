#pragma once

// Geometry behind the everyday editing commands: TRIM, EXTEND, LENGTHEN, BREAK,
// JOIN, FILLET and CHAMFER. Pure functions on EntityGeometry; the tools turn the
// results into undoable commands.

#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Entity.hpp>

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace microcad::core::model {

/// Why an edit could not be made, for the command line (Polish).
struct EditError {
    std::string message;
};

/// Do the objects cross, or does an end of one lie on the other, within `reach`?
/// Texts count with their frames, fills with their outlines, points as they are.
[[nodiscard]] bool touches(const EntityGeometry& a, const EntityGeometry& b, double reach);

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

/// OFFSET: the objects at a distance on the side of `sidePoint`. Polylines
/// may fall into parts: see geometry::offsetPolyline(). Splines
/// and ellipses give splines, more than one when the curve falls apart. A region
/// grows or shrinks, holes too, and may join up or fall into parts.
[[nodiscard]] std::vector<EntityGeometry> offsetObject(
    const EntityGeometry& target,
    double distance,
    const geometry::Vec2& sidePoint
);

/// EXTEND: lengthens the end of a line, arc, open polyline or spline nearest
/// `pick` to the first boundary it meets. A spline goes on straight.
[[nodiscard]] std::expected<EntityGeometry, EditError> extendGeometry(
    const EntityGeometry& target,
    std::span<const EntityGeometry> boundaries,
    const geometry::Vec2& pick
);

/// LENGTHEN: moves the end of a line, arc, open polyline or curve nearest `pick`
/// so that the whole gets this length. A spline grows straight.
[[nodiscard]] std::expected<EntityGeometry, EditError> withLength(
    const EntityGeometry& target,
    double length,
    const geometry::Vec2& pick
);
/// The same, with the new end as near to `point` as the shape allows.
[[nodiscard]] std::expected<EntityGeometry, EditError> withEndAt(
    const EntityGeometry& target,
    const geometry::Vec2& point,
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

/// JOIN: links lines, arcs, open polylines and curves whose ends meet (within
/// `tolerance`). Collinear lines become one line, arcs of one circle one arc,
/// arcs of one ellipse stay one. With another curve among them they become a
/// spline of the same shape, and otherwise a polyline (closed when the chain
/// closes). Inputs that join nothing are not in the result.
[[nodiscard]] std::vector<JoinedChain> joinGeometries(
    std::span<const EntityGeometry> pieces,
    double tolerance = 1e-6
);

/// FILLET of any two of line, arc, circle, ellipse and spline. Lines and arcs
/// are trimmed or extended to the tangent points, keeping the picked side;
/// splines are only trimmed, and closed curves are left whole (as in AutoCAD).
/// Radius 0 meets the two at their crossing; a multiline takes only that, with
/// another one or a line. See chamfered().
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

/// CHAMFER of any two of line and arc, `firstDistance` and `secondDistance`
/// measured from the corner along each. An arc stays on its circle, also when
/// it has to be extended to the corner. A multiline makes one with another
/// multiline or a line, and gets the slanted segment itself.
[[nodiscard]] std::expected<CurveCornerEdit, EditError> chamferCurves(
    const EntityGeometry& first,
    const geometry::Vec2& firstPick,
    const EntityGeometry& second,
    const geometry::Vec2& secondPick,
    double firstDistance,
    double secondDistance
);

/// FILLET / CHAMFER option "Polyline": every corner that has room for it;
/// FILLET only between straight segments, CHAMFER also at arcs. `corners` = how
/// many were changed.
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
/// The same by the distance along the incoming segment and the angle between it
/// and the slanted one; between straight segments only.
[[nodiscard]] std::expected<PolylineCornerResult, EditError> chamferPolylineByAngle(
    const geometry::Polyline& polyline,
    double distance,
    geometry::Angle angle
);

/// How far along the second line a chamfer reaches that begins `distance` from
/// the corner on the first one and leaves it at `angle`. The picks say which
/// sides are kept. nullopt when it never gets there.
[[nodiscard]] std::optional<double> chamferReach(
    const geometry::LineSegment& first,
    const geometry::Vec2& firstPick,
    const geometry::LineSegment& second,
    const geometry::Vec2& secondPick,
    double distance,
    geometry::Angle angle
);

} // namespace microcad::core::model
