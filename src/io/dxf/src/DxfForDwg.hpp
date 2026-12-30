#pragma once

#include <pongocad/core/model/Document.hpp>

#include <string>

namespace pongocad::io::dxf {

/// The drawing with what a DWG made by LibreDWG can hold: dynamic blocks are plain ones that look as they do now, and
/// objects are not tied by constraints.
[[nodiscard]] core::model::Document withPlainBlocks(const core::model::Document& document);

/// The finished file with all that LibreDWG needs to be told and AutoCAD works out by itself.
[[nodiscard]] std::string withDetailsForDwg(const std::string& dxf);

} // namespace pongocad::io::dxf
