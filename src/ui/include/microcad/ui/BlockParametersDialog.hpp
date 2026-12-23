#pragma once

#include <microcad/core/model/BlockParameters.hpp>

#include <QDialog>

class QCheckBox;
class QLabel;
class QPushButton;
class QTableWidget;
class QTableWidgetItem;

namespace microcad::ui {

class LooksButton;

/// BLOCKPARAMETERS: names, limits, sizes and formulas of the parameters of the
/// block being edited, and the variables that formulas use. Angles are in degrees.
class BlockParametersDialog final : public QDialog {
    Q_OBJECT

public:
    explicit BlockParametersDialog(core::model::BlockBehavior behavior, QWidget* parent = nullptr);

    [[nodiscard]] const core::model::BlockBehavior& behavior() const noexcept { return behavior_; }

    /// The values the block should be drawn with now; empty when neither drawn
    /// values of measured parameters nor formulas have been changed.
    [[nodiscard]] const std::vector<core::model::BlockValue>& values() const noexcept { return values_; }

    void showError(const QString& text);

    void accept() override;

private:
    enum Column { Name, Kind, Drawn, Formula, Least, Most, Step, Sizes, BothWays, Looks, Actions, ColumnCount };

    enum VariableColumn { VariableName, VariableFormula, VariableValue };

    void fill();
    void fillVariables();
    /// Lets formulas follow a name typed in `cell`.
    void rename(const QTableWidgetItem& cell);
    /// Shows what the formulas give now.
    void count();
    /// Takes over what the table says; false when something in it is wrong.
    [[nodiscard]] bool read();
    void removeParameter();
    void removeActions();
    void addVariable();
    void removeVariable();

    const core::model::BlockBehavior original_;
    core::model::BlockBehavior behavior_;
    std::vector<core::model::BlockValue> values_{};
    QTableWidget* table_{nullptr};
    QTableWidget* variables_{nullptr}; ///< null when the block has no dimension that could use them
    QLabel* error_{nullptr};
    QPushButton* remove_{nullptr};
    QPushButton* clear_{nullptr};
    QCheckBox* aligns_{nullptr};      ///< null when the block has no alignment
    LooksButton* alignsIn_{nullptr};
};

} // namespace microcad::ui
