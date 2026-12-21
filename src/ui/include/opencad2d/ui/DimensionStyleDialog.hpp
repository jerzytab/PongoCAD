#pragma once

#include <opencad2d/core/model/Document.hpp>

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;

namespace opencad2d::ui {

/// STYLWYM: edits the dimension styles. The style shown when the dialog is
/// accepted becomes the current one.
class DimensionStyleDialog final : public QDialog {
    Q_OBJECT

public:
    explicit DimensionStyleDialog(const core::model::Document& document, QWidget* parent = nullptr);

    [[nodiscard]] core::model::DimensionStyles styles() const;
    /// Copies the style shown under a new name and shows the copy. False when
    /// the name is empty or taken.
    bool addStyle(const QString& name);

private:
    void showStyle(int index);
    [[nodiscard]] core::geometry::DimensionStyle& shown();
    void askForNewStyle();

    core::model::DimensionStyles styles_;
    bool filling_{false};

    QComboBox* style_{nullptr};
    /// The boxes edit sizes of the shown style through these.
    struct SizeBox {
        QDoubleSpinBox* box;
        double core::geometry::DimensionStyle::*size;
    };
    std::vector<SizeBox> sizes_;
    QSpinBox* decimals_{nullptr};
    QSpinBox* angleDecimals_{nullptr};
    QComboBox* textStyle_{nullptr};
    QComboBox* arrow_{nullptr};
    QComboBox* separator_{nullptr};
    QCheckBox* trimZeros_{nullptr};
};

} // namespace opencad2d::ui
