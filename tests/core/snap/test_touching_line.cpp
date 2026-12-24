#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/snap/TouchingLine.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cmath>

namespace geo = microcad::core::geometry;
namespace snap = microcad::core::snap;
using geo::Vec2;
using enum snap::Touch::Kind;

namespace {

snap::Touch touch(snap::Touch::Kind kind, const auto& shape, const Vec2& at) {
    return {kind, {.shape = shape, .at = at}};
}

bool isTangent(const geo::Circle& circle, const Vec2& at, const geo::LineSegment& line) {
    return geo::isClose(at.distanceTo(circle.center), circle.radius, 1e-9)
        && std::abs((at - circle.center).dot(line.direction())) < 1e-9;
}

} // namespace

TEST_CASE("A line begins tangent to a circle", "[core][snap][touch]") {
    const geo::Circle circle{{0.0, 0.0}, 3.0};
    const auto upper = snap::touchingLine(touch(Tangent, circle, {0.0, 3.0}), Vec2{5.0, 0.0});
    REQUIRE(upper);
    CHECK(geo::areClose(upper->start, {1.8, 2.4}, 1e-9));
    CHECK(geo::areClose(upper->end, {5.0, 0.0}));
    const auto lower = snap::touchingLine(touch(Tangent, circle, {0.0, -3.0}), Vec2{5.0, 0.0});
    REQUIRE(lower);
    CHECK(geo::areClose(lower->start, {1.8, -2.4}, 1e-9));
    CHECK_FALSE(snap::touchingLine(touch(Tangent, circle, {0.0, 3.0}), Vec2{1.0, 0.0})); // from inside
}

TEST_CASE("Two circles have four common tangents", "[core][snap][touch]") {
    const geo::Circle a{{0.0, 0.0}, 3.0};
    const geo::Circle b{{20.0, 4.0}, 5.0};
    for (const double startSide : {1.0, -1.0}) {
        for (const double endSide : {1.0, -1.0}) {
            const auto line = snap::touchingLine(
                touch(Tangent, a, {0.0, 3.0 * startSide}), touch(Tangent, b, {20.0, 4.0 + 5.0 * endSide})
            );
            REQUIRE(line);
            CHECK(isTangent(a, line->start, *line));
            CHECK(isTangent(b, line->end, *line));
            CHECK(line->start.y * startSide > 0.0);
            CHECK((line->end.y - 4.0) * endSide > 0.0);
        }
    }
    // One inside the other has none.
    CHECK_FALSE(snap::touchingLine(touch(Tangent, geo::Circle{{0.0, 0.0}, 9.0}, {9.0, 0.0}), touch(Tangent, a, {3.0, 0.0})));
}

TEST_CASE("Lines begin and end perpendicular", "[core][snap][touch]") {
    const geo::LineSegment level{{0.0, 0.0}, {10.0, 0.0}};
    const geo::Circle circle{{4.0, 8.0}, 2.0};
    const auto plain = snap::touchingLine(touch(Perpendicular, level, {1.0, 0.0}), Vec2{12.0, 5.0});
    REQUIRE(plain);
    CHECK(geo::areClose(plain->start, {12.0, 0.0})); // beyond the end

    const auto toCentre = snap::touchingLine(touch(Perpendicular, level, {1.0, 0.0}), touch(Perpendicular, circle, {4.0, 6.0}));
    REQUIRE(toCentre);
    CHECK(geo::areClose(toCentre->start, {4.0, 0.0}));
    CHECK(geo::areClose(toCentre->end, {4.0, 6.0}));

    const auto beside = snap::touchingLine(touch(Tangent, circle, {6.0, 8.0}), touch(Perpendicular, level, {5.0, 0.0}));
    REQUIRE(beside);
    CHECK(geo::areClose(beside->start, {6.0, 8.0}));
    CHECK(geo::areClose(beside->end, {6.0, 0.0}));

    const geo::Circle other{{14.0, 8.0}, 1.0};
    const auto centres = snap::touchingLine(touch(Perpendicular, circle, {6.0, 8.0}), touch(Perpendicular, other, {13.0, 8.0}));
    REQUIRE(centres);
    CHECK(geo::areClose(centres->start, {6.0, 8.0}));
    CHECK(geo::areClose(centres->end, {13.0, 8.0}));

    const auto mixed = snap::touchingLine(touch(Perpendicular, circle, {6.0, 8.0}), touch(Tangent, other, {14.0, 9.0}));
    REQUIRE(mixed);
    CHECK(isTangent(other, mixed->end, *mixed));
    CHECK(std::abs((circle.center - mixed->start).cross(mixed->direction())) < 1e-9);
    CHECK_FALSE(snap::touchingLine(touch(Perpendicular, level, {}), touch(Perpendicular, level, {})));
}

TEST_CASE("The curve to touch is found on the drawn part of an arc", "[core][snap][touch]") {
    microcad::core::model::Document document;
    const auto layer = document.activeLayerId();
    document.addEntity(geo::Arc{{0.0, 0.0}, 3.0, geo::Angle::fromDegrees(0.0), geo::Angle::fromDegrees(90.0)}, layer);
    document.addEntity(geo::LineSegment{{10.0, 0.0}, {10.0, 5.0}}, layer);
    const auto arc = snap::touchAt(document, {2.2, 2.2}, 0.5, Tangent);
    REQUIRE(arc);
    CHECK(snap::touchingLine(*arc, Vec2{5.0, 0.0}));
    CHECK_FALSE(snap::touchingLine(*arc, Vec2{-5.0, -5.0})); // both beside the arc
    CHECK_FALSE(snap::touchAt(document, {10.0, 2.0}, 0.5, Tangent));
    CHECK(snap::touchAt(document, {10.0, 2.0}, 0.5, Perpendicular));
    CHECK_FALSE(snap::touchAt(document, {6.0, 2.0}, 0.5, Perpendicular));
}
