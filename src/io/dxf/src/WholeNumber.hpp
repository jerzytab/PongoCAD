#pragma once

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <limits>

namespace pongocad::io::dxf {

/// The whole number in a value of a file, which can be anything: converting one that does not fit is undefined.
template <std::integral Whole>
    requires(sizeof(Whole) <= 4)
[[nodiscard]] Whole wholeOf(double value) noexcept {
    constexpr double kMost = 1e15; // more than any 32 bits, and still exact
    const auto whole = std::isnan(value) ? 0 : static_cast<std::int64_t>(std::clamp(value, -kMost, kMost));
    if constexpr (std::unsigned_integral<Whole>) {
        return static_cast<Whole>(whole); // colours are bits, which some programs write as a negative number
    } else {
        return static_cast<Whole>(std::clamp<std::int64_t>(whole, std::numeric_limits<Whole>::min(), std::numeric_limits<Whole>::max()));
    }
}

} // namespace pongocad::io::dxf
