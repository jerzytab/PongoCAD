#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/BlockFormulas.hpp>
#include <pongocad/core/model/BlockTies.hpp>
#include <pongocad/core/model/Calculator.hpp>

#include <numbers>
#include <string>
#include <utility>
#include <vector>

using namespace pongocad::core;
using Catch::Matchers::WithinAbs;
using Spot = model::ConstraintSpot;

namespace {

model::BlockParameter side(std::string name, std::uint64_t line, std::string formula = {}) {
    model::BlockParameter p;
    p.name = std::move(name);
    p.measure = model::BlockMeasure{model::MeasureKind::Distance, {{model::EntityId{line}, 0, Spot::Start}, {model::EntityId{line}, 0, Spot::End}}};
    p.formula = std::move(formula);
    return p;
}

/// Four lines around 0,0 - 100,50, with the width W and the height H = W / 2.
std::vector<model::Entity> frame() {
    std::vector<model::Entity> out;
    const std::vector<geometry::Vec2> corners{{0, 0}, {100, 0}, {100, 50}, {0, 50}, {0, 0}};
    for (std::size_t i = 0; i < 4; ++i) {
        model::Entity line;
        line.id = model::EntityId{i + 1};
        line.geometry = geometry::LineSegment{corners[i], corners[i + 1]};
        out.push_back(std::move(line));
    }
    return out;
}

model::BlockBehavior halved(std::string formula = "W / 2") {
    model::BlockBehavior out;
    out.constraints = model::constraintsFound(frame(), {});
    out.parameters = {side("W", 1), side("H", 2, std::move(formula))};
    return out;
}

model::BlockPtr blockOf(model::BlockBehavior behavior) {
    model::BlockTraits traits;
    traits.behavior = std::move(behavior);
    return model::makeBlock("B", {}, frame(), std::move(traits));
}

double counted(const std::string& formula, const std::vector<model::CalcName>& names) {
    const auto value = model::calculateFormula(formula, names);
    INFO(formula << ": " << (value ? "" : value.error()));
    REQUIRE(value);
    return *value;
}

} // namespace

TEST_CASE("Formulas know values by their names", "[calculator][formulas]") {
    const std::vector<model::CalcName> names{{"W", 100}, {"W3", 7}, {"Width", 40}, {"Width 1", 60}, {"Szeroko\u015b\u0107", 30}, {"min", 5}, {"e", 3}, {"2x", 9}};
    CHECK(counted("W / 10", names) == 10);
    CHECK(counted("W - 2 * W3", names) == 86);
    CHECK(counted("2W3 + W", names) == 114);
    CHECK(counted("Width 1 - Width", names) == 20);
    CHECK(counted("min(W; W3) + Szeroko\u015b\u0107", names) == 37);
    CHECK(counted("2e3 + 2e", names) == 2006);
    CHECK(counted("W*0,5", names) == 50);
    for (const auto* wrong : {"w", "Width 10", "ans", "mem", "[1,2]", "2x", "", "W W3 +", "W12"}) {
        INFO(wrong);
        CHECK_FALSE(model::calculateFormula(wrong, names));
    }
    CHECK_FALSE(model::canBeInFormula("Sin"));
    CHECK_FALSE(model::canBeInFormula("2x"));
    CHECK(model::canBeInFormula("\u0141uk"));
    CHECK(model::namesUsed("Width 1+W*2e3-e", names).size() == 3);
}

TEST_CASE("A dimension with a formula follows the other ones", "[constraints][formulas]") {
    const auto block = blockOf(halved());
    const auto wide = model::withLengths(block, {240, 999}); // its own value is not taken
    CHECK_THAT(model::lengthOf(*wide, 1), WithinAbs(120, 1e-9));
    CHECK(std::get<geometry::LineSegment>(wide->entities[1].geometry).end.distanceTo({240, 120}) < 1e-8);
    CHECK(model::withLengths(block, {100, 70}) == block);
    CHECK(model::withLengths(wide, {240, 70}) == wide);

    const model::Insert insert{wide, {}, 1.0, 1.0, {}};
    CHECK(model::blockGrips(insert).size() == 1);

    // No height for this width: the insert stays as it was.
    const auto less = blockOf(halved("W - 50"));
    const auto some = model::withLengths(less, {80});
    CHECK_THAT(model::lengthOf(*some, 1), WithinAbs(30, 1e-9));
    CHECK_THAT(model::lengthOf(*model::withLengths(some, {40}), 0), WithinAbs(80, 1e-9));
}

TEST_CASE("Formulas use variables and angles in degrees", "[formulas]") {
    auto behavior = halved("half + sin(Turn) * 10");
    behavior.variables = {{"half", "full / 2"}, {"full", "W"}};
    model::BlockParameter turn{"Turn", {0, 0}, {10, 0}};
    turn.kind = model::BlockParameterKind::Turn;
    behavior.parameters.push_back(turn);
    const auto results = model::withFormulas(behavior, {{100, 0}, {}, {std::numbers::pi / 6.0, 0}});
    REQUIRE(results);
    CHECK_THAT(results->values[1].x, WithinAbs(55, 1e-9));
    CHECK(results->variables == std::vector<double>{50, 100});

    behavior.variables[1].formula = "half";
    CHECK_FALSE(model::withFormulas(behavior, {}));
    behavior.variables[1].formula = "nothing";
    REQUIRE_FALSE(model::withFormulas(behavior, {}));
    CHECK(model::withFormulas(behavior, {}).error().name == "full");
}

TEST_CASE("Formulas keep the last value of what is removed", "[formulas]") {
    auto behavior = halved("2W/4 + gap");
    behavior.parameters[0].end = {100, 0};
    behavior.variables = {{"gap", "-W / 10"}};
    CHECK(model::renamedInFormula("2W/4 + gap", behavior, "W", "Breadth") == "2Breadth/4 + gap");
    CHECK(model::removeParameters(behavior, [](const auto& p) { return p.name == "W"; }) == 1);
    CHECK(behavior.parameters[0].formula == "2(100)/4 + gap");
    CHECK(behavior.variables[0].formula == "-(100) / 10");
    model::removeVariable(behavior, "gap");
    CHECK(behavior.parameters[0].formula == "2(100)/4 + (-10)");
    CHECK(behavior.variables.empty());
}

TEST_CASE("Tables do not set what a formula counts", "[formulas]") {
    auto behavior = halved();
    behavior.choices = {{"Size", {}, {"W", "H"}, {{"A", {100, 50}}, {"B", {200, 100}}}}};
    behavior.tidy();
    REQUIRE(behavior.choices.size() == 1);
    CHECK(behavior.choices[0].parameters == std::vector<std::string>{"W"});
    const auto block = model::withRow(blockOf(behavior), behavior.choices[0], 1);
    CHECK_THAT(model::lengthOf(*block, 1), WithinAbs(100, 1e-9));
}

TEST_CASE("Formulas hold while the block is edited", "[commands][constraints][formulas]") {
    model::Document doc;
    commands::UndoStack undo;
    for (const auto& entity : frame()) {
        doc.addEntity(entity.geometry);
    }
    doc.setBlockBehavior(model::BlockBehavior{});
    auto added = commands::tieBlock(doc, halved("W / 4"), {}, {}, "Test");
    REQUIRE(added);
    undo.executeAndPush(std::move(*added), doc);
    const auto height = [&] { return doc.blockBehavior()->parameters[1].drawn(); };
    CHECK_THAT(height(), WithinAbs(25, 1e-8));

    // A bigger frame has another width, which the height follows.
    std::vector<model::Entity> before(doc.entities().begin(), doc.entities().end());
    auto after = before;
    for (auto& entity : after) {
        entity.geometry = model::scaleGeometry(entity.geometry, {}, 2.0);
    }
    undo.executeAndPush(std::make_unique<commands::ModifyEntitiesCommand>(before, after, "Test"), doc);
    CHECK_THAT(height(), WithinAbs(doc.blockBehavior()->parameters[0].drawn() / 4, 1e-7));

    CHECK_FALSE(commands::tieBlock(doc, halved("W / 0"), {}, {}, "Test"));
    CHECK_FALSE(commands::tieBlock(doc, halved("H"), {}, {}, "Test"));
}
