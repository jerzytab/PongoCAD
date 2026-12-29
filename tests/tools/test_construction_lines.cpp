// XLINE and RAY from drawing to editing.

#include "fake_host.hpp"

#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/EditGeometry.hpp>
#include <pongocad/core/model/HatchBoundary.hpp>
#include <pongocad/core/snap/SnapEngine.hpp>
#include <pongocad/tools/EntityProperties.hpp>

#include <cmath>

using namespace pongocad::test;
using geo::ConstructionLine;
using geo::Vec2;
using pongocad::core::snap::SnapType;

namespace {

const ConstructionLine& lastLine(const FakeHost& host) {
    REQUIRE(host.doc.entityCount() > 0);
    return geometryOf<ConstructionLine>(host.doc.entities().back());
}

bool isLine(const ConstructionLine& line, Vec2 base, Vec2 direction, bool ray = false) {
    return geo::areClose(line.base, base, 1e-7) && geo::areClose(line.direction, direction, 1e-9) && line.ray == ray;
}

const double kHalf = std::sqrt(0.5);
const ConstructionLine kLevel{{0, 10}, {1, 0}, false};
const ConstructionLine kUpright{{30, 0}, {0, 1}, false};

} // namespace

TEST_CASE("XLINE draws lines through a point until Enter", "[tools][xline]") {
    FakeHost host;
    const auto tool = started(ToolKind::ConstructionLine, host);
    CHECK(host.prompts.back().starts_with("PROSTA Określ punkt lub ["));
    tool->onPoint(host, {5, 5});
    CHECK(geo::areClose(tool->trackingBase().value(), {5, 5}));
    REQUIRE(tool->preview(host.doc, {}, {15, 5}).shapes.size() == 1);
    tool->onPoint(host, {15, 15});
    CHECK(isLine(lastLine(host), {5, 5}, {kHalf, kHalf}));
    tool->onPoint(host, {5, 5}); // no direction
    CHECK(host.doc.entityCount() == 1);
    tool->onPoint(host, {5, -20});
    CHECK(isLine(lastLine(host), {5, 5}, {0, -1}));
    tool->finish(host);
    CHECK(tool->isFinished());
    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 1);
}

TEST_CASE("RAY has no options and goes one way", "[tools][xline]") {
    FakeHost host;
    const auto tool = started(ToolKind::Ray, host);
    CHECK_FALSE(tool->onKeyword(host, "H"));
    tool->onPoint(host, {1, 2});
    tool->onPoint(host, {4, 6});
    CHECK(isLine(lastLine(host), {1, 2}, {0.6, 0.8}, true));
    tool->onPoint(host, {-9, 2});
    CHECK(isLine(lastLine(host), {1, 2}, {-1, 0}, true));
}

TEST_CASE("XLINE options", "[tools][xline]") {
    FakeHost host;
    auto tool = started(ToolKind::ConstructionLine, host);

    SECTION("level and upright") {
        REQUIRE(tool->onKeyword(host, "H"));
        tool->onPoint(host, {3, 4});
        tool->onPoint(host, {3, 9});
        CHECK(host.doc.entityCount() == 2);
        CHECK(isLine(lastLine(host), {3, 9}, {1, 0}));
        tool = started(ToolKind::ConstructionLine, host);
        REQUIRE(tool->onKeyword(host, "V"));
        tool->onPoint(host, {3, 4});
        CHECK(isLine(lastLine(host), {3, 4}, {0, 1}));
    }
    SECTION("at an angle, typed or shown") {
        REQUIRE(tool->onKeyword(host, "A"));
        REQUIRE(tool->onNumber(host, 45.0, {}));
        tool->onPoint(host, {3, 4});
        CHECK(isLine(lastLine(host), {3, 4}, {kHalf, kHalf}));
        tool = started(ToolKind::ConstructionLine, host);
        REQUIRE(tool->onKeyword(host, "A"));
        tool->onPoint(host, {100, 100});
        tool->onPoint(host, {130, 140});
        tool->onPoint(host, {3, 4});
        CHECK(isLine(lastLine(host), {3, 4}, {0.6, 0.8}));
    }
    SECTION("at an angle to a line") {
        host.doc.addEntity(geo::LineSegment{{0, 0}, {10, 10}});
        REQUIRE(tool->onKeyword(host, "A"));
        REQUIRE(tool->onKeyword(host, "R"));
        CHECK_FALSE(tool->acquiresPoints());
        tool->onPoint(host, {5, 5});
        REQUIRE(tool->onNumber(host, 45.0, {}));
        tool->onPoint(host, {3, 4});
        CHECK(isLine(lastLine(host), {3, 4}, {0, 1}));
    }
    SECTION("halving an angle") {
        REQUIRE(tool->onKeyword(host, "B"));
        tool->onPoint(host, {10, 10});
        tool->onPoint(host, {50, 10});
        tool->onPoint(host, {10, 12}); // the length of an arm means nothing
        CHECK(isLine(lastLine(host), {10, 10}, {kHalf, kHalf}));
        tool->onPoint(host, {0, 10});
        CHECK(isLine(lastLine(host), {10, 10}, {0, 1}));
    }
    SECTION("beside a line") {
        host.doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {40, 20}));
        host.toolSettings.offsetDistance = 7.0;
        REQUIRE(tool->onKeyword(host, "O"));
        tool->finish(host); // takes the distance offered
        CHECK_FALSE(tool->acquiresPoints());
        tool->onPoint(host, {20, 20});
        tool->onPoint(host, {20, 90});
        REQUIRE(host.doc.entityCount() == 2);
        CHECK(geo::isClose(lastLine(host).distanceToPoint({0, 27}), 0.0));
        CHECK(geo::isClose(std::abs(lastLine(host).direction.x), 1.0));
        tool->finish(host);
        CHECK(tool->isFinished());
    }
    SECTION("beside a line, through a point") {
        host.doc.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
        REQUIRE(tool->onKeyword(host, "O"));
        REQUIRE(tool->onKeyword(host, "T"));
        tool->onPoint(host, {5, 0});
        tool->onPoint(host, {80, -33});
        CHECK(isLine(lastLine(host), {0, -33}, {1, 0}));
    }
}

TEST_CASE("Construction lines do not count towards the size of a drawing", "[model][xline]") {
    model::Document doc;
    doc.addEntity(kLevel);
    CHECK_FALSE(doc.computeExtents().isValid());
    doc.addEntity(geo::LineSegment{{0, 0}, {0, 60}});
    CHECK(geo::areClose(doc.computeExtents().max, {0, 60}));

    // Yet they are found wherever they pass.
    CHECK(doc.queryEntities({{1e6, 9}, {1e6 + 1, 11}}).size() == 1);
    CHECK(model::doesGeometryCrossOrInsideBox(kLevel, {{500, 0}, {510, 20}}));
    CHECK_FALSE(model::doesGeometryCrossOrInsideBox(kLevel, {{500, 11}, {510, 20}}));
    CHECK_FALSE(model::isGeometryInsideWindow(kLevel, {{-1e9, -1e9}, {1e9, 1e9}}));
    const ConstructionLine ray{{0, 10}, {1, 0}, true};
    CHECK_FALSE(model::doesGeometryCrossOrInsideBox(ray, {{-50, 0}, {-40, 20}}));
    CHECK(geo::isClose(ray.distanceToPoint({-3, 14}), 5.0));

    // Also as a part of a block.
    model::Entity part;
    part.geometry = kLevel;
    doc.clearEntities();
    doc.addEntity(model::Insert{model::makeBlock("OŚ", {}, {part}), {0, 100}, 1.0, 1.0, {}});
    CHECK(doc.queryEntities({{1e6, 109}, {1e6 + 1, 111}}).size() == 1);
    CHECK_FALSE(model::isGeometryInsideWindow(doc.entities().front().geometry, {{-1e9, -1e9}, {1e9, 1e9}}));
}

TEST_CASE("Construction lines move, turn and mirror", "[model][xline]") {
    const auto line = [](const model::EntityGeometry& g) { return std::get<ConstructionLine>(g); };
    CHECK(isLine(line(model::translateGeometry(kLevel, {5, 5})), {5, 15}, {1, 0}));
    CHECK(isLine(line(model::rotateGeometry(kLevel, {0, 0}, geo::Angle::fromDegrees(90))), {-10, 0}, {0, 1}));
    CHECK(isLine(line(model::scaleGeometry(kLevel, {0, 0}, 3.0)), {0, 30}, {1, 0}));
    CHECK(isLine(line(model::mirrorGeometry(ConstructionLine{{1, 2}, {0.6, 0.8}, true}, {0, 0}, {0, 1})), {-1, 2}, {-0.6, 0.8}, true));
    CHECK(isLine(line(model::offsetObject(kLevel, 4.0, {900, 0})[0]), {0, 6}, {1, 0}));

    const auto grips = model::computeGripPoints(kLevel);
    REQUIRE(grips.size() == 3);
    CHECK(isLine(line(model::applyGripMove(kLevel, 0, {7, 7})), {7, 7}, {1, 0}));
    CHECK(isLine(line(model::applyGripMove(kLevel, 1, {0, 90})), {0, 10}, {0, 1}));
    CHECK(isLine(line(model::applyGripMove(kLevel, 2, {-50, 10})), {0, 10}, {1, 0}));
    CHECK(model::stretchGeometry(kLevel, {{-1, 9}, {1, 11}}, {3, 3}).has_value());
    CHECK_FALSE(model::stretchGeometry(kLevel, {{90, 9}, {99, 11}}, {3, 3}).has_value());
}

TEST_CASE("Trimming construction lines leaves rays and lines", "[model][xline]") {
    const std::vector<model::EntityGeometry> two{kUpright, geo::Circle{{100, 10}, 10}};
    const auto trimmed = [&](Vec2 pick, const model::EntityGeometry& g = kLevel) { return model::trimGeometry(g, two, pick).value(); };

    auto left = trimmed({0, 10});
    REQUIRE(left.size() == 1);
    CHECK(isLine(std::get<ConstructionLine>(left[0]), {30, 10}, {1, 0}, true));
    left = trimmed({60, 10});
    REQUIRE(left.size() == 2);
    CHECK(isLine(std::get<ConstructionLine>(left[0]), {30, 10}, {-1, 0}, true));
    CHECK(isLine(std::get<ConstructionLine>(left[1]), {90, 10}, {1, 0}, true));
    left = trimmed({500, 10}, ConstructionLine{{0, 10}, {1, 0}, true});
    REQUIRE(left.size() == 1);
    CHECK(geo::areClose(std::get<geo::LineSegment>(left[0]).start, {0, 10}));
    CHECK(geo::areClose(std::get<geo::LineSegment>(left[0]).end, {110, 10}));
    CHECK_FALSE(model::trimGeometry(kLevel, {}, {0, 10}));

    // They cut and bound others, however far away they are drawn from.
    // Not in braces: GCC 16.2 crashes on them here.
    const std::vector<model::EntityGeometry> far(1, ConstructionLine{{1e6, 1e6}, {-kHalf, -kHalf}, false});
    left = model::trimGeometry(geo::LineSegment{{0, 10}, {20, 10}}, far, {1, 10}).value();
    REQUIRE(left.size() == 1);
    CHECK(geo::areClose(std::get<geo::LineSegment>(left[0]).start, {10, 10}, 1e-8));
    const auto longer = model::extendGeometry(geo::LineSegment{{0, 10}, {5, 10}}, far, {5, 10}).value();
    CHECK(geo::areClose(std::get<geo::LineSegment>(longer).end, {10, 10}, 1e-8));

    CHECK_FALSE(model::extendGeometry(kLevel, two, {0, 10}));
    const auto back = model::extendGeometry(ConstructionLine{{50, 10}, {1, 0}, true}, two, {50, 10}).value();
    CHECK(isLine(std::get<ConstructionLine>(back), {30, 10}, {1, 0}, true));
}

TEST_CASE("Breaking and rounding construction lines", "[model][xline]") {
    auto parts = model::breakGeometry(kLevel, {5, 10}, {8, 10}).value();
    REQUIRE(parts.size() == 2);
    CHECK(isLine(std::get<ConstructionLine>(parts[0]), {5, 10}, {-1, 0}, true));
    CHECK(isLine(std::get<ConstructionLine>(parts[1]), {8, 10}, {1, 0}, true));
    CHECK(model::breakGeometry(kLevel, {5, 10}, {5, 10}).value().size() == 2);

    const auto corner = model::filletCurves(kLevel, {90, 10}, kUpright, {30, 90}, 5.0).value();
    CHECK(isLine(std::get<ConstructionLine>(corner.first), {35, 10}, {1, 0}, true));
    CHECK(isLine(std::get<ConstructionLine>(corner.second), {30, 15}, {0, 1}, true));
    CHECK(geo::areClose(std::get<geo::Arc>(*corner.bridge).center, {35, 15}));

    // Almost in one line: the arc starts far from the corner.
    const auto flat = *ConstructionLine::through({0, 10}, {1000, 11});
    const auto wide = model::filletCurves(kLevel, {90, 10}, flat, {-90, 10}, 5.0).value();
    CHECK(std::holds_alternative<ConstructionLine>(wide.first));
    CHECK(std::holds_alternative<ConstructionLine>(wide.second));

    const auto mixed = model::filletCurves(kLevel, {0, 10}, geo::Circle{{100, 0}, 20}, {80, 0}, 4.0).value();
    CHECK(std::get<ConstructionLine>(mixed.first).ray);
    const auto bevel = model::chamferCurves(kLevel, {90, 10}, geo::LineSegment{{30, 0}, {30, 40}}, {30, 35}, 3.0, 4.0).value();
    CHECK(isLine(std::get<ConstructionLine>(bevel.first), {33, 10}, {1, 0}, true));
    CHECK(geo::areClose(std::get<geo::LineSegment>(bevel.second).start, {30, 14}));
    CHECK_FALSE(model::filletCurves(kLevel, {0, 10}, ConstructionLine{{0, 20}, {1, 0}, false}, {0, 20}, 1.0));
}

TEST_CASE("Snapping to construction lines", "[snap][xline]") {
    model::Document doc;
    doc.addEntity(kLevel);
    doc.addEntity(kUpright);
    doc.addEntity(ConstructionLine{{200, 0}, {0, 1}, true});
    doc.addEntity(geo::Circle{{100, 10}, 10});
    pongocad::core::snap::SnapEngine snap;
    auto settings = snap.settings();
    settings.perpendicular = settings.midpoint = settings.endpoint = settings.intersection = settings.nearest = true;
    settings.quadrant = settings.center = false;
    snap.setSettings(settings);
    const auto at = [&](Vec2 p, std::optional<Vec2> from = {}) { return snap.findBestSnap(doc, p, 1.0, from); };
    CHECK(at({0.2, 10.3}).type == SnapType::Midpoint);
    CHECK(at({200.2, 0.3}).type == SnapType::Endpoint);
    CHECK(at({30.2, 10.3}).type == SnapType::Intersection);
    CHECK(geo::areClose(at({30.2, 10.3}).point, {30, 10}));
    CHECK(geo::areClose(at({90.2, 10.3}).point, {90, 10}));
    CHECK(geo::areClose(at({200.2, 10.3}).point, {200, 10}));
    CHECK(at({5000.0, 10.3}).type == SnapType::Nearest);
    const auto foot = at({400.2, 10.3}, Vec2{400, 70});
    CHECK(foot.type == SnapType::Perpendicular);
    CHECK(geo::areClose(foot.point, {400, 10}));
}

TEST_CASE("Hatching between construction lines", "[model][xline]") {
    model::Document doc;
    std::vector<model::EntityId> ids{doc.addEntity(kLevel), doc.addEntity(kUpright)};
    ids.push_back(doc.addEntity(ConstructionLine{{30, 50}, {kHalf, -kHalf}, false}));
    const auto loops = model::HatchBoundary{doc}.around({35, 15});
    REQUIRE(loops);
    CHECK(geo::isClose(std::abs(geo::signedArea(loops->front())), 800.0));
    CHECK_FALSE(model::HatchBoundary{doc}.around({35, 5}));
    CHECK(model::outlinesOf(doc, ids).size() == 1);

    doc.addEntity(geo::LineSegment{{0, 20}, {200, 20}});
    const auto lower = model::HatchBoundary{doc}.around({35, 15});
    REQUIRE(lower);
    CHECK(geo::isClose(std::abs(geo::signedArea(lower->front())), 350.0));
}

TEST_CASE("Properties and copying of construction lines", "[tools][xline]") {
    FakeHost host;
    const auto id = host.doc.addEntity(kLevel);
    const std::array ids{id};
    CHECK(entityTypeName(kLevel) == "Construction line");
    CHECK(entityTypeName(ConstructionLine{{}, {1, 0}, true}) == "Ray");
    auto change = makePropertyChange(host.doc, ids, "angle", 90.0);
    REQUIRE(change);
    host.execute(std::move(change));
    CHECK(isLine(lastLine(host), {0, 10}, {0, 1}));

    // The base stands in for the corner of what is copied.
    host.selected = {id};
    (void)started(ToolKind::CopyClip, host);
    CHECK(geo::areClose(host.toolSettings.pastedBase, {0, 10}));
}
