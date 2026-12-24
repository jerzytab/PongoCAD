// LENGTHEN: objects with another length, or with their end elsewhere.

#include <microcad/core/geometry/Spline.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/EditGeometry.hpp>
#include <microcad/core/model/Measure.hpp>

#include <catch2/catch_test_macros.hpp>

#include <numbers>

namespace geo = microcad::core::geometry;
using namespace microcad::core::model;
using geo::Vec2;

namespace {

template <typename T>
T changed(const EntityGeometry& target, double length, const Vec2& pick) {
    const auto result = withLength(target, length, pick);
    REQUIRE(result);
    REQUIRE(std::holds_alternative<T>(*result));
    CHECK(geo::isClose(curveLength(*result).value_or(0.0), length, 1e-6));
    return std::get<T>(*result);
}

geo::Arc arcOf(double from, double to) {
    return {{0.0, 0.0}, 10.0, geo::Angle::fromDegrees(from), geo::Angle::fromDegrees(to)};
}

} // namespace

TEST_CASE("A line gets another length at the picked end", "[core][model][lengthen]") {
    const geo::LineSegment line{{0.0, 0.0}, {10.0, 0.0}};
    CHECK(geo::areClose(changed<geo::LineSegment>(line, 15.0, {9.0, 0.0}).end, {15.0, 0.0}));
    CHECK(geo::areClose(changed<geo::LineSegment>(line, 4.0, {9.0, 0.0}).end, {4.0, 0.0}));
    const auto other = changed<geo::LineSegment>(line, 15.0, {1.0, 0.0});
    CHECK(geo::areClose(other.start, {-5.0, 0.0}));
    CHECK(geo::areClose(other.end, {10.0, 0.0}));
    CHECK_FALSE(withLength(line, 0.0, {}));
    CHECK_FALSE(withLength(line, -3.0, {}));

    const auto dragged = withEndAt(line, {12.0, 7.0}, {9.0, 0.0});
    REQUIRE(dragged);
    CHECK(geo::areClose(std::get<geo::LineSegment>(*dragged).end, {12.0, 0.0}));
    CHECK_FALSE(withEndAt(line, {-2.0, 0.0}, {9.0, 0.0})); // behind the other end
}

TEST_CASE("An arc gets another length along its circle", "[core][model][lengthen]") {
    const double quarter = 5.0 * std::numbers::pi;
    const auto grown = changed<geo::Arc>(arcOf(0.0, 90.0), 2.0 * quarter, {0.0, 10.0});
    CHECK(geo::areClose(grown.startPoint(), {10.0, 0.0}, 1e-9));
    CHECK(geo::areClose(grown.endPoint(), {-10.0, 0.0}, 1e-9));
    const auto back = changed<geo::Arc>(arcOf(0.0, 90.0), 3.0 * quarter, {10.0, 0.0});
    CHECK(geo::areClose(back.startPoint(), {-10.0, 0.0}, 1e-9));
    CHECK(geo::areClose(back.endPoint(), {0.0, 10.0}, 1e-9));
    changed<geo::Arc>(arcOf(0.0, 270.0), quarter, {0.0, -10.0});
    CHECK_FALSE(withLength(arcOf(0.0, 90.0), 4.0 * quarter, {0.0, 10.0})); // the whole circle

    const auto dragged = withEndAt(arcOf(0.0, 90.0), {0.0, -3.0}, {0.0, 10.0});
    REQUIRE(dragged);
    CHECK(geo::isClose(std::get<geo::Arc>(*dragged).sweepAngle().degrees(), 270.0, 1e-9));
}

TEST_CASE("A polyline is lengthened by its last segment and shortened by any", "[core][model][lengthen]") {
    geo::Polyline line;
    line.vertices = {{{0.0, 0.0}}, {{10.0, 0.0}}, {{10.0, 5.0}}};
    CHECK(geo::areClose(changed<geo::Polyline>(line, 18.0, {10.0, 4.0}).vertices.back().position, {10.0, 8.0}));
    const auto shorter = changed<geo::Polyline>(line, 7.0, {10.0, 4.0});
    REQUIRE(shorter.vertices.size() == 2);
    CHECK(geo::areClose(shorter.vertices.back().position, {7.0, 0.0}));
    CHECK(geo::areClose(changed<geo::Polyline>(line, 16.0, {1.0, 0.0}).vertices.front().position, {-1.0, 0.0}));
    // Exactly to a corner.
    CHECK(changed<geo::Polyline>(line, 10.0, {10.0, 4.0}).vertices.size() == 2);

    const auto dragged = withEndAt(line, {4.0, 1.0}, {10.0, 4.0});
    REQUIRE(dragged);
    CHECK(geo::areClose(std::get<geo::Polyline>(*dragged).vertices.back().position, {4.0, 0.0}));

    line.closed = true;
    CHECK_FALSE(withLength(line, 7.0, {}));
}

TEST_CASE("Curves get another length", "[core][model][lengthen]") {
    geo::Ellipse ellipse;
    ellipse.center = {5.0, 5.0};
    ellipse.majorAxis = {10.0, 0.0};
    ellipse.ratio = 0.5;
    ellipse.startParam = geo::Angle::fromDegrees(0.0);
    ellipse.endParam = geo::Angle::fromDegrees(90.0);
    const auto longer = changed<geo::Ellipse>(ellipse, 20.0, {5.0, 10.0});
    CHECK(geo::areClose(longer.startPoint(), ellipse.startPoint(), 1e-9));
    const auto shorter = changed<geo::Ellipse>(ellipse, 3.0, {15.0, 5.0});
    CHECK(geo::areClose(shorter.endPoint(), ellipse.endPoint(), 1e-9));
    CHECK_FALSE(withLength(ellipse, 500.0, {5.0, 10.0}));

    const auto spline = geo::Spline::throughPoints(std::vector<Vec2>{{0.0, 0.0}, {5.0, 4.0}, {10.0, 0.0}, {15.0, 4.0}}, false);
    REQUIRE(spline);
    const double length = curveLength(*spline).value_or(0.0);
    for (const double wanted : {0.5 * length, length, 1.5 * length}) {
        const auto result = withLength(*spline, wanted, {15.0, 4.0});
        REQUIRE(result);
        CHECK(geo::isClose(curveLength(*result).value_or(0.0), wanted, 1e-2));
        CHECK(geo::areClose(std::get<geo::Spline>(*result).startPoint(), {0.0, 0.0}, 1e-6));
    }
    const auto fromStart = withLength(*spline, 0.5 * length, {0.0, 0.0});
    REQUIRE(fromStart);
    CHECK(geo::areClose(std::get<geo::Spline>(*fromStart).endPoint(), {15.0, 4.0}, 1e-6));
}

TEST_CASE("Objects without ends keep their length", "[core][model][lengthen]") {
    CHECK_FALSE(withLength(geo::Circle{{0.0, 0.0}, 5.0}, 3.0, {}));
    CHECK_FALSE(withLength(geo::Point{}, 3.0, {}));
    CHECK_FALSE(withEndAt(geo::ConstructionLine{{0.0, 0.0}, {1.0, 0.0}, true}, {3.0, 0.0}, {}));
}
