#pragma once

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Text.hpp>
#include <pongocad/core/geometry/Vec2.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace pongocad::core::geometry {

/// A drawn stretch of a dashed path, as distances from its start.
/// from == to is a dot.
struct DashSpan {
    double from{0.0};
    double to{0.0};
};

/// Length of one repetition of a linetype pattern (dash > 0, gap < 0, dot 0).
[[nodiscard]] double patternLength(std::span<const double> pattern) noexcept;

/// Splits a path of `length` into dashes, keeping only those that touch
/// [from, to] (what the screen shows; the work does not depend on the rest).
///
/// Like AutoCAD, an open path starts and ends with a dash of equal length, at
/// least half the pattern's first one; a path too short for that is one solid
/// span. On a closed path the pattern is stretched to fit a whole number of
/// times.
[[nodiscard]] std::vector<DashSpan> dashSpans(
    double length,
    std::span<const double> pattern,
    bool closed,
    double from,
    double to
);

/// What a linetype draws in every repetition besides its dashes: a text or
/// strokes. Sizes are those of the pattern.
struct LineMark {
    double at{0.0};     ///< from the beginning of the repetition
    double offset{0.0}; ///< to the left of the line; the right side is negative
    /// Its middle lies there, and it is turned so that it can be read.
    std::string text{};
    double height{0.0};
    /// X along the line, Y to its left.
    std::vector<std::vector<Vec2>> strokes{};
    bool filled{false}; ///< the strokes are outlines of filled areas
};

/// How a line is drawn: dashes as in DXF (dash > 0, gap < 0, dot 0) and marks.
struct LinePattern {
    std::vector<double> dashes{};
    std::vector<LineMark> marks{};
    /// Marks are counted from both ends to the middle and look away from them;
    /// for this the dashes are a single one.
    bool fromEnds{false};

    /// Lines with marks run through the corners of a polyline; others begin
    /// again at each of them, so that corners are always drawn.
    [[nodiscard]] bool runsThroughCorners() const noexcept { return !marks.empty() && !fromEnds; }
};

/// The dashes of a path `length` long between `from` and `to`. Without marks
/// the dashes at both ends of an open path take up what is left, as above. With
/// marks the pattern goes on to the ends, but a gap that does not fit there is
/// drawn as a line, and has no mark.
[[nodiscard]] std::vector<DashSpan> dashSpans(
    double length, const LinePattern& pattern, double scale, bool closed, double from, double to
);

struct PlacedMark {
    const LineMark* mark{nullptr};
    Vec2 origin{};
    Angle direction{}; ///< of the line, or against it
    double scale{1.0};

    [[nodiscard]] std::vector<std::vector<Vec2>> strokes() const;
    /// nullopt for strokes.
    [[nodiscard]] std::optional<Text> text() const;
};

/// The marks on a path of straight chords, in its order, only those that may
/// be seen in `window`. They fit the dashes of dashSpans(). The marks have to
/// outlive the result.
[[nodiscard]] std::vector<PlacedMark> marksAlong(
    std::span<const Vec2> path, const LinePattern& pattern, double scale, const std::optional<BoundingBox>& window = std::nullopt
);

/// Do the ends of the path meet?
[[nodiscard]] bool isClosedPath(std::span<const Vec2> path) noexcept;
[[nodiscard]] double pathLength(std::span<const Vec2> path) noexcept;

/// The part of a-b inside the box, as parameters 0..1.
[[nodiscard]] std::optional<std::pair<double, double>> clippedSegment(const Vec2& a, const Vec2& b, const BoundingBox& box) noexcept;

} // namespace pongocad::core::geometry
