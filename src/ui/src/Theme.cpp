#include <pongocad/ui/Theme.hpp>

#include <QApplication>
#include <QAbstractSpinBox>
#include <QLineEdit>
#include <QRegularExpression>
#include <QFont>
#include <QPalette>
#include <QProxyStyle>
#include <QStyleFactory>

#include <algorithm>
#include <array>
#include <cmath>

namespace pongocad::ui {

namespace {

// Fusion underlines menu mnemonics all the time; JetBrains IDEs (and native
// Windows) show them only while Alt is held. On Linux it also puts icons of the
// desktop on buttons such as Close, dark on our dark ones.
class JetBrainsStyle final : public QProxyStyle {
public:
    using QProxyStyle::QProxyStyle;

    int styleHint(
        StyleHint hint,
        const QStyleOption* option,
        const QWidget* widget,
        QStyleHintReturn* returnData
    ) const override {
        if (hint == SH_UnderlineShortcut || hint == SH_DialogButtonBox_ButtonsHaveIcons) {
            return 0;
        }
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }

    using QProxyStyle::polish;
    void polish(QWidget* widget) override {
        QProxyStyle::polish(widget);
        // A style sheet has no say in the text of a number field.
        if (qobject_cast<QAbstractSpinBox*>(widget) != nullptr) {
            if (auto* edit = widget->findChild<QLineEdit*>()) {
                edit->setTextMargins(5, 0, 0, 0);
            }
        }
    }
};

Theme::Look gLook = Theme::Look::Dark; // like the language: one for the program, set at its start

struct Pair {
    QRgb dark;
    QRgb light;
};

constexpr std::array kPairs{
    Pair{0xff1e1f22, 0xffffffff}, Pair{0xff1e1f23, 0xffdcdee3}, Pair{0xff2b2d30, 0xfff7f8fa}, Pair{0xff303235, 0xfff0f1f4},
    Pair{0xff393b40, 0xffe6e8ec}, Pair{0xff3c3f41, 0xffe6e8ec}, Pair{0xff3d3f44, 0xffdfe1e5}, Pair{0xff43454a, 0xffd3d5db},
    Pair{0xff4e5157, 0xffc0c3cb}, Pair{0xff5a5d63, 0xffb4b7c0}, Pair{0xff6f737a, 0xff9295a0}, Pair{0xff868a91, 0xff6c707e},
    Pair{0xff9da0a8, 0xff5f6370}, Pair{0xffb4b8bf, 0xff494b57}, Pair{0xffced0d6, 0xff494b57}, Pair{0xffdfe1e5, 0xff1f2024},
    Pair{0xffe4e8f0, 0xff1f2024}, Pair{0xffeef2f7, 0xff1f2024}, Pair{0xfff2f4f8, 0xff17181c}, Pair{0xffffffff, 0xff17181c},
    Pair{0xff26282b, 0xfff2f3f5}, Pair{0xff313337, 0xffe3e5e9}, Pair{0xff0f1012, 0xff8a8d96},
    // Blue.
    Pair{0xff25324d, 0xffe3ecff}, Pair{0xff2e436e, 0xffd0deff}, Pair{0xff35538f, 0xffbcd0fb}, Pair{0xff214283, 0xffa6d2ff},
    Pair{0xff35486e, 0xffd9e5ff}, Pair{0xff548af7, 0xff3574f0}, Pair{0xff6b9bfa, 0xff2f6fe0}, Pair{0xff7ba7ff, 0xff2f6fe0},
    // Messages.
    Pair{0xffd6ae58, 0xff946000}, Pair{0xffff6b68, 0xffd0303d}, Pair{0xfff2777a, 0xffd0303d}, Pair{0xffff7a6e, 0xffd0303d},
    Pair{0xffdb5c5c, 0xffd0303d}, Pair{0xff8fd19e, 0xff208a3c}, Pair{0xff5fad65, 0xff208a3c}, Pair{0xff5fb865, 0xff208a3c},
    Pair{0xff45322b, 0xffffecdf},
    // Programs.
    Pair{0xffcf8e6d, 0xff0033b3}, Pair{0xff6aab73, 0xff067d17}, Pair{0xff2aacb8, 0xff1750eb}, Pair{0xff56a8f5, 0xff00627a}, Pair{0xff7a7e85, 0xff8c8c8c},
};

QRgb inUse(QRgb dark) {
    if (gLook == Theme::Look::Dark) {
        return dark;
    }
    const auto found = std::ranges::find(kPairs, dark, &Pair::dark);
    return found == kPairs.end() ? dark : found->light;
}

/// Light greys become dark ones and the other way round; colours stay, only
/// the brightest get darker, to be seen on white.
QRgb forLightBack(QRgb pixel) {
    if (qAlpha(pixel) == 0) {
        return pixel;
    }
    const QColor from = QColor::fromRgba(pixel);
    const double grey = 1.0 - std::clamp((from.valueF() * from.hsvSaturationF() * 255.0F - 12.0F) / 60.0F, 0.0F, 1.0F);
    const double turned = std::clamp(255.0 - (qGray(pixel) - 0x2b) * 1.02, 0x40 * 1.0, 255.0);
    const double shade = qGray(pixel) > 150 ? 0.82 : 1.0;
    const auto mixed = [&](int value) { return std::clamp(static_cast<int>(std::lround(grey * turned + (1.0 - grey) * value * shade)), 0, 255); };
    return qRgba(mixed(from.red()), mixed(from.green()), mixed(from.blue()), qAlpha(pixel));
}

} // namespace

Shade::operator QColor() const {
    return QColor::fromRgb(inUse(dark));
}

QString Shade::name() const {
    return QColor::fromRgb(dark).name();
}

Theme::Look Theme::look() noexcept {
    return gLook;
}

QString Theme::css(QString text) {
    if (gLook == Look::Dark) {
        return text;
    }
    static const QRegularExpression kColor{QStringLiteral("#[0-9a-fA-F]{6}\\b")};
    qsizetype from = 0;
    for (auto found = kColor.match(text); found.hasMatch(); found = kColor.match(text, from)) {
        const QString name = QColor::fromRgb(inUse(QColor{found.captured()}.rgb())).name();
        text.replace(found.capturedStart(), found.capturedLength(), name);
        from = found.capturedStart() + name.size();
    }
    return text;
}

QPixmap Theme::icon(const QPixmap& drawn) {
    if (gLook == Look::Dark) {
        return drawn;
    }
    QImage image = drawn.toImage().convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        std::transform(line, line + image.width(), line, forLightBack);
    }
    auto out = QPixmap::fromImage(image);
    out.setDevicePixelRatio(drawn.devicePixelRatio());
    return out;
}

void Theme::apply(QApplication& app, Look look) {
    gLook = look;
    QApplication::setStyle(new JetBrainsStyle{QStyleFactory::create(QStringLiteral("Fusion"))});

    using P = CadPalette;
    QPalette pal;
    pal.setColor(QPalette::Window, P::kGray2);
    pal.setColor(QPalette::WindowText, P::kGray12);
    pal.setColor(QPalette::Base, P::kGray2);
    pal.setColor(QPalette::AlternateBase, Shade{0xff303235});
    pal.setColor(QPalette::Text, P::kGray12);
    pal.setColor(QPalette::PlaceholderText, P::kGray7);
    pal.setColor(QPalette::Button, P::kGray2);
    pal.setColor(QPalette::ButtonText, P::kGray12);
    pal.setColor(QPalette::BrightText, Shade{0xffffffff});
    pal.setColor(QPalette::Highlight, P::kSelection);
    pal.setColor(QPalette::HighlightedText, P::kGray12);
    pal.setColor(QPalette::ToolTipBase, P::kGray2);
    pal.setColor(QPalette::ToolTipText, P::kGray12);
    pal.setColor(QPalette::Link, P::kBlueLight);
    pal.setColor(QPalette::Light, P::kGray4);
    pal.setColor(QPalette::Midlight, P::kGray3);
    pal.setColor(QPalette::Mid, P::kGray4);
    pal.setColor(QPalette::Dark, P::kGray1);
    pal.setColor(QPalette::Shadow, Shade{0xff0f1012});
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
        pal.setColor(QPalette::Disabled, role, P::kGray7);
    }
    QApplication::setPalette(pal);

    QFont font{QStringLiteral("Segoe UI")};
    font.setFamilies({QStringLiteral("Inter"), QStringLiteral("Segoe UI"), QStringLiteral("Noto Sans")});
    font.setPixelSize(13);
    QApplication::setFont(font);

    app.setStyleSheet(styleSheet());
}

QString Theme::styleSheet() {
    return css(QStringLiteral(R"(
        QMainWindow, QDialog {
            background-color: #2b2d30;
            color: #dfe1e5;
        }
        QMainWindow::separator {
            background-color: #1e1f23;
            width: 1px;
            height: 1px;
        }
        QMainWindow::separator:hover {
            background-color: #3574f0;
        }

        QToolTip {
            background-color: #2b2d30;
            color: #dfe1e5;
            border: 1px solid #43454a;
            border-radius: 4px;
            padding: 6px 8px;
        }

        QMenuBar {
            background-color: #2b2d30;
            color: #dfe1e5;
            border-bottom: 1px solid #1e1f23;
            padding: 2px 4px;
        }
        QMenuBar::item {
            background: transparent;
            padding: 4px 8px;
            border-radius: 4px;
        }
        QMenuBar::item:selected, QMenuBar::item:pressed {
            background-color: #393b40;
        }

        QMenu {
            background-color: #2b2d30;
            color: #dfe1e5;
            border: 1px solid #43454a;
            padding: 6px 0px;
        }
        QMenu::icon {
            padding-left: 8px;
        }
        QMenu::indicator {
            width: 14px;
            height: 14px;
            margin-left: 8px;
        }
        QMenu::indicator:checked {
            background-color: #3574f0;
            border: 1px solid #3574f0;
            border-radius: 3px;
        }
        QMenu::item {
            padding: 4px 28px 4px 10px;
            margin: 0px 6px;
            border-radius: 4px;
            background-color: transparent;
            color: #dfe1e5;
        }
        QMenu::item:selected {
            background-color: #2e436e;
        }
        QMenu::item:disabled {
            color: #6f737a;
            background-color: transparent;
        }
        QMenu::separator {
            height: 1px;
            background: #393b40;
            margin: 4px 14px;
        }

        QToolBar {
            background-color: #2b2d30;
            border: none;
            spacing: 2px;
            padding: 1px 2px;
        }
        QToolBar::handle:horizontal {
            width: 6px;
            margin: 6px 2px;
            border-left: 2px dotted #4e5157;
        }
        QToolBar::handle:vertical {
            height: 6px;
            margin: 2px 6px;
            border-top: 2px dotted #4e5157;
        }
        QToolBar::separator:horizontal {
            width: 1px;
            background-color: #393b40;
            margin: 5px 2px;
        }
        QToolBar::separator:vertical {
            height: 1px;
            background-color: #393b40;
            margin: 4px 5px;
        }

        QToolButton {
            background-color: transparent;
            color: #dfe1e5;
            border: 1px solid transparent;
            border-radius: 4px;
            padding: 3px;
            margin: 0px;
        }
        QToolButton[popupMode="1"] {
            padding-right: 14px;
        }
        QToolButton::menu-button {
            border: none;
            width: 12px;
        }
        QToolButton:hover {
            background-color: #393b40;
        }
        QToolButton:pressed {
            background-color: #43454a;
        }
        QToolButton:checked {
            background-color: #2e436e;
        }
        QToolButton:checked:hover {
            background-color: #35538f;
        }

        QPushButton {
            background-color: #2b2d30;
            color: #dfe1e5;
            border: 1px solid #4e5157;
            border-radius: 4px;
            padding: 4px 14px;
        }
        QPushButton:hover {
            border-color: #6f737a;
        }
        QPushButton:pressed {
            background-color: #393b40;
        }
        QPushButton:default {
            background-color: #3574f0;
            border-color: #3574f0;
            color: white;
        }
        QPushButton:default:hover {
            background-color: #3d7af2;
        }
        QPushButton:disabled {
            color: #6f737a;
            border-color: #393b40;
        }
        QPushButton:default:disabled {
            background-color: #2b2d30;
        }

        QLineEdit, QSpinBox, QDoubleSpinBox, QPlainTextEdit, QTextEdit {
            background-color: #2b2d30;
            color: #dfe1e5;
            border: 1px solid #4e5157;
            border-radius: 4px;
            padding: 2px 6px;
            selection-background-color: #214283;
        }
        QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus {
            border: 1px solid #3574f0;
        }
        QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled {
            color: #6f737a;
        }

        QComboBox {
            background-color: #2b2d30;
            color: #dfe1e5;
            border: 1px solid #4e5157;
            border-radius: 4px;
            padding: 1px 20px 1px 8px;
            min-height: 20px;
        }
        QToolBar QComboBox {
            padding: 1px 0px 1px 5px; /* the drop-down takes its own width */
        }
        QComboBox:hover {
            border: 1px solid #6f737a;
        }
        QComboBox:focus {
            border: 1px solid #3574f0;
        }
        QComboBox:disabled {
            color: #6f737a;
            border: 1px solid #393b40;
        }
        QComboBox::drop-down {
            subcontrol-origin: padding;
            subcontrol-position: top right;
            width: 18px;
            border: none;
            background: transparent;
        }
        QComboBox::down-arrow, QAbstractSpinBox::down-arrow {
            image: url(:/icons/controls/arrow_down.svg);
            width: 8px;
            height: 5px;
        }
        QAbstractSpinBox::up-arrow {
            image: url(:/icons/controls/arrow_up.svg);
            width: 8px;
            height: 5px;
        }
        QAbstractSpinBox::up-button, QAbstractSpinBox::down-button {
            subcontrol-origin: border;
            width: 18px;
            border: none;
            background: transparent;
        }
        QAbstractSpinBox::up-button {
            subcontrol-position: top right;
        }
        QAbstractSpinBox::down-button {
            subcontrol-position: bottom right;
        }
        QAbstractSpinBox::up-button:hover, QAbstractSpinBox::down-button:hover {
            background-color: #393b40;
        }
        QComboBox QAbstractItemView {
            background-color: #2b2d30;
            color: #dfe1e5;
            selection-background-color: #2e436e;
            selection-color: #dfe1e5;
            border: 1px solid #43454a;
            outline: none;
            padding: 4px;
        }

        QCheckBox, QRadioButton, QLabel, QGroupBox {
            color: #dfe1e5;
        }

        QCheckBox::indicator, QGroupBox::indicator, QAbstractItemView::indicator, QRadioButton::indicator {
            width: 12px;
            height: 12px;
            background-color: #2b2d30;
            border: 1px solid #6f737a;
            border-radius: 3px;
        }
        QRadioButton::indicator {
            border-radius: 7px;
        }
        QCheckBox::indicator:hover, QGroupBox::indicator:hover, QRadioButton::indicator:hover {
            border-color: #3574f0;
        }
        QCheckBox::indicator:checked, QGroupBox::indicator:checked, QAbstractItemView::indicator:checked {
            background-color: #3574f0;
            border-color: #3574f0;
            image: url(:/icons/controls/check.svg);
        }
        QCheckBox::indicator:indeterminate, QAbstractItemView::indicator:indeterminate {
            background-color: #3574f0;
            border-color: #3574f0;
            image: url(:/icons/controls/partly.svg);
        }
        QRadioButton::indicator:checked {
            background-color: #3574f0;
            border-color: #3574f0;
            image: url(:/icons/controls/radio.svg);
        }
        QCheckBox::indicator:disabled, QGroupBox::indicator:disabled, QAbstractItemView::indicator:disabled,
        QRadioButton::indicator:disabled {
            border-color: #4e5157;
        }
        QCheckBox::indicator:checked:disabled, QGroupBox::indicator:checked:disabled,
        QAbstractItemView::indicator:checked:disabled, QRadioButton::indicator:checked:disabled {
            background-color: #6f737a;
        }

        QTabBar::tab {
            background: transparent;
            color: #ced0d6;
            padding: 6px 12px;
            border: none;
            border-bottom: 2px solid transparent;
        }
        QTabBar::tab:hover {
            background-color: #393b40;
        }
        QTabBar::tab:selected {
            color: #dfe1e5;
            border-bottom: 2px solid #3574f0;
        }

        QMainWindow > QTabBar::tab {
            padding: 6px 8px;
        }

        QHeaderView::section {
            background-color: #2b2d30;
            color: #ced0d6;
            border: none;
            border-right: 1px solid #393b40;
            border-bottom: 1px solid #393b40;
            padding: 4px 6px;
        }

        /* Thin, JetBrains-style scroll bars */
        QScrollBar:horizontal {
            background: transparent;
            height: 10px;
            border: none;
        }
        QScrollBar:vertical {
            background: transparent;
            width: 10px;
            border: none;
        }
        QScrollBar::handle:horizontal {
            background: #4e5157;
            min-width: 30px;
            margin: 2px;
            border-radius: 3px;
        }
        QScrollBar::handle:vertical {
            background: #4e5157;
            min-height: 30px;
            margin: 2px;
            border-radius: 3px;
        }
        QScrollBar::handle:hover {
            background: #6f737a;
        }
        QScrollBar::add-line, QScrollBar::sub-line {
            width: 0px;
            height: 0px;
        }
        QScrollBar::add-page, QScrollBar::sub-page {
            background: transparent;
        }

        QStatusBar {
            background-color: #2b2d30;
            color: #9da0a8;
            border-top: 1px solid #1e1f23;
            min-height: 26px;
        }
        QStatusBar::item {
            border: none;
        }

        QDockWidget {
            color: #dfe1e5;
        }
    )"));
}

} // namespace pongocad::ui
