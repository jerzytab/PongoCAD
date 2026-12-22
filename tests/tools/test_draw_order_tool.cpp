// PORZĄDEKRYS and its four short forms.

#include "fake_host.hpp"

#include <microcad/core/model/DrawOrder.hpp>

using namespace microcad::test;
using Ids = std::vector<model::EntityId>;

namespace {

Ids order(const FakeHost& host) {
    Ids ids;
    for (const auto* entity : model::entitiesInDrawOrder(host.doc)) {
        ids.push_back(entity->id);
    }
    return ids;
}

} // namespace

TEST_CASE("PORZADEKRYS asks where to put the objects", "[tools][draworder]") {
    FakeHost host;
    const auto a = host.doc.addEntity(geo::Circle{{0, 0}, 1});
    const auto b = host.doc.addEntity(geo::Circle{{1, 0}, 1});
    const auto c = host.doc.addEntity(geo::Circle{{2, 0}, 1});
    host.selected = {a};
    auto tool = started(ToolKind::DrawOrder, host);
    CHECK_FALSE(tool->isFinished());
    CHECK_FALSE(tool->wantsMoreObjects());

    SECTION("front") {
        REQUIRE(tool->onKeyword(host, "W"));
        CHECK(order(host) == Ids{b, c, a});
        CHECK(host.prompts.back() == "PORZĄDEKRYS Przesunięto obiektów: 1");
        CHECK(host.selected.empty());
        host.undo.undo(host.doc);
        CHECK(order(host) == Ids{a, b, c});
    }
    SECTION("Enter means the back") {
        tool->finish(host);
        CHECK(tool->isFinished());
        CHECK(host.prompts.back() == "PORZĄDEKRYS Obiekty już są w tym miejscu.");
        CHECK_FALSE(host.undo.canUndo());
    }
    SECTION("above another one") {
        REQUIRE(tool->onKeyword(host, "N"));
        CHECK(tool->wantsMoreObjects());
        CHECK_FALSE(tool->onKeyword(host, "W")); // the choice is made
        host.selected = {a};
        tool->start(host);
        CHECK(tool->wantsMoreObjects()); // not above itself
        host.selected = {a, b};
        tool->start(host);
        CHECK(tool->isFinished());
        CHECK(order(host) == Ids{b, a, c});
    }
    SECTION("the short forms") {
        host.selected = {c};
        CHECK(started(ToolKind::SendToBack, host)->isFinished());
        CHECK(order(host) == Ids{c, a, b});
        host.selected = {a};
        CHECK(started(ToolKind::BringToFront, host)->isFinished());
        CHECK(order(host) == Ids{c, b, a});
        host.selected = {a};
        const auto below = started(ToolKind::SendBelow, host);
        host.selected = {b};
        below->start(host);
        CHECK(order(host) == Ids{c, a, b});
        host.selected = {c};
        const auto above = started(ToolKind::BringAbove, host);
        above->finish(host); // no references
        CHECK(above->isFinished());
        CHECK(order(host) == Ids{c, a, b});
    }
}
