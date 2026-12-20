#include <catch2/catch_test_macros.hpp>

#include <opencad2d/core/model/SelectionSet.hpp>

#include <array>
#include <vector>

namespace {

using opencad2d::core::model::EntityId;
using opencad2d::core::model::SelectionSet;

std::vector<EntityId> idsOf(const SelectionSet& set) {
    return {set.ids().begin(), set.ids().end()};
}

} // namespace

TEST_CASE("SelectionSet keeps insertion order and unique members", "[core][model][selection]") {
    SelectionSet set;
    CHECK(set.empty());
    CHECK(set.add(EntityId{3}));
    CHECK(set.add(EntityId{1}));
    CHECK_FALSE(set.add(EntityId{3}));
    CHECK(set.add(EntityId{2}));

    CHECK(set.size() == 3);
    CHECK(idsOf(set) == std::vector<EntityId>{EntityId{3}, EntityId{1}, EntityId{2}});
    CHECK(set.contains(EntityId{1}));
    CHECK_FALSE(set.contains(EntityId{4}));
}

TEST_CASE("SelectionSet removal keeps the remaining order", "[core][model][selection]") {
    SelectionSet set;
    for (std::uint64_t v = 1; v <= 6; ++v) {
        set.add(EntityId{v});
    }

    CHECK(set.remove(EntityId{2}));
    CHECK_FALSE(set.remove(EntityId{2}));
    CHECK_FALSE(set.contains(EntityId{2}));

    const std::array batch{EntityId{4}, EntityId{99}, EntityId{6}};
    set.removeAll(batch);
    CHECK(idsOf(set) == std::vector<EntityId>{EntityId{1}, EntityId{3}, EntityId{5}});

    set.removeIf([](EntityId id) { return id.value == 3; });
    CHECK(idsOf(set) == std::vector<EntityId>{EntityId{1}, EntityId{5}});
    CHECK_FALSE(set.contains(EntityId{3}));
    CHECK(set.contains(EntityId{5}));

    set.clear();
    CHECK(set.empty());
    CHECK_FALSE(set.contains(EntityId{1}));
}

TEST_CASE("SelectionSet revision changes only on real changes", "[core][model][selection]") {
    SelectionSet set;
    auto last = set.revision();
    const auto changed = [&] {
        const bool result = set.revision() != last;
        last = set.revision();
        return result;
    };

    set.add(EntityId{1});
    CHECK(changed());
    set.add(EntityId{1});
    CHECK_FALSE(changed());
    set.remove(EntityId{7});
    CHECK_FALSE(changed());
    const std::array none{EntityId{8}};
    set.removeAll(none);
    CHECK_FALSE(changed());
    set.removeIf([](EntityId) { return false; });
    CHECK_FALSE(changed());
    set.remove(EntityId{1});
    CHECK(changed());
    set.clear();
    CHECK_FALSE(changed());
}
