#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/tools/DataExtraction.hpp>

#include <QDialog>

#include <span>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace pongocad::ui {

/// DATAEXTRACTION: what to list, and how it will look. Accepted when the list
/// is to be put into the drawing.
class DataExtractionDialog final : public QDialog {
    Q_OBJECT

public:
    static constexpr int kSaveFile = QDialog::Accepted + 1; ///< result: to a file instead

    /// `document` must outlive the dialog. Lists the current space, or the `selection` in it.
    DataExtractionDialog(
        const core::model::Document& document, std::span<const core::model::EntityId> selection, QWidget* parent = nullptr
    );

    [[nodiscard]] const tools::DataTexts& texts() const noexcept { return texts_; }
    [[nodiscard]] core::geometry::Table table(double textHeight) const;
    [[nodiscard]] std::string csv() const;

private:
    void refresh();
    [[nodiscard]] QString nameOf(const tools::DataColumn& column) const;
    [[nodiscard]] std::string textOf(const tools::DataColumn& column, const tools::DataCell& cell) const;

    const core::model::Document& document_;
    std::vector<const core::model::Entity*> all_;
    std::vector<const core::model::Entity*> selected_;
    tools::DataTexts texts_;

    QComboBox* kind_{nullptr};
    QCheckBox* onlySelected_{nullptr};
    QCheckBox* layers_{nullptr};
    QCheckBox* values_{nullptr};
    QCheckBox* objects_{nullptr};
    QCheckBox* measures_{nullptr};
    QCheckBox* total_{nullptr};
    QCheckBox* meters_{nullptr};
    QSpinBox* decimals_{nullptr};
    QTableWidget* preview_{nullptr};
    QLabel* message_{nullptr};
    QPushButton* insert_{nullptr};
    QPushButton* save_{nullptr};
};

} // namespace pongocad::ui
