#pragma once

#include <QImage>

namespace pongocad::ui {

/// The picture made brighter and more contrasting; 50 of 100 leaves it as it is.
[[nodiscard]] QImage withLook(const QImage& picture, int brightness, int contrast);

/// Dark is light and light is dark, with the same hues: a page of a PDF for a dark background.
[[nodiscard]] QImage forDark(const QImage& picture);

/// What shows through it is white.
[[nodiscard]] QImage onWhite(const QImage& picture);

/// White is see-through and pale colours partly, also in scans, whose paper is in the picture. On white it looks as before.
[[nodiscard]] QImage withoutWhite(const QImage& picture);

/// The same with black, for what was made for a dark background.
[[nodiscard]] QImage withoutBlack(const QImage& picture);

} // namespace pongocad::ui
