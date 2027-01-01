#include <pongocad/core/model/CurveParameters.hpp>
#include <pongocad/core/model/Measure.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <numbers>

using Catch::Approx;
using pongocad::core::model::EntityGeometry;
using pongocad::core::model::ParametricCurve;
namespace geo = pongocad::core::geometry;

TEST_CASE("Curves are walked along by parameter and by length", "[model][curve]") {
    const auto arc = geo::Arc{{10.0, 0.0}, 5.0, geo::Angle::fromDegrees(300.0), geo::Angle::fromDegrees(60.0)};
    const geo::Polyline polyline{{{{0.0, 0.0}}, {{10.0, 0.0}, 1.0}, {{10.0, 10.0}, -0.3}, {{0.0, 10.0}}}, true};
    const auto spline = geo::Spline::throughPoints(std::vector<geo::Vec2>{{0.0, 0.0}, {10.0, 8.0}, {25.0, 3.0}, {30.0, 30.0}}, false);
    REQUIRE(spline);
    const geo::Ellipse ellipse{{1.0, 2.0}, {8.0, 3.0}, 0.3, {}, {}};
    for (const EntityGeometry& geometry : std::vector<EntityGeometry>{
             geo::LineSegment{{1.0, 1.0}, {4.0, 5.0}}, geo::Circle{{3.0, 3.0}, 7.0}, arc, polyline, ellipse, *spline}) {
        INFO(geometry.index());
        const auto curve = ParametricCurve::of(geometry);
        REQUIRE(curve);
        CHECK(curve->length() == Approx(*pongocad::core::model::curveLength(geometry)).epsilon(1e-6));
        for (const double part : {0.0, 0.13, 0.5, 0.77, 1.0}) {
            const auto param = curve->paramAtLength(curve->length() * part);
            REQUIRE(param);
            CHECK(curve->lengthTo(*param) == Approx(curve->length() * part).margin(1e-7));
            const auto point = curve->pointAt(*param);
            CHECK((curve->pointAt(curve->paramNearest(point)) - point).length() < 1e-7);
        }
        CHECK_FALSE(curve->paramAtLength(curve->length() * 1.01));
        CHECK_FALSE(curve->paramAtLength(-1.0));
    }
}

TEST_CASE("The parameters of a curve are those of AutoCAD", "[model][curve]") {
    const auto line = ParametricCurve::of(geo::LineSegment{{0.0, 0.0}, {3.0, 4.0}});
    CHECK(line->last() == Approx(5.0));
    CHECK(line->paramNearest({1.5, 2.0}) == Approx(2.5)); // right where the search divides it
    CHECK(line->paramNearest({5.5, -1.0}) == Approx(2.5));
    const auto polyline = ParametricCurve::of(geo::Polyline{{{{0.0, 0.0}}, {{10.0, 0.0}, 1.0}, {{10.0, 10.0}}}, false});
    CHECK(polyline->last() == Approx(2.0));
    CHECK(polyline->pointAt(0.25).x == Approx(2.5));
    CHECK(polyline->pointAt(1.5).x == Approx(15.0)); // the middle of a half circle to the right
    CHECK(polyline->lengthTo(1.5) == Approx(10.0 + 2.5 * std::numbers::pi));
    const auto arc = ParametricCurve::of(geo::Arc{{0.0, 0.0}, 1.0, geo::Angle::fromDegrees(270.0), geo::Angle::fromDegrees(90.0)});
    CHECK(arc->first() == Approx(1.5 * std::numbers::pi));
    CHECK(arc->last() == Approx(2.5 * std::numbers::pi));
    CHECK_FALSE(ParametricCurve::of(geo::Point{}));
}
