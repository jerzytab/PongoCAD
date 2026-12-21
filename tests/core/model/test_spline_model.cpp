#include <opencad2d/core/geometry/Hatch.hpp>
#include <opencad2d/core/geometry/Spline.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/core/model/Document.hpp>
#include <opencad2d/core/model/EditGeometry.hpp>
#include <opencad2d/core/model/HatchBoundary.hpp>
#include <opencad2d/core/snap/SnapEngine.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using namespace opencad2d::core::model;
namespace geo = opencad2d::core::geometry;
namespace snap = opencad2d::core::snap;
using geo::areClose;
using geo::isClose;

namespace {

const geo::Spline kWave =
    *geo::Spline::throughPoints(std::vector<geo::Vec2>{{0, 0}, {10, 10}, {20, -10}, {30, 0}}, false);

double at(const geo::Spline& s, double part) {
    return s.startParam() + (s.endParam() - s.startParam()) * part;
}

double areaOf(const std::vector<geo::Polyline>& loops) {
    geo::Hatch h;
    h.loops = loops;
    return h.area();
}

} // namespace

TEST_CASE("Splines follow every transformation", "[model][spline]") {
    const auto quarterTurn = geo::Angle::fromDegrees(90.0);
    const geo::Vec2 middle = kWave.pointAt(at(kWave, 0.4));
    const auto check = [&](const EntityGeometry& moved, const geo::Vec2& expected, double factor) {
        const auto& s = std::get<geo::Spline>(moved);
        CHECK(areClose(s.pointAt(at(s, 0.4)), expected, 1e-9));
        CHECK(isClose(s.length(), factor * kWave.length(), 1e-6));
        CHECK(s.distanceToPoint(s.fitPoints[1]) < 1e-9);
    };
    check(translateGeometry(kWave, {5, 6}), middle + geo::Vec2{5, 6}, 1.0);
    check(rotateGeometry(kWave, {0, 0}, quarterTurn), middle.rotated(quarterTurn), 1.0);
    check(scaleGeometry(kWave, {0, 0}, 3.0), middle * 3.0, 3.0);
    check(mirrorGeometry(kWave, {0, 0}, {1, 0}), {middle.x, -middle.y}, 1.0);

    CHECK_FALSE(offsetGeometry(kWave, 1.0, {0, 5}));
    CHECK(explodeGeometry(kWave).empty());
    CHECK(computeGripPoints(kWave).size() == 4);
    CHECK(isGeometryInsideWindow(kWave, {{-1, -20}, {31, 20}}));
    CHECK(doesGeometryCrossOrInsideBox(kWave, {{14, -1}, {16, 1}}));
    CHECK_FALSE(doesGeometryCrossOrInsideBox(kWave, {{14, 5}, {16, 7}}));
}

TEST_CASE("Splines are trimmed and broken without changing shape", "[model][spline]") {
    const std::vector<EntityGeometry> cutters{geo::LineSegment{{5, -20}, {5, 20}}, geo::Circle{{25, -5}, 5}};
    const auto pieces = trimGeometry(kWave, cutters, {15, 0});
    REQUIRE(pieces);
    REQUIRE(pieces->size() == 2);
    const auto& first = std::get<geo::Spline>((*pieces)[0]);
    CHECK(areClose(first.startPoint(), {0, 0}));
    CHECK(isClose(first.endPoint().x, 5.0, 1e-7));
    for (int i = 0; i <= 10; ++i) {
        CHECK(kWave.distanceToPoint(first.pointAt(at(first, i / 10.0))) < 1e-8);
    }

    const auto halves = breakGeometry(kWave, {15, 0}, {15, 0});
    REQUIRE(halves);
    REQUIRE(halves->size() == 2);
    CHECK(isClose(
        std::get<geo::Spline>((*halves)[0]).length() + std::get<geo::Spline>((*halves)[1]).length(), kWave.length(), 1e-6
    ));
    CHECK_FALSE(breakGeometry(kWave, {0, 0}, {0, 0}));
    CHECK_FALSE(trimGeometry(kWave, {}, {15, 0}));

    // A closed one opens: what was between the cuts is gone.
    const auto ring = *geo::Spline::throughPoints(std::vector<geo::Vec2>{{10, 0}, {0, 10}, {-10, 0}, {0, -10}}, true);
    const std::vector<EntityGeometry> across{geo::LineSegment{{0, -20}, {0, 20}}};
    for (const double side : {1.0, -1.0}) {
        const auto open = trimGeometry(ring, across, {10.0 * side, 0});
        REQUIRE(open);
        REQUIRE(open->size() == 1);
        const auto& left = std::get<geo::Spline>(open->front());
        CHECK_FALSE(left.closed);
        CHECK(left.distanceToPoint({-10.0 * side, 0}) < 1e-9);
        CHECK(left.distanceToPoint({10.0 * side, 0}) > 5.0);
    }

    // Other objects end at splines.
    const auto line = trimGeometry(geo::LineSegment{{5, -20}, {5, 20}}, std::vector<EntityGeometry>{kWave}, {5, 15});
    REQUIRE(line);
    CHECK(kWave.distanceToPoint(std::get<geo::LineSegment>(line->front()).end) < 1e-7);
    const auto longer = extendGeometry(geo::LineSegment{{5, -20}, {5, -15}}, std::vector<EntityGeometry>{kWave}, {5, -15});
    REQUIRE(longer);
    CHECK(kWave.distanceToPoint(std::get<geo::LineSegment>(*longer).end) < 1e-7);
}

TEST_CASE("Hatches reach curves that others end on", "[model][spline][hatch]") {
    // Lines trimmed to a wavy edge end in the middle of it, not at its ends.
    const geo::Vec2 low = kWave.pointAt(at(kWave, 0.21));
    const geo::Vec2 high = kWave.pointAt(at(kWave, 0.83));
    Document doc;
    doc.addEntity(kWave);
    doc.addEntity(geo::LineSegment{low, {low.x, 40}});
    doc.addEntity(geo::LineSegment{{low.x, 40}, {high.x, 40}});
    doc.addEntity(geo::LineSegment{{high.x, 40}, high});
    const auto loops = HatchBoundary{doc}.around({15, 30});
    REQUIRE(loops);
    const auto edge = kWave.flattened(1e-5);
    double expected = 40.0 * (high.x - low.x);
    for (std::size_t i = 0; i + 1 < edge.size(); ++i) {
        const double from = std::clamp(edge[i].x, low.x, high.x);
        const double to = std::clamp(edge[i + 1].x, low.x, high.x);
        expected -= 0.5 * (edge[i].y + edge[i + 1].y) * (to - from);
    }
    CHECK(isClose(areaOf(*loops), expected, 0.01));

    // The same with an ellipse.
    const geo::Ellipse ellipse{{0, 0}, {20, 0}, 0.4, {}, {}};
    const auto from = ellipse.pointAt(geo::Angle::fromDegrees(37.0));
    const auto to = ellipse.pointAt(geo::Angle::fromDegrees(151.0));
    Document other;
    other.addEntity(ellipse);
    other.addEntity(geo::LineSegment{from, {from.x, 30}});
    other.addEntity(geo::LineSegment{{from.x, 30}, {to.x, 30}});
    other.addEntity(geo::LineSegment{{to.x, 30}, to});
    CHECK(HatchBoundary{other}.around({0, 20}));

    // A closed spline by itself.
    Document alone;
    const auto ring = *geo::Spline::throughPoints(std::vector<geo::Vec2>{{10, 0}, {0, 10}, {-10, 0}, {0, -10}}, true);
    const auto id = alone.addEntity(ring);
    const auto inside = HatchBoundary{alone}.around({0, 0});
    REQUIRE(inside);
    CHECK(isClose(areaOf(*inside), ring.area(), 0.01));
    CHECK(outlinesOf(alone, std::vector{id}).size() == 1);
}

TEST_CASE("Snapping to splines", "[model][spline][snap]") {
    Document doc;
    doc.addEntity(kWave);
    doc.addEntity(geo::LineSegment{{5, -20}, {5, 20}});
    snap::SnapEngine engine;
    const auto end = engine.findBestSnap(doc, {29.8, 0.1}, 1.0);
    CHECK(end.type == snap::SnapType::Endpoint);
    CHECK(areClose(end.point, {30, 0}));
    const auto hits = intersectGeometries(kWave, doc.entities()[1].geometry);
    REQUIRE(hits.size() == 1);
    const auto crossing = engine.findBestSnap(doc, hits[0] + geo::Vec2{0.1, 0.1}, 1.0);
    CHECK(crossing.type == snap::SnapType::Intersection);
    CHECK(areClose(crossing.point, hits[0], 1e-6));
}
