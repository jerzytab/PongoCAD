#pragma once

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/geometry/Vec2.hpp>

#include <memory>
#include <string>
#include <vector>

namespace microcad::core::model {

struct BlockDefinition;

/// The value an insert gives to an attribute of its block.
struct AttributeValue {
    std::string tag;
    std::string value;

    [[nodiscard]] bool operator==(const AttributeValue& other) const = default;
};

/// A block placed in the drawing: its base point lies at `position`. The
/// definition is shared and never changes; a redefined block is a new one,
/// which the document puts into every insert of that name.
struct Insert {
    std::shared_ptr<const BlockDefinition> block; ///< null only in an empty value
    geometry::Vec2 position{};
    double scaleX{1.0}; ///< negative: mirrored; never zero
    double scaleY{1.0};
    geometry::Angle rotation{}; ///< applied after the scale
    std::vector<AttributeValue> attributes{}; ///< a tag without a value shows its default

    [[nodiscard]] const std::string& blockName() const noexcept;

    /// The box of the contents; the position alone when there are none.
    [[nodiscard]] geometry::BoundingBox boundingBox() const noexcept;
    [[nodiscard]] geometry::Vec2 closestPoint(const geometry::Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const geometry::Vec2& point) const noexcept;
};

} // namespace microcad::core::model
