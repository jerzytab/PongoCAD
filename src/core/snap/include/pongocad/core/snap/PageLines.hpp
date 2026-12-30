#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Spline.hpp>
#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/index/SpatialIndex.hpp>
#include <pongocad/core/model/Entity.hpp>
#include <pongocad/core/model/RasterImage.hpp>

#include <functional>
#include <memory>
#include <variant>
#include <vector>

namespace pongocad::core::snap {

/// The lines drawn on a page of a PDF, which the cursor can snap to where the
/// page lies in the drawing (ADR 0146).
class PageLines {
public:
    using Shape = std::variant<geometry::LineSegment, geometry::Circle, geometry::Arc, geometry::Spline>;

    /// Shapes in any unit, measured from the lower left corner of a page of that size.
    PageLines(double width, double height, std::vector<Shape> shapes);

    /// Those within `reach` of the cursor, as they lie in the drawing. Of too many only the nearest.
    [[nodiscard]] std::vector<model::EntityGeometry> near(
        const model::RasterImage& page, const geometry::Vec2& cursor, double reach
    ) const;

private:
    double width_;
    double height_;
    std::vector<Shape> shapes_;
    index::SpatialIndex index_;
};

/// Finds the lines of a page; null for pictures, and as long as they are not read.
using PageLinesFinder = std::function<std::shared_ptr<const PageLines>(const model::RasterImage&)>;

} // namespace pongocad::core::snap
