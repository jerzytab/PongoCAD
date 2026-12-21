#pragma once

#include <opencad2d/core/model/Block.hpp>
#include <opencad2d/tools/Tool.hpp>

#include <QDialog>
#include <QPixmap>
#include <QSize>

#include <functional>
#include <span>

class QCheckBox;
class QDoubleSpinBox;
class QListWidget;

namespace opencad2d::ui {

/// WSTAW: the block, its scale and rotation, before the point is picked.
class InsertBlockDialog final : public QDialog {
    Q_OBJECT

public:
    using Preview = std::function<QPixmap(const core::model::BlockPtr&, const QSize&)>;

    /// Blocks whose names start with "*", made up by other programs, are not offered.
    InsertBlockDialog(
        std::span<const core::model::BlockPtr> blocks,
        const tools::ToolSettings& settings,
        const Preview& preview,
        QWidget* parent = nullptr
    );

    /// The settings given, with the values chosen here.
    [[nodiscard]] tools::ToolSettings settings() const;

private:
    tools::ToolSettings settings_;
    QListWidget* blocks_{nullptr};
    QDoubleSpinBox* scaleX_{nullptr};
    QDoubleSpinBox* scaleY_{nullptr};
    QCheckBox* uniform_{nullptr};
    QDoubleSpinBox* rotation_{nullptr};
};

} // namespace opencad2d::ui
