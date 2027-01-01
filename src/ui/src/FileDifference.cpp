#include "FileDifference.hpp"

#include "DifferenceList.hpp"
#include "Translated.hpp"

#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/GitVersions.hpp>

#include <QFile>

#include <expected>
#include <utility>

namespace pongocad::ui {

using Kind = ChangedFile::Kind;

namespace {

QString commitOr(const QString& since) { return since.isEmpty() ? QStringLiteral("HEAD") : since; }

} // namespace

DrawingDifference differenceOfDrawing(const QString& path, Kind kind, std::optional<core::model::Document> open, const QString& since) {
    DrawingDifference out{.kind = kind, .merged = !since.isEmpty()};
    std::expected<LoadedDrawing, QString> now;
    if (kind != Kind::Deleted) {
        now = open ? std::expected<LoadedDrawing, QString>{LoadedDrawing{.document = std::move(*open)}} : loadDrawing(toPath(path));
    }
    auto then = kind == Kind::New ? std::expected<LoadedDrawing, QString>{} : loadCommitted(path, commitOr(since));
    if (!now || !then) {
        out.trouble = now ? then.error() : now.error();
        return out;
    }
    out.objects = now->document.entityCount();
    out.before = std::move(then->document);
    out.comparison = core::commands::compareDrawings(out.before, now->document);
    return out;
}

LinesDifference differenceOfLines(const QString& path, Kind kind, const std::optional<QString>& open, const QString& since) {
    LinesDifference out{.kind = kind, .merged = !since.isEmpty()};
    const auto take = [&](const std::expected<QByteArray, QString>& bytes, QStringList& lines) {
        auto read = bytes.and_then(shownLines);
        if (read) {
            lines = std::move(*read);
        } else {
            out.trouble = read.error();
        }
    };
    if (open) {
        out.now = linesOf(*open);
    } else if (kind != Kind::Deleted) {
        QFile file{path};
        const bool opened = file.open(QIODevice::ReadOnly);
        take(opened ? std::expected<QByteArray, QString>{file.read(kLargestShown + 1)} : std::unexpected{file.errorString()}, out.now);
    }
    if (kind != Kind::New) {
        take(committedFile(path, commitOr(since)), out.before);
    }
    if (out.trouble.isEmpty()) {
        out.changes = differentLines(out.before, out.now);
    }
    return out;
}

QString summaryOf(const DrawingDifference& difference) {
    if (!difference.trouble.isEmpty()) {
        return difference.trouble;
    }
    if (difference.kind == Kind::New) {
        return tl("A new drawing. Objects: %1").arg(difference.objects);
    }
    if (difference.kind == Kind::Deleted) {
        return tl("This drawing was deleted.");
    }
    const auto count = difference.comparison.changes.size();
    if (difference.merged) {
        QStringList lines{tl("Changed objects: %1").arg(count)};
        lines << otherDifferences(difference.comparison);
        return lines.join(QLatin1Char{'\n'});
    }
    QStringList lines{count == 0 ? tl("No objects have changed since the last commit.") : tl("Changes since the last commit: %1").arg(count)};
    lines << otherDifferences(difference.comparison);
    return lines.join(QLatin1Char{'\n'});
}

QString summaryOf(const LinesDifference& difference) {
    if (!difference.trouble.isEmpty()) {
        return difference.trouble;
    }
    const auto [added, removed] = countLines(difference.changes);
    return difference.changes.empty() && !difference.merged ? tl("No lines have changed since the last commit.") : tl("Lines added: %1, removed: %2").arg(added).arg(removed);
}

} // namespace pongocad::ui
