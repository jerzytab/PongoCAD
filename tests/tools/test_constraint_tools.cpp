#include "fake_host.hpp"

#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/BlockTies.hpp>
#include <microcad/tools/EntityProperties.hpp>

#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <numbers>
#include <string_view>
#include <tuple>
#include <vector>

using namespace microcad::test;
using Catch::Approx;
using Tie = model::ConstraintKind;
using Measure = model::MeasureKind;

namespace {

std::unique_ptr<microcad::tools::Tool> begun(FakeHost& host, std::unique_ptr<microcad::tools::Tool> tool) {
    tool->start(host);
    return tool;
}

model::EntityId add(FakeHost& host, model::EntityGeometry geometry) {
    return host.doc.addEntity(std::move(geometry), model::LayerId{1});
}

geo::LineSegment lineIn(const FakeHost& host, model::EntityId id) {
    return std::get<geo::LineSegment>(host.doc.findEntity(id)->geometry);
}

} // namespace

TEST_CASE("GEOMCONSTRAINT ties objects of the block being edited", "[tools][constraints]") {
    FakeHost host;
    host.doc.setBlockBehavior(model::BlockBehavior{});
    const auto base = add(host, geo::LineSegment{{0, 0}, {100, 0}});
    const auto slanted = add(host, geo::LineSegment{{10, 30}, {90, 50}});
    auto tool = started(ToolKind::Constraint, host);
    CHECK_FALSE(tool->acquiresPoints());
    CHECK_FALSE(tool->onKeyword(host, "X"));
    CHECK(tool->onKeyword(host, "A"));
    tool->onPoint(host, {50, 200}); // nothing there
    tool->onPoint(host, {50, 0});
    tool->onPoint(host, {50, 40});
    REQUIRE(host.doc.blockBehavior()->constraints.size() == 1);
    CHECK(lineIn(host, slanted).start.y == Approx(lineIn(host, slanted).end.y)); // the second line has turned
    CHECK(lineIn(host, base).end.y == 0.0);

    // The same again is not added; the tool goes on until Enter.
    const auto middle = geo::midpoint(lineIn(host, slanted).start, lineIn(host, slanted).end);
    tool->onPoint(host, {50, 0});
    tool->onPoint(host, middle);
    CHECK(host.doc.blockBehavior()->constraints.size() == 1);
    tool->finish(host);
    CHECK(tool->isFinished());

    // Joined ends: the second object comes to the first.
    tool = begun(host, microcad::tools::makeConstraintTool(Tie::Coincident));
    tool->onPoint(host, {99.5, 0});
    tool->onPoint(host, lineIn(host, slanted).end);
    CHECK(lineIn(host, slanted).end.distanceTo({100, 0}) < 1e-9);

    // A point on a line, clicked away from its ends.
    const auto circle = add(host, geo::Circle{{40, 60}, 5});
    tool = begun(host, microcad::tools::makeConstraintTool(Tie::Coincident));
    tool->onPoint(host, {45, 60}); // the only point of a circle is its centre
    tool->onPoint(host, {0, 0});
    CHECK(std::get<geo::Circle>(host.doc.findEntity(circle)->geometry).center.distanceTo(lineIn(host, base).start) < 1e-6);
}

TEST_CASE("Horizontal takes a line or two points", "[tools][constraints]") {
    FakeHost host;
    host.doc.setBlockBehavior(model::BlockBehavior{});
    const auto line = add(host, geo::LineSegment{{0, 0}, {100, 10}});
    auto tool = begun(host, microcad::tools::makeConstraintTool(Tie::Horizontal));
    tool->onPoint(host, {50, 5});
    CHECK(lineIn(host, line).start.y == Approx(lineIn(host, line).end.y));
    const auto one = add(host, geo::Circle{{0, 100}, 5});
    const auto other = add(host, geo::Circle{{50, 120}, 5});
    CHECK(tool->onKeyword(host, "P"));
    tool->onPoint(host, {5, 100});
    tool->onPoint(host, {55, 120});
    CHECK(std::get<geo::Circle>(host.doc.findEntity(one)->geometry).center.y == 100.0);
    CHECK(std::get<geo::Circle>(host.doc.findEntity(other)->geometry).center.y == Approx(100.0));
}

TEST_CASE("Objects of a drawing are tied without a block", "[tools][constraints]") {
    FakeHost host;
    const auto base = add(host, geo::LineSegment{{0, 0}, {100, 0}});
    const auto slanted = add(host, geo::LineSegment{{10, 30}, {90, 50}});
    auto tool = started(ToolKind::Constraint, host);
    CHECK(tool->onKeyword(host, "A"));
    tool->onPoint(host, {50, 0});
    tool->onPoint(host, {50, 40});
    CHECK(host.doc.blockBehavior() == nullptr);
    REQUIRE(host.doc.ties().constraints.size() == 1);
    CHECK(lineIn(host, slanted).start.y == Approx(lineIn(host, slanted).end.y));

    host.selected = {base, slanted};
    (void)started(ToolKind::AutoConstrain, host);
    CHECK(host.doc.ties().constraints.size() == 3); // both are level
    (void)started(ToolKind::RemoveConstraints, host);
    CHECK(host.doc.ties().constraints.empty());
    CHECK(host.doc.entityCount() == 2);
}

TEST_CASE("DIMCONSTRAINT adds a dimension that objects fit themselves to", "[tools][constraints]") {
    FakeHost host;
    host.doc.setBlockBehavior(model::BlockBehavior{});
    const auto base = add(host, geo::LineSegment{{0, 0}, {100, 0}});
    const auto side = add(host, geo::LineSegment{{0, 0}, {30, 40}});

    auto tool = started(ToolKind::DimensionalConstraint, host);
    tool->onPoint(host, {60, 0}); // the whole line
    REQUIRE(tool->wantsText());
    tool->onText(host, "-5"); // asks again
    tool->onText(host, "Height / 2"); // there is no such name
    tool->onText(host, "150");
    REQUIRE(tool->wantsText());
    tool->onText(host, " Width ");
    CHECK(tool->isFinished());
    CHECK(lineIn(host, base).end.distanceTo({150, 0}) < 1e-9);
    REQUIRE(host.doc.blockBehavior()->parameters.size() == 1);
    CHECK(host.doc.blockBehavior()->parameters[0].name == "Width");
    CHECK(host.doc.blockBehavior()->parameters[0].drawn() == Approx(150.0));

    // The same length for the second time says nothing new.
    tool = begun(host, microcad::tools::makeMeasureTool(Measure::Distance));
    tool->onPoint(host, {60, 0});
    CHECK_FALSE(tool->onNumber(host, 100, {}));
    tool->cancel(host);

    tool = begun(host, microcad::tools::makeMeasureTool(std::nullopt));
    CHECK(tool->onKeyword(host, "N"));
    tool->onPoint(host, {60, 0});
    tool->onPoint(host, {15, 20});
    CHECK(tool->numberKind() == microcad::tools::NumberKind::Turn);
    CHECK(tool->onNumber(host, 90, {}));
    tool->finish(host); // a name of its own
    CHECK(tool->isFinished());
    REQUIRE(host.doc.blockBehavior()->parameters.size() == 2);
    CHECK(host.doc.blockBehavior()->parameters[1].drawnValue().x == Approx(std::numbers::pi / 2));
    const auto a = lineIn(host, base);
    const auto b = lineIn(host, side);
    CHECK(std::abs((a.end - a.start).dot(b.end - b.start)) < 1e-6);

    const auto hole = add(host, geo::Circle{{300, 300}, 12});
    tool = begun(host, microcad::tools::makeMeasureTool(Measure::Diameter));
    tool->onPoint(host, {60, 0}); // not a circle
    tool->onPoint(host, {312, 300});
    CHECK(tool->onNumber(host, 40, {}));
    tool->onText(host, "Hole");
    CHECK(std::get<geo::Circle>(host.doc.findEntity(hole)->geometry).radius == Approx(20.0));
}

TEST_CASE("Editing commands win over constraints", "[tools][constraints]") {
    FakeHost host;
    const auto base = add(host, geo::LineSegment{{0, 0}, {100, 0}});
    const auto side = add(host, geo::LineSegment{{100, 0}, {100, 80}});
    host.selected = {base, side};
    (void)started(ToolKind::AutoConstrain, host);
    host.selected.clear();
    REQUIRE(host.doc.ties().constraints.size() == 3);

    SECTION("TRIM") {
        (void)add(host, geo::LineSegment{{70, -10}, {70, 10}});
        started(ToolKind::Trim, host)->onPoint(host, {90, 0});
        CHECK(lineIn(host, base).end.distanceTo({70, 0}) < 1e-9);
        CHECK(lineIn(host, side).start.distanceTo({100, 0}) < 1e-9);
        CHECK(host.doc.ties().constraints.size() == 2);
    }
    SECTION("FILLET") {
        host.toolSettings.filletRadius = 10;
        auto tool = started(ToolKind::Fillet, host);
        tool->onPoint(host, {50, 0});
        tool->onPoint(host, {100, 50});
        CHECK(host.doc.entityCount() == 3);
        CHECK(lineIn(host, base).end.distanceTo({90, 0}) < 1e-9);
        CHECK(lineIn(host, side).start.distanceTo({100, 10}) < 1e-9);
        CHECK(host.doc.ties().constraints.size() == 2);
    }
    SECTION("OFFSET") {
        auto tool = started(ToolKind::Offset, host);
        (void)tool->onNumber(host, 5, {});
        tool->onPoint(host, {50, 0});
        tool->onPoint(host, {50, 20});
        CHECK(host.doc.entityCount() == 3);
        CHECK(host.doc.ties().constraints.size() == 3); // no copy
    }
}

TEST_CASE("Dimensions set the shape of a drawing without a block", "[tools][constraints][formulas]") {
    FakeHost host;
    const auto base = add(host, geo::LineSegment{{0, 0}, {100, 0}});
    const auto side = add(host, geo::LineSegment{{0, 50}, {0, 90}});
    auto tool = started(ToolKind::DimensionalConstraint, host);
    tool->onPoint(host, {60, 0});
    tool->onText(host, "150");
    tool->onText(host, "W");
    CHECK(tool->isFinished());
    tool = started(ToolKind::DimensionalConstraint, host);
    tool->onPoint(host, {0, 65});
    tool->onText(host, "W / 3");
    tool->onText(host, "H");
    CHECK(host.doc.blockBehavior() == nullptr);
    REQUIRE(host.doc.ties().parameters.size() == 2);
    CHECK(lineIn(host, side).length() == Approx(50));

    // Another value: what counts from it follows, though it is not tied to it.
    tool = begun(host, microcad::tools::makeMeasureValueTool("W"));
    CHECK(tool->wantsText());
    CHECK(host.prompts.back().find("150") != std::string::npos);
    tool->onText(host, "-1");
    CHECK_FALSE(tool->isFinished());
    tool->onText(host, "W + 1"); // depends on itself
    CHECK_FALSE(tool->isFinished());
    tool->onText(host, "300");
    CHECK(tool->isFinished());
    CHECK(lineIn(host, base).length() == Approx(300));
    CHECK(lineIn(host, side).length() == Approx(100));

    tool = begun(host, microcad::tools::makeMeasureValueTool("H"));
    tool->finish(host); // stays as it is
    CHECK(host.doc.ties().parameters[1].formula == "W / 3");
    tool = begun(host, microcad::tools::makeMeasureValueTool("H"));
    CHECK(tool->onNumber(host, 20, {})); // a number in place of the formula
    CHECK(host.doc.ties().parameters[1].formula.empty());
    CHECK(lineIn(host, side).length() == Approx(20));
    CHECK(begun(host, microcad::tools::makeMeasureValueTool("X"))->isFinished());
}

TEST_CASE("AUTOCONSTRAIN finds and DELCONSTRAINT removes", "[tools][constraints]") {
    FakeHost host;
    host.doc.setBlockBehavior(model::BlockBehavior{});
    host.selected = {
        add(host, geo::LineSegment{{0, 0}, {100, 0}}), add(host, geo::LineSegment{{100, 0}, {100, 50}}),
        add(host, geo::LineSegment{{100, 50}, {0, 0}})
    };
    CHECK(started(ToolKind::AutoConstrain, host)->isFinished());
    CHECK(host.doc.blockBehavior()->constraints.size() == 5);
    CHECK(started(ToolKind::AutoConstrain, host)->isFinished()); // nothing new
    CHECK(host.doc.blockBehavior()->constraints.size() == 5);

    host.selected = {host.selected.front()};
    CHECK(started(ToolKind::RemoveConstraints, host)->isFinished());
    CHECK(host.doc.blockBehavior()->constraints.size() == 2);
}

TEST_CASE("DIMCONSTRAINT takes a formula instead of a value", "[tools][constraints][formulas]") {
    FakeHost host;
    host.doc.setBlockBehavior(model::BlockBehavior{});
    add(host, geo::LineSegment{{0, 0}, {100, 0}});
    const auto hole = add(host, geo::Circle{{300, 300}, 12});
    auto tool = begun(host, microcad::tools::makeMeasureTool(Measure::Distance));
    tool->onPoint(host, {60, 0});
    tool->onText(host, "");
    tool->onText(host, "Width");
    tool = begun(host, microcad::tools::makeMeasureTool(Measure::Radius));
    tool->onPoint(host, {312, 300});
    tool->onText(host, " Width/4 ");
    tool->onText(host, "R");
    CHECK(tool->isFinished());
    REQUIRE(host.doc.blockBehavior()->parameters.size() == 2);
    CHECK(host.doc.blockBehavior()->parameters[1].formula == "Width/4");
    CHECK(std::get<geo::Circle>(host.doc.findEntity(hole)->geometry).radius == Approx(25.0));
}

TEST_CASE("Properties leave out dimensions that never change", "[tools][constraints][properties]") {
    FakeHost host;
    model::Entity ring;
    ring.id = model::EntityId{1};
    ring.geometry = geo::Circle{{0, 0}, 10};
    auto pin = ring;
    pin.id = model::EntityId{2};
    model::BlockTraits traits;
    for (const auto& [id, name, formula] : {std::tuple{1ULL, "R", ""}, std::tuple{2ULL, "Half", "R/2"}, std::tuple{2ULL, "Pin", "5"}}) {
        model::BlockParameter p;
        p.name = name;
        p.measure = model::BlockMeasure{p.name == "Pin" ? Measure::Diameter : Measure::Radius, {{model::EntityId{id}, 0, model::ConstraintSpot::Curve}}};
        p.formula = formula;
        traits.behavior.parameters.push_back(p);
    }
    traits.behavior.parameters[2].measure->places[0].object = model::EntityId{3};
    auto axle = ring;
    axle.id = model::EntityId{3};
    const auto block = model::makeBlock("Ring", {}, {ring, pin, axle}, traits);
    REQUIRE(block->traits.behavior.parameters.size() == 3);
    const auto id = add(host, model::Insert{block, {}, 1, 1, {}});
    const auto sheet = microcad::tools::describeSelection(host.doc, std::vector{id});
    const auto shown = [&](std::string_view name) { return std::ranges::any_of(sheet.rows, [&](const auto& row) { return row.label == name; }); };
    CHECK(shown("R"));
    CHECK(shown("Half"));
    CHECK_FALSE(shown("Pin"));
}
