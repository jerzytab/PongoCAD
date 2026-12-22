// Commands that move whole layers or objects between them: SCALWARSTWY,
// USUŃWARSTWĘ, KOPIUJNAWARSTWĘ and IZOLUJWRZUTNI.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/commands/LayerCommands.hpp>
#include <microcad/core/model/DrawOrder.hpp>
#include <microcad/core/model/References.hpp>

#include <algorithm>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using core::commands::AddEntitiesCommand;

std::string nameOf(const model::Document& document, model::LayerId id) {
    const auto* layer = document.findLayer(id);
    return layer != nullptr ? layer->name : std::string{};
}

std::string_view trimmed(std::string_view text) {
    const auto first = text.find_first_not_of(' ');
    return first == std::string_view::npos ? std::string_view{} : text.substr(first, text.find_last_not_of(' ') - first + 1);
}

/// Asks for layers: by an object on them, or by name after the option N.
class LayerAskingTool : public Tool {
public:
    [[nodiscard]] bool wantsText() const noexcept override { return naming_; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto picked = host.pickEntityOnAnyLayer(point);
        const auto* entity = picked ? host.document().findEntity(*picked) : nullptr;
        if (entity == nullptr) {
            host.prompt(std::format("{} Nie wskazano obiektu. Kliknij bezpośrednio w obiekt:", name()));
            return;
        }
        onLayer(host, entity->layerId);
    }

    void onText(ToolHost& host, std::string_view line) override {
        naming_ = false;
        const auto wanted = trimmed(line);
        if (wanted.empty()) {
            ask(host);
        } else if (const auto* layer = host.document().findLayerByName(wanted)) {
            onLayer(host, layer->id);
        } else {
            onUnknownName(host, wanted);
        }
    }

protected:
    [[nodiscard]] virtual const char* name() const noexcept = 0;
    virtual void ask(ToolHost& host) = 0;
    virtual void onLayer(ToolHost& host, model::LayerId id) = 0;
    virtual void onUnknownName(ToolHost& host, std::string_view wanted) {
        host.prompt(std::format("{} Nie ma warstwy „{}”.", name(), wanted));
        ask(host);
    }
    bool startNaming(ToolHost& host, std::string_view keyword) {
        if (keyword != "N" && keyword != "NAZWA") {
            return false;
        }
        naming_ = true;
        host.prompt(std::format("{} Wpisz nazwę warstwy:", name()));
        return true;
    }

private:
    bool naming_{false};
};

// --- SCALWARSTWY and USUŃWARSTWĘ ------------------------------------------------

class RemoveLayersTool final : public LayerAskingTool {
public:
    explicit RemoveLayersTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }

    void start(ToolHost& host) override {
        std::vector<model::LayerId> layers;
        for (const auto id : host.selection()) {
            const auto* entity = host.document().findEntity(id);
            if (entity != nullptr && !std::ranges::contains(layers, entity->layerId)) {
                layers.push_back(entity->layerId);
            }
        }
        host.clearSelection();
        for (const auto id : layers) {
            add(host, id);
        }
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (stage_ == Stage::Confirm) {
            ask(host); // a click is no answer
        } else {
            LayerAskingTool::onPoint(host, point);
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (stage_ == Stage::Confirm) {
            if (keyword == "T" || keyword == "TAK") {
                apply(host);
            } else if (keyword == "N" || keyword == "NIE") {
                giveUp(host);
            } else {
                return false;
            }
            return true;
        }
        if (stage_ == Stage::Layers && !layers_.empty() && (keyword == "C" || keyword == "COFAJ")) {
            host.prompt(std::format("{} Pominięto warstwę „{}”.", name(), nameOf(host.document(), layers_.back())));
            layers_.pop_back();
            ask(host);
            return true;
        }
        return startNaming(host, keyword);
    }

    void finish(ToolHost& host) override {
        if (stage_ == Stage::Confirm) { // Enter means "no"
            giveUp(host);
        } else if (stage_ == Stage::Layers && !layers_.empty()) {
            stage_ = isMerge() ? Stage::Target : Stage::Confirm;
            ask(host);
        } else {
            Tool::finish(host);
        }
    }

private:
    enum class Stage { Layers, Target, Confirm };

    [[nodiscard]] bool isMerge() const noexcept { return kind_ == ToolKind::MergeLayers; }
    [[nodiscard]] const char* name() const noexcept override { return isMerge() ? "SCALWARSTWY" : "USUŃWARSTWĘ"; }

    void ask(ToolHost& host) override {
        const auto& document = host.document();
        if (stage_ == Stage::Layers) {
            host.prompt(std::format(
                "{} Wskaż obiekt na warstwie, którą chcesz {} [Nazwa (N){}]:", name(), isMerge() ? "scalić" : "usunąć",
                layers_.empty() ? "" : "/Cofaj (C), Enter = dalej"
            ));
        } else if (stage_ == Stage::Target) {
            host.prompt("SCALWARSTWY Wskaż obiekt na warstwie docelowej [Nazwa (N)]:");
        } else {
            std::string names;
            std::size_t objects = 0;
            for (const auto id : layers_) {
                names += std::format("{}„{}”", names.empty() ? "" : ", ", nameOf(document, id));
                objects += document.entityCountOnLayer(id);
            }
            host.prompt(
                isMerge() ? std::format("SCALWARSTWY Warstwy {} zostaną scalone z „{}” i usunięte (obiektów: {}). "
                                        "Kontynuować? [Tak (T)/Nie (N)] <Nie>:", names, nameOf(document, target_), objects)
                          : std::format("USUŃWARSTWĘ Warstwy {} zostaną usunięte razem z obiektami, także w blokach "
                                        "(obiektów: {}). Kontynuować? [Tak (T)/Nie (N)] <Nie>:", names, objects)
            );
        }
    }

    void onLayer(ToolHost& host, model::LayerId id) override {
        if (stage_ == Stage::Layers) {
            add(host, id);
        } else if (std::ranges::contains(layers_, id)) {
            host.prompt(std::format("SCALWARSTWY Warstwa „{}” ma zostać scalona. Wskaż inną.", nameOf(host.document(), id)));
        } else if (model::isReferenceLayer(host.document(), id)) {
            host.prompt(std::format("SCALWARSTWY Warstwa „{}” należy do podkładu. Wskaż inną.", nameOf(host.document(), id)));
        } else {
            target_ = id;
            stage_ = Stage::Confirm;
        }
        ask(host);
    }

    void add(ToolHost& host, model::LayerId id) {
        const auto layer = nameOf(host.document(), id);
        if (id == model::LayerId{1}) {
            host.prompt(std::format("{} Warstwy „{}” nie można usunąć.", name(), layer));
        } else if (model::isReferenceLayer(host.document(), id)) {
            host.prompt(std::format("{} Warstwa „{}” należy do podkładu. Można ją tylko wyłączyć lub zamrozić.", name(), layer));
        } else if (!isMerge() && id == host.document().activeLayerId()) {
            host.prompt(std::format("USUŃWARSTWĘ Warstwa „{}” jest bieżąca. Najpierw ustaw inną.", layer));
        } else if (std::ranges::contains(layers_, id)) {
            host.prompt(std::format("{} Warstwa „{}” już jest wybrana.", name(), layer));
        } else {
            layers_.push_back(id);
            host.prompt(std::format("{} Wybrano warstwę „{}”.", name(), layer));
        }
    }

    void apply(ToolHost& host) {
        auto change = isMerge() ? core::commands::mergeLayers(host.document(), layers_, target_)
                                : core::commands::deleteLayers(host.document(), layers_);
        if (change) {
            host.execute(std::move(change));
        }
        host.prompt(std::format("{} Usunięto warstw: {}", name(), layers_.size()));
        markFinished();
    }

    void giveUp(ToolHost& host) {
        host.prompt(std::format("{} Nic nie zmieniono.", name()));
        markFinished();
    }

    ToolKind kind_;
    Stage stage_{Stage::Layers};
    std::vector<model::LayerId> layers_{};
    model::LayerId target_{};
};

// --- KOPIUJNAWARSTWĘ --------------------------------------------------------------

class CopyToLayerTool final : public LayerAskingTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::CopyToLayer; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return hasLayer(); }
    [[nodiscard]] bool treatsPairAsRelative() const noexcept override { return !points_.empty(); }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    void start(ToolHost& host) override {
        ids_ = model::inDrawOrder(host.document(), host.selection());
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (!hasLayer()) {
            LayerAskingTool::onPoint(host, point);
        } else if (points_.empty()) {
            points_.push_back(point);
            ask(host);
        } else {
            copy(host, point - points_.front());
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override { return !hasLayer() && startNaming(host, keyword); }

    void finish(ToolHost& host) override {
        if (hasLayer()) {
            copy(host, {}); // in the same place
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        for (const auto id : ids_) {
            if (const auto* entity = document.findEntity(id)) {
                out.shapes.push_back({model::translateGeometry(entity->geometry, target - points_.front()), PreviewStyle::Ghost});
            }
        }
        out.shapes.push_back({geo::LineSegment{points_.front(), target}, PreviewStyle::Guide});
        return out;
    }

private:
    [[nodiscard]] bool hasLayer() const noexcept { return layer_.has_value() || !newName_.empty(); }
    [[nodiscard]] const char* name() const noexcept override { return "KOPIUJNAWARSTWĘ"; }

    void ask(ToolHost& host) override {
        host.prompt(
            !hasLayer()       ? "KOPIUJNAWARSTWĘ Wskaż obiekt na warstwie docelowej [Nazwa (N), także nowej warstwy]:"
            : points_.empty() ? "KOPIUJNAWARSTWĘ Określ punkt bazowy [Enter = kopia w tym samym miejscu]:"
                              : "KOPIUJNAWARSTWĘ Określ drugi punkt [Enter = kopia w tym samym miejscu]:"
        );
    }

    void onLayer(ToolHost& host, model::LayerId id) override {
        layer_ = id;
        ask(host);
    }

    void onUnknownName(ToolHost& host, std::string_view wanted) override {
        if (wanted.find_first_of("<>/\\\":;?*|=`") != std::string_view::npos) {
            host.prompt("KOPIUJNAWARSTWĘ Nazwa nie może zawierać znaków < > / \\ \" : ; ? * | = `");
        } else {
            newName_ = wanted;
            host.prompt(std::format("KOPIUJNAWARSTWĘ Powstanie nowa warstwa „{}”.", wanted));
        }
        ask(host);
    }

    void copy(ToolHost& host, const geo::Vec2& delta) {
        const auto& document = host.document();
        auto change = std::make_unique<core::commands::CompositeCommand>(name());
        auto target = layer_;
        if (!target) {
            auto layers = document.layers();
            layers.push_back({});
            layers.back().id = core::commands::freeLayerId(document);
            layers.back().name = newName_;
            target = layers.back().id;
            change->add(std::make_unique<core::commands::SetLayersCommand>(
                document.layers(), document.activeLayerId(), std::move(layers), document.activeLayerId(), name()
            ));
        }
        std::vector<AddEntitiesCommand::NewEntitySpec> copies;
        for (const auto id : ids_) {
            if (const auto* entity = document.findEntity(id)) {
                copies.push_back(AddEntitiesCommand::NewEntitySpec::like(*entity, model::translateGeometry(entity->geometry, delta)));
                copies.back().layerId = target;
            }
        }
        const auto count = copies.size();
        change->add(std::make_unique<AddEntitiesCommand>(std::move(copies), name()));
        host.execute(std::move(change));
        host.prompt(std::format("KOPIUJNAWARSTWĘ Skopiowano na warstwę „{}” obiektów: {}", nameOf(host.document(), *target), count));
        markFinished();
    }

    std::vector<model::EntityId> ids_{};
    std::optional<model::LayerId> layer_{};
    std::string newName_{};
};

// --- IZOLUJWRZUTNI -----------------------------------------------------------------

class IsolateInViewTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::LayerIsolateInView; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        if (host.document().currentSpace().isModel()) {
            host.prompt("IZOLUJWRZUTNI Polecenie działa na arkuszu: przejdź do zakładki układu.");
            markFinished();
            return;
        }
        host.clearSelection();
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto picked = host.pickThroughView(point);
        const auto* object = picked ? host.document().findEntity(picked->object) : nullptr;
        if (object == nullptr) {
            host.prompt("IZOLUJWRZUTNI Nie wskazano obiektu. Kliknij w obiekt widoczny w rzutni:");
            return;
        }
        const auto layer = object->layerId;
        std::vector<model::Entity> before;
        std::vector<model::Entity> after;
        for (const auto& entity : host.document().entities()) {
            const auto* view = std::get_if<model::SheetView>(&entity.geometry);
            if (view == nullptr || entity.id == picked->view || std::ranges::contains(view->frozenLayers, layer)) {
                continue;
            }
            before.push_back(entity);
            after.push_back(entity);
            auto& frozen = std::get<model::SheetView>(after.back().geometry).frozenLayers;
            frozen.insert(std::ranges::lower_bound(frozen, layer.value, {}, &model::LayerId::value), layer);
        }
        const auto count = after.size();
        if (count > 0) {
            host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(std::move(before), std::move(after), "IZOLUJWRZUTNI"));
        }
        host.prompt(std::format("IZOLUJWRZUTNI Warstwę „{}” zamrożono w innych rzutniach: {}", nameOf(host.document(), layer), count));
        ask(host);
    }

private:
    static void ask(ToolHost& host) {
        host.prompt("IZOLUJWRZUTNI Wskaż w rzutni obiekt, którego warstwa ma być widoczna tylko w niej [Enter = koniec]:");
    }
};

} // namespace

std::unique_ptr<Tool> makeLayerContentTool(ToolKind kind) {
    switch (kind) {
        case ToolKind::CopyToLayer:
            return std::make_unique<CopyToLayerTool>();
        case ToolKind::LayerIsolateInView:
            return std::make_unique<IsolateInViewTool>();
        default:
            return std::make_unique<RemoveLayersTool>(kind);
    }
}

} // namespace microcad::tools::detail
