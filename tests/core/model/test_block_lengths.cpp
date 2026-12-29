#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/commands/Paste.hpp>
#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Document.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <optional>
#include <variant>
#include <vector>

using namespace pongocad::core;
using Catch::Approx;
using geometry::Vec2;

namespace {

model::Entity entity(model::EntityGeometry geometry) {
    model::Entity out;
    out.geometry = std::move(geometry);
    out.layerId = model::LayerId{1};
    return out;
}

/// A window 100 by 50 with a bar in the middle: the width actions its right
/// side and takes the bar half the way, the height its top.
model::BlockTraits windowTraits() {
    model::BlockParameter width{"Width", {0, 0}, {100, 0}};
    width.actions = {{{{90, -10}, {110, 60}}, 1.0, false}, {{{45, -10}, {55, 60}}, 0.5, false}};
    model::BlockParameter height{"Height", {0, 0}, {0, 50}};
    height.actions = {{{{-10, 40}, {110, 60}}, 1.0, false}};
    model::BlockTraits traits;
    traits.behavior.parameters = {width, height};
    return traits;
}

model::BlockPtr window() {
    geometry::Polyline frame{{{{0, 0}}, {{100, 0}}, {{100, 50}}, {{0, 50}}}, true};
    return model::makeBlock(
        "Window", {}, {entity(frame), entity(geometry::LineSegment{{50, 0}, {50, 50}}), entity(geometry::Circle{{95, 45}, 2})}, windowTraits()
    );
}

const geometry::Polyline& frameOf(const model::BlockDefinition& block) {
    return std::get<geometry::Polyline>(block.entities.at(0).geometry);
}

bool near(const Vec2& a, const Vec2& b) { return a.distanceTo(b) < 1e-9; }

const model::Insert& insertIn(const model::Document& doc, model::EntityId id) {
    return std::get<model::Insert>(doc.findEntity(id)->geometry);
}

} // namespace

TEST_CASE("A block is drawn with other lengths", "[model][blocks][lengths]") {
    const auto block = window();
    const auto wide = model::withLengths(block, {160, 80});
    REQUIRE(wide != block);
    CHECK(model::definitionOf(wide) == block);
    CHECK(wide->name == "Window");
    CHECK(near(frameOf(*wide).vertices[1].position, {160, 0}));
    CHECK(near(frameOf(*wide).vertices[2].position, {160, 80})); // in both frames, by where it was
    CHECK(near(frameOf(*wide).vertices[3].position, {0, 80}));
    const auto& bar = std::get<geometry::LineSegment>(wide->entities[1].geometry);
    CHECK(near(bar.start, {80, 0}));
    CHECK(near(bar.end, {80, 80}));
    const auto& knob = std::get<geometry::Circle>(wide->entities[2].geometry);
    CHECK(near(knob.center, {155, 75}));
    CHECK(knob.radius == Approx(2));

    // Counted from the drawing each time, and back to the definition itself.
    CHECK(near(frameOf(*model::withLengths(wide, {130})).vertices[2].position, {130, 50}));
    CHECK(model::withLengths(wide, {100, 50}) == block);
    CHECK(model::withLengths(wide, {160, 80}) == wide);
}

TEST_CASE("A length keeps to its limits, step and sizes", "[model][blocks][lengths]") {
    model::BlockParameter length{"Width", {0, 0}, {100, 0}};
    CHECK(length.allowed(37.5) == Approx(37.5));
    CHECK(length.allowed(-5) == Approx(100)); // nothing can have no length
    length.least = 60;
    length.most = 200;
    CHECK(length.allowed(10) == Approx(60));
    CHECK(length.allowed(900) == Approx(200));
    length.step = 30;
    CHECK(length.allowed(118) == Approx(130));
    CHECK(length.allowed(900) == Approx(190));
    CHECK(length.allowed(10) == Approx(70));
    length.sizes = {80, 120, 150};
    CHECK(length.allowed(112) == Approx(120));
    CHECK(length.allowed(104) == Approx(100));
    CHECK(length.allowed(9999) == Approx(150));
}

TEST_CASE("Grips change the lengths of one insert", "[model][blocks][lengths]") {
    model::Insert insert{window(), {10, 20}, 2.0, 2.0, geometry::Angle::fromDegrees(90)};
    const auto grips = model::computeGripPoints(insert);
    REQUIRE(grips.size() == 3);
    CHECK(near(grips[1], {10, 220}));
    CHECK(near(grips[2], {-90, 20}));
    const auto pulled = std::get<model::Insert>(model::applyGripMove(insert, 1, {33, 320})); // across it nothing counts
    CHECK(model::lengthOf(*pulled.block, 0) == Approx(150));
    CHECK(model::lengthOf(*pulled.block, 1) == Approx(50));
    CHECK(near(model::computeGripPoints(pulled)[1], {10, 320}));
    CHECK(near(pulled.position, insert.position));
    CHECK(near(std::get<model::Insert>(model::applyGripMove(pulled, 0, {0, 0})).position, {0, 0}));

    auto traits = windowTraits();
    traits.behavior.parameters[0].bothWays = true;
    traits.behavior.parameters[0].actions.push_back({{{-10, -10}, {10, 60}}, 1.0, true});
    const auto block = model::makeBlock("Both", {}, window()->entities, traits);
    const auto both = std::get<model::Insert>(model::applyGripMove(model::Insert{block, {}, 1, 1, {}}, 1, {120, 0}));
    CHECK(model::lengthOf(*both.block, 0) == Approx(140));
    CHECK(near(frameOf(*both.block).vertices[0].position, {-20, 0}));
    CHECK(near(frameOf(*both.block).vertices[2].position, {120, 50}));
    REQUIRE(model::computeGripPoints(both).size() == 4);
    CHECK(near(model::computeGripPoints(both)[2], {-20, 0}));
}

TEST_CASE("Inserts keep their lengths when the block changes", "[model][blocks][lengths]") {
    model::Document doc;
    const auto block = window();
    REQUIRE(doc.defineBlock(block));
    const auto own = doc.addEntity(model::Insert{model::withLengths(doc.findBlock("Window"), {160}), {}, 1, 1, {}}, model::LayerId{1});
    const auto plain = doc.addEntity(model::Insert{doc.findBlock("Window"), {}, 1, 1, {}}, model::LayerId{1});
    CHECK(doc.blocks().size() == 1);
    CHECK(model::lengthOf(*insertIn(doc, own).block, 0) == Approx(160));
    CHECK(insertIn(doc, plain).block == doc.findBlock("Window"));

    auto entities = window()->entities;
    entities.push_back(entity(geometry::LineSegment{{100, 0}, {100, 5}}));
    REQUIRE(doc.defineBlock(model::makeBlock("Window", {}, entities, windowTraits())));
    REQUIRE(insertIn(doc, own).block->entities.size() == 4);
    CHECK(near(std::get<geometry::LineSegment>(insertIn(doc, own).block->entities[3].geometry).start, {160, 0}));
    CHECK(insertIn(doc, own).block->original == doc.findBlock("Window"));

    REQUIRE(doc.renameBlock("Window", "Opening"));
    CHECK(insertIn(doc, own).blockName() == "Opening");
    CHECK(model::lengthOf(*insertIn(doc, own).block, 0) == Approx(160));

    // Without the length the insert is like the others.
    REQUIRE(doc.defineBlock(model::makeBlock("Opening", {}, entities)));
    CHECK(insertIn(doc, own).block == doc.findBlock("Opening"));
}

TEST_CASE("An insert with a length of its own brings the whole block", "[model][blocks][lengths]") {
    model::Document doc;
    const auto id = doc.addEntity(model::Insert{model::withLengths(window(), {160}), {}, 1, 1, {}}, model::LayerId{1});
    REQUIRE(doc.findBlock("Window"));
    CHECK(near(frameOf(*doc.findBlock("Window")).vertices[1].position, {100, 0}));
    CHECK(near(frameOf(*insertIn(doc, id).block).vertices[1].position, {160, 0}));

    model::Document other;
    commands::PasteCommand paste{std::make_shared<model::Document>(doc), {5, 5}, "PASTE"};
    paste.execute(other);
    REQUIRE(other.findBlock("Window"));
    CHECK(near(frameOf(*other.findBlock("Window")).vertices[1].position, {100, 0}));
    CHECK(model::lengthOf(*std::get<model::Insert>(other.entities().front().geometry).block, 0) == Approx(160));
}

TEST_CASE("The block editor edits lengths too", "[model][blocks][lengths]") {
    model::Document drawing;
    REQUIRE(drawing.defineBlock(model::makeBlock("Window", {10, 0}, window()->entities, windowTraits())));
    const auto id = drawing.addEntity(model::Insert{model::withLengths(drawing.findBlock("Window"), {160}), {}, 1, 1, {}}, model::LayerId{1});
    CHECK(drawing.blockBehavior() == nullptr);

    auto contents = commands::blockContents(drawing, *drawing.findBlock("Window"));
    REQUIRE(contents.blockBehavior() != nullptr);
    CHECK(near(contents.blockBehavior()->parameters.at(0).start, {-10, 0}));
    CHECK(near(contents.blockBehavior()->parameters.at(0).actions[0].frame.min, {80, -10}));

    commands::UndoStack undo;
    auto lengths = *contents.blockBehavior();
    lengths.parameters.pop_back();
    lengths.parameters[0].most = 150;
    undo.executeAndPush(std::make_unique<commands::SetBlockBehaviorCommand>(lengths, "BACTION"), contents);
    CHECK(contents.blockBehavior()->parameters.size() == 1);
    undo.undo(contents);
    CHECK(contents.blockBehavior()->parameters.size() == 2);
    undo.redo(contents);

    auto change = commands::applyBlockContents(drawing, contents, "Window");
    REQUIRE(change.has_value());
    undo.executeAndPush(std::move(*change), drawing);
    CHECK(drawing.findBlock("Window")->traits.behavior == lengths);
    CHECK(model::lengthOf(*insertIn(drawing, id).block, 0) == Approx(150));
    undo.undo(drawing);
    CHECK(model::lengthOf(*insertIn(drawing, id).block, 0) == Approx(160));
}
