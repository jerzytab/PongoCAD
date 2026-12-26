#pragma once

#include <pongocad/core/model/Entity.hpp>

#include <cstdint>
#include <span>
#include <vector>

namespace pongocad::core::model {

class Document;

/// Is `a` drawn before `b`, so that `b` may cover it? Both in the same space.
[[nodiscard]] bool isDrawnBefore(const Entity& a, const Entity& b) noexcept;

/// The first drawn comes first.
void sortForDrawing(std::vector<const Entity*>& entities);

/// All objects of the drawing; those of different spaces are mixed.
[[nodiscard]] std::vector<const Entity*> entitiesInDrawOrder(const Document& document);

/// The same as copies, for a block.
[[nodiscard]] std::vector<Entity> copiesInDrawOrder(const Document& document);

/// Ids of objects that are gone are left out.
[[nodiscard]] std::vector<EntityId> inDrawOrder(const Document& document, std::span<const EntityId> ids);

/// Hatches lie under everything else, or a solid one would cover its outline.
/// Not wipeouts, which are there to cover.
[[nodiscard]] bool isGroundHatch(const EntityGeometry& geometry) noexcept;

enum class DrawMove : std::uint8_t {
    Front,
    Back,
    Above, ///< right over the highest of the references
    Below  ///< right under the lowest of the references
};

/// What an object needs to be drawn in its place.
struct DrawPlace {
    EntityId id{};
    std::uint64_t key{0};
    bool ordered{false};

    friend bool operator==(const DrawPlace&, const DrawPlace&) = default;
};

/// The new places of the objects that change them when `ids` are moved; they
/// keep the order they have among themselves. Works in the current space. The
/// objects trade their places, so that new ones still come on top.
[[nodiscard]] std::vector<DrawPlace> placesAfterMove(
    const Document& document, std::span<const EntityId> ids, DrawMove move, std::span<const EntityId> references = {}
);

} // namespace pongocad::core::model
