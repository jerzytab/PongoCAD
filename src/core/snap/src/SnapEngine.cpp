#include <pongocad/core/snap/SnapEngine.hpp>

#include <pongocad/core/geometry/Intersections.hpp>
#include <pongocad/core/geometry/Outline.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/SeenThrough.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <utility>
#include <vector>

namespace pongocad::core::snap {

namespace {

using SimplePrimitive = std::variant<
    geometry::LineSegment,
    geometry::Circle,
    geometry::Arc,
    geometry::Ellipse,
    geometry::Spline,
    geometry::ConstructionLine
>;

void decomposeToPrimitives(
    const model::EntityGeometry& geom,
    std::vector<SimplePrimitive>& out
) {
    std::visit(
        [&](const auto& item) {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, geometry::LineSegment> ||
                          std::is_same_v<T, geometry::Circle> ||
                          std::is_same_v<T, geometry::Arc> ||
                          std::is_same_v<T, geometry::Ellipse> ||
                          std::is_same_v<T, geometry::Spline> ||
                          std::is_same_v<T, geometry::ConstructionLine>) {
                out.emplace_back(item);
            } else if constexpr (std::is_same_v<T, geometry::Region>) {
                for (const auto& loop : item.loops) {
                    decomposeToPrimitives(loop, out);
                }
            } else if constexpr (std::is_same_v<T, model::Multiline>) {
                for (const auto pieces = item.pieces(); const auto& piece : pieces.lines) {
                    std::visit([&](const auto& shape) { out.emplace_back(shape); }, piece.shape);
                }
            } else if constexpr (std::is_same_v<T, geometry::Polyline>) {
                const std::size_t n = item.vertices.size();
                const std::size_t segCount = item.segmentCount();
                for (std::size_t i = 0; i < segCount; ++i) {
                    const auto& v1 = item.vertices[i];
                    const auto& v2 = item.vertices[(i + 1) % n];
                    if (auto arcOpt = geometry::bulgeToArc(v1.position, v2.position, v1.bulge)) {
                        out.emplace_back(*arcOpt);
                    } else {
                        out.emplace_back(geometry::LineSegment{v1.position, v2.position});
                    }
                }
            }
        },
        geom
    );
}

/// Offers the lines and arcs of a loop one by one. Arcs that together stand for
/// an ellipse or a spline are left out: their ends mean nothing to the user.
template <typename Offer>
void offerSides(const geometry::Polyline& loop, Offer offer) {
    const std::size_t n = loop.vertices.size();
    const auto arcFrom = [&](std::size_t i) {
        return geometry::bulgeToArc(loop.vertices[i].position, loop.vertices[(i + 1) % n].position, loop.vertices[i].bulge);
    };
    const auto isChained = [&](std::size_t i, std::size_t next) {
        constexpr double kShort = 0.6;      // radians
        constexpr double kSameWay = 0.9995; // cosine of the angle between them
        const auto a = arcFrom(i);
        const auto b = arcFrom(next);
        if (!a || !b || loop.vertices[i].bulge * loop.vertices[next].bulge < 0.0
            || a->sweepAngle().radians() > kShort || b->sweepAngle().radians() > kShort) {
            return false;
        }
        const auto joint = loop.vertices[next].position;
        const bool tangent = (joint - a->center).normalized().dot((joint - b->center).normalized()) > kSameWay;
        return tangent && !geometry::areClose(a->center, b->center, 1e-7 * (1.0 + a->radius))
            && a->radius < 2.0 * b->radius && b->radius < 2.0 * a->radius;
    };
    for (std::size_t i = 0; i < n; ++i) {
        const auto arc = arcFrom(i);
        if (!arc) {
            offer(geometry::LineSegment{loop.vertices[i].position, loop.vertices[(i + 1) % n].position});
        } else if (!isChained((i + n - 1) % n, i) && !isChained(i, (i + 1) % n)) {
            offer(*arc);
        }
    }
}

template <typename T>
std::vector<geometry::Vec2> intersectWithEllipse(const T& other, const geometry::Ellipse& ellipse) {
    if constexpr (std::is_same_v<T, geometry::LineSegment>) {
        return geometry::intersectSegmentEllipse(other, ellipse);
    } else if constexpr (std::is_same_v<T, geometry::Circle>) {
        return geometry::intersectCircleEllipse(other, ellipse);
    } else if constexpr (std::is_same_v<T, geometry::Arc>) {
        return geometry::intersectArcEllipse(other, ellipse);
    } else {
        return geometry::intersectEllipseEllipse(other, ellipse);
    }
}

template <typename T>
std::vector<geometry::Vec2> intersectWithSpline(const T& other, const geometry::Spline& spline) {
    if constexpr (std::is_same_v<T, geometry::LineSegment>) {
        return geometry::intersectSegmentSpline(other, spline);
    } else if constexpr (std::is_same_v<T, geometry::Circle>) {
        return geometry::intersectCircleSpline(other, spline);
    } else if constexpr (std::is_same_v<T, geometry::Arc>) {
        return geometry::intersectArcSpline(other, spline);
    } else if constexpr (std::is_same_v<T, geometry::Ellipse>) {
        return geometry::intersectEllipseSpline(other, spline);
    } else {
        return geometry::intersectSplineSpline(other, spline);
    }
}

std::vector<geometry::Vec2> intersectPrimitives(
    const SimplePrimitive& a,
    const SimplePrimitive& b
) noexcept {
    const auto* endless = std::get_if<geometry::ConstructionLine>(&a);
    const auto* other = std::get_if<geometry::ConstructionLine>(&b);
    if (endless != nullptr && other != nullptr) {
        const auto p = geometry::intersect(*endless, *other);
        return p ? std::vector{*p} : std::vector<geometry::Vec2>{};
    }
    if (endless != nullptr || other != nullptr) {
        const auto& curve = endless != nullptr ? b : a;
        const auto box = std::visit([](const auto& g) { return g.boundingBox(); }, curve);
        const auto part = (endless != nullptr ? endless : other)->near(box);
        return part ? intersectPrimitives(*part, curve) : std::vector<geometry::Vec2>{};
    }
    return std::visit(
        [](const auto& pa, const auto& pb) -> std::vector<geometry::Vec2> {
            using TA = std::decay_t<decltype(pa)>;
            using TB = std::decay_t<decltype(pb)>;

            if constexpr (std::is_same_v<TA, geometry::ConstructionLine> ||
                          std::is_same_v<TB, geometry::ConstructionLine>) {
                return {}; // seen to above
            } else if constexpr (std::is_same_v<TA, geometry::LineSegment> &&
                          std::is_same_v<TB, geometry::LineSegment>) {
                return geometry::intersectSegments(pa, pb);
            } else if constexpr (std::is_same_v<TA, geometry::LineSegment> &&
                                 std::is_same_v<TB, geometry::Circle>) {
                return geometry::intersectSegmentCircle(pa, pb);
            } else if constexpr (std::is_same_v<TA, geometry::Circle> &&
                                 std::is_same_v<TB, geometry::LineSegment>) {
                return geometry::intersectSegmentCircle(pb, pa);
            } else if constexpr (std::is_same_v<TA, geometry::LineSegment> &&
                                 std::is_same_v<TB, geometry::Arc>) {
                return geometry::intersectSegmentArc(pa, pb);
            } else if constexpr (std::is_same_v<TA, geometry::Arc> &&
                                 std::is_same_v<TB, geometry::LineSegment>) {
                return geometry::intersectSegmentArc(pb, pa);
            } else if constexpr (std::is_same_v<TA, geometry::Circle> &&
                                 std::is_same_v<TB, geometry::Circle>) {
                return geometry::intersectCircleCircle(pa, pb);
            } else if constexpr (std::is_same_v<TA, geometry::Circle> &&
                                 std::is_same_v<TB, geometry::Arc>) {
                return geometry::intersectCircleArc(pa, pb);
            } else if constexpr (std::is_same_v<TA, geometry::Arc> &&
                                 std::is_same_v<TB, geometry::Circle>) {
                return geometry::intersectCircleArc(pb, pa);
            } else if constexpr (std::is_same_v<TA, geometry::Arc> &&
                                 std::is_same_v<TB, geometry::Arc>) {
                return geometry::intersectArcArc(pa, pb);
            } else if constexpr (std::is_same_v<TA, geometry::Spline>) {
                return intersectWithSpline(pb, pa);
            } else if constexpr (std::is_same_v<TB, geometry::Spline>) {
                return intersectWithSpline(pa, pb);
            } else if constexpr (std::is_same_v<TA, geometry::Ellipse>) {
                return intersectWithEllipse(pb, pa);
            } else {
                static_assert(std::is_same_v<TB, geometry::Ellipse>);
                return intersectWithEllipse(pa, pb);
            }
        },
        a,
        b
    );
}

} // namespace

std::string_view snapTypePolishName(SnapType type) noexcept {
    switch (type) {
        case SnapType::None:
            return "";
        case SnapType::Endpoint:
            return "Koniec";
        case SnapType::Midpoint:
            return "Midpoint";
        case SnapType::Center:
            return "Center";
        case SnapType::GeomCenter:
            return "Geometric Center";
        case SnapType::Node:
            return "Point";
        case SnapType::Insertion:
            return "Insertion";
        case SnapType::Quadrant:
            return "Quadrant";
        case SnapType::Intersection:
            return "Intersection";
        case SnapType::Perpendicular:
            return "Perpendicular";
        case SnapType::Tangent:
            return "Tangent";
        case SnapType::Nearest:
            return "Nearest";
        case SnapType::Grid:
            return "Grid";
    }
    return "";
}

bool SnapEngine::isEnabled() const noexcept {
    return settings_.osnapEnabled;
}

void SnapEngine::setEnabled(bool enabled) noexcept {
    settings_.osnapEnabled = enabled;
}

const SnapSettings& SnapEngine::settings() const noexcept {
    return settings_;
}

void SnapEngine::setSettings(const SnapSettings& newSettings) noexcept {
    settings_ = newSettings;
}

namespace {

/// Where the lines from `from` touch the circle; none from inside of it.
std::vector<geometry::Vec2> tangentPoints(const geometry::Vec2& center, double radius, const geometry::Vec2& from) {
    const auto away = from - center;
    const double distance = away.length();
    if (distance <= radius + geometry::kDefaultEps) {
        return {};
    }
    const double turn = std::acos(std::clamp(radius / distance, -1.0, 1.0));
    const double base = away.angle().radians();
    return {
        center + geometry::Vec2::fromPolar(radius, geometry::Angle::fromRadians(base + turn)),
        center + geometry::Vec2::fromPolar(radius, geometry::Angle::fromRadians(base - turn))
    };
}

} // namespace

SnapResult SnapEngine::findBestSnap(
    const model::Document& document,
    const geometry::Vec2& cursorWorld,
    double apertureRadiusWorld,
    std::optional<geometry::Vec2> referencePoint,
    double gridStepWorld
) const {
    SnapResult bestExact{};
    bestExact.distance = apertureRadiusWorld;

    SnapResult bestNearest{};
    bestNearest.distance = apertureRadiusWorld;

    // What is outside the frame of a view cannot be seen, so only a centre may
    // be there, as the curve around it is what the cursor is on.
    const geometry::BoundingBox* frame = nullptr;
    // The same goes for parts of clipped blocks and pages.
    struct Cut {
        const model::ClippedParts* parts{nullptr};
        std::size_t clip{0};
        const std::vector<geometry::Vec2>* page{nullptr}; ///< the outline of what is seen of it
        [[nodiscard]] bool shows(const geometry::Vec2& p) const {
            return (parts == nullptr || parts->shows(clip, p)) && (page == nullptr || geometry::isInsideOutline(*page, p));
        }
    };
    std::array<Cut, 2> cuts{};
    auto considerExact = [&](SnapType type, const geometry::Vec2& pt, double triggerDist) {
        if (type != SnapType::Center && type != SnapType::GeomCenter
            && ((frame != nullptr && !frame->contains(pt)) || !cuts[0].shows(pt) || !cuts[1].shows(pt))) {
            return;
        }
        if (triggerDist <= bestExact.distance) {
            bestExact.type = type;
            bestExact.point = pt;
            bestExact.distance = triggerDist;
        }
    };

    // A centre may also be reached by resting on the curve around it, but only
    // when nothing on that curve (quadrant, crossing, end) is in reach.
    SnapResult bestRemote{};
    bestRemote.distance = apertureRadiusWorld;
    auto considerRemote = [&](SnapType type, const geometry::Vec2& pt, double curveDist) {
        if (curveDist <= bestRemote.distance) {
            bestRemote = SnapResult{type, pt, curveDist};
        }
    };

    // The points where a line from the last point touches a curve. Pointing at
    // the curve anywhere is enough: the nearest of them is meant.
    SnapResult bestTangent{};
    bestTangent.distance = apertureRadiusWorld;
    const auto considerTangents = [&](const std::vector<geometry::Vec2>& points, double curveDist) {
        std::optional<geometry::Vec2> nearest;
        for (const auto& p : points) {
            if ((frame != nullptr && !frame->contains(p)) || !cuts[0].shows(p) || !cuts[1].shows(p)) {
                continue;
            }
            considerExact(SnapType::Tangent, p, cursorWorld.distanceTo(p));
            if (!nearest || cursorWorld.distanceTo(p) < cursorWorld.distanceTo(*nearest)) {
                nearest = p;
            }
        }
        if (nearest && curveDist <= bestTangent.distance) {
            bestTangent = SnapResult{SnapType::Tangent, *nearest, curveDist};
        }
    };
    const auto considerArcTangents = [&](const geometry::Arc& arc) {
        auto points = tangentPoints(arc.center, arc.radius, *referencePoint);
        std::erase_if(points, [&](const geometry::Vec2& p) { return !arc.containsAngle((p - arc.center).angle()); });
        considerTangents(points, arc.distanceToPoint(cursorWorld));
    };

    if (settings_.osnapEnabled && apertureRadiusWorld > 0.0) {
        // Every snap candidate lies on the entity or at an arc/circle centre,
        // all covered by searchBounds, and within the aperture of the cursor,
        // so the aperture square selects every entity that can contribute.
        const geometry::BoundingBox aperture{
            cursorWorld - geometry::Vec2{apertureRadiusWorld, apertureRadiusWorld},
            cursorWorld + geometry::Vec2{apertureRadiusWorld, apertureRadiusWorld}
        };
        auto visibleEntities = document.queryEntities(aperture);
        std::erase_if(visibleEntities, [&document](const model::Entity* entity) {
            const auto* layer = document.findLayer(entity->layerId);
            return layer != nullptr && (!layer->visible || layer->frozen);
        });

        // Inserts stay in the list for their insertion points; what they draw
        // joins it, kept alive by `opened`.
        std::deque<model::Entity> frames;
        std::deque<model::ClippedParts> opened;
        std::vector<Cut> cutOf(visibleEntities.size()); // by entity
        const auto open = [&](const model::Entity& entity, const auto& isShown) {
            if (!std::holds_alternative<model::Insert>(entity.geometry)) {
                return;
            }
            const auto& parts = opened.emplace_back(model::clippedPartsNear(entity, aperture));
            for (std::size_t i = 0; i < parts.entities.size(); ++i) {
                const auto& part = parts.entities[i];
                if (isShown(part.layerId) && model::searchBounds(part.geometry).intersects(aperture)) {
                    visibleEntities.push_back(&part);
                    cutOf.push_back({&parts, parts.clipOf[i]});
                }
            }
        };
        for (std::size_t i = 0, count = visibleEntities.size(); i < count; ++i) {
            if (const auto* view = std::get_if<model::SheetView>(&visibleEntities[i]->geometry)) {
                auto outline = *visibleEntities[i];
                outline.geometry = view->outline();
                visibleEntities.push_back(&frames.emplace_back(std::move(outline)));
                cutOf.emplace_back();
                continue;
            }
            open(*visibleEntities[i], [&](model::LayerId id) {
                const auto* layer = document.findLayer(id);
                return layer == nullptr || (layer->visible && !layer->frozen);
            });
        }

        // The lines of PDF pages, also of those in blocks and seen through a view.
        std::deque<model::Entity> drawn;
        std::deque<std::vector<geometry::Vec2>> outlines;
        const auto openPages = [&](std::size_t from) {
            for (std::size_t i = from, count = visibleEntities.size(); settings_.pageLines && pageLines_ && i < count; ++i) {
                const auto* page = std::get_if<model::RasterImage>(&visibleEntities[i]->geometry);
                const auto lines = page != nullptr ? pageLines_(*page) : nullptr;
                if (!lines) {
                    continue;
                }
                auto cut = cutOf[i];
                cut.page = &outlines.emplace_back(page->outline());
                for (auto& geometry : lines->near(*page, cursorWorld, apertureRadiusWorld)) {
                    visibleEntities.push_back(&drawn.emplace_back(model::Entity{.geometry = std::move(geometry)}));
                    cutOf.push_back(cut);
                }
            }
        };
        const auto openMaps = [&](const geometry::Vec2& at, double reach, const model::SheetView* view) {
            if (!settings_.pageLines || !mapLines_) {
                return;
            }
            for (auto& geometry : mapLines_(at, reach)) {
                auto shown = view != nullptr ? model::geometryOnSheet(geometry, *view) : std::move(geometry);
                visibleEntities.push_back(&drawn.emplace_back(model::Entity{.geometry = std::move(shown)}));
                cutOf.emplace_back();
            }
        };
        openPages(0);
        if (document.currentSpace().isModel()) {
            openMaps(cursorWorld, apertureRadiusWorld, nullptr);
        }

        // On a sheet, also the objects of the model that a view shows here.
        const std::size_t ownCount = visibleEntities.size();
        geometry::BoundingBox seenFrame;
        auto seen = model::seenThroughView(document, cursorWorld, aperture);
        if (seen.view != nullptr) {
            seenFrame = seen.view->boundingBox().inflated(geometry::kDefaultEps);
            for (const auto& entity : seen.objects) {
                visibleEntities.push_back(&entity);
                cutOf.emplace_back();
                open(entity, [&](model::LayerId id) { return model::isLayerSeen(document, *seen.view, id); });
            }
            openPages(ownCount);
            openMaps(seen.view->toModel(cursorWorld), apertureRadiusWorld / seen.view->scale, seen.view);
        }

        // 1. Single-entity OSNAP modes
        for (std::size_t i = 0; i < visibleEntities.size(); ++i) {
            const auto* entity = visibleEntities[i];
            frame = i < ownCount ? nullptr : &seenFrame;
            cuts = {cutOf[i]};
            const auto offer = [&](const auto& item) {
                using T = std::decay_t<decltype(item)>;

                if constexpr (std::is_same_v<T, geometry::LineSegment>) {
                    if (settings_.endpoint) {
                        considerExact(SnapType::Endpoint, item.start, cursorWorld.distanceTo(item.start));
                        considerExact(SnapType::Endpoint, item.end, cursorWorld.distanceTo(item.end));
                    }
                    if (settings_.midpoint) {
                        const auto mid = item.midpoint();
                        considerExact(SnapType::Midpoint, mid, cursorWorld.distanceTo(mid));
                    }
                    if (settings_.perpendicular && referencePoint.has_value()) {
                        const double t = item.projectParameter(*referencePoint);
                        if (t >= -geometry::kDefaultEps && t <= 1.0 + geometry::kDefaultEps) {
                            const auto foot = item.pointAt(std::clamp(t, 0.0, 1.0));
                            considerExact(SnapType::Perpendicular, foot, cursorWorld.distanceTo(foot));
                        }
                    }
                } else if constexpr (std::is_same_v<T, geometry::ConstructionLine>) {
                    // As in AutoCAD, the base is the middle of a line with no ends.
                    const double toBase = cursorWorld.distanceTo(item.base);
                    if (item.ray ? settings_.endpoint : settings_.midpoint) {
                        considerExact(item.ray ? SnapType::Endpoint : SnapType::Midpoint, item.base, toBase);
                    }
                    if (settings_.perpendicular && referencePoint.has_value()) {
                        const double at = item.along(*referencePoint);
                        if (!item.ray || at >= -geometry::kDefaultEps) {
                            const auto foot = item.pointAt(at);
                            considerExact(SnapType::Perpendicular, foot, cursorWorld.distanceTo(foot));
                        }
                    }
                } else if constexpr (std::is_same_v<T, geometry::Circle>) {
                    if (settings_.center) {
                        const double dCenter = cursorWorld.distanceTo(item.center);
                        const double dRim = item.distanceToPoint(cursorWorld);
                        considerExact(SnapType::Center, item.center, dCenter);
                        considerRemote(SnapType::Center, item.center, dRim);
                    }
                    if (settings_.quadrant) {
                        for (const auto& q : item.quadrantPoints()) {
                            considerExact(SnapType::Quadrant, q, cursorWorld.distanceTo(q));
                        }
                    }
                    if (settings_.perpendicular && referencePoint.has_value()) {
                        const auto dir = (*referencePoint - item.center).normalized();
                        if (!geometry::isZero(dir.lengthSquared())) {
                            const auto p1 = item.center + dir * item.radius;
                            const auto p2 = item.center - dir * item.radius;
                            considerExact(SnapType::Perpendicular, p1, cursorWorld.distanceTo(p1));
                            considerExact(SnapType::Perpendicular, p2, cursorWorld.distanceTo(p2));
                        }
                    }
                    if (settings_.tangent && referencePoint.has_value()) {
                        considerTangents(tangentPoints(item.center, item.radius, *referencePoint), item.distanceToPoint(cursorWorld));
                    }
                } else if constexpr (std::is_same_v<T, geometry::Arc>) {
                    if (settings_.endpoint) {
                        const auto pStart = item.startPoint();
                        const auto pEnd = item.endPoint();
                        considerExact(SnapType::Endpoint, pStart, cursorWorld.distanceTo(pStart));
                        considerExact(SnapType::Endpoint, pEnd, cursorWorld.distanceTo(pEnd));
                    }
                    if (settings_.midpoint) {
                        const auto pMid = item.midPoint();
                        considerExact(SnapType::Midpoint, pMid, cursorWorld.distanceTo(pMid));
                    }
                    if (settings_.center) {
                        const double dCenter = cursorWorld.distanceTo(item.center);
                        const double dRim = item.distanceToPoint(cursorWorld);
                        considerExact(SnapType::Center, item.center, dCenter);
                        considerRemote(SnapType::Center, item.center, dRim);
                    }
                    if (settings_.quadrant) {
                        constexpr std::array<double, 4> kQuadDeg{0.0, 90.0, 180.0, 270.0};
                        for (double deg : kQuadDeg) {
                            const auto ang = geometry::Angle::fromDegrees(deg);
                            if (item.containsAngle(ang)) {
                                const auto q = item.center + geometry::Vec2::fromPolar(item.radius, ang);
                                considerExact(SnapType::Quadrant, q, cursorWorld.distanceTo(q));
                            }
                        }
                    }
                    if (settings_.tangent && referencePoint.has_value()) {
                        considerArcTangents(item);
                    }
                } else if constexpr (std::is_same_v<T, geometry::Point>) {
                    if (settings_.node) {
                        considerExact(SnapType::Node, item.position, cursorWorld.distanceTo(item.position));
                    }
                } else if constexpr (std::is_same_v<T, geometry::Table>) {
                    if (settings_.endpoint) {
                        for (const auto parts = item.parts(); const auto& line : parts.lines) {
                            for (const auto& p : {line.start, line.end}) {
                                considerExact(SnapType::Endpoint, p, cursorWorld.distanceTo(p));
                            }
                        }
                    }
                } else if constexpr (std::is_same_v<T, model::RasterImage>) {
                    if (settings_.endpoint) {
                        for (const auto& p : item.outline()) {
                            considerExact(SnapType::Endpoint, p, cursorWorld.distanceTo(p));
                        }
                    }
                } else if constexpr (std::is_same_v<T, geometry::Leader>) {
                    if (settings_.endpoint) {
                        for (const auto& p : item.gripPoints()) {
                            considerExact(SnapType::Endpoint, p, cursorWorld.distanceTo(p));
                        }
                    }
                } else if constexpr (std::is_same_v<T, geometry::Dimension>) {
                    if (settings_.node) {
                        for (const auto& p : item.definitionPoints()) {
                            considerExact(SnapType::Node, p, cursorWorld.distanceTo(p));
                        }
                    }
                    if (settings_.endpoint) {
                        for (const auto& p : item.lineEnds()) {
                            considerExact(SnapType::Endpoint, p, cursorWorld.distanceTo(p));
                        }
                    }
                } else if constexpr (std::is_same_v<T, geometry::Text> || std::is_same_v<T, model::Insert>) {
                    if (settings_.insertion) {
                        considerExact(SnapType::Insertion, item.position, cursorWorld.distanceTo(item.position));
                    }
                } else if constexpr (std::is_same_v<T, geometry::Ellipse>) {
                    const auto consider = [&](SnapType type, const geometry::Vec2& p) {
                        considerExact(type, p, cursorWorld.distanceTo(p));
                    };
                    if (settings_.endpoint && !item.isFull()) {
                        consider(SnapType::Endpoint, item.startPoint());
                        consider(SnapType::Endpoint, item.endPoint());
                    }
                    if (settings_.center) {
                        const double dCenter = cursorWorld.distanceTo(item.center);
                        const double dRim = item.distanceToPoint(cursorWorld);
                        considerExact(SnapType::Center, item.center, dCenter);
                        considerRemote(SnapType::Center, item.center, dRim);
                    }
                    if (settings_.quadrant) {
                        for (const auto& q : item.axisEnds()) {
                            if (item.containsParam(item.paramTowards(q))) {
                                consider(SnapType::Quadrant, q);
                            }
                        }
                    }
                    if (settings_.perpendicular && referencePoint.has_value()) {
                        for (const auto& p : item.perpendicularPointsFrom(*referencePoint)) {
                            consider(SnapType::Perpendicular, p);
                        }
                    }
                    if (settings_.tangent && referencePoint.has_value()) {
                        considerTangents(item.tangentPointsFrom(*referencePoint), item.distanceToPoint(cursorWorld));
                    }
                } else if constexpr (std::is_same_v<T, geometry::Spline>) {
                    const auto consider = [&](SnapType type, const geometry::Vec2& p) {
                        considerExact(type, p, cursorWorld.distanceTo(p));
                    };
                    if (settings_.endpoint && !item.closed) {
                        consider(SnapType::Endpoint, item.startPoint());
                        consider(SnapType::Endpoint, item.endPoint());
                    }
                    if (settings_.perpendicular && referencePoint.has_value()) {
                        for (const auto& p : item.perpendicularPointsFrom(*referencePoint)) {
                            consider(SnapType::Perpendicular, p);
                        }
                    }
                    if (settings_.tangent && referencePoint.has_value()) {
                        considerTangents(item.tangentPointsFrom(*referencePoint), item.distanceToPoint(cursorWorld));
                    }
                } else if constexpr (std::is_same_v<T, geometry::Polyline>) {
                    const std::size_t n = item.vertices.size();
                    const std::size_t segCount = item.segmentCount();
                    if (settings_.endpoint) {
                        for (const auto& v : item.vertices) {
                            considerExact(
                                SnapType::Endpoint,
                                v.position,
                                cursorWorld.distanceTo(v.position)
                            );
                        }
                    }
                    if (settings_.midpoint) {
                        for (std::size_t i = 0; i < segCount; ++i) {
                            const auto& v1 = item.vertices[i];
                            const auto& v2 = item.vertices[(i + 1) % n];
                            if (auto arcOpt = geometry::bulgeToArc(v1.position, v2.position, v1.bulge)) {
                                const auto mid = arcOpt->midPoint();
                                considerExact(SnapType::Midpoint, mid, cursorWorld.distanceTo(mid));
                            } else {
                                const auto mid = geometry::midpoint(v1.position, v2.position);
                                considerExact(SnapType::Midpoint, mid, cursorWorld.distanceTo(mid));
                            }
                        }
                    }
                    if (settings_.tangent && referencePoint.has_value()) {
                        for (std::size_t i = 0; i < segCount; ++i) {
                            const auto& v1 = item.vertices[i];
                            if (const auto arc = geometry::bulgeToArc(v1.position, item.vertices[(i + 1) % n].position, v1.bulge)) {
                                considerArcTangents(*arc);
                            }
                        }
                    }
                    if (settings_.geomCenter && item.closed && n >= 3) {
                        geometry::Vec2 centroid{0.0, 0.0};
                        for (const auto& v : item.vertices) {
                            centroid += v.position;
                        }
                        centroid = centroid / static_cast<double>(n);
                        const double dCenter = cursorWorld.distanceTo(centroid);
                        const double dEdge = item.distanceToPoint(cursorWorld);
                        considerExact(SnapType::GeomCenter, centroid, dCenter);
                        considerRemote(SnapType::GeomCenter, centroid, dEdge);
                    }
                    if (settings_.perpendicular && referencePoint.has_value()) {
                        for (std::size_t i = 0; i < segCount; ++i) {
                            const geometry::LineSegment seg{
                                item.vertices[i].position,
                                item.vertices[(i + 1) % n].position
                            };
                            const double t = seg.projectParameter(*referencePoint);
                            if (t >= -geometry::kDefaultEps && t <= 1.0 + geometry::kDefaultEps) {
                                const auto foot = seg.pointAt(std::clamp(t, 0.0, 1.0));
                                considerExact(SnapType::Perpendicular, foot, cursorWorld.distanceTo(foot));
                            }
                        }
                    }
                }
            };
            if (const auto* multiline = std::get_if<model::Multiline>(&entity->geometry)) {
                for (const auto pieces = multiline->pieces(); const auto& piece : pieces.lines) {
                    std::visit(offer, piece.shape);
                }
            } else if (const auto* region = std::get_if<geometry::Region>(&entity->geometry)) {
                for (const auto& loop : region->loops) {
                    offerSides(loop, offer);
                }
                if (settings_.geomCenter) {
                    const auto centroid = region->centroid();
                    considerExact(SnapType::GeomCenter, centroid, cursorWorld.distanceTo(centroid));
                    considerRemote(SnapType::GeomCenter, centroid, region->distanceToPoint(cursorWorld));
                }
            } else {
                std::visit(offer, entity->geometry);
            }

            // Text, dimensions, hatches and whole blocks are there to be picked, not to land on.
            if (settings_.nearest && !std::holds_alternative<geometry::Text>(entity->geometry)
                && !std::holds_alternative<model::Insert>(entity->geometry)
                && !std::holds_alternative<model::SheetView>(entity->geometry)
                && !std::holds_alternative<model::RasterImage>(entity->geometry)
                && !std::holds_alternative<geometry::Dimension>(entity->geometry)
                && !std::holds_alternative<geometry::Leader>(entity->geometry)
                && !std::holds_alternative<geometry::Table>(entity->geometry)
                && !std::holds_alternative<geometry::Hatch>(entity->geometry)) {
                const auto cp = entity->closestPoint(cursorWorld);
                const double d = cursorWorld.distanceTo(cp);
                if (d <= bestNearest.distance && cutOf[i].shows(cp)) {
                    bestNearest.type = SnapType::Nearest;
                    bestNearest.point = cp;
                    bestNearest.distance = d;
                }
            }
        }

        // 2. Pairwise Intersection OSNAP (only for entities whose inflated AABB contains cursorWorld)
        if (settings_.intersection) {
            std::vector<SimplePrimitive> nearbyPrimitives;
            std::vector<std::size_t> primitiveOf; // the entity each one comes from
            std::size_t ownPrimitives = 0;
            for (std::size_t i = 0; i < visibleEntities.size(); ++i) {
                const auto* entity = visibleEntities[i];
                if (model::searchBounds(entity->geometry).inflated(apertureRadiusWorld).contains(cursorWorld)) {
                    decomposeToPrimitives(entity->geometry, nearbyPrimitives);
                    primitiveOf.resize(nearbyPrimitives.size(), i);
                }
                if (i + 1 == ownCount) {
                    ownPrimitives = nearbyPrimitives.size();
                }
            }
            for (std::size_t i = 0; i < nearbyPrimitives.size(); ++i) {
                for (std::size_t j = i + 1; j < nearbyPrimitives.size(); ++j) {
                    frame = j < ownPrimitives ? nullptr : &seenFrame;
                    cuts = {cutOf[primitiveOf[i]], cutOf[primitiveOf[j]]};
                    const auto hits = intersectPrimitives(nearbyPrimitives[i], nearbyPrimitives[j]);
                    for (const auto& hit : hits) {
                        const double d = cursorWorld.distanceTo(hit);
                        // Give Intersection a tiny priority boost over Endpoint when they coincide
                        considerExact(SnapType::Intersection, hit, std::max(0.0, d - 1e-5));
                    }
                }
            }
        }
    }

    if (bestExact.isValid()) {
        return bestExact;
    }
    if (bestTangent.isValid()) {
        return bestTangent;
    }
    if (bestRemote.isValid()) {
        return bestRemote;
    }
    if (bestNearest.isValid()) {
        return bestNearest;
    }

    // 3. Grid Snap (F9) fallback when enabled
    if (settings_.gridSnapEnabled && gridStepWorld > geometry::kDefaultEps) {
        const auto ucs = document.ucs();
        const auto cursor = ucs.fromWorld(cursorWorld);
        const auto snappedGrid = ucs.toWorld({
            std::round(cursor.x / gridStepWorld) * gridStepWorld,
            std::round(cursor.y / gridStepWorld) * gridStepWorld
        });
        return SnapResult{
            SnapType::Grid,
            snappedGrid,
            cursorWorld.distanceTo(snappedGrid)
        };
    }

    return SnapResult{};
}

} // namespace pongocad::core::snap
