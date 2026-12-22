#include <microcad/ui/EntityPainter.hpp>

#include "GradientBrush.hpp"

#include <microcad/core/geometry/Dashes.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/ui/Theme.hpp>

#include <QLineF>
#include <QList>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>
#include <variant>

namespace microcad::ui {

EntityPainter::EntityPainter(
    const core::model::Document& document, const Viewport& view, GlyphPainter& glyphs, const DrawStyle& style
)
    : document_{document}, view_{view}, glyphs_{glyphs}, style_{style}, visible_{view.visibleWorldBounds()} {}

QPointF EntityPainter::worldToScreen(const core::geometry::Vec2& world) const noexcept {
    return view_.worldToScreen(world);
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

void EntityPainter::drawArc(QPainter& painter, const core::geometry::Arc& arc) const {
    QPolygonF polyline;
    for (const auto& p : flattened(arc, view_.pixelsPerUnit())) {
        polyline.append(worldToScreen(p));
    }
    painter.drawPolyline(polyline);
}

void EntityPainter::drawEllipse(QPainter& painter, const core::geometry::Ellipse& ellipse) const {
    QPolygonF polyline;
    for (const auto& p : flattened(ellipse, view_.pixelsPerUnit())) {
        polyline.append(worldToScreen(p));
    }
    painter.drawPolyline(polyline);
}

void EntityPainter::drawDashedPath(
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
    const auto visible = visible_.inflated(view_.pixelsToWorld(8.0));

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
}

void EntityPainter::drawText(QPainter& painter, const core::geometry::Text& text) const {
    glyphs_.draw(painter, text, view_.pixelsPerUnit(), [this](const auto& p) { return worldToScreen(p); });
}

void EntityPainter::drawHatch(QPainter& painter, const core::geometry::Hatch& hatch, const QPen& pen) const {
    const auto area = [&] {
        QPainterPath path; // odd-even filling, like Hatch::contains()
        for (const auto& loop : hatch.loops) {
            QPolygonF outline;
            for (std::size_t i = 0; i < loop.vertices.size(); ++i) {
                const auto& v = loop.vertices[i];
                const auto& next = loop.vertices[(i + 1) % loop.vertices.size()];
                outline.append(worldToScreen(v.position));
                if (const auto arc = core::geometry::bulgeToArc(v.position, next.position, v.bulge)) {
                    auto points = flattened(*arc, view_.pixelsPerUnit());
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
    const auto lines = hatch.lineSpacing() * view_.pixelsPerUnit() >= kMinSpacingPx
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

namespace {

/// The parts of a block, hatches first so that they cover nothing.
std::vector<core::model::Entity> partsInDrawOrder(const core::model::Entity& insert) {
    auto parts = core::model::partsOf(insert);
    std::ranges::stable_partition(parts, [](const auto& part) {
        return std::holds_alternative<core::geometry::Hatch>(part.geometry) && !part.ordered;
    });
    return parts;
}

} // namespace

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
                for (const auto& p : flattened(item, view_.pixelsPerUnit())) {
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
                // A fixed size, like PDMODE 3.
                const double arm = style_.pointArm;
                const QPointF p = worldToScreen(item.position);
                painter.drawLine(p - QPointF{arm, arm}, p + QPointF{arm, arm});
                painter.drawLine(p - QPointF{arm, -arm}, p + QPointF{arm, -arm});
            } else if constexpr (std::is_same_v<T, core::model::SheetView>) {
                drawShape(painter, item.outline(), pen);
            } else if constexpr (std::is_same_v<T, core::model::Insert>) {
                core::model::Entity whole;
                whole.geometry = item;
                for (const auto& part : partsInDrawOrder(whole)) {
                    if (isLayerShown(part)) {
                        drawShape(painter, part.geometry, pen);
                    }
                }
            } else if constexpr (std::is_same_v<T, core::geometry::Polyline>) {
                const std::size_t segCount = item.segmentCount();
                for (std::size_t i = 0; i < segCount; ++i) {
                    const auto& v1 = item.vertices[i];
                    const auto& v2 = item.vertices[(i + 1) % item.vertices.size()];
                    if (auto arcOpt = core::geometry::bulgeToArc(v1.position, v2.position, v1.bulge)) {
                        drawArc(painter, *arcOpt);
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

bool EntityPainter::isFaded(const core::model::Entity& entity) const noexcept {
    const auto* layer = style_.lockedFade > 0.0 ? document_.findLayer(entity.layerId) : nullptr;
    return layer != nullptr && layer->locked;
}

QColor EntityPainter::shownColor(const core::geometry::Rgb& rgb, bool faded) const {
    QColor color{rgb.r, rgb.g, rgb.b};
    constexpr int kNearlyWhite = 200;
    if (style_.monochrome || (style_.onPaper && std::min({rgb.r, rgb.g, rgb.b}) >= kNearlyWhite)) {
        color = Qt::black;
    }
    if (faded) {
        const QColor back = style_.onPaper ? QColor{Qt::white} : CadPalette::kCanvasBg;
        const auto mixed = [&](int own, int other) { return qRound(own + (other - own) * style_.lockedFade); };
        color = {mixed(color.red(), back.red()), mixed(color.green(), back.green()), mixed(color.blue(), back.blue())};
    }
    return color;
}

QPen EntityPainter::entityPen(const core::model::Entity& entity) const {
    const auto rgb = document_.resolveEntityColor(entity);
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
        const double width = document_.resolveEntityLineweight(entity)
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
    const auto& linetype = document_.resolveEntityLinetype(entity);
    const double scale = entity.linetypeScale * document_.lineSettings().linetypeScale;
    const double ppu = view_.pixelsPerUnit();
    // Denser than this, dashes only blur into a line that is slow to draw.
    constexpr double kMinPatternPx = 4.0;
    if (linetype.pattern.empty() || geo::patternLength(linetype.pattern) * scale * ppu < kMinPatternPx) {
        drawShape(painter, entity.geometry, pen);
        return;
    }

    QPen dashPen = pen;
    dashPen.setCapStyle(Qt::FlatCap); // round caps would eat the gaps
    painter.setPen(dashPen);
    painter.setBrush(Qt::NoBrush);
    const auto dash = [&](std::span<const geo::Vec2> points) {
        drawDashedPath(painter, points, linetype.pattern, scale);
    };
    const auto drawItem = [&](const auto& item) {
        using T = std::decay_t<decltype(item)>;
        if constexpr (std::is_same_v<T, geo::LineSegment>) {
            dash(std::array{item.start, item.end});
        } else if constexpr (std::is_same_v<T, geo::ConstructionLine>) {
            if (const auto part = item.within(visible_.inflated(view_.pixelsToWorld(8.0)))) {
                // From a whole number of patterns off the base, so that the
                // dashes stay put when the view moves.
                const double length = geo::patternLength(linetype.pattern) * scale;
                const double from = std::floor(item.along(part->start) / length) * length;
                dash(std::array{item.pointAt(from), part->end});
            }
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
        glyphs_.draw(
            painter, *text, view_.pixelsPerUnit(), [this](const auto& p) { return worldToScreen(p); },
            [&, faded = isFaded(entity)](const auto& rgb) { return shownColor(rgb, faded); }
        );
        return;
    }
    if (!std::holds_alternative<core::model::Insert>(entity.geometry)) {
        draw(painter, entity, entityPen(entity));
        return;
    }
    for (const auto& part : partsInDrawOrder(entity)) {
        if (isLayerShown(part)) {
            draw(painter, part);
        }
    }
}

void EntityPainter::drawModelIn(QPainter& painter, const core::model::SheetView& view) const {
    const auto frame = view.boundingBox();
    const auto seen = QRectF{worldToScreen(frame.min), worldToScreen(frame.max)}.normalized();
    auto inside = view_;
    inside.showAt(view.viewCenter, worldToScreen(view.center), view_.pixelsPerUnit() * view.scale);

    EntityPainter model{document_, inside, glyphs_, style_};
    model.frozenHere_ = view.frozenLayers;
    model.only_ = only_;
    const auto shown = view.modelBox();
    if (!shown.intersects(model.visible_)) {
        return;
    }
    model.visible_ = {
        {std::max(shown.min.x, model.visible_.min.x), std::max(shown.min.y, model.visible_.min.y)},
        {std::min(shown.max.x, model.visible_.max.x), std::min(shown.max.y, model.visible_.max.y)}
    };
    painter.save();
    painter.setClipRect(seen, Qt::IntersectClip);
    model.drawSpace(painter, core::model::SpaceId::model());
    painter.restore();
}

std::vector<const core::model::Entity*> EntityPainter::inDrawOrder(core::model::SpaceId space) const {
    // Widened by the selection glow.
    auto shown = document_.queryEntities(visible_.inflated(view_.pixelsToWorld(4.0)), space);
    core::model::sortForDrawing(shown);
    return shown;
}

void EntityPainter::drawSpace(QPainter& painter, core::model::SpaceId space) const {
    for (const auto* entity : inDrawOrder(space)) {
        // Hiding the layer of a sheet view hides its frame, not the model.
        if (isLayerShown(*entity) || std::holds_alternative<core::model::SheetView>(entity->geometry)) {
            draw(painter, *entity);
        }
    }
}

} // namespace microcad::ui
