#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/ConstructionLine.hpp>
#include <pongocad/core/geometry/Dimension.hpp>
#include <pongocad/core/geometry/Ellipse.hpp>
#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/core/geometry/Leader.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Region.hpp>
#include <pongocad/core/geometry/Spline.hpp>
#include <pongocad/core/geometry/Table.hpp>
#include <pongocad/core/geometry/Text.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Color.hpp>
#include <pongocad/core/model/Hyperlink.hpp>
#include <pongocad/core/model/Ids.hpp>
#include <pongocad/core/model/Insert.hpp>
#include <pongocad/core/model/Layout.hpp>
#include <pongocad/core/model/LineStyle.hpp>
#include <pongocad/core/model/Links.hpp>
#include <pongocad/core/model/Multiline.hpp>
#include <pongocad/core/model/ObjectData.hpp>
#include <pongocad/core/model/RasterImage.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace pongocad::core::model {

struct Layer {
    LayerId id{};
    std::string name{"0"};
    ColorRgb color{230, 235, 242, false};
    bool visible{true};
    bool frozen{false};
    bool locked{false};
    LinetypeId linetype{LinetypeId::continuous()};
    Lineweight lineweight{Lineweight::standard()};
    bool printed{true}; ///< otherwise only on the screen

    friend bool operator==(const Layer&, const Layer&) = default;
};

using EntityGeometry = std::variant<
    geometry::LineSegment,
    geometry::Circle,
    geometry::Arc,
    geometry::Polyline,
    geometry::Point,
    geometry::Ellipse,
    geometry::Text,
    geometry::Dimension,
    geometry::Leader,
    geometry::Table,
    geometry::Hatch,
    geometry::Spline,
    geometry::Region,
    geometry::ConstructionLine,
    Insert,
    SheetView,
    RasterImage,
    Multiline
>;

[[nodiscard]] EntityGeometry translateGeometry(
    const EntityGeometry& geom,
    const geometry::Vec2& delta
) noexcept;

[[nodiscard]] EntityGeometry rotateGeometry(
    const EntityGeometry& geom,
    const geometry::Vec2& basePoint,
    geometry::Angle deltaAngle
) noexcept;

[[nodiscard]] EntityGeometry scaleGeometry(
    const EntityGeometry& geom,
    const geometry::Vec2& basePoint,
    double factor
) noexcept;

[[nodiscard]] EntityGeometry mirrorGeometry(
    const EntityGeometry& geom,
    const geometry::Vec2& axisP1,
    const geometry::Vec2& axisP2
) noexcept;

/// STRETCH: moves the points of an object that lie in `window`. An object
/// wholly inside moves as it is; circles, texts and inserts move with their
/// centre or insertion point. nullopt when nothing of it moves.
[[nodiscard]] std::optional<EntityGeometry> stretchGeometry(
    const EntityGeometry& geom,
    const geometry::BoundingBox& window,
    const geometry::Vec2& delta
);

/// Several stretches at once: each looks at where the points were before.
struct StretchMove {
    geometry::BoundingBox window{};
    geometry::Vec2 delta{};
};
[[nodiscard]] std::optional<EntityGeometry> stretchGeometry(const EntityGeometry& geom, std::span<const StretchMove> moves);

[[nodiscard]] std::optional<EntityGeometry> offsetGeometry(
    const EntityGeometry& geom,
    double distance,
    const geometry::Vec2& sidePoint
) noexcept;

/// Empty for an insert: its pieces have looks of their own (explodeEntity).
[[nodiscard]] std::vector<EntityGeometry> explodeGeometry(const EntityGeometry& geom);

[[nodiscard]] std::vector<geometry::Vec2> computeGripPoints(const EntityGeometry& geom);

/// What the place of a grip is measured from.
struct GripReference {
    geometry::Vec2 from{};
    bool isRadius{false}; ///< only the distance matters
};
/// The other end of a segment, the centre of a circle, otherwise the place `at`
/// where the grip is.
[[nodiscard]] GripReference gripReference(const EntityGeometry& geom, std::size_t gripIndex, const geometry::Vec2& at);

[[nodiscard]] EntityGeometry applyGripMove(
    const EntityGeometry& geom,
    std::size_t gripIndex,
    const geometry::Vec2& newPos
);

[[nodiscard]] bool isGeometryInsideWindow(
    const EntityGeometry& geom,
    const geometry::BoundingBox& box
) noexcept;

[[nodiscard]] bool doesGeometryCrossOrInsideBox(
    const EntityGeometry& geom,
    const geometry::BoundingBox& box
) noexcept;

/// Bounding box widened to every point the entity can be picked or snapped
/// at. It differs from the geometric box for (elliptical) arcs, whose centre (a snap
/// target) may lie outside the arc itself. Used as the spatial index key box.
[[nodiscard]] geometry::BoundingBox searchBounds(const EntityGeometry& geom) noexcept;

/// Objects selected together. All of them point to the same one, so that it goes
/// away with them and comes back with undo.
struct ObjectGroup {
    std::string name{}; ///< empty: it has none
    std::string description{};

    bool operator==(const ObjectGroup&) const = default;
};

struct Entity {
    EntityId id{};
    LayerId layerId{1};
    ColorRgb color{ColorRgb::fromByLayer()};
    EntityGeometry geometry{};
    LinetypeId linetype{};
    Lineweight lineweight{};
    double linetypeScale{1.0};
    SpaceId space{}; ///< says nothing inside a block
    std::shared_ptr<const Links> links{}; ///< null: follows nothing; never inside a block
    /// Its place in the draw order among the objects of its space; 0: that of its id.
    std::uint64_t drawKey{0};
    /// Pictures, sheet views and hatches lie under everything else until this is set.
    bool ordered{false};
    /// Bits of the looks of its block that do not show it; see BlockLooks.
    std::uint32_t hiddenIn{0};
    std::shared_ptr<const Hyperlink> hyperlink{}; ///< null: opens nothing
    std::shared_ptr<const ObjectGroup> group{}; ///< null: in none; never inside a block
    ObjectDataPtr data{}; ///< null: nothing is told about it

    [[nodiscard]] geometry::BoundingBox boundingBox() const noexcept {
        return std::visit(
            [](const auto& geom) { return geom.boundingBox(); },
            geometry
        );
    }

    [[nodiscard]] geometry::Vec2 closestPoint(const geometry::Vec2& point) const noexcept {
        return std::visit(
            [&point](const auto& geom) { return geom.closestPoint(point); },
            geometry
        );
    }

    [[nodiscard]] double distanceToPoint(const geometry::Vec2& point) const noexcept {
        return std::visit(
            [&point](const auto& geom) { return geom.distanceToPoint(point); },
            geometry
        );
    }

    [[nodiscard]] std::vector<geometry::Vec2> gripPoints() const {
        return computeGripPoints(geometry);
    }
};

} // namespace pongocad::core::model
