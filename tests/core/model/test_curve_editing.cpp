// Splines and ellipses in the editing commands.

#include <microcad/core/geometry/Spline.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/EditGeometry.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <variant>
#include <vector>

using namespace microcad::core::geometry;
using namespace microcad::core::model;

namespace {

const Spline kWave = *Spline::throughPoints(std::vector<Vec2>{{0, 0}, {10, 8}, {20, -8}, {30, 0}}, false);
const Ellipse kHalf{{0, 0}, {20, 0}, 0.5, Angle{}, Angle::fromDegrees(180.0)};
const Ellipse kWhole{{0, 0}, {20, 0}, 0.5, Angle{}, Angle{}};

const Spline& spline(const EntityGeometry& g) {
    REQUIRE(std::holds_alternative<Spline>(g));
    return std::get<Spline>(g);
}

const Ellipse& ellipse(const EntityGeometry& g) {
    REQUIRE(std::holds_alternative<Ellipse>(g));
    return std::get<Ellipse>(g);
}

std::vector<Vec2> along(const Spline& s, int steps = 100) {
    std::vector<Vec2> out;
    for (int i = 0; i <= steps; ++i) {
        out.push_back(s.pointAt(std::lerp(s.startParam(), s.endParam(), static_cast<double>(i) / steps)));
    }
    return out;
}

/// The least and the greatest distance of `points` from the curve.
std::pair<double, double> distances(const Spline& points, const Spline& from) {
    double least = 1e300;
    double most = 0.0;
    for (const auto& p : along(points)) {
        const double d = from.distanceToPoint(p);
        least = std::min(least, d);
        most = std::max(most, d);
    }
    return {least, most};
}

} // namespace

TEST_CASE("Curves of any kind chain into one spline of the same shape", "[geometry][spline]") {
    const auto arc = Spline::fromEllipse(kHalf);
    REQUIRE(arc.isValid());
    for (const auto& p : along(arc)) {
        CHECK(std::abs(p.x * p.x / 400.0 + p.y * p.y / 100.0 - 1.0) < 1e-12);
    }
    CHECK(Spline::fromEllipse(kWhole).closed);
    CHECK(areClose(arc.reversed().startPoint(), {-20, 0}, 1e-12));

    const auto chain = Spline::chained(std::vector{Spline::fromLine({30, 0}, {20, 0}), arc,
                                                   *Spline::fromControls(std::vector<Vec2>{{-20, 0}, {-25, 5}, {-30, 0}, {-35, 9}}, false)});
    REQUIRE(chain);
    REQUIRE(chain->isValid());
    CHECK(chain->degree == 3);
    CHECK(isClose(chain->length(), 10.0 + arc.length() + Spline::fromControls(std::vector<Vec2>{{-20, 0}, {-25, 5}, {-30, 0}, {-35, 9}}, false)->length(), 1e-6));
    CHECK(chain->distanceToPoint(arc.pointAt(1.0)) < 1e-9);
    CHECK(chain->distanceToPoint({25, 0}) < 1e-9);
}

TEST_CASE("Ellipses are trimmed and broken", "[model][edit][ellipse]") {
    const std::vector<EntityGeometry> across{LineSegment{{0, -20}, {0, 20}}};
    const auto right = trimGeometry(kWhole, across, {-20, 0});
    REQUIRE(right);
    REQUIRE(right->size() == 1);
    CHECK(isClose(ellipse(right->front()).sweepRadians(), kPi, 1e-9));
    CHECK(ellipse(right->front()).containsParam(Angle{}));

    const auto quarter = trimGeometry(kHalf, across, {19, 2});
    REQUIRE(quarter);
    REQUIRE(quarter->size() == 1);
    CHECK(areClose(ellipse(quarter->front()).startPoint(), {0, 10}, 1e-9));
    CHECK_FALSE(trimGeometry(kHalf, {}, {19, 2}));

    const auto broken = breakGeometry(kWhole, {20, 0}, {0, 10});
    REQUIRE(broken);
    CHECK(isClose(ellipse(broken->front()).sweepRadians(), 1.5 * kPi, 1e-9));
    const auto split = breakGeometry(kHalf, {0, 10}, {0, 10});
    REQUIRE(split);
    CHECK(split->size() == 2);
    CHECK_FALSE(breakGeometry(kWhole, {0, 10}, {0, 10}));

    // Ends of an arc beyond its seam.
    const Ellipse low{{0, 0}, {20, 0}, 0.5, Angle::fromDegrees(270.0), Angle::fromDegrees(90.0)};
    const auto pieces = trimGeometry(low, std::vector<EntityGeometry>{LineSegment{{0, 0}, {30, 0}}}, {5, 9});
    REQUIRE(pieces);
    CHECK(areClose(ellipse(pieces->front()).endPoint(), {20, 0}, 1e-9));
}

TEST_CASE("Splines and elliptical arcs are extended", "[model][edit][extend]") {
    const std::vector<EntityGeometry> wall{LineSegment{{40, -50}, {40, 50}}, LineSegment{{-5, -50}, {-5, 50}}};
    for (const double x : {40.0, -5.0}) {
        const auto longer = extendGeometry(kWave, wall, {x, 0});
        REQUIRE(longer);
        const auto& s = spline(*longer);
        REQUIRE(s.isValid());
        CHECK(isClose((x > 0.0 ? s.endPoint() : s.startPoint()).x, x, 1e-9));
        CHECK(distances(kWave, s).second < 1e-9); // the rest stays as it was
    }
    CHECK_FALSE(extendGeometry(kWave, std::vector<EntityGeometry>{Circle{{15, 60}, 2}}, {30, 0}));

    const std::vector<EntityGeometry> below{LineSegment{{0, 0}, {0, -30}}};
    const auto more = extendGeometry(kHalf, below, {-20, 0});
    REQUIRE(more);
    CHECK(areClose(ellipse(*more).endPoint(), {0, -10}, 1e-9));
    CHECK(areClose(ellipse(*more).startPoint(), {20, 0}, 1e-9));
    const auto other = extendGeometry(kHalf, below, {20, 0});
    REQUIRE(other);
    CHECK(areClose(ellipse(*other).startPoint(), {0, -10}, 1e-9));
    CHECK_FALSE(extendGeometry(kWhole, below, {20, 0}));
}

TEST_CASE("Curves are offset at the same distance everywhere", "[model][edit][offset]") {
    for (const double side : {30.0, -30.0}) {
        const auto wave = offsetObject(kWave, 1.0, {15, side});
        REQUIRE(wave.size() == 1);
        REQUIRE(spline(wave[0]).isValid());
        const auto [least, most] = distances(spline(wave[0]), kWave);
        CHECK(least > 1.0 - 1e-4);
        CHECK(most < 1.0 + 1e-4);
        CHECK(isClose(spline(wave[0]).startPoint().distanceTo({0, 0}), 1.0, 1e-6));
    }

    const auto curve = Spline::fromEllipse(kWhole);
    const auto outer = offsetObject(kWhole, 3.0, {30, 0});
    REQUIRE(outer.size() == 1);
    CHECK(spline(outer[0]).closed);
    CHECK(distances(spline(outer[0]), curve).first > 3.0 - 1e-4);
    CHECK(isClose(spline(outer[0]).distanceToPoint({23, 0}), 0.0, 1e-4));
    CHECK(spline(outer[0]).controls.size() < 200);

    // Deeper than the bend at the ends (5): two points are left there.
    const auto inner = offsetObject(kWhole, 8.0, {0, 0});
    REQUIRE(inner.size() == 1);
    CHECK(spline(inner[0]).closed);
    const auto [least, most] = distances(spline(inner[0]), curve);
    CHECK(least > 8.0 - 1e-3);
    CHECK(most < 8.0 + 1e-3);
    CHECK(offsetObject(kWhole, 11.0, {0, 0}).empty());
}

TEST_CASE("Offsets go round corners and fall apart in a waist", "[model][edit][offset]") {
    const auto corner = *Spline::chained(std::vector{Spline::fromLine({0, 0}, {10, 0}), Spline::fromLine({10, 0}, {10, 10})});
    const auto outside = offsetObject(corner, 2.0, {15, -5});
    REQUIRE(outside.size() == 1);
    CHECK(isClose(spline(outside[0]).length(), 20.0 + kPi, 1e-3));
    const auto inside = offsetObject(corner, 2.0, {5, 5});
    REQUIRE(inside.size() == 1);
    CHECK(isClose(spline(inside[0]).length(), 16.0, 1e-3));
    CHECK(spline(inside[0]).distanceToPoint({8, 2}) < 1e-4);

    const auto dumbbell = *Spline::throughPoints(
        std::vector<Vec2>{{-20, -10}, {-10, -6}, {0, -2}, {10, -6}, {20, -10}, {30, 0}, {20, 10}, {10, 6}, {0, 2}, {-10, 6}, {-20, 10}, {-30, 0}},
        true
    );
    const auto halves = offsetObject(dumbbell, 4.0, {0, 0});
    REQUIRE(halves.size() == 2);
    for (const auto& half : halves) {
        CHECK(spline(half).closed);
        CHECK(distances(spline(half), dumbbell).first > 4.0 - 1e-3);
    }
}

TEST_CASE("FILLET works on splines and ellipses", "[model][edit][fillet]") {
    const LineSegment wall{{15, -30}, {15, 30}};
    const auto check = [](const CurveCornerEdit& edit, double radius) {
        REQUIRE(edit.bridge);
        const auto& arc = std::get<Arc>(*edit.bridge);
        CHECK(isClose(arc.radius, radius, 1e-9));
        for (const auto* side : {&edit.first, &edit.second}) {
            if (const auto* s = std::get_if<Spline>(side)) {
                const double d = s->distanceToPoint(arc.center);
                CHECK(isClose(d, radius, 1e-6)); // touches it
                CHECK(std::min({s->startPoint().distanceTo(arc.startPoint()), s->startPoint().distanceTo(arc.endPoint()),
                                s->endPoint().distanceTo(arc.startPoint()), s->endPoint().distanceTo(arc.endPoint())}) < 1e-6);
            } else if (const auto* e = std::get_if<Ellipse>(side)) {
                CHECK(isClose(e->distanceToPoint(arc.center), radius, 1e-6));
            } else {
                CHECK(isClose(std::get<LineSegment>(*side).distanceToPoint(arc.center), radius, 1e-6));
            }
        }
    };
    const auto withLine = filletCurves(kWave, {5, 6}, wall, {15, 25}, 2.0);
    REQUIRE(withLine);
    check(*withLine, 2.0);
    CHECK(spline(withLine->first).distanceToPoint({0, 0}) < 1e-9);
    CHECK(spline(withLine->first).distanceToPoint({30, 0}) > 10.0);
    CHECK(isClose(std::get<LineSegment>(withLine->second).end.y, 30.0));

    const auto sharp = filletCurves(wall, {15, 25}, kWave, {25, -5}, 0.0);
    REQUIRE(sharp);
    CHECK_FALSE(sharp->bridge);
    CHECK(isClose(spline(sharp->second).startPoint().x, 15.0, 1e-7));

    const auto round = filletCurves(kWhole, {20, 0}, LineSegment{{15, 0}, {40, 0}}, {38, 0}, 1.5);
    REQUIRE(round);
    check(*round, 1.5);
    CHECK(ellipse(round->first).isFull()); // left whole

    // An elliptical arc is lengthened to meet the line.
    const auto longer = filletCurves(kHalf, {19, 3}, LineSegment{{0, -4}, {40, -4}}, {38, -4}, 1.0);
    REQUIRE(longer);
    check(*longer, 1.0);
    CHECK(ellipse(longer->first).sweepRadians() > kPi);

    const auto bump = *Spline::throughPoints(std::vector<Vec2>{{0, -10}, {5, 0}, {15, 12}}, false);
    const auto both = filletCurves(kWave, {28, -3}, bump, {14, 11}, 1.0);
    REQUIRE(both);
    check(*both, 1.0);
    CHECK_FALSE(filletCurves(kWave, {5, 6}, LineSegment{{0, 100}, {30, 100}}, {15, 100}, 1.0));
}

TEST_CASE("JOIN takes splines and ellipses", "[model][edit][join]") {
    const auto halves = *breakGeometry(kWave, {15, 0}, {15, 0});
    std::vector<EntityGeometry> pieces{halves[1], halves[0], LineSegment{{-10, 0}, {0, 0}}};
    const auto whole = joinGeometries(pieces);
    REQUIRE(whole.size() == 1);
    CHECK(whole[0].sources.size() == 3);
    CHECK(isClose(spline(whole[0].geometry).length(), kWave.length() + 10.0, 1e-6));
    CHECK(distances(kWave, spline(whole[0].geometry)).second < 1e-7);

    const auto parts = *breakGeometry(kHalf, {0, 10}, {0, 10});
    const auto arc = joinGeometries(parts);
    REQUIRE(arc.size() == 1);
    CHECK(isClose(ellipse(arc[0].geometry).sweepRadians(), kPi, 1e-9));

    // Closed by a line: a spline that ends where it starts.
    const auto closed = joinGeometries(std::vector<EntityGeometry>{kHalf, LineSegment{{20, 0}, {-20, 0}}});
    REQUIRE(closed.size() == 1);
    CHECK(spline(closed[0].geometry).closed);
    CHECK(joinGeometries(std::vector<EntityGeometry>{kWhole, LineSegment{{20, 0}, {40, 0}}}).empty());
}
