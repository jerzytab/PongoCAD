#include <microcad/core/geometry/RegionFinder.hpp>

#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/geometry/Intersections.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <unordered_map>
#include <utility>

namespace microcad::core::geometry {

namespace {

constexpr double kJoinDistance = 1e-6;

/// A straight side or an arc of at most half a circle.
struct Side {
    Vec2 a;
    Vec2 b;
    double bulge{0.0};
    std::optional<Arc> arc{};

    Side(const Vec2& from, const Vec2& to, double bulgeValue)
        : a{from}, b{to}, bulge{bulgeValue}, arc{bulgeToArc(from, to, bulgeValue)} {}

    [[nodiscard]] BoundingBox box() const {
        return arc ? arc->boundingBox() : BoundingBox::fromTwoPoints(a, b);
    }
    [[nodiscard]] Vec2 closestPoint(const Vec2& p) const {
        return arc ? arc->closestPoint(p) : LineSegment{a, b}.closestPoint(p);
    }
    [[nodiscard]] double sweep() const { return arc ? 4.0 * std::atan(bulge) : 0.0; }
    /// 0 at a, 1 at b.
    [[nodiscard]] double paramOf(const Vec2& p) const {
        if (!arc) {
            return LineSegment{a, b}.projectParameter(p);
        }
        const double total = sweep();
        double turned = (p - arc->center).angle().radians() - (a - arc->center).angle().radians();
        turned = std::remainder(turned - total / 2.0, kTwoPi) + total / 2.0;
        return turned / total;
    }
    [[nodiscard]] Vec2 pointAt(double t) const {
        if (!arc) {
            return lerp(a, b, t);
        }
        return a.rotatedAround(arc->center, Angle::fromRadians(sweep() * t));
    }
};

void addSides(std::vector<Side>& out, const Vec2& a, const Vec2& b, double bulge) {
    const Side side{a, b, bulge};
    if (a.distanceTo(b) <= kJoinDistance && !side.arc) {
        return;
    }
    if (std::abs(bulge) <= 1.0) {
        out.push_back(side);
        return;
    }
    const Vec2 middle = side.pointAt(0.5);
    const double half = std::tan(std::atan(bulge) / 2.0);
    out.emplace_back(a, middle, half);
    out.emplace_back(middle, b, half);
}

std::vector<Vec2> crossings(const Side& s, const Side& t) {
    if (s.arc && t.arc) {
        return intersectArcArc(*s.arc, *t.arc);
    }
    if (s.arc) {
        return intersectSegmentArc(LineSegment{t.a, t.b}, *s.arc);
    }
    if (t.arc) {
        return intersectSegmentArc(LineSegment{s.a, s.b}, *t.arc);
    }
    return intersectSegments(LineSegment{s.a, s.b}, LineSegment{t.a, t.b});
}

/// Where each side has to be cut, as parameters.
std::vector<std::vector<double>> findCuts(const std::vector<Side>& sides) {
    std::vector<std::vector<double>> cuts(sides.size());
    std::vector<BoundingBox> boxes;
    boxes.reserve(sides.size());
    for (const auto& side : sides) {
        boxes.push_back(side.box().inflated(kJoinDistance));
    }
    std::vector<std::size_t> order(sides.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::sort(order, {}, [&](std::size_t i) { return boxes[i].min.x; });

    // Also catches T-junctions and sides lying on one another, where the
    // intersection formulas report nothing.
    const auto cutAtEnds = [&](std::size_t cut, const Side& by) {
        for (const Vec2& end : {by.a, by.b}) {
            if (sides[cut].closestPoint(end).distanceTo(end) <= kJoinDistance) {
                cuts[cut].push_back(sides[cut].paramOf(end));
            }
        }
    };
    std::vector<std::size_t> active;
    for (const std::size_t i : order) {
        std::erase_if(active, [&](std::size_t j) { return boxes[j].max.x < boxes[i].min.x; });
        for (const std::size_t j : active) {
            if (!boxes[i].intersects(boxes[j])) {
                continue;
            }
            for (const auto& p : crossings(sides[i], sides[j])) {
                cuts[i].push_back(sides[i].paramOf(p));
                cuts[j].push_back(sides[j].paramOf(p));
            }
            cutAtEnds(i, sides[j]);
            cutAtEnds(j, sides[i]);
        }
        active.push_back(i);
    }
    return cuts;
}

/// Gives points closer than kJoinDistance the same number.
class Nodes {
public:
    std::size_t at(const Vec2& p) {
        const auto cx = static_cast<std::int64_t>(std::floor(p.x / kCell));
        const auto cy = static_cast<std::int64_t>(std::floor(p.y / kCell));
        for (std::int64_t x = cx - 1; x <= cx + 1; ++x) {
            for (std::int64_t y = cy - 1; y <= cy + 1; ++y) {
                const auto [first, last] = cells_.equal_range(key(x, y));
                for (auto it = first; it != last; ++it) {
                    if (positions_[it->second].distanceTo(p) <= kCell) {
                        return it->second;
                    }
                }
            }
        }
        positions_.push_back(p);
        cells_.emplace(key(cx, cy), positions_.size() - 1);
        return positions_.size() - 1;
    }
    [[nodiscard]] const std::vector<Vec2>& positions() const noexcept { return positions_; }

private:
    static constexpr double kCell = 2.0 * kJoinDistance;

    static std::uint64_t key(std::int64_t x, std::int64_t y) noexcept {
        return static_cast<std::uint64_t>(x) * 0x9E3779B97F4A7C15ULL ^ static_cast<std::uint64_t>(y);
    }

    std::vector<Vec2> positions_;
    std::unordered_multimap<std::uint64_t, std::size_t> cells_;
};

struct Edge {
    std::size_t from;
    std::size_t to;
    double bulge;
    Vec2 middle;
};

struct Graph {
    std::vector<Vec2> nodes;
    std::vector<Edge> edges;
};

Graph makeGraph(const std::vector<Side>& sides) {
    auto cuts = findCuts(sides);
    Nodes nodes;
    Graph graph;
    std::unordered_multimap<std::uint64_t, std::size_t> known;
    for (std::size_t i = 0; i < sides.size(); ++i) {
        auto& params = cuts[i];
        std::erase_if(params, [](double t) { return !(t > 0.0 && t < 1.0); });
        params.push_back(0.0);
        params.push_back(1.0);
        std::ranges::sort(params);
        std::size_t previous = nodes.at(sides[i].a);
        double previousParam = 0.0;
        for (const double t : params) {
            const std::size_t node = nodes.at(t >= 1.0 ? sides[i].b : sides[i].pointAt(t));
            if (node == previous) {
                continue;
            }
            const double bulge = sides[i].arc ? std::tan(sides[i].sweep() * (t - previousParam) / 4.0) : 0.0;
            const Vec2 middle = sides[i].pointAt((t + previousParam) / 2.0);
            // Two sides lying on one another count once.
            const auto [low, high] = std::minmax(previous, node);
            const std::uint64_t key = static_cast<std::uint64_t>(low) << 32U | high;
            const auto [first, last] = known.equal_range(key);
            const bool repeated = std::any_of(first, last, [&](const auto& item) {
                return graph.edges[item.second].middle.distanceTo(middle) <= 4.0 * kJoinDistance;
            });
            if (!repeated) {
                known.emplace(key, graph.edges.size());
                graph.edges.push_back(Edge{previous, node, bulge, middle});
            }
            previous = node;
            previousParam = t;
        }
    }
    graph.nodes = nodes.positions();
    return graph;
}

/// Half-edge 2i runs along edge i, 2i + 1 against it. Every face is on the
/// left of its half-edges.
struct Walk {
    std::vector<std::size_t> next;
    std::vector<std::size_t> face;
    std::size_t faceCount{0};
};

std::size_t startOf(const Graph& graph, std::size_t half) {
    const auto& edge = graph.edges[half / 2];
    return half % 2 == 0 ? edge.from : edge.to;
}

double bulgeOf(const Graph& graph, std::size_t half) {
    const double bulge = graph.edges[half / 2].bulge;
    return half % 2 == 0 ? bulge : -bulge;
}

Walk walkFaces(const Graph& graph) {
    std::vector<std::vector<std::size_t>> leaving(graph.nodes.size());
    for (std::size_t h = 0; h < 2 * graph.edges.size(); ++h) {
        leaving[startOf(graph, h)].push_back(h);
    }
    Walk walk;
    walk.next.resize(2 * graph.edges.size());
    for (std::size_t node = 0; node < leaving.size(); ++node) {
        auto& around = leaving[node];
        const auto chordOf = [&](std::size_t h) { return graph.nodes[startOf(graph, h ^ 1U)] - graph.nodes[node]; };
        // Edges are ordered where they leave a small circle around the node:
        // at the node itself a line and an arc tangent to it look the same.
        double reach = std::numeric_limits<double>::infinity();
        for (const auto h : around) {
            reach = std::min(reach, chordOf(h).length() / 4.0);
        }
        std::vector<std::pair<double, std::size_t>> sorted;
        sorted.reserve(around.size());
        for (const auto h : around) {
            const Vec2 chord = chordOf(h);
            const double bulge = bulgeOf(graph, h);
            double angle = chord.angle().radians();
            if (bulge != 0.0) {
                const double sweep = 4.0 * std::atan(bulge);
                const double diameter = chord.length() / std::abs(std::sin(sweep / 2.0));
                angle += -sweep / 2.0 + std::copysign(std::asin(std::min(1.0, reach / diameter)), bulge);
            }
            sorted.emplace_back(Angle::fromRadians(angle).normalizedTwoPi().radians(), h);
        }
        std::ranges::sort(sorted);
        // Arriving along h^1, turn to the edge just clockwise of it.
        for (std::size_t i = 0; i < sorted.size(); ++i) {
            const auto clockwise = sorted[(i + sorted.size() - 1) % sorted.size()].second;
            walk.next[sorted[i].second ^ 1U] = clockwise;
        }
    }
    constexpr auto kNone = static_cast<std::size_t>(-1);
    walk.face.assign(walk.next.size(), kNone);
    for (std::size_t h = 0; h < walk.next.size(); ++h) {
        if (walk.face[h] != kNone) {
            continue;
        }
        for (std::size_t at = h; walk.face[at] == kNone; at = walk.next[at]) {
            walk.face[at] = walk.faceCount;
        }
        ++walk.faceCount;
    }
    return walk;
}

/// Leaves out vertices in the middle of straight sides.
Polyline simplified(const Polyline& loop) {
    Polyline out;
    out.closed = true;
    const std::size_t n = loop.vertices.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto& before = loop.vertices[(i + n - 1) % n];
        const auto& here = loop.vertices[i];
        const auto& after = loop.vertices[(i + 1) % n];
        const bool straight = isZero(before.bulge) && isZero(here.bulge)
            && (here.position - before.position).dot(after.position - here.position) > 0.0
            && LineSegment{before.position, after.position}.distanceToPoint(here.position) <= kDefaultEps;
        if (!straight) {
            out.vertices.push_back(here);
        }
    }
    return out;
}

} // namespace

RegionFinder::RegionFinder(std::span<const Polyline> curves) {
    std::vector<Side> sides;
    for (const auto& curve : curves) {
        const std::size_t n = curve.vertices.size();
        for (std::size_t i = 0; i < curve.segmentCount(); ++i) {
            addSides(sides, curve.vertices[i].position, curve.vertices[(i + 1) % n].position, curve.vertices[i].bulge);
        }
    }
    auto graph = makeGraph(sides);

    // An edge with the same face on both sides bounds nothing.
    auto walk = walkFaces(graph);
    std::vector<Edge> kept;
    for (std::size_t i = 0; i < graph.edges.size(); ++i) {
        if (walk.face[2 * i] != walk.face[2 * i + 1]) {
            kept.push_back(graph.edges[i]);
        }
    }
    if (kept.size() != graph.edges.size()) {
        graph.edges = std::move(kept);
        walk = walkFaces(graph);
    }

    std::vector<std::size_t> group(graph.nodes.size());
    std::iota(group.begin(), group.end(), std::size_t{0});
    const auto find = [&](std::size_t i) {
        while (group[i] != i) {
            group[i] = group[group[i]];
            i = group[i];
        }
        return i;
    };
    for (const auto& edge : graph.edges) {
        group[find(edge.from)] = find(edge.to);
    }

    std::vector<bool> done(walk.faceCount, false);
    for (std::size_t h = 0; h < walk.next.size(); ++h) {
        if (done[walk.face[h]]) {
            continue;
        }
        done[walk.face[h]] = true;
        Polyline loop;
        loop.closed = true;
        std::size_t at = h;
        do {
            loop.vertices.emplace_back(graph.nodes[startOf(graph, at)], bulgeOf(graph, at));
            at = walk.next[at];
        } while (at != h);
        Face face;
        face.area = signedArea(loop);
        face.outline = simplified(loop);
        face.box = face.outline.boundingBox();
        face.group = find(startOf(graph, h));
        faces_.push_back(std::move(face));
    }
}

const RegionFinder::Face* RegionFinder::faceAt(const Vec2& point, std::optional<std::size_t> ignoredGroup) const {
    const Face* best = nullptr;
    for (const auto& face : faces_) {
        if (face.area > 0.0 && (best == nullptr || face.area < best->area) && face.group != ignoredGroup
            && face.box.contains(point) && isInsideLoops(std::span{&face.outline, 1}, point)) {
            best = &face;
        }
    }
    return best;
}

std::vector<Polyline> RegionFinder::withIslands(const Face& outer) const {
    std::vector<Polyline> loops{outer.outline};
    for (const auto& face : faces_) {
        // Groups do not touch, so one vertex tells where the whole one is.
        if (face.area < 0.0 && face.group != outer.group && outer.box.containsBox(face.box)
            && faceAt(face.outline.vertices.front().position, face.group) == &outer) {
            loops.push_back(face.outline);
        }
    }
    return loops;
}

std::optional<std::vector<Polyline>> RegionFinder::regionAt(const Vec2& point) const {
    const Face* outer = faceAt(point);
    return outer != nullptr ? std::optional{withIslands(*outer)} : std::nullopt;
}

std::vector<std::vector<Polyline>> RegionFinder::areas() const {
    std::vector<std::vector<Polyline>> out;
    for (const auto& face : faces_) {
        if (face.area > 0.0) {
            out.push_back(withIslands(face));
        }
    }
    return out;
}

std::vector<Polyline> RegionFinder::outlines() const {
    std::vector<Polyline> out;
    for (const auto& face : faces_) {
        if (face.area < 0.0) {
            out.push_back(face.outline);
        }
    }
    return out;
}

} // namespace microcad::core::geometry
