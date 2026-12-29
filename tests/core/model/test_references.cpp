// External references: a block whose contents come from another drawing.

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/LayerCommands.hpp>
#include <pongocad/core/commands/References.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/DrawOrder.hpp>
#include <pongocad/core/model/References.hpp>
#include <pongocad/core/snap/SnapEngine.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>

using namespace pongocad::core;
using namespace pongocad::core::model;
namespace geo = pongocad::core::geometry;
using commands::AttachReferenceCommand;
using commands::SetReferenceCommand;
using geo::Vec2;

namespace {

/// Two roads on a layer of their own, one line on "0", a well as a block and a text.
Document map(double shift = 0.0) {
    Document out;
    const auto roads = out.addLayer("DROGI", {255, 0, 0, false});
    out.addEntity(geo::LineSegment{{shift, 0.0}, {shift + 100.0, 0.0}}, roads);
    out.addEntity(geo::LineSegment{{shift, 10.0}, {shift + 100.0, 10.0}}, roads);
    out.addEntity(geo::LineSegment{{shift, 20.0}, {shift + 100.0, 20.0}}, LayerId{1});
    Entity ring;
    ring.geometry = geo::Circle{{}, 1.0};
    ring.layerId = roads;
    out.addEntity(Insert{makeBlock("Studnia", {}, {ring}), {50.0, 5.0}, 1.0, 1.0, {}}, LayerId{1});
    auto styles = out.textStyles();
    styles.styles.front().widthFactor = 2.0;
    out.setTextStyles(styles);
    geo::Text text;
    text.style = out.currentTextStyle();
    text.setContent("Leśna");
    out.addEntity(text, roads);
    return out;
}

std::shared_ptr<const Document> shared(Document document) {
    return std::make_shared<const Document>(std::move(document));
}

const Insert& insertIn(const Document& document) {
    const auto& all = document.entities();
    const auto at = std::ranges::find_if(all, [](const Entity& e) { return std::holds_alternative<Insert>(e.geometry); });
    REQUIRE(at != all.end());
    return std::get<Insert>(at->geometry);
}

} // namespace

TEST_CASE("Attached drawing lies under the others on a locked layer", "[model][reference]") {
    Document document;
    const auto own = document.addEntity(geo::Circle{{}, 5.0});
    const auto layersBefore = document.layers().size();
    AttachReferenceCommand attach{"mapa", "C:/mapy/mapa.pongo", shared(map()), {{10.0, 0.0}, 2.0, {}, true}};
    attach.execute(document);

    const auto block = document.findBlock("mapa");
    REQUIRE(block);
    CHECK(isReference(*block));
    CHECK(block->entities.size() == 5);
    CHECK_FALSE(document.findBlock("Studnia")); // stays inside
    const auto* roads = document.findLayerByName("mapa|DROGI");
    REQUIRE(roads != nullptr);
    CHECK(isReferenceLayer(document, roads->id));
    CHECK(roads->color == ColorRgb{255, 0, 0, false});
    const auto* underlay = document.findLayerByName(commands::kUnderlayLayer);
    REQUIRE(underlay != nullptr);
    CHECK(underlay->locked);
    CHECK(document.activeLayerId() != underlay->id);

    const auto drawn = entitiesInDrawOrder(document);
    REQUIRE(drawn.size() == 2);
    CHECK(drawn.back()->id == own);
    CHECK(drawn.front()->layerId == underlay->id);
    const auto parts = partsOf(*drawn.front());
    REQUIRE(parts.size() == 5);
    CHECK(std::get<geo::LineSegment>(parts[0].geometry).end.distanceTo({210.0, 0.0}) < 1e-9);
    CHECK(parts[0].layerId == roads->id);
    CHECK(parts[2].layerId == underlay->id); // "0" is the layer of the insert

    attach.undo(document);
    CHECK(document.entityCount() == 1);
    CHECK(document.blocks().empty());
    CHECK(document.layers().size() == layersBefore);
    attach.execute(document);
    CHECK(document.entityCount() == 2);
    CHECK(document.findBlock("mapa")->entities.size() == 5);
}

TEST_CASE("Reference keeps its styles and blocks apart from those of the drawing", "[model][reference]") {
    Document document;
    Entity square;
    square.geometry = geo::LineSegment{{}, {1.0, 1.0}};
    document.defineBlock(makeBlock("Studnia", {}, {square}));
    REQUIRE(putReference(document, map(), "mapa", "mapa.pongo"));
    const auto contents = document.findBlock("mapa")->entities;
    const auto& well = std::get<Insert>(contents[3].geometry);
    CHECK(std::holds_alternative<geo::Circle>(well.block->entities.front().geometry));
    CHECK(geo::isClose(std::get<geo::Text>(contents[4].geometry).style.widthFactor, 2.0));

    auto styles = document.textStyles();
    styles.styles.front().widthFactor = 0.5;
    document.setTextStyles(styles);
    document.defineBlock(makeBlock("Studnia", {}, {square, square}));
    const auto after = document.findBlock("mapa")->entities;
    CHECK(geo::isClose(std::get<geo::Text>(after[4].geometry).style.widthFactor, 2.0));
    CHECK(std::get<Insert>(after[3].geometry).block->entities.size() == 1);
}

TEST_CASE("Reloaded reference shows the new contents and keeps the layers as set here", "[model][reference]") {
    Document document;
    AttachReferenceCommand{"mapa", "mapa.pongo", shared(map()), {}}.execute(document);
    auto roads = *document.findLayerByName("mapa|DROGI");
    roads.visible = false;
    document.updateLayer(roads);

    auto changed = map(1000.0);
    changed.addLayer("RZEKI", {0, 0, 255, false});
    changed.addEntity(geo::LineSegment{{}, {1.0, 1.0}}, changed.findLayerByName("RZEKI")->id);
    SetReferenceCommand reload{"mapa", "inna.pongo", shared(std::move(changed))};
    reload.execute(document);
    CHECK(insertIn(document).block->entities.size() == 6);
    CHECK(insertIn(document).block->traits.file == "inna.pongo");
    CHECK(insertIn(document).boundingBox().max.x > 1000.0);
    CHECK_FALSE(document.findLayerByName("mapa|DROGI")->visible);
    CHECK(document.findLayerByName("mapa|RZEKI") != nullptr);

    reload.undo(document);
    CHECK(insertIn(document).block->entities.size() == 5);
    CHECK(document.findLayerByName("mapa|RZEKI") == nullptr);

    putMissingReference(document, "mapa", "mapa.pongo");
    CHECK(insertIn(document).block->traits.fileMissing);
    CHECK(insertIn(document).block->entities.size() == 1);
    CHECK(document.findLayerByName("mapa|DROGI") != nullptr);
}

TEST_CASE("Detached reference takes its inserts and layers with it", "[model][reference]") {
    Document document;
    AttachReferenceCommand{"mapa", "mapa.pongo", shared(map()), {}}.execute(document);
    AttachReferenceCommand{"mapa", "mapa.pongo", shared(map()), {{500.0, 0.0}, 1.0, {}, false}}.execute(document);
    document.addEntity(geo::Circle{{}, 5.0});
    auto detach = commands::detachReference(document, "mapa");
    REQUIRE(detach);
    detach->execute(document);
    CHECK(document.entityCount() == 1);
    CHECK(document.blocks().empty());
    CHECK(document.findLayerByName("mapa|DROGI") == nullptr);
    detach->undo(document);
    CHECK(document.entityCount() == 3);
    CHECK(document.findBlock("mapa")->entities.size() == 5);
    CHECK(document.findLayerByName("mapa|DROGI") != nullptr);

    auto blocks = document.blocks(); // inside a block of the drawing it must stay
    document.defineBlock(makeBlock("Ramka", {}, {document.entities().front()}));
    CHECK_FALSE(commands::detachReference(document, "mapa"));
    CHECK_FALSE(commands::detachReference(document, "Ramka"));
}

TEST_CASE("Commands for blocks and layers leave references alone", "[model][reference]") {
    Document document;
    AttachReferenceCommand{"mapa", "mapa.pongo", shared(map()), {}}.execute(document);
    const auto roads = document.findLayerByName("mapa|DROGI")->id;
    const auto line = document.addEntity(geo::LineSegment{{}, {1.0, 0.0}});
    CHECK_FALSE(commands::deleteLayers(document, {roads}));
    CHECK_FALSE(commands::mergeLayers(document, {roads}, LayerId{1}));
    CHECK_FALSE(commands::mergeLayers(document, {LayerId{2}}, roads));
    commands::BlockRequest request;
    request.name = "MAPA";
    request.objects = {line};
    CHECK_FALSE(commands::makeBlockCommand(document, request));
    const auto insert = std::ranges::find_if(document.entities(), [](const Entity& e) { return std::holds_alternative<Insert>(e.geometry); });
    document.removeEntity(insert->id);
    CHECK(commands::unusedBlocks(document).empty());
    CHECK(commands::freeReferenceName(document, "mapa") == "mapa 2");
    CHECK(commands::freeReferenceName(document, "a|b") == "a_b");
}

TEST_CASE("Reference becomes blocks of the drawing for files that go elsewhere", "[model][reference]") {
    Document document;
    CHECK_FALSE(withOwnReferences(document));
    Entity square;
    square.geometry = geo::LineSegment{{}, {1.0, 1.0}};
    document.defineBlock(makeBlock("Studnia", {}, {square}));
    AttachReferenceCommand{"mapa", "mapa.pongo", shared(map()), {}}.execute(document);
    const auto own = withOwnReferences(document);
    REQUIRE(own);
    CHECK(own->findLayerByName("mapa$0$DROGI") != nullptr);
    CHECK(std::ranges::none_of(own->layers(), [](const Layer& layer) { return layer.name.contains('|'); }));
    const auto block = own->findBlock("mapa");
    REQUIRE(block);
    CHECK_FALSE(isReference(*block));
    const auto well = own->findBlock("mapa$0$Studnia");
    REQUIRE(well);
    CHECK(std::holds_alternative<geo::Circle>(well->entities.front().geometry));
    CHECK(own->findBlock("Studnia")->entities.size() == 1);
    CHECK(geo::isClose(own->findTextStyle("mapa$0$Standard")->widthFactor, 2.0));
}

TEST_CASE("Parts of a large block near a place are the same as all of them there", "[model][reference][block]") {
    std::vector<Entity> many;
    for (int i = 0; i < 40; ++i) {
        for (int j = 0; j < 40; ++j) {
            Entity entity;
            entity.geometry = geo::Circle{{10.0 * i, 10.0 * j}, 2.0 + 0.1 * j};
            entity.layerId = LayerId{1};
            many.push_back(entity);
        }
    }
    Entity small;
    small.geometry = Insert{makeBlock("Kropka", {}, {many.front()}), {55.0, 55.0}, 1.0, 1.0, {}};
    small.layerId = LayerId{1};
    many.push_back(small);
    const auto block = makeBlock("Siatka", {5.0, 5.0}, many);
    REQUIRE(block->index);
    for (const auto& insert : {
             Insert{block, {100.0, 50.0}, 1.0, 1.0, {}},
             Insert{block, {100.0, 50.0}, -2.0, 2.0, geo::Angle::fromDegrees(30.0)},
             Insert{block, {-7.0, 3.0}, 0.5, 0.5, geo::Angle::fromDegrees(90.0)},
         }) {
        Entity whole;
        whole.geometry = insert;
        const auto all = partsOf(whole);
        REQUIRE(all.size() == many.size());
        geo::BoundingBox box;
        double nearest = 1e9;
        const Vec2 at = insert.position + Vec2{33.0, 41.0};
        const geo::BoundingBox area{at - Vec2{15.0, 15.0}, at + Vec2{15.0, 15.0}};
        std::ptrdiff_t inside = 0;
        for (const auto& part : all) {
            box.expandToInclude(part.boundingBox());
            nearest = std::min(nearest, part.distanceToPoint(at));
            inside += part.boundingBox().intersects(area) ? 1 : 0;
        }
        const auto near = partsNear(whole, area);
        CHECK(near.size() < all.size() / 2);
        CHECK(std::ranges::count_if(near, [&](const Entity& p) { return p.boundingBox().intersects(area); }) == inside);
        CHECK(insert.boundingBox().min.distanceTo(box.min) < 1e-6);
        CHECK(insert.boundingBox().max.distanceTo(box.max) < 1e-6);
        CHECK(geo::isClose(insert.distanceToPoint(at), nearest));
        CHECK(geo::isClose(insert.closestPoint(at).distanceTo(at), nearest));
    }
}

TEST_CASE("Points of an underlay can be snapped to", "[model][reference][snap]") {
    Document document;
    AttachReferenceCommand{"mapa", "mapa.pongo", shared(map()), {{1000.0, 0.0}, 1.0, {}, true}}.execute(document);
    const snap::SnapEngine engine;
    const auto found = engine.findBestSnap(document, {1100.5, 10.4}, 2.0);
    REQUIRE(found.type == snap::SnapType::Endpoint);
    CHECK(found.point.distanceTo({1100.0, 10.0}) < 1e-9);
}

TEST_CASE("A bound reference is a block of the drawing", "[model][reference]") {
    Document document;
    AttachReferenceCommand{"mapa", "mapa.pongo", shared(map()), {{}, 1.0, {}, false}}.execute(document);
    document.addLayer("mapa$0$inna", {}); // $0$ is taken
    const auto roads = document.findLayerByName("mapa|DROGI")->id;
    commands::UndoStack undo;
    auto bind = commands::bindReference(document, "mapa");
    REQUIRE(bind);
    undo.executeAndPush(std::move(bind), document);

    CHECK_FALSE(isReference(*document.findBlock("mapa")));
    CHECK(document.findLayer(roads)->name == "mapa$1$DROGI");
    CHECK(document.findBlock("mapa$1$Studnia"));
    CHECK(insertIn(document).block->entities.size() == 5);
    CHECK_FALSE(commands::bindReference(document, "mapa"));

    undo.undo(document);
    CHECK(isReference(*document.findBlock("mapa")));
    CHECK(document.findLayer(roads)->name == "mapa|DROGI");
    CHECK_FALSE(document.findBlock("mapa$1$Studnia"));
}

TEST_CASE("A reference without its file cannot be bound", "[model][reference]") {
    Document document;
    putMissingReference(document, "mapa", "mapa.pongo");
    CHECK_FALSE(commands::bindReference(document, "mapa"));
}
