#include <pongocad/ui/Theme.hpp>

#include <pongocad/ui/HatchDialog.hpp>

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

#include <algorithm>
#include <cmath>

#include "AngleSpinBox.hpp"
#include "Translated.hpp"

namespace pongocad::ui {

namespace geo = core::geometry;

QPixmap hatchSwatch(const geo::HatchPattern& pattern, const QSize& size, qreal devicePixelRatio, const QColor& color) {
    QPixmap pixmap{(QSizeF{size} * devicePixelRatio).toSize()};
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(QColor{Shade{0xff1e1f22}});
    QPainter painter{&pixmap};
    painter.setRenderHint(QPainter::Antialiasing);
    if (pattern.isSolid()) {
        painter.fillRect(QRectF{QPointF{}, QSizeF{size}}, color);
        return pixmap;
    }
    geo::Hatch sample;
    sample.pattern = pattern;
    double pixelsPerMm = 2.2;
    if (const double spacing = sample.lineSpacing(); std::isfinite(spacing)) {
        pixelsPerMm = std::clamp(pixelsPerMm, 2.0 / sample.visibleSpacing(), std::max(2.0, size.height() / 2.0) / spacing);
    }
    sample.loops = {geo::Polyline::makeRectangle({0, 0}, {size.width() / pixelsPerMm, size.height() / pixelsPerMm})};
    painter.setPen(QPen{color, 1.0});
    constexpr std::size_t kLimit = 5'000;
    if (const auto lines = sample.patternLines(kLimit)) {
        const auto place = [&](const geo::Vec2& p) {
            return QPointF{p.x * pixelsPerMm, size.height() - p.y * pixelsPerMm};
        };
        for (const auto& line : *lines) {
            if (geo::areClose(line.start, line.end)) {
                painter.drawEllipse(place(line.start), 0.4, 0.4);
            } else {
                painter.drawLine(place(line.start), place(line.end));
            }
        }
    }
    return pixmap;
}

HatchDialog::HatchDialog(
    const tools::ToolSettings& settings, QWidget* parent, const core::model::DrawingUnits& units
) : QDialog{parent}, settings_{settings} {
    setWindowTitle(tl("Hatch"));
    auto* layout = new QVBoxLayout{this};

    constexpr QSize kSwatch{84, 44};
    patterns_ = new QListWidget{this};
    patterns_->setObjectName(QStringLiteral("hatchPatterns"));
    patterns_->setIconSize(kSwatch);
    patterns_->setMinimumSize(430, 340);
    patterns_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(patterns_, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
    layout->addWidget(patterns_, 1);

    auto* files = new QHBoxLayout;
    auto* load = new QPushButton{tl("Load from File...")};
    load->setObjectName(QStringLiteral("hatchLoad"));
    load->setToolTip(tl("Adds patterns from an AutoCAD .pat file. They stay for all drawings."));
    load->setAutoDefault(false);
    connect(load, &QPushButton::clicked, this, &HatchDialog::loadRequested);
    files->addWidget(load);
    remove_ = new QPushButton{tl("Remove Pattern")};
    remove_->setObjectName(QStringLiteral("hatchRemove"));
    remove_->setToolTip(tl("Takes a loaded pattern off the list. Hatches already drawn stay as they are."));
    remove_->setAutoDefault(false);
    connect(remove_, &QPushButton::clicked, this, [this] {
        emit removeRequested(patterns_->currentItem()->data(Qt::UserRole).toString());
    });
    files->addWidget(remove_);
    files->addStretch(1);
    layout->addLayout(files);
    connect(patterns_, &QListWidget::currentItemChanged, this, [this](const QListWidgetItem* item) {
        const auto& own = geo::ownHatchPatterns();
        remove_->setEnabled(item != nullptr && std::ranges::contains(own, item->data(Qt::UserRole).toString().toStdString(), &geo::HatchPattern::name));
    });
    refresh(settings.hatchPattern);

    auto* form = new QFormLayout;
    scale_ = new QDoubleSpinBox{this};
    scale_->setObjectName(QStringLiteral("hatchScale"));
    scale_->setDecimals(4);
    scale_->setRange(0.0001, 1'000'000.0);
    scale_->setValue(settings.hatchScale);
    scale_->setToolTip(tl("A larger scale spreads the lines; enter 100 to print at 1:100"));
    form->addRow(tl("Scale:"), scale_);
    rotation_ = new AngleSpinBox{units, AngleSpinBox::Kind::Direction, this};
    rotation_->setObjectName(QStringLiteral("hatchRotation"));
    rotation_->setValue(settings.hatchRotation);
    rotation_->setToolTip(tl("Added to the angle of the lines in the pattern"));
    form->addRow(tl("Angle:"), rotation_);
    layout->addLayout(form);

    hint_ = new QLabel{
        tl(
            "After confirming, pick a point inside an area.\nObjects selected before are hatched at once."),
        this
    };
    layout->addWidget(hint_);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    ok_ = buttons->button(QDialogButtonBox::Ok);
    ok_->setText(tl("Create Hatch"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void HatchDialog::refresh(const std::string& choose) {
    patterns_->clear();
    remove_->setEnabled(false);
    for (const auto& pattern : geo::hatchPatterns()) {
        auto* item = new QListWidgetItem{
            QIcon{hatchSwatch(pattern, patterns_->iconSize(), devicePixelRatioF(), QColor{Shade{0xffced0d6}})},
            QStringLiteral("%1\n%2").arg(
                QString::fromStdString(pattern.name), tl(pattern.description)
            ),
            patterns_
        };
        item->setData(Qt::UserRole, QString::fromStdString(pattern.name));
        item->setToolTip(tl(pattern.description)); // a long one is cut off on the list
        if (pattern.name == choose) {
            patterns_->setCurrentItem(item);
        }
    }
    if (patterns_->currentItem() != nullptr) {
        patterns_->scrollToItem(patterns_->currentItem());
    }
}

void HatchDialog::setEditing() {
    setWindowTitle(tl("Edit Hatch"));
    hint_->hide();
    ok_->setText(tl("Change"));
}

tools::ToolSettings HatchDialog::settings() const {
    auto result = settings_;
    if (const auto* item = patterns_->currentItem()) {
        result.hatchPattern = item->data(Qt::UserRole).toString().toStdString();
    }
    result.hatchScale = scale_->value();
    result.hatchRotation = rotation_->value();
    return result;
}

} // namespace pongocad::ui
