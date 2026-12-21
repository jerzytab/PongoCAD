#pragma once

#include <opencad2d/core/model/Document.hpp>

#include <QDialog>

class QDoubleSpinBox;
class QTableWidget;

namespace opencad2d::ui {

/// RODZAJLINII / SKALARL: the drawing's linetypes, the current one and the
/// global pattern scale.
class LinetypeDialog final : public QDialog {
    Q_OBJECT

public:
    explicit LinetypeDialog(const core::model::Document& document, QWidget* parent = nullptr);

    /// The document's settings with the choices made here.
    [[nodiscard]] core::model::LineSettings settings() const;
    /// SKALARL opens the same dialog on the scale.
    void focusScale();

private:
    core::model::LineSettings initial_;
    QTableWidget* table_{nullptr};
    QDoubleSpinBox* scale_{nullptr};
};

} // namespace opencad2d::ui
