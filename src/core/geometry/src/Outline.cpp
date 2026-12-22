#include <microcad/core/geometry/Outline.hpp>

#include <microcad/core/geometry/Primitives.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace microcad::core::geometry {

namespace {

/// Whether the segments have a point in common.
bool meet(const LineSegment& a, const LineSegment& b, double eps) noexcept {
    const auto sideOf = [](const LineSegment& s, const Vec2& p) { return (s.end - s.start).cross(p - s.start); };
    const double a1 = sideOf(b, a.start);
    const double a2 = sideOf(b, a.end);
    const double b1 = sideOf(a, b.start);
    const double b2 = sideOf(a, b.end);
    if (((a1 > 0.0 && a2 < 0.0) || (a1 < 0.0 && a2 > 0.0)) && ((b1 > 0.0 && b2 < 0.0) || (b1 < 0.0 && b2 > 0.0))) {
        return true;
    }
    return a.distanceToPoint(b.start) <= eps || a.distanceToPoint(b.end) <= eps || b.distanceToPoint(a.start) <= eps
        || b.distanceToPoint(a.end) <= eps;
}

LineSegment side(std::span<const Vec2> outline, std::size_t i) noexcept {
    return {outline[i], outline[(i + 1) % outline.size()]};
}

} // namespace

bool isSimpleOutline(std::span<const Vec2> outline) noexcept {
    const auto n = outline.size();
    if (n < 3) {
        return false;
    }
    const auto box = BoundingBox::fromPoints(outline);
    const double size = std::max(box.width(), box.height());
    if (!std::isfinite(size)) {
        return false;
    }
    const double eps = size * 1e-9;
    double area = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        area += (outline[i] - outline[0]).cross(outline[(i + 1) % n] - outline[0]) / 2.0;
    }
    if (!(std::abs(area) > size * eps)) {
        return false;
    }
    for (std::size_t i = 0; i < n; ++i) {
        const auto own = side(outline, i);
        const auto& corner = outline[(i + 2) % n];
        // The next side shares a corner; it must not run back over this one.
        if (own.length() <= eps || own.distanceToPoint(corner) <= eps || side(outline, (i + 1) % n).distanceToPoint(own.start) <= eps) {
            return false;
        }
        for (std::size_t j = i + 2; j < n; ++j) {
            if ((j + 1) % n != i && meet(own, side(outline, j), eps)) {
                return false;
            }
        }
    }
    return true;
}

bool isInsideOutline(std::span<const Vec2> outline, const Vec2& point, double eps) noexcept {
    bool inside = false;
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const auto s = side(outline, i);
        if (s.distanceToPoint(point) <= eps) {
            return true;
        }
        if ((s.start.y > point.y) != (s.end.y > point.y)
            && point.x < s.start.x + (point.y - s.start.y) * (s.end.x - s.start.x) / (s.end.y - s.start.y)) {
            inside = !inside;
        }
    }
    return inside;
}

bool outlineTouchesBox(std::span<const Vec2> outline, const BoundingBox& box) noexcept {
    if (outline.empty() || !BoundingBox::fromPoints(outline).intersects(box)) {
        return false;
    }
    if (std::ranges::any_of(outline, [&](const Vec2& p) { return box.contains(p); })) {
        return true;
    }
    // No corner is in the box: it lies inside, or a side goes through it.
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const auto s = side(outline, i);
        const auto step = s.end - s.start;
        double from = 0.0;
        double to = 1.0;
        const auto cut = [&](double start, double by, double low, double high) {
            if (by == 0.0) {
                return start >= low && start <= high;
            }
            const double t1 = (low - start) / by;
            const double t2 = (high - start) / by;
            from = std::max(from, std::min(t1, t2));
            to = std::min(to, std::max(t1, t2));
            return from <= to;
        };
        if (cut(s.start.x, step.x, box.min.x, box.max.x) && cut(s.start.y, step.y, box.min.y, box.max.y)) {
            return true;
        }
    }
    const Vec2 within{std::clamp(outline[0].x, box.min.x, box.max.x), std::clamp(outline[0].y, box.min.y, box.max.y)};
    return isInsideOutline(outline, within);
}

} // namespace microcad::core::geometry
