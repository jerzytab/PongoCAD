#pragma once

#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/model/Document.hpp>

#include <utility>
#include <vector>

namespace pongocad::core::commands::detail {

/// The polyline beside `path`: to the left when `distance` is positive.
[[nodiscard]] std::vector<geometry::Polyline> beside(const geometry::Polyline& path, double distance);

/// The objects a sign turns into, in a drawing of their own for PasteCommand.
/// What the block has on layer "0" goes to the layer of the insert, or the
/// current one of the target when the insert is on "0" too.
class SignObjects {
public:
    SignObjects(const model::Document& sign, double scale, const model::Document& target)
        : objects{sign}, insert_{sign.entities().front()}, activeColor_{target.activeColor()},
          linetypeScale_{scale / target.lineSettings().linetypeScale} {
        objects.clearEntities();
        objects.setCurrentSpace(model::SpaceId::model());
        layer_ = insert_.layerId;
        onCurrent_ = layer_ == model::LayerId{1};
        if (onCurrent_) {
            const auto* active = target.findLayer(target.activeLayerId());
            const auto* same = objects.findLayerByName(active->name); // PasteCommand matches layers by name
            layer_ = same != nullptr ? same->id : objects.addLayer(active->name, active->color);
        }
    }

    model::EntityId add(const model::Entity& part, model::EntityGeometry geometry) {
        const bool plain = part.layerId == model::LayerId{1};
        auto color = part.color.byBlock ? insert_.color : part.color;
        if (plain && onCurrent_ && color.byLayer) {
            color = activeColor_;
        }
        return objects.addEntity(
            std::move(geometry), plain ? layer_ : part.layerId, color, part.linetype, part.lineweight, part.linetypeScale * linetypeScale_
        );
    }

    model::Document objects;

private:
    model::Entity insert_;
    model::ColorRgb activeColor_;
    double linetypeScale_;
    model::LayerId layer_{};
    bool onCurrent_{false};
};

} // namespace pongocad::core::commands::detail
