#pragma once

// Geometry behind PEDIT. Pure functions; the tool turns the results into
// undoable commands.

#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Spline.hpp>
#include <microcad/core/model/Entity.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace microcad::core::model {

/// A polyline as it is; a line and an arc as one of the same shape.
[[nodiscard]] std::optional<geometry::Polyline> polylineOf(const EntityGeometry& geometry);

/// nullopt when there is too little of it to close.
[[nodiscard]] std::optional<geometry::Polyline> closedPolyline(geometry::Polyline line);
/// Without the segment from the last vertex to the first.
[[nodiscard]] geometry::Polyline openedPolyline(geometry::Polyline line);

/// The same shape drawn the other way.
[[nodiscard]] geometry::Polyline reversedPolyline(const geometry::Polyline& line);

/// With one more vertex: on the segment nearest to `point`, which bends to it
/// when straight and keeps its shape when it is an arc. Past the end of an open
/// polyline the vertex goes after that end. nullopt when there is one already.
[[nodiscard]] std::optional<geometry::Polyline> withVertexAt(const geometry::Polyline& line, const geometry::Vec2& point);

/// Named by the vertex it begins at.
[[nodiscard]] std::size_t nearestSegment(const geometry::Polyline& line, const geometry::Vec2& point);
[[nodiscard]] std::size_t nearestVertex(const geometry::Polyline& line, const geometry::Vec2& point);

/// The neighbours are joined with a straight segment, or with an arc when both
/// segments lie on the same circle. nullopt when too few would be left.
[[nodiscard]] std::optional<geometry::Polyline> withoutVertex(const geometry::Polyline& line, std::size_t at);

/// Smooth, made of arcs through all the vertices. A segment that needs two arcs
/// gets a vertex between them. nullopt below three vertices.
[[nodiscard]] std::optional<geometry::Polyline> fittedWithArcs(const geometry::Polyline& line);

/// All segments straight, the vertices left in place.
[[nodiscard]] geometry::Polyline straightenedPolyline(geometry::Polyline line);

/// The curve pulled by the vertices; arcs and widths are left out. nullopt below
/// three vertices.
[[nodiscard]] std::optional<geometry::Spline> splineOf(const geometry::Polyline& line);

struct JoinedPolyline {
    geometry::Polyline line;
    std::vector<std::size_t> sources; ///< of the pieces, the lowest first
};
/// Joins ends that are at most `gap` apart, the closest first. Straight segments
/// are extended or trimmed to where they cross, when that is not further than
/// `gap` either; otherwise a straight segment fills the gap. Pieces that join
/// nothing are not in the result.
[[nodiscard]] std::vector<JoinedPolyline> joinedPolylines(std::span<const geometry::Polyline> pieces, double gap);

} // namespace microcad::core::model
