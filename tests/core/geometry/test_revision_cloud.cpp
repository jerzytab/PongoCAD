// The arcs of a revision cloud.

#include <pongocad/core/geometry/RevisionCloud.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace pongocad::core::geometry;

namespace {

bool hasVertex(const Polyline& poly, const Vec2& p) {
    return std::ranges::any_of(poly.vertices, [&](const PolylineVertex& v) { return areClose(v.position, p, 1e-9); });
}

} // namespace

TEST_CASE("A cloud has equal arcs that meet in the corners", "[geometry][cloud]") {
    auto box = Polyline::makeRectangle({0, 0}, {100, 60});
    const auto cloud = makeRevisionCloud(box, 10.0);
    CHECK(cloud.closed);
    CHECK(cloud.vertices.size() == 32); // 10 + 6 + 10 + 6
    for (const Vec2 corner : {Vec2{0, 0}, Vec2{100, 0}, Vec2{100, 60}, Vec2{0, 60}, Vec2{30, 0}}) {
        CHECK(hasVertex(cloud, corner));
    }
    // Every arc is outside the box, whichever way it was drawn.
    const auto bounds = cloud.boundingBox();
    CHECK(bounds.min.x < -2.0);
    CHECK(bounds.max.y > 62.0);
    std::ranges::reverse(box.vertices);
    CHECK(isClose(makeRevisionCloud(box, 10.0).boundingBox().min.x, bounds.min.x, 1e-9));

    const auto inward = makeRevisionCloud(box, 10.0, true).boundingBox();
    CHECK(areClose(inward.min, {0, 0}, 1e-9));
    CHECK(areClose(inward.max, {100, 60}, 1e-9));
}

TEST_CASE("A cloud follows round outlines without corners", "[geometry][cloud]") {
    Polyline circle;
    circle.closed = true;
    circle.vertices = {{{10, 0}, 1.0}, {{-10, 0}, 1.0}};
    const auto cloud = makeRevisionCloud(circle, 5.0);
    CHECK(cloud.vertices.size() == 13); // 62.8 / 5
    for (const auto& v : cloud.vertices) {
        CHECK(isClose(v.position.length(), 10.0, 1e-9));
    }
    CHECK(cloud.boundingBox().max.x > 10.0);
    CHECK(makeRevisionCloud(circle, 1000.0).vertices.size() == 3);
}

TEST_CASE("Sizes a cloud can cope with", "[geometry][cloud]") {
    const auto small = Polyline::makeRectangle({0, 0}, {0.6, 0.6});
    const auto large = Polyline::makeRectangle({0, 0}, {60000, 60000});
    CHECK(makeRevisionCloud(small, 0.0).vertices.size() == 24);
    CHECK(makeRevisionCloud(large, 0.0).vertices.size() == 24);
    CHECK(makeRevisionCloud(large, 0.001).vertices.size() <= 5000);
    CHECK(makeRevisionCloud(small, 100.0).vertices.size() == 4);
    CHECK(makeRevisionCloud({}, 1.0).vertices.empty());
    CHECK(makeRevisionCloud(Polyline::makeRectangle({1, 1}, {1, 1}), 1.0).vertices.empty());
    Polyline line;
    line.vertices = {{{0, 0}}, {{30, 0}}};
    const auto open = makeRevisionCloud(line, 10.0);
    CHECK_FALSE(open.closed);
    REQUIRE(open.vertices.size() == 4);
    CHECK(areClose(open.vertices.back().position, {30, 0}));
    CHECK(open.vertices.back().bulge == 0.0);
}
