// SCALWARSTWY, USUŃWARSTWĘ and KOPIUJNAWARSTWĘ.

#include "fake_host.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/commands/LayerCommands.hpp>

using namespace microcad::test;

namespace {

/// Layers "0" (current), "A" and "B" with a circle on each, 100 apart, and at
/// 300 a block on "0" with a circle on "A" and one on "0", also inside another block.
struct Plan {
    FakeHost host;
    model::LayerId zero{1};
    model::LayerId a;
    model::LayerId b;
    std::vector<model::EntityId> circles;

    Plan() {
        auto& doc = host.doc;
        doc.setLayers({doc.layers().front()}, zero);
        a = doc.addLayer("A", model::ColorRgb{255, 0, 0});
        b = doc.addLayer("B", model::ColorRgb{0, 255, 0});
        doc.setActiveLayerId(zero);
        double x = 0.0;
        for (const auto layer : {zero, a, b}) {
            circles.push_back(doc.addEntity(geo::Circle{{x, 0}, 0.5}, layer));
            x += 100.0;
        }
        std::vector<model::Entity> parts(2);
        parts[0].geometry = geo::Circle{{0, 0}, 0.5};
        parts[0].layerId = a;
        parts[1].geometry = geo::Circle{{1, 0}, 0.5};
        parts[1].layerId = zero;
        REQUIRE(doc.defineBlock(model::makeBlock("W", {}, parts)));
        std::vector<model::Entity> outer(1);
        outer[0].geometry = model::Insert{doc.findBlock("W"), {0, 0}, 1.0, 1.0, {}};
        outer[0].layerId = zero;
        REQUIRE(doc.defineBlock(model::makeBlock("Z", {}, outer)));
        doc.addEntity(model::Insert{doc.findBlock("W"), {300, 0}, 1.0, 1.0, {}}, zero);
        doc.addEntity(model::Insert{doc.findBlock("Z"), {400, 0}, 1.0, 1.0, {}}, zero);
    }
    /// Layers, then how many objects they have, as "0:5 A:2 B:1".
    [[nodiscard]] std::string counts() const {
        std::string out;
        for (const auto& layer : host.doc.layers()) {
            out += (out.empty() ? "" : " ") + layer.name + ":" + std::to_string(host.doc.entityCountOnLayer(layer.id));
        }
        return out;
    }
    /// Objects drawn by the inserts, those in nested blocks too.
    [[nodiscard]] std::size_t drawn() const {
        std::size_t n = 0;
        for (const auto& entity : host.doc.entities()) {
            if (const auto* insert = std::get_if<model::Insert>(&entity.geometry)) {
                n += insert->block->partCount;
            }
        }
        return n;
    }
    void undo() { host.undo.undo(host.doc); }
};

} // namespace

TEST_CASE("Layers are merged with everything on them", "[tools][layers]") {
    Plan p;
    const auto before = p.counts();
    REQUIRE(before == "0:5 A:2 B:1");
    const auto tool = started(ToolKind::MergeLayers, p.host);
    tool->onPoint(p.host, {0, 0});
    CHECK(p.host.prompts[p.host.prompts.size() - 2].contains("nie można usunąć")); // layer 0
    tool->onPoint(p.host, {200, 0});
    REQUIRE(tool->onKeyword(p.host, "U"));
    tool->onPoint(p.host, {100, 0});
    tool->finish(p.host);
    tool->onPoint(p.host, {100, 0}); // into itself
    CHECK_FALSE(tool->onKeyword(p.host, "Y"));
    REQUIRE(tool->onKeyword(p.host, "N"));
    REQUIRE(tool->wantsText());
    tool->onText(p.host, " B ");
    CHECK(p.host.prompts.back().contains("obiektów: 2"));

    SECTION("yes") {
        REQUIRE(tool->onKeyword(p.host, "Y"));
        CHECK(tool->isFinished());
        CHECK(p.counts() == "0:5 B:3");
        CHECK(p.drawn() == 4);
        const auto& insert = geometryOf<model::Insert>(p.host.doc.entities()[3]);
        CHECK(insert.block->entities[0].layerId == p.b); // the insert has the new definition
        p.undo();
        CHECK(p.counts() == before);
        CHECK(geometryOf<model::Insert>(p.host.doc.entities()[3]).block->entities[0].layerId == p.a);
    }
    SECTION("Enter means no") {
        tool->finish(p.host);
        CHECK(tool->isFinished());
        CHECK(p.counts() == before);
        CHECK_FALSE(p.host.undo.canUndo());
    }
}

TEST_CASE("Merging the current layer makes the other one current", "[core][layers]") {
    Plan p;
    p.host.doc.setActiveLayerId(p.a);
    const auto change = microcad::core::commands::mergeLayers(p.host.doc, {p.a, p.zero}, p.b);
    REQUIRE(change);
    change->execute(p.host.doc);
    CHECK(p.host.doc.activeLayerId() == p.b);
    CHECK(p.counts() == "0:5 B:3");
    change->undo(p.host.doc);
    CHECK(p.host.doc.activeLayerId() == p.a);
    CHECK(microcad::core::commands::mergeLayers(p.host.doc, {p.a}, p.a) == nullptr);
}

TEST_CASE("Layers are deleted with everything on them", "[tools][layers]") {
    Plan p;
    p.host.doc.setActiveLayerId(p.b);
    p.host.selected = {p.circles[1], p.circles[2]};
    const auto tool = started(ToolKind::DeleteLayers, p.host);
    CHECK(p.host.prompts[1].contains("jest bieżąca"));
    tool->finish(p.host);
    CHECK(p.host.prompts.back().contains("Warstwy „A” zostaną usunięte"));
    REQUIRE(tool->onKeyword(p.host, "Y"));
    CHECK(p.counts() == "0:5 B:1");
    CHECK(p.drawn() == 2);
    CHECK(p.host.doc.findEntity(p.circles[1]) == nullptr);
    p.undo();
    CHECK(p.counts() == "0:5 A:2 B:1");
    CHECK(p.drawn() == 4);
}

TEST_CASE("Objects are copied to a layer", "[tools][layers]") {
    Plan p;
    p.host.selected = {p.circles[1]};
    const auto tool = started(ToolKind::CopyToLayer, p.host);
    CHECK_FALSE(tool->acquiresPoints());
    SECTION("pointed at, elsewhere") {
        tool->onPoint(p.host, {200, 0});
        CHECK(tool->acquiresPoints());
        tool->onPoint(p.host, {0, 0});
        CHECK(tool->preview(p.host.doc, {}, {0, 50}).shapes.size() == 2);
        tool->onPoint(p.host, {0, 50});
        CHECK(tool->isFinished());
        const auto& copy = p.host.doc.entities().back();
        CHECK(copy.layerId == p.b);
        CHECK(geometryOf<geo::Circle>(copy).center.y == 50.0);
    }
    SECTION("a new one, in the same place") {
        REQUIRE(tool->onKeyword(p.host, "N"));
        tool->onText(p.host, "a/b");
        CHECK_FALSE(tool->acquiresPoints());
        REQUIRE(tool->onKeyword(p.host, "N"));
        tool->onText(p.host, "Kopie");
        tool->finish(p.host);
        CHECK(p.counts() == "0:5 A:2 B:1 Kopie:1");
        p.undo();
        CHECK(p.counts() == "0:5 A:2 B:1");
    }
}
