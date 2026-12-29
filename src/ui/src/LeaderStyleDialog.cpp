#include <pongocad/ui/LeaderStyleDialog.hpp>

#include "StyleBar.hpp"
#include "Translated.hpp"

#include <pongocad/core/geometry/Leader.hpp>
#include <pongocad/ui/GlyphPainter.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <functional>
#include <utility>

namespace pongocad::ui {

using core::geometry::LeaderStyle;

namespace {

class Preview final : public QWidget {
public:
    Preview(std::function<const LeaderStyle&()> style, QWidget* parent) : QWidget{parent}, style_{std::move(style)} {
        setObjectName(QStringLiteral("leaderStylePreview"));
        setMinimumSize(320, 130);
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override {
        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), palette().base());
        painter.setPen(palette().color(QPalette::Text));

        core::geometry::Leader leader;
        leader.style = style_();
        const double unit = std::max(leader.parts().text.height, leader.style.arrowSize * leader.style.scale);
        leader.points = {{0.0, 0.0}, {3.0 * unit, 3.0 * unit}};
        leader.text = tl("Sample text").toStdString();
        const auto box = leader.boundingBox();
        const double fit = std::min(0.85 * width() / box.width(), 0.85 * height() / box.height());
        const auto middle = box.center();
        const QPointF centre = QRectF{rect()}.center();
        const auto toScreen = [&](const core::geometry::Vec2& p) {
            return centre + QPointF{(p.x - middle.x) * fit, (middle.y - p.y) * fit};
        };
        const auto parts = leader.parts();
        for (const auto& line : parts.lines) {
            painter.drawLine(toScreen(line.start), toScreen(line.end));
        }
        painter.setBrush(painter.pen().color());
        for (const auto& [tip, left, right] : parts.arrows) {
            const std::array corners{toScreen(tip), toScreen(left), toScreen(right)};
            painter.drawPolygon(corners.data(), static_cast<int>(corners.size()));
        }
        painter.setBrush(Qt::NoBrush);
        glyphs_.draw(painter, parts.text, fit, toScreen);
    }

private:
    std::function<const LeaderStyle&()> style_;
    GlyphPainter glyphs_;
};

} // namespace

LeaderStyleDialog::LeaderStyleDialog(const core::model::Document& document, QWidget* parent, StyleNames names)
    : QDialog{parent}
    , edit_{document.leaderStyles(), [&](const std::string& name) { return document.isLeaderStyleUsed(name); }, names} {
    setWindowTitle(tl("Multileader Styles"));
    auto* layout = new QVBoxLayout{this};
    bar_ = new StyleBar{
        QStringLiteral("leaderStyle"), tl("multileader"),
        {.show =
             [this](int index) {
                 edit_.show(static_cast<std::size_t>(index));
                 showStyle();
             },
         .add = [this](const QString& name) { return addStyle(name); },
         .rename = [this](const QString& name) { return renameStyle(name); },
         .remove = [this] { return removeStyle(); }},
        this
    };
    layout->addWidget(bar_);

    auto* form = new QFormLayout;
    textStyle_ = new QComboBox{this};
    textStyle_->setObjectName(QStringLiteral("leaderTextStyle"));
    for (const auto& style : document.textStyles().styles) {
        textStyle_->addItem(QString::fromStdString(style.name));
    }
    connect(textStyle_, &QComboBox::currentIndexChanged, this, [this, all = document.textStyles().styles](int index) {
        if (!filling_ && index >= 0) {
            shown().textStyle = all[static_cast<std::size_t>(index)];
            preview_->update();
        }
    });
    form->addRow(tl("Text style:"), textStyle_);
    constexpr double kSmallest = 0.0001;
    const auto addSize = [&](const char* name, const QString& label, double minimum, double LeaderStyle::*size) {
        auto* box = new QDoubleSpinBox{this};
        box->setObjectName(QLatin1String{name});
        box->setDecimals(4);
        box->setRange(minimum, 1'000'000.0);
        box->setSingleStep(0.5);
        sizes_.push_back({box, size});
        connect(box, &QDoubleSpinBox::valueChanged, this, [this, size](double value) {
            if (!filling_) {
                shown().*size = value;
                preview_->update();
            }
        });
        form->addRow(label, box);
        return box;
    };
    addSize("leaderTextHeight", tl("Text height:"), kSmallest, &LeaderStyle::textHeight)
        ->setToolTip(tl("Has no effect when the text style has a fixed height"));
    addSize("leaderArrowSize", tl("Arrow size:"), 0.0, &LeaderStyle::arrowSize)
        ->setToolTip(tl("Also the length of the line by the text; 0: no arrow"));
    addSize("leaderTextGap", tl("Text offset from the line:"), 0.0, &LeaderStyle::textGap);
    annotative_ = new QCheckBox{tl("Annotative"), this};
    annotative_->setObjectName(QStringLiteral("leaderAnnotative"));
    annotative_->setToolTip(tl("New objects have these sizes on paper in every viewport, whatever its scale"));
    connect(annotative_, &QCheckBox::toggled, this, [this](bool on) {
        scale_->setEnabled(!on);
        if (!filling_) {
            shown().annotative = on;
        }
    });
    form->addRow(QString{}, annotative_);
    scale_ = addSize("leaderScale", tl("Overall scale:"), kSmallest, &LeaderStyle::scale);
    scale_->setToolTip(tl("Multiplies all the sizes above: enter 100 to print at 1:100"));
    layout->addLayout(form);

    preview_ = new Preview{[this]() -> const LeaderStyle& { return shown(); }, this};
    layout->addWidget(preview_, 1);
    layout->addWidget(new QLabel{tl("The change affects all multileaders of this style.\nThe selected style becomes current."), this});

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    refreshed(true);
}

bool LeaderStyleDialog::refreshed(bool done) {
    if (done) {
        bar_->setStyles(edit_.names(), static_cast<int>(edit_.table().current));
        showStyle();
    }
    return done;
}

void LeaderStyleDialog::showStyle() {
    bar_->setObstacles(edit_.whyNotRename(), edit_.whyNotRemove());
    // Boxes round what they show; only what the user edits is stored back.
    filling_ = true;
    const auto& style = shown();
    for (const auto& [box, size] : sizes_) {
        box->setValue(style.*size);
    }
    textStyle_->setCurrentText(QString::fromStdString(style.textStyle.name));
    annotative_->setChecked(style.annotative);
    scale_->setEnabled(!style.annotative);
    filling_ = false;
    preview_->update();
}

bool LeaderStyleDialog::addStyle(const QString& name) {
    return refreshed(edit_.add(name));
}

bool LeaderStyleDialog::renameStyle(const QString& name) {
    return refreshed(edit_.rename(name));
}

bool LeaderStyleDialog::removeStyle() {
    return refreshed(edit_.remove());
}

} // namespace pongocad::ui
