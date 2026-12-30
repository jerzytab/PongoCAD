#pragma once

#include <pongocad/core/snap/SnapEngine.hpp>

#include <QDialog>

#include <vector>

class QCheckBox;

namespace pongocad::ui {

/// OSNAP: which points of objects the cursor is drawn to.
class ObjectSnapDialog final : public QDialog {
    Q_OBJECT

public:
    explicit ObjectSnapDialog(const core::snap::SnapSettings& settings, QWidget* parent = nullptr);

    [[nodiscard]] core::snap::SnapSettings settings() const;

private:
    void checkAll(bool checked);

    core::snap::SnapSettings settings_;
    QCheckBox* on_{nullptr};
    QCheckBox* pages_{nullptr}; ///< whether lines of PDF pages count, too
    std::vector<QCheckBox*> modes_; ///< as in kOsnapModes
};

} // namespace pongocad::ui
