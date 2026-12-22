#include "TextFormatBar.hpp"

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/ui/CadIcons.hpp>

#include <QActionGroup>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>

namespace microcad::ui {

namespace geo = core::geometry;

namespace {

const QColor kInk{0xce, 0xd0, 0xd6};
const QColor kAccent{0x54, 0x8a, 0xf7};

template <typename Draw>
QIcon drawn(const Draw& draw) {
    QPixmap pix{54, 54};
    pix.setDevicePixelRatio(3.0);
    pix.fill(Qt::transparent);
    QPainter p{&pix};
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen{kInk, 1.4});
    draw(p);
    return QIcon{pix};
}

/// Lines of a paragraph standing at one side.
QIcon sideIcon(geo::TextSide side) {
    return drawn([&](QPainter& p) {
        const bool full = side == geo::TextSide::Justify;
        const std::array widths{13.0, full ? 13.0 : 8.0, 13.0, 6.0};
        for (std::size_t i = 0; i < widths.size(); ++i) {
            const double left = side == geo::TextSide::Center ? 9.0 - widths[i] / 2.0
                : side == geo::TextSide::Right                ? 15.5 - widths[i]
                                                              : 2.5;
            const double y = 4.0 + 3.4 * static_cast<double>(i);
            p.drawLine(QPointF{left, y}, QPointF{left + widths[i], y});
        }
    });
}

QIcon listIcon() {
    return drawn([](QPainter& p) {
        for (const double y : {4.0, 9.0, 14.0}) {
            p.drawLine(QPointF{7.0, y}, QPointF{16.0, y});
        }
        p.setPen(Qt::NoPen);
        p.setBrush(kAccent);
        for (const double y : {4.0, 9.0, 14.0}) {
            p.drawEllipse(QPointF{3.0, y}, 1.5, 1.5);
        }
    });
}

QIcon brushIcon() {
    return drawn([](QPainter& p) {
        p.translate(9.0, 9.0);
        p.rotate(40.0);
        p.drawRoundedRect(QRectF{-1.3, -8.5, 2.6, 7.0}, 1.0, 1.0);
        p.drawRect(QRectF{-3.5, -1.5, 7.0, 2.5});
        p.setPen(QPen{kAccent, 1.3});
        for (const double x : {-3.0, -1.0, 1.0, 3.0}) {
            p.drawLine(QPointF{x, 1.8}, QPointF{x, 7.0});
        }
    });
}

/// A frame with the place of the text in it.
QIcon placeIcon(geo::TextAlignH h, geo::TextAlignV v) {
    return drawn([&](QPainter& p) {
        p.setPen(QPen{kInk, 1.0});
        p.drawRect(QRectF{2.5, 2.5, 13.0, 13.0});
        const double x = h == geo::TextAlignH::Left ? 5.5 : h == geo::TextAlignH::Center ? 9.0 : 12.5;
        const double y = v == geo::TextAlignV::Top ? 5.5 : v == geo::TextAlignV::Middle ? 9.0 : 12.5;
        p.setPen(Qt::NoPen);
        p.setBrush(kAccent);
        p.drawRect(QRectF{x - 2.0, y - 2.0, 4.0, 4.0});
    });
}

QIcon spacingIcon() {
    return drawn([](QPainter& p) {
        for (const double y : {4.0, 9.0, 14.0}) {
            p.drawLine(QPointF{8.0, y}, QPointF{16.0, y});
        }
        p.setPen(QPen{kAccent, 1.3});
        p.drawLine(QPointF{4.0, 3.0}, QPointF{4.0, 15.0});
        for (const double way : {1.0, -1.0}) {
            const double tip = 9.0 - way * 6.5;
            p.drawLine(QPointF{4.0, tip}, QPointF{2.0, tip + way * 2.5});
            p.drawLine(QPointF{4.0, tip}, QPointF{6.0, tip + way * 2.5});
        }
    });
}

struct NamedPlace {
    const char* name;
    geo::TextAlignH h;
    geo::TextAlignV v;
};
constexpr std::array kPlaces = std::to_array<NamedPlace>({
    {"Góra lewo", geo::TextAlignH::Left, geo::TextAlignV::Top},
    {"Góra środek", geo::TextAlignH::Center, geo::TextAlignV::Top},
    {"Góra prawo", geo::TextAlignH::Right, geo::TextAlignV::Top},
    {"Środek lewo", geo::TextAlignH::Left, geo::TextAlignV::Middle},
    {"Środek", geo::TextAlignH::Center, geo::TextAlignV::Middle},
    {"Środek prawo", geo::TextAlignH::Right, geo::TextAlignV::Middle},
    {"Dół lewo", geo::TextAlignH::Left, geo::TextAlignV::Bottom},
    {"Dół środek", geo::TextAlignH::Center, geo::TextAlignV::Bottom},
    {"Dół prawo", geo::TextAlignH::Right, geo::TextAlignV::Bottom},
});

struct NamedList {
    const char* name;
    geo::TextList list;
};
constexpr std::array kLists = std::to_array<NamedList>({
    {"Bez listy", geo::TextList::None},
    {"•  Punktory", geo::TextList::Bullet},
    {"1.  Numery", geo::TextList::Number},
    {"a.  Małe litery", geo::TextList::Lower},
    {"A.  Wielkie litery", geo::TextList::Upper},
});

struct NamedColor {
    const char* name;
    geo::Rgb color;
};
constexpr std::array kColors = std::to_array<NamedColor>({
    {"Czerwony", {255, 0, 0}},
    {"Żółty", {255, 255, 0}},
    {"Zielony", {0, 255, 0}},
    {"Turkusowy", {0, 255, 255}},
    {"Niebieski", {0, 0, 255}},
    {"Fioletowy", {255, 0, 255}},
    {"Biały", {255, 255, 255}},
});
constexpr int kFirstColor = 1; // after "Jak obiekt"
constexpr int kOwnColor = kFirstColor + static_cast<int>(kColors.size());

struct Symbol {
    const char* name;
    const char* letters;
};
constexpr std::array kSymbols = std::to_array<Symbol>({
    {"Stopnie", "°"},
    {"Plus/minus", "±"},
    {"Średnica", "Ø"},
    {"Kwadrat", "²"},
    {"Sześcian", "³"},
    {"Razy", "×"},
    {"Pauza", "—"},
    {"Wielokropek", "…"},
    {"Prawie równe", "≈"},
    {"Kąt", "∠"},
    {"Omega", "Ω"},
    {"Spacja nierozdzielająca", "\u00a0"},
});

QString numberText(double value) {
    QLocale locale{QLocale::Polish};
    locale.setNumberOptions(QLocale::OmitGroupSeparator);
    return locale.toString(value, 'g', 8);
}

QFrame* separator() {
    auto* line = new QFrame;
    line->setFixedSize(1, 18);
    line->setStyleSheet(QStringLiteral("background-color: #4e5157; border: none;"));
    return line;
}

} // namespace

TextFormatBar::TextFormatBar(std::vector<geo::TextStyle> styles, QWidget* parent)
    : QFrame{parent}, styles_{std::move(styles)} {
    setObjectName(QStringLiteral("textFormatBar"));
    setAttribute(Qt::WA_NoMousePropagation); // a click beside a button is not a click on the drawing
    setCursor(Qt::ArrowCursor);
    setStyleSheet(QStringLiteral(
        "#textFormatBar { background-color: #2b2d30; border: 1px solid #4e5157; border-radius: 6px; }"
        "#textFormatBar QLabel { color: #ced0d6; }"
    ));
    auto* rows = new QVBoxLayout{this};
    rows->setContentsMargins(8, 4, 8, 6);
    rows->setSpacing(4);
    auto* title = new QLabel{QStringLiteral("Formatowanie tekstu"), this};
    title->setAttribute(Qt::WA_TransparentForMouseEvents); // the bar is moved by it
    title->setStyleSheet(QStringLiteral("color: #868a91;"));
    rows->addWidget(title);
    for (const auto fill : {&TextFormatBar::fillFirstRow, &TextFormatBar::fillSecondRow}) {
        auto* row = new QHBoxLayout;
        row->setSpacing(3);
        (this->*fill)(row);
        row->addStretch(1);
        rows->addLayout(row);
    }
    adjustSize();
}

QToolButton* TextFormatBar::addButton(
    QHBoxLayout* row, const char* name, const QString& tip, const std::function<void()>& run
) {
    auto* button = new QToolButton{this};
    button->setObjectName(QLatin1String{name});
    button->setToolTip(tip);
    button->setFocusPolicy(Qt::NoFocus); // the cursor stays in the text
    button->setFixedHeight(24);
    button->setMinimumWidth(24);
    button->setIconSize(QSize{18, 18});
    if (run) {
        connect(button, &QToolButton::clicked, this, run);
    }
    row->addWidget(button);
    return button;
}

QToolButton* TextFormatBar::addToggle(
    QHBoxLayout* row, const char* name, const QString& letter, const QString& tip, bool geo::TextFormat::* member
) {
    auto* button = addButton(row, name, tip, {});
    button->setText(letter);
    button->setCheckable(true);
    QFont font = button->font();
    font.setPixelSize(15);
    font.setBold(member == &geo::TextFormat::bold);
    font.setItalic(member == &geo::TextFormat::italic);
    font.setUnderline(member == &geo::TextFormat::underline);
    font.setOverline(member == &geo::TextFormat::overline);
    font.setStrikeOut(member == &geo::TextFormat::strikethrough);
    button->setFont(font);
    connect(button, &QToolButton::clicked, this, [this, member](bool on) {
        emit formatChanged([member, on](geo::TextFormat& format) { format.*member = on; });
    });
    toggles_.push_back({button, member});
    return button;
}

QDoubleSpinBox* TextFormatBar::addNumber(
    QHBoxLayout* row, const char* name, const QString& sign, const QString& tip, double least, double most,
    const std::function<void(geo::TextFormat&, double)>& set
) {
    auto* label = new QLabel{sign, this};
    label->setToolTip(tip);
    row->addWidget(label);
    auto* box = new QDoubleSpinBox{this};
    box->setObjectName(QLatin1String{name});
    box->setToolTip(tip);
    box->setLocale(QLocale{QLocale::Polish});
    box->setRange(least, most);
    box->setDecimals(most > 10.0 ? 2 : 3);
    box->setSingleStep(most > 10.0 ? 1.0 : 0.1);
    box->setKeyboardTracking(false);
    box->setFixedWidth(82);
    connect(box, &QDoubleSpinBox::valueChanged, this, [this, set](double value) {
        if (!showing_) {
            emit formatChanged([set, value](geo::TextFormat& format) { set(format, value); });
        }
    });
    row->addWidget(box);
    return box;
}

void TextFormatBar::fillFirstRow(QHBoxLayout* row) {
    style_ = new QComboBox{this};
    style_->setObjectName(QStringLiteral("textStyle"));
    style_->setToolTip(QStringLiteral("Styl tekstu (dla całego tekstu)"));
    style_->setFixedWidth(120);
    for (const auto& style : styles_) {
        style_->addItem(QString::fromStdString(style.name));
    }
    connect(style_, &QComboBox::activated, this, [this](int index) {
        emit styleChosen(styles_[static_cast<std::size_t>(index)]);
    });
    row->addWidget(style_);

    font_ = new QComboBox{this};
    font_->setObjectName(QStringLiteral("textFont"));
    font_->setToolTip(QStringLiteral("Czcionka"));
    font_->setFixedWidth(150);
    font_->setMaxVisibleItems(20);
    // First the fonts with their own width table, then the rest installed here.
    for (const auto family : geo::measuredFonts()) {
        font_->addItem(QString::fromUtf8(family.data(), static_cast<qsizetype>(family.size())));
    }
    font_->insertSeparator(font_->count());
    for (const auto& family : QFontDatabase::families()) {
        if (!family.startsWith(QLatin1Char{'@'}) && font_->findText(family, Qt::MatchFixedString) < 0) {
            font_->addItem(family);
        }
    }
    connect(font_, &QComboBox::activated, this, [this](int index) {
        const auto family = font_->itemText(index).toStdString();
        const bool own = family != state_.text.style.font;
        emit formatChanged([family, own](geo::TextFormat& format) {
            format.font = own ? std::optional{family} : std::nullopt;
        });
    });
    row->addWidget(font_);

    height_ = new QComboBox{this};
    height_->setObjectName(QStringLiteral("textHeight"));
    height_->setToolTip(QStringLiteral("Wysokość liter"));
    height_->setEditable(true);
    height_->setInsertPolicy(QComboBox::NoInsert);
    height_->setFixedWidth(82);
    for (const double height : {1.8, 2.5, 3.5, 5.0, 7.0, 10.0, 14.0, 20.0}) {
        height_->addItem(numberText(height));
    }
    const auto takeHeight = [this] {
        bool valid = false;
        const double height = height_->currentText().trimmed().replace(QLatin1Char{','}, QLatin1Char{'.'}).toDouble(&valid);
        const double base = state_.text.height;
        if (showing_ || geo::isClose(height, base * state_.format.heightFactor)) {
            return;
        }
        if (!valid || height <= 0.0) {
            showState(state_); // the right one again
            return;
        }
        emit formatChanged([factor = height / base](geo::TextFormat& format) { format.heightFactor = factor; });
    };
    connect(height_, &QComboBox::activated, this, takeHeight);
    connect(height_->lineEdit(), &QLineEdit::editingFinished, this, takeHeight);
    row->addWidget(height_);
    row->addWidget(separator());

    addToggle(row, "bold", QStringLiteral("B"), QStringLiteral("Pogrubienie (Ctrl+B)"), &geo::TextFormat::bold);
    addToggle(row, "italic", QStringLiteral("I"), QStringLiteral("Kursywa (Ctrl+I)"), &geo::TextFormat::italic);
    addToggle(row, "strikethrough", QStringLiteral("A"), QStringLiteral("Przekreślenie"), &geo::TextFormat::strikethrough);
    addToggle(row, "underline", QStringLiteral("U"), QStringLiteral("Podkreślenie (Ctrl+U)"), &geo::TextFormat::underline);
    addToggle(row, "overline", QStringLiteral("O"), QStringLiteral("Nadkreślenie"), &geo::TextFormat::overline);
    row->addWidget(separator());
    addButton(row, "undo", QStringLiteral("Cofnij (Ctrl+Z)"), [this] { emit undoRequested(); })
        ->setIcon(CadIcons::icon(CadIconId::Undo));
    addButton(row, "redo", QStringLiteral("Ponów (Ctrl+Y)"), [this] { emit redoRequested(); })
        ->setIcon(CadIcons::icon(CadIconId::Redo));
    row->addWidget(separator());

    color_ = new QComboBox{this};
    color_->setObjectName(QStringLiteral("textColor"));
    color_->setToolTip(QStringLiteral("Kolor liter"));
    color_->setFixedWidth(128);
    color_->setIconSize(QSize{14, 14});
    color_->addItem(CadIcons::colorSwatchIcon(Qt::lightGray), QStringLiteral("Jak obiekt"));
    for (const auto& [name, rgb] : kColors) {
        color_->addItem(CadIcons::colorSwatchIcon(QColor{rgb.r, rgb.g, rgb.b}), QString::fromUtf8(name));
    }
    color_->addItem(QStringLiteral("Wybierz kolor…"));
    connect(color_, &QComboBox::activated, this, &TextFormatBar::chooseColor);
    row->addWidget(color_);
    row->addWidget(separator());

    brush_ = addButton(row, "brush", QStringLiteral("Kopiuj format: kliknij, a potem zaznacz tekst, który ma go dostać"), {});
    brush_->setIcon(brushIcon());
    brush_->setCheckable(true);
    connect(brush_, &QToolButton::clicked, this, &TextFormatBar::brushToggled);
    row->addWidget(separator());

    auto* ok = addButton(row, "ok", QStringLiteral("Zapisz tekst na rysunku (Ctrl+Enter)"), [this] { emit accepted(); });
    ok->setText(QStringLiteral("OK"));
    ok->setMinimumWidth(36);
}

void TextFormatBar::fillSecondRow(QHBoxLayout* row) {
    place_ = addButton(row, "place", QStringLiteral("Położenie tekstu względem punktu wstawienia"), {});
    place_->setPopupMode(QToolButton::InstantPopup);
    auto* places = new QMenu{place_};
    for (const auto& [name, h, v] : kPlaces) {
        places->addAction(placeIcon(h, v), QString::fromUtf8(name), this, [this, h, v] { emit placeChosen(h, v); });
    }
    place_->setMenu(places);
    row->addWidget(separator());

    const std::array tips{
        QStringLiteral("Wyrównaj akapit do lewej"), QStringLiteral("Wyśrodkuj akapit"),
        QStringLiteral("Wyrównaj akapit do prawej"), QStringLiteral("Wyjustuj akapit")
    };
    const std::array names{"left", "center", "right", "justify"};
    for (std::size_t i = 0; i < tips.size(); ++i) {
        const auto side = static_cast<geo::TextSide>(i);
        auto* button = addButton(row, names[i], tips[i], [this, side] { emit sideChosen(side); });
        button->setIcon(sideIcon(side));
        button->setCheckable(true);
        sides_.push_back(button);
    }
    list_ = addButton(row, "list", QStringLiteral("Punktory i numerowanie"), {});
    list_->setIcon(listIcon());
    list_->setPopupMode(QToolButton::InstantPopup);
    auto* lists = new QMenu{list_};
    for (const auto& [name, list] : kLists) {
        auto* action = lists->addAction(QString::fromUtf8(name), this, [this, list] { emit listChosen(list); });
        action->setCheckable(true);
        action->setData(static_cast<int>(list));
    }
    list_->setMenu(lists);
    row->addWidget(separator());

    spacing_ = addButton(row, "spacing", QStringLiteral("Odstęp między wierszami"), {});
    spacing_->setIcon(spacingIcon());
    spacing_->setPopupMode(QToolButton::InstantPopup);
    auto* spacings = new QMenu{spacing_};
    for (const double factor : {1.0, 1.5, 2.0, 2.5}) {
        auto* action = spacings->addAction(numberText(factor) + QStringLiteral("x"), this, [this, factor] {
            emit spacingChosen(factor);
        });
        action->setCheckable(true);
        action->setData(factor);
    }
    spacing_->setMenu(spacings);
    row->addWidget(separator());

    addButton(row, "upper", QStringLiteral("Zamień zaznaczone na wielkie litery"), [this] { emit caseChosen(true); })
        ->setText(QStringLiteral("AA"));
    addButton(row, "lower", QStringLiteral("Zamień zaznaczone na małe litery"), [this] { emit caseChosen(false); })
        ->setText(QStringLiteral("aa"));
    const auto script = [&](const char* name, const QString& text, const QString& tip, geo::TextScript kind) {
        auto* button = addButton(row, name, tip, {});
        button->setText(text);
        button->setCheckable(true);
        connect(button, &QToolButton::clicked, this, [this, kind](bool on) {
            emit formatChanged([kind, on](geo::TextFormat& format) { format.script = on ? kind : geo::TextScript::None; });
        });
        return button;
    };
    super_ = script("super", QStringLiteral("X²"), QStringLiteral("Indeks górny"), geo::TextScript::Super);
    sub_ = script("sub", QStringLiteral("X₂"), QStringLiteral("Indeks dolny"), geo::TextScript::Sub);
    row->addWidget(separator());

    fraction_ = addButton(row, "fraction", QStringLiteral(
        "Ułamek z zaznaczonych liter i z powrotem\n1/2 z kreską, 1#2 z ukośnikiem, +0,1^-0,2 jedno nad drugim"
    ), [this] { emit fractionRequested(); });
    fraction_->setText(QStringLiteral("½"));
    fraction_->setCheckable(true);
    row->addWidget(separator());

    auto* symbols = addButton(row, "symbol", QStringLiteral("Wstaw symbol"), {});
    symbols->setText(QStringLiteral("@"));
    symbols->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu{symbols};
    for (const auto& [name, letters] : kSymbols) {
        const auto symbol = QString::fromUtf8(letters);
        const QString shown = symbol.at(0) == QChar::Nbsp ? QString{} : QLatin1Char{'\t'} + symbol;
        menu->addAction(QString::fromUtf8(name) + shown, this, [this, symbol] { emit symbolChosen(symbol); });
    }
    symbols->setMenu(menu);
    row->addWidget(separator());

    oblique_ = addNumber(
        row, "oblique", QStringLiteral("0/"), QStringLiteral("Kąt pochylenia liter"), -geo::kMaxObliqueDegrees,
        geo::kMaxObliqueDegrees, [](geo::TextFormat& format, double value) { format.oblique = geo::Angle::fromDegrees(value); }
    );
    tracking_ = addNumber(
        row, "tracking", QStringLiteral("a·b"), QStringLiteral("Odstęp między literami"), 0.75, 4.0,
        [](geo::TextFormat& format, double value) { format.tracking = value; }
    );
    widthFactor_ = addNumber(
        row, "widthFactor", QStringLiteral("↔"), QStringLiteral("Współczynnik szerokości liter"), 0.1, 10.0,
        [](geo::TextFormat& format, double value) { format.widthFactor = value; }
    );
}

void TextFormatBar::chooseColor(int index) {
    std::optional<geo::Rgb> color;
    if (index == kOwnColor) {
        const auto now = state_.format.color.value_or(geo::Rgb{255, 255, 255});
        const QColor chosen = QColorDialog::getColor(QColor{now.r, now.g, now.b}, this, QStringLiteral("Wybierz kolor liter"));
        if (!chosen.isValid()) {
            showState(state_);
            return;
        }
        color = geo::Rgb{
            static_cast<std::uint8_t>(chosen.red()), static_cast<std::uint8_t>(chosen.green()),
            static_cast<std::uint8_t>(chosen.blue())
        };
    } else if (index >= kFirstColor) {
        color = kColors[static_cast<std::size_t>(index - kFirstColor)].color;
    }
    emit formatChanged([color](geo::TextFormat& format) { format.color = color; });
}

void TextFormatBar::showState(const State& state) {
    state_ = state;
    showing_ = true;
    const auto& [format, text, paragraph, brush] = state_;
    style_->setCurrentIndex(style_->findText(QString::fromStdString(text.style.name), Qt::MatchFixedString));
    const auto family = QString::fromStdString(format.font.value_or(text.style.font));
    if (font_->findText(family, Qt::MatchFixedString) < 0) {
        font_->insertItem(0, family); // not installed here: other letters, the same size
    }
    font_->setCurrentIndex(font_->findText(family, Qt::MatchFixedString));
    height_->setEditText(numberText(text.height * format.heightFactor));
    for (const auto& [button, member] : toggles_) {
        button->setChecked(format.*member);
    }
    if (color_->count() > kOwnColor + 1) {
        color_->removeItem(kOwnColor + 1);
    }
    int shown = 0;
    if (format.color) {
        const auto known = std::ranges::find(kColors, *format.color, &NamedColor::color);
        shown = kFirstColor + static_cast<int>(known - kColors.begin());
        if (known == kColors.end()) {
            shown = kOwnColor + 1;
            const auto& c = *format.color;
            color_->addItem(CadIcons::colorSwatchIcon(QColor{c.r, c.g, c.b}), QStringLiteral("%1,%2,%3").arg(c.r).arg(c.g).arg(c.b));
        }
    }
    color_->setCurrentIndex(shown);
    place_->setIcon(placeIcon(text.alignH, text.alignV));
    const auto side = paragraph.side.value_or(static_cast<geo::TextSide>(text.alignH));
    for (std::size_t i = 0; i < sides_.size(); ++i) {
        sides_[i]->setChecked(static_cast<std::size_t>(side) == i);
    }
    for (auto* action : list_->menu()->actions()) {
        action->setChecked(action->data().toInt() == static_cast<int>(paragraph.list));
    }
    for (auto* action : spacing_->menu()->actions()) {
        action->setChecked(geo::isClose(action->data().toDouble(), text.spacingFactor));
    }
    super_->setChecked(format.script == geo::TextScript::Super);
    sub_->setChecked(format.script == geo::TextScript::Sub);
    fraction_->setChecked(format.script == geo::TextScript::Stack);
    brush_->setChecked(brush);
    oblique_->setValue(format.oblique.value_or(text.shownOblique()).degrees());
    tracking_->setValue(format.tracking);
    widthFactor_->setValue(format.widthFactor.value_or(text.shownWidthFactor()));
    showing_ = false;
}

void TextFormatBar::mousePressEvent(QMouseEvent* event) {
    grabbed_ = event->position().toPoint();
}

void TextFormatBar::mouseMoveEvent(QMouseEvent* event) {
    if (event->buttons() & Qt::LeftButton) {
        moved_ = true;
        move(mapToParent(event->position().toPoint()) - grabbed_);
    }
}

} // namespace microcad::ui
