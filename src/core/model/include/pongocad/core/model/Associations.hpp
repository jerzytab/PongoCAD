#pragma once

// Dimensions, hatches, strokes of slopes, centre marks and sheet views that follow other objects.

#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Entity.hpp>
#include <pongocad/core/model/Ids.hpp>
#include <pongocad/core/model/Links.hpp>

#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace pongocad::core::model {

[[nodiscard]] bool canBeLinked(const EntityGeometry& geometry) noexcept;

/// What follows the objects it lies on from the moment it is drawn. A line or a
/// sheet view only does when a command says so.
[[nodiscard]] bool isLinkedWhenDrawn(const EntityGeometry& geometry) noexcept;

/// What the dimension or hatch lies on, found by its points and loops among
/// the visible objects of its space, or among the listed ones (sorted) only.
/// On a sheet also among those of the model, seen through its views; a list then
/// says which views. Null when there is nothing to follow.
/// Of a line: the circle whose centre mark it is part of; one that has links
/// already looks for a circle in the same relation to it. Of a sheet view: the
/// object with its outline.
[[nodiscard]] std::shared_ptr<const Links> linksOf(
    const Document& document, const Entity& entity, std::span<const EntityId> among = {}
);

/// How many model units there are in one of the sheet, for a dimension whose
/// points lie on what a view shows; 1 for any other.
[[nodiscard]] double viewFactorOf(const Document& document, const geometry::Dimension& dimension, SpaceId space);

/// Links anew each of the listed objects that carries links, with the others on
/// the list: copies follow the copies. Strokes of a slope whose edges are not
/// both there follow those between which they lie, and lines of a centre mark the circle around them.
void relinkCopies(Document& document, std::span<const EntityId> copies);

/// Dimensions and hatches as they should be after the changes. One that has
/// been moved away, or has lost what it was linked to, is let go. New strokes of
/// a slope come in a block with the name of the old one, or a new name when
/// something else uses that one.
[[nodiscard]] std::vector<Entity> followers(const Document& document, const EntityChanges& changes);

/// Followers that others may follow in turn: followers() has to be asked once
/// more when they are in the drawing.
[[nodiscard]] EntityChanges furtherChanges(std::span<const Entity> followers);

/// What followers() would give if the objects `moving` became moved(object),
/// for previews. Looks at a limited number of followers.
[[nodiscard]] std::vector<Entity> followersOf(
    const Document& document,
    std::span<const EntityId> moving,
    const std::function<EntityGeometry(const Entity&)>& moved
);

} // namespace pongocad::core::model
