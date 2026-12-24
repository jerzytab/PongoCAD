#pragma once

#include <microcad/core/geometry/Table.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/core/model/Fields.hpp>

#include <QDialog>

#include <functional>
#include <optional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QTableWidget;

namespace microcad::ui {

/// TABLE before the place is picked, and TABLEDIT: the cells in a grid with
/// everything that shapes the table. "\P" in a cell begins a new line.
class TableDialog final : public QDialog {
    Q_OBJECT

public:
    enum class Purpose { Place, Edit };
    /// Result of exec(): the user wants to show the object of fieldDraft().
    static constexpr int kPickObject = 2;

    TableDialog(
        const core::model::Document& document, core::geometry::Table table, Purpose purpose, QWidget* parent = nullptr
    );

    /// Shows the button for fields; with a draft goes on choosing it at once.
    void offerFields(core::model::FieldFacts facts, const std::optional<core::geometry::CellField>& draft);

    [[nodiscard]] const core::geometry::Table& table() const noexcept { return table_; }
    [[nodiscard]] const core::geometry::CellField& fieldDraft() const noexcept { return fieldDraft_; }

private:
    /// The grid and the boxes from the table.
    void fillGrid(int row, int column);
    /// Of the current cell, with the result of its formula.
    void showSizes();
    /// Changes the rows or columns at the current cell.
    void reshape(const std::function<void(std::size_t row, std::size_t column)>& change, int rowStep, int columnStep);

    void chooseField(const core::geometry::CellField& draft);

    const core::model::Document& document_;
    core::geometry::Table table_;
    core::model::FieldFacts facts_{};
    core::geometry::CellField fieldDraft_{};
    QPushButton* fieldButton_{nullptr};
    bool filling_{false};
    QTableWidget* grid_{nullptr};
    QLabel* result_{nullptr};
    QDoubleSpinBox* columnWidth_{nullptr};
    QDoubleSpinBox* rowHeight_{nullptr};
};

} // namespace microcad::ui
