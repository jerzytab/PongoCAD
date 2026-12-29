#pragma once

// Annotative objects: texts, dimensions, leaders and inserts that keep their
// size on paper whatever the scale of the view they are seen in.

#include <pongocad/core/geometry/Annotation.hpp>
#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/model/Entity.hpp>

#include <deque>
#include <vector>

namespace pongocad::core::model {

class Document;

/// Of a drawing (CANNOSCALE and its companions).
struct AnnotationSettings {
    double scale{1.0};     ///< for which annotative objects are shown in the model
    bool allVisible{true}; ///< in the model also those without that scale
    bool addScales{false}; ///< a new scale is given to all of them

    [[nodiscard]] bool operator==(const AnnotationSettings& other) const noexcept {
        return geometry::isSameScale(scale, other.scale) && allVisible == other.allVisible && addScales == other.addScales;
    }
};

/// nullptr for kinds of objects that cannot be annotative.
[[nodiscard]] const geometry::Annotation* annotationOf(const EntityGeometry& geometry) noexcept;
[[nodiscard]] geometry::Annotation* annotationOf(EntityGeometry& geometry) noexcept;
[[nodiscard]] bool isAnnotative(const EntityGeometry& geometry) noexcept;

/// Whether its style, or its block, makes new ones annotative.
[[nodiscard]] bool hasAnnotativeStyle(const EntityGeometry& geometry) noexcept;

/// For new objects in the current space: on a sheet the scale is 1:1.
[[nodiscard]] double currentScale(const Document& document) noexcept;
[[nodiscard]] geometry::Annotation newAnnotation(const Document& document, bool annotative);

/// The same object with the sizes for another scale. Others stay as they are.
void showAtScale(EntityGeometry& geometry, double scale);

/// Gives the object these scales; it is shown at `current` if that is one of
/// them. An ordinary object becomes annotative at the size it has; without
/// scales it becomes an ordinary one. False for kinds that cannot, and for an
/// insert that would differ from its block, which decides for it.
bool setScales(EntityGeometry& geometry, std::vector<double> scales, double current);

/// Objects of the model as they are after a change of the settings; only those that change.
[[nodiscard]] std::vector<Entity> changedByAnnotation(const Document& document, const AnnotationSettings& next);

/// Model objects seen in a view of the given scale.
struct ScaledObjects {
    std::vector<const Entity*> objects; ///< in order of ids, some of them of `resized`
    std::deque<Entity> resized{};       ///< annotative ones, for that scale
};

/// Those whose search bounds intersect `area`. Annotative ones only if they have the scale.
[[nodiscard]] ScaledObjects modelAtScale(const Document& document, const geometry::BoundingBox& area, double scale);

} // namespace pongocad::core::model
