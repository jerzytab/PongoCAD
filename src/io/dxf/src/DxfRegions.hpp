#pragma once

// REGION entities, which libdxfrw neither reads nor writes. AutoCAD keeps them
// as a boundary model of the ACIS kernel: scrambled text (SAT) up to DXF 2010,
// binary (SAB) in a section of its own later on.

#include <pongocad/core/geometry/Region.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::io::dxf {

/// The file with a TEXT in place of every region it understands, whose number
/// in `found` regionIndex() tells. Others stay as they are, to be reported as unknown: those not
/// parallel to the XY plane, or with curves we do not know.
[[nodiscard]] std::string regionsAsTexts(const std::string& dxf, std::vector<core::geometry::Region>& found);

[[nodiscard]] std::optional<std::size_t> regionIndex(std::string_view text);

/// The groups of a REGION from its own subclass on, for DXF 2000 to 2010.
[[nodiscard]] std::string regionGroups(const core::geometry::Region& region);

} // namespace pongocad::io::dxf
