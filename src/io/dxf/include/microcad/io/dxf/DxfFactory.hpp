#pragma once

#include <microcad/io/dxf/IDxfReader.hpp>
#include <microcad/io/dxf/IDxfWriter.hpp>

#include <memory>

namespace microcad::io::dxf {

/// The only way to get a DXF reader or writer: callers never see libdxfrw.
[[nodiscard]] std::unique_ptr<IDxfReader> makeDxfReader();
[[nodiscard]] std::unique_ptr<IDxfWriter> makeDxfWriter();

} // namespace microcad::io::dxf
