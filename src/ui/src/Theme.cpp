#include <microcad/ui/Theme.hpp>

#include <QApplication>
#include <QFont>
#include <QPalette>
#include <QProxyStyle>
#include <QStyleFactory>

namespace microcad::ui {

namespace {

// Fusion underlines menu mnemonics all the time; JetBrains IDEs (and native
// Windows) show them only while Alt is held.
class JetBrainsStyle final : public QProxyStyle {
public:
    using QProxyStyle::QProxyStyle;

    int styleHint(
        StyleHint hint,
        const QStyleOption* option,
        const QWidget* widget,
        QStyleHintReturn* returnData
    ) const override {
        if (hint == SH_UnderlineShortcut) {
            return 0;
        }
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }
};

} // namespace

void Theme::apply(QApplication& app) {
    QApplication::setStyle(new JetBrainsStyle{QStyleFactory::create(QStringLiteral("Fusion"))});

    using P = CadPalette;
    QPalette pal;
    pal.setColor(QPalette::Window, P::kGray2);
    pal.setColor(QPalette::WindowText, P::kGray12);
    pal.setColor(QPalette::Base, P::kGray2);
    pal.setColor(QPalette::AlternateBase, QColor{0x30, 0x32, 0x35});
    pal.setColor(QPalette::Text, P::kGray12);
    pal.setColor(QPalette::PlaceholderText, P::kGray7);
    pal.setColor(QPalette::Button, P::kGray2);
    pal.setColor(QPalette::ButtonText, P::kGray12);
    pal.setColor(QPalette::BrightText, Qt::white);
    pal.setColor(QPalette::Highlight, P::kSelection);
    pal.setColor(QPalette::HighlightedText, P::kGray12);
    pal.setColor(QPalette::ToolTipBase, P::kGray2);
    pal.setColor(QPalette::ToolTipText, P::kGray12);
    pal.setColor(QPalette::Link, P::kBlueLight);
    pal.setColor(QPalette::Light, P::kGray4);
    pal.setColor(QPalette::Midlight, P::kGray3);
    pal.setColor(QPalette::Mid, P::kGray4);
    pal.setColor(QPalette::Dark, P::kGray1);
    pal.setColor(QPalette::Shadow, QColor{0x0f, 0x10, 0x12});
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
    return QStringLiteral(R"(
        QMainWindow, QDialog {
            background-color: #2b2d30;
            color: #dfe1e5;
        }
        QMainWindow::separator {
            background-color: #1e1f22;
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
            border-bottom: 1px solid #1e1f22;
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
            padding: 3px;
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
            margin: 5px 4px;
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
            color: #ffffff;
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
            border-top: 1px solid #1e1f22;
            min-height: 26px;
        }
        QStatusBar::item {
            border: none;
        }

        QDockWidget {
            color: #dfe1e5;
        }
    )");
}

} // namespace microcad::ui
