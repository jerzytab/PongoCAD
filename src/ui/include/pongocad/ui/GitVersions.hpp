#pragma once

#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/DrawingVersion.hpp>
#include <pongocad/ui/GitChanges.hpp>

#include <QByteArray>
#include <QString>

#include <expected>
#include <vector>

namespace pongocad::ui {

/// The folder of the repository that the file lies in; empty when there is none.
[[nodiscard]] QString repositoryOf(const QString& path);

/// The program git is on this computer and the file lies in a repository.
[[nodiscard]] bool canHaveVersions(const QString& path);

/// The commits that changed the file, the latest first. Empty when git does not
/// follow it. The repository is only read. Errors are messages for the user.
[[nodiscard]] std::expected<std::vector<DrawingVersion>, QString> drawingVersions(const QString& path);

/// All commits of the current branch, the latest first. They have no `file`.
[[nodiscard]] std::expected<std::vector<DrawingVersion>, QString> repositoryVersions(const QString& root);
/// What a commit changed, or what has changed from `older` to it.
[[nodiscard]] std::expected<std::vector<ChangedFile>, QString> filesOfVersion(const QString& root, const QString& commit, const QString& older = {});

/// `path` is where the drawing is now: what it points at is looked for there.
[[nodiscard]] std::expected<LoadedDrawing, QString> loadVersion(const QString& path, const DrawingVersion& version);

/// The same for any file.
[[nodiscard]] std::expected<QByteArray, QString> versionOfFile(const QString& path, const DrawingVersion& version);

/// As it is in the last commit, or in another one.
[[nodiscard]] std::expected<LoadedDrawing, QString> loadCommitted(const QString& path, const QString& commit = QStringLiteral("HEAD"));
/// The same for any file.
[[nodiscard]] std::expected<QByteArray, QString> committedFile(const QString& path, const QString& commit = QStringLiteral("HEAD"));

} // namespace pongocad::ui
