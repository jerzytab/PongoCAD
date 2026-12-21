#pragma once

#include <opencad2d/io/dxf/IDxfReader.hpp>
#include <opencad2d/io/dxf/IDxfWriter.hpp>

#include <memory>

namespace opencad2d::io::dxf {

/// The only way to get a DXF reader or writer: callers never see libdxfrw.
[[nodiscard]] std::unique_ptr<IDxfReader> makeDxfReader();
[[nodiscard]] std::unique_ptr<IDxfWriter> makeDxfWriter();

} // namespace opencad2d::io::dxf
