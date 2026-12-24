#pragma once

#include <microcad/core/model/RasterImage.hpp>

#include <QDialog>
#include <QImage>

class QFormLayout;
class QLabel;
class QSlider;

namespace microcad::ui {

/// IMAGEADJUST: how bright, contrasting and faint attached images are.
class ImageAdjustDialog final : public QDialog {
    Q_OBJECT

public:
    /// `image` gives the values to start from and the picture of the sample.
    explicit ImageAdjustDialog(const core::model::RasterImage& image, QWidget* parent = nullptr);

    /// `image` with the values chosen here.
    [[nodiscard]] core::model::RasterImage adjusted(core::model::RasterImage image) const;

private:
    QSlider* addSlider(const char* name, const QString& label, int value, QFormLayout& form);
    void showSample();

    QImage picture_; ///< small; empty when the file is missing
    QLabel* sample_{nullptr};
    QSlider* brightness_{nullptr};
    QSlider* contrast_{nullptr};
    QSlider* fade_{nullptr};
};

} // namespace microcad::ui
