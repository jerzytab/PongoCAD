#pragma once

#include <pongocad/core/model/Document.hpp>

#include <QString>

#include <expected>
#include <span>

namespace pongocad::ui {

/// Sheets A4: each note with its part of the drawing and its photo. `title` is the name of the drawing.
[[nodiscard]] std::expected<void, QString> writeNotesPdf(
    const QString& path, const core::model::Document& document, std::span<const core::model::Note> notes, const QString& title
);

} // namespace pongocad::ui
