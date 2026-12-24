#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/snap/TouchingCircle.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

namespace geo = microcad::core::geometry;
namespace snap = microcad::core::snap;
using geo::Vec2;

namespace {

snap::HeldCurve held(const auto& shape, const Vec2& at) {
    return {.shape = shape, .at = at};
}

} // namespace

TEST_CASE("A circle of a given radius touches two objects", "[core][snap][touch]") {
    const geo::LineSegment level{{0.0, 0.0}, {10.0, 0.0}};
    const geo::LineSegment upright{{0.0, 1.0}, {0.0, 10.0}};
    for (const double side : {1.0, -1.0}) { // of the four, the one beside the clicks
        const auto found = snap::touchingCircle(held(level, {3.0 * side, 0.0}), held(upright, {0.0, 3.0}), 2.0);
        REQUIRE(found);
        CHECK(geo::areClose(found->center, {2.0 * side, 2.0}, 1e-9));
        CHECK(geo::isClose(found->radius, 2.0));
    }

    const geo::Circle a{{0.0, 0.0}, 2.0};
    const geo::Circle b{{10.0, 0.0}, 2.0};
    const auto between = snap::touchingCircle(held(a, {2.0, 0.0}), held(b, {8.0, 0.0}), 3.0);
    REQUIRE(between);
    CHECK(geo::areClose(between->center, {5.0, 0.0}, 1e-6));
    const auto around = snap::touchingCircle(held(a, {-2.0, 0.0}), held(b, {12.0, 0.0}), 7.0);
    REQUIRE(around);
    CHECK(geo::areClose(around->center, {5.0, 0.0}, 1e-6));
    CHECK_FALSE(snap::touchingCircle(held(a, {2.0, 0.0}), held(b, {8.0, 0.0}), 1.0)); // too small
    CHECK_FALSE(snap::touchingCircle(held(level, {}), held(level, {}), 1.0));
}

TEST_CASE("A circle touches three lines", "[core][snap][touch]") {
    // Far from the origin, as on a map.
    const Vec2 o{5'600'000.0, 7'400'000.0};
    const auto side = [&](const Vec2& p, const Vec2& q, const Vec2& at) { return held(geo::LineSegment{o + p, o + q}, o + at); };
    const auto inside = snap::touchingCircle(
        side({0.0, 0.0}, {4.0, 0.0}, {1.0, 0.0}), side({0.0, 0.0}, {0.0, 3.0}, {0.0, 1.0}), side({4.0, 0.0}, {0.0, 3.0}, {1.6, 1.8})
    );
    REQUIRE(inside);
    CHECK(geo::areClose(inside->center, o + Vec2{1.0, 1.0}, 1e-6));
    CHECK(geo::isClose(inside->radius, 1.0, 1e-6));

    const auto channel = snap::touchingCircle(
        held(geo::LineSegment{{0.0, 0.0}, {9.0, 0.0}}, {3.0, 0.0}), held(geo::LineSegment{{0.0, 4.0}, {9.0, 4.0}}, {3.0, 4.0}),
        held(geo::LineSegment{{0.0, 0.0}, {0.0, 4.0}}, {0.0, 2.0})
    );
    REQUIRE(channel);
    CHECK(geo::areClose(channel->center, {2.0, 2.0}, 1e-9));
    const auto level = [](double y) { return held(geo::LineSegment{{0.0, y}, {9.0, y}}, Vec2{3.0, y}); };
    CHECK_FALSE(snap::touchingCircle(level(0.0), level(4.0), level(6.0)));
}

TEST_CASE("A circle touches three circles, or circles and lines", "[core][snap][touch]") {
    // Three equal circles around the origin: a small one fits between them, a big one around.
    const auto place = [](double degrees) { return Vec2::fromPolar(5.0, geo::Angle::fromDegrees(degrees)); };
    const auto three = [&](double reach) {
        const auto one = [&](double degrees) {
            return held(geo::Circle{place(degrees), 2.0}, Vec2::fromPolar(reach, geo::Angle::fromDegrees(degrees)));
        };
        return snap::touchingCircle(one(90.0), one(210.0), one(330.0));
    };
    const auto small = three(3.0);
    const auto big = three(7.0);
    REQUIRE((small && big));
    CHECK(geo::areClose(small->center, {}, 1e-7));
    CHECK(geo::isClose(small->radius, 3.0, 1e-7));
    CHECK(geo::areClose(big->center, {}, 1e-7));
    CHECK(geo::isClose(big->radius, 7.0, 1e-7));

    // Two circles of radius 1 standing on a line, 4 apart, leave room for one more.
    const auto on = snap::touchingCircle(
        held(geo::Circle{{-2.0, 1.0}, 1.0}, {-1.0, 1.0}), held(geo::Circle{{2.0, 1.0}, 1.0}, {1.0, 1.0}),
        held(geo::LineSegment{{-5.0, 0.0}, {5.0, 0.0}}, {0.0, 0.0})
    );
    REQUIRE(on);
    CHECK(geo::areClose(on->center, {0.0, 1.0}, 1e-7));
    CHECK(geo::isClose(on->radius, 1.0, 1e-7));

    const auto corner = snap::touchingCircle(
        held(geo::LineSegment{{0.0, 0.0}, {9.0, 0.0}}, {1.0, 0.0}), held(geo::LineSegment{{0.0, 0.0}, {0.0, 9.0}}, {0.0, 1.0}),
        held(geo::Circle{{6.0, 6.0}, 3.0}, {3.9, 3.9})
    );
    REQUIRE(corner);
    // On the diagonal: r + r sqrt(2) + 3 = 6 sqrt(2).
    CHECK(geo::isClose(corner->radius, (6.0 * std::numbers::sqrt2 - 3.0) / (1.0 + std::numbers::sqrt2), 1e-7));
    CHECK(geo::areClose(corner->center, {corner->radius, corner->radius}, 1e-7));
}
