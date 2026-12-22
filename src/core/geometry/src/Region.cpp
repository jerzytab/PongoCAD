#include <microcad/core/geometry/Region.hpp>

#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <cmath>
#include <limits>

namespace microcad::core::geometry {

namespace {

/// Twice the first moments of the area within a loop, about `origin`; the sign
/// is that of signedArea().
Vec2 momentsOf(const Polyline& loop, const Vec2& origin) {
    Vec2 moments{};
    const std::size_t n = loop.vertices.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto& from = loop.vertices[i];
        const Vec2 a = from.position - origin;
        const Vec2 b = loop.vertices[(i + 1) % n].position - origin;
        moments += (a + b) * (a.cross(b) / 3.0);
        if (const auto arc = bulgeToArc(from.position, loop.vertices[(i + 1) % n].position, from.bulge)) {
            // The segment between the arc and its chord.
            const double sweep = std::abs(4.0 * std::atan(from.bulge));
            const double cap = arc->radius * arc->radius * (sweep - std::sin(sweep)); // twice its area
            const double half = std::sin(sweep / 2.0);
            // Moment of the segment about the centre of the arc, along its axis.
            const double reach = 4.0 / 3.0 * arc->radius * arc->radius * arc->radius * half * half * half;
            const Vec2 axis = (arc->midPoint() - arc->center).normalized();
            const Vec2 moment = (arc->center - origin) * cap + axis * reach;
            moments += from.bulge > 0.0 ? moment : moment * -1.0;
        }
    }
    return moments;
}

} // namespace

double lengthOf(const Polyline& line) noexcept {
    double total = 0.0;
    const std::size_t n = line.vertices.size();
    for (std::size_t i = 0; i < line.segmentCount(); ++i) {
        const auto& a = line.vertices[i];
        const auto& b = line.vertices[(i + 1) % n];
        const auto arc = bulgeToArc(a.position, b.position, a.bulge);
        total += arc ? arc->length() : a.position.distanceTo(b.position);
    }
    return total;
}

double Region::area() const noexcept {
    double total = 0.0;
    for (const auto& loop : loops) {
        total += signedArea(loop);
    }
    return std::abs(total);
}

double Region::perimeter() const noexcept {
    double total = 0.0;
    for (const auto& loop : loops) {
        total += lengthOf(loop);
    }
    return total;
}

Vec2 Region::centroid() const noexcept {
    const Vec2 origin = boundingBox().center();
    Vec2 moments{};
    double twice = 0.0;
    for (const auto& loop : loops) {
        moments += momentsOf(loop, origin);
        twice += 2.0 * signedArea(loop);
    }
    return isZero(twice) ? origin : origin + moments / twice;
}

bool Region::contains(const Vec2& point) const {
    return isInsideLoops(loops, point);
}

std::vector<Vec2> Region::gripPoints() const {
    return {centroid()};
}

Region Region::withGripMoved(std::size_t grip, const Vec2& to) const {
    if (grip != 0) {
        return *this;
    }
    const Vec2 delta = to - centroid();
    return withPointsMoved([&](const Vec2& p) { return p + delta; });
}

BoundingBox Region::boundingBox() const noexcept {
    BoundingBox box;
    for (const auto& loop : loops) {
        box.expandToInclude(loop.boundingBox());
    }
    return box;
}

Vec2 Region::closestPoint(const Vec2& point) const noexcept {
    Vec2 best = point;
    double bestDistance = std::numeric_limits<double>::infinity();
    for (const auto& loop : loops) {
        const Vec2 p = loop.closestPoint(point);
        if (const double d = p.distanceTo(point); d < bestDistance) {
            bestDistance = d;
            best = p;
        }
    }
    return best;
}

double Region::distanceToPoint(const Vec2& point) const noexcept {
    return closestPoint(point).distanceTo(point);
}

Region regionWithin(const Polyline& loop) {
    return combined(std::span{&loop, 1}, {}, RegionOperation::Union);
}

} // namespace microcad::core::geometry
