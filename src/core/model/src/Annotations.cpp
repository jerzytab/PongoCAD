#include <microcad/core/model/Annotations.hpp>

#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Document.hpp>

#include <algorithm>
#include <type_traits>
#include <utility>
#include <variant>

namespace microcad::core::model {

namespace {

template <typename Geometry>
auto* annotationIn(Geometry& geometry) noexcept {
    using Pointer = std::conditional_t<std::is_const_v<Geometry>, const geometry::Annotation*, geometry::Annotation*>;
    return std::visit(
        [](auto& item) -> Pointer {
            if constexpr (requires { item.annotation; }) {
                return &item.annotation;
            } else {
                return nullptr;
            }
        },
        geometry
    );
}

} // namespace

const geometry::Annotation* annotationOf(const EntityGeometry& geometry) noexcept {
    return annotationIn(geometry);
}

geometry::Annotation* annotationOf(EntityGeometry& geometry) noexcept {
    return annotationIn(geometry);
}

bool isAnnotative(const EntityGeometry& geometry) noexcept {
    const auto* annotation = annotationOf(geometry);
    return annotation != nullptr && annotation->isOn();
}

bool hasAnnotativeStyle(const EntityGeometry& geometry) noexcept {
    if (const auto* insert = std::get_if<Insert>(&geometry)) {
        return insert->block && insert->block->traits.annotative;
    }
    return std::visit(
        [](const auto& item) {
            if constexpr (requires { item.annotation; item.style.annotative; }) {
                return item.style.annotative;
            } else {
                return false;
            }
        },
        geometry
    );
}

double currentScale(const Document& document) noexcept {
    return document.currentSpace().isModel() ? document.annotation().scale : 1.0;
}

geometry::Annotation newAnnotation(const Document& document, bool annotative) {
    if (!annotative) {
        return {};
    }
    const double scale = currentScale(document);
    return {{scale}, scale};
}

void showAtScale(EntityGeometry& geometry, double scale) {
    auto* annotation = annotationOf(geometry);
    if (annotation == nullptr || !annotation->isOn() || scale <= 0.0) {
        return;
    }
    const double factor = annotation->shown / scale;
    annotation->shown = scale; // what dimensions and leaders take their sizes from
    if (auto* text = std::get_if<geometry::Text>(&geometry)) {
        text->height *= factor;
        text->columnWidth *= factor;
    } else if (auto* insert = std::get_if<Insert>(&geometry)) {
        insert->scaleX *= factor;
        insert->scaleY *= factor;
    }
}

bool setScales(EntityGeometry& geometry, std::vector<double> scales, double current) {
    auto* annotation = annotationOf(geometry);
    if (annotation == nullptr) {
        return false;
    }
    if (std::holds_alternative<Insert>(geometry) && hasAnnotativeStyle(geometry) == scales.empty()) {
        return false;
    }
    if (!annotation->isOn()) {
        annotation->shown = current;
    }
    annotation->setScales(std::move(scales));
    if (!annotation->isOn()) {
        *annotation = {};
    } else if (annotation->has(current)) {
        showAtScale(geometry, current);
    } else if (!annotation->has(annotation->shown)) {
        showAtScale(geometry, annotation->scales.front());
    }
    return true;
}

std::vector<Entity> changedByAnnotation(const Document& document, const AnnotationSettings& next) {
    const bool another = !geometry::isSameScale(next.scale, document.annotation().scale);
    std::vector<Entity> out;
    for (const auto& entity : document.entities()) {
        const auto* annotation = annotationOf(entity.geometry);
        if (annotation == nullptr || !annotation->isOn() || !entity.space.isModel()) {
            continue;
        }
        const bool adds = another && next.addScales && !annotation->has(next.scale);
        if (adds || (annotation->has(next.scale) && !geometry::isSameScale(annotation->shown, next.scale))) {
            auto& changed = out.emplace_back(entity);
            annotationOf(changed.geometry)->add(next.scale);
            showAtScale(changed.geometry, next.scale);
        }
    }
    return out;
}

ScaledObjects modelAtScale(const Document& document, const geometry::BoundingBox& area, double scale) {
    ScaledObjects out;
    out.objects = document.queryEntities(area, SpaceId::model());
    std::erase_if(out.objects, [](const Entity* e) { return isAnnotative(e->geometry); });
    // Another size may reach into the area from elsewhere, so the index cannot tell.
    for (const auto& entity : document.entities()) {
        const auto* annotation = annotationOf(entity.geometry);
        if (annotation == nullptr || !annotation->has(scale) || !entity.space.isModel()) {
            continue;
        }
        const auto* seen = &entity;
        if (!geometry::isSameScale(annotation->shown, scale)) {
            seen = &out.resized.emplace_back(entity);
            showAtScale(out.resized.back().geometry, scale);
        }
        if (searchBounds(seen->geometry).intersects(area)) {
            out.objects.push_back(seen);
        } else if (seen != &entity) {
            out.resized.pop_back();
        }
    }
    std::ranges::sort(out.objects, {}, [](const Entity* e) { return e->id; });
    return out;
}

} // namespace microcad::core::model
