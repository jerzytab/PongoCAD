#include "fake_host.hpp"

#include <microcad/core/commands/Paste.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>

using namespace microcad::test;

namespace {

const model::Insert& strokesOf(const model::Document& doc) {
    const auto* insert = std::get_if<model::Insert>(&doc.entities().back().geometry);
    REQUIRE(insert != nullptr);
    return *insert;
}

} // namespace

TEST_CASE("SKARPA joins two objects with strokes", "[tools][slope]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0, 0}, {80, 0}});
    host.doc.addEntity(geo::LineSegment{{0, -8}, {80, -8}});
    auto tool = makeTool(ToolKind::Slope);
    tool->start(host);
    CHECK_FALSE(tool->acquiresPoints());
    CHECK(host.prompts.back() == "SKARPA Wybierz górną krawędź lub [Rysuj (R)] <koniec>:");
    tool->onPoint(host, {40, 40}); // nothing there
    CHECK(host.prompts.back().contains("górną"));
    tool->onPoint(host, {40, 0});
    CHECK(host.prompts.back().contains("dolną"));
    tool->onPoint(host, {40, 0}); // the same one
    CHECK(host.doc.entityCount() == 2);
    tool->onPoint(host, {40, -8});
    REQUIRE(host.doc.entityCount() == 3);
    const auto& insert = strokesOf(host.doc);
    CHECK(insert.block->name == "Skarpa 1");
    CHECK(insert.block->entities.size() == 21);
    CHECK(geo::areClose(insert.position, {0, 0}));
    CHECK(host.doc.entities().back().layerId == host.doc.activeLayerId());
    CHECK_FALSE(tool->isFinished()); // the other side of a dike may follow
    CHECK(host.prompts.back().contains("górną"));
    tool->finish(host);
    CHECK(tool->isFinished());
}

TEST_CASE("SKARPA draws the edges it is asked to", "[tools][slope]") {
    FakeHost host;
    const auto circle = host.doc.addEntity(geo::Circle{{0, 0}, 20.0});
    host.doc.setActiveColor({255, 0, 0});
    auto tool = makeTool(ToolKind::Slope);
    tool->start(host);
    tool->onPoint(host, {20, 0});
    REQUIRE(tool->onKeyword(host, "R"));
    CHECK(tool->acquiresPoints());
    for (const auto& p : std::to_array<geo::Vec2>({{-30, -30}, {30, -30}, {30, 30}})) {
        tool->onPoint(host, p);
    }
    CHECK_FALSE(tool->preview(host.doc, {}, {-30, 30}).shapes.empty());
    tool->onPoint(host, {-30, 30});
    REQUIRE(tool->onKeyword(host, "Z"));
    REQUIRE(host.doc.entityCount() == 3); // with the foot
    CHECK(host.doc.findEntity(circle) != nullptr);
    CHECK(std::get<geo::Polyline>(host.doc.entities()[1].geometry).closed);
    CHECK(host.doc.entities()[1].color == model::ColorRgb{255, 0, 0});
    CHECK(host.doc.entities()[2].color == model::ColorRgb{255, 0, 0});
    host.undoLast();
    CHECK(host.doc.entityCount() == 1);
    CHECK(host.doc.blocks().empty());
}

TEST_CASE("Edges without room between them can be shown again", "[tools][slope]") {
    FakeHost host;
    host.doc.addEntity(geo::LineSegment{{0, 0}, {80, 0}});
    host.doc.addEntity(geo::Point{{0, 20}});
    auto tool = makeTool(ToolKind::Slope);
    tool->start(host);
    tool->onPoint(host, {0, 20}); // a point is no edge
    CHECK(host.prompts.back().contains("górną"));
    tool->onPoint(host, {40, 0});
    REQUIRE(tool->onKeyword(host, "R"));
    tool->onPoint(host, {0, 0});
    tool->finish(host); // one point is no edge
    CHECK_FALSE(tool->isFinished());
    tool->onPoint(host, {80, 0});
    tool->finish(host);
    CHECK(host.doc.entityCount() == 2);
    CHECK(host.prompts.back().contains("Rysuj dolną krawędź: określ punkt początkowy"));
    tool->onPoint(host, {0, 8});
    tool->onPoint(host, {80, 8});
    tool->finish(host);
    CHECK(host.doc.entityCount() == 4);
}

TEST_CASE("A slope sign gives its look to what is drawn", "[tools][slope][signs]") {
    FakeHost host;
    model::Document library;
    const auto dashed = library.defineLinetype("KRESKI", "", std::vector{2.0, -1.0});
    const auto layer = library.addLayer("OTRK", {0, 128, 0});
    const auto part = [](model::EntityGeometry geometry, model::LinetypeId linetype) {
        model::Entity out;
        out.geometry = std::move(geometry);
        out.layerId = model::LayerId{1};
        out.linetype = linetype;
        return out;
    };
    const auto edge = [&](double y) { return part(geo::Polyline{{{{0, y}, 0.0}, {{24, y}, 0.0}}, false}, dashed); };
    model::BlockTraits traits;
    traits.sign = model::SignKind::Slope;
    const auto id = library.addEntity(model::Insert{
        model::makeBlock("OTRK", {}, {edge(8), edge(0), part(geo::LineSegment{{0, 8}, {0, 0}}, {})}, traits), {}, 1.0, 1.0, {}
    }, layer);
    host.toolSettings.insertSource = InsertSource{
        std::make_shared<const model::Document>(microcad::core::commands::copyOfObjects(library, std::array{id})), 0.5
    };
    auto tool = makeTool(ToolKind::Slope);
    tool->start(host);
    CHECK(tool->acquiresPoints());
    CHECK(host.prompts.back().contains("SKARPA \"OTRK\": Rysuj górną krawędź: określ punkt początkowy"));
    for (const double y : {10.0, 0.0}) {
        tool->onPoint(host, {0, y});
        tool->onPoint(host, {40, y});
        tool->finish(host);
    }
    REQUIRE(host.doc.entityCount() == 3);
    for (const auto& entity : host.doc.entities()) {
        CHECK(host.doc.findLayer(entity.layerId)->name == "OTRK");
    }
    CHECK(host.doc.resolveEntityLinetype(host.doc.entities()[0]).name == "KRESKI");
    CHECK(geo::isClose(host.doc.entities()[1].linetypeScale, 0.5));
    CHECK(strokesOf(host.doc).block->entities.size() == 9);
    CHECK(host.doc.blocks().size() == 1); // not the sign itself
}
