#pragma once

#include <QDateTime>
#include <QString>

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
};

} // namespace pongocad::ui
