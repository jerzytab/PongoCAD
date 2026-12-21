#pragma once

#include <span>
#include <vector>

namespace opencad2d::core::geometry {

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

} // namespace opencad2d::core::geometry
