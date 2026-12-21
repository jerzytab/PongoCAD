// CanvasWidget painting: grid, entities, selection, tool previews, snap markers.

#include <opencad2d/core/geometry/Dashes.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/ui/CadIcons.hpp>
#include <opencad2d/ui/CanvasWidget.hpp>
#include <opencad2d/ui/Theme.hpp>

#include <QContextMenuEvent>
#include <QCursor>
#include <QFont>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QTransform>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QResizeEvent>
#include <QStringList>
#include <QWheelEvent>
#include <QLineF>
#include <QList>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace opencad2d::ui {

void CanvasWidget::paintEvent(QPaintEvent* /*event*/) {
    // Every selection change ends in update(), so this one check reports them all.
    if (selection_.revision() != reportedSelectionRevision_) {
        reportedSelectionRevision_ = selection_.revision();
        emit selectionChanged();
    }
    QPainter painter{this};

    if (paperSpaceMode_) {
        drawPaperSpace(painter);
        drawPaperSpaceUcsIcon(painter);
        if ((cursorInside_ || dynamicInputActive_) && !isPanning_) {
            drawCrosshair(painter);
        }
        if (dynamicInputActive_ && !isPanning_) {
            drawDynamicInput(painter);
        }
        return;
    }

    drawSceneLayer(painter);
    drawHoverHighlight(painter);
    drawSelectionGrips(painter);
    drawSelectionWindow(painter);
    drawActiveToolPreview(painter);
    drawPolarTrackingGuide(painter);
    drawObjectTracking(painter);
    drawOsnapMarker(painter);

    drawViewportHeader(painter);
    drawUcsIcon(painter);
    drawViewCube(painter);

    if ((cursorInside_ || dynamicInputActive_) && !isPanning_ && !hoveringViewCube_) {
        drawCrosshair(painter);
    }
    if (dynamicInputActive_ && !isPanning_) {
        drawDynamicInput(painter);
    }
}

void CanvasWidget::drawGrid(QPainter& painter) const {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);

    const double w = static_cast<double>(width());
    const double h = static_cast<double>(height());
    if (w <= 0.0 || h <= 0.0 || viewport_.pixelsPerUnit() <= 0.0) {
        painter.restore();
        return;
    }

    // AutoCAD 2027 adaptive infinite 5x5 grid:
    // Each major grid cell is subdivided into 5x5 minor cells.
    // As you zoom out, 5 minor cells merge into 1 minor cell of the next level (factor of 5^k).
    // As you zoom in, each cell subdivides infinitely into 5x5 smaller cells.
    const double minorStepWorld = viewport_.gridMinorStep();

    const auto c00 = screenToWorld(QPointF{0.0, 0.0});
    const auto c10 = screenToWorld(QPointF{w, 0.0});
    const auto c01 = screenToWorld(QPointF{0.0, h});
    const auto c11 = screenToWorld(QPointF{w, h});

    const double worldLeft = std::min({c00.x, c10.x, c01.x, c11.x});
    const double worldRight = std::max({c00.x, c10.x, c01.x, c11.x});
    const double worldBottom = std::min({c00.y, c10.y, c01.y, c11.y});
    const double worldTop = std::max({c00.y, c10.y, c01.y, c11.y});

    const auto startIdxX = static_cast<std::int64_t>(std::floor(worldLeft / minorStepWorld));
    const auto endIdxX = static_cast<std::int64_t>(std::ceil(worldRight / minorStepWorld));
    const auto startIdxY = static_cast<std::int64_t>(std::floor(worldBottom / minorStepWorld));
    const auto endIdxY = static_cast<std::int64_t>(std::ceil(worldTop / minorStepWorld));

    const int q = viewport_.quarterTurns();
    const bool xLinesVertical = (q % 2 == 0);

    const QPen minorPen{CadPalette::kGridMinor, 1.0};
    const QPen majorPen{CadPalette::kGridMajor, 1.0};

    auto drawConstantXLine = [&](double wx) {
        const QPointF pt = worldToScreen({wx, 0.0});
        if (xLinesVertical) {
            const double sx = std::round(pt.x());
            painter.drawLine(QPointF{sx, 0.0}, QPointF{sx, h});
        } else {
            const double sy = std::round(pt.y());
            painter.drawLine(QPointF{0.0, sy}, QPointF{w, sy});
        }
    };

    auto drawConstantYLine = [&](double wy) {
        const QPointF pt = worldToScreen({0.0, wy});
        if (xLinesVertical) {
            const double sy = std::round(pt.y());
            painter.drawLine(QPointF{0.0, sy}, QPointF{w, sy});
        } else {
            const double sx = std::round(pt.x());
            painter.drawLine(QPointF{sx, 0.0}, QPointF{sx, h});
        }
    };

    // 1. Draw Minor Grid Lines (non-multiples of 5)
    painter.setPen(minorPen);
    for (std::int64_t ix = startIdxX; ix <= endIdxX; ++ix) {
        if (ix % 5 == 0) {
            continue;
        }
        drawConstantXLine(static_cast<double>(ix) * minorStepWorld);
    }
    for (std::int64_t iy = startIdxY; iy <= endIdxY; ++iy) {
        if (iy % 5 == 0) {
            continue;
        }
        drawConstantYLine(static_cast<double>(iy) * minorStepWorld);
    }

    // 2. Draw Major Grid Lines (every 5th line, anchored at World 0,0)
    painter.setPen(majorPen);
    for (std::int64_t ix = startIdxX; ix <= endIdxX; ++ix) {
        if (ix % 5 != 0) {
            continue;
        }
        drawConstantXLine(static_cast<double>(ix) * minorStepWorld);
    }
    for (std::int64_t iy = startIdxY; iy <= endIdxY; ++iy) {
        if (iy % 5 != 0) {
            continue;
        }
        drawConstantYLine(static_cast<double>(iy) * minorStepWorld);
    }

    // 3. Draw World Origin (0,0) Colored Positive X (Red) and Y (Green) Axes (rotated by q * 90 deg)
    const QPointF originScreen = worldToScreen({0.0, 0.0});
    const double ox = std::round(originScreen.x());
    const double oy = std::round(originScreen.y());

    auto drawPositiveAxisRay = [&](int dirMode, const QColor& color) {
        // dirMode: 0 = right, 1 = down, 2 = left, 3 = up
        painter.setPen(QPen{color, 1.0});
        if (dirMode == 0 && oy >= 0.0 && oy <= h && ox < w) {
            painter.drawLine(QPointF{std::max(0.0, ox), oy}, QPointF{w, oy});
        } else if (dirMode == 1 && ox >= 0.0 && ox <= w && oy < h) {
            painter.drawLine(QPointF{ox, std::max(0.0, oy)}, QPointF{ox, h});
        } else if (dirMode == 2 && oy >= 0.0 && oy <= h && ox > 0.0) {
            painter.drawLine(QPointF{0.0, oy}, QPointF{std::min(w, ox), oy});
        } else if (dirMode == 3 && ox >= 0.0 && ox <= w && oy > 0.0) {
            painter.drawLine(QPointF{ox, 0.0}, QPointF{ox, std::min(h, oy)});
        }
    };

    // For q=0: +X is right (0), +Y is up (3)
    // For q=1 (90 CW): +X is down (1), +Y is right (0)
    // For q=2 (180): +X is left (2), +Y is down (1)
    // For q=3 (90 CCW): +X is up (3), +Y is left (2)
    drawPositiveAxisRay(q, QColor{0x6e, 0x2c, 0x2f});
    drawPositiveAxisRay((q + 3) % 4, QColor{0x2b, 0x66, 0x35});

    painter.restore();
}

namespace {

// Chords stay within this distance of the true curve at the current zoom:
// tiny curves get a few of them, huge ones up to the limit.
constexpr double kMaxChordErrorPx = 0.25;

std::vector<core::geometry::Vec2> flattened(const core::geometry::Arc& arc, double pixelsPerUnit, bool full = false) {
    const double sweepRad = full ? 2.0 * std::numbers::pi : arc.sweepAngle().radians();
    const double startRad = arc.startAngle.normalizedTwoPi().radians();
    const double radiusPx = arc.radius * pixelsPerUnit;
    double stepRad = sweepRad;
    if (radiusPx > kMaxChordErrorPx) {
        stepRad = 2.0 * std::acos(1.0 - kMaxChordErrorPx / radiusPx);
    }
    const int steps = std::clamp(static_cast<int>(std::ceil(sweepRad / std::max(stepRad, 1e-6))), 2, 256);

    std::vector<core::geometry::Vec2> points;
    points.reserve(static_cast<std::size_t>(steps) + 1);
    for (int i = 0; i <= steps; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(steps);
        const auto a = core::geometry::Angle::fromRadians(startRad + t * sweepRad);
        points.push_back(arc.center + core::geometry::Vec2::fromPolar(arc.radius, a));
    }
    return points;
}

std::vector<core::geometry::Vec2> flattened(const core::geometry::Ellipse& ellipse, double pixelsPerUnit) {
    const double radiusPx = std::max(ellipse.majorRadius() * pixelsPerUnit, 1.0);
    const double step = 2.0 * std::acos(1.0 - kMaxChordErrorPx / radiusPx);
    const int count = std::clamp(static_cast<int>(std::ceil(ellipse.sweepRadians() / step)), 8, 512);
    return ellipse.flattened(count);
}

std::vector<core::geometry::Vec2> flattened(const core::geometry::Spline& spline, double pixelsPerUnit) {
    return spline.flattened(kMaxChordErrorPx / pixelsPerUnit);
}

/// The stretch of a-b inside the box, as parameters 0..1 (Liang-Barsky).
std::optional<std::pair<double, double>> clipSegment(
    const core::geometry::Vec2& a,
    const core::geometry::Vec2& b,
    const core::geometry::BoundingBox& box
) {
    double t0 = 0.0;
    double t1 = 1.0;
    const auto clip = [&](double origin, double delta, double low, double high) {
        if (delta == 0.0) {
            return origin >= low && origin <= high;
        }
        const double u = (low - origin) / delta;
        const double v = (high - origin) / delta;
        t0 = std::max(t0, std::min(u, v));
        t1 = std::min(t1, std::max(u, v));
        return t0 <= t1;
    };
    if (!clip(a.x, b.x - a.x, box.min.x, box.max.x) || !clip(a.y, b.y - a.y, box.min.y, box.max.y)) {
        return std::nullopt;
    }
    return std::pair{t0, t1};
}

} // namespace

void CanvasWidget::drawArcWorld(QPainter& painter, const core::geometry::Arc& arc) const {
    QPolygonF polyline;
    for (const auto& p : flattened(arc, viewport_.pixelsPerUnit())) {
        polyline.append(worldToScreen(p));
    }
    painter.drawPolyline(polyline);
}

void CanvasWidget::drawEllipseWorld(QPainter& painter, const core::geometry::Ellipse& ellipse) const {
    QPolygonF polyline;
    for (const auto& p : flattened(ellipse, viewport_.pixelsPerUnit())) {
        polyline.append(worldToScreen(p));
    }
    painter.drawPolyline(polyline);
}

void CanvasWidget::drawDashedPath(
    QPainter& painter,
    std::span<const core::geometry::Vec2> points,
    std::span<const double> pattern,
    double scale
) const {
    if (points.size() < 2) {
        return;
    }
    double length = 0.0;
    for (std::size_t i = 1; i < points.size(); ++i) {
        length += (points[i] - points[i - 1]).length();
    }
    const bool closed = points.size() > 2 && core::geometry::areClose(points.front(), points.back(), 1e-9 * length);
    const auto visible = viewport_.visibleWorldBounds().inflated(viewport_.pixelsToWorld(8.0));

    std::vector<double> scaled{pattern.begin(), pattern.end()};
    for (double& element : scaled) {
        element *= scale;
    }

    QList<QLineF> dashes;
    double start = 0.0; // distance from the beginning of the path to the chord
    for (std::size_t i = 1; i < points.size(); ++i) {
        const auto& a = points[i - 1];
        const auto& b = points[i];
        const double chord = (b - a).length();
        const auto shown = chord > 0.0 ? clipSegment(a, b, visible) : std::nullopt;
        if (shown) {
            const auto direction = (b - a) / chord;
            const auto spans = core::geometry::dashSpans(
                length, scaled, closed, start + shown->first * chord, start + shown->second * chord
            );
            for (const auto& span : spans) {
                QPointF p = worldToScreen(a + direction * (span.from - start));
                QPointF q = worldToScreen(a + direction * (span.to - start));
                if (core::geometry::isClose(span.from, span.to, 1e-12 * length)) {
                    // A dot: as long as the line is wide, but at least two
                    // pixels, or antialiasing makes it vanish.
                    const QPointF middle = (p + q) / 2.0;
                    const auto unit = worldToScreen(a + direction * viewport_.pixelsToWorld(0.5)) - worldToScreen(a);
                    p = middle - unit * std::max(painter.pen().widthF(), 2.0);
                    q = middle + unit * std::max(painter.pen().widthF(), 2.0);
                }
                dashes.append(QLineF{p, q});
            }
        }
        start += chord;
    }
    painter.drawLines(dashes);
}

namespace {

constexpr int kGlyphSize = 100;

/// Arial, which the model's width table describes; any substitute is squeezed
/// or stretched to the same width by drawTextWorld().
const QFont& drawingFont() {
    static const QFont font = [] {
        QFont f{QStringLiteral("Arial")};
        f.setPixelSize(kGlyphSize);
        f.setHintingPreference(QFont::PreferNoHinting);
        return f;
    }();
    return font;
}

} // namespace

const QPainterPath& CanvasWidget::glyphPath(const QString& line) const {
    constexpr qsizetype kMaxCachedLines = 4096;
    if (const auto it = glyphPaths_.constFind(line); it != glyphPaths_.constEnd()) {
        return *it;
    }
    if (glyphPaths_.size() >= kMaxCachedLines) {
        glyphPaths_.clear();
    }
    QPainterPath path;
    path.addText(QPointF{0.0, 0.0}, drawingFont(), line);
    return *glyphPaths_.insert(line, path);
}

void CanvasWidget::drawTextWorld(QPainter& painter, const core::geometry::Text& text) const {
    constexpr double kReadablePx = 2.0;
    const bool readable = text.height * viewport_.pixelsPerUnit() >= kReadablePx;
    const auto right = core::geometry::Vec2::fromPolar(1.0, text.rotation);
    const auto up = right.perpCcw();
    const QFontMetricsF metrics{drawingFont()};
    const double scaleY = text.height / metrics.capHeight();
    const QPen pen = painter.pen();

    const auto lines = text.lines();
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const double width = text.lineWidth(lines[i]);
        if (width <= 0.0) {
            continue;
        }
        const auto origin = text.lineOrigin(i);
        const QPointF o = worldToScreen(origin);
        if (!readable) {
            // Too small to read: a line in its place, much cheaper.
            painter.drawLine(o, worldToScreen(origin + right * width));
            continue;
        }
        const QString line = QString::fromUtf8(lines[i].data(), static_cast<qsizetype>(lines[i].size()));
        const double advance = metrics.horizontalAdvance(line);
        const double scaleX = advance > 0.0 ? width / advance : scaleY;
        // Glyph x runs along the baseline, glyph y down from it.
        const QPointF ex = worldToScreen(origin + right * scaleX) - o;
        const QPointF ey = worldToScreen(origin - up * scaleY) - o;
        const QPainterPath shape =
            QTransform{ex.x(), ex.y(), ey.x(), ey.y(), o.x(), o.y()}.map(glyphPath(line));
        // A wide solid pen is a dimension with a lineweight, not a glow.
        if (pen.widthF() > 2.0 && pen.color().alpha() < 255) {
            painter.strokePath(shape, pen); // selection and hover glow
        } else {
            painter.fillPath(shape, pen.color());
        }
    }
}

void CanvasWidget::drawHatchWorld(QPainter& painter, const core::geometry::Hatch& hatch, const QPen& pen) const {
    const auto area = [&] {
        QPainterPath path; // odd-even filling, like Hatch::contains()
        for (const auto& loop : hatch.loops) {
            QPolygonF outline;
            for (std::size_t i = 0; i < loop.vertices.size(); ++i) {
                const auto& v = loop.vertices[i];
                const auto& next = loop.vertices[(i + 1) % loop.vertices.size()];
                outline.append(worldToScreen(v.position));
                if (const auto arc = core::geometry::bulgeToArc(v.position, next.position, v.bulge)) {
                    auto points = flattened(*arc, viewport_.pixelsPerUnit());
                    if (v.bulge < 0.0) {
                        std::ranges::reverse(points);
                    }
                    for (const auto& p : points) {
                        outline.append(worldToScreen(p));
                    }
                }
            }
            path.addPolygon(outline);
            path.closeSubpath();
        }
        return path;
    };
    const bool glow = pen.color().alpha() < 255;
    const auto tint = [&](int alpha) {
        QColor color = pen.color();
        color.setAlpha(alpha);
        return color;
    };
    if (hatch.pattern.isSolid()) {
        if (glow) {
            painter.strokePath(area(), pen);
        } else {
            // Selected: see-through, so the outline and grips stay visible.
            painter.fillPath(area(), pen.style() == Qt::DashLine ? tint(120) : pen.color());
        }
        return;
    }

    // Lines closer than this merge into an even tint anyway.
    constexpr double kMinSpacingPx = 2.0;
    constexpr std::size_t kMostLines = 60'000;
    const auto visible = viewport_.visibleWorldBounds().inflated(viewport_.pixelsToWorld(4.0));
    const auto lines = hatch.lineSpacing() * viewport_.pixelsPerUnit() >= kMinSpacingPx
        ? hatch.patternLines(kMostLines, visible)
        : std::nullopt;
    if (!lines) {
        painter.fillPath(area(), tint(glow ? 40 : 110));
        return;
    }
    QPen linePen = pen;
    linePen.setStyle(Qt::SolidLine);
    linePen.setCapStyle(Qt::FlatCap);
    painter.setPen(linePen);
    QList<QLineF> strokes;
    strokes.reserve(static_cast<qsizetype>(lines->size()));
    const double dot = std::max(pen.widthF(), 2.0) / 2.0;
    for (const auto& line : *lines) {
        const QPointF a = worldToScreen(line.start);
        const QPointF b = worldToScreen(line.end);
        if (core::geometry::areClose(line.start, line.end)) {
            strokes.append(QLineF{a - QPointF{dot, 0.0}, a + QPointF{dot, 0.0}});
        } else {
            strokes.append(QLineF{a, b});
        }
    }
    painter.drawLines(strokes);
}

void CanvasWidget::drawEntityGeometry(
    QPainter& painter,
    const core::model::EntityGeometry& geom,
    const QPen& pen
) const {
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    std::visit(
        [&](const auto& item) {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, core::geometry::LineSegment>) {
                painter.drawLine(worldToScreen(item.start), worldToScreen(item.end));
            } else if constexpr (std::is_same_v<T, core::geometry::Circle>) {
                const QPointF centerScreen = worldToScreen(item.center);
                const double rPx = item.radius * viewport_.pixelsPerUnit();
                painter.drawEllipse(centerScreen, rPx, rPx);
            } else if constexpr (std::is_same_v<T, core::geometry::Arc>) {
                drawArcWorld(painter, item);
            } else if constexpr (std::is_same_v<T, core::geometry::Ellipse>) {
                drawEllipseWorld(painter, item);
            } else if constexpr (std::is_same_v<T, core::geometry::Spline>) {
                QPolygonF line;
                for (const auto& p : flattened(item, viewport_.pixelsPerUnit())) {
                    line.append(worldToScreen(p));
                }
                painter.drawPolyline(line);
            } else if constexpr (std::is_same_v<T, core::geometry::Hatch>) {
                drawHatchWorld(painter, item, pen);
            } else if constexpr (std::is_same_v<T, core::geometry::Dimension>) {
                const auto parts = item.parts();
                for (const auto& line : parts.lines) {
                    painter.drawLine(worldToScreen(line.start), worldToScreen(line.end));
                }
                for (const auto& arc : parts.arcs) {
                    drawArcWorld(painter, arc);
                }
                painter.setBrush(pen.color());
                painter.setPen(Qt::NoPen);
                for (const auto& [tip, left, right] : parts.arrows) {
                    const std::array corners{worldToScreen(tip), worldToScreen(left), worldToScreen(right)};
                    painter.drawPolygon(corners.data(), static_cast<int>(corners.size()));
                }
                painter.setBrush(Qt::NoBrush);
                painter.setPen(pen);
                drawTextWorld(painter, parts.text);
            } else if constexpr (std::is_same_v<T, core::geometry::Text>) {
                drawTextWorld(painter, item);
            } else if constexpr (std::is_same_v<T, core::geometry::Point>) {
                // A fixed size on screen, like PDMODE 3.
                constexpr double kArm = 4.0;
                const QPointF p = worldToScreen(item.position);
                painter.drawLine(p - QPointF{kArm, kArm}, p + QPointF{kArm, kArm});
                painter.drawLine(p - QPointF{kArm, -kArm}, p + QPointF{kArm, -kArm});
            } else if constexpr (std::is_same_v<T, core::geometry::Polyline>) {
                const std::size_t segCount = item.segmentCount();
                for (std::size_t i = 0; i < segCount; ++i) {
                    const auto& v1 = item.vertices[i];
                    const auto& v2 = item.vertices[(i + 1) % item.vertices.size()];
                    if (auto arcOpt = core::geometry::bulgeToArc(v1.position, v2.position, v1.bulge)) {
                        drawArcWorld(painter, *arcOpt);
                    } else {
                        painter.drawLine(
                            worldToScreen(v1.position),
                            worldToScreen(v2.position)
                        );
                    }
                }
            }
        },
        geom
    );
}

QPen CanvasWidget::entityPen(const core::model::Entity& entity) const {
    const auto rgb = document_->resolveEntityColor(entity);
    // Cosmetic 1 px: QPainter's fast stroker; wider pens take the slow path.
    QPen pen{QColor{rgb.r, rgb.g, rgb.b}, 1.0};
    pen.setCosmetic(true);
    const bool hasWeight = !std::holds_alternative<core::geometry::Text>(entity.geometry)
        && !std::holds_alternative<core::geometry::Point>(entity.geometry);
    if (lineweightsShown_ && hasWeight) {
        // As in AutoCAD's model space: a width in pixels, whatever the zoom.
        // The default 0.25 mm and thinner stay at one pixel.
        constexpr double kPixelsPerHundredth = 0.04;
        const double width = document_->resolveEntityLineweight(entity) * kPixelsPerHundredth;
        if (width > 1.0) {
            pen.setWidthF(width);
            pen.setCapStyle(Qt::RoundCap);
            pen.setJoinStyle(Qt::RoundJoin);
        }
    }
    return pen;
}

void CanvasWidget::drawEntity(QPainter& painter, const core::model::Entity& entity, const QPen& pen) const {
    namespace geo = core::geometry;
    const auto& linetype = document_->resolveEntityLinetype(entity);
    const double scale = entity.linetypeScale * document_->lineSettings().linetypeScale;
    const double ppu = viewport_.pixelsPerUnit();
    // Denser than this, dashes only blur into a line that is slow to draw.
    constexpr double kMinPatternPx = 4.0;
    if (linetype.pattern.empty() || geo::patternLength(linetype.pattern) * scale * ppu < kMinPatternPx) {
        drawEntityGeometry(painter, entity.geometry, pen);
        return;
    }

    QPen dashPen = pen;
    dashPen.setCapStyle(Qt::FlatCap); // round caps would eat the gaps
    painter.setPen(dashPen);
    painter.setBrush(Qt::NoBrush);
    const auto dash = [&](std::span<const geo::Vec2> points) {
        drawDashedPath(painter, points, linetype.pattern, scale);
    };
    std::visit(
        [&](const auto& item) {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geo::LineSegment>) {
                dash(std::array{item.start, item.end});
            } else if constexpr (std::is_same_v<T, geo::Circle>) {
                dash(flattened(geo::Arc{item.center, item.radius, {}, {}}, ppu, true));
            } else if constexpr (std::is_same_v<T, geo::Arc> || std::is_same_v<T, geo::Ellipse>
                                 || std::is_same_v<T, geo::Spline>) {
                dash(flattened(item, ppu));
            } else if constexpr (std::is_same_v<T, geo::Polyline>) {
                // The pattern starts again at every vertex (PLINEGEN 0), so
                // corners are always drawn.
                for (std::size_t i = 0; i < item.segmentCount(); ++i) {
                    const auto& v1 = item.vertices[i];
                    const auto& v2 = item.vertices[(i + 1) % item.vertices.size()];
                    if (const auto arc = geo::bulgeToArc(v1.position, v2.position, v1.bulge)) {
                        dash(flattened(*arc, ppu));
                    } else {
                        dash(std::array{v1.position, v2.position});
                    }
                }
            } else {
                drawEntityGeometry(painter, entity.geometry, pen); // point, text, dimension, hatch
            }
        },
        entity.geometry
    );
}

bool CanvasWidget::isEntityLayerShown(const core::model::Entity& entity) const noexcept {
    const auto* layer = document_->findLayer(entity.layerId);
    return layer == nullptr || (layer->visible && !layer->frozen);
}

void CanvasWidget::drawEntities(QPainter& painter) const {
    if (!document_) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    // AutoCAD 2027 selection glow + dashed blue highlight
    const QPen glowPen{QColor{0x35, 0x74, 0xf0, 95}, 3.6};
    QPen selPen{QColor{0x54, 0x8a, 0xf7}, 1.5, Qt::DashLine};
    selPen.setDashPattern({5.0, 3.0});

    // Only what the screen shows, widened by the selection glow width.
    const auto visible = viewport_.visibleWorldBounds().inflated(viewport_.pixelsToWorld(4.0));
    auto shown = document_->queryEntities(visible);
    // Hatches lie under everything else, or a solid one would cover its outline.
    std::ranges::stable_partition(shown, [](const auto* entity) {
        return std::holds_alternative<core::geometry::Hatch>(entity->geometry);
    });
    for (const auto* entity : shown) {
        if (!isEntityLayerShown(*entity)) {
            continue;
        }
        if (selection_.contains(entity->id)) {
            drawEntityGeometry(painter, entity->geometry, glowPen);
            // A dashed object keeps its own pattern, only in the selection colour.
            const bool dashed = !document_->resolveEntityLinetype(*entity).pattern.empty();
            drawEntity(painter, *entity, dashed ? QPen{selPen.color(), selPen.widthF()} : selPen);
        } else {
            drawEntity(painter, *entity, entityPen(*entity));
        }
    }

    painter.restore();
}

void CanvasWidget::drawHoverHighlight(QPainter& painter) const {
    if (!document_ || !hoveredEntityId_ || selection_.contains(*hoveredEntityId_)) {
        return;
    }
    const auto* entity = document_->findEntity(*hoveredEntityId_);
    if (!entity || !isEntityLayerShown(*entity)) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QPen hoverGlow{QColor{0x54, 0x8a, 0xf7, 80}, 3.2};
    drawEntityGeometry(painter, entity->geometry, hoverGlow);
    drawEntity(painter, *entity, entityPen(*entity));
    painter.restore();
}

void CanvasWidget::drawSceneLayer(QPainter& painter) {
    const qreal dpr = devicePixelRatioF();
    const SceneCacheKey key{
        reinterpret_cast<std::uintptr_t>(document_),
        document_ ? document_->revision() : 0,
        selection_.revision(),
        viewport_.revision(),
        size(),
        qRound(dpr * 100.0),
        gridVisible_,
        gripsShown(),
        lineweightsShown_
    };
    if (!sceneCacheKey_ || *sceneCacheKey_ != key) {
        const QSize pixelSize = (QSizeF{size()} * dpr).toSize();
        if (sceneCache_.size() != pixelSize) {
            sceneCache_ = QPixmap{pixelSize};
        }
        sceneCache_.setDevicePixelRatio(dpr);
        QPainter cachePainter{&sceneCache_};
        cachePainter.fillRect(rect(), CadPalette::kCanvasBg);
        if (gridVisible_) {
            drawGrid(cachePainter);
        }
        drawEntities(cachePainter);
        drawGrips(cachePainter);
        sceneCacheKey_ = key;
    }
    painter.drawPixmap(0, 0, sceneCache_);
}

bool CanvasWidget::gripsShown() const noexcept {
    return document_ != nullptr && !selection_.empty() && !(tool_ && !awaitingToolSelection_);
}

void CanvasWidget::drawGripSquare(QPainter& painter, const core::geometry::Vec2& world, bool hot) const {
    constexpr double kGripHalfSize = 3.5;
    const QPointF gs = worldToScreen(world);
    const QRectF gripRect{
        std::round(gs.x()) - kGripHalfSize,
        std::round(gs.y()) - kGripHalfSize,
        kGripHalfSize * 2.0,
        kGripHalfSize * 2.0
    };
    if (hot) {
        painter.setPen(QPen{QColor{0xff, 0xff, 0xff}, 1.0});
        painter.setBrush(QColor{0xff, 0x45, 0x38});
    } else {
        painter.setPen(QPen{QColor{0xdf, 0xe1, 0xe5}, 1.0});
        painter.setBrush(QColor{0x35, 0x74, 0xf0});
    }
    painter.drawRect(gripRect);
}

void CanvasWidget::drawGrips(QPainter& painter) const {
    if (!gripsShown()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    const auto visible = viewport_.visibleWorldBounds().inflated(viewport_.pixelsToWorld(5.0));
    for (const auto id : selection_.ids()) {
        const auto* entity = document_->findEntity(id);
        if (!entity || !core::model::searchBounds(entity->geometry).intersects(visible)) {
            continue;
        }
        for (const auto& grip : entity->gripPoints()) {
            drawGripSquare(painter, grip, false);
        }
    }
    painter.restore();
}

void CanvasWidget::drawSelectionGrips(QPainter& painter) const {
    if (!gripsShown()) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);

    // If currently dragging a grip, draw live preview of the modified entity
    if (activeGrip_.has_value()) {
        if (const auto* entity = document_->findEntity(activeGrip_->entityId)) {
            painter.setRenderHint(QPainter::Antialiasing, true);
            const auto targetWorld = effectiveTargetWorldPoint();
            const auto previewGeom = core::model::applyGripMove(
                entity->geometry, activeGrip_->gripIndex, targetWorld
            );
            const QPen previewPen{QColor{0xff, 0xb4, 0x54}, 1.5};
            drawEntityGeometry(painter, previewGeom, previewPen);

            QPen dashPen{QColor{0xf0, 0x9a, 0x3e, 210}, 1.0, Qt::DashLine};
            dashPen.setDashPattern({5.0, 4.0});
            painter.setPen(dashPen);
            const QPointF s1 = worldToScreen(activeGrip_->worldPos);
            const QPointF s2 = worldToScreen(targetWorld);
            painter.drawLine(s1, s2);

            const double dist = activeGrip_->worldPos.distanceTo(targetWorld);
            drawDimensionBadge(
                painter,
                (s1 + s2) * 0.5 + QPointF{10.0, -24.0},
                QStringLiteral("%1").arg(dist, 0, 'f', 4),
                true
            );
            painter.setRenderHint(QPainter::Antialiasing, false);
        }
    }

    // The plain grips come from the scene cache; only the hot ones are
    // drawn per frame.
    if (hoveredGrip_) {
        drawGripSquare(painter, hoveredGrip_->worldPos, true);
    }
    if (activeGrip_) {
        drawGripSquare(painter, activeGrip_->worldPos, true);
    }

    painter.restore();
}

void CanvasWidget::drawSelectionWindow(QPainter& painter) const {
    if (!selectionBoxActive_) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);

    const QPointF p1 = selectionBoxStartScreen_;
    const QPointF p2 = currentMousePos_;
    const QRectF boxRect = QRectF{p1, p2}.normalized();
    const bool isWindowMode = (p2.x() >= p1.x());

    if (isWindowMode) {
        // AutoCAD Blue Window selection (left-to-right: solid border, translucent blue fill)
        painter.setPen(QPen{QColor{0x35, 0x74, 0xf0}, 1.0, Qt::SolidLine});
        painter.setBrush(QColor{0x35, 0x74, 0xf0, 58});
    } else {
        // AutoCAD Green Crossing selection (right-to-left: dashed border, translucent green fill)
        QPen dashPen{QColor{0x4c, 0xd9, 0x64}, 1.0, Qt::DashLine};
        dashPen.setDashPattern({4.0, 3.0});
        painter.setPen(dashPen);
        painter.setBrush(QColor{0x22, 0xaf, 0x4b, 58});
    }

    painter.drawRect(boxRect);
    painter.restore();
}

void CanvasWidget::drawDimensionBadge(
    QPainter& painter,
    const QPointF& screenPos,
    const QString& text,
    bool highlightBlue
) const {
    painter.save();
    QFont font{QStringLiteral("Consolas")};
    font.setPixelSize(11);
    font.setBold(true);
    painter.setFont(font);

    const QFontMetricsF fm{font};
    const double textW = fm.horizontalAdvance(text) + 12.0;
    const double boxH = 20.0;
    // Kept inside the canvas: near the right or bottom edge it flips to the
    // other side of the cursor.
    double left = screenPos.x();
    double top = screenPos.y();
    if (left + textW > width() - 4.0) {
        left = std::max(4.0, screenPos.x() - textW - 32.0);
    }
    if (top + boxH > height() - 4.0) {
        top = std::max(4.0, screenPos.y() - boxH - 36.0);
    }
    const QRectF boxRect{left, top, textW, boxH};

    painter.setPen(QPen{highlightBlue ? QColor{0x35, 0x74, 0xf0} : QColor{0x6f, 0x73, 0x7a}, 1.2});
    painter.setBrush(highlightBlue ? QColor{0x2e, 0x43, 0x6e, 230} : QColor{0x2b, 0x2d, 0x30, 230});
    painter.drawRoundedRect(boxRect, 2.0, 2.0);

    painter.setPen(QColor{0xff, 0xff, 0xff});
    painter.drawText(boxRect, Qt::AlignCenter, text);
    painter.restore();
}

void CanvasWidget::drawActiveToolPreview(QPainter& painter) const {
    if (!tool_ || awaitingToolSelection_ || !document_) {
        return;
    }
    const auto preview = tool_->preview(*document_, selection_.ids(), effectiveTargetWorldPoint());
    if (preview.shapes.empty() && preview.labels.empty()) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QPen rubberPen{QColor{0xe6, 0xeb, 0xf2}, 1.35};
    const QPen ghostPen{QColor{0x54, 0x8a, 0xf7, 215}, 1.4};
    QPen guidePen{QColor{0xf0, 0x9a, 0x3e, 210}, 1.0, Qt::DashLine};
    guidePen.setDashPattern({5.0, 4.0});

    for (const auto& shape : preview.shapes) {
        const QPen* pen = &rubberPen;
        if (shape.style == tools::PreviewStyle::Ghost) {
            pen = &ghostPen;
        } else if (shape.style == tools::PreviewStyle::Guide) {
            pen = &guidePen;
        }
        drawEntityGeometry(painter, shape.geometry, *pen);
    }
    for (const auto& label : preview.labels) {
        drawDimensionBadge(
            painter,
            worldToScreen(label.anchor) + QPointF{label.offsetX, label.offsetY},
            QString::fromStdString(label.text),
            label.highlight
        );
    }

    painter.restore();
}

void CanvasWidget::drawPolarTrackingGuide(QPainter& painter) const {
    if (!polarGuideActive_ || !isPointAcquisitionActive()) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QPointF baseScreen = worldToScreen(polarGuideBaseWorld_);
    const auto farWorld = polarGuideBaseWorld_ + core::geometry::Vec2::fromPolar(
        50000.0 / std::max(viewport_.pixelsPerUnit(), 1e-6),
        core::geometry::Angle::fromDegrees(polarGuideAngleDeg_)
    );
    const QPointF farScreen = worldToScreen(farWorld);

    QPen polarPen{QColor{0x44, 0xd8, 0x5c, 210}, 1.15, Qt::DashLine};
    polarPen.setDashPattern({6.0, 4.0});
    painter.setPen(polarPen);
    painter.drawLine(baseScreen, farScreen);

    const auto targetWorld = effectiveTargetWorldPoint();
    const double dist = polarGuideBaseWorld_.distanceTo(targetWorld);
    drawDimensionBadge(
        painter,
        currentMousePos_ + QPointF{16.0, 18.0},
        QStringLiteral("Biegunowe: %1 < %2°")
            .arg(dist, 0, 'f', 4)
            .arg(polarGuideAngleDeg_, 0, 'f', 0),
        false
    );

    painter.restore();
}

void CanvasWidget::drawOsnapMarker(QPainter& painter) const {
    if (!isPointAcquisitionActive() ||
        !currentSnap_.isValid() ||
        currentSnap_.type == core::snap::SnapType::Grid) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QPointF sp = worldToScreen(currentSnap_.point);
    const double x = sp.x();
    const double y = sp.y();
    constexpr double r = 5.5;

    const QColor markerGreen{0x38, 0xe5, 0x4d};
    painter.setPen(QPen{markerGreen, 1.9});
    painter.setBrush(Qt::NoBrush);

    switch (currentSnap_.type) {
        case core::snap::SnapType::None:
        case core::snap::SnapType::Grid:
            break;

        case core::snap::SnapType::Endpoint: {
            painter.drawRect(QRectF{x - r, y - r, r * 2.0, r * 2.0});
            break;
        }

        case core::snap::SnapType::Midpoint: {
            QPolygonF tri;
            tri << QPointF{x, y - r - 1.0}
                << QPointF{x - r - 0.5, y + r}
                << QPointF{x + r + 0.5, y + r};
            painter.drawPolygon(tri);
            break;
        }

        case core::snap::SnapType::Center: {
            painter.drawEllipse(QPointF{x, y}, r, r);
            break;
        }

        case core::snap::SnapType::GeomCenter: {
            painter.drawEllipse(QPointF{x, y}, r, r);
            painter.drawLine(QPointF{x - 3.0, y}, QPointF{x + 3.0, y});
            painter.drawLine(QPointF{x, y - 3.0}, QPointF{x, y + 3.0});
            break;
        }

        case core::snap::SnapType::Node: {
            painter.drawEllipse(QPointF{x, y}, r, r);
            painter.drawLine(QPointF{x - r, y - r}, QPointF{x + r, y + r});
            painter.drawLine(QPointF{x - r, y + r}, QPointF{x + r, y - r});
            break;
        }

        case core::snap::SnapType::Insertion: {
            painter.drawRect(QRectF{x - r, y - r, r * 1.3, r * 1.3});
            painter.drawRect(QRectF{x - 0.3 * r, y - 0.3 * r, r * 1.3, r * 1.3});
            break;
        }

        case core::snap::SnapType::Quadrant: {
            QPolygonF diamond;
            diamond << QPointF{x, y - r - 1.0}
                    << QPointF{x + r + 1.0, y}
                    << QPointF{x, y + r + 1.0}
                    << QPointF{x - r - 1.0, y};
            painter.drawPolygon(diamond);
            break;
        }

        case core::snap::SnapType::Intersection: {
            painter.drawLine(QPointF{x - r, y - r}, QPointF{x + r, y + r});
            painter.drawLine(QPointF{x - r, y + r}, QPointF{x + r, y - r});
            break;
        }

        case core::snap::SnapType::Perpendicular: {
            painter.drawLine(QPointF{x - r, y - r}, QPointF{x - r, y + r});
            painter.drawLine(QPointF{x - r, y + r}, QPointF{x + r, y + r});
            painter.drawLine(QPointF{x - r, y}, QPointF{x, y});
            painter.drawLine(QPointF{x, y}, QPointF{x, y + r});
            break;
        }

        case core::snap::SnapType::Tangent: {
            painter.drawEllipse(QPointF{x, y + 1.0}, r - 1.0, r - 1.0);
            painter.drawLine(QPointF{x - r - 1.0, y - r}, QPointF{x + r + 1.0, y - r});
            break;
        }

        case core::snap::SnapType::Nearest: {
            QPolygonF hourglass;
            hourglass << QPointF{x - r, y - r}
                      << QPointF{x + r, y - r}
                      << QPointF{x - r, y + r}
                      << QPointF{x + r, y + r};
            painter.drawPolygon(hourglass);
            break;
        }
    }

    // Draw AutoCAD OSNAP tooltip badge next to the green marker
    const QString label = QString::fromUtf8(core::snap::snapTypePolishName(currentSnap_.type));
    if (!label.isEmpty()) {
        QFont font{QStringLiteral("Segoe UI")};
        font.setPixelSize(11);
        painter.setFont(font);
        const QFontMetricsF fm{font};
        const double badgeW = fm.horizontalAdvance(label) + 12.0;
        const double badgeH = 19.0;
        const QRectF badgeRect{x + 11.0, y + 10.0, badgeW, badgeH};

        painter.setPen(QPen{markerGreen, 1.0});
        painter.setBrush(QColor{0x2b, 0x2d, 0x30, 235});
        painter.drawRect(badgeRect);

        painter.setPen(QColor{0xee, 0xf2, 0xf7});
        painter.drawText(badgeRect, Qt::AlignCenter, label);
    }

    painter.restore();
}

} // namespace opencad2d::ui

namespace opencad2d::ui {

void CanvasWidget::drawObjectTracking(QPainter& painter) const {
    if (!isPointAcquisitionActive() || trackingPoints_.empty()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    // Acquired points: small green crosses, as in AutoCAD.
    const QColor green{0x44, 0xd8, 0x5c, 230};
    painter.setPen(QPen{green, 1.4});
    for (const auto& tracked : trackingPoints_.points()) {
        const QPointF p = worldToScreen(tracked.point);
        painter.drawLine(p + QPointF{-4.0, 0.0}, p + QPointF{4.0, 0.0});
        painter.drawLine(p + QPointF{0.0, -4.0}, p + QPointF{0.0, 4.0});
    }

    if (trackingHit_) {
        QPen rayPen{green, 1.15, Qt::DotLine};
        painter.setPen(rayPen);
        const double overshoot = viewport_.pixelsToWorld(40.0);
        for (const auto& ray : trackingHit_->rays) {
            const double reach = (trackingHit_->point - ray.origin).dot(ray.direction) + overshoot;
            painter.drawLine(worldToScreen(ray.origin), worldToScreen(ray.origin + ray.direction * reach));
        }
        const QPointF hit = worldToScreen(trackingHit_->point);
        painter.setPen(QPen{green, 1.6});
        painter.drawLine(hit + QPointF{-5.0, -5.0}, hit + QPointF{5.0, 5.0});
        painter.drawLine(hit + QPointF{-5.0, 5.0}, hit + QPointF{5.0, -5.0});

        QString label;
        switch (trackingHit_->kind) {
            case core::snap::TrackingKind::Crossing:
                label = QStringLiteral("Przecięcie śledzenia");
                break;
            case core::snap::TrackingKind::Extension:
                label = QStringLiteral("Przedłużenie: %1 < %2°")
                            .arg(trackingHit_->distance, 0, 'f', 4)
                            .arg(trackingHit_->angleDegrees, 0, 'f', 0);
                break;
            case core::snap::TrackingKind::Alignment:
                label = QStringLiteral("Śledzenie: %1 < %2°")
                            .arg(trackingHit_->distance, 0, 'f', 4)
                            .arg(trackingHit_->angleDegrees, 0, 'f', 0);
                break;
        }
        drawDimensionBadge(painter, currentMousePos_ + QPointF{16.0, 18.0}, label, false);
    }
    painter.restore();
}

} // namespace opencad2d::ui
