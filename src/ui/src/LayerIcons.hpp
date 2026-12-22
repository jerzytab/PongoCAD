#pragma once

#include <QIcon>

namespace microcad::ui {

/// States of a layer, 16 px each, for the layer manager and the layer list.
[[nodiscard]] QIcon bulbIcon(bool on);
[[nodiscard]] QIcon freezeIcon(bool frozen);
[[nodiscard]] QIcon lockIcon(bool locked);

} // namespace microcad::ui
