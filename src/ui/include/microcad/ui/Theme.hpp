#pragma once

#include <QColor>
#include <QImage>
#include <QPixmap>
#include <QString>

class QApplication;

namespace microcad::ui {

/// A colour of the UI, written down as it is in the dark theme. Becomes the
/// colour of the theme in use when it is painted with.
struct Shade {
    QRgb dark{};

    operator QColor() const; // NOLINT(google-explicit-constructor): stands for a colour
    /// For style sheets that go through Theme::css().
    [[nodiscard]] QString name() const;
};

// Colours of the JetBrains "New UI" (IntelliJ Platform Int UI).
// Every colour in the UI should come from here or follow these values.
struct CadPalette {
    // Neutral greys, darkest to lightest.
    static constexpr Shade kGray1{0xff1e1f22};  // editor / canvas
    static constexpr Shade kGray2{0xff2b2d30};  // window, tool windows, toolbars
    static constexpr Shade kGray3{0xff393b40};  // hover, separators
    static constexpr Shade kGray4{0xff43454a};  // borders, pressed
    static constexpr Shade kGray5{0xff4e5157};  // input borders
    static constexpr Shade kGray7{0xff6f737a};  // disabled text
    static constexpr Shade kGray8{0xff868a91};  // muted text
    static constexpr Shade kGray11{0xffced0d6}; // icons, secondary text
    static constexpr Shade kGray12{0xffdfe1e5}; // primary text
    static constexpr Shade kGap{0xff1e1f23};    // lines between panels

    // Accents.
    static constexpr Shade kBlue{0xff3574f0};      // focus, primary button
    static constexpr Shade kBlueLight{0xff548af7}; // links, icon accent
    static constexpr Shade kSelection{0xff2e436e}; // selected row / toggled
    static constexpr Shade kGreen{0xff5fb865};
    static constexpr Shade kRed{0xffdb5c5c};

    // Roles.
    static constexpr Shade kWindowBg = kGray2;
    static constexpr Shade kCanvasBg = kGray1;
    static constexpr Shade kGridMinor{0xff26282b};
    static constexpr Shade kGridMajor{0xff313337};
    static constexpr Shade kTextPrimary = kGray12;
    static constexpr Shade kTextMuted = kGray8;
};

class Theme {
public:
    enum class Look { Dark, Light };

    /// Fusion style, palette, UI font and the global style sheet. Once, before
    /// the first window: windows and icons keep the colours they are made with.
    static void apply(QApplication& app, Look look = Look::Dark);
    [[nodiscard]] static Look look() noexcept;
    [[nodiscard]] static QString styleSheet();

    /// Style sheets and rich text are written with the colours of the dark
    /// theme; this puts in those of the theme in use.
    [[nodiscard]] static QString css(QString text);
    /// The same for icons, drawn for a dark background.
    [[nodiscard]] static QPixmap icon(const QPixmap& drawn);
};

} // namespace microcad::ui
