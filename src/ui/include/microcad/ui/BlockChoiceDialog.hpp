#pragma once

#include <microcad/core/model/BlockParameters.hpp>

#include <QDialog>

#include <vector>

class QCheckBox;
class QLabel;
class QLineEdit;
class QTableWidget;

namespace microcad::ui {

class LooksButton;

/// BLOOKUPTABLE: the list of sizes of the block being edited. Each row sets
/// the chosen lengths at once; without rows the block has no list.
class BlockChoiceDialog final : public QDialog {
    Q_OBJECT

public:
    /// The block has at least one length.
    explicit BlockChoiceDialog(core::model::BlockBehavior behavior, QWidget* parent = nullptr);

    [[nodiscard]] const core::model::BlockBehavior& behavior() const noexcept { return behavior_; }

    void accept() override;

private:
    /// With the lengths as they are drawn.
    void addRow();
    void showColumns();

    core::model::BlockBehavior behavior_;
    std::vector<core::model::BlockParameter> lengths_; ///< by columns, after the name
    QLineEdit* name_{nullptr};
    std::vector<QCheckBox*> used_;
    LooksButton* looks_{nullptr}; ///< only when the block has looks
    QTableWidget* table_{nullptr};
    QLabel* error_{nullptr};
};

} // namespace microcad::ui
