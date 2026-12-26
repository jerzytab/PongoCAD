#pragma once

#include <QWidget>

class QDockWidget;
class QToolButton;

namespace pongocad::ui {

/// The title bar of a panel, the same whether it is docked or not: the one
/// Windows gives to a floating panel has no way back. Dragging it is left to
/// the panel, which gets the mouse events that nothing here takes.
class DockTitle final : public QWidget {
    Q_OBJECT

public:
    explicit DockTitle(QDockWidget& panel);

protected:
    /// A new panel is a window until it is put into one, and does not tell when that ends.
    void showEvent(QShowEvent* event) override;
    /// Draws an edge around the panel that floats: without the frame of Windows it would melt into the drawing.
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void showState();

    QDockWidget& panel_;
    QToolButton* place_{nullptr};
};

} // namespace pongocad::ui
