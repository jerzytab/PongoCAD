#include "LayoutTabButton.hpp"

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>

#include <utility>

namespace microcad::ui {

LayoutTabButton::LayoutTabButton(Dragging dragging, QWidget* parent)
    : QToolButton{parent}
    , dragging_{std::move(dragging)} {
    setFixedHeight(22);
    setCursor(Qt::PointingHandCursor);
}

void LayoutTabButton::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && dragging_.moved) {
        pressedAt_ = event->globalPosition().toPoint();
        state_ = State::Pressed;
    }
    QToolButton::mousePressEvent(event);
}

void LayoutTabButton::mouseMoveEvent(QMouseEvent* event) {
    const QPoint at = event->globalPosition().toPoint();
    if (state_ == State::Pressed && (at - pressedAt_).manhattanLength() >= QApplication::startDragDistance()) {
        state_ = State::Dragged;
        setDown(false);
        setCursor(Qt::ClosedHandCursor);
        grabKeyboard(); // for Esc
    }
    if (state_ == State::Dragged) {
        dragging_.moved(at);
    } else if (state_ != State::GivenUp) {
        QToolButton::mouseMoveEvent(event);
    }
}

void LayoutTabButton::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        if (state_ == State::Dragged) {
            end(true, State::Idle); // not a click
            return;
        }
        if (std::exchange(state_, State::Idle) == State::GivenUp) {
            return;
        }
    }
    keys_ = event->modifiers();
    QToolButton::mouseReleaseEvent(event);
    keys_ = {};
}

void LayoutTabButton::keyPressEvent(QKeyEvent* event) {
    if (state_ != State::Dragged) {
        QToolButton::keyPressEvent(event);
    } else if (event->key() == Qt::Key_Escape) {
        end(false, State::GivenUp); // the button of the mouse is still down
    }
}

void LayoutTabButton::hideEvent(QHideEvent* event) {
    if (state_ == State::Dragged) {
        end(false, State::Idle);
    }
    QToolButton::hideEvent(event);
}

void LayoutTabButton::end(bool dropped, State next) {
    state_ = next;
    releaseKeyboard();
    setCursor(Qt::PointingHandCursor);
    dragging_.ended(dropped);
}

} // namespace microcad::ui
