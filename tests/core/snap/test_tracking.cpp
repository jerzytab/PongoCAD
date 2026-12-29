#include <pongocad/core/snap/Tracking.hpp>

#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Document.hpp>

#include <catch2/catch_test_macros.hpp>

#include <vector>

namespace {

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using namespace pongocad::core::snap;
using geo::Vec2;

bool near(const Vec2& a, const Vec2& b) {
    return geo::areClose(a, b, 1e-9);
}

} // namespace

TEST_CASE("Acquired points toggle and keep at most seven", "[snap][tracking]") {
    TrackingPoints points;
    CHECK(points.toggle({{0.0, 0.0}, {}}, 1e-6));
    CHECK_FALSE(points.toggle({{0.0, 0.0}, {}}, 1e-6)); // released again
    CHECK(points.empty());
    for (int i = 0; i < 9; ++i) {
        points.toggle({{static_cast<double>(i), 0.0}, {}}, 1e-6);
    }
    REQUIRE(points.points().size() == TrackingPoints::kMaxPoints);
    CHECK(near(points.points().front().point, {2.0, 0.0}));
}

TEST_CASE("Extension directions point out of line ends", "[snap][tracking]") {
    model::Document doc;
    doc.addEntity(geo::LineSegment{{0.0, 0.0}, {10.0, 0.0}});
    doc.addEntity(geo::Circle{{10.0, 0.0}, 3.0});
    geo::Polyline poly;
    poly.vertices = {{{10.0, 0.0}}, {{10.0, 10.0}}};
    doc.addEntity(poly);
    const auto dirs = extensionDirectionsAt(doc, {10.0, 0.0}, 1e-6);
    REQUIRE(dirs.size() == 2);
    CHECK(near(dirs[0], {1.0, 0.0}));
    CHECK(near(dirs[1], {0.0, -1.0}));
}

TEST_CASE("The cursor follows a horizontal alignment ray", "[snap][tracking]") {
    const std::vector<TrackedPoint> points{{{0.0, 0.0}, {}}};
    const auto hit = findTracking(points, {7.0, 0.3}, 0.5, {});
    REQUIRE(hit.has_value());
    CHECK(hit->kind == TrackingKind::Alignment);
    CHECK(near(hit->point, {7.0, 0.0}));
    CHECK(geo::isClose(hit->distance, 7.0));
    CHECK(geo::isClose(hit->angleDegrees, 0.0));

    CHECK_FALSE(findTracking(points, {7.0, 2.0}, 0.5, {}).has_value());
    // Too close to the point itself: no ray yet.
    CHECK_FALSE(findTracking(points, {0.1, 0.1}, 0.5, {}).has_value());
}

TEST_CASE("Polar angles add tracking rays", "[snap][tracking]") {
    const std::vector<TrackedPoint> points{{{0.0, 0.0}, {}}};
    TrackingOptions options;
    CHECK_FALSE(findTracking(points, {5.0, 5.2}, 0.5, options).has_value());
    options.polarStepDegrees = 45.0;
    const auto hit = findTracking(points, {5.0, 5.2}, 0.5, options);
    REQUIRE(hit.has_value());
    CHECK(geo::isClose(hit->angleDegrees, 45.0));
    CHECK(geo::isClose(hit->point.x, hit->point.y, 1e-9));
}

TEST_CASE("Two rays cross where the cursor is", "[snap][tracking]") {
    // Vertical from (10, 0) and horizontal from (0, 5) cross at (10, 5).
    const std::vector<TrackedPoint> points{{{10.0, 0.0}, {}}, {{0.0, 5.0}, {}}};
    const auto hit = findTracking(points, {10.2, 5.3}, 0.5, {});
    REQUIRE(hit.has_value());
    CHECK(hit->kind == TrackingKind::Crossing);
    CHECK(near(hit->point, {10.0, 5.0}));
    CHECK(hit->rays.size() == 2);
}

TEST_CASE("Extension continues a line past its end", "[snap][tracking]") {
    const Vec2 dir = Vec2{1.0, 1.0}.normalized();
    const std::vector<TrackedPoint> points{{{0.0, 0.0}, {dir}}};
    TrackingOptions options;
    options.alignment = false;
    const auto hit = findTracking(points, {6.0, 6.3}, 0.5, options);
    REQUIRE(hit.has_value());
    CHECK(hit->kind == TrackingKind::Extension);
    CHECK(geo::isClose(hit->point.x, hit->point.y, 1e-9));
    // Only forward: not back over the line.
    CHECK_FALSE(findTracking(points, {-6.0, -6.3}, 0.5, options).has_value());
    options.extension = false;
    CHECK_FALSE(findTracking(points, {6.0, 6.3}, 0.5, options).has_value());
}

TEST_CASE("Lines and arcs under the cursor can be held", "[snap][tracking][curves]") {
    model::Document doc;
    const auto walls = doc.addLayer("Sciany", {});
    doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {10, 6}), walls);
    doc.addEntity(geo::Arc{{30, 0}, 5, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(90)});

    const auto side = curveAt(doc, {4.0, 6.3}, 0.5);
    REQUIRE(side);
    CHECK(near(side->at, {4.0, 6.0}));
    CHECK(geo::isClose(std::abs(std::get<geo::LineSegment>(side->shape).direction().x), 1.0));
    const auto arc = curveAt(doc, {35.2, 0.1}, 0.5);
    REQUIRE(arc);
    CHECK(geo::isClose(std::get<geo::Circle>(arc->shape).radius, 5.0));
    CHECK_FALSE(curveAt(doc, {25.0, 0.0}, 0.5)); // on the circle, not on the arc

    std::vector<HeldCurve> held;
    holdCurve(held, *side);
    holdCurve(held, *arc);
    holdCurve(held, *side); // again: only the newest now
    REQUIRE(held.size() == 2);
    CHECK(held.back().sameAs(*side));

    auto layer = *doc.findLayer(walls);
    layer.frozen = true;
    doc.updateLayer(layer);
    CHECK_FALSE(curveAt(doc, {4.0, 6.3}, 0.5));
}

TEST_CASE("Parallel follows the direction of a held line", "[snap][tracking][curves]") {
    const std::vector<HeldCurve> held{{geo::LineSegment{{0, 10}, {10, 20}}, {5, 15}}};
    TrackingOptions options;
    options.parallelTo = held;
    CHECK_FALSE(findTracking({}, {6.0, 6.2}, 0.5, options)); // no point to start from
    options.from = Vec2{0, 0};
    auto hit = findTracking({}, {6.0, 6.2}, 0.5, options);
    REQUIRE(hit);
    CHECK(hit->kind == TrackingKind::Parallel);
    CHECK(near(hit->point, {6.1, 6.1}));
    CHECK(geo::isClose(hit->angleDegrees, 45.0));
    hit = findTracking({}, {-6.0, -6.2}, 0.5, options); // the other way too
    REQUIRE(hit);
    CHECK(geo::isClose(hit->angleDegrees, 225.0));

    // Up to the vertical of an acquired point.
    const std::vector<TrackedPoint> points{{{8.0, 0.0}, {}}};
    hit = findTracking(points, {8.2, 8.1}, 0.5, options);
    REQUIRE(hit);
    CHECK(hit->kind == TrackingKind::Crossing);
    CHECK(near(hit->point, {8.0, 8.0}));
}

TEST_CASE("Held curves cross where they would if longer", "[snap][tracking][curves]") {
    const HeldCurve level{geo::LineSegment{{0, 0}, {4, 0}}, {2, 0}};
    const HeldCurve upright{geo::LineSegment{{10, 5}, {10, 9}}, {10, 7}};
    const HeldCurve circle{geo::Circle{{0, 0}, 20}, {0, 20}};
    auto hit = findApparentIntersection(std::vector{level, upright}, {10.2, 0.1}, 0.5);
    REQUIRE(hit);
    CHECK(hit->kind == TrackingKind::Apparent);
    CHECK(near(hit->point, {10.0, 0.0}));
    REQUIRE(hit->rays.size() == 2);
    CHECK(near(hit->rays[0].origin, {4.0, 0.0}));
    CHECK(near(hit->rays[1].direction, {0.0, -1.0}));
    CHECK_FALSE(findApparentIntersection(std::vector{level, upright}, {10.2, 1.0}, 0.5));

    hit = findApparentIntersection(std::vector{level, circle}, {20.1, 0.1}, 0.5);
    REQUIRE(hit);
    CHECK(near(hit->point, {20.0, 0.0}));
    CHECK(hit->rays.size() == 1);
}
