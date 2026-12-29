#include <pongocad/ui/AttachImageDialog.hpp>

#include "AngleSpinBox.hpp"
#include "Translated.hpp"

#include <pongocad/ui/ImageStore.hpp>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace pongocad::ui {

namespace model = core::model;

namespace {

constexpr int kPreviewWidth = 420;
constexpr int kPreviewHeight = 220;

} // namespace

AttachImageDialog::AttachImageDialog(
    const QString& file, const QSize& pixels, const std::optional<PicturePlace>& known, double width, const model::DrawingUnits& units,
    QWidget* parent
)
    : QDialog{parent}, file_{file}, pixels_{pixels}, known_{known} {
    setWindowTitle(tl("Attach Image"));
    auto* layout = new QVBoxLayout{this};
    preview_ = new QLabel{tl("Loading..."), this};
    preview_->setObjectName(QStringLiteral("imagePreview"));
    preview_->setAlignment(Qt::AlignCenter);
    preview_->setFixedSize(kPreviewWidth, kPreviewHeight);
    layout->addWidget(preview_, 0, Qt::AlignHCenter);
    const auto native = QDir::toNativeSeparators(file);
    auto* path = new QLabel{this};
    path->setTextFormat(Qt::PlainText);
    path->setText(tl("%1\n%2 × %3 pixels")
                      .arg(path->fontMetrics().elidedText(native, Qt::ElideMiddle, kPreviewWidth))
                      .arg(pixels.width())
                      .arg(pixels.height()));
    path->setToolTip(native);
    layout->addWidget(path);

    auto* form = new QFormLayout;
    layout->addLayout(form);
    auto* own = new QRadioButton{
        known ? tl("By coordinates (%1)").arg(known->source) : tl("By coordinates (no .tfw, .jgw... file)"), this
    };
    own->setObjectName(QStringLiteral("imageOwnPlace"));
    own->setEnabled(known.has_value());
    pick_ = new QRadioButton{tl("I will pick a point in the drawing"), this};
    pick_->setObjectName(QStringLiteral("imagePick"));
    pick_->setToolTip(tl("The lower left corner of the image goes there"));
    (known ? own : pick_)->setChecked(true);
    form->addRow(tl("Position:"), own);
    form->addRow(QString{}, pick_);
    width_ = new QDoubleSpinBox{this};
    width_->setObjectName(QStringLiteral("imageWidth"));
    width_->setDecimals(4);
    width_->setRange(0.0001, 1e9);
    width_->setValue(width);
    width_->setToolTip(tl("In drawing units. The height follows from the proportions of the image."));
    form->addRow(tl("Width:"), width_);
    rotation_ = new AngleSpinBox{units, AngleSpinBox::Kind::Turn, this};
    rotation_->setObjectName(QStringLiteral("imageRotation"));
    form->addRow(tl("Rotation:"), rotation_);
    fade_ = new QSpinBox{this};
    fade_->setObjectName(QStringLiteral("imageFade"));
    fade_->setRange(0, 90);
    fade_->setSingleStep(10);
    fade_->setSuffix(QStringLiteral(" %"));
    fade_->setValue(40);
    fade_->setToolTip(tl("The more, the fainter the image and the clearer what you draw on it. You can change it later in Properties."));
    form->addRow(tl("Fade:"), fade_);
    if (!known) {
        auto* hint = new QLabel{tl(
            "The FITIMAGE command then sets the exact scale and position:\nyou pick two points known in the "
            "image and in the drawing."), this};
        form->addRow(QString{}, hint);
    }
    locked_ = new QCheckBox{tl("Lock the image so that it is not moved by accident"), this};
    locked_->setObjectName(QStringLiteral("imageLocked"));
    locked_->setChecked(true);
    locked_->setToolTip(tl("It goes to the locked layer “Podkład”. Fitting and clipping still work."));
    layout->addWidget(locked_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Ok)->setText(tl("Attach"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(pick_, &QRadioButton::toggled, this, [this] { refresh(); });
    connect(&ImageStore::instance(), &ImageStore::loaded, this, [this](const QString& loaded) {
        if (loaded == file_) {
            showPreview();
        }
    });
    refresh();
    showPreview();
}

void AttachImageDialog::refresh() {
    if (known_ && pick_->isChecked()) {
        width_->setValue(typedWidth_);
        rotation_->setValue(0.0);
    } else if (known_) {
        typedWidth_ = width_->value();
        width_->setValue(known_->u.length());
        rotation_->setValue(core::geometry::Angle::fromRadians(std::atan2(known_->u.y, known_->u.x)).degrees());
    }
    width_->setEnabled(pick_->isChecked());
    rotation_->setEnabled(pick_->isChecked());
}

void AttachImageDialog::showPreview() {
    auto& store = ImageStore::instance();
    const double shrink = std::max(static_cast<double>(pixels_.width()) / kPreviewWidth, static_cast<double>(pixels_.height()) / kPreviewHeight);
    const auto pieces = store.pieces(file_, QRect{{}, pixels_}, shrink);
    if (!pieces.empty()) {
        preview_->setPixmap(QPixmap::fromImage(pieces.front().image.scaled(preview_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
    } else if (store.state(file_) == ImageStore::State::Missing) {
        preview_->setText(tl("This image cannot be read."));
    }
}

model::RasterImage AttachImageDialog::image() const {
    model::RasterImage out;
    out.file = file_.toStdString();
    out.pixelsWide = pixels_.width();
    out.pixelsHigh = pixels_.height();
    out.fade = fade_->value();
    if (known_ && !pickPosition()) {
        out.position = known_->position;
        out.u = known_->u;
        out.v = known_->v;
    } else {
        out.u = core::geometry::Vec2::fromPolar(width_->value(), core::geometry::Angle::fromDegrees(rotation_->value()));
        out.v = out.u.perpCcw() * (static_cast<double>(pixels_.height()) / pixels_.width());
    }
    return out;
}

bool AttachImageDialog::pickPosition() const {
    return pick_->isChecked();
}

bool AttachImageDialog::locked() const {
    return locked_->isChecked();
}

} // namespace pongocad::ui
