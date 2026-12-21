#include <opencad2d/core/geometry/Spline.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using namespace opencad2d::core::geometry;

namespace {

const std::vector<Vec2> kPoints{{0, 0}, {10, 8}, {22, 3}, {30, 12}, {45, 0}};

/// A quarter of the circle of radius 10, exactly.
Spline quarterCircle() {
    Spline s;
    s.degree = 2;
    s.controls = {{10, 0}, {10, 10}, {0, 10}};
    s.knots = {0, 0, 0, 1, 1, 1};
    s.weights = {1.0, std::sqrt(0.5), 1.0};
    return s;
}

bool sameCurve(const Spline& whole, double from, double to, const Spline& part) {
    for (int i = 0; i <= 20; ++i) {
        const double t = i / 20.0;
        const Vec2 a = whole.pointAt(from + (to - from) * t);
        const Vec2 b = part.pointAt(part.startParam() + (part.endParam() - part.startParam()) * t);
        if (!areClose(a, b, 1e-9)) {
            return false;
        }
    }
    return true;
}

} // namespace

TEST_CASE("Spline runs through its fit points without corners", "[core][geometry][spline]") {
    const auto s = Spline::throughPoints(kPoints, false);
    REQUIRE(s);
    CHECK(s->isValid());
    CHECK(areClose(s->startPoint(), kPoints.front()));
    CHECK(areClose(s->endPoint(), kPoints.back()));
    for (const auto& p : kPoints) {
        CHECK(s->distanceToPoint(p) < 1e-9);
    }
    // Tangent and curvature agree on both sides of an inner point.
    const double knot = s->knots[4];
    const double h = 1e-5;
    const auto second = [&](double u) { return (s->tangentAt(u + h) - s->tangentAt(u - h)) / (2.0 * h); };
    CHECK(areClose(s->tangentAt(knot - 1e-9), s->tangentAt(knot + 1e-9), 1e-6));
    CHECK(areClose(second(knot - 2 * h), second(knot + 2 * h), 1e-3));
    CHECK(second(s->startParam() + 2 * h).length() < 1e-3); // free end

    // Two points give a straight line, repeated ones count once.
    const auto line = Spline::throughPoints(std::vector<Vec2>{{0, 0}, {0, 0}, {3, 4}}, false);
    REQUIRE(line);
    CHECK(isClose(line->length(), 5.0));
    CHECK_FALSE(Spline::throughPoints(std::vector<Vec2>{{1, 1}, {1, 1}}, false));
    CHECK_FALSE(Spline::throughPoints(std::vector<Vec2>{{0, 0}, {5, 0}}, true));
}

TEST_CASE("Closed splines have no seam", "[core][geometry][spline]") {
    std::vector<Vec2> around;
    for (int i = 0; i < 12; ++i) {
        around.push_back(Vec2::fromPolar(10.0, Angle::fromDegrees(i * 30.0)));
    }
    const auto s = Spline::throughPoints(around, true);
    REQUIRE(s);
    CHECK(areClose(s->startPoint(), s->endPoint()));
    CHECK(areClose(s->tangentAt(s->startParam()), s->tangentAt(s->endParam()), 1e-9));
    CHECK(isClose(s->length(), 20.0 * kPi, 0.01));
    double polygon = 0.0;
    const auto flat = s->flattened(1e-6);
    for (std::size_t i = 0; i + 1 < flat.size(); ++i) {
        polygon += 0.5 * flat[i].cross(flat[i + 1]);
    }
    CHECK(isClose(s->area(), polygon, 1e-3));
    CHECK(isClose(s->area(), 100.0 * kPi, 0.2)); // the curve only nears a circle
    // Close to the seam, on either side of it.
    for (const double degrees : {-1.0, 1.0}) {
        const auto out = Vec2::fromPolar(12.0, Angle::fromDegrees(degrees));
        CHECK(isClose(s->distanceToPoint(out), 2.0, 1e-3));
    }

    const auto pulled = Spline::fromControls(around, true);
    REQUIRE(pulled);
    CHECK(pulled->isValid());
    CHECK(areClose(pulled->startPoint(), pulled->endPoint()));
    CHECK(areClose(pulled->tangentAt(pulled->startParam()), pulled->tangentAt(pulled->endParam())));
    CHECK(pulled->gripPoints().size() == around.size());
}

TEST_CASE("Spline by control points", "[core][geometry][spline]") {
    const auto s = Spline::fromControls(kPoints, false);
    REQUIRE(s);
    CHECK(s->degree == 3);
    CHECK(areClose(s->startPoint(), kPoints.front()));
    CHECK(areClose(s->endPoint(), kPoints.back()));
    CHECK(s->distanceToPoint(kPoints[1]) > 0.5);
    CHECK(Spline::fromControls(std::span{kPoints}.first(3), false)->degree == 2);
    CHECK(Spline::fromControls(std::span{kPoints}.first(2), false)->degree == 1);
}

TEST_CASE("Weighted splines draw exact circles", "[core][geometry][spline]") {
    const auto arc = quarterCircle();
    REQUIRE(arc.isValid());
    for (int i = 0; i <= 10; ++i) {
        CHECK(isClose(arc.pointAt(i / 10.0).length(), 10.0));
        CHECK(std::abs(arc.pointAt(i / 10.0).dot(arc.tangentAt(i / 10.0))) < 1e-9);
    }
    CHECK(isClose(arc.length(), 5.0 * kPi, 1e-8));
    CHECK(isClose(arc.area(), 25.0 * kPi - 50.0, 1e-8));
    CHECK(areClose(arc.closestPoint({30, 30}), Vec2{10, 10} * std::sqrt(0.5)));

    // A chain of arcs keeps to it.
    const auto chain = arc.toArcs(std::array{0.123});
    for (const auto& v : chain.vertices) {
        CHECK(isClose(v.position.length(), 10.0));
    }
    CHECK(isClose(chain.closestPoint({7, 7}).length(), 10.0, 1e-6));
    CHECK(chain.distanceToPoint(arc.pointAt(0.123)) < 1e-12);

    auto broken = arc;
    broken.knots.pop_back();
    CHECK_FALSE(broken.isValid());
    broken = arc;
    broken.weights[1] = 0.0;
    CHECK_FALSE(broken.isValid());
    broken = arc;
    broken.knots[3] = -1.0;
    CHECK_FALSE(broken.isValid());
}

TEST_CASE("Spline extents reach its turning points", "[core][geometry][spline]") {
    const auto s = *Spline::throughPoints(std::vector<Vec2>{{0, 0}, {10, 10}, {20, 0}}, false);
    const auto box = s.boundingBox();
    CHECK(isClose(box.max.y, 10.0, 1e-9));
    CHECK(isClose(box.min.y, 0.0));
    const auto wave = *Spline::throughPoints(kPoints, false);
    const auto extents = wave.boundingBox().inflated(1e-9);
    double highest = -1.0;
    for (const auto& p : wave.flattened(1e-5)) {
        CHECK(extents.contains(p));
        highest = std::max(highest, p.y);
    }
    CHECK(isClose(extents.max.y, highest, 1e-4));
}

TEST_CASE("Flattened splines stay within the tolerance", "[core][geometry][spline]") {
    const auto s = *Spline::throughPoints(kPoints, false);
    for (const double tolerance : {0.5, 0.01}) {
        const auto points = s.flattened(tolerance);
        double worst = 0.0;
        for (int i = 0; i <= 500; ++i) {
            const Vec2 p = s.pointAt(s.startParam() + (s.endParam() - s.startParam()) * i / 500.0);
            double nearest = 1e9;
            for (std::size_t k = 0; k + 1 < points.size(); ++k) {
                nearest = std::min(nearest, LineSegment{points[k], points[k + 1]}.distanceToPoint(p));
            }
            worst = std::max(worst, nearest);
        }
        CHECK(worst < 1.2 * tolerance);
    }
    CHECK(s.flattened(0.5).size() < s.flattened(0.01).size());
}

TEST_CASE("A part of a spline is the same curve", "[core][geometry][spline]") {
    const auto open = *Spline::throughPoints(kPoints, false);
    const double end = open.endParam();
    for (const auto& [from, to] : {std::pair{0.0, 7.0}, std::pair{5.0, 40.0}, std::pair{open.knots[4], end}}) {
        const auto part = open.part(from, to);
        REQUIRE(part);
        CHECK(part->isValid());
        CHECK(sameCurve(open, from, to, *part));
    }
    CHECK_FALSE(open.part(3.0, 3.0));

    const auto arc = quarterCircle().part(0.2, 0.7);
    REQUIRE(arc);
    CHECK(arc->isValid());
    CHECK(sameCurve(quarterCircle(), 0.2, 0.7, *arc));

    // Closed ones, with even and with clamped knots, also through the seam.
    for (const auto& s : {*Spline::fromControls(kPoints, true), *Spline::throughPoints(kPoints, true)}) {
        const double a = s.startParam();
        const double b = s.endParam();
        const double low = a + 0.3 * (b - a);
        const double high = a + 0.8 * (b - a);
        const auto inner = s.part(low, high);
        const auto outer = s.part(high, low);
        REQUIRE(inner);
        REQUIRE(outer);
        CHECK(inner->isValid());
        CHECK(outer->isValid());
        CHECK_FALSE(inner->closed);
        CHECK(sameCurve(s, low, high, *inner));
        CHECK(areClose(outer->startPoint(), s.pointAt(high), 1e-9));
        CHECK(areClose(outer->endPoint(), s.pointAt(low), 1e-9));
        CHECK(isClose(inner->length() + outer->length(), s.length(), 1e-6));
        CHECK(outer->distanceToPoint(s.startPoint()) < 1e-9);
    }
}

TEST_CASE("Spline intersections", "[core][geometry][spline]") {
    const auto wave = *Spline::throughPoints(std::vector<Vec2>{{0, 0}, {10, 10}, {20, -10}, {30, 0}}, false);
    const auto onBoth = [&](const std::vector<Vec2>& hits, std::size_t count) {
        CHECK(hits.size() == count);
        for (const auto& p : hits) {
            CHECK(wave.distanceToPoint(p) < 1e-7);
        }
    };
    const LineSegment axis{{-5, 0}, {35, 0}};
    onBoth(intersectSegmentSpline(axis, wave), 3); // both ends and the middle
    onBoth(intersectSegmentSpline({{5, 0}, {25, 0}}, wave), 1);
    onBoth(intersectLineSpline({14, 0}, {15, 0}, wave), 3);
    onBoth(intersectSegmentSpline({{0, 50}, {30, 50}}, wave), 0);
    onBoth(intersectCircleSpline({{15, 0}, 5}, wave), 2);
    onBoth(intersectArcSpline({{15, 0}, 5, Angle::fromDegrees(90), Angle::fromDegrees(270)}, wave), 1);
    onBoth(intersectEllipseSpline({{15, 0}, {10, 0}, 0.5, {}, {}}, wave), 2);

    const auto steep = *Spline::throughPoints(std::vector<Vec2>{{0, 5}, {15, 0.5}, {30, 5}}, false);
    const auto hits = intersectSplineSpline(wave, steep);
    onBoth(hits, 2);
    for (const auto& p : hits) {
        CHECK(steep.distanceToPoint(p) < 1e-7);
    }
    // One that ends on the other.
    const auto branch = *Spline::throughPoints(std::vector<Vec2>{wave.pointAt(9.0), {5, 20}, {0, 30}}, false);
    CHECK(intersectSplineSpline(branch, wave).size() == 1);
}

TEST_CASE("Spline tangents and normals from a point", "[core][geometry][spline]") {
    const auto arc = quarterCircle();
    const auto normals = arc.perpendicularPointsFrom({20, 20});
    REQUIRE(normals.size() == 1);
    CHECK(areClose(normals[0], Vec2{10, 10} * std::sqrt(0.5), 1e-7));
    const auto tangents = arc.tangentPointsFrom({20, 0});
    REQUIRE(tangents.size() == 1);
    CHECK(areClose(tangents[0], Vec2::fromPolar(10.0, Angle::fromDegrees(60.0)), 1e-7));
}

TEST_CASE("Spline grips are the points that shape it", "[core][geometry][spline]") {
    const auto fit = *Spline::throughPoints(kPoints, false);
    CHECK(fit.gripPoints().size() == 5);
    const auto moved = fit.withGripMoved(1, {10, 20});
    CHECK(moved.distanceToPoint({10, 20}) < 1e-9);
    CHECK(moved.distanceToPoint(kPoints[2]) < 1e-9);
    CHECK(fit.withGripMoved(1, kPoints[0]).fitPoints.size() == 5);

    const auto closed = Spline::fromControls(kPoints, true)->withGripMoved(0, {-9, -9});
    CHECK(areClose(closed.gripPoints()[0], {-9, -9}));
    CHECK(closed.gripPoints().size() == 5);
    CHECK(areClose(closed.startPoint(), closed.endPoint()));
}
