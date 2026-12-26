#pragma once

#include <QIcon>
#include <optional>

namespace pongocad::ui {

/// States of a layer, 16 px each, for the layer manager and the layer list.
[[nodiscard]] QIcon bulbIcon(bool on);
[[nodiscard]] QIcon freezeIcon(bool frozen);
/// Frozen in the current sheet view; grey without one (nullopt).
[[nodiscard]] QIcon viewFreezeIcon(std::optional<bool> frozen);
[[nodiscard]] QIcon lockIcon(bool locked);
[[nodiscard]] QIcon printerIcon(bool printed);

} // namespace pongocad::ui
