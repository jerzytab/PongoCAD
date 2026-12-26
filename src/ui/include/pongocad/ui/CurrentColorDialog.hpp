#pragma once

#include <pongocad/core/model/Color.hpp>

#include <QColor>
#include <QDialog>

#include <functional>

class QListWidget;

namespace pongocad::ui {

/// COLOR: the colour of the objects drawn from now on.
class CurrentColorDialog final : public QDialog {
    Q_OBJECT

public:
    explicit CurrentColorDialog(const core::model::ColorRgb& current, QWidget* parent = nullptr);

    [[nodiscard]] core::model::ColorRgb color() const;

    /// Asks for a colour that is not in the list; an invalid one gives up.
    std::function<QColor(const QColor&)> ask;

private:
    /// Selects the colour, adding it to the list when it is not there.
    void choose(const core::model::ColorRgb& color);
    void askForOther();

    QListWidget* list_{nullptr};
    core::model::ColorRgb other_{}; ///< of the row after those every list has
};

} // namespace pongocad::ui
