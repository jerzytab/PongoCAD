#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <expected>
#include <optional>

namespace pongocad::automation {

/// A series of commands under one name. Kept as a small program in AutoLISP, so that it runs as any other one.
struct Macro {
    QString name{};      ///< of its command, upper case
    QString title{};
    QStringList lines{}; ///< a command with its answers each, as typed: LINE ? ? ""

    bool operator==(const Macro&) const = default;
};

/// The file of the macro, or why it cannot be made.
[[nodiscard]] std::expected<QByteArray, QString> macroProgram(const Macro& macro);

/// Nothing for any other program, also for a macro that was changed into something else by hand.
[[nodiscard]] std::optional<Macro> macroIn(const QByteArray& program);

[[nodiscard]] QString macroFileName(const QString& name);

} // namespace pongocad::automation
