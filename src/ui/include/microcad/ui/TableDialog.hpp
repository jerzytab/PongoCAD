#pragma once

#include <microcad/core/geometry/Table.hpp>
#include <microcad/core/model/Document.hpp>

#include <QDialog>

#include <functional>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QTableWidget;

namespace microcad::ui {

/// TABELA before the place is picked, and TABEDYCJA: the cells in a grid with
/// everything that shapes the table. "\P" in a cell begins a new line.
class TableDialog final : public QDialog {
    Q_OBJECT

public:
    enum class Purpose { Place, Edit };

    TableDialog(
        const core::model::Document& document, core::geometry::Table table, Purpose purpose, QWidget* parent = nullptr
    );

    [[nodiscard]] const core::geometry::Table& table() const noexcept { return table_; }

private:
    /// The grid and the boxes from the table.
    void fillGrid(int row, int column);
    /// Of the current cell, with the result of its formula.
    void showSizes();
    /// Changes the rows or columns at the current cell.
    void reshape(const std::function<void(std::size_t row, std::size_t column)>& change, int rowStep, int columnStep);

    core::geometry::Table table_;
    bool filling_{false};
    QTableWidget* grid_{nullptr};
    QLabel* result_{nullptr};
    QDoubleSpinBox* columnWidth_{nullptr};
    QDoubleSpinBox* rowHeight_{nullptr};
};

} // namespace microcad::ui
