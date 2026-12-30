#pragma once

#include <pongocad/io/dxf/IDxfReader.hpp>
#include <pongocad/io/dxf/IDxfWriter.hpp>

#include <memory>

namespace pongocad::io::dxf {

/// The only way to get a DXF reader or writer: callers never see libdxfrw.
/// Without `pageSizes` pages of PDF files have the size they had when PongoCAD saved the file, or that of A4.
[[nodiscard]] std::unique_ptr<IDxfReader> makeDxfReader(PageSizes pageSizes = {});
[[nodiscard]] std::unique_ptr<IDxfWriter> makeDxfWriter();

} // namespace pongocad::io::dxf
