#include <catch2/catch_test_macros.hpp>

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Document.hpp>

#include <algorithm>
#include <memory>
#include <vector>

namespace {

using pongocad::core::commands::AddEntitiesCommand;
using pongocad::core::commands::AddEntityCommand;
using pongocad::core::commands::CompositeCommand;
using pongocad::core::commands::ModifyEntitiesCommand;
using pongocad::core::commands::SetActiveColorCommand;
using pongocad::core::commands::SetActiveLayerCommand;
using pongocad::core::commands::RemoveEntitiesCommand;
using pongocad::core::commands::ReplaceEntitiesCommand;
using pongocad::core::commands::SetLayersCommand;
using pongocad::core::commands::UndoStack;
using pongocad::core::geometry::Circle;
using pongocad::core::geometry::isClose;
using pongocad::core::geometry::LineSegment;
using pongocad::core::geometry::Vec2;
using pongocad::core::model::ColorRgb;
using pongocad::core::model::Document;
using pongocad::core::model::EntityId;
using pongocad::core::model::Layer;
using pongocad::core::model::LayerId;

LineSegment lineAtY(double y) {
    return LineSegment{Vec2{0.0, y}, Vec2{10.0, y}};
}

std::vector<EntityId> sortedIds(const Document& doc) {
    std::vector<EntityId> ids;
    ids.reserve(doc.entityCount());
    for (const auto& entity : doc.entities()) {
        ids.push_back(entity.id);
    }
    std::ranges::sort(ids);
    return ids;
}

} // namespace

TEST_CASE("UndoStack boundaries, descriptions and clear", "[core][commands][undo]") {
    Document doc;
    UndoStack stack;

    // Undo/redo on an empty stack are no-ops.
    stack.undo(doc);
    stack.redo(doc);
    CHECK(stack.undoDescription().empty());
    CHECK(stack.redoDescription().empty());

    stack.executeAndPush(nullptr, doc);
    CHECK_FALSE(stack.canUndo());

    stack.executeAndPush(std::make_unique<AddEntityCommand>(lineAtY(0.0), "LINIA"), doc);
    stack.executeAndPush(std::make_unique<AddEntityCommand>(Circle{Vec2{}, 5.0}, "OKRĄG"), doc);
    CHECK(stack.undoDescription() == "OKRĄG");

    stack.undo(doc);
    CHECK(stack.undoDescription() == "LINIA");
    CHECK(stack.redoDescription() == "OKRĄG");

    stack.clear();
    CHECK_FALSE(stack.canUndo());
    CHECK_FALSE(stack.canRedo());
    CHECK(doc.entityCount() == 1); // clearing history does not touch the document
}

TEST_CASE("A group of steps is undone at once, whatever was undone within it", "[core][commands][undo]") {
    Document doc;
    UndoStack stack;
    const auto add = [&](double y) { stack.executeAndPush(std::make_unique<AddEntityCommand>(lineAtY(y)), doc); };
    add(0.0);
    stack.openGroup();
    add(1.0);
    add(2.0);
    add(3.0);
    stack.undo(doc);
    add(4.0);
    stack.closeGroup("LISP");
    CHECK(doc.entityCount() == 4);
    stack.undo(doc);
    CHECK(doc.entityCount() == 1);
    stack.redo(doc);
    CHECK(doc.entityCount() == 4);

    stack.openGroup(); // undoes also what was before it
    stack.undo(doc);
    stack.undo(doc);
    add(5.0);
    add(6.0);
    stack.closeGroup("LISP");
    CHECK(doc.entityCount() == 2);
    stack.undo(doc);
    CHECK(doc.entityCount() == 0);
    CHECK_FALSE(stack.canUndo());
}

TEST_CASE("UndoStack drops the redo branch after a new command", "[core][commands][undo]") {
    Document doc;
    UndoStack stack;

    stack.executeAndPush(std::make_unique<AddEntityCommand>(lineAtY(0.0), "A"), doc);
    stack.executeAndPush(std::make_unique<AddEntityCommand>(lineAtY(1.0), "B"), doc);
    stack.undo(doc);
    REQUIRE(stack.canRedo());

    stack.executeAndPush(std::make_unique<AddEntityCommand>(lineAtY(2.0), "C"), doc);
    CHECK_FALSE(stack.canRedo());
    CHECK(stack.undoDescription() == "C");
    CHECK(doc.entityCount() == 2);

    stack.undo(doc);
    CHECK(stack.undoDescription() == "A");
}

TEST_CASE("AddEntityCommand keeps the same id across undo/redo", "[core][commands]") {
    Document doc;
    UndoStack stack;

    auto command = std::make_unique<AddEntityCommand>(lineAtY(0.0));
    auto* raw = command.get();
    stack.executeAndPush(std::move(command), doc);
    const auto id = raw->createdEntityId();
    REQUIRE(id.isValid());

    stack.undo(doc);
    CHECK(doc.findEntity(id) == nullptr);
    stack.redo(doc);
    CHECK(doc.findEntity(id) != nullptr);
    CHECK(raw->createdEntityId() == id);
}

TEST_CASE("AddEntitiesCommand respects specs and restores the same ids on redo", "[core][commands]") {
    Document doc;
    UndoStack stack;
    const ColorRgb red{255, 0, 0, false};

    std::vector<AddEntitiesCommand::NewEntitySpec> specs{
        {lineAtY(0.0), LayerId{3}, red},
        {lineAtY(1.0), std::nullopt, std::nullopt},
    };
    auto command = std::make_unique<AddEntitiesCommand>(std::move(specs), "KOPIUJ");
    auto* raw = command.get();
    stack.executeAndPush(std::move(command), doc);

    REQUIRE(raw->createdEntities().size() == 2);
    const auto& created = raw->createdEntities();
    CHECK(created[0].layerId == LayerId{3});
    CHECK(created[0].color == red);
    CHECK(created[1].layerId == doc.activeLayerId());

    const auto before = sortedIds(doc);
    stack.undo(doc);
    CHECK(doc.entityCount() == 0);
    stack.redo(doc);
    CHECK(sortedIds(doc) == before);
}

TEST_CASE("RemoveEntitiesCommand skips unknown ids and restores removed entities", "[core][commands]") {
    Document doc;
    UndoStack stack;
    const auto a = doc.addEntity(lineAtY(0.0));
    const auto b = doc.addEntity(Circle{Vec2{3.0, 4.0}, 2.0});
    doc.addEntity(lineAtY(5.0));

    stack.executeAndPush(
        std::make_unique<RemoveEntitiesCommand>(std::vector{a, EntityId{999}, b}),
        doc
    );
    CHECK(doc.entityCount() == 1);

    stack.undo(doc);
    CHECK(doc.entityCount() == 3);
    REQUIRE(doc.findEntity(b) != nullptr);
    const auto& circle = std::get<Circle>(doc.findEntity(b)->geometry);
    CHECK(isClose(circle.radius, 2.0));

    stack.redo(doc);
    CHECK(doc.findEntity(a) == nullptr);
    CHECK(doc.findEntity(b) == nullptr);
}

TEST_CASE("ModifyEntitiesCommand redo reapplies the new state", "[core][commands]") {
    Document doc;
    UndoStack stack;
    const auto id = doc.addEntity(lineAtY(0.0));

    const auto before = *doc.findEntity(id);
    auto after = before;
    after.geometry = lineAtY(50.0);

    stack.executeAndPush(
        std::make_unique<ModifyEntitiesCommand>(std::vector{before}, std::vector{after}),
        doc
    );
    stack.undo(doc);
    CHECK(isClose(std::get<LineSegment>(doc.findEntity(id)->geometry).start.y, 0.0));
    stack.redo(doc);
    CHECK(isClose(std::get<LineSegment>(doc.findEntity(id)->geometry).start.y, 50.0));
}

TEST_CASE("ReplaceEntitiesCommand redo keeps ids of added entities", "[core][commands]") {
    Document doc;
    UndoStack stack;
    const auto original = doc.addEntity(lineAtY(0.0));

    std::vector<AddEntitiesCommand::NewEntitySpec> parts{
        {lineAtY(1.0), std::nullopt, std::nullopt},
        {lineAtY(2.0), std::nullopt, std::nullopt},
    };
    stack.executeAndPush(
        std::make_unique<ReplaceEntitiesCommand>(std::vector{original}, std::move(parts)),
        doc
    );
    const auto afterFirstRun = sortedIds(doc);
    REQUIRE(afterFirstRun.size() == 2);

    stack.undo(doc);
    CHECK(sortedIds(doc) == std::vector{original});

    stack.redo(doc);
    CHECK(sortedIds(doc) == afterFirstRun);
}

TEST_CASE("SetLayersCommand swaps the layer table and active layer", "[core][commands][layers]") {
    Document doc;
    UndoStack stack;

    const auto beforeLayers = doc.layers();
    const auto beforeActive = doc.activeLayerId();

    auto afterLayers = beforeLayers;
    afterLayers.push_back(Layer{LayerId{20}, "Nowa", ColorRgb{10, 20, 30, false}, true, false, false});

    stack.executeAndPush(
        std::make_unique<SetLayersCommand>(beforeLayers, beforeActive, afterLayers, LayerId{20}),
        doc
    );
    CHECK(doc.layers().size() == beforeLayers.size() + 1);
    CHECK(doc.activeLayerId() == LayerId{20});

    stack.undo(doc);
    CHECK(doc.layers().size() == beforeLayers.size());
    CHECK(doc.activeLayerId() == beforeActive);
    CHECK(doc.findLayer(LayerId{20}) == nullptr);

    stack.redo(doc);
    CHECK(doc.findLayerByName("Nowa") != nullptr);
}

TEST_CASE("SetActiveLayerCommand and SetActiveColorCommand are undoable", "[core][commands][layers]") {
    Document doc;
    UndoStack stack;
    const ColorRgb red{255, 0, 0, false};

    stack.executeAndPush(std::make_unique<SetActiveLayerCommand>(LayerId{3}), doc);
    stack.executeAndPush(std::make_unique<SetActiveColorCommand>(red), doc);
    CHECK(doc.activeLayerId() == LayerId{3});
    CHECK(doc.activeColor() == red);
    CHECK(doc.findEntity(doc.addEntity(lineAtY(0.0)))->layerId == LayerId{3});

    stack.undo(doc);
    CHECK(doc.activeColor().byLayer);
    stack.undo(doc);
    CHECK(doc.activeLayerId() == LayerId{1});

    stack.redo(doc);
    CHECK(doc.activeLayerId() == LayerId{3});
}

TEST_CASE("CompositeCommand is one undo step and undoes in reverse order", "[core][commands][undo]") {
    Document doc;
    UndoStack stack;
    const auto id = doc.addEntity(lineAtY(0.0));
    const auto before = *doc.findEntity(id);
    auto after = before;
    after.layerId = LayerId{3};

    auto macro = std::make_unique<CompositeCommand>("Warstwa");
    CHECK(macro->empty());
    macro->add(std::make_unique<SetActiveLayerCommand>(LayerId{3}));
    macro->add(std::make_unique<ModifyEntitiesCommand>(std::vector{before}, std::vector{after}));
    macro->add(nullptr); // ignored
    stack.executeAndPush(std::move(macro), doc);

    CHECK(doc.activeLayerId() == LayerId{3});
    CHECK(doc.findEntity(id)->layerId == LayerId{3});
    CHECK(stack.undoDescription() == "Warstwa");

    stack.undo(doc);
    CHECK_FALSE(stack.canUndo());
    CHECK(doc.activeLayerId() == LayerId{1});
    CHECK(doc.findEntity(id)->layerId == LayerId{1});
}

TEST_CASE("UndoStack notifies its listener after execute, undo and redo", "[core][commands][undo]") {
    Document doc;
    UndoStack stack;
    int notifications = 0;
    stack.setChangeListener([&notifications] { ++notifications; });

    stack.executeAndPush(std::make_unique<AddEntityCommand>(lineAtY(0.0)), doc);
    stack.undo(doc);
    stack.redo(doc);
    CHECK(notifications == 3);

    stack.redo(doc); // nothing to redo: no notification
    stack.executeAndPush(nullptr, doc);
    CHECK(notifications == 3);
}

TEST_CASE("Full history round trip returns the document to every recorded state", "[core][commands][undo]") {
    Document doc;
    UndoStack stack;
    std::vector<std::vector<EntityId>> snapshots{sortedIds(doc)};

    stack.executeAndPush(std::make_unique<AddEntityCommand>(lineAtY(0.0)), doc);
    snapshots.push_back(sortedIds(doc));
    stack.executeAndPush(std::make_unique<AddEntityCommand>(lineAtY(1.0)), doc);
    snapshots.push_back(sortedIds(doc));

    const auto firstId = doc.entities().front().id;
    stack.executeAndPush(std::make_unique<RemoveEntitiesCommand>(std::vector{firstId}), doc);
    snapshots.push_back(sortedIds(doc));

    std::vector<AddEntitiesCommand::NewEntitySpec> parts{{lineAtY(7.0), std::nullopt, std::nullopt}};
    const auto secondId = doc.entities().front().id;
    stack.executeAndPush(
        std::make_unique<ReplaceEntitiesCommand>(std::vector{secondId}, std::move(parts)),
        doc
    );
    snapshots.push_back(sortedIds(doc));

    for (auto i = snapshots.size() - 1; i > 0; --i) {
        stack.undo(doc);
        CHECK(sortedIds(doc) == snapshots[i - 1]);
    }
    CHECK_FALSE(stack.canUndo());

    for (std::size_t i = 1; i < snapshots.size(); ++i) {
        stack.redo(doc);
        CHECK(sortedIds(doc) == snapshots[i]);
    }
    CHECK_FALSE(stack.canRedo());
}
