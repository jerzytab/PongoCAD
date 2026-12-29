#include <pongocad/core/model/PolylineEdit.hpp>

#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/geometry/Intersections.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <iterator>
#include <limits>
#include <numeric>
#include <utility>
#include <variant>
#include <vector>

namespace pongocad::core::model {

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

Nearest nearestTo(const Polyline& line, const Vec2& point) {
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

constexpr double kMeeting = 1e-6; ///< ends closer than that are one point

/// Where the segments from `a` to its end `enda` and from `endb` to `b` cross.
std::optional<Vec2> cornerOf(const Vec2& a, const Vec2& enda, const Vec2& endb, const Vec2& b, double gap) {
    const auto at = geo::intersectInfiniteLines(a, enda, endb, b);
    const bool fits = at && at->distanceTo(enda) <= gap && at->distanceTo(endb) <= gap
        && (*at - a).dot(enda - a) > 0.0 && (*at - b).dot(endb - b) > 0.0;
    return fits ? at : std::nullopt;
}

bool isStraight(const geo::PolylineVertex& from) { return std::abs(from.bulge) <= kStraight; }

/// The segment that fills a gap changes from one width to the other.
geo::PolylineVertex filling(const Polyline& line, const geo::PolylineVertex& next) {
    return {line.vertices.back().position, 0.0, line.vertices[line.vertices.size() - 2].endWidth, next.startWidth};
}

void append(Polyline& line, Polyline next, double gap) {
    const auto last = line.vertices.back().position;
    const auto& before = line.vertices[line.vertices.size() - 2];
    auto& first = next.vertices.front();
    if (last.distanceTo(first.position) > kMeeting) {
        const auto corner = isStraight(before) && isStraight(first)
            ? cornerOf(before.position, last, first.position, next.vertices[1].position, gap)
            : std::nullopt;
        if (corner) {
            first.position = *corner;
        } else {
            line.vertices.back() = filling(line, first);
            line.vertices.emplace_back(); // goes away below
        }
    }
    line.vertices.pop_back();
    line.vertices.insert(line.vertices.end(), next.vertices.begin(), next.vertices.end());
}

void joinEnds(Polyline& line, double gap) {
    const auto last = line.vertices.back().position;
    const auto& before = line.vertices[line.vertices.size() - 2];
    auto& first = line.vertices.front();
    const bool isRound = std::ranges::any_of(line.vertices, [](const auto& v) { return !isStraight(v); });
    if (line.vertices.size() < 4 && !isRound) {
        return; // there and back
    }
    line.closed = true;
    if (last.distanceTo(first.position) > kMeeting) {
        const auto corner = isStraight(before) && isStraight(first)
            ? cornerOf(before.position, last, first.position, line.vertices[1].position, gap)
            : std::nullopt;
        if (!corner) {
            line.vertices.back() = filling(line, first);
            return;
        }
        first.position = *corner;
    }
    line.vertices.pop_back();
}

/// An end of a piece: 0 is where it begins, 1 where it ends.
struct End {
    std::size_t piece{0};
    std::size_t side{0};
    Vec2 at{};
};

struct Meeting {
    std::size_t a{0};
    std::size_t b{0};
    double distance{0.0};
};

/// Pairs of ends within `gap`, the closest first.
std::vector<Meeting> meetingsOf(const std::vector<End>& ends, double gap) {
    // Of a crowd of ends only the closest matter; all pairs could fill the memory.
    constexpr std::size_t kMost = 16;
    std::vector<std::size_t> byX(ends.size());
    std::iota(byX.begin(), byX.end(), std::size_t{0});
    std::ranges::sort(byX, {}, [&](std::size_t i) { return ends[i].at.x; });
    std::vector<Meeting> out;
    std::vector<Meeting> near;
    for (std::size_t i = 0; i < byX.size(); ++i) {
        near.clear();
        const auto& from = ends[byX[i]];
        for (std::size_t j = i + 1; j < byX.size() && ends[byX[j]].at.x - from.at.x <= gap; ++j) {
            const auto& to = ends[byX[j]];
            if (const double distance = from.at.distanceTo(to.at); to.piece != from.piece && distance <= gap) {
                near.push_back({byX[i], byX[j], distance});
            }
        }
        const auto kept = static_cast<std::ptrdiff_t>(std::min(near.size(), kMost));
        std::ranges::partial_sort(near, near.begin() + kept, {}, &Meeting::distance);
        out.insert(out.end(), near.begin(), near.begin() + kept);
    }
    std::ranges::stable_sort(out, {}, &Meeting::distance);
    return out;
}

} // namespace

std::optional<geo::Spline> splineOf(const Polyline& line) {
    std::vector<Vec2> points;
    std::ranges::transform(distinctVertices(line), std::back_inserter(points), &geo::PolylineVertex::position);
    return points.size() < 3 ? std::nullopt : geo::Spline::fromControls(points, line.closed);
}

std::vector<JoinedPolyline> joinedPolylines(std::span<const Polyline> pieces, double gap) {
    gap = std::max(gap, kMeeting);
    std::vector<End> ends;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        if (!pieces[i].closed && pieces[i].vertices.size() > 1) {
            ends.push_back({i, 0, pieces[i].vertices.front().position});
            ends.push_back({i, 1, pieces[i].vertices.back().position});
        }
    }
    std::vector<std::array<std::optional<End>, 2>> linked(pieces.size());
    for (const auto& meeting : meetingsOf(ends, gap)) {
        const auto& a = ends[meeting.a];
        const auto& b = ends[meeting.b];
        if (!linked[a.piece][a.side] && !linked[b.piece][b.side]) {
            linked[a.piece][a.side] = b;
            linked[b.piece][b.side] = a;
        }
    }

    std::vector<JoinedPolyline> out;
    std::vector<bool> used(pieces.size(), false);
    for (std::size_t seed = 0; seed < pieces.size(); ++seed) {
        if (used[seed] || (!linked[seed][0] && !linked[seed][1])) {
            continue;
        }
        used[seed] = true;
        struct Part {
            std::size_t piece{0};
            bool turned{false};
        };
        std::deque<Part> chain{{seed, false}};
        bool isLoop = false;
        // Forwards from the end of the first piece, then backwards from its beginning.
        for (const std::size_t way : {std::size_t{1}, std::size_t{0}}) {
            for (auto next = linked[seed][way]; next && !isLoop; next = linked[next->piece][1 - next->side]) {
                if (used[next->piece]) {
                    isLoop = true;
                    break;
                }
                used[next->piece] = true;
                const Part part{next->piece, next->side == way};
                way == 1 ? chain.push_back(part) : chain.push_front(part);
            }
        }
        JoinedPolyline joined;
        for (const auto& part : chain) {
            auto piece = part.turned ? reversedPolyline(pieces[part.piece]) : pieces[part.piece];
            if (joined.sources.empty()) {
                joined.line = std::move(piece);
            } else {
                append(joined.line, std::move(piece), gap);
            }
            joined.sources.push_back(part.piece);
        }
        if (isLoop) {
            joinEnds(joined.line, gap);
        }
        std::ranges::sort(joined.sources);
        out.push_back(std::move(joined));
    }
    return out;
}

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
    const auto at = nearestSegment(line, point);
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

std::size_t nearestSegment(const Polyline& line, const Vec2& point) { return nearestTo(line, point).at; }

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

} // namespace pongocad::core::model
