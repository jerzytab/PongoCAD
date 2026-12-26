#pragma once

#include <pongocad/io/dxf/IDxfReader.hpp>
#include <pongocad/io/dxf/IDxfWriter.hpp>

#include <memory>

namespace pongocad::io::dxf {

/// The only way to get a DXF reader or writer: callers never see libdxfrw.
[[nodiscard]] std::unique_ptr<IDxfReader> makeDxfReader();
[[nodiscard]] std::unique_ptr<IDxfWriter> makeDxfWriter();

} // namespace pongocad::io::dxf
