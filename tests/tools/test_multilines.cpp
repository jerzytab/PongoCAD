// MLINE, MLEDIT and what the rest of the program does with multilines.

#include "fake_host.hpp"

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/MultilineEdit.hpp>
#include <pongocad/tools/EntityProperties.hpp>

#include <pongocad/core/model/EditGeometry.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

using namespace pongocad::test;
using model::MultilineJoint;
using pongocad::tools::MultilineEdit;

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

namespace {

/// What is left of the first one of the objects, clicked at the point.
std::vector<model::Multiline> trimmedAt(FakeHost& host, const model::Multiline& target, const geo::Vec2& pick, ToolKind kind = ToolKind::Trim) {
    const auto id = host.doc.addEntity(target);
    std::vector<model::EntityId> others;
    for (const auto& e : host.doc.entities()) {
        if (e.id != id) {
            others.push_back(e.id);
        }
    }
    started(kind, host)->onPoint(host, pick);
    std::vector<model::Multiline> out;
    for (const auto& e : host.doc.entities()) {
        if (!std::ranges::contains(others, e.id)) {
            out.push_back(geometryOf<model::Multiline>(e));
        }
    }
    return out;
}

} // namespace

TEST_CASE("TRIM cuts a multiline between slanted and curved edges", "[tools][multiline][modify]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{20, -20}, {60, 20}}); // crosses the middle at 40
    host.doc.addEntity(geo::Circle{{100, 0}, 20});             // at 80 and 120
    const auto left = trimmedAt(host, line({{0, 0}, {200, 0}}), {60, 5});
    REQUIRE(left.size() == 2);
    CHECK(hasSegment(left[0], {0, 5}, {45, 5}));
    CHECK(hasSegment(left[0], {0, -5}, {35, -5}));
    const double rim = 100 - std::sqrt(400.0 - 25.0);
    CHECK(hasSegment(left[1], {rim, 5}, {200, 5}));
    CHECK(hasSegment(left[1], {rim, -5}, {200, -5}));

    // Clicked once more where nothing is to be cut.
    const auto again = model::trimGeometry(left[0], std::vector<model::EntityGeometry>{geo::LineSegment{{20, -20}, {60, 20}}}, {10, 5});
    CHECK_FALSE(again);
    host.undoLast();
    CHECK(host.doc.entityCount() == 3);
}

TEST_CASE("TRIM ends a multiline at the near side of another one", "[tools][multiline][modify]") {
    for (const bool inside : {false, true}) {
        FakeHost host;
        host.doc.addEntity(line({{50, -50}, {50, 50}}));
        const auto left = trimmedAt(host, line({{0, 0}, {100, 0}}), inside ? geo::Vec2{50, 5} : geo::Vec2{80, 5});
        REQUIRE(left.size() == (inside ? 2U : 1U));
        CHECK(hasSegment(left[0], {0, 5}, {45, 5}));
        CHECK(hasSegment(left[0], {0, -5}, {45, -5}));
        if (inside) {
            CHECK(hasSegment(left[1], {55, 5}, {100, 5}));
        }
    }
}

TEST_CASE("TRIM keeps gaps of a multiline and opens a closed one", "[tools][multiline][modify]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{40, -20}, {40, 20}});
    const auto gapped = model::cutBetween(line({{0, 0}, {100, 0}}), {60, 5}, {70, 5}, true);
    const auto left = trimmedAt(host, gapped, {20, 5});
    REQUIRE(left.size() == 1);
    CHECK(hasSegment(left[0], {40, 5}, {60, 5}));
    CHECK(hasSegment(left[0], {70, 5}, {100, 5}));

    for (const auto& pick : {geo::Vec2{45, 5}, geo::Vec2{100, 45}}) {
        FakeHost ring;
        ring.doc.addEntity(geo::LineSegment{{30, -20}, {30, 20}});
        ring.doc.addEntity(geo::LineSegment{{60, -20}, {60, 20}});
        auto frame = line({{0, 0}, {100, 0}, {100, 100}, {0, 100}});
        frame.closed = true;
        const auto rest = trimmedAt(ring, frame, pick);
        REQUIRE(rest.size() == 1);
        CHECK_FALSE(rest[0].closed);
        const bool between = pick.x == 45;
        CHECK(hasSegment(rest[0], {30, 5}, {60, 5}) != between);
        CHECK(hasSegment(rest[0], {60, 5}, {95, 5}) == between);
        CHECK(hasSegment(rest[0], {5, 5}, {30, 5}) == between);
        CHECK(hasSegment(rest[0], {5, 5}, {5, 95}) == between);
    }

    auto frame = line({{0, 0}, {100, 0}, {100, 100}, {0, 100}});
    frame.closed = true;
    const std::vector<model::EntityGeometry> one{geo::LineSegment{{30, -20}, {30, 20}}};
    CHECK_FALSE(model::trimGeometry(frame, one, {50, 5}));
}

TEST_CASE("EXTEND lengthens a multiline to an edge or to another multiline", "[tools][multiline][modify]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{130, -20}, {170, 20}}); // the middle meets it at 150
    host.doc.addEntity(line({{-50, -50}, {-50, 50}}));
    auto left = trimmedAt(host, line({{0, 0}, {100, 0}}), {90, 5}, ToolKind::Extend);
    REQUIRE(left.size() == 1);
    CHECK(hasSegment(left[0], {0, 5}, {155, 5}));
    CHECK(hasSegment(left[0], {0, -5}, {145, -5}));

    started(ToolKind::Extend, host)->onPoint(host, {10, 5});
    const auto both = geometryOf<model::Multiline>(host.doc.entities().back());
    CHECK(hasSegment(both, {-45, 5}, {155, 5}));
    CHECK(hasSegment(both, {-45, -5}, {145, -5}));
    // It is there already.
    CHECK_FALSE(model::extendGeometry(both, std::vector<model::EntityGeometry>{geo::LineSegment{{130, -20}, {170, 20}}}, {140, 5}));
}

TEST_CASE("OFFSET moves a multiline with its gaps", "[tools][multiline][modify]") {
    const auto wall = model::cutBetween(line({{0, 0}, {100, 0}, {100, 80}}), {40, 5}, {50, 5}, true);
    const auto moved = model::offsetObject(wall, 20, {50, 30});
    REQUIRE(moved.size() == 1);
    const auto& inner = std::get<model::Multiline>(moved.front());
    CHECK(hasSegment(inner, {0, 25}, {40, 25}));
    CHECK(hasSegment(inner, {50, 25}, {75, 25}));
    CHECK(hasSegment(inner, {75, 25}, {75, 80}));
    const auto outside = model::offsetObject(wall, 20, {50, -30});
    REQUIRE(outside.size() == 1);
    CHECK(hasSegment(std::get<model::Multiline>(outside.front()), {50, -25}, {125, -25}));

    // The short side has no room inside.
    const auto narrow = model::offsetObject(line({{0, 0}, {100, 0}, {100, 10}, {0, 10}}), 20, {50, -30});
    REQUIRE(narrow.size() == 1);
    CHECK(std::get<model::Multiline>(narrow.front()).points.size() == 4);
    for (const auto& part : model::offsetObject(line({{0, 0}, {100, 0}, {100, 10}, {200, 10}}), 20, {50, 30})) {
        CHECK(std::get<model::Multiline>(part).isValid());
    }

    FakeHost host;
    host.selected = {host.doc.addEntity(wall)};
    host.settings().offsetDistance = 20;
    started(ToolKind::Offset, host)->onPoint(host, {50, 30});
    CHECK(host.doc.entityCount() == 2);
}

TEST_CASE("The fill of a trimmed multiline ends at the edge", "[tools][multiline][modify]") {
    auto wall = line({{0, 0}, {200, 0}});
    wall.style.fill = model::ColorRgb{10, 20, 30};
    const std::vector<model::EntityGeometry> edges{geo::LineSegment{{80, -20}, {120, 20}}};
    for (const double pick : {50.0, 150.0}) {
        const auto left = model::trimGeometry(wall, edges, {pick, 5});
        REQUIRE(left);
        const auto fill = std::get<model::Multiline>(left->front()).pieces().fill;
        REQUIRE(fill.size() == 1);
        for (const auto& corner : {geo::Vec2{105, 5}, {95, -5}}) {
            CHECK(std::ranges::any_of(fill[0].vertices, [&](const auto& v) { return geo::areClose(v.position, corner, 1e-6); }));
        }
    }
}

TEST_CASE("BREAK takes a part out of a multiline", "[tools][multiline][modify]") {
    FakeHost host;
    const auto id = host.doc.addEntity(line({{0, 0}, {100, 0}, {100, 80}}));
    const auto tool = started(ToolKind::Break, host);
    tool->onPoint(host, {30, 5});
    tool->onPoint(host, {105, 40}); // round the corner
    REQUIRE(host.doc.entityCount() == 2);
    CHECK(host.doc.findEntity(id) != nullptr);
    const auto first = geometryOf<model::Multiline>(host.doc.entities()[0]);
    const auto second = geometryOf<model::Multiline>(host.doc.entities()[1]);
    CHECK(hasSegment(first, {0, 5}, {30, 5}));
    CHECK(hasSegment(first, {0, -5}, {30, -5}));
    CHECK(hasSegment(second, {95, 40}, {95, 80}));
    CHECK(hasSegment(second, {105, 40}, {105, 80}));
    host.undoLast();
    CHECK(host.doc.entityCount() == 1);

    const model::EntityGeometry whole = line({{0, 0}, {100, 0}});
    CHECK(model::breakGeometry(whole, {40, 0}, {40, 0})->size() == 2);
    CHECK_FALSE(model::breakGeometry(whole, {100, 0}, {100, 0}));
    CHECK_FALSE(model::breakGeometry(whole, {-5, 0}, {105, 0}));
    CHECK(model::breakGeometry(whole, {60, 0}, {120, 0})->size() == 1);

    auto frame = line({{0, 0}, {100, 0}, {100, 100}, {0, 100}});
    frame.closed = true;
    CHECK_FALSE(model::breakGeometry(frame, {40, 0}, {40, 0}));
    for (const bool backwards : {false, true}) {
        const geo::Vec2 a{backwards ? 60.0 : 30.0, 0};
        const geo::Vec2 b{backwards ? 30.0 : 60.0, 0};
        const auto rest = model::breakGeometry(frame, a, b);
        REQUIRE(rest);
        REQUIRE(rest->size() == 1);
        const auto& open = std::get<model::Multiline>(rest->front());
        CHECK_FALSE(open.closed);
        CHECK(hasSegment(open, {30, 5}, {60, 5}) == backwards);
        CHECK(hasSegment(open, {5, 5}, {5, 95}) != backwards);
    }
}

TEST_CASE("LENGTHEN moves an end of a multiline and keeps its shape", "[tools][multiline][modify]") {
    auto wall = line({{0, 0}, {100, 0}, {100, 80}});
    wall.style.start.line = wall.style.end.line = true;
    CHECK(geo::isClose(model::middleLength(wall), 180));
    const auto longer = std::get<model::Multiline>(*model::withLength(wall, 200, {105, 70}));
    CHECK(hasSegment(longer, {95, 5}, {95, 100}));
    CHECK(hasSegment(longer, {95, 100}, {105, 100})); // the cap
    const auto shorter = std::get<model::Multiline>(*model::withLength(wall, 60, {105, 70})); // past the corner
    CHECK(hasSegment(shorter, {0, 5}, {60, 5}));
    CHECK(hasSegment(shorter, {60, 5}, {60, -5}));
    const auto fromStart = std::get<model::Multiline>(*model::withLength(wall, 190, {10, 5}));
    CHECK(hasSegment(fromStart, {-10, 5}, {95, 5}));
    CHECK(hasSegment(fromStart, {-10, 5}, {-10, -5}));

    // An end left slanted by TRIM stays so.
    const std::vector<model::EntityGeometry> edge{geo::LineSegment{{130, -20}, {170, 20}}};
    const auto slanted = model::trimGeometry(line({{0, 0}, {200, 0}}), edge, {190, 5})->front();
    CHECK(geo::isClose(model::middleLength(std::get<model::Multiline>(slanted)), 150));
    for (const double by : {-50.0, 50.0}) {
        const auto moved = std::get<model::Multiline>(*model::withLength(slanted, 150 + by, {140, 0}));
        CHECK(hasSegment(moved, {0, 5}, {155 + by, 5}));
        CHECK(hasSegment(moved, {0, -5}, {145 + by, -5}));
    }

    // So does a slanted cap.
    auto cut = line({{0, 0}, {100, 0}});
    cut.style.start.angle = cut.style.end.angle = 45;
    const auto drawn = cut.pieces();
    for (const bool atStart : {false, true}) {
        for (const double by : {-30.0, 30.0}) {
            const auto moved = std::get<model::Multiline>(*model::withLength(cut, 100 + by, {atStart ? 5.0 : 95.0, 0}));
            for (const auto& piece : drawn.lines) {
                auto s = std::get<geo::LineSegment>(piece.shape);
                (atStart ? s.start.x : s.end.x) += atStart ? -by : by;
                CHECK(hasSegment(moved, s.start, s.end));
            }
        }
    }

    CHECK(hasSegment(std::get<model::Multiline>(*model::withEndAt(wall, {120, 130}, {105, 70})), {95, 5}, {95, 130}));
    CHECK(hasSegment(std::get<model::Multiline>(*model::withEndAt(wall, {50, 3}, {105, 70})), {0, 5}, {50, 5}));
    CHECK_FALSE(model::withEndAt(wall, {-20, 0}, {105, 70}));
    CHECK_FALSE(model::withLength(wall, 0, {105, 70}));

    FakeHost host;
    host.doc.addEntity(wall);
    const auto tool = started(ToolKind::Lengthen, host);
    CHECK(tool->onKeyword(host, "DE"));
    CHECK(tool->onNumber(host, 20, {}));
    tool->onPoint(host, {105, 70});
    CHECK(hasSegment(geometryOf<model::Multiline>(host.doc.entities().front()), {95, 5}, {95, 100}));
}

TEST_CASE("FILLET with radius 0 makes a corner of multilines", "[tools][multiline][modify]") {
    FakeHost host;
    const auto a = host.doc.addEntity(line({{0, 0}, {80, 0}}));    // too short
    const auto b = host.doc.addEntity(line({{100, -30}, {100, 90}})); // too long
    host.settings().filletRadius = 5;
    const auto tool = started(ToolKind::Fillet, host);
    tool->onPoint(host, {10, 5});
    tool->onPoint(host, {105, 60});
    CHECK(geo::areClose(shapeOf(host, a).points.back(), {80, 0})); // it cannot be round
    CHECK(tool->onKeyword(host, "R"));
    CHECK(tool->onNumber(host, 0, {}));
    tool->onPoint(host, {10, 5});
    tool->onPoint(host, {105, 60});
    CHECK(tool->isFinished());
    CHECK(host.doc.entityCount() == 2);
    CHECK(hasSegment(shapeOf(host, a), {0, 5}, {95, 5}));
    CHECK(hasSegment(shapeOf(host, a), {0, -5}, {105, -5}));
    CHECK(hasSegment(shapeOf(host, b), {95, 5}, {95, 90}));
    CHECK(hasSegment(shapeOf(host, b), {105, -5}, {105, 90}));

    CHECK_FALSE(model::filletCurves(shapeOf(host, a), {10, 0}, geo::Circle{{50, 50}, 60}, {50, 110}, 0));
    CHECK_FALSE(model::filletCurves(shapeOf(host, a), {10, 0}, line({{0, 50}, {80, 50}}), {10, 50}, 0));
}

TEST_CASE("CHAMFER bends a multiline round the corner", "[tools][multiline][modify]") {
    FakeHost host;
    host.settings().chamferFirstDistance = 30;
    host.settings().chamferSecondDistance = 30;
    const double t = 5.0 * std::tan(geo::kPi / 8.0); // the mitre at 45 degrees
    // The same whichever way they were drawn.
    for (const bool firstBack : {false, true}) {
        for (const bool secondBack : {false, true}) {
            auto level = std::vector<geo::Vec2>{{0, 0}, {80, 0}};
            auto upright = std::vector<geo::Vec2>{{100, -30}, {100, 90}};
            if (firstBack) std::ranges::reverse(level);
            if (secondBack) std::ranges::reverse(upright);
            const auto a = host.doc.addEntity(line(level));
            const auto b = host.doc.addEntity(line(upright));
            const auto tool = started(ToolKind::Chamfer, host);
            tool->onPoint(host, {10, 5});
            tool->onPoint(host, {105, 60});
            CHECK(tool->isFinished());
            CHECK(host.doc.entityCount() == 2);
            CHECK(shapeOf(host, a).points.size() == 3);
            CHECK(hasSegment(shapeOf(host, a), {0, 5}, {70 - t, 5}));
            CHECK(hasSegment(shapeOf(host, a), {0, -5}, {70 + t, -5}));
            CHECK(hasSegment(shapeOf(host, a), {70 - t, 5}, {95, 30 + t}));
            CHECK(hasSegment(shapeOf(host, a), {70 + t, -5}, {105, 30 - t}));
            CHECK(hasSegment(shapeOf(host, b), {95, 30 + t}, {95, 90}));
            CHECK(hasSegment(shapeOf(host, b), {105, 30 - t}, {105, 90}));
            host.undoLast();
            host.doc.removeEntity(a);
            host.doc.removeEntity(b);
        }
    }

    // Gaps stay where they are, also when the segment before them is new.
    for (const bool back : {false, true}) {
        auto wall = line(back ? std::vector<geo::Vec2>{{100, 0}, {0, 0}} : std::vector<geo::Vec2>{{0, 0}, {100, 0}});
        wall.align = model::MultilineAlign::Top; // beside its points
        const double y = back ? 5 : -5;
        wall = model::cutBetween(wall, {20, y}, {40, y}, true);
        const auto edit = model::chamferCurves(wall, {10, y}, line({{100, 0}, {100, 90}}), {100, 60}, 20, 40);
        REQUIRE(edit);
        const auto& bent = std::get<model::Multiline>(edit->first);
        CHECK(hasSegment(bent, {0, 0}, {20, 0}));
        CHECK(hasSegment(bent, {0, 2 * y}, {20, 2 * y}));
        CHECK(std::ranges::none_of(bent.pieces().lines, [&](const auto& piece) {
            return std::visit([&](const auto& s) { return s.distanceToPoint({30, y}) < 9.0; }, piece.shape);
        }));
        CHECK(bent.distanceToPoint({80, y}) < 5.0);
    }

    const auto level = line({{0, 0}, {100, 0}});
    const auto upright = line({{100, 0}, {100, 90}});
    const auto chamfer = [&](double one, double two) { return model::chamferCurves(level, {10, 0}, upright, {100, 60}, one, two); };
    CHECK(chamfer(0, 0));
    CHECK(chamfer(20, 0));
    CHECK_FALSE(chamfer(-1, 5));
    CHECK_FALSE(chamfer(120, 20));
    CHECK_FALSE(chamfer(20, 120));
    CHECK_FALSE(chamfer(2, 2)); // no room for the inner line
    CHECK_FALSE(model::chamferCurves(level, {10, 0}, line({{0, 50}, {80, 50}}), {10, 50}, 5, 5));
}

TEST_CASE("Multilines with different numbers of lines close their corner", "[tools][multiline]") {
    auto three = line({{0, 0}, {80, 0}});
    three.style.elements = {{0.5}, {0.1}, {-0.5}};
    const auto corner = model::joined(three, {10, 0}, line({{100, 0}, {100, 90}}), {100, 60}, MultilineJoint::Corner);
    REQUIRE(corner);
    CHECK(hasSegment(corner->first, {0, 5}, {95, 5}));
    CHECK(hasSegment(corner->first, {0, 1}, {99, 1})); // on the diagonal
    CHECK(hasSegment(corner->first, {0, -5}, {105, -5}));
    CHECK(hasSegment(corner->second, {95, 5}, {95, 90}));
    CHECK(hasSegment(corner->second, {105, -5}, {105, 90}));
}

TEST_CASE("A multiline makes a corner with a line", "[tools][multiline][modify]") {
    const model::EntityGeometry wall = line({{0, 0}, {80, 0}});
    const model::EntityGeometry edge = geo::LineSegment{{100, 90}, {100, 20}};
    for (const bool lineFirst : {false, true}) {
        const auto corner = lineFirst ? model::filletCurves(edge, {100, 60}, wall, {10, 0}, 0) : model::filletCurves(wall, {10, 0}, edge, {100, 60}, 0);
        REQUIRE(corner);
        const auto& drawn = std::get<model::Multiline>(lineFirst ? corner->second : corner->first);
        const auto& closing = std::get<geo::LineSegment>(lineFirst ? corner->first : corner->second);
        CHECK(hasSegment(drawn, {0, 5}, {100, 5}));
        CHECK(hasSegment(drawn, {0, -5}, {100, -5}));
        CHECK(geo::areClose(closing.start, {100, 90}));
        CHECK(geo::areClose(closing.end, {100, -5})); // it closes the end
    }
    CHECK_FALSE(model::filletCurves(wall, {10, 0}, edge, {100, 60}, 5));

    // The first distance is that of the object clicked first.
    const auto bevel = model::chamferCurves(edge, {100, 60}, wall, {10, 0}, 40, 20);
    REQUIRE(bevel);
    const auto& bent = std::get<model::Multiline>(bevel->second);
    REQUIRE(bent.points.size() == 3);
    CHECK(geo::areClose(bent.points[1], {80, 0}, 1e-6));
    const auto& rest = std::get<geo::LineSegment>(bevel->first);
    CHECK(geo::areClose(rest.start, {100, 90}));
    CHECK(rest.end.y < 40.0); // up to the farther side
    CHECK(bent.distanceToPoint(rest.end) < 1e-6);
}
