#include "fake_host.hpp"

#include <catch2/catch_test_macros.hpp>

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/tools/Tool.hpp>
#include <microcad/tools/ToolInput.hpp>

#include <string>
#include <variant>
#include <vector>

namespace {

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
using namespace microcad::tools;
using microcad::test::FakeHost;
using microcad::test::geometryOf;
using microcad::test::started;

} // namespace

TEST_CASE("parseToolInput recognises every input form", "[tools][input]") {
    CHECK(std::holds_alternative<AbsolutePointInput>(parseToolInput("10,20")));
    CHECK(std::holds_alternative<AbsolutePointInput>(parseToolInput(" 10 , -2.5 ")));
    CHECK(std::holds_alternative<RelativePointInput>(parseToolInput("@5,0")));
    CHECK(std::holds_alternative<PolarInput>(parseToolInput("@10<90")));
    CHECK(std::holds_alternative<PolarInput>(parseToolInput("10<90")));
    CHECK(std::holds_alternative<NumberInput>(parseToolInput("12.5")));
    CHECK(std::holds_alternative<NumberInput>(parseToolInput("-3")));
    CHECK(std::holds_alternative<NumberInput>(parseToolInput("+4")));
    CHECK(std::holds_alternative<KeywordInput>(parseToolInput("Z")));
    CHECK(std::holds_alternative<InvalidInput>(parseToolInput("10<ABC")));
    CHECK(std::holds_alternative<InvalidInput>(parseToolInput("1,2,3")));
    CHECK(std::holds_alternative<InvalidInput>(parseToolInput("@5")));
    CHECK(std::holds_alternative<InvalidInput>(parseToolInput("")));

    const auto polar = std::get<PolarInput>(parseToolInput("@7.5<45"));
    CHECK(geo::isClose(polar.distance, 7.5));
    CHECK(geo::isClose(polar.angleDegrees, 45.0));
}

TEST_CASE("Line tool chains segments from typed and clicked points", "[tools]") {
    FakeHost host;
    auto tool = started(ToolKind::Line, host);

    tool->onPoint(host, geo::Vec2{0.0, 0.0});
    CHECK(host.doc.entityCount() == 0);
    CHECK(applyTypedInput(*tool, host, "@10,0", {}));
    CHECK(applyTypedInput(*tool, host, "5<90", {}));       // polar is relative to the last point
    CHECK(applyTypedInput(*tool, host, "4", geo::Vec2{10.0, 100.0})); // length towards the cursor
    REQUIRE(host.doc.entityCount() == 3);

    const auto& last = geometryOf<geo::LineSegment>(host.doc.entities().back());
    CHECK(geo::areClose(last.start, geo::Vec2{10.0, 5.0}, 1e-9));
    CHECK(geo::areClose(last.end, geo::Vec2{10.0, 9.0}, 1e-9));
    CHECK(tool->trackingBase().has_value());

    // a repeated point does not create a zero-length line
    tool->onPoint(host, geo::Vec2{10.0, 9.0});
    CHECK(host.doc.entityCount() == 3);

    tool->finish(host);
    CHECK(tool->isFinished());
    CHECK(host.prompts.back() == "Polecenie:");
}

TEST_CASE("Line preview shows the rubber band and its length", "[tools]") {
    FakeHost host;
    auto tool = started(ToolKind::Line, host);
    CHECK(tool->preview(host.doc, host.selected, geo::Vec2{1.0, 1.0}).shapes.empty());

    tool->onPoint(host, geo::Vec2{0.0, 0.0});
    const auto preview = tool->preview(host.doc, host.selected, geo::Vec2{3.0, 4.0});
    REQUIRE(preview.shapes.size() == 1);
    CHECK(preview.shapes[0].style == PreviewStyle::Rubber);
    REQUIRE(preview.labels.size() == 2);
    CHECK(preview.labels[0].text == "5.0000");
}

TEST_CASE("Polyline closes with Z and finishes with Enter", "[tools]") {
    FakeHost host;

    SECTION("Z closes after three points") {
        auto tool = started(ToolKind::Polyline, host);
        tool->onPoint(host, geo::Vec2{0.0, 0.0});
        tool->onPoint(host, geo::Vec2{10.0, 0.0});
        CHECK_FALSE(applyTypedInput(*tool, host, "Z", {})); // too few points
        tool->onPoint(host, geo::Vec2{10.0, 10.0});
        CHECK(applyTypedInput(*tool, host, "Z", {}));
        CHECK(tool->isFinished());
        REQUIRE(host.doc.entityCount() == 1);
        const auto& poly = geometryOf<geo::Polyline>(host.doc.entities().front());
        CHECK(poly.closed);
        CHECK(poly.vertices.size() == 3);
    }

    SECTION("Esc keeps an open polyline of two or more points") {
        auto tool = started(ToolKind::Polyline, host);
        tool->onPoint(host, geo::Vec2{0.0, 0.0});
        tool->onPoint(host, geo::Vec2{10.0, 0.0});
        tool->cancel(host);
        CHECK(tool->isFinished());
        REQUIRE(host.doc.entityCount() == 1);
        CHECK_FALSE(geometryOf<geo::Polyline>(host.doc.entities().front()).closed);
    }

    SECTION("Esc with one point draws nothing") {
        auto tool = started(ToolKind::Polyline, host);
        tool->onPoint(host, geo::Vec2{0.0, 0.0});
        tool->cancel(host);
        CHECK(host.doc.entityCount() == 0);
        CHECK(host.prompts.back() == "Polecenie: *Anulowano*");
    }
}

TEST_CASE("Rectangle takes width,height after the first corner", "[tools]") {
    FakeHost host;
    auto tool = started(ToolKind::Rectangle, host);
    tool->onPoint(host, geo::Vec2{5.0, 5.0});
    CHECK(applyTypedInput(*tool, host, "20,10", {}));
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 1);
    const auto box = host.doc.computeExtents();
    CHECK(geo::areClose(box.max, geo::Vec2{25.0, 15.0}, 1e-9));
}

TEST_CASE("Circle accepts a typed radius", "[tools]") {
    FakeHost host;

    auto circle = started(ToolKind::Circle, host);
    CHECK_FALSE(applyTypedInput(*circle, host, "5", {})); // no centre yet
    circle->onPoint(host, geo::Vec2{1.0, 2.0});
    CHECK_FALSE(applyTypedInput(*circle, host, "0", {}));
    CHECK(applyTypedInput(*circle, host, "5", {}));
    CHECK(circle->isFinished());
    CHECK(geo::isClose(geometryOf<geo::Circle>(host.doc.entities().back()).radius, 5.0));
}

TEST_CASE("Polygon in and around a circle", "[tools][polygon]") {
    FakeHost host;
    auto tool = started(ToolKind::Polygon, host);
    CHECK(host.prompts.back() == "WIELOBOK Podaj liczbę boków <4>:");
    CHECK_FALSE(tool->acquiresPoints());
    for (const char* wrong : {"2", "1025", "4.5", "-6"}) {
        CHECK(applyTypedInput(*tool, host, wrong, {}));
        CHECK(host.prompts.back() == "WIELOBOK Podaj liczbę boków <4>:"); // asks again
    }
    CHECK(applyTypedInput(*tool, host, "6", {}));
    tool->onPoint(host, geo::Vec2{100.0, 0.0});

    SECTION("a vertex at the point") {
        CHECK(applyTypedInput(*tool, host, "W", {}));
        tool->onPoint(host, geo::Vec2{100.0, 0.0}); // no radius
        CHECK_FALSE(tool->isFinished());
        CHECK(tool->preview(host.doc, host.selected, geo::Vec2{100.0, 10.0}).shapes.size() == 2);
        tool->onPoint(host, geo::Vec2{100.0, 10.0});
        const auto& polygon = geometryOf<geo::Polyline>(host.doc.entities().back());
        CHECK(polygon.closed);
        CHECK(polygon.vertices.size() == 6);
        CHECK(geo::areClose(polygon.vertices.front().position, geo::Vec2{100.0, 10.0}, 1e-9));
    }
    SECTION("the middle of an edge at the point") {
        CHECK(applyTypedInput(*tool, host, "O", {}));
        tool->onPoint(host, geo::Vec2{110.0, 0.0});
        const auto box = host.doc.computeExtents();
        CHECK(geo::isClose(box.max.x, 110.0, 1e-9));
        CHECK(geo::isClose(box.min.x, 90.0, 1e-9));
    }
    SECTION("a typed radius leaves the lower edge level") {
        CHECK(applyTypedInput(*tool, host, "O", {}));
        CHECK(applyTypedInput(*tool, host, "10", geo::Vec2{3.0, 7.0}));
        const auto box = host.doc.computeExtents();
        CHECK(geo::isClose(box.min.y, -10.0, 1e-9));
        CHECK(geo::isClose(box.max.y, 10.0, 1e-9));
    }
    CHECK(tool->isFinished());
    CHECK(host.doc.entityCount() == 1);

    // Both answers are offered the next time.
    const bool inscribed = host.settings().polygonInscribed;
    auto next = started(ToolKind::Polygon, host);
    CHECK(host.prompts.back() == "WIELOBOK Podaj liczbę boków <6>:");
    next->finish(host);
    next->onPoint(host, geo::Vec2{0.0, 0.0});
    CHECK(host.prompts.back().ends_with(inscribed ? "<W>:" : "<O>:"));
    next->finish(host);
    CHECK(applyTypedInput(*next, host, "5", {}));
    CHECK(host.doc.entityCount() == 2);
}

TEST_CASE("Polygon by an edge lies on its left", "[tools][polygon]") {
    FakeHost host;
    for (const char* sides : {"3", "4", "5", "1024"}) {
        INFO(sides);
        auto tool = started(ToolKind::Polygon, host);
        CHECK(applyTypedInput(*tool, host, sides, {}));
        CHECK(applyTypedInput(*tool, host, "K", {}));
        tool->onPoint(host, geo::Vec2{10.0, 20.0});
        CHECK(applyTypedInput(*tool, host, "30", geo::Vec2{50.0, 20.0}));
        CHECK(tool->isFinished());
        const auto& vertices = geometryOf<geo::Polyline>(host.doc.entities().back()).vertices;
        CHECK(vertices.size() == std::stoul(sides));
        CHECK(geo::areClose(vertices[0].position, geo::Vec2{10.0, 20.0}, 1e-6));
        CHECK(geo::areClose(vertices[1].position, geo::Vec2{40.0, 20.0}, 1e-6));
        CHECK(vertices[2].position.y > 20.0);
    }
}

TEST_CASE("Polygon of a typed radius is level in the UCS", "[tools][polygon]") {
    FakeHost host;
    host.doc.setUcsState({.current = {{}, geo::Angle::fromDegrees(30.0)}});
    auto tool = started(ToolKind::Polygon, host);
    tool->finish(host); // a square
    tool->onPoint(host, geo::Vec2{0.0, 0.0});
    CHECK(applyTypedInput(*tool, host, "O", {}));
    CHECK(applyTypedInput(*tool, host, "10", {}));
    const auto& vertices = geometryOf<geo::Polyline>(host.doc.entities().back()).vertices;
    CHECK(geo::areClose(host.doc.ucs().fromWorld(vertices[0].position), geo::Vec2{10.0, -10.0}, 1e-9));
}

TEST_CASE("Arc is created from three points", "[tools]") {
    FakeHost host;
    auto tool = started(ToolKind::Arc, host);
    tool->onPoint(host, geo::Vec2{10.0, 0.0});
    tool->onPoint(host, geo::Vec2{0.0, 10.0});
    CHECK_FALSE(tool->preview(host.doc, host.selected, geo::Vec2{-10.0, 0.0}).shapes.empty());
    tool->onPoint(host, geo::Vec2{-10.0, 0.0});
    CHECK(tool->isFinished());
    CHECK(geo::isClose(geometryOf<geo::Arc>(host.doc.entities().back()).radius, 10.0, 1e-9));
}

TEST_CASE("Modify tools act on the selection as one undo step", "[tools]") {
    FakeHost host;
    const auto a = host.doc.addEntity(geo::LineSegment{{0.0, 0.0}, {10.0, 0.0}});
    const auto b = host.doc.addEntity(geo::Circle{{0.0, 0.0}, 2.0});
    host.selected = {a, b};

    SECTION("Move") {
        auto tool = started(ToolKind::Move, host);
        CHECK(tool->requiresSelection());
        CHECK(host.prompts.back() == "PRZESUŃ Określ punkt bazowy lub [Przesunięcie (P)]:");
        tool->onPoint(host, geo::Vec2{0.0, 0.0});
        CHECK(tool->treatsPairAsRelative());
        CHECK_FALSE(tool->preview(host.doc, host.selected, geo::Vec2{1.0, 1.0}).shapes.empty());
        CHECK(applyTypedInput(*tool, host, "3,4", {}));
        CHECK(tool->isFinished());
        CHECK(geo::areClose(geometryOf<geo::Circle>(*host.doc.findEntity(b)).center, geo::Vec2{3.0, 4.0}, 1e-9));
        host.undo.undo(host.doc);
        CHECK(geo::areClose(geometryOf<geo::Circle>(*host.doc.findEntity(b)).center, geo::Vec2{0.0, 0.0}, 1e-9));
        CHECK(geo::areClose(geometryOf<geo::LineSegment>(*host.doc.findEntity(a)).end, geo::Vec2{10.0, 0.0}, 1e-9));
    }

    SECTION("Copy stays active") {
        auto tool = started(ToolKind::Copy, host);
        tool->onPoint(host, geo::Vec2{0.0, 0.0});
        tool->onPoint(host, geo::Vec2{20.0, 0.0});
        tool->onPoint(host, geo::Vec2{40.0, 0.0});
        CHECK_FALSE(tool->isFinished());
        CHECK(host.doc.entityCount() == 6);
        tool->finish(host);
        CHECK(tool->isFinished());
    }

    SECTION("Rotate by a typed angle") {
        auto tool = started(ToolKind::Rotate, host);
        tool->onPoint(host, geo::Vec2{0.0, 0.0});
        CHECK(applyTypedInput(*tool, host, "90", {}));
        CHECK(tool->isFinished());
        CHECK(geo::areClose(geometryOf<geo::LineSegment>(*host.doc.findEntity(a)).end, geo::Vec2{0.0, 10.0}, 1e-9));
        CHECK(host.prompts.back() == "OBRÓĆ Obrócono o 90.00°.");
    }

    SECTION("Scale by a typed factor") {
        auto tool = started(ToolKind::Scale, host);
        tool->onPoint(host, geo::Vec2{0.0, 0.0});
        CHECK_FALSE(applyTypedInput(*tool, host, "0", {}));
        CHECK(applyTypedInput(*tool, host, "0.5", {}));
        CHECK(geo::isClose(geometryOf<geo::Circle>(*host.doc.findEntity(b)).radius, 1.0));
    }

    SECTION("Mirror adds copies") {
        auto tool = started(ToolKind::Mirror, host);
        tool->onPoint(host, geo::Vec2{0.0, 5.0});
        tool->onPoint(host, geo::Vec2{1.0, 5.0});
        CHECK(tool->isFinished());
        REQUIRE(host.doc.entityCount() == 4);
        CHECK(geo::areClose(geometryOf<geo::Circle>(host.doc.entities().back()).center, geo::Vec2{0.0, 10.0}, 1e-9));
    }

    SECTION("Erase removes the selection at start") {
        auto tool = started(ToolKind::Erase, host);
        CHECK(tool->isFinished());
        CHECK_FALSE(tool->acquiresPoints());
        CHECK(host.doc.entityCount() == 0);
        CHECK(host.selected.empty());
        CHECK(host.prompts.back() == "WYMAŻ Usunięto obiektów: 2");
    }
}

TEST_CASE("Offset picks an object, then a side, and remembers the distance", "[tools]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0.0, 0.0}, {10.0, 0.0}});

    auto tool = started(ToolKind::Offset, host);
    CHECK_FALSE(tool->requiresSelection());
    CHECK_FALSE(tool->acquiresPoints());

    CHECK(applyTypedInput(*tool, host, "3", {}));
    CHECK(geo::isClose(host.toolSettings.offsetDistance, 3.0));

    tool->onPoint(host, geo::Vec2{50.0, 50.0}); // misses
    CHECK_FALSE(tool->acquiresPoints());
    tool->onPoint(host, geo::Vec2{5.0, 0.0});
    CHECK(tool->acquiresPoints());
    CHECK_FALSE(tool->preview(host.doc, host.selected, geo::Vec2{5.0, 1.0}).shapes.empty());

    tool->onPoint(host, geo::Vec2{5.0, 1.0});
    REQUIRE(host.doc.entityCount() == 2);
    const auto& offset = geometryOf<geo::LineSegment>(host.doc.entities().back());
    CHECK(geo::isClose(offset.start.y, 3.0, 1e-9));
    CHECK_FALSE(tool->isFinished()); // ready for the next object
    CHECK_FALSE(tool->acquiresPoints());
}

TEST_CASE("Offset starts on a single selected object", "[tools]") {
    FakeHost host;
    host.toolSettings.offsetDistance = 2.0;
    const auto id = host.doc.addEntity(geo::Circle{{0.0, 0.0}, 5.0});
    host.selected = {id};

    auto tool = started(ToolKind::Offset, host);
    CHECK(tool->acquiresPoints());
    CHECK(host.prompts.back().find("d = 2.00") != std::string::npos);
    tool->onPoint(host, geo::Vec2{10.0, 0.0});
    CHECK(geo::isClose(geometryOf<geo::Circle>(host.doc.entities().back()).radius, 7.0, 1e-9));
}

// --- Stage 6: everyday editing -----------------------------------------------

namespace {

model::EntityId addLine(FakeHost& host, double x1, double y1, double x2, double y2) {
    return host.doc.addEntity(geo::LineSegment{geo::Vec2{x1, y1}, geo::Vec2{x2, y2}});
}

bool hasLine(const model::Document& doc, const geo::Vec2& a, const geo::Vec2& b) {
    for (const auto& e : doc.entities()) {
        if (const auto* l = std::get_if<geo::LineSegment>(&e.geometry)) {
            const bool same = (geo::areClose(l->start, a, 1e-7) && geo::areClose(l->end, b, 1e-7))
                || (geo::areClose(l->start, b, 1e-7) && geo::areClose(l->end, a, 1e-7));
            if (same) {
                return true;
            }
        }
    }
    return false;
}

std::size_t countOf(const model::Document& doc, std::size_t variantIndex) {
    std::size_t n = 0;
    for (const auto& e : doc.entities()) {
        n += e.geometry.index() == variantIndex ? 1U : 0U;
    }
    return n;
}

} // namespace

TEST_CASE("PRZETNIJ cuts out the picked piece and can be undone", "[tools][edit]") {
    FakeHost host;
    addLine(host, 0, 0, 10, 0);
    addLine(host, 3, -1, 3, 1);
    addLine(host, 7, -1, 7, 1);
    auto tool = started(ToolKind::Trim, host);
    CHECK_FALSE(tool->acquiresPoints());

    tool->onPoint(host, {5.0, 0.0});
    CHECK(host.doc.entityCount() == 4);
    CHECK(hasLine(host.doc, {0, 0}, {3, 0}));
    CHECK(hasLine(host.doc, {7, 0}, {10, 0}));
    CHECK_FALSE(tool->isFinished()); // keeps trimming until Enter

    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 3);
    CHECK(hasLine(host.doc, {0, 0}, {10, 0}));
}

TEST_CASE("PRZETNIJ explains why nothing was cut", "[tools][edit]") {
    FakeHost host;
    addLine(host, 0, 0, 10, 0);
    auto tool = started(ToolKind::Trim, host);
    tool->onPoint(host, {5.0, 0.0});
    CHECK(host.doc.entityCount() == 1);
    CHECK(host.prompts.back().find("krawędziami tnącymi") != std::string::npos);
}

TEST_CASE("EXTEND (WYDLUZ) extends the picked end to the boundary", "[tools][edit]") {
    FakeHost host;
    addLine(host, 0, 0, 10, 0);
    addLine(host, 15, -5, 15, 5);
    auto tool = started(ToolKind::Extend, host);
    tool->onPoint(host, {9.0, 0.0});
    CHECK(hasLine(host.doc, {0, 0}, {15, 0}));
}

TEST_CASE("FILLET (ZAOKRAGL) uses the radius typed after the P option", "[tools][edit]") {
    FakeHost host;
    addLine(host, 2, 0, 10, 0);
    addLine(host, 0, 3, 0, 10);
    auto tool = started(ToolKind::Fillet, host);
    CHECK(tool->onKeyword(host, "R"));
    CHECK(tool->onNumber(host, 2.0, {}));
    CHECK(geo::isClose(host.toolSettings.filletRadius, 2.0));

    tool->onPoint(host, {8.0, 0.0});
    tool->onPoint(host, {0.0, 8.0});
    CHECK(tool->isFinished());
    CHECK(hasLine(host.doc, {2, 0}, {10, 0}));
    CHECK(hasLine(host.doc, {0, 2}, {0, 10}));
    CHECK(countOf(host.doc, 2) == 1); // the arc

    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 2);
    CHECK(hasLine(host.doc, {0, 3}, {0, 10}));
}

TEST_CASE("FILLET (ZAOKRAGL) sends polylines to the Polilinia option", "[tools][edit]") {
    FakeHost host;
    host.doc.addEntity(geo::Polyline::makeRectangle(geo::Vec2{0.0, 0.0}, geo::Vec2{10.0, 5.0}));
    auto tool = started(ToolKind::Fillet, host);
    tool->onPoint(host, {5.0, 0.0});
    CHECK(host.prompts.back().find("Polilinia") != std::string::npos);
    CHECK_FALSE(tool->isFinished());
}

TEST_CASE("FILLET (ZAOKRAGL) rounds a line into an arc", "[tools][edit]") {
    FakeHost host;
    addLine(host, -10, 0, 10, 0);
    host.doc.addEntity(geo::Arc{geo::Vec2{0.0, 0.0}, 5.0, geo::Angle::fromDegrees(0), geo::Angle::fromDegrees(180)});
    host.toolSettings.filletRadius = 1.0;
    auto tool = started(ToolKind::Fillet, host);
    tool->onPoint(host, {8.0, 0.0});
    tool->onPoint(host, {0.0, 5.0});
    CHECK(tool->isFinished());
    CHECK(countOf(host.doc, 2) == 2); // the kept arc and the fillet
    CHECK(countOf(host.doc, 0) == 1);
}

TEST_CASE("FILLET (ZAOKRAGL) option L rounds all corners of a polyline", "[tools][edit]") {
    FakeHost host;
    host.doc.addEntity(geo::Polyline::makeRectangle(geo::Vec2{0.0, 0.0}, geo::Vec2{10.0, 5.0}));
    host.toolSettings.filletRadius = 1.0;
    auto tool = started(ToolKind::Fillet, host);
    CHECK(tool->onKeyword(host, "P"));
    tool->onPoint(host, {5.0, 0.0});
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 1);
    const auto& poly = std::get<geo::Polyline>(host.doc.entities().front().geometry);
    CHECK(poly.vertices.size() == 8);
    host.undo.undo(host.doc);
    CHECK(std::get<geo::Polyline>(host.doc.entities().front().geometry).vertices.size() == 4);
}

TEST_CASE("FAZUJ takes two distances after the O option", "[tools][edit]") {
    FakeHost host;
    addLine(host, 0, 0, 10, 0);
    addLine(host, 0, 0, 0, 10);
    auto tool = started(ToolKind::Chamfer, host);
    CHECK(tool->onKeyword(host, "D"));
    CHECK(tool->onNumber(host, 2.0, {}));
    CHECK(tool->onNumber(host, 3.0, {}));
    tool->onPoint(host, {8.0, 0.0});
    tool->onPoint(host, {0.0, 8.0});
    CHECK(hasLine(host.doc, {2, 0}, {10, 0}));
    CHECK(hasLine(host.doc, {0, 3}, {0, 10}));
    CHECK(hasLine(host.doc, {2, 0}, {0, 3}));
}

TEST_CASE("PRZERWIJ removes the part between the pick and the second point", "[tools][edit]") {
    FakeHost host;
    addLine(host, 0, 0, 10, 0);
    auto tool = started(ToolKind::Break, host);
    CHECK_FALSE(tool->acquiresPoints());
    tool->onPoint(host, {3.0, 0.0});
    CHECK(tool->acquiresPoints());
    tool->onPoint(host, {7.0, 0.0});
    CHECK(tool->isFinished());
    CHECK(hasLine(host.doc, {0, 0}, {3, 0}));
    CHECK(hasLine(host.doc, {7, 0}, {10, 0}));
}

TEST_CASE("PRZERWIJPUNKT splits a line in two", "[tools][edit]") {
    FakeHost host;
    addLine(host, 0, 0, 10, 0);
    auto tool = started(ToolKind::BreakAtPoint, host);
    tool->onPoint(host, {6.0, 0.0});
    tool->onPoint(host, {4.0, 0.0});
    CHECK(hasLine(host.doc, {0, 0}, {4, 0}));
    CHECK(hasLine(host.doc, {4, 0}, {10, 0}));
}

TEST_CASE("JOIN (POLACZ) joins the selected lines that meet", "[tools][edit]") {
    FakeHost host;
    host.selected = {addLine(host, 0, 0, 5, 0), addLine(host, 5, 0, 10, 0)};
    auto tool = makeTool(ToolKind::Join);
    REQUIRE(tool);
    CHECK(tool->requiresSelection());
    tool->start(host);
    CHECK(tool->isFinished());
    CHECK(host.doc.entityCount() == 1);
    CHECK(hasLine(host.doc, {0, 0}, {10, 0}));
    CHECK(host.selected.empty());
}

TEST_CASE("LINIA takes back its last segment and closes", "[tools][line]") {
    FakeHost host;
    auto tool = started(ToolKind::Line, host);
    CHECK_FALSE(tool->onKeyword(host, "U")); // nothing to take back
    tool->onPoint(host, {0.0, 0.0});
    tool->onPoint(host, {10.0, 0.0});
    CHECK_FALSE(tool->onKeyword(host, "C")); // one line cannot be closed
    tool->onPoint(host, {10.0, 10.0});
    CHECK(host.prompts.back() == "LINIA Określ następny punkt lub [Zamknij (Z)/Cofaj (C)]:");
    REQUIRE(tool->onKeyword(host, "U"));
    CHECK(host.doc.entityCount() == 1);
    CHECK(geo::areClose(*tool->lastPoint(), {10.0, 0.0}));
    tool->onPoint(host, {5.0, 5.0});
    REQUIRE(tool->onKeyword(host, "C"));
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entityCount() == 3);
    CHECK(geo::areClose(geometryOf<geo::LineSegment>(host.doc.entities().back()).end, {0.0, 0.0}));
}
