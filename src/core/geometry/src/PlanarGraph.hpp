#pragma once

// Curves cut where they meet: the ground for finding areas, joining regions and
// offsetting polylines. Only for the sources of this library.

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Vec2.hpp>

#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

namespace pongocad::core::geometry {

inline constexpr double kJoinDistance = 1e-6;

/// A straight side or an arc of at most half a circle.
struct Side {
    Vec2 a;
    Vec2 b;
    double bulge{0.0};
    std::optional<Arc> arc{};
    unsigned owner{0}; ///< for combined(): the set of loops it is of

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

/// Arcs over half a circle give two sides.
void addSides(std::vector<Side>& out, const Vec2& a, const Vec2& b, double bulge);

struct Edge {
    std::size_t from;
    std::size_t to;
    double bulge;
    Vec2 middle;
    unsigned owners{0}; ///< sets with an odd number of sides here
    std::size_t side{0}; ///< it is part of
};

struct Graph {
    std::vector<Vec2> nodes;
    std::vector<Edge> edges;
    std::vector<std::size_t> sideStarts; ///< node where each side begins
};

[[nodiscard]] std::vector<Vec2> crossings(const Side& s, const Side& t);

/// Edges come in the order of the sides they are parts of; of parts lying on
/// one another only the first is there.
[[nodiscard]] Graph makeGraph(const std::vector<Side>& sides);

} // namespace pongocad::core::geometry
