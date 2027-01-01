#pragma once

#include <pongocad/ui/DocumentFile.hpp>

#include <QDateTime>
#include <QString>
#include <QStringList>

#include <expected>
#include <vector>

namespace pongocad::ui {

/// The drawing as it once was: in a commit of a git repository or saved in its
/// own history.
struct DrawingVersion {
    QString commit; ///< empty in the history
    QDateTime date;
    QString author;
    QString description; ///< the first line
    QString file;        ///< in the repository; it may have had another name then
    QString saved{};     ///< its mark in the history
    QString more{};      ///< the rest of the description

    bool operator==(const DrawingVersion&) const = default;
};

struct VersionList {
    std::vector<DrawingVersion> versions{}; ///< the latest first
    QStringList troubles{};                 ///< why some could not be read, for the user

    bool operator==(const VersionList&) const = default;
};

/// From git and from the history of the drawing, together; of a script from git alone. Like the next one it
/// may be called in any thread.
[[nodiscard]] VersionList allVersions(const QString& path);
/// `path` is where the drawing is now. Errors are messages for the user.
[[nodiscard]] std::expected<LoadedDrawing, QString> loadAnyVersion(const QString& path, const DrawingVersion& version);

} // namespace pongocad::ui
