#pragma once

#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/core/geometry/Vec2.hpp>

#include <algorithm>
#include <limits>
#include <span>

namespace opencad2d::core::geometry {

struct BoundingBox {
    Vec2 min{
        std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::infinity()
    };
    Vec2 max{
        -std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity()
    };

    constexpr BoundingBox() noexcept = default;
    constexpr BoundingBox(const Vec2& minPt, const Vec2& maxPt) noexcept
        : min{minPt}, max{maxPt} {}

    [[nodiscard]] static constexpr BoundingBox empty() noexcept {
        return BoundingBox{};
    }

    [[nodiscard]] static constexpr BoundingBox fromTwoPoints(
        const Vec2& a,
        const Vec2& b
    ) noexcept {
        return BoundingBox{
            Vec2{std::min(a.x, b.x), std::min(a.y, b.y)},
            Vec2{std::max(a.x, b.x), std::max(a.y, b.y)}
        };
    }

    [[nodiscard]] static constexpr BoundingBox fromPoints(std::span<const Vec2> points) noexcept {
        BoundingBox box;
        for (const auto& pt : points) {
            box.expandToInclude(pt);
        }
        return box;
    }

    [[nodiscard]] constexpr bool isValid() const noexcept {
        return min.x <= max.x && min.y <= max.y;
    }

    [[nodiscard]] constexpr double width() const noexcept {
        return isValid() ? (max.x - min.x) : 0.0;
    }

    [[nodiscard]] constexpr double height() const noexcept {
        return isValid() ? (max.y - min.y) : 0.0;
    }

    [[nodiscard]] constexpr Vec2 center() const noexcept {
        return midpoint(min, max);
    }

    constexpr void expandToInclude(const Vec2& pt) noexcept {
        min.x = std::min(min.x, pt.x);
        min.y = std::min(min.y, pt.y);
        max.x = std::max(max.x, pt.x);
        max.y = std::max(max.y, pt.y);
    }

    constexpr void expandToInclude(const BoundingBox& other) noexcept {
        if (!other.isValid()) {
            return;
        }
        expandToInclude(other.min);
        expandToInclude(other.max);
    }

    [[nodiscard]] constexpr BoundingBox inflated(double margin) const noexcept {
        if (!isValid()) {
            return *this;
        }
        return BoundingBox{
            Vec2{min.x - margin, min.y - margin},
            Vec2{max.x + margin, max.y + margin}
        };
    }

    [[nodiscard]] constexpr bool contains(
        const Vec2& pt,
        double eps = kDefaultEps
    ) const noexcept {
        if (!isValid()) {
            return false;
        }
        return pt.x >= (min.x - eps) && pt.x <= (max.x + eps) &&
               pt.y >= (min.y - eps) && pt.y <= (max.y + eps);
    }

    [[nodiscard]] constexpr bool containsBox(
        const BoundingBox& other,
        double eps = kDefaultEps
    ) const noexcept {
        if (!isValid() || !other.isValid()) {
            return false;
        }
        return contains(other.min, eps) && contains(other.max, eps);
    }

    [[nodiscard]] constexpr bool intersects(
        const BoundingBox& other,
        double eps = kDefaultEps
    ) const noexcept {
        if (!isValid() || !other.isValid()) {
            return false;
        }
        return !(other.max.x < (min.x - eps) ||
                 other.min.x > (max.x + eps) ||
                 other.max.y < (min.y - eps) ||
                 other.min.y > (max.y + eps));
    }
};

} // namespace opencad2d::core::geometry
