#pragma once

#include <microcad/core/model/Document.hpp>

#include <optional>
#include <vector>

namespace microcad::core::model {

/// Gaps for Dimension::breaks where visible objects of its space, or only
/// `crossing`, go across the lines of a dimension. An object that just touches
/// them, such as the next dimension of a chain, makes none.
[[nodiscard]] std::vector<geometry::LineSegment> breaksFor(
    const Document& document, const Entity& dimension, std::optional<EntityId> crossing = std::nullopt
);

} // namespace microcad::core::model
