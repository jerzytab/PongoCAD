#pragma once

#include <cmath>

namespace opencad2d::core::geometry {

inline constexpr double kDefaultEps = 1e-9;

[[nodiscard]] constexpr bool isClose(double a, double b, double eps = kDefaultEps) noexcept {
    const double diff = a - b;
    return (diff < 0.0 ? -diff : diff) <= eps;
}

[[nodiscard]] constexpr bool isZero(double value, double eps = kDefaultEps) noexcept {
    return isClose(value, 0.0, eps);
}

} // namespace opencad2d::core::geometry
