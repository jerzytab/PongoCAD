#pragma once

#include <opencad2d/core/geometry/BoundingBox.hpp>
#include <opencad2d/core/geometry/Primitives.hpp>
#include <opencad2d/core/geometry/RegionFinder.hpp>
#include <opencad2d/core/geometry/Vec2.hpp>
#include <opencad2d/core/model/Document.hpp>
#include <opencad2d/core/model/Entity.hpp>
#include <opencad2d/core/model/Ids.hpp>

#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace opencad2d::core::model {

/// The object as a polyline with bulges; ellipses and splines become chains of
/// arcs, which have vertices at the points `touching` them.
/// nullopt for objects that bound nothing: points, text, dimensions, hatches.
[[nodiscard]] std::optional<geometry::Polyline> boundaryCurve(
    const EntityGeometry& geometry,
    std::span<const geometry::Vec2> touching = {}
);

/// Finds what to hatch among the visible objects of a drawing. Looks near the
/// point first and widens the search only when the area reaches further, so a
/// big drawing costs no more than a small one. Refers to the document; make a
/// new finder when its objects change.
class HatchBoundary {
public:
    explicit HatchBoundary(const Document& document) noexcept : document_{&document} {}

    /// The closed area around the point, without the objects and texts in it.
    /// nullopt when the area is not closed, or when telling would take more
    /// than `mostObjects` at once.
    [[nodiscard]] std::optional<std::vector<geometry::Polyline>> around(
        const geometry::Vec2& point,
        std::size_t mostObjects = std::numeric_limits<std::size_t>::max()
    );

private:
    /// Everything that reaches into a box.
    struct Part {
        geometry::BoundingBox box;
        geometry::RegionFinder finder;
        std::vector<geometry::Polyline> textFrames;
    };

    const Document* document_;
    std::vector<std::optional<Part>> parts_; ///< each wider than the one before
};

/// Outlines of the listed objects; one within another makes a hole. Empty
/// when they enclose nothing.
[[nodiscard]] std::vector<geometry::Polyline> outlinesOf(const Document& document, std::span<const EntityId> ids);

} // namespace opencad2d::core::model
