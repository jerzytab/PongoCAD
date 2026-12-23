#pragma once

#include <microcad/tools/CommandCatalog.hpp>

#include <QString>

namespace microcad::ui {

/// The text of the program in its language; Polish when there is no translation.
[[nodiscard]] QString tl(const char* polish);
[[nodiscard]] QString tl(const QString& polish);
[[nodiscard]] QString shownCommand(const tools::CommandInfo& command);

} // namespace microcad::ui
