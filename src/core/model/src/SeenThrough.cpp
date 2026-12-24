#include <microcad/core/model/SeenThrough.hpp>

#include <microcad/core/geometry/Outline.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Annotations.hpp>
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

namespace {

/// Arrows and letters of dimensions and leaders have the size of the style.
/// Only an annotation scale of its own can give one object another.
void keepSize(geo::Annotation& annotation, double styleScale, double factor) {
    if (!annotation.isOn() && !geo::isClose(factor, 1.0)) {
        annotation.scales = {1.0 / (styleScale * factor)};
        annotation.shown = annotation.scales.front();
    }
}

/// What scaling leaves alone, because within one space it should not change.
void resizeWithSpace(EntityGeometry& geometry, double factor, double shownAt) {
    if (auto* annotation = annotationOf(geometry); annotation != nullptr && annotation->isOn()) {
        annotation->scales = {shownAt};
        annotation->shown = shownAt;
    }
    if (auto* dimension = std::get_if<geo::Dimension>(&geometry)) {
        if (dimension->kind != geo::DimensionKind::Angular) {
            dimension->viewFactor /= factor;
        }
        keepSize(dimension->annotation, dimension->style.scale, factor);
    } else if (auto* leader = std::get_if<geo::Leader>(&geometry)) {
        keepSize(leader->annotation, leader->style.scale, factor);
    }
}

} // namespace

EntityGeometry movedToSheet(const EntityGeometry& geometry, const SheetView& view) {
    auto seen = geometry;
    showAtScale(seen, view.scale);
    auto out = translateGeometry(scaleGeometry(seen, {}, view.scale), view.toSheet({}));
    resizeWithSpace(out, view.scale, 1.0);
    return out;
}

EntityGeometry movedToModel(const EntityGeometry& geometry, const SheetView& view) {
    auto out = scaleGeometry(translateGeometry(geometry, -view.toSheet({})), {}, 1.0 / view.scale);
    resizeWithSpace(out, 1.0 / view.scale, view.scale);
    return out;
}

std::vector<const Entity*> viewsAt(const Document& document, const geo::BoundingBox& box, SpaceId space) {
    if (space.isModel()) {
        return {};
    }
    auto views = document.queryEntities(box, space);
    std::erase_if(views, [&](const Entity* e) {
        const auto* view = std::get_if<SheetView>(&e->geometry);
        return view == nullptr || (view->isClipped() && !geo::outlineTouchesBox(view->corners(), box));
    });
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
