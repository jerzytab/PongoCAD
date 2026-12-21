#include <opencad2d/core/geometry/Dimension.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace opencad2d::core::geometry;

namespace {

Dimension linear(Vec2 a, Vec2 b, Vec2 at, double degrees = 0.0) {
    Dimension d;
    d.first = a;
    d.second = b;
    d.linePoint = at;
    d.rotation = Angle::fromDegrees(degrees);
    return d;
}

Dimension radial(DimensionKind kind, Vec2 center, double radius, Vec2 at) {
    Dimension d;
    d.kind = kind;
    d.first = kind == DimensionKind::Radius ? center : center - Vec2{radius, 0.0};
    d.second = center + Vec2{radius, 0.0};
    d.placeLine(at);
    return d;
}

Dimension angular(Vec2 vertex, Vec2 a, Vec2 b, Vec2 at) {
    Dimension d;
    d.kind = DimensionKind::Angular;
    d.vertex = vertex;
    d.first = a;
    d.second = b;
    d.linePoint = at;
    return d;
}

bool hasLine(const DimensionParts& parts, Vec2 a, Vec2 b) {
    return std::ranges::any_of(parts.lines, [&](const LineSegment& l) {
        return (areClose(l.start, a, 1e-6) && areClose(l.end, b, 1e-6))
            || (areClose(l.start, b, 1e-6) && areClose(l.end, a, 1e-6));
    });
}

} // namespace

TEST_CASE("Linear dimension measures along its line", "[geometry][dimension]") {
    CHECK(isClose(linear({0, 0}, {40, 30}, {10, 50}).value(), 40.0));
    CHECK(isClose(linear({0, 0}, {40, 30}, {60, 10}, 90.0).value(), 30.0));
    auto aligned = linear({0, 0}, {40, 30}, {10, 50});
    aligned.kind = DimensionKind::Aligned;
    CHECK(isClose(aligned.value(), 50.0));
}

TEST_CASE("Linear dimension is laid out as ISO-25", "[geometry][dimension]") {
    const auto parts = linear({0, 0}, {40, 0}, {10, 20}).parts();
    CHECK(hasLine(parts, {0, 0.625}, {0, 21.25}));
    CHECK(hasLine(parts, {40, 0.625}, {40, 21.25}));
    CHECK(hasLine(parts, {0, 20}, {40, 20}));
    REQUIRE(parts.arrows.size() == 2);
    CHECK(areClose(parts.arrows[0][0], {0, 20}));
    CHECK(parts.arrows[0][1].x > 0.0); // body inside
    CHECK(areClose(parts.arrows[1][0], {40, 20}));
    CHECK(parts.text.content == "40");
    // Above the line by the gap, in the middle.
    CHECK(areClose(parts.text.position, {20, 20 + 0.625 + 1.25}));
}

TEST_CASE("Dimension text is readable from below and from the left", "[geometry][dimension]") {
    const auto up = linear({0, 0}, {0, 40}, {-10, 5}, 90.0).parts();
    CHECK(isClose(up.text.rotation.degrees(), 90.0));
    CHECK(up.text.position.x < -10.0);
    const auto down = linear({0, 40}, {0, 0}, {-10, 5}, 270.0).parts();
    CHECK(isClose(down.text.rotation.degrees(), 90.0));
    CHECK(down.text.position.x < -10.0);
    CHECK(isClose(linear({40, 0}, {0, 0}, {0, 5}, 180.0).parts().text.rotation.degrees(), 0.0));
}

TEST_CASE("Arrows and then text leave a short dimension", "[geometry][dimension]") {
    const auto tight = linear({0, 0}, {6, 0}, {0, 10}).parts();
    CHECK(tight.arrows[0][1].x < 0.0);
    CHECK(isClose(tight.text.position.x, 3.0));
    const auto tiny = linear({0, 0}, {1.5, 0}, {0, 10}).parts();
    CHECK(tiny.text.position.x > 1.5 + 5.0);
    const auto line = std::ranges::max_element(tiny.lines, {}, &LineSegment::length);
    CHECK(std::max(line->start.x, line->end.x) > tiny.text.position.x); // runs under the text
}

TEST_CASE("Measured text follows the style", "[geometry][dimension]") {
    auto d = linear({0, 0}, {12.5, 0}, {0, 10});
    CHECK(d.measuredText() == "12,5");
    d.style.trimZeros = false;
    CHECK(d.measuredText() == "12,50");
    d.style.decimalSeparator = '.';
    d.style.lengthFactor = 10.0;
    CHECK(d.measuredText() == "125.00");
    d.style = {};
    d.second = {100, 0};
    CHECK(d.measuredText() == "100"); // only zeros after the separator go
    d.style.decimals = 0;
    CHECK(d.measuredText() == "100");
    d.text = "2x <> H7";
    CHECK(d.displayedText() == "2x 100 H7");
    d.text = "wg tabeli";
    CHECK(d.displayedText() == "wg tabeli");
}

TEST_CASE("Style scale enlarges the look but not the value", "[geometry][dimension]") {
    auto d = linear({0, 0}, {4000, 0}, {0, 500});
    d.style.scale = 100.0;
    const auto parts = d.parts();
    CHECK(isClose(parts.text.height, 250.0));
    CHECK(parts.text.content == "4000");
    CHECK(hasLine(parts, {0, 62.5}, {0, 625}));
}

TEST_CASE("Radius and diameter dimensions turn to their text", "[geometry][dimension]") {
    const auto inside = radial(DimensionKind::Radius, {10, 10}, 20.0, {10, 20});
    CHECK(inside.measuredText() == "R20");
    CHECK(areClose(inside.second, {10, 30}));
    const auto in = inside.parts();
    REQUIRE(in.arrows.size() == 1);
    CHECK(areClose(in.arrows[0][0], {10, 30}));
    CHECK(in.arrows[0][1].y < 30.0);

    const auto outside = radial(DimensionKind::Radius, {10, 10}, 20.0, {50, 10}).parts();
    CHECK(outside.arrows[0][1].x > 30.0);

    const auto diameter = radial(DimensionKind::Diameter, {0, 0}, 6.25, {0, 20});
    CHECK(diameter.measuredText() == "Ø12,5");
    CHECK(areClose(diameter.first, {0, -6.25}));
    CHECK(diameter.parts().arrows.size() == 2);
}

TEST_CASE("Angular dimension measures the side of its arc", "[geometry][dimension]") {
    CHECK(isClose(angular({0, 0}, {30, 0}, {0, 30}, {15, 15}).value(), 90.0));
    CHECK(isClose(angular({0, 0}, {0, 30}, {30, 0}, {15, 15}).value(), 90.0));
    CHECK(isClose(angular({0, 0}, {30, 0}, {0, 30}, {-15, -15}).value(), 270.0));
    const auto parts = angular({0, 0}, {10, 0}, {0, 50}, {30, 30}).parts();
    CHECK(parts.text.content == "90°");
    REQUIRE(parts.arcs.size() == 1);
    // Only the short arm needs an extension line.
    CHECK(parts.lines.size() == 1);
}

TEST_CASE("Angle between two lines is taken where the cursor is", "[geometry][dimension]") {
    const LineSegment flat{{10, 0}, {50, 0}};
    const LineSegment steep{{10, 10}, {40, 40}};
    const auto acute = Dimension::betweenLines(flat, steep, {30, 10});
    REQUIRE(acute);
    CHECK(areClose(acute->vertex, {0, 0}));
    CHECK(isClose(acute->value(), 45.0));
    CHECK(isClose(Dimension::betweenLines(flat, steep, {-5, 20})->value(), 135.0));
    CHECK(isClose(Dimension::betweenLines(flat, steep, {-30, -10})->value(), 45.0));
    CHECK_FALSE(Dimension::betweenLines(flat, LineSegment{{0, 5}, {9, 5}}, {0, 0}));
}

TEST_CASE("Dimension grips move the points, the line and the text", "[geometry][dimension]") {
    const auto d = linear({0, 0}, {40, 0}, {0, 20});
    const auto grips = d.gripPoints();
    REQUIRE(grips.size() == 5);
    CHECK(areClose(grips[4], {20, 20}));
    CHECK(isClose(d.withGripMoved(1, {60, 5}).value(), 60.0));
    CHECK(areClose(d.withGripMoved(2, {3, 30}).gripPoints()[4], {20, 30}));

    const auto shifted = d.withGripMoved(4, {30, 25});
    REQUIRE(shifted.textShift);
    CHECK(isClose(*shifted.textShift, 10.0));
    CHECK(areClose(shifted.gripPoints()[4], {30, 25}));
    CHECK_FALSE(shifted.withGripMoved(4, {20.5, 25}).textShift); // back in the middle

    auto aligned = d;
    aligned.kind = DimensionKind::Aligned;
    const auto turned = aligned.withGripMoved(1, {0, 40});
    CHECK(isClose(turned.value(), 40.0));
    CHECK(areClose(turned.gripPoints()[4], {-20, 20}));

    const auto corner = angular({0, 0}, {30, 0}, {0, 30}, {15, 0.1});
    const auto moved = corner.withGripMoved(3, Vec2::fromPolar(20.0, Angle::fromDegrees(20.0)));
    CHECK(areClose(moved.gripPoints()[3], Vec2::fromPolar(20.0, Angle::fromDegrees(20.0))));
    CHECK(isClose(moved.value(), 90.0));

    const auto radius = radial(DimensionKind::Radius, {0, 0}, 20.0, {10, 0});
    CHECK(isClose(radius.withGripMoved(1, {0, 30}).value(), 30.0));
    CHECK(isClose(radius.withGripMoved(2, {0, 50}).value(), 20.0));
}

TEST_CASE("Dimensions are picked by their lines and text", "[geometry][dimension]") {
    const auto d = linear({0, 0}, {40, 0}, {0, 20});
    CHECK(isClose(d.distanceToPoint({10, 20}), 0.0));
    CHECK(isClose(d.distanceToPoint(d.parts().text.position), 0.0));
    CHECK(d.distanceToPoint({20, 10}) > 5.0);
    const auto box = d.boundingBox();
    CHECK(box.max.y > 21.25);
    CHECK(isClose(box.max.x, 40.0));
}

TEST_CASE("A dimension of nothing still has a layout", "[geometry][dimension]") {
    CHECK(linear({5, 5}, {5, 5}, {5, 5}).boundingBox().isValid());
    CHECK(angular({0, 0}, {0, 0}, {0, 0}, {0, 0}).boundingBox().isValid());
    Dimension r;
    r.kind = DimensionKind::Radius;
    CHECK(r.boundingBox().isValid());
}
