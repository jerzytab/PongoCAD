#include "fake_host.hpp"

#include <microcad/core/model/Block.hpp>
#include <microcad/tools/EntityProperties.hpp>

#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <array>
#include <cmath>

using namespace microcad::test;
using Catch::Approx;
using model::Insert;

namespace {

model::BlockPtr shelf() {
    model::Entity board;
    board.geometry = geo::LineSegment{{0, 0}, {100, 0}};
    board.layerId = model::LayerId{1};
    model::BlockParameter width{"Width", {0, 0}, {100, 0}};
    width.most = 300;
    width.actions = {{{{90, -5}, {110, 5}}, 1.0, false}};
    model::BlockTraits traits;
    traits.behavior.parameters = {width};
    return model::makeBlock("Shelf", {}, {board}, traits);
}

} // namespace

TEST_CASE("BPARAMETER adds a length to the block being edited", "[tools][block][lengths]") {
    FakeHost host;
    CHECK(started(ToolKind::BlockLength, host)->isFinished()); // no block is edited
    CHECK(started(ToolKind::BlockStretch, host)->isFinished());

    host.doc.setBlockBehavior(model::BlockBehavior{});
    CHECK(started(ToolKind::BlockStretch, host)->isFinished()); // nothing to stretch by
    auto tool = started(ToolKind::BlockLength, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {0, 0}); // no length
    CHECK_FALSE(tool->wantsText());
    CHECK(tool->onNumber(host, 80, {500, 0}));
    REQUIRE(tool->wantsText());
    tool->finish(host);
    CHECK(tool->isFinished());
    REQUIRE(host.doc.blockBehavior()->parameters.size() == 1);
    const auto first = host.doc.blockBehavior()->parameters.front();
    CHECK(first.end.distanceTo({80, 0}) < 1e-9);
    CHECK(first.name.ends_with(" 1"));

    tool = started(ToolKind::BlockLength, host);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {0, 40});
    tool->onText(host, first.name); // taken
    CHECK_FALSE(tool->isFinished());
    tool->onText(host, " Height ");
    CHECK(tool->isFinished());
    CHECK(host.doc.blockBehavior()->parameters.back().name == "Height");
}

TEST_CASE("BACTION tells what a length moves", "[tools][block][lengths]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0, 0}, {100, 0}});
    host.doc.setBlockBehavior(model::BlockBehavior{{{"Width", {0, 0}, {100, 0}}, {"Height", {0, 0}, {0, 50}}}});
    auto tool = started(ToolKind::BlockStretch, host);
    tool->onPoint(host, {60, 3}); // the width is nearer
    tool->onPoint(host, {200, 200});
    tool->onPoint(host, {210, 210}); // nothing there
    CHECK_FALSE(tool->onNumber(host, 1, {}));
    tool->onPoint(host, {90, -5});
    tool->onPoint(host, {110, 5});
    CHECK(tool->onNumber(host, 0.5, {}));
    CHECK(tool->isFinished());
    const auto& lengths = host.doc.blockBehavior()->parameters;
    CHECK(lengths[1].actions.empty());
    REQUIRE(lengths[0].actions.size() == 1);
    CHECK(lengths[0].actions[0].factor == Approx(0.5));
    CHECK(lengths[0].actions[0].frame.min.distanceTo({90, -5}) < 1e-9);
    CHECK_FALSE(lengths[0].actions[0].atStart);
    host.undo.undo(host.doc);
    CHECK(host.doc.blockBehavior()->parameters.front().actions.empty());
}

TEST_CASE("Properties show and change the lengths of inserts", "[tools][block][lengths][properties]") {
    FakeHost host;
    REQUIRE(host.doc.defineBlock(shelf()));
    const auto block = host.doc.findBlock("Shelf");
    const std::array ids{
        host.doc.addEntity(Insert{block, {}, 1, 1, {}}), host.doc.addEntity(Insert{block, {0, 50}, 1, 1, {}})
    };
    const auto shown = [&](std::span<const model::EntityId> of) {
        const auto sheet = microcad::tools::describeSelection(host.doc, of);
        const auto row = std::ranges::find(sheet.rows, "parameter:Width", &microcad::tools::PropertyRow::key);
        REQUIRE(row != sheet.rows.end());
        return row->value ? std::get<double>(*row->value) : -1.0;
    };
    CHECK(shown(ids) == Approx(100));
    host.execute(makePropertyChange(host.doc, std::array{ids[0]}, "parameter:Width", 160.0));
    CHECK(shown(std::array{ids[0]}) == Approx(160));
    CHECK(shown(ids) == Approx(-1)); // they differ
    CHECK(host.doc.findEntity(ids[0])->boundingBox().width() == Approx(160));
    CHECK(host.doc.findEntity(ids[1])->boundingBox().width() == Approx(100));

    CHECK(makePropertyChange(host.doc, std::array{ids[0]}, "parameter:Width", 160.0) == nullptr);
    CHECK(makePropertyChange(host.doc, ids, "parameter:Width", -5.0) == nullptr);
    CHECK(makePropertyChange(host.doc, ids, "parameter:Depth", 5.0) == nullptr);
    host.execute(makePropertyChange(host.doc, ids, "parameter:Width", 900.0));
    CHECK(shown(ids) == Approx(300)); // as much as the block allows
}

TEST_CASE("BPARAMETER adds what turns, is mirrored and moves", "[tools][block][lengths]") {
    using Kind = model::BlockParameterKind;
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0, 0}, {100, 0}});
    host.doc.setBlockBehavior(model::BlockBehavior{});

    auto tool = started(ToolKind::BlockLength, host);
    CHECK(tool->onKeyword(host, "T"));
    CHECK(tool->kind() == ToolKind::BlockTurn);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {100, 0});
    tool->onPoint(host, {200, 200});
    tool->onPoint(host, {210, 210}); // no whole object there
    CHECK_FALSE(tool->wantsText());
    tool->onPoint(host, {-5, -5});
    tool->onPoint(host, {105, 5});
    tool->onText(host, "Leaf");
    CHECK(tool->isFinished());

    tool = started(ToolKind::BlockFlip, host);
    tool->onPoint(host, {50, 0});
    tool->onPoint(host, {50, 10});
    tool->finish(host); // the whole block
    REQUIRE(tool->wantsText());
    tool->onText(host, "Side");

    tool = started(ToolKind::BlockPlace, host);
    tool->onPoint(host, {20, 30});
    tool->finish(host);
    tool->finish(host); // with the offered name

    const auto& all = host.doc.blockBehavior()->parameters;
    REQUIRE(all.size() == 3);
    CHECK(all[0].kind == Kind::Turn);
    CHECK(all[0].actions.at(0).frame.max.distanceTo({105, 5}) < 1e-9);
    CHECK(all[1].kind == Kind::Flip);
    CHECK(all[1].actions.at(0).takesEverything());
    CHECK(all[2].kind == Kind::Place);
    CHECK(all[2].start.distanceTo({20, 30}) < 1e-9);
}

TEST_CASE("BACTION repeats and moves whole objects", "[tools][block][lengths]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0, 0}, {0, 90}});
    host.doc.setBlockBehavior(model::BlockBehavior{{{"Length", {0, 0}, {100, 0}}}});
    auto tool = started(ToolKind::BlockStretch, host);
    CHECK(tool->onKeyword(host, "A"));
    tool->onPoint(host, {-5, -5});
    tool->onPoint(host, {5, 50}); // only a part of the line
    CHECK_FALSE(tool->onNumber(host, 25, {}));
    tool->onPoint(host, {-5, -5});
    tool->onPoint(host, {5, 95});
    CHECK(tool->onNumber(host, -1, {}));
    CHECK_FALSE(tool->isFinished());
    CHECK(tool->onNumber(host, 25, {}));
    CHECK(tool->isFinished());

    tool = started(ToolKind::BlockMove, host);
    tool->onPoint(host, {-5, -5});
    tool->onPoint(host, {5, 95});
    tool->finish(host);
    const auto& actions = host.doc.blockBehavior()->parameters[0].actions;
    REQUIRE(actions.size() == 2);
    CHECK(actions[0].kind == model::BlockActionKind::Array);
    CHECK(actions[0].spacing == Approx(25));
    CHECK(actions[1].kind == model::BlockActionKind::Move);
    CHECK(actions[1].factor == Approx(1));
}

TEST_CASE("Properties show every kind of parameter", "[tools][block][lengths][properties]") {
    using Kind = model::BlockParameterKind;
    FakeHost host;
    auto traits = shelf()->traits;
    for (const auto kind : {Kind::Turn, Kind::Flip, Kind::Place}) {
        model::BlockParameter p{kind == Kind::Turn ? "Turn" : kind == Kind::Flip ? "Side" : "Label", {0, 0}, {100, 0}};
        p.kind = kind;
        p.actions = {{model::BlockAction::everything(), 1.0, false, model::BlockActionKind::Move}};
        traits.behavior.parameters.push_back(p);
    }
    traits.behavior.choices = {{"Size", {}, {"Width"}, {{"S", {100}}, {"L", {250}}}}};
    REQUIRE(host.doc.defineBlock(model::makeBlock("Shelf", {}, shelf()->entities, traits)));
    const std::array ids{host.doc.addEntity(Insert{host.doc.findBlock("Shelf"), {}, 1, 1, {}})};
    const auto valueOf = [&](const char* key) {
        const auto sheet = microcad::tools::describeSelection(host.doc, ids);
        const auto row = std::ranges::find(sheet.rows, key, &microcad::tools::PropertyRow::key);
        REQUIRE(row != sheet.rows.end());
        REQUIRE(row->value);
        return *row->value;
    };
    using Value = microcad::tools::PropertyValue;
    CHECK(valueOf("choice:Size") == Value{std::string{"S"}});
    host.execute(makePropertyChange(host.doc, ids, "choice:Size", std::string{"L"}));
    CHECK(std::get<double>(valueOf("parameter:Width")) == Approx(250));
    host.execute(makePropertyChange(host.doc, ids, "parameter:Width", 120.0));
    CHECK(valueOf("choice:Size") == Value{std::string{}});
    CHECK(makePropertyChange(host.doc, ids, "choice:Size", std::string{"XL"}) == nullptr);

    host.execute(makePropertyChange(host.doc, ids, "parameter:Turn", 90.0));
    CHECK(std::get<double>(valueOf("parameter:Turn")) == Approx(90));
    CHECK(host.doc.findEntity(ids[0])->boundingBox().height() == Approx(120));
    host.execute(makePropertyChange(host.doc, ids, "parameter:Side", true));
    CHECK(valueOf("parameter:Side") == Value{true});
    CHECK(makePropertyChange(host.doc, ids, "parameter:Side", 1.0) == nullptr);
    host.execute(makePropertyChange(host.doc, ids, "parameter_y:Label", -7.0));
    CHECK(std::get<double>(valueOf("parameter:Label")) == Approx(0));
    CHECK(std::get<double>(valueOf("parameter_y:Label")) == Approx(-7));
}

TEST_CASE("INSERT and Properties choose the look of a block", "[tools][block][looks][properties]") {
    FakeHost host;
    auto traits = shelf()->traits;
    traits.behavior.looks = {"View", {0, 20}, {{"Top", 1}, {"Front", 2}}};
    auto entities = shelf()->entities;
    entities.push_back(entities.front());
    entities.back().geometry = geo::LineSegment{{0, 0}, {0, 40}};
    entities.back().hiddenIn = 1;
    REQUIRE(host.doc.defineBlock(model::makeBlock("Shelf", {}, entities, traits)));
    host.toolSettings.insertBlock = "Shelf";
    host.toolSettings.insertLook = "Front";
    started(ToolKind::InsertBlock, host)->onPoint(host, {0, 0});
    const std::array ids{host.doc.entities().back().id};
    CHECK(host.doc.entities().back().boundingBox().height() == Approx(40));
    const auto sheet = microcad::tools::describeSelection(host.doc, ids);
    const auto row = std::ranges::find(sheet.rows, "look:View", &microcad::tools::PropertyRow::key);
    REQUIRE(row != sheet.rows.end());
    CHECK(row->options == std::vector<std::string>{"Top", "Front"});
    CHECK(row->value == microcad::tools::PropertyValue{std::string{"Front"}});
    host.execute(makePropertyChange(host.doc, ids, "look:View", std::string{"Top"}));
    CHECK(host.doc.findEntity(ids[0])->boundingBox().height() == Approx(0));
    CHECK(makePropertyChange(host.doc, ids, "look:View", std::string{"Back"}) == nullptr);
}

TEST_CASE("Properties leave out what is off in the look shown", "[tools][block][looks][properties]") {
    FakeHost host;
    auto traits = shelf()->traits;
    traits.behavior.looks = {"View", {0, 20}, {{"Top", 1}, {"Front", 2}}};
    traits.behavior.parameters[0].offIn = 2;
    traits.behavior.choices = {{"Size", {0, 30}, {"Width"}, {{"100", {100}}}, 1}};
    const auto block = model::makeBlock("Shelf", {}, shelf()->entities, traits);
    const auto has = [&](std::size_t look, const char* key) {
        const std::array ids{host.doc.addEntity(Insert{model::withLook(block, look), {0, 0}, 1, 1, {}})};
        return std::ranges::contains(microcad::tools::describeSelection(host.doc, ids).rows, key, &microcad::tools::PropertyRow::key);
    };
    CHECK(has(0, "parameter:Width"));
    CHECK_FALSE(has(0, "choice:Size"));
    CHECK_FALSE(has(1, "parameter:Width"));
    CHECK(has(1, "choice:Size"));
}

TEST_CASE("BLISTGRIP moves the grip of a list", "[tools][block][looks]") {
    FakeHost host;
    CHECK(started(ToolKind::BlockListGrip, host)->isFinished()); // no block is edited
    host.doc.setBlockBehavior(shelf()->traits.behavior);
    CHECK(started(ToolKind::BlockListGrip, host)->isFinished()); // no list
    auto behavior = shelf()->traits.behavior;
    behavior.looks = {"View", {0, 20}, {{"Top", 1}, {"Front", 2}}};
    host.doc.setBlockBehavior(behavior);
    auto tool = started(ToolKind::BlockListGrip, host); // just one
    CHECK(tool->acquiresPoints());
    tool->onPoint(host, {5, 60});
    CHECK(tool->isFinished());
    CHECK(host.doc.blockBehavior()->looks.position.distanceTo({5, 60}) < 1e-9);

    behavior.choices = {{"Size", {50, -20}, {"Width"}, {{"100", {100}}}, 1}};
    host.doc.setBlockBehavior(behavior);
    tool = started(ToolKind::BlockListGrip, host);
    CHECK_FALSE(tool->acquiresPoints());
    tool->onPoint(host, {48, -18});
    tool->onPoint(host, {70, -40});
    CHECK(host.doc.blockBehavior()->choices[0].position.distanceTo({70, -40}) < 1e-9);
    CHECK(host.doc.blockBehavior()->looks.position.distanceTo({0, 20}) < 1e-9);
    host.doc.setShownLook(1); // the list is off, so just one is left
    CHECK(started(ToolKind::BlockListGrip, host)->acquiresPoints());
}

TEST_CASE("BACTION makes objects grow with a length", "[tools][block][lengths]") {
    FakeHost host;
    host.doc.addEntity(geo::Circle{{50, 50}, 5});
    host.doc.setBlockBehavior(model::BlockBehavior{{{"Size", {0, 0}, {100, 0}}}});
    auto tool = started(ToolKind::BlockStretch, host);
    CHECK(tool->onKeyword(host, "C"));
    tool->onPoint(host, {40, 40});
    tool->onPoint(host, {60, 60});
    CHECK(tool->acquiresPoints()); // the point that stays
    tool->finish(host);
    CHECK(tool->isFinished());
    tool = started(ToolKind::BlockScale, host);
    tool->onPoint(host, {40, 40});
    tool->onPoint(host, {60, 60});
    tool->onPoint(host, {50, 50});
    CHECK(tool->isFinished());
    const auto& actions = host.doc.blockBehavior()->parameters.front().actions;
    REQUIRE(actions.size() == 2);
    CHECK(actions[0].kind == model::BlockActionKind::Scale);
    CHECK_FALSE(actions[0].base);
    REQUIRE(actions[1].base);
    CHECK(actions[1].base->distanceTo({50, 50}) < 1e-9);
}

TEST_CASE("INSERT turns a block to the line under the cursor", "[tools][block][lengths]") {
    FakeHost host;
    host.doc.setBlockBehavior(model::BlockBehavior{});
    auto tool = started(ToolKind::BlockLength, host);
    CHECK(tool->onKeyword(host, "L"));
    CHECK(tool->kind() == ToolKind::BlockAlign);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {5, 0});
    CHECK(tool->isFinished());
    const auto behavior = *host.doc.blockBehavior();
    REQUIRE(behavior.alignment);
    CHECK(behavior.alignment->direction.distanceTo({1, 0}) < 1e-9);

    FakeHost drawing;
    auto door = shelf();
    model::BlockTraits traits;
    traits.behavior = behavior;
    REQUIRE(drawing.doc.defineBlock(model::makeBlock("Shelf", {}, door->entities, traits)));
    drawing.doc.addEntity(geo::LineSegment{{0, 0}, {0, 500}});
    drawing.toolSettings.insertBlock = "Shelf";
    tool = started(ToolKind::InsertBlock, drawing);
    tool->setPickReach(4.0);
    const auto preview = tool->preview(drawing.doc, {}, {3, 100});
    REQUIRE(preview.shapes.size() == 1);
    tool->onPoint(drawing, {3, 100});
    REQUIRE(tool->isFinished());
    const auto& insert = geometryOf<Insert>(drawing.doc.entities().back());
    CHECK(insert.position.distanceTo({0, 100}) < 1e-9);
    CHECK(std::abs(insert.toDrawing({100, 0}).x) < 1e-9);
    CHECK(std::get<Insert>(preview.shapes[0].geometry).toDrawing({100, 0}).distanceTo(insert.toDrawing({100, 0})) < 1e-9);
}

TEST_CASE("BPARAMETER adds two values with one grip", "[tools][block][lengths]") {
    FakeHost host;
    host.doc.addEntity(geo::Polyline::makeRectangle({0, 0}, {100, 50}));
    host.doc.setBlockBehavior(model::BlockBehavior{});
    auto tool = started(ToolKind::BlockLength, host);
    CHECK(tool->onKeyword(host, "X"));
    CHECK(tool->kind() == ToolKind::BlockSize);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {100, 0}); // no height
    CHECK_FALSE(tool->wantsText());
    tool->onPoint(host, {100, 50});
    tool->onText(host, "Width");
    CHECK_FALSE(tool->isFinished());
    tool->onText(host, "Width"); // taken
    CHECK_FALSE(tool->isFinished());
    tool->onText(host, "Height");
    CHECK(tool->isFinished());
    REQUIRE(host.doc.blockBehavior()->partnerOf(0) == 1U);
    CHECK(host.doc.blockBehavior()->gripOf(0).distanceTo({100, 50}) < 1e-9);

    // The right side follows the width only.
    tool = started(ToolKind::BlockStretch, host);
    tool->onPoint(host, {60, 0});
    CHECK_FALSE(tool->onKeyword(host, "C")); // nothing scales with a size
    tool->onPoint(host, {90, -10});
    tool->onPoint(host, {110, 60});
    tool->finish(host);
    CHECK(tool->isFinished());
    CHECK(host.doc.blockBehavior()->parameters[0].actions.size() == 1);
    CHECK(host.doc.blockBehavior()->parameters[1].actions.empty());

    // The slanting line is both of them.
    tool = started(ToolKind::BlockArray, host);
    tool->onPoint(host, {60, 30});
    tool->onPoint(host, {-10, -10});
    tool->onPoint(host, {110, 60});
    CHECK(tool->onNumber(host, 120, {}));
    CHECK_FALSE(tool->isFinished());
    CHECK(tool->onNumber(host, 70, {}));
    CHECK(tool->isFinished());
    const auto& all = host.doc.blockBehavior()->parameters;
    REQUIRE(all[0].actions.size() == 2);
    REQUIRE(all[1].actions.size() == 1);
    CHECK(all[0].actions[1].spacing == Approx(120));
    CHECK(all[1].actions[0].spacing == Approx(70));
}

TEST_CASE("BACTION changes things with a length and an angle", "[tools][block][lengths]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{10, 0}, {100, 0}});
    host.doc.setBlockBehavior(model::BlockBehavior{});
    auto tool = started(ToolKind::BlockLength, host);
    CHECK(tool->onKeyword(host, "P"));
    CHECK(tool->kind() == ToolKind::BlockPolar);
    tool->onPoint(host, {0, 0});
    tool->onPoint(host, {100, 0});
    tool->finish(host);
    tool->finish(host);
    CHECK(tool->isFinished());
    REQUIRE(host.doc.blockBehavior()->turnOf(0) == 1U);

    tool = started(ToolKind::BlockStretch, host); // there is nothing to choose
    tool->onPoint(host, {90, -10});
    tool->onPoint(host, {110, 10});
    tool->finish(host);
    CHECK(tool->isFinished());
    tool = started(ToolKind::BlockStretch, host);
    CHECK(tool->onKeyword(host, "T"));
    tool->onPoint(host, {0, -10});
    tool->onPoint(host, {110, 10});
    CHECK(tool->isFinished());
    const auto& all = host.doc.blockBehavior()->parameters;
    CHECK(all[0].actions.size() == 1);
    REQUIRE(all[1].actions.size() == 1);
    CHECK(all[1].actions[0].kind == model::BlockActionKind::Move);
}

TEST_CASE("Properties show the descriptions of the chosen row", "[tools][block][lengths][properties]") {
    FakeHost host;
    model::BlockTraits traits;
    traits.behavior.parameters = {{"Width", {0, 0}, {100, 0}}};
    model::BlockChoice table{"Type", {}, {"Width"}, {{"A", {100}, {"100-A"}}, {"B", {200}, {"100-B"}}}};
    table.texts = {"Part number"};
    traits.behavior.choices = {table};
    REQUIRE(host.doc.defineBlock(model::makeBlock("Valve", {}, {}, traits)));
    const std::vector ids{host.doc.addEntity(Insert{host.doc.findBlock("Valve"), {}, 1, 1, {}})};
    const auto part = [&] {
        const auto sheet = microcad::tools::describeSelection(host.doc, ids);
        const auto it = std::ranges::find(sheet.rows, "Part number", &microcad::tools::PropertyRow::label);
        REQUIRE(it != sheet.rows.end());
        CHECK(it->readOnly);
        return std::get<std::string>(it->value.value());
    };
    CHECK(part() == "100-A");
    host.execute(makePropertyChange(host.doc, ids, "choice:Type", std::string{"B"}));
    CHECK(part() == "100-B");
}
