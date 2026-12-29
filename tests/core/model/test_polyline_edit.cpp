// PEDIT: the geometry of polylines being closed, reshaped and turned round.

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/geometry/WidePolyline.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/EditGeometry.hpp>
#include <pongocad/core/model/Measure.hpp>
#include <pongocad/core/model/PolylineEdit.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

namespace geo = pongocad::core::geometry;
using namespace pongocad::core::model;
using geo::Polyline;
using geo::Vec2;

namespace {

Polyline lineOf(std::vector<geo::PolylineVertex> vertices, bool closed = false) {
    Polyline out;
    out.vertices = std::move(vertices);
    out.closed = closed;
    return out;
}

const double kQuarter = std::tan(std::numbers::pi / 8.0); ///< bulge of a quarter of a circle

/// The direction in which a segment sets off or arrives.
Vec2 directionAt(const Polyline& line, std::size_t segment, bool atEnd) {
    const auto& from = line.vertices[segment];
    const auto chord = line.vertices[(segment + 1) % line.vertices.size()].position - from.position;
    const double half = 2.0 * std::atan(from.bulge);
    return chord.normalized().rotated(geo::Angle::fromRadians(atEnd ? half : -half));
}

} // namespace

TEST_CASE("Lines and arcs become polylines of the same shape", "[core][model][pedit]") {
    const geo::Arc arc{{1.0, 2.0}, 5.0, geo::Angle::fromDegrees(30.0), geo::Angle::fromDegrees(250.0)};
    const auto line = polylineOf(arc);
    REQUIRE(line);
    CHECK(geo::isClose(curveLength(*line).value_or(0.0), arc.length(), 1e-9));
    CHECK(geo::isClose(line->distanceToPoint(arc.midPoint()), 0.0, 1e-9));
    CHECK(polylineOf(geo::LineSegment{{0.0, 0.0}, {1.0, 0.0}}));
    CHECK_FALSE(polylineOf(geo::Circle{{0.0, 0.0}, 1.0}));
}

TEST_CASE("Polylines are closed, opened and reversed", "[core][model][pedit]") {
    const auto open = lineOf({{{0.0, 0.0}}, {{4.0, 0.0}, kQuarter}, {{4.0, 3.0}}});
    const auto closed = closedPolyline(open);
    REQUIRE(closed);
    CHECK(closed->closed);
    CHECK(closed->vertices.size() == 3);
    CHECK_FALSE(openedPolyline(*closed).closed);
    // Already back at its start: the double vertex goes.
    const auto back = closedPolyline(lineOf({{{0.0, 0.0}}, {{4.0, 0.0}}, {{4.0, 3.0}}, {{0.0, 0.0}}}));
    REQUIRE(back);
    CHECK(back->vertices.size() == 3);
    CHECK_FALSE(closedPolyline(lineOf({{{0.0, 0.0}}, {{4.0, 0.0}}})));

    for (const auto& line : {open, *closed}) {
        const auto turned = reversedPolyline(line);
        CHECK(geo::isClose(curveLength(turned).value_or(0.0), curveLength(line).value_or(1.0), 1e-9));
        const auto arc = geo::bulgeToArc({4.0, 0.0}, {4.0, 3.0}, kQuarter);
        REQUIRE(arc);
        CHECK(geo::isClose(turned.distanceToPoint(arc->midPoint()), 0.0, 1e-9)); // bends the same way
        const auto again = reversedPolyline(turned);
        for (std::size_t i = 0; i < line.vertices.size(); ++i) {
            CHECK(geo::areClose(again.vertices[i].position, line.vertices[i].position));
            CHECK(geo::isClose(again.vertices[i].bulge, line.vertices[i].bulge));
        }
    }
}

TEST_CASE("Vertices are added", "[core][model][pedit]") {
    const auto line = lineOf({{{0.0, 0.0}}, {{10.0, 0.0}}, {{10.0, 10.0}}});
    const auto positionsAfter = [&](const Vec2& point) {
        const auto changed = withVertexAt(line, point);
        REQUIRE(changed);
        REQUIRE(changed->vertices.size() == 4);
        return changed->vertices;
    };
    CHECK(geo::areClose(positionsAfter({5.0, 1.0})[1].position, {5.0, 1.0})); // bent
    CHECK(geo::areClose(positionsAfter({-3.0, 1.0})[0].position, {-3.0, 1.0})); // before the start
    CHECK(geo::areClose(positionsAfter({11.0, 14.0})[3].position, {11.0, 14.0})); // past the end
    CHECK_FALSE(withVertexAt(line, {10.0, 0.0}));

    for (const double bulge : {kQuarter, -kQuarter, 2.0}) { // an arc keeps its shape
        const auto round = lineOf({{{0.0, 0.0}, bulge}, {{10.0, 0.0}}});
        const auto arc = geo::bulgeToArc({0.0, 0.0}, {10.0, 0.0}, bulge);
        REQUIRE(arc);
        const auto split = withVertexAt(round, arc->midPoint() + Vec2{0.3, 0.0});
        REQUIRE(split);
        REQUIRE(split->vertices.size() == 3);
        CHECK(geo::isClose(curveLength(*split).value_or(0.0), arc->length(), 1e-9));
        CHECK(geo::isClose(split->distanceToPoint(arc->midPoint()), 0.0, 1e-9));
        const auto whole = withoutVertex(*split, 1);
        REQUIRE(whole);
        CHECK(geo::isClose(whole->vertices[0].bulge, bulge, 1e-9));
    }
}

TEST_CASE("Vertices are deleted", "[core][model][pedit]") {
    const auto line = lineOf({{{0.0, 0.0}}, {{10.0, 0.0}, kQuarter}, {{10.0, 10.0}}});
    for (const std::size_t at : {0u, 1u, 2u}) {
        const auto changed = withoutVertex(line, at);
        REQUIRE(changed);
        CHECK(changed->vertices.size() == 2);
        CHECK(changed->vertices.back().bulge == 0.0);
        CHECK_FALSE(withoutVertex(*changed, 0));
    }
    CHECK(withoutVertex(line, 1)->vertices[0].bulge == 0.0);
    const auto square = Polyline::makeRectangle({0.0, 0.0}, {4.0, 4.0});
    const auto triangle = withoutVertex(square, 0);
    REQUIRE(triangle);
    CHECK_FALSE(withoutVertex(*triangle, 0));
}

TEST_CASE("Arcs are fitted through the vertices", "[core][model][pedit]") {
    SECTION("a square gives its circle") {
        const auto circle = fittedWithArcs(Polyline::makeRectangle({0.0, 0.0}, {4.0, 4.0}));
        REQUIRE(circle);
        CHECK(circle->vertices.size() == 4);
        CHECK(geo::isClose(curveLength(*circle).value_or(0.0), 2.0 * std::numbers::pi * 2.0 * std::numbers::sqrt2, 1e-9));
    }
    SECTION("any line becomes smooth") {
        for (const bool closed : {false, true}) {
            const auto line = lineOf({{{0.0, 0.0}}, {{10.0, 1.0}}, {{12.0, 8.0}}, {{12.0, 8.0}}, {{3.0, 9.0}}, {{5.0, 15.0}}}, closed);
            const auto smooth = fittedWithArcs(line);
            REQUIRE(smooth);
            for (const auto& vertex : line.vertices) {
                CHECK(geo::areClose(smooth->vertices[nearestVertex(*smooth, vertex.position)].position, vertex.position, 1e-9));
            }
            const std::size_t segments = smooth->segmentCount();
            for (std::size_t i = 0; i + (closed ? 0u : 1u) < segments; ++i) {
                CHECK(geo::areClose(directionAt(*smooth, i, true), directionAt(*smooth, (i + 1) % segments, false), 1e-6));
            }
        }
    }
    SECTION("points on one line stay straight") {
        const auto flat = fittedWithArcs(lineOf({{{0.0, 0.0}}, {{1.0, 0.0}}, {{5.0, 0.0}}}));
        REQUIRE(flat);
        CHECK(flat->vertices.size() == 3);
        CHECK(geo::isClose(curveLength(*flat).value_or(0.0), 5.0, 1e-9));
    }
    SECTION("there and back") {
        const auto turn = fittedWithArcs(lineOf({{{0.0, 0.0}}, {{5.0, 0.0}}, {{0.0, 0.0}}}));
        REQUIRE(turn);
        for (const auto& vertex : turn->vertices) {
            CHECK(std::isfinite(vertex.bulge));
            CHECK(std::isfinite(vertex.position.x));
        }
    }
    CHECK_FALSE(fittedWithArcs(lineOf({{{0.0, 0.0}}, {{1.0, 0.0}}})));
}

TEST_CASE("Editing keeps the width of segments", "[model][pedit][width]") {
    // From 0 to 4 wide, then 4.
    const auto line = lineOf({{{0.0, 0.0}, 0.0, 0.0, 4.0}, {{10.0, 0.0}, 0.0, 4.0, 4.0}, {{10.0, 10.0}}});
    const auto widthsOf = [](const Polyline& of, std::size_t at) { return std::pair{of.vertices[at].startWidth, of.vertices[at].endWidth}; };

    const auto back = reversedPolyline(line);
    CHECK(widthsOf(back, 0) == std::pair{4.0, 4.0});
    CHECK(widthsOf(back, 1) == std::pair{4.0, 0.0});

    const auto split = withVertexAt(line, {5.0, 0.0});
    REQUIRE(split);
    CHECK(widthsOf(*split, 0) == std::pair{0.0, 2.0});
    CHECK(widthsOf(*split, 1) == std::pair{2.0, 4.0});
    const auto whole = withoutVertex(*split, 1);
    REQUIRE(whole);
    CHECK(widthsOf(*whole, 0) == std::pair{0.0, 4.0});

    const auto closed = closedPolyline(line);
    REQUIRE(closed);
    CHECK(widthsOf(*closed, 2) == std::pair{4.0, 4.0});

    auto same = line;
    geo::setWidth(same, 3.0);
    const auto arcs = fittedWithArcs(same);
    REQUIRE(arcs);
    CHECK(geo::commonWidth(*arcs) == 3.0);
}

TEST_CASE("Trimming, corners, joining and scaling of wide polylines", "[model][edit][width]") {
    const auto line = lineOf({{{0.0, 0.0}, 0.0, 0.0, 4.0}, {{10.0, 0.0}, 0.0, 4.0, 4.0}, {{10.0, 10.0}}});
    const std::vector<EntityGeometry> cutters{geo::LineSegment{{5.0, -5.0}, {5.0, 5.0}}};
    const auto left = trimGeometry(line, cutters, {2.0, 0.0});
    REQUIRE(left);
    REQUIRE(left->size() == 1);
    CHECK(geo::isClose(std::get<Polyline>(left->front()).vertices[0].startWidth, 2.0));

    const auto larger = std::get<Polyline>(scaleGeometry(line, {0.0, 0.0}, 3.0));
    CHECK(geo::isClose(larger.vertices[0].endWidth, 12.0));

    auto wide = line;
    geo::setWidth(wide, 2.0);
    const auto rounded = filletPolyline(wide, 2.0);
    REQUIRE(rounded);
    CHECK(rounded->polyline.vertices.size() == 4);
    CHECK(geo::commonWidth(rounded->polyline) == 2.0);

    // Straight ones make a line, unless they are wide.
    const std::vector<EntityGeometry> pieces{
        lineOf({{{0.0, 0.0}, 0.0, 2.0, 2.0}, {{5.0, 0.0}}}), geo::LineSegment{{5.0, 0.0}, {9.0, 0.0}}
    };
    const auto chains = joinGeometries(pieces);
    REQUIRE(chains.size() == 1);
    REQUIRE(std::holds_alternative<Polyline>(chains.front().geometry));
    CHECK(std::get<Polyline>(chains.front().geometry).vertices[0].startWidth == 2.0);

    const auto beside = offsetObject(wide, 3.0, {5.0, 5.0});
    REQUIRE(beside.size() == 1);
    CHECK(geo::commonWidth(std::get<Polyline>(beside.front())) == 2.0);
}

TEST_CASE("A box touches a wide polyline by its strip", "[model][width]") {
    auto line = lineOf({{{0.0, 0.0}}, {{10.0, 0.0}}});
    const geo::BoundingBox above{{4.0, 1.5}, {5.0, 1.8}};
    CHECK_FALSE(doesGeometryCrossOrInsideBox(line, above));
    geo::setWidth(line, 4.0);
    CHECK(doesGeometryCrossOrInsideBox(line, above));
    CHECK_FALSE(doesGeometryCrossOrInsideBox(line, geo::BoundingBox{{4.0, 2.5}, {5.0, 2.8}}));
}

TEST_CASE("Ends within the gap are joined", "[core][model][pedit]") {
    const auto corner = std::vector{lineOf({{{0.0, 0.0}}, {{9.0, 0.0}}}), lineOf({{{10.0, 10.0}}, {{10.0, 1.0}}})};
    CHECK(joinedPolylines(corner, 0.0).empty());
    CHECK(joinedPolylines(corner, 1.0).empty()); // about 1.41 apart
    SECTION("straight segments go to their corner") {
        const auto joined = joinedPolylines(corner, 2.0);
        REQUIRE(joined.size() == 1);
        CHECK(joined.front().sources == std::vector<std::size_t>{0, 1});
        const auto& line = joined.front().line;
        REQUIRE(line.vertices.size() == 3);
        CHECK(geo::areClose(line.vertices[1].position, {10.0, 0.0}));
        CHECK(geo::areClose(line.vertices[2].position, {10.0, 10.0}));
        CHECK_FALSE(line.closed);
    }
    SECTION("parallel ones get a segment between them") {
        const auto joined = joinedPolylines(
            std::vector{lineOf({{{0.0, 0.0}, 0.0, 2.0, 2.0}, {{9.0, 0.0}}}), lineOf({{{10.0, 0.5}, 0.0, 1.0, 1.0}, {{20.0, 0.5}}})}, 2.0
        );
        REQUIRE(joined.size() == 1);
        const auto& line = joined.front().line;
        REQUIRE(line.vertices.size() == 4);
        CHECK(line.vertices[1].startWidth == 2.0);
        CHECK(line.vertices[1].endWidth == 1.0);
    }
    SECTION("the closest end wins") {
        const auto joined = joinedPolylines(
            std::vector{lineOf({{{0.0, 0.0}}, {{10.0, 0.0}}}), lineOf({{{10.5, 0.0}}, {{10.5, 5.0}}}), lineOf({{{10.0, 0.0}}, {{10.0, -5.0}}})}, 1.0
        );
        REQUIRE(joined.size() == 1);
        CHECK(joined.front().sources == std::vector<std::size_t>{0, 2});
    }
}

TEST_CASE("A loop of pieces becomes a closed polyline", "[core][model][pedit]") {
    const auto side = [](Vec2 a, Vec2 b) { return lineOf({{a}, {b}}); };
    // Drawn in any order and direction, the last corner open.
    const auto joined = joinedPolylines(
        std::vector{side({10, 10}, {10, 0}), side({0, 0}, {10, 0}), side({0, 10}, {10, 10}), side({0, 9.5}, {0, 0}), side({50, 0}, {60, 0})}, 1.0
    );
    REQUIRE(joined.size() == 1);
    CHECK(joined.front().sources == std::vector<std::size_t>{0, 1, 2, 3});
    const auto& line = joined.front().line;
    CHECK(line.closed);
    CHECK(line.vertices.size() == 4);
    CHECK(geo::isClose(curveLength(line).value_or(0.0), 40.0, 1e-9));

    const auto circle = joinedPolylines(
        std::vector{lineOf({{{-1.0, 0.0}, 1.0}, {{1.0, 0.0}}}), lineOf({{{-1.0, 0.0}, -1.0}, {{1.0, 0.0}}})}, 0.0
    );
    REQUIRE(circle.size() == 1);
    CHECK(circle.front().line.closed);
    CHECK(geo::isClose(curveLength(circle.front().line).value_or(0.0), 2.0 * std::numbers::pi, 1e-9));
}

TEST_CASE("A polyline becomes a spline pulled by its vertices", "[core][model][pedit]") {
    const auto curve = splineOf(lineOf({{{0.0, 0.0}}, {{5.0, 8.0}}, {{10.0, 0.0}}, {{15.0, 8.0}}}));
    REQUIRE(curve);
    CHECK(curve->controls.size() == 4);
    CHECK(geo::areClose(curve->endPoint(), {15.0, 8.0}));
    CHECK_FALSE(splineOf(lineOf({{{0.0, 0.0}}, {{5.0, 8.0}}})));
    CHECK(splineOf(lineOf({{{0.0, 0.0}}, {{5.0, 8.0}}, {{10.0, 0.0}}}, true))->closed);
}
