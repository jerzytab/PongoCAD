#pragma once

// Of blocks, what libdxfrw skips: the drawing an external reference comes from
// and the clips of inserts (SPATIAL_FILTER objects in their dictionaries).

#include <pongocad/core/model/Insert.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace pongocad::io::dxf {

/// Name and path of every external reference, in the encoding of the file.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> referencesIn(const std::string& dxf);

/// The file with "mapa$0$OSIE" in place of "mapa|OSIE" in the names of line
/// types and styles: AutoCAD refuses the second kind without its reference.
/// Layers keep theirs.
[[nodiscard]] std::string stylesOnTheirOwn(const std::string& dxf);

/// Clips by the handles of their inserts, but for outlines we could not use.
/// Inverted ones are outlines with a slit, which need nothing special.
[[nodiscard]] std::unordered_map<std::uint64_t, core::model::InsertClip> clipsIn(const std::string& dxf);

/// How many handles one clip takes.
inline constexpr std::uint64_t kClipHandles = 3;

/// Goes after the handle of the insert.
[[nodiscard]] std::string clipLink(std::uint64_t first);
/// For the OBJECTS section. `insert` is its handle.
[[nodiscard]] std::string clipObjects(const core::model::InsertClip& clip, std::uint64_t first, std::string_view insert);
/// For the CLASSES section, when there are clips.
[[nodiscard]] std::string clipClass(std::size_t clips);

} // namespace pongocad::io::dxf
