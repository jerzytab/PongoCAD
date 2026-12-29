#pragma once

// The strokes of a slope as an insert of a block of their own.

#include <pongocad/core/geometry/Slope.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Entity.hpp>

#include <optional>
#include <string>
#include <vector>

namespace pongocad::core::model {

/// What the names of such blocks begin with; a number follows.
inline constexpr const char* kSlopeBlock = "Skarpa ";

/// A line, a polyline or another curve as an edge; nullopt for the rest.
[[nodiscard]] std::optional<geometry::SlopeEdge> slopeEdgeOf(const EntityGeometry& geometry);

/// The strokes as one object. In the block they are on layer "0" and take the
/// colour of the insert, so that both can be changed in the drawing. The rest
/// of their properties are those of `look`.
[[nodiscard]] Insert slopeInsert(const std::vector<geometry::LineSegment>& strokes, Entity look, std::string name);

/// Was the block of this made by slopeInsert()?
[[nodiscard]] bool isSlopeInsert(const EntityGeometry& geometry) noexcept;

} // namespace pongocad::core::model
