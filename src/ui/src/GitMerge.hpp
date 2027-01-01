#pragma once

#include "FileMerge.hpp"

#include <pongocad/ui/GitChanges.hpp>

#include <QString>
#include <QStringList>

#include <atomic>
#include <cstddef>
#include <expected>
#include <vector>

namespace pongocad::ui {

/// What merging another branch into the current one would do. Nothing in the repository has changed yet.
struct BranchMerge {
    RepositoryState state{}; ///< the repository then; its branch is the one to merge into
    bool trusted{false};
    QString other{}; ///< the other branch, as shown
    QString mine{};  ///< commits
    QString theirs{};
    int commits{0}; ///< that come; with none there is nothing to do
    /// The current branch has nothing of its own, so it only moves on.
    bool forward{false};
    /// They began separately, as when the server has made the first commit of its own.
    bool unrelated{false};
    /// Changed only there, or deleted: taken as they are.
    std::vector<FileMerge> taken{};
    std::vector<FileMerge> both{};
    QStringList inTheWay{}; ///< files with changes that are not committed

    [[nodiscard]] std::size_t questions() const;
    /// Commits that others have sent to the same branch.
    [[nodiscard]] bool isFromServer() const { return other == state.upstream; }
};
/// Of each file in `both`, one for each of its questions.
using MergeAnswers = std::vector<std::vector<Keep>>;

/// `other` is `upstream` or one of `branches` or `serverBranches`. Like the next one it may be called in any thread and takes a while.
/// Errors are messages for the user.
[[nodiscard]] std::expected<BranchMerge, QString> planMerge(
    const RepositoryState& state, const QString& other, bool trusted, const std::atomic<bool>* stop = nullptr
);
/// Makes the commit first and writes the files last, all of them or none.
[[nodiscard]] std::expected<void, QString> finishMerge(const BranchMerge& merge, const MergeAnswers& answers);

/// The branch and its files as before the merge, which has to be the last thing done and not be on the server.
[[nodiscard]] std::expected<void, QString> withdrawMerge(const RepositoryState& state, bool trusted);

} // namespace pongocad::ui
