#include <opencad2d/core/model/SelectionSet.hpp>

#include <algorithm>

namespace opencad2d::core::model {

bool SelectionSet::contains(EntityId id) const noexcept {
    return members_.contains(id.value);
}

std::span<const EntityId> SelectionSet::ids() const noexcept {
    return order_;
}

std::size_t SelectionSet::size() const noexcept {
    return order_.size();
}

bool SelectionSet::empty() const noexcept {
    return order_.empty();
}

bool SelectionSet::add(EntityId id) {
    if (!members_.insert(id.value).second) {
        return false;
    }
    order_.push_back(id);
    ++revision_;
    return true;
}

bool SelectionSet::remove(EntityId id) {
    if (members_.erase(id.value) == 0) {
        return false;
    }
    std::erase(order_, id);
    ++revision_;
    return true;
}

void SelectionSet::removeAll(std::span<const EntityId> idsToRemove) {
    std::size_t erased = 0;
    for (const auto id : idsToRemove) {
        erased += members_.erase(id.value);
    }
    if (erased == 0) {
        return;
    }
    // Whatever is no longer a member goes, in one pass.
    std::erase_if(order_, [this](EntityId id) { return !members_.contains(id.value); });
    ++revision_;
}

void SelectionSet::removeIf(const std::function<bool(EntityId)>& predicate) {
    const auto removed = std::erase_if(order_, predicate);
    if (removed == 0) {
        return;
    }
    rebuildMembers();
    ++revision_;
}

void SelectionSet::clear() noexcept {
    if (order_.empty()) {
        return;
    }
    order_.clear();
    members_.clear();
    ++revision_;
}

std::uint64_t SelectionSet::revision() const noexcept {
    return revision_;
}

void SelectionSet::rebuildMembers() {
    members_.clear();
    members_.reserve(order_.size());
    for (const auto id : order_) {
        members_.insert(id.value);
    }
}

} // namespace opencad2d::core::model
