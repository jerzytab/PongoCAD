// SPLINEDIT, SETBYLAYER, SCALETEXT, JUSTIFYTEXT, MLEADERALIGN and CHSPACE.

#include "fake_host.hpp"

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Layout.hpp>

#include <catch2/generators/catch_generators.hpp>

#include <array>

using namespace microcad::test;

namespace {

const std::array kPoints{geo::Vec2{0, 0}, geo::Vec2{100, 50}, geo::Vec2{200, 0}, geo::Vec2{300, 50}};

geo::Spline curveOf(const FakeHost& host, model::EntityId id) {
    return geometryOf<geo::Spline>(*host.doc.findEntity(id));
}

geo::Text textAt(geo::Vec2 position, double height, const char* words = "Pokój") {
    geo::Text text;
    text.position = position;
    text.height = height;
    text.setContent(words);
    return text;
}

/// A sheet with a viewport at 1:50 in its middle; it is the current space.
model::EntityId sheetWithView(FakeHost& host) {
    host.doc.setLayouts({host.doc.makeLayout()});
    host.doc.setCurrentSpace(host.doc.layouts().front().id);
    model::SheetView view;
    view.center = {150, 100};
    view.width = 200;
    view.height = 100;
    view.viewCenter = {5000, 4000};
    view.scale = 0.02;
    return host.doc.addEntity(view);
}

/// Sees everything of the model through its viewport.
class SheetHost final : public FakeHost {
public:
    std::optional<ViewPick> through;
    [[nodiscard]] std::optional<ViewPick> pickThroughView(const geo::Vec2& /*sheetPoint*/) const override { return through; }
};

} // namespace

TEST_CASE("SPLINEDIT closes, opens and reverses a curve", "[tools][modify]") {
    FakeHost host;
    const auto id = host.doc.addEntity(*geo::Spline::throughPoints(kPoints, false));
    host.selected = {id};
    const auto tool = started(ToolKind::SplineEdit, host);
    REQUIRE(tool->onKeyword(host, "C"));
    CHECK(curveOf(host, id).closed);
    CHECK(curveOf(host, id).fitPoints.size() == 4);
    REQUIRE(tool->onKeyword(host, "O"));
    CHECK_FALSE(curveOf(host, id).closed);
    REQUIRE(tool->onKeyword(host, "R"));
    CHECK(geo::areClose(curveOf(host, id).startPoint(), {300, 50}));
    REQUIRE(tool->onKeyword(host, "U"));
    CHECK(geo::areClose(curveOf(host, id).startPoint(), {0, 0}));
    tool->finish(host);
    CHECK(tool->isFinished());
}

TEST_CASE("SPLINEDIT adds, moves and deletes the points of a curve", "[tools][modify]") {
    const bool byFit = GENERATE(true, false);
    FakeHost host;
    const auto id = host.doc.addEntity(byFit ? *geo::Spline::throughPoints(kPoints, false) : *geo::Spline::fromControls(kPoints, false));
    host.selected = {id};
    const auto tool = started(ToolKind::SplineEdit, host);
    REQUIRE(tool->onKeyword(host, "A"));
    tool->onPoint(host, {150, 60});
    REQUIRE(curveOf(host, id).gripPoints().size() == 5);
    CHECK(geo::areClose(curveOf(host, id).gripPoints()[2], {150, 60}));
    tool->onPoint(host, {400, 0}); // past the end
    REQUIRE(curveOf(host, id).gripPoints().size() == 6);
    CHECK(geo::areClose(curveOf(host, id).endPoint(), {400, 0}));
    tool->finish(host);
    REQUIRE(tool->onKeyword(host, "M"));
    tool->onPoint(host, {395, 3});
    tool->onPoint(host, {500, 100});
    CHECK(geo::areClose(curveOf(host, id).endPoint(), {500, 100}));
    tool->finish(host);
    REQUIRE(tool->onKeyword(host, "D"));
    tool->onPoint(host, {151, 60});
    CHECK(curveOf(host, id).gripPoints().size() == 5);
    CHECK(curveOf(host, id).fitPoints.empty() != byFit);
}

TEST_CASE("SPLINEDIT keeps the exact shape of an ellipse", "[tools][modify]") {
    FakeHost host;
    const auto curve = geo::Spline::fromEllipse({{0, 0}, {100, 0}, 0.5});
    const auto id = host.doc.addEntity(curve);
    host.selected = {id};
    const auto tool = started(ToolKind::SplineEdit, host);
    CHECK(tool->onKeyword(host, "A"));
    tool->onPoint(host, {50, 50});
    CHECK(curveOf(host, id).controls.size() == curve.controls.size());
    CHECK_FALSE(host.undo.canUndo());
}

TEST_CASE("SPLINEDIT makes a polyline of arcs", "[tools][modify]") {
    FakeHost host;
    const auto curve = *geo::Spline::throughPoints(kPoints, false);
    const auto id = host.doc.addEntity(curve);
    const auto tool = started(ToolKind::SplineEdit, host);
    tool->onPoint(host, {100, 50});
    REQUIRE(tool->onKeyword(host, "P"));
    CHECK(tool->isFinished());
    const auto& line = geometryOf<geo::Polyline>(*host.doc.findEntity(id));
    CHECK(line.distanceToPoint(curve.pointAt(0.3 * curve.endParam())) < 0.1);
    CHECK(geo::areClose(line.vertices.back().position, {300, 50}));
}

TEST_CASE("SETBYLAYER leaves looks to the layer", "[tools][modify]") {
    FakeHost host;
    model::Entity entity = *host.doc.findEntity(host.doc.addEntity(geo::LineSegment{{0, 0}, {10, 0}}));
    entity.color = model::ColorRgb{255, 0, 0, false};
    entity.linetype = host.doc.linetypes().back().id;
    entity.lineweight = model::Lineweight{50};
    host.doc.updateEntity(entity);
    host.selected = {entity.id};
    CHECK(started(ToolKind::SetByLayer, host)->isFinished());
    const auto* after = host.doc.findEntity(entity.id);
    CHECK(after->color.byLayer);
    CHECK(after->linetype == model::LinetypeId::byLayer());
    CHECK(after->lineweight == model::Lineweight::byLayer());
    host.undoLast();
    CHECK_FALSE(host.doc.findEntity(entity.id)->color.byLayer);
}

TEST_CASE("SCALETEXT gives texts one height in their places", "[tools][modify]") {
    FakeHost host;
    const auto a = host.doc.addEntity(textAt({0, 0}, 2.5));
    const auto b = host.doc.addEntity(textAt({100, 40}, 10));
    const auto line = host.doc.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    host.selected = {a, b, line};
    const auto text = [&](model::EntityId id) { return geometryOf<geo::Text>(*host.doc.findEntity(id)); };
    SECTION("a height") {
        const auto tool = started(ToolKind::ScaleText, host);
        CHECK(tool->onNumber(host, 0.0, {}));
        CHECK_FALSE(tool->isFinished());
        CHECK(tool->onNumber(host, 5.0, {}));
        CHECK(tool->isFinished());
        CHECK(geo::isClose(text(a).height, 5));
        CHECK(geo::isClose(text(b).height, 5));
        CHECK(geo::areClose(text(b).position, {100, 40}));
    }
    SECTION("a factor") {
        const auto tool = started(ToolKind::ScaleText, host);
        CHECK(tool->onKeyword(host, "F"));
        CHECK(tool->onNumber(host, 2.0, {}));
        CHECK(geo::isClose(text(a).height, 5));
        CHECK(geo::isClose(text(b).height, 20));
    }
    SECTION("the height of another text") {
        host.selected = {a};
        const auto tool = started(ToolKind::ScaleText, host);
        CHECK(tool->onKeyword(host, "M"));
        tool->onPoint(host, {101, 41});
        CHECK(geo::isClose(text(a).height, 10));
    }
}

TEST_CASE("JUSTIFYTEXT moves the point a text hangs on, not the text", "[tools][modify]") {
    FakeHost host;
    auto turned = textAt({30, 20}, 5, "Pokój\ndzienny");
    turned.rotation = geo::Angle::fromDegrees(30);
    const auto id = host.doc.addEntity(turned);
    host.selected = {id};
    const auto tool = started(ToolKind::JustifyText, host);
    CHECK_FALSE(tool->onKeyword(host, "X"));
    CHECK(tool->onKeyword(host, "MC"));
    const auto& after = geometryOf<geo::Text>(*host.doc.findEntity(id));
    CHECK(after.alignH == geo::TextAlignH::Center);
    CHECK(after.alignV == geo::TextAlignV::Middle);
    for (std::size_t i = 0; i < 4; ++i) {
        CHECK(geo::areClose(after.corners()[i], turned.corners()[i], 1e-6));
    }
}

TEST_CASE("MLEADERALIGN puts the texts of leaders in one line", "[tools][modify]") {
    FakeHost host;
    const auto add = [&](geo::Vec2 arrow, geo::Vec2 end) {
        geo::Leader leader;
        leader.points = {arrow, end};
        leader.text = "Uwaga";
        return host.doc.addEntity(leader);
    };
    const auto a = add({0, 0}, {50, 30});
    const auto b = add({0, 100}, {70, 120});
    host.selected = {a, b};
    const auto tool = started(ToolKind::AlignLeaders, host);
    tool->onPoint(host, {50, 30});
    tool->onPoint(host, {50, 300});
    CHECK(tool->isFinished());
    const auto points = [&](model::EntityId id) { return geometryOf<geo::Leader>(*host.doc.findEntity(id)).points; };
    CHECK(geo::areClose(points(a).back(), {50, 30}));
    CHECK(geo::areClose(points(b).back(), {50, 120}));
    CHECK(geo::areClose(points(b).front(), {0, 100}));
}

TEST_CASE("CHSPACE moves selected objects of a sheet into the model", "[tools][modify][space]") {
    SheetHost host;
    sheetWithView(host);
    const auto line = host.doc.addEntity(geo::LineSegment{{150, 100}, {170, 100}});
    const auto text = host.doc.addEntity(textAt({150, 110}, 2.5));
    geo::Dimension d;
    d.first = {150, 100};
    d.second = {170, 100};
    d.linePoint = {150, 90};
    d.viewFactor = 50; // measured through the viewport
    const auto dimension = host.doc.addEntity(d);
    const auto look = geometryOf<geo::Dimension>(*host.doc.findEntity(dimension)).parts();
    host.selected = {line, text, dimension};
    CHECK(started(ToolKind::ChangeSpace, host)->isFinished());

    const auto* moved = host.doc.findEntity(line);
    CHECK(moved->space.isModel());
    CHECK(geo::areClose(geometryOf<geo::LineSegment>(*moved).start, {5000, 4000}));
    CHECK(geo::areClose(geometryOf<geo::LineSegment>(*moved).end, {6000, 4000}));
    CHECK(geo::isClose(geometryOf<geo::Text>(*host.doc.findEntity(text)).height, 125));
    const auto inModel = geometryOf<geo::Dimension>(*host.doc.findEntity(dimension));
    CHECK(geo::isClose(inModel.viewFactor, 1));
    CHECK(geo::isClose(inModel.parts().text.height, look.text.height * 50)); // the same on paper
    CHECK(inModel.parts().text.content == look.text.content);
    host.undoLast();
    CHECK_FALSE(host.doc.findEntity(line)->space.isModel());
}

TEST_CASE("CHSPACE brings an object clicked in a viewport to the sheet and back", "[tools][modify][space]") {
    SheetHost host;
    const auto view = sheetWithView(host);
    const auto sheet = host.doc.currentSpace();
    host.doc.setCurrentSpace(model::SpaceId::model());
    auto text = textAt({5000, 4000}, 125);
    const auto id = host.doc.addEntity(text);
    host.doc.setCurrentSpace(sheet);
    host.through = ViewPick{view, id};
    const auto tool = started(ToolKind::ChangeSpace, host);
    tool->onPoint(host, {20, 20});
    REQUIRE(host.doc.findEntity(id)->space == sheet);
    CHECK(geo::areClose(geometryOf<geo::Text>(*host.doc.findEntity(id)).position, {150, 100}));
    CHECK(geo::isClose(geometryOf<geo::Text>(*host.doc.findEntity(id)).height, 2.5));
    host.through.reset();
    tool->onPoint(host, {150, 100});
    REQUIRE(host.doc.findEntity(id)->space.isModel());
    CHECK(geo::areClose(geometryOf<geo::Text>(*host.doc.findEntity(id)).position, text.position, 1e-6));
}

TEST_CASE("CHSPACE gives annotative objects the scale of the viewport", "[tools][modify][space]") {
    SheetHost host;
    sheetWithView(host);
    auto text = textAt({150, 100}, 3.5);
    text.annotation.setScales({1.0});
    const auto id = host.doc.addEntity(text);
    host.selected = {id};
    started(ToolKind::ChangeSpace, host);
    const auto& moved = geometryOf<geo::Text>(*host.doc.findEntity(id));
    REQUIRE(moved.annotation.scales.size() == 1);
    CHECK(geo::isClose(moved.annotation.scales.front(), 0.02));
    CHECK(geo::isClose(moved.height, 175));
}

TEST_CASE("CHSPACE works only on a sheet", "[tools][modify][space]") {
    FakeHost host;
    host.selected = {host.doc.addEntity(textAt({0, 0}, 5))};
    CHECK(started(ToolKind::ChangeSpace, host)->isFinished());
    CHECK_FALSE(host.undo.canUndo());
}
