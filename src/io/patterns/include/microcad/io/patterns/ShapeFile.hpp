#pragma once

// Compiled shapes of AutoCAD (.shx), from which linetypes take their symbols,
// e.g. ltypeshp.shx.

#include <microcad/core/geometry/Vec2.hpp>

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::io::patterns {

/// Strokes from the insertion point of the shape, at height 1.
using Shape = std::vector<std::vector<core::geometry::Vec2>>;

/// The named shapes, by the name in capitals. nullopt when the file is of
/// another kind, e.g. a font.
[[nodiscard]] std::optional<std::map<std::string, Shape>> readShapes(std::string_view bytes);

} // namespace microcad::io::patterns
