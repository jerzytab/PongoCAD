// DIMARC, DIMORDINATE, DIMJOGGED, QDIM and DIMCENTER.

#include "fake_host.hpp"

#include <microcad/core/geometry/Dimension.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/tools/ToolInput.hpp>

#include <algorithm>
#include <numbers>

using namespace microcad::test;
using geo::DimensionKind;

namespace {

geo::Dimension last(const FakeHost& host) {
    REQUIRE(host.doc.entityCount() > 0);
    return geometryOf<geo::Dimension>(host.doc.entities().back());
}

geo::Arc arcOf(double radius, double from, double to) {
    return {{0, 0}, radius, geo::Angle::fromDegrees(from), geo::Angle::fromDegrees(to)};
}

} // namespace

TEST_CASE("DIMARC measures along the arc, whichever side is clicked", "[tools][dimension]") {
    for (const double end : {90.0, 270.0}) {
        for (const geo::Vec2 place : {geo::Vec2{90, 90}, geo::Vec2{20, -90}, geo::Vec2{5, 5}}) {
            FakeHost host;
            host.doc.addEntity(arcOf(100, 0, end));
            auto tool = started(ToolKind::DimArcLength, host);
            tool->onPoint(host, geo::Vec2::fromPolar(100, geo::Angle::fromDegrees(45)));
            tool->onPoint(host, place);
            CHECK(tool->isFinished());
            const auto d = last(host);
            CHECK(d.kind == DimensionKind::ArcLength);
            CHECK(geo::isClose(d.value(), 100.0 * end * std::numbers::pi / 180.0, 1e-6));
            CHECK(d.parts().arcs.size() >= 2); // the line and the sign over the text
        }
    }
}

TEST_CASE("DIMARC refuses a circle and takes an arc of a polyline", "[tools][dimension]") {
    FakeHost host;
    host.doc.addEntity(geo::Circle{{0, 0}, 50});
    auto tool = started(ToolKind::DimArcLength, host);
    tool->onPoint(host, {50, 0});
    tool->onPoint(host, {70, 70});
    CHECK(host.doc.entityCount() == 1);

    FakeHost other;
    other.doc.addEntity(geo::Polyline{{{{0, 0}, 1.0}, {{0, 20}}}, false}); // half a circle
    tool = started(ToolKind::DimArcLength, other);
    tool->onPoint(other, {10, 10});
    tool->onPoint(other, {20, 10});
    CHECK(geo::isClose(last(other).value(), 10.0 * std::numbers::pi, 1e-6));
}

TEST_CASE("An arc length follows its arc", "[tools][dimension][associations]") {
    FakeHost host;
    const auto arc = host.doc.addEntity(arcOf(100, 0, 90));
    auto tool = started(ToolKind::DimArcLength, host);
    tool->onPoint(host, geo::Vec2::fromPolar(100, geo::Angle::fromDegrees(45)));
    tool->onPoint(host, {90, 90});
    auto smaller = *host.doc.findEntity(arc);
    smaller.geometry = arcOf(50, 0, 90);
    host.execute(std::make_unique<microcad::core::commands::ModifyEntitiesCommand>(std::vector{*host.doc.findEntity(arc)}, std::vector{smaller}));
    CHECK(geo::isClose(last(host).value(), 25.0 * std::numbers::pi, 1e-6));
}

TEST_CASE("DIMORDINATE shows X or Y by where the leader goes", "[tools][dimension]") {
    FakeHost host;
    const auto draw = [&](geo::Vec2 end, std::string_view keyword = {}) {
        auto tool = started(ToolKind::DimOrdinate, host);
        tool->onPoint(host, {30, 80});
        if (!keyword.empty()) {
            REQUIRE(applyTypedInput(*tool, host, keyword, end));
        }
        tool->onPoint(host, end);
        CHECK(tool->isFinished());
        return last(host);
    };
    CHECK(draw({35, 120}).measuredText() == "30");
    CHECK(draw({70, 85}).measuredText() == "80");
    CHECK(draw({70, 85}, "X").measuredText() == "30");
    const auto parts = draw({35, 120}).parts();
    CHECK(parts.arrows.empty());
    CHECK(parts.text.position.y > 120.0);
}

TEST_CASE("DIMORDINATE counts from the current coordinate system", "[tools][dimension][ucs]") {
    FakeHost host;
    host.doc.setUcsState({model::Ucs{{10, 20}, geo::Angle::fromDegrees(90)}, {}, {}});
    auto tool = started(ToolKind::DimOrdinate, host);
    tool->onPoint(host, {30, 80}); // 60 along its X, -20 along its Y
    tool->onPoint(host, {0, 82});  // along its Y
    CHECK(last(host).measuredText() == "60");
    CHECK(geo::areClose(last(host).vertex, {10, 20}));
}

TEST_CASE("DIMJOGGED keeps the true radius and shows another centre", "[tools][dimension]") {
    FakeHost host;
    host.doc.addEntity(arcOf(1000, 80, 100));
    auto tool = started(ToolKind::DimJogged, host);
    tool->onPoint(host, {0, 1000});
    tool->onPoint(host, {0, 2000}); // outside
    tool->onPoint(host, {60, 900});
    tool->onPoint(host, {0, 970});
    tool->onPoint(host, {0, 940});
    REQUIRE(tool->isFinished());
    const auto d = last(host);
    CHECK(d.kind == DimensionKind::JoggedRadius);
    CHECK(d.measuredText() == "R1000");
    CHECK(geo::areClose(d.vertex, {60, 900}));
    CHECK(geo::isClose(d.jogPoint().y, 940.0, 1e-6));
    const auto parts = d.parts();
    REQUIRE(parts.lines.size() == 3);
    CHECK(geo::areClose(parts.lines.back().end, d.vertex));
    CHECK(geo::areClose(parts.lines[0].end, parts.lines[1].start));
    CHECK(geo::areClose(parts.lines[1].end, parts.lines[2].start));

    const auto moved = d.withGripMoved(1, {-40, 890});
    CHECK(geo::areClose(moved.vertex, {-40, 890}));
    CHECK(geo::isClose(moved.value(), 1000.0));
}

TEST_CASE("QDIM makes a chain or a baseline through all selected objects", "[tools][dimension]") {
    FakeHost host;
    host.selected = {
        host.doc.addEntity(geo::LineSegment{{0, 0}, {0, 50}}), host.doc.addEntity(geo::LineSegment{{40, 0}, {40, 50}}),
        host.doc.addEntity(geo::Circle{{70, 20}, 5}), host.doc.addEntity(geo::LineSegment{{100, 0}, {100, 50}}),
    };
    const auto lines = host.selected;
    auto tool = started(ToolKind::QuickDimension, host);
    CHECK(tool->preview(host.doc, host.selected, {50, 80}).shapes.size() == 3);
    tool->onPoint(host, {50, 80});
    REQUIRE(host.doc.entityCount() == 7);
    CHECK(last(host).measuredText() == "30");
    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 4);

    host.selected = lines;
    tool = started(ToolKind::QuickDimension, host);
    REQUIRE(applyTypedInput(*tool, host, "B", {50, 80}));
    tool->onPoint(host, {50, 80});
    REQUIRE(host.doc.entityCount() == 7);
    CHECK(last(host).measuredText() == "100");
    CHECK(last(host).linePoint.y > 80.0);

    host.selected = lines;
    tool = started(ToolKind::QuickDimension, host);
    tool->onPoint(host, {150, 25}); // to the side: heights
    CHECK(last(host).rotation.degrees() == 90.0);
}

TEST_CASE("DIMCENTER draws a cross and axes past the circle", "[tools][dimension]") {
    FakeHost host;
    host.doc.addEntity(geo::Circle{{100, 100}, 30});
    auto tool = started(ToolKind::CenterMark, host);
    tool->onPoint(host, {130, 100});
    CHECK_FALSE(tool->isFinished());
    CHECK(host.doc.entityCount() == 7);
    double right = 0.0;
    for (const auto& entity : host.doc.entities()) {
        right = std::max(right, entity.boundingBox().max.x);
    }
    CHECK(right > 130.0);
    tool->onPoint(host, {500, 500});
    CHECK(host.doc.entityCount() == 7);
    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 1);
}
