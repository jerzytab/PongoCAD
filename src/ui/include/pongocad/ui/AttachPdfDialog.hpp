#pragma once

#include <pongocad/core/model/RasterImage.hpp>
#include <pongocad/core/model/Units.hpp>

#include <QDialog>
#include <QSizeF>
#include <QString>

#include <vector>

class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;

namespace pongocad::ui {

/// PDFATTACH: which page of a file, and how it looks. Its place is picked in the drawing.
class AttachPdfDialog final : public QDialog {
    Q_OBJECT

public:
    /// `pages` are their sizes in inches, at least one.
    AttachPdfDialog(
        const QString& file, std::vector<QSizeF> pages, const core::model::DrawingUnits& units, QWidget* parent = nullptr
    );

    [[nodiscard]] core::model::RasterImage image() const; ///< its corner at 0,0
    [[nodiscard]] bool locked() const;

private:
    void refresh();
    void showPreview();
    [[nodiscard]] QSizeF paper() const; ///< the chosen page in inches

    QString file_;
    std::vector<QSizeF> pages_;
    core::model::DrawingUnits units_;
    QLabel* preview_{nullptr};
    QSpinBox* page_{nullptr};
    QDoubleSpinBox* scale_{nullptr};
    QLabel* size_{nullptr};
    QDoubleSpinBox* rotation_{nullptr};
    QSpinBox* fade_{nullptr};
    QCheckBox* seeThrough_{nullptr};
    QCheckBox* locked_{nullptr};
};

} // namespace pongocad::ui
