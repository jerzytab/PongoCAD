#pragma once

#include <microcad/core/model/Document.hpp>

#include <QDialog>

class QComboBox;
class QDoubleSpinBox;
class QSpinBox;

namespace microcad::ui {

/// STYLTABELI: edits the table styles. The style shown when the dialog is
/// accepted becomes the current one.
class TableStyleDialog final : public QDialog {
    Q_OBJECT

public:
    explicit TableStyleDialog(const core::model::Document& document, QWidget* parent = nullptr);

    [[nodiscard]] const core::model::TableStyles& styles() const noexcept { return styles_; }
    /// Copies the style shown under a new name and shows the copy. False when
    /// the name is empty or taken.
    bool addStyle(const QString& name);

private:
    void showStyle(int index);
    [[nodiscard]] core::geometry::TableStyle& shown() { return styles_.styles[styles_.current]; }
    void askForNewStyle();

    core::model::TableStyles styles_;
    bool filling_{false};

    QComboBox* style_{nullptr};
    QComboBox* textStyle_{nullptr};
    QDoubleSpinBox* titleHeight_{nullptr};
    QDoubleSpinBox* headerHeight_{nullptr};
    QDoubleSpinBox* dataHeight_{nullptr};
    QDoubleSpinBox* margin_{nullptr};
    QComboBox* align_{nullptr};
    QComboBox* borders_{nullptr};
    QSpinBox* decimals_{nullptr};
    QComboBox* separator_{nullptr};
    QWidget* preview_{nullptr};
};

} // namespace microcad::ui
