#pragma once

#include <QByteArray>
#include <QStringList>

#include <cstdint>
#include <span>
#include <vector>

namespace pongocad::ui {

/// Some lines of a text that two people changed, each starting from the same older one.
struct TextPiece {
    bool clash{false};  ///< both changed these, each in another way
    QStringList mine{}; ///< the lines themselves when there is no clash
    QStringList base{}; ///< of a clash only, like the next ones
    QStringList theirs{};

    bool operator==(const TextPiece&) const = default;
};

/// Changes in lines next to each other are a clash too: they are rarely independent.
[[nodiscard]] std::vector<TextPiece> mergedLines(const QStringList& base, const QStringList& mine, const QStringList& theirs);

enum class KeepLines : std::uint8_t { Mine, Theirs, Both }; ///< both: mine come first

/// `answers` to the clashes in their order; the missing ones are mine.
[[nodiscard]] QStringList linesOf(const std::vector<TextPiece>& pieces, std::span<const KeepLines> answers = {});

/// The lines as a file written like `like`: its encoding, if it has all the letters, and the ends of its lines.
[[nodiscard]] QByteArray writtenLike(const QStringList& lines, const QByteArray& like);

} // namespace pongocad::ui
