#include <pongocad/core/geometry/Annotation.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace pongocad::core::geometry {

bool isSameScale(double a, double b) noexcept {
    return std::abs(a - b) <= 1e-6 * std::max(std::abs(a), std::abs(b));
}

bool Annotation::has(double scale) const noexcept {
    return std::ranges::any_of(scales, [=](double s) { return isSameScale(s, scale); });
}

void Annotation::setScales(std::vector<double> newScales) {
    std::erase_if(newScales, [](double s) { return !std::isfinite(s) || s <= 0.0; });
    std::ranges::sort(newScales, std::greater{});
    const auto repeated = std::ranges::unique(newScales, isSameScale);
    newScales.erase(repeated.begin(), repeated.end());
    scales = std::move(newScales);
}

void Annotation::add(double scale) {
    if (!has(scale)) {
        auto all = scales;
        all.push_back(scale);
        setScales(std::move(all));
    }
}

bool Annotation::operator==(const Annotation& other) const noexcept {
    return std::ranges::equal(scales, other.scales, isSameScale) && (!isOn() || isSameScale(shown, other.shown));
}

} // namespace pongocad::core::geometry
