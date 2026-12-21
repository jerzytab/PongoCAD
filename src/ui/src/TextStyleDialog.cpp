#include <opencad2d/ui/TextStyleDialog.hpp>

#include <opencad2d/ui/GlyphPainter.hpp>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>

namespace opencad2d::ui {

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

TextStyleDialog::TextStyleDialog(const core::model::Document& document, QWidget* parent)
    : QDialog{parent}
    , styles_{document.textStyles()} {
    setWindowTitle(QStringLiteral("Style tekstu"));
    auto* layout = new QVBoxLayout{this};

    auto* top = new QHBoxLayout;
    style_ = new QComboBox{this};
    style_->setObjectName(QStringLiteral("textStyle"));
    auto* add = new QPushButton{QStringLiteral("Nowy..."), this};
    add->setAutoDefault(false);
    top->addWidget(new QLabel{QStringLiteral("Styl:"), this});
    top->addWidget(style_, 1);
    top->addWidget(add);
    layout->addLayout(top);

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
    form->addRow(QStringLiteral("Czcionka:"), font_);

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
    height_ = addNumber("fixedHeight", QStringLiteral("Stała wysokość:"), 0.0, 1'000'000.0, 4,
                        [](TextStyle& s, double v) { s.fixedHeight = v; });
    height_->setSpecialValueText(QStringLiteral("pytaj przy każdym tekście"));
    height_->setToolTip(QStringLiteral(
        "W jednostkach rysunku. Dostają ją nowe teksty oraz wymiary, których styl używa tego stylu tekstu"
    ));
    widthFactor_ = addNumber("widthFactor", QStringLiteral("Współczynnik szerokości:"), 0.01, 100.0, 4,
                             [](TextStyle& s, double v) { s.widthFactor = v; });
    widthFactor_->setSingleStep(0.05);
    oblique_ = addNumber("oblique", QStringLiteral("Pochylenie:"), -core::geometry::kMaxObliqueDegrees,
                         core::geometry::kMaxObliqueDegrees, 2, [](TextStyle& s, double v) {
                             s.oblique = core::geometry::Angle::fromDegrees(v);
                         });
    oblique_->setSuffix(QStringLiteral("°"));
    layout->addLayout(form);

    preview_ = new Preview{[this]() -> const TextStyle& { return shown(); }, this};
    layout->addWidget(preview_, 1);
    layout->addWidget(new QLabel{
        QStringLiteral("Zmiana czcionki, szerokości i pochylenia obejmie teksty tego stylu.\n"
                       "Wybrany styl stanie się bieżący."),
        this
    });

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Anuluj"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    for (const auto& style : styles_.styles) {
        style_->addItem(QString::fromStdString(style.name));
    }
    connect(font_, &QComboBox::currentTextChanged, this, [this](const QString& family) {
        if (!filling_ && !family.isEmpty()) {
            shown().font = family.toStdString();
            preview_->update();
        }
    });
    connect(style_, &QComboBox::currentIndexChanged, this, &TextStyleDialog::showStyle);
    connect(add, &QPushButton::clicked, this, &TextStyleDialog::askForNewStyle);
    style_->setCurrentIndex(static_cast<int>(styles_.current));
    showStyle(style_->currentIndex());
}

core::model::TextStyles TextStyleDialog::styles() const {
    return styles_;
}

TextStyle& TextStyleDialog::shown() {
    return styles_.styles[styles_.current];
}

void TextStyleDialog::showStyle(int index) {
    if (index < 0) {
        return;
    }
    styles_.current = static_cast<std::size_t>(index);
    // Boxes round what they show; only what the user edits is stored back.
    filling_ = true;
    const auto& style = shown();
    const QString family = QString::fromStdString(style.font);
    if (font_->findText(family, Qt::MatchFixedString) < 0) {
        font_->insertItem(0, family); // not installed here: other letters, the same size
    }
    font_->setCurrentIndex(font_->findText(family, Qt::MatchFixedString));
    height_->setValue(style.fixedHeight);
    widthFactor_->setValue(style.widthFactor);
    oblique_->setValue(style.oblique.degrees());
    filling_ = false;
    preview_->update();
}

bool TextStyleDialog::addStyle(const QString& name) {
    const QString trimmed = name.trimmed();
    const bool taken = std::ranges::any_of(styles_.styles, [&](const TextStyle& s) {
        return QString::fromStdString(s.name).compare(trimmed, Qt::CaseInsensitive) == 0;
    });
    if (trimmed.isEmpty() || taken) {
        return false;
    }
    auto copy = shown();
    copy.name = trimmed.toStdString();
    styles_.styles.push_back(std::move(copy));
    style_->addItem(trimmed);
    style_->setCurrentIndex(style_->count() - 1);
    return true;
}

void TextStyleDialog::askForNewStyle() {
    bool accepted = false;
    const QString name = QInputDialog::getText(
        this, QStringLiteral("Nowy styl tekstu"), QStringLiteral("Nazwa (kopia stylu „%1”):").arg(style_->currentText()),
        QLineEdit::Normal, {}, &accepted
    );
    if (accepted && !addStyle(name)) {
        QMessageBox::warning(
            this, windowTitle(), QStringLiteral("Nazwa stylu nie może być pusta ani powtarzać istniejącej.")
        );
    }
}

} // namespace opencad2d::ui
