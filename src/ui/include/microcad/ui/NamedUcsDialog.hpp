#pragma once

#include <microcad/core/model/Ucs.hpp>
#include <microcad/core/model/Units.hpp>

#include <QDialog>

class QLabel;
class QPushButton;
class QTableWidget;

namespace microcad::ui {

/// UCSMAN: the coordinate systems saved in the drawing. It edits a copy; the
/// caller puts state() in the drawing however the dialog is closed.
class NamedUcsDialog final : public QDialog {
    Q_OBJECT

public:
    NamedUcsDialog(core::model::UcsState state, const core::model::DrawingUnits& units, QWidget* parent = nullptr);

    [[nodiscard]] const core::model::UcsState& state() const noexcept { return state_; }

private:
    void fill(int selectedRow);
    void onSelectionChanged();
    void onEdited(int row, int column);
    void add();
    void remove();
    void use();
    [[nodiscard]] int row() const;

    core::model::UcsState state_;
    core::model::DrawingUnits units_;
    bool filling_{false};
    QTableWidget* table_{nullptr};
    QLabel* message_{nullptr};
    QPushButton* remove_{nullptr};
    QPushButton* use_{nullptr};
};

/// "UCS 1" or the first such name not taken yet.
[[nodiscard]] QString freeUcsName(const core::model::UcsState& state);

} // namespace microcad::ui
