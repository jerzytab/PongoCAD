// GROUP, UNGROUP and ALIGN, and what happens to groups when objects are copied or divided.

#include "fake_host.hpp"

#include <microcad/core/commands/Paste.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Groups.hpp>
#include <microcad/tools/ToolInput.hpp>

#include <array>

using namespace microcad::test;
namespace commands = microcad::core::commands;

namespace {

/// Two lines in a group and one that is in none.
struct Grouped : FakeHost {
    model::EntityId a{doc.addEntity(geo::LineSegment{{0, 0}, {100, 0}})};
    model::EntityId b{doc.addEntity(geo::LineSegment{{0, 50}, {100, 50}})};
    model::EntityId other{doc.addEntity(geo::LineSegment{{0, 90}, {100, 90}})};

    Grouped() {
        selected = {a, b};
        REQUIRE(started(ToolKind::Group, *this)->isFinished());
    }
    [[nodiscard]] model::GroupPtr groupOf(model::EntityId id) const { return doc.findEntity(id)->group; }
};

const geo::LineSegment& lineOf(const FakeHost& host, model::EntityId id) {
    return geometryOf<geo::LineSegment>(*host.doc.findEntity(id));
}

} // namespace

TEST_CASE("GROUP joins objects and UNGROUP takes them apart", "[tools][group]") {
    Grouped host;
    REQUIRE(host.groupOf(host.a));
    CHECK(host.groupOf(host.a) == host.groupOf(host.b));
    CHECK_FALSE(host.groupOf(host.other));
    CHECK(model::withTheirGroups(host.doc, std::array{host.b}).size() == 2);
    CHECK(model::withTheirGroups(host.doc, std::array{host.other}).size() == 1);

    host.selected = {host.b}; // one is enough
    CHECK(started(ToolKind::Ungroup, host)->isFinished());
    CHECK(model::groupsOf(host.doc).empty());
    host.undoLast();
    CHECK(host.groupOf(host.a) == host.groupOf(host.b));
    host.undoLast();
    CHECK(model::groupsOf(host.doc).empty());

    host.selected = {host.a};
    CHECK(started(ToolKind::Group, host)->isFinished());
    CHECK(started(ToolKind::Ungroup, host)->isFinished());
    CHECK_FALSE(host.undo.canUndo());
}

TEST_CASE("Copies of a whole group are a group of their own", "[tools][group]") {
    Grouped host;
    host.selected = {host.a, host.b, host.other};
    const auto tool = started(ToolKind::Copy, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {500, 0});
    tool->onPoint(host, {900, 0});
    const auto groups = model::groupsOf(host.doc);
    REQUIRE(groups.size() == 3);
    CHECK(std::ranges::all_of(groups, [](const auto& group) { return group.objects.size() == 2; }));
    host.undoLast();
    host.undoLast();
    CHECK(model::groupsOf(host.doc).size() == 1);

    host.selected = {host.a}; // a part of it
    const auto one = started(ToolKind::Copy, host);
    one->onPoint(host, {0, 0});
    one->onPoint(host, {500, 0});
    REQUIRE(model::groupsOf(host.doc).size() == 1);
    CHECK(model::groupsOf(host.doc).front().objects.size() == 2);
}

TEST_CASE("Erased objects come back to their group and pieces stay in it", "[tools][group]") {
    Grouped host;
    const auto group = host.groupOf(host.a);
    host.selected = {host.a};
    static_cast<void>(started(ToolKind::Erase, host));
    host.undoLast();
    REQUIRE(host.doc.findEntity(host.a));
    CHECK(host.groupOf(host.a) == group);

    const auto cut = started(ToolKind::Break, host);
    cut->onPoint(host, {40, 0});
    cut->onPoint(host, {60, 0});
    REQUIRE(host.doc.entityCount() == 4);
    CHECK(model::groupsOf(host.doc).front().objects.size() == 3);
}

TEST_CASE("Pasted groups are new ones without a name", "[commands][group]") {
    Grouped host;
    const auto named = std::make_shared<const model::ObjectGroup>("Door", "wooden");
    host.execute(commands::setGroup(host.doc, std::array{host.a, host.b}, named));
    const auto objects = std::make_shared<const model::Document>(commands::copyOfObjects(host.doc, std::array{host.a, host.b}));
    REQUIRE(model::groupsOf(*objects).size() == 1);
    CHECK(model::groupsOf(*objects).front().group->name == "Door");
    host.execute(std::make_unique<commands::PasteCommand>(objects, geo::Vec2{10, 10}));
    const auto groups = model::groupsOf(host.doc);
    REQUIRE(groups.size() == 2);
    CHECK(groups.back().group->name.empty());
    CHECK(groups.back().objects.size() == 2);
}

TEST_CASE("ALIGN moves, turns and scales by two pairs of points", "[tools][align]") {
    FakeHost host;
    const auto id = host.doc.addEntity(geo::LineSegment{{0, 0}, {100, 0}});
    host.selected = {id};
    const auto twoPairs = [&] {
        auto tool = started(ToolKind::AlignObjects, host);
        tool->onPoint(host, {0, 0});
        tool->onPoint(host, {10, 20});
        tool->onPoint(host, {0, 0}); // not another point
        tool->onPoint(host, {100, 0});
        tool->onPoint(host, {10, 220});
        REQUIRE_FALSE(tool->acquiresPoints());
        return tool;
    };
    SECTION("moved only") {
        const auto tool = started(ToolKind::AlignObjects, host);
        tool->onPoint(host, {0, 0});
        tool->finish(host);
        REQUIRE_FALSE(tool->isFinished());
        tool->onPoint(host, {10, 20});
        tool->finish(host);
        CHECK(tool->isFinished());
        CHECK(geo::areClose(lineOf(host, id).end, {110, 20}));
    }
    SECTION("turned") {
        twoPairs()->finish(host);
        CHECK(geo::areClose(lineOf(host, id).start, {10, 20}));
        CHECK(geo::areClose(lineOf(host, id).end, {10, 120}));
    }
    SECTION("scaled as well") {
        CHECK(twoPairs()->onKeyword(host, "Y"));
        CHECK(geo::areClose(lineOf(host, id).end, {10, 220}));
        host.undoLast(); // one step
        CHECK(geo::areClose(lineOf(host, id).end, {100, 0}));
        CHECK_FALSE(host.undo.canUndo());
    }
}

TEST_CASE("A name and a description are given to a group while its objects are selected", "[tools][group]") {
    Grouped host;
    host.selected = {host.a, host.b};
    static_cast<void>(started(ToolKind::Ungroup, host));

    host.selected.clear();
    const auto make = [&](const char* name, const char* description, std::vector<model::EntityId> ids) {
        host.selected.clear();
        const auto tool = started(ToolKind::Group, host);
        CHECK(tool->wantsMoreObjects());
        CHECK(microcad::tools::applyTypedInput(*tool, host, "_N", {}));
        CHECK(tool->wantsText());
        CHECK_FALSE(tool->wantsMoreObjects());
        tool->onText(host, name);
        if (tool->wantsText()) {
            return false;
        }
        CHECK(microcad::tools::applyTypedInput(*tool, host, "_D", {}));
        tool->onText(host, description);
        CHECK(tool->wantsMoreObjects());
        CHECK_FALSE(microcad::tools::applyTypedInput(*tool, host, "X", {}));
        host.selected = std::move(ids);
        tool->start(host);
        return tool->isFinished();
    };
    REQUIRE(make("  North wall ", "Brick, 25 cm", {host.a, host.b}));
    CHECK(host.groupOf(host.a)->name == "North wall");
    CHECK(host.groupOf(host.a)->description == "Brick, 25 cm");
    CHECK(host.groupOf(host.a) == host.groupOf(host.b));

    CHECK_FALSE(make("north WALL", "", {}));
    CHECK_FALSE(make("a/b", "", {}));
    REQUIRE(make("", "", {host.a, host.other})); // Enter: none
    CHECK(host.groupOf(host.a)->name.empty());
}

TEST_CASE("Groups are renamed and taken apart in one step", "[tools][group]") {
    Grouped host;
    const auto c = host.doc.addEntity(geo::LineSegment{{0, 200}, {100, 200}});
    host.selected = {host.other, c};
    static_cast<void>(started(ToolKind::Group, host));

    const auto first = host.groupOf(host.a);
    const auto second = host.groupOf(c);
    const auto named = std::make_shared<const model::ObjectGroup>(model::ObjectGroup{.name = "Stairs"});
    host.execute(commands::changeGroups(host.doc, std::array{commands::GroupChange{first, named}, commands::GroupChange{second, nullptr}}));
    CHECK(host.groupOf(host.a) == named);
    CHECK(host.groupOf(host.b) == named);
    CHECK_FALSE(host.groupOf(c));
    CHECK(model::isGroupName(host.doc, "STAIRS"));
    host.undoLast();
    CHECK(host.groupOf(host.b) == first);
    CHECK(host.groupOf(host.other) == second);
    CHECK_FALSE(model::isGroupName(host.doc, "Stairs"));
    CHECK(commands::changeGroups(host.doc, {}) == nullptr);
}
