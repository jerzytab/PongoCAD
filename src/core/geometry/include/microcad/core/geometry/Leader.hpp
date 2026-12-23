#pragma once

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/geometry/Dimension.hpp>
#include <microcad/core/geometry/Vec2.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace microcad::core::geometry {

/// An arrow with a note. Like a dimension it keeps only points; the arrow, the
/// short line by the text and the text itself follow from them and the style.
struct Leader {
    std::vector<Vec2> points{}; ///< at least two; the arrow is at the first
    std::string text{};         ///< may have many lines; empty: no text
    Angle rotation{};           ///< of the text
    DimensionStyle style{};     ///< a copy, like that of a dimension
    Annotation annotation{};

    [[nodiscard]] DimensionParts parts() const;
    /// Where the line by the text ends; the last point without a text.
    [[nodiscard]] Vec2 landingEnd() const;

    [[nodiscard]] Leader withGripMoved(std::size_t grip, const Vec2& to) const;

    template <typename Move>
    [[nodiscard]] Leader withPointsMoved(Move move) const {
        auto out = *this;
        for (auto& point : out.points) {
            point = move(point);
        }
        return out;
    }

    [[nodiscard]] BoundingBox boundingBox() const;
    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const;
};

} // namespace microcad::core::geometry
