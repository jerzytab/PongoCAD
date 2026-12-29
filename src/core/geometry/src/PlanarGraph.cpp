#include "PlanarGraph.hpp"

#include <pongocad/core/geometry/Intersections.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <unordered_map>
#include <utility>

namespace pongocad::core::geometry {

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

namespace {

/// Do the sides share a stretch that runs between these points, the ends of one
/// lying on the other? Arcs of one ellipse, worked out twice, differ by less than
/// anything can be told apart, yet cross time and again.
bool runTogether(const Side& s, const Side& t, const std::vector<Vec2>& touching) {
    for (std::size_t i = 1; i < touching.size(); ++i) {
        if (touching[i].distanceTo(touching[0]) > 4.0 * kJoinDistance) {
            const auto middle = s.pointAt((s.paramOf(touching[0]) + s.paramOf(touching[i])) / 2.0);
            return t.closestPoint(middle).distanceTo(middle) <= kJoinDistance;
        }
    }
    return false;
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
    std::vector<Vec2> touching;
    const auto cutAtEnds = [&](std::size_t cut, const Side& by) {
        for (const Vec2& end : {by.a, by.b}) {
            if (sides[cut].closestPoint(end).distanceTo(end) <= kJoinDistance) {
                cuts[cut].push_back(sides[cut].paramOf(end));
                touching.push_back(end);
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
            touching.clear();
            cutAtEnds(i, sides[j]);
            cutAtEnds(j, sides[i]);
            if (runTogether(sides[i], sides[j], touching)) {
                continue;
            }
            for (const auto& p : crossings(sides[i], sides[j])) {
                cuts[i].push_back(sides[i].paramOf(p));
                cuts[j].push_back(sides[j].paramOf(p));
            }
        }
        active.push_back(i);
    }
    return cuts;
}

/// Gives points closer than kJoinDistance the same number.
class Nodes {
public:
    std::size_t at(const Vec2& p) {
        const auto cx = cellOf(p.x);
        const auto cy = cellOf(p.y);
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

    /// Points too far away for a number of a cell share one: they are still told apart by distance.
    static std::int64_t cellOf(double coordinate) noexcept {
        const double cell = std::floor(coordinate / kCell);
        return std::abs(cell) < 4e18 ? static_cast<std::int64_t>(cell) : 0;
    }

    static std::uint64_t key(std::int64_t x, std::int64_t y) noexcept {
        return static_cast<std::uint64_t>(x) * 0x9E3779B97F4A7C15ULL ^ static_cast<std::uint64_t>(y);
    }

    std::vector<Vec2> positions_;
    std::unordered_multimap<std::uint64_t, std::size_t> cells_;
};

} // namespace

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
        graph.sideStarts.push_back(previous);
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
            const auto same = std::find_if(first, last, [&](const auto& item) {
                return graph.edges[item.second].middle.distanceTo(middle) <= 4.0 * kJoinDistance;
            });
            if (same != last) {
                graph.edges[same->second].owners ^= sides[i].owner;
            } else {
                known.emplace(key, graph.edges.size());
                graph.edges.push_back(Edge{previous, node, bulge, middle, sides[i].owner, i});
            }
            previous = node;
            previousParam = t;
        }
    }
    graph.nodes = nodes.positions();
    return graph;
}

} // namespace pongocad::core::geometry
