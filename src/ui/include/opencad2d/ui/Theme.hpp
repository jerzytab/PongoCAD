#pragma once

#include <QColor>
#include <QString>

namespace opencad2d::ui {

struct CadPalette {
    static inline const QColor kWindowBg{0x2b, 0x2f, 0x36};
    static inline const QColor kHeaderBg{0x1f, 0x23, 0x29};
    static inline const QColor kToolbarBg{0x35, 0x3a, 0x42};
    static inline const QColor kToolbarBorder{0x47, 0x4d, 0x57};
    static inline const QColor kCanvasBg{0x21, 0x28, 0x30};
    static inline const QColor kGridMinor{0x29, 0x31, 0x3b};
    static inline const QColor kGridMajor{0x34, 0x3e, 0x4b};
    static inline const QColor kAccentBlue{0x38, 0x8b, 0xf2};
    static inline const QColor kTextPrimary{0xe4, 0xe7, 0xec};
    static inline const QColor kTextMuted{0x9b, 0xa3, 0xb0};
    static inline const QColor kCommandHistoryBg{0xd5, 0xd8, 0xdd};
    static inline const QColor kCommandInputBg{0xff, 0xff, 0xff};
    static inline const QColor kCommandText{0x1a, 0x1d, 0x21};
};

class Theme {
public:
    [[nodiscard]] static QString autoCad2027StyleSheet();
};

} // namespace opencad2d::ui
