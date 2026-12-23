// Parts of blocks that turn, are mirrored, move and are repeated, and lists of
// sizes.

#include <microcad/core/model/Block.hpp>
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
