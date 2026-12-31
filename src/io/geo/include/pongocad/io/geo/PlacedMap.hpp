#pragma once

#include <pongocad/core/index/SpatialIndex.hpp>
#include <pongocad/core/model/Entity.hpp>
#include <pongocad/io/geo/FeatureSet.hpp>

#include <functional>

namespace pongocad::io::geo {

/// A file of a map in the coordinates of the drawing, ready to be drawn, snapped to and asked.
class PlacedMap {
public:
    /// nullopt for points that the coordinate system of the drawing does not reach.
    using Place = std::function<std::optional<core::geometry::Vec2>(const core::geometry::Vec2&)>;

    PlacedMap(FeatureSet file, const Place& place);

    [[nodiscard]] const std::vector<core::model::DataField>& fields() const noexcept { return file_.fields; }
    [[nodiscard]] const std::vector<Feature>& features() const noexcept { return file_.features; }
    [[nodiscard]] const core::geometry::BoundingBox& boundingBox() const noexcept { return box_; }
    /// What could not be read or placed.
    [[nodiscard]] std::size_t leftOut() const noexcept { return file_.leftOut; }

    /// Places in features() of those whose boxes meet `area`, in order.
    [[nodiscard]] std::vector<std::size_t> within(const core::geometry::BoundingBox& area) const;
    /// Of the box that was found once, faster than Feature::boundingBox().
    [[nodiscard]] core::geometry::BoundingBox boxOf(std::size_t feature) const noexcept { return index_.boundsOf(feature); }
    /// Those the point is in, or that are within `reach` of it: points first, then lines, then areas from the smallest.
    [[nodiscard]] std::vector<std::size_t> at(const core::geometry::Vec2& point, double reach) const;
    /// Those that `area` touches, not only their boxes.
    [[nodiscard]] std::vector<std::size_t> touching(const core::geometry::BoundingBox& area) const;
    /// Points and pieces of lines within `reach`, for snapping. Of too many only the nearest.
    [[nodiscard]] std::vector<core::model::EntityGeometry> near(const core::geometry::Vec2& point, double reach) const;

private:
    FeatureSet file_;
    core::geometry::BoundingBox box_{};
    core::index::SpatialIndex index_;
};

/// The area without its holes; 0 of lines and points.
[[nodiscard]] double areaOf(const Feature& feature) noexcept;

/// An object of the drawing with the same shape: a point, a polyline, or a region when an area has holes or parts.
/// Several for a feature of many points or lines.
[[nodiscard]] std::vector<core::model::EntityGeometry> objectsOf(const Feature& feature);

} // namespace pongocad::io::geo
