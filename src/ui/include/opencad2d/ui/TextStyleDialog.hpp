#pragma once

#include <opencad2d/core/model/Document.hpp>

#include <QDialog>

class QComboBox;
class QDoubleSpinBox;

namespace opencad2d::ui {

/// STYL: edits the text styles. The style shown when the dialog is accepted
/// becomes the current one.
class TextStyleDialog final : public QDialog {
    Q_OBJECT

public:
    explicit TextStyleDialog(const core::model::Document& document, QWidget* parent = nullptr);

    [[nodiscard]] core::model::TextStyles styles() const;
    /// Copies the style shown under a new name and shows the copy. False when
    /// the name is empty or taken.
    bool addStyle(const QString& name);

private:
    void showStyle(int index);
    [[nodiscard]] core::geometry::TextStyle& shown();
    void askForNewStyle();

    core::model::TextStyles styles_;
    bool filling_{false};

    QComboBox* style_{nullptr};
    QComboBox* font_{nullptr};
    QDoubleSpinBox* height_{nullptr};
    QDoubleSpinBox* widthFactor_{nullptr};
    QDoubleSpinBox* oblique_{nullptr};
    QWidget* preview_{nullptr};
};

} // namespace opencad2d::ui
