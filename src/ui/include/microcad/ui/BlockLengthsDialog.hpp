#pragma once

#include <microcad/core/model/BlockLengths.hpp>

#include <QDialog>

class QLabel;
class QPushButton;
class QTableWidget;

namespace microcad::ui {

/// BLOCKLENGTHS: names, limits and sizes of the lengths of the block being edited.
class BlockLengthsDialog final : public QDialog {
    Q_OBJECT

public:
    explicit BlockLengthsDialog(core::model::BlockLengths lengths, QWidget* parent = nullptr);

    [[nodiscard]] const core::model::BlockLengths& lengths() const noexcept { return lengths_; }

    void accept() override;

private:
    enum Column { Name, Drawn, Least, Most, Step, Sizes, BothWays, Stretches, ColumnCount };

    void fill();
    /// Takes over what the table says; false when something in it is wrong.
    [[nodiscard]] bool read();
    void removeLength();
    void removeStretches();

    core::model::BlockLengths lengths_;
    QTableWidget* table_{nullptr};
    QLabel* error_{nullptr};
    QPushButton* remove_{nullptr};
    QPushButton* clear_{nullptr};
};

} // namespace microcad::ui
