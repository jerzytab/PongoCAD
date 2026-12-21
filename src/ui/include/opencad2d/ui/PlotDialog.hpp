#pragma once

#include <opencad2d/ui/Plot.hpp>

#include <QDialog>

class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;

namespace opencad2d::ui {

class SheetEditor;

/// DRUKUJ: where to print, with a preview. For the model also the sheet and
/// the scale, which a layout already has.
class PlotDialog final : public QDialog {
    Q_OBJECT

public:
    /// `sheet`: the layout to print, or for the model the sheet offered first.
    PlotDialog(
        const core::model::Document& document, const core::model::Layout& sheet, bool ofModel, bool toPdf,
        QWidget* parent = nullptr
    );

    [[nodiscard]] PlotPage page() const;
    /// Empty: a PDF file.
    [[nodiscard]] QString printerName() const;
    [[nodiscard]] int copies() const;

private:
    void refresh();

    const core::model::Document& document_;
    core::model::Layout layout_;
    QComboBox* target_{nullptr};
    QSpinBox* copies_{nullptr};
    SheetEditor* sheet_{nullptr}; ///< only for the model
    QComboBox* scale_{nullptr};
    QLabel* summary_{nullptr};
    QLabel* preview_{nullptr};
    QPushButton* accept_{nullptr};
};

} // namespace opencad2d::ui
