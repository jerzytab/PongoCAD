#pragma once

#include <pongocad/core/model/PointStyle.hpp>

#include <QDialog>

class QButtonGroup;
class QComboBox;
class QDoubleSpinBox;

namespace pongocad::ui {

/// PTYPE: how the points of the drawing look.
class PointStyleDialog final : public QDialog {
    Q_OBJECT

public:
    explicit PointStyleDialog(const core::model::PointStyle& style, QWidget* parent = nullptr);

    [[nodiscard]] core::model::PointStyle style() const;

private:
    void onUnitChanged();

    QButtonGroup* marks_{nullptr}; ///< ids are the modes
    QComboBox* unit_{nullptr};
    QDoubleSpinBox* size_{nullptr};
};

} // namespace pongocad::ui
