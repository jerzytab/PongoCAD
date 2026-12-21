#pragma once

#include <opencad2d/core/model/Document.hpp>
#include <opencad2d/core/model/Entity.hpp>

#include <QDialog>
#include <functional>
#include <vector>

class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace opencad2d::ui {

/// AutoCAD-style "Menedżer właściwości warstw" (LAYER / WARSTWA / LA).
///
/// The dialog edits a working copy of the layer table. Changes are pushed to the
/// document only through the apply callback (OK / Zastosuj), so the whole edit
/// session is a single undoable step (SetLayersCommand).
class LayerManagerDialog final : public QDialog {
    Q_OBJECT

public:
    using ApplyCallback = std::function<void(
        const std::vector<core::model::Layer>& layers,
        core::model::LayerId activeLayer
    )>;

    LayerManagerDialog(
        const core::model::Document& document,
        ApplyCallback onApply,
        QWidget* parent = nullptr
    );
    ~LayerManagerDialog() override = default;

private:
    void buildUi();
    void rebuildTable();
    void applyFilter();
    void updateHeaderAndStatus();
    void showInfo(const QString& message, bool isError = false);

    void onNewLayer();
    void onDeleteLayer();
    void onSetCurrent();
    void onCellClicked(int row, int column);
    void onCellDoubleClicked(int row, int column);
    void onNameEdited(int row, int column);
    void showColorMenu(int row);
    void showLineStyleMenu(int row, int column);
    void applyChanges();

    [[nodiscard]] core::model::Layer* layerAtRow(int row) noexcept;
    [[nodiscard]] int rowOfLayer(core::model::LayerId id) const noexcept;
    [[nodiscard]] core::model::LayerId allocateLayerId() noexcept;
    [[nodiscard]] bool isNameTaken(const std::string& name, core::model::LayerId except) const noexcept;

    const core::model::Document& document_;
    ApplyCallback onApply_;

    std::vector<core::model::Layer> layers_{};
    core::model::LayerId activeLayer_{};
    std::uint64_t nextLayerId_{1};
    bool dirty_{false};
    bool rebuilding_{false};

    QTableWidget* table_{nullptr};
    QLabel* currentLayerLabel_{nullptr};
    QLabel* statusLabel_{nullptr};
    QLabel* infoLabel_{nullptr};
    QLineEdit* filterEdit_{nullptr};
    QPushButton* applyBtn_{nullptr};
};

} // namespace opencad2d::ui
