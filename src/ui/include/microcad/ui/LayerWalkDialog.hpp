#pragma once

#include <microcad/core/model/Document.hpp>

#include <QDialog>
#include <functional>
#include <vector>

class QCheckBox;
class QLabel;
class QListWidget;

namespace microcad::ui {

/// SPACERWARSTW (LAYWALK): the drawing shows only the layers selected in the list.
class LayerWalkDialog final : public QDialog {
    Q_OBJECT

public:
    using Layers = std::vector<core::model::LayerId>;

    /// `show` is called with every new selection.
    LayerWalkDialog(const core::model::Document& document, std::function<void(const Layers&)> show, QWidget* parent = nullptr);

    [[nodiscard]] Layers selected() const;
    /// Whether the drawing should look as before once the dialog is closed.
    [[nodiscard]] bool restores() const;

private:
    void onSelectionChanged();

    std::function<void(const Layers&)> show_;
    QListWidget* list_{nullptr};
    QLabel* count_{nullptr};
    QCheckBox* restore_{nullptr};
};

} // namespace microcad::ui
