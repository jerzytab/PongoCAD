#include <pongocad/core/commands/Paste.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <memory>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using namespace pongocad::core::commands;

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

TEST_CASE("A layout of another drawing comes with its sheet", "[commands][paste][layout]") {
    auto source = std::make_shared<model::Document>();
    model::DrawingUnits units = source->units();
    units.insertUnit = 6; // metres
    source->setUnits(units);
    auto sheet = source->makeLayout();
    sheet.name = "A3";
    sheet.width = 420.0;
    source->setLayouts({sheet});
    const auto frame = source->addLayer("Ramka", {});
    const auto notes = source->addLayer("Uwagi", {});
    const auto walls = source->addLayer("Mury", {});
    source->addEntity(geo::LineSegment{{0, 0}, {5, 5}}, walls); // stays in its model
    source->setCurrentSpace(sheet.id);
    source->addEntity(geo::LineSegment{{10, 10}, {410, 10}}, frame);
    model::SheetView view;
    view.center = {200, 150};
    view.width = 100;
    view.height = 100;
    view.viewCenter = {2.0, 3.0};
    view.scale = 10.0; // 1:100 in metres
    view.frozenLayers = {notes, walls};
    view.setLook({walls, model::ColorRgb{1, 2, 3}, {}, {}});
    source->addEntity(view, frame);

    model::Document target;
    units = target.units();
    units.insertUnit = 4; // millimetres
    target.setUnits(units);
    target.addLayer("Domowa", {});
    const auto mury = target.addLayer("Mury", {});
    auto own = target.makeLayout();
    own.name = "a3";
    target.setLayouts({own});
    const auto viewIn = [&] {
        for (const auto& entity : target.entities()) {
            if (const auto* v = std::get_if<model::SheetView>(&entity.geometry)) {
                return *v;
            }
        }
        return model::SheetView{};
    };
    SECTION("nothing where it looked: the middle of the model") {
        target.addEntity(geo::LineSegment{{90000, 90000}, {90200, 90000}});
        auto command = PasteCommand::ofLayout(source, sheet.id);
        command->execute(target);
        REQUIRE(target.layouts().size() == 2);
        const auto added = target.layouts()[1];
        CHECK(added.name == "A3 (2)");
        CHECK(geo::isClose(added.width, 420.0));
        CHECK(target.currentSpace().isModel());
        CHECK(target.entityCount() == 3);
        CHECK(target.findLayerByName("Ramka") != nullptr);
        CHECK(target.findLayerByName("Uwagi") == nullptr);
        const auto shown = viewIn();
        CHECK(geo::isClose(shown.scale, 0.01));
        CHECK(geo::areClose(shown.viewCenter, {90100, 90000}));
        CHECK(shown.frozenLayers == std::vector{mury});
        REQUIRE(shown.looks.size() == 1);
        CHECK(shown.looks[0].layer == mury);
        for (const auto& entity : target.entities()) {
            CHECK((entity.space.isModel() || entity.space == added.id));
        }

        command->undo(target);
        CHECK(target.layouts().size() == 1);
        CHECK(target.entityCount() == 1);
        CHECK(target.findLayerByName("Ramka") == nullptr);
        command->execute(target);
        CHECK(target.layouts().size() == 2);
        CHECK(target.entityCount() == 3);
        CHECK(viewIn().frozenLayers == std::vector{mury});
    }
    SECTION("the same place when there is something in it") {
        target.addEntity(geo::LineSegment{{0, 0}, {4000, 4000}});
        PasteCommand::ofLayout(source, sheet.id)->execute(target);
        CHECK(geo::areClose(viewIn().viewCenter, {2000, 3000}));
    }
}

TEST_CASE("Hyperlinks go with copies and can be undone", "[commands][paste][hyperlink]") {
    model::Document doc;
    const auto line = doc.addEntity(geo::LineSegment{{0, 0}, {10, 0}});
    const auto locked = doc.addLayer("Zamknięta", {});
    auto layer = *doc.findLayer(locked);
    layer.locked = true;
    doc.updateLayer(layer);
    const auto fixed = doc.addEntity(geo::Circle{{0, 0}, 1.0}, locked);
    const std::vector both{line, fixed};
    const auto link = std::make_shared<const model::Hyperlink>(model::Hyperlink{"plan.pdf", "", "Plan"});
    auto change = setHyperlink(doc, both, link);
    REQUIRE(change);
    change->execute(doc);
    CHECK(doc.findEntity(line)->hyperlink == link);
    CHECK(doc.findEntity(fixed)->hyperlink == nullptr);
    CHECK(setHyperlink(doc, both, std::make_shared<const model::Hyperlink>(*link)) == nullptr);

    AddEntitiesCommand copy{std::vector{AddEntitiesCommand::NewEntitySpec::like(*doc.findEntity(line), geo::LineSegment{{0, 5}, {10, 5}})}};
    copy.execute(doc);
    CHECK(copy.createdEntities().front().hyperlink == link);

    model::Document other;
    PasteCommand{std::make_shared<const model::Document>(copyOfObjects(doc, std::vector{line})), {}}.execute(other);
    REQUIRE(other.entityCount() == 1);
    CHECK(other.entities().front().hyperlink == link);

    change->undo(doc);
    CHECK(doc.findEntity(line)->hyperlink == nullptr);
}
