#pragma once

#include <pongocad/core/model/Document.hpp>

#include <span>
#include <vector>

namespace pongocad::core::model {

/// Gaps for Dimension::breaks where visible objects of its space, or only
/// the listed ones (sorted), cross the lines of the dimension.
[[nodiscard]] std::vector<geometry::LineSegment> breaksFor(
    const Document& document, const Entity& entity, std::span<const EntityId> among = {}
);

/// The objects, of the listed ones if any are, at which the dimension has its gaps; sorted.
[[nodiscard]] std::vector<EntityId> crossersOf(const Document& document, const Entity& entity, std::span<const EntityId> among = {});

} // namespace pongocad::core::model
