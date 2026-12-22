#include <microcad/core/model/EditGeometry.hpp>

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <variant>
#include <vector>

namespace {

namespace geo = microcad::core::geometry;
using microcad::core::model::EntityGeometry;
using namespace microcad::core::model;
using geo::Vec2;

constexpr double kEps = 1e-9;

bool samePoint(const Vec2& a, const Vec2& b, double eps = 1e-7) {
    return geo::isClose(a.x, b.x, eps) && geo::isClose(a.y, b.y, eps);
}

template <typename T>
const T& as(const EntityGeometry& g) {
    REQUIRE(std::holds_alternative<T>(g));
    return std::get<T>(g);
}

/// Endpoints of a line in either order.
bool lineIs(const EntityGeometry& g, const Vec2& a, const Vec2& b) {
    const auto& line = as<geo::LineSegment>(g);
    return (samePoint(line.start, a) && samePoint(line.end, b)) || (samePoint(line.start, b) && samePoint(line.end, a));
}

geo::LineSegment line(double x1, double y1, double x2, double y2) {
    return geo::LineSegment{Vec2{x1, y1}, Vec2{x2, y2}};
}

} // namespace

// --- Intersections ----------------------------------------------------------

TEST_CASE("Objects of every kind report where they cross", "[model][edit]") {
    const EntityGeometry horizontal = line(0, 0, 10, 0);
    CHECK(intersectGeometries(horizontal, line(5, -5, 5, 5)).size() == 1);
    CHECK(intersectGeometries(horizontal, line(0, 1, 10, 1)).empty());
    CHECK(intersectGeometries(horizontal, geo::Circle{{5, 0}, 2}).size() == 2);

    geo::Polyline square = geo::Polyline::makeRectangle({1, -1}, {3, 1});
    CHECK(intersectGeometries(horizontal, square).size() == 2);

    // Polyline arc segment: a half circle bulging up from (0,0) to (4,0)... and
    // a vertical line through its top.
    geo::Polyline bump;
    bump.vertices = {{{0, 0}, 1.0}, {{4, 0}, 0.0}};
    const auto hits = intersectGeometries(bump, line(2, -5, 2, 5));
    REQUIRE(hits.size() == 1);
    CHECK(samePoint(hits.front(), {2, -2}));
}

// --- TRIM -------------------------------------------------------------------

TEST_CASE("TRIM removes the middle of a line between two cutters", "[model][edit][trim]") {
    const std::vector<EntityGeometry> cutters{line(3, -1, 3, 1), line(7, -1, 7, 1)};
    const auto result = trimGeometry(line(0, 0, 10, 0), cutters, {5, 0});
    REQUIRE(result.has_value());
    REQUIRE(result->size() == 2);
    CHECK(lineIs((*result)[0], {0, 0}, {3, 0}));
    CHECK(lineIs((*result)[1], {7, 0}, {10, 0}));
}

TEST_CASE("TRIM removes the end of a line beyond the last cutter", "[model][edit][trim]") {
    const std::vector<EntityGeometry> cutters{line(3, -1, 3, 1), line(7, -1, 7, 1)};
    const auto result = trimGeometry(line(0, 0, 10, 0), cutters, {9, 0});
    REQUIRE(result.has_value());
    REQUIRE(result->size() == 1);
    CHECK(lineIs(result->front(), {0, 0}, {7, 0}));
}

TEST_CASE("TRIM of a piece with no cutter around it is refused", "[model][edit][trim]") {
    const std::vector<EntityGeometry> none;
    CHECK_FALSE(trimGeometry(line(0, 0, 10, 0), none, {5, 0}).has_value());

    // A cutter touching only the end does not cut.
    const std::vector<EntityGeometry> atEnd{line(10, -1, 10, 1)};
    CHECK_FALSE(trimGeometry(line(0, 0, 10, 0), atEnd, {5, 0}).has_value());
}

TEST_CASE("TRIM of a circle leaves an arc", "[model][edit][trim]") {
    // Vertical line x = 0 crosses the circle at (0, ±5); pick the left half.
    const std::vector<EntityGeometry> cutters{line(0, -10, 0, 10)};
    const auto result = trimGeometry(geo::Circle{{0, 0}, 5}, cutters, {-5, 0});
    REQUIRE(result.has_value());
    REQUIRE(result->size() == 1);
    const auto& arc = as<geo::Arc>(result->front());
    CHECK(geo::isClose(arc.radius, 5.0));
    CHECK(samePoint(arc.startPoint(), {0, -5}));
    CHECK(samePoint(arc.endPoint(), {0, 5}));
    CHECK(samePoint(arc.midPoint(), {5, 0}));

    // One crossing is not enough to cut a closed object.
    const std::vector<EntityGeometry> tangent{line(5, -10, 5, 10)};
    CHECK_FALSE(trimGeometry(geo::Circle{{0, 0}, 5}, tangent, {-5, 0}).has_value());
}

TEST_CASE("TRIM of an arc keeps the arc direction", "[model][edit][trim]") {
    const geo::Arc arc{{0, 0}, 5, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(180)};
    const std::vector<EntityGeometry> cutters{line(0, 0, 0, 10)};
    const auto result = trimGeometry(arc, cutters, {-4, 3});
    REQUIRE(result.has_value());
    REQUIRE(result->size() == 1);
    const auto& left = as<geo::Arc>(result->front());
    CHECK(samePoint(left.startPoint(), {5, 0}));
    CHECK(samePoint(left.endPoint(), {0, 5}));
}

TEST_CASE("TRIM of a polyline keeps its other vertices and bulges", "[model][edit][trim]") {
    geo::Polyline poly;
    poly.vertices = {{{0, 0}}, {{10, 0}}, {{10, 10}}};
    const std::vector<EntityGeometry> cutters{line(5, -1, 5, 1)};
    const auto result = trimGeometry(poly, cutters, {2, 0});
    REQUIRE(result.has_value());
    REQUIRE(result->size() == 1);
    const auto& rest = as<geo::Polyline>(result->front());
    REQUIRE(rest.vertices.size() == 3);
    CHECK(samePoint(rest.vertices[0].position, {5, 0}));
    CHECK(samePoint(rest.vertices[2].position, {10, 10}));
    CHECK_FALSE(rest.closed);
}

TEST_CASE("TRIM of a closed polyline opens it", "[model][edit][trim]") {
    const auto square = geo::Polyline::makeRectangle({0, 0}, {10, 10});
    const std::vector<EntityGeometry> cutters{line(-1, 5, 11, 5)};
    // Remove the bottom part (between the two crossings at y = 5).
    const auto result = trimGeometry(square, cutters, {5, 0});
    REQUIRE(result.has_value());
    REQUIRE(result->size() == 1);
    const auto& rest = as<geo::Polyline>(result->front());
    CHECK_FALSE(rest.closed);
    // From one crossing over the top to the other: 5 + 10 + 5 long, 4 vertices.
    REQUIRE(rest.vertices.size() == 4);
    for (const auto& v : rest.vertices) {
        CHECK(v.position.y >= 5.0 - kEps);
    }
}

// --- EXTEND -----------------------------------------------------------------

TEST_CASE("EXTEND reaches the nearest boundary from the picked end", "[model][edit][extend]") {
    const std::vector<EntityGeometry> boundaries{line(15, -5, 15, 5), line(20, -5, 20, 5), line(-8, -5, -8, 5)};
    const auto right = extendGeometry(line(0, 0, 10, 0), boundaries, {9, 0});
    REQUIRE(right.has_value());
    CHECK(lineIs(*right, {0, 0}, {15, 0}));

    const auto left = extendGeometry(line(0, 0, 10, 0), boundaries, {1, 0});
    REQUIRE(left.has_value());
    CHECK(lineIs(*left, {-8, 0}, {10, 0}));
}

TEST_CASE("EXTEND without a boundary ahead is refused", "[model][edit][extend]") {
    const std::vector<EntityGeometry> behind{line(-5, -5, -5, 5)};
    CHECK_FALSE(extendGeometry(line(0, 0, 10, 0), behind, {9, 0}).has_value());
    CHECK_FALSE(extendGeometry(geo::Circle{{0, 0}, 1}, behind, {1, 0}).has_value());
}

TEST_CASE("EXTEND of an arc follows its circle", "[model][edit][extend]") {
    const geo::Arc arc{{0, 0}, 5, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(45)};
    const std::vector<EntityGeometry> boundaries{line(0, 0, 0, 10)}; // the +Y axis: 90°
    const auto result = extendGeometry(arc, boundaries, geo::Vec2::fromPolar(5, geo::Angle::fromDegrees(40)));
    REQUIRE(result.has_value());
    const auto& longer = as<geo::Arc>(*result);
    CHECK(samePoint(longer.startPoint(), {5, 0}));
    CHECK(samePoint(longer.endPoint(), {0, 5}));
}

TEST_CASE("EXTEND of a polyline moves only its end vertex", "[model][edit][extend]") {
    geo::Polyline poly;
    poly.vertices = {{{0, 10}}, {{0, 0}}, {{10, 0}}};
    const std::vector<EntityGeometry> boundaries{line(25, -5, 25, 5)};
    const auto result = extendGeometry(poly, boundaries, {9, 0});
    REQUIRE(result.has_value());
    const auto& longer = as<geo::Polyline>(*result);
    REQUIRE(longer.vertices.size() == 3);
    CHECK(samePoint(longer.vertices[0].position, {0, 10}));
    CHECK(samePoint(longer.vertices[2].position, {25, 0}));
}

// --- BREAK ------------------------------------------------------------------

TEST_CASE("BREAK removes the part between two points", "[model][edit][break]") {
    const auto result = breakGeometry(line(0, 0, 10, 0), {7, 1}, {3, -1});
    REQUIRE(result.has_value());
    REQUIRE(result->size() == 2);
    CHECK(lineIs((*result)[0], {0, 0}, {3, 0}));
    CHECK(lineIs((*result)[1], {7, 0}, {10, 0}));
}

TEST_CASE("BREAK at one point splits an open object", "[model][edit][break]") {
    const auto result = breakGeometry(line(0, 0, 10, 0), {4, 0}, {4, 0});
    REQUIRE(result.has_value());
    REQUIRE(result->size() == 2);
    CHECK(lineIs((*result)[0], {0, 0}, {4, 0}));
    CHECK(lineIs((*result)[1], {4, 0}, {10, 0}));

    CHECK_FALSE(breakGeometry(geo::Circle{{0, 0}, 5}, {5, 0}, {5, 0}).has_value());
}

TEST_CASE("BREAK of a circle removes counter-clockwise from the first point", "[model][edit][break]") {
    const auto result = breakGeometry(geo::Circle{{0, 0}, 5}, {5, 0}, {0, 5});
    REQUIRE(result.has_value());
    REQUIRE(result->size() == 1);
    const auto& rest = as<geo::Arc>(result->front());
    CHECK(samePoint(rest.startPoint(), {0, 5}));
    CHECK(samePoint(rest.endPoint(), {5, 0}));
    CHECK(geo::isClose(rest.sweepAngle().radians(), 1.5 * geo::kPi, 1e-7));
}

TEST_CASE("BREAK of an arc segment keeps the bulge of what is left", "[model][edit][break]") {
    // Upper half circle of radius 2 from (0,0) to (4,0), as a polyline.
    geo::Polyline bump;
    bump.vertices = {{{0, 0}, -1.0}, {{4, 0}, 0.0}};
    const auto result = breakGeometry(bump, {2, 2}, {4, 0});
    REQUIRE(result.has_value());
    REQUIRE(result->size() == 1);
    const auto& rest = as<geo::Polyline>(result->front());
    REQUIRE(rest.vertices.size() == 2);
    CHECK(samePoint(rest.vertices[1].position, {2, 2}));
    // A quarter circle, clockwise: bulge = -tan(90° / 4).
    CHECK(geo::isClose(rest.vertices[0].bulge, -std::tan(geo::kPi / 8.0), 1e-9));
}

// --- FILLET / CHAMFER -------------------------------------------------------

TEST_CASE("FILLET joins two lines with a tangent arc", "[model][edit][fillet]") {
    // An L whose lines stop short of the corner at (0,0).
    const auto result = filletLines(line(2, 0, 10, 0), {8, 0}, line(0, 3, 0, 10), {0, 8}, 2.0);
    REQUIRE(result.has_value());
    CHECK(lineIs(result->first, {2, 0}, {10, 0}));
    CHECK(lineIs(result->second, {0, 2}, {0, 10}));
    REQUIRE(result->bridge.has_value());
    const auto& arc = as<geo::Arc>(*result->bridge);
    CHECK(samePoint(arc.center, {2, 2}));
    CHECK(geo::isClose(arc.radius, 2.0));
    CHECK(geo::isClose(arc.sweepAngle().radians(), geo::kPi / 2.0, 1e-9));
}

TEST_CASE("FILLET with radius 0 makes a sharp corner", "[model][edit][fillet]") {
    const auto result = filletLines(line(0, 0, 10, 0), {8, 0}, line(5, -5, 5, 5), {5, 4}, 0.0);
    REQUIRE(result.has_value());
    CHECK(lineIs(result->first, {5, 0}, {10, 0}));
    CHECK(lineIs(result->second, {5, 0}, {5, 5}));
    CHECK_FALSE(result->bridge.has_value());
}

TEST_CASE("FILLET refuses parallel lines and a radius that does not fit", "[model][edit][fillet]") {
    CHECK_FALSE(filletLines(line(0, 0, 10, 0), {1, 0}, line(0, 5, 10, 5), {1, 5}, 1.0).has_value());
    CHECK_FALSE(filletLines(line(0, 0, 3, 0), {2, 0}, line(0, 0, 0, 3), {0, 2}, 10.0).has_value());
}

TEST_CASE("CHAMFER cuts the corner at the given distances", "[model][edit][chamfer]") {
    const auto result = chamferLines(line(0, 0, 10, 0), {8, 0}, line(0, 0, 0, 10), {0, 8}, 2.0, 3.0);
    REQUIRE(result.has_value());
    CHECK(lineIs(result->first, {2, 0}, {10, 0}));
    CHECK(lineIs(result->second, {0, 3}, {0, 10}));
    REQUIRE(result->bridge.has_value());
    CHECK(lineIs(*result->bridge, {2, 0}, {0, 3}));
}

// --- JOIN -------------------------------------------------------------------

TEST_CASE("JOIN merges collinear lines into one line", "[model][edit][join]") {
    const std::vector<EntityGeometry> pieces{line(0, 0, 5, 0), line(10, 0, 5, 0), line(20, 20, 30, 30)};
    const auto chains = joinGeometries(pieces);
    REQUIRE(chains.size() == 1);
    CHECK(lineIs(chains.front().geometry, {0, 0}, {10, 0}));
    CHECK(chains.front().sources == std::vector<std::size_t>{0, 1});
}

TEST_CASE("JOIN makes a polyline from lines and arcs, closed when it closes", "[model][edit][join]") {
    // Square 0..10 with the right side replaced by an arc bulging out.
    const geo::Arc bulge{{10, 5}, 5, geo::Angle::fromDegrees(-90), geo::Angle::fromDegrees(90)};
    const std::vector<EntityGeometry> pieces{line(0, 0, 10, 0), bulge, line(10, 10, 0, 10), line(0, 0, 0, 10)};
    const auto chains = joinGeometries(pieces);
    REQUIRE(chains.size() == 1);
    const auto& poly = as<geo::Polyline>(chains.front().geometry);
    CHECK(poly.closed);
    REQUIRE(poly.vertices.size() == 4);
    CHECK(chains.front().sources.size() == 4);
    int arcs = 0;
    for (const auto& v : poly.vertices) {
        if (!geo::isZero(v.bulge)) {
            ++arcs;
            CHECK(geo::isClose(std::abs(v.bulge), 1.0, 1e-9)); // half circle
        }
    }
    CHECK(arcs == 1);
}

TEST_CASE("JOIN merges arcs of one circle into one arc", "[model][edit][join]") {
    const geo::Arc a{{0, 0}, 5, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(90)};
    const geo::Arc b{{0, 0}, 5, geo::Angle::fromDegrees(90), geo::Angle::fromDegrees(200)};
    const std::vector<EntityGeometry> pieces{b, a};
    const auto chains = joinGeometries(pieces);
    REQUIRE(chains.size() == 1);
    const auto& arc = as<geo::Arc>(chains.front().geometry);
    CHECK(samePoint(arc.startPoint(), {5, 0}));
    CHECK(geo::isClose(arc.sweepAngle().radians(), geo::Angle::fromDegrees(200).radians(), 1e-9));
}

// --- FILLET of arcs and circles, polyline corners ---------------------------

TEST_CASE("FILLET joins a line and an arc with a tangent arc", "[model][edit][fillet]") {
    // Upper half circle r = 5 crossing the X axis at (±5, 0).
    const geo::Arc arc{{0, 0}, 5, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(180)};
    const auto result = filletCurves(line(-10, 0, 10, 0), {8, 0}, arc, {2.5, 4.33}, 1.0);
    REQUIRE(result.has_value());

    const double cx = std::sqrt(35.0); // centre (cx, 1): 1 above the line, 6 from the origin
    CHECK(lineIs(result->first, {cx, 0}, {10, 0}));
    const auto& kept = as<geo::Arc>(result->second);
    CHECK(samePoint(kept.startPoint(), Vec2{cx, 1.0} * (5.0 / 6.0)));
    CHECK(samePoint(kept.endPoint(), {-5, 0}));

    REQUIRE(result->bridge.has_value());
    const auto& fillet = as<geo::Arc>(*result->bridge);
    CHECK(samePoint(fillet.center, {cx, 1}));
    CHECK(geo::isClose(fillet.radius, 1.0));
    CHECK(fillet.sweepAngle().radians() < geo::kPi);
}

TEST_CASE("FILLET of two lines through filletCurves matches filletLines", "[model][edit][fillet]") {
    const auto result = filletCurves(line(2, 0, 10, 0), {8, 0}, line(0, 3, 0, 10), {0, 8}, 2.0);
    REQUIRE(result.has_value());
    CHECK(lineIs(result->first, {2, 0}, {10, 0}));
    CHECK(lineIs(result->second, {0, 2}, {0, 10}));
    CHECK(samePoint(as<geo::Arc>(*result->bridge).center, {2, 2}));
}

TEST_CASE("FILLET keeps a circle whole", "[model][edit][fillet]") {
    const auto result = filletCurves(geo::Circle{{0, 0}, 5}, {4, 3}, line(-10, -6, 10, -6), {3, -6}, 1.0);
    REQUIRE(result.has_value());
    CHECK(std::holds_alternative<geo::Circle>(result->first));
    REQUIRE(result->bridge.has_value());
    const auto& fillet = as<geo::Arc>(*result->bridge);
    // Tangent to the line (1 above it) and outside the circle (6 from its centre).
    CHECK(geo::isClose(fillet.center.y, -5.0, 1e-9));
    CHECK(geo::isClose(fillet.center.length(), 6.0, 1e-9));
}

TEST_CASE("FILLET with radius 0 meets a line and an arc at their crossing", "[model][edit][fillet]") {
    const geo::Arc arc{{0, 0}, 5, geo::Angle::fromDegrees(30), geo::Angle::fromDegrees(150)};
    // The line stops short of the arc; the arc must be extended down to it.
    const auto result = filletCurves(line(8, 0, 20, 0), {15, 0}, arc, {0, 5}, 0.0);
    REQUIRE(result.has_value());
    CHECK(lineIs(result->first, {5, 0}, {20, 0}));
    const auto& kept = as<geo::Arc>(result->second);
    CHECK(samePoint(kept.startPoint(), {5, 0}));
    CHECK_FALSE(result->bridge.has_value());
}

TEST_CASE("FILLET of a polyline rounds every corner", "[model][edit][fillet]") {
    const auto square = geo::Polyline::makeRectangle({0, 0}, {10, 5});
    const auto result = filletPolyline(square, 1.0);
    REQUIRE(result.has_value());
    CHECK(result->corners == 4);
    const auto& rounded = result->polyline;
    CHECK(rounded.closed);
    REQUIRE(rounded.vertices.size() == 8);
    int arcs = 0;
    for (const auto& v : rounded.vertices) {
        if (!geo::isZero(v.bulge)) {
            ++arcs;
            CHECK(geo::isClose(std::abs(v.bulge), std::tan(geo::kPi / 8.0), 1e-9));
        }
    }
    CHECK(arcs == 4);

    // A radius that does not fit leaves the corners alone.
    const auto tooBig = filletPolyline(square, 6.0);
    REQUIRE(tooBig.has_value());
    CHECK(tooBig->corners == 0);
    CHECK(tooBig->skipped == 4);
}

TEST_CASE("CHAMFER of an open polyline bevels its inner corner", "[model][edit][chamfer]") {
    geo::Polyline poly;
    poly.vertices = {{{0, 10}}, {{0, 0}}, {{10, 0}}};
    const auto result = chamferPolyline(poly, 2.0, 3.0);
    REQUIRE(result.has_value());
    CHECK(result->corners == 1);
    const auto& cut = result->polyline;
    REQUIRE(cut.vertices.size() == 4);
    CHECK(samePoint(cut.vertices[1].position, {0, 2}));
    CHECK(samePoint(cut.vertices[2].position, {3, 0}));
}

// --- CHAMFER of arcs --------------------------------------------------------

TEST_CASE("CHAMFER of a line and an arc measures along the arc", "[model][edit][chamfer]") {
    // Upper half circle r = 5 crossing the X axis at (±5, 0).
    const geo::Arc arc{{0, 0}, 5, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(180)};
    const double quarter = 5.0 * geo::kPi / 2.0;
    const auto result = chamferCurves(line(-20, 0, 20, 0), {18, 0}, arc, {3, 4}, 2.0, quarter);
    REQUIRE(result.has_value());
    CHECK(lineIs(result->first, {7, 0}, {20, 0}));
    const auto& kept = as<geo::Arc>(result->second);
    CHECK(samePoint(kept.startPoint(), {0, 5}));
    CHECK(samePoint(kept.endPoint(), {-5, 0}));
    REQUIRE(result->bridge.has_value());
    CHECK(lineIs(*result->bridge, {7, 0}, {0, 5}));

    CHECK_FALSE(chamferCurves(line(-20, 0, 20, 0), {18, 0}, arc, {3, 4}, 2.0, 100.0).has_value());
    CHECK_FALSE(chamferCurves(line(-20, 9, 20, 9), {18, 9}, arc, {3, 4}, 1.0, 1.0).has_value()); // never meet
    CHECK_FALSE(chamferCurves(geo::Circle{{0, 0}, 5}, {3, 4}, line(-20, 0, 20, 0), {18, 0}, 1.0, 1.0).has_value());
}

TEST_CASE("CHAMFER extends an arc to the corner first", "[model][edit][chamfer]") {
    const geo::Arc arc{{0, 0}, 5, geo::Angle::fromDegrees(45), geo::Angle::fromDegrees(180)};
    const auto result = chamferCurves(line(8, 0, 20, 0), {15, 0}, arc, {0, 5}, 1.0, 5.0 * geo::kPi / 6.0);
    REQUIRE(result.has_value());
    CHECK(lineIs(result->first, {6, 0}, {20, 0}));
    CHECK(samePoint(as<geo::Arc>(result->second).startPoint(), geo::Vec2::fromPolar(5.0, geo::Angle::fromDegrees(30))));
}

TEST_CASE("CHAMFER of two arcs, distance 0 meets them", "[model][edit][chamfer]") {
    // Two circles r = 5 crossing at (0, ±3).
    const geo::Arc left{{-4, 0}, 5, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(120)};
    const geo::Arc right{{4, 0}, 5, geo::Angle::fromDegrees(60), geo::Angle::fromDegrees(180)};
    const auto sharp = chamferCurves(left, {-4, 5}, right, {4, 5}, 0.0, 0.0);
    REQUIRE(sharp.has_value());
    CHECK_FALSE(sharp->bridge.has_value());
    CHECK(samePoint(as<geo::Arc>(sharp->first).startPoint(), {0, 3}));
    CHECK(samePoint(as<geo::Arc>(sharp->second).endPoint(), {0, 3}));

    const auto cut = chamferCurves(left, {-4, 5}, right, {4, 5}, 1.0, 1.0);
    REQUIRE(cut.has_value());
    const auto& bevel = as<geo::LineSegment>(*cut->bridge);
    CHECK(geo::isClose(bevel.start.y, bevel.end.y, 1e-9)); // symmetric
    CHECK(geo::isClose(bevel.start.x, -bevel.end.x, 1e-9));
}

TEST_CASE("CHAMFER of a polyline also cuts corners at arcs", "[model][edit][chamfer]") {
    // A half disc: its diameter and a half circle r = 10.
    geo::Polyline half;
    half.closed = true;
    half.vertices = {{{-10, 0}}, {{10, 0}, 1.0}};
    const auto result = chamferPolyline(half, 2.0, 10.0 * geo::kPi / 6.0);
    REQUIRE(result.has_value());
    CHECK(result->corners == 2);
    const auto& cut = result->polyline;
    REQUIRE(cut.vertices.size() == 4);
    // The first distance goes back, the second one forward.
    int arcs = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        if (!geo::isZero(cut.vertices[i].bulge)) {
            ++arcs;
            CHECK(samePoint(cut.vertices[i].position, geo::Vec2::fromPolar(10.0, geo::Angle::fromDegrees(30))));
            const double sweep = geo::kPi * 5.0 / 6.0 - 0.2;
            CHECK(geo::isClose(cut.vertices[i].bulge, std::tan(sweep / 4.0), 1e-9));
        }
    }
    CHECK(arcs == 1);

    // Where an arc runs smoothly into a line there is no corner.
    geo::Polyline slot;
    slot.closed = true;
    slot.vertices = {{{0, 0}}, {{20, 0}, 1.0}, {{20, 10}}, {{0, 10}, 1.0}};
    CHECK(chamferPolyline(slot, 1.0, 1.0)->corners == 0);
}
