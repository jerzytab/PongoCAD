#pragma once

#include <microcad/tools/CommandCatalog.hpp>

#include <QLocale>
#include <QString>

#include <string_view>

namespace microcad::ui {

/// The text of the program in its language; as given when there is no translation.
[[nodiscard]] QString tl(const char* english);
[[nodiscard]] QString tl(const QString& english);
[[nodiscard]] QString tl(std::string_view english);
[[nodiscard]] QString shownCommand(const tools::CommandInfo& command);
/// The command of a menu item; its own name when it is not in the catalog.
[[nodiscard]] QString shownCommand(const QString& name);
/// Dates and decimal separators.
[[nodiscard]] QLocale programLocale();

} // namespace microcad::ui
