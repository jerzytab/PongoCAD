#include <pongocad/ui/EntityPainter.hpp>

#include <pongocad/ui/CanvasColors.hpp>
#include <pongocad/ui/ImageStore.hpp>
#include <pongocad/ui/MapObjectStore.hpp>
#include <pongocad/ui/MapServiceStore.hpp>
#include <pongocad/ui/MapStore.hpp>

#include "GradientBrush.hpp"
#include "PictureLook.hpp"
#include "Translated.hpp"

#include <pongocad/core/geometry/Dashes.hpp>
#include <pongocad/core/geometry/Flatten.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/geometry/WidePolyline.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/ui/Theme.hpp>

#include <QLineF>
#include <QList>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QTransform>

#include <algorithm>
#include <array>
#include <ranges>
#include <cmath>
#include <numbers>
#include <numeric>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace pongocad::ui {

EntityPainter::EntityPainter(
    const core::model::Document& document, const Viewport& view, GlyphPainter& glyphs, const DrawStyle& style
)
    : document_{document}, view_{view}, glyphs_{glyphs}, style_{style}, visible_{view.visibleWorldBounds()}, whole_{visible_} {}

QPointF EntityPainter::worldToScreen(const core::geometry::Vec2& world) const noexcept {
    return view_.worldToScreen(world);
}

namespace {

/// Chords stay within this distance of the true curve at the current zoom.
constexpr double kMaxChordErrorPx = 0.25;

} // namespace

void EntityPainter::drawArc(QPainter& painter, const core::geometry::Arc& arc) const {
    QPolygonF polyline;
    for (const auto& p : flattened(arc, chordError())) {
        polyline.append(worldToScreen(p));
    }
    painter.drawPolyline(polyline);
}

void EntityPainter::drawEllipse(QPainter& painter, const core::geometry::Ellipse& ellipse) const {
    QPolygonF polyline;
    for (const auto& p : flattened(ellipse, chordError())) {
        polyline.append(worldToScreen(p));
    }
    painter.drawPolyline(polyline);
}

double EntityPainter::pointArm() const noexcept {
    const double size = document_.pointStyle().size;
    return size > 0.0 ? 0.5 * size * view_.pixelsPerUnit()
         : size < 0.0 ? -size / 200.0 * view_.screenSize().height()
                      : style_.pointArm;
}

void EntityPainter::drawPoint(QPainter& painter, const core::geometry::Point& point) const {
    drawPointMark(painter, worldToScreen(point.position), pointArm(), document_.pointStyle());
}

void drawPointMark(QPainter& painter, const QPointF& at, double arm, const core::model::PointStyle& style) {
    using Style = core::model::PointStyle;
    const auto line = [&](double x1, double y1, double x2, double y2) {
        painter.drawLine(at + QPointF{x1, y1} * arm, at + QPointF{x2, y2} * arm);
    };
    // Out of a frame, as in AutoCAD.
    const double reach = style.inCircle() || style.inSquare() ? 1.5 : 1.0;
    switch (style.mark()) {
        case Style::kDot: {
            // A point alone is hardly seen, and antialiasing makes a thin one vanish.
            const auto pen = painter.pen();
            auto dot = pen;
            dot.setCapStyle(Qt::RoundCap);
            dot.setWidthF(std::max(2.0, pen.widthF()));
            painter.setPen(dot);
            painter.drawPoint(at);
            painter.setPen(pen);
            break;
        }
        case Style::kPlus:
            line(-reach, 0.0, reach, 0.0);
            line(0.0, -reach, 0.0, reach);
            break;
        case Style::kCross:
            line(-reach, -reach, reach, reach);
            line(-reach, reach, reach, -reach);
            break;
        case Style::kTick: line(0.0, 0.0, 0.0, -1.0); break;
        default: break;
    }
    if (style.inCircle()) {
        painter.drawEllipse(at, arm, arm);
    }
    if (style.inSquare()) {
        painter.drawRect(QRectF{at - QPointF{arm, arm}, at + QPointF{arm, arm}});
    }
}

double EntityPainter::chordError() const noexcept {
    return kMaxChordErrorPx / view_.pixelsPerUnit();
}

double EntityPainter::speck(const QPainter& painter) const {
    const auto* device = painter.device();
    return style_.printing || device == nullptr ? 0.0 : view_.pixelsToWorld(1.0 / device->devicePixelRatioF());
}

void EntityPainter::drawPatternPath(
    QPainter& painter,
    std::span<const core::geometry::Vec2> points,
    const core::geometry::LinePattern& pattern,
    double scale
) const {
    if (points.size() < 2) {
        return;
    }
    const double length = core::geometry::pathLength(points);
    const bool closed = core::geometry::isClosedPath(points);
    const auto visible = visible_.inflated(view_.pixelsToWorld(8.0));

    QList<QLineF> dashes;
    double start = 0.0; // distance from the beginning of the path to the chord
    for (std::size_t i = 1; i < points.size(); ++i) {
        const auto& a = points[i - 1];
        const auto& b = points[i];
        const double chord = (b - a).length();
        const auto shown = chord > 0.0 ? core::geometry::clippedSegment(a, b, visible) : std::nullopt;
        if (shown) {
            const auto direction = (b - a) / chord;
            const auto spans = core::geometry::dashSpans(
                length, pattern, scale, closed, start + shown->first * chord, start + shown->second * chord
            );
            for (const auto& span : spans) {
                QPointF p = worldToScreen(a + direction * (span.from - start));
                QPointF q = worldToScreen(a + direction * (span.to - start));
                if (core::geometry::isClose(span.from, span.to, 1e-12 * length)) {
                    // A dot: as long as the line is wide, but at least two
                    // pixels, or antialiasing makes it vanish.
                    const QPointF middle = (p + q) / 2.0;
                    const auto unit = worldToScreen(a + direction * view_.pixelsToWorld(0.5)) - worldToScreen(a);
                    p = middle - unit * std::max(painter.pen().widthF(), 2.0);
                    q = middle + unit * std::max(painter.pen().widthF(), 2.0);
                }
                dashes.append(QLineF{p, q});
            }
        }
        start += chord;
    }
    painter.drawLines(dashes);
    drawMarks(painter, points, pattern, scale);
}

void EntityPainter::drawMarks(
    QPainter& painter, std::span<const core::geometry::Vec2> points, const core::geometry::LinePattern& pattern, double scale
) const {
    const auto visible = visible_.inflated(view_.pixelsToWorld(8.0));
    const QPen pen = painter.pen();
    for (const auto& placed : core::geometry::marksAlong(points, pattern, scale, visible)) {
        if (const auto text = placed.text()) {
            drawText(painter, *text);
            continue;
        }
        if (placed.mark->filled) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(pen.color());
        }
        for (const auto& stroke : placed.strokes()) {
            QPolygonF line;
            for (const auto& p : stroke) {
                line.append(worldToScreen(p));
            }
            placed.mark->filled ? painter.drawPolygon(line) : painter.drawPolyline(line);
        }
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
    }
}

void EntityPainter::drawText(QPainter& painter, const core::geometry::Text& text) const {
    drawFieldGround(painter, text);
    glyphs_.draw(painter, text, view_.pixelsPerUnit(), [this](const auto& p) { return worldToScreen(p); });
}

void EntityPainter::drawFieldGround(QPainter& painter, const core::geometry::Text& text) const {
    const auto isField = [](const auto& run) { return run.format.field.has_value(); };
    if (style_.printing || std::ranges::none_of(text.runs, isField)) {
        return;
    }
    const auto right = core::geometry::Vec2::fromPolar(1.0, text.rotation);
    for (const auto& line : text.layout()) {
        for (const auto& piece : line.pieces) {
            if (!piece.format.field || piece.rule) {
                continue;
            }
            const auto bottom = piece.origin - right.perpCcw() * (0.3 * piece.height);
            const auto up = right.perpCcw() * (1.6 * piece.height);
            const auto along = right * piece.width;
            QPolygonF ground;
            for (const auto& p : {bottom, bottom + along, bottom + along + up, bottom + up}) {
                ground.append(worldToScreen(p));
            }
            QPainterPath path;
            path.addPolygon(ground);
            painter.fillPath(path, kFieldGround);
        }
    }
}

void EntityPainter::drawHatch(QPainter& painter, const core::geometry::Hatch& hatch, const QPen& pen) const {
    const auto area = [&] {
        QPainterPath path; // odd-even filling, like Hatch::contains()
        for (const auto& loop : hatch.loops) {
            QPolygonF outline;
            for (const auto& p : flattened(loop, chordError())) {
                outline.append(worldToScreen(p));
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
    if (hatch.cover) {
        // Drawn again when selected or pointed at: what lies on it has to stay visible.
        if (!glow && pen.style() != Qt::DashLine) {
            painter.fillPath(area(), style_.background);
        }
        if (style_.viewFrames) {
            painter.strokePath(area(), pen);
        }
        return;
    }
    if (const auto fill = hatch.gradientFill(); fill && !glow) {
        // Selected: see-through, as below.
        const int alpha = pen.style() == Qt::DashLine ? 120 : 255;
        const auto place = [this](const core::geometry::Vec2& p) { return worldToScreen(p); };
        painter.fillPath(area(), gradientBrush(*fill, place, alpha, style_.monochrome));
        return;
    }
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
    const auto visible = visible_.inflated(view_.pixelsToWorld(4.0));
    const auto lines = hatch.visibleSpacing() * view_.pixelsPerUnit() >= kMinSpacingPx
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

template <typename Draw>
void EntityPainter::drawParts(QPainter& painter, const core::model::Entity& insert, Draw draw) const {
    const auto parts = core::model::clippedPartsNear(insert, visible_.inflated(view_.pixelsToWorld(8.0)), speck(painter), coarse_);
    std::vector<std::size_t> order(parts.entities.size());
    std::ranges::iota(order, std::size_t{0});
    std::ranges::stable_partition(order, [&](std::size_t i) { // hatches first so that they cover nothing
        return core::model::isGroundHatch(parts.entities[i].geometry) && !parts.entities[i].ordered;
    });
    std::ranges::stable_partition(order, [&](std::size_t i) { // and pictures before them
        return std::holds_alternative<core::model::RasterImage>(parts.entities[i].geometry) && !parts.entities[i].ordered;
    });
    std::size_t current = 0;
    const auto clipTo = [&](std::size_t clip) {
        if (current != 0) {
            painter.restore();
        }
        current = clip;
        if (clip != 0) {
            painter.save();
        }
        for (; clip != 0; clip = parts.clips[clip - 1].outer) {
            painter.setClipPath(pathOf(parts.clips[clip - 1].outline), Qt::IntersectClip);
        }
    };
    for (const auto i : order) {
        if (isLayerShown(parts.entities[i])) {
            if (parts.clipOf[i] != current) {
                clipTo(parts.clipOf[i]);
            }
            draw(parts.entities[i]);
        }
    }
    clipTo(0);
}

void EntityPainter::drawShape(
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
            } else if constexpr (std::is_same_v<T, core::geometry::ConstructionLine>) {
                if (const auto part = item.within(visible_.inflated(view_.pixelsToWorld(8.0)))) {
                    painter.drawLine(worldToScreen(part->start), worldToScreen(part->end));
                }
            } else if constexpr (std::is_same_v<T, core::geometry::Circle>) {
                const QPointF centerScreen = worldToScreen(item.center);
                const double rPx = item.radius * view_.pixelsPerUnit();
                painter.drawEllipse(centerScreen, rPx, rPx);
            } else if constexpr (std::is_same_v<T, core::geometry::Arc>) {
                drawArc(painter, item);
            } else if constexpr (std::is_same_v<T, core::geometry::Ellipse>) {
                drawEllipse(painter, item);
            } else if constexpr (std::is_same_v<T, core::geometry::Spline>) {
                QPolygonF line;
                for (const auto& p : flattened(item, chordError())) {
                    line.append(worldToScreen(p));
                }
                painter.drawPolyline(line);
            } else if constexpr (std::is_same_v<T, core::geometry::Region>) {
                for (const auto& loop : item.loops) {
                    drawShape(painter, loop, pen);
                }
            } else if constexpr (std::is_same_v<T, core::geometry::Hatch>) {
                drawHatch(painter, item, pen);
            } else if constexpr (std::is_same_v<T, core::geometry::Dimension> || std::is_same_v<T, core::geometry::Leader>) {
                const auto parts = item.parts();
                for (const auto& line : parts.lines) {
                    painter.drawLine(worldToScreen(line.start), worldToScreen(line.end));
                }
                for (const auto& arc : parts.arcs) {
                    drawArc(painter, arc);
                }
                painter.setBrush(pen.color());
                painter.setPen(Qt::NoPen);
                for (const auto& [tip, left, right] : parts.arrows) {
                    const std::array corners{worldToScreen(tip), worldToScreen(left), worldToScreen(right)};
                    painter.drawPolygon(corners.data(), static_cast<int>(corners.size()));
                }
                painter.setBrush(Qt::NoBrush);
                painter.setPen(pen);
                drawText(painter, parts.text);
            } else if constexpr (std::is_same_v<T, core::model::Multiline>) {
                for (const auto pieces = item.pieces(); const auto& piece : pieces.lines) {
                    std::visit([&](const auto& shape) { drawShape(painter, shape, pen); }, piece.shape);
                }
            } else if constexpr (std::is_same_v<T, core::geometry::Table>) {
                const auto parts = item.parts();
                for (const auto& line : parts.lines) {
                    painter.drawLine(worldToScreen(line.start), worldToScreen(line.end));
                }
                for (const auto& text : parts.texts) {
                    drawText(painter, text);
                }
            } else if constexpr (std::is_same_v<T, core::geometry::Text>) {
                drawText(painter, item);
            } else if constexpr (std::is_same_v<T, core::geometry::Point>) {
                drawPoint(painter, item);
            } else if constexpr (std::is_same_v<T, core::model::SheetView>) {
                drawShape(painter, item.outline(), pen);
            } else if constexpr (std::is_same_v<T, core::model::RasterImage>) {
                drawShape(painter, item.frame(), pen);
            } else if constexpr (std::is_same_v<T, core::model::Insert>) {
                core::model::Entity whole;
                whole.geometry = item;
                drawParts(painter, whole, [&](const auto& part) { drawShape(painter, part.geometry, pen); });
            } else if constexpr (std::is_same_v<T, core::geometry::Polyline>) {
                if (core::geometry::isWide(item)) {
                    drawWide(painter, item, pen);
                    return;
                }
                const std::size_t segCount = item.segmentCount();
                const double least = 0.7 * speck(painter);
                QList<QLineF> lines;
                std::size_t from = 0; // vertices too close to this one are left out
                for (std::size_t i = 0; i < segCount; ++i) {
                    const auto& start = item.vertices[from].position;
                    const auto& end = item.vertices[(i + 1) % item.vertices.size()].position;
                    const double bulge = item.vertices[i].bulge;
                    // Above 1 an arc reaches further than its ends. The next one has to begin at its own vertex.
                    if (i + 1 < segCount && start.distanceTo(end) < least && std::abs(bulge) <= 1.0
                        && core::geometry::isZero(item.vertices[i + 1].bulge)) {
                        continue;
                    }
                    from = i + 1;
                    if (auto arcOpt = core::geometry::bulgeToArc(start, end, bulge)) {
                        drawArc(painter, *arcOpt);
                    } else {
                        lines.append(QLineF{worldToScreen(start), worldToScreen(end)});
                    }
                }
                painter.drawLines(lines);
            }
        },
        geom
    );
}

void EntityPainter::drawWide(QPainter& painter, const core::geometry::Polyline& line, const QPen& pen) const {
    namespace geo = core::geometry;
    QPainterPath path;
    path.setFillRule(Qt::WindingFill); // the outlines overlap
    for (const auto& outline : geo::wideOutlines(line, chordError())) {
        QPolygonF polygon;
        for (const auto& p : outline) {
            polygon.append(worldToScreen(p));
        }
        path.addPolygon(polygon);
        path.closeSubpath();
    }
    QColor fill = pen.color();
    if (pen.style() != Qt::SolidLine) { // selected: what lies below stays visible
        constexpr float kThrough = 0.45F;
        fill.setAlphaF(fill.alphaF() * kThrough);
    }
    painter.fillPath(path, fill);

    painter.setPen(pen);
    const double thin = view_.pixelsToWorld(std::max(pen.widthF(), 1.0));
    for (std::size_t i = 0; i < line.segmentCount(); ++i) {
        if (std::max(line.vertices[i].startWidth, line.vertices[i].endWidth) > thin) {
            continue;
        }
        QPolygonF middle;
        for (const auto& p : geo::flattenedSegment(line, i, chordError())) {
            middle.append(worldToScreen(p));
        }
        painter.drawPolyline(middle);
    }
}

void EntityPainter::drawWideDashes(
    QPainter& painter, const core::geometry::Polyline& line, const core::geometry::LinePattern& pattern, double scale, const QPen& pen
) const {
    namespace geo = core::geometry;
    double widest = 0.0;
    for (const auto& v : line.vertices) {
        widest = std::max({widest, v.startWidth, v.endWidth});
    }
    const auto visible = visible_.inflated(widest + view_.pixelsToWorld(8.0));

    std::vector<geo::DashSpan> spans;
    double start = 0.0;
    // Of a path that begins `start` along the line: only what may be seen.
    const auto addSpans = [&](std::span<const geo::Vec2> points, bool closed) {
        const double length = geo::pathLength(points);
        double from = length;
        double to = 0.0;
        double at = 0.0;
        for (std::size_t i = 1; i < points.size(); ++i) {
            const double chord = points[i].distanceTo(points[i - 1]);
            if (const auto shown = geo::clippedSegment(points[i - 1], points[i], visible)) {
                from = std::min(from, at + shown->first * chord);
                to = std::max(to, at + shown->second * chord);
            }
            at += chord;
        }
        const double dot = 0.5 * std::max(view_.pixelsToWorld(2.0), view_.pixelsToWorld(pen.widthF()));
        for (auto span : geo::dashSpans(length, pattern, scale, closed, from, to)) {
            if (geo::isClose(span.from, span.to, 1e-12 * length)) {
                span = {std::max(span.from - dot, 0.0), std::min(span.to + dot, length)};
            }
            span.from += start;
            span.to += start;
            // Dashes that meet at a corner are one, or it would have a notch.
            if (!spans.empty() && geo::isClose(spans.back().to, span.from, 1e-9 * (start + length))) {
                spans.back().to = span.to;
            } else {
                spans.push_back(span);
            }
        }
        start += length;
    };
    // Chords as fine as this are as long as the arcs.
    const double fine = 0.01 * chordError();
    if (pattern.runsThroughCorners()) {
        addSpans(flattened(line, fine), line.closed);
    } else {
        for (std::size_t i = 0; i < line.segmentCount(); ++i) {
            addSpans(geo::flattenedSegment(line, i, fine), false);
        }
    }
    const double slack = 1e-9 * start;
    if (line.closed && spans.size() > 1 && spans.front().from <= slack && spans.back().to >= start - slack) {
        spans.back().to += spans.front().to;
        spans.erase(spans.begin());
    }
    for (const auto& span : spans) {
        drawWide(painter, geo::pieceOf(line, span.from, span.to), pen);
    }
    painter.setPen(pen);
    drawMarks(painter, flattened(line, chordError()), pattern, scale);
}

bool EntityPainter::hasPictures(const core::model::EntityGeometry& geometry) {
    if (const auto* insert = std::get_if<core::model::Insert>(&geometry)) {
        return insert->block && std::ranges::any_of(insert->block->entities, [](const auto& part) { return hasPictures(part.geometry); });
    }
    return std::holds_alternative<core::model::RasterImage>(geometry);
}

void EntityPainter::drawPictures(QPainter& painter, const core::model::Entity& entity) const {
    if (const auto* image = std::get_if<core::model::RasterImage>(&entity.geometry)) {
        drawPicture(painter, *image);
    } else if (hasPictures(entity.geometry)) {
        drawParts(painter, entity, [&](const auto& part) { drawPictures(painter, part); });
    }
}

EntityPainter::Ground EntityPainter::groundOfModel() const {
    auto out = Ground::Plain;
    for (const auto& layer : document_.mapContents().layers) {
        if (!layer.visible || layer.hasObjects()) {
            continue;
        }
        out = Ground::Map;
        if (!layer.isFile() && MapServiceStore::instance().isPhoto({document_, layer})) {
            return Ground::Photo;
        }
    }
    return out;
}

void EntityPainter::drawPicture(QPainter& painter, const core::model::RasterImage& image) const {
    namespace geo = core::geometry;
    const PictureSource file{image};
    auto& store = ImageStore::instance();
    const auto printed = style_.printing ? pictureSize(file) : std::expected<QSize, QString>{};
    if (style_.printing ? !printed : store.state(file) != ImageStore::State::Ready) {
        return;
    }
    const QSizeF size{style_.printing ? *printed : store.size(file)};

    // What is seen of it, in its own pixels: their rows go down.
    const auto pixel = [&](const geo::Vec2& p) {
        const auto place = image.toImage(p);
        return geo::Vec2{place.x * size.width(), (1.0 - place.y) * size.height()};
    };
    geo::BoundingBox seen;
    for (const auto& corner : {visible_.min, geo::Vec2{visible_.max.x, visible_.min.y}, visible_.max, geo::Vec2{visible_.min.x, visible_.max.y}}) {
        seen.expandToInclude(pixel(corner));
    }
    QRectF wanted = QRectF{QPointF{seen.min.x, seen.min.y}, QPointF{seen.max.x, seen.max.y}} & QRectF{QPointF{}, size};
    if (image.isClipped()) {
        geo::BoundingBox clip;
        for (const auto& p : image.clip.outline) {
            clip.expandToInclude({p.x * size.width(), (1.0 - p.y) * size.height()});
        }
        wanted &= QRectF{QPointF{clip.min.x, clip.min.y}, QPointF{clip.max.x, clip.max.y}};
    }
    const QRect part = wanted.toAlignedRect().adjusted(-1, -1, 1, 1) & QRect{QPoint{}, size.toSize()};
    if (wanted.isEmpty() || part.isEmpty()) {
        return;
    }

    const double ppu = view_.pixelsPerUnit();
    const double across = image.width() * ppu / size.width(); // screen pixels in one of the picture
    const double up = image.height() * ppu / size.height();
    std::vector<ImageStore::Piece> pieces;
    if (style_.printing) {
        constexpr double kDotsPerMm = 300.0 / 25.4; // more only makes the file larger
        const double sharp = style_.pixelsPerMm > 0.0 ? std::min(1.0, kDotsPerMm / style_.pixelsPerMm) : 1.0;
        const double keep = std::min(1.0, std::max(across, up) * sharp);
        const QSize most{std::max(1, qRound(part.width() * keep)), std::max(1, qRound(part.height() * keep))};
        if (auto read = readPicture(file, part, most)) {
            pieces.push_back({std::move(*read), QRectF{part}});
        }
    } else {
        pieces = store.pieces(file, part, 1.0 / std::max(across, up));
    }

    // Lines of a page are made for white paper. Those turned light would be lost on a photo.
    const bool seeThrough = image.page > 0 && image.transparent;
    const auto ground = seeThrough ? groundOfModel() : Ground::Plain;
    const bool turned = seeThrough && ground != Ground::Photo && !style_.onPaper && !isLight(style_.background);
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform, style_.printing || !document_.imageSettings().draft);
    if (image.isClipped()) {
        painter.setClipPath(pathOf(image.clipOutline()), Qt::IntersectClip);
    }
    painter.setOpacity(painter.opacity() * (1.0 - image.fade / 100.0));
    if (ground == Ground::Photo) { // as tracing paper: dark lines are not seen on dark trees
        constexpr int kVeil = 130;
        painter.fillPath(pathOf(image.outline()), QColor{255, 255, 255, kVeil});
    }
    // Measured from a corner of what is seen: far from it numbers lose their ends.
    const auto screen = [&](double x, double y) {
        return worldToScreen(image.toDrawing({x / size.width(), 1.0 - y / size.height()}));
    };
    const QPointF corner = screen(part.x(), part.y());
    const QPointF right = (screen(part.x() + part.width(), part.y()) - corner) / part.width();
    const QPointF down = (screen(part.x(), part.y() + part.height()) - corner) / part.height();
    painter.setTransform(QTransform{right.x(), right.y(), down.x(), down.y(), corner.x(), corner.y()}, true);
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        const auto& piece = pieces[i];
        const QRectF here = piece.part & QRectF{part};
        // Under a sharper one that covers it nothing is drawn: with a fade both would be seen.
        const bool covered = std::ranges::any_of(pieces.begin() + static_cast<std::ptrdiff_t>(i) + 1, pieces.end(), [&](const auto& later) {
            return later.part.contains(here);
        });
        if (here.isEmpty() || covered) {
            continue;
        }
        const double sx = piece.image.width() / piece.part.width();
        const double sy = piece.image.height() / piece.part.height();
        QRectF from{(here.x() - piece.part.x()) * sx, (here.y() - piece.part.y()) * sy, here.width() * sx, here.height() * sy};
        const QRectF to = here.translated(-part.x(), -part.y());
        const bool filled = !image.transparent && piece.image.hasAlphaChannel();
        if (!filled && !turned && ground == Ground::Plain && image.brightness == core::model::RasterImage::kNormal && image.contrast == core::model::RasterImage::kNormal) {
            painter.drawImage(to, piece.image, from);
            continue;
        }
        const QRect whole = from.toAlignedRect() & piece.image.rect();
        auto changed = withLook(piece.image.copy(whole), image.brightness, image.contrast);
        if (filled) {
            changed = onWhite(changed);
        } else if (turned) {
            changed = forDark(changed);
        }
        if (ground != Ground::Plain) { // the paper of a scan would hide the map
            changed = turned ? withoutBlack(changed) : withoutWhite(changed);
        }
        painter.drawImage(to, changed, from.translated(-whole.x(), -whole.y()));
    }
    painter.restore();
}

void EntityPainter::drawMissing(QPainter& painter, const core::model::RasterImage& image, const QPen& pen) const {
    if (ImageStore::instance().state(PictureSource{image}) != ImageStore::State::Missing) {
        return;
    }
    const auto box = image.boundingBox();
    const QRectF place = QRectF{worldToScreen(box.min), worldToScreen(box.max)}.normalized();
    painter.setPen(pen);
    painter.drawText(
        place, Qt::AlignCenter | Qt::TextSingleLine,
        painter.fontMetrics().elidedText(tl(image.page > 0 ? "Missing PDF page: " : "Missing image: ") + QString::fromStdString(image.fileName()), Qt::ElideMiddle, qRound(place.width()) - 8)
    );
}

bool EntityPainter::isFaded(const core::model::Entity& entity) const noexcept {
    if (document_.isHiddenByLook(entity)) {
        return true;
    }
    const auto* layer = style_.lockedFade > 0.0 ? document_.findLayer(entity.layerId) : nullptr;
    return layer != nullptr && layer->locked;
}

QColor EntityPainter::shownColor(const core::geometry::Rgb& rgb, bool faded) const {
    const QColor back = style_.onPaper ? QColor{Qt::white} : style_.background;
    QColor color{rgb.r, rgb.g, rgb.b};
    constexpr int kNearlyWhite = 200;
    if (style_.monochrome || (isLight(back) && std::min({rgb.r, rgb.g, rgb.b}) >= kNearlyWhite)) {
        color = Qt::black;
    }
    if (faded) {
        constexpr double kOtherLook = 0.6;
        const double fade = style_.lockedFade > 0.0 ? style_.lockedFade : kOtherLook;
        const auto mixed = [&](int own, int other) { return qRound(own + (other - own) * fade); };
        color = {mixed(color.red(), back.red()), mixed(color.green(), back.green()), mixed(color.blue(), back.blue())};
    }
    return color;
}

QPen EntityPainter::entityPen(const core::model::Entity& entity) const {
    const auto rgb = document_.resolveEntityColor(entity, looksHere_);
    const QColor color = shownColor({rgb.r, rgb.g, rgb.b}, isFaded(entity));
    // Cosmetic 1 px: QPainter's fast stroker; wider pens take the slow path.
    QPen pen{color, style_.thinnestPen};
    pen.setCosmetic(true);
    const bool toScale = style_.pixelsPerMm > 0.0;
    const bool hasWeight = toScale
        || (!std::holds_alternative<core::geometry::Text>(entity.geometry)
            && !std::holds_alternative<core::geometry::Point>(entity.geometry));
    if (style_.lineweights && hasWeight) {
        // In AutoCAD's model space: a width in pixels, whatever the zoom.
        // The default 0.25 mm and thinner stay at one pixel.
        constexpr double kPixelsPerHundredth = 0.04;
        const double width = document_.resolveEntityLineweight(entity, looksHere_)
            * (toScale ? style_.pixelsPerMm / 100.0 : kPixelsPerHundredth);
        if (width > style_.thinnestPen) {
            pen.setWidthF(width);
            pen.setCapStyle(Qt::RoundCap);
            pen.setJoinStyle(Qt::RoundJoin);
        }
    }
    return pen;
}

void EntityPainter::draw(QPainter& painter, const core::model::Entity& entity, const QPen& pen) const {
    namespace geo = core::geometry;
    const auto& linetype = document_.resolveEntityLinetype(entity, looksHere_);
    const double scale = entity.linetypeScale * document_.lineSettings().linetypeScale;
    const double ppu = view_.pixelsPerUnit();
    // Denser than this, dashes only blur into a line that is slow to draw.
    constexpr double kMinPatternPx = 4.0;
    if (linetype.pattern.dashes.empty() || geo::patternLength(linetype.pattern.dashes) * scale * ppu < kMinPatternPx) {
        drawShape(painter, entity.geometry, pen);
        return;
    }

    QPen dashPen = pen;
    dashPen.setCapStyle(Qt::FlatCap); // round caps would eat the gaps
    painter.setPen(dashPen);
    painter.setBrush(Qt::NoBrush);
    const auto dash = [&](std::span<const geo::Vec2> points) {
        drawPatternPath(painter, points, linetype.pattern, scale);
    };
    const auto drawItem = [&](const auto& item) {
        using T = std::decay_t<decltype(item)>;
        if constexpr (std::is_same_v<T, geo::LineSegment>) {
            dash(std::array{item.start, item.end});
        } else if constexpr (std::is_same_v<T, geo::ConstructionLine>) {
            if (const auto part = item.within(visible_.inflated(view_.pixelsToWorld(8.0)))) {
                // From a whole number of patterns off the base, so that the
                // dashes stay put when the view moves.
                const double length = geo::patternLength(linetype.pattern.dashes) * scale;
                const double from = std::floor(item.along(part->start) / length) * length;
                dash(std::array{item.pointAt(from), part->end});
            }
        } else if constexpr (std::is_same_v<T, geo::Circle>) {
            dash(flattened(geo::Arc{item.center, item.radius, {}, {}}, chordError(), true));
        } else if constexpr (std::is_same_v<T, geo::Arc> || std::is_same_v<T, geo::Ellipse>
                             || std::is_same_v<T, geo::Spline>) {
            dash(flattened(item, chordError()));
        } else if constexpr (std::is_same_v<T, geo::Polyline>) {
            if (geo::isWide(item)) {
                drawWideDashes(painter, item, linetype.pattern, scale, dashPen);
                return;
            }
            if (linetype.pattern.runsThroughCorners()) {
                dash(flattened(item, chordError()));
                return;
            }
            // The pattern starts again at every vertex (PLINEGEN 0), so
            // corners are always drawn.
            for (std::size_t i = 0; i < item.segmentCount(); ++i) {
                dash(geo::flattenedSegment(item, i, chordError()));
            }
        } else {
            drawShape(painter, entity.geometry, pen); // point, text, dimension, hatch, block
        }
    };
    if (const auto* region = std::get_if<geo::Region>(&entity.geometry)) {
        std::ranges::for_each(region->loops, drawItem);
    } else {
        std::visit(drawItem, entity.geometry);
    }
}

bool EntityPainter::isLayerShown(const core::model::Entity& entity) const noexcept {
    if (std::ranges::contains(frozenHere_, entity.layerId)) {
        return false;
    }
    if (only_) {
        return std::ranges::contains(*only_, entity.layerId);
    }
    const auto* layer = document_.findLayer(entity.layerId);
    return layer == nullptr || (layer->visible && !layer->frozen && (layer->printed || !style_.printing));
}

void EntityPainter::draw(QPainter& painter, const core::model::Entity& entity) const {
    if (const auto* view = std::get_if<core::model::SheetView>(&entity.geometry)) {
        drawModelIn(painter, *view);
        if (style_.viewFrames && isLayerShown(entity)) {
            draw(painter, entity, entityPen(entity));
        }
        return;
    }
    if (const auto* image = std::get_if<core::model::RasterImage>(&entity.geometry)) {
        drawPicture(painter, *image); // a locked layer changes nothing: it has its own fade
        const auto pen = entityPen(entity);
        if (areFramesShown(document_.imageSettings().imageFrames)) {
            drawShape(painter, *image, pen);
        }
        if (style_.viewFrames) {
            drawMissing(painter, *image, pen);
        }
        return;
    }
    if (const auto* hatch = std::get_if<core::geometry::Hatch>(&entity.geometry); hatch != nullptr && hatch->gradient && isFaded(entity)) {
        const double before = painter.opacity(); // it has colours of its own
        painter.setOpacity(before * (1.0 - style_.lockedFade));
        draw(painter, entity, entityPen(entity));
        painter.setOpacity(before);
        return;
    }
    if (const auto* text = std::get_if<core::geometry::Text>(&entity.geometry); text != nullptr && !text->runs.empty()) {
        painter.setPen(entityPen(entity));
        painter.setBrush(Qt::NoBrush);
        drawFieldGround(painter, *text);
        glyphs_.draw(
            painter, *text, view_.pixelsPerUnit(), [this](const auto& p) { return worldToScreen(p); },
            [&, faded = isFaded(entity)](const auto& rgb) { return shownColor(rgb, faded); }
        );
        return;
    }
    if (const auto* line = std::get_if<core::model::Multiline>(&entity.geometry)) {
        if (line->style.fill) {
            drawMultilineFill(painter, entity, *line);
        }
        for (const auto& piece : core::model::multilinePieces(entity, false)) {
            draw(painter, piece);
        }
        return;
    }
    if (!std::holds_alternative<core::model::Insert>(entity.geometry)) {
        draw(painter, entity, entityPen(entity));
        return;
    }
    drawParts(painter, entity, [&](const auto& part) { draw(painter, part); });
    if (const auto& insert = std::get<core::model::Insert>(entity.geometry);
        insert.isClipped() && areFramesShown(document_.imageSettings().clipFrames)) {
        painter.strokePath(pathOf(insert.clipOutline()), entityPen(entity));
    }
}

void EntityPainter::drawMultilineFill(QPainter& painter, const core::model::Entity& entity, const core::model::Multiline& line) const {
    auto look = entity;
    look.color = *line.style.fill;
    const auto rgb = document_.resolveEntityColor(look, looksHere_);
    QPainterPath path; // all at once, or thin lines would show between the segments
    path.setFillRule(Qt::WindingFill);
    for (const auto pieces = line.pieces(); const auto& outline : pieces.fill) {
        QPolygonF polygon;
        for (const auto& p : flattened(outline, chordError())) {
            polygon.append(worldToScreen(p));
        }
        path.addPolygon(polygon);
        path.closeSubpath();
    }
    painter.fillPath(path, shownColor({rgb.r, rgb.g, rgb.b}, isFaded(entity)));
}

bool EntityPainter::areFramesShown(core::model::FrameMode mode) const noexcept {
    return mode == core::model::FrameMode::Printed || (mode == core::model::FrameMode::ScreenOnly && !style_.printing);
}

QPainterPath EntityPainter::pathOf(std::span<const core::geometry::Vec2> corners) const {
    QPolygonF outline;
    for (const auto& p : corners) {
        outline.append(worldToScreen(p));
    }
    QPainterPath path;
    path.addPolygon(outline);
    path.closeSubpath();
    return path;
}

void EntityPainter::drawModelIn(QPainter& painter, const core::model::SheetView& view) const {
    const auto frame = view.boundingBox();
    const auto seen = QRectF{worldToScreen(frame.min), worldToScreen(frame.max)}.normalized();
    auto inside = view_;
    inside.showAt(view.viewCenter, worldToScreen(view.center), view_.pixelsPerUnit() * view.scale);

    EntityPainter model{document_, inside, glyphs_, style_};
    model.frozenHere_ = view.frozenLayers;
    model.looksHere_ = view.looks;
    model.scaleHere_ = view.scale;
    model.only_ = only_;
    auto shown = view.modelBox();
    const auto part = area(); // of the sheet
    const auto from = view.toModel(part.min);
    const auto to = view.toModel(part.max);
    shown = {{std::max(shown.min.x, from.x), std::max(shown.min.y, from.y)}, {std::min(shown.max.x, to.x), std::min(shown.max.y, to.y)}};
    if (!shown.isValid() || !shown.intersects(model.visible_)) {
        return;
    }
    model.visible_ = {
        {std::max(shown.min.x, model.visible_.min.x), std::max(shown.min.y, model.visible_.min.y)},
        {std::min(shown.max.x, model.visible_.max.x), std::min(shown.max.y, model.visible_.max.y)}
    };
    model.whole_ = {
        {std::max(view.modelBox().min.x, model.whole_.min.x), std::max(view.modelBox().min.y, model.whole_.min.y)},
        {std::min(view.modelBox().max.x, model.whole_.max.x), std::min(view.modelBox().max.y, model.whole_.max.y)}
    };
    painter.save();
    if (view.isClipped()) {
        painter.setClipPath(pathOf(view.corners()), Qt::IntersectClip);
    } else {
        painter.setClipRect(seen, Qt::IntersectClip);
    }
    model.drawSpace(painter, core::model::SpaceId::model());
    model.drawMapCredits(painter, seen);
    painter.restore();
}

core::geometry::BoundingBox EntityPainter::area() const {
    // The selection glow, and points, which are found by their middles.
    return visible_.inflated(view_.pixelsToWorld(std::max(4.0, 1.5 * pointArm())));
}

std::vector<const core::model::Entity*> EntityPainter::inDrawOrder(core::model::SpaceId space) const {
    auto shown = document_.queryEntities(area(), space);
    core::model::sortForDrawing(shown);
    return shown;
}

void EntityPainter::drawMaps(QPainter& painter) const {
    const auto& map = document_.mapContents();
    constexpr double kPrintedMm = 0.13;
    const double width = style_.printing ? std::max(style_.thinnestPen, kPrintedMm * style_.pixelsPerMm) : 1.0;
    painter.save();
    painter.setBrush(Qt::NoBrush);
    for (const auto& layer : std::views::reverse(map.layers)) {
        if (!layer.visible) {
            continue;
        }
        if (!layer.hasObjects()) {
            drawService(painter, layer);
            continue;
        }
        if (const auto objects = objectsOf(layer)) {
            painter.setPen(QPen{shownColor(layer.color, false), width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin});
            drawFeatures(painter, *objects);
        }
    }
    if (map.area && !style_.printing) {
        painter.setPen(QPen{shownColor({150, 150, 150}, false), 1.0, Qt::DashDotLine});
        const std::array corners{map.area->min, core::geometry::Vec2{map.area->max.x, map.area->min.y}, map.area->max, core::geometry::Vec2{map.area->min.x, map.area->max.y}};
        painter.drawPath(pathOf(corners));
    }
    painter.restore();
}

MapPtr EntityPainter::objectsOf(const core::model::MapLayer& layer) const {
    if (layer.isFile()) {
        const MapSource source{document_, layer};
        auto& store = MapStore::instance();
        return (style_.printing ? store.mapNow(source) : store.map(source)).map;
    }
    const ObjectSource source{document_, layer};
    auto& store = MapObjectStore::instance();
    return style_.waiting ? store.showNow(source, whole_) : store.show(source, whole_).map;
}

void EntityPainter::drawService(QPainter& painter, const core::model::MapLayer& layer) const {
    constexpr double kDotsPerMm = 200.0 / 25.4; // signs and letters of a map keep a size that can be read
    double sharp = view_.pixelsPerUnit() * painter.device()->devicePixelRatioF();
    if (style_.printing && style_.pixelsPerMm > kDotsPerMm) {
        sharp *= kDotsPerMm / style_.pixelsPerMm;
    }
    auto& store = MapServiceStore::instance();
    const ServiceSource source{document_, layer};
    const auto picture = style_.waiting ? store.pictureNow(source, whole_, sharp) : store.picture(source, whole_, sharp);
    const auto coming = style_.waiting ? nullptr : store.soFar(source, whole_, sharp);
    const bool isPhoto = store.isPhoto(source) || (picture && picture->photo) || (coming && coming->photo);
    if (picture) {
        painter.save();
        if (coming && (!isPhoto || layer.fade > 0)) { // what has come is see-through, and would show the old one below
            QPainterPath rest; // with holes
            rest.addRect(QRectF{QPointF{}, view_.screenSize()}.adjusted(-1, -1, 1, 1));
            for (const auto& outline : coming->came) {
                if (!outline.empty()) {
                    rest.addPath(pathOf(outline));
                }
            }
            painter.setClipPath(rest, Qt::IntersectClip);
        }
        drawServicePicture(painter, layer, *picture, isPhoto);
        painter.restore();
    }
    if (coming) {
        drawServicePicture(painter, layer, *coming, isPhoto);
    }
}

void EntityPainter::drawServicePicture(QPainter& painter, const core::model::MapLayer& layer, const ServicePicture& picture, bool isPhoto) const {
    if (picture.image.isNull()) {
        return;
    }
    const auto& box = picture.box;
    const auto seen = area();
    const double across = picture.image.width() / box.width(); // pixels of it in a unit of the drawing
    const double up = picture.image.height() / box.height();
    const QRectF wanted{QPointF{(seen.min.x - box.min.x) * across, (box.max.y - seen.max.y) * up}, QPointF{(seen.max.x - box.min.x) * across, (box.max.y - seen.min.y) * up}};
    const QRect part = (wanted & QRectF{picture.image.rect()}).toAlignedRect().adjusted(-1, -1, 1, 1) & picture.image.rect();
    if (part.isEmpty()) {
        return;
    }
    const auto screen = [&](double x, double y) { return worldToScreen({box.min.x + x / across, box.max.y - y / up}); };
    const QPointF corner = screen(part.x(), part.y()); // far from it numbers lose their ends
    const QPointF right = (screen(part.x() + part.width(), part.y()) - corner) / part.width();
    const QPointF down = (screen(part.x(), part.y() + part.height()) - corner) / part.height();
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.setOpacity(painter.opacity() * (1.0 - layer.fade / 100.0));
    painter.setTransform(QTransform{right.x(), right.y(), down.x(), down.y(), corner.x(), corner.y()}, true);
    // Lines of a transparent map are made for white paper.
    if (!isPhoto && !style_.onPaper && !isLight(style_.background)) {
        painter.drawImage(QPointF{}, forDark(picture.image.copy(part)));
    } else {
        painter.drawImage(QRectF{QPointF{}, QSizeF{part.size()}}, picture.image, QRectF{part});
    }
    painter.restore();
}

void EntityPainter::drawMapCredits(QPainter& painter, const QRectF& place) const {
    QStringList credits;
    for (const auto& layer : document_.mapContents().layers) {
        const auto service = layer.visible && !layer.isFile() ? MapServiceStore::instance().state({document_, layer}).service : nullptr;
        const auto* known = service ? service->find(layer.table) : nullptr;
        if (known != nullptr && !known->attribution.empty()) {
            credits << QString::fromStdString(known->attribution);
        }
    }
    credits.removeDuplicates();
    if (credits.isEmpty()) {
        return;
    }
    constexpr double kHeightMm = 2.0;
    painter.save();
    auto font = painter.font();
    font.setPixelSize(std::max(1, style_.pixelsPerMm > 0.0 ? qRound(kHeightMm * style_.pixelsPerMm) : 11));
    painter.setFont(font);
    const double room = font.pixelSize() * 0.4;
    const auto text = credits.join(QStringLiteral(" | "));
    auto words = painter.boundingRect(place.adjusted(room, room, -room, -room), static_cast<int>((Qt::AlignRight | Qt::AlignBottom).toInt()), text);
    painter.fillRect(words.adjusted(-room, -room / 2, room, room / 2), QColor{255, 255, 255, 190});
    painter.setPen(QColor{40, 40, 40});
    painter.drawText(words, static_cast<int>((Qt::AlignRight | Qt::AlignBottom).toInt()), text);
    painter.restore();
}

void EntityPainter::drawFeatures(QPainter& painter, const io::geo::PlacedMap& map) const {
    using Kind = io::geo::Feature::Kind;
    const auto seen = area();
    const double least = view_.pixelsToWorld(style_.printing ? style_.thinnestPen : 0.7);
    QPolygonF line;
    const auto flush = [&] {
        if (line.size() > 1) {
            painter.drawPolyline(line);
        }
        line.clear();
    };
    for (const auto i : map.within(seen)) {
        const auto& feature = map.features()[i];
        if (feature.kind == Kind::Points) {
            const double arm = 0.7 * style_.pointArm;
            for (const auto& part : feature.parts) {
                painter.drawEllipse(worldToScreen(part.front()), arm, arm);
            }
            continue;
        }
        if (const auto box = map.boxOf(i); std::max(box.width(), box.height()) < least) {
            painter.drawPoint(worldToScreen(box.center())); // from afar there are thousands of them
            continue;
        }
        for (const auto& part : feature.parts) {
            // Only the pieces that are seen, and no vertices closer than a pixel.
            auto last = part.front();
            const std::size_t count = part.size() + (feature.kind == Kind::Areas ? 1 : 0);
            for (std::size_t k = 1; k < count; ++k) {
                const auto& next = part[k % part.size()];
                if (k + 1 < count && next.distanceTo(last) < least) {
                    continue;
                }
                core::geometry::BoundingBox piece;
                piece.expandToInclude(last);
                piece.expandToInclude(next);
                if (piece.intersects(seen)) {
                    if (line.isEmpty()) {
                        line << worldToScreen(last);
                    }
                    line << worldToScreen(next);
                } else {
                    flush();
                }
                last = next;
            }
            flush();
        }
    }
}

void EntityPainter::drawSpace(QPainter& painter, core::model::SpaceId space) const {
    if (space.isModel()) {
        drawMaps(painter);
    }
    core::model::ScaledObjects scaled;
    if (scaleHere_) {
        scaled = core::model::modelAtScale(document_, area(), *scaleHere_);
        core::model::sortForDrawing(scaled.objects);
    }
    for (const auto* entity : scaleHere_ ? scaled.objects : inDrawOrder(space)) {
        // Hiding the layer of a sheet view hides its frame, not the model.
        if (isLayerShown(*entity) || std::holds_alternative<core::model::SheetView>(entity->geometry)) {
            draw(painter, *entity);
        }
    }
}

} // namespace pongocad::ui
