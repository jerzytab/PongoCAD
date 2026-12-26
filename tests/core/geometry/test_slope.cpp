#include <pongocad/core/geometry/Slope.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

using namespace pongocad::core::geometry;

namespace {

double lengthOf(const LineSegment& s) {
    return s.start.distanceTo(s.end);
}

SlopeEdge ring(double radius) {
    SlopeEdge out{{}, true};
    for (int i = 0; i < 180; ++i) {
        out.points.push_back(Vec2::fromPolar(radius, Angle::fromDegrees(i * 2.0)) + Vec2{6e6, 5e6}); // as on a map
    }
    return out;
}

double cross(const Vec2& a, const Vec2& b) {
    return a.x * b.y - a.y * b.x;
}

bool anyCross(const std::vector<LineSegment>& strokes) {
    for (std::size_t i = 0; i < strokes.size(); ++i) {
        for (std::size_t j = 0; j < i; ++j) {
            const auto& [a, b] = strokes[i];
            const auto& [c, d] = strokes[j];
            if (cross(b - a, c - a) * cross(b - a, d - a) < -1e-9 && cross(d - c, a - c) * cross(d - c, b - c) < -1e-9) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

TEST_CASE("A slope has long and short strokes in turn, half its width apart", "[geometry][slope]") {
    // The foot runs the other way, and lies on either side.
    for (const double y : {-8.0, 8.0}) {
        const auto strokes = slopeStrokes({{{0, 0}, {80, 0}}}, {{{80, y}, {0, y}}});
        REQUIRE(strokes.size() == 21);
        for (std::size_t i = 0; i < strokes.size(); ++i) {
            CHECK(areClose(strokes[i].start, {4.0 * static_cast<double>(i), 0.0}, 1e-6));
            CHECK(areClose(strokes[i].end, {4.0 * static_cast<double>(i), i % 2 == 0 ? y : y / 2.0}, 1e-6));
        }
    }
}

TEST_CASE("Strokes of a slope whose edges meet stay inside it", "[geometry][slope]") {
    // As in the annex: the top goes down to the foot at both ends.
    const auto strokes = slopeStrokes({{{0, 0}, {16, 10}, {96, 10}, {112, 0}}}, {{{0, 0}, {112, 0}}});
    REQUIRE(strokes.size() > 15);
    CHECK_FALSE(anyCross(strokes));
    for (const auto& s : strokes) {
        CHECK(lengthOf(s) > 0.01);
        CHECK(s.end.y > -1e-6);
        CHECK(s.end.y < 10.0);
    }
    // Down from the side of the slope it goes across the side.
    CHECK(strokes.front().end.x > strokes.front().start.x);
}

TEST_CASE("Strokes fan out at the corners of a slope", "[geometry][slope]") {
    for (const bool outwards : {true, false}) {
        SlopeEdge a{{{0, 0}, {60, 0}, {60, 60}}};
        SlopeEdge b{{{0, -10}, {70, -10}, {70, 60}}};
        const auto strokes = outwards ? slopeStrokes(a, b) : slopeStrokes(b, a);
        REQUIRE(strokes.size() > 15);
        CHECK_FALSE(anyCross(strokes));
        CHECK(areClose(strokes.front().start, outwards ? a.points[0] : b.points[0], 1e-6));
        CHECK(areClose(strokes.front().end, outwards ? b.points[0] : a.points[0], 1e-6));
        CHECK(areClose(strokes.back().end, outwards ? b.points[2] : a.points[2], 1e-6));
    }
}

TEST_CASE("A mound is a slope between two rings", "[geometry][slope]") {
    const auto strokes = slopeStrokes(ring(20.0), ring(30.0));
    CHECK(strokes.size() % 2 == 0);
    CHECK(strokes.size() == 2 * static_cast<std::size_t>(std::lround(40.0 * std::numbers::pi / 10.0)));
    for (std::size_t i = 0; i < strokes.size(); ++i) {
        CHECK(std::abs(lengthOf(strokes[i]) - (i % 2 == 0 ? 10.0 : 5.0)) < 0.05);
        CHECK(strokes[i].end.distanceTo({6e6, 5e6}) > 20.0);
    }
}

TEST_CASE("Edges that make no slope give no strokes", "[geometry][slope]") {
    CHECK(slopeStrokes({{{0, 0}, {80, 0}}}, {{{0, 0}, {80, 0}}}).empty());
    CHECK(slopeStrokes({{{0, 0}, {0, 0}}}, {{{0, 1}, {80, 1}}}).empty());
    CHECK(slopeStrokes({{{0, 0}}}, {{{0, 1}, {80, 1}}}).empty());
    CHECK(slopeStrokes({{{0, 0}, {80000, 0}}}, {{{0, 1}, {80000, 1}}}).empty());
}
