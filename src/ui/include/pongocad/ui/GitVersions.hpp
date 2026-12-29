#pragma once

#include <pongocad/ui/DocumentFile.hpp>

#include <QDateTime>
#include <QString>

#include <expected>
#include <vector>

namespace pongocad::ui {

/// The drawing as a commit of a git repository has it.
struct DrawingVersion {
    QString commit;
    QDateTime date;
    QString author;
    QString description; ///< the first line
    QString file;        ///< in the repository; it may have had another name then
};

/// The program git is on this computer and the file lies in a repository.
[[nodiscard]] bool canHaveVersions(const QString& path);

/// The commits that changed the file, the latest first. Empty when git does not
/// follow it. The repository is only read. Errors are messages for the user.
[[nodiscard]] std::expected<std::vector<DrawingVersion>, QString> drawingVersions(const QString& path);

/// `path` is where the drawing is now: what it points at is looked for there.
[[nodiscard]] std::expected<LoadedDrawing, QString> loadVersion(const QString& path, const DrawingVersion& version);

} // namespace pongocad::ui
