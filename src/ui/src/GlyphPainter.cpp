#include <opencad2d/ui/GlyphPainter.hpp>

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPen>
#include <QStringList>
#include <QTransform>

#include <cmath>

namespace opencad2d::ui {

namespace {

constexpr int kGlyphSize = 100;

QFont fontOf(const QString& family) {
    QFont font{QStringList{family, QStringLiteral("Arial")}};
    font.setPixelSize(kGlyphSize);
    font.setHintingPreference(QFont::PreferNoHinting);
    return font;
}

} // namespace

void GlyphPainter::draw(
    QPainter& painter, const core::geometry::Text& text, double pixelsPerUnit, const ToScreen& toScreen
) {
    constexpr double kReadablePx = 2.0;
    constexpr qsizetype kMaxCachedLines = 4096;
    const bool readable = text.height * pixelsPerUnit >= kReadablePx;
    const auto right = core::geometry::Vec2::fromPolar(1.0, text.rotation);
    // Up along the letters: a slant pushes their tops to the side.
    const auto up = right.perpCcw() + right * std::tan(text.shownOblique().radians());
    const QPen pen = painter.pen();

    const QString family = QString::fromStdString(text.style.font);
    auto face = faces_.find(family);
    if (face == faces_.end()) {
        QPainterPath capital;
        capital.addText(QPointF{0.0, 0.0}, fontOf(family), QStringLiteral("H"));
        QPainterPath stem;
        stem.addText(QPointF{0.0, 0.0}, fontOf(family), QStringLiteral("|"));
        const double height = -capital.boundingRect().top();
        face = faces_.insert(family, Face{
            height > 0.0 ? height : 0.7 * kGlyphSize, stem.boundingRect().width() < 0.04 * height, {}
        });
    }
    if (face->lines.size() >= kMaxCachedLines) {
        face->lines.clear();
    }

    const double scaleY = text.height / face->capHeight;
    const auto lines = text.lines();
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const double width = text.lineWidth(lines[i]);
        if (width <= 0.0) {
            continue;
        }
        const auto origin = text.lineOrigin(i);
        const QPointF o = toScreen(origin);
        if (!readable) {
            // Too small to read: a line in its place, much cheaper.
            painter.drawLine(o, toScreen(origin + right * width));
            continue;
        }
        const QString line = QString::fromUtf8(lines[i].data(), static_cast<qsizetype>(lines[i].size()));
        auto outline = face->lines.find(line);
        if (outline == face->lines.end()) {
            // Laid out to a width of 1, whatever the font on this computer.
            const QFont font = fontOf(family);
            const double advance = QFontMetricsF{font}.horizontalAdvance(line);
            QPainterPath path;
            path.addText(QPointF{0.0, 0.0}, font, line);
            outline = face->lines.insert(line, QTransform::fromScale(advance > 0.0 ? 1.0 / advance : 1.0, 1.0).map(path));
        }
        // Glyph x runs along the baseline, glyph y down from it.
        const QPointF ex = toScreen(origin + right * width) - o;
        const QPointF ey = toScreen(origin - up * scaleY) - o;
        const QPainterPath shape = QTransform{ex.x(), ex.y(), ey.x(), ey.y(), o.x(), o.y()}.map(*outline);
        // A wide solid pen is a dimension with a lineweight, not a glow.
        if (pen.widthF() > 2.0 && pen.color().alpha() < 255) {
            painter.strokePath(shape, pen); // selection and hover glow
        } else {
            painter.fillPath(shape, pen.color());
            if (face->hairline) {
                painter.strokePath(shape, pen); // too thin to be seen when only filled
            }
        }
    }
}

} // namespace opencad2d::ui
