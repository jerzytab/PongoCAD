// Saved states of layers (LAYERSTATE).

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/commands/LayerCommands.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/LayerHistory.hpp>
#include <pongocad/core/model/LayerState.hpp>

#include <algorithm>
#include <memory>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace commands = pongocad::core::commands;
using namespace pongocad::core::model;

namespace {

/// "0", "A" (frozen, red, 0.5 mm) and "B" (off, locked), saved with "0" current; then
/// "A" is current and plain, "B" is on, unlocked and renamed, and there is a new "C".
struct Drawing {
    Document doc;
    LayerId a;
    LayerId b;
    LayerId c;
    LayerState state;

    Drawing() {
        doc.setLayers({doc.layers().front()}, LayerId{1});
        a = doc.addLayer("A", {255, 0, 0});
        b = doc.addLayer("B", {0, 255, 0});
        doc.setActiveLayerId(LayerId{1});
        change(a, [&](Layer& l) {
            l.frozen = true;
            l.lineweight = Lineweight{50};
            l.linetype = doc.findLinetypeByName("HIDDEN")->id;
        });
        change(b, [](Layer& l) { l.visible = false; l.locked = true; l.printed = false; });
        state = captureLayerState(doc, "Druk", "na papier");
        change(a, [](Layer& l) {
            l.frozen = false;
            l.color = {1, 2, 3};
            l.lineweight = Lineweight::standard();
            l.linetype = LinetypeId::continuous();
        });
        change(b, [](Layer& l) { l.visible = true; l.locked = false; l.printed = true; l.name = "Nowa nazwa"; });
        c = doc.addLayer("C", {0, 0, 255});
        doc.setActiveLayerId(a);
    }
    template <typename Edit>
    void change(LayerId id, Edit edit) {
        auto layer = *doc.findLayer(id);
        edit(layer);
        REQUIRE(doc.updateLayer(layer));
    }
    [[nodiscard]] static const Layer& in(const LayerTable& table, LayerId id) {
        return *std::ranges::find(table.layers, id, &Layer::id);
    }
};

} // namespace

TEST_CASE("A layer state brings the settings back", "[core][layers]") {
    Drawing d;
    const auto table = layersOfState(d.doc, d.state);
    CHECK(table.active == LayerId{1});
    REQUIRE(table.layers.size() == 4);
    CHECK(Drawing::in(table, d.a) == d.state.layers[1]);
    const auto& b = Drawing::in(table, d.b);
    CHECK((!b.visible && b.locked && !b.printed && b.name == "Nowa nazwa"));
    CHECK(Drawing::in(table, d.c) == *d.doc.findLayer(d.c)); // it did not exist then
    CHECK_FALSE(Drawing::in(layersOfState(d.doc, d.state, {.othersOff = true}), d.c).visible);
}

TEST_CASE("Only the chosen settings of a layer state come back", "[core][layers]") {
    Drawing d;
    const auto table = layersOfState(
        d.doc, d.state,
        {.visible = false, .frozen = false, .locked = true, .color = true, .linetype = false, .lineweight = false, .printed = false}
    );
    const auto& a = Drawing::in(table, d.a);
    CHECK(a.color == ColorRgb{255, 0, 0});
    CHECK_FALSE(a.frozen);
    CHECK(a.lineweight == Lineweight::standard());
    CHECK(a.linetype == LinetypeId::continuous());
    const auto& b = Drawing::in(table, d.b);
    CHECK((b.visible && b.locked && b.printed));
}

TEST_CASE("The current layer is not frozen by a state", "[core][layers]") {
    Drawing d;
    d.state.active = LayerId{777}; // deleted: "A" stays current
    const auto table = layersOfState(d.doc, d.state);
    CHECK(table.active == d.a);
    CHECK_FALSE(Drawing::in(table, d.a).frozen);
}

TEST_CASE("Layer states are saved with undo and keep their layer numbers", "[core][layers]") {
    Drawing d;
    commands::UndoStack undo;
    undo.executeAndPush(std::make_unique<commands::SetLayerStatesCommand>(std::vector{d.state}), d.doc);
    CHECK(d.doc.layerStates() == std::vector{d.state});
    undo.undo(d.doc);
    CHECK(d.doc.layerStates().empty());
    undo.redo(d.doc);

    d.state.layers.back().id = LayerId{500};
    d.doc.setLayerStates({d.state});
    CHECK(commands::freeLayerId(d.doc) == LayerId{501});
    CHECK(d.doc.addLayer("D", {}).value >= 501);
}
