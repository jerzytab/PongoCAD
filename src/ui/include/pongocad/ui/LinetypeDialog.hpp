#pragma once

#include <pongocad/core/model/Document.hpp>

#include <QDialog>

#include <string>

class QDoubleSpinBox;
class QTableWidget;

namespace pongocad::ui {

/// LINETYPE / LTSCALE: the drawing's linetypes, the current one and the
/// global pattern scale.
class LinetypeDialog final : public QDialog {
    Q_OBJECT

public:
    explicit LinetypeDialog(const core::model::Document& document, QWidget* parent = nullptr);

    /// The document's settings with the choices made here.
    [[nodiscard]] core::model::LineSettings settings() const;
    /// LTSCALE opens the same dialog on the scale.
    void focusScale();
    /// Lists what the document has now and chooses the linetype with this name.
    void refresh(const core::model::Document& document, const std::string& choose);

signals:
    void loadRequested();

private:
    void fill(const core::model::Document& document, core::model::LinetypeId choose);

    core::model::LineSettings initial_;
    QTableWidget* table_{nullptr};
    QDoubleSpinBox* scale_{nullptr};
};

} // namespace pongocad::ui
