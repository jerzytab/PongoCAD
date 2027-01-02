#pragma once

#include <pongocad/core/model/Note.hpp>

#include <QColor>
#include <QImage>
#include <QString>

namespace pongocad::ui {

/// How notes are shown, in the windows, on the drawing and on paper alike.
[[nodiscard]] QColor noteColor(core::model::NoteState state);
[[nodiscard]] QString noteStateName(core::model::NoteState state);
/// "Anna, 02.01.2027 14:30", whichever is known.
[[nodiscard]] QString noteOrigin(const core::model::Note& note);

/// Upright, its longer side at most `longest` pixels; null when it cannot be read.
[[nodiscard]] QImage photoFrom(const QString& file, int longest);

} // namespace pongocad::ui
