#pragma once

#include <pongocad/core/model/BlockParameters.hpp>

#include <QDialog>
#include <QStringList>

#include <vector>

class QCheckBox;
class QLabel;
class QLineEdit;
class QTableWidget;

namespace pongocad::ui {

class LooksButton;

/// BLOOKUPTABLE: the table of properties of the block being edited. Each row
/// sets the chosen values at once and can have descriptions; without rows the
/// block has no table.
class BlockChoiceDialog final : public QDialog {
    Q_OBJECT

public:
    /// The block has something that canSet().
    explicit BlockChoiceDialog(core::model::BlockBehavior behavior, QWidget* parent = nullptr);

    [[nodiscard]] const core::model::BlockBehavior& behavior() const noexcept { return behavior_; }

    /// Whether the block has a value or looks that a table can set.
    [[nodiscard]] static bool canSet(const core::model::BlockBehavior& behavior) noexcept;

    void accept() override;

private:
    /// With the values as they are drawn.
    void addRow();
    void showColumns();
    /// As many columns as there are names in the field, with the texts they had.
    void changeTexts();
    /// Fills cells from the current one on with what a spreadsheet copied.
    void paste();
    [[nodiscard]] QStringList textNames() const;
    [[nodiscard]] int firstText() const noexcept { return static_cast<int>(used_.size()) + 1; }
    [[nodiscard]] QString cell(int row, int column) const;
    void setCell(int row, int column, const QString& text);
    /// A value of the column as it is shown: a number, or the text of a list.
    [[nodiscard]] QString shownValue(std::size_t column, double value) const;

    core::model::BlockBehavior behavior_;
    std::vector<core::model::BlockParameter> values_; ///< by columns, after the name; then the look, if there are any
    QLineEdit* name_{nullptr};
    std::vector<QCheckBox*> used_; ///< of the values and the look
    QLineEdit* texts_{nullptr};
    QStringList textsShown_;
    LooksButton* looks_{nullptr}; ///< only when the block has looks
    QTableWidget* table_{nullptr};
    QLabel* error_{nullptr};
};

} // namespace pongocad::ui
