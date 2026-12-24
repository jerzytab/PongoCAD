#include <microcad/ui/PointStyleDialog.hpp>

#include "Translated.hpp"

#include <microcad/ui/EntityPainter.hpp>

#include <QButtonGroup>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <array>
#include <cmath>

namespace microcad::ui {

using core::model::PointStyle;

namespace {

enum Unit { kSmall, kPercent, kDrawingUnits };

QIcon iconOf(const PointStyle& style, const QSize& size, qreal ratio, const QColor& color) {
    QPixmap picture{size * ratio};
    picture.setDevicePixelRatio(ratio);
    picture.fill(Qt::transparent);
    QPainter painter{&picture};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen{color, 1.4});
    drawPointMark(painter, QPointF{size.width() / 2.0, size.height() / 2.0}, size.height() / 4.0, style);
    return QIcon{picture};
}

} // namespace

PointStyleDialog::PointStyleDialog(const PointStyle& style, QWidget* parent) : QDialog{parent} {
    setWindowTitle(tl("Point Style"));
    auto* layout = new QVBoxLayout{this};
    layout->addWidget(new QLabel{tl("Look of all points in the drawing:"), this});

    marks_ = new QButtonGroup{this};
    auto* grid = new QGridLayout;
    constexpr std::array kFrames{0, PointStyle::kCircle, PointStyle::kSquare, PointStyle::kCircle + PointStyle::kSquare};
    constexpr QSize kIcon{40, 40};
    for (int row = 0; row < static_cast<int>(kFrames.size()); ++row) {
        for (int mark = 0; mark < PointStyle::kMarks; ++mark) {
            const int mode = kFrames[static_cast<std::size_t>(row)] + mark;
            auto* button = new QToolButton{this};
            button->setObjectName(QStringLiteral("pointMode%1").arg(mode));
            button->setCheckable(true);
            button->setIconSize(kIcon);
            button->setIcon(iconOf({mode, 0.0}, kIcon, devicePixelRatioF(), palette().color(QPalette::Text)));
            if (mode == PointStyle::kNothing) {
                button->setToolTip(tl("Points are not seen"));
            }
            button->setChecked(mode == style.mode);
            marks_->addButton(button, mode);
            grid->addWidget(button, row, mark);
        }
    }
    layout->addLayout(grid);

    auto* form = new QFormLayout;
    unit_ = new QComboBox{this};
    unit_->setObjectName(QStringLiteral("pointUnit"));
    unit_->addItems({tl("Small, whatever the zoom"), tl("In percent of the screen height"), tl("In units of the drawing")}); // as Unit
    form->addRow(tl("Size:"), unit_);
    size_ = new QDoubleSpinBox{this};
    size_->setObjectName(QStringLiteral("pointSize"));
    size_->setDecimals(4);
    form->addRow(QString{}, size_);
    layout->addLayout(form);
    connect(unit_, &QComboBox::currentIndexChanged, this, &PointStyleDialog::onUnitChanged);
    unit_->setCurrentIndex(style.size > 0.0 ? kDrawingUnits : style.size < 0.0 ? kPercent : kSmall);
    onUnitChanged();
    if (style.size != 0.0) {
        size_->setValue(std::abs(style.size));
    }

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

PointStyle PointStyleDialog::style() const {
    const double size = size_->value();
    const int unit = unit_->currentIndex();
    return {marks_->checkedId(), unit == kDrawingUnits ? size : unit == kPercent ? -size : 0.0};
}

void PointStyleDialog::onUnitChanged() {
    const int unit = unit_->currentIndex();
    size_->setEnabled(unit != kSmall);
    size_->setRange(0.0001, unit == kPercent ? 100.0 : 1'000'000.0);
    size_->setSuffix(unit == kPercent ? QStringLiteral(" %") : QString{});
    size_->setValue(5.0);
}

} // namespace microcad::ui
