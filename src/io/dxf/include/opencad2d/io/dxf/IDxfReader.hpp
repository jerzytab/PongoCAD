#pragma once

#include <opencad2d/core/model/Document.hpp>

#include <cstddef>
#include <expected>
#include <filesystem>
#include <map>
#include <string>

namespace opencad2d::io::dxf {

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

    [[nodiscard]] virtual std::expected<ImportResult, DxfError> readFile(
        const std::filesystem::path& filePath
    ) = 0;
};

} // namespace opencad2d::io::dxf
