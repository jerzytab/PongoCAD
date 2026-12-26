#include <pongocad/ui/ImageAdjustDialog.hpp>

#include <pongocad/ui/ImageStore.hpp>

#include "PictureLook.hpp"
#include "Translated.hpp"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

namespace pongocad::ui {

namespace {

constexpr QSize kSample{360, 220};
using Image = core::model::RasterImage;

} // namespace

ImageAdjustDialog::ImageAdjustDialog(const Image& image, QWidget* parent) : QDialog{parent} {
    setWindowTitle(tl("Image Adjust"));
    auto* layout = new QVBoxLayout{this};
    sample_ = new QLabel{this};
    sample_->setObjectName(QStringLiteral("imageSample"));
    sample_->setAlignment(Qt::AlignCenter);
    sample_->setFixedHeight(kSample.height());
    sample_->setMinimumWidth(kSample.width());
    layout->addWidget(sample_);

    const auto file = QString::fromStdString(image.file);
    if (const auto size = pictureSize(file)) {
        if (auto read = readPicture(file, QRect{{}, *size}, size->scaled(kSample, Qt::KeepAspectRatio).boundedTo(*size))) {
            picture_ = std::move(*read);
        }
    }

    auto* form = new QFormLayout;
    layout->addLayout(form);
    brightness_ = addSlider("adjustBrightness", tl("Brightness:"), image.brightness, *form);
    contrast_ = addSlider("adjustContrast", tl("Contrast:"), image.contrast, *form);
    fade_ = addSlider("adjustFade", tl("Fade:"), image.fade, *form);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Reset, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    auto* reset = buttons->button(QDialogButtonBox::Reset);
    reset->setText(tl("Reset"));
    reset->setObjectName(QStringLiteral("adjustReset"));
    reset->setToolTip(tl("As in the file"));
    connect(reset, &QPushButton::clicked, this, [this] {
        brightness_->setValue(Image::kNormal);
        contrast_->setValue(Image::kNormal);
        fade_->setValue(0);
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    showSample();
}

QSlider* ImageAdjustDialog::addSlider(const char* name, const QString& label, int value, QFormLayout& form) {
    auto* row = new QHBoxLayout;
    auto* slider = new QSlider{Qt::Horizontal, this};
    slider->setObjectName(QLatin1String{name});
    slider->setRange(0, 100);
    slider->setValue(value);
    auto* number = new QSpinBox{this};
    number->setRange(0, 100);
    number->setValue(value);
    connect(slider, &QSlider::valueChanged, number, &QSpinBox::setValue);
    connect(number, &QSpinBox::valueChanged, slider, &QSlider::setValue);
    connect(slider, &QSlider::valueChanged, this, [this] { showSample(); });
    row->addWidget(slider, 1);
    row->addWidget(number);
    form.addRow(label, row);
    return slider;
}

void ImageAdjustDialog::showSample() {
    if (picture_.isNull()) {
        sample_->setText(tl("The file of the image is missing."));
        return;
    }
    if (fade_ == nullptr) {
        return; // still being built
    }
    QImage out{picture_.size(), QImage::Format_RGB32};
    out.fill(palette().color(QPalette::Window));
    QPainter painter{&out};
    painter.setOpacity(1.0 - fade_->value() / 100.0);
    painter.drawImage(0, 0, withLook(picture_, brightness_->value(), contrast_->value()));
    painter.end();
    sample_->setPixmap(QPixmap::fromImage(out));
}

Image ImageAdjustDialog::adjusted(Image image) const {
    image.brightness = brightness_->value();
    image.contrast = contrast_->value();
    image.fade = fade_->value();
    return image;
}

} // namespace pongocad::ui
