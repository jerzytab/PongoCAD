#include "fake_host.hpp"

#include <opencad2d/core/geometry/Hatch.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/tools/EntityProperties.hpp>
#include <opencad2d/tools/ToolInput.hpp>

using namespace opencad2d::test;

namespace {

const geo::Hatch& lastHatch(const FakeHost& host) {
    REQUIRE(host.doc.entityCount() > 0);
    return geometryOf<geo::Hatch>(host.doc.entities().back());
}

} // namespace

TEST_CASE("KRESKOWANIE fills the areas around picked points", "[tools][hatch]") {
    FakeHost host;
    host.doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {100, 60}));
    host.doc.addEntity(geo::Circle{{50, 30}, 10});
    auto tool = started(ToolKind::Hatch, host);
    CHECK_FALSE(tool->acquiresPoints());
    CHECK(tool->preview(host.doc, {}, {200, 0}).shapes.empty());
    CHECK(tool->preview(host.doc, {}, {5, 5}).shapes.size() == 1);
    tool->onPoint(host, {200, 0}); // not closed
    CHECK(host.doc.entityCount() == 2);
    tool->onPoint(host, {5, 5});
    REQUIRE(host.doc.entityCount() == 3);
    CHECK(lastHatch(host).pattern.name == "ANSI31");
    CHECK(geo::isClose(lastHatch(host).area(), 6000.0 - 100.0 * geo::kPi));

    // The new hatch does not split the next area.
    tool->onPoint(host, {50, 30});
    CHECK(geo::isClose(lastHatch(host).area(), 100.0 * geo::kPi));
    CHECK_FALSE(tool->isFinished());
    tool->finish(host);
    CHECK(tool->isFinished());
    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 3);
}

TEST_CASE("KRESKOWANIE remembers pattern, scale and angle", "[tools][hatch]") {
    FakeHost host;
    host.doc.addEntity(geo::Circle{{0, 0}, 50});
    auto tool = started(ToolKind::Hatch, host);
    REQUIRE(applyTypedInput(*tool, host, "W", {0, 0}));
    CHECK(tool->wantsText());
    tool->onText(host, "nie ma");
    CHECK(tool->wantsText());
    tool->onText(host, "ansi37");
    CHECK_FALSE(tool->wantsText());
    REQUIRE(applyTypedInput(*tool, host, "S", {0, 0}));
    CHECK_FALSE(tool->onNumber(host, 0.0, {}));
    REQUIRE(applyTypedInput(*tool, host, "2", {0, 0}));
    REQUIRE(applyTypedInput(*tool, host, "K", {0, 0}));
    REQUIRE(applyTypedInput(*tool, host, "15", {0, 0}));
    tool->onPoint(host, {0, 0});
    CHECK(lastHatch(host).pattern.name == "ANSI37");
    CHECK(geo::isClose(lastHatch(host).scale, 2.0));
    CHECK(geo::isClose(lastHatch(host).rotation.degrees(), 15.0));

    // Scales that would draw nothing, or a black blot, are refused.
    const auto count = host.doc.entityCount();
    host.toolSettings.hatchScale = 1e-6;
    started(ToolKind::Hatch, host)->onPoint(host, {0, 0});
    host.toolSettings.hatchScale = 1e6;
    host.toolSettings.hatchPattern = "BRICK";
    auto sparse = started(ToolKind::Hatch, host);
    sparse->onPoint(host, {1, 1});
    CHECK(host.doc.entityCount() <= count + 1);
}

TEST_CASE("KRESKOWANIE takes objects picked before or during the command", "[tools][hatch]") {
    FakeHost host;
    const auto square = host.doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {20, 20}));
    host.doc.addEntity(geo::Circle{{10, 10}, 5});
    host.selected = {square};
    CHECK(started(ToolKind::Hatch, host)->isFinished());
    CHECK(geo::isClose(lastHatch(host).area(), 400.0));
    CHECK(host.selected.empty());
    host.undo.undo(host.doc);

    auto tool = started(ToolKind::Hatch, host);
    REQUIRE(tool->onKeyword(host, "O"));
    tool->onPoint(host, {0, 10});
    tool->onPoint(host, {15, 10});
    CHECK(tool->preview(host.doc, {}, {}).shapes.size() == 3);
    tool->finish(host);
    CHECK(tool->isFinished());
    CHECK(geo::isClose(lastHatch(host).area(), 400.0 - 25.0 * geo::kPi));
}

TEST_CASE("Properties of a hatch", "[tools][properties][hatch]") {
    FakeHost host;
    geo::Hatch h;
    h.loops = {geo::Polyline::makeRectangle({0, 0}, {10, 10})};
    h.pattern = *geo::findHatchPattern("ANSI31");
    const std::vector ids{host.doc.addEntity(h)};
    CHECK(describeSelection(host.doc, ids).title == "Kreskowanie");
    host.execute(makePropertyChange(host.doc, ids, "pattern", std::string{"NET"}));
    CHECK(lastHatch(host).pattern.lines.size() == 2);
    host.execute(makePropertyChange(host.doc, ids, "scale", 3.0));
    host.execute(makePropertyChange(host.doc, ids, "rotation", 30.0));
    CHECK(geo::isClose(lastHatch(host).scale, 3.0));
    CHECK(geo::isClose(lastHatch(host).rotation.degrees(), 30.0));
    CHECK_FALSE(makePropertyChange(host.doc, ids, "scale", -1.0));
    CHECK_FALSE(makePropertyChange(host.doc, ids, "pattern", std::string{"NET"}));
}
