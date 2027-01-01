#pragma once

#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/DrawingVersion.hpp>

#include <QByteArray>
#include <QString>

#include <expected>
#include <vector>

namespace pongocad::ui {

/// The program git is on this computer and the file lies in a repository.
[[nodiscard]] bool canHaveVersions(const QString& path);

/// The commits that changed the file, the latest first. Empty when git does not
/// follow it. The repository is only read. Errors are messages for the user.
[[nodiscard]] std::expected<std::vector<DrawingVersion>, QString> drawingVersions(const QString& path);

/// `path` is where the drawing is now: what it points at is looked for there.
[[nodiscard]] std::expected<LoadedDrawing, QString> loadVersion(const QString& path, const DrawingVersion& version);

/// The same for any file.
[[nodiscard]] std::expected<QByteArray, QString> versionOfFile(const QString& path, const DrawingVersion& version);

/// As it is in the last commit.
[[nodiscard]] std::expected<LoadedDrawing, QString> loadCommitted(const QString& path);
/// The same for any file.
[[nodiscard]] std::expected<QByteArray, QString> committedFile(const QString& path);

} // namespace pongocad::ui
