#pragma once

#include <pongocad/core/model/RasterImage.hpp>
#include <pongocad/core/model/Units.hpp>
#include <pongocad/ui/WorldFile.hpp>

#include <QDialog>
#include <QSize>
#include <QString>

#include <optional>

class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QRadioButton;
class QSpinBox;

namespace pongocad::ui {

/// IMAGEATTACH: how a chosen picture is placed in the drawing.
class AttachImageDialog final : public QDialog {
    Q_OBJECT

public:
    /// `width` is offered for a picture without coordinates of its own.
    AttachImageDialog(
        const QString& file, const QSize& pixels, const std::optional<PicturePlace>& known, double width,
        const core::model::DrawingUnits& units, QWidget* parent = nullptr
    );

    [[nodiscard]] core::model::RasterImage image() const; ///< its corner at 0,0 when the place is to be picked
    [[nodiscard]] bool pickPosition() const;
    [[nodiscard]] bool locked() const;

private:
    void showPreview();
    void refresh();

    QString file_;
    QSize pixels_;
    std::optional<PicturePlace> known_;
    double typedWidth_{0.0}; ///< while that of `known_` is shown
    QLabel* preview_{nullptr};
    QRadioButton* pick_{nullptr};
    QDoubleSpinBox* width_{nullptr};
    QDoubleSpinBox* rotation_{nullptr};
    QSpinBox* fade_{nullptr};
    QCheckBox* locked_{nullptr};
};

} // namespace pongocad::ui
