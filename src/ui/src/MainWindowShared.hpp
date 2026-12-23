#pragma once

// Helpers shared by the MainWindow*.cpp files. Internal to the ui module.

#include <microcad/core/model/Entity.hpp>

#include <QString>


namespace microcad::ui {

/// Style sheet of the dark popup menus (status bar, tabs, start page).
[[nodiscard]] QString darkPopupMenuStyleSheet();

/// Colour combo item <-> entity colour (item 0 = ByLayer, 1 = ByBlock).
[[nodiscard]] core::model::ColorRgb colorForComboIndex(int idx);
[[nodiscard]] int colorComboIndexFor(const core::model::ColorRgb& color);

/// Where file dialogs open: the last folder used.
[[nodiscard]] QString startFolder();

/// Menu text without the "&" mnemonic marker and the "..." suffix.
[[nodiscard]] QString plainTitle(QString text);

} // namespace microcad::ui
