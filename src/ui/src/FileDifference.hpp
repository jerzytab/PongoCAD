#pragma once

#include "TextDifference.hpp"

#include <pongocad/core/commands/Compare.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/GitChanges.hpp>

#include <QString>
#include <QStringList>

#include <cstddef>
#include <optional>
#include <vector>

namespace pongocad::ui {

/// How a drawing differs from the one in the last commit.
struct DrawingDifference {
    QString trouble{}; ///< a message for the user; then the rest is empty
    ChangedFile::Kind kind{};
    bool merged{false}; ///< since a merge, and not since the last commit
    core::model::Document before{}; ///< empty when the drawing is new
    core::commands::Comparison comparison{};
    std::size_t objects{0}; ///< now
};

/// The same of the lines of a text.
struct LinesDifference {
    QString trouble{};
    ChangedFile::Kind kind{};
    bool merged{false}; ///< since a merge, and not since the last commit
    QStringList before{};
    QStringList now{};
    std::vector<LineChange> changes{};
};

/// `path` is whole; `since` is the commit from before a merge, empty for the last one; `open` is the file as it is in the program, none when it is not open there. They take a while.
[[nodiscard]] DrawingDifference differenceOfDrawing(
    const QString& path, ChangedFile::Kind kind, std::optional<core::model::Document> open, const QString& since = {}
);
[[nodiscard]] LinesDifference differenceOfLines(const QString& path, ChangedFile::Kind kind, const std::optional<QString>& open, const QString& since = {});

/// In words.
[[nodiscard]] QString summaryOf(const DrawingDifference& difference);
[[nodiscard]] QString summaryOf(const LinesDifference& difference);

} // namespace pongocad::ui
