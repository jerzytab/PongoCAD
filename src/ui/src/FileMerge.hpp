#pragma once

#include "TextMerge.hpp"

#include <pongocad/io/native/DrawingMerge.hpp>

#include <QByteArray>
#include <QDateTime>
#include <QString>

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <vector>

namespace pongocad::ui {

using Keep = io::native::Keep;

/// A file as one of the branches has it.
struct FileOfSide {
    QByteArray mode{}; ///< as git writes it; empty when the file is not there
    QByteArray blob{};
    QByteArray contents{};
    QString author{}; ///< of the last change, where one has to be chosen
    QDateTime date{};

    [[nodiscard]] bool exists() const noexcept { return !mode.isEmpty(); }
};

/// A file that both branches have changed, each in its own way.
struct FileMerge {
    enum class Kind { Drawing, Lines, Whole };

    QString name{}; ///< from the root of the repository
    Kind kind{Kind::Whole};
    FileOfSide base{};
    FileOfSide mine{};
    FileOfSide theirs{};
    std::optional<io::native::DrawingMerge> drawing{};
    std::vector<TextPiece> lines{};
    QString trouble{}; ///< why a drawing has to be chosen whole

    [[nodiscard]] std::size_t questions() const;
    /// Whether both versions of what the question is about may stay.
    [[nodiscard]] bool canKeepBoth(std::size_t question) const;
};

/// Merges what can be merged; otherwise one of the two has to be chosen. `path` is whole. Takes a while.
void mergeContents(FileMerge& file, const QString& path);
/// The merged file, nothing when it is to be deleted. The missing answers are mine. Errors are messages for the user.
[[nodiscard]] std::expected<std::optional<QByteArray>, QString> mergedFile(const FileMerge& file, const QString& path, std::span<const Keep> answers);
/// The lines after merging, of Kind::Lines.
[[nodiscard]] QStringList mergedLines(const FileMerge& file, std::span<const Keep> answers);

/// What a question is about, in words.
[[nodiscard]] QString questionOf(const FileMerge& file, std::size_t question);

} // namespace pongocad::ui
