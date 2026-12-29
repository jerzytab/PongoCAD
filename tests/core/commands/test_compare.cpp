#include <pongocad/core/commands/Compare.hpp>
#include <pongocad/core/model/Associations.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

using namespace pongocad::core;
namespace geo = pongocad::core::geometry;
using Catch::Approx;
using commands::Change;
using commands::compareDrawings;
using commands::Difference;

namespace {

geo::Text textOf(std::string content, geo::Vec2 at) {
    geo::Text text;
    text.content = std::move(content);
    text.position = at;
    return text;
}

model::Document plan() {
    model::Document document;
    document.addEntity(geo::LineSegment{{0, 0}, {100, 0}});
    document.addEntity(geo::LineSegment{{100, 0}, {100, 50}});
    document.addEntity(geo::Circle{{50, 25}, 10});
    document.addEntity(textOf("Salon", {20, 20}));
    return document;
}

/// The same drawing without the numbers of its objects, as from DXF: in another order.
model::Document renumbered(const model::Document& document) {
    auto out = document;
    out.clearEntities();
    for (auto it = document.entities().rbegin(); it != document.entities().rend(); ++it) {
        out.addEntity(it->geometry, it->layerId, it->color, it->linetype, it->lineweight, it->linetypeScale);
    }
    return out;
}

void change(model::Document& document, std::size_t index, model::EntityGeometry geometry) {
    auto entity = document.entities()[index];
    entity.geometry = std::move(geometry);
    document.updateEntity(entity);
}

/// Takes everything over and looks again; undo and redo must be exact.
void takeAll(model::Document& here, const model::Document& there) {
    const auto before = here;
    commands::UndoStack undo;
    const auto comparison = compareDrawings(here, there);
    undo.executeAndPush(commands::takeOver(here, comparison, comparison.changes), here);
    CHECK(compareDrawings(here, there).changes.empty());
    undo.undo(here);
    CHECK(compareDrawings(here, before).changes.empty());
    CHECK(here.layers() == before.layers());
    CHECK(here.linetypes().size() == before.linetypes().size());
    CHECK(here.blocks().size() == before.blocks().size());
    CHECK(here.textStyles() == before.textStyles());
    undo.redo(here);
    CHECK(compareDrawings(here, there).changes.empty());
}

} // namespace

TEST_CASE("Two same drawings have no differences", "[core][compare]") {
    const auto document = plan();
    CHECK(compareDrawings(document, document).changes.empty());
    CHECK(compareDrawings(document, renumbered(document)).changes.empty());
    CHECK(commands::takeOver(document, compareDrawings(document, document), {}) == nullptr);
}

TEST_CASE("Comparing finds what was added, changed and removed", "[core][compare]") {
    auto here = plan();
    auto there = plan();
    there.addEntity(geo::LineSegment{{0, 200}, {10, 200}});
    there.removeEntity(there.entities()[1].id);
    change(there, 1, geo::Circle{{57, 25}, 10});
    change(there, 2, textOf("Kuchnia", {20, 20}));

    for (const bool numbers : {true, false}) {
        INFO(numbers);
        const auto changes = compareDrawings(here, numbers ? there : renumbered(there)).changes;
        // Without numbers a moved circle is nobody's: it has no point in common with the old one.
        REQUIRE(changes.size() == (numbers ? 4 : 5));
        CHECK(changes.front().kind == Difference::Added);
        CHECK(changes.back().kind == Difference::Removed);
        const auto text = std::ranges::find_if(changes, [&](const Change& c) { return c.kind == Difference::Changed && c.shape; });
        REQUIRE(text != changes.end());
        CHECK(text->here == here.entities()[3].id);
    }
    const auto comparison = compareDrawings(here, there);
    CHECK(comparison.changes[1].moved == Approx(7.0));
    CHECK(comparison.changes[1].area.width() == Approx(27.0)); // with where it was
    takeAll(here, there);
}

TEST_CASE("New objects with the same number are not one object", "[core][compare]") {
    auto here = plan();
    auto there = plan();
    const auto mine = here.addEntity(geo::LineSegment{{0, 300}, {10, 300}});
    REQUIRE(there.addEntity(geo::LineSegment{{500, 0}, {500, 70}}) == mine);
    const auto comparison = compareDrawings(here, there);
    REQUIRE(comparison.changes.size() == 2);
    CHECK(comparison.changes[0].kind == Difference::Added);
    CHECK(comparison.changes[1].kind == Difference::Removed);

    // Only the new one: mine stays beside it.
    commands::UndoStack undo;
    undo.executeAndPush(commands::takeOver(here, comparison, std::span{comparison.changes}.first(1)), here);
    CHECK(here.entityCount() == 6);
    CHECK(here.findEntity(mine) != nullptr);
}

TEST_CASE("A lengthened line without a number is the same line", "[core][compare]") {
    const auto here = plan();
    auto there = plan();
    change(there, 0, geo::LineSegment{{-30, 0}, {100, 0}});
    const auto changes = compareDrawings(here, renumbered(there)).changes;
    REQUIRE(changes.size() == 1);
    CHECK(changes[0].kind == Difference::Changed);
    CHECK(changes[0].here == here.entities()[0].id);
}

TEST_CASE("Layers, looks and blocks come with what is taken over", "[core][compare]") {
    auto here = plan();
    auto there = plan();
    const auto dashes = there.defineLinetype("OWN", "", std::vector{5.0, -2.0});
    const auto layer = there.addLayer("Meble", model::ColorRgb{10, 200, 30});
    auto looks = *there.findLayer(layer);
    looks.linetype = dashes;
    there.updateLayer(looks);
    auto moved = there.entities()[2];
    moved.layerId = layer;
    there.updateEntity(moved);
    auto red = there.entities()[0];
    red.color = model::ColorRgb{255, 0, 0};
    there.updateEntity(red);
    model::Entity part;
    part.geometry = geo::Circle{{0, 0}, 2};
    const auto block = model::makeBlock("Stół", {}, {part});
    there.addEntity(model::Insert{block, {30, 30}});

    const auto changes = compareDrawings(here, there).changes;
    REQUIRE(changes.size() == 3);
    CHECK(changes[1].look);
    CHECK_FALSE(changes[1].layer);
    CHECK(changes[2].layer);
    CHECK_FALSE(changes[2].shape);
    takeAll(here, there);
    REQUIRE(here.findLayerByName("Meble") != nullptr);
    CHECK(here.findLinetype(here.findLayerByName("Meble")->linetype)->name == "OWN");
    CHECK(here.findBlock("Stół") != nullptr);
}

TEST_CASE("Drawings in other units are compared in the units of this one", "[core][compare]") {
    auto here = plan();
    auto units = here.units();
    units.insertUnit = 4; // millimetres
    here.setUnits(units);
    auto there = here;
    units.insertUnit = 5; // centimetres
    there.setUnits(units);
    std::vector<model::Entity> all{here.entities().begin(), here.entities().end()};
    for (auto& entity : all) {
        entity.geometry = model::scaleGeometry(entity.geometry, {}, 0.1);
        there.updateEntity(entity);
    }
    CHECK(compareDrawings(here, there).changes.empty());
}

TEST_CASE("Objects on locked layers are shown but left alone", "[core][compare]") {
    auto here = plan();
    auto there = plan();
    change(there, 2, geo::Circle{{50, 25}, 12});
    auto layer = here.layers().front();
    layer.locked = true;
    here.updateLayer(layer);
    const auto comparison = compareDrawings(here, there);
    REQUIRE(comparison.changes.size() == 1);
    CHECK(comparison.changes[0].locked);
    CHECK(commands::takeOver(here, comparison, comparison.changes) == nullptr);
}

TEST_CASE("Sheets are compared by their names", "[core][compare]") {
    auto here = plan();
    auto there = plan();
    auto sheet = here.makeLayout();
    sheet.name = "A";
    here.setLayouts({sheet});
    auto other = sheet;
    other.id = model::SpaceId{sheet.id.value + 7};
    auto alone = sheet;
    alone.name = "B";
    there.setLayouts({alone, other});
    there.setCurrentSpace(other.id);
    there.addEntity(textOf("Skala 1:50", {5, 5}));
    there.setCurrentSpace(alone.id);
    there.addEntity(textOf("Nie ma", {5, 5}));
    there.setCurrentSpace({});

    const auto comparison = compareDrawings(here, there);
    REQUIRE(comparison.changes.size() == 1);
    CHECK(comparison.changes[0].space == sheet.id);
    CHECK(comparison.sheets == std::vector<std::string>{"B"});
    takeAll(here, there);
}

TEST_CASE("Layers and blocks that differ are named", "[core][compare]") {
    auto here = plan();
    auto there = plan();
    model::Entity part;
    part.geometry = geo::Circle{{0, 0}, 2};
    REQUIRE(here.defineBlock(model::makeBlock("Stół", {}, {part})));
    CHECK(compareDrawings(here, here).blocks.empty());
    part.geometry = geo::Circle{{0, 0}, 3};
    REQUIRE(there.defineBlock(model::makeBlock("Stół", {}, {part})));
    auto layer = there.layers().front();
    layer.color = {1, 2, 3};
    there.updateLayer(layer);
    const auto comparison = compareDrawings(here, there);
    CHECK(comparison.changes.empty());
    CHECK(comparison.blocks == std::vector<std::string>{"Stół"});
    CHECK(comparison.layers == std::vector{here.layers().front().name});
}

TEST_CASE("A dimension taken over follows the lines of this drawing", "[core][compare]") {
    auto here = plan();
    auto there = plan();
    here.addEntity(geo::Point{{-5, -5}}); // so that the numbers differ
    geo::Dimension dimension;
    dimension.first = {0, 0};
    dimension.second = {100, 0};
    dimension.linePoint = {50, -20};
    dimension.style = there.currentDimensionStyle();
    const auto id = there.addEntity(dimension);
    there.setLinks(id, model::linksOf(there, *there.findEntity(id)));
    REQUIRE(there.findEntity(id)->links);

    commands::UndoStack undo;
    const auto comparison = compareDrawings(here, there);
    REQUIRE(comparison.changes.front().kind == Difference::Added);
    undo.executeAndPush(commands::takeOver(here, comparison, std::span{comparison.changes}.first(1)), here);
    auto line = here.entities()[0];
    line.geometry = geo::LineSegment{{0, 0}, {120, 0}};
    undo.executeAndPush(std::make_unique<commands::ModifyEntitiesCommand>(std::vector{here.entities()[0]}, std::vector{line}), here);
    CHECK(std::get<geo::Dimension>(here.entities().back().geometry).value() == Approx(120.0));
}

TEST_CASE("Large drawings are compared quickly", "[core][compare]") {
    model::Document here;
    for (int i = 0; i < 20'000; ++i) {
        here.addEntity(geo::LineSegment{{i * 3.0, 0}, {i * 3.0, 50}});
    }
    auto there = renumbered(here);
    there.addEntity(geo::Circle{{0, 0}, 1});
    CHECK(compareDrawings(here, there).changes.size() == 1);
}
