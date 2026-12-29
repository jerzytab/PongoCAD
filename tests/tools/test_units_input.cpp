// UNITS at work: typed numbers, labels and pasting with clockwise grads from
// the North, as geodesists count, compared with AutoCAD 2027.

#include "fake_host.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/tools/EntityProperties.hpp>
#include <pongocad/tools/ToolInput.hpp>

#include <algorithm>
#include <cmath>

using namespace pongocad::test;
using geo::Vec2;

namespace {

const model::DrawingUnits kGeodetic{
    .angle = model::AngleFormat::Grads, .anglePrecision = 2, .clockwise = true, .zeroDirection = 90.0, .insertUnit = 6
};

FakeHost geodeticHost() {
    FakeHost host;
    host.doc.setUnits(kGeodetic);
    return host;
}

bool typed(Tool& tool, FakeHost& host, std::string_view text) {
    return applyTypedInput(tool, host, text, {1, 0});
}

double degrees(const geo::Angle& angle) {
    return angle.normalizedTwoPi().degrees();
}

} // namespace

TEST_CASE("A typed polar point follows the units", "[tools][units]") {
    auto host = geodeticHost();
    const auto tool = started(ToolKind::Line, host);
    REQUIRE(typed(*tool, host, "0,0"));
    REQUIRE(typed(*tool, host, "@10<50"));
    REQUIRE(host.doc.entityCount() == 1);
    const double half = 10.0 * std::sqrt(0.5);
    CHECK(geo::areClose(geometryOf<geo::LineSegment>(host.doc.entities()[0]).end, {half, half}, 1e-9));
    REQUIRE(typed(*tool, host, "@10<<180")); // degrees from the X axis
    CHECK(geo::areClose(geometryOf<geo::LineSegment>(host.doc.entities()[1]).end, {half - 10.0, half}, 1e-9));
    const auto labels = tool->preview(host.doc, {}, {half, half}).labels;
    CHECK(std::ranges::any_of(labels, [](const auto& l) { return l.text == "100.00g"; }));
}

TEST_CASE("A typed rotation follows the way round only", "[tools][units]") {
    auto host = geodeticHost();
    host.selected = {host.doc.addEntity(geo::LineSegment{{0, 0}, {10, 0}})};
    const auto tool = started(ToolKind::Rotate, host);
    tool->onPoint(host, {0, 0});
    REQUIRE(typed(*tool, host, "50"));
    const auto end = geometryOf<geo::LineSegment>(host.doc.entities()[0]).end;
    CHECK(geo::areClose(end, {10.0 * std::sqrt(0.5), -10.0 * std::sqrt(0.5)}, 1e-9));
    CHECK(std::ranges::any_of(host.prompts, [](const auto& p) { return p.contains("50.00g"); }));
}

TEST_CASE("A construction line at a typed angle", "[tools][units]") {
    auto host = geodeticHost();
    const auto tool = started(ToolKind::ConstructionLine, host);
    REQUIRE(tool->onKeyword(host, "A"));
    CHECK(host.prompts.back().contains("<100.00g>"));
    REQUIRE(typed(*tool, host, "50"));
    tool->onPoint(host, {1, 1});
    const auto& line = geometryOf<geo::ConstructionLine>(host.doc.entities().back());
    CHECK(geo::areClose(line.direction, {std::sqrt(0.5), std::sqrt(0.5)}, 1e-9));
}

TEST_CASE("Lengths typed in feet and inches", "[tools][units]") {
    FakeHost host;
    host.doc.setUnits({.length = model::LengthFormat::Architectural});
    const auto tool = started(ToolKind::Circle, host);
    REQUIRE(typed(*tool, host, "1',2'-6\""));
    REQUIRE(typed(*tool, host, "1/2"));
    const auto& circle = geometryOf<geo::Circle>(host.doc.entities().back());
    CHECK(geo::areClose(circle.center, {12, 30}));
    CHECK(geo::isClose(circle.radius, 0.5));
}

TEST_CASE("A direction for angle 0 is picked with two points", "[tools][units]") {
    FakeHost host;
    const auto tool = started(ToolKind::PickDirection, host);
    tool->onPoint(host, {5, 5});
    tool->onPoint(host, {5, 5}); // no direction
    CHECK_FALSE(tool->isFinished());
    tool->onPoint(host, {5, -5});
    CHECK(tool->isFinished());
    CHECK(geo::isClose(host.toolSettings.pickedDirection.value(), 1.5 * geo::kPi, 1e-12));
    CHECK(host.doc.entityCount() == 0);
}

TEST_CASE("Objects pasted from metres to millimetres keep their size", "[tools][units]") {
    auto metres = geodeticHost();
    metres.doc.addEntity(geo::Circle{{2, 3}, 1.5});
    FakeHost host;
    host.toolSettings.pasted = std::make_shared<const model::Document>(metres.doc);
    host.toolSettings.pastedBase = Vec2{2, 3};
    const auto tool = started(ToolKind::Paste, host);
    CHECK(std::ranges::any_of(host.prompts, [](const auto& p) { return p.contains("Metry na Milimetry (× 1000)"); }));
    tool->onPoint(host, {10, 20});
    REQUIRE(host.doc.entityCount() == 1);
    const auto& circle = geometryOf<geo::Circle>(host.doc.entities()[0]);
    CHECK(geo::areClose(circle.center, {10, 20}, 1e-9));
    CHECK(geo::isClose(circle.radius, 1500.0, 1e-9));
    CHECK(host.doc.units() == model::DrawingUnits{}); // the target keeps its own
}

TEST_CASE("Text, inserts and arrays read angles as AutoCAD does", "[tools][units]") {
    auto host = geodeticHost();
    SECTION("text: from the zero direction") {
        const auto tool = started(ToolKind::TextSingle, host);
        REQUIRE(typed(*tool, host, "0,0"));
        REQUIRE(typed(*tool, host, "2.5"));
        CHECK(tool->numberKind() == NumberKind::Direction);
        CHECK(host.prompts.back().contains("<100.00g>"));
    }
    SECTION("insert: the way round only") {
        model::Entity part;
        part.geometry = geo::LineSegment{{0, 0}, {1, 0}};
        host.doc.setBlocks({model::makeBlock("Znak", {}, {part})});
        host.toolSettings.insertBlock = "Znak";
        const auto tool = started(ToolKind::InsertBlock, host);
        REQUIRE(tool->onKeyword(host, "R"));
        CHECK(tool->numberKind() == NumberKind::Turn);
        REQUIRE(typed(*tool, host, "20"));
        tool->onPoint(host, {0, 0});
        REQUIRE(host.doc.entityCount() == 1);
        CHECK(geo::isClose(degrees(geometryOf<model::Insert>(host.doc.entities()[0]).rotation), 342.0, 1e-9));
    }
}
