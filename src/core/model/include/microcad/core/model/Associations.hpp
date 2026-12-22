#pragma once

// Dimensions and hatches that follow the objects they describe.

#include <microcad/core/model/Document.hpp>
#include <microcad/core/model/Entity.hpp>
#include <microcad/core/model/Ids.hpp>
#include <microcad/core/model/Links.hpp>

#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace microcad::core::model {

[[nodiscard]] bool canBeLinked(const EntityGeometry& geometry) noexcept;

/// What the dimension or hatch lies on, found by its points and loops among
/// the visible objects of its space, or among the listed ones (sorted) only.
/// Null when there is nothing to follow.
[[nodiscard]] std::shared_ptr<const Links> linksOf(
    const Document& document, const Entity& entity, std::span<const EntityId> among = {}
);

/// Links anew each of the listed objects that carries links, with the others on
/// the list: copies follow the copies.
void relinkCopies(Document& document, std::span<const EntityId> copies);

/// Dimensions and hatches as they should be after the changes. One that has
/// been moved away, or has lost what it was linked to, is let go.
[[nodiscard]] std::vector<Entity> followers(const Document& document, const EntityChanges& changes);

/// What followers() would give if the objects `moving` became moved(object),
/// for previews. Looks at a limited number of followers.
[[nodiscard]] std::vector<Entity> followersOf(
    const Document& document,
    std::span<const EntityId> moving,
    const std::function<EntityGeometry(const Entity&)>& moved
);

} // namespace microcad::core::model
