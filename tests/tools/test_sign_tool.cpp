#include "fake_host.hpp"

#include <microcad/core/commands/Paste.hpp>
#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>

using namespace microcad::test;
using microcad::core::commands::copyOfObjects;

namespace {

model::Entity part(model::EntityGeometry geometry, model::LinetypeId linetype = {}) {
    model::Entity out;
    out.geometry = std::move(geometry);
    out.layerId = model::LayerId{1};
    out.linetype = linetype;
    return out;
}

geo::Polyline polyline(std::vector<geo::Vec2> points, bool closed) {
    geo::Polyline out;
    out.closed = closed;
    for (const auto& p : points) {
        out.vertices.emplace_back(p, 0.0);
    }
    return out;
}

/// A sign on a layer of its own, as the Library gives it.
InsertSource sign(model::SignKind kind, std::vector<model::Entity> parts, model::Document& doc) {
    const auto layer = doc.addLayer("ZNAK", {0, 128, 0});
    model::BlockTraits traits;
    traits.sign = kind;
    const auto id = doc.addEntity(model::Insert{model::makeBlock("Znak", {}, std::move(parts), traits), {}, 1.0, 1.0, {}}, layer);
    return {std::make_shared<const model::Document>(copyOfObjects(doc, std::array{id})), 0.5};
}

} // namespace

TEST_CASE("A line sign gives the line its look and stays ready", "[tools][signs]") {
    FakeHost host;
    host.doc.setLineSettings({{}, {}, 2.0});
    model::Document library;
    const auto fence = library.defineLinetype(
        "PLOT", "", geo::LinePattern{.dashes = {10.0}, .marks = {{.at = 5.0, .strokes = {{{0.0, 0.0}, {0.0, -1.0}}}}}}
    );
    host.toolSettings.insertSource = sign(
        model::SignKind::Line,
        {part(polyline({{0, 0}, {30, 0}}, false), fence), part(polyline({{0, -4}, {30, -4}}, false))}, library
    );
    auto tool = makeTool(ToolKind::DrawSign);
    tool->start(host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {100, 0});
    tool->onPoint(host, {100, 50});
    tool->finish(host);
    CHECK_FALSE(tool->isFinished());

    REQUIRE(host.doc.entityCount() == 2);
    const auto& line = host.doc.entities()[0];
    CHECK(host.doc.findLayer(line.layerId)->name == "ZNAK");
    const auto& linetype = host.doc.resolveEntityLinetype(line);
    CHECK(linetype.name == "PLOT");
    CHECK(linetype.pattern.marks.size() == 1);
    CHECK(geo::isClose(line.linetypeScale, 0.25)); // times 2 in the whole drawing
    const auto& beside = std::get<geo::Polyline>(host.doc.entities()[1].geometry);
    CHECK(geo::areClose(beside.vertices.front().position, {0, -2})); // the right side
    CHECK(geo::areClose(beside.vertices.back().position, {102, 50}));

    tool->onPoint(host, {0, 100});
    tool->onPoint(host, {10, 100});
    tool->cancel(host); // keeps the line
    CHECK(tool->isFinished());
    CHECK(host.doc.entityCount() == 4);
    host.undo.undo(host.doc);
    host.undo.undo(host.doc);
    CHECK(host.doc.entityCount() == 0);
    CHECK(host.doc.findLayerByName("ZNAK") == nullptr);
}

TEST_CASE("An area sign closes the outline, fills it and marks its middle", "[tools][signs]") {
    FakeHost host;
    model::Document library;
    const auto sample = polyline({{0, 0}, {20, 0}, {20, 10}, {0, 10}}, true);
    geo::Hatch fill;
    fill.loops = {sample};
    fill.pattern = *geo::findHatchPattern("ANSI31");
    fill.origin = {2, 2};
    host.toolSettings.insertSource = sign(
        model::SignKind::AreaAlong,
        {part(sample), part(fill), part(polyline({{1, 1}, {19, 1}, {19, 9}, {1, 9}}, true)), part(geo::Circle{{10, 5}, 2.0})}, library
    );
    auto tool = makeTool(ToolKind::DrawSign);
    tool->start(host);
    // Clockwise, beginning upwards; the shape of an L, whose centre of mass is outside.
    for (const auto& p : std::to_array<geo::Vec2>({{0, 0}, {0, 100}, {100, 100}, {100, 90}, {10, 90}, {10, 0}})) {
        tool->onPoint(host, p);
    }
    tool->finish(host);
    REQUIRE(host.doc.entityCount() == 4);
    // The hatch lies beneath the lines, which were drawn first.
    const auto first = *std::ranges::find_if(host.doc.entities(), [](const auto& e) { return std::holds_alternative<geo::Polyline>(e.geometry); });
    const auto outline = std::get<geo::Polyline>(first.geometry);
    CHECK(outline.closed);
    geo::Hatch filled;
    geo::Polyline inner;
    geo::Circle middle;
    for (const auto& entity : host.doc.entities()) {
        if (const auto* hatch = std::get_if<geo::Hatch>(&entity.geometry)) {
            filled = *hatch;
            REQUIRE(entity.links != nullptr);
            CHECK(entity.links->boundary == std::vector{first.id});
        } else if (const auto* circle = std::get_if<geo::Circle>(&entity.geometry)) {
            middle = *circle;
        } else if (entity.id != first.id) {
            inner = std::get<geo::Polyline>(entity.geometry);
        }
    }
    CHECK(geo::isClose(filled.scale, 0.5));
    CHECK(geo::isClose(filled.rotation.degrees(), 90.0));
    CHECK(geo::areClose(filled.origin, {-1, 1}));
    CHECK(geo::isClose(std::abs(geo::signedArea(outline)) - std::abs(geo::signedArea(inner)), 200 - 1.0, 1e-6)); // 0.5 inside
    CHECK(geo::isClose(middle.radius, 1.0));
    CHECK(geo::isInsideLoops(std::array{outline}, middle.center));

    // Two points are no outline.
    tool->onPoint(host, {200, 0});
    tool->onPoint(host, {210, 0});
    tool->finish(host);
    CHECK(host.doc.entityCount() == 4);
    CHECK(host.prompts.back().contains("trzech"));
    tool->cancel(host);
    CHECK(tool->isFinished());
    CHECK(host.doc.entityCount() == 4);
}

TEST_CASE("A sign takes a text of one's own", "[tools][signs][linetext]") {
    FakeHost host;
    model::Document library;
    const auto water = library.defineLinetype("w", "", geo::LinePattern{.dashes = {46.0, -4.0}, .marks = {{.at = 48.0, .text = "w", .height = 1.5}}});
    host.toolSettings.insertSource = sign(model::SignKind::Line, {part(polyline({{0, 0}, {60, 0}}, false), water)}, library);
    auto tool = makeTool(ToolKind::DrawSign);
    tool->start(host);
    CHECK(host.prompts.back().contains("[Opis (O)]"));
    REQUIRE(tool->onKeyword(host, "O"));
    CHECK(tool->wantsText());
    CHECK(host.prompts.back().contains("<w>"));
    tool->onText(host, "w100");
    CHECK_FALSE(tool->wantsText());
    for (int i = 0; i < 2; ++i) { // the next one too
        tool->onPoint(host, {0, 10.0 * i});
        tool->onPoint(host, {90, 10.0 * i});
        tool->finish(host);
    }
    // Enter keeps the text.
    REQUIRE(tool->onKeyword(host, "O"));
    CHECK(host.prompts.back().contains("<w100>"));
    tool->finish(host);
    CHECK_FALSE(tool->isFinished());
    tool->onPoint(host, {0, 30});
    CHECK_FALSE(tool->onKeyword(host, "O")); // only between signs
    tool->cancel(host);
    REQUIRE(host.doc.entityCount() == 2);
    CHECK(host.doc.resolveEntityLinetype(host.doc.entities()[0]).name == "w100");
    CHECK(host.doc.entities()[0].linetype == host.doc.entities()[1].linetype);
}

TEST_CASE("The text in the middle of an area sign stays there", "[tools][signs][linetext]") {
    FakeHost host;
    model::Document library;
    const geo::Text letter{{9, 4}, 2.0, geo::Angle{}, "m"};
    host.toolSettings.insertSource = sign(
        model::SignKind::Area, {part(polyline({{0, 0}, {20, 0}, {20, 10}, {0, 10}}, true)), part(letter)}, library
    );
    auto tool = makeTool(ToolKind::DrawSign);
    tool->start(host);
    REQUIRE(tool->onKeyword(host, "O"));
    tool->onText(host, "m12");
    for (const auto& p : std::to_array<geo::Vec2>({{0, 0}, {40, 0}, {40, 30}, {0, 30}})) {
        tool->onPoint(host, p);
    }
    tool->finish(host);
    REQUIRE(host.doc.entityCount() == 2);
    const auto text = std::get<geo::Text>(host.doc.entities()[1].geometry);
    CHECK(text.content == "m12");
    const auto was = (letter.boundingBox().min + letter.boundingBox().max) / 2.0 - geo::Vec2{10, 5};
    CHECK(geo::areClose((text.boundingBox().min + text.boundingBox().max) / 2.0, geo::Vec2{20, 15} + was * 0.5, 1e-6));
}
