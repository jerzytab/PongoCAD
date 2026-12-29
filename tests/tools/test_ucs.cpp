// UCS: coordinates typed and read in a moved and turned system.

#include "fake_host.hpp"

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/tools/EntityProperties.hpp>
#include <pongocad/core/geometry/Dimension.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Ucs.hpp>
#include <pongocad/core/snap/SnapEngine.hpp>
#include <pongocad/core/snap/Tracking.hpp>
#include <pongocad/tools/ToolInput.hpp>

#include <cmath>

using namespace pongocad::test;
using geo::Vec2;

namespace {

const double kHalf = std::sqrt(0.5);

model::Ucs system(double x, double y, double degrees) {
    return {{x, y}, geo::Angle::fromDegrees(degrees)};
}

void use(FakeHost& host, const model::Ucs& ucs) {
    host.doc.setUcsState({ucs, {}, {}});
}

bool typed(Tool& tool, FakeHost& host, std::string_view text, const Vec2& cursor = {1000, 0}) {
    return applyTypedInput(tool, host, text, cursor);
}

bool isAt(const model::Ucs& ucs, const Vec2& origin, double degrees) {
    return geo::areClose(ucs.origin, origin, 1e-9) && std::abs(ucs.angle.degrees() - degrees) < 1e-9;
}

} // namespace

TEST_CASE("Points go to the UCS and back", "[tools][ucs]") {
    const auto ucs = system(100, 50, 30);
    CHECK(geo::areClose(ucs.fromWorld(ucs.toWorld({7, -3})), {7, -3}, 1e-9));
    CHECK(geo::areClose(system(100, 50, 90).toWorld({10, 0}), {100, 60}, 1e-9));
    CHECK(model::Ucs{}.isWorld());
    CHECK_FALSE(ucs.isWorld());
}

TEST_CASE("Typed coordinates are of the UCS", "[tools][ucs]") {
    FakeHost host;
    use(host, system(100, 50, 90));
    const auto tool = started(ToolKind::Line, host);
    REQUIRE(typed(*tool, host, "10,0"));
    CHECK(geo::areClose(*tool->lastPoint(), {100, 60}, 1e-9));
    REQUIRE(typed(*tool, host, "@5,0"));
    CHECK(geo::areClose(*tool->lastPoint(), {100, 65}, 1e-9));
    REQUIRE(typed(*tool, host, "@5<90"));
    CHECK(geo::areClose(*tool->lastPoint(), {95, 65}, 1e-9));
    REQUIRE(typed(*tool, host, "*1,2"));
    CHECK(geo::areClose(*tool->lastPoint(), {1, 2}, 1e-9));
    REQUIRE(typed(*tool, host, "@*3,0"));
    CHECK(geo::areClose(*tool->lastPoint(), {4, 2}, 1e-9));
    REQUIRE(typed(*tool, host, "@*3<90"));
    CHECK(geo::areClose(*tool->lastPoint(), {4, 5}, 1e-9));
}

TEST_CASE("A rectangle has the typed size along the UCS", "[tools][ucs]") {
    FakeHost host;
    use(host, system(0, 0, 45));
    const auto tool = started(ToolKind::Rectangle, host);
    REQUIRE(typed(*tool, host, "0,0"));
    const auto labels = tool->preview(host.doc, {}, {0, 100}).labels;
    REQUIRE(labels.size() == 2);
    CHECK(labels[0].text == labels[1].text);
    REQUIRE(typed(*tool, host, "100,50"));
    const auto& outline = geometryOf<geo::Polyline>(host.doc.entities()[0]);
    REQUIRE(outline.vertices.size() == 4);
    CHECK(std::abs(outline.vertices[0].position.distanceTo(outline.vertices[1].position) - 100.0) < 1e-9);
    CHECK(std::abs(outline.vertices[1].position.distanceTo(outline.vertices[2].position) - 50.0) < 1e-9);
    CHECK(geo::areClose(outline.vertices[1].position, {100 * kHalf, 100 * kHalf}, 1e-9));
}

TEST_CASE("Rows and columns of an array follow the UCS", "[tools][ucs]") {
    FakeHost host;
    use(host, system(5, 5, 90));
    host.selected = {host.doc.addEntity(geo::Circle{{0, 0}, 1})};
    host.toolSettings.arrayColumns = 2;
    host.toolSettings.arrayRows = 1;
    const auto tool = started(ToolKind::Array, host);
    REQUIRE(tool->onKeyword(host, "R"));
    tool->finish(host);
    tool->finish(host);
    REQUIRE(typed(*tool, host, "10"));
    REQUIRE(host.doc.entityCount() == 2);
    CHECK(geo::areClose(geometryOf<geo::Circle>(host.doc.entities()[1]).center, {0, 10}, 1e-9));
}

TEST_CASE("ID and DIST tell coordinates of the UCS", "[tools][ucs]") {
    FakeHost host;
    use(host, system(100, 50, 90));
    started(ToolKind::PointCoordinates, host)->onPoint(host, {100, 60});
    CHECK(host.prompts.back().contains("X = 10"));
    const auto tool = started(ToolKind::Distance, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {0, 7});
    CHECK(host.prompts.back().contains("X = 7"));
}

TEST_CASE("Typed directions are counted from the X axis of the UCS", "[tools][ucs]") {
    FakeHost host;
    use(host, system(0, 0, 30));
    const auto tool = started(ToolKind::ConstructionLine, host);
    REQUIRE(tool->onKeyword(host, "A"));
    REQUIRE(typed(*tool, host, "15"));
    tool->onPoint(host, {0, 0});
    REQUIRE(host.doc.entityCount() == 1);
    CHECK(geo::areClose(geometryOf<geo::ConstructionLine>(host.doc.entities()[0]).direction, {kHalf, kHalf}, 1e-9));
    CHECK(model::formatDirection(host.doc, geo::Angle::fromDegrees(45).radians()) == model::formatDirection(host.doc.units(), geo::Angle::fromDegrees(15).radians()));
}

TEST_CASE("UCS takes an origin and a point of the X axis", "[tools][ucs]") {
    FakeHost host;
    auto tool = started(ToolKind::Ucs, host);
    tool->onPoint(host, {10, 20});
    CHECK_FALSE(tool->preview(host.doc, {}, {10, 25}).shapes.empty());
    tool->onPoint(host, {10, 25});
    CHECK(tool->isFinished());
    CHECK(isAt(host.doc.ucs(), {10, 20}, 90));

    SECTION("the next one is given in the current one") {
        tool = started(ToolKind::Ucs, host);
        REQUIRE(typed(*tool, host, "5,0"));
        tool->finish(host);
        CHECK(isAt(host.doc.ucs(), {10, 25}, 90));
    }
    SECTION("previous, world and undo") {
        started(ToolKind::UcsWorld, host);
        CHECK(host.doc.ucs().isWorld());
        started(ToolKind::UcsPrevious, host);
        CHECK(isAt(host.doc.ucs(), {10, 20}, 90));
        started(ToolKind::UcsPrevious, host);
        CHECK(host.doc.ucs().isWorld());
        started(ToolKind::UcsPrevious, host); // none left
        CHECK(host.doc.ucs().isWorld());
        host.undoLast();
        CHECK(isAt(host.doc.ucs(), {10, 20}, 90));
    }
    SECTION("Enter goes back to the world") {
        started(ToolKind::Ucs, host)->finish(host);
        CHECK(host.doc.ucs().isWorld());
    }
    SECTION("rotation adds to the angle") {
        tool = started(ToolKind::UcsRotate, host);
        REQUIRE(typed(*tool, host, "-60"));
        CHECK(isAt(host.doc.ucs(), {10, 20}, 30));
    }
    SECTION("a point shows the direction of one axis from the origin") {
        started(ToolKind::UcsAxisX, host)->onPoint(host, {5, 20});
        CHECK(isAt(host.doc.ucs(), {10, 20}, 180));
        started(ToolKind::UcsAxisY, host)->onPoint(host, {10, 500});
        CHECK(isAt(host.doc.ucs(), {10, 20}, 0));
    }
    SECTION("level with the view") {
        started(ToolKind::UcsView, host);
        CHECK(isAt(host.doc.ucs(), {10, 20}, 0));
    }
}

TEST_CASE("UCS lies on an object", "[tools][ucs]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0, 0}, {0, 100}});
    host.doc.addEntity(geo::Polyline::makeRectangle({200, 0}, {300, 50}));
    host.doc.addEntity(geo::Hatch{});
    auto tool = started(ToolKind::UcsObject, host);
    tool->onPoint(host, {50, 50});
    CHECK_FALSE(tool->isFinished()); // nothing there
    tool->onPoint(host, {0, 90});
    CHECK(isAt(host.doc.ucs(), {0, 100}, 270));

    tool = started(ToolKind::UcsObject, host);
    tool->onPoint(host, {300, 10}); // the right side, near the lower corner
    CHECK(isAt(host.doc.ucs(), {300, 0}, 90));
    CHECK_FALSE(model::ucsOf(geo::Hatch{}, {}).has_value());
}

TEST_CASE("Systems are saved under names", "[tools][ucs]") {
    model::UcsState state{system(1, 2, 30), {}, {}};
    CHECK(state.nameOfCurrent().empty());
    state = state.savedAs("Hala");
    CHECK(state.nameOfCurrent() == "Hala");
    state = state.changedTo({});
    CHECK(state.nameOfCurrent().empty());
    REQUIRE(state.named.size() == 1);
    state = state.savedAs("HALA"); // the same name
    REQUIRE(state.named.size() == 1);
    CHECK(state.named[0].ucs.isWorld());
}

TEST_CASE("Sheets have only the world system", "[tools][ucs]") {
    FakeHost host;
    use(host, system(1, 2, 3));
    const auto layout = host.doc.makeLayout();
    host.doc.setLayouts({layout});
    host.doc.setCurrentSpace(layout.id);
    CHECK(host.doc.ucs().isWorld());
    CHECK(started(ToolKind::UcsWorld, host)->isFinished());
    host.doc.setCurrentSpace({});
    CHECK_FALSE(host.doc.ucs().isWorld());
}

TEST_CASE("Tracking and the grid follow the UCS", "[tools][ucs][snap]") {
    namespace snap = pongocad::core::snap;
    const std::vector<snap::TrackedPoint> points{{{0, 0}, {}}};
    snap::TrackingOptions options;
    options.axisDegrees = 45.0;
    const auto hit = snap::findTracking(points, {10.1, 9.9}, 0.5, options);
    REQUIRE(hit);
    CHECK(geo::areClose(hit->point, {10, 10}, 1e-9));

    model::Document doc;
    doc.setUcsState({system(3, 0, 45), {}, {}});
    snap::SnapEngine engine;
    engine.setSettings({.gridSnapEnabled = true});
    const auto snapped = engine.findBestSnap(doc, {3 + 10 * kHalf + 0.1, 10 * kHalf}, 1.0, std::nullopt, 10.0);
    CHECK(geo::areClose(snapped.point, {3 + 10 * kHalf, 10 * kHalf}, 1e-9));
}

TEST_CASE("Linear dimensions lie along the UCS and read from its X axis", "[tools][ucs]") {
    FakeHost host;
    use(host, system(0, 0, 30));
    const auto turn = geo::Angle::fromDegrees(30);
    const auto at = [&](double x, double y) { return geo::Vec2{x, y}.rotated(turn); };
    const auto measured = [&](geo::Vec2 from, geo::Vec2 to, geo::Vec2 line) {
        const auto tool = started(ToolKind::DimLinear, host);
        tool->onPoint(host, from);
        tool->onPoint(host, to);
        tool->onPoint(host, line);
        return geometryOf<geo::Dimension>(host.doc.entities().back());
    };
    const auto level = measured(at(0, 0), at(100, 40), at(50, 80));
    CHECK(geo::isClose(level.value(), 100.0, 1e-9));
    CHECK(geo::isClose(level.parts().text.rotation.degrees(), 30.0, 1e-9));
    const auto upright = measured(at(0, 0), at(100, 40), at(150, 20));
    CHECK(geo::isClose(upright.value(), 40.0, 1e-9));
    CHECK(geo::isClose(upright.parts().text.rotation.degrees(), 120.0, 1e-9)); // from the left, not from the right

    const auto tool = started(ToolKind::DimLinear, host);
    tool->onPoint(host, at(0, 0));
    tool->onPoint(host, at(100, 40));
    REQUIRE(tool->onKeyword(host, "V"));
    tool->onPoint(host, at(50, 80));
    CHECK(geo::isClose(geometryOf<geo::Dimension>(host.doc.entities().back()).value(), 40.0, 1e-9));
}

TEST_CASE("Texts, tables, leaders, hatches and blocks are upright in the UCS", "[tools][ucs]") {
    FakeHost host;
    use(host, system(10, 20, 30));
    SECTION("text") {
        const auto tool = started(ToolKind::TextSingle, host);
        tool->onPoint(host, {0, 0});
        REQUIRE(typed(*tool, host, "5"));
        CHECK(host.prompts.back().contains("<" + model::formatDirection(host.doc.units(), 0.0) + ">"));
        tool->finish(host);
        tool->onText(host, "A");
        CHECK(geo::isClose(geometryOf<geo::Text>(host.doc.entities()[0]).rotation.degrees(), 30.0, 1e-9));
    }
    SECTION("text in a frame") {
        const auto tool = started(ToolKind::TextMultiline, host);
        tool->onPoint(host, {0, 0});
        REQUIRE(tool->onKeyword(host, "R"));
        CHECK(host.prompts.back().contains("<" + model::formatDirection(host.doc.units(), 0.0) + ">"));
        tool->finish(host);
        tool->onPoint(host, geo::Vec2{50, -20}.rotated(geo::Angle::fromDegrees(30)));
        REQUIRE(host.opened.size() == 1);
        CHECK(geo::isClose(host.opened[0].rotation.degrees(), 30.0, 1e-9));
        CHECK(geo::isClose(host.opened[0].columnWidth, 50.0, 1e-9));
    }
    SECTION("table") {
        host.toolSettings.table = std::make_shared<geo::Table>(geo::Table::make(2, 2, 20, 8));
        started(ToolKind::Table, host)->onPoint(host, {0, 0});
        CHECK(geo::isClose(geometryOf<geo::Table>(host.doc.entities()[0]).rotation.degrees(), 30.0, 1e-9));
    }
    SECTION("hatch") {
        host.toolSettings.hatchPattern = "ANSI31";
        host.selected = {host.doc.addEntity(geo::Circle{{0, 0}, 50})};
        started(ToolKind::Hatch, host);
        REQUIRE(host.doc.entityCount() == 2);
        const auto& hatch = geometryOf<geo::Hatch>(host.doc.entities()[1]);
        CHECK(geo::isClose(hatch.rotation.degrees(), 30.0, 1e-9));
        CHECK(geo::areClose(hatch.origin, {10, 20}));
        const auto tool = started(ToolKind::Hatch, host);
        REQUIRE(tool->onKeyword(host, "A"));
        REQUIRE(typed(*tool, host, "45")); // of the UCS
        CHECK(geo::isClose(host.toolSettings.hatchRotation, 45.0, 1e-9));
    }
    SECTION("a block made and inserted in one system looks the same") {
        const geo::LineSegment line{{10, 20}, geo::Vec2{10, 20} + geo::Vec2{100, 0}.rotated(geo::Angle::fromDegrees(30))};
        const auto id = host.doc.addEntity(line);
        pongocad::core::commands::BlockRequest request;
        request.name = "Dom";
        request.base = {10, 20};
        request.objects = {id};
        auto change = pongocad::core::commands::makeBlockCommand(host.doc, request);
        REQUIRE(change);
        host.execute(std::move(*change));
        const auto& inside = geometryOf<geo::LineSegment>(host.doc.findBlock("Dom")->entities[0]);
        CHECK(std::abs(inside.end.y - inside.start.y) < 1e-9);
        CHECK(geo::areClose(host.doc.entities()[0].boundingBox().max, line.end, 1e-9));

        host.toolSettings.insertBlock = "Dom";
        started(ToolKind::InsertBlock, host)->onPoint(host, {10, 20});
        CHECK(geo::areClose(host.doc.entities()[1].boundingBox().max, line.end, 1e-9));
    }
}

TEST_CASE("Properties and LIST show coordinates and directions of the UCS", "[tools][ucs]") {
    FakeHost host;
    use(host, system(100, 50, 90));
    const auto id = host.doc.addEntity(geo::LineSegment{{100, 60}, {80, 60}});
    const std::vector ids{id};
    const auto sheet = describeSelection(host.doc, ids);
    const auto shown = [&](std::string_view key) {
        const auto row = std::ranges::find(sheet.rows, key, &PropertyRow::key);
        REQUIRE(row != sheet.rows.end());
        return valueText(host.doc, *row);
    };
    const auto length = [&](double value) { return model::formatLength(host.doc.units(), value); };
    CHECK(shown("start.x") == length(10));
    CHECK(shown("start.y") == length(0));
    CHECK(shown("end.y") == length(20));
    CHECK(shown("delta.x") == length(0));
    CHECK(shown("angle") == model::formatDirection(host.doc.units(), geo::kHalfPi));

    auto change = makePropertyChange(host.doc, ids, "start.x", PropertyValue{15.0});
    REQUIRE(change);
    host.execute(std::move(change));
    CHECK(geo::areClose(geometryOf<geo::LineSegment>(host.doc.entities()[0]).start, {100, 65}, 1e-9));
    CHECK(geo::areClose(geometryOf<geo::LineSegment>(host.doc.entities()[0]).end, {80, 60}, 1e-9));

    geo::Polyline path;
    path.vertices = {geo::Vec2{100, 50}, geo::Vec2{100, 57}};
    host.selected = {host.doc.addEntity(path)};
    started(ToolKind::List, host);
    CHECK(host.toolSettings.listing.contains(length(7) + ", " + length(0)));
}
