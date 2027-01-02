#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/DocumentFile.hpp>

#include <QString>

#include <expected>
#include <filesystem>

namespace pongocad::ui {

/// Saves the drawing as a DWG of AutoCAD 2004 with LibreDWG and reads it back. One that cannot be read back is not saved,
/// and `path` stays as it was. A DWG that PongoCAD has not written is first copied beside itself: it may hold more.
/// Once `work` is cancelled nothing is written.
[[nodiscard]] std::expected<SavedDwg, QString> saveDwg(const core::model::Document& document, const std::filesystem::path& path, LongWork* work = nullptr);

/// Whether the file is as PongoCAD has written it on this computer.
[[nodiscard]] bool isOwnDwg(const std::filesystem::path& path);

} // namespace pongocad::ui
