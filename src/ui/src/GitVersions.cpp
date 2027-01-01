#include <pongocad/ui/GitVersions.hpp>

#include "Git.hpp"
#include "Translated.hpp"

#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <optional>
#include <utility>

namespace pongocad::ui {

namespace {

constexpr int kMostVersions = 500;
constexpr QChar kRecord{0x1e};
constexpr QChar kField{0x1f};

bool isCommit(const QString& text) {
    constexpr qsizetype kShortest = 40;
    return text.size() >= kShortest && std::ranges::all_of(text, [](QChar c) { return (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'f'); });
}

/// `last` is the name in the commit after this one.
std::optional<DrawingVersion> readVersion(const QString& record, const QString& last) {
    const auto fields = record.split(kField);
    constexpr qsizetype kFields = 6;
    if (fields.size() != kFields || !isCommit(fields[0])) {
        return std::nullopt;
    }
    QString file = fields[5];
    file.remove(QChar{0}); // ends the description and the name
    if (file.startsWith(QLatin1Char{'\n'})) {
        file.remove(0, 1);
    }
    return DrawingVersion{fields[0], QDateTime::fromSecsSinceEpoch(fields[1].toLongLong()), fields[2], fields[3], file.isEmpty() ? last : file, {}, fields[4].trimmed()};
}

} // namespace

bool canHaveVersions(const QString& path) {
    QDir folder = QFileInfo{path}.absoluteDir();
    while (!folder.exists(QStringLiteral(".git"))) { // a file in worktrees and submodules
        if (!folder.cdUp()) {
            return false;
        }
    }
    return !gitProgram().isEmpty();
}

std::expected<std::vector<DrawingVersion>, QString> drawingVersions(const QString& path) {
    const QFileInfo file{path};
    const auto last = askGit({
        .folder = file.absolutePath(),
        .arguments = {QStringLiteral("rev-parse"), QStringLiteral("--verify"), QStringLiteral("--quiet"), QStringLiteral("HEAD")},
        .alsoFine = 1,
    });
    if (last && last->isEmpty()) {
        return {}; // a new repository without commits
    }
    const auto listed = askGit({file.absolutePath(),
        {QStringLiteral("log"), QStringLiteral("--follow"), QStringLiteral("--diff-filter=d"), QStringLiteral("--name-only"), QStringLiteral("--no-relative"),
         QStringLiteral("-z"), QStringLiteral("--no-color"), QStringLiteral("--no-ext-diff"), QStringLiteral("--no-textconv"),
         QStringLiteral("--no-show-signature"), QStringLiteral("--encoding=UTF-8"), QStringLiteral("--max-count=%1").arg(kMostVersions),
         QStringLiteral("--format=%x1e%H%x1f%ct%x1f%an%x1f%s%x1f%b%x1f"), QStringLiteral("--"), file.fileName()}});
    if (!listed) {
        return std::unexpected{listed.error()};
    }
    std::vector<DrawingVersion> versions;
    for (const auto& record : QString::fromUtf8(*listed).split(kRecord)) {
        if (auto version = readVersion(record, versions.empty() ? QString{} : versions.back().file)) {
            versions.push_back(std::move(*version));
        }
    }
    return versions;
}

namespace {

/// `file` as git names it: from the root of the repository, or with "./" from the folder of the drawing.
std::expected<QByteArray, QString> bytesFrom(const QString& path, const QString& commit, const QString& file) {
    auto contents = askGit({
        QFileInfo{path}.absolutePath(), {QStringLiteral("cat-file"), QStringLiteral("blob"), QStringLiteral("%1:%2").arg(commit, file)}
    });
    if (contents && contents->startsWith("version https://git-lfs.github.com/")) {
        return std::unexpected{tl("Git LFS keeps this version outside the repository, so it cannot be read here.")};
    }
    return contents;
}

std::expected<LoadedDrawing, QString> loadFrom(const QString& path, const QString& commit, const QString& file) {
    const auto contents = bytesFrom(path, commit, file);
    return contents ? loadCopy(*contents, QFileInfo{file}.suffix(), path) : std::unexpected{contents.error()};
}

} // namespace

std::expected<LoadedDrawing, QString> loadVersion(const QString& path, const DrawingVersion& version) {
    return loadFrom(path, version.commit, version.file);
}

std::expected<QByteArray, QString> versionOfFile(const QString& path, const DrawingVersion& version) {
    return bytesFrom(path, version.commit, version.file);
}

std::expected<LoadedDrawing, QString> loadCommitted(const QString& path) {
    return loadFrom(path, QStringLiteral("HEAD"), QStringLiteral("./") + QFileInfo{path}.fileName());
}

std::expected<QByteArray, QString> committedFile(const QString& path) {
    return bytesFrom(path, QStringLiteral("HEAD"), QStringLiteral("./") + QFileInfo{path}.fileName());
}

} // namespace pongocad::ui
