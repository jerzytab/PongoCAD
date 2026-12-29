// Lengths, areas and even spacing, compared with AutoCAD 2027 (AREA, DIVIDE, MEASURE).

#include <pongocad/core/geometry/Region.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Measure.hpp>
#include <pongocad/core/model/Units.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <initializer_list>
#include <vector>

namespace geo = pongocad::core::geometry;
using namespace pongocad::core::model;
using Catch::Matchers::WithinAbs;
using geo::Vec2;

namespace {

/// As many as expected, each at its place.
void checkPoints(const std::vector<CurvePoint>& found, std::initializer_list<Vec2> expected) {
    REQUIRE(found.size() == expected.size());
    auto next = found.begin();
    for (const auto& point : expected) {
        INFO("(" << next->point.x << ", " << next->point.y << ") for (" << point.x << ", " << point.y << ")");
        CHECK(geo::areClose((next++)->point, point, 2e-6));
    }
}

const geo::Circle kCircle{{0, 0}, 10};
const geo::Arc kArc{{0, 0}, 10, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(180)};
const geo::Ellipse kEllipse{.center = {0, 0}, .majorAxis = {10, 0}, .ratio = 0.5};

/// A square with one side bulging out as a half circle.
geo::Polyline bulging(bool closed) {
    return {{Vec2{0, 0}, {Vec2{10, 0}, 1.0}, Vec2{10, 10}, Vec2{0, 10}}, closed};
}

} // namespace

TEST_CASE("Areas and lengths of objects", "[model][measure]") {
    const auto check = [](const EntityGeometry& geometry, double area, double length, bool closed) {
        const auto found = measureArea(geometry);
        REQUIRE(found.has_value());
        CHECK_THAT(found->area, WithinAbs(area, 5e-5));
        CHECK_THAT(found->length, WithinAbs(length, 5e-5));
        CHECK(found->closed == closed);
    };
    check(kCircle, 314.1593, 62.8319, true);
    check(kEllipse, 157.0796, 48.4422, true);
    check(bulging(false), 139.2699, 35.7080, false); // the closing line is not counted
    check(bulging(true), 139.2699, 45.7080, true);
    check(kArc, 50.0 * geo::kPi, 10.0 * geo::kPi, false);
    const auto outer = geo::Polyline::makeRectangle({0, 0}, {10, 10});
    auto hole = geo::Polyline::makeRectangle({2, 2}, {4, 4});
    check(geo::combined(std::vector{outer}, std::vector{hole}, geo::RegionOperation::Subtract), 96.0, 48.0, true);
    CHECK_FALSE(measureArea(geo::LineSegment{{0, 0}, {5, 5}}).has_value());
    CHECK_FALSE(measureArea(geo::Point{{0, 0}}).has_value());
    CHECK_FALSE(measureArea(geo::ConstructionLine{{0, 0}, {1, 0}, false}).has_value());

    CHECK_THAT(curveLength(geo::LineSegment{{0, 0}, {3, 4}}).value(), WithinAbs(5.0, 1e-12));
    CHECK_THAT(curveLength(kEllipse).value(), WithinAbs(48.4422, 5e-5));
    CHECK_FALSE(curveLength(geo::ConstructionLine{{0, 0}, {1, 0}, true}).has_value());
    CHECK_FALSE(curveLength(geo::Text{}).has_value());
    CHECK_FALSE(curveLength(geo::LineSegment{{1, 1}, {1, 1}}).has_value());

    CHECK(formatArea({}, 2.5) == "2.5000");
    CHECK(formatArea({.length = LengthFormat::Architectural}, 288.0) == "288.0000 cal² (2.0000 stóp²)");
}

TEST_CASE("Dividing curves into equal parts", "[model][measure]") {
    checkPoints(dividedAt(geo::LineSegment{{0, 0}, {10, 0}}, 4), {{2.5, 0}, {5, 0}, {7.5, 0}});
    checkPoints(dividedAt(kCircle, 3), {{10, 0}, {-5, 8.660254}, {-5, -8.660254}});
    checkPoints(
        dividedAt(kEllipse, 5),
        {{10, 0}, {2.416035, 4.851875}, {-7.056836, 3.542636}, {-7.056836, -3.542636}, {2.416035, -4.851875}}
    );
    checkPoints(dividedAt(bulging(true), 4), {{0, 0}, {11.407698, 0.202252}, {12.701512, 9.207355}, {1.426991, 10}});
    CHECK(dividedAt(geo::Text{}, 3).empty());
}

TEST_CASE("Measuring a distance along curves", "[model][measure]") {
    const geo::LineSegment line{{0, 0}, {10, 0}};
    checkPoints(measuredAt(line, 5, {1, 0}), {{5, 0}, {10, 0}}); // the end counts
    checkPoints(measuredAt(line, 4, {9, 0}), {{6, 0}, {2, 0}});
    checkPoints(measuredAt(line, 11, {1, 0}), {});
    checkPoints(measuredAt(kCircle, 20, {9.9, -1.4}), {{-4.161468, 9.092974}, {-6.536436, -7.568025}, {9.601703, -2.794155}});
    checkPoints(measuredAt(kArc, 10, {9.9, 1.4}), {{5.403023, 8.41471}, {-4.161468, 9.092974}, {-9.899925, 1.4112}});
    checkPoints(measuredAt(kArc, 10, {-9.9, 1.4}), {{-5.403023, 8.41471}, {4.161468, 9.092974}, {9.899925, 1.4112}});
    checkPoints(
        measuredAt(kEllipse, 11, {0, 5}),
        {{1.109986, 4.969103}, {-9.161436, 2.004252}, {-3.315481, -4.717192}, {7.412816, -3.35597}}
    );
    checkPoints(
        measuredAt(bulging(true), 9, {5, 0}),
        {{9, 0}, {14.997868, 5.145998}, {8.707963, 10}, {0, 9.707963}, {0, 0.707963}}
    );
    checkPoints(
        measuredAt(bulging(true), 9, {0, 5}), {{0, 9}, {8, 10}, {14.927249, 5.849836}, {9.707963, 0}, {0.707963, 0}}
    );
    // The way the curve runs, even when counted from its other end.
    const geo::LineSegment slanted{{0, 0}, {10, 10}};
    CHECK_THAT(measuredAt(slanted, 5, {9, 9}).front().direction.angle().degrees(), WithinAbs(45.0, 1e-9));
    const auto clockwise = dividedAt(geo::Polyline{{{Vec2{0, 0}, -1.0}, Vec2{10, 0}}, false}, 2);
    checkPoints(clockwise, {{5, 5}});
    CHECK(geo::areClose(clockwise.front().direction, {1, 0}, 1e-9));
}
