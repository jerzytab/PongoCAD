#pragma once

// Comparing what the user types with texts. Internal to the ui module.

#include <pongocad/tools/CommandCatalog.hpp>

#include <QString>
#include <QStringList>

namespace pongocad::ui {

/// "OBRÓĆ" and "obroc" are the same to a user in a hurry.
[[nodiscard]] QString folded(const QString& text);
/// Those of the other language too, as users of AutoCAD know them.
[[nodiscard]] QStringList namesOf(const tools::CommandInfo& info);
/// Whether `text` has every one of `words`; both folded.
[[nodiscard]] bool hasAll(const QString& text, const QStringList& words);

} // namespace pongocad::ui
