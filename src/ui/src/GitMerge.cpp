#include "GitMerge.hpp"

#include "Git.hpp"
#include "GitPrograms.hpp"
#include "Translated.hpp"

#include <QDateTime>
#include <QDir>
#include <QTemporaryDir>

#include <algorithm>
#include <map>
#include <numeric>
#include <set>
#include <utility>

namespace pongocad::ui {

namespace {

using Answer = std::expected<QByteArray, QString>;

struct Change {
    FileOfSide before{};
    FileOfSide after{};
};

/// Git in one repository.
struct Repository {
    const QString& root;
    const std::atomic<bool>* stop{nullptr};

    [[nodiscard]] Answer ask(const QStringList& arguments, const QByteArray& input = {}, const QString& index = {}) const {
        return askGit({.folder = root, .arguments = arguments, .input = input, .stop = stop, .index = index});
    }
    [[nodiscard]] std::expected<QString, QString> word(const QStringList& arguments, const QByteArray& input = {}, const QString& index = {}) const {
        return ask(arguments, input, index).transform([](const QByteArray& answer) { return QString::fromUtf8(answer).trimmed(); });
    }

    /// Without looking for files with new names: one of an old name counts as deleted, and as new under the other.
    [[nodiscard]] std::expected<std::map<QString, Change>, QString> changes(const QString& from, const QString& to) const {
        const auto listed = ask(words("diff-tree -r -z --no-renames") << from << to);
        if (!listed) {
            return std::unexpected{listed.error()};
        }
        const auto side = [](const QByteArray& mode, const QByteArray& blob) { return mode == "000000" ? FileOfSide{} : FileOfSide{.mode = mode, .blob = blob}; };
        std::map<QString, Change> out;
        const auto parts = listed->split('\0');
        for (qsizetype i = 0; i + 1 < parts.size(); i += 2) {
            const auto fields = parts[i].sliced(1).split(' '); // ":mode mode blob blob status"
            out.emplace(QString::fromUtf8(parts[i + 1]), Change{side(fields[0], fields[2]), side(fields[1], fields[3])});
        }
        return out;
    }

    [[nodiscard]] std::expected<void, QString> read(FileOfSide& side) const {
        constexpr auto kSubmodule = "160000";
        if (!side.exists() || side.mode == kSubmodule) {
            return {};
        }
        auto contents = ask(words("cat-file blob") << QString::fromLatin1(side.blob));
        if (!contents) {
            return std::unexpected{contents.error()};
        }
        side.contents = std::move(*contents);
        return {};
    }

    void readAuthor(FileOfSide& side, const QString& commit, const QString& name) const {
        const auto told = word(words("log -1 --no-show-signature --format=%ct%x1f%an") << commit << QStringLiteral("--") << name);
        if (told && !told->isEmpty()) {
            side.date = QDateTime::fromSecsSinceEpoch(told->section(QChar{0x1f}, 0, 0).toLongLong());
            side.author = told->section(QChar{0x1f}, 1);
        }
    }
};

std::expected<void, QString> mergeBoth(const Repository& git, const BranchMerge& merge, FileMerge& file) {
    const bool isFile = file.mine.mode.startsWith("100") || file.theirs.mode.startsWith("100"); // no link nor submodule
    for (auto* side : {&file.base, &file.mine, &file.theirs}) {
        if (const auto done = git.read(*side); !done) {
            return done;
        }
    }
    if (isFile) {
        mergeContents(file, QDir{git.root}.filePath(file.name));
    }
    if (file.kind == FileMerge::Kind::Whole) {
        git.readAuthor(file.mine, merge.mine, file.name);
        git.readAuthor(file.theirs, merge.theirs, file.name);
    }
    return {};
}

/// Puts a file into an index that git reads from its input.
void put(QByteArray& entries, const QString& name, const QByteArray& mode, const QByteArray& blob) {
    entries += mode.isEmpty() ? QByteArray{"0 "} + QByteArray(blob.size(), '0') : mode + ' ' + blob;
    entries += '\t' + name.toUtf8() + '\0';
}

QString asRefOf(const RepositoryState& state, const QString& name) {
    return (name != state.upstream && state.branches.contains(name) ? QStringLiteral("refs/heads/") : QStringLiteral("refs/remotes/")) + name;
}

/// The commit with all that was merged. The branch does not know about it yet.
std::expected<QString, QString> commitOf(const BranchMerge& merge, const MergeAnswers& answers) {
    const Repository git{merge.state.root};
    const QTemporaryDir folder;
    const auto index = folder.filePath(QStringLiteral("index")); // not the one of the user
    QByteArray entries;
    const auto& some = merge.taken.empty() ? merge.both : merge.taken;
    const QByteArray none(some.empty() ? 40 : std::max(some.front().base.blob.size(), some.front().theirs.blob.size()), '0');
    for (const auto& file : merge.taken) {
        put(entries, file.name, file.theirs.mode, file.theirs.exists() ? file.theirs.blob : none);
    }
    for (std::size_t i = 0; i < merge.both.size(); ++i) {
        const auto& file = merge.both[i];
        const auto& given = i < answers.size() ? answers[i] : std::vector<Keep>{};
        if (file.kind == FileMerge::Kind::Whole) {
            const auto& kept = !given.empty() && given.front() == Keep::Theirs ? file.theirs : file.mine;
            put(entries, file.name, kept.mode, kept.exists() ? kept.blob : none);
            continue;
        }
        const auto contents = mergedFile(file, QDir{git.root}.filePath(file.name), given);
        if (!contents) {
            return std::unexpected{contents.error()};
        }
        const auto blob = git.word(words("hash-object -w --stdin"), contents->value_or(QByteArray{}));
        if (!blob) {
            return blob;
        }
        put(entries, file.name, file.mine.mode == file.base.mode ? file.theirs.mode : file.mine.mode, blob->toLatin1());
    }
    if (const auto done = git.ask(words("read-tree") << merge.mine, {}, index); !done) {
        return std::unexpected{done.error()};
    }
    if (const auto done = git.ask(words("update-index -z --index-info"), entries, index); !done) {
        return std::unexpected{done.error()};
    }
    const auto tree = git.word(words("write-tree"), {}, index);
    if (!tree) {
        return tree;
    }
    const auto description = tl("Changes from %1 merged into %2").arg(merge.other, merge.state.branch).toUtf8();
    return git.word(words("commit-tree") << *tree << QStringLiteral("-p") << merge.mine << QStringLiteral("-p") << merge.theirs, description);
}

} // namespace

std::size_t BranchMerge::questions() const {
    return std::accumulate(both.begin(), both.end(), std::size_t{0}, [](std::size_t sum, const FileMerge& file) { return sum + file.questions(); });
}

std::expected<BranchMerge, QString> planMerge(const RepositoryState& state, const QString& other, bool trusted, const std::atomic<bool>* stop) {
    const Repository git{state.root, stop};
    BranchMerge out{.state = state, .trusted = trusted, .other = other};
    const auto mine = git.word(words("rev-parse --verify") << QStringLiteral("refs/heads/%1^0").arg(state.branch)); // the commit itself
    const auto theirs = git.word(words("rev-parse --verify") << asRefOf(state, other) + QStringLiteral("^0"));
    if (!mine || !theirs) {
        return std::unexpected{mine ? theirs.error() : mine.error()};
    }
    out.mine = *mine;
    out.theirs = *theirs;
    const auto common = askGit({.folder = state.root, .arguments = words("merge-base") << *mine << *theirs, .alsoFine = 1, .stop = stop});
    if (!common) {
        return std::unexpected{common.error()};
    }
    auto base = QString::fromUtf8(*common).trimmed();
    if (base.isEmpty()) {
        out.unrelated = true;
        const auto nothing = git.word(words("hash-object -t tree --stdin")); // all files are new in both
        if (!nothing) {
            return std::unexpected{nothing.error()};
        }
        base = *nothing;
    }
    out.forward = base == *mine;
    const auto count = git.word(words("rev-list --count") << QStringLiteral("%1..%2").arg(*mine, *theirs));
    out.commits = count ? count->toInt() : 0;
    if (out.commits == 0) {
        return count ? std::expected<BranchMerge, QString>{out} : std::unexpected{count.error()};
    }

    const auto here = git.changes(base, *mine);
    const auto there = git.changes(base, *theirs);
    if (!here || !there) {
        return std::unexpected{here ? there.error() : here.error()};
    }
    std::set<QString> names;
    for (const auto& [name, change] : *there) {
        const auto own = here->find(name);
        FileMerge file{.name = name, .base = change.before, .theirs = change.after};
        if (own == here->end()) {
            file.mine = change.before;
            out.taken.push_back(std::move(file));
        } else if (own->second.after.blob != change.after.blob || own->second.after.mode != change.after.mode) {
            file.mine = own->second.after;
            out.both.push_back(std::move(file));
        } else {
            continue; // the same in both
        }
        names.insert(name);
    }

    const auto now = readRepository(QDir{state.root}.filePath(QStringLiteral("-")), {}, trusted, stop); // files may have been saved since
    if (!now) {
        return std::unexpected{now.error()};
    }
    for (const auto& file : now->files) {
        if (names.contains(file.name)) {
            out.inTheWay << file.name;
        }
    }
    if (out.inTheWay.isEmpty()) {
        for (auto& file : out.both) {
            if (const auto done = mergeBoth(git, out, file); !done) {
                return std::unexpected{done.error()};
            }
        }
    }
    return out;
}

std::expected<void, QString> finishMerge(const BranchMerge& merge, const MergeAnswers& answers) {
    const Repository git{merge.state.root};
    const auto branch = git.word(words("symbolic-ref --quiet HEAD"));
    const auto now = git.word(words("rev-parse HEAD"));
    if (!branch || !now || *branch != QStringLiteral("refs/heads/") + merge.state.branch || *now != merge.mine) {
        return std::unexpected{tl("The branch has changed in the meantime, so nothing was merged. Begin again.")};
    }
    const auto commit = merge.forward ? std::expected<QString, QString>{merge.theirs} : commitOf(merge, answers);
    if (!commit) {
        return std::unexpected{commit.error()};
    }
    // The branch has nothing but what the commit has too, so it only moves on. Git checks all files before it writes any.
    return writeFiles(merge.state, words("merge --quiet --no-stat --ff-only --no-autostash") << *commit, merge.trusted);
}

std::expected<void, QString> withdrawMerge(const RepositoryState& state, bool trusted) {
    if (state.beforeMerge.isEmpty()) {
        return std::unexpected{tl("There is no merge to withdraw. Only the last thing done on the branch can be withdrawn, before it is pushed.")};
    }
    const auto& before = state.beforeMerge;
    const auto changed = Repository{state.root}.changes(before, QStringLiteral("HEAD"));
    if (!changed) {
        return std::unexpected{changed.error()};
    }
    QStringList inTheWay;
    for (const auto& file : state.files) {
        if (changed->contains(file.name)) {
            inTheWay << file.name;
        }
    }
    if (!inTheWay.isEmpty()) {
        return std::unexpected{tl("You have changed these files since the merge. Roll them back first: %1").arg(inTheWay.join(QStringLiteral(", ")))};
    }
    return writeFiles(state, words("reset --quiet --keep --no-recurse-submodules") << before, trusted);
}

} // namespace pongocad::ui
