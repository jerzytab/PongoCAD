#include <microcad/core/model/View.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>

namespace microcad::core::model {

namespace {

constexpr double kEps = 1e-6; // of the screen

bool overlap(const geometry::BoundingBox& a, const geometry::BoundingBox& b) {
    return std::min(a.max.x, b.max.x) - std::max(a.min.x, b.min.x) > kEps && std::min(a.max.y, b.max.y) - std::max(a.min.y, b.min.y) > kEps;
}

} // namespace

bool areScreenParts(std::span<const ScreenPart> parts) {
    constexpr std::size_t kMost = 16;
    constexpr double kLeast = 0.02;
    if (parts.empty() || parts.size() > kMost) {
        return false;
    }
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const auto& [frame, area] = parts[i];
        const bool inside = frame.min.x >= -kEps && frame.min.y >= -kEps && frame.max.x <= 1.0 + kEps && frame.max.y <= 1.0 + kEps;
        // Written so that a value that is not a number fails.
        if (!inside || !(frame.width() >= kLeast) || !(frame.height() >= kLeast) || !(area.width > 0.0) || !(area.height > 0.0)) {
            return false;
        }
        if (std::ranges::any_of(parts.first(i), [&](const ScreenPart& other) { return overlap(other.frame, frame); })) {
            return false;
        }
    }
    return true;
}

bool haveSameFrames(std::span<const ScreenPart> a, std::span<const ScreenPart> b) {
    return std::ranges::equal(a, b, [](const ScreenPart& one, const ScreenPart& other) {
        return geometry::areClose(one.frame.min, other.frame.min, kEps) && geometry::areClose(one.frame.max, other.frame.max, kEps);
    });
}

} // namespace microcad::core::model
