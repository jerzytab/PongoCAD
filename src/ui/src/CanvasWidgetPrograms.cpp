// The canvas for programs that work with commands as the user does (AutoLISP).

#include <pongocad/ui/CanvasWidget.hpp>

#include <algorithm>
#include <iterator>
#include <utility>

namespace pongocad::ui {

namespace geo = core::geometry;
namespace model = core::model;

void CanvasWidget::askAside(std::unique_ptr<tools::Tool> question) {
    auto waiting = tool_ != nullptr
        ? std::optional{Waiting{std::move(tool_), awaitingToolSelection_, toolSettings_.choices}} : std::nullopt;
    startTool(std::move(question)); // gives up any other
    waiting_ = std::move(waiting);
}

void CanvasWidget::givePoint(const geo::Vec2& point) {
    if (!isSelectingForTool()) {
        withActiveTool([&](tools::Tool& tool, tools::ToolHost& host) { tool.onPoint(host, point); });
    }
}

void CanvasWidget::givePicked(model::EntityId id, std::optional<geo::Vec2> at) {
    const auto* entity = document_ != nullptr ? document_->findEntity(id) : nullptr;
    if (entity == nullptr) {
        return;
    }
    const auto place = at ? *at : entity->closestPoint(entity->boundingBox().center());
    givenObject_ = id;
    givePoint(place);
    givenObject_.reset();
}

std::optional<model::EntityId> CanvasWidget::objectAt(const geo::Vec2& point) const {
    return hitTestEntityAtScreen(worldToScreen(point));
}

std::vector<model::EntityId> CanvasWidget::objectsIn(const geo::BoundingBox& window, bool crossing) const {
    std::vector<model::EntityId> out;
    for (const auto* entity : document_->queryEntities(window)) {
        if (canBeSelected(*entity)
            && (crossing ? model::doesGeometryCrossOrInsideBox(entity->geometry, window) : model::isGeometryInsideWindow(entity->geometry, window))) {
            out.push_back(entity->id);
        }
    }
    return out;
}

void CanvasWidget::selectAlso(std::span<const model::EntityId> ids) {
    std::vector<model::EntityId> all{selection_.ids().begin(), selection_.ids().end()};
    std::ranges::copy_if(ids, std::back_inserter(all), [&](auto id) {
        const auto* entity = document_->findEntity(id);
        return entity != nullptr && canBeSelected(*entity) && !std::ranges::contains(all, id);
    });
    setSelection(all);
}

} // namespace pongocad::ui
