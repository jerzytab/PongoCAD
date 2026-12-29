#include <catch2/catch_test_macros.hpp>

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/ui/Viewport.hpp>

#include <QRectF>

#include <cmath>

namespace {

using pongocad::core::geometry::areClose;
using pongocad::core::geometry::BoundingBox;
using pongocad::core::geometry::isClose;
using pongocad::core::geometry::Vec2;
using pongocad::ui::Viewport;

bool samePoint(const QPointF& a, const QPointF& b) {
    return isClose(a.x(), b.x(), 1e-6) && isClose(a.y(), b.y(), 1e-6);
}

Viewport makeViewport() {
    Viewport vp;
    vp.setScreenSize(QSizeF{800.0, 600.0});
    return vp;
}

} // namespace

TEST_CASE("Viewport round-trips points in every rotation", "[ui][viewport]") {
    auto vp = makeViewport();
    vp.zoomAt(QPointF{123.0, 456.0}, 3.7);
    vp.panByScreenDelta(-40.0, 25.0);

    for (int turn = 0; turn < 4; ++turn) {
        const Vec2 world{-37.25, 812.5};
        CHECK(areClose(vp.screenToWorld(vp.worldToScreen(world)), world, 1e-6));
        vp.rotateQuarterTurns(1);
    }
    CHECK(areClose(vp.levelDirection(), Vec2{1.0, 0.0}, 0.0));
}

TEST_CASE("Viewport keeps world Y up and screen Y down", "[ui][viewport]") {
    const auto vp = makeViewport();
    const auto low = vp.worldToScreen(Vec2{0.0, 0.0});
    const auto high = vp.worldToScreen(Vec2{0.0, 10.0});
    CHECK(high.y() < low.y());
    CHECK(isClose(low.y() - high.y(), 10.0 * vp.pixelsPerUnit()));
}

TEST_CASE("Viewport zoom keeps the anchor point fixed", "[ui][viewport]") {
    auto vp = makeViewport();
    const QPointF anchor{300.0, 200.0};
    const auto before = vp.screenToWorld(anchor);
    const double ppu = vp.pixelsPerUnit();

    vp.zoomAt(anchor, 2.0);
    CHECK(isClose(vp.pixelsPerUnit(), ppu * 2.0));
    CHECK(areClose(vp.screenToWorld(anchor), before, 1e-9));

    vp.zoomAt(anchor, 1e40); // clamped
    CHECK(vp.pixelsPerUnit() <= Viewport::kMaxPixelsPerUnit);
}

TEST_CASE("Viewport pan moves the image with the mouse", "[ui][viewport]") {
    auto vp = makeViewport();
    const Vec2 world{10.0, 10.0};
    const auto before = vp.worldToScreen(world);
    vp.panByScreenDelta(15.0, -8.0);
    CHECK(samePoint(vp.worldToScreen(world), before + QPointF{15.0, -8.0}));
}

TEST_CASE("Viewport zoomToBox centres the box and keeps the rotation", "[ui][viewport]") {
    auto vp = makeViewport();
    vp.rotateQuarterTurns(1);

    const BoundingBox box{Vec2{1000.0, 2000.0}, Vec2{1400.0, 2100.0}};
    vp.zoomToBox(box);
    CHECK(isClose(vp.rotation().degrees(), 90.0));
    CHECK(samePoint(vp.worldToScreen(box.center()), QPointF{400.0, 300.0}));

    const auto corner = vp.worldToScreen(box.max);
    CHECK(corner.x() > 0.0);
    CHECK(corner.x() < 800.0);

    vp.zoomToBox(BoundingBox{}); // invalid -> default view
    CHECK(isClose(vp.pixelsPerUnit(), 2.4));
}

TEST_CASE("Viewport rotation keeps the screen centre fixed", "[ui][viewport]") {
    auto vp = makeViewport();
    const QPointF centre{400.0, 300.0};
    const auto before = vp.screenToWorld(centre);
    vp.rotateQuarterTurns(-1);
    CHECK(isClose(vp.rotation().degrees(), 270.0));
    CHECK(areClose(vp.screenToWorld(centre), before, 1e-9));
}

TEST_CASE("Viewport grid step grows in powers of five", "[ui][viewport]") {
    auto vp = makeViewport();
    const double step = vp.gridMinorStep(14.0);
    CHECK(step * vp.pixelsPerUnit() >= 14.0 - 1e-9);
    CHECK(step * vp.pixelsPerUnit() / 5.0 < 14.0);

    vp.zoomAt(QPointF{0.0, 0.0}, 1.0 / 25.0);
    CHECK(isClose(vp.gridMinorStep(14.0), step * 25.0, 1e-6));
}

TEST_CASE("Viewport visible bounds cover the screen in every rotation", "[ui][viewport]") {
    auto vp = makeViewport();
    vp.zoomAt(QPointF{200.0, 100.0}, 3.0);
    for (int turn = 0; turn < 4; ++turn) {
        const auto box = vp.visibleWorldBounds();
        for (const QPointF corner : {QPointF{0.0, 0.0}, QPointF{800.0, 0.0}, QPointF{0.0, 600.0}, QPointF{800.0, 600.0}, QPointF{400.0, 300.0}}) {
            CHECK(box.contains(vp.screenToWorld(corner), 1e-9));
        }
        CHECK(isClose(box.width() * box.height() * vp.pixelsPerUnit() * vp.pixelsPerUnit(), 800.0 * 600.0, 1e-6));
        vp.rotateQuarterTurns(1);
    }
}

TEST_CASE("Viewport revision changes with every view change", "[ui][viewport]") {
    auto vp = makeViewport();
    auto last = vp.revision();
    const auto changed = [&] {
        const bool result = vp.revision() != last;
        last = vp.revision();
        return result;
    };
    vp.panByScreenDelta(1.0, 0.0);
    CHECK(changed());
    vp.zoomAt(QPointF{}, 1.5);
    CHECK(changed());
    vp.rotateQuarterTurns(1);
    CHECK(changed());
    vp.zoomToBox(BoundingBox{Vec2{0.0, 0.0}, Vec2{10.0, 10.0}});
    CHECK(changed());
    vp.setScreenSize(QSizeF{640.0, 480.0});
    CHECK(changed());
    CHECK_FALSE(changed()); // reads do not count
    (void)vp.screenToWorld(QPointF{1.0, 1.0});
    CHECK_FALSE(changed());
}

TEST_CASE("Viewport turns by any angle and fits a box as it then lies", "[ui][viewport]") {
    auto vp = makeViewport();
    const auto level = pongocad::core::geometry::Angle::fromDegrees(30.0);
    const QPointF centre{400.0, 300.0};
    const auto before = vp.screenToWorld(centre);
    vp.turnTo(level);
    CHECK(areClose(vp.screenToWorld(centre), before, 1e-9));
    const auto a = vp.worldToScreen(Vec2{});
    const auto b = vp.worldToScreen(Vec2{10.0, 0.0}.rotated(level));
    CHECK(isClose(a.y(), b.y(), 1e-6));
    CHECK(b.x() > a.x());
    CHECK(areClose(vp.screenToWorld(vp.worldToScreen(Vec2{12.5, -7.0})), Vec2{12.5, -7.0}, 1e-9));

    vp.zoomToBox(BoundingBox{Vec2{0.0, 0.0}, Vec2{1000.0, 100.0}});
    for (const auto& corner : {Vec2{0.0, 0.0}, Vec2{1000.0, 0.0}, Vec2{0.0, 100.0}, Vec2{1000.0, 100.0}}) {
        CHECK(QRectF{0.0, 0.0, 800.0, 600.0}.contains(vp.worldToScreen(corner)));
    }
    vp.turnTo(pongocad::core::geometry::Angle::fromDegrees(90.0));
    CHECK(areClose(vp.levelDirection(), Vec2{0.0, 1.0}, 0.0));
}
