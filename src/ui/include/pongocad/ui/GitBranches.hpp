#pragma once

#include <pongocad/ui/GitChanges.hpp>

#include <QString>

#include <expected>
#include <vector>

namespace pongocad::ui {

/// Without these programs the files of another branch could be written other than they are meant to be.
[[nodiscard]] bool needsPrograms(const RepositoryState& state);

/// Goes to another branch; `name` is one of `branches` or `serverBranches`. Changes that are not committed stay in the
/// files, and when they would get in the way nothing is done. Errors are messages for the user.
[[nodiscard]] std::expected<void, QString> switchBranch(const RepositoryState& state, const QString& name, bool trusted);

/// Why there cannot be a new branch of this name; empty when there can.
[[nodiscard]] QString troubleWithBranch(const RepositoryState& state, const QString& name);
/// Makes a branch of the last commit and goes to it. No file changes.
[[nodiscard]] std::expected<void, QString> createBranch(const RepositoryState& state, const QString& name, bool trusted);

/// Makes the files as they are in the last commit. New ones, which are not in it, are left alone.
[[nodiscard]] std::expected<void, QString> rollBack(const RepositoryState& state, const std::vector<ChangedFile>& files, bool trusted);

} // namespace pongocad::ui
