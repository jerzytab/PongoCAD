#include "fake_host.hpp"

#include <microcad/core/geometry/Region.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/HatchBoundary.hpp>
#include <microcad/core/model/Regions.hpp>
#include <microcad/tools/EntityProperties.hpp>

using namespace microcad::test;

namespace {

const geo::Region& lastRegion(const FakeHost& host) {
    REQUIRE(host.doc.entityCount() > 0);
    return geometryOf<geo::Region>(host.doc.entities().back());
}

std::size_t regionCount(const FakeHost& host) {
    return static_cast<std::size_t>(std::ranges::count_if(host.doc.entities(), [](const auto& e) {
        return std::holds_alternative<geo::Region>(e.geometry);
    }));
}

} // namespace

TEST_CASE("REGION turns closed curves into regions", "[tools][region]") {
    FakeHost host;
    const auto square = host.doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {100, 60}));
    const auto circle = host.doc.addEntity(geo::Circle{{50, 30}, 10});
    const auto open = host.doc.addEntity(geo::LineSegment{{200, 0}, {300, 0}});
    host.selected = {square, circle, open};
    CHECK(started(ToolKind::MakeRegion, host)->isFinished());
    REQUIRE(host.doc.entityCount() == 3); // no hole: two regions, and the line stays
    CHECK(regionCount(host) == 2);
    CHECK(std::holds_alternative<geo::LineSegment>(host.doc.findEntity(open)->geometry));
    CHECK(geo::isClose(std::get<geo::Region>(host.doc.findEntity(square)->geometry).area(), 6000.0));
    CHECK(host.selected.empty());
    host.undo.undo(host.doc);
    CHECK(regionCount(host) == 0);

    host.selected = {open};
    CHECK(started(ToolKind::MakeRegion, host)->isFinished());
    CHECK(regionCount(host) == 0);
}

TEST_CASE("REGION joins open curves into the areas they close", "[tools][region]") {
    FakeHost host;
    // A triangle whose base is two lines, and a loose line across nothing.
    host.selected = {
        host.doc.addEntity(geo::LineSegment{{0, 0}, {5, 0}}),   host.doc.addEntity(geo::LineSegment{{5, 0}, {10, 0}}),
        host.doc.addEntity(geo::LineSegment{{10, 0}, {10, 10}}), host.doc.addEntity(geo::LineSegment{{10, 10}, {0, 0}}),
        host.doc.addEntity(geo::LineSegment{{50, 0}, {60, 0}}),
    };
    (void)started(ToolKind::MakeRegion, host);
    REQUIRE(host.doc.entityCount() == 2);
    CHECK(geo::isClose(lastRegion(host).area(), 50.0));
}

TEST_CASE("Union, difference and intersection commands", "[tools][region]") {
    FakeHost host;
    const auto a = host.doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {10, 10}));
    const auto b = host.doc.addEntity(geo::Polyline::makeRectangle({5, 5}, {15, 15}));
    const auto far = host.doc.addEntity(geo::Circle{{100, 0}, 2});

    SECTION("union") {
        host.selected = {a, b};
        CHECK(started(ToolKind::UniteRegions, host)->isFinished());
        REQUIRE(host.doc.entityCount() == 2);
        REQUIRE(host.doc.findEntity(a) != nullptr); // what follows it goes on doing so
        CHECK(geo::isClose(std::get<geo::Region>(host.doc.findEntity(a)->geometry).area(), 175.0));
        host.undo.undo(host.doc);
        CHECK(host.doc.entityCount() == 3);
    }
    SECTION("intersection") {
        host.selected = {a, b};
        (void)started(ToolKind::IntersectRegions, host);
        CHECK(geo::isClose(std::get<geo::Region>(host.doc.findEntity(a)->geometry).area(), 25.0));
        host.undo.undo(host.doc);
        host.selected = {a, far}; // nothing in common, nothing changes
        CHECK(started(ToolKind::IntersectRegions, host)->isFinished());
        CHECK(host.doc.entityCount() == 3);
        CHECK(regionCount(host) == 0);
    }
    SECTION("difference") {
        host.selected = {a};
        auto tool = started(ToolKind::SubtractRegions, host);
        CHECK_FALSE(tool->isFinished());
        tool->onPoint(host, {0, 5}); // the first one itself
        tool->onPoint(host, {15, 10});
        CHECK(tool->preview(host.doc, {}, {}).shapes.size() == 1);
        tool->onPoint(host, {102, 0});
        tool->onPoint(host, {102, 0}); // changed one's mind
        CHECK(tool->preview(host.doc, {}, {}).shapes.size() == 1);
        tool->finish(host);
        CHECK(tool->isFinished());
        REQUIRE(host.doc.entityCount() == 2);
        CHECK(geo::isClose(std::get<geo::Region>(host.doc.findEntity(a)->geometry).area(), 75.0));
    }
    SECTION("too few") {
        host.selected = {a};
        CHECK(started(ToolKind::UniteRegions, host)->isFinished());
        CHECK(host.doc.entityCount() == 3);
    }
}

TEST_CASE("Regions among other objects", "[tools][model][region]") {
    FakeHost host;
    const geo::Region plate = geo::combined(
        std::vector{geo::Polyline::makeRectangle({0, 0}, {20, 10})}, std::vector{geo::Polyline::makeRectangle({12, 4}, {16, 6})},
        geo::RegionOperation::Subtract
    );
    const auto id = host.doc.addEntity(plate);

    const auto sheet = describeSelection(host.doc, std::vector{id});
    CHECK(sheet.title == "Region");
    const auto area = std::ranges::find(sheet.rows, "area", &PropertyRow::key);
    REQUIRE(area != sheet.rows.end());
    CHECK(area->readOnly);
    CHECK(geo::isClose(std::get<double>(*area->value), 192.0));

    // It can be hatched, hole and all, and measured round.
    auto loops = model::HatchBoundary{host.doc}.around({1, 1});
    REQUIRE(loops);
    CHECK(loops->size() == 2);

    // Moved, turned over, scaled and exploded.
    const auto turned = std::get<geo::Region>(model::mirrorGeometry(plate, {0, 0}, {0, 1}));
    CHECK(geo::isClose(turned.area(), 192.0));
    CHECK(turned.contains({-1, 1}));
    CHECK_FALSE(turned.contains({-14, 5}));
    CHECK(geo::isClose(std::get<geo::Region>(model::scaleGeometry(plate, {0, 0}, 2.0)).area(), 768.0));
    const auto pieces = model::explodeGeometry(plate);
    REQUIRE(pieces.size() == 2);
    CHECK(std::holds_alternative<geo::Polyline>(pieces[0]));
    CHECK(model::computeGripPoints(plate).size() == 1);
}

TEST_CASE("A hatch and a dimension follow a region", "[tools][model][region][links]") {
    FakeHost host;
    const auto id = host.doc.addEntity(geo::regionWithin(geo::Polyline::makeRectangle({0, 0}, {20, 10})));
    started(ToolKind::Hatch, host)->onPoint(host, {5, 5});
    auto tool = started(ToolKind::DimLinear, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {20, 0});
    tool->onPoint(host, {10, -5});
    REQUIRE(host.doc.entityCount() == 3);
    host.selected = {id};
    auto move = started(ToolKind::Move, host);
    move->onPoint(host, {0, 0});
    move->onPoint(host, {100, 0});
    CHECK(geo::isClose(geometryOf<geo::Hatch>(host.doc.entities()[1]).boundingBox().min.x, 100.0));
    CHECK(geo::isClose(geometryOf<geo::Dimension>(host.doc.entities()[2]).first.x, 100.0));
}
