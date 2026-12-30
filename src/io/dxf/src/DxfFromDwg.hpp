#pragma once

#include <string>

namespace pongocad::io::dxf {

/// A file that LibreDWG made of a DWG, with what AutoCAD would have written otherwise. Any other file as it is.
[[nodiscard]] std::string withDetailsOfDwg(const std::string& dxf);

} // namespace pongocad::io::dxf
