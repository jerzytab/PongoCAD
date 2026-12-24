// MLINE, MLEDIT and what the rest of the program does with multilines.

#include "fake_host.hpp"

#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/MultilineEdit.hpp>
#include <microcad/tools/EntityProperties.hpp>

#include <algorithm>
#include <optional>

using namespace microcad::test;
using model::MultilineJoint;
using microcad::tools::MultilineEdit;

namespace {

/// 10 wide, its middle on the points.
model::Multiline line(std::vector<geo::Vec2> points) {
    model::Multiline out;
    out.points = std::move(points);
    out.scale = 10.0;
    out.align = model::MultilineAlign::Zero;
    return out;
}

bool hasSegment(const model::Multiline& drawn, const geo::Vec2& a, const geo::Vec2& b) {
    return std::ranges::any_of(drawn.pieces().lines, [&](const auto& piece) {
        const auto* s = std::get_if<geo::LineSegment>(&piece.shape);
        return s != nullptr && ((geo::areClose(s->start, a, 1e-6) && geo::areClose(s->end, b, 1e-6))
                                || (geo::areClose(s->start, b, 1e-6) && geo::areClose(s->end, a, 1e-6)));
    });
}

model::Multiline shapeOf(const FakeHost& host, model::EntityId id) {
    return geometryOf<model::Multiline>(*host.doc.findEntity(id));
}

} // namespace

TEST_CASE("MLINE draws with a scale, justification and style", "[tools][multiline]") {
    FakeHost host;
    const auto tool = started(ToolKind::Multiline, host);
    CHECK(tool->onKeyword(host, "S"));
    CHECK_FALSE(tool->onNumber(host, 0.0, {}));
    CHECK(tool->onNumber(host, 10.0, {}));
    CHECK(tool->onKeyword(host, "J"));
    CHECK(tool->onKeyword(host, "B"));
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {100, 0});
    tool->onPoint(host, {100, 80});
    tool->finish(host);
    CHECK(tool->isFinished());
    REQUIRE(host.doc.entities().size() == 1);
    const auto drawn = geometryOf<model::Multiline>(host.doc.entities().front());
    // The bottom line runs through the points, the other one turns inside.
    CHECK(hasSegment(drawn, {0, 0}, {100, 0}));
    CHECK(hasSegment(drawn, {0, 10}, {90, 10}));
    CHECK(hasSegment(drawn, {90, 10}, {90, 80}));
    CHECK(host.settings().multilineScale == 10.0);

    const auto closed = started(ToolKind::Multiline, host); // remembers how it was drawn
    closed->onPoint(host, {0, 0});
    closed->onPoint(host, {100, 0});
    CHECK_FALSE(closed->onKeyword(host, "C"));
    closed->onPoint(host, {100, 100});
    CHECK(closed->onKeyword(host, "C"));
    CHECK(geometryOf<model::Multiline>(host.doc.entities().back()).closed);
}

TEST_CASE("MLINE takes a style by name", "[tools][multiline]") {
    FakeHost host;
    model::MultilineStyles styles = host.doc.multilineStyles();
    styles.styles.push_back({.name = "Wall", .elements = {{1.0}, {0.0}, {-1.0}}});
    host.doc.setMultilineStyles(styles);
    const auto tool = started(ToolKind::Multiline, host);
    CHECK(tool->onKeyword(host, "ST"));
    CHECK(tool->wantsText());
    tool->onText(host, "Nothing");
    CHECK(tool->wantsText());
    tool->onText(host, "wall");
    CHECK(host.doc.currentMultilineStyle().name == "Wall");
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {50, 0});
    tool->finish(host);
    CHECK(geometryOf<model::Multiline>(host.doc.entities().back()).pieces().lines.size() == 3);
}

TEST_CASE("The ends, joints and fill of a multiline follow its style", "[model][multiline]") {
    auto drawn = line({{0, 0}, {100, 0}, {100, 80}});
    drawn.style.start = {.line = true, .angle = 60.0};
    drawn.style.end = {.outerArc = true};
    drawn.style.joints = true;
    drawn.style.fill = model::ColorRgb{255, 0, 0};
    // As AutoCAD explodes it: the end leans by 5 / tan 60.
    CHECK(hasSegment(drawn, {2.8867513459, 5}, {-2.8867513459, -5}));
    CHECK(hasSegment(drawn, {95, 5}, {105, -5}));
    const auto pieces = drawn.pieces();
    CHECK(std::ranges::count_if(pieces.lines, [](const auto& p) { return std::holds_alternative<geo::Arc>(p.shape); }) == 1);
    CHECK(pieces.fill.size() == 2);
    CHECK(geo::isClose(drawn.boundingBox().max.y, 85.0, 1e-6)); // the round end

    // Each half looks like the line it comes from.
    drawn.style.elements[1].color = {255, 0, 0};
    CHECK(hasSegment(drawn, {2.8867513459, 5}, {0, 0}));
    CHECK(hasSegment(drawn, {0, 0}, {-2.8867513459, -5}));
    const auto halves = drawn.pieces();
    REQUIRE(halves.lines.size() == pieces.lines.size() + 3);
    CHECK(halves.lines.back().element == 0);
    CHECK(geo::areClose(std::get<geo::Arc>(halves.lines.back().shape).startPoint(), {100, 85}, 1e-6));
    // Gaps leave the fill whole, as in AutoCAD.
    CHECK(model::cutBetween(drawn, {20, 0}, {40, 0}, true).pieces().fill.size() == 2);
}

TEST_CASE("Crossing multilines are joined", "[model][multiline]") {
    const auto level = line({{0, 0}, {100, 0}});
    const auto upright = line({{50, -50}, {50, 50}});
    const auto closed = model::joined(level, {10, 0}, upright, {50, 40}, MultilineJoint::ClosedCross);
    REQUIRE(closed);
    CHECK(hasSegment(closed->first, {0, 5}, {45, 5}));
    CHECK(hasSegment(closed->first, {55, 5}, {100, 5}));
    CHECK(hasSegment(closed->second, {45, -50}, {45, 50}));

    const auto open = model::joined(level, {10, 0}, upright, {50, 40}, MultilineJoint::OpenCross);
    REQUIRE(open);
    CHECK(hasSegment(open->second, {45, -50}, {45, -5}));
    CHECK(hasSegment(open->second, {55, 5}, {55, 50}));

    const auto tee = model::joined(upright, {50, 40}, level, {10, 0}, MultilineJoint::OpenTee);
    REQUIRE(tee);
    CHECK(hasSegment(tee->first, {45, 5}, {45, 50}));
    CHECK(hasSegment(tee->second, {0, 5}, {45, 5}));
    CHECK(hasSegment(tee->second, {0, -5}, {100, -5}));

    const auto corner = model::joined(level, {10, 0}, upright, {50, 40}, MultilineJoint::Corner);
    REQUIRE(corner);
    CHECK(hasSegment(corner->first, {0, 5}, {45, 5}));
    CHECK(hasSegment(corner->first, {0, -5}, {55, -5}));
    CHECK(hasSegment(corner->second, {55, -5}, {55, 50}));

    CHECK_FALSE(model::joined(level, {10, 0}, line({{0, 50}, {100, 50}}), {10, 50}, MultilineJoint::OpenCross));
}

TEST_CASE("MLEDIT cuts, joins again and changes vertices", "[tools][multiline]") {
    FakeHost host;
    const auto id = host.doc.addEntity(line({{0, 0}, {100, 0}}));
    host.settings().multilineEdit = MultilineEdit::CutOne;
    {
        const auto tool = started(ToolKind::MultilineEdit, host);
        tool->onPoint(host, {40, 5});
        tool->onPoint(host, {60, 5});
    }
    CHECK(hasSegment(shapeOf(host, id), {0, 5}, {40, 5}));
    CHECK(hasSegment(shapeOf(host, id), {60, 5}, {100, 5}));
    CHECK(hasSegment(shapeOf(host, id), {0, -5}, {100, -5}));

    host.settings().multilineEdit = MultilineEdit::AddVertex;
    started(ToolKind::MultilineEdit, host)->onPoint(host, {50, 5});
    REQUIRE(shapeOf(host, id).points.size() == 3);
    CHECK(hasSegment(shapeOf(host, id), {0, 5}, {40, 5})); // the gap stays where it was
    CHECK(hasSegment(shapeOf(host, id), {60, 5}, {100, 5}));

    host.settings().multilineEdit = MultilineEdit::DeleteVertex;
    started(ToolKind::MultilineEdit, host)->onPoint(host, {52, 5});
    CHECK(shapeOf(host, id).points.size() == 2);
    started(ToolKind::MultilineEdit, host)->onPoint(host, {0, 5}); // too few would stay
    CHECK(shapeOf(host, id).points.size() == 2);

    host.settings().multilineEdit = MultilineEdit::CutAll;
    {
        const auto tool = started(ToolKind::MultilineEdit, host);
        tool->onPoint(host, {40, 5});
        tool->onPoint(host, {60, 5});
    }
    CHECK(hasSegment(shapeOf(host, id), {0, -5}, {40, -5}));
    host.settings().multilineEdit = MultilineEdit::Weld;
    {
        const auto tool = started(ToolKind::MultilineEdit, host);
        tool->onPoint(host, {30, 5});
        tool->onPoint(host, {70, 5});
    }
    CHECK(hasSegment(shapeOf(host, id), {0, 5}, {100, 5}));
    host.undoLast();
    CHECK_FALSE(hasSegment(shapeOf(host, id), {0, 5}, {100, 5}));
}

TEST_CASE("MLEDIT joins two multilines in one step", "[tools][multiline]") {
    FakeHost host;
    const auto level = host.doc.addEntity(line({{0, 0}, {100, 0}}));
    const auto upright = host.doc.addEntity(line({{50, -50}, {50, 50}}));
    host.settings().multilineEdit = MultilineEdit::MergedCross;
    const auto tool = started(ToolKind::MultilineEdit, host);
    tool->onPoint(host, {10, 5});
    tool->onPoint(host, {10, 5}); // the same one again: still waits
    tool->onPoint(host, {45, 40});
    CHECK_FALSE(shapeOf(host, level).cuts.empty());
    CHECK_FALSE(shapeOf(host, upright).cuts.empty());
    host.undoLast();
    CHECK(shapeOf(host, level).cuts.empty());
    CHECK(shapeOf(host, upright).cuts.empty());
}

TEST_CASE("Multilines are moved, scaled, mirrored and exploded", "[model][multiline]") {
    model::Document doc;
    auto shape = line({{0, 0}, {100, 0}});
    shape.align = model::MultilineAlign::Top;
    shape.style.elements[1].color = {255, 0, 0};
    shape = model::cutBetween(shape, {40, 0}, {60, 0}, false);

    const auto scaled = std::get<model::Multiline>(model::scaleGeometry(shape, {0, 0}, 2.0));
    CHECK(hasSegment(scaled, {0, 0}, {80, 0}));
    CHECK(hasSegment(scaled, {0, -20}, {200, -20}));
    const auto mirrored = std::get<model::Multiline>(model::mirrorGeometry(shape, {0, 0}, {1, 0}));
    CHECK(hasSegment(mirrored, {0, 0}, {40, 0}));
    CHECK(hasSegment(mirrored, {0, 10}, {100, 10}));

    const auto id = doc.addEntity(shape);
    doc.setMultilineStyles({{shape.style}, 0});
    const auto pieces = model::multilinePieces(*doc.findEntity(id), true);
    REQUIRE(pieces.size() == 3);
    CHECK(pieces.back().color == model::ColorRgb{255, 0, 0});
    CHECK(pieces.front().color.byLayer);
}

TEST_CASE("A multiline follows its style and knows when it is used", "[model][multiline]") {
    model::Document doc;
    const auto id = doc.addEntity(line({{0, 0}, {100, 0}}));
    CHECK(doc.isMultilineStyleUsed("Standard"));
    auto styles = doc.multilineStyles();
    styles.styles.front().elements.push_back({0.0});
    doc.setMultilineStyles(styles);
    CHECK(std::get<model::Multiline>(doc.findEntity(id)->geometry).pieces().lines.size() == 3);
}
