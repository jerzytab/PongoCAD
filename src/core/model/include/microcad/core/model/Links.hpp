#pragma once

#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/model/Ids.hpp>
#include <microcad/core/model/Layout.hpp>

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

/// What a dimension or a hatch follows. Says nothing about other objects.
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
};

} // namespace microcad::core::model
