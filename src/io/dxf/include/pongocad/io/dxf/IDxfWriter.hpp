#pragma once

#include <pongocad/io/dxf/IDxfReader.hpp>

#include <pongocad/core/model/Document.hpp>

#include <cstddef>
#include <expected>
#include <filesystem>

namespace pongocad::io::dxf {

class IDxfWriter {
public:
    virtual ~IDxfWriter() = default;

    /// Writes an AutoCAD 2007 ASCII DXF (UTF-8). Replaces an existing file
    /// only after the new one has been written completely.
    [[nodiscard]] virtual std::expected<void, DxfError> writeFile(
        const core::model::Document& document,
        const std::filesystem::path& filePath
    ) = 0;

    /// The same for LibreDWG, which makes a DWG of it: without dynamic blocks
    /// and constraints, and with details that LibreDWG does not work out itself.
    [[nodiscard]] virtual std::expected<void, DxfError> writeFileForDwg(
        const core::model::Document& document,
        const std::filesystem::path& filePath
    ) = 0;
};

/// How many objects, also in blocks, have more data than a DXF file takes, so that the writer leaves a part out.
[[nodiscard]] std::size_t objectsWithTooMuchData(const core::model::Document& document);

} // namespace pongocad::io::dxf
