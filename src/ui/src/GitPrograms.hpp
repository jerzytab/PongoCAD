#pragma once

#include <pongocad/ui/GitChanges.hpp>

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <atomic>
#include <expected>

namespace pongocad::ui {

/// Arguments of git, divided at spaces.
[[nodiscard]] QStringList words(const char* text);
/// Of an answer divided with zeros.
[[nodiscard]] QStringList partsOf(const QByteArray& output);

/// Settings of the repository itself that name programs, and how to go without them.
struct OwnPrograms {
    QStringList names{};
    QStringList without{};
    bool signs{false};
};

[[nodiscard]] std::expected<OwnPrograms, QString> ownPrograms(const QString& root, const std::atomic<bool>* stop);
/// Those of `wanted` that the repository has.
[[nodiscard]] QStringList hooksOf(const QString& root, const QStringList& wanted, const std::atomic<bool>* stop);
/// What to put before a command of git so that none of the programs runs, hooks too.
[[nodiscard]] QStringList withoutPrograms(const QString& root, const OwnPrograms& programs);
/// Git with a command that writes files of the repository.
[[nodiscard]] std::expected<void, QString> writeFiles(const RepositoryState& state, const QStringList& arguments, bool trusted, const QByteArray& input = {});

} // namespace pongocad::ui
