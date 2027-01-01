#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <atomic>
#include <expected>

namespace pongocad::ui {

/// Empty when git is not on this computer.
[[nodiscard]] QString gitProgram();

/// No braces in `arguments`: git of MSYS2 takes them for a pattern of names and drops them.
struct GitCall {
    QString folder;
    QStringList arguments;
    QByteArray input{};
    bool network{false};                      ///< may talk to a server
    bool inEnglish{false};                    ///< the answer is looked into
    int alsoFine{0};                          ///< an exit code that is not a failure either
    int longest{60'000};                      ///< in milliseconds
    const std::atomic<bool>* stop{nullptr}; ///< gives up once it is true
    QString index{};                         ///< a file in place of the list of files to commit
};

/// What git has written. Errors are messages for the user. The repository may
/// come from anybody: no pager, file watcher nor download of what is missing.
/// Passwords in addresses are left out of messages.
[[nodiscard]] std::expected<QByteArray, QString> askGit(const GitCall& call);

} // namespace pongocad::ui
