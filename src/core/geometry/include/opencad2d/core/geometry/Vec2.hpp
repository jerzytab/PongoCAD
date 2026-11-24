#pragma once

#include <opencad2d/core/geometry/Angle.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>

namespace opencad2d::core::geometry {

struct Vec2 {
    double x{0.0};
    double y{0.0};

    constexpr Vec2() noexcept = default;
    constexpr Vec2(double xVal, double yVal) noexcept : x{xVal}, y{yVal} {}

    [[nodiscard]] static Vec2 fromPolar(double radius, Angle angle) noexcept;

    [[nodiscard]] constexpr Vec2 operator+(const Vec2& other) const noexcept {
        return {x + other.x, y + other.y};
    }

    [[nodiscard]] constexpr Vec2 operator-(const Vec2& other) const noexcept {
        return {x - other.x, y - other.y};
    }

    [[nodiscard]] constexpr Vec2 operator-() const noexcept {
        return {-x, -y};
    }

    [[nodiscard]] constexpr Vec2 operator*(double scalar) const noexcept {
        return {x * scalar, y * scalar};
    }

    [[nodiscard]] constexpr Vec2 operator/(double scalar) const noexcept {
        return {x / scalar, y / scalar};
    }

    constexpr Vec2& operator+=(const Vec2& other) noexcept {
        x += other.x;
        y += other.y;
        return *this;
    }

    constexpr Vec2& operator-=(const Vec2& other) noexcept {
        x -= other.x;
        y -= other.y;
        return *this;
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

    [[nodiscard]] constexpr double distanceSquaredTo(const Vec2& other) const noexcept {
        return (*this - other).lengthSquared();
    }

    [[nodiscard]] constexpr Vec2 perpCcw() const noexcept {
        return {-y, x};
    }

    [[nodiscard]] constexpr Vec2 perpCw() const noexcept {
        return {y, -x};
    }

    [[nodiscard]] double length() const noexcept;
    [[nodiscard]] double distanceTo(const Vec2& other) const noexcept;
    [[nodiscard]] Vec2 normalized() const noexcept;
    [[nodiscard]] Angle angle() const noexcept;
    [[nodiscard]] Vec2 rotated(Angle angle) const noexcept;
    [[nodiscard]] Vec2 rotatedAround(const Vec2& pivot, Angle angle) const noexcept;
};

[[nodiscard]] constexpr Vec2 operator*(double scalar, const Vec2& v) noexcept {
    return v * scalar;
}

[[nodiscard]] constexpr Vec2 midpoint(const Vec2& a, const Vec2& b) noexcept {
    return {(a.x + b.x) * 0.5, (a.y + b.y) * 0.5};
}

[[nodiscard]] constexpr Vec2 lerp(const Vec2& a, const Vec2& b, double t) noexcept {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}

[[nodiscard]] constexpr bool areClose(
    const Vec2& a,
    const Vec2& b,
    double eps = kDefaultEps
) noexcept {
    return isClose(a.x, b.x, eps) && isClose(a.y, b.y, eps);
}

} // namespace opencad2d::core::geometry
