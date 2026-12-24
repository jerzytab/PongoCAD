#pragma once

// Gaps in the lines of dimensions: BREAKDATA objects in the extension
// dictionaries of the dimensions, which libdxfrw does not know.

#include <microcad/core/geometry/Dimension.hpp>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace microcad::io::dxf {

/// By the handles of the dimensions.
[[nodiscard]] std::unordered_map<std::uint64_t, std::vector<core::geometry::LineSegment>> dimensionBreaksIn(const std::string& dxf);

/// Comments that hold the breaks until withDimensionBreaks().
[[nodiscard]] std::string breakMarks(const core::geometry::Dimension& d);
/// Has to come after all that gives objects their dictionaries.
[[nodiscard]] std::string withDimensionBreaks(std::string dxf);

} // namespace microcad::io::dxf
