#pragma once

#include <microcad/core/model/Document.hpp>

#include <QDialog>
#include <optional>
#include <vector>

class QCheckBox;
class QLabel;
class QPushButton;
class QTableWidget;

namespace microcad::ui {

/// STANWARSTW (LAYERSTATE): saves the settings of the layers under a name and
/// brings them back. It edits a copy; the caller puts states() in the drawing
/// however the dialog is closed, and then restores toRestore().
class LayerStateDialog final : public QDialog {
    Q_OBJECT

public:
    explicit LayerStateDialog(const core::model::Document& document, QWidget* parent = nullptr);

    [[nodiscard]] const std::vector<core::model::LayerState>& states() const noexcept { return states_; }
    [[nodiscard]] const std::optional<core::model::LayerState>& toRestore() const noexcept { return toRestore_; }
    [[nodiscard]] core::model::LayerStateParts parts() const;

private:
    void fill(int selectedRow);
    void onSelectionChanged();
    void onEdited(int row, int column);
    void addState();
    void updateState();
    void removeState();
    void restoreState();
    [[nodiscard]] int row() const;

    const core::model::Document& document_;
    std::vector<core::model::LayerState> states_;
    std::optional<core::model::LayerState> toRestore_{};
    bool filling_{false};
    QTableWidget* table_{nullptr};
    QLabel* message_{nullptr};
    QPushButton* update_{nullptr};
    QPushButton* remove_{nullptr};
    QPushButton* restore_{nullptr};
    QCheckBox* visible_{nullptr};
    QCheckBox* frozen_{nullptr};
    QCheckBox* locked_{nullptr};
    QCheckBox* color_{nullptr};
    QCheckBox* linetype_{nullptr};
    QCheckBox* lineweight_{nullptr};
    QCheckBox* printed_{nullptr};
    QCheckBox* othersOff_{nullptr};
};

} // namespace microcad::ui
