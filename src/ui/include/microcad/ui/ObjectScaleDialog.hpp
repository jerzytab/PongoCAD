#pragma once

#include <QDialog>

#include <vector>

class QListWidget;

namespace microcad::ui {

/// OBJECTSCALE: the scales in which the selected annotative objects are shown.
class ObjectScaleDialog final : public QDialog {
    Q_OBJECT

public:
    /// `chosen` is checked in the list; those that are not `offered` are added to it.
    ObjectScaleDialog(std::vector<double> offered, const std::vector<double>& chosen, double current, QWidget* parent = nullptr);

    [[nodiscard]] std::vector<double> scales() const;

private:
    void addScale(double scale, bool chosen);
    void askForScale();

    QListWidget* list_{nullptr};
};

} // namespace microcad::ui
