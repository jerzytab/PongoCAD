#include <opencad2d/core/geometry/Vec2.hpp>

#include <cmath>

namespace opencad2d::core::geometry {

double Vec2::length() const noexcept {
    return std::hypot(x, y);
}

double Vec2::distanceTo(const Vec2& other) const noexcept {
    return (*this - other).length();
}

} // namespace opencad2d::core::geometry
