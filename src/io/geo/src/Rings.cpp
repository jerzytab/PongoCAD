#include "Rings.hpp"

#include <pongocad/core/geometry/Outline.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace pongocad::io::geo {

double ringArea(const Ring& ring) noexcept {
    double twice = 0.0;
    for (std::size_t i = 0; i < ring.size(); ++i) { // from the first point: coordinates of maps are large
        twice += (ring[i] - ring.front()).cross(ring[(i + 1) % ring.size()] - ring.front());
    }
    return twice / 2.0;
}

std::vector<std::vector<Ring>> polygonsOf(const Feature& feature) {
    const auto& rings = feature.parts;
    std::vector<std::vector<std::size_t>> around(rings.size());
    for (std::size_t i = 0; i < rings.size(); ++i) {
        for (std::size_t k = 0; k < rings.size(); ++k) {
            if (k != i && core::geometry::isInsideOutline(rings[k], rings[i].front())) {
                around[i].push_back(k);
            }
        }
    }
    const auto turned = [&](std::size_t i, bool left) {
        auto ring = rings[i];
        if ((ringArea(ring) > 0.0) != left) {
            std::ranges::reverse(ring);
        }
        return ring;
    };
    std::vector<std::vector<Ring>> out;
    std::vector<std::optional<std::size_t>> places(rings.size());
    for (std::size_t i = 0; i < rings.size(); ++i) {
        if (around[i].size() % 2 == 0) {
            places[i] = out.size();
            out.push_back({turned(i, true)});
        }
    }
    for (std::size_t i = 0; i < rings.size(); ++i) {
        if (places[i]) {
            continue;
        }
        const auto owner = std::ranges::find_if(around[i], [&](std::size_t k) { return places[k] && around[k].size() + 1 == around[i].size(); });
        if (owner != around[i].end()) {
            out[*places[*owner]].push_back(turned(i, false));
        } else {
            out.push_back({turned(i, true)}); // rings that cross one another
        }
    }
    return out;
}

} // namespace pongocad::io::geo
