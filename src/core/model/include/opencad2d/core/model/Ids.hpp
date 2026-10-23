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

} // namespace opencad2d::core::model
