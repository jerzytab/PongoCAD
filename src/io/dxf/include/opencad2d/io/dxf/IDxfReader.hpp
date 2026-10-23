#pragma once

#include <opencad2d/core/model/Document.hpp>

#include <cstddef>
#include <expected>
#include <filesystem>
#include <string>

namespace opencad2d::io::dxf {

struct DxfError {
    std::string message;
};

struct ImportReport {
    std::size_t importedEntities{0};
    std::size_t skippedEntities{0};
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
