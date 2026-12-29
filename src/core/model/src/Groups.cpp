#include <pongocad/core/model/Groups.hpp>
#include <pongocad/core/model/Names.hpp>

#include <algorithm>
#include <map>
#include <set>

namespace pongocad::core::model {

std::vector<GroupMembers> groupsOf(const Document& document) {
    std::vector<GroupMembers> out;
    std::map<const ObjectGroup*, std::size_t> places;
    for (const auto& entity : document.entities()) {
        if (entity.group) {
            const auto [place, isNew] = places.try_emplace(entity.group.get(), out.size());
            if (isNew) {
                out.push_back({entity.group, {}});
            }
            out[place->second].objects.push_back(entity.id);
        }
    }
    return out;
}

bool isGroupName(const Document& document, std::string_view name) {
    return std::ranges::any_of(document.entities(), [&](const Entity& entity) { return entity.group && sameName(entity.group->name, name); });
}

std::vector<EntityId> withTheirGroups(const Document& document, std::span<const EntityId> ids) {
    std::vector<EntityId> out{ids.begin(), ids.end()};
    std::set<const ObjectGroup*> groups;
    for (const auto id : ids) {
        if (const auto* entity = document.findEntity(id); entity != nullptr && entity->group) {
            groups.insert(entity->group.get());
        }
    }
    if (groups.empty()) {
        return out;
    }
    const std::set<EntityId> known{ids.begin(), ids.end()};
    for (const auto& entity : document.entities()) {
        if (entity.group && groups.contains(entity.group.get()) && !known.contains(entity.id)) {
            out.push_back(entity.id);
        }
    }
    return out;
}

void groupCopies(Document& target, const Document& source, std::span<const CopyMap> copies, bool named) {
    const auto groups = groupsOf(source);
    for (const auto& copyOf : copies) {
        for (const auto& [group, objects] : groups) {
            if (objects.size() < 2 || !std::ranges::all_of(objects, [&](auto id) { return copyOf.contains(id); })) {
                continue;
            }
            const auto own = std::make_shared<const ObjectGroup>(named ? *group : ObjectGroup{.description = group->description});
            for (const auto id : objects) {
                if (const auto* entity = target.findEntity(copyOf.at(id))) {
                    auto copy = *entity;
                    copy.group = own;
                    target.updateEntity(copy);
                }
            }
        }
    }
}

} // namespace pongocad::core::model
