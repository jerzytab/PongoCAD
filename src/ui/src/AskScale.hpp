#pragma once

#include <pongocad/core/model/Layout.hpp>

#include "Translated.hpp"

#include <QInputDialog>

#include <optional>

namespace pongocad::ui {

/// Asks for a scale such as "1:75"; asks again when it is not one.
[[nodiscard]] inline std::optional<double> askScale(QWidget* parent) {
    auto label = tl("Scale, e.g. 1:75:");
    QString typed;
    while (true) {
        bool accepted = false;
        typed = QInputDialog::getText(parent, tl("Annotation Scale"), label, QLineEdit::Normal, typed, &accepted);
        if (!accepted) {
            return std::nullopt;
        }
        if (const auto scale = core::model::parseScale(typed.trimmed().toStdString())) {
            return scale;
        }
        label = tl("“%1” is not a scale. Enter e.g. 1:75:").arg(typed);
    }
}

} // namespace pongocad::ui
