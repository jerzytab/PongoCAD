#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Entity.hpp>

#include <catch2/catch_test_macros.hpp>

#include <vector>

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;

namespace {

const geo::BoundingBox kRight{{5.0, -20.0}, {30.0, 20.0}};
const geo::Vec2 kDelta{4.0, 1.0};

template <typename T>
T stretched(const model::EntityGeometry& geometry) {
    const auto result = model::stretchGeometry(geometry, kRight, kDelta);
    REQUIRE(result);
    REQUIRE(std::holds_alternative<T>(*result));
    return std::get<T>(*result);
}

} // namespace

TEST_CASE("Stretching moves only the points in the window", "[model][stretch]") {
    const auto line = stretched<geo::LineSegment>(geo::LineSegment{{0, 0}, {10, 0}});
    CHECK(geo::areClose(line.start, {0, 0}));
    CHECK(geo::areClose(line.end, {14, 1}));

    geo::Polyline rectangle;
    rectangle.closed = true;
    rectangle.vertices = {{{0, 0}}, {{10, 0}}, {{10, 5}, 0.5}, {{0, 5}}};
    const auto wide = stretched<geo::Polyline>(rectangle);
    CHECK(geo::areClose(wide.vertices[0].position, {0, 0}));
    CHECK(geo::areClose(wide.vertices[1].position, {14, 1}));
    CHECK(geo::areClose(wide.vertices[2].position, {14, 6}));
    CHECK(wide.vertices[2].bulge == 0.5);

    geo::Hatch hatch;
    hatch.loops = {rectangle};
    CHECK(geo::areClose(stretched<geo::Hatch>(hatch).loops[0].vertices[1].position, {14, 1}));
}

TEST_CASE("Circles move whole by their centre", "[model][stretch]") {
    CHECK(geo::areClose(stretched<geo::Circle>(geo::Circle{{6, 0}, 3.0}).center, {10, 1}));
    CHECK_FALSE(model::stretchGeometry(geo::Circle{{4, 0}, 3.0}, kRight, kDelta));
    // Crossing the window is not enough.
    CHECK_FALSE(model::stretchGeometry(geo::LineSegment{{0, 0}, {40, 0}}, kRight, kDelta));
}

TEST_CASE("An arc keeps its height when one end is stretched", "[model][stretch]") {
    // From (10, 0) over (0, 10) to (-10, 0).
    const geo::Arc half{{0, 0}, 10.0, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(180)};
    const auto result = model::stretchGeometry(half, kRight, {10.0, 0.0});
    REQUIRE(result);
    const auto& arc = std::get<geo::Arc>(*result);
    CHECK(geo::areClose(arc.startPoint(), {20, 0}));
    CHECK(geo::areClose(arc.endPoint(), {-10, 0}));
    CHECK(geo::areClose(arc.midPoint(), {5, 10}));
}

TEST_CASE("A dimension follows the point it measures", "[model][stretch]") {
    geo::Dimension dimension;
    dimension.first = {0, 0};
    dimension.second = {10, 0};
    dimension.linePoint = {0, 8};
    const auto result = model::stretchGeometry(dimension, kRight, {5.0, 0.0});
    REQUIRE(result);
    CHECK(geo::isClose(std::get<geo::Dimension>(*result).value(), 15.0));
}

TEST_CASE("Splines stretch by the points that shape them", "[model][stretch]") {
    const std::vector<geo::Vec2> points{{0, 0}, {3, 4}, {10, 0}};
    const auto spline = geo::Spline::throughPoints(points, false);
    REQUIRE(spline);
    const auto result = stretched<geo::Spline>(*spline);
    CHECK(geo::areClose(result.startPoint(), {0, 0}));
    CHECK(geo::areClose(result.endPoint(), {14, 1}));
    CHECK(geo::isClose(result.distanceToPoint({3, 4}), 0.0, 1e-6));
}
