#include <microcad/core/model/PolylineEdit.hpp>

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <numeric>
#include <utility>
#include <variant>
#include <vector>

namespace microcad::core::model {

namespace {

namespace geo = geometry;
using geo::Polyline;
using geo::Vec2;

constexpr double kStraight = 1e-9; ///< bulge

/// Where the segment that begins at the vertex `at` ends.
std::size_t after(const Polyline& line, std::size_t at) {
    return (at + 1) % line.vertices.size();
}

/// From -pi to pi.
double angleBetween(const Vec2& from, const Vec2& to) {
    return std::atan2(from.cross(to), from.dot(to));
}

/// Of the arc that sets off along `tangent` and ends `chord` further.
double bulgeOf(const Vec2& tangent, const Vec2& chord) {
    return std::tan(0.5 * angleBetween(tangent, chord));
}

/// The segment beginning at `at`, seen from a point.
struct Nearest {
    std::size_t at{0};
    double distance{std::numeric_limits<double>::max()};
};

Nearest nearestSegment(const Polyline& line, const Vec2& point) {
    Nearest best;
    for (std::size_t i = 0; i < line.segmentCount(); ++i) {
        const auto& from = line.vertices[i];
        const auto& to = line.vertices[after(line, i)].position;
        const auto arc = geo::bulgeToArc(from.position, to, from.bulge);
        const auto on = arc ? arc->closestPoint(point) : geo::LineSegment{from.position, to}.closestPoint(point);
        if (const double distance = on.distanceTo(point); distance < best.distance) {
            best = {i, distance};
        }
    }
    return best;
}

/// Without vertices on top of the one before, that have no direction.
std::vector<geo::PolylineVertex> distinctVertices(const Polyline& line) {
    std::vector<geo::PolylineVertex> out;
    for (const auto& vertex : line.vertices) {
        if (!out.empty() && geo::areClose(out.back().position, vertex.position)) {
            out.pop_back(); // the later one begins the segment that goes on
        }
        out.push_back(vertex);
    }
    if (line.closed && out.size() > 1 && geo::areClose(out.front().position, out.back().position)) {
        out.pop_back();
    }
    return out;
}

/// The direction at `b` of the circle through all three.
Vec2 tangentThrough(const Vec2& a, const Vec2& b, const Vec2& c) {
    // An inversion around b turns the circle into a line parallel to its tangent there.
    const auto in = (b - a) / (b - a).lengthSquared();
    const auto out = (c - b) / (c - b).lengthSquared();
    const auto sum = in + out;
    // There and back the same way there is no circle: turn round sideways.
    return sum.length() > 1e-9 * (in.length() + out.length()) ? sum.normalized() : in.perpCcw().normalized();
}

/// The direction at the other end of an arc over `chord`.
Vec2 mirrored(const Vec2& tangent, const Vec2& chord) {
    const auto along = chord.normalized();
    return along * (2.0 * along.dot(tangent)) - tangent;
}

/// One arc, or two that meet smoothly, leaving and arriving in the given directions.
void addArcs(
    std::vector<geo::PolylineVertex>& out, const geo::PolylineVertex& start, const Vec2& leaving, const Vec2& to, const Vec2& arriving
) {
    const Vec2& from = start.position;
    const auto chord = to - from;
    const double first = angleBetween(leaving, chord);
    const double second = angleBetween(chord, arriving);
    if (geo::isZero(first - second, 1e-9)) {
        out.emplace_back(from, std::abs(first) < kStraight ? 0.0 : std::tan(0.5 * first), start.startWidth, start.endWidth);
        return;
    }
    // The joint of the two arcs, whose tangents at `from` and `to` are equally long.
    const auto sum = leaving + arriving;
    const double a = 2.0 * (1.0 - leaving.dot(arriving));
    const double b = chord.dot(sum);
    const double c = chord.lengthSquared();
    const double root = std::sqrt(b * b + a * c);
    const double reach = b >= 0.0 ? c / (b + root) : (root - b) / a;
    if (!std::isfinite(reach)) { // leaves straight away from the end
        out.emplace_back(from, 0.0, start.startWidth, start.endWidth);
        return;
    }
    const auto joint = geo::midpoint(from, to) + (leaving - arriving) * (0.5 * reach);
    const double width = std::midpoint(start.startWidth, start.endWidth);
    out.emplace_back(from, bulgeOf(leaving, joint - from), start.startWidth, width);
    out.emplace_back(joint, bulgeOf(to - joint, arriving), width, start.endWidth);
}

} // namespace

std::optional<Polyline> polylineOf(const EntityGeometry& geometry) {
    if (const auto* line = std::get_if<Polyline>(&geometry)) {
        return line->vertices.size() < 2 ? std::nullopt : std::optional{*line};
    }
    Polyline out;
    if (const auto* line = std::get_if<geo::LineSegment>(&geometry)) {
        out.vertices = {{line->start}, {line->end}};
        return out;
    }
    if (const auto* arc = std::get_if<geo::Arc>(&geometry)) {
        out.vertices = {{arc->startPoint(), std::tan(arc->sweepAngle().radians() / 4.0)}, {arc->endPoint()}};
        return out;
    }
    return std::nullopt;
}

std::optional<Polyline> closedPolyline(Polyline line) {
    if (line.vertices.size() > 2 && geo::areClose(line.vertices.front().position, line.vertices.back().position)) {
        line.vertices.pop_back();
    } else if (!line.closed) {
        // The new segment is as wide as the last one ends.
        const double width = line.vertices.size() > 1 ? line.vertices[line.vertices.size() - 2].endWidth : 0.0;
        line.vertices.back() = {line.vertices.back().position, 0.0, width, width};
    }
    const bool isRound = std::ranges::any_of(line.vertices, [](const auto& v) { return std::abs(v.bulge) > kStraight; });
    if (line.vertices.size() < 3 && !isRound) {
        return std::nullopt;
    }
    line.closed = true;
    return line;
}

Polyline openedPolyline(Polyline line) {
    line.closed = false;
    line.vertices.back().bulge = 0.0;
    return line;
}

Polyline reversedPolyline(const Polyline& line) {
    Polyline out;
    out.closed = line.closed;
    const std::size_t count = line.vertices.size();
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t old = count - 1 - i;
        // The bulge and the widths belong to the vertex a segment begins at, now its other end.
        const auto& segment = line.vertices[(old + count - 1) % count];
        const bool isThere = old > 0 || line.closed;
        out.vertices.emplace_back(
            line.vertices[old].position, isThere ? -segment.bulge : 0.0, isThere ? segment.endWidth : 0.0, isThere ? segment.startWidth : 0.0
        );
    }
    return out;
}

std::optional<Polyline> withVertexAt(const Polyline& line, const Vec2& point) {
    if (line.vertices[nearestVertex(line, point)].position.distanceTo(point) <= geo::kDefaultEps) {
        return std::nullopt;
    }
    auto out = line;
    const auto at = nearestSegment(line, point).at;
    const auto& from = line.vertices[at];
    const auto to = line.vertices[after(line, at)].position;
    const auto arc = geo::bulgeToArc(from.position, to, from.bulge);
    const auto on = arc ? arc->closestPoint(point) : point;
    if (!line.closed) {
        // Nothing but the end is near, or the point lies on beyond it.
        const auto isPast = [&](const Vec2& end, const Vec2& other) {
            return arc ? geo::areClose(on, end) : (point - end).dot(end - other) > 0.0;
        };
        if (at == 0 && isPast(from.position, to)) {
            out.vertices.insert(out.vertices.begin(), geo::PolylineVertex{point, 0.0, from.startWidth, from.startWidth});
            return out;
        }
        if (at + 2 == line.vertices.size() && isPast(to, from.position)) {
            out.vertices.back() = {to, 0.0, from.endWidth, from.endWidth};
            out.vertices.emplace_back(point);
            return out;
        }
    }
    const auto widthUpTo = [&](double part) { return std::lerp(from.startWidth, from.endWidth, part); };
    double part = from.position.distanceTo(on) / (from.position.distanceTo(on) + on.distanceTo(to));
    geo::PolylineVertex added{on};
    if (arc) {
        if (geo::areClose(on, from.position) || geo::areClose(on, to)) {
            return std::nullopt;
        }
        const double whole = 4.0 * std::atan(from.bulge);
        const auto turned = ((on - arc->center).angle() - (from.position - arc->center).angle()) * (whole < 0.0 ? -1.0 : 1.0);
        const double first = std::copysign(turned.normalizedTwoPi().radians(), whole);
        part = first / whole;
        out.vertices[at].bulge = std::tan(first / 4.0);
        added.bulge = std::tan((whole - first) / 4.0);
    }
    added.startWidth = out.vertices[at].endWidth = widthUpTo(part);
    added.endWidth = from.endWidth;
    out.vertices.insert(std::next(out.vertices.begin(), static_cast<std::ptrdiff_t>(at) + 1), added);
    return out;
}

std::size_t nearestVertex(const Polyline& line, const Vec2& point) {
    const auto found = std::ranges::min_element(line.vertices, {}, [&](const auto& v) { return v.position.distanceTo(point); });
    return static_cast<std::size_t>(std::distance(line.vertices.begin(), found));
}

std::optional<Polyline> withoutVertex(const Polyline& line, std::size_t at) {
    const std::size_t count = line.vertices.size();
    if (at >= count || count <= (line.closed ? 3u : 2u)) {
        return std::nullopt;
    }
    auto out = line;
    if (line.closed || (at > 0 && at + 1 < count)) {
        const std::size_t before = (at + count - 1) % count;
        const auto& in = line.vertices[before];
        const auto& gone = line.vertices[at];
        const auto first = geo::bulgeToArc(in.position, gone.position, in.bulge);
        const auto second = geo::bulgeToArc(gone.position, line.vertices[after(line, at)].position, gone.bulge);
        const double sweep = std::atan(in.bulge) + std::atan(gone.bulge); // a quarter of it
        const bool isOneArc = first && second && in.bulge * gone.bulge > 0.0
            && geo::areClose(first->center, second->center, 1e-6 * first->radius) && std::abs(sweep) < 0.5 * geo::kPi - 1e-6;
        out.vertices[before].bulge = isOneArc ? std::tan(sweep) : 0.0;
        out.vertices[before].endWidth = gone.endWidth;
    }
    out.vertices.erase(std::next(out.vertices.begin(), static_cast<std::ptrdiff_t>(at)));
    if (!out.closed) {
        out.vertices.back().bulge = 0.0;
    }
    return out;
}

std::optional<Polyline> fittedWithArcs(const Polyline& line) {
    const auto vertices = distinctVertices(line);
    const std::size_t count = vertices.size();
    const auto at = [&](std::size_t i) -> const Vec2& { return vertices[i % count].position; };
    if (count < 3) {
        return std::nullopt;
    }
    std::vector<Vec2> tangents(count);
    for (std::size_t i = 0; i < count; ++i) {
        if (line.closed || (i > 0 && i + 1 < count)) {
            tangents[i] = tangentThrough(at(i + count - 1), at(i), at(i + 1));
        }
    }
    if (!line.closed) {
        tangents.front() = mirrored(tangents[1], at(1) - at(0));
        tangents.back() = mirrored(tangents[count - 2], at(count - 1) - at(count - 2));
    }
    Polyline out;
    out.closed = line.closed;
    for (std::size_t i = 0; i + (line.closed ? 0u : 1u) < count; ++i) {
        const std::size_t next = (i + 1) % count;
        addArcs(out.vertices, vertices[i], tangents[i], at(next), tangents[next]);
    }
    if (!line.closed) {
        out.vertices.emplace_back(vertices.back().position);
    }
    return out;
}

Polyline straightenedPolyline(Polyline line) {
    for (auto& vertex : line.vertices) {
        vertex.bulge = 0.0;
    }
    return line;
}

} // namespace microcad::core::model
