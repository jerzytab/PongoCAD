#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/RegionFinder.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Entity.hpp>
#include <pongocad/core/model/Ids.hpp>

#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace pongocad::core::model {

/// How close arcs come to an ellipse or a spline.
enum class CurveDetail {
    Drawing, ///< closer than anyone can see
    Fine     ///< a ten-millionth of its size, for areas that are measured
};

/// The object as a polyline with bulges; ellipses and splines become chains of
/// arcs, which have vertices at the points `touching` them.
/// nullopt for objects that bound nothing (points, text, dimensions, hatches),
/// for construction lines, which have no end,
/// and for regions, which may have more outlines.
[[nodiscard]] std::optional<geometry::Polyline> boundaryCurve(
    const EntityGeometry& geometry,
    std::span<const geometry::Vec2> touching = {},
    CurveDetail detail = CurveDetail::Drawing
);

/// Does the object divide the plane? Any that boundaryCurve() takes, regions and
/// construction lines.
[[nodiscard]] bool isBoundary(const EntityGeometry& geometry);

/// Finds what to hatch among the visible objects of a drawing. Looks near the
/// point first and widens the search only when the area reaches further, so a
/// big drawing costs no more than a small one. Refers to the document; make a
/// new finder when its objects change.
class HatchBoundary {
public:
    explicit HatchBoundary(
        const Document& document, CurveDetail detail = CurveDetail::Drawing, bool leaveTextsOut = true
    ) noexcept : document_{&document}, detail_{detail}, leaveTextsOut_{leaveTextsOut} {}

    /// The closed area around the point, without the objects in it, nor the
    /// texts unless told otherwise.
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
    CurveDetail detail_;
    bool leaveTextsOut_;
    std::vector<std::optional<Part>> parts_; ///< each wider than the one before
    std::optional<geometry::BoundingBox> extents_;
};

/// Outlines of the listed objects; one within another makes a hole. Empty
/// when they enclose nothing.
[[nodiscard]] std::vector<geometry::Polyline> outlinesOf(
    const Document& document, std::span<const EntityId> ids, bool hiddenToo = false
);

/// Every area the listed objects divide the plane into, hidden objects too; like
/// HatchBoundary::around() without the rest of the drawing.
[[nodiscard]] std::vector<std::vector<geometry::Polyline>> areasOf(
    const Document& document, std::span<const EntityId> ids, CurveDetail detail = CurveDetail::Drawing
);

/// The visible objects the loops run along, texts cut out of an area among
/// them; sorted. Looks only at those `among`, also sorted, unless it is empty.
[[nodiscard]] std::vector<EntityId> objectsAlong(
    const Document& document,
    std::span<const geometry::Polyline> loops,
    SpaceId space,
    std::span<const EntityId> among = {}
);

} // namespace pongocad::core::model
