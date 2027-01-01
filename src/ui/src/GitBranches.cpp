#include <pongocad/ui/GitBranches.hpp>

#include "Git.hpp"
#include "GitPrograms.hpp"
#include "Translated.hpp"

#include <QRegularExpression>

#include <algorithm>

namespace pongocad::ui {

namespace {

using Done = std::expected<void, QString>;

/// Git with a command that writes files.
Done run(const RepositoryState& state, const QStringList& arguments, bool trusted, const QByteArray& input = {}) {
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
    return done ? Done{} : std::unexpected{done.error()};
}

/// The files that git names when it does not want to write over them.
QString inTheWay(const QString& trouble) {
    if (!trouble.contains(QStringLiteral("would be overwritten"))) {
        return {};
    }
    static const QRegularExpression kName{QStringLiteral(R"(^\t(.+)$)"), QRegularExpression::MultilineOption};
    QStringList names;
    for (const auto& match : kName.globalMatch(trouble)) {
        names << match.captured(1).trimmed();
    }
    return names.join(QStringLiteral(", "));
}

} // namespace

bool needsPrograms(const RepositoryState& state) {
    return std::ranges::any_of(state.runs, [](const QString& name) { return name.startsWith(QStringLiteral("filter.")); });
}

Done switchBranch(const RepositoryState& state, const QString& name, bool trusted) {
    auto arguments = words("switch --quiet --no-guess --no-recurse-submodules");
    if (state.branches.contains(name)) {
        arguments << name;
    } else {
        arguments << QStringLiteral("--track") << QStringLiteral("--create") << name.section(QLatin1Char{'/'}, 1) << QStringLiteral("refs/remotes/") + name;
    }
    const auto done = run(state, arguments, trusted);
    if (done) {
        return {};
    }
    const auto files = inTheWay(done.error());
    return files.isEmpty() ? done : std::unexpected{tl("The other branch has these files different, and your changes in them would be lost. Commit them or roll them back first: %1").arg(files)};
}

QString troubleWithBranch(const RepositoryState& state, const QString& name) {
    if (state.branches.contains(name)) {
        return tl("There is such a branch already.");
    }
    const bool good = !name.startsWith(QLatin1Char{'-'}) && name != QStringLiteral("HEAD")
        && askGit({.folder = state.root, .arguments = words("check-ref-format") << QStringLiteral("refs/heads/") + name}).has_value();
    return good ? QString{} : tl("A name of a branch has no spaces and none of these: ~ ^ : ? * [ \\. Examples: ground-floor, variant/2.");
}

Done createBranch(const RepositoryState& state, const QString& name, bool trusted) {
    if (const auto trouble = troubleWithBranch(state, name); !trouble.isEmpty()) {
        return std::unexpected{trouble};
    }
    return run(state, words("switch --quiet --no-track --create") << name, trusted);
}

Done rollBack(const RepositoryState& state, const std::vector<ChangedFile>& files, bool trusted) {
    QByteArray names;
    for (const auto& file : files) {
        if (file.kind != ChangedFile::Kind::New && file.kind != ChangedFile::Kind::Unsaved) {
            names += file.name.toUtf8() + '\0';
        }
    }
    if (names.isEmpty()) {
        return {};
    }
    return run(state, words("restore --quiet --source=HEAD --staged --worktree --no-recurse-submodules --pathspec-from-file=- --pathspec-file-nul"), trusted, names);
}

} // namespace pongocad::ui
