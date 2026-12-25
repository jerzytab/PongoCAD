#pragma once

#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/model/Ids.hpp>
#include <microcad/core/model/Layout.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace microcad::core::model {

/// A place on an object that keeps its meaning when the object changes.
enum class AnchorSpot {
    Start, End, Middle, Center,
    Vertex,   ///< of a polyline
    Side,     ///< the middle of a side of a polyline
    Quadrant,
    Place,    ///< where a point, a text or an insert is
    Part,     ///< a spot of the contents of an insert
    Crossing, ///< with the object `other`
    Segment   ///< a whole straight piece: an arm of an angle
};

struct Anchor {
    EntityId object{};
    AnchorSpot spot{AnchorSpot::Start};
    std::size_t index{0}; ///< which one, when the object has many
    std::size_t count{0}; ///< how many there were; a change renumbers them
    EntityId other{};     ///< Crossing only
    bool backwards{false}; ///< Segment: the arm points at its start

    [[nodiscard]] bool operator==(const Anchor&) const noexcept = default;
};

/// The sheet view through which a dimension measures the model.
struct Through {
    EntityId view{};
    SheetView as{}; ///< when last looked at; its frame and layers do not matter
};

/// The edges between which the strokes of a slope are drawn.
struct SlopeEdges {
    EntityId top{};
    EntityId foot{};

    [[nodiscard]] bool operator==(const SlopeEdges&) const noexcept = default;
};

/// A line of a centre mark (DIMCENTER) and the circle or arc it belongs to.
struct Centred {
    EntityId round{};
    double radius{0.0}; ///< when last looked at, like the distances of the ends from the centre
    double start{0.0};
    double end{0.0};

    [[nodiscard]] bool operator==(const Centred&) const noexcept = default;
};

/// What a dimension, a hatch, the strokes of a slope, a line of a centre mark or a sheet view
/// follow. Says nothing about other objects.
struct Links {
    /// Of a dimension: `first`, `second`, `vertex`. A radius or diameter has
    /// only the first one: the centre of what is round.
    std::array<std::optional<Anchor>, 3> points{};
    /// Set when `points` are on objects of the model, seen from a sheet.
    std::optional<Through> through{};
    /// Of a hatch: the objects around it.
    std::vector<EntityId> boundary{};
    bool outlines{false};           ///< all that `boundary` encloses, not one area of it
    geometry::BoundingBox reach{};  ///< the box of `boundary` when last looked at
    std::optional<SlopeEdges> slope{};
    std::optional<Centred> centred{};
    /// Of a sheet view: the object that gives it its shape.
    EntityId frame{};
    /// Of a dimension: the objects at which its lines have gaps; sorted.
    std::vector<EntityId> crossed{};

    /// Whether the object itself follows something, not only the gaps in it.
    [[nodiscard]] bool holds() const noexcept {
        return std::ranges::any_of(points, [](const auto& a) { return a.has_value(); }) || !boundary.empty() || slope || centred || frame.isValid();
    }
};

} // namespace microcad::core::model
