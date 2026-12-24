// Polylines drawn as wide strips.

#include <microcad/core/geometry/Outline.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/geometry/WidePolyline.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>

using namespace microcad::core::geometry;

namespace {

bool isFilled(const Polyline& line, const Vec2& point) {
    return std::ranges::any_of(wideOutlines(line, 1e-4), [&](const auto& outline) { return isInsideOutline(outline, point); });
}

double areaOf(const std::vector<Vec2>& outline) {
    double twice = 0.0;
    for (std::size_t i = 0; i < outline.size(); ++i) {
        twice += outline[i].cross(outline[(i + 1) % outline.size()]);
    }
    return 0.5 * twice;
}

/// Along x, then up.
Polyline corner(double width) {
    Polyline out;
    out.vertices = {{{0.0, 0.0}}, {{10.0, 0.0}}, {{10.0, 10.0}}};
    setWidth(out, width);
    return out;
}

} // namespace

TEST_CASE("The width of a polyline", "[geometry][width]") {
    auto line = corner(0.0);
    CHECK_FALSE(isWide(line));
    CHECK(commonWidth(line) == 0.0);
    setWidth(line, 2.0);
    CHECK(isWide(line));
    CHECK(commonWidth(line) == 2.0);
    line.vertices.back().startWidth = 9.0; // no segment begins there
    CHECK(commonWidth(line) == 2.0);
    line.vertices[1].endWidth = 0.0;
    CHECK_FALSE(commonWidth(line).has_value());
}

TEST_CASE("Wide corners are full and sharp", "[geometry][width]") {
    const auto line = corner(2.0);
    CHECK(isFilled(line, {5.0, 0.9}));
    CHECK_FALSE(isFilled(line, {5.0, 1.1}));
    CHECK(isFilled(line, {10.9, -0.9})); // the point on the outer side
    CHECK_FALSE(isFilled(line, {-0.1, 0.0})); // flat ends
    const auto box = line.boundingBox();
    CHECK(areClose(box.min, {0.0, -1.0}));
    CHECK(areClose(box.max, {11.0, 10.0}));
    for (const auto& outline : wideOutlines(line, 1e-3)) {
        CHECK(areaOf(outline) > 0.0);
    }
}

TEST_CASE("A closed polyline has a corner where it begins", "[geometry][width]") {
    auto square = corner(2.0);
    square.vertices.emplace_back(Vec2{0.0, 10.0}, 0.0, 2.0, 2.0);
    square.closed = true;
    CHECK(isFilled(square, {-0.9, -0.9}));
    CHECK_FALSE(isFilled(square, {5.0, 5.0}));
}

TEST_CASE("An arrowhead and a tapered arc", "[geometry][width]") {
    Polyline arrow;
    arrow.vertices = {{{0.0, 0.0}, 0.0, 1.0, 1.0}, {{10.0, 0.0}, 0.0, 4.0, 0.0}, {{14.0, 0.0}}};
    CHECK(isFilled(arrow, {10.5, 1.5}));
    CHECK_FALSE(isFilled(arrow, {13.5, 1.0}));
    CHECK(isClose(distanceToWide(arrow, {5.0, 3.0}), 2.5));
    CHECK(distanceToWide(arrow, {5.0, 0.4}) == 0.0);

    for (const double bulge : {1.0, -1.0}) { // half a circle of radius 5, from 0 to 2 wide
        Polyline arc;
        arc.vertices = {{{0.0, 0.0}, bulge, 0.0, 2.0}, {{10.0, 0.0}}};
        const double side = bulge > 0.0 ? -1.0 : 1.0;
        CHECK(isFilled(arc, {5.0, side * 5.45}));
        CHECK(isFilled(arc, {5.0, side * 4.55}));
        CHECK_FALSE(isFilled(arc, {5.0, side * 5.6}));
        CHECK(isClose(distanceToWide(arc, {5.0, side * 6.0}), 0.5, 1e-6));
    }
}

TEST_CASE("A piece keeps the width it had there", "[geometry][width]") {
    Polyline line;
    line.vertices = {{{0.0, 0.0}, 0.0, 0.0, 4.0}, {{10.0, 0.0}, 0.0, 4.0, 4.0}, {{10.0, 10.0}}};
    const auto piece = pieceOf(line, 5.0, 12.0);
    REQUIRE(piece.vertices.size() == 3);
    CHECK(areClose(piece.vertices[0].position, {5.0, 0.0}));
    CHECK(isClose(piece.vertices[0].startWidth, 2.0));
    CHECK(isClose(piece.vertices[0].endWidth, 4.0));
    CHECK(areClose(piece.vertices[2].position, {10.0, 2.0}));

    line.vertices = {{{0.0, 0.0}, 1.0, 1.0, 1.0}, {{10.0, 0.0}, 1.0, 1.0, 1.0}}; // a circle
    line.closed = true;
    const double around = 10.0 * std::acos(-1.0);
    const auto over = pieceOf(line, 0.75 * around, 1.25 * around);
    REQUIRE(over.vertices.size() == 3);
    CHECK(areClose(over.vertices[0].position, {5.0, 5.0}));
    CHECK(areClose(over.vertices[1].position, {0.0, 0.0}));
    CHECK(areClose(over.vertices[2].position, {5.0, -5.0}));
}
