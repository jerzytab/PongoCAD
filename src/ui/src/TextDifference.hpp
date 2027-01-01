#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <expected>
#include <utility>
#include <vector>

namespace pongocad::ui {

/// `removed` lines from `before` on gave way to `added` lines from `now` on. Lines count from 0.
struct LineChange {
    int before{0};
    int removed{0};
    int now{0};
    int added{0};

    bool operator==(const LineChange&) const = default;
};

/// The fewest lines taken out and put in that make `now` of `before`. Of texts that have little in common it tells only
/// where they begin and end to differ.
[[nodiscard]] std::vector<LineChange> differentLines(const QStringList& before, const QStringList& now);

struct DecodedText {
    QString text{};
    bool utf8{true};
};
/// Files of AutoCAD are often in the old encoding of Windows.
[[nodiscard]] DecodedText decodedText(const QByteArray& bytes);

/// Whatever ends them.
[[nodiscard]] QStringList linesOf(QString text);

/// Of a larger file the changes are not shown.
inline constexpr qint64 kLargestShown = 5'000'000;
/// The error is a message for the user.
[[nodiscard]] std::expected<QStringList, QString> shownLines(const QByteArray& bytes);
struct LineCount {
    int added{0};
    int removed{0};
};
[[nodiscard]] LineCount countLines(const std::vector<LineChange>& changes);

} // namespace pongocad::ui
