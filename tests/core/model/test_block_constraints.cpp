#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/BlockTies.hpp>
#include <microcad/core/model/ConstraintSolver.hpp>

#include <chrono>
#include <numbers>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace microcad::core;
using geometry::Vec2;
using Catch::Matchers::WithinAbs;
using Spot = model::ConstraintSpot;
using Tie = model::ConstraintKind;
using Measure = model::MeasureKind;

namespace {

model::ConstraintPlace at(std::uint64_t id, Spot spot = Spot::Curve, std::uint32_t part = 0) {
    return {model::EntityId{id}, part, spot};
}

model::BlockParameter dimension(std::string name, Measure kind, std::vector<model::ConstraintPlace> places) {
    model::BlockParameter p;
    p.name = std::move(name);
    p.kind = kind == Measure::Angle ? model::BlockParameterKind::Turn : model::BlockParameterKind::Length;
    p.measure = model::BlockMeasure{kind, std::move(places)};
    return p;
}

std::vector<model::Entity> numbered(std::vector<model::EntityGeometry> shapes) {
    std::vector<model::Entity> out;
    for (auto& shape : shapes) {
        out.push_back({.id = model::EntityId{out.size() + 1}, .geometry = std::move(shape)});
    }
    return out;
}

model::BlockPtr blockOf(std::vector<model::EntityGeometry> shapes, model::BlockBehavior behavior) {
    model::BlockTraits traits;
    traits.behavior = std::move(behavior);
    return model::makeBlock("B", {}, numbered(std::move(shapes)), std::move(traits));
}

geometry::LineSegment lineOf(const model::BlockPtr& block, std::size_t i) {
    return std::get<geometry::LineSegment>(block->entities.at(i).geometry);
}
geometry::Arc arcOf(const model::BlockPtr& block, std::size_t i) {
    return std::get<geometry::Arc>(block->entities.at(i).geometry);
}

void checkPoint(const Vec2& point, const Vec2& wanted) {
    INFO("(" << point.x << ", " << point.y << ") instead of (" << wanted.x << ", " << wanted.y << ")");
    CHECK(point.distanceTo(wanted) < 1e-8);
}

/// Four lines around 0,0 - 100,50.
std::vector<model::EntityGeometry> frame() {
    return {
        geometry::LineSegment{{0, 0}, {100, 0}}, geometry::LineSegment{{100, 0}, {100, 50}},
        geometry::LineSegment{{100, 50}, {0, 50}}, geometry::LineSegment{{0, 50}, {0, 0}}
    };
}

model::BlockBehavior framed() {
    model::BlockBehavior out;
    const auto entities = numbered(frame());
    out.constraints = model::constraintsFound(entities, {});
    out.parameters = {
        dimension("Width", Measure::Horizontal, {at(1, Spot::Start), at(1, Spot::End)}),
        dimension("Height", Measure::Distance, {at(2, Spot::Start), at(2, Spot::End)})
    };
    return out;
}

} // namespace

TEST_CASE("Constraints are found in what is drawn", "[constraints]") {
    const auto found = model::constraintsFound(numbered(frame()), {});
    CHECK(std::ranges::count(found, Tie::Coincident, &model::BlockConstraint::kind) == 4);
    CHECK(std::ranges::count(found, Tie::Horizontal, &model::BlockConstraint::kind) == 2);
    CHECK(std::ranges::count(found, Tie::Vertical, &model::BlockConstraint::kind) == 2);
    CHECK(found.size() == 8);
    CHECK(model::constraintsFound(numbered(frame()), found).empty());

    // A slot turned aside: its sides are parallel and touch the arcs.
    const auto turned = [](model::EntityGeometry shape) { return model::rotateGeometry(shape, {}, geometry::Angle::fromDegrees(30)); };
    const auto half = [](double from) { return std::pair{geometry::Angle::fromDegrees(from), geometry::Angle::fromDegrees(from + 180)}; };
    const auto slot = model::constraintsFound(
        numbered({
            turned(geometry::LineSegment{{0, 10}, {50, 10}}), turned(geometry::LineSegment{{0, -10}, {50, -10}}),
            turned(geometry::Arc{{0, 0}, 10, half(90).first, half(90).second}), turned(geometry::Arc{{50, 0}, 10, half(-90).first, half(-90).second})
        }),
        {}
    );
    CHECK(std::ranges::count(slot, Tie::Tangent, &model::BlockConstraint::kind) == 4);
    CHECK(std::ranges::count(slot, Tie::Parallel, &model::BlockConstraint::kind) == 1);
    CHECK(std::ranges::count(slot, Tie::Coincident, &model::BlockConstraint::kind) == 4);
}

TEST_CASE("Objects of a block fit themselves to its dimensions", "[constraints]") {
    const auto block = blockOf(frame(), framed());
    CHECK_THAT(model::lengthOf(*block, 0), WithinAbs(100.0, 1e-12));
    CHECK_THAT(model::lengthOf(*block, 1), WithinAbs(50.0, 1e-12));
    CHECK(model::withLengths(block, {100, 50}) == block);

    const auto wide = model::withLengths(block, {240, 30});
    checkPoint(lineOf(wide, 0).start, {0, 0}); // the first point of the first dimension stays
    checkPoint(lineOf(wide, 0).end, {240, 0});
    checkPoint(lineOf(wide, 2).start, {240, 30});
    checkPoint(lineOf(wide, 2).end, {0, 30});
    CHECK(wide->traits == block->traits);

    // The shape depends on the values only, not on the way to them.
    const auto again = model::withLengths(model::withLengths(wide, {10, 400}), {240, 30});
    checkPoint(lineOf(again, 2).start, {240, 30});
    CHECK(model::withLengths(wide, {100, 50}) == block);
}

TEST_CASE("A fixed point holds the block", "[constraints]") {
    auto behavior = framed();
    behavior.constraints.push_back({Tie::Fixed, {at(3, Spot::Start)}});
    const auto wide = model::withLengths(blockOf(frame(), behavior), {240, 30});
    checkPoint(lineOf(wide, 2).start, {100, 50});
    checkPoint(lineOf(wide, 0).start, {-140, 20});
}

TEST_CASE("Grips of measured lengths are where the objects are", "[constraints]") {
    model::Insert insert{blockOf(frame(), framed()), {10, 20}};
    auto grips = model::blockGrips(insert);
    REQUIRE(grips.size() == 2);
    checkPoint(grips[1].position, {110, 70});
    insert = model::withGripPulled(insert, 0, {210, 33});
    CHECK_THAT(model::lengthOf(*insert.block, 0), WithinAbs(200.0, 1e-9));
    grips = model::blockGrips(insert);
    checkPoint(grips[0].position, {210, 20});
    checkPoint(grips[1].position, {210, 70}); // the side it measures has moved
    insert = model::withGripPulled(insert, 1, {0, 45});
    CHECK_THAT(model::lengthOf(*insert.block, 1), WithinAbs(25.0, 1e-9));
    CHECK_THAT(model::lengthOf(*insert.block, 0), WithinAbs(200.0, 1e-9));
}

TEST_CASE("Sides of polylines are tied like lines", "[constraints]") {
    model::BlockBehavior behavior;
    for (const std::uint32_t side : {0U, 2U}) {
        behavior.constraints.push_back({Tie::Horizontal, {at(1, Spot::Curve, side)}});
        behavior.constraints.push_back({Tie::Vertical, {at(1, Spot::Curve, side + 1)}});
    }
    // A circle in the middle of the rectangle: over the middle of one side and beside that of another.
    behavior.constraints.push_back({Tie::Vertical, {at(1, Spot::Middle, 0), at(2, Spot::Centre)}});
    behavior.constraints.push_back({Tie::Horizontal, {at(1, Spot::Middle, 1), at(2, Spot::Centre)}});
    behavior.parameters = {
        dimension("Width", Measure::Distance, {at(1, Spot::Start, 0), at(1, Spot::End, 0)}),
        dimension("Height", Measure::Distance, {at(1, Spot::Start, 1), at(1, Spot::End, 1)}),
        dimension("Hole", Measure::Diameter, {at(2)})
    };
    const auto block = blockOf({geometry::Polyline::makeRectangle({0, 0}, {100, 40}), geometry::Circle{{50, 20}, 5}}, behavior);
    REQUIRE(block->traits.behavior.constraints.size() == 6);
    CHECK_THAT(model::lengthOf(*block, 2), WithinAbs(10.0, 1e-12));
    const auto big = model::withLengths(block, {300, 90, 24});
    const auto& outline = std::get<geometry::Polyline>(big->entities[0].geometry);
    checkPoint(outline.vertices[0].position, {0, 0});
    checkPoint(outline.vertices[2].position, {300, 90});
    const auto& hole = std::get<geometry::Circle>(big->entities[1].geometry);
    checkPoint(hole.center, {150, 45});
    CHECK_THAT(hole.radius, WithinAbs(12.0, 1e-9));
}

TEST_CASE("Rounded corners keep their radius and touch the sides", "[constraints]") {
    // The corner of a steel section: an upright and a flange with an arc between.
    model::BlockBehavior behavior;
    std::vector<model::EntityGeometry> shapes{
        geometry::LineSegment{{0, 100}, {0, 10}},
        geometry::Arc{{10, 10}, 10, geometry::Angle::fromDegrees(180), geometry::Angle::fromDegrees(270)},
        geometry::LineSegment{{10, 0}, {80, 0}}
    };
    behavior.constraints = model::constraintsFound(numbered(shapes), {});
    REQUIRE(behavior.constraints.size() == 6);
    behavior.constraints.push_back({Tie::Fixed, {at(1, Spot::Start)}});
    behavior.parameters = {
        dimension("Height", Measure::Vertical, {at(1, Spot::Start), at(3, Spot::Start)}), dimension("R", Measure::Radius, {at(2)})
    };
    const auto block = blockOf(shapes, behavior);
    const auto high = model::withLengths(block, {250, 10});
    checkPoint(lineOf(high, 0).end, {0, -140});
    checkPoint(arcOf(high, 1).center, {10, -140});
    CHECK_THAT(arcOf(high, 1).radius, WithinAbs(10.0, 1e-9));
    checkPoint(lineOf(high, 2).start, {10, -150});

    const auto round = model::withLengths(block, {100, 25});
    checkPoint(lineOf(round, 0).end, {0, 25});
    checkPoint(arcOf(round, 1).center, {25, 25});
    checkPoint(lineOf(round, 2).start, {25, 0});
    CHECK_THAT(arcOf(round, 1).startAngle.degrees(), WithinAbs(180.0, 1e-7));

    // Without a dimension the radius stays as long as it can.
    behavior.parameters.pop_back();
    const auto free = model::withLengths(blockOf(shapes, behavior), {250});
    CHECK_THAT(arcOf(free, 1).radius, WithinAbs(10.0, 1e-9));
    checkPoint(arcOf(free, 1).center, {10, -140});
}

TEST_CASE("An angle turns the lines and holds them together", "[constraints]") {
    model::BlockBehavior behavior;
    behavior.constraints = {
        {Tie::Coincident, {at(1, Spot::Start), at(2, Spot::Start)}}, {Tie::Horizontal, {at(1)}}, {Tie::Fixed, {at(1, Spot::Start)}}
    };
    behavior.parameters = {
        dimension("Slope", Measure::Angle, {at(1), at(2)}), dimension("Arm", Measure::Distance, {at(2, Spot::Start), at(2, Spot::End)})
    };
    const auto block = blockOf({geometry::LineSegment{{0, 0}, {100, 0}}, geometry::LineSegment{{0, 0}, {50, 50}}}, behavior);
    CHECK_THAT(model::parameterValue(*block, 0).x, WithinAbs(std::numbers::pi / 4, 1e-12));
    CHECK(model::withValues(block, model::parameterValues(*block)) == block);
    const auto steep = model::withValues(block, {{2 * std::numbers::pi / 3}, {80}});
    checkPoint(lineOf(steep, 1).end, Vec2{80, 0}.rotated(geometry::Angle::fromDegrees(120)));
    checkPoint(lineOf(steep, 0).end, {100, 0});

    const model::Insert insert{steep, {}};
    const auto grips = model::blockGrips(insert);
    REQUIRE(grips.size() == 2);
    checkPoint(grips[0].position, Vec2{40, 0}.rotated(geometry::Angle::fromDegrees(120)));
    const auto pulled = model::withGripPulled(insert, 0, {0, 30});
    CHECK_THAT(model::parameterValue(*pulled.block, 0).x, WithinAbs(std::numbers::pi / 2, 1e-9));
    CHECK_THAT(model::lengthOf(*pulled.block, 1), WithinAbs(80.0, 1e-9));
}

TEST_CASE("Values that cannot be are not taken", "[constraints]") {
    auto behavior = framed();
    behavior.parameters.push_back(dimension("Cross", Measure::Distance, {at(1, Spot::Start), at(3, Spot::Start)}));
    const auto block = blockOf(frame(), behavior);
    // The width and the height tell the diagonal, so nothing else goes with them.
    CHECK(model::withLengths(block, {100, 50, 300}) == block);
    behavior.parameters.pop_back();
    const auto wide = model::withLengths(blockOf(frame(), behavior), {240, 50});
    CHECK(model::withLengths(wide, {240, 50}) == wide);
}

TEST_CASE("Constraints name the same objects after the block is numbered anew", "[constraints]") {
    auto entities = numbered(frame());
    for (auto& entity : entities) {
        entity.id.value += 40;
    }
    auto behavior = framed();
    for (auto& constraint : behavior.constraints) {
        for (auto& place : constraint.places) {
            place.object.value += 40;
        }
    }
    for (auto& p : behavior.parameters) {
        for (auto& place : p.measure->places) {
            place.object.value += 40;
        }
    }
    entities.erase(entities.begin() + 1); // the one the height measures
    model::BlockTraits traits;
    traits.behavior = behavior;
    const auto block = model::makeBlock("B", {}, entities, traits);
    REQUIRE(block->traits.behavior.parameters.size() == 1);
    CHECK(block->traits.behavior.constraints.size() == 5); // two corners and one upright side are gone
    checkPoint(lineOf(model::withLengths(block, {240}), 0).end, {240, 0});
}

TEST_CASE("Constraints hold while the block is edited", "[constraints]") {
    model::Document drawing;
    drawing.defineBlock(blockOf(frame(), framed()));
    auto contents = commands::blockContents(drawing, *drawing.findBlock("B"));
    commands::UndoStack undo;
    const auto lineIn = [&](std::uint64_t id) { return std::get<geometry::LineSegment>(contents.findEntity(model::EntityId{id})->geometry); };

    // The upper side is moved up, but the height is kept: everything goes along.
    auto moved = *contents.findEntity(model::EntityId{3});
    moved.geometry = model::translateGeometry(moved.geometry, {7, 20});
    undo.executeAndPush(std::make_unique<commands::ModifyEntitiesCommand>(std::vector{*contents.findEntity(moved.id)}, std::vector{moved}), contents);
    checkPoint(lineIn(3).start, {107, 70});
    checkPoint(lineIn(1).start, {7, 20});
    checkPoint(contents.blockBehavior()->parameters[0].start, {7, 20});
    undo.undo(contents);
    checkPoint(lineIn(1).start, {0, 0});
    checkPoint(contents.blockBehavior()->parameters[0].start, {0, 0});
    undo.redo(contents);

    // A dimension is given another value.
    auto change = commands::tieBlock(contents, *contents.blockBehavior(), {{300}, {50}}, {}, "DIMCONSTRAINT");
    REQUIRE(change);
    undo.executeAndPush(std::move(*change), contents);
    checkPoint(lineIn(1).end, {307, 20});
    CHECK_THAT(contents.blockBehavior()->parameters[0].drawn(), WithinAbs(300.0, 1e-9));

    // What is removed takes its constraints and dimensions along.
    undo.executeAndPush(std::make_unique<commands::RemoveEntitiesCommand>(std::vector{model::EntityId{2}}), contents);
    CHECK(contents.blockBehavior()->parameters.size() == 1);
    CHECK(contents.blockBehavior()->constraints.size() == 5);

    auto applied = commands::applyBlockContents(drawing, contents, "B");
    REQUIRE(applied);
    (*applied)->execute(drawing);
    const auto wide = model::withLengths(drawing.findBlock("B"), {400});
    checkPoint(lineOf(wide, 0).end, {407, 20});
    checkPoint(lineOf(wide, 1).start, {307, 70}); // tied to the width no more
}

TEST_CASE("Actions of a measured length take the other objects along", "[constraints]") {
    auto behavior = framed();
    behavior.parameters[0].actions = {{.frame = {{90, -10}, {130, 60}}, .kind = model::BlockActionKind::Move}};
    auto shapes = frame();
    shapes.push_back(geometry::Circle{{110, 25}, 5}); // tied to nothing
    const auto wide = model::withLengths(blockOf(shapes, behavior), {140, 50});
    checkPoint(lineOf(wide, 1).start, {140, 0});
    checkPoint(std::get<geometry::Circle>(wide->entities[4].geometry).center, {150, 25});
}

TEST_CASE("A dimension turned off in a look does nothing there", "[constraints]") {
    auto behavior = framed();
    behavior.looks = {"Look", {}, {{"Front", 1}, {"Plan", 2}}};
    behavior.parameters[0].offIn = 2;
    const auto wide = model::withLengths(blockOf(frame(), behavior), {240, 30});
    checkPoint(lineOf(wide, 2).start, {240, 30});
    checkPoint(lineOf(model::withLook(wide, 1), 2).start, {100, 30});
    checkPoint(lineOf(model::withLook(model::withLook(wide, 1), 0), 2).start, {240, 30});
}

TEST_CASE("Many constraints are solved quickly", "[constraints]") {
    // A row of twenty tied rectangles, each with a side of its own length.
    std::vector<model::EntityGeometry> shapes;
    for (int i = 0; i < 20; ++i) {
        shapes.push_back(geometry::Polyline::makeRectangle({i * 10.0, 0}, {i * 10.0 + 10.0, 5}));
    }
    model::BlockBehavior behavior;
    const auto entities = numbered(shapes);
    behavior.constraints = model::constraintsFound(entities, {});
    for (std::uint64_t i = 2; i <= 20; ++i) {
        behavior.constraints.push_back({Tie::Equal, {at(1, Spot::Curve, 0), at(i, Spot::Curve, 0)}});
    }
    behavior.parameters = {dimension("Field", Measure::Distance, {at(1, Spot::Start, 0), at(1, Spot::End, 0)})};
    const auto block = blockOf(shapes, behavior);
    const auto start = std::chrono::steady_clock::now();
    const auto wide = model::withLengths(block, {25});
    const auto took = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    checkPoint(std::get<geometry::Polyline>(wide->entities[19].geometry).vertices[1].position, {500, 0});
    INFO(took);
    CHECK(took < 5.0);
}

TEST_CASE("The middle of an arc can be held", "[constraints]") {
    const auto degrees = [](double value) { return geometry::Angle::fromDegrees(value); };
    model::BlockBehavior behavior;
    behavior.constraints = {
        {Tie::Fixed, {at(1, Spot::Centre)}}, {Tie::Fixed, {at(1, Spot::Start)}}, {Tie::Fixed, {at(1, Spot::End)}},
        {Tie::Coincident, {at(2, Spot::Start), at(1, Spot::Middle)}}, {Tie::Vertical, {at(2)}}
    };
    behavior.parameters = {dimension("Stem", Measure::Distance, {at(2, Spot::Start), at(2, Spot::End)})};
    const auto block = blockOf({geometry::Arc{{0, 0}, 10, degrees(0), degrees(180)}, geometry::LineSegment{{0, 10}, {0, 40}}}, behavior);
    REQUIRE(block);
    const auto longer = model::withValues(block, {{50}});
    REQUIRE(longer);
    checkPoint(lineOf(longer, 1).start, {0, 10});
    checkPoint(lineOf(longer, 1).end, {0, 60});
}
