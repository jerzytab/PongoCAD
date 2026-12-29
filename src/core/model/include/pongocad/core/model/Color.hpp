#pragma once

#include <cstdint>

namespace pongocad::core::model {

struct ColorRgb {
    std::uint8_t r{230};
    std::uint8_t g{235};
    std::uint8_t b{242};
    bool byLayer{true};
    bool byBlock{false}; ///< the colour of the insert; white outside a block

    constexpr ColorRgb() noexcept = default;
    constexpr ColorRgb(std::uint8_t red, std::uint8_t green, std::uint8_t blue, bool isByLayer = false) noexcept
        : r{red}, g{green}, b{blue}, byLayer{isByLayer} {}

    [[nodiscard]] static constexpr ColorRgb fromByLayer() noexcept {
        return ColorRgb{230, 235, 242, true};
    }

    [[nodiscard]] static constexpr ColorRgb fromByBlock() noexcept {
        ColorRgb color{230, 235, 242};
        color.byBlock = true;
        return color;
    }

    [[nodiscard]] constexpr bool operator==(const ColorRgb&) const noexcept = default;
};

} // namespace pongocad::core::model
