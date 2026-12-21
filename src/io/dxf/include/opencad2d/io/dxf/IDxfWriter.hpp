#pragma once

#include <opencad2d/io/dxf/IDxfReader.hpp>

#include <opencad2d/core/model/Document.hpp>

#include <expected>
#include <filesystem>

namespace opencad2d::io::dxf {

class IDxfWriter {
public:
    virtual ~IDxfWriter() = default;

    /// Writes an AutoCAD 2007 ASCII DXF (UTF-8). Replaces an existing file
    /// only after the new one has been written completely.
    [[nodiscard]] virtual std::expected<void, DxfError> writeFile(
        const core::model::Document& document,
        const std::filesystem::path& filePath
    ) = 0;
};

} // namespace opencad2d::io::dxf
