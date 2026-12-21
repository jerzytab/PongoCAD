#pragma once

#include <compare>
#include <cstdint>

namespace opencad2d::core::model {

struct EntityId {
    std::uint64_t value{0};

    [[nodiscard]] constexpr bool isValid() const noexcept {
        return value != 0;
    }

    [[nodiscard]] constexpr bool operator==(const EntityId&) const noexcept = default;
    [[nodiscard]] constexpr auto operator<=>(const EntityId&) const noexcept = default;
};

struct LayerId {
    std::uint64_t value{0};

    [[nodiscard]] constexpr bool operator==(const LayerId&) const noexcept = default;
    [[nodiscard]] constexpr auto operator<=>(const LayerId&) const noexcept = default;
};

/// Where an object lies: in the model, or on the sheet of a layout.
struct SpaceId {
    std::uint64_t value{0};

    [[nodiscard]] static constexpr SpaceId model() noexcept { return {}; }
    [[nodiscard]] constexpr bool isModel() const noexcept { return value == 0; }

    [[nodiscard]] constexpr bool operator==(const SpaceId&) const noexcept = default;
    [[nodiscard]] constexpr auto operator<=>(const SpaceId&) const noexcept = default;
};

} // namespace opencad2d::core::model
