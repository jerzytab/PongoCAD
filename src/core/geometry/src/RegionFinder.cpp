#include <microcad/core/geometry/RegionFinder.hpp>

#include "PlanarGraph.hpp"

#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/geometry/Region.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <utility>

namespace microcad::core::geometry {

namespace {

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

namespace {

/// One arc in place of neighbouring arcs of the same circle.
Polyline withArcsJoined(const Polyline& loop) {
    Polyline out;
    out.closed = true;
    const std::size_t n = loop.vertices.size();
    const auto arcFrom = [&](std::size_t i) {
        return bulgeToArc(loop.vertices[i].position, loop.vertices[(i + 1) % n].position, loop.vertices[i].bulge);
    };
    const auto continues = [&](std::size_t before, std::size_t i) {
        const auto a = arcFrom(before);
        const auto b = arcFrom(i);
        return a && b && loop.vertices[before].bulge * loop.vertices[i].bulge > 0.0
            && areClose(a->center, b->center, 1e-7 * (1.0 + a->radius)) && isClose(a->radius, b->radius, 1e-7 * (1.0 + a->radius));
    };
    // From a vertex that stays, or anywhere on a whole circle.
    std::size_t first = 0;
    while (first < n && continues((first + n - 1) % n, first)) {
        ++first;
    }
    first %= n;
    double sweep = 0.0;
    for (std::size_t k = 0; k < n; ++k) {
        const std::size_t i = (first + k) % n;
        const double turn = 4.0 * std::atan(loop.vertices[i].bulge);
        // At most half a circle in one piece, as elsewhere.
        if (k > 0 && continues((i + n - 1) % n, i) && std::abs(sweep + turn) <= kPi + 1e-9) {
            sweep += turn;
            out.vertices.back().bulge = std::tan(sweep / 4.0);
        } else {
            sweep = turn;
            out.vertices.push_back(loop.vertices[i]);
        }
    }
    return out;
}

} // namespace

Region combined(std::span<const Polyline> first, std::span<const Polyline> second, RegionOperation operation) {
    struct Loop {
        const Polyline* line;
        unsigned owner;     ///< 1: the first set, 2: the second
        std::size_t side;   ///< its first side
    };
    std::vector<Side> sides;
    std::vector<Loop> loops;
    const auto addAll = [&](std::span<const Polyline> lines, unsigned owner) {
        for (const auto& line : lines) {
            const std::size_t start = sides.size();
            const std::size_t n = line.vertices.size();
            for (std::size_t i = 0; i < n; ++i) {
                addSides(sides, line.vertices[i].position, line.vertices[(i + 1) % n].position, line.vertices[i].bulge);
            }
            for (std::size_t i = start; i < sides.size(); ++i) {
                sides[i].owner = owner;
            }
            if (sides.size() > start) {
                loops.push_back({&line, owner, start});
            }
        }
    };
    addAll(first, 1U);
    addAll(second, 2U);

    auto graph = makeGraph(sides);
    const auto walk = walkFaces(graph);

    // The outside of each group of connected edges is its smallest face.
    std::vector<double> areas(walk.faceCount, 0.0);
    std::vector<std::vector<std::size_t>> facesHalves(walk.faceCount);
    {
        std::vector<bool> done(walk.next.size(), false);
        for (std::size_t h = 0; h < walk.next.size(); ++h) {
            if (done[h]) {
                continue;
            }
            Polyline outline;
            outline.closed = true;
            for (std::size_t at = h; !done[at]; at = walk.next[at]) {
                done[at] = true;
                outline.vertices.emplace_back(graph.nodes[startOf(graph, at)], bulgeOf(graph, at));
                facesHalves[walk.face[h]].push_back(at);
            }
            areas[walk.face[h]] = signedArea(outline);
        }
    }
    constexpr unsigned kUnknown = ~0U;
    std::vector<unsigned> within(walk.faceCount, kUnknown); // which sets the face lies in
    std::vector<std::size_t> group(walk.faceCount, 0);
    std::vector<std::size_t> nodeGroup(graph.nodes.size(), 0);
    std::size_t groups = 0;
    std::vector<std::vector<std::size_t>> members;
    for (std::size_t face = 0; face < walk.faceCount; ++face) {
        if (group[face] != 0) {
            continue;
        }
        group[face] = ++groups;
        auto& found = members.emplace_back(1, face);
        for (std::size_t k = 0; k < found.size(); ++k) {
            for (const auto h : facesHalves[found[k]]) {
                nodeGroup[startOf(graph, h)] = groups;
                if (const auto other = walk.face[h ^ 1U]; group[other] == 0) {
                    group[other] = groups;
                    found.push_back(other);
                }
            }
        }
    }
    for (std::size_t g = 0; g < members.size(); ++g) {
        auto& faces = members[g];
        const auto outside = *std::ranges::min_element(faces, {}, [&](std::size_t f) { return areas[f]; });
        // Groups do not touch, so one point tells which other loops are around.
        const Vec2 point = graph.nodes[startOf(graph, facesHalves[outside].front())];
        unsigned sets = 0;
        for (const auto& loop : loops) {
            if (nodeGroup[graph.sideStarts[loop.side]] != g + 1 && loop.line->boundingBox().contains(point)
                && isInsideLoops(std::span{loop.line, 1}, point)) {
                sets ^= loop.owner;
            }
        }
        // Stepping over an edge leaves or enters the sets it belongs to.
        within[outside] = sets;
        std::vector<std::size_t> queue{outside};
        while (!queue.empty()) {
            const auto face = queue.back();
            queue.pop_back();
            for (const auto h : facesHalves[face]) {
                if (const auto other = walk.face[h ^ 1U]; within[other] == kUnknown) {
                    within[other] = within[face] ^ graph.edges[h / 2].owners;
                    queue.push_back(other);
                }
            }
        }
    }

    const auto isKept = [&](std::size_t face) {
        const bool a = (within[face] & 1U) != 0;
        const bool b = (within[face] & 2U) != 0;
        switch (operation) {
            case RegionOperation::Union:
                return a || b;
            case RegionOperation::Subtract:
                return a && !b;
            case RegionOperation::Intersect:
                return a && b;
        }
        return false;
    };
    // What is left bounds the result, which each edge keeps on its left.
    std::vector<Edge> kept;
    for (std::size_t i = 0; i < graph.edges.size(); ++i) {
        const bool left = isKept(walk.face[2 * i]);
        if (left != isKept(walk.face[2 * i + 1])) {
            const auto& edge = graph.edges[i];
            kept.push_back(left ? edge : Edge{edge.to, edge.from, -edge.bulge, edge.middle, edge.owners, edge.side});
        }
    }
    graph.edges = std::move(kept);
    const auto around = walkFaces(graph);
    Region out;
    std::vector<bool> done(around.next.size(), false);
    for (std::size_t h = 0; h < around.next.size(); h += 2) {
        if (done[h]) {
            continue;
        }
        Polyline loop;
        loop.closed = true;
        for (std::size_t at = h; !done[at]; at = around.next[at]) {
            done[at] = true;
            loop.vertices.emplace_back(graph.nodes[startOf(graph, at)], bulgeOf(graph, at));
        }
        loop = withArcsJoined(simplified(loop));
        if (loop.vertices.size() >= 2 && std::abs(signedArea(loop)) > kDefaultEps) {
            out.loops.push_back(std::move(loop));
        }
    }
    return out;
}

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
