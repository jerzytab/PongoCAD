#pragma once

#include <QString>
#include <QStringList>

#include <atomic>
#include <expected>
#include <vector>

namespace pongocad::ui {

struct ChangedFile {
    enum class Kind {
        New,
        Changed,
        Deleted,
        Unsaved, ///< the same on the disk, but not in the program
    };
    QString name; ///< from the root of the repository
    Kind kind{};

    bool operator==(const ChangedFile&) const = default;
};

/// What has changed in a repository since the last commit.
struct RepositoryState {
    QString root{};
    QString branch{};
    bool hasCommits{true};
    bool merging{false}; ///< only the program that began it can end it
    std::vector<ChangedFile> files{};
    /// Programs that the repository itself has git run with a commit.
    QStringList runs{};

    bool operator==(const RepositoryState&) const = default;
};

[[nodiscard]] bool hasGit();

/// `path` is a file in the repository, `unsaved` are files with changes that
/// are only in the program. Nothing that the repository names is run unless it
/// is `trusted`. Like the others here it may be called in any thread, and
/// errors are messages for the user.
[[nodiscard]] std::expected<RepositoryState, QString> readRepository(
    const QString& path, const QStringList& unsaved, bool trusted, const std::atomic<bool>* stop = nullptr
);

/// Commits these files and leaves alone the others, also those chosen for a
/// commit in another program.
[[nodiscard]] std::expected<void, QString> commitFiles(
    const RepositoryState& state, const std::vector<ChangedFile>& files, const QString& description, bool trusted
);

/// Makes a folder a repository.
[[nodiscard]] std::expected<void, QString> createRepository(const QString& folder);

/// Git knows whom to name as the author.
[[nodiscard]] bool knowsAuthor(const QString& root);
/// Only for this repository.
[[nodiscard]] std::expected<void, QString> setAuthor(const QString& root, const QString& name, const QString& address);

} // namespace pongocad::ui
