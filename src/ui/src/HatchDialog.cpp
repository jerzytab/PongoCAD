#include <opencad2d/ui/HatchDialog.hpp>

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace opencad2d::ui {

namespace geo = core::geometry;

QPixmap hatchSwatch(const geo::HatchPattern& pattern, const QSize& size, qreal devicePixelRatio, const QColor& color) {
    QPixmap pixmap{(QSizeF{size} * devicePixelRatio).toSize()};
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(QColor{0x1e, 0x1f, 0x22});
    QPainter painter{&pixmap};
    painter.setRenderHint(QPainter::Antialiasing);
    if (pattern.isSolid()) {
        painter.fillRect(QRectF{QPointF{}, QSizeF{size}}, color);
        return pixmap;
    }
    constexpr double kPixelsPerMm = 2.2;
    geo::Hatch sample;
    sample.pattern = pattern;
    sample.loops = {geo::Polyline::makeRectangle({0, 0}, {size.width() / kPixelsPerMm, size.height() / kPixelsPerMm})};
    painter.setPen(QPen{color, 1.0});
    constexpr std::size_t kLimit = 5'000;
    if (const auto lines = sample.patternLines(kLimit)) {
        const auto place = [&](const geo::Vec2& p) {
            return QPointF{p.x * kPixelsPerMm, size.height() - p.y * kPixelsPerMm};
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

HatchDialog::HatchDialog(const tools::ToolSettings& settings, QWidget* parent) : QDialog{parent}, settings_{settings} {
    setWindowTitle(QStringLiteral("Kreskowanie"));
    auto* layout = new QVBoxLayout{this};

    constexpr QSize kSwatch{84, 44};
    patterns_ = new QListWidget{this};
    patterns_->setObjectName(QStringLiteral("hatchPatterns"));
    patterns_->setIconSize(kSwatch);
    patterns_->setMinimumSize(430, 340);
    for (const auto& pattern : geo::hatchPatterns()) {
        auto* item = new QListWidgetItem{
            QIcon{hatchSwatch(pattern, kSwatch, devicePixelRatioF(), QColor{0xce, 0xd0, 0xd6})},
            QStringLiteral("%1\n%2").arg(
                QString::fromStdString(pattern.name), QString::fromStdString(pattern.description)
            ),
            patterns_
        };
        item->setData(Qt::UserRole, QString::fromStdString(pattern.name));
        if (pattern.name == settings.hatchPattern) {
            patterns_->setCurrentItem(item);
        }
    }
    layout->addWidget(patterns_, 1);

    auto* form = new QFormLayout;
    scale_ = new QDoubleSpinBox{this};
    scale_->setObjectName(QStringLiteral("hatchScale"));
    scale_->setDecimals(4);
    scale_->setRange(0.0001, 1'000'000.0);
    scale_->setValue(settings.hatchScale);
    scale_->setToolTip(QStringLiteral("Większa skala rozsuwa linie; dla wydruku 1:100 wpisz 100"));
    form->addRow(QStringLiteral("Skala:"), scale_);
    rotation_ = new QDoubleSpinBox{this};
    rotation_->setObjectName(QStringLiteral("hatchRotation"));
    rotation_->setDecimals(2);
    rotation_->setRange(-360.0, 360.0);
    rotation_->setSuffix(QStringLiteral("°"));
    rotation_->setValue(settings.hatchRotation);
    rotation_->setToolTip(QStringLiteral("Dodawany do kąta linii we wzorze"));
    form->addRow(QStringLiteral("Kąt:"), rotation_);
    layout->addLayout(form);

    layout->addWidget(new QLabel{
        QStringLiteral("Po zatwierdzeniu wskaż punkt wewnątrz obszaru.\n"
                       "Zaznaczone wcześniej obiekty zostaną zakreskowane od razu."),
        this
    });
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("Kreskuj"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Anuluj"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(patterns_, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
    layout->addWidget(buttons);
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

} // namespace opencad2d::ui
