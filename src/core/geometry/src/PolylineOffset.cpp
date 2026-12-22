#include <microcad/core/geometry/PolylineOffset.hpp>

#include "PlanarGraph.hpp"

#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/geometry/Intersections.hpp>
#include <microcad/core/geometry/Region.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <unordered_map>
#include <utility>

namespace microcad::core::geometry {

namespace {

/// A side of the polyline and what becomes of it when moved.
struct Track {
    Vec2 from;    ///< of the polyline itself
    Vec2 to;
    Vec2 leaving; ///< unit tangents at the ends
    Vec2 arriving;
    std::optional<Vec2> center{}; ///< of an arc
    double radius{0.0};           ///< moved
    double sweep{0.0};            ///< > 0: counter-clockwise
    Vec2 start{};                 ///< moved
    Vec2 end{};
    bool gone{false};             ///< an arc that shrank to nothing
    // The part in use; 0 to 1 is the whole, beyond that it is lengthened.
    double first{0.0};
    double last{1.0};

    [[nodiscard]] double paramOf(const Vec2& p, bool ahead) const {
        if (!center) {
            const Vec2 along = end - start;
            return (p - start).dot(along) / along.lengthSquared();
        }
        // Within a turn on: forwards from the start, or backwards from the end.
        const auto turnFrom = [&](const Vec2& origin) {
            const Vec2 a = origin - *center;
            const Vec2 b = p - *center;
            return std::atan2(a.cross(b), a.dot(b)) * (sweep > 0.0 ? 1.0 : -1.0);
        };
        const double whole = std::abs(sweep);
        double turn = ahead ? turnFrom(start) : -turnFrom(end);
        if (turn < 0.0) {
            turn += kTwoPi;
        }
        return ahead ? turn / whole : 1.0 - turn / whole;
    }
    [[nodiscard]] Vec2 pointAt(double t) const {
        return center ? start.rotatedAround(*center, Angle::fromRadians(sweep * t)) : lerp(start, end, t);
    }
};

std::vector<Vec2> meetings(const Track& a, const Track& b) {
    if (a.center && b.center) {
        return intersectCircleCircle(Circle{*a.center, a.radius}, Circle{*b.center, b.radius});
    }
    if (a.center) {
        return intersectLineCircle(b.start, b.end, Circle{*a.center, a.radius});
    }
    if (b.center) {
        return intersectLineCircle(a.start, a.end, Circle{*b.center, b.radius});
    }
    const auto p = intersectInfiniteLines(a.start, a.end, b.start, b.end);
    return p ? std::vector{*p} : std::vector<Vec2>{};
}

std::vector<Track> tracksOf(const Polyline& line, double toLeft) {
    std::vector<Track> out;
    const std::size_t n = line.vertices.size();
    for (std::size_t i = 0; i < line.segmentCount(); ++i) {
        const auto& from = line.vertices[i];
        const Vec2 to = line.vertices[(i + 1) % n].position;
        const double length = from.position.distanceTo(to);
        if (length <= kDefaultEps) {
            continue;
        }
        const Vec2 chord = (to - from.position) / length;
        Track track{from.position, to, chord, chord};
        if (const auto arc = bulgeToArc(from.position, to, from.bulge)) {
            const Angle half = Angle::fromRadians(2.0 * std::atan(from.bulge));
            track.leaving = chord.rotated(Angle{} - half);
            track.arriving = chord.rotated(half);
            track.center = arc->center;
            track.sweep = 4.0 * std::atan(from.bulge);
            track.radius = arc->radius - std::copysign(toLeft, toLeft * track.sweep);
            track.gone = track.radius <= kJoinDistance;
        }
        track.start = track.from + track.leaving.perpCcw() * toLeft;
        track.end = track.to + track.arriving.perpCcw() * toLeft;
        out.push_back(track);
    }
    return out;
}

/// Which side of the line the point is on: 1 left, -1 right.
double sideOf(const std::vector<Track>& tracks, bool closed, const Vec2& point) {
    double nearest = std::numeric_limits<double>::infinity();
    double side = 1.0;
    for (std::size_t i = 0; i < tracks.size(); ++i) {
        const auto& t = tracks[i];
        Vec2 foot;
        Vec2 along = t.leaving;
        if (t.center) {
            const double bulge = std::tan(t.sweep / 4.0);
            foot = bulgeToArc(t.from, t.to, bulge)->closestPoint(point);
            along = (foot - *t.center).perpCcw() * (t.sweep > 0.0 ? 1.0 : -1.0);
        } else {
            foot = LineSegment{t.from, t.to}.closestPoint(point);
        }
        // At a corner both sides count.
        if (areClose(foot, t.to) && (closed || i + 1 < tracks.size())) {
            along = t.arriving + tracks[(i + 1) % tracks.size()].leaving;
        } else if (areClose(foot, t.from) && (closed || i > 0)) {
            along = t.leaving + tracks[(i + tracks.size() - 1) % tracks.size()].arriving;
        }
        if (const double d = foot.distanceTo(point); d < nearest - kDefaultEps) {
            nearest = d;
            side = along.cross(point - foot) >= 0.0 ? 1.0 : -1.0;
        }
    }
    return side;
}

/// What two lengthened neighbours take in at their corner. Nothing else may be
/// there, and where a flank reaches the line it is over.
class Spike {
public:
    Spike(const Track& a, const Track& b, const Polyline& line) {
        const Vec2 tip = a.pointAt(a.last);
        const double bulgeA = a.center ? std::tan(a.sweep * (a.last - 1.0) / 4.0) : 0.0;
        const double bulgeB = b.center ? std::tan(b.sweep * -b.first / 4.0) : 0.0;
        outline_.closed = true;
        outline_.vertices = {{a.to, 0.0}, {a.end, bulgeA}, {tip, bulgeB}, {b.start, 0.0}};
        area_.loops = {outline_};
        box_ = outline_.boundingBox();

        std::vector<Side> flankA;
        std::vector<Side> flankB;
        addSides(flankA, a.end, tip, bulgeA);
        addSides(flankB, tip, b.start, bulgeB);
        std::vector<Side> sides;
        for (std::size_t i = 0; i < line.segmentCount(); ++i) {
            const auto& from = line.vertices[i];
            sides.clear();
            addSides(sides, from.position, line.vertices[(i + 1) % line.vertices.size()].position, from.bulge);
            for (const auto& side : sides) {
                if (!box_.intersects(side.box())) {
                    continue;
                }
                for (const auto& flank : flankA) {
                    for (const auto& p : crossings(flank, side)) {
                        lastOfA_ = std::min(lastOfA_, a.paramOf(p, true));
                    }
                }
                for (const auto& flank : flankB) {
                    for (const auto& p : crossings(flank, side)) {
                        firstOfB_ = std::max(firstOfB_, b.paramOf(p, false));
                    }
                }
            }
        }
    }

    [[nodiscard]] bool takesIn(const Vec2& p) const {
        return box_.contains(p) && area_.contains(p) && outline_.distanceToPoint(p) > kJoinDistance;
    }
    [[nodiscard]] double lastOfA() const { return lastOfA_; }
    [[nodiscard]] double firstOfB() const { return firstOfB_; }

private:
    Polyline outline_{};
    Region area_{};
    BoundingBox box_{};
    double lastOfA_{std::numeric_limits<double>::infinity()};
    double firstOfB_{-std::numeric_limits<double>::infinity()};
};

/// One polyline out of the edges, whose arcs and lines of the same side are
/// made one again.
class Chain {
public:
    explicit Chain(const Graph& graph, const std::vector<std::size_t>& pieceOf) : graph_{graph}, pieceOf_{pieceOf} {}

    [[nodiscard]] Polyline made(std::vector<std::size_t> edges, bool closed) const {
        if (closed) {
            // From where one side ends and another begins.
            for (std::size_t i = 0; i < edges.size(); ++i) {
                if (pieceOf(edges[i]) != pieceOf(edges[(i + edges.size() - 1) % edges.size()])) {
                    std::ranges::rotate(edges, edges.begin() + static_cast<std::ptrdiff_t>(i));
                    break;
                }
            }
        }
        Polyline out;
        out.closed = closed;
        for (std::size_t i = 0; i < edges.size(); ++i) {
            const auto& edge = graph_.edges[edges[i]];
            if (i > 0 && pieceOf(edges[i]) == pieceOf(edges[i - 1])) {
                double& bulge = out.vertices.back().bulge;
                bulge = std::tan(std::atan(bulge) + std::atan(edge.bulge));
            } else {
                out.vertices.emplace_back(graph_.nodes[edge.from], edge.bulge);
            }
        }
        if (!closed) {
            out.vertices.emplace_back(graph_.nodes[graph_.edges[edges.back()].to]);
        }
        return out;
    }

private:
    [[nodiscard]] std::size_t pieceOf(std::size_t edge) const { return pieceOf_[graph_.edges[edge].side]; }

    const Graph& graph_;
    const std::vector<std::size_t>& pieceOf_;
};

/// Where a line crosses itself or ends, what comes near is not cut by the rest of the
/// result, so it is cut by all that lies at the distance.
void addCutters(std::vector<Side>& sides, const Polyline& line, const std::vector<Track>& otherSide, double distance) {
    std::vector<Side> own;
    for (const auto& t : otherSide) {
        addSides(own, t.from, t.to, t.center ? std::tan(t.sweep / 4.0) : 0.0);
    }
    if (line.closed && makeGraph(own).edges.size() == own.size()) {
        return;
    }
    for (const auto& t : otherSide) {
        if (!t.gone) {
            addSides(sides, t.start, t.end, t.center ? std::tan(t.sweep / 4.0) : 0.0);
        }
    }
    for (const auto& v : line.vertices) {
        const Vec2 right = v.position + Vec2{distance, 0.0};
        const Vec2 left = v.position - Vec2{distance, 0.0};
        addSides(sides, right, left, 1.0);
        addSides(sides, left, right, 1.0);
    }
}

} // namespace

bool isLeftOf(const Polyline& line, const Vec2& point) {
    return sideOf(tracksOf(line, 1.0), line.closed, point) > 0.0;
}

std::vector<Polyline> offsetPolyline(const Polyline& line, double distance, const Vec2& sidePoint) {
    distance = std::abs(distance);
    if (distance <= kJoinDistance) {
        return {};
    }
    const double side = isLeftOf(line, sidePoint) ? 1.0 : -1.0;
    auto tracks = tracksOf(line, side * distance);
    const std::size_t n = tracks.size();
    if (n == 0) {
        return {};
    }

    // Meet the next one: shortened where the line turns towards the side it
    // moves to, lengthened where it turns away.
    struct Corner {
        bool meets{false};
        bool opens{false};
    };
    std::vector<Corner> corners(n);
    const std::size_t cornerCount = line.closed ? n : n - 1;
    for (std::size_t i = 0; i < cornerCount; ++i) {
        auto& a = tracks[i];
        auto& b = tracks[(i + 1) % n];
        const double turn = std::atan2(a.arriving.cross(b.leaving), a.arriving.dot(b.leaving));
        const bool smooth = a.end.distanceTo(b.start) <= kJoinDistance;
        corners[i].opens = !smooth && (turn * side < 0.0 || std::abs(turn) > kPi - 1e-9);
        if (a.gone || b.gone || smooth) {
            continue;
        }
        double least = std::numeric_limits<double>::infinity();
        double last = 1.0;
        double first = 0.0;
        for (const auto& p : meetings(a, b)) {
            double s = 0.0;
            double t = 0.0;
            if (corners[i].opens) {
                s = a.paramOf(p, true);
                t = b.paramOf(p, false);
                // An arc may grow by half a turn at most.
                const bool fits = s > 1.0 - 1e-9 && t < 1e-9
                    && (!a.center || (s - 1.0) * std::abs(a.sweep) < kPi) && (!b.center || -t * std::abs(b.sweep) < kPi);
                if (!fits) {
                    continue;
                }
            } else {
                s = a.paramOf(p, false);
                t = b.paramOf(p, true);
                if (s < -1e-9 || s > 1.0 + 1e-9 || t < -1e-9 || t > 1.0 + 1e-9) {
                    continue;
                }
            }
            if (const double away = p.distanceTo(a.end) + p.distanceTo(b.start); away < least) {
                least = away;
                last = s;
                first = t;
            }
        }
        if (std::isfinite(least)) {
            corners[i].meets = true;
            a.last = last;
            b.first = first;
        }
    }
    // Shortened from both ends past the middle: nothing is right about it, but
    // the pieces that are too near will go later on.
    for (std::size_t i = 0; i < n; ++i) {
        if (tracks[i].first > tracks[i].last) {
            const std::size_t before = (i + n - 1) % n;
            if (!corners[i].opens) {
                corners[i].meets = false;
                tracks[i].last = 1.0;
                tracks[(i + 1) % n].first = 0.0;
            }
            if (!corners[before].opens) {
                corners[before].meets = false;
                tracks[i].first = 0.0;
                tracks[before].last = 1.0;
            }
        }
    }

    // All of it in one line; links through the corners are too near to stay.
    std::vector<Side> sides;
    std::vector<std::size_t> pieceOf; // by side
    std::size_t pieces = 0;
    std::vector<std::optional<std::size_t>> trackOf; // by side
    std::vector<bool> isLink;
    const auto add = [&](const Vec2& a, const Vec2& b, double bulge, bool link, std::optional<std::size_t> track = {}) {
        addSides(sides, a, b, bulge);
        if (sides.size() > pieceOf.size()) {
            pieceOf.resize(sides.size(), pieces);
            isLink.resize(sides.size(), link);
            trackOf.resize(sides.size(), track);
            ++pieces;
        }
    };
    for (std::size_t i = 0; i < n; ++i) {
        const auto& a = tracks[i];
        const Vec2 end = a.gone ? a.to : a.pointAt(a.last);
        if (a.gone) {
            add(a.from, a.to, 0.0, true);
        } else {
            add(a.pointAt(a.first), end, a.center ? std::tan(a.sweep * (a.last - a.first) / 4.0) : 0.0, false, i);
        }
        if (i >= cornerCount || corners[i].meets) {
            continue;
        }
        const auto& b = tracks[(i + 1) % n];
        const Vec2 next = b.gone ? b.from : b.pointAt(b.first);
        if (corners[i].opens && !a.gone && !b.gone) {
            const double turn = std::atan2(a.arriving.cross(b.leaving), a.arriving.dot(b.leaving));
            add(end, next, std::tan(-side * std::abs(turn) / 4.0), false);
        } else if (end.distanceTo(next) > kJoinDistance) {
            add(end, a.to, 0.0, true);
            add(a.to, next, 0.0, true);
        }
    }

    addCutters(sides, line, tracksOf(line, -side * distance), distance);
    isLink.resize(sides.size(), true);
    pieceOf.resize(sides.size(), pieces);
    trackOf.resize(sides.size());
    // Where each track is over because its spike goes through the line.
    std::vector<double> firsts(n, -std::numeric_limits<double>::infinity());
    std::vector<double> lasts(n, std::numeric_limits<double>::infinity());
    std::vector<Spike> spikes;
    for (std::size_t i = 0; i < cornerCount; ++i) {
        if (corners[i].opens && corners[i].meets) {
            const auto& spike = spikes.emplace_back(tracks[i], tracks[(i + 1) % n], line);
            lasts[i] = spike.lastOfA();
            firsts[(i + 1) % n] = spike.firstOfB();
        }
    }
    const auto allowed = [&](const Edge& edge) {
        if (const auto& of = trackOf[edge.side]) {
            const auto& track = tracks[*of];
            const double at = track.paramOf(edge.middle, true);
            const double fromEnd = track.paramOf(edge.middle, false);
            const bool past = at > 1.0 && at <= track.last && at > lasts[*of];
            const bool before = fromEnd < 0.0 && fromEnd >= track.first && fromEnd < firsts[*of];
            if (past || before) {
                return false;
            }
        }
        return std::ranges::none_of(spikes, [&](const Spike& s) { return s.takesIn(edge.middle); });
    };

    const auto graph = makeGraph(sides);
    // Room for rounding only: near a slight bend what is wrong is hardly nearer.
    const double least = distance - 1e-9 * (1.0 + distance);
    std::vector<bool> kept(graph.edges.size());
    std::unordered_multimap<std::size_t, std::size_t> leaving; // by node
    std::vector<int> arrivals(graph.nodes.size(), 0);
    for (std::size_t i = 0; i < graph.edges.size(); ++i) {
        const auto& edge = graph.edges[i];
        kept[i] = !isLink[edge.side] && line.distanceToPoint(edge.middle) >= least && allowed(edge);
        if (kept[i]) {
            leaving.emplace(edge.from, i);
            ++arrivals[edge.to];
        }
    }

    std::vector<std::vector<std::size_t>> chains;
    std::vector<bool> used(graph.edges.size(), false);
    const auto follow = [&](std::size_t start) {
        auto& edges = chains.emplace_back();
        for (std::optional<std::size_t> at = start; at;) {
            used[*at] = true;
            edges.push_back(*at);
            const auto node = graph.edges[*at].to;
            if (node == graph.edges[start].from) {
                break;
            }
            // Straight on where the line crosses itself.
            std::optional<std::size_t> next;
            const auto [low, high] = leaving.equal_range(node);
            for (auto it = low; it != high; ++it) {
                if (!used[it->second] && (!next || it->second == *at + 1)) {
                    next = it->second;
                }
            }
            at = next;
        }
    };
    // Loose ends first, so that none is taken from its middle.
    for (const bool loose : {true, false}) {
        for (std::size_t i = 0; i < graph.edges.size(); ++i) {
            if (kept[i] && !used[i] && (!loose || arrivals[graph.edges[i].from] == 0)) {
                follow(i);
            }
        }
    }

    // A piece so short that rounding decided about it leaves a gap: bridge it.
    constexpr double kGap = 1e-4;
    const auto startOf = [&](std::size_t chain) { return graph.nodes[graph.edges[chains[chain].front()].from]; };
    const auto endOf = [&](std::size_t chain) { return graph.nodes[graph.edges[chains[chain].back()].to]; };
    const auto isLoop = [&](std::size_t chain) {
        return chains[chain].size() > 1 && startOf(chain).distanceTo(endOf(chain)) <= kGap;
    };
    for (std::size_t i = 0; i < chains.size(); ++i) {
        for (std::size_t j = 0; j < chains.size() && !chains[i].empty() && !isLoop(i);) {
            if (j != i && !chains[j].empty() && !isLoop(j) && endOf(i).distanceTo(startOf(j)) <= kGap) {
                chains[i].insert(chains[i].end(), chains[j].begin(), chains[j].end());
                chains[j].clear();
                j = 0;
            } else {
                ++j;
            }
        }
    }

    std::vector<Polyline> out;
    const Chain maker{graph, pieceOf};
    for (std::size_t i = 0; i < chains.size(); ++i) {
        if (chains[i].empty()) {
            continue;
        }
        const bool closes = isLoop(i);
        auto made = maker.made(chains[i], closes);
        if (closes ? std::abs(signedArea(made)) > kDefaultEps : !line.closed && startOf(i).distanceTo(endOf(i)) > kGap) {
            out.push_back(std::move(made));
        }
    }
    return out;
}

} // namespace microcad::core::geometry
