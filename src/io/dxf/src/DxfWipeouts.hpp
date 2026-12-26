#pragma once

// WIPEOUT entities, which libdxfrw neither reads nor writes. In PongoCAD they
// are hatches that cover (geometry::Hatch::cover).

#include <pongocad/core/geometry/Hatch.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::io::dxf {

/// The file with a TEXT in place of every wipeout it understands, whose number
/// in `found` wipeoutIndex() tells.
[[nodiscard]] std::string wipeoutsAsTexts(const std::string& dxf, std::vector<core::geometry::Hatch>& found);

[[nodiscard]] std::optional<std::size_t> wipeoutIndex(std::string_view text);

/// Puts a WIPEOUT in place of every HATCH that covers. `hatches`: all of the
/// file, in its order.
[[nodiscard]] std::string withWipeouts(std::string dxf, const std::vector<const core::geometry::Hatch*>& hatches);

} // namespace pongocad::io::dxf
