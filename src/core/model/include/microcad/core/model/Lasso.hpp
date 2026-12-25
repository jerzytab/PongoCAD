#pragma once

#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Entity.hpp>

#include <span>

namespace microcad::core::model {

// Selecting with a freely drawn outline: its corners, the last one joined with the first.

/// Whether all of the object lies in the outline.
[[nodiscard]] bool isInsideLasso(const EntityGeometry& geometry, std::span<const geometry::Vec2> outline);

/// Whether any of it does.
[[nodiscard]] bool touchesLasso(const EntityGeometry& geometry, std::span<const geometry::Vec2> outline);

} // namespace microcad::core::model
