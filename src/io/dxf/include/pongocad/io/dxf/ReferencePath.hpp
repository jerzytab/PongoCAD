#pragma once

#include <filesystem>
#include <string_view>

namespace pongocad::io::dxf {

// AutoCAD attaches .dwg files only. When such a file is not there, one saved as
// .dxf (or .pongo) in its place, under the same name, stands for it.

[[nodiscard]] bool isDwg(const std::filesystem::path& file);

/// The file to read for the drawing `file`: itself unless it is a missing
/// .dwg with such a stand-in.
[[nodiscard]] std::filesystem::path readableDrawing(const std::filesystem::path& file);

/// Where a path (UTF-8) written in a drawing from `folder` leads. As AutoCAD,
/// a file that is not there is looked for in the folder itself.
[[nodiscard]] std::filesystem::path referencePath(std::string_view written, const std::filesystem::path& folder);

} // namespace pongocad::io::dxf
