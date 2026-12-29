// Which objects cover which: places in the draw order, undo, copies and blocks.

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/commands/Paste.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/DrawOrder.hpp>

#include <catch2/catch_test_macros.hpp>

#include <vector>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace commands = pongocad::core::commands;
using model::DrawMove;
using model::EntityId;

namespace {

using Ids = std::vector<EntityId>;

Ids order(const model::Document& doc) {
    Ids ids;
    for (const auto* entity : model::entitiesInDrawOrder(doc)) {
        ids.push_back(entity->id);
    }
    return ids;
}

geo::Hatch hatch() {
    geo::Hatch out;
    out.loops.push_back(geo::Polyline::makeRectangle({0, 0}, {10, 10}));
    return out;
}

void move(model::Document& doc, const Ids& ids, DrawMove where, const Ids& references = {}) {
    commands::SetDrawOrderCommand{model::placesAfterMove(doc, ids, where, references)}.execute(doc);
}

} // namespace

TEST_CASE("Objects move in the draw order and new ones come on top", "[core][draworder]") {
    model::Document doc;
    Ids id;
    for (int i = 0; i < 5; ++i) {
        id.push_back(doc.addEntity(geo::Circle{{i * 1.0, 0}, 5}));
    }
    CHECK(order(doc) == id);

    SECTION("to the front, to the back, above and below") {
        move(doc, {id[1], id[0]}, DrawMove::Front); // keep their own order
        CHECK(order(doc) == Ids{id[2], id[3], id[4], id[0], id[1]});
        move(doc, {id[4]}, DrawMove::Back);
        CHECK(order(doc) == Ids{id[4], id[2], id[3], id[0], id[1]});
        move(doc, {id[4]}, DrawMove::Above, {id[2], id[0]});
        CHECK(order(doc) == Ids{id[2], id[3], id[0], id[4], id[1]});
        move(doc, {id[1]}, DrawMove::Below, {id[0], id[3], id[1]});
        CHECK(order(doc) == Ids{id[2], id[1], id[3], id[0], id[4]});
        const auto fresh = doc.addEntity(geo::Circle{{}, 1});
        CHECK(order(doc).back() == fresh);
        CHECK(doc.entities().front().id == id[0]); // still found by id
    }
    SECTION("nothing to do") {
        CHECK(model::placesAfterMove(doc, Ids{id[4]}, DrawMove::Front).empty());
        CHECK(model::placesAfterMove(doc, Ids{id[0], id[1]}, DrawMove::Back).empty());
        CHECK(model::placesAfterMove(doc, Ids{id[0]}, DrawMove::Above).empty());
        CHECK(model::placesAfterMove(doc, Ids{id[0]}, DrawMove::Above, Ids{id[0]}).empty());
    }
    SECTION("undo and redo, also around an erased object") {
        commands::UndoStack undo;
        undo.executeAndPush(
            std::make_unique<commands::SetDrawOrderCommand>(model::placesAfterMove(doc, Ids{id[0]}, DrawMove::Front)), doc
        );
        const auto moved = order(doc);
        undo.executeAndPush(std::make_unique<commands::RemoveEntitiesCommand>(Ids{id[0], id[4]}), doc);
        undo.executeAndPush(
            std::make_unique<commands::SetDrawOrderCommand>(model::placesAfterMove(doc, Ids{id[1]}, DrawMove::Front)), doc
        );
        CHECK(order(doc) == Ids{id[2], id[3], id[1]});
        undo.undo(doc);
        undo.undo(doc);
        CHECK(order(doc) == moved);
        undo.undo(doc);
        CHECK(order(doc) == id);
        undo.redo(doc);
        CHECK(order(doc) == moved);
    }
    SECTION("an object restored elsewhere does not cover new ones") {
        move(doc, {id[0]}, DrawMove::Front);
        model::Document other;
        other.restoreEntity(*doc.findEntity(id[0]));
        const auto fresh = other.addEntity(geo::Circle{{}, 1});
        CHECK(order(other) == Ids{id[0], fresh});
    }
}

TEST_CASE("Hatches lie under everything until they are moved", "[core][draworder]") {
    model::Document doc;
    const auto line = doc.addEntity(geo::LineSegment{{0, 0}, {10, 10}});
    const auto fill = doc.addEntity(hatch());
    const auto circle = doc.addEntity(geo::Circle{{5, 5}, 2});
    CHECK(order(doc) == Ids{fill, line, circle});

    SECTION("another object moves: the hatch stays below") {
        move(doc, {line}, DrawMove::Front);
        CHECK(order(doc) == Ids{fill, circle, line});
    }
    SECTION("the hatch covers what it is put above, and so do its copies") {
        move(doc, {fill}, DrawMove::Above, {line});
        CHECK(order(doc) == Ids{line, fill, circle});
        const auto next = doc.addEntity(hatch());
        CHECK(order(doc) == Ids{next, line, fill, circle});

        const auto copies = commands::copyOfObjects(doc, Ids{circle, fill, line});
        const auto kinds = [](const auto& entities) {
            std::vector<std::size_t> out;
            for (const auto& entity : entities) {
                out.push_back(entity.geometry.index());
            }
            return out;
        };
        const std::vector<std::size_t> wanted{
            doc.findEntity(line)->geometry.index(), doc.findEntity(fill)->geometry.index(), doc.findEntity(circle)->geometry.index()
        };
        CHECK(kinds(model::copiesInDrawOrder(copies)) == wanted);
        const auto block = commands::asOneBlock(copies, {}, "B");
        const auto parts = model::partsOf(block.entities().front());
        CHECK(kinds(parts) == wanted);
        CHECK(parts[1].ordered);

        // Reordered in the editor of blocks.
        auto contents = commands::blockContents(block, *block.findBlock("B"));
        move(contents, {contents.entities().back().id}, DrawMove::Back);
        auto drawing = block;
        auto change = commands::applyBlockContents(drawing, contents, "B");
        REQUIRE(change.has_value());
        (*change)->execute(drawing);
        CHECK(kinds(drawing.findBlock("B")->entities) == std::vector{wanted[2], wanted[0], wanted[1]});
    }
}
