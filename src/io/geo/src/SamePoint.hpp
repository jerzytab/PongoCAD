#pragma once

#include <pongocad/core/geometry/Vec2.hpp>

#include <cmath>

namespace pongocad::io::geo {

/// To the last digit: files repeat a point as it is.
[[nodiscard]] inline bool isSame(const core::geometry::Vec2& a, const core::geometry::Vec2& b) noexcept {
    return !(a.x < b.x) && !(b.x < a.x) && !(a.y < b.y) && !(b.y < a.y);
}

/// False also for numbers that no map has: only damaged files have them, and nothing can be counted with them.
[[nodiscard]] inline bool isOnMap(const core::geometry::Vec2& p) noexcept {
    constexpr double kFarthest = 1e13; // the way around the Earth is 4e10 mm
    return std::abs(p.x) < kFarthest && std::abs(p.y) < kFarthest; // false for what is not a number too
}

} // namespace pongocad::io::geo
