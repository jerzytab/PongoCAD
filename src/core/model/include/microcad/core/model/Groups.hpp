#pragma once

// Groups: objects that are selected together without being made into a block.

#include <microcad/core/model/BlockTies.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/core/model/Ids.hpp>

#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace microcad::core::model {

using GroupPtr = std::shared_ptr<const ObjectGroup>;

struct GroupMembers {
    GroupPtr group;
    std::vector<EntityId> objects;
};

/// Every group of the drawing with its objects.
[[nodiscard]] std::vector<GroupMembers> groupsOf(const Document& document);

/// Whether a group has that name, whatever the case of its letters.
[[nodiscard]] bool isGroupName(const Document& document, std::string_view name);

/// `ids` and all that is in one group with any of them.
[[nodiscard]] std::vector<EntityId> withTheirGroups(const Document& document, std::span<const EntityId> ids);

/// Copies of a whole group, each map being one time it was copied, make a group
/// of their own. It has no name, unless `named`.
void groupCopies(Document& target, const Document& source, std::span<const CopyMap> copies, bool named = false);

} // namespace microcad::core::model
