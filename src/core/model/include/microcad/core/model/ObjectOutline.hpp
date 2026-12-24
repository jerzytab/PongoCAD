#pragma once

#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Entity.hpp>

#include <vector>

namespace microcad::core::model {

/// The corners of a closed shape, those of its curves close together; empty
/// for objects that enclose nothing. A polyline is taken as closed.
[[nodiscard]] std::vector<geometry::Vec2> outlineOf(const EntityGeometry& geometry);

} // namespace microcad::core::model
