// WARSTWABIEŻ, WYŁĄCZWARSTWĘ, ZAMROŹWARSTWĘ, ZABLOKUJWARSTWĘ, IZOLUJWARSTWĘ and
// the rest, and the history of layers behind WARSTWAPOPRZ.

#include "fake_host.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/LayerHistory.hpp>

using namespace microcad::test;

namespace {

/// Layers "0" (current), "A" and "B" with a circle on each, 100 apart.
struct Plan {
    FakeHost host;
    model::LayerId zero;
    model::LayerId a;
    model::LayerId b;
    std::vector<model::EntityId> circles;

    Plan() {
        zero = host.doc.layers().front().id;
        host.doc.setLayers({host.doc.layers().front()}, zero);
        a = host.doc.addLayer("A", model::ColorRgb{255, 0, 0});
        b = host.doc.addLayer("B", model::ColorRgb{0, 255, 0});
        host.doc.setActiveLayerId(zero);
        double x = 0.0;
        for (const auto layer : {zero, a, b}) {
            circles.push_back(host.doc.addEntity(geo::Circle{{x, 0}, 0.5}, layer));
            x += 100.0;
        }
    }

    [[nodiscard]] const model::Layer& layer(model::LayerId id) const { return *host.doc.findLayer(id); }
    /// Which layers are visible, as "0AB".
    [[nodiscard]] std::string shown() const {
        std::string out;
        for (const auto& l : host.doc.layers()) {
            out += l.visible ? l.name : "";
        }
        return out;
    }
};

} // namespace

TEST_CASE("Layers are turned off and frozen by pointing at objects", "[tools][layers]") {
    Plan p;
    SECTION("off, one after another") {
        const auto tool = started(ToolKind::LayerOff, p.host);
        tool->onPoint(p.host, {500, 0});
        CHECK(p.host.prompts.back().contains("Nie wskazano"));
        tool->onPoint(p.host, {100, 0});
        tool->onPoint(p.host, {200, 0});
        CHECK(p.shown() == "0");
        REQUIRE(tool->onKeyword(p.host, "C"));
        CHECK(p.shown() == "0B");
        // The current layer only when the user insists.
        tool->onPoint(p.host, {0, 0});
        CHECK(p.host.prompts.back().contains("jest bieżąca"));
        tool->finish(p.host);
        CHECK_FALSE(tool->isFinished());
        CHECK(p.shown() == "0B");
        tool->onPoint(p.host, {0, 0});
        REQUIRE(tool->onKeyword(p.host, "T"));
        CHECK(p.shown() == "B");
        tool->finish(p.host);
        CHECK(tool->isFinished());
        CHECK(started(ToolKind::LayersOn, p.host)->isFinished());
        CHECK(p.shown() == "0AB");
        p.host.undo.undo(p.host.doc);
        CHECK(p.shown() == "B");
    }
    SECTION("frozen, but not the current one") {
        p.host.selected = {p.circles[0], p.circles[1]};
        const auto tool = started(ToolKind::LayerFreeze, p.host);
        CHECK(p.host.selected.empty());
        CHECK(p.layer(p.a).frozen);
        CHECK_FALSE(p.layer(p.zero).frozen);
        CHECK(tool->isFinished()); // the objects were selected beforehand
        started(ToolKind::LayersThaw, p.host);
        CHECK_FALSE(p.layer(p.a).frozen);
    }
    SECTION("the current one, selected beforehand, needs an answer") {
        p.host.selected = {p.circles[0], p.circles[1]};
        const auto tool = started(ToolKind::LayerOff, p.host);
        CHECK(p.shown() == "0B");
        CHECK_FALSE(tool->isFinished());
        tool->finish(p.host);
        CHECK(tool->isFinished());
        CHECK(p.shown() == "0B");
    }
    SECTION("locked and unlocked") {
        const auto lock = started(ToolKind::LayerLock, p.host);
        lock->onPoint(p.host, {100, 0});
        CHECK(lock->isFinished());
        CHECK(p.layer(p.a).locked);
        const auto unlock = started(ToolKind::LayerUnlock, p.host);
        unlock->onPoint(p.host, {200, 0});
        CHECK(p.host.prompts.back().contains("już jest odblokowana"));
        started(ToolKind::LayerUnlock, p.host)->onPoint(p.host, {100, 0});
        CHECK_FALSE(p.layer(p.a).locked);
    }
}

TEST_CASE("The current layer is that of an object, and objects change layers", "[tools][layers]") {
    Plan p;
    started(ToolKind::LayerMakeCurrent, p.host)->onPoint(p.host, {100, 0});
    CHECK(p.host.doc.activeLayerId() == p.a);
    p.host.selected = {p.circles[2]};
    CHECK(started(ToolKind::LayerMakeCurrent, p.host)->isFinished());
    CHECK(p.host.doc.activeLayerId() == p.b);

    p.host.selected = p.circles;
    started(ToolKind::ToCurrentLayer, p.host);
    CHECK(p.host.prompts.back().ends_with("obiektów: 2"));
    CHECK(p.host.doc.findEntity(p.circles[0])->layerId == p.b);
    p.host.undo.undo(p.host.doc);

    p.host.selected = {p.circles[2]};
    const auto match = started(ToolKind::MatchLayer, p.host);
    match->onPoint(p.host, {100, 0});
    CHECK(match->isFinished());
    CHECK(p.host.doc.findEntity(p.circles[2])->layerId == p.a);
}

TEST_CASE("Layers are isolated and brought back", "[tools][layers]") {
    Plan p;
    auto hidden = p.layer(p.b);
    SECTION("the current layer follows, those hidden before stay hidden") {
        hidden.visible = false;
        p.host.doc.updateLayer(hidden);
        p.host.selected = {p.circles[1]};
        started(ToolKind::LayerIsolate, p.host);
        CHECK(p.shown() == "A");
        CHECK(p.host.doc.activeLayerId() == p.a);
        started(ToolKind::LayerUnisolate, p.host);
        CHECK(p.shown() == "0A");
        CHECK(p.host.doc.activeLayerId() == p.zero);
        started(ToolKind::LayerUnisolate, p.host);
        CHECK(p.host.prompts.back().contains("Nie ma czego"));
    }
    SECTION("twice, and all at once back") {
        p.host.selected = {p.circles[1], p.circles[2]};
        started(ToolKind::LayerIsolate, p.host);
        CHECK(p.shown() == "AB");
        p.host.selected = {p.circles[2]};
        started(ToolKind::LayerIsolate, p.host);
        CHECK(p.shown() == "B");
        started(ToolKind::LayerUnisolate, p.host);
        CHECK(p.shown() == "0AB");
        CHECK(p.host.doc.activeLayerId() == p.zero);
    }
    SECTION("nothing left to bring back after undo") {
        p.host.selected = {p.circles[1]};
        started(ToolKind::LayerIsolate, p.host);
        p.host.undo.undo(p.host.doc);
        CHECK(p.shown() == "0AB");
        started(ToolKind::LayerUnisolate, p.host);
        CHECK(p.host.prompts.back().contains("Nie ma czego"));
    }
}

TEST_CASE("The history of layers goes back without touching the drawing", "[core][layers]") {
    Plan p;
    auto& doc = p.host.doc;
    model::LayerHistory history;
    history.note(doc);
    CHECK_FALSE(history.takePrevious(doc));
    const auto change = [&](model::LayerId id, auto edit) {
        auto layer = *doc.findLayer(id);
        edit(layer);
        doc.updateLayer(layer);
        history.note(doc);
    };
    const auto back = [&] {
        auto table = history.takePrevious(doc);
        REQUIRE(table);
        doc.setLayers(table->layers, table->active);
        history.note(doc);
    };
    change(p.a, [](auto& l) { l.visible = false; });
    change(p.b, [](auto& l) { l.locked = true; });
    doc.setActiveLayerId(p.b);
    history.note(doc);
    change(p.b, [](auto& l) { l.name = "Nowa"; });
    const auto added = doc.addLayer("C", {});
    history.note(doc);

    // The name and the new layer stay; the current layer is what goes back.
    back();
    CHECK(doc.activeLayerId() == p.zero);
    CHECK(p.layer(p.b).name == "Nowa");
    CHECK(p.layer(p.b).locked);
    CHECK(doc.findLayer(added) != nullptr);
    back();
    CHECK_FALSE(p.layer(p.b).locked);
    back();
    CHECK(p.layer(p.a).visible);
    CHECK_FALSE(history.takePrevious(doc));

    // Undo is not one more change.
    change(p.a, [](auto& l) { l.frozen = true; });
    change(p.a, [](auto& l) { l.frozen = false; });
    CHECK_FALSE(history.takePrevious(doc));
}
