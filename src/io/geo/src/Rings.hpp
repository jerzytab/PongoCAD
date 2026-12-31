#pragma once

#include <pongocad/io/geo/FeatureSet.hpp>

namespace pongocad::io::geo {

using Ring = std::vector<core::geometry::Vec2>;

/// Positive when it runs counter-clockwise.
[[nodiscard]] double ringArea(const Ring& ring) noexcept;

/// The rings of an area sorted out: each outline, counter-clockwise, and after it its holes, clockwise.
[[nodiscard]] std::vector<std::vector<Ring>> polygonsOf(const Feature& feature);

} // namespace pongocad::io::geo
