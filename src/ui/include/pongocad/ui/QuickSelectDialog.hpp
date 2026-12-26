#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/tools/QuickSelect.hpp>

#include <QDialog>

class QCheckBox;
class QComboBox;

namespace pongocad::ui {

/// QSELECT: type, layer and colour filters for a new selection.
class QuickSelectDialog final : public QDialog {
    Q_OBJECT

public:
    QuickSelectDialog(const core::model::Document& document, bool hasSelection, QWidget* parent = nullptr);

    [[nodiscard]] tools::QuickSelectQuery query() const;

private:
    QComboBox* type_{nullptr};
    QComboBox* layerOp_{nullptr};
    QComboBox* layer_{nullptr};
    QComboBox* colorOp_{nullptr};
    QComboBox* color_{nullptr};
    QCheckBox* withinSelection_{nullptr};
};

} // namespace pongocad::ui
