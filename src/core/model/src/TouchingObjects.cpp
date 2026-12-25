#include <microcad/core/model/TouchingObjects.hpp>

#include <microcad/core/model/Document.hpp>
#include <microcad/core/model/EditGeometry.hpp>

#include <set>

namespace microcad::core::model {

namespace {

constexpr double kReach = 1e-6; ///< drawings from other programs are not exact

bool isShown(const Document& document, const Entity& entity) {
    const auto* layer = document.findLayer(entity.layerId);
    return layer == nullptr || (layer->visible && !layer->frozen);
}

} // namespace

std::vector<EntityId> withTouching(const Document& document, std::span<const EntityId> ids, bool chain) {
    std::set<EntityId> found{ids.begin(), ids.end()};
    std::vector<EntityId> toCheck{ids.begin(), ids.end()};
    while (!toCheck.empty()) {
        const auto* from = document.findEntity(toCheck.back());
        toCheck.pop_back();
        if (from == nullptr) {
            continue;
        }
        auto area = searchBounds(from->geometry);
        area.min = area.min - geometry::Vec2{kReach, kReach};
        area.max = area.max + geometry::Vec2{kReach, kReach};
        for (const auto* other : document.queryEntities(area)) {
            if (!found.contains(other->id) && isShown(document, *other) && touches(from->geometry, other->geometry, kReach)) {
                found.insert(other->id);
                if (chain) {
                    toCheck.push_back(other->id);
                }
            }
        }
    }
    return {found.begin(), found.end()};
}

} // namespace microcad::core::model
