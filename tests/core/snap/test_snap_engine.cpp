#include <catch2/catch_test_macros.hpp>

#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Region.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/snap/SnapEngine.hpp>

#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

namespace {

using pongocad::core::geometry::areClose;
using pongocad::core::geometry::Circle;
using pongocad::core::geometry::LineSegment;
using pongocad::core::geometry::Vec2;
using pongocad::core::model::Document;
using pongocad::core::model::Layer;
using pongocad::core::model::LayerId;
using pongocad::core::snap::SnapEngine;
using pongocad::core::snap::SnapSettings;
using pongocad::core::snap::SnapType;

constexpr double kAperture = 5.0;
constexpr LayerId kLayerOsie{3};

SnapSettings onlyMode(bool SnapSettings::*mode) {
    SnapSettings s{};
    s.endpoint = false;
    s.midpoint = false;
    s.center = false;
    s.intersection = false;
    s.*mode = true;
    return s;
}

} // namespace

TEST_CASE("SnapEngine returns nothing when OSNAP is off or aperture is empty", "[core][snap]") {
    Document doc;
    doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{100.0, 0.0}});
    SnapEngine snap;
    const Vec2 nearEnd{99.0, 0.5};

    REQUIRE(snap.findBestSnap(doc, nearEnd, kAperture).isValid());

    CHECK_FALSE(snap.findBestSnap(doc, nearEnd, 0.0).isValid());

    snap.setEnabled(false);
    CHECK_FALSE(snap.isEnabled());
    CHECK_FALSE(snap.findBestSnap(doc, nearEnd, kAperture).isValid());
}

TEST_CASE("SnapEngine ignores points outside the aperture", "[core][snap]") {
    Document doc;
    doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{100.0, 0.0}});
    const SnapEngine snap;

    CHECK_FALSE(snap.findBestSnap(doc, Vec2{30.0, 20.0}, kAperture).isValid());
}

TEST_CASE("SnapEngine skips hidden and frozen layers but not locked ones", "[core][snap][layers]") {
    Document doc;
    doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{100.0, 0.0}}, kLayerOsie);
    const SnapEngine snap;
    const Vec2 nearEnd{99.0, 0.5};

    Layer osie = *doc.findLayer(kLayerOsie);

    SECTION("hidden") {
        osie.visible = false;
        REQUIRE(doc.updateLayer(osie));
        CHECK_FALSE(snap.findBestSnap(doc, nearEnd, kAperture).isValid());
    }
    SECTION("frozen") {
        osie.frozen = true;
        REQUIRE(doc.updateLayer(osie));
        CHECK_FALSE(snap.findBestSnap(doc, nearEnd, kAperture).isValid());
    }
    SECTION("locked") {
        osie.locked = true;
        REQUIRE(doc.updateLayer(osie));
        CHECK(snap.findBestSnap(doc, nearEnd, kAperture).type == SnapType::Endpoint);
    }
}

TEST_CASE("SnapEngine exact modes win over Nearest", "[core][snap]") {
    Document doc;
    doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{100.0, 0.0}});
    SnapEngine snap;
    auto settings = snap.settings();
    settings.nearest = true;
    snap.setSettings(settings);

    // Far from endpoints and midpoint: only Nearest applies.
    const auto nearest = snap.findBestSnap(doc, Vec2{23.0, 1.5}, kAperture);
    REQUIRE(nearest.isValid());
    CHECK(nearest.type == SnapType::Nearest);
    CHECK(areClose(nearest.point, Vec2{23.0, 0.0}));

    // Endpoint within the aperture beats a closer Nearest point.
    const auto endpoint = snap.findBestSnap(doc, Vec2{97.0, 0.1}, kAperture);
    CHECK(endpoint.type == SnapType::Endpoint);
}

TEST_CASE("SnapEngine Quadrant snaps to circle quadrant points", "[core][snap]") {
    Document doc;
    doc.addEntity(Circle{Vec2{0.0, 0.0}, 20.0});
    SnapEngine snap;
    snap.setSettings(onlyMode(&SnapSettings::quadrant));

    const auto result = snap.findBestSnap(doc, Vec2{1.0, 19.0}, kAperture);
    REQUIRE(result.isValid());
    CHECK(result.type == SnapType::Quadrant);
    CHECK(areClose(result.point, Vec2{0.0, 20.0}));
}

TEST_CASE("SnapEngine Perpendicular uses the reference point", "[core][snap]") {
    Document doc;
    doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{100.0, 0.0}});
    SnapEngine snap;
    snap.setSettings(onlyMode(&SnapSettings::perpendicular));

    const Vec2 cursor{31.0, 0.5};
    CHECK_FALSE(snap.findBestSnap(doc, cursor, kAperture).isValid());

    const auto result = snap.findBestSnap(doc, cursor, kAperture, Vec2{30.0, 50.0});
    REQUIRE(result.isValid());
    CHECK(result.type == SnapType::Perpendicular);
    CHECK(areClose(result.point, Vec2{30.0, 0.0}));
}

TEST_CASE("SnapEngine Tangent finds tangent points from an external reference", "[core][snap]") {
    Document doc;
    doc.addEntity(Circle{Vec2{10.0, 0.0}, 5.0});
    SnapEngine snap;
    snap.setSettings(onlyMode(&SnapSettings::tangent));

    // From (0,0) to a circle of radius 5 at distance 10 the tangent points lie
    // 60 degrees either side of the centre-to-reference direction.
    const double h = 5.0 * std::sin(std::numbers::pi / 3.0);
    const Vec2 expected{7.5, -h};

    const auto result = snap.findBestSnap(doc, Vec2{7.8, -4.0}, kAperture, Vec2{0.0, 0.0});
    REQUIRE(result.isValid());
    CHECK(result.type == SnapType::Tangent);
    CHECK(areClose(result.point, expected));

    // Reference point inside the circle: no tangent exists.
    CHECK_FALSE(snap.findBestSnap(doc, Vec2{7.8, -4.0}, kAperture, Vec2{10.0, 1.0}).isValid());
}

TEST_CASE("SnapEngine Intersection ignores entities far from the cursor", "[core][snap]") {
    Document doc;
    doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{10.0, 10.0}});
    doc.addEntity(LineSegment{Vec2{0.0, 10.0}, Vec2{10.0, 0.0}});
    SnapEngine snap;
    snap.setSettings(onlyMode(&SnapSettings::intersection));

    const auto hit = snap.findBestSnap(doc, Vec2{5.5, 4.5}, kAperture);
    REQUIRE(hit.isValid());
    CHECK(hit.type == SnapType::Intersection);
    CHECK(areClose(hit.point, Vec2{5.0, 5.0}));

    CHECK_FALSE(snap.findBestSnap(doc, Vec2{50.0, 50.0}, kAperture).isValid());
}

TEST_CASE("SnapEngine finds the centre of an arc whose box excludes it", "[core][snap][index]") {
    using pongocad::core::geometry::Angle;
    using pongocad::core::geometry::Arc;

    Document doc;
    doc.addEntity(Arc{Vec2{500.0, 500.0}, 100.0, Angle::fromDegrees(10.0), Angle::fromDegrees(80.0)});
    // Pad the document so the index has many cells.
    for (int i = 0; i < 200; ++i) {
        const double x = static_cast<double>(i) * 37.0;
        doc.addEntity(LineSegment{Vec2{x, -1000.0}, Vec2{x + 5.0, -1000.0}});
    }
    const SnapEngine snap;

    const auto result = snap.findBestSnap(doc, Vec2{501.0, 499.0}, kAperture);
    REQUIRE(result.isValid());
    CHECK(result.type == SnapType::Center);
    CHECK(areClose(result.point, Vec2{500.0, 500.0}));
}

TEST_CASE("SnapEngine grid snap is used only when no object snap applies", "[core][snap]") {
    Document doc;
    doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{100.0, 0.0}});
    SnapEngine snap;
    auto settings = snap.settings();
    settings.gridSnapEnabled = true;
    snap.setSettings(settings);

    CHECK(snap.findBestSnap(doc, Vec2{99.0, 0.5}, kAperture, std::nullopt, 10.0).type == SnapType::Endpoint);

    const auto grid = snap.findBestSnap(doc, Vec2{44.0, 33.0}, kAperture, std::nullopt, 10.0);
    CHECK(grid.type == SnapType::Grid);
    CHECK(areClose(grid.point, Vec2{40.0, 30.0}));

    // A zero grid step disables the fallback.
    CHECK_FALSE(snap.findBestSnap(doc, Vec2{44.0, 33.0}, kAperture, std::nullopt, 0.0).isValid());
}

TEST_CASE("Quadrant on a circle beats the centre reached over its rim", "[core][snap]") {
    pongocad::core::model::Document doc;
    doc.addEntity(pongocad::core::geometry::Circle{{0.0, 0.0}, 50.0});
    pongocad::core::snap::SnapEngine snap;
    auto settings = snap.settings();
    settings.quadrant = true;
    snap.setSettings(settings);
    CHECK(snap.findBestSnap(doc, {50.5, 0.5}, 2.0).type == pongocad::core::snap::SnapType::Quadrant);
    // Elsewhere on the rim the centre is still offered.
    CHECK(snap.findBestSnap(doc, {35.4, 35.4}, 2.0).type == pongocad::core::snap::SnapType::Center);
}

TEST_CASE("Snapping to the corners, sides and centroid of a region", "[core][snap][region]") {
    using namespace pongocad::core::geometry;
    Document doc;
    doc.addEntity(combined(
        std::vector{Polyline::makeRectangle({0.0, 0.0}, {100.0, 60.0})},
        std::vector{Polyline::makeRectangle({60.0, 20.0}, {80.0, 40.0})}, RegionOperation::Subtract
    ));
    SnapEngine snap;
    const auto at = [&](bool SnapSettings::*mode, Vec2 cursor) {
        auto settings = onlyMode(mode);
        snap.setSettings(settings);
        return snap.findBestSnap(doc, cursor, kAperture);
    };
    CHECK(areClose(at(&SnapSettings::endpoint, {61.0, 21.0}).point, Vec2{60.0, 20.0})); // of the hole
    CHECK(areClose(at(&SnapSettings::midpoint, {51.0, 1.0}).point, Vec2{50.0, 0.0}));
    // (6000 * 50 - 400 * 70) / 5600
    CHECK(areClose(at(&SnapSettings::geomCenter, {48.0, 30.0}).point, Vec2{272000.0 / 5600.0, 30.0}, 1e-6));
}

TEST_CASE("Arcs that stand for an ellipse in a region are no places to snap to", "[core][snap][region]") {
    using namespace pongocad::core::geometry;
    const Ellipse ellipse{Vec2{0.0, 0.0}, Vec2{80.0, 0.0}, 0.5};
    std::vector<double> params{0.0, kPi, kTwoPi};
    const auto at = [&](double t) { return ellipse.pointAt(Angle::fromRadians(t)); };
    const auto oval = arcChain(refinedForArcs(params, 1e-4, at), {}, true, at);
    Document doc;
    // Its left half and a straight edge.
    doc.addEntity(combined(std::vector{oval}, std::vector{Polyline::makeRectangle({10.0, -90.0}, {90.0, 90.0})}, RegionOperation::Subtract));
    SnapEngine snap;
    snap.setSettings(onlyMode(&SnapSettings::endpoint));
    const Vec2 corner{10.0, 40.0 * std::sqrt(1.0 - 1.0 / 64.0)};
    CHECK(areClose(snap.findBestSnap(doc, corner + Vec2{1.0, 1.0}, kAperture).point, corner, 1e-3));
    CHECK_FALSE(snap.findBestSnap(doc, at(2.0), kAperture).isValid());
}

TEST_CASE("Pointing at a curve anywhere finds the tangent on that side", "[core][snap][tangent]") {
    SnapEngine snap;
    snap.setSettings(onlyMode(&SnapSettings::tangent));
    const Vec2 from{-100.0, 0.0};
    const auto touches = [&](const auto& found) {
        return found.type == SnapType::Tangent && std::abs((found.point - from).dot(found.point)) < 1e-6;
    };
    SECTION("a circle") {
        Document doc;
        doc.addEntity(Circle{Vec2{0.0, 0.0}, 50.0});
        const auto above = snap.findBestSnap(doc, Vec2{36.0, 36.0}, kAperture, from);
        CHECK(touches(above));
        CHECK(above.point.y > 0.0);
        const auto below = snap.findBestSnap(doc, Vec2{36.0, -36.0}, kAperture, from);
        CHECK(touches(below));
        CHECK(below.point.y < 0.0);
        CHECK_FALSE(snap.findBestSnap(doc, Vec2{10.0, 0.0}, kAperture, from).isValid());
        CHECK_FALSE(snap.findBestSnap(doc, Vec2{36.0, 36.0}, kAperture, Vec2{10.0, 0.0}).isValid()); // from inside
    }
    SECTION("an arc has only those on its drawn part") {
        Document doc;
        doc.addEntity(pongocad::core::geometry::Arc{
            Vec2{0.0, 0.0}, 50.0, pongocad::core::geometry::Angle::fromDegrees(0.0), pongocad::core::geometry::Angle::fromDegrees(180.0)
        });
        const auto found = snap.findBestSnap(doc, Vec2{36.0, 36.0}, kAperture, from);
        CHECK(touches(found));
        CHECK(found.point.y > 0.0);
        CHECK_FALSE(snap.findBestSnap(doc, Vec2{36.0, 36.0}, kAperture, Vec2{0.0, -80.0}).isValid());
    }
}

TEST_CASE("The cursor snaps to lines of a PDF page where the page lies", "[core][snap][pdf]") {
    using pongocad::core::geometry::Angle;
    using pongocad::core::geometry::Arc;
    using pongocad::core::model::RasterImage;
    using pongocad::core::snap::PageLines;

    const auto lines = std::make_shared<const PageLines>(
        200.0, 100.0,
        std::vector<PageLines::Shape>{
            LineSegment{{20, 20}, {120, 20}},
            Circle{{150, 50}, 20},
            Arc{{50, 50}, 10, Angle::fromDegrees(0), Angle::fromDegrees(90)}
        }
    );
    RasterImage page;
    page.file = "C:/plan.pdf";
    page.page = 1;
    page.position = {1000, 1000};
    page.u = {0, 2000}; // ten times larger, turned left
    page.v = {-1000, 0};

    SnapEngine engine;
    engine.setPageLines([&](const RasterImage& image) { return image.page == 1 ? lines : nullptr; });
    const auto at = [&](const RasterImage& image, const Vec2& cursor) {
        Document document;
        document.addEntity(image);
        return engine.findBestSnap(document, cursor, kAperture);
    };

    SECTION("ends, centres and arcs") {
        const auto end = at(page, {802, 1201});
        CHECK(end.type == SnapType::Endpoint);
        CHECK(areClose(end.point, {800, 1200}));
        const auto center = at(page, {501, 2501});
        CHECK(center.type == SnapType::Center);
        CHECK(areClose(center.point, {500, 2500}));
        const auto start = at(page, {501, 1601});
        CHECK(start.type == SnapType::Endpoint);
        CHECK(areClose(start.point, {500, 1600}));
    }
    SECTION("crossings with lines of the drawing") {
        Document document;
        document.addEntity(page);
        document.addEntity(LineSegment{{700, 1555}, {900, 1555}});
        const auto hit = engine.findBestSnap(document, {801, 1556}, kAperture);
        CHECK(hit.type == SnapType::Intersection);
        CHECK(areClose(hit.point, {800, 1555}));
    }
    SECTION("a mirrored page turns its arcs, a stretched one has curves instead") {
        auto mirrored = page;
        mirrored.v = {1000, 0};
        CHECK(areClose(at(mirrored, {1501, 1601}).point, {1500, 1600}));
        CHECK(areClose(at(mirrored, {1601, 1501}).point, {1600, 1500}));
        auto stretched = page;
        stretched.v = {-500, 0};
        CHECK(areClose(at(stretched, {751, 1601}).point, {750, 1600}));
    }
    SECTION("not outside of the clip, nor when switched off") {
        auto clipped = page;
        clipped.clip.outline = {{0.5, 0.0}, {1.0, 0.0}, {1.0, 1.0}, {0.5, 1.0}};
        CHECK_FALSE(at(clipped, {802, 1201}).isValid());
        CHECK(at(clipped, {501, 2501}).type == SnapType::Center);
        auto settings = engine.settings();
        settings.pageLines = false;
        engine.setSettings(settings);
        CHECK_FALSE(at(page, {802, 1201}).isValid());
    }
}
