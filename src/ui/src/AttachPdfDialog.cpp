#include <pongocad/ui/AttachPdfDialog.hpp>

#include "AngleSpinBox.hpp"
#include "PictureLook.hpp"
#include "Translated.hpp"

#include <pongocad/ui/ImageStore.hpp>
#include <pongocad/ui/ReadPdf.hpp>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLocale>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <utility>

namespace pongocad::ui {

namespace model = core::model;

namespace {

constexpr int kPreviewWidth = 420;
constexpr int kPreviewHeight = 260;
constexpr double kMillimetresPerInch = 25.4;

/// Without zeros at the end: 20,000 looks like twenty thousand.
class ScaleSpinBox final : public QDoubleSpinBox {
public:
    using QDoubleSpinBox::QDoubleSpinBox;
    [[nodiscard]] QString textFromValue(double value) const override {
        return locale().toString(value, 'f', QLocale::FloatingPointShortest);
    }
};

/// Of the drawing; one without a unit is taken for one in millimetres.
double millimetresOf(const model::DrawingUnits& units) {
    const auto all = model::insertUnits();
    const auto index = static_cast<std::size_t>(units.insertUnit);
    return index < all.size() && all[index].millimetres > 0.0 ? all[index].millimetres : 1.0;
}

} // namespace

AttachPdfDialog::AttachPdfDialog(const QString& file, std::vector<QSizeF> pages, const model::DrawingUnits& units, double seenWidth, QWidget* parent)
    : QDialog{parent}, file_{file}, pages_{std::move(pages)}, units_{units}, seenWidth_{seenWidth} {
    setWindowTitle(tl("Attach PDF"));
    auto* layout = new QVBoxLayout{this};
    preview_ = new QLabel{this};
    preview_->setObjectName(QStringLiteral("pdfPreview"));
    preview_->setAlignment(Qt::AlignCenter);
    preview_->setFixedSize(kPreviewWidth, kPreviewHeight);
    layout->addWidget(preview_, 0, Qt::AlignHCenter);
    const auto native = QDir::toNativeSeparators(file);
    auto* path = new QLabel{this};
    path->setTextFormat(Qt::PlainText);
    path->setText(path->fontMetrics().elidedText(native, Qt::ElideMiddle, kPreviewWidth));
    path->setToolTip(native);
    layout->addWidget(path);

    auto* form = new QFormLayout;
    layout->addLayout(form);
    page_ = new QSpinBox{this};
    page_->setObjectName(QStringLiteral("pdfPage"));
    page_->setRange(1, static_cast<int>(pages_.size()));
    page_->setSuffix(tl(" of %1").arg(pages_.size()));
    page_->setEnabled(pages_.size() > 1);
    form->addRow(tl("Page:"), page_);
    scale_ = new ScaleSpinBox{this};
    scale_->setObjectName(QStringLiteral("pdfScale"));
    scale_->setPrefix(QStringLiteral("1 : "));
    scale_->setDecimals(3);
    scale_->setRange(0.001, 1e7);
    scale_->setValue(1.0);
    scale_->setToolTip(tl("The scale that the page is drawn in, e.g. 1 : 500 for a map. Then its objects have their real size in the drawing."));
    form->addRow(tl("Scale of the page:"), scale_);
    size_ = new QLabel{this};
    size_->setObjectName(QStringLiteral("pdfSize"));
    form->addRow(tl("Size in the drawing:"), size_);
    about_ = new QLabel{this};
    about_->setObjectName(QStringLiteral("pdfAbout"));
    about_->setWordWrap(true);
    about_->hide();
    form->addRow(about_);
    rotation_ = new AngleSpinBox{units, AngleSpinBox::Kind::Turn, this};
    rotation_->setObjectName(QStringLiteral("pdfRotation"));
    form->addRow(tl("Rotation:"), rotation_);
    fade_ = new QSpinBox{this};
    fade_->setObjectName(QStringLiteral("pdfFade"));
    fade_->setRange(0, 90);
    fade_->setSingleStep(10);
    fade_->setSuffix(QStringLiteral(" %"));
    fade_->setValue(30);
    fade_->setToolTip(tl("The more, the fainter the page and the clearer what you draw on it. You can change it later in Properties."));
    form->addRow(tl("Fade:"), fade_);
    seeThrough_ = new QCheckBox{tl("Without the white of the paper"), this};
    seeThrough_->setObjectName(QStringLiteral("pdfSeeThrough"));
    seeThrough_->setChecked(true);
    seeThrough_->setToolTip(tl("On a dark background dark lines are shown light. Turn it off for scans and photos."));
    layout->addWidget(seeThrough_);
    locked_ = new QCheckBox{tl("Lock the page so that it is not moved by accident"), this};
    locked_->setObjectName(QStringLiteral("pdfLocked"));
    locked_->setChecked(true);
    locked_->setToolTip(tl("It goes to the locked layer “Podkład”. Fitting and clipping still work."));
    layout->addWidget(locked_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Ok)->setText(tl("Attach"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(page_, &QSpinBox::valueChanged, this, [this] {
        proposeScale();
        refresh();
        showPreview();
    });
    connect(scale_, &QDoubleSpinBox::valueChanged, this, [this] {
        ownScale_ = true;
        about_->hide();
        refresh();
    });
    connect(&ImageStore::instance(), &ImageStore::loaded, this, [this](const QString& loaded) {
        if (loaded == file_) {
            showPreview();
        }
    });
    proposeScale();
    refresh();
    showPreview();
}

void AttachPdfDialog::proposeScale() {
    if (ownScale_ || seenWidth_ <= 0.0) {
        return;
    }
    constexpr double kTooSmall = 0.02; // of the view
    constexpr double kGoodPart = 0.5;
    const double real = paper().width() * kMillimetresPerInch / millimetresOf(units_);
    double scale = 1.0;
    QString about;
    if (const auto written = scaleOnPdfPage(file_, page_->value())) {
        scale = *written;
        about = tl("The scale was read from the page. Check it.");
    } else if (real < seenWidth_ * kTooSmall) {
        const double wanted = std::min(seenWidth_ * kGoodPart / real, scale_->maximum());
        const double power = std::pow(10.0, std::floor(std::log10(wanted)));
        scale = power * (wanted >= 5.0 * power ? 5.0 : wanted >= 2.0 * power ? 2.0 : 1.0);
        about = tl("There is no scale on the page. This one only lets the page be seen: type the right one, or fit the page later with two points (FITIMAGE).");
    }
    const QSignalBlocker quiet{scale_};
    scale_->setValue(scale);
    about_->setText(about);
    about_->setVisible(!about.isEmpty());
}

void AttachPdfDialog::proposeFade(int percent) {
    fade_->setValue(percent);
}

QSizeF AttachPdfDialog::paper() const {
    return pages_[static_cast<std::size_t>(page_->value()) - 1];
}

void AttachPdfDialog::refresh() {
    const auto placed = image();
    size_->setText(QStringLiteral("%1 × %2").arg(
        QString::fromStdString(model::formatLength(units_, placed.width(), model::Zeros::Trim)),
        QString::fromStdString(model::formatLength(units_, placed.height(), model::Zeros::Trim))
    ));
}

void AttachPdfDialog::showPreview() {
    auto& store = ImageStore::instance();
    const PictureSource source{file_, page_->value()};
    const auto state = store.state(source);
    if (state != ImageStore::State::Ready) {
        preview_->setText(state == ImageStore::State::Loading ? tl("Loading...") : tl("This page cannot be read."));
        return;
    }
    const auto size = store.size(source);
    const double shrink = std::max(static_cast<double>(size.width()) / kPreviewWidth, static_cast<double>(size.height()) / kPreviewHeight);
    const auto pieces = store.pieces(source, QRect{{}, size}, shrink);
    preview_->setPixmap(QPixmap::fromImage(
        onWhite(pieces.front().image).scaled(preview_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)
    ));
}

model::RasterImage AttachPdfDialog::image() const {
    model::RasterImage out;
    const auto inches = paper();
    out.file = file_.toStdString();
    out.page = page_->value();
    out.pixelsWide = model::RasterImage::pagePixels(inches.width());
    out.pixelsHigh = model::RasterImage::pagePixels(inches.height());
    const double factor = kMillimetresPerInch * scale_->value() / millimetresOf(units_);
    out.u = core::geometry::Vec2::fromPolar(inches.width() * factor, core::geometry::Angle::fromDegrees(rotation_->value()));
    out.v = out.u.perpCcw() * (inches.height() / inches.width());
    out.fade = fade_->value();
    out.transparent = seeThrough_->isChecked();
    return out;
}

bool AttachPdfDialog::locked() const {
    return locked_->isChecked();
}

} // namespace pongocad::ui
