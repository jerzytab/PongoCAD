#pragma once

#include <microcad/core/geometry/Text.hpp>

#include <QColor>
#include <QHash>
#include <QPainterPath>
#include <QPointF>
#include <QString>

#include <functional>

class QPainter;

namespace microcad::ui {

/// Behind letters that are a field, on the screen only.
inline constexpr QColor kFieldGround{128, 134, 146, 90};

/// Draws model texts with the pen of the painter. Glyphs are fitted to the
/// widths the model has for the font, so a missing font only changes the
/// letters, never the size of the text. Remembers outlines between calls.
class GlyphPainter {
public:
    using ToScreen = std::function<QPointF(const core::geometry::Vec2&)>;

    using ToColor = std::function<QColor(const core::geometry::Rgb&)>;

    /// Parts with a colour of their own get it through `toColor`; without it
    /// everything has the colour of the pen.
    void draw(
        QPainter& painter, const core::geometry::Text& text, double pixelsPerUnit, const ToScreen& toScreen,
        const ToColor& toColor = {}
    );

private:
    struct Face {
        double capHeight{1.0};
        bool hairline{false}; ///< letters of single lines, like those of .shx fonts
        QHash<QString, QPainterPath> lines{};
    };
    [[nodiscard]] Face& faceOf(const core::geometry::TextPiece& piece);
    void drawPiece(
        QPainter& painter, const core::geometry::TextPiece& piece, core::geometry::Angle rotation,
        double pixelsPerUnit, const ToScreen& toScreen
    );

    /// Outlines of the pieces drawn so far, by font.
    QHash<QString, Face> faces_{};
};

} // namespace microcad::ui
