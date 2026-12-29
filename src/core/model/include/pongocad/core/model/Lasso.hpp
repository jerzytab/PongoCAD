#pragma once

#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Entity.hpp>

#include <span>

namespace pongocad::core::model {

// Selecting with a freely drawn outline: its corners, the last one joined with the first.

/// Whether all of the object lies in the outline.
[[nodiscard]] bool isInsideLasso(const EntityGeometry& geometry, std::span<const geometry::Vec2> outline);

/// Whether any of it does.
[[nodiscard]] bool touchesLasso(const EntityGeometry& geometry, std::span<const geometry::Vec2> outline);

} // namespace pongocad::core::model
