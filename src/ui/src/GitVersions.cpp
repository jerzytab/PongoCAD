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

QString repositoryOf(const QString& path) {
    QDir folder = QFileInfo{path}.absoluteDir();
    while (!folder.exists(QStringLiteral(".git"))) { // a file in worktrees and submodules
        if (!folder.cdUp()) {
            return {};
        }
    }
    return folder.absolutePath();
}

bool canHaveVersions(const QString& path) { return !repositoryOf(path).isEmpty() && !gitProgram().isEmpty(); }

namespace {

std::expected<std::vector<DrawingVersion>, QString> listVersions(const QString& folder, const QStringList& which) {
    const auto last = askGit({
        .folder = folder,
        .arguments = {QStringLiteral("rev-parse"), QStringLiteral("--verify"), QStringLiteral("--quiet"), QStringLiteral("HEAD")},
        .alsoFine = 1,
    });
    if (last && last->isEmpty()) {
        return {}; // a new repository without commits
    }
    const auto listed = askGit({folder,
        QStringList{QStringLiteral("log"), QStringLiteral("-z"), QStringLiteral("--no-color"), QStringLiteral("--no-ext-diff"), QStringLiteral("--no-textconv"),
         QStringLiteral("--no-show-signature"), QStringLiteral("--encoding=UTF-8"), QStringLiteral("--max-count=%1").arg(kMostVersions),
         QStringLiteral("--format=%x1e%H%x1f%ct%x1f%an%x1f%s%x1f%b%x1f")} + which});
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

} // namespace

std::expected<std::vector<DrawingVersion>, QString> drawingVersions(const QString& path) {
    const QFileInfo file{path};
    return listVersions(file.absolutePath(), {
        QStringLiteral("--follow"), QStringLiteral("--diff-filter=d"), QStringLiteral("--name-only"), QStringLiteral("--no-relative"), QStringLiteral("--"), file.fileName()
    });
}

std::expected<std::vector<DrawingVersion>, QString> repositoryVersions(const QString& root) { return listVersions(root, {}); }

std::expected<std::vector<ChangedFile>, QString> filesOfVersion(const QString& root, const QString& commit, const QString& older) {
    const QStringList how{
        QStringLiteral("--name-status"), QStringLiteral("-z"), QStringLiteral("--find-renames"), QStringLiteral("--no-relative"),
        QStringLiteral("--no-color"), QStringLiteral("--no-ext-diff"), QStringLiteral("--no-textconv"),
    };
    // Of a merge, what it brought to the branch.
    const QStringList one{QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("-m"), QStringLiteral("--first-parent"), QStringLiteral("--no-show-signature"), QStringLiteral("--format=")};
    const auto listed = askGit({
        root, older.isEmpty() ? one + how + QStringList{commit, QStringLiteral("--")} : QStringList{QStringLiteral("diff")} + how + QStringList{older, commit, QStringLiteral("--")}
    });
    if (!listed) {
        return std::unexpected{listed.error()};
    }
    std::vector<ChangedFile> out;
    const auto words = listed->split('\0');
    for (qsizetype i = 0; i + 1 < words.size();) {
        const auto status = words[i++].trimmed();
        if (status.isEmpty()) {
            continue;
        }
        const auto next = [&] { return i < words.size() ? QString::fromUtf8(words[i++]) : QString{}; };
        using Kind = ChangedFile::Kind;
        switch (status.front()) {
            case 'A': out.push_back({next(), Kind::New}); break;
            case 'D': out.push_back({next(), Kind::Deleted}); break;
            case 'R': {
                const auto before = next();
                out.push_back({next(), Kind::Changed, before});
                break;
            }
            default: out.push_back({next(), Kind::Changed}); break;
        }
    }
    return out;
}

namespace {

/// `file` as git names it: from the root of the repository, or with "./" from the folder of the drawing.
std::expected<QByteArray, QString> bytesFrom(const QString& path, const QString& commit, const QString& file) {
    QString folder = QFileInfo{path}.absolutePath();
    while (!file.startsWith(QStringLiteral("./")) && !QFileInfo::exists(folder) && folder != QFileInfo{folder}.path()) {
        folder = QFileInfo{folder}.path(); // it may have been deleted since
    }
    auto contents = askGit({
        folder, {QStringLiteral("cat-file"), QStringLiteral("blob"), QStringLiteral("%1:%2").arg(commit, file)}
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

std::expected<LoadedDrawing, QString> loadCommitted(const QString& path, const QString& commit) {
    return loadFrom(path, commit, QStringLiteral("./") + QFileInfo{path}.fileName());
}

std::expected<QByteArray, QString> committedFile(const QString& path, const QString& commit) {
    return bytesFrom(path, commit, QStringLiteral("./") + QFileInfo{path}.fileName());
}

} // namespace pongocad::ui
