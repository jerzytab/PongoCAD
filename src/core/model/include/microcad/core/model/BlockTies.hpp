#pragma once

// Constraints of a drawing, or of the block that is being edited with its
// measured parameters.

#include <microcad/core/model/ConstraintSolver.hpp>
#include <microcad/core/model/Document.hpp>

#include <cstddef>
#include <map>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace microcad::core::model {

/// The objects of the document by their ids.
[[nodiscard]] EntityLookup lookupIn(const Document& document);

/// The objects that have constraints or measures, by their ids.
[[nodiscard]] std::vector<Entity> tiedObjects(const Document& contents);
/// Those of them on locked layers, which must not follow others.
[[nodiscard]] std::vector<EntityId> lockedOf(const Document& contents, const BlockBehavior& behavior);

/// An object that an edit such as TRIM has given another shape, on purpose.
struct Reshaped {
    EntityId object{};
    std::vector<EntityId> pieces{}; ///< new objects cut off from it
};
/// Points of such an object that are tied go to the piece that has them now.
/// What is not met any more is dropped rather than brought back by moving
/// objects; tells how many constraints and dimensions.
std::size_t keepReshaped(BlockBehavior& behavior, const std::vector<Reshaped>& reshaped, const EntityLookup& find);

struct KeptTies {
    std::vector<Entity> entities{}; ///< that follow
    BlockBehavior behavior{};       ///< measured anew, without what has lost its objects
    std::size_t letGo{0};           ///< constraints given up, because the edit goes against them
};
/// What else has to change after objects have been edited, so that the
/// constraints hold. Dimensions keep their values if they can. nullopt
/// when everything is as it should be. `before`: tiedObjects() before the
/// change. A polyline that has other vertices now loses its constraints; so
/// does a line turned as it is, e.g. by ROTATE, that was level or upright.
[[nodiscard]] std::optional<KeptTies> keepTies(
    const Document& contents, const EntityChanges& changes, const std::vector<Entity>& before, const std::vector<Reshaped>& reshaped = {}
);

/// The copy of each object.
using CopyMap = std::map<EntityId, EntityId>;
/// Adds to `to` what `from` says between the objects copied together, for each
/// of the `copies`. `source` finds the originals, `find` the copies. Copies of
/// dimensions get names of their own. In the same drawing formulas go on
/// counting from what was not copied; in another one they get numbers, and the
/// variables come along. What does not hold between the copies, e.g. a level
/// line of a turned copy, is left out.
void tieCopies(
    BlockBehavior& to, const BlockBehavior& from, const EntityLookup& source, std::span<const CopyMap> copies, const EntityLookup& find,
    bool sameDrawing
);

/// Constraints that the objects already meet and `known` does not have:
/// joined ends, level and upright lines, right angles, parallels, tangents and
/// common centres (AUTOCONSTRAIN).
[[nodiscard]] std::vector<BlockConstraint> constraintsFound(std::span<const Entity> entities, const std::vector<BlockConstraint>& known);

} // namespace microcad::core::model
