#include <pongocad/core/geometry/ConstructionLine.hpp>

#include <pongocad/core/geometry/Intersections.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace pongocad::core::geometry {

namespace {

constexpr double kEndless = std::numeric_limits<double>::infinity();

} // namespace

std::optional<ConstructionLine> ConstructionLine::through(const Vec2& base, const Vec2& point, bool ray) {
    if (areClose(base, point)) {
        return std::nullopt;
    }
    return ConstructionLine{base, (point - base).normalized(), ray};
}

BoundingBox ConstructionLine::reach() const noexcept {
    const auto side = [this](double from, double slope, bool upper) {
        if (slope > 0.0) {
            return upper ? kEndless : (ray ? from : -kEndless);
        }
        if (slope < 0.0) {
            return upper ? (ray ? from : kEndless) : -kEndless;
        }
        return from;
    };
    return {{side(base.x, direction.x, false), side(base.y, direction.y, false)},
            {side(base.x, direction.x, true), side(base.y, direction.y, true)}};
}

std::optional<LineSegment> ConstructionLine::within(const BoundingBox& box) const noexcept {
    if (!box.isValid()) {
        return std::nullopt;
    }
    double from = ray ? 0.0 : -kEndless;
    double to = kEndless;
    const auto clip = [&](double at, double slope, double low, double high) {
        if (std::abs(slope) < 1e-300) {
            return at >= low && at <= high;
        }
        const double a = (low - at) / slope;
        const double b = (high - at) / slope;
        from = std::max(from, std::min(a, b));
        to = std::min(to, std::max(a, b));
        return true;
    };
    if (!clip(base.x, direction.x, box.min.x, box.max.x) || !clip(base.y, direction.y, box.min.y, box.max.y)
        || from > to || !std::isfinite(from) || !std::isfinite(to)) {
        return std::nullopt;
    }
    return LineSegment{pointAt(from), pointAt(to)};
}

std::optional<LineSegment> ConstructionLine::near(const BoundingBox& box) const noexcept {
    return within(box.inflated(0.01 * (box.width() + box.height()) + 1e-3));
}

Vec2 ConstructionLine::closestPoint(const Vec2& point) const noexcept {
    const double t = along(point);
    return pointAt(ray ? std::max(t, 0.0) : t);
}

double ConstructionLine::distanceToPoint(const Vec2& point) const noexcept {
    return point.distanceTo(closestPoint(point));
}

std::optional<Vec2> intersect(const ConstructionLine& a, const ConstructionLine& b) noexcept {
    const auto p = intersectInfiniteLines(a.base, a.pointAt(1.0), b.base, b.pointAt(1.0));
    if (!p || (a.ray && a.along(*p) < -kDefaultEps) || (b.ray && b.along(*p) < -kDefaultEps)) {
        return std::nullopt;
    }
    return p;
}

} // namespace pongocad::core::geometry
