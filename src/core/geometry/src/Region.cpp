#include <microcad/core/geometry/Region.hpp>

#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <cmath>
#include <limits>
#include <optional>
#include <utility>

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

namespace {

/// Closed, with the bulges given; empty when there is nothing in it.
void addPiece(std::vector<Region>& out, std::vector<PolylineVertex> vertices) {
    Polyline loop;
    loop.closed = true;
    loop.vertices = std::move(vertices);
    if (auto region = regionWithin(loop); !region.loops.empty()) {
        out.push_back(std::move(region));
    }
}

void addDisc(std::vector<Region>& out, const Vec2& center, double radius) {
    const Vec2 east{radius, 0.0};
    addPiece(out, {{center + east, 1.0}, {center - east, 1.0}});
}

/// Halves joined first, so that most steps are small.
Region unionOf(std::span<const Region> pieces) {
    if (pieces.empty()) {
        return {};
    }
    if (pieces.size() == 1) {
        return pieces.front();
    }
    const auto half = pieces.size() / 2;
    return combined(unionOf(pieces.first(half)).loops, unionOf(pieces.subspan(half)).loops, RegionOperation::Union);
}

/// What an edge sweeps when it moves to its right (or left) by `distance`,
/// and the corners between the edges.
void addSwept(std::vector<Region>& out, const Polyline& loop, bool toRight, double distance) {
    struct Edge {
        PolylineVertex from;
        Vec2 to;
        std::optional<Arc> arc;
        Vec2 leaving;  ///< unit tangents
        Vec2 arriving;
    };
    std::vector<Edge> edges;
    const std::size_t n = loop.vertices.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto& from = loop.vertices[i];
        const Vec2 to = loop.vertices[(i + 1) % n].position;
        const double length = from.position.distanceTo(to);
        if (length <= kDefaultEps) {
            continue;
        }
        const Vec2 chord = (to - from.position) / length;
        const Angle half = Angle::fromRadians(2.0 * std::atan(from.bulge));
        edges.push_back({from, to, bulgeToArc(from.position, to, from.bulge),
                         chord.rotated(Angle{} - half), chord.rotated(half)});
    }
    const auto sideOf = [&](const Vec2& tangent) { return toRight ? tangent.perpCcw() * -distance : tangent.perpCcw() * distance; };
    for (std::size_t i = 0; i < edges.size(); ++i) {
        const auto& [from, to, arc, leaving, arriving] = edges[i];
        // On its inner side an arc shrinks, down to its centre at most.
        const bool inwards = arc && (from.bulge > 0.0) != toRight;
        if (inwards && distance >= arc->radius - kDefaultEps) {
            addPiece(out, {from, {to, 0.0}, {arc->center, 0.0}});
            addDisc(out, from.position, distance);
            addDisc(out, to, distance);
        } else {
            addPiece(out, {from, {to, 0.0}, {to + sideOf(arriving), -from.bulge}, {from.position + sideOf(leaving), 0.0}});
        }
        const auto& next = edges[(i + 1) % edges.size()];
        const double turn = std::atan2(arriving.cross(next.leaving), arriving.dot(next.leaving));
        const bool opens = std::abs(turn) > kPi - 1e-9 || (toRight ? turn > 1e-9 : turn < -1e-9);
        if (!opens) {
            continue;
        }
        const Vec2 a = sideOf(arriving);
        const Vec2 b = sideOf(next.leaving);
        const double along = 1.0 + a.dot(b) / (distance * distance);
        constexpr double kSharpest = 0.02; // the tip at ten distances from the corner
        if (!arc && !next.arc && along > kSharpest) {
            addPiece(out, {{to, 0.0}, {to + a, 0.0}, {to + (a + b) / along, 0.0}, {to + b, 0.0}});
        } else {
            const double sweep = toRight ? std::abs(turn) : -std::abs(turn);
            addPiece(out, {{to, 0.0}, {to + a, std::tan(sweep / 4.0)}, {to + b, 0.0}});
        }
    }
}

} // namespace

Region Region::offset(double distance) const {
    if (isZero(distance)) {
        return *this;
    }
    double turned = 0.0; // the area lies to the left of the edges, or of all to the right
    for (const auto& loop : loops) {
        turned += signedArea(loop);
    }
    const bool outwards = distance > 0.0;
    std::vector<Region> swept;
    for (const auto& loop : loops) {
        addSwept(swept, loop, (turned > 0.0) == outwards, std::abs(distance));
    }
    return combined(loops, unionOf(swept).loops, outwards ? RegionOperation::Union : RegionOperation::Subtract);
}

} // namespace microcad::core::geometry
