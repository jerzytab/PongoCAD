#pragma once

#include <QWidget>

class QFrame;
class QLabel;

namespace microcad::ui {

class CanvasWidget;

/// A canvas with the name of its drawing above, shown when two are seen at once.
class DrawingPane final : public QWidget {
    Q_OBJECT

public:
    DrawingPane(CanvasWidget& canvas, QWidget* parent);

    void setTitleShown(bool shown);
    /// The one being worked on stands out.
    void setTitle(const QString& name, bool active);

signals:
    void closePressed();

private:
    QFrame* bar_{nullptr};
    QLabel* name_{nullptr};
};

} // namespace microcad::ui
