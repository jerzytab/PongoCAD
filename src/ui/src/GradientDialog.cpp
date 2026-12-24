#include <microcad/ui/GradientDialog.hpp>

#include <microcad/tools/EntityProperties.hpp>
#include <microcad/ui/CadIcons.hpp>

#include "GradientBrush.hpp"

#include <QCheckBox>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include <utility>

#include "AngleSpinBox.hpp"
#include "Translated.hpp"

namespace microcad::ui {

namespace geo = core::geometry;

namespace {

constexpr QSize kSwatch{84, 44};

QColor shown(const geo::Rgb& color) {
    return QColor{color.r, color.g, color.b};
}

} // namespace

QPixmap gradientSwatch(const geo::HatchGradient& gradient, double degrees, const QSize& size, qreal devicePixelRatio) {
    QPixmap pixmap{(QSizeF{size} * devicePixelRatio).toSize()};
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(Qt::transparent);
    geo::Hatch sample;
    sample.loops = {geo::Polyline::makeRectangle(
        {0, 0}, {static_cast<double>(size.width()), static_cast<double>(size.height())}
    )};
    sample.gradient = gradient;
    sample.rotation = geo::Angle::fromDegrees(degrees);
    if (const auto fill = sample.gradientFill()) {
        QPainter painter{&pixmap};
        const auto place = [&](const geo::Vec2& p) { return QPointF{p.x, size.height() - p.y}; };
        painter.fillRect(QRectF{QPointF{}, QSizeF{size}}, gradientBrush(*fill, place));
    }
    return pixmap;
}

GradientDialog::GradientDialog(
    const tools::ToolSettings& settings, QWidget* parent, const core::model::DrawingUnits& units
)
    : QDialog{parent}, settings_{settings} {
    setWindowTitle(QStringLiteral("Gradient"));
    auto* layout = new QVBoxLayout{this};

    shapes_ = new QListWidget{this};
    shapes_->setObjectName(QStringLiteral("gradientShapes"));
    shapes_->setIconSize(kSwatch);
    shapes_->setMinimumSize(340, 260);
    for (const auto name : tools::gradientShapeNames()) {
        shapes_->addItem(tl(name));
    }
    shapes_->setCurrentRow(static_cast<int>(settings.gradient.shape));
    layout->addWidget(shapes_, 1);

    auto* form = new QFormLayout;
    first_ = new QPushButton{this};
    first_->setObjectName(QStringLiteral("gradientFirst"));
    form->addRow(tl("Color 1:"), first_);
    second_ = new QPushButton{this};
    second_->setObjectName(QStringLiteral("gradientSecond"));
    form->addRow(tl("Color 2:"), second_);
    auto* swap = new QPushButton{tl("Swap Colors"), this};
    swap->setObjectName(QStringLiteral("gradientSwap"));
    form->addRow(QString{}, swap);
    rotation_ = new AngleSpinBox{units, AngleSpinBox::Kind::Direction, this};
    rotation_->setObjectName(QStringLiteral("gradientRotation"));
    rotation_->setValue(settings.gradientRotation);
    form->addRow(tl("Angle:"), rotation_);
    centered_ = new QCheckBox{tl("Centered"), this};
    centered_->setObjectName(QStringLiteral("gradientCentered"));
    centered_->setChecked(settings.gradient.centered);
    centered_->setToolTip(tl("When not checked, the gradient is shifted up and to the left"));
    form->addRow(QString{}, centered_);
    layout->addLayout(form);

    hint_ = new QLabel{
        tl(
            "After confirming, pick a point inside an area.\nObjects selected before are filled at once."),
        this
    };
    layout->addWidget(hint_);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    ok_ = buttons->button(QDialogButtonBox::Ok);
    ok_->setText(tl("Fill"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(shapes_, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
    connect(first_, &QPushButton::clicked, this, [this] { chooseColor(settings_.gradient.first); });
    connect(second_, &QPushButton::clicked, this, [this] { chooseColor(settings_.gradient.second); });
    connect(swap, &QPushButton::clicked, this, [this] {
        std::swap(settings_.gradient.first, settings_.gradient.second);
        refresh();
    });
    connect(rotation_, &QDoubleSpinBox::valueChanged, this, [this] { refresh(); });
    connect(centered_, &QCheckBox::toggled, this, [this] { refresh(); });
    layout->addWidget(buttons);
    refresh();
}

void GradientDialog::setColors(const geo::Rgb& first, const geo::Rgb& second) {
    settings_.gradient.first = first;
    settings_.gradient.second = second;
    refresh();
}

void GradientDialog::chooseColor(geo::Rgb& color) {
    const QColor chosen = QColorDialog::getColor(shown(color), this, tl("Select Gradient Color"));
    if (chosen.isValid()) {
        color = {static_cast<std::uint8_t>(chosen.red()), static_cast<std::uint8_t>(chosen.green()),
                 static_cast<std::uint8_t>(chosen.blue())};
        refresh();
    }
}

void GradientDialog::refresh() {
    auto sample = settings().gradient;
    for (int row = 0; row < shapes_->count(); ++row) {
        sample.shape = static_cast<geo::GradientShape>(row);
        const auto swatch = gradientSwatch(sample, rotation_->value(), kSwatch, devicePixelRatioF());
        QIcon icon{swatch};
        icon.addPixmap(swatch, QIcon::Selected); // not tinted, the colours matter
        shapes_->item(row)->setIcon(icon);
    }
    const std::pair<QPushButton*, geo::Rgb> buttons[]{{first_, sample.first}, {second_, sample.second}};
    for (const auto& [button, color] : buttons) {
        button->setIcon(CadIcons::colorSwatchIcon(shown(color)));
        button->setText(QStringLiteral("%1, %2, %3").arg(color.r).arg(color.g).arg(color.b));
    }
}

void GradientDialog::setEditing() {
    setWindowTitle(tl("Edit Gradient"));
    hint_->hide();
    ok_->setText(tl("Change"));
}

tools::ToolSettings GradientDialog::settings() const {
    auto result = settings_;
    if (shapes_->currentRow() >= 0) {
        result.gradient.shape = static_cast<geo::GradientShape>(shapes_->currentRow());
    }
    result.gradient.centered = centered_->isChecked();
    result.gradientRotation = rotation_->value();
    return result;
}

} // namespace microcad::ui
