// The options that the drawing and editing commands offer in brackets.

#include "fake_host.hpp"

#include <pongocad/core/geometry/Spline.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Measure.hpp>

#include <catch2/catch_approx.hpp>

#include <cmath>

using namespace pongocad::test;
using Catch::Approx;

namespace {

const geo::Polyline& lastLine(const FakeHost& host) {
    REQUIRE_FALSE(host.doc.entities().empty());
    return geometryOf<geo::Polyline>(host.doc.entities().back());
}

double lengthOf(const model::Entity& entity) {
    return model::curveLength(entity.geometry).value_or(-1.0);
}

void line(FakeHost& host, geo::Vec2 a, geo::Vec2 b) {
    host.doc.addEntity(geo::LineSegment{a, b});
}

} // namespace

TEST_CASE("PLINE draws arcs, lengths and halfwidths and takes points back", "[tools][options]") {
    FakeHost host;
    auto tool = started(ToolKind::Polyline, host);
    tool->onPoint(host, {0.0, 0.0});
    tool->onPoint(host, {100.0, 0.0});
    REQUIRE(tool->onKeyword(host, "A"));
    tool->onPoint(host, {100.0, 50.0}); // half a circle, on from the segment
    REQUIRE(tool->onKeyword(host, "L"));
    REQUIRE(tool->onKeyword(host, "L"));
    REQUIRE(tool->onNumber(host, 30.0, {})); // straight on, which is back now
    SECTION("the arc is smooth") {
        tool->finish(host);
        const auto& drawn = lastLine(host);
        REQUIRE(drawn.vertices.size() == 4);
        CHECK(drawn.vertices[1].bulge == Approx(1.0));
        CHECK(geo::areClose(drawn.vertices[3].position, {70.0, 50.0}));
    }
    SECTION("undo and halfwidth") {
        REQUIRE(tool->onKeyword(host, "U"));
        REQUIRE(tool->onKeyword(host, "U"));
        REQUIRE(tool->onKeyword(host, "H"));
        REQUIRE(tool->onNumber(host, 2.0, {}));
        tool->finish(host);
        tool->onPoint(host, {200.0, 0.0});
        tool->finish(host);
        const auto& drawn = lastLine(host);
        REQUIRE(drawn.vertices.size() == 3);
        CHECK(drawn.vertices[0].endWidth == 0.0);
        CHECK(drawn.vertices[1].startWidth == Approx(4.0));
        CHECK(drawn.vertices[1].endWidth == Approx(4.0));
    }
    SECTION("an arc through a point") {
        REQUIRE(tool->onKeyword(host, "A"));
        REQUIRE(tool->onKeyword(host, "S"));
        tool->onPoint(host, {60.0, 60.0});
        tool->onPoint(host, {50.0, 50.0});
        tool->finish(host);
        CHECK(lastLine(host).vertices[3].bulge == Approx(1.0));
    }
    SECTION("every point can go") {
        for (int i = 0; i < 4; ++i) {
            REQUIRE(tool->onKeyword(host, "U"));
        }
        CHECK_FALSE(tool->onKeyword(host, "U"));
        tool->onPoint(host, {5.0, 5.0});
        CHECK(geo::areClose(tool->lastPoint().value(), {5.0, 5.0}));
    }
}

TEST_CASE("RECTANG takes corners, sizes and a rotation", "[tools][options]") {
    FakeHost host;
    auto tool = started(ToolKind::Rectangle, host);
    SECTION("rounded and wide") {
        REQUIRE(tool->onKeyword(host, "F"));
        REQUIRE(tool->onNumber(host, 5.0, {}));
        REQUIRE(tool->onKeyword(host, "W"));
        REQUIRE(tool->onNumber(host, 2.0, {}));
        tool->onPoint(host, {0.0, 0.0});
        tool->onPoint(host, {100.0, 50.0});
        const auto& drawn = lastLine(host);
        CHECK(drawn.vertices.size() == 8);
        CHECK(drawn.vertices[0].startWidth == Approx(2.0));
        CHECK(model::measureArea(drawn)->area == Approx(5000.0 - (4.0 - geo::kPi) * 25.0));
    }
    SECTION("chamfered") {
        REQUIRE(tool->onKeyword(host, "C"));
        REQUIRE(tool->onNumber(host, 10.0, {}));
        tool->finish(host); // the second one the same
        tool->onPoint(host, {0.0, 0.0});
        tool->onPoint(host, {100.0, 50.0});
        CHECK(model::measureArea(lastLine(host))->area == Approx(5000.0 - 200.0));
    }
    SECTION("area") {
        tool->onPoint(host, {0.0, 0.0});
        REQUIRE(tool->onKeyword(host, "A"));
        REQUIRE(tool->onNumber(host, 600.0, {}));
        REQUIRE(tool->onKeyword(host, "L"));
        REQUIRE(tool->onNumber(host, 30.0, {}));
        tool->onPoint(host, {-1.0, 1.0});
        const auto box = lastLine(host).boundingBox();
        CHECK(box.min.x == Approx(-30.0));
        CHECK(box.max.y == Approx(20.0));
    }
    SECTION("dimensions of a turned one") {
        tool->onPoint(host, {0.0, 0.0});
        REQUIRE(tool->onKeyword(host, "R"));
        REQUIRE(tool->onNumber(host, 90.0, {}));
        REQUIRE(tool->onKeyword(host, "D"));
        REQUIRE(tool->onNumber(host, 40.0, {}));
        REQUIRE(tool->onNumber(host, 10.0, {}));
        tool->finish(host);
        const auto box = lastLine(host).boundingBox();
        CHECK(box.min.x == Approx(-10.0));
        CHECK(box.max.y == Approx(40.0));
    }
}

TEST_CASE("SPLINE has kinds of knots and takes a polyline", "[tools][options]") {
    FakeHost host;
    SECTION("knots") {
        auto tool = started(ToolKind::Spline, host);
        REQUIRE(tool->onKeyword(host, "K"));
        REQUIRE(tool->onKeyword(host, "U"));
        for (const auto& p : {geo::Vec2{0.0, 0.0}, {10.0, 0.0}, {60.0, 40.0}, {70.0, 0.0}}) {
            tool->onPoint(host, p);
        }
        tool->finish(host);
        const auto spline = geometryOf<geo::Spline>(host.doc.entities().back());
        CHECK(spline.knotSpacing() == geo::KnotSpacing::Uniform);
        CHECK(spline.withGripMoved(1, {12.0, 3.0}).knotSpacing() == geo::KnotSpacing::Uniform);
        for (const auto& p : spline.fitPoints) {
            CHECK(spline.distanceToPoint(p) < 1e-6);
        }
    }
    SECTION("object") {
        geo::Polyline frame;
        frame.vertices = {geo::Vec2{0.0, 0.0}, geo::Vec2{50.0, 50.0}, geo::Vec2{100.0, 0.0}};
        host.doc.addEntity(frame);
        auto tool = started(ToolKind::Spline, host);
        REQUIRE(tool->onKeyword(host, "O"));
        tool->onPoint(host, {0.0, 0.0});
        REQUIRE(tool->isFinished());
        REQUIRE(host.doc.entities().size() == 1);
        CHECK(geometryOf<geo::Spline>(host.doc.entities().front()).fitPoints.size() == 3);
    }
}

TEST_CASE("ELLIPSE draws an arc when asked", "[tools][options]") {
    FakeHost host;
    auto tool = started(ToolKind::Ellipse, host);
    REQUIRE(tool->onKeyword(host, "A"));
    tool->onPoint(host, {-10.0, 0.0});
    tool->onPoint(host, {10.0, 0.0});
    REQUIRE(tool->onNumber(host, 5.0, {}));
    REQUIRE(tool->onNumber(host, 0.0, {}));
    REQUIRE(tool->onNumber(host, 180.0, {}));
    CHECK_FALSE(geometryOf<geo::Ellipse>(host.doc.entities().back()).isFull());
}

TEST_CASE("OFFSET goes through a point and can erase", "[tools][options]") {
    FakeHost host;
    line(host, {0.0, 0.0}, {100.0, 0.0});
    auto tool = started(ToolKind::Offset, host);
    REQUIRE(tool->onKeyword(host, "T"));
    REQUIRE(tool->onKeyword(host, "E"));
    REQUIRE(tool->onKeyword(host, "Y"));
    tool->onPoint(host, {50.0, 0.0});
    tool->onPoint(host, {150.0, 30.0}); // beside its end
    REQUIRE(host.doc.entities().size() == 1);
    CHECK(geometryOf<geo::LineSegment>(host.doc.entities().front()).start.y == Approx(30.0));
}

TEST_CASE("MOVE by a displacement, ROTATE and SCALE by a reference or as a copy", "[tools][options]") {
    FakeHost host;
    line(host, {10.0, 0.0}, {30.0, 0.0});
    host.selected = {host.doc.entities().front().id};
    const auto first = [&] { return geometryOf<geo::LineSegment>(host.doc.entities().front()); };
    SECTION("displacement") {
        auto tool = started(ToolKind::Move, host);
        REQUIRE(tool->onKeyword(host, "D"));
        tool->onPoint(host, {5.0, 7.0});
        CHECK(geo::areClose(first().start, {15.0, 7.0}));
    }
    SECTION("rotate") {
        auto tool = started(ToolKind::Rotate, host);
        tool->onPoint(host, {10.0, 0.0});
        REQUIRE(tool->onKeyword(host, "C"));
        REQUIRE(tool->onKeyword(host, "R"));
        tool->onPoint(host, {0.0, 0.0});
        tool->onPoint(host, {10.0, 10.0});
        REQUIRE(tool->onNumber(host, 135.0, {}));
        REQUIRE(host.doc.entities().size() == 2);
        CHECK(geo::areClose(geometryOf<geo::LineSegment>(host.doc.entities().back()).end, {10.0, 20.0}));
    }
    SECTION("scale") {
        auto tool = started(ToolKind::Scale, host);
        tool->onPoint(host, {10.0, 0.0});
        REQUIRE(tool->onKeyword(host, "R"));
        REQUIRE(tool->onNumber(host, 20.0, {}));
        REQUIRE(tool->onNumber(host, 50.0, {}));
        CHECK(lengthOf(host.doc.entities().front()) == Approx(50.0));
    }
}

TEST_CASE("EXTEND lengthens all that is dragged across", "[tools][options]") {
    FakeHost host;
    line(host, {0.0, 0.0}, {30.0, 0.0});
    line(host, {0.0, 20.0}, {40.0, 20.0});
    line(host, {50.0, -10.0}, {50.0, 30.0});
    line(host, {80.0, -10.0}, {80.0, 30.0});
    auto tool = started(ToolKind::Extend, host);
    tool->onStroke(host, std::vector<geo::Vec2>{{25.0, 30.0}, {25.0, -5.0}, {27.0, 5.0}}); // the first line twice
    CHECK(lengthOf(host.doc.entities()[0]) == Approx(50.0));
    CHECK(lengthOf(host.doc.entities()[1]) == Approx(50.0));
    host.undoLast();
    CHECK(lengthOf(host.doc.entities()[0]) == Approx(30.0));
    CHECK(lengthOf(host.doc.entities()[1]) == Approx(40.0));
}

TEST_CASE("TRIM with chosen edges, a window, erasing and undo", "[tools][options]") {
    FakeHost host;
    line(host, {0.0, 0.0}, {100.0, 0.0});
    line(host, {0.0, 20.0}, {100.0, 20.0});
    line(host, {40.0, -10.0}, {40.0, 30.0});
    line(host, {70.0, -10.0}, {70.0, 30.0});
    const auto edge = host.doc.entities()[2].id;
    auto tool = started(ToolKind::Trim, host);
    const auto length = [&](std::size_t i) { return lengthOf(host.doc.entities()[i]); };
    SECTION("chosen edges") {
        REQUIRE(tool->onKeyword(host, "T"));
        REQUIRE(tool->wantsMoreObjects());
        host.selected = {edge};
        tool->start(host);
        REQUIRE_FALSE(tool->wantsMoreObjects());
        tool->onPoint(host, {90.0, 0.0});
        CHECK(length(0) == Approx(40.0)); // not cut at 70
        REQUIRE(tool->onKeyword(host, "U"));
        CHECK(length(0) == Approx(100.0));
    }
    SECTION("window") {
        REQUIRE(tool->onKeyword(host, "C"));
        tool->onPoint(host, {80.0, -5.0});
        tool->onPoint(host, {95.0, 25.0});
        double total = 0.0;
        for (const auto& entity : host.doc.entities()) {
            total += lengthOf(entity);
        }
        CHECK(total == Approx(70.0 + 70.0 + 40.0 + 40.0));
        REQUIRE(tool->onKeyword(host, "U")); // one step
        CHECK(length(1) == Approx(100.0));
    }
    SECTION("dragging across several parts") {
        const std::vector<geo::Vec2> stroke{{85.0, 30.0}, {85.0, 10.0}, {85.0, -5.0}, {10.0, -5.0}, {10.0, 5.0}};
        REQUIRE(tool->takesStrokes());
        CHECK(tool->strokePreview(host.doc, stroke).leaving.size() == 4);
        tool->onStroke(host, stroke);
        // Both ends of the lower line, the right one of the upper line, the lower ends of the others.
        std::vector<double> lengths;
        for (const auto& entity : host.doc.entities()) {
            lengths.push_back(lengthOf(entity));
        }
        std::ranges::sort(lengths);
        REQUIRE(lengths.size() == 4);
        CHECK(lengths[0] == Approx(30.0));
        CHECK(lengths[1] == Approx(30.0));
        CHECK(lengths[2] == Approx(30.0));
        CHECK(lengths[3] == Approx(70.0));
        REQUIRE(tool->onKeyword(host, "U")); // one step
        CHECK(length(0) == Approx(100.0));
        CHECK(length(3) == Approx(40.0));
    }
    SECTION("dragging across nothing") {
        tool->onStroke(host, std::vector<geo::Vec2>{{200.0, 0.0}, {200.0, 50.0}});
        CHECK(host.doc.entities().size() == 4);
        CHECK_FALSE(host.undo.canUndo());
        CHECK_FALSE(tool->isFinished());
    }
    SECTION("no dragging while something else is asked") {
        REQUIRE(tool->onKeyword(host, "C"));
        CHECK_FALSE(tool->takesStrokes());
    }
    SECTION("erase") {
        REQUIRE(tool->onKeyword(host, "R"));
        tool->onPoint(host, {40.0, 10.0});
        CHECK(host.doc.entities().size() == 3);
        tool->finish(host);
        CHECK_FALSE(tool->isFinished());
    }
    SECTION("standard mode asks for edges at once") {
        REQUIRE(tool->onKeyword(host, "O"));
        REQUIRE(tool->onKeyword(host, "S"));
        CHECK(tool->wantsMoreObjects());
        CHECK(started(ToolKind::Extend, host)->wantsMoreObjects());
    }
}

TEST_CASE("EXTEND lengthens all that a window touches", "[tools][options]") {
    FakeHost host;
    line(host, {0.0, 0.0}, {50.0, 0.0});
    line(host, {0.0, 20.0}, {50.0, 20.0});
    line(host, {80.0, -10.0}, {80.0, 30.0});
    auto tool = started(ToolKind::Extend, host);
    REQUIRE(tool->onKeyword(host, "C"));
    tool->onPoint(host, {40.0, -5.0});
    tool->onPoint(host, {60.0, 25.0});
    double total = 0.0;
    for (const auto& entity : host.doc.entities()) {
        total += lengthOf(entity);
    }
    CHECK(total == Approx(80.0 + 80.0 + 40.0));
}

TEST_CASE("FILLET and CHAMFER: many corners, undo, no trimming, an angle", "[tools][options]") {
    FakeHost host;
    line(host, {0.0, 0.0}, {100.0, 0.0});
    line(host, {0.0, 0.0}, {0.0, 100.0});
    SECTION("many, then undo") {
        auto tool = started(ToolKind::Fillet, host);
        REQUIRE(tool->onNumber(host, 10.0, {}));
        REQUIRE(tool->onKeyword(host, "M"));
        tool->onPoint(host, {50.0, 0.0});
        tool->onPoint(host, {0.0, 50.0});
        CHECK_FALSE(tool->isFinished());
        CHECK(host.doc.entities().size() == 3);
        REQUIRE(tool->onKeyword(host, "U"));
        CHECK(host.doc.entities().size() == 2);
    }
    SECTION("no trimming") {
        auto tool = started(ToolKind::Fillet, host);
        REQUIRE(tool->onNumber(host, 10.0, {}));
        REQUIRE(tool->onKeyword(host, "T"));
        REQUIRE(tool->onKeyword(host, "N"));
        tool->onPoint(host, {50.0, 0.0});
        tool->onPoint(host, {0.0, 50.0});
        CHECK(tool->isFinished());
        REQUIRE(host.doc.entities().size() == 3);
        CHECK(lengthOf(host.doc.entities()[0]) == Approx(100.0));
    }
    SECTION("angle") {
        auto tool = started(ToolKind::Chamfer, host);
        REQUIRE(tool->onKeyword(host, "A"));
        REQUIRE(tool->onNumber(host, 10.0, {}));
        REQUIRE(tool->onNumber(host, 60.0, {}));
        tool->onPoint(host, {50.0, 0.0});
        tool->onPoint(host, {0.0, 50.0});
        double total = 0.0;
        for (const auto& entity : host.doc.entities()) {
            total += lengthOf(entity);
        }
        CHECK(total == Approx(90.0 + (100.0 - 10.0 * std::sqrt(3.0)) + 20.0));
    }
    SECTION("a polyline keeps its corners") {
        const auto box = host.doc.addEntity(geo::Polyline::makeRectangle({200.0, 0.0}, {300.0, 50.0}));
        host.toolSettings.trimCorners = false;
        auto tool = started(ToolKind::Fillet, host);
        REQUIRE(tool->onNumber(host, 5.0, {}));
        REQUIRE(tool->onKeyword(host, "P"));
        tool->onPoint(host, {250.0, 0.0});
        CHECK(host.doc.entities().size() == 3 + 4);
        CHECK(std::get<geo::Polyline>(host.doc.findEntity(box)->geometry).vertices.size() == 4);
    }
}

TEST_CASE("ARRAY goes along a path", "[tools][options]") {
    FakeHost host;
    line(host, {0.0, 0.0}, {0.0, 5.0});
    host.selected = {host.doc.entities().front().id};
    line(host, {300.0, 0.0}, {0.0, 0.0});
    auto tool = started(ToolKind::Array, host);
    REQUIRE(tool->onKeyword(host, "PA"));
    tool->onPoint(host, {150.0, 0.0});
    SECTION("so many") {
        REQUIRE(tool->onNumber(host, 4.0, {}));
        REQUIRE(tool->onKeyword(host, "Y"));
        REQUIRE(host.doc.entities().size() == 2 + 3);
        std::vector<double> at;
        for (std::size_t i = 2; i < 5; ++i) {
            const auto& copy = geometryOf<geo::LineSegment>(host.doc.entities()[i]);
            at.push_back(copy.start.x);
            CHECK(copy.end.y == Approx(5.0));
        }
        std::ranges::sort(at);
        CHECK(at[0] == Approx(100.0));
        CHECK(at[2] == Approx(300.0));
    }
    SECTION("so far apart") {
        REQUIRE(tool->onKeyword(host, "S"));
        REQUIRE(tool->onNumber(host, 120.0, {}));
        tool->finish(host);
        REQUIRE(host.doc.entities().size() == 2 + 2);
    }
}

TEST_CASE("REVCLOUD freehand, with a pen, on a layer and changed", "[tools][options]") {
    FakeHost host;
    const auto layer = host.doc.addLayer("Clouds", model::ColorRgb{0, 0, 255});
    auto tool = started(ToolKind::RevisionCloud, host);
    REQUIRE(tool->onKeyword(host, "T"));
    REQUIRE(tool->onKeyword(host, "C"));
    REQUIRE(tool->onKeyword(host, "L"));
    REQUIRE(tool->wantsText());
    tool->onText(host, "Clouds");
    SECTION("freehand") {
        REQUIRE(tool->onKeyword(host, "F"));
        tool->onPoint(host, {100.0, 0.0});
        REQUIRE(tool->followsCursor());
        for (int i = 1; i < 36; ++i) {
            tool->onMove(geo::Vec2{100.0, 0.0}.rotated(geo::Angle::fromDegrees(10.0 * i)));
        }
        tool->onPoint(host, {99.0, -5.0});
        REQUIRE(tool->isFinished());
        const auto& cloud = lastLine(host);
        CHECK(cloud.closed);
        CHECK(cloud.vertices.front().endWidth > 0.0);
        CHECK(host.doc.entities().back().layerId == layer);
    }
    SECTION("changed") {
        host.doc.addEntity(geo::Polyline::makeRectangle({0.0, 0.0}, {100.0, 100.0}));
        REQUIRE(tool->onKeyword(host, "M"));
        tool->onPoint(host, {50.0, 0.0});
        tool->onPoint(host, {100.0, 20.0});
        tool->onPoint(host, {150.0, 50.0});
        tool->onPoint(host, {100.0, 80.0});
        tool->finish(host);
        tool->onPoint(host, {100.0, 50.0});
        REQUIRE(tool->isFinished());
        const auto& cloud = lastLine(host);
        CHECK(cloud.closed);
        CHECK(model::measureArea(cloud)->area > 10000.0 + 1500.0); // arcs outwards
        CHECK(cloud.boundingBox().min.x == Approx(0.0).margin(1e-6));
    }
}

TEST_CASE("MTEXT takes a line spacing and a style", "[tools][options]") {
    FakeHost host;
    auto tool = started(ToolKind::TextMultiline, host);
    tool->onPoint(host, {0.0, 0.0});
    REQUIRE(tool->onKeyword(host, "L"));
    REQUIRE(tool->onNumber(host, 1.5, {}));
    REQUIRE(tool->onKeyword(host, "S"));
    REQUIRE(tool->wantsText());
    tool->onText(host, "no such style");
    REQUIRE(tool->wantsText());
    tool->onText(host, host.doc.currentTextStyle().name);
    REQUIRE_FALSE(tool->wantsText());
    tool->onPoint(host, {100.0, -50.0});
    REQUIRE(host.opened.size() == 1);
    CHECK(host.opened.front().spacingFactor == Approx(1.5));
}
