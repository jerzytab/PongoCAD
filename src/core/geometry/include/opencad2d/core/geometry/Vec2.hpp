#pragma once

#include <opencad2d/core/geometry/Tolerance.hpp>

namespace opencad2d::core::geometry {

struct Vec2 {
    double x{0.0};
    double y{0.0};

    constexpr Vec2() noexcept = default;
    constexpr Vec2(double xVal, double yVal) noexcept : x{xVal}, y{yVal} {}

    [[nodiscard]] constexpr Vec2 operator+(const Vec2& other) const noexcept {
        return {x + other.x, y + other.y};
    }

    [[nodiscard]] constexpr Vec2 operator-(const Vec2& other) const noexcept {
        return {x - other.x, y - other.y};
    }

    [[nodiscard]] constexpr Vec2 operator*(double scalar) const noexcept {
        return {x * scalar, y * scalar};
    }

    [[nodiscard]] constexpr double dot(const Vec2& other) const noexcept {
        return x * other.x + y * other.y;
    }

    [[nodiscard]] constexpr double cross(const Vec2& other) const noexcept {
        return x * other.y - y * other.x;
    }

    [[nodiscard]] constexpr double lengthSquared() const noexcept {
        return x * x + y * y;
    }

    [[nodiscard]] double length() const noexcept;
    [[nodiscard]] double distanceTo(const Vec2& other) const noexcept;
};

[[nodiscard]] constexpr bool areClose(
    const Vec2& a,
    const Vec2& b,
    double eps = kDefaultEps
) noexcept {
    return isClose(a.x, b.x, eps) && isClose(a.y, b.y, eps);
}

} // namespace opencad2d::core::geometry
