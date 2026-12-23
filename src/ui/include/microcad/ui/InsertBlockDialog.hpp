#pragma once

#include <microcad/core/model/Block.hpp>
#include <microcad/tools/Tool.hpp>

#include <QDialog>
#include <QPixmap>
#include <QSize>

#include <functional>
#include <span>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QListWidget;

namespace microcad::ui {

/// INSERT: the block, its scale and rotation, before the point is picked.
class InsertBlockDialog final : public QDialog {
    Q_OBJECT

public:
    using Preview = std::function<QPixmap(const core::model::BlockPtr&, const QSize&)>;

    /// Blocks whose names start with "*", made up by other programs, are not offered.
    InsertBlockDialog(
        std::span<const core::model::BlockPtr> blocks,
        const tools::ToolSettings& settings,
        const Preview& preview,
        QWidget* parent = nullptr,
        const core::model::DrawingUnits& units = {}
    );

    /// The settings given, with the values chosen here.
    [[nodiscard]] tools::ToolSettings settings() const;

private:
    tools::ToolSettings settings_;
    QListWidget* blocks_{nullptr};
    QComboBox* look_{nullptr}; ///< hidden for blocks with just one
    QDoubleSpinBox* scaleX_{nullptr};
    QDoubleSpinBox* scaleY_{nullptr};
    QCheckBox* uniform_{nullptr};
    QDoubleSpinBox* rotation_{nullptr};
};

} // namespace microcad::ui
