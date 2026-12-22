#pragma once

#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Vec2.hpp>

#include <cstddef>
#include <span>
#include <vector>

namespace microcad::core::geometry {

/// A flat area bounded by lines and arcs, possibly with holes and in pieces.
/// Loops do not cross; outlines run one way round and holes the other.
/// Make one with combined(), which sees to that.
struct Region {
    std::vector<Polyline> loops{}; ///< all closed

    [[nodiscard]] double area() const noexcept;
    /// Length of all the loops, those of holes too.
    [[nodiscard]] double perimeter() const noexcept;
    [[nodiscard]] Vec2 centroid() const noexcept;
    [[nodiscard]] bool contains(const Vec2& point) const;

    /// Only the centroid: a region changes its shape by adding and taking away.
    [[nodiscard]] std::vector<Vec2> gripPoints() const;
    [[nodiscard]] Region withGripMoved(std::size_t grip, const Vec2& to) const;

    /// Every edge moved outwards by `distance`, inwards when negative. Corners
    /// of lines stay sharp, others are rounded; parts that meet join and those
    /// too narrow vanish.
    [[nodiscard]] Region offset(double distance) const;

    /// `move` must keep circles round.
    template <typename Move>
    [[nodiscard]] Region withPointsMoved(Move move) const {
        Region out = *this;
        for (auto& loop : out.loops) {
            for (auto& v : loop.vertices) {
                v.position = move(v.position);
            }
        }
        return out;
    }

    [[nodiscard]] BoundingBox boundingBox() const noexcept;
    /// On the edge.
    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const noexcept;
};

enum class RegionOperation {
    Union,
    Subtract, ///< the second from the first
    Intersect
};

/// Joins the areas two sets of closed loops bound by the even-odd rule. The
/// loops may cross, overlap or run along one another. No loops: nothing is left.
[[nodiscard]] Region combined(std::span<const Polyline> first, std::span<const Polyline> second, RegionOperation operation);

/// The area within one closed curve, which may cross itself.
[[nodiscard]] Region regionWithin(const Polyline& loop);

[[nodiscard]] double lengthOf(const Polyline& line) noexcept;

} // namespace microcad::core::geometry
