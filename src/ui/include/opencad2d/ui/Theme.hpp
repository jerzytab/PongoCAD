#pragma once

#include <QColor>
#include <QString>

class QApplication;

namespace opencad2d::ui {

// Colours of the JetBrains "New UI" dark theme (IntelliJ Platform Int UI).
// Every colour in the UI should come from here or follow these values.
struct CadPalette {
    // Neutral greys, darkest to lightest.
    static inline const QColor kGray1{0x1e, 0x1f, 0x22};  // editor / canvas, panel gaps
    static inline const QColor kGray2{0x2b, 0x2d, 0x30};  // window, tool windows, toolbars
    static inline const QColor kGray3{0x39, 0x3b, 0x40};  // hover, separators
    static inline const QColor kGray4{0x43, 0x45, 0x4a};  // borders, pressed
    static inline const QColor kGray5{0x4e, 0x51, 0x57};  // input borders
    static inline const QColor kGray7{0x6f, 0x73, 0x7a};  // disabled text
    static inline const QColor kGray8{0x86, 0x8a, 0x91};  // muted text
    static inline const QColor kGray11{0xce, 0xd0, 0xd6}; // icons, secondary text
    static inline const QColor kGray12{0xdf, 0xe1, 0xe5}; // primary text

    // Accents.
    static inline const QColor kBlue{0x35, 0x74, 0xf0};          // focus, primary button
    static inline const QColor kBlueLight{0x54, 0x8a, 0xf7};     // links, icon accent
    static inline const QColor kSelection{0x2e, 0x43, 0x6e};     // selected row / toggled
    static inline const QColor kSelectionHover{0x35, 0x53, 0x8f};
    static inline const QColor kGreen{0x5f, 0xb8, 0x65};
    static inline const QColor kRed{0xdb, 0x5c, 0x5c};
    static inline const QColor kYellow{0xf2, 0xc5, 0x5c};
    static inline const QColor kOrange{0xe0, 0x88, 0x55};
    static inline const QColor kPurple{0xa5, 0x71, 0xe6};

    // Roles.
    static inline const QColor kWindowBg = kGray2;
    static inline const QColor kCanvasBg = kGray1;
    static inline const QColor kGridMinor{0x26, 0x28, 0x2b};
    static inline const QColor kGridMajor{0x31, 0x33, 0x37};
    static inline const QColor kTextPrimary = kGray12;
    static inline const QColor kTextMuted = kGray8;
};

class Theme {
public:
    // Fusion style, dark palette, UI font and the global style sheet.
    static void apply(QApplication& app);
    [[nodiscard]] static QString styleSheet();
};

} // namespace opencad2d::ui
