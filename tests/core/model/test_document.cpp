#include <catch2/catch_test_macros.hpp>

#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Document.hpp>

#include <algorithm>
#include <array>
#include <random>
#include <vector>

namespace {

using pongocad::core::geometry::Circle;
using pongocad::core::geometry::isClose;
using pongocad::core::geometry::LineSegment;
using pongocad::core::geometry::Vec2;
using pongocad::core::model::ColorRgb;
using pongocad::core::model::Document;
using pongocad::core::model::Entity;
using pongocad::core::model::EntityId;
using pongocad::core::model::Layer;
using pongocad::core::model::LayerId;

constexpr LayerId kLayerZero{1};
constexpr LayerId kLayerOsie{3};

LineSegment unitLine() {
    return LineSegment{Vec2{0.0, 0.0}, Vec2{10.0, 0.0}};
}

} // namespace

TEST_CASE("Document starts with default layer table and layer 0 active", "[core][model][layers]") {
    const Document doc;

    REQUIRE(doc.layers().size() == 5);
    CHECK(doc.activeLayerId() == kLayerZero);
    REQUIRE(doc.findLayerByName("0") != nullptr);
    CHECK(doc.findLayerByName("0")->id == kLayerZero);
    CHECK(doc.findLayerByName("Osie") != nullptr);
    CHECK(doc.findLayerByName("NieIstnieje") == nullptr);
    CHECK(doc.findLayer(LayerId{999}) == nullptr);
}

TEST_CASE("Document::addLayer makes names unique and assigns fresh ids", "[core][model][layers]") {
    Document doc;

    const auto idA = doc.addLayer("Osie", ColorRgb{1, 2, 3, true});
    const auto* layerA = doc.findLayer(idA);
    REQUIRE(layerA != nullptr);
    CHECK(layerA->name == "Osie1");
    CHECK_FALSE(layerA->color.byLayer); // a layer colour can never be ByLayer

    const auto idB = doc.addLayer("Osie", ColorRgb{});
    REQUIRE(doc.findLayer(idB) != nullptr);
    CHECK(doc.findLayer(idB)->name == "Osie2");
    CHECK(idA != idB);

    const auto idEmpty = doc.addLayer("", ColorRgb{});
    REQUIRE(doc.findLayer(idEmpty) != nullptr);
    CHECK(doc.findLayer(idEmpty)->name == "Warstwa");

    for (const auto& layer : doc.layers()) {
        if (layer.id == idA || layer.id == idB || layer.id == idEmpty) {
            continue;
        }
        CHECK(layer.id.value < idA.value);
    }
}

TEST_CASE("Document::updateLayer enforces naming and AutoCAD layer rules", "[core][model][layers]") {
    Document doc;

    SECTION("rename to a free name succeeds") {
        Layer osie = *doc.findLayer(kLayerOsie);
        osie.name = "Osie symetrii";
        CHECK(doc.updateLayer(osie));
        CHECK(doc.findLayer(kLayerOsie)->name == "Osie symetrii");
    }

    SECTION("rename to a name used by another layer fails") {
        Layer osie = *doc.findLayer(kLayerOsie);
        osie.name = "Wymiary";
        CHECK_FALSE(doc.updateLayer(osie));
        CHECK(doc.findLayer(kLayerOsie)->name == "Osie");
    }

    SECTION("empty name and unknown id are rejected") {
        Layer osie = *doc.findLayer(kLayerOsie);
        osie.name.clear();
        CHECK_FALSE(doc.updateLayer(osie));

        Layer ghost{};
        ghost.id = LayerId{999};
        ghost.name = "Duch";
        CHECK_FALSE(doc.updateLayer(ghost));
    }

    SECTION("layer 0 keeps its name but accepts other changes") {
        Layer zero = *doc.findLayer(kLayerZero);
        zero.name = "Zero";
        zero.visible = false;
        CHECK(doc.updateLayer(zero));
        CHECK(doc.findLayer(kLayerZero)->name == "0");
        CHECK_FALSE(doc.findLayer(kLayerZero)->visible);
    }

    SECTION("active layer cannot be frozen, others can") {
        Layer zero = *doc.findLayer(kLayerZero);
        zero.frozen = true;
        CHECK(doc.updateLayer(zero));
        CHECK_FALSE(doc.findLayer(kLayerZero)->frozen);

        Layer osie = *doc.findLayer(kLayerOsie);
        osie.frozen = true;
        CHECK(doc.updateLayer(osie));
        CHECK(doc.findLayer(kLayerOsie)->frozen);
    }
}

TEST_CASE("Document layer removal rules", "[core][model][layers]") {
    Document doc;

    CHECK_FALSE(doc.canRemoveLayer(kLayerZero));
    CHECK_FALSE(doc.canRemoveLayer(LayerId{999}));

    doc.setActiveLayerId(kLayerOsie);
    CHECK_FALSE(doc.canRemoveLayer(kLayerOsie));
    doc.setActiveLayerId(kLayerZero);

    doc.addEntity(unitLine(), kLayerOsie);
    CHECK(doc.entityCountOnLayer(kLayerOsie) == 1);
    CHECK_FALSE(doc.canRemoveLayer(kLayerOsie));
    CHECK_FALSE(doc.removeLayer(kLayerOsie));

    const auto emptyId = doc.addLayer("Pusta", ColorRgb{});
    CHECK(doc.canRemoveLayer(emptyId));
    CHECK(doc.removeLayer(emptyId));
    CHECK(doc.findLayer(emptyId) == nullptr);
}

TEST_CASE("Document::setActiveLayerId ignores unknown layers", "[core][model][layers]") {
    Document doc;
    doc.setActiveLayerId(LayerId{999});
    CHECK(doc.activeLayerId() == kLayerZero);

    doc.setActiveLayerId(kLayerOsie);
    CHECK(doc.activeLayerId() == kLayerOsie);
}

TEST_CASE("Document::setLayers replaces the table and keeps ids monotonic", "[core][model][layers]") {
    Document doc;

    SECTION("empty table is ignored") {
        doc.setLayers({}, kLayerZero);
        CHECK(doc.layers().size() == 5);
    }

    SECTION("unknown active layer falls back to the first layer") {
        std::vector<Layer> table{
            Layer{LayerId{1}, "0", ColorRgb{}, true, false, false},
            Layer{LayerId{50}, "Duza", ColorRgb{}, true, false, false},
        };
        doc.setLayers(table, LayerId{777});
        CHECK(doc.layers().size() == 2);
        CHECK(doc.activeLayerId() == LayerId{1});

        // A newly added layer must not collide with id 50 from the restored table.
        const auto fresh = doc.addLayer("Nowa", ColorRgb{});
        CHECK(fresh.value > 50);
    }
}

TEST_CASE("Document::addEntity uses active layer/colour and never reuses ids", "[core][model][entities]") {
    Document doc;
    doc.setActiveLayerId(kLayerOsie);
    const ColorRgb red{255, 0, 0, false};
    doc.setActiveColor(red);

    const auto first = doc.addEntity(unitLine());
    const auto* entity = doc.findEntity(first);
    REQUIRE(entity != nullptr);
    CHECK(first.isValid());
    CHECK(entity->layerId == kLayerOsie);
    CHECK(entity->color == red);

    const auto explicitLayer = doc.addEntity(unitLine(), kLayerZero, ColorRgb::fromByLayer());
    CHECK(doc.findEntity(explicitLayer)->layerId == kLayerZero);
    CHECK(doc.findEntity(explicitLayer)->color.byLayer);

    REQUIRE(doc.removeEntity(explicitLayer).has_value());
    const auto third = doc.addEntity(unitLine());
    CHECK(third != explicitLayer);
    CHECK(third.value > explicitLayer.value);
}

TEST_CASE("Document entity lookups handle missing ids", "[core][model][entities]") {
    Document doc;
    const EntityId missing{12345};

    CHECK(doc.findEntity(missing) == nullptr);
    CHECK_FALSE(doc.removeEntity(missing).has_value());

    Entity ghost{};
    ghost.id = missing;
    ghost.geometry = unitLine();
    CHECK_FALSE(doc.updateEntity(ghost));
    CHECK(doc.entityCount() == 0);
}

TEST_CASE("Document::restoreEntity keeps ids and ignores duplicates", "[core][model][entities]") {
    Document doc;
    const auto id = doc.addEntity(unitLine());
    const auto removed = doc.removeEntity(id);
    REQUIRE(removed.has_value());
    CHECK(doc.entityCount() == 0);

    doc.restoreEntity(*removed);
    REQUIRE(doc.findEntity(id) != nullptr);
    doc.restoreEntity(*removed);
    CHECK(doc.entityCount() == 1);

    // Restoring an entity with a high id must advance the id counter.
    Entity foreign{};
    foreign.id = EntityId{500};
    foreign.geometry = unitLine();
    doc.restoreEntity(foreign);
    CHECK(doc.addEntity(unitLine()).value > 500);

    doc.clearEntities();
    CHECK(doc.entityCount() == 0);
}

TEST_CASE("Document::updateEntity replaces geometry in place", "[core][model][entities]") {
    Document doc;
    const auto id = doc.addEntity(unitLine());

    Entity changed = *doc.findEntity(id);
    changed.geometry = Circle{Vec2{5.0, 5.0}, 2.0};
    CHECK(doc.updateEntity(changed));
    CHECK(std::holds_alternative<Circle>(doc.findEntity(id)->geometry));
    CHECK(doc.entityCount() == 1);
}

TEST_CASE("Document::resolveEntityColor follows ByLayer", "[core][model][entities]") {
    Document doc;
    const auto byLayerId = doc.addEntity(unitLine(), kLayerOsie, ColorRgb::fromByLayer());
    const ColorRgb green{0, 255, 0, false};
    const auto explicitId = doc.addEntity(unitLine(), kLayerOsie, green);

    CHECK(doc.resolveEntityColor(*doc.findEntity(byLayerId)) == doc.findLayer(kLayerOsie)->color);
    CHECK(doc.resolveEntityColor(*doc.findEntity(explicitId)) == green);

    Entity orphan{};
    orphan.layerId = LayerId{999};
    const auto fallback = doc.resolveEntityColor(orphan);
    CHECK_FALSE(fallback.byLayer);
}

TEST_CASE("Document keeps draw order when removed entities are restored", "[core][model][entities]") {
    Document doc;
    const auto a = doc.addEntity(unitLine());
    const auto b = doc.addEntity(unitLine());
    const auto c = doc.addEntity(unitLine());
    const auto d = doc.addEntity(unitLine());

    const std::vector<EntityId> victims{d, b, EntityId{999}};
    auto removed = doc.removeEntities(victims);
    REQUIRE(removed.size() == 2);
    CHECK(removed[0].id == b); // returned in draw order
    CHECK(removed[1].id == d);
    REQUIRE(doc.entityCount() == 2);

    doc.restoreEntities(removed);
    REQUIRE(doc.entityCount() == 4);
    const std::vector<EntityId> order{
        doc.entities()[0].id, doc.entities()[1].id, doc.entities()[2].id, doc.entities()[3].id
    };
    CHECK(order == std::vector<EntityId>{a, b, c, d});

    // Single-entity restore also goes back to its slot, not to the end.
    auto single = doc.removeEntity(b);
    REQUIRE(single.has_value());
    doc.restoreEntity(*single);
    CHECK(doc.entities()[1].id == b);
}

TEST_CASE("Document::queryEntities finds arcs by their centre", "[core][model][index]") {
    using pongocad::core::geometry::Angle;
    using pongocad::core::geometry::Arc;
    using pongocad::core::geometry::BoundingBox;

    Document doc;
    // A 10..80 degree arc: its own bounding box does not contain its centre,
    // yet Center snap must still find it when the cursor is at the centre.
    const auto arcId = doc.addEntity(
        Arc{Vec2{500.0, 500.0}, 100.0, Angle::fromDegrees(10.0), Angle::fromDegrees(80.0)}
    );
    const auto nearCentre = BoundingBox{Vec2{498.0, 498.0}, Vec2{502.0, 502.0}};
    REQUIRE_FALSE(doc.findEntity(arcId)->boundingBox().intersects(nearCentre));

    const auto hits = doc.queryEntities(nearCentre);
    REQUIRE(hits.size() == 1);
    CHECK(hits.front()->id == arcId);
}

TEST_CASE("Document::queryEntities stays in sync with every mutation", "[core][model][index]") {
    using pongocad::core::geometry::BoundingBox;

    Document doc;
    const auto a = doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{10.0, 0.0}});
    const auto b = doc.addEntity(Circle{Vec2{300.0, 300.0}, 5.0});
    const auto aroundOrigin = BoundingBox{Vec2{-1.0, -1.0}, Vec2{1.0, 1.0}};
    const auto aroundFar = BoundingBox{Vec2{299.0, 299.0}, Vec2{301.0, 301.0}};

    CHECK(doc.queryEntities(aroundOrigin).size() == 1);

    Entity moved = *doc.findEntity(a);
    moved.geometry = LineSegment{Vec2{295.0, 300.0}, Vec2{305.0, 300.0}};
    REQUIRE(doc.updateEntity(moved));
    CHECK(doc.queryEntities(aroundOrigin).empty());
    const auto far = doc.queryEntities(aroundFar);
    REQUIRE(far.size() == 2);
    CHECK(far[0]->id == a); // draw order
    CHECK(far[1]->id == b);

    auto removed = doc.removeEntity(b);
    CHECK(doc.queryEntities(aroundFar).size() == 1);
    doc.restoreEntity(*removed);
    CHECK(doc.queryEntities(aroundFar).size() == 2);

    doc.clearEntities();
    CHECK(doc.queryEntities(aroundFar).empty());
}

TEST_CASE("Document::queryEntities never misses an entity within pick distance", "[core][model][index]") {
    using pongocad::core::geometry::Angle;
    using pongocad::core::geometry::Arc;
    using pongocad::core::geometry::BoundingBox;
    using pongocad::core::geometry::Polyline;

    std::mt19937_64 rng{77};
    std::uniform_real_distribution<double> pos{0.0, 1000.0};
    std::uniform_real_distribution<double> size{0.5, 150.0};
    std::uniform_real_distribution<double> deg{0.0, 360.0};
    std::uniform_int_distribution<int> kind{0, 3};

    Document doc;
    for (int i = 0; i < 400; ++i) {
        const Vec2 p{pos(rng), pos(rng)};
        switch (kind(rng)) {
            case 0:
                doc.addEntity(LineSegment{p, p + Vec2{size(rng), size(rng)}});
                break;
            case 1:
                doc.addEntity(Circle{p, size(rng)});
                break;
            case 2: {
                const double start = deg(rng);
                doc.addEntity(Arc{p, size(rng), Angle::fromDegrees(start), Angle::fromDegrees(start + deg(rng))});
                break;
            }
            default:
                doc.addEntity(Polyline::makeRectangle(p, p + Vec2{size(rng), size(rng)}));
                break;
        }
    }

    constexpr double tol = 6.0;
    for (int q = 0; q < 300; ++q) {
        const Vec2 cursor{pos(rng), pos(rng)};
        const auto found = doc.queryEntities(
            BoundingBox{cursor - Vec2{tol, tol}, cursor + Vec2{tol, tol}}
        );
        for (const auto& entity : doc.entities()) {
            if (entity.distanceToPoint(cursor) > tol) {
                continue;
            }
            const bool present = std::ranges::any_of(found, [&](const Entity* e) { return e->id == entity.id; });
            REQUIRE(present);
        }
    }
}

TEST_CASE("Document::computeExtents skips hidden and frozen layers", "[core][model][entities]") {
    Document doc;
    CHECK_FALSE(doc.computeExtents().isValid());

    doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{10.0, 10.0}}, kLayerZero);
    doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{1000.0, 1000.0}}, kLayerOsie);

    CHECK(isClose(doc.computeExtents().max.x, 1000.0));

    Layer osie = *doc.findLayer(kLayerOsie);
    osie.visible = false;
    REQUIRE(doc.updateLayer(osie));
    CHECK(isClose(doc.computeExtents().max.x, 10.0));

    osie.visible = true;
    osie.frozen = true;
    REQUIRE(doc.updateLayer(osie));
    CHECK(isClose(doc.computeExtents().max.x, 10.0));
}

TEST_CASE("Document::revision changes with every entity or layer change", "[core][model]") {
    Document doc;
    auto last = doc.revision();
    const auto changed = [&] {
        const bool result = doc.revision() != last;
        last = doc.revision();
        return result;
    };

    const auto id = doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{1.0, 0.0}});
    CHECK(changed());
    auto entity = *doc.findEntity(id);
    entity.geometry = Circle{Vec2{0.0, 0.0}, 2.0};
    doc.updateEntity(entity);
    CHECK(changed());
    const auto removed = doc.removeEntity(id);
    CHECK(changed());
    doc.restoreEntity(*removed);
    CHECK(changed());
    const auto layer = doc.addLayer("A", ColorRgb{1, 2, 3});
    CHECK(changed());
    auto updated = *doc.findLayer(layer);
    updated.visible = false;
    doc.updateLayer(updated);
    CHECK(changed());
    const std::array ids{id};
    doc.removeEntities(ids);
    CHECK(changed());
    doc.clearEntities();
    CHECK(changed());

    (void)doc.queryEntities(doc.computeExtents());
    (void)doc.findEntity(id);
    CHECK_FALSE(changed());
}

TEST_CASE("A document tells where its objects have changed", "[model][document]") {
    using pongocad::core::geometry::BoundingBox;
    using pongocad::core::geometry::LineSegment;
    constexpr auto kModel = pongocad::core::model::SpaceId::model();
    pongocad::core::model::Document doc;
    const auto id = doc.addEntity(LineSegment{{0.0, 0.0}, {10.0, 5.0}});
    const auto before = doc.revision();
    REQUIRE(doc.changedArea(before, kModel));
    CHECK_FALSE(doc.changedArea(before, kModel)->isValid());

    auto entity = *doc.findEntity(id);
    entity.geometry = LineSegment{{20.0, 0.0}, {30.0, 5.0}};
    doc.updateEntity(entity);
    auto area = doc.changedArea(before, kModel);
    REQUIRE(area);
    CHECK(area->contains({0.0, 0.0})); // where it was
    CHECK(area->contains({30.0, 5.0}));

    const auto moved = doc.revision();
    doc.removeEntity(id);
    area = doc.changedArea(moved, kModel);
    REQUIRE(area);
    CHECK_FALSE(area->contains({0.0, 0.0}));
    CHECK(area->contains({25.0, 2.0}));

    doc.addLayer("Other", {1, 2, 3});
    doc.addEntity(LineSegment{{0.0, 0.0}, {1.0, 1.0}});
    CHECK_FALSE(doc.changedArea(moved, kModel)); // a layer may change the look of anything

    const auto old = doc.revision();
    for (int i = 0; i < 2000; ++i) {
        doc.addEntity(LineSegment{{0.0, 0.0}, {1.0, 1.0}});
    }
    CHECK_FALSE(doc.changedArea(old, kModel));
    CHECK(doc.changedArea(doc.revision() - 100, kModel));

    const auto here = doc.revision();
    const auto sheet = doc.makeLayout();
    doc.setLayouts({sheet});
    doc.setCurrentSpace(sheet.id);
    const auto onSheet = doc.revision();
    doc.addEntity(LineSegment{{0.0, 0.0}, {1.0, 1.0}});
    CHECK_FALSE(doc.changedArea(here, sheet.id)); // the sheets changed too
    CHECK(doc.changedArea(onSheet, sheet.id));
    CHECK_FALSE(doc.changedArea(onSheet, kModel));
}
