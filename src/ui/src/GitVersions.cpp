#include <pongocad/ui/GitVersions.hpp>

#include "Translated.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <algorithm>
#include <optional>
#include <utility>

namespace pongocad::ui {

namespace {

constexpr int kMostVersions = 500;
constexpr QChar kRecord{0x1e};
constexpr QChar kField{0x1f};

QString gitProgram() {
    const QString name = QStringLiteral("git");
    QString found = QStandardPaths::findExecutable(name);
#ifdef _WIN32
    if (found.isEmpty()) { // its installer may leave PATH alone
        const auto folder = [](const char* variable, const char* rest) { return qEnvironmentVariable(variable) + QLatin1String{rest}; };
        found = QStandardPaths::findExecutable(name, {folder("ProgramFiles", "/Git/cmd"), folder("LOCALAPPDATA", "/Programs/Git/cmd")});
    }
#endif
    return found;
}

/// The repository may come from anybody, so nothing its settings name is run:
/// no pager, signature check, file watcher nor download of what is missing.
std::expected<QByteArray, QString> askGit(const QString& folder, const QStringList& arguments) {
    QProcess git;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    environment.insert(QStringLiteral("GIT_NO_LAZY_FETCH"), QStringLiteral("1"));
    environment.insert(QStringLiteral("GIT_ALLOW_PROTOCOL"), QStringLiteral("no-protocol"));
    git.setProcessEnvironment(environment);
    git.setWorkingDirectory(folder);
    const QStringList safely{
        QStringLiteral("--no-pager"), QStringLiteral("--no-optional-locks"), QStringLiteral("--literal-pathspecs"),
        QStringLiteral("-c"), QStringLiteral("core.fsmonitor=false")
    };
    git.start(gitProgram(), safely + arguments, QIODevice::ReadOnly);
    constexpr int kLongest = 60'000;
    if (!git.waitForFinished(kLongest)) {
        const bool started = git.error() != QProcess::FailedToStart;
        git.kill();
        git.waitForFinished();
        return std::unexpected{started ? tl("Git has not answered for a minute.") : tl("Git could not be started: %1").arg(git.errorString())};
    }
    if (git.exitStatus() != QProcess::NormalExit || git.exitCode() != 0) {
        return std::unexpected{tl("Git has reported: %1").arg(QString::fromUtf8(git.readAllStandardError()).trimmed())};
    }
    return git.readAllStandardOutput();
}

bool isCommit(const QString& text) {
    constexpr qsizetype kShortest = 40;
    return text.size() >= kShortest && std::ranges::all_of(text, [](QChar c) { return (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'f'); });
}

/// `last` is the name in the commit after this one.
std::optional<DrawingVersion> readVersion(const QString& record, const QString& last) {
    const auto fields = record.split(kField);
    constexpr qsizetype kFields = 5;
    if (fields.size() != kFields || !isCommit(fields[0])) {
        return std::nullopt;
    }
    QString file = fields[4];
    file.remove(QChar{0}); // ends the description and the name
    if (file.startsWith(QLatin1Char{'\n'})) {
        file.remove(0, 1);
    }
    return DrawingVersion{fields[0], QDateTime::fromSecsSinceEpoch(fields[1].toLongLong()), fields[2], fields[3], file.isEmpty() ? last : file};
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
    const auto listed = askGit(
        file.absolutePath(),
        {QStringLiteral("log"), QStringLiteral("--follow"), QStringLiteral("--diff-filter=d"), QStringLiteral("--name-only"), QStringLiteral("--no-relative"),
         QStringLiteral("-z"), QStringLiteral("--no-color"), QStringLiteral("--no-ext-diff"), QStringLiteral("--no-textconv"),
         QStringLiteral("--no-show-signature"), QStringLiteral("--encoding=UTF-8"), QStringLiteral("--max-count=%1").arg(kMostVersions),
         QStringLiteral("--format=%x1e%H%x1f%ct%x1f%an%x1f%s%x1f"), QStringLiteral("--"), file.fileName()}
    );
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

std::expected<LoadedDrawing, QString> loadVersion(const QString& path, const DrawingVersion& version) {
    const QFileInfo now{path};
    const auto contents = askGit(
        now.absolutePath(), {QStringLiteral("cat-file"), QStringLiteral("blob"), QStringLiteral("%1:%2").arg(version.commit, version.file)}
    );
    if (!contents) {
        return std::unexpected{contents.error()};
    }
    if (contents->startsWith("version https://git-lfs.github.com/")) {
        return std::unexpected{tl("Git LFS keeps this version outside the repository, so it cannot be read here.")};
    }
    const QTemporaryDir folder;
    QFile file{folder.filePath(QStringLiteral("version.") + QFileInfo{version.file}.suffix())};
    if (!folder.isValid() || !file.open(QIODevice::WriteOnly) || file.write(*contents) != contents->size()) {
        return std::unexpected{tl("The version could not be written to a temporary file.")};
    }
    file.close();
    return loadDrawing(toPath(file.fileName()), toPath(now.absoluteFilePath()));
}

} // namespace pongocad::ui
