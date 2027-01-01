#include "GitPrograms.hpp"

#include "Git.hpp"
#include "Translated.hpp"

#include <QDir>

#include <algorithm>
#include <iterator>

namespace pongocad::ui {

QStringList words(const char* text) { return QString::fromLatin1(text).split(QLatin1Char{' '}); }

QStringList partsOf(const QByteArray& output) { return QString::fromUtf8(output).split(QChar{0}, Qt::SkipEmptyParts); }

std::expected<OwnPrograms, QString> ownPrograms(const QString& root, const std::atomic<bool>* stop) {
    const auto listed = askGit({
        .folder = root,
        .arguments = words("config -z --show-scope --get-regexp") << QStringLiteral(R"(^(filter\..*\.(clean|smudge|process)|gpg\..*(program|command))$)"),
        .alsoFine = 1, // there are none
        .stop = stop,
    });
    if (!listed) {
        return std::unexpected{listed.error()};
    }
    OwnPrograms out;
    const auto parts = QString::fromUtf8(*listed).split(QChar{0});
    for (qsizetype i = 0; i + 1 < parts.size(); i += 2) {
        const auto& scope = parts[i];
        if (scope != QStringLiteral("local") && scope != QStringLiteral("worktree")) {
            continue; // chosen by the user for the whole computer
        }
        const auto key = parts[i + 1].section(QLatin1Char{'\n'}, 0, 0);
        out.names << key;
        if (key.startsWith(QStringLiteral("gpg."))) {
            out.signs = true;
            continue;
        }
        if (key.contains(QLatin1Char{'='})) { // "-c" would take it for another setting, and the program would run
            return std::unexpected{tl("The settings of this repository are not safe to use: %1").arg(key)};
        }
        out.without << QStringLiteral("-c") << key + QLatin1Char{'='};
        out.without << QStringLiteral("-c") << key.left(key.lastIndexOf(QLatin1Char{'.'})) + QStringLiteral(".required=false");
    }
    return out;
}

QStringList hooksOf(const QString& root, const QStringList& wanted, const std::atomic<bool>* stop) {
    const auto folder = askGit({.folder = root, .arguments = words("rev-parse --git-path hooks"), .stop = stop});
    if (!folder) {
        return {folder.error()}; // not known, so ask
    }
    const auto name = QString::fromUtf8(*folder).trimmed();
    const QDir hooks{QDir{root}.absoluteFilePath(name)};
#ifdef _WIN32
    if (name.startsWith(QLatin1Char{'/'}) && !hooks.exists()) { // a path of MSYS2 or Cygwin
        return {name};
    }
#endif
    QStringList out;
    std::ranges::copy_if(wanted, std::back_inserter(out), [&](const QString& name) { return hooks.exists(name); });
    return out;
}

QStringList withoutPrograms(const QString& root, const OwnPrograms& programs) {
    const auto nowhere = QDir{root}.filePath(QStringLiteral(".git/no-hooks/none"));
    return programs.without + QStringList{QStringLiteral("-c"), QStringLiteral("core.hooksPath=") + nowhere};
}

std::expected<void, QString> writeFiles(const RepositoryState& state, const QStringList& arguments, bool trusted, const QByteArray& input) {
    const auto programs = ownPrograms(state.root, nullptr);
    if (!programs) {
        return std::unexpected{programs.error()};
    }
    constexpr int kTenMinutes = 600'000; // there may be many large files
    const auto done = askGit({
        .folder = state.root,
        .arguments = words("-c gc.auto=0 -c maintenance.auto=false -c advice.detachedHead=false")
            + (trusted ? QStringList{} : withoutPrograms(state.root, *programs)) + arguments,
        .input = input,
        .inEnglish = true,
        .longest = kTenMinutes,
    });
    return done ? std::expected<void, QString>{} : std::unexpected{done.error()};
}

} // namespace pongocad::ui
