#pragma once

#include <opencad2d/core/geometry/Text.hpp>

#include <QHash>
#include <QPainterPath>
#include <QPointF>
#include <QString>

#include <functional>

class QPainter;

namespace opencad2d::ui {

/// Draws model texts with the pen of the painter. Glyphs are fitted to the
/// widths the model has for the font, so a missing font only changes the
/// letters, never the size of the text. Remembers outlines between calls.
class GlyphPainter {
public:
    using ToScreen = std::function<QPointF(const core::geometry::Vec2&)>;

    void draw(QPainter& painter, const core::geometry::Text& text, double pixelsPerUnit, const ToScreen& toScreen);

private:
    struct Face {
        double capHeight{1.0};
        bool hairline{false}; ///< letters of single lines, like those of .shx fonts
        QHash<QString, QPainterPath> lines{};
    };
    /// Outlines of the lines drawn so far, by font.
    QHash<QString, Face> faces_{};
};

} // namespace opencad2d::ui
