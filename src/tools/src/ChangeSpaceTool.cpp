// CHSPACE: moves objects between a sheet and the model seen in its viewports.

#include "BuiltinTools.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/SeenThrough.hpp>

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

namespace pongocad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

/// The one to move an object of the sheet into: that under it, or the only one there is.
const model::SheetView* viewFor(const model::Document& document, const model::Entity& entity) {
    const auto at = entity.boundingBox().center();
    if (const auto under = model::viewsAt(document, {at, at}, entity.space); !under.empty()) {
        return &std::get<model::SheetView>(under.front()->geometry);
    }
    const model::SheetView* only = nullptr;
    for (const auto& other : document.entities()) {
        const auto* view = other.space == entity.space ? std::get_if<model::SheetView>(&other.geometry) : nullptr;
        if (view != nullptr && only != nullptr) {
            return nullptr;
        }
        only = view != nullptr ? view : only;
    }
    return only;
}

class ChangeSpaceTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::ChangeSpace; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        if (host.document().currentSpace().isModel()) {
            host.prompt("CHSPACE Open a layout first: objects are moved through its viewports.");
            markFinished();
            return;
        }
        if (host.selection().empty()) {
            host.prompt(kAsk);
            return;
        }
        std::vector<model::Entity> before;
        std::vector<model::Entity> after;
        for (const auto id : host.selection()) {
            const auto* entity = host.document().findEntity(id);
            const auto* view = entity != nullptr && !std::holds_alternative<model::SheetView>(entity->geometry)
                ? viewFor(host.document(), *entity)
                : nullptr;
            if (view != nullptr) {
                before.push_back(*entity);
                after.push_back(inModel(*entity, *view));
            }
        }
        host.clearSelection();
        if (after.empty()) {
            host.prompt("CHSPACE There is no viewport under the selected objects.");
        } else {
            const auto count = after.size();
            move(host, std::move(before), std::move(after));
            host.prompt(msg("CHSPACE Objects moved to the model: {}", count));
        }
        markFinished();
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto& document = host.document();
        const auto id = host.pickEntity(point);
        const auto* own = id ? document.findEntity(*id) : nullptr;
        if (own != nullptr && !std::holds_alternative<model::SheetView>(own->geometry)) {
            if (const auto* view = viewFor(document, *own)) {
                move(host, {*own}, {inModel(*own, *view)});
                host.prompt("CHSPACE The object is now in the model.");
            } else {
                host.prompt("CHSPACE There is no viewport under this object.");
            }
            host.prompt(kAsk);
            return;
        }
        if (const auto seen = host.pickThroughView(point)) {
            const auto* object = document.findEntity(seen->object);
            const auto* view = document.findEntity(seen->view);
            const auto* layer = object != nullptr ? document.findLayer(object->layerId) : nullptr;
            if (layer != nullptr && layer->locked) {
                host.prompt("CHSPACE This object is on a locked layer.");
            } else if (object != nullptr && view != nullptr) {
                auto after = *object;
                after.geometry = model::movedToSheet(object->geometry, std::get<model::SheetView>(view->geometry));
                after.space = document.currentSpace();
                after.links.reset();
                move(host, {*object}, {std::move(after)});
                host.prompt("CHSPACE The object is now on the sheet.");
            }
        }
        host.prompt(kAsk);
    }

private:
    static constexpr const char* kAsk = "CHSPACE Click an object on the sheet or in a viewport to move it [Enter = done]:";

    static model::Entity inModel(const model::Entity& entity, const model::SheetView& view) {
        auto after = entity;
        after.geometry = model::movedToModel(entity.geometry, view);
        after.space = model::SpaceId::model();
        after.links.reset(); // what it followed is in the other space
        return after;
    }

    static void move(ToolHost& host, std::vector<model::Entity> before, std::vector<model::Entity> after) {
        host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(std::move(before), std::move(after), "CHSPACE"));
    }
};

} // namespace

std::unique_ptr<Tool> makeChangeSpaceTool() {
    return std::make_unique<ChangeSpaceTool>();
}

} // namespace pongocad::tools::detail
