#include "../../tools/fake_host.hpp"

#include <microcad/core/commands/Paste.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Associations.hpp>
#include <microcad/core/model/EditGeometry.hpp>
#include <microcad/tools/EntityProperties.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>

using namespace microcad::test;
namespace cmd = microcad::core::commands;

namespace {

/// A top 80 long, a foot 8 below it and the strokes made by SKARPA.
struct Bank {
    FakeHost host;
    model::EntityId top{host.doc.addEntity(geo::LineSegment{{0, 0}, {80, 0}})};
    model::EntityId foot{host.doc.addEntity(geo::LineSegment{{0, -8}, {80, -8}})};
    model::EntityId strokes{};

    Bank() {
        auto tool = makeTool(ToolKind::Slope);
        tool->start(host);
        tool->onPoint(host, {40, 0});
        tool->onPoint(host, {40, -8});
        REQUIRE(host.doc.entityCount() == 3);
        strokes = host.doc.entities().back().id;
    }

    void change(model::EntityId id, model::EntityGeometry geometry) {
        auto after = *host.doc.findEntity(id);
        after.geometry = std::move(geometry);
        host.execute(std::make_unique<cmd::ModifyEntitiesCommand>(std::vector{*host.doc.findEntity(id)}, std::vector{after}));
    }
    void move(std::vector<model::EntityId> ids, const geo::Vec2& by) {
        std::vector<model::Entity> before;
        for (const auto id : ids) {
            before.push_back(*host.doc.findEntity(id));
        }
        auto after = before;
        for (auto& entity : after) {
            entity.geometry = model::translateGeometry(entity.geometry, by);
        }
        host.execute(std::make_unique<cmd::ModifyEntitiesCommand>(before, after));
    }
    [[nodiscard]] const model::Insert& insert(model::EntityId id) const { return std::get<model::Insert>(host.doc.findEntity(id)->geometry); }
    [[nodiscard]] geo::BoundingBox box(model::EntityId id) const { return host.doc.findEntity(id)->boundingBox(); }
    [[nodiscard]] bool linked(model::EntityId id) const { return host.doc.findEntity(id)->links != nullptr; }
};

} // namespace

TEST_CASE("Strokes of a slope follow its edges", "[model][links][slope]") {
    Bank bank;
    auto& doc = bank.host.doc;
    REQUIRE(bank.linked(bank.strokes));
    CHECK(doc.findEntity(bank.strokes)->links->slope == model::SlopeEdges{bank.top, bank.foot});
    CHECK(bank.insert(bank.strokes).block->entities.size() == 21);
    auto red = *doc.findEntity(bank.strokes);
    red.color = {255, 0, 0};
    doc.updateEntity(red);

    bank.change(bank.foot, geo::LineSegment{{0, -16}, {80, -16}});
    CHECK(geo::isClose(bank.box(bank.strokes).min.y, -16.0));
    CHECK(bank.insert(bank.strokes).block->entities.size() == 11);
    CHECK(bank.insert(bank.strokes).block->name == "Skarpa 1");
    CHECK(doc.findEntity(bank.strokes)->color == model::ColorRgb{255, 0, 0});
    CHECK(doc.blocks().size() == 1);
    CHECK(doc.blocks()[0]->entities.size() == 11);

    bank.host.undoLast();
    CHECK(geo::isClose(bank.box(bank.strokes).min.y, -8.0));
    CHECK(doc.blocks()[0]->entities.size() == 21);
    bank.host.undo.redo(doc);
    CHECK(geo::isClose(bank.box(bank.strokes).min.y, -16.0));
    CHECK(bank.linked(bank.strokes));

    // An edge on the other one leaves no room; then there is some again.
    bank.change(bank.foot, geo::LineSegment{{0, 0}, {80, 0}});
    CHECK(geo::isClose(bank.box(bank.strokes).min.y, -16.0));
    bank.change(bank.foot, geo::LineSegment{{0, -4}, {80, -4}});
    CHECK(geo::isClose(bank.box(bank.strokes).min.y, -4.0));
}

TEST_CASE("Strokes moved with both edges stay linked, alone they are let go", "[model][links][slope]") {
    Bank bank;
    bank.move({bank.top, bank.foot, bank.strokes}, {100, 50});
    CHECK(bank.linked(bank.strokes));
    CHECK(geo::areClose(bank.box(bank.strokes).min, {100, 42}));
    CHECK(bank.host.doc.blocks()[0]->entities.size() == 21);
    bank.move({bank.strokes}, {0, 5});
    CHECK_FALSE(bank.linked(bank.strokes));
    bank.host.undoLast();
    CHECK(bank.linked(bank.strokes));
    // Without an edge there is nothing between which to draw.
    bank.host.execute(std::make_unique<cmd::RemoveEntitiesCommand>(std::vector{bank.foot}));
    REQUIRE(bank.host.doc.findEntity(bank.strokes) != nullptr);
    CHECK_FALSE(bank.linked(bank.strokes));
    bank.host.undoLast();
    CHECK(bank.linked(bank.strokes));
}

TEST_CASE("A copied slope follows the copied edges", "[model][links][slope]") {
    Bank bank;
    auto& doc = bank.host.doc;
    const auto objects = std::make_shared<const model::Document>(cmd::copyOfObjects(doc, std::array{bank.top, bank.foot, bank.strokes}));
    bank.host.execute(std::make_unique<cmd::PasteCommand>(objects, geo::Vec2{0, 100}));
    REQUIRE(doc.entityCount() == 6);
    const auto copy = std::ranges::find_if(doc.entities(), [&](const auto& e) {
        return std::holds_alternative<model::Insert>(e.geometry) && e.id != bank.strokes;
    })->id;
    REQUIRE(bank.linked(copy));
    const auto edges = *doc.findEntity(copy)->links->slope;
    CHECK(edges.top != bank.top);
    CHECK(geo::isClose(bank.box(edges.top).min.y, 100.0));
    CHECK(bank.insert(copy).block == bank.insert(bank.strokes).block);

    bank.change(edges.foot, geo::LineSegment{{0, 84}, {80, 84}});
    CHECK(bank.insert(copy).block->name == "Skarpa 2");
    CHECK(geo::isClose(bank.box(copy).min.y, 84.0));
    CHECK(geo::isClose(bank.box(bank.strokes).min.y, -8.0)); // not the first one
    bank.host.undoLast();
    CHECK(doc.blocks().size() == 1);
    CHECK(bank.insert(copy).block->name == "Skarpa 1");

    // A copy of the strokes alone follows nothing.
    const auto alone = std::make_shared<const model::Document>(cmd::copyOfObjects(doc, std::array{bank.strokes}));
    bank.host.execute(std::make_unique<cmd::PasteCommand>(alone, geo::Vec2{0, 200}));
    CHECK_FALSE(doc.entities().back().links);
}

TEST_CASE("Strokes between curves follow them and show it in advance", "[model][links][slope]") {
    FakeHost host;
    host.doc.addEntity(geo::Circle{{0, 0}, 30.0});
    const auto top = host.doc.addEntity(geo::Circle{{0, 0}, 20.0});
    auto tool = makeTool(ToolKind::Slope);
    tool->start(host);
    tool->onPoint(host, {20, 0});
    tool->onPoint(host, {30, 0});
    REQUIRE(host.doc.entityCount() == 3);
    const auto strokes = host.doc.entities().back();
    REQUIRE(strokes.links);
    const auto shown = model::followersOf(host.doc, std::array{top}, [](const model::Entity&) -> model::EntityGeometry {
        return geo::Circle{{0, 0}, 25.0};
    });
    REQUIRE(shown.size() == 1);
    CHECK(shown[0].id == strokes.id);
    CHECK(std::get<model::Insert>(shown[0].geometry).block->entities.size() > std::get<model::Insert>(strokes.geometry).block->entities.size());
    CHECK(host.doc.blocks().size() == 1);
}

TEST_CASE("Property tells whether strokes follow their edges", "[model][links][slope][properties]") {
    Bank bank;
    auto& doc = bank.host.doc;
    const std::array ids{bank.strokes};
    const auto set = [&](bool linked) {
        auto command = makePropertyChange(doc, ids, "linked", linked);
        REQUIRE(command);
        bank.host.execute(std::move(command));
    };
    set(false);
    CHECK_FALSE(bank.linked(bank.strokes));
    set(true);
    CHECK(bank.linked(bank.strokes));
}
