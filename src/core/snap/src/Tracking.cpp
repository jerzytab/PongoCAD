#include <microcad/core/snap/Tracking.hpp>

#include <microcad/core/geometry/Intersections.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/SeenThrough.hpp>

#include <algorithm>
#include <cmath>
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
    const double step = options.polarStepDegrees > 0.0 ? options.polarStepDegrees : 90.0;
    for (const auto& p : points) {
        if (options.alignment) {
            for (double deg = 0.0; deg < 360.0 - 1e-9; deg += step) {
                rays.push_back(TrackingRay{
                    p.point, Vec2::fromPolar(1.0, geo::Angle::fromDegrees(deg)), TrackingKind::Alignment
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

} // namespace microcad::core::snap
