#pragma once

// Helpers shared by the MainWindow*.cpp files. Internal to the ui module.

#include <pongocad/core/model/Entity.hpp>

#include <pongocad/ui/CadIcons.hpp>

#include <QColor>
#include <QString>

#include <array>
#include <string_view>
#include <utility>

class QAction;
class QMenu;
class QWidget;

namespace pongocad::ui {

/// Style sheet of the small popup menus (status bar, tabs, start page).
[[nodiscard]] QString popupMenuStyleSheet();

/// Makes a second click on the button that opened `popup` only close it. Qt
/// gives the click that closes a popup also to what is under it.
void closeWithButton(QWidget& popup, const QWidget& button);

/// What lists of colours have, in the order of colorForComboIndex().
inline constexpr int kColorItems = 9;
[[nodiscard]] std::array<std::pair<QString, QColor>, kColorItems> colorItems();
/// For a colour that is not among them.
[[nodiscard]] QString nameOfOtherColor(const core::model::ColorRgb& color);
/// Colour combo item <-> entity colour (item 0 = ByLayer, 1 = ByBlock).
[[nodiscard]] core::model::ColorRgb colorForComboIndex(int idx);
[[nodiscard]] int colorComboIndexFor(const core::model::ColorRgb& color);

/// Of commands of the catalog.
[[nodiscard]] CadIconId commandIcon(std::string_view name) noexcept;

/// What the help says about it, in one or two sentences.
[[nodiscard]] QString plainAbout(std::string_view command);

/// Where file dialogs open: the last folder used.
[[nodiscard]] QString startFolder();
void rememberFolder(const QString& filePath);
/// Of the drawings PongoCAD reads.
[[nodiscard]] QString openFilter();
/// Of those it writes.
[[nodiscard]] QString nativeFilter();
[[nodiscard]] QString dxfFilter();

/// Menu text without the "&" mnemonic marker and the "..." suffix.
[[nodiscard]] QString plainTitle(QString text);

/// E.g. "Dimension › Linear": the item alone would not tell.
[[nodiscard]] QString titleInMenu(const QAction& action, const QMenu& menu);

} // namespace pongocad::ui
