#pragma once

// Constraints and measured parameters of the block that is being edited.

#include <microcad/core/model/ConstraintSolver.hpp>
#include <microcad/core/model/Document.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace microcad::core::model {

/// The objects of the document by their ids.
[[nodiscard]] EntityLookup lookupIn(const Document& document);

/// How many vertices the polylines with constraints have.
using TiedPolylines = std::vector<std::pair<EntityId, std::size_t>>;
[[nodiscard]] TiedPolylines tiedPolylines(const Document& contents);

struct KeptTies {
    std::vector<Entity> entities{}; ///< that follow
    BlockBehavior behavior{};       ///< measured anew, without what has lost its objects
};
/// What else has to change after the objects of a block have been edited, so
/// that its constraints hold. Dimensions keep their values if they can. nullopt
/// when everything is as it should be. `before`: tiedPolylines() before the
/// change; the constraints of one that has other vertices now are let go.
[[nodiscard]] std::optional<KeptTies> keepTies(const Document& contents, const EntityChanges& changes, const TiedPolylines& before);

/// Constraints that the objects already meet and `known` does not have:
/// joined ends, level and upright lines, right angles, parallels, tangents and
/// common centres (AUTOCONSTRAIN).
[[nodiscard]] std::vector<BlockConstraint> constraintsFound(std::span<const Entity> entities, const std::vector<BlockConstraint>& known);

} // namespace microcad::core::model
