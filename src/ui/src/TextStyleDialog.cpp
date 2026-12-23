#include <microcad/ui/TextStyleDialog.hpp>

#include "StyleBar.hpp"
#include "Translated.hpp"

#include <microcad/ui/GlyphPainter.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>

namespace microcad::ui {

using core::geometry::TextStyle;

namespace {

class Preview final : public QWidget {
public:
    Preview(std::function<const TextStyle&()> style, QWidget* parent) : QWidget{parent}, style_{std::move(style)} {
        setMinimumSize(320, 80);
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override {
        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), palette().base());
        painter.setPen(palette().color(QPalette::Text));

        core::geometry::Text text;
        text.content = "AaBb Żółć Ø20 ±0,1";
        text.alignH = core::geometry::TextAlignH::Center;
        text.alignV = core::geometry::TextAlignV::Middle;
        text.style = style_();
        const auto corners = text.corners();
        const double fit = std::min(
            0.9 * width() / corners[0].distanceTo(corners[1]), 0.6 * height() / corners[1].distanceTo(corners[2])
        );
        const auto middle = text.frameCenter();
        const QPointF centre = QRectF{rect()}.center();
        glyphs_.draw(painter, text, fit, [&](const core::geometry::Vec2& p) {
            return centre + QPointF{(p.x - middle.x) * fit, (middle.y - p.y) * fit};
        });
    }

private:
    std::function<const TextStyle&()> style_;
    GlyphPainter glyphs_;
};

} // namespace

TextStyleDialog::TextStyleDialog(const core::model::Document& document, QWidget* parent, StyleNames names)
    : QDialog{parent}
    , edit_{
          document.textStyles(),
          [&](const std::string& name) { return document.isTextStyleUsed(name); }, names, QStringLiteral("Standard")
      } {
    setWindowTitle(tl("Text Styles"));
    auto* layout = new QVBoxLayout{this};

    bar_ = new StyleBar{
        QStringLiteral("textStyle"), tl("text"),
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
    font_ = new QComboBox{this};
    font_->setObjectName(QStringLiteral("font"));
    font_->setMaxVisibleItems(20);
    // First the fonts with their own width table, then the rest installed here.
    const auto installed = QFontDatabase::families();
    for (const auto family : core::geometry::measuredFonts()) {
        const QString name = QString::fromUtf8(family.data(), static_cast<qsizetype>(family.size()));
        if (installed.contains(name, Qt::CaseInsensitive)) {
            font_->addItem(name);
        }
    }
    font_->insertSeparator(font_->count());
    for (const auto& name : installed) {
        if (!name.startsWith(QLatin1Char{'@'}) && font_->findText(name, Qt::MatchFixedString) < 0) {
            font_->addItem(name);
        }
    }
    form->addRow(tl("Font:"), font_);

    const auto addNumber = [&](const char* name, const QString& label, double minimum, double maximum, int decimals,
                               std::function<void(TextStyle&, double)> store) {
        auto* box = new QDoubleSpinBox{this};
        box->setObjectName(QLatin1String{name});
        box->setDecimals(decimals);
        box->setRange(minimum, maximum);
        connect(box, &QDoubleSpinBox::valueChanged, this, [this, store = std::move(store)](double value) {
            if (!filling_) {
                store(shown(), value);
                preview_->update();
            }
        });
        form->addRow(label, box);
        return box;
    };
    height_ = addNumber("fixedHeight", tl("Fixed height:"), 0.0, 1'000'000.0, 4,
                        [](TextStyle& s, double v) { s.fixedHeight = v; });
    height_->setSpecialValueText(tl("ask for every text"));
    height_->setToolTip(tl(
        "In drawing units, or in mm on paper for an annotative style. New texts get it, and dimensions whose style uses this text style"
    ));
    annotative_ = new QCheckBox{tl("Annotative"), this};
    annotative_->setObjectName(QStringLiteral("annotative"));
    annotative_->setToolTip(tl("New objects have these sizes on paper in every viewport, whatever its scale"));
    form->addRow(QString{}, annotative_);
    connect(annotative_, &QCheckBox::toggled, this, [this](bool on) {
        if (!filling_) {
            shown().annotative = on;
        }
    });
    widthFactor_ = addNumber("widthFactor", tl("Width factor:"), 0.01, 100.0, 4,
                             [](TextStyle& s, double v) { s.widthFactor = v; });
    widthFactor_->setSingleStep(0.05);
    oblique_ = addNumber("oblique", tl("Oblique angle:"), -core::geometry::kMaxObliqueDegrees,
                         core::geometry::kMaxObliqueDegrees, 2, [](TextStyle& s, double v) {
                             s.oblique = core::geometry::Angle::fromDegrees(v);
                         });
    oblique_->setSuffix(QStringLiteral("°"));
    layout->addLayout(form);

    preview_ = new Preview{[this]() -> const TextStyle& { return shown(); }, this};
    layout->addWidget(preview_, 1);
    layout->addWidget(new QLabel{
        tl(
            "A change of font, width or oblique angle affects the texts of this style.\nThe selected style "
            "becomes current."),
        this
    });

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(font_, &QComboBox::currentTextChanged, this, [this](const QString& family) {
        if (!filling_ && !family.isEmpty()) {
            shown().font = family.toStdString();
            preview_->update();
        }
    });
    refreshBar();
    showStyle();
}

void TextStyleDialog::showStyle() {
    bar_->setObstacles(edit_.whyNotRename(), edit_.whyNotRemove());
    // Boxes round what they show; only what the user edits is stored back.
    filling_ = true;
    const auto& style = shown();
    const QString family = QString::fromStdString(style.font);
    if (font_->findText(family, Qt::MatchFixedString) < 0) {
        font_->insertItem(0, family); // not installed here: other letters, the same size
    }
    font_->setCurrentIndex(font_->findText(family, Qt::MatchFixedString));
    height_->setValue(style.fixedHeight);
    annotative_->setChecked(style.annotative);
    widthFactor_->setValue(style.widthFactor);
    oblique_->setValue(style.oblique.degrees());
    filling_ = false;
    preview_->update();
}

bool TextStyleDialog::addStyle(const QString& name) {
    if (!edit_.add(name)) {
        return false;
    }
    refreshBar();
    showStyle();
    return true;
}

bool TextStyleDialog::renameStyle(const QString& name) {
    if (!edit_.rename(name)) {
        return false;
    }
    refreshBar();
    showStyle();
    return true;
}

bool TextStyleDialog::removeStyle() {
    if (!edit_.remove()) {
        return false;
    }
    refreshBar();
    showStyle();
    return true;
}

void TextStyleDialog::refreshBar() {
    bar_->setStyles(edit_.names(), static_cast<int>(edit_.table().current));
}

} // namespace microcad::ui
