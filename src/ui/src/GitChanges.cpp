#include <pongocad/ui/GitChanges.hpp>

#include "Git.hpp"
#include "GitPrograms.hpp"
#include "Translated.hpp"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTemporaryFile>

#include <algorithm>
#include <array>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <utility>

namespace pongocad::ui {

namespace {

using Kind = ChangedFile::Kind;

const auto kSignsOff = QStringLiteral("pongocad.signoff"); ///< a setting of git

bool isOnNetwork(const QString& address) {
    static const QRegularExpression kNetwork{QStringLiteral(R"(^(https?://|ssh://|\w[\w.-]*@\w[\w.-]*:)[^\s-])"), QRegularExpression::CaseInsensitiveOption};
    return kNetwork.match(address).hasMatch();
}

/// Settings of the repository itself that name programs run with talking to a server.
QStringList serverPrograms(const QString& root, const std::atomic<bool>* stop) {
    const auto listed = askGit({
        .folder = root,
        .arguments = words("config -z --show-scope --name-only --get-regexp")
            << QStringLiteral(R"(^(core\.(sshcommand|askpass|gitproxy|alternaterefscommand)|credential\.(.*\.)?helper|remote\..*\.(receivepack|uploadpack|vcs)|gpg\..*(program|command))$)"),
        .alsoFine = 1, // there are none
        .stop = stop,
    });
    if (!listed) {
        return {listed.error()}; // not known, so ask
    }
    QStringList out;
    const auto parts = QString::fromUtf8(*listed).split(QChar{0});
    for (qsizetype i = 0; i + 1 < parts.size(); i += 2) {
        if (parts[i] == QStringLiteral("local") || parts[i] == QStringLiteral("worktree")) {
            out << parts[i + 1];
        }
    }
    return out;
}

/// What git has said about a server, after words on what to do when that is known. Empty stays empty.
QString explained(const QString& trouble) {
    const auto says = [&](std::initializer_list<const char*> some) {
        return std::ranges::any_of(some, [&](const char* text) { return trouble.contains(QLatin1String{text}, Qt::CaseInsensitive); });
    };
    QString help;
    if (says({"host key verification failed"})) {
        help = tl("This computer does not know the server yet. Connect with it once in a terminal, with ssh, and confirm its key. An address with https:// does not need that.");
    } else if (says({"GH007", "would publish a private email"})) {
        help = tl("GitHub does not want to show your private e-mail address, which is in the commits. Its page Settings, Emails has another address for commits, or lets you allow this one.");
    } else if (says({"GH001", "file size limit"})) {
        help = tl("The server does not take files this large. Such a file has to be left out of the commits.");
    } else if (says({"protected branch", "GH006", "GH013"})) {
        help = tl("The server does not let you push to this branch. Make another branch and push that one.");
    } else if (says({"authentication failed", "could not read username", "could not read password", "permission denied", "returned error: 401", "returned error: 403", "access denied", "write access"})) {
        help = tl("The server did not let you in. Try again and log in with an account that may use this repository. When no window for logging in opens, git needs an SSH key or a program that keeps passwords. GitHub takes a token instead of the password.");
    } else if (says({"not found", "does not exist", "does not appear to be a git repository"})) {
        help = tl("The server does not know this repository. Check the address. A private one looks the same when your account may not see it.");
    } else if (says({"could not resolve", "failed to connect", "couldn't connect", "connection timed out", "connection refused", "network is unreachable"})) {
        help = tl("The server could not be reached. Check the connection with the internet and the address.");
    }
    return help.isEmpty() ? trouble : help + QLatin1Char{'\n'} + trouble;
}

/// Where the current branch goes and how much of it is not there yet.
void readServer(RepositoryState& state, const std::atomic<bool>* stop) {
    const auto ask = [&](const QStringList& arguments) {
        const auto answer = askGit({.folder = state.root, .arguments = arguments, .stop = stop});
        return answer ? QString::fromUtf8(*answer).trimmed() : QString{};
    };
    const auto servers = ask(words("remote")).split(QLatin1Char{'\n'}, Qt::SkipEmptyParts);
    const auto follows = ask(words("for-each-ref --format=%(upstream:remotename)|%(upstream:remoteref)") << QStringLiteral("refs/heads/") + state.branch);
    const auto followed = follows.section(QLatin1Char{'|'}, 0, 0);
    if (servers.contains(followed)) { // "." is a branch of this repository
        state.server = followed;
        state.serverBranch = follows.section(QLatin1Char{'|'}, 1);
    } else if (!servers.isEmpty()) {
        const auto usual = QStringLiteral("origin");
        state.server = servers.contains(usual) ? usual : servers.front();
    }
    if (state.server.isEmpty()) {
        return;
    }
    const auto name = state.serverBranch.isEmpty() ? state.branch : state.serverBranch.mid(QStringLiteral("refs/heads/").size());
    state.upstream = state.server + QLatin1Char{'/'} + name;
    if (state.hasCommits) {
        state.waiting = ask(words("rev-list --count") << QStringLiteral("HEAD..refs/remotes/") + state.upstream << QStringLiteral("--")).toInt(); // none when it was never seen
        // Without a branch there, what is in none of its branches.
        const auto followedHere = ask(words("for-each-ref --format=%(upstream)") << QStringLiteral("refs/heads/") + state.branch);
        const auto known = !state.serverBranch.isEmpty() && !followedHere.isEmpty() ? ask(words("rev-list --count") << followedHere + QStringLiteral("..HEAD") << QStringLiteral("--")) : QString{};
        state.unsent = (known.isEmpty() ? ask(words("rev-list --count HEAD --not") << QStringLiteral("--remotes=") + state.server) : known).toInt();
    }
    state.serverRuns = hooksOf(state.root, {QStringLiteral("pre-push"), QStringLiteral("reference-transaction")}, stop) + serverPrograms(state.root, stop);
    auto addresses = ask(words("remote get-url --push --all") << state.server).split(QLatin1Char{'\n'})
        + ask(words("remote get-url --all") << state.server).split(QLatin1Char{'\n'});
    addresses.removeDuplicates();
    for (const auto& address : addresses) { // an empty one is not known, so ask
        if (!isOnNetwork(address)) {
            state.serverRuns << (address.isEmpty() ? state.server : address);
        }
    }
}

void readBranches(RepositoryState& state, const std::atomic<bool>* stop) {
    const auto listed = askGit({.folder = state.root, .arguments = words("for-each-ref --format=%(refname) refs/heads refs/remotes"), .stop = stop});
    if (!listed) {
        return;
    }
    const auto here = QStringLiteral("refs/heads/");
    const auto there = QStringLiteral("refs/remotes/");
    QStringList onServer;
    for (const auto& name : QString::fromUtf8(*listed).split(QLatin1Char{'\n'}, Qt::SkipEmptyParts)) {
        if (name.startsWith(here)) {
            state.branches << name.sliced(here.size());
        } else if (!name.endsWith(QStringLiteral("/HEAD"))) { // that one only points at another
            onServer << name.sliced(there.size());
        }
    }
    std::ranges::copy_if(onServer, std::back_inserter(state.serverBranches), [&](const QString& name) {
        return !state.branches.contains(name.section(QLatin1Char{'/'}, 1));
    });
}

void readLastMerge(RepositoryState& state, const std::atomic<bool>* stop) {
    const auto ask = [&](const QStringList& arguments, int alsoFine) {
        const auto answer = askGit({.folder = state.root, .arguments = arguments, .alsoFine = alsoFine, .stop = stop});
        return answer ? QString::fromUtf8(*answer).trimmed() : QString{};
    };
    const auto branch = QStringLiteral("refs/heads/") + state.branch;
    if (!state.hasCommits || !ask(words("log -g -1 --no-show-signature --format=%gs") << branch << QStringLiteral("--"), 0).startsWith(QStringLiteral("merge "))) {
        return;
    }
    const auto before = ask(words("log -g -2 --no-show-signature --format=%H") << branch << QStringLiteral("--"), 0).section(QLatin1Char{'\n'}, 1, 1);
    const bool sent = !state.serverBranch.isEmpty() && state.unsent == 0;
    state.beforeMerge = sent ? QString{} : before;
}

/// One entry of `git status --porcelain=v2`, a header or a file.
void readEntry(const QString& entry, RepositoryState& state) {
    const auto fieldsBefore = [&]() -> int { // the name may have spaces
        switch (entry.front().toLatin1()) {
            case '1': return 8;
            case 'u': return 10;
            default: return 1;
        }
    }();
    const auto rest = entry.section(QLatin1Char{' '}, fieldsBefore);
    if (entry.startsWith(QStringLiteral("# branch.oid "))) {
        state.hasCommits = !entry.endsWith(QStringLiteral("(initial)"));
    } else if (entry.startsWith(QStringLiteral("# branch.head "))) {
        state.branch = entry.section(QLatin1Char{' '}, 2);
    } else if (entry.startsWith(QLatin1Char{'?'})) {
        state.files.push_back({rest, Kind::New});
    } else if (entry.startsWith(QLatin1Char{'u'})) {
        state.merging = true;
    } else if (entry.startsWith(QLatin1Char{'1'})) {
        const auto what = entry.section(QLatin1Char{' '}, 1, 1); // in the index and on the disk
        const bool deleted = what.contains(QLatin1Char{'D'}) && !QFileInfo::exists(QDir{state.root}.filePath(rest));
        state.files.push_back({rest, deleted ? Kind::Deleted : what.contains(QLatin1Char{'A'}) ? Kind::New : Kind::Changed});
    }
}

/// Those of `unsaved` that git follows.
std::vector<ChangedFile> onlyInProgram(const RepositoryState& state, const QStringList& unsaved, const std::atomic<bool>* stop) {
    const QDir root{state.root};
    QStringList names;
    for (const auto& path : unsaved) {
        const auto name = root.relativeFilePath(QFileInfo{path}.canonicalFilePath());
        if (!name.startsWith(QStringLiteral("..")) && !QDir::isAbsolutePath(name) && !std::ranges::contains(state.files, name, &ChangedFile::name)) {
            names << name;
        }
    }
    std::vector<ChangedFile> out;
    if (names.isEmpty()) {
        return out;
    }
    const auto known = askGit({.folder = state.root, .arguments = words("ls-files -z --full-name --") + names, .stop = stop});
    if (known) {
        for (const auto& name : partsOf(*known)) {
            out.push_back({name, Kind::Unsaved});
        }
    }
    return out;
}

} // namespace

bool hasGit() { return !gitProgram().isEmpty(); }

std::expected<RepositoryState, QString> readRepository(
    const QString& path, const QStringList& unsaved, bool trusted, const std::atomic<bool>* stop
) {
    // The way up and not the whole path: git of MSYS2 and Cygwin writes those as "/c/...".
    const auto folder = QDir{QFileInfo{path}.absolutePath()}.canonicalPath();
    const auto up = askGit({.folder = folder, .arguments = words("rev-parse --show-cdup"), .stop = stop});
    if (!up) {
        return std::unexpected{up.error()};
    }
    RepositoryState state{.root = QDir::cleanPath(folder + QLatin1Char{'/'} + QString::fromUtf8(*up).trimmed())};
    const auto programs = ownPrograms(state.root, stop);
    if (!programs) {
        return std::unexpected{programs.error()};
    }
    // Filters are run even to see whether a file has changed.
    const auto listed = askGit({
        .folder = state.root,
        .arguments = (trusted ? QStringList{} : programs->without)
            + words("status --porcelain=v2 -z --branch --no-renames --untracked-files=all --ignore-submodules=all"),
        .stop = stop,
    });
    if (!listed) {
        return std::unexpected{listed.error()};
    }
    for (const auto& entry : partsOf(*listed)) {
        readEntry(entry, state);
    }
    const auto merge = askGit({.folder = state.root, .arguments = words("rev-parse --git-path MERGE_HEAD"), .stop = stop});
    state.merging = state.merging || (merge && QFileInfo::exists(QDir{state.root}.absoluteFilePath(QString::fromUtf8(*merge).trimmed())));
    for (auto& file : onlyInProgram(state, unsaved, stop)) {
        state.files.push_back(std::move(file));
    }
    std::ranges::sort(state.files, {}, &ChangedFile::name);
    state.runs = hooksOf(
        state.root, words("pre-commit prepare-commit-msg commit-msg post-commit post-index-change reference-transaction pre-auto-gc post-rewrite post-checkout post-merge"), stop
    ) + programs->names;
    readServer(state, stop);
    readBranches(state, stop);
    readLastMerge(state, stop);
    const auto signsOff = askGit({.folder = state.root, .arguments = words("config --type=bool --get") << kSignsOff, .alsoFine = 1, .stop = stop});
    state.signsOff = signsOff && signsOff->trimmed() == "true";
    return state;
}

std::expected<void, QString> commitFiles(
    const RepositoryState& state, const std::vector<ChangedFile>& files, const QString& description, bool trusted
) {
    QTemporaryFile text; // the names of files take the input
    if (!text.open() || text.write(description.toUtf8()) < 0 || !text.flush()) {
        return std::unexpected{tl("The description of the commit could not be written to a temporary file.")};
    }
    text.close();
    const auto programs = ownPrograms(state.root, nullptr);
    if (!programs) {
        return std::unexpected{programs.error()};
    }
    QStringList before = words("-c gc.auto=0 -c maintenance.auto=false");
    if (!trusted) {
        before << withoutPrograms(state.root, *programs);
    }
    const auto namesOf = [&](auto wanted) {
        QByteArray names;
        for (const auto& file : files) {
            if (wanted(file)) {
                names += file.name.toUtf8() + '\0';
            }
        }
        return names;
    };
    const auto run = [&](const QStringList& arguments, const QByteArray& names) {
        constexpr int kTenMinutes = 600'000; // the user may be asked for a signature, and hooks take their time
        return askGit({
            .folder = state.root,
            .arguments = before + arguments + words("--pathspec-from-file=- --pathspec-file-nul"),
            .input = names,
            .longest = kTenMinutes,
        });
    };
    if (const auto fresh = namesOf([](const ChangedFile& file) { return file.kind == Kind::New; }); !fresh.isEmpty()) {
        if (const auto added = run(words("add --intent-to-add"), fresh); !added) {
            return std::unexpected{added.error()};
        }
    }
    auto arguments = words("commit --quiet --only --cleanup=whitespace") << QStringLiteral("--file=") + text.fileName();
    if (!trusted && programs->signs) {
        arguments << QStringLiteral("--no-gpg-sign");
    }
    if (state.signsOff) {
        arguments << QStringLiteral("--signoff");
    }
    const auto done = run(arguments, namesOf([](const ChangedFile&) { return true; }));
    return done ? std::expected<void, QString>{} : std::unexpected{done.error()};
}

std::vector<ChangedFile> tooLargeForServers(const RepositoryState& state, const std::vector<ChangedFile>& files, bool trusted) {
    constexpr qint64 kLargest = 100 * 1024 * 1024;
    std::vector<ChangedFile> out;
    std::ranges::copy_if(files, std::back_inserter(out), [&](const ChangedFile& file) {
        const QFileInfo info{QDir{state.root}.filePath(file.name)};
        return file.kind != Kind::Deleted && info.isFile() && info.size() > kLargest;
    });
    if (out.empty() || !trusted) { // Git LFS is a program of the repository, which then does not run
        return out;
    }
    QByteArray names;
    for (const auto& file : out) {
        names += file.name.toUtf8() + '\0';
    }
    const auto told = askGit({.folder = state.root, .arguments = words("check-attr -z --stdin filter"), .input = names});
    const auto parts = told ? told->split('\0') : QList<QByteArray>{};
    for (qsizetype i = 0; i + 2 < parts.size(); i += 3) { // the file, "filter", the value
        if (parts[i + 2] == "lfs") {
            std::erase_if(out, [&](const ChangedFile& file) { return file.name.toUtf8() == parts[i]; });
        }
    }
    return out;
}

std::expected<void, QString> setSignsOff(const QString& root, bool on) {
    const auto done = askGit({.folder = root, .arguments = words("config --local") << kSignsOff << (on ? QStringLiteral("true") : QStringLiteral("false"))});
    return done ? std::expected<void, QString>{} : std::unexpected{done.error()};
}

std::expected<void, SendingTrouble> sendCommits(const RepositoryState& state, const std::atomic<bool>* stop) {
    const auto here = QStringLiteral("refs/heads/") + state.branch;
    auto arguments = words("push --quiet --no-follow-tags --recurse-submodules=no");
    if (state.serverBranch.isEmpty()) {
        arguments << QStringLiteral("--set-upstream");
    }
    arguments << QStringLiteral("--") << state.server << here + QLatin1Char{':'} + (state.serverBranch.isEmpty() ? here : state.serverBranch);
    constexpr int kTenMinutes = 600'000; // the user may be asked to log in
    const auto done = askGit({.folder = state.root, .arguments = arguments, .network = true, .longest = kTenMinutes, .stop = stop});
    if (done) {
        return {};
    }
    const auto& trouble = done.error();
    if (trouble.contains(QStringLiteral("fetch first")) || trouble.contains(QStringLiteral("non-fast-forward"))) {
        return std::unexpected{SendingTrouble{tl("The server has commits that are not on this computer yet, so nothing was pushed. Get and merge them first."), true}};
    }
    return std::unexpected{SendingTrouble{explained(trouble)}};
}

std::expected<void, QString> getCommits(const RepositoryState& state, const std::atomic<bool>* stop) {
    // Not what the settings of the repository say: that could write over the branches here.
    auto arguments = words("-c gc.auto=0 -c maintenance.auto=false fetch --quiet --no-recurse-submodules --no-write-fetch-head --refmap= --") << state.server;
    arguments << QStringLiteral("+refs/heads/*:refs/remotes/%1/*").arg(state.server);
    constexpr int kTenMinutes = 600'000; // the user may be asked to log in
    const auto done = askGit({.folder = state.root, .arguments = arguments, .network = true, .longest = kTenMinutes, .stop = stop});
    return done ? std::expected<void, QString>{} : std::unexpected{explained(done.error())};
}

QString troubleWithAddress(const QString& address) {
    static const QRegularExpression kPassword{QStringLiteral(R"(://[^/@]*:[^/@]*@)")};
    if (kPassword.match(address).hasMatch()) {
        return tl("Leave the password out of the address: it would be kept in the repository, for all to read. Git will ask for it.");
    }
    return isOnNetwork(address) ? QString{} : tl("An address begins with https://, ssh:// or a name such as git@server:");
}

std::expected<void, QString> addServer(const QString& root, const QString& address) {
    if (const auto trouble = troubleWithAddress(address); !trouble.isEmpty()) {
        return std::unexpected{trouble};
    }
    const auto done = askGit({.folder = root, .arguments = words("remote add -- origin") << address});
    return done ? std::expected<void, QString>{} : std::unexpected{done.error()};
}

std::expected<void, QString> cloneRepository(const QString& address, const QString& target, const std::atomic<bool>* stop) {
    if (const auto trouble = troubleWithAddress(address); !trouble.isEmpty()) {
        return std::unexpected{trouble};
    }
    const QFileInfo folder{target};
    if (folder.exists()) {
        return std::unexpected{tl("This folder exists already. Choose another name: %1").arg(QDir::toNativeSeparators(target))};
    }
    if (!QDir{folder.absolutePath()}.exists() || !QDir{folder.absolutePath()}.mkdir(folder.fileName())) {
        return std::unexpected{tl("The folder could not be made: %1").arg(QDir::toNativeSeparators(target))};
    }
    constexpr int kHour = 3'600'000; // there may be years of drawings, and the user can stop it
    const auto done = askGit({
        .folder = target,
        .arguments = words("-c gc.auto=0 -c maintenance.auto=false clone --quiet --no-recurse-submodules --") << address << QStringLiteral("."),
        .network = true,
        .longest = kHour,
        .stop = stop,
    });
    if (!done) {
        QDir{target}.removeRecursively(); // made above, so nothing of the user is in it
        return std::unexpected{explained(done.error())};
    }
    return {};
}

QString folderForAddress(const QString& address) {
    static const QRegularExpression kLast{QStringLiteral(R"(([^/:\\]+?)(\.git)?/*$)")};
    static const QRegularExpression kUnusual{QStringLiteral(R"([^\w.-]+|^\.+)"), QRegularExpression::UseUnicodePropertiesOption};
    return kLast.match(address).captured(1).replace(kUnusual, QStringLiteral("-"));
}

std::expected<void, QString> createRepository(const QString& folder) {
    // As servers name it, unless the user has chosen: the installer of git may have set "master" for the whole computer.
    const auto chosen = askGit({.folder = folder, .arguments = words("config --global --get init.defaultBranch"), .alsoFine = 1});
    const bool own = chosen && !chosen->trimmed().isEmpty();
    const auto done = askGit({.folder = folder, .arguments = (own ? QStringList{} : words("-c init.defaultBranch=main")) + words("init --quiet")});
    return done ? std::expected<void, QString>{} : std::unexpected{done.error()};
}

bool knowsAuthor(const QString& root) {
    return std::ranges::all_of(std::array{"user.name", "user.email"}, [&](const char* key) {
        const auto value = askGit({.folder = root, .arguments = words("config --get") << QLatin1String{key}, .alsoFine = 1});
        return value && !value->trimmed().isEmpty();
    });
}

std::expected<void, QString> setAuthor(const QString& root, const QString& name, const QString& address) {
    for (const auto& [key, value] : {std::pair{"user.name", name}, std::pair{"user.email", address}}) {
        const auto done = askGit({.folder = root, .arguments = words("config --local") << QLatin1String{key} << value});
        if (!done) {
            return std::unexpected{done.error()};
        }
    }
    return {};
}

} // namespace pongocad::ui
