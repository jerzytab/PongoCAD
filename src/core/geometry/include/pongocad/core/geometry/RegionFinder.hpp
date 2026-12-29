#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Vec2.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace pongocad::core::geometry {

/// Finds the closed areas a set of curves divides the plane into.
///
/// The curves are cut where they meet, which gives a planar graph; walking
/// around its faces gives the areas. Loose ends and lines that only join two
/// outlines bound nothing and are ignored.
class RegionFinder {
public:
    /// Curves are polylines (with bulges); ends closer than about 1e-6 meet.
    explicit RegionFinder(std::span<const Polyline> curves);

    /// The area around `point`: its outline first, then the outlines of
    /// everything lying inside it. nullopt when nothing encloses the point.
    [[nodiscard]] std::optional<std::vector<Polyline>> regionAt(const Vec2& point) const;

    /// Every area the curves divide the plane into, each as from regionAt().
    [[nodiscard]] std::vector<std::vector<Polyline>> areas() const;

    /// The outer outline of every group of connected curves.
    [[nodiscard]] std::vector<Polyline> outlines() const;

private:
    struct Face {
        Polyline outline;
        BoundingBox box;
        double area{0.0};     ///< negative: the outside of a group
        std::size_t group{0}; ///< curves connected with one another
    };

    [[nodiscard]] std::vector<Polyline> withIslands(const Face& outer) const;
    /// The smallest area around the point, not counting those of `ignoredGroup`.
    [[nodiscard]] const Face* faceAt(const Vec2& point, std::optional<std::size_t> ignoredGroup = {}) const;

    std::vector<Face> faces_;
};

} // namespace pongocad::core::geometry
