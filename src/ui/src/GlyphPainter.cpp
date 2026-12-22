#include <microcad/ui/GlyphPainter.hpp>

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPen>
#include <QStringList>
#include <QTransform>

#include <algorithm>
#include <cmath>

namespace microcad::ui {

namespace {

constexpr int kGlyphSize = 100;

QFont fontOf(const core::geometry::TextPiece& piece) {
    QFont font{QStringList{QString::fromStdString(piece.font), QStringLiteral("Arial")}};
    font.setPixelSize(kGlyphSize);
    font.setHintingPreference(QFont::PreferNoHinting);
    font.setBold(piece.format.bold);
    font.setItalic(piece.format.italic);
    font.setLetterSpacing(QFont::PercentageSpacing, 100.0 * piece.format.tracking);
    return font;
}

} // namespace

void GlyphPainter::draw(
    QPainter& painter, const core::geometry::Text& text, double pixelsPerUnit, const ToScreen& toScreen,
    const ToColor& toColor
) {
    const QPen pen = painter.pen();
    for (const auto& line : text.layout()) {
        for (const auto& piece : line.pieces) {
            if (toColor && piece.format.color) {
                QPen own = pen;
                own.setColor(toColor(*piece.format.color));
                painter.setPen(own);
                drawPiece(painter, piece, text.rotation, pixelsPerUnit, toScreen);
                painter.setPen(pen);
            } else {
                drawPiece(painter, piece, text.rotation, pixelsPerUnit, toScreen);
            }
        }
    }
}

GlyphPainter::Face& GlyphPainter::faceOf(const core::geometry::TextPiece& piece) {
    const auto& format = piece.format;
    const QString key = QStringLiteral("%1|%2%3|%4")
                            .arg(QString::fromStdString(piece.font))
                            .arg(format.bold ? 1 : 0)
                            .arg(format.italic ? 1 : 0)
                            .arg(format.tracking);
    auto face = faces_.find(key);
    if (face == faces_.end()) {
        const QFont font = fontOf(piece);
        QPainterPath capital;
        capital.addText(QPointF{0.0, 0.0}, font, QStringLiteral("H"));
        QPainterPath stem;
        stem.addText(QPointF{0.0, 0.0}, font, QStringLiteral("|"));
        const double height = -capital.boundingRect().top();
        face = faces_.insert(key, Face{
            height > 0.0 ? height : 0.7 * kGlyphSize,
            !format.italic && stem.boundingRect().width() < 0.04 * height, {}
        });
    }
    return *face;
}

void GlyphPainter::drawPiece(
    QPainter& painter, const core::geometry::TextPiece& piece, core::geometry::Angle rotation, double pixelsPerUnit,
    const ToScreen& toScreen
) {
    constexpr double kReadablePx = 2.0;
    constexpr qsizetype kMaxCachedLines = 4096;
    if (piece.width <= 0.0) {
        return;
    }
    const auto right = core::geometry::Vec2::fromPolar(1.0, rotation);
    const auto& origin = piece.origin;
    const QPointF o = toScreen(origin);
    if (piece.rule) {
        painter.drawLine(o, toScreen(origin + right * piece.width));
        return;
    }
    if (piece.height * pixelsPerUnit < kReadablePx) {
        // Too small to read: a line in its place, much cheaper.
        painter.drawLine(o, toScreen(origin + right * piece.width));
        return;
    }
    // Up along the letters: a slant pushes their tops to the side.
    const auto up = right.perpCcw() + right * std::tan(piece.oblique.radians());
    const QPen pen = painter.pen();

    auto& face = faceOf(piece);
    if (face.lines.size() >= kMaxCachedLines) {
        face.lines.clear();
    }
    const QString letters = QString::fromStdString(piece.text);
    auto outline = face.lines.find(letters);
    if (outline == face.lines.end()) {
        // Laid out to a width of 1, whatever the font on this computer.
        const QFont font = fontOf(piece);
        const double advance = QFontMetricsF{font}.horizontalAdvance(letters);
        QPainterPath path;
        path.addText(QPointF{0.0, 0.0}, font, letters);
        outline = face.lines.insert(letters, QTransform::fromScale(advance > 0.0 ? 1.0 / advance : 1.0, 1.0).map(path));
    }
    // Glyph x runs along the baseline, glyph y down from it.
    const QPointF ex = toScreen(origin + right * piece.width) - o;
    const QPointF ey = toScreen(origin - up * (piece.height / face.capHeight)) - o;
    const QPainterPath shape = QTransform{ex.x(), ex.y(), ey.x(), ey.y(), o.x(), o.y()}.map(*outline);
    // A wide solid pen is a dimension with a lineweight, not a glow.
    const bool glow = pen.widthF() > 2.0 && pen.color().alpha() < 255;
    if (glow) {
        painter.strokePath(shape, pen); // selection and hover glow
    } else {
        painter.fillPath(shape, pen.color());
        if (face.hairline) {
            painter.strokePath(shape, pen); // too thin to be seen when only filled
        }
    }

    const auto& format = piece.format;
    const auto line = [&](bool wanted, double place) {
        if (!wanted) {
            return;
        }
        if (!glow && !face.hairline) {
            QPen thick = pen;
            thick.setStyle(Qt::SolidLine);
            thick.setCapStyle(Qt::FlatCap);
            thick.setWidthF(std::max(pen.widthF(), 0.07 * piece.height * pixelsPerUnit));
            painter.setPen(thick);
        }
        const auto from = origin + up * (place * piece.height);
        painter.drawLine(toScreen(from), toScreen(from + right * piece.width));
        painter.setPen(pen);
    };
    line(format.underline, -0.2);
    line(format.overline, 1.2);
    line(format.strikethrough, 0.45);
}

} // namespace microcad::ui
