// DONUT and WIPEOUT.

#include "fake_host.hpp"

#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/DrawOrder.hpp>
#include <pongocad/tools/DataExtraction.hpp>

#include <numbers>

using namespace pongocad::test;

TEST_CASE("DONUT draws rings until Enter", "[tools][donut]") {
    FakeHost host;
    auto tool = started(ToolKind::Donut, host);
    CHECK_FALSE(tool->onNumber(host, -1.0, {}));
    CHECK(tool->onNumber(host, 60.0, {}));
    CHECK(tool->onNumber(host, 60.0, {})); // asks again
    CHECK(tool->onNumber(host, 40.0, {})); // the other way round
    CHECK_FALSE(tool->onNumber(host, 5.0, {}));
    tool->onPoint(host, {100, 0});
    tool->onPoint(host, {200, 0});
    tool->finish(host);
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 2);
    const auto ring = geometryOf<geo::Polyline>(host.doc.entities()[0]);
    CHECK(ring.closed);
    CHECK(geo::isClose(ring.vertices[0].startWidth, 10.0));
    CHECK(geo::areClose(ring.vertices[0].position, {75, 0}));
    CHECK(geo::isClose(geo::lengthOf(ring), 50.0 * std::numbers::pi));

    auto next = started(ToolKind::Donut, host);
    next->finish(host); // the same as before
    next->finish(host);
    next->onPoint(host, {0, 0});
    CHECK(geometryOf<geo::Polyline>(host.doc.entities()[2]).vertices[0].startWidth == ring.vertices[0].startWidth);
}

TEST_CASE("DONUT makes full discs and takes diameters from points", "[tools][donut]") {
    FakeHost host;
    auto tool = started(ToolKind::Donut, host);
    CHECK(tool->onNumber(host, 0.0, {}));
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {0, 12});
    tool->onPoint(host, {50, 50});
    REQUIRE(host.doc.entityCount() == 1);
    const auto& disc = geometryOf<geo::Polyline>(host.doc.entities()[0]);
    CHECK(geo::isClose(disc.vertices[0].startWidth, 6.0));
    CHECK(geo::areClose(disc.vertices[0].position, {47, 50}));
}

TEST_CASE("WIPEOUT covers a polygon, a rectangle and an object", "[tools][wipeout]") {
    FakeHost host;
    const auto line = host.doc.addEntity(geo::LineSegment{{-10, 5}, {50, 5}});
    auto tool = started(ToolKind::Wipeout, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {30, 0});
    tool->onPoint(host, {99, 99});
    CHECK(tool->onKeyword(host, "U"));
    tool->onPoint(host, {30, 10});
    tool->finish(host);
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 2);
    const auto& cover = host.doc.entities()[1];
    CHECK(geometryOf<geo::Hatch>(cover).cover);
    CHECK(geo::isClose(geometryOf<geo::Hatch>(cover).area(), 150.0));
    // Over the line, though hatches go under.
    CHECK(pongocad::core::model::isDrawnBefore(*host.doc.findEntity(line), cover));

    tool = started(ToolKind::Wipeout, host);
    CHECK(tool->onKeyword(host, "R"));
    tool->onPoint(host, {100, 0});
    tool->onPoint(host, {120, 10});
    REQUIRE(host.doc.entityCount() == 3);
    CHECK(geo::isClose(geometryOf<geo::Hatch>(host.doc.entities()[2]).area(), 200.0));

    host.doc.addEntity(geo::Circle{{300, 0}, 10});
    tool = started(ToolKind::Wipeout, host);
    CHECK(tool->onKeyword(host, "O"));
    tool->onPoint(host, {-10, 5}); // the line is not closed
    CHECK_FALSE(tool->isFinished());
    tool->onPoint(host, {310, 0});
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 5);
    CHECK(geo::isClose(geometryOf<geo::Hatch>(host.doc.entities()[4]).area(), 100.0 * std::numbers::pi, 0.01));
}

TEST_CASE("Wipeouts do not count in lists of areas", "[tools][wipeout][data]") {
    pongocad::core::model::Document doc;
    geo::Hatch cover;
    cover.cover = true;
    cover.loops = {geo::Polyline::makeRectangle({0, 0}, {10, 10})};
    doc.addEntity(cover);
    const auto* entity = &doc.entities()[0];
    using namespace pongocad::tools;
    CHECK(extractData(doc, std::span{&entity, 1}, {.kind = DataOptions::Kind::Quantities}).rows.empty());
}
