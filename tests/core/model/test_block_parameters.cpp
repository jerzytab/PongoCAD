// Parts of blocks that turn, are mirrored, move and are repeated, and lists of
// sizes.

#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/BlockAlignment.hpp>
#include <microcad/core/model/BlockParameters.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <variant>
#include <vector>

using namespace microcad::core;
using Catch::Approx;
using geometry::Vec2;
using Kind = model::BlockParameterKind;
using Action = model::BlockActionKind;

namespace {

model::Entity part(model::EntityGeometry geometry) {
    model::Entity out;
    out.geometry = std::move(geometry);
    out.layerId = model::LayerId{1};
    return out;
}

bool near(const Vec2& a, const Vec2& b) { return a.distanceTo(b) < 1e-9; }

model::BlockParameter parameter(Kind kind, const char* name, Vec2 start, Vec2 end, geometry::BoundingBox frame) {
    model::BlockParameter out{name, start, end};
    out.kind = kind;
    if (kind != Kind::Length) {
        out.actions = {{frame, 1.0, false, Action::Move}};
    }
    return out;
}

/// A door: a frame 90 wide, a leaf that turns around (0, 0) and everything
/// mirrored about the middle; the length takes the axis half the way.
model::BlockPtr door() {
    model::BlockTraits traits;
    auto width = parameter(Kind::Length, "Width", {0, 0}, {90, 0}, {});
    width.actions = {{{{80, -20}, {100, 20}}, 1.0, false}, {{{40, -5}, {50, 105}}, 0.5, false}};
    traits.behavior.parameters = {
        width, parameter(Kind::Turn, "Swing", {0, 0}, {0, 90}, {{-5, 1}, {5, 95}}),
        parameter(Kind::Flip, "Side", {45, 0}, {45, 100}, model::BlockAction::everything())
    };
    traits.behavior.choices = {{"Size", {45, -30}, {"Width"}, {{"80", {80}}, {"90", {90}}, {"100", {100}}}}};
    return model::makeBlock(
        "Door", {}, {part(geometry::LineSegment{{0, 0}, {90, 0}}), part(geometry::LineSegment{{0, 2}, {0, 90}})}, traits
    );
}

const geometry::LineSegment& lineOf(const model::BlockDefinition& block, std::size_t at) {
    return std::get<geometry::LineSegment>(block.entities.at(at).geometry);
}

constexpr double kRight = std::numbers::pi / 2.0;

} // namespace

TEST_CASE("A part of a block turns around its centre", "[model][blocks][parameters]") {
    const auto block = door();
    const auto open = model::withValues(block, {{90}, {-kRight}, {0}});
    CHECK(near(lineOf(*open, 1).start, {2, 0}));
    CHECK(near(lineOf(*open, 1).end, {90, 0}));
    CHECK(near(lineOf(*open, 0).end, {90, 0}));
    CHECK(model::withValues(open, {{90}, {0}, {0}}) == block);

    auto turn = block->traits.behavior.parameters[1];
    turn.least = -kRight;
    turn.most = 0.0;
    CHECK(turn.allowed(0.3) == Approx(0.0).margin(1e-12));
    CHECK(turn.allowed(-kRight - 0.2) == Approx(-kRight));
    turn.step = kRight / 2.0;
    CHECK(turn.allowed(-0.7) == Approx(-kRight / 2.0));
}

TEST_CASE("One click on a grip mirrors a block and the next one brings it back", "[model][blocks][parameters]") {
    const model::Insert insert{door(), {10, 0}, 1, 1, {}};
    const auto grips = model::blockGrips(insert);
    REQUIRE(grips.size() == 4);
    CHECK(grips[2].kind == model::BlockGrip::Kind::Flip);
    const auto flipped = model::withGripPulled(insert, 2, {});
    CHECK(near(lineOf(*flipped.block, 1).end, {90, 90}));
    CHECK(near(lineOf(*flipped.block, 0).start, {90, 0}));
    CHECK(model::withGripPulled(flipped, 2, {}).block == insert.block);

    // The grip of the leaf went along and turns it the way it is pulled.
    const auto own = model::blockGrips(flipped);
    CHECK(near(own[1].position, {100, 90}));
    const auto open = model::withGripPulled(flipped, 1, {10, 0});
    CHECK(near(lineOf(*open.block, 1).end, {0, 0}));
    CHECK(near(model::blockGrips(open)[1].position, {10, 0}));

    // Pulled to the side it opens on now.
    CHECK(near(own[0].position, {10, 0}));
    const auto wide = model::withGripPulled(flipped, 0, {-10, 0});
    CHECK(model::lengthOf(*wide.block, 0) == Approx(110));
}

TEST_CASE("The axis moves with the length before the block is mirrored", "[model][blocks][parameters]") {
    const auto wide = model::withValues(door(), {{110}, {0}, {1}});
    CHECK(near(lineOf(*wide, 0).start, {110, 0}));
    CHECK(near(lineOf(*wide, 0).end, {0, 0}));
    CHECK(near(lineOf(*wide, 1).end, {110, 90}));
}

TEST_CASE("A part of a block moves elsewhere", "[model][blocks][parameters]") {
    model::BlockTraits traits;
    traits.behavior.parameters = {parameter(Kind::Place, "Label", {10, 10}, {10, 10}, {{8, 8}, {30, 20}})};
    const auto block = model::makeBlock(
        "Symbol", {}, {part(geometry::Circle{{0, 0}, 5}), part(geometry::LineSegment{{10, 10}, {25, 10}})}, traits
    );
    const model::Insert insert{block, {100, 0}, 2, 2, geometry::Angle::fromDegrees(90)};
    REQUIRE(near(model::blockGrips(insert).at(0).position, {80, 20}));
    const auto moved = model::withGripPulled(insert, 0, {80, 40});
    CHECK(near(lineOf(*moved.block, 1).start, {20, 10}));
    CHECK(near(std::get<geometry::Circle>(moved.block->entities[0].geometry).center, {0, 0}));
    CHECK(near(model::blockGrips(moved).at(0).position, {80, 40}));
}

TEST_CASE("Objects are added when a length grows", "[model][blocks][parameters]") {
    model::BlockTraits traits;
    auto length = parameter(Kind::Length, "Length", {0, 0}, {100, 0}, {});
    length.actions = {{{{-5, -5}, {5, 95}}, 1.0, false, Action::Array, 25.0}, {{{90, 80}, {110, 100}}, 1.0, false}};
    traits.behavior.parameters = {length};
    const auto block = model::makeBlock(
        "Rail", {}, {part(geometry::LineSegment{{0, 0}, {0, 90}}), part(geometry::LineSegment{{0, 90}, {100, 90}})}, traits
    );
    CHECK(block->entities.size() == 2);
    const auto rail = model::withLengths(block, {210}); // 8 balusters
    CHECK(rail->entities.size() == 9);
    CHECK(near(lineOf(*rail, 8).end, {210, 90}));
    bool last = false;
    for (std::size_t i = 0; i < rail->entities.size(); ++i) {
        last = last || near(lineOf(*rail, i).start, {175, 0});
    }
    CHECK(last);
    CHECK(model::withLengths(rail, {60})->entities.size() == 3);
    CHECK(model::withLengths(rail, {100}) == block);
}

TEST_CASE("A row of a list sets the lengths", "[model][blocks][parameters]") {
    const auto block = door();
    const auto& list = block->traits.behavior.choices[0];
    CHECK(model::chosenRow(*block, list) == 1);
    const auto wide = model::withRow(block, list, 2);
    CHECK(model::lengthOf(*wide, 0) == Approx(100));
    CHECK(model::chosenRow(*wide, list) == 2);
    CHECK_FALSE(model::chosenRow(*model::withLengths(block, {87}), list).has_value());

    auto behavior = block->traits.behavior;
    CHECK(behavior.has("Size"));
    behavior.parameters.erase(behavior.parameters.begin());
    behavior.tidy();
    CHECK(behavior.choices.empty()); // nothing left that it could set
}

TEST_CASE("A row of a table sets angles, sides and the look", "[model][blocks][parameters]") {
    model::BlockTraits traits;
    model::BlockParameter width{"Width", {0, 0}, {100, 0}};
    model::BlockParameter turn{"Turn", {0, 0}, {0, 100}};
    turn.kind = model::BlockParameterKind::Turn;
    model::BlockParameter side{"Side", {0, 0}, {0, 100}};
    side.kind = model::BlockParameterKind::Flip;
    traits.behavior.parameters = {width, turn, side};
    traits.behavior.looks = {"Look", {}, {{"Plan", 1}, {"Front", 2}}};
    model::BlockChoice table{"Type", {}, {"Width", "Turn", "Side"}};
    table.texts = {"Part number"};
    table.rows = {{"A", {80, 0.5, 0}, {"100-A"}}, {"B", {120, -0.5, 1}, {"100-B"}, 2}};
    traits.behavior.choices = {table};
    CHECK(traits.behavior.has("Part number"));
    const auto block = model::makeBlock("Valve", {}, {}, traits);
    CHECK_FALSE(model::chosenRow(*block, table).has_value());

    const auto second = model::withRow(block, table, 1);
    CHECK(second->look == 1);
    CHECK(std::sin(model::parameterValue(*second, 1).x) == Approx(std::sin(-0.5)));
    CHECK(model::parameterValue(*second, 2).x == 1.0);
    CHECK(model::chosenRow(*second, table) == 1);
    CHECK_FALSE(model::chosenRow(*model::withLook(second, 0), table).has_value());
    const auto first = model::withRow(second, table, 0);
    CHECK(first->look == 1); // the first row leaves the look alone
    CHECK(model::chosenRow(*first, table) == 0);

    auto behavior = traits.behavior;
    behavior.changeLooks(1, 0, 0); // the other look is deleted
    CHECK(behavior.choices[0].rows[1].look == 0);
}

TEST_CASE("Values are found from where the points are", "[model][blocks][parameters]") {
    const auto behavior = door()->traits.behavior;
    const std::vector<model::BlockValue> values{{110}, {-1.0}, {1}};
    const auto found = model::valuesShownAs(behavior, model::shownParameters(behavior, values));
    REQUIRE(found.has_value());
    CHECK((*found)[0].x == Approx(110));
    CHECK(std::remainder((*found)[1].x + 1.0, 2.0 * std::numbers::pi) == Approx(0).margin(1e-9));
    CHECK((*found)[2].x == Approx(1));
    auto shown = model::shownParameters(behavior, values);
    shown[1].start = {500, 500};
    CHECK_FALSE(model::valuesShownAs(behavior, shown).has_value());
}

TEST_CASE("Objects grow with a length", "[model][blocks][parameters]") {
    // A hole of 10 with a ring around, and a label beside it.
    auto size = parameter(Kind::Length, "Size", {0, 0}, {10, 0}, {});
    size.actions = {{{{-6, -6}, {6, 6}}, 1.0, false, Action::Scale}, {{{8, -2}, {12, 2}}, 1.0, false}};
    model::BlockTraits traits;
    traits.behavior.parameters = {size, parameter(Kind::Place, "Label", {4, 4}, {4, 4}, {{50, 50}, {60, 60}})};
    const auto block = model::makeBlock(
        "Nut", {}, {part(geometry::Circle{{0, 0}, 5}), part(geometry::LineSegment{{0, 0}, {10, 0}}), part(geometry::Circle{{3, 0}, 2})}, traits
    );
    const auto large = model::withValues(block, {{30}});
    CHECK(std::get<geometry::Circle>(large->entities[0].geometry).radius == Approx(15));
    CHECK(near(lineOf(*large, 1).end, {30, 0})); // stretched, not scaled: it reaches out of the frame
    CHECK(near(std::get<geometry::Circle>(large->entities[2].geometry).center, {9, 0}));
    CHECK(std::get<geometry::Circle>(large->entities[2].geometry).radius == Approx(6));
    // The other parameter goes with the objects around it.
    const auto shown = model::shownParameters(block->traits.behavior, model::parameterValues(*large));
    CHECK(near(shown[1].start, {12, 12}));
    CHECK(model::withValues(large, {{10}}) == block);

    SECTION("from the start of a length that grows both ways") {
        traits.behavior.parameters[0].bothWays = true;
        const auto both = model::withValues(model::makeBlock("Nut", {}, block->entities, traits), {{30}});
        CHECK(near(std::get<geometry::Circle>(both->entities[0].geometry).center, {-10, 0}));
    }
    SECTION("from a point of their own") {
        traits.behavior.parameters[0].actions[0].base = Vec2{5, 0};
        const auto fixed = model::withValues(model::makeBlock("Nut", {}, block->entities, traits), {{30}});
        CHECK(near(std::get<geometry::Circle>(fixed->entities[0].geometry).center, {-10, 0}));

        model::Document drawing;
        const auto contents = microcad::core::commands::blockContents(drawing, *model::makeBlock("Nut", {5, 0}, block->entities, traits));
        CHECK(near(*contents.blockBehavior()->parameters[0].actions[0].base, {0, 0}));
    }
}

TEST_CASE("A block turns to the line it is put on", "[model][blocks][parameters]") {
    model::BlockTraits traits;
    traits.behavior.alignment = model::BlockAlignment{{10, 0}, {1, 0}};
    CHECK_FALSE(traits.behavior.empty());
    const auto block = model::makeBlock("Door", {}, {part(geometry::Polyline::makeRectangle({0, 0}, {20, 30}))}, traits);
    const auto way = [](const model::Insert& insert) { return insert.toDrawing({1, 0}) - insert.toDrawing({0, 0}); };

    model::Document doc;
    doc.addEntity(geometry::LineSegment{{0, 0}, {0, 100}});
    const auto put = [&](const Vec2& cursor, double reach = 5.0) {
        return model::alignedInDrawing(doc, model::Insert{block, cursor, 1, 1, {}}, cursor, reach);
    };
    const auto right = put({2, 50});
    REQUIRE(right);
    CHECK(near(right->toDrawing({10, 0}), {0, 50}));
    CHECK(near(way(*right), {0, -1})); // the body is where the cursor is
    CHECK(right->boundingBox().min.x == Approx(0).margin(1e-9));
    const auto left = put({-2, 50});
    REQUIRE(left);
    CHECK(near(way(*left), {0, 1}));
    CHECK_FALSE(put({20, 50}));

    // Right on the line it turns as little as it can.
    const auto turned = model::alignedInDrawing(
        doc, model::Insert{block, {}, 1, 1, geometry::Angle::fromDegrees(80)}, {0, 50}, 5
    );
    REQUIRE(turned);
    CHECK(near(way(*turned), {0, 1}));

    SECTION("to round objects and lines without an end") {
        doc.addEntity(geometry::Circle{{200, 0}, 50});
        const auto on = put({200, 52});
        REQUIRE(on);
        CHECK(near(on->toDrawing({10, 0}), {200, 50}));
        CHECK(near(way(*on), {1, 0}));
        doc.addEntity(geometry::ConstructionLine{{0, 500}, {1, 0}});
        CHECK(put({900, 502}));
    }
    SECTION("but not to what cannot be seen") {
        auto layer = *doc.findLayer(doc.activeLayerId());
        layer.visible = false;
        doc.updateLayer(layer);
        CHECK_FALSE(put({2, 50}));
    }
    SECTION("also mirrored, by its grip") {
        const model::Insert mirrored{block, {300, 0}, -1, 1, {}};
        const auto grips = model::blockGrips(mirrored);
        REQUIRE(grips.size() == 1);
        CHECK(near(grips[0].position, {290, 0}));
        const auto moved = model::withGripPulled(mirrored, 0, {2, 50});
        CHECK(near(moved.toDrawing({10, 0}), {2, 50}));
        const auto aligned = model::alignedInDrawing(doc, moved, {2, 50}, 5);
        REQUIRE(aligned);
        CHECK(near(aligned->toDrawing({10, 0}), {0, 50}));
        CHECK(aligned->boundingBox().min.x == Approx(0).margin(1e-9));
    }
    SECTION("not in a look where that is off") {
        traits.behavior.looks = {"Look", {}, {{"Plan", 1}, {"Front", 2}}};
        traits.behavior.alignment->offIn = 2;
        const auto two = model::makeBlock("Door", {}, block->entities, traits);
        CHECK(model::alignedInDrawing(doc, model::Insert{two, {}, 1, 1, {}}, {2, 50}, 5));
        CHECK_FALSE(model::alignedInDrawing(doc, model::Insert{model::withLook(two, 1), {}, 1, 1, {}}, {2, 50}, 5));
    }
}

TEST_CASE("What a length scales it does not stretch too", "[model][blocks][parameters]") {
    auto width = parameter(Kind::Length, "Width", {0, 0}, {90, 0}, {});
    width.actions = {{{{80, -10}, {100, 10}}, 1.0, false}, {{{-5, -1}, {95, 95}}, 1.0, false, Action::Scale}};
    model::BlockTraits traits;
    traits.behavior.parameters = {width};
    const auto block = model::makeBlock("Door", {}, {
        part(geometry::Arc{{0, 0}, 90, {}, geometry::Angle::fromDegrees(90)}), part(geometry::LineSegment{{0, -5}, {90, -5}})
    }, traits);
    const auto wide = model::withValues(block, {{120}});
    const auto& arc = std::get<geometry::Arc>(wide->entities[0].geometry);
    CHECK(arc.radius == Approx(120));
    CHECK(near(arc.endPoint(), {0, 120}));
    CHECK(near(lineOf(*wide, 1).end, {120, -5}));

    // The end of the leaf goes across the width.
    traits.behavior.parameters[0].actions = {{{{-5, 80}, {5, 95}}, 1.0, false}};
    traits.behavior.parameters[0].actions[0].angle = kRight;
    const auto leaf = model::withValues(model::makeBlock("Door", {}, {part(geometry::LineSegment{{0, 0}, {0, 90}})}, traits), {{120}});
    CHECK(near(lineOf(*leaf, 0).end, {0, 120}));

    // Objects can be left alone though they are in the frame.
    traits.behavior.parameters[0].actions = {{{{-5, -10}, {95, 95}}, 1.0, false, Action::Scale}};
    traits.behavior.parameters[0].actions[0].spared = {{{0, -5}, {90, -5}}};
    const auto apart = model::withValues(model::makeBlock("Door", {}, block->entities, traits), {{120}});
    CHECK(std::get<geometry::Arc>(apart->entities[0].geometry).radius == Approx(120));
    CHECK(near(lineOf(*apart, 1).end, {90, -5}));
    model::Document drawing;
    const auto contents = microcad::core::commands::blockContents(drawing, *model::makeBlock("Door", {5, 0}, block->entities, traits));
    CHECK(near(contents.blockBehavior()->parameters[0].actions[0].spared[0].min, {-5, -5}));
}

namespace {

/// Two values with one grip.
std::vector<model::BlockParameter> pairOf(Vec2 corner) {
    auto width = parameter(Kind::Length, "Width", {0, 0}, {corner.x, 0}, {});
    width.joined = true;
    return {width, parameter(Kind::Length, "Height", {0, 0}, {0, corner.y}, {})};
}
std::vector<model::BlockParameter> polar(double length) {
    auto distance = parameter(Kind::Length, "Length", {0, 0}, {length, 0}, {});
    distance.joined = true;
    auto angle = parameter(Kind::Turn, "Angle", {0, 0}, {length, 0}, {});
    angle.actions.clear();
    return {distance, angle};
}

} // namespace

TEST_CASE("A width and a height share a grip", "[model][blocks][parameters]") {
    model::BlockTraits traits;
    traits.behavior.parameters = pairOf({100, 50});
    const geometry::BoundingBox right{{90, -10}, {110, 60}};
    const geometry::BoundingBox top{{-10, 40}, {110, 60}};
    traits.behavior.parameters[0].actions = {{right, 1.0, false}};
    traits.behavior.parameters[1].actions = {{top, 1.0, false}};
    traits.behavior.parameters.push_back(parameter(Kind::Turn, "Turn", {0, 0}, {30, 0}, model::BlockAction::everything()));
    const auto table = model::makeBlock("Table", {}, {part(geometry::Polyline::makeRectangle({0, 0}, {100, 50}))}, traits);
    REQUIRE(table->traits.behavior.partnerOf(0) == 1U);
    CHECK_FALSE(table->traits.behavior.partnerOf(1));
    CHECK_FALSE(table->traits.behavior.turnOf(0));

    const model::Insert insert{table, {1000, 0}, 1, 1, {}};
    const auto grips = model::blockGrips(insert);
    REQUIRE(grips.size() == 2);
    CHECK(grips[0].kind == model::BlockGrip::Kind::Pair);
    CHECK(near(grips[0].position, {1100, 50}));
    const auto pulled = model::withGripPulled(insert, 0, {1200, 80});
    CHECK(model::lengthOf(*pulled.block, 0) == Approx(200));
    CHECK(model::lengthOf(*pulled.block, 1) == Approx(80));
    CHECK(pulled.boundingBox().max.distanceTo({1200, 80}) < 1e-9);

    // It is pulled along the block when something else has turned it.
    const auto turned = model::withGripPulled(model::Insert{model::withValues(table, {{100}, {50}, {kRight}}), {}, 1, 1, {}}, 0, {-70, 120});
    CHECK(model::lengthOf(*turned.block, 0) == Approx(120));
    CHECK(model::lengthOf(*turned.block, 1) == Approx(70));

    const auto& behavior = table->traits.behavior;
    const std::vector<model::BlockValue> values{{120}, {70}, {kRight}};
    const auto shown = model::shownParameters(behavior, values);
    CHECK(near(shown[0].end, {-70, 120}));
    CHECK(near(shown[1].end, shown[0].end));
    const auto back = model::valuesShownAs(behavior, shown);
    REQUIRE(back);
    CHECK((*back)[0].x == Approx(120));
    CHECK((*back)[1].x == Approx(70));
    CHECK((*back)[2].x == Approx(kRight));

    SECTION("which grows from the middle too") {
        for (std::size_t i : {0U, 1U}) {
            traits.behavior.parameters[i].bothWays = true;
        }
        const auto both = model::makeBlock("Table", {}, table->entities, traits);
        const auto grown = model::withGripPulled(model::Insert{both, {}, 1, 1, {}}, 0, {150, 60});
        CHECK(model::lengthOf(*grown.block, 0) == Approx(200));
        CHECK(model::lengthOf(*grown.block, 1) == Approx(70));
    }
    SECTION("unless one of them is off in the look") {
        traits.behavior.parameters[1].offIn = 1;
        CHECK_FALSE(traits.behavior.partnerOf(0));
    }
}

TEST_CASE("An array along a width and a height fills rows", "[model][blocks][parameters]") {
    model::BlockTraits traits;
    traits.behavior.parameters = pairOf({10, -20});
    traits.behavior.parameters[0].actions = {{{{-1, -21}, {11, 1}}, 1.0, false, Action::Array, 10}};
    traits.behavior.parameters[1].actions = {{{{-1, -21}, {11, 1}}, 1.0, false, Action::Array, 20}};
    const auto grid = model::makeBlock("Grid", {}, {part(geometry::Polyline::makeRectangle({0, -20}, {10, 0}))}, traits);
    const auto wide = model::withValues(grid, {{35}, {40}});
    CHECK(wide->entities.size() == 6);
    const model::Insert insert{wide, {}, 1, 1, {}};
    CHECK(near(insert.boundingBox().min, {0, -40}));
    CHECK(near(insert.boundingBox().max, {30, 0}));
}

TEST_CASE("A length and an angle share a grip", "[model][blocks][parameters]") {
    model::BlockTraits traits;
    traits.behavior.parameters = polar(100);
    auto& length = traits.behavior.parameters[0];
    const geometry::BoundingBox end{{95, -5}, {105, 5}};
    const geometry::BoundingBox label{{110, -5}, {120, 5}};
    length.actions = {{end, 1.0, false}, {label, 1.0, false, Action::Move}};
    const auto leader = model::makeBlock("Leader", {}, {
        part(geometry::Circle{{0, 0}, 10}), part(geometry::LineSegment{{10, 0}, {100, 0}}), part(geometry::LineSegment{{112, 0}, {118, 0}})
    }, traits);
    REQUIRE(leader->traits.behavior.turnOf(0) == 1U);
    const model::Insert insert{leader, {}, 1, 1, {}};
    REQUIRE(model::blockGrips(insert).size() == 1);

    const auto pulled = model::withGripPulled(insert, 0, {0, 150});
    CHECK(model::parameterValue(*pulled.block, 0).x == Approx(150));
    CHECK(model::parameterValue(*pulled.block, 1).x == Approx(kRight));
    // The line turns as a whole, the label is only moved with the end.
    CHECK(near(lineOf(*pulled.block, 1).start, {0, 10}));
    CHECK(near(lineOf(*pulled.block, 1).end, {0, 150}));
    CHECK(near(lineOf(*pulled.block, 2).start, {12, 150}));
    CHECK(near(lineOf(*pulled.block, 2).end, {18, 150}));
    CHECK(near(model::blockGrips(pulled)[0].position, {0, 150}));

    // The same length in another direction.
    const auto round = model::withGripPulled(insert, 0, {-100, 0});
    CHECK(near(lineOf(*round.block, 1).end, {-100, 0}));
    CHECK(near(lineOf(*round.block, 2).start, {-88, 0}));

    const auto& behavior = leader->traits.behavior;
    const auto back = model::valuesShownAs(behavior, model::shownParameters(behavior, {{150}, {kRight}}));
    REQUIRE(back);
    CHECK((*back)[0].x == Approx(150));
    CHECK((*back)[1].x == Approx(kRight));
}
