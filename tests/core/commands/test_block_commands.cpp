#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <vector>

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
using namespace microcad::core::commands;

namespace {

model::Entity part(model::EntityGeometry geometry) {
    model::Entity entity;
    entity.geometry = std::move(geometry);
    return entity;
}

model::Insert insertOf(const model::BlockPtr& block, geo::Vec2 at = {}) {
    return model::Insert{block, at, 1.0, 1.0, {}};
}

/// "Okno" is inserted in the drawing and in "Ściana"; "Ściana" is inserted
/// too. "Stary" is not, and it alone contains "Detal".
struct Drawing {
    model::Document doc;
    UndoStack undo;
    Drawing() {
        const auto window = model::makeBlock("Okno", {5, 5}, {part(geo::Circle{{5, 5}, 2.0})});
        doc.addEntity(insertOf(window, {100, 0}));
        doc.addEntity(insertOf(model::makeBlock("Ściana", {}, {part(insertOf(window, {10, 0}))})));
        const auto detail = model::makeBlock("Detal", {}, {part(geo::Circle{{0, 0}, 1.0})});
        doc.defineBlock(model::makeBlock("Stary", {}, {part(insertOf(detail))}));
    }
    [[nodiscard]] std::string nameOf(std::size_t index) const {
        return std::get<model::Insert>(doc.entities().at(index).geometry).blockName();
    }
};

} // namespace

TEST_CASE("Renaming a block reaches every insert", "[commands][block]") {
    Drawing d;
    const auto count = d.doc.blocks().size();
    d.undo.executeAndPush(std::make_unique<RenameBlockCommand>("Okno", "Okno 120"), d.doc);
    CHECK(d.nameOf(0) == "Okno 120");
    CHECK(d.doc.blocks().size() == count);
    CHECK_FALSE(d.doc.findBlock("Okno"));
    CHECK(model::usesBlock(*d.doc.findBlock("Ściana"), "Okno 120"));
    d.undo.undo(d.doc);
    CHECK(d.nameOf(0) == "Okno");
    CHECK(d.doc.blocks().size() == count);

    CHECK_FALSE(d.doc.renameBlock("Okno", "Stary"));
    CHECK_FALSE(d.doc.renameBlock("Brak", "Nowy"));
    CHECK(d.doc.renameBlock("Okno", "OKNO")); // only the case
    CHECK(d.nameOf(0) == "OKNO");
}

TEST_CASE("Only unused blocks are removed", "[commands][block]") {
    Drawing d;
    CHECK(blockUse(d.doc, "Okno").inserts == 1);
    CHECK(blockUse(d.doc, "Okno").inBlocks == 1);
    CHECK(unusedBlocks(d.doc).size() == 2);

    CHECK(removeBlocks(d.doc, {"Okno"}) == nullptr);
    CHECK(removeBlocks(d.doc, {"Detal"}) == nullptr); // "Stary" needs it
    d.undo.executeAndPush(removeBlocks(d.doc, unusedBlocks(d.doc)), d.doc);
    CHECK(d.doc.blocks().size() == 2);
    CHECK(unusedBlocks(d.doc).empty());
    d.undo.undo(d.doc);
    CHECK(d.doc.blocks().size() == 4);
    CHECK(d.doc.findBlock("Stary"));
}

TEST_CASE("The editor shows the contents around the base point", "[commands][block]") {
    const Drawing d;
    const auto contents = blockContents(d.doc, *d.doc.findBlock("Okno"));
    REQUIRE(contents.entityCount() == 1);
    CHECK(geo::areClose(std::get<geo::Circle>(contents.entities()[0].geometry).center, {0, 0}));
    CHECK_FALSE(contents.findBlock("Okno"));
    CHECK_FALSE(contents.findBlock("Ściana")); // holds the block itself
    CHECK(contents.findBlock("Stary"));
}

TEST_CASE("Saving the contents changes every insert in one step", "[commands][block]") {
    Drawing d;
    const auto entities = d.doc.entityCount();
    const auto before = d.doc.entities()[0].boundingBox();
    auto contents = blockContents(d.doc, *d.doc.findBlock("Okno"));
    const auto layer = contents.addLayer("Szyba", model::ColorRgb{1, 2, 3});
    contents.addEntity(geo::LineSegment{{0, 0}, {20, 0}}, layer);
    contents.removeLayer(model::LayerId{5}); // the drawing may still need it

    auto change = applyBlockContents(d.doc, contents, "Okno");
    REQUIRE(change);
    d.undo.executeAndPush(std::move(*change), d.doc);
    CHECK(d.doc.entityCount() == entities);
    // Same place, with the new line.
    CHECK(geo::areClose(d.doc.entities()[0].boundingBox().min, before.min));
    CHECK(geo::isClose(d.doc.entities()[0].boundingBox().max.x, 120.0));
    CHECK(geo::isClose(d.doc.entities()[1].boundingBox().max.x, 30.0)); // inside "Ściana"
    CHECK(d.doc.findLayerByName("Szyba") != nullptr);
    CHECK(d.doc.findLayer(model::LayerId{5}) != nullptr);

    d.undo.undo(d.doc);
    CHECK(geo::areClose(d.doc.entities()[0].boundingBox().max, before.max));
    CHECK(d.doc.findLayerByName("Szyba") == nullptr);
}

TEST_CASE("A block cannot be saved with itself inside", "[commands][block]") {
    Drawing d;
    auto contents = blockContents(d.doc, *d.doc.findBlock("Okno"));
    // As if pasted from another drawing.
    contents.addEntity(insertOf(model::makeBlock("Okno", {}, {part(geo::Circle{{0, 0}, 1.0})})));
    CHECK_FALSE(applyBlockContents(d.doc, contents, "Okno"));
}

TEST_CASE("Block names are checked", "[commands][block]") {
    CHECK(model::isValidBlockName("Drzwi 90 (lewe)"));
    CHECK_FALSE(model::isValidBlockName(""));
    CHECK_FALSE(model::isValidBlockName("*U1"));
    CHECK_FALSE(model::isValidBlockName("a\\b"));
    CHECK_FALSE(model::isValidBlockName("a\"b"));
}

TEST_CASE("BLOK makes a block of the objects and does with them what was asked", "[commands][block]") {
    using Objects = BlockRequest::Objects;
    model::Document doc;
    UndoStack undo;
    BlockRequest request;
    request.name = "Krzyzyk";
    request.base = {5.0, 5.0};
    const auto first = doc.addEntity(geo::LineSegment{{0.0, 5.0}, {10.0, 5.0}});
    const auto second = doc.addEntity(geo::LineSegment{{5.0, 0.0}, {5.0, 10.0}});
    request.objects = {second, first, model::EntityId{999}};
    request.traits = {.description = "Dwie kreski", .insertUnit = 4, .uniformScale = true, .explodable = false};

    const auto run = [&](Objects afterwards) {
        request.afterwards = afterwards;
        auto change = makeBlockCommand(doc, request);
        REQUIRE(change);
        undo.executeAndPush(std::move(*change), doc);
        REQUIRE(doc.findBlock("Krzyzyk"));
        CHECK(doc.findBlock("Krzyzyk")->traits == request.traits);
        CHECK(doc.findBlock("Krzyzyk")->entities.size() == 2);
    };
    run(Objects::Keep);
    CHECK(doc.entityCount() == 2);
    undo.undo(doc);
    CHECK(doc.blocks().empty());
    run(Objects::Delete);
    CHECK(doc.entityCount() == 0);
    undo.undo(doc);
    CHECK(doc.entityCount() == 2);
    run(Objects::Convert);
    REQUIRE(doc.entityCount() == 1);
    const auto& insert = std::get<model::Insert>(doc.entities()[0].geometry);
    CHECK(geo::areClose(insert.position, {5.0, 5.0}));
    CHECK(geo::isClose(insert.boundingBox().max.x, 10.0));
    // In the draw order, not in that of selecting.
    CHECK(std::get<geo::LineSegment>(insert.block->entities[0].geometry).start.y == 5.0);
    CHECK(model::explodeEntity(doc.entities()[0]).empty());

    // What is said about a block outlives changes of its name and contents.
    REQUIRE(doc.renameBlock("Krzyzyk", "Plus"));
    CHECK(doc.findBlock("Plus")->traits == request.traits);
    auto contents = blockContents(doc, *doc.findBlock("Plus"));
    contents.addEntity(geo::Circle{{0.0, 0.0}, 1.0});
    auto edited = applyBlockContents(doc, contents, "Plus");
    REQUIRE(edited);
    undo.executeAndPush(std::move(*edited), doc);
    CHECK(doc.findBlock("Plus")->entities.size() == 3);
    CHECK(doc.findBlock("Plus")->traits == request.traits);

    // The insert cannot become part of its own block.
    request.name = "Plus";
    request.objects = {doc.entities()[0].id};
    CHECK_FALSE(makeBlockCommand(doc, request));
    request.name = "a/b";
    CHECK_FALSE(makeBlockCommand(doc, request));
    request.name = "Nowy";
    CHECK(makeBlockCommand(doc, request));
    request.objects = {doc.addEntity(model::SheetView{})};
    CHECK_FALSE(makeBlockCommand(doc, request)); // stays on its sheet
}
