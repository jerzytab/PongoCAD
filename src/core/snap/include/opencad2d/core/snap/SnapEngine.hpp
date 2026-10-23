#pragma once

#include <opencad2d/core/geometry/Vec2.hpp>

namespace opencad2d::core::snap {

enum class SnapType {
    None,
    Endpoint,
    Midpoint,
    Center,
    Intersection,
    Grid
};

struct SnapResult {
    SnapType type{SnapType::None};
    geometry::Vec2 point{};
};

class SnapEngine {
public:
    SnapEngine() = default;

    [[nodiscard]] bool isEnabled() const noexcept;
    void setEnabled(bool enabled) noexcept;

private:
    bool enabled_{true};
};

} // namespace opencad2d::core::snap
