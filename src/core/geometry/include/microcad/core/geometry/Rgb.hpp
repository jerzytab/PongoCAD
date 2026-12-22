#pragma once

#include <cstdint>

namespace microcad::core::geometry {

struct Rgb {
    std::uint8_t r{0};
    std::uint8_t g{0};
    std::uint8_t b{0};

    [[nodiscard]] constexpr bool operator==(const Rgb&) const noexcept = default;
};

} // namespace microcad::core::geometry
