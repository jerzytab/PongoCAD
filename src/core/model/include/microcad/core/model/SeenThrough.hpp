#pragma once

// The model as it lies on a sheet, seen through its views.

#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/geometry/Dimension.hpp>
#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/core/model/Entity.hpp>
#include <microcad/core/model/Ids.hpp>

#include <vector>

namespace microcad::core::model {

/// Model geometry where the view shows it on the sheet.
[[nodiscard]] EntityGeometry geometryOnSheet(const EntityGeometry& geometry, const SheetView& view);

/// The object as part of the other space, looking the same through the view
/// (CHSPACE). Annotative ones keep only the scale of that view.
[[nodiscard]] EntityGeometry movedToSheet(const EntityGeometry& geometry, const SheetView& view);
[[nodiscard]] EntityGeometry movedToModel(const EntityGeometry& geometry, const SheetView& view);

/// The views of the space that reach into the box, topmost first. Those on
/// hidden layers too: that hides the frame only.
[[nodiscard]] std::vector<const Entity*> viewsAt(const Document& document, const geometry::BoundingBox& box, SpaceId space);

/// Whether what is on the layer shows up in the view.
[[nodiscard]] bool isLayerSeen(const Document& document, const SheetView& view, LayerId layer);

struct SeenObjects {
    const SheetView* view{nullptr}; ///< null when there is none at the point
    std::vector<Entity> objects;    ///< with their geometry on the sheet
};

/// Model objects in `box` (on the sheet), as the topmost view at `at` in the
/// current space shows them. Without hatches: nothing is measured from them.
[[nodiscard]] SeenObjects seenThroughView(
    const Document& document, const geometry::Vec2& at, const geometry::BoundingBox& box
);

} // namespace microcad::core::model
