// Several looks in one block: what an insert shows, and the block editor.

#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Document.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <string>
#include <variant>
#include <vector>

using namespace microcad::core;
using Catch::Approx;
using geometry::Vec2;

namespace {

constexpr std::uint32_t kTop = 1;
constexpr std::uint32_t kFront = 2;

model::Entity part(model::EntityGeometry geometry, std::uint32_t hiddenIn = 0) {
    model::Entity out;
    out.geometry = std::move(geometry);
    out.layerId = model::LayerId{1};
    out.hiddenIn = hiddenIn;
    return out;
}

/// A door: its width in both looks, a leaf from above and a frame from the front.
model::BlockPtr door() {
    model::BlockTraits traits;
    model::BlockParameter width{"Width", {0, 0}, {90, 0}};
    width.actions = {{{{80, -10}, {100, 300}}, 1.0, false}};
    traits.behavior.parameters = {width};
    traits.behavior.looks = {"View", {45, 250}, {{"Top", kTop}, {"Front", kFront}}};
    geometry::Text number;
    number.setContent("D1");
    number.attribute = geometry::AttributeDefinition{};
    return model::makeBlock("Door", {}, {
        part(geometry::LineSegment{{0, 0}, {90, 0}}), part(geometry::LineSegment{{0, 0}, {0, 90}}, kFront),
        part(geometry::LineSegment{{90, 0}, {90, 200}}, kTop), part(number, kTop),
    }, traits);
}

double heightOf(const model::BlockPtr& block) {
    return model::Insert{block, {}, 1, 1, {}}.boundingBox().height();
}

std::size_t partCount(const model::BlockPtr& block) {
    return model::partsOf(part(model::Insert{block, {}, 1, 1, {}})).size();
}

} // namespace

TEST_CASE("An insert shows the objects of one look", "[model][blocks][looks]") {
    const auto block = door();
    CHECK(block->entities.size() == 4); // all of them are kept
    CHECK(partCount(block) == 2);
    CHECK(heightOf(block) == Approx(90));
    CHECK(model::attributesOf(*block).empty());
    CHECK(model::explodeEntity(part(model::Insert{block, {}, 1, 1, {}})).size() == 2);

    const auto front = model::withLook(block, 1);
    CHECK(front->look == 1);
    CHECK(front->original == block);
    CHECK(front->entities.size() == 3);
    CHECK(heightOf(front) == Approx(200));
    CHECK(model::attributesOf(*front).size() == 1);
    CHECK(model::withLook(front, 0) == block);
    CHECK(model::withLook(front, 1) == front);
    CHECK(model::withLook(block, 7) == block);
}

TEST_CASE("Looks and lengths of an insert do not disturb each other", "[model][blocks][looks]") {
    const auto block = door();
    const auto wide = model::withLook(model::withLengths(block, {120}), 1);
    CHECK(wide->look == 1);
    CHECK(model::parameterValue(*wide, 0).x == Approx(120));
    CHECK(model::Insert{wide, {}, 1, 1, {}}.boundingBox().width() == Approx(120));
    const auto narrow = model::withLengths(wide, {70});
    CHECK(narrow->look == 1);
    CHECK(model::withLook(narrow, 0)->values.front().x == Approx(70));

    const auto grips = model::blockGrips(model::Insert{wide, {}, 1, 1, {}});
    CHECK(std::ranges::count(grips, model::BlockGrip::Kind::Look, &model::BlockGrip::kind) == 1);
}

TEST_CASE("Looks keep to their names when the block changes", "[model][blocks][looks]") {
    const auto before = model::withLook(door(), 1);
    auto traits = door()->traits;
    traits.behavior.looks.all = {{"Plain", 4}, {"Top", kTop}, {"Front", kFront}};
    const auto edited = model::makeBlock("Door", {}, door()->entities, traits);
    CHECK(model::withValuesOf(edited, *before)->look == 2);
    traits.behavior.looks.all = {{"Top", kTop}};
    const auto fewer = model::makeBlock("Door", {}, door()->entities, traits);
    CHECK(model::withValuesOf(fewer, *before)->look == 0);
    CHECK(fewer->entities[1].hiddenIn == 0); // nothing is left of the look that is gone
}

TEST_CASE("New objects of a block belong to the look shown", "[commands][blocks][looks]") {
    model::Document drawing;
    REQUIRE(drawing.defineBlock(door()));
    drawing.addEntity(model::Insert{model::withLook(drawing.findBlock("Door"), 1), {}, 1, 1, {}});
    auto contents = commands::blockContents(drawing, *drawing.findBlock("Door"));
    commands::UndoStack undo;
    const geometry::BoundingBox everything{{-1000, -1000}, {1000, 1000}};
    CHECK(contents.shownLook() == kTop);
    CHECK(contents.queryEntities(everything).size() == 2);
    contents.setOthersShown(true);
    CHECK(contents.queryEntities(everything).size() == 4);
    contents.setOthersShown(false);
    contents.setShownLook(0);
    CHECK(contents.queryEntities(everything).size() == 4);

    contents.setShownLook(kFront);
    undo.executeAndPush(std::make_unique<commands::AddEntityCommand>(geometry::Circle{{45, 100}, 5}), contents);
    const auto added = contents.entities().back();
    CHECK(added.hiddenIn == kTop);
    undo.undo(contents);
    undo.redo(contents);
    CHECK(contents.entities().back().hiddenIn == kTop);

    // What takes the place of an object is seen where that one was.
    const auto shared = contents.entities().front();
    undo.executeAndPush(std::make_unique<commands::ReplaceEntitiesCommand>(
        std::vector{shared.id},
        std::vector{commands::AddEntitiesCommand::NewEntitySpec::like(shared, geometry::LineSegment{{0, 0}, {50, 0}})}
    ), contents);
    CHECK(contents.entities().back().hiddenIn == 0);

    const std::array ids{added.id};
    undo.executeAndPush(commands::showInLooks(contents, ids, kTop, true), contents);
    CHECK(contents.findEntity(added.id)->hiddenIn == 0);
    CHECK(commands::showInLooks(contents, ids, kTop, true) == nullptr);

    auto change = commands::applyBlockContents(drawing, contents, "Door");
    REQUIRE(change);
    undo.executeAndPush(std::move(*change), drawing);
    const auto& insert = std::get<model::Insert>(drawing.entities().front().geometry);
    CHECK(insert.block->look == 1);
    CHECK(partCount(insert.block) == 3); // an attribute without a value is not shown
    CHECK(partCount(drawing.findBlock("Door")) == 3);
}

TEST_CASE("A new look begins as the one shown and can be undone", "[commands][blocks][looks]") {
    model::Document drawing;
    REQUIRE(drawing.defineBlock(door()));
    auto contents = commands::blockContents(drawing, *drawing.findBlock("Door"));
    commands::UndoStack undo;
    auto looks = contents.blockBehavior()->looks;
    const auto bit = looks.freeBit();
    CHECK(bit == 4);
    looks.all.push_back({"Plain", bit});
    std::erase_if(looks.all, [](const auto& look) { return look.bit == kTop; });
    undo.executeAndPush(commands::changeBlockLooks(contents, looks, kFront), contents);
    CHECK(contents.entities()[0].hiddenIn == 0);
    CHECK(contents.entities()[1].hiddenIn == (kFront | bit));
    CHECK(contents.entities()[2].hiddenIn == 0); // hidden only from above, which is gone
    CHECK(contents.shownLook() == 0);
    undo.undo(contents);
    CHECK(contents.entities()[2].hiddenIn == kTop);
    CHECK(contents.blockBehavior()->looks == door()->traits.behavior.looks);
}

TEST_CASE("A block has only as many looks as there are bits", "[model][blocks][looks]") {
    model::BlockLooks looks;
    for (std::size_t i = 0; i < model::BlockLooks::kMost; ++i) {
        const auto bit = looks.freeBit();
        REQUIRE(bit != 0);
        REQUIRE((looks.bits() & bit) == 0);
        looks.all.push_back({std::to_string(i), bit});
    }
    CHECK(looks.freeBit() == 0);
}
