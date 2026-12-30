#pragma once

#include <pongocad/core/model/Document.hpp>

#include <QString>
#include <QStringList>

#include <expected>
#include <filesystem>

namespace pongocad::ui {

/// Saves a copy as a DWG of AutoCAD 2004 with LibreDWG and reads it back. Gives what the copy lacks or has too much
/// of, for the user: empty when all is there. A copy that cannot be read back is not saved, and `path` stays as it was.
[[nodiscard]] std::expected<QStringList, QString> saveDwgCopy(const core::model::Document& document, const std::filesystem::path& path);

} // namespace pongocad::ui
