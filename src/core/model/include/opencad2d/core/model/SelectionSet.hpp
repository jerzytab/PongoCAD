#pragma once

#include <opencad2d/core/model/Ids.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <unordered_set>
#include <vector>

namespace opencad2d::core::model {

/// The selected entities: insertion order (what tools iterate) plus O(1)
/// membership (what rendering and hit-testing ask per entity).
class SelectionSet {
public:
    [[nodiscard]] bool contains(EntityId id) const noexcept;
    [[nodiscard]] std::span<const EntityId> ids() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] bool empty() const noexcept;

    /// Returns false if `id` was already selected.
    bool add(EntityId id);
    /// Returns false if `id` was not selected.
    bool remove(EntityId id);
    /// Removes many ids in one pass over the selection.
    void removeAll(std::span<const EntityId> idsToRemove);
    void removeIf(const std::function<bool(EntityId)>& predicate);
    void clear() noexcept;

    /// Changes whenever the selection changes (cache key for rendering).
    [[nodiscard]] std::uint64_t revision() const noexcept;

private:
    void rebuildMembers();

    std::vector<EntityId> order_{};
    std::unordered_set<std::uint64_t> members_{};
    std::uint64_t revision_{0};
};

} // namespace opencad2d::core::model
