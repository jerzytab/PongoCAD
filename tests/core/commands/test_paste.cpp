#include <microcad/core/commands/Paste.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <memory>

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
using namespace microcad::core::commands;

namespace {

/// A drawing with a line on a layer of its own and a block that uses it.
struct Source {
    model::Document doc;
    model::EntityId line;
    model::EntityId insert;
    Source() {
        const auto dashed = doc.defineLinetype("MOJA", "", {3.0, -1.0});
        const auto walls = doc.addLayer("Ściany", model::ColorRgb{200, 10, 10});
        auto layer = *doc.findLayer(walls);
        layer.linetype = dashed;
        layer.locked = true;
        doc.updateLayer(layer);
        line = doc.addEntity(geo::LineSegment{{10, 10}, {20, 10}}, walls);
        doc.addEntity(geo::Circle{{100, 100}, 5.0});
        model::Entity part;
        part.layerId = walls;
        part.geometry = geo::Circle{{0, 0}, 1.0};
        const auto block = model::makeBlock("ŚRUBA", {0, 0}, {part});
        insert = doc.addEntity(model::Insert{block, {15, 12}, 1.0, 1.0, {}});
    }
};

} // namespace

TEST_CASE("Copied objects bring the tables they use", "[commands][paste]") {
    const Source source;
    const std::vector ids{source.insert, source.line};
    const auto copy = copyOfObjects(source.doc, ids);
    REQUIRE(copy.entityCount() == 2);
    CHECK(std::holds_alternative<geo::LineSegment>(copy.entities()[0].geometry)); // draw order
    CHECK(copy.layers().size() == 2);
    CHECK(copy.blocks().size() == 1);
    CHECK(geo::areClose(objectBounds(copy).min, {10, 10}));
}

TEST_CASE("Pasting into another drawing matches tables by name", "[commands][paste]") {
    const Source source;
    const std::vector ids{source.line, source.insert};
    const auto objects = std::make_shared<const model::Document>(copyOfObjects(source.doc, ids));

    model::Document target;
    target.addLayer("Inna", model::ColorRgb{1, 2, 3}); // takes the id the source used
    const auto layersBefore = target.layers().size();
    UndoStack undo;
    undo.executeAndPush(std::make_unique<PasteCommand>(objects, geo::Vec2{5, 0}), target);

    REQUIRE(target.entityCount() == 2);
    const auto& line = target.entities()[0];
    CHECK(geo::areClose(std::get<geo::LineSegment>(line.geometry).start, {15, 10}));
    const auto* layer = target.findLayer(line.layerId);
    REQUIRE(layer != nullptr);
    CHECK(layer->name == "Ściany");
    CHECK(layer->color == model::ColorRgb{200, 10, 10});
    CHECK_FALSE(layer->locked);
    CHECK(target.resolveEntityLinetype(line).name == "MOJA");
    const auto block = target.findBlock("ŚRUBA");
    REQUIRE(block);
    CHECK(block->entities.front().layerId == layer->id);

    const auto pastedId = line.id;
    undo.undo(target);
    CHECK(target.entityCount() == 0);
    CHECK(target.layers().size() == layersBefore);
    CHECK(target.blocks().empty());
    undo.redo(target);
    REQUIRE(target.entityCount() == 2);
    CHECK(target.entities()[0].id == pastedId);
    CHECK(target.findLayerByName("Ściany") != nullptr);
    CHECK(target.blocks().size() == 1);
}

TEST_CASE("What the drawing already has stays as it is", "[commands][paste]") {
    const Source source;
    const std::vector ids{source.line};
    const auto objects = std::make_shared<const model::Document>(copyOfObjects(source.doc, ids));
    model::Document target;
    const auto own = target.addLayer("Ściany", model::ColorRgb{9, 9, 9});
    PasteCommand{objects, {}}.execute(target);
    CHECK(target.entities().front().layerId == own);
    CHECK(target.findLayer(own)->color == model::ColorRgb{9, 9, 9});
}

TEST_CASE("Objects can arrive as one block", "[commands][paste]") {
    const Source source;
    const std::vector ids{source.line, source.insert};
    const auto one = asOneBlock(copyOfObjects(source.doc, ids), {10, 10}, "WKLEJONY1");
    REQUIRE(one.entityCount() == 1);
    model::Document target;
    PasteCommand{std::make_shared<const model::Document>(one), {90, 90}}.execute(target);
    REQUIRE(target.entityCount() == 1);
    const auto& insert = std::get<model::Insert>(target.entities().front().geometry);
    CHECK(insert.blockName() == "WKLEJONY1");
    CHECK(geo::areClose(insert.position, {100, 100}));
    CHECK(target.blocks().size() == 2);
    CHECK(geo::areClose(insert.boundingBox().min, {100, 100}));
}

TEST_CASE("Pasting on a sheet puts the objects there", "[commands][paste]") {
    const Source source;
    const std::vector ids{source.line};
    const auto objects = std::make_shared<const model::Document>(copyOfObjects(source.doc, ids));
    model::Document target;
    const auto layout = target.makeLayout();
    target.setLayouts({layout});
    target.setCurrentSpace(layout.id);
    PasteCommand{objects, {}}.execute(target);
    CHECK(target.entities().front().space == layout.id);
}
