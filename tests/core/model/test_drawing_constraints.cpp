#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/Associations.hpp>
#include <microcad/core/model/BlockTies.hpp>
#include <microcad/core/model/Document.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <chrono>
#include <vector>

using namespace microcad::core;
using Catch::Matchers::WithinAbs;
using geometry::Vec2;
using Tie = model::ConstraintKind;
using Spot = model::ConstraintSpot;

namespace {

struct Drawing {
    model::Document doc;
    commands::UndoStack undo;

    model::EntityId add(model::EntityGeometry geometry) { return doc.addEntity(std::move(geometry), model::LayerId{1}); }
    void tieAll() {
        auto ties = doc.ties();
        ties.constraints = model::constraintsFound(doc.entities(), {});
        undo.executeAndPush(commands::changeBlock(doc, {}, ties, "AUTOCONSTRAIN"), doc);
    }
    void change(std::vector<model::Entity> after) {
        std::vector<model::Entity> before;
        for (const auto& entity : after) {
            before.push_back(*doc.findEntity(entity.id));
        }
        undo.executeAndPush(std::make_unique<commands::ModifyEntitiesCommand>(std::move(before), std::move(after)), doc);
    }
    void put(model::EntityId id, model::EntityGeometry geometry) {
        auto entity = *doc.findEntity(id);
        entity.geometry = std::move(geometry);
        change({entity});
    }
    [[nodiscard]] geometry::LineSegment line(model::EntityId id) const {
        return std::get<geometry::LineSegment>(doc.findEntity(id)->geometry);
    }
};

void checkPoint(const Vec2& got, const Vec2& wanted) {
    INFO(got.x << ", " << got.y << " in place of " << wanted.x << ", " << wanted.y);
    CHECK(got.distanceTo(wanted) < 1e-6);
}

/// Four lines around a rectangle, from the lower left corner, all tied.
struct Frame : Drawing {
    std::vector<model::EntityId> sides;

    explicit Frame(Vec2 at = {}) {
        const std::vector<Vec2> corners{at, at + Vec2{100, 0}, at + Vec2{100, 50}, at + Vec2{0, 50}};
        for (std::size_t i = 0; i < 4; ++i) {
            sides.push_back(add(geometry::LineSegment{corners[i], corners[(i + 1) % 4]}));
        }
        tieAll();
    }
};

} // namespace

TEST_CASE("Tied objects of a drawing follow the one that is edited", "[constraints]") {
    Frame f;
    REQUIRE(f.doc.ties().constraints.size() == 8);
    CHECK(f.doc.blockBehavior() == nullptr);

    // An end pulled aside: that corner goes there, the rest stays a rectangle.
    f.put(f.sides[0], geometry::LineSegment{{0, 0}, {130, -20}});
    checkPoint(f.line(f.sides[0]).end, {130, -20});
    checkPoint(f.line(f.sides[0]).start, {0, -20});
    checkPoint(f.line(f.sides[1]).end, {130, 50});
    checkPoint(f.line(f.sides[3]).start, {0, 50});
    CHECK(f.undo.takeLetGo() == 0);

    f.undo.undo(f.doc); // one step
    checkPoint(f.line(f.sides[0]).start, {0, 0});
    checkPoint(f.line(f.sides[1]).end, {100, 50});
    f.undo.redo(f.doc);
    checkPoint(f.line(f.sides[1]).end, {130, 50});

    f.undo.executeAndPush(std::make_unique<commands::RemoveEntitiesCommand>(std::vector{f.sides[0]}), f.doc);
    CHECK(f.doc.ties().constraints.size() == 5);
    f.undo.undo(f.doc);
    CHECK(f.doc.ties().constraints.size() == 8);
}

TEST_CASE("Only what is tied to the edited object changes", "[constraints]") {
    Frame f;
    const auto far = f.add(geometry::LineSegment{{500, 0}, {600, 3}});
    auto ties = f.doc.ties();
    ties.constraints.push_back({Tie::Horizontal, {{far}}}); // not met, e.g. from another program
    f.doc.setTies(ties);
    f.put(f.sides[0], geometry::LineSegment{{0, -5}, {100, -5}});
    checkPoint(f.line(f.sides[3]).end, {0, -5});
    checkPoint(f.line(far).end, {600, 3});
}

TEST_CASE("A corner of a tied polyline takes its neighbours along", "[constraints]") {
    Drawing d;
    const auto id = d.add(geometry::Polyline::makeRectangle({0, 0}, {100, 50}));
    d.tieAll();
    auto pulled = std::get<geometry::Polyline>(d.doc.findEntity(id)->geometry);
    pulled.vertices[2].position = {140, 80};
    d.put(id, pulled);
    const auto& now = std::get<geometry::Polyline>(d.doc.findEntity(id)->geometry).vertices;
    checkPoint(now[2].position, {140, 80});
    checkPoint(now[1].position, {140, 0});
    checkPoint(now[3].position, {0, 80});
    checkPoint(now[0].position, {0, 0});
}

TEST_CASE("What is turned on purpose is not turned back", "[constraints]") {
    Frame f;
    std::vector<model::Entity> turned;
    for (const auto id : f.sides) {
        auto entity = *f.doc.findEntity(id);
        entity.geometry = model::rotateGeometry(entity.geometry, {0, 0}, geometry::Angle::fromDegrees(30));
        turned.push_back(entity);
    }
    f.change(turned);
    CHECK(f.undo.takeLetGo() == 4); // level and upright
    CHECK(f.undo.takeLetGo() == 0);
    CHECK(f.doc.ties().constraints.size() == 4);
    checkPoint(f.line(f.sides[0]).end, Vec2{100, 0}.rotated(geometry::Angle::fromDegrees(30)));
    f.undo.undo(f.doc);
    CHECK(f.doc.ties().constraints.size() == 8);
}

TEST_CASE("Points parted by one edit are not joined again", "[constraints]") {
    Frame f; // as after a fillet of the first corner
    auto one = *f.doc.findEntity(f.sides[0]);
    auto other = *f.doc.findEntity(f.sides[1]);
    one.geometry = geometry::LineSegment{{0, 0}, {90, 0}};
    other.geometry = geometry::LineSegment{{100, 10}, {100, 50}};
    f.change({one, other});
    checkPoint(f.line(f.sides[0]).end, {90, 0});
    checkPoint(f.line(f.sides[1]).start, {100, 10});
    CHECK(f.doc.ties().constraints.size() == 7);
    CHECK(f.undo.takeLetGo() == 1);
}

TEST_CASE("Tied objects do not move a locked layer", "[constraints]") {
    Frame f;
    auto locked = f.doc.layers();
    locked[1].locked = true;
    f.doc.setLayers(locked, locked[0].id);
    auto entity = *f.doc.findEntity(f.sides[2]);
    entity.layerId = locked[1].id;
    f.doc.updateEntity(entity);
    f.put(f.sides[0], geometry::LineSegment{{0, -30}, {100, -30}}); // the opposite side
    checkPoint(f.line(f.sides[2]).start, {100, 50});
    checkPoint(f.line(f.sides[1]).start, {100, -30});
    f.put(f.sides[0], geometry::LineSegment{{0, -30}, {150, -30}}); // would need it longer
    checkPoint(f.line(f.sides[2]).start, {100, 50});
    checkPoint(f.line(f.sides[0]).end, {100, -30});
}

TEST_CASE("Dimensions follow objects moved by constraints", "[constraints]") {
    Frame f;
    geometry::Dimension dimension;
    dimension.kind = geometry::DimensionKind::Aligned;
    dimension.first = {100, 0};
    dimension.second = {100, 50};
    dimension.linePoint = {120, 25};
    const auto id = f.add(dimension);
    const auto links = model::linksOf(f.doc, *f.doc.findEntity(id), {});
    REQUIRE(links);
    f.doc.setLinks(id, links);
    f.put(f.sides[2], geometry::LineSegment{{100, 90}, {0, 90}});
    const auto& now = std::get<geometry::Dimension>(f.doc.findEntity(id)->geometry);
    CHECK_THAT(now.first.distanceTo(now.second), WithinAbs(90.0, 1e-6));
}

TEST_CASE("Constraints hold far from the origin", "[constraints]") {
    const Vec2 at{5'612'345.678, 7'423'456.789}; // a map
    Frame f{at};
    auto entity = *f.doc.findEntity(f.sides[0]);
    entity.geometry = model::translateGeometry(entity.geometry, {0, -10});
    f.change({entity});
    checkPoint(f.line(f.sides[1]).start, at + Vec2{100, -10});
    CHECK(f.doc.ties().constraints.size() == 8);

    // What needs no change is not touched, not even in the last digit.
    std::vector<model::Entity> all;
    for (const auto id : f.sides) {
        auto one = *f.doc.findEntity(id);
        one.geometry = model::translateGeometry(one.geometry, {0.1, 0.1});
        all.push_back(one);
    }
    f.change(all);
    for (const auto& one : all) {
        CHECK(std::get<geometry::LineSegment>(one.geometry).start.x == f.line(one.id).start.x);
    }
}

TEST_CASE("A copy without objects has no constraints", "[constraints]") {
    Frame f;
    auto copy = f.doc;
    copy.clearEntities();
    CHECK(copy.ties().constraints.empty());
    CHECK(commands::blockContents(f.doc, *model::makeBlock("B", {}, f.doc.entities(), {})).ties().constraints.empty());
}

TEST_CASE("Dimensions of a drawing keep their values and formulas", "[constraints][formulas]") {
    Frame f;
    const auto lone = f.add(geometry::LineSegment{{500, 0}, {550, 0}});
    const auto far = f.add(geometry::LineSegment{{800, 0}, {900, 3}});
    const auto measure = [](std::string name, model::EntityId id, std::string formula) {
        model::BlockParameter p;
        p.name = std::move(name);
        p.measure = model::BlockMeasure{model::MeasureKind::Distance, {{id, 0, Spot::Start}, {id, 0, Spot::End}}};
        p.formula = std::move(formula);
        return p;
    };
    auto ties = f.doc.ties();
    ties.parameters = {measure("W", f.sides[0], ""), measure("L", lone, "W / n")};
    ties.variables = {{"n", "2"}};
    ties.constraints.push_back({Tie::Horizontal, {{far}}}); // not met; nobody asks about it
    const auto set = [&](double width) {
        auto change = commands::tieBlock(f.doc, ties, {{width}, {0}}, {}, "DIMCONSTRAINT");
        REQUIRE(change);
        f.undo.executeAndPush(std::move(*change), f.doc);
        ties = f.doc.ties();
    };
    set(200);
    CHECK_THAT(f.line(f.sides[2]).length(), WithinAbs(200, 1e-6)); // still a rectangle
    CHECK_THAT(f.line(lone).length(), WithinAbs(100, 1e-6));
    checkPoint(f.line(far).end, {900, 3});

    // An edit moves the side, its length stays.
    const auto from = f.line(f.sides[0]).start;
    f.put(f.sides[0], geometry::LineSegment{from, from + Vec2{260, 0}});
    CHECK_THAT(f.line(f.sides[0]).length(), WithinAbs(200, 1e-6));

    f.undo.undo(f.doc);
    f.undo.undo(f.doc);
    CHECK(f.doc.ties().parameters.empty());
    CHECK_THAT(f.line(lone).length(), WithinAbs(50, 1e-6));
    f.undo.redo(f.doc);

    // Without what it counts from, a formula goes on with the number.
    f.undo.executeAndPush(std::make_unique<commands::RemoveEntitiesCommand>(std::vector{f.sides[0]}), f.doc);
    REQUIRE(f.doc.ties().parameters.size() == 1);
    CHECK_THAT(f.line(lone).length(), WithinAbs(100, 1e-6));
}

TEST_CASE("Many separate groups do not slow the editing down", "[constraints]") {
    Drawing d;
    for (int i = 0; i < 1000; ++i) {
        d.add(geometry::Polyline::makeRectangle({i * 20.0, 0}, {i * 20.0 + 10.0, 5}));
    }
    d.tieAll();
    REQUIRE(d.doc.ties().constraints.size() == 4000);
    auto entity = d.doc.entities()[500];
    std::get<geometry::Polyline>(entity.geometry).vertices[2].position.y = 9;
    const auto start = std::chrono::steady_clock::now();
    d.change({entity});
    const auto took = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    CHECK(std::get<geometry::Polyline>(d.doc.entities()[500].geometry).vertices[3].position.y > 8.99);
    INFO(took);
    CHECK(took < 0.5);
}
