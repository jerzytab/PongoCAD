#pragma once

#include <microcad/ui/Transmit.hpp>

#include <QDialog>

class QCheckBox;
class QLabel;
class QTreeWidget;

namespace microcad::ui {

/// ETRANSMIT: shows what goes into the package and asks what to add. Files that
/// hyperlinks lead to can be chosen one by one.
class TransmitDialog final : public QDialog {
    Q_OBJECT

public:
    TransmitDialog(const TransmitDrawing& drawing, std::vector<TransmitFile> files, QWidget* parent = nullptr);

    /// With what the user has chosen.
    [[nodiscard]] const std::vector<TransmitFile>& files() const noexcept { return files_; }

    [[nodiscard]] TransmitExtras extras() const;

private:
    void addRows(const QString& drawingName);
    void addFonts(const core::model::Document& document);
    void showChosen();

    std::vector<TransmitFile> files_;
    QTreeWidget* list_{nullptr};
    QLabel* missing_{nullptr};
    QCheckBox* fonts_{nullptr};
    QCheckBox* dxf_{nullptr};
    QCheckBox* pdf_{nullptr};
};

} // namespace microcad::ui
