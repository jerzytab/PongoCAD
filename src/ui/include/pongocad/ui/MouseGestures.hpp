#pragma once

#include <QPointF>
#include <QRectF>
#include <QString>

#include <array>
#include <optional>

class QPainter;

namespace pongocad::ui {

/// What the right button held and drawn to one of eight sides starts. An
/// action is known as in Shortcuts; an empty one does nothing.
class MouseGestures {
public:
    /// From straight up, clockwise.
    static constexpr int kCount = 8;
    using Actions = std::array<QString, kCount>;

    MouseGestures();

    [[nodiscard]] const QString& at(int side) const { return actions_.at(static_cast<std::size_t>(side)); }
    void set(int side, const QString& action) { actions_.at(static_cast<std::size_t>(side)) = action; }

    /// For the user, in English.
    [[nodiscard]] static const char* nameOf(int side);

    [[nodiscard]] static MouseGestures load();
    void save() const;

    bool operator==(const MouseGestures&) const = default;

private:
    Actions actions_;
};

/// A gesture under way and its picture: what waits on each side.
class GestureWheel {
public:
    void press(const QPointF& at);
    void moveTo(const QPointF& to);
    void show() noexcept { shown_ = pressed_; }
    /// The button is let go, or the gesture is given up.
    void end() noexcept { pressed_ = shown_ = left_ = false; }

    [[nodiscard]] bool isPressed() const noexcept { return pressed_; }
    [[nodiscard]] bool isShown() const noexcept { return shown_; }
    /// Once it is, letting the button go is no plain click any more, even back in the middle.
    [[nodiscard]] bool hasLeftMiddle() const noexcept { return left_; }
    /// The side the cursor is on; none in the middle.
    [[nodiscard]] std::optional<int> side() const;

    /// The titles as long as they are keep inside `area`.
    void paint(QPainter& painter, const QRectF& area, const MouseGestures::Actions& titles) const;

private:
    QPointF from_{};
    QPointF to_{};
    bool pressed_{false};
    bool shown_{false};
    bool left_{false};
};

} // namespace pongocad::ui
