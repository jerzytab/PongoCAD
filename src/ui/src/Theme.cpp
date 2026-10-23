#include <opencad2d/ui/Theme.hpp>

namespace opencad2d::ui {

QString Theme::autoCad2027StyleSheet() {
    return QStringLiteral(R"(
        QMainWindow {
            background-color: #2b2f36;
            color: #e4e7ec;
        }
        QMainWindow::separator {
            background-color: #1d2026;
            width: 4px;
            height: 4px;
        }
        QMainWindow::separator:hover {
            background-color: #388bf2;
        }

        /* Rich ToolTip (AutoCAD 2027 style as in screenshot 1) */
        QToolTip {
            background-color: #f2f2f2;
            color: #3b3b3b;
            border: 1px solid #a0a0a0;
            padding: 8px 10px;
            font-family: 'Segoe UI', sans-serif;
            font-size: 12px;
        }

        /* Menu Bar (Dark bar, Light classic dropdown menus as in screenshots 2-5) */
        QMenuBar {
            background-color: #262930;
            color: #dcdfe4;
            border-bottom: 1px solid #1b1e23;
            padding: 1px 4px;
            font-size: 12px;
        }
        QMenuBar::item {
            background: transparent;
            padding: 3px 8px;
        }
        QMenuBar::item:selected, QMenuBar::item:pressed {
            background-color: #3d4654;
            color: #ffffff;
        }

        QMenu {
            background-color: #f2f2f2;
            color: #111111;
            border: 1px solid #8a8a8a;
            padding: 2px 0px;
            font-family: 'Segoe UI', sans-serif;
            font-size: 12px;
        }
        QMenu::icon {
            padding-left: 4px;
        }
        QMenu::indicator {
            width: 16px;
            height: 16px;
            margin-left: 3px;
        }
        QMenu::indicator:checked {
            background-color: #90c8f6;
            border: 1px solid #0078d7;
        }
        QMenu::item {
            padding: 4px 24px 4px 6px;
            background-color: transparent;
            color: #111111;
        }
        QMenu::item:selected {
            background-color: #0078d7;
            color: #ffffff;
        }
        QMenu::item:disabled {
            color: #8d8d8d;
            background-color: transparent;
        }
        QMenu::separator {
            height: 1px;
            background: #d5d5d5;
            margin: 4px 2px;
        }

        /* Dockable Toolbars (acad.cuix style) */
        QToolBar {
            background-color: #363b42;
            border: 1px solid #23272d;
            spacing: 2px;
            padding: 2px;
        }
        QToolBar::handle:horizontal {
            width: 8px;
            background-color: #2e3239;
            border-right: 1px solid #494f59;
            margin: 2px 2px 2px 1px;
        }
        QToolBar::handle:vertical {
            height: 8px;
            background-color: #2e3239;
            border-bottom: 1px solid #494f59;
            margin: 1px 2px 2px 2px;
        }
        QToolBar::separator:horizontal {
            width: 1px;
            background-color: #4d535e;
            margin: 3px 3px;
        }
        QToolBar::separator:vertical {
            height: 1px;
            background-color: #4d535e;
            margin: 3px 3px;
        }

        /* Tool Buttons */
        QToolButton {
            background-color: transparent;
            color: #e4e7ec;
            border: 1px solid transparent;
            border-radius: 2px;
            padding: 2px;
            margin: 0px;
        }
        QToolButton:hover {
            background-color: #48505c;
            border: 1px solid #636e7e;
        }
        QToolButton:pressed, QToolButton:checked {
            background-color: #255799;
            border: 1px solid #4a90e2;
        }

        /* Combo Boxes in Toolbars */
        QComboBox {
            background-color: #f0f1f4;
            color: #181a1f;
            border: 1px solid #6c727d;
            border-radius: 1px;
            padding: 1px 20px 1px 6px;
            min-height: 20px;
            font-size: 11px;
        }
        QComboBox:hover {
            border: 1px solid #388bf2;
        }
        QComboBox:disabled {
            background-color: #b8bcc4;
            color: #6b7078;
            border: 1px solid #8a8f99;
        }
        QComboBox::drop-down {
            subcontrol-origin: padding;
            subcontrol-position: top right;
            width: 16px;
            border-left: 1px solid #c2c6ce;
            background-color: #e4e6eb;
        }
        QComboBox QAbstractItemView {
            background-color: #ffffff;
            color: #181a1f;
            selection-background-color: #0078d7;
            selection-color: #ffffff;
            border: 1px solid #5a606b;
        }

        /* ScrollBars around Canvas */
        QScrollBar:horizontal {
            background: #eef0f3;
            height: 15px;
            border-top: 1px solid #b5b9c0;
        }
        QScrollBar::handle:horizontal {
            background: #c1c5cd;
            min-width: 30px;
            margin: 1px;
        }
        QScrollBar:vertical {
            background: #eef0f3;
            width: 15px;
            border-left: 1px solid #b5b9c0;
        }
        QScrollBar::handle:vertical {
            background: #c1c5cd;
            min-height: 30px;
            margin: 1px;
        }

        /* Status Bar */
        QStatusBar {
            background-color: #262a30;
            color: #cfd4dc;
            border-top: 1px solid #181b20;
            min-height: 24px;
            font-size: 11px;
        }
        QStatusBar::item {
            border: none;
        }
    )");
}

} // namespace opencad2d::ui
