#pragma once

// VIEW: places of the drawing saved under names.

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/Vec2.hpp>
#include <microcad/core/model/Ids.hpp>

#include <string>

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

} // namespace microcad::core::model
