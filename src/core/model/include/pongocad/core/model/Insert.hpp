#pragma once

#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/geometry/Annotation.hpp>
#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Vec2.hpp>

#include <memory>
#include <string>
#include <vector>

namespace pongocad::core::model {

struct BlockDefinition;

/// The value an insert gives to an attribute of its block.
struct AttributeValue {
    std::string tag;
    std::string value;

    [[nodiscard]] bool operator==(const AttributeValue& other) const = default;
};

/// The part of a block that an insert shows (XCLIP).
struct InsertClip {
    std::vector<geometry::Vec2> outline{}; ///< in the coordinates of the block, so that it follows the insert
    bool on{true};                         ///< else the whole block is seen and the outline waits

    [[nodiscard]] bool isSet() const noexcept { return outline.size() >= 3; }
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
    InsertClip clip{};
    geometry::Annotation annotation{};

    [[nodiscard]] bool isClipped() const noexcept { return clip.on && clip.isSet(); }
    /// The outline of the clip in the drawing, also when it is off.
    [[nodiscard]] std::vector<geometry::Vec2> clipOutline() const;
    [[nodiscard]] geometry::Vec2 toDrawing(const geometry::Vec2& inBlock) const noexcept;
    [[nodiscard]] geometry::Vec2 toBlock(const geometry::Vec2& inDrawing) const noexcept;

    [[nodiscard]] const std::string& blockName() const noexcept;

    /// The box of what is seen of the contents; the position alone when there are none.
    [[nodiscard]] geometry::BoundingBox boundingBox() const noexcept;
    [[nodiscard]] geometry::Vec2 closestPoint(const geometry::Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const geometry::Vec2& point) const noexcept;
};

} // namespace pongocad::core::model
