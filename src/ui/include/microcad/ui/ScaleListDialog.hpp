#pragma once

#include <QDialog>

#include <functional>
#include <optional>
#include <vector>

class QListWidget;
class QPushButton;

namespace microcad::ui {

/// SCALELISTEDIT: the scales the drawing offers for viewports, annotations and printing.
class ScaleListDialog final : public QDialog {
    Q_OBJECT

public:
    explicit ScaleListDialog(std::vector<double> scales, QWidget* parent = nullptr);

    /// From the largest.
    [[nodiscard]] const std::vector<double>& scales() const noexcept { return scales_; }

    std::function<std::optional<double>()> ask;

private:
    void fill(double selected);
    void add();
    void remove();

    std::vector<double> scales_;
    QListWidget* list_{nullptr};
    QPushButton* remove_{nullptr};
};

} // namespace microcad::ui
