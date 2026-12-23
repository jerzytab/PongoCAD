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

TEST_CASE("Parameters and lists are turned off in some looks", "[model][blocks][looks][parameters]") {
    using Kind = model::BlockGrip::Kind;
    auto traits = door()->traits;
    model::BlockParameter leaf{"Leaf", {0, 0}, {0, 90}};
    leaf.kind = model::BlockParameterKind::Turn;
    leaf.actions = {{model::BlockAction::everything(), 1.0, false, model::BlockActionKind::Move}};
    leaf.offIn = kFront;
    traits.behavior.parameters.push_back(leaf);
    traits.behavior.choices = {{"Size", {45, -30}, {"Width"}, {{"80", {80}}, {"100", {100}}}, kTop}};
    const auto block = model::makeBlock("Door", {}, door()->entities, traits);
    const auto grips = [](const model::BlockPtr& shown, Kind kind) {
        return std::ranges::count(model::blockGrips(model::Insert{shown, {}, 1, 1, {}}), kind, &model::BlockGrip::kind);
    };
    CHECK(grips(block, Kind::Turn) == 1);
    CHECK(grips(block, Kind::Choice) == 0);
    const auto front = model::withLook(block, 1);
    CHECK(grips(front, Kind::Turn) == 0);
    CHECK(grips(front, Kind::Choice) == 1);

    // The turn is remembered, but it is seen only from above.
    const auto turned = model::withValues(block, {{90}, {1.0}});
    CHECK(heightOf(turned) != Approx(90));
    const auto other = model::withLook(turned, 1);
    CHECK(heightOf(other) == Approx(200));
    CHECK(model::parameterValue(*other, 1).x == Approx(1.0));
    CHECK(heightOf(model::withLook(other, 0)) == Approx(heightOf(turned)));

    // The grips left have the numbers they are pulled by.
    const model::Insert insert{front, {}, 1, 1, {}};
    const auto all = model::blockGrips(insert);
    const auto length = std::ranges::find(all, Kind::Length, &model::BlockGrip::kind);
    const auto pulled = model::withGripPulled(insert, static_cast<std::size_t>(length - all.begin()), {120, 0});
    CHECK(model::parameterValue(*pulled.block, 0).x == Approx(120));

    // An action can be off alone.
    traits.behavior.parameters[0].actions[0].offIn = kFront;
    const auto stiff = model::withLengths(model::makeBlock("Door", {}, door()->entities, traits), {120});
    CHECK(model::Insert{stiff, {}, 1, 1, {}}.boundingBox().width() == Approx(120));
    CHECK(model::Insert{model::withLook(stiff, 1), {}, 1, 1, {}}.boundingBox().width() == Approx(90));

    // A look that is gone takes its bit along.
    traits.behavior.looks.all.pop_back();
    CHECK(model::makeBlock("Door", {}, door()->entities, traits)->traits.behavior.parameters[1].offIn == 0);
}

TEST_CASE("A new look has the parameters of the one shown", "[commands][blocks][looks][parameters]") {
    model::Document drawing;
    auto traits = door()->traits;
    traits.behavior.parameters[0].offIn = kFront;
    REQUIRE(drawing.defineBlock(model::makeBlock("Door", {}, door()->entities, traits)));
    auto contents = commands::blockContents(drawing, *drawing.findBlock("Door"));
    commands::UndoStack undo;
    auto looks = contents.blockBehavior()->looks;
    looks.all.push_back({"Plain", 4});
    undo.executeAndPush(commands::changeBlockLooks(contents, looks, kFront), contents);
    CHECK(contents.blockBehavior()->parameters[0].offIn == (kFront | 4));
    looks.all.push_back({"Other", 8});
    undo.executeAndPush(commands::changeBlockLooks(contents, looks, kTop), contents);
    CHECK(contents.blockBehavior()->parameters[0].offIn == (kFront | 4));
    undo.undo(contents);
    undo.undo(contents);
    CHECK(contents.blockBehavior()->parameters[0].offIn == kFront);
}
