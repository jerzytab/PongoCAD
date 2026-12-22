#include "fake_host.hpp"

#include <microcad/core/geometry/ConstructionLine.hpp>
#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/geometry/Region.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/tools/ToolInput.hpp>

#include <cmath>

using namespace microcad::test;

namespace {

double areaOf(const model::Entity& entity) {
    return std::abs(geo::signedArea(geometryOf<geo::Polyline>(entity)));
}

} // namespace

TEST_CASE("OBWIEDNIA draws the outline and the islands of an area", "[tools][boundary]") {
    FakeHost host;
    host.doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {100, 60}));
    host.doc.addEntity(geo::Circle{{30, 30}, 10});
    host.doc.addEntity(geo::LineSegment{{60, -10}, {60, 70}});
    geo::Text text;
    text.position = {5, 5};
    text.height = 3;
    text.content = "A";
    host.doc.addEntity(text); // no edge of anything
    auto tool = started(ToolKind::Boundary, host);
    CHECK_FALSE(tool->acquiresPoints());
    CHECK(tool->preview(host.doc, {}, {200, 0}).shapes.empty());
    CHECK(tool->preview(host.doc, {}, {10, 50}).shapes.size() == 2);

    tool->onPoint(host, {200, 0});
    CHECK(host.doc.entityCount() == 4);
    tool->onPoint(host, {10, 50});
    REQUIRE(host.doc.entityCount() == 6);
    CHECK(geo::isClose(areaOf(host.doc.entities()[4]), 3600.0));
    CHECK(geometryOf<geo::Polyline>(host.doc.entities()[4]).vertices.size() == 4);
    CHECK(geo::isClose(areaOf(host.doc.entities()[5]), 100.0 * geo::kPi));

    SECTION("one step to undo, and the drawing itself stays") {
        host.undo.undo(host.doc);
        CHECK(host.doc.entityCount() == 4);
    }
    SECTION("the new outline does not disturb the next areas") {
        tool->onPoint(host, {10, 50});
        CHECK(host.doc.entityCount() == 8);
        CHECK(geo::isClose(areaOf(host.doc.entities()[6]), 3600.0));
        tool->onPoint(host, {80, 30});
        REQUIRE(host.doc.entityCount() == 9);
        CHECK(geo::isClose(areaOf(host.doc.entities()[8]), 2400.0));
    }
    SECTION("without islands") {
        REQUIRE(applyTypedInput(*tool, host, "W", {0, 0}));
        tool->onPoint(host, {10, 50});
        CHECK(host.doc.entityCount() == 7);
    }
    SECTION("as a region with holes, which is remembered") {
        REQUIRE(applyTypedInput(*tool, host, "T", {0, 0}));
        tool->finish(host);
        CHECK(tool->isFinished());
        tool = started(ToolKind::Boundary, host);
        CHECK(host.prompts.back().find("region") != std::string::npos);
        tool->onPoint(host, {10, 50});
        REQUIRE(host.doc.entityCount() == 7);
        CHECK(geo::isClose(geometryOf<geo::Region>(host.doc.entities().back()).area(), 3600.0 - 100.0 * geo::kPi));
    }
}

TEST_CASE("OBWIEDNIA between construction lines and along an ellipse", "[tools][boundary]") {
    FakeHost host;
    SECTION("construction lines") {
        host.doc.addEntity(geo::ConstructionLine{{0, 0}, {1, 0}, false});
        host.doc.addEntity(geo::ConstructionLine{{0, 0}, {0, 1}, false});
        host.doc.addEntity(geo::ConstructionLine{{40, 0}, {-0.8, 0.6}, false});
        const auto tool = started(ToolKind::Boundary, host);
        tool->onPoint(host, {5, 5});
        REQUIRE(host.doc.entityCount() == 4);
        CHECK(geo::isClose(areaOf(host.doc.entities().back()), 600.0));
        tool->onPoint(host, {-5, 5});
        CHECK(host.doc.entityCount() == 4);
    }
    SECTION("an ellipse, also with its outline already there") {
        geo::Ellipse ellipse;
        ellipse.center = {10, 20};
        ellipse.majorAxis = {50, 0};
        ellipse.ratio = 0.5;
        host.doc.addEntity(ellipse);
        const auto tool = started(ToolKind::Boundary, host);
        for (std::size_t i = 1; i <= 3; ++i) {
            tool->onPoint(host, {10, 20});
            REQUIRE(host.doc.entityCount() == i + 1);
            CHECK(geo::isClose(areaOf(host.doc.entities().back()), 1250.0 * geo::kPi, 1e-3));
        }
        CHECK(geometryOf<geo::Polyline>(host.doc.entities()[3]).vertices.size()
              <= 2 * geometryOf<geo::Polyline>(host.doc.entities()[1]).vertices.size());
    }
}

TEST_CASE("Hatching inside outlines drawn over curves", "[tools][boundary][hatch]") {
    FakeHost host;
    geo::Ellipse ellipse;
    ellipse.center = {10, 20};
    ellipse.majorAxis = {30, 40};
    ellipse.ratio = 0.3;
    host.doc.addEntity(ellipse);
    host.doc.addEntity(geo::LineSegment{{-90, 19.5}, {110, 20.5}});
    const double half = 750.0 * geo::kPi / 2.0;
    const auto outline = started(ToolKind::Boundary, host);
    outline->onPoint(host, {12, 24});
    outline->onPoint(host, {8, 16});
    outline->onPoint(host, {12, 24});
    REQUIRE(host.doc.entityCount() == 5);
    const auto hatch = started(ToolKind::Hatch, host);
    hatch->onPoint(host, {8, 16});
    hatch->onPoint(host, {12, 24});
    REQUIRE(host.doc.entityCount() == 7);
    CHECK(geo::isClose(geometryOf<geo::Hatch>(host.doc.entities()[5]).area(), half, 0.5));
    CHECK(geo::isClose(geometryOf<geo::Hatch>(host.doc.entities()[6]).area(), half, 0.5));
}
