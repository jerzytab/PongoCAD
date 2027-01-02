#pragma once

#include <QEvent>

namespace pongocad::ui {

/// For a small panel over the canvas: none of what is done on it is meant for the canvas below. True when `event` was
/// such a one.
inline bool keepFromCanvas(QEvent& event) {
    switch (event.type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseMove:
        case QEvent::Wheel:
        case QEvent::ContextMenu:
        case QEvent::KeyPress:
        case QEvent::KeyRelease: event.accept(); return true;
        default: return false;
    }
}

} // namespace pongocad::ui
