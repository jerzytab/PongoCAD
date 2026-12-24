#pragma once

#include <QImage>

namespace microcad::ui {

/// The picture made brighter and more contrasting; 50 of 100 leaves it as it is.
[[nodiscard]] QImage withLook(const QImage& picture, int brightness, int contrast);

/// What shows through it is white.
[[nodiscard]] QImage onWhite(const QImage& picture);

} // namespace microcad::ui
