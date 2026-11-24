#include <opencad2d/core/geometry/Vec2.hpp>

#include <cmath>

namespace opencad2d::core::geometry {

Vec2 Vec2::fromPolar(double radius, Angle angle) noexcept {
    return {radius * std::cos(angle.radians()), radius * std::sin(angle.radians())};
}

double Vec2::length() const noexcept {
    return std::hypot(x, y);
}

double Vec2::distanceTo(const Vec2& other) const noexcept {
    return (*this - other).length();
}

Vec2 Vec2::normalized() const noexcept {
    const double len = length();
    if (isZero(len)) {
        return {0.0, 0.0};
    }
    return {x / len, y / len};
}

Angle Vec2::angle() const noexcept {
    return Angle::fromRadians(std::atan2(y, x));
}

Vec2 Vec2::rotated(Angle angle) const noexcept {
    const double c = std::cos(angle.radians());
    const double s = std::sin(angle.radians());
    return {x * c - y * s, x * s + y * c};
}

Vec2 Vec2::rotatedAround(const Vec2& pivot, Angle angle) const noexcept {
    return pivot + (*this - pivot).rotated(angle);
}

} // namespace opencad2d::core::geometry
