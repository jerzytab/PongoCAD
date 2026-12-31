#pragma once

#include <pongocad/core/model/Document.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

namespace pongocad::io::native {

/// Bumped on every incompatible change of the JSON layout. A drawing is written
/// with the oldest version that can hold it (from 14 on). Files with a newer
/// version are rejected instead of being half-read.
inline constexpr std::uint32_t kCurrentSchemaVersion = 67;
inline constexpr std::string_view kFormatName = "pongocad-drawing";
inline constexpr std::string_view kFileExtension = ".pongo";
/// From before the program was called PongoCAD; only read (ADR 0130).
inline constexpr std::string_view kOldFormatName = "microcad-drawing";
inline constexpr std::string_view kOldFileExtension = ".mcad";

struct NativeError {
    std::string message;
};

/// The whole document as UTF-8 JSON: layers, entities (ids kept), active
/// layer and colour. Numbers are written with round-trip precision. Of a
/// reference (see References.hpp) only the path of its file is written, also
/// as seen from `folder`, so that both can be moved together.
[[nodiscard]] std::string serialize(const core::model::Document& document, const std::filesystem::path& folder = {});

/// References have no contents yet. The file next to `folder` comes first.
[[nodiscard]] std::expected<core::model::Document, NativeError> deserialize(
    std::string_view json, const std::filesystem::path& folder = {}
);

/// Writes atomically: an existing file is replaced only after the new content
/// has been written completely.
/// Compressed JSON. `folder` is where the drawing belongs, when the file is
/// only a copy of it.
[[nodiscard]] std::expected<void, NativeError> saveFile(
    const core::model::Document& document,
    const std::filesystem::path& filePath,
    const std::filesystem::path& folder = {}
);

/// Also reads the plain JSON of older files. `folder` is where the drawing
/// belongs, when the file is only a copy of it.
[[nodiscard]] std::expected<core::model::Document, NativeError> loadFile(
    const std::filesystem::path& filePath, const std::filesystem::path& folder = {}
);

} // namespace pongocad::io::native
