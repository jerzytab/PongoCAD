#pragma once

#include <microcad/ui/Transmit.hpp>

#include <QDialog>

class QCheckBox;

namespace microcad::ui {

/// ETRANSMIT: shows what goes into the package and asks what to add.
class TransmitDialog final : public QDialog {
    Q_OBJECT

public:
    TransmitDialog(const QString& drawingName, const std::vector<TransmitFile>& files, bool hasLayouts, QWidget* parent = nullptr);

    [[nodiscard]] TransmitExtras extras() const;

private:
    QCheckBox* dxf_{nullptr};
    QCheckBox* pdf_{nullptr};
};

} // namespace microcad::ui
