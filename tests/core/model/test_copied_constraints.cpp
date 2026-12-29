#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/commands/Paste.hpp>
#include <pongocad/core/model/BlockTies.hpp>
#include <pongocad/core/model/Document.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <functional>
#include <vector>

using namespace pongocad::core;
using Catch::Matchers::WithinAbs;
using commands::AddEntitiesCommand;
using geometry::Vec2;
using Spec = AddEntitiesCommand::NewEntitySpec;
using Tie = model::ConstraintKind;
using Spot = model::ConstraintSpot;

namespace {

model::BlockParameter measure(std::string name, model::MeasureKind kind, model::EntityId id, std::string formula = {}) {
    model::BlockParameter p;
    p.name = std::move(name);
    p.measure = model::BlockMeasure{kind, {{id, 0, Spot::Start}, {id, 0, Spot::End}}};
    p.formula = std::move(formula);
    return p;
}

/// A tied frame 100 × 50 from 0,0: W, and H = W / n with n = 2.
struct Frame {
    model::Document doc;
    commands::UndoStack undo;
    std::vector<model::EntityId> sides;

    Frame() {
        const std::vector<Vec2> corners{{0, 0}, {100, 0}, {100, 50}, {0, 50}};
        for (std::size_t i = 0; i < 4; ++i) {
            sides.push_back(doc.addEntity(geometry::LineSegment{corners[i], corners[(i + 1) % 4]}));
        }
        model::BlockBehavior ties;
        ties.constraints = model::constraintsFound(doc.entities(), {});
        ties.parameters = {measure("W", model::MeasureKind::Horizontal, sides[0]), measure("H", model::MeasureKind::Distance, sides[1], "W / n")};
        ties.variables = {{"n", "2"}, {"unused", "7"}};
        model::measureAll(ties, model::lookupIn(doc));
        doc.setTies(std::move(ties));
    }

    std::vector<model::EntityId> copy(const std::vector<std::function<model::EntityGeometry(const model::EntityGeometry&)>>& maps) {
        const auto count = doc.entityCount();
        std::vector<Spec> specs;
        for (const auto& map : maps) {
            for (const auto id : sides) {
                const auto& entity = *doc.findEntity(id);
                specs.push_back(Spec::like(entity, map(entity.geometry)));
            }
        }
        undo.executeAndPush(std::make_unique<AddEntitiesCommand>(std::move(specs), "COPY"), doc);
        std::vector<model::EntityId> out;
        for (std::size_t i = count; i < doc.entityCount(); ++i) {
            out.push_back(doc.entities()[i].id);
        }
        return out;
    }
    void set(const std::string& name, double value) { set(doc, undo, name, value); }
    static void set(model::Document& doc, commands::UndoStack& undo, const std::string& name, double value) {
        std::vector<model::BlockValue> values;
        for (const auto& p : doc.ties().parameters) {
            values.push_back(p.name == name ? model::BlockValue{value} : p.drawnValue());
        }
        auto change = commands::tieBlock(doc, doc.ties(), std::move(values), {}, "DIMCONSTRAINT");
        REQUIRE(change);
        undo.executeAndPush(std::move(*change), doc);
    }
    [[nodiscard]] double length(model::EntityId id) const { return lengthIn(doc, id); }
    static double lengthIn(const model::Document& doc, model::EntityId id) {
        return std::get<geometry::LineSegment>(doc.findEntity(id)->geometry).length();
    }
};

const auto moved = [](Vec2 by) { return [by](const model::EntityGeometry& g) { return model::translateGeometry(g, by); }; };

} // namespace

TEST_CASE("Copies are tied as the originals are", "[constraints][formulas]") {
    Frame f;
    const auto copies = f.copy({moved({200, 0}), moved({400, 0})});
    const auto& ties = f.doc.ties();
    CHECK(ties.constraints.size() == 24);
    REQUIRE(ties.parameters.size() == 6);
    CHECK(ties.parameters[2].name == "W_2");
    CHECK(ties.parameters[3].formula == "W_2 / n");
    CHECK(ties.parameters[5].formula == "W_3 / n");
    CHECK(ties.variables.size() == 2);

    f.set("W_2", 300);
    CHECK_THAT(f.length(copies[2]), WithinAbs(300, 1e-6));
    CHECK_THAT(f.length(copies[1]), WithinAbs(150, 1e-6));
    CHECK_THAT(f.length(copies[5]), WithinAbs(50, 1e-6));
    CHECK_THAT(f.length(f.sides[0]), WithinAbs(100, 1e-6));

    f.undo.undo(f.doc);
    f.undo.undo(f.doc);
    CHECK(f.doc.entityCount() == 4);
    CHECK(f.doc.ties().parameters.size() == 2);
    f.undo.redo(f.doc);
    CHECK(f.doc.ties().parameters.size() == 6);
    CHECK(f.doc.ties().constraints.size() == 24);
}

TEST_CASE("A copy keeps only what holds in it", "[constraints][formulas]") {
    Frame f;
    SECTION("turned") {
        (void)f.copy({[](const auto& g) { return model::rotateGeometry(g, {300, 0}, geometry::Angle::fromDegrees(30)); }});
        CHECK(f.doc.ties().constraints.size() == 12); // the corners; nothing is level
        REQUIRE(f.doc.ties().parameters.size() == 3); // nor has it a width along X
        CHECK(f.doc.ties().parameters[2].name == "H_2");
        CHECK(f.doc.ties().parameters[2].formula == "W / n");
    }
    SECTION("larger") {
        const auto copies = f.copy({[](const auto& g) { return model::scaleGeometry(g, {-100, 0}, 3.0); }});
        REQUIRE(f.doc.ties().parameters.size() == 4);
        CHECK_THAT(f.doc.ties().parameters[2].drawnValue().x, WithinAbs(300, 1e-6));
        CHECK(f.doc.ties().parameters[3].formula == "W_2 / n");
        CHECK_THAT(f.length(copies[1]), WithinAbs(150, 1e-6));
    }
    SECTION("in part") {
        const auto id = f.sides[1];
        const auto& side = *f.doc.findEntity(id);
        f.undo.executeAndPush(
            std::make_unique<AddEntitiesCommand>(std::vector{Spec::like(side, model::translateGeometry(side.geometry, {50, 0}))}), f.doc
        );
        CHECK(f.doc.ties().constraints.size() == 9);
        CHECK(f.doc.ties().parameters.back().formula == "W / n"); // still counts from the original
    }
}

TEST_CASE("Mirrored arcs stay joined", "[constraints]") {
    model::Document doc;
    commands::UndoStack undo;
    const auto line = doc.addEntity(geometry::LineSegment{{0, 0}, {10, 0}});
    const auto arc = doc.addEntity(geometry::Arc{{10, 5}, 5, geometry::Angle::fromDegrees(-90), geometry::Angle::fromDegrees(0)});
    model::BlockBehavior ties;
    ties.constraints = model::constraintsFound(doc.entities(), {});
    REQUIRE(ties.constraints.size() == 3); // joined, level, tangent
    doc.setTies(ties);
    std::vector<Spec> specs;
    for (const auto id : {line, arc}) {
        const auto& entity = *doc.findEntity(id);
        specs.push_back(Spec::like(entity, model::mirrorGeometry(entity.geometry, {30, 0}, {30, 10})));
    }
    undo.executeAndPush(std::make_unique<AddEntitiesCommand>(std::move(specs), "MIRROR"), doc);
    REQUIRE(doc.ties().constraints.size() == 6);
    const auto& joined = *std::ranges::find(doc.ties().constraints.begin() + 3, doc.ties().constraints.end(), Tie::Coincident, &model::BlockConstraint::kind);
    CHECK(std::ranges::any_of(joined.places, [](const auto& place) { return place.object == model::EntityId{4} && place.spot == Spot::End; }));
}

TEST_CASE("Constraints go through the clipboard to another drawing", "[constraints][formulas]") {
    Frame f;
    auto objects = commands::copyOfObjects(f.doc, f.sides);
    CHECK(objects.ties().constraints.size() == 8);
    CHECK(objects.ties().parameters.size() == 2);
    CHECK(objects.ties().variables == std::vector<model::BlockVariable>{{"n", "2"}});

    SECTION("where the names are free") {
        model::Document other;
        commands::UndoStack undo;
        undo.executeAndPush(std::make_unique<commands::PasteCommand>(std::make_shared<const model::Document>(objects), Vec2{1000, 0}), other);
        CHECK(other.ties().constraints.size() == 8);
        CHECK(other.ties().parameters.at(0).name == "W");
        Frame::set(other, undo, "W", 240);
        CHECK_THAT(Frame::lengthIn(other, other.entities()[1].id), WithinAbs(120, 1e-6));
        undo.undo(other);
        undo.undo(other);
        CHECK(other.ties().empty());
        undo.redo(other);
        CHECK(other.ties().parameters.size() == 2);
    }
    SECTION("where they mean something else") {
        auto ties = f.doc.ties();
        ties.variables[0].formula = "5";
        ties.parameters[1].formula.clear();
        f.doc.setTies(ties);
        f.undo.executeAndPush(std::make_unique<commands::PasteCommand>(std::make_shared<const model::Document>(objects), Vec2{1000, 0}), f.doc);
        CHECK(f.doc.ties().variables.back().name == "n_2");
        CHECK(f.doc.ties().parameters.back().formula == "W_2 / n_2");
    }
    SECTION("in part: a number in place of what stays behind") {
        const auto part = commands::copyOfObjects(f.doc, std::vector{f.sides[1]});
        REQUIRE(part.ties().parameters.size() == 1);
        CHECK(part.ties().parameters[0].formula.find('W') == std::string::npos);
        CHECK_THAT(part.ties().parameters[0].drawnValue().x, WithinAbs(50, 1e-9));
    }
    SECTION("in other units") {
        const auto larger = commands::scaledObjects(objects, 10.0);
        CHECK(larger.ties().constraints.size() == 8);
        CHECK_THAT(larger.ties().parameters.at(0).drawnValue().x, WithinAbs(1000, 1e-6));
    }
    SECTION("as a block") {
        const auto one = commands::asOneBlock(objects, {}, "B");
        CHECK(one.ties().empty());
        CHECK(std::get<model::Insert>(one.entities()[0].geometry).block->traits.behavior.parameters.size() == 2);
    }
}

TEST_CASE("A block of tied objects has their dimensions", "[constraints][formulas][block]") {
    Frame f;
    commands::BlockRequest request;
    request.name = "Frame";
    request.objects = f.sides;
    request.afterwards = commands::BlockRequest::Objects::Convert;
    auto change = commands::makeBlockCommand(f.doc, request);
    REQUIRE(change);
    f.undo.executeAndPush(std::move(*change), f.doc);
    const auto block = f.doc.findBlock("Frame");
    REQUIRE(block);
    CHECK(block->traits.behavior.constraints.size() == 8);
    CHECK(block->traits.behavior.parameters.size() == 2);
    CHECK(block->traits.behavior.variables.size() == 1);
    CHECK(f.doc.ties().constraints.empty()); // the objects are gone
    CHECK(f.doc.ties().parameters.empty());
    f.undo.undo(f.doc);
    CHECK(f.doc.ties().constraints.size() == 8);
}

TEST_CASE("What is cut is not pulled back", "[constraints]") {
    Frame f;
    const auto cut = [&](std::vector<geometry::LineSegment> pieces) {
        const auto& side = *f.doc.findEntity(f.sides[0]);
        std::vector<Spec> specs;
        for (const auto& piece : pieces) {
            specs.push_back(Spec::like(side, piece));
        }
        specs.front().keeps = side.id;
        f.undo.executeAndPush(std::make_unique<commands::ReplaceEntitiesCommand>(std::vector{side.id}, std::move(specs), "TRIM"), f.doc);
    };
    SECTION("at the end") {
        cut({{{0, 0}, {60, 0}}});
        CHECK_THAT(f.length(f.sides[0]), WithinAbs(60, 1e-9));
        CHECK_THAT(f.length(f.sides[1]), WithinAbs(50, 1e-9));
        CHECK(f.doc.ties().constraints.size() == 7); // that corner
        CHECK(f.undo.takeLetGo() == 2);              // and the width
        REQUIRE(f.doc.ties().parameters.size() == 1);
        CHECK(f.doc.ties().parameters[0].formula == "(100) / n");
    }
    SECTION("in the middle") {
        cut({{{0, 0}, {30, 0}}, {{70, 0}, {100, 0}}});
        CHECK(f.undo.takeLetGo() == 0);
        CHECK(f.doc.ties().constraints.size() == 8);
        CHECK(f.doc.ties().parameters.size() == 2);
        // The corner is of the other piece now, and the width goes across both.
        f.set("W", 200);
        const auto piece = std::get<geometry::LineSegment>(f.doc.entities().back().geometry);
        const auto side = std::get<geometry::LineSegment>(f.doc.findEntity(f.sides[1])->geometry);
        CHECK(piece.end.distanceTo(side.start) < 1e-6);
        CHECK_THAT(f.length(f.sides[1]), WithinAbs(100, 1e-6));
    }
    f.undo.undo(f.doc);
}
