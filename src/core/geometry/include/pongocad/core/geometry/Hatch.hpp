#pragma once

#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Rgb.hpp>
#include <pongocad/core/geometry/Vec2.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::core::geometry {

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

/// The patterns to choose from: those of PongoCAD, with sizes in millimetres as
/// in acadiso.pat, and those of the user, which go before others of the same name.
[[nodiscard]] const std::vector<HatchPattern>& hatchPatterns();
/// Sets those of the user, e.g. from .pat files. References to patterns given
/// before are no longer good.
void setOwnHatchPatterns(std::vector<HatchPattern> patterns);
[[nodiscard]] const std::vector<HatchPattern>& ownHatchPatterns() noexcept;
/// Does PongoCAD come with a pattern of that name? AutoCAD knows it too.
[[nodiscard]] bool isStandardHatchPattern(std::string_view name) noexcept;
/// Ignores ASCII case; nullptr when there is none.
[[nodiscard]] const HatchPattern* findHatchPattern(std::string_view name) noexcept;

enum class GradientShape {
    Linear,        ///< from one side to the other
    Cylinder,      ///< from both sides to the middle
    Spherical,     ///< from the edge to the centre
    Hemispherical, ///< from the edge to the middle of the base
    Curved         ///< from the far corner to the near one
};

/// Two colours running into one another; the angle is that of the hatch.
struct HatchGradient {
    GradientShape shape{GradientShape::Linear};
    Rgb first{0, 102, 204};
    Rgb second{255, 255, 255};
    /// Otherwise the light comes from the upper left.
    bool centered{true};

    [[nodiscard]] bool operator==(const HatchGradient&) const noexcept = default;
};

/// A gradient laid out over an area, ready to be drawn.
struct GradientFill {
    struct Stop {
        double at{0.0}; ///< 0: at `from`, 1: at `to`
        Rgb color{};
    };
    bool radial{false}; ///< circles around `from` that end at the distance of `to`
    Vec2 from{};
    Vec2 to{};
    std::vector<Stop> stops{};
};

/// An area filled with a pattern. A point is inside when a ray from it
/// crosses the loops an odd number of times, so a loop within a loop is a hole.
struct Hatch {
    std::vector<Polyline> loops{}; ///< all closed
    HatchPattern pattern{};
    double scale{1.0};
    Angle rotation{};
    /// Where the pattern starts.
    Vec2 origin{};
    /// Fills the area instead of a pattern, which is solid then.
    std::optional<HatchGradient> gradient{};
    /// A wipeout: hides what is drawn before it instead of filling the area. The pattern is solid then.
    bool cover{false};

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
    /// Where the colours of the gradient go; nullopt without one.
    [[nodiscard]] std::optional<GradientFill> gradientFill() const;
    /// Distance between neighbouring lines, the smallest in the pattern.
    [[nodiscard]] double lineSpacing() const noexcept;
    /// The same for the eye: lines that are mostly gaps, as in GRAVEL, may lie
    /// close together and still leave the area empty.
    [[nodiscard]] double visibleSpacing() const noexcept;

    /// The middle, then every corner of every loop.
    [[nodiscard]] std::vector<Vec2> gripPoints() const;
    [[nodiscard]] Hatch withGripMoved(std::size_t grip, const Vec2& to) const;

    [[nodiscard]] BoundingBox boundingBox() const noexcept;
    /// On a pattern line; for a solid fill anywhere inside.
    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const noexcept;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const noexcept;
};

/// The filled area of a SOLID: the third corner lies across from the second, the
/// fourth across from the first. The same third and fourth make a triangle.
/// Sides that cross give two triangles, as in AutoCAD. nullopt without an area.
[[nodiscard]] std::optional<Hatch> solidFill(const std::array<Vec2, 4>& corners);

/// Even-odd rule over closed polylines.
[[nodiscard]] bool isInsideLoops(std::span<const Polyline> loops, const Vec2& point);
/// Positive for a counter-clockwise closed polyline; arcs counted exactly.
[[nodiscard]] double signedArea(const Polyline& loop) noexcept;

} // namespace pongocad::core::geometry
