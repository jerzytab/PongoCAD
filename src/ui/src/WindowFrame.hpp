#pragma once

#include <QPoint>

#include <functional>
#include <optional>

class QWidget;

namespace pongocad::ui {

/// True where the program can put its own title bar in the place of the system's.
[[nodiscard]] bool hasOwnFrame();

/// Makes the system ask for the size of the frame again, as it was not listened to at first.
void refreshFrame(QWidget& window);

/// The answer to a system message about the frame of `window`: its own area
/// reaches the upper edge, and Windows moves, snaps and resizes it as any other.
/// `isCaption` says whether a point of the window can be dragged.
[[nodiscard]] std::optional<qintptr> frameAnswer(
    const QWidget& window, void* message, const std::function<bool(const QPoint&)>& isCaption
);

} // namespace pongocad::ui
