#pragma once

// VIEW: places of the drawing saved under names; VPORTS: parts of the screen with the model.

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Ids.hpp>

#include <span>
#include <string>
#include <vector>

namespace microcad::core::model {

/// A part of a space as it lies on the screen.
struct ViewArea {
    geometry::Vec2 center{};
    double width{0.0};
    double height{0.0};
    geometry::Angle level{}; ///< the direction that is level on the screen; always 0 on a sheet

    [[nodiscard]] bool operator==(const ViewArea& other) const noexcept {
        return center.x == other.center.x && center.y == other.center.y && width == other.width && height == other.height
            && level.radians() == other.level.radians();
    }
};

struct NamedView {
    std::string name{}; ///< the names differ in more than the case
    SpaceId space{};    ///< may be of a layout that was removed; then the view is not shown
    ViewArea area{};

    [[nodiscard]] bool operator==(const NamedView&) const noexcept = default;
};

/// A part of the screen that shows the model.
struct ScreenPart {
    geometry::BoundingBox frame{{0.0, 0.0}, {1.0, 1.0}}; ///< in shares of the whole, from the lower left corner
    ViewArea area{};
};

struct NamedScreenParts {
    std::string name{}; ///< the names differ in more than the case
    std::vector<ScreenPart> parts{}; ///< the one worked in is first
};

/// Whether they can be shown together: not too many or too small, and none over another.
[[nodiscard]] bool areScreenParts(std::span<const ScreenPart> parts);
/// Whether the frames are the same, whatever is seen in them.
[[nodiscard]] bool haveSameFrames(std::span<const ScreenPart> a, std::span<const ScreenPart> b);

} // namespace microcad::core::model
