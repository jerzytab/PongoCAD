#pragma once

#include <opencad2d/core/geometry/Angle.hpp>
#include <opencad2d/core/geometry/BoundingBox.hpp>
#include <opencad2d/core/geometry/Vec2.hpp>

#include <memory>
#include <string>

namespace opencad2d::core::model {

struct BlockDefinition;

/// A block placed in the drawing: its base point lies at `position`. The
/// definition is shared and never changes; a redefined block is a new one,
/// which the document puts into every insert of that name.
struct Insert {
    std::shared_ptr<const BlockDefinition> block; ///< null only in an empty value
    geometry::Vec2 position{};
    double scaleX{1.0}; ///< negative: mirrored; never zero
    double scaleY{1.0};
    geometry::Angle rotation{}; ///< applied after the scale

    [[nodiscard]] const std::string& blockName() const noexcept;

    /// The box of the contents; the position alone when there are none.
    [[nodiscard]] geometry::BoundingBox boundingBox() const noexcept;
    [[nodiscard]] geometry::Vec2 closestPoint(const geometry::Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const geometry::Vec2& point) const noexcept;
};

} // namespace opencad2d::core::model
