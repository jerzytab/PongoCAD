#include <pongocad/core/model/DrawOrder.hpp>

#include <pongocad/core/model/Document.hpp>

#include <algorithm>
#include <iterator>
#include <unordered_set>

namespace pongocad::core::model {

namespace {

/// Hatches lie under everything else, and pictures under them.
int rankOf(const Entity& entity) noexcept {
    if (entity.ordered) {
        return 2;
    }
    return std::holds_alternative<SheetView>(entity.geometry) || std::holds_alternative<RasterImage>(entity.geometry) ? 0
        : isGroundHatch(entity.geometry) ? 1 : 2;
}

std::uint64_t keyOf(const Entity& entity) noexcept {
    return entity.drawKey != 0 ? entity.drawKey : entity.id.value;
}

} // namespace

bool isGroundHatch(const EntityGeometry& geometry) noexcept {
    const auto* hatch = std::get_if<geometry::Hatch>(&geometry);
    return hatch != nullptr && !hatch->cover;
}

bool isDrawnBefore(const Entity& a, const Entity& b) noexcept {
    if (const int first = rankOf(a), second = rankOf(b); first != second) {
        return first < second;
    }
    if (const auto first = keyOf(a), second = keyOf(b); first != second) {
        return first < second;
    }
    return a.id < b.id;
}

void sortForDrawing(std::vector<const Entity*>& entities) {
    const auto before = [](const Entity* a, const Entity* b) { return isDrawnBefore(*a, *b); };
    if (!std::ranges::is_sorted(entities, before)) {
        std::ranges::sort(entities, before);
    }
}

std::vector<const Entity*> entitiesInDrawOrder(const Document& document) {
    std::vector<const Entity*> all;
    all.reserve(document.entityCount());
    for (const auto& entity : document.entities()) {
        all.push_back(&entity);
    }
    sortForDrawing(all);
    return all;
}

std::vector<Entity> copiesInDrawOrder(const Document& document) {
    std::vector<Entity> copies;
    copies.reserve(document.entityCount());
    for (const auto* entity : entitiesInDrawOrder(document)) {
        copies.push_back(*entity);
    }
    return copies;
}

std::vector<EntityId> inDrawOrder(const Document& document, std::span<const EntityId> ids) {
    std::vector<const Entity*> found;
    for (const auto id : ids) {
        if (const auto* entity = document.findEntity(id)) {
            found.push_back(entity);
        }
    }
    sortForDrawing(found);
    std::vector<EntityId> out;
    out.reserve(found.size());
    std::ranges::transform(found, std::back_inserter(out), &Entity::id);
    return out;
}

std::vector<DrawPlace> placesAfterMove(
    const Document& document, std::span<const EntityId> ids, DrawMove move, std::span<const EntityId> references
) {
    std::vector<const Entity*> before;
    for (const auto& entity : document.entities()) {
        if (entity.space == document.currentSpace()) {
            before.push_back(&entity);
        }
    }
    sortForDrawing(before);

    std::unordered_set<std::uint64_t> moving;
    for (const auto id : ids) {
        moving.insert(id.value);
    }
    std::unordered_set<std::uint64_t> fixed;
    for (const auto id : references) {
        if (!moving.contains(id.value)) {
            fixed.insert(id.value);
        }
    }
    std::vector<const Entity*> moved;
    std::vector<const Entity*> after;
    after.reserve(before.size());
    for (const auto* entity : before) {
        (moving.contains(entity->id.value) ? moved : after).push_back(entity);
    }
    const auto isReference = [&](const Entity* entity) { return fixed.contains(entity->id.value); };
    auto at = after.end();
    if (move == DrawMove::Back) {
        at = after.begin();
    } else if (move == DrawMove::Below) {
        at = std::ranges::find_if(after, isReference);
    } else if (move == DrawMove::Above) {
        at = std::find_if(after.rbegin(), after.rend(), isReference).base();
    }
    if ((move == DrawMove::Above || move == DrawMove::Below) && std::ranges::none_of(after, isReference)) {
        return {};
    }
    after.insert(at, moved.begin(), moved.end());
    if (after == before) {
        return {};
    }

    std::vector<std::uint64_t> keys;
    keys.reserve(before.size());
    std::ranges::transform(before, std::back_inserter(keys), [](const Entity* e) { return keyOf(*e); });
    std::ranges::sort(keys);
    std::vector<DrawPlace> places;
    for (std::size_t i = 0; i < after.size(); ++i) {
        const auto& entity = *after[i];
        // From now on hatches are where they are put.
        const bool ordered = entity.ordered || rankOf(entity) != 2;
        if (keys[i] != keyOf(entity) || ordered != entity.ordered) {
            places.push_back({entity.id, keys[i], ordered});
        }
    }
    return places;
}

} // namespace pongocad::core::model
