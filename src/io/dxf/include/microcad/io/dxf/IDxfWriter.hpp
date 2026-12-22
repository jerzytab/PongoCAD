#pragma once

#include <microcad/io/dxf/IDxfReader.hpp>

#include <microcad/core/model/Document.hpp>

#include <expected>
#include <filesystem>

namespace microcad::io::dxf {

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

} // namespace microcad::io::dxf
