#pragma once

#include <pongocad/core/model/Document.hpp>

#include <cstddef>
#include <expected>
#include <filesystem>
#include <map>
#include <string>

namespace pongocad::io::dxf {

struct DxfError {
    std::string message;
};

/// What an import kept and what it had to leave out, so the user can be told.
struct ImportReport {
    std::size_t importedEntities{0};
    std::size_t skippedEntities{0};
    /// DXF entity name (e.g. "TEXT", "INSERT") -> how many were skipped.
    std::map<std::string, std::size_t> skippedByType{};
};

struct ImportResult {
    core::model::Document document;
    ImportReport report{};
};

class IDxfReader {
public:
    virtual ~IDxfReader() = default;

    /// `folder` is where the drawing belongs, when the file is only a copy of it.
    [[nodiscard]] virtual std::expected<ImportResult, DxfError> readFile(
        const std::filesystem::path& filePath, const std::filesystem::path& folder = {}
    ) = 0;
};

} // namespace pongocad::io::dxf
