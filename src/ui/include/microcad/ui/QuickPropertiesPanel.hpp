#pragma once

#include <microcad/tools/EntityProperties.hpp>
#include <microcad/ui/PropertiesPanel.hpp>

#include <QFrame>
#include <QPoint>
#include <QRect>

#include <string>

class QLabel;

namespace microcad::ui {

/// QUICKPROPERTIES: a few properties of the selected objects, over the canvas
/// beside them. Where the user has put it, it stays.
class QuickPropertiesPanel final : public QFrame {
    Q_OBJECT

public:
    /// `canvas` gets the keyboard back when the user is done.
    explicit QuickPropertiesPanel(QWidget* canvas);

    void setEditCallback(PropertyEditCallback callback) { onEdit_ = std::move(callback); }
    /// Rebuilds the rows; an editor that has the keyboard keeps it.
    void showSheet(const core::model::Document& document, const tools::PropertySheet& sheet);
    /// Shows it beside the area of the selected objects, in pixels of the canvas.
    void showBeside(const QRect& objects);

signals:
    /// By the user, for this selection only.
    void closed();

protected:
    bool event(QEvent* event) override; ///< nothing here is meant for the canvas below
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void close();
    void moveInside(const QPoint& corner);

    PropertyEditCallback onEdit_;
    QLabel* title_{nullptr};
    QWidget* rows_{nullptr};
    QPoint grabbed_{};
    bool isPlaced_{false}; ///< by the user
};

} // namespace microcad::ui
