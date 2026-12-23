#include <microcad/core/model/SeenThrough.hpp>

#include <microcad/core/model/DrawOrder.hpp>

#include <algorithm>
#include <ranges>
#include <variant>

namespace microcad::core::model {

namespace geo = geometry;

EntityGeometry geometryOnSheet(const EntityGeometry& geometry, const SheetView& view) {
    auto out = translateGeometry(scaleGeometry(geometry, {}, view.scale), view.toSheet({}));
    if (auto* annotation = annotationOf(out)) {
        annotation->shown /= view.scale; // in units of the sheet now
    }
    return out;
}

std::vector<const Entity*> viewsAt(const Document& document, const geo::BoundingBox& box, SpaceId space) {
    if (space.isModel()) {
        return {};
    }
    auto views = document.queryEntities(box, space);
    std::erase_if(views, [](const Entity* e) { return !std::holds_alternative<SheetView>(e->geometry); });
    sortForDrawing(views);
    std::ranges::reverse(views);
    return views;
}

bool isLayerSeen(const Document& document, const SheetView& view, LayerId id) {
    const auto* layer = document.findLayer(id);
    return (layer == nullptr || (layer->visible && !layer->frozen)) && !std::ranges::binary_search(view.frozenLayers, id);
}

SeenObjects seenThroughView(const Document& document, const geo::Vec2& at, const geo::BoundingBox& box) {
    SeenObjects out;
    const auto views = viewsAt(document, {at, at}, document.currentSpace());
    if (views.empty()) {
        return out;
    }
    out.view = &std::get<SheetView>(views.front()->geometry);
    const geo::BoundingBox inModel{out.view->toModel(box.min), out.view->toModel(box.max)};
    const auto model = modelAtScale(document, inModel, out.view->scale);
    for (const auto* entity : model.objects) {
        if (std::holds_alternative<geo::Hatch>(entity->geometry) || !isLayerSeen(document, *out.view, entity->layerId)) {
            continue;
        }
        auto& seen = out.objects.emplace_back(*entity);
        seen.geometry = geometryOnSheet(entity->geometry, *out.view);
    }
    return out;
}

} // namespace microcad::core::model
