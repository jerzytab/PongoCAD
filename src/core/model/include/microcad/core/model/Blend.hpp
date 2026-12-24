#pragma once

#include <microcad/core/geometry/Spline.hpp>
#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/EditGeometry.hpp>

#include <expected>

namespace microcad::core::model {

enum class BlendContinuity {
    Tangent, ///< goes on in the direction of the objects
    Smooth,  ///< bends as they do at the ends, too
};

/// Open lines, arcs, polylines and curves.
[[nodiscard]] bool canBlend(const EntityGeometry& geometry);

/// BLEND: a spline from the end of `first` nearest `firstPick` to that of
/// `second`. They may be the same object,
/// picked near both ends.
[[nodiscard]] std::expected<geometry::Spline, EditError> blendCurves(
    const EntityGeometry& first, const geometry::Vec2& firstPick, const EntityGeometry& second,
    const geometry::Vec2& secondPick, BlendContinuity continuity
);

} // namespace microcad::core::model
