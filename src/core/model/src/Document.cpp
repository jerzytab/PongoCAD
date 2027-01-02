#include <pongocad/core/model/Document.hpp>

#include <pongocad/core/model/References.hpp>
#include <pongocad/core/text/Language.hpp>

#include <pongocad/core/geometry/Intersections.hpp>
#include <pongocad/core/geometry/Outline.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/geometry/WidePolyline.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <span>
#include <utility>

#include <pongocad/core/model/Names.hpp>

namespace pongocad::core::model {

namespace {

[[nodiscard]] geometry::Vec2 reflectPointAcrossLine(
    const geometry::Vec2& pt,
    const geometry::Vec2& p1,
    const geometry::Vec2& p2
) noexcept {
    const auto d = p2 - p1;
    const double lenSq = d.lengthSquared();
    if (geometry::isZero(lenSq)) {
        return pt;
    }
    const double t = (pt - p1).dot(d) / lenSq;
    const auto proj = p1 + d * t;
    return proj * 2.0 - pt;
}

[[nodiscard]] bool segmentCrossesOrInsideBox(
    const geometry::LineSegment& seg,
    const geometry::BoundingBox& box
) noexcept {
    if (box.contains(seg.start) || box.contains(seg.end)) {
        return true;
    }
    if (!box.intersects(seg.boundingBox())) {
        return false;
    }
    const geometry::Vec2 c00{box.min.x, box.min.y};
    const geometry::Vec2 c10{box.max.x, box.min.y};
    const geometry::Vec2 c11{box.max.x, box.max.y};
    const geometry::Vec2 c01{box.min.x, box.max.y};

    const std::array<geometry::LineSegment, 4> edges{
        geometry::LineSegment{c00, c10},
        geometry::LineSegment{c10, c11},
        geometry::LineSegment{c11, c01},
        geometry::LineSegment{c01, c00}
    };
    for (const auto& edge : edges) {
        if (!geometry::intersectSegments(seg, edge).empty()) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool arcCrossesOrInsideBox(
    const geometry::Arc& arc,
    const geometry::BoundingBox& box
) noexcept {
    if (box.contains(arc.startPoint()) || box.contains(arc.endPoint()) || box.contains(arc.midPoint())) {
        return true;
    }
    if (!box.intersects(arc.boundingBox())) {
        return false;
    }
    const geometry::Vec2 c00{box.min.x, box.min.y};
    const geometry::Vec2 c10{box.max.x, box.min.y};
    const geometry::Vec2 c11{box.max.x, box.max.y};
    const geometry::Vec2 c01{box.min.x, box.max.y};

    const std::array<geometry::LineSegment, 4> edges{
        geometry::LineSegment{c00, c10},
        geometry::LineSegment{c10, c11},
        geometry::LineSegment{c11, c01},
        geometry::LineSegment{c01, c00}
    };
    for (const auto& edge : edges) {
        if (!geometry::intersectSegmentArc(edge, arc).empty()) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool chainCrossesBox(
    std::span<const geometry::Vec2> points,
    const geometry::BoundingBox& box
) noexcept {
    for (std::size_t i = 1; i < points.size(); ++i) {
        if (segmentCrossesOrInsideBox(geometry::LineSegment{points[i - 1], points[i]}, box)) {
            return true;
        }
    }
    return false;
}

template <typename Move>
[[nodiscard]] geometry::Hatch withLoopsMoved(geometry::Hatch hatch, Move move) {
    for (auto& loop : hatch.loops) {
        for (auto& v : loop.vertices) {
            v.position = move(v.position);
        }
    }
    hatch.origin = move(hatch.origin);
    return hatch;
}

/// `move` applied to every point of a dimension.
template <typename Move>
[[nodiscard]] geometry::Dimension withPointsMoved(geometry::Dimension d, Move move) {
    for (auto* point : {&d.first, &d.second, &d.vertex, &d.linePoint}) {
        *point = move(*point);
    }
    for (auto& gap : d.breaks) {
        gap = {move(gap.start), move(gap.end)};
    }
    return d;
}

/// What a dimension or a leader falls into.
std::vector<EntityGeometry> piecesOf(geometry::DimensionParts drawn) {
    std::vector<EntityGeometry> out;
    out.insert(out.end(), drawn.lines.begin(), drawn.lines.end());
    out.insert(out.end(), drawn.arcs.begin(), drawn.arcs.end());
    for (const auto& [tip, left, right] : drawn.arrows) {
        geometry::Polyline outline;
        outline.vertices = {tip, left, right};
        outline.closed = true;
        out.emplace_back(std::move(outline));
    }
    if (!drawn.text.content.empty()) {
        out.emplace_back(std::move(drawn.text));
    }
    return out;
}

[[nodiscard]] bool textCrossesBox(const geometry::Text& text, const geometry::BoundingBox& box) {
    const auto c = text.corners();
    return chainCrossesBox(std::array{c[0], c[1], c[2], c[3], c[0]}, box)
        || geometry::isZero(text.distanceToPoint(box.center()));
}

/// Mirrored text takes the mirrored place but stays readable (MIRRTEXT = 0).
[[nodiscard]] geometry::Text mirrorText(
    const geometry::Text& text,
    const geometry::Vec2& p1,
    const geometry::Vec2& p2
) {
    const auto origin = reflectPointAcrossLine(geometry::Vec2{}, p1, p2);
    const auto along = geometry::Vec2::fromPolar(1.0, text.rotation);
    const auto direction = reflectPointAcrossLine(along, p1, p2) - origin;
    geometry::Text result = text;
    result.rotation = geometry::readableAngle(direction.angle()).normalizedTwoPi();
    const auto target = reflectPointAcrossLine(text.frameCenter(), p1, p2);
    result.position += target - result.frameCenter();
    return result;
}

/// Grips of computeGripPoints(): the centre, then the axis ends of a whole
/// ellipse or the start and end of an elliptical arc.
[[nodiscard]] geometry::Ellipse moveEllipseGrip(
    const geometry::Ellipse& ellipse,
    std::size_t grip,
    const geometry::Vec2& to
) noexcept {
    auto result = ellipse;
    const double reach = ellipse.center.distanceTo(to);
    if (grip == 0) {
        result.center = to;
        return result;
    }
    if (reach <= geometry::kDefaultEps) {
        return ellipse;
    }
    if (!ellipse.isFull()) {
        (grip == 1 ? result.startParam : result.endParam) = ellipse.paramTowards(to);
        return result.isFull() ? ellipse : result;
    }
    if (grip == 1 || grip == 3) {
        const double minor = ellipse.minorRadius();
        result.majorAxis = grip == 1 ? to - ellipse.center : ellipse.center - to;
        result.ratio = minor / reach;
    } else {
        result.ratio = reach / ellipse.majorRadius();
    }
    return result.normalized();
}

} // namespace

EntityGeometry translateGeometry(
    const EntityGeometry& geom,
    const geometry::Vec2& delta
) noexcept {
    return std::visit(
        [&](const auto& item) -> EntityGeometry {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geometry::LineSegment>) {
                return geometry::LineSegment{item.start + delta, item.end + delta};
            } else if constexpr (std::is_same_v<T, geometry::Circle>) {
                return geometry::Circle{item.center + delta, item.radius};
            } else if constexpr (std::is_same_v<T, geometry::Arc>) {
                return geometry::Arc{item.center + delta, item.radius, item.startAngle, item.endAngle};
            } else if constexpr (std::is_same_v<T, geometry::Point>) {
                return geometry::Point{item.position + delta};
            } else if constexpr (std::is_same_v<T, geometry::Spline>) {
                return item.transformed([&](const geometry::Vec2& p) { return p + delta; });
            } else if constexpr (std::is_same_v<T, geometry::ConstructionLine>) {
                return geometry::ConstructionLine{item.base + delta, item.direction, item.ray};
            } else if constexpr (std::is_same_v<T, geometry::Ellipse>) {
                auto result = item;
                result.center += delta;
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Region>) {
                return item.withPointsMoved([&](const geometry::Vec2& p) { return p + delta; });
            } else if constexpr (std::is_same_v<T, geometry::Hatch>) {
                return withLoopsMoved(item, [&](const geometry::Vec2& p) { return p + delta; });
            } else if constexpr (std::is_same_v<T, geometry::Table>) {
                auto result = item;
                result.position += delta;
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Leader>) {
                return item.withPointsMoved([&](const geometry::Vec2& p) { return p + delta; });
            } else if constexpr (std::is_same_v<T, geometry::Dimension>) {
                return withPointsMoved(item, [&](const geometry::Vec2& p) { return p + delta; });
            } else if constexpr (std::is_same_v<T, geometry::Text>) {
                auto result = item;
                result.position += delta;
                return result;
            } else if constexpr (std::is_same_v<T, Insert>) {
                auto result = item;
                result.position += delta;
                return result;
            } else if constexpr (std::is_same_v<T, Multiline>) {
                return item.withPointsMoved([&](const geometry::Vec2& p) { return p + delta; });
            } else if constexpr (std::is_same_v<T, RasterImage>) {
                return item.withPointsMoved([&](const geometry::Vec2& p) { return p + delta; });
            } else if constexpr (std::is_same_v<T, SheetView>) {
                auto result = item;
                result.center += delta;
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Polyline>) {
                geometry::Polyline result = item;
                for (auto& v : result.vertices) {
                    v.position += delta;
                }
                return result;
            }
        },
        geom
    );
}

EntityGeometry rotateGeometry(
    const EntityGeometry& geom,
    const geometry::Vec2& basePoint,
    geometry::Angle deltaAngle
) noexcept {
    return std::visit(
        [&](const auto& item) -> EntityGeometry {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geometry::LineSegment>) {
                return geometry::LineSegment{
                    item.start.rotatedAround(basePoint, deltaAngle),
                    item.end.rotatedAround(basePoint, deltaAngle)
                };
            } else if constexpr (std::is_same_v<T, geometry::Circle>) {
                return geometry::Circle{
                    item.center.rotatedAround(basePoint, deltaAngle),
                    item.radius
                };
            } else if constexpr (std::is_same_v<T, geometry::Arc>) {
                return geometry::Arc{
                    item.center.rotatedAround(basePoint, deltaAngle),
                    item.radius,
                    (item.startAngle + deltaAngle).normalizedTwoPi(),
                    (item.endAngle + deltaAngle).normalizedTwoPi()
                };
            } else if constexpr (std::is_same_v<T, geometry::Point>) {
                return geometry::Point{item.position.rotatedAround(basePoint, deltaAngle)};
            } else if constexpr (std::is_same_v<T, geometry::Spline>) {
                return item.transformed([&](const geometry::Vec2& p) { return p.rotatedAround(basePoint, deltaAngle); });
            } else if constexpr (std::is_same_v<T, geometry::ConstructionLine>) {
                return geometry::ConstructionLine{
                    item.base.rotatedAround(basePoint, deltaAngle), item.direction.rotated(deltaAngle), item.ray
                };
            } else if constexpr (std::is_same_v<T, geometry::Ellipse>) {
                auto result = item;
                result.center = item.center.rotatedAround(basePoint, deltaAngle);
                result.majorAxis = item.majorAxis.rotated(deltaAngle);
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Region>) {
                return item.withPointsMoved([&](const geometry::Vec2& p) { return p.rotatedAround(basePoint, deltaAngle); });
            } else if constexpr (std::is_same_v<T, geometry::Hatch>) {
                auto result = withLoopsMoved(item, [&](const geometry::Vec2& p) {
                    return p.rotatedAround(basePoint, deltaAngle);
                });
                result.rotation = (item.rotation + deltaAngle).normalizedTwoPi();
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Table>) {
                auto result = item;
                result.position = item.position.rotatedAround(basePoint, deltaAngle);
                result.rotation = (item.rotation + deltaAngle).normalizedTwoPi();
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Leader>) {
                auto result = item.withPointsMoved([&](const geometry::Vec2& p) { return p.rotatedAround(basePoint, deltaAngle); });
                result.rotation = (item.rotation + deltaAngle).normalizedTwoPi();
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Dimension>) {
                auto result = withPointsMoved(item, [&](const geometry::Vec2& p) {
                    return p.rotatedAround(basePoint, deltaAngle);
                });
                result.rotation = (item.rotation + deltaAngle).normalizedTwoPi();
                if (result.textAngle) {
                    result.textAngle = (*item.textAngle + deltaAngle).normalizedTwoPi();
                }
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Text>) {
                auto result = item;
                result.position = item.position.rotatedAround(basePoint, deltaAngle);
                result.rotation = (item.rotation + deltaAngle).normalizedTwoPi();
                return result;
            } else if constexpr (std::is_same_v<T, Insert>) {
                auto result = item;
                result.position = item.position.rotatedAround(basePoint, deltaAngle);
                result.rotation = (item.rotation + deltaAngle).normalizedTwoPi();
                return result;
            } else if constexpr (std::is_same_v<T, Multiline>) {
                return item.withPointsMoved([&](const geometry::Vec2& p) { return p.rotatedAround(basePoint, deltaAngle); });
            } else if constexpr (std::is_same_v<T, RasterImage>) {
                return item.withPointsMoved([&](const geometry::Vec2& p) { return p.rotatedAround(basePoint, deltaAngle); });
            } else if constexpr (std::is_same_v<T, SheetView>) {
                auto result = item;
                result.center = item.center.rotatedAround(basePoint, deltaAngle);
                result.turnFrame([&](const geometry::Vec2& p) { return p.rotated(deltaAngle); });
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Polyline>) {
                geometry::Polyline result = item;
                for (auto& v : result.vertices) {
                    v.position = v.position.rotatedAround(basePoint, deltaAngle);
                }
                return result;
            }
        },
        geom
    );
}

EntityGeometry scaleGeometry(
    const EntityGeometry& geom,
    const geometry::Vec2& basePoint,
    double factor
) noexcept {
    const double safeFactor = std::max(std::abs(factor), 1e-6);
    auto scalePt = [&](const geometry::Vec2& pt) {
        return basePoint + (pt - basePoint) * safeFactor;
    };

    return std::visit(
        [&](const auto& item) -> EntityGeometry {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geometry::LineSegment>) {
                return geometry::LineSegment{scalePt(item.start), scalePt(item.end)};
            } else if constexpr (std::is_same_v<T, geometry::Circle>) {
                return geometry::Circle{scalePt(item.center), item.radius * safeFactor};
            } else if constexpr (std::is_same_v<T, geometry::Arc>) {
                return geometry::Arc{
                    scalePt(item.center),
                    item.radius * safeFactor,
                    item.startAngle,
                    item.endAngle
                };
            } else if constexpr (std::is_same_v<T, geometry::Point>) {
                return geometry::Point{scalePt(item.position)};
            } else if constexpr (std::is_same_v<T, geometry::Spline>) {
                return item.transformed(scalePt);
            } else if constexpr (std::is_same_v<T, geometry::ConstructionLine>) {
                return geometry::ConstructionLine{scalePt(item.base), item.direction, item.ray};
            } else if constexpr (std::is_same_v<T, geometry::Ellipse>) {
                auto result = item;
                result.center = scalePt(item.center);
                result.majorAxis = item.majorAxis * safeFactor;
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Region>) {
                return item.withPointsMoved(scalePt);
            } else if constexpr (std::is_same_v<T, geometry::Hatch>) {
                auto result = withLoopsMoved(item, scalePt);
                result.scale *= safeFactor;
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Table>) {
                auto result = item;
                result.position = scalePt(item.position);
                result.scale *= safeFactor;
                for (auto* sizes : {&result.columns, &result.rows}) {
                    std::ranges::for_each(*sizes, [&](double& size) { size *= safeFactor; });
                }
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Leader>) {
                return item.withPointsMoved(scalePt); // like a dimension it keeps the sizes of the style
            } else if constexpr (std::is_same_v<T, geometry::Dimension>) {
                // The measure grows; arrows and text keep the size of the style.
                auto result = withPointsMoved(item, scalePt);
                if (result.textShift) {
                    *result.textShift *= safeFactor;
                }
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Text>) {
                auto result = item;
                result.position = scalePt(item.position);
                result.height = item.height * safeFactor;
                result.columnWidth = item.columnWidth * safeFactor;
                return result;
            } else if constexpr (std::is_same_v<T, Insert>) {
                auto result = item;
                result.position = scalePt(item.position);
                result.scaleX *= safeFactor;
                result.scaleY *= safeFactor;
                return result;
            } else if constexpr (std::is_same_v<T, Multiline>) {
                return item.scaled(scalePt, safeFactor);
            } else if constexpr (std::is_same_v<T, RasterImage>) {
                return item.withPointsMoved(scalePt);
            } else if constexpr (std::is_same_v<T, SheetView>) {
                auto result = item;
                result.center = scalePt(item.center);
                result.resize(item.width * safeFactor, item.height * safeFactor);
                result.scale *= safeFactor;
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Polyline>) {
                geometry::Polyline result = item;
                for (auto& v : result.vertices) {
                    v.position = scalePt(v.position);
                    v.startWidth *= safeFactor;
                    v.endWidth *= safeFactor;
                }
                return result;
            }
        },
        geom
    );
}

EntityGeometry mirrorGeometry(
    const EntityGeometry& geom,
    const geometry::Vec2& axisP1,
    const geometry::Vec2& axisP2
) noexcept {
    if (geometry::areClose(axisP1, axisP2)) {
        return geom;
    }

    return std::visit(
        [&](const auto& item) -> EntityGeometry {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geometry::LineSegment>) {
                return geometry::LineSegment{
                    reflectPointAcrossLine(item.start, axisP1, axisP2),
                    reflectPointAcrossLine(item.end, axisP1, axisP2)
                };
            } else if constexpr (std::is_same_v<T, geometry::Circle>) {
                return geometry::Circle{
                    reflectPointAcrossLine(item.center, axisP1, axisP2),
                    item.radius
                };
            } else if constexpr (std::is_same_v<T, geometry::Arc>) {
                const auto pStart = reflectPointAcrossLine(item.startPoint(), axisP1, axisP2);
                const auto pMid = reflectPointAcrossLine(item.midPoint(), axisP1, axisP2);
                const auto pEnd = reflectPointAcrossLine(item.endPoint(), axisP1, axisP2);
                if (auto mirroredArc = geometry::Arc::fromThreePoints(pStart, pMid, pEnd)) {
                    return *mirroredArc;
                }
                return item;
            } else if constexpr (std::is_same_v<T, geometry::Point>) {
                return geometry::Point{reflectPointAcrossLine(item.position, axisP1, axisP2)};
            } else if constexpr (std::is_same_v<T, geometry::Spline>) {
                return item.transformed([&](const geometry::Vec2& p) {
                    return reflectPointAcrossLine(p, axisP1, axisP2);
                });
            } else if constexpr (std::is_same_v<T, geometry::ConstructionLine>) {
                const auto base = reflectPointAcrossLine(item.base, axisP1, axisP2);
                const auto ahead = reflectPointAcrossLine(item.pointAt(1.0), axisP1, axisP2);
                return geometry::ConstructionLine{base, (ahead - base).normalized(), item.ray};
            } else if constexpr (std::is_same_v<T, geometry::Ellipse>) {
                auto result = item;
                result.center = reflectPointAcrossLine(item.center, axisP1, axisP2);
                result.majorAxis =
                    reflectPointAcrossLine(item.center + item.majorAxis, axisP1, axisP2) - result.center;
                if (!item.isFull()) {
                    // The mirror reverses the direction: t becomes -t.
                    result.startParam = geometry::Angle::fromRadians(-item.endParam.radians()).normalizedTwoPi();
                    result.endParam = geometry::Angle::fromRadians(-item.startParam.radians()).normalizedTwoPi();
                }
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Region>) {
                auto result = item.withPointsMoved([&](const geometry::Vec2& p) {
                    return reflectPointAcrossLine(p, axisP1, axisP2);
                });
                for (auto& loop : result.loops) {
                    for (auto& v : loop.vertices) {
                        v.bulge = -v.bulge;
                    }
                }
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Hatch>) {
                // The outline turns over, the pattern does not (MIRRHATCH = 0).
                auto result = withLoopsMoved(item, [&](const geometry::Vec2& p) {
                    return reflectPointAcrossLine(p, axisP1, axisP2);
                });
                for (auto& loop : result.loops) {
                    for (auto& v : loop.vertices) {
                        v.bulge = -v.bulge;
                    }
                }
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Table>) {
                // The mirrored frame holds the same, readable table.
                const auto corners = item.corners();
                std::vector<geometry::Vec2> frame;
                for (const auto& corner : corners) {
                    frame.push_back(reflectPointAcrossLine(corner, axisP1, axisP2));
                }
                auto result = item;
                const auto along = (frame[1] - frame[0]).angle();
                const auto readable = geometry::readableAngle(along);
                const bool kept = geometry::isZero((readable - along).normalizedSymmetric().radians());
                // The frame is clockwise now: its lower side becomes the upper one,
                // or its right side the left one.
                result.position = kept ? frame[0] : frame[2];
                result.rotation = readable.normalizedTwoPi();
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Leader>) {
                const auto reflect = [&](const geometry::Vec2& p) { return reflectPointAcrossLine(p, axisP1, axisP2); };
                auto result = item.withPointsMoved(reflect);
                const auto along = reflect(geometry::Vec2::fromPolar(1.0, item.rotation)) - reflect({});
                result.rotation = geometry::readableAngle(along.angle()).normalizedTwoPi();
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Dimension>) {
                const auto reflect = [&](const geometry::Vec2& p) {
                    return reflectPointAcrossLine(p, axisP1, axisP2);
                };
                auto result = withPointsMoved(item, reflect);
                const auto turned = [&](geometry::Angle angle) {
                    return geometry::readableAngle((reflect(geometry::Vec2::fromPolar(1.0, angle)) - reflect({})).angle()).normalizedTwoPi();
                };
                result.rotation = turned(item.rotation);
                if (result.textAngle) {
                    result.textAngle = turned(*item.textAngle);
                }
                if (item.slant.radians() != 0.0) {
                    result.slant = geometry::Angle::fromRadians(std::numbers::pi) - item.slant;
                }
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Text>) {
                return mirrorText(item, axisP1, axisP2);
            } else if constexpr (std::is_same_v<T, Insert>) {
                // Mirroring is turning by twice the axis angle after a flip of y.
                auto result = item;
                result.position = reflectPointAcrossLine(item.position, axisP1, axisP2);
                const auto axis = (axisP2 - axisP1).angle();
                result.rotation = (axis + axis - item.rotation).normalizedTwoPi();
                result.scaleY = -item.scaleY;
                return result;
            } else if constexpr (std::is_same_v<T, Multiline>) {
                auto result = item.withPointsMoved([&](const geometry::Vec2& p) { return reflectPointAcrossLine(p, axisP1, axisP2); });
                result.scale = -item.scale; // left and right swap
                return result;
            } else if constexpr (std::is_same_v<T, RasterImage>) {
                return item.withPointsMoved([&](const geometry::Vec2& p) { return reflectPointAcrossLine(p, axisP1, axisP2); });
            } else if constexpr (std::is_same_v<T, SheetView>) {
                auto result = item; // the view itself stays readable
                result.center = reflectPointAcrossLine(item.center, axisP1, axisP2);
                result.turnFrame([&](const geometry::Vec2& p) { return reflectPointAcrossLine(p, {}, axisP2 - axisP1); });
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Polyline>) {
                geometry::Polyline result = item;
                for (auto& v : result.vertices) {
                    v.position = reflectPointAcrossLine(v.position, axisP1, axisP2);
                    v.bulge = -v.bulge;
                }
                return result;
            }
        },
        geom
    );
}

std::optional<EntityGeometry> offsetGeometry(
    const EntityGeometry& geom,
    double distance,
    const geometry::Vec2& sidePoint
) noexcept {
    const double d = std::abs(distance);
    if (d <= geometry::kDefaultEps) {
        return std::nullopt;
    }

    return std::visit(
        [&](const auto& item) -> std::optional<EntityGeometry> {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geometry::LineSegment>) {
                const auto dir = item.direction();
                if (geometry::isZero(dir.lengthSquared())) {
                    return std::nullopt;
                }
                const auto normal = dir.perpCcw();
                const double sign = ((sidePoint - item.start).dot(normal) >= 0.0) ? 1.0 : -1.0;
                const auto shift = normal * (sign * d);
                return EntityGeometry{geometry::LineSegment{item.start + shift, item.end + shift}};
            } else if constexpr (std::is_same_v<T, geometry::ConstructionLine>) {
                auto result = item;
                const auto normal = item.direction.perpCcw();
                result.base += normal * ((sidePoint - item.base).dot(normal) >= 0.0 ? d : -d);
                return EntityGeometry{result};
            } else if constexpr (std::is_same_v<T, geometry::Circle>) {
                const double distToCenter = item.center.distanceTo(sidePoint);
                const double newRadius = (distToCenter >= item.radius)
                    ? (item.radius + d)
                    : (item.radius - d);
                if (newRadius <= geometry::kDefaultEps) {
                    return std::nullopt;
                }
                return EntityGeometry{geometry::Circle{item.center, newRadius}};
            } else if constexpr (std::is_same_v<T, geometry::Arc>) {
                const double distToCenter = item.center.distanceTo(sidePoint);
                const double newRadius = (distToCenter >= item.radius)
                    ? (item.radius + d)
                    : (item.radius - d);
                if (newRadius <= geometry::kDefaultEps) {
                    return std::nullopt;
                }
                return EntityGeometry{geometry::Arc{item.center, newRadius, item.startAngle, item.endAngle}};
            } else if constexpr (std::is_same_v<T, geometry::Point> || std::is_same_v<T, geometry::Text> ||
                                 std::is_same_v<T, geometry::Dimension> ||
                                 std::is_same_v<T, geometry::Leader> ||
                                 std::is_same_v<T, geometry::Table> ||
                                 std::is_same_v<T, geometry::Hatch> ||
                                 std::is_same_v<T, geometry::Region> ||
                                 std::is_same_v<T, geometry::Spline> ||
                                 std::is_same_v<T, geometry::Polyline> ||
                                 std::is_same_v<T, geometry::Ellipse> ||
                                 std::is_same_v<T, Insert> || std::is_same_v<T, SheetView> ||
                                 std::is_same_v<T, RasterImage> || std::is_same_v<T, Multiline>) {
                // Polylines may fall into parts, and a curve parallel to an ellipse or
                // a spline is not one: see offsetObject().
                return std::nullopt;
            }
        },
        geom
    );
}

std::vector<EntityGeometry> explodeGeometry(const EntityGeometry& geom) {
    std::vector<EntityGeometry> parts;
    if (const auto* hatch = std::get_if<geometry::Hatch>(&geom)) {
        // A solid fill has no lines, a dense one too many to be worth it.
        constexpr std::size_t kMostLines = 20'000;
        if (const auto lines = hatch->patternLines(kMostLines)) {
            for (const auto& line : *lines) {
                if (geometry::areClose(line.start, line.end)) {
                    parts.emplace_back(geometry::Point{line.start});
                } else {
                    parts.emplace_back(line);
                }
            }
        }
        return parts;
    }
    if (const auto* region = std::get_if<geometry::Region>(&geom)) {
        parts.assign(region->loops.begin(), region->loops.end());
        return parts;
    }
    if (const auto* dimension = std::get_if<geometry::Dimension>(&geom)) {
        return piecesOf(dimension->parts());
    }
    if (const auto* table = std::get_if<geometry::Table>(&geom)) {
        auto drawn = table->parts();
        parts.assign(drawn.lines.begin(), drawn.lines.end());
        parts.insert(parts.end(), drawn.texts.begin(), drawn.texts.end());
        return parts;
    }
    if (const auto* leader = std::get_if<geometry::Leader>(&geom)) {
        return piecesOf(leader->parts());
    }
    if (const auto* multiline = std::get_if<Multiline>(&geom)) {
        for (const auto pieces = multiline->pieces(); const auto& piece : pieces.lines) {
            std::visit([&](const auto& shape) { parts.emplace_back(shape); }, piece.shape);
        }
        return parts;
    }
    if (const auto* poly = std::get_if<geometry::Polyline>(&geom)) {
        const std::size_t n = poly->vertices.size();
        const std::size_t segCount = poly->segmentCount();
        parts.reserve(segCount);
        for (std::size_t i = 0; i < segCount; ++i) {
            const auto& v1 = poly->vertices[i];
            const auto& v2 = poly->vertices[(i + 1) % n];
            if (auto arcOpt = geometry::bulgeToArc(v1.position, v2.position, v1.bulge)) {
                parts.emplace_back(*arcOpt);
            } else if (!geometry::areClose(v1.position, v2.position)) {
                parts.emplace_back(geometry::LineSegment{v1.position, v2.position});
            }
        }
    }
    return parts;
}

/// How far from the base of a construction line the grips that turn it are.
constexpr double kDirectionGrip = 50.0;

std::vector<geometry::Vec2> computeGripPoints(const EntityGeometry& geom) {
    return std::visit(
        [](const auto& item) -> std::vector<geometry::Vec2> {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geometry::LineSegment>) {
                return {item.start, item.midpoint(), item.end};
            } else if constexpr (std::is_same_v<T, geometry::Circle>) {
                const auto quads = item.quadrantPoints();
                return {item.center, quads[0], quads[1], quads[2], quads[3]};
            } else if constexpr (std::is_same_v<T, geometry::Arc>) {
                return {item.center, item.startPoint(), item.midPoint(), item.endPoint()};
            } else if constexpr (std::is_same_v<T, geometry::Point>) {
                return {item.position};
            } else if constexpr (std::is_same_v<T, geometry::Spline>) {
                return item.gripPoints();
            } else if constexpr (std::is_same_v<T, geometry::ConstructionLine>) {
                std::vector<geometry::Vec2> grips{item.base, item.pointAt(kDirectionGrip)};
                if (!item.ray) {
                    grips.push_back(item.pointAt(-kDirectionGrip));
                }
                return grips;
            } else if constexpr (std::is_same_v<T, geometry::Ellipse>) {
                if (!item.isFull()) {
                    return {item.center, item.startPoint(), item.endPoint()};
                }
                const auto ends = item.axisEnds();
                return {item.center, ends[0], ends[1], ends[2], ends[3]};
            } else if constexpr (std::is_same_v<T, geometry::Hatch> || std::is_same_v<T, geometry::Region>) {
                return item.gripPoints();
            } else if constexpr (std::is_same_v<T, geometry::Table>) {
                return item.gripPoints();
            } else if constexpr (std::is_same_v<T, geometry::Leader>) {
                return item.gripPoints();
            } else if constexpr (std::is_same_v<T, geometry::Dimension>) {
                return item.gripPoints();
            } else if constexpr (std::is_same_v<T, Insert>) {
                std::vector<geometry::Vec2> grips{item.position};
                for (const auto& grip : blockGrips(item)) {
                    grips.push_back(grip.position);
                }
                return grips;
            } else if constexpr (std::is_same_v<T, geometry::Text>) {
                return {item.position};
            } else if constexpr (std::is_same_v<T, Multiline>) {
                return item.gripPoints();
            } else if constexpr (std::is_same_v<T, RasterImage>) {
                return item.gripPoints();
            } else if constexpr (std::is_same_v<T, SheetView>) {
                return item.gripPoints();
            } else if constexpr (std::is_same_v<T, geometry::Polyline>) {
                std::vector<geometry::Vec2> grips;
                const std::size_t n = item.vertices.size();
                const std::size_t segCount = item.segmentCount();
                grips.reserve(n + segCount);
                for (const auto& v : item.vertices) {
                    grips.push_back(v.position);
                }
                for (std::size_t i = 0; i < segCount; ++i) {
                    const auto& v1 = item.vertices[i];
                    const auto& v2 = item.vertices[(i + 1) % n];
                    if (auto arcOpt = geometry::bulgeToArc(v1.position, v2.position, v1.bulge)) {
                        grips.push_back(arcOpt->midPoint());
                    } else {
                        grips.push_back(geometry::midpoint(v1.position, v2.position));
                    }
                }
                return grips;
            }
        },
        geom
    );
}

GripReference gripReference(const EntityGeometry& geom, std::size_t gripIndex, const geometry::Vec2& at) {
    if (const auto* line = std::get_if<geometry::LineSegment>(&geom); line != nullptr && gripIndex != 1) {
        return {gripIndex == 0 ? line->end : line->start};
    }
    if (const auto* circle = std::get_if<geometry::Circle>(&geom); circle != nullptr && gripIndex > 0) {
        return {circle->center, true};
    }
    if (const auto* line = std::get_if<geometry::Polyline>(&geom); line != nullptr && gripIndex < line->vertices.size()) {
        const std::size_t count = line->vertices.size();
        const bool isFirst = gripIndex == 0 && !line->closed;
        const std::size_t other = isFirst ? 1 : (gripIndex + count - 1) % count;
        if (count > 1 && geometry::isZero(line->vertices[isFirst ? 0 : other].bulge)) {
            return {line->vertices[other].position};
        }
    }
    return {at};
}

EntityGeometry applyGripMove(
    const EntityGeometry& geom,
    std::size_t gripIndex,
    const geometry::Vec2& newPos
) {
    return std::visit(
        [&](const auto& item) -> EntityGeometry {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geometry::LineSegment>) {
                if (gripIndex == 0) {
                    return geometry::LineSegment{newPos, item.end};
                }
                if (gripIndex == 1) {
                    const auto delta = newPos - item.midpoint();
                    return geometry::LineSegment{item.start + delta, item.end + delta};
                }
                if (gripIndex == 2) {
                    return geometry::LineSegment{item.start, newPos};
                }
                return item;
            } else if constexpr (std::is_same_v<T, geometry::Circle>) {
                if (gripIndex == 0) {
                    return geometry::Circle{newPos, item.radius};
                }
                const double newR = item.center.distanceTo(newPos);
                if (newR > geometry::kDefaultEps) {
                    return geometry::Circle{item.center, newR};
                }
                return item;
            } else if constexpr (std::is_same_v<T, geometry::Arc>) {
                if (gripIndex == 0) {
                    const auto delta = newPos - item.center;
                    return geometry::Arc{item.center + delta, item.radius, item.startAngle, item.endAngle};
                }
                auto p1 = item.startPoint();
                auto p2 = item.midPoint();
                auto p3 = item.endPoint();
                if (gripIndex == 1) {
                    p1 = newPos;
                } else if (gripIndex == 2) {
                    p2 = newPos;
                } else if (gripIndex == 3) {
                    p3 = newPos;
                }
                if (auto updated = geometry::Arc::fromThreePoints(p1, p2, p3)) {
                    return *updated;
                }
                return item;
            } else if constexpr (std::is_same_v<T, geometry::Point>) {
                return geometry::Point{newPos};
            } else if constexpr (std::is_same_v<T, geometry::Spline>) {
                return item.withGripMoved(gripIndex, newPos);
            } else if constexpr (std::is_same_v<T, geometry::ConstructionLine>) {
                auto result = item;
                if (gripIndex == 0) {
                    result.base = newPos;
                } else if (const auto turned = geometry::ConstructionLine::through(item.base, newPos)) {
                    result.direction = gripIndex == 1 ? turned->direction : -turned->direction;
                }
                return result;
            } else if constexpr (std::is_same_v<T, geometry::Ellipse>) {
                return moveEllipseGrip(item, gripIndex, newPos);
            } else if constexpr (std::is_same_v<T, geometry::Hatch> || std::is_same_v<T, geometry::Region>) {
                return item.withGripMoved(gripIndex, newPos);
            } else if constexpr (std::is_same_v<T, geometry::Table>) {
                return item.withGripMoved(gripIndex, newPos);
            } else if constexpr (std::is_same_v<T, geometry::Leader>) {
                return item.withGripMoved(gripIndex, newPos);
            } else if constexpr (std::is_same_v<T, geometry::Dimension>) {
                return item.withGripMoved(gripIndex, newPos);
            } else if constexpr (std::is_same_v<T, geometry::Text> || std::is_same_v<T, Insert>) {
                if constexpr (std::is_same_v<T, Insert>) {
                    if (gripIndex > 0) {
                        return withGripPulled(item, gripIndex - 1, newPos);
                    }
                }
                auto result = item;
                result.position = newPos;
                return result;
            } else if constexpr (std::is_same_v<T, Multiline>) {
                return item.withGripMoved(gripIndex, newPos);
            } else if constexpr (std::is_same_v<T, RasterImage>) {
                return item.withGripMoved(gripIndex, newPos);
            } else if constexpr (std::is_same_v<T, SheetView>) {
                return item.withGripMoved(gripIndex, newPos);
            } else if constexpr (std::is_same_v<T, geometry::Polyline>) {
                geometry::Polyline result = item;
                const std::size_t n = result.vertices.size();
                if (gripIndex < n) {
                    result.vertices[gripIndex].position = newPos;
                } else {
                    const std::size_t segIdx = gripIndex - n;
                    if (segIdx < result.segmentCount()) {
                        const std::size_t i1 = segIdx;
                        const std::size_t i2 = (segIdx + 1) % n;
                        const auto mid = geometry::midpoint(
                            result.vertices[i1].position,
                            result.vertices[i2].position
                        );
                        const auto delta = newPos - mid;
                        result.vertices[i1].position += delta;
                        result.vertices[i2].position += delta;
                    }
                }
                return result;
            }
        },
        geom
    );
}

bool isGeometryInsideWindow(
    const EntityGeometry& geom,
    const geometry::BoundingBox& box
) noexcept {
    if (!box.isValid()) {
        return false;
    }
    if (const auto* insert = std::get_if<Insert>(&geom); insert != nullptr && insert->block && insert->block->endless) {
        return false;
    }
    const auto entityBox = std::visit(
        [](const auto& item) { return item.boundingBox(); },
        geom
    );
    return entityBox.isValid() && box.containsBox(entityBox);
}

bool doesGeometryCrossOrInsideBox(
    const EntityGeometry& geom,
    const geometry::BoundingBox& box
) noexcept {
    if (!box.isValid()) {
        return false;
    }
    if (isGeometryInsideWindow(geom, box)) {
        return true;
    }

    return std::visit(
        [&](const auto& item) -> bool {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geometry::LineSegment>) {
                return segmentCrossesOrInsideBox(item, box);
            } else if constexpr (std::is_same_v<T, geometry::Circle>) {
                if (!box.intersects(item.boundingBox())) {
                    return false;
                }
                for (const auto& q : item.quadrantPoints()) {
                    if (box.contains(q)) {
                        return true;
                    }
                }
                const geometry::Vec2 c00{box.min.x, box.min.y};
                const geometry::Vec2 c10{box.max.x, box.min.y};
                const geometry::Vec2 c11{box.max.x, box.max.y};
                const geometry::Vec2 c01{box.min.x, box.max.y};
                const std::array<geometry::LineSegment, 4> edges{
                    geometry::LineSegment{c00, c10},
                    geometry::LineSegment{c10, c11},
                    geometry::LineSegment{c11, c01},
                    geometry::LineSegment{c01, c00}
                };
                for (const auto& edge : edges) {
                    if (!geometry::intersectSegmentCircle(edge, item).empty()) {
                        return true;
                    }
                }
                return false;
            } else if constexpr (std::is_same_v<T, geometry::Arc>) {
                return arcCrossesOrInsideBox(item, box);
            } else if constexpr (std::is_same_v<T, geometry::Point>) {
                return false; // a point is either inside the window or not
            } else if constexpr (std::is_same_v<T, geometry::Spline>) {
                const auto extents = item.boundingBox();
                const double tolerance = 1e-4 * std::max(extents.width(), extents.height());
                return box.intersects(extents) && chainCrossesBox(item.flattened(tolerance), box);
            } else if constexpr (std::is_same_v<T, geometry::ConstructionLine>) {
                return item.within(box).has_value();
            } else if constexpr (std::is_same_v<T, geometry::Ellipse>) {
                return box.intersects(item.boundingBox()) && chainCrossesBox(item.flattened(96), box);
            } else if constexpr (std::is_same_v<T, geometry::Region>) {
                return std::ranges::any_of(item.loops, [&](const auto& loop) { return doesGeometryCrossOrInsideBox(loop, box); });
            } else if constexpr (std::is_same_v<T, geometry::Hatch>) {
                return item.contains(box.center()) || std::ranges::any_of(item.loops, [&](const auto& loop) {
                    return doesGeometryCrossOrInsideBox(loop, box);
                });
            } else if constexpr (std::is_same_v<T, geometry::Table>) {
                const auto parts = item.parts();
                return std::ranges::any_of(parts.lines, [&](const auto& l) { return segmentCrossesOrInsideBox(l, box); })
                    || std::ranges::any_of(parts.texts, [&](const auto& t) { return textCrossesBox(t, box); });
            } else if constexpr (std::is_same_v<T, geometry::Dimension> || std::is_same_v<T, geometry::Leader>) {
                const auto parts = item.parts();
                return textCrossesBox(parts.text, box)
                    || std::ranges::any_of(parts.lines, [&](const auto& l) { return segmentCrossesOrInsideBox(l, box); })
                    || std::ranges::any_of(parts.arcs, [&](const auto& a) { return arcCrossesOrInsideBox(a, box); });
            } else if constexpr (std::is_same_v<T, geometry::Text>) {
                return textCrossesBox(item, box);
            } else if constexpr (std::is_same_v<T, Insert>) {
                Entity whole;
                whole.geometry = item;
                return box.intersects(searchBounds(geom)) && (!item.isClipped() || geometry::outlineTouchesBox(item.clipOutline(), box))
                    && std::ranges::any_of(partsNear(whole, box), [&](const Entity& part) {
                           return doesGeometryCrossOrInsideBox(part.geometry, box);
                       });
            } else if constexpr (std::is_same_v<T, Multiline>) {
                return std::ranges::any_of(item.pieces().lines, [&](const auto& piece) {
                    return std::visit([&](const auto& shape) { return doesGeometryCrossOrInsideBox(shape, box); }, piece.shape);
                });
            } else if constexpr (std::is_same_v<T, RasterImage>) {
                return doesGeometryCrossOrInsideBox(item.frame(), box);
            } else if constexpr (std::is_same_v<T, SheetView>) {
                return doesGeometryCrossOrInsideBox(item.outline(), box);
            } else if constexpr (std::is_same_v<T, geometry::Polyline>) {
                if (!box.intersects(item.boundingBox())) {
                    return false;
                }
                if (geometry::isWide(item)) {
                    const double error = 1e-3 * std::max(box.width(), box.height());
                    const auto touches = [&](const auto& outline) { return geometry::outlineTouchesBox(outline, box); };
                    if (std::ranges::any_of(geometry::wideOutlines(item, std::max(error, geometry::kDefaultEps)), touches)) {
                        return true;
                    }
                }
                const std::size_t n = item.vertices.size();
                const std::size_t segCount = item.segmentCount();
                for (std::size_t i = 0; i < segCount; ++i) {
                    const auto& v1 = item.vertices[i];
                    const auto& v2 = item.vertices[(i + 1) % n];
                    if (auto arcOpt = geometry::bulgeToArc(v1.position, v2.position, v1.bulge)) {
                        if (arcCrossesOrInsideBox(*arcOpt, box)) {
                            return true;
                        }
                    } else if (segmentCrossesOrInsideBox(
                                   geometry::LineSegment{v1.position, v2.position}, box)) {
                        return true;
                    }
                }
                return false;
            }
        },
        geom
    );
}

geometry::BoundingBox searchBounds(const EntityGeometry& geom) noexcept {
    return std::visit(
        [](const auto& item) {
            auto box = item.boundingBox();
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geometry::ConstructionLine>) {
                return item.reach();
            }
            if constexpr (std::is_same_v<T, geometry::Arc> || std::is_same_v<T, geometry::Ellipse>) {
                box.expandToInclude(item.center);
            }
            if constexpr (std::is_same_v<T, Insert>) {
                if (item.block && item.block->endless) {
                    constexpr double kFar = std::numeric_limits<double>::infinity();
                    return geometry::BoundingBox{{-kFar, -kFar}, {kFar, kFar}};
                }
                box.expandToInclude(item.position);
            }
            if constexpr (std::is_same_v<T, geometry::Dimension>) {
                for (const auto& p : item.definitionPoints()) {
                    box.expandToInclude(p);
                }
            }
            return box;
        },
        geom
    );
}

Document::Document() {
    const auto said = [](const char* english) { return std::string{text::shown(english)}; };
    linetypes_.push_back(Linetype{LinetypeId::continuous(), "Continuous", said("Continuous"), {}});
    // The metric patterns of AutoCAD (acadiso.lin), in millimetres.
    const auto hidden = defineLinetype("HIDDEN", said("Hidden __ __ __ __"), {6.35, -3.175});
    defineLinetype("HIDDEN2", said("Hidden (.5x) _ _ _ _ _"), {3.175, -1.5875});
    defineLinetype("DASHED", said("Long dash ____ ____"), {12.7, -6.35});
    const auto center = defineLinetype("CENTER", said("Center ____ _ ____ _"), {31.75, -6.35, 6.35, -6.35});
    defineLinetype("CENTER2", said("Center (.5x) ___ _ ___ _"), {19.05, -3.175, 3.175, -3.175});
    defineLinetype("PHANTOM", said("Phantom ____ _ _ ____"), {31.75, -6.35, 6.35, -6.35, 6.35, -6.35});
    defineLinetype("DASHDOT", said("Dash dot __ . __ ."), {12.7, -6.35, 0.0, -6.35});
    defineLinetype("DOT", said("Dot . . . . . ."), {0.0, -6.35});

    // Names for a new drawing; one that was saved keeps its own.
    const bool english = text::language() == text::Language::English;
    constexpr auto solid = LinetypeId::continuous();
    constexpr auto thin = Lineweight::standard();
    layers_ = {
        Layer{LayerId{1}, "0", ColorRgb{230, 235, 242, false}, true, false, false, solid, thin},
        Layer{LayerId{2}, english ? "Dimensions" : "Wymiary", ColorRgb{0, 210, 255, false}, true, false, false, solid, thin},
        Layer{LayerId{3}, english ? "Center" : "Osie", ColorRgb{255, 75, 75, false}, true, false, false, center, thin},
        Layer{LayerId{4}, english ? "Hidden" : "Ukryte", ColorRgb{255, 210, 50, false}, true, false, false, hidden, thin},
        Layer{LayerId{5}, english ? "Hatch" : "Kreskowanie", ColorRgb{70, 220, 100, false}, true, false, false, solid, thin},
    };
}

const std::string& Document::name() const noexcept {
    return name_;
}

void Document::setName(std::string newName) {
    name_ = std::move(newName);
}

const std::vector<Layer>& Document::layers() const noexcept {
    return layers_;
}

const Layer* Document::findLayer(LayerId id) const noexcept {
    const auto it = std::find_if(
        layers_.begin(),
        layers_.end(),
        [id](const Layer& l) { return l.id == id; }
    );
    return (it != layers_.end()) ? &(*it) : nullptr;
}

LayerId Document::activeLayerId() const noexcept {
    return activeLayerId_;
}

void Document::setActiveLayerId(LayerId id) noexcept {
    if (findLayer(id) != nullptr) {
        activeLayerId_ = id;
    }
}

const Layer* Document::findLayerByName(std::string_view name) const noexcept {
    const auto it = std::find_if(
        layers_.begin(),
        layers_.end(),
        [name](const Layer& l) { return l.name == name; }
    );
    return (it != layers_.end()) ? &(*it) : nullptr;
}

std::string Document::makeUniqueLayerName(std::string_view baseName) const {
    std::string base{baseName.empty() ? text::shown("Layer") : baseName};
    if (findLayerByName(base) == nullptr) {
        return base;
    }
    for (int i = 1; i < 100000; ++i) {
        std::string candidate = base + std::to_string(i);
        if (findLayerByName(candidate) == nullptr) {
            return candidate;
        }
    }
    return base + "_" + std::to_string(nextLayerId_);
}

LayerId Document::addLayer(std::string name, ColorRgb color) {
    ++revision_;
    const LayerId id{nextLayerId_++};
    color.byLayer = color.byBlock = false;
    layers_.push_back(Layer{id, makeUniqueLayerName(name), color});
    return id;
}

bool Document::updateLayer(const Layer& updated) {
    ++revision_;
    const auto it = std::find_if(
        layers_.begin(),
        layers_.end(),
        [&updated](const Layer& l) { return l.id == updated.id; }
    );
    if (it == layers_.end() || updated.name.empty()) {
        return false;
    }
    if (const Layer* sameName = findLayerByName(updated.name)) {
        if (sameName->id != updated.id) {
            return false;
        }
    }
    // Layer "0" cannot be renamed (AutoCAD rule)
    Layer copy = updated;
    if (it->id == LayerId{1}) {
        copy.name = it->name;
    }
    // Current layer cannot be frozen (AutoCAD rule)
    if (copy.id == activeLayerId_) {
        copy.frozen = false;
    }
    copy.color.byLayer = copy.color.byBlock = false;
    *it = std::move(copy);
    return true;
}

std::size_t Document::entityCountOnLayer(LayerId id) const noexcept {
    const auto on = [id](const std::vector<Entity>& entities) {
        return static_cast<std::size_t>(std::ranges::count(entities, id, &Entity::layerId));
    };
    std::size_t count = on(entities_);
    for (const auto& block : blocks_) {
        count += on(block->entities);
    }
    return count;
}

bool Document::canRemoveLayer(LayerId id) const noexcept {
    if (id == LayerId{1} || id == activeLayerId_ || findLayer(id) == nullptr) {
        return false;
    }
    return entityCountOnLayer(id) == 0;
}

bool Document::removeLayer(LayerId id) {
    ++revision_;
    if (!canRemoveLayer(id)) {
        return false;
    }
    std::erase_if(layers_, [id](const Layer& l) { return l.id == id; });
    return true;
}

const std::vector<LayerState>& Document::layerStates() const noexcept {
    return layerStates_;
}

void Document::setLayerStates(std::vector<LayerState> states) {
    ++revision_;
    layerStates_ = std::move(states);
    // A new layer must not get the number of a deleted one that a state knows.
    for (const auto& state : layerStates_) {
        for (const auto& layer : state.layers) {
            nextLayerId_ = std::max(nextLayerId_, layer.id.value + 1);
        }
    }
}

void Document::setDataSets(std::vector<DataSet> sets) {
    ++revision_;
    const auto keepValid = [](auto& named) {
        std::vector<std::string> names;
        std::erase_if(named, [&](const auto& one) {
            const bool wrong = !isValidDataName(one.name) || std::ranges::contains(names, one.name);
            names.push_back(one.name);
            return wrong;
        });
    };
    keepValid(sets);
    for (auto& set : sets) {
        keepValid(set.fields);
    }
    dataSets_ = std::move(sets);
}

void Document::setLayers(std::vector<Layer> newLayers, LayerId newActive) {
    ++revision_;
    if (newLayers.empty()) {
        return;
    }
    layers_ = std::move(newLayers);
    for (const auto& l : layers_) {
        if (l.id.value >= nextLayerId_) {
            nextLayerId_ = l.id.value + 1;
        }
    }
    activeLayerId_ = (findLayer(newActive) != nullptr) ? newActive : layers_.front().id;
}

ColorRgb Document::activeColor() const noexcept {
    return activeColor_;
}

void Document::setActiveColor(ColorRgb color) noexcept {
    activeColor_ = color;
}

ColorRgb Document::resolveEntityColor(const Entity& entity, std::span<const LayerLook> looks) const noexcept {
    if (!entity.color.byLayer) {
        return entity.color;
    }
    if (const auto* look = findLook(looks, entity.layerId); look != nullptr && look->color) {
        return *look->color;
    }
    if (const Layer* layer = findLayer(entity.layerId)) {
        return layer->color;
    }
    return ColorRgb{230, 235, 242, false};
}

const std::vector<Linetype>& Document::linetypes() const noexcept {
    return linetypes_;
}

const Linetype* Document::findLinetype(LinetypeId id) const noexcept {
    const auto it = std::ranges::lower_bound(linetypes_, id.value, {}, [](const Linetype& l) { return l.id.value; });
    return it != linetypes_.end() && it->id == id ? &*it : nullptr;
}

const Linetype* Document::findLinetypeByName(std::string_view name) const noexcept {
    const auto it = std::ranges::find_if(linetypes_, [&](const Linetype& l) { return sameName(l.name, name); });
    return it != linetypes_.end() ? &*it : nullptr;
}

LinetypeId Document::defineLinetype(std::string name, std::string description, std::vector<double> dashes) {
    return defineLinetype(std::move(name), std::move(description), geometry::LinePattern{std::move(dashes)});
}

LinetypeId Document::defineLinetype(std::string name, std::string description, geometry::LinePattern pattern) {
    ++revision_;
    const auto existing = std::ranges::find_if(linetypes_, [&](const Linetype& l) { return sameName(l.name, name); });
    if (existing != linetypes_.end()) {
        if (existing->id != LinetypeId::continuous()) {
            existing->description = std::move(description);
            existing->pattern = std::move(pattern);
        }
        return existing->id;
    }
    const LinetypeId id{linetypes_.back().id.value + 1};
    linetypes_.push_back(Linetype{id, std::move(name), std::move(description), std::move(pattern)});
    return id;
}

void Document::setLinetypes(std::vector<Linetype> linetypes) {
    if (linetypes.empty() || linetypes.front().id != LinetypeId::continuous()) {
        return;
    }
    ++revision_;
    linetypes_ = std::move(linetypes);
}

const LineSettings& Document::lineSettings() const noexcept {
    return lineSettings_;
}

void Document::setLineSettings(const LineSettings& settings) noexcept {
    ++revision_;
    lineSettings_ = settings;
}

const DrawingUnits& Document::units() const noexcept {
    return units_;
}

void Document::setUnits(const DrawingUnits& units) noexcept {
    if (units.isValid()) {
        ++revision_;
        units_ = units;
    }
}

const AnnotationSettings& Document::annotation() const noexcept {
    return annotation_;
}

const BlockBehavior* Document::blockBehavior() const noexcept {
    return blockBehavior_ ? &*blockBehavior_ : nullptr;
}

void Document::setBlockBehavior(std::optional<BlockBehavior> behavior) {
    if (behavior != blockBehavior_) {
        ++revision_;
        blockBehavior_ = std::move(behavior);
    }
}

void Document::setTies(BlockBehavior ties) {
    if (blockBehavior_) {
        setBlockBehavior(std::move(ties));
    } else if (ties != drawingTies_) {
        ++revision_;
        drawingTies_ = std::move(ties);
    }
}

std::uint32_t Document::shownLook() const noexcept {
    return blockBehavior_ ? shownLook_ & blockBehavior_->looks.bits() : 0U; // it may be gone by an undo
}

bool Document::isHiddenByLook(const Entity& entity) const noexcept {
    return (entity.hiddenIn & shownLook()) != 0;
}

void Document::hideObjects(std::span<const EntityId> ids) {
    ++hidingRevision_;
    hidden_.insert(ids.begin(), ids.end());
}

void Document::showHiddenObjects() noexcept {
    ++hidingRevision_;
    hidden_.clear();
}

void Document::setAnnotation(const AnnotationSettings& settings) noexcept {
    if (settings.scale > 0.0) {
        ++revision_;
        annotation_ = settings;
    }
}

bool Document::isHiddenByScale(const Entity& entity) const noexcept {
    if (annotation_.allVisible || !entity.space.isModel()) {
        return false;
    }
    const auto* own = annotationOf(entity.geometry);
    return own != nullptr && own->isOn() && !own->has(annotation_.scale);
}

void Document::setPointStyle(const PointStyle& style) noexcept {
    if (style.isValid()) {
        ++revision_;
        pointStyle_ = style;
    }
}

void Document::setImageSettings(const ImageSettings& settings) noexcept {
    ++revision_;
    imageSettings_ = settings;
}

void Document::setScales(std::vector<double> scales) {
    std::erase_if(scales, [](double scale) { return !std::isfinite(scale) || scale <= 0.0; });
    std::ranges::sort(scales, std::greater{});
    const auto doubles = std::ranges::unique(scales, [](double a, double b) { return geometry::isSameScale(a, b); });
    scales.erase(doubles.begin(), doubles.end());
    if (!scales.empty()) {
        ++revision_;
        scales_ = std::move(scales);
    }
}

const ProjectSettings& Document::project() const noexcept {
    return project_;
}

void Document::setProject(ProjectSettings project) noexcept {
    ++revision_;
    project_ = std::move(project);
}

void Document::setCoordinateSystem(CoordinateSystem system) noexcept {
    ++revision_;
    coordinateSystem_ = std::move(system);
}

void Document::setMapContents(MapContents contents) noexcept {
    ++revision_;
    mapContents_ = std::move(contents);
}

void Document::setNotes(std::vector<Note> notes) noexcept {
    ++revision_;
    notes_ = std::move(notes);
}

Ucs Document::ucs() const noexcept {
    return currentSpace_.isModel() ? ucs_.current : Ucs{};
}

const UcsState& Document::ucsState() const noexcept {
    return ucs_;
}

void Document::setUcsState(UcsState state) noexcept {
    ++revision_;
    ucs_ = std::move(state);
}

void Document::setNamedViews(std::vector<NamedView> views) noexcept {
    ++revision_;
    namedViews_ = std::move(views);
}

void Document::setScreenParts(std::vector<ScreenPart> parts) noexcept {
    revision_ += haveSameFrames(parts, screenParts_) ? 0U : 1U;
    screenParts_ = std::move(parts);
}

void Document::setNamedScreenParts(std::vector<NamedScreenParts> named) noexcept {
    ++revision_;
    namedScreenParts_ = std::move(named);
}

geometry::Angle Document::viewRotation() const noexcept {
    return viewRotation_;
}

void Document::setViewRotation(geometry::Angle level) noexcept {
    level = level.normalizedTwoPi();
    if (!geometry::isClose(level.radians(), viewRotation_.radians(), 1e-12)) { // else opening a file would change it
        ++revision_;
        viewRotation_ = level;
    }
}

namespace {

/// The new name, or the same one.
void rename(std::string& name, const StyleRenames& renames) {
    const auto found = std::ranges::find_if(renames, [&](const auto& r) { return sameName(r.first, name); });
    if (found != renames.end()) {
        name = found->second;
    }
}

} // namespace

template <typename Visit>
void Document::changeEveryGeometry(Visit visit) {
    for (auto& entity : entities_) {
        visit(entity.geometry);
    }
    // Inserts name their blocks, so restyleInserts() finds the new ones.
    for (auto& block : blocks_) {
        if (isReference(*block)) {
            continue; // its contents keep their own styles
        }
        auto entities = block->entities;
        for (auto& entity : entities) {
            visit(entity.geometry);
        }
        block = makeBlock(block->name, block->base, std::move(entities), block->traits);
    }
}

template <typename Test>
bool Document::anyGeometry(Test test) const {
    const auto uses = [&](const Entity& entity) { return test(entity.geometry); };
    return std::ranges::any_of(entities_, uses)
        || std::ranges::any_of(blocks_, [&](const BlockPtr& block) {
               return !isReference(*block) && std::ranges::any_of(block->entities, uses);
           });
}

const DimensionStyles& Document::dimensionStyles() const noexcept {
    return dimensionStyles_;
}

const geometry::DimensionStyle& Document::currentDimensionStyle() const noexcept {
    return dimensionStyles_.styles[dimensionStyles_.current];
}

const geometry::DimensionStyle* Document::findDimensionStyle(std::string_view name) const noexcept {
    const auto it = std::ranges::find_if(dimensionStyles_.styles, [&](const auto& s) { return sameName(s.name, name); });
    return it != dimensionStyles_.styles.end() ? &*it : nullptr;
}

void Document::setDimensionStyles(DimensionStyles styles, const StyleRenames& renames) {
    if (styles.current >= styles.styles.size()) {
        return;
    }
    ++revision_;
    if (!renames.empty()) {
        changeEveryGeometry([&](EntityGeometry& geometry) {
            if (auto* dimension = std::get_if<geometry::Dimension>(&geometry)) {
                rename(dimension->style.name, renames);
            }
        });
    }
    dimensionStyles_ = std::move(styles);
    for (auto& style : dimensionStyles_.styles) {
        matchTextStyle(style.textStyle);
    }
    for (auto& entity : entities_) {
        if (std::holds_alternative<geometry::Dimension>(entity.geometry)) {
            matchStyles(entity.geometry);
            indexEntity(entity);
        }
    }
    restyleInserts();
}

bool Document::isDimensionStyleUsed(std::string_view name) const noexcept {
    return anyGeometry([&](const EntityGeometry& geometry) {
        const auto* dimension = std::get_if<geometry::Dimension>(&geometry);
        return dimension != nullptr && sameName(dimension->style.name, name);
    });
}

const LeaderStyles& Document::leaderStyles() const noexcept {
    return leaderStyles_;
}

const geometry::LeaderStyle& Document::currentLeaderStyle() const noexcept {
    return leaderStyles_.styles[leaderStyles_.current];
}

const geometry::LeaderStyle* Document::findLeaderStyle(std::string_view name) const noexcept {
    const auto it = std::ranges::find_if(leaderStyles_.styles, [&](const auto& s) { return sameName(s.name, name); });
    return it != leaderStyles_.styles.end() ? &*it : nullptr;
}

void Document::setLeaderStyles(LeaderStyles styles, const StyleRenames& renames) {
    if (styles.current >= styles.styles.size()) {
        return;
    }
    ++revision_;
    if (!renames.empty()) {
        changeEveryGeometry([&](EntityGeometry& geometry) {
            if (auto* leader = std::get_if<geometry::Leader>(&geometry)) {
                rename(leader->style.name, renames);
            }
        });
    }
    leaderStyles_ = std::move(styles);
    for (auto& style : leaderStyles_.styles) {
        matchTextStyle(style.textStyle);
    }
    for (auto& entity : entities_) {
        if (std::holds_alternative<geometry::Leader>(entity.geometry)) {
            matchStyles(entity.geometry);
            indexEntity(entity);
        }
    }
    restyleInserts();
}

bool Document::isLeaderStyleUsed(std::string_view name) const noexcept {
    return anyGeometry([&](const EntityGeometry& geometry) {
        const auto* leader = std::get_if<geometry::Leader>(&geometry);
        return leader != nullptr && sameName(leader->style.name, name);
    });
}

const MultilineStyles& Document::multilineStyles() const noexcept {
    return multilineStyles_;
}

const MultilineStyle& Document::currentMultilineStyle() const noexcept {
    return multilineStyles_.styles[multilineStyles_.current];
}

const MultilineStyle* Document::findMultilineStyle(std::string_view name) const noexcept {
    const auto it = std::ranges::find_if(multilineStyles_.styles, [&](const auto& s) { return sameName(s.name, name); });
    return it != multilineStyles_.styles.end() ? &*it : nullptr;
}

void Document::setMultilineStyles(MultilineStyles styles, const StyleRenames& renames) {
    if (styles.current >= styles.styles.size()) {
        return;
    }
    ++revision_;
    if (!renames.empty()) {
        changeEveryGeometry([&](EntityGeometry& geometry) {
            if (auto* line = std::get_if<Multiline>(&geometry)) {
                rename(line->style.name, renames);
            }
        });
    }
    multilineStyles_ = std::move(styles);
    for (auto& entity : entities_) {
        if (std::holds_alternative<Multiline>(entity.geometry)) {
            matchStyles(entity.geometry);
            indexEntity(entity);
        }
    }
    restyleInserts();
}

bool Document::isMultilineStyleUsed(std::string_view name) const noexcept {
    return anyGeometry([&](const EntityGeometry& geometry) {
        const auto* line = std::get_if<Multiline>(&geometry);
        return line != nullptr && sameName(line->style.name, name);
    });
}

const TableStyles& Document::tableStyles() const noexcept {
    return tableStyles_;
}

const geometry::TableStyle& Document::currentTableStyle() const noexcept {
    return tableStyles_.styles[tableStyles_.current];
}

const geometry::TableStyle* Document::findTableStyle(std::string_view name) const noexcept {
    const auto it = std::ranges::find_if(tableStyles_.styles, [&](const auto& s) { return sameName(s.name, name); });
    return it != tableStyles_.styles.end() ? &*it : nullptr;
}

void Document::setTableStyles(TableStyles styles, const StyleRenames& renames) {
    if (styles.current >= styles.styles.size()) {
        return;
    }
    ++revision_;
    if (!renames.empty()) {
        changeEveryGeometry([&](EntityGeometry& geometry) {
            if (auto* table = std::get_if<geometry::Table>(&geometry)) {
                rename(table->style.name, renames);
            }
        });
    }
    tableStyles_ = std::move(styles);
    for (auto& style : tableStyles_.styles) {
        matchTextStyle(style.textStyle);
    }
    for (auto& entity : entities_) {
        if (std::holds_alternative<geometry::Table>(entity.geometry)) {
            matchStyles(entity.geometry);
            indexEntity(entity);
        }
    }
    restyleInserts();
}

bool Document::isTableStyleUsed(std::string_view name) const noexcept {
    return anyGeometry([&](const EntityGeometry& geometry) {
        const auto* table = std::get_if<geometry::Table>(&geometry);
        return table != nullptr && sameName(table->style.name, name);
    });
}

const TextStyles& Document::textStyles() const noexcept {
    return textStyles_;
}

const geometry::TextStyle& Document::currentTextStyle() const noexcept {
    return textStyles_.styles[textStyles_.current];
}

const geometry::TextStyle* Document::findTextStyle(std::string_view name) const noexcept {
    const auto it = std::ranges::find_if(textStyles_.styles, [&](const auto& s) { return sameName(s.name, name); });
    return it != textStyles_.styles.end() ? &*it : nullptr;
}

void Document::setTextStyles(TextStyles styles, const StyleRenames& renames) {
    if (styles.current >= styles.styles.size()) {
        return;
    }
    ++revision_;
    if (!renames.empty()) {
        // Dimensions, leaders and tables get the name with their own styles.
        changeEveryGeometry([&](EntityGeometry& geometry) {
            if (auto* text = std::get_if<geometry::Text>(&geometry)) {
                rename(text->style.name, renames);
            }
        });
        for (auto& style : dimensionStyles_.styles) {
            rename(style.textStyle.name, renames);
        }
        for (auto& style : leaderStyles_.styles) {
            rename(style.textStyle.name, renames);
        }
        for (auto& style : tableStyles_.styles) {
            rename(style.textStyle.name, renames);
        }
    }
    textStyles_ = std::move(styles);
    for (auto& style : dimensionStyles_.styles) {
        matchTextStyle(style.textStyle);
    }
    for (auto& style : leaderStyles_.styles) {
        matchTextStyle(style.textStyle);
    }
    for (auto& style : tableStyles_.styles) {
        matchTextStyle(style.textStyle);
    }
    for (auto& entity : entities_) {
        if (std::holds_alternative<geometry::Text>(entity.geometry)
            || std::holds_alternative<geometry::Table>(entity.geometry)
            || std::holds_alternative<geometry::Dimension>(entity.geometry)
            || std::holds_alternative<geometry::Leader>(entity.geometry)) {
            matchStyles(entity.geometry);
            indexEntity(entity);
        }
    }
    restyleInserts();
}

bool Document::isTextStyleUsed(std::string_view name) const noexcept {
    const auto hasIt = [&](const auto& style) { return sameName(style.textStyle.name, name); };
    return std::ranges::any_of(dimensionStyles_.styles, hasIt) || std::ranges::any_of(leaderStyles_.styles, hasIt)
        || std::ranges::any_of(tableStyles_.styles, hasIt)
        || anyGeometry([&](const EntityGeometry& geometry) {
               const auto* text = std::get_if<geometry::Text>(&geometry);
               return text != nullptr && sameName(text->style.name, name);
           });
}

const std::vector<BlockPtr>& Document::blocks() const noexcept {
    return blocks_;
}

BlockPtr Document::findBlock(std::string_view name) const noexcept {
    const auto it = std::ranges::find_if(blocks_, [&](const BlockPtr& b) { return sameName(b->name, name); });
    return it != blocks_.end() ? *it : nullptr;
}

bool Document::canDefineBlock(const BlockPtr& block) const noexcept {
    if (!block || block->name.empty() || block->isTooLarge()) {
        return false;
    }
    // The contents may name blocks this table knows in another shape.
    for (const auto& entity : block->entities) {
        if (std::holds_alternative<SheetView>(entity.geometry)) {
            return false; // belongs on a sheet
        }
        if (isReference(*block)) {
            continue; // has its own blocks
        }
        const auto* insert = std::get_if<Insert>(&entity.geometry);
        if (insert == nullptr || !insert->block) {
            continue;
        }
        const auto known = findBlock(insert->block->name);
        const auto& inner = known ? *known : *insert->block;
        if (sameName(inner.name, block->name) || usesBlock(inner, block->name)) {
            return false;
        }
    }
    return true;
}

bool Document::defineBlock(const BlockPtr& block) {
    if (!canDefineBlock(block)) {
        return false;
    }
    if (!findBlock(block->name)) {
        ++revision_;
        auto added = isReference(*block) ? block : matched(*block); // may add nested blocks first
        blocks_.push_back(std::move(added));
        return true;
    }
    auto table = blocks_;
    *std::ranges::find_if(table, [&](const BlockPtr& b) { return sameName(b->name, block->name); }) = block;
    setBlocks(std::move(table));
    return true;
}

bool Document::renameBlock(std::string_view name, std::string newName) {
    const auto block = findBlock(name);
    if (!block || newName.empty()) {
        return false;
    }
    if (const auto other = findBlock(newName); other && other != block) {
        return false;
    }
    const auto renamed = makeBlock(std::move(newName), block->base, block->entities, block->traits);
    // The table is matched by name, so first every insert gets the new one.
    const auto rename = [&](Entity& entity) {
        auto* insert = std::get_if<Insert>(&entity.geometry);
        if (insert == nullptr || !insert->block || !sameName(insert->block->name, block->name)) {
            return false;
        }
        insert->block = withValuesOf(renamed, *insert->block);
        return true;
    };
    auto table = blocks_;
    for (auto& entry : table) {
        if (entry == block) {
            entry = renamed;
            continue;
        }
        if (isReference(*entry)) {
            continue;
        }
        auto entities = entry->entities;
        if (std::ranges::count_if(entities, rename) > 0) {
            entry = makeBlock(entry->name, entry->base, std::move(entities), entry->traits);
        }
    }
    for (auto& entity : entities_) {
        rename(entity);
    }
    setBlocks(std::move(table));
    return true;
}

void Document::setBlocks(std::vector<BlockPtr> blocks) {
    ++revision_;
    blocks_.clear();
    // Contained blocks first, so that the others find their new definitions.
    std::vector<bool> visited(blocks.size(), false);
    const auto add = [&](const auto& self, std::size_t index) -> void {
        if (visited[index]) {
            return;
        }
        visited[index] = true;
        if (isReference(*blocks[index])) {
            blocks_.push_back(blocks[index]);
            return;
        }
        for (const auto& entity : blocks[index]->entities) {
            const auto* insert = std::get_if<Insert>(&entity.geometry);
            if (insert == nullptr || !insert->block) {
                continue;
            }
            const auto inner = std::ranges::find_if(blocks, [&](const BlockPtr& b) {
                return sameName(b->name, insert->block->name);
            });
            if (inner != blocks.end()) {
                self(self, static_cast<std::size_t>(inner - blocks.begin()));
            }
        }
        auto block = matched(*blocks[index]);
        blocks_.push_back(std::move(block));
    };
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        add(add, i);
    }
    for (auto& entity : entities_) {
        if (std::holds_alternative<Insert>(entity.geometry)) {
            matchStyles(entity.geometry);
            indexEntity(entity);
        }
    }
}

BlockPtr Document::matched(const BlockDefinition& block) {
    auto entities = block.entities;
    for (auto& entity : entities) {
        matchStyles(entity.geometry);
    }
    return makeBlock(block.name, block.base, std::move(entities), block.traits);
}

void Document::restyleInserts() {
    if (!blocks_.empty()) {
        setBlocks(std::exchange(blocks_, {}));
    }
}

void Document::matchStyles(EntityGeometry& geometry) {
    if (auto* text = std::get_if<geometry::Text>(&geometry)) {
        matchTextStyle(text->style);
    } else if (auto* dimension = std::get_if<geometry::Dimension>(&geometry)) {
        matchDimensionStyle(dimension->style);
    } else if (auto* table = std::get_if<geometry::Table>(&geometry)) {
        matchTableStyle(table->style);
    } else if (auto* leader = std::get_if<geometry::Leader>(&geometry)) {
        matchLeaderStyle(leader->style);
    } else if (auto* line = std::get_if<Multiline>(&geometry)) {
        matchMultilineStyle(line->style);
    } else if (auto* insert = std::get_if<Insert>(&geometry); insert != nullptr && insert->block) {
        if (!findBlock(insert->block->name)) {
            auto added = isReference(*insert->block) ? insert->block : matched(*definitionOf(insert->block));
            blocks_.push_back(std::move(added));
        }
        const auto known = findBlock(insert->block->name);
        if (definitionOf(insert->block) != known) {
            insert->block = withValuesOf(known, *insert->block);
        }
    }
}

void Document::matchTextStyle(geometry::TextStyle& style) {
    if (const auto* known = findTextStyle(style.name)) {
        style = *known;
    } else {
        textStyles_.styles.push_back(style);
    }
}

void Document::matchTableStyle(geometry::TableStyle& style) {
    if (const auto* known = findTableStyle(style.name)) {
        style = *known;
    } else {
        matchTextStyle(style.textStyle);
        tableStyles_.styles.push_back(style);
    }
}

void Document::matchDimensionStyle(geometry::DimensionStyle& style) {
    if (const auto* known = findDimensionStyle(style.name)) {
        style = *known;
    } else {
        matchTextStyle(style.textStyle);
        dimensionStyles_.styles.push_back(style);
    }
}

void Document::matchLeaderStyle(geometry::LeaderStyle& style) {
    if (const auto* known = findLeaderStyle(style.name)) {
        style = *known;
    } else {
        matchTextStyle(style.textStyle);
        leaderStyles_.styles.push_back(style);
    }
}

void Document::matchMultilineStyle(MultilineStyle& style) {
    if (const auto* known = findMultilineStyle(style.name)) {
        style = *known;
    } else {
        multilineStyles_.styles.push_back(style);
    }
}

const std::vector<Layout>& Document::layouts() const noexcept {
    return layouts_;
}

const Layout* Document::findLayout(SpaceId id) const noexcept {
    const auto it = std::ranges::find(layouts_, id, &Layout::id);
    return it != layouts_.end() ? &*it : nullptr;
}

void Document::setLayouts(std::vector<Layout> layouts) {
    ++revision_;
    layouts_ = std::move(layouts);
    if (findLayout(currentSpace_) == nullptr) {
        currentSpace_ = SpaceId::model();
    }
}

const Layout* Document::findLayoutByName(std::string_view name) const noexcept {
    const auto it = std::ranges::find_if(layouts_, [&](const Layout& l) { return sameName(l.name, name); });
    return it != layouts_.end() ? &*it : nullptr;
}

Layout Document::makeLayout() const {
    Layout layout;
    for (const auto& other : layouts_) {
        layout.id.value = std::max(layout.id.value, other.id.value);
    }
    ++layout.id.value;
    const std::string word{text::language() == text::Language::English ? "Layout" : "Układ"};
    int number = 1;
    do {
        layout.name = word + std::to_string(number++);
    } while (findLayoutByName(layout.name) != nullptr);
    return layout;
}

SpaceId Document::currentSpace() const noexcept {
    return currentSpace_;
}

void Document::setCurrentSpace(SpaceId space) noexcept {
    if (space.isModel() || findLayout(space) != nullptr) {
        currentSpace_ = space;
    }
}

const Linetype& Document::resolveEntityLinetype(const Entity& entity, std::span<const LayerLook> looks) const noexcept {
    auto id = entity.linetype;
    if (id.isByLayer()) {
        const Layer* layer = findLayer(entity.layerId);
        const auto* look = findLook(looks, entity.layerId);
        id = look != nullptr && look->linetype ? *look->linetype : layer != nullptr ? layer->linetype : LinetypeId::continuous();
    }
    const auto* linetype = findLinetype(id);
    return linetype != nullptr ? *linetype : linetypes_.front();
}

int Document::resolveEntityLineweight(const Entity& entity, std::span<const LayerLook> looks) const noexcept {
    auto weight = entity.lineweight;
    if (weight.isByLayer()) {
        const Layer* layer = findLayer(entity.layerId);
        const auto* look = findLook(looks, entity.layerId);
        weight = look != nullptr && look->lineweight ? *look->lineweight : layer != nullptr ? layer->lineweight : Lineweight::standard();
    }
    return weight.hundredths >= 0 ? weight.hundredths : Lineweight::kDefaultHundredths;
}

std::size_t Document::entityCount() const noexcept {
    return entities_.size();
}

const std::vector<Entity>& Document::entities() const noexcept {
    return entities_;
}

std::vector<Entity>::iterator Document::lowerBound(EntityId id) noexcept {
    return std::lower_bound(
        entities_.begin(),
        entities_.end(),
        id,
        [](const Entity& e, EntityId key) { return e.id < key; }
    );
}

std::vector<Entity>::const_iterator Document::lowerBound(EntityId id) const noexcept {
    return std::lower_bound(
        entities_.begin(),
        entities_.end(),
        id,
        [](const Entity& e, EntityId key) { return e.id < key; }
    );
}

void Document::indexEntity(const Entity& entity) {
    spatialIndex_.insert(entity.id.value, searchBounds(entity.geometry));
}

const Entity* Document::findEntity(EntityId id) const noexcept {
    const auto it = lowerBound(id);
    return (it != entities_.end() && it->id == id) ? &(*it) : nullptr;
}

std::vector<const Entity*> Document::queryEntities(
    const geometry::BoundingBox& area, std::optional<SpaceId> space
) const {
    const auto wanted = space.value_or(currentSpace_);
    const auto keys = spatialIndex_.query(area);
    std::vector<const Entity*> result;
    result.reserve(keys.size());
    // Keys come back ascending.
    for (const auto key : keys) {
        if (const Entity* entity = findEntity(EntityId{key}); entity != nullptr && entity->space == wanted && !isHiddenByScale(*entity)
            && !isOutOfReach(*entity)) {
            result.push_back(entity);
        }
    }
    return result;
}

EntityId Document::addEntity(
    EntityGeometry geometry,
    std::optional<LayerId> layerId,
    std::optional<ColorRgb> color,
    std::optional<LinetypeId> linetype,
    std::optional<Lineweight> lineweight,
    double linetypeScale
) {
    ++revision_;
    matchStyles(geometry);
    if (const auto* own = annotationOf(geometry); own != nullptr && (own->has(currentScale(*this)) || !currentSpace_.isModel())) {
        showAtScale(geometry, currentScale(*this));
    }
    const EntityId id{nextEntityId_++};
    // nextEntityId_ exceeds every stored id, so appending keeps the order.
    note(id, false);
    entities_.push_back(Entity{
        id,
        layerId.value_or(activeLayerId_),
        color.value_or(activeColor_),
        std::move(geometry),
        linetype.value_or(lineSettings_.linetype),
        lineweight.value_or(lineSettings_.lineweight),
        linetypeScale,
        currentSpace_,
        {}
    });
    if (const auto look = shownLook(); look != 0) {
        entities_.back().hiddenIn = blockBehavior_->looks.bits() & ~look;
    }
    indexEntity(entities_.back());
    noteAreaOf(entities_.back());
    return id;
}

void Document::restoreEntity(const Entity& entity) {
    restoreEntities(std::span<const Entity>{&entity, 1});
}

void Document::restoreEntities(std::span<const Entity> restored) {
    ++revision_;
    std::vector<Entity> incoming;
    incoming.reserve(restored.size());
    for (const auto& entity : restored) {
        if (findEntity(entity.id) == nullptr) {
            incoming.push_back(entity);
            matchStyles(incoming.back().geometry);
        }
    }
    if (incoming.empty()) {
        return;
    }
    std::sort(incoming.begin(), incoming.end(), [](const Entity& a, const Entity& b) {
        return a.id < b.id;
    });
    incoming.erase(
        std::unique(incoming.begin(), incoming.end(), [](const Entity& a, const Entity& b) {
            return a.id == b.id;
        }),
        incoming.end()
    );

    for (const auto& entity : incoming) {
        note(entity.id, false);
        indexEntity(entity);
        noteAreaOf(entity);
    }
    nextEntityId_ = std::max(nextEntityId_, incoming.back().id.value + 1);
    for (const auto& entity : incoming) {
        nextEntityId_ = std::max(nextEntityId_, entity.drawKey + 1); // new objects come on top
    }

    const auto middle = static_cast<std::ptrdiff_t>(entities_.size());
    entities_.insert(
        entities_.end(),
        std::make_move_iterator(incoming.begin()),
        std::make_move_iterator(incoming.end())
    );
    std::inplace_merge(
        entities_.begin(),
        entities_.begin() + middle,
        entities_.end(),
        [](const Entity& a, const Entity& b) { return a.id < b.id; }
    );
}

bool Document::updateEntity(const Entity& updated) {
    ++revision_;
    const auto it = lowerBound(updated.id);
    if (it == entities_.end() || it->id != updated.id) {
        return false;
    }
    note(updated.id, true);
    noteAreaOf(*it);
    *it = updated;
    matchStyles(it->geometry);
    indexEntity(*it);
    noteAreaOf(*it);
    return true;
}

std::optional<Entity> Document::removeEntity(EntityId id) {
    ++revision_;
    const auto it = lowerBound(id);
    if (it == entities_.end() || it->id != id) {
        return std::nullopt;
    }
    note(id, true);
    Entity removed = std::move(*it);
    noteAreaOf(removed);
    entities_.erase(it);
    spatialIndex_.remove(id.value);
    return removed;
}

std::vector<Entity> Document::removeEntities(std::span<const EntityId> ids) {
    ++revision_;
    std::vector<EntityId> targets{ids.begin(), ids.end()};
    std::sort(targets.begin(), targets.end());

    std::vector<Entity> removed;
    std::size_t write = 0;
    for (std::size_t read = 0; read < entities_.size(); ++read) {
        if (std::binary_search(targets.begin(), targets.end(), entities_[read].id)) {
            note(entities_[read].id, true);
            noteAreaOf(entities_[read]);
            spatialIndex_.remove(entities_[read].id.value);
            removed.push_back(std::move(entities_[read]));
        } else {
            if (write != read) {
                entities_[write] = std::move(entities_[read]);
            }
            ++write;
        }
    }
    entities_.resize(write);
    return removed;
}

void Document::setDrawPlaces(std::span<const DrawPlace> places) {
    ++revision_;
    for (const auto& place : places) {
        if (const auto it = lowerBound(place.id); it != entities_.end() && it->id == place.id) {
            it->drawKey = place.key == place.id.value ? 0 : place.key;
            it->ordered = place.ordered;
            nextEntityId_ = std::max(nextEntityId_, place.key + 1); // new objects come on top
        }
    }
}

void Document::setLinks(EntityId id, std::shared_ptr<const Links> links) {
    ++revision_;
    if (const auto it = lowerBound(id); it != entities_.end() && it->id == id) {
        it->links = std::move(links);
    }
    noteArea({}, std::nullopt); // looks the same
}

void Document::watchChanges() {
    watched_.emplace();
}

EntityChanges Document::takeChanges() {
    EntityChanges changes;
    if (watched_) {
        for (const auto& [id, existed] : *watched_) {
            if (findEntity(id) != nullptr) {
                (existed ? changes.changed : changes.added).push_back(id);
            } else if (existed) {
                changes.removed.push_back(id);
            }
        }
        watched_.reset();
    }
    return changes;
}

void Document::note(EntityId id, bool existed) {
    if (watched_) {
        watched_->try_emplace(id, existed);
    }
}

void Document::noteArea(const geometry::BoundingBox& area, std::optional<SpaceId> space) {
    constexpr std::size_t kMostRemembered = 512;
    if (!changedAreas_.empty() && changedAreas_.back().revision == revision_) {
        auto& change = changedAreas_.back();
        change.area.expandToInclude(area);
        change.severalSpaces = change.severalSpaces || (space && change.space && *space != *change.space);
        change.space = space ? space : change.space;
        return;
    }
    if (changedAreas_.size() == kMostRemembered) {
        changedAreas_.erase(changedAreas_.begin(), changedAreas_.begin() + kMostRemembered / 2);
    }
    changedAreas_.push_back({revision_, area, space});
}

std::optional<geometry::BoundingBox> Document::changedArea(std::uint64_t since, SpaceId space) const noexcept {
    if (since > revision_ || revision_ - since > changedAreas_.size()) {
        return std::nullopt;
    }
    // Each revision is there at most once, so any other change leaves a gap.
    const auto from = std::ranges::upper_bound(changedAreas_, since, {}, &AreaChange::revision);
    if (static_cast<std::uint64_t>(changedAreas_.end() - from) != revision_ - since) {
        return std::nullopt;
    }
    geometry::BoundingBox area;
    for (auto it = from; it != changedAreas_.end(); ++it) {
        if (it->severalSpaces || (it->space && *it->space != space)) {
            return std::nullopt;
        }
        area.expandToInclude(it->area);
    }
    return area;
}

void Document::clearEntities() noexcept {
    ++revision_;
    entities_.clear();
    spatialIndex_.clear();
    drawingTies_ = {};
}

geometry::BoundingBox Document::computeExtents(std::optional<SpaceId> space) const noexcept {
    const auto wanted = space.value_or(currentSpace_);
    geometry::BoundingBox box;
    for (const auto& entity : entities_) {
        if (entity.space != wanted || isHiddenByScale(entity) || isHiddenByLook(entity) || hidden_.contains(entity.id)) {
            continue;
        }
        if (const Layer* layer = findLayer(entity.layerId)) {
            if (!layer->visible || layer->frozen) {
                continue;
            }
        }
        box.expandToInclude(entity.boundingBox());
    }
    return box;
}

} // namespace pongocad::core::model
