#pragma once

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/BoundingBox.hpp>
#include <microcad/core/geometry/Dimension.hpp>
#include <microcad/core/geometry/Vec2.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace microcad::core::geometry {

/// How leaders look. Lengths are on paper, multiplied by `scale`.
struct LeaderStyle {
    std::string name{"Standard"};
    double arrowSize{2.5}; ///< also the length of the line by the text
    double textHeight{2.5};
    double textGap{0.625}; ///< between that line and the text
    double scale{1.0};
    TextStyle textStyle{};  ///< its fixed height, if any, replaces textHeight
    bool annotative{false}; ///< new objects are; `scale` then says nothing

    /// By what to multiply the sizes in an object with this style.
    [[nodiscard]] double shownScale(const Annotation& of) const noexcept;
    /// In the drawing. A fixed height is meant for it, so `scale` leaves it alone.
    [[nodiscard]] double shownTextHeight(const Annotation& of) const noexcept;

    /// Sizes are compared with the geometric tolerance.
    [[nodiscard]] bool operator==(const LeaderStyle& other) const noexcept;
};

/// Leaders had dimension styles in drawings older than schema 54, and have them
/// in DXF: what of such a style they use, under the same name.
[[nodiscard]] LeaderStyle leaderStyleOf(const DimensionStyle& style);
/// What new leaders get in a drawing that has no leader styles: what they had
/// from the current dimension style. Under the usual name if they look as usual.
[[nodiscard]] LeaderStyle firstLeaderStyle(const DimensionStyle& current);

/// An arrow with a note. Like a dimension it keeps only points; the arrow, the
/// short line by the text and the text itself follow from them and the style.
struct Leader {
    std::vector<Vec2> points{}; ///< at least two; the arrow is at the first
    std::string text{};         ///< may have many lines; empty: no text
    Angle rotation{};           ///< of the text
    LeaderStyle style{};        ///< a copy, like that of a dimension
    Annotation annotation{};
    /// More arrows of the same note: the points of each from its arrowhead up
    /// to, but without, the last of `points`, where all the lines meet.
    std::vector<std::vector<Vec2>> branches{};

    /// Every line with an arrow, whole; that of `points` is the first.
    [[nodiscard]] std::vector<std::vector<Vec2>> lines() const;
    /// Lines from lines(), at least one, for the same text.
    [[nodiscard]] Leader withLines(std::vector<std::vector<Vec2>> lines) const;
    [[nodiscard]] DimensionParts parts() const;
    /// Where the line by the text ends; the last point without a text.
    [[nodiscard]] Vec2 landingEnd() const;

    /// `points`, then those of the branches.
    [[nodiscard]] std::vector<Vec2> gripPoints() const;
    [[nodiscard]] Leader withGripMoved(std::size_t grip, const Vec2& to) const;

    template <typename Move>
    [[nodiscard]] Leader withPointsMoved(Move move) const {
        auto out = *this;
        for (auto& point : out.points) {
            point = move(point);
        }
        for (auto& branch : out.branches) {
            for (auto& point : branch) {
                point = move(point);
            }
        }
        return out;
    }

    [[nodiscard]] BoundingBox boundingBox() const;
    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const;
};

} // namespace microcad::core::geometry
