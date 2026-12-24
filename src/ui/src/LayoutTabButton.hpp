#pragma once

#include <QToolButton>

#include <functional>

namespace microcad::ui {

/// A tab of the model or a layout. A layout can be dragged to another place in
/// the row; Esc gives up.
class LayoutTabButton final : public QToolButton {
public:
    struct Dragging {
        std::function<void(const QPoint& globalPos)> moved;
        std::function<void(bool dropped)> ended;
    };

    /// Without `dragging` the tab stays where it is.
    LayoutTabButton(Dragging dragging, QWidget* parent);
    /// Held during the click that is being reported.
    [[nodiscard]] Qt::KeyboardModifiers keys() const noexcept { return keys_; }

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    enum class State { Idle, Pressed, Dragged, GivenUp };

    void end(bool dropped, State next);

    Dragging dragging_;
    QPoint pressedAt_{};
    State state_{State::Idle};
    Qt::KeyboardModifiers keys_{};
};

} // namespace microcad::ui
