#pragma once

#include <pongocad/io/geo/FeatureSet.hpp>

#include <cstdint>

namespace pongocad::io::geo {

/// Shapes in the form that databases keep (WKB), with the header of GeoPackage. A collection gives several features;
/// curves become many short lines. What cannot be read adds to `leftOut`.
[[nodiscard]] std::vector<Feature> shapesIn(std::string_view binary, std::size_t& leftOut);

/// `system`: its number in the database. `many`: as a shape of many parts, also when it has one.
[[nodiscard]] std::string binaryOf(const Feature& feature, std::int32_t system, bool many);

} // namespace pongocad::io::geo
