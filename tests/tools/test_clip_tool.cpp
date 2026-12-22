// PRZYTNIJODNOŚNIK.

#include "fake_host.hpp"

#include <microcad/core/commands/References.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>

#include <algorithm>

using namespace microcad::test;

namespace {

/// Lines at heights 0, 10 ... 90, placed at 100,0 in double size.
void attach(FakeHost& host, const char* name = "mapa") {
    model::Document map;
    for (int i = 0; i < 10; ++i) {
        map.addEntity(geo::LineSegment{{0.0, 10.0 * i}, {100.0, 10.0 * i}});
    }
    host.execute(std::make_unique<microcad::core::commands::AttachReferenceCommand>(
        name, std::string{"C:/"} + name + ".mcad", std::make_shared<const model::Document>(map),
        microcad::core::commands::ReferencePlace{{100.0, 0.0}, 2.0, {}, true}
    ));
}

const model::Insert& underlay(const FakeHost& host) {
    const auto at = std::ranges::find_if(host.doc.entities(), [](const auto& e) { return std::holds_alternative<model::Insert>(e.geometry); });
    REQUIRE(at != host.doc.entities().end());
    return std::get<model::Insert>(at->geometry);
}

std::size_t shown(const FakeHost& host) {
    model::Entity whole;
    whole.geometry = underlay(host);
    return model::partsOf(whole).size();
}

} // namespace

TEST_CASE("The only underlay is clipped with two points", "[tools][clip]") {
    FakeHost host;
    attach(host);
    auto tool = started(ToolKind::ClipInsert, host);
    CHECK(tool->acquiresPoints());
    CHECK_FALSE(tool->onKeyword(host, "U")); // nothing to remove yet
    tool->onPoint(host, {150.0, 15.0});
    CHECK(tool->preview(host.doc, {}, {200.0, 65.0}).shapes.size() == 1);
    tool->onPoint(host, {150.0, 65.0}); // no width
    CHECK_FALSE(tool->isFinished());
    tool->onPoint(host, {200.0, 65.0});
    CHECK(tool->isFinished());
    CHECK(shown(host) == 3); // at 20, 40 and 60
    CHECK(geo::areClose(underlay(host).clip.outline.front(), {25.0, 7.5}));
    host.undoLast();
    CHECK(shown(host) == 10);
}

TEST_CASE("Clip is turned off, on and removed", "[tools][clip]") {
    FakeHost host;
    attach(host);
    started(ToolKind::ClipInsert, host)->onPoint(host, {0.0, 0.0});
    CHECK(shown(host) == 10);
    auto tool = started(ToolKind::ClipInsert, host);
    tool->onPoint(host, {150.0, 15.0});
    tool->onPoint(host, {200.0, 65.0});
    CHECK_FALSE(started(ToolKind::ClipInsert, host)->onKeyword(host, "T"));
    CHECK(started(ToolKind::ClipInsert, host)->onKeyword(host, "N"));
    CHECK(shown(host) == 10);
    CHECK(started(ToolKind::ClipInsert, host)->onKeyword(host, "TAK"));
    CHECK(shown(host) == 3);
    CHECK(started(ToolKind::ClipInsert, host)->onKeyword(host, "U"));
    CHECK_FALSE(underlay(host).clip.isSet());
}

TEST_CASE("Polygon or a drawn shape makes the outline", "[tools][clip]") {
    FakeHost host;
    attach(host);
    auto tool = started(ToolKind::ClipInsert, host);
    REQUIRE(tool->onKeyword(host, "WIELOBOK"));
    tool->onPoint(host, {150.0, 15.0});
    tool->onPoint(host, {250.0, 15.0});
    tool->finish(host); // two corners are too few
    CHECK_FALSE(tool->isFinished());
    tool->onPoint(host, {0.0, 0.0});
    CHECK(tool->onKeyword(host, "C"));
    tool->onPoint(host, {200.0, 65.0});
    tool->finish(host);
    CHECK(tool->isFinished());
    CHECK(underlay(host).clip.outline.size() == 3);

    host.doc.addEntity(geo::Circle{{500.0, 500.0}, 30.0});
    host.doc.addEntity(geo::LineSegment{{500.0, 600.0}, {600.0, 600.0}});
    tool = started(ToolKind::ClipInsert, host);
    REQUIRE(tool->onKeyword(host, "O"));
    tool->onPoint(host, {500.0, 600.0});
    CHECK_FALSE(tool->isFinished());
    tool->onPoint(host, {500.0, 500.0});
    CHECK(tool->isFinished());
    CHECK(underlay(host).clip.outline.size() > 16);
}

TEST_CASE("With more underlays one is pointed at or named", "[tools][clip]") {
    FakeHost host;
    attach(host);
    attach(host, "plan");
    auto tool = started(ToolKind::ClipInsert, host);
    CHECK_FALSE(tool->acquiresPoints());
    tool->onPoint(host, {-500.0, 0.0});
    CHECK_FALSE(tool->acquiresPoints());
    tool->onPoint(host, {150.0, 20.0});
    CHECK(tool->acquiresPoints());

    host.settings().clipReference = "plan";
    tool = started(ToolKind::ClipInsert, host);
    CHECK(tool->acquiresPoints());
    CHECK(host.prompts.back().contains("plan"));
    CHECK(host.settings().clipReference.empty());
}
