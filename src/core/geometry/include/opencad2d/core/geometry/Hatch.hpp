#pragma once

#include <opencad2d/core/geometry/Angle.hpp>
#include <opencad2d/core/geometry/BoundingBox.hpp>
#include <opencad2d/core/geometry/Primitives.hpp>
#include <opencad2d/core/geometry/Vec2.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace opencad2d::core::geometry {

/// One family of parallel lines, as in a .pat file.
struct HatchLine {
    Angle angle{};
    Vec2 base{};
    /// To the next line: x along the lines, y across them.
    Vec2 offset{};
    /// Dashes > 0, gaps < 0, dots 0. Empty: continuous.
    std::vector<double> dashes{};
};

/// No lines at all means a solid fill.
struct HatchPattern {
    std::string name{"SOLID"};
    std::string description{};
    std::vector<HatchLine> lines{};

    [[nodiscard]] bool isSolid() const noexcept { return lines.empty(); }
};

/// The patterns MicroCAD offers; sizes in millimetres, as in acadiso.pat.
[[nodiscard]] const std::vector<HatchPattern>& hatchPatterns();
/// Ignores ASCII case; nullptr when there is none.
[[nodiscard]] const HatchPattern* findHatchPattern(std::string_view name) noexcept;

/// An area filled with a pattern. A point is inside when a ray from it
/// crosses the loops an odd number of times, so a loop within a loop is a hole.
struct Hatch {
    std::vector<Polyline> loops{}; ///< all closed
    HatchPattern pattern{};
    double scale{1.0};
    Angle rotation{};
    /// Where the pattern starts.
    Vec2 origin{};

    [[nodiscard]] bool contains(const Vec2& point) const;
    /// For each loop: does it bound a hole, being inside an odd number of others?
    [[nodiscard]] std::vector<bool> holes() const;
    [[nodiscard]] double area() const;

    /// The lines of the pattern inside the hatch, only those near `window` if
    /// given. A dot is a line of no length. nullopt when there would be more
    /// than `limit` of them (and never for a solid fill, which has none).
    [[nodiscard]] std::optional<std::vector<LineSegment>> patternLines(
        std::size_t limit,
        const std::optional<BoundingBox>& window = std::nullopt
    ) const;
    /// Distance between neighbouring lines, the smallest in the pattern.
    [[nodiscard]] double lineSpacing() const noexcept;

    /// The middle, then every corner of every loop.
    [[nodiscard]] std::vector<Vec2> gripPoints() const;
    [[nodiscard]] Hatch withGripMoved(std::size_t grip, const Vec2& to) const;

    [[nodiscard]] BoundingBox boundingBox() const noexcept;
    /// On a pattern line; for a solid fill anywhere inside.
    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const noexcept;
};

/// Even-odd rule over closed polylines.
[[nodiscard]] bool isInsideLoops(std::span<const Polyline> loops, const Vec2& point);
/// Positive for a counter-clockwise closed polyline; arcs counted exactly.
[[nodiscard]] double signedArea(const Polyline& loop) noexcept;

} // namespace opencad2d::core::geometry
