#include <opencad2d/core/snap/Tracking.hpp>

#include <opencad2d/core/geometry/Primitives.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/core/model/Document.hpp>

#include <catch2/catch_test_macros.hpp>

#include <vector>

namespace {

namespace geo = opencad2d::core::geometry;
namespace model = opencad2d::core::model;
using namespace opencad2d::core::snap;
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
