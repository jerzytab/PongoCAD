// Quick work on layers: the user points at an object and its layer is turned
// off, frozen, locked, unlocked, isolated or made current.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/References.hpp>

#include <algorithm>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

/// Changes the table of layers in one step that can be undone.
void setLayers(ToolHost& host, std::vector<model::Layer> layers, model::LayerId active, const char* description) {
    const auto& document = host.document();
    host.execute(std::make_unique<core::commands::SetLayersCommand>(
        document.layers(), document.activeLayerId(), std::move(layers), active, description
    ));
}

/// The layers of the objects, each once.
std::vector<model::LayerId> layersOf(const model::Document& document, std::span<const model::EntityId> ids) {
    std::vector<model::LayerId> out;
    for (const auto id : ids) {
        const auto* entity = document.findEntity(id);
        if (entity != nullptr && !std::ranges::contains(out, entity->layerId)) {
            out.push_back(entity->layerId);
        }
    }
    return out;
}

/// Moves the objects to the layer and tells how many were elsewhere.
std::size_t moveToLayer(
    ToolHost& host, const std::vector<model::EntityId>& ids, model::LayerId layer, const char* description
) {
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto id : ids) {
        const auto* entity = host.document().findEntity(id);
        if (entity != nullptr && entity->layerId != layer) {
            before.push_back(*entity);
            after.push_back(*entity);
            after.back().layerId = layer;
        }
    }
    const auto count = after.size();
    if (count > 0) {
        host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(std::move(before), std::move(after), description));
    }
    return count;
}

std::string nameOf(const model::Document& document, model::LayerId id) {
    const auto* layer = document.findLayer(id);
    return layer != nullptr ? layer->name : std::string{};
}

// --- one layer after another, by pointing at objects -------------------------

class PickLayerTool final : public Tool {
public:
    explicit PickLayerTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        auto layers = layersOf(host.document(), host.selection());
        if (layers.empty()) {
            ask(host);
            return;
        }
        host.clearSelection();
        if (kind_ == ToolKind::LayerMakeCurrent) {
            apply(host, layers.front());
            return;
        }
        // The current one last: it may need an answer.
        std::ranges::stable_partition(layers, [&](auto id) { return id != host.document().activeLayerId(); });
        for (const auto id : layers) {
            apply(host, id);
        }
        single_ = true;
        if (!asked_) {
            markFinished();
        }
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        asked_.reset();
        const auto picked = host.pickEntityOnAnyLayer(point);
        const auto* entity = picked ? host.document().findEntity(*picked) : nullptr;
        if (entity == nullptr) {
            host.prompt(std::format("{} Nie wskazano obiektu. Kliknij bezpośrednio w obiekt:", name()));
            return;
        }
        apply(host, entity->layerId);
        if (!isFinished() && !asked_) {
            ask(host);
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (asked_) {
            const auto layer = *asked_;
            if (keyword == "T" || keyword == "TAK") {
                asked_.reset();
                change(host, layer);
            } else if (keyword == "N" || keyword == "NIE") {
                asked_.reset();
            } else {
                return false;
            }
            next(host);
            return true;
        }
        if ((keyword == "C" || keyword == "COFAJ") && !changed_.empty()) {
            const auto layer = changed_.back();
            changed_.pop_back();
            set(host, layer, false);
            host.prompt(std::format("{} Cofnięto dla warstwy „{}”.", name(), nameOf(host.document(), layer)));
            ask(host);
            return true;
        }
        return false;
    }

    void finish(ToolHost& host) override {
        if (asked_) { // Enter means "no"
            asked_.reset();
            next(host);
            return;
        }
        Tool::finish(host);
    }

private:
    [[nodiscard]] const char* name() const noexcept {
        switch (kind_) {
            case ToolKind::LayerOff: return "WYŁĄCZWARSTWĘ";
            case ToolKind::LayerFreeze: return "ZAMROŹWARSTWĘ";
            case ToolKind::LayerLock: return "ZABLOKUJWARSTWĘ";
            case ToolKind::LayerUnlock: return "ODBLOKUJWARSTWĘ";
            default: return "WARSTWABIEŻ";
        }
    }

    void next(ToolHost& host) {
        if (single_) {
            markFinished();
        } else {
            ask(host);
        }
    }

    void ask(ToolHost& host) const {
        const bool many = kind_ == ToolKind::LayerOff || kind_ == ToolKind::LayerFreeze;
        const char* what = kind_ == ToolKind::LayerOff ? "wyłączyć"
            : kind_ == ToolKind::LayerFreeze           ? "zamrozić"
            : kind_ == ToolKind::LayerLock             ? "zablokować"
            : kind_ == ToolKind::LayerUnlock           ? "odblokować"
                                                       : "ustawić jako bieżącą";
        host.prompt(std::format(
            "{} Wskaż obiekt, którego warstwę chcesz {}{}:", name(), what,
            !many ? "" : changed_.empty() ? " [Enter = koniec]" : " lub [Cofaj (C), Enter = koniec]"
        ));
    }

    void apply(ToolHost& host, model::LayerId id) {
        const auto& document = host.document();
        const bool current = id == document.activeLayerId();
        const auto layer = nameOf(document, id);
        if (kind_ == ToolKind::LayerMakeCurrent) {
            if (model::isReferenceLayer(document, id)) {
                host.prompt(std::format("WARSTWABIEŻ Warstwa „{}” należy do podkładu, więc nie może być bieżąca.", layer));
            } else if (current) {
                host.prompt(std::format("WARSTWABIEŻ Warstwa „{}” już jest bieżąca.", layer));
            } else {
                host.execute(std::make_unique<core::commands::SetActiveLayerCommand>(id));
                host.prompt(std::format("WARSTWABIEŻ Bieżącą warstwą jest teraz „{}”.", layer));
            }
            markFinished();
        } else if (kind_ == ToolKind::LayerFreeze && current) {
            host.prompt(std::format("ZAMROŹWARSTWĘ Nie można zamrozić bieżącej warstwy „{}”.", layer));
        } else if (kind_ == ToolKind::LayerOff && current) {
            asked_ = id;
            host.prompt(std::format(
                "WYŁĄCZWARSTWĘ Warstwa „{}” jest bieżąca. Czy ją wyłączyć? [Tak (T)/Nie (N)] <Nie>:", layer
            ));
        } else {
            change(host, id);
        }
    }

    void change(ToolHost& host, model::LayerId id) {
        const auto layer = nameOf(host.document(), id);
        const char* done = kind_ == ToolKind::LayerOff ? "wyłączona"
            : kind_ == ToolKind::LayerFreeze           ? "zamrożona"
            : kind_ == ToolKind::LayerLock             ? "zablokowana"
                                                       : "odblokowana";
        if (set(host, id, true)) {
            changed_.push_back(id);
            host.prompt(std::format("{} Warstwa „{}” została {}.", name(), layer, done));
        } else {
            host.prompt(std::format("{} Warstwa „{}” już jest {}.", name(), layer, done));
        }
        if (kind_ == ToolKind::LayerLock || kind_ == ToolKind::LayerUnlock) {
            markFinished();
        }
    }

    /// `on`: does what the command is for; otherwise takes it back.
    bool set(ToolHost& host, model::LayerId id, bool on) {
        auto layers = host.document().layers();
        const auto layer = std::ranges::find(layers, id, &model::Layer::id);
        if (layer == layers.end()) {
            return false;
        }
        bool& state = kind_ == ToolKind::LayerOff ? layer->visible
            : kind_ == ToolKind::LayerFreeze      ? layer->frozen
                                                  : layer->locked;
        const bool wanted = (kind_ == ToolKind::LayerFreeze || kind_ == ToolKind::LayerLock) == on;
        if (std::exchange(state, wanted) == wanted) {
            return false;
        }
        setLayers(host, std::move(layers), host.document().activeLayerId(), name());
        return true;
    }

    ToolKind kind_;
    std::optional<model::LayerId> asked_{};  ///< turn off the current layer?
    bool single_{false};                    ///< the objects were selected beforehand
    std::vector<model::LayerId> changed_{}; ///< in this command
};

// --- all layers at once ------------------------------------------------------

class AllLayersTool final : public Tool {
public:
    explicit AllLayersTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }

    void start(ToolHost& host) override {
        markFinished();
        const bool turnOn = kind_ == ToolKind::LayersOn;
        const char* name = turnOn ? "WŁĄCZWSZYSTKIE" : "ROZMROŹWSZYSTKIE";
        auto layers = host.document().layers();
        std::size_t count = 0;
        for (auto& layer : layers) {
            bool& state = turnOn ? layer.visible : layer.frozen;
            count += std::exchange(state, turnOn) != turnOn ? 1U : 0U;
        }
        if (count > 0) {
            setLayers(host, std::move(layers), host.document().activeLayerId(), name);
        }
        host.prompt(std::format("{} {} warstw: {}", name, turnOn ? "Włączono" : "Rozmrożono", count));
    }

    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}

private:
    ToolKind kind_;
};

// --- isolating ---------------------------------------------------------------

class IsolateTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::LayerIsolate; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }

    void start(ToolHost& host) override {
        markFinished();
        const auto& document = host.document();
        const auto kept = layersOf(document, host.selection());
        if (kept.empty()) {
            return;
        }
        auto layers = document.layers();
        std::vector<model::LayerId> hidden;
        for (auto& layer : layers) {
            if (!std::ranges::contains(kept, layer.id) && std::exchange(layer.visible, false)) {
                hidden.push_back(layer.id);
            }
        }
        const auto before = document.activeLayerId();
        // What is drawn next should be seen.
        const auto active = std::ranges::contains(kept, before) ? before : kept.back();
        host.clearSelection();
        if (hidden.empty() && active == before) {
            host.prompt("IZOLUJWARSTWĘ Inne warstwy już są wyłączone.");
            return;
        }
        // Isolating twice is taken back at once, so the first state is kept.
        auto& isolation = host.settings().layerIsolation;
        std::erase_if(isolation.hidden, [&](auto id) {
            const auto* layer = document.findLayer(id);
            return layer == nullptr || layer->visible;
        });
        if (isolation.hidden.empty()) {
            isolation.activeBefore = before;
        }
        isolation.hidden.insert(isolation.hidden.end(), hidden.begin(), hidden.end());
        isolation.active = active;
        std::string names;
        for (const auto id : kept) {
            names += std::format("{}„{}”", names.empty() ? "" : ", ", nameOf(document, id));
        }
        setLayers(host, std::move(layers), active, "IZOLUJWARSTWĘ");
        host.prompt(std::format("IZOLUJWARSTWĘ Widoczne pozostały: {}. ODIZOLUJWARSTWĘ przywraca resztę.", names));
    }

    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}
};

class UnisolateTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::LayerUnisolate; }

    void start(ToolHost& host) override {
        markFinished();
        const auto isolation = std::exchange(host.settings().layerIsolation, {});
        const auto& document = host.document();
        auto layers = document.layers();
        std::size_t count = 0;
        for (auto& layer : layers) {
            if (std::ranges::contains(isolation.hidden, layer.id)) {
                count += std::exchange(layer.visible, true) ? 0U : 1U;
            }
        }
        if (count == 0) {
            host.prompt("ODIZOLUJWARSTWĘ Nie ma czego przywracać.");
            return;
        }
        // Unless the user has chosen another one since.
        auto active = document.activeLayerId();
        if (active == isolation.active && document.findLayer(isolation.activeBefore) != nullptr) {
            active = isolation.activeBefore;
        }
        setLayers(host, std::move(layers), active, "ODIZOLUJWARSTWĘ");
        host.prompt(std::format("ODIZOLUJWARSTWĘ Przywrócono warstw: {}", count));
    }

    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}
};

// --- objects to another layer --------------------------------------------------

class ToCurrentLayerTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::ToCurrentLayer; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }

    void start(ToolHost& host) override {
        markFinished();
        const auto layer = host.document().activeLayerId();
        const auto count = moveToLayer(host, {host.selection().begin(), host.selection().end()}, layer, "ZMIEŃNAWARSTWĘBIEŻ");
        host.prompt(std::format(
            "ZMIEŃNAWARSTWĘBIEŻ Przeniesiono na warstwę „{}” obiektów: {}", nameOf(host.document(), layer), count
        ));
    }

    void onPoint(ToolHost& /*host*/, const geo::Vec2& /*point*/) override {}
};

class MatchLayerTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::MatchLayer; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        ids_.assign(host.selection().begin(), host.selection().end());
        host.prompt("DOPASUJWARSTWĘ Wskaż obiekt na warstwie docelowej:");
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto picked = host.pickEntityOnAnyLayer(point);
        const auto* entity = picked ? host.document().findEntity(*picked) : nullptr;
        if (entity == nullptr) {
            host.prompt("DOPASUJWARSTWĘ Nie wskazano obiektu. Kliknij bezpośrednio w obiekt:");
            return;
        }
        const auto layer = entity->layerId;
        const auto count = moveToLayer(host, ids_, layer, "DOPASUJWARSTWĘ");
        host.prompt(std::format(
            "DOPASUJWARSTWĘ Przeniesiono na warstwę „{}” obiektów: {}", nameOf(host.document(), layer), count
        ));
        markFinished();
    }

private:
    std::vector<model::EntityId> ids_{};
};

} // namespace

std::unique_ptr<Tool> makeLayerTool(ToolKind kind) {
    switch (kind) {
        case ToolKind::LayersOn:
        case ToolKind::LayersThaw:
            return std::make_unique<AllLayersTool>(kind);
        case ToolKind::LayerIsolate:
            return std::make_unique<IsolateTool>();
        case ToolKind::LayerUnisolate:
            return std::make_unique<UnisolateTool>();
        case ToolKind::ToCurrentLayer:
            return std::make_unique<ToCurrentLayerTool>();
        case ToolKind::MatchLayer:
            return std::make_unique<MatchLayerTool>();
        default:
            return std::make_unique<PickLayerTool>(kind);
    }
}

} // namespace microcad::tools::detail
