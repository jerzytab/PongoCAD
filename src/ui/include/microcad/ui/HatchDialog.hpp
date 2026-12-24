#pragma once

#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/tools/Tool.hpp>

#include <QColor>
#include <QDialog>
#include <QPixmap>
#include <QSize>
#include <QString>

#include <string>

class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QPushButton;

namespace microcad::ui {

/// A sample of the pattern at scale 1; one too large or too dense for it is fitted.
[[nodiscard]] QPixmap hatchSwatch(
    const core::geometry::HatchPattern& pattern, const QSize& size, qreal devicePixelRatio, const QColor& color
);

/// HATCH: pattern, scale and angle, before the areas are picked.
class HatchDialog final : public QDialog {
    Q_OBJECT

public:
    explicit HatchDialog(
        const tools::ToolSettings& settings, QWidget* parent = nullptr, const core::model::DrawingUnits& units = {}
    );

    /// The settings given, with the values chosen here.
    [[nodiscard]] tools::ToolSettings settings() const;
    /// Those already drawn are to be changed.
    void setEditing();
    /// Lists the patterns there are now and chooses the one with this name.
    void refresh(const std::string& choose);

signals:
    void loadRequested();
    void removeRequested(const QString& name);

private:
    QLabel* hint_{nullptr};
    QPushButton* ok_{nullptr};
    tools::ToolSettings settings_;
    QListWidget* patterns_{nullptr};
    QPushButton* remove_{nullptr};
    QDoubleSpinBox* scale_{nullptr};
    QDoubleSpinBox* rotation_{nullptr};
};

} // namespace microcad::ui
