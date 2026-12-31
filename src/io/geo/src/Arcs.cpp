#include "Arcs.hpp"

#include "SamePoint.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace pongocad::io::geo {

using core::geometry::Vec2;

std::optional<Vec2> centerOf(const Vec2& a, const Vec2& b, const Vec2& c) noexcept {
    const auto u = b - a;
    const auto v = c - a;
    const double cross = u.cross(v);
    if (std::abs(cross) <= 1e-12 * u.length() * v.length()) {
        return std::nullopt;
    }
    const auto out = a + Vec2{v.y * u.dot(u) - u.y * v.dot(v), u.x * v.dot(v) - v.x * u.dot(u)} * (0.5 / cross);
    return isOnMap(out) ? std::optional{out} : std::nullopt; // farther away it is too flat to be counted
}

void addArc(std::vector<Vec2>& out, const Vec2& from, const Vec2& through, const Vec2& to) {
    constexpr double kWhole = 2.0 * std::numbers::pi;
    const bool full = isSame(from, to);
    const auto middle = full ? std::optional{from + (through - from) * 0.5} : centerOf(from, through, to);
    if (!middle) {
        out.push_back(to);
        return;
    }
    const auto& center = *middle;
    const double cross = (through - from).cross(to - from);
    const double radius = from.distanceTo(center);
    const double start = std::atan2(from.y - center.y, from.x - center.x);
    const double end = std::atan2(to.y - center.y, to.x - center.x);
    double sweep = full ? kWhole : end - start;
    if (!full && cross > 0.0 && sweep < 0.0) {
        sweep += kWhole;
    } else if (!full && cross < 0.0 && sweep > 0.0) {
        sweep -= kWhole;
    }
    constexpr int kInCircle = 180;
    const int steps = std::max(2, static_cast<int>(std::ceil(std::abs(sweep) / kWhole * kInCircle)));
    for (int i = 1; i < steps; ++i) {
        const double angle = start + sweep * i / steps;
        out.push_back(center + Vec2{std::cos(angle), std::sin(angle)} * radius);
    }
    out.push_back(to);
}

} // namespace pongocad::io::geo
