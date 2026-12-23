#pragma once

#include <microcad/core/model/BlockParameters.hpp>

#include <QDialog>

class QCheckBox;
class QLabel;
class QPushButton;
class QTableWidget;

namespace microcad::ui {

class LooksButton;

/// BLOCKPARAMETERS: names, limits and sizes of the parameters of the block
/// being edited. Angles are in degrees.
class BlockParametersDialog final : public QDialog {
    Q_OBJECT

public:
    explicit BlockParametersDialog(core::model::BlockBehavior behavior, QWidget* parent = nullptr);

    [[nodiscard]] const core::model::BlockBehavior& behavior() const noexcept { return behavior_; }

    /// The values the block should be drawn with now; empty when the drawn
    /// values of measured parameters have not been changed.
    [[nodiscard]] const std::vector<core::model::BlockValue>& values() const noexcept { return values_; }

    void accept() override;

private:
    enum Column { Name, Kind, Drawn, Least, Most, Step, Sizes, BothWays, Looks, Actions, ColumnCount };

    void fill();
    /// Takes over what the table says; false when something in it is wrong.
    [[nodiscard]] bool read();
    void removeParameter();
    void removeActions();

    core::model::BlockBehavior behavior_;
    std::vector<core::model::BlockValue> values_{};
    QTableWidget* table_{nullptr};
    QLabel* error_{nullptr};
    QPushButton* remove_{nullptr};
    QPushButton* clear_{nullptr};
    QCheckBox* aligns_{nullptr};      ///< null when the block has no alignment
    LooksButton* alignsIn_{nullptr};
};

} // namespace microcad::ui
