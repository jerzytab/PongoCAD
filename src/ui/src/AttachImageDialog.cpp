#include <microcad/ui/AttachImageDialog.hpp>

#include "AngleSpinBox.hpp"

#include <microcad/ui/ImageStore.hpp>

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

namespace microcad::ui {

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
    setWindowTitle(QStringLiteral("Dołącz obraz"));
    auto* layout = new QVBoxLayout{this};
    preview_ = new QLabel{QStringLiteral("Wczytywanie..."), this};
    preview_->setObjectName(QStringLiteral("imagePreview"));
    preview_->setAlignment(Qt::AlignCenter);
    preview_->setFixedSize(kPreviewWidth, kPreviewHeight);
    layout->addWidget(preview_, 0, Qt::AlignHCenter);
    const auto native = QDir::toNativeSeparators(file);
    auto* path = new QLabel{this};
    path->setTextFormat(Qt::PlainText);
    path->setText(QStringLiteral("%1\n%2 × %3 pikseli")
                      .arg(path->fontMetrics().elidedText(native, Qt::ElideMiddle, kPreviewWidth))
                      .arg(pixels.width())
                      .arg(pixels.height()));
    path->setToolTip(native);
    layout->addWidget(path);

    auto* form = new QFormLayout;
    layout->addLayout(form);
    auto* own = new QRadioButton{
        known ? QStringLiteral("Według współrzędnych (%1)").arg(known->source) : QStringLiteral("Według współrzędnych (brak pliku .tfw, .jgw...)"), this
    };
    own->setObjectName(QStringLiteral("imageOwnPlace"));
    own->setEnabled(known.has_value());
    pick_ = new QRadioButton{QStringLiteral("Wskażę punkt na rysunku"), this};
    pick_->setObjectName(QStringLiteral("imagePick"));
    pick_->setToolTip(QStringLiteral("Trafi tam lewy dolny narożnik obrazu"));
    (known ? own : pick_)->setChecked(true);
    form->addRow(QStringLiteral("Położenie:"), own);
    form->addRow(QString{}, pick_);
    width_ = new QDoubleSpinBox{this};
    width_->setObjectName(QStringLiteral("imageWidth"));
    width_->setDecimals(4);
    width_->setRange(0.0001, 1e9);
    width_->setValue(width);
    width_->setToolTip(QStringLiteral("W jednostkach rysunku. Wysokość wynika z proporcji obrazu."));
    form->addRow(QStringLiteral("Szerokość:"), width_);
    rotation_ = new AngleSpinBox{units, AngleSpinBox::Kind::Turn, this};
    rotation_->setObjectName(QStringLiteral("imageRotation"));
    form->addRow(QStringLiteral("Obrót:"), rotation_);
    fade_ = new QSpinBox{this};
    fade_->setObjectName(QStringLiteral("imageFade"));
    fade_->setRange(0, 90);
    fade_->setSingleStep(10);
    fade_->setSuffix(QStringLiteral(" %"));
    fade_->setValue(40);
    fade_->setToolTip(QStringLiteral("Im więcej, tym słabiej widać obraz, a lepiej to, co na nim rysujesz. Zmienisz to później we Właściwościach."));
    form->addRow(QStringLiteral("Przyciemnienie:"), fade_);
    if (!known) {
        auto* hint = new QLabel{QStringLiteral("Dokładną skalę i położenie nada potem polecenie DOPASUJOBRAZ:\nwskażesz dwa punkty znane na obrazie i na rysunku."), this};
        form->addRow(QString{}, hint);
    }
    locked_ = new QCheckBox{QStringLiteral("Zablokuj obraz, żeby go przypadkiem nie przesunąć"), this};
    locked_->setObjectName(QStringLiteral("imageLocked"));
    locked_->setChecked(true);
    locked_->setToolTip(QStringLiteral("Trafi na zablokowaną warstwę „Podkład”. Dopasowanie i przycinanie nadal działa."));
    layout->addWidget(locked_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Dołącz"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Anuluj"));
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
        preview_->setText(QStringLiteral("Nie można odczytać tego obrazu."));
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

} // namespace microcad::ui
