#include <microcad/core/snap/Tracking.hpp>

#include <microcad/core/geometry/Intersections.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/SeenThrough.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>
#include <variant>

namespace microcad::core::snap {

namespace geo = geometry;
using geo::Vec2;

bool TrackingPoints::toggle(const TrackedPoint& point, double tolerance) {
    const auto same = [&](const TrackedPoint& p) { return p.point.distanceTo(point.point) <= tolerance; };
    if (std::erase_if(points_, same) > 0) {
        return false;
    }
    if (points_.size() == kMaxPoints) {
        points_.erase(points_.begin());
    }
    points_.push_back(point);
    return true;
}

void TrackingPoints::clear() noexcept {
    points_.clear();
}

std::span<const TrackedPoint> TrackingPoints::points() const noexcept {
    return points_;
}

bool TrackingPoints::empty() const noexcept {
    return points_.empty();
}

std::vector<Vec2> extensionDirectionsAt(const model::Document& document, const Vec2& endpoint, double tolerance) {
    std::vector<Vec2> out;
    const auto addIfEnd = [&](const Vec2& a, const Vec2& b) {
        // Segment a -> b; an end at `endpoint` extends away from the other end.
        if (a.distanceTo(b) <= tolerance) {
            return;
        }
        std::optional<Vec2> dir;
        if (b.distanceTo(endpoint) <= tolerance) {
            dir = (b - a).normalized();
        } else if (a.distanceTo(endpoint) <= tolerance) {
            dir = (a - b).normalized();
        }
        const bool known = dir && std::ranges::any_of(out, [&](const Vec2& d) { return d.distanceTo(*dir) <= 1e-9; });
        if (dir && !known) {
            out.push_back(*dir);
        }
    };
    const geo::BoundingBox box{endpoint - Vec2{tolerance, tolerance}, endpoint + Vec2{tolerance, tolerance}};
    auto near = document.queryEntities(box);
    const auto seen = model::seenThroughView(document, endpoint, box);
    for (const auto& entity : seen.objects) {
        near.push_back(&entity);
    }
    for (const auto* entity : near) {
        if (const auto* line = std::get_if<geo::LineSegment>(&entity->geometry)) {
            addIfEnd(line->start, line->end);
        } else if (const auto* poly = std::get_if<geo::Polyline>(&entity->geometry)) {
            if (poly->closed || poly->vertices.size() < 2) {
                continue; // a closed polyline has no free ends
            }
            const auto& v = poly->vertices;
            if (geo::isZero(v.front().bulge)) {
                addIfEnd(v[1].position, v[0].position);
            }
            if (geo::isZero(v[v.size() - 2].bulge)) {
                addIfEnd(v[v.size() - 2].position, v.back().position);
            }
        }
    }
    return out;
}

namespace {

std::vector<TrackingRay> raysOf(std::span<const TrackedPoint> points, const TrackingOptions& options) {
    std::vector<TrackingRay> rays;
    if (options.from) {
        for (const auto& curve : options.parallelTo) {
            if (const auto* line = std::get_if<geo::LineSegment>(&curve.shape)) {
                for (const double sign : {1.0, -1.0}) {
                    rays.push_back(TrackingRay{*options.from, line->direction() * sign, TrackingKind::Parallel});
                }
            }
        }
    }
    const double step = options.polarStepDegrees > 0.0 ? options.polarStepDegrees : 90.0;
    for (const auto& p : points) {
        if (options.alignment) {
            for (double deg = 0.0; deg < 360.0 - 1e-9; deg += step) {
                rays.push_back(TrackingRay{
                    p.point, Vec2::fromPolar(1.0, geo::Angle::fromDegrees(options.axisDegrees + deg)), TrackingKind::Alignment
                });
            }
        }
        if (options.extension) {
            for (const auto& dir : p.extensions) {
                rays.push_back(TrackingRay{p.point, dir, TrackingKind::Extension});
            }
        }
    }
    return rays;
}

} // namespace

std::optional<TrackingHit> findTracking(
    std::span<const TrackedPoint> points,
    const Vec2& cursor,
    double aperture,
    const TrackingOptions& options
) {
    const auto rays = raysOf(points, options);

    // Rays that pass near the cursor, ahead of their origin and not right on it.
    struct Near {
        std::size_t ray;
        double along;
        double off;
    };
    std::vector<Near> near;
    for (std::size_t i = 0; i < rays.size(); ++i) {
        const Vec2 rel = cursor - rays[i].origin;
        const double along = rel.dot(rays[i].direction);
        const double off = std::abs(rel.cross(rays[i].direction));
        if (along > aperture && off <= aperture) {
            near.push_back(Near{i, along, off});
        }
    }
    if (near.empty()) {
        return std::nullopt;
    }

    // Two rays from different points crossing near the cursor win.
    std::optional<TrackingHit> crossing;
    double crossingDistance = aperture;
    for (std::size_t a = 0; a < near.size(); ++a) {
        for (std::size_t b = a + 1; b < near.size(); ++b) {
            const auto& r1 = rays[near[a].ray];
            const auto& r2 = rays[near[b].ray];
            if (r1.origin.distanceTo(r2.origin) <= 1e-9) {
                continue;
            }
            const auto hit = geo::intersectInfiniteLines(r1.origin, r1.origin + r1.direction, r2.origin, r2.origin + r2.direction);
            if (!hit || (*hit - r1.origin).dot(r1.direction) <= 0.0 || (*hit - r2.origin).dot(r2.direction) <= 0.0) {
                continue;
            }
            const double d = hit->distanceTo(cursor);
            if (d <= crossingDistance) {
                crossingDistance = d;
                crossing = TrackingHit{*hit, TrackingKind::Crossing, {r1, r2}, 0.0, 0.0};
            }
        }
    }
    if (crossing) {
        return crossing;
    }

    const auto best = std::ranges::min_element(near, {}, &Near::off);
    const auto& ray = rays[best->ray];
    return TrackingHit{
        ray.origin + ray.direction * best->along,
        ray.kind,
        {ray},
        best->along,
        ray.direction.angle().normalizedTwoPi().degrees(),
    };
}

bool HeldCurve::sameAs(const HeldCurve& other) const {
    if (shape.index() != other.shape.index()) {
        return false;
    }
    if (const auto* line = std::get_if<geo::LineSegment>(&shape)) {
        const auto& second = std::get<geo::LineSegment>(other.shape);
        return geo::areClose(line->start, second.start) && geo::areClose(line->end, second.end);
    }
    const auto& circle = std::get<geo::Circle>(shape);
    const auto& second = std::get<geo::Circle>(other.shape);
    return geo::areClose(circle.center, second.center) && geo::isClose(circle.radius, second.radius);
}

namespace {

/// The nearest line or arc looked at so far.
class NearestCurve {
public:
    NearestCurve(const Vec2& cursor, double aperture) : cursor_{cursor}, reach_{aperture} {}

    /// Only what `shows` tells to be seen counts from now on.
    void limit(std::function<bool(const Vec2&)> shows) { shows_ = std::move(shows); }

    void look(const model::EntityGeometry& geometry) {
        if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
            if (!geo::areClose(line->start, line->end)) {
                offer(*line, line->pointAt(std::clamp(line->projectParameter(cursor_), 0.0, 1.0)));
            }
        } else if (const auto* endless = std::get_if<geo::ConstructionLine>(&geometry)) {
            const double along = endless->along(cursor_);
            offer(
                geo::LineSegment{endless->base, endless->base + endless->direction},
                endless->pointAt(endless->ray ? std::max(along, 0.0) : along)
            );
        } else if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
            offer(*circle, circle->closestPoint(cursor_));
        } else if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
            offer(geo::Circle{arc->center, arc->radius}, arc->closestPoint(cursor_), *arc);
        } else if (std::holds_alternative<geo::Polyline>(geometry) || std::holds_alternative<geo::Region>(geometry)
            || std::holds_alternative<model::Multiline>(geometry)) {
            for (const auto& piece : model::explodeGeometry(geometry)) {
                look(piece);
            }
        }
    }
    [[nodiscard]] const std::optional<HeldCurve>& found() const noexcept { return found_; }

private:
    void offer(const auto& shape, const Vec2& at, const std::optional<geo::Arc>& arc = {}) {
        if (const double distance = at.distanceTo(cursor_); distance <= reach_ && (!shows_ || shows_(at))) {
            reach_ = distance;
            found_ = HeldCurve{shape, at, arc};
        }
    }

    Vec2 cursor_;
    double reach_;
    std::optional<HeldCurve> found_;
    std::function<bool(const Vec2&)> shows_{};
};

/// The dotted way from the nearer end of a line to a point beyond it.
std::optional<TrackingRay> wayTo(const HeldCurve& curve, const Vec2& point) {
    const auto* line = std::get_if<geo::LineSegment>(&curve.shape);
    if (line == nullptr) {
        return std::nullopt;
    }
    const double t = line->projectParameter(point);
    if (t >= 0.0 && t <= 1.0) {
        return std::nullopt;
    }
    return TrackingRay{t > 1.0 ? line->end : line->start, line->direction() * (t > 1.0 ? 1.0 : -1.0), TrackingKind::Apparent};
}

std::vector<Vec2> crossingsOf(const HeldCurve& a, const HeldCurve& b) {
    const auto* lineA = std::get_if<geo::LineSegment>(&a.shape);
    const auto* lineB = std::get_if<geo::LineSegment>(&b.shape);
    if (lineA != nullptr && lineB != nullptr) {
        const auto p = geo::intersectInfiniteLines(lineA->start, lineA->end, lineB->start, lineB->end);
        return p ? std::vector{*p} : std::vector<Vec2>{};
    }
    if (lineA == nullptr && lineB == nullptr) {
        return geo::intersectCircleCircle(std::get<geo::Circle>(a.shape), std::get<geo::Circle>(b.shape));
    }
    const auto& line = lineA != nullptr ? *lineA : *lineB;
    return geo::intersectLineCircle(line.start, line.end, std::get<geo::Circle>((lineA != nullptr ? b : a).shape));
}

} // namespace

std::optional<HeldCurve> curveAt(const model::Document& document, const Vec2& cursor, double aperture) {
    const geo::BoundingBox box{cursor - Vec2{aperture, aperture}, cursor + Vec2{aperture, aperture}};
    NearestCurve nearest{cursor, aperture};
    const auto look = [&](const model::Entity& entity, const auto& isShown) {
        if (std::holds_alternative<model::Insert>(entity.geometry)) {
            const auto parts = model::clippedPartsNear(entity, box);
            for (std::size_t i = 0; i < parts.entities.size(); ++i) {
                const auto& part = parts.entities[i];
                if (isShown(part.layerId) && model::searchBounds(part.geometry).intersects(box)) {
                    nearest.limit([&](const Vec2& p) { return parts.shows(parts.clipOf[i], p); });
                    nearest.look(part.geometry);
                }
            }
            nearest.limit({});
        } else if (isShown(entity.layerId)) {
            nearest.look(entity.geometry);
        }
    };
    for (const auto* entity : document.queryEntities(box)) {
        look(*entity, [&](model::LayerId id) {
            const auto* layer = document.findLayer(id);
            return layer == nullptr || (layer->visible && !layer->frozen);
        });
    }
    const auto seen = model::seenThroughView(document, cursor, box);
    for (const auto& entity : seen.objects) {
        look(entity, [&](model::LayerId id) { return model::isLayerSeen(document, *seen.view, id); });
    }
    return nearest.found();
}

void holdCurve(std::vector<HeldCurve>& held, const HeldCurve& curve) {
    constexpr std::size_t kMostCurves = 4;
    std::erase_if(held, [&](const HeldCurve& c) { return c.sameAs(curve); });
    held.push_back(curve);
    if (held.size() > kMostCurves) {
        held.erase(held.begin());
    }
}

std::optional<TrackingHit> findApparentIntersection(std::span<const HeldCurve> curves, const Vec2& cursor, double aperture) {
    std::optional<TrackingHit> best;
    for (std::size_t a = 0; a < curves.size(); ++a) {
        for (std::size_t b = a + 1; b < curves.size(); ++b) {
            for (const auto& p : crossingsOf(curves[a], curves[b])) {
                const double distance = p.distanceTo(cursor);
                if (distance > aperture) {
                    continue;
                }
                aperture = distance;
                best = TrackingHit{p, TrackingKind::Apparent, {}, 0.0, 0.0};
                for (const auto* curve : {&curves[a], &curves[b]}) {
                    if (const auto way = wayTo(*curve, p)) {
                        best->rays.push_back(*way);
                    }
                }
            }
        }
    }
    return best;
}

} // namespace microcad::core::snap
