#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Entity.hpp>

#include <QDialog>
#include <functional>
#include <optional>
#include <vector>

class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QTableWidget;

namespace pongocad::ui {

/// AutoCAD-style "Layer Properties Manager" (LAYER / LAYER / LA).
///
/// The dialog edits a working copy of the layer table. Changes are pushed to the
/// document only through the apply callback (OK / Zastosuj), so the whole edit
/// session is a single undoable step (SetLayersCommand). With a sheet view it
/// has columns with the look of layers in that view only.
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
        QWidget* parent = nullptr,
        std::optional<core::model::SheetView> view = std::nullopt
    );
    ~LayerManagerDialog() override = default;

    /// The one given, with the changes made so far.
    [[nodiscard]] const std::optional<core::model::SheetView>& view() const noexcept { return view_; }

private:
    void buildUi();
    /// The columns of the view; one with nothing of its own shows the layer.
    void fillViewColumns(int row, const core::model::Layer& layer);
    /// Changes the look of the layer in the view.
    template <typename Change>
    void changeLook(core::model::LayerId layer, int column, Change change);
    /// Colours to choose from, then `other`; `current` is offered in the window of colours.
    void addColorActions(QMenu& menu, const core::model::ColorRgb& current, const std::function<void(core::model::ColorRgb)>& choose);
    void showViewMenu(int row, int column);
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
    std::optional<core::model::SheetView> view_;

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

} // namespace pongocad::ui
